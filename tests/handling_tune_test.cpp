// Kerosene - the Handling Tuner's numbers and a license plate's text (src/handling_tune.h).
//
//   cl /std:c++17 /EHsc /MT /utf-8 /W4 /WX /Isrc tests\handling_tune_test.cpp
#define NOMINMAX
#include "../src/handling_tune.h"
#include <cstdio>

static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) ++g_failed, printf("FAILED: %s\n", what);
}
int main() {
    using namespace tune;
    check(Tune{}.stock() && setupOf(Tune{}) == 0, "a new tune is Stock");
    for (int i = 0; i < kSetupCount; ++i) {
        const Tune& t = kSetups[i].tune;
        check(setupOf(t) == i, "each setup is told apart from the others");
        check(read(write(t)) == t, "a setup is within the sliders' ranges and comes back from the file");
        for (int p = 0; p < Parts; ++p) check((t.v[p] - kRange[p].low) % kRange[p].step == 0, "a setup sits on a slider's step");
    }
    for (const Range& r : kRange) check(r.low < 100 && r.high > 100 && (100 - r.low) % r.step == 0, "a slider can go back to 100");
    Tune own;
    own.v[Weight] = 110;
    check(setupOf(own) == kCustom && !own.stock(), "a moved slider is Custom");

    check(pickSetup(0, kCustom) == kSetupCount - 1, "Left from Stock goes past Custom");
    check(pickSetup(kSetupCount - 1, kCustom) == 0, "Right from the last goes past Custom");
    check(pickSetup(kCustom, 0) == 0 && pickSetup(1, 2) == 2, "the others are what was picked");

    check(read("").stock() && read("rubbish").stock() && read(",,,").stock(), "a broken line is stock");
    check(read("99999,-5").v[Weight] == 300 && read("99999,-5").v[Grip] == 30, "out of range goes to the end");
    check(read("200").v[Weight] == 200 && read("200").v[Gears] == 100, "a short line keeps the rest stock");
    check(read("100,100,100,100,100,120,7,8").v[Gears] == 120, "a longer line from a later version is fine");

    check(value(1565.f, 200, 10.f, 500000.f) == 3130.f, "percent of the car's own");
    check(value(1.2f, 150, 0.01f, 1.5f) == 1.5f && value(0.f, 100, 0.01f, 9.f) == 0.01f, "kept to what ViceHook takes");

    std::string s = "OLD";
    check(plate("abc  123", &s) && s == "ABC  123", "lower case, and the two spaces in the middle stay");
    check(plate("  kero ", &s) && s == "KERO", "spaces around it go");
    check(!plate("123456789", &s) && !plate("AB-1", &s) && !plate("\xC3\x84" "B", &s) && s == "KERO", "refused, and the old one stays");
    check(plate("   ", &s) && s.empty(), "nothing is no plate");
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
