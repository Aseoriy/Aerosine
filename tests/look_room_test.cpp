// Room on a ped for a whole look (src/look_room.h, #551): the game's build never gets more than 64 pieces, and nothing is dropped unsaid.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\look_room_test.cpp /Fe:build\look_room_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/look_room_test.cpp -o build/look_room_test
#include "../src/look_room.h"
#include <cstdio>

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) {
    ok ? ++g_pass : ++g_fail;
    if (!ok) std::printf("FAILED: %s\n", what);
}
static std::vector<uint32_t> items(uint32_t from, size_t n) {
    std::vector<uint32_t> v;
    for (uint32_t i = 0; i < n; ++i) v.push_back(from + i);
    return v;
}

int main() {
    using lookroom::fit;
    using lookroom::kOpen;
    const size_t most = 64;
    {
        const auto l = items(1, 20);
        const auto f = fit(l, l, 20, most);
        check(f.build == l && f.left.empty(), "a normal outfit is built whole");
    }
    {
        const auto l = items(1, 30);
        const auto f = fit(l, l, 30, most);
        check(30 + 30 + kOpen == most && f.build == l && f.left.empty(), "one that just fits too");
    }
    for (size_t own = 0; own <= 70; ++own)
        for (size_t n = 0; n <= 80; ++n) {
            const auto l = items(1, n);
            const auto f = fit(l, l, own, most);
            const bool fits = f.build.size() + own + kOpen <= most;
            std::vector<uint32_t> all = f.build;
            all.insert(all.end(), f.left.begin(), f.left.end());
            if (!(all == l) || !(fits || f.build.size() <= 1) || (n && f.build.empty()) || (n + own + kOpen <= most && !f.left.empty())) {
                check(false, "any list: it fits with the ped's own, the last pieces are left out in their order, nothing is lost");
                std::printf("  own %zu, %zu pieces: %zu built, %zu left\n", own, n, f.build.size(), f.left.size());
            }
        }
    check(true, "any list");
    {   // the game keeps a dress and drops the shirt and the pants from the list by itself: only what it kept counts
        const auto l = items(1, 40);
        std::vector<uint32_t> held = items(1, 38);
        const auto f = fit(l, held, 23, most);
        check(f.left == std::vector<uint32_t>({38u}) && f.build.size() == 39, "what the game took out by itself isn't counted, and isn't left out in its place");
        check(fit(l, held, 22, most).left.empty(), "and nothing is left out for it");
    }
    {   // the caller says what can go on by hand as well: that, in its order, and nothing else
        const auto l = items(1, 30);
        check(fit(l, l, 33, most, {5, 9, 2}).left == std::vector<uint32_t>({2u, 5u, 9u}), "the ones that may be left out");
        check(fit(l, l, 32, most, {5, 9, 2}).left == std::vector<uint32_t>({5u, 9u}), "the first of them first");
        const auto f = fit(l, l, 60, most, {5, 9, 2, 777});
        check(f.left.size() == 3 && f.build.size() == 27, "and no others, however long the list is");
        check(fit(l, items(2, 29), 34, most, {1, 30}).left == std::vector<uint32_t>({30u}), "not one that's out of it already");
        check(fit({1u, 2u}, {1u, 2u}, 64, most, {1, 2}).build.size() == 1, "never an empty list");
    }
    {   // an outfit of the game's is one item that brings many
        const auto f = fit({7u}, items(100, 60), 20, most);
        check(f.build == std::vector<uint32_t>({7u}) && f.left.empty(), "an outfit of the game's own is never left out");
    }
    std::printf("look room: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
