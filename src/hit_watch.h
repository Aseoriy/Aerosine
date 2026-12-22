// Auto Repair's hit watch (0.14.5, #384): a crash on a car whose health can't show it.
//
// Auto Repair repairs a car when its engine, body or tank health drops (vehicles.cpp, damaged()). Indestructible makes
// the car invincible, so its health stays full, but it still dents and gets dirty, and Auto Repair never saw a thing
// with both on (#384's log: both remembered on, Instant Repair pressed by hand twice). This SDK has no native that reads
// a car's dents or dirt, so a hit is seen in how fast the car loses speed: about 3 g or more (hard braking is about
// 1 g) from at least kMinSpeed. One repair follows, once the car has been quiet for kSettle, so a crash that tumbles on
// is repaired once at the end, and a car that isn't hit is never touched (repairing every half second made the driver
// twitch and turned a turret back, #256).
//
// No game, no Windows: tests/hit_watch_test.cpp.
#pragma once

namespace hits {

constexpr float kHitDecel = 30.f;  // m/s of speed lost per second (about 3 g)
constexpr float kMinSpeed = 3.f;   // m/s (11 km/h) before the hit: a parking tap is left alone
constexpr double kSettle = 0.75;   // s with no further hit before the repair
constexpr double kMaxFrame = 0.5;  // s: a longer gap between two frames (a pause, a load) measures nothing

class Watch {
public:
    // Each frame: the car's speed (m/s) at time now (s). True once, when a repair is due.
    bool frame(float speed, double now) {
        if (m_have) {
            const double dt = now - m_t;
            if (dt > 0.0005 && dt <= kMaxFrame) {
                const float drop = m_speed - speed;
                if (m_speed >= kMinSpeed && drop > 0.f && double(drop) / dt >= double(kHitDecel)) {
                    m_hitAt = now;
                    m_pending = true;
                    ++m_hits;
                }
            }
        }
        m_have = true;
        m_speed = speed;
        m_t = now;
        if (m_pending && now - m_hitAt >= kSettle) {
            m_pending = false;
            return true;
        }
        return false;
    }
    // Another car, Noclip, a teleport, the option off: nothing carries over.
    void reset() { *this = Watch{}; }
    bool pending() const { return m_pending; }
    int hits() const { return m_hits; }  // the hits counted since the last reset (for the log)

private:
    bool m_have = false, m_pending = false;
    float m_speed = 0.f;
    double m_t = 0, m_hitAt = 0;
    int m_hits = 0;
};

}  // namespace hits
