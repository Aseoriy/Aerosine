// Kerosene - Wear Their Look (0.11.0): look like any character while staying Jason or Lucia.
//
// Becoming another ped (game::setPlayerModel) moves control into a ped of that model, and the story only knows Jason and
// Lucia: missions, the phone, shops, the character swap, the accessory quick menu (a bandana up and down), the cash and
// BuckMe on screen all belong to their persistent records (#41). So the way to "be" a character and keep all of that is
// the other way round: stay Jason or Lucia, and wear the character's look. This is what the Protagonist Swap Mod
// (github.com/Sweet-Victory/protagonist-swap-mod, GPL-3.0; "a lead stays who they are and is dressed in another
// character's look") does. This file is Kerosene's own code, without its hooks:
//  * the look: one of the character model's own looks (outfit:<model>#look=N, the Character Looks data), built for that
//    model and put on Jason or Lucia whole (head, hair, body and clothes) by the game's own whole-look dressing
//    (looks::wearFrom, the routines Character Looks already uses, signature-checked and under SEH);
//  * keeping it: the game dresses Jason or Lucia again on its own (a cutscene, a safe house, a respawn, a load, a
//    wardrobe change). A watcher looks at the character once a second, and when the parts that make them who they are
//    (head, body, hair: metaped::bodyPart / hair) aren't the look's any more, puts the look back. No game code is
//    patched, so nothing here can break the game's own dressing; the price is that the game's look can show for a moment.
//    If the game keeps undoing it (more than 5 times in a minute, a scripted outfit), the watcher pauses and says so.
//  * the right body (Match Body): a look is made for its model's skeleton, and on the other lead's body it stretches (a
//    man's look on Lucia). Each model's body comes from the game's own ped data (ped_bodies.inc), and a woman's look is
//    worn by Lucia, a man's by Jason, switching you to them first through the game's character swap (game::switchLead).
//  * per character: Jason and Lucia each keep their own (wear_look.ini), and it comes back after a load.
// Who you are doesn't change, so the voice, fighting, health, stamina, phone, missions and money are Jason's or Lucia's.
//  * the way back (0.11.0): taking a look off isn't one dressing, and it must leave nothing of the look and add nothing.
//    The game keeps its own outfit for a lead, and one it put together while they wore someone's look holds that look
//    (the Protagonist Swap Mod's notes: "a save made as another character keeps that character's clothes as the
//    protagonist's outfit"), so it dresses them in it again a moment later. And the lead's "own look 0" isn't them
//    either: it's a default with its own hair and clothes. So Restore never puts a default look on. It works by item:
//      - the look's pieces, exactly: read once off a hidden ped of the look's model wearing that look (as Saved NPCs
//        learns looks), kept in wear_look.ini;
//      - the lead's base: the body pieces a hidden ped of their own model has (shared ones are never taken off);
//      - their wardrobe: what it says they wear.
//    Restore clears the outfit the game holds for them (kept for Restore Story Outfit), has the game build them afresh
//    from their story record, dresses them from their wardrobe, then takes off every piece still on them that is the
//    look's and not their base or their wardrobe's, checks it again, watches them 6 s (the game can put pieces back),
//    and rebuilds once more if a piece of the look's head or body stays. What they wear at the end is kept as them
//    (<lead>_self) and logged. A guard then looks at a lead who has worn a look once a second while they wear none:
//    a piece of the look back on them (a load of a save made in it, a safe house) comes off again. Every step and every
//    piece is in ViceHook.log ("way back: ...").
//  * missions (#454): a look stays on during a mission or activity, and one can be put on. What the game keeps for them isn't
//    written then, and nothing builds the lead afresh: Revert and Restore take the look off in place (their own head and body,
//    then what they wore before it), and the whole way back follows in free roam. A mission's checkpoints never wait for a look
//    (failsafe.cpp): that's what cost guns, items and cash after a retry.
#include "kerosene.h"
#include "tattoos.h"
#include "undo.h"
#include "wardrobe_rules.h"

#include <algorithm>

// 0.14.0: the look written as the outfits the game keeps for the lead (holdInRecord). Checked in game on 19 Dec (Vodka,
// an early-chapter save): every look held after its second round, and the way back built Jason clean. On in every build;
// /DKEROSENE_NO_LOOK_RECORD builds without it.
#ifndef KEROSENE_NO_LOOK_RECORD
#define KEROSENE_RECORD_ON 1
#else
#define KEROSENE_RECORD_ON 0
#endif

namespace nativeWardrobe { bool menuOpen(); }  // here_shop.cpp

namespace wearlook {
uint64_t outfitSig(const std::vector<metaped::Worn>& on);  // what they wear, as one number (below)
namespace {
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
constexpr double kEvery = 1.0;            // seconds between looks at the character (0.11.1: was 0.5)
constexpr double kAgainAfter = 3.0;       // at least this long between two put-backs
constexpr int kMostPerMinute = 5;         // more put-backs than this in a minute: the game is fighting it (pause)
constexpr double kAfterControl = 4.0;     // seconds in control before a saved look goes on (after a load)
// The guard (0.11.1, #116 #119 #123). It used to read every piece on the lead twice a second, and the whole wardrobe
// inventory of both leads every 5 s, for as long as a look had ever been worn; and a piece it couldn't take off (one the
// lead's own record has, a tattoo or make-up the look shares) sent it into rebuilding the lead again and again, each
// build a stall of its own. Now: one read a second, the wardrobe only asked when a piece of the look is really there,
// and a piece the game puts back after every fix is left alone, for good (kept in wear_look.ini as <lead>_settled).
constexpr double kGuardEvery = 1.0;       // seconds between the guard's looks at a lead wearing no look
constexpr int kSameAgain = 3;             // the same pieces back this many times, each soon after a fix: the game's (or the lead's own): left alone
constexpr double kSameWithin = 60.0;      // "soon": back within this long of the last fix (a save loaded much later is a new relapse, not this)
constexpr double kRetryHidden = 600.0;    // a hidden ped's read that failed is tried again after this long (and at once on your own Restore)
constexpr int kGuardMost = 4;             // more fixes than this in kGuardWindow: paused (kept) until Restore, and said
constexpr double kGuardWindow = 300.0;
constexpr double kSelfSaveEvery = 30.0;   // what they wear without the look, written at most this often

struct State { uint64_t model = 0; int look = 0; bool on = false; };
State g_st[2];                      // 0 Lucia, 1 Jason
std::vector<uint64_t> g_expect[2];  // the look's head / body / hair pieces, as they were once it went on
uint64_t g_expectHead[2] = {0, 0};  // 0.13.1: the look's own head among them (0: it brought none)
std::map<uint64_t, uint32_t> g_defCat;  // a watched piece's category, for the log when the look comes off
bool isHeadCat(uint32_t c) { return c == 0x378AD10Cu || c == 0xC43CD230u || c == 0x61326BC9u; }
// 0.13.1: the pieces on p by what they are (each one's item hash; its definition only when it has no item). The watcher
// knew a look by the definitions' addresses, and the game reuses them: in game (16 Dec) Sexyy Red's head and Cs Mandy's
// were both at ...34D02900, and after a dressing the lead's own face could sit where the look's had been. Then the look
// read as on over Lucia's own face, or a new look had nothing of its own to watch (the report on Lucia: her face back,
// the NPC's clothes left, Wear Their Look quiet). Items don't move.
bool ids(const Ped& p, std::vector<metaped::Component>* out) {
    out->clear();
    std::vector<metaped::Worn> v;
    if (!game::exists(p) || !metaped::worn(p, &v, nullptr)) return false;
    for (const metaped::Worn& x : v) out->push_back({x.cat, x.item ? uint64_t(x.item) : x.def});
    return true;
}
bool g_watching[2];                 // the look went on this session (g_expect is its pieces; empty: nothing of its own to watch)
bool g_paused[2] = {false, false};
bool g_keep = true;                 // Keep It On (the watcher)
bool g_match = true;                // Match Body: a woman's look on Lucia, a man's on Jason (switching first)
int g_mode = 0;                     // Model Changer > Mode: 0 Wear Their Look, 1 Become Them
bool g_loaded = false;
double g_next = 0, g_lastApply = 0, g_winStart = 0, g_controlSince = 0;
int g_winCount = 0;
Ped g_lastMe;
bool g_applying = false;
// 0.14.0 (Lucia's own face back over a look, reported since 0.11.1 on Vodka and LarpCity): every head / body / hair piece
// of a look seen on the lead as it landed, by look, for the session. The game puts Lucia's own face and body back a
// moment after a look lands (in game: from the end of the prison part), and each put-back learned the look again from
// what was still on her: the pieces watched went 38 -> 12 -> 0 (0.11.1, 0.12.1), or the look's head was taken for the
// last look's and dropped (0.13.1: "0 head/body/hair pieces kept watch on, no head of its own"). With nothing left to
// watch the look read as on over her own face, and the watcher stopped: the NPC's clothes on Lucia's face and body.
// Now what a look is known by is kept once seen, and a landing adds to it, never takes from it.
struct Learned { std::vector<uint64_t> pieces; uint64_t head = 0; };
std::map<uint64_t, Learned> g_learned;  // by look (lookKey)
uint64_t lookKey(uint64_t model, int look) { return model ^ (uint64_t(uint32_t(look) + 1) * 0x9E3779B97F4A7C15ull); }
// For ViceHook.log: when the look last went on, and how long it stayed on the last times it came off.
double g_landedAt[2] = {0, 0};
std::vector<double> g_lasted[2];
#ifdef KEROSENE_LAB
// Lab builds: the lead's head / body / hair read every 0.1 s for 12 s after the look goes on (labSample).
double g_sampleUntil[2] = {0, 0}, g_sampleNext = 0;
std::vector<metaped::Component> g_sampleLast[2];
std::set<uint64_t> g_labCompared;  // looks whose own record (a hidden ped) was compared with what landed
#endif

// The way back, per lead (0 Lucia, 1 Jason): see the file's notes.
struct Back {
    bool guard = false;               // they've worn a look: watched while they wear none
    std::vector<uint32_t> donor;      // every piece of the look last worn (read off a hidden ped of its model)
    uint64_t donorModel = 0;          // the look those pieces are of: its model and look number
    int donorLook = -1;
    std::vector<uint32_t> base;       // body pieces every ped of the lead's own model has: never taken off
    std::vector<metaped::Worn> self;  // what they wore when last seen with nothing of the look on them (the guard puts this back)
    double selfSaved = -1e9;
    bool selfDirty = false;           // `self` changed since it was last written
    std::vector<metaped::Worn> before;  // every piece on them just before their first look went on: what Restore puts back exactly,
                                        // and pieces that are always theirs (a piece the look shares with them is never taken off)
    bool restored = false;              // Restore has put them back in `before` once: from then on it's them as last seen clean
    std::vector<uint32_t> wardrobe;   // what their wardrobe says they wear (read when a piece of the look is seen, not on a timer)
    double wardrobeAt = -1e9;
    bool wardrobeOk = false;          // the last read worked
    int bad = 0;                      // samples in a row with a piece of the look on them
    int fixes = 0;                    // the guard's put-backs in the current window (kGuardWindow)
    double winStart = 0;
    bool paused = false;
    bool learning = false;              // the look's pieces are being read
    double learnedAt = -1e9;            // when that was last asked (asked again after kRetryHidden if it found nothing)
    std::vector<uint32_t> chosen;     // clothes, accessories and hair you put on since (an outfit): never the look's to take off
    // 0.11.1: pieces the guard fixed kSameAgain times and the game put straight back (the lead's own record has them, or a
    // scripted outfit): never acted on by the guard again (Restore Original Character still takes them off). Cleared
    // when a new look goes on.
    std::vector<uint32_t> settled;
    std::vector<uint32_t> lastFixed;  // the pieces the guard's last fix was for
    int sameAgain = 0;                // times in a row those same pieces came back soon after a fix
    double lastFixAt = -1e9;          // when the guard's last fix finished
    int fixFailedInRow = 0;           // the guard's fixes in a row that didn't hold even at the time (restoreLead false)
    uint64_t cleanSig = 0;            // what they wore when the guard last found them clean (nothing to do while it holds)
    double baseTriedAt = -1e9;        // their own model's hidden ped last asked (a failure isn't retried on every fix)
    uint64_t donorTried = 0;          // the look whose hidden ped was last asked (model ^ look), and when
    double donorTriedAt = -1e9;
};
Back g_back[2];
// 0.14.0: a look was written as the outfits the game keeps for lead w (holdInRecord), and their own head and body haven't
// been written back yet (ownRecordBack). Kept in wear_look.ini (<lead>_record): the game keeps those outfits in its saves.
bool g_record[2] = {false, false};
// 0.13.1: your changes to a look (Wardrobe pieces put on over it, pieces of it taken off), per lead. They go back on
// every time the look does (a load, the watcher's put-back, the repair), kept in wear_look.ini (<lead>_add / _off), and
// are dropped when another look goes on. Pieces put on are kept by the item you picked (its pack in the key's top half).
struct Custom { std::vector<metaped::Worn> add; std::vector<uint32_t> off; };
Custom g_custom[2];
double g_backNext = 0;
constexpr double kAfterMission = 5.0;     // 0.15.5 (#454): seconds without a mission before a lead is built afresh
bool g_finish[2] = {false, false};        // your Revert or Restore was the light way back: the whole one still to come, in free roam
uint64_t g_finishSig[2] = {0, 0};         // what they wore after the light one (outfitSig)
double g_missionSeen = -1e9;
bool g_rebuildRefused = false;  // the last restoreLead's fresh build was refused (dead, no record): not the record's doing

const char* whoName(int w) { return w == 1 ? "Jason" : "Lucia"; }
std::wstring path() { return util::dataDir() + L"wear_look.ini"; }
void load() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    ini.load(path());
    for (int w = 0; w < 2; ++w) {
        const std::string k = w ? "jason" : "lucia";
        g_st[w].model = strtoull(ini.get(k + "_model").c_str(), nullptr, 16);
        g_st[w].look = ini.geti(k + "_look", 0);
        g_st[w].on = g_st[w].model && ini.geti(k + "_on", 0) != 0;
    }
    g_keep = ini.geti("keep", 1) != 0;
    g_match = ini.geti("match", 1) != 0;
    g_mode = ini.geti("mode", 0) == 1 ? 1 : 0;
    auto pieces = [&ini](const std::string& k) {  // item:category[:key lo:key hi:gender],...
        std::vector<metaped::Worn> v;
        for (const std::string& x : util::split(ini.get(k), ',')) {
            metaped::Worn piece;
            if (metaped::wornFrom(util::trim(x), &piece)) v.push_back(piece);
        }
        return v;
    };
    auto items = [&ini](const std::string& k) {
        std::vector<uint32_t> v;
        for (const std::string& x : util::split(ini.get(k), ','))
            if (const uint32_t i = uint32_t(strtoul(util::trim(x).c_str(), nullptr, 16))) v.push_back(i);
        return v;
    };
    for (int w = 0; w < 2; ++w) {
        const std::string k = w ? "jason" : "lucia";
        // A lead with a look saved (on or off) has worn one: files from before the guard count.
        g_back[w].guard = ini.geti(k + "_guard", g_st[w].model ? 1 : 0) != 0;
        // Only an exact list counts (with the look it's of). An earlier build's guess (no _donor_look) is dropped.
        g_back[w].donorModel = strtoull(ini.get(k + "_donor_model").c_str(), nullptr, 16);
        g_back[w].donorLook = ini.geti(k + "_donor_look", -1);
        g_back[w].donor = g_back[w].donorModel && g_back[w].donorLook >= 0 ? items(k + "_donor") : std::vector<uint32_t>{};
        if (g_back[w].donor.empty()) g_back[w].donorModel = 0, g_back[w].donorLook = -1;
        g_back[w].base = items(k + "_base");
        g_back[w].before = pieces(k + "_before");
        g_back[w].restored = ini.geti(k + "_restored", 0) != 0;
        g_back[w].paused = ini.geti(k + "_paused", 0) != 0;
        g_record[w] = ini.geti(k + "_record", 0) != 0;
        g_back[w].self = pieces(k + "_self");
        g_back[w].chosen = items(k + "_chosen");
        g_back[w].settled = items(k + "_settled");
        g_custom[w].add = pieces(k + "_add");
        g_custom[w].off = items(k + "_off");
    }
}
std::string snapList(const std::vector<metaped::Worn>& v) {
    std::string snap;
    for (const metaped::Worn& x : v)
        snap += (snap.empty() ? "" : ",") + metaped::wornToken(x);
    return snap;
}
void save() {
    util::Ini ini;
    for (int w = 0; w < 2; ++w) {
        const std::string k = w ? "jason" : "lucia";
        ini.set(k + "_model", g_st[w].model ? util::fmt("%016llX", (unsigned long long)g_st[w].model) : "");
        ini.seti(k + "_look", g_st[w].look);
        ini.seti(k + "_on", g_st[w].on ? 1 : 0);
    }
    ini.seti("keep", g_keep ? 1 : 0);
    ini.seti("match", g_match ? 1 : 0);
    ini.seti("mode", g_mode);
    auto list = [](const std::vector<uint32_t>& v) {
        std::string out;
        for (uint32_t i : v) out += (out.empty() ? "" : ",") + util::fmt("%08X", i);
        return out;
    };
    for (int w = 0; w < 2; ++w) {
        const std::string k = w ? "jason" : "lucia";
        ini.seti(k + "_guard", g_back[w].guard ? 1 : 0);
        ini.seti(k + "_record", g_record[w] ? 1 : 0);
        ini.set(k + "_donor", list(g_back[w].donor));
        ini.set(k + "_donor_model", g_back[w].donorModel ? util::fmt("%016llX", (unsigned long long)g_back[w].donorModel) : "");
        ini.seti(k + "_donor_look", g_back[w].donorLook);
        ini.set(k + "_base", list(g_back[w].base));
        ini.set(k + "_before", snapList(g_back[w].before));
        ini.seti(k + "_restored", g_back[w].restored ? 1 : 0);
        ini.seti(k + "_paused", g_back[w].paused ? 1 : 0);
        ini.set(k + "_self", snapList(g_back[w].self));
        ini.set(k + "_chosen", list(g_back[w].chosen));
        ini.set(k + "_settled", list(g_back[w].settled));
        ini.set(k + "_add", snapList(g_custom[w].add));
        ini.set(k + "_off", list(g_custom[w].off));
    }
    ini.save(path(), "# Aerosine: Wear Their Look (Model Changer). Jason and Lucia each wear a character's look and stay themselves.\n");
}
// 1 Jason, 0 Lucia, -1 neither (a model you became, an NPC you play as).
int who(const Ped& p) {
    if (!game::exists(p)) return -1;
    for (uint32_t h : {kLucia, kJason})
        if (PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(h)) == p) return h == kJason ? 1 : 0;
    return -1;
}
std::string modelLabel(uint64_t model) { return models::prettyName(peds::nameOf(model)); }

// The body each human model is built on, from the game's ped data (tools/re/gen_ped_bodies.py).
struct BodyRow { uint32_t hash; char body; int scale; };
const BodyRow kBodies[] = {
#include "ped_bodies.inc"
};
}  // namespace
char bodyOf(uint64_t model) {
    const models::Model* m = models::find(models::PEDS, model);
    if (!m || m->category.rfind("Animals", 0) == 0) return 0;  // an animal has no human body (crr_..._m_00 isn't a man)
    const uint32_t h = util::joaat(m->name.c_str());
    const BodyRow* end = kBodies + sizeof(kBodies) / sizeof(kBodies[0]);
    const BodyRow* r = std::lower_bound(kBodies, end, h, [](const BodyRow& a, uint32_t v) { return a.hash < v; });
    if (r != end && r->hash == h) return r->body;
    // Not in the game's data of this build: the name's sex part (a_f_y_..., ig_..._m_00), when it has one.
    const std::string n = util::lower(m->name);
    if (n.find("_f_") != std::string::npos) return 'f';
    if (n.find("_m_") != std::string::npos) return 'm';
    return 0;
}
// 0.15.5 (#494): only what the game's data itself says about a model of this name, never a guess: its body and its size
// (x 1000). 0: it isn't in there.
char bodyData(const std::string& name, int* scale) {
    const uint32_t h = util::joaat(name.c_str());
    const BodyRow* end = kBodies + sizeof(kBodies) / sizeof(kBodies[0]);
    const BodyRow* r = std::lower_bound(kBodies, end, h, [](const BodyRow& a, uint32_t v) { return a.hash < v; });
    if (r == end || r->hash != h) return 0;
    *scale = r->scale;
    return r->body;
}
namespace {
// Which lead a body's look fits: 0 Lucia, 1 Jason, -1 either / not known (a child, a model not in the data).
int leadFor(char body) { return body == 'f' || body == 'F' ? 0 : body == 'm' || body == 'M' || body == 'b' ? 1 : -1; }

// Worker fiber: remember the parts that say whose look it is: the head, body and hair pieces the dressing brought that
// weren't on before (clothes aren't among them, so taking clothes off isn't "the game put its look back"). Collected over
// the moments the look takes to land and settle, so a look that lands in steps, or that the game undoes at once, is
// still known by its own pieces.
// `old`: when another look was on (a switch of looks, Wear Again), its watched pieces. 0.13.1, in game: switching from
// Sexyy Red to Cs Mandy, the first read still showed Sexyy Red's pieces and they were taken for Mandy's (her head
// included), so the next check found "the look" off and the put-back had nothing left to watch. Now an outgoing look's
// piece counts only if it's still on once the new look has settled (a piece the two share; the same look again).
void remember(int w, const Ped& p, const std::vector<metaped::Component>& before, const std::vector<uint64_t>& old = {}) {
    auto isOld = [&old](uint64_t d) { return std::find(old.begin(), old.end(), d) != old.end(); };
    auto had = [&before, &isOld](uint64_t d) {
        return !isOld(d) && std::any_of(before.begin(), before.end(), [d](const metaped::Component& c) { return c.def == d; });
    };
    std::vector<uint64_t> got;
    uint64_t head = 0;
    auto collect = [&](const std::vector<metaped::Component>& look) {
        for (const metaped::Component& c : look) {
            if (g_defCat.size() > 2000) g_defCat.clear();
            g_defCat[c.def] = c.cat;
            if ((metaped::bodyPart(c.cat) || metaped::hair(c.cat)) && !had(c.def) && std::find(got.begin(), got.end(), c.def) == got.end()) {
                got.push_back(c.def);
                if (isHeadCat(c.cat) && !head) head = c.def;
            }
        }
    };
    std::vector<metaped::Component> last, now;
    ids(p, &last);
    collect(last);
    for (int i = 0, still = 0; i < 20 && still < 3; ++i) {
        WAIT(200);
        if (!game::exists(p) || !ids(p, &now)) break;
        collect(now);
        still = metaped::differs(last, now) ? 0 : still + 1;
        last = now;
    }
    auto inLast = [&last](uint64_t d) { return std::any_of(last.begin(), last.end(), [d](const metaped::Component& c) { return c.def == d; }); };
    got.erase(std::remove_if(got.begin(), got.end(), [&](uint64_t d) { return isOld(d) && !inLast(d); }), got.end());
    if (head && isOld(head) && !inLast(head)) {  // the outgoing look's head: the new one's, if it brought one
        head = 0;
        for (const metaped::Component& c : last)
            if (isHeadCat(c.cat) && std::find(got.begin(), got.end(), c.def) != got.end()) head = c.def;
    }
    g_expect[w] = got;  // empty: the look matches what they had (nothing to watch; the watcher leaves it be)
    // 0.13.1: the look's own head, when it brought one: the face is what a look is seen by. A report on Lucia (0.11.1 and
    // 0.12.1 logs: every look put back once 2.5 s after it went on, then 12 of 25-40 pieces watched) had her own face back
    // over the NPC's clothes while most watched pieces were still there, so "more than half" said the look was on.
    g_expectHead[w] = head;
    const bool headNow = !head || std::any_of(last.begin(), last.end(), [head](const metaped::Component& c) { return c.def == head; });
    if (!headNow) util::log("wear look: %s: the look's head %08X came and went again while it landed (the game put theirs back)", whoName(w), uint32_t(head));
}
// Is the look still on? More than half of its head / body / hair pieces are (a piece the two looks share doesn't keep a
// replaced head "on").
bool showing(int w, const Ped& p) {
    if (!g_watching[w]) return false;  // not put on this session yet (a load): put it on
    if (g_expect[w].empty()) return true;  // the look brought no head / body / hair of its own: nothing to tell it by
    std::vector<metaped::Component> now;
    if (!ids(p, &now)) return true;  // can't tell now (loading): don't act
    auto on = [&now](uint64_t d) { return std::any_of(now.begin(), now.end(), [d](const metaped::Component& c) { return c.def == d; }); };
    if (g_expectHead[w] && !on(g_expectHead[w])) return false;  // 0.13.1: their own face back is the look off
    size_t present = 0;
    for (uint64_t d : g_expect[w])
        if (on(d)) ++present;
    return present * 2 > g_expect[w].size();
}
// 0.13.1: what came off when the look is found off, for ViceHook.log: the watched pieces gone (by category), and what's in
// those categories now. Said at most once a minute per lead.
void sayWhatWent(int w, const Ped& p) {
#ifndef KEROSENE_LAB  // lab builds: every time
    static double last[2] = {-1e9, -1e9};
    if (util::now() - last[w] < 60.0) return;
    last[w] = util::now();
#endif
    std::vector<metaped::Component> now;
    if (!ids(p, &now)) return;
    std::string gone, inPlace;
    int n = 0;
    std::vector<uint32_t> cats;
    for (uint64_t d : g_expect[w]) {
        if (std::any_of(now.begin(), now.end(), [d](const metaped::Component& c) { return c.def == d; })) continue;
        ++n;
        const auto it = g_defCat.find(d);
        const uint32_t cat = it != g_defCat.end() ? it->second : 0;
        gone += util::fmt(" %s:%08X%s", cat ? metaped::name(cat).c_str() : "?", uint32_t(d), d == g_expectHead[w] ? "(head)" : "");
        if (cat && std::find(cats.begin(), cats.end(), cat) == cats.end()) cats.push_back(cat);
    }
    for (const metaped::Component& c : now)
        if (std::find(cats.begin(), cats.end(), c.cat) != cats.end()) inPlace += util::fmt(" %s:%08X", metaped::name(c.cat).c_str(), uint32_t(c.def));
    util::log("wear look: %s's look came off: %d of %zu watched pieces gone:%s; in their place:%s", whoName(w), n, g_expect[w].size(),
              gone.c_str(), inPlace.empty() ? " nothing" : inPlace.c_str());
}
bool has(const std::vector<uint32_t>& v, uint32_t x) { return std::find(v.begin(), v.end(), x) != v.end(); }
// Every piece on p, by item (and its category). False when it can't be read now (loading, a rebuild).
bool piecesOn(const Ped& p, std::vector<metaped::Worn>* out) {
    out->clear();
    if (!game::exists(p) || !metaped::worn(p, out, nullptr)) return false;
    out->erase(std::remove_if(out->begin(), out->end(), [](const metaped::Worn& x) { return !x.item; }), out->end());
    return !out->empty();
}
std::vector<uint32_t> itemsOf(const std::vector<metaped::Worn>& v, bool bodyOnly = false) {
    std::vector<uint32_t> out;
    for (const metaped::Worn& x : v)
        if ((!bodyOnly || metaped::bodyPart(x.cat)) && !has(out, x.item)) out.push_back(x.item);
    return out;
}
std::string named(const std::vector<metaped::Worn>& v) {
    std::string out;
    for (const metaped::Worn& x : v) out += (out.empty() ? "" : " ") + metaped::name(x.cat) + util::fmt(":%08X", x.item);
    return out.empty() ? "none" : out;
}
// Worker fiber: every piece a hidden ped of `model` wears in look `look` (-1: as the game makes it): made 25 m under you,
// invisible, frozen, without collision, deleted again. The way Saved NPCs learns a model's looks (wardrobe.cpp).
bool hiddenPieces(uint64_t model, int look, std::vector<metaped::Worn>* out) {
    out->clear();
    if (weatherfix::missionNow() == 1) return false;  // 0.15.5 (#454): no hidden peds during a mission
    const Ped me = game::me();
    Vector3 pos = game::coords(me);
    pos.z -= 25.f;
    game::loadModel(model, 6000);
    Ped h;
    const bool made = game::createHelperPed(model, pos, game::heading(me), &h);
    game::releaseModel(model);
    if (!made || !game::exists(h)) { util::log("way back: no hidden ped of 0x%016llX could be made", (unsigned long long)model); return false; }
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(h, TRUE, TRUE);
    ENTITY::SET_ENTITY_VISIBLE(h, FALSE);
    ENTITY::SET_ENTITY_COLLISION(h, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(h, TRUE);
    game::teleport(h, pos);
    ENTITY::FREEZE_ENTITY_POSITION(h, TRUE);
    std::vector<metaped::Worn> now;
    for (int i = 0; i < 40 && !piecesOn(h, &now); ++i) WAIT(50);  // built a moment after it's made
    bool ok = !now.empty();
    if (ok && look >= 0) {
        const std::vector<uint32_t> before = itemsOf(now);
        std::string why;
        ok = looks::wearToRead(h, look, &why) == looks::Result::Done;
        ENTITY::SET_ENTITY_VISIBLE(h, FALSE);
        // the look lands a frame or two later: wait for the pieces to change (it may be the look it was made in), then hold
        for (const double until = util::now() + 0.75; ok && itemsOf(now) == before && util::now() < until;) { WAIT(0); piecesOn(h, &now); }
        WAIT(100);
        piecesOn(h, &now);
        if (!ok) util::log("way back: look %d of 0x%016llX didn't go on the hidden ped: %s", look, (unsigned long long)model, why.c_str());
    }
    if (ok) *out = now;
    // Deleted only once its build has landed (IS_PED_READY_TO_RENDER, up to 2 s): a ped deleted while the game still builds
    // its look can take the game down with it.
    for (int i = 0; i < 40 && game::exists(h) && !vh::invoke<BOOL>(0x273014C35F437051ull, h); ++i) WAIT(50);
    WAIT(100);
    Ped gone = h;
    game::deleteEntity(gone);
    util::log("way back: the hidden ped of 0x%016llX (look %d) read and deleted", (unsigned long long)model, look);
    return ok && !out->empty();
}
// Worker fiber: what's known for lead w, filled in where it isn't: the worn look's pieces (exact) and their base.
void know(int w, const Ped& p) {
    if (weatherfix::missionNow() == 1) return;  // 0.15.5 (#454): asked again in free roam
    Back& b = g_back[w];
    const State& st = g_st[w];
    // Each hidden ped is a ped built and deleted (a stall of its own): one that found nothing is asked again after
    // kRetryHidden, or at once on your own Restore or Revert (0.11.1: it was tried again on every guard fix too).
    const uint64_t lookKey = st.model ^ (uint64_t(uint32_t(st.look) + 1) * 0x9E3779B97F4A7C15ull);
    const double t = util::now();
    if (st.model && (b.donor.empty() || b.donorModel != st.model || b.donorLook != st.look) &&
        (b.donorTried != lookKey || t - b.donorTriedAt > kRetryHidden)) {
        b.donorTried = lookKey;
        b.donorTriedAt = t;
        std::vector<metaped::Worn> v;
        if (hiddenPieces(st.model, st.look, &v)) {
            b.donor = itemsOf(v);
            b.donorModel = st.model;
            b.donorLook = st.look;
            b.cleanSig = 0;  // checked again against the pieces just learned
            util::log("way back: %s's look %d is %zu pieces: %s", modelLabel(st.model).c_str(), st.look, v.size(), named(v).c_str());
            save();
        }
    }
    if (b.base.empty() && t - b.baseTriedAt > kRetryHidden && game::exists(p)) {
        b.baseTriedAt = t;
        std::vector<metaped::Worn> v;
        if (hiddenPieces(game::modelOf(p), -1, &v)) {
            b.base = itemsOf(v, true);
            b.cleanSig = 0;
            util::log("way back: %s's model has %zu body pieces of its own", whoName(w), b.base.size());
            save();
        }
    }
}
const std::vector<uint32_t>& wardrobeOf(int w, bool fresh) {
    Back& b = g_back[w];
    if (fresh || util::now() - b.wardrobeAt > 5.0) {
        b.wardrobe = wardrobe::wornItems(&b.wardrobeOk);
        b.wardrobeAt = util::now();
    }
    return b.wardrobe;
}
// A piece the way back can do something about: clothing, accessories and hair (off by item), and the head and body (a
// fresh build). Tattoos, make-up and skin detail of the categories Kerosene has no name for come with the game's dressing
// and a build doesn't change them (diffBefore: "never worth a build"); counted here they sent the guard into rebuilding
// the lead for a piece no build removes (0.11.1).
wardroberules::Sort sortOf(const metaped::Worn& x) {  // 0.15.0: wardrobe clothing filed under the body is clothing
    return wardroberules::sortOf(wardrobe::wardrobeClothing(x.item), metaped::buildPart(x.cat), metaped::bodyPart(x.cat), metaped::listable(x.cat));
}
bool countable(uint32_t cat) { return metaped::listable(cat) || metaped::bodyPart(cat); }
bool wasBefore(const Back& b, uint32_t item) {
    return std::any_of(b.before.begin(), b.before.end(), [item](const metaped::Worn& y) { return y.item == item; });
}
// The look's pieces among `on` that aren't theirs, before their wardrobe is asked: not their base, not what they wore
// before the look, not chosen since. For the guard (its checks and its own fixes) also only what it can do something
// about (countable) and not what it left alone (settled); your own Restore and Revert still try everything, as before.
void lookPieces(const Back& b, const std::vector<metaped::Worn>& on, std::vector<metaped::Worn>* out, bool guard) {
    out->clear();
    for (const metaped::Worn& x : on)
        if (has(b.donor, x.item) && !has(b.base, x.item) && !has(b.chosen, x.item) && !wasBefore(b, x.item) &&
            !(guard && (!countable(x.cat) || has(b.settled, x.item))))
            out->push_back(x);
}
// What's on p (lead w) that is the look's and not theirs: a piece of the look's that isn't their base, their wardrobe's or
// one they wore before the look went on. -1: nothing known to check by (the look's pieces not read yet), or the
// ped unreadable now; else how many, listed in *left. The wardrobe (a walk of the whole inventory) is only read when
// a piece of the look is there to check against it.
int leftOver(int w, const Ped& p, std::vector<metaped::Worn>* left, bool freshWardrobe = false, bool guard = false) {
    left->clear();
    const Back& b = g_back[w];
    if (b.donor.empty()) return -1;  // (an exact list from a hidden ped, or one Restore worked out for itself just now)
    std::vector<metaped::Worn> on;
    if (!piecesOn(p, &on)) return -1;
    lookPieces(b, on, left, guard);
    if (left->empty()) return 0;
    const std::vector<uint32_t>& mine = wardrobeOf(w, freshWardrobe);
    left->erase(std::remove_if(left->begin(), left->end(), [&mine](const metaped::Worn& x) { return has(mine, x.item); }), left->end());
    return int(left->size());
}
}  // namespace
// 0.15.5 (#494 maqrashi): does lead p show the look of someone whose clothes are left alone (metaped::handsOff)? Told by the
// look's head and body on them, not by the switch: the game can have put their own look back, and a look that's switched off
// is still on them until the way back is done. While the look's own pieces aren't known: until the head they had before is back.
bool leftAlone(const Ped& p) {
    load();
    auto one = [](int w) { return g_st[w].model && !metaped::mayChange(g_st[w].model); };
    if (!one(0) && !one(1)) return false;  // asks the game nothing, nearly always
    const int w = who(p);
    if (w < 0 || !one(w)) return false;
    const Back& k = g_back[w];
    std::vector<metaped::Worn> on;
    if (!piecesOn(p, &on)) return g_st[w].on || k.guard;
    if (k.donor.empty() || k.donorModel != g_st[w].model || k.donorLook != g_st[w].look) {
        if (k.before.empty()) return g_st[w].on;
        return (g_st[w].on || k.guard) && std::none_of(on.begin(), on.end(), [&k](const metaped::Worn& x) { return isHeadCat(x.cat) && wasBefore(k, x.item); });
    }
    return std::any_of(on.begin(), on.end(), [&k](const metaped::Worn& x) {
        return metaped::buildPart(x.cat) && has(k.donor, x.item) && !has(k.base, x.item);
    });
}
// Worker fiber: a lead whose look is off, but whose fresh build has the head of someone who is left alone again (the game gives
// it the outfit it made for that look). The wardrobe's dressing is refused on them then, and it's what puts that right for any
// other look: so their own model's look 0 goes on first, whole. False: they still show it.
bool ownLookFirst(const Ped& p) {
    if (!metaped::handsOff(p)) return true;
    std::string why;
    const looks::Result r = looks::wearFrom(p, game::modelOf(p), 0, &why);
    for (const double until = util::now() + 1.0; r == looks::Result::Done && metaped::handsOff(p) && util::now() < until;) WAIT(50);
    const bool ok = !metaped::handsOff(p);
    util::log("way back: still in a look that's never changed piece by piece: their own model's look 0 first: %s%s%s", ok ? "ok" : looks::text(r),
              why.empty() ? "" : ", ", why.c_str());
    return ok;
}
namespace {
bool g_byPiece = false;   // the way back put on or took off a piece by itself (0.13.1: then the look is built again whole)
// Worker fiber: the look's pieces off lead w (on p): clothes, accessories and hair one by one, by item. False when a piece
// of the look's head or body is among them (it can't just come off: they need building again).
bool takeOffPieces(int w, const Ped& p, const std::vector<metaped::Worn>& left) {
    bool body = false;
    for (const metaped::Worn& x : left) {
        if (metaped::bodyPart(x.cat) && sortOf(x) != wardroberules::Sort::Clothing) { body = true; continue; }
        std::string why;
        if (!metaped::removeItem(p, x.item, &why))
            util::log("way back: %s: %s:%08X wouldn't come off: %s", whoName(w), metaped::name(x.cat).c_str(), x.item, why.c_str());
        else g_byPiece = true;
    }
    return !body;
}
// How lead w (on p) differs from what they wore before their first look (g_back[w].before): pieces to take off (not worn
// then: clothes, accessories, hair), pieces to put back (worn then), and head or body pieces that differ (those only a
// fresh build can change). False when the ped can't be read now.
// body: a head or body piece differs (a fresh build's job); other: a piece of a category with no name differs (tattoos,
// makeup, skin detail: the game's dressing brings them, a build doesn't change them, and they're never worth a build).
// missingBody: body parts a build doesn't decide (nails, eyes, teeth, lashes, colouring) worn then and not now: put back
// by their key like clothes. A nail job applied with Kerosene isn't in the story record, so no build ever gives it back:
// counted as "the head or body differs" it failed every Restore and sent the guard into rebuilding the lead every half
// second, every session (#116, nathanielpj90-ctrl: 15 fps and 675 hitches). One of those on them that isn't what they
// wore is the build's (their record's): never worth a build either, unless it's the look's own (`b`: its pieces, less
// the ones every ped of their model has).
struct Diff {
    std::vector<metaped::Worn> extra, missing, missingBody;
    bool body = false, other = false;
    bool kept = false;  // a body part the build gave them stays (it's the build's, or theirs wouldn't go back on): never redressed for
    bool empty() const { return extra.empty() && missing.empty() && missingBody.empty() && !body && !other; }
};
bool diffBefore(const std::vector<metaped::Worn>& want, const Ped& p, Diff* d, const Back* b = nullptr) {
    *d = Diff{};
    std::vector<metaped::Worn> on;
    if (!piecesOn(p, &on)) return false;
    auto in = [](const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& x) { return x.item == item; }); };
    // A piece of a category that isn't clothing, an accessory or hair (the body, and the categories Kerosene has no name
    // for: tattoos, makeup, skin detail) comes with the build and the game's dressing, not one by one: in game
    // (2026-12-11) eight of them "didn't go back on" by key, 4 s of loads, and the next dressing brought them all. What a
    // dressing doesn't bring (a barber's make-up, bought tattoos) goes on last, with detailsBack (0.15.5).
    for (const metaped::Worn& x : on) {
        if (in(want, x.item)) continue;
        const wardroberules::Sort s = sortOf(x);
        if (s == wardroberules::Sort::Build) d->body = true;
        else if (s == wardroberules::Sort::Body) (b && has(b->donor, x.item) && !has(b->base, x.item) ? d->body : d->kept) = true;  // the look's: a build takes it
        else if (s == wardroberules::Sort::Other) d->other = true;
        else d->extra.push_back(x);
    }
    for (const metaped::Worn& x : want) {
        if (in(on, x.item)) continue;
        const wardroberules::Sort s = sortOf(x);
        if (s == wardroberules::Sort::Build) d->body = true;
        else if (s == wardroberules::Sort::Body) d->missingBody.push_back(x);
        else if (s == wardroberules::Sort::Other) d->other = true;
        else d->missing.push_back(x);
    }
    return true;
}
// Worker fiber: lead w (on p) made to wear exactly what they wore before their first look, piece by piece: extra pieces
// off by item, missing ones back on by their own key (loaded first). True when only the head or body (if anything)
// still differs; *d says what's left.
bool g_saidKept = false;  // said once per way back (each dressing checks again)
bool exact(int w, const std::vector<metaped::Worn>& want, const Ped& p, Diff* d) {
    // A piece that didn't go on isn't tried again (each try waits for its files). One that went on and was then replaced
    // is: 0.13.1, in game, Jason's T-shirt went back on, the game put the one of the outfit it keeps for him in its place,
    // that one came off in the next pass, and his own was never put back: he was left without a shirt.
    std::vector<uint32_t> tried;
    const Back* look = &g_back[w];
    auto untried = [&tried](std::vector<metaped::Worn>& v) {
        v.erase(std::remove_if(v.begin(), v.end(), [&tried](const metaped::Worn& x) { return std::find(tried.begin(), tried.end(), x.item) != tried.end(); }),
                v.end());
    };
    std::vector<uint32_t> offLast;  // what the last pass took off
    bool keptHere = false;
    for (int pass = 1; pass <= 3; ++pass) {
        if (!diffBefore(want, p, d, look)) return false;
        untried(d->missing);
        untried(d->missingBody);
        if (d->extra.empty() && d->missing.empty() && d->missingBody.empty()) break;
        util::log("way back: %s against what they wore (pass %d): off %s; back on %s%s%s", whoName(w), pass,
                  named(d->extra).c_str(), named(d->missing).c_str(), d->missingBody.empty() ? "" : "; body parts back on ",
                  d->missingBody.empty() ? "" : named(d->missingBody).c_str());
        for (const metaped::Worn& x : d->extra) metaped::removeItem(p, x.item, nullptr);
        if (!d->extra.empty()) g_byPiece = true;
        // 0.13.1: the same pieces back after they came off: the game fills them from the outfit it keeps for the lead
        // (a story outfit: the necklace and top that wouldn't come off in "Can't remove Lucia's clothes"). Written, in
        // this frame, without them, there's nothing to fill them from (wardrobe.cpp, keepOffForGood).
        const bool again = std::any_of(d->extra.begin(), d->extra.end(), [&offLast](const metaped::Worn& x) { return has(offLast, x.item); });
        if (again && !keptHere && weatherfix::missionNow() != 1) {  // 0.15.5: nothing written during a mission
            std::string why;
            keptHere = true;
            const bool kept = wardrobe::keepInSave(p, w == 1 ? kJason : kLucia, &why);
            util::log("way back: %s: the game put %s back after it came off (the outfit it keeps for them): %s", whoName(w), named(d->extra).c_str(),
                      kept ? "kept outfit written without them" : ("kept outfit not written: " + why).c_str());
        }
        offLast = itemsOf(d->extra);
        std::vector<metaped::Worn> back = d->missing;
        back.insert(back.end(), d->missingBody.begin(), d->missingBody.end());
        bool room = true;
        for (const metaped::Worn& x : back) {
            metaped::PieceKey k = x.key;
            if (x.keyAt < 0 && !(x.style && metaped::pieceKey(p, x.item, &k, nullptr, x.style)) && !metaped::pieceKey(p, x.item, &k)) {
                tried.push_back(x.item);
                util::log("way back: %s:%08X has no key for this body: it can't go back on by itself", metaped::name(x.cat).c_str(), x.item);
                continue;
            }
            for (int i = 0; i < 40 && metaped::pieceLoaded(k) == 0; ++i) {
                if (i % 10 == 0) metaped::requestPiece(k, nullptr);
                WAIT(50);
            }
            // 0.15.5 (#551): what came off above may still count for a moment. With no room it's tried again next pass
            if (metaped::full(p, x.item) && (!room || !(room = metaped::waitRoom(p, x.item)))) {
                util::log("way back: %s:%08X not put back on yet: %d pieces are on", metaped::name(x.cat).c_str(), x.item, metaped::kMostPieces);
                continue;
            }
            if (!metaped::wearPiece(p, k)) {
                tried.push_back(x.item);
                util::log("way back: %s:%08X didn't go back on", metaped::name(x.cat).c_str(), x.item);
            } else {
                g_byPiece = true;
            }
        }
        WAIT(300);
    }
    if (wardrobe::restyle(p, whoName(w), want)) g_byPiece = true;  // 0.15.5 (#546): worn as they were (tucked, rolled...)
    // Only clothing, accessories and hair count against the result: a head or body differing is d->body (a fresh build's
    // job). A body part they wore that wouldn't go back on (not in their story record, and no key for it on this body) is
    // left as the build made it, and said: no build gives it back, so it never fails the way back.
    if (!diffBefore(want, p, d, look)) return false;
    d->missing.erase(std::remove_if(d->missing.begin(), d->missing.end(),
                                    [](const metaped::Worn& x) { return sortOf(x) != wardroberules::Sort::Clothing && !metaped::hair(x.cat); }),
                     d->missing.end());
    if (!d->missingBody.empty()) {
        if (!g_saidKept)
            util::log("way back: %s: %s didn't go back on and no build brings them (not in their story record): left as built",
                      whoName(w), named(d->missingBody).c_str());
        g_saidKept = true;
        d->missingBody.clear();
        d->kept = true;
    }
    return d->extra.empty() && d->missing.empty();
}

// 0.13.1, in game: after Restore Original Character Jason's own trousers went back on piece by piece over the build of
// the game's outfit (shorts), and his body showed through them. The game decides what of the body its clothes hide only
// when it builds a whole look (the same as clothes on a look, wearlook::bake), so after the way back puts pieces on or
// off by itself, the lead is built again as a whole from what they wear (metaped::rebuild), and anything the build drops
// goes back on by its key. Worker fiber.
void buildWhole(int w, const Ped& p, const std::vector<metaped::Worn>& target) {
    std::vector<metaped::Worn> before, after;
    std::vector<metaped::Component> pre, now;
    if (!piecesOn(p, &before) || !metaped::look(p, &pre, nullptr)) return;
    std::string why;
    if (!metaped::rebuild(p, &why)) return util::log("way back: %s not built again as a whole: %s", whoName(w), why.c_str());
    const double t0 = util::now();
    for (int still = 0; still < 4 && util::now() - t0 < 4.0;) {  // the build lands a moment later, then the look is still for 0.6 s
        WAIT(150);
        if (!game::exists(p) || !metaped::look(p, &now, nullptr)) continue;
        still = metaped::differs(pre, now) || util::now() - t0 < 0.3 ? 0 : still + 1;
        pre = now;
    }
    if (!piecesOn(p, &after)) return;
    std::vector<metaped::Worn> gone;
    for (const metaped::Worn& x : before)
        if (std::none_of(after.begin(), after.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) gone.push_back(x);
    util::log("way back: %s built again as a whole after pieces changed one by one: %zu pieces before, %zu after%s%s", whoName(w), before.size(),
              after.size(), gone.empty() ? "" : "; dropped ", gone.empty() ? "" : named(gone).c_str());
    if (!gone.empty() && !target.empty()) {
        Diff d;
        exact(w, target, p, &d);  // what the build dropped, back on by its key
    }
}

// Worker fiber: lead w exactly as before their look, nothing of it left and nothing added. The game's held outfit
// cleared, built afresh from their story record (`rebuild`), dressed from their wardrobe; then piece by piece:
//   - what they wore before their first look known (g_back[w].before, taken when it went on): exactly that, every piece
//     (extra off, missing back on), and a fresh build again if the head or body differs;
//   - not known (a look worn before this build): every piece of the look (read off a hidden ped) that isn't their base
//     or their wardrobe's comes off.
// Then watched `watchSeconds` (the game can put pieces back). True when it holds; what they wear is kept as them.
// `toTarget` false (an outfit goes on next): only the look comes off; what they wore before isn't put back.
// 0.14.0, worker fiber: lead w's own head and body written back into the outfits the game keeps for them, before they're
// built afresh from their story record. While a look was written there (holdInRecord), the build gave them the look's
// head and body, and nothing put theirs back (the second lab log of 19 Dec: "The game keeps dressing Lucia in that look",
// and a restore point taken with the look's head). Their own model's look 0 has their head and body (in game: Lucia's
// 144E6EE3, 492EEE75, 07D27AF3); its hair and clothes are the wardrobe's and the way back's to put right after the build.
struct OwnLook { bool tried = false, read = false; std::vector<uint32_t> items; uint32_t head = 0; };
bool holdInRecord(int w, const Ped& p, const State& st, const OwnLook& o, int rounds, bool back = false);
// 0.14.0 (third lab log, 19 Dec): written as soon as their own head showed, the game's fill a moment later (read before
// the write: the look) had put the look's head back, and that was written: Lucia came back with the look's head and body
// over and over. Now the same rounds as the look's: their own look 0 on, the whole of their own head and body seen
// steady, written, and watched for a second; on again if the game filled the look back in.
bool ownRecordBack(int w, const Ped& p) {
    if (!g_record[w]) return true;
    if (!game::exists(p)) return false;
    State st;
    st.model = game::modelOf(p);
    st.look = 0;
    OwnLook o;
    std::vector<metaped::Worn> v;
    const bool hidden = hiddenPieces(st.model, 0, &v);  // never ownLook(): that one sets the look's pieces for the way back
    if (!hidden) v = g_back[w].before;                   // failing that, what they wore before their first look
    std::string list;
    for (const metaped::Worn& x : v) {
        if (!metaped::bodyPart(x.cat) || sortOf(x) == wardroberules::Sort::Clothing) continue;  // head and body only: hair is the wardrobe's
        o.items.push_back(x.item);
        if (isHeadCat(x.cat) && !o.head) o.head = x.item;
        list += util::fmt(" %s:%08X", metaped::name(x.cat).c_str(), x.item);
    }
    o.tried = true;
    o.read = o.head != 0 && o.items.size() >= 3;
    util::log("way back: %s's own head and body (%s): %zu pieces:%s", whoName(w), hidden ? "their model's look 0, a hidden ped" : "as before the look",
              o.items.size(), list.c_str());
    if (!o.read) {
        util::log("way back: %s's own head and body couldn't be read: the outfits the game keeps for them aren't written back", whoName(w));
        return false;
    }
    const bool kept = holdInRecord(w, p, st, o, 4, true);
    util::log("way back: %s's own head and body (head %08X) written back as the outfits the game keeps for them: %s", whoName(w), o.head,
              kept ? "ok" : "FAILED (the game kept the look's)");
    if (kept) { g_record[w] = false; save(); }
    return kept;
}

// 0.15.5 (#454): is lead w's look on p now? 1 yes, 0 no, -1 can't tell (its pieces were never read).
int lookSeen(int w, const Ped& p) {
    if (g_watching[w] && !g_expect[w].empty()) return showing(w, p) ? 1 : 0;
    const Back& b = g_back[w];
    if (b.donor.empty() || b.donorModel != g_st[w].model || b.donorLook != g_st[w].look) return -1;
    std::vector<metaped::Worn> on, left;
    if (!piecesOn(p, &on)) return -1;
    lookPieces(b, on, &left, false);
    // its head or body, not make-up or nails: those can stay on over their own (in game, 2026-12-29: undressed again and again for them)
    if (std::any_of(left.begin(), left.end(), [](const metaped::Worn& x) { return metaped::buildPart(x.cat); })) return 1;
    return g_watching[w] && left.size() >= 3 ? 1 : 0;  // a look on their own body: its clothes, while they haven't come off yet
}
// 0.15.5 (#454), worker fiber: the look off p (lead w) during a mission, in place: their own model's look 0 (their head and
// body), then what they wore before the look, piece by piece. No fresh build, no hidden ped, and what the game keeps for
// them isn't touched (the light half of restoreLead). False: the look is still on them, whole.
// 0.15.5: tattoos, make-up, nails and skin detail as they were before the look. The way back only counted those as "other" and
// waited for the wardrobe's dressing to bring them; in game (2026-12-29) three dressings brought none of Lucia's 21, and she was
// called back exactly as she was. A saved outfit puts the same pieces on one by one, so its 1:1 pass does it here too. Clothes,
// hair, head and body stay as the way back left them. Returns how many pieces it put right.
// whole: set when a hair or brow colour changed with it, for which the 1:1 pass built them again as a whole.
int detailsBack(int w, const Ped& p, const std::vector<metaped::Worn>& target, bool* whole = nullptr) {
    std::vector<metaped::Worn> on, want, left;
    if (target.empty() || !piecesOn(p, &on)) return 0;
    const Back& b = g_back[w];
    auto in = [](const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& x) { return x.item == item; }); };
    auto detail = [](const metaped::Worn& x) { return metaped::facePiece(x.cat) || sortOf(x) == wardroberules::Sort::Other; };
    // brows, nails and colours the build gave them come off only when their own are known and can go on: never a face or hands without
    auto keyed = [&p](const metaped::Worn& x) { metaped::PieceKey k; return x.keyAt >= 0 || wardrobe::buildKey(p, x.item, &k, metaped::styleOf(x)); };
    std::vector<uint32_t> no;
    bool face = false;
    for (const metaped::Worn& x : target) {
        if (!detail(x)) continue;
        face = face || metaped::facePiece(x.cat);
        if (!in(on, x.item) && !keyed(x)) no.push_back(x.item);
    }
    face = face && std::none_of(target.begin(), target.end(), [&no](const metaped::Worn& x) { return metaped::facePiece(x.cat) && has(no, x.item); });
    std::vector<metaped::Worn> dropped;
    int off = 0, back = 0;
    for (const metaped::Worn& x : on) {
        const bool goes = !in(target, x.item) && detail(x) && (metaped::facePiece(x.cat) ? face : has(b.donor, x.item) && !has(b.base, x.item));
        if (goes) ++off, dropped.push_back(x);
        else want.push_back(x);  // a tattoo got while in the look stays
    }
    const std::vector<metaped::Worn> stays = want;
    for (const metaped::Worn& x : target) {
        if (in(on, x.item) || !detail(x) || has(no, x.item)) continue;
        if (tattoos::isOff(w, x.item) || std::any_of(stays.begin(), stays.end(), [&](const metaped::Worn& y) {
                return !in(target, y.item) && tattoos::is(y.cat) && tattoos::clash(x.item, y.item); })) continue;  // taken off, or a newer one is in its place
        want.push_back(x);
        ++back;
    }
    if (!off && !back) return 0;
    const bool colour = std::any_of(dropped.begin(), dropped.end(), [](const metaped::Worn& x) { return wardrobe::colourNeedsBuild(x.item); }) ||
                        std::any_of(want.begin(), want.end(), [&](const metaped::Worn& x) { return !in(on, x.item) && wardrobe::colourNeedsBuild(x.item); });
    wardrobe::wearExactly(p, want, whoName(w), &left, true);
    if (colour && g_applying) buildWhole(w, p, target);  // (the 1:1 pass builds nothing while a look goes on or off)
    if (whole) *whole = colour;
    if (std::vector<metaped::Worn> now; std::any_of(left.begin(), left.end(), [&](const metaped::Worn& x) { return metaped::facePiece(x.cat) && in(target, x.item); }) && piecesOn(p, &now)) {
        for (const metaped::Worn& x : dropped)  // their own didn't stay on: the build's again
            if (metaped::facePiece(x.cat) && !has(b.donor, x.item) && !in(now, x.item)) now.push_back(x);
        std::vector<metaped::Worn> rest;
        wardrobe::wearExactly(p, now, whoName(w), &rest, true);
    }
    util::log("way back: %s: tattoos, make-up and skin detail: %d back on, %d off%s%s", whoName(w), back, off, left.empty() ? "" : "; not as before: ",
              left.empty() ? "" : named(left).c_str());
    return std::max(0, off + back - int(left.size()));  // what it could change: 0, no use in trying again
}
bool undress(int w, const Ped& p, const char* what) {
    if (!game::exists(p) || ENTITY::IS_ENTITY_DEAD(p)) return false;
    if (lookSeen(w, p) == 0) return true;
    struct Busy { Busy() { g_applying = true; wardrobe::recordHeld(false); } ~Busy() { g_applying = false; wardrobe::recordHeld(true); } } busy;
    Back& b = g_back[w];
    const State st = g_st[w];
    std::vector<metaped::Worn> want = !b.before.empty() && !b.restored ? b.before : !b.self.empty() ? b.self : b.before;
    want.erase(std::remove_if(want.begin(), want.end(), [&b](const metaped::Worn& x) { return has(b.settled, x.item); }), want.end());
    const int whole = failsafe::health(p, w);  // in the look
    std::string why;
    const looks::Result r = looks::wearFrom(p, game::modelOf(p), 0, &why);
    if (r != looks::Result::Done) {
        util::log("wear look: %s's look didn't come off (%s): %s (%s)", whoName(w), what, looks::text(r), why.c_str());
        return false;
    }
    for (const double until = util::now() + 3.0; lookSeen(w, p) == 1 && util::now() < until;) WAIT(100);  // it lands a moment later
    Diff d;
    g_saidKept = false;
    const bool same = !want.empty() && exact(w, want, p, &d);
    if (!game::exists(p)) return false;
    if (whole != 0 && failsafe::health(p, w) == 0) {  // never left without a head or body: the look back, as it was
        util::log("wear look: %s has no head or body without the look: it stays on (%s)", whoName(w), what);
        looks::wearFrom(p, st.model, st.look, &why);
        return false;
    }
    const bool off = lookSeen(w, p) != 1;
    if (std::vector<metaped::Worn> on, left; off && !b.donor.empty() && piecesOn(p, &on)) {  // the look's make-up and nails, where theirs has none in its place
        lookPieces(b, on, &left, false);
        left.erase(std::remove_if(left.begin(), left.end(), [](const metaped::Worn& x) { return !metaped::facePiece(x.cat); }), left.end());
        for (const metaped::Worn& x : left) metaped::removeItem(p, x.item, &why);
        if (!left.empty()) util::log("wear look: %s: the look's own make-up and nails off too: %s", whoName(w), named(left).c_str());
    }
    if (off) detailsBack(w, p, want);
    util::log("wear look: %s's look %s for %s: %s", whoName(w), off ? "is off" : "is STILL ON", what,
              want.empty() ? "their own look 0 (what they wore before isn't known)" : same ? "in what they wore before it" :
              ("their own head and body; left: " + named(d.extra) + "; missing: " + named(d.missing)).c_str());
    if (!off) return false;
    g_watching[w] = false;
    g_expect[w].clear();
    g_expectHead[w] = 0;
    if (!want.empty()) b.self = want;
    return true;
}

bool restoreLead(int w, Ped p, bool rebuild, double watchSeconds, const char* why, bool toTarget = true) {
    if (weatherfix::missionNow() == 1) {  // 0.15.5 (#454): the light way; the guard sees to the rest in free roam
        g_rebuildRefused = true;
        g_back[w].guard = true;
        const bool off = undress(w, p, why);
        std::vector<metaped::Worn> on;
        if (off && toTarget && std::string(why) != "the guard") g_finish[w] = true, g_finishSig[w] = piecesOn(p, &on) ? outfitSig(on) : 0;
        return off;
    }
    g_finish[w] = false;
    struct NotKept { NotKept() { wardrobe::recordHeld(false); } ~NotKept() { wardrobe::recordHeld(true); } } notKept;
    g_rebuildRefused = false;
    g_saidKept = false;
    g_byPiece = false;
    know(w, p);
    Back& b = g_back[w];
    std::vector<metaped::Worn> now, left;
    piecesOn(p, &now);
    util::log("way back: %s (%s): on them now: %s", whoName(w), why, named(now).c_str());
    // What they're put back in, piece for piece: what they wore before their first look (Restore); else, when they're built
    // afresh (which drops what the wardrobe doesn't hold), what they wore when last seen without the look. A guard
    // put-back that needs no fresh build only takes the look's pieces off: what else they wear now is theirs.
    const bool first = !b.before.empty() && !b.restored;
    std::vector<metaped::Worn> target = !toTarget ? std::vector<metaped::Worn>{} : first ? b.before : rebuild ? b.self : std::vector<metaped::Worn>{};
    // never a piece the guard left alone (it's the look's): an earlier build could have kept one as them
    target.erase(std::remove_if(target.begin(), target.end(), [&b](const metaped::Worn& x) { return has(b.settled, x.item); }), target.end());
    if (!target.empty()) util::log("way back: %s %s: %s", whoName(w), first ? "before the look" : "as last seen without the look", named(target).c_str());
    // The look's pieces couldn't be read off a hidden ped: worked out here, for this Restore only (never kept: a guess
    // could take a piece of theirs for the look's). What's on them that the target doesn't have, or failing that, what
    // isn't their wardrobe's or base.
    const bool guessed = b.donor.empty();
    if (guessed) {
        const std::vector<uint32_t>& mine = wardrobeOf(w, true);
        for (const metaped::Worn& x : now) {
            const bool theirs = !target.empty() ? std::any_of(target.begin(), target.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })
                                                : has(mine, x.item) || has(b.base, x.item);
            if (!theirs && !has(b.donor, x.item)) b.donor.push_back(x.item);
        }
        util::log("way back: the look's pieces worked out from what's on them (no hidden ped): %s", named(now).c_str());
    }
    struct Forget { Back& b; bool on; ~Forget() { if (on) { b.donor.clear(); b.donorModel = 0; b.donorLook = -1; } } } forget{b, guessed};
    const uint32_t lead = w ? kJason : kLucia;
    const bool guard = std::string(why) == "the guard";  // the guard's own put-backs: one build (it comes again if needed)
    auto dressed = [] { return ownLookFirst(game::me()) && wardrobe::dressFromWardrobe(false); };
    auto clean = [&](Diff* d) {  // true when nothing of the look is on them and (with a target) they wear exactly that
        p = game::me();
        if (metaped::handsOff(p)) {  // 0.15.5 (#494): nothing goes on or comes off that look: their own first
            *d = Diff{};
            d->body = true;
            return false;
        }
        if (!target.empty()) return exact(w, target, p, d) && !d->body;
        int n = leftOver(w, p, &left, true, guard);
        for (int pass = 0; pass < 3 && n > 0; ++pass) {
            if (!takeOffPieces(w, p, left)) break;
            WAIT(400);
            n = leftOver(w, p, &left, false, guard);
        }
        d->body = n > 0;
        d->extra = left;
        return n == 0;
    };
    Diff d;
    bool ok = false;
    // One fresh build, then dressing in place: the game can give the new ped the outfit it composed for the look a moment
    // later (in game, 2026-12-11: override 51181400 after each build, the head or body of the look with it), so the
    // outfit it holds is cleared and they're dressed from their wardrobe again, in place (no second build, nothing seen),
    // up to three times. A second build only when that doesn't do it.
    if (g_record[w] && rebuild) ownRecordBack(w, game::me());  // 0.14.0: else the build gives them the look's head and body
    for (int round = 1; round <= (guard ? 1 : 2) && !ok; ++round) {
        wardrobe::clearHeldOutfit();  // the outfit the game holds for them (it can hold the look): kept for Restore Story Outfit
        if (rebuild) {
            const bool rebuilt = game::rebuildStoryCharacter(lead);
            util::log("way back: %s built afresh from their story record: %s", whoName(w), rebuilt ? "ok" : "FAILED");
            if (!rebuilt) { g_rebuildRefused = true; break; }  // another try would build them again from wherever this one left control
        }
        for (int dress = 1; dress <= (guard ? 2 : 3) && !ok; ++dress) {
            WAIT(dress == 1 ? 150 : 300);
            wardrobe::clearHeldOutfit();
            const bool on = dressed();
            WAIT(250);
            ok = clean(&d);
            util::log("way back: %s, build %d, dressing %d (wardrobe %s): %s", whoName(w), round, dress, on ? "dressed" : "not dressed",
                      ok ? (d.other ? "clean but for tattoos, makeup or skin detail" : d.kept ? "clean but for body parts the build gives them" : "clean")
                         : (d.body ? "the head or body differs" : ("left: " + named(d.extra) + "; missing: " + named(d.missing)).c_str()));
            if (ok && d.other && dress < (guard ? 2 : 3)) { ok = false; continue; }  // those come with the next dressing
            if (!ok && !d.body) break;  // clothes the game won't change: dressing again won't either
        }
        if (toTarget && !rebuild && target.empty()) target = b.self;  // built afresh from now on: back to them as last seen clean
        if (!ok && !d.body && rebuild) break;  // only clothes differ after a fresh build: a second one gives the same
        rebuild = true;  // a further round builds them afresh
    }
    // Watch: the game can put pieces back a moment later (the "flash").
    for (double t = 0; ok && t < watchSeconds; t += 0.5) {
        WAIT(500);
        if (who(game::me()) != w) return true;  // a switch or a cutscene took control: the guard carries on
        Diff now2;
        const bool off = !target.empty() ? (diffBefore(target, game::me(), &now2, &b) && (now2.body || !now2.extra.empty() || !now2.missing.empty())) : leftOver(w, game::me(), &left, false, guard) > 0;
        if (off) {
            util::log("way back: the game changed %s again after %.1f s: %s", whoName(w), t + 0.5,
                      !target.empty() ? ("off " + named(now2.extra) + "; back on " + named(now2.missing) + (now2.body ? "; head or body" : "")).c_str() : named(left).c_str());
            ok = clean(&d);
            for (int again = 0; again < 2 && !ok && d.body; ++again) {  // a head or body of the look's again: dressed in place
                wardrobe::clearHeldOutfit();
                dressed();
                WAIT(300);
                ok = clean(&d);
            }
            if (!ok && d.body) {  // still: one more fresh build
                wardrobe::clearHeldOutfit();
                game::rebuildStoryCharacter(lead);
                dressed();
                WAIT(300);
                ok = clean(&d);
            }
        }
    }
    // 0.15.5: before the whole build, not after it: a colour that comes off later stays in the hair
    bool whole = false;
    if (ok && who(game::me()) == w && detailsBack(w, game::me(), target, &whole)) g_byPiece = true;
    if (g_byPiece && !whole && !d.body && who(game::me()) == w) buildWhole(w, game::me(), target);  // 0.13.1: the body hidden under them again
    if (ok && failsafe::health(game::me(), w) == 0) {  // 0.12.0 (#149): "clean" with no head or body: repaired, never kept so
        util::log("way back: %s has no head or body after the way back: the failsafe repairs them", whoName(w));
        failsafe::repair(w, game::me());
        ok = failsafe::health(game::me(), w) != 0;
    }
    if (ok && who(game::me()) == w) detailsBack(w, game::me(), target);
    piecesOn(game::me(), &now);
    if (!ok) {
        util::log("way back: %s isn't back as they were: %s; they wear %s", whoName(w),
                  d.body ? "the head or body differs" : ("left: " + named(d.extra) + "; missing: " + named(d.missing)).c_str(), named(now).c_str());
        return false;
    }
    b.self = now;
    b.self.erase(std::remove_if(b.self.begin(), b.self.end(), [&b](const metaped::Worn& x) { return has(b.settled, x.item); }), b.self.end());
    b.selfDirty = false;
    save();
    util::log("way back: %s is back exactly as %s: they wear %s", whoName(w), !target.empty() ? "they were" : "they are without the look's pieces",
              named(now).c_str());
    // 0.13.1: and kept as the outfits the game holds for them, so a save made from now on loads them as themselves
    wardrobe::keepInSave(game::me(), w == 1 ? kJason : kLucia);
    // 0.15.5: the game can fill them in once more from what it read before that write: the details again, and kept again
    for (int round = 0; round < 2 && !target.empty(); ++round) {
        WAIT(1200);
        if (who(game::me()) != w || !detailsBack(w, game::me(), target)) break;
        if (piecesOn(game::me(), &now)) {
            b.self = now;
            b.self.erase(std::remove_if(b.self.begin(), b.self.end(), [&b](const metaped::Worn& x) { return has(b.settled, x.item); }), b.self.end());
            save();
        }
        wardrobe::keepInSave(game::me(), w == 1 ? kJason : kLucia);
    }
    return true;
}

// Your changes to the look still on p: a piece put on that's gone again (another one took its place) isn't put back.
void pruneCustom(int w, const Ped& p) {
    std::vector<metaped::Worn> on;
    if (!piecesOn(p, &on)) return;
    Custom& c = g_custom[w];
    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [&on](const metaped::Worn& x) {
                    return std::none_of(on.begin(), on.end(), [&x](const metaped::Worn& y) { return y.item == x.item || y.item == uint32_t(x.key.lo); });
                }), c.add.end());
}
// 0.13.1, worker fiber: clothes on a look. The game hides the parts of the body that clothes cover when it builds a look, not
// when a piece is added to it or taken off, so a change to a look's clothes left the body built for the old ones (in game,
// 16 Dec: hoodies over Sexyy Red's look, parts of her body invisible). So after the change the look is built again as a whole
// from everything the ped wears now (metaped::rebuild: the game's own copy of the ped, its own build), and the result is
// checked: every piece that was on is still on, and the head is. The watched head / body / hair pieces of the look are
// known again by their categories (a build makes new ones). False when it didn't hold (why says).
bool bakeInner(int w, const Ped& p, std::string* why) {
    std::vector<metaped::Worn> before, after;
    if (!piecesOn(p, &before)) { if (why) *why = "what the ped wears can't be read now"; return false; }
    std::vector<metaped::Component> pre, now, last;
    if (!metaped::look(p, &pre, nullptr)) { if (why) *why = "its look can't be read now"; return false; }
    std::vector<uint32_t> cats;  // the categories of the look's watched pieces
    {
        std::vector<metaped::Component> preIds;
        ids(p, &preIds);
        for (uint64_t d : g_expect[w])
            for (const metaped::Component& c : preIds)
                if (c.def == d && !has(cats, c.cat)) cats.push_back(c.cat);
    }
    auto quiet = [&](int polls) {  // the look unchanged for 0.6 s
        std::vector<metaped::Component> a, b;
        if (!metaped::look(p, &a, nullptr)) return false;
        for (int i = 0, still = 0; i < polls; ++i) {
            WAIT(150);
            if (!game::exists(p) || !metaped::look(p, &b, nullptr)) return false;
            still = metaped::differs(a, b) ? 0 : still + 1;
            a = b;
            if (still >= 4) return true;
        }
        return false;
    };
    quiet(20);  // the change that was just made has landed
    if (!metaped::rebuild(p, why)) return false;
    const double t0 = util::now();
    for (int i = 0; i < 40 && util::now() - t0 < 3.0; ++i) {  // it lands a moment later
        WAIT(100);
        if (!game::exists(p) || !metaped::look(p, &now, nullptr)) continue;
        if (metaped::differs(pre, now) && util::now() - t0 > 0.3) break;
    }
    quiet(20);
    if (!game::exists(p) || !metaped::look(p, &now, nullptr) || !piecesOn(p, &after)) { if (why) *why = "its look can't be read after the build"; return false; }
    std::string gone;
    for (const metaped::Worn& x : before)
        if (std::none_of(after.begin(), after.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) gone += util::fmt(" %08X", x.item);
    const bool head = std::any_of(now.begin(), now.end(), [](const metaped::Component& c) { return c.cat == 0x378AD10Cu || c.cat == 0xC43CD230u || c.cat == 0x61326BC9u; });
    util::log("wear look: %s: the look built again as a whole: %zu pieces before, %zu after, %zu -> %zu components%s%s", whoName(w), before.size(), after.size(),
              pre.size(), now.size(), gone.empty() ? "" : ", gone:", gone.c_str());
    if (!gone.empty() || !head) {
        if (why) *why = gone.empty() ? "the build left the look without a head" : "the build dropped pieces of the look";
        return false;
    }
    std::vector<metaped::Component> nowIds;
    if (ids(p, &nowIds)) now = nowIds;  // watched by what they are, not where (see ids)
    g_expect[w].clear();
    g_expectHead[w] = 0;
    for (const metaped::Component& c : now) {
        g_defCat[c.def] = c.cat;
        if (isHeadCat(c.cat) && has(cats, c.cat)) g_expectHead[w] = c.def;
    }
    for (const metaped::Component& c : now)
        if ((metaped::bodyPart(c.cat) || metaped::hair(c.cat)) && has(cats, c.cat) && std::find(g_expect[w].begin(), g_expect[w].end(), c.def) == g_expect[w].end())
            g_expect[w].push_back(c.def);
    return true;
}
bool coversAny(const Custom& c) {
    return std::any_of(c.add.begin(), c.add.end(), [](const metaped::Worn& x) { return x.cat && metaped::covers(x.cat); });
}
// A change the build couldn't hold: the look goes back as the game makes it, with what doesn't cover the body kept.
void dropClothes(int w) {
    Custom& c = g_custom[w];
    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [](const metaped::Worn& x) { return x.cat && metaped::covers(x.cat); }), c.add.end());
    c.off.clear();
}
// 0.15.0 (#407): a hair or brow colour among the changes: like clothes, it only shows once the look is built again whole.
bool coloured(const Custom& c) {
    return std::any_of(c.add.begin(), c.add.end(), [](const metaped::Worn& x) { return wardrobe::colourNeedsBuild(x.item); });
}
void dropColours(int w) {
    Custom& c = g_custom[w];
    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [](const metaped::Worn& x) { return wardrobe::colourNeedsBuild(x.item); }), c.add.end());
}
// Worker fiber: put character w's look on p. quiet: the watcher's put-backs (logged, not announced).
// 0.13.1 (#238 by xFireFox27): a mask, glasses or hat picked on the game's weapon wheel, or clothes from the game's own
// wardrobe, while a look is on. The game dresses the lead in their own outfit for it, with the piece picked, and the look
// went back on without it. Now, each time the game has dressed the lead (just before the look goes back on), what they
// wear is compared with what the game dressed them in the last time: a piece that's new is the one picked, and becomes a
// change to the look (as if put on in Kerosene's Wardrobe: back on with it, kept in wear_look.ini); one of yours that the
// game's dressing no longer has was taken off (the wheel's "none"), and comes off the look. A piece the look itself left
// on (a dressing that only put the head back) is never taken for one picked. Not during a mission (its outfit isn't a
// choice), and not when many pieces changed at once (a whole outfit the game put on: a scripted one).
std::vector<metaped::Worn> g_gameDress[2], g_lookDress[2];
bool g_gameDressSeen[2] = {false, false};
constexpr size_t kCarryMost = 6;
std::vector<metaped::Worn> listableOn(const Ped& p) {
    std::vector<metaped::Worn> v;
    if (!piecesOn(p, &v)) return {};
    v.erase(std::remove_if(v.begin(), v.end(), [](const metaped::Worn& x) { return metaped::bodyPart(x.cat) || metaped::hair(x.cat) || !metaped::listable(x.cat); }), v.end());  // the look's hair is how it's known
    return v;
}
bool hasItem(const std::vector<metaped::Worn>& v, uint32_t item) {
    return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& x) { return x.item == item; });
}
void carryOver(int w, const Ped& p, bool redressed) {
    const std::vector<metaped::Worn> now = listableOn(p);
    if (now.empty()) return;  // can't be read now: nothing learned, nothing changed
    if (redressed && g_gameDressSeen[w]) {
        std::vector<metaped::Worn> added, gone;
        for (const metaped::Worn& x : now)
            if (!hasItem(g_gameDress[w], x.item) && !hasItem(g_lookDress[w], x.item)) added.push_back(x);
        for (const metaped::Worn& x : g_gameDress[w])
            if (!hasItem(now, x.item)) gone.push_back(x);
        Custom& c = g_custom[w];
        // only one of yours can be taken off this way: a piece of your changes
        gone.erase(std::remove_if(gone.begin(), gone.end(), [&c](const metaped::Worn& x) { return !hasItem(c.add, x.item); }), gone.end());
        if (!added.empty() || !gone.empty()) {
            if (weatherfix::missionNow() == 1 || added.size() + gone.size() > kCarryMost) {
                util::log("wear look: the game dressed %s with %zu pieces changed (%s): %s, not taken as picked", whoName(w), added.size() + gone.size(),
                          named(added).c_str(), weatherfix::missionNow() == 1 ? "a mission" : "a whole outfit");
            } else {
                for (const metaped::Worn& x : gone)
                    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [&x](const metaped::Worn& y) { return y.item == x.item; }), c.add.end());
                for (const metaped::Worn& x : added) {
                    // a new one of a kind takes the place of yours (a mask for a mask)
                    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [&x](const metaped::Worn& y) { return y.cat == x.cat || y.item == x.item; }), c.add.end());
                    c.off.erase(std::remove(c.off.begin(), c.off.end(), x.item), c.off.end());
                    c.add.push_back(x);
                }
                save();
                util::log("wear look: %s: picked in the game (weapon wheel or wardrobe): on %s; off %s: kept with %s's look", whoName(w),
                          named(added).c_str(), named(gone).c_str(), modelLabel(g_st[w].model).c_str());
            }
        }
    }
    g_gameDress[w] = now;
    g_gameDressSeen[w] = true;
}

// 0.14.0: the look's head / body / hair pieces seen at this landing added to what earlier landings of the same look saw
// (g_learned), and the watch set made from all of them: a put-back while the game holds the lead's own face can't shrink
// it. Never one of the lead's own pieces from before their first look (their face coming back is what the watcher is
// there for), nor a piece of the look you took off (your changes).
void keepLearned(int w, const State& st) {
    Learned& L = g_learned[lookKey(st.model, st.look)];
    std::vector<uint32_t> own;
    for (const metaped::Worn& x : g_back[w].before)
        if (metaped::bodyPart(x.cat) || metaped::hair(x.cat)) own.push_back(x.item);
    auto lead = [&own](uint64_t d) { return d <= 0xFFFFFFFFull && has(own, uint32_t(d)); };
    auto in = [](const std::vector<uint64_t>& v, uint64_t d) { return std::find(v.begin(), v.end(), d) != v.end(); };
    const size_t sawNow = g_expect[w].size();
    const uint64_t headNow = g_expectHead[w];
    for (uint64_t d : g_expect[w])
        if (!lead(d) && !in(L.pieces, d)) L.pieces.push_back(d);
    if (headNow && !lead(headNow)) L.head = headNow;
    std::vector<uint64_t> watch;
    for (uint64_t d : L.pieces)
        if (!(d <= 0xFFFFFFFFull && has(g_custom[w].off, uint32_t(d)))) watch.push_back(d);
    const uint64_t head = L.head && in(watch, L.head) ? L.head : 0;
    if (watch.size() != sawNow || head != headNow)
        util::log("wear look: %s: %zu head/body/hair pieces seen as the look landed now%s; %zu known for it this session%s: all of them watched", whoName(w),
                  sawNow, headNow ? "" : " (no head among them)", watch.size(), head ? util::fmt(", its head %08X", uint32_t(head)).c_str() : ", no head of its own");
    g_expect[w] = watch;
    g_expectHead[w] = head;
}
#ifdef KEROSENE_LAB
// Lab builds, once per look a session (worker fiber): the look's own head / body / hair pieces, read off a hidden ped of
// its model, against what was seen landing on the lead. A piece in the record that never showed on them is one the game
// didn't let on (or put back before the first read).
void labCompare(int w, const State& st) {
    const uint64_t k = lookKey(st.model, st.look);
    if (g_labCompared.count(k)) return;
    g_labCompared.insert(k);
    std::vector<metaped::Worn> v;
    if (!hiddenPieces(st.model, st.look, &v)) {
        util::log("wear look [lab]: %s's look %d: its own record couldn't be read (no hidden ped)", modelLabel(st.model).c_str(), st.look);
        return;
    }
    const Learned& L = g_learned[k];
    std::vector<uint32_t> own;
    for (const metaped::Worn& x : g_back[w].before) own.push_back(x.item);
    std::string never, shared, extra;
    size_t n = 0;
    std::vector<uint32_t> rec;
    for (const metaped::Worn& x : v) {
        if (!(metaped::bodyPart(x.cat) || metaped::hair(x.cat))) continue;
        ++n;
        rec.push_back(x.item);
        if (has(own, x.item)) shared += util::fmt(" %s:%08X", metaped::name(x.cat).c_str(), x.item);
        else if (std::find(L.pieces.begin(), L.pieces.end(), uint64_t(x.item)) == L.pieces.end())
            never += util::fmt(" %s:%08X", metaped::name(x.cat).c_str(), x.item);
    }
    for (uint64_t d : L.pieces)
        if (d > 0xFFFFFFFFull || !has(rec, uint32_t(d))) extra += util::fmt(" %08X", uint32_t(d));
    util::log("wear look [lab]: %s's look %d by its own record (a hidden ped of its model): %zu head/body/hair pieces; seen on %s: %zu; "
              "never seen on %s:%s; the same as %s's own:%s; seen on %s but not in the record:%s",
              modelLabel(st.model).c_str(), st.look, n, whoName(w), L.pieces.size(), whoName(w), never.empty() ? " none" : never.c_str(), whoName(w),
              shared.empty() ? " none" : shared.c_str(), whoName(w), extra.empty() ? " none" : extra.c_str());
}
// Lab builds: for 12 s after the look goes on, the lead's head / body / hair read every 0.1 s, and each change logged with
// its time from the landing: when the game puts its own pieces back, which ones, and what was going on.
void labSample(double now) {
    if (now < g_sampleNext || (now > g_sampleUntil[0] && now > g_sampleUntil[1])) return;
    g_sampleNext = now + 0.1;
    const Ped me = game::me();
    const int w = who(me);
    if (w < 0 || now > g_sampleUntil[w]) return;
    std::vector<metaped::Component> cur;
    if (!ids(me, &cur)) return;
    auto mine = [](uint32_t c) { return metaped::bodyPart(c) || metaped::hair(c); };
    std::vector<uint32_t> own;
    for (const metaped::Worn& x : g_back[w].before) own.push_back(x.item);
    auto tag = [&](uint64_t d) {
        if (d == g_expectHead[w]) return " (the look's head)";
        if (d <= 0xFFFFFFFFull && has(own, uint32_t(d))) return " (theirs)";
        return "";
    };
    std::map<uint32_t, uint64_t> was, is;
    for (const metaped::Component& c : g_sampleLast[w]) if (mine(c.cat)) was.emplace(c.cat, c.def);
    for (const metaped::Component& c : cur) if (mine(c.cat)) is.emplace(c.cat, c.def);
    std::string ch;
    for (const auto& kv : is) {
        const auto it = was.find(kv.first);
        if (it == was.end()) ch += util::fmt(" %s:+%08X%s", metaped::name(kv.first).c_str(), uint32_t(kv.second), tag(kv.second));
        else if (it->second != kv.second)
            ch += util::fmt(" %s:%08X->%08X%s", metaped::name(kv.first).c_str(), uint32_t(it->second), uint32_t(kv.second), tag(kv.second));
    }
    for (const auto& kv : was)
        if (!is.count(kv.first)) ch += util::fmt(" %s:-%08X", metaped::name(kv.first).c_str(), uint32_t(kv.second));
    g_sampleLast[w] = cur;
    if (ch.empty()) return;
    util::log("wear look [lab]: %s +%.2f s after the look went on:%s (a Kerosene job running %d, mission %d, screen faded %d, in a vehicle %d)", whoName(w),
              now - g_landedAt[w], ch.c_str(), jobs::busy() ? 1 : 0, weatherfix::missionNow(), CAM::IS_SCREEN_FADED_OUT() ? 1 : 0,
              PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) ? 1 : 0);
}
#endif

// 0.14.0 (in game, the lab logs of 19 Dec: Lucia on LarpCity, after the prison part): every look, of every model,
// outside missions, came off 0.1 to 0.3 s after it landed: the game fills her head, body, hair and face back in from the
// outfits it keeps for her (the same fill as "Can't remove Lucia's clothes", which the way back answers with keepInSave).
// A put-back can't win that. So once the whole look shows, it's written as those outfits (wardrobe::keepInSave), and the
// game's fills are the look from then on. Two things the second lab log taught:
//  * written only when the whole look is on, by the look's own pieces (a hidden ped of its model, ownLook): written
//    while only its head was on, the game kept the new head on the last look's body and filled that in over and over;
//  * the fill that comes right after a landing is the one the game read before the write (the last look, or the lead's
//    own): so the look goes on again once it's written, and that fill is the look. Up to `rounds` times.
// The way back writes the lead's own head and body into those outfits first (ownRecordBack), and the failsafe too.
std::map<uint64_t, OwnLook> g_ownLooks;  // by look (lookKey), for the session
// Worker fiber: the look's own head / body / hair pieces (once a session per look: a hidden ped, about a second).
const OwnLook& ownLook(int w, const State& st) {
    OwnLook& o = g_ownLooks[lookKey(st.model, st.look)];
    if (o.tried || weatherfix::missionNow() == 1) return o;
    o.tried = true;
    std::vector<metaped::Worn> v;
    if (!hiddenPieces(st.model, st.look, &v)) {
        util::log("wear look: %s's look %d: its own pieces couldn't be read (no hidden ped)", modelLabel(st.model).c_str(), st.look);
        return o;
    }
    Back& b = g_back[w];  // the way back reads the same hidden ped: it's known now
    b.donor = itemsOf(v);
    b.donorModel = st.model;
    b.donorLook = st.look;
    b.cleanSig = 0;
    std::string list;
    for (const metaped::Worn& x : v) {
        if (!(metaped::bodyPart(x.cat) || metaped::hair(x.cat))) continue;
        o.items.push_back(x.item);
        if (isHeadCat(x.cat) && !o.head) o.head = x.item;
        list += util::fmt(" %s:%08X", metaped::name(x.cat).c_str(), x.item);
    }
    o.read = o.head != 0 && o.items.size() >= 3;
    util::log("wear look: %s's look %d by its own record (a hidden ped of its model): %zu head/body/hair pieces:%s%s", modelLabel(st.model).c_str(), st.look,
              o.items.size(), list.c_str(), o.read ? "" : " (too few, or no head: not written as the outfits the game keeps)");
    return o;
}
// How many of the look's own pieces are on p (-1: can't read them now); *head: its head is.
int ownOn(const Ped& p, const OwnLook& o, bool* head) {
    std::vector<metaped::Component> now;
    *head = false;
    if (!game::exists(p) || !ids(p, &now)) return -1;
    int n = 0;
    for (uint32_t it : o.items)
        if (std::any_of(now.begin(), now.end(), [it](const metaped::Component& c) { return c.def == uint64_t(it); })) {
            ++n;
            if (it == o.head) *head = true;
        }
    return n;
}
// Worker fiber, right after the look was asked for. True: written, and it held for a second.
bool holdInRecord(int w, const Ped& p, const State& st, const OwnLook& o, int rounds, bool back) {
    if (weatherfix::missionNow() == 1) {
        util::log("%s: %s: a mission runs: %s isn't written as the outfits the game keeps for them", back ? "way back" : "wear look", whoName(w),
                  back ? "their own head and body" : "the look");
        return false;
    }
    if (!o.read) return false;
    const uint32_t lead = w == 1 ? kJason : kLucia;
    // "the whole look": its head, and all but a few of its pieces (some never go on a lead's body: in game, a brow or hair
    // of the record that never showed on Lucia)
    const int need = std::max(3, int(o.items.size()) - 2);
    const double t0 = util::now();
    for (int round = 1; round <= rounds; ++round) {
        if (round > 1 || back) {
            std::string why;
            const looks::Result r = looks::wearFrom(p, st.model, st.look, &why);
            if (r != looks::Result::Done) {
                util::log("%s: %s: %s didn't go on again (round %d): %s", back ? "way back" : "wear look", whoName(w), back ? "their own look" : "the look", round, why.c_str());
                return false;
            }
        }
        // the whole look on, three reads in a row (up to 2 s)
        int steady = 0, n = 0, last = -2;
        bool head = false;
        for (const double until = util::now() + 2.0; steady < 3 && util::now() < until;) {
            n = ownOn(p, o, &head);
            steady = (head && n >= need && n == last) ? steady + 1 : (head && n >= need ? 1 : 0);
            last = n;
            if (steady < 3) WAIT(0);
        }
        if (steady < 3) {
            util::log("%s: %s: round %d: the whole look didn't show within 2 s (%d of %zu pieces, its head %s): not written", back ? "way back" : "wear look", whoName(w), round,
                      std::max(n, 0), o.items.size(), head ? "on" : "off");
            continue;
        }
        std::string why;
        if (weatherfix::missionNow() == 1) return false;  // 0.15.5: one started meanwhile
        const bool kept = wardrobe::keepInSave(p, lead, &why);
        if (!kept) {
            util::log("wear look: %s: round %d: the look couldn't be written as the outfits the game keeps for them: %s", whoName(w), round, why.c_str());
            return false;
        }
        if (!back && !g_record[w]) { g_record[w] = true; save(); }
        // the game's next fill: the look now, or (read before the write) the last one: watched for a second
        bool held = true;
        for (const double until = util::now() + 1.0; util::now() < until;) {
            WAIT(100);
            n = ownOn(p, o, &head);
            if (n >= 0 && (!head || n < need)) { held = false; break; }
        }
        util::log("%s: %s: round %d: %s written as the outfits the game keeps for them (%d of %zu pieces on), %.2f s after it was asked for: %s",
                  back ? "way back" : "wear look", whoName(w), round, back ? "their own head and body" : "the look", n, o.items.size(), util::now() - t0,
                  held ? "it held" : "the game filled in another look: on again");
        if (held) return true;
    }
    util::log("%s: %s: didn't hold after %d rounds", back ? "way back" : "wear look", whoName(w), rounds);
    return false;
}

bool apply(int w, const Ped& p, bool quiet) {
    std::string why;
    g_applying = true;
    const State st = g_st[w];
    // What they wore before, so the pieces the look shares with it aren't watched. Not when a look of theirs is already on
    // (another outfit of the same character, Wear Again): every piece is then the look's.
    std::vector<metaped::Component> before;
    const bool own = !g_watching[w] || !showing(w, p);  // the game dressed them (or the look isn't on yet)
    const std::vector<uint64_t> old = own ? std::vector<uint64_t>{} : g_expect[w];  // another look on now (a switch)
    ids(p, &before);
    if (own) carryOver(w, p, quiet && g_watching[w]);  // 0.13.1 (#238): what was picked in the game, kept with the look
    if (!metaped::mayChange(st.model)) g_custom[w] = Custom{};  // 0.15.5 (#494): that look goes on as the game makes it
#if KEROSENE_RECORD_ON
    const OwnLook& ownRec = ownLook(w, st);  // 0.14.0: once a session per look (a hidden ped)
#endif
    const looks::Result r = looks::wearFrom(p, st.model, st.look, &why);
    g_lastApply = util::now();
    if (r == looks::Result::Done) {
#if KEROSENE_RECORD_ON
        holdInRecord(w, p, st, ownRec, quiet ? 2 : 3);  // the game's next fill is the look, not the lead's own
#endif
        remember(w, p, before, old);
        keepLearned(w, st);  // 0.14.0: what's known of this look from earlier landings stays watched
#if KEROSENE_RECORD_ON
        if (ownRec.read) {  // and by its own record, when it's been read: exact (what landed can hold the last look's pieces)
            g_expect[w].clear();
            for (uint32_t it : ownRec.items)
                if (!has(g_custom[w].off, it)) g_expect[w].push_back(uint64_t(it));
            g_expectHead[w] = ownRec.head;
        }
#endif
        // 0.13.1: your changes to it on again (and the body layers you keep off): one pass, after it's landed
        const Custom& c = g_custom[w];
        std::vector<metaped::Component> pre;
        ids(p, &pre);
        int changed = wardrobe::dressOverLook(p, c.add, c.off);
        if (!c.add.empty() || !c.off.empty())
            util::log("wear look: %s's changes to the look on again: %zu put on, %zu taken off, %d done", whoName(w), c.add.size(), c.off.size(), changed);
#if KEROSENE_RECORD_ON
        if (changed && g_record[w] && weatherfix::missionNow() != 1) wardrobe::keepInSave(p, w == 1 ? kJason : kLucia);  // with your changes
#endif
        if (changed) {
            // The look's head / body / hair pieces your changes took the place of (a hat over the hair) aren't "the game
            // put its own look back". Only a few can be: when more went (in game, 16 Dec: 17 of 27, Lucia's own face back
            // on Sexyy Red's look), the game filled their places from the lead's own record; the look goes on again,
            // with what you put on over it but nothing taken off it.
            std::vector<metaped::Component> post;
            if (ids(p, &post)) {
                auto in = [](const std::vector<metaped::Component>& v, uint64_t d) {
                    return std::any_of(v.begin(), v.end(), [d](const metaped::Component& x) { return x.def == d; });
                };
                std::vector<uint64_t> gone;
                bool head = false;  // a head never goes with a change of yours (a hat, a mask go over it)
                for (uint64_t d : g_expect[w])
                    if (in(pre, d) && !in(post, d)) {
                        gone.push_back(d);
                        for (const metaped::Component& x : pre)
                            if (x.def == d && (x.cat == 0x378AD10Cu || x.cat == 0xC43CD230u || x.cat == 0x61326BC9u)) head = true;
                    }
                if (gone.size() <= 2 && !head) {
                    g_expect[w].erase(std::remove_if(g_expect[w].begin(), g_expect[w].end(), [&gone](uint64_t d) {
                                          return std::find(gone.begin(), gone.end(), d) != gone.end();
                                      }), g_expect[w].end());
                } else {
                    util::log("wear look: %s: %zu of the look's head, body and hair pieces went with your changes (the game filled them "
                              "from their own record): the look on again, with nothing taken off it", whoName(w), gone.size());
                    looks::wearFrom(p, st.model, st.look, &why);
                    changed = wardrobe::dressOverLook(p, c.add, {});
                }
            }
        }
        // 0.13.1: changes to its clothes: the look built again as a whole, so the body is hidden under what's worn now
        const bool clothes = coversAny(g_custom[w]) || !g_custom[w].off.empty();
        if (clothes || coloured(g_custom[w])) {  // 0.15.0 (#407): and so a hair colour of yours shows
            std::string bw;
            if (!bakeInner(w, p, &bw)) {
                util::log("wear look: %s: the look wouldn't build with your %s (%s): the look as the game makes it, %s dropped", whoName(w),
                          clothes ? "clothes" : "hair colour", bw.c_str(), clothes ? "clothes" : "the colour");
                if (clothes) dropClothes(w);
                else dropColours(w);
                looks::wearFrom(p, st.model, st.look, &why);
                wardrobe::dressOverLook(p, g_custom[w].add, {});
                save();
                if (clothes) util::notify("%s", i18n::tr("Wear Their Look: these clothes can't be built into this look. The look is back as it was (accessories and hair are kept)").c_str());
            }
        }
        g_back[w].guard = true;  // the look's own pieces are read when it's taken off (know)
        g_back[w].paused = false;
        save();
        g_lookDress[w] = listableOn(p);  // what the look left on (never taken for a piece picked in the game)
        g_watching[w] = true;
        g_finish[w] = false;
        g_applying = false;
        g_landedAt[w] = util::now();
#ifdef KEROSENE_LAB
        g_sampleUntil[w] = g_landedAt[w] + 12.0;
        ids(p, &g_sampleLast[w]);
        util::log("wear look [lab]: %s: the head / body / hair read every 0.1 s for 12 s from now", whoName(w));
#endif
        util::log("wear look: %s in %s's look %d (%zu head/body/hair pieces kept watch on, %s)%s", whoName(w), modelLabel(st.model).c_str(), st.look,
                  g_expect[w].size(), g_expectHead[w] ? util::fmt("its head %08X", uint32_t(g_expectHead[w])).c_str() : "no head of its own",
                  quiet ? ", put back" : "");
#ifdef KEROSENE_LAB
        labCompare(w, st);
#endif
        return true;
    }
    g_applying = false;
    util::log("wear look: %s in %s's look %d: %s (%s)", whoName(w), modelLabel(st.model).c_str(), st.look, looks::text(r), why.c_str());
    if (!quiet) util::notify(i18n::tr("Wear Their Look: %s's look didn't go on: %s").c_str(), modelLabel(st.model).c_str(), i18n::tr(why).c_str());
    return false;
}
}  // namespace

namespace {
bool g_held = false;  // hold()
}

int* mode() { load(); return &g_mode; }
bool* keep() { load(); return &g_keep; }
bool* match() { load(); return &g_match; }
void saveSettings() { save(); }

bool active() {
    load();
    const int w = who(game::me());
    return w >= 0 && g_st[w].on;
}
std::string status() {
    load();
    const int w = who(game::basePed());
    if (w < 0) return i18n::tr("-");
    if (!g_st[w].on) return util::fmt(i18n::tr("%s as themselves").c_str(), i18n::tr(whoName(w)).c_str());
    return util::fmt(i18n::tr("%s as %s").c_str(), i18n::tr(whoName(w)).c_str(), modelLabel(g_st[w].model).c_str()) +
           (g_paused[w] ? " " + i18n::tr("(paused)") : std::string());
}
uint64_t model() { load(); const int w = who(game::basePed()); return w >= 0 && g_st[w].on ? g_st[w].model : 0; }
int look() { load(); const int w = who(game::basePed()); return w >= 0 ? g_st[w].look : 0; }

// Wear look `index` of `model` (worker fiber). Called with you as anyone: a model you became is left first (you go back
// to your story character, then wear the look). False: the model has no look to wear, or it's not a person (the caller
// then becomes the model instead, and says why).
int start(uint64_t model, int index, std::string* why) {
    load();
    undo::ownClothesBack();  // 0.15.0: what addons put on the lead comes off first, and waits while the look is on
    failsafe::beforeChange("Wear Their Look");  // 0.12.0: the lead's restore point, before their first change of the session
    if (game::transformed() && !game::restoreOriginal()) { if (why) *why = i18n::tr("couldn't go back to your story character first"); return 0; }
    Ped me = game::me();
    int w = who(me);
    if (w < 0) { if (why) *why = i18n::tr("you aren't Jason or Lucia right now"); return 0; }
    std::string lw;
    const int n = looks::countOf(me, model, &lw);
    if (n <= 0) { if (why) *why = n < 0 ? lw : i18n::tr("it has no look of its own in the game's outfit data"); return 0; }

    // Match Body: the lead whose body the look was made for wears it.
    const char body = bodyOf(model);
    const int fits = leadFor(body);
    bool switched = false;
    const int wasLead = w;  // who you were before Match Body swapped you (Revert and Restore Original Character swap back)
    if (g_match && fits >= 0 && fits != w) {
        std::string sw;
        if (!game::switchLead(fits == 1, &sw)) {
            util::notify(i18n::tr("%s's look is made for %s's body, and Aerosine couldn't switch you to %s: %s. Try again on foot "
                                  "in free roam, or turn Match Body off (Model Changer > Wear Their Look) to wear it as %s").c_str(),
                         modelLabel(model).c_str(), i18n::tr(whoName(fits)).c_str(), i18n::tr(whoName(fits)).c_str(), sw.c_str(), i18n::tr(whoName(w)).c_str());
            return -1;
        }
        switched = true;
        me = game::me();
        w = who(me);
        if (w != fits) { util::notify("%s", i18n::tr("The character switch didn't finish: pick the character again").c_str()); return -1; }
        game::noteSwap(wasLead);  // 0.12.0: remembered, so it can be undone (a save made now loads you as the other lead)
    }

    // What they wear now, before their first look: Restore puts exactly this back. Not taken while a look (or a piece of
    // the last one) is on them: a second look keeps the snapshot of the first.
    if (!g_st[w].on) {
        std::vector<metaped::Worn> now, left;
        if (piecesOn(me, &now) && (g_back[w].donor.empty() || leftOver(w, me, &left, true) == 0)) {
            g_back[w].before = now;
            g_back[w].restored = false;
            g_back[w].chosen.clear();  // `before` holds what's theirs now
            util::log("way back: %s before the look: %s", whoName(w), named(now).c_str());
        }
    }
    const State before = g_st[w];
    g_st[w] = {model, std::max(0, std::min(index, n - 1)), true};
    const bool sameLook = before.model == model && before.look == g_st[w].look;
    const Custom keptCustom = g_custom[w];
    if (!sameLook) g_custom[w] = Custom{};  // 0.13.1: your changes were to the last look
    g_paused[w] = false;
    g_winCount = 0;
    if (!apply(w, me, false)) {
        g_st[w] = before;
        g_custom[w] = keptCustom;
        if (switched) {  // you're the other lead now: say so, and don't become the model instead
            util::notify(i18n::tr("You're %s now, but the game didn't put %s's look on: try again").c_str(), i18n::tr(whoName(w)).c_str(), modelLabel(model).c_str());
            return -1;
        }
        if (why) *why = i18n::tr("the game didn't put the look on");
        return 0;
    }
    // A new look: what the guard learned to leave alone was about the last one.
    g_back[w].settled.clear();
    g_back[w].lastFixed.clear();
    g_back[w].sameAgain = 0;
    g_back[w].cleanSig = 0;
    save();
    if (switched) {
        util::notify(i18n::tr("Switched to %s: %s's look is made for %s's body").c_str(), i18n::tr(whoName(w)).c_str(), modelLabel(model).c_str(), i18n::tr(whoName(w)).c_str());
        if (game::swappedFrom() == wasLead)
            util::notify(i18n::tr("Revert to Yourself or Restore Original Character switches you back to %s. Swap back before saving if this part of the story is %s's").c_str(),
                         i18n::tr(whoName(wasLead)).c_str(), i18n::tr(whoName(wasLead)).c_str());
    }
    util::notify(i18n::tr("%s now looks like %s (look %d). Still %s to the game: missions, phone, shops and money work. Revert: Model Changer > Wear Their Look").c_str(),
                 i18n::tr(whoName(w)).c_str(), modelLabel(model).c_str(), g_st[w].look, i18n::tr(whoName(w)).c_str());
    if (body == 'k' || body == 'i')
        util::notify(i18n::tr("%s's look is made for a child's body: on %s it can look stretched").c_str(), modelLabel(model).c_str(), i18n::tr(whoName(w)).c_str());
    else if (body == 'M' || body == 'F' || body == 'b')
        util::notify(i18n::tr("%s's look is made for a bigger body: on %s some of it can look off").c_str(), modelLabel(model).c_str(), i18n::tr(whoName(w)).c_str());
    else if (fits >= 0 && fits != w)
        util::notify(i18n::tr("Match Body is off: %s's look is made for %s's body, so on %s it can look stretched").c_str(),
                     modelLabel(model).c_str(), i18n::tr(whoName(fits)).c_str(), i18n::tr(whoName(w)).c_str());
    ui::refresh();
    return 1;
}

// Another of the character's looks (dir +1 / -1), as a job.
void nextLook(int dir) {
    load();
    const int w = who(game::me());
    if (w < 0 || !g_st[w].on) return util::notify("%s", i18n::tr("Wear a character's look first (Model Changer > Choose a Model)").c_str());
    jobs::post(i18n::tr("Changing the look").c_str(), [w, dir] {
        const Ped me = game::me();
        const int n = looks::countOf(me, g_st[w].model);
        if (n <= 0) return util::notify("%s", i18n::tr("This character's looks can't be read right now").c_str());
        g_st[w].look = ((g_st[w].look + dir) % n + n) % n;
        g_paused[w] = false;
        g_custom[w] = Custom{};  // 0.13.1: your changes were to the last look
        if (apply(w, me, false)) {
            save();
            util::notify(i18n::tr("%s: look %d of %d").c_str(), modelLabel(g_st[w].model).c_str(), g_st[w].look, n);
        }
        ui::refresh();
    });
}

// 0.12.0, worker fiber: back into the lead Match Body swapped you from, saying what happened (Revert to Yourself and
// Restore Original Character). False only when there was a swap to undo and the game refused it now.
bool swapBackSaying() {
    const int from = game::swappedFrom();
    if (from < 0) return true;
    std::string why;
    const int r = game::swapBack(&why);
    if (r > 0)
        util::notify(i18n::tr("Back to %s: Match Body had switched you to %s for a look").c_str(), i18n::tr(whoName(from)).c_str(),
                     i18n::tr(whoName(1 - from)).c_str());
    else if (r < 0)
        util::notify(i18n::tr("Couldn't switch you back to %s: %s. Press Restore Original Character again on foot, outside a vehicle or mission").c_str(),
                     i18n::tr(whoName(from)).c_str(), why.c_str());
    return r >= 0;
}

// Back to yourself (a job): Jason's or Lucia's own look, then the clothes their wardrobe says they wear; and back into the
// lead Match Body swapped you from (0.12.0).
void revert() {
    load();
    const int w = who(game::me());
    if (w < 0) return util::notify("%s", i18n::tr("Revert works as Jason or Lucia: Restore Original Character first").c_str());
    if (!g_st[w].on) {
        // 0.12.0: the look is off already, but Match Body left you in the other lead: swap back
        if (game::swappedFrom() >= 0 && game::swappedFrom() != w) {
            jobs::post(i18n::tr("Back to your own look").c_str(), [] { swapBackSaying(); ui::refresh(); });
            return;
        }
        return util::notify(i18n::tr("%s already looks like themselves").c_str(), i18n::tr(whoName(w)).c_str());
    }
    g_st[w].on = false;
    g_paused[w] = false;
    g_expect[w].clear();
    g_watching[w] = false;
    save();
    g_back[w].guard = true;
    g_back[w].paused = false;
    g_back[w].sameAgain = 0;
    g_back[w].lastFixed.clear();
    g_back[w].cleanSig = 0;
    g_back[w].fixFailedInRow = 0;
    g_back[w].donorTriedAt = g_back[w].baseTriedAt = -1e9;
    g_back[w].learning = false;
    save();
    jobs::post(i18n::tr("Back to your own look").c_str(), [w] {
        const bool ok = restoreLead(w, game::me(), true, 1.5, "Revert");
        if (ok && !g_finish[w]) { g_back[w].restored = true; g_back[w].settled.clear(); save(); }  // g_finish: once it's whole
        if (ok) util::notify(i18n::tr("%s looks like themselves again").c_str(), i18n::tr(whoName(w)).c_str());
        if (ok) swapBackSaying();  // 0.12.0: and back into the lead Match Body swapped you from
        if (!ok) util::notify(i18n::tr("The game keeps dressing %s in that look: press Restore Original Character again outside a mission "
                                   "or cutscene (ViceHook.log, \"way back\")").c_str(), i18n::tr(whoName(w)).c_str());
        ui::refresh();
    });
}

bool anyOn() {
    load();
    return g_st[0].on || g_st[1].on;
}
void hold(bool on) { g_held = on; g_controlSince = util::now(); }  // (after it: a moment, as after a switch)
bool anyWorn() {
    load();
    return anyOn() || g_back[0].guard || g_back[1].guard;
}

// Restore Original Character (worker fiber, waits). A worn look is kept on purpose, across loads and restarts (Keep It
// On), so the ped you see after a restart can be Jason or Lucia in someone's look: the game says they're your own
// character, and Restore used to stop there ("You're already your own character"). Now both leads' saved looks are
// switched off (neither comes back after a load or a swap) and the lead you are goes back to themselves with nothing of
// the look left and nothing added (restoreLead). 0: nothing to do (no look ever worn, or nothing of it on you); 1: done;
// -1: a piece of the look stayed (said). `whoOut` gets the lead you are ("" when neither).
// An outfit went on you (the wardrobe's outfits, 0.11.0): its clothes, accessories and hair are yours, so the guard never
// takes one off as the last look's (a jacket the look had too). Not while a look is on (the outfit is worn in it).
void chose(const Ped& p) {
    load();
    const int w = who(p);
    if (w < 0 || g_st[w].on) return;
    std::vector<metaped::Worn> on;
    if (!piecesOn(p, &on)) return;
    Back& b = g_back[w];
    size_t added = 0;
    for (const metaped::Worn& x : on)
        if ((metaped::listable(x.cat) || metaped::hair(x.cat)) && !has(b.chosen, x.item)) b.chosen.push_back(x.item), ++added;
    if (b.chosen.size() > 400) b.chosen.erase(b.chosen.begin(), b.chosen.end() - 400);
    if (added) save();
}
int takeOff(std::string* whoOut, bool forOutfit) {
    load();
    if (!anyWorn()) return 0;
    const bool wasOn = anyOn();
    const Ped me = game::me();
    const int w = who(me);
    if (whoOut) *whoOut = w >= 0 ? whoName(w) : "";
    // Nothing of the look on them: they're themselves. Asked only once this way back has put them back at least once (or
    // knows what they wore before the look): a lead last "restored" by an earlier build can wear what that build put on
    // (its default look's hair and clothes), which isn't the look's, so the first Restore always builds them afresh.
    if (!wasOn && w >= 0 && (forOutfit || g_back[w].restored || !g_back[w].before.empty())) {
        know(w, me);
        std::vector<metaped::Worn> left;
        if (leftOver(w, me, &left, true) == 0) return 0;
    }
    for (int i = 0; i < 2; ++i) {
        if (g_st[i].on) util::log("way back: %s's saved look (%s) switched off by %s", whoName(i), modelLabel(g_st[i].model).c_str(),
                                  forOutfit ? "an outfit" : "Restore Original Character");
        g_st[i].on = false;
        g_paused[i] = false;
        g_expect[i].clear();
        g_watching[i] = false;
        g_back[i].paused = false;
        g_back[i].fixes = 0;
        g_back[i].bad = 0;
        g_back[i].sameAgain = 0;
        g_back[i].lastFixed.clear();
        g_back[i].cleanSig = 0;
        g_back[i].fixFailedInRow = 0;
        g_back[i].donorTriedAt = g_back[i].baseTriedAt = -1e9;  // your own Restore asks a hidden ped again at once
        g_back[i].learning = false;
    }
    save();
    if (w < 0) return wasOn ? 1 : 0;  // you're neither lead: the saved looks are off, the guard sees to them later
    g_back[w].guard = true;
    // An outfit going on next (forOutfit): the look off and nothing more (the outfit is what they'll wear), not watched.
    const bool ok = forOutfit ? restoreLead(w, me, true, 0.0, "an outfit", false) : restoreLead(w, me, true, 1.5, "Restore Original Character");
    if (ok && !g_finish[w]) {  // put back once: later wardrobe changes are theirs (the snapshot only protects their pieces now)
        g_back[w].restored = true;
        if (!forOutfit) g_back[w].settled.clear();  // your own Restore worked: the guard watches everything again
        save();
    }
    if (!ok)
        util::notify(i18n::tr("The game keeps dressing %s in that look: press Restore Original Character again outside a mission "
                              "or cutscene (ViceHook.log, \"way back\")").c_str(), i18n::tr(whoName(w)).c_str());
    ui::refresh();
    return ok ? 1 : -1;
}

// What they wear, as one number: the same items in any order give the same number (0 never comes back).
uint64_t outfitSig(const std::vector<metaped::Worn>& on) {
    std::vector<uint32_t> v = itemsOf(on);
    std::sort(v.begin(), v.end());
    uint64_t h = 1469598103934665603ull;
    for (uint32_t i : v) { h ^= i; h *= 1099511628211ull; }
    return h ? h : 1;
}
bool sameItems(const std::vector<metaped::Worn>& a, const std::vector<metaped::Worn>& b) {
    std::vector<uint32_t> x = itemsOf(a), y = itemsOf(b);
    std::sort(x.begin(), x.end());
    std::sort(y.begin(), y.end());
    return x == y;
}

// The guard (UI fiber, from tick): a lead who has worn a look and wears none now is looked at once a second; a piece of
// the look on them two looks in a row and it comes off (a job): clothes and hair by item, a head or body by building them
// afresh. 0.11.1 (#116 #119 #123): what it costs while nothing happens is one read of the pieces on them a second. What
// they wore when last found clean is remembered, and while it's still that, nothing else is done; their wardrobe (a walk
// of the inventory) is only read when a piece of the look is really on them. The same pieces back after kSameAgain fixes
// are left alone for good (settled: the game, or the lead's own record, keeps them), and more than kGuardMost fixes in
// five minutes pause it until your own Restore, Revert or the next look (kept in wear_look.ini); both are said.
void backTick(double now) {
    if (now < g_backNext) return;
    g_backNext = now + kGuardEvery;
    for (Back& d : g_back)  // what each lead wears without the look, written when it's been a while (whatever happens below)
        if (d.selfDirty && now - d.selfSaved > kSelfSaveEvery) {
            for (Back& e : g_back) e.selfDirty = false, e.selfSaved = now;  // one write holds both
            save();
            break;
        }
    if (now - g_missionSeen < kAfterMission) return;  // 0.15.5 (#454): a fix builds the lead afresh: in free roam
    const Ped me = game::me();
    const int w = who(me);
    if (w < 0 || g_st[w].on || !g_back[w].guard || g_back[w].paused || g_applying || jobs::busy()) return;
    if (now - g_controlSince < kAfterControl || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    Back& b = g_back[w];
    if (g_finish[w]) {
        // Revert or Restore during a mission took the look off in place only: the outfits the game keeps for them can still
        // hold it, and tattoos and pieces that didn't go back on are missing. The whole way back now, once. Not when they
        // wear something else since with nothing of the look in it (yours, or the mission's): that stays, as after any change.
        std::vector<metaped::Worn> on, look;
        if (!piecesOn(me, &on)) return;
        g_finish[w] = false;
        if (outfitSig(on) != g_finishSig[w] && leftOver(w, me, &look, true, true) <= 0) {
            util::log("way back: %s wears something else since the look came off during the mission: left as they are", whoName(w));
            b.restored = true;
            save();
            return;
        }
        jobs::post(i18n::tr("Back to your own look").c_str(), [w, me] {
            if (game::me() != me || g_st[w].on) return;
            if (!restoreLead(w, me, true, 1.5, "after the mission")) return;  // the guard carries on
            g_back[w].restored = true;
            g_back[w].settled.clear();
            save();
        });
        return;
    }
    {   // A look of the lead's own model (Jason in one of Jason's looks): its pieces are their own head and body, nothing of
        // another model's to take off, and guarding them rebuilt the lead every few seconds, on every save, until the pause
        // (#124, GoodSmarts). The guard is dropped (wearing another model's look turns it on again).
        const uint64_t own = game::modelOf(me), worn = b.donorModel ? b.donorModel : g_st[w].model;
        if (own && worn == own) {
            util::log("way back: %s's look was of their own model: nothing to guard", whoName(w));
            b.guard = false;
            b.donor.clear(), b.donorModel = 0, b.donorLook = -1;
            save();
            return;
        }
    }
    if (b.donor.empty() && g_st[w].model && (!b.learning || now - b.learnedAt > kRetryHidden)) {
        // The look's pieces not read yet (a look worn before this build, or the other lead): read as a job (again after
        // kRetryHidden if that found nothing).
        b.learning = true;
        b.learnedAt = now;
        b.donorTriedAt = b.baseTriedAt = -1e9;  // this ask is itself held back by learnedAt: the read goes ahead
        jobs::post(i18n::tr("Back to your own look").c_str(), [w, me] { if (game::me() == me) know(w, me); });
        return;
    }
    std::vector<metaped::Worn> on, left;
    if (b.donor.empty()) { b.bad = 0; return; }  // nothing to check by
    const bool timed = perflog::on();  // perf_log: which part of the guard's look costs what
    double t0 = timed ? util::now() : 0;
    const bool read = piecesOn(me, &on);
    if (timed) perflog::add("wearlook: way back, reading the pieces", (util::now() - t0) * 1000.0);
    if (!read) { b.bad = 0; return; }  // unreadable now (loading)
    const uint64_t sig = outfitSig(on);
    if (sig == b.cleanSig) { b.bad = 0; return; }  // what they wore when last found clean: nothing changed
    if (timed) t0 = util::now();
    lookPieces(b, on, &left, true);
    if (timed) perflog::add("wearlook: way back, the look's pieces", (util::now() - t0) * 1000.0);
    if (!left.empty()) {  // a piece of the look on them: their wardrobe has the last word (read at most every 5 s)
        if (timed) t0 = util::now();
        const std::vector<uint32_t>& mine = wardrobeOf(w, false);
        if (timed) perflog::add("wearlook: way back, the wardrobe", (util::now() - t0) * 1000.0);
        if (b.wardrobeOk) {
            left.erase(std::remove_if(left.begin(), left.end(), [&mine](const metaped::Worn& x) { return has(mine, x.item); }), left.end());
        } else {
            // It couldn't be read: clothes are never taken off on a guess (asked again in 5 s); a head or body piece of the
            // look still is, as the wardrobe never holds those.
            left.erase(std::remove_if(left.begin(), left.end(), [](const metaped::Worn& x) { return !metaped::bodyPart(x.cat); }), left.end());
            if (left.empty()) { b.bad = 0; return; }  // not known to be clean: checked again next time
        }
    }
    if (left.empty()) {
        // nothing of the look on them: this is them now (a wardrobe change included), what the guard puts back. Never with
        // a piece it left alone: that one is the look's, and Restore would put it back on them.
        b.bad = 0;
        b.cleanSig = sig;
        if (failsafe::health(me, w) == 0) return;  // 0.12.0 (#149): no head or body is never kept as them (failsafe.cpp)
        std::vector<metaped::Worn> them = on;
        them.erase(std::remove_if(them.begin(), them.end(), [&b](const metaped::Worn& x) { return has(b.settled, x.item); }), them.end());
        if (!sameItems(them, b.self)) {
            b.self = them;
            b.selfDirty = true;
            if (now - b.selfSaved > kSelfSaveEvery) { b.selfDirty = false; b.selfSaved = now; save(); }
        }
        return;
    }
    if (++b.bad < 2) return;
    b.bad = 0;
    std::vector<uint32_t> items = itemsOf(left);
    std::sort(items.begin(), items.end());
    // The same pieces back soon after the last fix (within kSameWithin of it finishing) count toward leaving them alone; a
    // relapse much later (a save made in the look, loaded again) starts the count over and is fixed as usual.
    if (items == b.lastFixed && now - b.lastFixAt < kSameWithin) ++b.sameAgain;
    else b.lastFixed = items, b.sameAgain = 0;
    bool bodyIn = false;
    for (const metaped::Worn& x : left) bodyIn |= metaped::bodyPart(x.cat);
    // A head or body is only left alone when the fixes didn't hold even at the time (the lead's own record builds it): one
    // that came off and came back is fought, and the pause below caps what that costs.
    if (b.sameAgain >= kSameAgain && (!bodyIn || b.fixFailedInRow >= 2)) {  // straight back every time: the game's, not something to fight
        for (uint32_t i : items)
            if (!has(b.settled, i)) b.settled.push_back(i);
        if (b.settled.size() > 400) b.settled.erase(b.settled.begin(), b.settled.end() - 400);
        b.sameAgain = 0;
        b.lastFixed.clear();
        save();
        util::log("way back: the game put the same pieces of the look back on %s after %d fixes: left alone from now on (%s)", whoName(w),
                  kSameAgain, named(left).c_str());
        util::notify(i18n::tr("The game keeps dressing %s in a look they wore: press Restore Original Character outside a mission or cutscene").c_str(),
                     i18n::tr(whoName(w)).c_str());
        return;
    }
    if (now - b.winStart > kGuardWindow) b.winStart = now, b.fixes = 0;
    if (++b.fixes > kGuardMost) {
        // Paused until you press Restore Original Character or Revert, or wear a look: kept in wear_look.ini, so a restart
        // doesn't start the same fixes over every session (#116: 15 fps in every session from a pause that didn't last).
        b.paused = true;
        save();
        util::log("way back: the game put the look's pieces back on %s %d times in %.0f minutes: paused (%s); until Restore Original Character",
                  whoName(w), b.fixes - 1, kGuardWindow / 60.0, named(left).c_str());
        util::notify(i18n::tr("The game keeps dressing %s in a look they wore: press Restore Original Character outside a mission or cutscene").c_str(),
                     i18n::tr(whoName(w)).c_str());
        return;
    }
    const bool body = bodyIn;
    util::log("way back: pieces of the look they wore are on %s again: %s", whoName(w), named(left).c_str());
    jobs::post(i18n::tr("Back to your own look").c_str(), [w, me, body] {
        if (game::me() != me) return;
        const bool held = restoreLead(w, me, body, 2.0, "the guard");
        Back& g = g_back[w];
        g.lastFixAt = util::now();
        // a fix that didn't hold although the lead was built afresh: their record (or the game) builds it back. A build
        // that was refused (dead, no record) says nothing about that.
        if (held) g.fixFailedInRow = 0;
        else if (!g_rebuildRefused) ++g.fixFailedInRow;
    });
}

// UI fiber, every frame (cheap: a look at the character once a second while a look is worn).
void tick(double now) {
    load();
#ifdef KEROSENE_LAB
    labSample(now);
#endif
    if (weatherfix::missionNow() == 1) g_missionSeen = now;
    if (g_held) return;
    // What a mission left to do (the way back finished) waits for a shop menu to close: it would build them afresh in it
    if ((g_finish[0] || g_finish[1]) && nativeWardrobe::menuOpen()) return;
    if (now < g_next) return;
    g_next = now + kEvery;
    const Ped me = game::me();
    const int w = who(me);
    if (me != g_lastMe) { g_lastMe = me; g_controlSince = now; }  // a new ped (a load, a switch): give the game a moment
    const bool timed = perflog::on();
    double t0 = timed ? util::now() : 0;
    backTick(now);  // the way back: a lead who wears no look kept in their own
    if (timed) perflog::add("wearlook: the way back", (util::now() - t0) * 1000.0);
    if (w < 0 || !g_st[w].on || !g_keep || g_paused[w] || g_applying || jobs::busy()) return;
    if (now - g_controlSince < kAfterControl || now - g_lastApply < kAgainAfter) return;
    if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return;
    if (timed) t0 = util::now();
    const bool shown = showing(w, me);
    if (timed) perflog::add("wearlook: is the look on", (util::now() - t0) * 1000.0);
    if (shown) return;
    if (g_watching[w]) {
        sayWhatWent(w, me);  // 0.13.1: what the game put back, for the log
        // 0.14.0: every time, one line: how long it stayed on, whether its head went, and what was going on
        const double lasted = now - g_landedAt[w];
        g_lasted[w].push_back(lasted);
        if (g_lasted[w].size() > 8) g_lasted[w].erase(g_lasted[w].begin());
        std::vector<metaped::Component> cur;
        const bool read = ids(me, &cur);
        const bool headOn = read && std::any_of(cur.begin(), cur.end(), [w](const metaped::Component& c) { return c.def == g_expectHead[w]; });
        util::log("wear look: %s's look found off %.1f s after it went on (%s; mission %d, screen faded %d, in a vehicle %d)", whoName(w), lasted,
                  !g_expectHead[w] ? "it has no head of its own" : !read ? "can't read them now" : headOn ? "its head still on" : "its head gone",
                  weatherfix::missionNow(), CAM::IS_SCREEN_FADED_OUT() ? 1 : 0, PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) ? 1 : 0);
    }
    // The game dressed them again (or the look was never put on this session): put it back.
    if (now - g_winStart > 60.0) g_winStart = now, g_winCount = 0;
    if (++g_winCount > kMostPerMinute) {
        g_paused[w] = true;
        std::string lasted;
        for (double s : g_lasted[w]) lasted += util::fmt(" %.1f", s);
        util::log("wear look: the game put %s's own look back %d times in a minute: paused (it stayed on%s s the last times)", whoName(w), g_winCount - 1,
                  lasted.empty() ? " ?" : lasted.c_str());
        util::notify(i18n::tr("Wear Their Look paused: the game keeps dressing %s itself (a mission outfit?). Wear Again in Model Changer > Wear Their Look").c_str(),
                     i18n::tr(whoName(w)).c_str());
        return;
    }
    const bool first = !g_watching[w];
    jobs::post(i18n::tr("Putting the look back").c_str(), [w, me, first] {
        if (game::me() != me) return;
        apply(w, me, !first);
    });
}

// Wear Again: the watcher un-paused and the look put on now.
void again() {
    load();
    const int w = who(game::me());
    if (w < 0 || !g_st[w].on) return util::notify("%s", i18n::tr("Wear a character's look first (Model Changer > Choose a Model)").c_str());
    g_paused[w] = false;
    g_winCount = 0;
    jobs::post(i18n::tr("Putting the look back").c_str(), [w] { apply(w, game::me(), false); ui::refresh(); });
}

// The restore failsafe (failsafe.cpp, 0.12.0): is a look on p; the looks stood down while it restores a lead; and what it
// restored kept as them, so the guard never puts back a look without a head or body.
int lookLeft(const Ped& p) {
    load();
    const int w = who(p);
    if (w < 0) return -1;
    if (g_st[w].on) return 1;
    std::vector<metaped::Worn> left;
    return leftOver(w, p, &left, false, true) > 0 ? 1 : 0;
}
void standDown() {
    load();
    for (int i = 0; i < 2; ++i) {
        if (g_st[i].on) util::log("way back: %s's saved look (%s) switched off by the restore failsafe", whoName(i), modelLabel(g_st[i].model).c_str());
        g_st[i].on = false;
        g_paused[i] = false;
        g_expect[i].clear();
        g_watching[i] = g_finish[i] = false;
        Back& b = g_back[i];
        b.paused = false;
        b.fixes = b.bad = b.sameAgain = b.fixFailedInRow = 0;
        b.lastFixed.clear();
        b.cleanSig = 0;
        b.learning = false;
    }
    save();
}
// 0.13.1: the failsafe's automatic repair stands the looks down (standDown) and asks for them back after: the look you
// chose is kept, on a lead whose head and body are whole again.
int onMask() {
    load();
    return (g_st[0].on ? 1 : 0) | (g_st[1].on ? 2 : 0);
}
void resume(int mask) {
    load();
    bool any = false;
    for (int i = 0; i < 2; ++i) {
        if (!(mask & (1 << i)) || g_st[i].on || !g_st[i].model) continue;
        g_st[i].on = true;
        g_paused[i] = false;
        any = true;
        util::log("wear look: %s's look (%s) on again after the repair: it goes back on in a moment", whoName(i), modelLabel(g_st[i].model).c_str());
    }
    if (!any) return;
    g_winCount = 0;
    save();
}
void adopt(int w, const std::vector<metaped::Worn>& pieces) {
    load();
    if (w < 0 || w > 1 || pieces.empty()) return;
    Back& b = g_back[w];
    b.settled.clear();  // what the guard left alone was about a look that's gone now
    b.before = b.self = pieces;
    b.restored = true;
    b.selfDirty = false;
    b.selfSaved = util::now();
    b.cleanSig = 0;
    b.chosen.clear();
    save();
    util::log("way back: %s's clean look is the restore failsafe's now (%zu pieces)", whoName(w), pieces.size());
}

// 0.13.1: the Wardrobe on a lead in a look (wardrobe.cpp: wearOnPed / takeOffPed / Take Off Everything, worker fiber).
// A piece put on or taken off is a change to the look, kept and put back with it. Not while the look itself goes on.
void pieceOn(const Ped& p, const metaped::Worn& x) {
    load();
    const int w = who(p);
    if (w < 0 || !g_st[w].on || g_applying || !x.item) return;
    Custom& c = g_custom[w];
    c.off.erase(std::remove(c.off.begin(), c.off.end(), x.item), c.off.end());
    c.off.erase(std::remove(c.off.begin(), c.off.end(), uint32_t(x.key.lo)), c.off.end());
    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [&x](const metaped::Worn& y) { return y.item == x.item; }), c.add.end());
    c.add.push_back(x);
    pruneCustom(w, p);
    save();
    util::log("wear look: %s: %08X put on over %s's look (kept with it: %zu on, %zu off)", whoName(w), x.item, modelLabel(g_st[w].model).c_str(), c.add.size(), c.off.size());
}
void pieceOff(const Ped& p, uint32_t item) {
    load();
    const int w = who(p);
    if (w < 0 || !g_st[w].on || g_applying || !item) return;
    Custom& c = g_custom[w];
    const size_t had = c.add.size();
    c.add.erase(std::remove_if(c.add.begin(), c.add.end(), [item](const metaped::Worn& y) { return y.item == item || uint32_t(y.key.lo) == item; }), c.add.end());
    if (c.add.size() == had && !has(c.off, item)) c.off.push_back(item);  // a piece of the look itself
    save();
    util::log("wear look: %s: %08X taken off %s's look (kept with it: %zu on, %zu off)", whoName(w), item, modelLabel(g_st[w].model).c_str(), c.add.size(), c.off.size());
}
// 0.15.5 (#446): a tattoo of the lead's taken off for good (tattoos.cpp). Not only off the look: the way back puts them back in what they
// wore before it, and dresses them again and again for a tattoo that's missing from that.
void tattooOff(const Ped& p, uint32_t item, bool wasOn) {
    load();
    const int w = who(p);
    if (w < 0 || !item) return;
    if (wasOn && g_st[w].on) pieceOff(p, item);
    size_t gone = 0;
    for (std::vector<metaped::Worn>* v : {&g_back[w].before, &g_back[w].self}) {
        const size_t had = v->size();
        v->erase(std::remove_if(v->begin(), v->end(), [item](const metaped::Worn& x) { return x.item == item; }), v->end());
        gone += had - v->size();
    }
    if (!gone) return;
    save();
    util::log("way back: %s: %08X was taken off for good: it isn't put back with what they wore", whoName(w), item);
}
// 0.13.1, worker fiber: a clothes change on the lead's look was just made (wardrobe.cpp): the look built again as a whole.
// False when the build didn't hold: the look is back as the game makes it, the clothes dropped, and it says so.
// colour (0.15.0, #407): the change was a hair colour: only the colour is dropped then, and the caller says so.
bool bake(const Ped& p, bool colour) {
    load();
    const int w = who(p);
    if (w < 0 || !g_st[w].on || g_applying) return true;
    g_applying = true;
    std::string why;
    const bool ok = bakeInner(w, p, &why);
    if (!ok) {
        util::log("wear look: %s: the look wouldn't build with that change (%s): the look as the game makes it, %s dropped", whoName(w), why.c_str(),
                  colour ? "the hair colour" : "clothes");
        if (colour) dropColours(w);
        else dropClothes(w);
        const State st = g_st[w];
        std::string wf;
        looks::wearFrom(p, st.model, st.look, &wf);
        wardrobe::dressOverLook(p, g_custom[w].add, colour ? g_custom[w].off : std::vector<uint32_t>{});
        if (colour && (coversAny(g_custom[w]) || !g_custom[w].off.empty()) && !bakeInner(w, p, &why)) {  // your clothes stay, built in again
            util::log("wear look: %s: nor with your clothes alone (%s): clothes dropped too", whoName(w), why.c_str());
            dropClothes(w);
            looks::wearFrom(p, st.model, st.look, &wf);
            wardrobe::dressOverLook(p, g_custom[w].add, {});
        }
        save();
        if (!colour) util::notify("%s", i18n::tr("Wear Their Look: these clothes can't be built into this look. The look is back as it was (accessories and hair are kept)").c_str());
    }
    g_lastApply = util::now();
    g_applying = false;
    return ok;
}
// 0.13.1: lead p wears a look of Wear Their Look; and whether the look is being put on now (its own dressing runs).
bool lookOn(const Ped& p) {
    load();
    const int w = who(p);
    return w >= 0 && g_st[w].on;
}
bool applying() { return g_applying; }
bool dressAgain(const Ped& p) {
    load();
    const int w = who(p);
    return w >= 0 && g_st[w].on && !g_applying && apply(w, p, true);
}
// 0.14.0: the failsafe, before it builds lead w afresh: their own head and body written back first (ownRecordBack)
void recordBack(int w) {
    load();
    const Ped me = game::me();
    if (g_record[w] && who(me) == w) ownRecordBack(w, me);
}
bool recordHolds(const Ped& p) {
    load();
    const int w = who(p);
    return w >= 0 && g_record[w];
}
bool customized() {
    load();
    const int w = who(game::me());
    return w >= 0 && g_st[w].on && (!g_custom[w].add.empty() || !g_custom[w].off.empty());
}
// Put Clothes Back on a lead in a look: your changes dropped, the look put on again as the game makes it.
void resetLook() {
    load();
    const int w = who(game::me());
    if (w < 0 || !g_st[w].on) return;
    g_custom[w] = Custom{};
    save();
    util::log("wear look: %s's changes to %s's look dropped", whoName(w), modelLabel(g_st[w].model).c_str());
    g_paused[w] = false;
    g_winCount = 0;
    jobs::post(i18n::tr("Putting the look back").c_str(), [w] {
        if (apply(w, game::me(), true))
            util::notify(i18n::tr("%s is back in %s's look as it was").c_str(), i18n::tr(whoName(w)).c_str(), modelLabel(g_st[w].model).c_str());
        ui::refresh();
    });
}

// The simulator: forget what was loaded (a new session).
void testReset() { g_finish[0] = g_finish[1] = false; g_missionSeen = -1e9; g_custom[0] = g_custom[1] = Custom{}; for (Back& b : g_back) b = Back{}; g_loaded = false; g_st[0] = g_st[1] = State{}; g_expect[0].clear(); g_expect[1].clear(); g_expectHead[0] = g_expectHead[1] = 0; g_learned.clear(); g_lasted[0].clear(); g_lasted[1].clear(); g_watching[0] = g_watching[1] = false; g_paused[0] = g_paused[1] = false; }
}  // namespace wearlook
