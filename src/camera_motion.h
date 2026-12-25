// 0.15.0: how Kerosene's own cameras move (Spooner Mode, the Detached Freecam; Noclip's flying too), the same at every
// frame rate. Pure arithmetic, no game calls: tested by tests/camera_motion_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>

namespace cammotion {

// The part of a distance covered in DT when TAU is the time constant (0: all of it at once).
inline float part(float dt, float tau) { return tau <= 0.0001f ? 1.f : 1.f - std::exp(-dt / tau); }

// Even time steps. Kerosene gets its turn a little earlier or later in each frame, so the time since its last turn wobbles
// while the frames on screen are even, and moving by it shook the camera. The steps are the average instead, with what's
// owed paid back slowly: no time is lost or made up. A real change (a hitch, another frame rate) goes through at once.
class FrameClock {
public:
    float step(float measured) {
        measured = std::clamp(measured, 0.f, 0.1f);
        if (m_avg <= 0.f) {
            m_avg = measured;
            return measured;
        }
        m_owed += measured;
        const float off = m_owed - m_avg;
        const bool odd = std::fabs(measured - m_avg) > 0.4f * m_avg;
        const float out = odd || std::fabs(off) > 0.6f * m_avg ? m_owed : m_avg + off * 0.1f;
        m_owed -= out;
        if (!odd) m_avg += (measured - m_avg) * 0.1f, m_odd = 0;
        else if (++m_odd >= 3) m_avg = measured, m_odd = 0;  // not a hitch: another frame rate
        return std::max(0.f, out);
    }
    void reset() { m_avg = m_owed = 0.f, m_odd = 0; }

private:
    float m_avg = 0.f, m_owed = 0.f;
    int m_odd = 0;
};

// An amount still to go (an angle, a wheel click), let out smoothly. All of it arrives.
class Glide {
public:
    void add(float v) { m_left += v; }
    float step(float dt, float tau, float rest = 1e-5f) {
        const float out = std::fabs(m_left) <= rest ? m_left : m_left * part(dt, tau);
        m_left -= out;
        return out;
    }
    float left() const { return m_left; }
    void clear() { m_left = 0.f; }

private:
    float m_left = 0.f;
};

// Flying along one axis: the speed eases to the wanted one, and the way is what that speed really covers in DT, so 30 and
// 144 frames a second fly the same path.
class Flight {
public:
    float step(float want, float dt, float tau) {
        const float d = m_v - want, k = part(dt, tau);
        const float way = want * dt + d * (tau <= 0.0001f ? 0.f : tau * k);
        m_v -= d * k;
        if (want == 0.f && std::fabs(m_v) < 0.01f) m_v = 0.f;
        return way;
    }
    float speed() const { return m_v; }
    void stop() { m_v = 0.f; }

private:
    float m_v = 0.f;
};

// Camera Smoothing (0 to 1) as time constants, in seconds.
inline float lookTau(float s) { return 0.32f * s * s; }          // 0: at once; 0.3: 0.03 s; 1: a slow, filmed look
inline float flyTau(float s) { return 0.04f + 0.6f * s * s; }   // never a hard start or stop

// A stick by its length: a round dead zone (no snapping to the axes), then fine near the middle and quick at the edge.
inline void stick(float x, float y, float dead, float* ox, float* oy) {
    const float l = std::sqrt(x * x + y * y);
    *ox = *oy = 0.f;
    if (l <= dead) return;
    const float t = (std::min(l, 1.f) - dead) / (1.f - dead), k = t * (0.35f + 0.65f * t * t) / l;
    *ox = x * k;
    *oy = y * k;
}

// Whose movement turns the camera. The mouse itself (raw counts) once it has been seen: nothing is lost, no Windows
// acceleration, and not what the game's camera makes of it. ALLOWED: the sticks are kept from the game, so the game's
// camera isn't turned by the pad. Until then the game's camera and the cursor, as before (mouse_turn.h).
class Source {
public:
    // CURSOR: the cursor went a good way. Ten frames of that without a count: another program took them, so it's back to that.
    bool raw(bool allowed, bool moved, bool cursor) {
        if (!allowed) reset();
        else if (moved) m_raw = true, m_deaf = 0;
        else if (m_raw && cursor && ++m_deaf >= 10) reset();
        return m_raw;
    }
    void reset() { m_raw = false, m_deaf = 0; }

private:
    bool m_raw = false;
    int m_deaf = 0;
};

// How many frames after it's set the camera's place is the one on screen: what a dragged thing or a box trails by.
class Shown {
public:
    void set(float x, float y, float z) {
        for (int i = 3; i > 0; --i) m_p[i] = m_p[i - 1];
        m_p[0] = {x, y, z};
        m_have = std::min(m_have + 1, 4);
    }
    void seen(float x, float y, float z) {  // before this frame's set
        if (m_have < 4) return;
        int best = 0;
        for (int i = 1; i < 4; ++i) {
            if (dist(m_p[i], m_p[i - 1]) < 0.02f) return;  // it hardly moved: no telling them apart
            if (dist(m_p[i], {x, y, z}) < dist(m_p[best], {x, y, z})) best = i;
        }
        m_sum += best;
        ++m_n;
    }
    int count() const { return m_n; }
    double frames() const { return m_n ? double(m_sum) / m_n : 0.; }

private:
    struct P { float x, y, z; };
    static float dist(P a, P b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }
    P m_p[4] = {};
    int m_have = 0, m_n = 0;
    long m_sum = 0;
};

// Numbers for the log: how even the frames were, and how even the camera's steps.
class Stats {
public:
    void frame(float measured, float used) {
        ++m_n;
        m_sum += measured;
        m_worst = std::max(m_worst, measured);
        if (m_n > 1) m_dm += std::fabs(measured - m_lm), m_du += std::fabs(used - m_lu);
        m_lm = measured, m_lu = used;
    }
    int frames() const { return m_n; }
    double fps() const { return m_sum > 0. ? m_n / m_sum : 0.; }
    double worstMs() const { return m_worst * 1000.; }
    double wobbleMs() const { return m_n > 1 ? m_dm / (m_n - 1) * 1000. : 0.; }  // from one frame to the next, as measured
    double usedMs() const { return m_n > 1 ? m_du / (m_n - 1) * 1000. : 0.; }    // and as the camera moved
    void reset() { *this = Stats{}; }

private:
    int m_n = 0;
    double m_sum = 0., m_dm = 0., m_du = 0.;
    float m_worst = 0.f, m_lm = 0.f, m_lu = 0.f;
};

// One camera (or Noclip's flight): everything above, started afresh each time it's switched on.
struct Rig {
    FrameClock clock;
    Glide yaw, pitch;
    Flight x, y, z, zoom;
    Stats stats;
    Shown shown;
    float step(float measured) {
        const float dt = clock.step(measured);
        stats.frame(measured, dt);
        return dt;
    }
};
}  // namespace cammotion
