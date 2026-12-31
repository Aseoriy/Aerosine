// A full upgrade's choice: the parts that rate best together on asphalt and off it, for vehperf.cpp and
// tests/allround_test.cpp. No game needed.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace allround {

using Effect = std::array<float, 8>;  // ln(ratio) of the four figures on asphalt, then off it, against the part in now
struct Option { uint32_t item = 0; Effect effect{}; };
struct Slot { uint32_t slot = 0; std::vector<Option> options; };  // the first option: what to start from, mostly as it is now

// Which option of each slot gives the highest SCORE(sum of the effects). Slot by slot until nothing gets better, and the
// two slots with the most options together (tire grip and handling: the best of one depends on the other). An option
// that is no better than the one there leaves that one in.
template <class Score>
std::vector<size_t> pick(const std::vector<Slot>& slots, Score score) {
    std::vector<size_t> at(slots.size(), 0);
    Effect sum{};
    auto swapped = [&](Effect e, size_t s, size_t to) {
        for (size_t i = 0; i < e.size(); ++i) e[i] += slots[s].options[to].effect[i] - slots[s].options[at[s]].effect[i];
        return e;
    };
    size_t a = 0, b = 0;  // the two with the most options
    for (size_t s = 1; s < slots.size(); ++s)
        if (slots[s].options.size() > slots[a].options.size()) a = s;
    b = a == 0 ? 1 : 0;
    for (size_t s = 0; s < slots.size(); ++s)
        if (s != a && slots[s].options.size() > slots[b].options.size()) b = s;
    for (Slot const& s : slots)
        if (s.options.empty()) return at;
    for (Slot const& s : slots)
        for (size_t i = 0; i < sum.size(); ++i) sum[i] += s.options[0].effect[i];
    double best = score(sum);
    constexpr double kBetter = 0.01;
    for (int round = 0; round < 6; ++round) {
        bool moved = false;
        for (size_t s = 0; s < slots.size(); ++s) {
            size_t to = at[s];
            for (size_t o = 0; o < slots[s].options.size(); ++o)
                if (const double x = score(swapped(sum, s, o)); x > best + kBetter) best = x, to = o;
            if (to != at[s]) sum = swapped(sum, s, to), at[s] = to, moved = true;
        }
        if (slots.size() > 1) {
            size_t toA = at[a], toB = at[b];
            for (size_t o = 0; o < slots[a].options.size(); ++o) {
                const Effect half = swapped(sum, a, o);
                for (size_t q = 0; q < slots[b].options.size(); ++q)
                    if (const double x = score(swapped(half, b, q)); x > best + kBetter) best = x, toA = o, toB = q;
            }
            if (toA != at[a] || toB != at[b]) {
                sum = swapped(sum, a, toA);
                at[a] = toA;
                sum = swapped(sum, b, toB);
                at[b] = toB;
                moved = true;
            }
        }
        if (!moved) break;
    }
    return at;
}

}  // namespace allround
