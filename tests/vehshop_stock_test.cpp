// Mod Shop Back to Stock plan and part-name cleanup (src/vehshop_stock.h, 0.14.2: #363, #146).
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\vehshop_stock_test.cpp /Fe:build\vehshop_stock_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/vehshop_stock_test.cpp -o build/vehshop_stock_test
#include "../src/vehshop_stock.h"

#include <cstdio>
#include <map>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

static bool has(const std::vector<uint32_t>& v, uint32_t x) {
    for (uint32_t y : v) if (y == x) return true;
    return false;
}

int main() {
    const uint32_t kRims = 0x5FBD8E4D, kTires = 0x90C4FF07, kSusp = 0xE6DE018F, kPaint = 0xFDB508CB;
    const uint32_t stockRim = 0x7AA9E314, newRim = 0x82DF4868, forcedTireF = 0x11110001, forcedTireR = 0x11110002,
                   lift = 0xB776E747, stockSusp = 0x22220001, paintOld = 0x33330001, paintNew = 0x33330002,
                   loose = 0x44440001;
    std::map<uint32_t, uint32_t> slots = {{stockRim, kRims}, {newRim, kRims}, {forcedTireF, kTires}, {forcedTireR, kTires},
                                          {lift, kSusp}, {stockSusp, kSusp}, {paintOld, kPaint}, {paintNew, kPaint}};
    auto slotOf = [&slots](uint32_t id) { const auto it = slots.find(id); return it == slots.end() ? 0u : it->second; };

    // #363: Random Look x6 piled two tire sets and a lift kit on, the rims changed; a paint changed on another page.
    const std::vector<uint32_t> saved = {stockRim, stockSusp, paintOld};
    const std::vector<uint32_t> now = {newRim, forcedTireF, forcedTireR, lift, lift, paintNew, loose};
    const std::set<uint32_t> touched = {kRims, kTires, kSusp};
    const vshop_stock::Plan p = vshop_stock::plan(now, saved, slotOf, touched);
    CHECK(has(p.off, newRim) && has(p.off, forcedTireF) && has(p.off, forcedTireR) && has(p.off, lift), "the added rim, both tire sets and the lift kit come off");
    CHECK(has(p.off, loose), "a part in no slot the game names comes off (only the game's add puts such a part on)");
    CHECK(!has(p.off, paintNew) && !has(p.on, paintOld), "a slot Kerosene never changed (the paint) stays as it is");
    CHECK(has(p.on, stockRim) && has(p.on, stockSusp), "the factory rim and suspension go back on");
    int lifts = 0;
    for (uint32_t id : p.off) lifts += id == lift ? 1 : 0;
    CHECK(lifts == 1, "a part listed twice is taken off once");
    CHECK(p.off.size() == 5 && p.on.size() == 2, "nothing else changes");

    const vshop_stock::Plan same = vshop_stock::plan(saved, saved, slotOf, touched);
    CHECK(same.off.empty() && same.on.empty(), "already stock: nothing to do");
    const vshop_stock::Plan none = vshop_stock::plan(now, saved, slotOf, std::set<uint32_t>{});
    CHECK(none.off.size() == 1 && none.off[0] == loose && none.on.empty(), "no slot touched: only the slotless part");
    const vshop_stock::Plan zero = vshop_stock::plan({0u, newRim}, {0u, stockRim}, slotOf, touched);
    CHECK(zero.off.size() == 1 && zero.on.size() == 1, "a 0 entry is never a part");
    auto selfSlot = [](uint32_t id) { return id; };  // the slot native gives the item back: not a part's slot
    CHECK(vshop_stock::plan({loose}, {}, selfSlot, {}).off.size() == 1, "a part the slot native gives back counts as slotless");

    // 0.15.0 (#363, #395): the rims changed, and the game took the tires (a slot Kerosene never changed) off with them.
    const vshop_stock::Plan lost = vshop_stock::plan({newRim, paintNew}, {stockRim, forcedTireF, paintOld}, slotOf, {kRims});
    CHECK(has(lost.on, forcedTireF) && has(lost.on, stockRim) && lost.on.size() == 2, "a part the game took off goes back on too");
    CHECK(lost.dropped.size() == 1 && lost.dropped[0] == forcedTireF, "and is said to be one the game took off");
    CHECK(!has(lost.on, paintOld) && !has(lost.off, paintNew), "a paint changed elsewhere still stays");
    CHECK(p.dropped.empty() && none.dropped.empty() && same.dropped.empty(), "nothing dropped: none said");

    using vshop_stock::plainName;
    CHECK(plainName("00~case_lower~s~case_end~ Classic Six Rims") == "00s Classic Six Rims", "00s Classic Six Rims");
    CHECK(plainName("Vapid 90~case_lower~S~case_end~ Sport Rims") == "Vapid 90s Sport Rims", "the text between in lower case");
    CHECK(plainName("Wheel 38") == "Wheel 38", "a plain name stays");
    CHECK(plainName("~b~Bold~s~ text") == "Bold text", "other tags go");
    CHECK(plainName("Price ~ 5 ~ off") == "Price ~ 5 ~ off", "a ~ that isn't a tag stays");
    CHECK(plainName("Trailing ~") == "Trailing ~", "a lone ~ at the end stays");
    CHECK(plainName("~case_lower~ABC") == "abc", "an unclosed case_lower runs to the end");
    CHECK(plainName("") == "", "empty");

    std::printf("vehshop_stock_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
