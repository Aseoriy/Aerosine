// A weather Kerosene set stays with a launcher's weather fix running (weather.cpp, 0.15.6, #644): the rules, apart from the game so
// that tests/weather_hold_test.cpp can run them.
//
// Many launchers fix the game's stuck weather: a forced weather, or the game's frozen flag, that stands unchanged in free roam for 15,
// 30 or 120 s is taken for one a script left behind, and let go of. A weather you picked looks just like that. Their count starts
// anew when either of the two changes, so every few seconds the flag goes the other way for a moment. While the weather is forced
// that changes nothing you can see: forced or frozen, the game shows the same one.
#pragma once

namespace weatherhold {
constexpr double kEvery = 4;      // seconds from one flip to the next: three of them in the shortest count
constexpr double kFlip = 0.1;     // seconds a flip lasts at least, and
constexpr int kFlipTicks = 2;     // ticks: the game's weather update has to see it, and its frames (10 a second at worst) aren't our ticks
constexpr double kAgain = 1;      // seconds to the next try when it may not flip now

struct State {
    bool flipped = false;
    int ticks = 0;     // since the flip
    double since = 0;  // when it was
    double next = 0;   // the next one
};

// What the flag has to be now. KEEP: Keep This Weather is on, which freezes the weather.
inline bool flag(const State& s, bool keep) { return keep != s.flipped; }

// The flag was set for good (to KEEP): a flip under way is over, and the next is a whole period from now.
inline void start(State& s, double now) {
    s = State();
    s.next = now + kEvery;
}

// Has step() anything to do? MAY costs a few reads, so it's only worked out then.
inline bool due(const State& s, double now) { return s.flipped || now >= s.next; }

// Every tick. MAY: the weather in the game is still ours, and nobody else has the flag. True: the flag changes, to flag().
inline bool step(State& s, double now, bool may) {
    if (s.flipped) {
        ++s.ticks;
        if (may && (s.ticks < kFlipTicks || now - s.since < kFlip)) return false;
        start(s, now);
        return true;
    }
    if (now < s.next) return false;
    s.next = now + kAgain;
    if (!may) return false;
    s.flipped = true;
    s.since = now;
    return true;
}
}  // namespace weatherhold
