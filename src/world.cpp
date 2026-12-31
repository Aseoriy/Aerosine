// Kerosene - World controls, Time & Weather, Mission.
#include "kerosene.h"
#include "pc_clock.h"

namespace world {
namespace {
// ---- world ----
bool g_freeze = false, g_riot = false, g_riotPlayer = false, g_flee = false, g_noCops = false, g_keepClear = false;
bool g_spareMission = true;
int g_traffic = 4, g_peds = 4, g_gravity = 0, g_clearR = 1, g_clearWhat = 0;
const float kDensity[] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
const char* const kDensityNames[] = {"None", "x0.25", "x0.5", "x0.75", "Normal", "x1.5", "x2"};
const float kClearR[] = {25.f, 50.f, 100.f, 250.f};
const char* const kClearNames[] = {"25 m", "50 m", "100 m", "250 m"};
const char* const kClearWhatNames[] = {"Everything", "Peds", "Vehicles"};
const char* const kGravity[] = {"Normal", "Low", "Very Low", "None"};
// CLEAR_AREA takes (position, radius, flags) as in RDR2, whose known flag names include PROJECTILES 0x1,
// BROADCAST 0x80000 and AMBIENT_POPULATION 0x100000. Up to 0.9.0 Kerosene passed 0, and Clear Area did nothing
// visible in game. 0x0B5C0583 is the value gta6master (MIT) passes, taken from a reference trainer; it carries
// the ambient population and projectile bits. Not yet confirmed in game here: the sweep below does the work
// either way, with the deletion Kerosene's spawner already uses (tested).
constexpr int kClearAreaFlags = 0x0B5C0583;
std::vector<Entity> g_frozen;
std::vector<Ped> g_rioters;
double g_nextFreeze = 0, g_nextRiot = 0, g_nextKeepClear = 0;

// Traffic Density None and after (#52; 0.14.1, Daniel210191's pull request #321). None keeps the game's random trains
// and boats off and the ambient vehicle range at 0 every frame. Despite its name, the game's per-frame reset doesn't put
// that range back on 1.0.2.1, and traffic comes from the smaller of the density and the range: leaving None left the
// roads empty at any density until the game restarted. Leaving None (or Turn Everything Off, Reset or Unload Kerosene)
// now sets the range back to 1 once, with the trains and boats. A hot reload (Insert) forgets that None was on while the
// game still holds the 0, so state.ini keeps the game session None was set in (traffic_none_session), cleared again
// when None ends: a marker from an earlier run of the game is ignored.
// Insert can unload the trainer while None is active. Only reclaim a restriction
// set by Kerosene in this same game process, even with Remember Options disabled.
bool trafficSuppressedBeforeReload() {
    const auto& session = util::gameSessionId();
    util::Ini ini;
    return !session.empty() && ini.load(util::dataDir() + L"state.ini") &&
           ini.get("traffic_none_session") == session;
}

void saveTrafficSuppression(bool off) {
    const auto& session = util::gameSessionId();
    if (session.empty()) return;
    const auto path = util::dataDir() + L"state.ini";
    util::Ini ini;
    ini.load(path);
    ini.set("traffic_none_session", off ? session : "");
    ini.save(path, "# Aerosine runtime state (used to recover after a hot reload)\n");
}

void suppressTraffic(bool off) {
    static bool suppressed = trafficSuppressedBeforeReload();
    // On 1.0.2.1 the per-frame density reset skips the ambient vehicle cap.
    // Leaving it at zero can prevent new traffic even at a positive density.
    if (off || suppressed)
        VEHICLE::SET_AMBIENT_VEHICLE_RANGE_MULTIPLIER_THIS_FRAME(off ? 0.f : 1.f);
    if (off == suppressed) return;
    VEHICLE::SET_RANDOM_TRAINS(off ? FALSE : TRUE);
    VEHICLE::SET_RANDOM_BOATS(off ? FALSE : TRUE);
    suppressed = off;
    saveTrafficSuppression(off);
}

// ---- what is around you ----
// GTA VI's nearby lists are short (yours holds about 16 entries), so a wide area is found the way Visuals finds it:
// your list, then the lists of up to `hops` peds found, then the people in the vehicles found. Every entry is
// checked to exist and to be within r of you.
struct Area {
    std::vector<Ped> peds;
    std::vector<Vehicle> vehs;
};

template <typename T>
void addOnce(std::vector<T>& v, const T& e, size_t cap) {
    if (!e.valid() || v.size() >= cap) return;
    for (const T& o : v)
        if (o == e) return;
    v.push_back(e);
}

int hopsFor(float r) { return r <= 30.f ? 4 : r <= 60.f ? 10 : r <= 120.f ? 20 : 40; }

Area gather(float r, size_t cap, int hops) {
    Area a;
    const Ped me = game::me();
    if (!game::exists(me)) return a;
    const Vector3 c = game::coords(me);
    const Vehicle mine = game::vehicle();
    auto within = [&](const Entity& e) { return game::exists(e) && game::dist(game::coords(e), c) <= r; };
    auto addPed = [&](const Ped& p) {
        if (p.valid() && p != me && within(p) && !PED::IS_PED_A_PLAYER(p)) addOnce(a.peds, p, cap);
    };
    auto addVeh = [&](const Vehicle& v) {
        if (v.valid() && v != mine && within(v)) addOnce(a.vehs, v, cap);
    };
    for (const Ped& p : game::nearbyPeds(r, int(cap))) addOnce(a.peds, p, cap);
    for (const Vehicle& v : game::nearbyVehicles(r, int(cap))) addOnce(a.vehs, v, cap);
    // Also when those two see far (0.15.0): some traffic has no script handle until something asks for it, and isn't in them.
    for (size_t i = 0; i < a.peds.size() && hops > 0 && a.peds.size() < cap; ++i, --hops) {
        const Ped src = a.peds[i];
        if (!game::exists(src)) continue;
        for (const Ped& p : game::pedsNear(src, 64)) addPed(p);
        for (const Vehicle& v : game::vehiclesNear(src, 32)) addVeh(v);
    }
    // Drivers and passengers: the nearby lists don't always carry the people in vehicles (seats -1..2, as Visuals).
    for (const Vehicle& v : a.vehs)
        for (int seat = -1; seat < 3; ++seat) addPed(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat));
    return a;
}

bool inVehicle(const Ped& p, const Vehicle& v) {
    if (!p.valid() || !game::exists(v)) return false;
    for (int seat = -1; seat < 3; ++seat)
        if (Entity(VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat)) == p) return true;
    return false;
}

// Left alone by Clear Area, Freeze and Riot: you, your story character while you are another ped (hidden under
// you), your bodyguards and anyone riding with you.
bool yours(const Ped& p, const Vehicle& mine) {
    return p == game::me() || p == game::basePed() || PED::IS_PED_A_PLAYER(p) || bodyguards::isBodyguard(p) ||
           (mine.valid() && inVehicle(p, mine));
}

// A story mission's own character or vehicle. IS_ENTITY_A_MISSION_ENTITY can't tell: in game (2026-12-06) it was
// true for all 18 ordinary peds and vehicles around you, so GTA VI's ambient population is script-owned, and the
// game's CLEAR_AREA spared them all too. The population type tells: GTA V's ePopulationType has 7 = mission and
// 1-5 = the random kinds (permanent, parked, patrol, scenario, ambient). What Kerosene spawned is never one.
constexpr uint32_t kPopMission = 7;
// 0.14.1 (Daniel210191's pull request #292): with Traffic Density None, a car ordered from ScooterBros vanished as you
// walked up to it: it's neither your current nor your last vehicle, so the sweep took it. A delivery reads population
// type 8 on 1.0.2.1 (an Elegy, a Cypher and a Neon, checked in game). The sweep spares a vehicle of that type, and so
// whoever rides in it; Clear Area and Keep Area Clear still take it (you asked for that). Type 8 is a population
// category, not ownership: another vehicle of that type stays too while it has it.
constexpr uint32_t kPopDelivery = 8;
// Left alone by a clear (with yours, above): a story mission's own (Spare Story Missions on), and in the sweep what
// Kerosene spawned and a delivery. Read the population type only when it can matter.
bool keepForClear(const Entity& e, bool sweep, bool vehicle) {
    if (!sweep && !g_spareMission) return false;
    if (game::spawnedByKerosene(e)) return sweep;
    if (!g_spareMission && !vehicle) return false;
    const uint32_t pop = ENTITY::GET_ENTITY_POPULATION_TYPE(e);
    return (g_spareMission && pop == kPopMission) || (sweep && vehicle && pop == kPopDelivery);
}

// For the log: how many of each population type, and how many say "mission entity" (one line per Clear Area).
std::string census(const std::vector<Entity>& all) {
    int types[16] = {}, other = 0, mission = 0, ours = 0;
    for (const Entity& e : all) {
        if (!game::exists(e)) continue;
        const uint32_t t = ENTITY::GET_ENTITY_POPULATION_TYPE(e);
        if (t < 16) ++types[t]; else ++other;
        mission += ENTITY::IS_ENTITY_A_MISSION_ENTITY(e) ? 1 : 0;
        ours += game::spawnedByKerosene(e) ? 1 : 0;
    }
    std::string s = "population types";
    for (int t = 0; t < 16; ++t)
        if (types[t]) s += util::fmt(" %d:%d", t, types[t]);
    if (other) s += util::fmt(" other:%d", other);
    return s + util::fmt(", mission-entity flag %d, Aerosine's %d", mission, ours);
}

// ---- Clear Area ----
// Kept: you and yours (above), your current and last vehicle and, with Spare Story Missions on, a story mission's
// own peds and vehicles (keepForClear). What you spawned with Kerosene goes too. A vehicle carrying a kept ped is
// kept with it.
struct Cleared {
    int peds = 0, vehs = 0, kept = 0;
};

// sweep (Density None, below; 0.11.1, from akarakalp's pull request #111): what Kerosene spawned stays too, so None never
// takes your cars; the game's own CLEAR_AREA isn't used; and when only people are swept, the drivers and passengers of
// traffic stay (a car left without its driver would stand in the road).
Cleared clearArea(float r, int what, int hops, bool log = false, bool sweep = false) {
    Cleared out;
    const Ped me = game::me();
    if (!game::exists(me)) return out;
    const Vector3 c = game::coords(me);
    const Vehicle mine = game::vehicle();
    const Vehicle last = PLAYER::GET_PLAYERS_LAST_VEHICLE();
    const bool peds = what != 2, vehs = what != 1;
    // Found before the game's own clear, so what it removes is counted too.
    Area a = gather(r, 400, hops);
    if (log) {
        std::vector<Entity> all(a.peds.begin(), a.peds.end());
        all.insert(all.end(), a.vehs.begin(), a.vehs.end());
        util::log("world: clear %.0f m found %d peds, %d vehicles; %s", r, int(a.peds.size()), int(a.vehs.size()), census(all).c_str());
    }

    if (what == 0 && ui::settings.experimental && !sweep) {
        MISC::CLEAR_AREA(c, r, kClearAreaFlags);
        FIRE::STOP_FIRE_IN_RANGE(c, r);
        GRAPHICS::REMOVE_DECALS_IN_RANGE(c, r);
    }

    auto keptPed = [&](const Ped& p) { return yours(p, mine) || keepForClear(p, sweep, false); };
    std::vector<Vehicle> keptVehs;
    for (Vehicle v : a.vehs) {
        if (!game::exists(v)) continue;
        bool keep = v == mine || v == last || (sweep && !vehs) || keepForClear(v, sweep, true);
        for (int seat = -1; seat < 3 && !keep; ++seat) {
            const Ped occ = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
            keep = occ.valid() && game::exists(occ) && keptPed(occ);
        }
        if (keep) keptVehs.push_back(v);
    }
    auto inKeptVehicle = [&](const Ped& p) {
        for (const Vehicle& v : keptVehs)
            if (inVehicle(p, v)) return true;
        return false;
    };

    if (peds)
        for (Ped p : a.peds) {
            if (!game::exists(p)) { ++out.peds; continue; }  // the game's clear took it
            if (keptPed(p) || inKeptVehicle(p)) { ++out.kept; continue; }
            if (game::deleteEntity(p)) ++out.peds;
        }
    if (vehs)
        for (Vehicle v : a.vehs) {
            if (!game::exists(v)) { ++out.vehs; continue; }
            if (std::find(keptVehs.begin(), keptVehs.end(), v) != keptVehs.end()) { ++out.kept; continue; }
            // Its driver and passengers go with it (none of them is kept, or the vehicle would be), so nobody is
            // left standing in the road.
            for (int seat = -1; seat < 3; ++seat) {
                Ped occ = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
                if (occ.valid() && game::exists(occ) && !PED::IS_PED_A_PLAYER(occ)) game::deleteEntity(occ);
            }
            if (game::deleteEntity(v)) ++out.vehs;
        }
    g_frozen.erase(std::remove_if(g_frozen.begin(), g_frozen.end(), [](const Entity& e) { return !game::exists(e); }), g_frozen.end());
    g_rioters.erase(std::remove_if(g_rioters.begin(), g_rioters.end(), [](const Ped& e) { return !game::exists(e); }), g_rioters.end());
    return out;
}

void clearNow() {
    const Cleared c = clearArea(kClearR[g_clearR], g_clearWhat, hopsFor(kClearR[g_clearR]), true);
    std::string kept = c.kept ? util::fmt(", kept %d (yours or story mission)", c.kept) : std::string();
    if (g_clearWhat == 1) util::notify("Cleared %s: %d peds%s", i18n::tr(kClearNames[g_clearR]).c_str(), c.peds, kept.c_str());
    else if (g_clearWhat == 2) util::notify("Cleared %s: %d vehicles%s", i18n::tr(kClearNames[g_clearR]).c_str(), c.vehs, kept.c_str());
    else util::notify("Cleared %s: %d peds, %d vehicles%s", i18n::tr(kClearNames[g_clearR]).c_str(), c.peds, c.vehs, kept.c_str());
    if (c.peds + c.vehs == 0 && c.kept > 0 && g_spareMission)
        util::notify("Everything here counts as a story mission's: switch off Spare Story Missions to clear it");
    util::log("world: clear %s (%s): %d peds, %d vehicles removed, %d kept, game clear %s", kClearNames[g_clearR],
              kClearWhatNames[g_clearWhat], c.peds, c.vehs, c.kept,
              g_clearWhat == 0 && ui::settings.experimental ? "on" : "off");
}

// ---- reveal map (0.10.1, Kyuhl, pull request #48) ----
// SET_MINIMAP_FOW_REVEAL_COORDINATE(point, map) looks `map` up in the fog manager's table and does nothing for a hash
// that isn't there, which is why every name tried up to 0.10.0 did nothing. Read from the running game (1.0.2.1), the
// table holds a single fog map, 0x36548962 (its name isn't known). Reveals on it clear the pause map's fog (checked in
// game, points 20-25 m apart, then the whole map). The cleared fog is kept in the save; the game's only way back,
// RESET_MINIMAP_FOW, fogs the whole map again, explored parts included: so the row asks for a second press.
// Every kFowStep metres over the map's extent, on the worker fiber, a few milliseconds of calls a frame (about 420,000
// points: a time budget instead of #48's fixed 500 a frame, so it's as quick as the frame rate allows without a stutter).
constexpr uint32_t kFogMap = 0x36548962u;
constexpr float kFowStep = 25.f;
// The map's extent: the 1,414 places in locations.txt span x -9832..3147, y -8000..8929; with a margin.
constexpr float kMapX0 = -10500.f, kMapX1 = 3800.f, kMapY0 = -8700.f, kMapY1 = 9600.f;
constexpr double kFrameBudget = 0.004, kConfirmWithin = 4.0;
bool g_revealing = false;
double g_revealAsked = -100;

void revealMap() {
    if (!game::nativeOk(0xA99134918CCB7BFDull)) return util::notify("Reveal Map: this game build doesn't have the native it needs");
    if (g_revealing) return util::notify("Already revealing the map: give it a few seconds");
    const double t = util::now();
    if (t - g_revealAsked > kConfirmWithin) {
        g_revealAsked = t;
        return util::notify("Press Reveal Map again to clear the fog from the whole map. It can't be undone");
    }
    g_revealAsked = -100;
    g_revealing = true;
    util::notify("Revealing the map...");
    jobs::post("Revealing the map", [] {
        const double started = util::now();
        int sent = 0, frames = 0;
        double sliceEnd = util::now() + kFrameBudget;
        for (float y = kMapY0; y <= kMapY1; y += kFowStep)
            for (float x = kMapX0; x <= kMapX1; x += kFowStep) {
                HUD::SET_MINIMAP_FOW_REVEAL_COORDINATE(game::vec(x, y, 0.f), kFogMap);
                if ((++sent & 63) == 0 && util::now() >= sliceEnd) {  // the clock is read every 64 calls
                    WAIT(0);
                    ++frames;
                    sliceEnd = util::now() + kFrameBudget;
                }
            }
        MAP::_SET_MINIMAP_FOW_SHOULD_UPDATE(TRUE, kFogMap);
        util::log("world: reveal map: %d points over %.0f x %.0f m in %.1f s (%d frames)", sent, kMapX1 - kMapX0, kMapY1 - kMapY0,
                  util::now() - started, frames);
        util::notify("Map revealed: open the pause map");
        g_revealing = false;
    });
}

// ---- time & weather ----
float g_speed = 1.0f;
int g_speedPreset = 0;
const float kSpeeds[] = {1.0f, 0.5f, 0.25f, 0.1f};
const char* const kSpeedNames[] = {"1.0x (normal)", "0.5x", "0.25x", "0.1x"};
// Freeze Time In Menu (0.14.1, Holacarlely's pull request #336): the game speed held while the menu is open. Off leaves Game Speed alone, 0.01x is the slowest
// the game allows (SET_TIME_SCALE bottoms out there), the rest are the slow motion presets. Remembered between
// sessions (Remember Options).
int g_menuSpeed = 0;
const float kMenuSpeeds[] = {1.0f, 0.01f, 0.1f, 0.25f, 0.5f, 1.0f};
const char* const kMenuSpeedNames[] = {"Off", "0.01x", "0.1x", "0.25x", "0.5x", "1.0x (normal)"};
bool g_slowed = false;  // SET_TIME_SCALE is being held away from 1.0 (slow motion or the menu freeze)
int g_hour = 12, g_minute = 0;
bool g_clockFrozen = false;
// Match PC Clock and Faster Clock (0.15.5; pc_clock.h has the rules).
bool g_pcClock = false;
int g_faster = 0;                           // kFaster index, 0: the game's own pace
const int kFaster[] = {0, 1, 2, 5, 10, 20};  // game minutes a second
const char* const kFasterNames[] = {"Off", "1 min a second", "2 min a second", "5 min a second", "10 min a second", "20 min a second"};
pcclock::State g_clock;
bool g_clockAsked = false;                  // switched on just now: say so when the game has the clock
constexpr uint64_t kSetPace = 0xB7253097FB1124C7ull;      // _SET_MILLISECONDS_PER_GAME_MINUTE(int ms)
constexpr uint64_t kGetPace = 0x9AFE13AD1B3472EDull;      // GET_MILLISECONDS_PER_GAME_MINUTE()
constexpr uint64_t kClockPaused = 0xE140157F368C1995ull;  // VI_IS_CLOCK_PAUSED(): what PAUSE_CLOCK set
constexpr uint64_t kClockSeconds = 0x9D4A0F7F49EFE541ull;  // GET_CLOCK_SECONDS()
// Weather: weather.cpp (0.9.2).

// ---- mission ----
double g_failArmed = 0;

void unfreezeAll() {
    for (Entity& e : g_frozen)
        if (game::exists(e)) ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
    g_frozen.clear();
}

// A time you pick yourself goes before Match PC Clock, which would put its own back: it goes off.
void setTime(int hour, int minute) {
    g_hour = hour;
    g_minute = minute;
    g_pcClock = false;
    g_clock.last = -1;  // not the game's doing
    CLOCK::SET_CLOCK_TIME(hour, minute, 0, FALSE);
}

bool clockReady() {
    static const bool s_ready = game::nativeOk(kSetPace) && game::nativeOk(kGetPace) && game::nativeOk(kClockPaused) && game::nativeOk(kClockSeconds);
    return s_ready;
}

// The game's clock at its own pace again. The time stays as it is.
void clockBack() {
    g_pcClock = false;
    g_faster = 0;
    if (!g_clock.ours) return;
    if (const int pace = pcclock::giveBack(g_clock, vh::invoke<int>(kGetPace))) vh::invoke<void>(kSetPace, pace);
}

// Match PC Clock and Faster Clock, four times a second. Match PC Clock goes first.
void clockTick(double now) {
    static double s_next = 0;
    if ((!g_pcClock && !g_faster) || !clockReady()) return g_clock.ours ? clockBack() : void();
    if (now < s_next && !g_clockAsked) return;
    s_next = now + 0.25;
    pcclock::Look l;
    l.now = now;
    l.time = CLOCK::GET_CLOCK_HOURS() * 3600 + CLOCK::GET_CLOCK_MINUTES() * 60 + vh::invoke<int>(kClockSeconds);
    l.pace = vh::invoke<int>(kGetPace);
    l.frozen = g_clockFrozen;
    l.busy = (!l.frozen && vh::invoke<BOOL>(kClockPaused)) || weatherfix::missionNow() > 0 || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS();
    int pc = -1;
    if (g_pcClock) {
        SYSTEMTIME t = {};
        GetLocalTime(&t);  // the PC's own time zone, summer time and all, also when it's changed while you play
        pc = t.wHour * 3600 + t.wMinute * 60 + std::min<int>(t.wSecond, 59);
    }
    static bool s_waits = false;
    const pcclock::Do d = pcclock::step(g_clock, l, g_pcClock ? pcclock::kRealPace : 1000 / kFaster[g_faster], pc);
    if (d.waits && g_clockAsked) util::notify("Waiting: a mission or a scene has the game's clock. This goes on by itself after it");
    if (d.waits != s_waits) util::log("clock: %s (%02d:%02d, %d ms a minute)", d.waits ? "the game has it" : "ours", l.time / 3600, l.time / 60 % 60, l.pace);
    s_waits = d.waits;
    g_clockAsked = false;
    if (d.level) CLOCK::SET_CLOCK_TIME(l.time / 3600, l.time / 60 % 60, 0, FALSE);
    if (d.pace) vh::invoke<void>(kSetPace, d.pace);  // before the time: the seconds count by it
    if (d.time >= 0) CLOCK::SET_CLOCK_TIME(d.time / 3600, d.time / 60 % 60, d.time % 60, FALSE);
}

void stopRiot() {
    for (Ped& p : g_rioters)
        if (game::exists(p)) {
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, FALSE);
            TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
        }
    g_rioters.clear();
}

template <typename T>
std::vector<std::string> names(const T& arr) { return std::vector<std::string>(std::begin(arr), std::end(arr)); }
}  // namespace

namespace {
// ---- Mission: Auto-Skip When You Fail, Skip Cutscenes ----
// The game's own skip inputs, pressed for you (the inputs and their timing follow worldsmith by worldsmithh; the fade and
// give-up checks for cutscenes follow palmline by Raxu14: see release/THIRD-PARTY.txt).
constexpr uint32_t kInputFailSkip = 0xFBD7B3E6u;      // INPUT_GAME_MENU_OPTION: the fail screen's skip button
constexpr uint32_t kInputSkipCutscene = 0xCDC4E4E9u;  // INPUT_SKIP_CUTSCENE
bool g_failSkip = false, g_sceneSkip = false;
double g_failAt = 0;       // when you went down or were arrested (0: not armed)
bool g_failFaded = false;  // the screen has gone black since
bool g_failSpent = false;  // this time down had its 30 s (or its fail screen went): not armed again until you're up
double g_sceneAt = 0;      // when the cutscene playing now was first seen (0: none)
bool g_sceneLeft = false;  // it didn't skip: left alone (logged once)

// Going down or being arrested arms it for 30 s. Once the screen has faded out, the skip button is pressed in pulses
// (0.2 s of each half second, on control groups 0 and 2 in turn) until the screen fades back in or the time is up.
// Once for each time you go down: it arms again only after you've been up and free.
void failSkipTick(const Ped& me, double now) {
    if (g_failAt != 0 && now - g_failAt > 30.0) { g_failAt = 0; g_failFaded = false; g_failSpent = true; }
    if (g_failAt == 0) {
        if (!PED::IS_PED_DEAD_OR_DYING(me, TRUE) && !PLAYER::IS_PLAYER_BEING_ARRESTED(me, TRUE)) {
            g_failSpent = false;
            return;
        }
        if (g_failSpent) return;
        g_failAt = now;
        util::log("mission: down or arrested, Auto-Skip armed");
        return;
    }
    const bool black = CAM::IS_SCREEN_FADED_OUT() != FALSE;
    if (!black) {
        if (g_failFaded) { g_failAt = 0; g_failFaded = false; g_failSpent = true; }  // the screen came back: the fail screen is gone
        return;
    }
    g_failFaded = true;
    const int ms = int((now - g_failAt) * 1000.0) % 1000;
    if (ms % 500 < 200) PAD::SET_CONTROL_VALUE_NEXT_FRAME(ms < 500 ? 0 : 2, kInputFailSkip, 1.0f);
}

// While a cutscene plays the skip is held 2 s, let go for half a second, and so on. Never on a black screen (it may be
// loading), and no longer than 10 s: some cutscenes can't be skipped.
void sceneSkipTick(double now) {
    if (!AUDIO::_0x5729033625EDA6F2()) {  // IS_CUTSCENE_PLAYING
        if (g_sceneAt != 0) util::log("mission: the cutscene ended %.1f s after the skip was first held", now - g_sceneAt);
        g_sceneAt = 0;
        g_sceneLeft = false;
        return;
    }
    const bool black = CAM::IS_SCREEN_FADED_OUT() != FALSE;
    if (g_sceneAt == 0) {
        if (black) return;
        g_sceneAt = now;
        util::log("mission: a cutscene is playing: holding its skip");
    }
    const double held = now - g_sceneAt;
    if (held >= 10.0) {
        if (!g_sceneLeft) util::log("mission: the cutscene didn't skip in 10 s, left alone");
        g_sceneLeft = true;
    } else if (!black && std::fmod(held, 2.5) < 2.0) {
        PAD::SET_CONTROL_VALUE_NEXT_FRAME(0, kInputSkipCutscene, 1.0f);
    }
}

void skipsOff() {
    g_failSkip = g_sceneSkip = g_failFaded = g_failSpent = g_sceneLeft = false;
    g_failAt = g_sceneAt = 0;
}
}  // namespace

bool pedsFlee() { return g_flee; }  // Peds Flee From You

void clockOff() { clockBack(); }  // another copy of Kerosene has the game now (main.cpp)

void reset() {
    skipsOff();
    unfreezeAll();
    stopRiot();
    g_freeze = g_riot = g_flee = g_keepClear = false;
    g_traffic = g_peds = 4;  // the density natives are per frame: not calling them hands density back to the game
    suppressTraffic(false);  // Turn Everything Off, Reset and Unload
    if (g_noCops) { g_noCops = false; PED::SET_CREATE_RANDOM_COPS(TRUE); }
    if (g_gravity != 0) { g_gravity = 0; MISC::SET_GRAVITY_LEVEL(0); }
    if (g_slowed || std::fabs(g_speed - 1.f) > 0.001f) { g_speed = 1.f; MISC::SET_TIME_SCALE(1.0f); g_slowed = false; }
    clockBack();
    weather::reset();
    restricted::off();
}

// 0.11.0: World holds Time & Weather (on the main menu before), and its own rows are grouped: Clear Area with its
// settings on one page, the population on another (their remembered values stay under "world").
int buildWorld(int timeM) {
    int id = ui::create("World", "world");
    const int clearM = ui::create("Clear Area", "world_clear");
    const int popM = ui::create("Traffic & Peds", "world_population");
    ui::get(clearM).rememberAs = "world";
    ui::get(popM).rememberAs = "world";
    ui::get(clearM)
        .action("Clear Area",
                "Removes nearby peds and vehicles, including ones you spawned. Keeps you, your guards, passengers "
                "and your vehicles. Set densities to None to keep it empty.",
                [] { clearNow(); })
        .list("Clear Radius", &g_clearR, names(kClearNames), "How far around you Clear Area and Keep Area Clear reach.")
        .list("Clear What", &g_clearWhat, names(kClearWhatNames),
              "Everything: peds and vehicles (with Experimental Options, fires and debris too). Peds: people only. "
              "Vehicles: vehicles and the people in them.")
        .toggle("Keep Area Clear", &g_keepClear,
                "Clears the area again every 1.5 s while you move (same radius and keeps as Clear Area), silently.")
        .noSave()  // it keeps deleting the people and cars around you: never on by itself at a start (Remember Options)
        .toggle("Spare Story Missions", &g_spareMission,
                "Leaves a story mission's own characters and vehicles alone, so Clear Area can't break the mission.")
        .exp();
    ui::get(popM)
        .list("Traffic Density", &g_traffic, names(kDensityNames),
              "How many new cars the game makes. Cars already there stay (use Clear Area). None also removes traffic "
              "within 100 m every second, never your own.")
        .exp()
        .list("Pedestrian Density", &g_peds, names(kDensityNames),
              "How many new people the game makes. People already there stay (use Clear Area). None also removes "
              "people within 100 m every second, never your own.")
        .exp()
        .toggle("Peds Flee From You", &g_flee, "Every ambient ped runs from you (held every frame).")
        .exp()
        .toggle("No Random Police", &g_noCops,
                "No ambient police are created (patrols). Police sent after a wanted level still come.",
                [] { PED::SET_CREATE_RANDOM_COPS(g_noCops ? FALSE : TRUE); })
        .exp();
    ui::get(id)
        .link("Time & Weather", timeM, "Slow motion, the time of day, every weather type of the game, rain, wind and snow.")
        .link("Clear Area", clearM, "Remove the peds and vehicles around you, how far and which, or keep the area clear.")
        .toggle("Freeze Traffic & Peds", &g_freeze,
                "Freezes every ped and vehicle within 80 m (rechecked every second). Off unfreezes them. Never your "
                "guards or passengers.",
                [] { if (!g_freeze) unfreezeAll(); })
        .noSave()  // Freeze Traffic and Riot Mode never start by themselves (Remember Options)
        .toggle("Riot Mode", &g_riot,
                "Arms the peds around you and sets them on each other (not your guards). Off: they calm down.",
                [] { if (!g_riot) stopRiot(); })
        .noSave()
        .toggle("Riot Includes You", &g_riotPlayer, "Rioters may target you too.")
        .link("Traffic & Peds", popM, "How many cars and people the game creates, peds fleeing from you, no random police.")
        .list("Gravity", &g_gravity, names(kGravity), "World gravity level. Turn Everything Off sets it back to Normal.",
              [] { MISC::SET_GRAVITY_LEVEL(g_gravity); })
        .exp()
        .action("Reveal Map",
                "Clears the fog from the whole pause map. Press twice: it's saved with your game and can't be "
                "undone.",
                [] { revealMap(); })
        .action("Open Nearest Vault",
                "Opens the nearest bank vault door within 10 m of you, through the game's own door code: it swings "
                "open as if unlocked. Stand by the vault door first. Game build 1.0.2.1 only.",
                [] { vault::openNearest(); })
        .markNew("0.15.0");
    restricted::addItems(id);
    return id;
}

// Lab: `area R [FLAGS]` runs only the game's CLEAR_AREA with those flags (default Kerosene's) and logs how many of
// the peds and vehicles within R it removed, to settle which flags do what in game.
void labArea(float r, uint32_t flags) {
    const Ped me = game::me();
    if (!game::exists(me)) return util::log("lab: area: no player");
    Area a = gather(r, 400, hopsFor(r));
    std::vector<Entity> all(a.peds.begin(), a.peds.end());
    all.insert(all.end(), a.vehs.begin(), a.vehs.end());
    util::log("lab: area %.0f: %s", r, census(all).c_str());
    MISC::CLEAR_AREA(game::coords(me), r, int(flags));
    int peds = 0, vehs = 0;
    for (const Ped& p : a.peds) peds += !game::exists(p);
    for (const Vehicle& v : a.vehs) vehs += !game::exists(v);
    util::log("lab: area %.0f flags 0x%08X: %d of %d peds, %d of %d vehicles gone", r, flags, peds, int(a.peds.size()), vehs,
              int(a.vehs.size()));
}

// ViceHook's unload handler: a reload or unload while the menu is open must not leave the game frozen.
void unloadNow() {
    MISC::SET_TIME_SCALE(1.0f);
    g_slowed = false;
    clockBack();
    weather::unloadNow();
}

int buildTime() {
    int id = ui::create("Time & Weather", "time_weather");
    static const bool s_unloadHandler = util::onPluginUnload(&unloadNow);
    (void)s_unloadHandler;
    const std::string clockWhy = clockReady() ? std::string() : i18n::tr("This game build doesn't let its clock's speed be changed");
    ui::get(id)
        .list("Slow Motion Preset", &g_speedPreset, names(kSpeedNames), "Game speed presets.", [] { g_speed = kSpeeds[g_speedPreset]; })
        .noSave()  // the game speed and the clock always start as the game has them (Remember Options)
        .real("Game Speed", &g_speed, 0.1f, 1.0f, 0.05f, "%.2fx", "Fine control of game speed (MISC::SET_TIME_SCALE, held every frame).")
        .noSave()
        .list("Freeze Time In Menu", &g_menuSpeed, names(kMenuSpeedNames),
              "Game speed while the menu is open: Off leaves Game Speed alone, 0.01x is the slowest the game allows. "
              "Your Game Speed comes back when the menu closes.")
        .markNew("0.14.1")
        .integer("Time of Day", &g_hour, 0, 23, 1, "%02d:00", "Scrub the clock: the game follows as you scroll.",
                 [] { setTime(g_hour, g_minute); })
        .noSave()
        .integer("Minute", &g_minute, 0, 55, 5, ":%02d", "Fine-tune the minute.", [] { setTime(g_hour, g_minute); })
        .noSave()
        .action("Morning 07:00", "", [] { setTime(7, 0); })
        .action("Noon 12:00", "", [] { setTime(12, 0); })
        .action("Sunset 19:00", "", [] { setTime(19, 0); })
        .action("Midnight 00:00", "", [] { setTime(0, 0); })
        .toggle("Freeze Clock", &g_clockFrozen, "Stops time from passing.", [] { CLOCK::PAUSE_CLOCK(g_clockFrozen ? TRUE : FALSE, FALSE); })
        .noSave()
        .toggle("Match PC Clock", &g_pcClock,
                "The time of day is your PC's, at real speed: a game day takes 24 hours, and what waits for the next day in the game "
                "waits that long too. Missions keep their own time. Picking a time yourself switches it off.",
                [] { g_clockAsked = g_pcClock; })
        .exp()
        .noSave()
        .markNew("0.15.5")
        .offIf(clockWhy)
        .list("Faster Clock", &g_faster, names(kFasterNames),
              "How many game minutes pass in a second: at 10 a whole day takes under 2.5 minutes. Off is the game's own speed. Match PC "
              "Clock goes first, and Freeze Clock stops both.", [] { g_clockAsked = g_faster > 0 && !g_pcClock; })
        .exp()
        .noSave()
        .markNew("0.15.5")
        .offIf(clockWhy);
    weather::addItems(id);
    weatherfix::addItems(id);  // 0.13.0: the game's own weather, unstuck on 1.0.2.1
    return id;
}

int buildMission() {
    int id = ui::create("Mission", "mission");
    ui::get(id)
        .toggle("Auto-Skip When You Fail", &g_failSkip, "When you're wasted or busted on a mission, presses the fail "
                "screen's skip option for you.", [] { g_failAt = 0; g_failFaded = g_failSpent = false; })
        .markNew("0.15.0")
        .toggle("Skip Cutscenes", &g_sceneSkip, "Holds the skip for you in the game's own cutscenes. People talking "
                "during a mission aren't one. A cutscene that hasn't skipped after 10 s is left alone.", [] { g_sceneAt = 0; g_sceneLeft = false; })
        .markNew("0.15.0")
        .action("Force Mission Fail (Wasted)",
                "Fails the active mission the game's way: you get wasted (God Mode turns off first) and get the "
                "retry / skip screen. Press twice.",
                [] {
                    double t = util::now();
                    if (t > g_failArmed) {
                        g_failArmed = t + 3.0;
                        return util::notify("Press Force Mission Fail again within 3 s to confirm");
                    }
                    g_failArmed = 0;
                    player::State before = player::state();
                    player::state().god = false;
                    player::applyOffs(before);
                    ENTITY::SET_ENTITY_HEALTH(game::me(), 0, Entity{}, FALSE, FALSE);
                }).exp()
        .action("Abort Mission Directly",
                "Not possible yet: no native to end a mission has been found. Force Mission Fail works instead.", {}).na()
        .action("Skip to Next Checkpoint", "Not possible yet: no checkpoint native in this build.", {}).na();
    return id;
}

void tick(double now) {
    Ped me = game::me();
    if (!me.valid()) return;
    if (g_failSkip) failSkipTick(me, now);
    if (g_sceneSkip) sceneSkipTick(now);
    // Every frame. SET_TIME_SCALE is held while slowed (as ViceMenu does) and set back to 1.0 once. While the menu is
    // open, Freeze Time In Menu takes over the game speed.
    const float scale = ui::isOpen() && g_menuSpeed > 0 ? kMenuSpeeds[g_menuSpeed] : g_speed;
    if (std::fabs(scale - 1.f) > 0.001f) { MISC::SET_TIME_SCALE(scale); g_slowed = true; }
    else if (g_slowed) { MISC::SET_TIME_SCALE(1.0f); g_slowed = false; }
    clockTick(now);

    if (g_traffic != 4) {
        VEHICLE::SET_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_traffic]);
        VEHICLE::SET_RANDOM_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_traffic]);
        VEHICLE::SET_PARKED_VEHICLE_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_traffic]);
    }
    if (g_peds != 4) {
        PED::SET_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_peds]);
        PED::SET_SCENARIO_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_peds]);
        PED::_SET_AMBIENT_PED_DENSITY_MULTIPLIER_THIS_FRAME(kDensity[g_peds]);  // as gta6master holds it too
    }
    if (g_flee) PLAYER::SET_ALL_RANDOM_PEDS_FLEE_THIS_FRAME(me);
    static double s_nextCops = 0;  // a switch, not a per-frame native: held every 0.75 s in case a script turns it back
    if (g_noCops && now >= s_nextCops) { s_nextCops = now + 0.75; PED::SET_CREATE_RANDOM_COPS(FALSE); }
    if (g_keepClear && now >= g_nextKeepClear) {
        g_nextKeepClear = now + 1.5;
        clearArea(kClearR[g_clearR], g_clearWhat, std::max(2, hopsFor(kClearR[g_clearR]) / 2));  // lighter: it repeats
    }

    // Density None (#52; 0.11.1, from akarakalp's pull request #111): the multipliers above only hold for the frame they're
    // called in, and plugin scripts run on about a third of the game's frames (20 ticks a second at 60 fps), so the game
    // kept creating traffic and people on the others. None also switches off the game's random trains and boats, shrinks
    // the range ambient cars are made in, and every second removes the traffic or people that still appeared within 100 m
    // (never you, your cars, bodyguards, story-mission characters or anything Kerosene spawned). One sweep for both, and
    // none while Keep Area Clear does the same.
    suppressTraffic(g_traffic == 0);
    static double s_nextSweep = 0;
    if ((g_traffic == 0 || g_peds == 0) && !g_keepClear && now >= s_nextSweep) {
        s_nextSweep = now + 1.0;
        clearArea(100.f, g_traffic == 0 && g_peds == 0 ? 0 : g_traffic == 0 ? 2 : 1, 2, false, true);
    }

    weather::tick(now);
    weatherfix::tick(now);

    // Freeze traffic & peds: once a second, freeze whatever is new around you.
    if (g_freeze && now >= g_nextFreeze) {
        g_nextFreeze = now + 1.0;
        auto add = [](const Entity& e) {
            for (const Entity& f : g_frozen) if (f == e) return;
            ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
            g_frozen.push_back(e);
        };
        const Area a = gather(80.f, 96, 8);
        const Vehicle mine = game::vehicle();
        for (const Ped& p : a.peds)
            if (!yours(p, mine) && !PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) add(p);
        for (const Vehicle& v : a.vehs) {
            bool carriesYours = false;
            for (int seat = -1; seat < 3 && !carriesYours; ++seat) {
                const Ped occ = VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, seat);
                carriesYours = occ.valid() && game::exists(occ) && yours(occ, mine);
            }
            if (!carriesYours) add(v);
        }
        g_frozen.erase(std::remove_if(g_frozen.begin(), g_frozen.end(), [](const Entity& e) { return !game::exists(e); }), g_frozen.end());
    }
    // Riot: every 2 s, arm new peds and point each idle one at a random neighbour.
    if (g_riot && now >= g_nextRiot) {
        g_nextRiot = now + 2.0;
        std::vector<Ped> crowd;
        const Vehicle mine = game::vehicle();
        for (const Ped& p : gather(60.f, 32, 6).peds)
            if (crowd.size() < 24 && !yours(p, mine)) crowd.push_back(p);
        for (size_t i = 0; i < crowd.size(); ++i) {
            Ped p = crowd[i];
            if (PED::IS_PED_DEAD_OR_DYING(p, TRUE)) continue;
            bool known = false;
            for (const Ped& r : g_rioters) known = known || r == p;
            if (!known) {
                game::giveWeaponSet(p, int(i % 3));
                PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
                g_rioters.push_back(p);
            }
            Ped target;
            if (g_riotPlayer && rand() % 4 == 0) target = me;
            else if (crowd.size() > 1) target = crowd[(i + 1 + size_t(rand()) % (crowd.size() - 1)) % crowd.size()];
            if (target.valid() && target != p && !PED::IS_PED_IN_COMBAT(p, target)) TASK::TASK_COMBAT_PED(p, target, 0, 0, 0, 0);
        }
        g_rioters.erase(std::remove_if(g_rioters.begin(), g_rioters.end(), [](const Ped& e) { return !game::exists(e); }), g_rioters.end());
    }
}

}  // namespace world
