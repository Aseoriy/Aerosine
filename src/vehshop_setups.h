// Mod Shop setups (0.15.5, #363): what a setup is, and what one did to a car. Logic only, no game: for vehshop.cpp and
// tests/vehshop_setups_test.cpp.
//
// The game's shop lists two kinds of items. A part goes in its slot and stays there. A setup (every set of tires, the entries
// of Race Prep, Pro Builds, Factory Paint...) is never on a car itself: the game's add takes it apart and fits its parts, 13 to
// 93 of them for a whole look, each in its own slot, so the setup's own slot stays empty.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace setups {

// What the game's item data says about an item.
struct Item {
    uint32_t slot = 0;
    bool setup = false;
    std::vector<uint32_t> parts;                         // a setup's, in the data's order (a part may be a setup itself)
    std::vector<std::pair<uint32_t, uint32_t>> related;  // a part's (kind, item or slot): the kinds below
};
constexpr uint32_t kBrings = 0;        // this item comes with it
constexpr uint32_t kLeavesOut = 2;     // nothing goes in this slot with it
constexpr uint32_t kBringsIfFree = 5;  // this item comes with it unless its slot has another part

struct Part { uint32_t slot = 0, item = 0; };
using Slots = std::map<uint32_t, uint32_t>;  // slot -> the part in it (no entry, or 0: empty)

inline uint32_t at(const Slots& s, uint32_t slot) {
    const auto it = s.find(slot);
    return it == s.end() ? 0 : it->second;
}
inline void set(Slots* s, uint32_t slot, uint32_t item) {
    if (item) (*s)[slot] = item;
    else s->erase(slot);
}

// ---- how the game takes one apart ---------------------------------------------------------------------------------------
// The game's walk: a setup's parts from the last to the first, a setup inside it taken apart in its place; what
// a part brings along comes before the part. An item the game has no data for is passed over. *depends: a part comes along
// only if its slot is free, so the list isn't the same on every car.
struct Walk {
    std::vector<Part> parts;
    std::vector<uint32_t> leftOut;
    bool depends = false;
};
template <class Find, class On>  // find(item) -> const Item* (null: no data), on(slot) -> the part there (0: none)
void walk(uint32_t item, const Find& find, const On& on, int depth, Walk* w) {
    const Item* it = find(item);
    if (!it || depth > 16 || w->parts.size() >= 2048) return;
    if (it->setup) {
        for (size_t i = it->parts.size(); i-- > 0;) walk(it->parts[i], find, on, depth + 1, w);
        return;
    }
    for (const auto& r : it->related) {
        if (r.first == kLeavesOut) {
            w->leftOut.push_back(r.second);
            continue;
        }
        if (r.first != kBrings && r.first != kBringsIfFree) continue;
        const Item* other = find(r.second);
        if (!other) continue;
        if (r.first == kBringsIfFree) {
            w->depends = true;
            const uint32_t there = on(other->slot);
            if (there && there != r.second) continue;
        }
        walk(r.second, find, on, depth + 1, w);
    }
    w->parts.push_back({it->slot, item});
}

// The parts the game puts on for an item, given what's on the car: one a slot, the first the walk meets.
template <class Find, class On>
std::vector<Part> apartOn(uint32_t item, const Find& find, const On& on, bool* depends = nullptr) {
    Walk w;
    walk(item, find, on, 0, &w);
    if (depends) *depends = w.depends;
    std::vector<Part> out;
    std::vector<uint32_t>& taken = w.leftOut;
    for (const Part& p : w.parts) {
        if (std::find(taken.begin(), taken.end(), p.slot) != taken.end()) continue;
        taken.push_back(p.slot);
        out.push_back(p);
    }
    return out;
}
template <class Find>
std::vector<Part> apart(uint32_t item, const Find& find, const Slots& on, bool* depends = nullptr) {
    return apartOn(item, find, [&on](uint32_t slot) { return at(on, slot); }, depends);
}

inline int countOn(const std::vector<Part>& parts, const Slots& on) {
    int n = 0;
    for (const Part& p : parts) n += at(on, p.slot) == p.item ? 1 : 0;
    return n;
}
inline bool allOn(const std::vector<Part>& parts, const Slots& on) {
    return !parts.empty() && countOn(parts, on) == int(parts.size());
}

// ---- what one did to a car ----------------------------------------------------------------------------------------------
// Each slot's part before and after. A car has one layer per setup slot (a Race Prep, a set of tires...), in the order they
// went on; a later one may lie on top of an earlier one.
struct Change { uint32_t was = 0, now = 0; };
struct Layer {
    uint32_t slot = 0, item = 0;
    std::map<uint32_t, Change> changed;
};
using Layers = std::vector<Layer>;

inline const Layer* layerOf(const Layers& layers, uint32_t slot) {
    for (const Layer& l : layers)
        if (l.slot == slot) return &l;
    return nullptr;
}

// Takes a slot's layer off: the parts to put back, slot by slot (0: empty it), those the car had anyway included (they can
// leave with the setup's parts). Only slots that still hold what the setup put there: a part picked since then stays. Where a
// later setup lies on top, its part stays too, and that setup remembers what was under this one instead.
inline Slots takeOff(Layers* layers, uint32_t slot, const Slots& on) {
    Slots back;
    auto it = std::find_if(layers->begin(), layers->end(), [slot](const Layer& l) { return l.slot == slot; });
    if (it == layers->end()) return back;
    const Layer off = *it;
    it = layers->erase(it);  // the ones from here on went on later
    for (const auto& c : off.changed) {
        const uint32_t s = c.first;
        const auto over = std::find_if(it, layers->end(), [s](const Layer& l) { return l.changed.count(s) > 0; });
        if (over != layers->end()) {
            Change& o = over->changed[s];
            if (o.was == c.second.now) o.was = c.second.was;
        } else if (at(on, s) == c.second.now) {
            back[s] = c.second.was;
        }
    }
    return back;
}

// The car as it is once `back` is put back.
inline Slots with(Slots on, const Slots& back) {
    for (const auto& b : back) set(&on, b.first, b.second);
    return on;
}

// The slots that don't hold what they should: slot -> what belongs there (0: nothing).
inline Slots wrong(const Slots& want, const Slots& on) {
    Slots out;
    for (const auto& w : want)
        if (at(on, w.first) != w.second) out[w.first] = w.second;
    return out;
}

// What came with a part (a truck bed's lamp) doesn't go back without it: the game takes the two off together. `off` is the
// layer coming off, `parts` what goes on instead of it, `under` the car without the two. A later setup that holds the truck
// bed's slot (the layers from `later` on) remembers the lamp with it.
template <class Find>
void dropOrphans(const Layer& off, const Find& find, const Slots& on, const std::vector<Part>& parts, const Slots& under,
                 Slots* back, Layers* layers = nullptr, size_t later = 0) {
    std::vector<Part> owners;  // what was there before the earlier setup, and what the new one replaces
    for (const auto& c : off.changed) owners.push_back({c.first, c.second.was});
    for (const Part& p : parts) owners.push_back({p.slot, at(under, p.slot)});
    for (bool again = true; again;) {
        again = false;
        Slots then = with(on, *back);
        for (const Part& p : parts) set(&then, p.slot, p.item);
        for (const Part& c : owners) {
            const Item* owner = c.item && at(then, c.slot) != c.item ? find(c.item) : nullptr;
            if (!owner) continue;
            for (const auto& r : owner->related) {
                const Item* other = r.first == kBrings || r.first == kBringsIfFree ? find(r.second) : nullptr;
                const auto b = other ? back->find(other->slot) : back->end();
                if (b == back->end() || b->second != r.second) continue;
                b->second = 0;
                again = true;
                for (size_t i = later; layers && i < layers->size(); ++i) {
                    if (!(*layers)[i].changed.count(c.slot)) continue;
                    (*layers)[i].changed.insert({other->slot, {r.second, 0}});
                    break;
                }
            }
        }
    }
}

// ---- one going on, or coming off ----------------------------------------------------------------------------------------
struct Plan {
    Layers layers;            // the car's layers once it's done
    std::vector<Part> parts;  // its parts; coming off: the parts that go back (0: the slot is emptied)
    Slots back;               // to put back first: parts of the slot's earlier setup in slots the new one leaves alone
    Slots want;               // what the slots should hold then; coming off: every slot, so that nothing else goes along
    Slots under;              // the car without the slot's earlier setup
    bool off = false;
};
// The setup `item` of `slot` on a car that has `on`; item 0, or a setup without parts (the plain choice of its slot): the
// slot's earlier setup comes off.
template <class Find>
Plan plan(const Layers& layers, uint32_t slot, uint32_t item, const Find& find, const Slots& on) {
    Plan p;
    p.layers = layers;
    const Layer* l0 = layerOf(layers, slot);
    const Layer earlier = l0 ? *l0 : Layer{};
    p.back = takeOff(&p.layers, slot, on);
    dropOrphans(earlier, find, on, {}, {}, &p.back, &p.layers, l0 ? size_t(l0 - layers.data()) : 0);
    p.under = with(on, p.back);
    if (item) p.parts = apart(item, find, p.under);
    p.off = p.parts.empty();
    if (p.off) {
        p.want = p.under;
        for (const auto& b : p.back) {
            p.want[b.first] = b.second;  // the emptied ones too
            if (at(on, b.first) != b.second) p.parts.push_back({b.first, b.second});
        }
        return p;
    }
    Layer l;
    l.slot = slot;
    l.item = item;
    for (const Part& x : p.parts) {
        l.changed[x.slot] = {at(p.under, x.slot), x.item};
        p.back.erase(x.slot);  // it goes straight to the new one's part
    }
    dropOrphans(earlier, find, on, p.parts, p.under, &p.back);
    p.layers.push_back(l);
    p.want = p.back;
    for (const Part& x : p.parts) p.want[x.slot] = x.item;
    return p;
}
// Every slot of `stock` as it was, all setups off.
inline Plan restore(const Slots& stock, const Slots& on) {
    Plan p;
    p.off = true;
    p.back = wrong(stock, on);
    p.under = with(on, p.back);
    for (const auto& b : p.back) p.parts.push_back({b.first, b.second});
    p.want = p.under;
    for (const auto& b : p.back) p.want[b.first] = b.second;
    return p;
}

// The car as the game has it: the parts on it, and its two queues, which it goes through at its next update.
struct Car {
    Slots fitted;
    std::vector<Part> behind;  // a second part in a slot
    std::vector<Part> adding;
    std::vector<uint32_t> leaving;
    bool idle() const { return adding.empty() && leaving.empty(); }
    Slots soon() const {
        Slots s = fitted;
        for (auto it = s.begin(); it != s.end();)
            it = std::find(leaving.begin(), leaving.end(), it->second) != leaving.end() ? s.erase(it) : std::next(it);
        for (const Part& p : adding) s[p.slot] = p.item;
        return s;
    }
};
// What's left to ask the game for: slot -> the part to put on, that one alone (0: what's in the slot comes off). A slot whose
// next part is already waiting is left for the next look: the game would put both on.
inline Slots steps(const Slots& want, const Car& car) {
    Slots out = wrong(want, car.soon());
    for (const Part& p : car.adding) out.erase(p.slot);
    return out;
}
// Two parts in one slot (the game fits both when they're asked for within one update): the ones that don't belong there.
inline std::vector<uint32_t> doubles(const Slots& want, const Car& car) {
    std::vector<uint32_t> out;
    for (const Part& p : car.behind) {
        const auto w = want.find(p.slot);
        if (w != want.end()) out.push_back(p.item == w->second ? at(car.fitted, p.slot) : p.item);
    }
    return out;
}

// What else changed when a setup went on (a bumper that leaves takes its bracket along): part of what it did.
// Returns those slots with what was in them.
inline Slots note(Layers* layers, uint32_t slot, const Slots& under, const Slots& after) {
    Slots was;
    Layer* l = nullptr;
    for (Layer& x : *layers)
        if (x.slot == slot) l = &x;
    if (!l) return was;
    auto see = [&](uint32_t s) {
        const uint32_t a = at(under, s), b = at(after, s);
        if (a == b || l->changed.count(s)) return;
        l->changed[s] = {a, b};
        was[s] = a;
    };
    for (const auto& u : under) see(u.first);
    for (const auto& a : after) see(a.first);
    return was;
}

}  // namespace setups
