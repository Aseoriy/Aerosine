// Menu input rescue (src/tap_rescue.h, 0.14.2: #335): taps ViceHook's once-a-frame key read missed reach the menu,
// taps it saw never count twice.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\tap_rescue_test.cpp /Fe:build\tap_rescue_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/tap_rescue_test.cpp -o build/tap_rescue_test
#include "../src/tap_rescue.h"

#include <cstdio>
#include <cstdlib>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

// A simulated session: key taps of a given length, ViceHook reading the key state every `frame` ms (with `jitter`),
// the menu getting ViceHook's presses plus the rescued taps. Returns how many presses the menu got for `taps` taps.
struct Result { int handler = 0, rescued = 0; };
static Result simulate(int taps, uint32_t tapMs, uint32_t gapMs, uint32_t frame, uint32_t jitter, uint32_t start,
                       uint32_t skew = 0) {
    taps::Rescue r;
    Result out;
    const int key = 0x28;  // VK_DOWN
    uint32_t t = start, nextPoll = start + 3;
    bool was = false;
    std::vector<taps::Tap> pending;
    for (int i = 0; i < taps; ++i) {
        const uint32_t down = t, up = t + tapMs;
        // ViceHook's polls until this tap is over and the gap after it has passed.
        while (uint32_t(nextPoll - (up + gapMs)) > 0x80000000u) {
            const bool is = taps::within(nextPoll, down, up - 1);
            if (is && !was) { ++out.handler; r.seen(key, nextPoll + skew); }
            was = is;
            r.frame(nextPoll + 4);  // the menu's frame starts a few ms after ViceHook's read
            nextPoll += frame + (jitter ? uint32_t(std::rand()) % jitter : 0);
            // The game hands its window's messages over a frame later: the finished tap is looked at then.
            for (size_t k = 0; k < pending.size();) {
                if (uint32_t(nextPoll - pending[k].up) > 0x80000000u) { ++k; continue; }
                out.rescued += r.missed(pending[k]) ? 1 : 0;
                pending.erase(pending.begin() + long(k));
            }
            r.prune(nextPoll);
        }
        pending.push_back({key, down, up});
        t = up + gapMs;
    }
    for (const taps::Tap& p : pending) out.rescued += r.missed(p) ? 1 : 0;
    return out;
}

int main() {
    std::srand(335);
    // #335: 14 script frames a second (71 ms), quick 40 ms taps: about half are missed by the read alone.
    {
        const Result r = simulate(200, 40, 120, 71, 0, 1000);
        std::printf("14 a second, 40 ms taps: ViceHook %d, rescued %d of 200\n", r.handler, r.rescued);
        CHECK(r.handler < 200, "at 14 frames a second some quick taps fall between ViceHook's reads");
        CHECK(r.handler + r.rescued == 200, "every tap reaches the menu exactly once (14 a second)");
    }
    {
        const Result r = simulate(300, 25, 60, 33, 9, 5000);
        CHECK(r.handler + r.rescued == 300, "every tap reaches the menu exactly once (30 a second, jitter, fast taps)");
    }
    {
        const Result r = simulate(300, 90, 40, 16, 3, 77);
        CHECK(r.rescued == 0 && r.handler == 300, "60 a second, normal taps: ViceHook saw them all, nothing added");
    }
    {
        const Result r = simulate(100, 30, 50, 71, 20, 0xFFFFF000u);  // across GetTickCount's wrap
        CHECK(r.handler + r.rescued == 100, "across the 49-day wrap of the clock");
    }
    {
        const Result r = simulate(50, 400, 200, 71, 0, 2000);  // held keys: always seen
        CHECK(r.rescued == 0 && r.handler == 50, "a held key is ViceHook's, never added");
    }

    {
        // The handler's clock 80 ms off the messages' (it never is on Windows: the guard against counting twice).
        const Result r = simulate(200, 120, 80, 33, 5, 9000, 80);
        CHECK(r.rescued == 0, "a tap with one of ViceHook's reads inside is never added, whatever the clocks say");
    }

    // Matching rules.
    taps::Rescue r;
    r.seen(0x28, 1000);
    CHECK(!r.missed({0x28, 990, 1040}), "a press inside the tap is the same press");
    CHECK(r.missed({0x28, 1100, 1150}), "that press answered one tap: the next tap is new");
    r.seen(0x26, 2000);
    CHECK(r.missed({0x28, 1990, 2040}), "another key's press doesn't count");
    CHECK(!r.missed({0x26, 2010, 2060}), "a press up to 32 ms before the message's time (the tick step) still matches");
    r.seen(0x0D, 3000);
    CHECK(r.missed({0x0D, 3100, 3140}), "a press long before the tap doesn't");
    r.prune(3000 + taps::kKeepMs + 1);
    CHECK(r.seenCount() == 0, "old presses are dropped");
    r.frame(5050);
    CHECK(!r.missed({0x28, 5000, 5100}), "a frame from 40 ms after the down to the up: ViceHook read the key down");
    CHECK(r.missed({0x28, 5030, 5080}), "a frame too soon after the down (the read came before it) doesn't count");

    // Edges: two sources for one key (the key message and raw input), repeats.
    taps::Edges e;
    taps::Tap tap;
    CHECK(e.down(0x28, 100), "first down is a press");
    CHECK(!e.down(0x28, 101), "the same press from raw input is not another");
    CHECK(!e.down(0x28, 600), "auto-repeat is not a press");
    CHECK(e.up(0x28, 700, &tap) && tap.down == 100 && tap.up == 700, "the tap runs from the first down to the up");
    CHECK(!e.up(0x28, 701, &tap), "the second up (raw input after the message) is nothing");
    CHECK(!e.down(0, 1) && !e.down(256, 1), "keys outside 1..255 are ignored");

    std::printf("tap_rescue_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
