// Make It My Personal Vehicle (src/personal_vehicle_rules.h, 0.15.5, #419): another car's place is only taken after a second press, the game is
// asked once and then only waited for, and it's said when the car from before is gone from the garage.
// MSVC: cl /nologo /std:c++17 /O2 /EHsc /W4 /WX tests\personal_vehicle_test.cpp /Fe:build\personal_vehicle_test.exe
#include "../src/personal_vehicle_rules.h"

#include <cstdio>
#include <initializer_list>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

int main() {
    using namespace personalVehicle;
    State s;
    CHECK(next(s) == Step::Register, "no personal vehicle yet: registered at once");
    s.equipped = s.tracked = s.trackedBefore = 0x4276AB1A;
    CHECK(next(s) == Step::Confirm, "there is one already: asked first");
    s.equipped = 0;
    CHECK(next(s) == Step::Confirm, "the story follows one the garage doesn't name: asked too");
    s.equipped = 0x4276AB1A, s.tracked = s.trackedBefore = 0;
    CHECK(next(s) == Step::Confirm, "and the other way round");
    s.tracked = s.trackedBefore = 0x4276AB1A;
    s.confirmed = true;
    CHECK(next(s) == Step::Register, "pressed again: registered");
    s.asked = true;
    CHECK(next(s) == Step::Wait, "the game is asked once only");
    s.serial = 0x175FC8F4;
    CHECK(next(s) == Step::Wait, "registered, not the lead's yet");
    s.equipped = 0x175FC8F4;
    s.sinceAskedMs = 500;
    CHECK(next(s) == Step::Wait, "the lead's, the game may still follow it by itself");
    s.sinceAskedMs = 1500;
    CHECK(next(s) == Step::Wait, "it still follows the one before: only waited for");
    s.tracked = 0;
    CHECK(next(s) == Step::Wait, "it follows nothing: only waited for too");
    s.sinceAskedMs = 9000;
    s.tracked = 0x175FC8F4;
    CHECK(next(s) == Step::Done, "both name it, however late");
    s.tracked = 0x99999999;
    s.sinceAskedMs = 999;
    CHECK(next(s) == Step::Wait, "a third one in the first second: not decided yet");
    s.sinceAskedMs = 1000;
    CHECK(next(s) == Step::Another, "the game follows a third one now: left alone");
    State own;
    own.serial = own.equipped = own.tracked = own.trackedBefore = 5;
    CHECK(next(own) == Step::Already, "yours already: nothing is asked of the game");
    for (const bool confirmed : {false, true}) {
        own.confirmed = confirmed;
        own.tracked = own.trackedBefore = 7;
        CHECK(next(own) == Step::Wait, "yours, but the story follows another one: nothing is asked of the game");
        own.tracked = own.trackedBefore = 0;
        CHECK(next(own) == Step::Wait, "yours, but the story follows none: the same");
    }
    CHECK(goesOn(false, 9999, 0, 0) && !goesOn(false, 10000, 0, 0), "never asked: 10 s");
    CHECK(goesOn(true, 9500, 0, 0) && goesOn(true, 19000, 9500, 19) && goesOn(true, 39499, 29999, 0), "asked at 9.5 s: it still gets its full time");
    CHECK(!goesOn(true, 19500, 10000, 20), "20 answers are enough");
    CHECK(!goesOn(true, 39500, 30000, 0), "no answers: 30 s after it was asked");
    CHECK(lost(5, {4, 5}, {4, 6}) && !lost(5, {4, 5}, {5, 6}) && !lost(5, {4}, {4}) && !lost(0, {0}, {}), "the one before is gone from the garage");
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
