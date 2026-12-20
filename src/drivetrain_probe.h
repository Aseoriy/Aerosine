// In-car instrumentation for 1.0.2.1. Temperatures are kept in Celsius.
#pragma once
#include "drivetrain_logic.h"
#include <atomic>
#include <limits>
namespace drive::probe {
constexpr float missing = std::numeric_limits<float>::quiet_NaN();
constexpr float oilFactor = 1.25000011920928955078125f, oilRate = 1.f / 6.f;
enum Channel {
    On, Speed, RPM, FuelVolume, FuelCapacity, FuelLevel, Temperature, FuelPressure,
    OilVolume, OilCapacity, OilLevel, OilTemperature, OilPressure, AFR, Vacuum, Boost, Battery, Voltage, Count
};
static_assert(Count == 18);
struct Packet {
    float fields[Count]{};
    uint32_t id = 0;
    Ms time = 0;
    bool valid(uint32_t car, Ms now) const {
        return car && id == car && now >= time && now - time <= 450 &&
               (fields[FuelCapacity] > 0.f || fields[OilCapacity] > 0.f || fields[Voltage] > 0.f || fields[RPM] > 0.f);
    }
};
// No game pointers cross threads. Neither the vehicle update nor the HUD waits.
struct Feed {
    std::atomic<uint32_t> target{0};
    std::atomic_flag busy = ATOMIC_FLAG_INIT;
    Packet last{};
    void publish(const Packet& frame) {
        if (!frame.id || frame.id != target.load() || busy.test_and_set(std::memory_order_acquire)) return;
        if (target.load() == frame.id) last = frame;
        busy.clear(std::memory_order_release);
    }
    void poll(uint32_t id, Packet& out) {
        if (target.load() != id) {
            target.store(0);
            out = {};
            if (busy.test_and_set(std::memory_order_acquire)) return;
            last = {};
            busy.clear(std::memory_order_release);
            target.store(id);
        }
        if (!id || busy.test_and_set(std::memory_order_acquire)) return;
        out = last;
        busy.clear(std::memory_order_release);
    }
};
struct Direct {
    float outside = missing, motor = missing, load = missing, voltage = missing;
    float frameStep = missing;
};
inline float range(float x,float low,float high) {
    return std::isfinite(x) && x >= low && x <= high ? x : missing;
}
struct Instruments {
    bool outside = false, motor = false, oil = false, load = false, voltage = false, relative = false;
    bool decimal = false, warnings = true;
    int scale = 0, motorLimit = 107, oilLimit = 130;
    int count() const { return outside + motor + oil + load + voltage + relative; }
    bool readsVehicle() const { return outside || motor || oil || load || voltage; }
    float degrees(float celsius) const { return scale ? celsius * 1.8f + 32.f : celsius; }
};
// GTA does not publish the dashboard in every camera. Its oil readout is
// the truncated mean motor temperature times 1.25, approached at 1/6 of
// the simulation step. Use each cockpit sample once. Continue on the game's
// clock between samples, without integrating wall time spent in the map.
struct Readings {
    Packet packet{};
    Direct direct{};
    uint32_t owner = 0, clock = 0;
    Ms received = 0;
    float oil = missing, voltage = missing;
    void select(uint32_t car) {
        if (owner == car) return;
        *this = {};
        owner = car;
    }
    void update(const Direct& next, uint32_t game, Ms now, bool connected) {
        const uint32_t elapsed = game - clock;
        clock = game;
        direct = next;
        const bool current = connected && packet.valid(owner, now);
        const bool fresh = current && packet.time != received;
        if (fresh) received = packet.time;
        const float volts = current ? range(packet.fields[Voltage], 1.f, 60.f) : missing;
        voltage = std::isfinite(volts) ? volts : next.voltage;
        const float sample = fresh ? range(packet.fields[OilTemperature], -110.f, 440.f) : missing;
        if (std::isfinite(sample)) {
            oil = sample;
        } else if (std::isfinite(next.motor)) {
            const float target = std::trunc(next.motor) * oilFactor;
            if (!std::isfinite(oil) || oil <= 0.f) {
                oil = target;
            } else if (elapsed && elapsed < 500) {
                const float dt = std::isfinite(next.frameStep) ? next.frameStep : .001f * elapsed;
                const float step = dt * oilRate;
                const float epsilon = std::max({1.f, std::abs(target), std::abs(oil)}) * .000001f;
                if (std::abs(target - oil) > epsilon) oil = std::clamp(target, oil - step, oil + step);
            }
        } else if (!current) {
            oil = missing;
        }
    }
};
} // namespace drive::probe
