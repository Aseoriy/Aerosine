// A full upgrade's choice (src/allround.h) with the real part table, on cars from a slow truck to a fast one: never worse than
// the car as it is, and as good as trying every tire grip, handling and aero part together.
// MSVC: cl /nologo /std:c++17 /O2 /EHsc /W4 /WX tests\allround_test.cpp /Fe:build\allround_test.exe
#include "../src/allround.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

struct Part { uint32_t item, slot; float at13[8], perSecond[8], durability; };
static const Part kParts[] = {
#include "../src/perf_parts.inc"
};
// top speed, cornering, quarter mile, braking time on asphalt, then off it (m/s and seconds)
struct Car { const char* name; float now[8]; };
static const Car kCars[] = {{"Jugular", {72.022f, 51.267f, 9.893f, 1.608f, 29.274f, 20.049f, 16.726f, 1.791f}},
                            {"Cheetah (1995)", {61.9823f, 54.5405f, 13.802f, 1.624f, 23.2159f, 21.2027f, 20.6362f, 1.8703f}},
                            {"Futo (1985)", {46.7861f, 36.7505f, 15.8906f, 2.1186f, 19.9123f, 20.2586f, 23.1601f, 1.8699f}},
                            {"Buffalo (2019)", {54.5432f, 44.2216f, 13.1681f, 1.705f, 23.6653f, 21.2485f, 20.2921f, 1.8707f}},
                            {"Patriot (1992)", {33.4462f, 31.3237f, 21.6683f, 2.1809f, 31.0707f, 29.8188f, 21.4695f, 1.4815f}},
                            {"Infernus (1996)", {64.6312f, 56.2105f, 11.8602f, 1.5135f, 18.3871f, 17.9635f, 24.6322f, 2.0265f}},
                            {"Bison", {46.0855f, 38.7987f, 15.7528f, 1.6884f, 22.5235f, 23.4001f, 21.4356f, 1.6975f}}};  // measured in game

static double rating(const float* f, const float* ln, bool dirt) {
    const double top = f[0] * std::exp(ln[0]), corner = f[1] * std::exp(ln[1]), quarter = f[2] * std::exp(ln[2]), brake = f[3] * std::exp(ln[3]);
    const double speed = dirt ? 1285 / (std::pow(1.077, 43 - top) + 1) - 47 : 1280 / (std::pow(1.05, 56 - top) + 1) - 67;
    const double hand = dirt ? 1620 / (std::pow(1.069, 26 - corner) + 1) - 234 : 1600 / (std::pow(1.047, 57 - corner) + 1) - 100;
    const double acc = dirt ? 1350 / (std::pow(.82, 15 - quarter) + 1) : 1450 / (std::pow(.82, 12 - quarter) + 1);
    return .21 * std::max(10., speed) + .38 * std::max(10., hand) + .40 * std::max(10., acc) + .01 * (dirt ? 1185 : 1050) / brake;
}

int main() {
    const uint32_t kGrip = 0x40665BB5, kHandling = 0xFB1F80FF, kAero = 0xF6A0EA1C;
    for (const Car& car : kCars) {
        const float t = std::clamp(car.now[2], 9.f, 20.f) - 13.f;
        std::map<uint32_t, allround::Slot> by;
        for (const Part& p : kParts) {
            if (p.durability > 0.f || p.slot == 0x8CB81681) continue;
            allround::Slot& s = by[p.slot];
            s.slot = p.slot;
            if (s.options.empty()) s.options.push_back({});
            allround::Option o;
            o.item = p.item;
            for (size_t i = 0; i < 8; ++i) o.effect[i] = p.at13[i] + p.perSecond[i] * t;
            s.options.push_back(o);
        }
        std::vector<allround::Slot> slots;
        for (auto& [k, s] : by) slots.push_back(s);
        size_t calls = 0;
        auto score = [&](const allround::Effect& x) { ++calls; return rating(car.now, x.data(), false) + rating(car.now + 4, x.data() + 4, true); };
        const std::vector<size_t> at = allround::pick(slots, score);
        const size_t used = calls;
        allround::Effect sum{};
        for (size_t s = 0; s < slots.size(); ++s)
            for (size_t i = 0; i < 8; ++i) sum[i] += slots[s].options[at[s]].effect[i];
        const double was = score({}), got = score(sum);
        std::printf("%-14s asphalt %.0f to %.0f, off-road %.0f to %.0f, %zu tries:", car.name, rating(car.now, allround::Effect{}.data(), false), rating(car.now, sum.data(), false),
                    rating(car.now + 4, allround::Effect{}.data() + 4, true), rating(car.now + 4, sum.data() + 4, true), used);
        for (size_t s = 0; s < slots.size(); ++s)
            if (slots[s].slot == kGrip || slots[s].slot == kHandling || slots[s].slot == kAero) std::printf(" %08X", slots[s].options[at[s]].item);
        std::printf("\n");
        CHECK(got >= was, "never worse than the car as it is");
        // every grip x handling x aero with the other slots as chosen
        allround::Effect rest = sum;
        const allround::Slot *g = nullptr, *h = nullptr, *a = nullptr;
        for (size_t s = 0; s < slots.size(); ++s) {
            const bool ours = slots[s].slot == kGrip || slots[s].slot == kHandling || slots[s].slot == kAero;
            if (!ours) continue;
            (slots[s].slot == kGrip ? g : slots[s].slot == kHandling ? h : a) = &slots[s];
            for (size_t i = 0; i < 8; ++i) rest[i] -= slots[s].options[at[s]].effect[i];
        }
        double top = 0;
        for (const auto& x : g->options) for (const auto& y : h->options) for (const auto& z : a->options) {
            allround::Effect e = rest;
            for (size_t i = 0; i < 8; ++i) e[i] += x.effect[i] + y.effect[i] + z.effect[i];
            top = std::max(top, score(e));
        }
        CHECK(got >= top - 0.2, "as good as trying them all");
    }
    // nothing to choose from, and a slot with only the part that's there
    auto flat = [](const allround::Effect&) { return 1.0; };
    CHECK(allround::pick(std::vector<allround::Slot>{}, flat).empty(), "no slots");
    const std::vector<allround::Slot> one = {{1, {{7, {}}}}};
    CHECK(allround::pick(one, flat) == std::vector<size_t>{0}, "one slot, one part");
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
