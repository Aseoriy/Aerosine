// Kerosene - the last safety net under the game's shop menus where you stand (failsafe.cpp, Shop): what counts as a broken look, how long it
// has to be broken, and what goes back on. No game here: tests/look_guard_test.cpp.
//
// The game dresses you in steps when you buy something. Out here one of them once went wrong: Lucia was left in a few clothes, without a
// head, a body, hair or tattoos, and that look went into the save. here_looks.cpp takes the cause away; this is for whatever else does it.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace lookguard {
struct Look {
    bool read = false;  // it could be read at all (mid-rebuild it can't)
    bool head = false, body = false;
    int own = 0;        // pieces that aren't clothes: body, hair, tattoos, make-up...
};
enum class Is { Unknown, Whole, Broken };
// good: how many pieces that aren't clothes the last whole look had (0: none kept). A menu sells one thing at a time, so less than half of
// them left is a look that fell apart, not a choice.
inline Is judge(const Look& l, int good) {
    if (!l.read) return Is::Unknown;
    if (!l.head || !l.body) return Is::Broken;
    return good >= 12 && l.own * 2 < good ? Is::Broken : Is::Whole;
}
// Broken for long enough: the steps between two looks aren't it. One frame that can't be read changes nothing.
struct Since {
    double at = -1;
    bool operator()(Is is, double now, double seconds) {
        if (is == Is::Whole) at = -1;
        else if (is == Is::Broken && at < 0) at = now;
        return is == Is::Broken && now - at >= seconds;
    }
};
// A piece of the last whole look, now that it fell apart: does it go back on? Clothes are the wardrobe's business, and what the shop put in
// a piece's place (a new hairstyle) stays.
inline bool comesBack(bool clothing, bool onePerPlace, bool on, bool newInItsPlace) { return !clothing && !on && !(onePerPlace && newInItsPlace); }

// Your clothes from before a menu: what is still to do with them.
enum class Clothes { Wait, PutOn, Nothing };
// lead: you are who they belong to. first: right as the menu closed. sameBody: still the ped the menu undressed. bare: nothing on that the
// menu didn't put on: dressed by the game (a mission, a load) or by you since, they're nobody's to change any more.
inline Clothes clothes(bool lead, bool first, bool sameBody, bool bare) {
    if (!lead) return Clothes::Wait;
    return (first && sameBody) || bare ? Clothes::PutOn : Clothes::Nothing;
}

// The tattoo parlour's menu dresses you in what it shows (long pants, 5D8591E7, over the underwear for a tattoo elsewhere). None of that is
// yours to keep.
struct Piece { uint32_t item = 0; bool covers = false, dressing = false; };  // dressing: clothes, and accessories that aren't piercings
inline bool in(const std::vector<uint32_t>& v, uint32_t item) { return std::find(v.begin(), v.end(), item) != v.end(); }
inline bool in(const std::vector<Piece>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const Piece& x) { return x.item == item; }); }
// What of `now` covers you and wasn't on as the menu opened (a piece of your own put back on counts too: you're undressed for the menu).
// Nothing known from then: nothing is said to be the menu's.
inline std::vector<uint32_t> extras(const std::vector<Piece>& before, const std::vector<Piece>& mid, const std::vector<Piece>& now) {
    std::vector<uint32_t> v;
    if (before.empty() || mid.empty()) return v;
    for (const Piece& x : now) if (x.item && x.covers && !in(mid, x.item) && !in(v, x.item)) v.push_back(x.item);
    return v;
}
// Still undressed: nothing on that covers you but what the menu had on you, what a try of ours put back, and what the menu added.
inline bool undressed(const std::vector<Piece>& now, const std::vector<Piece>& mid, const std::vector<uint32_t>& want, const std::vector<uint32_t>& byMenu) {
    return std::all_of(now.begin(), now.end(), [&](const Piece& x) { return !x.covers || in(mid, x.item) || in(want, x.item) || in(byMenu, x.item); });
}
// What has to be on once the menu is closed. first: worked out for the first time. broken: you're without a head or a body, which nobody chose:
// all of it back. Later tries keep what the first one found (a try of ours that fails takes pieces off too) and add what is new since.
inline std::vector<uint32_t> wanted(std::vector<uint32_t> want, const std::vector<Piece>& before, const std::vector<Piece>& mid, const std::vector<Piece>& now,
                                    bool first, bool broken, const std::vector<uint32_t>& off, const std::vector<uint32_t>& on) {
    if (first)
        for (const Piece& x : before)  // not what the shop took off
            if ((broken || x.dressing || mid.empty() || !in(mid, x.item) || in(now, x.item)) && !in(want, x.item)) want.push_back(x.item);
    for (const Piece& x : now)  // what it put on
        if (!mid.empty() && !x.covers && !in(mid, x.item) && !in(before, x.item) && !in(want, x.item)) want.push_back(x.item);
    for (const uint32_t i : on) if (!in(want, i)) want.push_back(i);
    want.erase(std::remove_if(want.begin(), want.end(), [&](uint32_t i) { return in(off, i); }), want.end());
    return want;
}
}  // namespace lookguard
