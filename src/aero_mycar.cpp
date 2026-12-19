// Aero Menu - Request My Car: the car you drove last is brought to a road near you, out of sight when a place is, and
// marked on the map. Free. Ported from Saltline's mycar.rs (Rust); Saltline's Paid option is left out (it never charged
// correctly).
//
// Which car: only the game's own personal vehicle, the car with the game's "Personal Vehicle" blip (blip_style_personal_vehicle,
// the teal car on the map: the one Scooter Bro's delivers). Every second the car you're in, the game's last driven vehicle,
// the player's last vehicle and (every 4 s) the cars within 400 m are asked GET_BLIP_FROM_ENTITY(car, that style); the one
// that has it is yours, kept with its parts. No other car ever counts (Saltline's "a car driven for a minute" brought back
// cars you only borrowed). Nothing is charged, and the game's ownership is never changed for a car it doesn't call yours.
//
// A car still in the world is moved: to a road node 35-180 m away (340 m when nothing nearer is found), one out of sight
// before one in sight, nearest 70 m; on dry ground, its engine off, on its wheels. One within 50 m is only marked. One the
// game has let go is made again: the same model and, unlike Saltline (1.0.2.1 has no natives that read paint), its parts
// 1:1 through Kerosene's own mod-part code, as Saved Vehicles does (kit / preset, every slot's part, loose parts). Model
// and parts are kept in Kerosene\my_car.ini, read again next start. Marking: the game is told the car is the player's
// (only a car made again, as the game's garage scripts do: SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER and tracked-for-player);
// when it has no blip of the game's own, a waypoint goes on it, taken off again once you're in the car (if it's still that waypoint).
//
// Never during a story mission or activity (weatherfix::missionNow, build 1.0.2.1), never a car a mission holds (its
// population type is the mission's, as World > Clear Area tells them), never one someone else is driving.
// UI fiber (tick, the row); remaking a car is a job on the worker fiber.
#include "aero_mycar.h"

#include "kerosene.h"

#include <cstdlib>

namespace aeromycar {
namespace {
constexpr float kNear = 50.f;        // within this (m) the car is only marked
constexpr float kSpotMin = 35.f;     // a place for the car: at least this far (m)
constexpr float kSpotMax = 180.f;    // and at most this far
constexpr float kSpotMaxFar = 340.f; // when the near rings found none
constexpr float kIdeal = 70.f;       // best near this
constexpr float kRings[] = {70.f, 110.f, 150.f};
constexpr float kRingsFar[] = {220.f, 300.f};
constexpr int kBearings = 12;
constexpr double kLookEvery = 1.0;   // how often the cars are asked which is your personal vehicle (s)
constexpr double kScanEvery = 4.0;   // and how often the cars around you are too
constexpr float kScanRadius = 400.f;
constexpr int kScanMax = 96;
constexpr uint32_t kPopMission = 7;  // GET_ENTITY_POPULATION_TYPE: a mission's own (world.cpp)
constexpr float kWaypointMatch = 40.f;  // our waypoint is still the one set if it's within this (m, flat)

constexpr uint64_t kLastDriven = 0x4696A1E656B0C1F5ull;  // GET_LAST_DRIVEN_VEHICLE (SDK: VI_GET_PLAYERS_LAST_VEHICLE_B)
constexpr uint64_t kClosestNode = 0x34DBCCABDC3002B3ull;  // GET_CLOSEST_VEHICLE_NODE_WITH_HEADING
constexpr uint64_t kTracked = 0x965BAB901B3D392Eull;      // SET_VEHICLE_TRACKED_FOR_PLAYER (the game's "your vehicle")
constexpr uint64_t kNewWaypoint = 0x43D5F41AED047FF0ull;  // SET_NEW_WAYPOINT_AT_COORD (x, y, z, int)

constexpr const char* kHeader =
    "# Aero Menu: Request My Car (Vehicle > Request My Car). Your personal vehicle (the game's, with its teal blip): its model key, name, mod kit,\n"
    "# preset, every slot's part (slot:part, 0 empty) and every part fitted, in hex. Delete this file to forget it.\n";

// The game's "Personal Vehicle" blip style (visuals.cpp's list): a car with a blip of this style is the game's own personal
// vehicle. Checked against another style: if both give the same blip, the lookup ignores the style on this build and
// nothing counts (logged), rather than a wrong car.
uint32_t pvStyle() { static const uint32_t h = util::joaat("blip_style_personal_vehicle"); return h; }
uint32_t otherStyle() { static const uint32_t h = util::joaat("blip_style_temporary_vehicle"); return h; }

std::wstring path() { return util::dataDir() + L"my_car.ini"; }

// What is kept of the car: as Saved Vehicles keeps a slot (vehsaved.cpp).
struct Parts {
    uint32_t kit = 0, preset = 0;
    std::vector<std::pair<uint32_t, uint32_t>> slots;  // slot, part (0: empty)
    std::vector<uint32_t> parts;                       // every part fitted
    bool any() const { return preset || !slots.empty() || !parts.empty(); }
};

struct Spot {
    Vector3 at;
    float heading = 0.f, away = 0.f;
    bool seen = false;
};

// ---- state (UI fiber; the remake job reads and writes it from the worker fiber, the same thread) ----
bool g_read = false;
uint64_t g_model = 0;           // the car's model (0: none yet)
Parts g_parts;                  // and its parts, as last seen
Vehicle g_last;                 // the car itself, this session
double g_nextScan = 0;          // the next look at the cars around you
bool g_styleBroken = false;     // GET_BLIP_FROM_ENTITY ignores the style here: nothing can be told apart
Vehicle g_wasIn;                // the car was being driven at the last look (its parts are read again when you get out)
double g_nextLook = 0;
bool g_making = false;          // a remake job is queued or running
Vehicle g_marked;               // the car marked for you; the waypoint is ours (and where it was set)
bool g_markOurs = false;
Vector3 g_markAt;
std::string g_nameCache;        // the row's value
uint64_t g_nameKey = ~0ull;

float flat(Vector3 a, Vector3 b) { return std::hypot(a.x - b.x, a.y - b.y); }

std::string nameOf(uint64_t key) {
    const std::string n = key ? models::vehicleName(key) : std::string();
    return n.empty() ? i18n::tr("your car") : n;
}

// A model that can be your car (by vehicles.txt's categories; one not in the list counts unless the game says it's a boat).
bool keepable(uint64_t key) {
    if (!key) return false;
    if (game::modelIsBoat(key)) return false;
    const models::Model* m = models::find(models::VEHICLES, key);
    if (!m) return true;
    static const char* const kCats[] = {"Boats", "Planes", "Helicopters", "Trailers & Trains", "Emergency & Military"};
    for (const char* c : kCats)
        if (m->category == c) return false;
    // Aircraft filed elsewhere (vehicles.cpp roadVehicle), and what has no engine to bring.
    static const char* const kNames[] = {"buzzard", "cargobob", "crake", "lazer", "maverick", "polmav", "valkyrie", "coastguard",
                                         "bmx", "cruiser", "scorcher", "tribike", "wheelchair", "mobilityscooter"};
    for (const char* n : kNames)
        if (m->name == n) return false;
    return true;
}

// A story mission's own vehicle (World > Clear Area's test: IS_ENTITY_A_MISSION_ENTITY is true for ambient cars here).
bool heldByMission(const Vehicle& v) {
    return !game::spawnedByKerosene(v) && ENTITY::GET_ENTITY_POPULATION_TYPE(v) == kPopMission;
}

bool groundAt(float x, float y, float from, float* z) {
    alignas(16) float found[4] = {};
    alignas(16) float normal[4] = {};
    if (!MISC::GET_GROUND_Z_AND_NORMAL_FOR_3D_COORD(game::vec(x, y, from), reinterpret_cast<Any>(found), reinterpret_cast<Any>(normal)))
        return false;
    *z = found[0];
    return std::isfinite(*z);
}

bool waterAt(float x, float y, float from, float* z) {
    alignas(16) float found[4] = {};
    if (!WATER::GET_WATER_HEIGHT(game::vec(x, y, from), reinterpret_cast<Any>(found))) return false;
    *z = found[0];
    return std::isfinite(*z);
}

// ---- the parts: Saved Vehicles' capture and restore (vehsaved.cpp), through the same public helpers ----
void capture(const Vehicle& v, Parts* out) {
    *out = Parts{};
    out->preset = vehicles::presetOf(v);
    vmods::Info in;
    std::vector<uint32_t> list;
    const bool fromGame = vmods::inspect(Entity(v), &in) && in.ecs && vmods::slotList(in, &list) && !list.empty();
    if (fromGame) out->kit = vmods::kit(in);
    if (!fromGame) list = vshop::knownSlots();
    for (uint32_t s : list) {
        const int64_t item = vshop::readSlot(v, s);
        if (item < 0) continue;
        if (item == 0 && !fromGame) continue;  // off the game's list an empty slot may not be one of this car's
        out->slots.emplace_back(s, uint32_t(item));
    }
    std::vector<vmods::Part> parts;
    if (vmods::inspect(Entity(v), &in) && vmods::parts(in, &parts))
        for (const vmods::Part& p : parts) out->parts.push_back(p.hash);
}

// Worker fiber (waits frames between the steps).
void restore(const Vehicle& v, uint64_t key, const Parts& s, const std::string& name) {
    if (!game::exists(v) || !s.any()) return;
    for (int i = 0; i < 3 && game::exists(v); ++i) WAIT(0);  // its parts are set up in its first frames
    vmods::Info in;
    const uint32_t kitNow = vmods::inspect(Entity(v), &in) ? vmods::kit(in) : 0;
    uint32_t preset = s.preset;
    if (!preset && s.kit && kitNow && kitNow != s.kit) {
        const models::Model* m = models::find(models::VEHICLES, key);
        if (m)
            for (const vshop::Kit& k : vshop::kitsOf(m->name))
                if (k.kit == s.kit && !k.presets.empty()) { preset = k.presets.front(); break; }
    }
    if (preset && vpresets::supported()) {
        vpresets::applyKeepingBody(v, preset);
        for (int i = 0; i < 5 && game::exists(v); ++i) WAIT(0);
        vshop::forgetCar();
    }
    if (!game::exists(v)) return;
    vshop::beginBatch(name);
    for (const auto& kv : s.slots)
        if (vshop::readSlot(v, kv.first) != int64_t(kv.second)) vshop::fit(v, kv.first, kv.second, false);
    vshop::endBatch();
    std::vector<vmods::Part> now;
    int loose = 0;
    if (vmods::inspect(Entity(v), &in) && vmods::parts(in, &now)) {
        std::vector<uint32_t> missing;
        for (uint32_t p : s.parts) {
            bool on = false;
            for (const vmods::Part& q : now) on = on || q.hash == p;
            for (const auto& kv : s.slots) on = on || kv.second == p;
            if (!on) missing.push_back(p);
        }
        if (!missing.empty()) {
            std::vector<uint64_t> defs(missing.size());
            vmods::findItems(missing.data(), int(missing.size()), defs.data());
            for (uint64_t d : defs) loose += d && vmods::addPart(in, d) ? 1 : 0;
        }
    }
    util::log("my car: %s's parts back: preset %08X (kit was %08X, kept %08X), %zu slots, %d loose parts added", name.c_str(), preset,
              kitNow, s.kit, s.slots.size(), loose);
}

// ---- my_car.ini ----
void load() {
    g_read = true;
    util::Ini ini;
    if (!ini.load(path())) return;
    if (ini.get("source") != "personal_vehicle") {
        util::log("my car: my_car.ini is from before the personal-vehicle rule: ignored");
        return;
    }
    g_model = strtoull(ini.get("model").c_str(), nullptr, 16);
    g_parts = Parts{};
    g_parts.kit = uint32_t(strtoul(ini.get("kit").c_str(), nullptr, 16));
    g_parts.preset = uint32_t(strtoul(ini.get("preset").c_str(), nullptr, 16));
    for (const std::string& kv : util::split(ini.get("slots"), ',')) {
        const size_t c = kv.find(':');
        if (c == std::string::npos) continue;
        const uint32_t slot = uint32_t(strtoul(kv.substr(0, c).c_str(), nullptr, 16));
        if (slot) g_parts.slots.emplace_back(slot, uint32_t(strtoul(kv.substr(c + 1).c_str(), nullptr, 16)));
    }
    for (const std::string& h : util::split(ini.get("parts"), ','))
        if (const uint32_t p = uint32_t(strtoul(h.c_str(), nullptr, 16))) g_parts.parts.push_back(p);
    if (g_model) util::log("my car: %s (0x%016llX) from the last time, %zu slots and %zu parts", nameOf(g_model).c_str(),
                           (unsigned long long)g_model, g_parts.slots.size(), g_parts.parts.size());
}

void save() {
    util::Ini ini;
    ini.load(path());
    std::string sl, pa;
    for (const auto& kv : g_parts.slots) sl += util::fmt(sl.empty() ? "%X:%X" : ",%X:%X", kv.first, kv.second);
    for (uint32_t p : g_parts.parts) pa += util::fmt(pa.empty() ? "%X" : ",%X", p);
    ini.set("source", "personal_vehicle");
    ini.set("model", util::fmt("%016llX", (unsigned long long)g_model));
    ini.set("name", nameOf(g_model));
    ini.set("kit", util::fmt("%08X", g_parts.kit));
    ini.set("preset", util::fmt("%08X", g_parts.preset));
    ini.set("slots", sl);
    ini.set("parts", pa);
    ini.saveSoon(path(), kHeader);
}

// The car's parts read again and kept (it became yours, or you got out of it).
void keep(const Vehicle& v, const char* why) {
    if (!game::exists(v)) return;
    capture(v, &g_parts);
    save();
    util::log("my car: %s (0x%016llX) kept (%s): kit %08X, preset %08X, %zu slots, %zu parts", nameOf(g_model).c_str(),
              (unsigned long long)g_model, why, g_parts.kit, g_parts.preset, g_parts.slots.size(), g_parts.parts.size());
}

// ---- places for the car ----
// The road node nearest each point of the rings round `me`, on dry ground, once each.
void spots(Vector3 me, const float* rings, int nRings, std::vector<Spot>* found) {
    int none = 0, twice = 0, wet = 0;
    const size_t before = found->size();
    for (int r = 0; r < nRings; ++r)
        for (int i = 0; i < kBearings; ++i) {
            const float a = float(i) * 6.2831853f / float(kBearings);
            const Vector3 p = game::vec(me.x + rings[r] * std::cos(a), me.y + rings[r] * std::sin(a), me.z);
            alignas(16) float pos[8] = {};
            alignas(16) float hdg[4] = {};
            if (!PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(p, reinterpret_cast<Any>(pos), reinterpret_cast<Any>(hdg), 1, 3.0f, FALSE) ||
                !std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2]) || (pos[0] == 0.f && pos[1] == 0.f)) {
                ++none;
                continue;
            }
            Vector3 at = game::vec(pos[0], pos[1], pos[2]);
            bool dup = false;
            for (const Spot& s : *found) dup = dup || game::dist(s.at, at) < 5.f;
            if (dup) { ++twice; continue; }
            float gz = 0.f, wz = 0.f;
            const bool ground = groundAt(at.x, at.y, at.z + 3.f, &gz);
            if (waterAt(at.x, at.y, at.z + 3.f, &wz) && (!ground || gz < wz)) { ++wet; continue; }
            if (ground) at.z = gz + 0.5f;
            float h = std::isfinite(hdg[0]) ? hdg[0] : 0.f;
            if (std::fabs(h) > 6.3f) h *= 0.0174533f;  // degrees, as in GTA V (vehicles.cpp roadSlots)
            Spot s;
            s.at = at;
            s.heading = h;
            s.away = game::dist(at, me);
            s.seen = CAM::IS_SPHERE_VISIBLE(at, 3.0f) != FALSE;
            found->push_back(s);
        }
    util::log("my car: %d rings: %zu places; %d with no node, %d the same node, %d in water", nRings, found->size() - before, none,
              twice, wet);
}

// The best: in range, out of sight before in sight, then the nearest to kIdeal.
bool pick(const std::vector<Spot>& found, float max, Spot* out) {
    const Spot* best = nullptr;
    for (const Spot& s : found) {
        if (s.away < kSpotMin || s.away > max) continue;
        if (!best || (s.seen != best->seen ? !s.seen : std::fabs(s.away - kIdeal) < std::fabs(best->away - kIdeal))) best = &s;
    }
    if (best) *out = *best;
    return best != nullptr;
}

// ---- marking ----
// Marked (a remade copy is also told it's yours): its own vehicle blip when that makes one, else a waypoint on it.
void mark(const Vehicle& c, bool remade) {
    if (remade) {  // a copy of your personal vehicle: the game is told it's yours, as its garage scripts do
        VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(c, TRUE);
        vh::invoke<void>(kTracked, c, TRUE);
    }
    const int blip = HUD::GET_BLIP_FROM_ENTITY(c, 0);
    g_markOurs = blip == 0;
    if (g_markOurs) {
        g_markAt = game::coords(c);
        vh::invoke<void>(kNewWaypoint, g_markAt.x, g_markAt.y, g_markAt.z, 0);
    }
    g_marked = c;
    util::log("my car: tracked; the game's blip 0x%X%s", unsigned(blip), g_markOurs ? ", so a waypoint on it" : "");
}

// Whether the game calls this car your personal vehicle: it has a blip of the Personal Vehicle style.
bool isPersonal(const Vehicle& v) {
    if (g_styleBroken || !v.valid() || !game::exists(v) || ENTITY::IS_ENTITY_DEAD(v)) return false;
    const int b = HUD::GET_BLIP_FROM_ENTITY(v, pvStyle());
    if (b == 0 || b == -1) return false;
    if (HUD::GET_BLIP_FROM_ENTITY(v, otherStyle()) == b) {
        g_styleBroken = true;
        util::log("my car: GET_BLIP_FROM_ENTITY gives blip %d for two styles: it ignores the style on this build, so the "
                  "personal vehicle can't be found", b);
        return false;
    }
    return true;
}

// The game's personal vehicle among the cars it may be, or none.
Vehicle findPersonal(bool wide) {
    std::vector<Vehicle> c{g_last, game::vehicle(), Vehicle(vh::invoke<Entity>(kLastDriven)), PLAYER::GET_PLAYERS_LAST_VEHICLE()};
    if (wide)
        for (const Vehicle& v : game::nearbyVehicles(kScanRadius, kScanMax)) c.push_back(v);
    for (const Vehicle& v : c)
        if (isPersonal(v)) return v;
    return Vehicle{};
}

// Every look: the waypoint off once you're in the car it was set for (when it's still ours), the personal vehicle found.
void look(double now) {
    const Vehicle veh = game::vehicle();
    if (g_marked.valid() && (veh == g_marked || !game::exists(g_marked))) {
        if (veh == g_marked && g_markOurs && HUD::IS_WAYPOINT_ACTIVE() && flat(MAP::_GET_WAYPOINT_COORDS(), g_markAt) < kWaypointMatch)
            HUD::SET_WAYPOINT_OFF();
        if (veh == g_marked) util::log("my car: you're in it");
        g_marked = Vehicle{};
        g_markOurs = false;
    }
    // Got out of your car: its parts are read again (a mod shop visit, a new paint job), while it's still there.
    const bool inMine = g_last.valid() && veh == g_last;
    if (g_wasIn.valid() && !inMine) keep(g_wasIn, "you got out");
    g_wasIn = inMine && game::driverSeat() ? g_last : Vehicle{};
    const bool wide = now >= g_nextScan;
    if (wide) g_nextScan = now + kScanEvery;
    const Vehicle pv = findPersonal(wide);
    if (!pv.valid() || pv == g_last) return;
    const uint64_t model = game::modelOf(pv);
    if (!model) return;
    util::log("my car: the game's personal vehicle is %s (0x%016llX)%s", nameOf(model).c_str(), (unsigned long long)model,
              g_last.valid() ? " (a new one)" : "");
    g_last = pv;
    g_model = model;
    if (veh == pv && game::driverSeat()) g_wasIn = pv;
    keep(pv, "the game's personal vehicle");
}

// ---- remaking a gone car (worker fiber) ----
void remake(uint64_t key, Parts parts, Spot s, std::string name) {
    const bool loaded = game::loadModel(key, 5000);
    Vehicle v;
    bool ok = game::createVehicle(key, s.at, s.heading, &v);
    if (!ok && !vspawn::lastTimedOut()) {  // once more, as the Spawner does (never while the game still makes the first)
        WAIT(250);
        game::loadModel(key, 2000);
        ok = game::createVehicle(key, s.at, s.heading, &v);
    }
    game::releaseModel(key);
    if (!ok || !game::exists(v)) {
        g_making = false;
        util::log("my car: %s couldn't be made at (%.1f, %.1f, %.1f), model loaded %d", name.c_str(), s.at.x, s.at.y, s.at.z, loaded);
        return util::notify("Couldn't bring %s (ViceHook.log has the reason)", name.c_str());
    }
    const bool onWheels = VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(v, FALSE, 0, FALSE) != FALSE;
    if (parts.any()) {
        restore(v, key, parts, name);
    } else if (vtrackers::enabled()) {
        vtrackers::watch(v, false, name);  // only the model known: the Spawner's No Trackers rule
    }
    if (vnokey::enabled()) vnokey::watch(v);
    if (!game::exists(v)) {
        g_making = false;
        return util::notify("Couldn't bring %s (ViceHook.log has the reason)", name.c_str());
    }
    VEHICLE::SET_VEHICLE_ENGINE_ON(v, FALSE, TRUE, FALSE);
    g_last = v;
    mark(v, true);
    g_making = false;
    const Vector3 at = game::coords(v);
    util::log("my car: %s made at (%.1f, %.1f, %.1f) (asked (%.1f, %.1f, %.1f), on its wheels %d)", name.c_str(), at.x, at.y, at.z,
              s.at.x, s.at.y, s.at.z, onWheels);
    util::notify("%s is waiting %.0f m away, marked on the map", name.c_str(), game::dist(at, game::coords(game::me())));
}
}  // namespace

void request() {
    if (!g_read) load();
    if (g_making) return util::notify("Your car is already on its way");
    const int mission = weatherfix::missionNow();
    if (mission == 1) return util::notify("Request My Car can't be used during a mission");
    const Ped me = game::me();
    if (!game::exists(me)) return;
    const Vector3 at = game::coords(me);
    const Vehicle in = game::vehicle();
    const int interior = INTERIOR::GET_INTERIOR_FROM_ENTITY(me);
    const bool water = ENTITY::IS_ENTITY_IN_WATER(me) || PED::IS_PED_SWIMMING(me);
    util::log("my car: asked at (%.1f, %.1f, %.1f) (interior 0x%X, water %d, mission %d); ours %d, model 0x%016llX", at.x, at.y, at.z,
              unsigned(interior), water, mission, game::exists(g_last), (unsigned long long)g_model);
    if (interior != 0 && !in.valid()) return util::notify("Go outside first: no car can come in here");
    if (water && !in.valid()) return util::notify("Get out of the water first");

    // Only the game's personal vehicle: the one known, else one found now among the cars around you.
    Vehicle car = game::exists(g_last) && !ENTITY::IS_ENTITY_DEAD(g_last) ? g_last : findPersonal(true);
    if (car.valid() && car != g_last) {
        g_last = car;
        g_model = game::modelOf(car);
        keep(car, "the game's personal vehicle");
    }
    if (car.valid() && heldByMission(car)) return util::notify("Your car is part of a mission right now");
    if (car.valid() && ENTITY::IS_ENTITY_DEAD(car)) car = Vehicle{};
    const uint64_t model = car.valid() ? game::modelOf(car) : g_model;
    if (!model) {
        if (g_styleBroken) return util::notify("Request My Car can't tell your personal vehicle on this game build (ViceHook.log)");
        return util::notify("No personal vehicle known yet: get in your personal car once (the teal car on the map)");
    }
    const std::string name = nameOf(model);
    if (car.valid()) {
        if (car == in) return util::notify("You're in it (%s)", name.c_str());
        const float away = game::dist(game::coords(car), at);
        if (away < kNear) {
            mark(car, false);
            return util::notify("%s is right here, %.0f m away", name.c_str(), away);
        }
        const Ped driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(car, -1);
        if (driver.valid() && driver != me) return util::notify("Someone else is driving %s", name.c_str());
    }
    if (!game::nativeOk(kClosestNode)) return util::notify("Request My Car needs the game's road nodes, which this build doesn't have");
    std::vector<Spot> found;
    spots(at, kRings, int(sizeof kRings / sizeof *kRings), &found);
    Spot s;
    bool chosen = pick(found, kSpotMax, &s);
    if (!chosen) {
        spots(at, kRingsFar, int(sizeof kRingsFar / sizeof *kRingsFar), &found);
        chosen = pick(found, kSpotMaxFar, &s);
    }
    if (!chosen) {
        util::log("my car: no road place among %zu found", found.size());
        return util::notify("No road near enough to bring %s to", name.c_str());
    }
    util::log("my car: %zu places, chose (%.1f, %.1f, %.1f), %.0f m, heading %.2f, seen %d", found.size(), s.at.x, s.at.y, s.at.z, s.away,
              s.heading, s.seen);

    if (car.valid()) {
        game::teleport(car, s.at);
        ENTITY::SET_ENTITY_HEADING(car, s.heading);
        ENTITY::SET_ENTITY_VELOCITY(car, game::vec(0.f, 0.f, 0.f));
        const bool onWheels = VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(car, FALSE, 0, FALSE) != FALSE;
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, FALSE, TRUE, FALSE);
        const Vector3 now = game::coords(car);
        util::log("my car: %s moved to (%.1f, %.1f, %.1f) (on its wheels %d)", name.c_str(), now.x, now.y, now.z, onWheels);
        mark(car, false);
        return util::notify("%s is waiting %.0f m away, marked on the map", name.c_str(), game::dist(now, at));
    }

    // Gone: made again, the same model and its parts.
    const Parts parts = model == g_model ? g_parts : Parts{};
    g_making = true;
    util::log("my car: %s is gone; made again at (%.1f, %.1f, %.1f) with %zu slots and %zu parts", name.c_str(), s.at.x, s.at.y, s.at.z,
              parts.slots.size(), parts.parts.size());
    if (!jobs::post("Bringing your car", [model, parts, s, name] { remake(model, parts, s, name); })) {
        g_making = false;
        return;
    }
    util::notify("%s is on its way", name.c_str());
}

void addRow(ui::Menu& m) {
    m.action("Request My Car", "Brings your personal vehicle (the game's, the teal car on the map that Scooter Bro's delivers) "
             "to a road near you, out of sight, and marks it; made again with its parts if it's gone. Free; not during "
             "missions.", [] { request(); })
        .val([] {
            if (!g_read) load();
            if (g_making) return i18n::tr("On its way");
            if (g_nameKey != g_model) {
                g_nameKey = g_model;
                g_nameCache = g_model ? nameOf(g_model) : i18n::tr("None yet");
            }
            return g_nameCache;
        });
}

void tick(double now) {
    if (!g_read) load();
    if (now < g_nextLook) return;
    g_nextLook = now + kLookEvery;
    look(now);
}

}  // namespace aeromycar
