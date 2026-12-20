// HUD only. The fitted equipment controls visibility, the voice supplies readings.
#pragma once
#include "drivetrain_logic.h"
#include <string_view>

namespace drive::boost {
// 1.0.2.1: first entry of the vehicle's induction audio bank (REL 174).
// Type 90 is a stock turbo. Type 218 is a placeholder, even when the bank
// also contains three working upgrade voices. Never infer fitment from load.
inline bool factoryTurbo(std::string_view model) {
    constexpr std::string_view stock[] = {
        "akane", "baller8", "bandito", "banshee", "bison1800", "bison3800", "caracara4x4",
        "carbonizzare", "comet7", "coquette4", "dubsta", "elegy", "emerus", "furia", "gresleyxt",
        "greta", "hellion", "infernus2", "italirsx", "jugular", "marshall", "patriot3", "penumbra",
        "penumbraff", "sandking_4dr", "speedo", "spritz", "sugoi", "sultan", "thrax", "toros",
        "vitello", "vstr", "willard", "zorrusso"
    };
    for (auto name : stock) if (model == name) return true;
    return false;
}
constexpr uint32_t inductionSlot = 0xda2aa669;
enum class Part { Stock, Turbo, Supercharger };
inline Part induction(uint32_t item) {
    // CMN_STATMOD_INDUCTION_{TURBO,SUPERCHARGER}_{1,2,3} in inductions.zmt.
    switch (item) {
        case 0xe80a248a: case 0xd8008477: case 0x03b0dbd7: return Part::Turbo;
        case 0x003bb86c: case 0x12fcddee: case 0xa543027c: return Part::Supercharger;
        default: return Part::Stock;
    }
}
struct Fitment {
    bool factory = false, checked = false, confirmed = false;
    Part part = Part::Stock, pending = Part::Stock;
    Ms last = 0;
    bool fitted() const { return part == Part::Turbo || (part == Part::Stock && factory); }
    bool due(Ms now) const { return !checked || now < last || now - last >= 250; }
    void sample(Ms now, bool ok, uint32_t item) {
        checked = true;
        last = now;
        if (!ok) return;
        // A part swap may briefly report an empty slot. Confirm a change
        // twice, but apply the initial equipment on the very first frame.
        const auto next = induction(item);
        if (!confirmed || next == pending) part = next;
        pending = next;
        confirmed = true;
    }
};
struct Options {
    bool enabled = false, peakValue = true;
    int units = 0, style = 0, color = 0;
    int range = 18; // 0.30 + 18 * 0.05 = 1.20 bar at full signal
    int rise = 150, fall = 75, hold = 1500, floor = 0, full = 100;
    int model = 1, assist = 50; // Signal + Load
    float bar() const { return (30 + range * 5) * .01f; }
    float value(float fraction) const {
        if (units == 3) return fraction * 100.f;
        return fraction * bar() * (units == 1 ? 14.503774f : units == 2 ? 100.f : 1.f);
    }
    float fraction(float raw) const {
        return std::clamp((raw * 100.f - floor) / float(std::max(1, full - floor)), 0.f, 1.f);
    }
    float target(float raw, float load) const {
        const float signal = fraction(raw);
        if (!model || !std::isfinite(load)) return signal;
        // Signed engine load is not manifold pressure. Positive torque only,
        // with a soft onset. No assistance under engine braking or at idle.
        const float t = std::clamp(load, 0.f, 1.f);
        return model == 2 ? t * t : std::max(signal, t * t * (.01f * assist));
    }
};

// A zero level is a valid sample. The voice may temporarily go away.
struct Sample {
    uintptr_t source = 0;
    float level = 0;
};
inline Sample verified(uintptr_t module, uintptr_t owner, uintptr_t actualOwner,
                       uintptr_t expectedType, uintptr_t actualType, float level) {
    if (!module || !owner || actualOwner != owner || !expectedType || actualType != expectedType ||
        !std::isfinite(level) || level < 0.f || level > 4.f) return {};
    return {module, level};
}
struct Gauge {
    uintptr_t source = 0;
    bool reading = false, received = false;
    float raw = 0, shown = 0, peak = 0;
    Ms last = 0, peakAt = 0, signalAt = 0;
    int floor = 0, full = 0, model = 0, assist = 0;
    void resetPeak() {
        peak = shown;
        peakAt = last;
    }
    void update(const Options& cfg, Sample sample, Ms now, float load = NAN) {
        if (!cfg.enabled) {
            *this = {};
            return;
        }
        const bool fresh = sample.source && std::isfinite(sample.level) && sample.level >= 0.f && sample.level <= 4.f;
        const bool changed = !reading || (fresh && source && source != sample.source) || now < last || now - last > 350 ||
                             floor != cfg.floor || full != cfg.full || model != cfg.model || assist != cfg.assist;
        source = fresh ? sample.source : 0;
        if (fresh) {
            raw = sample.level;
            signalAt = now;
            received = true;
        }
        // Only bridge short gaps. Never extend the grace period on a held
        // sample. Live engine load remains independent of the audio thread.
        if (received && (now < signalAt || now - signalAt > 250)) {
            received = false;
            raw = 0.f;
        }
        reading = received || (cfg.model && std::isfinite(load));
        if (!reading) {
            shown = peak = 0.f;
            return;
        }
        const float target = cfg.target(raw, load);
        const Ms dt = changed ? 0 : now - last;
        last = now;
        full = cfg.full;
        model = cfg.model;
        assist = cfg.assist;
        floor = cfg.floor;
        const int time = target > shown ? cfg.rise : cfg.fall;
        if (changed || time <= 0) shown = target;
        else shown += (target - shown) * (1.f - std::exp(-2.3025851f * float(dt) / float(time)));
        if (changed || cfg.hold <= 0 || shown >= peak || now - peakAt >= Ms(cfg.hold))
            resetPeak();
    }
};
} // namespace drive::boost
