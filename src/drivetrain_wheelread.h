// Diagnostic data source, scoped to the current gearbox. The vehicle update
// has just accumulated the driven wheels. Do not retain game object pointers.
#pragma once
#include "drivetrain_wheeldata.h"
namespace drive::wheeldata {
template <class T> inline T get(uintptr_t base, unsigned offset) {
    return *reinterpret_cast<const T*>(base + offset);
}
inline bool ptr(uintptr_t p) { return p >= 0x10000 && p < 0x800000000000ull && !(p & 7); }
template <class Frame> bool collect(const Frame& v, Sample& result) {
    if (!ptr(v.rsi) || !ptr(v.r14) || !ptr(v.rdi) || !ptr(v.rbx)) return false;
    const auto fixed = get<uintptr_t>(v.rsi, 8);
    const auto body = get<uintptr_t>(v.rsi, 16);
    if (!ptr(fixed) || body != v.r14 || get<uintptr_t>(body, 0x2a8) != v.rdi ||
        get<uintptr_t>(body, 0x2a0) != v.rbx) return false;
    const int count = get<int>(fixed, 0x64), driven = int(v.rbp);
    if (count < 1 || count > maxWheels || driven < 1 || driven > count) return false;
    result.count = count;
    result.driven = driven;
    result.ratio = clean(v.xmm0.f32[0], 500.f);
    result.driveOmega = std::abs(result.ratio) > .001f ? clean(v.xmm12.f32[0] / result.ratio, 5000.f) : na;
    result.radius = clean(v.xmm14.f32[0] / driven, 4.f);
    float along = 0.f;
    for (unsigned j = 0; j < 3; ++j) along += get<float>(body, 0x230 + 4*j) * get<float>(body, 0x200 + 4*j);
    result.along = clean(along, 400.f);
    result.a = clean(v.xmm13.f32[0] / driven, 5000.f);
    result.b = clean(v.xmm11.f32[0], 5000.f);
    result.c = clean(v.xmm15.f32[0] / driven, 5000.f);
    for (int i = 0; i < count; ++i) {
        const auto info = get<uintptr_t>(fixed, 0x2e8 + 8*i);
        const auto wheel = get<uintptr_t>(body, 0x1270 + 8*i);
        const auto data = get<uintptr_t>(body, 0x1110 + 8*i);
        if (!ptr(info)) continue;
        auto& w = result.wheels[i];
        const auto cfg = get<uintptr_t>(info, 0x1188);
        w.used = (get<uint8_t>(info, 0x1198) & 0x10) && ptr(cfg) && get<float>(cfg, 8) > 0;
        w.radius = clean(get<float>(info, 0x1290), 4.f);
        if (ptr(wheel)) {
            w.omega = clean(get<float>(wheel, 0x14), 5000.f);
            w.weight = clean(get<float>(wheel, 8), 5000.f);
        }
        if (ptr(data)) w.aux = clean(get<float>(data, 0x84), 5000.f);
    }
    return true;
}
} // namespace drive::wheeldata
