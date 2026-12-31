// Match PC Clock and Faster Clock (world.cpp, 0.15.5): the rules, apart from the game so that tests/pc_clock_test.cpp can run
// them.
//
// Both rows change the pace of the game's own clock (_SET_MILLISECONDS_PER_GAME_MINUTE) and leave the counting to the game: a
// minute, midnight and the date come as they always do, and the light moves on without jumps. Match PC Clock also sets the
// time when it's off by more than a little.
//
// A new pace never goes on together with a comparison: the game keeps the milliseconds it has counted of the minute, so with a
// shorter one up to 100 minutes go by at once (in game, 2026-12-29: taken for the game's doing, and the clock went at its own
// pace for 30 s in between, again and again). The minute is started anew first (Do::level), and the next look compares.
//
// The game goes first. A mission, a paused clock, a pace a script set, or a time the game itself changed (a bed, a load, a
// scene that lets the hours pass) has the clock back at the game's own pace until kQuiet seconds after: a script that waits for
// an hour must get there.
#pragma once
#include <algorithm>
#include <cstdlib>

namespace pcclock {
constexpr int kDay = 86400;          // game seconds
constexpr int kGamePace = 5000;      // the game's own: ms to a game minute (what VI_RESET_MILLISECONDS_PER_GAME_MINUTE sets)
constexpr int kRealPace = 60000;     // the PC clock's
constexpr int kNear = 5;             // game seconds off that don't matter
constexpr int kMidnight = 300;       // SET_CLOCK_TIME takes no date: this close to midnight the game's clock takes the step itself
constexpr int kJump = 90;            // game seconds more than the pace gives: the game moved its clock
constexpr double kHitch = 1.5;       // seconds of real time as well: at 20 minutes a second a hitch is minutes
constexpr double kQuiet = 30;        // seconds of real time

struct Look {
    double now;      // real time
    int time;        // the game's clock, seconds since midnight
    int pace;        // ms to a game minute now
    bool frozen;     // Freeze Clock (Kerosene's own)
    bool busy;       // a mission or activity, a black screen, or the game's clock is paused (not by Freeze Clock)
};
struct State {
    int last = -1;       // the game's clock at the last look, -1: none to compare with
    double lastAt = 0;
    double quietAt = 0;  // the game has its clock until then
    int ours = 0;        // the pace set last, 0: the game's
};
struct Do {
    int pace = 0;        // set this pace, 0: leave it
    int time = -1;       // set this time, -1: leave it
    bool level = false;  // the minute to its start before the pace is set
    bool waits = false;  // the game has its clock
};

// How far a is ahead of b, the short way round.
inline int apart(int a, int b) {
    const int d = ((a - b) % kDay + kDay) % kDay;
    return d > kDay / 2 ? d - kDay : d;
}

// A look at the clock, a few times a second. want: the pace, pc: the PC's time of day in seconds, -1: only the pace matters.
inline Do step(State& s, const Look& l, int want, int pc) {
    Do d;
    if (l.frozen) {  // it stands still, and goes on at once after
        s.last = -1;
        if (!l.busy) return d;
    }
    if (s.last >= 0) {
        const int fast = s.ours ? std::min(l.pace, s.ours) : l.pace;
        const double most = fast > 0 ? (l.now - s.lastAt) * 60000.0 / fast : kDay;  // as far as it can have gone by itself
        const int moved = apart(l.time, s.last);
        if (most < kDay / 3 && (moved < -kNear || moved > most + kJump + kHitch * 60000.0 / std::max(fast, 1))) s.quietAt = l.now + kQuiet;
    }
    s.last = l.time;
    s.lastAt = l.now;
    // A pace that's neither the game's nor ours is a script's (or another trainer's).
    const bool other = l.pace != kGamePace && l.pace != want && l.pace != s.ours;
    if (l.busy || other) s.quietAt = l.now + kQuiet;
    if (l.now < s.quietAt) {
        if (s.ours && l.pace == s.ours) d.pace = kGamePace, s.last = -1;
        s.ours = 0;
        d.waits = true;
        return d;
    }
    if (l.pace != want) {
        const bool first = s.ours != want;
        d.pace = want;
        d.level = first && want < l.pace;
        s.ours = want;
        s.last = -1;
        if (first) return d;  // the PC's time at the next look, when the seconds count by it
    }
    s.ours = want;
    if (pc < 0) return d;
    const int off = std::abs(pc - l.time);
    if (off < kNear || off > kDay - kMidnight) return d;  // near enough, or midnight lies between the two
    d.time = pc;
    if (s.last >= 0) s.last = pc;
    return d;
}

// Both rows off, or Kerosene goes: the pace to set, 0: it's the game's or a script's already.
inline int giveBack(State& s, int pace) {
    const int set = s.ours && pace == s.ours && pace != kGamePace ? kGamePace : 0;
    s = State();
    return set;
}
}  // namespace pcclock
