// Wardrobe > Anywhere Options (src/clothing_options.h, 0.15.5, #446): both off unless the file says otherwise, and no piece past the room.
// MSVC: cl /nologo /std:c++17 /O2 /EHsc /W4 /WX /D_CRT_SECURE_NO_WARNINGS tests\clothing_options_test.cpp /Fe:build\clothing_options_test.exe
#include "../src/clothing_options.h"

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

static std::vector<std::string> lines(const std::string& t) {
    std::vector<std::string> out(1);
    for (const char c : t) if (c == '\n') out.emplace_back(); else out.back() += c;
    return out;
}

int main() {
    using namespace clothingOptions;
    CHECK(!parse({}).moreRoom && !parse({}).passersBy, "no file: both off");
    CHECK(!parse({"more_room=", "passers_by=yes", "=1", "", "more_room"}).moreRoom, "a damaged file: off");
    CHECK(!parse({"passers_by=yes"}).passersBy && !parse({"more_room=2"}).moreRoom, "only 1 is on");
    CHECK(!parse({"#more_room=1"}).moreRoom, "a remark isn't a setting");
    Options o;
    o.moreRoom = true;
    o.ownedMost = 6100;
    const Options back = parse(lines(format(o)));
    CHECK(back.moreRoom && !back.passersBy && back.ownedMost == 6100, "what is written is read back");
    CHECK(parse({"owned_most=-5"}).ownedMost == 0 && parse({"owned_most=99999999"}).ownedMost == 0, "a number that can't be isn't believed");
    CHECK(left(5700, 5000) == 600, "the game's room, with some kept free");
    CHECK(left(0, 5000) == 600, "room that can't be read counts as the game's own");
    CHECK(left(5700, 5600) == 0 && left(5700, 7000) == 0, "full: nothing more");
    CHECK(left(5700, -1) == 0, "not known how many are owned: nothing");
    CHECK(left(30000, 6000) == 23900, "with more room");
    CHECK(mayHaveLost(5700, 6100) && !mayHaveLost(30000, 6100) && !mayHaveLost(5700, 5700), "less room than was owned before");
    {  // turned off in the game with more owned than it has room for: the count is asked about again all the time, the warning was settled
        Options off;
        off.ownedMost = 0;
        CHECK(!noted(off, 6100) && noted(off, 5700) && noted(off, 100), "off: only what the game itself has room for is kept");
        off.moreRoom = true;
        CHECK(noted(off, 6100), "on (again): every piece counts, should the room be missing one day");
        off.ownedMost = 6100;
        CHECK(!noted(off, 6100) && !noted(off, 6000) && noted(off, 6101), "only more than before");
    }
    CHECK(!mayHaveLost(0, 6100), "nothing is said while the room can't be read");
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
