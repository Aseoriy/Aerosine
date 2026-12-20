// ESC can limit one wheel at a time.
// A short-lived request identifies the driver's current engine and gearbox.
// The physics thread never keeps a wheel pointer across updates.
#pragma once
#include "drivetrain_wheelread.h"
#include <atomic>
#include <cmath>

namespace drive::wheelbrake {
// Compare with actual vehicle speed once per step. Repeatedly scaling the
// last wheel reading would converge to zero even with a tiny slip setting.
constexpr float lowSpeed = 2.f;
inline float measuredSlip(float speed, float linearWheelSpeed) {
    return std::isfinite(speed) && speed >= lowSpeed && std::isfinite(linearWheelSpeed)
        ? 100.f*(1.f-std::abs(linearWheelSpeed)/speed) : wheeldata::na;
}
struct Request {
    uintptr_t box = 0, motor = 0;
    uint32_t entity = 0;
    unsigned bits = 0;
    uint64_t stamp = 0;
    int slip = 10;
    float speed = 0;
    bool valid(uint64_t now) const {
        return bits && bits < 16 && !(bits & (bits-1u)) && entity &&
               slip >= 1 && slip <= 35 && speed >= 6.f && speed < 150.f &&
               wheeldata::ptr(box) && wheeldata::ptr(motor) && stamp && now >= stamp && now-stamp <= 85;
    }
};
struct Mailbox {
    std::atomic_flag busy = ATOMIC_FLAG_INIT;
    std::atomic<bool> enabled{false};
    std::atomic<bool> failed{false};
    std::atomic<unsigned> seen{0}, clipped{0};
    std::atomic<uint64_t> last{0};
    Request pending{};
    void cancel() {
        enabled.store(false);
        seen.store(0);
        clipped.store(0);
        last.store(0);
    }
    void submit(Request r) {
        if (!r.valid(r.stamp) || failed.load()) return cancel();
        if (busy.test_and_set(std::memory_order_acquire)) return;
        if (pending.entity != r.entity || pending.box != r.box || pending.motor != r.motor ||
            pending.bits != r.bits) {
            seen.store(0);
            clipped.store(0);
            last.store(0);
        }
        pending = r;
        enabled.store(true);
        busy.clear(std::memory_order_release);
    }
    bool take(Request& r) {
        if (!enabled.load() || busy.test_and_set(std::memory_order_acquire)) return false;
        r = pending;
        busy.clear(std::memory_order_release);
        return enabled.load();
    }
    bool acknowledged(unsigned mask, uint64_t now) const {
        const auto t = last.load();
        return enabled.load() && mask && seen.load() == mask && t && now >= t && now-t <= 180;
    }
};
inline Mailbox channel;
// The game's vehicle pass adds two angular increments (drive and brake)
// independently per wheel, then clears both on the next step. Do not edit
// handling data, shared axle settings, pedal inputs, or the displayed sample.
struct Target {
    uintptr_t wheel = 0;
    float omega = 0, drive = 0, brake = 0, radius = 0;
};
inline bool plan(uintptr_t context, const Request& r, Target (&w)[4], float& dt) {
    using namespace wheeldata;
    if (!ptr(context)) return false;
    const auto body = get<uintptr_t>(context,16);
    if (!ptr(body) || get<uintptr_t>(body,0x2a8) != r.box || get<uintptr_t>(body,0x2a0) != r.motor) return false;
    const auto fixed = get<uintptr_t>(context,8);
    if (!ptr(fixed) || get<int>(fixed,0x64) != 4) return false;
    dt = get<float>(fixed,0x48);
    if (!(dt > 0.f && dt <= .25f)) return false;
    for (unsigned i = 0; i < 4; ++i) {
        const auto info = get<uintptr_t>(fixed, 0x2e8 + 8*i);
        const auto p = get<uintptr_t>(body, 0x1270 + 8*i);
        if (!ptr(info) || !ptr(p) || get<uintptr_t>(info,0x1188) != p) return false;
        for (unsigned j = 0; j < i; ++j) if (w[j].wheel == p) return false;
        const float radius = get<float>(info,0x1290), inertia = get<float>(p,0);
        if (!(radius > .05f && radius < 4.f && inertia > .00001f && inertia < 1.e6f)) return false;
        w[i] = {p, get<float>(p,0x14), get<float>(p,0xc), get<float>(p,0x10), radius};
        if (!(std::abs(w[i].omega) < 5000.f && std::abs(w[i].drive) < 5000.f &&
              std::abs(w[i].brake) < 5000.f)) return false;
    }
    return true;
}
inline bool intervene(uintptr_t context, const Request& r, uint64_t now, bool* reduced=nullptr) {
    if (reduced) *reduced=false;
    if (!r.valid(now)) return false;
    Target w[4]{};
    float dt = 0;
    if (!plan(context,r,w,dt)) return false;
    for (unsigned i = 0; i < 4; ++i) {
        if (!(r.bits & (1u << i))) continue;
        const auto p = w[i].wheel;
        // Cap angular speed without spinning up a slower wheel. Limit only
        // the part of this wheel's drive increment that exceeds the cap.
        // Neither the brake channel nor any pedal is touched in this mode.
        const float cap = r.speed * ((100-r.slip)*.01f) / w[i].radius;
        const float omega = std::clamp(w[i].omega, -cap, cap);
        const float impulse = std::clamp(w[i].drive, -cap-omega, cap-omega);
        if (reduced && (impulse!=w[i].drive || omega!=w[i].omega)) *reduced=true;
        if (impulse != w[i].drive) *reinterpret_cast<float*>(p + 0xc) = impulse;
        if (omega != w[i].omega) *reinterpret_cast<float*>(p + 0x14) = omega;
    }
    return true;
}
} // namespace drive::wheelbrake
