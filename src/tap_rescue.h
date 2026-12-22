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
    uint32_t gen = 0;    // a pad press's number from Debounce (#386); 0 for a key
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

// Pad buttons as the pad thread samples them (#386). A pad's contacts chatter and a d-pad rocks under the thumb: a
// button can read up for a few milliseconds in the middle of a press, or down again just after it. The pad thread reads
// every 4 ms, and in 0.14.2 each of those blips was a tap of its own that ViceHook's once-a-frame read never showed the
// menu, so Rescue gave it as a second press: A twice into a submenu, a row skipped ("a 0 ms tap of key 0xCC"). Here a
// press counts once the button has read down on kDownSamples samples in a row, and a release once it has read up on
// kUpSamples samples in a row for at least kUpMs; a blip in between belongs to the press. The tap runs from the first down
// to the first up of the release, on the clock Rescue compares (GetTickCount's). Each press gets a number (gen), so the
// menu can tell which press ViceHook showed it whatever the clocks say (GenSet).
// 12 ms: a contact's chatter is a few milliseconds, and the gap between two quick taps (#335's) is 40 or more. The thread
// sleeps 4 ms, but under Windows' default timer resolution that is about 16, so two samples up are already 16 ms apart.
constexpr int kDownSamples = 2;
constexpr int kUpSamples = 2;
constexpr uint32_t kUpMs = 12;

class Debounce {
public:
    // One sample of a key: down or not, at tick (GetTickCount, for the tap) and fine (a clock in whole milliseconds, for
    // kUpMs: GetTickCount moves in steps of 10 to 16 ms). True, with the finished tap in *out, when a release counts.
    bool sample(int key, bool down, uint32_t tick, uint32_t fine, Tap* out) {
        if (key <= 0 || key >= 256) return false;
        K& k = m_k[key];
        if (down) {
            k.upRun = 0;
            if (k.pressed) return false;
            // A press gets its number at its first sample down, so a read of ViceHook's that came before the press
            // counted still names it; a blip that never counts just leaves its number unused.
            if (k.downRun++ == 0) k.downAt = tick, ++k.gen;
            if (k.downRun >= kDownSamples) k.pressed = true;
            return false;
        }
        k.downRun = 0;
        if (!k.pressed) return false;
        if (k.upRun++ == 0) k.upAt = tick, k.upFine = fine;
        if (k.upRun < kUpSamples || uint32_t(fine - k.upFine) < kUpMs) return false;
        k.pressed = false;
        k.upRun = 0;
        k.lastUpFine = k.upFine;
        *out = Tap{key, k.downAt, k.upAt, k.gen};
        return true;
    }
    // The number of the key's press now (counted or not yet) or its last one (0: none yet).
    uint32_t gen(int key) const { return key > 0 && key < 256 ? m_k[key].gen : 0; }
    bool pressed(int key) const { return key > 0 && key < 256 && m_k[key].pressed; }
    // Down now: a press counted, or its first samples (and a press's chatter, which is still the press).
    bool down(int key) const { return key > 0 && key < 256 && (m_k[key].pressed || m_k[key].downRun > 0); }
    // When the last release began (the fine clock).
    uint32_t lastUp(int key) const { return key > 0 && key < 256 ? m_k[key].lastUpFine : 0; }

private:
    struct K {
        bool pressed = false;
        int downRun = 0, upRun = 0;
        uint32_t downAt = 0, upAt = 0, upFine = 0, lastUpFine = 0, gen = 0;
    };
    K m_k[256];
};

// Which of the pad thread's presses a press ViceHook showed the menu is (#386), from what the thread says as the menu
// takes it: the press down now; else the one let go of in the last kStaleMs, unless ViceHook showed that one already
// (the menu's frame ran late, and ViceHook had read the button before the release); else the next one (ViceHook read the
// button down before the thread's next sample did). Only for a new press from ViceHook (its down edge): a button
// ViceHook shows held through two quick taps is one press to the menu, and the second tap is still added.
constexpr uint32_t kStaleMs = 200;
inline uint32_t shownPress(uint32_t gen, bool down, uint32_t sinceUpMs, bool genShown) {
    if (down) return gen;
    if (gen && !genShown && sinceUpMs <= kStaleMs) return gen;
    return gen + 1;
}

// The press numbers (Debounce's gen) of one key that ViceHook showed the menu: the last 32.
class GenSet {
public:
    void mark(uint32_t g) {
        if (!g) return;
        if (g > m_top) {
            const uint32_t shift = g - m_top;
            m_mask = shift >= 32 ? 0 : m_mask << shift;
            m_top = g;
        }
        if (m_top - g < 32) m_mask |= 1u << (m_top - g);
    }
    bool has(uint32_t g) const { return g && g <= m_top && m_top - g < 32 && ((m_mask >> (m_top - g)) & 1u); }

private:
    uint32_t m_top = 0, m_mask = 0;
};

}  // namespace taps
