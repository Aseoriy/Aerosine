// Menu input (0.14.5): the d-pad keeps to the direction you pressed first.
//
// On a long list Left and Right jump a page, and held they keep jumping. A thumb that rolls a little to the side while it
// holds Down makes the d-pad read Down and Right together, so the list paged on to the bottom (or, on a slider, the
// value moved). Here a d-pad direction that goes down while the other axis is already held (Right while Down is) doesn't
// reach the menu until it's let go, and neither does a press of it while that axis is held; the axis held first keeps
// working. Pressed from rest together, up / down wins. Left or Right on its own still pages, all the way to the bottom.
// Only the pad's d-pad: the keyboard's arrows are separate keys, pressed on purpose.
//
// No game, no Windows: tests/dpad_axis_test.cpp.
#pragma once

namespace dpad {

enum Dir { Up = 0, Down = 1, Left = 2, Right = 3 };

class AxisLock {
public:
    // Once a frame, before the menu reads its buttons: each direction's held state.
    void frame(const bool held[4]) {
        for (int d = 0; d < 4; ++d)
            if (!held[d]) m_mute[d] = false;
        // An axis is established when a direction of it was held last frame and still is (and isn't muted).
        auto established = [&](int axis) {
            for (int d = axis * 2; d < axis * 2 + 2; ++d)
                if (held[d] && m_was[d] && !m_mute[d]) return true;
            return false;
        };
        const bool estV = established(0), estH = established(1);
        bool newV = false, newH = false;
        for (int d = 0; d < 4; ++d) {
            if (!held[d] || m_was[d]) continue;  // only a direction that went down this frame
            const bool vertical = d < 2;
            if (vertical ? estH : estV) m_mute[d] = true;  // the other axis was there first: a roll, not a press
            else (vertical ? newV : newH) = true;
        }
        if (newV && newH)  // both from rest in the same frame: up / down wins
            for (int d = Left; d <= Right; ++d)
                if (held[d] && !m_was[d]) m_mute[d] = true;
        for (int d = 0; d < 4; ++d) m_was[d] = held[d], m_held[d] = held[d];
    }
    // Whether a direction (held, or a press this frame) reaches the menu.
    bool allowed(int d) const {
        if (d < 0 || d > 3) return true;
        if (m_mute[d]) return false;
        const int other = d < 2 ? 1 : 0;
        for (int o = other * 2; o < other * 2 + 2; ++o)
            if (m_held[o] && !m_mute[o]) return false;  // the other axis is the one in use
        return true;
    }
    void clear() {
        for (int d = 0; d < 4; ++d) m_was[d] = m_held[d] = m_mute[d] = false;
    }

private:
    bool m_was[4] = {}, m_held[4] = {}, m_mute[4] = {};
};

}  // namespace dpad
