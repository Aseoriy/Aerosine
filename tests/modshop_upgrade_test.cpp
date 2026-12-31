// The bought full upgrades' file (src/modshop_upgrade_file.h): what is written comes back, damaged lines are left out, the newest is on top.
// MSVC: cl /nologo /std:c++17 /O2 /EHsc /W4 /WX tests\modshop_upgrade_test.cpp /Fe:build\modshop_upgrade_test.exe
#include "../src/modshop_upgrade_file.h"

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

int main() {
    using namespace upgradeFile;
    const Car car{0x4A107770FE63D53Aull, 2, {{0x03BC4FB4u, 0u}, {0x40665BB5u, 0x5AA7D621u}},
                  {{{0x40665BB5u, 0x39F64F9Cu}}, {{0x40665BB5u, 0x7591A50Cu}, {0xFB1F80FFu, 0x988E30A9u}}, {}}};
    const std::string line = lineOf(car);
    CHECK(line == "4A107770FE63D53A|2|03BC4FB4:00000000,40665BB5:5AA7D621|40665BB5:39F64F9C|40665BB5:7591A50C,FB1F80FF:988E30A9|", "the line of a car");
    Car back;
    CHECK(carFrom(line, &back), "it is read");
    CHECK(back.model == car.model && back.goal == 2 && back.before == car.before, "model, goal and what was there before");
    CHECK(back.plans[0] == car.plans[0] && back.plans[1] == car.plans[1] && back.plans[2].empty(), "the parts of each goal");
    CHECK(back.before.at(0x03BC4FB4u) == 0, "an empty slot stays known as empty");
    for (const char* bad : {"", "4A107770FE63D53A", "4A107770FE63D53A|2|||", "4A107770FE63D53A|0||1:2|1:2|1:2", "4A107770FE63D53A|4||1:2|1:2|1:2",
                            "4A107770FE63D53A|2||1:2||1:2", "nothing|1||1:2|1:2|1:2", "4A107770FE63D53A|1||xyz|1:2|1:2"})
        CHECK(!carFrom(bad, &back), bad);
    CHECK((listFrom("1:2,,junk,3,40665BB5:0,FFFFFFFFFF:1") == Parts{{1u, 2u}, {0x40665BB5u, 0u}}), "only whole pairs count");
    CHECK((listFrom("40665BB5:100000000,40665BB6:5AA7D621x,40665BB7:,40665BB8:-1,40665BB9:FFFFFFFF") == Parts{{0x40665BB9u, 0xFFFFFFFFu}}), "a part that is no number of 32 bits is left out, not taken for an empty slot");
    CHECK(withCar(car, {}) == line + "\n", "the first car");
    CHECK(withCar(car, {"a", line, "", "b"}) == line + "\na\nb\n", "on top, once, without empty lines");
    const std::string full = withCar(car, std::vector<std::string>(500, "x"));
    CHECK(cut(full, '\n').size() == kKept + 1, "no more than kKept lines");
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
