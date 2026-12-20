// Wheel telemetry shared by traction control and the optional wheel monitor.
#pragma once
#include "drivetrain_logic.h"
#include <atomic>
#include <limits>
namespace drive::wheeldata {
constexpr float na = std::numeric_limits<float>::quiet_NaN();
constexpr int maxWheels = 12;
struct Wheel {
    float omega = na, radius = na, weight = na, aux = na;
    bool used = false;
};
struct Sample {
    uint32_t entity = 0;
    Ms time = 0;
    int count = 0, driven = 0;
    float radius = na, driveOmega = na, along = na, a = na, b = na, c = na, ratio = na;
    Wheel wheels[maxWheels]{};
    bool fresh(uint32_t car, Ms now) const { return car && entity == car && time && now >= time && now - time <= 250; }
};
struct Feed {
    std::atomic<uintptr_t> wanted{0};
    std::atomic_flag lock = ATOMIC_FLAG_INIT;
    uintptr_t engine = 0;
    uint32_t vehicle = 0;
    Sample current{};
    void poll(uintptr_t box, uintptr_t motor, uint32_t id, Sample& out) {
        if (lock.test_and_set(std::memory_order_acquire)) return;
        if (!id || id != vehicle || box != wanted.load() || motor != engine) {
            current = Sample{};
            engine = motor;
            vehicle = id;
            wanted.store(box);
        }
        out = current;
        lock.clear(std::memory_order_release);
    }
    void publish(uintptr_t box, uintptr_t motor, const Sample& in) {
        if (!box || lock.test_and_set(std::memory_order_acquire)) return;
        if (box == wanted.load() && vehicle && motor == engine) {
            current = in;
            current.entity = vehicle;
        }
        lock.clear(std::memory_order_release);
    }
};
inline float clean(float x, float limit) {
    return std::isfinite(x) && std::abs(x) < limit ? x : na;
}
inline float linear(float omega, float radius) {
    return radius > .05f && radius < 4.f ? clean(omega * radius, 750.f) : na;
}
struct Display {
    Sample sample;
    float wheelSpeed[maxWheels]{}, driveSpeed = na, diff = na, high = na, slip = na, rawMax = na;
    Ms highTime = 0;
    bool live = false, listener = false;
    bool update(uint32_t id, Ms now) {
        live = sample.fresh(id, now);
        if (!live) {
            highTime = 0;
            driveSpeed = diff = high = slip = rawMax = na;
            return false;
        }
        driveSpeed = linear(sample.driveOmega, sample.radius);
        rawMax = na;
        for (int i = 0; i < maxWheels; ++i) {
            const auto& w = sample.wheels[i];
            wheelSpeed[i] = i < sample.count ? linear(w.omega, w.radius) : na;
            if (w.used && std::isfinite(wheelSpeed[i]) && (!std::isfinite(rawMax) || std::abs(wheelSpeed[i]) > rawMax))
                rawMax = std::abs(wheelSpeed[i]);
        }
        const float ref = std::abs(sample.along);
        diff = clean(std::abs(driveSpeed) - ref, 750.f);
        slip = ref >= 2.f ? 100.f * diff / ref : na;
        if (now < highTime || now - highTime >= 2000) high = na;
        if (std::isfinite(diff) && (!std::isfinite(high) || diff > high)) {
            high = diff;
            highTime = now;
        }
        return true;
    }
};
#if defined(_WIN32) && defined(_MSC_VER) && !defined(KEROSENE_NO_VEHICLE_AUDIO)
bool poll(uintptr_t box, uintptr_t engine, uint32_t id, Sample& out);
#else
inline bool poll(uintptr_t, uintptr_t, uint32_t, Sample& out) { out = Sample{}; return false; }
#endif
} // namespace drive::wheeldata
