// Aero Menu - Request My Car: the car you drove last is brought to a road near you, out of sight when a place is, and
// marked on the map. Free. Ported from Saltline's mycar.rs (Rust); Saltline's Paid option is left out (it never charged
// correctly).
//
// Which car: the one seen driven for a minute or more (ten seconds for the first one), with you in the driver's seat. A
// boat, an aircraft, a trailer or train, a bicycle (or wheelchair / scooter), or an Emergency & Military model never takes
// its place, and nor does a story mission's own vehicle. Before there is one: the game's own last driven vehicle, then the
// player's last vehicle, by the same rules (after a restart, those only when they're the model kept from last time).
//
// A car still in the world is moved: to a road node 35-180 m away (340 m when nothing nearer is found), one out of sight
// before one in sight, nearest 70 m; on dry ground, its engine off, on its wheels. One within 50 m is only marked. One the
// game has let go is made again: the same model and, unlike Saltline (1.0.2.1 has no natives that read paint), its parts
// 1:1 through Kerosene's own mod-part code, as Saved Vehicles does (kit / preset, every slot's part, loose parts). Model
// and parts are kept in Kerosene\my_car.ini, read again next start. Marking: the game is told the car is the player's
// (SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER, and the tracked-for-player native its garage scripts use); when that gives it no
// blip of the game's own, a waypoint goes on it, taken off again once you're in the car (if it's still that waypoint).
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
constexpr double kKeepAfter = 60.0;  // seconds of driving that make a car yours
constexpr double kFirstAfter = 10.0; // the first one, when there is none yet
constexpr double kLookEvery = 0.33;  // how often the car you drive is looked at (s)
constexpr double kGap = 2.0;         // a longer gap (out of it, a pause) starts the count again (s)
constexpr uint32_t kPopMission = 7;  // GET_ENTITY_POPULATION_TYPE: a mission's own (world.cpp)
constexpr float kWaypointMatch = 40.f;  // our waypoint is still the one set if it's within this (m, flat)

constexpr uint64_t kLastDriven = 0x4696A1E656B0C1F5ull;  // GET_LAST_DRIVEN_VEHICLE (SDK: VI_GET_PLAYERS_LAST_VEHICLE_B)
constexpr uint64_t kClosestNode = 0x34DBCCABDC3002B3ull;  // GET_CLOSEST_VEHICLE_NODE_WITH_HEADING
constexpr uint64_t kTracked = 0x965BAB901B3D392Eull;      // SET_VEHICLE_TRACKED_FOR_PLAYER (the game's "your vehicle")
constexpr uint64_t kNewWaypoint = 0x43D5F41AED047FF0ull;  // SET_NEW_WAYPOINT_AT_COORD (x, y, z, int)

constexpr const char* kHeader =
    "# Aero Menu: Request My Car (Vehicle > Request My Car). The car that counts as yours: its model key, name, mod kit,\n"
    "# preset, every slot's part (slot:part, 0 empty) and every part fitted, in hex. Delete this file to forget it.\n";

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
Vehicle g_driving;              // the vehicle you drive now, how long you've driven it, when it was last seen driven
double g_driven = 0, g_seen = 0;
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
// The game told the car is yours, and marked: its own vehicle blip when that makes one, else a waypoint on it.
void mark(const Vehicle& c) {
    VEHICLE::SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER(c, TRUE);
    vh::invoke<void>(kTracked, c, TRUE);
    const int blip = HUD::GET_BLIP_FROM_ENTITY(c, 0);
    g_markOurs = blip == 0;
    if (g_markOurs) {
        g_markAt = game::coords(c);
        vh::invoke<void>(kNewWaypoint, g_markAt.x, g_markAt.y, g_markAt.z, 0);
    }
    g_marked = c;
    util::log("my car: tracked; the game's blip 0x%X%s", unsigned(blip), g_markOurs ? ", so a waypoint on it" : "");
}

// Every look: the waypoint off once you're in the car it was set for (when it's still ours), the car you drive counted.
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
    if (!veh.valid() || !game::driverSeat()) return;
    // A gap (out of it, a pause) starts the count again.
    if (veh == g_driving && now - g_seen < kGap) g_driven += now - g_seen;
    else { g_driving = veh; g_driven = 0; }
    g_seen = now;
    if (veh == g_last || g_driven < (g_model ? kKeepAfter : kFirstAfter)) return;
    const uint64_t model = game::modelOf(veh);
    if (!keepable(model) || heldByMission(veh)) return;
    g_last = veh;
    g_model = model;
    g_wasIn = veh;
    keep(veh, "driven a while");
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
    mark(v);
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
    const Vehicle lastDriven = vh::invoke<Entity>(kLastDriven);
    const Vehicle playersLast = PLAYER::GET_PLAYERS_LAST_VEHICLE();
    util::log("my car: asked at (%.1f, %.1f, %.1f) (interior 0x%X, water %d, mission %d); ours %d, model 0x%016llX", at.x, at.y, at.z,
              unsigned(interior), water, mission, game::exists(g_last), (unsigned long long)g_model);
    if (interior != 0 && !in.valid()) return util::notify("Go outside first: no car can come in here");
    if (water && !in.valid()) return util::notify("Get out of the water first");

    // Ours first; the game's last ones before there is one (or, after a restart, when they're the model kept).
    Vehicle car;
    std::vector<Vehicle> tries{g_last, lastDriven, playersLast};
    for (size_t i = 0; i < tries.size() && !car.valid(); ++i) {
        const Vehicle c = tries[i];
        if (!game::exists(c)) continue;
        const uint64_t m = game::modelOf(c);
        if (!keepable(m)) continue;
        if (i > 0 && g_model && (g_last.valid() || m != g_model)) continue;
        car = c;
    }
    if (car.valid() && heldByMission(car)) return util::notify("Your car is part of a mission right now");
    if (car.valid() && ENTITY::IS_ENTITY_DEAD(car)) car = Vehicle{};
    const uint64_t model = car.valid() ? game::modelOf(car) : g_model;
    if (!model) return util::notify("No car yet: drive one for about a minute and it becomes yours");
    const std::string name = nameOf(model);
    if (car.valid()) {
        if (car == in) return util::notify("You're in it (%s)", name.c_str());
        const float away = game::dist(game::coords(car), at);
        if (away < kNear) {
            mark(car);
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
        if (car != g_last) {  // the game's last one: it's yours now
            g_last = car;
            g_model = model;
            keep(car, "the game's last vehicle");
        }
        game::teleport(car, s.at);
        ENTITY::SET_ENTITY_HEADING(car, s.heading);
        ENTITY::SET_ENTITY_VELOCITY(car, game::vec(0.f, 0.f, 0.f));
        const bool onWheels = VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(car, FALSE, 0, FALSE) != FALSE;
        VEHICLE::SET_VEHICLE_ENGINE_ON(car, FALSE, TRUE, FALSE);
        const Vector3 now = game::coords(car);
        util::log("my car: %s moved to (%.1f, %.1f, %.1f) (on its wheels %d)", name.c_str(), now.x, now.y, now.z, onWheels);
        mark(car);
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
    m.action("Request My Car", "Brings the car you drove last to a road near you, out of sight, and marks it on the map; "
             "made again with its parts if it's gone. Drive a car for about a minute and it becomes yours. Free; not "
             "during missions.", [] { request(); })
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
