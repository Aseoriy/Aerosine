// Kerosene - Tattoo Anywhere: what the shop menu's presses mean, which tattoos go and which stay (0.15.5). No game calls in here, so
// tests/tattoo_rules_test.cpp runs it as it is; here_tattoo_remove.cpp and here_tattoo.cpp ask it.
#pragma once
#include <algorithm>
#include <cstdint>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace tattoorules {
// Remove is a press on the tattoo under the cursor: not a button still down from before, and not one meant for the tile the cursor just left.
struct RemoveKey {
    bool held = true;
    uint32_t item = 0, want = 0;
    double since = 0, until = 0;
    // Every frame. yours: you wear what's under the cursor. busy: Kerosene is still at work there, the press waits for it a moment.
    bool press(bool down, uint32_t under, bool yours, bool allowed, bool busy, double now) {
        if (under != item) { item = under; since = now; want = 0; }
        if (down && !held && allowed && yours && under && now - since >= 0.15) { want = under; until = now + 3.0; }
        held = down;
        if (!want || busy) return false;
        const bool go = allowed && yours && now <= until;
        want = 0;
        return go;
    }
};

// A press on a tile. The page notes the item it was for (its mark) until the cursor moves; meanwhile the game buys it or puts an owned one on.
// One that's marked worn in the inventory but isn't on you gets the mark and nothing else.
struct Press {
    uint32_t item = 0, seen = 0;  // still waited for; the mark that was dealt with
    double since = 0, step = -1;
    bool ran = false, any = false;
    void start(uint32_t mark) { *this = {}; seen = mark; }  // another page: what is marked there was pressed before
    void done(uint32_t mark) { item = 0; seen = mark; }
    // Every frame; the item whose press didn't put it on you, once, or 0. buying / equipping: the game is at it. between: in the middle of
    // its two steps. worn(item): it's on you.
    template <typename Worn>
    uint32_t failed(uint32_t mark, bool buying, bool equipping, bool between, const Worn& worn, double now) {
        const bool runs = buying || equipping;
        if (mark && (mark != seen || (runs && !ran))) {
            item = seen = mark;
            since = now;
            step = -1;
            any = false;
        }
        if (!mark) seen = 0;
        ran = runs;
        if (!item) return 0;
        any = any || runs;
        if (worn(item)) { item = 0; return 0; }
        if (between) step = now;
        if (buying || (step >= 0 && now - step < 0.5) || now - since < (any ? 1.5 : 0.2)) return 0;
        const uint32_t out = item;
        item = 0;
        return out;
    }
    // The page takes no second press on a marked tile: with nothing on you and nothing going on the mark has to go.
    bool stuck(uint32_t mark, uint32_t under, bool worn) const { return mark && mark == under && !item && !ran && !worn; }
};

// The page takes no press at all on a tattoo that's yours but not on you (the game never has one: it deletes what it replaces). So the button
// is watched as well: a press the page hasn't taken a moment later is Kerosene's to do.
struct ApplyKey {
    struct Want { uint32_t item; double at; bool stale; };  // stale: that tile was marked before the press, the mark says nothing about it
    bool held = true;
    uint32_t item = 0, marked = 0;  // marked: the page's mark a frame ago
    double since = 0, at = -10;     // at: the last press
    std::vector<Want> wants;        // several tiles pressed one after the other: each goes on, in that order
    int late = 0;                   // presses given up: they waited too long
    // Every frame; an item to put on, once, or 0. can: what's under the cursor can be put on and isn't. running: the page is at something.
    uint32_t press(bool down, uint32_t under, bool can, bool allowed, uint32_t mark, bool running, bool busy, double now) {
        if (under != item) { item = under; since = now; }
        if (down && !held && allowed && can && under && now - since >= 0.1) {
            at = now;
            const bool there = std::any_of(wants.begin(), wants.end(), [under](const Want& w) { return w.item == under; });
            if (!there && wants.size() < 16) wants.push_back({under, now, marked == under && !running});
        }
        held = down;
        marked = mark;
        const auto gone = [&](const Want& w) {
            if (mark == w.item && (running || !w.stale)) return true;  // the page has it
            if (now - w.at <= 12.0) return false;
            ++late;
            return true;
        };
        wants.erase(std::remove_if(wants.begin(), wants.end(), gone), wants.end());
        if (wants.empty() || now - wants.front().at < 0.3 || running || busy) return 0;
        const uint32_t out = wants.front().item;
        wants.erase(wants.begin());
        return out;
    }
};

// What went on and came off you while the menu is open.
struct Watch {
    std::set<uint32_t> had, gone, half;  // half: went again before it was looked at
    std::set<uint32_t> brought;          // on you before the menu opened, not seen since: the first look can be by half as well (5 s)
    std::vector<uint32_t> fresh;  // in the order they came
    double settled = 0, goneAt = 0, since = 0;
    bool known = false;
    std::vector<uint32_t> doing;   // a job is putting these right: fresh, and gone
    std::set<uint32_t> doingGone;
    void see(const std::set<uint32_t>& on, double now) {
        if (!known) since = now;
        else if (now - since > 5.0) brought.clear();
        for (const uint32_t i : had)
            if (!on.count(i)) {
                gone.insert(i);
                goneAt = now;
                const auto it = std::find(fresh.begin(), fresh.end(), i);
                if (it != fresh.end()) { fresh.erase(it); half.insert(i); }
            }
        for (const uint32_t i : on) {
            // In the middle of a new look what is on you can be read by half: what comes back then isn't new, and nothing has to make room for it.
            const bool back = gone.erase(i) != 0 && half.erase(i) == 0;
            const bool came = brought.erase(i) != 0;
            if (!known || had.count(i) || back || came) continue;
            fresh.push_back(i);
            settled = now + 0.25;
        }
        had = on;
        known = true;
    }
    // Time to put things right: the new one is on, or something went and nothing came for it.
    bool due(bool running, bool between, double now) const {
        if (!fresh.empty()) return now >= settled;
        return !gone.empty() && !running && !between && now - goneAt >= 2.0;
    }
    void take() { doing = std::move(fresh); doingGone = std::move(gone); fresh.clear(); gone.clear(); }
    void done() { doing.clear(); doingGone.clear(); }
    // The menu closed. A job stops there wherever it was, and what it was at counts again: a new one lands beside the one it replaces else.
    void closed() {
        doing.erase(std::remove_if(doing.begin(), doing.end(), [this](uint32_t i) { return std::find(fresh.begin(), fresh.end(), i) != fresh.end(); }), doing.end());
        fresh.insert(fresh.begin(), doing.begin(), doing.end());
        gone.insert(doingGone.begin(), doingGone.end());
        done();
    }
    void ours(uint32_t item, bool on) {  // Kerosene did it: nothing to put right
        gone.erase(item);
        half.erase(item);
        brought.erase(item);
        fresh.erase(std::remove(fresh.begin(), fresh.end(), item), fresh.end());
        if (on) had.insert(item);
        else had.erase(item);
    }
};
// One that came onto you. Marked worn: the game put it on for you. One you took off that isn't marked came back with a look the game had kept,
// and goes again. Anything else (tried on, with no copy of you there) is left alone. shownOnYou: the menu shows its tiles on you yourself.
enum class Came { Leave, Keep, Off };
inline Came cameOn(bool on, bool owned, bool marked, bool tookOff, bool shownOnYou) {
    if (!on) return Came::Leave;
    if (owned && marked) return Came::Keep;
    return tookOff && !shownOnYou ? Came::Off : Came::Leave;
}
// One that went with a purchase comes back, unless you took it off or it can't be worn with one that's on.
// (Also one that isn't in the inventory, as from an outfit: the game deletes only what can't be worn with the new one.)
inline bool comesBack(bool on, bool tookOff, bool conflicts) { return !on && !tookOff && !conflicts; }
// And that once: what goes again after it was put back isn't worn with something on you, whatever the game's table says. Nor does one come back
// that went for a new one on the same part of you (more than two gone at a time isn't that: the game was in the middle of a new look).
inline bool giveBack(bool triedBefore, bool samePart, size_t gone) { return !triedBefore && !(samePart && gone <= 2); }
// Which were put back. One that then held for a while went with another purchase, and may come back again: three times a menu at most.
struct GaveBack {
    struct Times { int n = 0; double last = 0; };
    std::map<uint32_t, Times> given;
    void gave(uint32_t item, double now) { Times& t = given[item]; ++t.n; t.last = now; }
    bool tried(uint32_t item, double now) const {
        const auto it = given.find(item);
        return it != given.end() && (it->second.n >= 3 || now - it->second.last < 8.0);
    }
};
// What is on you can be read by half in the middle of a new look: something is gone when it's missing four times in a row, with the same others.
struct Missing {
    std::set<uint32_t> last;
    int same = 0;
    bool sure(const std::set<uint32_t>& missing, bool between) {
        if (between) { same = 0; return false; }
        same = same && missing == last ? same + 1 : 1;
        last = missing;
        return same >= 4;
    }
};
// One that went and doesn't come back is marked not worn. A piercing or a grill only with another one in its place: nobody asked for it else.
inline bool goesForGood(bool on, bool conflicts, bool tattoo) { return !on && (tattoo || conflicts); }

// The inventory's mark for worn is all a tile goes by: Applied with it, Owned without. 1 set it, -1 take it away, 0 it's right.
inline int markFor(bool on, bool owned, bool marked) { return !owned || on == marked ? 0 : on ? 1 : -1; }

// The menu's copy of you: what you took off, or lost to another one, is in the look it began with, and comes back with that look. The one
// under the cursor is being tried on, unless you took it off just now.
inline bool offCopy(uint32_t item, bool tookOff, bool youWear, uint32_t under, uint32_t justOff) {
    return item && tookOff && !youWear && (item != under || item == justOff);
}
// Something is tried on: then what the copy lacks may be off for it. The menu's own clothes, or what has to come off the copy, isn't that.
struct OnCopy { uint32_t item; bool cover, off; };
inline bool trying(const std::vector<OnCopy>& on, const std::set<uint32_t>& came, const std::set<uint32_t>& yours) {
    return std::any_of(on.begin(), on.end(), [&](const OnCopy& x) { return !x.cover && !x.off && came.count(x.item) && !yours.count(x.item); });
}

// The menu's clothes come off you between its steps, never in the middle of one, or two seconds later at the latest.
inline bool clothesOff(double since, bool between, double now) { return between ? now - since >= 2.0 : now - since >= 0.1; }

// Something that has to be done again and again if it doesn't hold: six times within 10 seconds, then a pause of 5. Also when it holds each time
// but only for a moment.
struct Tries {
    int n = 0;
    double next = 0, first = 0;
    bool over(double now) const { return now >= next && now - first > 10.0; }  // quiet for so long: the next time counts anew
    bool go(double now) {
        if (now < next) return false;
        if (n >= 6 || now - first > 10.0) n = 0;
        if (!n) first = now;
        next = now + (++n >= 6 ? 5.0 : 0.15);
        return true;
    }
    bool last() const { return n >= 6; }  // go() was true for the last time before the pause
};
}  // namespace tattoorules
