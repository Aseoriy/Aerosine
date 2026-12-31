// Kerosene - tattoos (0.15.5): what one is, where it sits, which can't be worn together, and putting one on or taking it off for good.
//
// A tattoo is kept in three places: on the body, as a record in the inventory (its worn flag is what a tattoo shop's tile goes by, and what the
// game dresses the lead from), and in the outfits the game keeps for the save. Only one of them changed was how a removed one came back and one
// that was gone still read "Applied". So both ways here change the body and the record together, and tell whoever puts a look back later: the
// ledger below (the menu's ending), the net under the shop menus (failsafe.cpp), a look's way back (wearlook.cpp) and the Wardrobe, which has
// the look written for the save. A record is never deleted here: the tattoo stays the player's, only not worn.
#include "tattoos.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <map>

namespace tattoos {
#if defined(_WIN32) && defined(_MSC_VER) && !defined(KEROSENE_TATTOOS_TEST)
#define TATTOOS_GAME_TABLE 1
#else
std::function<bool(uint32_t, std::vector<uint32_t>*)> simConflicts;  // the simulator, tests/tattoos_test.cpp: the game's table of slots that aren't worn together
std::function<std::vector<uint32_t>(uint32_t)> simAsked;             // and the slots an item counts as there
#endif
namespace {
// The slot's own name says where it sits ("tattoo" + the names below, joaat): the part, lt / rt, then the side of it: out, inn, frt, bck.
const char* const kSlots[] = {
    "backupr", "backuprlt", "backuprrt", "backuprctr", "backmid", "backlwr", "backlwrctr", "backctr", "backfull",
    "torso", "torsort", "torsoctr", "torsofrt", "chestlt", "chestrt", "chestctr", "chestfull", "stomach",
    "stomachctr", "ribslt", "ribsrt", "hiplt", "hiprt", "collarfull", "collarctr", "necklt", "neckrt", "neckbck",
    "neckctr", "facebrowlt", "facetemplert", "facecheekbonelt", "facecheekbonert", "faceearltlwr", "faceearltbck",
    "faceearrtlwr", "faceearrtfrt", "armshoulderlt", "armshoulderrt", "armsleevelt", "armsleevert", "armuprltout",
    "armuprltfrt", "armuprltbck", "armuprrtout", "armuprrtinn", "armuprrtbck", "armuprbrt", "armuprart",
    "armelbowltbck", "armelbowrtbck", "armlwrrt", "armlwrltout", "armlwrltinn", "armlwrltbck", "armlwrrtout",
    "armlwrrtinn", "armlwrrtbck", "armlwrbrt", "armlwrart", "wristlt", "wristrt", "wristltfrt", "wristltbck",
    "wristltinn", "wristltout", "wristrtbck", "wristrtinn", "handlt", "handrt", "handthumbrt", "handfingerslt",
    "handfingersrt", "legsleevelt", "legsleevert", "legsleevertlt", "leguprrtlt", "leguprltfrt", "leguprltbck",
    "leguprltout", "leguprrtfrt", "leguprrtbck", "leguprrtout", "legkneelt", "legkneert", "legkneertlt",
    "legkneertbck", "leglwrlt", "leglwrrt", "leglwrltout", "leglwrltfrt", "leglwrltbck", "leglwrrtout", "leglwrrtinn",
    "leglwrrtbck", "ankleltout", "ankleltbck", "anklertout", "anklertinn", "feetlt",
    // only passers-by have these
    "armuprlt", "armuprrt", "armuprrtlt", "armelbowlt", "armelbowrt", "armlwrlt", "armlwrrtlt", "armsleevertlt",
    "handrtlt", "bodyupr", "bodylwr", "bodyrt", "bodyfull", "torsofull", "torsolt", "backlt",
    "backrt", "stomachlt", "stomachrt", "buttrt", "collarlt", "collarrt", "neckfull", "leguprlt", "leguprrt",
    "feetrt", "headfull", "headbck", "face", "facefull", "facelwr", "facelt", "facert", "faceforehead",
    "faceforeheadlt", "faceforeheadrt", "facebrowctr", "facebrowrt", "facetemplelt", "facetemplertlt", "facecheeklt",
    "facecheekrt", "facecheekrtlt", "facejawlt", "facejawrt", "facejawrtlt", "facechin", "faceearltfrt",
};
// Jason's tattoo slots whose name isn't known (13 tattoos), and the one on the back of both legs (Lucia's Bed of Roses)
const uint32_t kUnnamed[] = {0x60B531C3, 0xE0BB7418, 0xA4782C36, 0x57989F8A, 0xB3A919F8, 0xE534FD0F, 0xAEF4908B, 0x1527E13C, 0x2EEDCE35, 0x18C93ACD};
// The grillz' slot, the six the parlour's piercings go to, and "piercings" with its alt and proxy version
const uint32_t kOther[] = {0xB1B19590, 0x5C2426FA, 0xC003799B, 0xDF1E409B, 0x0F327CC6, 0x93D0787E, 0xCC2298F7, 0x1B2AE76C, 0x0F334493, 0x4835F342};
template <size_t N> bool among(const uint32_t (&list)[N], uint32_t x) { return std::find(std::begin(list), std::end(list), x) != std::end(list); }
bool has(const std::vector<uint32_t>& v, uint32_t x) { return std::find(v.begin(), v.end(), x) != v.end(); }

// The game's table of slots that aren't worn together: the one lookup its own question goes through (native 0xE7622B4886266059, asked for each
// tattoo of a purchase). An entry: how many at +4, the slots at +8. No entry: nothing but the slot itself.
constexpr uintptr_t kLookup = 0x3E49510;
constexpr uint8_t kLookupStart[] = {0x56, 0x0F, 0xB7, 0x05, 0xE8, 0xD2, 0xD0, 0x06, 0x48, 0x85, 0xC0, 0x74, 0x50, 0x4C, 0x8B, 0x05};
constexpr uint32_t kMostSlots = 256;
#ifdef TATTOOS_GAME_TABLE
// how many were copied to out; -1: it couldn't be read
int askTable(uintptr_t base, uint32_t cat, uint32_t* out) {
    __try {
        if (memcmp(reinterpret_cast<const void*>(base + kLookup), kLookupStart, sizeof kLookupStart)) return -1;
        const uintptr_t e = reinterpret_cast<uintptr_t (*)(uint32_t)>(base + kLookup)(cat);
        if (!e) return 0;
        const uint32_t n = *reinterpret_cast<const uint32_t*>(e + 4);
        const uint32_t* const list = *reinterpret_cast<const uint32_t* const*>(e + 8);
        if (n > kMostSlots || (n && !list)) return -1;
        for (uint32_t i = 0; i < n; ++i) out[i] = list[i];
        return int(n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
// The game's question doesn't always go by an item's own slot: a property of the item (D4A5BD74, one for each of its shapes) can name another.
// A shoulder's tattoo that counts as a sleeve isn't worn with one on the upper arm, though those two slots don't name each other.
constexpr uintptr_t kDefinition = 0x65FB0, kCountsAs = 0x3E49490;
constexpr uint8_t kDefinitionStart[] = {0x0F, 0xB6, 0xC1, 0x48, 0x8D, 0x0C, 0x40, 0xC1, 0xE1, 0x04, 0x48, 0x03, 0x0D, 0xFF, 0x06, 0xAF};
constexpr uint8_t kCountsAsStart[] = {0x48, 0x83, 0xEC, 0x28, 0xC7, 0x44, 0x24, 0x20, 0x74, 0xBD, 0xA5, 0xD4, 0xE8, 0x7F, 0xB2, 0xA2};
constexpr int kMostShapes = 32;
int askCountsAs(uintptr_t base, uint32_t item, uint32_t* out) {
    __try {
        if (memcmp(reinterpret_cast<const void*>(base + kDefinition), kDefinitionStart, sizeof kDefinitionStart) ||
            memcmp(reinterpret_cast<const void*>(base + kCountsAs), kCountsAsStart, sizeof kCountsAsStart)) return -1;
        const uintptr_t def = reinterpret_cast<uintptr_t (*)(uint32_t, uint32_t)>(base + kDefinition)(0, item);
        if (!def) return 0;
        const int shapes = *reinterpret_cast<const int*>(def + 0xC);
        const uintptr_t first = *reinterpret_cast<const uintptr_t*>(def + 0x10);
        int n = 0;
        for (int i = 0; first && i < shapes && i < kMostShapes; ++i) {
            uint32_t as = 0;
            reinterpret_cast<void (*)(uint32_t*, uint32_t, uint32_t, uint32_t)>(base + kCountsAs)(&as, 0, item, *reinterpret_cast<const uint32_t*>(first + uintptr_t(i) * 0xB8));
            if (as) out[n++] = as;
        }
        return n;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
#endif
// Two items the game was seen not to wear together, whatever its table says. For as long as it runs.
std::vector<std::pair<uint32_t, uint32_t>> g_learned;
bool learned(uint32_t a, uint32_t b) {
    return std::any_of(g_learned.begin(), g_learned.end(), [&](const std::pair<uint32_t, uint32_t>& p) { return (p.first == a && p.second == b) || (p.first == b && p.second == a); });
}
}  // namespace

bool (*unsettled)() = nullptr;

std::string place(uint32_t cat) {
    static const std::map<uint32_t, std::string> slots = [] {
        std::map<uint32_t, std::string> m;
        for (const char* n : kSlots) m[util::joaat((std::string("tattoo") + n).c_str())] = n;
        return m;
    }();
    const auto it = slots.find(cat);
    return it == slots.end() ? std::string() : it->second;
}
bool is(uint32_t cat) { return cat && (among(kUnnamed, cat) || !place(cat).empty()); }
bool bodyArt(uint32_t cat) { return is(cat) || among(kOther, cat); }
std::string placeText(uint32_t cat) {
    const std::string n = place(cat);
    static const struct { const char* start; const char* text; } kParts[] = {
        {"backupr", "Upper Back"}, {"backlwr", "Lower Back"}, {"back", "Back"}, {"torso", "Chest and Stomach"}, {"chest", "Chest"},
        {"stomach", "Stomach"}, {"ribs", "Ribs"}, {"hip", "Hip"}, {"collar", "Collarbone"}, {"neck", "Neck"}, {"faceear", "Ear"}, {"face", "Face"},
        {"head", "Head"}, {"armshoulder", "Shoulder"}, {"armupr", "Upper Arm"}, {"armelbow", "Elbow"}, {"armlwr", "Forearm"}, {"arm", "Arm"},
        {"wrist", "Wrist"}, {"handfingers", "Fingers"}, {"handthumb", "Thumb"}, {"hand", "Hand"}, {"legupr", "Thigh"}, {"legknee", "Knee"},
        {"leglwr", "Lower Leg"}, {"leg", "Leg"}, {"ankle", "Ankle"}, {"feet", "Foot"}, {"butt", "Butt"}, {"body", "Body"},
    };
    const char* text = cat == 0x18C93ACDu ? "Both Legs" : "Body";
    size_t from = 0;
    for (const auto& p : kParts)
        if (n.rfind(p.start, 0) == 0) { text = p.text, from = strlen(p.start); break; }
    const std::string side = n.substr(from, 2), both = n.substr(from, 4);  // right behind the part, or behind which piece of it
    static const char* const kPieces[] = {"sleeve", "forehead", "temple", "cheekbone", "cheek", "brow", "jaw"};
    std::string at = side, all = both;
    for (const char* k : kPieces)
        if (n.compare(from, strlen(k), k) == 0) { at = n.substr(from + strlen(k), 2), all = n.substr(from + strlen(k), 4); break; }
    const std::string t = i18n::tr(text);
    if (all == "rtlt") return util::fmt(i18n::tr("%s, both sides").c_str(), t.c_str());
    if (at == "lt") return util::fmt(i18n::tr("%s, left").c_str(), t.c_str());
    if (at == "rt") return util::fmt(i18n::tr("%s, right").c_str(), t.c_str());
    return t;
}
uint32_t slotOf(uint32_t item) { return item ? uint32_t(vh::invoke<int>(0xDD880D8F2B9452E2ull, item)) : 0; }
bool conflicts(uint32_t cat, std::vector<uint32_t>* slots) {
    slots->clear();
    if (!cat) return false;
    slots->push_back(cat);
    std::vector<uint32_t> more;
#ifdef TATTOOS_GAME_TABLE
    static bool s_said = false;
    uint32_t got[kMostSlots];
    const auto base = reinterpret_cast<uintptr_t>(getGameBase());
    const int n = base && getGameVersion() == KEROSENE_GAME_BUILD ? askTable(base, cat, got) : -1;
    if (n < 0) {
        if (!s_said) util::log("tattoos: which slots aren't worn together can't be read (%08X): only the same slot counts", cat);
        s_said = true;
        return false;
    }
    more.assign(got, got + n);
#else
    if (simConflicts && !simConflicts(cat, &more)) return false;
#endif
    for (const uint32_t s : more) if (s && !has(*slots, s)) slots->push_back(s);
    return true;
}

namespace {
std::vector<uint32_t> asked(uint32_t item) {  // the slots an item counts as when the game asks what it's worn with
    std::vector<uint32_t> v{slotOf(item)}, more;
#ifdef TATTOOS_GAME_TABLE
    uint32_t got[kMostShapes];
    const auto base = reinterpret_cast<uintptr_t>(getGameBase());
    const int n = base && getGameVersion() == KEROSENE_GAME_BUILD ? askCountsAs(base, item, got) : 0;
    if (n > 0) more.assign(got, got + n);
#else
    if (simAsked) more = simAsked(item);
#endif
    for (const uint32_t s : more) if (s && !has(v, s)) v.push_back(s);
    return v;
}
}  // namespace
bool clash(uint32_t item, uint32_t other) {
    if (!item || !other || item == other) return false;
    if (learned(item, other)) return true;
    const std::vector<uint32_t> a = asked(item), b = asked(other);
    const auto names = [](const std::vector<uint32_t>& from, const std::vector<uint32_t>& to) {
        std::vector<uint32_t> list;
        for (const uint32_t c : from) {
            conflicts(c, &list);
            if (std::any_of(to.begin(), to.end(), [&](uint32_t t) { return t && has(list, t); })) return true;
        }
        return false;
    };
    return names(a, b) || names(b, a);
}
bool samePart(uint32_t cat, uint32_t other) {
    const std::string a = place(cat), b = place(other);
    if (a.size() < 3 || b.size() < 3 || a.compare(0, 3, b, 0, 3) != 0) return false;
    const auto side = [](const std::string& s) { return s.find("rtlt") != std::string::npos ? 0 : s.find("lt") != std::string::npos ? 1 : s.find("rt") != std::string::npos ? 2 : 0; };
    const int x = side(a), y = side(b);
    return !x || !y || x == y;  // (one in the middle or on both sides is on either)
}

// ---- What the player took off and put on ------------------------------------------------------------------------------
namespace {
// In memory that outlives a reload of Kerosene, as the clothes to put back are (wardrobe.cpp, ShopNote).
constexpr uint32_t kMostKept = 128;
struct Ledger { uint32_t size, off[2], on[2]; uint32_t offItems[2][kMostKept], onItems[2][kMostKept]; };
Ledger& ledger() {
    static Ledger s_own{};  // should there be no such memory
    static Ledger* const l = [] {
        auto* m = static_cast<Ledger*>(util::keptMemory(L"tattooledger", sizeof(Ledger)));
        return m ? m : &s_own;
    }();
    if (l->size != sizeof(Ledger) || l->off[0] > kMostKept || l->off[1] > kMostKept || l->on[0] > kMostKept || l->on[1] > kMostKept) {
        memset(l, 0, sizeof *l);
        l->size = sizeof(Ledger);
    }
    return *l;
}
void take(uint32_t* items, uint32_t& n, uint32_t item) { n = uint32_t(std::remove(items, items + n, item) - items); }
void add(uint32_t* items, uint32_t& n, uint32_t item) {
    take(items, n, item);
    if (n == kMostKept) take(items, n, items[0]);  // the oldest
    items[n++] = item;
}
}  // namespace
void tookOff(int lead, uint32_t item) {
    if (lead < 0 || lead > 1 || !item) return;
    Ledger& l = ledger();
    take(l.onItems[lead], l.on[lead], item);
    add(l.offItems[lead], l.off[lead], item);
    failsafe::artOff(lead, item);
}
void putOnNow(int lead, uint32_t item) {
    if (lead < 0 || lead > 1 || !item) return;
    Ledger& l = ledger();
    take(l.offItems[lead], l.off[lead], item);
    add(l.onItems[lead], l.on[lead], item);
    failsafe::artOn(lead, item);
}
bool isOff(int lead, uint32_t item) {
    if (lead < 0 || lead > 1) return false;
    const Ledger& l = ledger();
    return std::find(l.offItems[lead], l.offItems[lead] + l.off[lead], item) != l.offItems[lead] + l.off[lead];
}
std::vector<uint32_t> onNow(int lead) {
    if (lead < 0 || lead > 1) return {};
    const Ledger& l = ledger();
    return {l.onItems[lead], l.onItems[lead] + l.on[lead]};
}
namespace {
// Neither off nor on: it didn't come off after all.
void unsay(int lead, uint32_t item) {
    Ledger& l = ledger();
    take(l.offItems[lead], l.off[lead], item);
    failsafe::artOn(lead, item);
}
}  // namespace
void forget(int lead) {
    if (lead < 0 || lead > 1) return;
    Ledger& l = ledger();
    if (l.off[lead] || l.on[lead]) util::log("tattoos: %s: %u off and %u on settled", lead == 1 ? "Jason" : "Lucia", l.off[lead], l.on[lead]);
    l.off[lead] = l.on[lead] = 0;
}

// ---- On and off -------------------------------------------------------------------------------------------------------
namespace {
const char* whose(int lead) { return lead == 1 ? "Jason" : "Lucia"; }
bool onBody(const Ped& p, std::vector<metaped::Worn>* on) {
    on->clear();
    return game::exists(p) && metaped::worn(p, on, nullptr) && !on->empty();
}
const metaped::Worn* find(const std::vector<metaped::Worn>& on, uint32_t item) {
    const auto it = std::find_if(on.begin(), on.end(), [item](const metaped::Worn& x) { return x.item == item; });
    return it == on.end() ? nullptr : &*it;
}
// What the lead's wardrobe holds, read again after 0.1 s and after a change of ours: a page of tiles asks for each of its own.
struct Records { Ped p{}; double at = -1; bool ok = false; wardrobe::Contents c; } g_rec;
bool records(const Ped& p, bool fresh, std::string* why = nullptr) {
    const double now = util::now();
    if (!fresh && g_rec.ok && g_rec.p == p && g_rec.at >= 0 && now - g_rec.at < 0.1) return true;
    g_rec.p = p;
    g_rec.at = now;
    g_rec.ok = wardrobe::load(p, &g_rec.c, why, game::leadOf(p));
    return g_rec.ok;
}
constexpr uint32_t kReason = 0xC2BB4AFAu;  // the reason the game's own shop menu gives for putting one on or taking it off
// Every record of `item` marked worn or not. True: that's how it reads afterwards (or there's none).
bool mark(const Ped& p, uint32_t item, bool on, int* count = nullptr) {
    for (int go = 0; go < 3; ++go) {
        if (!records(p, true)) return false;
        int n = 0, right = 0;
        std::vector<const wardrobe::Owned*> wrong;
        for (const wardrobe::Owned& o : g_rec.c.items) {
            if (o.item != item) continue;
            ++n;
            if (o.worn == on) ++right;
            else wrong.push_back(&o);
        }
        if (count) *count = n;
        if (on ? !n || right : wrong.empty()) return true;  // one of them worn is enough
        for (const wardrobe::Owned* o : wrong) {
            wardrobe::equip(g_rec.c.inv, o->guid, on, kReason);
            if (on) break;
        }
        for (int i = 0; i < 2; ++i) WAIT(go ? 100 : 0);
    }
    if (!records(p, true)) return false;
    bool worn = false;
    for (const wardrobe::Owned& o : g_rec.c.items) worn = worn || (o.item == item && o.worn);
    return worn == on;
}
// item off the body, and still off 0.15 s later (a build on its way can bring it back). False: it's on, or what they wear can't be read.
bool bodyOff(const Ped& p, uint32_t item, std::string* why) {
    std::vector<metaped::Worn> on;
    for (int go = 0; go < 3; ++go) {
        if (onBody(p, &on) && find(on, item) && !metaped::removeItem(p, item, why)) return false;
        for (int i = 0, gone = 0; i < 20 && game::exists(p); ++i) {
            WAIT(50);
            if (!onBody(p, &on)) continue;
            gone = find(on, item) ? 0 : gone + 1;
            if (gone >= 3) return true;
        }
    }
    if (why && why->empty()) *why = "the game keeps it on";
    return false;
}
bool keyFor(const Ped& p, const metaped::Worn* x, uint32_t item, metaped::PieceKey* k) {
    if (x && x->keyAt >= 0) { *k = x->key; return true; }
    return wardrobe::buildKey(p, item, k);
}
bool loaded(const metaped::PieceKey& k, const std::function<bool()>& still) {
    for (int i = 0; i < 60; ++i) {
        if (metaped::pieceLoaded(k) == 1) return true;
        if (i % 10 == 0) metaped::requestPiece(k, nullptr);
        WAIT(50);
        if (!still()) return false;
    }
    return metaped::pieceLoaded(k) == 1;
}
bool showsUp(const Ped& p, uint32_t item) {
    std::vector<metaped::Worn> on;
    for (int i = 0; i < 20 && game::exists(p); ++i) {
        if (onBody(p, &on) && find(on, item)) return true;
        WAIT(50);
    }
    return false;
}
// Which of what's on the body or marked worn can't stay beside `item` in slot `cat`. Only ever tattoos, piercings and grillz.
std::vector<uint32_t> inTheWay(const std::vector<metaped::Worn>& on, uint32_t item, uint32_t cat, bool marked) {
    std::vector<uint32_t> slots, out;
    if (!cat) return out;
    conflicts(cat, &slots);
    const auto clash = [&](uint32_t it, uint32_t c) { if (it && it != item && bodyArt(c) && !has(out, it) && (has(slots, c) || tattoos::clash(item, it))) out.push_back(it); };
    for (const metaped::Worn& x : on) clash(x.item, x.cat);
    if (marked && g_rec.ok)
        for (const wardrobe::Owned& o : g_rec.c.items)
            if (o.worn && !has(out, o.item)) {
                const metaped::Worn* x = find(on, o.item);
                clash(o.item, x ? x->cat : slotOf(o.item));
            }
    return out;
}
std::string listed(const std::vector<uint32_t>& v) {
    std::string s;
    for (const uint32_t i : v) s += util::fmt(" %08X", i);
    return s.empty() ? " none" : s;
}
bool onLook(const Ped& p) { return wearlook::lookOn(p); }
// `item` made room for another one: whoever keeps a list of what they wear is told.
void replaced(const Ped& p, int lead, uint32_t item, bool shows, bool look) {
    if (look) {
        if (shows) wearlook::pieceOff(p, item);
        return;
    }
    wearlook::tattooOff(p, item, shows);
    wardrobe::tattooOff(lead, item);
}
// item came on a moment ago: what of `was` the game took off for it by itself. It says so within 0.05 s, and a body can be read by half
// meanwhile, so what counts is missing four times in a row beside item. Nothing counts when anything else came on in that time (a purchase):
// it may have gone for that. False: item itself is off again.
bool tookFor(const Ped& p, uint32_t item, const std::vector<metaped::Worn>& was, std::vector<uint32_t>* lost) {
    std::vector<uint32_t> before;
    bool there = false;
    for (int i = 0, same = 0; i < 40 && game::exists(p); ++i) {
        WAIT(50);
        std::vector<metaped::Worn> on;
        if ((unsettled && unsettled()) || !onBody(p, &on)) { same = 0; continue; }
        there = find(on, item) != nullptr;
        if (!there) { same = 0; if (i >= 20) break; continue; }
        lost->clear();
        if (std::any_of(on.begin(), on.end(), [&](const metaped::Worn& x) { return x.item && x.item != item && bodyArt(x.cat) && !find(was, x.item); })) return true;
        for (const metaped::Worn& x : was) if (x.item && x.item != item && bodyArt(x.cat) && !find(on, x.item)) lost->push_back(x.item);
        same = same && *lost == before ? same + 1 : 1;
        before = *lost;
        if (same >= 4) return true;
    }
    lost->clear();
    return there;
}
// item is on the body: what can't stay beside it off, both on the body and in the wardrobe, and item marked worn there.
void settleOn(const Ped& p, int lead, uint32_t item, Done* d, const std::function<bool()>& still, const char* how) {
    std::vector<metaped::Worn> on;
    if (!onBody(p, &on) || !find(on, item)) { d->why = "it isn't on"; return; }
    putOnNow(lead, item);
    const metaped::Worn x = *find(on, item);
    // On a look from Wear Their Look it's a change to that look: what the lead has of their own under it stays theirs, and worn.
    const bool look = onLook(p), read = !look && records(p, true);
    std::string stays;
    for (const uint32_t other : inTheWay(on, item, x.cat, read)) {
        if (!still()) break;
        std::string why;
        const bool shows = find(on, other) != nullptr;
        if (shows && !bodyOff(p, other, &why)) { stays += util::fmt(" %08X (%s)", other, why.c_str()); continue; }
        tookOff(lead, other);
        if (read && !mark(p, other, false)) stays += util::fmt(" %08X (marked worn)", other);
        replaced(p, lead, other, shows, look);
        if (!has(d->off, other)) d->off.push_back(other);
    }
    int n = 0;
    const bool worn = read && mark(p, item, true, &n);
    wearlook::pieceOn(p, x);
    wardrobe::tattooOn(p, lead, item, n > 0);
    d->ok = true;
    util::log("tattoos: %s: %08X on (%s), slot %08X: off for it:%s%s%s; %s", whose(lead), item, how, x.cat, listed(d->off).c_str(),
              stays.empty() ? "" : "; stays:", stays.c_str(), look ? "kept with the look they wear" : !read ? "the wardrobe can't be read" : !n ? "not in the wardrobe" : worn ? "marked worn" : "NOT marked worn");
}
// Whose body it is, or why nothing is changed.
int whoFor(const Ped& p, const std::function<bool()>& still, std::string* why) {
    const int lead = game::leadOf(p);
    if (!still()) *why = "someone else now, or another menu";
    else if (lead < 0) *why = "only Jason and Lucia";
    else if (!metaped::handsOff(p, why)) return lead;
    return -1;
}
}  // namespace

bool state(const Ped& p, uint32_t item, State* out) {
    *out = State{};
    std::vector<metaped::Worn> on;
    if (!item || !onBody(p, &on) || !records(p, false)) return false;
    out->on = find(on, item) != nullptr;
    for (const wardrobe::Owned& o : g_rec.c.items)
        if (o.item == item) out->owned = true, out->equipped = out->equipped || o.worn;
    return true;
}
Done remove(const Ped& p, uint32_t item, const std::function<bool()>& still) {
    Done d;
    const int lead = whoFor(p, still, &d.why);
    std::vector<metaped::Worn> on;
    if (lead >= 0 && !onBody(p, &on)) d.why = "what they wear can't be read now";
    else if (lead >= 0) records(p, true, &d.why);
    const metaped::Worn* const x = find(on, item);
    const uint32_t cat = x ? x->cat : lead >= 0 ? slotOf(item) : 0;
    if (d.why.empty() && !bodyArt(cat) && !wardrobe::tattooItem(item)) d.why = "it isn't a tattoo";
    if (!d.why.empty()) {
        util::log("tattoos: %08X stays: %s", item, d.why.c_str());
        return d;
    }
    // said first: nothing that puts a look back meanwhile may bring it back
    const std::vector<uint32_t> was = onNow(lead);
    const bool wasOn = has(was, item), wasOff = isOff(lead, item);
    tookOff(lead, item);
    if (x && !bodyOff(p, item, &d.why)) {
        if (wasOn) putOnNow(lead, item);
        else if (!wasOff) unsay(lead, item);
        util::log("tattoos: %s: %08X didn't come off: %s. Nothing else is changed", whose(lead), item, d.why.c_str());
        return d;
    }
    // From here to the end, whoever is asked meanwhile: off the body only, it would still read worn, and the game would put it back.
    d.why.clear();
    int n = 0;
    const bool unmarked = mark(p, item, false, &n);
    wearlook::tattooOff(p, item, x != nullptr);
    wardrobe::tattooOff(lead, item);
    d.ok = true;
    if (!unmarked) d.why = "the wardrobe still has it as worn";
    util::log("tattoos: %s: %08X off (slot %08X): %s, %s", whose(lead), item, cat, x ? "off the body" : "it wasn't on the body",
              !unmarked ? "STILL marked worn" : n ? "theirs, not worn" : "not in the wardrobe");
    return d;
}
Done makeRoom(const Ped& p, uint32_t item, const std::function<bool()>& still) {
    Done d;
    const int lead = whoFor(p, still, &d.why);
    if (lead >= 0) settleOn(p, lead, item, &d, still, "by the game");
    if (!d.ok) util::log("tattoos: no room made for %08X: %s", item, d.why.c_str());
    return d;
}
Done wear(const Ped& p, uint32_t item, const std::function<bool()>& still) {
    Done d;
    const auto no = [&](const std::string& why) {
        d.why = why;
        util::log("tattoos: %08X doesn't go on: %s", item, why.c_str());
        return d;
    };
    std::string why;
    const int lead = whoFor(p, still, &why);
    if (lead < 0) return no(why);
    std::vector<metaped::Worn> on;
    if (!onBody(p, &on)) return no("what they wear can't be read now");
    const metaped::Worn* const x = find(on, item);
    const uint32_t cat = x ? x->cat : slotOf(item);
    if (!bodyArt(cat) && !wardrobe::tattooItem(item)) return no("it isn't a tattoo");
    if (x) { settleOn(p, lead, item, &d, still, "it was on"); return d; }
    metaped::PieceKey k;
    if (!wardrobe::buildKey(p, item, &k)) return no("no key for this body");
    if (!loaded(k, still)) return no("it didn't load");
    if (!onBody(p, &on)) return no("what they wear can't be read now");
    // What it takes the place of comes off first, with its key at hand: it goes back on should the new one not go on
    std::vector<std::pair<uint32_t, metaped::PieceKey>> old;
    bool clear = still();
    for (const uint32_t other : inTheWay(on, item, cat, false)) {
        metaped::PieceKey ok;
        if (!clear) break;
        if (!keyFor(p, find(on, other), other, &ok) || !loaded(ok, still)) { clear = false, why = "one it replaces couldn't be put back"; break; }
        old.push_back({other, ok});
        clear = bodyOff(p, other, &why) && still();
    }
    if (clear && metaped::full(p, item) && !metaped::waitRoom(p, item)) clear = false, why = "they wear as many pieces as the game can hold";
    std::vector<metaped::Worn> rest;  // what is to stay beside it
    if (clear) onBody(p, &rest);
    std::vector<uint32_t> lost;
    if (clear && metaped::wearPiece(p, k) && showsUp(p, item) && tookFor(p, item, rest, &lost)) {
        for (const uint32_t o : lost) {
            if (std::any_of(old.begin(), old.end(), [o](const std::pair<uint32_t, metaped::PieceKey>& x) { return x.first == o; })) continue;
            if (!learned(item, o)) {
                g_learned.push_back({item, o});
                util::log("tattoos: the game doesn't wear %08X (counts as%s) with %08X (counts as%s): noted", item, listed(asked(item)).c_str(), o, listed(asked(o)).c_str());
            }
            old.push_back({o, {}});  // replaced as well
        }
        for (const auto& o : old) d.off.push_back(o.first);
        settleOn(p, lead, item, &d, [] { return true; }, "by its key");
        for (const auto& o : old) {  // off the body already, so settleOn only saw those still marked worn
            tookOff(lead, o.first);
            replaced(p, lead, o.first, true, onLook(p));
        }
        return d;
    }
    if (why.empty()) why = clear ? "the game didn't put it on" : "someone else now, or another menu";
    int back = 0;
    if (onBody(p, &on))
        for (const auto& o : old)
            if (find(on, o.first) || (metaped::waitRoom(p, o.first) && metaped::wearPiece(p, o.second) && showsUp(p, o.first))) ++back;
    if (!old.empty()) util::log("tattoos: %s: %d of %zu it would have replaced back on", whose(lead), back, old.size());
    return no(why);
}
Done giveBack(const Ped& p, uint32_t item, const std::function<bool()>& still) {
    Done d = wear(p, item, still);
    if (!d.ok || d.off.empty()) return d;
    // The game took something off for it. That was on by the player's last choice, item wasn't: the other way round again, once and for all.
    // The menu may close meanwhile: this is seen through all the same, or the newer one would be lost.
    const std::vector<uint32_t> newer = d.off;
    const int lead = game::leadOf(p);
    for (const uint32_t o : newer) {
        const Done back = wear(p, o, [&] { return game::exists(p) && game::leadOf(p) == lead; });
        if (!back.ok) util::log("tattoos: %08X should be on instead of %08X, but: %s", o, item, back.why.c_str());
    }
    std::vector<metaped::Worn> on;
    d = Done{};
    if (!onBody(p, &on)) { d.why = "what they wear can't be read now"; return d; }
    d.ok = find(on, item) != nullptr;
    for (const uint32_t o : newer) if (!find(on, o)) d.off.push_back(o);
    if (!d.ok) d.off.push_back(item), d.why = "the game doesn't wear it with" + listed(newer);
    return d;
}
}  // namespace tattoos
