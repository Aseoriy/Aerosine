// Aerosine - Request My Car (2026-12-19: a list of your cars): pick one of your cars from a dropdown and it's brought to a
// road near you, out of sight when a place is, and marked on the map. Free. Ported from Saltline's mycar.rs (Rust).
//
// Your cars: the game has no native that lists the cars you own, so Aerosine keeps its own list (up to 40, in
// Aerosine\my_cars.ini with each car's model and parts). A car gets on it two ways:
//   - the game's own personal vehicle (the car with the "Personal Vehicle" blip, blip_style_personal_vehicle, the teal car on
//     the map that Scooter Bro's delivers) is added by itself when it's near you: every second the car you're in, the game's
//     last driven vehicle and the player's last vehicle, and every 4 s the cars within 400 m, are asked
//     GET_BLIP_FROM_ENTITY(car, that style);
//   - "Add the Car I'm In" adds the car you sit in, any car. No car is ever added only for being driven (Saltline's "a car
//     driven for a minute" brought back cars you only borrowed).
// A car's parts are read again whenever you get out of it. Nothing is charged, and the game's ownership is never changed for
// a car that's still the game's own (only a copy made again is told it's yours).
//
// A car still in the world is moved: to a road node 35-180 m away (340 m when nothing nearer is found), one out of sight
// before one in sight, nearest 70 m; on dry ground, its engine off, on its wheels. One within 50 m is only marked. One the
// game has let go is made again: the same model and its parts 1:1 through Kerosene's own mod-part code, as Saved Vehicles
// does (kit / preset, every slot's part, loose parts). Marking: a car made again is told it's the player's, as the game's
// garage scripts do (SET_VEHICLE_HAS_BEEN_OWNED_BY_PLAYER and tracked-for-player); when it has no blip of the game's own, a
// waypoint goes on it, taken off again once you're in the car (if it's still that waypoint).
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
    "# Aerosine: Request My Car (Vehicle > Request My Car). Your cars: carN_ model key, name, whether it's the game's personal\n"
    "# vehicle, mod kit, preset, every slot's part (slot:part, 0 empty) and every part fitted, in hex. Delete this file to forget them.\n";
constexpr int kMaxCars = 40;

// The game's "Personal Vehicle" blip style (visuals.cpp's list): a car with a blip of this style is the game's own personal
// vehicle. Checked against another style: if both give the same blip, the lookup ignores the style on this build and
// nothing counts (logged), rather than a wrong car.
uint32_t pvStyle() { static const uint32_t h = util::joaat("blip_style_personal_vehicle"); return h; }
uint32_t otherStyle() { static const uint32_t h = util::joaat("blip_style_temporary_vehicle"); return h; }

std::wstring path() { return util::dataDir() + L"my_cars.ini"; }
std::wstring oldPath() { return util::dataDir() + L"my_car.ini"; }  // one car, before the list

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

// One of your cars.
struct Car {
    uint32_t id = 0;     // this session's (the remake job finds its car by it)
    uint64_t model = 0;
    Parts parts;         // as last seen
    bool game = false;   // the game's personal vehicle (found by its blip), not one you added
    Vehicle live;        // the car itself, this session
};

// ---- state (UI fiber; the remake job reads and writes it from the worker fiber, the same thread) ----
bool g_read = false;
std::vector<Car> g_cars;
uint32_t g_nextId = 1;
int g_pick = 0;                 // the dropdown's car
int g_page = -1;
double g_nextScan = 0;          // the next look at the cars around you
bool g_styleBroken = false;     // GET_BLIP_FROM_ENTITY ignores the style here: the game's car can't be told apart
Vehicle g_wasIn;                // a car of the list was being driven at the last look (its parts are read again when you get out)
double g_nextLook = 0;
bool g_making = false;          // a remake job is queued or running
Vehicle g_marked;               // the car marked for you; the waypoint is ours (and where it was set)
bool g_markOurs = false;
Vector3 g_markAt;

Car* byId(uint32_t id) {
    for (Car& c : g_cars)
        if (c.id == id) return &c;
    return nullptr;
}
Car* byLive(const Vehicle& v) {
    if (!v.valid()) return nullptr;
    for (Car& c : g_cars)
        if (c.live.valid() && c.live == v) return &c;
    return nullptr;
}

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

std::string label(size_t i);

// ---- my_cars.ini ----
void readParts(const util::Ini& ini, const std::string& p, Parts* out) {
    *out = Parts{};
    out->kit = uint32_t(strtoul(ini.get(p + "kit").c_str(), nullptr, 16));
    out->preset = uint32_t(strtoul(ini.get(p + "preset").c_str(), nullptr, 16));
    for (const std::string& kv : util::split(ini.get(p + "slots"), ',')) {
        const size_t c = kv.find(':');
        if (c == std::string::npos) continue;
        const uint32_t slot = uint32_t(strtoul(kv.substr(0, c).c_str(), nullptr, 16));
        if (slot) out->slots.emplace_back(slot, uint32_t(strtoul(kv.substr(c + 1).c_str(), nullptr, 16)));
    }
    for (const std::string& h : util::split(ini.get(p + "parts"), ','))
        if (const uint32_t q = uint32_t(strtoul(h.c_str(), nullptr, 16))) out->parts.push_back(q);
}

void save() {
    util::Ini ini;
    ini.seti("count", int(g_cars.size()));
    for (size_t i = 0; i < g_cars.size(); ++i) {
        const Car& c = g_cars[i];
        const std::string p = util::fmt("car%zu_", i + 1);
        std::string sl, pa;
        for (const auto& kv : c.parts.slots) sl += util::fmt(sl.empty() ? "%X:%X" : ",%X:%X", kv.first, kv.second);
        for (uint32_t q : c.parts.parts) pa += util::fmt(pa.empty() ? "%X" : ",%X", q);
        ini.set(p + "model", util::fmt("%016llX", (unsigned long long)c.model));
        ini.set(p + "name", nameOf(c.model));
        ini.set(p + "game", c.game ? "1" : "0");
        ini.set(p + "kit", util::fmt("%08X", c.parts.kit));
        ini.set(p + "preset", util::fmt("%08X", c.parts.preset));
        ini.set(p + "slots", sl);
        ini.set(p + "parts", pa);
    }
    ini.saveSoon(path(), kHeader);
}

void load() {
    g_read = true;
    util::Ini ini;
    if (ini.load(path())) {
        const int n = std::min(kMaxCars, ini.geti("count", 0));
        for (int i = 1; i <= n; ++i) {
            const std::string p = util::fmt("car%d_", i);
            Car c;
            c.model = strtoull(ini.get(p + "model").c_str(), nullptr, 16);
            if (!c.model) continue;
            c.game = ini.get(p + "game") == "1";
            readParts(ini, p, &c.parts);
            c.id = g_nextId++;
            g_cars.push_back(c);
        }
        util::log("my car: %zu car(s) in my_cars.ini", g_cars.size());
        return;
    }
    // my_car.ini (one car, before the list): its car is the first of the list.
    util::Ini old;
    if (old.load(oldPath()) && old.get("source") == "personal_vehicle") {
        Car c;
        c.model = strtoull(old.get("model").c_str(), nullptr, 16);
        if (c.model) {
            c.game = true;
            readParts(old, "", &c.parts);
            c.id = g_nextId++;
            g_cars.push_back(c);
            save();
            util::log("my car: %s from my_car.ini is the first of the list", nameOf(c.model).c_str());
        }
    }
}

// The car's parts read again and kept (it became yours, or you got out of it).
void keep(Car& c, const char* why) {
    if (!game::exists(c.live)) return;
    capture(c.live, &c.parts);
    save();
    util::log("my car: %s (0x%016llX) kept (%s): kit %08X, preset %08X, %zu slots, %zu parts", nameOf(c.model).c_str(),
              (unsigned long long)c.model, why, c.parts.kit, c.parts.preset, c.parts.slots.size(), c.parts.parts.size());
}

// The dropdown's names: the car's name, a number when two have the same, "(personal)" for the game's.
std::string label(size_t i) {
    const Car& c = g_cars[i];
    std::string n = nameOf(c.model);
    int same = 0, nth = 0;
    for (size_t j = 0; j < g_cars.size(); ++j)
        if (g_cars[j].model == c.model) {
            ++same;
            if (j <= i) ++nth;
        }
    if (same > 1) n += util::fmt(" %d", nth);
    if (c.game) n += " " + i18n::tr("(personal)");
    return n;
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
    std::vector<Vehicle> c{game::vehicle(), Vehicle(vh::invoke<Entity>(kLastDriven)), PLAYER::GET_PLAYERS_LAST_VEHICLE()};
    if (wide)
        for (const Vehicle& v : game::nearbyVehicles(kScanRadius, kScanMax)) c.push_back(v);
    for (const Vehicle& v : c)
        if (isPersonal(v)) return v;
    return Vehicle{};
}

// Every look: the waypoint off once you're in the car it was set for (when it's still ours), the game's personal vehicle
// found and put on the list.
void look(double now) {
    const Vehicle veh = game::vehicle();
    if (g_marked.valid() && (veh == g_marked || !game::exists(g_marked))) {
        if (veh == g_marked && g_markOurs && HUD::IS_WAYPOINT_ACTIVE() && flat(MAP::_GET_WAYPOINT_COORDS(), g_markAt) < kWaypointMatch)
            HUD::SET_WAYPOINT_OFF();
        if (veh == g_marked) util::log("my car: you're in it");
        g_marked = Vehicle{};
        g_markOurs = false;
    }
    // Got out of one of your cars: its parts are read again (a mod shop visit, a new paint job), while it's still there.
    if (g_wasIn.valid() && g_wasIn != veh)
        if (Car* c = byLive(g_wasIn)) keep(*c, "you got out");
    g_wasIn = byLive(veh) && game::driverSeat() ? veh : Vehicle{};
    const bool wide = now >= g_nextScan;
    if (wide) g_nextScan = now + kScanEvery;
    const Vehicle pv = findPersonal(wide);
    if (!pv.valid() || byLive(pv)) return;
    const uint64_t model = game::modelOf(pv);
    if (!model) return;
    // The game's personal vehicle: the entry it had before (the game's, the same model, not in the world), else a new one.
    Car* c = nullptr;
    for (Car& x : g_cars)
        if (x.game && x.model == model && !game::exists(x.live)) { c = &x; break; }
    if (!c) {
        if (int(g_cars.size()) >= kMaxCars) return;
        g_cars.push_back(Car{});
        c = &g_cars.back();
        c->id = g_nextId++;
        c->model = model;
        c->game = true;
        util::log("my car: the game's personal vehicle %s (0x%016llX) added to your cars", nameOf(model).c_str(), (unsigned long long)model);
        util::notify("%s (your personal vehicle) added to Request My Car", nameOf(model).c_str());
    }
    c->live = pv;
    if (veh == pv && game::driverSeat()) g_wasIn = pv;
    keep(*c, "the game's personal vehicle");
    if (g_page >= 0 && ui::isOpen() && ui::currentMenu() == g_page) ui::refresh();
}

// ---- remaking a gone car (worker fiber) ----
void remake(uint32_t id, uint64_t key, Parts parts, Spot s, std::string name) {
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
    if (Car* c = byId(id)) c->live = v;
    mark(v, true);
    g_making = false;
    const Vector3 at = game::coords(v);
    util::log("my car: %s made at (%.1f, %.1f, %.1f) (asked (%.1f, %.1f, %.1f), on its wheels %d)", name.c_str(), at.x, at.y, at.z,
              s.at.x, s.at.y, s.at.z, onWheels);
    util::notify("%s is waiting %.0f m away, marked on the map", name.c_str(), game::dist(at, game::coords(game::me())));
}
}  // namespace

void request(uint32_t id) {
    if (!g_read) load();
    if (g_making) return util::notify("Your car is already on its way");
    Car* entry = byId(id);
    if (!entry) return util::notify("No car picked: add the car you're in, or get in your personal car once (the teal car on the map)");
    const int mission = weatherfix::missionNow();
    if (mission == 1) return util::notify("Request My Car can't be used during a mission");
    const Ped me = game::me();
    if (!game::exists(me)) return;
    const Vector3 at = game::coords(me);
    const Vehicle in = game::vehicle();
    const int interior = INTERIOR::GET_INTERIOR_FROM_ENTITY(me);
    const bool water = ENTITY::IS_ENTITY_IN_WATER(me) || PED::IS_PED_SWIMMING(me);
    const uint64_t model = entry->model;
    const std::string name = nameOf(model);
    util::log("my car: asked for %s (0x%016llX) at (%.1f, %.1f, %.1f) (interior 0x%X, water %d, mission %d); in the world %d", name.c_str(),
              (unsigned long long)model, at.x, at.y, at.z, unsigned(interior), water, mission, game::exists(entry->live));
    if (interior != 0 && !in.valid()) return util::notify("Go outside first: no car can come in here");
    if (water && !in.valid()) return util::notify("Get out of the water first");

    Vehicle car = game::exists(entry->live) && !ENTITY::IS_ENTITY_DEAD(entry->live) ? entry->live : Vehicle{};
    if (!car.valid() && entry->game) {  // the game's car may be about without us having seen it yet
        const Vehicle pv = findPersonal(true);
        if (pv.valid() && game::modelOf(pv) == model && !byLive(pv)) {
            entry->live = car = pv;
            keep(*entry, "the game's personal vehicle");
        }
    }
    if (car.valid() && heldByMission(car)) return util::notify("%s is part of a mission right now", name.c_str());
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
    const Parts parts = entry->parts;
    g_making = true;
    util::log("my car: %s is gone; made again at (%.1f, %.1f, %.1f) with %zu slots and %zu parts", name.c_str(), s.at.x, s.at.y, s.at.z,
              parts.slots.size(), parts.parts.size());
    if (!jobs::post("Bringing your car", [id, model, parts, s, name] { remake(id, model, parts, s, name); })) {
        g_making = false;
        return;
    }
    util::notify("%s is on its way", name.c_str());
}

void request() {
    if (!g_read) load();
    if (g_cars.empty()) return util::notify("No cars yet: add the car you're in, or get in your personal car once (the teal car on the map)");
    g_pick = std::max(0, std::min(g_pick, int(g_cars.size()) - 1));
    request(g_cars[size_t(g_pick)].id);
}

namespace {
void addCurrent() {
    if (!g_read) load();
    const Vehicle v = game::vehicle();
    if (!v.valid() || !game::driverSeat()) return util::notify("Sit in the driver's seat of the car to add first");
    if (Car* c = byLive(v)) {
        keep(*c, "added again");
        return util::notify("%s is already one of your cars (its parts are saved again)", nameOf(c->model).c_str());
    }
    if (heldByMission(v)) return util::notify("A mission's car can't be added");
    if (int(g_cars.size()) >= kMaxCars) return util::notify("Your list is full (%d cars): remove one first", kMaxCars);
    Car c;
    c.model = game::modelOf(v);
    if (!c.model) return;
    c.id = g_nextId++;
    c.live = v;
    c.game = isPersonal(v);
    g_cars.push_back(c);
    g_pick = int(g_cars.size()) - 1;
    g_wasIn = v;
    keep(g_cars.back(), "added");
    util::notify("%s added to your cars", nameOf(c.model).c_str());
    ui::refresh();
}

void removePick() {
    if (g_cars.empty()) return;
    g_pick = std::max(0, std::min(g_pick, int(g_cars.size()) - 1));
    const std::string n = label(size_t(g_pick));
    g_cars.erase(g_cars.begin() + g_pick);
    g_pick = std::max(0, std::min(g_pick, int(g_cars.size()) - 1));
    save();
    util::log("my car: %s removed from your cars", n.c_str());
    util::notify("%s removed from your cars", n.c_str());
    ui::refresh();
}

void buildPage(ui::Menu& m) {
    if (!g_read) load();
    if (g_cars.empty()) {
        m.info("No Cars Yet", "Your personal vehicle (the teal car on the map) is added by itself once it's near you. Any other car: "
               "sit in it and press Add the Car I'm In.");
    } else {
        std::vector<std::string> names;
        for (size_t i = 0; i < g_cars.size(); ++i) names.push_back(label(i));
        g_pick = std::max(0, std::min(g_pick, int(g_cars.size()) - 1));
        m.list("Car", &g_pick, names, "Pick a car, then press Enter (or Bring It) to have it brought to a road near you, marked on "
               "the map. Free.")
            .onEnter([] { request(); })
            .noSave();
        m.action("Bring It", "Brings the car picked above to a road near you, out of sight, and marks it; made again with its parts "
                 "if it's gone. Free; not during missions.", [] { request(); });
    }
    m.action("Add the Car I'm In", "Adds the car you're sitting in to your cars, with its parts (any car: one you bought, "
             "modded or like).", [] { addCurrent(); });
    if (!g_cars.empty())
        m.action("Remove Picked Car", "Takes the car picked above off your list (the car itself stays where it is).",
                 [] { removePick(); });
    m.info("Your Cars", "Kept between game sessions in Aerosine\\my_cars.ini.",
           [] { return util::fmt("%zu / %d", g_cars.size(), kMaxCars); });
}
}  // namespace

void addRow(ui::Menu& m) {
    g_page = ui::create("Request My Car");
    ui::get(g_page).remember = false;
    ui::get(g_page).rebuild = buildPage;
    m.link("Request My Car", g_page, "Pick one of your cars and it's brought to a road near you, out of sight, and marked on the "
           "map. Free. Your personal vehicle is added by itself; add any other car you sit in.")
        .val([] {
            if (!g_read) load();
            if (g_making) return i18n::tr("On its way");
            if (g_cars.empty()) return i18n::tr("None yet");
            return util::fmt(i18n::tr("%zu cars").c_str(), g_cars.size());
        });
}

void tick(double now) {
    if (!g_read) load();
    if (now < g_nextLook) return;
    g_nextLook = now + kLookEvery;
    look(now);
}

}  // namespace aeromycar
