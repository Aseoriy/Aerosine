// Kerosene - the part of the body a game clothing slot is on, for Wardrobe pieces that replace one another (0.14.5).
//
// 0.14.1 made one piece of a Wardrobe category take the place of another even in another slot of the game's (Boxers
// Underwear 3's style 4 goes into "shorts", its other styles into "undies": two pairs at once otherwise). Body Armor
// is filed under three slots that are three parts of the body, armortorso, armorarm and armorleg, worn together (a
// SWAT loadout is all three): there, a piece takes the place only of the one on the same part (Discord, 0.14.2:
// SWAT Leg Armor took Motocross Arm Armor off).
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace wearparts {

// "altarmorleg", "proxyarmorleg" -> "armorleg": the game's alt and proxy versions of a slot are the same part.
inline std::string base(const std::string& slot) {
    if (slot.rfind("proxy", 0) == 0) return slot.substr(5);
    if (slot.rfind("alt", 0) == 0) return slot.substr(3);
    return slot;
}

// A Wardrobe category whose game slots are separate parts of the body, worn together.
inline bool byPart(const std::string& category) { return category == "Body Armor"; }

// Is slot (where the other piece is) on a part of the body the new piece went into (into: its slots)?
inline bool samePart(const std::string& slot, const std::vector<std::string>& into) {
    for (const std::string& s : into)
        if (base(s) == base(slot)) return true;
    return false;
}

// ---- Facial hair (0.14.5): a style is a set of pieces (beard, mustache, chin, chops, stubble), told by all of them ------
template <class V> std::vector<uint32_t> items(const V& worn) {
    std::vector<uint32_t> out;
    for (const auto& x : worn) out.push_back(x.item);
    return out;
}
// The same pieces, in any order. Two styles can share a beard and differ in the rest (Boxed Beard, Circle Beard & Goatee).
inline bool sameItems(std::vector<uint32_t> a, std::vector<uint32_t> b) {
    std::sort(a.begin(), a.end());
    std::sort(b.begin(), b.end());
    return a == b;
}
// From the facial hair on now to a style: what's new (off again if the rest of it won't load), and what comes off.
struct Swap { std::vector<uint32_t> on, off; };
inline Swap swap(const std::vector<uint32_t>& now, const std::vector<uint32_t>& style) {
    auto has = [](const std::vector<uint32_t>& v, uint32_t x) { return std::find(v.begin(), v.end(), x) != v.end(); };
    Swap s;
    for (uint32_t x : style) if (!has(now, x)) s.on.push_back(x);
    for (uint32_t x : now) if (!has(style, x)) s.off.push_back(x);
    return s;
}

}  // namespace wearparts
