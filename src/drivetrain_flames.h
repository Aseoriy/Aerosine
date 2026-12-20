#pragma once
#include "drivetrain_logic.h"

namespace drive::flames {
enum Style { Off, Quickshift, Backfire };
struct Settings {
    int style = Off, size = 100, interval = 320, clearance = 8;
    bool repeat = true;
    bool enabled() const { return style == Quickshift || style == Backfire; }
    float scale() const { return std::clamp(size, 25, 200) * .01f; }
    float back() const { return std::clamp(clearance, 0, 50) * .01f; }
};

// Visual pulses have no ownership of audio. Each accepted Native Lift clip
// opens one bounded window. Do not catch up missed frames or resume a stale
// window after a vehicle, style or focus change.
struct Window {
    Ms end = 0, next = 0, last = 0;
    uint32_t owner = 0;
    int style = 0;
    bool pulse(const Settings& cfg, Ms now, uint32_t vehicle, bool keep, Ms acceptedMs) {
        if (!keep || !vehicle || !cfg.enabled()) {
            *this = {};
            return false;
        }
        if (owner != vehicle || style != cfg.style || now < last || now - last > 180) *this = {};
        last = now;
        if (acceptedMs) {
            owner = vehicle;
            style = cfg.style;
            end = now + std::min<Ms>(acceptedMs, 3500);
            next = now;
        }
        if (now >= end || now < next || (!acceptedMs && !cfg.repeat)) return false;
        next = now + std::clamp(cfg.interval, 100, 1200);
        return true;
    }
};

// Name lookup can alias two sockets on a custom exhaust. Keep one flash
// per unique outlet and never fall back to the origin of the vehicle.
struct Outlets {
    struct Port { int bone; float x, y, z; };
    Port ports[16]{};
    int count = 0;
    void add(int bone, float x, float y, float z) {
        const float d2 = x*x+y*y+z*z;
        if (bone <= 0 || count == 16 || !(d2 > .01f && d2 < 400.f)) return;
        for (int i=0; i<count; ++i) {
            const auto& p = ports[i];
            const float dx=x-p.x, dy=y-p.y, dz=z-p.z;
            if (bone == p.bone || dx*dx+dy*dy+dz*dz < .0009f) return;
        }
        ports[count++] = {bone,x,y,z};
    }
};

// Keep only vehicle-local positions and bone indices. No script handles,
// effects or references to a vehicle survive a tick here.
struct Batch {
    Outlets points{};
    int cursor = 0, style = 0;
    bool preview = false;
    uint32_t owner = 0;
    Ms last = 0, due = 0, stop = 0;
    bool pending() const { return cursor < points.count; }
    void start(Outlets sockets, const Settings& cfg, Ms now, uint32_t vehicle,
               bool test, Ms windowEnd) {
        *this = {};
        if (!vehicle || !cfg.enabled() || !sockets.count) return;
        style = cfg.style;
        owner = vehicle;
        preview = test;
        last = due = now;
        stop = now + 400;
        if (!test) stop = std::min(stop, windowEnd);
        // Bone order need not match physical order. Always process the
        // outermost left and right together before the inner sockets.
        std::sort(sockets.ports, sockets.ports+sockets.count, [](const auto& a, const auto& b) {
            return a.x == b.x ? a.bone < b.bone : a.x < b.x;
        });
        for (int lo=0, hi=sockets.count-1; lo<=hi;) {
            points.ports[points.count++] = sockets.ports[lo++];
            if (lo<=hi) points.ports[points.count++] = sockets.ports[hi--];
        }
    }
    int take(const Settings& cfg, Ms now, uint32_t vehicle, bool keepLift, bool parked) {
        if (!pending()) return 0;
        if (owner != vehicle || !cfg.enabled() || cfg.style != style ||
            (preview ? !parked : !keepLift) || now < last || now-last > 180 || now >= stop) {
            *this = {};
            return 0;
        }
        last = now;
        if (now < due) return 0;
        const int count = std::min(2, points.count-cursor);
        cursor += count;
        due = now + 1;
        return count;
    }
};
} // namespace drive::flames
