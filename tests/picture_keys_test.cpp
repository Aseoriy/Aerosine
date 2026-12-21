// Picture cards for animals, weapons, items and props (src/picture_keys.h, 0.14.2: afkarxyz's #151; their test, without
// the store-order part: #371's vpreview_store.h finds the store now, tests/vpreview_store_test.cpp).
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\picture_keys_test.cpp src\ttpf.cpp /Fe:build\picture_keys_test.exe
// Run with the game's data\ttdb\ui\ttdb_ui.ttpf as the argument (or KEROSENE_SIM_TTPF set) to decode every picture too.
#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS  // getenv, for KEROSENE_SIM_TTPF
#endif
#include "../src/picture_keys.h"
#include "../src/ttpf.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace catalog {
#include "../src/weapons_catalog.inc"
}

using namespace picture_keys;
static int g_fail = 0, g_pass = 0;
#define CHECK(c, ...) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

// Sorted, unique, every row found by lookup; with the store open, every picture decodes: a photo (2:1, animals) or
// inventory art (transparent somewhere).
template <size_t N>
void check(const char* what, const Binding (&table)[N], bool icons) {
    uint64_t last = 0;
    int decoded = 0;
    for (const Binding& b : table) {
        CHECK(b.row > last && b.texture, "%s: %016llX sorted and with a picture", what, (unsigned long long)b.row);
        CHECK(lookup(table, b.row) == b.texture, "%s: %016llX found", what, (unsigned long long)b.row);
        last = b.row;
        if (!ttpf::isOpen()) continue;
        std::string why;
        ttpf::Picture pic;
        const bool ok = ttpf::decode(b.texture, &pic, 1, &why) && pic.width > 0 && pic.height > 0 &&
                        pic.bgra.size() == size_t(pic.width) * size_t(pic.height);
        CHECK(ok, "%s: %016llX decodes (%s)", what, (unsigned long long)b.texture, why.c_str());
        if (!ok) continue;
        ++decoded;
        CHECK(std::any_of(pic.bgra.begin(), pic.bgra.end(), [](uint32_t p) { return (p >> 24) != 0; }), "%s: %016llX not empty", what,
              (unsigned long long)b.texture);
        if (icons)
            CHECK(std::any_of(pic.bgra.begin(), pic.bgra.end(), [](uint32_t p) { return (p >> 24) == 0; }), "%s: %016llX is transparent art",
                  what, (unsigned long long)b.texture);
        else
            CHECK(pic.width == 2 * pic.height, "%s: %016llX is a 2:1 photo (%dx%d)", what, (unsigned long long)b.texture, pic.width, pic.height);
    }
    CHECK(!lookup(table, 0) && !lookup(table, UINT64_MAX), "%s: 0 and all-ones find nothing", what);
    std::printf("%s: %zu rows%s\n", what, N, ttpf::isOpen() ? (", " + std::to_string(decoded) + " decoded").c_str() : "");
}

int main(int argc, char** argv) {
    const char* store = argc > 1 ? argv[1] : std::getenv("KEROSENE_SIM_TTPF");
    if (store && *store) {
        const std::string s = store;
        std::string why;
        if (!ttpf::open(std::wstring(s.begin(), s.end()), &why)) {
            std::printf("can't open %s: %s\n", store, why.c_str());
            return 1;
        }
    }
    check("animals", animals, false);
    check("weapons", weapons, true);
    check("items", items, true);
    check("props", props, true);
    // every unique variant's card shows its gun's icon (weapons::variantPictureBase): the gun must have one
    for (const auto& row : catalog::kVariants)
        CHECK(lookup(weapons, row.base) != 0, "variant %08X's gun %08X has a picture", row.mod, row.base);
    CHECK(lookup(animals, ttpf::name64("crb_peafowl_indian_m_00")) == 0xA5EDEC9EDF9324A3ull, "Indian Peafowl");
    const uint64_t gator = ttpf::name64("GRID_SML_L_ANML_ALLIGATOR_AMERICAN");
    CHECK(lookup(animals, ttpf::name64("crr_alligator_american_m_00")) == gator &&
          lookup(animals, ttpf::name64("crr_alligator_american_m_01")) == gator, "both alligators share the species' picture");
    CHECK(!lookup(animals, ttpf::name64("prop_am_basketball_01a")) && lookup(props, ttpf::name64("prop_am_basketball_01a")),
          "a prop is a prop, not an animal");
    CHECK(!lookup(props, ttpf::name64("prop_am_tennis_ball_01a")), "a prop with no picture finds none");
    if (ttpf::isOpen()) {
        ttpf::Picture pic;
        std::string why;
        CHECK(ttpf::decode(ttpf::name64("GRID_SML_L_VEH_FLAMINGO"), &pic, 1, &why) && pic.width == 512 && pic.height == 256,
              "the Inflatable Flamingo's picture (vpreview.cpp kNames)");
    }
    std::printf("picture_keys_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
