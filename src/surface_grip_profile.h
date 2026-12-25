#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>

// The tyre lookup returns a pointer into the game's live profile array.
// Read only, no cached game addresses and no fixed material or profile index.
namespace surfaceGrip {
// List order is persisted by Remember Options. Original leaves every contact alone.
struct Profile { const char* label; uint32_t hash; uint8_t road, offroad; };
inline constexpr Profile profiles[] = {
    {"Original",   0,           0, 0},
    {"Asphalt",    0x33cc3801u, 1, 0}, // ROAD_TARMAC -> OnRoadHighGrip
    {"Dirt Track", 0x64662362u, 0, 1}, // ROAD_DIRT_TRACK -> OffroadHighGrip
    {"Grass",      0xc6843454u, 0, 1}, // TERRAIN_GRASS_SHORT -> OffroadMediumGrip
};
constexpr int profileCount = int(sizeof(profiles)/sizeof(profiles[0]));
constexpr uintptr_t stride = 0x5c;
constexpr uint32_t maxAge = 180, timeMask = 0x0fffffffu;
static_assert(profileCount<=16);
inline bool active(int mode) { return mode > 0 && mode < profileCount; }
// Send owner, profile and timestamp together. No menu state is read from
// physics threads. Unsigned subtraction tolerates rollover of the clock.
inline uint64_t stamp(uint32_t driverCar, uint32_t now, int mode) {
    return driverCar && driverCar!=UINT32_MAX && active(mode)
        ? (uint64_t(mode)<<60) | (uint64_t(now & timeMask)<<32) | driverCar : 0;
}
inline int modeOf(uint64_t request) { return int(request >> 60); }
inline uint32_t ownerOf(uint64_t request, uint32_t now) {
    return active(modeOf(request)) && ((now - uint32_t(request >> 32)) & timeMask) <= maxAge ?
        uint32_t(request) : 0;
}
inline bool sameTarget(uint64_t left, uint64_t right) {
    return uint32_t(left)==uint32_t(right) && modeOf(left)==modeOf(right);
}
template<class T> inline T readAt(uintptr_t address) {
    T value;
    std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof value);
    return value;
}
inline bool valid(uintptr_t p, uintptr_t mask = 7) {
    return p >= 0x10000 && p < 0x00007fffffff0000ULL && !(p & mask);
}
struct Choice {
    uintptr_t profile = 0;
    uint32_t source = 0;
    bool matched = false;
};
inline Choice select(uint32_t driverCar, uintptr_t wheel, uintptr_t manager, uintptr_t original, int mode) {
    if (!active(mode)) return {};
    const auto& target=profiles[mode];
    if (!driverCar || driverCar == UINT32_MAX || !valid(wheel)) return {};
    const auto car = readAt<uintptr_t>(wheel + 0x1160);
    if (!valid(car) || readAt<uint32_t>(car+0x9c) != driverCar) return {};
    Choice out{0,0,true};
    if (!valid(manager) || !valid(original,3)) return out;
    const auto count = readAt<uint32_t>(manager + 0x3bc);
    const auto table = readAt<uintptr_t>(manager + 0x3c0);
    if (!count || count > 256 || !valid(table,3) || original < table ||
        original - table >= count*stride || (original - table) % stride) return out;
    out.source = readAt<uint32_t>(original);
    if (out.source == target.hash) { out.profile = original; return out; }
    for (uint32_t i=0; i<count; ++i) {
        const auto candidate = table + stride*i;
        if (readAt<uint32_t>(candidate) != target.hash) continue;
        // Only use a profile with the expected road/off-road eligibility.
        if (readAt<uint8_t>(candidate+0x58) == target.road && readAt<uint8_t>(candidate+0x59) == target.offroad)
            out.profile = candidate;
        break;
    }
    return out;
}
} // namespace surfaceGrip
