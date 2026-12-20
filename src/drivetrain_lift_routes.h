#pragma once
#include "drivetrain_routes.h"
namespace drive::exhaust {
// Build 1.0.2.1, original throttle-release rumble, never the shift-pop pair.
// Use only terminal type-12 clips with no children and no loop markers.
// Durations are the individual 48 kHz frame counts rounded up to ms.
struct Clip { uint32_t id, hash, ms; };
struct LiftRoute { uint32_t source, sourceHash, first, count; };
inline constexpr Clip clips[] = {
    {0x00121884u, 0xc77322fcu, 751u},
    {0x00121885u, 0xfdad8f70u, 559u},
    {0x00121886u, 0x2bf16bf7u, 470u},
    {0x00121887u, 0x9384bb24u, 324u},
    {0x00121888u, 0x806d94f6u, 804u},
    {0x00121889u, 0xb63b808du, 351u},
    {0x0012188au, 0xe4f3ddfdu, 572u},
    {0x0012187fu, 0x2068e7cfu, 1044u},
    {0x00121880u, 0x0e344362u, 1072u},
    {0x00121881u, 0x2051e79du, 1152u},
    {0x00121882u, 0xf8c0987bu, 1095u},
    {0x00121883u, 0x0b1f3d38u, 1166u},
    {0x00121866u, 0xcdf5662bu, 1075u},
    {0x00121867u, 0x60c38bc9u, 1031u},
    {0x00121868u, 0x72812f44u, 1147u},
    {0x00121869u, 0x8a87df51u, 1145u},
    {0x001218f6u, 0x4e62ae1au, 3273u},
    {0x001218f7u, 0x2523db9du, 3490u},
    {0x001218a8u, 0x07b1074cu, 236u},
    {0x001218a9u, 0x1c11b011u, 204u},
    {0x001218aau, 0x0a588c9fu, 268u},
    {0x001218abu, 0x166ba4c1u, 203u},
    {0x001218acu, 0x75976317u, 194u},
    {0x0012190eu, 0xb7456798u, 1819u},
    {0x0012190fu, 0x7d827413u, 1722u},
    {0x00121878u, 0x25a732efu, 176u},
    {0x00121879u, 0x72c0cd29u, 177u},
    {0x0012187au, 0x80ff69a6u, 193u},
    {0x0012187bu, 0x72ebcd7bu, 209u},
    {0x0012187cu, 0x810269a8u, 140u},
    {0x0012187du, 0x4e54044cu, 165u},
    {0x0012187eu, 0x5c87a0b3u, 197u},
};
inline constexpr LiftRoute liftRoutes[] = {
    {0x00121919u, 0xfe5582d6u, 0u, 7u},
    {0x00121ad4u, 0xbbe37ee2u, 0u, 7u},
    {0x00121c8au, 0xa32e9b86u, 7u, 5u},
    {0x00121e3du, 0xf6fa67e2u, 0u, 7u},
    {0x00121ff6u, 0xc2c1405bu, 12u, 4u},
    {0x001221a9u, 0x2ca716dbu, 0u, 7u},
    {0x0012235fu, 0x848f594eu, 7u, 5u},
    {0x00122511u, 0x23c22d70u, 0u, 7u},
    {0x001226c2u, 0xb29738b0u, 16u, 2u},
    {0x00122875u, 0x578f90b1u, 7u, 5u},
    {0x00122a26u, 0x62a6c64au, 0u, 7u},
    {0x00122bd9u, 0x45b8319du, 7u, 5u},
    {0x00122d8au, 0x60c90709u, 18u, 5u},
    {0x00122f40u, 0xf4847444u, 18u, 5u},
    {0x001230f9u, 0x696d470eu, 7u, 5u},
    {0x001232b2u, 0xe66a44b1u, 23u, 2u},
    {0x00123468u, 0xdd67e732u, 25u, 7u},
    {0x00123622u, 0xda90d241u, 18u, 5u},
    {0x001237d7u, 0x925d3f17u, 7u, 5u},
};
static_assert(sizeof(liftRoutes)/sizeof(liftRoutes[0]) == count);
constexpr bool paired() {
    for (unsigned i = 0; i < count; ++i) {
        const auto& a = routes[i]; const auto& b = liftRoutes[i];
        if (b.source != a.source || b.sourceHash != a.sourceHash || !b.count ||
            b.first + b.count > sizeof(clips)/sizeof(clips[0])) return false;
        for (unsigned j=0; j<b.count; ++j) {
            const auto& c=clips[b.first+j];
            if (!c.ms || c.ms>3500 || c.id==a.source || c.id==a.pair) return false;
        }
    }
    return true;
}
static_assert(paired());
template <typename Resolve>
uint32_t verifiedLift(Resolve hash) {
    uint32_t mask = 0;
    for (unsigned i=0; i<count; ++i) {
        const auto& r = liftRoutes[i];
        bool ok = hash(r.source)==r.sourceHash;
        for (unsigned j=0; ok && j<r.count; ++j) {
            const auto& clip = clips[r.first+j];
            ok = hash(clip.id)==clip.hash;
        }
        if (ok) mask |= 1u << i;
    }
    return mask;
}

// Only the game thread owns this token. The audio mixer does not retain
// pointers into an engine's resizable list. No game calls on process detach.
struct PlayingLift {
    uint64_t token=0, deadline=0;
    uintptr_t engine=0;
    uint32_t vehicle=0;
    bool ended(uint32_t owner, uint64_t now, bool keep) const {
        return token && (!keep || owner!=vehicle || now>=deadline);
    }
    template<typename End>
    void finish(End stop) {
        if (!token) return;
        auto previous = *this;
        *this = {};
        stop(previous);
    }
};
} // namespace drive::exhaust
