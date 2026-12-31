// Kerosene - Weapons.
//
// What GTA VI 1.0.2.1 offers, and what is used here (each checked in game unless marked EXP):
//  * The catalog (0.13.0, issue #17): every weapon is an item of class "weapon" in the game's item catalog
//    (catalog_sp.zmt), 130 of them besides Unarmed; tools/re/gen_weapons.py writes them into weapons_catalog.inc with
//    the catalog's own labels (name, class, maker, caliber, firing mode, description, in every language the game
//    has) and its categories. Up to 0.12 the list was the game's weapon text table (8756a159d58e61f7), which names
//    113 weapons and also holds calibers and makers: 17 weapons were never listed (a second H-AT, more Shovels and
//    Binoculars, a throwable and twelve Unarmed-type items no table names). IS_WEAPON_VALID still decides what's
//    shown (checked in game: true for 0x5875B5DC Klose K17). research/weapons/CATALOG.md.
//  * Unique variants (0.13.0, EXP): a gun with a one-of-a-kind part (weapon mod items tagged 0x1F303E41, "a unique
//    variant exclusive to <shop>"), each fitting its gun's own slot. Kerosene gives the gun, then the part, and puts
//    the part on as the wardrobe puts a phone case on (found in the inventory tree, then
//    _INVENTORY_EQUIP_ITEM_WITH_GUID in the gun's slot).
//  * Kinds: GET_WEAPONTYPE_GROUP returns joaat("GROUP_<name>") (checked: Klose K17 -> GROUP_PISTOL).
//  * Giving: weapons are inventory items; VI_GIVE_ITEM_TO_PED_ASYNC adds them (vspawn::giveItemRaw). The game's
//    weapon collections (_GIVE_WEAPON_COLLECTION_TO_PED, cheat loadouts) don't touch a story character's inventory.
//    The give's last cell picks how it lands (the native's body, RVA 0x192DE36, research\weapons\NOTES.md):
//    0 = equip if there's room, 1 = the game's pickup behaviour (swap: the weapon already in that place is dropped),
//    2 = skip the room check and don't equip. Its high half says what to do with no room (0 refuse, 1 drop the
//    weapon in that place as a pickup, 2 remove it).
//  * What you carry: 2 long guns, 2 handguns, 1 melee and a throwable, on fixed places on the body; the wheel shows
//    only those. Raising the game's carry-limit numbers (carry.cpp, lab only) adds no places (tested 2026-12-05). A give
//    that equips into a full place plays "take the new one, throw the old one", and many in a row queue those up (the
//    melee loop of 0.8.x's Give All). So there is no Give All: Loadouts (below) choose what goes in those places and
//    swap by removing first, so nothing is thrown or dropped.
//  * Ammo: GET_PED_AMMO_TYPE_FROM_WEAPON / GET_MAX_AMMO / SET_PED_AMMO_BY_TYPE; no reload with
//    SET_PED_INFINITE_AMMO_CLIP. Remove All Ammo writes the game's ammo records (ammo.cpp, 0.12.1, #120): no native
//    lowers the ammo on 1.0.2.1, and the natives can't fill a record it emptied (those are filled the same way).
//  * Impact effects: IS_PED_SHOOTING, then a synchronous line probe from the camera along its aim
//    (START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE + GET_SHAPE_TEST_RESULT, checked in game: status 2,
//    hit flag, end point, entity) and ADD_EXPLOSION / START_SCRIPT_FIRE / teleport / delete / push at the hit.
//
// Translations (0.10.0): weapon and category names in the selected language, by xuanwoa (github.com/xuanwoa, pull
// request #15).
#include "kerosene.h"
#include "gun_locker.h"
#include "saved_lines.h"
#include "search_text.h"
#include "undo.h"

#include "weapons_catalog.inc"

namespace weapons {
namespace {
struct Weapon {
    uint32_t hash;
    std::string name;  // English, as the catalog names it ("Claw Hammer #2"); shownName() is the selected language's
    uint32_t group;    // GET_WEAPONTYPE_GROUP: the kind for loadouts
    int cat;           // kCatNames index
    const CatWeapon* c;
};
std::vector<Weapon> g_all;  // the catalog's weapons the running game accepts, in catalog order (category, then name)
bool g_validated = false;
int g_rejected = 0;         // catalog weapons IS_WEAPON_VALID said no to
int g_catMenu = -1, g_cat = 0;
int g_varMenu = -1, g_varGunPage = -1, g_makerMenu = -1, g_makerPage = -1, g_maker = 0;
uint32_t g_varGun = 0;  // the weapon whose unique variants the page shows
constexpr int kCatCount = int(sizeof kCatNames / sizeof kCatNames[0]);
constexpr int kCatStory = kCatCount - 2, kCatHidden = kCatCount - 1;  // "Story & NPC Versions", "Hidden & Unused"
std::vector<int> g_cats;            // categories with weapons, in order
std::vector<std::string> g_makers;  // makers with weapons, by name
std::vector<const CatVariant*> g_variants;  // unique variants whose gun the game accepts

// The game's weapon groups (GET_WEAPONTYPE_GROUP), for the loadout kinds.
const char* const kGroupNames[][2] = {
    {"GROUP_PISTOL", "Pistols"}, {"GROUP_REVOLVER", "Revolvers"}, {"GROUP_SMG", "SMGs"}, {"GROUP_RIFLE", "Assault Rifles"},
    {"GROUP_REPEATER", "Rifles"}, {"GROUP_MG", "Machine Guns"}, {"GROUP_SHOTGUN", "Shotguns"}, {"GROUP_SNIPER", "Sniper Rifles"},
    {"GROUP_HEAVY", "Heavy & Launchers"}, {"GROUP_THROWN", "Throwables"}, {"GROUP_MELEE", "Melee"},
};

// Options
bool g_infAmmo = false, g_noReload = false, g_oneHit = false;
int g_impact = 0;  // 0 none, 1 explosive, 2 incendiary, 3 teleport, 4 delete, 5 push
const std::vector<std::string> kImpactNames = {"Off", "Explosive", "Incendiary", "Teleport Gun", "Delete Gun", "Force Gun"};
int g_explosionType = 0;
float g_explosionSize = 1.0f;
bool g_explosionSound = true;
double g_nextImpact = 0, g_nextAmmo = 0;

constexpr uint32_t kUnarmed = 0x5595784Fu;
constexpr uint64_t kGiveCount1 = 1ull | (0xFFFFFFFFull << 32);  // one of it
constexpr uint64_t kGiveReason = 0xE4DF46D5ull << 32;            // joaat("default")
// The give's last cell (see the notes at the top). Swap is the game's own pickup: selector 2, and with no room the
// weapon already in that place is dropped as a pickup (high half 1). SwapRemove: the same, but the weapon it replaces
// is removed instead of dropped (high half 2, RVA 0x5D193E1 -> 0x2EC0C50).
enum class Fit : uint64_t { Keep = 0, Swap = 1ull | (1ull << 32), SwapRemove = 1ull | (2ull << 32), Store = 2 };


std::string groupName(uint32_t g) {
    for (const auto& n : kGroupNames)
        if (util::joaat(n[0]) == g) return n[1];
    return "Tools & Other";
}

void validate() {
    if (g_validated) return;
    g_validated = true;
    g_all.clear();
    g_rejected = 0;
    std::string rejected;
    for (const CatWeapon& c : kCatalog) {
        if (c.hash == kUnarmed) continue;
        if (!WEAPON::IS_WEAPON_VALID(c.hash)) {
            ++g_rejected;
            rejected += util::fmt(" %08X", c.hash);
            continue;
        }
        g_all.push_back({c.hash, c.name, WEAPON::GET_WEAPONTYPE_GROUP(c.hash), int(c.cat), &c});
    }
    g_cats.clear();
    for (int k = 0; k < kCatCount; ++k)
        for (const Weapon& w : g_all)
            if (w.cat == k) { g_cats.push_back(k); break; }
    g_makers.clear();
    for (const Weapon& w : g_all)
        if (*w.c->maker && std::find(g_makers.begin(), g_makers.end(), w.c->maker) == g_makers.end()) g_makers.push_back(w.c->maker);
    std::sort(g_makers.begin(), g_makers.end());
    g_variants.clear();
    for (const CatVariant& v : kVariants)
        for (const Weapon& w : g_all)
            if (w.hash == v.base) { g_variants.push_back(&v); break; }
    util::log("weapons: %zu of %zu catalog weapons are weapons in this build, %zu unique variants%s%s", g_all.size(),
              g_all.size() + size_t(g_rejected), g_variants.size(), rejected.empty() ? "" : "; not accepted:", rejected.c_str());
}

const Weapon* find(uint32_t h) {
    for (const Weapon& w : g_all)
        if (w.hash == h) return &w;
    return nullptr;
}
const CatVariant* findVariant(uint32_t mod) {
    for (const CatVariant& v : kVariants)
        if (v.mod == mod) return &v;
    return nullptr;
}
std::string giveVariant(const Ped& p, const CatVariant& v);  // below, with the Give Weapons pages
}  // namespace
// 0.14.2 (afkarxyz's #151): a unique variant has no inventory picture of its own; its card shows its gun's.
uint32_t variantPictureBase(uint32_t mod) {
    const CatVariant* v = findVariant(mod);
    return v ? v->base : 0;
}
namespace {

void fillAmmo(const Ped& p, uint32_t w) {
    ::ammo::topUp(p, w);  // 0.12.1: a gun Remove All Ammo emptied takes no SET_PED_AMMO_BY_TYPE: its record (ammo.cpp)
    uint32_t ammo = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(p, w);
    if (!ammo) return;
    int mx = 0;
    vh::invoke<uint64_t>(0x85DF36CC23E9EDD3ull, p, &mx, w);  // GET_MAX_AMMO(ped, int*, weapon)
    if (mx <= 0) mx = 9999;
    WEAPON::SET_PED_AMMO_BY_TYPE(p, ammo, mx, 0);
}

uint32_t currentWeapon(const Ped& p) {
    alignas(16) uint64_t out[2] = {};
    vh::invoke<uint64_t>(0x465FE2ABC5781BB4ull, p, out, 0, FALSE);  // GET_CURRENT_PED_WEAPON(ped, Hash*, int, bool)
    return uint32_t(out[0]);
}

// On your body, what the wheel shows. IS_PED_CARRYING_WEAPON looks the weapon up in the carried set (RVA 0x1AEEA60,
// the same lookup SET_CURRENT_PED_WEAPON uses).
bool carried(const Ped& p, uint32_t w) { return WEAPON::IS_PED_CARRYING_WEAPON(p, w) != FALSE; }
constexpr uint32_t kWeaponLocker = 0x7A2BBA25u;   // the weapon locker under a character node (item)
// A record of it under p's own character: in the weapon locker, or beside it (tools).
bool recorded(const Ped& p, int inv, uint32_t w) {
    uint64_t node[2];
    inv::PartRec me;
    if (!inv::characterNode(p, inv, node) || !inv::recOf(inv, node, &me)) return false;
    for (uint32_t i = 0; i < me.kids(); ++i) {
        inv::PartRec k;
        if (!inv::childOf(inv, node, i, &k)) continue;
        if (k.item() == w) return true;
        if (k.item() != kWeaponLocker) continue;
        uint64_t locker[2];
        memcpy(locker, k.b, sizeof locker);
        for (uint32_t j = 0; j < k.kids(); ++j) {
            inv::PartRec x;
            if (inv::childOf(inv, locker, j, &x) && x.item() == w) return true;
        }
    }
    return false;
}
// Yours at all: carried, "got", or in the character's inventory. Jason and Lucia share one inventory, and the game's count is for both
// (seen in game 24 Dec 2026: Lucia "owned" a Duke 1922 that she didn't have), so for them it's looked up under the one p is.
bool has(const Ped& p, uint32_t w) {
    if (carried(p, w) || WEAPON::HAS_PED_GOT_WEAPON(p, w, 0, FALSE)) return true;
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(p);
    if (inv == 0 || inv == -1 || INVENTORY::_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inv, w, FALSE) <= 0) return false;
    return game::leadOf(p) < 0 || recorded(p, inv, w);
}

// One give through the game's inventory (worker fiber: it waits for the game's answer, a few frames).
// Weapons are inventory items: VI_GIVE_ITEM_TO_PED_ASYNC adds one (checked in game 2026-12-02: Klose K17 joined
// Jason's inventory, HAS_PED_GOT_WEAPON true, SET_CURRENT_PED_WEAPON put it in his hand). The weapon-only async give
// and _GIVE_WEAPON_COLLECTION_TO_PED leave a story character's persistent inventory unchanged.
bool giveOne(const Ped& p, uint32_t w, Fit fit, std::string* why) {
    if (!vspawn::giveItemRaw(p, w, kGiveCount1, kGiveReason, uint64_t(fit), why)) return false;  // refused: no wait
    for (int i = 0; i < 30 && !has(p, w); ++i) WAIT(0);
    return has(p, w);
}

// A single weapon from the menu, into your hands. Lands without swapping anything out first; when that kind is full
// (2 long guns, 2 handguns, 1 melee) the game replaces one and removes it instead of dropping it (Fit::SwapRemove).
// A story character's inventory (0.13.0, read in game 15 Dec with `lab tree`): root > one character node (item 4F31C2D3)
// per story character, in its own slot > the weapon locker (7A2BBA25 in 5FF915FB) > each weapon (in 7A78C04D) > the
// weapon's base part in the weapon's own slot (Duke 1922: 3CA840BD in 5EA59A44), which holds the fitted parts. Tools
// (the Metal Detector, Binoculars) sit right under the character node, in C4DE1C03. A unique variant is a named part
// for that base slot. Records as wardrobe.cpp reads them: +0x00 GUID, +0x10 item, +0x14 parent GUID, +0x24 slot,
// +0x28 worn / fitted, +0x38 child count.
// The inventory walk (recOf, childOf, rootOf, characterNode, findUnder, findMine) is inventory.cpp's (0.13.0: shared
// with the Item Spawner).
using namespace inv;

// Ghost records (0.14.1, issue #338 by Paradox101, on larp-more-better): Lucia's weapon locker held a record each of the
// Sticky Bomb, Molotov and Flashbang that wasn't on her (_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID 1,
// IS_PED_CARRYING_WEAPON and HAS_PED_GOT_WEAPON false). A give saw the record and added nothing, so Give Weapon, a
// loadout and Spawn by Hash all ended "not carried" (after a misleading "no room"). How they got there isn't known.
// Removing such a record by its GUID (_REMOVE_WEAPON_FROM_PED_BY_GUID with reason 0x8F86DE4F, the game's own remove
// transaction: research/weapons/NOTES.md) let the next give work (checked in game by the reporter). Only after a give
// failed, and only a record in the weapon locker of a weapon that's neither carried nor "got": a give that works never
// removes anything. How many were removed.
// 0.15.5 (#432): that native deletes whatever it's given, a gun of theirs with every part on it too, and a gun put away
// in the locker looks just like such a record. So a gun is only removed when it was never kept, or when it wasn't there
// before this give (`before`: lockerRecords from then). Throwables have nothing on them: those as before.
constexpr uint32_t kRemoveReason = 0x8F86DE4Fu;   // the reason the game's own removes pass
using LockerRecords = std::vector<gunlocker::Record>;
LockerRecords recordsIn(int inv, const uint64_t locker[2], uint32_t w) {
    LockerRecords out;
    PartRec l;
    if (!recOf(inv, locker, &l)) return out;
    for (uint32_t i = 0; i < l.kids(); ++i) {
        PartRec k;
        if (!childOf(inv, locker, i, &k) || k.item() != w) continue;
        gunlocker::Record r;
        memcpy(r.guid, k.b, 16);
        r.slot = k.slot();
        r.parts = k.kids();
        out.push_back(r);
    }
    return out;
}
// The weapon locker under p's own character.
bool lockerOf(const Ped& p, int inv, uint64_t out[2], bool* sure = nullptr) {
    uint64_t node[2];
    PartRec me;
    if (inv == 0 || inv == -1 || !characterNode(p, inv, node, sure) || !recOf(inv, node, &me)) return false;
    for (uint32_t i = 0; i < me.kids(); ++i) {
        PartRec k;
        if (childOf(inv, node, i, &k) && k.item() == kWeaponLocker) return memcpy(out, k.b, 16), true;
    }
    return false;
}
// Only from a locker that's known to be p's: what's found here can be removed, and a guess could be the other lead's.
LockerRecords lockerRecords(const Ped& p, uint32_t w) {
    if (game::leadOf(p) < 0) return {};  // nobody else has one, and a guess reads the whole wardrobe each time
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(p);
    uint64_t locker[2];
    bool sure = false;
    return lockerOf(p, inv, locker, &sure) && sure ? recordsIn(inv, locker, w) : LockerRecords{};
}
bool throwable(uint32_t w);  // below, with the loadouts' kinds
int clearGhosts(const Ped& p, uint32_t w, const LockerRecords& before) {
    if (carried(p, w) || WEAPON::HAS_PED_GOT_WEAPON(p, w, 0, FALSE)) return 0;
    int removed = 0;
    for (int n = 0; n < 4; ++n) {  // one each in the report; a few at most
        const LockerRecords all = lockerRecords(p, w);
        const auto r = std::find_if(all.begin(), all.end(), [&](const gunlocker::Record& x) { return throwable(w) || gunlocker::mayDelete(x, before); });
        if (r == all.end()) {
            if (!all.empty()) util::log("give weapon %08X: it's in the weapon locker (slot %08X); left there", w, all[0].slot);
            break;
        }
        alignas(16) uint64_t g[4] = {r->guid[0], r->guid[1], 0, 0};
        vh::invoke<int>(0x6E7EEB7AAE3C48EAull, p, g, kRemoveReason);  // _REMOVE_WEAPON_FROM_PED_BY_GUID(ped, GUID*, reason)
        bool gone = false;
        for (int i = 0; i < 30 && !gone; ++i) {
            WAIT(0);
            const LockerRecords now = lockerRecords(p, w);
            gone = std::none_of(now.begin(), now.end(), [&](const gunlocker::Record& x) { return x.guid[0] == g[0] && x.guid[1] == g[1]; });
        }
        util::log("give weapon %08X: a record in the weapon locker that isn't on you (slot %08X): %s", w, r->slot,
                  gone ? "removed by its GUID" : "still there after removing it by its GUID");
        if (!gone) break;
        ++removed;
    }
    return removed;
}

// ---- Guns a save keeps (0.15.5, #432 by esurfing-BYG, who found this way and tried it in game) ----------------------
// The game's give puts a gun on the body only (slot 1D2757A5): put away or loaded, it's gone with its parts, and with
// one of the same sort in the locker you got a second, plain one. So a gun for Jason or Lucia goes the way the game's own
// go: one record in the locker's own slot (7A78C04D, booked as Customize Weapons books a part), then that very record is
// asked for, with the request the game's locker and trunk screens send (gun_locker.h; the code read in 1.0.2.1:
// research/weapons/NOTES.md). A gun they own but don't carry is that same record, so theirs comes out, parts and all.
// Never on a guess: only the lead you are, in their own body, with their own locker found for sure; not in a mission's
// inventory. A gun that's on the body only (the story lent it, they picked it up) stays what it is.
enum class Keep {
    No,       // on the body only, as addons' lent weapons and other people's
    TakeOut,  // theirs, if they have one; else as No
    Yes,      // theirs, and one they don't have goes into the locker
};
enum class Kept {
    NoWay,     // not done here: the game's give does it
    Yes,       // on the body, and theirs
    OnBody,    // on the body, but a save doesn't keep that one
    InLocker,  // theirs, but it stayed in the locker
};
struct MyLocker {
    int inv = 0, who = -1;
    uint64_t guid[2] = {};
};
bool myLocker(const Ped& p, MyLocker* out) {
    if (getGameVersion() != KEROSENE_GAME_BUILD || p != game::me() || game::transformed()) return false;
    out->who = game::lead();
    out->inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(p);
    bool sure = false;
    return out->who >= 0 && !gunlocker::missionInventory(out->inv) && lockerOf(p, out->inv, out->guid, &sure) && sure;
}
bool stillMine(const Ped& p, const MyLocker& l) {  // after every wait: a switch or a load may have come
    return p == game::me() && game::lead() == l.who && INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(p) == l.inv;
}
void askLocker(const Ped& p, int inv, const uint64_t guid[2], uint32_t way) {
    gunlocker::Request r;
    r.fill(inv, guid, way);
    vh::invoke<BOOL>(0xFC28595CA0088AF6ull, p, Entity{}, &r);  // read during the call, nothing of it is kept
}
std::vector<uint32_t> carriedAll(const Ped& p);
// Waits for the game: that many frames, and two seconds at least (at 240 frames a second 60 are only a quarter of one).
template <class F> bool waitFor(int frames, F there) {
    for (const double until = util::now() + 2.0; frames > 0 || util::now() < until; --frames) {
        if (there()) return true;
        WAIT(0);
    }
    return there();
}
// The game's request doesn't look for room, so that comes first: one of the same kind goes away. A gun of theirs goes back
// into the locker; with none of those the game picks, as its own give did. Worker fiber.
// Throwables have a place of their own: the game's room check (RVA 0x1614B50) leaves some of melee's class out of the count
// (0x1138050). So none is put away for a melee weapon or the other way round.
bool makeRoom(const Ped& p, const MyLocker& l, uint32_t w) {
    const int cls = carry::weaponClass(w);
    if (cls < 1 || cls > 3 || throwable(w)) return true;  // not limited
    for (int n = 0; n < 4; ++n) {
        carry::Limits lim;
        lim.longGuns = 2, lim.handguns = 2, lim.third = 1;
        carry::read(p, &lim);
        std::vector<uint32_t> kind;
        bool thrown = false;  // the game's removal of a class could take that one
        for (uint32_t h : carriedAll(p)) {
            if (carry::weaponClass(h) != cls) continue;
            if (throwable(h)) thrown = true;
            else kind.push_back(h);
        }
        if (int(kind.size()) < (cls == 3 ? lim.longGuns : cls == 2 ? lim.handguns : lim.third)) return true;
        const uint32_t hand = currentWeapon(p);
        std::vector<gunlocker::Carried> is;
        std::vector<gunlocker::Record> rec;
        gunlocker::Record lent;  // one that's on the body only
        for (uint32_t h : kind) {
            gunlocker::Carried c;
            gunlocker::Record theirs;
            c.inHand = h == hand;
            bool other = false;
            const LockerRecords all = recordsIn(l.inv, l.guid, h);
            if (all.size() == 1 && (all[0].slot == gunlocker::kOnBody || all[0].slot == gunlocker::kOnBody2)) lent = all[0];
            for (const gunlocker::Record& r : all) {
                if (r.slot == gunlocker::kTheirs && !c.theirs) c.theirs = true, theirs = r;
                else other = true;
            }
            if (other) c.theirs = false;  // two of them: which one is on the body isn't known
            is.push_back(c), rec.push_back(theirs);
        }
        const int away = n == 0 ? gunlocker::putBack(is) : -1;
        if (away >= 0) askLocker(p, l.inv, rec[size_t(away)].guid, gunlocker::Request::kPutAway);
        else if (!thrown) vh::invoke<uint64_t>(0xEA2BB98924C11E6Cull, p, cls);  // _REMOVE_PED_WEAPONS_OF_TYPE(ped, carry class)
        else if (lent.slot) {  // the same for that one
            alignas(16) uint64_t g[4] = {lent.guid[0], lent.guid[1], 0, 0};
            vh::invoke<int>(0x6E7EEB7AAE3C48EAull, p, g, kRemoveReason);
        } else {
            util::log("give weapon %08X: no room, and none of that kind can go by itself", w);
            return false;
        }
        uint32_t gone = 0;
        for (int f = 0; f < 45 && !gone; ++f) {
            WAIT(0);
            for (uint32_t h : kind)
                if (!carried(p, h)) gone = h;
        }
        util::log("give weapon %08X: no room; %s %08X", w, !gone ? "nothing went away" : away >= 0 ? "back into the locker:" : "the game took off", gone);
        if (!gone && away < 0) return false;
        if (!stillMine(p, l)) return false;
    }
    return false;
}
// That record onto the body: asked for once. Worker fiber.
bool takeOut(const Ped& p, const MyLocker& l, uint32_t w, const gunlocker::Record& r) {
    if (!makeRoom(p, l, w) || !stillMine(p, l)) return false;
    askLocker(p, l.inv, r.guid, gunlocker::Request::kTakeOut);
    const bool out = waitFor(60, [&] { return carried(p, w); });
    util::log("give weapon %08X: %016llX%016llX asked for from the locker (slot %08X): %s", w, (unsigned long long)r.guid[0],
              (unsigned long long)r.guid[1], r.slot, out ? "out" : "the game didn't take it out");
    return out;
}
// Guns and melee weapons of Kerosene's list that have a name. Not throwables, tools, or what's only in the game's files.
bool keepable(uint32_t w);
bool g_addOff = false;  // for this session: twice in a row one went in and wasn't seen there, or didn't come out
int g_addLost = 0;
// Worker fiber. *fresh: it was put in the locker now.
Kept keepGun(const Ped& p, uint32_t w, Keep how, bool* fresh = nullptr) {
    MyLocker l;
    if (how == Keep::No || !myLocker(p, &l)) return Kept::NoWay;
    LockerRecords have = recordsIn(l.inv, l.guid, w);
    size_t which = 0;
    gunlocker::Do next = gunlocker::plan(have, carried(p, w), &which);
    if (next == gunlocker::Do::Clear) {
        if (clearGhosts(p, w, have) == 0 || !stillMine(p, l)) return Kept::NoWay;
        have = recordsIn(l.inv, l.guid, w);
        next = gunlocker::plan(have, carried(p, w), &which);
        if (next != gunlocker::Do::Add) return Kept::NoWay;
    }
    if (next == gunlocker::Do::Nothing) {
        const auto in = [&](uint32_t a, uint32_t b) { return std::any_of(have.begin(), have.end(), [&](const gunlocker::Record& r) { return r.slot == a || r.slot == b; }); };
        if (keepable(w) && in(gunlocker::kOnBody, gunlocker::kOnBody2)) return Kept::OnBody;
        return in(gunlocker::kTheirs, gunlocker::kTheirs) ? Kept::Yes : Kept::NoWay;
    }
    if (next == gunlocker::Do::Take) {
        const bool theirs = have[which].slot == gunlocker::kTheirs;
        if (takeOut(p, l, w, have[which])) return theirs ? Kept::Yes : keepable(w) ? Kept::OnBody : Kept::NoWay;
        return theirs && !throwable(w) ? Kept::InLocker : Kept::NoWay;
    }
    if (how != Keep::Yes || g_addOff || !keepable(w)) return Kept::NoWay;
    int offered = 0;
    int r = wallet::addItemTo(p, w, l.guid, gunlocker::kTheirs, &offered);
    if (r == -3 && wmods::simFit) r = wmods::simFit(w, l.guid, gunlocker::kTheirs) ? 0 : 5;
    have.clear();
    // A fault says nothing about whether it was booked, so that's waited for too.
    if (r == 0 || r == 4) waitFor(120, [&] { return !stillMine(p, l) || !(have = recordsIn(l.inv, l.guid, w)).empty(); });
    if (!stillMine(p, l)) {
        util::log("give weapon %08X: you're someone else now; stopped", w);
        return Kept::InLocker;
    }
    if (have.empty()) {
        if (r != 1 && r != 5 && r != 6 && ++g_addLost >= 2) g_addOff = true;  // 1: nothing was asked for (not ready, or #454's emptied inventory)
        util::log("give weapon %08X: not in the weapon locker (booking %d, %d slots offered)%s: on the body only, so a save doesn't keep it", w, r,
                  offered, g_addOff ? "; no more go in this session" : "");
        return Kept::NoWay;
    }
    util::log("give weapon %08X: in the weapon locker of %s now (%zu of them, slot %08X)", w, l.who ? "Jason" : "Lucia", have.size(), have[0].slot);
    if (fresh) *fresh = true;
    if (have.size() != 1 || have[0].slot != gunlocker::kTheirs) return Kept::InLocker;
    if (takeOut(p, l, w, have[0])) return g_addLost = 0, Kept::Yes;
    if (++g_addLost >= 2) g_addOff = true;
    return Kept::InLocker;
}
// After it's in hand: the very record from the locker, all 16 bytes, not another copy. Worker fiber.
void holdTheirs(const Ped& p, uint32_t w) {
    for (int i = 0; i < 30 && currentWeapon(p) != w; ++i) WAIT(0);
    MyLocker l;
    if (currentWeapon(p) != w || !myLocker(p, &l)) return;
    const LockerRecords have = recordsIn(l.inv, l.guid, w);
    const auto theirs = std::find_if(have.begin(), have.end(), [](const gunlocker::Record& r) { return r.slot == gunlocker::kTheirs; });
    uint64_t held[2];
    if (theirs == have.end() || !heldGuid(p, held)) return;
    const bool same = std::any_of(have.begin(), have.end(), [&](const gunlocker::Record& r) {
        return r.slot == gunlocker::kTheirs && r.guid[0] == held[0] && r.guid[1] == held[1]; });
    util::log("give weapon %08X: in hand %016llX%016llX, %s the locker's; %zu of them", w, (unsigned long long)held[0], (unsigned long long)held[1],
              same ? "which is" : "NOT", have.size());
    if (same) return;
    alignas(16) uint64_t g[4] = {theirs->guid[0], theirs->guid[1], 0, 0};
    vh::invoke<uint64_t>(0xC2A86DC7ED046A01ull, p, g, TRUE, 0, FALSE, FALSE, 0);  // SET_CURRENT_PED_WEAPON_BY_GUID
}

// *inHand (0.13.0): whether it's in your hands after (the game owns some tools, the Metal Detector among them, and still
// won't put them there: checked in game 15 Dec, SET_CURRENT_PED_WEAPON is ignored for it).
// REPLACE false: nothing is taken away, no ghost record either, and *noRoom says when that was why.
// 0.15.5: KEEP is whether a save is to keep it, *kept what came of that (for the lead you are).
bool give(const Ped& p, uint32_t w, bool equip, bool* inHand = nullptr, bool replace = true, bool* noRoom = nullptr, Keep keep = Keep::No,
          Kept* kept = nullptr) {
    std::string why;
    bool fresh = false;
    const LockerRecords before = carried(p, w) ? LockerRecords{} : lockerRecords(p, w);
    const Kept is = keepGun(p, w, keep, &fresh);
    if (kept) *kept = is;
    if (is == Kept::InLocker) return false;  // never a second one beside it
    if (fresh) wmods::wholeNew(p, w);
    if (!carried(p, w)) {
        auto attempt = [&] {
            why.clear();
            giveOne(p, w, Fit::Keep, &why);
            for (int i = 0; i < 30 && !carried(p, w); ++i) WAIT(0);
            if (!carried(p, w) && replace) {
                util::log("give weapon %08X: %s; replacing one of that kind", w, why.empty() ? "no room" : why.c_str());
                why.clear();
                giveOne(p, w, Fit::SwapRemove, &why);
                for (int i = 0; i < 30 && !carried(p, w); ++i) WAIT(0);
            }
        };
        attempt();
        if (!carried(p, w) && replace && clearGhosts(p, w, before) > 0) attempt();  // #338: a ghost record was in the way
        if (!carried(p, w)) {
            if (noRoom) *noRoom = !replace && why.empty();
            util::log("give weapon %08X: %s", w, why.empty() ? replace ? "not carried" : "no room, and nothing was to be replaced" : why.c_str());
            return false;
        }
        if (p == game::me()) wmods::whole(p, w);  // only a fresh one: their own stays as it is
    }
    if (p == game::me()) undo::nowTheirs(w);  // one that an addon lent them stays now
    fillAmmo(p, w);
    if (equip) {
        WEAPON::SET_CURRENT_PED_WEAPON(p, w, TRUE, 0, FALSE, FALSE, 0);
        if (inHand) {
            bool held = false;
            for (int i = 0; i < 30 && !held; ++i) {
                WAIT(0);
                held = currentWeapon(p) == w;
            }
            if (!held) {
                // By its inventory GUID (SET_CURRENT_PED_WEAPON_BY_GUID: ped, GUID*, force in hand, attach point, two
                // flags, an int; handler 0x4A8EBE0 -> 0x4AA3160, the GUID read as the inventory natives read it, a GUID
                // it doesn't know returns at once). The Metal Detector: SET_CURRENT_PED_WEAPON is ignored for it.
                const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(p);
                Found f;
                if (inv != 0 && inv != -1 && findMine(p, inv, w, &f)) {
                    alignas(16) uint64_t g[4] = {f.guid[0], f.guid[1], 0, 0};
                    vh::invoke<uint64_t>(0xC2A86DC7ED046A01ull, p, g, TRUE, 0, FALSE, FALSE, 0);
                    for (int i = 0; i < 30 && !held; ++i) {
                        WAIT(0);
                        held = currentWeapon(p) == w;
                    }
                    util::log("give weapon %08X: in hand by its GUID (slot %08X under item %08X): %s", w, f.slot, f.parentItem,
                              held ? "yes" : "no");
                } else {
                    util::log("give weapon %08X: not found in the inventory tree", w);
                }
            }
            if (!held) util::log("give weapon %08X: carried, but the game didn't put it in your hands (holding %08X)", w, currentWeapon(p));
            *inHand = held;
        }
        if (is == Kept::Yes) holdTheirs(p, w);
    }
    return true;
}

// ---- Loadouts --------------------------------------------------------------------------------------------------
// GTA VI carries 2 long guns, 2 handguns, 1 melee weapon and a throwable, each on a fixed place on the body; the wheel
// shows only those (tested 2026-12-05: no limit change adds places). A loadout says what goes in those places.
// Applying one, kind by kind (only the kinds the loadout names):
//  1. what you carry of that kind is removed with WEAPON::_REMOVE_PED_WEAPONS_OF_TYPE(ped, carry class): the game's
//     own remove transaction for the first carried weapon of that class (RVA 0x2EE6AD0 -> 0x2EC0D10). Removed, not
//     dropped and not stored: nothing lands on the ground and no copies pile up in your inventory. Only weapons on your
//     body are touched (the native skips weapons without a body object), and if it ever takes a weapon of another
//     kind, that one is given straight back;
//  2. the loadout's weapons are given with Fit::Keep (equip only where there's room), into the places just freed, so
//     there is no swap animation and nothing is thrown;
//  3. full ammo, and the first long gun (else handgun) goes in your hands.
// Each step waits for the game to report it (a few frames), so a whole loadout takes about a second.
enum Kind { kLong, kHand, kMelee, kThrow, kOther, kKinds };
const char* const kKindName[] = {"Long Guns", "Handguns", "Melee", "Throwable", "Other"};
const int kKindCap[] = {2, 2, 1, 1, 0};

std::vector<int> g_class;  // carry class per g_all entry (-1 unknown), filled once
std::vector<int> g_kind;   // Kind per g_all entry
bool g_kindsReady = false;
bool g_applying = false;

void classify() {
    if (g_kindsReady) return;
    validate();
    g_kindsReady = true;
    g_class.assign(g_all.size(), -1);
    g_kind.assign(g_all.size(), kOther);
    int known = 0;
    for (size_t i = 0; i < g_all.size(); ++i) {
        const int c = carry::weaponClass(g_all[i].hash);
        const std::string grp = groupName(g_all[i].group);
        g_class[i] = c;
        known += c >= 0;
        Kind k;
        if (grp == "Melee") k = kMelee;
        else if (grp == "Throwables") k = kThrow;
        else if (c == 3) k = kLong;
        else if (c == 2) k = kHand;
        else if (c == 1) k = kMelee;  // shares the one-of-a-kind place with melee
        else if (grp == "Pistols" || grp == "Revolvers") k = kHand;
        else if (grp == "Tools & Other") k = kOther;
        else k = kLong;
        g_kind[i] = k;
    }
    int n[kKinds] = {};
    for (int k : g_kind) ++n[k];
    util::log("weapons: loadout kinds: %d long guns, %d handguns, %d melee, %d throwables, %d other (carry class read for %d of %zu)",
              n[kLong], n[kHand], n[kMelee], n[kThrow], n[kOther], known, g_all.size());
}
int indexOf(uint32_t h) {
    for (size_t i = 0; i < g_all.size(); ++i)
        if (g_all[i].hash == h) return int(i);
    return -1;
}
int kindOf(uint32_t h) { classify(); const int i = indexOf(h); return i < 0 ? kOther : g_kind[size_t(i)]; }
bool throwable(uint32_t w) { return kindOf(w) == kThrow; }
bool keepable(uint32_t w) {
    const int k = kindOf(w);
    const Weapon* c = find(w);
    return c && c->cat != kCatHidden && (k == kLong || k == kHand || k == kMelee);
}
int classOf(uint32_t h) { classify(); const int i = indexOf(h); return i < 0 ? -1 : g_class[size_t(i)]; }
std::string nameOf(uint32_t h) { const Weapon* w = find(h); return w ? w->name : util::fmt("0x%08X", h); }
// The name the menu shows: the selected language's (nameOf is the English, for the log).
std::string shownName(uint32_t h) { return i18n::nameHash("weapon", h, nameOf(h)); }

bool onBody(const Ped& p, uint32_t w) { return carried(p, w); }

// What you carry, for the menu's rows: read at most twice a second (113 lookups), not every frame.
std::vector<uint32_t> g_bodyCache;
double g_bodyAt = -1;
std::vector<uint32_t> carriedAll(const Ped& p);
std::string carriedNames(int kind) {
    const double t = util::now();
    if (t - g_bodyAt > 0.5 || t < g_bodyAt) { g_bodyCache = carriedAll(game::me()); g_bodyAt = t; }
    std::string s;
    for (uint32_t h : g_bodyCache)
        if (kindOf(h) == kind) s += (s.empty() ? "" : ", ") + shownName(h);
    return s.empty() ? i18n::tr("none") : s;
}

std::vector<uint32_t> carriedOfKind(const Ped& p, int kind) {
    classify();
    std::vector<uint32_t> out;
    for (size_t i = 0; i < g_all.size(); ++i)
        if (g_kind[i] == kind && onBody(p, g_all[i].hash)) out.push_back(g_all[i].hash);
    return out;
}
std::vector<uint32_t> carriedAll(const Ped& p) {
    classify();
    std::vector<uint32_t> out;
    for (const Weapon& w : g_all)
        if (onBody(p, w.hash)) out.push_back(w.hash);
    return out;
}
bool waitOnBody(const Ped& p, uint32_t w, int frames) {
    for (int i = 0; i < frames && !onBody(p, w); ++i) WAIT(0);
    return onBody(p, w);
}

struct Loadout {
    std::string name;
    std::vector<uint32_t> weapons;  // any order; sorted into places by kind when applied
    // 0.13.0 (1:1, as Saved Vehicles and outfits): each weapon's setup (its base part or unique variant, every part and
    // finish slot), and the weapon in your hands. A loadout without them (a preset, an old one) gives the weapons stock.
    std::vector<wmods::Kit> kits;
    uint32_t hand = 0;
    bool empty() const { return weapons.empty(); }
};

// The weapons of a loadout that this build has, per kind, capped to the places the body has.
void plan(const std::vector<uint32_t>& weapons, std::vector<uint32_t> want[kKinds], std::string* extra) {
    for (uint32_t h : weapons) {
        if (!h || !find(h)) continue;
        const int k = kindOf(h);
        if (k == kOther) continue;
        if (std::find(want[k].begin(), want[k].end(), h) != want[k].end()) continue;
        if (int(want[k].size()) >= kKindCap[k]) {
            if (extra) *extra += (extra->empty() ? "" : ", ") + shownName(h);
            continue;
        }
        want[k].push_back(h);
    }
}

std::string describe(const std::vector<uint32_t>& weapons) {
    std::vector<uint32_t> want[kKinds];
    std::string extra;
    plan(weapons, want, &extra);
    std::string out;
    for (int k = 0; k < kOther; ++k) {
        if (want[k].empty()) continue;
        std::string names;
        for (uint32_t h : want[k]) names += (names.empty() ? "" : ", ") + shownName(h);
        out += util::fmt("%s%s: %s.", out.empty() ? "" : " ", i18n::tr(kKindName[k]).c_str(), names.c_str());
    }
    if (!extra.empty()) out += (out.empty() ? "" : " ") + util::fmt("Not carried (no room): %s.", extra.c_str());
    return out.empty() ? i18n::tr("None of its weapons are in this game build.") : out;
}

// Remove everything of one kind from your body. True when none is left. Worker fiber.
bool clearKind(const Ped& p, int kind, std::string* note) {
    for (int attempt = 0; attempt < 6; ++attempt) {
        const std::vector<uint32_t> mine = carriedOfKind(p, kind);
        if (mine.empty()) return true;
        int cls = -1;
        for (uint32_t h : mine) {
            const int c = classOf(h);
            if (c >= 1 && c <= 3) { cls = c; break; }
        }
        if (cls < 0) {
            util::log("weapons: loadout: %s has no carry class the game can remove by", nameOf(mine[0]).c_str());
            return false;
        }
        const std::vector<uint32_t> before = carriedAll(p);
        vh::invoke<uint64_t>(0xEA2BB98924C11E6Cull, p, cls);  // _REMOVE_PED_WEAPONS_OF_TYPE(ped, carry class)
        std::vector<uint32_t> gone;
        for (int f = 0; f < 45 && gone.empty(); ++f) {
            WAIT(0);
            for (uint32_t h : before)
                if (!onBody(p, h)) gone.push_back(h);
        }
        if (gone.empty()) {
            util::log("weapons: loadout: removing carry class %d took nothing away", cls);
            return false;
        }
        for (uint32_t h : gone) {
            if (kindOf(h) == kind) continue;
            // Not the kind we're clearing: give it straight back.
            util::log("weapons: loadout: removing class %d also took %s; giving it back", cls, nameOf(h).c_str());
            std::string why;
            if (keepGun(p, h, Keep::TakeOut) == Kept::NoWay) giveOne(p, h, Fit::Keep, &why);  // theirs is in the locker now: that one
            if (!waitOnBody(p, h, 30) && note) *note += (note->empty() ? "" : ", ") + util::fmt("%s went to your inventory", shownName(h).c_str());
            return false;
        }
    }
    return carriedOfKind(p, kind).empty();
}

// Put one weapon on your body. Worker fiber.
bool carryOne(const Ped& p, uint32_t w) {
    if (p == game::me()) undo::nowTheirs(w);  // one that an addon lent them stays now
    if (onBody(p, w)) return true;
    // 0.15.5 (#432): theirs from the locker, and one they don't have goes in there, so a save keeps the loadout's guns.
    const LockerRecords before = lockerRecords(p, w);
    bool fresh = false;
    const Kept is = keepGun(p, w, Keep::Yes, &fresh);
    if (fresh) wmods::wholeNew(p, w);
    if (is != Kept::NoWay) return onBody(p, w);
    for (int pass = 0; pass < 2; ++pass) {
        std::string why;
        giveOne(p, w, Fit::Keep, &why);
        if (waitOnBody(p, w, 30)) return true;
        // No room after all (the place didn't clear): the game picks what to replace, and removes it instead of dropping it.
        util::log("weapons: loadout: %s didn't fit (%s); replacing", nameOf(w).c_str(), why.empty() ? "no room" : why.c_str());
        why.clear();
        giveOne(p, w, Fit::SwapRemove, &why);
        if (waitOnBody(p, w, 30)) return true;
        if (pass > 0 || clearGhosts(p, w, before) == 0) break;  // #338: once more after removing a ghost record
    }
    return false;
}

// keepRest: fill the places the loadout leaves open with what you already carry of that kind (the builder's "Keep").
void apply(Loadout lo, bool keepRest) {
    if (g_applying || jobs::busy()) { util::notify("Still working on the last request"); return; }
    g_applying = true;
    jobs::post("Equipping loadout", [lo, keepRest] {
        Ped p = game::me();
        if (!p.valid()) { g_applying = false; util::notify("No player character right now"); return; }
        // 0.15.5 (#454): no gun comes in then, so none goes off either
        if (std::string gone; game::leadOf(p) >= 0 && failsafe::inventoryGone(&gone)) { g_applying = false; util::notify(i18n::tr(gone).c_str()); return; }
        classify();
        std::vector<uint32_t> want[kKinds];
        std::string extra, note;
        plan(lo.weapons, want, &extra);
        std::vector<std::string> failed;
        int changed = 0;
        for (int k : {kLong, kHand, kMelee}) {
            if (want[k].empty()) continue;
            const std::vector<uint32_t> have = carriedOfKind(p, k);
            std::vector<uint32_t> fin = want[k];
            if (keepRest)
                for (uint32_t h : have)
                    if (int(fin.size()) < kKindCap[k] && std::find(fin.begin(), fin.end(), h) == fin.end()) fin.push_back(h);
            bool removeNeeded = false;
            for (uint32_t h : have)
                if (std::find(fin.begin(), fin.end(), h) == fin.end()) removeNeeded = true;
            if (removeNeeded) {
                ++changed;
                if (!clearKind(p, k, &note)) util::log("weapons: loadout: %s not fully cleared; giving anyway", kKindName[k]);
            }
            for (uint32_t h : fin) {
                if (onBody(p, h)) {  // one that an addon lent is theirs now, if the loadout names it
                    if (p == game::me() && std::find(want[k].begin(), want[k].end(), h) != want[k].end()) undo::nowTheirs(h);
                    continue;
                }
                ++changed;
                if (!carryOne(p, h)) failed.push_back(shownName(h));
            }
            for (uint32_t h : fin) fillAmmo(p, h);
        }
        for (uint32_t h : want[kThrow]) {  // throwables: added where there's room, else replacing (removed, not dropped)
            if (!onBody(p, h)) { ++changed; if (!carryOne(p, h)) failed.push_back(shownName(h)); }
            else if (p == game::me()) undo::nowTheirs(h);
            fillAmmo(p, h);
        }
        // 0.13.0: each weapon's setup as saved (Customize Weapons' way: the base part, then every slot that differs)
        int kitChanged = 0, kitFailed = 0;
        for (const wmods::Kit& kit : lo.kits) {
            if (!onBody(p, kit.weapon)) continue;
            int no = 0;
            kitChanged += wmods::applyKit(p, kit, &no);
            kitFailed += no;
        }
        changed += kitChanged;
        uint32_t hand = lo.hand && onBody(p, lo.hand) ? lo.hand
                      : !want[kLong].empty() ? want[kLong][0] : !want[kHand].empty() ? want[kHand][0] : 0;
        if (hand && onBody(p, hand)) WEAPON::SET_CURRENT_PED_WEAPON(p, hand, TRUE, 0, FALSE, FALSE, 0);
        if (kitChanged) wmods::redraw(p, hand);  // 0.15.0 (#413): its new parts shown, as Saved Weapons does
        g_applying = false;
        g_bodyAt = -1;  // the rows read again
        std::string msg = changed ? util::fmt("Loadout ready: %s", lo.name.c_str()) : util::fmt("You already carry %s", lo.name.c_str());
        if (!failed.empty()) {
            std::string f;
            for (const std::string& s : failed) f += (f.empty() ? "" : ", ") + s;
            msg += util::fmt(". The game didn't take: %s", f.c_str());
        }
        if (!extra.empty()) msg += util::fmt(". No room for: %s", extra.c_str());
        if (!note.empty()) msg += ". " + note;
        if (kitChanged || kitFailed)
            msg += kitFailed ? util::fmt(". Parts and finishes: %d set, %d the game didn't take", kitChanged, kitFailed)
                             : util::fmt(". Parts and finishes: %d set", kitChanged);
        util::notify("%s", msg.c_str());
        util::log("weapons: loadout \"%s\": %d changes, %zu failed", lo.name.c_str(), changed, failed.size());
    });
}

// What you carry, 1:1: each weapon with its setup, and the one in your hands.
Loadout current(const Ped& p, const std::string& name) {
    Loadout lo{name, {}};
    for (int k : {kLong, kHand, kMelee, kThrow}) {
        std::vector<uint32_t> c = carriedOfKind(p, k);
        if (int(c.size()) > kKindCap[k]) c.resize(size_t(kKindCap[k]));
        lo.weapons.insert(lo.weapons.end(), c.begin(), c.end());
    }
    for (uint32_t h : lo.weapons) {
        wmods::Kit kit;
        if (wmods::customizable(h) && wmods::readKit(p, h, &kit)) lo.kits.push_back(kit);
    }
    const uint32_t inHand = currentWeapon(p);
    if (std::find(lo.weapons.begin(), lo.weapons.end(), inHand) != lo.weapons.end()) lo.hand = inHand;
    return lo;
}

// Built-in loadouts (hashes from the game's weapon table; a weapon this build lacks is skipped).
const struct { const char* name; uint32_t w[6]; } kPresets[] = {
    {"Assault", {0x5DD5E66Du /*Kozlov KZ-59*/, 0x298D4E30u /*Duke 556*/, 0x5875B5DCu /*Klose K17*/,
                 0xA96D4140u /*Scorpio Akulus*/, 0x4969611Cu /*Combat Knife*/, 0xC24E18BFu /*Frag Grenade*/}},
    {"Close Quarters", {0x2E40179Cu /*Girardi AZ1200*/, 0x9B877501u /*Vom Feuer VF5*/, 0x5875B5DCu /*Klose K17*/,
                        0xED6E6008u /*Machete*/, 0x517AB3F0u /*Molotov*/, 0}},
    {"Marksman", {0xF6F083A9u /*Fairview FF-50*/, 0xACBF3E81u /*Hillinger M306*/, 0x5875B5DCu /*Klose K17*/,
                  0xA96D4140u /*Scorpio Akulus*/, 0x6B992EEEu /*Hunting Knife*/, 0x82ACE2D4u /*Flash Grenade*/}},
    {"Heavy", {0xD1882243u /*AdB M350 Combat MG*/, 0x1FEF3CBDu /*Hauners H-AT RPG*/, 0x5875B5DCu /*Klose K17*/,
               0x40C2BFB8u /*Wortham WCR1*/, 0x027DF103u /*Sledgehammer*/, 0x25EAE03Cu /*Sticky Bomb*/}},
};
Loadout preset(size_t i) {
    Loadout lo{i18n::tr(kPresets[i].name), {}};
    for (uint32_t h : kPresets[i].w) lo.weapons.push_back(h);
    return lo;
}

// Saved Loadouts (0.13.0, 1:1): Kerosene\loadouts_saved.ini, in slots as Saved Vehicles: count = the slots the page
// shows (10 to start, 10 more at a time, up to 200), slot.N = name|hand|weapon,weapon,...|kit;kit;... (hex; a kit is
// wmods::encodeKit's WEAPON:BASE:slot=part,...). The loadouts.txt of 0.12 (name|weapons) comes in once, into the first slots.
constexpr int kLoadoutStart = 10, kLoadoutMax = 200;
std::vector<Loadout> g_saved;  // one per slot; an empty one is a free slot
int g_slotCount = kLoadoutStart;
bool g_savedLoaded = false;
int g_savedSel = -1;
double g_deleteArmed = 0;
std::wstring loadoutPath() { return util::dataDir() + L"loadouts.txt"; }
std::wstring slotsPath() { return util::dataDir() + L"loadouts_saved.ini"; }
void saveSaved() {
    std::string out = "# Aerosine saved loadouts (Weapons > Loadouts): slot.N = name|weapon in hand|weapons|setups (hex).\n"
                      "# A setup is WEAPON:BASE PART:slot=part,... (an empty slot =0). count = how many slots the page shows (10-200).\n";
    out += util::fmt("count=%d\n", g_slotCount);
    for (size_t i = 0; i < g_saved.size(); ++i) {
        const Loadout& lo = g_saved[i];
        if (lo.empty()) continue;
        std::string w, k;
        for (size_t j = 0; j < lo.weapons.size(); ++j) w += util::fmt("%s%08X", j ? "," : "", lo.weapons[j]);
        for (size_t j = 0; j < lo.kits.size(); ++j) k += (j ? ";" : "") + wmods::encodeKit(lo.kits[j]);
        out += util::fmt("slot.%zu=%s|%08X|%s|%s\n", i + 1, lo.name.c_str(), lo.hand, w.c_str(), k.c_str());
    }
    if (!util::writeFile(slotsPath(), out)) util::notify("Couldn't save loadouts_saved.ini");
}
void loadSaved() {
    if (g_savedLoaded) return;
    g_savedLoaded = true;
    g_saved.assign(size_t(kLoadoutMax), Loadout{});
    if (util::fileExists(slotsPath())) {
        // 0.15.0 (#413): a line an earlier version cut has the next loadout stuck to it (saved_lines.h).
        util::Ini ini;
        int cut = 0;
        for (const std::string& raw : util::readLines(slotsPath()))
            for (const std::string& l : savedlines::split(util::trim(raw), &cut)) {
                const size_t eq = l.find('=');
                if (!l.empty() && l[0] != '#' && eq != std::string::npos) ini.set(util::trim(l.substr(0, eq)), util::trim(l.substr(eq + 1)));
            }
        if (cut)
            util::log("weapons: loadouts_saved.ini: %d saved loadout(s) lost part of their weapon setups to an earlier version's "
                      "limit (#413); what was written is kept, save them again for the rest", cut);
        g_slotCount = std::max(kLoadoutStart, std::min(kLoadoutMax, ini.geti("count", kLoadoutStart)));
        for (const auto& kv : ini.kv) {
            if (kv.first.rfind("slot.", 0) != 0) continue;
            const int n = atoi(kv.first.c_str() + 5);
            const std::vector<std::string> f = util::split(kv.second, '|');
            if (n < 1 || n > kLoadoutMax || f.size() < 3 || util::trim(f[0]).empty()) continue;
            Loadout lo{util::trim(f[0]), {}};
            lo.hand = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
            for (const std::string& h : util::split(f[2], ','))
                if (uint32_t v = uint32_t(strtoul(util::trim(h).c_str(), nullptr, 16))) lo.weapons.push_back(v);
            if (f.size() > 3)
                for (const std::string& ks : util::split(f[3], ';')) {
                    wmods::Kit kit;
                    if (wmods::decodeKit(ks, &kit)) lo.kits.push_back(kit);
                }
            if (lo.weapons.empty()) continue;
            g_saved[size_t(n - 1)] = lo;
            g_slotCount = std::max(g_slotCount, std::min(kLoadoutMax, (n + 9) / 10 * 10));
        }
        return;
    }
    size_t at = 0;  // 0.12's loadouts.txt, once
    for (const std::string& raw : util::readLines(loadoutPath())) {
        const std::string line = util::trim(raw);
        if (line.empty() || line[0] == '#' || at >= g_saved.size()) continue;
        const std::vector<std::string> f = util::split(line, '|');
        if (f.size() < 2 || util::trim(f[0]).empty()) continue;
        Loadout lo{util::trim(f[0]), {}};
        for (const std::string& h : util::split(f[1], ','))
            if (uint32_t v = uint32_t(strtoul(util::trim(h).c_str(), nullptr, 16))) lo.weapons.push_back(v);
        if (!lo.weapons.empty()) g_saved[at++] = lo;
    }
    g_slotCount = std::max(kLoadoutStart, std::min(kLoadoutMax, int((at + 9) / 10 * 10)));
    if (at) {
        util::log("weapons: %zu loadouts of loadouts.txt moved into Saved Loadouts' slots", at);
        saveSaved();
    }
}
int firstFree() {
    for (int i = 0; i < g_slotCount; ++i)
        if (g_saved[size_t(i)].empty()) return i;
    return -1;
}
int savedCount() {
    int n = 0;
    for (int i = 0; i < kLoadoutMax; ++i) n += !g_saved[size_t(i)].empty();
    return n;
}
// A saved loadout's row text: its weapons and what's on them.
std::string savedDesc(const Loadout& lo) {
    std::string d = describe(lo.weapons);
    int custom = 0;
    for (const wmods::Kit& k : lo.kits) custom += wmods::kitText(k) != i18n::tr("stock");
    if (custom) d += " " + util::fmt(i18n::tr(custom == 1 ? "%d weapon with its own parts and finishes." : "%d weapons with their own parts and finishes.").c_str(), custom);
    if (lo.hand) d += " " + util::fmt(i18n::tr("In your hands: %s.").c_str(), shownName(lo.hand).c_str());
    return d + " " + i18n::tr("Enter equips it, exactly as saved; Right: its page.");
}
std::string cleanName(std::string s, const std::string& fallback) {
    for (char& c : s) if (c == '|' || c == '\r' || c == '\n') c = ' ';
    s = util::trim(s);
    return s.empty() ? fallback : s;
}

// The builder: one place per row; index 0 = Keep (leave what you carry there).
const int kSlotKind[6] = {kLong, kLong, kHand, kHand, kMelee, kThrow};
const char* const kSlotName[6] = {"Long Gun 1", "Long Gun 2", "Handgun 1", "Handgun 2", "Melee", "Throwable"};
int g_slot[6] = {};
std::vector<uint32_t> g_choices[kKinds];  // per kind, by name
void buildChoices() {
    classify();
    for (auto& c : g_choices) c.clear();
    for (size_t i = 0; i < g_all.size(); ++i) g_choices[g_kind[i]].push_back(g_all[i].hash);
}
uint32_t slotHash(int s) {
    const auto& c = g_choices[kSlotKind[s]];
    return (g_slot[s] > 0 && g_slot[s] <= int(c.size())) ? c[size_t(g_slot[s] - 1)] : 0;
}
void setSlots(const std::vector<uint32_t>& weapons) {
    buildChoices();
    for (int& v : g_slot) v = 0;
    std::vector<uint32_t> want[kKinds];
    plan(weapons, want, nullptr);
    int used[kKinds] = {};
    for (int s = 0; s < 6; ++s) {
        const int k = kSlotKind[s];
        if (used[k] >= int(want[k].size())) continue;
        const uint32_t h = want[k][size_t(used[k]++)];
        const auto& c = g_choices[k];
        const auto it = std::find(c.begin(), c.end(), h);
        if (it != c.end()) g_slot[s] = int(it - c.begin()) + 1;
    }
}
Loadout builderLoadout() {
    Loadout lo{i18n::tr("your loadout"), {}};
    for (int s = 0; s < 6; ++s)
        if (uint32_t h = slotHash(s)) lo.weapons.push_back(h);
    return lo;
}

int g_loadoutsMenu = -1, g_builderMenu = -1, g_savedMenu = -1, g_saveAsMenu = -1, g_presetsMenu = -1;
int g_builderTarget = -1;  // the slot Build a Loadout saves back to (Edit in Builder), -1 a new one

void saveInto(int slot, const std::string& name) {
    Loadout lo = current(game::me(), cleanName(name, util::fmt("Loadout %d", slot + 1)));
    if (lo.weapons.empty()) return util::notify("You aren't carrying any weapons to save");
    g_saved[size_t(slot)] = lo;
    saveSaved();
    int custom = 0;
    for (const wmods::Kit& k : lo.kits) custom += wmods::kitText(k) != i18n::tr("stock");
    util::notify(i18n::tr("Saved \"%s\" in slot %d: %d weapon%s, %d with parts or finishes").c_str(), lo.name.c_str(), slot + 1,
                 int(lo.weapons.size()), i18n::plural(int(lo.weapons.size())), custom);
    ui::refresh();
}
void savedRow(ui::Menu& m, int i) {
    const Loadout& lo = g_saved[size_t(i)];
    m.action(util::fmt("%d. %s", i + 1, lo.name.c_str()), savedDesc(lo), [i] { apply(g_saved[size_t(i)], false); })
        .right([i] {
            g_savedSel = i;
            ui::push(g_savedMenu);
        }, "Open")
        .thing("loadout", std::to_string(i + 1));
}

void buildLoadoutMenus() {
    g_loadoutsMenu = ui::create("Loadouts", "loadouts");
    g_builderMenu = ui::create("Build a Loadout", "loadout_builder");
    ui::get(g_builderMenu).remember = false;  // its picks follow what you carry; loadouts_saved.ini keeps saved loadouts
    g_savedMenu = ui::create("Loadout", "loadout_saved");
    g_saveAsMenu = ui::create("Save Current As...", "loadout_save_as");
    g_presetsMenu = ui::create("Preset Loadouts", "loadout_presets");
    for (int id : {g_savedMenu, g_saveAsMenu}) ui::get(id).remember = false;
    // Favorites: = on a saved loadout puts it on Favorites > Loadouts.
    favorites::addKind("loadout", "Loadouts", "Your favorite saved loadouts: Enter equips one, exactly as saved.", [](ui::Menu& m, const std::string& id) {
        loadSaved();
        const int i = atoi(id.c_str()) - 1;
        if (i < 0 || i >= kLoadoutMax || g_saved[size_t(i)].empty()) return false;
        savedRow(m, i);
        return true;
    });

    ui::get(g_loadoutsMenu).rebuild = [](ui::Menu& m) {
        validate();
        classify();
        loadSaved();
        for (int k : {kLong, kHand, kMelee, kThrow}) {
            m.info(i18n::tr(kKindName[k]), util::fmt("What you carry: %d place%s on your body.", kKindCap[k], i18n::plural(kKindCap[k])),
                   [k] { return carriedNames(k); });
        }
        m.action("Save Current Loadout...", "Saves what you carry exactly, in the first free slot: every weapon with "
                 "its parts and finishes, and the one in your hands.",
                 [] {
            const int slot = firstFree();
            if (slot < 0) return util::notify(g_slotCount < kLoadoutMax ? "Every slot is used: Add More Slots, or Save Current As... over one"
                                                                         : "All 200 slots are used: Save Current As... over one");
            ui::textInput("Name this loadout:", util::fmt("Loadout %d", slot + 1), [slot](const std::string& s) { saveInto(slot, s); });
        });
        m.link("Save Current As...", g_saveAsMenu, "Saves what you carry, 1:1, into a slot you pick, replacing what's there.");
        m.link("Build a Loadout", g_builderMenu,
               "Pick each slot yourself: 2 long guns, 2 handguns, a melee weapon and a throwable. Starts from what "
               "you carry.",
               [] { g_builderTarget = -1; setSlots(current(game::me(), "").weapons); });
        m.link("Preset Loadouts", g_presetsMenu, "Assault, Close Quarters, Marksman, Heavy: ready-made, stock weapons.")
            .val([] { return util::fmt("%zu", std::size(kPresets)); });
        int shown = 0;
        for (int i = 0; i < g_slotCount; ++i)
            if (!g_saved[size_t(i)].empty()) {
                savedRow(m, i);
                ++shown;
            }
        m.info("Free Slots", "Saved loadouts are kept in Aerosine\\loadouts_saved.ini.",
               [] { return util::fmt("%d / %d", g_slotCount - std::min(g_slotCount, savedCount()), g_slotCount); });
        if (g_slotCount < kLoadoutMax)
            m.action("Add More Slots", util::fmt(i18n::tr("10 more loadout slots (%d now, up to %d).").c_str(), g_slotCount, kLoadoutMax), [] {
                g_slotCount = std::min(kLoadoutMax, g_slotCount + 10);
                saveSaved();
                ui::refresh();
            });
        (void)shown;
    };

    ui::get(g_saveAsMenu).rebuild = [](ui::Menu& m) {
        loadSaved();
        for (int i = 0; i < g_slotCount; ++i) {
            const Loadout& lo = g_saved[size_t(i)];
            const std::string label = lo.empty() ? util::fmt(i18n::tr("%d. (empty)").c_str(), i + 1) : util::fmt("%d. %s", i + 1, lo.name.c_str());
            m.action(label, lo.empty() ? i18n::tr("Saves what you carry here.") : i18n::tr("Replaces this one with what you carry."), [i] {
                const std::string def = g_saved[size_t(i)].empty() ? util::fmt("Loadout %d", i + 1) : g_saved[size_t(i)].name;
                ui::textInput("Name this loadout:", def, [i](const std::string& s) {
                    saveInto(i, s);
                    ui::pop();
                });
            });
        }
    };

    ui::get(g_presetsMenu).rebuild = [](ui::Menu& m) {
        for (size_t i = 0; i < std::size(kPresets); ++i) {
            const Loadout lo = preset(i);
            m.action(lo.name, util::fmt("Equip: %s Replaces what you carry of those kinds; nothing is dropped.", describe(lo.weapons).c_str()),
                     [i] { apply(preset(i), false); });
        }
    };

    ui::get(g_builderMenu).rebuild = [](ui::Menu& m) {
        buildChoices();
        loadSaved();
        for (int s = 0; s < 6; ++s) {
            std::vector<std::string> opts{"Keep"};
            for (uint32_t h : g_choices[kSlotKind[s]]) opts.push_back(shownName(h));
            m.list(kSlotName[s], &g_slot[s], opts,
                   "Keep leaves whatever you carry there. Weapons sort into slots the way the game carries them.");
        }
        m.action("Equip This Loadout", "Puts these weapons on your body with full ammo. What they replace is removed, not dropped.",
                 [] { apply(builderLoadout(), true); });
        m.action(g_builderTarget >= 0 ? "Save Back to Its Slot" : "Save As Loadout...",
                 "Saves these choices as a loadout. Weapons the loadout already had keep their parts and finishes.", [] {
            Loadout lo = builderLoadout();
            if (lo.weapons.empty()) return util::notify("Pick at least one weapon first");
            int slot = g_builderTarget >= 0 ? g_builderTarget : firstFree();
            if (slot < 0) return util::notify("Every slot is used: Add More Slots on Loadouts first");
            const Loadout old = g_saved[size_t(slot)];
            for (const wmods::Kit& k : old.kits)
                if (std::find(lo.weapons.begin(), lo.weapons.end(), k.weapon) != lo.weapons.end()) lo.kits.push_back(k);
            if (old.hand && std::find(lo.weapons.begin(), lo.weapons.end(), old.hand) != lo.weapons.end()) lo.hand = old.hand;
            const std::string def = old.empty() ? util::fmt("Loadout %d", slot + 1) : old.name;
            ui::textInput("Name this loadout:", def, [slot, lo](const std::string& s) mutable {
                lo.name = cleanName(s, util::fmt("Loadout %d", slot + 1));
                g_saved[size_t(slot)] = lo;
                saveSaved();
                util::notify(i18n::tr("Saved \"%s\" in slot %d").c_str(), lo.name.c_str(), slot + 1);
            });
        });
        m.action("Start From What I Carry", "Fill the places with your current weapons.", [] {
            setSlots(current(game::me(), "").weapons);
            ui::refresh();
        });
        m.action("Clear Choices", "Every place back to Keep.", [] {
            for (int& v : g_slot) v = 0;
            ui::refresh();
        });
    };

    ui::get(g_savedMenu).rebuild = [](ui::Menu& m) {
        loadSaved();
        if (g_savedSel < 0 || g_savedSel >= kLoadoutMax || g_saved[size_t(g_savedSel)].empty()) return;
        const Loadout& lo = g_saved[size_t(g_savedSel)];
        m.title = lo.name;
        m.action("Equip", "Equips this loadout exactly as saved: weapons with full ammo, their parts and finishes, "
                 "and the one in your hands. Replaced weapons are removed, not dropped.",
                 [] { apply(g_saved[size_t(g_savedSel)], false); });
        m.action("Overwrite With What I Carry", "Replaces it with what you carry now, 1:1.", [] {
            saveInto(g_savedSel, g_saved[size_t(g_savedSel)].name);
        });
        m.link("Edit in Builder", g_builderMenu, "Change its weapons slot by slot; Save Back to Its Slot keeps the "
                                                 "parts of the ones that stay.",
               [] { g_builderTarget = g_savedSel; setSlots(g_saved[size_t(g_savedSel)].weapons); });
        m.action("Rename...", "Give it a new name.", [] {
            ui::textInput("New name:", g_saved[size_t(g_savedSel)].name, [](const std::string& s) {
                if (g_savedSel < 0 || g_saved[size_t(g_savedSel)].empty()) return;
                g_saved[size_t(g_savedSel)].name = cleanName(s, g_saved[size_t(g_savedSel)].name);
                saveSaved();
                ui::refresh();
            });
        });
        m.action("Delete", "Press twice to empty this slot.", [] {
            const double t = util::now();
            if (t > g_deleteArmed) { g_deleteArmed = t + 3.0; return util::notify("Press Delete again to confirm"); }
            g_deleteArmed = 0;
            const std::string n = g_saved[size_t(g_savedSel)].name;
            g_saved[size_t(g_savedSel)] = Loadout{};
            g_savedSel = -1;
            saveSaved();
            util::notify("Deleted \"%s\"", n.c_str());
            ui::pop();
        });
        // its weapons, each with what's on it
        for (uint32_t h : lo.weapons) {
            std::string what = i18n::tr("stock");
            for (const wmods::Kit& k : lo.kits)
                if (k.weapon == h) what = wmods::kitText(k);
            if (h == lo.hand) what += " " + i18n::tr("(in hand)");
            m.info(shownName(h), "", [what] { return what; });
        }
    };
}

void refillAll() {
    Ped p = game::me();
    for (const Weapon& w : g_all) fillAmmo(p, w.hash);
    WEAPON::_REFILL_AMMO_IN_CURRENT_PED_WEAPON(p);
}

// Camera ray: where the player's shot lands (the gameplay camera's line, as the crosshair is).
bool aimHit(Vector3* at, Entity* hitEnt) {
    Vector3 from = CAM::GET_GAMEPLAY_CAM_COORD();
    Vector3 d = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    Vector3 to = game::vec(from.x + d.x * 1000.f, from.y + d.y * 1000.f, from.z + d.z * 1000.f);
    int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, -1, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    uint32_t st = vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE);
    if (st != 2 || !(hit[0] & 0xFF)) return false;
    memcpy(at, end, sizeof(Vector3));
    if (hitEnt) { hitEnt->a = ent[0]; hitEnt->b = ent[1]; }
    return true;
}

void onShotImpl();
void onShot() { onShotImpl(); }
void onShotImpl() {
    Vector3 at;
    Entity e;
    if (!aimHit(&at, &e)) return;
    Ped me = game::me();
    if (g_oneHit && e.valid() && ENTITY::IS_ENTITY_A_PED(e) && e != me)
        ENTITY::SET_ENTITY_HEALTH(e, 0, me, FALSE, FALSE);
    // Explosive / incendiary rounds never go off right next to you (a shot into a wall at arm's length).
    const Vector3 mc = game::coords(me);
    const float dx = at.x - mc.x, dy = at.y - mc.y, dz = at.z - mc.z;
    const bool tooClose = dx * dx + dy * dy + dz * dz < 3.0f * 3.0f * std::max(1.0f, g_explosionSize);
    if ((g_impact == 1 || g_impact == 2) && tooClose) return;
    switch (g_impact) {
    case 1: FIRE::ADD_EXPLOSION(at, g_explosionType, g_explosionSize, g_explosionSound ? TRUE : FALSE, FALSE, 1.0f); break;
    case 2: FIRE::START_SCRIPT_FIRE(at, 25.f, Any(0), 1.0f, 0); break;
    case 3:
        bookmarks::rememberSpot();
        game::teleport(game::mover(), game::vec(at.x, at.y, at.z + 1.0f));
        break;
    case 4:
        if (e.valid() && e != me && e != game::vehicle()) {
            Entity del = e;
            game::deleteEntity(del);
        }
        break;
    case 5:
        if (e.valid() && e != me) {
            Vector3 from = CAM::GET_GAMEPLAY_CAM_COORD();
            float dx = at.x - from.x, dy = at.y - from.y, dz = at.z - from.z, l = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (l > 0.01f) {
                const float f = 60.f / l;
                ENTITY::APPLY_FORCE_TO_ENTITY(e, 1, game::vec(dx * f, dy * f, dz * f + 10.f), game::vec(0, 0, 0), 0, FALSE, TRUE,
                                              TRUE, FALSE, TRUE);
            }
        }
        break;
    default: break;
    }
}

}  // namespace

void testImpact(int mode) {
    int keep = g_impact;
    g_impact = mode;
    Vector3 at{};
    Entity e;
    bool ok = aimHit(&at, &e);
    util::log("lab: aim %s at %.1f %.1f %.1f ent %s", ok ? "hit" : "miss", at.x, at.y, at.z, e.valid() ? "yes" : "no");
    onShot();
    g_impact = keep;
}

// lab: wfit HASH MODE (0 keep, 1 swap, 2 store, 3 swap removing) and carry [on|off]
std::string giveWithFit(uint32_t w, int mode) {
    Ped p = game::me();
    const bool before = has(p, w);
    std::string why;
    const Fit fit = mode == 1 ? Fit::Swap : mode == 2 ? Fit::Store : mode == 3 ? Fit::SwapRemove : Fit::Keep;
    const bool ok = giveOne(p, w, fit, &why);
    return util::fmt("%s (had it before: %s) %s", ok ? "in the inventory" : "NOT added", before ? "yes" : "no", why.c_str());
}
std::string carryState(const std::string& arg) {
    validate();
    if (arg == "on") carry::raise(game::me());
    else if (arg == "off") carry::restore(game::me());
    carry::Limits l;
    std::string why;
    const bool sup = carry::supported(&why);
    if (!carry::read(game::me(), &l)) return util::fmt("carry: no limits read (%s)", sup ? "not a character inventory" : why.c_str());
    return util::fmt("carry: inventory %08X long %d, hand %d, third %d", uint32_t(l.inventory), l.longGuns, l.handguns, l.third);
}

std::string loadoutState() {
    Ped p = game::me();
    classify();
    std::string out;
    for (size_t i = 0; i < g_all.size(); ++i)
        if (carried(p, g_all[i].hash))
            out += util::fmt("%s%s [%s, class %d]", out.empty() ? "" : "; ", g_all[i].name.c_str(), kKindName[g_kind[i]], g_class[i]);
    return "loadout: " + (out.empty() ? std::string("nothing carried") : out);
}

// lab wcat (0.13.0): every catalog weapon with what the running game says of it, one line each in the log.
std::string catalogLab() {
    validate();
    int ok = 0, no = 0;
    for (const CatWeapon& c : kCatalog) {
        const bool valid = WEAPON::IS_WEAPON_VALID(c.hash) != FALSE;
        (valid ? ok : no)++;
        util::log("wcat %08X %-30s %-22s valid %d group %08X carry class %d", c.hash, c.name, kCatNames[c.cat], valid ? 1 : 0,
                  valid ? WEAPON::GET_WEAPONTYPE_GROUP(c.hash) : 0u, valid ? carry::weaponClass(c.hash) : -1);
    }
    for (const CatVariant& v : kVariants)
        util::log("wcat variant %08X %-26s on %08X slot %08X%s", v.mod, v.name, v.base, v.slot, find(v.base) ? "" : " (gun not accepted)");
    return util::fmt("wcat: %d accepted, %d not; %zu unique variants listed", ok, no, g_variants.size());
}
// lab wvar MOD (0.13.0): one unique variant through the menu's path, each step in the log ("weapons: variant").
std::string variantLab(uint32_t mod) {
    validate();
    const CatVariant* v = findVariant(mod);
    if (!v) return util::fmt("wvar: %08X isn't a unique variant Aerosine knows", mod);
    const std::string r = giveVariant(game::me(), *v);
    return util::fmt("wvar %s: %s", v->name, r.empty() ? "part on" : ("stopped at " + r).c_str());
}

std::string inventory(const Ped& p) {
    validate();
    std::string out;
    int n = 0;
    for (const Weapon& w : g_all)
        if (WEAPON::HAS_PED_GOT_WEAPON(p, w.hash, 0, FALSE)) { out += w.name + ", "; ++n; }
    return util::fmt("%d: ", n) + out;
}

namespace {
// ---- Give Weapons (0.13.0: the whole catalog) ----------------------------------------------------------------------
// What a row says: the catalog's class, caliber, firing mode and maker, then Kerosene's own line about it (0.15.0:
// tools/re/weapon_lines.json), in the selected language ("Service Pistol, 9mm, Semi-Auto, Klose. A simple sidearm...").
std::string facts(const CatWeapon& c) {
    std::string s;
    for (const char* f : {c.cls, c.caliber, c.fire, c.maker})
        if (*f) s += (s.empty() ? "" : ", ") + i18n::name("weapon_label", f, f);
    return s;
}
std::string rowDesc(const Weapon& w) {
    std::string s = facts(*w.c);
    const std::string d = *w.c->desc ? i18n::nameHash("weapon_desc", w.hash, w.c->desc) : std::string();
    if (!s.empty() && !d.empty()) s += ". ";
    s += d;
    if (w.cat == kCatHidden) s = i18n::tr("In the game's files with no name and no shop: it may do little or nothing in your hands.");
    if (s.empty()) s = i18n::tr("Into your hands with full ammo.");
    return s;
}
void notGiven(const std::string& nm, Kept is) {
    if (is == Kept::InLocker) util::notify("%s is in your weapon locker, but the game didn't hand it over here (the log says why)", nm.c_str());
    else util::notify("The game didn't take the %s (the log says why)", nm.c_str());
}
void giveJob(uint32_t h, std::string nm) {
    jobs::post(util::fmt("Giving %s", nm.c_str()).c_str(), [h, nm] {
        bool held = true;
        Kept is = Kept::NoWay;
        if (!give(game::me(), h, true, &held, true, nullptr, Keep::Yes, &is)) return notGiven(nm, is);
        g_bodyAt = -1;
        if (is == Kept::OnBody) util::notify("%s: a save won't keep this one. Drop it and give it again for one that stays yours", nm.c_str());
        else if (held) util::notify("%s", nm.c_str());
        else util::notify("%s: it's yours, but the game won't put it in your hands here (try the weapon wheel)", nm.c_str());
    });
}
// Weapons the game won't put in your hands from a menu (0.13.0, checked in game 15 Dec): given, carried, in the inventory,
// and SET_CURRENT_PED_WEAPON and SET_CURRENT_PED_WEAPON_BY_GUID both leave you unarmed. Shown grayed out, with EXP.
bool noHands(uint32_t h) { return h == 0xD17E2826u; }  // Metal Detector: only the game's own metal detecting
void giveRow(ui::Menu& m, const Weapon& w) {
    const uint32_t h = w.hash;
    const std::string nm = shownName(h);
    if (noHands(h)) {
        m.info(nm, "The game only lets you hold this through its own metal detecting. It's given, but you can't hold "
                   "it yet.").exp();
        return;
    }
    const std::string cls = *w.c->cls ? i18n::name("weapon_label", w.c->cls, w.c->cls) : std::string();
    m.action(nm, rowDesc(w), [h, nm] { giveJob(h, nm); }).thing("weapon", util::fmt("%08X", h));
    if (!cls.empty()) m.val([cls] { return cls; });
}

// ---- Unique variants (0.13.0, EXP) ---------------------------------------------------------------------------------
// A named part for the weapon's base slot (see the inventory above: under each weapon, its base part in the weapon's
// own slot). Kerosene gives the weapon, finds your copy of it under your character, gives the part to that weapon (the
// give block's GUID, vspawn::giveItemRawTo), then to you if that doesn't take, finds the part under your character and
// puts it on in that slot (_INVENTORY_EQUIP_ITEM_WITH_GUID), as the wardrobe puts a phone case on. Every step is logged
// ("weapons: variant"). The 15 Dec tests: a part given to the character is accepted (status 5) and lands nowhere.
// Not used: _ADD_INVENTORY_ITEM_TO_PED (0xCB938A84ADA7AA53, VISE's ped, item, slot, reason): it faulted in game
// (0xC0000005) and the game hung after it.
bool partOn(int inv, const uint64_t guid[2]) {
    PartRec r;
    return recOf(inv, guid, &r) && r.b[0x28] != 0;  // +0x28: worn / fitted
}
// Worker fiber. Returns "" when the part is on, else what stopped it.
std::string giveVariant(const Ped& p, const CatVariant& v) {
    if (!give(p, v.base, true, nullptr, true, nullptr, Keep::Yes)) return "gun";
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(p);
    if (inv == 0 || inv == -1) return "inventory";
    uint64_t ch[2];
    if (!characterNode(p, inv, ch)) {
        util::log("weapons: variant %s: no character node in inventory %d", v.name, inv);
        return "inventory";
    }
    Found gun, part;
    int copies = 0;
    if (!findUnder(inv, ch, v.base, &gun, 0x7A78C04Du, &copies) && !findUnder(inv, ch, v.base, &gun, 0, &copies)) {
        util::log("weapons: variant %s: the %08X isn't under your character", v.name, v.base);
        return "part";
    }
    PartRec br;  // what the weapon's base slot holds (logged)
    uint32_t baseItem = 0;
    for (uint32_t i = 0; recOf(inv, gun.guid, &br) && i < br.kids(); ++i) {
        PartRec k;
        if (childOf(inv, gun.guid, i, &k) && k.slot() == v.slot) { baseItem = k.item(); break; }
    }
    // 0.13.0: as Customize Weapons fits a part, into the gun's own slot (the base slot), the GUID as the game's slot search
    // writes it, the add request (Maxello1's #122) where the slot is full; then the standard base part taken off, so the
    // variant is the one you see (in game, 16 Dec: left on, the gun still showed the standard one).
    (void)part;
    std::string how;
    const std::string r = wmods::fit(p, v.base, v.mod, v.slot, &how);
    util::log("weapons: variant %s (%08X for %08X, slot %08X): part in slot %08X under %08X (%s), the base slot held %08X, %s", v.name,
              v.mod, v.base, v.slot, v.slot, v.base, how.empty() ? "on the weapon already" : how.c_str(), baseItem,
              r.empty() ? "on" : r.c_str());
    WEAPON::SET_CURRENT_PED_WEAPON(p, v.base, TRUE, 0, FALSE, FALSE, 0);
    if (r.empty()) wmods::redraw(p, v.base);  // the variant is what you see
    if (r.empty()) return "";
    return r == "equip" ? "equip" : "part";
}
void variantJob(const CatVariant* v) {
    const std::string nm = i18n::nameHash("weapon", v->mod, v->name), gun = shownName(v->base);
    jobs::post(util::fmt("Giving %s", nm.c_str()).c_str(), [v, nm, gun] {
        const std::string r = giveVariant(game::me(), *v);
        g_bodyAt = -1;
        if (r.empty()) util::notify("%s", nm.c_str());
        else if (r == "gun") util::notify("The game didn't take the %s (the log says why)", gun.c_str());
        else if (r == "inventory") util::notify("%s: only Jason and Lucia keep weapon parts", nm.c_str());
        else util::notify("%s given; the game wouldn't fit the %s part (the log says why)", gun.c_str(), nm.c_str());
    });
}
void variantRow(ui::Menu& m, const CatVariant& v) {
    const std::string nm = i18n::nameHash("weapon", v.mod, v.name), gun = shownName(v.base);
    std::string d = *v.shop ? util::fmt(i18n::tr("Sold in one shop only (%s).").c_str(), i18n::name("weapon_shop", v.shop, v.shop).c_str())
                  : v.kind == 1 ? i18n::tr("A story signature.")
                                : i18n::tr("Named for who carries it in the story: a person, a gang or an agency.");
    d += " " + util::fmt(i18n::tr("Gives the %s and fits its part.").c_str(), gun.c_str());
    const CatVariant* vp = &v;
    const std::string kind = v.kind == 0 ? i18n::tr("Shop Exclusive") : v.kind == 1 ? i18n::tr("Story") : i18n::tr("Named");
    m.action(nm, d, [vp] { variantJob(vp); }).val([kind] { return kind; }).thing("weapon_variant", util::fmt("%08X", v.mod));
}
}  // namespace

int buildMenu() {
    int id = ui::create("Weapons", "weapons");
    // Favorites (0.13.0): = on a weapon or a unique variant anywhere puts it on Favorites > Weapons / Unique Variants.
    favorites::addKind("weapon", "Weapons", "Your favorite weapons: Enter gives one, as from Give Weapons.", [](ui::Menu& m, const std::string& id) {
        validate();
        const uint32_t h = uint32_t(strtoul(id.c_str(), nullptr, 16));
        for (const Weapon& w : g_all)
            if (w.hash == h) { giveRow(m, w); return true; }
        return false;
    });
    favorites::addKind("weapon_variant", "Unique Variants", "Your favorite unique variants: Enter gives the weapon and fits its part.",
                       [](ui::Menu& m, const std::string& id) {
        validate();
        const uint32_t h = uint32_t(strtoul(id.c_str(), nullptr, 16));
        for (const CatVariant* v : g_variants)
            if (v->mod == h) { variantRow(m, *v); return true; }
        return false;
    });
    buildLoadoutMenus();
    int giveM = ui::create("Give Weapons", "give_weapons");
    g_catMenu = ui::create("Category", "weapon_category");
    g_varMenu = ui::create("Unique Variants", "weapon_variants");
    g_varGunPage = ui::create("Variants", "weapon_variants_of");
    g_makerMenu = ui::create("By Manufacturer", "weapon_makers");
    g_makerPage = ui::create("Manufacturer", "weapon_maker");
    int ammo = ui::create("Ammo", "ammo");
    int gun = ui::create("Bullets & Gun Modes", "gun_modes");
    int aim = aimassist::buildMenu();
    const int customize = wmods::buildMenu();

    ui::get(id)
        .link("Loadouts", g_loadoutsMenu,
              "What you carry: 2 long guns, 2 handguns, melee and a throwable. Presets, your own loadouts and a "
              "builder. Nothing gets dropped.")
        .link("Give Weapons", giveM, "Every weapon in the game, hidden ones too, by category or maker, plus unique "
              "variants. Given with full ammo; if that slot is full one is replaced, never dropped.")
        .link("Customize Weapons", customize, "Every part, finish, color and camo for your weapons, fitted the "
              "game's way. Stock, best-stat and random setups, saved weapons, No Spread and No Recoil.")
        .markNew("0.13.0")
        .link("Ammo", ammo, "Refill, infinite ammo, no reload.")
        .link("Bullets & Gun Modes", gun, "Explosive and incendiary rounds, teleport / delete / force guns, one-hit kills.")
        .link("Aim Assist", aim, "Your shots go to the person nearest the crosshair: silent aim inside a circle, "
              "with target filters and a line-of-sight check.")
        .markNew("0.12.1")
        .action("Drop Current Weapon", "Drops the weapon in your hands.", [] {
            WEAPON::MAKE_PED_DROP_WEAPON(game::me(), TRUE, 0, FALSE, FALSE);
        })
        .info("Current Weapon", "What you're holding.", [] {
            uint32_t w = currentWeapon(game::me());
            validate();
            const Weapon* k = find(w);
            return k ? shownName(w) : (w == kUnarmed ? i18n::tr("Unarmed") : util::fmt("0x%08X", w));
        });

    ui::get(giveM).rebuild = [](ui::Menu& m) {
        validate();
        m.action("Search Weapons", "Find any weapon or unique variant by typing its name.", [] { search::openIn("Weapons"); })
            .val([] { return std::string("/"); })
            .markNew("0.13.0");
        for (int k : g_cats) {
            int n = 0;
            for (const Weapon& w : g_all) n += w.cat == k;
            const char* desc = k == kCatStory ? "The versions story missions and NPCs carry: no maker of their own, or a type of their own."
                             : k == kCatHidden ? "In the game's files with no name and no shop. They may do little or nothing in your hands."
                                               : "";
            m.link(i18n::name("category", kCatNames[k], kCatNames[k]), g_catMenu,
                   *desc ? std::string(i18n::tr(desc)) : util::fmt(i18n::tr("%d weapons.").c_str(), n), [k] { g_cat = k; })
                .val([n] { return util::fmt("%d", n); });
            if (k >= kCatStory) m.exp();
            if (k >= kCatStory || k == 9 || k >= 13) m.markNew("0.13.0");  // Special Guns, Sports & Toys, Gadgets, Story, Hidden
        }
        m.link("Unique Variants", g_varMenu,
               "Every one-of-a-kind weapon by the gun it's built on: shop exclusives (The Silver 1922...), story "
               "signatures and named ones (Raul's 1922...). Gives the gun, then fits its part.")
            .val([] { return util::fmt("%zu", g_variants.size()); })
            .markNew("0.13.0");
        m.link("By Manufacturer", g_makerMenu, "Every gun by the company that makes it, with its unique variants.")
            .markNew("0.13.0");
        m.info("Weapons Found", "From the game's own item catalog: the weapons this game accepts, of all it defines.",
               [] { return util::fmt("%zu / %zu", g_all.size(), g_all.size() + size_t(g_rejected)); });
    };
    // Search All (0.13.0): weapons by name, given as from Give Weapons (the category pages are shared, so not indexed).
    search::addSource("Weapons", [](ui::Menu& m, const std::string& q) {
        validate();
        const std::string l = searchtext::fold(util::trim(q));
        if (l.empty()) return;
        for (const Weapon& w : g_all) {
            const std::string nm = shownName(w.hash);
            if (searchtext::fold(nm).find(l) == std::string::npos && searchtext::fold(w.name).find(l) == std::string::npos) continue;
            giveRow(m, w);
            m.items.back().label = nm;
        }
        // The unique variants (their pages are shared, one per weapon, so Search All doesn't index them)
        for (const CatVariant* v : g_variants) {
            const std::string nm = i18n::nameHash("weapon", v->mod, v->name);
            if (searchtext::fold(nm).find(l) == std::string::npos && searchtext::fold(v->name).find(l) == std::string::npos) continue;
            variantRow(m, *v);
            m.items.back().label = nm;
        }
    });
    ui::get(g_catMenu).rebuild = [](ui::Menu& m) {
        validate();
        if (g_cat < 0 || g_cat >= kCatCount) return;
        m.title = i18n::name("category", kCatNames[g_cat], kCatNames[g_cat]);
        for (const Weapon& w : g_all)
            if (w.cat == g_cat) giveRow(m, w);
    };
    ui::get(g_varMenu).rebuild = [](ui::Menu& m) {
        validate();
        std::vector<uint32_t> guns;  // in catalog order (g_variants is sorted by its weapon)
        for (const CatVariant* v : g_variants)
            if (std::find(guns.begin(), guns.end(), v->base) == guns.end()) guns.push_back(v->base);
        for (uint32_t g : guns) {
            int n = 0;
            std::string names;
            for (const CatVariant* v : g_variants)
                if (v->base == g) names += std::string(n++ ? ", " : "") + i18n::nameHash("weapon", v->mod, v->name);
            m.link(shownName(g), g_varGunPage, names, [g] { g_varGun = g; }).val([n] { return util::fmt("%d", n); });
        }
        if (g_variants.empty()) m.info("Unique Variants", "None of their guns are weapons in this build.", [] { return std::string("0"); });
    };
    ui::get(g_varGunPage).rebuild = [](ui::Menu& m) {
        validate();
        m.title = shownName(g_varGun);
        for (const CatVariant* v : g_variants)
            if (v->base == g_varGun) variantRow(m, *v);
    };
    ui::get(g_makerMenu).rebuild = [](ui::Menu& m) {
        validate();
        for (size_t i = 0; i < g_makers.size(); ++i) {
            int n = 0;
            for (const Weapon& w : g_all) n += g_makers[i] == w.c->maker;
            const int idx = int(i);
            m.link(i18n::name("weapon_label", g_makers[i], g_makers[i]), g_makerPage, util::fmt(i18n::tr("%d weapons.").c_str(), n),
                   [idx] { g_maker = idx; })
                .val([n] { return util::fmt("%d", n); });
        }
    };
    ui::get(g_makerPage).rebuild = [](ui::Menu& m) {
        validate();
        if (g_maker < 0 || g_maker >= int(g_makers.size())) return;
        const std::string mk = g_makers[size_t(g_maker)];
        m.title = i18n::name("weapon_label", mk, mk);
        for (const Weapon& w : g_all)
            if (mk == w.c->maker) giveRow(m, w);
        for (const CatVariant* v : g_variants) {
            const Weapon* b = find(v->base);
            if (b && mk == b->c->maker) variantRow(m, *v);
        }
    };

    ui::get(ammo)
        .action("Refill All Ammo", "Max ammo for every weapon.", [] { validate(); refillAll(); ::ammo::refillAll(); util::notify("Ammo refilled"); })
        .toggle("Infinite Ammo", &g_infAmmo, "Keeps the weapon in your hands full.")
        .toggle("No Reload", &g_noReload, "Bottomless magazine.", [] {
            if (!g_noReload) WEAPON::SET_PED_INFINITE_AMMO_CLIP(game::me(), FALSE);
        })
        // 0.12.1 (Gamen0ut's #120, #115): no native lowers the ammo on 1.0.2.1 (_REMOVE_ALL_PED_AMMO does nothing,
        // SET_AMMO_IN_CLIP crashes the game), so the game's ammo records are written instead (ammo.cpp). Infinite Ammo
        // and No Reload go off first, or they'd fill it straight back.
        .action("Remove All Ammo", "Empties every gun you carry, magazine included. Throwables are left alone. Turns "
                                   "Infinite Ammo and No Reload off.", [] {
            g_infAmmo = false;
            g_noReload = false;
            WEAPON::SET_PED_INFINITE_AMMO_CLIP(game::me(), FALSE);
            ::ammo::removeAll();
        })
        ;

    ui::get(gun)
        .list("Impact Effect", &g_impact, kImpactNames, "What happens where your shots land.")
        .integer("Explosion Type", &g_explosionType, 0, 80, 1, "%d", "The game's explosion type for Explosive rounds.")
        .real("Explosion Size", &g_explosionSize, 0.1f, 10.f, 0.1f, "%.1fx", "Explosion scale.")
        .toggle("Explosion Sound", &g_explosionSound, "Audible explosions.")
        .toggle("One-Hit Kills", &g_oneHit, "Any ped you shoot dies at once.");
    wmods::gunplayRows(ui::get(gun));
    return id;
}

void tick(double now) {
    Ped p = game::me();
    if (!p.valid()) return;
    if (!g_validated && models::validationDone()) validate();  // once, after the model checks
    if (g_noReload) WEAPON::SET_PED_INFINITE_AMMO_CLIP(p, TRUE);
    wmods::tick(now);  // No Spread / No Recoil (Gamen0ut's #242)
    if (g_infAmmo && now >= g_nextAmmo) {
        g_nextAmmo = now + 0.25;
        uint32_t w = currentWeapon(p);
        if (w && w != kUnarmed) fillAmmo(p, w);
    }
    if ((g_impact || g_oneHit) && now >= g_nextImpact && PED::IS_PED_SHOOTING(p)) {
        g_nextImpact = now + 0.08;
        onShot();
    }
}

// The ped you become (asplayer.cpp, 0.11.0): your carried weapons go with you.
std::vector<uint32_t> carriedList(const Ped& p) { return game::exists(p) ? carriedAll(p) : std::vector<uint32_t>{}; }
bool giveTo(const Ped& p, uint32_t w) { return game::exists(p) && give(p, w, false, nullptr, true, nullptr, Keep::TakeOut); }
bool giveKept(const Ped& p, uint32_t w) { return game::exists(p) && give(p, w, false, nullptr, true, nullptr, Keep::Yes); }
// For addons (0.15.0).
Given giveFor(const Ped& p, uint32_t w, bool replace, bool hand) {
    bool held = false, noRoom = false;
    if (!game::exists(p)) return Given::Gone;
    const bool away = !carried(p, w) && has(p, w);  // before: a give that fails can leave a record
    // Never replace then: that would clear their own from the locker, its parts and all (clearGhosts), for a plain new one.
    if (give(p, w, hand, hand ? &held : nullptr, replace && !away, &noRoom)) return Given::Yes;
    return !game::exists(p) ? Given::Gone : away ? Given::Away : noRoom ? Given::NoRoom : Given::No;
}
uint32_t inHand(const Ped& p) { return game::exists(p) ? currentWeapon(p) : 0; }
bool owned(const Ped& p, uint32_t w) { return game::exists(p) && has(p, w); }
bool heldGuid(const Ped& p, uint64_t out[2]) {
    alignas(16) uint64_t g[4] = {};
    if (!vh::invoke<BOOL>(0xC498B5E24B6DE1D7ull, p, g)) return false;  // VI_GET_CURRENT_PED_WEAPON_GUID(ped, out*)
    return out[0] = g[0], out[1] = g[1], g[0] || g[1];
}
bool guidOf(const Ped& p, uint32_t w, uint64_t out[2]) {
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(p);
    Found f;
    if (inv == 0 || inv == -1 || !findMine(p, inv, w, &f)) return false;
    return out[0] = f.guid[0], out[1] = f.guid[1], true;
}
// The number in the gun is only the gun's: put away or taken into a car, it's made again from what the ped has of that ammo, and the game
// never keeps more of that than GET_MAX_AMMO. 500 set in a pistol were 100 a moment later (24 Dec 2026).
int mostAmmo(const Ped& p, uint32_t w) {
    int most = 0;
    vh::invoke<uint64_t>(0x85DF36CC23E9EDD3ull, p, &most, w);  // GET_MAX_AMMO(ped, int*, weapon)
    return std::max(most, 0);
}
void keepAmmo(const Ped& p, uint32_t w, int total) {
    const uint32_t kind = WEAPON::GET_PED_AMMO_TYPE_FROM_WEAPON(p, w);
    if (kind && total > WEAPON::GET_PED_AMMO_BY_TYPE(p, kind)) WEAPON::SET_PED_AMMO_BY_TYPE(p, kind, total, 0);
}
bool onPed(const Ped& p, uint32_t w) { return game::exists(p) && carried(p, w); }
// (A gun in the weapon locker isn't put on the body by marking it equipped by its GUID, nor by SET_CURRENT_PED_WEAPON_BY_GUID: the record
// says equipped and the ped still doesn't carry it. Tried in game 24 Dec 2026. 0.15.5: the locker's own request does it, takeOut above.
// An addon's give still doesn't touch theirs: Given::Away.)
// One that an addon lent the player. By its GUID, as clearGhosts: also from the hand (seen in game 24 Dec 2026).
bool takeAway(const Ped& p, uint32_t w, const uint64_t* guid) {
    if (!owned(p, w)) return true;
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(p);
    Found f;
    if (inv == 0 || inv == -1 || !findMine(p, inv, w, &f)) return false;
    alignas(16) uint64_t g[4] = {guid ? guid[0] : f.guid[0], guid ? guid[1] : f.guid[1], 0, 0};
    vh::invoke<int>(0x6E7EEB7AAE3C48EAull, p, g, kRemoveReason);  // _REMOVE_WEAPON_FROM_PED_BY_GUID
    const auto there = [&] { Found now; return findMine(p, inv, w, &now) && now.guid[0] == g[0] && now.guid[1] == g[1]; };
    bool kept = true;
    for (int i = 0; i < 30 && kept; ++i) WAIT(0), kept = game::exists(p) && there();
    util::log("weapon %08X, lent by an addon: %s", w, kept ? "the game kept it" : "taken back");
    return !kept;
}
// A weapon by its name: all of it, else a part that only one has. Or the game's own name for it.
uint32_t byName(const std::string& text) {
    validate();
    const std::string t = util::lower(text);
    if (t.empty()) return 0;
    if (const uint32_t h = util::joaat(t.c_str()); valid(h)) return h;
    for (const Weapon& w : g_all)
        if (util::lower(shownName(w.hash)) == t || util::lower(w.name) == t) return w.hash;
    const auto some = findWeapons(text, 2);
    return some.size() == 1 ? some[0].first : 0;
}
bool longGun(uint32_t w) { return kindOf(w) == kLong; }
// Into p's hands, waiting until it's there: right after a give, or while a gun is being put away, the game ignores the
// first SET_CURRENT_PED_WEAPON (bodyguards, 0.14.0: the first guard of every arming, and every melee guard, stayed
// unarmed in game). Asked again every 15 frames, half a second at most. Worker fiber.
bool equip(const Ped& p, uint32_t w) {
    if (!game::exists(p) || !carried(p, w)) return false;
    for (int i = 0; i < 4; ++i) {
        WEAPON::SET_CURRENT_PED_WEAPON(p, w, TRUE, 0, FALSE, FALSE, 0);
        for (int f = 0; f < 15; ++f) {
            if (currentWeapon(p) == w) return true;
            WAIT(0);
        }
    }
    return currentWeapon(p) == w;
}
// Bodyguards' loadouts (0.14.0): the guns a ped carries taken off, the way a loadout clears a kind (no drops). Worker fiber.
bool clearGuns(const Ped& p) {
    if (!game::exists(p)) return false;
    const bool longOff = clearKind(p, kLong, nullptr);
    return clearKind(p, kHand, nullptr) && longOff;
}
// Spawn by Hash (0.12.0): any weapon the game has, by its hash; named when Kerosene's list has it.
bool valid(uint32_t w) { return w && w != kUnarmed && WEAPON::IS_WEAPON_VALID(w); }
std::string label(uint32_t w) {
    validate();
    return find(w) ? shownName(w) : std::string();
}
void giveMe(uint32_t w) {
    const std::string nm = label(w).empty() ? util::fmt("0x%08X", w) : label(w);
    jobs::post(util::fmt("Giving %s", nm.c_str()).c_str(), [w, nm] {
        Kept is = Kept::NoWay;
        if (!give(game::me(), w, true, nullptr, true, nullptr, Keep::Yes, &is)) return notGiven(nm, is);
        g_bodyAt = -1;
        if (is == Kept::OnBody) util::notify("%s: a save won't keep this one. Drop it and give it again for one that stays yours", nm.c_str());
        else util::notify("%s", nm.c_str());
    });
}
int variantsMenu() { return g_varMenu; }
// Weapon customization (0.13.0) links a gun's own variants: the page, set to that gun; *count how many it has.
bool isVariant(uint32_t gun, uint32_t part) {
    const CatVariant* v = findVariant(part);
    return v && v->base == gun;
}
int variantsOf(uint32_t gun, int* count) {
    validate();
    int n = 0;
    for (const CatVariant* v : g_variants) n += v->base == gun;
    if (count) *count = n;
    g_varGun = gun;
    return g_varGunPage;
}
std::vector<std::pair<uint32_t, std::string>> findWeapons(const std::string& text, size_t most) {
    validate();
    std::vector<std::pair<uint32_t, std::string>> out;
    const std::vector<std::string> words = searchtext::terms(searchtext::fold(util::trim(text)));
    if (words.empty()) return out;
    for (const Weapon& w : g_all) {
        const std::string n = shownName(w.hash), l = searchtext::fold(n), e = searchtext::fold(w.name);
        bool all = true;
        for (const std::string& t : words) if (l.find(t) == std::string::npos && e.find(t) == std::string::npos) { all = false; break; }
        if (all) out.emplace_back(w.hash, n);
        if (out.size() >= most) break;
    }
    return out;
}
}  // namespace weapons
