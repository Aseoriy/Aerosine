// Kerosene - Pause Mission Timers (Mission). 0.15.5, for issues #387 and #466, by maqrashi (#536).
//
// A countdown is its script's own sum: what the game's clock says now, against what it said at the start. The scripts ask
// for the clock with two natives, GET_GAME_TIMER and _GET_GAME_TIMER_NON_SCALED_CLIPPED, each a small function that hands
// over a number of the game's. The game's own code reads those numbers all over, so they're left alone. While this is used,
// ViceHook's hookInstall has a function of Kerosene's in front of the two natives (it compares their bytes first), and a
// script gets a clock that stands still, goes on, or catches up (script_clock.h). The world, people, physics and the script
// engine's own waits go on.
//
// Only the game's own scripts get that clock: they're run by the game, so they ask from inside its image. ViceHook calls
// natives from its own DLL, so Kerosene (Grip, Brake Power, the drivetrain), its addons and other plugins have the game's
// time as ever.
//
//  - On: the scripts' clock stands still, and whatever a script times waits with it. That can't stay so for good: it goes
//    off by itself when the mission is over, after 10 minutes without a mission and after 30 in any case, and it isn't
//    remembered between sessions. The game's mission flag stayed off in the story missions seen so far, so there it's the
//    10 minutes.
//  - Off in a mission: the clock goes on from where it stood, so a countdown has the time it had.
//  - The mission is over: the clock runs a quarter faster until it isn't behind any more. Then both hooks come out.
//  - Kerosene hangs: ten seconds after its last turn the clock goes on by itself (script_clock.h, kLapse).
//  - Unload Kerosene, a reload and another copy of Kerosene that takes the game over (instance.cpp) take the hooks out at
//    once: the scripts' clock jumps on, and a countdown with it.
#include "kerosene.h"

#include "script_clock.h"
#include "vhx.h"

#include <algorithm>
#include <atomic>

#if defined(_WIN32) && defined(_MSC_VER)
#include <intrin.h>
#endif

extern HMODULE g_module;  // main.cpp

namespace mtimers {
bool simScript = false, simMission = false;  // the simulator: a game script asks now; the game's mission flag
namespace {
using scriptclock::Mode;
constexpr uintptr_t kImageSize = 0x0B06D000;    // build 1.0.2.1, as every address here
constexpr uintptr_t kMissionFlag = 0x098F84A8;  // u8, set by SET_MISSION_FLAG (weatherfix.cpp reads it too)

void onTimer(void* context);
void onPlain(void* context);
struct Clock {
    uintptr_t rva;     // the native's function
    uint8_t code[34];  // how it begins
    void (*ours)(void* context);
    void (*game)(void* context) = nullptr;  // the function as it was
    int hook = 0;                           // ViceHook's id, 0: not in
    int32_t now = 0;                        // the game's own at the last tick
};
Clock g_clocks[2] = {
    {0x03E85810, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x14, 0xE8, 0xCD, 0xD6,
                  0x76, 0xFC, 0x48, 0x8B, 0x4E, 0x08, 0x48, 0x98, 0x48, 0x89, 0x01, 0x48, 0x83, 0xC4, 0x20, 0x5E, 0xC3},
     onTimer},
    {0x03E857D0, {0x56, 0x48, 0x83, 0xEC, 0x20, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x14, 0xE8, 0xED, 0xB0,
                  0x1E, 0xFC, 0x48, 0x8B, 0x4E, 0x08, 0x48, 0x98, 0x48, 0x89, 0x01, 0x48, 0x83, 0xC4, 0x20, 0x5E, 0xC3},
     onPlain}};
// The rule of both clocks. The game's scripts run on several threads, also while a tick does: a new rule is made and then
// pointed to, so an ask goes by the old one or the new one, which say the same at that moment. A rule is never changed or
// freed (an ask may still be reading it): 48 bytes for each press of the switch.
struct Rules { scriptclock::Rule of[2]; };
const Rules g_first;
std::atomic<const Rules*> g_rule{&g_first};
std::atomic<int32_t> g_alive[2];     // each clock at the last tick: a pause lapses when it gets old
std::atomic<uint32_t> g_asks{0};  // the scripts' since it was switched on, for the log
bool g_on = false;
scriptclock::Watch g_watch;

// An ask, many a frame, on any thread: nothing here may wait, log or fault. In a native's context the place for the answer is
// at +8 and the number of arguments at +16.
void answer(int i, void* context, bool script) {
    g_clocks[i].game(context);
    const uint8_t* c = static_cast<const uint8_t*>(context);
    if (!script || *reinterpret_cast<const int32_t*>(c + 16) < 0) return;  // below 0 the game gives no answer either
    int64_t* out = *reinterpret_cast<int64_t* const*>(c + 8);
    // In this order: the game's clock (it's above), the sign of life, the rule. A tick sets the rule first and then the sign of
    // life, so a new sign of life never meets an old rule.
    const int32_t alive = g_alive[i].load();
    *out = scriptclock::told(g_rule.load()->of[i], int32_t(*out), alive);
    ++g_asks;
}
#if defined(_WIN32) && defined(_MSC_VER)
uintptr_t image() { return reinterpret_cast<uintptr_t>(getGameBase()); }
bool inGame(const void* caller) { return reinterpret_cast<uintptr_t>(caller) - image() < kImageSize; }
void onTimer(void* context) { answer(0, context, inGame(_ReturnAddress())); }
void onPlain(void* context) { answer(1, context, inGame(_ReturnAddress())); }
bool missionRuns() { return *reinterpret_cast<const volatile uint8_t*>(image() + kMissionFlag) != 0; }
#else
uintptr_t image() { return 0; }
void onTimer(void* context) { answer(0, context, simScript); }
void onPlain(void* context) { answer(1, context, simScript); }
bool missionRuns() { return simMission; }
#endif

bool used() { return g_clocks[0].hook != 0; }
Mode mode() { return g_rule.load()->of[0].mode; }
int64_t behind() {
    const Rules& r = *g_rule.load();
    return std::max(scriptclock::behind(r.of[0], g_clocks[0].now, g_alive[0]), scriptclock::behind(r.of[1], g_clocks[1].now, g_alive[1]));
}
void setRule(Mode to) {
    const Rules& was = *g_rule.load();
    Rules* r = new Rules;
    for (int i = 0; i < 2; ++i) r->of[i] = scriptclock::next(was.of[i], to, g_clocks[i].now, g_alive[i]);
    g_rule = r;
}

void takeOut() {
    for (Clock& k : g_clocks) {
        if (k.hook) vhx::calls().hookRemove(k.hook);
        k.hook = 0;
    }
}
bool putIn() {
    const vhx::Calls& vh = vhx::calls();
    if (!vh.hookInstall || !vh.hookRemove) return false;
    g_rule = &g_first;
    g_watch = scriptclock::Watch();  // the last pause can have ended without a turn (off, at once)
    for (Clock& k : g_clocks) {
        k.hook = vh.hookInstall(g_module, reinterpret_cast<void*>(image() + k.rva), reinterpret_cast<void*>(k.ours),
                                reinterpret_cast<void**>(&k.game), k.code, int(sizeof k.code));
        if (k.hook) continue;
        util::log("mission timers: ViceHook didn't put the hook at 0x%08X in", unsigned(k.rva));
        takeOut();
        return false;
    }
    return true;
}
void switched() {
    if (!g_on) {
        if (used()) util::notify("Mission timers go on from where they stood");
        return;
    }
    if (used() || putIn()) {
        g_asks = 0;
        return util::notify("Mission timers stand still. Other timed steps wait too: switch it off to go on");
    }
    g_on = false;
    util::notify("Couldn't pause the mission timers (ViceHook.log)");
}
std::string clockText() {
    if (!used()) return i18n::tr("The game's own");
    const char* text = mode() == Mode::Hold   ? "Stands still, %d s behind"
                       : mode() == Mode::Keep ? "%d s behind"
                                              : "Catching up, %d s behind";
    return util::fmt(i18n::tr(text).c_str(), int(behind() / 1000));
}
}  // namespace

void addItems(int missionMenu) {
    ui::get(missionMenu)
        .toggle("Pause Mission Timers", &g_on, "The countdowns of missions, races and challenges stand still while this is on. "
                "Other timed steps wait too: switch it off to go on with the time you had. It goes off by itself after 10 "
                "to 30 minutes, or when the game says that the mission is over.", [] { switched(); })
        .noSave()
        .exp()
        .markNew("0.15.5");
    if (getGameVersion() != KEROSENE_GAME_BUILD) ui::get(missionMenu).na();
    else ui::get(missionMenu).offIf(vhx::why(vhx::Feature::FunctionHooks));
    ui::get(missionMenu)
        .info("Mission Clock", "The time the game's scripts are told: the game's own, or how far behind it. After the mission "
              "it runs a quarter faster until it has caught up.", [] { return clockText(); })
        .markNew("0.15.5");
}

void tick(double now) {
    if (!used()) return;
    g_clocks[0].now = MISC::GET_GAME_TIMER();
    g_clocks[1].now = MISC::_GET_GAME_TIMER_NON_SCALED_CLIPPED();
    const bool mission = missionRuns();
    scriptclock::Step s = scriptclock::step(g_watch, g_on, mission, now);
    // A shop menu opened where you are is a script of the game's too: its clock goes on, and stands still again after it
    if (s.mode == Mode::Hold && nativeWardrobe::menuOpen()) s.mode = Mode::Keep;
    if (s.goOff) {
        g_on = false;
        util::notify("Pause Mission Timers went off by itself");
    }
    const Rules& r = *g_rule.load();
    bool renew = false;  // the game's clock began again, or Kerosene had no turn for a while and the pause lapsed
    for (int i = 0; i < 2; ++i)
        renew |= scriptclock::again(r.of[i], g_clocks[i].now) || scriptclock::lapsed(r.of[i], g_clocks[i].now, g_alive[i]);
    if (s.mode != mode()) {
        const char* does = s.mode == Mode::Hold ? "stands still" : s.mode == Mode::Keep ? "goes on" : "catches up";
        util::log("mission timers: the scripts' clock %s, %.1f s behind; a mission runs: %s; asked %u times", does,
                  double(behind()) / 1000.0, mission ? "yes" : "no", g_asks.load());
    }
    if (s.mode != mode() || renew) setRule(s.mode);
    for (int i = 0; i < 2; ++i) g_alive[i] = g_clocks[i].now;
    if (s.mode == Mode::CatchUp && !behind()) takeOut();
}

void off(bool atOnce) {
    g_on = false;
    if (atOnce) takeOut();
}
}  // namespace mtimers
