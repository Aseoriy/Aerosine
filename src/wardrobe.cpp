// Kerosene - wardrobe: the story characters' clothing, hair and cosmetics through the game's own inventory.
//
// GTA VI keeps Jason's and Lucia's clothes as inventory items (the same item database the shops sell from):
//   root ─ character (item 0x4F31C2D3, one per story character) ─ wardrobe (0x350BCC77 in slot 0x3DABBFA7)
//        ─ every clothing / cosmetic item the character owns, in its category slot, flag byte +0x28 = worn.
// Reading that tree tells exactly what the character has on; _INVENTORY_EQUIP_ITEM_WITH_GUID puts an owned item
// on, and VI_GIVE_ITEM_TO_PED_ASYNC adds one the character doesn't own yet.
//
// Clothing for any ped (0.10.0, NPC Inspector > Clothing): the CMetaPed load-and-equip path by nvianin
// (github.com/nvianin, GitHub issue #1); see metaped.cpp.
//
// Character Looks (0.10.0, on the same page for any ped): the model's own looks, each a whole outfit, put on by the
// game's own dressing; by dschmidt10 (github.com/dschmidt10, pull request #26); see looks.cpp.
//
// Translations (0.10.0): item, category and notification text in the selected language, by xuanwoa
// (github.com/xuanwoa, pull request #15).
#include "kerosene.h"
#include "wardrobe_rules.h"
#include "wear_parts.h"
#include "clothing_options.h"
#include "look_guard.h"
#include "search_text.h"
#include "tattoos.h"
#include "undo.h"
#include "look_dress.h"
#include "fulltest.h"

#include <chrono>
#include <array>
#include <algorithm>
#include <atomic>
#include <map>
#include <set>
#include <ctime>
#include <cstdarg>

namespace nativeWardrobe {  // native_wardrobe.cpp, here.h
void open();
bool menuOpen();
void hereTick(double now);
void hereOpen(uint64_t kind);
bool gameBusy(void (*again)());
bool standFirst(Ped me, void (*then)());
}

namespace wardrobe {
namespace {
// name: the key the code uses (kPlaces, kParts); group 0 clothing, 1 hair & body; male / female: what the menu calls it on
// a man's or a woman's pages (0.11.0: the game files men's swim and dive tops under the same item type as bikini tops).
struct CatCategory { const char* name; int group; const char* male; const char* female; };
// gender 0 any, 1 male, 2 female; flags: 1 locked behind progress, 2 an award, 4 never sold, 8 story only (0.11.0)
// parts: the category whose body places and MetaPed parts the piece has (its game type). The 0.11.0 audit lists some
// pieces under a better category (leggings the game files as pants); they still take off and replace what their type does.
struct CatItem { uint32_t id; uint16_t cat; uint16_t name, variant; uint8_t gender, flags; uint16_t parts; };
// Customization outside the catalog (0.11.0): MetaPed pieces from the game's kit table and Jason's and Lucia's story
// outfit sets, put on the live look by key (item, pack), and the phone cases (inventory items in the phone's slot).
struct ExtraItem { uint32_t item, pack; int16_t cat; uint16_t name, variant; uint8_t gender, kind; };
enum : uint8_t { kExtraStory = 1, kExtraKit = 2, kExtraPhone = 3, kExtraNpcKit = 4 };
// Extra Pieces groups across categories (Novelty Masks, Tactical & Military Gear...): catalog pieces (extra 0) and extra
// pieces (extra 1, by item and pack), each still listed in its own category too.
struct ThemeItem { uint32_t item, pack; uint8_t theme, extra; };
// NPC kit pieces (0.12.0): other items for the same look and pack, best first, tried when a piece's key loads or shows nothing.
struct KitAlt { uint32_t item, pack, alt; };
// Kit pins (0.12.0): a ped model whose kit defines an item outside the catalog (its key: kit files are named by it).
struct KitPin { uint32_t item; uint64_t model; };
// A piece the game's outfits always put on with another: an animal costume and its head (a novelty mask), 0.12.0.
struct KitWith { uint32_t item, pack, with, withPack; };
enum : uint8_t { kFlagLocked = 1, kFlagAward = 2, kFlagUnsold = 4, kFlagStory = 8, kFlagNever = 16 };
#include "wardrobe_catalog.inc"
}  // namespace
}  // namespace wardrobe

namespace wardrobe {
namespace {
constexpr uint64_t kGetInventoryId = 0x5C09919CEC2DCB5Dull;  // (Ped) -> int
constexpr uint64_t kGuidFromItem = 0xE7A37576779202C1ull;    // (inv, parent*, item, slot, out*) -> BOOL
constexpr uint64_t kGetItem = 0x3B546F7668FF1710ull;         // (inv, guid*, out*) -> BOOL
constexpr uint64_t kGetChild = 0xD4C7C4BB3265B7A0ull;        // (inv, guid*, index, out*) -> BOOL
constexpr uint64_t kEquip = 0x7AD89F2F8CBCEE1Dull;           // (inv, guid*, BOOL on, Hash reason) -> int
constexpr uint32_t kCharacterItem = 0x4F31C2D3u, kWardrobeItem = 0x350BCC77u, kWardrobeSlot = 0x3DABBFA7u;
constexpr uint32_t kMale = 0x28B9713Fu, kFemale = 0xF31883A7u;  // the body item every wardrobe holds
constexpr uint32_t kCostumeCat = 0x596DBAB8u;                   // MetaPed "costume": the animal suits, the onesie, the bondage suit
// The body item is in the catalog too (category "Other", named Male / Female): it's never taken off, listed as worn
// clothing or counted as a piece (issue #13: Take Off Everything sent it for removal).
bool isBody(uint32_t item) { return item == kMale || item == kFemale; }

// INVENTORY_GET_INVENTORY_ITEM's record: +0x00 GUID, +0x10 item, +0x14 parent GUID, +0x24 slot, +0x28 worn,
// +0x30 quantity, +0x38 child count.
struct Rec {
    alignas(16) uint8_t b[128] = {};
    const uint64_t* guid() const { return reinterpret_cast<const uint64_t*>(b); }
    uint32_t u32(int o) const { uint32_t v; memcpy(&v, b + o, 4); return v; }
    uint32_t item() const { return u32(0x10); }
    uint32_t slot() const { return u32(0x24); }
    bool worn() const { return b[0x28] != 0; }
    uint32_t kids() const { return u32(0x38); }
    bool hasParent() const { return u32(0x14) | u32(0x18) | u32(0x1C) | u32(0x20); }
};

bool get(int inv, const uint64_t* guid, Rec* r) {
    *r = Rec{};
    return vh::invoke<BOOL>(kGetItem, inv, guid, r->b, FALSE) != FALSE;
}
bool child(int inv, const uint64_t* guid, int i, Rec* r) {
    *r = Rec{};
    return vh::invoke<BOOL>(kGetChild, inv, guid, i, r->b) != FALSE;
}
}  // namespace

int inventoryOf(const Ped& p) { return game::exists(p) ? vh::invoke<int>(kGetInventoryId, p) : -1; }

bool load(const Ped& p, Contents* out, std::string* why, int want) {
    *out = Contents{};
    const int inv = inventoryOf(p);
    out->inv = inv;
    if (inv == -1) {
        if (why) *why = "this ped has no wardrobe (only the story characters do)";
        return false;
    }
    // Any wardrobe, then up to the root.
    alignas(16) uint64_t zero[4] = {}, g[4] = {};
    if (!vh::invoke<BOOL>(kGuidFromItem, inv, zero, kWardrobeItem, kWardrobeSlot, g)) {
        if (why) *why = "no wardrobe in this character's inventory";
        return false;
    }
    Rec r;
    for (int up = 0; up < 8 && get(inv, g, &r) && r.hasParent(); ++up) memcpy(g, r.b + 0x14, 16);
    // Which story character: asked for (1 Jason, 0 Lucia), else the ped's own persistent character.
    // 0.15.0 (#413): by whose ped it is first. The native below answers 0 for a live ped in most of the game, and that was
    // taken for Jason: Lucia's weapon parts were read from Jason's weapon locker.
    int male = want;
    if (male < 0) male = game::leadOf(p);
    if (male < 0) {
        const uint32_t ch = uint32_t(vh::invoke<int>(0xE14D40F7F7B2B95Dull, p));
        male = ch == 0xD058819Fu ? 0 : 1;  // Lucia, else Jason
    }
    // Each character under the root: pick the one whose body item matches the ped.
    Rec root;
    if (!get(inv, g, &root)) {
        if (why) *why = "inventory root unreadable";
        return false;
    }
    std::vector<Contents> found;
    for (uint32_t i = 0; i < root.kids() && i < 64; ++i) {
        Rec c;
        if (!child(inv, g, int(i), &c) || c.item() != kCharacterItem) continue;
        for (uint32_t j = 0; j < c.kids() && j < 256; ++j) {
            Rec w;
            if (!child(inv, c.guid(), int(j), &w) || w.item() != kWardrobeItem) continue;
            Contents k;
            k.inv = inv;
            k.characterSlot = c.slot();
            memcpy(k.wardrobe, w.b, 16);
            for (uint32_t n = 0; n < w.kids() && n < kMostOwned; ++n) {
                Rec e;
                if (!child(inv, w.guid(), int(n), &e)) continue;
                if (e.item() == kMale) k.male = 1;
                if (e.item() == kFemale) k.male = 0;
                Owned o;
                o.item = e.item();
                o.slot = e.slot();
                o.worn = e.worn();
                memcpy(o.guid, e.b, 16);
                k.items.push_back(o);
            }
            found.push_back(std::move(k));
        }
    }
    if (found.empty()) {
        if (why) *why = "no character wardrobe found";
        return false;
    }
    size_t best = 0;
    for (size_t i = 0; i < found.size(); ++i)
        if (found[i].male == male) { best = i; break; }
    *out = std::move(found[best]);
    return true;
}

int equip(int inv, const uint64_t guid[2], bool on, uint32_t reason) {
    alignas(16) uint64_t g[4] = {guid[0], guid[1], 0, 0};
    return vh::invoke<int>(kEquip, inv, g, on ? TRUE : FALSE, reason);
}

// ============================================================================================
//  Menu
// ============================================================================================
namespace {
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
int g_who = 0;                 // 0 automatic (the character you are), 1 Jason, 2 Lucia
bool g_ownedOnly = false, g_allGenders = false;  // 0.10.0: the whole catalog by default (people only saw what they owned)
// Clothes Only (Syarx): outfits saved while it's on hold clothing and accessories only, and while it's on, wearing any
// saved outfit changes only those (see clothesOnly() below). Kept in outfits.ini (option.clothes_only).
bool g_clothesOnly = false, g_clothesOnlyRead = false;
int g_tatMenu = -1, g_tatAllMenu = -1;  // Remove Tattoos (0.15.5) and its Yes page
int g_catMenu = -1, g_cat = 0, g_wearingMenu = -1, g_outfitsMenu = -1, g_storySave = -1, g_storyDelete = -1;
Contents g_c;                  // the last wardrobe read
bool g_cOk = false;
// Stay Undressed (0.9.2): the game dresses the character again when it rebuilds the look (walking into a safe house or
// another interior, a cutscene, a respawn), so Take Off Everything alone doesn't last. While this is on, wardrobe::tick
// looks at the controlled character twice a second and takes off whatever has come back. Session only, never saved.
bool g_keep = false;
bool g_shoeless = false;
double g_shoeNext = 0, g_shoeSince = 0;
int g_shoeAttempts = 0;
double g_keepNext = 0, g_keepWin = 0;   // next look; start of the current minute
// 0.14.2 (#364): Keep Changes in Save. A load dresses Jason and Lucia in the outfits the game keeps for the save, so what
// Kerosene put on (or took off) was gone after a load: only Wear Their Look, Restore and Take Off Everything wrote it
// there (keepInSave). Every Kerosene change to them is now noted, and written there once it has settled (kSaveSettle
// after the last change, no job running, you as them, no switch, fade, mission or Wear Their Look); a save of the game's
// that comes first waits for it (the failsafe holds it while one is noted and asks for writeForSave).
// The write is watched (writeRounds): it makes the game fill the character in again from what it read before the
// write (wearlook.cpp's holdInRecord saw the same), so a piece put on a moment before could come off (in game,
// 2026-12-20: four jackets, each gone a second after the first build's plain write). What came off goes back on and
// it's written again. Written at the change and not only at a save: a save from the pause menu didn't come through
// the failsafe's hold (in game, 2026-12-20: the default look after the load). Every step also goes to
// Kerosene\keep_changes.log, which a restart doesn't empty. Lead numbering as the failsafe's: 1 Jason, 0 Lucia.
bool g_saveChanges = true;              // Wardrobe > Keep Changes in Save (Remember Options keeps it)
bool g_savePending[2] = {false, false}; // a Kerosene change to that lead not written for the save yet
double g_saveDue[2] = {0, 0};           // when it's written, if it has settled by then
bool g_saveForced[2] = {false, false};  // 0.15.5: written with Keep Changes in Save off too: a shop menu had the game keep them undressed
bool g_saveWriting = false;             // the write runs (a job): a save waits for it
int g_saveAgain[2] = {0, 0};            // 0.15.0: writes that an addon's clothes still on them stopped, in a row
bool g_saveLacks[2] = {false, false};   // 0.15.0: written without a piece of their own that didn't come back: again once it has
constexpr double kSaveSettle = 4.0;     // seconds after the last change
void beforeStoryChange(const char* what) {
    undo::playerDresses();              // 0.15.0: what addons put on them goes: your own choice comes first
    failsafe::beforeChange(what);       // the restore point, before the first change of the session (0.12.0)
    const int w = game::lead();
    if (w < 0 || w > 1 || !g_saveChanges) return;
    if (!g_savePending[w]) keepLog("%s changed (%s): kept for the save once it settles", w == 1 ? "Jason" : "Lucia", what);
    g_savePending[w] = true;
    g_saveDue[w] = util::now() + kSaveSettle;
}
void startSaveWrite(int w, const char* why);  // below, with keepInSave
bool shopUndressed(int w);                    // below: a Here menu has their clothes off
const char* g_saveWait[2] = {nullptr, nullptr};  // why the write waits, said once each time it changes
void saveChangesTick(double now) {
    for (int w = 0; w < 2; ++w) {
        if (fulltest::keeps(w)) continue;  // lab builds: what they wear now is the 64-piece test's
        if (g_saveLacks[w] && !undo::ownMissing()) {
            g_saveLacks[w] = false, g_savePending[w] = true, g_saveDue[w] = now + kSaveSettle;
            keepLog("%s's missing piece is back or replaced: their look is written once more", w == 1 ? "Jason" : "Lucia");
        }
        if (!g_savePending[w] || g_saveWriting || now < g_saveDue[w]) continue;
        const char* who = w == 1 ? "Jason" : "Lucia";
        if (!g_saveChanges && !g_saveForced[w]) { g_savePending[w] = false; continue; }
        if (weatherfix::missionNow() == 1 && g_saveForced[w]) { g_saveDue[w] = now + 1.0; continue; }  // it waits: what the game keeps is wrong
        if (weatherfix::missionNow() == 1) {
            g_savePending[w] = false;
            keepLog("%s's changes not kept for the save: a mission or activity is on", who);
            continue;
        }
        const Ped me = game::me();
        // 0.14.5 (Discord: dreads gone after washing the face): in a look whose kept outfits are Kerosene's (written by
        // wearlook.cpp's holdInRecord, its own head and body put back when it comes off), a change is written there too,
        // as wearlook's apply() does with your changes. Before, it waited for the look to come off, so the game dressed
        // them from the look as it first went on: a face washed brought the look's own hair and beard back.
        const char* wait = jobs::busy()                                         ? "an Aerosine job is running"
                         : shopUndressed(w)                                     ? "a Here menu has their clothes off"
                         : g_saveForced[w] && nativeWardrobe::hereBusy()        ? "a Here menu is open"
                         : wearlook::active() && !wearlook::recordHolds(me)     ? "a look from Wear Their Look is on"
                         : game::lead() != w                                    ? "another character is played"
                         : !game::exists(me) || game::basePed() != me           ? "you aren't them now (another model)"
                         : STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()            ? "a character switch"
                         : CAM::IS_SCREEN_FADED_OUT()                           ? "the screen is faded out"
                         : failsafe::health(me, w) == 0                         ? "their head or body isn't whole"
                                                                                : nullptr;
        if (wait) {
            if (wait != g_saveWait[w]) keepLog("%s's changes wait: %s", who, wait);
            g_saveWait[w] = wait;
            g_saveDue[w] = now + 1.0;
            continue;
        }
        g_saveWait[w] = nullptr;
        startSaveWrite(w, "settled");
    }
}
// 0.15.5 (#494 maqrashi): someone whose clothes and body are never changed (metaped::handsOff: a child, or an age that can't
// be told). metaped refuses each change by itself; this says why once, before anything is started.
bool leftAlone(const Ped& p, bool quiet = false) {
    std::string why;
    if (!metaped::handsOff(p, &why)) return false;
    util::log("wardrobe: %016llX is left as they are: %s", (unsigned long long)game::modelOf(p), why.c_str());
    if (!quiet) util::notify("%s", i18n::tr(why).c_str());
    return true;
}
int g_keepCount = 0;                    // removals in this minute (a game that keeps fighting back switches it off)
Ped g_keepPed;                          // whose body-known flag is cached
bool g_keepStory = false;
constexpr double kKeepEvery = 0.4;
constexpr int kKeepMaxPerMinute = 100;
void keepOff(const char* why) {
    if (!g_keep) return;
    g_keep = false;
    util::log("wardrobe: stay undressed off: %s", why);
    util::notify(i18n::tr("Stay Undressed off: %s").c_str(), i18n::tr(why).c_str());
    ui::refresh();
}
int g_storyKey = -1;  // the story character's body as the game's key builder takes it (reload(); -1 unknown)
int g_male = 1;                // whoMale() as of the last reload()
std::string g_cWhy;
const int kCatCount = int(sizeof(kCats) / sizeof(kCats[0]));
const int kItemCount = int(sizeof(kItems) / sizeof(kItems[0]));

const CatItem* catalog(uint32_t id) {
    // kItems is sorted by category then name; a linear scan of 6k entries is fast enough for menu building,
    // but lookups happen per owned item, so keep an index.
    static std::vector<std::pair<uint32_t, int>> idx;
    if (idx.empty()) {
        idx.reserve(size_t(kItemCount));
        for (int i = 0; i < kItemCount; ++i) idx.emplace_back(kItems[i].id, i);
        std::sort(idx.begin(), idx.end());
    }
    auto it = std::lower_bound(idx.begin(), idx.end(), std::make_pair(id, -1));
    return it != idx.end() && it->first == id ? &kItems[it->second] : nullptr;
}

// A category's name on a man's (Jason's) or a woman's (Lucia's) pages.
std::string catTitle(int c, bool male) {
    const char* d = male ? kCats[c].male : kCats[c].female;
    return i18n::name("category", d, d);
}
const int kExtraCount = int(sizeof(kExtras) / sizeof(kExtras[0]));
const int kThemeCount = int(sizeof(kThemes) / sizeof(kThemes[0]));
const int kThemeItemCount = int(sizeof(kThemeItems) / sizeof(kThemeItems[0]));
const int kKitAltCount = int(sizeof(kKitAlts) / sizeof(kKitAlts[0]));
// The other items an NPC kit piece (item, pack) can be put on by, best first (kKitAlts is sorted by item and pack).
std::vector<uint32_t> kitAlts(uint32_t item, uint32_t pack) {
    std::vector<uint32_t> v;
    const KitAlt* end = kKitAlts + kKitAltCount;
    const KitAlt* it = std::lower_bound(kKitAlts, end, KitAlt{item, pack, 0}, [](const KitAlt& a, const KitAlt& b) {
        return a.item != b.item ? a.item < b.item : a.pack < b.pack;
    });
    for (; it != end && it->item == item && it->pack == pack; ++it) if (it->alt) v.push_back(it->alt);
    return v;
}
// In game (0.12.0): the item an NPC kit piece actually went on by, when it wasn't its own (row item, pack -> item).
std::map<std::pair<uint32_t, uint32_t>, uint32_t> g_kitWorked;
const int kKitPinCount = int(sizeof(kKitPins) / sizeof(kKitPins[0]));
// The ped models whose kit defines `item`, best first (kKitPins is sorted by item).
std::vector<uint64_t> kitPins(uint32_t item) {
    std::vector<uint64_t> v;
    const KitPin* end = kKitPins + kKitPinCount;
    const KitPin* it = std::lower_bound(kKitPins, end, item, [](const KitPin& a, uint32_t b) { return a.item < b; });
    for (; it != end && it->item == item; ++it) if (it->model) v.push_back(it->model);
    return v;
}
std::string xlabel(const ExtraItem& x) {
    std::string n = kStr[x.name];
    if (x.variant && kStr[x.variant][0]) n += " (" + std::string(kStr[x.variant]) + ")";
    return n;
}
// An extra piece by item (and pack: a kit item can come in several; 0 the first one listed). 0.12.0: indexed, the NPC
// kit pieces made the list five times longer and the group pages look each of their pieces up.
const ExtraItem* extra(uint32_t item, uint32_t pack = 0) {
    static std::vector<std::pair<uint32_t, int>> idx;  // (item, row) of every piece but the phone cases, in list order per item
    if (idx.empty()) {
        for (int i = 0; i < kExtraCount; ++i)
            if (kExtras[i].kind != kExtraPhone) idx.emplace_back(kExtras[i].item, i);
        // an extra piece's other items (kKitAlts) find its row too (0.12.0: an outfit saves the item it went on by)
        std::map<std::pair<uint32_t, uint32_t>, int> rowOf;
        for (int i = 0; i < kExtraCount; ++i) if (kExtras[i].kind != kExtraPhone) rowOf.emplace(std::make_pair(kExtras[i].item, kExtras[i].pack), i);
        for (int i = 0; i < kKitAltCount; ++i) {
            auto r = rowOf.find({kKitAlts[i].item, kKitAlts[i].pack});
            if (r != rowOf.end() && kKitAlts[i].alt) idx.emplace_back(kKitAlts[i].alt, r->second + kExtraCount);  // + count: an alt
        }
        std::sort(idx.begin(), idx.end());
        idx.erase(std::unique(idx.begin(), idx.end(), [](const auto& a, const auto& b) { return a.first == b.first && a.second % kExtraCount == b.second % kExtraCount; }), idx.end());
    }
    const ExtraItem* first = nullptr;
    for (auto it = std::lower_bound(idx.begin(), idx.end(), std::make_pair(item, -1)); it != idx.end() && it->first == item; ++it) {
        const ExtraItem& x = kExtras[it->second % kExtraCount];
        if (!pack || x.pack == pack) return &x;
        if (!first) first = &x;
    }
    return pack ? nullptr : first;
}
// 0.14.1 (#317): the items one piece outside the catalog can be on a ped by: its row's own item and the others it is
// put on by (kKitAlts, and the one that showed this session, g_kitWorked). An outfit saved with Casual Shirt 1 by
// 2B2E3EBA got it back by its record's holder D0700983, and the 1:1 pass took that off as "not in the outfit", then
// couldn't put 2B2E3EBA on: the shirt was gone. A catalog piece is only itself.
std::vector<uint32_t> pieceItems(uint32_t item, uint32_t pack = 0) {
    std::vector<uint32_t> v{item};
    if (!item || catalog(item)) return v;
    const ExtraItem* x = extra(item, pack);
    if (!x && pack) x = extra(item);
    if (!x) return v;
    auto add = [&v](uint32_t a) { if (a && std::find(v.begin(), v.end(), a) == v.end()) v.push_back(a); };
    add(x->item);
    for (uint32_t a : kitAlts(x->item, x->pack)) add(a);
    const auto w = g_kitWorked.find({x->item, x->pack});
    if (w != g_kitWorked.end()) add(w->second);
    return v;
}
// Whether `on` (an item read off a ped) is the piece `want` (an item from an outfit), by any of its items.
bool samePiece(uint32_t want, uint32_t on, uint32_t pack = 0) {
    if (want == on) return true;
    if (!want || !on || catalog(want)) return false;
    const std::vector<uint32_t> v = pieceItems(want, pack);
    return std::find(v.begin(), v.end(), on) != v.end();
}
// How the game hands a piece out, for its description (catalog_shop / awards / unlocks, decoded for 0.11.0).
std::string flagNote(const CatItem& c) {
    std::string s;
    if (c.flags & kFlagNever) s += i18n::tr(" The game never unlocks it (probably cut).");
    else if (c.flags & kFlagLocked) s += i18n::tr(" Locked in the game until an award unlocks it.");
    if (c.flags & kFlagAward) s += i18n::tr(" Given by an award.");
    if (c.flags & kFlagUnsold) s += i18n::tr(" Not sold in any shop.");
    if (c.flags & kFlagStory) s += i18n::tr(" Part of a story outfit.");
    return s;
}
std::string label(const CatItem& c) {
    std::string n = kStr[c.name];
    if (n.empty()) n = util::fmt(std::string(kCats[c.cat].name) == "Outfits & Uniforms" ? "Outfit %08X" : "Item %08X", c.id);
    if (c.variant && kStr[c.variant][0]) n += " (" + std::string(kStr[c.variant]) + ")";
    return i18n::nameHash("wardrobe_item", c.id, n);
}

// 1 Jason, 0 Lucia, for the character the menu works on.
int whoMale() {
    if (g_who == 1) return 1;
    if (g_who == 2) return 0;
    // The story character whose ped you are (or were before a model change).
    const Ped base = game::basePed();
    for (uint32_t h : {kLucia, kJason}) {
        Ped sp = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(h));
        if (game::exists(sp) && sp == base) return h == kJason ? 1 : 0;
    }
    // Neither story ped is the one you are (a switch in progress, a ped the game swapped in): ask the ped which story
    // character it is, as the wardrobe read does, before falling back to the character the session started as. Lucia
    // played after a switch used to get Jason's wardrobe here (#76).
    if (game::exists(base)) {
        const uint32_t ch = uint32_t(vh::invoke<int>(0xE14D40F7F7B2B95Dull, base));  // VI_GET_PERSCHAR_CHARACTER_HASH
        if (ch == kLucia) return 0;
        if (ch == kJason) return 1;
        // That native mostly answers 0 for a live ped (bodyshape.cpp): the body you play then. Jason and Lucia are
        // the only story characters with a wardrobe, so a woman's body is Lucia's.
        return PED::IS_PED_MALE(base) ? 1 : 0;
    }
    return game::originalCharacter() == kLucia ? 0 : 1;
}
const char* whoName() { return whoMale() ? "Jason" : "Lucia"; }
std::string whoLabel() { return i18n::name("category", whoName(), whoName()); }

Ped storyPed() {
    Entity pc = PERSCHAR::VI_GET_PERSISTENT_CHARACTER(whoMale() ? kJason : kLucia);
    Ped p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc);
    return game::exists(p) ? p : game::basePed();
}

std::vector<std::pair<uint32_t, uint32_t>> g_ownedIdx;  // item id -> index in g_c.items, sorted (rebuilt by reload)

bool reload() {
    g_cWhy.clear();
    g_male = whoMale();
    g_cOk = load(storyPed(), &g_c, &g_cWhy, g_male);
    g_storyKey = game::exists(storyPed()) ? metaped::bodyGender(storyPed()) : -1;
    g_ownedIdx.clear();
    g_ownedIdx.reserve(g_c.items.size());
    for (size_t i = 0; i < g_c.items.size(); ++i) g_ownedIdx.emplace_back(g_c.items[i].item, uint32_t(i));
    std::sort(g_ownedIdx.begin(), g_ownedIdx.end());
    return g_cOk;
}

// The menus look up every catalog item here (6,311 of them): a binary search, not a scan of the wardrobe.
// Two copies of one piece (a wardrobe can hold them): the one being worn counts.
const Owned* owned(uint32_t id) {
    const Owned* first = nullptr;
    for (auto it = std::lower_bound(g_ownedIdx.begin(), g_ownedIdx.end(), std::make_pair(id, 0u)); it != g_ownedIdx.end() && it->first == id; ++it) {
        if (it->second >= g_c.items.size()) continue;
        const Owned* o = &g_c.items[it->second];
        if (o->worn) return o;
        if (!first) first = o;
    }
    return first;
}

const std::vector<char>* versions(int key);
// Whether a catalog piece is listed for the character (Both Genders off). #76 / #89: the catalog's own gender tag decides
// for every tagged piece (all clothing and most accessories carry one: men's 0xBA83522E, women's 0x207EC4AF; checked by
// name: every dress, skirt and bikini is women's, every beard and moustache men's). 0.10.0 asked the game's key builder
// instead for every piece, and it builds a key for the other body's pieces too, so Jason's lists showed Lucia's clothes
// and the other way round (picking one dressed him in hers). The key builder now only decides for untagged pieces
// (hair and brow colours, makeup, tattoos), which is what it was brought in for.
bool genderFits(const CatItem& c, bool male, int key) {
    if (c.gender) return (c.gender == 1) == male;
    if (const std::vector<char>* v = versions(key)) return (*v)[size_t(&c - kItems)] != 0;
    return true;
}
bool fits(const CatItem& c) { return g_allGenders || genderFits(c, g_male == 1, g_storyKey); }
// " (Men's)" / " (Women's)" after a piece's name while both genders are listed, so nobody has to guess whose it is (#76).
std::string genderTag(const CatItem& c, bool both) {
    if (!both || !c.gender) return "";
    return " " + i18n::tr(c.gender == 1 ? "(Men's)" : "(Women's)");
}

std::string wornIn(int cat) {
    std::string out;
    for (const Owned& o : g_c.items) {
        if (!o.worn || isBody(o.item)) continue;
        const CatItem* c = catalog(o.item);
        if (c && c->cat == cat) out += (out.empty() ? "" : ", ") + label(*c);
    }
    return out;
}

// Outfits: lists of worn item ids per character, in Kerosene\outfits.ini.
std::wstring outfitsPath() { return util::dataDir() + L"outfits.ini"; }
bool saveOutfits(const util::Ini& ini) {
    util::Ini clean;  // only jason_* / lucia_* / model.* keys (an early 0.4.0 build wrote its header without a newline)
    for (const auto& kv : ini.kv) {
        const std::string& k = kv.first;
        if ((k.rfind("jason_", 0) == 0 || k.rfind("lucia_", 0) == 0 || k.rfind("model.", 0) == 0 || k.rfind("slot.", 0) == 0 ||
             k.rfind("count.", 0) == 0 || k.rfind("option.", 0) == 0) &&
            k.find(' ') == std::string::npos && !kv.second.empty())
            clean.set(k, kv.second);
    }
    return clean.save(outfitsPath(), "# Aerosine saved outfits: jason_N / lucia_N: the item ids each story character wears (Wardrobe > Outfits);\n"
                                     "# slot.N = model|outfit: an outfit of any ped, with its model (0.10.0; see docs/DEVELOPING.md);\n"
                                     "# =item:category[:key] every piece worn when it was saved (0.11.0, put back 1:1); count.* how many slots\n"
                                     "# only:clothes: saved with Clothes Only (clothing and accessories only); option.clothes_only: that switch\n");
}

// ---- Clothes Only (Syarx) --------------------------------------------------------------------------------------------
// Why an outfit brought back more than clothes: its 1:1 list (0.11.0, everyPiece) is every piece of the look, so hair,
// hair and brow colours, makeup, nails, tattoos, the body's layers and the body itself (basetops / basebottoms and the
// head: the pieces the game builds for the character's body, its weight and build) were saved with it, and wearing the
// outfit put each of them back as it was then (exactly() puts a body piece with a key back by that key), over a newer
// haircut, makeup or body. Body Shape's sliders (bodyshape.ini) are no pieces; what changed there was the body under them.
// With Clothes Only on, Save Current As keeps clothing and accessories only, and marks the outfit (only:clothes). An
// outfit so marked, and any outfit while the switch is on (older ones too), changes only clothing and accessories when
// it's worn: what else the character wears now is added to the list it's put back to, so it stays as it is.
constexpr const char* kClothesMark = "only:clothes";  // not a hex number: earlier builds read it as nothing and skip it
bool clothesOnly() {
    if (!g_clothesOnlyRead) {
        util::Ini ini;
        ini.load(outfitsPath());
        g_clothesOnly = ini.geti("option.clothes_only", 0) != 0;
        g_clothesOnlyRead = true;
    }
    return g_clothesOnly;
}
void clothesOnlyChanged() {
    util::Ini ini;
    const bool read = ini.load(outfitsPath()) || !util::fileExists(outfitsPath());  // there but unreadable: never written over
    ini.seti("option.clothes_only", g_clothesOnly ? 1 : 0);
    g_clothesOnlyRead = true;
    if (read && saveOutfits(ini)) return;
    g_clothesOnly = !g_clothesOnly;  // not kept, so not switched: the next start would have it back as it was
    util::notify("Couldn't write outfits.ini");
}
// Whether a piece is clothing or an accessory (what Clothes Only keeps): a catalog piece by its catalog group (jewellery
// from Piercings & Earrings too), an Extra Pieces one by its category, any other by its MetaPed category (cat 0: not
// known, kept). Hair, colours, makeup, nails, tattoos, grills, chest hair, the body and its layers are not.
bool clothingItem(uint32_t item, uint32_t cat = 0) {
    auto group = [](int c) { return c >= 0 && c < int(sizeof(kCats) / sizeof(kCats[0])) &&
                                    (kCats[c].group == 0 || std::string(kCats[c].name) == "Piercings & Earrings"); };
    if (const CatItem* c = catalog(item)) return group(c->cat);
    if (cat) return metaped::listable(cat) && !metaped::hair(cat);  // clothing that covers the body, or an accessory
    if (const ExtraItem* x = extra(item)) return x->cat < 0 || group(x->cat);
    return true;
}
bool clothesMarked(const std::string& list) {
    for (const std::string& t : util::split(list, ','))
        if (util::trim(t) == kClothesMark) return true;
    return false;
}
std::vector<metaped::Worn> clothesOf(const std::vector<metaped::Worn>& v) {
    std::vector<metaped::Worn> out;
    for (const metaped::Worn& x : v)
        if (clothingItem(x.item, x.cat)) out.push_back(x);
    return out;
}
// The 1:1 list an outfit worn clothes-only is put back to: its clothing, and everything else the ped wears now.
std::vector<metaped::Worn> clothesOver(const std::vector<metaped::Worn>& outfit, const std::vector<metaped::Worn>& now) {
    std::vector<metaped::Worn> out = clothesOf(outfit);
    for (const metaped::Worn& x : now)
        if (!clothingItem(x.item, x.cat) && std::none_of(out.begin(), out.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) out.push_back(x);
    return out;
}
// Whether a piece an outfit lists by its item alone is clothing. By the category the outfit's 1:1 list has for it; without
// one, a piece in neither the catalog nor Extra Pieces could be anything (a hairstyle too), so it only counts in an
// outfit saved clothes-only, which was cut down by category when it was saved.
bool outfitClothing(uint32_t item, const std::vector<metaped::Worn>& exact, bool marked) {
    for (const metaped::Worn& x : exact)
        if (x.item == item && x.cat) return clothingItem(item, x.cat);
    return catalog(item) || extra(item) ? clothingItem(item) : marked;
}
// The Clothes Only row (the Outfits pages, Saved NPCs): one switch for every list, kept in outfits.ini.
void addClothesOnlyRow(ui::Menu& m) {
    clothesOnly();
    m.toggle("Clothes Only", &g_clothesOnly, "On: saving an outfit keeps only clothes and accessories, and wearing a saved outfit changes only "
                                             "those. Hair, makeup, tattoos, body layers and the body stay as they are.",
             [] { clothesOnlyChanged(); ui::refresh(); })
        .noSave()
        .markNew("0.15.0");
}
void clearStoryOutfit();
uint32_t charHash();
enum class Look { Failed, Live, Respawned, Saved, NotHere };
Look finishLook(bool keepStory, const std::vector<uint32_t>& wentOn, const std::vector<uint32_t>& cameOff);
std::string g_lookWhy;  // why the last change couldn't be shown
double g_dressAt = 0;   // when finishLook last asked the game to build the look (#75: it lands later)
// A story outfit: the wardrobe items worn, as hex ids, and (0.10.0) "live:ID" for each piece Kerosene put on the live
// look because the game wouldn't add it to the wardrobe. Without those a saved outfit lost every such piece.
std::vector<std::pair<uint32_t, uint32_t>> storyLivePieces();       // {item, category} Kerosene put on the live look
void storyLiveWear(uint32_t id, std::string name);                  // worker fiber
// 0.11.0: Jason or Lucia dressed in a whole list of pieces in one build of the game's own (see composeStory below).
struct Piece { uint32_t item, cat; metaped::PieceKey key; bool keyed; };
std::vector<Piece> piecesOn(const Ped& p, std::string* why = nullptr);
std::vector<uint32_t>& addedOn(const Ped& p);  // Kerosene's live pieces on p
uint32_t packOn(const Ped& p, uint32_t item);  // 0.14.1 (#317): the pack Kerosene put that piece outside the catalog on p in (0 unknown)
// 0.14.1 (#317): an outfit's packs for its pieces outside the catalog (item -> pack), from its live:ITEM:PACK tokens
using PackMap = std::map<uint32_t, uint32_t>;
inline uint32_t packIn(const PackMap* m, uint32_t item) {
    if (!m) return 0;
    const auto it = m->find(item);
    return it == m->end() ? 0 : it->second;
}
// 0.13.1 Wearing Now: what a ped has on that the list can't take off (a category Kerosene has no name for), and how many
// body parts it has (the person: never listed). Both pages show these, so nothing the ped wears is missing from them.
std::vector<Piece> piecesUnlisted(const Ped& p, int* bodyParts);
struct WearRow { uint32_t item, cat; int kind; };  // kind: 0 in the wardrobe, 1 put on by Kerosene, 2 on them (their own, a look's), 3 not removable
std::vector<WearRow> storyWearing(const Ped& sp, int* bodyParts);
struct Composed { bool built = false; double seconds = 0; std::vector<uint32_t> taken, byHand, missing, skipped, noRoom; };  // noRoom: of the missing, those the build was too full for
Composed composeStory(const Ped& sp, const std::vector<uint32_t>& items, const std::vector<uint32_t>& live, bool outfit = false, const PackMap* packs = nullptr, uint32_t picked = 0,
                      const metaped::Styles& styles = {});
// 0.15.5 (#551): a whole look is built with no more than the game can hold on one ped (look_room.h)
std::vector<uint32_t> spareOf(const std::vector<uint32_t>& list, const std::vector<uint32_t>& keep);  // what may be left out of it, first one first
void wearLeft(const Ped& p, const std::vector<uint32_t>& left, double builtAt);                      // and is put on by hand once it's on
bool noPlaceFor(const Ped& p, uint32_t id);  // p has no room for one more, and a new piece `id` takes no other's place
bool takeOffPed(const Ped p, const std::string who, const uint32_t item, const uint32_t cat, const std::string name, bool quiet = false);
bool wearOnPed(const Ped p, const std::string who, const uint32_t id, const std::string name, bool quiet = false, uint32_t pack = 0);
bool isFacialHair(uint32_t id);  // 0.14.5: a barber's item: its pieces go on, not itself (beardOn)
bool isBeardCat(uint32_t cat);   // beard, mustache, chin, chops or stubble
bool beardOn(const Ped& p, const std::string& who, uint32_t id, const std::string& name, bool quiet);
uint32_t beardItemOn(const Ped& p);
// Costume sets (0.12.1, defined with the outfits of any ped below).
bool dressCostume(const Ped& p, const std::string& who, uint32_t id, const ExtraItem* xi);
void costumeOff(const Ped& p, const std::string& who, uint32_t item);
void forgetCostume(const Ped& p);
std::set<uint32_t> g_giveRefused;  // asked once per session: the give wait is 2 s
// 0.12.1: every item Kerosene asked the game to give this session. A give the wardrobe refuses can leave that item as the
// character's outfit override (in game, ViceHook.log 2026-12-14: "override 1DB87671 cleared" after the Buzz Cut was given,
// "override 8C8642BF" after the gloves), and the first override cleared was kept as "the story outfit": Restore Story
// Outfit then dressed the character in the gloves.
std::set<uint32_t> g_given;
bool g_bakeHold = false;  // 0.13.1: a batch of changes to a look from Wear Their Look: one build of the look at the end, not one per piece
// #75: the outfit's live-look pieces on the story character, checked after the wardrobe's build has landed (dressStoryLive).
struct LiveResult { int put = 0, off = 0, rounds = 0; std::vector<uint32_t> missing; };
LiveResult dressStoryLive(const Ped& p, const std::vector<uint32_t>& live, const std::string& who, double builtAt, const PackMap* packs = nullptr);
int keepWorn(const Ped& p, const std::vector<metaped::Worn>& was, const std::function<bool(const metaped::Worn&)>& changed, double builtAt, bool alsoMine = false);
bool wardrobeShows(const Ped& p, std::string* detail);
bool alive(const Ped& p);
uint32_t storyOutfit();
bool lookOnPed(const Ped p, const std::string who, const int index, const bool quiet);
int lastLook(const Ped& p);
void lookReplaced(const Ped& p);  // the wardrobe's build took the place of a Character Look Kerosene put on (#40)
bool lookShowing(const Ped& p, int index);  // that look is the one Kerosene put on, and its pieces are on p now (#40)
std::vector<uint32_t> shownLookItems(const Ped& p);  // the pieces of the Character Look Kerosene put on p, while it shows (#40)
Ped persPed();                     // the story character's own ped (no fallback to you)
void phoneCase(uint32_t id, std::string name);  // Extra Pieces > Phone Cases (0.11.0)
bool wearingLook();  // Wear Their Look is on for the character you are: says so (a wardrobe change would be undone)
bool ensureOwned(uint32_t id);  // worker fiber
// The 1:1 list (0.11.0, defined with the outfits of any ped below).
bool exactToken(const std::string& e, std::vector<metaped::Worn>* out);
std::vector<metaped::Worn> everyPiece(const Ped& p, bool* ok = nullptr);  // ok: whether they could be read
std::string exactTokens(const std::vector<metaped::Worn>& v);
bool exactly(const Ped& p, const std::vector<metaped::Worn>& want, const std::string& who, std::vector<metaped::Worn>* left, const PackMap* packs = nullptr, bool face = false);
// 0.14.1 (#317): whether item `on`, read off p, is the outfit's piece `want`: the same piece by any of its items, and
// in the outfit's pack (style) when both are known.
bool wornAs(const Ped& p, uint32_t on, const metaped::Worn& want, const PackMap* packs);
// 0.15.5 (#546 Kaidan-29): how a piece is worn (tucked, untucked, rolled, a hood up...) is the upper half of its key, and the
// 1:1 list has always held it. Jason's and Lucia's own pieces have no key, only that (in game, 2026-12-29: a hoodie saved with
// its hood up came back with it down), so it's kept by itself for them. 0: not known (an outfit of theirs saved before 0.15.5).
using metaped::styleOf;
using metaped::Styles;
// The styles that don't hang on what else is worn, unlike a tucked shirt or boots under the trousers: a hood up or down, a cap
// backwards, glasses pushed up. Those stay as they are whatever is changed.
inline bool ownStyle(uint32_t s) { return s == 0xA03CDD16u || s == 0x9ED83011u || s == 0x32CEDAF3u || s == 0xEBFD59B5u; }
Styles stylesOf(const std::vector<metaped::Worn>& worn, bool all, bool hairToo = false);  // for a build: how those pieces are worn (all: not only ownStyle)
bool otherStyle(const metaped::Worn& saved, const metaped::Worn& on);  // on is the saved piece, worn another way
void restyleKept(const Ped& p, const std::vector<metaped::Worn>& was, const std::function<bool(const metaped::Worn&)>& changed, double builtAt);
bool g_ownBack = false;  // 0.15.5: a lead's own clothes go back on after a shop menu (shopDressed): not a change to the look they have chosen
bool layerKeptOff(const Ped& p, uint32_t item);  // Body Layers (0.12.1): a layer taken off and kept off on p's body
bool storyHasExact(const std::string& list) { return list.rfind("=", 0) == 0 || list.find(",=") != std::string::npos; }
// A story outfit slot's value: empty, clothes only (Clothes Only), saved 1:1, or saved (before 0.11.0).
std::string storyValue(const std::string& list) {
    return i18n::tr(list.empty() ? "empty" : clothesMarked(list) ? "clothes only" : storyHasExact(list) ? "saved 1:1" : "saved");
}
// clothes (Clothes Only): the wardrobe's clothing and accessories only, and Kerosene's live pieces of those.
std::string wornList(bool clothes = false) {
    std::string s;
    for (const Owned& o : g_c.items)
        if (o.worn && (!clothes || (!isBody(o.item) && clothingItem(o.item)))) s += util::fmt("%s%08X", s.empty() ? "" : ",", o.item);
    // 0.14.1 (#317): a piece outside the catalog with the pack it went on in (live:ITEM:PACK). The game's record holds no
    // key for most of them, so only Kerosene knows the pack: without it the outfit put the item back in the first pack
    // listed (Swimming Underwear 1 style 5 came back as style 1). Older builds read live:ITEM and ignore the rest.
    const Ped lp = storyPed();
    for (const auto& [item, cat] : storyLivePieces()) {
        if (clothes && !clothingItem(item, cat)) continue;
        const uint32_t pack = catalog(item) ? 0 : packOn(lp, item);
        s += util::fmt("%slive:%08X", s.empty() ? "" : ",", item) + (pack ? util::fmt(":%08X", pack) : std::string());
    }
    // #40: a Character Look Kerosene put on (and no wardrobe change since) is part of what the character wears.
    const Ped sp = persPed();
    if (game::exists(sp) && lookShowing(sp, lastLook(sp))) s += util::fmt("%slook:%d", s.empty() ? "" : ",", lastLook(sp));
    return s;
}
// A story character's outfit as saved (0.11.0): the wardrobe items and live pieces (wornList, so the game's own dressing
// keeps it), the character's look from Wear Their Look when one is on (wear:<model>:<look>), and every piece on them now,
// body, hair, makeup and tattoos included (=item:category:key): what the outfit is put back to, 1:1.
// clothes (Clothes Only): clothing and accessories only, marked only:clothes; a look (look:, wear:) is still kept, as
// it's how those clothes come back.
std::string storySaveList(bool clothes = false) {
    std::string s = wornList(clothes);
    if (wearlook::active() && wearlook::model())
        s += util::fmt("%swear:%016llX:%d", s.empty() ? "" : ",", (unsigned long long)wearlook::model(), wearlook::look());
    const Ped sp = persPed();
    if (game::exists(sp)) s += exactTokens(clothes ? clothesOf(everyPiece(sp)) : everyPiece(sp));
    if (clothes) s += std::string(",") + kClothesMark;
    if (!s.empty() && s[0] == ',') s.erase(0, 1);
    return s;
}
std::string itemName(uint32_t id) {
    const CatItem* c = catalog(id);
    if (!c)
        if (const ExtraItem* x = extra(id)) return xlabel(*x);
    return c ? label(*c) : util::fmt("Item %08X", id);
}
// Worker fiber: dress the story character in a saved list, 1:1: what the outfit doesn't have off (in the wardrobe and on
// the live look), what it has on. A piece the wardrobe no longer holds is added again; one the game won't add goes on the
// live look, as when it's picked in a category.
// Outfit presses (0.11.0): only the newest one is put on. A press while another outfit is still going on used to queue
// behind it, so several presses put on each outfit in turn, seconds apart ("it applies something else, or takes a while").
int g_outfitPress = 0;
// whole: the whole look put back whatever Clothes Only says (Original Outfit, Put Clothes Back: a way back, not an outfit)
bool g_outfitRefused = false;  // wearOutfit changed nothing: what they wore couldn't be read (Clothes Only)
void wearOutfit(const std::string& list, const std::string& what, int press, bool whole = false);
void forgetDressing(const std::string& who);
struct KeptDressing { std::vector<metaped::Worn> off, set; std::string undressed; };  // what forgetDressing drops
KeptDressing keptDressing(const std::string& who);
void keepDressing(const std::string& who, const KeptDressing& k);
// Clothes Only on a lead in a look from Wear Their Look: the look stays on, and only the outfit's clothing (saved) goes on
// over it, piece by piece, kept with the look like the Wardrobe's own changes to it. now: what p wears, read before.
void clothesOverLook(const Ped& p, const std::vector<metaped::Worn>& saved, const std::vector<metaped::Worn>& now, const std::string& who,
                     const std::string& what, const PackMap* packs = nullptr) {
    if (leftAlone(p)) { g_outfitRefused = true; return; }
    util::log("wardrobe: %s into %s: clothes only, over the look from Wear Their Look", who.c_str(), what.c_str());
    std::vector<metaped::Worn> differ;
    const bool same = exactly(p, clothesOver(saved, now), who, &differ, packs);
    for (const metaped::Worn& x : everyPiece(p))  // exactly() keeps a piece with the look by its category, which an older outfit doesn't have
        if (std::any_of(saved.begin(), saved.end(), [&x](const metaped::Worn& y) { return !y.cat && y.item == x.item; })) wearlook::pieceOn(p, x);
    if (p == game::me()) wearlook::chose(p);
    if (same) util::notify(i18n::tr("%s: %s, exactly as saved").c_str(), who.c_str(), what.c_str());
    else util::notify(i18n::tr("%s: %s, except %d piece%s the game wouldn't change (ViceHook.log)").c_str(), who.c_str(), what.c_str(),
                      int(differ.size()), i18n::plural(differ.size()));
    ui::refresh();
}
void applyList(const std::string& list, std::string what, bool whole = false) {
    beforeStoryChange("an outfit");  // 0.12.0: the restore point, before the first change of the session
    keepOff("you changed into an outfit");
    const std::string who = whoName();
    const KeptDressing kept = keptDressing(who);
    forgetDressing(who);  // 0.14.0 (#83): dressed again, so nothing is kept from Take Off Everything or Wearing Now
    const int press = ++g_outfitPress;
    util::toast(i18n::tr("Changing into %s...").c_str(), what.c_str());
    jobs::post(util::fmt("Changing into %s", what.c_str()).c_str(), [list, what, press, whole, who, kept] {
        g_outfitRefused = false;
        wearOutfit(list, what, press, whole);
        if (g_outfitRefused) keepDressing(who, kept);  // nothing changed: Put Clothes Back still has what it had
    });
}
// Worker fiber: the outfit job (applyList's, and Put Clothes Back's after Take Off Everything, 0.14.0). press: skipped
// when another outfit was picked after it.
void wearOutfit(const std::string& list, const std::string& what, int press, bool whole) {
    if (press != g_outfitPress) return util::log("wardrobe: %s skipped: another outfit was picked after it", what.c_str());
    const double jobStart = util::now();
    // 0.11.0: a look from Wear Their Look comes off first, unless the outfit was saved in a look (wear:): then the
    // outfit's own look replaces it, with no fresh build.
    const bool hasLook = list.rfind("wear:", 0) == 0 || list.find(",wear:") != std::string::npos;
    // Clothes Only: an outfit saved with it, or any outfit while it's on, changes clothing and accessories only. What else
    // the character wears is read before anything changes; when it can't be, nothing is changed (it would come off).
    const bool marked = clothesMarked(list), clothes = marked || (!whole && clothesOnly());
    const Ped wasPed = persPed();
    const bool haveWas = clothes && alive(wasPed);
    std::vector<metaped::Worn> wasOn;
    if (haveWas) {
        bool ok = false;
        wasOn = everyPiece(wasPed, &ok);
        if (!ok) {
            util::log("wardrobe: %s not worn: clothes only, and what %s wears couldn't be read", what.c_str(), whoName());
            g_outfitRefused = true;
            return util::notify("Wardrobe unavailable");
        }
    }
    const bool overLook = haveWas && wearlook::active() && !hasLook && list.rfind("look:", 0) != 0 && list.find(",look:") == std::string::npos;
    // 0.15.5 (#494): a look that's never changed comes off first, for an outfit with a look of its own too
    if (wearlook::active() && !overLook && (!hasLook || metaped::handsOff(wasPed))) wearlook::takeOff(nullptr, true);
    if (!reload()) return util::notify("Wardrobe unavailable: %s", i18n::tr(g_cWhy).c_str());
    int n = 0, lookIdx = -1;  // lookIdx (#40): the Character Look the outfit was saved in
    std::vector<uint32_t> want, live, wentOn, cameOff;
    std::vector<metaped::Worn> exact;  // 0.11.0: every piece it had, put back 1:1 at the end
    PackMap packs;                     // 0.14.1 (#317): the packs its pieces outside the catalog went on in (live:ITEM:PACK)
    uint64_t wearModel = 0;
    int wearIdx = 0;
    for (const std::string& raw : util::split(list, ',')) {
        const std::string h = util::trim(raw);
        if (h == kClothesMark) continue;
        if (exactToken(h, &exact)) continue;
        if (h.rfind("wear:", 0) == 0) {
            const std::vector<std::string> f = util::split(h.substr(5), ':');
            if (!f.empty()) wearModel = strtoull(f[0].c_str(), nullptr, 16);
            if (f.size() > 1) wearIdx = atoi(f[1].c_str());
            continue;
        }
        if (h.rfind("live:", 0) == 0) {
            char* end = nullptr;
            if (uint32_t id = uint32_t(strtoul(h.c_str() + 5, &end, 16))) {
                live.push_back(id);
                if (end && *end == ':')
                    if (const uint32_t pack = uint32_t(strtoul(end + 1, nullptr, 16)); pack && !catalog(id)) packs[id] = pack;
            }
        } else if (h.rfind("look:", 0) == 0) {
            lookIdx = atoi(h.c_str() + 5);
        } else if (uint32_t id = uint32_t(strtoul(h.c_str(), nullptr, 16))) {
            want.push_back(id);
        }
    }
    if (clothes) {
        // Clothes Only: the outfit's clothing, and what else the character wears now as it is (the wardrobe's hair and
        // makeup stay worn and in the build, Kerosene's live pieces of those stay on)
        auto notClothing = [](uint32_t id) { return !isBody(id) && !clothingItem(id); };
        auto notTheirs = [&](uint32_t id) { return !isBody(id) && !outfitClothing(id, exact, marked); };
        want.erase(std::remove_if(want.begin(), want.end(), notTheirs), want.end());
        live.erase(std::remove_if(live.begin(), live.end(), notTheirs), live.end());
        if (overLook) {
            std::vector<metaped::Worn> saved = clothesOf(exact);
            if (exact.empty())  // before 0.11.0: by item alone
                for (const std::vector<uint32_t>* v : {&want, &live})
                    for (uint32_t id : *v)
                        if (!isBody(id)) { metaped::Worn w; w.item = id; saved.push_back(w); }
            return clothesOverLook(wasPed, saved, wasOn, whoLabel(), what, &packs);
        }
        for (const Owned& o : g_c.items)
            if (o.worn && notClothing(o.item) && catalog(o.item) && std::find(want.begin(), want.end(), o.item) == want.end()) want.push_back(o.item);
        for (const auto& [item, cat] : storyLivePieces())
            if (!clothingItem(item, cat) && std::find(live.begin(), live.end(), item) == live.end()) live.push_back(item);
    }
    // A piece the wardrobe doesn't hold yet: asked for once (2 s) only when the outfit can't go on in one build; with
    // one build (0.11.0) it goes on as a live piece straight away, the way it went on when it was first worn.
    const bool oneBuild = lookIdx < 0 && !wearModel && metaped::canDress(nullptr);
    for (uint32_t id : want) {
        if (isBody(id) || owned(id) || !catalog(id)) continue;
        if (oneBuild || g_giveRefused.count(id) || !ensureOwned(id)) {
            if (!oneBuild) g_giveRefused.insert(id);
            live.push_back(id);
        }
    }
    reload();
    auto in = [](const std::vector<uint32_t>& v, uint32_t id) { return std::find(v.begin(), v.end(), id) != v.end(); };
    // Take off what the outfit doesn't have (a hat, glasses...), then put on what it does.
    const std::vector<Owned> before = g_c.items;
    for (const Owned& o : before) {
        if (!o.worn || isBody(o.item) || in(want, o.item) || !catalog(o.item)) continue;
        const uint64_t g[2] = {o.guid[0], o.guid[1]};
        equip(g_c.inv, g, false);
        cameOff.push_back(o.item);
        ++n;
        WAIT(0);
    }
    for (uint32_t id : want) {
        const Owned* o = owned(id);
        if (!o || o->worn || isBody(id)) continue;
        const uint64_t g[2] = {o->guid[0], o->guid[1]};
        equip(g_c.inv, g, true);
        wentOn.push_back(id);
        ++n;
        WAIT(0);
    }
    // #75: the wardrobe's build gives the game the wardrobe's pieces only, so every build drops the live-look pieces.
    // When the wardrobe already matches the outfit and the character shows it, there's nothing to build: no build,
    // nothing dropped, and pressing the same outfit again is a no-op instead of a gamble.
    const Ped sp = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(charHash()));
    // 0.12.1: a body layer kept off in Body Layers isn't part of the outfit: not built, not put back 1:1, and not a
    // difference that makes "already in it" build again
    exact.erase(std::remove_if(exact.begin(), exact.end(), [&sp](const metaped::Worn& x) { return layerKeptOff(sp, x.item); }), exact.end());
    // Clothes Only: the outfit's clothing, and every other piece on the character now (hair, makeup, the body...)
    if (haveWas && !exact.empty() && alive(sp)) {
        exact = clothesOver(exact, wasOn);
        util::log("wardrobe: %s into %s: clothes only (%s)", whoName(), what.c_str(), marked ? "saved so" : "Clothes Only is on");
    }
    // 0.11.0: the whole outfit in one build of the game's (composeStory): the wardrobe's pieces, the ones it won't
    // hold, and every catalog piece of the 1:1 list (hair, colours, makeup). Already wearing it exactly: nothing to do.
    if (lookIdx < 0 && !wearModel && alive(sp) && metaped::canDress(nullptr)) {
        if (!exact.empty() && wentOn.empty() && cameOff.empty()) {
            std::vector<metaped::Worn> now = everyPiece(sp), diff;
            // 0.14.1 (#317): a piece on by another of its items is the same piece; in another pack (style) it isn't
            for (const metaped::Worn& x : exact)
                if (std::none_of(now.begin(), now.end(), [&](const metaped::Worn& y) { return wornAs(sp, y.item, x, &packs); })) diff.push_back(x);
            for (const metaped::Worn& x : now)
                if (std::none_of(exact.begin(), exact.end(), [&](const metaped::Worn& y) { return wornAs(sp, x.item, y, &packs); })) diff.push_back(x);
            if (diff.empty()) {
                if (std::any_of(exact.begin(), exact.end(), [&now](const metaped::Worn& x) {  // 0.15.5 (#546): but not worn that way
                        return std::any_of(now.begin(), now.end(), [&x](const metaped::Worn& y) { return otherStyle(x, y); }); })) {
                    std::vector<metaped::Worn> left;
                    restyle(sp, whoLabel(), exact, &left);
                    if (left.empty()) {
                        if (sp == game::me()) wearlook::chose(sp);
                        util::notify(i18n::tr("%s: %s, exactly as saved").c_str(), whoLabel().c_str(), what.c_str());
                        return ui::refresh();
                    }
                    util::log("wardrobe: %s: %zu piece%s not worn as saved by hand: the whole outfit in one build", whoName(), left.size(), left.size() == 1 ? "" : "s");
                } else {
                    util::notify(i18n::tr("%s is already in %s").c_str(), whoLabel().c_str(), what.c_str());
                    return ui::refresh();
                }
            }
        }
        // With its 1:1 list the build is that list (what was on them when it was saved); a wardrobe flag left on for a
        // piece that wasn't showing then would put it on, only for the 1:1 pass to take it off again.
        std::vector<uint32_t> items;
        if (!exact.empty()) {
            for (const metaped::Worn& x : exact)
                if (!metaped::bodyPart(x.cat)) {
                    items.push_back(x.item);
                    if (catalog(x.item) && !owned(x.item) && std::find(live.begin(), live.end(), x.item) == live.end()) live.push_back(x.item);
                }
        } else {
            items = want;
            for (uint32_t id : live) items.push_back(id);
        }
        // 0.12.1: a live piece outside the catalog goes on by hand after the build (composeStory), unless the 1:1 list
        // holds its key: then exactly() puts it on by that key below, as before (an Extra Pieces kit piece, whose
        // pack only the saved key knows).
        std::vector<uint32_t> byBuild;
        for (uint32_t id : live)
            if (catalog(id) || std::none_of(exact.begin(), exact.end(), [id](const metaped::Worn& x) { return x.item == id && x.keyAt >= 0; }))
                byBuild.push_back(id);
        const Composed c = composeStory(sp, items, byBuild, true, &packs, 0, stylesOf(exact, true, !marked && !haveWas));
        if (c.built) {
            std::vector<metaped::Worn> differ;
            const bool same = exact.empty() || exactly(sp, exact, whoLabel(), &differ, &packs, true);
            // 0.12.1: Kerosene's live pieces are the outfit's live ones that are on now (after the 1:1 pass too), so a
            // later change keeps them and Save Current As saves them as live: again
            if (alive(sp)) {
                std::vector<uint32_t> nowOn;
                for (const Piece& q : piecesOn(sp)) nowOn.push_back(q.item);
                std::vector<uint32_t>& mine = addedOn(sp);
                for (uint32_t id : live)
                    for (uint32_t on : nowOn)  // 0.14.1 (#317): by any of its items (the one it went on by)
                        if (samePiece(id, on, packIn(&packs, id)) && std::find(mine.begin(), mine.end(), on) == mine.end()) mine.push_back(on);
            }
            if (sp == game::me()) wearlook::chose(sp);  // the guard never takes these off as a look's
            // With a 1:1 list, what still differs after it is the answer (a piece the build left out may have gone on
            // in the 1:1 pass); without one, the pieces the build and the hands didn't get on.
            const size_t left = exact.empty() ? c.missing.size() : differ.size();
            util::log("wardrobe: %s into %s: %zu off, %zu on in the wardrobe; one build, %.1f s in all%s", whoName(), what.c_str(), cameOff.size(),
                      wentOn.size(), util::now() - jobStart, left ? util::fmt(", %zu piece%s not as saved", left, left == 1 ? "" : "s").c_str() : "");
            if (same && !left) util::notify(i18n::tr("%s: %s, exactly as saved").c_str(), whoLabel().c_str(), what.c_str());
            else if (left)
                util::notify(i18n::tr("%s: %s, except %d piece%s the game wouldn't change (ViceHook.log)").c_str(), whoLabel().c_str(), what.c_str(),
                             int(left), i18n::plural(left));
            else util::notify("%s: %s", whoLabel().c_str(), what.c_str());
            return ui::refresh();
        }
    }
    std::string shownWhy;
    const bool skipBuild = lookIdx < 0 && wentOn.empty() && cameOff.empty() && !g_keep && alive(sp) && lastLook(sp) < 0 &&
                           wardrobeShows(sp, &shownWhy);
    g_dressAt = 0;
    Look look = Look::Live;
    double builtAt = 0;  // when the game was last asked to dress the character (0: it wasn't)
    if (lookIdx >= 0) {
        // #40: an outfit saved in a Character Look: the look is the clothes (the wardrobe flags above are kept for
        // the next wardrobe change), then the live pieces go on over it. Already in it: nothing to put on again.
        // Not in the world: the wardrobe keeps its flags, but a look only exists on a ped, so it can't wait.
        if (!alive(sp)) look = Look::Failed, g_lookWhy = util::fmt(i18n::tr("%s isn't here to put the look on").c_str(), whoLabel().c_str());
        else if (!lookShowing(sp, lookIdx) || !wentOn.empty() || !cameOff.empty()) {
            clearStoryOutfit();
            if (lookOnPed(sp, whoLabel(), lookIdx, true)) builtAt = util::now(), ++n;
            else look = Look::Failed, g_lookWhy = util::fmt(i18n::tr("look %d didn't go on").c_str(), lookIdx);
        }
    } else if (!skipBuild) {
        look = finishLook(false, wentOn, cameOff);
        builtAt = look == Look::Respawned ? util::now() : g_dressAt;
    }
    const Ped spNow = look == Look::Respawned ? persPed() : sp;  // a respawn makes a new ped
    // The live look: Kerosene's pieces the outfit doesn't have off, the outfit's own on, and checked (#75): the
    // build lands asynchronously, so a piece read as "on" before it landed was dropped by it afterwards, and the old
    // count ("0 on the live look") read like success when nothing had been put back.
    LiveResult lr;
    const bool liveStep = (look == Look::Live || look == Look::Respawned) && alive(spNow);
    if (liveStep) {
        lr = dressStoryLive(spNow, live, whoLabel(), builtAt, &packs);
        n += lr.put + lr.off;
    }
    std::string missingList;
    for (uint32_t id : lr.missing) missingList += (missingList.empty() ? "" : ", ") + itemName(id);
    if (liveStep)
        util::log("wardrobe: %s into %s: %zu off, %zu on in the wardrobe%s; live look: %zu of %zu on (%d put on, %d taken off, %d round%s)%s%s",
                  whoName(), what.c_str(), cameOff.size(), wentOn.size(), skipBuild ? " (already showing: no build)" : "",
                  live.size() - lr.missing.size(), live.size(), lr.put, lr.off, lr.rounds, lr.rounds == 1 ? "" : "s",
                  lr.missing.empty() ? "" : ", MISSING: ", missingList.c_str());
    else
        util::log("wardrobe: %s into %s: %zu off, %zu on in the wardrobe; live look not checked (%zu piece%s): the character wasn't dressed",
                  whoName(), what.c_str(), cameOff.size(), wentOn.size(), live.size(), live.size() == 1 ? "" : "s");
    // 0.11.0: the look it was saved in (Wear Their Look), then every piece it had, 1:1.
    const Ped tp = persPed();
    const bool lookOnly = haveWas && exact.empty() && (lookIdx >= 0 || wearModel);  // Clothes Only: a look and no 1:1 list
    if ((wearModel || !exact.empty() || lookOnly) && (look == Look::Live || look == Look::Respawned) && alive(tp)) {
        if (wearModel && !(wearlook::active() && wearlook::model() == wearModel && wearlook::look() == wearIdx)) {
            std::string why;
            if (wearlook::start(wearModel, wearIdx, &why) == 0) util::log("wardrobe: %s's look from the outfit didn't go on: %s", whoName(), why.c_str());
        }
        if (wearModel && !metaped::mayChange(wearModel)) exact.clear();  // 0.15.5 (#494): such a look goes on whole or not at all, never piece by piece
        if (lookOnly) {  // the look's clothes stay, and the hair, makeup and the rest from before it come back
            bool ok = false;
            const std::vector<metaped::Worn> now = everyPiece(persPed(), &ok);
            if (ok) exact = clothesOver(now, wasOn);
        }
        std::vector<metaped::Worn> differ;
        const bool same = exact.empty() || exactly(persPed(), exact, whoLabel(), &differ, &packs, true);
        if (persPed() == game::me()) wearlook::chose(game::me());  // the guard never takes these off as a look's
        if (same && !n && builtAt <= 0 && !wearModel) util::notify(i18n::tr("%s is already in %s").c_str(), whoLabel().c_str(), what.c_str());
        else if (same && n) util::notify(i18n::tr("%s: %s (%d item%s changed), exactly as saved").c_str(), whoLabel().c_str(), what.c_str(), n, i18n::plural(n));
        else if (same) util::notify(i18n::tr("%s: %s, exactly as saved").c_str(), whoLabel().c_str(), what.c_str());
        else util::notify(i18n::tr("%s: %s, except %d piece%s the game wouldn't change (ViceHook.log)").c_str(), whoLabel().c_str(),
                          what.c_str(), int(differ.size()), i18n::plural(differ.size()));
        ui::refresh();
        return;
    }
    if ((look == Look::Live || look == Look::Respawned) && persPed() == game::me())
        wearlook::chose(game::me());  // the guard never takes these off as a look's
    if (look == Look::NotHere) util::notify(i18n::tr("%s: %s saved in the wardrobe (%d item%s), worn the next time %s appears").c_str(), whoLabel().c_str(), what.c_str(), n,
                                            i18n::plural(n), whoLabel().c_str());
    else if (look == Look::Failed) util::notify(i18n::tr("%s: %s saved in the wardrobe (%d), but it couldn't be shown: %s").c_str(), whoLabel().c_str(), what.c_str(), n, i18n::tr(g_lookWhy).c_str());
    else if (!lr.missing.empty())
        util::notify(i18n::tr("%s: %s is on except %s (the game wouldn't keep it on). Select the outfit again to retry").c_str(), whoLabel().c_str(),
                     what.c_str(), missingList.c_str());
    else if (!n && builtAt <= 0) util::notify(i18n::tr("%s is already in %s").c_str(), whoLabel().c_str(), what.c_str());
    else if (!n) util::notify("%s: %s", whoLabel().c_str(), what.c_str());  // dressed again in it (after Take Off Everything, say)
    else util::notify("%s: %s (%d item%s changed)", whoLabel().c_str(), what.c_str(), n, i18n::plural(n));
    ui::refresh();
}
// ---- Wearing Now's Off rows and the clothes from before Take Off Everything (0.14.0, from MaximiliumM's pull request #83) ----
// #83 found two holes, both still there in 0.13.5:
//  - Wearing Now dropped a piece from its list once it was taken off, so putting it back meant finding it again under
//    Clothing. A piece switched off there now stays on its row as Off (the rows are in name order, so nothing moves and the
//    cursor stays on it), and selecting it puts that same piece back on.
//  - Put Clothes Back dressed Jason or Lucia from the wardrobe's worn flags, which don't hold everything the game has on
//    them (a story outfit's clothes, pieces with no catalog entry: on #83's save Lucia had 9 pieces on and got 2 back).
//    0.12.0 brought back the game's own accessories and hair, but no clothing the wardrobe doesn't list, and only until the
//    game was restarted or a piece changed in between. Take Off Everything now keeps every piece the way Save Current As
//    does (storySaveList: the wardrobe's, Kerosene's, and every piece 1:1 with its key), and Put Clothes Back wears that
//    with the outfit job (wearOutfit), so what came off comes back, after a restart too. After Take Off Everything,
//    Wearing Now lists those pieces Off as well, to put back one at a time.
// Kept per character in outfits.ini (jason_wearing_off / lucia_wearing_off: =item:category[:key] tokens; jason_undressed /
// lucia_undressed: an outfit list) and cached here, so Wearing Now, rebuilt within a second of any change, reads no file.
// Forgotten once the character is dressed again (an outfit, Put Clothes Back, Restore Story Outfit) or every piece is back
// on. Changes from #83: the saved-outfit list and its 1:1 pass instead of a dressing of its own (keyless pieces included);
// a piece is listed Off only once it is off (a job after the take-off checks; #83 listed it when the job ended, even when
// the game kept it on); Take Off Everything after putting some pieces back keeps the first set; the Off rows wait while a
// Wear Their Look look is on (it keeps its own pieces); Take Off Everything and Put Clothes Back stay two rows (Put Clothes
// Back also resets a look and dresses from the wardrobe, which one row would hide while dressed).
struct Dressing {
    bool loaded = false;
    std::vector<metaped::Worn> off;  // switched off in Wearing Now
    std::string undressed;           // the outfit list from just before Take Off Everything ("": none kept)
    std::vector<metaped::Worn> set;  // its pieces, 1:1
};
Dressing g_dressing[3];  // 1 Jason, 2 Lucia
int leadIndex(const std::string& who) { return who == "Jason" ? 1 : who == "Lucia" ? 2 : 0; }
std::string dressingKey(int i, const char* what) { return std::string(i == 1 ? "jason_" : "lucia_") + what; }
std::vector<metaped::Worn> exactPieces(const std::string& list) {
    std::vector<metaped::Worn> v;
    for (const std::string& t : util::split(list, ',')) exactToken(util::trim(t), &v);
    return v;
}
Dressing& dressing(int i) {
    Dressing& d = g_dressing[i];
    if (!d.loaded && i) {
        util::Ini ini;
        ini.load(outfitsPath());
        d.off = exactPieces(ini.get(dressingKey(i, "wearing_off")));
        d.undressed = ini.get(dressingKey(i, "undressed"));
        d.set = exactPieces(d.undressed);
        d.loaded = true;
    }
    return d;
}
void saveDressing(int i) {
    const Dressing& d = dressing(i);
    util::Ini ini;
    ini.load(outfitsPath());
    std::string off = exactTokens(d.off);
    if (!off.empty() && off[0] == ',') off.erase(0, 1);
    ini.set(dressingKey(i, "wearing_off"), off);  // empty: saveOutfits leaves the key out
    ini.set(dressingKey(i, "undressed"), d.undressed);
    saveOutfits(ini);
}
void forgetDressing(const std::string& who) {
    const int i = leadIndex(who);
    if (!i) return;
    Dressing& d = dressing(i);
    if (d.off.empty() && d.undressed.empty()) return;
    d.off.clear();
    d.undressed.clear();
    d.set.clear();
    saveDressing(i);
}
KeptDressing keptDressing(const std::string& who) {
    const int i = leadIndex(who);
    if (!i) return {};
    const Dressing& d = dressing(i);
    return {d.off, d.set, d.undressed};
}
void keepDressing(const std::string& who, const KeptDressing& k) {
    const int i = leadIndex(who);
    if (!i || (k.off.empty() && k.undressed.empty())) return;
    Dressing& d = dressing(i);
    d.off = k.off;
    d.set = k.set;
    d.undressed = k.undressed;
    saveDressing(i);
}
// What Take Off Everything takes off: clothing and accessories (never hair, the body, or a layer kept off in Body Layers).
bool strippedPiece(const Ped& p, const metaped::Worn& x) {
    return metaped::listable(x.cat) && !metaped::hair(x.cat) && !metaped::bodyPart(x.cat) && !layerKeptOff(p, x.item);
}
// The kept set's pieces that aren't on p (onNow: the items on p now).
std::vector<metaped::Worn> setMissing(const Ped& p, const Dressing& d, const std::vector<uint32_t>& onNow) {
    std::vector<metaped::Worn> out;
    for (const metaped::Worn& x : d.set)
        if (strippedPiece(p, x) && std::find(onNow.begin(), onNow.end(), x.item) == onNow.end()) out.push_back(x);
    return out;
}
std::string pieceList(const std::vector<metaped::Worn>& v);
// The items on p now. False: they couldn't be read, and nothing is decided from what's on them.
bool itemsOnNow(const Ped& p, std::vector<uint32_t>* out) {
    std::vector<metaped::Worn> w;
    if (!alive(p) || !metaped::worn(p, &w, nullptr)) return false;
    for (const metaped::Worn& x : w)
        if (x.item) out->push_back(x.item);
    return true;
}
std::vector<uint32_t> itemsOf(const std::vector<metaped::Worn>& v) {
    std::vector<uint32_t> out;
    for (const metaped::Worn& x : v) out.push_back(x.item);
    return out;
}
void rememberOriginal() {
    // 0.12.0 (#149): never a look from Wear Their Look, a model, or a lead with no head or body as "Original Outfit"
    if (wearlook::active() || game::transformed() || failsafe::health(storyPed(), whoMale()) == 0) return;
    util::Ini ini;
    ini.load(outfitsPath());
    const std::string k = util::fmt("%s_original", whoMale() ? "jason" : "lucia");
    if (ini.get(k).empty() && g_cOk) {
        ini.set(k, storySaveList());  // 0.12.0: every piece, 1:1, as Save Current As (the wardrobe's list alone lost the game's own pieces)
        saveOutfits(ini);
    }
}

// The equip native only flips the worn flag. A story outfit (prison jumpsuit and the like) keeps the
// old mesh until the character is spawned again, so every change clears that override and rebuilds.
constexpr uint64_t kGetOutfit = 0x8213FCAC2369AA2Bull;
constexpr uint64_t kSetOutfit = 0x12E2F421D207632Dull;
uint32_t charHash() { return whoMale() ? kJason : kLucia; }
uint32_t storyOutfit() { return uint32_t(vh::invoke<int>(kGetOutfit, charHash())); }
std::string storyKey() { return util::fmt("%s_story", whoMale() ? "jason" : "lucia"); }
int g_noRecord = 0;  // taking a look off: what the game holds then is the outfit it made for the look, not a story outfit
void clearStoryOutfit() {
    const uint32_t cur = storyOutfit();
    if (!cur) return;
    util::Ini ini;
    ini.load(outfitsPath());
    // Kept for Restore Story Outfit only when it can be a story outfit: never while a look from Wear Their Look is on or
    // coming off (in game, 2026-12-11: 51181400, the outfit the game made for the look, came back after every build;
    // kept as "the story outfit", Restore Story Outfit would have put the look back on).
    // 0.12.1: and never an item Kerosene gave (the give left it there: it's a piece, not a story outfit)
    if (ini.get(storyKey()).empty() && !g_noRecord && !wearlook::anyOn() && !g_given.count(cur)) {
        ini.set(storyKey(), util::fmt("%08X", cur));
        saveOutfits(ini);
    }
    vh::invoke<void>(kSetOutfit, charHash(), 0u);
    util::log("wardrobe: %s's outfit override %08X cleared (Restore Story Outfit puts it back)", whoName(), cur);
}
// Whether the wardrobe has a place for a piece it doesn't hold: 1 yes, 0 no, -1 no slot search on this build. The slot
// search answers with the closest match only, and for hairstyles, hair colours, facial hair and brow colours that is a
// grooming slot with fits = 0: a change there commits and shows nowhere in the wardrobe (Add All, in game 2026-12-16).
int wardrobeRoom(const Ped& p, uint32_t id) {
    wallet::SlotOwner so[8];
    const int offers = wallet::slotOwners(p, id, 0, so, 8);
    if (offers < 0) return -1;
    for (int j = 0; j < offers && j < 8; ++j)
        if (so[j].fits > 0 && so[j].guid[0] == g_c.wardrobe[0] && so[j].guid[1] == g_c.wardrobe[1]) return 1;
    return 0;
}
bool ensureOwned(uint32_t id) {
    if (owned(id)) return true;
    std::string why;
    g_given.insert(id);
    const bool ok = vspawn::giveItem(storyPed(), id, 1, &why);
    for (int i = 0; i < 20; ++i) {
        WAIT(i ? 50 : 0);
        reload();
        if (owned(id)) return true;
    }
    util::log("wardrobe: give %08X -> %d %s", id, ok ? 1 : 0, why.c_str());
    // 0.14.2 (D-E-N-U's #350): a piece sold in no shop, which the give task refuses, through the game's purchase
    // transaction without a price (wallet::addItems, no cash change), and waited for only when the transaction took it.
    // After the give, not before it: tried first for every piece, a shop hairstyle (Beachy Waves, 935C3E48) was
    // "committed" but never showed in the wardrobe, and the give after it was refused too (in game, 2026-12-20).
    // 0.15.0 (#406): any piece the wardrobe has room for, not only those (Andy's Biker Jacket is an award's), as Add All.
    const CatItem* c = catalog(id);
    if (c && wardroberules::tryPurchase(c->flags, wardrobeRoom(storyPed(), id) == 1)) {
        static double s_last = -1.0;  // 600 ms between two, as Add All: closer together they crashed the game
        while (s_last >= 0 && util::now() - s_last < 0.6) WAIT(50);
        s_last = util::now();
        int kept = 0, refused = 0;
        const int r = wallet::addItems(storyPed(), &id, 1, &kept, &refused);
        if (r == 0 && kept > 0) {
            for (int i = 0; i < 20; ++i) {
                WAIT(i ? 50 : 0);
                reload();
                if (owned(id)) {
                    util::log("wardrobe: %08X booked through the purchase transaction", id);
                    return true;
                }
            }
        }
        util::log("wardrobe: %08X: the purchase transaction answered %d (%d taken): not in the wardrobe", id, r, kept);
    }
    return false;
}
bool waitWorn(uint32_t id, bool on) {
    for (int i = 0; i < 30; ++i) {
        WAIT(50);
        reload();
        const Owned* n = owned(id);
        if (on ? (n && n->worn) : (!n || !n->worn)) return true;
    }
    const Owned* n = owned(id);
    return on ? (n && n->worn) : (!n || !n->worn);
}
// Where a piece sits on the body. A new piece replaces every worn piece that shares a place with it (a dress the top
// and the pants, a hoodie the T-shirt, pants the shorts or the skirt), not only the one from its own menu category:
// in game a dress went on under the tank top and pants that stayed worn, 2026-12-07. Layers keep their own place
// (a jacket or vest over a top, socks in shoes); a bra or bikini top replaces the top so it shows, a top goes over a
// bra. Hair and body pieces replace their own category.
enum : uint32_t { kTop = 1, kLegs = 2, kOuter = 4, kVest = 8, kBra = 16, kFeet = 32, kSocks = 64, kHead = 128 };
struct Places { uint32_t places, replaces; };  // where it sits; what it takes the place of (a bra top shows: the top goes)
Places placesOf(uint32_t item) {
    const CatItem* c = catalog(item);
    if (!c) return {0, 0};
    static const struct { const char* cat; uint32_t places, replaces; } kPlaces[] = {
        {"T-Shirts & Tops", kTop, kTop}, {"Shirts", kTop, kTop}, {"Sweatshirts", kTop, kTop}, {"Hoodies", kTop, kTop},
        {"Jackets & Coats", kOuter, kOuter}, {"Vests & Gilets", kVest, kVest}, {"Bras & Bikini Tops", kBra, kBra | kTop},
        {"Bodysuits & Swimsuits", kTop | kLegs | kBra, kTop | kLegs | kBra}, {"Dresses & Jumpsuits", kTop | kLegs, kTop | kLegs},
        {"Coveralls & Unitards", kTop | kLegs, kTop | kLegs}, {"Outfits & Uniforms", kTop | kLegs | kOuter | kVest, kTop | kLegs | kOuter | kVest},
        {"Pants", kLegs, kLegs}, {"Shorts", kLegs, kLegs}, {"Skirts", kLegs, kLegs}, {"Bikini Bottoms & Leggings", kLegs, kLegs},
        {"Leggings", kLegs, kLegs}, {"Shoes", kFeet, kFeet}, {"Socks", kSocks, kSocks}, {"Hats & Caps", kHead, kHead},
        {"Helmets", kHead, kHead},
    };
    for (const auto& k : kPlaces)
        if (strcmp(k.cat, kCats[c->parts].name) == 0) return {k.places, k.replaces};
    return {0, 0};
}
// Worker fiber: take off (in the wardrobe) every worn piece the new one replaces. What came off.
std::vector<uint32_t> unequipReplaced(uint32_t item) {
    std::vector<uint32_t> off;
    const CatItem* ci = catalog(item);
    if (!ci) return off;
    const uint32_t replaces = placesOf(item).replaces;
    // 0.15.5 (#446): a tattoo takes the place of those the game doesn't wear together with it, not of all the others
    const bool tattoo = tattooItem(item);
    std::vector<uint32_t> slots;
    if (tattoo) tattoos::conflicts(tattoos::slotOf(item), &slots);
    const std::vector<Owned> before = g_c.items;
    for (const Owned& o : before) {
        if (!o.worn || o.item == item || isBody(o.item)) continue;  // a new "Other" piece never takes the body off
        const CatItem* c = catalog(o.item);
        if (tattoo && (!tattooItem(o.item) || std::find(slots.begin(), slots.end(), tattoos::slotOf(o.item)) == slots.end())) continue;
        if (!c || (c->parts != ci->parts && !(replaces & placesOf(o.item).places))) continue;
        const uint64_t g[2] = {o.guid[0], o.guid[1]};
        equip(g_c.inv, g, false);
        off.push_back(o.item);
        WAIT(0);
    }
    return off;
}
// ---- Changing a piece (0.9.2). Every change used to respawn the story character (game::rebuildStoryCharacter): the
// game puts a respawned story character where it keeps them (from chapter 2 on, the safe house), control and the camera
// went there, and the respawned character could come back in a default outfit. Nothing is respawned now:
// - The wardrobe's worn flags change as before (the game dresses the character from them later too).
// - What came off is taken off the live character through the game's MetaPed removal (as Take Off Everything), by the
//   categories its wardrobe category uses (kParts).
// - What went on is put on by the game's own dressing: metaped::dress builds the character's look from its inventory
//   and wardrobe in place, the way the game dresses peds (0x0384FA70), with the game's completion code.
// Tried in game first and dropped (2026-12-07): the script call _0x445E49C55E96BD9E (only fills a look inventory), the
// revive re-dress 0x01CF4740 (only puts headphones back), and the respawn with control after the move (the game kept
// the character in the safe house).
// What each wardrobe category takes off: the game's MetaPed categories (each with its alt / proxy version).
struct CatParts { const char* cat; const char* parts; };
const CatParts kParts[] = {
    {"T-Shirts & Tops", "tshirts tanktops"}, {"Shirts", "shirts"}, {"Sweatshirts", "sweatshirts"}, {"Hoodies", "hoodies sweatshirts"},
    {"Jackets & Coats", "jackets coats"}, {"Vests & Gilets", "vests gilets"}, {"Bras & Bikini Tops", "bras"},
    {"Bodysuits & Swimsuits", "swimsuit lingerie"}, {"Dresses & Jumpsuits", "dress"}, {"Coveralls & Unitards", "costume cycling"},
    {"Pants", "pants"}, {"Shorts", "shorts cycling"}, {"Skirts", "skirts"}, {"Bikini Bottoms & Leggings", "undies"}, {"Leggings", "pants cycling"},
    {"Shoes", "shoes boots"}, {"Socks", "socks"}, {"Hats & Caps", "hats"}, {"Helmets", "helmets"}, {"Masks", "masks bandanas"},
    {"Glasses", "shades goggles"}, {"Headphones & Earbuds", "headphones"}, {"Necklaces & Chains", "necklaces neckwear"},
    {"Watches", "watches"}, {"Bracelets", "bracelets"}, {"Rings", "rings"}, {"Gloves", "gloves"},
    {"Bags", "backpacks handbags dufflebags bagstraps slings"}, {"Body Armor", "armortorso armorarm armorleg"},
    {"Piercings & Earrings", "piercings"},
};
std::vector<uint32_t> categoryParts(const char* name) {
    std::vector<uint32_t> v;
    for (const CatParts& c : kParts) {
        if (strcmp(c.cat, name) != 0) continue;
        for (const std::string& n : util::split(c.parts, ' '))
            for (const char* pre : {"", "alt", "proxy"}) v.push_back(util::joaat((pre + n).c_str()));
    }
    return v;
}
std::vector<uint32_t> partsOf(uint32_t item) {
    const CatItem* ci = catalog(item);
    return ci ? categoryParts(kCats[ci->parts].name) : std::vector<uint32_t>{};
}
bool isClothing(uint32_t item) {
    const CatItem* c = catalog(item);
    return c && kCats[c->parts].group == 0 && std::string(kCats[c->parts].name) != "Other";
}
// Worker fiber: take these pieces off the live character (their categories that are on it). The categories taken off;
// *missed: a piece none of whose categories was on the character.
std::vector<uint32_t> takeOffLive(const Ped& p, const std::vector<uint32_t>& items, bool* missed) {
    std::vector<uint32_t> on, present;
    std::string why;
    *missed = false;
    if (items.empty()) return present;
    if (!metaped::read(p, &on, &why)) {
        *missed = true;
        return present;
    }
    for (uint32_t it : items) {
        bool found = false;
        for (uint32_t x : partsOf(it)) {
            if (std::find(on.begin(), on.end(), x) == on.end()) continue;
            found = true;
            if (std::find(present.begin(), present.end(), x) == present.end()) present.push_back(x);
        }
        *missed |= !found;
    }
    if (present.empty() || !metaped::remove(p, present, &why)) return {};
    for (int i = 0; i < 6; ++i) {  // gone within a few frames; told again if the game puts it back
        WAIT(i ? 150 : 0);
        if (!metaped::read(p, &on, &why)) break;
        std::vector<uint32_t> back;
        for (uint32_t x : present) if (std::find(on.begin(), on.end(), x) != on.end()) back.push_back(x);
        if (back.empty()) break;
        if (i == 3) metaped::remove(p, back, nullptr);
    }
    util::log("wardrobe: took off in place [%s]", metaped::list(present).c_str());
    return present;
}
// Worker fiber: wait for an asynchronous look change to land, then hold still for 0.4 s. At most ~3 s.
bool settle(const Ped& p, const std::vector<metaped::Component>& from, std::vector<metaped::Component>* now, int step = 200) {
    bool changed = false;
    int still = 0;
    std::vector<metaped::Component> last = from;
    *now = from;
    for (int i = 0; i < 3000 / step && still < 2; ++i) {
        WAIT(step);
        if (!game::exists(p) || !metaped::look(p, now, nullptr)) return changed;
        if (metaped::differs(from, *now)) changed = true;
        still = changed && !metaped::differs(last, *now) ? still + 1 : 0;
        last = *now;
    }
    return changed;
}
// Worker fiber: make the character match the wardrobe. wentOn / cameOff: the pieces whose worn flag just changed
// (both empty: dress from the wardrobe as it is, for Put Clothes Back). keepStory: a mission outfit they have on stays.
Look finishLook(bool keepStory, const std::vector<uint32_t>& wentOn, const std::vector<uint32_t>& cameOff) {
    const uint32_t mission = keepStory ? storyOutfit() : 0;
    if (!mission) clearStoryOutfit();  // a mission outfit would win over the wardrobe the next time the game dresses them
    if (!reload()) return Look::Failed;
    if (g_keep) return Look::Saved;  // Stay Undressed is on: the wardrobe changes, the character stays undressed
    // The story character's own ped: storyPed() falls back to you for reading a wardrobe, but Lucia's clothes must
    // never be put on Jason. Not in the world: the game dresses them from the wardrobe when they next appear.
    const Ped p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(charHash()));
    if (!game::exists(p)) return Look::NotHere;
    std::string why;
    if (!metaped::supported(&why)) {
        // Another game build: the old respawn is all there is.
        util::log("wardrobe: no live dressing (%s): respawning", why.c_str());
        const bool built = game::rebuildStoryCharacter(charHash());
        reload();
        return built ? Look::Respawned : Look::Failed;
    }
    bool missed = false;
    const std::vector<metaped::Worn> wasWorn = everyPiece(p);  // 0.15.5 (#546): how what stays on is worn
    takeOffLive(p, cameOff, &missed);
    bool clothesOn = false, clothesOff = false;
    for (uint32_t it : wentOn) clothesOn |= isClothing(it);
    for (uint32_t it : cameOff) clothesOff |= isClothing(it);
    if (wentOn.empty() && !cameOff.empty() && !missed) return Look::Live;  // taken off in place: done
    // Otherwise the game dresses the character in the wardrobe as it is now. A piece that came off but wasn't found by
    // its wardrobe category (bike shorts can be in another one) is gone from that list, and the clothes come off first
    // so it can't stay, whether the game adds the new look or replaces the old.
    bool stripFirst = false;
    if (missed) {
        for (uint32_t it : cameOff) stripFirst |= isClothing(it);
        util::log("wardrobe: a piece that came off wasn't found on the character by category: dressing from the wardrobe%s",
                  stripFirst ? ", clothes off first" : "");
    }
    // The game is given the pieces to put on, all in one look: everything the wardrobe says is worn (the new piece
    // too, even if its worn flag didn't take), so the result is the wardrobe whether the game adds the look to the
    // character or replaces it. Given no pieces, it dresses the character in its own record of the look, not the
    // wardrobe (in game the old top came straight back, 2026-12-07).
    std::vector<uint32_t> pieces = wentOn;
    for (const Owned& o : g_c.items)
        if (o.worn && !isBody(o.item) && std::find(pieces.begin(), pieces.end(), o.item) == pieces.end() &&
            std::find(cameOff.begin(), cameOff.end(), o.item) == cameOff.end())
            pieces.push_back(o.item);
    std::vector<metaped::Component> before, after;
    g_lookWhy.clear();
    if (!metaped::look(p, &before, &why)) {
        g_lookWhy = why;
        return Look::Failed;
    }
    if (stripFirst) {
        const metaped::StripResult strip = metaped::plan(metaped::cats(before), true);
        if (!strip.requested.empty() && !metaped::remove(p, strip.requested, &why)) {
            g_lookWhy = why;
            return Look::Failed;
        }
        WAIT(0);
    }
    if (pieces.empty()) {  // nothing else is worn: the clothes are off, and that's the wardrobe
        if (stripFirst) return Look::Live;
        g_lookWhy = "nothing is worn in the wardrobe";
        return Look::Failed;
    }
    std::vector<uint32_t> left;
    if (!metaped::dress(p, pieces, &why, &left, spareOf(pieces, wentOn), stylesOf(wasWorn, !clothesOn && !clothesOff))) {
        util::log("wardrobe: dress %s: %s", whoName(), why.c_str());
        g_lookWhy = why;
        return Look::Failed;
    }
    g_dressAt = util::now();
    lookReplaced(p);  // a Character Look Kerosene put on is gone under the wardrobe's look (#40: not saved with an outfit)
    const bool changed = settle(p, before, &after);
    wearLeft(p, left, g_dressAt);
    const int clothes = metaped::clothing(metaped::cats(after));
    // New clothing has to show, and a piece that came off has to go; Put Clothes Back has to leave clothing on. A hair
    // or body piece going on can't be checked from the look.
    const bool putBack = wentOn.empty() && cameOff.empty();
    const bool ok = clothesOn || (wentOn.empty() && stripFirst) ? changed : putBack ? (changed || clothes > 0) : true;
    util::log("wardrobe: dress %s in place: %zu piece%s, %zu on, %zu off, clothing %d -> %d, %s, %s", whoName(), pieces.size(),
              pieces.size() == 1 ? "" : "s", wentOn.size(), cameOff.size(), metaped::clothing(metaped::cats(before)), clothes,
              changed ? "changed" : "unchanged", ok ? "ok" : "FAILED");
    if (!ok) {
        g_lookWhy = "the game's dressing changed nothing";
        return Look::Failed;
    }
    return Look::Live;
}
// on: put it on, adding it to the wardrobe first when it isn't owned yet. Worker fiber.
// 0.10.0: a piece the game won't add to Jason's or Lucia's wardrobe (VI_GIVE_ITEM_TO_PED_ASYNC reports done, and the
// piece never arrives: seen in game for most unowned pieces) goes on their live look instead, the way it goes on any
// ped (below). It isn't in the wardrobe, so a wardrobe change, a safe house or a respawn dresses them without it.
void storyLiveOff(uint32_t item, uint32_t cat, std::string name);   // posts a job

// 0.13.1 (in game, 16 Dec: hoodies over Sexyy Red's look left parts of her body invisible): a look's body pieces are built for
// the look's own clothes; the game hides the body under clothes when it builds a look, not when a piece is added to it or
// taken off. So a change to a look's clothes (a piece that covers the body) has the look built again as a whole afterwards
// (wearlook::bake); accessories and hair need no build.
bool anyCovers(const std::vector<uint32_t>& cats) {
    return std::any_of(cats.begin(), cats.end(), [](uint32_t c) { return metaped::covers(c); });
}
void setTattoos(const std::vector<std::pair<uint32_t, std::string>>& which, bool on);  // below, with the Remove Tattoos page
void setPiece(uint32_t id, std::string name, bool on) {
    if (isBody(id)) return util::notify(i18n::tr("That's the body: it stays").c_str());
    if (tattooItem(id)) return setTattoos({{id, name}}, on);  // 0.15.5: by itself, no build of the whole look for it
    beforeStoryChange("a Wardrobe change");  // 0.12.0: the restore point, before the first change of the session
    if (!on) {
        // Hair, hair colour, makeup, nails: the game keeps them on the character (only piercings and tattoos come off).
        const CatItem* c = catalog(id);
        if (c && kCats[c->cat].group == 1 && partsOf(id).empty())
            return util::notify(i18n::tr("%s stays on: the game keeps %s. Put another one on instead").c_str(), name.c_str(), util::lower(catTitle(c->cat, g_male == 1)).c_str());
    }
    // 0.13.1: Jason or Lucia in a look from Wear Their Look: the piece goes on (or off) the look itself, as on any ped,
    // and stays with the look (wearlook.cpp keeps it and puts it back whenever the look goes on). Their wardrobe isn't
    // changed: a wardrobe change builds them from it, and the build would take the look off.
    if (wearlook::active()) {
        const Ped p = game::me();
        const std::string who = whoLabel();
        if (on) {
            keepOff("you put something on");
            return void(jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [p, who, id, name] { wearOnPed(p, who, id, name); }));
        }
        return void(jobs::post((i18n::tr("Undressing") + " " + who).c_str(), [p, who, id, name] {
            uint32_t cat = 0;
            for (const metaped::Worn& x : everyPiece(p)) if (x.item == id) cat = x.cat;
            if (!cat) return util::notify(i18n::tr("%s isn't wearing %s").c_str(), who.c_str(), name.c_str());
            if (takeOffPed(p, who, id, cat, name)) costumeOff(p, who, id);
        }));
    }
    if (on) keepOff("you put something on");
    // 0.14.2: a piece already on its way isn't asked for again: each press queued another whole build (6 s), so pressed
    // three times a piece went on and off three times over.
    // Kept 20 s at most, so a job that never ran (a full queue) doesn't block the piece for the session.
    static std::map<uint32_t, double> s_busy;
    const auto b = s_busy.find(id);
    if (b != s_busy.end() && util::now() - b->second < 20.0)
        return util::log("wardrobe: %08X is still going on or off: pressed again, ignored", id);
    s_busy[id] = util::now();
    jobs::post(util::fmt(on ? "Wearing %s" : "Taking off %s", name.c_str()).c_str(), [id, name, on] {
        struct Done { uint32_t id; ~Done() { s_busy.erase(id); } } done{id};
        if (!reload()) return util::notify("Wardrobe unavailable: %s", i18n::tr(g_cWhy).c_str());
        // 0.15.5 (#551): asked before the wardrobe changes: built into the look, it would push another piece out unsaid
        if (on && !g_keep && noPlaceFor(persPed(), id)) {
            util::log("wardrobe: %s: %s not put on: %d pieces are on already, all the game can hold on one ped", whoName(), name.c_str(), metaped::kMostPieces);
            return util::notify(i18n::tr(metaped::kFull).c_str(), whoLabel().c_str());
        }
        // 0.14.5: a beard, owned or not, by its pieces. The game never adds one to the wardrobe (fits = 0), so it isn't
        // asked to (1.6 s for nothing); one that's owned (5 O'Clock Shadow) is worn there too, for the wardrobe's builds.
        if (on && isFacialHair(id)) {
            unequipReplaced(id);
            reload();
            const Owned* o = owned(id);
            if (o && !o->worn) {
                const uint64_t g[2] = {o->guid[0], o->guid[1]};
                equip(g_c.inv, g, true);
                waitWorn(id, true);
            }
            wearOnPed(storyPed(), whoLabel(), id, name);
            return ui::refresh();
        }
        std::vector<uint32_t> wentOn, cameOff;
        // #75: the live-look pieces on now. A wardrobe change that builds the look drops them all (the build only knows
        // the wardrobe), so the ones the new piece doesn't take the place of go back on afterwards.
        std::vector<uint32_t> liveKeep;
        const CatItem* nc = on ? catalog(id) : nullptr;
        for (const auto& [it, ct] : storyLivePieces()) {
            const CatItem* lc = catalog(it);
            if (nc && lc && (lc->parts == nc->parts || (placesOf(id).replaces & placesOf(it).places))) continue;  // replaced by the new piece
            liveKeep.push_back(it);
        }
        // 0.12.0: and the accessories on them now that aren't the wardrobe's or Kerosene's (the game's own: a mask from its
        // shop or a mission, a kit piece), kept over a change that builds the look unless the new piece takes their place
        // (keepWorn, after the build below).
        const Ped wasOn = persPed();
        const std::vector<metaped::Worn> was = alive(wasOn) ? everyPiece(wasOn) : std::vector<metaped::Worn>{};
        const std::vector<uint32_t> wasLook = alive(wasOn) ? shownLookItems(wasOn) : std::vector<uint32_t>{};  // replaced whole (#40)
        if (on) {
            // 0.11.0: the piece goes on in one build of the whole look with it (composeStory): what they wear now, less
            // what it takes the place of, plus it. Pants glued onto a body built without any could show the body
            // through them; a build hides the body under the clothes the game's way.
            const Ped sp = persPed();
            // Not over something a build can't make again: a Character Look (a mission or cutscene outfit), or any piece
            // of clothing that isn't in the catalog (it would be lost): there the piece goes on over it, as before.
            bool rebuildable = alive(sp) && metaped::canDress(nullptr) && !g_keep && !lookShowing(sp, lastLook(sp));
            const std::vector<uint32_t> itsParts = partsOf(id);
            if (rebuildable)
                for (const Piece& q : piecesOn(sp))
                    if ((metaped::listable(q.cat) || metaped::hair(q.cat)) && !catalog(q.item) && !metaped::bodyPart(q.cat)) {
                        const bool replaced = std::find(itsParts.begin(), itsParts.end(), q.cat) != itsParts.end();
                        if (!replaced) { rebuildable = false; break; }
                    }
            if (rebuildable) {
                const bool isLive = g_giveRefused.count(id) || !ensureOwned(id);
                if (isLive) {
                    g_giveRefused.insert(id);
                    util::log("wardrobe: the game wouldn't add %08X to %s's wardrobe: it goes on as a live piece", id, whoName());
                    // 0.14.2 (#350): a hairstyle or beard the wardrobe doesn't hold goes on the live look straight away, with
                    // no build. A build puts back the hair the wardrobe has on: the new hair showed for a second and went
                    // (in game, 2026-12-20: Chapter 2 Hair and Beachy Waves, three tries each). Spawn by Hash's way (#327).
                    const std::string kind = nc ? kCats[nc->parts].name : "";
                    if (kind == "Hairstyles" || kind == "Facial Hair") return storyLiveWear(id, name);
                }
                const std::vector<uint32_t> off = unequipReplaced(id);  // the wardrobe pieces it replaces, off in the wardrobe too
                reload();
                if (!isLive) {
                    const Owned* o = owned(id);
                    if (o && !o->worn) {
                        const uint64_t g[2] = {o->guid[0], o->guid[1]};
                        equip(g_c.inv, g, true);
                        waitWorn(id, true);
                    }
                }
                // What's on them now, not everything the wardrobe says is worn: undressed (Take Off Everything), one piece
                // put on is that piece, not the whole wardrobe back.
                std::vector<uint32_t> items, live;
                for (const Piece& q : piecesOn(sp)) {
                    const CatItem* lc = catalog(q.item);
                    if (!lc || isBody(q.item) || q.item == id || std::find(off.begin(), off.end(), q.item) != off.end()) continue;
                    if (nc && (lc->parts == nc->parts || (placesOf(id).replaces & placesOf(q.item).places))) continue;  // it takes their place
                    items.push_back(q.item);
                    if (!owned(q.item)) live.push_back(q.item);
                }
                items.push_back(id);
                if (isLive) live.push_back(id);
                const double asked = util::now();
                const Composed c = composeStory(sp, items, live, false, nullptr, id);
                if (c.built) {
                    bool gone = std::find(c.missing.begin(), c.missing.end(), id) != c.missing.end();
                    if (std::find(c.skipped.begin(), c.skipped.end(), id) != c.skipped.end())  // the piece you picked: by hand
                        gone = !wearOnPed(sp, whoLabel(), id, name, true);
                    // 0.15.0 (#406): what the game took off for it, off in the wardrobe too: left on there, the next time the
                    // game dresses them from it that piece could come back in place of this one.
                    if (!gone && alive(sp) && nc && isClothing(id)) {  // (a colour or makeup is never in piecesOn)
                        std::vector<uint32_t> nowOn;
                        for (const Piece& q : piecesOn(sp)) nowOn.push_back(q.item);
                        reload();
                        bool any = false;
                        for (uint32_t it : items) {
                            const CatItem* oc = catalog(it);
                            const Owned* o = owned(it);
                            if (it == id || !oc || !o || !o->worn || std::find(nowOn.begin(), nowOn.end(), it) != nowOn.end() ||
                                std::find(c.noRoom.begin(), c.noRoom.end(), it) != c.noRoom.end() ||  // 0.15.5 (#551): there was no room for it
                                !wardroberules::trustBuild(kCats[oc->parts].name, kCats[nc->parts].name))
                                continue;
                            const uint64_t g[2] = {o->guid[0], o->guid[1]};
                            equip(g_c.inv, g, false);
                            any = true;
                            util::log("wardrobe: %s: %s off in the wardrobe too: %s took its place", whoName(), itemName(it).c_str(), name.c_str());
                            WAIT(0);
                        }
                        if (any) reload();
                        if (const Owned* o = owned(id); any && o && !o->worn) {
                            const uint64_t g[2] = {o->guid[0], o->guid[1]};
                            equip(g_c.inv, g, true);
                            waitWorn(id, true);
                        }
                        gone = std::find(nowOn.begin(), nowOn.end(), id) == nowOn.end();  // what shows, not what was asked for
                    }
                    if (sp == game::me()) wearlook::chose(sp);
                    if (gone && metaped::fullAt() >= asked) util::notify(i18n::tr(metaped::kFull).c_str(), whoLabel().c_str());  // 0.15.5 (#551)
                    else if (gone)
                        util::notify(i18n::tr("%s: %s didn't go on. Try again").c_str(), whoLabel().c_str(), name.c_str());
                    else if (!c.noRoom.empty())  // 0.15.5 (#551): the build filled a place of its own, and something of theirs had no room any more
                        util::notify(i18n::tr("%s: %s, except %d piece%s the game wouldn't change (ViceHook.log)").c_str(), whoLabel().c_str(), name.c_str(),
                                     int(c.noRoom.size()), i18n::plural(c.noRoom.size()));
                    else util::notify("%s: %s", whoLabel().c_str(), name.c_str());
                    return ui::refresh();
                }
                if (isLive) return storyLiveWear(id, name);
            } else if (g_giveRefused.count(id) || !ensureOwned(id)) {
                g_giveRefused.insert(id);
                return storyLiveWear(id, name);
            }
            cameOff = unequipReplaced(id);  // the pieces it replaces
            reload();
            const Owned* o = owned(id);
            if (!o) return util::notify("%s: %s left the wardrobe", whoLabel().c_str(), name.c_str());
            if (!o->worn) {
                const uint64_t g[2] = {o->guid[0], o->guid[1]};
                equip(g_c.inv, g, true);
                waitWorn(id, true);
            }
            wentOn.push_back(id);
        } else {
            const Owned* o = owned(id);
            if (!o || !o->worn) return util::notify("%s isn't wearing %s", whoLabel().c_str(), name.c_str());
            const uint64_t g[2] = {o->guid[0], o->guid[1]};
            equip(g_c.inv, g, false);
            waitWorn(id, false);
            cameOff.push_back(id);
        }
        g_dressAt = 0;
        const Look look = finishLook(false, wentOn, cameOff);
        const double builtAt = look == Look::Respawned ? util::now() : g_dressAt;
        LiveResult lr;
        if (builtAt > 0 && (look == Look::Live || look == Look::Respawned) && alive(persPed()) && (!liveKeep.empty() || !storyLivePieces().empty())) {
            lr = dressStoryLive(persPed(), liveKeep, whoLabel(), builtAt);
            if (!liveKeep.empty())
                util::log("wardrobe: %s kept on the live look over the change: %zu of %zu (%d put back)", whoName(), liveKeep.size() - lr.missing.size(),
                          liveKeep.size(), lr.put);
        }
        if (builtAt > 0 && (look == Look::Live || look == Look::Respawned) && alive(persPed())) {
            const std::vector<uint32_t> itsParts = on ? partsOf(id) : std::vector<uint32_t>{};
            keepWorn(persPed(), was, [&](const metaped::Worn& x) {
                if (x.item == id || std::find(cameOff.begin(), cameOff.end(), x.item) != cameOff.end()) return true;
                if (std::find(wasLook.begin(), wasLook.end(), x.item) != wasLook.end()) return true;
                if (!nc) return false;  // a piece taken off: only that piece comes off
                if (std::find(itsParts.begin(), itsParts.end(), x.cat) != itsParts.end()) return true;  // in the new piece's place
                const CatItem* xc = catalog(x.item);
                if (xc && (xc->parts == nc->parts || (placesOf(id).replaces & placesOf(x.item).places))) return true;
                if (placesOf(id).replaces & kHead)  // a hat or helmet: one outside the catalog goes too
                    for (const char* n : {"hats", "helmets"})
                        for (const char* pre : {"", "alt", "proxy"})
                            if (x.cat == util::joaat((std::string(pre) + n).c_str())) return true;
                const std::string kind = kCats[nc->parts].name;
                return (kind == "Hairstyles" || kind == "Facial Hair") && metaped::hair(x.cat);  // a new hairstyle or beard: the old one goes
            }, builtAt);
        }
        const Owned* n = owned(id);
        const bool now = n && n->worn;
        if (look == Look::Failed) util::notify(i18n::tr("%s: %s %s the wardrobe, but it couldn't be shown: %s").c_str(), whoLabel().c_str(), name.c_str(), i18n::tr(now ? "is on in" : "is off in").c_str(), i18n::tr(g_lookWhy).c_str());
        else if (look == Look::Saved) util::notify(i18n::tr(now ? "%s: %s is on in the wardrobe (Stay Undressed is on)" : "%s: %s is off in the wardrobe (Stay Undressed is on)").c_str(), whoLabel().c_str(), name.c_str());
        else if (look == Look::NotHere) util::notify(i18n::tr(now ? "%s: %s is on in the wardrobe; worn the next time %s appears" : "%s: %s is off in the wardrobe; worn the next time %s appears").c_str(), whoLabel().c_str(), name.c_str(), whoLabel().c_str());
        else if (on) {
            util::notify("%s: %s", whoLabel().c_str(), name.c_str());
            if (!now) util::log("wardrobe: %s shows, but the game didn't mark it worn in the wardrobe", name.c_str());
        } else if (!now) util::notify("%s took off %s", whoLabel().c_str(), name.c_str());
        else util::notify("%s can't go without %s (that slot stays filled)", whoLabel().c_str(), name.c_str());
        ui::refresh();
    });
}
// Take Off Everything (issue #13). The inventory way (clear the worn flags, respawn the character) can't work: the
// respawn dresses the character from its outfit again, and the clothes were back a second later. So the clothes come
// off the live ped through the game's MetaPed code (metaped.cpp), on whoever you control: Jason, Lucia or a model you
// became in Model Changer. The wardrobe isn't touched, so Put Clothes Back (a respawn) or any change of clothes dresses them.
std::string controlledName(const Ped& p) {
    for (uint32_t h : {kJason, kLucia})
        if (PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(h)) == p) return h == kJason ? "Jason" : "Lucia";
    return peds::nameOf(game::modelOf(p));
}
// The game's own accessories (a mask from its shop or a mission, a kit piece) Jason (1) or Lucia (2) wore when Take Off
// Everything took them off: Put Clothes Back puts them on again with the wardrobe (keepWorn), as they were (0.12.0), but
// only while they're still as Take Off Everything left them (`after`): dressed since, those pieces are long gone.
struct Stripped { std::vector<metaped::Worn> was; std::vector<uint32_t> after; };
static std::map<int, Stripped> g_ownStripped;
static std::vector<uint32_t> wornItems(const Ped& p) {
    std::vector<uint32_t> v;
    for (const metaped::Worn& x : everyPiece(p)) if (x.item) v.push_back(x.item);
    std::sort(v.begin(), v.end());
    return v;
}
// 0.13.1 (a report: "Can't remove Lucia's clothes", ViceHook.log of 0.13.0 and 0.11.1): on some saves the game puts
// Lucia's top, trousers and necklace straight back after Take Off Everything ("3 put back by the game"), every time, and
// Stay Undressed fought it twice a second until it gave up. Those pieces are the outfit the game keeps for her (her
// story record builds her in exactly them, and the way back couldn't take them off either): when its dressing finds
// their places empty, it fills them from that outfit. So when pieces come back on a lead, the outfit the game holds for
// them is cleared (kept for Restore Story Outfit), the pieces come off again, and in the same frame what they wear now is
// written as the outfits the game keeps (keepInSave): there's nothing left to fill them from. Put Clothes Back writes
// the dressed look back the same way (g_keptBare), so the next save has them dressed again.
bool g_keptBare[3] = {false, false, false};  // 1 Jason, 2 Lucia: their kept outfit was written undressed this session
uint32_t leadHash(const std::string& who) { return who == "Jason" ? kJason : kLucia; }
// Worker fiber: `back` (categories) came back on lead `who` (ped p) after they were taken off. True when they stay off.
bool keepOffForGood(const Ped& p, const std::string& who, const std::vector<uint32_t>& back, std::string* how) {
    const uint32_t ch = leadHash(who);
    const uint32_t held = heldOutfitOf(ch);
    clearHeldOutfit();
    std::string why;
    metaped::remove(p, back, &why);
    const bool kept = keepInSave(p, ch, &why);  // same frame: what they wear now, without those pieces
    if (kept) g_keptBare[who == "Jason" ? 1 : 2] = true;
    std::vector<uint32_t> now;
    int still = 0;
    for (int i = 0; i < 2; ++i) {
        WAIT(i == 0 ? 500 : 1500);
        if (!game::exists(p) || !metaped::read(p, &now, nullptr)) break;
        still = 0;
        for (uint32_t c : back) still += std::find(now.begin(), now.end(), c) != now.end();
        if (still && i == 0) metaped::remove(p, back, nullptr);
    }
    *how = util::fmt("held outfit %08X cleared, kept outfit %s, %d of %zu still back", held, kept ? "written without them" : ("not written: " + why).c_str(),
                     still, back.size());
    util::log("wardrobe: %s: %zu categories the game put back [%s]: %s", who.c_str(), back.size(), metaped::list(back).c_str(), how->c_str());
    return still == 0;
}
void takeAll() {
    beforeStoryChange("Take Off Everything");  // 0.12.0: the restore point, before the first change of the session
    const Ped target = game::me();
    std::string why;
    if (!game::exists(target)) return util::notify(i18n::tr("No character to undress").c_str());
    if (!metaped::supported(&why)) return util::notify(i18n::tr("Take Off Everything: %s").c_str(), i18n::tr(why).c_str());
    if (leftAlone(target)) return;
    const uint64_t model = game::modelOf(target);
    const std::string who = controlledName(target);
    jobs::post(i18n::tr("Taking clothes off").c_str(), [target, model, who] {
        if (game::me() != target || game::modelOf(target) != model) return util::notify(i18n::tr("You changed character before the clothes came off").c_str());
        if (wearlook::lookOn(target)) {  // 0.13.1: on a look, its accessories only (its clothes are what its body was built for)
            std::vector<uint32_t> cats, acc;
            if (!metaped::read(target, &cats, nullptr)) return util::notify(i18n::tr("Couldn't take %s's clothes off: %s").c_str(), i18n::tr(who).c_str(), "");
            for (uint32_t c : cats)
                if (metaped::listable(c) && !metaped::covers(c) && !metaped::hair(c) && std::find(acc.begin(), acc.end(), c) == acc.end()) acc.push_back(c);
            const std::vector<metaped::Worn> was = everyPiece(target);
            if (!acc.empty()) metaped::remove(target, acc, nullptr);
            WAIT(300);
            const std::vector<metaped::Worn> now = everyPiece(target);
            int off = 0;
            for (const metaped::Worn& x : was)
                if (x.item && std::none_of(now.begin(), now.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) {
                    ++off;
                    wearlook::pieceOff(target, x.item);
                }
            util::log("wardrobe: take off everything on %s in a look: accessories only [%s], %d off", who.c_str(), metaped::list(acc).c_str(), off);
            util::notify(i18n::tr("%s: %d accessor%s off. On a look from Wear Their Look its clothes stay: its body was built for them").c_str(),
                         i18n::tr(who).c_str(), off,
                         i18n::language() == "en-US" ? (off == 1 ? "y" : "ies") : "");
            return ui::refresh();
        }
        const bool story = who == "Jason" || who == "Lucia";  // their body comes from the wardrobe
        const std::vector<metaped::Worn> before = story ? everyPiece(target) : std::vector<metaped::Worn>{};
        // 0.14.0 (#83): what they wear now, kept as an outfit for Put Clothes Back, unless a set is kept already and nothing
        // on them is new to it (a second press, or some of its pieces put back from Wearing Now): that set stays.
        const int lead = story && !wearlook::active() ? leadIndex(who) : 0;
        std::string keepList;
        if (lead) {
            const Dressing& d = dressing(lead);
            const std::vector<uint32_t> kept = itemsOf(d.set);
            const bool fresh = d.undressed.empty() || std::any_of(before.begin(), before.end(), [&](const metaped::Worn& x) {
                return strippedPiece(target, x) && std::find(kept.begin(), kept.end(), x.item) == kept.end();
            });
            if (fresh) {
                const int keepWho = g_who;
                g_who = lead;  // the wardrobe of the character you are, whatever the Character row says
                if (reload()) keepList = storySaveList();
                g_who = keepWho;
                reload();
            }
        }
        metaped::StripResult r = metaped::strip(target, story);
        if (lead && r.ok && !r.requested.empty() && !keepList.empty()) {
            Dressing& d = dressing(lead);
            d.undressed = keepList;
            d.set = exactPieces(keepList);
            saveDressing(lead);
            util::log("wardrobe: %s's clothes kept for Put Clothes Back: %zu pieces", who.c_str(), d.set.size());
        }
        if (story && r.ok && !r.returned.empty()) {  // 0.13.1: the game fills them from the outfit it keeps for them
            std::string how;
            const std::vector<uint32_t> back = r.returned;
            keepOffForGood(target, who, back, &how);
            std::vector<uint32_t> now;
            if (metaped::read(target, &now, nullptr)) {
                r.returned.clear();
                for (uint32_t c : back)
                    (std::find(now.begin(), now.end(), c) != now.end() ? r.returned : r.removed).push_back(c);
            }
        }
        if (story && r.ok) {  // keepWorn picks the game's own from these when they go back
            Stripped& st = g_ownStripped[who == "Jason" ? 1 : 2];
            if (st.after != wornItems(target)) st.was.clear();  // a second Take Off Everything in a row keeps the first one's
            for (const metaped::Worn& x : before)
                if (x.item && std::none_of(st.was.begin(), st.was.end(), [&](const metaped::Worn& y) { return y.item == x.item; })) st.was.push_back(x);
            st.after = wornItems(target);
        }
        if (r.ok && !r.requested.empty()) lookReplaced(target);  // a Character Look on them is gone with the clothes (#40)
        if (r.ok && story && wearlook::active()) {  // 0.13.1: in a look from Wear Their Look, kept off the look
            const std::vector<metaped::Worn> after = everyPiece(target);
            for (const metaped::Worn& x : before)
                if (x.item && std::none_of(after.begin(), after.end(), [&x](const metaped::Worn& y) { return y.item == x.item; }))
                    wearlook::pieceOff(target, x.item);
        }
        util::log("wardrobe: take off everything on %s had [%s]", who.c_str(), metaped::list(r.seen).c_str());
        util::log("wardrobe: take off everything on %s: %s; body layers %s%s; asked %zu [%s], off %zu, back %zu [%s], left on %zu [%s]%s%s",
                  who.c_str(), r.ok ? "ran" : "failed", r.base ? "there" : r.bodyAssumed ? "not listed (story character)" : "missing", r.base && !r.baseKept ? " (GONE afterwards)" : "",
                  r.requested.size(), metaped::list(r.requested).c_str(), r.removed.size(), r.returned.size(), metaped::list(r.returned).c_str(),
                  r.leftOn.size(), metaped::list(r.leftOn).c_str(), r.why.empty() ? "" : ": ", r.why.c_str());
        if (!r.ok) return util::notify(i18n::tr("Couldn't take %s's clothes off: %s").c_str(), i18n::tr(who).c_str(), i18n::tr(r.why).c_str());
        const int off = int(r.removed.size()), back = int(r.returned.size());
        if (r.requested.empty())
            util::notify(i18n::tr(r.leftOn.empty() ? "%s isn't wearing anything that comes off" : "%s has no body under its clothes: only accessories come off, and it wears none").c_str(),
                         i18n::tr(who).c_str());
        else if (!back)
            util::notify(i18n::tr("%s: %d piece%s off%s").c_str(), i18n::tr(who).c_str(), off, i18n::plural(off), (r.base || r.bodyAssumed ? std::string() : " " + i18n::tr("(accessories only: this model has no body under its clothes)")).c_str());
        else
            util::notify(i18n::tr("%s: %d piece%s off, %d put back by the game (%s)").c_str(), i18n::tr(who).c_str(), off, i18n::plural(off), back, metaped::list(r.returned).c_str());
        ui::refresh();
    });
}
// The Stay Undressed toggle: on strips now (the same job as Take Off Everything) and keeps checking from then on.
void keepToggled() {
    std::string why;
    if (g_keep && !metaped::supported(&why)) {
        g_keep = false;
        util::notify(i18n::tr("Stay Undressed: %s").c_str(), i18n::tr(why).c_str());
        return;
    }
    if (g_keep && leftAlone(game::me())) return void(g_keep = false);
    if (g_keep) {
        g_keepNext = 0, g_keepWin = 0, g_keepCount = 0, g_keepPed = Ped();
        util::notify(i18n::tr("Stay Undressed on: clothes that come back are taken off again").c_str());
        takeAll();
    } else {
        util::notify(i18n::tr("Stay Undressed off: Put Clothes Back dresses you").c_str());
    }
}
// Put Clothes Back: Jason or Lucia dressed in place in what the wardrobe says they wear (a respawn only when that fails).
// A wardrobe change would be undone by Wear Their Look's watcher (it puts the character's look back): say so instead.
bool wearingLook() {
    if (!wearlook::active()) return false;
    util::notify(i18n::tr("%s is wearing %s's look (Wear Their Look): Revert it first in Model Changer > Wear Their Look, or pick another of their looks there").c_str(),
                 whoLabel().c_str(), models::prettyName(peds::nameOf(wearlook::model())).c_str());
    return true;
}
void putBack() {
    g_shoeless = false;
    // 0.13.1: in a look from Wear Their Look, the clothes to put back are the look's own: your changes to it dropped
    if (wearlook::active()) return wearlook::resetLook();
    beforeStoryChange("Put Clothes Back");  // 0.12.0
    keepOff("you asked for the clothes back");  // even for a model that can't be dressed from here: the intent is clear
    const Ped target = game::me();
    const std::string who = controlledName(target);
    if (who != "Jason" && who != "Lucia")
        return util::notify(i18n::tr("%s isn't a story character: pick the model again in Model Changer to dress it").c_str(), i18n::tr(who).c_str());
    const int forWho = who == "Jason" ? 1 : 2;  // the wardrobe of the character you are, whatever the Character row says
    jobs::post(i18n::tr("Putting clothes back").c_str(), [forWho, who] {
        const int keepWho = g_who;
        g_who = forWho;
        // 0.14.0 (#83): after Take Off Everything, exactly what they wore then (the outfit kept, worn 1:1). A piece the game
        // wouldn't put back keeps the set for another press.
        Dressing& d = dressing(forWho);
        if (!d.undressed.empty() && alive(persPed())) {
            const std::string list = d.undressed;
            wearOutfit(list, i18n::tr("the clothes from before Take Off Everything"), ++g_outfitPress, true);
            const Ped sp = persPed();
            std::vector<metaped::Worn> left = alive(sp) ? setMissing(sp, d, itemsOf(everyPiece(sp))) : d.set;
            if (!left.empty() && alive(sp)) {
                // A piece no key could be built for: the game's own dressing, given everything on them and those (#83, in game:
                // Lucia's top, outside the catalog, went back on this way)
                std::vector<uint32_t> items, missing, over;
                std::vector<metaped::Worn> ways = everyPiece(sp);
                ways.insert(ways.end(), left.begin(), left.end());
                for (const Piece& q : piecesOn(sp)) items.push_back(q.item);
                for (const metaped::Worn& x : left) items.push_back(x.item), missing.push_back(x.item);
                std::vector<metaped::Component> before, after;
                std::string why;
                if (metaped::look(sp, &before, &why) && metaped::dress(sp, items, &why, &over, spareOf(items, missing), stylesOf(ways, true))) {
                    const double builtAt = util::now();
                    settle(sp, before, &after);
                    wearLeft(sp, over, builtAt);
                    const size_t was = left.size();
                    left = setMissing(sp, d, itemsOf(everyPiece(sp)));
                    util::log("wardrobe: %s: %zu kept piece%s put on by the game's dressing, %zu still off", who.c_str(), was, was == 1 ? "" : "s", left.size());
                    if (left.empty())
                        util::notify(i18n::tr("%s: %s, exactly as saved").c_str(), i18n::tr(who).c_str(), i18n::tr("the clothes from before Take Off Everything").c_str());
                } else {
                    util::log("wardrobe: %s: the game's dressing for the kept pieces: %s", who.c_str(), why.c_str());
                }
            }
            d.off.clear();
            if (left.empty()) d.undressed.clear(), d.set.clear();
            else util::log("wardrobe: %s: %zu kept piece%s not back on [%s]: kept for another Put Clothes Back", who.c_str(), left.size(),
                           left.size() == 1 ? "" : "s", pieceList(left).c_str());
            saveDressing(forWho);
            g_ownStripped.erase(forWho);  // the kept outfit had the game's own pieces too
            if (g_keptBare[forWho] && alive(sp) && failsafe::health(sp, forWho == 1) != 0 && keepInSave(sp, forWho == 1 ? kJason : kLucia))
                g_keptBare[forWho] = false;  // 0.13.1: dressed again in the outfit the game keeps, for the next save
            g_who = keepWho;
            return ui::refresh();
        }
        // 0.12.0 (TheAngryPenguin's report): the game's own accessories stay on, and the ones Take Off Everything took off
        // come back; the build only knows the wardrobe's. A Character Look Kerosene put on is still replaced whole (#40).
        const Ped wasOn = persPed();
        std::vector<metaped::Worn> was = alive(wasOn) ? everyPiece(wasOn) : std::vector<metaped::Worn>{};
        const std::vector<uint32_t> wasLook = alive(wasOn) ? shownLookItems(wasOn) : std::vector<uint32_t>{};
        if (auto st = g_ownStripped.find(forWho); st != g_ownStripped.end() && alive(wasOn) && st->second.after == wornItems(wasOn))
            for (const metaped::Worn& x : st->second.was)
                if (std::none_of(was.begin(), was.end(), [&](const metaped::Worn& y) { return y.item == x.item; })) was.push_back(x);
        std::vector<uint32_t> liveKeep;  // and the pieces put on with Kerosene outside the wardrobe (#75), as a change keeps them
        for (const auto& [it, ct] : storyLivePieces())
            if (std::find(wasLook.begin(), wasLook.end(), it) == wasLook.end()) liveKeep.push_back(it);
        g_dressAt = 0;
        const Look look = finishLook(true, {}, {});
        const double builtAt = look == Look::Respawned ? util::now() : g_dressAt;
        if (builtAt > 0 && (look == Look::Live || look == Look::Respawned) && alive(persPed())) {
            if (!liveKeep.empty()) dressStoryLive(persPed(), liveKeep, whoLabel(), builtAt);
            keepWorn(persPed(), was, [&](const metaped::Worn& x) { return std::find(wasLook.begin(), wasLook.end(), x.item) != wasLook.end(); }, builtAt, true);
            g_ownStripped.erase(forWho);
        }
        if (g_keptBare[forWho] && look != Look::Failed && alive(persPed()) && failsafe::health(persPed(), forWho == 1) != 0) {
            // 0.13.1: their kept outfit was written undressed (Take Off Everything): dressed again in it, for the next save
            if (keepInSave(persPed(), forWho == 1 ? kJason : kLucia)) g_keptBare[forWho] = false;
        }
        if (look != Look::Failed) forgetDressing(who);  // dressed again: Wearing Now's Off rows are cleared (#83)
        g_who = keepWho;
        if (look == Look::Failed) util::notify(i18n::tr("%s: couldn't dress the character: %s").c_str(), i18n::tr(who).c_str(), i18n::tr(g_lookWhy).c_str());
        else util::notify(i18n::tr("%s is dressed again").c_str(), i18n::tr(who).c_str());
        ui::refresh();
    });
}
// 0.12.1: whether a hash kept as the story outfit (<lead>_story) can be one. A piece Kerosene gave this session, a catalog
// piece outside Outfits & Uniforms, or a piece in one of the character's saved outfits can't (a give left it as the
// outfit override, see g_given); those were kept by mistake before 0.12.1.
bool storyOutfitHash(uint32_t h, const util::Ini& ini) {
    if (!h || g_given.count(h)) return false;
    if (const CatItem* c = catalog(h)) return std::string(kCats[c->cat].name) == "Outfits & Uniforms";
    const std::string me = whoMale() ? "jason_" : "lucia_";
    const std::string id = util::fmt("%08X", h);
    for (int n = 0; n <= 200; ++n) {
        const std::string v = ini.get(n ? me + std::to_string(n) : me + "original");
        if (v.empty()) continue;
        for (const std::string& t : util::split(v, ','))
            if (t == id || t == "live:" + id || t.rfind("live:" + id + ":", 0) == 0 || t.rfind("=" + id + ":", 0) == 0) return false;
    }
    return true;
}
void restoreStoryOutfit() {
    g_shoeless = false;
    beforeStoryChange("Restore Story Outfit");  // 0.12.0
    keepOff("you restored the story outfit");
    forgetDressing(whoName());  // 0.14.0 (#83): dressed again
    jobs::post("Restoring the story outfit", [] {
        // 0.11.0: a look from Wear Their Look comes off first, and stays off. Left on, Keep It On put it straight back a
        // second after the story outfit went on (in game, 2026-12-11: three presses, the look back each time).
        util::Ini ini;
        ini.load(outfitsPath());
        const std::string saved = ini.get(storyKey());  // read before the look comes off (nothing it holds is kept as this)
        bool lookOff = false;
        if (wearlook::active()) lookOff = wearlook::takeOff(nullptr, true) == 1;
        if (saved.empty() && lookOff) {
            util::notify(i18n::tr("Wear Their Look is off: %s is back in their own look").c_str(), whoLabel().c_str());
            return ui::refresh();
        }
        if (saved.empty()) {
            // The usual reason someone presses this: they look like another character. That's a worn look or a model,
            // not a story outfit, and Restore Original Character takes either off.
            if (wearlook::anyOn() || game::transformed())
                return util::notify("That's a character's look, not a story outfit: Model Changer > Restore Original Character takes it off");
            return util::notify("No story outfit was replaced yet");
        }
        const uint32_t outfit = uint32_t(strtoul(saved.c_str(), nullptr, 16));
        if (!storyOutfitHash(outfit, ini)) {  // 0.12.1: a piece kept as the story outfit by mistake (see g_given)
            util::log("wardrobe: %s's story outfit %08X is a piece (a give left it as the override): forgotten", whoName(), outfit);
            ini.set(storyKey(), "");
            saveOutfits(ini);
            return util::notify("No story outfit was replaced yet");
        }
        vh::invoke<void>(kSetOutfit, charHash(), outfit);
        // Dressed in place: the clothes off, then the game dresses the character in the outfit (an item bundle). If that
        // shows nothing, the respawn (the game dresses a respawned story character in its story outfit).
        bool built = false;
        const Ped p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(charHash()));
        std::vector<metaped::Component> before, after;
        if (reload() && game::exists(p) && metaped::canDress(nullptr) && metaped::look(p, &before, nullptr)) {
            const metaped::StripResult strip = metaped::plan(metaped::cats(before), true);
            if (strip.requested.empty() || metaped::remove(p, strip.requested, nullptr)) {
                WAIT(100);
                metaped::look(p, &before, nullptr);
                if (metaped::dress(p, {outfit}, nullptr)) built = settle(p, before, &after) && metaped::clothing(metaped::cats(after)) > 0;
                if (!built && metaped::dress(p, {}, nullptr)) settle(p, before, &after);  // never leave them undressed
            }
        }
        if (game::exists(p)) lookReplaced(p);  // the story outfit took the place of a Character Look (#40)
        util::log("wardrobe: story outfit %08X in place: %s", outfit, built ? "ok" : "didn't show, respawning");
        if (!built) built = game::rebuildStoryCharacter(charHash());
        reload();
        util::notify(i18n::tr(built ? "%s is back in the story outfit" : "%s: the story outfit was set, but the character couldn't be dressed").c_str(), whoLabel().c_str());
        ui::refresh();
    });
}

void search(int menuId) {
    ui::textInput("Search (part of a name or colour):", ui::get(menuId).filter, [menuId](const std::string& s) {
        ui::get(menuId).filter = s;
        ui::refresh();
    });
}

void header(ui::Menu& m) {
    if (!g_cOk) {
        m.info("Wardrobe", g_cWhy.empty() ? "Not read yet." : g_cWhy, [] { return i18n::tr("unavailable"); });
    }
}

void addCategories(ui::Menu& m, int group) {
    std::vector<int> count(size_t(kCatCount), 0), have(size_t(kCatCount), 0);  // one pass over the catalog
    std::vector<uint32_t> live;  // on the live look: listed whatever their gender, as the category page lists them
    for (const auto& [item, cat] : storyLivePieces()) live.push_back(item);
    for (int i = 0; i < kItemCount; ++i) {
        const CatItem& it = kItems[i];
        if (it.cat >= kCatCount || kCats[it.cat].group != group || isBody(it.id)) continue;
        if (!fits(it)) {  // the other gender's piece: only when it's on (a dress Jason got from the #76 bug must be findable)
            const Owned* o = owned(it.id);
            if (!(o && o->worn) && std::find(live.begin(), live.end(), it.id) == live.end()) continue;
        }
        ++count[it.cat];
        have[it.cat] += owned(it.id) ? 1 : 0;
    }
    for (int c = 0; c < kCatCount; ++c) {
        if (kCats[c].group != group) continue;
        const int n = count[size_t(c)], own = have[size_t(c)];
        if (!n || (g_ownedOnly && !own)) continue;
        // Merge categories with the same name (two "Other" types).
        bool dup = false;
        for (int d = 0; d < c; ++d) dup |= kCats[d].group == group && std::string(kCats[d].name) == kCats[c].name;
        if (dup) continue;
        const int ci = c;
        std::string worn = wornIn(c);
        m.link(catTitle(c, g_male == 1), g_catMenu,
               util::fmt("%d items, %d in the wardrobe. Wearing: %s", n, own, worn.empty() ? i18n::tr("nothing").c_str() : worn.c_str()),
               [ci] { g_cat = ci; ui::get(g_catMenu).filter.clear(); })
            .val([n, own] { return g_ownedOnly ? util::fmt("%d", own) : util::fmt("%d", n); });
    }
}

// ---- One wardrobe for any ped (0.10.0, GitHub issue #1) -------------------------------------------------------------
// Jason and Lucia dress from their wardrobe (above). Every other ped (an NPC, a ped you spawned, a model you became in
// Peds) has no wardrobe: its look is a list of MetaPed pieces, so this side works on that list directly, through the
// game's own code (metaped.cpp, nvianin's path from issue #1):
//   - Wearing Now reads every piece (item, category, and its key from the game's record of it) and takes one off by
//     its item (RemoveMetaPedItem);
//   - a piece goes on after the game loaded it (key, request, poll), with what it covers taken off first;
//   - before Kerosene's first change to a ped its look is saved (keys), so Put Clothes Back can put it back exactly;
//   - outfits are lists of keys per model name; Dress Like Me copies keys from one ped to another.
// Whose look: the ped you control (Wardrobe, followed through model changes) or the NPC Inspector's ped. Per-ped state
// is keyed by the ped's handle and checked against its model, and dropped when the ped is gone.
enum class Live { Self, Npc, Story };  // Story (#40): Jason's or Lucia's own ped, from their Wardrobe page
Live g_liveMode = Live::Self;
Ped g_npc;                     // the NPC Inspector's ped, for Live::Npc
int g_liveMenu = -1, g_liveWearing = -1, g_liveClothing = -1, g_liveBody = -1, g_liveCat = -1, g_liveOutfits = -1, g_liveLooks = -1;
int g_outfitSave = -1, g_outfitRename = -1, g_outfitDelete = -1;
// Extra Pieces (0.11.0): the pieces outside the catalog, grouped (a category, -2 story outfit pieces, -3 phone cases,
// -1 the kit pieces the game's tables don't place), for Jason / Lucia (g_extraStory) or the live pages' ped.
int g_extraMenu = -1, g_extraCat = -1, g_extraGroup = -1;
bool g_extraStory = false;
int g_liveCatIdx = 0;
bool g_liveAllGenders = false;
bool g_liveKeep = false;       // the NPC Stay Undressed row (a copy of the ped's state: entries can be dropped)
Ped g_lastMe;                  // the ped you control, last time the menus looked (a model change refreshes them)
constexpr double kLoadWait = 6.0;        // seconds for one piece to load
constexpr double kLoadWaitMany = 10.0;   // for an outfit
// An extra piece (0.12.0): all the items it can go on by are asked for together, and this is the wait for all of them.
// In game (Vodka, 2026-12-13) every key that loaded did in under a second and the ones that didn't never did in 6 s, so
// 6 s per key (and 3 s per other item, one after another) only kept the job queue blocked. Since the kit pins, a key
// whose item the game doesn't know is never asked for, so only known pieces wait: 6 s for all of a pick's items together,
// as a piece from a kit just registered can be the first read of its files from disk.
constexpr double kLoadWaitExtra = 6.0;
constexpr double kLoadGrace = 1.5;       // once one of its items is in, how much longer the better ones get (they are asked again each second)
constexpr int kOutfitSlots = 15;  // saved outfits of any model (slot.N) and each story character's (jason_N): at first
constexpr int kMoreSlots = 5, kMostSlots = 200;  // Add More Slots adds 5, up to 200 (0.11.0)

struct Saved { uint32_t item = 0, cat = 0; metaped::PieceKey key; bool keyed = false; };
struct PedState {
    Ped ped;
    uint64_t model = 0;
    bool snapped = false;
    std::vector<Saved> original;    // the look before Kerosene's first change
    std::vector<uint32_t> added;    // pieces Kerosene put on (shown as such in Wearing Now)
    bool keep = false;              // Stay Undressed for this NPC (you: g_keep)
    int look = -1;                  // the character look Kerosene last put on it (looks.cpp; -1 none since)
    int originalLook = -1;          // the character look it wore before Kerosene's first change, when known (-1 not known)
    double keepNext = 0, keepWin = 0;
    int keepCount = 0;
    // 0.12.1: the costume set Kerosene put on (dressCostume): its suit, the head that went on with it, and what the head
    // took the place of (a mask, a balaclava, a hat), put back when the set comes off
    uint32_t costume = 0, costumeHead = 0;
    std::vector<metaped::Worn> underCostume;
    // 0.14.1 (#317): the pack each piece outside the catalog went on in (item it went on by -> pack). The game's record
    // holds no key for most of them, so this is the only place the style is known: saved outfits keep it (live:ITEM:PACK).
    std::map<uint32_t, uint32_t> packs;
};
// By the whole ped handle (std::map: a toggle keeps a pointer to an entry's keep). Not by its first half alone: in this
// build that half is the same for every ped of a session (2026-12-09), so all peds shared one state and each ped
// touched (a Saved NPCs helper too) wiped the last one's: the look Kerosene put on, the clothes to put back.
using PedKey = std::pair<uint64_t, uint64_t>;
inline PedKey pedKey(const Ped& p) { return {p.a, p.b}; }
std::map<PedKey, PedState> g_peds;
double g_pedsClean = 0;

Ped liveTarget() { return g_liveMode == Live::Self ? game::me() : g_liveMode == Live::Story ? persPed() : g_npc; }
bool alive(const Ped& p) { return game::exists(p) && !PED::IS_PED_DEAD_OR_DYING(p, TRUE); }
bool storyPedNow(const Ped& p) {
    const std::string n = controlledName(p);
    return n == "Jason" || n == "Lucia";
}
std::string pedLabel(const Ped& p) {
    if (!game::exists(p)) return i18n::tr("none");
    const std::string n = controlledName(p);
    return n == "Jason" || n == "Lucia" ? i18n::name("category", n.c_str(), n) : models::prettyName(n);
}
PedState& stateOf(const Ped& p) {
    PedState& st = g_peds[pedKey(p)];
    const uint64_t m = game::modelOf(p);
    if (st.model != m || st.ped != p) {  // a new ped in a reused handle, or a model change: start again
        st = PedState{};
        st.ped = p;
        st.model = m;
    }
    return st;
}
std::vector<uint32_t>& addedOn(const Ped& p) { return stateOf(p).added; }
uint32_t packOn(const Ped& p, uint32_t item) {  // read without making a state for the ped
    const auto it = g_peds.find(pedKey(p));
    if (it == g_peds.end() || it->second.ped != p || it->second.model != game::modelOf(p)) return 0;
    const auto k = it->second.packs.find(item);
    return k == it->second.packs.end() ? 0 : k->second;
}
// The character look Kerosene last put on p, -1 none (read without making a state for the ped).
int lastLook(const Ped& p) {
    const auto it = g_peds.find(pedKey(p));
    return it != g_peds.end() && it->second.ped == p && it->second.model == game::modelOf(p) ? it->second.look : -1;
}

// The body of the ped the pages work on, read once per ped (not once per catalog item): its gender as the game's key
// builder takes it (0 / 1; -1 unknown), and IS_PED_MALE for the catalog's gender tags when that's unknown.
Ped g_gPed;
uint64_t g_gModel = 0;
bool g_gMale = true;
int g_gKey = -1;
int g_countsFor = -1;
std::vector<int> g_counts;
struct Body { bool male; int key; };
Body liveBody() {
    const Ped p = liveTarget();
    if (!game::exists(p)) return {true, -1};
    const uint64_t m = game::modelOf(p);
    if (p != g_gPed || m != g_gModel) {
        g_gPed = p;
        g_gModel = m;
        g_gMale = PED::IS_PED_MALE(p) != FALSE;
        g_gKey = metaped::bodyGender(p);
    }
    return {g_gMale, g_gKey};
}
// Which catalog pieces have a version for a body (by key gender): the game's key builder, once per gender per session.
// The catalog's own gender tags miss most cosmetics (hair and brow colours have none), so this is what the lists use.
const std::vector<char>* versions(int key) {
    static std::vector<char> v[2];
    static bool done[2] = {false, false};
    if (key < 0 || key > 1) return nullptr;
    if (!done[key]) {
        if (!metaped::canWear(nullptr)) return nullptr;
        v[key].assign(size_t(kItemCount), 0);
        int n = 0;
        for (int i = 0; i < kItemCount; ++i) n += v[key][size_t(i)] = metaped::itemFits(kItems[i].id, key) == 1;
        done[key] = true;
        util::log("wardrobe: %d of %d catalog pieces have a version for body %d", n, kItemCount, key);
    }
    return &v[key];
}
bool fitsBody(int i, const Body& b) { return g_liveAllGenders || genderFits(kItems[i], b.male, b.key); }  // as fits() (#76)
const std::vector<int>& liveCounts(const Body& b) {
    const int key = (b.male ? 1 : 0) | (g_liveAllGenders ? 2 : 0) | ((b.key + 1) << 2);
    if (key != g_countsFor) {
        g_countsFor = key;
        g_counts.assign(size_t(kCatCount), 0);
        for (int i = 0; i < kItemCount; ++i)
            if (kItems[i].cat < kCatCount && fitsBody(i, b) && !isBody(kItems[i].id)) ++g_counts[kItems[i].cat];
    }
    return g_counts;
}

// A piece's name: the catalog's, else its category ("jackets piece 0x12345678").
std::string pieceName(uint32_t item, uint32_t cat) {
    if (const CatItem* c = catalog(item)) return label(*c);
    if (const ExtraItem* x = extra(item)) return xlabel(*x);
    std::string n = metaped::name(cat);
    for (const char* pre : {"proxy", "alt"})
        if (n.rfind(pre, 0) == 0 && n.size() > strlen(pre)) n = n.substr(strlen(pre));
    return util::fmt(i18n::tr("%s piece %08X").c_str(), n.c_str(), item);
}

// What a ped wears, one row per piece (the game's alt / proxy copies of a piece share its item), body and face left out.
// Only clothing, accessories, hair and beards (metaped::listable), catalog pieces, and pieces Kerosene put on: a piece in
// a category Kerosene doesn't know may be part of the body (0.10.0: in game, 2026-12-08, cs_mandy's skin parts were
// listed here, and taking one off left a hole in her), so it's never offered, taken off, saved or copied.
std::vector<Piece> piecesOn(const Ped& p, std::string* why) {
    std::vector<Piece> out;
    std::vector<metaped::Worn> w;
    if (!metaped::worn(p, &w, why)) return out;
    const auto st = g_peds.find(pedKey(p));
    const std::vector<uint32_t>* added = st != g_peds.end() && st->second.ped == p ? &st->second.added : nullptr;
    for (const metaped::Worn& x : w) {
        if (!x.item || metaped::bodyPart(x.cat)) continue;
        if (!metaped::listable(x.cat) && !catalog(x.item) && !(added && std::find(added->begin(), added->end(), x.item) != added->end())) continue;
        bool dup = false;
        for (Piece& q : out)
            if (q.item == x.item) {
                dup = true;
                if (!q.keyed && x.keyAt >= 0) q.key = x.key, q.keyed = true;
            }
        if (!dup) out.push_back({x.item, x.cat, x.key, x.keyAt >= 0});
    }
    return out;
}
std::vector<Piece> piecesUnlisted(const Ped& p, int* bodyParts) {
    std::vector<Piece> out;
    if (bodyParts) *bodyParts = 0;
    std::vector<metaped::Worn> w;
    if (!metaped::worn(p, &w, nullptr)) return out;
    const auto st = g_peds.find(pedKey(p));
    const std::vector<uint32_t>* added = st != g_peds.end() && st->second.ped == p ? &st->second.added : nullptr;
    for (const metaped::Worn& x : w) {
        if (metaped::bodyPart(x.cat)) { if (bodyParts) ++*bodyParts; continue; }
        if (!x.item || metaped::listable(x.cat) || catalog(x.item) || (added && std::find(added->begin(), added->end(), x.item) != added->end())) continue;
        bool dup = false;
        for (const Piece& q : out) dup = dup || q.item == x.item;
        if (!dup) out.push_back({x.item, x.cat, x.key, x.keyAt >= 0});
    }
    return out;
}

// The pieces each character look of a model was seen to put on (items, sorted), learned whenever Kerosene puts a look
// on. A story model's own pieces have no key the game keeps (in game, 2026-12-08: cs_mandy's 34 pieces, none keyed), so
// they can't be put back one by one; Put Clothes Back puts such a ped back into the look it wore instead (0.10.0).
std::map<uint64_t, std::map<int, std::vector<uint32_t>>> g_lookItems;  // model key -> look -> its items
std::vector<uint32_t> itemSet(std::vector<uint32_t> v) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
    return v;
}
int knownLook(uint64_t model, const std::vector<uint32_t>& items) {
    const auto m = g_lookItems.find(model);
    if (m == g_lookItems.end() || items.empty()) return -1;
    const std::vector<uint32_t> want = itemSet(items);
    for (const auto& [look, have] : m->second)
        if (have == want) return look;
    return -1;
}
std::vector<uint32_t> originalItems(const PedState& st) {
    std::vector<uint32_t> v;
    for (const Saved& s : st.original) v.push_back(s.item);
    return v;
}

// Before Kerosene's first change to a ped: remember its look (Put Clothes Back).
void snapshot(const Ped& p) {
    PedState& st = stateOf(p);
    if (st.snapped) return;
    std::string why;
    const std::vector<Piece> on = piecesOn(p, &why);
    if (on.empty() && !why.empty()) return;  // unreadable now: try again at the next change
    st.original.clear();
    int keyed = 0;
    for (const Piece& q : on) {
        st.original.push_back({q.item, q.cat, q.key, q.keyed});
        keyed += q.keyed;
    }
    st.snapped = true;
    st.originalLook = knownLook(st.model, originalItems(st));
    util::log("wardrobe: saved the look of %s: %zu pieces, %d with their own key%s", pedLabel(p).c_str(), on.size(), keyed,
              st.originalLook >= 0 ? util::fmt(", its look %d", st.originalLook).c_str() : "");
}

// Every LOD, as the game's own StreamAndEquipItem asks for it (key byte 10).
metaped::PieceKey allLods(metaped::PieceKey k) {
    k.hi = (k.hi & ~0x00FF0000u) | 0x000F0000u;
    return k;
}
// Extra Pieces picks (0.12.0): the newest pick, and the one the running job is for (0: not a pick, never cancelled). A
// pick made while another still waits for the game to load supersedes it: the older one stops waiting and says nothing.
unsigned g_pickGen = 0, g_jobPick = 0;
struct Pick { PedKey ped; uint32_t id = 0, pack = 0; unsigned gen = 0; bool active = false; };
Pick g_pick;  // the newest pick, while its job is queued or running
bool superseded() { return g_jobPick && g_jobPick != g_pickGen; }
// Keys of extra pieces the game didn't load within the wait this session (0.12.0): picked again, such a piece is only
// checked and asked for once, not waited for (in game, the same costume picked again waited 6 s each time).
std::set<std::pair<uint64_t, uint32_t>> g_neverLoaded;
inline std::pair<uint64_t, uint32_t> keyId(const metaped::PieceKey& k) { return {k.lo, k.hi}; }

// Worker fiber: ask the game for every key, then wait (polling every 100 ms) until all are loaded or `limit` passes.
// Kit pins (0.12.0, in game on Vodka and in the 1.0.2.1 executable, research/wardrobe/NOTES.md): the game knows a piece
// outside the catalog only while a kit that defines it is registered: its global kit (character_kits_streamed.zmt, always
// in: the catalog and about a third of the NPC kit pieces) or the kit of a ped model in use. Asking for a piece's key
// doesn't bring its kit in; the request is taken and its entry fails for good ("not loaded after 6 s"). So before a key is
// asked for, its item is checked with the game's key builder and, when the game doesn't know it, a kit that defines it is
// registered by asking for look 0 of that kit's ped model, the way a ped of that model does. The kit stays registered
// while it's asked for again every few seconds (pinTick), so what was put on can be put on again.
constexpr double kPinWait = 8.0;    // seconds for one model's kit to come in (the first read is from disk)
constexpr double kPinTotal = 12.0;  // for all of an item's models
constexpr double kPinKeep = 3.0;    // a pinned kit is asked for again this often
constexpr size_t kPinMax = 24;      // pins kept (the least recently used goes)
constexpr double kPinIdle = 120.0;  // a pin none of whose pieces is on a ped Kerosene dressed for this long is let go
constexpr double kPinCheck = 10.0;  // how often that is looked at (one read of the pieces of each such ped)
constexpr size_t kPinItems = 64;    // pieces remembered per pin (the newest)
// items: the pieces it was pinned for (a kit defines many; only these are looked for on the peds). used: when one of them
// was last seen on a ped Kerosene dressed (or the pin was asked for).
struct Pin { uint64_t model; double used, nextAsk; std::vector<uint32_t> items; };
std::vector<Pin> g_pins;
double g_pinCheckAt = 0;
std::string g_kitNote;  // why the last piece's kit didn't come in, for wearOnPed's message (worker fiber)
void keepPin(uint64_t model, uint32_t item) {
    const double now = util::now();
    for (Pin& x : g_pins)
        if (x.model == model) {
            x.used = now;
            if (std::find(x.items.begin(), x.items.end(), item) == x.items.end()) x.items.push_back(item);
            if (x.items.size() > kPinItems) x.items.erase(x.items.begin());
            return;
        }
    if (g_pins.size() >= kPinMax)
        g_pins.erase(std::min_element(g_pins.begin(), g_pins.end(), [](const Pin& a, const Pin& b) { return a.used < b.used; }));
    g_pins.push_back({model, now, now + kPinKeep, {item}});
}
// UI fiber, every frame: the pinned kits asked for again, so the game keeps them registered. A model the game no longer
// has (0) is let go; the loader switched off (-1) lets every pin go (nothing more can be asked for this session).
void pinTick(double now) {
    for (size_t i = 0; i < g_pins.size();) {
        Pin& x = g_pins[i];
        if (now < x.nextAsk) { ++i; continue; }
        x.nextAsk = now + kPinKeep;
        std::string why;
        const int r = looks::pinKit(x.model, &why);
        if (r > 0) { ++i; continue; }
        util::log("wardrobe: kit pin for model %016llX let go: %s", (unsigned long long)x.model, why.c_str());
        if (r < 0) { g_pins.clear(); break; }
        g_pins.erase(g_pins.begin() + std::ptrdiff_t(i));
    }
}
// UI fiber, every kPinCheck seconds while a kit is pinned: a pin is kept while one of its pieces is on you or on a ped
// Kerosene dressed (read off the ped; Kerosene's own record of what it put on when the ped can't be read). One that
// hasn't been needed for kPinIdle is let go, so the game can drop that kit again: before, up to 24 kits stayed in memory
// and were asked for every 3 s for the rest of the session. Picked again, a piece pins its kit again.
void pinsInUse(double now) {
    if (g_pins.empty() || now < g_pinCheckAt) return;
    g_pinCheckAt = now + kPinCheck;
    std::vector<uint32_t> on;
    std::vector<metaped::Worn> w;
    auto read = [&](const Ped& p, const std::vector<uint32_t>* added) {
        if (metaped::worn(p, &w, nullptr)) {
            for (const metaped::Worn& x : w) if (x.item) on.push_back(x.item);
        } else if (added) {
            on.insert(on.end(), added->begin(), added->end());
        }
    };
    const Ped me = game::me();
    if (game::exists(me)) read(me, nullptr);
    for (const auto& [h, st] : g_peds)
        if (st.ped != me && game::exists(st.ped)) read(st.ped, &st.added);
    std::sort(on.begin(), on.end());
    for (size_t i = 0; i < g_pins.size();) {
        Pin& x = g_pins[i];
        if (std::any_of(x.items.begin(), x.items.end(), [&on](uint32_t it) { return std::binary_search(on.begin(), on.end(), it); })) x.used = now;
        if (now - x.used < kPinIdle) { ++i; continue; }
        util::log("wardrobe: kit pin for model %016llX let go: none of its %zu piece%s worn for %.0f s", (unsigned long long)x.model, x.items.size(),
                  x.items.size() == 1 ? "" : "s", now - x.used);
        g_pins.erase(g_pins.begin() + std::ptrdiff_t(i));
    }
}
void pinPieceKits(uint32_t item) {
    for (uint64_t m : kitPins(item))
        if (looks::pinKit(m) > 0) keepPin(m, item);
}
// A piece the game already knows because a pinned kit defines it: that pin is kept for it too.
void notePinned(uint32_t item) {
    if (g_pins.empty()) return;
    for (uint64_t m : kitPins(item))
        for (const Pin& x : g_pins)
            if (x.model == m) return keepPin(m, item);
}
// Worker fiber: true when the game knows `item` for body gender g, registering a kit that defines it first if it doesn't.
bool ensureKit(uint32_t item, int g, const Ped& p) {
    const int fits = metaped::itemFits(item, g);
    if (fits == 1) notePinned(item);
    if (fits != 0) return true;  // known (1), or the key builder can't be asked (-1): the load decides
    const std::vector<uint64_t> models = kitPins(item);
    if (models.empty()) {
        g_kitNote = "no NPC kit the game has defines it for this body";
        util::log("wardrobe: kit for %08X: the game doesn't know it for gender %d and no kit to register is listed", item, g);
        return false;
    }
    const double t0 = util::now();
    for (uint64_t model : models) {
        const double tm = util::now();
        double next = 0;
        int asks = 0;
        std::string why;
        while (util::now() - tm < kPinWait && util::now() - t0 < kPinTotal && game::exists(p) && !superseded()) {
            if (util::now() >= next) {
                const int r = looks::pinKit(model, &why);
                if (r <= 0) break;
                ++asks;
                next = util::now() + 1.0;
            }
            if (metaped::itemFits(item, g) == 1) {
                keepPin(model, item);
                // 0.14.1 (#317): a key of this item that didn't load before was asked for while the game didn't know it
                for (auto n = g_neverLoaded.begin(); n != g_neverLoaded.end();)
                    n = uint32_t(n->first) == item ? g_neverLoaded.erase(n) : std::next(n);
                util::log("wardrobe: kit for %08X: registered with model %016llX's kit in %.1f s (%d asks)", item, (unsigned long long)model,
                          util::now() - tm, asks);
                return true;
            }
            WAIT(100);
        }
        util::log("wardrobe: kit for %08X: model %016llX's kit didn't register it (%d asks, %.1f s)%s%s", item, (unsigned long long)model, asks,
                  util::now() - tm, why.empty() ? "" : ": ", why.c_str());
    }
    g_kitNote = metaped::noRoomAt() >= t0 ? metaped::kNoRoom : "the NPC kit it comes from didn't load";
    return false;
}
// 0.14.1 (#317): whether a key may be asked for now without spoiling it: a catalog piece, or an item the game knows for
// the key's body (a registered kit defines it), or one the key builder can't be asked about (the load decides, as in ensureKit).
bool gameKnows(const metaped::PieceKey& k) {
    const uint32_t item = uint32_t(k.lo);
    return catalog(item) || metaped::itemFits(item, int((k.hi & 0xFFu) >> 4)) != 0;
}
std::vector<char> loadAll(const std::vector<metaped::PieceKey>& keys, double limit, const Ped& p, int* asks) {
    std::vector<char> ok(keys.size(), 0), refused(keys.size(), 0);
    // pieces outside the catalog: their kit registered first, and a key the game can't know isn't asked for at all
    for (size_t i = 0; i < keys.size(); ++i) {
        const uint32_t item = uint32_t(keys[i].lo);
        if (catalog(item) || metaped::pieceLoaded(keys[i]) == 1) continue;
        if (!ensureKit(item, int((keys[i].hi & 0xFFu) >> 4), p)) refused[i] = 1;
    }
    const double t0 = util::now();
    double nextAsk = 0;
    // 0.15.5 (#551): the ones that are in too. A piece that has just come off stays in for a moment with no request holding
    // it, and was gone again before it went on (Infiexe, in game: Put Clothes Back left 2 to 5 of 9 off).
    for (size_t i = 0; i < keys.size(); ++i)
        if (!refused[i] && metaped::pieceLoaded(keys[i]) == 1) metaped::requestPiece(keys[i], nullptr);
    for (;;) {
        bool all = true;
        for (size_t i = 0; i < keys.size(); ++i) {
            if (ok[i] || refused[i]) continue;
            if (metaped::pieceLoaded(keys[i]) == 1) ok[i] = 1;
            else all = false;
        }
        if (all || util::now() - t0 >= limit || !game::exists(p) || superseded()) break;
        if (util::now() >= nextAsk) {
            for (size_t i = 0; i < keys.size(); ++i)
                if (!refused[i] && !metaped::requestPiece(keys[i], nullptr)) refused[i] = 1;  // in or not: they stay in till the last one is
            if (asks) ++*asks;
            nextAsk = util::now() + 1.0;
        }
        WAIT(100);
    }
    return ok;
}
// Worker fiber (0.12.0): an extra piece's keys, best first, asked for together. mode per key: 2 waited for up to `limit`
// seconds, 1 checked and asked for once (a key that didn't load earlier this session), 0 left out (tried already). It
// stops as soon as the best key that can still come is in, kLoadGrace after any key is in, or when the game refuses
// them all. *timedOut: the wait ran its whole length (the keys still out never came in time).
// Before any key is asked for, its NPC kit is registered (ensureKit, as loadAll does); a key whose kit didn't come in is
// never asked for (*kitless). A kit that didn't come in isn't waited for again for kKitRetry seconds. *kitSeconds: the
// time that took (not counted in `limit`: a kit's first read is from disk).
constexpr double kKitRetry = 60.0;
std::map<std::pair<uint32_t, int>, std::pair<double, std::string>> g_kitFailed;  // (item, gender) -> when, why
std::vector<char> loadBest(const std::vector<metaped::PieceKey>& keys, const std::vector<char>& mode, double limit, const Ped& p, int* asks, bool* timedOut,
                           std::vector<char>* kitless, double* kitSeconds) {
    std::vector<char> ok(keys.size(), 0), refused(keys.size(), 0);
    const double tk = util::now();
    kitless->assign(keys.size(), 0);
    for (size_t i = 0; i < keys.size(); ++i) {
        const uint32_t item = uint32_t(keys[i].lo);
        if (!mode[i] || catalog(item) || metaped::pieceLoaded(keys[i]) == 1) continue;
        const std::pair<uint32_t, int> kid{item, int((keys[i].hi & 0xFFu) >> 4)};
        auto failed = g_kitFailed.find(kid);
        if (failed != g_kitFailed.end() && util::now() - failed->second.first < kKitRetry && metaped::itemFits(item, kid.second) == 0) {
            g_kitNote = failed->second.second;
            refused[i] = (*kitless)[i] = 1;
            continue;
        }
        const std::string noteWas = g_kitNote;
        g_kitNote.clear();
        if (ensureKit(item, kid.second, p)) {
            g_kitFailed.erase(kid);
            g_kitNote = noteWas;
            continue;
        }
        refused[i] = (*kitless)[i] = 1;
        if (!superseded() && metaped::noRoomAt() < tk) {  // 0.15.5: a game with no room says nothing about the kit
            for (auto f = g_kitFailed.begin(); f != g_kitFailed.end();)  // the ones past their minute say nothing any more
                f = util::now() - f->second.first >= kKitRetry ? g_kitFailed.erase(f) : std::next(f);
            g_kitFailed[kid] = {util::now(), g_kitNote};
        }
        if (g_kitNote.empty()) g_kitNote = noteWas;
    }
    *kitSeconds = util::now() - tk;
    const double t0 = util::now();
    double nextAsk = 0, firstIn = -1;
    *timedOut = false;
    for (bool first = true;; first = false) {
        for (size_t i = 0; i < keys.size(); ++i)
            if (mode[i] && !ok[i] && !refused[i] && metaped::pieceLoaded(keys[i]) == 1) ok[i] = 1;
        size_t best = keys.size();  // the best key still in the running
        bool any = false, waiting = false;
        for (size_t i = 0; i < keys.size(); ++i) {
            if (!mode[i] || refused[i] || (!ok[i] && mode[i] == 1 && !first)) continue;
            any = any || ok[i];
            if (best == keys.size()) best = i;
            waiting = waiting || (!ok[i] && mode[i] == 2);
        }
        if (any && firstIn < 0) firstIn = util::now();
        if (best < keys.size() && ok[best]) break;  // held till it's on by wearPiece
        if (!first && !waiting) break;
        if (any && util::now() - firstIn >= kLoadGrace) break;
        if (util::now() - t0 >= limit) { *timedOut = true; break; }
        if (!game::exists(p) || superseded()) break;
        if (util::now() >= nextAsk) {
            for (size_t i = 0; i < keys.size(); ++i)
                if (mode[i] && !refused[i] && (ok[i] || mode[i] == 2 || first) && !metaped::requestPiece(keys[i], nullptr)) refused[i] = 1;
            if (asks) ++*asks;
            nextAsk = util::now() + 1.0;
        }
        WAIT(100);
    }
    return ok;
}
// Worker fiber: load these keys together and put them on p. Pieces that went on; *missing: the ones that didn't.
// *noRoom: the ones of those the game has no room for on p (0.15.5, #551).
int wearKeys(const Ped& p, const std::vector<metaped::PieceKey>& keys, std::vector<uint32_t>* missing, std::vector<uint32_t>* noRoom = nullptr) {
    std::vector<metaped::PieceKey> k;
    for (const metaped::PieceKey& x : keys) k.push_back(allLods(x));
    const std::vector<char> ok = loadAll(k, keys.size() > 1 ? kLoadWaitMany : kLoadWait, p, nullptr);
    int on = 0, left = 0;
    bool room = true;
    for (size_t i = 0; i < k.size(); ++i) {
        if (!game::exists(p)) break;
        const uint32_t item = uint32_t(k[i].lo);
        const bool fits = !ok[i] || !metaped::full(p, item) || (room && (room = metaped::waitRoom(p, item)));  // one wait for them all
        if (ok[i] && fits && metaped::wearPiece(p, k[i])) {
            ++on;
            WAIT(0);
        } else if (missing) {
            missing->push_back(item);
        }
        if (!fits) ++left;
        if (!fits && noRoom) noRoom->push_back(item);
    }
    if (left) util::log("wardrobe: %d of %zu pieces not put on: %d are on already, all the game can hold on one ped", left, k.size(), metaped::kMostPieces);
    return on;
}
// The categories a new piece takes the place of on this ped: clothing only over a body (or on Jason / Lucia),
// accessories always, and hair or a beard when the piece is one.
std::vector<uint32_t> coveredBy(const Ped& p, uint32_t id, bool story) {
    std::vector<uint32_t> off;
    std::vector<uint32_t> cats;
    if (!metaped::read(p, &cats, nullptr)) return off;
    const std::vector<uint32_t> removable = metaped::plan(cats, story).requested;
    const CatItem* c = catalog(id);
    const std::string catName = c ? kCats[c->parts].name : "";
    const bool hairPiece = catName == "Hairstyles" || catName == "Facial Hair";
    std::vector<uint32_t> parts = partsOf(id);
    if (hairPiece)
        for (const std::string& n : util::split(catName == "Hairstyles" ? "hair hairstrands" : "beard", ' '))
            for (const char* pre : {"", "alt", "proxy"}) parts.push_back(util::joaat((pre + n).c_str()));
    for (uint32_t cat : parts) {
        if (std::find(cats.begin(), cats.end(), cat) == cats.end() || std::find(off.begin(), off.end(), cat) != off.end()) continue;
        if (hairPiece || std::find(removable.begin(), removable.end(), cat) != removable.end()) off.push_back(cat);
    }
    return off;
}

// Worker fiber: one catalog piece onto p. quiet (#75: an outfit puts several on and reports once): no notifications.
// True when the game took the piece (whether or not it shows yet).
// The key of a piece outside the catalog (kExtras): the game's key builder only knows catalog items, so it's made the way
// the builder makes one (metaped.cpp: item, pack, (gender << 4) | 1, 0x04, every LOD, 0xFF) for p's body.
bool extraKey(const Ped& p, uint32_t id, uint32_t pack, metaped::PieceKey* k) {
    const ExtraItem* x = extra(id, pack);
    if (!x) return false;
    int g = metaped::bodyGender(p);
    if (g < 0) g = x->gender == 1 ? 1 : 0;
    // the item asked for: the row's own, or one of an NPC kit piece's other items (kKitAlts) that finds the same row
    k->lo = uint64_t(id) | (uint64_t(x->pack ? x->pack : 0x44E21C90u) << 32);
    // byte 9: 0x04, as in every key the game builds and keeps in its records (0x007A0E70 sets it; Vodka log 2026-12-13:
    // the catalog's keys FF0F0401), so a saved key and the one the game keeps for the piece match
    k->hi = uint32_t((g << 4) | 1) | (0x04u << 8) | (0x0Fu << 16) | (0xFFu << 24);
    k->gender = g;
    return true;
}
// 0.14.1: the Wardrobe category a piece on p is listed in (-1: none), and whether one piece of that category takes the
// place of another. The game files pieces of one Wardrobe category under different slots of its own: Boxers Underwear 3
// (style 4) goes into "shorts", its other styles into "undies". Replacing only within the game's slot left style 4 on
// under every other style picked after it (two pairs at once, and a pick that seemed to change nothing).
int wardrobeCat(const Ped& p, uint32_t item) {
    if (const CatItem* c = catalog(item)) return c->cat;
    const uint32_t pk = packOn(p, item);
    const ExtraItem* x = pk ? extra(item, pk) : nullptr;
    if (!x) x = extra(item);
    return x && x->cat >= 0 ? x->cat : -1;
}
bool oneAtATime(int cat) {
    if (cat < 0 || cat >= kCatCount || kCats[cat].group != 0) return false;  // hair, makeup, tattoos... (group 1) aren't clothing
    static const char* const stack[] = {"Necklaces & Chains", "Watches", "Bracelets", "Rings", "Bags", "Outfits & Uniforms", "Other"};
    for (const char* n : stack) if (std::string(kCats[cat].name) == n) return false;
    return true;
}
// 0.15.0 (#407 LynxFTG, #155 maxim2007m): a hair or brow colour put on another model went on (its slot held it) and the
// hair kept its colour. On the leads the look is built again as a whole after the change; anywhere else only the piece was
// swapped. So the ped is built again whole here too, and what the build drops goes back on by its key. On a look from Wear
// Their Look (in game, 22 Dec: five colours went into haircolor, none showed) it's the look's own build, as for clothes.
// settings.ini hair_colour_build=0 turns it off. Worker fiber.
bool g_colourBuild = true;
bool builtKey(const Ped& p, uint32_t item, metaped::PieceKey* k, uint32_t pack = 0);
std::vector<metaped::Worn> everyPiece(const Ped& p, bool* ok);
// Worker fiber: the pieces of `was` that aren't on p any more, back on. How many. Unlike putBackFree, also next to others
// in their category: they were on together.
int putBack(const Ped& p, const std::vector<metaped::Worn>& was) {
    if (!alive(p)) return 0;
    const std::vector<metaped::Worn> on = everyPiece(p, nullptr);
    std::vector<metaped::PieceKey> keys;
    for (metaped::Worn x : was) {
        if (!x.item || (metaped::buildPart(x.cat) && !(catalog(x.item) && !isBody(x.item))) || std::any_of(on.begin(), on.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) continue;
        if (x.keyAt >= 0 || builtKey(p, x.item, &x.key, styleOf(x))) keys.push_back(x.key);
    }
    return keys.empty() ? 0 : wearKeys(p, keys, nullptr);
}
// 0.15.5 (#551): the piece on p that catalog or extra piece id would take the place of, for a ped with no room for both
// at once (a new piece goes on beside the old one, which comes off after). item 0: none, or none that could go back on.
metaped::Worn placeOf(const Ped& p, uint32_t id, uint32_t pack) {
    std::vector<metaped::Worn> on;
    if (!metaped::worn(p, &on, nullptr)) return {};
    std::vector<uint32_t> cats;
    for (const metaped::Worn& x : on) cats.push_back(x.cat);
    const bool body = storyPedNow(p) || metaped::hasBody(cats);
    const std::vector<uint32_t> parts = partsOf(id);
    const ExtraItem* xi = catalog(id) ? nullptr : extra(id, pack);
    const int cat = xi && xi->cat >= 0 ? xi->cat : wardrobeCat(p, id);
    for (int round = 0; round < 2; ++round)  // the same slot of the game's first, then the same Wardrobe category
        for (metaped::Worn x : on) {
            if (!x.item || x.item == id || metaped::bodyPart(x.cat) || (metaped::covers(x.cat) && !body)) continue;
            if (round == 0 ? std::find(parts.begin(), parts.end(), x.cat) == parts.end() : cat < 0 || wardrobeCat(p, x.item) != cat) continue;
            if (x.keyAt < 0 && !builtKey(p, x.item, &x.key, styleOf(x))) continue;
            x.keyAt = std::max(x.keyAt, 0);
            return x;
        }
    return {};
}
std::set<uint64_t> g_noColourBuild;  // models a build lost pieces of for good: not built again this session
void learnLook(const Ped& p, int index);
bool exactly(const Ped& p, const std::vector<metaped::Worn>& wantIn, const std::string& who, std::vector<metaped::Worn>* left, const PackMap* packs, bool face);
// 0.15.0 (#407, in game): the second colour on Sexyy Red (Become Them) lost her head, body and clothes. The build makes
// every piece again from its kit, and right after it the game didn't know a piece of her own model's kit any more. So the
// kits of what p wears are registered and held first (the pins of Extra Pieces: asked for again while a piece is worn).
void holdKits(const Ped& p, const std::string& who, const std::vector<metaped::Worn>& on) {
    const uint64_t model = game::modelOf(p);
    const int g = metaped::bodyGender(p);
    std::string why;
    const bool pinned = looks::pinKit(model, &why) > 0;
    std::vector<uint32_t> own;
    for (const metaped::Worn& x : on)
        if (!catalog(x.item)) own.push_back(x.item);
    if (pinned)
        for (uint32_t it : own) keepPin(model, it);
    auto unknown = [&own, g]() { return int(std::count_if(own.begin(), own.end(), [g](uint32_t it) { return metaped::itemFits(it, g) == 0; })); };
    const int first = unknown();
    int left = first;
    const double t0 = util::now();
    for (double fell = t0; left && pinned && util::now() - fell < 0.5 && util::now() - t0 < 3.0;) {  // while more of them come in
        WAIT(100);
        if (!game::exists(p)) return;
        const int n = unknown();
        if (n < left) fell = util::now();
        left = n;
    }
    for (uint32_t it : own)  // a piece from another model's kit
        if (left && !superseded() && metaped::itemFits(it, g) == 0 && !kitPins(it).empty()) ensureKit(it, g, p);
    util::log("wardrobe: hair colour: %s's own kit %s: the game didn't know %d of its %zu own pieces, now %d", who.c_str(),
              pinned ? "held" : ("not held (" + why + ")").c_str(), first, own.size(), unknown());
}
// p's own pieces LOST in a build and with no key: back with the whole look of its model that holds them, then everything
// else it had on before the build over it, 1:1. False: no look of the model has them all.
bool ownLookBack(const Ped& p, const std::string& who, const std::vector<metaped::Worn>& before, const std::vector<uint32_t>& lost) {
    std::vector<int> loaded;
    looks::loaded(p, &loaded, nullptr);
    const PedState& was = stateOf(p);
    const std::vector<int> order = wardroberules::lookOrder({was.look, was.originalLook}, loaded, looks::count(p), 8);
    int best = -1, on = -1;
    size_t bestLeft = lost.size() + 1;
    auto wear = [&](int i) {
        std::vector<metaped::Component> from, to;
        metaped::look(p, &from, nullptr);
        std::string why;
        const looks::Result r = looks::wear(p, i, &why);
        if (r != looks::Result::Done) util::log("wardrobe: hair colour: %s's own look %d: %s (%s)", who.c_str(), i, looks::text(r), why.c_str());
        if (r != looks::Result::Done || !game::exists(p)) return false;
        settle(p, from, &to);
        if (!game::exists(p)) return false;
        on = i;
        return true;
    };
    for (int i : order) {
        if (!wear(i)) { if (!game::exists(p)) return false; continue; }
        learnLook(p, i);
        std::vector<uint32_t> now;
        for (const metaped::Worn& x : everyPiece(p)) now.push_back(x.item);
        const size_t left = wardroberules::dropped(lost, now).size();
        if (left < bestLeft) best = i, bestLeft = left;
        if (!left) break;
    }
    if (best >= 0 && on != best && !wear(best)) return false;
    if (best < 0) {
        util::log("wardrobe: hair colour: %s: none of its %zu look(s) went on: its own pieces stay lost", who.c_str(), order.size());
        return false;
    }
    stateOf(p).look = best;
    std::vector<metaped::Worn> differ;
    const bool same = exactly(p, before, who, &differ, nullptr);
    util::log("wardrobe: hair colour: %s back in its own look %d (%zu of %zu lost pieces with it), then what it wore over it: %s", who.c_str(), best,
              lost.size() - std::min(lost.size(), bestLeft), lost.size(), same ? "exactly as before" : util::fmt("%zu differ", differ.size()).c_str());
    return bestLeft == 0;
}
bool colourItem(uint32_t id) {
    const CatItem* c = catalog(id);
    return c && (wardroberules::colourCategory(kCats[c->parts].name) || wardroberules::colourCategory(kCats[c->cat].name));
}
// False when it wouldn't build with the colour: on a worn look the colour is off again, on another model it's on unbuilt.
// lead (0.15.5): Jason or Lucia after a 1:1 pass. Their wardrobe's own changes are built whole, but a colour that pass takes off
// or puts on afterwards was only swapped: in game (2026-12-29) Lucia's hair kept the build's colour after Revert to Yourself.
bool buildColour(const Ped& p, const std::string& who, bool lead = false) {
    if (!g_colourBuild || g_bakeHold || !game::exists(p) || wearlook::applying() || leftAlone(p, true)) return true;
    struct Whole {  // a newer pick waits for this one: a build cut short in the middle would leave pieces off
        unsigned was = g_jobPick;
        Whole() { g_jobPick = 0; }
        ~Whole() { g_jobPick = was; }
    } whole;
    if (wearlook::lookOn(p)) return wearlook::bake(p, true);
    if (storyPedNow(p) && !lead) return true;
    const uint64_t model = game::modelOf(p);
    if (g_noColourBuild.count(model)) return false;
    bool ok = false;
    const std::vector<metaped::Worn> before = everyPiece(p, &ok);
    std::vector<metaped::Component> last, now;
    if (!ok || !metaped::look(p, &last, nullptr)) return true;
    auto headOn = [](const std::vector<metaped::Component>& v) {
        return std::any_of(v.begin(), v.end(), [](const metaped::Component& c) { return c.cat == 0x378AD10Cu || c.cat == 0xC43CD230u || c.cat == 0x61326BC9u; });
    };
    const bool head = headOn(last);
    holdKits(p, who, before);
    if (!game::exists(p)) return true;
    std::string why;
    if (!metaped::rebuild(p, &why)) {
        util::log("wardrobe: hair colour: %s not built again as a whole: %s", who.c_str(), why.c_str());
        return true;
    }
    const double t0 = util::now();
    for (int still = 0; still < 4 && util::now() - t0 < 4.0;) {  // the build lands a moment later, then the look is still for 0.6 s
        WAIT(150);
        if (!game::exists(p)) return true;
        if (!metaped::look(p, &now, nullptr)) continue;
        still = metaped::differs(last, now) || util::now() - t0 < 0.6 ? 0 : still + 1;
        last = now;
    }
    const std::vector<metaped::Worn> after = everyPiece(p, &ok);
    if (!ok) return true;
    std::vector<uint32_t> was, is;
    for (const metaped::Worn& x : before) was.push_back(x.item);
    for (const metaped::Worn& x : after) is.push_back(x.item);
    const std::vector<uint32_t> gone = wardroberules::dropped(was, is);
    std::vector<metaped::PieceKey> keys;
    std::vector<uint32_t> lost;
    for (const metaped::Worn& x : before) {
        if (std::find(gone.begin(), gone.end(), x.item) == gone.end()) continue;
        metaped::PieceKey k = x.key;
        if (x.keyAt >= 0 || builtKey(p, x.item, &k, styleOf(x))) keys.push_back(k);
        else lost.push_back(x.item);
    }
    if (!keys.empty()) wearKeys(p, keys, &lost);
    if (metaped::look(p, &now, nullptr)) last = now;  // with what was just put back
    const bool headLost = head && !headOn(last);
    const bool broken = headLost || !lost.empty();
    if (broken) g_noColourBuild.insert(model);
    std::string lostList;
    for (uint32_t it : lost) lostList += util::fmt(" %08X", it);
    util::log("wardrobe: hair colour: %s built again as a whole in %.1f s: %zu pieces before, %zu after, %zu put back%s%s%s", who.c_str(), util::now() - t0,
              before.size(), after.size(), gone.size() - std::min(gone.size(), lost.size()), lost.empty() ? "" : ", lost:", lostList.c_str(),
              headLost ? "; the head went" : "");
    if (!broken) return true;
    util::log("wardrobe: hair colour: %s isn't built again as a whole this session", who.c_str());
    if (lead) return false;  // the failsafe sees to a lead's head and body
    // measured by its own pieces only: no look of the model has the hair or the colour picked here
    std::vector<uint32_t> own;
    for (uint32_t it : lost.empty() ? gone : lost)
        if (!catalog(it)) own.push_back(it);
    if (game::exists(p)) ownLookBack(p, who, before, own);
    return false;
}
bool wearOnPed(const Ped p, const std::string who, const uint32_t id, const std::string name, const bool quiet, const uint32_t packAsked) {
    // Every way out but success says why (unless quiet) and is false.
    auto say = [quiet](const std::string& text) { if (!quiet) util::notify("%s", text.c_str()); return false; };
    std::string why;
    if (!alive(p)) return say(util::fmt(i18n::tr("%s is gone").c_str(), who.c_str()));
    if (leftAlone(p, quiet)) return false;
    if (isFacialHair(id)) return beardOn(p, who, id, name, quiet);  // 0.14.5: on anyone, on a Wear Their Look look too
    // 0.14.1 (#317): a piece outside the catalog asked for with no pack goes on in the one Kerosene put it on p in (put
    // back after a build, say), not the first one listed for its item
    uint32_t pack = packAsked;
    if (!pack && !catalog(id))
        if (const uint32_t was = packOn(p, id); was && extra(id, was)) pack = was;
    if (pack && !catalog(id) && !extra(id, pack)) pack = 0;  // a pack no row of it lists (an outfit's, from the key it went on by): as before
    metaped::PieceKey k;
    if (pack ? !extraKey(p, id, pack, &k) : !metaped::pieceKey(p, id, &k, &why) && !(catalog(id) == nullptr && extraKey(p, id, 0, &k))) {
        util::log("wardrobe: %s on %s: no key: %s", name.c_str(), who.c_str(), why.c_str());
        return say(util::fmt(i18n::tr("%s: %s can't go on: %s").c_str(), who.c_str(), name.c_str(), i18n::tr(why).c_str()));
    }
    // 0.12.0 (Vodka log, 2026-12-13): an NPC kit piece can be put on by more than one item (the look's record holders,
    // kKitAlts). When one loads nothing (a tag variant with no record of its own) or the game takes it and shows nothing
    // (a family's top item no NPC wears), the next one is tried; the one that shows is remembered for the session.
    const ExtraItem* xi = catalog(id) ? nullptr : extra(id, pack);
    const uint32_t keyPack = uint32_t(k.lo >> 32);
    std::vector<metaped::PieceKey> tries{k};
    if (xi && (xi->kind == kExtraNpcKit || ((xi->kind == kExtraKit || xi->kind == kExtraStory) && !kitAlts(xi->item, xi->pack).empty()))) {
        // NPC kit pieces: their own item, then the others. A kit table or story piece whose item holds no record for its
        // pack (577 of them): the item that does first, as an NPC kit tag variant with no record never loaded by key.
        std::vector<uint32_t> items;
        if (xi->kind == kExtraNpcKit) items.push_back(xi->item);
        for (uint32_t a : kitAlts(xi->item, xi->pack)) items.push_back(a);
        if (xi->kind != kExtraNpcKit) items.push_back(xi->item);
        auto worked = g_kitWorked.find({xi->item, xi->pack});
        if (worked != g_kitWorked.end()) {  // the one that showed last time first
            items.erase(std::remove(items.begin(), items.end(), worked->second), items.end());
            items.insert(items.begin(), worked->second);
        }
        tries.clear();
        for (uint32_t a : items) {
            metaped::PieceKey t = k;
            t.lo = uint64_t(a) | (uint64_t(keyPack) << 32);
            tries.push_back(t);
        }
    }
    for (metaped::PieceKey& t : tries) t = allLods(t);
    // Already on (0.12.0, Vodka log: Animal Costume 6 picked while it was on): wearing it again changes nothing, which
    // read as "nothing changed" and took it off. It stays, and that's what the notification says.
    std::vector<metaped::Worn> was;
    bool restyled = false;
    if (metaped::worn(p, &was, nullptr))
        for (const metaped::Worn& x : was)
            for (const metaped::PieceKey& t : tries)
                if (x.item && (x.item == uint32_t(t.lo) || x.item == id)) {
                    // 0.14.1 (#317): the same item in another pack is another style of it (Swimming Underwear 1 style 1
                    // and style 5 are both DFC27996): that one comes off and this one goes on
                    if (const uint32_t onPack = xi ? packOn(p, x.item) : 0; onPack && onPack != keyPack) {
                        util::log("wardrobe: %s on %s: item %08X is on in pack %08X: off, to go on in %08X", name.c_str(), who.c_str(), x.item, onPack, keyPack);
                        metaped::removeItem(p, x.item, nullptr);
                        restyled = true;
                        break;
                    }
                    util::log("wardrobe: %s on %s: already on (item %08X)", name.c_str(), who.c_str(), x.item);
                    // 0.12.1: a costume picked again while its head is missing (it didn't load, or something took its
                    // place): the head goes on now
                    if (xi && x.cat == kCostumeCat && dressCostume(p, who, id, xi)) {
                        if (!quiet) util::notify(i18n::tr("%s: %s, with its head").c_str(), who.c_str(), name.c_str());
                        return true;
                    }
                    if (!quiet) util::notify(i18n::tr("%s is already wearing %s").c_str(), who.c_str(), name.c_str());
                    return true;
                }
    if (restyled)
        for (int i = 0; i < 3; ++i) WAIT(0);
    snapshot(p);
    g_kitNote.clear();
    const double t0 = util::now();
    int asks = 0;
    // Loading: a catalog piece by its key, as before (they load in under a second). An extra piece by all its items at
    // once, best first, kLoadWaitExtra in all; keys that didn't load earlier this session are only checked again. The
    // loaded ones are tried best first; when none of them shows, the wait goes on for the rest while time is left.
    std::vector<char> mode(tries.size(), 2), everIn(tries.size(), 0), noKit(tries.size(), 0);
    double kitSecs = 0;  // spent registering NPC kits (kit pins), not part of the load wait
    auto loadingFor = [&] { return util::now() - t0 - kitSecs; };
    // 0.14.1 (#317): a key that didn't load earlier is only checked again (not waited for) when it's put on for an outfit
    // or a build (quiet), and only while the game knows its item: a key asked for before its NPC kit was registered
    // failed for that reason alone, and a piece you pick yourself is always waited for again (before, after one miss it
    // never was for the rest of the session: "the game didn't load it earlier, so it isn't waited for again").
    if (xi && quiet)
        for (size_t i = 0; i < tries.size(); ++i)
            if (g_neverLoaded.count(keyId(tries[i])) && metaped::itemFits(uint32_t(tries[i].lo), int((tries[i].hi & 0xFFu) >> 4)) != 0) mode[i] = 1;
    metaped::PieceKey key = tries[0];
    std::vector<uint32_t> off;
    std::vector<metaped::Component> before, after;
    bool shows = false, anyLoaded = false, anyTaken = false, worn = false, offDone = false, timedOut = false;
    size_t tried = 0;
    // 0.15.5 (#551): with 64 pieces on, the one this takes the place of comes off first, not after. Nothing is lost if
    // this one then doesn't go on: that one goes back on (giveBack).
    metaped::Worn swapped;
    bool noRoom = false, swappedBack = false;
    auto giveBack = [&] {
        if (swapped.item) util::log("wardrobe: %s on %s: item %08X made room for it: %s", name.c_str(), who.c_str(), swapped.item,
                                    putBack(p, {swapped}) ? "back on" : "didn't go back on");
        swapped = {};
    };
    auto sayFull = [&] { return say(util::fmt(i18n::tr(metaped::kFull).c_str(), who.c_str())); };
    for (;;) {
        std::vector<char> loadedKey;
        if (!xi) {
            loadedKey = loadAll({tries[0]}, kLoadWait, p, &asks);
            timedOut = !loadedKey[0];
        } else {
            std::vector<char> kitless;
            double kitTime = 0;
            loadedKey = loadBest(tries, mode, std::max(0.1, kLoadWaitExtra - loadingFor()), p, &asks, &timedOut, &kitless, &kitTime);
            kitSecs += kitTime;
            for (size_t i = 0; i < tries.size(); ++i)
                if (kitless[i]) mode[i] = 0, noKit[i] = 1;  // never asked for: not one the game failed to load
        }
        if (!game::exists(p)) return say(util::fmt(i18n::tr("%s is gone").c_str(), who.c_str()));
        if (superseded()) {  // another pick came while this one waited: that one is what's wanted now
            util::log("wardrobe: %s on %s: given up after %.1f s for a newer pick", name.c_str(), who.c_str(), util::now() - t0);
            giveBack();
            return false;
        }
        for (size_t at = 0; at < tries.size(); ++at) {
            if (!loadedKey[at] || !mode[at]) continue;
            mode[at] = 0;  // tried
            everIn[at] = 1;
            key = tries[at];
            anyLoaded = true;
            ++tried;
            if (!offDone) {
                off = coveredBy(p, id, storyPedNow(p));
                if (!off.empty() && metaped::remove(p, off, &why))
                    for (int i = 0; i < 3; ++i) WAIT(0);
                offDone = true;
            }
            if (!metaped::waitRoom(p, uint32_t(key.lo))) {
                if (!swapped.item) swapped = placeOf(p, id, pack);
                noRoom = !swapped.item || !metaped::removeItem(p, swapped.item, nullptr) || !metaped::waitRoom(p, uint32_t(key.lo));
                if (noRoom) break;
            }
            before.clear();
            metaped::look(p, &before, nullptr);
            if (!metaped::wearPiece(p, key)) {
                util::log("wardrobe: %s on %s: the game refused it (key %016llX %08X, gender %d)", name.c_str(), who.c_str(),
                          (unsigned long long)key.lo, key.hi, key.gender);
                continue;
            }
            anyTaken = worn = true;
            shows = settle(p, before, &after);
            bool more = false;  // another item to try: loaded, or still coming
            for (size_t b = 0; b < tries.size(); ++b) more = more || (mode[b] && (loadedKey[b] || (mode[b] == 2 && !timedOut)));
            if (shows || !more) break;
            // taken, but nothing to see: off again (it wasn't on before: see above), and the next item
            util::log("wardrobe: %s on %s: key %016llX %08X taken but nothing changed: trying its next item", name.c_str(), who.c_str(),
                      (unsigned long long)key.lo, key.hi);
            // It added nothing to the look, so taking it off changes nothing either: no 3 s wait for a change (0.12.0)
            metaped::removeItem(p, uint32_t(key.lo), nullptr);
            for (int i = 0; i < 3; ++i) WAIT(0);
            worn = false;
        }
        if (worn || noRoom || !xi || timedOut) break;
        bool waitMore = false;  // keys still worth waiting for
        for (size_t i = 0; i < tries.size(); ++i) waitMore = waitMore || mode[i] == 2;
        if (!waitMore || loadingFor() >= kLoadWaitExtra) break;
    }
    std::string outKeys;  // the keys that never came in
    for (size_t i = 0; i < tries.size(); ++i) {
        if (!xi) break;
        if (everIn[i]) { g_neverLoaded.erase(keyId(tries[i])); continue; }
        if (!noKit[i] && metaped::noRoomAt() < t0 && (mode[i] == 1 || timedOut || loadingFor() >= kLoadWaitExtra)) g_neverLoaded.insert(keyId(tries[i]));
        outKeys += util::fmt("%s%016llX", outKeys.empty() ? "" : " ", (unsigned long long)tries[i].lo);
    }
    const double loadTime = util::now() - t0;
    if (!anyLoaded) {
        if (g_kitNote.empty() && metaped::noRoomAt() >= t0) g_kitNote = metaped::kNoRoom;  // 0.15.5 (#551)
        util::log("wardrobe: %s on %s: not loaded after %.1f s (%d requests; %zu key%s%s%s)%s%s", name.c_str(), who.c_str(), loadTime, asks, tries.size(),
                  tries.size() == 1 ? "" : "s", outKeys.empty() ? "" : ": ", outKeys.c_str(), g_kitNote.empty() ? "" : ": ", g_kitNote.c_str());
        if (!g_kitNote.empty())  // its NPC kit didn't come in (kit pins)
            return say(util::fmt(i18n::tr("%s: the game didn't load %s (%s)").c_str(), who.c_str(), name.c_str(), i18n::tr(g_kitNote).c_str()));
        return say(util::fmt(i18n::tr("%s: the game didn't load %s").c_str(), who.c_str(), name.c_str()));
    }
    if (noRoom && !worn) {
        util::log("wardrobe: %s on %s: not put on: %d pieces are on already, all the game can hold on one ped", name.c_str(), who.c_str(), metaped::kMostPieces);
        swapped = {};
        putBack(p, was);  // whatever came off for it
        return sayFull();
    }
    if (!worn) giveBack();
    if (!anyTaken)
        return say(util::fmt(i18n::tr("%s: the game wouldn't put %s on (the ped may be too far away to change)").c_str(), who.c_str(), name.c_str()));
    if (!worn) {  // every item taken and taken off again, nothing shown by any
        util::log("wardrobe: %s on %s: none of its %zu loaded items changed anything on screen", name.c_str(), who.c_str(), tried);
        return say(util::fmt(i18n::tr("%s: %s was put on, but nothing changed on screen (it may not fit this body)").c_str(), who.c_str(), name.c_str()));
    }
    const uint32_t wornId = uint32_t(key.lo);  // the item it went on by (an NPC kit piece's other item, maybe)
    if (xi && game::exists(p)) stateOf(p).packs[wornId] = keyPack;  // 0.14.1 (#317): the style, for Save Current As
    if (xi && xi->kind != kExtraPhone && shows) {
        if (wornId != xi->item) g_kitWorked[{xi->item, xi->pack}] = wornId;
        else g_kitWorked.erase({xi->item, xi->pack});
    }
    // What it replaces, now that it's on: the other pieces in the categories it went into (a new hair colour replaces
    // the old one, a hat the hat, a bag the bag). The game adds a piece next to what's there; without this, colours and
    // accessories piled up and the first one kept showing. Clothing that covers the body only comes off a ped with a
    // body under it.
    std::vector<uint32_t> into, replaced;
    std::vector<metaped::Worn> w;
    if (metaped::worn(p, &w, nullptr)) {
        std::vector<uint32_t> cats;
        for (const metaped::Worn& x : w) {
            cats.push_back(x.cat);
            if (x.item == wornId && std::find(into.begin(), into.end(), x.cat) == into.end()) into.push_back(x.cat);
        }
        const bool body = storyPedNow(p) || metaped::hasBody(cats);
        const int myCat = wardrobeCat(p, wornId);
        const bool single = oneAtATime(myCat);
        // 0.14.5 (Discord, 0.14.2: SWAT Leg Armor took Motocross Arm Armor off): Body Armor's slots are parts of the
        // body worn together (wear_parts.h), so one of its pieces replaces only the one on the same part
        const bool byPart = single && wearparts::byPart(kCats[myCat].name);
        std::vector<std::string> intoNames;
        if (byPart)
            for (uint32_t c : into) intoNames.push_back(metaped::name(c));
        auto takesPlace = [&](const metaped::Worn& x) {
            const bool sameSlot = std::find(into.begin(), into.end(), x.cat) != into.end();
            const bool sameCat = single && !sameSlot && wardrobeCat(p, x.item) == myCat &&  // 0.14.1: in another slot of the game's
                                 (!byPart || wearparts::samePart(metaped::name(x.cat), intoNames));
            return sameSlot || sameCat;
        };
        // 0.15.5 (#551): it went on somewhere else than the piece that made room for it: both would stay on, and there's
        // no room for that. As it was before. But when it has the place of another piece (a tattoo's place is only known
        // once it's on), that is the one that goes, and the one that made room goes back on (after the loop below).
        if (swapped.item && !into.empty() && !takesPlace(swapped)) {
            const bool another = std::any_of(w.begin(), w.end(), [&](const metaped::Worn& x) {
                return x.item && x.item != wornId && !metaped::bodyPart(x.cat) && takesPlace(x) && (!metaped::covers(x.cat) || body); });
            if (!another && w.size() >= size_t(metaped::kMostPieces)) {
                metaped::removeItem(p, wornId, nullptr);
                metaped::waitRoom(p);
                giveBack();
                return sayFull();
            }
            swappedBack = true;
        }
        for (const metaped::Worn& x : w) {
            if (!x.item || x.item == wornId || metaped::bodyPart(x.cat)) continue;
            if (!takesPlace(x)) continue;
            if (metaped::covers(x.cat) && !body) continue;
            if (std::find(replaced.begin(), replaced.end(), x.item) == replaced.end()) replaced.push_back(x.item);
        }
        for (uint32_t it : replaced) metaped::removeItem(p, it, nullptr);
        if (!replaced.empty()) {
            std::vector<metaped::Component> mid = after;
            shows = settle(p, mid, &after) || shows;
            std::vector<uint32_t>& mine0 = addedOn(p);
            for (uint32_t it : replaced) mine0.erase(std::remove(mine0.begin(), mine0.end(), it), mine0.end());
        }
    }
    if (swappedBack) metaped::waitRoom(p), giveBack();
    std::vector<uint32_t>& mine = addedOn(p);
    if (swapped.item) mine.erase(std::remove(mine.begin(), mine.end(), swapped.item), mine.end()), replaced.push_back(swapped.item);
    if (std::find(mine.begin(), mine.end(), wornId) == mine.end()) mine.push_back(wornId);
    std::string intoList, replacedList;
    for (uint32_t c : into) intoList += (intoList.empty() ? "" : " ") + metaped::name(c);
    for (uint32_t it : replaced) replacedList += util::fmt("%s%08X", replacedList.empty() ? "" : " ", it);
    util::log("wardrobe: %s on %s: key %016llX %08X gender %d, loaded in %.2f s (%d requests), took off [%s], went into [%s], replaced [%s], look %zu -> %zu components, %s",
              name.c_str(), who.c_str(), (unsigned long long)key.lo, key.hi, key.gender, loadTime, asks, metaped::list(off).c_str(), intoList.c_str(),
              replacedList.c_str(), before.size(), after.size(), shows ? "changed" : "UNCHANGED");
    // A hair or brow colour colours the catalog's hairstyles; most peds' own hair isn't one of them.
    const CatItem* ci = catalog(id);
    const std::string catName = ci ? kCats[ci->parts].name : "";
    bool ownHair = false;
    if (catName == "Hair Color" || catName == "Facial Hair & Brow Color")
        for (const metaped::Worn& x : w) {
            const std::string n = metaped::name(x.cat);
            if (x.item && (n.find("hair") != std::string::npos || n.find("beard") != std::string::npos) && n.find("hairaccessor") == std::string::npos &&
                n.find("haircap") == std::string::npos && !catalog(x.item))
                ownHair = true;
        }
    // 0.12.0: an animal costume has no head of its own; the game's outfits put a novelty mask on with it (kKitWith).
    // 0.12.1: a costume is a set (dressCostume): its head goes on with it in place of whatever is on the head, and the
    // set it replaces comes off whole (the old head too).
    bool withHead = false;
    if (shows && std::find(into.begin(), into.end(), kCostumeCat) != into.end()) withHead = dressCostume(p, who, id, xi);
    {   // 0.13.1: on a lead in a look from Wear Their Look, a change to the look: kept with it (wearlook.cpp)
        metaped::Worn rec;
        rec.item = id;
        rec.cat = into.empty() ? 0 : into[0];
        rec.key = key;
        rec.keyAt = 0;
        wearlook::pieceOn(p, rec);
    }
    // 0.13.1: clothes that cover the body on a look: the look built again as a whole (the body hidden under what's worn now)
    if (!g_bakeHold && anyCovers(into) && wearlook::lookOn(p) && !wearlook::applying() && !wearlook::bake(p)) return false;
    if (quiet) return true;
    // 0.15.0 (#407): a colour on the catalog's hair, or a new hairstyle over a colour Kerosene put on: built whole to show
    bool colourOn = catName == "Hairstyles" && std::any_of(mine.begin(), mine.end(), colourItem);
    if (catName == "Hairstyles" && !colourOn && wearlook::lookOn(p))  // on a look the colour may be from before a restart
        for (const metaped::Worn& x : everyPiece(p)) colourOn = colourOn || colourItem(x.item);
    if (((colourItem(id) && !ownHair) || colourOn) && !superseded() && !buildColour(p, who)) {
        const bool off = wearlook::lookOn(p);  // off again there; on another model it's on, its hair not built with it
        say(util::fmt(i18n::tr(off ? "%s: %s didn't go on. Try again" : "%s: %s was put on, but nothing changed on screen (it may not fit this body)").c_str(),
                      who.c_str(), name.c_str()));
        ui::refresh();
        return !off;
    }
    if (ownHair)
        util::notify(i18n::tr("%s: %s is on, but colours only show on the catalog's hairstyles. Put one on from Hair & Body > Hairstyles first").c_str(),
                     who.c_str(), name.c_str());
    else if (shows && withHead) util::notify(i18n::tr("%s: %s, with its head").c_str(), who.c_str(), name.c_str());
    else if (shows) util::notify("%s: %s", who.c_str(), name.c_str());
    else util::notify(i18n::tr("%s: %s was put on, but nothing changed on screen (it may not fit this body)").c_str(), who.c_str(), name.c_str());
    // Extra Pieces' pages don't change with what's worn: not rebuilt (Footwear has 2,048 rows) after each piece (0.12.0)
    if (ui::currentMenu() != g_extraCat && ui::currentMenu() != g_extraMenu) ui::refresh();
    return true;
}

// Worker fiber: one piece off p, by its item; if the game kept it, by its category when nothing else is in it.
// quiet: no notifications (an outfit change reports once). True when it came off.
bool takeOffPed(const Ped p, const std::string who, const uint32_t item, const uint32_t cat, const std::string name, const bool quiet) {
    auto say = [quiet](const std::string& text) { if (!quiet) util::notify("%s", text.c_str()); return false; };
    if (!alive(p)) return say(util::fmt(i18n::tr("%s is gone").c_str(), who.c_str()));
    if (leftAlone(p, quiet)) return false;
    snapshot(p);
    std::string why;
    std::vector<metaped::Component> before, after;
    metaped::look(p, &before, nullptr);
    if (!metaped::removeItem(p, item, &why)) return say(util::fmt(i18n::tr("%s: couldn't take %s off: %s").c_str(), who.c_str(), name.c_str(), i18n::tr(why).c_str()));
    bool gone = settle(p, before, &after);
    const char* how = "by its item";
    if (!gone && cat) {
        int others = 0;  // other pieces in that category stay: only a category holding this piece alone comes off whole
        std::vector<metaped::Worn> w;
        metaped::worn(p, &w, nullptr);
        for (const metaped::Worn& x : w) others += x.cat == cat && x.item != item;
        if (!others && metaped::remove(p, {cat}, nullptr)) {
            gone = settle(p, before, &after);
            how = "by its category";
        }
    }
    std::vector<uint32_t>& mine = addedOn(p);
    mine.erase(std::remove(mine.begin(), mine.end(), item), mine.end());
    if (gone) wearlook::pieceOff(p, item);  // 0.13.1: off a look from Wear Their Look: kept off it
    if (!g_bakeHold && gone && cat && metaped::covers(cat) && wearlook::lookOn(p) && !wearlook::applying() && !wearlook::bake(p)) return false;  // 0.13.1: built again as a whole
    util::log("wardrobe: took %s (%08X) off %s %s: look %zu -> %zu components, %s", name.c_str(), item, who.c_str(), how, before.size(), after.size(),
              gone ? "changed" : "unchanged");
    if (quiet) return gone;
    if (gone && colourItem(item)) buildColour(p, who);  // 0.15.0 (#407): the hair without it, shown too
    if (gone) util::notify(i18n::tr("%s took off %s").c_str(), who.c_str(), name.c_str());
    else util::notify(i18n::tr("%s: the game keeps %s on").c_str(), who.c_str(), name.c_str());
    ui::refresh();
    return gone;
}

// Worker fiber: Take Off Everything on any ped (the body rule of metaped::strip).
void stripPed(const Ped p, const std::string who) {
    if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    if (leftAlone(p)) return;
    snapshot(p);
    const metaped::StripResult r = metaped::strip(p, storyPedNow(p));
    util::log("wardrobe: take off everything on %s: %s; body layers %s; asked %zu [%s], off %zu, back %zu, left on %zu [%s]", who.c_str(),
              r.ok ? "ran" : "failed", r.base ? "there" : r.bodyAssumed ? "assumed" : "missing", r.requested.size(),
              metaped::list(r.requested).c_str(), r.removed.size(), r.returned.size(), r.leftOn.size(), metaped::list(r.leftOn).c_str());
    if (!r.ok) return util::notify(i18n::tr("Couldn't take %s's clothes off: %s").c_str(), who.c_str(), i18n::tr(r.why).c_str());
    addedOn(p).clear();
    forgetCostume(p);  // 0.12.1: nothing of the set is left to put back
    stateOf(p).look = -1;
    const int off = int(r.removed.size());
    if (r.requested.empty())
        util::notify(i18n::tr(r.leftOn.empty() ? "%s isn't wearing anything that comes off" : "%s has no body under its clothes: only accessories come off, and it wears none").c_str(), who.c_str());
    else
        util::notify(i18n::tr("%s: %d piece%s off%s").c_str(), who.c_str(), off, i18n::plural(off), (r.base || r.bodyAssumed ? std::string() : " " + i18n::tr("(accessories only: this model has no body under its clothes)")).c_str());
    ui::refresh();
}

bool builtKey(const Ped& p, uint32_t item, metaped::PieceKey* k, uint32_t pack);
// Worker fiber: Put Clothes Back on any ped: what wasn't there before comes off, what was there and is gone goes on again.
void restorePed(const Ped p, const std::string who) {
    if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    if (leftAlone(p)) return;
    PedState& st = stateOf(p);
    if (!st.snapped) return util::notify(i18n::tr("%s is in its own clothes: Aerosine hasn't changed them").c_str(), who.c_str());
    const std::vector<Saved> original = st.original;
    const uint64_t model = st.model;
    int originalLook = st.originalLook >= 0 ? st.originalLook : knownLook(model, originalItems(st));
    std::vector<metaped::Component> before, after;
    metaped::look(p, &before, nullptr);
    // What has to go back on, and whether it can: a piece needs its key (from the game's record, else one built for it:
    // a catalog piece's by the game's key builder, an Extra Pieces kit or story piece the way Extra Pieces builds one, as
    // a saved outfit's 1:1 list does; such a piece the game put on with no key in its record used to stay off).
    std::vector<uint32_t> onNow;
    for (const Piece& q : piecesOn(p)) onNow.push_back(q.item);
    std::vector<metaped::PieceKey> keys;
    int noKey = 0;
    for (const Saved& s : original) {
        if (std::find(onNow.begin(), onNow.end(), s.item) != onNow.end()) continue;
        metaped::PieceKey k = s.key;
        if (!s.keyed && !builtKey(p, s.item, &k, 0)) { ++noKey; continue; }
        keys.push_back(k);
    }
    // Pieces without a key on a model with character looks (a story model's own clothes): back into its own look whole.
    // Nothing is taken off first, so a look that can't be found leaves the ped dressed.
    if (noKey && looks::count(p) > 0) {
        if (originalLook < 0) {
            util::log("wardrobe: put clothes back on %s: %d of its own pieces have no key and its look isn't known", who.c_str(), noKey);
            return util::notify(i18n::tr("%s's own clothes can't be put back piece by piece: put on the look it wore in Character Looks").c_str(), who.c_str());
        }
        std::string why;
        const looks::Result r = looks::wear(p, originalLook, &why);
        if (r != looks::Result::Done) {
            util::log("wardrobe: put clothes back on %s: its look %d: %s (%s)", who.c_str(), originalLook, looks::text(r), why.c_str());
            if (!game::exists(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
            return util::notify(i18n::tr("%s: look %d didn't go on: %s").c_str(), who.c_str(), originalLook, i18n::tr(why).c_str());
        }
        settle(p, before, &after);
        if (!game::exists(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
        PedState& back = stateOf(p);  // looked up again: the wait can drop a gone ped's state
        back.added.clear();
        back.look = originalLook;
        util::log("wardrobe: put clothes back on %s: its own look %d; look %zu -> %zu", who.c_str(), originalLook, before.size(), after.size());
        util::notify(i18n::tr("%s is back in its own clothes (look %d)").c_str(), who.c_str(), originalLook);
        return ui::refresh();
    }
    int off = 0;
    for (const Piece& q : piecesOn(p)) {
        bool was = false;
        for (const Saved& s : original) was |= s.item == q.item;
        if (!was && metaped::removeItem(p, q.item, nullptr)) ++off;
    }
    if (off) WAIT(200);
    std::vector<uint32_t> missing;
    const int on = keys.empty() ? 0 : wearKeys(p, keys, &missing);
    std::vector<metaped::Worn> ways;  // 0.15.5 (#546): and worn as they were
    for (const Saved& s : original)
        if (s.keyed) { metaped::Worn w; w.item = s.item, w.key = s.key, w.keyAt = 0; ways.push_back(w); }
    restyle(p, who, ways);
    settle(p, before, &after);
    if (!game::exists(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    PedState& back = stateOf(p);
    back.added.clear();
    back.look = -1;
    util::log("wardrobe: put clothes back on %s: %d off, %d of %zu back on, %zu didn't load, %d without a key; look %zu -> %zu", who.c_str(), off, on,
              keys.size(), missing.size(), noKey, before.size(), after.size());
    if (missing.empty() && !noKey) util::notify(i18n::tr("%s is back in its own clothes").c_str(), who.c_str());
    else util::notify(i18n::tr("%s is back in its own clothes, except %d piece%s the game wouldn't load").c_str(), who.c_str(),
                      int(missing.size()) + noKey, i18n::plural(int(missing.size()) + noKey));
    ui::refresh();
}

void learnLook(const Ped& p, int index);
// ---- Outfits for any ped: Kerosene\outfits.ini, "slot.N = <model name>|<outfit>" (0.10.0) -----------------------------
// Ten slots for any model, shown on every Outfits page (the Wardrobe as a model, NPC Inspector > Clothing, Spawner >
// Clothing) and on Jason's and Lucia's: wearing one of another model makes the ped that model first (you become it; an
// NPC is swapped for one of that model where it stands), then dresses it, so a slot is a whole character.
// An outfit is what the ped wears, saved so it comes back exactly (1:1):
//   look:N        the character look it starts from (looks.cpp), when the ped's own pieces have no key: a story model's
//                 clothes (cs_mandy's: none of 34 keyed) can only come back as its look
//   LO:HI         every other piece by its 12-byte key (LO:0 for a catalog piece the record held no key for: its key is
//                 built for the body when it goes on; 0.12.0: also an Extra Pieces kit or story piece, LO its pack and item)
//   -ITEM         a piece of that look that wasn't worn (taken off after the look goes on)
//   ?ITEM         a piece that can't be saved (no key, not in the catalog or Extra Pieces): kept if the ped still wears it, so loading
//                 never takes off what couldn't have been put back
// Wearing one is a difference, not a strip and a redress: pieces not in the outfit come off, the ones it has and the ped
// lacks go on, the rest stays.
// The model is its own name (cs_mandy), not the name the menu shows. Before this an outfit was filed per model under the
// shown name in lower case ("model.cs mandy_1"), which has a space, and saveOutfits drops keys with a space, so no
// outfit of a ped in the lists was ever kept; outfits filed per model without a space (model.<name>_N) are moved into
// free slots the first time an Outfits page opens.
struct Outfit {
    int look = -1;
    std::vector<metaped::PieceKey> keys;
    std::vector<uint32_t> minus, kept;
    // 0.11.0: every piece the ped wore when it was saved (=item:category[:key lo:key hi:gender]), body, hair, makeup and
    // tattoos included: what the outfit is put back to, 1:1, after the look and keys above (exactly()). Only in saved
    // outfits (a slot, a saved NPC), always worn by a ped of the model it was saved on.
    std::vector<metaped::Worn> exact;
    bool clothes = false;  // Clothes Only (only:clothes): saved with clothing and accessories only; worn, it changes only those
    bool saved = false;    // read from a list (an Outfits slot, a saved NPC), not just read off a ped (Dress Like Me, Copy NPC)
    bool empty() const { return look < 0 && keys.empty() && exact.empty(); }
    int pieces() const { return exact.empty() ? int(keys.size()) + (look >= 0 ? 1 : 0) : int(exact.size()); }
};
// The 1:1 list's tokens (also in a story character's outfit, jason_N, after its wardrobe items).
std::string exactTokens(const std::vector<metaped::Worn>& v) {
    std::string out;
    for (const metaped::Worn& x : v)
        out += ",=" + metaped::wornToken(x);
    return out;
}
// One "=item:category[:key]" token into *out (false: not one). Without a key, how it's worn may follow alone (0.15.5).
bool exactToken(const std::string& e, std::vector<metaped::Worn>* out) {
    if (e.empty() || e[0] != '=') return false;
    metaped::Worn w;
    if (metaped::wornFrom(e.substr(1), &w)) out->push_back(w);
    return true;
}
// Every piece on p now (with its key where the game's record holds one): what a saved outfit puts back 1:1.
std::vector<metaped::Worn> everyPiece(const Ped& p, bool* ok) {
    std::vector<metaped::Worn> w, out;
    const bool read = metaped::worn(p, &w, nullptr);
    if (ok) *ok = read;
    if (!read) return out;
    for (const metaped::Worn& x : w)
        if (x.item && std::none_of(out.begin(), out.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) out.push_back(x);
    return out;
}
std::string pieceList(const std::vector<metaped::Worn>& v) {
    std::string out;
    for (const metaped::Worn& x : v) out += (out.empty() ? "" : " ") + metaped::name(x.cat) + util::fmt(":%08X", x.item);
    return out.empty() ? "none" : out;
}
int wearKeys(const Ped& p, const std::vector<metaped::PieceKey>& keys, std::vector<uint32_t>* missing, std::vector<uint32_t>* noRoom);
bool otherStyle(const metaped::Worn& saved, const metaped::Worn& on) {
    if (saved.item != on.item || !styleOf(saved) || !styleOf(on) || styleOf(saved) == styleOf(on)) return false;
    if (metaped::buildPart(on.cat) && !(catalog(on.item) && !isBody(on.item))) return false;  // the body's own
    return !metaped::hair(on.cat) && clothingItem(on.item, on.cat);  // hair and the rest never come off for this
}
Styles stylesOf(const std::vector<metaped::Worn>& worn, bool all, bool hairToo) {
    Styles out;
    for (const metaped::Worn& x : worn) {
        const uint32_t s = styleOf(x);
        if (!x.item || !s || s == metaped::kUsualStyle || !(all || ownStyle(s))) continue;
        if (metaped::hair(x.cat) ? hairToo : !metaped::bodyPart(x.cat) && clothingItem(x.item, x.cat)) out[x.item] = s;
    }
    return out;
}
// Worker fiber (0.15.5, #546): the pieces of `saved` that p has on worn another way (otherStyle), worn as saved. The game
// builds a look with each piece's usual style unless it's given another, so a shirt that was tucked in came back out. Its key is
// the one on them with the saved style in it, or one built for it (a lead's own piece). Loaded first; what doesn't load stays on
// as it is, and what doesn't go on gets the old one back.
}  // namespace
int restyle(const Ped& p, const std::string& who, const std::vector<metaped::Worn>& saved, std::vector<metaped::Worn>* left) {
    if (!alive(p) || metaped::handsOff(p)) return 0;
    std::vector<metaped::Worn> want;  // as saved, with the key for this body
    std::vector<metaped::PieceKey> keys, old;
    for (const metaped::Worn& y : everyPiece(p)) {
        const auto x = std::find_if(saved.begin(), saved.end(), [&y](const metaped::Worn& s) { return s.item == y.item; });
        if (x == saved.end() || !otherStyle(*x, y)) continue;
        metaped::Worn w = y;
        metaped::PieceKey was = y.key;
        w.style = styleOf(*x);
        if (y.keyAt >= 0) w.key.lo = uint64_t(y.item) | (uint64_t(w.style) << 32);
        else if (builtKey(p, y.item, &w.key, w.style) && uint32_t(w.key.lo >> 32) == w.style && builtKey(p, y.item, &was, styleOf(y))) w.keyAt = 0;
        else {
            util::log("wardrobe: %s: %s (%08X) can't be worn in style %08X by hand: no key for it", who.c_str(), itemName(y.item).c_str(), y.item, w.style);
            if (left) left->push_back(w);
            continue;
        }
        want.push_back(w);
        keys.push_back(allLods(w.key));
        old.push_back(allLods(was));
    }
    if (want.empty()) return 0;
    std::vector<metaped::PieceKey> both = keys;  // the old ones too: held, so they can go back on
    both.insert(both.end(), old.begin(), old.end());
    const std::vector<char> in = loadAll(both, keys.size() > 1 ? kLoadWaitMany : kLoadWait, p, nullptr);
    std::vector<char> went(want.size(), 0), took(want.size(), 0);
    for (size_t i = 0; i < want.size() && alive(p); ++i) {
        if (!in[i] || !in[want.size() + i] || !metaped::removeItem(p, want[i].item, nullptr)) continue;
        took[i] = 1;
        for (int f = 0; f < 3; ++f) WAIT(0);
        // really gone first (0.15.5): the build that takes it off can land later, and would take what goes on now with it
        for (const double t0 = util::now(); alive(p) && util::now() - t0 < 1.0; WAIT(50)) {
            const std::vector<metaped::Worn> now = everyPiece(p);
            if (!now.empty() && std::none_of(now.begin(), now.end(), [&](const metaped::Worn& o) { return o.item == want[i].item; })) break;
        }
        metaped::waitRoom(p);
        went[i] = metaped::wearPiece(p, keys[i]) ? 1 : 0;
        if (!went[i]) metaped::wearPiece(p, old[i]);
    }
    WAIT(250);
    std::vector<metaped::Worn> on = everyPiece(p);
    auto coming = [&] {  // a piece can take a moment to show: the old one put on meanwhile would be on beside it
        for (size_t i = 0; i < want.size(); ++i)
            if (took[i] && std::none_of(on.begin(), on.end(), [&](const metaped::Worn& o) { return o.item == want[i].item; })) return true;
        return false;
    };
    for (const double t0 = util::now(); coming() && alive(p) && util::now() - t0 < 3.0; on = everyPiece(p)) WAIT(50);
    int done = 0;
    for (size_t i = 0; i < want.size(); ++i) {
        const auto y = std::find_if(on.begin(), on.end(), [&](const metaped::Worn& o) { return o.item == want[i].item; });
        const bool ok = went[i] && y != on.end() && !otherStyle(want[i], *y);
        if (took[i] && y == on.end() && !on.empty()) wearKeys(p, {old[i]}, nullptr);  // taken, and nothing there: as it was
        if (ok) {
            ++done;
            if (packOn(p, want[i].item)) stateOf(p).packs[want[i].item] = styleOf(want[i]);
            if (metaped::listable(want[i].cat) && !g_ownBack) wearlook::pieceOn(p, want[i]);  // a no-op off a look
        } else if (left) left->push_back(want[i]);
        util::log("wardrobe: %s: %s (%08X) %s style %08X, was %08X%s", who.c_str(), itemName(want[i].item).c_str(), want[i].item,
                  ok ? "worn as before in" : "didn't go into", styleOf(want[i]), uint32_t(old[i].lo >> 32), in[i] ? "" : " (not loaded)");
    }
    return done;
}
namespace {
// After a build for a change to something else: what `was` on them, and isn't what changed, worn as it was then. Only when
// the build changed that, and once it has had time to land. Not when the clothes that cover the body changed: how boots or a
// shirt sit can depend on the trousers they're worn with (the game has styles like "under_pants"), so then it's the usual way.
void restyleKept(const Ped& p, const std::vector<metaped::Worn>& was, const std::function<bool(const metaped::Worn&)>& changed, double builtAt) {
    std::vector<metaped::Worn> ways;
    for (const metaped::Worn& x : was)
        if (styleOf(x) && !changed(x)) ways.push_back(x);
    if (ways.empty() || !alive(p)) return;
    const std::vector<metaped::Worn> on = everyPiece(p);
    if (std::none_of(ways.begin(), ways.end(), [&on](const metaped::Worn& x) {
            return std::any_of(on.begin(), on.end(), [&x](const metaped::Worn& y) { return otherStyle(x, y); }); })) return;
    auto coversNot = [](const std::vector<metaped::Worn>& a, const std::vector<metaped::Worn>& b) {  // clothing of a's that b hasn't got
        return std::any_of(a.begin(), a.end(), [&b](const metaped::Worn& x) { return metaped::covers(x.cat) && std::none_of(b.begin(), b.end(), [&x](const metaped::Worn& y) { return y.item == x.item; }); });
    };
    if (coversNot(was, on) || coversNot(on, was)) {
        ways.erase(std::remove_if(ways.begin(), ways.end(), [](const metaped::Worn& x) { return !ownStyle(styleOf(x)); }), ways.end());
        if (std::none_of(ways.begin(), ways.end(), [&on](const metaped::Worn& x) {
                return std::any_of(on.begin(), on.end(), [&x](const metaped::Worn& y) { return otherStyle(x, y); }); })) return;
    }
    while (builtAt > 0 && util::now() - builtAt < 2.5 && alive(p)) WAIT(100);  // kBuildLands
    restyle(p, whoLabel(), ways);
}
// A key for a piece whose record holds none, built for p's body: a catalog piece's by the game's key builder, a piece
// outside the catalog the way Extra Pieces builds one (kit and story outfit pieces). The game's own pieces can come with
// no key in their record (a mask bought in its shop or put on in a mission, TheAngryPenguin's report, 0.12.0), and a
// saved outfit used to leave every such piece off when it was worn. 0.12.1: anything else by the game's key builder, as
// wearOnPed puts it on (Wear by Hash: gloves 8C8642BF and a balaclava C0DE3D00 are in neither list, the game builds their
// key, and a saved outfit left them off and said "except 2 pieces the game wouldn't change"). False: nothing knows the piece.
bool builtKey(const Ped& p, uint32_t item, metaped::PieceKey* k, uint32_t pack) {
    if (catalog(item)) return (pack && metaped::pieceKey(p, item, k, nullptr, pack)) || metaped::pieceKey(p, item, k, nullptr);  // 0.15.5 (#546): in the style asked for
    if (!pack) pack = packOn(p, item);  // 0.14.1 (#317): the pack Kerosene put it on in, when it did
    if (extraKey(p, item, pack, k) || (pack && extraKey(p, item, 0, k))) return true;
    return (pack && metaped::pieceKey(p, item, k, nullptr, pack)) || metaped::pieceKey(p, item, k, nullptr);
}

// ---- Costume sets (0.12.1) ----------------------------------------------------------------------------------------
// An animal costume has no head of its own: the game's NPC outfits put a novelty mask on with it (kKitWith, from the ped
// kit files), or a balaclava wrap in its place. In game (0.12.0) the head went on "in the mask's place" only: a balaclava
// or a hat kept the black suit's head (Animal Costume 1 style 2) from showing, and switching to another costume left the
// old head on (the suits share a category, the heads don't come off with them). Now a costume and its head are one set:
// - on: the head's place is cleared first (masks, wraps, hats, helmets) and what was there is kept; then the head goes on,
//   with a real wait for it (it comes from the suit's own kit, just registered, so a memo of an earlier failed load
//   isn't trusted);
// - another costume: the old head comes off, or is swapped for the new one; with no head, what the old head took the
//   place of goes back;
// - the suit taken off: its head comes off too and what the set took the place of goes back (only where nothing else
//   has taken that place since);
// - picked again while its head is missing: the head goes on.
// The state is per ped (PedState), read and written around the waits (a ped's state can be dropped while a job waits).
constexpr uint32_t kHeadPlace[] = {
    0x7505EF42u, 0xAD29236Eu, 0xD06BD5B2u,  // masks, altmasks, proxymasks
    0xBF718B3Au, 0xD2F55047u, 0x398A31B5u,  // wraps (balaclavas), altwraps, proxywraps
    0x9925C067u, 0x1D79B81Cu, 0xF9C3EB12u,  // hats
    0x119F1244u, 0xFC12C26Eu, 0x6AA98185u,  // helmets
};
bool inHeadPlace(uint32_t cat) { return std::find(std::begin(kHeadPlace), std::end(kHeadPlace), cat) != std::end(kHeadPlace); }
const KitWith* headOf(const ExtraItem* xi) {
    if (!xi) return nullptr;
    for (const KitWith& kw : kKitWith)
        if (kw.item == xi->item && kw.pack == xi->pack && kw.with) return &kw;
    return nullptr;
}
bool wearsPiece(const std::vector<metaped::Worn>& on, uint32_t item) {
    return std::any_of(on.begin(), on.end(), [item](const metaped::Worn& x) { return x.item == item; });
}
// Worker fiber: the pieces of `was` back on p where their place is free (nothing else in their category now). How many.
int putBackFree(const Ped& p, const std::vector<metaped::Worn>& was) {
    if (was.empty() || !alive(p)) return 0;
    const std::vector<metaped::Worn> on = everyPiece(p);
    std::vector<metaped::PieceKey> keys;
    for (metaped::Worn x : was) {
        if (std::any_of(on.begin(), on.end(), [&x](const metaped::Worn& y) { return y.item == x.item || y.cat == x.cat; })) continue;
        if (x.keyAt >= 0 || builtKey(p, x.item, &x.key, styleOf(x))) keys.push_back(x.key);
    }
    return keys.empty() ? 0 : wearKeys(p, keys, nullptr);
}
void forgetCostume(const Ped& p) {
    const auto it = g_peds.find(pedKey(p));
    if (it == g_peds.end()) return;
    it->second.costume = it->second.costumeHead = 0;
    it->second.underCostume.clear();
}
// Worker fiber: costume `id` (extra xi) is on p; its head goes on in place of what's on the head, and the set it
// replaced comes off whole. True when its head is on.
bool dressCostume(const Ped& p, const std::string& who, uint32_t id, const ExtraItem* xi) {
    if (!alive(p)) return false;
    const KitWith* kw = headOf(xi);
    const uint32_t head = kw ? kw->with : 0;
    uint32_t oldHead = 0;
    std::vector<metaped::Worn> under;
    {
        const PedState& st = stateOf(p);
        oldHead = st.costumeHead;
        under = st.underCostume;
    }
    std::vector<metaped::Worn> on = everyPiece(p);
    // the old set's head (and any other costume head: one an outfit put on, say) comes off unless it's this set's own
    std::vector<uint32_t> heads;
    for (const KitWith& k : kKitWith) heads.push_back(k.with);
    int off = 0;
    for (const metaped::Worn& x : on)
        if (x.item != head && (x.item == oldHead || std::find(heads.begin(), heads.end(), x.item) != heads.end()) && metaped::removeItem(p, x.item, nullptr)) ++off;
    if (!head) {  // a costume with no head: what the old head took the place of goes back
        if (off) for (int i = 0; i < 3; ++i) WAIT(0);
        const int back = putBackFree(p, under);
        PedState& st = stateOf(p);
        st.costume = id;
        st.costumeHead = 0;
        st.underCostume.clear();
        util::log("wardrobe: costume %08X on %s: no head of its own; %d old head(s) off, %d piece(s) it had replaced back", id, who.c_str(), off, back);
        return false;
    }
    if (wearsPiece(on, head) && !off) {  // already in place
        PedState& st = stateOf(p);
        st.costume = id;
        st.costumeHead = head;
        return true;
    }
    // the head's place cleared: what's there is kept, to go back when the set comes off
    for (const metaped::Worn& x : on) {
        if (!inHeadPlace(x.cat) || x.item == head || x.item == oldHead || std::find(heads.begin(), heads.end(), x.item) != heads.end()) continue;
        if (!wearsPiece(under, x.item)) under.push_back(x);
        if (metaped::removeItem(p, x.item, nullptr)) ++off;
    }
    if (off) for (int i = 0; i < 3; ++i) WAIT(0);
    // its keys may be remembered as never loading (its kit wasn't registered then): the suit just registered it
    std::vector<uint32_t> items{head};
    for (uint32_t a : kitAlts(head, kw->withPack)) items.push_back(a);
    for (auto k = g_neverLoaded.begin(); k != g_neverLoaded.end();)
        k = std::find(items.begin(), items.end(), uint32_t(k->first)) != items.end() ? g_neverLoaded.erase(k) : std::next(k);
    const ExtraItem* hx = extra(head, kw->withPack);
    const std::string label = hx ? xlabel(*hx) : std::string("head");
    bool ok = wearOnPed(p, who, head, label, true, kw->withPack);
    if (!ok && alive(p) && !superseded()) {  // once more: a build or the kit may still have been landing
        WAIT(500);
        ok = wearOnPed(p, who, head, label, true, kw->withPack);
    }
    if (!game::exists(p)) return false;
    PedState& st = stateOf(p);
    st.costume = id;
    st.costumeHead = ok ? head : 0;
    st.underCostume = under;
    util::log("wardrobe: costume %08X on %s: its head %08X %s; %d piece(s) off its place, %zu kept to put back", id, who.c_str(), head,
              ok ? "went on too" : "didn't go on", off, under.size());
    return ok;
}
// Worker fiber: `item` came off p by hand. The costume set's suit: its head comes off too, and what the set took the
// place of goes back. Its head alone: the set has no head now (the suit coming off still puts things back).
void costumeOff(const Ped& p, const std::string& who, uint32_t item) {
    const auto it = g_peds.find(pedKey(p));
    if (it == g_peds.end() || !item) return;
    if (item == it->second.costumeHead) { it->second.costumeHead = 0; return; }
    if (item != it->second.costume) return;
    const uint32_t head = it->second.costumeHead;
    const std::vector<metaped::Worn> under = it->second.underCostume;
    forgetCostume(p);
    if (!alive(p)) return;
    bool headOff = false;
    if (head && wearsPiece(everyPiece(p), head) && metaped::removeItem(p, head, nullptr)) {
        headOff = true;
        for (int i = 0; i < 3; ++i) WAIT(0);
    }
    const int back = putBackFree(p, under);
    util::log("wardrobe: costume %08X off %s: its head %s, %d of %zu piece(s) it had replaced back", item, who.c_str(),
              headOff ? "off too" : "wasn't on", back, under.size());
}
// Worker fiber: p made to wear exactly `want` (a saved outfit's 1:1 list), piece by piece. Pieces it doesn't have come
// off by item (only clothing, accessories, hair and catalog pieces: a piece of an unknown category can be part of the
// body); pieces it has that p lacks go on by their own key, or one built for them (builtKey). Hair only comes off once
// the saved hair is on in its place (a ped's own hair may have no key). Three passes; *left gets what still differs.
// True when p wears exactly that.
// The pack the outfit wants a piece outside the catalog in: its saved key's, else its live:ITEM:PACK token's (0 unknown).
uint32_t wantPack(const metaped::Worn& w, const PackMap* packs) {
    if (catalog(w.item)) return 0;
    if (w.keyAt >= 0 && w.key.lo) return uint32_t(w.key.lo >> 32);
    return packIn(packs, w.item);
}
bool wornAs(const Ped& p, uint32_t on, const metaped::Worn& want, const PackMap* packs) {
    const uint32_t wp = wantPack(want, packs);
    if (!samePiece(want.item, on, wp)) return false;
    if (!wp) return true;
    const uint32_t op = packOn(p, on);
    return !op || op == wp;
}
// Worker fiber (0.15.5): these pieces off p, together. In game (2026-12-29) a hoodie, shoes and nails stayed on after an outfit
// without them: taking off a piece that changes how another one is drawn (a hoodie, shorts, trousers, make-up brows) makes the
// game build the whole look again from what is on but that ONE piece (0x02798B60 -> 0x027992C0). Several asked for at once are
// as many builds, the last to land wins, and it brings the others back. So: one call for all their categories (one build), wait
// until they're gone, and what shares its category with a piece that stays comes off by itself, each gone before the next.
// coming: pieces just put on; one that doesn't show yet keeps its category out of that call (it would go too).
// The pieces that are still on after it.
std::vector<uint32_t> takeOffAll(const Ped& p, const std::vector<metaped::Worn>& off, const std::vector<metaped::Worn>& coming = {}) {
    auto in = [](const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& x) { return x.item == item; }); };
    std::vector<metaped::Worn> on;
    auto left = [&](const std::vector<uint32_t>& items, double most) {  // waits until they're gone; the ones that aren't
        std::vector<uint32_t> still = items;
        for (const double t0 = util::now(); !still.empty() && alive(p);) {
            WAIT(50);
            bool ok = false;
            const std::vector<metaped::Worn> now = everyPiece(p, &ok);
            if (ok && !now.empty()) still.erase(std::remove_if(still.begin(), still.end(), [&](uint32_t i) { return !in(now, i); }), still.end());
            if (util::now() - t0 >= most) break;
        }
        return still;
    };
    if (off.empty() || !alive(p) || !metaped::worn(p, &on, nullptr)) return {};
    std::vector<uint32_t> cats, whole, art, single;
    for (const metaped::Worn& x : off) {
        if (!x.item || !in(on, x.item)) continue;
        const bool awaited = std::any_of(coming.begin(), coming.end(), [&](const metaped::Worn& y) { return y.cat == x.cat && !in(on, y.item); });
        const bool alone = x.cat && !awaited && std::all_of(on.begin(), on.end(), [&](const metaped::Worn& y) { return y.cat != x.cat || (y.item && in(off, y.item)); });
        if (alone) {
            whole.push_back(x.item);
            if (std::find(cats.begin(), cats.end(), x.cat) == cats.end()) cats.push_back(x.cat);
        } else (tattoos::is(x.cat) ? art : single).push_back(x.item);  // a tattoo changes nothing else: those go together
    }
    if (!cats.empty()) {
        const bool sent = metaped::remove(p, cats, nullptr);
        for (uint32_t i : sent ? left(whole, 1.5) : whole) single.push_back(i);
    }
    for (uint32_t i : art) metaped::removeItem(p, i, nullptr);
    std::vector<uint32_t> stayed = art.empty() ? art : left(art, 1.0);
    int refused = 0;  // two in a row that don't come off: the game holds on to them, so the rest are asked for with a short wait
    for (uint32_t i : single) {
        if (alive(p) && metaped::removeItem(p, i, nullptr) && left({i}, refused < 2 ? 1.0 : 0.3).empty()) { refused = 0; continue; }
        ++refused;
        stayed.push_back(i);
    }
    return stayed;
}
// face (0.15.5): want is a saved outfit, so nails, make-up, brows, lashes and hair colours it doesn't have come off too.
bool exactly(const Ped& p, const std::vector<metaped::Worn>& wantIn, const std::string& who, std::vector<metaped::Worn>* left, const PackMap* packs, bool face) {
    // 0.12.1: a body layer taken off in Body Layers stays off: an outfit saved with it on doesn't put it back (Body Layers
    // would take it off again, and the outfit would say it "wouldn't change")
    std::vector<metaped::Worn> want;
    for (const metaped::Worn& x : wantIn)
        if (!layerKeptOff(p, x.item)) want.push_back(x);
    // 0.14.1 (#317): matched as the same piece by any of its items and in the outfit's pack (wornAs), not by item alone
    auto isOn = [&](const std::vector<metaped::Worn>& on, const metaped::Worn& w) {
        return std::any_of(on.begin(), on.end(), [&](const metaped::Worn& y) { return wornAs(p, y.item, w, packs); });
    };
    auto wanted = [&](uint32_t item) { return std::any_of(want.begin(), want.end(), [&](const metaped::Worn& w) { return wornAs(p, item, w, packs); }); };
    std::vector<metaped::Worn> extra, missing, fixedNot;
    std::vector<uint32_t> tried;  // a piece that didn't go on isn't tried again (each try waits for its files)
    // 0.14.5 (#364): the body's own head and torso (only a build puts them on), not a wardrobe piece filed with them
    auto bodyOnly = [](const metaped::Worn& w) { return metaped::buildPart(w.cat) && !(catalog(w.item) && !isBody(w.item)); };
    // 0.15.5, in game (2026-12-29): from an outfit with Lucia's own brows and lashes into one saved with a barber's make-up,
    // she wore both: such pieces were never taken off. Now they are when the outfit doesn't have them, and so is a kind of
    // piece Kerosene doesn't know, but only with the outfit's own head and body on: with those, it was whole without them.
    auto ownFace = [&](const std::vector<metaped::Worn>& on) {
        bool head = false;
        for (const metaped::Worn& x : want) {
            if (!bodyOnly(x)) continue;
            if (!isOn(on, x)) return false;
            head = head || x.cat == 0x378AD10Cu || x.cat == 0xC43CD230u || x.cat == 0x61326BC9u;
        }
        return head;
    };
    auto comesOff = [](const metaped::Worn& x) {
        return x.item && (metaped::facePiece(x.cat) || !(metaped::bodyPart(x.cat) || metaped::listable(x.cat) || catalog(x.item) || tattoos::is(x.cat)));
    };
    bool own = false, colourOff = false;
    for (int pass = 1; pass <= 3; ++pass) {
        std::vector<metaped::Worn> on = everyPiece(p);
        if (on.empty()) break;
        own = face && ownFace(on);
        extra.clear();
        missing.clear();
        fixedNot.clear();
        for (const metaped::Worn& x : want) {
            if (isOn(on, x)) continue;
            metaped::Worn y = x;
            const bool fresh = std::find(tried.begin(), tried.end(), x.item) == tried.end();
            // the head and the body only come with a build (metaped::buildPart): never by a key built here
            // 0.14.5 (#364): but a wardrobe piece the game files under the body's own categories is clothing, and goes
            // on by its key like any other. The Mesh Long Sleeve Top is a basetops piece (see-through, it takes the
            // torso layer's place): the build put it on, the 1:1 pieces put on after it took it off again, and it was
            // never tried again ("only the game's build puts it on"), so a saved outfit came back without it.
            if (fresh && (y.keyAt >= 0 || (!bodyOnly(y) && builtKey(p, y.item, &y.key, catalog(y.item) ? styleOf(x) : wantPack(x, packs))))) missing.push_back(y);
            else fixedNot.push_back(x);
        }
        for (const metaped::Worn& x : on) {
            if (wanted(x.item)) continue;
            if (own && comesOff(x)) { extra.push_back(x); continue; }
            if (metaped::bodyPart(x.cat) || !(metaped::listable(x.cat) || catalog(x.item) || tattoos::is(x.cat))) { fixedNot.push_back(x); continue; }
            // hair: only when no saved hair of the same kind is still missing (it would leave them bald)
            if (metaped::hair(x.cat) && std::any_of(fixedNot.begin(), fixedNot.end(), [&x](const metaped::Worn& y) { return y.cat == x.cat; })) {
                fixedNot.push_back(x);
                continue;
            }
            extra.push_back(x);
        }
        if (extra.empty() && missing.empty()) break;
        util::log("wardrobe: %s, 1:1 (pass %d): off %s; on %s", who.c_str(), pass, pieceList(extra).c_str(), pieceList(missing).c_str());
        // the missing first, so hair is never left off
        // 0.14.1 (#317): a piece outside the catalog with no key of its own goes on the way Extra Pieces puts it on
        // (wearOnPed: its NPC kit registered first, its other items tried, in the outfit's pack); the rest by key together
        std::vector<metaped::PieceKey> keys;
        std::vector<uint32_t> didnt, noRoom;
        // 0.15.5 (#551): with no room for both at once (64 pieces), what comes off this pass anyway comes off first, but hair
        const bool tight = on.size() + missing.size() > size_t(metaped::kMostPieces);
        if (tight) {
            std::vector<metaped::Worn> first;
            for (const metaped::Worn& x : extra)
                if (!metaped::hair(x.cat)) first.push_back(x);
            takeOffAll(p, first);
        }
        for (const metaped::Worn& x : missing) {
            tried.push_back(x.item);
            if (x.keyAt < 0 && !catalog(x.item) && ::wardrobe::extra(x.item)) {
                const double asked = util::now();
                if (!wearOnPed(p, who, x.item, itemName(x.item), true, wantPack(x, packs))) {
                    didnt.push_back(uint32_t(x.key.lo));
                    if (metaped::fullAt() >= asked) noRoom.push_back(uint32_t(x.key.lo));
                }
            } else {
                keys.push_back(x.key);
            }
        }
        if (!keys.empty()) wearKeys(p, keys, &didnt, &noRoom);
        for (const metaped::Worn& y : missing) {
            auto gone = std::find(noRoom.begin(), noRoom.end(), uint32_t(y.key.lo));
            if (gone == noRoom.end()) continue;
            tried.erase(std::remove(tried.begin(), tried.end(), y.item), tried.end());  // there may be room in the next pass
            // hair in place of hair: the old off first here, and back on if the new one still doesn't go on: never bald
            const auto old = std::find_if(extra.begin(), extra.end(), [&y](const metaped::Worn& x) { return metaped::hair(x.cat) && x.cat == y.cat; });
            if (old == extra.end() || !metaped::removeItem(p, old->item, nullptr)) continue;
            if (wearKeys(p, {y.key}, nullptr) > 0) didnt.erase(std::remove(didnt.begin(), didnt.end(), uint32_t(y.key.lo)), didnt.end());
            else putBack(p, {*old});
        }
        // 0.14.5 (Discord): on a look from Wear Their Look, the outfit's clothes, accessories and hair are changes to it,
        // kept with it as the Wardrobe's single pieces are (wearOnPed's own wearlook::pieceOn), so a load or the look put
        // on again brings them back (no-ops off a look, or while the look itself goes on)
        auto keptWithLook = [](const metaped::Worn& x) { return g_ownBack ? false : metaped::listable(x.cat) || metaped::hair(x.cat) || isBeardCat(x.cat); };
        for (const metaped::Worn& x : missing)
            if (x.keyAt >= 0 || catalog(x.item) || !::wardrobe::extra(x.item))  // the rest went on by wearOnPed
                if (keptWithLook(x) && std::find(didnt.begin(), didnt.end(), uint32_t(x.key.lo)) == didnt.end()) wearlook::pieceOn(p, x);
        // What went on shows first: a build started by taking a piece off is of what is on at that moment, and would lose it
        if (!missing.empty()) {
            WAIT(250);
            for (const double t0 = util::now(); alive(p) && util::now() - t0 < 1.5; WAIT(50)) {
                const std::vector<metaped::Worn> now = everyPiece(p);
                if (std::all_of(missing.begin(), missing.end(), [&](const metaped::Worn& y) {
                        return std::find(didnt.begin(), didnt.end(), uint32_t(y.key.lo)) != didnt.end() || isOn(now, y); })) break;
            }
        }
        std::vector<metaped::Worn> off;
        const std::vector<metaped::Worn> shows = missing.empty() ? missing : everyPiece(p);
        for (const metaped::Worn& x : extra) {
            // hair stays while the saved hair of its kind didn't go on (a built key can be refused): never bald
            if (metaped::hair(x.cat) && std::any_of(missing.begin(), missing.end(), [&](const metaped::Worn& y) {
                    return y.cat == x.cat && (std::find(didnt.begin(), didnt.end(), uint32_t(y.key.lo)) != didnt.end() || !isOn(shows, y)); }))
                continue;
            off.push_back(x);
            if (own && comesOff(x)) colourOff = colourOff || colourItem(x.item);
            if (keptWithLook(x)) wearlook::pieceOff(p, x.item);  // 0.14.5: as above
        }
        const std::vector<uint32_t> stayed = takeOffAll(p, off, missing);
        if (!stayed.empty()) util::log("wardrobe: %s, 1:1 (pass %d): %zu of %zu didn't come off", who.c_str(), pass, stayed.size(), off.size());
        if (missing.empty() && !off.empty() && stayed.size() >= off.size()) break;  // nothing moves any more
    }
    // 0.15.0 (#423): the outfit's hair colour went on just now, by its key: built whole to show, as a single one is
    if (colourOff || std::any_of(tried.begin(), tried.end(), colourItem)) buildColour(p, who, face);
    // 0.15.5 (#546): the pieces that a build put on, or that were on already, worn as they were when it was saved
    std::vector<metaped::Worn> diff;
    restyle(p, who, want, &diff);
    const std::vector<uint32_t> restyled = wearparts::items(diff);
    // What still differs, read once more.
    std::vector<metaped::Worn> on = everyPiece(p);
    for (const metaped::Worn& x : want)
        if (!isOn(on, x) && std::find(restyled.begin(), restyled.end(), x.item) == restyled.end()) diff.push_back(x);
    for (const metaped::Worn& x : on)
        if (!wanted(x.item)) diff.push_back(x);
    if (left) *left = diff;
    if (diff.empty()) util::log("wardrobe: %s wears exactly the saved %zu pieces", who.c_str(), want.size());
    else util::log("wardrobe: %s differs from the saved outfit in %zu piece%s: %s", who.c_str(), diff.size(), diff.size() == 1 ? "" : "s",
                   pieceList(diff).c_str());
    // 0.14.5 (#364): why each piece still differs, by name. A saved piece that came back without its top (crimzind's
    // mesh top) said only "the game wouldn't change": a piece with no key saved and none the game could build, a head
    // or body piece (only a build puts those on) and a piece of a category Kerosene doesn't know (left on: it can be
    // part of the body) were never tried, and nothing said so. The log only: what's put on and taken off is unchanged.
    for (const metaped::Worn& x : diff) {
        const bool saved = wanted(x.item);  // in the outfit, not on (else on, not in it)
        const char* why;
        if (std::any_of(on.begin(), on.end(), [&x](const metaped::Worn& y) { return y.item == x.item; }) && saved) why = "on, but not worn the way it was saved (tucked, rolled...)";
        else if (saved && on.size() >= size_t(metaped::kMostPieces)) why = "no room: the game holds no more pieces on one ped";
        else if (saved && std::find(tried.begin(), tried.end(), x.item) != tried.end()) why = "put on, but the game didn't keep it";
        else if (saved && std::find(restyled.begin(), restyled.end(), x.item) != restyled.end()) why = "off to be worn the way it was saved, and the game didn't put it back on";
        else if (saved && bodyOnly(x)) why = "a head or body piece: only the game's build puts it on";
        else if (saved) why = "no key saved with it and none the game could build: not tried";
        else if (own && comesOff(x)) why = "on, not in the outfit: came back on or couldn't be taken off";
        else if (metaped::bodyPart(x.cat)) why = "a body part: left as it is";
        else if (!(metaped::listable(x.cat) || catalog(x.item) || tattoos::is(x.cat))) why = "a category Aerosine doesn't know: left on (it can be part of the body)";
        else why = "on, not in the outfit: came back on or couldn't be taken off";
        util::log("wardrobe:   %s %s:%08X (%s): %s", saved ? "saved, not on:" : "on, not saved:", metaped::name(x.cat).c_str(), x.item,
                  itemName(x.item).c_str(), why);
    }
    return diff.empty();
}
std::string modelId(const Ped& p) {
    const uint64_t key = game::modelOf(p);
    const models::Model* m = models::find(models::PEDS, key);
    return m ? util::lower(m->name) : util::fmt("0x%016llX", (unsigned long long)key);
}
std::string slotKey(int slot) { return util::fmt("slot.%d", slot); }
uint64_t modelOfId(const std::string& id) {
    const bool hex = id.size() > 2 && id[0] == '0' && (id[1] == 'x' || id[1] == 'X');
    return hex ? strtoull(id.c_str() + 2, nullptr, 16) : util::modelKey(id);
}
std::string encode(const Outfit& o) {
    std::string out;
    auto add = [&](const std::string& t) { out += (out.empty() ? "" : ",") + t; };
    if (o.look >= 0) add(util::fmt("look:%d", o.look));
    for (const metaped::PieceKey& k : o.keys) add(util::fmt("%016llX:%08X", (unsigned long long)k.lo, k.hi));
    for (uint32_t it : o.minus) add(util::fmt("-%08X", it));
    for (uint32_t it : o.kept) add(util::fmt("?%08X", it));
    const std::string ex = exactTokens(o.exact);
    if (!ex.empty()) out += out.empty() ? ex.substr(1) : ex;
    if (o.clothes) add(kClothesMark);
    return out;
}
Outfit decode(const std::string& s) {
    Outfit o;
    o.saved = true;
    for (std::string e : util::split(s, ',')) {
        e = util::trim(e);
        if (e.empty()) continue;
        if (e == kClothesMark) { o.clothes = true; continue; }
        if (exactToken(e, &o.exact)) continue;
        if (e.rfind("look:", 0) == 0) { o.look = atoi(e.c_str() + 5); continue; }
        if (e[0] == '-' || e[0] == '?') {
            if (const uint32_t it = uint32_t(strtoul(e.c_str() + 1, nullptr, 16))) (e[0] == '-' ? o.minus : o.kept).push_back(it);
            continue;
        }
        const size_t c = e.find(':');
        if (c == std::string::npos) continue;
        metaped::PieceKey k;
        k.lo = strtoull(e.substr(0, c).c_str(), nullptr, 16);
        k.hi = uint32_t(strtoul(e.substr(c + 1).c_str(), nullptr, 16));
        if (uint32_t(k.lo)) o.keys.push_back(k);
    }
    return o;
}
struct Slot {
    uint64_t model = 0;
    std::string id;  // the model's own name, or 0x key
    Outfit o;
    bool empty() const { return !model || o.empty(); }
};
Slot readSlot(const util::Ini& ini, int slot) {
    Slot s;
    const std::string v = ini.get(slotKey(slot));
    const size_t bar = v.find('|');
    if (bar == std::string::npos) return s;
    s.id = util::trim(v.substr(0, bar));
    s.model = s.id.empty() ? 0 : modelOfId(s.id);
    s.o = decode(v.substr(bar + 1));
    return s;
}
std::string slotWho(const Slot& s) { return peds::nameOf(s.model); }
std::string slotSummary(const Slot& s) {
    if (s.empty()) return i18n::tr("Empty: save one first.");
    if (s.o.clothes) return util::fmt(i18n::tr("%s: %d pieces, clothes only").c_str(), slotWho(s).c_str(), s.o.pieces());
    if (!s.o.exact.empty()) return util::fmt(i18n::tr("%s: %d pieces, saved 1:1").c_str(), slotWho(s).c_str(), int(s.o.exact.size()));
    return s.o.look >= 0 ? util::fmt(i18n::tr("%s: look %d and %d more").c_str(), slotWho(s).c_str(), s.o.look, int(s.o.keys.size()))
                         : util::fmt(i18n::tr("%s: %d pieces").c_str(), slotWho(s).c_str(), int(s.o.keys.size()));
}
// How many outfit slots a list has (count.slots: any model's; count.jason / count.lucia: a story character's): 15 at
// first, 5 more each time Add More Slots is pressed.
int slotCount(const util::Ini& ini, const std::string& which) {
    return std::max(kOutfitSlots, std::min(kMostSlots, ini.geti("count." + which, kOutfitSlots)));
}
int slotCount(const std::string& which) {
    util::Ini ini;
    ini.load(outfitsPath());
    return slotCount(ini, which);
}
// The name belongs to a slot, never to its encoded pieces. Keep it when updating the outfit.
// 0.14.5 (#372, CodeRabbit's review): a named row keeps the key its numbered label had, so a Favorite or Key Binding made
// on "Wear Outfit 1" still finds it once it's named (and once the name is cleared); g_namedRows pairs them, in the order
// the rows are made, and keepNumberedKeys gives each named row its old key once its page is built.
std::vector<std::pair<std::string, std::string>> g_namedRows;  // {the label shown, the numbered label it stands for}
std::string outfitLabel(const util::Ini& ini, const std::string& key, int n, const std::string& fallback,
                        const std::string& prefix = {}) {
    // 0.14.5 (#372): a name shows only on a slot that holds an outfit. An earlier build deletes an outfit's pieces but not
    // its name, which would come back on the empty slot and on the next outfit saved there.
    const std::string name = ini.get(key).empty() ? std::string() : ini.get(key + ".name");
    if (name.empty()) return fallback;
    std::string shown = prefix + util::fmt("%d. %s", n, name.c_str());
    g_namedRows.emplace_back(shown, fallback);
    return shown;
}
void keepNumberedKeys(ui::Menu& m) {
    size_t next = 0;
    for (ui::Item& it : m.items)
        if (next < g_namedRows.size() && it.key == g_namedRows[next].first) it.key = g_namedRows[next++].second;
    g_namedRows.clear();
}
// A name left on an empty slot (see outfitLabel) goes before an outfit is saved there.
void dropOrphanName(const std::string& key) {
    util::Ini ini;
    if (!ini.load(outfitsPath()) || !ini.get(key).empty() || ini.get(key + ".name").empty()) return;
    ini.set(key + ".name", "");
    saveOutfits(ini);
}

void renameOutfits(ui::Menu& m) {
    util::Ini ini;
    ini.load(outfitsPath());
    auto row = [&](const std::string& key, int n, const std::string& who) {
        const std::string outfit = ini.get(key), name = ini.get(key + ".name");
        if (outfit.empty()) return;
        m.action(outfitLabel(ini, key, n, util::fmt(i18n::tr("Outfit %d").c_str(), n)),
                 "Type a name or leave it blank to use the outfit number again.", [key, outfit, name] {
            ui::textInput(i18n::tr("New name:"), name, [key, outfit, name](const std::string& typed) {
                if (typed == name) return;
                util::Ini current;
                if (!current.load(outfitsPath()) || current.get(key) != outfit || current.get(key + ".name") != name)
                    return util::notify("Outfit changed. Reopen the list and try again.");
                current.set(key + ".name", typed);
                if (!saveOutfits(current)) return util::notify("Couldn't write outfits.ini");
                ui::refresh();
            });
        }).val([who] { return who; })
            .saveAs("Rename " + key);  // 0.14.5 (#372): its owner and slot (jason_1, slot.2), never a story and a shared slot alike
    };
    if (g_liveMode != Live::Npc) {
        const std::string story = whoMale() ? "jason" : "lucia", who = whoLabel();
        for (int n = 1, most = slotCount(ini, story); n <= most; ++n)
            row(util::fmt("%s_%d", story.c_str(), n), n, who);
    }
    for (int n = 1, most = slotCount(ini, "slots"); n <= most; ++n) {
        const Slot sl = readSlot(ini, n);
        if (!sl.empty()) row(slotKey(n), n, slotWho(sl));
    }
    if (m.items.empty()) m.info("Outfits", "No saved outfits.", [] { return std::string("0"); });
    g_namedRows.clear();  // its rows have keys of their own (above)
}

// 5 more slots in a list (count.<which> in outfits.ini).
void addSlots(const std::string& which) {
    util::Ini ini;
    ini.load(outfitsPath());
    const int n = std::min(kMostSlots, slotCount(ini, which) + kMoreSlots);
    ini.seti("count." + which, n);
    saveOutfits(ini);
    util::notify(i18n::tr("%d outfit slots").c_str(), n);
}
// The Add More Slots row at the bottom of a list of outfit slots.
void addSlotsRow(ui::Menu& m, const std::string& which) {
    const int now = slotCount(which);
    if (now >= kMostSlots) return;
    m.action(i18n::tr("Add More Slots"), util::fmt(i18n::tr("%d more outfit slots here (%d now, up to %d).").c_str(), kMoreSlots, now, kMostSlots),
             [which] { addSlots(which); ui::refresh(); })
        .val([now] { return util::fmt("%d", now); });
}
// Outfits filed per model by earlier 0.10.0 builds (model.<model>_N): into free slots, once. True when any moved.
bool migrateOutfits(util::Ini& ini) {
    std::vector<std::pair<std::string, std::string>> old;
    for (const auto& kv : ini.kv)
        if (kv.first.rfind("model.", 0) == 0 && !kv.second.empty() && kv.first.find(' ') == std::string::npos) old.push_back(kv);
    bool moved = false;
    for (const auto& [k, v] : old) {
        const size_t us = k.rfind('_');
        if (us == std::string::npos || us <= 6) continue;
        int free = 0;
        for (int i = 1; i <= slotCount(ini, "slots") && !free; ++i)
            if (ini.get(slotKey(i)).empty()) free = i;
        if (!free) { util::log("wardrobe: no free outfit slot for %s (kept as it is)", k.c_str()); break; }
        ini.set(slotKey(free), k.substr(6, us - 6) + "|" + v);
        ini.set(slotKey(free) + ".name", "");  // 0.14.5 (#372): a name left on the free slot isn't this outfit's
        ini.set(k, "");
        util::log("wardrobe: outfit %s moved to slot %d", k.c_str(), free);
        moved = true;
    }
    return moved;
}

// What p wears now, as an outfit. sameModelLook: the look may be used (false when it's going on a ped of another model).
Outfit capture(const Ped& p, bool sameModelLook = true) {
    Outfit o;
    const std::vector<Piece> on = piecesOn(p);
    std::vector<uint32_t> items, loose;  // loose: no key and not in the catalog
    for (const Piece& q : on) {
        items.push_back(q.item);
        if (!q.keyed && !catalog(q.item)) loose.push_back(q.item);
    }
    const uint64_t model = game::modelOf(p);
    const auto sigs = g_lookItems.find(model);
    const std::vector<uint32_t>* sig = nullptr;
    if (sameModelLook && !loose.empty() && sigs != g_lookItems.end()) {
        // the look it wears: the one Kerosene put on last, else the one holding all its keyless pieces (most in common)
        const int last = lastLook(p);
        const auto it = sigs->second.find(last);
        if (it != sigs->second.end()) o.look = last, sig = &it->second;
        size_t best = 0;
        for (const auto& [look, have] : sigs->second) {
            if (sig) break;
            const bool holds = std::all_of(loose.begin(), loose.end(), [&](uint32_t x) { return std::binary_search(have.begin(), have.end(), x); });
            size_t common = 0;
            for (uint32_t x : items) common += std::binary_search(have.begin(), have.end(), x) ? 1 : 0;
            if (holds && common > best) best = common, o.look = look;
        }
        if (!sig && o.look >= 0) sig = &sigs->second.at(o.look);
    }
    for (const Piece& q : on) {
        if (sig && std::binary_search(sig->begin(), sig->end(), q.item)) continue;  // comes with the look
        if (q.keyed) o.keys.push_back(q.key);
        else if (catalog(q.item)) o.keys.push_back(metaped::PieceKey{q.item, 0, -1});
        else if (const ExtraItem* x = extra(q.item)) {  // a kit or story piece with no key in its record: built for the body (keyFor)
            const uint32_t pack = packOn(p, q.item);  // 0.14.1 (#317): the pack it went on in, not the first one listed
            o.keys.push_back(metaped::PieceKey{q.item | (uint64_t(pack ? pack : x->pack) << 32), 0, -1});
        }
        else o.kept.push_back(q.item);
    }
    if (sig)
        for (uint32_t x : *sig)
            if (std::find(items.begin(), items.end(), x) == items.end()) o.minus.push_back(x);
    return o;
}
// The key of `k`'s piece for p's body: the same key when it was made for the same body, else built again for p (the
// same item and pack); a piece outside the catalog as Extra Pieces builds its key (0.12.0). False: the piece has no
// version for that body.
bool keyFor(const Ped& p, const metaped::PieceKey& k, metaped::PieceKey* out) {
    if (k.hi && int((k.hi & 0xFF) >> 4) == metaped::bodyGender(p)) { *out = k; return true; }  // key byte 8: gender << 4 | 1
    if (k.hi && metaped::pieceKey(p, uint32_t(k.lo), out, nullptr, uint32_t(k.lo >> 32))) return true;  // its pack, this body
    if (!catalog(uint32_t(k.lo)) && builtKey(p, uint32_t(k.lo), out, uint32_t(k.lo >> 32))) return true;  // an extra piece
    return metaped::pieceKey(p, uint32_t(k.lo), out, nullptr);                                        // the default pack
}
// Worker fiber: dress p in an outfit (a saved one, or another ped's look), 1:1: its look first when it has one, then
// every listed piece the outfit doesn't have off, and the pieces it has that p lacks on. Covering clothes on a ped with
// no body under them, and hair, only come off where a piece of the outfit took their place.
void dressPedIn(Ped p, const std::string who, const Outfit o, const std::string what) {
    if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    if (o.empty()) return util::notify(i18n::tr("%s: %s has nothing in it").c_str(), who.c_str(), what.c_str());
    // Clothes Only: an outfit saved with it, or any saved outfit while it's on, changes clothing and accessories only; what
    // else p wears now (hair, makeup, the body...) is read before anything changes, and stays. Dress Like Me and Copy
    // NPC copy a ped's look as it is, whatever the switch.
    const bool clothes = o.clothes || (o.saved && clothesOnly());
    std::vector<metaped::Worn> wasOn;
    if (clothes) {
        bool ok = false;
        wasOn = everyPiece(p, &ok);
        if (!ok) {  // it would all come off as "not in the outfit"
            util::log("wardrobe: %s not put on %s: clothes only, and what they wear couldn't be read", what.c_str(), who.c_str());
            return util::notify("Wardrobe unavailable");
        }
    }
    if (clothes && o.look < 0 && p == game::me() && wearlook::active()) {
        std::vector<metaped::Worn> saved = clothesOf(o.exact);
        if (o.exact.empty())
            for (const metaped::PieceKey& k : o.keys) {
                metaped::Worn w;
                if (!outfitClothing(uint32_t(k.lo), o.exact, o.clothes) || !keyFor(p, k, &w.key)) continue;
                w.item = uint32_t(k.lo);
                w.keyAt = 0;
                saved.push_back(w);
            }
        return clothesOverLook(p, saved, wasOn, who, what);
    }
    if (p == game::me() && wearlook::active()) {  // the look you wear off first (it would come back)
        wearlook::takeOff(nullptr, true);
        p = game::me();  // built afresh: the ped you play now is a new one
        if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    }
    if (leftAlone(p)) return;
    snapshot(p);
    std::vector<metaped::Component> before, after;
    metaped::look(p, &before, nullptr);
    if (o.look >= 0) {
        std::string why;
        const looks::Result r = looks::wear(p, o.look, &why);
        if (r != looks::Result::Done) {
            util::log("wardrobe: dressing %s in %s: its look %d: %s (%s)", who.c_str(), what.c_str(), o.look, looks::text(r), why.c_str());
            if (!game::exists(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
            return util::notify(i18n::tr("%s: look %d didn't go on: %s").c_str(), who.c_str(), o.look, i18n::tr(why).c_str());
        }
        std::vector<metaped::Component> mid;
        settle(p, before, &mid);
        if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
        learnLook(p, o.look);
    }
    // What it should wear: the look's pieces (now on) but the ones taken off, the saved pieces for this body, and what
    // couldn't be saved if it's still on.
    std::vector<metaped::PieceKey> mine;
    int noFit = 0;
    for (const metaped::PieceKey& k : o.keys) {
        metaped::PieceKey own;
        if (clothes && !outfitClothing(uint32_t(k.lo), o.exact, o.clothes)) continue;  // Clothes Only: an older outfit's hair or makeup isn't put on
        if (keyFor(p, k, &own)) mine.push_back(own);
        else ++noFit;
    }
    std::vector<uint32_t> target(o.kept);
    const std::vector<Piece> now = piecesOn(p);
    // after its look: what the look put on, but the pieces it lists as off; a catalog piece left from before (never part of
    // a model's own look) stays only if the outfit has it
    if (o.look >= 0)
        for (const Piece& q : now)
            if (std::find(o.minus.begin(), o.minus.end(), q.item) == o.minus.end() && !catalog(q.item)) target.push_back(q.item);
    for (const metaped::PieceKey& k : mine) target.push_back(uint32_t(k.lo));
    auto wanted = [&](uint32_t item) { return std::find(target.begin(), target.end(), item) != target.end(); };
    std::vector<uint32_t> cats;
    metaped::read(p, &cats, nullptr);
    const bool body = storyPedNow(p) || metaped::hasBody(cats);
    int off = 0;
    // Held back, off only once a piece of the outfit takes their place: covering clothes on a ped with no body under them,
    // and hair (its own hair may have no key, so taking a hairstyle off could leave it bald).
    std::vector<Piece> held;
    for (const Piece& q : now) {
        if (wanted(q.item)) continue;
        if (clothes && !clothingItem(q.item, q.cat)) continue;  // Clothes Only: only clothing and accessories come off
        if ((metaped::covers(q.cat) && !body) || metaped::hair(q.cat)) { held.push_back(q); continue; }
        if (metaped::removeItem(p, q.item, nullptr)) ++off;
    }
    if (off) WAIT(200);
    std::vector<metaped::PieceKey> toWear;
    for (const metaped::PieceKey& k : mine)
        if (std::find_if(now.begin(), now.end(), [&](const Piece& q) { return q.item == uint32_t(k.lo); }) == now.end()) toWear.push_back(k);
    std::vector<uint32_t> missing;
    const int on = toWear.empty() ? 0 : wearKeys(p, toWear, &missing);
    if (!held.empty()) {
        std::vector<metaped::Worn> w;
        metaped::worn(p, &w, nullptr);
        for (const Piece& q : held) {
            const bool replaced = std::any_of(w.begin(), w.end(), [&](const metaped::Worn& x) { return x.cat == q.cat && x.item != q.item && wanted(x.item); });
            if (replaced && metaped::removeItem(p, q.item, nullptr)) ++off;
        }
    }
    settle(p, before, &after);
    if (!game::exists(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    // 0.11.0: a saved outfit's 1:1 list: anything still different, piece by piece (hair, makeup, tattoos, accessories...)
    std::vector<metaped::Worn> differ;
    std::vector<metaped::Worn> exact = clothes && !o.exact.empty() ? clothesOver(o.exact, wasOn) : o.exact;
    if (clothes && o.exact.empty() && o.look >= 0) {  // a look and no 1:1 list: the look's clothes stay, the hair and the rest from before it come back
        bool ok = false;
        const std::vector<metaped::Worn> now = everyPiece(p, &ok);
        if (ok) exact = clothesOver(now, wasOn);
    }
    if (clothes) util::log("wardrobe: dressing %s in %s: clothes only (%s)", who.c_str(), what.c_str(), o.clothes ? "saved so" : "Clothes Only is on");
    if (exact.empty()) {  // 0.15.5 (#546): what was on already, worn the outfit's way (exactly() does that itself)
        std::vector<metaped::Worn> ways;
        for (const metaped::PieceKey& k : mine) { metaped::Worn w; w.item = uint32_t(k.lo), w.key = k, w.keyAt = 0; ways.push_back(w); }
        restyle(p, who, ways);
    }
    const bool oneToOne = exact.empty() || exactly(p, exact, who, &differ, nullptr, true);
    if (p == game::me()) wearlook::chose(p);  // the guard never takes these off as a look's
    PedState& st = stateOf(p);
    st.look = o.look;
    st.added.clear();
    for (const metaped::PieceKey& k : mine)
        if (std::find(missing.begin(), missing.end(), uint32_t(k.lo)) == missing.end()) st.added.push_back(uint32_t(k.lo));
    util::log("wardrobe: dressed %s in %s: look %d, %d off, %d of %zu pieces on (%zu already on), %zu didn't load, %d don't fit this body, "
              "%zu kept as they couldn't be saved; look %zu -> %zu", who.c_str(), what.c_str(), o.look, off, on, toWear.size(), mine.size() - toWear.size(),
              missing.size(), noFit, o.kept.size(), before.size(), after.size());
    for (const metaped::Worn& x : o.exact)
        if (!(clothes && !clothingItem(x.item, x.cat)) && std::none_of(st.added.begin(), st.added.end(), [&x](uint32_t i) { return i == x.item; }) && metaped::listable(x.cat)) st.added.push_back(x.item);
    if (!o.exact.empty() && oneToOne) util::notify(i18n::tr("%s is wearing %s, exactly as saved").c_str(), who.c_str(), what.c_str());
    else if (!oneToOne)
        util::notify(i18n::tr("%s is wearing %s, except %d piece%s the game wouldn't change (ViceHook.log)").c_str(), who.c_str(), what.c_str(),
                     int(differ.size()), i18n::plural(differ.size()));
    else if (!noFit && missing.empty()) util::notify(i18n::tr("%s is wearing %s").c_str(), who.c_str(), what.c_str());
    else util::notify(i18n::tr("%s is wearing %s: %d piece%s on, %d don't fit this body, %d didn't load").c_str(), who.c_str(), what.c_str(), on,
                      i18n::plural(on), noFit, int(missing.size()));
    ui::refresh();
}
// Save what p wears, with its model, as outfit `slot` (any slot, whatever was there). False (and why) when there's
// nothing that could be put back.
// Clothes Only: o (just read from p) cut down to clothing and accessories, and marked so.
void keepClothes(const Ped& p, Outfit& o) {
    std::map<uint32_t, uint32_t> catOf;
    for (const Piece& q : piecesOn(p)) catOf[q.item] = q.cat;
    auto clothing = [&catOf](uint32_t item) { const auto c = catOf.find(item); return clothingItem(item, c == catOf.end() ? 0 : c->second); };
    o.keys.erase(std::remove_if(o.keys.begin(), o.keys.end(), [&](const metaped::PieceKey& k) { return !clothing(uint32_t(k.lo)); }), o.keys.end());
    o.kept.erase(std::remove_if(o.kept.begin(), o.kept.end(), [&](uint32_t it) { return !clothing(it); }), o.kept.end());
    o.exact = clothesOf(o.exact);
    o.clothes = true;
}
bool saveOutfit(const Ped& p, int slot, std::string* why) {
    // 0.15.5 (#494): Jason or Lucia in the look of someone who is left alone: its head and body would be filed as theirs
    if (wearlook::leftAlone(p)) { if (why) *why = i18n::tr(metaped::kHandsOff); return false; }
    Outfit o = capture(p);
    o.exact = everyPiece(p);
    if (clothesOnly()) keepClothes(p, o);
    if (std::none_of(o.exact.begin(), o.exact.end(), [](const metaped::Worn& x) { return x.keyAt >= 0; }) && o.look < 0 && o.keys.empty()) o.exact.clear();
    if (o.empty()) {
        if (why) *why = o.kept.empty() ? util::fmt(i18n::tr("%s isn't wearing anything to save").c_str(), pedLabel(p).c_str())
                                       : util::fmt(i18n::tr("%s's own clothes can't be saved piece by piece: put on "
                                                            "its look in Character Looks first, then save").c_str(),
                                                   pedLabel(p).c_str());
        return false;
    }
    util::Ini ini;
    ini.load(outfitsPath());
    ini.set(slotKey(slot), modelId(p) + "|" + encode(o));
    saveOutfits(ini);
    util::log("wardrobe: saved outfit %d: %s (%s): look %d, %zu pieces, %zu look pieces off, %zu that can't be saved; 1:1: %s", slot, pedLabel(p).c_str(),
              modelId(p).c_str(), o.look, o.keys.size(), o.minus.size(), o.kept.size(), pieceList(o.exact).c_str());
    return true;
}
// Worker fiber: you become `model`, then you're dressed in `o` (an outfit slot of another model, or of Jason's / Lucia's
// page).
void becomeIn(uint64_t model, const Outfit o, const std::string what) {
    const std::string label = peds::nameOf(model);
    if (!game::modelIsPed(model)) return util::notify("%s is not a ped model in this game build", label.c_str());
    if (!game::setPlayerModel(model)) return util::notify("The game didn't switch to %s (ViceHook.log)", label.c_str());
    for (int i = 0; i < 20 && !alive(game::me()); ++i) WAIT(100);
    const Ped me = game::me();
    if (animals::controlling()) animals::becameAnimal(me);
    util::log("wardrobe: became %s for %s", label.c_str(), what.c_str());
    dressPedIn(me, pedLabel(me), o, what);
}
// Worker fiber: the NPC swapped for a ped of `model` where it stands (the inspector selects the new one), dressed in `o`.
void replaceIn(const Ped old, uint64_t model, const Outfit o, const std::string what) {
    const std::string label = peds::nameOf(model);
    if (!alive(old)) return util::notify(i18n::tr("%s is gone").c_str(), pedLabel(old).c_str());
    const Vector3 pos = game::coords(old);
    const float heading = game::heading(old);
    const bool loaded = game::loadModel(model, 6000);
    if (!game::modelIsPed(model)) { game::releaseModel(model); return util::notify("%s is not a ped model in this game build", label.c_str()); }
    Ped np;
    const bool ok = game::createPed(model, pos, heading, &np);
    game::releaseModel(model);
    if (!ok || !game::exists(np)) {
        util::log("wardrobe: swapping %s for %s: no ped made (loaded %d)", pedLabel(old).c_str(), label.c_str(), loaded);
        return util::notify("Couldn't spawn %s (ViceHook.log)", label.c_str());
    }
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(np, TRUE, TRUE);
    ENTITY::SET_ENTITY_HEADING(np, heading);
    Ped gone = old;
    game::deleteEntity(gone);
    npc::select(np);
    pedClothingFor(np, "");
    util::log("wardrobe: swapped %s for %s for %s", pedLabel(old).c_str(), label.c_str(), what.c_str());
    dressPedIn(np, pedLabel(np), o, what);
}

// What look `index` of p's model put on (read just after it went on): kept for Put Clothes Back, and any ped of that
// model whose look before Kerosene's first change turns out to be this one is marked as wearing it then.
void learnLook(const Ped& p, int index) {
    std::vector<uint32_t> items;
    for (const Piece& q : piecesOn(p)) items.push_back(q.item);
    if (items.empty()) return;
    const uint64_t model = game::modelOf(p);
    std::vector<uint32_t>& known = g_lookItems[model][index];
    known = itemSet(items);
    for (auto& [h, st] : g_peds)
        if (st.model == model && st.snapped && st.originalLook < 0 && itemSet(originalItems(st)) == known) {
            st.originalLook = index;
            util::log("wardrobe: %s's own look was look %d", pedLabel(st.ped).c_str(), index);
        }
}

// Worker fiber: p in look `index` of its own model (Character Looks, looks.cpp: pull request #26), through the game's
// own dressing. The look before Kerosene's first change is saved first, so Put Clothes Back undoes it.
bool lookOnPed(const Ped p, const std::string who, const int index, const bool quiet) {
    auto say = [quiet](const std::string& text) { if (!quiet) util::notify("%s", text.c_str()); return false; };
    if (!alive(p)) return say(util::fmt(i18n::tr("%s is gone").c_str(), who.c_str()));
    if (p == game::me() && wearingLook()) return false;  // Wear Their Look would put its look straight back
    if (leftAlone(p, quiet)) return false;
    snapshot(p);
    std::vector<metaped::Component> before, after;
    const bool seen = metaped::look(p, &before, nullptr);  // the look can be read: the change can be checked
    std::string why;
    const double t0 = util::now();
    const looks::Result r = looks::wear(p, index, &why);
    if (r != looks::Result::Done) {
        util::log("wardrobe: look %d on %s: %s (%s) after %.1f s", index, who.c_str(), looks::text(r), why.c_str(), util::now() - t0);
        if (!game::exists(p)) return say(util::fmt(i18n::tr("%s is gone").c_str(), who.c_str()));
        return say(util::fmt(i18n::tr("%s: look %d didn't go on: %s").c_str(), who.c_str(), index, i18n::tr(why).c_str()));
    }
    const bool shows = !seen || settle(p, before, &after);
    if (!game::exists(p)) return say(util::fmt(i18n::tr("%s is gone").c_str(), who.c_str()));
    PedState& st = stateOf(p);
    st.added.clear();  // the whole look took the place of the pieces Kerosene had put on
    st.look = index;
    learnLook(p, index);
    util::log("wardrobe: %s in look %d after %.1f s: look %zu -> %zu components, %s", who.c_str(), index, util::now() - t0, before.size(), after.size(),
              !seen ? "not checked" : shows ? "changed" : "UNCHANGED");
    if (quiet) return true;
    if (shows) util::notify(i18n::tr("%s is in look %d").c_str(), who.c_str(), index);
    else util::notify(i18n::tr("%s: look %d was put on, but nothing changed on screen (it may be the look it wears)").c_str(), who.c_str(), index);
    ui::refresh();
    return true;
}

// The menu side: the ped is looked up when a row is used (it can have gone or changed since the page was drawn).
// change: what's next changes this ped (0.15.5, #494), rather than reading it or putting another one in its place.
bool liveReady(Ped* p, std::string* who, bool change = true) {
    *p = liveTarget();
    if (!alive(*p)) {
        util::notify(i18n::tr(g_liveMode == Live::Npc ? "No ped to dress: select one first" : "No character to dress").c_str());
        return false;
    }
    std::string why;
    if (!metaped::canWear(&why)) {
        util::notify(i18n::tr("Clothing for peds: %s").c_str(), i18n::tr(why).c_str());
        return false;
    }
    if (change && leftAlone(*p)) return false;
    *who = pedLabel(*p);
    return true;
}
void livePut(uint32_t id, std::string name) {
    if (isBody(id)) return util::notify(i18n::tr("That's the body: it stays").c_str());
    Ped p;
    std::string who;
    if (!liveReady(&p, &who)) return;
    if (g_liveMode != Live::Npc) beforeStoryChange("a Wardrobe change");  // 0.12.0
    if (g_liveMode != Live::Npc) keepOff("you put something on");
    else stateOf(p).keep = g_liveKeep = false;
    jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [p, who, id, name] { wearOnPed(p, who, id, name); });
}
// 0.13.1, NPC Inspector > Clothing > Wear Their Clothes: what the selected ped has on, put on the character you control.
// Nobody is replaced and the body, face and model stay yours: the pieces (clothes, accessories, hair and beards; never
// the person's own head, skin or make-up) go on through the same path as a saved outfit, so Jason and Lucia get one
// build of the game's (no invisible parts under the new clothes) and a piece made for the other body is said, not
// guessed at. Keys are built for YOUR body (a key from theirs would be the wrong gender's), so each piece the game has
// no version of for you is named in ViceHook.log and counted in the notification. Put Clothes Back undoes it, like any change.
std::vector<metaped::Worn> theirClothes(const Ped& from) {
    std::vector<metaped::Worn> out;
    for (const metaped::Worn& x : everyPiece(from)) {
        if (!x.item || metaped::bodyPart(x.cat)) continue;
        if (!(metaped::listable(x.cat) || catalog(x.item))) continue;  // built into their body: not something that comes off
        out.push_back(x);
    }
    return out;
}
// Worker fiber: their pieces on the character you control, whoever that is: Jason or Lucia in their own body or in a look
// from Wear Their Look (Sexyy Red on Lucia, say), or a model you became. The ped and the look stay; nobody is put back in
// their own clothes first and nothing is rebuilt from the wardrobe. Their pieces go on one by one the way a piece picked
// in the Wardrobe does (each built for YOUR body by the game's key builder, a kit piece outside the catalog by its pack,
// and each takes the place of what it covers), then what they don't have comes off (never the person, hair or beards:
// those are only replaced, so nobody is left bare). In a look each is recorded as a change to the look (kept with it,
// put back with it after a load or a restart) and the look is built again once at the end, so no part of the body goes
// invisible. How many pieces the game wouldn't put on; -1 when the look wouldn't build with them (it said so).
int copyClothes(const Ped& me, const std::vector<metaped::Worn>& theirs, const std::string& what) {
    const std::string who = pedLabel(me);
    const bool inLook = wearlook::lookOn(me);
    int failed = 0, on = 0, off = 0;
    g_bakeHold = true;
    for (const metaped::Worn& x : theirs) {  // what they have, on
        if (!alive(me)) break;
        if (wearsPiece(everyPiece(me), x.item)) continue;
        const uint32_t pack = catalog(x.item) || x.keyAt < 0 ? 0 : uint32_t(x.key.lo >> 32);
        if (wearOnPed(me, who, x.item, pieceName(x.item, x.cat), true, pack)) ++on;
        else ++failed, util::log("wardrobe: %s's %08X (%s) didn't go on %s", what.c_str(), x.item, metaped::name(x.cat).c_str(), who.c_str());
    }
    for (const metaped::Worn& x : everyPiece(me)) {  // what they don't have, off
        if (!alive(me)) break;
        if (metaped::bodyPart(x.cat) || !(metaped::listable(x.cat) || catalog(x.item)) || metaped::hair(x.cat) || wearsPiece(theirs, x.item)) continue;
        if (takeOffPed(me, who, x.item, x.cat, pieceName(x.item, x.cat), true)) ++off;
    }
    g_bakeHold = false;
    util::log("wardrobe: %s %s %s: %d on, %d off, %d the game wouldn't put on", what.c_str(), inLook ? "over the look of" : "on", who.c_str(), on, off, failed);
    if (inLook && (on || off) && alive(me) && !wearlook::bake(me)) return -1;  // the look wouldn't build with it: it said so and put the look back
    return failed;
}
void liveWearTheirs() {
    const Ped from = liveTarget(), me = game::me();
    std::string why;
    if (g_liveMode != Live::Npc) return util::notify(i18n::tr("Select a ped in the NPC Inspector first").c_str());
    if (!alive(from)) return util::notify(i18n::tr("No ped to copy: select one first").c_str());
    if (!game::exists(me) || from == me) return util::notify(i18n::tr("That's you: pick another ped").c_str());
    if (!metaped::canWear(&why)) return util::notify(i18n::tr("Clothing for peds: %s").c_str(), i18n::tr(why).c_str());
    if (leftAlone(me)) return;
    const std::vector<metaped::Worn> pieces = theirClothes(from);
    const std::string who = pedLabel(from);
    if (pieces.empty()) return util::notify(i18n::tr("%s has no clothes to copy").c_str(), who.c_str());
    const std::string what = util::fmt(i18n::tr("%s's clothes").c_str(), who.c_str());
    util::log("wardrobe: wear %s's clothes: %zu pieces [%s]", who.c_str(), pieces.size(), pieceList(pieces).c_str());
    beforeStoryChange("Wear Their Clothes");
    keepOff("you put another ped's clothes on");
    jobs::post(util::fmt(i18n::tr("Dressing in %s").c_str(), what.c_str()).c_str(), [me, pieces, what] {
        if (!alive(me)) return;
        const int left = copyClothes(me, pieces, what);
        const std::string name = pedLabel(me);
        if (left == 0) util::notify(i18n::tr("%s: %s").c_str(), name.c_str(), what.c_str());
        else if (left > 0) util::notify(i18n::tr("%s: %s, except %d piece%s the game wouldn't put on (ViceHook.log)").c_str(), name.c_str(), what.c_str(), left, i18n::plural(left));
        ui::refresh();
    });
}
void liveOff(uint32_t item, uint32_t cat, std::string name) {
    Ped p;
    std::string who;
    if (!liveReady(&p, &who)) return;
    if (g_liveMode != Live::Npc) beforeStoryChange("a Wardrobe change");  // 0.12.0
    jobs::post((i18n::tr("Undressing") + " " + who).c_str(), [p, who, item, cat, name] {
        if (takeOffPed(p, who, item, cat, name)) costumeOff(p, who, item);  // 0.12.1: a costume comes off with its head
    });
}

// Character Looks: one of the ped's own model's looks (the menu side; the job is lookOnPed).
void liveLook(int index) {
    if (g_liveMode == Live::Story && wearingLook()) return;
    const Ped p = liveTarget();
    if (!alive(p)) return util::notify(i18n::tr(g_liveMode == Live::Npc ? "No ped to dress: select one first" : "No character to dress").c_str());
    std::string why;
    if (!looks::supported(&why)) return util::notify(i18n::tr("Character Looks: %s").c_str(), i18n::tr(why).c_str());
    if (leftAlone(p)) return;
    if (g_liveMode != Live::Npc) beforeStoryChange("Character Looks");  // 0.12.0
    if (g_liveMode != Live::Npc) keepOff("you put a look on");
    else stateOf(p).keep = g_liveKeep = false;
    const std::string who = pedLabel(p);
    jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [p, who, index] { lookOnPed(p, who, index, false); });
}
void liveNextLook() {
    const Ped p = liveTarget();
    if (!alive(p)) return liveLook(0);  // says there's no ped
    std::string why;
    const int n = looks::count(p, &why);
    if (n < 0) return util::notify(i18n::tr("Character Looks: %s").c_str(), i18n::tr(why).c_str());
    if (n == 0) return util::notify(i18n::tr("%s has no looks of its own").c_str(), pedLabel(p).c_str());
    liveLook((lastLook(p) + 1) % n);
}
// Wear outfit `slot` on the page's ped: its own model is dressed; another model is made first (you become it, an NPC is
// swapped for one of it where it stands).
void wearSlot(int slot) {
    util::Ini ini;
    ini.load(outfitsPath());
    const Slot s = readSlot(ini, slot);
    if (s.empty()) return util::notify(i18n::tr("Outfit %d is empty").c_str(), slot);
    const std::string what = util::fmt(i18n::tr("outfit %d").c_str(), slot);
    Ped q;
    std::string who;
    if (!liveReady(&q, &who, false)) return;  // another model's outfit makes a new ped; its own model's: dressPedIn asks
    if (g_liveMode == Live::Self) keepOff("you changed into an outfit");
    else stateOf(q).keep = g_liveKeep = false;
    const Outfit o = s.o;
    const int press = ++g_outfitPress;  // only the newest outfit press is put on (applyList)
    util::toast(i18n::tr("Changing into %s...").c_str(), what.c_str());
    if (game::modelOf(q) == s.model) {
        jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [q, who, o, what, press] { if (press == g_outfitPress) dressPedIn(q, who, o, what); });
        return;
    }
    const uint64_t model = s.model;
    if (g_liveMode == Live::Self) {
        jobs::post((i18n::tr("Changing model to") + " " + slotWho(s)).c_str(), [model, o, what, press] { if (press == g_outfitPress) becomeIn(model, o, what); });
        return;
    }
    if (storyPedNow(q) || bodyguards::isBodyguard(q))
        return util::notify(i18n::tr("%s can't be swapped for another model: pick an outfit of its own model").c_str(), who.c_str());
    jobs::post((i18n::tr("Changing model to") + " " + slotWho(s)).c_str(), [q, model, o, what, press] { if (press == g_outfitPress) replaceIn(q, model, o, what); });
}

// The look Kerosene last put on the page's ped, for the rows' values: read at most four times a second, not per row.
int liveLastLook() {
    static double at = 0;
    static Ped who;
    static int last = -1;
    const Ped q = liveTarget();
    if (util::now() - at > 0.25 || q != who) at = util::now(), who = q, last = game::exists(q) ? lastLook(q) : -1;
    return last;
}
// How many looks the page's ped has, read at most once a second (for the row's value; the looks are kept per model).
int liveLookCount() {
    static double at = 0;
    static Ped who;
    static int n = -1;
    const Ped q = liveTarget();
    if (util::now() - at > 1.0 || q != who) at = util::now(), who = q, n = alive(q) ? looks::count(q) : -1;
    return n;
}
// The model's own name (cs_mandy), for the look rows' descriptions.
std::string modelName(const Ped& p) {
    const uint64_t key = game::modelOf(p);
    const models::Model* m = models::find(models::PEDS, key);
    return m ? m->name : util::fmt("0x%016llX", (unsigned long long)key);
}

void addLiveCategories(ui::Menu& m, int group, const Body& body) {
    const std::vector<int>& count = liveCounts(body);
    for (int c = 0; c < kCatCount; ++c) {
        if (kCats[c].group != group || !count[size_t(c)]) continue;
        bool dup = false;
        int n = count[size_t(c)];
        for (int d = 0; d < kCatCount; ++d)
            if (d != c && kCats[d].group == group && std::string(kCats[d].name) == kCats[c].name) {
                if (d < c) dup = true;
                else n += count[size_t(d)];
            }
        if (dup) continue;
        const int ci = c;
        m.link(catTitle(c, body.male), g_liveCat, util::fmt(i18n::tr("%d items. Select one to put it on.").c_str(), n),
               [ci] { g_liveCatIdx = ci; ui::get(g_liveCat).filter.clear(); })
            .val([n] { return util::fmt("%d", n); });
    }
}

// #194. Work only on the controlled character's live footwear. Leave ownership, worn flags,
// saved outfits and the game's held look alone. Stay Undressed already covers these slots.
void shoelessRow(ui::Menu& m) {
    m.toggle(i18n::tr("Always Shoeless"), &g_shoeless,
             i18n::tr("Keep shoes, boots and socks off the character you control. Turn off to wear footwear again, or use Put Clothes Back."),
             [] {
                 if (!g_shoeless) return;
                 std::string why;
                 if (!metaped::supported(&why)) {
                     g_shoeless = false;
                     return util::notify(i18n::tr("Always Shoeless off: %s").c_str(), i18n::tr(why).c_str());
                 }
                 if (leftAlone(game::me())) return void(g_shoeless = false);
                 g_shoeNext = g_shoeSince = 0;
                 g_shoeAttempts = 0;
             }).noSave().markNew("0.15.0");
}

void shoelessTick(double now) {
    if (!g_shoeless || g_keep || now < g_shoeNext || jobs::busy()) return;
    g_shoeNext = now + kKeepEvery;
    const Ped me = game::me();
    if (!alive(me)) return;
    auto stop = [](const std::string& why) {
        g_shoeless = false;
        util::notify(i18n::tr("Always Shoeless off: %s").c_str(), i18n::tr(why).c_str());
    };
    if (wearlook::lookOn(me)) return stop("a look from Wear Their Look is on (its clothes stay)");
    if (metaped::handsOff(me)) return stop(metaped::kHandsOff);
    std::vector<uint32_t> cats;
    std::string why;
    if (!metaped::read(me, &cats, &why)) {
        if (!metaped::supported(&why)) stop(why);
        return;  // unreadable during a rebuild
    }
    static const auto shoes = categoryParts("Shoes"), socks = categoryParts("Socks");
    std::vector<uint32_t> worn;
    for (const auto* group : {&shoes, &socks})
        for (auto cat : *group)
            if (std::find(cats.begin(), cats.end(), cat) != cats.end()) worn.push_back(cat);
    if (worn.empty()) return;
    const bool story = storyPedNow(me);
    // Leave the newly chosen outfit intact until Keep Changes in Save has captured it.
    // This temporary toggle must never schedule its own write to the story outfit.
    if (story && saveWritePending(game::lead())) return;
    if (!story && !metaped::hasBody(cats)) return;  // some models have no body under their footwear
    if (now - g_shoeSince > 10.0) g_shoeSince = now, g_shoeAttempts = 0;
    if (!story) {  // the look to come back to first: until it can be read, the shoes stay on
        snapshot(me);
        if (!stateOf(me).snapped) return;
    }
    if (++g_shoeAttempts > 6) return stop("the game keeps putting them back");
    if (story) failsafe::beforeChange("Always Shoeless");
    if (!metaped::remove(me, worn, &why)) stop(why);
}

// The rows of the live wardrobe page (the Wardrobe for a model you became, or NPC Inspector > Clothing).
void liveRows(ui::Menu& m) {
    const Ped p = liveTarget();
    const bool ok = alive(p);
    std::string why;
    const bool can = metaped::canWear(&why);
    m.info(g_liveMode == Live::Self ? "Character" : "Ped",
           g_liveMode == Live::Self ? "The model you control now. Jason and Lucia use their own wardrobe here."
                                    : "The ped selected in the NPC Inspector (or the one you spawned last with the Ped Spawner).",
           [] { return pedLabel(liveTarget()); });
    if (g_liveMode == Live::Npc)  // from woxa99's pull request #20
        m.action(i18n::tr("Select Nearest Ped"), i18n::tr("Dress someone else here: the person you face within 10 m, "
                 "else the nearest within 40 m. They also become the NPC Inspector's ped."), [] {
            const Ped q = peds::clothingCandidate();
            if (!alive(q)) return util::notify("%s", i18n::tr("Nobody within 40 m").c_str());
            npc::select(q);
            pedClothingFor(q, "");
            util::notify(i18n::tr("Clothing: now %s").c_str(), pedLabel(q).c_str());
            ui::refresh();
        });
    if (!can) m.info("Clothing", why, [] { return i18n::tr("unavailable"); }).na();
    if (g_liveMode == Live::Npc && ok)  // 0.13.1: their clothes on you, nobody replaced
        m.action(i18n::tr("Wear Their Clothes"), i18n::tr("Puts everything this ped has on (clothes, accessories, hair) on the "
                 "character you control. You stay you: no model change. Pieces made for the other body may not fit. Put Clothes Back undoes it."),
                 [] { liveWearTheirs(); }).exp().markNew("0.13.1");
    if (ok && metaped::handsOff(p)) {  // 0.15.5 (#494): no row that changes them; an outfit of another model makes a new ped
        m.info("Clothing", metaped::kHandsOff, [] { return i18n::tr("unavailable"); }).na();
        m.link("Outfits", g_liveOutfits, i18n::tr("Saved outfits of any model, every piece exact. Wear one and a ped of "
                                                  "another model becomes that model in it. 15 slots, more at the bottom."));
        return;
    }
    m.link("Wearing Now", g_liveWearing, i18n::tr("Every piece on this ped, its own clothes included. Select one to take it off."))
        .val([] {
            static double at = 0;
            static Ped who;
            static size_t n = 0;
            const Ped q = liveTarget();
            if (util::now() - at > 0.5 || q != who) at = util::now(), who = q, n = alive(q) ? piecesOn(q).size() + piecesUnlisted(q, nullptr).size() : 0;  // read at most twice a second
            return util::fmt("%zu", n);
        });
    m.action(i18n::tr("Take Off Everything"), i18n::tr("Takes off every clothing piece and accessory, underwear "
             "included. Hair, face and body stay."),
             [] {
                 Ped q;
                 std::string who;
                 if (!liveReady(&q, &who)) return;
                 jobs::post(i18n::tr("Taking clothes off").c_str(), [q, who] { stripPed(q, who); });
             });
    if (g_liveMode == Live::Self) {
        m.toggle(i18n::tr("Stay Undressed"), &g_keep, i18n::tr("Keeps you undressed: clothes the game puts back come "
                 "off again within half a second. Turns off when you put something on."),
                 [] { if (g_keep && game::exists(game::me())) snapshot(game::me()); keepToggled(); }).exp()
            .noSave();  // never undresses anyone by itself at a game start (Remember Options)
        shoelessRow(m);
    } else if (ok) {
        g_liveKeep = stateOf(p).keep;
        m.toggle(i18n::tr("Stay Undressed"), &g_liveKeep, i18n::tr("Keeps this ped undressed while they're around. "
                 "Turning it on also takes everything off now."),
                 [p] {
                     if (g_liveKeep && leftAlone(p)) return void(g_liveKeep = false);
                     PedState& s = stateOf(p);
                     s.keep = g_liveKeep;
                     if (!s.keep) return util::notify(i18n::tr("Stay Undressed off for %s").c_str(), pedLabel(p).c_str());
                     s.keepNext = 0, s.keepWin = 0, s.keepCount = 0;
                     const std::string who = pedLabel(p);
                     jobs::post(i18n::tr("Taking clothes off").c_str(), [p, who] { stripPed(p, who); });
                 }).exp()
            .noSave();  // this ped's own state, not a choice to keep
    }
    m.action(i18n::tr("Put Clothes Back"), i18n::tr("Puts this ped back in the clothes they wore before Aerosine "
             "changed them."),
             [] {
                 Ped q;
                 std::string who;
                 if (!liveReady(&q, &who)) return;
                 if (g_liveMode == Live::Self) stayUndressedOff("you asked for the clothes back");
                 else stateOf(q).keep = g_liveKeep = false;
                 jobs::post(i18n::tr("Putting clothes back").c_str(), [q, who] { restorePed(q, who); });
             });
    m.link("Character Looks", g_liveLooks, i18n::tr("The game's looks for this ped's model, each a whole outfit, "
           "including ones it never picks at random. Select one to put it on."))
        .val([] { const int n = liveLookCount(); return n < 0 ? std::string("-") : util::fmt("%d", n); })
        ;
    m.link("Clothing", g_liveClothing, "Every top, jacket, pair of pants, shoes, hat, glasses, jewellery... Select any piece to put it on.");
    m.link("Hair & Body", g_liveBody, "Hairstyles, hair colour, facial hair, makeup, nails, tattoos, piercings, grills. Select any one to put it on.");
    m.link("Outfits", g_liveOutfits, i18n::tr("Saved outfits of any model, every piece exact. Wear one and a ped of "
                                              "another model becomes that model in it. 15 slots, more at the bottom."));
    if (g_liveMode == Live::Npc) {
        m.action(i18n::tr("Dress Like Me"), i18n::tr("Puts what you're wearing on this ped. Pieces with no version "
                 "for their body are left out."),
                 [] {
                     Ped q;
                     std::string who;
                     if (!liveReady(&q, &who)) return;
                     const Ped me = game::me();
                     const Outfit o = capture(me, game::modelOf(me) == game::modelOf(q));  // your look too when it's the same model
                     if (o.empty()) return util::notify(i18n::tr("You aren't wearing anything to copy").c_str());
                     jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [q, who, o] { dressPedIn(q, who, o, i18n::tr("your clothes")); });
                 }).exp();
        m.action(i18n::tr("Dress Me Like This Ped"), i18n::tr("Puts this ped's clothes on you when you're a model "
                 "from Peds (Jason and Lucia dress from their wardrobe)."),
                 [] {
                     Ped q;
                     std::string who;
                     if (!liveReady(&q, &who, false)) return;  // only read
                     const Ped me = game::me();
                     if (storyPedNow(me)) return util::notify(i18n::tr("Jason and Lucia dress from their wardrobe: become a model in Model Changer first").c_str());
                     const Outfit o = capture(q, game::modelOf(me) == game::modelOf(q));
                     if (o.empty()) return util::notify(i18n::tr("%s isn't wearing anything to copy").c_str(), who.c_str());
                     keepOff("you put something on");
                     const std::string meName = pedLabel(me), what = util::fmt(i18n::tr("%s's clothes").c_str(), who.c_str());
                     jobs::post((i18n::tr("Dressing") + " " + meName).c_str(), [me, meName, o, what] { dressPedIn(me, meName, o, what); });
                 }).exp();
    }
    m.toggle("Both Genders", &g_liveAllGenders, "Also list pieces made for the other gender (they may not fit). Each "
             "tagged piece then shows (Men's) or (Women's).", [] { ui::refresh(); });
    m.info("Note", i18n::tr("Put any catalog piece on any ped. A piece made for another body may not show. The game "
           "may redress ambient peds; peds you spawned keep their clothes."));
}

// Extra Pieces: an extra piece onto Jason / Lucia (g_extraStory) or the live pages' ped, by its own key (item, pack).
void wearExtra(uint32_t id, uint32_t pack, std::string l) {
    Ped p;
    std::string who;
    if (g_extraStory) {
        p = persPed();
        who = whoLabel();
        if (!alive(p)) return util::notify(i18n::tr("%s isn't here").c_str(), who.c_str());
        beforeStoryChange("Extra Pieces");  // 0.12.0
        keepOff("you put something on");
    } else if (!liveReady(&p, &who)) {
        return;
    }
    // 0.12.0: the same piece picked again while it's still being put on is one pick (in game each click queued another
    // wait); any other pick supersedes it (it stops waiting for the game, or never starts).
    if (g_pick.active && g_pick.ped == pedKey(p) && g_pick.id == id && g_pick.pack == pack)
        return util::notify(i18n::tr("%s: still putting %s on").c_str(), who.c_str(), l.c_str());
    const unsigned gen = ++g_pickGen;
    g_pick = Pick{pedKey(p), id, pack, gen, true};
    if (!jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [p, who, id, l, pack, gen] {
            if (gen == g_pickGen) {
                g_jobPick = gen;
                wearOnPed(p, who, id, l, false, pack);
                g_jobPick = 0;
            } else {
                util::log("wardrobe: %s on %s: skipped for a newer pick", l.c_str(), who.c_str());
            }
            if (g_pick.gen == gen) g_pick.active = false;
        }))
        g_pick.active = false;
}
// Whether a group piece (kThemeItems) is listed for this body: an extra piece by its gender, a catalog piece as its
// category pages list it (key: the body's key gender, for untagged pieces).
bool themeFits(const ThemeItem& t, bool male, bool both, int key) {
    if (t.extra) {
        const ExtraItem* x = extra(t.item, t.pack);
        return x && x->kind != kExtraPhone && (both || x->gender == (male ? 1 : 2));
    }
    const CatItem* c = catalog(t.item);
    return c && !isBody(c->id) && (both || genderFits(*c, male, key));
}
// Extra Pieces' lists (0.12.0): which pieces each of its pages lists, worked out in one pass over the 11,379 extra pieces
// and the groups' pieces per body (Jason's / Lucia's or the live ped's, gender, key gender) and Both Genders, then kept
// for the session. Every open of the page (and every back to it, and every refresh after a piece went on) went through
// all of them again, and the top page once more for each group.
struct ExtraLists {
    std::map<int, std::vector<int>> rows;       // page (-3 phone cases, -2 story pieces, -1 unsorted, else category) -> kExtras rows
    std::vector<std::vector<int>> themes;       // group -> its kThemeItems rows that fit
};
int g_extraScans = 0;  // full passes over the lists (the simulator checks a page opened again makes none)
const ExtraLists& extraLists(bool story, bool male, bool both, int key) {
    static std::map<int, ExtraLists> cache;
    const int id = (story ? 1 : 0) | (male ? 2 : 0) | (both ? 4 : 0) | ((key + 1) << 3);
    auto found = cache.find(id);
    if (found != cache.end()) return found->second;
    ++g_extraScans;
    ExtraLists& l = cache[id];
    for (int i = 0; i < kExtraCount; ++i) {
        const ExtraItem& x = kExtras[i];
        if (x.kind == kExtraPhone && !story) continue;  // a phone case goes on Jason's or Lucia's phone
        if (!both && x.gender != (male ? 1 : 2)) continue;
        l.rows[x.kind == kExtraPhone ? -3 : x.kind == kExtraStory ? -2 : x.cat].push_back(i);
    }
    l.themes.assign(size_t(kThemeCount), {});
    for (int i = 0; i < kThemeItemCount; ++i)
        if (kThemeItems[i].theme < kThemeCount && themeFits(kThemeItems[i], male, both, key)) l.themes[kThemeItems[i].theme].push_back(i);
    return l;
}
// An extra piece's row name (kept: the long pages ask for thousands), and folded (search_text.h) for the search.
const std::string& xname(int i, bool lower = false) {
    static std::vector<std::string> names, lowers;
    if (names.empty()) {
        names.resize(size_t(kExtraCount));
        lowers.resize(size_t(kExtraCount));
        for (int k = 0; k < kExtraCount; ++k) lowers[size_t(k)] = searchtext::fold(names[size_t(k)] = xlabel(kExtras[k]));
    }
    return (lower ? lowers : names)[size_t(i)];
}
std::string xrow(int i, bool both) {
    return both ? xname(i) + " " + i18n::tr(kExtras[i].gender == 1 ? "(Men's)" : "(Women's)") : xname(i);
}
bool g_extraBoth = false;  // Both Genders as the Extra Pieces page in view was built with (a row's action names it)
// Search on Extra Pieces' long pages (0.12.0: Footwear lists 2,048 pieces with Both Genders on).
constexpr size_t kExtraSearchFrom = 25;
void extraSearchRows(ui::Menu& m, size_t n) {
    if (n < kExtraSearchFrom && m.filter.empty()) return;
    m.action(util::fmt("Search in %s", i18n::tr(m.title).c_str()), "Filter by name.", [] { search(ui::currentMenu()); });
    if (!m.filter.empty()) m.action("Clear Search", "Show the whole page.", [] { ui::get(ui::currentMenu()).filter.clear(); ui::refresh(); });
}
// A group's page: its catalog pieces go on as on their category pages (Jason's / Lucia's wardrobe, or the live look),
// its extra pieces by key.
void themeRows(ui::Menu& m, int t, bool male, bool both) {
    m.title = i18n::tr(kThemes[t]);
    const int key = g_extraStory ? g_storyKey : liveBody().key;
    const std::vector<int>& rows = extraLists(g_extraStory, male, both, key).themes[size_t(t)];
    extraSearchRows(m, rows.size());
    const std::string f = searchtext::fold(m.filter);
    const std::string put = i18n::tr("Select to put it on. Item 0x%08X, pack 0x%08X."), putCat = i18n::tr("Select to put it on. Item 0x%08X.%s");
    const std::string men = i18n::tr(" Men's."), women = i18n::tr(" Women's.");
    m.items.reserve(m.items.size() + rows.size());
    for (int i : rows) {
        const ThemeItem& ti = kThemeItems[i];
        const uint32_t id = ti.item, pack = ti.pack;
        if (ti.extra) {
            const ExtraItem* x = extra(id, pack);
            const int row = int(x - kExtras);
            if (!f.empty() && xname(row, true).find(f) == std::string::npos) continue;
            m.action(xrow(row, both), util::fmt(put.c_str(), id, pack ? pack : 0x44E21C90u),
                     [row] { wearExtra(kExtras[row].item, kExtras[row].pack, xrow(row, g_extraBoth)); });
            continue;
        }
        const CatItem* c = catalog(id);
        const std::string l = label(*c) + genderTag(*c, both);
        if (!f.empty() && searchtext::fold(l).find(f) == std::string::npos) continue;
        m.action(l, catTitle(c->cat, male) + ". " + util::fmt(putCat.c_str(), id, c->gender == 1 ? men.c_str() : c->gender == 2 ? women.c_str() : "") + flagNote(*c),
                 [id, l] {
                     if (g_extraStory) return setPiece(id, l, true);
                     livePut(id, l);
                 });
    }
}

void buildLiveMenus() {
    g_liveMenu = wardrobe::pedClothingMenu();
    g_liveWearing = ui::create("Wearing Now", "wardrobe_live_wearing");
    g_liveClothing = ui::create("Clothing", "wardrobe_live_clothing");
    g_liveBody = ui::create("Hair & Body", "wardrobe_live_body");
    g_liveCat = ui::create("Category", "wardrobe_live_category");
    g_liveOutfits = ui::create("Outfits", "wardrobe_live_outfits");
    g_liveLooks = ui::create("Character Looks", "wardrobe_live_looks");
    g_outfitSave = ui::create("Save Current As", "wardrobe_outfit_save");
    g_outfitRename = ui::create("Rename an Outfit", "wardrobe_outfit_rename");
    ui::get(g_outfitRename).rebuild = renameOutfits;
    g_outfitDelete = ui::create("Delete an Outfit", "wardrobe_outfit_delete");
    ui::get(g_liveMenu).rebuild = [](ui::Menu& m) {
        g_liveMode = Live::Npc;
        liveRows(m);
    };
    ui::get(g_liveClothing).rebuild = [](ui::Menu& m) {
        addLiveCategories(m, 0, liveBody());
        m.link("Extra Pieces", g_extraMenu, i18n::tr("Pieces outside the game's clothing catalog: NPC and "
               "shop-display items, police, SWAT and military gear, uniforms, costumes, and story outfit pieces."),
               [] { g_extraStory = false; })
            .markNew("0.11.0");
    };
    g_extraMenu = ui::create("Extra Pieces", "wardrobe_extra");
    g_extraCat = ui::create("Extra Pieces", "wardrobe_extra_group");
    ui::get(g_extraMenu).rebuild = [](ui::Menu& m) {
        const bool male = g_extraStory ? g_male == 1 : liveBody().male;
        const bool both = g_extraStory ? g_allGenders : g_liveAllGenders;
        const int key = g_extraStory ? g_storyKey : liveBody().key;
        const ExtraLists& lists = extraLists(g_extraStory, male, both, key);
        m.info("Note", i18n::tr("These have no names in the game, so they're numbered or named after their files. "
               "Some may not fit or show on this body (a notification says so)."));
        // The groups across categories first (the catalog's pieces among them stay in their own categories too).
        const std::string items = i18n::tr("%d items. Select one to put it on.");
        for (int t = 0; t < kThemeCount; ++t) {
            const int cnt = int(lists.themes[size_t(t)].size());
            if (!cnt) continue;
            const int gv = -100 - t;
            m.link(i18n::tr(kThemes[t]), g_extraCat, util::fmt(items.c_str(), cnt), [gv] { g_extraGroup = gv; ui::get(g_extraCat).filter.clear(); })
                .val([cnt] { return util::fmt("%d", cnt); });
        }
        m.info("NPC kit pieces", i18n::tr("Every piece the game puts on NPCs that the catalog doesn't have (vests, "
               "helmets, uniforms, animal costumes...). Pieces made for a big or old body may not fit."));
        for (const auto& [g, rows] : lists.rows) {
            const int gv = g, cnt = int(rows.size());
            const std::string title = g == -3 ? i18n::tr("Phone Cases") : g == -2 ? i18n::tr("Story Outfit Pieces")
                                    : g == -1 ? i18n::tr("Unsorted Kit Pieces") : catTitle(g, male);
            m.link(title, g_extraCat, util::fmt(items.c_str(), cnt), [gv] { g_extraGroup = gv; ui::get(g_extraCat).filter.clear(); })
                .val([cnt] { return util::fmt("%d", cnt); });
        }
    };
    ui::get(g_extraCat).rebuild = [](ui::Menu& m) {
        const bool male = g_extraStory ? g_male == 1 : liveBody().male;
        const bool both = g_extraBoth = g_extraStory ? g_allGenders : g_liveAllGenders;
        const int g = g_extraGroup;
        if (g <= -100) return themeRows(m, -100 - g, male, both);
        m.title = g == -3 ? i18n::tr("Phone Cases") : g == -2 ? i18n::tr("Story Outfit Pieces") : g == -1 ? i18n::tr("Unsorted Kit Pieces") : catTitle(g, male);
        const ExtraLists& lists = extraLists(g_extraStory, male, both, g_extraStory ? g_storyKey : liveBody().key);
        const auto found = lists.rows.find(g);
        if (found == lists.rows.end()) return;
        const std::vector<int>& rows = found->second;
        extraSearchRows(m, rows.size());
        const std::string f = searchtext::fold(m.filter);
        const std::string put = i18n::tr("Select to put it on. Item 0x%08X, pack 0x%08X.");
        const std::string phoneDesc = i18n::tr("Puts this case on the character's phone (added to their inventory first). Item 0x%08X.");
        m.items.reserve(m.items.size() + rows.size());
        for (int i : rows) {
            if (!f.empty() && xname(i, true).find(f) == std::string::npos) continue;
            const ExtraItem& x = kExtras[i];
            const bool phone = x.kind == kExtraPhone;
            m.action(xrow(i, both), phone ? util::fmt(phoneDesc.c_str(), x.item) : util::fmt(put.c_str(), x.item, x.pack ? x.pack : 0x44E21C90u), [i] {
                const ExtraItem& y = kExtras[i];
                if (y.kind == kExtraPhone) return phoneCase(y.item, xrow(i, g_extraBoth));
                wearExtra(y.item, y.pack, xrow(i, g_extraBoth));
            });
        }
    };
    ui::get(g_liveBody).rebuild = [](ui::Menu& m) { addLiveCategories(m, 1, liveBody()); };
    ui::get(g_liveCat).rebuild = [](ui::Menu& m) {
        if (g_liveCatIdx < 0 || g_liveCatIdx >= kCatCount) return;
        const Body body = liveBody();
        m.title = catTitle(g_liveCatIdx, body.male);
        m.action(util::fmt("Search in %s", i18n::tr(m.title).c_str()), "Filter by name or colour.", [] { search(ui::currentMenu()); });
        if (!m.filter.empty()) m.action("Clear Search", "Show the whole category.", [] { ui::get(ui::currentMenu()).filter.clear(); ui::refresh(); });
        const std::string f = searchtext::fold(m.filter), catName = kCats[g_liveCatIdx].name;
        const int group = kCats[g_liveCatIdx].group;
        const Ped p = liveTarget();
        std::vector<uint32_t> on;  // what the ped wears now, read once for the page
        if (alive(p))
            for (const Piece& q : piecesOn(p)) on.push_back(q.item);
        // 0.15.0 (#407): the colour on now is marked too. The game files colours with the body, so piecesOn leaves them
        // out and every colour said Put On. It isn't taken off by its row: another colour takes its place.
        std::vector<uint32_t> colours;
        if (alive(p) && wardroberules::colourCategory(catName))
            for (const metaped::Worn& x : everyPiece(p)) colours.push_back(x.item);
        const uint32_t beardNow = catName == "Facial Hair" ? beardItemOn(p) : 0;  // 0.14.5
        for (int i = 0; i < kItemCount; ++i) {
            const CatItem& c = kItems[i];
            if (kCats[c.cat].group != group || catName != kCats[c.cat].name || !fitsBody(i, body) || isBody(c.id)) continue;
            const std::string l = label(c) + genderTag(c, g_liveAllGenders);
            if (!f.empty() && searchtext::fold(l).find(f) == std::string::npos) continue;
            const uint32_t idv = c.id;
            const bool wearing = idv == beardNow || std::find(on.begin(), on.end(), idv) != on.end();
            m.action(l, util::fmt(i18n::tr(wearing ? "Wearing it now: select to take it off. Item 0x%08X.%s" : "Select to put it on. Item 0x%08X.%s").c_str(), idv,
                                  c.gender == 1 ? i18n::tr(" Men's.").c_str() : c.gender == 2 ? i18n::tr(" Women's.").c_str() : "") + flagNote(c),
                     [idv, l, wearing] { if (wearing && !isFacialHair(idv)) liveOff(idv, 0, l); else livePut(idv, l); })
                .val([wearing = wearing || std::find(colours.begin(), colours.end(), idv) != colours.end()] { return i18n::tr(wearing ? "Wearing" : "Put On"); });
        }
    };
    ui::get(g_liveWearing).rebuild = [](ui::Menu& m) {
        const Ped p = liveTarget();
        std::string why;
        if (!alive(p)) { m.info("Ped", "No ped selected.", [] { return i18n::tr("none"); }); return; }
        const std::vector<Piece> on = piecesOn(p, &why);
        int body = 0;
        const std::vector<Piece> other = piecesUnlisted(p, &body);  // 0.13.1: on them, but nothing Kerosene can take off
        const std::string who = pedLabel(p), count = util::fmt("%zu", on.size() + other.size());
        m.info(g_liveMode == Live::Self ? "Character" : "Ped", "Whose clothes these are. This page keeps up with them: "
               "anything put on or taken off shows within a second.", [who] { return who; });
        m.info("Wearing", "Every piece they have on, their own clothes, accessories and hair included.", [count] { return count; });
        if (on.empty() && other.empty()) m.info("Wearing Now", why.empty() ? i18n::tr("Nothing that comes off.") : why, [] { return std::string("0"); });
        const std::vector<uint32_t>& mine = addedOn(p);
        for (const Piece& q : on) {
            const std::string l = pieceName(q.item, q.cat);
            const bool byKerosene = std::find(mine.begin(), mine.end(), q.item) != mine.end();
            const uint32_t item = q.item, cat = q.cat;
            m.action(l, util::fmt(i18n::tr("%s. Select to take it off. Item 0x%08X.").c_str(), metaped::name(q.cat).c_str(), q.item),
                     [item, cat, l] { liveOff(item, cat, l); })
                .val([byKerosene] { return i18n::tr(byKerosene ? "Put On" : "Own"); });
        }
        for (const Piece& q : other)
            m.info(pieceName(q.item, q.cat), util::fmt(i18n::tr("%s. On them, but the game builds it into the body, so it can't be taken off. Item 0x%08X.").c_str(),
                                                       metaped::name(q.cat).c_str(), q.item),
                   [] { return i18n::tr("Not removable"); });
        if (body > 0)
            m.info("Body", "The person itself: head, eyes, teeth, skin and body layers. They aren't pieces, so they are never listed or taken off.",
                   [body] { return util::fmt(i18n::tr("%d parts").c_str(), body); });
    };
    // Character Looks (0.10.0, pull request #26 by dschmidt10): the model's own looks, any one of them on the ped.
    ui::get(g_liveLooks).rebuild = [](ui::Menu& m) {
        const Ped p = liveTarget();
        if (!alive(p)) { m.info("Ped", "No ped selected.", [] { return i18n::tr("none"); }); return; }
        m.info(g_liveMode != Live::Npc ? "Character" : "Ped", "Whose looks these are: the ped this page dresses.", [] { return pedLabel(liveTarget()); });
        std::string why;
        std::vector<uint32_t> ids;
        if (!looks::list(p, &ids, &why)) {
            m.info("Character Looks", why, [] { return i18n::tr("unavailable"); }).na();
            return;
        }
        if (ids.empty()) {
            m.info("Character Looks", "This model has no looks of its own: dress it from Clothing and Hair & Body "
                                      "instead.",
                   [] { return std::string("0"); });
            return;
        }
        const int n = int(ids.size());
        const std::string model = modelName(p);
        m.action("Next Look", util::fmt("Put on the next of this model's %d looks (after the last one, the first again).", n), [] { liveNextLook(); })
            .val([n] {
                const int last = liveLastLook();
                return last < 0 ? util::fmt("%d looks", n) : util::fmt("%d of %d", last, n - 1);
            });
        const uint64_t modelKey = game::modelOf(p);
        for (int i = 0; i < n; ++i) {
            m.action(util::fmt("Look %d", i),
                     util::fmt("Puts look %d of %s on (outfit:%s#look=%d, id 0x%08X) in place of what it wears. "
                               "Right: star it for Saved Character Looks.", i, pedLabel(p).c_str(),
                               model.c_str(), i, ids[size_t(i)]),
                     [i] { liveLook(i); })
                .right([modelKey, i] { peds::toggleSavedLook(modelKey, i); }, "Star")  // woxa99, pull request #20
                .val([modelKey, i] {
                    const bool starred = peds::isLookSaved(modelKey, i);
                    if (liveLastLook() == i) return i18n::tr(starred ? "Starred, Put On" : "Put On");
                    return starred ? i18n::tr("Starred") : std::string();
                })
                ;
        }
        m.info("Note", i18n::tr("Puts the whole look on. When the game redresses the ped (a cutscene, a respawn), "
               "pick it again. Put Clothes Back undoes it."));
    };
    ui::get(g_liveOutfits).rebuild = [](ui::Menu& m) {
        const Ped p = liveTarget();
        if (!alive(p)) { m.info("Ped", "No ped selected.", [] { return i18n::tr("none"); }); return; }
        util::Ini ini;
        ini.load(outfitsPath());
        if (migrateOutfits(ini)) saveOutfits(ini);
        m.action(i18n::tr("Original Look"), i18n::tr("Put Clothes Back: what this ped wore before Aerosine's first change."), [] {
            Ped q;
            std::string who;
            if (liveReady(&q, &who)) jobs::post(i18n::tr("Putting clothes back").c_str(), [q, who] { restorePed(q, who); });
        });
        const uint64_t here = game::modelOf(p);
        const int slots = slotCount(ini, "slots");
        for (int n = 1; n <= slots; ++n) {
            const Slot sl = readSlot(ini, n);
            std::string desc = slotSummary(sl);
            if (!sl.empty())
                desc += ". " + (sl.model == here ? i18n::tr("Change into this saved outfit.")
                                : g_liveMode == Live::Self ? util::fmt(i18n::tr("You become %s, in this outfit.").c_str(), slotWho(sl).c_str())
                                                           : util::fmt(i18n::tr("This ped is swapped for %s where it stands, in this outfit.").c_str(), slotWho(sl).c_str()));
            const std::string who = sl.empty() ? i18n::tr("empty") : slotWho(sl);
            m.action(outfitLabel(ini, slotKey(n), n, util::fmt(i18n::tr("Outfit %d").c_str(), n)), desc,
                     [n] { wearSlot(n); }).val([who] { return who; });
        }
        // Your story character's own outfits, while you're a model: back to them in that outfit.
        if (g_liveMode == Live::Self && game::transformed()) {
            const std::string story = whoMale() ? "jason" : "lucia";
            for (int n = 1, most = slotCount(ini, story); n <= most; ++n) {
                const std::string key = util::fmt("%s_%d", story.c_str(), n), cur = ini.get(key);
                if (cur.empty()) continue;
                const auto who = whoLabel();
                m.action(outfitLabel(ini, key, n, util::fmt(i18n::tr("%s Outfit %d").c_str(), who.c_str(), n), who + ": "),
                         util::fmt(i18n::tr("Back to %s, in their saved outfit %d.").c_str(), whoLabel().c_str(), n), [cur, n] {
                             keepOff("you changed into an outfit");
                             jobs::post(i18n::tr("Restoring your character").c_str(), [cur, n] {
                                 if (!game::restoreOriginal()) return util::notify("Couldn't switch back (ViceHook.log)");
                                 applyList(cur, util::fmt(i18n::tr("outfit %d").c_str(), n));
                             });
                         });
            }
        }
        addClothesOnlyRow(m);
        m.link("Save Current As...", g_outfitSave, i18n::tr("Save what this ped wears, with its model, in any slot: every piece, 1:1."));
        m.link("Rename an Outfit...", g_outfitRename, "Give a saved outfit a name.").markNew("0.14.5");  // #372
        m.link("Delete an Outfit...", g_outfitDelete, i18n::tr("Empty a slot."));
        addSlotsRow(m, "slots");
    };
    ui::get(g_outfitSave).rebuild = [](ui::Menu& m) {
        util::Ini ini;
        ini.load(outfitsPath());
        const int slots = slotCount(ini, "slots");
        for (int n = 1; n <= slots; ++n) {
            const Slot sl = readSlot(ini, n);
            const std::string who = sl.empty() ? i18n::tr("empty") : slotWho(sl);
            m.action(outfitLabel(ini, slotKey(n), n, util::fmt(i18n::tr("Outfit %d").c_str(), n)),
                     sl.empty() ? i18n::tr("Save what this ped wears here.") : util::fmt(i18n::tr("Holds %s: saving here replaces it.").c_str(), slotSummary(sl).c_str()), [n] {
                         const Ped q = liveTarget();
                         if (!alive(q)) return util::notify(i18n::tr("No ped to dress: select one first").c_str());
                         dropOrphanName(slotKey(n));  // 0.14.5 (#372)
                         std::string why;
                         if (!saveOutfit(q, n, &why)) return util::notify("%s", why.c_str());
                         util::Ini in2;
                         in2.load(outfitsPath());
                         util::notify(i18n::tr("Saved outfit %d: %s").c_str(), n, slotSummary(readSlot(in2, n)).c_str());
                         ui::refresh();
                     }).val([who] { return who; });
        }
        addSlotsRow(m, "slots");
    };
    ui::get(g_outfitDelete).rebuild = [](ui::Menu& m) {
        util::Ini ini;
        ini.load(outfitsPath());
        int listed = 0;
        const int slots = slotCount(ini, "slots");
        for (int n = 1; n <= slots; ++n) {
            const Slot sl = readSlot(ini, n);
            if (sl.empty()) continue;
            ++listed;
            m.action(outfitLabel(ini, slotKey(n), n, util::fmt(i18n::tr("Delete Outfit %d").c_str(), n)), slotSummary(sl), [n] {
                util::Ini in2;
                in2.load(outfitsPath());
                in2.set(slotKey(n), "");
                in2.set(slotKey(n) + ".name", "");
                if (!saveOutfits(in2)) return util::notify("Couldn't write outfits.ini");
                util::notify(i18n::tr("Outfit %d deleted").c_str(), n);
                ui::refresh();
            }).val([who = slotWho(sl)] { return who; });
        }
        if (!listed) m.info("Outfits", "No saved outfits.", [] { return std::string("0"); });
    };
}

// 0.14.5 (Discord: "the game has no such piece for this body" for every beard): a catalog beard is the barber's item, not
// a piece, so it has no key for any body. When the game dresses a ped it puts the pieces the style is made of on instead,
// in up to five categories: beard, mustache, chin, chops and stubble (Circle Beard & Goatee 04BCFEF3 is beard:77C1F232,
// mustache:B7B070C5 and stubble:5BB615AC on Jason). The wardrobe won't take a beard he doesn't own (fits = 0), and a build
// of the lead would drop what isn't in the wardrobe, so a hidden ped of their model (as learnLooks') is dressed in the
// item, and the facial hair the game gives it goes on them, each piece by the key the game builds for it, as a hairstyle's.
bool isBeardCat(uint32_t cat) {
    static const uint32_t parts[] = {util::joaat("mustache"), util::joaat("chin"), util::joaat("chops"), util::joaat("stubble")};
    return wearparts::base(metaped::name(cat)) == "beard" || std::find(std::begin(parts), std::end(parts), cat) != std::end(parts);
}
bool isFacialHair(uint32_t id) {
    const CatItem* ci = catalog(id);
    return ci && std::string(kCats[ci->parts].name) == "Facial Hair";
}
std::vector<metaped::Worn> beardPieces(const Ped& p) {
    std::vector<metaped::Worn> v = everyPiece(p);
    v.erase(std::remove_if(v.begin(), v.end(), [](const metaped::Worn& x) { return !isBeardCat(x.cat); }), v.end());
    return v;
}
std::string beardList(const std::vector<metaped::Worn>& v) {
    std::string out;
    for (const metaped::Worn& x : v) {
        std::string cat = metaped::name(x.cat);
        for (const char* n : {"mustache", "chin", "chops", "stubble"}) if (x.cat == util::joaat(n)) cat = n;
        out += (out.empty() ? "" : " ") + cat + util::fmt(":%08X", x.item);
    }
    return out.empty() ? "none" : out;
}
std::map<std::pair<uint64_t, uint32_t>, std::vector<metaped::Worn>> g_beards;  // {model, barber item} -> its pieces, once a session
// Worker fiber: the pieces barber item id is made of on p's model.
bool beardFor(const Ped& p, uint32_t id, std::vector<metaped::Worn>* out, std::string* why) {
    out->clear();
    const uint64_t model = game::modelOf(p);
    const auto known = g_beards.find({model, id});
    if (known != g_beards.end()) { *out = known->second; return true; }
    const Ped me = game::me();
    Vector3 pos = game::coords(me);
    pos.z -= 25.f;
    game::loadModel(model, 6000);
    Ped h;
    const bool ok = game::createHelperPed(model, pos, game::heading(me), &h);
    game::releaseModel(model);
    if (!ok || !game::exists(h)) { *why = "no ped of their model could be made to read the beard off"; return false; }
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(h, TRUE, TRUE);
    ENTITY::SET_ENTITY_VISIBLE(h, FALSE);
    ENTITY::SET_ENTITY_COLLISION(h, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(h, TRUE);
    game::teleport(h, pos);
    ENTITY::FREEZE_ENTITY_POSITION(h, TRUE);
    auto same = [](const std::vector<metaped::Worn>& a, const std::vector<metaped::Worn>& b) { return wearparts::sameItems(wearparts::items(a), wearparts::items(b)); };
    // Dressed in the item: its facial hair once it's no longer `from` and has stopped changing for 0.4 s (4 s at most).
    auto dressed = [&](const std::vector<metaped::Worn>& from) {
        if (!metaped::dress(h, {id}, why)) { *why = "the game wouldn't dress a ped in it: " + *why; return false; }
        std::vector<metaped::Worn> last;
        int still = 0;
        for (const double until = util::now() + 4.0; util::now() < until && game::exists(h);) {
            WAIT(100);
            ENTITY::SET_ENTITY_VISIBLE(h, FALSE);
            const std::vector<metaped::Worn> now = beardPieces(h);
            still = !now.empty() && !same(now, from) && same(now, last) ? still + 1 : 0;
            last = now;
            if (still >= 4) { *out = now; return true; }
        }
        return false;
    };
    // The whole of its facial hair, its own pieces included: what the game itself shows for the style. No change can also
    // mean the style is the beard the ped already has (Shaped Stubble, a fresh Jason's own 8580B9D6): that beard off, and
    // dressed again. Only when the game puts it back is it the style's.
    const std::vector<metaped::Worn> own = beardPieces(h);
    bool found = dressed(own), again = false;
    if (!found && why->empty() && !own.empty() && game::exists(h)) {
        again = true;
        for (const metaped::Worn& x : own) metaped::removeItem(h, x.item, nullptr);
        for (const double until = util::now() + 2.0; util::now() < until && !beardPieces(h).empty();) WAIT(50);
        if (!beardPieces(h).empty()) *why = "the hidden ped's own beard didn't come off";
        else found = dressed({});
    }
    if (!found && why->empty()) *why = "the game gave a ped of their model no facial hair for it";
    util::log("wardrobe: beard %08X on a hidden ped of %016llX (its own: %s): %s%s", id, (unsigned long long)model, beardList(own).c_str(),
              found ? beardList(*out).c_str() : why->c_str(), found && again ? " (its own beard)" : "");
    Ped gone = h;
    game::deleteEntity(gone);
    if (found) g_beards[{model, id}] = *out;
    return found;
}
// The Facial Hair item p wears, 0 when none learned this session matches what's on them.
uint32_t beardItemOn(const Ped& p) {
    if (!alive(p)) return 0;
    const uint64_t model = game::modelOf(p);
    const std::vector<uint32_t> on = wearparts::items(beardPieces(p));
    for (const auto& [key, pieces] : g_beards)
        if (key.first == model && wearparts::sameItems(on, wearparts::items(pieces))) return key.second;
    return 0;
}
// Worker fiber: barber item id on p, in place of all the facial hair they have (wearOnPed's way for Facial Hair).
bool beardOn(const Ped& p, const std::string& who, uint32_t id, const std::string& name, bool quiet) {
    auto refused = [&](const std::string& why) {
        util::log("wardrobe: %s on %s: %s", name.c_str(), who.c_str(), why.c_str());
        if (!quiet) util::notify(i18n::tr("%s: %s can't go on: %s").c_str(), who.c_str(), name.c_str(), i18n::tr("the game has no such piece for this body").c_str());
        return false;
    };
    std::string why;
    std::vector<metaped::Worn> pieces;
    if (!beardFor(p, id, &pieces, &why)) return refused(why);
    if (!alive(p)) return false;
    const std::vector<metaped::Worn> was = beardPieces(p);
    const wearparts::Swap swap = wearparts::swap(wearparts::items(was), wearparts::items(pieces));
    std::vector<metaped::PieceKey> keys;  // the ones not on them yet
    for (metaped::Worn& x : pieces) {
        std::string w;
        // one part missing would be another style: nothing goes on
        if (!metaped::pieceKey(p, x.item, &x.key, &w)) return refused("no key for " + beardList({x}) + ": " + w);
        x.keyAt = 0;
        if (std::find(swap.on.begin(), swap.on.end(), x.item) != swap.on.end()) keys.push_back(x.key);
    }
    std::vector<uint32_t> didnt, noRoom;
    std::vector<metaped::Component> look;
    // 0.15.5 (#551): no room for both (64 pieces): the old one off first, back on below if the new one doesn't go on
    const bool tight = metaped::look(p, &look, nullptr) && look.size() + keys.size() > size_t(metaped::kMostPieces);
    if (tight)
        for (uint32_t it : swap.off) metaped::removeItem(p, it, nullptr);
    if (!keys.empty()) wearKeys(p, keys, &didnt, &noRoom);
    if (!alive(p)) return false;
    if (!didnt.empty()) {
        for (uint32_t it : swap.on)
            if (std::find(didnt.begin(), didnt.end(), it) == didnt.end()) metaped::removeItem(p, it, nullptr);
        if (tight) metaped::waitRoom(p), putBack(p, was);
        if (!noRoom.empty()) {
            util::log("wardrobe: %s on %s: no room for it: left as they were", name.c_str(), who.c_str());
            if (!quiet) util::notify(i18n::tr(metaped::kFull).c_str(), who.c_str());
            return false;
        }
        return refused(util::fmt("%zu of its %zu pieces didn't load: left as they were", didnt.size(), pieces.size()));
    }
    std::vector<uint32_t>& mine = addedOn(p);  // Kerosene's, so a later change keeps them and Save Current As saves them
    for (uint32_t it : swap.off) {
        metaped::removeItem(p, it, nullptr);
        mine.erase(std::remove(mine.begin(), mine.end(), it), mine.end());
        wearlook::pieceOff(p, it);  // on a look from Wear Their Look: a change to it, as wearOnPed's
    }
    for (const metaped::Worn& x : pieces) {
        if (std::find(mine.begin(), mine.end(), x.item) == mine.end()) mine.push_back(x.item);
        wearlook::pieceOn(p, x);
    }
    util::log("wardrobe: %s on %s: %s, in place of %s", name.c_str(), who.c_str(), beardList(pieces).c_str(), beardList(was).c_str());
    if (!quiet) util::notify("%s: %s", who.c_str(), name.c_str());
    ui::refresh();
    return true;
}
void storyLiveWear(uint32_t id, std::string name) {
    const Ped p = storyPed();
    util::log("wardrobe: the game wouldn't add %08X to %s's wardrobe: putting it on the live look", id, whoName());
    unequipReplaced(id);  // the wardrobe pieces it replaces are off in the wardrobe too, so a later wardrobe change keeps it off them
    reload();
    wearOnPed(p, whoLabel(), id, name);
}
Ped persPed() { return PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(charHash())); }
void lookReplaced(const Ped& p) {
    const auto it = g_peds.find(pedKey(p));
    if (it != g_peds.end() && it->second.ped == p) it->second.look = -1;
}
// Kerosene's record of the look (lastLook) can outlive it: Take Off Everything, a cutscene or a safe house dress the
// character without Kerosene. So a look counts as on only when the pieces it was seen to put on (learnLook) are all on
// the character now; unknown pieces count as not on, so the look is put on again rather than trusted (review of #40).
bool lookShowing(const Ped& p, int index) {
    if (index < 0 || lastLook(p) != index) return false;
    const auto m = g_lookItems.find(game::modelOf(p));
    if (m == g_lookItems.end()) return false;
    const auto l = m->second.find(index);
    if (l == m->second.end() || l->second.empty()) return false;
    std::vector<uint32_t> on;
    for (const Piece& q : piecesOn(p)) on.push_back(q.item);
    for (uint32_t it : l->second)
        if (std::find(on.begin(), on.end(), it) == on.end()) return false;
    return true;
}
std::vector<uint32_t> shownLookItems(const Ped& p) {
    if (!lookShowing(p, lastLook(p))) return {};
    const auto m = g_lookItems.find(game::modelOf(p));
    if (m == g_lookItems.end()) return {};
    const auto l = m->second.find(lastLook(p));
    return l == m->second.end() ? std::vector<uint32_t>{} : l->second;
}
std::vector<std::pair<uint32_t, uint32_t>> storyLivePieces() {
    std::vector<std::pair<uint32_t, uint32_t>> out;
    const Ped p = storyPed();
    if (!game::exists(p)) return out;
    auto it = g_peds.find(pedKey(p));
    if (it == g_peds.end() || it->second.added.empty() || it->second.ped != p) return out;
    for (const Piece& q : piecesOn(p))
        if (std::find(it->second.added.begin(), it->second.added.end(), q.item) != it->second.added.end()) out.push_back({q.item, q.cat});
    return out;
}
// 0.13.1: everything the story character has on, for Wearing Now and its count: what Kerosene put on, the wardrobe's worn
// pieces, then every other piece on them now (their own, a Wear Their Look look's, one a mission put on), then the ones
// no list can take off. Read from the ped as it is, so an accessory put on any way shows.
std::vector<WearRow> storyWearing(const Ped& sp, int* bodyParts) {
    std::vector<WearRow> out;
    if (bodyParts) *bodyParts = 0;
    auto has = [&out](uint32_t it) {
        for (const WearRow& r : out) if (r.item == it) return true;
        return false;
    };
    for (const auto& [item, cat] : storyLivePieces()) out.push_back({item, cat, 1});
    for (const Owned& o : g_c.items) {
        if (!o.worn || isBody(o.item)) continue;  // the body isn't a piece you can take off
        const CatItem* c = catalog(o.item);
        if (c && !has(o.item)) out.push_back({o.item, uint32_t(c->cat), 0});
    }
    if (alive(sp)) {
        for (const Piece& q : piecesOn(sp)) if (!has(q.item)) out.push_back({q.item, q.cat, 2});
        for (const Piece& q : piecesUnlisted(sp, bodyParts)) if (!has(q.item)) out.push_back({q.item, q.cat, 3});
    }
    return out;
}
// #75: is the story character showing what its wardrobe says it wears? Every worn clothing piece of the wardrobe must be
// on its live look (by item), and no mission outfit may be set (finishLook drops it). False when it can't be told, so
// the caller builds the look as before: this only ever saves a build, it never skips a needed one.
bool wardrobeShows(const Ped& p, std::string* detail) {
    if (!metaped::supported(nullptr) || storyOutfit()) return false;
    std::vector<metaped::Worn> w;
    if (!metaped::worn(p, &w, nullptr)) return false;
    int clothes = 0, missing = 0;
    for (const Owned& o : g_c.items) {
        if (!o.worn || isBody(o.item) || !isClothing(o.item)) continue;
        ++clothes;
        if (std::none_of(w.begin(), w.end(), [&o](const metaped::Worn& x) { return x.item == o.item; })) ++missing;
    }
    if (detail) *detail = util::fmt("%d of %d wardrobe clothing pieces on the look", clothes - missing, clothes);
    return clothes > 0 && !missing;
}
// Worker fiber (#75): the outfit's live-look pieces (`live`: pieces the game wouldn't add to the wardrobe) on the story
// character p, and Kerosene's other live-look pieces off. The wardrobe's build (finishLook -> metaped::dress) gives the
// game the wardrobe's pieces only and lands asynchronously: whenever it lands it removes the live pieces, including
// after they were put back, and a read taken before it landed still shows them (the reporter's 2, 1 or 0 pieces for the
// same press). So nothing is trusted until the look has held still and the build has had time to land (builtAt: when it
// was asked for, 0 for no build), and the pieces are watched for a while after the last ones went on: one that
// disappears goes on again, up to kLiveRounds times. Whatever is still missing at the end is reported, not counted as done.
constexpr int kLiveRounds = 3;
constexpr double kBuildLands = 2.5;  // seconds after a build before its result is trusted (in game it lands in about 1 s)
constexpr double kLiveWatch = 1.5;   // seconds the pieces are watched after the last ones went on
bool lookQuiet(const Ped& p, int maxPolls) {  // the look unchanged for 0.6 s (4 polls 150 ms apart), at most maxPolls polls
    std::vector<metaped::Component> last, now;
    if (!metaped::look(p, &last, nullptr)) return false;
    int still = 0;
    for (int i = 0; i < maxPolls && still < 4; ++i) {
        WAIT(150);
        if (!game::exists(p) || !metaped::look(p, &now, nullptr)) return false;
        still = metaped::differs(last, now) ? 0 : still + 1;
        last = now;
    }
    return still >= 4;
}
LiveResult dressStoryLive(const Ped& p, const std::vector<uint32_t>& live, const std::string& who, double builtAt, const PackMap* packs) {
    LiveResult r;
    std::vector<uint32_t> put;
    auto has = [](const std::vector<uint32_t>& v, uint32_t id) { return std::find(v.begin(), v.end(), id) != v.end(); };
    auto onNow = [&p]() {
        std::vector<uint32_t> v;
        for (const Piece& q : piecesOn(p)) v.push_back(q.item);
        return v;
    };
    // Let the build land before anything is read. With no live pieces to put on or take off, a second (it lands in about
    // one in game) and the look holding still are enough: the full 2.5 s is for pieces that a late build would drop.
    const bool nothingLive = live.empty() && storyLivePieces().empty();
    while (builtAt > 0 && util::now() - builtAt < (nothingLive ? 1.0 : kBuildLands) && alive(p)) WAIT(100);
    lookQuiet(p, 20);
    if (nothingLive) return r;
    // 0.14.1 (#317): one of the outfit's pieces is on when it's on by any of its items
    auto inLive = [&](uint32_t item) { return std::any_of(live.begin(), live.end(), [&](uint32_t id) { return samePiece(id, item, packIn(packs, id)); }); };
    auto isOn = [&](const std::vector<uint32_t>& on, uint32_t id) { return std::any_of(on.begin(), on.end(), [&](uint32_t n) { return samePiece(id, n, packIn(packs, id)); }); };
    // Kerosene's live pieces the outfit doesn't have come off.
    for (const auto& [item, cat] : storyLivePieces())
        if (!inLive(item) && takeOffPed(p, who, item, cat, itemName(item), true)) ++r.off;
    double watchUntil = live.empty() ? 0 : util::now() + (builtAt > 0 ? kLiveWatch : 0.0);
    for (;;) {
        if (!alive(p)) { r.missing = live; break; }
        const std::vector<uint32_t> on = onNow();
        r.missing.clear();
        for (uint32_t id : live)
            if (!isOn(on, id) && !has(r.missing, id)) r.missing.push_back(id);
        if (r.missing.empty()) {
            if (util::now() >= watchUntil) break;  // on, and stayed on
            WAIT(150);
            continue;
        }
        if (r.rounds == kLiveRounds) break;
        if (r.rounds) util::log("wardrobe: %zu live-look piece%s gone again after round %d: putting %s back", r.missing.size(),
                                r.missing.size() == 1 ? "" : "s", r.rounds, r.missing.size() == 1 ? "it" : "them");
        ++r.rounds;
        for (uint32_t id : r.missing)
            if (wearOnPed(p, who, id, itemName(id), true, packIn(packs, id)) && !has(put, id)) put.push_back(id);
        lookQuiet(p, 20);
        watchUntil = util::now() + kLiveWatch;
    }
    r.put = int(put.size());  // pieces put on, each once however many rounds it took
    return r;
}
// Worker fiber (TheAngryPenguin's report, 0.12.0): the accessories and hair the story character p wore before a change that
// had the game build the look from the wardrobe (`was`), back on where that build dropped them. The build only knows the
// wardrobe's pieces (Kerosene's live ones are dressStoryLive's), so a piece the game put on by itself (a mask from its
// shop or a mission, a kit piece) was gone after any change made in the Wardrobe. `changed(x)`: the change took x off or put
// something in its place, so it stays off. Each goes back by the key its record holds, else one built for it
// (builtKey), once the build has had time to land (#75: a late build drops what went on before it), and is checked once
// more after. alsoMine: Kerosene's live pieces too (Put Clothes Back after Take Off Everything: no list holds them any
// more). How many went back on.
int keepWorn(const Ped& p, const std::vector<metaped::Worn>& was, const std::function<bool(const metaped::Worn&)>& changed, double builtAt, bool alsoMine) {
    auto in = [](const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& y) { return y.item == item; }); };
    std::vector<metaped::Worn> keep;
    const std::vector<uint32_t> mine = addedOn(p);  // Kerosene's live pieces: dressStoryLive puts those back
    for (const metaped::Worn& x : was) {
        // accessories and hair only: clothes that aren't the wardrobe's (a mission outfit) give way to the wardrobe's, as before
        if (!x.item || metaped::bodyPart(x.cat) || !metaped::listable(x.cat) || metaped::covers(x.cat) || in(keep, x.item) || changed(x)) continue;
        if (!alsoMine && std::find(mine.begin(), mine.end(), x.item) != mine.end()) continue;
        const Owned* o = owned(x.item);
        if (o && o->worn) continue;  // the wardrobe's own: the build put it on (or it doesn't show on this body)
        keep.push_back(x);
    }
    if (keep.empty() || !alive(p)) return restyleKept(p, was, changed, builtAt), 0;
    while (builtAt > 0 && util::now() - builtAt < kBuildLands && alive(p)) WAIT(100);
    lookQuiet(p, 20);
    int put = 0;  // each try that went on (a piece the build dropped twice counts twice)
    std::vector<metaped::Worn> lost;
    for (int round = 0; round < 2 && alive(p); ++round) {
        const std::vector<metaped::Worn> on = everyPiece(p);
        std::vector<metaped::PieceKey> keys;
        lost.clear();
        for (metaped::Worn x : keep) {
            if (in(on, x.item)) continue;
            if (x.keyAt >= 0 || builtKey(p, x.item, &x.key, styleOf(x))) keys.push_back(x.key);
            lost.push_back(x);
        }
        if (keys.empty()) break;
        put += wearKeys(p, keys, nullptr);
        lookQuiet(p, 10);
    }
    std::vector<metaped::Worn> still;
    if (alive(p)) {
        const std::vector<metaped::Worn> on = everyPiece(p);
        for (const metaped::Worn& x : lost)
            if (!in(on, x.item)) still.push_back(x);
    }
    util::log("wardrobe: %s: %zu piece%s not from the wardrobe kept over the change (%d put back by key)%s%s", whoName(), keep.size(),
              keep.size() == 1 ? "" : "s", put, still.empty() ? "" : "; still off: ", still.empty() ? "" : pieceList(still).c_str());
    restyleKept(p, was, changed, builtAt);
    return put;
}
// One build for the whole look (0.11.0). A piece the game won't add to Jason's or Lucia's wardrobe used to be glued on
// after the wardrobe's build, one by one (a second each, then a watch): an outfit took 5 to 20 s, and pants glued onto
// a body built without any could leave the body showing through them (the game hides the body under clothes when it
// builds a look, not when a piece is added to one). The game's dressing builds from a list in a look inventory of its
// own, not from the wardrobe, so every piece goes in that list: the wardrobe's, the ones it won't hold, hair, colours,
// makeup. One build, about a second, the body hidden the game's way. A piece the build didn't take goes on by hand.
// live: the pieces that aren't in the wardrobe (remembered as Kerosene's, so a later change keeps them).
// 0.12.1: a live piece outside the catalog (Wear by Hash, an Extra Pieces kit piece) can't be in the build's list, and was
// left out of it without a word: the build took it off, nothing put it back, and it was still remembered as on (gloves
// 8C8642BF and a balaclava C0DE3D00 lost from a saved outfit, "except 2 pieces"). It goes on by hand once the build has
// landed, as a piece the build left out does, and is reported when it won't.
// outfit (0.12.1): a whole outfit, checked 1:1 after (applyList): the pieces outside the catalog go on together by their
// keys, loaded while the build landed, instead of one by one (each waiting for its own change to show). One piece picked
// in the Wardrobe still goes on by itself, as it takes the place of what it replaces.
// picked (0.15.0, #406): the one piece just picked. Nothing put back by hand after the build may take it off again.
// 0.15.5 (#551): a list with more than the game can hold on one ped is built without some accessories, which go on by hand after it,
// as far as there's room.
Composed composeStory(const Ped& sp, const std::vector<uint32_t>& items, const std::vector<uint32_t>& live, bool outfit, const PackMap* packs, uint32_t picked, const metaped::Styles& asked) {
    Composed c;
    std::vector<uint32_t> list, outside;
    auto has =[](const std::vector<uint32_t>& v, uint32_t id) { return std::find(v.begin(), v.end(), id) != v.end(); };
    for (uint32_t id : items) {
        if (!id || isBody(id) || has(list, id) || has(outside, id)) continue;
        if (catalog(id)) list.push_back(id);
        else if (has(live, id)) outside.push_back(id);
    }
    for (uint32_t id : live)
        if (id && !catalog(id) && !isBody(id) && !has(outside, id)) outside.push_back(id);
    if (list.empty() || !alive(sp) || !metaped::canDress(nullptr)) return c;
    const double t0 = util::now();
    std::vector<metaped::Component> before, after;
    metaped::look(sp, &before, nullptr);
    std::vector<uint32_t> wasOn;
    for (const Piece& q : piecesOn(sp)) wasOn.push_back(q.item);
    const std::vector<metaped::Worn> wasWorn = outfit ? std::vector<metaped::Worn>{} : everyPiece(sp);
    // 0.15.5 (#546): an outfit's pieces worn as saved; for one piece picked, the others as they are now (a change of clothes can
    // change how the rest sits, so then only a hood, a cap and the like)
    metaped::Styles styles = outfit ? asked : stylesOf(wasWorn, !isClothing(picked));
    styles.erase(picked);
    clearStoryOutfit();  // the outfit the game holds would win over the list
    std::string why;
    std::vector<uint32_t> over;  // no room for these in the build
    if (!metaped::dress(sp, list, &why, &over, spareOf(list, {picked}), styles)) {
        util::log("wardrobe: one build for %s refused: %s", whoName(), why.c_str());
        return c;
    }
    c.built = true;
    g_dressAt = util::now();
    if (!styles.empty()) {  // 0.15.5 (#546)
        std::string ways;
        for (const auto& [id, s] : styles) if (has(list, id)) ways += util::fmt(" %s (%08X) in %08X", itemName(id).c_str(), id, s);
        if (!ways.empty()) util::log("wardrobe: %s: not worn the usual way in this build:%s", whoName(), ways.c_str());
    }
    lookReplaced(sp);
    // 0.12.1: the pieces outside the catalog go on by hand once the build has landed: their files are asked for now, so
    // they load while it lands instead of one after the other afterwards (a second or so each in game).
    // 0.14.1 (#317): only those the game knows now. A key asked for while no registered kit defines its item fails in the
    // game for good (research/wardrobe/NOTES.md, "kit registration"), and asking again every second keeps it failed: after
    // a restart no kit is pinned, so a saved outfit's NPC kit pieces (Swimming Underwear 1 style 4, Boxers Underwear 1
    // style 6) were spoiled here, before wearOnPed registered their kit, and never loaded ("not loaded after 6.2 s").
    // Theirs are asked for by wearOnPed once the kit is in; one whose kit registers meanwhile is asked for from then on.
    std::vector<metaped::PieceKey> early;
    std::map<uint32_t, metaped::PieceKey> together;  // outfit: by key, all at once (an Extra Pieces kit piece still by itself)
    for (uint32_t id : outside) {
        metaped::PieceKey k;
        if (!builtKey(sp, id, &k, packIn(packs, id))) continue;
        early.push_back(allLods(k));
        if (outfit && !extra(id)) together[id] = k;
    }
    for (uint32_t id : over)
        if (metaped::PieceKey k; builtKey(sp, id, &k, styles.count(id) ? styles[id] : 0)) early.push_back(allLods(k)), together[id] = k;
    auto askEarly = [&early] {
        for (const metaped::PieceKey& k : early)
            if (gameKnows(k) && metaped::pieceLoaded(k) != 1) metaped::requestPiece(k, nullptr);
    };
    askEarly();
    settle(sp, before, &after);
    std::vector<uint32_t> on;
    for (const Piece& q : piecesOn(sp)) on.push_back(q.item);
    // Not held as a reference: the waits below let the UI fiber drop the state of a ped that's gone (liveTick), and the
    // reference would then point into a freed map node.
    addedOn(sp).clear();
    std::vector<uint32_t> hand;
    for (uint32_t id : list) {
        if (has(on, id)) c.taken.push_back(id);
        // By hand only what was showing before or isn't the wardrobe's: a wardrobe piece the build leaves out and that
        // wasn't on doesn't show on this body either way (trying cost 3 s of waiting for a change that never comes).
        else if (!has(live, id) && !has(wasOn, id) && !has(over, id)) c.skipped.push_back(id);
        else hand.push_back(id);
    }
    for (uint32_t id : outside) hand.push_back(id);  // 0.12.1: never in the build, so always by hand
    if (!hand.empty()) {
        // The build left pieces out: it may still be landing (#75: a late build drops what went on before it landed), so
        // it's given the time it can take before they go on, and they're checked once more after.
        for (double nextAsk = util::now() + 1.0; util::now() - g_dressAt < kBuildLands && alive(sp);) {
            if (util::now() >= nextAsk) askEarly(), nextAsk = util::now() + 1.0;
            WAIT(100);
        }
        lookQuiet(sp, 20);
        auto shown = [&sp, packs](uint32_t id) {
            for (const Piece& q : piecesOn(sp))
                if (samePiece(id, q.item, packIn(packs, id))) return true;
            return false;
        };
        auto kindOf = [](uint32_t id) { const CatItem* i = catalog(id); return std::string(i ? kCats[i->parts].name : ""); };
        auto stays = [&](uint32_t id, const char* how) {  // off for good: not by hand, not missing
            hand.erase(std::remove(hand.begin(), hand.end(), id), hand.end());
            util::log("wardrobe: %s: %s stays off: %s", whoName(), itemName(id).c_str(), how);
        };
        if (picked && shown(picked))
            for (uint32_t id : std::vector<uint32_t>(hand))
                if (id != picked && !shown(id) && !has(over, id) && wardroberules::trustBuild(kindOf(id), kindOf(picked)))  // `over` it was never given
                    stays(id, "the game's build left it out for the piece picked");
        for (int round = 0; round < 2 && !hand.empty(); ++round) {
            std::vector<metaped::PieceKey> keys;
            std::vector<uint32_t> keyed;
            for (uint32_t id : std::vector<uint32_t>(hand)) {
                if (has(c.byHand, id)) continue;
                const auto t = together.find(id);
                if (t != together.end()) { keys.push_back(t->second), keyed.push_back(id); continue; }
                const bool pickedOn = picked && id != picked && shown(picked);
                if (!wearOnPed(sp, whoLabel(), id, itemName(id), true, packIn(packs, id))) continue;
                if (pickedOn && alive(sp) && !shown(picked)) {  // it took the picked piece's place: undone
                    metaped::removeItem(sp, id, nullptr);
                    for (int i = 0; i < 3; ++i) WAIT(0);
                    wearOnPed(sp, whoLabel(), picked, itemName(picked), true, packIn(packs, picked));
                    std::vector<uint32_t>& mine = addedOn(sp);
                    mine.erase(std::remove(mine.begin(), mine.end(), id), mine.end());
                    stays(id, "it took the piece picked off");
                    continue;
                }
                c.byHand.push_back(id);
            }
            if (!keys.empty()) {
                std::vector<uint32_t> didnt;
                wearKeys(sp, keys, &didnt);
                for (uint32_t id : keyed)
                    if (!has(didnt, id)) c.byHand.push_back(id);
                util::log("wardrobe: %s: %zu piece%s the build couldn't have put on together by key, %zu refused", whoName(), keys.size(),
                          keys.size() == 1 ? "" : "s", didnt.size());
            }
            WAIT(600);
            std::vector<uint32_t> now, again;
            for (const Piece& q : piecesOn(sp)) now.push_back(q.item);
            for (uint32_t id : hand)  // 0.14.1 (#317): on by another of its items is on (Casual Shirt 1 by D0700983)
                if (std::none_of(now.begin(), now.end(), [&](uint32_t n) { return samePiece(id, n, packIn(packs, id)); })) again.push_back(id);
            for (uint32_t id : again) c.byHand.erase(std::remove(c.byHand.begin(), c.byHand.end(), id), c.byHand.end());
            hand = again;
        }
        c.missing = hand;
        for (uint32_t id : hand) if (has(over, id)) c.noRoom.push_back(id);
    }
    // 0.15.5 (#546): the build has every piece worn its usual way: the others stay tucked, rolled... for one new piece
    if (!outfit) restyleKept(sp, wasWorn, [picked](const metaped::Worn& x) { return x.item == picked; }, g_dressAt);
    if (game::exists(sp)) {
        std::vector<uint32_t>& mine = addedOn(sp);  // looked up again after the waits
        for (uint32_t id : live)
            if (std::find(c.missing.begin(), c.missing.end(), id) == c.missing.end() && std::find(mine.begin(), mine.end(), id) == mine.end()) mine.push_back(id);
    }
    c.seconds = util::now() - t0;
    util::log("wardrobe: %s in one build: %zu pieces (+%zu outside the catalog, by hand), %zu taken by the build, %zu put on by hand after it, "
              "%zu didn't go on, %zu wardrobe piece%s left out by the game, %.1f s", whoName(), list.size(), outside.size(), c.taken.size(),
              c.byHand.size(), c.missing.size(), c.skipped.size(), c.skipped.size() == 1 ? "" : "s", c.seconds);
    return c;
}
// Accessories first, then make-up and what else isn't clothing, then clothes, each from the end of the list. A hairstyle or beard, and
// what's in `keep` (what was just picked), stays in the build.
std::vector<uint32_t> spareOf(const std::vector<uint32_t>& list, const std::vector<uint32_t>& keep) {
    std::vector<uint32_t> by[3];
    for (size_t i = list.size(); i-- > 0;) {
        const CatItem* c = catalog(list[i]);
        const std::string kind = c ? kCats[c->parts].name : "";
        if (!c || kind == "Hairstyles" || kind == "Facial Hair" || std::find(keep.begin(), keep.end(), list[i]) != keep.end()) continue;
        const std::vector<uint32_t> parts = partsOf(list[i]);
        by[parts.empty() ? 1 : anyCovers(parts) ? 2 : 0].push_back(list[i]);
    }
    for (int k : {1, 2}) by[0].insert(by[0].end(), by[k].begin(), by[k].end());
    return by[0];
}
void wearLeft(const Ped& p, const std::vector<uint32_t>& left, double builtAt) {
    if (left.empty()) return;
    while (util::now() - builtAt < kBuildLands && alive(p)) WAIT(100);  // #75: a late build drops what went on before it
    if (!alive(p)) return;
    lookQuiet(p, 20);
    std::vector<metaped::PieceKey> keys;
    for (uint32_t id : left)
        if (metaped::PieceKey k; builtKey(p, id, &k)) keys.push_back(k);
    std::vector<uint32_t> didnt;
    const int on = wearKeys(p, keys, &didnt);
    lookQuiet(p, 10);
    util::log("wardrobe: %s: %zu piece%s the build had no room for: %d put on by hand%s", pedLabel(p).c_str(), left.size(), left.size() == 1 ? "" : "s", on,
              size_t(on) < left.size() ? ", no room for the rest" : "");
}
bool noPlaceFor(const Ped& p, uint32_t id) {
    if (!alive(p) || metaped::waitRoom(p, id)) return false;
    const std::vector<uint32_t> parts = partsOf(id);
    const CatItem* c = catalog(id);
    std::vector<metaped::Worn> on;
    if (!c || !coveredBy(p, id, true).empty() || !metaped::worn(p, &on, nullptr)) return false;
    for (const metaped::Worn& x : on) {
        if (std::find(parts.begin(), parts.end(), x.cat) != parts.end()) return false;
        const CatItem* o = catalog(x.item);
        if (o && (o->parts == c->parts || (placesOf(id).replaces & placesOf(x.item).places))) return false;
    }
    return true;
}
// A phone case (0.11.0): an inventory item that fits the phone's slot (851847C4), not the wardrobe's. It's found in the
// character's inventory the way the wardrobe is (by item and slot), added first when it isn't there, then equipped as a
// wardrobe piece is. The game shows it on the phone. Not checked in game yet: each step says what it did.
constexpr uint32_t kPhoneCaseSlot = 0x851847C4u;
bool findItem(int inv, uint32_t item, uint32_t slot, uint64_t out[2]) {
    alignas(16) uint64_t zero[4] = {}, g[4] = {};
    if (!vh::invoke<BOOL>(kGuidFromItem, inv, zero, item, slot, g)) return false;
    out[0] = g[0], out[1] = g[1];
    return g[0] || g[1];
}
void phoneCase(uint32_t id, std::string name) {
    jobs::post((i18n::tr("Changing the phone case") + "").c_str(), [id, name] {
        const Ped p = persPed();
        const std::string who = whoLabel();
        if (!alive(p)) return util::notify(i18n::tr("%s isn't here").c_str(), who.c_str());
        const int inv = inventoryOf(p);
        if (inv == -1) return util::notify("%s", i18n::tr("No inventory to put a phone case in").c_str());
        uint64_t g[2] = {};
        bool have = findItem(inv, id, kPhoneCaseSlot, g);
        if (!have) {
            std::string why;
            g_given.insert(id);
            vspawn::giveItem(p, id, 1, &why);
            for (int i = 0; i < 20 && !have; ++i) {
                WAIT(i ? 100 : 0);
                have = findItem(inv, id, kPhoneCaseSlot, g);
            }
            util::log("wardrobe: phone case %08X for %s: given, %s", id, whoName(), have ? "in the inventory" : "never arrived");
        }
        if (!have) return util::notify(i18n::tr("%s: the game wouldn't add %s").c_str(), who.c_str(), name.c_str());
        const int r = equip(inv, g, true);
        util::log("wardrobe: phone case %08X on %s's phone: equip -> %d", id, whoName(), r);
        util::notify(i18n::tr(r ? "%s's phone: %s" : "%s: the game wouldn't put %s on the phone").c_str(), who.c_str(), name.c_str());
    });
}
void storyLiveOff(uint32_t item, uint32_t cat, std::string name) {
    if (tattooItem(item) || tattoos::is(cat)) return setTattoos({{item, name}}, false);  // 0.15.5: out of the wardrobe's worn ones too
    undo::playerDresses();  // 0.15.0: the piece can be off for an addon only, and would come back
    const Ped p = storyPed();
    const std::string who = whoLabel();
    jobs::post((i18n::tr("Undressing") + " " + who).c_str(), [p, who, item, cat, name] {
        if (takeOffPed(p, who, item, cat, name)) costumeOff(p, who, item);  // 0.12.1: a costume comes off with its head
    });
}

// Wearing Now (0.14.0, #83): a piece taken off here is listed Off once it is off (the job after the take-off looks; one
// the game keeps on, or a hair the game keeps, is never listed). Not while a look from Wear Their Look is on: it keeps the
// pieces taken off it itself.
void wearingOff(uint32_t item, uint32_t cat, const std::string& name, int kind) {
    const Ped sp = storyPed();
    const int lead = wearlook::active() ? 0 : leadIndex(whoName());
    metaped::Worn was{};
    bool found = false;
    if (lead && alive(sp))
        for (const metaped::Worn& x : everyPiece(sp))
            if (x.item == item) { was = x, found = true; break; }
    if (kind == 0) setPiece(item, name, false);
    else storyLiveOff(item, cat, name);
    if (!found) return;
    jobs::post((i18n::tr("Undressing") + " " + whoLabel()).c_str(), [sp, was, lead] {
        if (!alive(sp)) return;
        const std::vector<uint32_t> on = itemsOf(everyPiece(sp));
        Dressing& d = dressing(lead);
        if (std::find(on.begin(), on.end(), was.item) != on.end() || std::any_of(d.off.begin(), d.off.end(), [&](const metaped::Worn& x) { return x.item == was.item; }))
            return;
        d.off.push_back(was);
        if (d.off.size() > 64) d.off.erase(d.off.begin());  // a list nobody reads back to the start
        saveDressing(lead);
        ui::refresh();
    });
}
// An Off row selected: that same piece back on. The wardrobe's own goes on through the wardrobe (its build, so the body is
// hidden under it the game's way); another catalog piece as Kerosene's (kept over later changes, as when it was picked in
// Clothing); anything else by the key it was worn with.
void wearingOn(const metaped::Worn& w, const std::string& name) {
    const Ped sp = storyPed();
    const int lead = leadIndex(whoName());
    if (tattooItem(w.item) || tattoos::is(w.cat)) setTattoos({{w.item, name}}, true);
    else if (catalog(w.item) && owned(w.item)) setPiece(w.item, name, true);
    else {
        beforeStoryChange("a Wardrobe change");
        keepOff("you put something on");
        const std::string who = whoLabel();
        jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [sp, w, who, name] {
            if (catalog(w.item)) return void(wearOnPed(sp, who, w.item, name));
            metaped::PieceKey k = w.key;
            std::vector<uint32_t> missing;
            const double asked = util::now();
            const bool on = alive(sp) && (w.keyAt >= 0 || builtKey(sp, w.item, &k, styleOf(w))) && wearKeys(sp, {k}, &missing) > 0 && missing.empty();
            if (on) util::notify("%s: %s", who.c_str(), name.c_str());
            else if (metaped::fullAt() >= asked) util::notify(i18n::tr(metaped::kFull).c_str(), who.c_str());
            else util::notify(i18n::tr("%s: %s didn't go on. Try again").c_str(), who.c_str(), name.c_str());
        });
    }
    if (!lead) return;
    jobs::post((i18n::tr("Dressing") + " " + whoLabel()).c_str(), [sp, w, lead] {
        if (!alive(sp)) return;
        const std::vector<uint32_t> on = itemsOf(everyPiece(sp));
        if (std::find(on.begin(), on.end(), w.item) == on.end()) return ui::refresh();
        Dressing& d = dressing(lead);
        const size_t was = d.off.size();
        d.off.erase(std::remove_if(d.off.begin(), d.off.end(), [&w](const metaped::Worn& x) { return x.item == w.item; }), d.off.end());
        bool changed = d.off.size() != was;
        if (!d.set.empty() && setMissing(sp, d, on).empty()) {  // every piece Take Off Everything took off is back on
            d.undressed.clear(), d.set.clear(), changed = true;
            util::log("wardrobe: %s's clothes from before Take Off Everything are all back on: forgotten", lead == 1 ? "Jason" : "Lucia");
        }
        if (changed) saveDressing(lead);
        ui::refresh();
    });
}

// The pieces Wearing Now lists as on (its count on the Wardrobe page): a wardrobe piece of clothing that isn't on the
// character is Off there (0.14.0, #83), and was counted as worn after Take Off Everything.
size_t wearingOnCount(const Ped& sp) {
    const std::vector<WearRow> rows = storyWearing(sp, nullptr);
    std::vector<uint32_t> on;
    const bool read = !wearlook::active() && leadIndex(whoName()) && itemsOnNow(sp, &on);
    size_t n = 0;
    for (const WearRow& r : rows)
        n += !(r.kind == 0 && (!catalog(r.item) || (read && (isClothing(r.item) || tattooItem(r.item)) && std::find(on.begin(), on.end(), r.item) == on.end())));
    return n;
}

// ---- Body Layers (0.12.1, from Syarx's pull request #66) -----------------------------------------------------------
// Wardrobe > Body Layers: the layers of Jason's or Lucia's body that aren't clothing (pubic and body hair, brows and
// lashes, skin details, colouring, make-up...), one row each: select one to take it off, again to put it back. The idea
// of a per-layer switch for the body comes from worldsmith by worldsmithh's "Skin pieces" (GPL-3.0-or-later, used as
// research, no code taken), and so does the list of the pubic hair items; it's built on Kerosene's own MetaPed reads
// (metaped::worn / removeItem / wearKeys). Left out: clothing, accessories and hair (Wearing Now has them), catalog
// pieces outside the body's categories (Hair & Body has them), and the body itself (body layers, head, eyes, teeth:
// taking one off leaves a hole, 0.10.0). Jason and Lucia only: adult bodies.
// A layer taken off stays off: the game puts the body's layers back when it rebuilds the look (an interior, a respawn, a
// change of clothes), so it's taken off again within half a second, until it's put back or the game fights it (30 times
// in a minute: left on, and said). Kept in body_layers.ini, so they come off again after the game is restarted.
// Changes from #66: the check is a look read (a few pointer reads) and only reads every piece when the look has changed
// since it last found the layers off (#66 read every piece twice a second, the cost 0.11.1 took out of Wear Their Look's
// guard, #116); a saved outfit's 1:1 pass leaves kept-off layers off (exactly()); Put All Back is one job and one load;
// Reset Kerosene moves body_layers.ini aside with the other settings; the page is under Hair & Body.
struct LayerOff { uint64_t model; uint32_t item, cat; metaped::PieceKey key; bool keyed; };
std::vector<LayerOff> g_layersOff;
int g_layersMenu = -1;
double g_layersNext = 0, g_layersWin = 0;
int g_layersCount = 0;
constexpr int kLayersMaxPerMinute = 30;
// the look as it was when the layers were last found off (or taken off): while it's unchanged, nothing is read
Ped g_layersPed;
std::vector<metaped::Component> g_layersLook;
int g_layersReads = 0;  // every-piece reads by the check (the simulator counts them)

bool layerKeptOff(const Ped& p, uint32_t item) {
    if (g_layersOff.empty() || !game::exists(p)) return false;
    const uint64_t m = game::modelOf(p);
    return std::any_of(g_layersOff.begin(), g_layersOff.end(), [&](const LayerOff& o) { return o.model == m && o.item == item; });
}
std::string bareCategory(uint32_t cat) {
    std::string n = metaped::name(cat);
    for (const char* pre : {"proxy", "alt"})
        if (n.rfind(pre, 0) == 0 && n.size() > strlen(pre)) n = n.substr(strlen(pre));
    return n;
}
bool coreLayer(uint32_t cat) {
    const std::string n = bareCategory(cat);
    for (const char* c : {"basetops", "basebottoms", "bodyuppers", "bodylowers", "fullbody", "heads", "eyes", "eyecaps", "teeth"})
        if (n == c) return true;
    return metaped::buildPart(cat);
}
// The pubic hair items, as worldsmith by worldsmithh lists them (its Skin pieces, core/src/outfit.rs; GPL-3.0-or-later,
// credited in README and THIRD-PARTY.txt): only used to name their rows.
constexpr uint32_t kPubicHair[] = {0x1058A252u, 0x3ABED547u, 0x5A0A328Bu, 0x76978833u, 0x7E843F4Du, 0x87F58D72u, 0xAB811A72u, 0xD3D9803Du};
std::string layerName(uint32_t item, uint32_t cat) {
    for (uint32_t h : kPubicHair)
        if (h == item) return i18n::tr("Pubic hair");
    if (const CatItem* c = catalog(item)) return label(*c);
    const std::string n = bareCategory(cat);
    if (n == util::fmt("%08X", cat)) return util::fmt(i18n::tr("Layer %08X").c_str(), item);  // a category no table names
    return util::fmt(i18n::tr("%s layer %08X").c_str(), n.c_str(), item);
}
bool layersPed(Ped* p) {
    *p = game::me();
    return alive(*p) && storyPedNow(*p);
}
struct Layer { uint32_t item, cat; metaped::PieceKey key; bool keyed, on; };
std::vector<Layer> bodyLayers(const Ped& p, std::string* why) {
    std::vector<Layer> out;
    std::vector<metaped::Worn> w;
    if (!metaped::worn(p, &w, why)) return out;
    for (const metaped::Worn& x : w) {
        if (!x.item || isBody(x.item) || metaped::listable(x.cat) || coreLayer(x.cat)) continue;
        if (catalog(x.item) && !metaped::bodyPart(x.cat)) continue;  // a catalog piece: Wearing Now and Hair & Body have it
        bool dup = false;
        for (Layer& l : out)
            if (l.item == x.item) {
                dup = true;
                if (!l.keyed && x.keyAt >= 0) l.key = x.key, l.keyed = true;
            }
        if (!dup) out.push_back({x.item, x.cat, x.key, x.keyAt >= 0, true});
    }
    const uint64_t m = game::modelOf(p);
    for (const LayerOff& o : g_layersOff) {
        if (o.model != m) continue;
        bool on = false;
        for (const Layer& l : out) on |= l.item == o.item;
        if (!on) out.push_back({o.item, o.cat, o.key, o.keyed, false});
    }
    return out;
}
// body_layers.ini: `<model key, 16 hex digits>.<item, 8 hex digits> = <category> <key lo> <key hi> <key gender> <keyed>`.
std::wstring layersPath() { return util::dataDir() + L"body_layers.ini"; }
void saveLayers() {
    g_layersLook.clear();  // what's kept off changed: the next check reads every piece
    util::Ini ini;
    for (const LayerOff& o : g_layersOff)
        ini.set(util::fmt("%016llX.%08X", (unsigned long long)o.model, o.item),
                util::fmt("%08X %016llX %08X %d %d", o.cat, (unsigned long long)o.key.lo, o.key.hi, o.key.gender, o.keyed ? 1 : 0));
    if (!ini.save(layersPath(), "# Aerosine Body Layers: the layers of Jason's and Lucia's body taken off in Wardrobe > Body Layers, kept off\n"
                                "# model.item = category key-lo key-hi key-gender keyed (hex; delete a line, or the file, to stop)\n"))
        util::log("wardrobe: couldn't write body_layers.ini");
}
void loadLayers() {
    g_layersOff.clear();
    util::Ini ini;
    if (!ini.load(layersPath())) return;
    for (const auto& [k, v] : ini.kv) {
        unsigned long long model = 0, lo = 0;
        unsigned item = 0, cat = 0, hi = 0;
        int gender = -1, keyed = 0;
        if (sscanf(k.c_str(), "%16llx.%8x", &model, &item) != 2 || !model || !item) continue;
        if (sscanf(v.c_str(), "%x %llx %x %d %d", &cat, &lo, &hi, &gender, &keyed) != 5) continue;
        metaped::PieceKey key;
        key.lo = lo, key.hi = hi, key.gender = gender;
        g_layersOff.push_back({model, item, cat, key, keyed != 0});
    }
    if (!g_layersOff.empty()) util::log("wardrobe: body layers: %zu kept off (body_layers.ini)", g_layersOff.size());
}
void forgetLayer(uint64_t model, uint32_t item) {
    g_layersOff.erase(std::remove_if(g_layersOff.begin(), g_layersOff.end(), [&](const LayerOff& o) { return o.model == model && o.item == item; }),
                      g_layersOff.end());
}

// Worker fiber: one layer off, remembered (with the key that puts it back) so it stays off.
void layerOff(const Ped p, const std::string who, const Layer l, const std::string name) {
    if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    metaped::PieceKey key = l.key;
    const bool keyed = l.keyed || metaped::pieceKey(p, l.item, &key, nullptr);
    std::vector<metaped::Component> before, after;
    metaped::look(p, &before, nullptr);
    std::string why;
    if (!metaped::removeItem(p, l.item, &why)) return util::notify(i18n::tr("%s: couldn't take %s off: %s").c_str(), who.c_str(), name.c_str(), i18n::tr(why).c_str());
    if (!settle(p, before, &after)) return util::notify(i18n::tr("%s: the game keeps %s on").c_str(), who.c_str(), name.c_str());
    const uint64_t m = game::modelOf(p);
    forgetLayer(m, l.item);
    g_layersOff.push_back({m, l.item, l.cat, key, keyed});
    saveLayers();
    g_layersWin = util::now(), g_layersCount = 0;
    util::log("wardrobe: body layer %s (%08X, %s) off %s, %s", name.c_str(), l.item, metaped::name(l.cat).c_str(), who.c_str(),
              keyed ? "key kept" : "no key to put it back");
    if (keyed) util::notify(i18n::tr("%s: %s off").c_str(), who.c_str(), name.c_str());
    else util::notify(i18n::tr("%s: %s off. It can't be put back on its own: select it again, then Put Clothes Back or a respawn brings it back").c_str(), who.c_str(), name.c_str());
    ui::refresh();
}
// Worker fiber: layers taken off go on again, with the keys they had, loaded together. How many went back on.
int layersOn(const Ped p, const std::string who, const std::vector<Layer> ls) {
    const uint64_t m = game::modelOf(p);
    std::vector<metaped::PieceKey> keys;
    std::vector<Layer> keyed;
    for (const Layer& l : ls) {
        forgetLayer(m, l.item);  // first, so the half-second check doesn't take it off again
        if (l.keyed) keys.push_back(l.key), keyed.push_back(l);
    }
    saveLayers();
    if (!alive(p) || keys.empty()) return 0;
    std::vector<uint32_t> missing;
    const int on = wearKeys(p, keys, &missing);
    for (const Layer& l : keyed)
        if (std::find(missing.begin(), missing.end(), uint32_t(l.key.lo)) != missing.end())
            g_layersOff.push_back({m, l.item, l.cat, l.key, l.keyed});  // still off: kept, so it can be tried again
    if (!missing.empty()) saveLayers();
    util::log("wardrobe: body layers back on %s: %d of %zu (%zu can't go back on their own)", who.c_str(), on, ls.size(), ls.size() - keys.size());
    return on;
}
void layerToggle(const Layer l) {
    Ped p;
    if (!layersPed(&p)) return util::notify(i18n::tr("Body Layers: Jason and Lucia only").c_str());
    if (leftAlone(p)) return;
    const std::string who = pedLabel(p), name = layerName(l.item, l.cat);
    // 0.13.1 (in game, 16 Dec: Lucia's face back on Sexyy Red's look after a load): a layer taken off a look from Wear
    // Their Look leaves its place empty, and the game fills the face from the lead's own record, so their own head came
    // back with it. Body Layers are for Jason's and Lucia's own body; on a look, the Wardrobe changes it.
    if (l.on && wearlook::active())
        return util::notify(i18n::tr("Body Layers change %s's own body: Revert the look first (Model Changer > Wear Their Look). To change the look, use the Wardrobe").c_str(),
                            who.c_str());
    if (l.on) return void(jobs::post((i18n::tr("Taking off") + " " + name).c_str(), [p, who, l, name] { layerOff(p, who, l, name); }));
    jobs::post((i18n::tr("Putting back") + " " + name).c_str(), [p, who, l, name] {
        if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
        if (!l.keyed) {
            forgetLayer(game::modelOf(p), l.item);
            saveLayers();
            util::notify(i18n::tr("%s: %s can't be put back on its own: Put Clothes Back or a respawn brings it back").c_str(), who.c_str(), name.c_str());
            return ui::refresh();
        }
        if (layersOn(p, who, {l})) util::notify(i18n::tr("%s: %s back on").c_str(), who.c_str(), name.c_str());
        else util::notify(i18n::tr("%s: the game didn't put %s back").c_str(), who.c_str(), name.c_str());
        ui::refresh();
    });
}

void buildLayersMenu() {
    loadLayers();
    g_layersMenu = ui::create("Body Layers", "wardrobe_layers");
    ui::get(g_layersMenu).remember = false;  // actions only: nothing to remember
    ui::get(g_layersMenu).rebuild = [](ui::Menu& m) {
        Ped p;
        if (!layersPed(&p)) {
            m.info("Body Layers", "Jason and Lucia only: play as one of them.", [] { return i18n::tr("unavailable"); }).na();
            return;
        }
        std::string why;
        if (!metaped::canWear(&why) || metaped::handsOff(p, &why)) {
            m.info("Body Layers", why, [] { return i18n::tr("unavailable"); }).na();
            return;
        }
        m.info("Character", "Whose body: the character you control.", [] { return pedLabel(game::me()); });
        const std::vector<Layer> v = bodyLayers(p, &why);
        if (v.empty()) {
            m.info("Body Layers", why.empty() ? i18n::tr("No layers to list on this body.") : why, [] { return std::string("0"); });
            return;
        }
        int off = 0;
        for (const Layer& l : v) {
            off += !l.on;
            const std::string name = layerName(l.item, l.cat);
            const std::string desc = l.on ? util::fmt(i18n::tr("%s. Select to take it off; select again to put it back. Item 0x%08X.").c_str(),
                                                      metaped::name(l.cat).c_str(), l.item)
                                          : util::fmt(i18n::tr("Taken off by Aerosine and kept off. Select to put it back. Item 0x%08X.").c_str(), l.item);
            m.action(name, desc, [l] { layerToggle(l); }).val([on = l.on] { return i18n::tr(on ? "On" : "Off"); });
        }
        if (off)
            m.action("Put All Back", "Every layer taken off here goes on again.", [] {
                Ped q;
                if (!layersPed(&q)) return util::notify(i18n::tr("Body Layers: Jason and Lucia only").c_str());
                const std::string who = pedLabel(q);
                jobs::post(i18n::tr("Putting back").c_str(), [q, who] {
                    std::string w;
                    std::vector<Layer> offNow;
                    for (const Layer& l : bodyLayers(q, &w))
                        if (!l.on) offNow.push_back(l);
                    const int on = layersOn(q, who, offNow);
                    util::notify(i18n::tr("%s: %d of %d layers back on").c_str(), who.c_str(), on, int(offNow.size()));
                    ui::refresh();
                });
            });
        m.info("Note", i18n::tr("Body layers that aren't clothing: body hair, brows, lashes, skin details. Unnamed "
               "ones show a number; try one to see. A removed layer stays off until you put it back."));
    };
}

// ---- Tattoos (0.15.5, #446) -------------------------------------------------------------------------------------------
// The game keeps no "none" for them outside its parlour, so the Wardrobe refused to take one off. tattoos.cpp does it: off the body, and marked
// not worn in the wardrobe. One goes on the same way, by itself: a build of the whole look for it took every other tattoo off.
struct TattooOn { uint32_t item = 0, cat = 0; std::string name, place; };
std::vector<TattooOn> tattoosOn(const Ped& p) {
    std::vector<TattooOn> v;
    if (!alive(p)) return v;
    for (const metaped::Worn& x : everyPiece(p))
        if (tattoos::is(x.cat) || tattooItem(x.item)) v.push_back({x.item, x.cat, pieceName(x.item, x.cat), tattoos::placeText(x.cat)});
    std::sort(v.begin(), v.end(), [](const TattooOn& a, const TattooOn& b) { return std::tie(a.place, a.name, a.item) < std::tie(b.place, b.name, b.item); });
    return v;
}
void setTattoos(const std::vector<std::pair<uint32_t, std::string>>& which, bool on) {
    if (which.empty()) return;
    if (!on && weatherfix::missionNow() == 1) return util::notify("%s", i18n::tr("Tattoos can't be removed during a mission or activity").c_str());
    const Ped p = persPed();
    const int w = whoMale();
    const std::string who = whoLabel();
    beforeStoryChange("a Wardrobe change");
    jobs::post((i18n::tr(on ? "Dressing" : "Undressing") + " " + who).c_str(), [p, w, who, which, on] {
        const auto still = [p, w] { return alive(p) && game::leadOf(p) == w && !STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS(); };
        int done = 0;
        for (const auto& [item, name] : which) {
            if (!alive(p)) {  // not in the world: what the wardrobe says is what they wear when they next appear
                if (!reload() || (on && !ensureOwned(item))) return util::notify(i18n::tr("%s isn't here").c_str(), who.c_str());
                if (on) unequipReplaced(item);
                for (const Owned& o : std::vector<Owned>(g_c.items))
                    if (o.item == item && o.worn != on) equip(g_c.inv, o.guid, on);
                util::notify(i18n::tr(on ? "%s: %s is on in the wardrobe; worn the next time %s appears" : "%s: %s is off in the wardrobe; worn the next time %s appears").c_str(),
                             who.c_str(), name.c_str(), who.c_str());
                continue;
            }
            if (!still()) break;
            const bool look = wearlook::lookOn(p);  // a change to that look: their wardrobe stays as it is
            if (on && !look && reload() && !g_giveRefused.count(item) && !ensureOwned(item)) g_giveRefused.insert(item);  // it goes on all the same
            const double asked = util::now();
            const tattoos::Done d = on ? tattoos::wear(p, item, still) : tattoos::remove(p, item, still);
            done += d.ok ? 1 : 0;
            if (which.size() > 1) continue;
            if (!d.ok && metaped::fullAt() >= asked) util::notify(i18n::tr(metaped::kFull).c_str(), who.c_str());
            else if (!d.ok) util::notify(i18n::tr(on ? "%s: %s didn't go on. Try again" : "%s: the game keeps %s on").c_str(), who.c_str(), name.c_str());
            else if (!on) util::notify(i18n::tr("%s took off %s").c_str(), who.c_str(), name.c_str());
            else if (d.off.empty()) util::notify("%s: %s", who.c_str(), name.c_str());
            else util::notify(i18n::tr("%s: %s, in place of %s").c_str(), who.c_str(), name.c_str(), itemName(d.off.front()).c_str());
        }
        if (which.size() > 1 && alive(p)) {
            util::log("wardrobe: %s: %d of %zu tattoos removed%s", who.c_str(), done, which.size(), still() ? "" : ", stopped: someone else now");
            util::notify(i18n::tr("%s: %d of %d tattoos removed").c_str(), who.c_str(), done, int(which.size()));
        }
        reload();
        ui::refresh();
    });
}
void buildTattoosMenu() {
    g_tatMenu = ui::create("Remove Tattoos", "wardrobe_tattoos");
    g_tatAllMenu = ui::create("Remove All Tattoos", "wardrobe_tattoos_all");
    ui::get(g_tatMenu).remember = ui::get(g_tatAllMenu).remember = false;
    ui::get(g_tatAllMenu).noSearch = true;
    static const auto blocked = [](ui::Menu& m) {
        std::string why;
        const Ped p = persPed();
        if (!alive(p)) why = "Jason and Lucia only: play as one of them.";
        else if (metaped::handsOff(p, &why)) {}
        else if (nativeWardrobe::hereBusy()) why = "Close the shop menu first.";
        else if (weatherfix::missionNow() == 1) why = "Tattoos can't be removed during a mission or activity";
        else return false;
        m.info("Remove Tattoos", why, [] { return i18n::tr("unavailable"); }).na();
        return true;
    };
    ui::get(g_tatMenu).rebuild = [](ui::Menu& m) {
        if (blocked(m)) return;
        const std::vector<TattooOn> v = tattoosOn(persPed());
        m.info("Character", "Whose tattoos these are.", [] { return whoLabel(); });
        m.info("Tattoos", v.empty() ? "No tattoos on them now." : "How many they have on. One you remove stays in the wardrobe: put it on again under Hair & Body > Tattoos.",
               [n = v.size()] { return util::fmt("%zu", n); });
        for (const TattooOn& t : v)
            m.action(t.name, util::fmt(i18n::tr("%s. Select to take it off. Item 0x%08X.").c_str(), t.place.c_str(), t.item),
                     [t] { setTattoos({{t.item, t.name}}, false); })
                .val([place = t.place] { return place; });
        if (v.size() > 1) m.link("Remove All Tattoos", g_tatAllMenu, "Every tattoo on this list. Opens a page that asks first.");
    };
    ui::get(g_tatAllMenu).rebuild = [](ui::Menu& m) {
        if (blocked(m)) return;
        m.info("Tattoos", "How many they have on.", [n = tattoosOn(persPed()).size()] { return util::fmt("%zu", n); });
        m.action("Yes, Remove Them All", "Takes every tattoo off, one after the other. They stay in the wardrobe, so each can go on again.", [] {
            std::vector<std::pair<uint32_t, std::string>> all;
            for (const TattooOn& t : tattoosOn(persPed())) all.push_back({t.item, t.name});
            setTattoos(all, false);
        });
    };
}

// UI fiber: layers taken off stay off. A look read (a few pointer reads) each time; every piece is read only when the
// look has changed since the layers were last found off, and a removal only when a layer is really back.
void layersTick(double now) {
    if (g_layersOff.empty() || now < g_layersNext || jobs::busy()) return;
    g_layersNext = now + kKeepEvery;
    const Ped me = game::me();
    if (!alive(me)) return;
    // 0.13.1: not while the lead wears a character's look (Wear Their Look). The layers are of the lead's own body, and the
    // look brings its own body, with those items in it: each put-back brought them back, taking them off made the game
    // dress the lead again and drop the look, and round it went every 3 s until Wear Their Look paused (ViceHook-1.log,
    // 0.12.1: "body layer ... back on, taken off again" after each "put back", then "paused"). They come off again once
    // the look does.
    if (wearlook::active()) { g_layersLook.clear(); return; }
    const uint64_t m = game::modelOf(me);
    if (std::none_of(g_layersOff.begin(), g_layersOff.end(), [m](const LayerOff& o) { return o.model == m; })) return;
    if (metaped::handsOff(me)) return;  // 0.15.5 (#494)
    std::vector<metaped::Component> look;
    if (!metaped::look(me, &look, nullptr)) return;
    if (me == g_layersPed && !g_layersLook.empty() && !metaped::differs(g_layersLook, look)) return;  // nothing has changed
    std::vector<metaped::Worn> w;
    ++g_layersReads;
    if (!metaped::worn(me, &w, nullptr)) return;
    int removed = 0;
    for (const LayerOff& o : g_layersOff) {
        if (o.model != m || std::none_of(w.begin(), w.end(), [&o](const metaped::Worn& x) { return x.item == o.item; })) continue;
        if (now - g_layersWin > 60.0) g_layersWin = now, g_layersCount = 0;
        if (++g_layersCount > kLayersMaxPerMinute) {
            util::log("wardrobe: body layers: the game keeps putting them back, left on");
            util::notify(i18n::tr("Body Layers: the game keeps putting them back, so they're left on").c_str());
            g_layersOff.erase(std::remove_if(g_layersOff.begin(), g_layersOff.end(), [m](const LayerOff& x) { return x.model == m; }), g_layersOff.end());
            saveLayers();
            return ui::refresh();
        }
        std::string why;
        const bool done = metaped::removeItem(me, o.item, &why);
        removed += done;
        util::log("wardrobe: body layer %08X back on, %s", o.item, done ? "taken off again" : why.c_str());
    }
    // the look the layers are off in: a removal changes it, so the next check reads it once more and keeps that one
    g_layersPed = me;
    if (removed) g_layersLook.clear();
    else g_layersLook = look;
}

// Stay Undressed for NPCs, and dropping the state of peds that are gone: UI fiber, a few reads every half second.
// 0.13.1: Wearing Now keeps up with the ped. While one of its two pages is open, what the ped wears is read four times a
// second (a few reads of the game's component list) and the page is built again when it changed: a piece put on or taken
// off from anywhere (the Wardrobe, the game, another menu), a new ped or model, the ped dying or going.
void wearingWatch(double now) {
    static double next = 0;
    static uint64_t last = 0;
    static int lastMenu = -1;
    if (now < next || !ui::isOpen()) return;
    const int cur = ui::currentMenu();
    const bool tattoo = cur == g_tatMenu || cur == g_tatAllMenu;
    if (cur != g_wearingMenu && cur != g_liveWearing && !tattoo) { last = 0; lastMenu = -1; return; }
    next = now + 0.25;
    if (jobs::busy()) return;  // a change is on its way: read it when it has landed
    auto read = [cur, tattoo]() {
        const Ped p = cur == g_wearingMenu ? storyPed() : tattoo ? persPed() : liveTarget();
        uint64_t sig = 1469598103934665603ull;
        auto mix = [&sig](uint64_t v) { sig = (sig ^ v) * 1099511628211ull; };
        mix(p.a); mix(p.b);
        mix(game::exists(p) ? 1 : 0);
        mix(alive(p) ? 1 : 0);
        mix(game::modelOf(p));
        std::vector<metaped::Worn> w;
        if (game::exists(p) && metaped::worn(p, &w, nullptr))
            for (const metaped::Worn& x : w) { mix(x.item); mix(x.cat); mix(uint64_t(x.def)); }
        if (cur == g_wearingMenu)
            for (const Owned& o : g_c.items) if (o.worn) mix(o.item);
        return sig;
    };
    uint64_t sig = read();
    if (lastMenu == cur && last && sig != last) {
        ui::refresh();
        sig = read();  // the page's own reload() may have changed the wardrobe's list: that's the new baseline
    }
    last = sig;
    lastMenu = cur;
}

void liveTick(double now) {
    layersTick(now);
    wearingWatch(now);
    if (now >= g_pedsClean) {
        g_pedsClean = now + 2.0;
        for (auto it = g_peds.begin(); it != g_peds.end();)
            it = !game::exists(it->second.ped) || game::modelOf(it->second.ped) != it->second.model ? g_peds.erase(it) : std::next(it);
        pinsInUse(now);  // kits pinned for pieces no ped Kerosene dressed wears any more are let go
    }
    const Ped me = game::me();
    if (me != g_lastMe) {  // a model change while a wardrobe page is open: show the new ped
        g_lastMe = me;
        g_gPed = Ped{};
        if (ui::isOpen() && g_liveMode == Live::Self) ui::refresh();
    }
    if (jobs::busy()) return;
    for (auto& [h, st] : g_peds) {
        if (!st.keep || now < st.keepNext) continue;
        st.keepNext = now + kKeepEvery;
        if (!alive(st.ped) || metaped::handsOff(st.ped)) { st.keep = false; if (h == pedKey(g_npc)) g_liveKeep = false; continue; }
        std::vector<uint32_t> cats;
        if (!metaped::read(st.ped, &cats, nullptr)) continue;
        const metaped::StripResult r = metaped::plan(cats, false);
        if (r.requested.empty()) continue;
        if (now - st.keepWin > 60.0) st.keepWin = now, st.keepCount = 0;
        if (++st.keepCount > kKeepMaxPerMinute) {
            st.keep = false;
            if (h == pedKey(g_npc)) g_liveKeep = false;
            util::notify(i18n::tr("Stay Undressed off for %s: the game keeps putting them back").c_str(), pedLabel(st.ped).c_str());
            continue;
        }
        std::string why;
        const bool done = metaped::remove(st.ped, r.requested, &why);
        util::log("wardrobe: stay undressed (%s): %zu back [%s], %s", pedLabel(st.ped).c_str(), r.requested.size(), metaped::list(r.requested).c_str(),
                  done ? "taken off" : why.c_str());
    }
}

// Add All to Wardrobe (0.14.2: ReSerendipity's #223). Every catalog piece this character doesn't own, booked into the
// wardrobe through the game's own transaction (wallet::addItems): 25 pieces to a transaction, 600 ms apart, the wardrobe
// read back every 4. VI_GIVE_ITEM_TO_PED_ASYNC, what a piece the character doesn't own used to be asked for with,
// answers "status 5" and drops it (100 pieces over 35 categories, 2026-12-15, the wardrobe never moved); a transaction is
// what the game keeps, since that's how a shop books a purchase. Nothing is worn and nothing is taken off. #223 in game:
// Lucia 140 -> 3,110, Jason 83 -> 2,783. Ported with these changes: the other gender's pieces are left out even with Both
// Genders on (fits() lets them through then); pieces the game never unlocks (kFlagNever, probably cut) are left out; the
// sort through the catalog yields every 100 pieces (each slot search is several game calls, about 6,000 of them: one
// frame froze the game); the run stops if you switch character; and it asks first, since it can't be undone.
// 0.15.5 (#250, maqrashi's #495): it asks on a page of its own (addAllRows; a second press within 5 s was easy to miss) that shows how far it
// is and can stop it, and it adds one kind of clothing as well, asked for on that kind's page.
// And it stops before the game's room for owned clothing is used up (wallet::clothingRoom): 5,700 pieces for both leads together,
// and both with everything come to about 5,900. The game drops what goes over that without a word.
constexpr int kKeepFree = 100;      // left for what the game and its shops give
int g_ownedAll = 0;  // both leads' together as last counted, with what was booked since (0: not known)
bool g_adding = false, g_addStop = false;
int g_addDone = 0, g_addTotal = 0;  // pieces the game took, and to add
int g_addMenu = -1, g_addCat = -1;  // its page, and what the page adds: one of kCats, -1 the whole catalog
std::string g_addLast;              // how the last run ended
void addAllToWardrobe(int cat) {
    const Ped ped = storyPed();
    if (!game::exists(ped)) return util::notify("Add All: no story character");
    if (g_adding) return util::notify("Add All: already adding (Stop Adding stops it)");
    if (std::string gone; failsafe::inventoryGone(&gone)) return util::notify("%s", util::fmt(i18n::tr("Add All: %s").c_str(), i18n::tr(gone).c_str()).c_str());  // 0.15.5 (#454)
    g_addStop = false;
    g_addDone = g_addTotal = 0;
    g_addLast.clear();
    const std::string who = whoLabel();
    const bool male = whoMale() == 1;
    g_adding = jobs::post("Add All", [who, ped, male, cat] {
        auto ended = [](const std::string& how) {  // on screen, and on the page until the next run
            g_adding = false;
            g_addLast = how;
            util::notify("%s", how.c_str());
            ui::refresh();
        };
        reload();
        if (!g_cOk) return ended(i18n::tr("Add All: the wardrobe isn't readable"));
        std::vector<uint32_t> todo;
        int noRoom = 0;  // catalog pieces the wardrobe offers no room for (hairstyles, hair colours, facial hair, brows)
        for (int i = 0; i < kItemCount; ++i) {
            if (i % 100 == 99) {
                WAIT(0);  // 0.14.2: a frame back to the game between 100 slot searches
                if (storyPed() != ped) return ended(i18n::tr("Add All: stopped, the character changed"));
            }
            const CatItem& it = kItems[i];
            if (cat >= 0 && (kCats[it.cat].group != kCats[cat].group || strcmp(kCats[it.cat].name, kCats[cat].name) != 0)) continue;
            if (isBody(it.id) || (it.flags & kFlagNever) || !genderFits(it, male, g_storyKey) || owned(it.id)) continue;
            // A piece only sticks from a slot the wardrobe container offers with room in it (wardrobeRoom; in game
            // 2026-12-16 without: Lucia 179 = 101 hairstyles + 78 hair colours; Jason 295 = 130 + 78 + facial hair/brow
            // slots + 1). -1: no slot search on this build (the simulator), so the piece is left to addItems, which
            // reports the build.
            if (wardrobeRoom(ped, it.id) == 0) {
                ++noRoom;
                continue;
            }
            todo.push_back(it.id);
        }
        std::sort(todo.begin(), todo.end());  // the theme groups list a piece twice: one change each, not two
        todo.erase(std::unique(todo.begin(), todo.end()), todo.end());
        if (todo.empty()) {
            if (noRoom) {
                util::log("addall: nothing to add: every piece the wardrobe holds is owned (%d more the wardrobe has no room for)", noRoom);
                return ended(util::fmt(i18n::tr("Add All: nothing to add, the wardrobe holds every piece it has room for (%d hairstyles, "
                                                "hair colours or facial hair)").c_str(), noRoom));
            }
            return ended(i18n::tr("Add All: nothing to add, every listed piece is owned"));
        }
        int used0 = 0, most = 0;
        if (!wallet::clothingRoom(&used0, &most)) return ended(i18n::tr("Add All: how much room the game has for clothes can't be read, so nothing is added"));
        auto fits = [&] {  // how many more; a transaction can take a moment to show in the game's own count
            int used = 0;
            return wallet::clothingRoom(&used, &most) ? most - kKeepFree - std::max(used, used0 + g_addDone) : 0;
        };
        const int start = int(g_c.items.size());
        g_addTotal = int(todo.size());
        util::log("addall: %zu pieces to add for %s (%s; wardrobe %d now, %d without wardrobe room skipped; the game holds %d of %d owned pieces)", todo.size(), who.c_str(),
                  cat < 0 ? "the whole catalog" : kCats[cat].name, start, noRoom, used0, most);
        std::string rep = "# Aerosine add all: " + who + ", " + util::fmt("%d", int(todo.size())) +
                          " catalog pieces, through the game's own transaction\n# result\tkept\tno slot\n";
        int failed = 0;
        size_t batches = 0;
        // 600 ms between commits, the wardrobe read back every 4, a progress notice every 10 (250 pieces). 250 ms
        // between commits with a read-back each crashed the game twice in a row (2026-12-16, as Jason: once after 30
        // commits, once after 15, unhandled breakpoint in the game's own thread, larp-image+0x375702F); at this pace
        // all 108 commits ran through, 83 -> 2,783 pieces.
        const size_t kBatch = 25;
        size_t at = 0;
        bool full = false;
        const char* early = nullptr;  // why it ended, when there's no count to give
        for (int n = 0; at < todo.size() && !g_addStop && storyPed() == ped; at += size_t(n)) {
            n = std::min(int(std::min(kBatch, todo.size() - at)), fits());
            if (n <= 0) { full = true; break; }
            int kept = 0, refused = 0;
            const int r = wallet::addItems(ped, todo.data() + at, n, &kept, &refused);
            if (r != 0) ++failed;
            ++batches;
            rep += util::fmt("%d\t%d\t%d\n", r, kept, refused);
            util::log("addall: %zu / %zu: transaction %d, %d kept, %d without a slot", at + size_t(n), todo.size(), r,
                      kept, refused);
            if (r < 0) {  // no transaction code on this build: every batch would fail the same way
                early = "Add All: the game's transaction code isn't available on this build (ViceHook.log)";
                break;
            }
            if (r == 0) g_addDone += kept;
            WAIT(600);
            if (int used = 0, room = 0; wallet::clothingRoom(&used, &room)) g_ownedAll = std::max(g_ownedAll, used);  // for the warning about missing room (tick)
            if (batches % 4 == 0) reload();
            if (batches % 10 == 0) util::notify("Add All: %zu / %zu", at + size_t(n), todo.size());
        }
        if (storyPed() != ped) early = "Add All: stopped, the character changed";  // in the last wait too: the next wardrobe is the other one's
        reload();
        const int end = int(g_c.items.size());
        if (early) rep += util::fmt("# %s\n", early);
        else rep += util::fmt("# done: wardrobe %d -> %d (%+d), %d batches failed\n", start, end, end - start, failed);
        if (full) rep += util::fmt("# stopped: the game has room for %d owned pieces, both characters' together\n", most);
        util::writeFile(util::dataDir() + L"addall.txt", rep);
        if (early) return ended(i18n::tr(early));
        util::log("addall: done: wardrobe %d -> %d, %d batches failed", start, end, failed);
        std::string how = util::fmt(i18n::tr(at < todo.size() ? "Add All: stopped, wardrobe %d -> %d (%+d)"
                                                              : "Add All: wardrobe %d -> %d (%+d)").c_str(), start, end, end - start);
        if (full) {
            util::log("addall: stopped at %d of %d owned pieces, both characters' together", most - kKeepFree - fits(), most);
            how += ". " + util::fmt(i18n::tr("The game has room for %d owned pieces of clothing, Jason's and Lucia's together, and it's nearly full: what goes over that is lost").c_str(), most);
        }
        if (failed) how += ". " + util::fmt(i18n::tr("The game didn't take %d of %d transactions (addall.txt)").c_str(), failed, int(batches));
        ended(how);
    });
    ui::refresh();
}
// Its page. Status is the first row, so Enter pressed twice on the way in adds nothing.
void addAllRows(ui::Menu& m) {
    const int cat = g_addCat;
    m.title = cat < 0 ? "Add All to Wardrobe" : util::fmt(i18n::tr("Add All: %s").c_str(), catTitle(cat, whoMale() == 1).c_str());
    m.info("Status", g_addLast.empty() ? "How many pieces are in so far, and how the last run ended." : g_addLast,
           [] { return g_adding ? util::fmt("%d / %d", g_addDone, g_addTotal) : std::string("-"); });
    m.info("Room", "The clothes Jason and Lucia own together, and how many the game has room for. What goes over that is lost, so Add All stops just before it.", [] {
        int used = 0, most = 0;
        return wallet::clothingRoom(&used, &most) ? util::fmt("%d / %d", used, most) : std::string("-");
    });
    m.action("Yes, Add Them Now", "Every piece the character doesn't own yet goes into their wardrobe, without a price. It can't "
             "be undone: save first. The whole catalog takes about a minute. Nothing is put on and nothing is taken off.",
             [cat] { addAllToWardrobe(cat); })
        .exp();
    m.action("Stop Adding", "Stops after the 25 pieces on their way. What's in the wardrobe by then stays there.", [] {
        if (!g_adding) return util::notify("Add All: nothing is being added");
        g_addStop = true;
    });
}
constexpr int kAddWait = 600;  // ms after a commit
// The game's wardrobe screen doesn't list what's owned: each shelf walks a fixed list of items in the loaded shop catalog
// (catalog_shop_sp) and shows the owned ones. game+0xABB8E50 -> the catalog: +0x10 menus (0x28 bytes, sorted by id: +0 id,
// +8 nodes, +0x10 count), +0x18 count; a node: +0 key, +0x18 / +0x20 its nodes, +0x28 / +0x30 its items (0x18 bytes, key first),
// read off the engine's own lookup (game+0x3E9BF10).
constexpr uint32_t kShelfBuild = 1794606036;
constexpr uintptr_t kShopCatalog = 0xABB8E50;
constexpr uint32_t kWardrobeMenuJason = 0x584369CB, kWardrobeMenuLucia = 0xD1F7F979;
#ifdef _MSC_VER
bool memGet(uintptr_t at, void* to, size_t n) { return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), to, n, nullptr) != 0; }
void* kept16(size_t size) { return _aligned_malloc(size, 16); }  // for the game to read: never freed
bool memPut(uintptr_t at, const void* from, size_t n) { return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), from, n, nullptr) != 0; }
#else  // the simulator has no game memory
bool memGet(uintptr_t, void*, size_t) { return false; }
void* kept16(size_t) { return nullptr; }
bool memPut(uintptr_t, const void*, size_t) { return false; }
#endif
template <typename T> bool shelfRead(uintptr_t at, T& v) { return at && memGet(at, &v, sizeof v); }
struct Shelf { uintptr_t node; std::vector<std::array<uint32_t, 6>> items; };
bool shelfWalk(uintptr_t node, int depth, std::vector<Shelf>& out) {
    uintptr_t kids = 0, items = 0;
    uint16_t nk = 0, ni = 0;
    if (depth > 8 || !shelfRead(node + 0x18, kids) || !shelfRead(node + 0x20, nk) || !shelfRead(node + 0x28, items) ||
        !shelfRead(node + 0x30, ni) || nk > 512 || ni > kMostOwned) return false;
    if (ni) {
        Shelf s{node, std::vector<std::array<uint32_t, 6>>(ni)};
        if (!memGet(items, s.items.data(), ni * size_t(24))) return false;
        out.push_back(std::move(s));
    }
    for (int i = 0; i < nk; ++i) {
        uintptr_t kid = 0;
        if (!shelfRead(kids + 8ull * i, kid) || !shelfWalk(kid, depth + 1, out)) return false;
    }
    return true;
}
bool storeShelves(uint32_t store, std::vector<Shelf>& out) {
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    uintptr_t cat = 0, menus = 0;
    uint16_t n = 0;
    if (!image || getGameVersion() != kShelfBuild || !shelfRead(image + kShopCatalog, cat) || !shelfRead(cat + 0x10, menus) ||
        !shelfRead(cat + 0x18, n) || n > 256) return false;
    for (int i = 0; i < n; ++i) {
        const uintptr_t menu = menus + 0x28ull * i;
        uint32_t id = 0;
        uintptr_t nodes = 0;
        uint16_t count = 0;
        if (!shelfRead(menu, id)) return false;
        if (id != store) continue;
        if (!shelfRead(menu + 8, nodes) || !shelfRead(menu + 0x10, count) || count > 256) return false;
        for (int k = 0; k < count; ++k) {
            uintptr_t node = 0;
            if (!shelfRead(nodes + 8ull * k, node) || !shelfWalk(node, 0, out)) return false;
        }
        return !out.empty();
    }
    return false;
}
// The screen leaves out what the game calls hidden or locked, owned or not: the pieces it never unlocks (cut helmets...). While they're
// owned, the two natives that say so answer yes for them (their handlers' first bytes checked by nhook, put back on unload).
struct UnlockCtx { uint64_t* args; uint64_t* out; };
std::vector<uint32_t> g_openPieces;  // sorted, set before the hooks go in
// The shop pieces the lead doesn't own, sorted. They count as owned in our wardrobe only: a real shop has to go on selling them.
std::vector<uint32_t> g_shopPieces;
bool g_shopOn = false;
bool g_wearOn = true;  // not while the screen fills: a small shelf asks as if a piece was put on
bool shopPiece(uint32_t id) { return g_shopOn && std::binary_search(g_shopPieces.begin(), g_shopPieces.end(), id); }
// A passer-by's piece the wardrobe holds. Not a style (tattoo, hair, nails...): the shop menus would take it for one of yours already.
bool npcWear(uint32_t id) { const npcClothes::Piece* c = npcClothes::find(id); return c && !c->style; }
void (*g_isUnlocked)(void*) = nullptr;
void (*g_isVisible)(void*) = nullptr;
void unlockAnswer(void* p, void (*original)(void*)) {
    auto* c = static_cast<UnlockCtx*>(p);
    const uint32_t id = uint32_t(c->args[0]);
    original(p);
    if (!(c->out[0] & 0xFF) && (std::binary_search(g_openPieces.begin(), g_openPieces.end(), id) || shopPiece(id) || npcClothes::has(id))) c->out[0] = 1;
}
void isUnlockedStub(void* p) { unlockAnswer(p, g_isUnlocked); }
void isVisibleStub(void* p) { unlockAnswer(p, g_isVisible); }
// A passer-by's piece has no texts of its own: the screen gets its twin's (ITEMDATABASE's UI data: item, out, ...), with the name and the
// colour word that fit the piece put in. out + 16 holds a script array made for this call: its length at +8, the entry size at +16, the
// entries from +0x28, each {text key, label}.
constexpr uint32_t kLabelColour = 0x73186832, kLabelName = 0x1E32A1BB, kLabelNameToo = 0x00DCA6E6;
void (*g_uiData)(void*) = nullptr;
void uiDataStub(void* p) {
    auto* c = static_cast<UnlockCtx*>(p);
    if (modshopExtras::texts(p, g_uiData)) return;
    const uint64_t asked = c->args[0];
    const npcClothes::Piece* piece = npcClothes::find(uint32_t(asked));
    if (!piece) return g_uiData(p);
    const uint64_t out = c->args[1];
    c->args[0] = piece->twin;
    g_uiData(p);
    c->args[0] = asked;
    if (!(c->out[0] & 0xFF) || !out) return;
    auto* labels = *reinterpret_cast<uint8_t**>(out + 16);
    if (!labels) return;
    const uint32_t n = *reinterpret_cast<uint32_t*>(labels + 8), size = *reinterpret_cast<uint32_t*>(labels + 16);
    if (n > 16 || size < 8 || size > 64) return;  // not the array this knows
    for (uint32_t i = 0; i < n; ++i) {
        auto* e = reinterpret_cast<uint32_t*>(labels + 0x28 + i * size);
        if (e[1] == kLabelColour && piece->colourText) e[0] = piece->colourText;
        if ((e[1] == kLabelName || e[1] == kLabelNameToo) && piece->nameText) e[0] = piece->nameText;
    }
}
// The inventory has room for about 5,600 pieces, not for the thousands passers-by wear. The screen asks for the GUID of every piece of a
// shelf (inventory, wardrobe GUID, item, slot, out): one that isn't booked gets a stand-in GUID that carries the item, and reading that
// gives the record of an owned piece that isn't worn. It's booked when it's put on; from then on the stand-in, which the open
// shelf keeps, leads to the real piece.
constexpr uint64_t kStandIn = 0x4B45524F00000000ull, kStandInHi = 0x4E50434B00000000ull;
bool g_npcOn = false;
int bookPieces(const Ped& ped, std::vector<uint32_t> ids, int* kept, int* refused);  // below
Ped g_npcFor{};  // the player as of this frame: natives can't be called from inside a game script's own call
void (*g_guidFromItem)(void*) = nullptr;
void (*g_getItem)(void*) = nullptr;
void (*g_equipItem)(void*) = nullptr;
alignas(16) uint64_t g_npcParent[2] = {};  // the wardrobe the shelf was filled from
uint32_t standIn(const uint64_t* g) { return g && (g[0] & 0xFFFFFFFF00000000ull) == kStandIn && (g[1] & 0xFFFFFFFF00000000ull) == kStandInHi ? uint32_t(g[0]) : 0; }
// Whether this question means "wear it". A tile that comes into focus is asked for twice in a row; when wear is pressed on it, it's asked
// for again, alone and later. A shelf being filled asks for many pieces at once and never counts.
// A mask isn't put on, it's chosen for the weapon wheel, and asked for differently: once in focus, four times in a row when it's chosen
// (a shelf being filled asks twice in a row at most). In between, about once a second, the game asks for something that's no piece of the
// shelf at all: that one isn't counted, or a press right after it went unnoticed and the piece stayed off.
constexpr uint32_t kMaskSlot = 0x31EF8D0C;
bool wearAsked(uint32_t id, uint32_t slot) {
    static uint32_t last = 0, lastSlot = 0, focus = 0, row = 0;
    static double lastAt = 0, focusAt = 0;
    if (slot != lastSlot && !shopPiece(id) && !npcWear(id)) return false;
    lastSlot = slot;
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    row = id == last && t - lastAt < 0.03 ? row + 1 : 1;
    const bool wear = slot == kMaskSlot ? row == 3 : id == focus && t - lastAt > 0.03 && t - focusAt > 0.03;
    if (id == last && t - lastAt < 0.03) {
        focus = id;
        focusAt = t;
    }
    last = id;
    lastAt = t;
    return wear;
}
void guidFromItemStub(void* p) {
    auto* c = static_cast<UnlockCtx*>(p);
    const uint64_t* parent = reinterpret_cast<const uint64_t*>(c->args[1]);
    const uint32_t id = uint32_t(c->args[2]), slot = uint32_t(c->args[3]);
    uint64_t* to = reinterpret_cast<uint64_t*>(c->args[4]);
    const bool wear = wearAsked(id, slot) && g_wearOn;
    g_guidFromItem(p);
    if ((c->out[0] & 0xFF) || !parent || !to || !(shopPiece(id) || npcWear(id))) return;
    if (wear) {  // it's his or hers from now on
        int kept = 0, refused = 0;
        const int res = bookPieces(g_npcFor, {id}, &kept, &refused);
        g_guidFromItem(p);
        const bool there = (c->out[0] & 0xFF) != 0;
        util::log("clothes: %08X put on: booked %d (%d kept, %d without a slot), %s", id, res, kept, refused, there ? "owned" : "owned from the next frame on");
        if (there) return;
    }
    g_npcParent[0] = parent[0];
    g_npcParent[1] = parent[1];
    to[0] = kStandIn | id;
    to[1] = kStandInHi | slot;
    c->out[0] = 1;
}
// The real GUID behind a stand-in; false: not booked (yet).
bool realGuid(uint64_t inv, const uint64_t* g, uint64_t* real) {
    alignas(16) uint64_t parent[4] = {g_npcParent[0], g_npcParent[1], 0, 0};
    alignas(16) uint64_t got[4] = {};
    uint64_t args[8] = {inv, reinterpret_cast<uint64_t>(parent), uint32_t(g[0]), uint32_t(g[1]), reinterpret_cast<uint64_t>(got)};
    uint64_t out[4] = {};
    struct { uint64_t* args; uint64_t* out; int32_t count; } ctx{args, out, 5};
    g_guidFromItem(&ctx);
    real[0] = got[0];
    real[1] = got[1];
    return (out[0] & 0xFF) != 0;
}
void getItemStub(void* p) {
    auto* c = static_cast<UnlockCtx*>(p);
    const uint64_t asked = c->args[1];
    const uint64_t* g = reinterpret_cast<const uint64_t*>(asked);
    const uint32_t id = standIn(g);
    if (!id) return g_getItem(p);
    alignas(16) uint64_t real[4] = {};
    if (realGuid(c->args[0], g, real)) {
        c->args[1] = reinterpret_cast<uint64_t>(real);
        g_getItem(p);
        c->args[1] = asked;
        return;
    }
    uint8_t* o = reinterpret_cast<uint8_t*>(c->args[2]);
    const uint32_t slot = uint32_t(g[1]), one = 1, none = 0;
    uint64_t self[2] = {g[0], g[1]};
    if (o) {
        memcpy(o, self, 16);
        memcpy(o + 0x10, &id, 4);
        memcpy(o + 0x14, g_npcParent, 16);
        memcpy(o + 0x24, &slot, 4);
        memcpy(o + 0x28, &none, 4);
        memcpy(o + 0x30, &one, 4);
        memcpy(o + 0x38, &none, 4);
    }
    c->out[0] = o != nullptr;
}
void equipItemStub(void* p) {
    auto* c = static_cast<UnlockCtx*>(p);
    const uint64_t asked = c->args[1];
    alignas(16) uint64_t real[4] = {};
    const uint64_t* g = reinterpret_cast<const uint64_t*>(asked);
    if (standIn(g) && realGuid(c->args[0], g, real)) c->args[1] = reinterpret_cast<uint64_t>(real);
    g_equipItem(p);
    c->args[1] = asked;
}
// Many passers-by's pieces have no expanded hashes in the game's data. Every mask, hat and pair of glasses in the shops does, and the game's
// scripts count the list without asking whether there is one: your partner putting on a chosen mask without any crashed the game. Such a
// piece answers with its twin's.
void (*g_kitTags)(void*) = nullptr;
void kitTagsStub(void* p) {
    auto* c = static_cast<UnlockCtx*>(p);
    const uint64_t asked = c->args[1];
    g_kitTags(p);
    if (c->out[0]) return;
    const npcClothes::Piece* piece = npcClothes::find(uint32_t(asked));
    if (!piece || piece->style) return;
    c->args[1] = piece->twin;
    g_kitTags(p);
    c->args[1] = asked;
}
void npcTags() {  // from the start on: an owned piece is put on without the wardrobe too
    static bool s_done = false;
    if (s_done || !npcClothes::ready()) return;
    s_done = true;
    if (!nhook::attach(0x3E856A0, kitTagsStub, &g_kitTags)) util::log("clothes: the passers-by's pieces without expanded hashes stay without");
}
// The passers-by's pieces have names and count as unlocked, in every shop menu.
bool npcAnswers() {
    static bool s_on = false;
    if (s_on || !npcClothes::ready()) return s_on;
    const bool n = nhook::attach(0x3E8CF70, uiDataStub, &g_uiData), a = npcClothes::forSale();
    if (!n || !a) util::log("npc styles: names %d, for sale %d", n, a);
    return s_on = n && a;
}
// A piece of the shops the wardrobe has a slot for (not these: parachute bags, two outfits).
bool bookable(uint32_t id) { return catalog(id) && id != 0x4E50A4A8 && id != 0x84E508BA && id != 0x916416E4 && id != 0xE3C07CEB; }
// 0.15.5: past the room the game has for owned clothing, both leads' together, pieces vanish without a word: none is booked then.
// How many both own; -1: neither can be read. guess: one couldn't be (early in the story), and is taken to own about all there is.
int ownedByBoth(const Ped& ped, bool* guess, int* passersBy = nullptr) {
    constexpr int kAllOfOne = 3100;  // Add All: Lucia 3,110, Jason 2,783
    int all = 0, unread = 0;
    for (const int w : {1, 0}) {
        Contents c;
        std::string why;
        if (!load(ped, &c, &why, w) || c.male != w) { ++unread; continue; }
        all += int(c.items.size());
        if (passersBy) for (const Owned& o : c.items) *passersBy += npcClothes::has(o.item) ? 1 : 0;
    }
    *guess = unread == 1;
    return unread == 2 ? -1 : all + unread * kAllOfOne;
}
int g_roomLeft = 0;
bool g_roomShort = false;  // one wasn't booked for that: said in tick()
void roomLook(const Ped& ped) {
    bool guess = false;
    const int all = ownedByBoth(ped, &guess);
    g_roomLeft = clothingRoom::left(all);
    g_ownedAll = guess || all < 0 ? 0 : all;
    util::log("clothes: both leads own %d pieces%s, the game has room for %u: %d more fit", all, guess ? " (one of them guessed)" : "", clothingRoom::size(), g_roomLeft);
}
int bookPieces(const Ped& ped, std::vector<uint32_t> ids, int* kept, int* refused) {  // as many as fit
    *kept = *refused = 0;
    // the game's own count too, as Add All reads it: what came in since roomLook (the game's shops, an addon) takes room as well
    if (int used = 0, most = 0; wallet::clothingRoom(&used, &most)) g_roomLeft = (std::min)(g_roomLeft, most - used - kKeepFree);
    if (int(ids.size()) > g_roomLeft) ids.resize(size_t((std::max)(g_roomLeft, 0))), g_roomShort = true;
    if (ids.empty()) return 0;
    const int r = wallet::addItems(ped, ids.data(), int(ids.size()), kept, refused, true);
    g_roomLeft -= *kept;
    if (g_ownedAll) g_ownedAll += *kept;
    return r;
}
// The screen leaves out a shelf, and a whole tab, nothing is owned of: one piece of each such shelf is booked, all in one go, so
// they're all there. Once per lead and save.
void openShelves(const Ped& ped, bool male) {
    std::vector<Shelf> shelves;
    if (!storeShelves(male ? kWardrobeMenuJason : kWardrobeMenuLucia, shelves)) return;
    std::set<uint32_t> first;
    for (const Shelf& s : shelves) {
        uint32_t pick = 0;
        for (const auto& e : s.items) {
            if (owned(e[0]) || first.count(e[0])) { pick = 0; break; }
            if (!pick && bookable(e[0])) pick = e[0];
        }
        if (pick) first.insert(pick);
    }
    if (first.empty()) return;
    const std::vector<uint32_t> ids(first.begin(), first.end());
    int kept = 0, refused = 0;
    const int r = bookPieces(ped, ids, &kept, &refused);
    WAIT(kAddWait);
    reload();
    util::log("clothes: %zu empty shelves of %zu got a piece: transaction %d, %d kept, %d without a slot", ids.size(), shelves.size(), r, kept, refused);
}
void openOwned(const std::set<uint32_t>& clothes) {
    const bool n = !npcClothes::ready() || nhook::attach(0x3E8CF70, uiDataStub, &g_uiData);
    g_npcOn = nhook::attach(0x3E8A4B0, getItemStub, &g_getItem) && nhook::attach(0x3E89DC0, equipItemStub, &g_equipItem) &&
              nhook::attach(0x3E8A200, guidFromItemStub, &g_guidFromItem);
    if (!n || !g_npcOn) util::log("clothes: the pieces that aren't booked: names %d, on the shelves %d", n, g_npcOn);
    std::vector<uint32_t> shop;
    for (const uint32_t id : clothes)
        if (bookable(id) && !owned(id)) shop.push_back(id);
    g_shopPieces.swap(shop);  // from a set: sorted
    util::log("clothes: %zu shop pieces to be booked when they're put on", g_shopPieces.size());
    std::vector<uint32_t> shut;
    int hidden = 0, locked = 0;
    for (const uint32_t id : clothes) {
        if (!catalog(id) || !owned(id)) continue;
        const bool v = UNLOCK::UNLOCK_IS_VISIBLE(id, 0) != 0, u = UNLOCK::UNLOCK_IS_UNLOCKED(id, 0) != 0;
        hidden += !v;
        locked += !u;
        if (!v || !u) shut.push_back(id);
    }
    util::log("clothes: %d owned pieces hidden, %d locked for the game", hidden, locked);
    if (shut.empty() && g_shopPieces.empty() && !npcClothes::ready()) return;
    std::vector<uint32_t> all = g_openPieces;
    all.insert(all.end(), shut.begin(), shut.end());
    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());
    g_openPieces.swap(all);
    const bool a = nhook::attach(0x44CB870, isUnlockedStub, &g_isUnlocked), b = nhook::attach(0x44CB930, isVisibleStub, &g_isVisible);
    if (!a || !b) util::log("clothes: the unlock answers couldn't be changed (%d %d): those pieces stay hidden", a, b);
}
// Every piece of clothing for this lead: what the wardrobe screen lists and the clothing no shelf has (helmets, body armour, cut
// pieces), which is put on the shelf with its namesakes, else on the one with the most of its kind. The game's memory only, until
// it's closed. Empty: the catalog couldn't be read.
std::set<uint32_t> stockShelves(bool male) {
    std::vector<Shelf> shelves;
    std::set<uint32_t> all;
    if (!storeShelves(male ? kWardrobeMenuJason : kWardrobeMenuLucia, shelves)) return util::log("clothes: the game's shop catalog isn't readable"), all;
    std::map<std::string, size_t> kindShelf;
    std::map<std::string, int> kindMost;
    std::map<std::pair<uint16_t, uint16_t>, size_t> nameShelf;
    for (size_t s = 0; s < shelves.size(); ++s) {
        std::map<std::string, int> kinds;
        for (const auto& e : shelves[s].items) {
            all.insert(e[0]);
            if (const CatItem* c = catalog(e[0])) {
                ++kinds[kCats[c->cat].name];
                nameShelf.emplace(std::make_pair(c->cat, c->name), s);
            }
        }
        for (const auto& [k, n] : kinds)
            if (n > kindMost[k]) kindMost[k] = n, kindShelf[k] = s;
    }
    const size_t listed = all.size();
    // kinds without a shelf of their own: a short one, so they're found (military headwear, gilets, Lucia's short jacket shelf, rings)
    static const struct { const char* kind; uint32_t shelf; } kPlace[] = {{"Helmets", 0xE1D25163}, {"Body Armor", 0x88600F15}, {"Body Armor", 0xDC7148AC},
                                                                          {"Bags", 0x88600F15}, {"Bags", 0xDC7148AC}, {"Gloves", 0x782BEA8C}};
    for (const auto& p : kPlace)
        for (size_t s = 0; s < shelves.size() && !kindShelf.count(p.kind); ++s) {
            uint32_t key = 0;
            if (shelfRead(shelves[s].node, key) && key == p.shelf) kindShelf[p.kind] = s;
        }
    std::map<size_t, std::vector<uint32_t>> add;
    for (int i = 0; i < kItemCount; ++i) {
        const CatItem& it = kItems[i];
        const std::string kind = kCats[it.cat].name;
        if (kCats[it.cat].group != 0 || kind == "Other" || isBody(it.id) || !genderFits(it, male, g_storyKey) || all.count(it.id)) continue;
        const auto byName = nameShelf.find({it.cat, it.name});
        const auto byKind = kindShelf.find(kind);
        if (byName == nameShelf.end() && byKind == kindShelf.end()) continue;
        add[byName != nameShelf.end() ? byName->second : byKind->second].push_back(it.id);
        all.insert(it.id);
    }
    // a passer-by's piece goes on the shelves its twin is on, after the game's own
    std::unordered_map<uint32_t, std::vector<std::pair<size_t, size_t>>> twins;
    for (size_t s = 0; s < shelves.size(); ++s)
        for (size_t i = 0; i < shelves[s].items.size(); ++i) twins[shelves[s].items[i][0]].push_back({s, i});
    std::map<size_t, std::vector<std::array<uint32_t, 6>>> npc;
    for (const npcClothes::Piece& p : npcClothes::pieces()) {
        if ((p.lead == 1) != male || all.count(p.item)) continue;
        const auto t = twins.find(p.twin);
        if (t == twins.end()) continue;
        auto e = shelves[t->second[0].first].items[t->second[0].second];
        e[0] = p.item;
        npc[t->second[0].first].push_back(e);
        all.insert(p.item);
        add[t->second[0].first];
    }
    size_t put = 0;
    for (const auto& [s, ids] : add) {
        auto list = shelves[s].items;
        for (const uint32_t id : ids) {
            auto e = list.front();
            e[0] = id;
            list.push_back(e);
        }
        const auto n4 = npc.find(s);
        const size_t extraCount = n4 == npc.end() ? 0 : n4->second.size();
        if (extraCount) list.insert(list.end(), n4->second.begin(), n4->second.end());
        void* own = kept16(list.size() * 24);  // never freed: the game reads it as long as it runs
        if (!own) break;
        memcpy(own, list.data(), list.size() * 24);
        const uint16_t n[2] = {uint16_t(list.size()), uint16_t(list.size())};
        const uintptr_t node = shelves[s].node;  // the longer list first, then its length
        if (memPut(node + 0x28, &own, sizeof own) &&
            memPut(node + 0x30, n, sizeof n)) put += ids.size() + extraCount;
    }
    util::log("clothes: %zu shelves with %zu pieces, %zu more put on %zu of them", shelves.size(), listed, put, add.size());
    return all;
}
}  // namespace
bool uiTexts() { return nhook::attach(0x3E8CF70, uiDataStub, &g_uiData); }

// The styles only passers-by have, in a shop's menu (barber, nail salon, tattoo parlour), each after the goods of the shelf its twin is on.
int stockStore(uint32_t store, bool male) {
    std::vector<Shelf> shelves;
    if (!npcAnswers() || !storeShelves(store, shelves)) return 0;
    std::set<uint32_t> listed;
    std::unordered_map<uint32_t, std::pair<size_t, size_t>> twins;  // on the longest of its shelves: a small one is a tile's own variants
    for (size_t s = 0; s < shelves.size(); ++s)
        for (size_t i = 0; i < shelves[s].items.size(); ++i) {
            const uint32_t id = shelves[s].items[i][0];
            listed.insert(id);
            const auto [at, fresh] = twins.try_emplace(id, s, i);
            if (!fresh && shelves[at->second.first].items.size() < shelves[s].items.size()) at->second = {s, i};
        }
    std::map<size_t, std::vector<std::array<uint32_t, 6>>> add;
    for (const npcClothes::Piece& p : npcClothes::pieces()) {
        if ((p.lead == 1) != male || listed.count(p.item)) continue;
        const auto t = twins.find(p.twin);
        if (t == twins.end()) continue;
        auto e = shelves[t->second.first].items[t->second.second];
        e[0] = p.item;
        add[t->second.first].push_back(e);
    }
    int put = 0;
    for (const auto& [s, more] : add) {
        auto list = shelves[s].items;
        list.insert(list.end(), more.begin(), more.end());
        void* own = kept16(list.size() * 24);  // never freed: the game reads it as long as it runs
        if (!own) break;
        memcpy(own, list.data(), list.size() * 24);
        const uint16_t n[2] = {uint16_t(list.size()), uint16_t(list.size())};
        const uintptr_t node = shelves[s].node;  // the longer list first, then its length
        if (memPut(node + 0x28, &own, sizeof own) &&
            memPut(node + 0x30, n, sizeof n)) put += int(more.size());
        util::log("npc styles: shelf %zu: %zu + %zu", s, shelves[s].items.size(), more.size());
    }
    return put;
}

// What the lead has on belongs to them: looked at every second while the wardrobe is open (an outfit puts on several pieces at once and
// only some of them ask first; it may be saved before anything else is put on), and once more when it's closed.
void keepWorn(bool closed) {
    const int keep = g_who;
    if (const int lead = game::lead(); lead >= 0) g_who = lead == 1 ? 1 : 2;  // (the Character row may name the other one)
    struct Back { int who; ~Back() { g_who = who; } } back{keep};
    const Ped ped = storyPed();
    std::vector<metaped::Worn> on;
    std::string why;
    reload();
    if (!game::exists(ped) || ped != game::me() || !g_cOk || !metaped::worn(ped, &on, &why)) return closed ? util::log("clothes: what's worn wasn't checked: %s", why.c_str()) : void();
    std::vector<uint32_t> ids;
    int theirs = 0;
    for (const auto& w : on) {
        if (tattoos::bodyArt(w.cat) && tattooItem(w.item)) continue;  // 0.15.5: no clothes; booked, its tile would say applied for good
        if (owned(w.item)) ++theirs;
        else if (bookable(w.item) || npcClothes::has(w.item)) ids.push_back(w.item);
    }
    if (ids.empty() && !closed) return;
    std::string l;
    for (const uint32_t id : ids) l += util::fmt(" %08X", id);
    int kept = 0, refused = 0;
    const int r = bookPieces(ped, ids, &kept, &refused);
    util::log("clothes: worn: %d owned, %zu not yet:%s (transaction %d, %d kept, %d without a slot)", theirs, ids.size(), l.c_str(), r, kept, refused);
}
// Every second: not while another job runs (Add All takes minutes), or they pile up behind it until the queue is full.
void wardrobeOpen() { if (g_shopOn && !jobs::busy()) jobs::post("Clothes Anywhere", [] { keepWorn(false); }); }
void wardrobeFilling(bool filling) { g_wearOn = !filling; }
void shopWardrobe(bool open) {
    if (g_shopOn == open) return;
    g_shopOn = open;
    util::log("clothes: the shop's pieces are %s", open ? "in the wardrobe" : "the shop's again");
    if (!open) jobs::post("Clothes Anywhere", [] { keepWorn(true); });
}
// Clothes Anywhere: every piece of the game in the game's own wardrobe screen where you stand. What
// the lead doesn't own yet is booked when it's put on, as a shop books a purchase, without a price; it's kept for good.
struct LeadsOwn {  // the wardrobe of who you are, whatever the Character row says
    const int keep = g_who;
    LeadsOwn() { if (const int lead = game::lead(); lead >= 0) g_who = lead == 1 ? 1 : 2; }
    ~LeadsOwn() { g_who = keep; }
};
// The game's own menus change whoever stands there: not a lead in the look of someone who is left alone (0.15.5, #494).
void wardrobeHere() { if (!leftAlone(game::me())) nativeWardrobe::open(); }
void shopHere(uint64_t kind) { if (!leftAlone(game::me())) nativeWardrobe::hereOpen(kind); }
void clothesHere() {
    if (leftAlone(game::me())) return;
    const LeadsOwn own;
    const Ped ped = storyPed();
    if (!game::exists(ped) || ped != game::me() || game::exists(game::vehicle())) return util::notify("Clothes Anywhere: use Jason or Lucia on foot in free roam");
    if (nativeWardrobe::menuOpen()) return util::notify("%s", "A menu is already open");
    if (nativeWardrobe::gameBusy(clothesHere)) return;  // before the shop's pieces go in
    if (weatherfix::missionNow() == 1) return util::notify("Clothes Anywhere: not in a mission or activity");
    if (nativeWardrobe::standFirst(ped, clothesHere)) return;
    if (!nativeWardrobe::canOpen()) return;  // nothing goes into the wardrobe for a menu that doesn't come
    const bool male = whoMale() == 1;
    util::notify("Clothes Anywhere: looking through the wardrobe...");  // two to four seconds
    const std::set<uint32_t> clothes = stockShelves(male);
    if (clothes.empty()) return util::notify("Clothes Anywhere: the game's shop catalog isn't readable");
    reload();
    if (!g_cOk) return util::notify("Clothes Anywhere: the wardrobe isn't readable");
    roomLook(ped);
    openShelves(ped, male);
    if (storyPed() != ped) return util::notify("Clothes Anywhere: stopped, the character changed");
    int have = 0, npc = 0;
    for (const uint32_t id : clothes)
        if (owned(id)) ++(catalog(id) ? have : npc);
    util::log("clothes: %d of %zu pieces owned, and %d of passers-by", have, clothes.size(), npc);
    openOwned(clothes);
    ui::close();
    shopWardrobe(true);  // until it's closed (loadLimitTick)
    nativeWardrobe::open();
}

// Wardrobe > Anywhere Options (0.15.5): what changes the game's clothing tables, off unless the player wants it, from the next start on.
bool g_optRoom = false, g_optPassers = false;
double g_optAsked[2] = {-1e9, -1e9};  // turning one off while its clothes are owned: asked twice
bool optionOff(int which, const std::string& warning) {  // true: it goes off
    const double now = util::now();
    if (warning.empty() || now - g_optAsked[which] < 15.0) return g_optAsked[which] = -1e9, true;
    g_optAsked[which] = now;
    ui::notice(warning, false);
    return false;
}
int buildAnywhereOptions() {
    const int id = ui::create("Anywhere Options", "wardrobe_anywhere_options");
    ui::get(id).rebuild = [](ui::Menu& m) {
        g_optRoom = clothingRoom::moreRoom();
        g_optPassers = clothingRoom::passersBy();
        m.info("Note", "Both work from the next start of the game. Keep them on once you own such clothes: a game started without them, or without Aerosine, drops them, and the next save is without them.");
        m.toggle("Room for More Clothes", &g_optRoom, "Jason and Lucia can own 30,000 pieces of clothing together instead of the game's 5,700. Only needed when you own nearly everything.", [] {
            if (!g_optRoom) {
                bool guess = false;
                const int n = ownedByBoth(game::me(), &guess);
                if (!optionOff(0, n >= 0 && !guess && n <= clothingOptions::kOwnRoom ? "" : i18n::tr("The game only has room for 5,700 pieces of clothing: what's over that would be gone after the next start. Switch it off once more to do it"))) return void(g_optRoom = true);
            }
            clothingRoom::setMoreRoom(g_optRoom);
            util::notify("Works from the next start of the game");
        }).exp().noSave();
        m.toggle("Passers-by's Clothes", &g_optPassers, "Clothes Anywhere and the shop menus also have what only people in the street wear, read from your own game files.", [] {
            if (!g_optPassers) {
                bool guess = false;
                int theirs = 0;
                const int n = ownedByBoth(game::me(), &guess, &theirs);
                if (!optionOff(1, n >= 0 && !guess && !theirs && npcClothes::ready() ? "" : i18n::tr("Passers-by's clothes that Jason and Lucia own would be gone after the next start. Switch it off once more to do it"))) return void(g_optPassers = true);
            }
            clothingRoom::setPassersBy(g_optPassers);
            util::notify("Works from the next start of the game");
        }).exp().noSave();
    };
    return id;
}

int buildMenu() {
    int id = ui::create("Wardrobe", "wardrobe");
    const int anywhere = buildAnywhereOptions();
    int clothing = ui::create("Clothing", "wardrobe_clothing");
    int body = ui::create("Hair & Body", "wardrobe_body");
    g_catMenu = ui::create("Category", "wardrobe_category");
    g_wearingMenu = ui::create("Wearing Now", "wardrobe_wearing");
    g_outfitsMenu = ui::create("Outfits", "wardrobe_outfits");
    g_storySave = ui::create("Save Current As", "wardrobe_outfits_save");
    g_storyDelete = ui::create("Delete an Outfit", "wardrobe_outfits_delete");
    g_addMenu = ui::create("Add All to Wardrobe", "wardrobe_add_all");
    ui::get(g_addMenu).rebuild = addAllRows;
    ui::get(g_addMenu).noSearch = true;  // Yes only means something under its page's title
    buildLiveMenus();
    buildLayersMenu();  // 0.12.1, Syarx's #66
    buildTattoosMenu();
    const int shape = bodyshape::buildMenu();  // 0.10.0: Jason's and Lucia's body, face, fit and bounce

    const int failsafeM = failsafe::buildMenu();  // 0.12.0: Restore Character (Failsafe), also in Model Changer
    ui::get(id).rebuild = [clothing, body, shape, failsafeM, anywhere](ui::Menu& m) {
        // A model you became in Model Changer has no wardrobe: the same page, on its live look (0.10.0).
        const Ped me = game::me();
        if (game::exists(me) && game::basePed() != me) {  // you became another ped (Model Changer)
            g_liveMode = Live::Self;
            g_lastMe = me;
            liveRows(m);
            return;
        }
        g_liveMode = Live::Self;  // back from Character Looks (Live::Story): the live pages never keep aiming at the story ped
        reload();
        if (g_cOk && !fulltest::keeps(whoMale())) rememberOriginal();
        header(m);
        m.info("---- Anywhere ----", "The game's own menus, right where you stand, as Jason or Lucia.");
        m.action("Wardrobe Anywhere", "Open the original game wardrobe here as Jason or Lucia in free roam, including outfits and trunk storage (experimental).",
                 [] { jobs::post("Wardrobe Anywhere", [] { wardrobeHere(); }); }).exp().markNew("0.14.1");  // Solilord's #206 (native_wardrobe.cpp)
        m.action("Clothes Anywhere", "As Jason or Lucia: every piece of clothing of the game in the game's own wardrobe, where you stand, free. What you put on is yours for good, what you already wear too, and an empty shelf gets one piece so that it shows.",
                 [] { jobs::post("Clothes Anywhere", [] { clothesHere(); }); }).exp().markNew("0.15.5");
        m.action("Barber Anywhere", "As Jason or Lucia: the game's own barber menu where you stand (Jason: hair, beard, body hair; Lucia: hair, colour, styling). Hold the back key to leave; you stay where you are. Camera: right stick (J / L) turns it, LT / RT (K / I) zooms out / in.",
                 [] { jobs::post("Here", [] { shopHere(8); }); ui::close(); }).exp().markNew("0.15.5");
        if (game::lead() != 1)  // Lucia only: the game has no manicure for Jason
            m.action("Nails Anywhere", "The game's own nail salon menu (manicure) where you stand, free. Hold the back key to leave; you stay where you are. The right stick (J / L, U / M) moves your left hand, LT / RT (K / I) zooms out / in.",
                 [] { jobs::post("Here", [] { shopHere(1); }); ui::close(); }).exp().markNew("0.15.5");
        m.action("Tattoo Anywhere", "As Jason or Lucia: the game's own tattoo parlour menu (tattoos, piercings, grillz) where you stand, free. You wear the game's underwear outfit meanwhile and your clothes again after it; the game saves only once they're back on. Hold the back key to leave. Camera: right stick (J / L) turns it, LT / RT (K / I) zooms out / in.",
                 [] { jobs::post("Here", [] { shopHere(0x100); }); ui::close(); }).exp().markNew("0.15.5");
        m.link("Anywhere Options", anywhere, "Room for more clothes than the game has, and the clothes of passers-by. Both are off unless you turn them on.").markNew("0.15.5");
        m.info("---- Classic Wardrobe ----", "Aerosine's own pages: every piece as a list, for single changes, layers, body shape and saved outfits.");
        static const std::vector<std::string> kWho = {"Automatic", "Jason", "Lucia"};
        m.list("Character", &g_who, kWho, "Whose wardrobe: automatic is the story character you are (or were before a model change).",
               [] { ui::refresh(); })
            .val([] { return whoLabel(); })
            .noSave();
        m.link("Wearing Now", g_wearingMenu, i18n::tr("Everything the character has on, and what you took off there or with Take Off Everything "
                                                      "(Off). Select a piece to take it off, or an Off one to put it back on."))
            .val([] {
                static double at = 0;
                static size_t n = 0;
                if (util::now() - at > 0.5) at = util::now(), n = wearingOnCount(storyPed());  // what's on them, twice a second at most
                return util::fmt("%zu", n);
            });
        if (!metaped::handsOff(me)) {  // 0.15.5 (#494)
            m.action(i18n::tr("Take Off Everything"), i18n::tr("Takes every clothing piece and accessory off the "
                     "character you control, underwear included. The wardrobe isn't changed: Put Clothes Back dresses "
                     "them again."), [] { takeAll(); });
            m.toggle(i18n::tr("Stay Undressed"), &g_keep, i18n::tr("Keeps whoever you control undressed: clothes the "
                     "game puts back come off within half a second. Turns off when you put something on."), [] { keepToggled(); }).exp()
                .noSave();  // never undresses anyone by itself at a game start (Remember Options)
            shoelessRow(m);
        }
        m.action(i18n::tr("Put Clothes Back"), i18n::tr("Jason or Lucia: after Take Off Everything, back in exactly what they wore "
                 "then, after a restart too; otherwise dressed in what their wardrobe says. Another model: pick it again in Model Changer."),
                 [] { putBack(); });
        // 0.14.2 (#364): with the other ways their clothes are kept (Stay Undressed, Put Clothes Back)
        m.toggle(i18n::tr("Keep Changes in Save"), &g_saveChanges, i18n::tr("Jason or Lucia: what you put on or take off here is "
                 "written into the outfit the game keeps for them a few seconds after your last change, so it's still on after "
                 "you save and load. Not during a mission."))
            .markNew("0.14.2");
        m.link("Clothing", clothing, "Every top, jacket, pants, shoes, hat, glasses, jewellery... Select any piece "
                                     "to put it on, owned or not.");
        m.link("Hair & Body", body, "Hairstyles, hair colour, facial hair, makeup, nails, tattoos, piercings, grills. Select any one to put it on.");
        m.link("Remove Tattoos", g_tatMenu, "The tattoos the character has on, each by its name and place: select one to take it off. They "
               "stay in the wardrobe.").markNew("0.15.5");
        m.link("Body Layers", g_layersMenu, "Body layers that aren't clothing (body hair, brows, lashes, skin "
               "details): select one to take it off, again to put it back.")
            .markNew("0.12.1");
        // #40: the mission and cutscene outfits the game keeps as looks of Jason's and Lucia's own models (until 0.11.0
        // this page was only reachable as a model from Model Changer, which breaks the story; here it's the real one).
        m.link("Character Looks", g_liveLooks, i18n::tr("Every look for the character's own model, mission and "
               "cutscene looks included. Put Clothes Back or any wardrobe change returns to the wardrobe."),
               [] { g_liveMode = Live::Story; })
            .val([] {
                static double at = 0;
                static int n = -1;
                if (util::now() - at > 1.0) at = util::now(), n = alive(persPed()) ? looks::count(persPed()) : -1;  // once a second at most
                return n < 0 ? std::string("-") : util::fmt("%d", n);
            })
            .markNew("0.11.0");
        m.link("Body Shape", shape, "Reshape the character you play: fat and muscle per body part, chest, hips, "
               "butt, size, face, clothes fit and bounce. Jason and Lucia keep their own.").exp();
        m.link("Outfits", g_outfitsMenu, "Save what you're wearing, change back, or go back to the original outfit.");
        m.action("Restore Story Outfit", "Put back the mission outfit that was on before the first wardrobe change (the prison jumpsuit, for example).",
                 [] { restoreStoryOutfit(); });
        m.link("Restore Character (Failsafe)", failsafeM, "Puts Jason or Lucia back to the restore point Aerosine "
               "saved this session: head, body and every piece. Works even when they're invisible.").markNew("0.12.0");
        m.toggle("Wardrobe Items Only", &g_ownedOnly, "On: list what the character owns. Off: the whole catalog. Selecting a piece adds it if needed, then puts it on or takes it off.",
                 [] {});
        m.toggle("Both Genders", &g_allGenders, "Also list the other gender's pieces (they may not fit). Each tagged "
                 "piece then shows (Men's) or (Women's).", [] { ui::refresh(); });
        m.info("Items Owned", "Clothing and cosmetic items in the character's wardrobe.",
               [] { return g_cOk ? util::fmt("%zu", g_c.items.size()) : std::string("-"); });
        // 0.14.2 (#223): beside Items Owned, which it fills
        m.link("Add All to Wardrobe", g_addMenu, "Every catalog piece this character doesn't own, 25 to a transaction through the "
               "game's own code (the way a shop books a purchase). Opens a page with Yes and Stop. For one kind of clothing: "
               "Clothing, then that kind. Aerosine\\addall.txt logs each batch.", [] { g_addCat = -1; })
            .markNew("0.14.2")
            .exp();
        m.info("Note", i18n::tr("Putting a piece on or off updates the wardrobe and changes the character where they "
               "stand, nothing respawned. A mission outfit hiding the change is dropped."));
        m.info("Catalog", "Clothing and cosmetics the game sells, with names from its own text tables.",
               [] { return util::fmt("%d items", kItemCount); });
    };
    ui::get(clothing).rebuild = [](ui::Menu& m) {
        reload();
        header(m);
        addCategories(m, 0);
        m.link("Extra Pieces", g_extraMenu, i18n::tr("Pieces outside the clothing catalog: NPC gear, uniforms, "
               "costumes, story outfit pieces and phone cases (those go on the phone)."), [] { g_extraStory = true; })
            .markNew("0.12.0");  // 0.12.0: the NPC gear, novelty masks, costumes and the groups are in it
        m.link("Wear by Hash", hashspawn::buildMenu(), "Any piece by item hash (0x8AB4E6C3) or name: Spawner > Spawn "
               "by Hash, Clothing & Accessory.", [] { hashspawn::preset(hashspawn::kClothing); })
            .markNew("0.12.0");
    };
    ui::get(body).rebuild = [](ui::Menu& m) { reload(); header(m); addCategories(m, 1); };

    ui::get(g_catMenu).rebuild = [](ui::Menu& m) {
        if (g_cat < 0 || g_cat >= kCatCount) return;
        reload();
        m.title = catTitle(g_cat, g_male == 1);
        m.action(util::fmt("Search in %s", i18n::tr(m.title).c_str()), "Filter by name or colour.", [] { search(ui::currentMenu()); });
        if (!m.filter.empty()) m.action("Clear Search", "Show the whole category.", [] { ui::get(ui::currentMenu()).filter.clear(); ui::refresh(); });
        else if (kCats[g_cat].group == 0)  // 0.15.5 (#250); not while a search shows a part of the kind
            m.link("Add All Here to My Wardrobe", g_addMenu, "Every piece of this kind the character doesn't own. Opens a page with "
                   "Yes and Stop.", [] { g_addCat = g_cat; })
                .markNew("0.15.5");
        const std::string f = searchtext::fold(m.filter);
        const std::string catName = kCats[g_cat].name;
        std::vector<std::pair<uint32_t, uint32_t>> live = storyLivePieces();  // on the live look, not in the wardrobe (0.10.0)
        const uint32_t beardNow = catName == "Facial Hair" ? beardItemOn(storyPed()) : 0;  // 0.14.5: read off them, by its pieces
        std::vector<uint32_t> tattoosNow;  // 0.15.5: also read off them: the wardrobe can have one as worn that isn't on
        const bool tattooPage = catName == "Tattoos" && itemsOnNow(storyPed(), &tattoosNow);
        for (int i = 0; i < kItemCount; ++i) {
            const CatItem& c = kItems[i];
            if (std::string(kCats[c.cat].name) != catName || kCats[c.cat].group != kCats[g_cat].group) continue;
            if (isBody(c.id)) continue;
            uint32_t liveCat = 0;
            bool onLive = false;
            for (const auto& [it, ct] : live) if (it == c.id) onLive = true, liveCat = ct;
            const Owned* o = owned(c.id);
            // A piece of the other gender is listed only with Both Genders on, unless it's on the character: what's
            // worn can always be found and taken off.
            if (!fits(c) && !onLive && !(o && o->worn)) continue;
            if (onLive) {
                const std::string l = label(c) + genderTag(c, g_allGenders || !fits(c));
                if (!f.empty() && searchtext::fold(l).find(f) == std::string::npos) continue;
                const uint32_t idv = c.id;
                m.action(l, util::fmt(i18n::tr("Put on by Aerosine, not in the wardrobe (the game wouldn't add it). Select to take it off. Item 0x%08X.").c_str(), idv),
                         [idv, liveCat, l] { storyLiveOff(idv, liveCat, l); })
                    .val([] { return i18n::tr("Wearing"); });
                continue;
            }
            if (g_ownedOnly && !o) continue;
            std::string l = label(c) + genderTag(c, g_allGenders || !fits(c));
            if (!f.empty() && searchtext::fold(l).find(f) == std::string::npos) continue;
            const uint32_t idv = c.id;
            const bool worn = beardNow ? idv == beardNow : tattooPage ? std::find(tattoosNow.begin(), tattoosNow.end(), idv) != tattoosNow.end() : o && o->worn;
            const bool has = o != nullptr;
            // 0.14.5: a beard the wardrobe says is worn may be under another by now: picked, it goes (back) on
            const bool putOn = isFacialHair(idv) ? idv != beardNow : !worn;
            m.action(l,
                     util::fmt("%s. Item 0x%08X.%s", i18n::tr(worn ? "Wearing it now (select to take it off)" : has ? "Select to put it on"
                                                                                                                    : "Not in the wardrobe yet: select to add it and put it on").c_str(),
                               idv, i18n::tr(c.gender == 1 ? " Men's." : c.gender == 2 ? " Women's." : "").c_str()) + flagNote(c),
                     [idv, l, putOn] { setPiece(idv, l, putOn); })
                .val([worn, has] { return i18n::tr(worn ? "Wearing" : has ? "Owned" : "Add"); });
        }
    };

    ui::get(g_wearingMenu).rebuild = [](ui::Menu& m) {
        reload();
        header(m);
        int body = 0;
        const Ped sp = storyPed();
        const std::vector<WearRow> rows = storyWearing(sp, &body);  // 0.13.1: read from the character, not only the wardrobe
        // 0.14.0 (#83): one list in name order, what's on and what was taken off here or by Take Off Everything (Off), so a
        // piece switched either way stays on its row with the cursor on it; the pieces that can't come off go last. What's
        // on is read from the character: after Take Off Everything the wardrobe still says its clothes are worn, and they
        // were listed as on (0.13.1); a wardrobe piece of clothing that isn't on them is listed Off.
        struct Line { std::string label; int row; metaped::Worn off; };  // row: index in rows, -1 for an Off row
        std::vector<Line> lines;
        const int lead = wearlook::active() ? 0 : leadIndex(whoName());
        std::vector<uint32_t> on;  // the items on the character now (read only for Jason or Lucia)
        const bool read = lead && itemsOnNow(sp, &on);
        auto isOn = [&on](uint32_t it) { return std::find(on.begin(), on.end(), it) != on.end(); };
        std::vector<uint32_t> listed;  // the Off rows' items
        auto addOff = [&](const metaped::Worn& x) {
            if (isOn(x.item) || std::find(listed.begin(), listed.end(), x.item) != listed.end()) return;
            listed.push_back(x.item);
            lines.push_back({pieceName(x.item, x.cat), -1, x});
        };
        Dressing* d = read ? &dressing(lead) : nullptr;
        for (size_t i = 0; i < rows.size(); ++i) {
            const WearRow& r = rows[i];
            if (r.kind == 0 && !catalog(r.item)) continue;
            if (d && r.kind == 0 && tattooItem(r.item) && !isOn(r.item)) continue;  // 0.15.5: one that isn't on them (Off when it was taken off here)
            if (d && r.kind == 0 && isClothing(r.item) && !isOn(r.item)) {  // in the wardrobe, not on them: Off
                metaped::Worn w{};
                w.item = r.item, w.keyAt = -1;
                for (const metaped::Worn& x : d->set) if (x.item == r.item) w = x;
                addOff(w);
                continue;
            }
            lines.push_back({pieceName(r.item, r.cat), int(i), {}});
        }
        size_t onCount = 0;
        for (const Line& ln : lines) onCount += ln.row >= 0;
        const std::string count = util::fmt("%zu", onCount);
        m.info("Character", "Whose clothes these are. This page keeps up with them: anything put on or taken off, "
               "in the Wardrobe or by the game, shows within a second.", [] { return whoLabel(); });
        m.info("Wearing", "Every piece they have on, their own clothes, accessories and hair included.", [count] { return count; });
        if (d) {
            // back on, however it went on: not Off any more; every piece Take Off Everything took off back on: forgotten
            const size_t was = d->off.size();
            d->off.erase(std::remove_if(d->off.begin(), d->off.end(), [&](const metaped::Worn& x) { return isOn(x.item); }), d->off.end());
            bool changed = d->off.size() != was;
            const std::vector<metaped::Worn> missing = setMissing(sp, *d, on);
            if (!d->set.empty() && missing.empty()) d->undressed.clear(), d->set.clear(), changed = true;
            if (changed) saveDressing(lead);
            for (const metaped::Worn& x : d->off) addOff(x);
            for (const metaped::Worn& x : missing) addOff(x);
        }
        std::stable_sort(lines.begin(), lines.end(), [&rows](const Line& a, const Line& b) {
            const bool fixedA = a.row >= 0 && rows[a.row].kind == 3, fixedB = b.row >= 0 && rows[b.row].kind == 3;
            if (fixedA != fixedB) return fixedB;
            const std::string la = util::lower(a.label), lb = util::lower(b.label);
            return la != lb ? la < lb : (a.row >= 0 ? rows[a.row].item : a.off.item) < (b.row >= 0 ? rows[b.row].item : b.off.item);
        });
        if (lines.empty()) m.info("Wearing Now", "Nothing that comes off.", [] { return std::string("0"); });
        for (const Line& ln : lines) {
            if (ln.row < 0) {
                const metaped::Worn w = ln.off;
                const std::string l = ln.label;
                m.action(l, util::fmt(i18n::tr("Taken off here or by Take Off Everything. Select to put it back on. Item 0x%08X.").c_str(), w.item),
                         [w, l] { wearingOn(w, l); })
                    .val([] { return i18n::tr("Off"); });
                continue;
            }
            const WearRow& r = rows[ln.row];
            const uint32_t item = r.item, cat = r.cat;
            if (r.kind == 0) {
                const CatItem* c = catalog(item);
                const std::string l = ln.label;
                m.action(l, util::fmt("%s. Select to take it off. Item 0x%08X.", catTitle(c->cat, g_male == 1).c_str(), item), [item, l] { wearingOff(item, 0, l, 0); })
                    .val([c] { return catTitle(c->cat, g_male == 1); });
            } else if (r.kind == 3) {
                m.info(pieceName(item, cat), util::fmt(i18n::tr("%s. On them, but the game builds it into the body, so it can't be taken off. Item 0x%08X.").c_str(),
                                                       metaped::name(cat).c_str(), item),
                       [] { return i18n::tr("Not removable"); });
            } else {
                const std::string l = ln.label;  // a catalog piece or an extra piece (0.11.0)
                m.action(l, util::fmt(i18n::tr(r.kind == 1 ? "Put on by Aerosine, not in the wardrobe (the game wouldn't add it). Select to take it off. Item 0x%08X."
                                                           : "On them now (their own, a look's, or put on by the game). Select to take it off. Item 0x%08X.").c_str(), item),
                         [item, cat, l] { wearingOff(item, cat, l, 1); })
                    .val([k = r.kind] { return i18n::tr(k == 1 ? "Put On" : "Own"); });
            }
        }
        if (body > 0)
            m.info("Body", "The person itself: head, eyes, teeth, skin and body layers. They aren't pieces, so they are never listed or taken off.",
                   [body] { return util::fmt(i18n::tr("%d parts").c_str(), body); });
    };

    // Jason's / Lucia's outfits, then the saved outfits of every other model (you become that model in it), on one short
    // page: saving is on its own page. (0.10.0: the other models' outfits were listed below ten rows, under the save rows,
    // where nobody saw them.)
    ui::get(g_outfitsMenu).rebuild = [](ui::Menu& m) {
        reload();
        header(m);
        util::Ini ini;
        ini.load(outfitsPath());
        if (migrateOutfits(ini)) saveOutfits(ini);
        const std::string who = whoMale() ? "jason" : "lucia";
        const std::string orig = ini.get(who + "_original");
        m.action("Original Outfit", "What the character wore when you first opened the Wardrobe.", [orig] {
            if (orig.empty()) return util::notify("No original outfit saved yet");
            applyList(orig, i18n::tr("the original outfit"), true);
        });
        // The saved ones only (15 slots and more would push everything else off the page): every slot, the empty ones
        // too, is on Save Current As....
        const int mine = slotCount(ini, who);
        int saved = 0;
        for (int s = 1; s <= mine; ++s) {
            const std::string key = util::fmt("%s_%d", who.c_str(), s), cur = ini.get(key);
            if (cur.empty()) continue;
            ++saved;
            m.action(outfitLabel(ini, key, s, util::fmt("Wear Outfit %d", s)), "Change into this saved outfit.",
                     [cur, s] { applyList(cur, util::fmt("outfit %d", s)); })
                .val([cur] { return storyValue(cur); });
        }
        if (!saved)
            m.info("No Saved Outfits", "Save what the character wears with Save Current As... below: every piece, 1:1.",
                   [mine] { return util::fmt("0 / %d", mine); });
        for (int n = 1, slots = slotCount(ini, "slots"); n <= slots; ++n) {
            const Slot sl = readSlot(ini, n);
            if (sl.empty()) continue;
            const uint64_t model = sl.model;
            const Outfit o = sl.o;
            const std::string label = slotWho(sl), what = util::fmt(i18n::tr("outfit %d").c_str(), n);
            m.action(outfitLabel(ini, slotKey(n), n, util::fmt(i18n::tr("%s: Outfit %d").c_str(), label.c_str(), n), label + ": "),
                     slotSummary(sl) + ". " + util::fmt(i18n::tr("You become %s, in this outfit.").c_str(), label.c_str()), [model, o, what, label] {
                         std::string why;
                         if (!metaped::canWear(&why)) return util::notify(i18n::tr("Clothing for peds: %s").c_str(), i18n::tr(why).c_str());
                         keepOff("you changed into an outfit");
                         jobs::post((i18n::tr("Changing model to") + " " + label).c_str(), [model, o, what] { becomeIn(model, o, what); });
                     })
                .exp();
        }
        addClothesOnlyRow(m);
        m.link("Save Current As...", g_storySave, i18n::tr("Save what the character wears, every piece exact (a worn "
                                                           "look too), in one of their outfit slots."));
        m.link("Rename an Outfit...", g_outfitRename, "Give a saved outfit a name.").markNew("0.14.5");  // #372
        m.link("Delete an Outfit...", g_storyDelete, i18n::tr("Empty one of the character's outfit slots."));
        addSlotsRow(m, who);
    };
    ui::get(g_storySave).rebuild = [](ui::Menu& m) {
        reload();
        header(m);
        util::Ini ini;
        ini.load(outfitsPath());
        const std::string who = whoMale() ? "jason" : "lucia";
        const int mine = slotCount(ini, who);
        for (int s = 1; s <= mine; ++s) {
            const std::string key = util::fmt("%s_%d", who.c_str(), s), cur = ini.get(key);
            m.action(outfitLabel(ini, key, s, util::fmt("Save Current As Outfit %d", s)), "Remember everything the character is wearing now.", [key, s] {
                if (!reload()) return util::notify("Wardrobe unavailable");
                const std::string list = storySaveList(clothesOnly());
                util::Ini in2;
                in2.load(outfitsPath());
                if (in2.get(key).empty()) in2.set(key + ".name", "");  // 0.14.5 (#372): a name left on the empty slot goes
                in2.set(key, list);
                saveOutfits(in2);
                util::log("wardrobe: %s saved as outfit %d: %s", whoName(), s, list.c_str());
                util::notify("Saved outfit %d", s);
                ui::refresh();
            }).val([cur] { return storyValue(cur); });
        }
        addSlotsRow(m, who);
    };
    ui::get(g_storyDelete).rebuild = [](ui::Menu& m) {
        reload();
        header(m);
        util::Ini ini;
        ini.load(outfitsPath());
        const std::string who = whoMale() ? "jason" : "lucia";
        int listed = 0;
        for (int s = 1, mine = slotCount(ini, who); s <= mine; ++s) {
            const std::string key = util::fmt("%s_%d", who.c_str(), s);
            if (ini.get(key).empty()) continue;
            ++listed;
            m.action(outfitLabel(ini, key, s, util::fmt(i18n::tr("Delete Outfit %d").c_str(), s)), i18n::tr("Empty this slot."), [key, s] {
                util::Ini in2;
                in2.load(outfitsPath());
                in2.set(key, "");
                in2.set(key + ".name", "");
                if (!saveOutfits(in2)) return util::notify("Couldn't write outfits.ini");
                util::notify(i18n::tr("Outfit %d deleted").c_str(), s);
                ui::refresh();
            });
        }
        if (!listed) m.info("Outfits", "No saved outfits.", [] { return std::string("0"); });
    };
    // 0.14.5 (#372): the outfit pages' named rows keep their numbered keys (keepNumberedKeys)
    for (int page : {g_liveOutfits, g_outfitSave, g_outfitDelete, g_outfitsMenu, g_storySave, g_storyDelete}) {
        if (page < 0) continue;
        auto built = ui::get(page).rebuild;
        ui::get(page).rebuild = [built](ui::Menu& m) {
            g_namedRows.clear();
            if (built) built(m);
            keepNumberedKeys(m);
        };
    }
    return id;
}

// Stay Undressed: UI fiber, no waiting. A look is a few pointer reads under SEH; a removal is only made when clothes are
// really on the character, and never while a wardrobe job is running.
void tick(double now) {
    nativeWardrobe::hereTick(now);  // the Here menus (here_shop.cpp)
    if (static bool told = false; !told && npcClothes::failed() && game::exists(game::me())) {
        told = true;
        ui::notice(i18n::tr("The passers-by's clothes couldn't be read from the game's files. If you own any, don't save now: restart the game first"), false);
    }
    if (static bool told = false; !told && clothingRoom::mayHaveLost() && game::exists(game::me()) && !CAM::IS_SCREEN_FADED_OUT()) {
        told = true;
        util::log("clothes: %d pieces were owned, the game has room for %u only", clothingRoom::ownedMost(), clothingRoom::size());
        ui::notice(util::fmt(i18n::tr("Jason and Lucia owned %d pieces of clothing, but the game only has room for %u now: some can be missing. Don't save: turn on Room for More Clothes and restart the game").c_str(), clothingRoom::ownedMost(), clothingRoom::size()), false);
    }
    if (static double s_next = 0; g_ownedAll > clothingRoom::ownedMost() && now > s_next) {  // (a file: not from inside a booking)
        s_next = now + 10;
        clothingRoom::ownedSeen(g_ownedAll);
    }
    if (g_roomShort) {
        g_roomShort = false;
        static double s_next = -1e9;
        if (now > s_next) s_next = now + 30, util::notify("The wardrobe is full: what you put on now isn't kept (Anywhere Options > Room for More Clothes)");
    }
    pinTick(now);
    metaped::askedTick(now);  // 0.15.5 (#551)
    npcTags();
    if (g_npcOn) g_npcFor = game::me();
    if (static bool s_away = false; shopAway() != s_away) wearlook::hold(s_away = !s_away);  // (not while the other lead is you)
    liveTick(now);
    saveChangesTick(now);  // 0.14.2 (#364)
    shoelessTick(now);
    if (!g_keep || now < g_keepNext) return;
    g_keepNext = now + kKeepEvery;
    if (jobs::busy()) return;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    if (wearlook::lookOn(me)) return keepOff("a look from Wear Their Look is on (its clothes stay)");  // 0.13.1
    if (metaped::handsOff(me)) return keepOff(metaped::kHandsOff);  // 0.15.5 (#494)
    std::vector<uint32_t> cats;
    if (!metaped::read(me, &cats, nullptr)) {  // mid-rebuild, loading, or no look to read: try again next time
        std::string why;
        if (!metaped::supported(&why)) keepOff("the game's clothing code switched off");
        return;
    }
    if (me != g_keepPed) {  // a new body (interior, respawn, model change): is it a story character?
        g_keepPed = me;
        const std::string who = controlledName(me);
        g_keepStory = who == "Jason" || who == "Lucia";
    }
    const metaped::StripResult r = metaped::plan(cats, g_keepStory);
    if (r.requested.empty()) return;
    if (now - g_keepWin > 60.0) g_keepWin = now, g_keepCount = 0;
    if (++g_keepCount > kKeepMaxPerMinute) return keepOff("the game keeps putting them back");
    if (g_keepStory && g_keepCount == 3) {  // 0.13.1: back again and again: from the outfit the game keeps for them (takeAll)
        const std::string who = controlledName(me);
        const std::vector<uint32_t> back = r.requested;
        return void(jobs::post(i18n::tr("Taking clothes off").c_str(), [me, who, back] {
            std::string how;
            if (game::me() == me && (who == "Jason" || who == "Lucia")) keepOffForGood(me, who, back, &how);
        }));
    }
    std::string why;
    const bool ok = metaped::remove(me, r.requested, &why);
    util::log("wardrobe: stay undressed: %zu back [%s], %s%s%s", r.requested.size(), metaped::list(r.requested).c_str(), ok ? "taken off" : "failed",
              ok ? "" : ": ", ok ? "" : why.c_str());
}

// Wear Their Look's way back: what the wardrobe of the lead you are says they wear (items; none when you aren't one).
std::vector<uint32_t> wornItems(bool* ok) {
    std::vector<uint32_t> v;
    if (ok) *ok = false;
    const std::string who = controlledName(game::me());
    if (who != "Jason" && who != "Lucia") return v;
    const int keepWho = g_who;
    g_who = who == "Jason" ? 1 : 2;
    if (reload()) {
        if (ok) *ok = true;
        for (const Owned& o : g_c.items)
            if (o.worn && !isBody(o.item)) v.push_back(o.item);
    }
    g_who = keepWho;
    return v;
}
uint32_t heldOutfit() {
    const std::string who = controlledName(game::me());
    if (who != "Jason" && who != "Lucia") return 0;
    const int keepWho = g_who;
    g_who = who == "Jason" ? 1 : 2;
    const uint32_t h = storyOutfit();
    g_who = keepWho;
    return h;
}
// The outfit the game holds for the lead you are (a mission outfit, or one it composed while they wore a look) cleared,
// kept for Restore Story Outfit, so the game's next dressing is the wardrobe.
void alwaysShoelessOff() { g_shoeless = false; }  // Turn Everything Off
void stayUndressedOff(const char* why) {
    g_shoeless = false;
    keepOff(why);
}
void recordHeld(bool on) { g_noRecord += on ? -1 : 1; if (g_noRecord < 0) g_noRecord = 0; }
void clearHeldOutfit() {
    const std::string who = controlledName(game::me());
    if (who != "Jason" && who != "Lucia") return;
    const int keepWho = g_who;
    g_who = who == "Jason" ? 1 : 2;
    clearStoryOutfit();
    g_who = keepWho;
}

// ---- The outfits the game keeps for a story character (0.13.1) -------------------------------------------------------
// The game dresses Jason and Lucia after a load from the outfits it keeps for the character, not from their wardrobe. So
// a lead put right in a session (Restore Character, the failsafe's own repair) loaded broken again from a save made
// before (the second report of the faceless Lucia, 0.13.0: restored, and faceless again at the next start). The
// safe-house mirror writes those outfits from the ped with plain script natives, which Kerosene now calls on a lead
// whose look is whole, so the next save holds it. Found by tracing the mirror with ViceHook, in pull request #159 (Keep
// In Save), and checked in game there (2026-12-13, Lucia, Vodka): what was written was on after a save and a reload, and
// after a start without Kerosene.
//   name = 191BF9A5317725A0(character, false)    the name of the outfit the character has on
//   look = F3C87E2F9F2FF6B1()                     a new look inventory
//   C4A66B60B1AB2291(ped, look)                   filled from the ped
//   FE3B247C095DE5E5(character, look, 3DB5F65A)   kept as the character's outfit 3DB5F65A
//   8D7FC24751107432(look)                        released
//   look = F3C87E2F9F2FF6B1(); 01905CE10F8F2159(ped, look); FE3B247C095DE5E5(character, look, name); 8D7FC24751107432(look)
// In the game's code FE3B247C (thunk of 0x1427C4BB0) finds the character's outfit by that name, empties it and adds every
// entry of the look inventory. A fault switches it off for the session.
namespace {
struct LookSave {
    uint32_t character = 0, name = 0;
    int look1 = 0, look2 = 0, fill1 = -2, fill2 = -2, keep1 = -2, keep2 = -2, step = 0;
    bool fault = false;
};
void lookSaveSteps(const Ped* ped, LookSave* s) {
    s->name = uint32_t(vh::invoke<int>(0x191BF9A5317725A0ull, s->character, FALSE));
    s->step = 1;
    s->look1 = vh::invoke<int>(0xF3C87E2F9F2FF6B1ull);
    s->step = 2;
    s->fill1 = vh::invoke<BOOL>(0xC4A66B60B1AB2291ull, *ped, s->look1) ? 1 : 0;
    s->step = 3;
    if (s->fill1) s->keep1 = vh::invoke<BOOL>(0xFE3B247C095DE5E5ull, s->character, s->look1, 0x3DB5F65Au) ? 1 : 0;
    s->step = 4;
    vh::invoke<void>(0x8D7FC24751107432ull, s->look1);
    s->step = 5;
    s->look2 = vh::invoke<int>(0xF3C87E2F9F2FF6B1ull);
    s->step = 6;
    s->fill2 = vh::invoke<BOOL>(0x01905CE10F8F2159ull, *ped, s->look2) ? 1 : 0;
    s->step = 7;
    if (s->fill2 && s->name) s->keep2 = vh::invoke<BOOL>(0xFE3B247C095DE5E5ull, s->character, s->look2, s->name) ? 1 : 0;
    s->step = 8;
    vh::invoke<void>(0x8D7FC24751107432ull, s->look2);
    s->step = 9;
}
#if defined(_WIN32) && defined(_MSC_VER)
void guardedLookSave(const Ped* ped, LookSave* s) {
    __try {
        lookSaveSteps(ped, s);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        s->fault = true;
    }
}
#else
void guardedLookSave(const Ped* ped, LookSave* s) { lookSaveSteps(ped, s); }
#endif
bool g_lookSaveOff = false;  // a fault: not asked again this session
bool g_testDone = false;     // (lab builds) the 64-piece test's clothes are off again: this write is theirs
}  // namespace
bool keepInSave(const Ped& p, uint32_t character, std::string* why) {
    if (g_lookSaveOff) { if (why) *why = "the game's outfit calls faulted earlier"; return false; }
    if (!g_testDone && fulltest::keeps(character == kJason)) { if (why) *why = "the 64-piece test's clothes are on them"; return false; }  // lab builds
    if (!alive(p)) { if (why) *why = "the character isn't here"; return false; }
    // 0.15.0: this writes what the ped shows. An addon's clothes must never get into the save.
    if (!undo::ownClothesBack()) { if (why) *why = "an addon's clothes are still on them"; return false; }
    if (!alive(p)) { if (why) *why = "the character isn't here"; return false; }
    LookSave s;
    s.character = character;
    guardedLookSave(&p, &s);
    const bool ok = !s.fault && s.keep1 == 1 && s.keep2 == 1;
    util::log("wardrobe: look kept as the outfits the game holds for %s: outfit %08X, filled %d / %d, kept %d / %d, last step %d%s",
              character == 0x072B3FF4u ? "Jason" : "Lucia", s.name, s.fill1, s.fill2, s.keep1, s.keep2, s.step,
              s.fault ? ", FAULT (switched off for this session)" : ok ? "" : ", NOT kept");
    if (s.fault) g_lookSaveOff = true;
    if (ok) {
        bool& lacks = g_saveLacks[character == 0x072B3FF4u];
        lacks = undo::ownMissing();
        if (lacks) keepLog("written without a piece of their own that the game doesn't load now: written again when it's back");
    }
    if (!ok && why) *why = s.fault ? "the game's outfit calls faulted" : "the game didn't take it";
    return ok;
}
// The failsafe holds the game's saves while this is true, and asks for writeForSave when one waits.
bool keepsOff() { return g_keep || g_shoeless; }
bool bodyItem(uint32_t item) { return isBody(item); }
void pinPiece(uint32_t item) { pinPieceKits(item); }
std::vector<uint32_t> itemParts(uint32_t item) { return partsOf(item); }
// (Not while a Here menu has your clothes off: the save waits for them all the same then, failsafe.cpp's kShop.)
bool saveWritePending(int w) { return w >= 0 && w < 2 && (g_saveWriting || ((g_saveChanges || g_saveForced[w]) && g_savePending[w] && !shopUndressed(w))); }
// Kerosene\keep_changes.log: Keep Changes in Save's steps, and when the game saves, kept across restarts (ViceHook.log
// starts afresh at each start, so a load in a new session hid what the save before it did). Over 256 KB it starts again.
void keepLog(const char* fmt, ...) {
    char msg[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(msg, sizeof msg, fmt, ap);
    va_end(ap);
    util::log("wardrobe: %s", msg);
    const std::wstring path = util::dataDir() + L"keep_changes.log";
#if defined(_WIN32) && defined(_MSC_VER)
    FILE* f = _wfopen(path.c_str(), L"ab");
#else
    FILE* f = fopen(util::toUtf8(path).c_str(), "ab");
#endif
    if (!f) return;
    if (ftell(f) > 256 * 1024) {
        fclose(f);
#if defined(_WIN32) && defined(_MSC_VER)
        f = _wfopen(path.c_str(), L"wb");
#else
        f = fopen(util::toUtf8(path).c_str(), "wb");
#endif
        if (!f) return;
    }
    const std::time_t now = std::time(nullptr);
    char when[32] = "?";
    if (const std::tm* tm = std::localtime(&now)) std::strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", tm);
    fprintf(f, "[%s] %s\r\n", when, msg);
    fclose(f);
}
namespace {
// Worker fiber: lead w's look written as the outfits the game keeps (keepInSave), and watched: the game then fills the
// character in again, with the look now or with the last one it read before the write. When pieces came off, what was on
// goes back on exactly (exactly, the saved outfits' 1:1 pass) and it's written again: wearlook.cpp's holdInRecord found
// every look held by its second round.
void writeRounds(int w) {
    const char* who = w == 1 ? "Jason" : "Lucia";
    const Ped me = game::me();
    if (!game::exists(me) || game::basePed() != me || game::lead() != w) return keepLog("%s's changes not kept for the save: you aren't them now", who);
    if (failsafe::health(me, w) == 0) return keepLog("%s's changes not kept for the save: their head or body isn't whole", who);
    if (metaped::handsOff(me)) return keepLog("%s's changes not kept for the save: still in a look that isn't theirs", who);  // as failsafe::restore (#494)
    std::vector<metaped::Worn> want = everyPiece(me);
    if (want.empty()) return keepLog("%s's changes not kept for the save: what they wear couldn't be read", who);
    bool hadRead = false;
    const std::vector<uint32_t> had = ::wardrobe::wornItems(&hadRead);
    auto lost = [&want](const std::vector<metaped::Worn>& on) {
        int n = 0;
        for (const metaped::Worn& x : want)
            if (std::none_of(on.begin(), on.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) ++n;
        return n;
    };
    // 0.15.5 (#446): and a tattoo that was taken off just before, back on with the look the game read before the write
    auto returned = [&want](const std::vector<metaped::Worn>& on) {
        return int(std::count_if(on.begin(), on.end(), [&want](const metaped::Worn& x) {
            return tattoos::is(x.cat) && std::none_of(want.begin(), want.end(), [&x](const metaped::Worn& y) { return y.item == x.item; }); }));
    };
    // But one bought or replaced in the game's own shop meanwhile isn't the look of before: the game's wardrobe says which. It's wanted as it is now.
    auto shopped = [&](const std::vector<metaped::Worn>& on) {
        bool read = false;
        const std::vector<uint32_t> now = ::wardrobe::wornItems(&read);
        if (!read || !hadRead || now.empty()) return;
        auto in = [](const std::vector<uint32_t>& v, uint32_t i) { return std::find(v.begin(), v.end(), i) != v.end(); };
        want.erase(std::remove_if(want.begin(), want.end(), [&](const metaped::Worn& x) { return tattoos::is(x.cat) && in(had, x.item) && !in(now, x.item); }), want.end());
        for (const metaped::Worn& x : on)
            if (tattoos::is(x.cat) && in(now, x.item) && !tattoos::isOff(w, x.item) &&
                std::none_of(want.begin(), want.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) want.push_back(x);
    };
    for (int round = 1; round <= 3; ++round) {
        std::string why;
        if (!keepInSave(me, w == 1 ? kJason : kLucia, &why)) return keepLog("%s's changes not kept for the save: %s", who, why.c_str());
        int gone = 0, back = 0;
        for (const double until = util::now() + 1.5; util::now() < until;) {
            WAIT(100);
            const std::vector<metaped::Worn> on = everyPiece(me);
            if (on.empty() || (!lost(on) && !returned(on))) continue;
            shopped(on);
            gone = lost(on), back = returned(on);
            if (gone || back) break;
        }
        if (!gone && !back) return keepLog("%s's look kept for the save (write %d): it held, %zu pieces, outfit %08X", who, round, want.size(),
                                  uint32_t(vh::invoke<int>(0x191BF9A5317725A0ull, w == 1 ? kJason : kLucia, FALSE)));
        keepLog("%s: the game put its last look back after write %d (%d piece%s off, %d tattoo%s back on): as they were again", who, round, gone,
                gone == 1 ? "" : "s", back, back == 1 ? "" : "s");
        std::vector<metaped::Worn> left;
        exactly(me, want, who, &left);
    }
    keepLog("%s's look didn't hold after 3 writes: the save keeps the last one", who);
}
void startSaveWrite(int w, const char* why) {
    if (g_saveWriting || w < 0 || w > 1 || !g_savePending[w] || shopUndressed(w) || jobs::busy()) return;
    if (g_saveForced[w] && nativeWardrobe::hereBusy()) return;  // 0.15.5
    g_saveWriting = true;
    keepLog("%s's changes written for the save (%s)", w == 1 ? "Jason" : "Lucia", why);
    if (!jobs::post("Keeping your clothes for the save", [w] {
            writeRounds(w);
            // 0.15.0: an addon's clothes didn't come off in time: the change isn't lost, for about a minute
            g_savePending[w] = !undo::ownLook() && ++g_saveAgain[w] < 6;
            if (!g_savePending[w]) g_saveAgain[w] = 0, g_saveForced[w] = false;
            g_saveDue[w] = util::now() + 1.0;
            g_saveWriting = false;
        }))
        g_saveWriting = false;
}
}  // namespace
// The failsafe, when a save of the game's waits for a noted change: written now (a change for the lead not played is
// let go: their ped isn't you; a job of Kerosene's still running is waited for, asked again next tick).
void writeForSave() {
    if (g_saveWriting) return;
    const int w = game::lead();
    for (int o = 0; o < 2; ++o)
        if (g_savePending[o] && o != w && !g_saveForced[o]) {
            g_savePending[o] = false;
            keepLog("%s's changes not kept for the save: another character is played", o == 1 ? "Jason" : "Lucia");
        }
    startSaveWrite(w, "a save of the game's waits for it");
}
uint32_t heldOutfitOf(uint32_t character) { return uint32_t(vh::invoke<int>(kGetOutfit, character)); }
void setHeldOutfitOf(uint32_t character, uint32_t outfit) { vh::invoke<void>(kSetOutfit, character, outfit); }
// 0.13.1, worker fiber: your changes to a look from Wear Their Look on again, once it has gone on: the pieces taken off
// it come off (not the body layers kept off for the lead: Body Layers' own check stands aside while a look is on), and
// the pieces put on over it go on, the way you put them on (each by the item picked, its kit's other items tried, what
// it takes the place of off). How many changed.
int dressOverLook(const Ped& p, const std::vector<metaped::Worn>& add, const std::vector<uint32_t>& off) {
    if (!alive(p)) return 0;
    // Body Layers kept off aren't taken off a look (0.13.1, in game: a face layer taken off the look let the game fill
    // the face from the lead's own record, and their own head came back): they're for the lead's own body.
    const std::vector<uint32_t>& offs = off;
    if (offs.empty() && add.empty()) return 0;
    int n = 0;
    const std::vector<metaped::Worn> on = everyPiece(p);
    for (uint32_t it : offs)
        if (wearsPiece(on, it) && metaped::removeItem(p, it, nullptr)) ++n;
    if (n) for (int i = 0; i < 3; ++i) WAIT(0);
    const std::string who = pedLabel(p);
    for (const metaped::Worn& x : add) {
        if (!alive(p)) break;
        const std::vector<metaped::Worn> now = everyPiece(p);
        if (wearsPiece(now, x.item) || (x.keyAt >= 0 && wearsPiece(now, uint32_t(x.key.lo)))) continue;
        const uint32_t pack = catalog(x.item) ? 0 : uint32_t(x.key.lo >> 32);
        if (wearOnPed(p, who, x.item, itemName(x.item), true, pack)) ++n;
        else if (x.keyAt >= 0 && wearKeys(p, {x.key}, nullptr) > 0) ++n;  // by the key it went on with last time
        else util::log("wardrobe: %08X didn't go back on over %s's look", x.item, who.c_str());
    }
    n += restyle(p, who, add);  // 0.15.5 (#546)
    return n;
}
bool wardrobeClothing(uint32_t item) { return isClothing(item) && !isBody(item); }
bool tattooItem(uint32_t item) {
    static const int s_cat = [] { for (int i = 0; i < kCatCount; ++i) if (std::string(kCats[i].name) == "Tattoos") return i; return -1; }();
    const CatItem* c = catalog(item);
    return c && (c->cat == s_cat || std::string(kCats[c->cat].name) == "Tattoos");
}
namespace {
// What they wear now is written for the save once it settles, with Keep Changes in Save off as well: else a load has the old tattoo back.
void keepTattoos(int w) {
    if (shopUndressed(w)) return;  // shopDressed does it, dressed again
    const Ped p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(w == 1 ? kJason : kLucia));
    if (!game::exists(p) || wearlook::lookOn(p)) return;
    if (!g_savePending[w]) keepLog("%s's tattoos changed: kept for the save once it settles", w == 1 ? "Jason" : "Lucia");
    g_saveForced[w] = g_savePending[w] = true;
    g_saveDue[w] = util::now() + kSaveSettle;
}
}  // namespace
void tattooOff(int lead, uint32_t item) {
    if (lead < 0 || lead > 1 || !item) return;
    const Ped p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(lead == 1 ? kJason : kLucia));
    if (game::exists(p)) {
        std::vector<uint32_t>& mine = addedOn(p);
        mine.erase(std::remove(mine.begin(), mine.end(), item), mine.end());
    }
    // the clothes Put Clothes Back has kept: without it
    const int i = lead == 1 ? 1 : 2;
    Dressing& d = dressing(i);
    std::string list;
    bool had = false;
    for (const std::string& t : util::split(d.undressed, ',')) {
        std::string id = util::trim(t);
        if (id.rfind("live:", 0) == 0) id.erase(0, 5);
        else if (!id.empty() && id[0] == '=') id.erase(0, 1);
        if (id.compare(0, 8, util::fmt("%08X", item)) == 0 && (id.size() == 8 || id[8] == ':')) { had = true; continue; }
        list += (list.empty() ? "" : ",") + t;
    }
    if (had) {
        d.undressed = list;
        d.set = exactPieces(list);
        saveDressing(i);
    }
    keepTattoos(lead);
}
void tattooOn(const Ped& p, int lead, uint32_t item, bool owned) {
    if (lead < 0 || lead > 1 || !item) return;
    std::vector<uint32_t>& mine = addedOn(p);
    mine.erase(std::remove(mine.begin(), mine.end(), item), mine.end());
    if (!owned) mine.push_back(item);
    // and with the clothes Put Clothes Back has kept: it takes off whatever they weren't worn with
    const int i = lead == 1 ? 1 : 2;
    Dressing& d = dressing(i);
    if (!d.undressed.empty() && !wearlook::lookOn(p)) {
        const std::string id = util::fmt("%08X", item);
        bool has = false;
        for (const std::string& t : util::split(d.undressed, ',')) has = has || util::trim(t) == id || util::trim(t).rfind("live:" + id, 0) == 0;
        if (!has) d.undressed += (owned ? "," : ",live:") + id;
        if (!d.set.empty() && std::none_of(d.set.begin(), d.set.end(), [item](const metaped::Worn& x) { return x.item == item; }))
            for (const metaped::Worn& x : everyPiece(p))
                if (x.item == item) d.undressed += exactTokens({x});
        d.set = exactPieces(d.undressed);
        saveDressing(i);
    }
    keepTattoos(lead);
}
bool colourNeedsBuild(uint32_t item) { return g_colourBuild && colourItem(item); }
void readSettings(const util::Ini& ini) {
    g_colourBuild = ini.geti("hair_colour_build", 1) != 0;
    if (!g_colourBuild) util::log("wardrobe: hair_colour_build=0: a hair colour on another model isn't followed by a whole build");
}
bool dressFromWardrobe(bool keepStory) {
    const std::string who = controlledName(game::me());
    if (who != "Jason" && who != "Lucia") return false;
    const int keepWho = g_who;
    g_who = who == "Jason" ? 1 : 2;
    const Look look = finishLook(keepStory, {}, {});
    g_who = keepWho;
    return look == Look::Live || look == Look::Respawned;
}
int pedClothingMenu() {
    static int id = -1;  // made on first use: Peds and the NPC Inspector link here, and Peds is built before the Wardrobe
    if (id < 0) id = ui::create("Clothing", "wardrobe_ped");
    return id;
}
void pedClothingFor(const Ped& p, const std::string&) {
    g_liveMode = Live::Npc;
    g_npc = p;
    if (g_liveCat >= 0) ui::get(g_liveCat).filter.clear();
}
// Saved Character Looks (Peds, 0.10.1): a starred look on a ped you spawned, or on you as that model.
void wearCharacterLook(const Ped& p, int index) { lookOnPed(p, pedLabel(p), index, false); }
void becomeInLook(uint64_t model, int index) {
    const std::string label = models::prettyName(peds::nameOf(model));
    if (!game::modelIsPed(model)) return util::notify("%s is not a ped model in this game build", label.c_str());
    keepOff("you became a saved look");
    if (!game::setPlayerModel(model)) return util::notify("The game didn't switch to %s (ViceHook.log)", label.c_str());
    for (int i = 0; i < 20 && !alive(game::me()); ++i) WAIT(100);
    const Ped me = game::me();
    if (animals::controlling()) animals::becameAnimal(me);
    lookOnPed(me, pedLabel(me), index, false);
}
// Simulator and lab: the pages' jobs, on the ped given (the NPC side).
void testPedWear(const Ped& p, uint32_t id) {
    pedClothingFor(p, "");
    const CatItem* c = catalog(id);
    livePut(id, c ? label(*c) : util::fmt("%08X", id));
}
void testPedTakeOff(const Ped& p, uint32_t id) {
    pedClothingFor(p, "");
    uint32_t cat = 0;
    for (const Piece& q : piecesOn(p)) if (q.item == id) cat = q.cat;
    liveOff(id, cat, pieceName(id, cat));
}
void testWearTheirs(const Ped& p) { pedClothingFor(p, ""); liveWearTheirs(); }
void testPedStrip(const Ped& p) { pedClothingFor(p, ""); const std::string who = pedLabel(p); jobs::post("Taking clothes off", [p, who] { stripPed(p, who); }); }
void testPedLook(const Ped& p, int index) {
    pedClothingFor(p, "");
    const std::string who = pedLabel(p);
    stateOf(p).keep = g_liveKeep = false;
    jobs::post("Dressing", [p, who, index] { lookOnPed(p, who, index, false); });
}
int testPedLastLook(const Ped& p) { return lastLook(p); }
std::string testStoryOutfit() { reload(); return storySaveList(clothesOnly()); }  // as Save Current As (Clothes Only too)
void testClothesOnly(bool on) { clothesOnly(); g_clothesOnly = on; clothesOnlyChanged(); }
bool testClothesOnlyRead() { g_clothesOnlyRead = false; return clothesOnly(); }  // outfits.ini read again, as at the next start
void clothesOnlyRow(ui::Menu& m) { addClothesOnlyRow(m); }
int testSlotCount(const std::string& which) { return slotCount(which); }
void testAddSlots(const std::string& which) { addSlots(which); }  // what Save Current As writes (0.11.0: 1:1)
void testApplyStoryList(const std::string& list) { applyList(list, "the test outfit"); }
void testRestoreStoryOutfit() { restoreStoryOutfit(); }
// Body Layers (0.12.1): its rows as built now, and one selected (by its label)
int testLayersReads() { return g_layersReads; }
// body_layers.ini read again, as at the next game start: how many layers it keeps off
int testReloadLayers() { loadLayers(); return int(g_layersOff.size()); }
bool testLayers(std::vector<std::string>* rows, const std::string& select) {
    bool found = select.empty();
    ui::push(g_layersMenu);
    for (const ui::Item& it : ui::get(g_layersMenu).items) {
        if (rows) rows->push_back(it.label);
        if (!found && it.label == select && it.fn) found = true, it.fn();
    }
    ui::pop();
    return found;
}
// Wearing Now's take-off on Jason or Lucia (0.12.1: a costume comes off with its head)
void testStoryLiveOff(uint32_t item) {
    uint32_t cat = 0;
    for (const Piece& q : piecesOn(persPed())) if (q.item == item) cat = q.cat;
    storyLiveOff(item, cat, itemName(item));
}
void testPedRestore(const Ped& p) { pedClothingFor(p, ""); const std::string who = pedLabel(p); jobs::post("Putting clothes back", [p, who] { restorePed(p, who); }); }
void testPedKeep(const Ped& p, bool on) {
    pedClothingFor(p, "");
    stateOf(p).keep = g_liveKeep = on;
    if (on) { const std::string who = pedLabel(p); jobs::post("Taking clothes off", [p, who] { stripPed(p, who); }); }
}
bool testPedSaveOutfit(const Ped& p, int slot) { return saveOutfit(p, slot, nullptr); }
void testPedWearOutfit(const Ped& p, int slot) {
    pedClothingFor(p, "");
    wearSlot(slot);  // the page's own path: dressed, or swapped for the slot's model
}
void testSelfWearOutfit(int slot) {
    g_liveMode = Live::Self;
    wearSlot(slot);  // as from the Wardrobe while you're a model
}
std::string testPedOutfitValue(const Ped& p, int slot) {
    util::Ini ini;
    ini.load(outfitsPath());
    (void)p;
    return ini.get(slotKey(slot));
}
void testDressLikeMe(const Ped& p) {
    const Ped me = game::me();
    const Outfit o = capture(me, game::modelOf(me) == game::modelOf(p));
    const std::string who = pedLabel(p);
    jobs::post("Dressing", [p, who, o] { dressPedIn(p, who, o, "your clothes"); });
}
int testPedState(const Ped& p, int what) {  // 0 saved pieces, 1 added pieces, 2 states kept
    if (what == 2) return int(g_peds.size());
    auto it = g_peds.find(pedKey(p));
    if (it == g_peds.end()) return -1;
    return what == 0 ? (it->second.snapped ? int(it->second.original.size()) : -1) : int(it->second.added.size());
}

// ---- Saved NPCs (Model Changer > Saved NPCs, 0.10.1) ----------------------------------------------------------------------
// woxa99's idea (pull request #20: twenty slots that save a nearby NPC and spawn it again in the same outfit), built on
// the outfit code above instead of the pull request's own: it kept one outfit hash per NPC (read through an unnamed
// native) and asked the game's outfit task for it again, so an NPC wearing a mix of pieces, which has no such hash,
// came back in its model's default clothes. Here the outfit is every piece by its key, as Wardrobe > Outfits saves it.
// Kerosene\saved_npcs.ini: "npc.N = <model name>|<outfit>" (encode()); nothing after the bar when the ped's clothes
// couldn't be saved piece by piece: it comes back in its model's own look.
namespace {
std::wstring savedNpcsPath() { return util::dataDir() + L"saved_npcs.ini"; }
struct SavedNpc {
    uint64_t model = 0;
    Outfit o;
};
// ---- which look a ped wears (models with looks: the prison's m_int_prolo_f_00 has 72) --------------------------------
// The game doesn't say which look a ped wears, and its clothes have no keys of their own, so a look can only be told by
// its pieces. Each look's pieces are learned once per model, on a hidden ped (learnLooks), and kept in
// Kerosene\look_items.ini ("<model key>.<look> = item,item,..."), so only the first save of a model waits; then the look
// holding all of a ped's pieces is chosen, or the closest one (bestLook). Looks are only ever tried on that hidden ped,
// never on a ped you see or on you. In game, 2026-12-09: trying looks on the spawned ped (and on you, for Become Them)
// one by one at a second each, 17 at a time, was slow and visible, and found nothing.
std::set<uint64_t> g_looksLearned;  // models whose loaded looks were learned this session (look_items.ini holds the rest)
bool g_lookFileRead = false;
std::wstring lookItemsPath() { return util::dataDir() + L"look_items.ini"; }
std::vector<uint32_t> itemsOn(const Ped& p) {
    std::vector<uint32_t> v;
    for (const Piece& q : piecesOn(p)) v.push_back(q.item);
    return itemSet(v);
}
void readLookFile() {
    if (g_lookFileRead) return;
    g_lookFileRead = true;
    util::Ini ini;
    ini.load(lookItemsPath());
    for (const auto& [k, v] : ini.kv) {
        const size_t dot = k.find('.');
        if (dot == std::string::npos) continue;
        const uint64_t model = strtoull(k.substr(0, dot).c_str(), nullptr, 16);
        const int look = atoi(k.c_str() + dot + 1);
        std::vector<uint32_t> items;
        for (const std::string& h : util::split(v, ','))
            if (const uint32_t it = uint32_t(strtoul(util::trim(h).c_str(), nullptr, 16))) items.push_back(it);
        if (model && look >= 0 && !items.empty()) g_lookItems[model][look] = itemSet(items);
    }
}
void writeLookFile(uint64_t model) {
    util::Ini ini;
    ini.load(lookItemsPath());
    for (const auto& [look, items] : g_lookItems[model]) {
        std::string v;
        for (uint32_t it : items) v += (v.empty() ? "" : ",") + util::fmt("%08X", it);
        ini.set(util::fmt("%016llX.%d", (unsigned long long)model, look), v);
    }
    ini.save(lookItemsPath(), "# Aerosine: the pieces of each look of a model (Model Changer > Saved NPCs learns them once): <model key>.<look> = items\n");
}
// The look of `model` whose pieces hold all of `loose`; else the one sharing the most of them (*exact false), at least
// half. -1: none.
int bestLook(uint64_t model, const std::vector<uint32_t>& loose, bool* exact, int* shared) {
    *exact = false;
    *shared = 0;
    const auto m = g_lookItems.find(model);
    if (m == g_lookItems.end() || loose.empty()) return -1;
    const std::vector<uint32_t> want = itemSet(loose);
    int best = -1;
    size_t bestCommon = 0, bestExtra = SIZE_MAX;
    for (const auto& [look, have] : m->second) {
        size_t common = 0;
        for (uint32_t x : want) common += std::binary_search(have.begin(), have.end(), x) ? 1 : 0;
        const size_t extra = have.size() - common;
        if (common > bestCommon || (common == bestCommon && common && extra < bestExtra)) best = look, bestCommon = common, bestExtra = extra;
    }
    if (best < 0 || bestCommon * 2 < want.size()) return -1;
    *exact = bestCommon == want.size();
    *shared = int(bestCommon);
    return best;
}
// Worker fiber: the pieces of each look of the model whose files are in (a ped near you wears one of them), learned on
// a hidden ped of the model: invisible (the game's async create makes it so), without collision, frozen, 25 m under
// you, deleted again. Each look takes a few frames: it goes on at once when its files are in.
void learnLooks(const Ped& like) {
    const uint64_t model = game::modelOf(like);
    if (g_looksLearned.count(model) || metaped::handsOff(like)) return;  // 0.15.5 (#494): only needed to dress one of them
    std::vector<int> todo;
    std::string why;
    if (!looks::loaded(like, &todo, &why)) { util::log("saved npc: the looks of %s can't be read: %s", pedLabel(like).c_str(), why.c_str()); return; }
    auto& known = g_lookItems[model];
    todo.erase(std::remove_if(todo.begin(), todo.end(), [&](int i) { return known.count(i) > 0; }), todo.end());
    g_looksLearned.insert(model);
    if (todo.empty()) return;
    const Ped me = game::me();
    Vector3 pos = game::coords(me);
    pos.z -= 25.f;  // 0.13.1: made under you, as Wear Their Look's hidden ped: never a stranger beside you for a frame
    game::loadModel(model, 6000);
    Ped h;
    const bool ok = game::createHelperPed(model, pos, game::heading(me), &h);
    game::releaseModel(model);
    if (!ok || !game::exists(h)) { util::log("saved npc: no ped of %s could be made to learn its looks", pedLabel(like).c_str()); return; }
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(h, TRUE, TRUE);
    ENTITY::SET_ENTITY_VISIBLE(h, FALSE);
    ENTITY::SET_ENTITY_COLLISION(h, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(h, TRUE);
    game::teleport(h, pos);
    ENTITY::FREEZE_ENTITY_POSITION(h, TRUE);
    const double t0 = util::now();
    std::vector<uint32_t> prev = itemsOn(h);
    int learned = 0;
    for (int i : todo) {
        if (!game::exists(h) || util::now() - t0 > 30.0) break;
        std::string w;
        if (looks::wear(h, i, &w) != looks::Result::Done) continue;
        ENTITY::SET_ENTITY_VISIBLE(h, FALSE);
        // the look lands a frame or two later: wait for the pieces to change (at most 0.5 s: two looks can be alike)
        std::vector<uint32_t> now = prev;
        for (const double until = util::now() + 0.5; now == prev && util::now() < until;) { WAIT(0); now = itemsOn(h); }
        if (now == prev) continue;  // nothing changed in time: not recorded, rather than filed with the last look's pieces
        WAIT(50);
        now = itemsOn(h);
        if (!now.empty()) known[i] = now, ++learned;
        prev = now;
    }
    Ped gone = h;
    game::deleteEntity(gone);
    writeLookFile(model);
    util::log("saved npc: learned %d of %zu loaded looks of %s in %.1f s", learned, todo.size(), pedLabel(like).c_str(), util::now() - t0);
}

// saved_npcs.ini, read at most once a second (and again after Kerosene writes it). Each slot used to read the whole file
// again: the Peds page counted the slots in use once a second (up to 200 reads of a file of up to 200 outfits each time),
// and the Saved NPCs page read it three times per slot.
double g_npcIniAt = -1;  // when it was read (-1: read it again)
int g_npcIniReads = 0;   // reads this session (the simulator checks a page reads it once)
const util::Ini& savedNpcIni() {
    static util::Ini ini;
    const double now = util::now();
    if (g_npcIniAt < 0 || now - g_npcIniAt > 1.0 || now < g_npcIniAt) {
        ini = util::Ini{};
        ini.load(savedNpcsPath());
        g_npcIniAt = now;
        ++g_npcIniReads;
    }
    return ini;
}
SavedNpc readSavedNpc(int slot, bool outfit = true) {
    SavedNpc s;
    const std::string v = savedNpcIni().get(util::fmt("npc.%d", slot));
    const size_t bar = v.find('|');
    const std::string id = util::trim(bar == std::string::npos ? v : v.substr(0, bar));
    s.model = id.empty() ? 0 : modelOfId(id);
    if (outfit && s.model && bar != std::string::npos) s.o = decode(v.substr(bar + 1));
    return s;
}
}  // namespace

// What p wears, as an outfit that can be put on another ped of its model (Saved NPCs, Copy Nearest NPC). Clothes with no
// key of their own (a model with looks) only come back as the look they belong to: which one, from the pieces
// (learnLooks, bestLook). The first time for a model its looks are learned, once. exact/shared: how well the look fits.
static Outfit npcOutfit(const Ped& p, const char* tag, bool* exactOut, int* sharedOut) {
    Outfit o = capture(p);
    bool exact = false;
    int shared = 0;
    if (o.look < 0 && !o.kept.empty() && looks::count(p) > 0) {
        const size_t pieces = itemSet(o.kept).size();
        readLookFile();
        const uint64_t model = game::modelOf(p);
        int look = bestLook(model, o.kept, &exact, &shared);
        if (!exact && !g_looksLearned.count(model)) {
            util::notify(i18n::tr("%s: learning its model's looks (once, a few seconds)...").c_str(), pedLabel(p).c_str());
            learnLooks(p);
            look = bestLook(model, o.kept, &exact, &shared);
        }
        if (look >= 0 && alive(p)) {
            if (exact) {
                o = capture(p);  // knows the look now: what of it was taken off, and the keyed pieces on top
                if (o.look < 0) o.look = look;
            } else {
                o.look = look;   // the closest look: the pieces it doesn't have can't be put back
                o.kept.clear();
            }
            util::log("%s: %s wears %s look %d (%d of %zu pieces)", tag, pedLabel(p).c_str(), exact ? "" : "about", look, shared, pieces);
        }
    }
    if (exactOut) *exactOut = exact;
    if (sharedOut) *sharedOut = shared;
    return o;
}

bool saveNpc(const Ped& p, int slot, std::string* what) {
    std::string w;
    if (!what) what = &w;
    if (slot < 1 || slot > savedNpcSlots()) { *what = "No such slot"; return false; }
    if (!alive(p)) { *what = i18n::tr("That ped is gone"); return false; }
    bool exact = false;
    int shared = 0;
    const std::string tag = util::fmt("saved npc %d", slot);
    {
        std::string items;
        for (const Piece& q : piecesOn(p)) items += util::fmt(" %08X", q.item);
        util::log("%s: ped %llX:%llX wears%s", tag.c_str(), (unsigned long long)p.a, (unsigned long long)p.b, items.c_str());
    }
    Outfit o = npcOutfit(p, tag.c_str(), &exact, &shared);
    o.exact = everyPiece(p);  // 0.11.0: every piece, put back 1:1 after the look and keys
    if (clothesOnly()) keepClothes(p, o);  // Clothes Only: clothing and accessories only
    util::log("%s: 1:1%s: %s", tag.c_str(), o.clothes ? " (clothes only)" : "", pieceList(o.exact).c_str());
    util::Ini ini;
    ini.load(savedNpcsPath());
    ini.set(util::fmt("npc.%d", slot), modelId(p) + "|" + encode(o));
    g_npcIniAt = -1;
    if (!ini.save(savedNpcsPath(), "# Aerosine saved NPCs (Model Changer > Saved NPCs): npc.N = model|outfit, the outfit written as in outfits.ini\n")) {
        *what = i18n::tr("Couldn't write saved_npcs.ini");
        return false;
    }
    util::log("saved npc %d: %s (%s): look %d, %zu pieces, %zu look pieces off, %zu that can't be saved", slot, pedLabel(p).c_str(),
              modelId(p).c_str(), o.look, o.keys.size(), o.minus.size(), o.kept.size());
    if (o.empty()) *what = util::fmt(i18n::tr("%s, in its own look (its clothes can't be saved piece by piece)").c_str(), pedLabel(p).c_str());
    else if (o.look >= 0 && !exact && shared) *what = util::fmt(i18n::tr("%s in look %d, the closest of its looks").c_str(), pedLabel(p).c_str(), o.look);
    else if (o.look >= 0) *what = util::fmt(i18n::tr("%s in look %d").c_str(), pedLabel(p).c_str(), o.look);
    else *what = util::fmt(i18n::tr("%s with %d pieces").c_str(), pedLabel(p).c_str(), o.pieces());
    return true;
}
uint64_t savedNpcModel(int slot) { return readSavedNpc(slot, false).model; }
int testSavedNpcReads() { return g_npcIniReads; }  // the simulator
int g_npcSlots = 0;  // read once (the Peds page shows it every frame)
int savedNpcSlots() {
    if (!g_npcSlots) {
        util::Ini ini;
        ini.load(savedNpcsPath());
        g_npcSlots = std::max(kSavedNpcs, std::min(200, ini.geti("count", kSavedNpcs)));
    }
    return g_npcSlots;
}
void addSavedNpcSlots() {
    util::Ini ini;
    ini.load(savedNpcsPath());
    const int n = g_npcSlots = std::min(200, savedNpcSlots() + 10);
    ini.seti("count", n);
    g_npcIniAt = -1;
    ini.save(savedNpcsPath(), "# Aerosine saved NPCs (Model Changer > Saved NPCs): npc.N = model|outfit, the outfit written as in outfits.ini\n");
    util::notify(i18n::tr("%d Saved NPC slots").c_str(), n);
}
bool clearSavedNpc(int slot) {
    if (slot < 1 || slot > savedNpcSlots()) return false;
    util::Ini ini;
    ini.load(savedNpcsPath());
    ini.set(util::fmt("npc.%d", slot), "");
    g_npcIniAt = -1;
    return ini.save(savedNpcsPath(), "# Aerosine saved NPCs (Model Changer > Saved NPCs): npc.N = model|outfit, the outfit written as in outfits.ini\n");
}
std::string savedNpcLabel(int slot) {
    const SavedNpc s = readSavedNpc(slot);
    if (!s.model) return "";
    const std::string who = models::prettyName(peds::nameOf(s.model));
    return s.o.look >= 0 ? util::fmt(i18n::tr("%s, look %d").c_str(), who.c_str(), s.o.look) : who;
}
std::string savedNpcSummary(int slot) {
    const SavedNpc s = readSavedNpc(slot);
    if (!s.model) return "";
    const std::string who = models::prettyName(peds::nameOf(s.model));
    if (s.o.empty()) return util::fmt(i18n::tr("%s, in its own look").c_str(), who.c_str());
    if (s.o.clothes) return util::fmt(i18n::tr("%s: %d pieces, clothes only").c_str(), who.c_str(), s.o.pieces());
    if (!s.o.exact.empty()) return util::fmt(i18n::tr("%s: %d pieces, saved 1:1").c_str(), who.c_str(), int(s.o.exact.size()));
    return s.o.look >= 0 ? util::fmt(i18n::tr("%s: look %d and %d more").c_str(), who.c_str(), s.o.look, int(s.o.keys.size()))
                         : util::fmt(i18n::tr("%s: %d pieces").c_str(), who.c_str(), int(s.o.keys.size()));
}
// You become the saved person: their model (the Model Changer's way, so Restore Original Character brings you back),
// then their outfit, as wearing an Outfits slot of another model does (becomeIn).
void becomeSavedNpc(int slot) {
    const SavedNpc s = readSavedNpc(slot);
    if (!s.model) return util::notify(i18n::tr("Saved NPC %d is empty").c_str(), slot);
    keepOff("you became a saved NPC");
    if (!s.o.empty()) return becomeIn(s.model, s.o, util::fmt(i18n::tr("saved NPC %d").c_str(), slot));
    const std::string label = models::prettyName(peds::nameOf(s.model));  // saved in its model's own look
    if (!game::modelIsPed(s.model)) return util::notify("%s is not a ped model in this game build", label.c_str());
    if (game::modelOf(game::me()) == s.model)
        return util::notify(i18n::tr("You're already %s, and this slot has no look of its own: save it again (Right) to keep its look").c_str(), label.c_str());
    if (!game::setPlayerModel(s.model)) return util::notify("The game didn't switch to %s (ViceHook.log)", label.c_str());
    if (animals::controlling()) animals::becameAnimal(game::me());
    util::notify("You are now %s", label.c_str());
}
// Copy Nearest NPC (Peds): you become a copy of p, its model in what it wears, the way Become Them does it. p itself is
// left alone, so this works on a story mission's own cast too, which can't be taken over (game::npcRefused).
void becomeCopyOf(const Ped p) {
    if (!alive(p)) return util::notify("%s", i18n::tr("That ped is gone").c_str());
    const uint64_t model = game::modelOf(p);
    const std::string label = models::prettyName(peds::nameOf(model));
    if (!game::modelIsPed(model)) return util::notify("%s is not a ped model in this game build", label.c_str());
    const Outfit o = npcOutfit(p, "copy npc", nullptr, nullptr);
    keepOff("you became a copy of an NPC");
    util::log("copy npc: %s (%s): look %d, %zu pieces", pedLabel(p).c_str(), modelId(p).c_str(), o.look, o.keys.size());
    if (!o.empty()) {
        becomeIn(model, o, util::fmt(i18n::tr("a copy of %s").c_str(), label.c_str()));
    } else {
        if (!game::setPlayerModel(model)) return util::notify("The game didn't switch to %s (ViceHook.log)", label.c_str());
        if (animals::controlling()) animals::becameAnimal(game::me());
    }
    util::notify(i18n::tr("You are now a copy of %s: Restore Original Character brings you back").c_str(), label.c_str());
}
void dressSavedNpc(const Ped& p, int slot) {
    const SavedNpc s = readSavedNpc(slot);
    if (!alive(p) || game::modelOf(p) != s.model) return;
    if (s.o.empty()) {  // only its model was saved (before 0.10.1's looks, or clothes no look holds): its own look
        if (!s.o.kept.empty()) util::notify(i18n::tr("%s: this slot has no look of its own: save it again (Right) to keep its look").c_str(), pedLabel(p).c_str());
        return;
    }
    pedClothingFor(p, "");  // NPC Inspector > Clothing shows this ped, as after any spawn
    dressPedIn(p, pedLabel(p), s.o, util::fmt(i18n::tr("saved NPC %d").c_str(), slot));
}

// ---- Spawn by Hash (0.12.0): any piece by its item hash ----------------------------------------------------------
// 1 a catalog piece, 2 a piece outside the catalog (Extra Pieces), 0 unknown to Kerosene (the game may still have it).
int itemKind(uint32_t id) { return catalog(id) ? 1 : extra(id) ? 2 : 0; }
std::string itemLabel(uint32_t id) {
    if (const CatItem* c = catalog(id)) return label(*c);
    if (const ExtraItem* x = extra(id)) return xlabel(*x);
    return std::string();
}
std::string itemGroup(uint32_t id) {
    const CatItem* c = catalog(id);
    if (!c) return extra(id) ? i18n::tr("Extra Pieces") : std::string();
    return catTitle(c->cat, whoMale() != 0);
}
// Jason or Lucia you control: the Wardrobe's own path (in their wardrobe, so it stays; a piece the game won't add goes on
// their live look). Anyone else (a model you became, a spawned or selected ped): the live look, as the NPC pages do.
void wearItem(const Ped& p, uint32_t id) {
    if (!alive(p)) return util::notify("No one to dress");
    const std::string name = itemLabel(id).empty() ? util::fmt("Item %08X", id) : itemLabel(id);
    if (p == game::me() && storyPedNow(p)) {
        const ExtraItem* x = catalog(id) ? nullptr : extra(id);
        if (!x) return setPiece(id, name, true);
        const Ped sp = persPed();
        const std::string who = whoLabel();
        const uint32_t pack = x->pack;
        jobs::post("Dressing", [sp, who, id, name, pack] { wearOnPed(sp, who, id, name, false, pack); });
        return;
    }
    wearOn(p, id);
}
void takeOffItem(const Ped& p, uint32_t id) {
    if (!alive(p)) return util::notify("No one to dress");
    const std::string name = itemLabel(id).empty() ? util::fmt("Item %08X", id) : itemLabel(id);
    if (p == game::me() && storyPedNow(p)) return setPiece(id, name, false);
    pedClothingFor(p, "");
    uint32_t cat = 0;
    for (const Piece& q : piecesOn(p)) if (q.item == id) cat = q.cat;
    if (!cat) return util::notify(i18n::tr("%s isn't wearing %s").c_str(), pedLabel(p).c_str(), name.c_str());
    liveOff(id, cat, pieceName(id, cat));
}
// Pieces whose name has every word of `text` (catalog first, then Extra Pieces), at most `most`.
std::vector<std::pair<uint32_t, std::string>> findItems(const std::string& text, size_t most) {
    std::vector<std::pair<uint32_t, std::string>> out;
    const std::vector<std::string> words = searchtext::terms(searchtext::fold(util::trim(text)));
    if (words.empty()) return out;
    auto matchesLower = [&words](const std::string& l) {
        for (const std::string& w : words) if (l.find(w) == std::string::npos) return false;
        return true;
    };
    auto matches = [&](const std::string& n) { return matchesLower(searchtext::fold(n)); };
    // the catalog's names folded, kept until the language changes (0.12.0: a search went through 17,690 names)
    static std::vector<std::string> catLower;
    static std::string catLang;
    if (catLower.empty() || catLang != i18n::language()) {
        catLang = i18n::language();
        catLower.resize(size_t(kItemCount));
        for (int i = 0; i < kItemCount; ++i) catLower[size_t(i)] = searchtext::fold(label(kItems[i]));
    }
    std::set<uint32_t> seen;
    for (int i = 0; i < kItemCount && out.size() < most; ++i)
        if (matchesLower(catLower[size_t(i)]) && seen.insert(kItems[i].id).second) out.emplace_back(kItems[i].id, label(kItems[i]));
    for (int i = 0; i < kExtraCount && out.size() < most; ++i) {
        if (kExtras[i].kind == kExtraPhone || seen.count(kExtras[i].item)) continue;
        if (matchesLower(xname(i, true)) && seen.insert(kExtras[i].item).second) out.emplace_back(kExtras[i].item, xname(i));
    }
    // then the pieces of an Extra Pieces group whose name has every word ("tactical", "novelty masks")
    for (int i = 0; i < kThemeItemCount && out.size() < most; ++i) {
        const ThemeItem& t = kThemeItems[i];
        if (!matches(kThemes[t.theme]) || seen.count(t.item)) continue;
        const CatItem* c = t.extra ? nullptr : catalog(t.item);
        const ExtraItem* x = t.extra ? extra(t.item, t.pack) : nullptr;
        if ((c || x) && seen.insert(t.item).second) out.emplace_back(t.item, c ? label(*c) : xlabel(*x));
    }
    return out;
}

void testWear(uint32_t id) {
    const CatItem* c = catalog(id);
    setPiece(id, c ? label(*c) : util::fmt("%08X", id), true);
}
// Player > Armour Vest (0.11.0): whether p is Jason or Lucia (the Wardrobe's own test, by the controlled character's
// name), and one catalog piece onto any ped's live look (the NPC pages' path), without moving those pages' target.
bool isStoryCharacter(const Ped& p) { return game::exists(p) && storyPedNow(p); }
void wearOn(const Ped& p, uint32_t id) {
    if (!alive(p)) return;
    const CatItem* c = catalog(id);
    const std::string name = c ? label(*c) : util::fmt("%08X", id);
    const std::string who = pedLabel(p);
    jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [p, who, id, name] { wearOnPed(p, who, id, name); });
}
void testRemove(uint32_t id) {
    const CatItem* c = catalog(id);
    setPiece(id, c ? label(*c) : util::fmt("%08X", id), false);
}
// The simulator (#76 / #89): whether the story character's lists show a piece, with Both Genders on or off, and the
// row's name; whether a ped's lists (NPC Inspector, a model) show it for a body; whose wardrobe the menu works on.
bool testListed(uint32_t id, bool both) {
    reload();
    const bool keep = g_allGenders;
    g_allGenders = both;
    const CatItem* c = catalog(id);
    const bool r = c && fits(*c);
    g_allGenders = keep;
    return r;
}
std::string testRowName(uint32_t id, bool both) { const CatItem* c = catalog(id); return c ? label(*c) + genderTag(*c, both) : std::string(); }
bool testPedListed(uint32_t id, bool male, int key) { const CatItem* c = catalog(id); return c && genderFits(*c, male, key); }
int testWhoMale() { return whoMale(); }
// The simulator (0.11.0): extra pieces by kind, one put on Jason's or Lucia's live look by key, and a phone case.
int testExtraCount(int kind) { int n = 0; for (int i = 0; i < kExtraCount; ++i) n += kExtras[i].kind == kind; return n; }
uint32_t testExtraPick(int kind, int gender, uint32_t* pack) {
    for (int i = 0; i < kExtraCount; ++i)
        if (kExtras[i].kind == kind && kExtras[i].gender == gender) { if (pack) *pack = kExtras[i].pack; return kExtras[i].item; }
    return 0;
}
void testWearExtraStory(uint32_t item, uint32_t pack) {
    const Ped p = persPed();
    const std::string who = whoLabel(), l = itemName(item);
    jobs::post("Dressing", [p, who, item, l, pack] { wearOnPed(p, who, item, l, false, pack); });
}
void testPhoneCase(uint32_t id) { phoneCase(id, itemName(id)); }
// The simulator (0.15.5, #551): these keys put on you in one go.
void testWearKeys(std::vector<uint64_t> lo, int* on, std::vector<uint32_t>* noRoom, bool* done) {
    jobs::post("test", [=] {
        std::vector<metaped::PieceKey> k;
        for (uint64_t l : lo) { metaped::PieceKey x; x.lo = l, x.hi = 0xFF0F0401u; k.push_back(x); }
        std::vector<uint32_t> missing;
        *on = wearKeys(game::me(), k, &missing, noRoom);
        *done = true;
    });
}
// An outfit of what you wear now, with some of its items another one.
void testExactly(std::vector<std::pair<uint32_t, uint32_t>> swaps, bool* same, bool* done) {
    jobs::post("test", [=] {
        std::vector<metaped::Worn> left, want = everyPiece(game::me());
        for (metaped::Worn& x : want)
            for (const auto& [from, to] : swaps)
                if (x.item == from) { x.item = to, x.key.lo = (x.key.lo >> 32 << 32) | to; break; }
        *same = exactly(game::me(), want, "test", &left, nullptr);
        *done = true;
    });
}
// How many of these keys are in after loadAll waited up to 10 s for them.
void testLoadAll(std::vector<uint64_t> lo, int* in, bool* done) {
    jobs::post("test", [=] {
        std::vector<metaped::PieceKey> k;
        for (uint64_t l : lo) { metaped::PieceKey x; x.lo = l, x.hi = 0xFF0F0401u; k.push_back(x); }
        const std::vector<char> ok = loadAll(k, 10.0, game::me(), nullptr);
        *in = int(std::count(ok.begin(), ok.end(), char(1)));
        *done = true;
    });
}
// The simulator (0.14.1, #317): what a restart forgets: the kits pinned, the keys that didn't load, the kits that failed,
// the items that showed, and the packs pieces went on in.
void testNewSession() {
    g_pins.clear();
    g_neverLoaded.clear();
    g_kitFailed.clear();
    g_kitWorked.clear();
    for (auto& [k, st] : g_peds) st.packs.clear();
}
// Kit pins (simulator): how many kits are pinned, and whether `model` is one of them.
int testPins(uint64_t model) {
    for (const Pin& x : g_pins) if (x.model == model) return int(g_pins.size()) + 1000;
    return int(g_pins.size());
}
// The simulator (0.12.0): Jason's / Lucia's Extra Pieces (Both Genders as given): the rows of the top page (group empty)
// or of one group's page; with select, the row of that name on it is selected (its action runs). False: no such row.
int testExtraScans() { return g_extraScans; }
std::string g_testExtraFilter;  // the search the next testExtraRows group page opens with
void testExtraFilter(const std::string& f) { g_testExtraFilter = f; }
bool testExtraRows(const std::string& group, bool both, std::vector<std::string>* rows, const std::string& select) {
    const bool keep = g_allGenders;
    g_extraStory = true;
    g_allGenders = both;
    bool found = false;
    ui::push(g_extraMenu);
    int page = g_extraMenu;
    for (const ui::Item& it : ui::get(g_extraMenu).items)
        if (!group.empty() && it.label == group && it.type == ui::Type::Link) {
            if (it.fn) it.fn();
            ui::get(g_extraCat).filter = g_testExtraFilter;
            ui::push(page = g_extraCat);
            break;
        }
    if (page == g_extraCat || group.empty()) {
        for (const ui::Item& it : ui::get(page).items) {
            if (rows) rows->push_back(it.label);
            if (!select.empty() && it.label == select && it.fn && !found) found = true, it.fn();
        }
        found = found || select.empty();
    }
    if (page == g_extraCat) ui::pop();
    ui::pop();
    g_allGenders = keep;
    return found;
}
std::string testCatTitle(uint32_t id, bool male) { const CatItem* c = catalog(id); return c ? catTitle(c->cat, male) : std::string(); }
int testBehaviourCat(uint32_t id) { const CatItem* c = catalog(id); return c ? int(c->parts) - int(c->cat) : 0; }  // != 0: listed elsewhere than its type
void testTakeAll() { takeAll(); }
// 0.14.0 (#83): Wearing Now's rows ("label|value"), one selected by its label; the kept lists read again from outfits.ini
// (a game restart); one outfits.ini key.
bool testWearingNow(std::vector<std::string>* rows, const std::string& select) {
    bool found = select.empty();
    ui::push(g_wearingMenu);
    const std::vector<ui::Item> items = ui::get(g_wearingMenu).items;
    for (const ui::Item& it : items) {
        if (rows) rows->push_back(it.label + "|" + (it.value ? it.value() : std::string()));
        if (!found && it.label == select && it.fn) found = true, it.fn();
    }
    ui::pop();
    return found;
}
void testDressingReload() { for (Dressing& d : g_dressing) d = Dressing{}; }
std::string testPieceName(uint32_t id) { return pieceName(id, 0); }
std::string testOutfitsKey(const std::string& key) {
    util::Ini ini;
    ini.load(outfitsPath());
    return ini.get(key);
}
void testPutBack() { putBack(); }
// The simulator (#40): a Character Look on Jason's or Lucia's own ped from their Wardrobe page, and the look Kerosene last put on it.
void testStoryLook(int index) { g_liveMode = Live::Story; liveLook(index); }
int testStoryLastLook() { return game::exists(persPed()) ? lastLook(persPed()) : -1; }
// The simulator: page `i` of the Wardrobe opened the way its link opens it (the link's own step first; a category page on
// `catItem`'s category): Jason's or Lucia's pages, then the same pages for the ped you control as a model (and NPC
// Inspector > Clothing). False past the last page.
bool testOpenWardrobePage(int i, uint32_t catItem) {
    const CatItem* c = catalog(catItem);
    const int root = g_catMenu - 3;  // buildMenu creates Wardrobe, Clothing and Hair & Body just before Category
    const int pages[] = {root, root + 1, root + 2, g_wearingMenu, g_catMenu, g_outfitsMenu, g_storySave, g_storyDelete, g_liveLooks, g_extraMenu,
                         g_liveMenu, g_liveWearing, g_liveClothing, g_liveBody, g_liveCat, g_liveOutfits, g_outfitSave, g_outfitDelete};
    const int story = 10;  // the first live page
    if (i < 0 || i >= int(sizeof(pages) / sizeof(pages[0]))) return false;
    if (i > story) g_liveMode = Live::Self;
    if (pages[i] == g_catMenu) g_cat = c ? int(c->cat) : 0;
    if (pages[i] == g_liveCat) g_liveCatIdx = c ? int(c->cat) : 0;
    if (pages[i] == g_liveLooks) g_liveMode = Live::Story;
    if (pages[i] == g_extraMenu) g_extraStory = true;
    ui::push(pages[i]);
    return true;
}

// The restore failsafe (failsafe.cpp, 0.12.0): the Wardrobe's key builder and its 1:1 dressing.
bool buildKey(const Ped& p, uint32_t item, metaped::PieceKey* k, uint32_t style) { return builtKey(p, item, k, style); }
bool wearExactly(const Ped& p, const std::vector<metaped::Worn>& want, const std::string& who, std::vector<metaped::Worn>* left, bool face) {
    return exactly(p, want, who, left, nullptr, face);
}
// ---- Tattoo Anywhere (here_shop.cpp): the game's own Underwear outfit for the menu, your clothes back after it ----
namespace {
constexpr uint64_t kOutfitHandle = 0x0E21C2761D0FB0EBull;  // the outfit a lead keeps in a named slot (-1: none)
Ped g_shopPed{};
std::vector<metaped::Worn> g_shopBefore;  // everything on you before (empty: nothing to put back)
std::vector<metaped::Worn> g_shopMid;     // and in the underwear, as the menu opened
std::vector<metaped::Worn> g_shopWant;    // what has to be on again, worked out at the first try
std::vector<uint32_t> g_shopByMenu;       // clothes the menu itself put on you since (its own pants): never yours to keep
int g_shopLead = -1, g_shopTries = 0;
bool g_shopLook = false;  // undressed in a look of Wear Their Look (else they were themselves)
bool shopUndressed(int w) { return !g_shopBefore.empty() && g_shopLead == w; }  // the other lead's changes don't wait for it
double g_shopNext = 0;     // it didn't work yet, or you're someone else now: again then
bool g_shopWaited = false;  // you were someone else meanwhile
void shopNoteByMenu();
void shopIs(const Ped& p, const std::vector<metaped::Worn>& before) {
    g_shopPed = p;
    g_shopLead = game::lead();
    g_shopLook = wearlook::lookOn(p);
    g_shopBefore = before;
    g_shopByMenu.clear();
    shopNoteByMenu();
    tattoos::forget(g_shopLead);
    g_shopWant.clear();
    g_shopTries = 0;
    g_shopNext = 0;
    g_shopWaited = false;
}
// The same for the next copy of Kerosene, should a reload come before your clothes are back.
struct ShopNote { uint32_t size, before, mid; int lead; uint64_t ctl; Ped ped; metaped::Worn pieces[256]; };
ShopNote* shopNote() {
    static ShopNote* const n = static_cast<ShopNote*>(util::keptMemory(L"tattoohere", sizeof(ShopNote)));
    return n;
}
void shopNoteWrite() {
    ShopNote* n = shopNote();
    if (!n) return;
    n->size = 0;  // valid only once it's whole
    if (g_shopBefore.empty() || g_shopBefore.size() + g_shopMid.size() > std::size(n->pieces)) return;
    n->before = uint32_t(g_shopBefore.size());
    n->mid = uint32_t(g_shopMid.size());
    n->ctl = 0;
    n->ped = g_shopPed;
    n->lead = g_shopLead;
    std::copy(g_shopMid.begin(), g_shopMid.end(), std::copy(g_shopBefore.begin(), g_shopBefore.end(), n->pieces));
    n->size = sizeof(ShopNote);
}
// Beside it and not in it: a note a copy without these wrote still counts.
struct ByMenuNote { uint32_t size, n, items[32]; };
ByMenuNote* byMenuNote() {
    static ByMenuNote* const n = static_cast<ByMenuNote*>(util::keptMemory(L"tattoohere.menu", sizeof(ByMenuNote)));
    return n;
}
void shopNoteByMenu() {
    ByMenuNote* n = byMenuNote();
    if (!n) return;
    n->size = 0;
    n->n = uint32_t((std::min)(g_shopByMenu.size(), std::size(n->items)));
    std::copy_n(g_shopByMenu.begin(), n->n, n->items);
    n->size = sizeof(ByMenuNote);
}
void shopNoteDone() { if (ShopNote* n = shopNote()) n->size = 0; }
bool dressing(const metaped::Worn& x) { return metaped::covers(x.cat) || (metaped::listable(x.cat) && !metaped::hair(x.cat)); }
bool holds(const std::vector<metaped::Worn>& v, uint32_t item) {
    return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& x) { return x.item == item; });
}
std::vector<lookguard::Piece> pieces(const std::vector<metaped::Worn>& v) {  // (a piercing is the shop's to take off, whatever else you wear comes back)
    std::vector<lookguard::Piece> out;
    for (const auto& x : v) if (x.item) out.push_back({x.item, metaped::covers(x.cat), dressing(x) && metaped::name(x.cat).find("piercing") == std::string::npos});
    return out;
}
std::string itemsText(const std::vector<uint32_t>& v) {
    std::string s;
    for (const uint32_t i : v) s += util::fmt(" %08X", i) + (catalog(i) ? "(" + itemName(i) + ")" : "");
    return s;
}
}  // namespace
// The game's own pieces hold no whole key in their record, but the record starts with the item and the pack (its version: Jason's
// shirt F656C40F is patterned, open and hangs out; built in the default pack it came back plain, buttoned and tucked in).
// So what you wore is kept with a key in its own pack.
std::vector<metaped::Worn> keyedPieces(const Ped& p, bool quiet) {
    std::vector<metaped::Worn> v = everyPiece(p);
    std::vector<metaped::RawPiece> raw;
    if (!metaped::rawPieces(p, &raw)) return v;
    std::string own;
    for (auto& x : v) {
        if (!x.item || x.keyAt >= 0 || metaped::buildPart(x.cat)) continue;
        for (const auto& r : raw) {
            uint32_t item = 0, pack = 0;
            if (r.item != x.item || r.cat != x.cat || !r.haveRecord) continue;
            memcpy(&item, r.record, 4);
            memcpy(&pack, r.record + 4, 4);
            metaped::PieceKey k;
            if (item != x.item || !pack || pack == 0x44E21C90u || !metaped::pieceKey(p, x.item, &k, nullptr, pack)) break;
            x.key = k;
            x.keyAt = 0;
            own += util::fmt(" %s:%08X in %08X", metaped::name(x.cat).c_str(), x.item, pack);
            break;
        }
    }
    if (!own.empty() && !quiet) util::log("wardrobe: shop: your versions kept:%s", own.c_str());
    return v;
}
void shopMenuIs(uint64_t ctl) { if (ShopNote* n = shopNote()) n->ctl = ctl; }
bool shopLeft(uint64_t* ctl) {
    const ShopNote* n = shopNote();
    if (!n || n->size != sizeof(ShopNote) || !n->before || n->before + n->mid > std::size(n->pieces)) return false;
    g_shopPed = n->ped;
    g_shopLead = n->lead;
    g_shopLook = wearlook::lookOn(n->ped);
    g_shopBefore.assign(n->pieces, n->pieces + n->before);
    g_shopMid.assign(n->pieces + n->before, n->pieces + n->before + n->mid);
    g_shopByMenu.clear();
    if (const ByMenuNote* b = byMenuNote(); b && b->size == sizeof(ByMenuNote) && b->n <= std::size(b->items)) g_shopByMenu.assign(b->items, b->items + b->n);
    *ctl = n->ctl;
    return true;
}
std::string pieceName(uint32_t item) { const CatItem* c = catalog(item); return c ? kStr[c->name] : std::string(); }
// Without the outfit: every piece that covers the body off, nothing else changed. False: they stay, and you have them all again.
bool shopBare(const Ped& p, const std::vector<metaped::Worn>& before, const char* why) {
    util::log("wardrobe: shop: %s: your clothes come off instead", why);
    shopIs(p, before);
    wearlook::hold(true);
    shopNoteWrite();
    std::vector<uint32_t> cats, off;
    const auto covering = [&] {
        off.clear();
        cats.clear();
        if (!metaped::read(p, &cats, nullptr)) return false;
        for (const uint32_t c : cats) if (metaped::covers(c)) off.push_back(c);
        return true;
    };
    bool bare = false;
    for (int go = 0; go < 3 && !bare; ++go) {
        if (!covering()) { WAIT(200); continue; }
        if (!off.empty()) metaped::remove(p, off, nullptr);
        for (int i = 0, still = 0; i < 16 && still < 3; ++i) {  // off, and nothing back for 0.15 s
            WAIT(50);
            still = covering() && off.empty() ? still + 1 : 0;
            bare = still >= 3;
        }
    }
    if (!bare) {
        util::log("wardrobe: shop: these stay on: %s", metaped::list(off).c_str());
        shopDressed();
        return false;
    }
    g_shopMid = everyPiece(p);
    shopNoteWrite();
    util::log("wardrobe: shop: your clothes are off, %zu of %zu pieces left", g_shopMid.size(), before.size());
    return true;
}
bool shopUnderwear() {  // worker fiber; true: the outfit is on (otherwise you keep your clothes)
    if (!g_shopBefore.empty()) shopDressed();  // still from the last time
    if (!g_shopBefore.empty()) return util::log("%s", "wardrobe: shop: your clothes from before aren't back yet"), false;
    tattoos::forget(game::lead());
    const Ped p = game::me();
    g_shopMid.clear();
    if (!alive(p)) return false;
    const std::vector<metaped::Worn> before = keyedPieces(p);
    std::vector<metaped::Component> from, now;
    if (before.empty() || !metaped::look(p, &from, nullptr)) return util::log("%s", "wardrobe: shop: what you wear isn't readable"), false;
    // In someone's look (its head and body aren't yours, the dressing would build yours) or without that outfit: the clothes just come off.
    if (wearlook::lookOn(p)) return shopBare(p, before, "a look is on");
    if (!metaped::canDress(nullptr)) return shopBare(p, before, "the game's dressing can't be used");
    // Each lead keeps an Underwear outfit of their own (shared 4F74FE, 4A3AEC: the slot's name is the text "Underwear"); the
    // game's own call puts a kept outfit on, clothes and all in one go (3B13D5CD does it with flags 128).
    const int lead = game::lead();  // who you are, not whom the wardrobe's Character row is set to
    if (lead != 0 && lead != 1) return false;
    const int handle = vh::invoke<int>(kOutfitHandle, lead == 1 ? kJason : kLucia, lead == 1 ? 0x1116FCCBu : 0x89DB5AECu);
    util::log("wardrobe: shop: the Underwear outfit's handle %08X", uint32_t(handle));
    std::vector<uint32_t> kept;
    if (!handle || handle == -1 || !metaped::outfitItems(handle, &kept)) return shopBare(p, before, "the game keeps no Underwear outfit");
    // Jason's holds running shorts, as the game made it: plain black boxers instead, unless the player has put underwear in there.
    // The outfit itself stays as it is, and comes on should the boxers not.
    std::vector<uint32_t> own;
    constexpr uint32_t kBoxers = 0x2CB60E3Bu;  // ribbed black, a white word on the waistband
    if (lead == 1 && npcClothes::has(kBoxers) && std::none_of(kept.begin(), kept.end(), [](uint32_t it) { const CatItem* c = catalog(it); return c && std::string(kCats[c->cat].name).rfind("Bikini Bottoms", 0) == 0; })) {
        own = kept;
        kept = {kBoxers};
    }
    std::string ids;
    for (uint32_t it : kept) ids += util::fmt(" %08X", it) + (catalog(it) ? "(" + itemName(it) + ")" : "");
    util::log("wardrobe: shop: the Underwear outfit holds %zu items:%s", kept.size(), ids.c_str());
    shopIs(p, before);
    wearlook::hold(true);
    shopNoteWrite();
    {  // the pieces loaded first, while you still stand there dressed: the change itself is short then
        std::vector<metaped::PieceKey> keys;
        for (const uint32_t it : kept) {
            metaped::PieceKey k;
            if (metaped::pieceKey(p, it, &k)) keys.push_back(k);
        }
        for (int i = 0; i < 30 && std::any_of(keys.begin(), keys.end(), [](const metaped::PieceKey& k) { return metaped::pieceLoaded(k) != 1; }); ++i) {
            if (i % 10 == 0) for (const auto& k : keys) metaped::requestPiece(k, nullptr);
            WAIT(50);
        }
    }
    ENTITY::SET_ENTITY_VISIBLE(p, FALSE);  // shown again with it on, or with your clothes back
    // The game's own apply call (0x445E49C55E96BD9E) answers yes and changes nothing out here, so the outfit's pieces are
    // dressed by the game's dressing: without its shoes (leg and foot tattoos).
    kept.erase(std::remove_if(kept.begin(), kept.end(), [](uint32_t it) { const CatItem* c = catalog(it); return c && std::string(kCats[c->cat].name).find("hoes") != std::string::npos; }), kept.end());
    std::string why;
    const metaped::StripResult strip = metaped::plan(metaped::cats(from), true);
    if (!strip.requested.empty()) metaped::remove(p, strip.requested, nullptr);
    WAIT(100);
    metaped::look(p, &from, nullptr);
    std::vector<metaped::Worn> on;
    const auto allOn = [&] { return !kept.empty() && std::all_of(kept.begin(), kept.end(), [&](uint32_t it) { return holds(on, it); }); };
    // A piece the game still has to load can miss the first dressing (once in four): looked at again, then once more.
    for (int go = 0; go < 6 && !allOn(); ++go) {
        if (go == 3 && !own.empty()) { util::log("%s", "wardrobe: shop: the boxers don't go on: the game's own shorts"); kept = own; }
        if (go) { util::log("wardrobe: shop: the Underwear outfit again (%d)", go + 1); metaped::look(p, &from, nullptr); }
        std::vector<uint32_t> over;  // 0.15.5 (#551): someone full of tattoos: what the build has no room for goes on by hand
        if (!metaped::dress(p, kept, &why, &over)) { util::log("wardrobe: shop: the Underwear outfit didn't go on: %s", why.c_str()); WAIT(200); on = everyPiece(p); continue; }
        const double asked = util::now();
        wearLeft(p, over, asked);
        if (metaped::fullAt() >= asked) { on = everyPiece(p); break; }  // no try after this one has more room
        std::vector<metaped::Component> last = from;
        for (int i = 0, still = 0; i < (go == 0 ? 6 : go < 3 ? 12 : 40) && still < 2; ++i) {  // on, and nothing changed any more for 0.1 s
            WAIT(50);
            on = everyPiece(p);
            if (!metaped::look(p, &now, nullptr)) break;
            still = allOn() && !metaped::differs(last, now) ? still + 1 : 0;
            last = now;
        }
    }
    // The outfit's pieces must all be on, or you keep your clothes. The dressing fills what the outfit leaves open with your own
    // (Jason's is a pair of shorts: his shirt and shoes came with it), those come off.
    if (!allOn()) {
        const bool off = shopBare(p, before, "the Underwear outfit isn't on");
        ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
        return off;
    }
    const size_t filled = on.size();
    on.erase(std::remove_if(on.begin(), on.end(), [&kept](const metaped::Worn& x) {
        return metaped::covers(x.cat) && std::find(kept.begin(), kept.end(), x.item) == kept.end(); }), on.end());
    // what a dressing leaves out and isn't clothing (tattoos, make-up, nails, hair colour, piercings): on again
    std::vector<metaped::Worn> want = on;
    for (const auto& x : before)
        if (!metaped::covers(x.cat) && !holds(on, x.item) && !(dressing(x) && metaped::name(x.cat).find("piercing") == std::string::npos)) want.push_back(x);
    if (want.size() != filled || filled != on.size()) { std::vector<metaped::Worn> left; exactly(p, want, whoLabel(), &left); }
    g_shopMid = everyPiece(p);
    shopNoteWrite();
    std::string wears;
    for (const auto& x : g_shopMid) if (dressing(x)) wears += util::fmt(" %s:%08X", metaped::name(x.cat).c_str(), x.item);
    util::log("wardrobe: shop: the Underwear outfit is on:%s", wears.c_str());
    ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
    return true;
}
// After shopUnderwear, before the menu opens: the menu builds its copy of you anew with every piece it shows, so a hairstyle put on
// that copy flickered. From your own look it comes with every build.
bool shopHairUp(uint32_t (*pick)(uint32_t), uint32_t (*tie)(uint32_t)) {
    const Ped p = game::me();
    if (!alive(p) || wearlook::lookOn(p)) return false;
    if (!g_shopBefore.empty() && g_shopLead != game::lead()) return false;  // the other lead's clothes still wait: this hair couldn't be put back
    const std::vector<metaped::Worn> now = keyedPieces(p);
    const auto own = std::find_if(now.begin(), now.end(), [](const metaped::Worn& x) { return x.item && x.cat == 0x864B03AEu; });  // hair
    if (own == now.end()) return false;
    metaped::PieceKey k;
    const auto load = [&k] {
        for (int i = 0; i < 60 && metaped::pieceLoaded(k) != 1; ++i) {
            if (i % 10 == 0) metaped::requestPiece(k, nullptr);
            WAIT(50);
        }
        return metaped::pieceLoaded(k) == 1;
    };
    const uint32_t tied = tie(own->item);
    // yours, tied back: the same item in another pack, so its own key brings it back (shopDressed)
    if (tied && (own->keyAt >= 0 || builtKey(p, own->item, &k, styleOf(*own))) && uint32_t((own->keyAt >= 0 ? own->key : k).lo >> 32) != tied &&
        metaped::pieceKey(p, own->item, &k, nullptr, tied) && load()) {
        if (g_shopBefore.empty()) { shopIs(p, now); wearlook::hold(true); }
        const bool sent = metaped::wearPiece(p, k);
        WAIT(300);
        g_shopMid = everyPiece(p);
        shopNoteWrite();
        const bool on = sent && holds(g_shopMid, own->item);
        util::log("wardrobe: shop: your hair %08X tied back for the menu: %s", own->item, on ? "on" : "NOT on");
        if (on) return true;
    }
    const uint32_t up = pick(own->item);
    if (!up || up == own->item || !metaped::pieceKey(p, up, &k)) return false;
    if (own->keyAt < 0 && !builtKey(p, own->item, &k, styleOf(*own))) return util::log("wardrobe: shop: your hair %08X has no key: it stays", own->item), false;  // it couldn't be put back
    if (!metaped::pieceKey(p, up, &k)) return false;
    if (!load()) return util::log("wardrobe: shop: hairstyle %08X didn't load", up), false;
    if (g_shopBefore.empty()) { shopIs(p, now); wearlook::hold(true); }
    const bool sent = metaped::wearPiece(p, k);
    bool on = false;
    for (int i = 0; i < 30 && sent && !on; ++i) { WAIT(50); on = holds(everyPiece(p), up); }
    g_shopMid = everyPiece(p);
    shopNoteWrite();
    util::log("wardrobe: shop: hair up for the menu: %08X (yours %08X): %s", up, own->item, on ? "on" : "NOT on");
    return on;
}
// The game wrote your look into the save while the menu ran: without shoes and with the menu's hairstyle, and so you stood there after a
// load. What you wear again now is written there as every other change (Keep Changes in Save).
void shopKept(const Ped& p) {
    const int w = game::lead();
    if (w < 0 || w > 1 || wearlook::lookOn(p)) return;
    if (!g_savePending[w]) keepLog("%s changed (a Here menu closed): kept for the save once it settles", w == 1 ? "Jason" : "Lucia");
    g_saveForced[w] = true;
    g_savePending[w] = true;
    g_saveDue[w] = util::now() + kSaveSettle;
}
// Your hair was only tied back: the same item, so nothing below misses it. Its own key lets it down again.
// False: it's still tied back.
bool shopHairDown(const Ped& p, const std::vector<metaped::Worn>& before, const std::vector<metaped::Worn>& mid) {
    bool down = true;
    const std::vector<metaped::Worn> now = keyedPieces(p, true);
    for (metaped::Worn x : before) {
        if (x.cat != 0x864B03AEu || !x.item || !holds(mid, x.item) || !holds(now, x.item)) continue;
        if (x.keyAt < 0 && !builtKey(p, x.item, &x.key, styleOf(x))) continue;
        const auto on = std::find_if(now.begin(), now.end(), [&x](const metaped::Worn& y) { return y.item == x.item; });
        if (on->keyAt >= 0 && on->key.lo == x.key.lo) continue;  // as it was
        for (int i = 0; i < 60 && metaped::pieceLoaded(x.key) != 1; ++i) {
            if (i % 10 == 0) metaped::requestPiece(x.key, nullptr);
            WAIT(50);
        }
        const bool put = metaped::wearPiece(p, x.key);
        bool is = false;
        for (int i = 0; i < 20 && put && !is; ++i) {
            WAIT(50);
            for (const auto& y : keyedPieces(p, true)) is = is || (y.item == x.item && (y.keyAt < 0 || y.key.lo == x.key.lo));
        }
        util::log("wardrobe: shop: your hair %08X down again: %s", x.item, is ? "ok" : put ? "it didn't take" : "FAILED");
        down = down && is;
    }
    return down;
}
// They still wear what the menu dressed them in, and no other clothes: nobody (the game, a mission, you) dressed them since.
bool stillUndressed(const std::vector<metaped::Worn>& now) {
    std::vector<uint32_t> want;
    for (const auto& x : g_shopWant) want.push_back(x.item);
    return lookguard::undressed(pieces(now), pieces(g_shopMid), want, g_shopByMenu);
}
std::vector<uint32_t> shopExtras(const std::vector<metaped::Worn>& w) {
    if (g_shopBefore.empty() || g_shopLead != game::lead()) return {};
    return lookguard::extras(pieces(g_shopBefore), pieces(g_shopMid), pieces(w));
}
void shopNoteExtras(const std::vector<uint32_t>& items) {
    if (g_shopBefore.empty() || g_shopLead != game::lead()) return;
    std::vector<uint32_t> fresh;
    for (const uint32_t i : items)
        if (i && !holds(g_shopMid, i) && std::find(g_shopByMenu.begin(), g_shopByMenu.end(), i) == g_shopByMenu.end()) g_shopByMenu.push_back(i), fresh.push_back(i);
    if (fresh.empty()) return;
    shopNoteByMenu();
    util::log("wardrobe: shop: the menu's own clothes, not kept:%s", itemsText(fresh).c_str());
}
// Worker fiber: the menu's clothes off p, should any still be on. Never one you had on before it. False: one is still on.
bool shopExtrasOff(const Ped& p) {
    std::vector<uint32_t> on;
    for (int go = 0; go < 3; ++go) {
        on.clear();
        for (const auto& x : everyPiece(p))
            if (std::find(g_shopByMenu.begin(), g_shopByMenu.end(), x.item) != g_shopByMenu.end() && !holds(g_shopBefore, x.item)) on.push_back(x.item);
        if (on.empty()) return true;
        util::log("wardrobe: shop: the menu's clothes off you:%s", itemsText(on).c_str());
        for (const uint32_t i : on) metaped::removeItem(p, i, nullptr);
        WAIT(250);
    }
    return false;
}
// Worker fiber: dressed by someone since the menu, but the menu's clothes are still among that: off, and yours for the same places back on
// unless something else is there by now.
bool shopExtrasSwap(const Ped& p, const std::vector<metaped::Worn>& now) {
    const auto menus = [](uint32_t i) { return !holds(g_shopBefore, i) && std::find(g_shopByMenu.begin(), g_shopByMenu.end(), i) != g_shopByMenu.end(); };
    uint32_t bare = 0, filled = 0;
    for (const auto& x : now) {
        if (menus(x.item)) bare |= placesOf(x.item).places;
        else if (metaped::covers(x.cat) && !holds(g_shopMid, x.item)) filled |= placesOf(x.item).places;
    }
    if (std::none_of(now.begin(), now.end(), [&](const metaped::Worn& x) { return menus(x.item); })) return true;
    std::vector<metaped::Worn> want, left;
    uint32_t back = 0;
    for (const auto& x : g_shopBefore) {
        const uint32_t at = metaped::covers(x.cat) ? placesOf(x.item).places : 0;
        if (holds(now, x.item) || !(at & bare) || (at & filled)) continue;
        want.push_back(x);
        back |= at;
    }
    for (const auto& x : now)
        if (!menus(x.item) && !(metaped::covers(x.cat) && holds(g_shopMid, x.item) && (placesOf(x.item).places & back))) want.push_back(x);
    exactly(p, want, whoLabel(), &left);
    return shopExtrasOff(p);
}
bool shopAway() { return !g_shopBefore.empty() && shopUndressed(game::lead()); }  // (asked every frame: the game only when there is something)
void shopOwe() { if (!g_shopBefore.empty() && g_shopNext <= 0) g_shopNext = util::now(); }
bool shopOwed(double now) { return shopAway() && g_shopNext > 0 && now >= g_shopNext; }  // (someone else now: they wait until you're back)
void shopDressed() {  // worker fiber: the clothes from before, with whatever the shop changed (new tattoos, piercings, grills) kept
    if (g_shopBefore.empty()) return;
    // What you wore is kept until it's on again: until then the next copy, or shopOwed a few seconds later, does it (again).
    const auto over = [] {
        wearlook::hold(false);
        tattoos::forget(g_shopLead);
        g_shopByMenu.clear();
        g_shopBefore.clear();
        g_shopMid.clear();
        g_shopWant.clear();
        g_shopNext = 0;
        shopNoteDone();
    };
    const Ped p = game::me();
    const bool lead = alive(p) && game::lead() == g_shopLead && !STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS();
    if (!lead) {
        if (!g_shopWaited) util::log("%s", "wardrobe: shop: someone else now: the clothes wait");
        g_shopWaited = true;
        g_shopNext = util::now() + 3.0;
        return;
    }
    if (!ENTITY::IS_ENTITY_VISIBLE(p)) ENTITY::SET_ENTITY_VISIBLE(p, TRUE);
    // Head and body first, should the menu have left you without them (failsafe.cpp, Shop)
    if (!failsafe::shopMend()) util::log("%s", "wardrobe: shop: your head or body isn't back yet");
    const std::vector<metaped::Worn> before = g_shopBefore, mid = g_shopMid, now = everyPiece(p);
    if (now.empty()) {  // mid-rebuild
        g_shopNext = util::now() + 1.0;
        return;
    }
    const bool first = !g_shopWaited && weatherfix::missionNow() != 1;
    // right as the menu closed, clothes over the underwear are still its own; at a later try the game or you could have put them on
    if (first && g_shopTries == 0 && p == g_shopPed) shopNoteExtras(shopExtras(now));
    if (lookguard::clothes(lead, first, p == g_shopPed, stillUndressed(now)) == lookguard::Clothes::Nothing) {
        util::log("%s", "wardrobe: shop: dressed since the menu: nothing to put back");
        if (weatherfix::missionNow() == 1 || shopExtrasSwap(p, now)) shopKept(p);
        else util::log("%s", "wardrobe: shop: the menu's clothes are still on: not written for the save");
        return over();
    }
    {   // Worked out anew at every try: the menu can have been open again since the last one.
        const bool begun = !g_shopWant.empty();
        // A look the shop left without a head or a body isn't what you chose: everything from before comes back, but what you took off.
        const bool broken = !begun && !failsafe::shopWhole();
        if (broken) util::log("wardrobe: shop: you fell apart, %zu of %zu pieces left on you: all of them back", now.size(), before.size());
        std::vector<uint32_t> had, off;
        for (const auto& x : g_shopWant) had.push_back(x.item);
        const std::vector<uint32_t> on = tattoos::onNow(g_shopLead);
        std::set<uint32_t> taken;  // the slots of what you put on: nothing from before goes on beside it
        for (const uint32_t i : on) {
            std::vector<uint32_t> slots;
            const auto y = std::find_if(now.begin(), now.end(), [i](const metaped::Worn& x) { return x.item == i; });
            tattoos::conflicts(y != now.end() ? y->cat : tattoos::slotOf(i), &slots);
            taken.insert(slots.begin(), slots.end());
        }
        for (const auto* v : {&before, &now, static_cast<const std::vector<metaped::Worn>*>(&g_shopWant)})
            for (const auto& x : *v)
                if (tattoos::isOff(g_shopLead, x.item) || (tattoos::bodyArt(x.cat) && taken.count(x.cat) && !holds(now, x.item) &&
                                                          std::find(on.begin(), on.end(), x.item) == on.end())) off.push_back(x.item);
        const std::vector<metaped::Worn> last = g_shopWant;
        g_shopWant.clear();
        for (const uint32_t i : lookguard::wanted(had, pieces(before), pieces(mid), pieces(now), !begun, broken, off, on)) {
            metaped::Worn y{};
            for (const auto* v : {&last, &before, &now})
                if (const auto x = std::find_if(v->begin(), v->end(), [i](const metaped::Worn& z) { return z.item == i; }); !y.item && x != v->end()) y = *x;
            if (!y.item) y.item = i, y.cat = tattoos::slotOf(i);
            g_shopWant.push_back(y);
        }
        if (!off.empty()) util::log("wardrobe: shop: stays off:%s", itemsText(off).c_str());
    }
    const std::vector<metaped::Worn> want = g_shopWant;
    const auto fresh = std::count_if(want.begin(), want.end(), [&before](const metaped::Worn& x) { return !holds(before, x.item); });
    const bool dressed = std::any_of(before.begin(), before.end(), [&](const metaped::Worn& x) { return metaped::covers(x.cat) && !holds(now, x.item); });
    // A look's own clothes can be pieces the game knows only as part of that look: it goes on again as a whole first.
    const bool look = g_shopLook && wearlook::lookOn(p);
    struct OwnBack { OwnBack(bool on) { g_ownBack = on; } ~OwnBack() { g_ownBack = false; } } ownBack(!look);
    if (dressed && look) util::log("wardrobe: shop: the look on again as a whole: %d", wearlook::dressAgain(p) ? 1 : 0);
    bool hair = shopHairDown(p, before, mid);
    std::vector<metaped::Worn> left;
    bool ok = exactly(p, want, whoLabel(), &left);
    util::log("%s", "wardrobe: shop: your pieces on again");
    // The game works out what the clothes hide of the body only when it builds a whole look: put back piece by piece, there was a gap
    // between Jason's shirt and trousers. So the look is built again from what you wear now, and checked.
    std::vector<metaped::Component> from, built;
    if (dressed && !look && metaped::look(p, &from, nullptr) && metaped::rebuild(p, nullptr)) {
        settle(p, from, &built, 70);  // (checked piece by piece right after)
        ok = exactly(p, want, whoLabel(), &left);
        util::log("wardrobe: shop: your look built again as a whole: %zu components before, %zu after", from.size(), built.size());
        hair = shopHairDown(p, before, mid);  // (nothing to do when it's down)
    }
    const bool whole = failsafe::shopWhole();
    util::log("wardrobe: shop: your clothes back: %s, %zu wanted (%d new from the shop), %zu left%s%s", ok ? "ok" : "not all", want.size(), int(fresh), left.size(),
              hair ? "" : ", your hair still tied back", whole ? "" : ", your head or body missing");
    ok = ok && hair && whole;
    if (ok) {
        over();
        shopKept(p);
        return;
    }
    if (++g_shopTries < 4) { g_shopNext = util::now() + 3.0; return; }
    const bool mine = shopExtrasOff(p);
    if (!mine) util::log("%s", "wardrobe: shop: the menu's clothes are still on: not written for the save");
    over();
    if (whole && mine) shopKept(p);  // what did come back: the game may keep them undressed
    util::notify("%s", i18n::tr(!whole ? "Your head or body didn't come back. Before you save: Model Changer > Restore Character"
                                : hair ? "Some of your clothes didn't come back. Put on an outfit in the wardrobe"
                                       : "Your hairstyle didn't come back. Pick it again in the Wardrobe").c_str());
}
// 0.14.5, lab beards (worker fiber): every Facial Hair item, read off a hidden ped of the lead's model as a pick would
// (beardFor), and each of its pieces' keys for their body; nothing goes on them. One "lab: beards:" line per item.
std::string beardsLab() {
    const Ped p = storyPed();
    if (!alive(p)) return "beards: not Jason or Lucia now";
    int items = 0, ok = 0;
    for (int i = 0; i < kItemCount; ++i) {
        if (!isFacialHair(kItems[i].id)) continue;
        ++items;
        const uint32_t id = kItems[i].id;
        std::string why, parts;
        std::vector<metaped::Worn> pieces;
        bool good = beardFor(p, id, &pieces, &why);
        for (const metaped::Worn& x : pieces) {
            metaped::PieceKey k;
            std::string w;
            const bool keyed = metaped::pieceKey(p, x.item, &k, &w);
            good = good && keyed;
            parts += (parts.empty() ? "" : " ") + beardList({x}) + (keyed ? "" : " (NO KEY: " + w + ")");
        }
        ok += good ? 1 : 0;
        util::log("lab: beards: %s %08X (%s): %s", good ? "ok  " : "FAIL", id, itemName(id).c_str(), good ? parts.c_str() : (why.empty() ? parts : why).c_str());
    }
    return util::fmt("beards: %d of %d Facial Hair items go on %s", ok, items, whoName());
}
}  // namespace wardrobe
#ifdef KEROSENE_FULLTEST
// ---- The 64-piece test's side (fulltest.cpp): lab builds and the simulator only ------------------------------------------
namespace fulltest {
using namespace wardrobe;
std::vector<Choice> choices(const Ped& p) {
    std::vector<Choice> tattoos, small, out;
    if (!reload()) return out;
    const int body = metaped::bodyGender(p);
    int seen = 0;
    const auto take = [&](const CatItem& c, bool tattoo, std::vector<Choice>* to) {
        if (++seen % 64 == 0) WAIT(0);
        if (genderFits(c, whoMale(), g_storyKey) && metaped::itemFits(c.id, body) == 1) to->push_back({c.id, tattoo, partsOf(c.id), 0});
    };
    // What they own and don't wear first: only those go on through the wardrobe. Then a few of each category, of different kinds.
    for (const char* name : {"Rings", "Bracelets", "Watches", "Necklaces & Chains", "Headphones & Earbuds", "Glasses", "Gloves", "Hats & Caps", "Bags"})
        for (const bool mine : {true, false}) {
            int n = 0;
            for (const CatItem& c : kItems) {
                if (strcmp(kCats[c.parts].name, name) != 0) continue;
                const Owned* o = owned(c.id);
                if ((o && !o->worn) != mine || (o && o->worn)) continue;
                const size_t was = small.size();
                take(c, false, &small);
                if (small.size() > was && ++n >= 6) break;
            }
        }
    // Tattoos: three for each place, as the game says where one goes (in game, 2026-12-29: picked without it they had 19 places, and took each
    // other's: 60 pieces, never more). The places that get along with the most others first; what they own first in each.
    std::map<uint32_t, std::vector<Choice>> at;
    for (const bool mine : {true, false})
        for (const CatItem& c : kItems) {
            if (strcmp(kCats[c.cat].name, "Tattoos") != 0) continue;
            const Owned* o = owned(c.id);
            if ((o != nullptr) != mine || (o && o->worn)) continue;
            uint32_t slot = ::tattoos::slotOf(c.id);
            if (!::tattoos::is(slot)) slot = 0;
            std::vector<Choice>& v = at[slot];
            const size_t was = v.size();
            if (was >= (slot ? 3u : 40u)) continue;
            take(c, true, &v);
            if (v.size() == was || !slot) continue;
            v.back().slot = slot;
            ::tattoos::conflicts(slot, &v.back().parts);
        }
    std::vector<const std::vector<Choice>*> places;
    for (const auto& [slot, v] : at) if (slot && !v.empty()) places.push_back(&v);
    std::stable_sort(places.begin(), places.end(), [](const auto* a, const auto* b) { return a->front().parts.size() < b->front().parts.size(); });
    for (size_t i = 0; i < 3; ++i)
        for (const auto* v : places) if (i < v->size()) tattoos.push_back((*v)[i]);
    if (at.count(0)) tattoos.insert(tattoos.end(), at[0].begin(), at[0].end());
    util::log("fulltest: %zu tattoos for %zu places, %zu more with no known place, %zu accessories", tattoos.size() - (at.count(0) ? at[0].size() : 0), places.size(),
              at.count(0) ? at[0].size() : size_t(0), small.size());
    for (size_t i = 0; i < std::max(small.size(), tattoos.size()); ++i) {
        if (i < small.size()) out.push_back(small[i]);
        if (i < tattoos.size()) out.push_back(tattoos[i]);
    }
    return out;
}
int wear(const Ped& p, const std::vector<metaped::PieceKey>& keys, std::vector<uint32_t>* missing, std::vector<uint32_t>* noRoom) {
    return wearKeys(p, keys, missing, noRoom);
}
void backOn(const metaped::Worn& piece) { wearingOn(piece, itemName(piece.item)); }
bool nothingOff(int w) {
    const Dressing& d = dressing(w == 1 ? 1 : 2);
    return d.off.empty() && d.undressed.empty() && d.set.empty() && !g_keptBare[w == 1 ? 1 : 2] && !clothesOnly();
}
bool ownOutfit(const Ped& p, uint32_t character, uint32_t held, std::string* how) {
    const uint32_t name = uint32_t(vh::invoke<int>(0x191BF9A5317725A0ull, character, FALSE));
    g_testDone = true;
    bool ok = keepInSave(p, character, how);
    g_testDone = false;
    if (ok && held != name) {  // the one it holds isn't the one it says they have on: that one too
        const int look = vh::invoke<int>(0xF3C87E2F9F2FF6B1ull);
        ok = vh::invoke<BOOL>(0x01905CE10F8F2159ull, p, look) && vh::invoke<BOOL>(0xFE3B247C095DE5E5ull, character, look, held);
        vh::invoke<void>(0x8D7FC24751107432ull, look);
    }
    *how = util::fmt("%s (on them: outfit %08X)", ok ? "ok" : how->empty() ? "the game has no such outfit of theirs" : how->c_str(), name);
    return ok;
}
void keepState(const Ped& p, bool back) {
    static PedState was;  // (after a reload there is none: this copy remembers nothing of the test's either)
    static Live mode = Live::Self;
    if (!back) {
        was = stateOf(p);
        mode = g_liveMode;
        return;
    }
    if (was.ped == p) stateOf(p) = was, g_liveMode = mode;
    const int w = game::leadOf(p);
    if (w >= 0) g_savePending[w] = g_saveForced[w] = false;  // as they were before it: nothing to write
}
}  // namespace fulltest
#endif
