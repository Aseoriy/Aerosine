// Driver-selectable traction control for the local vehicle.
// Wheel speeds in m/s. Never infer wheelspin from engine RPM, gear or sound.
#pragma once
#include "drivetrain_wheeldata.h"
namespace drive::asr {
enum Mode { Off, Sport, Normal, Custom };
struct Tuning {
    int slip, strength, recovery;
    bool operator!=(const Tuning& other) const {
        return slip != other.slip || strength != other.strength || recovery != other.recovery;
    }
};
inline Tuning tune(const Options& cfg) {
    const int threshold = std::clamp(cfg.asrSlip, 3, 50);
    if (cfg.asrMode == Normal) return {threshold, 85, 550};
    if (cfg.asrMode == Sport) return {threshold, 60, 350};
    return {threshold, std::clamp(cfg.asrStrength, 0, 100),
            std::clamp(cfg.asrRecovery, 150, 1400)};
}
struct Reading {
    float road = 0, spin = 0;
    int driven = 0;
    bool aggregate = false;
};
inline Reading read(const wheeldata::Sample& s, float speed) {
    if (!std::isfinite(speed) || speed < 0.f || speed > 180.f || s.count < 2 ||
        s.count > wheeldata::maxWheels || s.driven <= 0 || s.driven > s.count) return {};
    // Use body speed even on AWD. A free wheel can be on a kerb, or the inside of a bend.
    // Balance both sides of an axle. Also catch a single tyre spinning well beyond
    // normal cornering spread. No assumption about front/rear drive or left/right order.
    float sum = 0.f, fastest = 0.f, run = 0.f, all = 0.f;
    float pairs = 0.f;
    int n = 0;
    for (int i = 0; i < s.count; ++i) {
        const auto& w = s.wheels[i];
        const float v = std::abs(wheeldata::linear(w.omega, w.radius));
        if (!std::isfinite(v) || v > 230.f) return {};
        all = std::max(all, v);
        if (!w.used && s.driven != s.count) continue;
        ++n;
        sum += v;
        fastest = std::max(fastest, v);
        if (s.count == 4 && (i & 1) && (s.wheels[i-1].used || s.driven == s.count))
            pairs = std::max(pairs, (run+v)*.5f);
        run = v;
    }
    if (n != s.driven) {
        // Some stock wheel definitions use a shared default. The physics
        // aggregate is usable only with corroborating individual measurements.
        const float avg = std::abs(wheeldata::linear(s.driveOmega, s.radius));
        if (!std::isfinite(avg) || avg > all + .75f) return {};
        return {speed, std::max(0.f, std::min(avg, all) - speed), s.driven, true};
    }
    // A generous allowance for the outside wheel. At speed the two wheel
    // mean is the primary signal, not the faster wheel alone.
    const float bend = .7f + std::min(2.6f, speed*.15f);
    const float one = .68f * (fastest - speed - bend);
    const float axle = std::max(sum / n, pairs) - speed;
    return {speed, std::max(0.f, std::max(one, axle)), n, false};
}
// A ratio alone is ill-defined near rest. At speed the game's powered
// wheels can read 258 km/h at 234 under full load (214 vs 193 rad/s).
// Default to 20% and always honour the driver's explicit threshold at speed.
inline float allowance(Tuning p, float speed) {
    return std::max(.68f + .050f * p.slip, speed * (.01f*p.slip));
}
enum class State { Disabled, Waiting, Ready, Bypass, Reducing };
struct Controller {
    Reading reading{};
    State state = State::Disabled;
    Tuning setup{};
    int mode = Off;
    uint32_t owner = 0;
    Ms last = 0, wheelTime = 0, excessAt = 0, blink = 0;
    bool launchBypass = false;
    float cut = 0, retained = 0, previousPedal = 0;
    bool active() const { return state == State::Reducing && cut > .005f; }
    void reset(State next) {
        state = next;
        cut = retained = previousPedal = 0;
        excessAt = blink = 0;
    }
    // One update per fresh physics observation. Preserve the unmodified driver
    // inputs for the gearbox, launch, timing and exhaust paths.
    void tick(const Options& cfg, const Input& x, int gear, Command& out,
              const wheeldata::Sample& sample, uint32_t id, Ms now, bool available) {
        if (!cfg.enabled || cfg.asrMode == Off || !id) { *this = {}; return; }
        // The ASR exemption follows the uninterrupted pedal press after a real
        // launch. A shift may open the clutch, cut commanded gas or interrupt
        // wheel samples. None of those means the driver released the trigger.
        const bool sameRun = launchBypass && id == owner && now >= last;
        const auto p = tune(cfg);
        if (id != owner || mode != cfg.asrMode || p != setup || !last || now < last || now - last > 150) {
            *this = {};
            owner = id;
            mode = cfg.asrMode;
            setup = p;
        }
        const Ms step = last ? std::min<Ms>(now-last, 65) : 16;
        last = now;
        launchBypass = (sameRun || out.launched) && cfg.launch && !cfg.asrLaunch &&
                       x.gas >= launchThrottle && x.gas <= 1.f && x.brake < .10f &&
                       !x.hand && gear > 0 && !x.neutral && !out.neutral && !out.stall && !out.stage;
        if (!sample.fresh(id, now) || now-sample.time > 110 || sample.time < wheelTime) {
            reading = {};
            wheelTime = 0;
            reset(State::Waiting);
            return;
        }
        const bool changed = sample.time != wheelTime;
        const Ms elapsed = wheelTime ? sample.time - wheelTime : step;
        wheelTime = sample.time;
        reading = read(sample,x.speed);
        if (!reading.driven) { reset(State::Waiting); return; }
        if (!available || !p.strength || gear <= 0 || x.current <= 0 || x.neutral || x.hand || x.clutch ||
            !std::isfinite(x.brake) || !std::isfinite(x.forward) || !std::isfinite(x.side) ||
            x.brake >= .10f || x.gas < .08f || !std::isfinite(x.gas) || x.gas > 1.f ||
            out.disengage || out.stage || out.stall || out.neutral || out.nativeDrive ||
            x.forward < -.40f || x.sliding() || launchBypass ||
            (out.overrideGas && (!std::isfinite(out.gas) || out.gas <= 0.f))) {
            reset(State::Bypass);
            return;
        }
        const float severity = p.strength * .01f;
        const float ceiling = .96f * severity;
        // If the driver backs off, count their reduction towards the
        // existing limit. Do not multiply a newly eased pedal by the old cut.
        const bool easing = previousPedal > x.gas + .02f;
        if (previousPedal > x.gas && cut > 0) {
            cut = std::max(0.f, 1.f - (1.f-cut) * previousPedal/x.gas);
            retained = std::min(retained, cut);
        }
        previousPedal = x.gas;
        const float target = allowance(p, reading.road);
        const float error = (reading.spin - target) / std::max(1.2f, target);
        if (changed) {
            const float dt = float(std::clamp<Ms>(elapsed, 1, 65)) * .001f;
            if (error > .00001f) {
                if (!excessAt) excessAt = now;
            } else excessAt = 0;
            if (!easing && error > .00001f && (cut > 0.f || now-excessAt >= 28 || error > 1.1f)) {
                // Progressive attack and limited memory of the torque that
                // caused slip. Never command more than the driver's pedal.
                const float demand = std::clamp(error,0.f,3.f);
                retained = std::min(ceiling, retained + dt * severity * demand * 1.8f);
                const float goal = std::min(ceiling, retained + severity * demand * .24f);
                cut += std::min(std::max(0.f,goal-cut),dt*(2.5f+6.f*severity));
            } else if (error <= .00001f) {
                const float recover = dt * 1000.f / p.recovery;
                const float scale = std::clamp(.05f-error*1.6f, .05f, 1.f);
                retained = std::max(0.f, std::min(retained,cut) - recover * scale * .40f);
                cut = std::max(retained,cut-recover*scale);
            }
            if (cut < .005f && error <= 0.f) cut = retained = 0.f;
        }
        if (cut <= .005f) { state = State::Ready; blink = 0; return; }
        const float targetGas = x.gas * (1.f-cut);
        if (out.overrideGas && out.gas <= targetGas) { reset(State::Bypass); return; }
        out.throttle(targetGas);
        out.tractionMs = int(std::clamp<Ms>(step + step/2 + 5, 20, 55));
        // A post-launch RPM floor must not fight the torque reduction.
        if (out.assisting && out.rev > x.rpm) out.rev = -1.f;
        if (!blink) blink = x.time;
        state = State::Reducing;
    }
};
} // namespace drive::asr
