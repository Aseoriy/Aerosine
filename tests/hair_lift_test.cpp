// Stand Straight When Taller: the body and its hair at the same height in every frame (src/hair_lift.h, 0.15.5). No game.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\hair_lift_test.cpp /Fe:build\hair_lift_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/hair_lift_test.cpp -o build/hair_lift_test
#include "../src/hair_lift.h"

#include <cstdio>
#include <vector>

using namespace hairlift;
static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) {
    std::printf("  %s  %s\n", ok ? "PASS" : "FAIL", what);
    ++(ok ? g_pass : g_fail);
}

// The game's pipeline as the recorder saw it: state -> input, input -> state and -> the hair's frame, then the pose.
struct Game {
    Book book;
    std::vector<float> mem = std::vector<float>(4096, 0.f);  // a frame's root height, by "address"
    uintptr_t state = 1, hair = 2;
    float root = 0.9f, last = 0.9f, want = 0;  // the movement's height, and the lift the pose asks for
    float body = 0, worst = 0, sunk = 0, jump = 0, was = -1;
    bool old = false;                // as 0.15.0 had it: the body gets the lift just worked out
    int apart = 0, alone = 0;
    Game() { mem[state] = root; }
    void copy(uintptr_t from, uintptr_t to) {
        mem[to] = mem[from];
        float put = 0;
        book.copy(from, to, mem[from], mem[to], &put);
        mem[to] = put;
    }
    void pass(uintptr_t work, int extra = 0) {
        copy(state, work);
        sunk = std::max(sunk, std::fabs(mem[work] - last));  // the input: the state without any lift
        mem[work] = last = root;
        copy(work, state);
        copy(work, hair);
        for (int i = 0; i < extra; ++i) copy(work, hair + 1 + uintptr_t(i));
        const Book::Pose p = book.pose(work, mem[work]);
        alone += !p.copied;
        const float then = next(book.now(), want), lift = old ? then : applied(p.lift);
        body = root + lift;
        if (lift > 0) book.lifted(work, mem[work] = body, lift);
        book.now(then);
        const float off = std::fabs(mem[hair] - body);
        worst = std::max(worst, off), apart += off > 1e-6f;
        if (was >= 0) jump = std::max(jump, std::fabs(body - was));
        was = body;
    }
};
// The lift a run asks for: 12 to 24 mm, twice a stride (what the recorder has for Ashton's Lucia at 103%).
static float stride(int i) { return 0.018f + 0.006f * std::sin(float(i) * 0.6f); }

int main() {
    {   // the fault, so that this test would have found it
        Game g;
        g.old = true;
        for (int i = 0; i < 2000; ++i) g.want = 0.018f, g.pass(10 + uintptr_t(i % 3));
        const int still = g.apart;
        g.apart = 0, g.worst = 0;
        for (int i = 0; i < 2000; ++i) g.want = stride(i), g.pass(10 + uintptr_t(i % 3));
        std::printf("        (as it was: %d apart standing, %d running, %.2f mm)\n", still, g.apart, double(g.worst) * 1000);
        check(still < 20 && g.apart > 1500 && g.worst > 0.002f, "as it was: together while standing, millimetres apart in nearly every frame while running");
    }
    for (int frames : {1, 2, 3, 13, 64, 200}) {  // working frames in turn; more than the list holds as well
        Game g;
        for (int i = 0; i < 300; ++i) g.want = 0.018f, g.pass(100 + uintptr_t(i % frames));
        for (int i = 0; i < 5000; ++i) g.want = stride(i), g.pass(100 + uintptr_t(i % frames), 2);
        char what[120];
        std::snprintf(what, sizeof what, "running, %d working frames: body and hair never apart (%d passes, worst %.4f mm)", frames, g.apart, double(g.worst) * 1000);
        check(g.apart == 0 && g.worst < 1e-6f && g.alone <= 1, what);
        std::snprintf(what, sizeof what, "%d working frames: the input never holds a lift, and the body moves 3 mm a pass at most (%.2f mm)", frames, double(g.jump) * 1000);
        check(g.sunk < 1e-5f && g.jump <= kRate + 1e-5f, what);
    }
    {   // a frame never seen before, in the middle of a run: the recorder had 11 of them in five seconds
        Game g;
        for (int i = 0; i < 500; ++i) g.want = stride(i), g.pass(10);
        const int before = g.apart;
        for (int i = 0; i < 500; ++i) g.want = stride(i), g.pass(1000 + uintptr_t(i));
        check(before == 0 && g.apart == 0, "a new working frame in every pass: its first copies have the lift too");
    }
    {   // sits down, gets up, runs again
        Game g;
        for (int i = 0; i < 3000; ++i) g.want = i / 100 % 2 ? 0.f : stride(i), g.pass(10 + uintptr_t(i % 3));
        check(g.apart == 0 && g.jump <= kRate + kLeast + 1e-5f, "sitting down and getting up over and over: together, and 5 mm at most as the lift ends");
        g.want = 0;
        for (int i = 0; i < 20; ++i) g.pass(10);
        check(g.body == g.root && g.mem[g.hair] == g.root, "nothing to lift: the game's own height, to the bit");
    }
    {   // the movement itself goes up and down (stairs, a jump), and stands at exactly one height
        Game g;
        for (int i = 0; i < 3000; ++i) g.root = 0.9f + (i > 1500 ? 0.2f * std::sin(float(i) * 0.1f) : 0.f), g.want = stride(i), g.pass(10 + uintptr_t(i % 2));
        check(g.apart == 0, "stairs, jumps and a root that doesn't move at all: together");
    }
    {   // posed twice from the same frame
        Game g;
        for (int i = 0; i < 50; ++i) g.want = 0.02f, g.pass(10);
        const Book::Pose p = g.book.pose(10, g.mem[10]);
        check(p.copied && p.pre > 0 && p.pre == p.lift && std::fabs(g.mem[10] - p.pre - g.root) < 1e-6f, "posed again from a lifted frame: the same lift, not one on top");
    }
    {   // the state copied somewhere that nothing is posed from (seen at the start of a mission)
        Game g;
        for (int i = 0; i < 200; ++i) {
            g.want = stride(i), g.pass(10 + uintptr_t(i % 3));
            if (i % 10 == 5) g.copy(g.state, 50);
        }
        for (int i = 0; i < 5; ++i) g.pass(10);
        g.hair = 50;
        g.apart = 0;
        for (int i = 0; i < 200; ++i) g.want = stride(i), g.pass(10 + uintptr_t(i % 3));
        check(g.apart == 0, "and later the hair's own frame there: it isn't taken for an input for long");
    }
    {   // other characters' frames and heights that can't be
        Game g;
        for (int i = 0; i < 100; ++i) g.want = 0.02f, g.pass(10);
        float put = 0;
        const Copy c = g.book.copy(700, 701, 1.f, 1.f, &put);
        check(c == Copy::Other && put == 1.f, "a copy that has nothing to do with the body's frames is left alone");
        check(next(0.01f, NAN) == 0.f && applied(NAN) == 0.f && applied(0.6f) == 0.f && next(0, 0.02f) == kRate, "no lift from a pose that can't be read");
        g.book.clear();
        check(g.book.now() == 0 && g.book.copy(10, 2, 1.f, 1.f, &put) == Copy::Other, "another skeleton: from the start");
    }
    std::printf("hair_lift_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
