// Kerosene - weapon customization (0.13.0, issue #195; Discord: HassanHitman88): the parts on the guns Jason and Lucia
// own, read from their inventory, and parts fitted the way the game fits them.
//
// The way through (the vehicle Mod Shop's lesson: issue #1's item-slot limit is out of date): a gun is an item in the
// weapon locker with slots of its own, its base part in the gun's own slot and each attachment, finish and part in a
// slot under it (records: +0x28 fitted). A part is booked into one of those slots with the game's own inventory
// transaction, as Item Spawner adds an item (wallet::addItemTo: of the slots the game's slot search offers for the part,
// the one this gun owns), then fitted with _INVENTORY_EQUIP_ITEM_WITH_GUID (wardrobe::equip), as the wardrobe puts a
// phone case on. Each step is logged ("wmods:"); `lab wtree` lists the parts of the gun in your hands, `lab wpart PART
// [SLOT]` fits one, so one attachment is tested before anything else is built on it.
#include "kerosene.h"
#include "gun_base.h"
#include "search_text.h"
#include "undo.h"

#include <array>
#include <cstring>
#include <iterator>
#include <map>
#include <random>

#include "weapon_mods_catalog.inc"
#include "weapon_info_catalog.inc"

namespace wmods {
using namespace inv;
std::function<bool(uint32_t, const uint64_t*, uint32_t)> simFit;
namespace {
constexpr uint32_t kLockerSlots[] = {0x7A78C04Du, 0xB0D77466u, 0x1D2757A5u};  // where the weapon locker keeps guns
constexpr uint32_t kWeaponLocker = 0x7A2BBA25u, kWardrobe = 0x350BCC77u;
bool lockerSlot(uint32_t s) { return s == kLockerSlots[0] || s == kLockerSlots[1] || s == kLockerSlots[2]; }
// Every copy of `item` under `from` (not inside another copy): each Give Weapon adds one, so there can be many.
struct Copy { uint64_t g[2]; uint32_t slot; bool worn; };
int g_forceCopy = -1;  // readGun reads this copy (an index of gunCopies) when set: a fitting done on every carried copy
int gunCopies(int inv, const uint64_t from[2], uint32_t item, Copy* out, int max) {
    struct Node { uint64_t g[2]; int depth; };
    std::vector<Node> stack{{{from[0], from[1]}, 0}};
    int n = 0, visited = 0;
    while (!stack.empty() && visited < 30000) {
        const Node nd = stack.back();
        stack.pop_back();
        PartRec cur;
        if (!recOf(inv, nd.g, &cur)) continue;
        std::vector<Node> locker;
        for (uint32_t i = 0; i < cur.kids() && i < 512; ++i) {
            PartRec c;
            if (!childOf(inv, nd.g, i, &c)) continue;
            ++visited;
            if (c.item() == item) {
                if (n < max) memcpy(out[n].g, c.b, 16), out[n].slot = c.slot(), out[n].worn = c.b[0x28] != 0;
                ++n;
                continue;
            }
            // 0.15.5 (from DineshSolanki's #575): not the wardrobe (thousands of clothes, no gun), and the weapon locker before
            // the rest, so the search ends with it found and not at its limit.
            if (c.item() == kWardrobe) continue;
            if (c.kids() && nd.depth < 6) {
                Node k;
                memcpy(k.g, c.b, 16);
                k.depth = nd.depth + 1;
                if (c.item() == kWeaponLocker) locker.push_back(k);
                else stack.push_back(k);
            }
        }
        stack.insert(stack.end(), locker.begin(), locker.end());
    }
    return n;
}
}  // namespace

bool readGun(const Ped& p, uint32_t weapon, Gun* g, std::string* why) {
    *g = Gun{};
    g->weapon = weapon;
    g->inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(p);
    if (g->inv == 0 || g->inv == -1) {
        if (why) *why = "inventory";
        return false;
    }
    uint64_t ch[2];
    if (!characterNode(p, g->inv, ch)) {
        if (why) *why = "inventory";
        return false;
    }
    // Which copy: the one in your hands. Of every copy (in game, 16 Dec: parts fitted fine but on another copy of the gun
    // than the one held), a carried one (in the weapon locker's gun slots) marked equipped, else a carried one, else any.
    Copy copies[64];
    const int n = gunCopies(g->inv, ch, weapon, copies, 64);
    if (n <= 0) {
        if (why) *why = "gun";
        return false;
    }
    // 0.15.5 (#432): the game says which one is in the hands; both of two can be marked equipped.
    int pick = -1;
    uint64_t held[2];
    if (n > 1 && weapons::heldGuid(p, held))
        for (int i = 0; i < n && i < 64 && pick < 0; ++i)
            if (copies[i].g[0] == held[0] && copies[i].g[1] == held[1]) pick = i;
    for (int i = 0; i < n && i < 64 && pick < 0; ++i)
        if (lockerSlot(copies[i].slot) && copies[i].worn) pick = i;
    for (int i = 0; i < n && i < 64 && pick < 0; ++i)
        if (lockerSlot(copies[i].slot)) pick = i;
    if (pick < 0) pick = 0;
    if (g_forceCopy >= 0 && g_forceCopy < n && g_forceCopy < 64) pick = g_forceCopy;
    memcpy(g->guid, copies[pick].g, 16);
    g->slot = copies[pick].slot;
    g->copies = n;
    g->copy = pick;
    for (int i = 0; i < n && i < 64; ++i)
        g->copyText += util::fmt(" %s%08X%s", i == pick ? ">" : "", copies[i].slot, copies[i].worn ? "*" : "");
    PartRec r;
    if (!recOf(g->inv, g->guid, &r)) {
        if (why) *why = "gun";
        return false;
    }
    // Its parts: the gun's children, and theirs (an attachment can hold parts of its own), two levels down.
    struct Q { uint64_t g[2]; int depth; uint32_t owner, rootSlot; };
    std::vector<Q> todo{{{g->guid[0], g->guid[1]}, 0, weapon, 0}};
    while (!todo.empty() && g->parts.size() < 256) {
        const Q q = todo.back();
        todo.pop_back();
        PartRec cur;
        if (!recOf(g->inv, q.g, &cur)) continue;
        for (uint32_t i = 0; i < cur.kids() && i < 128; ++i) {
            PartRec k;
            if (!childOf(g->inv, q.g, i, &k)) continue;
            Part part;
            part.item = k.item();
            part.slot = k.slot();
            part.fitted = k.b[0x28] != 0;
            part.owner = q.owner;
            part.depth = q.depth;
            memcpy(part.guid, k.b, 16);
            part.parent[0] = q.g[0], part.parent[1] = q.g[1];
            part.rootSlot = q.depth == 0 ? part.slot : q.rootSlot;  // the slot of the gun it hangs from
            g->parts.push_back(part);
            if (q.depth < 2 && k.kids()) todo.push_back({{part.guid[0], part.guid[1]}, q.depth + 1, part.item, part.rootSlot});
        }
    }
    return true;
}
// The carried copies of a gun (in the weapon locker's gun slots), as gunCopies numbers them: the one in your hands is
// one of these. Empty when it can't be read.
std::vector<int> carriedCopies(const Ped& p, uint32_t weapon) {
    std::vector<int> out;
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(p);
    uint64_t ch[2];
    if (inv == 0 || inv == -1 || !characterNode(p, inv, ch)) return out;
    Copy copies[64];
    const int n = gunCopies(inv, ch, weapon, copies, 64);
    for (int i = 0; i < n && i < 64; ++i)
        if (lockerSlot(copies[i].slot)) out.push_back(i);
    return out;
}
// fn once for each carried copy (readGun reading that one), or once as usual when there's one or none.
template <class F> void onEveryCarriedCopy(uint32_t weapon, F fn) {
    const std::vector<int> c = carriedCopies(game::me(), weapon);
    if (c.size() <= 1) return fn();
    for (int i : c) {
        g_forceCopy = i;
        fn();
    }
    g_forceCopy = -1;
}

// The gun's base part: what its own slot holds (fitted first), the parent of every part and finish.
// The gun's base part: its child in the gun's own slot (the catalog's base slot, or `slot` when the catalog has none),
// the fitted one first. Only that slot: a part left straight under the gun (0.13.0's first builds put some there) is
// never taken for it.
uint32_t baseSlotOf(uint32_t weapon) {
    for (const WmWeapon& w : kWmWeapons)
        if (w.weapon == weapon) return w.baseSlot;
    return 0;
}
// The gun's base part, in order: the standard one (in game, 16 Dec, the gun showed it and the slot search offered only
// its slots, with a unique variant's base part beside it marked fitted: a variant's base part has no part slots at all,
// research/weapons/MODS.md); a fitted one; any. (_INVENTORY_GET_INVENTORY_ITEM_EQUIPPED_IN_SLOT, asked here with its
// arguments guessed, crashed the game on 16 Dec: not called.)
const Part* basePartIn(const Gun& g, uint32_t slot) {
    uint32_t standard = 0;
    for (const WmWeapon& w : kWmWeapons)
        if (w.weapon == g.weapon) standard = w.basePart;
    const Part* std_ = nullptr;
    const Part* fitted = nullptr;
    const Part* any = nullptr;
    for (const Part& p : g.parts) {
        if (p.depth != 0 || (slot && p.slot != slot)) continue;
        if (standard && p.item == standard && !std_) std_ = &p;
        if (p.fitted && !fitted) fitted = &p;
        if (!any) any = &p;
    }
    return std_ ? std_ : fitted ? fitted : any;
}
// The standard base part of the gun (the catalog's), if it has one in its own slot.
const Part* standardBase(const Gun& g) {
    uint32_t standard = 0, slot = 0;
    for (const WmWeapon& w : kWmWeapons)
        if (w.weapon == g.weapon) standard = w.basePart, slot = w.baseSlot;
    for (const Part& p : g.parts)
        if (p.depth == 0 && p.item == standard && (!slot || p.slot == slot)) return &p;
    return nullptr;
}
const Part* basePart(const Gun& g) { return basePartIn(g, baseSlotOf(g.weapon)); }
// The unique variant the gun wears instead of its standard base part (0: none), which hides every part (gun_base.h).
uint32_t wornVariant(const Gun& g) {
    const Part* s = standardBase(g);
    if (!s) return 0;
    std::vector<gunbase::Base> held;
    for (const Part& p : g.parts)
        if (p.depth == 0 && p.slot == s->slot) held.push_back({p.item, p.fitted, weapons::isVariant(g.weapon, p.item)});
    return gunbase::wornVariant(s->item, held);
}
// Where a part counts: the gun's own slot on the gun, any other slot on the base part in use (not a part left on an
// unfitted base part or straight under the gun: those are kept by the game but not seen).
// (in game, 16 Dec: a gun's own slot can hold several parts, each with slots of its own: a fresh KZ-59 has three there,
// its magazine slot on one of them; so anything hanging from the gun's own slot counts)
bool inUse(const Gun& g, const Part& p) {
    const uint32_t bs = baseSlotOf(g.weapon);
    if (bs && p.slot == bs && p.depth == 0) return true;
    if (p.depth == 0) return !bs;
    return !bs || p.rootSlot == bs;
}
// What `slot` holds where it counts (inUse), the fitted one first.
const Part* partIn(const Gun& g, uint32_t slot) {
    const uint32_t bs = baseSlotOf(g.weapon);
    const Part* base = basePart(g);
    auto counts = [&](const Part& p) {
        if (p.slot != slot) return false;
        if (bs && slot == bs) return p.depth == 0;
        if (!base) return true;
        return p.depth == 1 && p.parent[0] == base->guid[0] && p.parent[1] == base->guid[1];
    };
    for (const Part& p : g.parts)
        if (counts(p) && p.fitted) return &p;
    for (const Part& p : g.parts)
        if (counts(p)) return &p;
    return nullptr;
}

// `item` as a child of `owner` itself (in `slot` unless 0): not deeper, so a stray copy elsewhere on the gun (booked under
// the gun or the unfitted standard base part by 0.13.0's first builds) isn't taken for it.
bool childIn(int inv, const uint64_t owner[2], uint32_t item, uint32_t slot, Found* out) {
    PartRec r;
    if (!recOf(inv, owner, &r)) return false;
    bool found = false;
    for (uint32_t i = 0; i < r.kids() && i < 256; ++i) {
        PartRec c;
        if (!childOf(inv, owner, i, &c) || c.item() != item || (slot && c.slot() != slot)) continue;
        memcpy(out->guid, c.b, 16);
        out->slot = c.slot();
        out->parentItem = r.item();
        out->worn = c.b[0x28] != 0;
        found = true;
        if (out->worn) break;  // the fitted one first, if there are two
    }
    return found;
}

// Worker fiber. "" when the part is on the gun, fitted; else what stopped it ("inventory", "gun", "slot", "noslot", "equip").
std::string fit(const Ped& p, uint32_t weapon, uint32_t part, uint32_t slot, std::string* how) {
    Gun g;
    std::string why;
    if (!readGun(p, weapon, &g, &why)) {
        util::log("wmods: fit %08X on %08X: %s", part, weapon, why == "gun" ? "the gun isn't in your inventory" : "not a story character");
        return why;
    }
    const Part* had = slot ? partIn(g, slot) : nullptr;
    const uint32_t before = had ? had->item : 0;
    // Parts and finishes hang under the gun's base part (its one child in the gun's own slot), and only there are they
    // seen on the gun; a unique variant, which replaces the base part, goes in the gun's own slot. One owner, never
    // another of the same slot type (in game, 16 Dec: parts booked under the gun itself were kept but never shown), and
    // a copy of the part anywhere else on the gun (such a stray one) isn't taken for it.
    uint32_t gunSlot = baseSlotOf(weapon);
    if (!gunSlot && slot)  // a weapon without parts of its own in the catalog: the slot asked for is its base slot if it holds one
        for (const Part& q : g.parts)
            if (q.depth == 0 && q.slot == slot) gunSlot = slot;
    const Part* base = basePartIn(g, gunSlot);
    const bool onGun = !base || (slot && slot == gunSlot);
    {  // what the gun's own slot holds, and what the game says is on (the log, for a report)
        std::string held;
        for (const Part& q : g.parts)
            if (q.depth == 0 && (!gunSlot || q.slot == gunSlot)) held += util::fmt(" %08X%s", q.item, q.fitted ? "*" : "");
        util::log("wmods: %08X: copy %d of %d (in slots%s; > this one, * equipped); its slot %08X holds%s (* marked fitted); "
                  "parts go on %08X", weapon, g.copy + 1, g.copies, g.copyText.c_str(), gunSlot, held.c_str(), base ? base->item : 0);
    }
    uint64_t owner[2] = {g.guid[0], g.guid[1]};
    if (!onGun) owner[0] = base->guid[0], owner[1] = base->guid[1];
    // Which part of the gun holds this slot: the one the game's slot search offers that is on this gun, the one that
    // can take it first (in game, 16 Dec: a fresh KZ-59's own slot held three parts, and the magazine slot was on
    // another of them than Kerosene's guess). The guess above stays only where the game offers nothing on this gun.
    if (!onGun && slot) {
        wallet::SlotOwner offers[16];
        const int n = wallet::slotOwners(p, part, slot, offers, 16);
        const Part* pick = nullptr;
        int64_t pickFits = -1;
        for (int i = 0; i < n; ++i)
            for (const Part& q : g.parts)
                if (q.guid[0] == offers[i].guid[0] && q.guid[1] == offers[i].guid[1] && offers[i].fits > pickFits)
                    pick = &q, pickFits = offers[i].fits;
        if (pick) {
            owner[0] = pick->guid[0], owner[1] = pick->guid[1];
            base = pick;
        } else if (n > 0) {
            std::string tree, offered;
            for (const Part& q : g.parts)
                tree += util::fmt(" %08X@%d=%016llX%016llX", q.item, q.depth, (unsigned long long)q.guid[0], (unsigned long long)q.guid[1]);
            for (int i = 0; i < n; ++i)
                offered += util::fmt(" %016llX%016llX(fits %lld)", (unsigned long long)offers[i].guid[0],
                                     (unsigned long long)offers[i].guid[1], (long long)offers[i].fits);
            util::log("wmods: %08X: none of the slot's owners is on this gun; offered:%s; the gun %016llX%016llX:%s", part,
                      offered.c_str(), (unsigned long long)g.guid[0], (unsigned long long)g.guid[1], tree.c_str());
        }
    }
    Found f;
    bool have = childIn(g.inv, owner, part, slot, &f);
    std::string steps = have ? "on the gun already" : "";
    int booking = 0;
    // A finish slot holds one finish: with one in it already the game takes no other (in game, 16 Dec: the add went
    // through and nothing came in), so it is said at once, not tried.
    if (!have && slot) {
        bool finishSlot = false;
        for (const WmWeapon& w : kWmWeapons)
            if (w.weapon == weapon)
                for (uint16_t i = 0; i < w.count; ++i)
                    finishSlot |= kWmSlots[w.first + i].slot == slot && kWmSlots[w.first + i].finish;
        bool taken = false;
        for (const Part& q : g.parts)
            taken |= q.slot == slot && q.parent[0] == owner[0] && q.parent[1] == owner[1];
        if (finishSlot && taken) {
            util::log("wmods: fit %08X on %08X: finish slot %08X holds one already (the game takes no second one)", part, weapon, slot);
            if (how) *how = "finish set";
            return "finishset";
        }
    }
    if (!have) {
        int offered = 0;
        int r = wallet::addItemTo(p, part, owner, slot, &offered);
        // Its slot full (a part in it already: 6), or the booking not taken (3): the add request, the parent and slot
        // named (Maxello1's #122), which puts it in beside the one there; the fitting below takes that one off.
        if ((r == 6 || r == 3) && slot && wallet::addItemAt(p, part, owner, slot) == 0) r = 0;
        if (r == -3 && simFit) r = simFit(part, owner, slot) ? 0 : 5;
        // A unique variant's base part is on, which takes no parts: the standard one goes back on (the variant comes
        // off, kept), and the part goes on that.
        const Part* stdBase = standardBase(g);
        if (r == 5 && !onGun && stdBase && base != stdBase) {
            wardrobe::equip(g.inv, stdBase->guid, true, gunSlot);
            wardrobe::equip(g.inv, base->guid, false, 0);
            WAIT(100);
            owner[0] = stdBase->guid[0], owner[1] = stdBase->guid[1];
            r = wallet::addItemTo(p, part, owner, slot, &offered);
            if ((r == 6 || r == 3) && slot && wallet::addItemAt(p, part, owner, slot) == 0) r = 0;
            steps = util::fmt("the unique variant %08X came off for the standard base part; ", base->item);
        }
        for (int i = 0; r == 0 && i < 20 && !have; ++i) {
            WAIT(i ? 100 : 0);
            have = childIn(g.inv, owner, part, slot, &f);
        }
        booking = r;
        steps += util::fmt("transaction %d, %d slots offered, %s %08X", r, offered, onGun ? "on the gun" : "on base part",
                           base ? base->item : 0);
        if (r == 5) steps += ": it has no slot for this part";
        if (r == -3) steps = "transaction: not in this build";
    }
    if (!have) {
        util::log("wmods: fit %08X on %08X (slot %08X, held %08X): not booked (%s)", part, weapon, slot, before, steps.c_str());
        if (how) *how = steps;
        return booking == 5 ? "noslot" : "slot";
    }
    bool on = f.worn;
    int r1 = -99;
    if (!on) {
        r1 = wardrobe::equip(g.inv, f.guid, true, f.slot);
        for (int i = 0; i < 10 && !on; ++i) {
            WAIT(i ? 50 : 0);
            PartRec rec;
            on = recOf(g.inv, f.guid, &rec) && rec.b[0x28] != 0;
        }
    }
    // One fitted part a slot: what the slot held before comes off, if the game left it on (it keeps it, unfitted).
    int offs = 0;
    if (on) {
        Gun now;
        if (readGun(p, weapon, &now))
            for (const Part& o : now.parts)
                if (o.slot == f.slot && o.fitted && (o.guid[0] != f.guid[0] || o.guid[1] != f.guid[1])) {
                    wardrobe::equip(g.inv, o.guid, false, 0);
                    ++offs;
                }
    }
    util::log("wmods: fit %08X on %08X: in slot %08X (held %08X before, %d taken off), %s, equip %d, %s", part, weapon, f.slot, before,
              offs, steps.c_str(), r1, on ? "fitted" : "not fitted");
    if (how) *how = steps;
    if (on && WEAPON::HAS_PED_GOT_WEAPON(p, weapon, 0, FALSE)) WEAPON::SET_CURRENT_PED_WEAPON(p, weapon, TRUE, 0, FALSE, FALSE, 0);
    return on ? "" : "equip";
}

// Worker fiber: the gun in your hands put away and drawn again at once, so the game builds what you see from its parts
// as they are now (once at the end of a fitting, not per part).
void redraw(const Ped& p, uint32_t weapon) {
    if (!p.valid() || !weapon) return;
    Hash cur = 0;
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, p, &cur, 0, FALSE);  // GET_CURRENT_PED_WEAPON
    if (uint32_t(cur) != weapon) return;
    WEAPON::SET_CURRENT_PED_WEAPON(p, 0x5595784Fu, TRUE, 0, FALSE, FALSE, 0);  // Unarmed
    WAIT(0);
    WAIT(0);
    WEAPON::SET_CURRENT_PED_WEAPON(p, weapon, TRUE, 0, FALSE, FALSE, 0);
}

// 0.15.0: the base part is the gun you see, and its other parts hang under it (gun_base.h).
void whole(const Ped& p, uint32_t weapon) {
    const WmWeapon* w = nullptr;
    for (const WmWeapon& x : kWmWeapons) if (x.weapon == weapon) w = &x;
    Gun g;
    std::string how;
    if (!w || !w->baseSlot || !readGun(p, weapon, &g)) return;
    std::vector<gunbase::Base> held;
    for (const Part& x : g.parts) if (x.depth == 0 && x.slot == w->baseSlot) held.push_back({x.item, x.fitted, false});
    if (!gunbase::missing(w->basePart, held)) return;
    const std::string r = fit(p, weapon, w->basePart, w->baseSlot, &how);
    redraw(p, weapon);
    util::log("wmods: %08X was given without its base part %08X, so it couldn't be seen: %s (%s)", weapon, w->basePart, r.empty() ? "fitted" : r.c_str(), how.c_str());
}

// 0.15.5 (#432): a gun Kerosene has just put in the weapon locker. Whether the game puts the parts on it that it comes with
// isn't known, so if there's nothing at all on its base part it gets those (as Stock Setup). Worker fiber.
void wholeNew(const Ped& p, uint32_t weapon) {
    whole(p, weapon);
    const WmWeapon* w = nullptr;
    for (const WmWeapon& x : kWmWeapons) if (x.weapon == weapon) w = &x;
    Gun g;
    if (!w || !readGun(p, weapon, &g)) return;
    const Part* base = basePart(g);
    const int on = int(std::count_if(g.parts.begin(), g.parts.end(), [](const Part& x) { return x.depth > 0; }));
    int put = 0, no = 0;
    if (base && !on)
        for (uint16_t i = 0; i < w->count; ++i) {
            const WmSlot& s = kWmSlots[w->first + i];
            for (uint16_t k = 0; !s.finish && k < s.count; ++k)
                if (kWmParts[s.first + k].flags & 1) {
                    ++(fit(p, weapon, kWmParts[s.first + k].hash, s.slot).empty() ? put : no);
                    break;
                }
        }
    if (put) redraw(p, weapon);
    util::log("wmods: the new %08X has %zu parts, %d of them on its base part; stock parts put on: %d, not taken: %d", weapon, g.parts.size(), on, put, no);
}

// Worker fiber: a fitted part taken off (it stays the gun's, in its slot, unfitted). "" done.
std::string takeOff(const Ped& p, uint32_t weapon, const uint64_t guid[2]) {
    Gun g;
    std::string why;
    if (!readGun(p, weapon, &g, &why)) return why;
    const int r = wardrobe::equip(g.inv, guid, false, 0);
    bool off = false;
    for (int i = 0; i < 10 && !off; ++i) {
        WAIT(i ? 50 : 0);
        PartRec rec;
        off = recOf(g.inv, guid, &rec) && rec.b[0x28] == 0;
    }
    util::log("wmods: take off %016llX%016llX from %08X: equip %d, %s", (unsigned long long)guid[0], (unsigned long long)guid[1],
              weapon, r, off ? "off" : "still on");
    return off ? "" : "equip";
}

// lab wtree: the parts of the gun in your hands.
std::string treeLab() {
    const Ped me = game::me();
    Hash w = 0;
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, me, &w, 0, FALSE);  // GET_CURRENT_PED_WEAPON(ped, Hash*, int, bool)
    Gun g;
    std::string why;
    if (!readGun(me, uint32_t(w), &g, &why)) return util::fmt("wtree %08X: %s", uint32_t(w), why.c_str());
    for (const Part& p : g.parts)
        util::log("wtree %08X: %*s%08X in slot %08X%s (under %08X)", uint32_t(w), p.depth * 2, "", p.item, p.slot, p.fitted ? " fitted" : "",
                  p.owner);
    return util::fmt("wtree %08X: %zu parts, the gun in slot %08X", uint32_t(w), g.parts.size(), g.slot);
}
// lab wpart PART [SLOT]: one part fitted on the gun in your hands, each step logged.
std::string fitLab(uint32_t part, uint32_t slot) {
    const Ped me = game::me();
    Hash w = 0;
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, me, &w, 0, FALSE);  // GET_CURRENT_PED_WEAPON(ped, Hash*, int, bool)
    std::string how;
    const std::string r = fit(me, uint32_t(w), part, slot, &how);
    return util::fmt("wpart %08X on %08X: %s (%s)", part, uint32_t(w), r.empty() ? "fitted" : ("stopped at " + r).c_str(), how.c_str());
}

// ============================================================================================
//  No Spread / No Recoil (Gamen0ut's pull request #242, #195 / #214; research/weapons/NOTES.md, found 2026-12-16 on
//  1.0.2.1), carried here with credit as he wrote them.
// ============================================================================================
// No Spread: the weapon's stats block is [[def + 0x28] + 0x68] (def from the item-definition lookup at RVA 0x0081790);
// +0x24 is how far each bullet strays (AccuracySpread) and +0x50 how wide the crosshair circle grows while firing
// (RecoilAccuracyMax). Both go to 0. +0x68 must stay: at 0 the circle sits at its widest.
// No Recoil: the climb is the camera following your ped's recoil state. As the camera finds it (RVA 0x17B2C40): the
// ped's entity id at +0x9C to its object (RVA 0x4F3A1D0), whose +0x1410 goes to RVA 0x50975B0; [that + 0xBB0] holds
// the held weapon's recoil states (an array at +0x10, count at +0x28). Each state's [+0] is its recoil pattern: entries
// at [+0x30] (count, word [+0x38]), 0x18 bytes each, with a list of range boxes at [+8] (count, word [+0x10]). Each shot
// draws a kick from a box, and the camera adds it for good. The boxes' ranges go to 0. A pattern can be shared with
// others' weapons of the same kind. Both write the game's own data, keep the values they replaced and put them back when
// turned off or when Kerosene unloads.
namespace {
bool g_noSpread = false, g_noRecoil = false;
double g_nextAccuracy = 0;
// Gunplay (0.13.0, from #242's research: research/weapons/NOTES.md): the held weapon's stats block scaled, field by
// field, from the values the game had: +0x24 AccuracySpread, +0x50 RecoilAccuracyMax (the circle's growth while
// firing), +0x58 RecoilRecoveryRate (how fast it closes again), +0x5C the growth per shot. No Spread is 0 % of the
// first two. Kept per block and put back as No Spread is.
constexpr int kTuneFields = 4;
constexpr uintptr_t kTuneOff[kTuneFields] = {0x24, 0x50, 0x58, 0x5C};
int g_spreadPct = 100, g_bloomPct = 100, g_bloomShotPct = 100, g_recoveryPct = 100;
std::map<uintptr_t, std::array<float, kTuneFields>> g_spreadKept;  // stats block -> the game's values of kTuneOff
bool tuned() { return g_noSpread || g_spreadPct != 100 || g_bloomPct != 100 || g_bloomShotPct != 100 || g_recoveryPct != 100; }
std::map<uintptr_t, std::array<float, 8>> g_recoilKept;  // range box -> its +0x10..+0x2C
constexpr uintptr_t kWeaponDefFn = 0x0081790, kRecoilOwnerFn = 0x50975B0, kEntityFn = 0x4F3A1D0, kRangeBoxVtbl = 0x63E5680;

#if defined(_WIN32) && defined(_MSC_VER)
bool memRead(uintptr_t a, void* out, size_t n) {
    __try { memcpy(out, reinterpret_cast<const void*>(a), n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool memWrite(uintptr_t a, const void* in, size_t n) {
    __try { memcpy(reinterpret_cast<void*>(a), in, n); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
uintptr_t gameBase() { return getGameVersion() == KEROSENE_GAME_BUILD ? reinterpret_cast<uintptr_t>(getGameBase()) : 0; }
uintptr_t weaponDef(uint32_t h) {
    const uintptr_t b = gameBase();
    if (!b) return 0;
    __try { return reinterpret_cast<uintptr_t (*)(uint32_t)>(b + kWeaponDefFn)(h); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
}
uintptr_t recoilOwner(uintptr_t ped) {
    const uintptr_t b = gameBase();
    if (!b || ped < 0x10000) return 0;
    uint32_t id = 0;  // as the camera does (0x17B2C40): the ped's entity id at +0x9C to the object that holds its weapon state
    if (!memRead(ped + 0x9C, &id, 4) || (id & 0x3E0000) != 0x60000) return 0;
    __try {
        const uintptr_t obj = reinterpret_cast<uintptr_t (*)(uint32_t)>(b + kEntityFn)(id);
        return obj < 0x10000 ? 0 : reinterpret_cast<uintptr_t (*)(uintptr_t, uint32_t)>(b + kRecoilOwnerFn)(obj + 0x1410, 0);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
#else
bool memRead(uintptr_t, void*, size_t) { return false; }
bool memWrite(uintptr_t, const void*, size_t) { return false; }
uintptr_t gameBase() { return 0; }
uintptr_t weaponDef(uint32_t) { return 0; }
uintptr_t recoilOwner(uintptr_t) { return 0; }
#endif

uintptr_t statsOf(uint32_t w) {  // the stats block of weapon w, 0 when unknown
    uintptr_t def = weaponDef(w), data = 0, stats = 0;
    if (def < 0x10000 || !memRead(def + 0x28, &data, 8) || data < 0x10000 || !memRead(data + 0x68, &stats, 8) || stats < 0x10000) return 0;
    return stats;
}
// The held weapon's block as the settings want it (written each time: the sliders move).
void spreadOff(uint32_t w) {
    const uintptr_t s = statsOf(w);
    if (!s) return;
    auto it = g_spreadKept.find(s);
    if (it == g_spreadKept.end()) {
        std::array<float, kTuneFields> was{};
        for (int i = 0; i < kTuneFields; ++i)
            if (!memRead(s + kTuneOff[i], &was[i], 4)) return;
        it = g_spreadKept.emplace(s, was).first;
    }
    const float f[kTuneFields] = {g_noSpread ? 0.f : g_spreadPct / 100.f, g_noSpread ? 0.f : g_bloomPct / 100.f,
                                  g_recoveryPct / 100.f, g_bloomShotPct / 100.f};
    for (int i = 0; i < kTuneFields; ++i) {
        const float v = it->second[i] * f[i];
        memWrite(s + kTuneOff[i], &v, 4);
    }
}
void patternOff(uintptr_t base, uintptr_t pattern) {  // zeroes the range boxes of one recoil pattern, keeping what was there
    uintptr_t entries = 0;
    uint16_t n = 0;
    if (pattern < 0x10000 || !memRead(pattern + 0x30, &entries, 8) || entries < 0x10000 || !memRead(pattern + 0x38, &n, 2)) return;
    for (uint16_t i = 0; i < n && i < 16; ++i) {
        uintptr_t list = 0;
        uint16_t m = 0;
        if (!memRead(entries + i * 0x18 + 8, &list, 8) || list < 0x10000 || !memRead(entries + i * 0x18 + 0x10, &m, 2)) continue;
        for (uint16_t j = 0; j < m && j < 16; ++j) {
            uintptr_t box = 0, vt = 0;
            if (!memRead(list + j * 8, &box, 8) || box < 0x10000 || g_recoilKept.count(box)) continue;
            if (!memRead(box, &vt, 8) || vt != base + kRangeBoxVtbl) continue;  // only the range boxes this was found on
            std::array<float, 8> was{};
            if (!memRead(box + 0x10, was.data(), sizeof was)) continue;
            const std::array<float, 8> zero{};
            if (memWrite(box + 0x10, zero.data(), sizeof zero)) g_recoilKept[box] = was;
        }
    }
}
void recoilOff(const Ped& p) {  // owner+0xBB0: the held weapon's recoil states (+0x10 an array, +0x28 how many)
    const uintptr_t base = gameBase();
    const uintptr_t owner = recoilOwner(uintptr_t(metaped::pedObject(p)));
    uintptr_t holder = 0;
    uint32_t count = 0;
    if (!base || owner < 0x10000 || !memRead(owner + 0xBB0, &holder, 8) || holder < 0x10000 || !memRead(holder + 0x28, &count, 4)) return;
    for (uint32_t k = 0; k < count && k < 8; ++k) {
        uintptr_t state = 0, pattern = 0;
        if (memRead(holder + 0x10 + k * 8, &state, 8) && state > 0x10000 && memRead(state, &pattern, 8)) patternOff(base, pattern);
    }
}
void spreadBack() {
    for (auto& [s, was] : g_spreadKept)
        for (int i = 0; i < kTuneFields; ++i) memWrite(s + kTuneOff[i], &was[i], 4);
    g_spreadKept.clear();
}
void recoilBack() {
    for (auto& [box, was] : g_recoilKept) memWrite(box + 0x10, was.data(), sizeof was);
    g_recoilKept.clear();
}
uint32_t held(const Ped& p) {
    Hash w = 0;
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, p, &w, 0, FALSE);  // GET_CURRENT_PED_WEAPON(ped, Hash*, int, bool)
    return uint32_t(w);
}
}  // namespace

bool own(uint32_t weapon, int stat, float* out) {
    const int field = stat == 1 ? 0 : stat == 2 ? 1 : stat == 4 ? 2 : -1;  // the spread, the bloom, its recovery
    if (field < 0 || g_spreadKept.empty()) return false;
    const auto at = g_spreadKept.find(statsOf(weapon));
    return at != g_spreadKept.end() && (*out = at->second[field], true);
}
bool* noSpread() { return &g_noSpread; }
bool* noRecoil() { return &g_noRecoil; }
int* tunePct(int which) { return which == 0 ? &g_spreadPct : which == 1 ? &g_bloomPct : which == 2 ? &g_bloomShotPct : &g_recoveryPct; }
void tick(double now) {
    if (tuned()) undo::playerTunes(true);  // addons' own go first, so what's kept here is the game's
    else spreadBack(), undo::playerTunes(false);
    if (!g_noRecoil && !g_recoilKept.empty()) recoilBack();
    if ((!tuned() && !g_noRecoil) || now < g_nextAccuracy) return;
    g_nextAccuracy = now + 0.25;
    const Ped p = game::me();
    if (!p.valid()) return;
    const uint32_t w = held(p);
    if (!w || w == 0x5595784Fu) return;  // Unarmed
    if (tuned()) spreadOff(w);
    if (g_noRecoil) recoilOff(p);
}
void shutdown() {
    spreadBack();
    recoilBack();
}
void gunplayRows(ui::Menu& m) {
    m.toggle("No Spread", &g_noSpread, "Bullets go exactly where the crosshair points, and it stays tight while you "
             "fire. Off restores the game's values. Enemies with the same gun get it too. By Gamen0ut (PR #242).")
        .markNew("0.13.0");
    m.toggle("No Recoil", &g_noRecoil, "Your aim doesn't climb as you fire. It changes that weapon type's recoil, so "
             "others using it have none too. By Gamen0ut (PR #242).")
        .markNew("0.13.0");
    m.integer("Spread", &g_spreadPct, 0, 300, 5, "%d%%", "How wide your shots scatter, as a share of the game's "
              "value (100%). No Spread overrides this. Enemies with the same gun get it too.")
        .markNew("0.13.0");
    m.integer("Bloom While Firing", &g_bloomPct, 0, 300, 5, "%d%%", "How far the crosshair opens up while you keep "
              "firing (100% is the game's). No Spread overrides this. Enemies with the same gun get it too.")
        .markNew("0.13.0");
    m.integer("Bloom per Shot", &g_bloomShotPct, 0, 300, 5, "%d%%", "How much each shot opens the circle (100% is the game's). "
              "Enemies with the same gun get it too.")
        .markNew("0.13.0");
    m.integer("Bloom Recovery", &g_recoveryPct, 0, 500, 10, "%d%%", "How fast the circle closes again once you stop (100% is "
              "the game's; higher is faster). Enemies with the same gun get it too.")
        .markNew("0.13.0");
    m.action("Reset Gunplay", "Spread, bloom and recovery back to the game's values (100%).", [] {
        g_spreadPct = g_bloomPct = g_bloomShotPct = g_recoveryPct = 100;
        util::notify("Gunplay back to the game's values");
    });
}

// ============================================================================================
//  Weapons > Customize Weapons
// ============================================================================================
namespace {
const WmWeapon* findGun(uint32_t w) {
    for (const WmWeapon& g : kWmWeapons)
        if (g.weapon == w) return &g;
    return nullptr;
}
std::string kindPart(uint16_t k, bool region) {  // "Primary Frame|Color": region or aspect
    const std::string s = kWmKinds[k];
    const size_t bar = s.find('|');
    return region ? s.substr(0, bar) : s.substr(bar + 1);
}
std::string partName(const WmPart& p, int n) {
    if (*p.name) return i18n::nameHash("weapon_part", p.hash, p.name);
    return util::fmt(i18n::tr("Option %d").c_str(), n);
}
std::string finishName(const WmFinish& f, int n, const std::string& aspect) {
    if (*f.name) return i18n::nameHash("weapon_part", f.hash, f.name);
    // an unnamed color: its number, and the nearest basic color to its real RGB (kWmFinishTones; Kerosene's word)
    const auto it = std::lower_bound(std::begin(kWmFinishTones), std::end(kWmFinishTones), f.hash,
                                     [](const WmTone& t, uint32_t h) { return t.hash < h; });
    if (it != std::end(kWmFinishTones) && it->hash == f.hash)
        return util::fmt("%s %d: %s", i18n::tr(aspect).c_str(), n, i18n::tr(kWmTones[it->tone]).c_str());
    return util::fmt("%s %d", i18n::tr(aspect).c_str(), n);
}
// One slot's choices: the part hashes (0: none fitted) and their names.
struct Choices { std::vector<uint32_t> hash; std::vector<std::string> name; std::vector<const WmPart*> part; bool optional = false; };
Choices choicesOf(const WmSlot& s) {
    Choices c;
    if (s.palette >= 0) {
        const WmPalette& pl = kWmPalettes[s.palette];
        const std::string aspect = kindPart(s.kind, false);
        c.optional = true;
        c.hash.push_back(0), c.name.push_back(i18n::tr("Game's Own")), c.part.push_back(nullptr);
        for (uint16_t i = 0; i < pl.count; ++i) {
            const WmFinish& f = kWmFinishes[pl.first + i];
            c.hash.push_back(f.hash), c.name.push_back(finishName(f, i + 1, aspect)), c.part.push_back(nullptr);
        }
        return c;
    }
    bool anyDefault = false;
    for (uint16_t i = 0; i < s.count; ++i) anyDefault |= (kWmParts[s.first + i].flags & 1) != 0;
    c.optional = !anyDefault || s.finish;
    if (c.optional) c.hash.push_back(0), c.name.push_back(i18n::tr(s.finish ? "Game's Own" : "None")), c.part.push_back(nullptr);
    for (uint16_t i = 0; i < s.count; ++i) {
        const WmPart& p = kWmParts[s.first + i];
        c.hash.push_back(p.hash), c.name.push_back(partName(p, i + 1)), c.part.push_back(&p);
    }
    return c;
}
const WmPart* catalogPart(const WmWeapon& g, uint32_t hash) {
    for (uint16_t i = 0; i < g.count; ++i) {
        const WmSlot& s = kWmSlots[g.first + i];
        for (uint16_t k = 0; s.palette < 0 && k < s.count; ++k)
            if (kWmParts[s.first + k].hash == hash) return &kWmParts[s.first + k];
    }
    return nullptr;
}
struct Totals { int handling = 0, accuracy = 0, range = 0; };
Totals totalsOf(const WmWeapon& g, const Gun& gun) {
    Totals t;
    for (const Part& p : gun.parts)
        if (p.fitted && inUse(gun, p))
            if (const WmPart* c = catalogPart(g, p.item)) t.handling += c->handling, t.accuracy += c->accuracy, t.range += c->range;
    return t;
}
std::string statText(int h, int a, int r) {
    std::string s;
    auto add = [&](const char* n, int v) {
        if (v) s += (s.empty() ? "" : ", ") + util::fmt("%s %+d", i18n::tr(n).c_str(), v);
    };
    add("Handling", h), add("Accuracy", a), add("Range", r);
    return s;
}
std::string needText(uint16_t bits) {
    std::string s;
    for (int b = 0; b < 12; ++b)
        if (bits & (1 << b)) s += (s.empty() ? "" : ", ") + i18n::tr(kWmNeeds[b]);
    return s;
}

int g_menu = -1, g_gunMenu = -1, g_finishMenu = -1, g_regionMenu = -1, g_setupsMenu = -1, g_allMenu = -1, g_buildsMenu = -1, g_aboutMenu = -1;
uint32_t g_weapon = 0;  // the gun the pages show
std::string g_region;   // the finish region page shows
std::map<uint32_t, int> g_pick;  // slot -> the list's choice
Gun g_gun;                       // read when the gun's pages are built
bool g_owned = false;
std::string g_whyNot;

void readNow() {
    g_owned = readGun(game::me(), g_weapon, &g_gun, &g_whyNot);
}
// The choice a slot's list starts on: what it holds now.
int currentChoice(const WmSlot& s, const Choices& c) {
    if (g_owned)
        for (const Part& p : g_gun.parts)
            if (p.slot == s.slot && p.fitted && inUse(g_gun, p))
                for (size_t i = 0; i < c.hash.size(); ++i)
                    if (c.hash[i] == p.item) return int(i);
    if (!c.optional)
        for (size_t i = 0; i < c.part.size(); ++i)
            if (c.part[i] && (c.part[i]->flags & 1)) return int(i);
    return 0;
}

// Worker fiber: one slot set to `hash` (0: what it holds taken off), the parts it needs fitted first. "" done.
std::string setSlotOn(uint32_t weapon, const WmSlot& s, uint32_t hash, std::string* note) {
    const Ped me = game::me();
    const WmWeapon* g = findGun(weapon);
    Gun gun;
    std::string why;
    if (!g || !readGun(me, weapon, &gun, &why)) return why.empty() ? "gun" : why;
    if (!hash) {
        for (const Part& p : gun.parts)
            if (p.slot == s.slot && p.fitted && inUse(gun, p)) return takeOff(me, weapon, p.guid);
        return "";
    }
    for (const Part& p : gun.parts)
        if (p.slot == s.slot && p.fitted && p.item == hash && inUse(gun, p)) return "";  // on already
    if (const WmPart* want = catalogPart(*g, hash); want && want->needs) {
        uint16_t have = 0;
        for (const Part& p : gun.parts)
            if (p.fitted && inUse(gun, p))
                if (const WmPart* c = catalogPart(*g, p.item)) have |= c->gives;
        for (int b = 0; b < 12; ++b) {
            if (!(want->needs & (1 << b)) || (have & (1 << b))) continue;
            for (uint16_t i = 0; i < g->count; ++i) {  // the first part that gives it, in its slot
                const WmSlot& o = kWmSlots[g->first + i];
                for (uint16_t k = 0; o.palette < 0 && k < o.count; ++k)
                    if (kWmParts[o.first + k].gives & (1 << b)) {
                        const std::string r = fit(me, weapon, kWmParts[o.first + k].hash, o.slot);
                        if (note && r.empty()) *note += (note->empty() ? "" : ", ") + partName(kWmParts[o.first + k], k + 1);
                        have |= kWmParts[o.first + k].gives;
                        i = g->count;
                        break;
                    }
            }
        }
    }
    return fit(me, weapon, hash, s.slot);
}
// The same, and with a part on, the gun's standard base part back on when it wears a unique variant (*cameOff), which has
// no slots and hides the part (0.15.0, #413). The variant stays yours: Unique Variants puts it on again.
std::string setSlot(uint32_t weapon, const WmSlot& s, uint32_t hash, std::string* note, uint32_t* cameOff = nullptr) {
    const std::string r = setSlotOn(weapon, s, hash, note);
    if (!hash || !r.empty()) return r;
    Gun gun;
    if (!readGun(game::me(), weapon, &gun)) return r;
    const uint32_t v = wornVariant(gun);
    if (!v) return r;
    const Part* base = standardBase(gun);
    const std::string b = fit(game::me(), weapon, base->item, base->slot);
    util::log("wmods: %08X wore the unique variant %08X, which hides its parts: the standard base part %08X %s", weapon, v,
              base->item, b.empty() ? "is on again" : "didn't go on");
    if (b.empty() && cameOff) *cameOff = v;
    return b;
}
std::string stopText(const std::string& r) {
    if (r == "inventory") return i18n::tr("only Jason and Lucia keep weapon parts");
    if (r == "gun") return i18n::tr("you don't own that weapon");
    if (r == "slot") return i18n::tr("the game didn't take the part (the log says why)");
    if (r == "noslot") return i18n::tr("this weapon, as it is now, has no slot for it (a unique variant can have its own parts)");
    if (r == "finishset") return i18n::tr("this finish slot is set already and can't be changed here");
    return i18n::tr("the game took the part but didn't fit it (the log says why)");
}
void applyJob(uint32_t weapon, int slotIndex, uint32_t hash, std::string shown) {
    jobs::post(util::fmt("Fitting %s", shown.c_str()).c_str(), [weapon, slotIndex, hash, shown] {
        std::string note;
        std::string r = "gun";
        uint32_t cameOff = 0;
        onEveryCarriedCopy(weapon, [&] {
            const std::string one = setSlot(weapon, kWmSlots[slotIndex], hash, &note, &cameOff);
            if (one.empty() || r == "gun") r = one;  // done if it went on any copy
        });
        if (r.empty()) redraw(game::me(), weapon);
        if (r.empty() && cameOff) util::notify("%s: the unique look came off, it hides parts (Unique Variants puts it back)", shown.c_str());
        else if (r.empty() && !note.empty()) util::notify(i18n::tr("%s (and %s, which it needs)").c_str(), shown.c_str(), note.c_str());
        else if (r.empty()) util::notify("%s", shown.c_str());
        else util::notify("%s: %s", shown.c_str(), stopText(r).c_str());
        ui::refresh();
    });
}
// A whole setup (slot -> part, 0 off), one slot after another, in one job.
void setupJob(uint32_t weapon, std::vector<std::pair<int, uint32_t>> plan, std::string label) {
    jobs::post(util::fmt("Fitting %s", label.c_str()).c_str(), [weapon, plan, label] {
        int ok = 0, no = 0;
        for (const auto& [si, h] : plan) {
            bool any = false;
            onEveryCarriedCopy(weapon, [&] { any = setSlot(weapon, kWmSlots[si], h, nullptr).empty() || any; });
            (any ? ok : no) += 1;
        }
        if (ok) redraw(game::me(), weapon);
        if (!no) util::notify(i18n::tr("%s: %d parts set").c_str(), label.c_str(), ok);
        else util::notify(i18n::tr("%s: %d parts set, %d the game didn't take").c_str(), label.c_str(), ok, no);
        ui::refresh();
    });
}
// Presets made from the catalog: the defaults (stock), the best for one stat, or anything.
enum Style { Stock, BestHandling, BestAccuracy, BestRange, Random };
std::vector<std::pair<int, uint32_t>> planFor(const WmWeapon& g, Style st, bool finishes) {
    std::vector<std::pair<int, uint32_t>> plan;
    static std::mt19937 rng{std::random_device{}()};
    for (uint16_t i = 0; i < g.count; ++i) {
        const int si = g.first + i;
        const WmSlot& s = kWmSlots[si];
        if (s.finish && !finishes) continue;
        const Choices c = choicesOf(s);
        if (c.hash.empty()) continue;
        size_t pick = size_t(currentChoice(s, c));
        if (st == Random) {
            pick = std::uniform_int_distribution<size_t>(0, c.hash.size() - 1)(rng);
        } else if (st == Stock) {
            pick = 0;
            for (size_t k = 0; k < c.part.size(); ++k)
                if (c.part[k] && (c.part[k]->flags & 1)) pick = k;
            if (s.finish) pick = 0;
        } else if (!s.finish) {
            int best = -1000;
            for (size_t k = 0; k < c.part.size(); ++k) {
                const WmPart* p = c.part[k];
                const int main = !p ? 0 : st == BestHandling ? p->handling : st == BestAccuracy ? p->accuracy : p->range;
                const int rest = !p ? 0 : p->handling + p->accuracy + p->range - main;
                const int score = main * 100 + rest;
                if (score > best) best = score, pick = k;
            }
        } else {
            continue;  // a best-stat setup leaves the finishes as they are
        }
        plan.push_back({si, c.hash[pick]});
    }
    return plan;
}

// ---- Saved Weapons (0.13.0, 1:1 as Saved Vehicles and outfits): Kerosene\weapons_saved.ini, slot.N = name|kit, count =
// the slots shown (10 to start, 10 more at a time, up to 200). A kit is the weapon, its base part (standard or a unique
// variant) and every part and finish slot with what it holds (wmods::encodeKit). The wsetup.N of settings.ini (the
// first 0.13.0 builds' Saved Setups) come in once.
struct Saved { std::string name; Kit kit; bool empty() const { return !kit.weapon; } };
constexpr int kWStart = 10, kWMax = 200;
std::vector<Saved> g_saved;
int g_wCount = kWStart;
bool g_savedLoaded = false;
int g_savedSel = -1, g_savedPage = -1, g_saveAsPage = -1;
double g_wDeleteArmed = 0;
std::wstring settingsPath() { return util::dataDir() + L"settings.ini"; }
std::wstring weaponsPath() { return util::dataDir() + L"weapons_saved.ini"; }
std::string cleanSaveName(std::string s) {
    for (char& ch : s) if (ch == '|' || ch == '\r' || ch == '\n') ch = ' ';
    return util::trim(s);
}
void storeSaved() {
    std::string out = "# Aerosine saved weapons (Weapons > Customize Weapons > Saved Weapons): slot.N = name|WEAPON:BASE PART:slot=part,...\n"
                      "# (hex; an empty slot =0). count = how many slots the page shows (10-200).\n";
    out += util::fmt("count=%d\n", g_wCount);
    for (size_t i = 0; i < g_saved.size(); ++i)
        if (!g_saved[i].empty()) out += util::fmt("slot.%zu=%s|%s\n", i + 1, g_saved[i].name.c_str(), encodeKit(g_saved[i].kit).c_str());
    if (!util::writeFile(weaponsPath(), out)) util::notify("Couldn't save weapons_saved.ini");
}
void loadSaved() {
    if (g_savedLoaded) return;
    g_savedLoaded = true;
    g_saved.assign(size_t(kWMax), Saved{});
    if (util::fileExists(weaponsPath())) {
        util::Ini ini;
        ini.load(weaponsPath());
        g_wCount = std::max(kWStart, std::min(kWMax, ini.geti("count", kWStart)));
        for (const auto& kv : ini.kv) {
            if (kv.first.rfind("slot.", 0) != 0) continue;
            const int n = atoi(kv.first.c_str() + 5);
            const size_t bar = kv.second.find('|');
            if (n < 1 || n > kWMax || bar == std::string::npos) continue;
            Saved sv;
            sv.name = cleanSaveName(kv.second.substr(0, bar));
            if (sv.name.empty() || !decodeKit(kv.second.substr(bar + 1), &sv.kit)) continue;
            g_saved[size_t(n - 1)] = sv;
            g_wCount = std::max(g_wCount, std::min(kWMax, (n + 9) / 10 * 10));
        }
        return;
    }
    util::Ini ini;  // the first 0.13.0 builds' wsetup.N in settings.ini, once
    ini.load(settingsPath());
    size_t at = 0;
    for (const auto& kv : ini.kv) {
        if (kv.first.rfind("wsetup.", 0) != 0 || at >= g_saved.size()) continue;
        const std::vector<std::string> p = util::split(kv.second, '|');
        if (p.size() < 3) continue;
        Saved sv;
        sv.name = cleanSaveName(p[1]);
        sv.kit.weapon = uint32_t(strtoul(p[0].c_str(), nullptr, 16));
        for (const std::string& pr : util::split(p[2], ','))
            if (const size_t c = pr.find(':'); c != std::string::npos)
                sv.kit.slots.push_back({uint32_t(strtoul(pr.substr(0, c).c_str(), nullptr, 16)), uint32_t(strtoul(pr.substr(c + 1).c_str(), nullptr, 16))});
        if (sv.kit.weapon && !sv.name.empty()) g_saved[at++] = sv;
    }
    if (at) {
        g_wCount = std::max(kWStart, std::min(kWMax, int((at + 9) / 10 * 10)));
        storeSaved();
        std::vector<std::pair<std::string, std::string>> keep;
        for (auto& kv : ini.kv)
            if (kv.first.rfind("wsetup.", 0) != 0) keep.push_back(kv);
        ini.kv = std::move(keep);
        ini.saveSoon(settingsPath(), "# Aerosine settings (written by the menu; safe to edit while the game is closed)\n");
    }
}
int freeSlot() {
    for (int i = 0; i < g_wCount; ++i)
        if (g_saved[size_t(i)].empty()) return i;
    return -1;
}
int usedSlots() {
    int n = 0;
    for (const Saved& s : g_saved) n += !s.empty();
    return n;
}
// The weapon g_weapon (or the one in your hands) as it is now, into slot i.
void saveWeaponInto(int i, uint32_t weapon, const std::string& name) {
    Saved sv;
    sv.name = cleanSaveName(name);
    if (sv.name.empty()) sv.name = weapons::label(weapon);
    if (!readKit(game::me(), weapon, &sv.kit))
        return util::notify("%s", i18n::tr("Own the weapon first (as Jason or Lucia): there's nothing on it to save").c_str());
    g_saved[size_t(i)] = sv;
    storeSaved();
    util::notify(i18n::tr("Saved \"%s\" in slot %d: %s").c_str(), sv.name.c_str(), i + 1, kitText(sv.kit).c_str());
    ui::refresh();
}
// Worker fiber: a saved weapon put back 1:1 (given first when you don't have it).
void putOnJob(int i) {
    if (i < 0 || i >= kWMax || g_saved[size_t(i)].empty()) return;
    const Saved sv = g_saved[size_t(i)];
    jobs::post(util::fmt("Fitting %s", sv.name.c_str()).c_str(), [sv] {
        const Ped me = game::me();
        Gun g;
        if (!weapons::onPed(me, sv.kit.weapon) || !readGun(me, sv.kit.weapon, &g)) {
            weapons::giveKept(me, sv.kit.weapon);  // 0.15.5: theirs from the locker, or a new one that a save keeps
            for (int k = 0; k < 30 && !readGun(me, sv.kit.weapon, &g); ++k) WAIT(100);
        }
        int no = 0;
        const int n = applyKit(me, sv.kit, &no);
        if (WEAPON::HAS_PED_GOT_WEAPON(me, sv.kit.weapon, 0, FALSE)) WEAPON::SET_CURRENT_PED_WEAPON(me, sv.kit.weapon, TRUE, 0, FALSE, FALSE, 0);
        if (n) redraw(me, sv.kit.weapon);
        if (no) util::notify(i18n::tr("%s: %d set, %d the game didn't take").c_str(), sv.name.c_str(), n, no);
        else util::notify(i18n::tr("%s: on (%d changed)").c_str(), sv.name.c_str(), n);
        ui::refresh();
    });
}
void savedRow(ui::Menu& m, int i) {
    const Saved& s = g_saved[size_t(i)];
    const std::string gun = weapons::label(s.kit.weapon);
    m.action(util::fmt("%d. %s", i + 1, s.name.c_str()),
             util::fmt(i18n::tr("Your %s exactly as saved: %s. Enter equips it (giving it first if needed); Right "
                                "opens its page.").c_str(),
                       gun.empty() ? util::fmt("%08X", s.kit.weapon).c_str() : gun.c_str(), kitText(s.kit).c_str()),
             [i] { putOnJob(i); })
        .val([gun] { return gun; })
        .right([i] {
            g_savedSel = i;
            ui::push(g_savedPage);
        }, "Open")
        .thing("weapon_setup", std::to_string(i + 1));
}

// ---- the game's own builds (kWmBuilds: its loadout presets and mod sets, 0.13.0) and the weapon's facts (kWmInfo)
int gunIndex(uint32_t w) {
    for (size_t i = 0; i < std::size(kWmWeapons); ++i)
        if (kWmWeapons[i].weapon == w) return int(i);
    return -1;
}
int buildCount(uint32_t w) {
    const int gi = gunIndex(w);
    int n = 0;
    for (const WmBuild& b : kWmBuilds) n += b.weapon == gi;
    return n;
}
// A build as a whole setup: Stock Setup, then the build's own parts and finishes over it.
std::vector<std::pair<int, uint32_t>> buildPlan(const WmWeapon& g, const WmBuild& b) {
    std::vector<std::pair<int, uint32_t>> plan = planFor(g, Stock, true);
    for (uint16_t k = 0; k < b.count; ++k) {
        const WmBuildSlot& bs = kWmBuildSlots[b.first + k];
        for (auto& [si, h] : plan)
            if (kWmSlots[si].slot == bs.slot) h = bs.part;
    }
    return plan;
}
// "Flash Hider, 40-Round Polymer, Stiff Tip Ranger + 2 more" (parts first; finishes counted), and every part for the help.
std::pair<std::string, std::string> buildText(const WmWeapon& g, const WmBuild& b) {
    std::vector<std::string> parts, all;
    int finishes = 0;
    for (uint16_t k = 0; k < b.count; ++k) {
        const WmBuildSlot& bs = kWmBuildSlots[b.first + k];
        for (uint16_t i = 0; i < g.count; ++i) {
            const WmSlot& s = kWmSlots[g.first + i];
            if (s.slot != bs.slot) continue;
            const Choices c = choicesOf(s);
            std::string name;
            for (size_t j = 0; j < c.hash.size(); ++j)
                if (c.hash[j] == bs.part) name = c.name[j];
            const std::string label = s.finish ? i18n::tr(kindPart(s.kind, true)) + " " + i18n::tr(kindPart(s.kind, false))
                                               : i18n::tr(kindPart(s.kind, false));
            all.push_back(label + ": " + name);
            if (s.finish) ++finishes;
            else parts.push_back(name);
        }
    }
    std::string head;
    for (size_t i = 0; i < parts.size() && i < 3; ++i) head += (i ? ", " : "") + parts[i];
    if (parts.size() > 3) head += util::fmt(i18n::tr(" + %d more").c_str(), int(parts.size() - 3));
    if (finishes) head += (head.empty() ? "" : ", ") + util::fmt(i18n::tr(finishes == 1 ? "%d finish" : "%d finishes").c_str(), finishes);
    std::string desc;
    for (const std::string& s : all) desc += (desc.empty() ? "" : "; ") + s;
    return {head, desc};
}

void gunRow(ui::Menu& m, uint32_t w, const std::string& value) {
    const std::string name = weapons::label(w).empty() ? util::fmt("%08X", w) : weapons::label(w);
    m.link(name, g_gunMenu, "Its parts, finishes, unique variants and setups.", [w] { g_weapon = w; g_pick.clear(); });
    if (!value.empty()) m.val([value] { return value; });
}

void buildGun(ui::Menu& m) {
    const WmWeapon* g = findGun(g_weapon);
    m.title = weapons::label(g_weapon);
    if (!g) return;
    readNow();
    if (!g_owned) {
        m.info(g_whyNot == "inventory" ? "Only Jason and Lucia" : "Not Yours Yet",
               g_whyNot == "inventory" ? "Weapon parts live in a story character's inventory: play as Jason or Lucia."
                                       : "Parts go on a weapon you own: give it to yourself first.");
        if (g_whyNot != "inventory") {
            const uint32_t w = g_weapon;
            m.action("Give It to Me", "Into your hands, as Give Weapons gives it; then its parts can be fitted.", [w] {
                weapons::giveMe(w);
                jobs::post("Reading the weapon", [w] {  // its record can come a moment later (DineshSolanki's #575)
                    Gun got;
                    for (int i = 0; i < 10 && !readGun(game::me(), w, &got); ++i) WAIT(50);
                    ui::refresh();
                });
            });
        }
    } else {
        const Totals t = totalsOf(*g, g_gun);
        m.link("About This Weapon", g_aboutMenu, "Its class, maker, caliber, magazine, damage, range and shop stats, "
               "from the game's own data.");
        m.info("Part Stats", "What the fitted parts add or take away, as the shop counts them: Handling, Accuracy, Range.",
               [t] { const std::string s = statText(t.handling, t.accuracy, t.range); return s.empty() ? i18n::tr("Stock") : s; });
    }
    // parts, in catalog order
    int partSlots = 0, finishSlots = 0;
    for (uint16_t i = 0; i < g->count; ++i) {
        const int si = g->first + i;
        const WmSlot& s = kWmSlots[si];
        if (s.finish) { ++finishSlots; continue; }
        ++partSlots;
        const Choices c = choicesOf(s);
        if (!g_pick.count(s.slot)) g_pick[s.slot] = currentChoice(s, c);
        // Short: each part's shop stats as H(andling) A(ccuracy) R(ange) changes, and what it needs.
        std::string list;
        for (size_t k = 0; k < c.part.size(); ++k) {
            if (!c.part[k]) continue;
            const WmPart& p = *c.part[k];
            std::string st;
            if (p.handling) st += util::fmt(" H%+d", p.handling);
            if (p.accuracy) st += util::fmt(" A%+d", p.accuracy);
            if (p.range) st += util::fmt(" R%+d", p.range);
            const std::string nd = needText(p.needs);
            if (st.empty() && nd.empty()) continue;
            list += (list.empty() ? " " : "; ") + c.name[k] + st + (nd.empty() ? "" : " (" + util::fmt(i18n::tr("needs %s").c_str(), nd.c_str()) + ")");
        }
        std::string desc = i18n::tr("Left / Right to choose, Enter to fit it.");
        if (!list.empty()) desc += " " + i18n::tr("H handling, A accuracy, R range:") + list + ".";
        const uint32_t w = g_weapon;
        const std::vector<uint32_t> hashes = c.hash;
        const std::vector<std::string> names = c.name;
        const uint32_t slot = s.slot;
        m.list(i18n::tr(kindPart(s.kind, false)), &g_pick[s.slot], c.name, desc).noSave()
            .onEnter([w, si, slot, hashes, names] {
                const int k = g_pick[slot];
                if (k < 0 || k >= int(hashes.size())) return;
                applyJob(w, si, hashes[size_t(k)], names[size_t(k)]);
            });
        if (!g_owned) m.na();
    }
    if (finishSlots) m.link("Finishes", g_finishMenu, "Colors, coatings, wood stains and camo, region by region: the game's own palettes.")
                         .val([finishSlots] { return util::fmt("%d", finishSlots); });
    int variants = 0;
    const int vp = weapons::variantsOf(g_weapon, &variants);
    if (variants) m.link("Unique Variants", vp, "This weapon's named variants: each replaces its base part.")
                      .val([variants] { return util::fmt("%d", variants); });
    if (const int builds = buildCount(g_weapon))
        m.link("Game Builds", g_buildsMenu, "The game's own setups for this weapon, as gangs, cops and others carry "
               "it. Enter fits one whole.").val([builds] { return util::fmt("%d", builds); });
    const uint32_t w = g_weapon;
    m.action("Stock Setup", "Every part back to the one it comes with, optional ones off, finishes the game's own.", [w] {
        if (const WmWeapon* gg = findGun(w)) setupJob(w, planFor(*gg, Stock, true), i18n::tr("Stock Setup"));
    });
    m.action("Best Handling", "In each slot the part that handles best (then the most of the rest). Finishes stay.", [w] {
        if (const WmWeapon* gg = findGun(w)) setupJob(w, planFor(*gg, BestHandling, false), i18n::tr("Best Handling"));
    });
    m.action("Best Accuracy", "In each slot the most accurate part. Finishes stay.", [w] {
        if (const WmWeapon* gg = findGun(w)) setupJob(w, planFor(*gg, BestAccuracy, false), i18n::tr("Best Accuracy"));
    });
    m.action("Best Range", "In each slot the part with the most range. Finishes stay.", [w] {
        if (const WmWeapon* gg = findGun(w)) setupJob(w, planFor(*gg, BestRange, false), i18n::tr("Best Range"));
    });
    m.action("Random Setup", "Anything in every slot, finishes too.", [w] {
        if (const WmWeapon* gg = findGun(w)) setupJob(w, planFor(*gg, Random, true), i18n::tr("Random Setup"));
    });
    m.action("Save This Weapon...", "Saves it exactly as it is now (parts, finishes, unique variant) in the first "
             "free Saved Weapons slot.", [] {
        loadSaved();
        const int slot = freeSlot();
        if (slot < 0) return util::notify(g_wCount < kWMax ? "Every slot is used: Add More Slots on Saved Weapons" : "All 200 slots are used");
        const uint32_t w = g_weapon;
        ui::textInput("Name this weapon:", weapons::label(w), [slot, w](const std::string& s) { saveWeaponInto(slot, w, s); });
    });
    if (!g_owned) for (size_t k = m.items.size() - 6; k < m.items.size(); ++k) m.items[k].badge = ui::Badge::NA;
    loadSaved();
    for (int i = 0; i < kWMax; ++i)
        if (!g_saved[size_t(i)].empty() && g_saved[size_t(i)].kit.weapon == g_weapon) savedRow(m, i);
    gunplayRows(m);
}

void buildFinishes(ui::Menu& m) {
    const WmWeapon* g = findGun(g_weapon);
    if (!g) return;
    m.title = weapons::label(g_weapon) + " - " + i18n::tr("Finishes");
    for (const char* r : kWmRegions) {
        int n = 0;
        for (uint16_t i = 0; i < g->count; ++i) {
            const WmSlot& s = kWmSlots[g->first + i];
            n += s.finish && kindPart(s.kind, true) == r;
        }
        if (!n) continue;
        const std::string reg = r;
        m.link(i18n::tr(r), g_regionMenu, "Its color and coating (or stain, or pattern): the game's own palette.", [reg] { g_region = reg; })
            .val([n] { return util::fmt("%d", n); });
    }
}
void buildRegion(ui::Menu& m) {
    const WmWeapon* g = findGun(g_weapon);
    if (!g) return;
    m.title = i18n::tr(g_region);
    readNow();
    const uint32_t w = g_weapon;
    int n = 0;
    for (uint16_t i = 0; i < g->count; ++i) {
        const int si = g->first + i;
        const WmSlot& s = kWmSlots[si];
        if (!s.finish || kindPart(s.kind, true) != g_region) continue;
        ++n;
        const Choices c = choicesOf(s);
        if (!g_pick.count(s.slot)) g_pick[s.slot] = currentChoice(s, c);
        const std::vector<uint32_t> hashes = c.hash;
        const std::vector<std::string> names = c.name;
        const uint32_t slot = s.slot;
        const std::string aspect = kindPart(s.kind, false);
        m.list(i18n::tr(aspect == "Finish" ? "Finish" : aspect) + (aspect == "Finish" && n > 1 ? util::fmt(" %d", n) : ""), &g_pick[s.slot], c.name,
               util::fmt(i18n::tr("%d to choose from. Left / Right to choose, Enter to apply it; Game's Own takes it off.").c_str(), int(c.hash.size()) - 1))
            .noSave()
            .onEnter([w, si, slot, hashes, names] {
                const int k = g_pick[slot];
                if (k < 0 || k >= int(hashes.size())) return;
                applyJob(w, si, hashes[size_t(k)], names[size_t(k)]);
            });
        if (!g_owned) m.na();
    }
}
}  // namespace

bool customizable(uint32_t w) { return findGun(w) != nullptr; }

// ---- Kits: a weapon's setup 1:1 (Saved Loadouts, Saved Weapons) ----
bool readKit(const Ped& p, uint32_t weapon, Kit* out) {
    *out = Kit{};
    out->weapon = weapon;
    const WmWeapon* g = findGun(weapon);
    Gun gun;
    if (!g || !readGun(p, weapon, &gun)) return false;
    if (const Part* b = basePart(gun)) out->base = b->item;
    if (const uint32_t v = wornVariant(gun)) out->base = v;  // 0.15.0 (#413): the one it wears
    for (uint16_t i = 0; i < g->count; ++i) {
        const WmSlot& s = kWmSlots[g->first + i];
        uint32_t on = 0;
        for (const Part& pt : gun.parts)
            if (pt.slot == s.slot && pt.fitted && inUse(gun, pt)) on = pt.item;
        out->slots.push_back({s.slot, on});
    }
    return true;
}
std::string encodeKit(const Kit& k) {
    std::string s = util::fmt("%08X:%08X:", k.weapon, k.base);
    for (size_t i = 0; i < k.slots.size(); ++i) s += util::fmt("%s%08X=%08X", i ? "," : "", k.slots[i].first, k.slots[i].second);
    return s;
}
bool decodeKit(const std::string& s, Kit* out) {
    *out = Kit{};
    const std::vector<std::string> f = util::split(s, ':');
    if (f.size() < 2) return false;
    out->weapon = uint32_t(strtoul(f[0].c_str(), nullptr, 16));
    out->base = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
    if (f.size() > 2)
        for (const std::string& pr : util::split(f[2], ','))
            if (const size_t eq = pr.find('='); eq != std::string::npos)
                out->slots.push_back({uint32_t(strtoul(pr.substr(0, eq).c_str(), nullptr, 16)), uint32_t(strtoul(pr.substr(eq + 1).c_str(), nullptr, 16))});
    return out->weapon != 0;
}
std::string kitText(const Kit& k) {
    const WmWeapon* g = findGun(k.weapon);
    int parts = 0, fins = 0;
    for (const auto& [slot, part] : k.slots) {
        if (!part || !g) continue;
        for (uint16_t i = 0; i < g->count; ++i)
            if (kWmSlots[g->first + i].slot == slot) {
                bool dflt = false;  // a slot's own default part isn't "a part"
                const WmSlot& s = kWmSlots[g->first + i];
                for (uint16_t q = 0; s.palette < 0 && q < s.count; ++q) dflt |= kWmParts[s.first + q].hash == part && (kWmParts[s.first + q].flags & 1);
                if (!dflt) (s.finish ? fins : parts) += 1;
            }
    }
    std::string t;
    if (g && k.base && k.base != g->basePart) t = i18n::tr("unique variant");
    if (parts) t += (t.empty() ? "" : ", ") + util::fmt(i18n::tr(parts == 1 ? "%d part" : "%d parts").c_str(), parts);
    if (fins) t += (t.empty() ? "" : ", ") + util::fmt(i18n::tr(fins == 1 ? "%d finish" : "%d finishes").c_str(), fins);
    return t.empty() ? i18n::tr("stock") : t;
}
// Worker fiber: the base part first (a unique variant, or the standard one back: in the gun's own slot), then every slot.
// 0.14.2 (#345): the gun is read once, and again only after a part went on or off (a fit can change what the other
// slots hold); it read the whole gun again for every slot, 10 to 15 times a weapon, without a WAIT between them, and a
// loadout ran 2 s in one frame. A WAIT follows every read and every fit, so no stretch of it holds the frame.
static int applyKitOn(const Ped& p, const Kit& k, int* failedOut) {
    const WmWeapon* g = findGun(k.weapon);
    int changed = 0, failed = 0;
    if (!g) return 0;
    Gun gun;
    if (!readGun(p, k.weapon, &gun)) {
        if (failedOut) *failedOut = 1;
        return 0;
    }
    WAIT(0);
    bool stale = false;  // a part went on or off since the gun was read
    const Part* b = basePart(gun);
    // 0.15.0 (#413): against the base part it wears; a unique variant goes on last, since a part brings the standard one back.
    const uint32_t variant = weapons::isVariant(k.weapon, k.base) ? k.base : 0;
    const uint32_t wears = wornVariant(gun) ? wornVariant(gun) : b ? b->item : 0;
    if (!variant && k.base && g->baseSlot && wears != k.base) {
        const std::string r = fit(p, k.weapon, k.base, g->baseSlot);
        (r.empty() ? changed : failed) += 1;
        stale = true;
        WAIT(0);
    }
    for (const auto& [slot, part] : k.slots)
        for (uint16_t i = 0; i < g->count; ++i) {
            const int si = g->first + i;
            if (kWmSlots[si].slot != slot) continue;
            if (stale) {
                const bool read = readGun(p, k.weapon, &gun);
                WAIT(0);
                if (!read) {  // gone meanwhile: what's left can't be checked
                    ++failed;
                    break;
                }
                stale = false;
            }
            uint32_t on = 0;
            for (const Part& pt : gun.parts)
                if (pt.slot == slot && pt.fitted && inUse(gun, pt)) on = pt.item;
            if (on == part) break;
            (setSlot(k.weapon, kWmSlots[si], part, nullptr).empty() ? changed : failed) += 1;
            stale = true;
            WAIT(0);
            break;
        }
    if (variant && g->baseSlot && readGun(p, k.weapon, &gun) && wornVariant(gun) != variant) {
        const std::string r = fit(p, k.weapon, variant, g->baseSlot);
        (r.empty() ? changed : failed) += 1;
        WAIT(0);
    }
    if (failedOut) *failedOut = failed;
    return changed;
}
// 0.15.0 (#413): on every carried copy, as Customize Weapons fits a part. Each give adds a copy (a loadout gives its guns),
// and the one in your hands can be any of them: in game, a KZ-59 had three, the first got the parts and another was held.
// The counts are one gun's, the most any copy needed.
int applyKit(const Ped& p, const Kit& k, int* failedOut) {
    int changed = 0, failed = 0;
    onEveryCarriedCopy(k.weapon, [&] {
        int no = 0;
        changed = std::max(changed, applyKitOn(p, k, &no));
        failed = std::max(failed, no);
    });
    util::log("wmods: setup on %08X: %zu carried copies, %d changed, %d not taken", k.weapon, carriedCopies(p, k.weapon).size(), changed, failed);
    if (failedOut) *failedOut = failed;
    return changed;
}

int buildMenu() {
    g_menu = ui::create("Customize Weapons", "weapon_customize");
    g_gunMenu = ui::create("Weapon", "weapon_customize_gun");
    g_finishMenu = ui::create("Finishes", "weapon_finishes");
    g_buildsMenu = ui::create("Game Builds", "weapon_builds");
    g_aboutMenu = ui::create("About This Weapon", "weapon_about");
    ui::get(g_buildsMenu).remember = false;
    ui::get(g_aboutMenu).remember = false;
    ui::get(g_buildsMenu).rebuild = [](ui::Menu& m) {
        const WmWeapon* g = findGun(g_weapon);
        const int gi = gunIndex(g_weapon);
        m.title = weapons::label(g_weapon) + " - " + i18n::tr("Game Builds");
        if (!g) return;
        readNow();
        int n = 0;
        for (const WmBuild& b : kWmBuilds) {
            if (b.weapon != gi) continue;
            ++n;
            const auto [head, all] = buildText(*g, b);
            const uint32_t w = g_weapon;
            const WmBuild bb = b;
            const std::string label = util::fmt("%d. %s", n, head.c_str());
            m.action(label, util::fmt(i18n::tr("Fits this whole setup (the rest stock): %s.").c_str(), all.c_str()), [w, bb, n] {
                if (const WmWeapon* gg = findGun(w)) setupJob(w, buildPlan(*gg, bb), util::fmt(i18n::tr("Game Build %d").c_str(), n));
            });
            if (!g_owned) m.na();
        }
    };
    ui::get(g_aboutMenu).rebuild = [](ui::Menu& m) {
        const int gi = gunIndex(g_weapon);
        m.title = weapons::label(g_weapon) + " - " + i18n::tr("About");
        if (gi < 0) return;
        const WmInfo& f = kWmInfo[gi];
        auto text = [&m](const char* label, const char* v, const char* desc) {
            if (v && *v) m.info(label, desc, [s = std::string(v)] { return i18n::tr(s.c_str()); });
        };
        text("Class", f.cls, "What the shop calls it.");
        text("Maker", f.maker, "Who makes it.");
        text("Caliber", f.caliber, "The round it fires.");
        text("Firing Mode", f.mode, "How it fires.");
        if (f.clip) m.info("Magazine", "Rounds in a magazine as it comes (magazine parts change it).", [c = f.clip] { return util::fmt("%d", c); });
        if (f.ammoMax) m.info("Most Ammo", "The most ammo of its kind you can carry.", [c = f.ammoMax] { return util::fmt("%d", c); });
        if (f.hit > 0) m.info("Damage per Hit", "The game's base damage of one hit, before headshots, armour and falloff.",
                              [d = f.hit] { return util::fmt("%.0f", d); });
        if (f.reach > 0) m.info("Range", "How far its shots reach.", [r = f.reach] { return util::fmt("%.0f m", r); });
        if (f.accuracy || f.damage || f.handling || f.range) {
            auto bar = [](int v) { return util::fmt("%d / 100", v); };
            m.info("Shop: Accuracy", "The gun shop's bar, before parts.", [b = bar(f.accuracy)] { return b; });
            m.info("Shop: Damage", "The gun shop's bar, before parts.", [b = bar(f.damage)] { return b; });
            m.info("Shop: Handling", "The gun shop's bar, before parts.", [b = bar(f.handling)] { return b; });
            m.info("Shop: Range", "The gun shop's bar, before parts.", [b = bar(f.range)] { return b; });
        }
        if (g_owned) {
            const WmWeapon* g = findGun(g_weapon);
            if (g) {
                const Totals t = totalsOf(*g, g_gun);
                m.info("Your Parts Add", "What the fitted parts add or take away, as the shop counts them.",
                       [t] { const std::string s = statText(t.handling, t.accuracy, t.range); return s.empty() ? i18n::tr("Nothing (stock)") : s; });
            }
        }
    };
    g_regionMenu = ui::create("Finish", "weapon_finish_region");
    g_setupsMenu = ui::create("Saved Weapons", "weapon_setups");
    g_savedPage = ui::create("Saved Weapon", "weapon_saved");
    g_saveAsPage = ui::create("Save Weapon in Hand As...", "weapon_save_as");
    g_allMenu = ui::create("Every Weapon", "weapon_customize_all");
    for (int id : {g_gunMenu, g_finishMenu, g_regionMenu, g_setupsMenu, g_savedPage, g_saveAsPage}) ui::get(id).remember = false;
    ui::get(g_allMenu).copies = true;  // the weapons again: Search All finds them as weapons, not as these links
    ui::get(g_gunMenu).rebuild = buildGun;
    ui::get(g_finishMenu).rebuild = buildFinishes;
    ui::get(g_regionMenu).rebuild = buildRegion;
    ui::get(g_menu).rebuild = [](ui::Menu& m) {
        const Ped me = game::me();
        const uint32_t h = held(me);
        if (customizable(h)) {
            const std::string name = weapons::label(h);
            m.link("Weapon in Hand", g_gunMenu, "The weapon you're holding: its parts, finishes, unique variants and setups.",
                   [h] { g_weapon = h; g_pick.clear(); })
                .val([name] { return name; });
        } else {
            m.info("Weapon in Hand", "Hold a firearm (or a knife, a bat...) to customize it here.", [] { return i18n::tr("None"); });
        }
        for (uint32_t w : weapons::carriedList(me))
            if (customizable(w) && w != h) gunRow(m, w, i18n::tr("Carried"));
        m.link("Every Weapon", g_allMenu, "Every weapon with parts or finishes (85). Ones you don't have can be "
                                          "given from there.")
            .val([] { return util::fmt("%zu", std::size(kWmWeapons)); });
        m.action("Search Weapons", "Find a weapon that takes parts by typing its name, and open its page here.", [] { search::openIn("Customize Weapons"); })
            .val([] { return std::string("/"); });
        m.link("Saved Weapons", g_setupsMenu, "Up to 200 weapons saved exactly (parts, finishes, unique variant). "
               "Enter puts one back, giving it first if needed.").val([] {
            loadSaved();
            return util::fmt("%d", usedSlots());
        });
        gunplayRows(m);
    };
    // Search All (0.13.0): the weapons that take parts, by name, each opening its Customize Weapons page.
    search::addSource("Customize Weapons", [](ui::Menu& m, const std::string& q) {
        const std::string l = searchtext::fold(util::trim(q));
        if (l.empty()) return;
        std::vector<std::pair<std::string, uint32_t>> hits;
        for (const WmWeapon& g : kWmWeapons) {
            const std::string nm = weapons::label(g.weapon);
            if (!nm.empty() && searchtext::fold(nm).find(l) != std::string::npos) hits.push_back({nm, g.weapon});
        }
        std::sort(hits.begin(), hits.end());
        for (const auto& h : hits) gunRow(m, h.second, "");
    }, {}, false);  // Everything already lists these weapons (as Weapons): only through Look In or Search Weapons
    ui::get(g_allMenu).rebuild = [](ui::Menu& m) {
        std::vector<std::pair<std::string, uint32_t>> all;
        for (const WmWeapon& g : kWmWeapons) all.push_back({weapons::label(g.weapon), g.weapon});
        std::sort(all.begin(), all.end());
        for (const auto& [name, w] : all)
            if (!name.empty()) gunRow(m, w, "");
    };
    ui::get(g_setupsMenu).rebuild = [](ui::Menu& m) {
        loadSaved();
        m.action("Save Weapon in Hand...", "Saves the weapon in your hands exactly as it is (parts, finishes, unique "
                 "variant) in the first free slot.", [] {
            const uint32_t w = held(game::me());
            if (!customizable(w)) return util::notify("Hold the weapon you want to save first");
            const int slot = freeSlot();
            if (slot < 0) return util::notify(g_wCount < kWMax ? "Every slot is used: Add More Slots, or Save Weapon in Hand As... over one"
                                                               : "All 200 slots are used: Save Weapon in Hand As... over one");
            ui::textInput("Name this weapon:", weapons::label(w), [slot, w](const std::string& s) { saveWeaponInto(slot, w, s); });
        });
        m.link("Save Weapon in Hand As...", g_saveAsPage, "Into a slot you pick, replacing what's there.");
        for (int i = 0; i < g_wCount; ++i)
            if (!g_saved[size_t(i)].empty()) savedRow(m, i);
        m.info("Free Slots", "Saved weapons are kept in Aerosine\\weapons_saved.ini.",
               [] { return util::fmt("%d / %d", g_wCount - std::min(g_wCount, usedSlots()), g_wCount); });
        if (g_wCount < kWMax)
            m.action("Add More Slots", util::fmt(i18n::tr("10 more weapon slots (%d now, up to %d).").c_str(), g_wCount, kWMax), [] {
                g_wCount = std::min(kWMax, g_wCount + 10);
                storeSaved();
                ui::refresh();
            });
    };
    ui::get(g_saveAsPage).rebuild = [](ui::Menu& m) {
        loadSaved();
        for (int i = 0; i < g_wCount; ++i) {
            const Saved& sv = g_saved[size_t(i)];
            m.action(sv.empty() ? util::fmt(i18n::tr("%d. (empty)").c_str(), i + 1) : util::fmt("%d. %s", i + 1, sv.name.c_str()),
                     sv.empty() ? i18n::tr("Saves the weapon in your hands here.") : i18n::tr("Replaces this one with the weapon in your hands."), [i] {
                const uint32_t w = held(game::me());
                if (!customizable(w)) return util::notify("Hold the weapon you want to save first");
                const std::string def = g_saved[size_t(i)].empty() ? weapons::label(w) : g_saved[size_t(i)].name;
                ui::textInput("Name this weapon:", def, [i, w](const std::string& s) {
                    saveWeaponInto(i, w, s);
                    ui::pop();
                });
            });
        }
    };
    ui::get(g_savedPage).rebuild = [](ui::Menu& m) {
        loadSaved();
        if (g_savedSel < 0 || g_savedSel >= kWMax || g_saved[size_t(g_savedSel)].empty()) return;
        const Saved& sv = g_saved[size_t(g_savedSel)];
        m.title = sv.name;
        m.action("Put It On", "Equips the weapon exactly as saved: parts, finishes and unique variant (given first "
                              "if needed).",
                 [] { putOnJob(g_savedSel); });
        m.action("Overwrite With It As It Is Now", "Saves this weapon again as you have it now.", [] {
            const Saved& cur = g_saved[size_t(g_savedSel)];
            saveWeaponInto(g_savedSel, cur.kit.weapon, cur.name);
        });
        const uint32_t w = sv.kit.weapon;
        m.link("Customize It", g_gunMenu, "Its page in Customize Weapons.", [w] { g_weapon = w; g_pick.clear(); });
        m.action("Rename...", "Give it a new name.", [] {
            ui::textInput("New name:", g_saved[size_t(g_savedSel)].name, [](const std::string& s) {
                const std::string n = cleanSaveName(s);
                if (n.empty() || g_savedSel < 0 || g_saved[size_t(g_savedSel)].empty()) return;
                g_saved[size_t(g_savedSel)].name = n;
                storeSaved();
                ui::refresh();
            });
        });
        m.action("Delete", "Press twice to empty this slot.", [] {
            const double t = util::now();
            if (t > g_wDeleteArmed) { g_wDeleteArmed = t + 3.0; return util::notify("Press Delete again to confirm"); }
            g_wDeleteArmed = 0;
            const std::string n = g_saved[size_t(g_savedSel)].name;
            g_saved[size_t(g_savedSel)] = Saved{};
            g_savedSel = -1;
            storeSaved();
            util::notify("Deleted \"%s\"", n.c_str());
            ui::pop();
        });
        // what's on it, slot by slot
        const WmWeapon* g = findGun(w);
        if (g && sv.kit.base && sv.kit.base != g->basePart)
            m.info("Unique Variant", "", [b = sv.kit.base, n = std::string(i18n::nameHash("weapon", sv.kit.base, ""))] {
                return n.empty() ? util::fmt("%08X", b) : n;
            });
        for (const auto& [slot, part] : sv.kit.slots) {
            if (!g || !part) continue;
            for (uint16_t i = 0; i < g->count; ++i) {
                const WmSlot& s = kWmSlots[g->first + i];
                if (s.slot != slot) continue;
                const Choices c = choicesOf(s);
                std::string name;
                for (size_t k = 0; k < c.hash.size(); ++k)
                    if (c.hash[k] == part) name = c.name[k];
                const std::string label = s.finish ? i18n::tr(kindPart(s.kind, true)) + " " + i18n::tr(kindPart(s.kind, false))
                                                   : i18n::tr(kindPart(s.kind, false));
                m.info(label, "", [name] { return name; });
            }
        }
    };
    // Favorites: = on a saved weapon puts it on Favorites > Saved Weapons.
    favorites::addKind("weapon_setup", "Saved Weapons", "Your favorite saved weapons: Enter puts one on, exactly as saved.",
                       [](ui::Menu& m, const std::string& id) {
        loadSaved();
        const int i = atoi(id.c_str()) - 1;
        if (i < 0 || i >= kWMax || g_saved[size_t(i)].empty()) return false;
        savedRow(m, i);
        return true;
    });
    return g_menu;
}
}  // namespace wmods
