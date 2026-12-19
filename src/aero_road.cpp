// Aerosine - Clear Road (2026-12-19): while you drive at or above a speed, traffic ahead of you doesn't swerve, change lane
// or pull out into your path.
//
// How: every 0.2 s the cars ahead of you (in front, within about 2.5 s of travel plus 30 m, up to 9 m to either side) with
// an AI driver are watched; every frame, each watched car's sideways speed relative to your heading is read. A car moving
// toward your line (a lane change, a swerve, a car pulling out of a side road or crossing) has that sideways part taken out
// of its velocity, so it holds its lane; one that already got part-way across (within 3.4 m of your line, a lane width) in
// the last 2 s is eased back out at 1.2 m/s. Its forward speed is never touched, and a car already driving in your lane,
// straight ahead, is left alone (you overtake it). Each watched driver is also made less reckless (_SET_DRIVER_RECKLESSNESS
// 0). Never touched: police and emergency cars with the siren on, a story mission's own cars, Aerosine's own spawns.
//
// The game's AI isn't changed (GTA V's driving-style flags aren't known to mean the same in GTA VI), only the car's
// movement, so traffic goes back to normal the moment you slow down or switch it off.
//
// Research: the game has a scripted swerve native (_TRIGGER_SCRIPTED_VEHICLE_SWERVE, 0xDC8C88C37BC1E494). While Clear Road is
// on, calls to it by the game's scripts are counted and logged (ViceHook's nativeWatch), to learn whether the swerves at you
// are scripted.
// UI fiber (tick, rows); the watcher runs on the game's script threads and only stores atomics.
#include "aero_road.h"

#include "kerosene.h"

#include <atomic>
#include <cmath>
#include <iterator>

namespace aeroroad {
namespace {
constexpr uint64_t kSpeedVector = 0x95BE623A0D24F67Eull;  // GET_ENTITY_SPEED_VECTOR (entity, relative)
constexpr uint64_t kReckless = 0x5C14911DCD0BCDF9ull;     // _SET_DRIVER_RECKLESSNESS (ped, float)
constexpr uint64_t kSwerve = 0xDC8C88C37BC1E494ull;       // _TRIGGER_SCRIPTED_VEHICLE_SWERVE
constexpr uint32_t kPopMission = 7;                       // GET_ENTITY_POPULATION_TYPE: a mission's own (world.cpp)

constexpr double kScanEvery = 0.2;
constexpr float kSideMax = 9.f;       // watched up to this far to either side of your line (m)
constexpr float kLane = 3.4f;         // a car within this of your line, flagged, is eased back out (m)
constexpr float kInLane = 1.3f;       // a car this close to your line, unflagged, is traffic in your lane (left alone)
constexpr float kToward = 0.35f;      // sideways speed toward your line that counts as cutting in (m/s)
constexpr float kEaseOut = 1.2f;      // how fast a flagged car is eased back out (m/s)
constexpr double kFlagFor = 2.0;      // a car seen cutting in stays flagged this long (s)
constexpr int kMaxWatched = 24;

const char* const kSpeeds[] = {"Any speed", "40 km/h", "60 km/h", "80 km/h", "100 km/h", "130 km/h"};
constexpr float kSpeedKmh[] = {0.f, 40.f, 60.f, 80.f, 100.f, 130.f};

bool g_on = false;
int g_speed = 2;  // 60 km/h
bool g_active = false;  // on, and you're driving fast enough (for the log)
double g_nextScan = 0;

struct Watched {
    Vehicle car;
    Ped driver;
    double flaggedUntil = 0;
    bool calmed = false;
};
std::vector<Watched> g_watch;
int g_held = 0;  // cars held in their lane since it went active (for the log)

// The swerve watcher (game script threads): only atomics.
std::atomic<uint32_t> g_swerves{0};
std::atomic<uint64_t> g_swerveArg0{0}, g_swerveArg1{0};
uint32_t g_swervesLogged = 0;
bool g_watchTried = false;

void swerveWatcher(uint64_t, const uint64_t* args, int argc, const uint64_t*) {
    g_swerveArg0.store(argc > 0 ? args[0] : 0, std::memory_order_relaxed);
    g_swerveArg1.store(argc > 1 ? args[1] : 0, std::memory_order_relaxed);
    g_swerves.fetch_add(1, std::memory_order_relaxed);
}

void watchSwerves() {
    if (g_watchTried) return;
    g_watchTried = true;
    using WatchFn = BOOL (*)(uint64_t, NativeWatcher);
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    auto watch = vh ? reinterpret_cast<WatchFn>(reinterpret_cast<void*>(GetProcAddress(vh, "nativeWatch"))) : nullptr;
    const bool ok = watch && watch(kSwerve, &swerveWatcher);
    util::log("clear road: watching the game's scripted swerves: %s", ok ? "yes" : "no (ViceHook can't watch it)");
}

Vector3 velocity(const Entity& e) { return vh::invoke<Vector3>(kSpeedVector, e, FALSE); }

bool skip(const Vehicle& c, const Ped& driver, const Ped& me) {
    if (!driver.valid() || driver == me || PED::IS_PED_A_PLAYER(driver)) return true;
    if (VEHICLE::IS_VEHICLE_SIREN_ON(c)) return true;
    if (game::spawnedByKerosene(c)) return true;
    return ENTITY::GET_ENTITY_POPULATION_TYPE(c) == kPopMission;
}

// Where `p` is from you: ahead along your heading `f`, and to the side along `r`.
void frame(Vector3 me, Vector3 f, Vector3 r, Vector3 p, float* ahead, float* side) {
    const float dx = p.x - me.x, dy = p.y - me.y;
    *ahead = dx * f.x + dy * f.y;
    *side = dx * r.x + dy * r.y;
}

void scan(const Vehicle& mine, Vector3 at, Vector3 f, Vector3 r, float speed, const Ped& me) {
    const float reach = 30.f + speed * 2.5f;
    std::vector<Watched> next;
    for (const Vehicle& c : game::nearbyVehicles(reach + 10.f, 64)) {
        if (int(next.size()) >= kMaxWatched) break;
        if (c == mine || !game::exists(c) || ENTITY::IS_ENTITY_DEAD(c)) continue;
        float ahead = 0, side = 0;
        frame(at, f, r, game::coords(c), &ahead, &side);
        if (ahead < 1.5f || ahead > reach || std::fabs(side) > kSideMax) continue;
        const Ped driver = VEHICLE::GET_PED_IN_VEHICLE_SEAT(c, -1);
        if (skip(c, driver, me)) continue;
        Watched w;
        w.car = c;
        w.driver = driver;
        for (const Watched& o : g_watch)
            if (o.car == c) { w.flaggedUntil = o.flaggedUntil; w.calmed = o.calmed; }
        if (!w.calmed) {
            vh::invoke<void>(kReckless, driver, 0.0f);
            w.calmed = true;
        }
        next.push_back(w);
    }
    g_watch.swap(next);
}

void hold(double now, Vector3 at, Vector3 f, Vector3 r) {
    for (Watched& w : g_watch) {
        if (!game::exists(w.car)) continue;
        float ahead = 0, side = 0;
        frame(at, f, r, game::coords(w.car), &ahead, &side);
        if (ahead < 1.0f) continue;  // beside or behind you now
        Vector3 v = velocity(w.car);
        const float vs = v.x * r.x + v.y * r.y;  // sideways, + to your right
        const bool toward = (side > 0 && vs < -kToward) || (side < 0 && vs > kToward);
        const bool flagged = now < w.flaggedUntil;
        // Traffic already in your lane and not moving across is left alone.
        if (!flagged && std::fabs(side) < kInLane && !toward) continue;
        float want = vs;
        if (toward) {
            if (!flagged) ++g_held;
            w.flaggedUntil = now + kFlagFor;
            want = 0.f;
        }
        if (now < w.flaggedUntil && std::fabs(side) < kLane) want = side >= 0 ? kEaseOut : -kEaseOut;
        if (want == vs) continue;
        v.x += r.x * (want - vs);
        v.y += r.y * (want - vs);
        ENTITY::SET_ENTITY_VELOCITY(w.car, v);
    }
}

void setActive(bool a) {
    if (a == g_active) return;
    g_active = a;
    if (a) {
        g_held = 0;
    } else {
        util::log("clear road: idle (held %d car(s) in their lane)", g_held);
        g_watch.clear();
    }
}
}  // namespace

void addVehicleRows(int vehicleMenu) {
    std::vector<std::string> speeds(std::begin(kSpeeds), std::end(kSpeeds));
    ui::get(vehicleMenu)
        .toggle("Clear Road", &g_on, "While you drive fast, traffic ahead can't swerve, change lane or pull out into your path: "
                "cars moving toward your line are held in their lane. Cars already in your lane, and police with sirens, are "
                "left alone.", [] {
                    util::log("clear road: %s (from %s)", g_on ? "on" : "off", kSpeeds[g_speed]);
                    if (!g_on) setActive(false);
                })
        .exp()
        .list("Clear Road From", &g_speed, speeds, "The speed you drive at from which Clear Road holds traffic.");
}

void tick(double now) {
    if (!g_on) return;
    watchSwerves();
    const uint32_t sw = g_swerves.load(std::memory_order_relaxed);
    if (sw != g_swervesLogged && now >= g_nextScan) {
        util::log("clear road: the game's scripts triggered %u scripted swerve(s) so far (last args %llX, %llX)", sw,
                  (unsigned long long)g_swerveArg0.load(), (unsigned long long)g_swerveArg1.load());
        g_swervesLogged = sw;
    }
    const Ped me = game::me();
    const Vehicle mine = game::vehicle();
    if (!game::exists(me) || !mine.valid() || !game::driverSeat()) return setActive(false);
    const float speed = ENTITY::GET_ENTITY_SPEED(mine);
    if (speed * 3.6f < kSpeedKmh[g_speed < 0 || g_speed > 5 ? 2 : g_speed]) return setActive(false);
    setActive(true);
    const Vector3 at = game::coords(mine);
    Vector3 f = ENTITY::GET_ENTITY_FORWARD_VECTOR(mine);
    const float len = std::hypot(f.x, f.y);
    if (len < 0.01f) return;
    f.x /= len;
    f.y /= len;
    f.z = 0;
    const Vector3 r = game::vec(f.y, -f.x, 0.f);  // to your right
    if (now >= g_nextScan) {
        g_nextScan = now + kScanEvery;
        scan(mine, at, f, r, speed, me);
    }
    hold(now, at, f, r);
}

void reset() {
    g_on = false;
    setActive(false);
}

}  // namespace aeroroad
