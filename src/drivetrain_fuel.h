// The native returns capacity and contents in the game's own units.
#pragma once
#include "drivetrain_logic.h"

namespace drive::fuel {
struct Options {
    bool enabled = false, flash = false;
    int display = 0, style = 0, color = 0, warning = 15;
};
struct Tank {
    Ms sampled = 0;
    float capacity = 0, level = 0;
    bool attempted = false;
    bool due(Ms now) const { return !attempted || now < sampled || now - sampled >= 250; }
    void update(Ms now, bool available, float cap, float amount) {
        attempted = true;
        sampled = now;
        if (!available || !std::isfinite(cap) || !std::isfinite(amount) ||
            cap <= 0.f || amount < 0.f || amount > cap * 1.01f) {
            capacity = level = 0;
            return;
        }
        capacity = cap;
        level = std::min(amount, cap);
    }
    bool valid() const { return capacity > 0.f; }
    float fill() const { return valid() ? level / capacity : 0.f; }
    int percent() const { return int(fill() * 100.f + .5f); }
    bool low(const Options& cfg) const {
        return valid() && cfg.warning > 0 && level <= capacity * (cfg.warning / 100.f);
    }
};
} // namespace drive::fuel
