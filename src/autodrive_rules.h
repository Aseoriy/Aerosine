// Auto Drive's decisions about speed (0.15.5): how fast the bends ahead can be taken, and how a limit is let go again.
// No game calls: tests/autodrive_rules_test.cpp checks it. Metres, metres a second, radians.
//
// Why: the game's cruise task holds the cruise speed it's given nearly into a bend and runs wide at the speeds Auto Drive is
// set to (in game: over the grass, the turn missed, a lap round the block to get back). So the GPS route is looked at ahead
// of the car and the cruise speed lowered in time.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace driverules {

struct Pt { float x = 0, y = 0; };
inline Pt operator-(Pt a, Pt b) { return {a.x - b.x, a.y - b.y}; }
inline float len(Pt a) { return std::sqrt(a.x * a.x + a.y * a.y); }
inline float turnBetween(Pt a, Pt b) { return std::fabs(std::atan2(a.x * b.y - a.y * b.x, a.x * b.x + a.y * b.y)); }

// How a style takes bends: sideways acceleration, braking (both m/s2).
struct Grip { float side = 5.f, brake = 3.f; };

constexpr float kSlowest = 5.f;     // no bend is taken slower than this
constexpr float kNoLimit = 1000.f;  // "no limit from this"
constexpr float kStep = 3.f;        // the route is looked at every 3 m
constexpr float kLane = 1.5f;       // how far off the line a bend may be cut

struct Ahead {
    bool known = false;       // the car is by the route
    float off = 0;            // metres from the route's line
    float left = 0;           // metres of route left
    float limit = kNoLimit;   // no faster than this now, for the bends ahead
    float bendIn = 0;         // the bend that sets it: metres ahead, how fast it can be taken, and how sharp (degrees)
    float bendSpeed = 0, bendTurn = 0;
};

// How fast a turn of `angle` over `window` metres can be taken. A curve's radius is window/angle; a single slight kink in a
// line with points far apart isn't a curve that tight, so it's at least the radius that rounds it off within the lane.
inline float bendSpeed(float angle, float window, float side) {
    if (angle < 0.02f) return kNoLimit;
    const float half = std::min(angle, 3.1f) / 2;
    const float radius = std::max(window / angle, kLane / (1.f / std::cos(half) - 1.f));
    return std::max(kSlowest, std::sqrt(side * radius));
}

// route: towards the destination. heading: the way the car points (any length). Bends count from where the car is, its own
// heading being the line behind it: half way through a turn, what's left of the turn still limits it, and a car that
// points away from its route is slow until it has turned round.
inline Ahead look(std::vector<Pt> route, Pt car, Pt heading, float speed, Grip grip) {
    Ahead out;
    if (route.size() < 2) return out;
    // The game trims what's behind the car: the first point left can be the next one ahead, a long way off on a straight road.
    // From the car to it is route too.
    const Pt first = route.front() - car;
    if (len(first) > 15.f && len(first) < 150.f && len(heading) > 0.01f && turnBetween(heading, first) < 0.6f &&
        turnBetween(first, route[1] - route[0]) < 0.6f) route.insert(route.begin(), car);
    // Nearest place on the route. The game trims what's behind, so of two places as near, the earlier one.
    float best = 1e9f, along = 0, bestAlong = 0;
    size_t next = 0;
    Pt from;
    for (size_t i = 1; i < route.size(); ++i) {
        const Pt a = route[i - 1], d = route[i] - a;
        const float l = len(d);
        if (l < 0.01f) continue;
        const Pt c = car - a;
        const float t = std::max(0.f, std::min(1.f, (c.x * d.x + c.y * d.y) / (l * l)));
        const Pt p{a.x + d.x * t, a.y + d.y * t};
        const float away = len(car - p), score = away + 0.02f * (along + t * l);
        if (score < best) best = score, next = i, from = p, out.off = away, bestAlong = along + t * l;
        along += l;
    }
    if (!next || out.off > 150.f) return Ahead{};
    out.known = true;
    out.left = along - bestAlong;

    constexpr int kBack = 15;  // 45 m of straight line behind the car
    const float h = len(heading);
    const float reach = std::min(300.f, speed * speed / (2 * grip.brake) + speed + 40.f);
    std::vector<Pt> p;
    p.reserve(size_t(reach / kStep) + 2 * kBack + 2);
    const Pt back = h > 0.01f ? Pt{heading.x / h, heading.y / h} : Pt{};
    for (int i = kBack; i > 0; --i) p.push_back({from.x - back.x * kStep * i, from.y - back.y * kStep * i});
    p.push_back(from);
    float carry = kStep;
    for (size_t i = next; i < route.size() && p.size() < size_t(reach / kStep) + 2 * kBack; ++i) {
        const Pt d = route[i] - from;
        const float l = len(d);
        float at = carry;
        for (; at <= l && l > 0.01f; at += kStep) p.push_back({from.x + d.x * at / l, from.y + d.y * at / l});
        carry = at - l;
        from = route[i];
    }
    for (size_t i = kBack; i + 1 < p.size(); ++i) {
        float v = kNoLimit, turn = 0;
        for (int w : {5, 10, 15}) {  // 15, 30 and 45 m: a corner shows in the first, a long curve in the last
            if (i + w >= p.size() || int(i) < w || (h <= 0.01f && int(i) < kBack + w)) break;
            const float angle = turnBetween(p[i] - p[i - w], p[i + w] - p[i]);
            const float vw = bendSpeed(angle, w * kStep, grip.side);
            if (vw < v) v = vw, turn = angle;
        }
        if (v >= kNoLimit) continue;
        const float s = float(i - kBack) * kStep, brakeIn = std::max(0.f, s - 0.6f * speed - 4.f);  // the driver takes a moment
        const float now = std::sqrt(v * v + 2 * grip.brake * brakeIn);
        if (now < out.limit) out.limit = now, out.bendIn = s, out.bendSpeed = v, out.bendTurn = turn * 57.29578f;
    }
    return out;
}

// The vehicles ahead (0.15.5, second drive): with "stop for vehicles" the game's driver keeps far behind everyone and waits with
// them at lights (90 km/h set, 50 to 60 driven on an empty straight road); without it, it only steers. So it only steers, and this
// brakes for it: late, and to a little more than the other one's speed, so that it still has a reason to go past.
struct Other { Pt at, vel; };
struct Push { float brake = 6.f, closing = 4.f; };  // m/s2, and how much faster than the one ahead it stays, m/s
struct Traffic { float limit = kNoLimit, gap = 0, theirs = 0; };

inline Traffic traffic(Pt car, Pt heading, float speed, const std::vector<Other>& others, Push how) {
    Traffic out;
    const float h = len(heading);
    if (h < 0.01f) return out;
    const Pt f{heading.x / h, heading.y / h};
    for (const Other& o : others) {
        const Pt d = o.at - car;
        const float ahead = d.x * f.x + d.y * f.y, side = d.x * f.y - d.y * f.x;
        const float along = o.vel.x * f.x + o.vel.y * f.y, across = o.vel.x * f.y - o.vel.y * f.x;
        if (ahead < 3.f || ahead > 90.f) continue;
        const float gap = std::max(0.f, ahead - 5.5f), closing = speed - along;  // middle to middle: two half cars between them
        if (closing <= 0.f && gap > 3.f) continue;
        // where it is when the car gets there: one that crosses may be gone by then, one from the side may not be there yet
        const float there = side + across * std::min(2.5f, gap / std::max(closing, 1.f));
        if (std::fabs(there) > (along < -2.f ? 1.3f : 2.0f)) continue;  // an oncoming one is only close when it's in this lane
        const float theirs = std::max(0.f, along), room = std::max(0.f, gap - 2.f - 0.3f * std::max(0.f, speed - theirs));
        const float v = std::sqrt(theirs * theirs + 2 * how.brake * room) + (gap < 2.5f ? 1.f : 1.f + (how.closing - 1.f) * std::min(1.f, theirs / 8.f));  // up to one that stands: gently
        if (v < out.limit) out.limit = v, out.gap = gap, out.theirs = along;
    }
    return out;
}

// The cruise speed to give next: down to a lower limit at once, up again step by step (rise: m/s a check), and with nothing
// limiting any more the speed you set.
inline float nextSpeed(float given, float want, float user, float rise) {
    want = std::min(want, user);
    if (want <= given) return want;
    const float up = given + rise;
    return up >= want ? want : up;
}

// A hit: this much of the speed gone from one check to the next (0.25 s); the hardest braking takes about 3 m/s.
inline bool crashed(float before, float now) { return before - now >= 5.f; }

// Pointing away from the route limits the speed so that the car can turn round. Where it can't (a one-way street, a motorway) it
// mustn't creep on for long: after 8 s of driving that way the route's bends don't count for 15 s.
struct Away {
    double since = -1, until = -1;
    bool ignore(double now, const Ahead& a, float speed) {
        if (until > now) return true;
        if (!a.known || a.bendIn > 1.f || a.bendTurn < 100.f) since = -1;
        else if (since < 0) since = speed > 2.f ? now : -1;
        else if (now - since > 8.0) since = -1, until = now + 15.0;
        return until > now;
    }
};

// Behind something that stands: Fast and Aggressive wait a moment (it may be about to go), then go round it. True: the
// driver may use the other side of the road now.
struct Patience {
    double since = -1, until = -1;
    bool pushing(double now, float speed, bool ahead, double wait) {
        if (until > now) return true;
        until = -1;
        if (!ahead || speed > 2.f) since = -1;
        else if (since < 0) since = now;
        else if (now - since >= wait) since = -1, until = now + 6.0;
        return until > now;
    }
};

}  // namespace driverules
