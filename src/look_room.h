// Kerosene - room on a ped for a whole look (0.15.5, #551): what goes in the look the game builds, and what goes on by hand after it.
//
// The game holds 64 pieces on one ped and crashed on the 65th (found by Infiexe). A single piece is counted before it goes on
// (metaped::wearPiece). A whole look (metaped::dress) is a list the game builds in one go, and it brings more than the list: the head,
// the body and what's on it, and something of the ped's own in the places the list leaves open. So the list is counted with those,
// before it's built. Too long: some pieces are left out, and the caller puts them on by hand once the look is on, counted one by one,
// as far as there's room.
// No game calls in here, so tests/look_room_test.cpp runs it.
#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace lookroom {
constexpr size_t kOpen = 4;  // what the build may put in the places the list leaves open (underwear, hair)
struct Fit { std::vector<uint32_t> build, left; };
// list: the pieces asked for. held: what the game kept of them (a dress takes the shirt's place in the list too), which can be more than
// was asked for. own: the pieces that come with every build of this ped. spare: the ones that can go on by hand as well, the first to be
// left out first (none given: from the end of the list). What isn't in it stays in the build.
inline Fit fit(const std::vector<uint32_t>& list, const std::vector<uint32_t>& held, size_t own, size_t most, const std::vector<uint32_t>& spare = {}) {
    Fit f;
    f.build = list;
    const size_t all = held.size() + own + kOpen;
    if (all <= most || list.size() < 2) return f;
    const std::vector<uint32_t> fromEnd(list.rbegin(), list.rend() - 1);
    const auto in = [](const std::vector<uint32_t>& v, uint32_t x) { return std::find(v.begin(), v.end(), x) != v.end(); };
    size_t over = all - most;
    for (const uint32_t x : spare.empty() ? fromEnd : spare) {
        if (!over || f.build.size() < 2) break;  // never without a list: that's the ped's own old look
        if (!in(held, x) || !in(f.build, x)) continue;  // something else in the list took its place
        f.build.erase(std::find(f.build.begin(), f.build.end(), x));
        --over;
    }
    for (const uint32_t x : list)
        if (!in(f.build, x)) f.left.push_back(x);
    return f;
}
}  // namespace lookroom
