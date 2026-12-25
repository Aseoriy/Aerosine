// 0.15.0: whose a left click in Spooner Mode is (spooner.cpp). larp and Vodka hold the mouse by clipping the cursor. After
// Alt+Tab they take it back on the next left click in the window, so that one click is theirs. Before, every click was
// theirs for as long as the cursor wasn't clipped: when the layer let go of it for another reason, and a click didn't
// bring it back, the Spooner never got a click again. Now it's one click each time the game comes back to the front.
// Tested by tests/click_claim_test.cpp.
#pragma once

namespace clicks {
class Claim {
public:
    // A left press in Spooner Mode; HELD: the layer has the mouse. True: the layer's. False: the Spooner's.
    bool layers(bool held) {
        if (held || m_given) return false;
        m_given = true;
        return true;
    }
    void focusLost() { m_given = false; }
    bool given() const { return m_given; }

private:
    bool m_given = false;  // the layer had its click since the game came to the front
};
}  // namespace clicks
