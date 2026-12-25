// Kerosene - when a plane may have Engine Power and Top Speed Boost. No game here: tests/plane_boost_test.cpp.
//
// 0.15.0 (#404, #353): with either one above stock a plane didn't slow down, brake held or not, and set back to stock it
// did at once. So the brake takes them off, and they stay off until the throttle is pressed: between two taps of the
// brake on the way down they would speed the plane up again. Everything else keeps its boosts as before.
#pragma once

namespace planeboost {
constexpr float kPressed = 0.12f;  // of a trigger's way: less is a resting finger

struct Hold {
    bool off = false;
    // Each frame, brake and throttle 0 to 1: whether the boosts may run.
    bool frame(bool plane, float brake, float throttle) {
        if (!plane) off = false;
        else if (brake > kPressed) off = true;  // also with the throttle held
        else if (throttle > kPressed) off = false;
        return !off;
    }
};
}  // namespace planeboost
