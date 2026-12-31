// Kerosene - two switches of Clothes Anywhere that change what the game's clothing tables hold, both off unless the player turns them on
// (Wardrobe > Anywhere Options). They're read as the game starts, before a save loads, so they have a file of their own:
// Kerosene\clothing_options.ini. No game here: tests/clothing_options_test.cpp.
//
// Why off: the save then holds pieces a game without them drops without a word (past its own 5,700, or a passer-by's piece it can't own).
#pragma once
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace clothingOptions {
constexpr int kOwnRoom = 5700;   // the game's own room for owned clothing, both leads' together
constexpr int kSpare = 100;      // left free: what the game itself hands out must still fit
struct Options {
    bool moreRoom = false;   // room for 30,000 pieces instead of the game's own 5,700
    bool passersBy = false;  // the clothes only passers-by wear
    int ownedMost = 0;       // the most pieces both leads were seen to own; tells whether missing room can cost some
};
inline Options parse(const std::vector<std::string>& lines) {
    Options o;
    for (const std::string& l : lines) {
        const auto eq = l.find('=');
        if (eq == std::string::npos || l[0] == '#') continue;
        const std::string key = l.substr(0, eq);
        const int v = std::atoi(l.c_str() + eq + 1);
        if (key == "more_room") o.moreRoom = v == 1;
        if (key == "passers_by") o.passersBy = v == 1;
        if (key == "owned_most" && v > 0 && v < 100000) o.ownedMost = v;
    }
    return o;
}
inline std::string format(const Options& o) {
    char t[256];
    std::snprintf(t, sizeof t, "# Aerosine: Wardrobe > Anywhere Options. Read when the game starts.\nmore_room=%d\npassers_by=%d\nowned_most=%d\n", o.moreRoom ? 1 : 0, o.passersBy ? 1 : 0, o.ownedMost);
    return t;
}
// How many more pieces fit. room: the pool as the game made it (0: can't be read, then the game's own size). Below 0 pieces known: nothing
// is counted on.
inline int left(int room, int owned) {
    if (owned < 0) return 0;
    const int n = (room > 0 ? room : kOwnRoom) - kSpare - owned;
    return n > 0 ? n : 0;
}
// Worth keeping as the most pieces owned? With Room for More Clothes turned off, what is over the game's own room isn't: the player was told
// it goes, and noted again it would warn at every start from then on.
inline bool noted(const Options& o, int n) { return n > o.ownedMost && (o.moreRoom || n <= kOwnRoom); }
// The room is smaller than what was owned at some time: a save loaded now may have lost clothes, and saving would make that final.
inline bool mayHaveLost(int room, int ownedMost) { return room > 0 && ownedMost > room; }
}  // namespace clothingOptions
