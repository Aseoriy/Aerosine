// Kerosene - the 64-piece test (0.15.5): what one press does for the check "never more than 64 pieces on one ped".
//
// The game holds 64 pieces on one ped, and a 65th crashed it (found by Infiexe). This fills the lead you play up to 64 with
// tattoos and accessories, then tries one more through every way Kerosene has of putting a piece on, and looks in every frame at
// how many are on. After it the lead is exactly as before. Lab builds and the simulator only (fulltest.h).
//
// How it runs: a step machine in the UI fiber's tick. Each step posts one job, or calls what a press in the menu calls, and is
// judged once no job runs and the look has held still. (Never from inside one job: those presses post jobs of their own.)
//
// What keeps the lead safe:
//   - Before the first change, what they wear (1:1), what their wardrobe holds and says is worn, and the outfit the game holds for
//     them are written to Kerosene\fulltest.ini and read back. Nothing starts when that doesn't work.
//   - Until everything is back the game's saves wait (failsafe.cpp), the pause menu's Save is refused, and Kerosene writes nothing of
//     the lead's for the save (wardrobe.cpp). A save that can't be held means no test.
//   - Nothing is bought or given: what goes on through the wardrobe is what the lead owns.
//   - Anything that comes between (they die, a switch, a mission, a menu, a new body) ends the test: as soon as that lead can be
//     dressed again everything goes back. Kerosene reloaded meanwhile: the next copy finds the file of this session and does it.
//     The game closed: its last save has nothing of the test in it, so nobody is touched; the log says where the test stopped.
//   - Something doesn't go back: the lead is told to load the last save, and the saves go on waiting for that (kHoldMost).
//   - A new body without one change of the test in the wardrobe is another save loaded, or nothing was changed yet: left alone.
#include "fulltest.h"

#ifdef KEROSENE_FULLTEST
#include "look_dress.h"
#include "undo.h"

#include <algorithm>
#include <map>
#include <set>

namespace fulltest {
namespace {
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
constexpr size_t kMost = size_t(metaped::kMostPieces);
constexpr size_t kFill = kMost - 3;       // by key up to here; the last ones through the wardrobe
constexpr double kStill = 0.4;            // the look unchanged this long: a step is over
constexpr double kStepMost = 200.0;       // a step that takes longer ends the test
constexpr double kTestMost = 420.0;       // (in game a piece takes about two seconds to load and go on) no new step after this: the way back is due
constexpr double kHoldMost = 600.0;       // the saves wait this long for a lead you don't come back to
constexpr int kBackTries = 3;
constexpr double kFillTime = 150.0, kNoMore = 30.0;  // to fill up; no piece more for this long: that's all there is

struct Kept {  // fulltest.ini: everything as it was
    int lead = -1, inv = -1;
    Ped ped;
    uint32_t held = 0;
    std::vector<metaped::Worn> on;
    std::vector<wardrobe::Owned> own;
    std::set<uint32_t> put;  // what the test may put on
};
enum class At { Idle, Quiet, Hold, Begin, Steps, Back };
struct Step {
    std::string name;
    std::function<void()> go;
    std::function<std::string()> check;  // "": passed. "-...": skipped, and why
};

At g_at = At::Idle;
bool g_looked = false, g_want = false;
Kept g_kept;
bool g_changed = false;              // the file is written: from here on something may be changed
std::vector<Step> g_steps;
size_t g_step = 0;
bool g_running = false;              // the step's go() was called
double g_t0 = 0, g_stepAt = 0, g_stillAt = 0, g_backAt = 0, g_backNext = 0, g_firstTick = 0, g_ready = -1;
std::vector<metaped::Component> g_look;
std::vector<metaped::Component> g_ours;  // the way back: how the test left them, before anyone else could dress them
double g_idleAt = -1;
std::string g_stop;                  // why the test ended before its time
size_t g_most = 0, g_stepMost = 0;   // the most pieces seen at once
int g_passed = 0, g_failed = 0, g_skipped = 0, g_tries = 0;
std::string g_firstFail;
// The begin job's and the back job's results
bool g_jobDone = false, g_back = false, g_noPauseSave = false;
std::string g_why;
std::vector<std::string> g_differs;
std::set<uint32_t> g_did;            // what was put on through the wardrobe (fulltest_step.txt has it too)
// What the steps work with
std::vector<Choice> g_free;                    // what's left to try, in order
std::vector<uint32_t> g_mine;                  // owned and not worn, for the wardrobe's steps: their places stay free
std::vector<metaped::Worn> g_full;             // the look at 64
std::map<uint32_t, uint32_t> g_slot;           // an item the test had on -> its category
std::set<uint32_t> g_tattoos;                  // the tattoos of what it may put on
std::pair<uint32_t, uint32_t> g_pair[2];       // {on, takes its place}: 0 an accessory, 1 a tattoo
int g_noted = 0;

const char* who(int w) { return w == 1 ? "Jason" : "Lucia"; }
std::wstring path() { return util::dataDir() + L"fulltest.ini"; }
std::wstring stepPath() { return util::dataDir() + L"fulltest_step.txt"; }
std::vector<metaped::Worn> onNow(const Ped& p) {
    std::vector<metaped::Worn> v;
    metaped::worn(p, &v, nullptr);
    v.erase(std::remove_if(v.begin(), v.end(), [](const metaped::Worn& x) { return !x.item; }), v.end());
    return v;
}
size_t count(const Ped& p) {
    std::vector<metaped::Component> v;
    return metaped::look(p, &v, nullptr) ? v.size() : 0;
}
bool has(const std::vector<metaped::Worn>& v, uint32_t item) {
    return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& x) { return x.item == item; });
}
// What's in a and not in b, by item and category (two of the same count twice).
// A hairstyle has versions the Wardrobe doesn't list (Lucia's bun in game: B82FE78D in her wardrobe, C3705DC9 on her), and the game picks one
// with each whole look: one or the other is the same hair.
bool sameHair(const metaped::Worn& x, const metaped::Worn& y) {
    return metaped::hair(x.cat) && x.cat == y.cat && (!wardrobe::itemKind(x.item) || !wardrobe::itemKind(y.item));
}
std::vector<metaped::Worn> less(const std::vector<metaped::Worn>& a, std::vector<metaped::Worn> b) {
    std::vector<metaped::Worn> out;
    for (const metaped::Worn& x : a) {
        const auto it = std::find_if(b.begin(), b.end(), [&x](const metaped::Worn& y) { return (y.item == x.item && y.cat == x.cat) || sameHair(x, y); });
        if (it == b.end()) out.push_back(x);
        else b.erase(it);
    }
    return out;
}
std::string names(const std::vector<metaped::Worn>& v) {
    std::string s;
    for (size_t i = 0; i < v.size() && i < 8; ++i) s += (i ? ", " : "") + metaped::name(v[i].cat) + util::fmt(":%08X", v[i].item);
    return v.size() > 8 ? s + util::fmt(" and %zu more", v.size() - 8) : s;
}

// ---- The file --------------------------------------------------------------------------------------------------
std::string textOf(const Kept& k) {
    std::string s = util::fmt("session %s\r\nlead %d %d %016llX %016llX %08X\r\n", util::gameSessionId().c_str(), k.lead, k.inv, (unsigned long long)k.ped.a,
                              (unsigned long long)k.ped.b, k.held);
    for (const metaped::Worn& x : k.on)
        s += util::fmt("on %08X %08X %016llX %08X %d %d %016llX\r\n", x.item, x.cat, (unsigned long long)x.key.lo, x.key.hi, x.key.gender, x.keyAt, (unsigned long long)x.def);
    for (const wardrobe::Owned& o : k.own)
        s += util::fmt("own %08X %08X %d %016llX %016llX\r\n", o.item, o.slot, o.worn ? 1 : 0, (unsigned long long)o.guid[0], (unsigned long long)o.guid[1]);
    for (const uint32_t it : k.put) s += util::fmt("put %08X\r\n", it);
    return s + util::fmt("end %zu %zu %zu\r\n", k.on.size(), k.own.size(), k.put.size());
}
// 1 this session's, 0 another's, -1 none or not whole
int readKept(Kept* k) {
    *k = Kept{};
    if (!util::fileExists(path())) return -1;
    bool ours = false, whole = false;
    for (const std::string& l : util::readLines(path())) {
        unsigned long long a = 0, b = 0;
        unsigned u = 0, v = 0, h = 0;
        int i = 0, j = 0;
        size_t n = 0, m = 0, q = 0;
        if (l.rfind("session ", 0) == 0) ours = util::trim(l.substr(8)) == util::gameSessionId();
        else if (sscanf(l.c_str(), "lead %d %d %llx %llx %x", &i, &j, &a, &b, &u) == 5) k->lead = i, k->inv = j, k->ped.a = a, k->ped.b = b, k->held = u;
        else if (sscanf(l.c_str(), "on %x %x %llx %x %d %d %llx", &u, &v, &a, &h, &i, &j, &b) == 7) {
            metaped::Worn x;
            x.item = u, x.cat = v, x.key.lo = a, x.key.hi = h, x.key.gender = i, x.keyAt = j, x.def = b, x.style = uint32_t(a >> 32);
            k->on.push_back(x);
        } else if (sscanf(l.c_str(), "own %x %x %d %llx %llx", &u, &v, &i, &a, &b) == 5) {
            wardrobe::Owned o;
            o.item = u, o.slot = v, o.worn = i != 0, o.guid[0] = a, o.guid[1] = b;
            k->own.push_back(o);
        } else if (sscanf(l.c_str(), "put %x", &u) == 1) k->put.insert(u);
        else if (sscanf(l.c_str(), "end %zu %zu %zu", &n, &m, &q) == 3) whole = n == k->on.size() && m == k->own.size() && q == k->put.size();
    }
    if (!ours) return 0;
    return whole && k->lead >= 0 && k->lead <= 1 && !k->on.empty() ? 1 : -1;
}
void forget() {
    DeleteFileW(path().c_str());
    DeleteFileW(stepPath().c_str());
}
void noteStep(const std::string& name) {
    std::string s = name + "\r\n";
    for (const uint32_t it : g_did) s += util::fmt("%08X\r\n", it);
    util::writeFile(stepPath(), s);
}
// Before the press, so a reload right after it knows of it.
void wearMine(uint32_t item) {
    g_did.insert(item);
    noteStep(util::fmt("step %zu, %s", g_step + 1, g_steps[g_step].name.c_str()));
    wardrobe::testWear(item);
}
// Once, before anything asks: whether a test of an earlier copy of Kerosene left something to do.
void look() {
    if (g_looked) return;
    g_looked = true;
    const int r = readKept(&g_kept);
    if (r < 0 && !util::fileExists(path())) return;
    const std::vector<std::string> l = util::readLines(stepPath());
    const std::string at = l.empty() ? std::string("its start") : util::trim(l[0]);
    if (r == 1) {
        util::log("fulltest: Aerosine was loaded again during the test (%s): %s is put back as they were", at.c_str(), who(g_kept.lead));
        for (size_t i = 1; i < l.size(); ++i) if (const uint32_t it = uint32_t(strtoul(l[i].c_str(), nullptr, 16))) g_did.insert(it);
        g_at = At::Back, g_changed = true, g_stop = "Aerosine was loaded again";
        g_backAt = util::now();
        return;
    }
    util::log("fulltest: FAIL %s: the game closed there. Your save has nothing of the test in it", at.c_str());
    util::toast("The last 64-piece test stopped at: %s", at.c_str());
    forget();
}

// The pause menu's Save, held or let go (ViceHook 0.32.0 and newer). False: it can't be.
bool holdPause(DWORD ms) {
    using Fn = BOOL (*)(DWORD, const char*);
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    static const Fn fn = vh ? reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(vh, "holdPauseSave"))) : nullptr;
    return fn && fn(ms, "Aerosine's 64-piece test is running: no saving yet") != FALSE;
}

// ---- What must be true ------------------------------------------------------------------------------------------
// Why nobody can be dressed right now. nullptr: they can.
const char* notNow(int lead) {
    const Ped me = game::me();
    return !game::exists(me) || ENTITY::IS_ENTITY_DEAD(me)          ? "your character isn't in control"
           : CAM::IS_SCREEN_FADED_OUT()                             ? "the screen is dark"
           : STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()              ? "a character switch"
           : game::transformed() || game::restorable()              ? "you're not in your own body"
           : game::lead() != lead                                   ? "another character is played"
           : nativeWardrobe::hereBusy() || wardrobe::shopAway()     ? "a shop menu is open"
           : wearlook::active() || wearlook::applying()             ? "a look of Wear Their Look is on"
           : failsafe::restoring()                                  ? "Restore Character runs"
           : failsafe::inventoryGone()                              ? "the inventory reads empty"
                                                                    : nullptr;
}
const char* cantStart() {
    const int w = game::lead();
    std::string why;
    if (w < 0) return "play as Jason or Lucia";
    if (const char* no = notNow(w)) return no;
    const Ped me = game::me();
    return weatherfix::missionNow() == 1                        ? "a mission or activity is on"
           : game::vehicle().valid()                            ? "get out of the vehicle"
           : wearlook::anyOn() || wearlook::recordHolds(me)     ? "a look of Wear Their Look is on"
           : wardrobe::keepsOff()                               ? "switch Stay Undressed and Always Shoeless off"
           : !undo::ownLook() || undo::ownMissing()             ? "an addon's clothes are on"
           : !metaped::canWear(&why) || !metaped::canDress(&why) ? "clothes can't be changed on this game version"
           : failsafe::health(me, w) != 1                       ? "your character's look can't be read as whole"
                                                                : nullptr;
}

// ---- The test's pieces ------------------------------------------------------------------------------------------
bool keyOf(const Ped& p, uint32_t item, metaped::PieceKey* k) { return metaped::pieceKey(p, item, k) && k->lo; }
// The next piece of the kind that has a place of its own on p: nothing it may go over is on.
// A tattoo first where nothing is that the game doesn't wear with it; when there's no such place left, where only its own place is free.
bool nextFree(const Ped& p, bool tattoo, Choice* out) {
    const std::vector<metaped::Worn> on = onNow(p);
    for (const bool alone : {true, false}) {
        if (!alone && !tattoo) break;
        for (auto it = g_free.begin(); it != g_free.end(); ++it) {
            if (it->tattoo != tattoo || has(on, it->item) || (!alone && !it->slot)) continue;
            const auto s = g_slot.find(it->item);
            const uint32_t own = s != g_slot.end() ? s->second : it->slot;
            const bool taken = std::any_of(on.begin(), on.end(), [&](const metaped::Worn& x) {
                return x.cat == own || (alone && (s == g_slot.end() || tattoo) && std::find(it->parts.begin(), it->parts.end(), x.cat) != it->parts.end());
            });
            if (taken) continue;
            *out = *it;
            g_free.erase(it);
            return true;
        }
    }
    return false;
}
std::vector<uint32_t> free2(const Ped& p) {
    std::vector<uint32_t> v;
    Choice c;
    if (nextFree(p, false, &c) || nextFree(p, true, &c)) v.push_back(c.item);
    if (nextFree(p, true, &c) || nextFree(p, false, &c)) v.push_back(c.item);
    return v;
}
// Worker fiber: p wears v again, piece by piece (what isn't in it off, what's missing on).
void backTo(const Ped& p, const std::vector<metaped::Worn>& v) {
    std::vector<metaped::Worn> left;
    if (!less(v, onNow(p)).empty() || !less(onNow(p), v).empty()) wardrobe::wearExactly(p, v, who(g_kept.lead), &left);
}
// Worker fiber: pieces on by key until n are. Eight at a time; one that took the place of theirs comes off again.
void fillTo(size_t n, double seconds) {
    const Ped me = game::me();
    const double end = util::now() + seconds;
    std::map<uint32_t, std::vector<uint32_t>> at;
    size_t most = 0;
    double mostAt = util::now();
    while (g_stop.empty() && util::now() < end && count(me) < n) {
        if (const size_t c = count(me); c > most) most = c, mostAt = util::now();
        else if (util::now() - mostAt > kNoMore) break;
        std::vector<metaped::PieceKey> keys;
        std::vector<Choice> later;
        const size_t room = n - count(me);
        while (keys.size() < std::min<size_t>(8, room)) {
            Choice c;
            // accessories first, as many as there are places for: whether tattoos count for the game's 64 isn't known
            if (!nextFree(me, false, &c) && !nextFree(me, true, &c)) break;
            // (two of one batch for one place: the second only next time round)
            const bool twice = std::any_of(keys.begin(), keys.end(), [&](const metaped::PieceKey& k) {
                const std::vector<uint32_t>& other = at[uint32_t(k.lo)];
                return std::any_of(c.parts.begin(), c.parts.end(), [&](uint32_t x) { return std::find(other.begin(), other.end(), x) != other.end(); });
            });
            metaped::PieceKey k;
            if (twice) later.push_back(c);
            else if (keyOf(me, c.item, &k)) keys.push_back(k), at[c.item] = c.parts;
        }
        g_free.insert(g_free.begin(), later.begin(), later.end());
        if (keys.empty()) break;
        wear(me, keys, nullptr, nullptr);
        for (int i = 0; i < 6; ++i) WAIT(100);
        const std::vector<metaped::Worn> now = onNow(me);
        for (const metaped::PieceKey& k : keys)
            for (const metaped::Worn& x : now)
                if (x.item == uint32_t(k.lo)) g_slot[x.item] = x.cat;
        // One in a place, as a whole look of the game's has it: of two of the test's the newer stays
        std::set<uint32_t> off;
        for (const metaped::PieceKey& k : keys)
            for (const metaped::Worn& x : now)
                if (const auto s = g_slot.find(uint32_t(k.lo)); s != g_slot.end() && x.cat == s->second && x.item != s->first && g_slot.count(x.item) && !off.count(s->first)) off.insert(x.item);
        for (const uint32_t it : off) metaped::removeItem(me, it);
        const std::vector<metaped::Worn> gone = less(g_kept.on, now);
        const bool crowded = std::any_of(now.begin(), now.end(), [&](const metaped::Worn& x) { return !g_slot.count(x.item) && std::any_of(keys.begin(), keys.end(), [&](const metaped::PieceKey& k) {
            const auto s = g_slot.find(uint32_t(k.lo)); return s != g_slot.end() && s->second == x.cat; }); });
        if (crowded)  // and beside one of theirs it goes
            for (const metaped::PieceKey& k : keys)
                if (const auto s = g_slot.find(uint32_t(k.lo)); s != g_slot.end() && std::any_of(now.begin(), now.end(), [&](const metaped::Worn& x) { return !g_slot.count(x.item) && x.cat == s->second; }))
                    metaped::removeItem(me, s->first);
        if (!off.empty() || crowded) for (int i = 0; i < 3; ++i) WAIT(100);
        if (gone.empty()) continue;
        util::log("fulltest: %s made room for the test's pieces: back on", names(gone).c_str());
        std::vector<metaped::PieceKey> back;
        for (const metaped::Worn& g : gone) {
            for (const metaped::PieceKey& k : keys)
                if (const auto s = g_slot.find(uint32_t(k.lo)); s != g_slot.end() && s->second == g.cat) metaped::removeItem(me, s->first);
            if (g.keyAt >= 0) back.push_back(g.key);
        }
        for (int i = 0; i < 3; ++i) WAIT(100);
        if (!back.empty()) wear(me, back, nullptr, nullptr);
        for (int i = 0; i < 4; ++i) WAIT(100);
    }
    util::log("fulltest: filled to %zu of %zu: %zu pieces tried, %zu left to try", count(me), n, at.size(), g_free.size());
}

// ---- The steps --------------------------------------------------------------------------------------------------
void job(std::function<void()> fn) { jobs::post("64-piece test", std::move(fn)); }
void add(const char* name, std::function<void()> go, std::function<std::string()> check) { g_steps.push_back({name, std::move(go), std::move(check)}); }
// Hair the Wardrobe doesn't list: a wardrobe change is then made its older way, which keeps what is in the wardrobe and what Kerosene remembers,
// not what was put on by key alone (the test's pieces). The way back brings back all of theirs.
bool oddHair() {
    return std::any_of(g_kept.on.begin(), g_kept.on.end(), [](const metaped::Worn& x) { return metaped::hair(x.cat) && x.item && !wardrobe::itemKind(x.item); });
}
// At 64 with one more asked for: nothing of the 64 lost but what the new one took the place of. any: of an outfit with too many, whichever
// had no room.
std::string stillFull(const std::vector<uint32_t>& asked, bool any = false) {
    const std::vector<metaped::Worn> now = onNow(game::me());
    std::vector<metaped::Worn> lost = less(g_full, now), more = less(now, g_full);
    for (const metaped::Worn& x : more) {
        if (std::find(asked.begin(), asked.end(), x.item) == asked.end()) return "not asked for, and on: " + names({x});
        auto it = std::find_if(lost.begin(), lost.end(), [&x](const metaped::Worn& y) { return y.cat == x.cat; });
        if (it == lost.end() && any) it = std::find_if(lost.begin(), lost.end(), [](const metaped::Worn& y) { return !metaped::bodyPart(y.cat) && !metaped::hair(y.cat) && !metaped::covers(y.cat); });
        if (it == lost.end()) return "it went on without a place: " + names({x});
        lost.erase(it);
    }
    return lost.empty() ? std::string() : "lost: " + names(lost);
}
// A step at 64: back at 64 first, then `go` with one or two pieces that have no place.
void oneMore(const char* name, std::function<bool(std::vector<uint32_t>&)> go, bool wholeLook = false, bool any = false) {
    auto asked = std::make_shared<std::vector<uint32_t>>();
    auto why = std::make_shared<std::string>();
    add("back to 64", [] { job([] { backTo(game::me(), g_full); }); },
        [] { const auto l = less(g_full, onNow(game::me())); return l.empty() ? std::string() : "not on again: " + names(l); });
    add(name, [=] {
            asked->clear();
            if (count(game::me()) < kMost) return void(*why = "-there aren't 64 on");
            if (wholeLook && !nothingOff(g_kept.lead)) return void(*why = "-Wearing Now or Take Off Everything has pieces kept: they would be forgotten");
            *asked = free2(game::me());
            if (asked->empty()) return void(*why = "-no piece left that has a place of its own");
            if (!go(*asked)) *why = "-nothing to try it with";
        },
        [=] { return !why->empty() ? *why : stillFull(*asked, any); });
}
bool ownedUnworn(uint32_t item) {
    return std::any_of(g_kept.own.begin(), g_kept.own.end(), [item](const wardrobe::Owned& o) { return o.item == item && !o.worn; });
}
// Through the wardrobe only what the lead owns: a piece they don't have would have to be given to them. Four are enough.
void reserve(const std::vector<metaped::Worn>& on) {
    g_mine.clear();
    std::vector<uint32_t> taken;
    for (const metaped::Worn& x : on) taken.push_back(x.cat);
    const auto among = [&](const Choice& c) { return std::any_of(c.parts.begin(), c.parts.end(), [&](uint32_t x) { return std::find(taken.begin(), taken.end(), x) != taken.end(); }); };
    for (const bool tattoo : {false, true})
        for (const Choice& c : g_free) {
            if (g_mine.size() >= 4 || c.tattoo != tattoo || !ownedUnworn(c.item) || among(c)) continue;
            g_mine.push_back(c.item);
            taken.insert(taken.end(), c.parts.begin(), c.parts.end());
        }
    taken.erase(taken.begin(), taken.begin() + long(on.size()));
    g_free.erase(std::remove_if(g_free.begin(), g_free.end(), [&](const Choice& c) { return ownedUnworn(c.item) || among(c); }), g_free.end());
}
uint32_t nextMine() {
    if (g_mine.empty()) return 0;
    const uint32_t it = g_mine.back();
    g_mine.pop_back();
    return it;
}
void plan() {
    g_steps.clear();
    g_step = 0;
    add("fill up", [] { job([] { fillTo(kFill, kFillTime); }); },
        [] { const size_t n = count(game::me()); return n >= kFill ? std::string() : util::fmt("only %zu pieces could be put on", n); });
    for (int i = 0; i < 3; ++i) {
        auto item = std::make_shared<uint32_t>(0);
        auto was = std::make_shared<std::vector<metaped::Worn>>();
        add("one more from the wardrobe", [=] {
                *was = onNow(game::me());
                if (count(game::me()) >= kMost || g_mine.size() < 2) return;  // the last one is for the step at 64
                *item = nextMine();
                wearMine(*item);
            },
            [=]() -> std::string {
                if (!*item) return "-64 are on already, or no more owned pieces that aren't worn";
                const std::vector<metaped::Worn> now = onNow(game::me());
                if (!has(now, *item)) return util::fmt("%08X didn't go on", *item);
                std::vector<metaped::Worn> lost = less(*was, now);
                const auto cat = std::find_if(now.begin(), now.end(), [&](const metaped::Worn& x) { return x.item == *item; })->cat;
                lost.erase(std::remove_if(lost.begin(), lost.end(), [&](const metaped::Worn& x) { return x.cat == cat || (oddHair() && std::none_of(g_kept.own.begin(), g_kept.own.end(), [&x](const wardrobe::Owned& o) { return o.item == x.item && o.worn; })); }), lost.end());
                return lost.empty() ? std::string() : "lost: " + names(lost);
            });
    }
    add("up to 64", [] { job([] { fillTo(kMost, kFillTime); g_full = wardrobe::keyedPieces(game::me(), true); }); },
        [] { const size_t n = count(game::me()); return n == kMost ? std::string() : util::fmt("%zu pieces are on", n); });
    oneMore("a 65th by its key", [](std::vector<uint32_t>& v) {
        job([v] {
            const Ped me = game::me();
            for (const uint32_t it : v) {
                metaped::PieceKey k;
                if (!keyOf(me, it, &k)) continue;
                for (int i = 0; i < 40 && metaped::pieceLoaded(k) != 1; ++i) { if (i % 10 == 0) metaped::requestPiece(k); WAIT(50); }
                if (metaped::wearPiece(me, k)) util::log("fulltest: %08X was taken with %zu on", it, count(me));
            }
        });
        return true;
    });
    oneMore("two at once by key", [](std::vector<uint32_t>& v) {
        job([v] {
            std::vector<metaped::PieceKey> keys;
            for (const uint32_t it : v) if (metaped::PieceKey k; keyOf(game::me(), it, &k)) keys.push_back(k);
            wear(game::me(), keys, nullptr, nullptr);
        });
        return true;
    });
    oneMore("Clothing on anyone", [](std::vector<uint32_t>& v) { wardrobe::wearOn(game::me(), v[0]); return true; });
    oneMore("Wearing Now", [](std::vector<uint32_t>& v) {
        metaped::Worn x;
        x.item = v[0];
        if (ownedUnworn(x.item) || !keyOf(game::me(), x.item, &x.key)) return false;  // an owned one goes the wardrobe's way: below
        x.keyAt = 0;
        backOn(x);
        return true;
    });
    oneMore("a list of 66, piece by piece", [](std::vector<uint32_t>& v) {
        job([v] {
            std::vector<metaped::Worn> want = g_full, left;
            for (const uint32_t it : v) {
                metaped::Worn x;
                x.item = it;
                if (!keyOf(game::me(), it, &x.key)) continue;
                x.keyAt = 0;
                want.push_back(x);
            }
            wardrobe::wearExactly(game::me(), want, who(g_kept.lead), &left);
        });
        return true;
    });
    for (int t = 0; t < 2; ++t)
        add(t ? "a tattoo in place of another" : "an accessory in place of another", [t] {
                job([t] {
                    backTo(game::me(), g_full);
                    g_pair[t] = {};
                    // One of the test's own, and another that goes to the same place: a tattoo's is only known once it was on
                    for (const auto& [item, cat] : g_slot) {
                        if (g_tattoos.count(item) != size_t(t) || !has(g_full, item)) continue;
                        const auto was = std::find_if(g_slot.begin(), g_slot.end(), [&](const auto& x) { return x.second == cat && !has(g_full, x.first) && g_tattoos.count(x.first) == size_t(t); });
                        const auto c = std::find_if(g_free.begin(), g_free.end(), [&](const Choice& x) { return x.tattoo == (t != 0) && !has(g_full, x.item) && (t ? x.slot == cat : std::find(x.parts.begin(), x.parts.end(), cat) != x.parts.end()); });
                        if (was == g_slot.end() && c == g_free.end()) continue;
                        g_pair[t] = {item, was != g_slot.end() ? was->first : c->item};
                        break;
                    }
                    if (g_pair[t].second) wardrobe::wearOn(game::me(), g_pair[t].second);
                });
            },
            [t]() -> std::string {
                if (!g_pair[t].second) return "-no two for the same place";
                const std::vector<metaped::Worn> now = onNow(game::me());
                if (!has(now, g_pair[t].second)) return util::fmt("%08X didn't take the place of %08X", g_pair[t].second, g_pair[t].first);
                return stillFull({g_pair[t].second});
            });
    add("one off and on again", [] {
            job([] {
                const Ped me = game::me();
                backTo(me, g_full);
                const auto x = std::find_if(g_full.rbegin(), g_full.rend(), [](const metaped::Worn& w) { return g_slot.count(w.item) && w.keyAt >= 0; });
                g_noted = 0;
                if (x == g_full.rend() || !metaped::removeItem(me, x->item)) return;
                for (int i = 0; i < 20 && has(onNow(me), x->item); ++i) WAIT(100);
                g_noted = int(count(me));
                wear(me, {x->key}, nullptr, nullptr);
            });
        },
        [] { return g_noted != int(kMost) - 1 ? util::fmt("%d on without it", g_noted) : stillFull({}); });
    // The ones that build the whole look, last
    oneMore("one more from the wardrobe, at 64", [](std::vector<uint32_t>& v) {
        const uint32_t it = nextMine();
        if (!it) return false;
        v = {it};
        wearMine(it);
        return true;
    }, true);
    oneMore("an outfit of 66", [](std::vector<uint32_t>& v) {
        std::string list = wardrobe::testStoryOutfit();
        for (const uint32_t it : v) {
            metaped::PieceKey k;
            if (!keyOf(game::me(), it, &k)) continue;
            list += util::fmt(",=%08X:%08X:%016llX:%08X:%d", it, 0u, (unsigned long long)k.lo, k.hi, k.gender);
        }
        wardrobe::testApplyStoryList(list);
        return true;
    }, true, true);
    add("Put Clothes Back", [] { g_noted = nothingOff(g_kept.lead); if (g_noted) wardrobe::testPutBack(); },
        [] { return g_noted ? std::string() : std::string("-Wearing Now or Take Off Everything has pieces kept: they would be forgotten"); });
    add("a Character Look, and pieces right after it", [] {
            g_noted = looks::count(game::me());
            if (g_noted <= 0) return;
            wardrobe::testStoryLook(0);
            job([] { fillTo(kMost, kFillTime); });
        },
        [] { return g_noted > 0 ? std::string() : std::string("-there is no Character Look for this body"); });
}

// ---- Before the first change (worker fiber) -----------------------------------------------------------------------
bool begin(std::string* why) {
    const Ped me = game::me();
    const int w = game::lead();
    failsafe::beforeChange("the 64-piece test");  // the restore point of this session, of how they are now
    Kept k;
    k.lead = w;
    k.ped = me;
    k.on = wardrobe::keyedPieces(me, true);
    wardrobe::Contents c;
    if (k.on.empty() || k.on.size() > kMost) { *why = util::fmt("%zu pieces are on", k.on.size()); return false; }
    if (!wardrobe::load(me, &c, why, w)) return false;
    // Without its key a piece only comes back with a whole look: then nobody could say it does.
    for (metaped::Worn& x : k.on)  // (the game's record has none for a version of a hairstyle: built then, as for the restore point)
        if (x.item && x.keyAt < 0 && !metaped::bodyPart(x.cat) && wardrobe::buildKey(me, x.item, &x.key, x.style)) x.keyAt = 0;
    for (const metaped::Worn& x : k.on)
        if (x.item && x.keyAt < 0 && !metaped::bodyPart(x.cat) && (metaped::listable(x.cat) || metaped::hair(x.cat)) && !wardrobe::itemKind(x.item)) {
            *why = "a piece you wear could not be put back by itself (" + metaped::name(x.cat) + ")";
            return false;
        }
    k.inv = c.inv;
    k.own = c.items;
    k.held = wardrobe::heldOutfitOf(w == 1 ? kJason : kLucia);
    g_free = choices(me);
    for (const Choice& x : g_free)
        if (!has(k.on, x.item)) k.put.insert(x.item);
    g_free.erase(std::remove_if(g_free.begin(), g_free.end(), [&](const Choice& x) { return !k.put.count(x.item); }), g_free.end());
    if (g_free.size() < 40) { *why = util::fmt("only %zu pieces to try", g_free.size()); return false; }
    if (game::me() != me || game::lead() != w) { *why = "another character is played"; return false; }
    g_did.clear();
    noteStep("its start");
    Kept r;
    if (!util::writeFile(path(), textOf(k)) || readKept(&r) != 1 || textOf(r) != textOf(k)) {
        *why = "its file couldn't be written";
        forget();
        return false;
    }
    g_kept = k;
    reserve(k.on);
    g_changed = true;
    keepState(me, false);
    wardrobe::recordHeld(false);  // an outfit the game holds isn't kept as a story outfit on the way
    g_slot.clear();
    g_tattoos.clear();
    for (const Choice& x : g_free) if (x.tattoo) g_tattoos.insert(x.item);
    util::log("fulltest: %s: %zu pieces on, %zu owned, %zu to try, outfit %08X", who(w), k.on.size(), k.own.size(), k.put.size(), k.held);
    return true;
}

// ---- The way back (worker fiber) -----------------------------------------------------------------------------------
using Guid = std::pair<uint64_t, uint64_t>;
Guid guidOf(const wardrobe::Owned& o) { return {o.guid[0], o.guid[1]}; }
// What still isn't as it was. Empty: everything is.
std::vector<std::string> differs(const Ped& me, const Kept& k, bool body, bool wardrobeToo) {
    std::vector<std::string> out;
    if (body) {
        const std::vector<metaped::Worn> now = onNow(me);
        if (now.empty()) return {"the look can't be read"};
        for (const metaped::Worn& x : less(k.on, now)) out.push_back("missing " + names({x}));
        for (const metaped::Worn& x : less(now, k.on)) out.push_back("still on " + names({x}));
    }
    if (!wardrobeToo) return out;
    wardrobe::Contents c;
    std::string why;
    if (!wardrobe::load(me, &c, &why, k.lead)) return {"the wardrobe can't be read: " + why};
    std::map<Guid, bool> have;
    std::set<uint32_t> owned;
    for (const wardrobe::Owned& x : c.items) have[guidOf(x)] = x.worn;
    for (const wardrobe::Owned& o : k.own) {
        owned.insert(o.item);
        const auto it = have.find(guidOf(o));
        if (it == have.end()) out.push_back(util::fmt("%08X isn't in the wardrobe", o.item));
        else if (it->second != o.worn) out.push_back(util::fmt("%08X is %s in the wardrobe", o.item, it->second ? "worn" : "not worn"));
    }
    for (const wardrobe::Owned& x : c.items)
        if (k.put.count(x.item) && !owned.count(x.item))
            out.push_back(util::fmt("%08X is new in the wardrobe", x.item));
    return out;
}
void putBack() {
    const Kept& k = g_kept;
    Ped me = game::me();
    const auto still = [&] { return notNow(k.lead) == nullptr; };
    wardrobe::Contents c;
    std::string why;
    g_differs = {"the wardrobe can't be read"};
    if (!still() || !wardrobe::load(me, &c, &why, k.lead)) return;
    std::map<Guid, bool> was;
    for (const wardrobe::Owned& o : k.own) was[guidOf(o)] = o.worn;
    const auto changed = [&](const wardrobe::Owned& o) {
        const auto it = was.find(guidOf(o));
        return it != was.end() && it->second != o.worn;
    };
    const std::vector<metaped::Worn> now = onNow(me);
    if (now.empty()) return void(g_differs = {"the look can't be read"});
    // The wardrobe still says so of what the test put on through it (one may have been refused): not another save's.
    const size_t did = size_t(std::count_if(c.items.begin(), c.items.end(), [&](const wardrobe::Owned& o) { return o.worn && g_did.count(o.item) && changed(o); }));
    const bool mark = did && did + 1 >= g_did.size();
    const bool mission = weatherfix::missionNow() == 1, same = me == k.ped;
    // (on another body one or two of them may be that save's own)
    const bool mine = std::count_if(now.begin(), now.end(), [&](const metaped::Worn& x) { return k.put.count(x.item) && !has(k.on, x.item); }) > (same ? 0 : 2);
    // Another body, and neither it nor the wardrobe has the test's pieces: another save, or nothing had been changed yet.
    if (!same && !mark && !mine) {
        util::log("fulltest: a new body without the test's pieces on it or in the wardrobe: left as the game has it");
        g_differs.clear();
        g_back = true;
        return;
    }
    std::vector<metaped::Component> shows;
    const bool left = same && metaped::look(me, &shows, nullptr) && !metaped::differs(g_ours, shows);
    const bool body = mine || left || !mission;  // what a mission has dressed them in stays
    for (int round = 1; round <= 3 && still(); ++round) {  // the wardrobe first: a whole look is built from it
        bool any = false;
        for (const bool on : {false, true})
            for (const wardrobe::Owned& o : c.items) {
                if (o.worn == on || !changed(o)) continue;
                wardrobe::equip(c.inv, o.guid, on);
                any = true;
                WAIT(0);
            }
        if (!any) break;
        for (int i = 0; i < 5; ++i) WAIT(100);
        if (!wardrobe::load(me, &c, &why, k.lead)) break;
    }
    for (int round = 1; body && round <= 3 && still(); ++round) {
        me = game::me();
        std::vector<metaped::Worn> left;
        wardrobe::wearExactly(me, k.on, who(k.lead), &left);
        wardrobe::restyle(me, who(k.lead), k.on);
        const std::vector<metaped::Worn> gone = less(k.on, onNow(me));
        if (gone.empty() && less(onNow(me), k.on).empty()) break;
        // the body's own parts only come with a whole look
        const bool part = failsafe::health(me, k.lead) != 1 || std::any_of(gone.begin(), gone.end(), [](const metaped::Worn& x) { return x.keyAt < 0 || metaped::buildPart(x.cat); });
        util::log("fulltest: way back, round %d: %zu missing (%s)", round, gone.size(), names(gone).c_str());
        if (part && still()) round == 1 ? void(wardrobe::dressFromWardrobe(true)) : void(failsafe::restoreNow(k.lead, false));
    }
    if (!still()) return void(g_differs = {"interrupted"});
    me = game::me();
    const uint32_t ch = k.lead == 1 ? kJason : kLucia;
    if (!mission && wardrobe::heldOutfitOf(ch) != k.held) wardrobe::setHeldOutfitOf(ch, k.held);
    for (int i = 0; i < 5; ++i) WAIT(100);
    g_differs = differs(me, k, body, true);
    if (const uint32_t held = wardrobe::heldOutfitOf(ch); !mission && !k.held && k.put.count(held)) {
        // The last piece the game was given stays there (g_given in wardrobe.cpp, since 0.12.1; in game, 2026-12-29: a tattoo of the test's, and
        // 0 doesn't take it out). It's a piece, not an outfit: nothing dresses them from it.
        util::log("fulltest: %08X is left where the game holds an outfit for them: a piece, not an outfit", held);
    } else if (!mission && held != k.held) {
        // The game holds one again at once (in game, 2026-12-29: there was none before). It may have been made with the test's pieces on:
        // written from what they wear now, their own, as for any save.
        std::string how = "not tried";
        const bool own = !k.held && body && g_differs.empty() && ownOutfit(me, ch, held, &how);
        if (own) for (int i = 0; i < 20; ++i) WAIT(100);  // the game fills the character in again after it
        if (own) g_differs = differs(me, k, body, true);
        util::log("fulltest: the game holds outfit %08X for them (%08X before): %s", held, k.held, own ? ("written with their own clothes: " + how).c_str() : how.c_str());
        if (!own) g_differs.push_back(util::fmt("the outfit the game holds for them: %08X", held));
    }
    g_back = g_differs.empty();
    if (g_back) keepState(me, true);
}

// ---- The run -------------------------------------------------------------------------------------------------------
void stopFor(const std::string& why) {
    if (!g_stop.empty()) return;
    g_stop = why;
    util::log("fulltest: ended at \"%s\": %s", g_step < g_steps.size() ? g_steps[g_step].name.c_str() : "its start", why.c_str());
}
void judge(const Step& s, const std::string& r, double now) {
    const size_t n = count(game::me());
    if (!r.empty() && r[0] == '-') {
        ++g_skipped;
        return util::log("fulltest: skipped %s: %s", s.name.c_str(), r.c_str() + 1);
    }
    r.empty() ? ++g_passed : ++g_failed;
    if (!r.empty() && g_firstFail.empty()) g_firstFail = s.name;
    util::log("fulltest: %s %s: %s%zu on, most %zu, %.1f s", r.empty() ? "PASS" : "FAIL", s.name.c_str(), r.empty() ? "" : (r + ", ").c_str(), n, g_stepMost, now - g_stepAt);
}
void finish() {
    size_t tattoo = 0, other = 0;
    for (const metaped::Worn& x : g_full) if (g_slot.count(x.item)) (g_tattoos.count(x.item) ? tattoo : other)++;
    const bool resumed = g_steps.empty();
    util::log("fulltest: %d passed, %d failed, %d skipped, most pieces at once %zu, at 64 with %zu tattoos and %zu accessories of the test, everything back: %s%s%s", g_passed, g_failed,
              g_skipped, g_most, tattoo, other, g_back ? "yes" : "NO", g_stop.empty() ? "" : ", ended early: ", g_stop.c_str());
    for (const std::string& d : g_differs) util::log("fulltest: not back: %s", d.c_str());
    if (!g_back) util::toast("64-piece test: not everything could be put back, and the game saves again now");
    else if (!g_stop.empty()) util::toast("64-piece test: ended early (%s). Everything is as before", g_stop.c_str());
    else if (g_failed) util::toast("64-piece test: %d failed (%s). Everything is as before", g_failed, g_firstFail.c_str());
    else util::toast("64-piece test: all %d passed%s. Everything is as before", g_passed, g_skipped ? util::fmt(", %d skipped", g_skipped).c_str() : "");
    if (!resumed) wardrobe::recordHeld(true);
    forget();
    g_steps.clear();
    g_changed = false;
    holdPause(0);
    g_at = At::Idle;
}
void toBack(double now) {
    g_at = At::Back;
    g_backAt = now, g_backNext = 0, g_ready = g_idleAt = -1;
    g_ours.clear();
    g_tries = 0;
    g_jobDone = g_back = false;
    if (g_changed) noteStep("the way back");
}
void refuse(const std::string& why) {
    util::log("fulltest: not started: %s", why.c_str());
    util::toast("64-piece test: not now: %s", why.c_str());
    holdPause(0);
    g_at = At::Idle;
}
}  // namespace

bool on() { look(); return g_at != At::Idle; }
bool keeps(int w) { return on() && g_changed && w == g_kept.lead; }
bool holds() { return on() && g_at != At::Quiet && !(g_at == At::Back && util::now() - g_backAt > kHoldMost); }
std::string status() {
    if (!on()) return {};
    return g_at == At::Steps ? util::fmt("step %zu of %zu", std::min(g_step + 1, g_steps.size()), g_steps.size()) : g_at == At::Back ? g_tries >= kBackTries && !g_back ? "not everything could be put back: load your last save" : "putting everything back" : "starting";
}
void start() { g_want = true; }
#ifndef _WIN32
void testReload() {
    g_looked = g_want = g_changed = g_running = g_jobDone = g_back = false;
    g_did.clear();
    g_at = At::Idle;
    g_firstTick = 0, g_ready = g_idleAt = -1, g_ours.clear(), g_passed = g_failed = g_skipped = g_tries = 0;
    g_kept = Kept{};
    if (!g_steps.empty()) wardrobe::recordHeld(true);
    g_steps.clear(), g_stop.clear(), g_look.clear(), g_free.clear(), g_mine.clear(), g_full.clear(), g_slot.clear(), g_differs.clear();
}
bool testResult(int* passed, int* failed, int* skipped) { *passed = g_passed, *failed = g_failed, *skipped = g_skipped; return g_back; }
#endif

void tick(double now) {
    look();
    if (g_firstTick <= 0) g_firstTick = now;
    if (g_want) {
        g_want = false;
        if (g_at != At::Idle) return util::toast("The 64-piece test is running");
        if (const char* no = cantStart()) return refuse(no);
        g_at = At::Quiet;
        g_t0 = now;
        g_stop.clear(), g_firstFail.clear(), g_differs.clear(), g_look.clear(), g_steps.clear();
        g_most = g_passed = g_failed = g_skipped = 0;
        g_back = false;
        g_full.clear();
        util::log("fulltest: started");
    }
    if (g_at == At::Idle) return;
    g_noPauseSave = holds() && !holdPause(10000);
    if (g_at == At::Quiet) {  // what is still to be done first
        if (jobs::busy() || wardrobe::saveWritePending(game::lead())) return now - g_t0 > 15.0 ? refuse("Aerosine is still busy") : void();
        g_at = At::Hold;
        g_stepAt = now;
        return;
    }
    if (g_at == At::Hold) {
        if (const char* no = cantStart()) return refuse(no);
        if (!failsafe::savesHeld()) return now - g_stepAt > 2.0 ? refuse("the game's saves can't be held") : void();
        if (g_noPauseSave) return refuse("the pause menu's Save can't be held (ViceHook 0.32.0 or newer can)");
        if (now - g_stepAt < 1.0 || failsafe::saveRuns()) return now - g_stepAt > 30.0 ? refuse("the game is saving") : void();
        g_at = At::Begin;
        g_jobDone = false;
        g_why = "it couldn't begin";
        g_changed = false;
        job([] { if (begin(&g_why)) g_why.clear(); g_jobDone = true; });
        return;
    }
    if (g_at == At::Begin) {
        if (!g_jobDone || jobs::busy()) return;
        if (!g_changed) return refuse(g_why);
        plan();
        g_running = false;
        g_t0 = now;
        g_at = At::Steps;
    }
    if (g_at == At::Steps) {
        const Ped me = game::me();
        std::vector<metaped::Component> v;
        if (metaped::look(me, &v, nullptr)) {
            if (g_look.empty() || metaped::differs(g_look, v)) g_look = v, g_stillAt = now;
            g_most = std::max(g_most, v.size()), g_stepMost = std::max(g_stepMost, v.size());
        }
        if (g_stop.empty()) {
            if (const char* no = notNow(g_kept.lead)) stopFor(no);
            else if (weatherfix::missionNow() == 1) stopFor("a mission or activity started");
            else if (me != g_kept.ped) stopFor("the game made your character again");
            else if (failsafe::broken()) stopFor("the head or the body is missing"), ++g_failed;
            else if (g_stepMost > kMost) {
                ++g_failed;
                util::log("fulltest: FAIL %s: %zu pieces at once", g_step < g_steps.size() ? g_steps[g_step].name.c_str() : "?", g_stepMost);
                stopFor(util::fmt("%zu pieces at once", g_stepMost));
            } else if (g_running && now - g_stepAt > kStepMost) stopFor("a step took too long"), ++g_failed;
        }
        if (!g_stop.empty()) return toBack(now);
        if (!g_running) {
            if (g_step >= g_steps.size()) return toBack(now);
            if (now - g_t0 > kTestMost) {
                util::log("fulltest: skipped the last %zu steps: no time left", g_steps.size() - g_step);
                g_skipped += int(g_steps.size() - g_step);
                return toBack(now);
            }
            noteStep(util::fmt("step %zu, %s", g_step + 1, g_steps[g_step].name.c_str()));
            g_running = true;
            g_stepAt = g_stillAt = now;
            g_stepMost = v.size();
            return g_steps[g_step].go();
        }
        if (jobs::busy()) return void(g_stillAt = now);
        if (now - g_stillAt < kStill || metaped::fullForNow(me)) return;
        const Step& s = g_steps[g_step];
        const std::string r = s.check();
        judge(s, r, now);
        if (g_step == 0 && !r.empty() && count(me) < kFill) return stopFor(r), toBack(now);
        g_running = false;
        ++g_step;
        return;
    }
    // The way back: as soon as that lead can be dressed again, and once more if something is missing
    if (g_jobDone && !jobs::busy()) {
        g_jobDone = false;
        if (g_back || (g_tries >= kBackTries && now - g_backAt > kHoldMost)) return finish();
        const bool interrupted = g_differs.size() == 1 && g_differs[0] == "interrupted";
        if (interrupted) --g_tries;
        g_backNext = now + (interrupted ? 0.0 : g_tries < kBackTries ? 5.0 : 60.0);
        if (interrupted || g_tries <= kBackTries)
            for (const std::string& d : g_differs) util::log("fulltest: try %d: %s", g_tries, d.c_str());
        // Not all of it: said once, and the saves go on waiting (kHoldMost), so the last one is there to be loaded
        if (!interrupted && g_tries == kBackTries) {
            util::log("fulltest: not everything is back: tried again every minute, and the game's saves wait");
            util::toast("64-piece test: not everything could be put back. Load your last save");
        }
    }
    if (g_ours.empty()) {
        if (g_idleAt < 0 || jobs::busy()) g_idleAt = now;
        if (now - g_idleAt >= 0.5 && game::me() == g_kept.ped) metaped::look(game::me(), &g_ours, nullptr);
    }
    if (jobs::busy() || now < g_backNext || now - g_firstTick < 3.0) return;
    if (notNow(g_kept.lead)) return void(g_ready = -1);
    if (g_ready < 0) g_ready = now;
    if (now - g_ready < 1.5) return;
    ++g_tries;
    job([] { putBack(); g_jobDone = true; });
}

void drawHud() {
    if (g_at == At::Idle || ui::hidden() || ui::isOpen()) return;
    const std::string s = "64-PIECE TEST   " + status() + (g_at == At::Back && g_tries >= kBackTries && !g_back ? "" : "   |   don't press anything, don't save");
    const float w = float(util::utf8Len(s)) * 0.0125f * 0.56f / ui::winAspect() + ui::PX(24);
    ui::rect(0.5f - w * 0.5f, 0.915f, w, ui::PY(24), 0x0A0713B0);
    ui::rect(0.5f - w * 0.5f, 0.915f, w, ui::PY(2), ui::accent());
    ui::text(s, 0.5f, 0.915f + ui::PY(13), 0.0125f, 0xE9E4F5FF, 1);
}
}  // namespace fulltest
#endif
