// Body Shape: the body controls Kerosene holds, and when everything set is written once more (#415, #452).
//
// From pull request #421 by akarakalp, reworked for 0.15.5.
//
// Holding: every frame a control that isn't at the value you set is written again. One the game sets back again and again
// (kFights times within kWindow) is usually one its animation drives, and holding it makes the body twitch: it's left to
// the game. So is one it sets back now and then but all the time (kSome times over at least kSomeFor, and in one frame of
// kShare or more): at a low frame rate that never made kFights, and the neck went on twitching under the hair for a whole
// session (in game, 2026-12-29). While a save loads the game can write its own body for a while as well, and the controls then stayed the
// game's until a slider was moved. So after a load, and only then, a control left to the game gets a short trial (kTrial
// corrections) each time everything is written once more: an animated one twitches for a few frames, three times at most.
//
// Again: when that is. A value written while the character is still loading can be in the game's store without showing on
// the body, which is what #415 looks like (a slider moved and put back shows it; not proven in game). So 1, 4 and 10 s
// after a load, a character switch or a change of clothes has settled, each held value is moved a hair for one frame and
// put back, and the face, fit, bounce and standing height are bound to the skeleton afresh (bodyshape.cpp). A control left
// to the game isn't touched for a change of clothes.
//
// No game, no Windows: tests/body_hold_test.cpp.
#pragma once
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace bodyhold {

constexpr double kWindow = 3.0;  // s the corrections are counted over
constexpr int kFights = 45;      // corrections in it before a control is left to the game
constexpr int kSome = 8;         // or this many,
constexpr double kSomeFor = 2.0; // over at least this long,
constexpr int kShare = 12;       // in at least one frame of so many
constexpr int kTrial = 5;        // the same in a trial after a load
constexpr float kNudge = 0.02f;  // how far a value moves for one frame (a slider's step is 0.05)
constexpr float kSame = 1e-4f;

// Toward zero, so a value at its limit stays inside it.
inline float nudged(float v) { return v > 0.f ? v - kNudge : v + kNudge; }

struct Pass {
    std::vector<std::pair<uint32_t, float>> put;  // written this frame because the game had another value
    std::vector<uint32_t> left;                   // left to the game this frame
    size_t lost = 0;                              // how many of them weren't in a trial
};

class Held {
public:
    std::map<uint32_t, float> written;  // what Kerosene has on the body: each goes back to the character's own at the end

    // One frame. want: the values set. get(id, &v): 1 it has this value, 0 it has none, -1 this body has no such control.
    // set(id, v): written? own(id, &v): the character's own value, false when it isn't known.
    template <class Get, class Set, class Own>
    Pass frame(const std::map<uint32_t, float>& want, double now, Get get, Set set, Own own) {
        Pass r;
        // a control we wrote that is back at its start: the character's own value goes back once, then it's the game's
        for (auto it = written.begin(); it != written.end();) {
            if (want.count(it->first)) { ++it; continue; }
            float v = 0;
            if (own(it->first, &v)) set(it->first, v);
            m_nudged.erase(it->first);
            it = written.erase(it);
        }
        for (const auto& w : want) {
            float v = 0;
            const int has = get(w.first, &v);
            if (has < 0) continue;
            if (m_nudged.erase(w.first)) {  // moved last frame: its value now (not a fight with the game)
                set(w.first, w.second);
                continue;
            }
            Control& c = m_controls[w.first];
            if (c.left) continue;
            ++c.frames;
            if (has && std::fabs(v - w.second) <= kSame) {
                // noted as written, also one that was at its value by itself: Reset Body and Unload put it back too
                if (m_again && set(w.first, nudged(w.second))) written[w.first] = w.second, m_nudged.insert(w.first);
                continue;
            }
            if (now - c.since > kWindow) {
                c.trial = c.trial && !c.fights;  // a window held in: as any other from here
                c.fights = 0;
                c.frames = 1;
                c.since = now;
            }
            ++c.fights;
            const bool now_and_then = c.fights >= kSome && now - c.since >= kSomeFor && c.fights * kShare >= c.frames;
            if (c.fights > (c.trial ? kTrial : kFights) || now_and_then) {
                c.left = true;
                r.left.push_back(w.first);
                if (!c.trial) ++r.lost;
                continue;
            }
            if (set(w.first, w.second)) {
                written[w.first] = w.second;
                r.put.push_back(w);
            }
        }
        m_again = false;
        return r;
    }
    // Everything held is written once more in the next frame; after a load, what was left to the game is tried again.
    void again(bool load) {
        m_again = true;
        if (!load || m_others) return;
        for (auto& c : m_controls)
            if (c.second.left) c.second = Control{}, c.second.trial = true;
    }
    // Another mod sets this body: all of it left to that one, with no trials.
    void leave(const std::map<uint32_t, float>& want) {
        for (const auto& w : want) m_controls[w.first].left = true;
        m_others = true;
    }
    // A slider moved: every control from the start.
    void fresh() { m_controls.clear(), m_others = false; }
    // Another ped or character.
    void clear() { *this = Held{}; }

private:
    struct Control {
        int fights = 0, frames = 0;  // corrections, and frames looked at, since `since`
        double since = -1e9;
        bool left = false, trial = false;
    };
    std::map<uint32_t, Control> m_controls;
    std::set<uint32_t> m_nudged;  // moved a hair in the last frame: back in this one
    bool m_again = false, m_others = false;
};

constexpr double kLookEvery = 0.5;                  // s between two looks at the game
constexpr double kAgainAfter[] = {1.0, 4.0, 10.0};  // s after the last change
constexpr int kAgains = int(sizeof kAgainAfter / sizeof *kAgainAfter);

class Again {
public:
    // Time to look at the game (due() next)?
    bool look(double now) const { return now >= m_next; }
    // unsettled: a fade or a character switch; body: what the ped is made of (its store, skeleton and pieces), as one
    // number. True when everything should be written again now.
    bool due(double now, bool unsettled, uint64_t body) {
        m_next = now + kLookEvery;
        if (unsettled || !m_seen || body != m_body) {
            if (unsettled || !m_seen) m_load = true;
            else if (m_done >= kAgains) m_load = false;  // settled before: a change of clothes
            m_seen = true;
            m_body = body;
            m_since = now;
            m_done = 0;
            return false;
        }
        if (m_done >= kAgains || now - m_since < kAgainAfter[m_done]) return false;
        ++m_done;
        return true;
    }
    bool load() const { return m_load; }  // it's for a load or a character switch, not only other clothes
    void reset() { *this = Again{}; }     // another ped or character

private:
    double m_next = 0, m_since = 0;
    uint64_t m_body = 0;
    int m_done = 0;
    bool m_seen = false, m_load = true;
};

}  // namespace bodyhold
