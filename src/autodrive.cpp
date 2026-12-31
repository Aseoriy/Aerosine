// Kerosene - Auto Drive: the vehicle you're driving takes you somewhere by itself.
//
// 0.11.0, from akarakalp's pull request #94 (cars checked in game by its author; boats, helicopters and planes not yet).
// Changes from #94: arriving where the game itself clears the waypoint (as GTA does on arrival) is an arrival, not
// "the waypoint was removed" with the car left rolling at speed; a pad takes the wheel back too (left stick or either
// trigger), not only the keyboard; Turn Everything Off and Unload stop it (the game's drive task outlived Kerosene);
// saving speed and style keeps settings.ini's header; Drive to Saved Location shows live distances.
//
// The player ped gets the game's own drive task (TASK_VEHICLE_DRIVE_TO_COORD, the call Menyoo's Auto Drive uses in GTA V)
// with a cruise speed and a driving style: the game's own driver AI does the driving. The natives are in this build's
// table, but their arguments are GTA V's. Everything it starts it also stops: on arrival, when you press a driving key,
// leave the vehicle, change vehicles, die, or press the hotkey / Stop again.
//
// A car goes to the road node nearest the target (a point off the road left the task circling), slows down on the last
// stretch and rolls to a stop. Standing still behind another vehicle (a red light, a queue) is waiting, not stuck; stuck
// with nothing behind, it backs up a little before it tries again. Speed and style apply at once while driving and are
// kept in settings.ini (auto_drive_speed, auto_drive_style). Targets: the map waypoint (followed when you move it), a
// saved location, or any of the named places; or none (Cruise Around: TASK_VEHICLE_DRIVE_WANDER). Boats
// (TASK_BOAT_MISSION), helicopters (TASK_HELI_MISSION, lands at the end) and planes (TASK_PLANE_MISSION) get the game's
// own pilot tasks with GTA V's arguments: not yet checked in game (the menu says so).
//
// 0.14.0: a car follows the GPS route to the waypoint, the line the map draws, turns included (before, the drive task
// was given only the road node by the waypoint and took its own way there, the wrong way at times). Two pull requests
// fixed this: D-E-N-U's #229 and chendaleiQ's #181. #229's way is used. The cruise task (TASK_VEHICLE_DRIVE_WANDER) with
// driving flag 0x4000000 takes the player's GPS route and drives along it: the game's own auto drive (vehicle mission 9;
// the flag is kept in the task at +0x140, read by the task's update at 0x1449FFB20 on 1.0.2.1). Natives only, checked in
// game by D-E-N-U (Calm and Fast, as Lucia). #181 read the GPS route out of the game's memory four times a second and
// aimed a drive task 100 m along it (not run in game by its author, and tied to one build's layout): not taken. Its
// recovery idea is: the game's route-following has no answer when there's no route (a pin no road reaches: it just
// cruises) or once it's past the route's end (it cruises on), so the progress is watched (lostWay), and a car that keeps
// moving without getting closer, or drives off again near the end, goes to the road node by the waypoint the old way.
// Also from #181: after backing out of a spot it got stuck in, the waypoint and the arrival are checked before the task
// is given again; a style changed while driving picks the target again (Off-Road goes to the point itself, not its road
// node). Changes from #229: Off-Road keeps its own way (the shortest, across fields), not the GPS line. In game (0.14.0,
// 200 km/h in the city) Off-Road's straight line ran into everything and got stuck: stuck twice on a trip, or 45 s of
// driving without getting closer, and it goes by road for the rest of the way (byRoad), along the GPS route to a
// waypoint. A speed change goes to the running task instead of giving it again, and a style change is applied once.
//
// 0.15.5, from a test drive (Aggressive, 90 km/h: turns taken wide over the grass and missed, a lap round the block to get
// back, over a kerb into people and a restaurant, into a pole while overtaking) and the game's own code (1.0.2.1):
//  - The driving flags are the ones the game's scripts give the companion who drives you fast (0x180017), plus "go round objects".
//    Without 1 and 2 the driver never brakes for cars or people; 0x100 turns its road-edge checks off; 8 skips slowing down for
//    its own swerves (0x30EFB60, 0x51ABE7). Off-Road keeps the old ones.
//  - Second drive: with 1 it kept far behind everyone and waited with them at lights (90 km/h set, 50 to 60 driven; #351). So Fast and
//    Aggressive are without 1, and Kerosene slows down for the vehicles ahead itself, late and only when it would hit them
//    (driverules::traffic). After a moment behind something that stands they may use the other side of the road (0x200) to get round it.
//  - The cruise speed is lowered in time for the bends of the GPS route (autodrive_rules.h; the route is read from the game's
//    memory, read only: chendaleiQ's #181, engine::world::waypointRoute), and below 10 m/s away from the route: over that the
//    game only plans a way on in the direction the car goes (0x126AAC5), the lap round the block.
//  - The unnamed native 0x1B9C1D158B720C17 (vehicle, braking, throttle, corner speed: +0xCD0, +0xCD4, +0xCD8 of the vehicle's
//    driver data, read by its bend limit at 0x82B930): the game itself gives 0.8 for careful driving.
//  - After a hit it goes on slowly for a moment; what it does is in the log ("autodrive:", every 5 s, and the last 3 s before a hit).
// UI fiber (vehicles::tick, menu actions, the hotkey).
#include "kerosene.h"
#include "autodrive_rules.h"
#include "engine.h"

namespace vautodrive {
namespace {
// GTA V driving-style flags (the task's int); the log line says which a style has. GTA V's bits used here: 1 stop behind other
// vehicles, 2 stop for people, 4 swerve round moving ones, 8 go round standing and slow ones, 32 go round objects, 128 stop at
// red lights, 256 go off-road when avoiding, 512 drive into oncoming traffic, 0x40000 use shortcut links, 0x80000 change lanes
// to overtake, 0x200000 use switched-off nodes (dirt tracks, closed roads), 0x400000 prefer a navmesh route (across open
// ground), 0x40000000 join the road in its direction. D-E-N-U tried some in GTA VI (#229) and they do the same: 1 and 0x40000000
// keep the car behind others, 8 takes it round standing and slow ones, 0x80000 overtakes.
// 0x10 steers round people; 0x100000 is in every flag set the game's scripts give a driver (what it does isn't known).
// 0.15.5: Fast had neither 1 nor 8, so it drove into whoever was in front (#572). Aggressive was GTA V's "rushed" (0x400C0025)
// with 1 and 0x40000000, and waited behind whoever stopped at a light (#351; akarakalp's #420 took out the 1). Now see the top.
constexpr int kStopBehind = 0x1, kStopPeople = 0x2, kSwerve = 0x4, kGoRound = 0x8, kRoundPeople = 0x10, kObjects = 0x20, kLights = 0x80,
              kOffRoad = 0x100, kOncoming = 0x200, kShortcuts = 0x40000, kOvertake = 0x80000, kScripts = 0x100000, kAnyRoad = 0x200000,
              kNavmesh = 0x400000;
constexpr int kEvery = kGoRound | kObjects | kShortcuts | kOvertake;  // Calm's and Off-Road's, as before
constexpr int kQuick = kStopPeople | kSwerve | kRoundPeople | kObjects | kOvertake | kScripts;
// grip: how the bends of the route are taken; corner: the game's own bend limit, times this; patience: seconds behind something that stands
// before it goes round it (0: it waits); push: how it brakes for vehicles (0: the game's driver does); rise: how quickly it speeds up again
// after a limit, m/s a check
struct Style { const char* name; int flags; float aggression; bool road; driverules::Grip grip; float corner; double patience; driverules::Push push; float rise; };
const Style kStyles[] = {
    {"Calm (obeys traffic)", kEvery | kStopBehind | kStopPeople | kLights, 0.0f, true, {4.0f, 2.5f}, 0.8f, 0, {0, 0}, 0.75f},  // stops at lights, keeps to its lane
    {"Fast (avoids traffic)", kQuick, 0.5f, true, {5.0f, 3.5f}, 0.8f, 2.0, {4.0f, 2.5f}, 1.0f},  // overtakes and goes round traffic, ignores lights
    {"Aggressive (rushed)", kQuick, 1.0f, true, {7.5f, 5.5f}, 0.9f, 0.75, {6.5f, 4.0f}, 1.5f},  // the same, faster round bends and past whoever stands
    {"Off-Road (shortest way)", kEvery | kSwerve | kOffRoad | kOncoming | kAnyRoad | kNavmesh, 1.0f, false, {7.5f, 4.5f}, 1.0f, 0, {0, 0}, 1.5f},  // straight at it, across fields
};
static_assert((kEvery | kStopBehind | kStopPeople | kLights) == 786603 && ((kQuick & ~kObjects) | kStopBehind) == 0x180017, "GTA V's own number, and GTA VI's scripts'");
constexpr int kStyleCount = int(sizeof kStyles / sizeof *kStyles);
constexpr float kArrive = 15.f;      // metres (flat) from the destination: you're there (cars, boats)
constexpr float kArriveAir = 60.f;   // aircraft: close enough to land / hand back
constexpr float kSlowDown = 80.f;    // the last stretch: no faster than kSlowKmh
constexpr int kSlowKmh = 40;
constexpr int kPlaneMinKmh = 250;    // below this a plane stalls
constexpr float kRetarget = 25.f;    // the waypoint moved this far: go to the new one
constexpr float kSnapMax = 120.f;    // a road node further than this from the target isn't used
constexpr double kCheckEvery = 0.25;
constexpr double kGrace = 1.0;       // driving keys are ignored this long after the start (the key that started it)
// Standing still this long while far away: back up, then the task again. Calm waits at red lights and in traffic, so it
// gets much longer (4 s backed it up at every light in the first test).
constexpr double kStuckAfter = 5.0;       // 0.15.5: 8 before; Fast and Aggressive have no lights to wait at
constexpr double kStuckOther = 8.0;       // boats; aircraft twice that
constexpr double kStuckAfterHit = 2.0;    // it just hit something: it isn't waiting for anyone
constexpr double kStuckAfterCalm = 25.0;
constexpr double kReverseFor = 1.5, kReverseMore = 0.7;  // and this much longer each time it's stuck again in the same spot
constexpr double kQueueMax = 45.0;  // behind another vehicle: waited this long, the task is given again (no reversing)
constexpr double kQueueQuick = 7.0;  // the same for Fast and Aggressive, which go round it before; then they back up for room to do it
constexpr int kMaxRetries = 5;
constexpr float kOffRoute = 20.f;    // metres from the route's line (a wide road has lanes 15 m from it): lost it
constexpr float kSlowly = 30 / 3.6f; // away from the route and after a hit; under 10 m/s the game plans turning round too
constexpr float kPassing = 45 / 3.6f;
constexpr float kPullOut = 3.f;       // going round: enough to steer out from behind it
constexpr float kLook = 70.f;        // vehicles this near are looked at
constexpr int kLogLines = 200;       // a trip
constexpr double kLandFor = 40.0;    // a helicopter gets this long to land
// Following the GPS route (0.14.0): moving this long without getting kProgressStep closer means no route to follow; on the
// last stretch, kPastEnd further than the closest it came means it drove past the route's end.
constexpr double kNoProgressFor = 45.0;
constexpr double kNoProgressRoute = 90.0;  // with the route read: a new way round takes longer, and its length says whether it's getting there
constexpr float kProgressStep = 25.f;
constexpr float kPastEnd = 40.f;
constexpr int kGpsRoute = 0x4000000;  // driving flag: the cruise task follows the player's GPS route (D-E-N-U, #229; 1.0.2.1)

constexpr uint64_t kClosestNode = 0x34DBCCABDC3002B3ull;
constexpr uint64_t kDriverAbility = 0xFBD03A3C4E6A0057ull;
constexpr uint64_t kDriverAggression = 0x35EFB1C358CE09F7ull;
constexpr uint64_t kWander = 0x62CC82FFB7FEBD6Aull;
constexpr uint64_t kDriverTune = 0x1B9C1D158B720C17ull;  // (vehicle, braking, throttle, corner speed), see the top
constexpr uint64_t kBoatMission = 0xED8319C0EA379FECull;
constexpr uint64_t kHeliMission = 0x785D414B252FD61Eull;
constexpr uint64_t kPlaneMission = 0xAB17C477DC8FC32Eull;
constexpr int kMissionGoto = 4, kMissionLand = 20;  // GTA V's eVehicleMission

enum class Kind { Car, Boat, Heli, Plane };
enum class Target { Waypoint, Fixed, Wander };
enum class Phase { Off, Driving, Reversing, Stopping, Landing };

Phase g_phase = Phase::Off;
Kind g_kind = Kind::Car;
Target g_target = Target::Waypoint;
std::string g_label;                       // the place's name (Fixed)
int g_speedKmh = 90;
int g_style = 0;
int g_savedSpeed = -1, g_savedStyle = -1;  // what settings.ini has
bool g_loaded = false;
bool g_slow = false;                       // on the last stretch (cruise speed lowered)
Vehicle g_car;
Vector3 g_wp{};                            // the target: the waypoint or the place
Vector3 g_dest{};                          // where the task goes: the road node nearest it (cars), else the target
double g_next = 0, g_since = 0, g_stillSince = -1, g_phaseUntil = 0;
int g_retries = 0;
bool g_gpsOff = false;                     // this target: the GPS route didn't take it closer, so the road node instead
bool g_offRoadOff = false;                 // this target: Off-Road didn't get through, so by road (Fast's way) instead
int g_stuckTimes = 0;                      // this target: how many times it got stuck (Off-Road gives up on the second)
double g_restyleAt = 0;                    // a style picked while driving: applied then (once, after the last press)
float g_closest = 0, g_progressRef = 0;    // the closest it came, and the distance progress is measured from
double g_noProgress = 0, g_progressAt = 0; // seconds moving without progress, and when that was last counted
float g_routeRef = 0;                      // the same as g_progressRef, by the route's own length (0: not read yet)
// The speed control (govern): the cruise speed it has, the limit now, and what sets it.
float g_given = 0, g_limit = driverules::kNoLimit;
const char* g_why = "";
driverules::Ahead g_ahead;
driverules::Traffic g_traffic;
driverules::Patience g_patience;
driverules::Away g_away;
bool g_pushing = false;                    // going round whoever stands ahead: the task may use the other side of the road now
bool g_wasAhead = false;                   // a vehicle stood ahead at the last check
bool g_tuned = false;                      // kDriverTune given to g_car
float g_speedWas = 0;                      // at the last check
double g_checkWas = 0;                     // when that was
double g_easyUntil = 0, g_hitAt = -100;    // slowly until then (after a hit, after backing out)
struct Moment { double t; float speed, given, off, x, y; const char* why; };
Moment g_last[12] = {};                    // the last 3 s, for the log
int g_lastN = 0, g_logged = 0;
double g_logAt = 0;
std::string g_query;                       // Drive to a Place: what you typed
int g_savedMenu = -1, g_placesMenu = -1;

std::wstring iniPath() { return util::dataDir() + L"settings.ini"; }

void loadSettings() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    if (ini.load(iniPath())) {
        g_speedKmh = std::max(30, std::min(200, ini.geti("auto_drive_speed", g_speedKmh)));
        g_style = std::max(0, std::min(kStyleCount - 1, ini.geti("auto_drive_style", g_style)));
    }
    g_savedSpeed = g_speedKmh;
    g_savedStyle = g_style;
}

void saveSettings() {
    if (g_speedKmh == g_savedSpeed && g_style == g_savedStyle) return;
    util::Ini ini;
    ini.load(iniPath());  // keep everything else
    ini.seti("auto_drive_speed", g_speedKmh);
    ini.seti("auto_drive_style", g_style);
    if (ini.save(iniPath(), "# Aerosine settings (written by the menu; safe to edit while the game is closed)\n")) {
        g_savedSpeed = g_speedKmh;
        g_savedStyle = g_style;
        settingsm::save();  // puts settings.ini's own header back (it keeps the auto_drive_* keys)
    }
}

const Style& style() { return kStyles[std::max(0, std::min(g_style, kStyleCount - 1))]; }

float flatDist(Vector3 a, Vector3 b) {
    const float dx = a.x - b.x, dy = a.y - b.y;
    return std::sqrt(dx * dx + dy * dy);
}

bool driving(const Ped& me, const Vehicle& v) {
    return game::exists(v) && VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == me;
}

bool waypointNow(Vector3* out) {
    if (!HUD::IS_WAYPOINT_ACTIVE()) return false;
    *out = MAP::_GET_WAYPOINT_COORDS();
    return std::isfinite(out->x) && std::isfinite(out->y);
}

// What the vehicle is, from Kerosene's model list (its category) and the game's boat check.
Kind kindOf(const Vehicle& v) {
    const uint64_t key = game::modelOf(v);
    if (const models::Model* m = models::find(models::VEHICLES, key)) {
        if (m->category == "Helicopters") return Kind::Heli;
        if (m->category == "Planes") return Kind::Plane;
        if (m->category == "Boats") return Kind::Boat;
    }
    if (game::modelIsBoat(key)) return Kind::Boat;
    return Kind::Car;
}

const char* kindName(Kind k) {
    switch (k) {
        case Kind::Boat: return "Boat";
        case Kind::Heli: return "Helicopter";
        case Kind::Plane: return "Plane";
        default: return "Car";
    }
}

bool air() { return g_kind == Kind::Heli || g_kind == Kind::Plane; }

// The road node nearest the target (the drive task keeps to roads: a point off them it can't reach). The waypoint's
// height is often 0 (the map has none), so the probe tries it at the car's height too.
Vector3 roadNear(const Vector3& wp, float carZ) {
    if (!game::nativeOk(kClosestNode)) return wp;
    Vector3 best = wp;
    float bestD = kSnapMax;
    for (float z : {wp.z, carZ}) {
        alignas(16) float pos[8] = {};
        alignas(16) float hdg[4] = {};
        const Vector3 probe = game::vec(wp.x, wp.y, z);
        if (!PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(probe, reinterpret_cast<Any>(pos), reinterpret_cast<Any>(hdg), 1, 3.0f, FALSE))
            continue;
        if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) continue;
        const Vector3 node = game::vec(pos[0], pos[1], pos[2]);
        const float d = flatDist(node, wp);
        if (d < bestD) bestD = d, best = node;
    }
    return best;
}

// The speed you set (less on the last stretch), without the limits of the road ahead.
float wanted() {
    int kmh = g_slow ? std::min(g_speedKmh, kSlowKmh) : g_speedKmh;
    if (g_kind == Kind::Plane) kmh = std::max(kmh, kPlaneMinKmh);
    return float(kmh) / 3.6f;
}
float cruise() { return std::min(wanted(), g_limit); }

float arriveAt() { return air() ? kArriveAir : kArrive; }

// By road: a road style, or Off-Road that didn't get through (then with Fast's flags: it keeps your speed, goes round
// traffic and runs lights, as close to Off-Road's hurry as a road style gets).
bool roadNow() { return style().road || g_offRoadOff; }
const Style& driveStyle() { return g_offRoadOff ? kStyles[1] : style(); }
// The waypoint by its GPS route: cars, by road, until the route stopped taking it closer.
// Boats and aircraft keep the flags they had: 0.15.5's are for the road.
int flagsNow() {
    if (g_kind != Kind::Car && (g_style == 1 || g_style == 2)) return kEvery | kSwerve | (g_style == 2 ? kOffRoad | kOncoming | kAnyRoad : 0);
    return driveStyle().flags | (g_pushing ? kOncoming : 0);
}
void tune(const Vehicle& v, float brake, float corner) {
    if (g_kind == Kind::Car && game::nativeOk(kDriverTune)) vh::invoke<void>(kDriverTune, v, brake, 1.0f, corner);
}
// One line of the log, at most kLogLines a trip.
template <typename... T> void note(const char* fmt, T... a) {
    if (g_logged < kLogLines) ++g_logged, util::log(fmt, a...);
}
bool gpsRoute() { return g_kind == Kind::Car && g_target == Target::Waypoint && roadNow() && !g_gpsOff && game::nativeOk(kWander); }

void giveTask(const Ped& me, const Vehicle& v) {
    const Style& s = driveStyle();
    const float speed = cruise();
    const int flags = flagsNow();
    const Vector3 zero{};
    g_given = speed;
    if (game::nativeOk(kDriverAbility)) PED::SET_DRIVER_ABILITY(me, 1.0f);
    if (game::nativeOk(kDriverAggression)) PED::SET_DRIVER_AGGRESSIVENESS(me, s.aggression);
    if (g_kind == Kind::Car) tune(v, 0.8f, s.corner), g_tuned = true;
    if (air() || g_kind == Kind::Boat) VEHICLE::SET_VEHICLE_ENGINE_ON(v, TRUE, TRUE, FALSE);
    if (g_target == Target::Wander) {
        TASK::TASK_VEHICLE_DRIVE_WANDER(me, v, speed, Hash(flags), FALSE);
        TASK::SET_DRIVE_TASK_CRUISE_SPEED(me, speed);
        util::log("autodrive: cruising around at %.0f km/h, style %s (%d)", speed * 3.6f, s.name, flags);
        return;
    }
    switch (g_kind) {
        case Kind::Boat:
            TASK::TASK_BOAT_MISSION(me, v, Entity(), Entity(), g_dest, kMissionGoto, speed, Hash(flags), arriveAt() * 0.5f, 0);
            break;
        case Kind::Heli:
            // GTA V: mission, speed, radius, heading (-1: any), max height, min height, slow-down distance / flags.
            TASK::TASK_HELI_MISSION(me, v, Entity(), Entity(), g_dest, kMissionGoto, speed, 20.f, -1.f, 150, 40.f, 0, zero, zero);
            break;
        case Kind::Plane:
            TASK::TASK_PLANE_MISSION(me, v, Entity(), Entity(), game::vec(g_dest.x, g_dest.y, g_dest.z + 150.f), kMissionGoto, speed,
                                     50.f, -1.f, 300, zero, zero);
            break;
        default:
            if (gpsRoute()) {  // the game's cruise task along the GPS route (see the top of this file)
                TASK::TASK_VEHICLE_DRIVE_WANDER(me, v, speed, Hash(flags | kGpsRoute), TRUE);
                TASK::SET_DRIVE_TASK_DRIVING_STYLE(me, Hash(flags | kGpsRoute));
                TASK::SET_DRIVE_TASK_CRUISE_SPEED(me, speed);
                util::log("autodrive: Car along the GPS route to %.0f, %.0f at %.0f km/h, style %s (%d | GPS 0x4000000)", g_wp.x, g_wp.y,
                          speed * 3.6f, s.name, flags);
                return;
            }
            TASK::TASK_VEHICLE_DRIVE_TO_COORD(me, v, g_dest, speed, 1, 0, flags, kArrive * 0.5f, -1.f);
            TASK::SET_DRIVE_TASK_DRIVING_STYLE(me, Hash(flags));
            TASK::SET_DRIVE_TASK_CRUISE_SPEED(me, speed);
            break;
    }
    util::log("autodrive: %s to %.0f, %.0f, %.0f (target %.0f, %.0f) at %.0f km/h, style %s (%d)", kindName(g_kind), g_dest.x, g_dest.y,
              g_dest.z, g_wp.x, g_wp.y, speed * 3.6f, s.name, flags);
}

void setTarget(const Vector3& wp, const Vector3& carAt) {
    g_wp = wp;
    g_offRoadOff = false;  // a new target (or style): the style you picked first
    g_stuckTimes = 0;
    g_dest = g_kind == Kind::Car && roadNow() ? roadNear(wp, carAt.z) : wp;
    g_slow = false;
    g_gpsOff = false;  // and its GPS route first
    g_closest = g_progressRef = std::min(flatDist(carAt, g_dest), flatDist(carAt, wp));
    g_noProgress = 0, g_progressAt = 0, g_routeRef = 0;
    g_limit = driverules::kNoLimit, g_ahead = {};
}

// Following the GPS route or Off-Road's straight line: true when it stopped taking the car closer (#181's recovery, from
// the distance left rather than a route read from memory). Only time spent moving counts (queues and red lights don't),
// and only 25 m closer is progress, so a detour (a bridge, a one-way street) is allowed 45 s of driving the wrong way.
// Near the end, driving 40 m away again from the closest it came is past the route's end (or circling the point).
bool lostWay(double now, float left, float speed) {
    const double dt = g_progressAt > 0 ? std::min(now - g_progressAt, 1.0) : 0.0;
    g_progressAt = now;
    g_closest = std::min(g_closest, left);
    // 0.15.5: the route's own length says it too, where it's read (a way round a river gets shorter while the waypoint gets further)
    const float route = g_ahead.known ? g_ahead.left : 0;
    // a new way after a missed turn can be longer: measured from there (not counted as getting closer: circling still ends)
    if (route > 0 && (g_routeRef <= 0 || route > g_routeRef + 100.f)) g_routeRef = route;
    const bool closer = left < g_progressRef - kProgressStep, shorter = route > 0 && route < g_routeRef - kProgressStep;
    if (closer) g_progressRef = left;
    if (shorter) g_routeRef = route;
    if (closer || shorter) g_noProgress = 0;
    else if (speed >= 3.f) g_noProgress += dt;
    if (g_noProgress >= (g_routeRef > 0 ? kNoProgressRoute : kNoProgressFor)) {
        util::log("autodrive: %.0f s driving without getting closer (%.0f m left, %.0f m at best)", g_noProgress, left, g_closest);
        return true;
    }
    if (g_closest < kSlowDown && left > g_closest + kPastEnd) {
        util::log("autodrive: driving away again near the end (%.0f m left, %.0f m at best)", left, g_closest);
        return true;
    }
    return false;
}

// Off-Road didn't get through (in a city its straight line runs into buildings, and at speed into everything): by road for
// the rest of this trip, to the waypoint along its GPS route, else to the road by the target. task: give it now (not when
// it backs out of where it got stuck first).
void byRoad(const Ped& me, const Vehicle& v, const Vector3& at, const char* why, bool task) {
    g_offRoadOff = true;
    g_dest = roadNear(g_wp, at.z);
    g_closest = g_progressRef = std::min(flatDist(at, g_dest), flatDist(at, g_wp));
    g_noProgress = 0, g_progressAt = 0, g_routeRef = 0, g_stuckTimes = 0;
    util::log("autodrive: Off-Road %s: by road for the rest of the way", why);
    if (task) giveTask(me, v);
    util::notify(g_target == Target::Waypoint ? "Auto Drive: Off-Road isn't getting through: by road along the GPS route instead"
                                              : "Auto Drive: Off-Road isn't getting through: by road instead");
}

void end(const char* why) {
    if (g_phase == Phase::Off) return;
    g_phase = Phase::Off;
    g_restyleAt = 0;
    const Ped me = game::me();
    if (g_tuned && game::exists(g_car)) tune(g_car, 1.0f, 1.0f);
    g_tuned = false;
    if (why && *why) util::log("autodrive: over (%s)", why);
    if (game::exists(me)) TASK::CLEAR_PED_TASKS(me, FALSE, FALSE);  // not _IMMEDIATELY: that would pull you out of the seat
    g_car = Vehicle();
    if (why && *why) util::notify(why);
}

// Another vehicle within 4.5 m of this point (the spot just ahead of or behind the car).
bool vehicleNear(const Vector3& p) {
    for (const Vehicle& o : game::nearbyVehicles(25.f, 24))
        if (game::dist(game::coords(o), p) < 4.5f) return true;
    return false;
}

// You're driving: a driving key, or on a pad the left stick or either trigger.
bool driveKeyDown() {
    static const int keys[] = {'W', 'A', 'S', 'D', VK_SPACE, VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT};
    for (int k : keys) if (ui::keyDown(k)) return true;
    util::Pad pad{};
    if (util::padFollow(&pad)) {  // 0.14.5 (#341): with pad_input=0 too, the pad still takes the wheel back
        constexpr int kStick = 16000, kTrigger = 60;  // well past the dead zone: a resting stick or finger isn't driving
        if (std::abs(int(pad.lx)) > kStick || std::abs(int(pad.ly)) > kStick || pad.leftTrigger > kTrigger || pad.rightTrigger > kTrigger)
            return true;
    }
    return false;
}

// Speed or style changed in the menu, while driving. A car's speed goes to the task it has (0.14.0: holding Right gave
// the task again every 10 km/h, 12 times in a second, in game, and each one made the driver start over). A style is
// applied once, half a second after the last press (tick), and picks the target again (#181): Off-Road goes to the
// point itself, the others to its road node, the waypoint by its GPS route. Boats and aircraft get their task again.
void applyChange(bool styleChanged = false) {
    saveSettings();
    if (g_phase != Phase::Driving && g_phase != Phase::Reversing) return;
    const Ped me = game::me();
    const Vehicle v = game::vehicle();
    if (!game::exists(me) || !driving(me, v)) return;
    if (styleChanged) {
        g_restyleAt = util::now() + 0.5;
        return;
    }
    if (g_phase != Phase::Driving) return;  // backing out: the task after it has the new speed
    if (g_kind == Kind::Car) TASK::SET_DRIVE_TASK_CRUISE_SPEED(me, g_given = cruise());
    else giveTask(me, v);
}

// Every check while a car drives: what's ahead on the route, how fast that allows, and the running task's cruise speed set to it.
void govern(const Ped& me, const Vehicle& v, const Vector3& at, float speed, double now) {
    const Style& s = driveStyle();
    const Vector3 fwd = ENTITY::GET_ENTITY_FORWARD_VECTOR(v);
    g_ahead = {};
    if (gpsRoute()) {
        std::vector<driverules::Pt> route;
        for (const engine::Vec3& p : engine::world::waypointRoute(toVec3(g_wp))) route.push_back({p.x, p.y});
        g_ahead = driverules::look(route, {at.x, at.y}, {fwd.x, fwd.y}, speed, s.grip);
    }
    g_last[g_lastN++ % 12] = {now, speed, g_given, g_ahead.known ? g_ahead.off : -1.f, at.x, at.y, g_why};
    // (a check that came late, the game standing for a moment, says nothing)
    if (now - g_checkWas < 0.5 && driverules::crashed(g_speedWas, speed)) {
        g_hitAt = now, g_easyUntil = now + 4.0;
        note("autodrive: hit something at %.0f, %.0f: %.0f km/h to %.0f", at.x, at.y, g_speedWas * 3.6f, speed * 3.6f);
        for (int i = std::max(0, g_lastN - 12); i < g_lastN; ++i) {
            const Moment& m = g_last[i % 12];
            note("autodrive:   %.1f s: %.0f of %.0f km/h %s, %.0f m off the route, at %.0f, %.0f", m.t - now, m.speed * 3.6f, m.given * 3.6f, m.why, m.off, m.x, m.y);
        }
    }
    float limit = driverules::kNoLimit;
    const char* why = "";
    auto cap = [&](float to, const char* what) { if (to < limit) limit = to, why = what; };
    if (!g_away.ignore(now, g_ahead, speed) && g_ahead.known) cap(g_ahead.limit, "bend");
    if (g_ahead.known && g_ahead.off > kOffRoute) cap(kSlowly, "off the route");
    if (now < g_easyUntil) cap(kSlowly, "after a hit");
    if (g_pushing) cap(kPassing, "going round");
    g_traffic = {};
    if (s.push.brake > 0 && speed > 0.5f) {
        std::vector<driverules::Other> others;
        for (const Vehicle& o : game::nearbyVehicles(kLook, 24)) {
            const Vector3 p = game::coords(o);
            if (std::fabs(p.z - at.z) > 5.f) continue;  // on a bridge over it
            const Vector3 m = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, o, FALSE);  // GET_ENTITY_SPEED_VECTOR
            others.push_back({{p.x, p.y}, {m.x, m.y}});
        }
        g_traffic = driverules::traffic({at.x, at.y}, {fwd.x, fwd.y}, speed, others, s.push);
        cap(g_pushing ? std::max(g_traffic.limit, kPullOut) : g_traffic.limit, "a car ahead");
    }
    // sliding: no faster until the car goes where it points again
    const Vector3 vel = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, v, FALSE);  // GET_ENTITY_SPEED_VECTOR
    const float side = std::fabs(vel.x * fwd.y - vel.y * fwd.x);
    if (speed > 8.f && side > 0.2f * speed) cap(speed, "sliding");
    g_limit = limit;
    if (limit < wanted()) g_why = why;
    else if (g_given >= wanted()) g_why = "";

    const float next = driverules::nextSpeed(g_given, limit, wanted(), g_given < 14.f ? s.rise : 2 * s.rise);
    if (next != g_given && (std::fabs(next - g_given) >= 0.5f || next >= wanted())) TASK::SET_DRIVE_TASK_CRUISE_SPEED(me, g_given = next);
    tune(v, 0.8f, s.corner);  // again: the game sets its own at times
    g_speedWas = speed, g_checkWas = now;
    if (now >= g_logAt) {
        g_logAt = now + 5.0;
        if (g_ahead.known)
            note("autodrive: %.0f of %.0f km/h %s, %.0f m of route left, %.0f m off it, next bend in %.0f m (%.0f degrees, %.0f km/h), at %.0f, %.0f", speed * 3.6f,
                 g_given * 3.6f, g_why, g_ahead.left, g_ahead.off, g_ahead.bendIn, g_ahead.bendTurn, g_ahead.bendSpeed * 3.6f, at.x, at.y);
        if (g_ahead.known && g_traffic.limit < driverules::kNoLimit)
            note("autodrive:   a vehicle %.0f m ahead at %.0f km/h", g_traffic.gap, g_traffic.theirs * 3.6f);
        if (g_ahead.known) return;
        note("autodrive: %.0f of %.0f km/h %s, %s, at %.0f, %.0f", speed * 3.6f, g_given * 3.6f, g_why,
             gpsRoute() ? "the GPS route couldn't be read" : "not by the GPS route", at.x, at.y);
    }
}

// Fast and Aggressive, after a moment behind a vehicle that stands: the running task may use the other side of the road for a while.
void passStanding(const Ped& me, float speed, bool ahead, double now) {
    const Style& s = driveStyle();
    const bool can = g_kind == Kind::Car && s.patience > 0;
    const bool push = can && g_patience.pushing(now, speed, ahead, s.patience);
    if (push == g_pushing) return;
    g_pushing = push;
    TASK::SET_DRIVE_TASK_DRIVING_STYLE(me, Hash(flagsNow() | (gpsRoute() ? kGpsRoute : 0)));
    if (push) note("autodrive: behind something that stands: going round it");
}

// Every start goes through here: the checks, then the task.
void begin(Target t, const Vector3& to, const std::string& label) {
    loadSettings();
    const Ped me = game::me();
    const Vehicle v = game::vehicle();
    if (!v.valid() || !driving(me, v)) return util::notify("Get in the driver's seat first");
    g_kind = kindOf(v);
    if (t == Target::Wander && g_kind != Kind::Car) return util::notify("Cruise Around works in cars only");
    if (g_kind == Kind::Heli && !game::nativeOk(kHeliMission)) return util::notify("%s: not available in this game build", i18n::tr(kindName(g_kind)).c_str());
    if (g_kind == Kind::Plane && !game::nativeOk(kPlaneMission)) return util::notify("%s: not available in this game build", i18n::tr(kindName(g_kind)).c_str());
    if (g_kind == Kind::Boat && !game::nativeOk(kBoatMission)) return util::notify("%s: not available in this game build", i18n::tr(kindName(g_kind)).c_str());
    if (t == Target::Wander && !game::nativeOk(kWander)) return util::notify("%s: not available in this game build", i18n::tr("Cruise Around").c_str());
    const Vector3 at = game::coords(v);
    if (t != Target::Wander && flatDist(at, to) < arriveAt()) return util::notify("You're already there");
    if (active()) TASK::CLEAR_PED_TASKS(me, FALSE, FALSE);
    g_target = t;
    g_label = label;
    g_slow = g_gpsOff = g_offRoadOff = false, g_stuckTimes = 0;  // also for Cruise Around, after a trip
    if (t != Target::Wander) setTarget(to, at);
    g_car = v;
    g_phase = Phase::Driving;
    g_since = util::now();
    g_next = 0;
    g_stillSince = -1;
    g_retries = 0;
    g_limit = driverules::kNoLimit, g_ahead = {}, g_patience = {}, g_away = {}, g_pushing = g_wasAhead = false;
    g_speedWas = 0, g_easyUntil = 0, g_hitAt = -100, g_lastN = 0, g_logged = 0, g_logAt = g_since + 2.0, g_why = "";
    giveTask(me, v);
    std::string key = ui::keyName(ui::hotkey(ui::Hotkey::AutoDrive));
    if (key.empty()) key = i18n::tr("Stop Auto Drive");  // no hotkey picked
    if (t == Target::Wander)
        util::notify("Cruise Around: on (%d km/h). A driving key or %s takes over", g_speedKmh, key.c_str());
    else
        util::notify("Auto Drive: on the way (%d km/h, %.1f km). A driving key or %s takes over", int(cruise() * 3.6f + 0.5f),
                     flatDist(at, g_dest) / 1000.f, key.c_str());
}

// Where you are: the vehicle you're in, else you.
Vector3 here() {
    const Vehicle v = game::vehicle();
    return v.valid() ? game::coords(v) : game::coords(game::me());
}

// Aircraft at the end: a helicopter lands, a plane is handed back to you in the air.
void arrive(const Ped& me, const Vehicle& v, double now) {
    if (g_kind == Kind::Heli) {
        TASK::TASK_HELI_MISSION(me, v, Entity(), Entity(), g_dest, kMissionLand, 10.f, 10.f, -1.f, 0, 0.f, 0, Vector3{}, Vector3{});
        g_phase = Phase::Landing;
        g_phaseUntil = now + kLandFor;
        util::notify("Auto Drive: landing");
        return;
    }
    if (g_kind == Kind::Plane) return end("Auto Drive: you're there: take the controls");
    TASK::CLEAR_PED_TASKS(me, FALSE, FALSE);
    g_phase = Phase::Stopping;
    g_phaseUntil = now + 4.0;
}
}  // namespace

bool active() { return g_phase != Phase::Off; }

void start() {
    Vector3 wp;
    if (!waypointNow(&wp)) return util::notify("No waypoint set: put one on the map first");
    begin(Target::Waypoint, wp, "");
}

void stop() { end("Auto Drive stopped"); }
void reset() { end(""); }  // Turn Everything Off, Unload: quietly

void toggle() {
    if (active()) stop();
    else start();
}

void tick(double now) {
    loadSettings();
    if (ui::hotkeyPressed(ui::Hotkey::AutoDrive)) toggle();
    if (g_phase == Phase::Off) return;
    // Your own keys take over at once (every frame, not only on the checks below), unless the menu has them.
    if (now - g_since > kGrace && !ui::isOpen() && driveKeyDown()) return end("Auto Drive off: you're driving");
    if (now < g_next) return;
    g_next = now + (g_phase == Phase::Driving || g_phase == Phase::Landing ? kCheckEvery : 0.1);

    const Ped me = game::me();
    if (!game::exists(me) || PED::IS_PED_DEAD_OR_DYING(me, TRUE)) return end("");
    const Vehicle v = game::vehicle();
    if (v != g_car || !driving(me, v)) return end("Auto Drive off: you left the driver's seat");
    const float speed = ENTITY::GET_ENTITY_SPEED(v);

    if (g_phase == Phase::Stopping) {  // rolling to a stop at the end
        if (speed < 1.0f || now > g_phaseUntil) {
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, 0.f, FALSE);
            if (g_label.empty()) return end("Auto Drive: you've arrived");
            end("");
            return util::notify("Auto Drive: you've arrived at %s", g_label.c_str());
        }
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, speed * 0.75f, FALSE);
        return;
    }
    if (g_phase == Phase::Landing) {  // a helicopter setting down
        if ((ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(v, TRUE) < 2.f && speed < 1.f) || now > g_phaseUntil)
            return end("Auto Drive: you've arrived");
        return;
    }
    const bool resuming = g_phase == Phase::Reversing;
    if (resuming) {  // backing out of where it got stuck
        if (now < g_phaseUntil && !vehicleNear(game::offset(v, 0.f, -5.5f, 0.f))) {
            VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, -4.f, FALSE);
            return;
        }
        VEHICLE::SET_VEHICLE_FORWARD_SPEED(v, 0.f, FALSE);
        g_phase = Phase::Driving;
        g_stillSince = -1;
        g_easyUntil = now + 3.0, g_speedWas = 0;  // not at full speed into the same thing
        // the task again below, once the waypoint and the arrival are checked (#181: a waypoint moved or taken away
        // meanwhile was driven to first)
    }
    if (g_restyleAt > 0 && now >= g_restyleAt) {  // a style picked while driving: the target again for it, then the task
        g_restyleAt = 0;
        if (g_target != Target::Wander) setTarget(g_wp, game::coords(v));
        g_stillSince = -1;
        return giveTask(me, v);
    }

    const Vector3 at = game::coords(v);
    if (g_target == Target::Waypoint) {
        Vector3 wp;
        if (!waypointNow(&wp)) {
            // The game clears a waypoint you reach: near the end that's an arrival, not a waypoint taken away.
            if (std::min(flatDist(at, g_dest), flatDist(at, g_wp)) < kSlowDown) return arrive(me, v, now);
            return end("Auto Drive off: the waypoint was removed");
        }
        if (flatDist(wp, g_wp) > kRetarget) {  // a new waypoint: go there instead
            setTarget(wp, at);
            g_retries = 0;
            g_stillSince = -1;
            giveTask(me, v);
            util::notify("Auto Drive: new waypoint");
            return;
        }
    }
    if (g_target != Target::Wander) {
        const float left = std::min(flatDist(at, g_dest), flatDist(at, g_wp));
        if (left < arriveAt()) return arrive(me, v, now);
        // the route's end, by a waypoint no road goes to: as near as it gets
        if (g_ahead.known && g_ahead.left < 12.f && g_ahead.off < 12.f && left < kSnapMax && now - g_since > 3.0) return arrive(me, v, now);
        const bool offRoad = g_kind == Kind::Car && !roadNow();
        if ((gpsRoute() || offRoad) && lostWay(now, left, speed)) {
            g_stillSince = -1;
            if (offRoad) return byRoad(me, v, at, "isn't getting closer", true);
            g_gpsOff = true;
            util::log("autodrive: the GPS route isn't taking it closer: to the road node instead");
            giveTask(me, v);
            return util::notify("Auto Drive: no GPS route to follow from here: driving to the road by the waypoint");
        }
        if (!air() && !g_slow && left < kSlowDown && g_speedKmh > kSlowKmh) {  // the last stretch
            g_slow = true;
            TASK::SET_DRIVE_TASK_CRUISE_SPEED(me, g_given = std::min(g_given, cruise()));
        }
    }
    if (resuming) {
        if (g_kind == Kind::Car) g_limit = kSlowly;  // govern lets it go again
        g_wasAhead = false;
        return giveTask(me, v);
    }
    if (g_kind == Kind::Car) govern(me, v, at, speed, now);
    // passing whoever stands (0.15.5); the vehicles around are only asked for when it's slow
    if (g_kind == Kind::Car) passStanding(me, speed, speed < 2.f && vehicleNear(game::offset(v, 0.f, 6.5f, 0.f)), now);
    // Standing still. Waiting behind another vehicle (a red light, a queue) isn't stuck: the timer only runs with nothing
    // just ahead, and then it backs up only when nothing is just behind (it backed into the car behind at red lights in
    // testing); otherwise it only gives the task again. After kMaxRetries in a row, give up. Aircraft: the task again.
    if (speed < 0.5f) {
        const bool ahead = !air() && vehicleNear(game::offset(v, 0.f, 6.5f, 0.f));
        const bool car = g_kind == Kind::Car;
        const double queue = car && driveStyle().patience > 0 ? kQueueQuick : kQueueMax;
        if (g_wasAhead && !ahead) g_stillSince = now;  // the one ahead has just gone: time to go too, not stuck
        g_wasAhead = ahead;
        if (g_stillSince < 0 || (ahead && now - g_stillSince < queue)) {
            if (g_stillSince < 0) g_stillSince = now;
            if (ahead) return;
        }
        const double wait = air() ? kStuckOther * 2 : ahead ? queue : !car ? (g_style == 0 ? kStuckAfterCalm : kStuckOther) : now - g_hitAt < 8.0 ? kStuckAfterHit : g_style == 0 ? kStuckAfterCalm : kStuckAfter;
        if (now - g_stillSince > wait) {
            if (++g_retries > kMaxRetries) return end("Auto Drive off: the car isn't moving (no road route?)");
            // Off-Road stuck a second time on this trip: by road from here (after backing out, below)
            if (g_kind == Kind::Car && !roadNow() && g_target != Target::Wander && ++g_stuckTimes >= 2)
                byRoad(me, v, game::coords(v), "got stuck twice", false);
            const bool behind = !air() && vehicleNear(game::offset(v, 0.f, -6.5f, 0.f));
            util::log("autodrive: standing still for %.0f s (%s ahead, %s behind), trying again (%d)", now - g_stillSince,
                      ahead ? "a vehicle" : "nothing", behind ? "a vehicle" : "nothing", g_retries);
            if (air() || behind || (ahead && queue > kQueueQuick)) {
                g_stillSince = now;
                giveTask(me, v);
            } else {
                TASK::CLEAR_PED_TASKS(me, FALSE, FALSE);
                g_phase = Phase::Reversing;
                g_phaseUntil = now + kReverseFor + kReverseMore * std::min(g_retries - 1, 3);
            }
        }
    } else {
        g_stillSince = -1, g_wasAhead = false;
        if (speed > 5.f) g_retries = 0;
    }
}

int buildMenu() {
    loadSettings();
    std::vector<std::string> styles;
    for (const Style& s : kStyles) styles.push_back(s.name);
    const int id = ui::create("Auto Drive", "auto_drive");
    ui::get(id).newIn = "0.11.0";  // NEW on the Auto Drive link until it's opened
    g_savedMenu = ui::create("Drive to Saved Location", "auto_drive_saved");
    g_placesMenu = ui::create("Drive to a Place", "auto_drive_places");

    ui::get(g_savedMenu).rebuild = [](ui::Menu& m) {
        const auto marks = bookmarks::list();
        if (marks.empty()) {
            m.info("Nothing here yet.", "Save a spot in Teleport > Saved Locations first.");
            return;
        }
        for (const auto& p : marks)
            m.action(p.name, "Drive there by itself.", [p] { begin(Target::Fixed, p.pos, p.name); })
                .val([p] { return util::fmt("%.1f km", flatDist(here(), p.pos) / 1000.f); });  // live, while you drive
    };
    ui::get(g_placesMenu).rebuild = [](ui::Menu& m) {
        const Vehicle v = game::vehicle();
        const Vector3 at = v.valid() ? game::coords(v) : game::coords(game::me());
        m.action("Search...", "Type part of a name, street or area, e.g. \"ocean beach\" or \"gas\".", [] {
            ui::textInput("Search locations (name, street or area):", g_query, [](const std::string& s) {
                g_query = s;
                ui::refresh();
            });
        }).val([] { return g_query.empty() ? i18n::tr("Nearest to You") : g_query; });
        const auto places = locations::find(g_query, at, 40);
        if (places.empty()) m.info("No matches", "Nothing in locations.txt matches that.");
        for (const auto& p : places)
            m.action(p.name, "Drive there by itself.", [p] { begin(Target::Fixed, p.pos, p.name); })
                .val([p] { return util::fmt("%.1f km", flatDist(here(), p.pos) / 1000.f); });
    };

    ui::get(id)
        .action("Drive to Waypoint", "Your vehicle drives itself to the map waypoint and stops there; a car follows the "
                "GPS route, the line on the map. Set a waypoint, sit in the driver's seat, then press. Steer or brake to take over.",
                [] { start(); })
        .val([] {
            if (!active()) return i18n::tr("Off");
            if (g_target == Target::Wander) return i18n::tr("Cruising");
            const Vehicle v = game::vehicle();
            if (!v.valid()) return i18n::tr("Driving");
            return i18n::tr("Driving") + util::fmt(" (%.1f km)", flatDist(game::coords(v), g_dest) / 1000.f);
        })
        .link("Drive to Saved Location", g_savedMenu, "Your saved locations (bookmarks): pick one and it drives there.")
        .link("Drive to a Place", g_placesMenu, "The 1,400+ named places: nearest first, or search by name, street or area.")
        .action("Cruise Around", "No destination: the car wanders the city on the roads until you take the wheel. "
                "Good for filming. Cars only.", [] { begin(Target::Wander, Vector3{}, ""); })
        .action("Stop Auto Drive", "Gives the wheel back to you.", [] { stop(); })
        .integer("Auto Drive Speed", &g_speedKmh, 30, 200, 10, "%d km/h", "The speed Auto Drive keeps (it slows for "
                 "corners and the end). Changes at once and is remembered.", [] { applyChange(); })
        .list("Driving Style", &g_style, styles, "Calm obeys traffic rules, Fast weaves and runs red lights, "
              "Aggressive goes flat out, Off-Road cuts across fields. Changes at once.", [] { applyChange(true); })
        .info("Vehicle Type", "What Auto Drive treats your vehicle as: Car, Boat, Helicopter (lands at the end) or "
              "Plane (hands you control at the end).", [] {
            const Vehicle v = game::vehicle();
            return v.valid() ? i18n::tr(kindName(kindOf(v))) : std::string("-");
        })
        .action("Hotkey", "Starts or stops Auto Drive. Press this, then a key, or hold one pad button and press "
                "another. Esc: no key. Right clears it.",
                [] { settingsm::rebindHotkey(ui::Hotkey::AutoDrive); })
        .val([] { return settingsm::hotkeyValue(ui::Hotkey::AutoDrive); })
        .right([] { settingsm::clearHotkey(ui::Hotkey::AutoDrive); }, "Clear Hotkey")
        .setsHotkey(ui::Hotkey::AutoDrive);
    return id;
}

}  // namespace vautodrive
