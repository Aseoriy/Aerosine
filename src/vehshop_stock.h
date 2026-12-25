// Mod Shop (0.14.2, #363 / #146): the parts of Back to Stock and of part names that need no game, for vehshop.cpp
// and tests/vehshop_stock_test.cpp.
#pragma once
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <set>
#include <string>
#include <vector>

namespace vshop_stock {

// What Back to Stock changes, from the car's whole part list now (NOW), the one it had before Kerosene's first change
// (SAVED), the slot each part goes in (SLOT_OF: 0 when the game names none) and the slots Kerosene changed (TOUCHED).
// Off: what's on now and wasn't before, in a slot Kerosene changed or in no slot the game names (a part added there by
// the game's add, which no slot read shows). On: what was on before and isn't now, in such a slot too. A slot Kerosene
// never changed (a paint from another page, a part the game put on itself) stays as it is. Each part once.
// 0.15.0 (#363, #395): but a part the car had before that's gone from such a slot, with nothing in its place, goes back
// on (dropped, in on too): the game can take one off by itself when another part changes, and nothing put it back or
// said so.
struct Plan { std::vector<uint32_t> off, on, dropped; };
template <class SlotOf>
Plan plan(const std::vector<uint32_t>& now, const std::vector<uint32_t>& saved, SlotOf slotOf, const std::set<uint32_t>& touched) {
    Plan p;
    const std::set<uint32_t> isNow(now.begin(), now.end()), wasOn(saved.begin(), saved.end());
    auto ours = [&](uint32_t id) {
        const uint32_t s = slotOf(id);
        return s == 0 || s == id || touched.count(s) > 0;
    };
    std::set<uint32_t> seen;
    for (uint32_t id : now)
        if (id && !wasOn.count(id) && ours(id) && seen.insert(id).second) p.off.push_back(id);
    seen.clear();
    std::set<uint32_t> filled;  // the slots with a part in them now
    for (uint32_t id : now)
        if (id) filled.insert(slotOf(id));
    for (uint32_t id : saved) {
        if (!id || isNow.count(id) || (!ours(id) && filled.count(slotOf(id))) || !seen.insert(id).second) continue;
        p.on.push_back(id);
        if (!ours(id)) p.dropped.push_back(id);
    }
    return p;
}

// A part name as the game shows it: its text markup gone ("10~case_lower~S~case_end~ Rims" -> "10s Rims", the text
// between the two in lower case; any other ~tag~ dropped).
inline std::string plainName(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    bool lower = false;
    for (size_t i = 0; i < in.size();) {
        if (in[i] == '~') {
            const size_t end = in.find('~', i + 1);
            if (end != std::string::npos && end > i + 1) {
                const std::string tag = in.substr(i + 1, end - i - 1);
                bool word = true;
                for (char c : tag) word = word && (std::isalnum(static_cast<unsigned char>(c)) || c == '_');
                if (word) {
                    if (tag == "case_lower") lower = true;
                    else if (tag == "case_end") lower = false;
                    i = end + 1;
                    continue;
                }
            }
        }
        out += lower ? char(std::tolower(static_cast<unsigned char>(in[i]))) : in[i];
        ++i;
    }
    return out;
}

}  // namespace vshop_stock
