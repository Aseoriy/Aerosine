// Wardrobe rules (src/wardrobe_rules.h, 0.15.0: #406, #407).
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\wardrobe_rules_test.cpp /Fe:build\wardrobe_rules_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/wardrobe_rules_test.cpp -o build/wardrobe_rules_test
#include "../src/wardrobe_rules.h"

#include <cstdio>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

int main() {
    using wardroberules::dropped;
    using wardroberules::tryPurchase;
    CHECK(tryPurchase(2, true), "Andy's Biker Jacket (an award's, room for it) is bought");
    CHECK(!tryPurchase(2, false), "an award piece with no room isn't");
    CHECK(tryPurchase(0, true) && !tryPurchase(0, false), "a shop piece: only with room (Beachy Waves has none)");
    CHECK(tryPurchase(4, false) && tryPurchase(4, true), "a piece sold in no shop is always tried, as in 0.14.2");
    CHECK(tryPurchase(20, false), "sold in no shop and never unlocked: as in 0.14.2");
    CHECK(!tryPurchase(16, true), "a piece the game never unlocks isn't");

    CHECK(dropped({1, 2, 3}, {3, 2, 1}).empty(), "all still on");
    CHECK((dropped({1, 2, 3, 2}, {1, 3}) == std::vector<uint32_t>{2}), "a lost piece once");
    CHECK(dropped({0, 1}, {1}).empty(), "a piece with no item isn't one");
    CHECK(dropped({1}, {1, 9}).empty(), "one the build added isn't lost");

    using wardroberules::trustBuild;
    CHECK(trustBuild("Hoodies", "Jackets & Coats"), "a hoodie the build left out under the jacket picked stays off");
    CHECK(trustBuild("Jackets & Coats", "Hoodies"), "and a jacket under the hoodie picked");
    CHECK(!trustBuild("T-Shirts & Tops", "Jackets & Coats") && !trustBuild("Shirts", "Vests & Gilets"), "a T-shirt or shirt is tried by hand");
    CHECK(!trustBuild("Hoodies", "Pants") && !trustBuild("Shoes", "Jackets & Coats") && !trustBuild("Hoodies", ""), "nothing else is in its way");

    using wardroberules::colourCategory;
    CHECK(colourCategory("Hair Color") && colourCategory("Facial Hair & Brow Color"), "a hair or brow colour needs a whole build");
    CHECK(!colourCategory("Hairstyles") && !colourCategory("Hoodies") && !colourCategory(""), "nothing else counts as a colour");

    using wardroberules::lookOrder;
    CHECK((lookOrder({-1, -1}, {}, 2, 8) == std::vector<int>{0, 1}), "no look known: each of the model's looks, in order");
    CHECK((lookOrder({3, -1}, {5, 3}, 7, 4) == std::vector<int>{3, 5, 0, 1}), "the known look first, then the loaded ones, none twice, at most four");
    CHECK((lookOrder({9}, {-2, 1}, 2, 8) == std::vector<int>{1, 0}), "a look the model doesn't have is never tried");
    CHECK(lookOrder({0}, {0}, 0, 8).empty(), "a model with no looks: nothing to try");

    using wardroberules::Sort;
    using wardroberules::sortOf;
    CHECK(sortOf(true, true, true, false) == Sort::Clothing, "bike shorts filed under basebottoms are clothing");
    CHECK(sortOf(false, true, true, false) == Sort::Build, "the body's own layer and the head need a build");
    CHECK(sortOf(false, false, true, false) == Sort::Body, "eyes, nails and colouring go on by piece");
    CHECK(sortOf(true, false, false, true) == Sort::Clothing && sortOf(false, false, false, true) == Sort::Clothing, "ordinary clothing as before");
    CHECK(sortOf(true, false, false, false) == Sort::Other, "a category with no name is still left to the game");

    std::printf("wardrobe_rules_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
