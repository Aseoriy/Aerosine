// Menu input (0.14.2, #335): presses that fall between two of ViceHook's key checks.
//
// ViceHook reads the keyboard and the pads once per script frame and hands plugins each change it finds. Plugins run
// on the game's script thread, which on many PCs runs 12 to 40 times a second (ViceHook.log's "script ticks" lines:
// 12.5 to 14.1 in #335's log, 28 to 39 in another), so a tap that goes down and up between two of those reads never
// reaches the menu: "sometimes requires a double press". Kerosene also sees every key from the game window's own
// messages (each press and release, with the time Windows took it) and Xbox pads from XInput on a thread of its own.
// Rescue takes those taps, each finished (down, then up), and gives the menu the ones ViceHook never showed it: a tap
// is shown when ViceHook gave a press of that key from just before it went down to just after it came up. Each press
// ViceHook gave answers one tap at most, so a double tap with one press seen gives one more, never two.
//
// Times are milliseconds on one clock (GetTickCount's: GetMessageTime, and the handler's GetTickCount), compared as
// unsigned differences so the 49-day wrap doesn't matter. No game, no Windows: tests/tap_rescue_test.cpp.
#pragma once
#include <cstdint>
#include <vector>

namespace taps {

struct Tap {
    int key = 0;         // virtual-key code (VK_GAMEPAD_* for pad buttons)
    uint32_t down = 0;   // when it went down
    uint32_t up = 0;     // when it came up
};

// GetTickCount moves in steps of 10 to 16 ms, and ViceHook's read of a key and the message's time come from two
// places: a press seen this close to the tap's ends is the same press.
constexpr uint32_t kSlackMs = 32;
// How long a seen press is kept for a tap still on its way (the game takes its window's messages once a frame).
constexpr uint32_t kKeepMs = 3000;
// ViceHook reads the keys at the start of a script frame, before the plugins run: a frame of the menu's that began this
// long after a tap went down, and no later than it came up, had ViceHook's read inside the tap (other plugins and
// Kerosene's own first steps run between the two).
constexpr uint32_t kReadBeforeMs = 40;

// t is in [from, to], allowing for the wrap.
inline bool within(uint32_t t, uint32_t from, uint32_t to) { return uint32_t(t - from) <= uint32_t(to - from); }

class Rescue {
public:
    // A press ViceHook gave the menu (the keyboard handler or the pad poll), at time t.
    void seen(int key, uint32_t t) {
        if (m_seen.size() >= 512) m_seen.erase(m_seen.begin());
        m_seen.push_back({key, t});
    }
    // The start of one of the menu's frames (each frame, before missed()).
    void frame(uint32_t t) {
        if (m_frames.size() >= 64) m_frames.erase(m_frames.begin());
        m_frames.push_back(t);
    }
    // True when no press ViceHook gave matches the tap: the menu should get it. A matching press is used up. Never for a
    // tap that had one of ViceHook's reads inside it (a frame from kReadBeforeMs after it went down to when it came
    // up): ViceHook saw that one, whatever the clocks say, so a tap is never counted twice.
    bool missed(const Tap& tap) {
        for (uint32_t f : m_frames)
            if (tap.up - tap.down >= kReadBeforeMs && within(f, tap.down + kReadBeforeMs, tap.up)) {
                consume(tap);
                return false;
            }
        return !consume(tap);
    }
    // Drops the presses older than kKeepMs (call once a frame).
    void prune(uint32_t now) {
        size_t keep = 0;
        for (const Seen& s : m_seen)
            if (uint32_t(now - s.t) <= kKeepMs) m_seen[keep++] = s;
        m_seen.resize(keep);
        keep = 0;
        for (uint32_t f : m_frames)
            if (uint32_t(now - f) <= kKeepMs) m_frames[keep++] = f;
        m_frames.resize(keep);
    }
    size_t seenCount() const { return m_seen.size(); }

private:
    // Uses up a press ViceHook gave that matches the tap; false when there is none.
    bool consume(const Tap& tap) {
        const uint32_t from = tap.down - kSlackMs, to = tap.up + kSlackMs;
        for (size_t i = 0; i < m_seen.size(); ++i) {
            if (m_seen[i].key != tap.key || !within(m_seen[i].t, from, to)) continue;
            m_seen.erase(m_seen.begin() + long(i));
            return true;
        }
        return false;
    }
    struct Seen { int key; uint32_t t; };
    std::vector<Seen> m_seen;
    std::vector<uint32_t> m_frames;
};

// One key's (or pad button's) state as its events come in, from more than one source (a window's key messages and its
// raw input both): the first down is the press, every down after it a repeat until an up. A tap when it comes up.
class Edges {
public:
    // A key went down at t; true for a new press (not a repeat).
    bool down(int key, uint32_t t) {
        if (key <= 0 || key >= 256 || m_down[key]) return false;
        m_down[key] = true;
        m_at[key] = t;
        return true;
    }
    // A key came up at t; true (and the tap in *out) when it was down.
    bool up(int key, uint32_t t, Tap* out) {
        if (key <= 0 || key >= 256 || !m_down[key]) return false;
        m_down[key] = false;
        *out = Tap{key, m_at[key], t};
        return true;
    }
    bool isDown(int key) const { return key > 0 && key < 256 && m_down[key]; }
    void clear() {
        for (bool& d : m_down) d = false;
    }

private:
    bool m_down[256] = {};
    uint32_t m_at[256] = {};
};

}  // namespace taps
