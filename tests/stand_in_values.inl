// undo_addons_test.cpp and undo_test.cpp: the stand-in ViceHook for Live Game Values, and Kerosene's own settings beside it.
// The file that includes this has valueCar, valuePed (is that one there?), and valueCall and valueDone (a call may fault at its
// start or its end) before it.
struct GameValues {
    std::map<std::pair<uint64_t, std::string>, double> now;  // by the car or ped (0: the world's) and ViceHook's name, once changed
    std::set<std::string> cant;       // this game hasn't got them
    int gets = 0, sets = 0, bad = 0;  // bad: a set that Kerosene never may make
    int speed = 0, rider = 0, topSpeed = 0, snow = 0, frozen = 0;  // Kerosene's own: what player::hasSpeed and the others answer
    bool stubborn = false;            // it takes no value
};
GameValues g_values;
struct FieldNow { const char* name; double is; char type; };  // f: a float, i: a whole number. Capitals: a set is fine
const FieldNow kFieldsNow[] = {
    {"vehicle.top_speed_modifier", 0, 'F'}, {"vehicle.siren.state", 0x40, 'i'}, {"ped.knock_off_vehicle", 0, 'I'}, {"weather.snow_level", -0.01, 'F'}, {"weather.forced_type", -1, 'i'},
    {"weather.frozen", 0, 'I'}, {"weather.change_type", 4, 'i'}, {"weather.override_type", -1, 'i'}, {"weather.stay_after_change", 0, 'i'}, {"weather.releasing", 0, 'i'},
    {"weather.hold_until", 0, 'i'}, {"weather.scripted_type", -1, 'i'}, {"weather.day_offset", 2, 'i'}, {"weather.time_offset", 0.25, 'f'}, {"weather.season_count", 4, 'i'},
    {"weather.season", 1, 'i'}, {"weather.season_part", 1, 'i'}, {"police.heat_tier", 3, 'i'}, {"police.known_look.appearance", 1, 'i'}, {"police.known_look.clothing", 0, 'i'},
    {"police.known_look.vehicle", 1, 'i'}, {"relationship.value", 40, 'i'}, {"relationship.range_high", 60, 'i'}, {"relationship.range_low", 20, 'i'}, {"relationship.blocked", 0, 'i'},
    {"vehicle.gearbox.gear_count", 7, 'i'}, {"vehicle.gearbox.current_gear", 3, 'i'}, {"vehicle.gearbox.target_gear", -1, 'i'}, {"vehicle.gearbox.first_forward_gear", 1, 'i'},
    {"vehicle.gearbox.reverse_gear", 0, 'i'}, {"vehicle.gearbox.final_drive", 5.844, 'f'}, {"vehicle.gearbox.cvt", 0, 'i'}, {"vehicle.engine.speed", 314.159265, 'f'},
    {"vehicle.engine.idle_speed", 83.7758, 'f'}, {"vehicle.engine.redline_speed", 596.9026, 'f'}, {"ped.locomotion.low_0", 0.65, 'F'}, {"ped.locomotion.low_1", 1.81, 'F'},
    {"ped.locomotion.low_2", 2.4, 'F'}, {"ped.locomotion.low_3", 5.8, 'F'}, {"ped.locomotion.high_0", 1.824, 'F'}, {"ped.locomotion.high_1", 2.409, 'F'}, {"ped.locomotion.high_2", 5.724, 'F'},
    {"ped.locomotion.high_3", 7.209, 'F'}, {"inventory.weapon_carry_limit.long", 2, 'i'}, {"inventory.weapon_carry_limit.short", 2, 'i'}, {"inventory.weapon_carry_limit.third", 1, 'i'}};
const FieldNow* fieldNow(const char* name) {
    for (const FieldNow& f : kFieldsNow) if (!strcmp(f.name, name)) return &f;
    return nullptr;
}
bool worlds(const char* name) { return strncmp(name, "vehicle.", 8) && strncmp(name, "ped.", 4); }
uint64_t valueKey(const Entity& e, const char* name) { return worlds(name) ? 0 : e.b << 32 | e.a; }
double& valueNow(const Entity& e, const char* name) {
    const auto at = g_values.now.insert({{valueKey(e, name), name}, 0});
    if (at.second) {
        const FieldNow* f = fieldNow(name);
        at.first->second = tolower(f->type) == 'f' ? double(float(f->is)) : f->is;
    }
    return at.first->second;
}
bool valueThere(const Entity& e, const char* name) {
    return !g_values.cant.count(name) && (worlds(name) || (!strncmp(name, "ped.", 4) ? valuePed(e) : valueCar(e)));
}
BOOL fFieldGet(Entity e, const char* name, double* out) {
    ++g_values.gets;
    valueCall(false);
    if (!fieldNow(name)) return ++g_values.bad, FALSE;
    if (!valueThere(e, name)) return FALSE;
    *out = valueNow(e, name);
    valueDone();
    return TRUE;
}
BOOL fFieldSet(Entity e, const char* name, double value) {
    ++g_values.sets;
    valueCall(true);
    const FieldNow* f = fieldNow(name);
    if (!f || f->type > 'Z' || !std::isfinite(value) || !valueThere(e, name)) return ++g_values.bad, FALSE;
    if (g_values.stubborn) return FALSE;
    valueNow(e, name) = f->type == 'F' ? double(float(value)) : double(int(value));
    valueDone();
    return TRUE;
}
void standInValues(vhx::Calls& c) { c.gameFieldGet = fFieldGet, c.gameFieldSet = fFieldSet; }
std::string valuesNow() {  // what isn't as the game had it. A gone one's don't count
    std::string s;
    for (const auto& v : g_values.now) {
        const FieldNow* f = fieldNow(v.first.second.c_str());
        Entity e;
        e.a = v.first.first & 0xFFFFFFFF, e.b = v.first.first >> 32;
        if (v.second == (tolower(f->type) == 'f' ? double(float(f->is)) : f->is) || !valueThere(e, f->name)) continue;
        char b[120];
        snprintf(b, sizeof b, " %s of %X.%d is %.9g", f->name, unsigned(e.b), int(e.a), v.second);
        s += b;
    }
    return s;
}
namespace player { int hasSpeed(const Ped&) { return g_values.speed; } int hasRider(const Ped&) { return g_values.rider; } }
namespace vehicles { int hasTopSpeed(const Vehicle&) { return g_values.topSpeed; } }
namespace weather { int hasFrozen() { return g_values.frozen; } }
