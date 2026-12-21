// Super Punch hit tests. A damage flag can remain set for many frames.
#pragma once
#include <algorithm>
#include <cmath>
#include "types.h"

namespace punch {

enum class Travel { Foot, Bike, Vehicle };

struct Vitals {
    float body = -1, engine = -1, tank = -1;
    bool player = false, touch = false, mount = false, downed = false;
};

// One history per nearby ped. A hold can briefly lose its game flags while switching animations.
struct Pairing {
    double stillSince = -1, until = -1;
    float distance = 0;
    bool blocked = false;

    void observe(double now, float d, float speed, bool locked, bool impact, bool paired) {
        // Fallback for builds where the paired-action flags arrive after the damage frame.
        // A standing punch also reaches 0.7 m, so short distance alone is not a grab.
        const bool steady = locked && d <= 0.78f && speed < 0.25f;
        if (!steady) stillSince = -1;
        else if (stillSince < 0 || std::fabs(d - distance) > 0.035f) {
            distance = d;
            stillSince = now;
        }
        const bool tackle = locked && impact && d <= 0.48f && speed >= 2.8f;
        blocked = paired || tackle || (steady && now - stillSince >= 0.40);
        if (blocked) until = now + 0.50;
        else if (d > 1.65f) until = -1;
        else if (now < until) {
            // The pair starts moving before it separates. While still interlocked, keep the grace period fresh.
            if (locked && d <= 0.45f) until = now + 0.50;
            blocked = true;
        }
    }
};

struct Sample {
    Entity entity;
    int hp;
    Vitals v;
    double fired = -1;
    Pairing pair{};
    bool lightStrike = false;
};

// Distance to a vehicle's oriented box, in vehicle coordinates. A bumper and a door have the same reach.
inline float gap(Vector3 p, Vector3 lo, Vector3 hi) {
    auto axis = [](float x, float a, float b) { return std::max(0.f, std::max(a - x, x - b)); };
    const float dx = axis(p.x, lo.x, hi.x), dy = axis(p.y, lo.y, hi.y), dz = axis(p.z, lo.z, hi.z);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

constexpr float reach = 2.f;
inline bool fell(float oldValue, float value) {
    // Vehicle condition in this build is a float (typically 0..1), independent of integer entity HP.
    return oldValue >= 0 && value >= 0 && oldValue - value > 0.00001f;
}

inline bool landed(const Sample* previous, const Sample& current, bool vehicle, bool melee, bool target,
                   bool nearBody, bool recentShot, double now, Travel travel = Travel::Foot) {
    if (!previous) return false;
    const Vitals& v = current.v;
    // The game can attribute the same impact to both the driver and the vehicle.
    if (travel == Travel::Vehicle || (travel == Travel::Bike && v.mount)) return false;
    const Vitals& old = previous->v;
    const bool lower = current.hp < previous->hp;
    const bool fresh = !old.player && v.player;
    if (vehicle) {
        // A panel may lose condition across multiple ticks for the same hit.
        if (recentShot || now - previous->fired < 0.30 || !(nearBody || target)) return false;
        // Contact can also register incidental damage. Require a melee indication while touching on foot.
        if (travel == Travel::Foot && (v.touch || old.touch) && !melee && !target) return false;
        const bool newHit = fresh && !old.touch && !v.touch;
        return v.player && (lower || newHit || fell(old.body, v.body) || fell(old.engine, v.engine) || fell(old.tank, v.tank));
    }
    if (!v.player || !nearBody || recentShot || current.pair.blocked || now - previous->fired < 0.20) return false;
    // An earlier injury can keep crediting the player long after the shot cooldown.
    // A fresh punch can itself knock the victim down on the hit frame.
    if (!fresh && (old.downed || v.downed)) return false;
    if (lower) {
        // Bike kicks can arrive without a melee task. Never reuse their old damage flag.
        if (travel == Travel::Bike) return fresh;
        return melee && (target || fresh);
    }
    // A slap may register player damage without moving the health counter.
    return fresh && current.lightStrike && current.hp == previous->hp && melee && target;
}

}  // namespace punch
