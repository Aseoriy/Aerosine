// Body Armor's parts of the body (src/wear_parts.h, 0.14.5): a torso, arm and leg piece are worn together, and one
// piece replaces another only on the same part. And facial hair as a set of pieces.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\wear_parts_test.cpp /Fe:build\wear_parts_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/wear_parts_test.cpp -o build/wear_parts_test
#include "../src/wear_parts.h"

#include <cstdio>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

int main() {
    using wearparts::base;
    using wearparts::byPart;
    using wearparts::samePart;
    CHECK(base("armorleg") == "armorleg" && base("altarmorleg") == "armorleg" && base("proxyarmorleg") == "armorleg",
          "a slot's alt and proxy versions are the same part");
    CHECK(byPart("Body Armor"), "Body Armor goes by part of the body");
    CHECK(!byPart("Bikini Bottoms & Leggings") && !byPart("Shorts") && !byPart("Shoes") && !byPart("Gloves"),
          "other categories don't: one piece at a time, as in 0.14.1 (Boxers Underwear 3 in shorts and undies)");
    // The Discord report (0.14.2 log): SWAT Leg Armor went into [armorleg] with Motocross Arm Armor on in armorarm.
    CHECK(!samePart("armorarm", {"armorleg"}), "leg armour leaves the arm armour on");
    CHECK(!samePart("armorleg", {"armorarm"}), "arm armour leaves the leg armour on");
    CHECK(!samePart("armortorso", {"armorleg"}) && !samePart("armorarm", {"armortorso"}), "the torso is a part of its own");
    CHECK(samePart("armorleg", {"armorleg"}), "leg armour replaces leg armour");
    CHECK(samePart("altarmortorso", {"armortorso"}) && samePart("armortorso", {"proxyarmortorso"}),
          "a torso piece replaces one in the torso's alt or proxy slot");
    CHECK(samePart("armorarm", {"armortorso", "armorarm"}), "a piece that covers the torso and arms replaces arm armour");
    CHECK(!samePart("armorleg", {}), "a piece that went into no slot replaces nothing by part");
    // Facial hair, with the pieces read in game (lab beards, 2026-12-21).
    using wearparts::sameItems;
    const std::vector<uint32_t> goatee{0x77C1F232u, 0xB7B070C5u, 0x5BB615ACu}, boxed{0x5BB615ACu, 0x6F454FAFu, 0x77C1F232u};
    const std::vector<uint32_t> chevron{0xCA49803Au}, own{0x8580B9D6u};
    CHECK(sameItems(goatee, {0x5BB615ACu, 0x77C1F232u, 0xB7B070C5u}), "a style is the same in any order");
    CHECK(!sameItems(goatee, boxed), "the same beard with another mustache is another style");
    CHECK(!sameItems(goatee, {0x77C1F232u}) && !sameItems(own, {}), "a part missing isn't the style");
    wearparts::Swap s = wearparts::swap(goatee, chevron);
    CHECK(s.on == chevron && s.off == goatee, "Chevron Mustache takes all three of the goatee's pieces off");
    s = wearparts::swap(goatee, boxed);
    CHECK(s.on == std::vector<uint32_t>{0x6F454FAFu} && s.off == std::vector<uint32_t>{0xB7B070C5u}, "shared pieces stay on");
    s = wearparts::swap(own, own);
    CHECK(s.on.empty() && s.off.empty(), "the beard they already have: nothing comes off");
    std::printf("wear_parts_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
