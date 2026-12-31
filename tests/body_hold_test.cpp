// Body Shape's held controls (src/body_hold.h, #415, #452). No game, no Windows. From akarakalp's test in pull request #421.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\body_hold_test.cpp /Fe:build\body_hold_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/body_hold_test.cpp -o build/body_hold_test
#include "../src/body_hold.h"

#include <cstdio>

namespace {
int g_pass = 0, g_fail = 0;
void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    ++(ok ? g_pass : g_fail);
}

// A body on a game running at fps. Control 1: the one that's set; 2: its other input, wanted at the character's own value.
struct Game {
    bodyhold::Held held;
    std::map<uint32_t, float> body{{1, 0.10f}, {2, 0.20f}, {3, 0.30f}}, own = body, want{{1, 0.60f}, {2, 0.20f}};
    double t = 100.0;
    int writes = 0;
    bool driven = false;  // the game writes its own value of control 1 every frame
    bodyhold::Pass last;
    void frame(double fps = 60) {
        if (driven) body[1] = own[1];
        last = held.frame(
            want, t, [&](uint32_t id, float* v) { return body.count(id) ? (*v = body[id], 1) : -1; },
            [&](uint32_t id, float v) { body[id] = v; ++writes; return true; },
            [&](uint32_t id, float* v) { return own.count(id) ? (*v = own[id], true) : false; });
        t += 1.0 / fps;
    }
    int run(double secs, double fps = 60) {
        const int was = writes;
        for (const double end = t + secs; t < end;) frame(fps);
        return writes - was;
    }
};
}  // namespace

int main() {
    using namespace bodyhold;
    {
        Game g;
        check(g.run(10) == 1 && g.body[1] == 0.60f && g.body[2] == 0.20f && g.held.written.count(1) && !g.held.written.count(2),
              "a value the game leaves alone is written once and stays");
        check(g.run(60) == 0, "nothing is written while nothing changes");
        g.body[1] = 0.10f;
        g.frame();
        check(g.body[1] == 0.60f, "set back by the game: written again at once");
    }
    {   // written once more: a hair off for one frame, then as set
        Game g;
        g.run(1);
        g.held.again(true);
        g.frame();
        const bool moved = g.body[1] != 0.60f && std::fabs(g.body[1] - 0.60f) < 0.021f && g.body[2] != 0.20f;
        g.frame();
        check(moved && g.body[1] == 0.60f && g.body[2] == 0.20f, "written once more: each value moves a hair for one frame and is back in the next");
        check(g.run(5) == 0, "and that's all");
        // a store that shows a write only a frame later doesn't keep the hair
        g.held.again(true);
        g.frame();
        const float late = g.body[1];
        g.body[1] = 0.60f;
        g.frame();
        check(late != 0.60f && g.writes >= 2 && g.body[1] == 0.60f, "the value is written in the next frame also when it reads right already");
    }
    {   // Reset Body between the two frames: also the input that was at its own value by itself goes back
        Game g;
        g.run(1);
        g.held.again(true);
        g.frame();
        const bool noted = g.held.written.count(1) && g.held.written.count(2);  // what Unload puts back
        g.want.clear();
        g.frame();
        check(noted && g.body == g.own && g.held.written.empty(), "Reset Body right after the nudge: every input is the character's own again");
    }
    for (double fps : {20.0, 60.0, 144.0}) {
        Game g;
        g.driven = true;
        g.run(20, fps);  // a save loading: the game writes its own body
        const bool gaveUp = g.body[1] == g.own[1] && g.run(1, fps) == 0;
        g.driven = false;
        const bool still = g.run(5, fps) == 0;
        g.held.again(true);
        g.run(1, fps);
        char what[120];
        std::snprintf(what, sizeof what, "the game writes its own body for 20 s (a load): ours is back once it has settled (%.0f fps)", fps);
        check(gaveUp && still && g.body[1] == 0.60f, what);
    }
    {   // one an animation drives
        Game g;
        g.driven = true;
        check(g.run(10) == kFights && g.held.written.count(1), "a control an animation drives is left to the game");
        g.held.again(false);
        const int clothes = g.run(5);
        check(clothes == 2 && g.body[1] == g.own[1], "other clothes: it isn't touched again (only the other input is nudged)");
        g.held.again(true);
        const int trial = g.run(20) - 2;
        check(trial == kTrial, "after a load: a trial of a few frames, then left again");
        check(g.last.left.empty() && g.last.lost == 0, "a trial that fails isn't counted as another mod's doing");
        g.held.fresh();
        g.driven = false;
        g.run(1);
        check(g.body[1] == 0.60f, "a slider moved: it's tried from the start");
    }
    for (double fps : {23.0, 30.0, 43.0, 60.0, 144.0})  // in game, 2026-12-29: 23 to 43 frames a second, and the neck twitched for the whole session
        for (int every : {2, 3, 6}) {
            Game g;
            g.run(1, fps);
            int n = 0, late = 0;
            for (int i = 0; i < int(fps * 60); ++i) {
                if (i % every == 0) g.body[1] = g.own[1];
                const int was = g.writes;
                g.frame(fps);
                n += g.writes - was;
                if (i > fps * 4) late += g.writes - was;
            }
            char what[120];
            std::snprintf(what, sizeof what, "set back every %d frames at %.0f fps: left to the game within 4 s (%d writes)", every, fps, n);
            check(late == 0 && n <= kFights, what);
        }
    {   // another mod has the body
        Game g;
        g.run(1);
        g.held.leave(g.want);
        g.body[1] = 0.90f;
        g.held.again(true);
        check(g.run(10) == 0 && g.body[1] == 0.90f, "left to another mod: nothing is written after a load either");
        g.held.fresh();
        g.run(1);
        check(g.body[1] == 0.60f, "until a slider moves");
    }
    {
        Game g;
        g.want[9] = 1.f;  // a control this body doesn't have
        g.run(1);
        check(!g.body.count(9) && !g.held.written.count(9), "a control the body doesn't have is left out");
        int n = 0;
        for (int i = 0; i < 60; ++i) g.body[1] = 0.10f, g.run(2), n += g.body[1] == 0.60f;
        check(n == 60, "a value the game resets every two seconds is simply put back");
    }
    {   // Again: a load (faded out until 15 s), then a change of clothes at 60 s
        Again a;
        int early = 0, afterLoad = 0, quiet = 0, afterClothes = 0;
        double first = 0;
        bool load = true, clothes = true;
        for (double t = 0; t < 100; t += 1.0 / 60) {
            if (!a.look(t) || !a.due(t, t < 15, t < 12 ? 1u : t < 18 ? 2u : t < 60 ? 3u : 4u)) continue;
            if (t < 15) ++early;
            else if (t < 18) first = t;
            else if (t < 30) ++afterLoad, load = load && a.load();
            else if (t < 60) ++quiet;
            else ++afterClothes, clothes = clothes && !a.load();
        }
        check(!early && first > 15.4 && first < 16.6, "a load: written again about a second after the fade");
        check(afterLoad == kAgains && load, "its clothes arriving a moment later start the three over, still as a load");
        check(!quiet, "nothing changes: nothing is written again");
        check(afterClothes == kAgains && clothes, "other clothes: written again, and not taken for a load");
    }
    {
        Again a;
        int n = 0;
        for (double t = 0; t < 60; t += 1.0 / 60) n += a.look(t) && a.due(t, false, uint64_t(t / 0.5));
        check(n == 0, "a body that keeps changing is waited for");
        const float hi = nudged(1.5f), lo = nudged(-1.f), zero = nudged(0.f);
        check(hi < 1.5f && hi > 1.4f && lo > -1.f && lo < -0.9f && zero != 0.f, "the nudge is small and never past a limit");
    }
    std::printf("body_hold_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
