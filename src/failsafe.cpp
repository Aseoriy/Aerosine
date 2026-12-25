// Kerosene - Restore Character (Failsafe), 0.12.0: a restore point for Jason and Lucia, and a way back to it that works
// when nothing else does.
//
// The reports: Wear Their Look on Jason (#149, drako3333) and on Lucia (discussion #140, j4n3dyn4m1t3) left them with
// only eyes, teeth and clothes showing, head and body skin gone; the game saved it, every rebuild from the story record
// built it again, and Restore Original Character said "You're already your own character". #101 (tomycrosound) asks for
// one button that puts every character back as it was before the mod. Nothing Kerosene kept was a good copy to go back
// to: wear_look.ini's `_self` is whatever the way-back guard last saw (an invisible lead included), `_before` is taken
// once, at the first look, and outfits.ini's `_original` once, at the first Wardrobe open, both unchecked.
//
// What this file does:
//  * the restore point: every piece on the lead (head, body, hair, make-up, clothes, 1:1, with their keys: a keyless
//    piece gets the key the Wardrobe builds for it), what their wardrobe says they wear, their model, when and in which
//    game session. Taken only when the look is whole: a head, and a body (a body layer, or the body parts a story
//    model has instead when its layers aren't listed). Never invisible, headless, in a look from Wear Their Look, as a
//    model, mid-rebuild, dead, in a fade or a character switch.
//  * when: once per lead and session, the first time they're settled in your control (two reads 3 s apart that agree,
//    at least 4 s after you took control), and once more right before the first change of the session that can alter
//    them (a Wardrobe piece, Take Off Everything, an outfit, Wear Their Look, a model change, Character Looks, Body
//    Shape), when the look changed since. Then nothing: no timer, no reads.
//  * two copies per lead: the latest point, and the first good one ever taken, which later sessions never overwrite (a
//    session that starts on a damaged save still has the good look) unless you choose Save Current As Restore Point.
//    Both live in memory and in Kerosene\restore_point.ini (a few KB), written by the background writer, and only when
//    what it holds changed. One log line per capture ("failsafe: ..."), no notification.
//  * Restore: stands Stay Undressed and Wear Their Look down, gets you back into the lead in their own body, puts their
//    wardrobe back as it was, clears the outfit the game holds and has the game build them afresh; if the head or body
//    is still missing (a save that baked the damage in) the saved head and body pieces go on by their keys, then the
//    lead's own look 0 (the #149 workaround) if they're still missing; then every saved piece, 1:1. Checked, and what
//    they wear is handed to the way-back guard as them (so it never puts a broken look back). Each step is bounded and
//    nothing loops: one build. You're told to save the game, so the fix replaces the damaged look in the save.
//  * the check itself (health) is also what the way back asks before it keeps a look as "clean" (wearlook.cpp), what
//    Original Outfit asks before it's remembered (wardrobe.cpp), and Restore Original Character runs the repair when a
//    lead with no look to take off has no head or body (peds.cpp).
//
// 0.13.1: a lead without a head or body is put right by Kerosene itself, and the save can't break them again.
// The reports (0.12.1 and 0.13.0): Lucia invisible after a restart once she put a mask on, wearing a character's look;
// "the game doesn't recognize your last restore point": a broken look at every start; and Lucia faceless again at the
// next start after a Restore. ViceHook-2.log shows the last one: "Lucia's look has no head and no body" at the session's
// start, found and said, and nothing done until Restore was pressed. Why it happens, from Kerosene's notes, the
// Protagonist Swap Mod's (alpha 2.2, wears.rs: "the game then put the save's outfit together half a second later from a
// look not loaded yet: ... no body") and ViceMenu's (docs/research/player-model.md, "Saves while changed"):
//   - the game holds an outfit for Jason and Lucia (_GET_PERSCHAR_OUTFIT; it composes one for a character's look worn
//     on them: 51181400 in game, 2026-12-11) and keeps their outfits (the mirror's, #159), and a save stores them;
//   - after a load it dresses them from those, before another character's files are in: no head, no body;
//   - every later rebuild (a mask, the wardrobe, a safe house) dresses them from the same broken outfit again;
//   - a save made as a model has no lead in it at all (ViceMenu's tests), and nothing held Kerosene's saves.
// So, three parts:
//  * Repair Automatically (on by default; the page's switch): the lead you play is read every 2 s (the cheap component
//    list; every piece only when it changed). Without a head or body for 8 s in free roam, settled, in their own body,
//    not in a fade, a switch or a mission, they're restored from their restore point here, with no button (at most twice
//    in 10 minutes per lead, then said once). A look of Wear Their Look saved on for either lead goes back on after it.
//  * after any restore (yours or this one) the look they're in is written as the outfits the game holds for them
//    (wardrobe::keepInSave, the mirror's own natives, #159): the next save holds the whole look, not the broken one.
//  * the game's saves wait while the lead you play isn't themselves (ViceHook's holdGameSaves, as ViceMenu does for
//    its Change model since 0.9.1): as a model or an NPC you took over (until you're back), and without a head or body
//    (until the repair). With a look of Wear Their Look on, a waiting save goes ahead at once with the outfits the game
//    made for the look taken out of what it holds, put back once it's written: the save loads them as themselves, and
//    the look goes back on after the load. The pause menu's own save isn't held (ViceHook can't): a save made there is
//    put right by the repair at the next start.
#include "kerosene.h"
#include "undo.h"

#include <algorithm>
#include <ctime>

namespace failsafe {
namespace {
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;  // joaat("player_jason"), joaat("player_lucia")
constexpr double kEvery = 3.0;          // seconds between looks at the lead until their point is taken
constexpr double kEverySlow = 15.0;     // after a minute of incomplete looks (a damaged save): slower
constexpr double kAfterControl = 4.0;   // seconds in control of a ped before it counts as settled
constexpr size_t kMostPieces = 96;      // a lead wears 30 to 60: more is not a look to keep
constexpr size_t kMostWardrobe = 64;

struct Snap {
    uint64_t model = 0;
    long long at = 0;            // unix time
    std::string session, why;
    std::vector<metaped::Worn> pieces;  // item != 0, one per item, keys where known
    std::vector<uint32_t> wardrobe;     // what their wardrobe said they wear (worn flags, no body item)
    uint64_t sig = 0;
    bool empty() const { return pieces.empty(); }
};
Snap g_latest[2], g_golden[2];  // 0 Lucia, 1 Jason
bool g_loaded = false;
std::string g_written;           // the file's text as last written (or read): nothing is written while it's the same
bool g_taken[2] = {false, false};    // this session's point is taken (or found unchanged)
bool g_changed[2] = {false, false};  // a change of the session happened (or was about to)
bool g_saidBad[2] = {false, false};  // "incomplete look" logged this session
int g_badTries[2] = {0, 0};
uint64_t g_lastSig[2] = {0, 0};
double g_next = 0, g_since = 0;
Ped g_lastMe;
bool g_restoring = false;

// 0.13.1: Repair Automatically (see the file's notes)
constexpr double kAutoEvery = 2.0;      // seconds between looks at the lead you play
constexpr double kAutoAfter = 8.0;      // without a head or body this long: repaired (Wear Their Look puts its look back in 1 to 4 s)
constexpr double kAutoWindow = 600.0;   // at most kAutoMost repairs per lead in this long
constexpr int kAutoMost = 2;
#if defined(_WIN32)
bool g_auto = true;
#else
bool g_auto = false;  // the simulator: on where a test asks (testAuto), so the other runs' made-up looks are left alone
#endif
double g_autoNext = 0, g_autoPedSince = 0;
Ped g_autoPed;
std::vector<metaped::Component> g_autoLook;  // the lead's look when last read whole or broken (nothing read while it's the same)
double g_uncheckedSince = 0;                 // since when the lead hasn't been read (a new ped, a job of Kerosene's); -1 read
constexpr double kUncheckedHold = 20.0;      // the saves wait at most this long for that read
double g_brokenSince[2] = {-1, -1};          // since when the lead has had no head or body (-1: whole)
std::string g_brokenWhat[2];
int g_autoDone[2] = {0, 0};
double g_autoWin[2] = {-1e9, -1e9};
bool g_autoSaid[2] = {false, false};
// 0.13.1: the game's saves wait while the lead you play isn't themselves (see the file's notes)
constexpr DWORD kHoldMs = 1500;            // renewed every frame while needed: it lapses by itself
using HoldFn = uint32_t (*)(DWORD);
using RunningFn = int (*)();
HoldFn g_holdFn = nullptr;
RunningFn g_runningFn = nullptr;
double g_saveLookAt = -1e9;
// 0.13.1: Hold Saves While a Model (the page's switch, on by default): off, the game saves while you're a model or an NPC
// too (a save made then loads you in it; Repair Automatically still puts a broken lead right after the load).
bool g_holdModel = true;
bool g_saveNoApiSaid = false, g_cantHold = false, g_holding = false, g_saidWait = false;
bool g_holdSaid = false;  // the hold was logged (a short one while the lead is checked after a change isn't, unless a save waits)
int g_saveStep = 0;                          // 1: a save let go with the held outfits taken out: waiting for it to be written
uint32_t g_heldWas[2] = {0, 0};
double g_saveLetGoAt = 0, g_waitSince = -1;
enum : int { kNoReason, kLookOn, kBroken, kModel, kUnchecked, kKeeping };

const char* whoName(int w) { return w == 1 ? "Jason" : "Lucia"; }
std::wstring path() { return util::dataDir() + L"restore_point.ini"; }

bool isHead(uint32_t c) { return c == 0x378AD10Cu || c == 0xC43CD230u || c == 0x61326BC9u; }  // heads (alt, proxy)
// MetaPed "costume": the animal suits, the onesie, coveralls and unitards. One covers the body (the game may take the
// body layers under it away), never the head: the animal suits leave the lead's head on and put a mask over it.
constexpr uint32_t kCostume = 0x596DBAB8u;
struct Health { bool read = false, head = false, suit = false; int layers = 0, parts = 0; };
Health measure(const std::vector<metaped::Worn>& v) {
    Health h;
    h.read = !v.empty();
    for (const metaped::Worn& x : v) {
        if (isHead(x.cat)) h.head = true;
        else if (x.cat == kCostume) h.suit = true;        // 0.13.1: a body in a suit is a body (never "repaired" out of it)
        else if (metaped::buildPart(x.cat)) ++h.layers;   // basetops / basebottoms, bodyuppers / bodylowers, fullbody
        else if (metaped::bodyPart(x.cat)) ++h.parts;     // eyes, teeth, brows, lashes, nails, skin tone...
    }
    return h;
}
const Snap* reference(int w) { return !g_latest[w].empty() ? &g_latest[w] : !g_golden[w].empty() ? &g_golden[w] : nullptr; }
// A body is there: a body layer; or, on a body whose layers the game doesn't list (Jason's live look lists none of
// basetops / basebottoms), as many of the other body parts as the lead's restore point has (half at least), or 4 with
// no point yet. strict false (the checks other code asks): with no point to compare with, only the head counts.
bool bodyOk(const Health& h, int w, bool strict) {
    if (h.layers > 0 || h.suit) return true;  // a suit isn't counted as a layer: a point taken in one doesn't ask for it
    if (const Snap* ref = reference(w)) {
        const Health r = measure(ref->pieces);
        return r.layers == 0 && h.parts * 2 >= r.parts;
    }
    return !strict || h.parts >= 4;
}
std::string missingText(const Health& h, int w, bool strict) {
    const bool body = bodyOk(h, w, strict);
    return !h.head && !body ? "no head and no body" : !h.head ? "no head" : !body ? "no body" : "head, body ok";
}
uint64_t sigOf(const std::vector<metaped::Worn>& v, uint64_t model) {
    std::vector<uint32_t> items;
    for (const metaped::Worn& x : v) if (x.item) items.push_back(x.item);
    std::sort(items.begin(), items.end());
    uint64_t h = 1469598103934665603ull ^ model;
    for (uint32_t i : items) { h ^= i; h *= 1099511628211ull; }
    return h ? h : 1;
}
// Every piece on p now, raw (body parts with no item included: they count for the head and body), false: unreadable.
bool readRaw(const Ped& p, std::vector<metaped::Worn>* raw) {
    raw->clear();
    return game::exists(p) && metaped::worn(p, raw, nullptr) && !raw->empty();
}
// The pieces worth keeping: one per item, item set, at most kMostPieces.
std::vector<metaped::Worn> keepable(const std::vector<metaped::Worn>& raw) {
    std::vector<metaped::Worn> out;
    for (const metaped::Worn& x : raw)
        if (x.item && out.size() < kMostPieces &&
            std::none_of(out.begin(), out.end(), [&x](const metaped::Worn& y) { return y.item == x.item; }))
            out.push_back(x);
    return out;
}

// ---- the file --------------------------------------------------------------------------------------------------
std::string clean(std::string s) {
    for (char& c : s) if (c == '|' || c == ',' || c == '\n' || c == '\r' || c == '=') c = '_';
    return s;
}
std::string encode(const Snap& s) {
    if (s.empty()) return "";
    std::string out = util::fmt("%016llX|%lld|%s|%s|", (unsigned long long)s.model, s.at, clean(s.session).c_str(), clean(s.why).c_str());
    for (size_t i = 0; i < s.wardrobe.size(); ++i) out += util::fmt("%s%08X", i ? "," : "", s.wardrobe[i]);
    out += "|";
    // the Wardrobe's 1:1 tokens (outfits.ini: =item:category[:key lo:key hi:gender])
    for (size_t i = 0; i < s.pieces.size(); ++i) {
        const metaped::Worn& x = s.pieces[i];
        out += util::fmt("%s=%08X:%08X", i ? "," : "", x.item, x.cat) +
               (x.keyAt >= 0 ? util::fmt(":%016llX:%08X:%d", (unsigned long long)x.key.lo, x.key.hi, x.key.gender) : std::string());
    }
    return out;
}
bool token(const std::string& e, std::vector<metaped::Worn>* out) {
    if (e.empty() || e[0] != '=') return false;
    const std::vector<std::string> f = util::split(e.substr(1), ':');
    if (f.size() < 2) return false;
    metaped::Worn x;
    x.item = uint32_t(strtoul(f[0].c_str(), nullptr, 16));
    x.cat = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
    if (f.size() >= 5) {
        x.key.lo = strtoull(f[2].c_str(), nullptr, 16);
        x.key.hi = uint32_t(strtoul(f[3].c_str(), nullptr, 16));
        x.key.gender = atoi(f[4].c_str());
        x.keyAt = x.key.lo ? 0 : -1;
    }
    if (x.item && out->size() < kMostPieces) out->push_back(x);
    return true;
}
Snap decode(const std::string& v) {
    Snap s;
    const std::vector<std::string> f = util::split(v, '|');
    if (f.size() < 6) return s;
    s.model = strtoull(f[0].c_str(), nullptr, 16);
    s.at = atoll(f[1].c_str());
    s.session = f[2];
    s.why = f[3];
    for (const std::string& x : util::split(f[4], ','))
        if (const uint32_t i = uint32_t(strtoul(util::trim(x).c_str(), nullptr, 16)); i && s.wardrobe.size() < kMostWardrobe) s.wardrobe.push_back(i);
    for (const std::string& x : util::split(f[5], ',')) token(util::trim(x), &s.pieces);
    s.sig = sigOf(s.pieces, s.model);
    // a point is only ever written whole; one edited by hand without a head is dropped
    const Health h = measure(s.pieces);
    if (!h.head || (h.layers == 0 && h.parts < 4)) return Snap{};
    return s;
}
std::string text() {
    std::string out = "# Aerosine: restore points for Jason and Lucia (Player > Model Changer > Restore Character (Failsafe)).\n"
                      "# latest: the last whole look kept; golden: the first good one, kept until Save Current As Restore Point.\n";
    for (int w : {1, 0}) {
        const std::string k = w ? "jason" : "lucia";
        out += k + "_latest=" + encode(g_latest[w]) + "\n";
        // the same point twice is written once
        const bool same = !g_golden[w].empty() && g_golden[w].sig == g_latest[w].sig && g_golden[w].at == g_latest[w].at;
        out += k + "_golden=" + (same ? std::string("@latest") : encode(g_golden[w])) + "\n";
    }
    out += std::string("repair_auto=") + (g_auto ? "1" : "0") + "\n";  // 0.13.1: Repair Automatically
    out += std::string("hold_saves_model=") + (g_holdModel ? "1" : "0") + "\n";  // 0.13.1: Hold Saves While a Model
    return out;
}
void write() {
    const std::string t = text();
    if (t == g_written) return;
    g_written = t;
    util::writeFileSoon(path(), t);
}
// No point yet for a lead: their Original Outfit (outfits.ini, every piece 1:1 since 0.12.0) when it's a whole look.
// Kept as the first good point only; the model isn't in it (the lead's own).
void seed(int w) {
    if (!g_golden[w].empty()) return;
    util::Ini ini;
    if (!ini.load(util::dataDir() + L"outfits.ini")) return;
    Snap s;
    for (const std::string& x : util::split(ini.get(w ? "jason_original" : "lucia_original"), ',')) token(util::trim(x), &s.pieces);
    const Health h = measure(s.pieces);
    if (!h.head || (h.layers == 0 && h.parts < 4) || ini.get(w ? "jason_original" : "lucia_original").find("wear:") != std::string::npos) return;
    s.why = "original outfit";
    s.sig = sigOf(s.pieces, 0);
    g_golden[w] = s;
    util::log("failsafe: %s's first good point taken from their Original Outfit (outfits.ini): %zu pieces", whoName(w), s.pieces.size());
}
void load() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    ini.load(path());
    for (int w : {1, 0}) {
        const std::string k = w ? "jason" : "lucia";
        g_latest[w] = decode(ini.get(k + "_latest"));
        const std::string gv = ini.get(k + "_golden");
        g_golden[w] = gv == "@latest" ? g_latest[w] : decode(gv);
        seed(w);
    }
    if (!ini.get("repair_auto").empty()) g_auto = ini.geti("repair_auto", 1) != 0;
    if (!ini.get("hold_saves_model").empty()) g_holdModel = ini.geti("hold_saves_model", 1) != 0;
    g_written = text();
    if (!util::fileExists(path())) g_written.clear();  // written with the first point
}

// ---- taking a point --------------------------------------------------------------------------------------------
// The lead you control (w) can be kept now: settled, themselves in their own body, no look of Wear Their Look on them.
// The cheap part: no wardrobe read, no keys built.
bool eligible(const Ped& me, std::string* why) {
    const char* no = !game::exists(me) || ENTITY::IS_ENTITY_DEAD(me)                             ? "not in control"
                     : CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() ? "a fade or a switch"
                     : game::transformed() || game::restorable()                              ? "not in their own body"
                     : wearlook::active()                                                     ? "wearing a character's look"
                     : wearlook::recordHolds(me)                                              ? "a look still held for them by the game"
                                                                                              : nullptr;
    if (no) *why = no;
    return !no;
}
// Read lead w (p) into *s: false when the look isn't whole (said in *why).
bool readSnap(int w, const Ped& p, Snap* s, std::string* why) {
    std::vector<metaped::Worn> raw;
    const Health h = readRaw(p, &raw) ? measure(raw) : Health{};
    s->pieces = keepable(raw);
    if (!h.read || s->pieces.empty()) { *why = "the look can't be read now"; return false; }
    if (!h.head || !bodyOk(h, w, true)) { *why = missingText(h, w, true); return false; }
    s->model = game::modelOf(p);
    s->sig = sigOf(s->pieces, s->model);
    return true;
}
// The rest, once it's kept: keys for the keyless pieces (the Wardrobe's key builder), their wardrobe, when.
void complete(Snap* s, const Ped& p, const char* why) {
    for (metaped::Worn& x : s->pieces)
        if (x.keyAt < 0 && !metaped::bodyPart(x.cat) && wardrobe::buildKey(p, x.item, &x.key)) x.keyAt = 0;
    bool ok = false;
    s->wardrobe = wardrobe::wornItems(&ok);
    if (s->wardrobe.size() > kMostWardrobe) s->wardrobe.resize(kMostWardrobe);
    s->at = (long long)time(nullptr);
    s->session = util::gameSessionId();
    s->why = why;
}
void keep(int w, const Snap& s, bool user) {
    Snap& l = g_latest[w];
    const bool same = !l.empty() && l.sig == s.sig;
    if (!same || user) l = s;
    const bool golden = g_golden[w].empty() || user;
    if (golden) g_golden[w] = l;
    g_taken[w] = true;
    const Health h = measure(s.pieces);
    util::log("failsafe: %s's restore point %s: %zu pieces (%s)%s", whoName(w), same && !user ? "unchanged" : "saved", s.pieces.size(),
              h.layers ? "head, body ok" : "head, body parts ok", golden ? (user ? ", and as the first good point" : ", kept as the first good point") : "");
    write();
}
std::string dateOf(const Snap& s) {
    if (!s.at) return i18n::tr("Original Outfit");
    const time_t t = time_t(s.at);
    char b[32] = {};
    if (const struct tm* lt = localtime(&t)) strftime(b, sizeof b, "%Y-%m-%d %H:%M", lt);
    return b;
}
std::string when(const Snap& s) {
    if (s.empty()) return i18n::tr("none yet");
    return util::fmt(i18n::tr("%s, %d pieces").c_str(), dateOf(s).c_str(), int(s.pieces.size()));
}

// ---- restoring -------------------------------------------------------------------------------------------------
void healthNow(const Ped& p, int w, Health* h) {
    std::vector<metaped::Worn> raw;
    *h = readRaw(p, &raw) ? measure(raw) : Health{};
}
bool whole(const Health& h, int w) { return h.read && h.head && bodyOk(h, w, false); }
// Worker fiber: their wardrobe's worn flags as at the point (off first, then on), so the build dresses them in it. The
// body item is never in either list (wornItems leaves it out), so it's never touched.
void wardrobeBack(int w, const Snap& s) {
    if (s.wardrobe.empty()) return;
    bool ok = false;
    const std::vector<uint32_t> now = wardrobe::wornItems(&ok);
    wardrobe::Contents c;
    std::string why;
    if (!ok || !wardrobe::load(game::me(), &c, &why, w)) return util::log("failsafe: %s's wardrobe can't be read now: left as it is", whoName(w));
    auto in = [](const std::vector<uint32_t>& v, uint32_t i) { return std::find(v.begin(), v.end(), i) != v.end(); };
    int off = 0, on = 0;
    for (const wardrobe::Owned& o : c.items)
        if (o.worn && in(now, o.item) && !in(s.wardrobe, o.item)) off += wardrobe::equip(c.inv, o.guid, false) ? 1 : 0;
    for (uint32_t i : s.wardrobe) {
        if (in(now, i)) continue;
        for (const wardrobe::Owned& o : c.items)
            if (o.item == i && !o.worn) { on += wardrobe::equip(c.inv, o.guid, true) ? 1 : 0; break; }
    }
    if (off || on) util::log("failsafe: %s's wardrobe as at the restore point: %d off, %d on", whoName(w), off, on);
}
// Worker fiber: the head and body back on lead w (p) when they're missing: the point's head and body pieces by their
// keys first, then the lead's own look 0 (the whole-look dressing of their own model: a full head and body, the price
// being look 0's hair and clothes, which the 1:1 pass puts right after). Bounded: no build, a few seconds at most.
bool repairBody(int w, const Ped& p, const Snap* s) {
    Health h;
    healthNow(p, w, &h);
    if (!h.read) return false;
    if (whole(h, w)) return true;
    util::log("failsafe: %s has %s: repairing", whoName(w), missingText(h, w, false).c_str());
    if (s && !s->empty()) {
        std::vector<metaped::Worn> raw;
        readRaw(p, &raw);
        int put = 0;
        for (const metaped::Worn& x : s->pieces) {
            if (!metaped::bodyPart(x.cat) || std::any_of(raw.begin(), raw.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) continue;
            metaped::PieceKey k = x.key;
            if (x.keyAt < 0 && !metaped::pieceKey(p, x.item, &k)) continue;
            for (int i = 0; i < 40 && metaped::pieceLoaded(k) == 0; ++i) {
                if (i % 10 == 0) metaped::requestPiece(k, nullptr);
                WAIT(50);
            }
            put += metaped::wearPiece(p, k) ? 1 : 0;
        }
        WAIT(300);
        healthNow(p, w, &h);
        util::log("failsafe: %s: %d head and body pieces put back by key: %s", whoName(w), put, missingText(h, w, false).c_str());
        if (whole(h, w)) return true;
    }
    const uint64_t own = s && s->model ? s->model : game::modelOf(p);
    std::string why;
    const looks::Result r = looks::wearFrom(p, own, 0, &why);
    WAIT(500);
    healthNow(p, w, &h);
    util::log("failsafe: %s in their own model's look 0: %s%s%s; %s", whoName(w), looks::text(r), why.empty() ? "" : ", ", why.c_str(),
              missingText(h, w, false).c_str());
    return whole(h, w);
}
const Snap* pick(int w, bool golden) {
    const Snap& a = golden ? g_golden[w] : g_latest[w];
    const Snap& b = golden ? g_latest[w] : g_golden[w];
    return !a.empty() ? &a : !b.empty() ? &b : nullptr;
}
// Worker fiber: lead w back to their restore point (see the file's notes). quiet: no "already" notices (Restore Both).
bool restoreHere(int w, bool golden, bool automatic = false) {
    load();
    struct Busy { bool was = g_restoring; Busy() { g_restoring = true; } ~Busy() { g_restoring = was; } } busy;  // no capture meanwhile
    const Snap* sp = pick(w, golden);
    const Snap s = sp ? *sp : Snap{};
    for (int i = 0; i < 100 && (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()); ++i) WAIT(100);
    if (game::exists(game::me()) && ENTITY::IS_ENTITY_DEAD(game::me())) {
        util::notify("%s", i18n::tr("Restore Character: not while you're down. Try again once you're back on your feet").c_str());
        return false;
    }
    util::log("failsafe: restoring %s from %s (%s)", whoName(w), s.empty() ? "no restore point (their own look only)" : golden ? "the first good point" : "the latest point",
              s.empty() ? "-" : when(s).c_str());
    undo::playerDresses();  // 0.15.0: no addon's clothes over it
    wardrobe::stayUndressedOff("you restored your character");
    wearlook::standDown();
    struct NotKept { NotKept() { wardrobe::recordHeld(false); } ~NotKept() { wardrobe::recordHeld(true); } } notKept;
    std::string why;
    // 1. you, in the lead, in their own body (the existing ways back: the hidden ped, the record, a rebuild; the swap)
    if (game::transformed() || game::restorable()) game::restoreOriginal(&why);
    if (game::lead() != w) game::switchLead(w == 1, &why);
    if (game::lead() != w) {
        util::notify(i18n::tr("Restore Character: couldn't get back to %s: %s").c_str(), i18n::tr(whoName(w)).c_str(),
                     why.empty() ? i18n::tr("try again on foot, outside a mission").c_str() : why.c_str());
        return false;
    }
    // 2. their wardrobe as at the point, the held outfit cleared, one fresh build from their story record
    if (!s.empty()) wardrobeBack(w, s);
    wearlook::recordBack(w);  // 0.14.0: a look written as the outfits the game keeps for them: their own head and body first
    wardrobe::clearHeldOutfit();
    const bool built = game::rebuildStoryCharacter(w ? kJason : kLucia);
    util::log("failsafe: %s built afresh from their story record: %s", whoName(w), built ? "ok" : "FAILED");
    WAIT(300);
    Ped me = game::me();
    // 3. the head and body, if the record didn't bring them (a save that baked the damage in)
    repairBody(w, me, s.empty() ? nullptr : &s);
    // 4. every saved piece, 1:1 (body parts are never taken off; hair only once the saved hair is on)
    std::vector<metaped::Worn> left;
    me = game::me();
    if (!s.empty()) wardrobe::wearExactly(me, s.pieces, i18n::tr(whoName(w)), &left);
    // 5. checked: a second chance for the head and body if the 1:1 pass lost them, then kept as them
    Health h;
    healthNow(me, w, &h);
    if (!whole(h, w)) {
        repairBody(w, me, s.empty() ? nullptr : &s);
        healthNow(me, w, &h);
    }
    const bool ok = whole(h, w);
    if (game::exists(me) && !player::state().invisible) ENTITY::SET_ENTITY_VISIBLE(me, TRUE);
    std::vector<metaped::Worn> raw;
    readRaw(me, &raw);
    if (ok) wearlook::adopt(w, keepable(raw));
    util::log("failsafe: %s restored: %s; %zu piece%s differ from the point", whoName(w), missingText(h, w, false).c_str(), left.size(), left.size() == 1 ? "" : "s");
    // 0.13.1: the whole look written as the outfits the game holds for them, so the next save holds it (#159's natives)
    bool kept = false;
    if (ok) {
        std::string keptWhy;
        kept = wardrobe::keepInSave(me, w ? kJason : kLucia, &keptWhy);
        if (!kept) util::log("failsafe: %s's look not written as their held outfits: %s", whoName(w), keptWhy.c_str());
    }
    if (ok && automatic) {
        if (s.empty())
            util::notify(i18n::tr("%s had no head or body (a save made in another look): Aerosine put their own back.%s").c_str(), i18n::tr(whoName(w)).c_str(),
                         (" " + i18n::tr(kept ? "Your next save keeps it." : "Save the game so it stays.")).c_str());
        else
            util::notify(i18n::tr("%s had no head or body (a save made in another look): Aerosine put them back as at %s.%s").c_str(), i18n::tr(whoName(w)).c_str(),
                         dateOf(s).c_str(), (" " + i18n::tr(kept ? "Your next save keeps it." : "Save the game so it stays.")).c_str());
        return true;
    }
    if (!ok) {
        util::notify(i18n::tr("Restore Character: %s still has %s. The save's record of them is damaged: load an earlier save (ViceHook.log, \"failsafe\")").c_str(),
                     i18n::tr(whoName(w)).c_str(), i18n::tr(missingText(h, w, false)).c_str());
        return false;
    }
    if (s.empty())
        util::notify(i18n::tr("%s's head and body are back (their own look). Save the game now so it stays in your save").c_str(), i18n::tr(whoName(w)).c_str());
    else if (!left.empty())
        util::notify(i18n::tr("%s is restored from the restore point of %s, except %d piece%s the game wouldn't put back. Save the game now so it stays in your save").c_str(),
                     i18n::tr(whoName(w)).c_str(), dateOf(s).c_str(), int(left.size()), i18n::plural((long long)left.size()));
    else
        util::notify(i18n::tr("%s is restored from the restore point of %s. Save the game now so it stays in your save").c_str(), i18n::tr(whoName(w)).c_str(),
                     dateOf(s).c_str());
    return true;
}
void post(const char* label, std::function<void()> fn) {
    if (g_restoring) return util::toast("%s", i18n::tr("Restoring your character...").c_str());
    g_restoring = true;
    util::toast("%s", i18n::tr("Restoring your character...").c_str());
    if (!jobs::post(label, [fn] {
            struct Done { ~Done() { g_restoring = false; } } done;
            fn();
            ui::refresh();
        }))
        g_restoring = false;
}
std::string nowText() {
    static double at = -1;
    static std::string last;
    const double t = util::now();
    if (t - at < 1.0 && at >= 0) return last;  // the page draws every frame: read at most once a second
    at = t;
    const int w = game::lead();
    if (w < 0) return last = i18n::tr("not Jason or Lucia");
    Health h;
    healthNow(game::me(), w, &h);
    if (!h.read) return last = util::fmt("%s: -", i18n::tr(whoName(w)).c_str());
    return last = util::fmt("%s: %s", i18n::tr(whoName(w)).c_str(), i18n::tr(missingText(h, w, false)).c_str());
}

// ---- 0.13.1: Repair Automatically ------------------------------------------------------------------------------
// UI fiber, every frame: the lead you play read every kAutoEvery (the component list; every piece only when it changed);
// without a head or body for kAutoAfter, the repair runs here (see the file's notes). The finding counts whether the
// switch is on or off: the saves wait for a broken lead either way.
void autoTick(double now) {
    if (now < g_autoNext) return;
    g_autoNext = now + kAutoEvery;
    const Ped me = game::me();
    if (me != g_autoPed) {  // a load, a switch, a rebuild: a new ped, and a moment for the game to dress them
        g_autoPed = me;
        g_autoPedSince = now;
        g_autoLook.clear();
        g_uncheckedSince = now;
        g_brokenSince[0] = g_brokenSince[1] = -1;
    }
    const int w = game::lead();
    if (w < 0) { g_uncheckedSince = -1; return; }
    if (g_restoring || jobs::busy()) {  // Kerosene is dressing them: read once more when it's done
        if (!g_autoLook.empty()) g_uncheckedSince = now;
        g_autoLook.clear();
        return;
    }
    if (now - g_autoPedSince < kAfterControl) return;  // too soon
    if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me) || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() ||
        game::transformed() || game::restorable()) {
        g_brokenSince[w] = -1;
        return;
    }
    std::vector<metaped::Component> look;
    if (!metaped::look(me, &look, nullptr)) return;
    if (g_autoLook.empty() || metaped::differs(g_autoLook, look)) {
        Health h;
        healthNow(me, w, &h);
        if (!h.read) return;
        g_autoLook = look;
        g_uncheckedSince = -1;
        if (whole(h, w)) {
            if (g_brokenSince[w] >= 0) util::log("failsafe: %s is whole again", whoName(w));
            g_brokenSince[w] = -1;
            return;
        }
        if (g_brokenSince[w] < 0) {
            g_brokenSince[w] = now;
            g_brokenWhat[w] = missingText(h, w, false);
            util::log("failsafe: %s has %s%s", whoName(w), g_brokenWhat[w].c_str(),
                      g_auto ? util::fmt(": repaired in %.0f s unless it comes back", kAutoAfter).c_str() : " (Repair Automatically is off)");
        }
    }
    if (g_brokenSince[w] < 0 || !g_auto || now - g_brokenSince[w] < kAutoAfter) return;
    if (weatherfix::missionNow() == 1) return;  // a mission's or activity's outfit isn't ours to undo: in free roam
    if (now - g_autoWin[w] > kAutoWindow) g_autoWin[w] = now, g_autoDone[w] = 0;
    if (g_autoDone[w] >= kAutoMost) {
        if (!g_autoSaid[w]) {
            g_autoSaid[w] = true;
            util::log("failsafe: %s lost their head or body again after %d repairs in %.0f minutes: not repaired again for now", whoName(w), kAutoMost,
                      kAutoWindow / 60.0);
            util::notify(i18n::tr("%s keeps losing their head or body: Aerosine stopped repairing them for now. Player > Model Changer > Restore Character (ViceHook.log, \"failsafe\")").c_str(),
                         i18n::tr(whoName(w)).c_str());
        }
        return;
    }
    ++g_autoDone[w];
    const int looks = wearlook::onMask();
    util::log("failsafe: %s has had %s for %.0f s: repairing them now (Repair Automatically)%s", whoName(w), g_brokenWhat[w].c_str(), now - g_brokenSince[w],
              looks ? ", the look of Wear Their Look back on after" : "");
    g_brokenSince[w] = -1;
    g_autoLook.clear();
    post("Repairing your character", [w, looks] {
        restoreHere(w, false, true);
        if (looks) wearlook::resume(looks);
    });
}

// ---- 0.13.1: the game's saves wait while the lead you play isn't themselves ------------------------------------
bool saveApi(double now) {
    if (g_holdFn) return true;
    if (now - g_saveLookAt < 5.0) return false;
    g_saveLookAt = now;
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    if (!vh) return false;
    g_holdFn = reinterpret_cast<HoldFn>(reinterpret_cast<void*>(GetProcAddress(vh, "holdGameSaves")));
    g_runningFn = reinterpret_cast<RunningFn>(reinterpret_cast<void*>(GetProcAddress(vh, "autosaveRunning")));
    if (!g_holdFn && !g_saveNoApiSaid) {
        g_saveNoApiSaid = true;
        util::log("failsafe: this ViceHook can't hold the game's saves (0.9.1 and newer can): saves aren't held");
    }
    return g_holdFn != nullptr;
}
int saveReason() {
    if (game::transformed()) return g_holdModel ? kModel : kNoReason;  // a model: the lead's look isn't what's saved
    const int w = game::lead();
    if (g_restoring || (w >= 0 && g_brokenSince[w] >= 0)) return kBroken;  // and while a restore runs: never a save of half a repair
    // Not read since a new ped or a job of Kerosene's (a look changed): a save waits for that read (bounded: a look
    // Kerosene can't read never keeps the saves waiting)
    if (w >= 0 && g_uncheckedSince >= 0 && util::now() - g_uncheckedSince < kUncheckedHold) return kUnchecked;
    if (wearlook::onMask()) return kLookOn;
    // 0.14.2 (#364): a change of Kerosene's to their clothes not written for the save yet (Keep Changes in Save): the
    // save waits for it (bounded: the wardrobe lets a write go after 90 s, and drops it in a mission)
    if (w >= 0 && wardrobe::saveWritePending(w)) return kKeeping;
    return kNoReason;
}
const char* reasonText(int r) {
    return r == kModel ? "you're not Jason or Lucia" : r == kBroken ? "the lead you play has no head or body"
         : r == kUnchecked ? "the lead you play is checked after a change"
         : r == kKeeping ? "a change to the lead's clothes is written for the save" : "a look of Wear Their Look is on";
}
// 0.14.2 (#364): when the game is seen saving, into Kerosene\keep_changes.log with Keep Changes in Save's steps, so a
// report shows whether a save went by while a change waited (ViceHook.log starts afresh at each start).
void saveSeenTick(double now) {
    static double next = 0;
    static int was = 0;
    if (now < next) return;
    next = now + 0.25;
    if (!g_runningFn) saveApi(now);
    if (!g_runningFn) return;
    const int running = g_runningFn();
    if (running == 1 && was != 1) {
        const int w = game::lead();
        wardrobe::keepLog("the game is saving (%s's changes %s)", w == 1 ? "Jason" : w == 0 ? "Lucia" : "no lead",
                          w >= 0 && wardrobe::saveWritePending(w) ? "NOT written yet" : "written or none");
    }
    if (running != 1 && was == 1) wardrobe::keepLog("the game's save is done");
    was = running;
}
void saveGuardTick(double now) {
    if (g_cantHold) return;
    if (g_saveStep == 1) {  // a save let go with the held outfits taken out: once it's written, they go back
        const int running = g_runningFn ? g_runningFn() : -1;
        if ((now - g_saveLetGoAt < 3.0 || running == 1) && now - g_saveLetGoAt < 20.0) return;
        for (int i = 0; i < 2; ++i) {
            if (!g_heldWas[i]) continue;
            const uint32_t ch = i ? kJason : kLucia;
            const bool back = wardrobe::heldOutfitOf(ch) == 0;  // the game didn't hold another one meanwhile
            if (back) wardrobe::setHeldOutfitOf(ch, g_heldWas[i]);
            util::log("failsafe: the save is written: %s's held outfit %08X %s", whoName(i), g_heldWas[i], back ? "back" : "left (the game holds another one now)");
            g_heldWas[i] = 0;
        }
        g_saveStep = 0;
        return;
    }
    const int why = saveReason();
    if (why == kNoReason) {
        if (g_holding) {
            g_holdFn(0);
            if (g_holdSaid || g_waitSince >= 0) util::log("failsafe: the game's saves go ahead again%s", g_waitSince >= 0 ? " (the waiting one now)" : "");
        }
        g_holding = g_saidWait = g_holdSaid = false;
        g_waitSince = -1;
        return;
    }
    if (!saveApi(now)) return;
    const uint32_t waiting = g_holdFn(kHoldMs);
    if (waiting == 0xFFFFFFFFu) {
        g_cantHold = true;
        g_holding = false;
        util::log("failsafe: ViceHook couldn't hook the game's saves: they aren't held");
        return;
    }
    if (!g_holdSaid && why != kUnchecked) {
        g_holdSaid = true;
        util::log("failsafe: the game's saves wait while %s", reasonText(why));
    }
    g_holding = true;
    if (!waiting) { g_waitSince = -1; return; }
    if (g_waitSince < 0) {
        g_waitSince = now;
        util::log("failsafe: a save of the game's waits (%s, 0x%X)", reasonText(why), waiting);
    }
    if (why == kKeeping) {  // 0.14.2 (#364): the noted change written first; the save goes ahead once it's done
        wardrobe::writeForSave();
        return;
    }
    if (why == kLookOn && !jobs::busy() && !g_restoring && weatherfix::missionNow() != 1) {
        // The look stays on you; the outfits the game made for it come out of what the save holds while it's written.
        for (int i = 0; i < 2; ++i) {
            if (!(wearlook::onMask() & (1 << i))) continue;
            const uint32_t ch = i ? kJason : kLucia;
            const uint32_t held = wardrobe::heldOutfitOf(ch);
            if (!held) continue;
            g_heldWas[i] = held;
            wardrobe::setHeldOutfitOf(ch, 0);
            util::log("failsafe: %s's held outfit %08X (made for their look) out of the save while it's written", whoName(i), held);
        }
        g_holdFn(0);
        g_holding = g_holdSaid = false;
        g_saveStep = 1;
        g_saveLetGoAt = now;
        g_waitSince = -1;
        util::log("failsafe: the save goes ahead, with Jason and Lucia as themselves in it");
        return;
    }
    if (!g_saidWait && now - g_waitSince > 60.0 && why != kKeeping) {
        g_saidWait = true;
        util::notify("%s", i18n::tr(why == kModel ? "The game's autosave waits until you're Jason or Lucia again (a save made as someone else loads "
                                                    "wrong). To save anyway: Restore Character (Failsafe) > Hold Saves While a Model"
                                                  : "The game's autosave waits until your character has a head and body again (Model Changer > Restore Character)")
                               .c_str());
    }
}
}  // namespace

// ---- the public side -------------------------------------------------------------------------------------------
int health(const Ped& p, int w) {
    if (w < 0 || w > 1) return -1;
    load();
    std::vector<metaped::Worn> raw;
    if (!readRaw(p, &raw)) return -1;
    const Health h = measure(raw);
    return h.head && bodyOk(h, w, false) ? 1 : 0;
}
bool broken() {
    const int w = game::lead();
    return w >= 0 && health(game::me(), w) == 0;
}

void tick(double now) {
    load();
    autoTick(now);       // 0.13.1: Repair Automatically
    saveGuardTick(now);  // 0.13.1: the game's saves wait while the lead you play isn't themselves
    saveSeenTick(now);   // 0.14.2 (#364)
    if ((g_taken[0] || g_changed[0]) && (g_taken[1] || g_changed[1])) return;  // both kept: nothing more this session
    if (now < g_next) return;
    load();
    const Ped me = game::me();
    if (me != g_lastMe) { g_lastMe = me; g_since = now; g_lastSig[0] = g_lastSig[1] = 0; }
    const int w = game::lead();
    g_next = now + (w >= 0 && g_badTries[w] > 20 ? kEverySlow : kEvery);
    if (w < 0 || g_taken[w] || g_changed[w] || g_restoring || jobs::busy() || now - g_since < kAfterControl) return;
    std::string why;
    Snap s;
    if (!eligible(me, &why)) return;
    if (!readSnap(w, me, &s, &why)) {
        g_lastSig[w] = 0;
        if (++g_badTries[w] >= 3 && !g_saidBad[w] && why != "the look can't be read now") {  // once a session, and not for a moment's glitch
            g_saidBad[w] = true;
            util::log("failsafe: %s's look has %s: no restore point taken from it (Restore Character uses the one kept before)", whoName(w), why.c_str());
        }
        return;
    }
    g_badTries[w] = 0;
    if (s.sig != g_lastSig[w]) { g_lastSig[w] = s.sig; return; }  // settled: the same pieces two looks in a row
    if (wearlook::lookLeft(me) > 0) return;                        // a piece of the last look still on them
    complete(&s, me, "session start");
    keep(w, s, false);
}

void beforeChange(const char* what) {
    if (g_restoring) return;
    load();
    const int w = game::lead();
    if (w < 0 || (g_changed[w] && g_taken[w])) return;  // only before the first change (or until a point is taken this session)
    g_changed[w] = true;
    const Ped me = game::me();
    std::string why;
    Snap s;
    if (!eligible(me, &why) || !readSnap(w, me, &s, &why)) return;
    if (g_taken[w] && s.sig == g_latest[w].sig) return;  // as at the session's start: kept already
    if (wearlook::lookLeft(me) > 0) return;
    complete(&s, me, what);
    keep(w, s, false);
}

bool* repairAuto() { load(); return &g_auto; }
bool restoring() { return g_restoring; }
bool savesHeld() { return g_holding || g_saveStep == 1; }
void testHoldModel(bool on) { load(); g_holdModel = on; }
void testAuto(bool on) { load(); g_auto = on; g_autoNext = 0; g_autoDone[0] = g_autoDone[1] = 0; g_autoSaid[0] = g_autoSaid[1] = false; }

void repair(int w, const Ped& p) {
    load();
    if (repairBody(w, p, pick(w, false))) wardrobe::keepInSave(p, w == 1 ? kJason : kLucia);  // 0.13.1: and so in the next save
}

bool restoreNow(int w, bool golden) {
    load();
    if (w < 0) w = game::lead();
    if (w < 0) w = game::originalCharacter() == kLucia ? 0 : 1;
    return restoreHere(w, golden);
}
void restore(int w, bool golden) {
    load();
    post("Restoring your character", [w, golden] { restoreHere(w, golden); });
}
// #101 (tomycrosound): every character back as they were. Each lead with a point, the other one first, then the one you
// were on, so you end where you started.
bool havePoint(int w) {
    load();
    return w >= 0 && w <= 1 && pick(w, false) != nullptr;
}
int restoreBothNow(bool golden) {
    load();
    // Ending on the one you play, or on the one Match Body swapped you from (0.12.0: "as they were before Kerosene")
    const int home = game::homeLead();
    const int start = home >= 0 ? home : (game::originalCharacter() == kLucia ? 0 : 1);
    int done = 0;
    for (int w : {1 - start, start})
        if (pick(w, golden)) done += restoreHere(w, golden) ? 1 : 0;
    return done;
}
void restoreBoth() {
    load();
    post("Restoring your character", [] {
        if (!restoreBothNow(false))
            util::notify("%s", i18n::tr("Restore Character: no restore point kept yet. Play Jason or Lucia for a few seconds first").c_str());
    });
}
void saveCurrent() {
    load();
    const int w = game::lead();
    if (w < 0) return util::notify("%s", i18n::tr("Save Current As Restore Point works as Jason or Lucia in their own body").c_str());
    const Ped me = game::me();
    std::string why;
    Snap s;
    if (!eligible(me, &why) || !readSnap(w, me, &s, &why) || wearlook::lookLeft(me) > 0) {
        if (why.empty()) why = "wearing a character's look";
        return util::notify(i18n::tr("Not saved: %s's look has %s. Restore them first").c_str(), i18n::tr(whoName(w)).c_str(), i18n::tr(why).c_str());
    }
    complete(&s, me, "saved by you");
    keep(w, s, true);
    util::notify(i18n::tr("%s's restore point saved: %d pieces").c_str(), i18n::tr(whoName(w)).c_str(), int(s.pieces.size()));
    ui::refresh();
}

int buildMenu() {
    static int id = -1;
    if (id >= 0) return id;
    id = ui::create("Restore Character (Failsafe)", "restore_failsafe");
    ui::get(id).remember = false;
    ui::get(id).rebuild = [](ui::Menu& m) {
        load();
        m.info("Now", "Whether the character you play has a head and a body right now.", [] { return nowText(); });
        m.action("Restore Jason", "Puts Jason back to his latest restore point: his body, wardrobe and outfit "
                 "exactly. Works even when he's invisible. Switches you to Jason first.",
                 [] { restore(1, false); })
            .val([] { return when(g_latest[1]); });
        m.action("Restore Jason (First Good Point)", "The same, from the first good look ever kept for Jason. Later "
                 "sessions never replace it, so it survives a damaged save.", [] { restore(1, true); })
            .val([] { return when(g_golden[1]); });
        m.action("Restore Lucia", "Puts Lucia back to her latest restore point: her body, wardrobe and outfit "
                 "exactly. Works even when she's invisible. Switches you to Lucia first.",
                 [] { restore(0, false); })
            .val([] { return when(g_latest[0]); });
        m.action("Restore Lucia (First Good Point)", "The same, from the first good look ever kept for Lucia. Later "
                 "sessions never replace it, so it survives a damaged save.", [] { restore(0, true); })
            .val([] { return when(g_golden[0]); });
        m.action("Restore Both Characters", "Restores Jason and Lucia one after the other, ending on the one you "
                 "play now.", [] { restoreBoth(); });
        m.action("Save Current As Restore Point", "Keep what your character wears now as their restore point. Only a "
                 "whole look (head and body) can be kept.",
                 [] { saveCurrent(); });
        m.toggle("Repair Automatically", &g_auto, "When the character you play has no head or no body for a few seconds "
                 "(a save made in another look), Aerosine restores them by itself, and your look from Wear Their Look goes "
                 "back on. On by default.",
                 [] { write(); })
            .markNew("0.13.1");
        m.toggle("Hold Saves While a Model", &g_holdModel, "The game's autosaves wait while you're a model, an animal or an "
                 "NPC, and go through once you're Jason or Lucia again: a save made as someone else loads you in it. Off: "
                 "the game saves as usual (Repair Automatically still puts a broken character right after a load). On by default.",
                 [] { write(); })
            .markNew("0.13.1");
        m.info("Good to Know", "Aerosine saves a restore point for Jason and Lucia on its own, before your first "
               "change each session. A restored look is kept for your next save, and the game's autosave waits while "
               "you're not Jason or Lucia (Hold Saves While a Model).", [] { return std::string(); });
    };
    return id;
}

void testReset() {
    for (int w = 0; w < 2; ++w) {
        g_latest[w] = g_golden[w] = Snap{};
        g_taken[w] = g_changed[w] = g_saidBad[w] = false;
        g_badTries[w] = 0;
        g_lastSig[w] = 0;
        g_brokenSince[w] = -1;
        g_autoDone[w] = 0;
        g_autoSaid[w] = false;
        g_autoWin[w] = -1e9;
        g_heldWas[w] = 0;
    }
    g_autoNext = g_autoPedSince = 0;
    g_autoPed = Ped{};
    g_autoLook.clear();
    g_uncheckedSince = 0;
    g_holdFn = nullptr;
    g_runningFn = nullptr;
    g_saveLookAt = -1e9;
    g_cantHold = g_holding = g_saidWait = g_holdSaid = false;
    g_saveStep = 0;
    g_waitSince = -1;
    g_loaded = false;
    g_written.clear();
    g_next = g_since = 0;
    g_lastMe = Ped{};
    g_restoring = false;
}
}  // namespace failsafe
