// Stand Straight When Taller: one lift for the body and for everything worked out from its frames (0.15.5).
//
// A taller body is lifted as it's posed (bodyshape.cpp, hipPose). Hair, lashes and cloth are worked out from copies of the
// frame it's posed from, so those copies carry the lift as well. The order in the game, read from the recorder of a session
// in game (2026-12-29, every frame of seven minutes): the stored state is copied into a working frame (the input), the
// movement is worked out in it, it's copied twice (back into the state, and out for the hair), and only then the skeleton is
// posed from it.
//
// So the copies are made before the lift of this pass is worked out. They used to get the last pass's, and the body the new
// one: the same while standing still, up to 3 mm apart in every frame while moving, up and down with each step, and the hair
// went in and out of the scalp. Now the body is posed with exactly the lift its copies were given, and the lift worked out
// from its pose is the next pass's.
//
// Also: a working frame was known only once the skeleton had been posed from it, so the first copies of each new one went
// without a lift (one frame of hair 2 cm down, at most new kinds of movement). A copy of the state into a frame not seen
// before is the input of the coming pass: that frame counts as a working one at once, and is forgotten if nothing is posed
// from it. Which frame is the state is learned at the first pose.
//
// No game, no Windows, and no locks (the caller has one): tests/hair_lift_test.cpp.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace hairlift {

constexpr float kLeast = 0.002f, kMost = 0.5f;  // metres: less isn't worth it, more isn't a body
constexpr float kRate = 0.003f;                 // metres the lift may change per pass
constexpr int kFrames = 64;

inline float applied(float lift) { return std::isfinite(lift) && lift >= kLeast && lift <= kMost ? lift : 0.f; }
// The next pass's lift on the way to the one this pose asks for: no judder within a stride.
inline float next(float now, float want) {
    if (!std::isfinite(want)) return 0.f;
    return applied(now + std::min(kRate, std::max(-kRate, want - now)));
}

enum class Copy { Input, Given, Had, None, Other };  // what a copy was: into the input, lifted now, of a lifted frame, not lifted, not the body's

class Book {
public:
    // A copy the game has just made of the player's frame: from (its root at zf) to to (its root at zt). *put: the height to
    // write to the copy's root, unless it's the same.
    Copy copy(uintptr_t from, uintptr_t to, float zf, float zt, float* put) {
        *put = zt;
        const bool plain = same(zf, zt);
        const bool input = work(to) || (from == m_state && m_state && !work(from));
        if (input) {  // the input never carries the lift (that sank the body into the ground): out of it, when the state holds ours
            if (!work(to)) m_guess = to, m_guessAt = m_pass;
            m_state = from;
            const float had = plain ? get(m_lifted, from, zf) : 0.f;
            if (had > 0) *put = zt - had;
            set(m_lifted, to, *put, 0);
            return Copy::Input;
        }
        if (!work(from)) {
            m_other[m_others++ % kOthers] = {from, to};
            return Copy::Other;
        }
        if (const float had = plain ? get(m_lifted, from, zf) : 0.f; had > 0) {
            set(m_lifted, to, zt, had);
            return Copy::Had;
        }
        // Every copy of one frame gets the same, and the body will as well.
        float lift = 0;
        const Entry* g = at(m_given, from, zf);
        if (g && !g->posed) lift = g->lift;
        else set(m_given, from, zf, lift = applied(m_now));  // (posed since: the movement of a new pass, at the same height)
        if (!std::isfinite(zt)) lift = 0;
        *put = zt + lift;
        set(m_lifted, to, *put, lift);
        return lift > 0 ? Copy::Given : Copy::None;
    }
    struct Pose {
        float pre = 0;       // the frame holds this much of a lift already
        float lift = 0;      // the lift to pose with
        bool copied = false; // its copies were given one (or none, all the same)
    };
    // The skeleton has been posed from frame (its root at z).
    Pose pose(uintptr_t frame, float z) {
        ++m_pass;
        for (Pair& o : m_other)  // the first pass: what was copied into the frame is the state
            if (o.to == frame && o.from) m_state = o.from, o = Pair{};
        note(frame);
        Pose p;
        if (const float had = get(m_lifted, frame, z); had > 0) {
            p.pre = p.lift = had, p.copied = true;
            return p;
        }
        Entry* g = at(m_given, frame, z);
        p.copied = g != nullptr;
        p.lift = g ? g->lift : applied(m_now);
        if (g) g->posed = true;
        return p;
    }
    void lifted(uintptr_t frame, float z, float lift) { set(m_lifted, frame, z, lift); }  // the lift was written into the frame
    float now() const { return m_now; }        // the lift the next copies are given
    void now(float lift) { m_now = lift; }
    void clear() { *this = Book{}; }

private:
    struct Entry { uintptr_t f = 0; float z = 0, lift = 0; bool posed = false; uint32_t used = 0; };
    struct Table { Entry e[kFrames]; uint32_t uses = 0; };
    struct Pair { uintptr_t from = 0, to = 0; };
    static constexpr uint32_t kOthers = 8;
    static bool same(float a, float b) { return std::memcmp(&a, &b, 4) == 0; }
    static Entry* at(Table& t, uintptr_t f, float z) {  // null at another height: the game has written the frame since
        for (Entry& e : t.e)
            if (e.f == f && f) return same(e.z, z) ? &e : nullptr;
        return nullptr;
    }
    static float get(Table& t, uintptr_t f, float z) {
        const Entry* e = at(t, f, z);
        return e ? e->lift : 0.f;
    }
    static void set(Table& t, uintptr_t f, float z, float lift) {  // no room: the one not written for longest goes
        Entry* to = &t.e[0];
        for (Entry& e : t.e) {
            if (e.f == f) { to = &e; break; }
            if (t.uses - e.used > t.uses - to->used) to = &e;
        }
        *to = {f, z, lift, false, ++t.uses};
    }
    bool work(uintptr_t f) const {
        if (!f) return false;
        for (int i = 0; i < m_works; ++i)
            if (m_work[i] == f) return true;
        return f == m_guess && m_pass - m_guessAt <= 1;
    }
    void note(uintptr_t f) {  // no room: the one not seen for longest goes
        int at = -1;
        for (int i = 0; i < m_works && at < 0; ++i)
            if (m_work[i] == f) at = i;
        if (at < 0 && m_works < kFrames) at = m_works++;
        if (at < 0) {
            at = 0;
            for (int i = 1; i < kFrames; ++i)
                if (m_pass - m_seen[i] > m_pass - m_seen[at]) at = i;
        }
        m_work[at] = f, m_seen[at] = m_pass;
    }
    Pair m_other[kOthers];
    uint32_t m_others = 0;
    Table m_lifted, m_given;  // the frames that hold a lift; what the copies of each working frame were given
    uintptr_t m_work[kFrames] = {}, m_state = 0, m_guess = 0;
    uint32_t m_seen[kFrames] = {}, m_pass = 0, m_guessAt = 0;
    int m_works = 0;
    float m_now = 0;
};

}  // namespace hairlift
