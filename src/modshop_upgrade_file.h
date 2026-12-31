// Kerosene - the full upgrades bought in Mod Shop Anywhere, in Kerosene\vehicle_upgrades.txt: what a car had before is only known until the
// game ends. One line for each, the newest first: "model|goal|before|parts|parts|parts", one list of parts ("slot:item,...", hex) for each of
// the three goals. A part list says which item goes in which slot, 0: none.
// Plain C++ without the game (tests/modshop_upgrade_test.cpp).
#pragma once
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <string>
#include <vector>

namespace upgradeFile {
using Parts = std::map<uint32_t, uint32_t>;  // item by slot
struct Car {
    uint64_t model = 0;
    int goal = 0;  // 1 to 3
    Parts before, plans[3];
};
constexpr size_t kKept = 200;

inline std::string listText(const Parts& parts) {
    std::string t;
    char one[24];
    for (const auto& [slot, item] : parts) {
        std::snprintf(one, sizeof one, "%s%08X:%08X", t.empty() ? "" : ",", unsigned(slot), unsigned(item));
        t += one;
    }
    return t;
}
inline std::vector<std::string> cut(const std::string& text, char at) {
    std::vector<std::string> out(1);
    for (const char c : text) {
        if (c == at) out.emplace_back();
        else out.back() += c;
    }
    return out;
}
inline Parts listFrom(const std::string& text) {
    Parts out;
    for (const std::string& one : cut(text, ',')) {
        char* end = nullptr;
        const unsigned long long slot = std::strtoull(one.c_str(), &end, 16);
        if (!slot || slot > 0xFFFFFFFFull || *end != ':' || !std::isxdigit(static_cast<unsigned char>(end[1]))) continue;
        const char* from = end + 1;
        const unsigned long long item = std::strtoull(from, &end, 16);
        if (*end == 0 && item <= 0xFFFFFFFFull) out[uint32_t(slot)] = uint32_t(item);  // 0: the slot is empty
    }
    return out;
}
inline std::string lineOf(const Car& c) {
    char head[40];
    std::snprintf(head, sizeof head, "%016llX|%d|", static_cast<unsigned long long>(c.model), c.goal);
    return head + listText(c.before) + "|" + listText(c.plans[0]) + "|" + listText(c.plans[1]) + "|" + listText(c.plans[2]);
}
inline bool carFrom(const std::string& line, Car* c) {
    const std::vector<std::string> f = cut(line, '|');
    if (f.size() != 6) return false;
    *c = {std::strtoull(f[0].c_str(), nullptr, 16), std::atoi(f[1].c_str()), listFrom(f[2]), {listFrom(f[3]), listFrom(f[4]), listFrom(f[5])}};
    return c->model && c->goal >= 1 && c->goal <= 3 && !c->plans[c->goal - 1].empty();
}
// The file with this car on top: the same line once, and no more than kKept.
inline std::string withCar(const Car& c, const std::vector<std::string>& lines) {
    const std::string line = lineOf(c);
    std::string text = line + "\n";
    size_t n = 1;
    for (const std::string& old : lines)
        if (!old.empty() && old != line && n++ < kKept) text += old + "\n";
    return text;
}
}  // namespace upgradeFile
