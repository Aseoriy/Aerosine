// Kerosene - Wardrobe rules that need no game, for wardrobe.cpp and tests/wardrobe_rules_test.cpp.
//
// 0.15.0 (#406): a piece the game's give task refuses can still go into the wardrobe through the game's purchase (no
// price). 0.14.2 tried that only for pieces sold in no shop; Andy's Biker Jacket is an award's, so it never was.
#pragma once
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace wardroberules {

constexpr uint8_t kUnsold = 4, kNever = 16;  // the catalog's flags (wardrobe.cpp, kFlag...)

// Whether the purchase is worth trying after a refused give. room: the wardrobe has a place for the piece (the slot
// search: more than 0 fit). Without room the change is taken and shows nowhere (hairstyles, hair colours: #350).
inline bool tryPurchase(uint8_t flags, bool room) {
    if (flags & kUnsold) return true;  // as since 0.14.2
    return room && !(flags & kNever);
}

// 0.15.0 (#407): the pieces on before a whole build that aren't on after it.
inline std::vector<uint32_t> dropped(const std::vector<uint32_t>& before, const std::vector<uint32_t>& after) {
    std::vector<uint32_t> out;
    for (uint32_t id : before)
        if (id && std::find(after.begin(), after.end(), id) == after.end() && std::find(out.begin(), out.end(), id) == out.end())
            out.push_back(id);
    return out;
}

// 0.15.0 (#406, in game): Andy's Biker Jacket picked over the Baddie Cropped Hoodie. The game's build put the jacket on and
// left the hoodie out: it doesn't wear the two together. The hoodie was then put back by hand and took the jacket off.
// Whether the build's word is taken for LEFT, a piece it left out with PICKED on (Wardrobe categories): both of the kind
// worn one at a time over the chest. A T-shirt or shirt isn't: it's tried by hand, and comes off again if it takes the
// picked piece off.
inline bool thick(const std::string& c) {
    return c == "Hoodies" || c == "Sweatshirts" || c == "Jackets & Coats" || c == "Vests & Gilets";
}
inline bool trustBuild(const std::string& left, const std::string& picked) { return thick(left) && thick(picked); }

// 0.15.0 (#407): the Wardrobe categories whose pieces only show once the look is built again whole.
inline bool colourCategory(const std::string& c) { return c == "Hair Color" || c == "Facial Hair & Brow Color"; }

// 0.15.0 (#407, in game): the order a model's own looks are tried in to get its own pieces back (Sexyy Red's head and body,
// lost in a whole build: they have no key, so only a look of hers holds them). The ones known to be on it first, then the
// ones whose files are in (the look a ped wears is among them), then the rest; at most MOST, none twice.
inline std::vector<int> lookOrder(const std::vector<int>& known, const std::vector<int>& loaded, int count, size_t most) {
    std::vector<int> out;
    auto add = [&](int i) {
        if (i >= 0 && i < count && out.size() < most && std::find(out.begin(), out.end(), i) == out.end()) out.push_back(i);
    };
    for (int i : known) add(i);
    for (int i : loaded) add(i);
    for (int i = 0; i < count; ++i) add(i);
    return out;
}

// 0.15.0 (in game): what a piece on a lead is to the way back from a look. The game files some wardrobe clothing under the
// body's own categories (High Waist Bike Shorts under basebottoms, the Mesh Long Sleeve Top under basetops: #364). Taken
// for the body, the shorts were never put back, "the head or body differs" stayed true, and Lucia was dressed again six
// times and left without them.
enum class Sort { Clothing, Build, Body, Other };  // Build: only a whole build changes it
inline Sort sortOf(bool wardrobeClothing, bool buildPart, bool bodyPart, bool listable) {
    if (buildPart || bodyPart) return wardrobeClothing ? Sort::Clothing : buildPart ? Sort::Build : Sort::Body;
    return listable ? Sort::Clothing : Sort::Other;
}

}  // namespace wardroberules
