// Menu input rescue (src/tap_rescue.h, 0.14.2: #335): taps ViceHook's once-a-frame key read missed reach the menu,
// taps it saw never count twice.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\tap_rescue_test.cpp /Fe:build\tap_rescue_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/tap_rescue_test.cpp -o build/tap_rescue_test
#include "../src/tap_rescue.h"

#include <algorithm>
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

// ---- Pad buttons (#386) -----------------------------------------------------------------------------------------------
// The pad thread (padTapMain) samples XInput every 4 ms through Debounce; the menu's frame first polls ViceHook's pad state
// (pollPad: a press on its down edge, seen() at the menu's clock, every button shown down marks the pad thread's press
// number), then looks at the taps (rescueTaps: a pad tap waits one frame, and one whose press ViceHook showed is never
// added). `lag`: how long after ViceHook read the pad the menu's code runs and reads its clock. Returns the menu's
// presses for one run, the button's physical state given by down(t).
struct PadRun { int poll = 0, rescued = 0; };
static uint32_t g_sampleMs = 4;  // the pad thread's Sleep(4); about 16 under Windows' default timer resolution
template <typename Down>
static PadRun padSim(Down down, uint32_t frameMs, uint32_t lag, uint32_t phase) {
    const int key = 0xCC;  // VK_GAMEPAD_DPAD_DOWN
    taps::Rescue r;
    taps::Debounce deb;
    taps::GenSet saw;
    std::vector<taps::Tap> queue, held;
    PadRun out;
    bool was = false;
    uint32_t read = 1000 + phase;  // ViceHook's next read of the pad
    for (uint32_t t = 1000; t < 2000; ++t) {
        if (t % g_sampleMs == 0) {
            taps::Tap tap;
            if (deb.sample(key, down(t), t - t % 16, t, &tap)) queue.push_back(tap);  // GetTickCount's 16 ms steps
        }
        if (t != read + lag) continue;
        const uint32_t stamp = t - t % 16;
        const bool is = down(read);  // what ViceHook read, `lag` ms ago
        if (is && !was) {  // as padShown: which of the thread's presses this is, from what the thread says now
            const uint32_t gen = deb.gen(key);
            saw.mark(taps::shownPress(gen, deb.down(key), t - deb.lastUp(key), saw.has(gen)));
            ++out.poll;
            r.seen(key, stamp);
        }
        was = is;
        std::vector<taps::Tap> got;
        got.swap(held);
        held.swap(queue);
        r.frame(stamp);
        for (const taps::Tap& tap : got) {
            r.missed(tap);  // as rescueTaps: asked, so a press it matches is used up, but a pad tap goes by its number
            if (!saw.has(tap.gen)) ++out.rescued;
        }
        r.prune(stamp);
        read += frameMs;
    }
    return out;
}

// Every alignment of the frames to the press: the fewest and the most presses the menu got.
template <typename Down>
static void padExpect(Down down, uint32_t frameMs, uint32_t lag, int want, const char* what) {
    int lo = 99, hi = 0;
    for (uint32_t phase = 0; phase < frameMs; ++phase) {
        const PadRun p = padSim(down, frameMs, lag, phase);
        lo = std::min(lo, p.poll + p.rescued), hi = std::max(hi, p.poll + p.rescued);
    }
    if (lo != want || hi != want) std::printf("  (%s: %d to %d presses, want %d)\n", what, lo, hi, want);
    CHECK(lo == want && hi == want, what);
}

static void padTests() {
    // Debounce on its own.
    {
        taps::Debounce d;
        taps::Tap tap;
        const int k = 0xC3;  // VK_GAMEPAD_A
        CHECK(!d.sample(k, true, 100, 100, &tap) && !d.pressed(k) && d.gen(k) == 1,
              "one sample down is no press yet, but has its number");
        CHECK(!d.sample(k, true, 100, 104, &tap) && d.pressed(k) && d.gen(k) == 1, "two in a row are press 1");
        CHECK(!d.sample(k, false, 112, 112, &tap) && !d.sample(k, true, 112, 116, &tap) && d.pressed(k),
              "up for one sample in a press is chatter: still the same press");
        CHECK(!d.sample(k, false, 160, 160, &tap) && !d.sample(k, false, 160, 164, &tap), "up 4 ms: not let go yet");
        bool done = false;
        CHECK(!d.sample(k, false, 160, 168, &tap), "up 8 ms: not let go yet either");
        for (uint32_t f = 172; f <= 180 && !done; f += 4) done = d.sample(k, false, 176, f, &tap);
        CHECK(done && tap.key == k && tap.down == 100 && tap.up == 160 && tap.gen == 1,
              "up 12 ms: the tap runs from the first down to the first up, as press 1");
        CHECK(!d.sample(k, true, 192, 192, &tap) && !d.sample(k, false, 192, 196, &tap) && !d.pressed(k),
              "a 4 ms blip after the release is no press");
        CHECK(!d.sample(k, true, 208, 208, &tap) && !d.sample(k, true, 208, 212, &tap) && d.gen(k) == 3,
              "the next press gets a number of its own (the blip's is left unused)");
        CHECK(!d.sample(0, true, 1, 1, &tap) && !d.sample(256, true, 1, 1, &tap), "keys outside 1..255 are ignored");
    }
    // GenSet.
    {
        taps::GenSet s;
        s.mark(0);
        CHECK(!s.has(0) && !s.has(1), "nothing marked");
        s.mark(3), s.mark(5);
        CHECK(s.has(3) && s.has(5) && !s.has(4) && !s.has(6), "marked presses only");
        s.mark(40);
        CHECK(s.has(40) && !s.has(5) && !s.has(3), "older than the last 32 are forgotten");
        s.mark(39);
        CHECK(s.has(39) && s.has(40), "a press marked late still counts");
    }
    // One press, as a player makes it, at the frame rates of #335 and #386 and with the menu's clock behind the read.
    auto clean = [](uint32_t t) { return t >= 1100 && t < 1190; };
    auto chatterUp = [](uint32_t t) { return (t >= 1100 && t < 1190) || (t >= 1196 && t < 1202); };
    auto chatterDown = [](uint32_t t) { return (t >= 1100 && t < 1106) || (t >= 1112 && t < 1202); };
    auto quick = [](uint32_t t) { return t >= 1100 && t < 1140; };
    auto twoQuick = [](uint32_t t) { return (t >= 1100 && t < 1140) || (t >= 1180 && t < 1220); };
    auto between = [](uint32_t t) { return t >= 1102 && t < 1142; };  // down between two of the thread's samples
    const struct { uint32_t frame, lag; const char* name; } rates[] = {
        {16, 0, "60 fps"}, {33, 0, "30 fps"}, {71, 0, "14 fps"}, {71, 50, "14 fps, menu 50 ms behind"},
        {100, 80, "10 fps, menu 80 ms behind"}};
    char what[200];
    for (uint32_t sample : {4u, 16u}) {
    g_sampleMs = sample;
    for (const auto& rt : rates) {
        std::snprintf(what, sizeof what, "pad (%u ms samples), %s: a clean 90 ms press is one press", unsigned(g_sampleMs), rt.name);
        padExpect(clean, rt.frame, rt.lag, 1, what);
        std::snprintf(what, sizeof what, "pad (%u ms samples), %s: chatter as it's let go is no second press (#386)", unsigned(g_sampleMs), rt.name);
        padExpect(chatterUp, rt.frame, rt.lag, 1, what);
        std::snprintf(what, sizeof what, "pad (%u ms samples), %s: chatter as it goes down is no second press (#386)", unsigned(g_sampleMs), rt.name);
        padExpect(chatterDown, rt.frame, rt.lag, 1, what);
        std::snprintf(what, sizeof what, "pad (%u ms samples), %s: a quick 40 ms tap is one press (#335)", unsigned(g_sampleMs), rt.name);
        padExpect(quick, rt.frame, rt.lag, 1, what);
        std::snprintf(what, sizeof what, "pad (%u ms samples), %s: two quick taps are two presses (#335)", unsigned(g_sampleMs), rt.name);
        padExpect(twoQuick, rt.frame, rt.lag, 2, what);
        std::snprintf(what, sizeof what, "pad (%u ms samples), %s: a tap ViceHook reads before the thread's sample is one press", unsigned(g_sampleMs), rt.name);
        padExpect(between, rt.frame, rt.lag, 1, what);
    }
    }
    g_sampleMs = 4;
    // A held d-pad that reads up for 5 ms: whatever ViceHook's own read makes of it, nothing is added.
    auto flicker = [](uint32_t t) { return (t >= 1100 && t < 1150) || (t >= 1155 && t < 1300); };
    for (const auto& rt : rates) {
        int added = 0;
        for (uint32_t phase = 0; phase < rt.frame; ++phase) added += padSim(flicker, rt.frame, rt.lag, phase).rescued;
        std::snprintf(what, sizeof what, "pad, %s: a 5 ms flicker in a held press adds nothing (#386)", rt.name);
        CHECK(added == 0, what);
    }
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

    padTests();
    std::printf("tap_rescue_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
