// 0.15.0: turning a Kerosene camera with the mouse where the layer doesn't (the Spooner, the Detached Freecam). Vodka with
// NativeAim = 0 gives the game the mouse as the right stick, and those cameras keep the sticks from the game, so the
// mouse did nothing. The cursor's own steps from a resting place are read instead, and it's put back there each frame.
// Where the game's camera does turn with the mouse the cameras follow that, as before, and these steps aren't used.
// Tested by tests/mouse_turn_test.cpp.
#pragma once
#include <cmath>
#include <cstdlib>

namespace mouseturn {
struct Step {
    bool putBack = false;     // put the cursor back to its resting place
    float dx = 0.f, dy = 0.f; // pixels to turn by
};
class Turn {
public:
    // One frame. X, Y: the cursor. GAME: how far the game's own camera turned since the last frame, in radians.
    Step frame(bool on, long x, long y, float game) {
        if (!on) {
            m_on = m_games = false;
            m_still = 0;
            return {};
        }
        if (!m_on) {  // the first frame: wherever the cursor was isn't a movement
            m_on = true;
            return {true, 0.f, 0.f};
        }
        const long dx = x - m_x, dy = y - m_y;
        if (!dx && !dy) return {};
        const bool turned = std::fabs(game) > 0.002f;
        if (turned) m_games = true, m_still = 0;
        else if (m_games && std::labs(dx) + std::labs(dy) >= 8 && ++m_still >= 10) m_games = false;  // it stopped doing so
        if (m_games) return {true, 0.f, 0.f};
        return {true, float(dx), float(dy)};
    }
    void rests(long x, long y) { m_x = x, m_y = y; }  // where the cursor is after it was put back
    bool games() const { return m_games; }

private:
    bool m_on = false, m_games = false;
    int m_still = 0;
    long m_x = 0, m_y = 0;
};
}  // namespace mouseturn
