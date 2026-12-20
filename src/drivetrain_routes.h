#pragma once
#include <cstdint>

namespace drive::exhaust {
// Build 1.0.2.1. From each vehicle engine's BACKFIRE branch, follow the
// exhaust-only mixer to its two native layers. An engine family can be
// shared by multiple cars. Never infer it from the car model or last ride.
struct Route {
    uint32_t source, sourceHash, pair, pairHash, sharpHash, bassHash;
};
inline constexpr Route routes[] = {
    {0x121919u, 0xfe5582d6u, 0x121a8cu, 0x7d5b44e2u, 0xabbf33f7u, 0x057934bau},
    {0x121ad4u, 0xbbe37ee2u, 0x121b36u, 0xf7d2afd7u, 0x4920becdu, 0xa936b5a9u},
    {0x121c8au, 0xa32e9b86u, 0x121de8u, 0x35ab3fdbu, 0x7fb4649fu, 0xcc9a96f9u},
    {0x121e3du, 0xf6fa67e2u, 0x121ed2u, 0xf3d91fe3u, 0x82f04ae8u, 0x633cf1e6u},
    {0x121ff6u, 0xc2c1405bu, 0x12204au, 0x2976d871u, 0x68d0c161u, 0x7bcc4822u},
    {0x1221a9u, 0x2ca716dbu, 0x122305u, 0x8ed68f1bu, 0x9183e604u, 0x7dcba5e4u},
    {0x12235fu, 0x848f594eu, 0x1223aeu, 0x3c937914u, 0x264a9120u, 0x75219c4eu},
    {0x122511u, 0x23c22d70u, 0x122669u, 0xc78f64c8u, 0x1853f19eu, 0x2dbe88b0u},
    {0x1226c2u, 0xb29738b0u, 0x12281cu, 0x96e3486au, 0x36820de8u, 0x1bcbbbd5u},
    {0x122875u, 0x578f90b1u, 0x1229cdu, 0xe6e15b34u, 0xcd910814u, 0xf1cafab9u},
    {0x122a26u, 0x62a6c64au, 0x122b92u, 0xea6f5fe5u, 0x31c038c6u, 0xb29079e8u},
    {0x122bd9u, 0x45b8319du, 0x122d86u, 0x7cf59229u, 0x58cbbfe7u, 0xfe15a7cfu},
    {0x122d8au, 0x60c90709u, 0x122ef8u, 0x33830deeu, 0x0aa178ddu, 0x77cda144u},
    {0x122f40u, 0xf4847444u, 0x1230f5u, 0xc617a657u, 0x557b0dd8u, 0x4800e7afu},
    {0x1230f9u, 0x696d470eu, 0x12326au, 0x14a96f2bu, 0x0af17aa3u, 0x973e62d3u},
    {0x1232b2u, 0xe66a44b1u, 0x12340du, 0xa022719du, 0x68239bdcu, 0x722ab85fu},
    {0x123468u, 0xdd67e732u, 0x12350eu, 0x445300b9u, 0x6e094af4u, 0x16a91360u},
    {0x123622u, 0xda90d241u, 0x12376fu, 0xdacc13e5u, 0xe85e7275u, 0x8c0f47e5u},
    {0x1237d7u, 0x925d3f17u, 0x123943u, 0x5e17bd87u, 0x120153adu, 0x0097842eu},
};
inline constexpr unsigned count = sizeof(routes) / sizeof(routes[0]);
static_assert(count <= 32);
constexpr uint64_t voiceId(uint32_t id) { return 0x001fffff00000000ull | id; }

// Resolve on the requesting thread before entering the mixer. A changed
// or missing layer invalidates only its own family.
template <typename Resolve>
uint32_t verified(Resolve hash) {
    uint32_t mask = 0;
    for (unsigned i = 0; i < count; ++i) {
        const auto& r = routes[i];
        if (hash(r.source) == r.sourceHash && hash(r.pair) == r.pairHash &&
            hash(r.pair + 1) == r.sharpHash && hash(r.pair + 2) == r.bassHash)
            mask |= 1u << i;
    }
    return mask;
}
constexpr const Route* match(uint64_t voice, uint32_t mask) {
    for (unsigned i = 0; i < count; ++i)
        if (voice == voiceId(routes[i].source) && (mask & (1u << i))) return &routes[i];
    return nullptr;
}
} // namespace drive::exhaust
