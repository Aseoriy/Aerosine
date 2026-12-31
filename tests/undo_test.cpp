// Kerosene - what addons change in the game, and the way back (src/undo.cpp): the real undo.cpp against a stand-in game that
// does what ViceHook really does. First each rule by itself, then a long random run against a simple model: after every step
// the game must be what the model says, and at the end what it was at the start.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /W4 /WX /wd4324 /D_CRT_SECURE_NO_WARNINGS /Isrc /Isdk\vicehook\inc tests\undo_test.cpp
// (/wd4324: engine.h pads a struct on purpose)
#define NOMINMAX
#define VICEHOOK_BUILDING  // the native calls are made here, not imported
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <new>
#include <set>
#include <string>
#include <vector>

#include "../src/undo.cpp"
#include "../src/radio_songs.cpp"

using undo::Key;
using undo::Kind;
using undo::Owner;
using undo::Value;

// Every allocation is counted: a frame with nothing to look after makes none.
static size_t g_allocs = 0;
void* operator new(size_t n) {
    ++g_allocs;
    if (void* p = malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { free(p); }
void operator delete(void* p, size_t) noexcept { free(p); }

// ============================================================================================
//  The stand-in game
// ============================================================================================
constexpr int kCars = 40, kPeds = 4, kFields = 6, kGrip = 5, kTable = 64;
constexpr uint32_t kField0 = 0x1000;  // the fields are kField0 + 0..4, and VH_HANDLING_GRIP
constexpr float kUnlucky = 13.f;      // a value that's refused while g.unlucky
constexpr uint32_t kMissionMod = 0x3155104;  // its preset
constexpr int kMissionIndex = 63;
constexpr uint32_t kOwnFm = 0x0FF0FF0F;  // the station that the car is on by itself

struct Car {
    bool there = true;
    float stock[kFields - 1], now[kFields - 1], gripStock[4], grip[4];
    // What ViceHook keeps for the grip: which wheels there were and what they had, and what it writes again each frame
    int wheel[4] = {1, 2, 3, 4}, heldWheel[4] = {};
    bool held = false;
    float heldTo = 0, heldStock[4] = {};
    bool loose[4] = {};       // this wheel lost the grip that was set, by itself: until it's set again
    bool siren = false;       // traffic stops for it
    bool real = false, listed = false;  // its own siren is on, and the game's list has it for that
    bool wasReal = false;     // a frame ago: the game puts it on its list, or takes it off, when that changes
    void ownSiren(bool on) { real = listed = wasReal = on; }
    bool readable() const { for (float w : grip) if (!(w > 0 && w < 30)) return false; return true; }
    void remake(int w) { static int next = 100; wheel[w] = next++, grip[w] = gripStock[w], loose[w] = true; }
    void own() {  // a new car
        memcpy(now, stock, sizeof now), memcpy(grip, gripStock, sizeof grip);
        there = true, held = siren = false, ownSiren(false);
        for (bool& l : loose) l = false;
    }
};
struct Follow {
    Entity on;     // none: it's at a place
    Vector3 at{};  // where it was put last
};
struct Bone {
    bool on = false, turn = false, move = false;
    uint64_t ped = 0;
    int tag = 0;
    float t[3] = {}, m[6] = {};
};
struct RadioStation {
    uint32_t hash;
    int whose;  // 0 the game's, 1 another plugin's, 2 ours
    std::string name;
    std::wstring path;
    uint64_t icon;
};
// The game's own messages, as ViceHook makes them. Each type of box (7 a hint, 4 a tip, 11 a toast) counts its ids by itself.
struct Box {
    std::string title, text;
    double until;
};
struct Page {
    std::string title, text, buttons;
    uint32_t background = 0;
    bool up = true;
    int pressed = 0;
};
struct Prompt {
    uint32_t action;
    std::string text;
};
struct Game {
    Car car[kCars];
    std::string line, lineOurs;  // the objective line, and the words that a plugin put there last
    bool lineReads = true, statusNative = true;
    std::map<std::pair<int, int>, Box> boxes;  // type, id
    std::map<std::pair<int, int>, int> status; // of each ever made: 4 up, 6 after a clear
    int endStatus = 0;                         // and when it ended by itself: nobody knows what the game says then
    bool boxesWait = false;                    // the game shows them later: their time doesn't pass
    int nextBox[12] = {};
    std::map<uint32_t, Box> subtitles;
    uint32_t nextSubtitle = 0x80000001;        // as an int it's below 0
    std::map<int, Prompt> prompts;
    int nextPrompt = 21518;
    std::set<int> pressed;                     // prompts, in this frame
    std::map<int, Page> pages;
    int nextPage = 1;
    std::string refuses;                       // letters of messages it doesn't take: O P H S N A
    int shows = 0, looks = 0;                  // asked to show one; asked about one
    bool ped[kPeds] = {true, true, true, true};
    Bone bone[kTable];
    std::map<uint32_t, float> vars;
    std::vector<RadioStation> stations;
    // The car's radio plays the first wish of its list, a moment later. ViceHook writes its station into that one and keeps what
    // was there; it puts that back only in the same list, and the game makes a new one when you get out and in, with the wish
    // as it is then.
    uint32_t own = kOwnFm, wish = kOwnFm, plays = kOwnFm;
    int list = 1;
    double wishAt = 0;
    struct { bool on; int list; uint32_t was, to; } hold = {};
    bool radio = true;    // you're in a car with one
    bool footShows = false;  // on foot the station from before still reads
    bool vise = false;       // VISE's ViceHook.dll: a station that's removed keeps its place on the wheel, and no icon is taken
    std::vector<std::string> places;  // there: each station that was added, by name
    bool noIcons = false;    // ViceHook refuses them
    std::vector<uint32_t> tunes;  // what ViceHook was asked for
    std::map<int, int> markers;  // id -> how many times the game keeps it
    bool renumbers = false;      // ViceHook 0.39.0: a marker moved off its car or ped has another number in the game
    std::set<int> renumbered;
    std::map<int, Follow> follow;  // of each marker ever made
    std::map<int, bool> sounds;  // id -> still playing
    int nextId = 1, keepNext = 0;
    std::map<uint32_t, uint64_t> tiles;      // id -> icon, other plugins' too
    std::map<uint32_t, std::string> labels;
    // the script timecycle modifier
    uint32_t mod = 0;  // the one its index is of
    struct Soon { int frames; uint32_t mod; };
    std::vector<Soon> soon;  // put on or cleared, but the index doesn't say so yet, in this order
    int lagNext = 2, clearLag = 0;
    float strength = 1.f;
    float putAt = 1.f;       // the strength when a look was put on: the game takes the fade's speed from it
    float speed = 1.f;  // of the game's time: slow motion is below 1
    bool fades = false;      // a look's index comes when its fade is over, as in the game
    // what's asked of it
    bool fiber = true, unlucky = false, poseWay = false, poseAsked = false, loading = false, nativeThere = true, sirenNatives = true, blipNative = true;
    int sirenOns = 0, sirenOffs = 0, sirenAsks = 0, sirenSets = 0, handlingSets = 0;
    int gripReads = 0;  // of the calls
    int calls = 0, resets = 0, bad = 0, radioCalls = 0, puts = 0, clears = 0;  // bad: a call that must never be made
    int faultIn = 0;
    bool faultAfter = false;
    std::set<std::pair<uint64_t, uint32_t>> holds;  // a ped's body controls and bones that Body Shape has
    std::map<std::pair<int, uint32_t>, float> body;  // by ped and control: 1 to 6. The game's own is stockBody
    char broken = 0;  // this call faults each time (Faults, below)
};
static Game g;
static double g_time = 100;
static std::vector<std::string> g_logs;
static void (*g_unloadHandler)() = nullptr;
static std::set<int> g_off;  // vhx::Feature that this ViceHook hasn't got
static bool g_noCalls = false;
static int g_asked = 0;  // game::exists

// A call into ViceHook or the game faults, before or after it did what it does.
struct Faults {
    bool after = false;
    explicit Faults(char what = 0) {
        ++g.calls;
        always(what);
        if (g.faultIn && !--g.faultIn) {
            if (!g.faultAfter) RaiseException(0xE0000001, 0, 0, nullptr);
            after = true;
        }
    }
    static void always(char what) { if (what && g.broken == what) RaiseException(0xE0000002, 0, 0, nullptr); }
    template <class T> T operator()(T v) const { if (after) RaiseException(0xE0000001, 0, 0, nullptr); return v; }
};

static bool has(const std::string& s, char part) { return s.find(part) != std::string::npos; }
static uint32_t hashOf(const char* s) { return util::joaat(s); }
static int carOf(const Entity& e) { return e.b == 0xCA7 && e.a >= 1 && e.a <= kCars ? int(e.a) - 1 : -1; }
static int pedOf(const Entity& e) { return e.b == 0xBED && e.a >= 1 && e.a <= kPeds ? int(e.a) - 1 : -1; }
static Vehicle car(int i) { Vehicle v; v.a = uint64_t(i) + 1, v.b = 0xCA7; return v; }
static Ped ped(int i) { Ped p; p.a = uint64_t(i) + 1, p.b = 0xBED; return p; }

static int fieldOf(uint32_t field) { return field == VH_HANDLING_GRIP ? kGrip : field >= kField0 && field < kField0 + kGrip ? int(field - kField0) : -1; }
static BOOL fHandlingGet(Vehicle v, uint32_t field, float* out) {
    Faults f('w');
    const int c = carOf(v), i = fieldOf(field);
    g.gripReads += i == kGrip;
    if (c < 0 || !g.car[c].there) return ++g.bad, f(FALSE);
    if (i < 0 || (i == kGrip && !g.car[c].readable())) return f(FALSE);
    *out = i == kGrip ? g.car[c].grip[0] : g.car[c].now[i];
    return f(TRUE);
}
static BOOL fHandlingSet(Vehicle v, uint32_t field, float value) {
    Faults f;
    ++g.handlingSets;
    const int c = carOf(v), i = fieldOf(field);
    if (c < 0 || !g.car[c].there) return ++g.bad, f(FALSE);
    Car& x = g.car[c];
    if (i < 0 || (i == kGrip && !x.readable())) return ++g.bad, f(FALSE);  // a line in ViceHook's log each time
    if (!(value > 0) || (value == kUnlucky && g.unlucky)) return f(FALSE);
    if (i != kGrip) return x.now[i] = value, f(TRUE);
    if (!x.held) memcpy(x.heldWheel, x.wheel, sizeof x.wheel), memcpy(x.heldStock, x.grip, sizeof x.grip);
    x.held = true, x.heldTo = value;
    for (int w = 0; w < 4; ++w) x.grip[w] = value, x.loose[w] = false;
    return f(TRUE);
}
static void fHandlingReset(Vehicle v) {
    Faults f('h');
    ++g.resets;
    const int c = carOf(v);
    if (c < 0 || !g.car[c].there) { ++g.bad; return; }  // a null car would reset them all
    Car& x = g.car[c];
    memcpy(x.now, x.stock, sizeof x.now);
    if (x.held && x.readable())
        for (int w = 0; w < 4; ++w) if (x.wheel[w] == x.heldWheel[w]) x.grip[w] = x.heldStock[w];  // only the wheels it had
    x.held = false;
    f(0);
}
// ViceHook's own work each frame: handlingTick
static void handlingFrame() {
    for (Car& x : g.car) {
        if (!x.held) continue;
        if (!x.there || !x.readable()) { x.held = false; continue; }  // forgotten, the wheels as they are
        for (int w = 0; w < 4; ++w) x.grip[w] = x.heldTo, x.loose[w] = false;
    }
}
static BOOL fSiren(Vehicle v, BOOL on) {
    Faults f('q');
    ++(on ? g.sirenOns : g.sirenOffs);
    const int c = carOf(v);
    if (c < 0 || !g.car[c].there) return ++g.bad, f(FALSE);
    if (on && c == 3 && g.unlucky && !g.car[c].real) return f(FALSE);
    if (on && g.car[c].siren) ++g.bad;  // the game's list may have it twice then
    g.car[c].siren = on != FALSE;
    if (!on) g.car[c].listed = false;  // its own siren's place too
    return f(TRUE);
}
static Bone* boneAt(const Ped& p, int tag, bool make) {
    Bone* free = nullptr;
    for (Bone& b : g.bone) {
        if (b.on && b.ped == p.a && b.tag == tag) return &b;
        if (!b.on && !free) free = &b;
    }
    if (!make || !free) return nullptr;
    *free = Bone{};
    free->on = true, free->ped = p.a, free->tag = tag;
    return free;
}
static bool boneOk(const Ped& p, int tag) {
    if (!g.poseAsked) ++g.bad;  // Body Shape's hook must be first
    const int i = pedOf(p);
    if (i < 0 || !g.ped[i]) return ++g.bad, false;
    return tag > 0 && tag < 900;
}
static BOOL fTurnSet(Ped p, int tag, float x, float y, float z) {
    Faults f;
    if (!boneOk(p, tag) || (x == kUnlucky && g.unlucky)) return f(FALSE);
    Bone* b = boneAt(p, tag, true);
    if (!b) return f(FALSE);
    b->turn = true, b->t[0] = x, b->t[1] = y, b->t[2] = z;
    return f(TRUE);
}
static BOOL fMoveSet(Ped p, int tag, float x, float y, float z, float sx, float sy, float sz) {
    Faults f;
    const float v[6] = {x, y, z, sx, sy, sz};
    for (int i = 0; i < 3; ++i) if (std::fabs(v[i]) > 1.f || v[3 + i] < 0.1f || v[3 + i] > 4.f) return f(FALSE);
    if (!boneOk(p, tag)) return f(FALSE);
    Bone* b = boneAt(p, tag, true);
    if (!b) return f(FALSE);
    b->move = true;
    memcpy(b->m, v, sizeof v);
    return f(TRUE);
}
static void boneDrop(Ped p, int tag, bool turn) {
    Faults f(turn ? 't' : 'm');
    if (!tag) ++g.bad;  // every bone of the ped's
    for (Bone& b : g.bone) {
        if (!b.on || b.ped != p.a || (tag && b.tag != tag)) continue;
        (turn ? b.turn : b.move) = false;
        b.on = b.turn || b.move;
    }
    f(0);
}
static void fTurnClear(Ped p, int tag) { boneDrop(p, tag, true); }
static void fMoveClear(Ped p, int tag) { boneDrop(p, tag, false); }
static BOOL fVarSet(uint32_t v, float value) {
    Faults f;
    if (v == hashOf("no_such_var") || (value == kUnlucky && g.unlucky)) return f(FALSE);
    g.vars[v] = value;
    return f(TRUE);
}
static void fVarClear(uint32_t v) {
    Faults f('v');
    if (!v) ++g.bad, g.vars.clear();
    g.vars.erase(v);
    f(0);
}
static int markerMade(Entity on, Vector3 at, uint32_t style) {
    Faults f;
    if (style == 666) return f(0);
    g.markers[g.nextId] = g.keepNext, g.follow[g.nextId] = {on, at};
    g.keepNext = 0;
    return f(g.nextId++);
}
static int fMarkerAdd(Vector3 at, uint32_t style) { return markerMade(Entity{}, at, style); }
static int fMarkerOn(Entity e, uint32_t style) {
    const int c = carOf(e), p = pedOf(e);
    if (!(c >= 0 && g.car[c].there) && !(p >= 0 && g.ped[p])) return 0;
    return markerMade(e, Vector3{}, style);
}
static BOOL fMarkerMove(int id, Vector3 at) {
    Faults f;
    if (!std::isfinite(at.x) || !std::isfinite(at.y) || !std::isfinite(at.z)) ++g.bad;
    if (!g.markers.count(id)) return f(FALSE);
    if (g.renumbers && g.follow[id].on.valid()) g.renumbered.insert(id);  // ViceHook 0.39.0
    g.follow[id].on = Entity{};  // before it can refuse
    if (at.x == 666) return f(FALSE);
    g.follow[id].at = at;
    return f(TRUE);
}
static BOOL fMarkerRemove(int id) {
    Faults f('k');
    auto it = g.markers.find(id);
    if (it == g.markers.end()) return f(FALSE);
    if (it->second > 0) return --it->second, f(FALSE);
    g.markers.erase(it);
    return f(TRUE);
}
static std::string vfmt2(const char* f, double v) { char b[64]; snprintf(b, sizeof b, f, v); return b; }
namespace game { bool exists(const Entity& e); }
static int fPlayAt(const wchar_t* path, Vector3, float range, float, BOOL) {
    Faults f;
    if (!wcscmp(path, L"none") || !(range > 0)) return f(0);
    g.sounds[g.nextId] = true;
    return f(g.nextId++);
}
static std::string g_heard;  // what the sounds were told, in order
static int fPlay(const wchar_t* path, float volume, BOOL) {
    Faults f;
    if (!wcscmp(path, L"none")) return f(0);
    g_heard += vfmt2("play %g ", volume), g.sounds[g.nextId] = true;
    return f(g.nextId++);
}
static BOOL fMove(int id, Vector3 at) { Faults f; if (!g.sounds.count(id)) return f(FALSE); g_heard += vfmt2("to %g ", at.x); return f(TRUE); }
static BOOL fVolume(int id, float volume) { Faults f; if (!g.sounds.count(id)) return f(FALSE); g_heard += vfmt2("volume %g ", volume); return f(TRUE); }
static std::map<uint64_t, std::string> g_owners;  // by the car's or ped's number
static uint64_t ownerKey(const Entity& e) { return e.a * 0x10000 + e.b; }
static BOOL fOwnerSet(Entity e, const char* who) {
    Faults f;
    if (!game::exists(e) || (who && (!*who || strlen(who) > 64))) return ++g.bad, f(FALSE);
    if (who) g_owners[ownerKey(e)] = who; else g_owners.erase(ownerKey(e));
    return f(TRUE);
}
static int fOwnerGet(Entity e, char* out, int cap) {
    const auto it = g_owners.find(ownerKey(e));
    snprintf(out, size_t(cap), "%s", it == g_owners.end() ? "" : it->second.c_str());
    return int(strlen(out));
}
static BOOL fStop(int id) { Faults f('s'); return f(g.sounds.erase(id) ? TRUE : FALSE); }
static int fPlaying(int id) { Faults::always('p'); auto it = g.sounds.find(id); return it == g.sounds.end() ? -1 : it->second ? 1 : 0; }

static RadioStation* stationAt(uint32_t hash) {
    for (RadioStation& s : g.stations) if (s.hash == hash) return &s;
    return nullptr;
}
static void wish(uint32_t to) { if (g.wish != to) g.wish = to, g.wishAt = g_time; }
static void untune() {
    if (g.hold.on && g.hold.list == g.list && g.wish == g.hold.to) wish(g.hold.was);
    g.hold = {};
}
static uint32_t onAir() { return g.wish == g.own ? 0 : g.wish; }  // by our doing. 0: the car's own
static void outAndIn() { ++g.list; }
static void otherCar(uint32_t own) { ++g.list, g.own = own, wish(own); }
static void playerPicks(uint32_t to) { g.own = to, wish(to); }
static double g_stationTakes = 0;  // seconds the game stands still for it
static uint32_t fStationAdd(const char* id, const char* name, const wchar_t* folder) {
    Faults f;
    g_time += g_stationTakes;
    ++g.radioCalls;
    if (!g.fiber) return f(0u);
    const uint32_t hash = hashOf(id);
    if (stationAt(hash) || (g.unlucky && !strcmp(name, "Unlucky"))) return f(0u);
    g.stations.push_back({hash, 2, name, folder, 5});  // 5: Symphony FM's icon
    if (g.vise) g.places.push_back(name);
    return f(hash);
}
static BOOL fStationRemove(uint32_t hash) {
    Faults f('r');
    ++g.radioCalls;
    RadioStation* s = stationAt(hash);
    if (!g.fiber || !s || s->whose != 2) return f(FALSE);
    if (g.hold.on && g.hold.to == hash) untune();
    g.stations.erase(g.stations.begin() + (s - g.stations.data()));
    return f(TRUE);
}
static BOOL fStationIcon(uint32_t hash, uint64_t icon) {
    Faults f;
    ++g.radioCalls;
    if (!icon) ++g.bad;
    RadioStation* s = stationAt(hash);
    if (!g.fiber || !s || s->whose != 2) return f(FALSE);
    if (g.vise || g.noIcons) return f(FALSE);
    s->icon = icon;
    return f(TRUE);
}
static BOOL fTune(uint32_t hash) {
    Faults f('u');
    ++g.radioCalls;
    if (!g.fiber) return f(FALSE);
    g.tunes.push_back(hash);
    untune();  // before it can refuse
    if (!hash) return f(TRUE);
    if (!stationAt(hash) || !g.radio) return f(FALSE);
    g.hold = {true, g.list, g.wish, hash};
    wish(hash);
    return f(TRUE);
}
static uint32_t fNow() { Faults::always('n'); return g.radio || g.footShows ? g.plays : 0; }
static BOOL fTileAdd(uint32_t id, uint64_t icon) {
    Faults f;
    if (!id || !icon) ++g.bad;
    if (icon == 666 || (!g.tiles.count(id) && g.tiles.size() >= 14)) return f(FALSE);
    g.tiles[id] = icon;
    return f(TRUE);
}
static BOOL fTileRemove(uint32_t id) { Faults f; return f(g.tiles.erase(id) ? TRUE : FALSE); }
static int fTileShown(uint32_t id) { return g.tiles.count(id) ? 0 : -1; }
static BOOL fLabelSet(uint32_t hash, const char* text) {
    Faults f;
    if (!hash || strlen(text) > 511) ++g.bad;
    if (!strcmp(text, "refused") || (!g.labels.count(hash) && g.labels.size() >= 256)) return f(FALSE);
    g.labels[hash] = text;
    return f(TRUE);
}
static void fLabelClear(uint32_t hash) { Faults f; g.labels.erase(hash); f(0); }

// ---- the game's own messages. What ViceHook would refuse with a line in its log is a call that must never be made.
static bool textFits(const char* t, size_t most, bool lines = false) {
    const size_t n = t ? strlen(t) : 0;
    for (size_t i = 0; i < n; ++i) if (uint8_t(t[i]) < 0x20 && !(lines && t[i] == '\n')) return false;
    return n > 0 && n <= most;
}
// One that gives an id faults before it does anything: ViceHook catches what happens later.
static bool refusedShow(char what, bool good) {
    { Faults f; f(0); }
    ++g.shows, g.bad += !good;
    return !good || has(g.refuses, what);
}
static BOOL fObjective(const char* t, int ms) {
    Faults f;
    ++g.shows;
    if (!textFits(t, 255) || ms || (!g.line.empty() && g.line != g.lineOurs)) return ++g.bad, f(FALSE);
    if (has(g.refuses, 'O')) return f(FALSE);
    g.line = g.lineOurs = t;
    return f(TRUE);
}
static BOOL fObjectiveClear() {
    Faults f('O');
    if (g.line.empty() || g.line != g.lineOurs) return f(FALSE);
    g.line.clear(), g.lineOurs.clear();
    return f(TRUE);
}
static int fObjectiveGet(char* out, int cap) {
    Faults::always('o');
    ++g.looks;
    if (!g.lineReads) return -1;
    snprintf(out, size_t(cap), "%s", g.line.c_str());
    return int(g.line.size());
}
static int boxMade(int type, const char* title, const char* t, float seconds, char what) {
    if (refusedShow(what, textFits(t, 255) && (!title || textFits(title, 255)) && seconds > 0 && seconds <= 60)) return 0;
    const int id = ++g.nextBox[type];
    g.boxes[{type, id}] = {title ? title : "", t, g_time + seconds}, g.status[{type, id}] = 4;
    return id;
}
static void boxGone(int type, int id, char what) {
    Faults f(what);
    if (g.boxes.erase({type, id})) g.status[{type, id}] = 6;
    f(0);
}
static int fHint(const char* title, const char* t, float seconds) { return boxMade(7, title, t, seconds, 'H'); }
static void fHintClear(int id) { boxGone(7, id, 'H'); }
static int fNotice(int look, const char* t, float seconds) {
    if (look != VH_NOTICE_TIP && look != VH_NOTICE_TOAST) return ++g.bad, 0;
    return boxMade(look, nullptr, t, seconds, look == VH_NOTICE_TOAST ? 'T' : 'N');
}
static void fNoticeClear(int look, int id) { boxGone(look, id, 'N'); }
static uint32_t fSubtitle(const char* t, int ms) {
    if (refusedShow('S', textFits(t, 511) && ms >= 1 && ms <= 30000)) return 0;
    g.subtitles[g.nextSubtitle] = {"", t, g_time + ms / 1000.0};
    return g.nextSubtitle++;
}
static BOOL fSubtitleClear(uint32_t id) { Faults f('S'); return f(g.subtitles.erase(id) ? TRUE : FALSE); }
static int fPromptFor(const char* t, uint32_t action) {
    if (refusedShow('P', textFits(t, 255) && action)) return 0;
    g.prompts[g.nextPrompt] = {action, t};
    return g.nextPrompt++;
}
static BOOL fPromptShown(int h) { Faults::always('d'); return ++g.looks, g.prompts.count(h) ? TRUE : FALSE; }
static BOOL fPromptPressed(int h) { return ++g.looks, g.prompts.count(h) && g.pressed.count(h) ? TRUE : FALSE; }
static void fPromptDelete(int h) { Faults f('P'); g.prompts.erase(h); f(0); }
// The game's function that opens a page, and ViceHook's hook in front of it
using PageFn = uint64_t (*)(void*, uint32_t, const char*, const void*, uint8_t, uint32_t);
static int g_pagePlaces = 1, g_pageHooks = 0;  // how often the pattern is there
static bool g_hookRefused = false;
static PageFn g_pageDetour = nullptr;
static uint64_t gamePage(void*, uint32_t, const char*, const void*, uint8_t, uint32_t background) { return background + 1ull; }
// The game's radio, for the songs that Kerosene plays itself. radio_songs_test tries those alone
static bool g_radioFound = false;
static uint8_t g_radioIs[0x480];
static struct { uint8_t bytes[16]; uint8_t* manager; } g_radioCode = {{0x48, 0x8B, 0x05, 9}, g_radioIs};
static uint8_t* gameRadio(uint8_t*) { return g_radioIs; }
static void* fPatternFind(const char* bytes, int* count) {
    if (bytes[0] != '4' || bytes[1] != '1') return (*count = g_radioFound) == 0 ? nullptr : bytes[0] == '4' ? static_cast<void*>(&g_radioCode) : reinterpret_cast<void*>(&gameRadio);
    return *count = g_pagePlaces, g_pagePlaces ? reinterpret_cast<void*>(&gamePage) : nullptr;
}
static int fHookInstall(HMODULE module, void* target, void* detour, void** original, const void*, int) {
    if (g_hookRefused || !module || target != reinterpret_cast<void*>(&gamePage)) return 0;
    *original = target, g_pageDetour = reinterpret_cast<PageFn>(detour);
    return ++g_pageHooks;
}
static uint32_t pageWith(uint32_t background) { return uint32_t((g_pageDetour ? g_pageDetour : gamePage)(nullptr, 1, "", nullptr, 0, background) - 1); }
static int fAlertOpen(const char* title, const char* t, const char* buttons) {
    if (refusedShow('A', textFits(title, 127) && textFits(t, 4095, true) && (!buttons || textFits(buttons, 255, true)) && g.pages.size() < 8)) return 0;
    Page& p = g.pages[g.nextPage];
    p.title = title, p.text = t, p.buttons = buttons ? buttons : "Back", p.background = pageWith(0);
    return g.nextPage++;
}
static int fAlertPoll(int id) {
    ++g.looks;
    const auto at = g.pages.find(id);
    if (at == g.pages.end()) return -1;
    const int slot = at->second.pressed;
    at->second.pressed = 0;
    return slot;
}
static int fAlertState(int id) {
    Faults::always('y');
    ++g.looks;
    const auto at = g.pages.find(id);
    return at == g.pages.end() ? -1 : (at->second.up ? 1 : 0) | (at->second.pressed ? 2 : 0);
}
static BOOL fAlertClose(int id) { Faults f('A'); return f(g.pages.erase(id) ? TRUE : FALSE); }
// The game's own work each frame
static void messageFrame() {
    g.pressed.clear();
    for (auto it = g.boxes.begin(); it != g.boxes.end();) {
        if (g.boxesWait || g_time < it->second.until) { ++it; continue; }
        g.status[it->first] = g.endStatus, it = g.boxes.erase(it);
    }
    for (auto it = g.subtitles.begin(); it != g.subtitles.end();) it = g_time < it->second.until ? std::next(it) : g.subtitles.erase(it);
}
static void press(int page, int slot) { g.pages.at(page).up = false, g.pages.at(page).pressed = slot; }  // a press closes it

// ---- the natives
constexpr uint64_t kInVehicle = 0xE2DA35F466854298ull;  // IS_PED_IN_ANY_VEHICLE
static uint64_t g_native, g_args[8], g_ret[4];
static int g_argc;
static int indexOf(uint32_t mod) {
    static const std::map<uint32_t, int> kMods = {{hashOf("night"), 747}, {hashOf("drunk"), 12}, {hashOf("rain"), 3282}, {hashOf("hail"), 3290}, {kMissionMod, kMissionIndex}};
    const auto it = kMods.find(mod);
    return it == kMods.end() ? -1 : it->second;
}
void nativeInit(uint64_t id) { g_native = id, g_argc = 0; }
void nativePush64(uint64_t v) { g_args[g_argc++ & 7] = v; }
static void soon(uint32_t mod, int lag) {
    if (lag <= 0) { g.mod = mod, g.soon.clear(); return; }
    g.soon.push_back({g.soon.empty() ? lag : std::max(lag, g.soon.back().frames), mod});
}
uint32_t getHookVersion() { return g.renumbers ? 0x002700 : 0x002601; }
uint64_t* nativeCall() {
    if (g_native == 0xBF7F4C4E327D05E8ull) {  // DOES_BLIP_EXIST: like game::exists it isn't counted
        Faults::always('b');
        if (!g.blipNative) ++g.bad;
        g_ret[0] = g.markers.count(int(g_args[0])) != 0 && !g.renumbered.count(int(g_args[0]));
        return g_ret;
    }
    if (g_native == 0x333B03B7D4BE2E66ull) {  // _GET_MESSAGE_REQUEST_STATUS
        Faults::always('j');
        ++g.looks, g.bad += !g.statusNative;
        const auto at = g.status.find({int(g_args[0]), int(g_args[1])});
        return g_ret[0] = at == g.status.end() ? 0u : uint32_t(at->second), g_ret;
    }
    if (g_native == kInVehicle) {
        Faults::always('a');
        return g_ret[0] = g.radio, g_ret;
    }
    Faults f(g_native == 0x3AB3C0C80248B363ull ? 'g' : g_native == 0x29CB6E04F1C0B50Dull ? 'c' : g_native == 0x6C1D4C2C58FAC6BDull ? 'i' : 0);
    memset(g_ret, 0, sizeof g_ret);
    float a0 = 0;
    memcpy(&a0, &g_args[0], 4);
    if (g_native == 0x0B7E27F3006D85F6ull) {  // SET_TRANSITION_TIMECYCLE_MODIFIER: a name it hasn't got does nothing
        ++g.puts;
        const uint32_t hash = uint32_t(g_args[0]);
        if (!g.nativeThere) ++g.bad;
        float seconds = 0;
        memcpy(&seconds, &g_args[1], 4);
        g.putAt = g.strength;
        const bool counts = g.fades && seconds > 0;
        if (indexOf(hash) >= 0) soon(hash, !counts ? std::max(1, g.lagNext) : g.speed > 0 ? int(seconds / (0.016f * g.speed)) + 1 : 1000000);
    } else if (g_native == 0xEB31C3C7A18DFDD6ull) {  // GET_FRAME_TIME
        const float dt = 0.016f * g.speed;
        memcpy(g_ret, &dt, 4);
    } else if (g_native == 0x3AB3C0C80248B363ull) {
        g.strength = a0;
    } else if (g_native == 0x29CB6E04F1C0B50Dull) {
        ++g.clears;
        soon(0, g.clearLag);
    } else if (g_native == 0x6C1D4C2C58FAC6BDull) {
        const int64_t i = g.mod ? indexOf(g.mod) : -1;
        memcpy(g_ret, &i, 8);
    } else if (g_native == 0x2BD8340A7E0612F6ull || g_native == 0x1B9107B9A2DDFF65ull) {  // IS_VEHICLE_SIREN_ON, SET_VEHICLE_SIREN
        Entity e;
        e.a = g_args[0], e.b = g_args[1];
        const int c = carOf(e);
        if (c < 0 || !g.car[c].there || !g.sirenNatives) ++g.bad;
        else if (g_native == 0x2BD8340A7E0612F6ull) ++g.sirenAsks, g_ret[0] = g.car[c].real;
        else ++g.sirenSets, g.car[c].real = g_args[2] != 0;  // the list hears of it at the end of the frame
    } else {
        ++g.bad;
    }
    f(0);
    return g_ret;
}
static uint32_t shown() { return g.soon.empty() ? g.mod : g.soon.back().mod; }
static void mission(bool on) { g.mod = on ? kMissionMod : 0, g.soon.clear(); }

// ---- what undo.cpp asks of Kerosene
static std::string vfmt(const char* f, va_list a) { char b[8192]; vsnprintf(b, sizeof b, f, a); return b; }
namespace util {
void log(const char* f, ...) { va_list a; va_start(a, f); g_logs.push_back(vfmt(f, a)); va_end(a); }
double now() { return g_time; }
std::string toUtf8(const std::wstring& w) { return std::string(w.size(), '?'); }  // only for the log
uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) h += uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}
std::wstring dataDir() { return L""; }
std::vector<std::string> readLines(const std::wstring&) { return {}; }
bool writeFile(const std::wstring&, const std::string&) { return true; }
bool onPluginUnload(void (*handler)()) { return g_unloadHandler = handler, true; }
std::string fmt(const char* f, ...) { va_list a; va_start(a, f); std::string s = vfmt(f, a); va_end(a); return s; }
}  // namespace util
static std::vector<std::function<void()>> g_posts, g_wheelPosts;  // the wheel's run by themselves, after a frame
namespace jobs { bool post(const char* what, std::function<void()> fn) { (strstr(what, "the wheel") ? g_wheelPosts : g_posts).push_back(std::move(fn)); return true; } }
namespace game { uint64_t modelOf(const Entity&) { return 0; } }
#include "stand_in_clothes.inl"
static float g_carsAt = 0;
namespace game {
Ped me() { Ped p; p.a = 1, p.b = 0x3E; return p; }
bool exists(const Entity& e) {
    ++g_asked;
    Faults::always('e');
    if (g.loading) return false;
    if (e.b == 0x3E) return true;
    const int c = carOf(e), p = pedOf(e); return (c >= 0 && g.car[c].there) || (p >= 0 && g.ped[p]);
}
Vector3 coords(const Entity& e) { Vector3 v{}; v.x = float(e.a) + g_carsAt; return v; }
bool nativeOk(uint64_t id) {
    return id == 0x333B03B7D4BE2E66ull ? g.statusNative : id == 0xBF7F4C4E327D05E8ull ? g.blipNative : id == 0x2BD8340A7E0612F6ull || id == 0x1B9107B9A2DDFF65ull ? g.sirenNatives : g.nativeThere;
}
}  // namespace game
static bool valueCar(const Entity& e) { return carOf(e) >= 0 && g.car[carOf(e)].there; }
static bool valuePed(const Entity& e) { return !g.loading && (e.b == 0x3E || (pedOf(e) >= 0 && g.ped[pedOf(e)])); }
static bool g_valueFault = false;  // this one faults at its end
static void valueCall(bool set) { g_valueFault = Faults(set ? 'V' : 'l').after; }
static void valueDone() { if (g_valueFault) g_valueFault = false, RaiseException(0xE0000001, 0, 0, nullptr); }
#include "stand_in_values.inl"
static void gunCall(char c) { g_valueFault = Faults(c).after; }
static void gunDone() { valueDone(); }
static bool gunJob() { return closet::w.job; }
static bool gunPed(const Entity& e) { return valuePed(e); }
static Entity gunMe() { Entity e; e.a = 1, e.b = 0x3E; return e; }
#include "stand_in_weapons.inl"
constexpr int kBodyControls = 6;  // by ped and control, 1 to 6: 1 is more and 2 less of one part, 3 and 4 too; 5 and 6 are parts with one
static float stockBody(int ped, uint32_t id) { return 0.1f * float(ped + 1) + 0.01f * float(id); }
static float& bodyAt(int p, uint32_t id) { return g.body.emplace(std::pair<int, uint32_t>{p, id}, stockBody(p, id)).first->second; }
static bool g_unread = false, g_unset = false;  // ViceHook can't read a body now, or set one
static int g_bodyAsked = 0;                     // for a body, or to set one
static int fBody(Ped p, VhBodyControl* out, int cap) {
    const Faults f('b');
    const int i = pedOf(p);
    if (i < 0 || !g.ped[i]) return ++g.bad, -1;
    if (++g_bodyAsked, g_unread) return -1;
    for (int k = 0; k < kBodyControls && k < cap; ++k) out[k] = {uint32_t(k + 1), bodyAt(i, uint32_t(k + 1))};
    return f(kBodyControls);
}
static BOOL fBodySet(Ped p, uint32_t id, float v) {
    const Faults f('B');
    const int i = pedOf(p);
    if (i < 0 || !g.ped[i] || !id || id > kBodyControls) return ++g.bad, FALSE;
    if (g.holds.count({p.a, id}) || (id < 5 && id % 2 == 0 && g.holds.count({p.a, id - 1}))) g.bad += v != stockBody(i, id);  // Body Shape has it: at most the character's own goes back
    if (++g_bodyAsked, v == 3 || g_unset) return FALSE;  // the game doesn't keep this one
    bodyAt(i, id) = v;
    return f(TRUE);
}
namespace bodyshape {
bool poseHookFirst() { return g.poseAsked = !g.poseWay; }
bool holdsControl(Ped p, uint32_t id) { return g.holds.count({p.a, id}) != 0; }
bool holdsBone(Ped p, int tag) { return g.holds.count({p.a, uint32_t(tag)}) != 0; }
}
static std::set<uint64_t> g_leftAlone;  // peds in the look of someone who is never changed (0.15.5, #494)
namespace wearlook { bool leftAlone(const Ped& p) { return g_leftAlone.count(p.a) != 0; } }
void* getGameBase() { return nullptr; }
namespace vhx {
const Calls& calls() {
    static const Calls all = [] {
        Calls c;
        standInClothes(c);
        c.vehicleHandlingSet = fHandlingSet, c.vehicleHandlingGet = fHandlingGet, c.vehicleHandlingReset = fHandlingReset;
        c.pedBoneRotationSet = fTurnSet, c.pedBoneRotationClear = fTurnClear;
        c.pedBoneTransformSet = fMoveSet, c.pedBoneTransformClear = fMoveClear;
        c.timecycleVarSet = fVarSet, c.timecycleVarClear = fVarClear;
        c.mapMarkerAdd = fMarkerAdd, c.mapMarkerAddForEntity = fMarkerOn, c.mapMarkerRemove = fMarkerRemove;
        c.mapMarkerMove = fMarkerMove, c.vehicleSirenTraffic = fSiren;
        c.audioPlay = fPlay, c.audioMove = fMove, c.audioVolume = fVolume, c.entityOwnerSet = fOwnerSet, c.entityOwnerGet = fOwnerGet;
        c.audioPlayAt = fPlayAt, c.audioStop = fStop, c.audioPlaying = fPlaying;
        c.radioStationAdd = fStationAdd, c.radioStationRemove = fStationRemove, c.radioStationIcon = fStationIcon;
        c.radioStationTune = fTune, c.radioStationNow = fNow;
        c.phoneAppAdd = fTileAdd, c.phoneAppRemove = fTileRemove, c.phoneAppShown = fTileShown;
        c.textLabelSet = fLabelSet, c.textLabelClear = fLabelClear;
        c.hudObjective = fObjective, c.hudObjectiveClear = fObjectiveClear, c.hudObjectiveGet = fObjectiveGet;
        c.hudHint = fHint, c.hudHintClear = fHintClear, c.hudNotice = fNotice, c.hudNoticeClear = fNoticeClear;
        c.hudSubtitle = fSubtitle, c.hudSubtitleClear = fSubtitleClear;
        c.hudPromptFor = fPromptFor, c.hudPromptShown = fPromptShown, c.hudPromptPressed = fPromptPressed, c.hudPromptDelete = fPromptDelete;
        c.alertOpen = fAlertOpen, c.alertPoll = fAlertPoll, c.alertState = fAlertState, c.alertClose = fAlertClose;
        c.patternFind = fPatternFind, c.hookInstall = fHookInstall;
        standInValues(c), standInWeapons(c);
        c.pedBody = fBody, c.pedBodySet = fBodySet;
        return c;
    }();
    static const Calls none;
    return g_noCalls ? none : all;
}
bool viseBridge() { return g.vise; }
State state(Feature f) { return g_noCalls || g_off.count(int(f)) ? State::OldViceHook : State::Ready; }
}  // namespace vhx

// ============================================================================================
//  Helpers
// ============================================================================================
static int g_pass = 0, g_fail = 0;
static void check(bool ok, const std::string& what, const std::string& is = "") { ok ? ++g_pass : ++g_fail; if (!ok) printf("FAIL  %s%s%s\n", what.c_str(), is.empty() ? "" : ": ", is.c_str()); }
static bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
static int logged(const std::string& part) { int n = 0; for (const std::string& l : g_logs) n += has(l, part); return n; }

static bool guardedCall(void (*f)(void*), void* p) {
    __try { f(p); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
template <class F> static bool survives(F f) { return guardedCall([](void* p) { (*static_cast<F*>(p))(); }, &f); }

static bool marked(const char* name = "KEROSENE_RADIO_TUNED") { char v[8]; return GetEnvironmentVariableA(name, v, sizeof v) != 0; }
static const char* const kStrong = "KEROSENE_PRESET_STRENGTH";

static void newCloset();
static void newKerosene() {  // a fresh undo.cpp, as after an Insert reload; the game stays
    newCloset();
    using namespace undo;
    g_list.clear(), g_todo.clear(), g_kept.clear(), g_stations.clear(), g_closed.clear(), g_known.clear(), g_grips.clear(), g_sirens.clear();
    g_parts.clear(), g_boneWaits.clear(), g_noBody.clear();
    g_tags.clear(), g_missing.clear(), g_following = false, g_loud = 1;
    g_places.clear(), g_noIcon.clear();
    g_radio = Radio{}, g_sirenNext = 0, g_line = undo::Line{}, g_buttons.clear();
    for (bool& said : g_saidKind) said = false;
    g_pageTried = false, g_pageOpen = nullptr, g_opensPage = 0, g_pageDetour = nullptr;  // ViceHook takes the hook away
    g_live.clear(), g_liveAt = 0;
    g_wheel.clear(), g_wheelJob = g_wheelAway = g_tuned = false, g_wheelLead = -2, g_wheelNext = g_lentNext = 0, g_lentGuns.clear(), g_tunedOwn.clear();
    g_slot = Slot{}, g_gone = Gone{}, g_saidFault.clear(), g_untune = 0, g_down = g_poseFirst = g_busy = g_strength = false, g_next = 0;
    for (int p = 0; p < kPools; ++p) setShare(Pool(p), kMost[p]), g_look[p] = 0;
}
static void fresh() {
    newKerosene();
    g = Game{}, g_values = GameValues{}, g_guns = GunGame{};
    closet::w = closet::World{}, g_posts.clear(), g_wheelPosts.clear();
    g_owners.clear(), g_heard.clear(), g_carsAt = 0;
    for (int c = 0; c < kCars; ++c) {
        for (int i = 0; i < kFields - 1; ++i) g.car[c].stock[i] = g.car[c].now[i] = 100.f * float(c + 1) + float(i);
        for (int w = 0; w < 4; ++w) g.car[c].gripStock[w] = g.car[c].grip[w] = 2.f + float(c) + 0.1f * float(w);  // each wheel its own
    }
    g.stations = {{hashOf("radio_symphony_fm"), 0, "Symphony FM", L"", 5}, {hashOf("radio_wave"), 0, "Wave", L"", 6}, {hashOf("theirs"), 1, "Theirs", L"t", 7}, {kOwnFm, 0, "Own", L"", 8}};
    g_logs.clear(), g_off.clear(), g_noCalls = false, g_unloadHandler = nullptr;
    SetEnvironmentVariableA("KEROSENE_RADIO_TUNED", nullptr), SetEnvironmentVariableA(kStrong, nullptr), SetEnvironmentVariableA("KEROSENE_CLOTHES", nullptr), SetEnvironmentVariableA("KEROSENE_BODIES", nullptr);
    g_unread = g_unset = false;
}
static void frame(double dt = 0.016) {
    for (Game::Soon& s : g.soon) --s.frames;
    while (!g.soon.empty() && g.soon.front().frames <= 0) g.mod = g.soon.front().mod, g.soon.erase(g.soon.begin());
    g_time += dt;
    handlingFrame(), messageFrame();
    for (Car& c : g.car) if (c.real != c.wasReal) c.listed = c.wasReal = c.real;
    if (g.wish != g.plays && g_time - g.wishAt >= 0.1) g.plays = g.wish;
    undo::tick(g_time);
    const auto now = std::exchange(g_wheelPosts, {});
    const bool was = std::exchange(closet::w.job, !now.empty() || closet::w.job);
    for (const auto& f : now) survives([&] { f(); });  // as jobs.cpp guards one
    closet::w.job = was;
}
static void frames(int n, double dt = 0.016) { while (n-- > 0) frame(dt); }
void scriptWait(DWORD ms) { if (!closet::w.job) ++g.bad; frame(ms / 1000.); }  // only a job may

// The game as text, without what the test itself counts. Two that are the same are the same game.
static std::string gameNow(bool strength = true) {
    std::string s;
    auto add = [&s](const char* f, ...) { va_list a; va_start(a, f); s += vfmt(f, a); va_end(a); };
    for (const Car& c : g.car) {
        add("car %d", c.there);
        for (float v : c.now) add(" %g", v);
        for (float v : c.grip) add(" %g", v);
        if (c.siren) add(" siren");
        if (c.real || c.listed) add(" its own siren %d %d", c.real, c.listed);
    }
    for (const Bone& b : g.bone) if (b.on) add(" bone %d.%d", int(b.ped), b.tag);
    for (const auto& b : g.body) if (b.second != stockBody(b.first.first, b.first.second)) add(" body %d.%u=%g", b.first.first, b.first.second, b.second);
    for (const auto& v : g.vars) add(" var %08X=%g", v.first, v.second);
    for (const RadioStation& r : g.stations) add(" station %08X %s %ls %d", r.hash, r.name.c_str(), r.path.c_str(), int(r.icon));
    for (const auto& t : g.tiles) add(" tile %08X=%d", t.first, int(t.second));
    for (const auto& l : g.labels) add(" label %08X=%s", l.first, l.second.c_str());
    add(" tuned %08X markers %d sounds %d preset %08X", onAir(), int(g.markers.size()), int(g.sounds.size()), shown());
    if (strength) add(" strength %g", g.strength);
    add(" line %s", g.line.c_str());
    for (const auto& b : g.boxes) add(" box %d %s", b.first.first, b.second.text.c_str());
    for (const auto& t : g.subtitles) add(" subtitle %s", t.second.text.c_str());
    for (const auto& b : g.prompts) add(" prompt %08X %s", b.second.action, b.second.text.c_str());
    for (const auto& a : g.pages) add(" pop-up %s", a.second.text.c_str());
    return s + valuesNow() + gunsNow();
}

static Value num(float a, float b = 0, float c = 0) { Value v; v.f[0] = a, v.f[1] = b, v.f[2] = c; return v; }
static Value moveBy(float x, float scale = 1.f) { Value v; v.f[0] = x, v.f[3] = v.f[4] = v.f[5] = scale; return v; }
static Value preset(const char* name, float strength = 1.f, float fade = 0.f) { Value v = num(strength, fade); v.u = hashOf(name); return v; }
static Value tuneTo(const char* id) { Value v; v.u = hashOf(id); return v; }
static Value fm(const char* id, const char* name, const wchar_t* path, uint64_t icon = 0) { Value v; v.id = id, v.name = name, v.path = path, v.u = icon; return v; }

static Value part(float v, uint32_t less = 0) { Value x = num(v); x.u = less; return x; }
static Value who(const char* id) { Value v; v.id = id; return v; }
static Value icon(uint64_t name64) { Value v; v.u = name64; return v; }
static Value text(const std::string& s) { Value v; v.name = s; return v; }

static const char kA0 = 0, kB0 = 0, kC0 = 0;
static const Owner A = &kA0, B = &kB0, C = &kC0, K = undo::kKerosene;
static const Key kSlot = undo::picturePreset(), kTune = undo::radioTune();
static Key mass(int c) { return undo::handling(car(c), kField0); }
static Key field(int c, int i) { return undo::handling(car(c), i == kGrip ? VH_HANDLING_GRIP : kField0 + uint32_t(i)); }
static Key sirenOf(int c) { return undo::sirenTraffic(car(c)); }
static Key valueOf(const char* name, const Entity& on = {}) { return undo::gameValue(hashOf(name), on); }
static Vector3 place(float x) { Vector3 v{}; v.x = x; return v; }
static uint32_t stationNamed(const char* id) { return hashOf(id); }

constexpr uint32_t kButtonA = 0x5181713D, kButtonB = 0x3B24C470;
static undo::Message message(Kind k, const char* words, float seconds = -1) {  // -1: the kind's usual
    undo::Message m;
    m.kind = k, m.text = words, m.seconds = seconds >= 0 ? seconds : k == Kind::Hint || k == Kind::Subtitle || k == Kind::Notice ? 10.f : 0.f;
    if (k == Kind::Notice) m.look = VH_NOTICE_TIP;
    if (k == Kind::Prompt) m.action = kButtonA;
    if (k == Kind::Alert) m.title = "Title";
    return m;
}
static undo::Message onButton(int place, uint32_t action, const char* words, float seconds = 0) {
    undo::Message m = message(Kind::Prompt, words, seconds);
    m.place = place, m.action = action;
    return m;
}
static undo::Message notice(int place, const char* words, uint32_t look = VH_NOTICE_TIP, float seconds = 10) {
    undo::Message m = message(Kind::Notice, words, seconds);
    m.place = place, m.look = look;
    return m;
}
static undo::Message asks(const char* words, const char* buttons = "", float seconds = 0) {
    undo::Message m = message(Kind::Alert, words, seconds);
    m.buttons = buttons;
    return m;
}
constexpr Kind kMessages[] = {Kind::Objective, Kind::Prompt, Kind::Hint, Kind::Subtitle, Kind::Notice, Kind::Alert};
static bool noMessages() { return g.line.empty() && g.boxes.empty() && g.subtitles.empty() && g.prompts.empty() && g.pages.empty(); }

// ============================================================================================
//  Each rule by itself
// ============================================================================================
static void oneOfEverything(Owner o) {
    check(undo::marker(o, Vector3{}, 0) && undo::markerOn(o, car(0), 0) && undo::sound(o, L"a.wav", Vector3{}, 10, 1, true), "a marker, one on a car, a sound");
    check(undo::set(o, field(0, 0), num(50)) && undo::set(o, field(0, 1), num(51)) && undo::set(o, field(0, kGrip), num(9)), "three handling values on a car");
    check(undo::set(o, undo::boneTurn(ped(0), 10), num(1, 2, 3)) && undo::set(o, undo::boneMove(ped(0), 10), moveBy(0.5f, 2)), "a bone turned and moved");
    check(undo::set(o, undo::pictureValue(hashOf("postfx_exposure")), num(2)) && undo::set(o, kSlot, preset("night", 0.4f)), "a picture value and a preset");
    check(undo::set(o, undo::station("My_FM"), fm("My_FM", "Mine", L"x", 77)) && undo::set(o, kTune, tuneTo("my_fm")), "a station, and the radio on it");
    check(undo::set(o, undo::phoneTile(hashOf("my_app")), icon(9)) && undo::set(o, undo::textLabel(0x1234), text("hello")), "a phone tile and a text label");
    check(undo::set(o, sirenOf(0), Value{}), "a car that traffic stops for");
    for (Kind k : kMessages) check(undo::show(o, message(k, "hello")), std::string("a message: ") + undo::label(k));
    undo::set(o, undo::owned(car(0)), who("somebody"));
    check(undo::set(o, undo::bodyPart(ped(0), 1), part(0.7f, 2)) && undo::set(o, undo::bodyPart(ped(0), 5), part(-0.3f)), "two parts of a body");
    check(undo::set(o, valueOf("vehicle.top_speed_boost", car(0)), num(40)), "a game value");
    check(undo::set(o, undo::weaponStat(kDuke, 1), num(0)) && undo::set(o, undo::wheelItem(kDuke), {}), "how a weapon shoots, and one in the wheel");
    check(undo::wear(o, ped(1), closet::kCap) == undo::Dress::Ok, "a ped's hat");
}

static void testBasics() {
    fresh();
    const std::string start = gameNow();
    oneOfEverything(A);
    frames(5);
    check(gameNow() != start && g.car[0].grip[3] == 9 && onAir() == stationNamed("my_fm") && shown() == hashOf("night"), "it's all in the game");
    check(stationAt(stationNamed("my_fm"))->icon == 77, "with its icon");
    check(undo::report(A) == "2 markers, 1 sound, handling on 1 car, 1 turned bone, 1 moved bone, 1 picture value, 1 picture preset, 1 radio tune, 1 radio station, 1 phone tile, 1 text label, siren traffic on 1 car, 1 objective, 1 button prompt, 1 hint, 1 subtitle, 1 notice, 1 pop-up, 1 thing marked as its own, 1 changed body, 1 piece of clothes, 1 game value, 1 weapon number, 1 weapon in the wheel", "the report: " + undo::report(A));
    check(undo::count(A, Kind::Handling) == 3 && undo::count(A, Kind::Marker) == 2 && undo::count(B, Kind::Marker) == 0, "the counts are by value");
    g.resets = 0, g_logs.clear();
    undo::stop(A, "x.y");
    check(gameNow() == start, "stopped: the game is as it was");
    check(g.resets == 1, "the car was reset once for its three values");
    check(g_logs.size() == 1 && g_logs[0].find("addon x.y: undone: 2 markers, 1 sound, handling on 1 car") == 0, "one log line");
    check(undo::report(A).empty() && !g.bad, "nothing left");

    // For good
    check(!undo::set(A, mass(0), num(5)) && !undo::marker(A, Vector3{}, 0) && !undo::sound(A, L"a", Vector3{}, 1, 1, false) && gameNow() == start, "a stopped owner changes nothing more");
    undo::stop(A, "x.y");
    check(g_logs.size() == 1, "stopped twice: nothing more is said");
    undo::stop(B, "b");
    check(g_logs.size() == 1, "an addon that changed nothing: no line");
    check(!undo::set(nullptr, mass(0), num(5)) && !undo::marker(nullptr, Vector3{}, 0), "no owner: refused");

    // clear and allAddons: they may go on
    fresh();
    oneOfEverything(B);
    undo::clear(B);
    check(gameNow() == start && undo::set(B, mass(0), num(5)), "clear: undone, and it may go on");
    undo::set(K, kSlot, preset("rain")), undo::set(C, mass(1), num(6));
    g_logs.clear();
    undo::allAddons();
    check(g.car[0].now[0] == 100 && g.car[1].now[0] == 200 && shown() == hashOf("rain") && undo::onTop(K, kSlot), "allAddons: the addons' undone, Kerosene's own stays");
    check(g_logs.size() == 1 && g_logs[0] == "addons: undone: handling on 2 cars", "and one line");
    check(undo::set(C, mass(1), num(6)), "they may go on");
    undo::allAddons(), g_logs.clear(), undo::allAddons();
    check(g_logs.empty(), "nothing to undo: no line");
}

static undo::Change changeOf(Owner o, Kind k) {
    undo::Change none{o, k, 0, 0};
    for (const undo::Change& c : undo::changes()) if (c.owner == o && c.kind == k) return c;
    return none;
}
static bool is(const undo::Change& c, int count, int covered) { return c.count == count && c.covered == covered; }

static void testChanges() {
    fresh();
    check(undo::changes().empty(), "nothing on, nothing listed");
    std::set<std::string> labels;
    for (int k = 0; k < int(Kind::Count); ++k) labels.insert(undo::label(Kind(k)));
    check(labels.size() == size_t(Kind::Count) && !labels.count("") && !*undo::label(Kind::Count), "each kind has a label of its own");
    oneOfEverything(A);
    const auto all = undo::changes();
    bool right = all.size() == size_t(Kind::Count);
    for (size_t i = 0; right && i < all.size(); ++i) right = all[i].owner == A && int(all[i].kind) == int(i) && is(all[i], i ? 1 : 2, 0);
    check(right, "one of everything: each kind once, in order; a car with three values is one car");

    fresh();
    undo::set(A, mass(0), num(5)), undo::set(B, mass(0), num(6));
    check(is(changeOf(A, Kind::Handling), 1, 1) && is(changeOf(B, Kind::Handling), 1, 0), "the later one shows, the other is covered");
    undo::set(A, field(0, kGrip), num(9));
    check(is(changeOf(A, Kind::Handling), 1, 0), "a car with one value that shows isn't covered");
    undo::unset(A, field(0, kGrip)), undo::set(A, mass(1), num(5));
    check(is(changeOf(A, Kind::Handling), 2, 1), "two cars, one of them covered");
    undo::set(A, mass(0), num(7));
    check(is(changeOf(A, Kind::Handling), 2, 0) && is(changeOf(B, Kind::Handling), 1, 1), "set again: it's the latest now");
    undo::stop(A, "a");
    check(is(changeOf(A, Kind::Handling), 0, 0) && is(changeOf(B, Kind::Handling), 1, 0), "stopped: the other one shows again");

    fresh();
    undo::marker(A, Vector3{}, 0), undo::marker(A, Vector3{}, 0), undo::marker(B, Vector3{}, 0);
    undo::set(A, undo::boneTurn(ped(0), 10), num(1)), undo::set(A, undo::boneTurn(ped(0), 11), num(1)), undo::set(A, undo::boneTurn(ped(1), 10), num(1));
    check(is(changeOf(A, Kind::BoneTurn), 3, 0), "two bones of one ped are two, and so is another ped's");
    check(is(changeOf(A, Kind::Marker), 2, 0) && is(changeOf(B, Kind::Marker), 1, 0), "a marker never covers another");
    undo::set(A, kSlot, preset("night", 1)), undo::set(K, kSlot, preset("rain", 1));
    check(is(changeOf(A, Kind::PicturePreset), 1, 1) && is(changeOf(K, Kind::PicturePreset), 1, 0), "Kerosene's own covers an addon's");

    // Many: the numbers are right, and nothing is asked of the game
    fresh();
    undo::g_list.clear();
    for (int i = 0; i < 2000; ++i) {
        undo::Entry e{};
        e.owner = i % 2 ? A : B, e.key = undo::handling(car(i / 2 % 4), kField0 + uint32_t(i / 8)), e.value = num(1);
        undo::g_list.push_back(e);
    }
    const std::string before = gameNow();
    check(is(changeOf(A, Kind::Handling), 4, 0) && is(changeOf(B, Kind::Handling), 4, 4) && gameNow() == before && !g.bad, "2,000 values on 4 cars");
    undo::g_list.clear();
}

// In the random run: changes() against the plain way to count
static bool changesRight() {
    std::set<Owner> owners{K};
    for (const undo::Entry& e : undo::g_list) owners.insert(e.owner);
    for (Owner o : owners) for (int k = 0; k < int(Kind::Count); ++k) {
        std::map<std::vector<uint64_t>, bool> things;
        for (const undo::Entry& e : undo::g_list) {
            if (e.owner != o || int(e.key.kind) != k) continue;
            const bool one = undo::thing(e.key.kind);
            bool& shows = things[one ? std::vector<uint64_t>{uint64_t(e.id)} : std::vector<uint64_t>{e.key.a, e.key.b, k == int(Kind::Handling) ? 0u : e.key.sub}];
            shows = shows || one || undo::onTop(o, e.key);
        }
        int covered = 0;
        for (const auto& t : things) covered += !t.second;
        if (!is(changeOf(o, Kind(k)), int(things.size()), covered)) return false;
    }
    return true;
}

static void testStacks() {
    fresh();
    undo::set(A, mass(0), num(1)), undo::set(B, mass(0), num(2)), undo::set(C, mass(0), num(3));
    check(g.car[0].now[0] == 3 && undo::onTop(C, mass(0)) && !undo::onTop(A, mass(0)), "the last one wins");
    int calls = g.calls;
    check(undo::unset(B, mass(0)) && g.calls == calls && g.car[0].now[0] == 3, "one in the middle goes: nothing is called");
    check(!undo::unset(B, mass(0)), "it had none any more");
    undo::unset(C, mass(0));
    check(g.car[0].now[0] == 1 && !g.resets, "the top goes: the one below is back");
    undo::set(B, mass(0), num(2)), undo::set(A, mass(0), num(4));
    check(g.car[0].now[0] == 4 && undo::count(A, Kind::Handling) == 1, "setting again: on top, still one entry");
    undo::stop(A, "a");
    check(g.car[0].now[0] == 2, "its old place isn't kept");
    undo::stop(B, "b");
    check(g.car[0].now[0] == 100 && g.resets == 1, "none left: the game's own");

    // Refused: neither the value nor the order changes
    fresh();
    undo::set(A, mass(0), num(1)), undo::set(B, mass(0), num(2));
    check(!undo::set(A, mass(0), num(-1)) && !undo::set(C, mass(0), num(-1)) && !undo::set(B, mass(0), num(-1)), "refused sets");
    check(g.car[0].now[0] == 2 && undo::onTop(B, mass(0)) && undo::count(C, Kind::Handling) == 0, "nothing changed");
    undo::set(C, mass(0), num(3));
    check(!undo::set(A, mass(0), num(-1)), "refused from the bottom");
    undo::unset(C, mass(0));
    check(g.car[0].now[0] == 2, "the order is as it was");
    undo::unset(B, mass(0));
    check(g.car[0].now[0] == 1, "and so is the old value");

    // Values no call may get
    calls = g.calls;
    const float nan = std::nanf("");
    check(!undo::set(A, undo::boneTurn(ped(0), 0), num(1)) && !undo::set(A, undo::boneMove(ped(0), 0), moveBy(0)) && !undo::set(A, undo::pictureValue(0), num(1)), "0 is every bone, every value: refused");
    check(!undo::set(A, mass(0), num(nan)) && !undo::set(A, undo::pictureValue(5), num(nan)) && !undo::set(A, kSlot, preset("night", nan)) && !undo::set(A, kSlot, preset("night", 1, -1)), "NaN, a fade below 0");
    check(!undo::set(A, undo::handling(Vehicle{}, kField0), num(1)) && !undo::set(A, undo::boneTurn(Ped{}, 5), num(1)), "no car, no ped");
    check(!undo::set(A, Key{}, num(1)) && !undo::set(A, Key{Kind::Marker}, num(1)) && !undo::set(A, undo::station(nullptr), fm("", "x", L"")), "not a value");
    check(!undo::set(A, undo::station("one"), fm("two", "x", L"")) && !undo::set(A, kTune, Value{}) && !undo::set(A, kSlot, Value{}), "a station under another's key, no station, no preset");
    check(!undo::marker(A, Vector3{nan, 0, 0}, 0) && !undo::sound(A, nullptr, Vector3{}, 1, 1, false) && !undo::sound(A, L"a", Vector3{}, 1, nan, false), "things with NaN or no file");
    check(g.calls == calls && !g.bad, "none of these reached the game");
}

static void testHandling() {
    fresh();
    const std::string start = gameNow();
    undo::set(B, field(0, 1), num(21)), undo::set(B, field(0, kGrip), num(22)), undo::set(B, mass(1), num(23));
    undo::set(A, field(0, 0), num(10)), undo::set(A, field(0, 1), num(11)), undo::set(A, field(0, 2), num(12));
    undo::stop(A, "a");
    check(g.resets == 1 && g.car[0].now[0] == 100 && g.car[0].now[2] == 102, "reset once, A's fields are the car's own");
    check(g.car[0].now[1] == 21 && g.car[0].grip[0] == 22 && g.car[1].now[0] == 23, "what B wants is set again");
    undo::stop(B, "b");
    check(gameNow() == start, "each wheel has its own grip again");

    // Refused on the way back
    fresh();
    undo::set(A, mass(0), num(1)), undo::set(B, mass(0), num(kUnlucky)), undo::set(C, mass(0), num(3)), undo::set(B, field(0, 1), num(kUnlucky)), undo::set(C, field(0, 2), num(3));
    g.unlucky = true, g_logs.clear();
    undo::unset(C, mass(0));
    check(g.car[0].now[0] == 1 && undo::count(B, Kind::Handling) == 1 && logged("handling value from before was refused") == 1, "a refused one is dropped and logged, the one below it comes back");
    undo::unset(C, field(0, 2));
    check(g.car[0].now[1] == 101 && g.car[0].now[0] == 1 && !undo::count(B, Kind::Handling), "after a reset too");

    // A car that's gone
    fresh();
    undo::set(A, mass(0), num(1)), undo::set(B, mass(0), num(2)), undo::set(A, mass(1), num(3));
    g.car[0].there = false;
    int calls = g.calls;
    undo::unset(B, mass(0));
    check(g.calls == calls && !undo::count(A, Kind::Handling) == false && undo::count(A, Kind::Handling) == 1, "a deleted car: dropped without a call");
    check(!undo::set(A, mass(0), num(1)) && g.calls == calls, "and nothing is set on it");
    undo::set(A, mass(2), num(4));
    g.car[1].there = false, calls = g.calls;
    frame(1.1);
    check(g.calls == calls && undo::count(A, Kind::Handling) == 1 && !g.bad, "gone by itself: out of the list within a second, no call");
}

static void testBones() {
    fresh();
    undo::set(A, undo::boneTurn(ped(0), 7), num(1)), undo::set(B, undo::boneMove(ped(0), 7), moveBy(0.5f));
    undo::stop(A, "a");
    check(g.bone[0].on && !g.bone[0].turn && g.bone[0].move, "the turn goes, the move stays");
    undo::stop(B, "b");
    check(!g.bone[0].on, "then the move");

    // 64 places, and a ped that's gone keeps his until they're cleared
    int set = 0;
    for (int round = 0; round < 10; ++round) {
        g.ped[1] = true;
        for (int tag = 1; tag <= 20; ++tag) set += undo::set(C, undo::boneTurn(ped(1), tag), num(5)) && undo::set(C, undo::boneMove(ped(1), tag), moveBy(0.1f));
        g.ped[1] = false;
        frame(1.1);
    }
    int used = 0;
    for (const Bone& b : g.bone) used += b.on;
    check(set == 200 && !used && !undo::count(C, Kind::BoneTurn) && !undo::count(C, Kind::BoneMove), "bones of peds that went don't leak their places");
    undo::set(C, undo::boneTurn(ped(2), 1), num(5));
    g.ped[2] = false;
    undo::stop(C, "c");
    check(!g.bone[0].on && !g.bad, "stopped before anyone looked: cleared as well");

    fresh();
    g.poseWay = true;
    check(!undo::set(A, undo::boneTurn(ped(0), 7), num(1)) && !g.calls && !undo::count(A, Kind::BoneTurn), "Body Shape's hook can't go in: refused");
    g.poseWay = false;
    check(undo::set(A, undo::boneTurn(ped(0), 7), num(1)) && !g.bad, "then it can");
    int n = 0;
    for (int tag = 100; tag < 200; ++tag) n += undo::set(A, undo::boneTurn(ped(1), tag), num(1));
    check(n == 63 && undo::count(A, Kind::BoneTurn) == 64, "the table is full: refused, not listed");
}

// What ViceHook has only so many places for: each addon gets its share, and all of them together no more than there are.
static void testShares() {
    using undo::Limit;
    using undo::Pool;
    Limit hit = Limit::None;
    const auto turn = [&](Owner o, int p, int tag) { return undo::set(o, undo::boneTurn(ped(p), tag), num(1), &hit); };
    const auto tile = [&](Owner o, int id, uint64_t pic = 9) { return undo::set(o, undo::phoneTile(uint32_t(id)), icon(pic), &hit); };
    const auto label = [&](Owner o, int id, const std::string& s = "x") { return undo::set(o, undo::textLabel(uint32_t(id)), text(s), &hit); };

    // One addon's share of the bones
    fresh();
    undo::setShare(Pool::Bones, 32);
    int n = 0;
    for (int tag = 1; tag <= 32; ++tag) n += turn(A, 0, tag);
    int calls = g.calls;
    check(n == 32 && !turn(A, 0, 33) && hit == Limit::Share && g.calls == calls, "the 33rd bone: its share, and ViceHook isn't asked");
    check(undo::used(A, Pool::Bones) == 32 && undo::count(A, Kind::BoneTurn) == 32, "nothing listed for it");
    check(turn(A, 0, 5) && hit == Limit::None, "one it has can be set again");
    check(undo::set(A, undo::boneMove(ped(0), 5), moveBy(0.1f), &hit) && undo::used(A, Pool::Bones) == 32, "and moved as well: one place");
    check(!undo::set(A, undo::boneMove(ped(0), 40), moveBy(0.1f), &hit) && hit == Limit::Share, "a move of another one isn't free");
    check(turn(B, 0, 33) && turn(B, 0, 5) && undo::used(B, Pool::Bones) == 2 && undo::used(nullptr, Pool::Bones) == 33, "the other addon still gets its own; two on one bone are one place, and one of each one's share");
    undo::unset(A, undo::boneTurn(ped(0), 5));
    check(!turn(A, 0, 41) && hit == Limit::Share, "the turn goes, the move still holds the place");
    undo::unset(A, undo::boneMove(ped(0), 5));
    check(turn(A, 0, 41), "both gone: there's room");
    undo::setShare(Pool::Bones, 8);
    check(undo::used(A, Pool::Bones) == 32 && turn(A, 0, 6) && !turn(A, 0, 42) && hit == Limit::Share, "a smaller share takes nothing away, but gives nothing new");

    // Undoing is never refused, however small the share is now
    undo::set(B, undo::boneTurn(ped(0), 7), num(2)), undo::unset(B, undo::boneTurn(ped(0), 7));
    check(undo::onTop(A, undo::boneTurn(ped(0), 7)) && undo::used(A, Pool::Bones) == 32, "what was under the other's comes back");

    // Everyone's
    fresh();
    for (int tag = 1; tag <= 40; ++tag) turn(A, 0, tag);
    for (int tag = 1; tag <= 24; ++tag) turn(B, 1, tag);
    calls = g.calls;
    check(undo::used(nullptr, Pool::Bones) == 64 && !turn(C, 2, 1) && hit == Limit::Everyone && g.calls == calls, "all 64 used: everyone's limit, and ViceHook isn't asked");
    check(turn(C, 0, 1) && hit == Limit::None, "a bone that's in the game already takes no new place");
    undo::unset(C, undo::boneTurn(ped(0), 1));
    g.ped[1] = false;
    check(!turn(C, 2, 1) && hit == Limit::Everyone, "a ped that went right after a refusal: one look a frame");
    frame();
    check(turn(C, 2, 1) && undo::used(B, Pool::Bones) == 0, "a ped that just went: his places are free in the next");
    int on = 0;
    for (const Bone& b : g.bone) on += b.on;
    check(on == 41 && !g.bad, "in ViceHook too");

    // Kerosene's own changes have no share
    fresh();
    undo::setShare(Pool::Bones, 1);
    check(turn(K, 0, 1) && turn(K, 0, 2) && turn(K, 0, 3) && hit == Limit::None, "Kerosene's own are never refused");

    // A share full of a ped's bones that went
    fresh();
    undo::setShare(Pool::Bones, 4);
    for (int tag = 1; tag <= 4; ++tag) turn(A, 0, tag);
    g.ped[0] = false;
    check(turn(A, 1, 1) && undo::used(A, Pool::Bones) == 1, "a share is free at once as well");

    // ViceHook refuses: that's no limit
    g.unlucky = true;
    check(!undo::set(A, undo::boneTurn(ped(1), 2), num(kUnlucky), &hit) && hit == Limit::None, "refused by ViceHook: not a limit");
    check(!undo::set(A, undo::boneTurn(ped(1), 0), num(1), &hit) && hit == Limit::None && !undo::set(A, mass(0), num(-1), &hit) && hit == Limit::None, "nor is a wrong key or a kind that isn't shared");

    // Tiles
    fresh();
    std::string start = gameNow();
    undo::setShare(Pool::Tiles, 4), undo::setShare(Pool::Labels, 64);
    for (int i = 1; i <= 4; ++i) check(tile(A, i), "tile " + std::to_string(i));
    calls = g.calls;
    check(!tile(A, 5) && hit == Limit::Share && g.calls == calls && g.tiles.size() == 4, "the 5th tile: its share");
    check(tile(A, 2, 10) && g.tiles[2] == 10, "another icon on one it has");
    check(tile(B, 2, 11) && undo::used(nullptr, Pool::Tiles) == 4, "the other addon sets the same one");
    undo::stop(B, "b");
    check(g.tiles[2] == 10, "and stops: the first icon is back");
    undo::unset(A, undo::phoneTile(1));
    check(tile(A, 5) && g.tiles.size() == 4, "one taken off: room for another");
    check(tile(C, 21) && tile(C, 22) && tile(C, 23) && tile(C, 24), "the third gets its four");
    static const char kD0 = 0, kE0 = 0;
    for (int i = 0; i < 4; ++i) tile(&kD0, 31 + i);
    check(tile(&kE0, 41) && tile(&kE0, 42) && !tile(&kE0, 43) && hit == Limit::Everyone && g.tiles.size() == 14, "14 for everyone");
    for (Owner o : {A, C, Owner(&kD0), Owner(&kE0)}) undo::stop(o, "x");
    check(gameNow() == start, "all stopped: no tile is left");
    fresh();
    g.tiles[77] = 5;  // another plugin's
    check(!tile(A, 77) && hit == Limit::None && g.tiles[77] == 5 && !undo::count(A, Kind::PhoneTile), "another plugin's tile isn't taken over");
    check(!tile(A, int(hashOf("settings"))) && !tile(A, int(hashOf("camera"))) && !tile(A, int(0xC55F9698)) && !tile(A, 0) && !tile(A, 6, 0) && !tile(A, 6, 666) && hit == Limit::None && !undo::count(A, Kind::PhoneTile), "the game's own tiles, no id, no icon, one ViceHook refuses");
    for (int i = 0; i < 13; ++i) g.tiles[uint32_t(100 + i)] = 5;
    check(!tile(A, 6) && hit == Limit::None, "other plugins have them all: ViceHook says no, not we");

    // Labels
    fresh();
    start = gameNow();
    undo::setShare(Pool::Labels, 64);
    n = 0;
    for (int i = 1; i <= 64; ++i) n += label(A, i);
    check(n == 64 && !label(A, 65) && hit == Limit::Share && label(A, 64, "y") && g.labels[64] == "y", "the 65th label: its share; one it has can be changed");
    for (int i = 1; i <= 64; ++i) n += label(B, 100 + i) + label(C, 200 + i);
    check(n == 192 && !label(&kD0, 300) && hit == Limit::Everyone && g.labels.size() == 192, "192 for everyone: the rest is ViceHook's");
    for (Owner o : {A, B, C}) undo::stop(o, "x");
    check(gameNow() == start && !undo::used(nullptr, Pool::Labels), "all stopped: the game's own texts");
    fresh();
    check(label(A, 1, "") && label(A, 1, std::string(511, 'a')) && !label(A, 1, std::string(512, 'a')) && !label(A, 0) && !label(A, 0x56485031) && !label(A, 2, "refused") && hit == Limit::None && undo::count(A, Kind::TextLabel) == 1,
          "an empty text and 511 bytes; not 512, no label, ViceHook's own, or a refused one");
    undo::set(B, undo::station("one_fm"), fm("one_fm", "One", L"a"));
    check(!label(A, int(hashOf("one_fm"))), "a station's name isn't a label to change");
    label(A, int(hashOf("two_fm")));
    check(!undo::set(B, undo::station("two_fm"), fm("two_fm", "Two", L"a")) && g.labels.count(hashOf("two_fm")), "nor a changed label a station");

    // An old ViceHook, and one that's given wrongly
    fresh();
    g_off = {int(vhx::Feature::PhoneApps), int(vhx::Feature::TextLabels)};
    check(!tile(A, 1) && !label(A, 1) && hit == Limit::None && !g.calls, "an older ViceHook: refused, no call");
    undo::setShare(Pool::Tiles, 0), undo::setShare(Pool::Bones, 999), undo::setShare(Pool::Count, 5);
    g_off.clear();
    check(tile(A, 1) && !tile(A, 2) && hit == Limit::Share && undo::most(Pool::Bones) == 64, "a share is at least 1, and at most all of it");
    check(undo::used(A, Pool::Count) == 0 && undo::most(Pool::Count) == 0, "no such pool");
}

static void testThings() {
    fresh();
    const int m = undo::marker(A, Vector3{}, 0), on = undo::markerOn(A, ped(0), 0), s = undo::sound(A, L"a", Vector3{}, 5, 1, false);
    check(undo::owns(A, Kind::Marker, m) && !undo::owns(B, Kind::Marker, m) && !undo::owns(A, Kind::Sound, m) && !undo::owns(A, Kind::Marker, 0), "owns");
    check(!undo::remove(B, Kind::Marker, m) && !undo::remove(A, Kind::Sound, m) && g.markers.size() == 2, "only its own");
    check(undo::remove(A, Kind::Marker, m) && g.markers.size() == 1 && !undo::remove(A, Kind::Marker, m), "removed once");
    check(!undo::marker(A, Vector3{}, 666) && !undo::sound(A, L"none", Vector3{}, 5, 1, false) && !undo::markerOn(A, car(kCars), 0), "refused ones");
    check(undo::count(A, Kind::Marker) == 1 && undo::count(A, Kind::Sound) == 1, "aren't listed");
    check(!undo::unset(A, Key{Kind::Marker}), "a thing isn't a value");
    g.sounds[s] = false;
    frame(1.1);
    check(!undo::owns(A, Kind::Sound, s) && g.sounds.empty(), "a sound that ended: stopped, so its memory goes, and out of the list");

    // The game keeps a marker
    g.markers[on] = 3;
    undo::stop(A, "a");
    check(!undo::count(A, Kind::Marker) && g.markers.count(on), "kept by the game: nobody's");
    frames(2, 1.1);
    check(g.markers.count(on) == 1, "asked once a second");
    frame(1.1);
    check(g.markers.empty() && !logged("kept map marker"), "then it goes, without a word");
    g.keepNext = 1000;
    const int bad = undo::marker(B, Vector3{}, 0);
    undo::stop(B, "b");
    frames(200);
    const int left = g.markers[bad];
    check(left >= 1000 - 5 && left < 1000, "not each frame");
    frames(10, 1.1);
    check(g.markers[bad] == 1000 - 6 && logged("kept map marker") == 1, "six tries in all, then one line");
    const int calls = g.calls;
    frames(5, 1.1);
    check(g.calls == calls, "and it's let go");

    fresh();
    g.keepNext = 2;
    const int id = undo::marker(A, Vector3{}, 0);
    undo::remove(A, Kind::Marker, id);
    g.markers.clear(), g.nextId = id;
    check(undo::marker(B, Vector3{}, 0) == id, "the game gives the id again");
    frames(8, 1.1);
    check(g.markers.count(id) == 1, "the new one with a kept one's id stays");
}

// Markers on a car or ped, moves, and how many there may be.
static void testMarkers() {
    using undo::Limit;
    using undo::Pool;
    Limit hit = Limit::None;
    const float nan = std::nanf(""), inf = INFINITY;

    // On a car and on a ped
    fresh();
    const std::string start = gameNow();
    const int onCar = undo::markerOn(A, car(0), 0), onPed = undo::markerOn(A, ped(0), 0), onOther = undo::markerOn(B, car(1), 0), at = undo::marker(A, Vector3{}, 0);
    check(onCar && onPed && onOther && at && g.follow[onCar].on == car(0) && undo::report(A) == "3 markers", "on a car, on a ped, at a place");
    frame(1.1);
    check(g.markers.size() == 4, "all there: all stay");
    g.car[0].there = false;
    frame(0.5);
    check(g.markers.count(onCar) && undo::owns(A, Kind::Marker, onCar), "its car just went: not before the next look");
    frame(0.6);
    check(!g.markers.count(onCar) && !undo::owns(A, Kind::Marker, onCar) && g.markers.size() == 3, "then it goes with its car, and only that one");
    check(!undo::remove(A, Kind::Marker, onCar) && !undo::moveMarker(A, onCar, place(1)), "and it's nobody's any more");
    g.ped[0] = false, frame(1.1);
    check(!g.markers.count(onPed) && g.markers.size() == 2, "the ped's too");
    g.keepNext = 2;
    const int kept = undo::markerOn(A, car(2), 0);
    g.car[2].there = false, frame(1.1);
    check(!undo::owns(A, Kind::Marker, kept) && g.markers.count(kept), "gone with its car, but the game keeps it");
    frames(3, 1.1);
    check(!g.markers.count(kept) && !logged("kept map marker"), "asked again, then it goes");
    undo::stop(A, "a"), undo::stop(B, "b");
    g.car[0].there = g.car[2].there = g.ped[0] = true;
    check(gameNow() == start && !g.bad, "stopped: none left");

    // Moved
    fresh();
    const int m = undo::markerOn(A, car(0), 0), stays = undo::markerOn(A, car(0), 0), his = undo::marker(B, Vector3{}, 0);
    int calls = g.calls;
    check(!undo::moveMarker(B, m, place(1)) && !undo::moveMarker(A, his, place(1)) && !undo::moveMarker(A, 0, place(1)) && !undo::moveMarker(A, 999, place(1)) && !undo::moveMarker(nullptr, m, place(1)), "only its own");
    Vector3 y{}, z{};
    y.y = inf, z.z = nan;
    check(!undo::moveMarker(A, m, place(nan)) && !undo::moveMarker(A, m, y) && !undo::moveMarker(A, m, z), "no NaN, no infinity");
    g_off = {int(vhx::Feature::MapMarkers)};
    check(!undo::moveMarker(A, m, place(1)), "nor on an older ViceHook");
    g_off.clear();
    check(g.calls == calls && g.follow[m].on == car(0), "ViceHook wasn't asked, and it still follows its car");
    check(undo::moveMarker(A, m, place(5)) && g.follow[m].at.x == 5 && !g.follow[m].on.valid(), "moved");
    check(!undo::moveMarker(A, stays, place(666)), "refused by the game");
    g.car[0].there = false, frame(1.1);
    check(g.markers.count(m) && undo::owns(A, Kind::Marker, m), "the old car goes: the moved one stays where it is");
    check(!g.markers.count(stays) && !undo::owns(A, Kind::Marker, stays), "the refused one goes with it");
    check(undo::moveMarker(A, m, place(6)) && undo::moveMarker(B, his, place(7)) && g.follow[m].at.x == 6 && g.follow[his].at.x == 7, "again, and one that was at a place");
    const int late = undo::markerOn(A, car(1), 0);
    g.car[1].there = false;
    check(undo::moveMarker(A, late, place(8)), "moved after its car went, before anyone looked");
    frame(1.1);
    check(g.markers.count(late), "it stays too");
    g.markers[m] = 2;
    undo::remove(A, Kind::Marker, m);
    check(!undo::moveMarker(A, m, place(1)) && g.follow[m].at.x == 6 && g.markers.count(m), "removed, but the game keeps it: not moved");
    frames(3, 1.1);
    check(!g.markers.count(m), "and still asked for until it goes");
    undo::stop(A, "a");
    check(!undo::moveMarker(A, late, place(1)) && g.markers.size() == 1, "stopped: nothing more is moved");

    // ViceHook 0.39.0: a marker moved off its car has another number in the game, which says no when asked about the old one
    fresh();
    g.renumbers = true;
    const int off = undo::markerOn(A, car(0), 0), hard = undo::markerOn(A, car(0), 0), plain = undo::marker(A, Vector3{}, 0);
    check(undo::moveMarker(A, off, place(1)) && undo::moveMarker(A, hard, place(2)) && undo::moveMarker(A, plain, place(3)), "0.39.0: moved");
    check(g.renumbered.size() == 2, "the two that were on a car have another number");
    frames(3, 1.1);
    check(g.markers.size() == 3 && undo::owns(A, Kind::Marker, off) && undo::owns(A, Kind::Marker, hard), "they stay their addon's");
    check(undo::moveMarker(A, off, place(4)) && g.follow[off].at.x == 4, "and can be moved again");
    g.markers.erase(plain), frame(1.1);
    check(!undo::owns(A, Kind::Marker, plain), "one the game dropped is still noticed");
    g.markers[hard] = 2;
    undo::remove(A, Kind::Marker, hard);
    check(g.markers.count(hard), "one the game keeps");
    frames(3, 1.1);
    check(!g.markers.count(hard), "is asked for until it goes");
    undo::stop(A, "a");
    check(g.markers.empty(), "stopped: none left on the map");

    // The share
    fresh();
    undo::setShare(Pool::Markers, 4);
    int id[4];
    for (int i = 0; i < 4; ++i) id[i] = i % 2 ? undo::markerOn(A, car(i / 2), 0, &hit) : undo::marker(A, Vector3{}, 0, &hit);
    check(id[0] && id[1] && id[2] && id[3] && hit == Limit::None && undo::used(A, Pool::Markers) == 4, "two at the same place are two");
    calls = g.calls;
    check(!undo::marker(A, Vector3{}, 0, &hit) && hit == Limit::Share && !undo::markerOn(A, car(0), 0, &hit) && hit == Limit::Share && g.calls == calls && undo::count(A, Kind::Marker) == 4, "the fifth: its share, and ViceHook isn't asked");
    check(!undo::marker(A, Vector3{}, 0) && !undo::markerOn(A, car(0), 0), "nobody has to ask why");
    check(!undo::marker(A, place(nan), 0, &hit) && hit == Limit::None, "a wrong number isn't a limit, even then");
    check(undo::moveMarker(A, id[0], place(3)), "one it has can be moved");
    check(undo::marker(B, Vector3{}, 0, &hit) && hit == Limit::None && undo::used(nullptr, Pool::Markers) == 5, "the other addon has its own share");
    check(!undo::marker(B, Vector3{}, 666, &hit) && hit == Limit::None, "refused by ViceHook: not a limit");
    undo::remove(A, Kind::Marker, id[2]);
    check(undo::marker(A, Vector3{}, 0, &hit) && hit == Limit::None && !undo::marker(A, Vector3{}, 0, &hit) && hit == Limit::Share, "one removed: room for one");
    g.car[0].there = false, frame();
    check(undo::marker(A, Vector3{}, 0, &hit) && hit == Limit::None && !g.markers.count(id[1]) && g.markers.count(id[3]), "a car just went: its marker's place is free at once");
    undo::moveMarker(A, id[3], place(4)), g.car[1].there = false, frame();
    check(!undo::marker(A, Vector3{}, 0, &hit) && hit == Limit::Share && g.markers.count(id[3]), "not that of one that was moved off it");
    undo::stop(A, "a");
    hit = Limit::Share;
    check(!undo::marker(A, Vector3{}, 0, &hit) && hit == Limit::None, "a stopped owner: refused, not a limit");
    g_off = {int(vhx::Feature::MapMarkers)}, hit = Limit::Share;
    check(!undo::markerOn(B, car(2), 0, &hit) && hit == Limit::None, "nor is an older ViceHook one");

    // Everyone's
    fresh();
    for (int i = 0; i < 128; ++i) (i % 2 ? undo::marker(A, Vector3{}, 0) : undo::markerOn(B, ped(i % 4), 0));
    calls = g.calls;
    check(undo::most(Pool::Markers) == 128 && undo::used(nullptr, Pool::Markers) == 128 && !undo::marker(C, Vector3{}, 0, &hit) && hit == Limit::Everyone && g.calls == calls, "128 for everyone, and ViceHook isn't asked");
    check(undo::marker(K, Vector3{}, 0, &hit) && undo::markerOn(K, car(0), 0, &hit) && hit == Limit::None && g.markers.size() == 130, "Kerosene's own are never refused");
    g.ped[0] = false, frame();
    check(undo::marker(C, Vector3{}, 0, &hit) && hit == Limit::None && undo::used(B, Pool::Markers) == 32, "a ped just went: room for everyone");
    undo::allAddons();
    check(g.markers.size() == 2 && !g.bad, "allAddons: Kerosene's own stay");
}

// The cars that are changed: one place each, whatever is changed on it.
static void testCars() {
    using undo::Limit;
    using undo::Pool;
    Limit hit = Limit::None;
    const auto on = [&](Owner o, int c) { return undo::set(o, sirenOf(c), Value{}, &hit); };
    const auto heavy = [&](Owner o, int c, float v = 5) { return undo::set(o, mass(c), num(v), &hit); };
    fresh();
    const std::string start = gameNow();
    undo::setShare(Pool::ChangedCars, 2);
    for (int i = 0; i < 5; ++i) check(undo::set(A, field(0, i), num(5), &hit), "field " + std::to_string(i));
    check(on(A, 0) && undo::used(A, Pool::ChangedCars) == 1, "five fields and the siren on one car: one place");
    check(on(A, 1) && undo::used(A, Pool::ChangedCars) == 2, "only the siren on another: one more");
    int calls = g.calls;
    check(!heavy(A, 2) && hit == Limit::Share && !on(A, 2) && hit == Limit::Share && g.calls == calls && undo::used(A, Pool::ChangedCars) == 2, "the third car: its share, and ViceHook isn't asked");
    check(undo::set(A, field(0, kGrip), num(3), &hit) && heavy(A, 1) && hit == Limit::None, "a new field on a car it has isn't refused");
    check(undo::markerOn(A, car(2), 0, &hit) && hit == Limit::None, "a marker on a third car is no change to it");
    undo::unset(A, sirenOf(1));
    check(!on(A, 2) && hit == Limit::Share, "the siren goes, the weight still holds the place");
    undo::unset(A, mass(1));
    check(on(A, 2) && hit == Limit::None, "both gone: there's room");
    g.car[2].there = false, frame();
    check(heavy(A, 3) && !g.bad, "a car just went: its place is free at once");
    g.car[2].there = true;  // the same car for the stand-in
    g.car[2].siren = false;
    check(heavy(B, 0) && undo::used(nullptr, Pool::ChangedCars) == 2, "two addons on one car: one place");
    undo::setShare(Pool::ChangedCars, 1);
    undo::unset(B, mass(0));
    check(g.car[0].now[0] == 5 && undo::onTop(A, mass(0)), "a smaller share: what was under the other's still comes back");
    undo::stop(A, "a"), undo::stop(B, "b");
    check(gameNow() == start && !undo::used(nullptr, Pool::ChangedCars), "all stopped: the cars are as they were");

    // All 32
    fresh();
    for (int i = 0; i < 32; ++i) i % 2 ? heavy(A, i) : on(B, i);
    calls = g.calls;
    check(undo::most(Pool::ChangedCars) == 32 && undo::used(nullptr, Pool::ChangedCars) == 32 && !heavy(C, 32) && hit == Limit::Everyone && !on(A, 33) && hit == Limit::Everyone && g.calls == calls, "32 for everyone");
    check(heavy(C, 0) && on(C, 1) && hit == Limit::None && undo::used(nullptr, Pool::ChangedCars) == 32, "a second addon on a car that's changed already is fine");
    check(on(K, 34) && hit == Limit::None, "Kerosene's own is never refused");
    undo::unset(K, sirenOf(34));
    g.car[31].there = false, frame();
    check(heavy(C, 32) && hit == Limit::None && !g.bad, "one went: room for another");
}

static void testSiren() {
    // On, off, and what isn't a car
    fresh();
    const std::string start = gameNow();
    check(undo::set(A, sirenOf(0), Value{}) && g.car[0].siren && !g.car[1].siren && undo::onTop(A, sirenOf(0)) && undo::report(A) == "siren traffic on 1 car", "on");
    check(undo::set(A, sirenOf(0), Value{}) && undo::count(A, Kind::SirenTraffic) == 1, "on twice: one entry");
    check(undo::unset(A, sirenOf(0)) && gameNow() == start && !undo::unset(A, sirenOf(0)), "off, once");
    const int calls = g.calls;
    check(!undo::set(A, undo::sirenTraffic(Vehicle{}), Value{}) && !undo::set(A, sirenOf(kCars), Value{}) && g.calls == calls, "no car: refused");
    g.unlucky = true;
    check(!undo::set(A, sirenOf(3), Value{}) && !undo::count(A, Kind::SirenTraffic) && gameNow() == start, "refused by ViceHook: not listed");
    g.unlucky = false;

    // Two addons, in both orders
    for (int first = 0; first < 2; ++first) {
        fresh();
        undo::set(A, sirenOf(0), Value{}), undo::set(B, sirenOf(0), Value{});
        check(is(changeOf(A, Kind::SirenTraffic), 1, 1) && is(changeOf(B, Kind::SirenTraffic), 1, 0), "the later one is the one that shows");
        first ? undo::stop(A, "a") : (void)undo::unset(B, sirenOf(0));
        check(g.car[0].siren, "one stops: it stays on for the other");
        first ? undo::stop(B, "b") : undo::stop(A, "a");
        check(gameNow() == start, "both: it's off");
    }
    fresh();
    undo::set(A, sirenOf(0), Value{}), undo::set(A, mass(0), num(5)), undo::set(B, sirenOf(0), Value{}), undo::set(B, sirenOf(1), Value{}), undo::set(K, sirenOf(2), Value{});
    undo::unset(A, mass(0));
    check(g.car[0].siren && g.resets == 1, "the car's handling is reset: its siren stays");
    undo::allAddons();
    check(!g.car[0].siren && !g.car[1].siren && g.car[2].siren, "allAddons: Kerosene's own stays");

    // The car goes
    fresh();
    undo::set(A, sirenOf(0), Value{}), undo::set(B, sirenOf(0), Value{}), undo::set(A, sirenOf(1), Value{}), undo::set(A, sirenOf(2), Value{});
    g.car[0].there = false;
    int before = g.calls;
    undo::unset(B, sirenOf(0));
    check(g.calls == before && undo::count(A, Kind::SirenTraffic) == 2, "a deleted car: dropped without a call, the other's too");
    g.car[1].there = false, frame(1.1);
    check(g.calls == before && undo::count(A, Kind::SirenTraffic) == 1, "by itself: within a second, without a call");
    g.car[2].there = false, undo::stop(A, "a");
    check(g.calls == before && !g.bad, "stopped before anyone looked: no call either");

    fresh();
    g_off = {int(vhx::Feature::SirenTraffic)};
    check(!undo::set(A, sirenOf(0), Value{}) && !g.calls && !undo::count(A, Kind::SirenTraffic), "an older ViceHook: refused, no call");
}

static void testUnsetAll() {
    fresh();
    const std::string start = gameNow();
    undo::set(B, field(0, 1), num(21)), undo::set(B, field(0, 2), num(22));
    for (int i = 0; i < 5; ++i) if (i != 2) undo::set(A, field(0, i), num(10.f + float(i)));
    undo::set(A, field(0, 2), num(12)), undo::set(B, field(0, 2), num(23));  // A's is covered
    undo::set(A, field(1, 0), num(31)), undo::set(A, sirenOf(0), Value{});
    const int m = undo::markerOn(A, car(0), 0);
    check(undo::unsetAll(A, undo::handling(car(0), 0)), "all fields of one car, whatever the key's own");
    check(g.resets == 1, "one reset, not one for each");
    check(g.car[0].now[0] == 100 && g.car[0].now[3] == 103 && g.car[0].now[4] == 104, "its fields are the car's own again");
    check(g.car[0].now[1] == 21 && g.car[0].now[2] == 23 && undo::count(B, Kind::Handling) == 2, "the other addon's stay");
    check(g.car[1].now[0] == 31 && undo::count(A, Kind::Handling) == 1, "and so does its other car");
    check(g.car[0].siren && undo::owns(A, Kind::Marker, m), "and what else it did to this one");
    int calls = g.calls;
    check(!undo::unsetAll(A, mass(0)) && !undo::unsetAll(C, mass(0)) && !undo::unsetAll(nullptr, mass(0)) && !undo::unsetAll(A, undo::handling(Vehicle{}, 0)) && g.calls == calls, "it has none any more: false, and no call");
    check(!undo::unsetAll(A, undo::g_list.back().key) && undo::owns(A, Kind::Marker, m), "a marker isn't a value");
    undo::set(A, field(0, 2), num(12)), undo::set(B, field(0, 2), num(23));
    calls = g.calls;
    check(undo::unsetAll(A, mass(0)) && g.calls == calls, "all of it covered: nothing changes in the game");
    undo::set(A, field(2, 0), num(5)), undo::set(A, field(2, 1), num(5));
    g.car[2].there = false, calls = g.calls;
    check(undo::unsetAll(A, mass(2)) && g.calls == calls && !g.bad, "a deleted car: no call");
    g.car[2].there = true, memcpy(g.car[2].now, g.car[2].stock, sizeof g.car[2].now);
    undo::stop(A, "a"), undo::stop(B, "b");
    check(gameNow() == start, "all stopped: as it was");
}

// What a car had before anybody changed it, and a car that hasn't got a field.
static void testOwn() {
    fresh();
    float was = -1;
    check(!undo::own(mass(0), &was) && was == -1, "nobody has set it: nothing to tell");
    undo::set(A, mass(0), num(5));
    check(undo::own(mass(0), &was) && was == 100, "the car's own, not A's");
    undo::set(B, mass(0), num(6)), undo::set(A, mass(0), num(7)), undo::unset(A, mass(0));
    check(undo::own(mass(0), &was) && was == 100, "the same for a second addon, and when the first one stops");
    check(!undo::own(field(0, 1), &was) && !undo::own(mass(1), &was) && !undo::own(sirenOf(0), &was), "not for another field, another car or another kind");
    undo::set(A, field(0, kGrip), num(9));
    check(undo::own(field(0, kGrip), &was) && was == 2, "the grip: the first wheel's");
    undo::stop(B, "b");
    check(!undo::own(mass(0), &was), "the last one's gone: nothing kept");
    g.car[0].now[0] = 150;  // the game's own changed since
    undo::set(A, mass(0), num(5));
    check(undo::own(mass(0), &was) && was == 150, "it's read anew the next time");
    g.car[0].there = false, frame(1.1);
    check(!undo::own(mass(0), &was) && undo::g_grips.empty(), "nor once the car is gone");
    undo::set(A, mass(1), num(-1));
    check(!undo::own(mass(1), &was), "refused by ViceHook: nothing kept");

    // Not readable: ViceHook isn't asked to set it, as it would log that each time
    fresh();
    undo::Limit hit = undo::Limit::Share;
    const Key none = undo::handling(car(0), 0x99);
    check(!undo::set(A, none, num(5), &hit) && hit == undo::Limit::None && !g.handlingSets && !undo::count(A, Kind::Handling), "a field the car hasn't got: refused");
    g.car[0].now[0] = std::nanf(""), g.car[1].grip[2] = 0;
    check(!undo::set(A, mass(0), num(5)) && !undo::set(A, field(1, kGrip), num(5)) && !g.handlingSets && !g.bad && undo::g_grips.empty(), "nor one that's no number, or a grip that can't be read");
    g.car[1].grip[2] = g.car[1].gripStock[2];
    check(undo::set(A, field(1, kGrip), num(5)), "once it can be read it's set");
    g.car[1].grip[3] = 0;
    check(!undo::set(A, field(1, kGrip), num(6)) && !g.bad && undo::count(A, Kind::Handling) == 1, "set again while it can't: refused, still on");
}

// ViceHook puts back only the wheels it remembers.
static void testGrip() {
    const Key grip = field(0, kGrip);
    const auto all = [](float v) { for (float w : g.car[0].grip) if (w != v) return false; return true; };
    const auto even = [] { fresh(); for (int w = 0; w < 4; ++w) g.car[0].gripStock[w] = g.car[0].grip[w] = 2; };

    for (int w = 0; w < 4; ++w) {
        even();
        const std::string start = gameNow();
        undo::set(A, grip, num(0.3f)), frame();
        g.car[0].remake(w), frame();
        check(all(0.3f), "a wheel made anew gets the addon's grip");
        undo::stop(A, "a");
        check(gameNow() == start && undo::g_grips.empty() && !g.car[0].held, "and its own when the addon stops: wheel " + std::to_string(w));

        // Reset for another field while the grip stays: ViceHook then remembers wheels as they are at that moment
        even();
        undo::set(A, grip, num(0.3f)), undo::set(B, mass(0), num(5)), frame();
        g.car[0].remake(w), frame();
        undo::stop(B, "b");
        check(all(0.3f), "another field goes: the grip stays");
        undo::stop(A, "a");
        check(gameNow() == start, "and goes back later, wheel " + std::to_string(w));

        // One wheel reads 0 for a frame: ViceHook forgets them all
        for (int late = 0; late < 2; ++late) {
            even();
            undo::set(A, grip, num(0.3f)), frame();
            g.car[0].grip[w] = 0, frame(), g.car[0].grip[w] = 2, frame();
            check(!g.car[0].held && !all(0.3f), "forgotten");
            if (late) undo::set(B, grip, num(0.5f)), frame();
            undo::stop(A, "a"), undo::stop(B, "b");
            check(all(2) && undo::g_grips.size() == 1, "forgotten: the own grip all the same, and it's held: wheel " + std::to_string(w));
            undo::set(C, mass(0), num(5)), frames(3, 1.1), undo::unset(C, mass(0));
            check(all(2), "a later reset of the car doesn't bring the addon's back");
            undo::set(C, grip, num(0.7f));
            float was = 0;
            check(undo::own(grip, &was) && was == 2 && all(0.7f), "it can be set again, and its own is known");
            frame(), undo::stop(C, "c");
            check(gameNow() == start && all(2), "and goes back again");
            g.car[0].there = false, frame(1.1);
            check(undo::g_grips.empty() && !g.bad, "until the car is gone");
        }
    }
    // Forgotten, set again to the same (an addon may do that in each frame), and then the first wheel, the only one that can be read, is
    // made anew: after the reset that one is right and the others aren't
    for (int w = 1; w < 4; ++w) {
        even();
        undo::set(A, grip, num(0.3f)), frame();
        g.car[0].grip[w] = 0, frame(), g.car[0].grip[w] = 2;
        undo::set(A, grip, num(0.3f)), frame();
        g.car[0].remake(0), frame();
        undo::stop(A, "a");
        check(all(2) && !g.bad, "forgotten, and the first wheel made anew: the own grip on all, wheel " + std::to_string(w));
    }
    // The look at it faults: once, and the own grip goes back all the same
    even();
    undo::set(A, grip, num(0.3f)), frame();
    const int looks = g.calls;
    g.broken = 'w', frames(20), g.broken = 0;
    check(g.calls - looks == 1, "a look at the grip that faults isn't tried each frame", std::to_string(g.calls - looks));
    undo::stop(A, "a");
    check(all(2) && !g.bad, "and its own when the addon stops");
    // A wheel that can't be read just when it should go back
    even();
    undo::set(A, grip, num(0.3f)), frame();
    g.car[0].grip[1] = 0;
    undo::stop(A, "a");
    g.car[0].grip[1] = 0.3f;
    check(!all(2) && !g.bad, "not then, and ViceHook isn't asked to set it");
    frame(1.1);
    check(all(2), "but within a second");
    // Wheels with a grip of their own each: exactly those come back while ViceHook remembers them
    fresh();
    const std::string start = gameNow();
    undo::set(A, grip, num(0.3f)), undo::set(A, grip, num(0.4f)), undo::set(B, grip, num(0.5f)), frame();
    undo::stop(B, "b"), undo::stop(A, "a");
    check(gameNow() == start, "each wheel its own");
    undo::set(C, mass(0), num(5));
    const int sets = g.handlingSets;
    undo::unset(C, mass(0));
    check(g.handlingSets == sets, "a car whose grip nobody sets: no grip call");
    // B's grip faults after it's on, and then the one below is refused: the wheels still have B's, and ViceHook has forgotten nothing
    fresh();
    undo::set(A, grip, num(kUnlucky)), frame();
    g.unlucky = true, g.faultIn = 2, g.faultAfter = true;
    check(!survives([&] { undo::set(B, grip, num(4)); }) && !g.faultIn && g.car[0].grip[0] == 4, "it faults with the grip on");
    undo::stop(B, "b");
    check(gameNow() == start && undo::g_grips.empty() && !undo::count(A, Kind::Handling), "each wheel its own after a fault and a refusal too");
}

// The game's list of sirens has 32 places: a car is put on it once.
static void testSirenCalls() {
    fresh();
    undo::set(A, sirenOf(0), Value{}), undo::set(A, sirenOf(0), Value{}), undo::set(B, sirenOf(0), Value{}), undo::set(A, sirenOf(0), Value{});
    check(g.sirenOns == 1 && !g.sirenOffs, "repeats and a second addon: one call");
    undo::stop(A, "a");
    check(g.car[0].siren && g.sirenOns == 1 && !g.sirenOffs, "the one that comes back is on already");
    undo::stop(B, "b");
    check(!g.car[0].siren && g.sirenOffs == 1 && undo::g_sirens.empty(), "the last one goes: off, once");
    undo::set(C, sirenOf(0), Value{}), undo::unset(C, sirenOf(0));
    check(g.sirenOns == 2 && g.sirenOffs == 2, "on and off again");
    undo::set(C, sirenOf(0), Value{}), g.car[0].there = false, frame(1.1);
    check(undo::g_sirens.empty() && g.sirenOffs == 2 && !g.bad, "its car goes: forgotten without a call");

    for (int after = 0; after < 2; ++after) {
        fresh();
        g.faultIn = 1, g.faultAfter = after != 0;
        survives([] { undo::set(A, sirenOf(0), Value{}); });
        undo::set(B, sirenOf(0), Value{});
        check(g.car[0].siren && !g.bad, "a fault when it goes on: it's never put on twice");
        undo::stop(A, "a"), undo::stop(B, "b");
        check(!g.car[0].siren, "and off in the end");
    }
}

// An ambulance with its own siren on. In the game (2026-12-23) traffic no longer heard that siren once ours was off, and its own
// off and on again in one frame didn't bring it back.
static void testOwnSiren() {
    const auto heard = [](int c) { return g.car[c].siren || g.car[c].listed; };
    const char* const waits = "off once car", *const off = "off now for car";
    for (int after = 0; after < 2; ++after) {
        fresh();
        g.car[1].ownSiren(!after);
        undo::set(A, sirenOf(1), Value{}), undo::set(B, sirenOf(1), Value{});
        if (after) g.car[1].ownSiren(true);
        undo::stop(A, "a");
        check(g.car[1].real && heard(1) && !g.sirenAsks, "one stops: nothing is touched or asked");
        undo::stop(B, "b");
        check(!undo::used(nullptr, undo::Pool::ChangedCars) && undo::changes().empty() && undo::report(B).empty() && !undo::owns(B, Kind::SirenTraffic, 0), "ours goes: at once for everybody");
        check(logged(waits) == 1 && logged("(IS_VEHICLE_SIREN_ON 1)") == 1 && !logged(off), "one line says that it waits");
        const int asks = g.sirenAsks;
        frames(625);  // ten seconds
        check(g.car[1].real && heard(1) && !g.sirenOffs, "traffic still hears its own");
        check(g.sirenAsks - asks >= 35 && g.sirenAsks - asks <= 41, "looked at four times a second: " + std::to_string(g.sirenAsks - asks));
        g.car[1].ownSiren(false);
        frames(20);
        check(!heard(1) && g.sirenOffs == 1 && undo::g_sirens.empty(), "its own goes off: ours too");
        check(logged(waits) == 1 && logged(off) == 1 && logged("(IS_VEHICLE_SIREN_ON 0)") == 1, "and one line for that");
        frames(3, 1.1);
        const int calls = g.calls;
        frames(1000);
        check(g.calls == calls && !undo::g_busy && !g.sirenSets && !g.bad, "then nothing is looked at, and its own was never touched");
    }

    // Set again while it waits
    fresh();
    g.car[1].ownSiren(true);
    undo::set(A, sirenOf(1), Value{}), undo::unset(A, sirenOf(1)), frames(30);
    check(undo::set(B, sirenOf(1), Value{}) && g.sirenOns == 1 && !g.sirenOffs && undo::used(B, undo::Pool::ChangedCars) == 1, "taken over without a second call");
    int asks = g.sirenAsks;
    g.car[1].ownSiren(false);
    frames(200);
    check(g.car[1].siren && !g.sirenOffs && g.sirenAsks == asks, "and it no longer waits");
    for (int i = 0; i < 50; ++i) g.car[1].ownSiren(true), undo::unset(B, sirenOf(1)), frame(), undo::set(B, sirenOf(1), Value{});
    check(g.sirenOns == 1 && !g.sirenOffs && logged(waits) == 1, "again and again: no call, no more lines");
    g.car[1].ownSiren(false), undo::unset(B, sirenOf(1));
    check(!heard(1) && undo::g_sirens.empty() && g.sirenOffs == 1, "its own is off: ours goes at once");

    // A deleted car, and a loading screen
    fresh();
    g.car[1].ownSiren(true), g.car[2].ownSiren(true);
    undo::set(A, sirenOf(1), Value{}), undo::set(A, sirenOf(2), Value{}), undo::stop(A, "a");
    g.loading = true, frames(100);
    check(undo::g_sirens.size() == 2, "a loading screen: they still wait");
    g.loading = false, g.car[1].there = false, frames(20);
    check(undo::g_sirens.size() == 1 && !g.sirenOffs && !g.bad, "a car that's gone is forgotten, without a call");
    g.car[2].ownSiren(false), frames(20);
    check(!heard(2) && undo::g_sirens.empty(), "the other one goes off");
    fresh();
    undo::set(A, sirenOf(1), Value{}), g.loading = true, undo::stop(A, "a"), frames(20), g.loading = false, frames(20);
    check(!heard(1) && undo::g_sirens.empty() && !g.bad, "stopped in a loading screen: off after it");

    // Unloading
    for (int waiting = 0; waiting < 2; ++waiting) {
        fresh(), undo::start();
        g.car[1].ownSiren(true);
        undo::set(A, sirenOf(1), Value{});
        if (waiting) undo::unset(A, sirenOf(1)), frame();
        g_unloadHandler();
        check(!g.car[1].siren && g.sirenOffs == 1 && undo::g_sirens.empty() && !g.sirenSets, "unloading: off, or traffic would stop for it for good");
    }
    fresh();
    g.sirenNatives = false;
    g.car[1].ownSiren(true), undo::set(A, sirenOf(1), Value{}), undo::stop(A, "a");
    check(!g.car[1].siren && !g.bad && !logged("siren traffic: off"), "a game without that native: off at once");

    // Faults
    int wrong = 0;
    for (int n = 1; n < 6; ++n) for (int after = 0; after < 2; ++after) for (int late = 0; late < 2; ++late) {
        fresh();
        g.car[1].ownSiren(true);
        undo::set(A, sirenOf(1), Value{});
        if (late) undo::stop(A, "a"), g.car[1].ownSiren(false);
        g.faultIn = n, g.faultAfter = after != 0;
        if (!late) undo::stop(A, "a"), frames(60), g.car[1].ownSiren(false);
        frames(60);
        g.faultIn = 0;
        wrong += heard(1) || !undo::g_sirens.empty() || g.bad;
    }
    check(!wrong, "a fault anywhere in that: off in the end");
    fresh();
    g.car[1].ownSiren(true);
    undo::set(A, sirenOf(1), Value{}), undo::stop(A, "a");
    g.car[1].ownSiren(false), g.broken = 'q', frames(300);
    check(logged("a siren traffic change couldn't be undone: it faults") == 1 && undo::g_sirens.empty() && g.sirenOffs == 0, "always faults: given up, one line");
}

// The radio after our tune. In the game (2026-12-23): tuned in a car, out and in again, the addon stopped, and the radio stayed on
// a station that was gone.
static void testRadioBack() {
    const uint32_t mine = hashOf("my_fm"), wave = hashOf("radio_wave"), theirs = hashOf("theirs");
    const auto begin = [&] {
        fresh();
        undo::set(A, undo::station("my_fm"), fm("my_fm", "Mine", L"a", 7)), undo::set(A, kTune, tuneTo("my_fm"));
        frames(60);
        g.tunes.clear();
    };
    const auto tunes = [&](std::vector<uint32_t> want, const char* what) {
        std::string is;
        for (uint32_t t : g.tunes) is += (is.empty() ? "" : " ") + (t == mine ? "mine" : t == kOwnFm ? "own" : t == wave ? "wave" : std::to_string(t));
        check(g.tunes == want, std::string(what) + ": " + is);
    };
    fresh();
    const std::string start = gameNow();
    begin(), outAndIn(), undo::stop(A, "a");
    check(g.wish == mine && !stationAt(mine), "out and in again, then stopped: ViceHook can't give it back");
    frames(300);
    check(g.plays == kOwnFm && gameNow() == start, "the station from before is back");
    tunes({0, kOwnFm}, "with one tune");
    check(logged("was still on station") == 1 && !undo::g_busy, "one line, and nothing more to look after");
    // ViceHook took ours for the car's own, so the next undo brings it back, and so does its unload
    undo::set(B, kTune, tuneTo("radio_wave")), frames(60), undo::unset(B, kTune), frames(300);
    check(g.plays == kOwnFm, "the next tune, undone: back again");
    untune(), frames(20), newKerosene(), undo::start(), frames(300);
    check(g.plays == kOwnFm, "an Insert reload after it: the next Kerosene does it again");
    otherCar(theirs), g.tunes.clear(), newKerosene(), undo::start(), frames(300);
    check(!marked() && g.plays == theirs, "in another car: the mark goes");
    tunes({0}, "and its station is left alone");

    begin(), undo::stop(A, "a"), frames(300);
    check(g.plays == kOwnFm && !marked() && !undo::g_busy, "without getting out: ViceHook gives it back");
    tunes({0}, "no tune of ours");

    begin(), outAndIn(), playerPicks(wave), undo::stop(A, "a"), frames(300);
    check(g.plays == wave, "the player picked another: it stays");
    tunes({0}, "without a tune");
    begin(), outAndIn(), undo::stop(A, "a"), frames(10), playerPicks(wave), frames(300);
    check(g.plays == wave, "picked just after the stop: it stays too");
    tunes({0}, "without a tune");

    for (int shows = 0; shows < 2; ++shows) {
        begin(), outAndIn(), g.radio = false, g.footShows = shows != 0, undo::stop(A, "a"), frames(2000);
        tunes({0}, "on foot at the stop: not yet");
        const int calls = g.calls;
        frames(500);
        check(g.calls == calls && undo::g_busy, "it waits");
        g.radio = true, frames(300);
        check(g.plays == kOwnFm && !undo::g_busy, "back in the car: done");
        tunes({0, kOwnFm}, "with one tune");
    }
    begin(), g.radio = false, undo::stop(A, "a"), frames(300), otherCar(wave), g.radio = true, frames(300);
    check(g.plays == wave && !marked(), "in another car after it: that one's station stays");

    // Tuned in one car, and in another after it
    begin(), otherCar(wave), frames(60), undo::set(A, kTune, tuneTo("theirs")), frames(60), outAndIn(), undo::stop(A, "a"), frames(300);
    check(g.plays == wave, "the car that the player is in gets its own back");
    // Two stations of ours after each other
    begin(), outAndIn(), undo::set(A, kTune, tuneTo("theirs")), frames(60), undo::unset(A, kTune), frames(300);
    check(g.plays == kOwnFm, "a tune over the first one: not back on the first");
    // Never tuned: the player picked it, and then it went
    fresh();
    undo::set(A, undo::station("my_fm"), fm("my_fm", "Mine", L"a", 7)), frames(60), playerPicks(mine), frames(60), undo::stop(A, "a"), frames(300);
    check(g.plays == kOwnFm, "the player was on a station that went: on the one from before");
    // Another addon tunes before it's looked at
    begin(), outAndIn(), undo::stop(A, "a"), undo::set(B, kTune, tuneTo("radio_wave")), g.tunes.clear(), frames(300);
    check(g.plays == wave && g.tunes.empty(), "another addon's tune: left alone");
    undo::stop(B, "b"), frames(300);
    check(g.plays == kOwnFm, "and when that one goes: the one from before");

    // Two addons on one station, one stops
    fresh();
    undo::set(B, undo::station("my_fm"), fm("my_fm", "Theirs", L"b", 3)), undo::set(A, undo::station("my_fm"), fm("my_fm", "Mine", L"a", 7));
    undo::set(B, kTune, tuneTo("my_fm")), undo::set(A, kTune, tuneTo("my_fm")), frames(60), g.tunes.clear();
    undo::stop(A, "a"), frames(300);
    tunes({mine}, "two on one station, one stops: one tune");
    check(g.plays == mine && stationAt(mine)->name == "Theirs", "and it's the other's");

    // It can't be tuned: the station from before is gone, or it faults
    begin(), outAndIn(), g.stations.erase(g.stations.begin() + 3), undo::stop(A, "a"), frames(2000);
    check(g.tunes.size() == 6 && logged("couldn't be put back on") == 1 && !undo::g_busy, "a few tries, then one line");
    begin(), outAndIn(), undo::stop(A, "a"), g.broken = 'u', frames(2000), g.broken = 0;
    check(!undo::g_busy && g.wish == mine, "always faults: given up");
    for (char what : std::string("an")) {
        begin(), outAndIn(), undo::stop(A, "a"), g.broken = what, frames(300), g.broken = 0, frames(300);
        check(g.plays == kOwnFm && logged("faulted") == 1, std::string("a look that faults: later ") + what);
    }

    // The mark holds as many as are remembered
    fresh();
    for (int i = 0; i < 100; ++i) {
        const std::string id = "fm" + std::to_string(i);
        undo::set(A, undo::station(id.c_str()), fm(id.c_str(), "x", L"a", 7)), undo::set(A, kTune, tuneTo(id.c_str())), undo::unset(A, undo::station(id.c_str()));
    }
    const std::vector<uint32_t> ours = undo::g_radio.ours;
    newKerosene(), undo::start();
    check(ours.size() == 32 && ours.back() == hashOf("fm99") && undo::g_radio.ours == ours && undo::g_radio.before == kOwnFm, "a hundred stations: the last 32, and the next Kerosene knows them");

    // Anything in any order. Whenever it comes to rest, the radio is where the player or the car has it
    int wrong = 0, rests = 0, backs = 0;
    for (uint32_t seed = 1; seed <= 400; ++seed) {
        fresh(), undo::start();
        uint32_t x = seed * 2654435761u;
        const auto rnd = [&x](uint32_t n) { return x ^= x << 13, x ^= x >> 17, x ^= x << 5, x % n; };
        const char* const ids[] = {"one_fm", "two_fm", "radio_wave"};
        for (int step = 0; step < 60; ++step) {
            const Owner o = rnd(2) ? A : B;
            const uint32_t i = rnd(2);
            switch (rnd(9)) {
            case 0: undo::set(o, undo::station(ids[i]), fm(ids[i], o == A ? "a" : "b", L"a", 7)); break;
            case 1: undo::unset(o, undo::station(ids[i])); break;
            case 2: case 3: undo::set(o, kTune, tuneTo(ids[rnd(3)])); break;
            case 4: undo::unset(o, kTune); break;
            case 5: outAndIn(); break;
            case 6: undo::clear(o); break;
            case 7: g.radio = !g.radio; break;
            case 8:  // an Insert reload: ViceHook takes the stations and its tune back
                g.fiber = false, g_unloadHandler(), g.fiber = true;
                for (size_t n = g.stations.size(); n-- > 0;) if (g.stations[n].whose == 2) { if (g.hold.on && g.hold.to == g.stations[n].hash) untune(); g.stations.erase(g.stations.begin() + int(n)); }
                untune(), newKerosene(), undo::start();
                break;
            }
            frames(int(rnd(40)));
        }
        undo::clear(A), undo::clear(B);
        g.radio = true, frames(400), ++rests;
        backs += logged("was still on station") > 0;
        if (g.plays != kOwnFm || g.wish != kOwnFm || undo::g_busy || g.bad) ++wrong, printf("      seed %u: on %08X\n", seed, g.plays);
    }
    check(!wrong && backs > 100, "any order: the station from before is back (" + std::to_string(backs) + " of " + std::to_string(rests) + " by a tune of ours)");
}

// The game drops markers by itself, as when a save loads.
static void testVanished() {
    fresh();
    undo::setShare(undo::Pool::Markers, 2);
    const int one = undo::marker(A, Vector3{}, 0), two = undo::markerOn(A, car(0), 0);
    frame(1.1);
    check(undo::count(A, Kind::Marker) == 2, "both there: both stay");
    g.markers.erase(one);
    check(undo::marker(A, Vector3{}, 0) && !undo::owns(A, Kind::Marker, one), "one vanished: its place is free at once");
    g.markers.erase(two), frame(1.1);
    check(!undo::owns(A, Kind::Marker, two) && undo::g_kept.empty(), "by itself within a second, and nobody waits for it to go");
    const int calls = g.calls;
    frames(10, 1.1);
    check(g.calls == calls && !logged("kept map marker"), "not asked for again, no line");
    g.keepNext = 3;
    const int kept = undo::marker(B, Vector3{}, 0);
    undo::remove(B, Kind::Marker, kept);
    g.markers.erase(kept), frame(1.1);
    check(undo::g_kept.empty() && !logged("kept map marker"), "nor one that the game kept at first");

    const int off = undo::marker(B, Vector3{}, 0);
    g.markers.erase(off);
    check(undo::remove(B, Kind::Marker, off) && undo::g_kept.empty(), "its owner removes one that vanished: done");

    // Its id given again before anybody looked: the marker is the new owner's alone
    const int first = undo::marker(A, Vector3{}, 0);
    g.markers.erase(first), g.nextId = first;
    check(undo::marker(B, Vector3{}, 0) == first && undo::owns(B, Kind::Marker, first) && !undo::owns(A, Kind::Marker, first), "a vanished one's id again: it isn't the old owner's");
    undo::stop(A, "a");
    check(g.markers.count(first) == 1, "whose stop leaves it");

    // A new one: the game may not know it for a moment
    fresh();
    const int young = undo::marker(A, Vector3{}, 0);
    const auto was = g.markers;
    undo::g_next = 0, g.markers.clear(), frame(0.5);
    check(undo::owns(A, Kind::Marker, young), "a marker just made isn't dropped by mistake");
    g.markers = was, frames(3, 1.1);
    check(undo::owns(A, Kind::Marker, young) && g.markers.count(young), "and stays");
    fresh();
    g.blipNative = false;
    const int blind = undo::marker(A, Vector3{}, 0);
    frames(3, 1.1);
    check(undo::owns(A, Kind::Marker, blind) && !g.bad, "a game without the native: not asked");
}

// An addon may set all of its values in each frame.
static void testInPlace() {
    // A loading screen: nothing is there, and then it is again
    fresh();
    undo::set(A, mass(0), num(5)), undo::set(A, field(0, kGrip), num(9)), undo::set(A, sirenOf(0), Value{});
    const int m = undo::markerOn(A, car(0), 0);
    g.loading = true, frames(3, 1.1), g.loading = false, frames(3, 1.1);
    check(undo::count(A, Kind::Handling) == 2 && undo::g_grips.size() == 1 && undo::owns(A, Kind::Marker, m), "a loading screen: a car that's missing isn't gone");
    undo::stop(A, "a");
    check(g.car[0].now[0] == 100 && g.car[0].grip[3] == g.car[0].gripStock[3] && !g.car[0].siren && g.markers.empty(), "so all of it goes back after it");

    fresh();
    undo::set(B, mass(0), num(1)), undo::set(A, mass(0), num(2)), undo::set(A, field(0, 1), num(3)), undo::set(A, field(1, 2), num(4));
    const undo::Entry* where = &undo::g_list[1];
    check(undo::set(A, mass(0), num(5)) && g.car[0].now[0] == 5 && where->value.f[0] == 5 && undo::onTop(A, mass(0)), "the top's own: changed where it is");
    check(!undo::set(A, mass(0), num(-1)) && where->value.f[0] == 5 && g.car[0].now[0] == 5, "refused: the old value is back");
    undo::unset(A, field(1, 2));
    check(undo::set(B, mass(0), num(6)) && undo::onTop(B, mass(0)) && undo::set(A, mass(0), num(7)) && undo::onTop(A, mass(0)), "the one below comes to the top as before");
    undo::unset(A, mass(0));
    check(g.car[0].now[0] == 6, "with its value");

    // Refusals: one look a frame at what's gone
    fresh();
    undo::setShare(undo::Pool::Bones, 2);
    undo::set(A, undo::boneTurn(ped(0), 1), num(1)), undo::set(A, undo::boneTurn(ped(1), 1), num(1));
    int asked = g_asked;
    for (int i = 0; i < 128; ++i) undo::set(A, undo::boneTurn(ped(2), 1), num(1));
    check(g_asked - asked == 128 + 3, "128 refusals in a frame: the player and the two that are listed are looked at once");
    frame(), asked = g_asked;
    undo::set(A, undo::boneTurn(ped(2), 1), num(1));
    check(g_asked - asked == 1 + 3, "and again in the next");
}

// Kerosene plays a station's songs, not ViceHook: which folder ViceHook gets, and when they stop
static void testSongs() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("kero_undo_songs_" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(dir);
    std::ofstream(dir / "a.mp3") << "x";
    fresh();
    g_radioFound = true, songs::g_looked = false;
    const uint32_t hash = hashOf("my_fm");
    const auto on = [](bool is) { const uint32_t s = is ? 1 : 2; memcpy(g_radioIs + 0x200, &s, 4), g_radioIs[0x3D7] = is; };
    on(true);
    check(undo::set(A, undo::station("my_fm"), fm("my_fm", "Mine", dir.c_str())) && stationAt(hash) && stationAt(hash)->path != dir.wstring() && !fs::exists(stationAt(hash)->path), "ViceHook gets a station without songs");
    frames(20);
    check(g.sounds.empty(), "nobody is on it: silent");
    playerPicks(hash), frames(20);
    check(g.sounds.size() == 1, "picked on the wheel: its song plays");
    frames(200);
    check(g.sounds.size() == 1, "and goes on");
    g_heard.clear(), undo::loudness(0.25f);
    check(g_heard == "volume 0.25 ", "Addon Sound Volume is for stations too");
    undo::loudness(1);
    on(false), frames(1);
    check(g.sounds.empty(), "switched off: it stops");
    on(true), frames(2);
    check(g.sounds.size() == 1, "and on again");
    check(undo::set(A, undo::station("my_fm"), fm("my_fm", "Other", dir.c_str())) && g.sounds.empty() && stationAt(hash)->name == "Other", "made anew: the old song stops");
    playerPicks(hash), frames(20);
    check(g.sounds.size() == 1, "and it plays again");
    // KERO Radio's own loudness and order, and songs that come and go while it plays.
    const auto plays = [] { return songs::g_stations.front().songs.at(songs::g_at).path; };
    check(songs::count(hash) == 1 && songs::count(1) == 0, "how many songs");
    const uint64_t one = songs::look(dir.wstring());
    std::ofstream(dir / "0.mp3") << "x", std::ofstream(dir / "b.mp3") << "x", std::ofstream(dir / "no.txt") << "x";
    check(one && songs::look(dir.wstring()) != one && !songs::look((dir / "none").wstring()), "new songs are seen; a folder that isn't there has none");
    songs::reread(hash, dir.wstring());
    check(songs::count(hash) == 3 && g.sounds.size() == 1 && plays() == (dir / "a.mp3").wstring() && songs::g_at == 1, "two more songs: the one that plays goes on, in its new place");
    g_heard.clear(), songs::own(hash, 0.5f, false), undo::loudness(0.25f);
    check(g_heard == "volume 0.5 volume 0.5 ", "its own loudness, whatever the addons' is");
    undo::loudness(1);
    songs::own(hash, 0.5f, true);
    check(songs::count(hash) == 3 && songs::g_at == 0 && plays() == (dir / "a.mp3").wstring() && g.sounds.size() == 1, "shuffled: the one that plays goes on, the others come after it");
    songs::own(hash, 0.5f, false);
    check(songs::g_at == 1 && plays() == (dir / "a.mp3").wstring(), "by name again: still that one");
    fs::remove(dir / "a.mp3"), songs::reread(hash, dir.wstring());
    check(g.sounds.empty() && songs::count(hash) == 2, "its file is gone: it stops");
    frames(2);
    check(g.sounds.size() == 1 && plays() == (dir / "0.mp3").wstring(), "and the first one plays");
    // KERO Radio goes on with its next song; the others start at their first.
    on(false), frames(2), on(true), frames(2);
    check(plays() == (dir / "b.mp3").wstring(), "off and on again: the next song");
    on(false), frames(2), on(true), frames(2);
    check(plays() == (dir / "0.mp3").wstring(), "and after the last one the first");
    songs::own(hash, 0.5f, true);
    bool twice = false;
    std::wstring last = plays();
    for (int i = 0; i < 60; ++i) {
        frames(1, 12), g.sounds.clear(), frames(2);  // it's over, after long enough
        twice = twice || plays() == last, last = plays();
    }
    check(!twice && songs::count(hash) == 2, "shuffled: never the same song twice in a row");
    songs::own(0, 1, false);
    std::ofstream(dir / "a.mp3") << "x";
    undo::stop(A, "a"), frames(1);
    check(g.sounds.empty() && !songs::any() && !stationAt(hash), "the addon stops: the song and the station go");
    frames(5, 1.1);

    fresh();
    songs::g_looked = false, g_radioFound = false, songs::g_players = nullptr;
    check(undo::set(A, undo::station("my_fm"), fm("my_fm", "Mine", dir.c_str())) && stationAt(hash)->path == dir.wstring() && !songs::any(), "a game build where the radio isn't found: ViceHook plays them");
    fresh();
    std::error_code ec;
    fs::remove_all(dir, ec);
}
// With VISE's ViceHook.dll a station that's removed keeps its place on the wheel, one of the game's own (#614)
static void testVise() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("kero_undo_vise_" + std::to_string(GetCurrentProcessId()));
    const std::wstring one = (dir / "one").wstring(), two = (dir / "two").wstring();
    fs::create_directories(one), fs::create_directories(two);
    std::ofstream(fs::path(one) / "a.mp3") << "x", std::ofstream(fs::path(two) / "b.mp3") << "x", std::ofstream(fs::path(two) / "c.mp3") << "x";
    const uint32_t on = 1;
    memcpy(g_radioIs + 0x200, &on, 4), g_radioIs[0x3D7] = 1;
    const auto begin = [](bool vise, bool plays = true) {
        fresh();
        g.vise = vise, g_radioFound = plays, songs::g_looked = false, songs::g_players = nullptr;
        songs::g_stations.clear(), songs::g_hearing = 0, songs::g_sound = 0;
    };
    const auto is = [](size_t places) { return g.places.size() == places; };

    // KERO Radio's and an addon's
    for (const Owner o : {K, A}) {
        const std::string whose = o == K ? "KERO Radio: " : "an addon's: ", id = o == K ? "radio_kerosene" : "radio_x.fm";
        const Key key = undo::station(id.c_str());
        const uint32_t hash = hashOf(id.c_str());
        const auto value = [&](const char* name, const std::wstring& path, uint64_t icon) { return fm(id.c_str(), name, path.c_str(), icon); };
        begin(true);
        check(undo::set(o, key, value("One", one, 77)) && stationAt(hash) && songs::count(hash) == 1 && is(1), whose + "the icon is refused, the station stays");
        check(!fs::exists(stationAt(hash)->path), whose + "VISE gets a folder that isn't there");
        bool ok = true;
        for (int i = 0; i < 10; ++i) {
            const int calls = g.radioCalls;
            undo::unset(o, key);
            ok = ok && stationAt(hash) && !songs::any() && undo::g_stations.empty() && !undo::onTop(o, key);
            ok = ok && undo::set(o, key, value("One", one, 77)) && songs::count(hash) == 1 && g.radioCalls == calls;
        }
        check(ok && is(1), whose + "10 times off and on: one place", std::to_string(g.places.size()));
        check(logged("took no icon") == 1 && logged("takes the place of one of the game's") == 1 && logged("is used again") == 10 && !logged("didn't remove"), whose + "the log says so, the icon once");

        playerPicks(hash), frames(20);
        check(g.sounds.size() == 1, whose + "picked on the wheel: its song plays");
        int calls = g.radioCalls;
        check(undo::set(o, key, value("One", one, 78)) && g.radioCalls == calls + 1 && undo::set(o, key, value("One", one, 0)) && g.radioCalls == calls + 1 && is(1) && g.sounds.size() == 1, whose + "another icon, then none: it's asked for, no more, and the song goes on");
        check(undo::set(o, key, value("One", two, 0)) && g.radioCalls == calls + 1 && is(1) && songs::count(hash) == 2 && g.sounds.empty(), whose + "another folder: its songs, the same place");
        frames(2);
        check(g.sounds.size() == 1 && undo::set(o, key, value("One", two, 0)) && g.sounds.size() == 1, whose + "they play, and the same again does nothing");
        check(undo::set(o, key, value("Two", two, 0)) && is(2) && g.places.back() == "Two" && stationAt(hash)->name == "Two" && songs::count(hash) == 2, whose + "another name: made anew");
        undo::unset(o, key);
        check(undo::set(o, key, value("Two", one, 5)) && is(2) && songs::count(hash) == 1, whose + "off, and on with another folder: the same place");
        undo::unset(o, key);
        check(undo::set(o, key, value("Three", one, 0)) && is(3) && stationAt(hash)->name == "Three" && undo::g_places.size() == 1, whose + "off, and on under another name: a new one");
        undo::unset(o, key);
        check(undo::set(o, key, value("Three", one, 0)) && is(3), whose + "which is kept as well");

        // An Insert reload: VISE drops the stations of a plugin that goes
        g.fiber = false, undo::unload(), g.stations.pop_back(), g.fiber = true;
        const std::vector<std::string> was = g.places;
        newKerosene();
        check(undo::set(o, key, value("Three", one, 77)) && g.places.size() == was.size() + 1, whose + "a reload: one more place");
        undo::unset(o, key), undo::set(o, key, value("Three", one, 77));
        check(g.places.size() == was.size() + 1, whose + "and only one");
    }

    // The player listens to it: off puts the radio back, on again leaves a player who's still on it there
    const Key key = undo::station("my_fm");
    const uint32_t hash = hashOf("my_fm");
    const Value value = fm("my_fm", "Mine", one.c_str(), 77);
    begin(true);
    undo::set(A, key, value), frames(20), playerPicks(hash), frames(20), undo::clear(A), frames(1);
    check(g.sounds.empty() && stationAt(hash), "the addon stops: silent at once");
    frames(5, 1.1);
    check(g.plays == kOwnFm, "and the radio is on the station from before");
    undo::set(A, key, value), playerPicks(hash), frames(20), undo::unset(A, key), undo::set(A, key, value), frames(5, 1.1);
    check(g.plays == hash && g.sounds.size() == 1 && is(1), "off and on at once: it plays on");
    undo::set(A, kTune, tuneTo("my_fm")), undo::unset(A, key);
    check(!undo::count(A, Kind::RadioTune) && !onAir() && !undo::set(A, kTune, tuneTo("my_fm")) && !onAir(), "a tune to it goes with it, and there's none to one that's off");

    // Two on one station
    begin(true);
    undo::set(B, key, value), undo::set(A, key, fm("my_fm", "Mine", two.c_str(), 0)), undo::stop(A, "a");
    check(is(1) && songs::count(hash) == 1 && undo::onTop(B, key), "two on one station, one stops: the other's songs, in the same place");
    undo::stop(B, "b");
    check(is(1) && !songs::any() && undo::g_stations.empty(), "both stop");

    // A fault in each call: at the most the add's own place is lost
    for (int in = 1; in <= 2; ++in) for (const bool after : {false, true}) {
        begin(true);
        g.faultIn = in, g.faultAfter = after;
        survives([&] { undo::set(A, key, value); });
        g.faultIn = 0;
        undo::unset(A, key);
        for (int i = 0; i < 5; ++i) undo::set(A, key, value), undo::unset(A, key);
        check(g.places.size() <= (in == 1 && after ? 2u : 1u) && undo::set(A, key, value) && songs::count(hash) == 1, "a fault in call " + std::to_string(in) + ": one place all the same", std::to_string(g.places.size()));
    }

    // ViceHook would play the songs: only taking it off makes it silent
    begin(true, false);
    check(undo::set(A, key, value) && stationAt(hash)->path == one && is(1), "VISE plays the folder: the icon doesn't matter there either");
    const int calls = g.radioCalls;
    check(undo::set(A, key, fm("my_fm", "Mine", one.c_str(), 78)) && undo::set(A, key, fm("my_fm", "Mine", one.c_str(), 0)) && g.radioCalls == calls + 1 && is(1), "nor another one, or none");
    undo::unset(A, key);
    check(!stationAt(hash) && undo::g_places.empty(), "off: it's removed");

    // The real ViceHook, with VISE's vise_core.dll beside it
    wchar_t system[MAX_PATH];
    GetSystemDirectoryW(system, MAX_PATH);
    fs::copy_file(fs::path(system) / "version.dll", dir / "vise_core.dll");
    const HMODULE core = LoadLibraryW((dir / "vise_core.dll").c_str());
    check(core && GetModuleHandleW(L"vise_core.dll") == core, "a vise_core.dll is loaded");
    begin(false);
    for (const Owner o : {K, A}) {
        check(undo::set(o, key, value) && stationAt(hash)->icon == 77 && songs::any(), "the real ViceHook: added with its icon");
        undo::unset(o, key);
        check(!stationAt(hash) && !songs::any() && undo::g_places.empty(), "off: it's removed");
        g.noIcons = true;
        check(!undo::set(o, key, value) && !stationAt(hash) && !songs::any() && undo::g_stations.empty(), "its icon is refused: taken back");
        g.noIcons = false;
    }
    check(!logged("VISE"), "and no word of VISE");
    if (core) FreeLibrary(core);

    fresh();
    songs::g_looked = false, g_radioFound = false, songs::g_players = nullptr;
    std::error_code ec;
    fs::remove_all(dir, ec);
}
static void testRadio() {
    fresh();
    const std::string start = gameNow();
    check(undo::set(A, kTune, tuneTo("radio_wave")) && marked(), "tuned, and the process is marked");
    check(!undo::set(B, kTune, tuneTo("no_such_fm")) && onAir() == hashOf("radio_wave") && undo::onTop(A, kTune), "refused: ViceHook untuned already, so the old one is tuned again");
    undo::unset(A, kTune);
    check(!onAir() && marked(), "untuned; the mark stays until the radio is seen on another station");
    frames(3, 1.1);
    check(!marked() && !undo::g_busy, "seen");
    check(!undo::set(B, kTune, tuneTo("no_such_fm")) && !onAir() && !marked(), "refused with none before: no mark");
    frames(3, 1.1);
    check(!undo::g_busy && g.tunes == std::vector<uint32_t>{hashOf("radio_wave"), hashOf("no_such_fm"), hashOf("radio_wave"), 0, hashOf("no_such_fm"), 0}, "and no tune that wasn't asked for");

    // The player picked another station since
    fresh();
    undo::set(A, kTune, tuneTo("radio_wave")), undo::set(B, kTune, tuneTo("radio_wave")), g.tunes.clear();
    undo::tuneOver(B);
    check(undo::onTop(A, kTune) && marked() && g.tunes.empty(), "one that's over goes, the other one's stays");
    playerPicks(hashOf("radio_other")), undo::tuneOver(A), frames(5, 1.1);
    check(!undo::onTop(A, kTune) && !marked() && !undo::g_busy && g.tunes.empty(), "the last one: no mark, and the player's radio isn't touched");
    fresh();

    // Take over: same id
    undo::set(A, undo::station("MY_fm"), fm("MY_fm", "One", L"a", 7)), undo::set(C, kTune, tuneTo("my_fm"));
    int calls = g.calls;
    check(undo::set(B, undo::station("my_fm"), fm("my_fm", "One", L"a", 8)) && g.calls == calls + 1 && stationAt(hashOf("my_fm"))->icon == 8, "only the icon is another: only the icon is called");
    check(undo::set(B, undo::station("my_fm"), fm("my_fm", "Two", L"b", 9)), "another station with the id");
    const RadioStation* s = stationAt(hashOf("my_fm"));
    check(s && s->name == "Two" && s->path == L"b" && s->icon == 9 && onAir() == hashOf("my_fm"), "its name, folder and icon, and the radio is on it again");
    g.unlucky = true;
    check(!undo::set(A, undo::station("my_fm"), fm("my_fm", "Unlucky", L"c", 1)), "the add is refused");
    s = stationAt(hashOf("my_fm"));
    check(s && s->name == "Two" && s->icon == 9 && onAir() == hashOf("my_fm") && undo::onTop(B, undo::station("my_fm")), "the old one is back, icon and tune too");
    undo::stop(B, "b");
    s = stationAt(hashOf("my_fm"));
    check(s && s->name == "One" && s->icon == 7 && onAir() == hashOf("my_fm"), "B stops: A's again");
    check(undo::set(A, undo::station("my_fm"), fm("my_fm", "One", L"a", 0)) && stationAt(hashOf("my_fm"))->icon == 5, "icon 0: Symphony FM's again");
    undo::stop(A, "a");
    check(!stationAt(hashOf("my_fm")) && !onAir() && !undo::count(C, Kind::RadioTune), "the station goes: the tune to it as well");
    check(gameNow() == start, "all as it was");
    calls = g.radioCalls;
    check(!undo::set(C, undo::station("radio_wave"), fm("radio_wave", "x", L"")) && !undo::set(C, undo::station("theirs"), fm("theirs", "x", L"")), "the game's or another plugin's id: refused");
    check(gameNow() == start && g.radioCalls == calls + 2, "and left alone");

    // An Insert reload with a tune on, and the next Kerosene
    undo::set(C, kTune, tuneTo("radio_wave"));
    newKerosene();
    g.fiber = false;  // too early
    undo::start();
    frame();
    check(marked() && onAir(), "not yet");
    frames(2, 1.1);
    g.fiber = true;
    frame(1.1);
    check(!onAir(), "the next Kerosene gives the radio its own choice back");
    calls = g.radioCalls;
    frames(2, 1.1);
    check(!marked(), "and the mark goes");
    frames(5, 1.1);
    check(g.radioCalls == calls, "once");
    newKerosene(), undo::start(), frames(3, 1.1);
    check(g.radioCalls == calls, "no mark: nothing to do");
    SetEnvironmentVariableA("KEROSENE_RADIO_TUNED", "1");
    g.fiber = false, newKerosene(), undo::start(), frames(20, 1.1);
    check(g.radioCalls == calls + 5 && logged("own choice back") == 1, "a few tries, then one line");
    g.fiber = true, newKerosene(), undo::start();
    undo::set(C, kTune, tuneTo("radio_wave"));
    frames(3, 1.1);
    check(onAir() == hashOf("radio_wave"), "a new tune before that isn't taken off");
}

static void testPreset() {
    fresh();
    const std::string start = gameNow();
    undo::set(A, kSlot, preset("night", 0.4f, 0.5f));
    check(g.strength == 0.4f && g.puts == 1, "put on, with its strength");
    frames(40);
    undo::set(B, kSlot, preset("drunk", 0.7f)), frames(5);
    undo::stop(B, "b");
    check(shown() == hashOf("night") && g.strength == 0.4f && g.clears == 0, "the one below comes back, no clear between");
    frames(20);
    undo::stop(A, "a");
    check(gameNow() == start && g.clears == 1, "one clear, and the strength is 1");
    frames(200);

    // Before the index is known
    fresh();
    undo::set(A, kSlot, preset("night"));
    undo::unset(A, kSlot);
    frames(5);
    check(!shown() && gameNow() == start, "cleared before the index was known");

    // A name the game doesn't have
    undo::set(A, kSlot, preset("night", 0.4f)), frames(15);
    g_logs.clear();
    check(undo::set(B, kSlot, preset("nonsense", 0.9f)), "taken: nobody knows yet");
    frames(9);
    check(undo::onTop(B, kSlot), "9 frames: still waiting");
    frame();
    check(!undo::count(B, Kind::PicturePreset) && undo::onTop(A, kSlot) && shown() == hashOf("night") && g.strength == 0.4f && logged("no picture preset") == 1, "10 frames: dropped, one line, the one below back");
    undo::unset(A, kSlot);
    undo::set(B, kSlot, preset("nonsense", 0.9f)), frames(12);
    check(!undo::count(B, Kind::PicturePreset) && gameNow() == start, "with none below: the game's own, strength 1");
    g.lagNext = 30;
    undo::set(B, kSlot, preset("drunk", 1.f, 1.f)), frames(50);
    check(undo::onTop(B, kSlot), "one that fades in has its fade's time");
    undo::unset(B, kSlot);

    // The fade goes by the game's time: a look in slow motion isn't taken for a name the game doesn't have
    for (const float speed : {1.f, 0.5f, 0.1f}) {
        fresh(), g.fades = true, g.speed = speed;
        undo::set(A, kSlot, preset("night", 1.f, 2.f));
        frames(int(1.9f / 0.016f / speed));
        check(undo::preset(A) == undo::Preset::Waiting && g.puts == 1 && !logged("no picture preset"), "it fades in, at speed " + std::to_string(speed));
        frames(int(0.2f / 0.016f / speed) + 2);
        check(undo::preset(A) == undo::Preset::On && g.puts == 1, "and is on, put on once");
        undo::set(B, kSlot, preset("nonsense", 1.f, 1.f)), frames(int(1.6f / 0.016f / speed) + 12);
        check(!undo::count(B, Kind::PicturePreset) && logged("no picture preset") == 1, "a wrong name is still found out");
        undo::unset(A, kSlot), frames(10);
    }
    fresh(), g.fades = true, g.speed = 0;
    undo::set(A, kSlot, preset("night", 1.f, 1.f)), frames(3000);
    check(undo::preset(A) == undo::Preset::Waiting && g.puts == 1 && !logged("no picture preset"), "a frozen game: it waits");

    // Its own strength is there first, and never 0: the game would never end the fade
    fresh();
    undo::set(A, kSlot, preset("night", 0.f)), frames(20);
    check(g.putAt > 0 && g.putAt < 0.01f && undo::preset(A) == undo::Preset::On, "strength 0 is nearly 0");
    undo::set(B, kSlot, preset("drunk", 0.8f, 1.f));
    check(g.putAt == 0.8f, "the new one's strength, not the old one's");

    // A mission's look on top of it: not on
    fresh();
    undo::set(A, kSlot, preset("night")), frames(20);
    check(undo::preset(A) == undo::Preset::On, "on");
    mission(true), frames(100);
    check(undo::preset(A) == undo::Preset::Waiting, "a mission's own is on in its place: waiting");
    mission(false);
    fresh();

    // One right after another: the first one's index can still show for a moment
    fresh();
    g.lagNext = 1;
    undo::set(A, kSlot, preset("night"));
    g.lagNext = 4;
    undo::set(A, kSlot, preset("drunk"));
    frames(30);
    undo::unset(A, kSlot);
    check(!shown(), "the first one's index isn't taken for the second's");

    // Quick changes back and forth: a right name isn't taken for a wrong one
    fresh();
    undo::set(A, kSlot, preset("night")), undo::set(A, kSlot, preset("drunk")), frames(4);
    undo::set(B, kSlot, preset("night")), undo::set(C, kSlot, preset("drunk")), frames(40);
    check(undo::onTop(C, kSlot) && shown() == hashOf("drunk") && !logged("no picture preset"), "three changes within a few frames");

    // A mission's
    fresh();
    mission(true);
    check(!undo::set(A, kSlot, preset("night")) && shown() == kMissionMod && g.strength == 1 && !undo::count(A, Kind::PicturePreset), "a mission's is on: an addon's is refused");
    check(undo::set(K, kSlot, preset("rain", 0.8f, 1.f)) && shown() == hashOf("rain"), "Kerosene's goes over it, as always");
    frames(100);
    check(undo::set(A, kSlot, preset("night", 0.4f)), "over Kerosene's an addon's may go");
    frames(20), mission(true);
    check(!undo::set(B, kSlot, preset("drunk")), "a mission's over ours: refused as well");
    const int puts = g.puts;
    frames(5, 1.1);
    check(g.puts == puts && shown() == kMissionMod, "the addon's waits");
    mission(false), frame(1.1);
    check(shown() == hashOf("night") && g.strength == 0.4f, "the mission's went: the addon's is back");
    frames(20), mission(true);
    undo::unset(K, kSlot), undo::stop(A, "a");
    check(shown() == kMissionMod, "stopped meanwhile: the mission's stays");
    mission(false), frames(2, 1.1);
    check(gameNow() == start, "and after it the strength is 1");
    undo::set(B, kSlot, preset("night", 0.4f)), frames(20);
    mission(true), undo::set(K, kSlot, preset("rain", 0.8f)), frames(20), mission(true);
    undo::unset(K, kSlot);
    check(shown() == kMissionMod, "the one below doesn't go over a mission's");
    mission(false), frame(1.1);
    check(shown() == hashOf("night"), "but comes back after it");
    // It's known by its index: a mission's in the first frames isn't taken for it
    frames(20), mission(false), frame(1.1);
    mission(true), frames(3);
    check(!undo::g_slot.sure, "a mission's index isn't taken for a known preset's");
    mission(false), frames(3, 1.1), undo::stop(B, "b");
    check(gameNow() == start, "all as it was");

    // An Insert reload while a mission's is over an addon's: the next Kerosene gives the strength back
    fresh(), undo::start();
    undo::set(A, kSlot, preset("night", 0.4f)), frames(20);
    check(marked(kStrong), "an addon's strength: the process is marked");
    mission(true), g_unloadHandler();
    check(shown() == kMissionMod && g.strength == 0.4f && marked(kStrong), "unloading under a mission's: left to the next one");
    newKerosene(), undo::start(), frames(3, 1.1);
    check(g.strength == 0.4f && shown() == kMissionMod, "not while the mission's is on");
    mission(false), frames(2, 1.1);
    check(gameNow() == start && !marked(kStrong), "after it the strength is 1, and the mark is gone");
    frames(3, 1.1);
    check(!undo::g_busy, "then there's nothing to look after");
    undo::set(A, kSlot, preset("night", 0.4f)), frames(20), mission(true), g_unloadHandler(), newKerosene(), undo::start();
    undo::set(K, kSlot, preset("rain", 0.8f)), frames(3, 1.1);
    check(g.strength == 0.8f && !marked(kStrong), "Rain's own strength comes first: nothing to give back");
    // Unload Kerosene stops the addons, and from then on main.cpp only calls tick
    fresh();
    undo::set(A, kSlot, preset("night", 0.4f)), frames(20), mission(true);
    g.keepNext = 1, undo::marker(A, Vector3{}, 0);
    undo::stop(A, "a"), mission(false), frames(5, 1.1);
    check(gameNow() == start && !undo::g_busy, "stopped under a mission's: ticks alone finish it");

    // A mission's that came before ours was sure, for a preset the game has shown before
    for (int late = 0; late < 2; ++late) {
        fresh();
        undo::set(A, kSlot, preset("night")), frames(20), undo::unset(A, kSlot), frames(20);
        undo::set(A, kSlot, preset("night")), mission(true), frames(late ? 500 : 60);
        check(!undo::g_slot.sure && !undo::set(B, kSlot, preset("drunk")) && shown() == kMissionMod, "never sure: a mission's is a mission's all the same");
        undo::stop(A, "a");
        check(shown() == kMissionMod, "and stays when ours stops");
        mission(false), frames(2, 1.1);
        check(gameNow() == start, "after it all is as it was");
    }
    // A name the game doesn't have over ours, which stops meanwhile: ours still goes
    fresh();
    undo::set(A, kSlot, preset("night")), frames(20), undo::set(A, kSlot, preset("nonsense")), frames(30);
    check(!undo::count(A, Kind::PicturePreset) && gameNow() == start, "a wrong name in ours' place: ours is cleared with it");
    undo::set(A, kSlot, preset("night")), frames(20), undo::set(K, kSlot, preset("nonsense")), undo::unset(A, kSlot), frames(60), undo::unset(K, kSlot);
    check(!shown(), "Kerosene's too");

    // The index of one that's cleared can go on showing
    fresh();
    g.clearLag = 3;
    undo::set(A, kSlot, preset("night", 0.4f)), frames(20), undo::stop(A, "a");
    check(g.mod == hashOf("night") && undo::set(B, kSlot, preset("drunk")), "right after a clear: its index isn't a mission's");
    undo::unset(B, kSlot);
    check(undo::set(B, kSlot, preset("drunk")), "nor after one that was never sure");
    frames(30);
    check(undo::g_slot.sure && undo::g_slot.index == 12, "and isn't taken for the new one's");
    undo::unset(B, kSlot), undo::set(B, kSlot, preset("drunk")), frame(), undo::unset(B, kSlot), frames(30);
    check(gameNow() == start, "the same one again, and off before its index was gone: nothing stays");
    undo::set(B, kSlot, preset("night")), frame(), undo::unset(B, kSlot), frames(2), undo::set(C, kSlot, preset("hail")), frames(30);
    check(undo::g_slot.sure && undo::g_slot.index == 3290, "one after another, faster than the index");
    undo::unset(C, kSlot), frames(2), mission(true);
    check(!undo::set(B, kSlot, preset("drunk")), "a mission's right after a clear has another index: refused");
    mission(false), frames(30);
    undo::set(B, kSlot, preset("drunk")), frames(30), undo::unset(B, kSlot), frames(30), g.mod = hashOf("drunk");
    check(!undo::set(C, kSlot, preset("night")), "a quarter of a second later the same index is somebody else's");
    mission(false), g_time += 1;
    undo::set(B, kSlot, preset("drunk")), frames(5, 0.5), undo::unset(B, kSlot), frames(2, 0.5);
    g.mod = hashOf("drunk");  // slow frames: the time is over, the frames aren't
    check(undo::set(C, kSlot, preset("night")), "at a low frame rate it's counted in frames");
    fresh();
    g.clearLag = 8;
    undo::set(A, kSlot, preset("night")), frames(20), undo::unset(A, kSlot), frames(6, 0.01);
    check(g.mod == hashOf("night") && undo::set(B, kSlot, preset("drunk")), "at a high one in time");
    fresh();
    g.clearLag = 3;
    undo::set(A, kSlot, preset("night")), frames(30), undo::unset(A, kSlot), g.lagNext = 6, undo::set(A, kSlot, preset("night")), frames(4);
    check(g.mod == 0, "cleared, and the same one again isn't there yet");
    undo::unset(A, kSlot), frames(30);
    check(gameNow() == start, "off in between: it doesn't come after all");
    undo::set(A, kSlot, preset("drunk")), undo::unset(A, kSlot), g.lagNext = 2, undo::set(B, kSlot, preset("hail")), frames(12);
    check(g.mod == hashOf("hail") && !undo::g_slot.sure, "a new one shows, but may still be the one before");
    undo::unset(B, kSlot), frames(30);
    check(gameNow() == start, "off right then: cleared all the same");

    // Kerosene's: a wrong name over a mission's, and quick changes back to the one that shows
    fresh();
    mission(true), undo::set(K, kSlot, preset("nonsense")), frames(60), undo::unset(K, kSlot);
    check(shown() == kMissionMod, "Kerosene's never showed: the mission's stays");
    fresh();
    g.lagNext = 1;
    undo::set(K, kSlot, preset("night")), undo::set(K, kSlot, preset("rain")), frame(), undo::set(K, kSlot, preset("hail")), undo::set(K, kSlot, preset("rain")), frames(60);
    check(undo::g_slot.sure && undo::g_slot.index == 3282, "Rain, Snow, Rain at once: its index is known in the end");

    // Rain and Snow
    fresh();
    undo::set(K, kSlot, preset("hail", 0.6f, 1.f)), frames(3), undo::unset(K, kSlot);
    check(!shown() && g.strength == 0.6f && g.clears == 1, "Kerosene's cleared as today: one clear, its strength left");
    undo::set(K, kSlot, preset("nonsense")), frames(200);
    check(undo::onTop(K, kSlot) && !logged("no picture preset"), "Kerosene's own is never dropped");
    undo::unset(K, kSlot);
    g.puts = 0, undo::set(K, kSlot, preset("rain")), frames(20);
    g.mod = 0, frames(5, 1.1);
    check(g.puts == 1, "Kerosene's isn't put back here: weather.cpp does that");
    g_noCalls = true;
    check(undo::set(K, kSlot, preset("rain")) && !undo::set(A, kSlot, preset("night")), "an old ViceHook: Rain works, an addon's is off");
    g.nativeThere = false;
    check(!undo::set(K, kSlot, preset("hail")) && !g.bad, "a game without the native: refused");
}

static void testUnload() {
    fresh();
    undo::start();
    check(g_unloadHandler != nullptr, "start registers the unload handler");
    const std::string start = gameNow();
    oneOfEverything(A);
    undo::set(K, kSlot, preset("rain", 1)), undo::set(B, kSlot, preset("night", 0.4f)), undo::set(B, mass(0), num(7)), undo::set(B, sirenOf(0), Value{}), undo::set(B, sirenOf(1), Value{}), undo::set(B, kTune, tuneTo("radio_wave"));
    frames(15);
    g.fiber = false, g.radioCalls = g.puts = g.resets = 0, g_logs.clear();
    g_unloadHandler();
    check(g.car[0].now[0] == 100 && g.car[0].grip[0] == g.car[0].gripStock[0] && g.resets == 1 && g.vars.empty() && g.markers.empty() && g.sounds.empty() && !g.bone[0].on && !g.car[0].siren && !g.car[1].siren && !g.bad, "unloading: what can be undone is");
    check(!shown() && g.puts == 0 && g.strength == 1, "the preset is cleared, nothing goes back on below it");
    check(!g.radioCalls && g_logs.empty(), "no radio call, no log line");
    check(marked(), "the radio's mark stays for the next Kerosene");
    check(!undo::set(B, mass(0), num(7)) && !undo::marker(B, Vector3{}, 0) && !undo::set(B, sirenOf(0), Value{}) && !undo::set(K, kSlot, preset("rain")) && g.car[0].now[0] == 100, "every set is refused from here on");
    // ViceHook drops the station itself; then the next Kerosene
    g.stations.pop_back(), g.fiber = true;
    newKerosene(), undo::start(), frames(3, 1.1);
    check(gameNow() == start && !marked(), "after the reload: all as it was");

    fresh(), undo::start();
    undo::set(K, kSlot, preset("rain")), frames(5), g_unloadHandler();
    check(!shown(), "Kerosene's own preset is cleared too");
    fresh(), undo::start();
    undo::set(A, kSlot, preset("night")), frames(5), mission(true), g_unloadHandler();
    check(shown() == kMissionMod, "a mission's isn't");
}

static void testFaults() {
    // Wherever a call faults, stopping the addon leaves the game as it was
    int faults = 0, wrong = 0;
    for (int n = 1; n < 120; ++n)
        for (int after = 0; after < 2; ++after) {
            fresh();
            undo::set(B, undo::station("my_fm"), fm("my_fm", "Theirs", L"b", 3)), undo::set(B, kTune, tuneTo("my_fm")), undo::set(B, mass(0), num(5)), undo::set(B, kSlot, preset("night", 0.4f));
            undo::set(B, sirenOf(0), Value{}), undo::set(B, valueOf("weather.frozen"), num(1));
            undo::show(B, message(Kind::Objective, "B's")), undo::show(B, message(Kind::Prompt, "B's"));
            frames(5);
            const std::string before = gameNow();
            const int on = undo::markerOn(A, car(1), 0);
            g.faultIn = n, g.faultAfter = after != 0;
            survives([on] {
                undo::set(A, sirenOf(0), Value{}), undo::set(A, sirenOf(1), Value{}), undo::moveMarker(A, on, place(5));
                undo::set(A, undo::station("my_fm"), fm("my_fm", "Mine", L"a", 9)), undo::set(A, kTune, tuneTo("radio_wave"));
                undo::set(A, mass(0), num(6)), undo::set(A, field(0, kGrip), num(6)), undo::set(A, undo::boneTurn(ped(0), 5), num(6)), undo::set(A, undo::boneMove(ped(0), 5), moveBy(0.6f));
                undo::set(A, undo::pictureValue(5), num(6)), undo::set(A, kSlot, preset("drunk", 0.6f));
                undo::set(A, valueOf("weather.frozen"), num(1)), undo::set(A, valueOf("ped.move_speed", ped(0)), num(2)), undo::set(A, valueOf("ped.move_speed", ped(0)), num(0.5f));
                for (const char* words : {"one", "two"}) for (Kind k : kMessages) undo::show(A, message(k, words));
                undo::show(A, onButton(1, kButtonB, "elsewhere")), undo::hide(A, Kind::Objective, 0);
            });
            undo::stop(A, "a");  // no guard round it, as in the game: a fault that leaves it ends this program
            faults += g.faultIn == 0;
            g.faultIn = 0;
            frames(30);
            if (gameNow() != before) ++wrong, printf("      call %d, %s: %s\n   want %s\n", n, after ? "after" : "before", gameNow().c_str(), before.c_str());
        }
    check(faults > 80 && !wrong, "a fault in any call: the way back is known (" + std::to_string(faults) + " faults)");

    // And one in the stop itself: all of it is done when stop returns
    wrong = 0;
    for (int n = 1; n < 40; ++n)
        for (int after = 0; after < 2; ++after) {
            fresh();
            const std::string before = gameNow();
            oneOfEverything(A);
            frames(20);
            g.faultIn = n, g.faultAfter = after != 0;
            undo::stop(A, "a");
            if (after) frames(6, 1.1);  // a marker that went before its fault is asked for again
            g.faultIn = 0;
            if (gameNow() != before || logged("it faults")) ++wrong, printf("      stop, call %d, %s: %s\n", n, after ? "after" : "before", gameNow().c_str());
        }
    check(!wrong, "one fault anywhere in a stop: done again at once, nothing is left");
}

// What of oneOfEverything is still in the game: a letter each, those of Faults.
static std::string leftOver() {
    std::string s;
    if (g.car[0].now[0] != g.car[0].stock[0] || g.car[0].now[1] != g.car[0].stock[1] || g.car[0].grip[0] != g.car[0].gripStock[0]) s += 'h';
    for (const Bone& b : g.bone) if (b.on) s += b.turn && b.move ? "tm" : b.turn ? "t" : "m";
    if (!g.vars.empty()) s += 'v';
    if (!g.markers.empty()) s += 'k';
    if (!g.sounds.empty()) s += 's';
    if (g.stations.size() != 4) s += 'r';
    if (onAir()) s += 'u';
    if (shown()) s += 'c';
    if (g.strength != 1) s += 'g';
    if (g.car[0].siren) s += 'q';
    if (!g.line.empty()) s += 'O';
    if (!g.prompts.empty()) s += 'P';
    for (const auto& b : g.boxes) if (b.first.first == 7) s += 'H';
    if (!g.subtitles.empty()) s += 'S';
    for (const auto& b : g.boxes) if (b.first.first != 7) s += 'N';
    if (!g.pages.empty()) s += 'A';
    if (!valuesNow().empty()) s += 'V';
    if (!gunsNow().empty()) s += 'W';
    return s;
}
// A call that faults each time: it never leaves undo.cpp (nothing here is guarded), and the rest is undone all the same.
static void testBroken() {
    const std::string all = "htmvksrucgqOPHSNAVW";
    for (char what : all) {
        fresh();
        oneOfEverything(A);
        if (what == 'u') undo::set(A, kTune, tuneTo("radio_wave"));  // a station of ours that goes takes its tune along
        frames(20);
        std::string first = leftOver();
        check(first.size() == all.size(), "one of everything is in the game: " + first);
        g.broken = what;
        undo::stop(A, "a");
        const std::string want = what == 'c' ? "cg" : std::string(1, what);  // the strength goes with the preset
        check(leftOver() == want, std::string("always faults: ") + what + ", left: " + leftOver());
        check(logged("couldn't be undone: it faults") == (what == 'h' ? 3 : what == 'k' ? 2 : 1) && undo::g_todo.empty(), std::string("given up, one line for each: ") + what);
        const int calls = g.calls;
        frames(200);
        check(g.calls - calls < 40, std::string("and not tried each frame: ") + what);
    }
    // Everyone at once, and one thing taken off by its owner
    fresh();
    oneOfEverything(A), undo::set(B, undo::boneTurn(ped(1), 3), num(1)), undo::set(B, undo::pictureValue(5), num(1));
    g.broken = 'v';
    check(undo::unset(B, undo::pictureValue(5)) && logged("a picture value couldn't be undone") == 1, "unset: gone from the list, given up in the game, a line");
    undo::allAddons();
    check(leftOver() == "v", "allAddons: only what faults is left: " + leftOver());

    // What tick asks
    for (char what : std::string("peikugbodjyl")) {
        fresh();
        const std::string start = gameNow();
        undo::start();
        oneOfEverything(A);
        if (what == 'k') g.markers.begin()->second = 1, undo::remove(A, Kind::Marker, g.markers.begin()->first);
        if (what == 'u') undo::g_untune = 5;
        if (what == 'g') frames(20), mission(true), undo::unset(A, kSlot), mission(false);
        g.broken = what, g_logs.clear();
        const int before = g.calls - g.gripReads, reads = g.gripReads;
        frames(2000);
        check(g.gripReads - reads <= 2000, "one look at the car's grip each frame, no more");
        check(g.calls - g.gripReads - before < 250, std::string("a fault in what tick asks, not each frame: ") + what);
        std::set<std::string> said;
        int lines = 0;
        for (const std::string& l : g_logs) if (has(l, "fault")) ++lines, said.insert(l);
        check(lines && lines == int(said.size()), std::string("said once for each thing: ") + what);
        g.broken = 0;
        undo::stop(A, "a"), frames(6, 1.1);
        if (what == 'k') g.markers.clear();  // it was let go
        check(gameNow() == start, std::string("and all goes back after it: ") + what);
    }
}

// Who called Body Shape's stub: with ViceHook's hook (or more) between the game and it, as while a bone is changed.
static uintptr_t g_code = 0, g_stub = 0, g_stubEnd = 0, g_imageEnd = 0;
static bool g_found = false;
static CONTEXT g_ctx;
__declspec(noinline) static void inStub() {
    RtlCaptureContext(&g_ctx);
    g_found = bodyshape::gameCaller(g_ctx, g_stub, g_stubEnd, g_code, g_imageEnd);
}
static void testCaller() {
    uint8_t* const at = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    check(at != nullptr, "memory for the code");
    if (!at) return;
    // Each part: push rbx; push rsi; push rdi; sub rsp,20h; its own registers; mov rax,next; call rax; add rsp,20h; pops; ret
    static RUNTIME_FUNCTION rf[8];
    const uint8_t unwind[12] = {1, 7, 4, 0, 7, 0x32, 3, 0x70, 2, 0x60, 1, 0x30};
    memcpy(at + 0xF00, unwind, sizeof unwind);
    uintptr_t next = uintptr_t(&inStub), ret = 0;
    constexpr int kParts = 7;  // 0 the stub, 1..5 hooks on top, 6 the game's
    for (int i = 0; i < kParts; ++i) {
        uint8_t* p = at + i * 0x100;
        auto put = [&p](std::initializer_list<uint8_t> b) { for (uint8_t x : b) *p++ = x; };
        put({0x53, 0x56, 0x57, 0x48, 0x83, 0xEC, 0x20});
        for (uint8_t reg : {uint8_t(0xBB), uint8_t(0xBE), uint8_t(0xBF)}) put({reg, uint8_t(0x10 * i + (reg & 0xF)), 0, 0, 0});  // mov ebx/esi/edi
        put({0x48, 0xB8}), memcpy(p, &next, 8), p += 8;
        put({0xFF, 0xD0});
        ret = uintptr_t(p);
        put({0x48, 0x83, 0xC4, 0x20, 0x5F, 0x5E, 0x5B, 0xC3});
        rf[i].BeginAddress = DWORD(i * 0x100), rf[i].EndAddress = DWORD(p - at), rf[i].UnwindData = 0xF00;
        next = uintptr_t(at + i * 0x100);
    }
    check(RtlAddFunctionTable(rf, kParts, DWORD64(at)) != FALSE, "its unwind data");
    g_stub = uintptr_t(at), g_stubEnd = g_stub + 0x100;
    for (int hooks = 0; hooks <= 5; ++hooks) {
        // the game's part calls the one below it, HOOKS of them away from the stub
        const uintptr_t to = uintptr_t(at + hooks * 0x100);
        memcpy(at + 6 * 0x100 + 7 + 15 + 2, &to, 8);
        FlushInstructionCache(GetCurrentProcess(), at, 0x1000);
        g_code = uintptr_t(at + 6 * 0x100), g_imageEnd = g_code + 0x100, g_found = false;
        reinterpret_cast<void (*)()>(g_code)();
        const bool right = g_found && g_ctx.Rip == ret && g_ctx.Rbx == 0x6B && g_ctx.Rsi == 0x6E && g_ctx.Rdi == 0x6F;
        if (hooks <= 4) check(right, "the game's call and its registers, with hooks between: " + std::to_string(hooks));
        else check(!g_found, "five are too many: not found");
    }
    g_stub = g_stubEnd = 1;
    reinterpret_cast<void (*)()>(g_code)();
    check(!g_found, "not called through the stub: not found");
    RtlDeleteFunctionTable(rf);
    VirtualFree(at, 0, MEM_RELEASE);
}

static void testSlow() {
    fresh();
    undo::set(A, undo::station("quick"), fm("quick", "Quick", L"a", 7));
    check(!logged("held the game up"), "a quick change: no line");
    g_stationTakes = 1.5;
    undo::set(A, undo::station("slow"), fm("slow", "Slow", L"a", 7));
    g_stationTakes = 0;
    check(logged("setting a radio station held the game up for 1500 ms") == 1 && logged("held the game up") == 1, "a slow one: one line, with what and how long");
    undo::clear(A);
    check(logged("held the game up") == 1, "undone quickly: no more lines");
}
static void testIdle() {
    fresh();
    undo::start();
    undo::set(A, mass(0), num(5)), undo::marker(A, Vector3{}, 0), undo::stop(A, "a");
    frames(3, 1.1);
    const int calls = g.calls;
    size_t allocs = g_allocs;
    for (int i = 0; i < 10000; ++i) undo::tick(g_time += 0.016);
    bool none = g_allocs == allocs;  // before the texts below, which allocate
    check(g.calls == calls && none && !undo::g_busy, "nothing recorded: no call and no allocation");
    undo::set(B, mass(0), num(5)), undo::marker(B, Vector3{}, 0), undo::set(B, undo::pictureValue(5), num(6));
    frames(3, 1.1);
    allocs = g_allocs;
    for (int i = 0; i < 10000; ++i) undo::tick(g_time += 0.016);
    none = g_allocs == allocs;
    check(g.calls == calls + 4 && none, "something recorded: no allocation either, and no call but the looks at the car and the marker");
    g_noCalls = true;
    check(!undo::set(C, mass(0), num(5)) && !undo::marker(C, Vector3{}, 0) && !undo::sound(C, L"a", Vector3{}, 1, 1, false), "an older ViceHook: refused");
    check(!undo::set(C, sirenOf(0), Value{}) && !undo::markerOn(C, car(0), 0) && !undo::moveMarker(B, g.markers.begin()->first, Vector3{}), "siren traffic and moves too");
}

static uint32_t g_seed = 20261223;
static uint32_t rnd(uint32_t n) {
    g_seed ^= g_seed << 13, g_seed ^= g_seed >> 17, g_seed ^= g_seed << 5;
    return (g_seed >> 3) % n;
}
static bool chance(uint32_t oneIn) { return rnd(oneIn) == 0; }

// ---- the game's own messages
static void testObjective() {
    const auto say = [](const char* words, float seconds = 0) { return message(Kind::Objective, words, seconds); };
    fresh();
    check(undo::show(A, say("go")) && g.line == "go" && undo::says(A, say("go")) && !undo::says(B, say("go")), "an objective is on the line");
    check(!undo::says(A, say("stop")) && !undo::says(A, say("go", 5)), "other words or another time aren't the same");
    check(undo::show(A, say("stop")) && g.line == "stop" && g.shows == 2 && undo::count(A, Kind::Objective) == 1, "other words take its place");
    check(undo::show(B, say("B")) && g.line == "B" && undo::onTop(B, undo::objective()), "the last addon wins");
    undo::Info i = undo::info(A, Kind::Objective, 0);
    check(i.up && i.covered && !i.inGame && undo::poll(A, Kind::Objective, 1) == 0, "the other one is covered");
    int shows = g.shows;
    check(undo::show(A, say("ticker")) && g.line == "B" && g.shows == shows && undo::says(A, say("ticker")), "covered and changed: it stays covered, and the game isn't asked");
    undo::hide(B, Kind::Objective, 0);
    i = undo::info(A, Kind::Objective, 1);
    check(g.line == "ticker" && i.up && !i.covered && i.inGame == 1 && i.left == 0, "the last one goes: the one before is back, with its new words");
    undo::hide(A, Kind::Objective, 1);
    check(g.line.empty() && undo::poll(A, Kind::Objective, 0) == -1 && !undo::info(A, Kind::Objective, 0).up && !g.bad, "hidden");

    // The game's own
    fresh();
    g.line = "mission";
    check(!undo::show(A, say("go")) && !g.shows && !g.bad && !undo::count(A, Kind::Objective) && g.line == "mission", "the game's own is on: refused without a call");
    g.line.clear();
    undo::show(B, say("B")), undo::show(A, say("A"));
    g.line = "mission", shows = g.shows;
    frames(10, 1.1);
    check(g.line == "mission" && g.shows == shows && undo::info(A, Kind::Objective, 0).inGame == 0, "it comes over ours: left alone");
    check(undo::show(A, say("newer")) && undo::says(A, say("newer")) && g.line == "mission" && g.shows == shows, "new words are kept for later");
    check(!undo::show(C, say("C")) && !undo::count(C, Kind::Objective), "another addon's first one is refused");
    g.line.clear(), frame(1.1);
    check(g.line == "newer", "the game's goes: ours is back with the new words");
    g.line = "mission", undo::show(A, say("short", 2)), g_time += 3;
    check(!undo::show(A, say("late")), "one whose time was over is a first one: refused");
    undo::show(A, say("A")), undo::hide(A, Kind::Objective, 0), frames(3, 1.1);
    check(g.line == "mission" && undo::onTop(B, undo::objective()), "hidden meanwhile: the game's stays, and the one below waits too");
    g.line.clear(), frame(1.1);
    check(g.line == "B" && !g.bad, "it goes: ours is back at the next look");
    g.line = "mission";
    undo::stop(B, "b");
    check(g.line == "mission" && !logged("refused"), "stopped: the game's is never cleared");

    // Dropped by the game: put on again, less and less often
    fresh();
    undo::show(A, say("go"));
    g.line.clear(), frames(3, 1.1);
    check(g.line.empty(), "a line that was dropped at once isn't put on again at once");
    frames(3, 1.1);
    check(g.line == "go" && g.shows == 2, "after 5 seconds it is");
    for (int n = 0; n < 600; ++n) g.line.clear(), frame(1.1);
    check(g.shows < 2 + 20, "a game that never keeps it isn't asked all the time: " + std::to_string(g.shows));
    check(logged("undo: the game dropped an objective: put on again") == 1 && g_logs.size() == 1, "and that's said once");
    fresh();
    undo::show(A, say("go")), g.loading = true, g.line.clear();
    frames(10, 1.1);
    check(g.shows == 1 && undo::says(A, say("go")), "nothing is done in a loading screen");
    g.loading = false, frame(1.1);
    check(g.line == "go", "and it's back after it");

    // Can't be read, refused, its time
    fresh();
    g.lineReads = false;
    check(!undo::show(A, say("go")) && !g.shows, "a line that can't be read: refused");
    g.lineReads = true, undo::show(A, say("go")), g.lineReads = false;
    undo::hide(A, Kind::Objective, 0);
    check(g.line == "go" && undo::g_busy, "hidden while it can't be read");
    g.lineReads = true, frames(3, 1.1);
    check(g.line.empty() && !undo::g_busy, "cleared as soon as it can");
    undo::show(A, say("go")), g.refuses = "O";
    check(!undo::show(A, say("no")) && g.line == "go" && undo::says(A, say("go")) && !undo::show(B, say("no")) && !undo::count(B, Kind::Objective), "refused: nothing changed");
    g.refuses.clear();
    undo::show(B, say("short", 3));
    i = undo::info(B, Kind::Objective, 0);
    check(i.left > 2.9f && i.left <= 3, "the time that's left");
    g_time += 3;
    check(undo::poll(B, Kind::Objective, 0) == -1 && !undo::says(B, say("short", 3)) && !undo::info(B, Kind::Objective, 0).up, "over: it says so at once");
    frame(1.1);
    check(g.line == "go" && !undo::count(B, Kind::Objective), "and the one below is back");
    undo::show(B, say("covered", 3)), undo::show(A, say("top", 0)), undo::show(B, say("new", 2)), undo::hide(A, Kind::Objective, 0), undo::show(A, say("top"));
    g_time += 3;
    check(undo::show(B, say("again")) && g.line == "again", "one whose time was over while covered is a first one again");
    check(!g.bad, "no call that ViceHook would log");
}

static std::string promptOf(uint32_t action) {  // all the game has on this button
    std::string s;
    for (const auto& p : g.prompts) if (p.second.action == action) s += (s.empty() ? "" : "+") + p.second.text;
    return s;
}
static void pressButton(uint32_t action) { for (const auto& p : g.prompts) if (p.second.action == action) g.pressed.insert(p.first); }
static void testPrompts() {
    const Key a = undo::prompt(kButtonA), b = undo::prompt(kButtonB);
    fresh();
    check(undo::show(A, onButton(1, kButtonA, "open")) && undo::show(A, onButton(2, kButtonB, "leave")) && promptOf(kButtonA) == "open" && promptOf(kButtonB) == "leave", "two prompts: a choice");
    check(undo::show(A, onButton(1, kButtonA, "close")) && promptOf(kButtonA) == "close", "a new text: the old one is taken away");
    int shows = g.shows;
    check(undo::show(A, onButton(1, kButtonA, "close", 60)) && g.shows == shows && undo::info(A, Kind::Prompt, 1).left > 59, "only another time: the game isn't asked");
    g.refuses = "P";
    check(!undo::show(A, onButton(1, kButtonA, "no")) && promptOf(kButtonA) == "close" && !undo::show(A, onButton(3, 77, "no")) && undo::count(A, Kind::Prompt) == 2, "refused: the old one stays, nothing new is listed");
    g.refuses.clear();
    check(undo::poll(A, Kind::Prompt, 0) == 0 && undo::poll(A, Kind::Prompt, 3) == -1, "up, and none in place 3");
    pressButton(kButtonB);
    check(undo::poll(A, Kind::Prompt, 0) == 2 && undo::poll(A, Kind::Prompt, 2) == 2 && undo::poll(A, Kind::Prompt, 1) == 0, "a press gives its place");
    pressButton(kButtonA);
    check(undo::poll(A, Kind::Prompt, 0) == 1, "two at once: the lowest place");
    frame();
    check(undo::poll(A, Kind::Prompt, 0) == 0, "only in its own frame");

    // Two addons on a button
    check(undo::show(B, onButton(1, kButtonA, "B")) && promptOf(kButtonA) == "B" && !undo::onTop(A, a), "one button: the last addon's shows alone");
    pressButton(kButtonA);
    check(undo::poll(A, Kind::Prompt, 1) == 0 && undo::poll(B, Kind::Prompt, 0) == 1, "a press is only told to the one that shows");
    shows = g.shows;
    check(undo::show(A, onButton(1, kButtonA, "covered")) && g.shows == shows && promptOf(kButtonA) == "B", "covered and changed: it stays covered");
    undo::stop(B, "b");
    check(promptOf(kButtonA) == "covered" && undo::onTop(A, a), "the other one goes: back with its new text");

    // A call that faults leaves the old words on
    undo::g_list[size_t(undo::topOf(a))].value.name = "after a fault";
    frames(8, 1.1);
    check(promptOf(kButtonA) == "after a fault" && !logged("dropped"), "the list has other words than the game: put right");

    // Another control for a place
    check(!undo::show(A, onButton(1, kButtonB, "no")) && promptOf(kButtonB) == "leave", "the control of its other place: refused");
    check(undo::show(A, onButton(1, 77, "special")) && promptOf(77) == "special" && promptOf(kButtonA).empty() && undo::count(A, Kind::Prompt) == 2, "another control: the old one's goes");
    g.refuses = "P";
    check(!undo::show(A, onButton(1, 78, "no")) && promptOf(77) == "special", "refused: it stays on the one from before");
    g.refuses.clear();
    undo::hide(A, Kind::Prompt, 2);
    check(promptOf(kButtonB).empty() && !undo::onTop(A, b) && promptOf(77) == "special", "one place hidden");
    undo::hide(A, Kind::Prompt, 0), frames(3, 1.1);
    check(g.prompts.empty() && undo::g_buttons.empty() && !undo::g_busy && !g.bad, "all hidden: nothing left to look after");

    // Dropped by the game (a load does that)
    fresh();
    undo::show(A, onButton(1, kButtonA, "open"));
    g.prompts.clear(), frames(3, 1.1);
    check(g.prompts.empty() && !undo::info(A, Kind::Prompt, 0).inGame && undo::poll(A, Kind::Prompt, 0) == 0, "dropped at once: not made again at once");
    frames(3, 1.1);
    check(promptOf(kButtonA) == "open" && undo::info(A, Kind::Prompt, 0).inGame == 1, "after 5 seconds it is");
    shows = g.shows;
    for (int n = 0; n < 600; ++n) g.prompts.clear(), frame(1.1);
    check(g.shows - shows < 20, "a game that never keeps it isn't asked all the time: " + std::to_string(g.shows - shows));
    check(logged("undo: the game dropped a button prompt: put on again") == 1 && g_logs.size() == 1, "and that's said once");
    g.refuses = "P", shows = g.shows, g.prompts.clear();
    frames(600, 1.1);
    check(g.shows - shows < 20 && undo::count(A, Kind::Prompt) == 1, "nor one that refuses it");
    g.refuses.clear(), frames(60, 1.1);
    check(promptOf(kButtonA) == "open", "and it's back in the end");
    // Refused on the way back
    undo::show(B, onButton(1, kButtonA, "B")), g.refuses = "P";
    undo::hide(B, Kind::Prompt, 0);
    check(g.prompts.empty() && undo::count(A, Kind::Prompt) == 1, "the one below is refused: nobody's is left on, and it waits");
    g.refuses.clear(), frames(7, 1.1);
    check(promptOf(kButtonA) == "open", "until it's taken");
    // The game counts from the start again after a load
    g.nextPrompt = g.prompts.begin()->first, g.prompts.clear();
    frames(7, 1.1);
    check(promptOf(kButtonA) == "open", "made again with the number it had: it isn't taken for the old one and deleted");
    undo::show(A, onButton(1, kButtonA, "short", 2)), g_time += 2;
    pressButton(kButtonA);
    check(undo::poll(A, Kind::Prompt, 1) == -1, "its time is over: no press any more");
    frames(3, 1.1);
    check(g.prompts.empty() && !undo::g_busy && !g.bad, "and it goes");
}

static std::string boxesOf(int type) {
    std::string s;
    for (const auto& b : g.boxes) if (b.first.first == type) s += (s.empty() ? "" : "+") + b.second.text;
    return s;
}
static void testBoxes() {
    fresh();
    undo::Message m = message(Kind::Hint, "press H");
    m.title = "Help";
    check(undo::show(A, m) && boxesOf(7) == "press H" && g.boxes.begin()->second.title == "Help" && undo::says(A, m), "a hint with a title");
    m.title.clear();
    check(!undo::says(A, m) && undo::show(A, m) && g.boxes.size() == 1 && g.boxes.begin()->second.title.empty(), "without one: it takes the first one's place");
    undo::Info i = undo::info(A, Kind::Hint, 0);
    check(i.up && i.inGame == 1 && !i.covered && i.left > 9.9f && undo::poll(A, Kind::Hint, 1) == 0, "it's up");
    g.refuses = "H";
    check(!undo::show(A, message(Kind::Hint, "no")) && boxesOf(7) == "press H" && undo::says(A, m), "refused: the old one stays");
    g.refuses.clear();
    check(undo::show(B, message(Kind::Hint, "B")) && g.boxes.size() == 2, "another addon's is another one");
    undo::hide(A, Kind::Hint, 0);
    check(boxesOf(7) == "B" && undo::poll(A, Kind::Hint, 0) == -1, "hidden: only its own");

    check(undo::show(A, message(Kind::Subtitle, "hey", 30)) && g.subtitles.count(0x80000001) && undo::info(A, Kind::Subtitle, 0).inGame == -1, "a subtitle: its handle keeps its bits, and it can't be asked about");
    check(undo::show(A, message(Kind::Subtitle, "you", 1.5f)) && g.subtitles.size() == 1 && g.subtitles.begin()->second.text == "you", "a new one takes its place");
    g_time += 1.5, frame(1.1);
    check(!undo::count(A, Kind::Subtitle) && undo::poll(A, Kind::Subtitle, 0) == -1, "and its time ends");

    // Notices: three places
    fresh();
    for (const char* t : {"1", "2", "3"}) check(undo::show(A, notice(0, t)), "a notice in a free place");
    check(boxesOf(4) == "1+2+3" && undo::says(A, notice(0, "2")) && undo::says(A, notice(2, "2")) && !undo::says(A, notice(1, "2")) && !undo::says(A, notice(0, "2", VH_NOTICE_TOAST)), "place 0 is any, and the look counts");
    check(undo::show(A, notice(0, "4")) && boxesOf(4) == "2+3+4" && undo::says(A, notice(1, "4")), "all full: the oldest one's place");
    check(undo::show(A, notice(2, "5")) && boxesOf(4) == "3+4+5" && undo::show(A, notice(0, "6")) && boxesOf(4) == "4+5+6", "a place of its own, then the oldest again");
    undo::hide(A, Kind::Notice, 2);
    check(boxesOf(4) == "4+6" && undo::show(A, notice(0, "7")) && undo::says(A, notice(2, "7")), "a place that's free is taken first");
    check(undo::report(A) == "3 notices" && is(changeOf(A, Kind::Notice), 3, 0), "three notices are three");
    // The same number is another message in another kind or look
    fresh();
    undo::show(A, message(Kind::Hint, "hint")), undo::show(A, notice(1, "tip")), undo::show(A, notice(2, "toast", VH_NOTICE_TOAST)), undo::marker(A, Vector3{}, 0);
    check(undo::count(A, Kind::Hint) == 1 && undo::count(A, Kind::Notice) == 2 && undo::count(A, Kind::Marker) == 1 && is(changeOf(A, Kind::Notice), 2, 0), "a hint, a tip, a toast and a marker, all with id 1");
    g.refuses = "T";
    check(!undo::show(A, notice(1, "no", VH_NOTICE_TOAST)) && boxesOf(4) == "tip", "a toast refused in a tip's place: the tip stays");
    undo::hide(A, Kind::Notice, 1);
    check(boxesOf(4).empty() && boxesOf(11) == "toast" && boxesOf(7) == "hint", "only that one goes");
    g.refuses.clear(), g.nextBox[7] = 0, g.boxes.erase({7, 1});
    check(undo::show(B, message(Kind::Hint, "B")) && !undo::count(A, Kind::Hint), "a hint's id again: it isn't the old owner's");
    undo::stop(A, "a");
    check(boxesOf(7) == "B" && g.markers.empty() && boxesOf(11).empty(), "whose stop leaves it");

    // When their time is over
    fresh();
    undo::show(A, message(Kind::Hint, "a", 3)), undo::show(A, notice(1, "b", VH_NOTICE_TIP, 3)), undo::show(B, message(Kind::Hint, "c", 3));
    frames(4, 1.1);
    check(!undo::count(A, Kind::Hint) && !undo::count(A, Kind::Notice) && !undo::count(B, Kind::Hint) && noMessages(), "over: they leave the list");
    check(logged("undo: a hint's status is 0 when its time is over") == 1 && logged("undo: a notice's status is 0 when its time is over") == 1 && g_logs.size() == 2, "one line for each kind");
    fresh();
    undo::show(A, message(Kind::Hint, "a", 30)), g.status[{7, 1}] = 6, frame(1.1);
    check(!undo::count(A, Kind::Hint), "one that the game cleared is gone at once");
    fresh();
    undo::show(A, message(Kind::Hint, "a", 3)), g.boxesWait = true;
    frames(20, 1.1);
    check(undo::poll(A, Kind::Hint, 0) == -1 && undo::count(A, Kind::Hint) == 1 && g.boxes.size() == 1, "still up in the game: over for the addon, kept in the list");
    frames(45, 1.1);
    check(!undo::count(A, Kind::Hint) && g.boxes.empty() && g_logs.empty(), "for a minute, then it's cleared");
    undo::show(A, message(Kind::Hint, "a", 3)), g_time += 4, undo::show(A, message(Kind::Hint, "b", 3));
    check(boxesOf(7) == "b", "a new one while the old one is overdue: the old one goes");
    fresh();
    g.statusNative = false;
    undo::show(A, message(Kind::Hint, "a", 3)), g.boxesWait = true;
    check(undo::info(A, Kind::Hint, 0).inGame == -1, "a game without the native: it can't be asked");
    frames(4, 1.1);
    check(!undo::count(A, Kind::Hint) && g.boxes.empty() && !g.bad, "and its time decides");
}

static void testPageBackground() {
    fresh(), g_pagePlaces = 1, g_hookRefused = false, g_pageHooks = 0;
    check(undo::show(A, asks("one")) && undo::show(B, asks("two")) && g.pages.size() == 2 && g_pageHooks == 1, "two pop-ups, one hook");
    for (const auto& p : g.pages) check(p.second.background == 0x9E2894F1, "ours get the game's background: " + p.second.text);
    check(pageWith(0) == 0 && pageWith(0x5F9E8F30) == 0x5F9E8F30, "the game's and other plugins' pages stay as they are");
    undo::g_opensPage = GetCurrentThreadId();
    check(pageWith(0x5F9E8F30) == 0x5F9E8F30, "one that's asked for stays");
    undo::g_opensPage = GetCurrentThreadId() + 1;
    check(pageWith(0) == 0, "another thread's page meanwhile stays");
    undo::g_opensPage = 0;
    newKerosene(), g.pages.clear();
    check(undo::show(A, asks("after a reload")) && g_pageHooks == 2 && g.pages.rbegin()->second.background == 0x9E2894F1, "after a reload too");
    for (int way = 0; way < 3; ++way) {  // the pattern isn't there, is there twice, or ViceHook says no
        fresh(), g_pagePlaces = way == 0 ? 0 : way == 1 ? 2 : 1, g_hookRefused = way == 2, g_pageHooks = 0;
        check(undo::show(A, asks("still works")) && undo::show(B, asks("this too")) && g.pages.size() == 2 && !g_pageHooks, "no hook: the pop-ups work without");
        check(logged("undo: pop-ups keep a white background") == 1, "and one log line says so");
    }
    g_pagePlaces = 1, g_hookRefused = false;
}
static void testAlerts() {
    using undo::Limit;
    Limit hit = Limit::Share;
    fresh();
    check(undo::show(A, asks("sure?", "Yes\nNo"), &hit) && hit == Limit::None && g.pages.size() == 1 && g.pages[1].buttons == "Yes\nNo" && g.pages[1].title == "Title", "a pop-up");
    check(undo::says(A, asks("sure?", "Yes\nNo")) && !undo::says(A, asks("sure?", "No\nYes")) && undo::info(A, Kind::Alert, 0).inGame == 1 && undo::poll(A, Kind::Alert, 0) == 0, "it's up");
    press(1, 2), frame(1.1);
    check(undo::count(A, Kind::Alert) == 1 && undo::says(A, asks("sure?", "Yes\nNo")) && g.pages.empty(), "answered: it waits for its addon to ask, and ViceHook's page is free");
    check(undo::poll(A, Kind::Alert, 1) == 2 && undo::poll(A, Kind::Alert, 1) == -1 && g.pages.empty() && !undo::count(A, Kind::Alert), "told once, then it's gone");

    undo::show(A, asks("old")), press(2, 1);
    check(undo::show(A, asks("new")) && undo::poll(A, Kind::Alert, 0) == 0 && g.pages.size() == 1, "an old answer isn't one for a new question");
    g.refuses = "A";
    check(!undo::show(A, asks("no")) && undo::says(A, asks("new")) && g.pages.size() == 1, "refused: the old one stays");
    g.refuses.clear();
    g.pages.begin()->second.up = false, frame(1.1);
    check(undo::poll(A, Kind::Alert, 0) == -1 && g.pages.empty(), "closed without a press: gone");
    undo::show(A, asks("lost")), g.pages.clear();
    check(undo::poll(A, Kind::Alert, 0) == -1 && !undo::count(A, Kind::Alert), "one that ViceHook doesn't have any more");
    undo::show(A, asks("quick", "", 3)), g_time += 3;
    check(undo::poll(A, Kind::Alert, 0) == -1, "its time is over");
    frame(1.1);
    check(g.pages.empty(), "so it closes");
    undo::show(A, asks("late", "", 3)), press(g.pages.begin()->first, 1), frames(5, 1.1);
    check(undo::poll(A, Kind::Alert, 0) == 1 && g.pages.empty(), "answered in time and asked later: the answer is kept");

    // Answered, and nobody asks
    fresh();
    undo::show(A, asks("Welcome")), press(1, 1), frames(2, 1.1);
    check(!undo::says(A, asks("Welcome")) && undo::poll(A, Kind::Alert, 0) == 1 && undo::poll(A, Kind::Alert, 0) == -1, "a second later the same one is a new one, but the answer is still told, once");
    undo::show(A, asks("Welcome")), press(2, 1), frames(2, 1.1);
    check(undo::show(A, asks("Welcome")) && g.pages.size() == 1 && undo::poll(A, Kind::Alert, 0) == 0, "shown again: it's on the screen, without the old answer");
    press(3, 1), frames(8, 1.1);
    check(undo::count(A, Kind::Alert) == 1, "the answer waits");
    frames(4, 1.1);
    check(!undo::count(A, Kind::Alert) && undo::poll(A, Kind::Alert, 0) == -1 && !g.bad, "for 10 seconds");
    undo::show(A, asks("timed", "", 3)), press(g.pages.begin()->first, 1), g_time += 3;
    check(undo::says(A, asks("timed", "", 3)) && undo::poll(A, Kind::Alert, 0) == 1, "answered right before its time was over: shown again first, the answer still comes");
    // Shown and then polled in each frame: each answer comes, whenever the press is and however long a frame takes
    for (double dt : {0.016, 0.3, 1.1, 2.5}) for (float seconds : {0.f, 3.f}) {
        fresh();
        int pressed = 0, told = 0;
        for (int n = 0; n < 3000; ++n) {
            if (!undo::says(A, asks("again?", "Yes\nNo", seconds))) undo::show(A, asks("again?", "Yes\nNo", seconds));
            told += undo::poll(A, Kind::Alert, 0) == 2;
            if (n % 7 == 3 && !g.pages.empty() && g.pages.begin()->second.up) press(g.pages.begin()->first, 2), ++pressed;
            frame(dt);
        }
        told += undo::poll(A, Kind::Alert, 0) == 2;
        check(pressed > 300 && told == pressed, "show, then poll, in each frame: " + std::to_string(told) + " of " + std::to_string(pressed) + " answers");
    }

    // Four for all addons
    fresh();
    static const char cells[5] = {};
    for (int i = 0; i < 4; ++i) check(undo::show(&cells[i], asks("x"), &hit) && hit == Limit::None, "four addons have one");
    const int shows = g.shows;
    check(!undo::show(&cells[4], asks("x"), &hit) && hit == Limit::Everyone && g.shows == shows, "the fifth: everyone's places are used up, and ViceHook isn't asked");
    check(undo::show(&cells[0], asks("y"), &hit) && hit == Limit::None && g.pages.size() == 4, "one's own can be changed");
    g.pages.begin()->second.up = false;
    check(undo::show(&cells[4], asks("x"), &hit) && g.pages.size() == 4 && !g.bad, "one that closed makes room at once");
    while (!g.pages.empty() && g.pages.begin()->second.up) press(g.pages.begin()->first, 1), frame(1.1);
    frame(1.1);
    int more = 0;
    static const char others[4] = {};
    for (const char& o : others) more += undo::show(&o, asks("x"), &hit);
    check(more == 4 && g.pages.size() == 4 && !undo::show(A, asks("x"), &hit) && hit == Limit::Everyone, "answers that nobody asks for hold no place");
    check(!undo::show(&cells[4], asks("x"), &hit) && hit == Limit::Everyone && g.pages.size() == 4, "nor do they give one");
}

static void testMessages() {
    using undo::Limit;
    // What may never reach ViceHook
    fresh();
    for (Kind k : kMessages) {
        undo::Message m = message(k, "");
        bool none = !undo::show(A, m);
        const float nan = std::nanf("");
        for (float bad : {nan, -1.f, HUGE_VALF}) m = message(k, "x"), m.seconds = bad, none = none && !undo::show(A, m);
        for (int bad : {-1, 5, k == Kind::Notice ? 4 : 0}) m = message(k, "x"), m.place = bad, none = none && !undo::show(A, m);
        if (k == Kind::Hint || k == Kind::Subtitle || k == Kind::Notice) m = message(k, "x", 0), none = none && !undo::show(A, m);
        if (k == Kind::Prompt) m = message(k, "x"), m.action = 0, none = none && !undo::show(A, m);
        if (k == Kind::Notice) m = message(k, "x"), m.look = 5, none = none && !undo::show(A, m);
        check(none && !undo::show(nullptr, message(k, "x")) && undo::poll(A, k, 0) == -1 && !undo::info(A, k, 0).up, std::string("nonsense is refused: ") + undo::label(k));
        undo::hide(A, k, 0);
    }
    check(!undo::show(A, message(Kind::Marker, "x")) && undo::poll(A, Kind::Count, 0) == -1 && !undo::info(A, Kind::Sound, 0).up && !undo::says(A, message(Kind::Marker, "x")), "not a message");
    check(!undo::set(A, undo::objective(), text("x")) && !undo::set(A, undo::prompt(kButtonA), text("x")) && !undo::set(A, Key{Kind::Hint}, text("x")), "set() makes none");
    check(!g.shows && !g.bad && undo::g_list.empty(), "none of it reached the game");

    // Every way to undo them
    const std::string empty = gameNow();
    for (int way = 0; way < 5; ++way) {
        fresh(), undo::start();
        for (Kind k : kMessages) undo::show(A, message(k, "A"));
        undo::show(A, onButton(2, kButtonB, "A")), undo::show(A, notice(2, "A", VH_NOTICE_TOAST));
        for (Kind k : kMessages) check(undo::poll(A, k, 0) == 0 && undo::info(A, k, 0).inGame, "all six are on");
        frames(5), g_logs.clear();
        if (way == 0) undo::stop(A, "a");
        if (way == 1) undo::clear(A);
        if (way == 2) undo::allAddons();
        if (way == 3) g_unloadHandler();
        if (way == 4) for (Kind k : kMessages) undo::hide(A, k, 0);
        check(gameNow() == empty && noMessages() && undo::g_list.empty() && undo::g_todo.empty() && !g.bad, "nothing is left on screen, way " + std::to_string(way));
        const bool may = way != 0 && way != 3;
        bool right = true;
        for (Kind k : kMessages) right = right && undo::show(A, message(k, "A")) == may;
        check(right, may ? "it may go on" : "nothing is shown any more");
        if (way == 0) check(logged("undone: 1 objective, 2 button prompts, 1 hint, 1 subtitle, 2 notices, 1 pop-up") == 1, "one log line");
    }

    // The same each frame, and how much is asked
    fresh();
    for (int n = 0; n < 600; ++n) {
        for (Kind k : kMessages) if (!undo::says(A, message(k, "x", 20))) undo::show(A, message(k, "x", 20));
        frame();
    }
    check(g.shows == 6 && g.looks <= 11 * 6, "600 frames of the same six: six calls, and a look a second at each: " + std::to_string(g.looks));
    undo::clear(A), frames(3, 1.1);
    const int calls = g.calls, looks = g.looks, asked = g_asked;
    const size_t allocs = g_allocs;
    for (int n = 0; n < 1000; ++n) undo::tick(g_time += 0.016);
    const bool idle = g_allocs == allocs && g.calls == calls && g.looks == looks && g_asked == asked && !undo::g_busy;  // before the text allocates
    check(idle, "none on: no call and no allocation");

    // An older ViceHook, and one without the six
    fresh();
    for (vhx::Feature f : {vhx::Feature::Objectives, vhx::Feature::Prompts, vhx::Feature::Hints, vhx::Feature::Subtitles, vhx::Feature::Notices, vhx::Feature::Alerts}) g_off.insert(int(f));
    for (int old = 0; old < 2; ++old, g_noCalls = true) {
        bool none = true;
        for (Kind k : kMessages) {
            none = none && !undo::show(A, message(k, "x")) && !undo::says(A, message(k, "x")) && undo::poll(A, k, 0) == -1 && !undo::info(A, k, 0).up;
            undo::hide(A, k, 0);
        }
        frames(3, 1.1);
        check(none && !g.shows && !g.looks, "ViceHook without them: refused, and nothing is called");
    }
}

// Shows, hides, stops, faults, loads and missions in any order: what's on screen is always what the lists say, and nothing else.
static void messageRun(int steps) {
    fresh();
    const uint32_t seed = g_seed;  // the other run keeps its own
    static char cells[4000];
    int next = 3, wrong = 0, shown = 0, faulted = 0, missions = 0;
    Owner who[3] = {&cells[0], &cells[1], &cells[2]};
    static const char* const kWords[] = {"one", "two", "three", "four"};
    static const uint32_t kActions[] = {kButtonA, kButtonB, 77};
    for (int step = 0; step < steps && !wrong && next < int(sizeof cells); ++step) {
        const int w = int(rnd(3));
        const Kind k = kMessages[rnd(6)];
        undo::Message m = message(k, kWords[rnd(4)], k == Kind::Hint || k == Kind::Subtitle || k == Kind::Notice || chance(3) ? float(1 + rnd(20)) : 0.f);
        if (k == Kind::Prompt) m.place = int(1 + rnd(3)), m.action = kActions[chance(4) ? rnd(3) : uint32_t(m.place - 1)];
        if (k == Kind::Notice) m.place = int(rnd(4)), m.look = chance(2) ? VH_NOTICE_TIP : VH_NOTICE_TOAST;
        const uint32_t pick = rnd(40);
        if (pick < 18) {
            const auto count = [&] { return undo::count(who[w], k); };
            const int had = count(), shows = g.shows;  // at most two: this one, and what's below the button it was on before
            const bool same = undo::says(who[w], m), ok = undo::show(who[w], m);
            shown += ok;
            wrong += ok ? !undo::says(who[w], m) : count() != had && k != Kind::Alert;
            wrong += g.shows > shows + 2 || (same && !ok && k == Kind::Objective && g.line == g.lineOurs && g.refuses.empty() && g.lineReads);
        } else if (pick < 22) {
            undo::hide(who[w], k, chance(2) ? 0 : m.place);
        } else if (pick < 24) {  // a fault: the addon is stopped for it
            g.faultIn = int(1 + rnd(3)), g.faultAfter = chance(2);
            const bool fine = survives([&] { undo::show(who[w], m); });
            g.faultIn = 0;
            if (!fine) undo::stop(who[w], "faulted"), who[w] = &cells[next++], ++faulted;
        } else if (pick < 25) {
            undo::stop(who[w], "random"), who[w] = &cells[next++];
        } else if (pick < 27) {
            if (g.line == "mission") g.line.clear();
            else g.line = "mission", ++missions;
        } else if (pick < 28) {
            g.prompts.clear();
        } else if (pick < 29) {
            g.refuses = chance(2) ? "" : std::string(1, "OPHSNAT"[rnd(7)]);
        } else if (pick < 31 && !g.pages.empty()) {
            Page& p = std::next(g.pages.begin(), rnd(uint32_t(g.pages.size())))->second;
            if (p.up) p.up = false, p.pressed = int(rnd(3));
        } else if (pick < 32) {
            undo::poll(who[w], k, 0);
        } else {
            frame(chance(3) ? 1.1 : 0.016);
        }
        // Each one on screen is in a list, each button has at most one, and the game's own is never touched
        size_t boxes = 0, subtitles = 0, alerts = 0;
        std::set<uint32_t> buttons;
        for (const undo::Entry& e : undo::g_list) {
            if (e.key.kind == Kind::Hint || e.key.kind == Kind::Notice) boxes += g.boxes.count({undo::typeOf(e), e.id});
            if (e.key.kind == Kind::Subtitle) subtitles += g.subtitles.count(uint32_t(e.id));
            if (e.key.kind == Kind::Alert) wrong += (g.pages.count(e.id) != 0) == (e.answer != 0), alerts += !e.answer;
        }
        for (const auto& p : g.prompts) wrong += !buttons.insert(p.second.action).second || undo::topOf(undo::prompt(p.second.action)) < 0;
        const int top = undo::topOf(undo::objective());
        if (!g.line.empty() && g.line != "mission") wrong += top < 0 || undo::g_list[size_t(top)].value.name != g.line;
        for (const auto& p : g.prompts) if (!wrong) wrong += undo::g_list[size_t(undo::topOf(undo::prompt(p.second.action)))].value.name != p.second.text;
        wrong += boxes != g.boxes.size() || subtitles != g.subtitles.size() || alerts != g.pages.size() || g.bad || !undo::g_todo.empty();
        if (wrong) printf("      messages, step %d (pick %d, kind %d): %s\n", step, int(pick), int(k), gameNow().substr(gameNow().find(" line")).c_str());
    }
    check(!wrong && shown > steps / 10 && faulted > 100 && missions > 100, "the messages' random run: " + std::to_string(shown) + " shown, " + std::to_string(faulted) + " faults");
    for (Owner o : who) undo::stop(o, "end");
    g.line.clear(), g.lineOurs.clear(), frames(3, 1.1);
    check(noMessages() && undo::g_list.empty() && undo::g_buttons.empty() && !undo::g_busy, "and nothing is left");
    g_seed = seed;
}

// ============================================================================================
//  Game values at random: owners, the game writing its own again, the player's settings, cars that go, faults
// ============================================================================================
struct OneValue { const char* name; Entity on; std::vector<float> own; std::vector<std::pair<int, float>> stack; int mine; };
static const char* const kGaits[] = {"ped.locomotion.low_0", "ped.locomotion.low_1", "ped.locomotion.low_2", "ped.locomotion.low_3",
                                     "ped.locomotion.high_0", "ped.locomotion.high_1", "ped.locomotion.high_2", "ped.locomotion.high_3"};
static std::vector<const char*> fieldsOf(const OneValue& v) {
    if (!strcmp(v.name, "ped.move_speed")) return {std::begin(kGaits), std::end(kGaits)};
    return {!strcmp(v.name, "vehicle.top_speed_boost") ? "vehicle.top_speed_modifier" : !strcmp(v.name, "ped.stays_on_bike") ? "ped.knock_off_vehicle" : "weather.frozen"};
}
static void testValuesAtRandom() {
    const uint32_t seed = g_seed;
    g_seed = 77;
    fresh();
    std::vector<OneValue> all = {{"vehicle.top_speed_boost", car(0), {}, {}, 0}, {"vehicle.top_speed_boost", car(1), {}, {}, 0}, {"ped.move_speed", ped(0), {}, {}, 0}, {"ped.move_speed", ped(1), {}, {}, 0},
                                 {"ped.stays_on_bike", ped(0), {}, {}, 0}, {"weather.frozen", {}, {}, {}, 0}};
    for (OneValue& v : all) for (const char* f : fieldsOf(v)) v.own.push_back(float(valueNow(v.on, f)));
    static char cells[20000];
    int next = 0;
    Owner who[3] = {&cells[next++], &cells[next++], &cells[next++]};
    const auto setting = [](const char* name) -> int& { return !strcmp(name, "vehicle.top_speed_boost") ? g_values.topSpeed : !strcmp(name, "ped.move_speed") ? g_values.speed : !strcmp(name, "ped.stays_on_bike") ? g_values.rider : g_values.frozen; };
    const auto drop = [&all](int o, const auto& which) { for (OneValue& v : all) if (which(v)) v.stack.erase(std::remove_if(v.stack.begin(), v.stack.end(), [o](const auto& s) { return s.first == o; }), v.stack.end()); };
    const auto put = [](const OneValue& v, float times) { size_t i = 0; for (const char* f : fieldsOf(v)) valueNow(v.on, f) = double(v.own[i++] * times); };
    const auto there = [](const OneValue& v) { return !v.on.valid() || valueThere(v.on, fieldsOf(v)[0]); };
    int wrong = 0, sets = 0, faults = 0, rewrites = 0, settings = 0;
    constexpr int steps = 30000;
    for (int step = 0; step < steps && wrong < 5; ++step) {
        const int o = int(rnd(3));
        OneValue& v = all[rnd(uint32_t(all.size()))];
        const Key k = valueOf(v.name, v.on);
        const uint32_t pick = rnd(20);
        g_values.cant.clear();
        if (pick >= 8 && pick < 14 && chance(3)) for (int i = 0; i < 4; ++i) g_values.cant.insert(fieldsOf(all[rnd(uint32_t(all.size()))])[0]);  // unreadable just then
        if (pick < 8) {
            const bool speed = !strcmp(v.name, "ped.move_speed"), whole = !strcmp(v.name, "ped.stays_on_bike") || !strcmp(v.name, "weather.frozen");
            const float to = speed ? 0.25f + 0.25f * float(rnd(10)) : whole ? float(rnd(2)) : 0.1f * float(rnd(11)) * (v.name[0] == 'v' ? 100 : 1);
            const bool faulty = chance(6);
            if (faulty) g.faultIn = 1 + int(rnd(12)), g.faultAfter = chance(2);
            bool ok = false;
            const bool lived = survives([&] { ok = undo::set(who[o], k, num(to)); });
            g.faultIn = 0;
            if (!lived) {  // the addon is stopped then: it's not known how far its call came
                ++faults, undo::stop(who[o], "a"), who[o] = &cells[next++];
                drop(o, [](const OneValue&) { return true; });
            } else {
                wrong += ok != there(v);
                if (ok) ++sets, drop(o, [&v](const OneValue& x) { return &x == &v; }), v.stack.push_back({o, to});
            }
        } else if (pick < 10) {
            undo::unset(who[o], k), drop(o, [&v](const OneValue& x) { return &x == &v; });
        } else if (pick == 10) {
            undo::unsetAll(who[o], k), drop(o, [&v](const OneValue& x) { return x.on == v.on; });
        } else if (pick == 11) {
            undo::unsetEverywhere(who[o], k), drop(o, [&v](const OneValue& x) { return !strcmp(x.name, v.name); });
        } else if (pick == 12 && chance(3)) {
            g.faultIn = chance(2) ? 1 + int(rnd(20)) : 0, g.faultAfter = false;
            undo::stop(who[o], "a"), who[o] = &cells[next++], g.faultIn = 0;
            drop(o, [](const OneValue&) { return true; });
        } else if (pick == 13 && chance(8)) {
            undo::allAddons();
            for (OneValue& x : all) x.stack.clear();
        } else if (pick < 16) {  // the game writes its own again
            if (v.mine == 2) continue;
            const float times = 0.8071f + 0.0137f * float(rnd(20));  // never what an addon asks for: that could not be told apart
            size_t i = 0;
            for (const char* f : fieldsOf(v)) v.own[i++] = strcmp(v.name, "ped.move_speed") ? float(fieldNow(f)->is) + (fieldNow(f)->type == 'I' ? 0 : -0.01f * float(1 + rnd(5))) : float(fieldNow(f)->is) * times;
            put(v, 1), ++rewrites;
        } else if (pick < 18) {  // the player's own setting, on or off
            int& now = setting(v.name);
            const int to = now ? 0 : !strcmp(v.name, "ped.move_speed") ? 1 : 1 + int(rnd(2));
            ++settings;
            for (OneValue& x : all) if (!strcmp(x.name, v.name)) { if (to == 2) put(x, 0.5f); else if (now == 2) put(x, 1); x.mine = to; }
            now = to;
        } else if (v.on.valid() && chance(4)) {  // it goes, and another one comes in its place
            bool& is = v.on.b == 0xCA7 ? g.car[carOf(v.on)].there : g.ped[pedOf(v.on)];
            is = false, frames(3, 0.5), is = true;
            for (OneValue& x : all) if (x.on == v.on) x.stack.clear(), put(x, x.mine == 2 ? 0.5f : 1);
        }
        g_values.cant.clear();
        if (chance(3)) continue;  // the next one comes before undo.cpp has looked
        frames(2, 0.26);
        for (const OneValue& x : all) {
            size_t i = 0;
            const bool speed = !strcmp(x.name, "ped.move_speed"), on = !x.stack.empty() && !x.mine;
            for (const char* f : fieldsOf(x)) {
                const float own = x.own[i++], is = float(valueNow(x.on, f)), top = on ? x.stack.back().second : 0;
                const float want = x.mine == 2 ? own * 0.5f : !on ? own : speed ? own * std::min(top, 20 / x.own[7]) : top;
                if (is == want) continue;
                ++wrong, printf("      game values, step %d (pick %u): %s of %d is %g, not %g\n", step, pick, f, int(x.on.a), is, want);
                break;
            }
            float was = 0;
            if (undo::own(valueOf(x.name, x.on), &was) != on || (on && was != x.own[speed ? 7 : 0])) ++wrong, printf("      game values, step %d (pick %u): %s: its own is %g\n", step, pick, x.name, was);
        }
    }
    check(!wrong && !g_values.bad && sets > 5000 && faults > 300 && rewrites > 2000 && settings > 2000, "game values at random: " + std::to_string(sets) + " sets, " + std::to_string(faults) + " faults, " + std::to_string(rewrites) + " rewrites, " + std::to_string(settings) + " settings, " + std::to_string(g_values.bad) + " bad");
    for (Owner o : who) undo::stop(o, "end");
    frames(3, 1.1);
    check(undo::g_live.empty() && undo::g_list.empty() && !undo::g_busy, "and nothing is left");
    g_seed = seed;
}

// ============================================================================================
//  The random run against a model
// ============================================================================================
struct Layer {
    int who;  // 0 Kerosene, 1..4 the addons
    Value v;
};
constexpr int kTags = 20;  // more bones than the table has places
constexpr int kRunCars = 4;
constexpr int kTurnKeys = kRunCars * kFields, kMoveKeys = kTurnKeys + kPeds * kTags, kVarKeys = kMoveKeys + kPeds * kTags, kStationKeys = kVarKeys + 5,
              kPresetKey = kStationKeys + 4, kTuneKey = kPresetKey + 1, kTileKeys = kTuneKey + 1, kSirenKeys = kTileKeys + 18,  // more tiles than there may be
              kAllKeys = kSirenKeys + kRunCars;
static const char* const kVars[] = {"v1", "v2", "v3", "v4", "no_such_var"};
static const char* const kIds[] = {"one_fm", "two_fm", "radio_wave", "theirs"};

struct Model {
    std::vector<Layer> at[kAllKeys];
    std::map<int, int> markers, sounds;  // id -> who; -1: kept by the game
    std::map<int, int> on;               // a marker's id -> what it's on: 0..3 a car, 4..7 a ped
    std::map<int, double> since;         // and when it was made
    int slot = 0;  // the preset in the game: 0 none, 1 ours, 2 a mission's
    float strength = 1;
    bool weak = false;  // the strength is an addon's
};
static Model m;
static char g_ownerCells[200000];
static int g_nextOwner = 0;
static Owner g_owner[5];

static Key keyOf(int k) {
    if (k < kTurnKeys) return field(k / kFields, k % kFields);
    if (k < kMoveKeys) return undo::boneTurn(ped((k - kTurnKeys) / kTags), (k - kTurnKeys) % kTags + 1);
    if (k < kVarKeys) return undo::boneMove(ped((k - kMoveKeys) / kTags), (k - kMoveKeys) % kTags + 1);
    if (k < kStationKeys) return undo::pictureValue(hashOf(kVars[k - kVarKeys]));
    if (k < kPresetKey) return undo::station(kIds[k - kStationKeys]);
    if (k >= kSirenKeys) return sirenOf(k - kSirenKeys);
    if (k >= kTileKeys) return undo::phoneTile(uint32_t(500 + k - kTileKeys));
    return k == kPresetKey ? kSlot : kTune;
}
static bool stationInModel(uint32_t hash) {
    for (int k = kStationKeys; k < kPresetKey; ++k) if (hashOf(kIds[k - kStationKeys]) == hash && !m.at[k].empty()) return true;
    return hash == hashOf("radio_wave") || hash == hashOf("theirs");
}
static bool thereFor(int k) {
    if (k < kTurnKeys) return g.car[k / kFields].there;
    if (k < kMoveKeys) return g.ped[(k - kTurnKeys) / kTags];
    if (k < kVarKeys) return g.ped[(k - kMoveKeys) / kTags];
    return k < kSirenKeys || g.car[k - kSirenKeys].there;
}
static bool thereOn(int on) { return on < kRunCars ? g.car[on].there : g.ped[on - kRunCars]; }
static double g_lookWas[undo::kPools];  // undo.cpp's, before the call that the model answers for
static void seeLooks() { memcpy(g_lookWas, undo::g_look, sizeof g_lookWas); }
static bool mayLook(undo::Pool p) { return g_time >= g_lookWas[int(p)]; }
static bool vanished(int id) { return !g.markers.count(id); }
static int layerOf(int k, int who);
static int g_boneShare = kTable, g_tileShare = 14, g_carShare = 32, g_markerShare = 128, g_limited = 0;
static bool hasPlace(int k, int who) { return who < 0 ? !m.at[k].empty() : layerOf(k, who) >= 0; }
static bool boneOf(int turn, int who) { return hasPlace(turn, who) || hasPlace(turn - kTurnKeys + kMoveKeys, who); }
static int carOfKey(int k) { return k < kTurnKeys ? k / kFields : k >= kSirenKeys ? k - kSirenKeys : -1; }
static bool carPlace(int c, int who) {
    for (int i = 0; i < kFields; ++i) if (hasPlace(c * kFields + i, who)) return true;
    return hasPlace(kSirenKeys + c, who);
}
static bool full(int k, int who) {  // is there no place for one more bone, tile or car, of its share or of all?
    if (carOfKey(k) >= 0) {
        int mine = 0;
        for (int c = 0; c < kRunCars; ++c) mine += carPlace(c, who);
        return !carPlace(carOfKey(k), who) && mine >= g_carShare;  // everyone's 32: testCars
    }
    if (k >= kTileKeys) {
        int mine = 0, all = 0;
        for (int i = kTileKeys; i < kSirenKeys; ++i) mine += hasPlace(i, who), all += hasPlace(i, -1);
        return !hasPlace(k, who) && (mine >= g_tileShare || (!hasPlace(k, -1) && all >= 14));
    }
    if (k >= kVarKeys) return false;
    const int turn = k < kMoveKeys ? k : k - kMoveKeys + kTurnKeys;
    int mine = 0, all = 0;
    for (int i = kTurnKeys; i < kMoveKeys; ++i) mine += boneOf(i, who), all += boneOf(i, -1);
    return !boneOf(turn, who) && (mine >= g_boneShare || (!boneOf(turn, -1) && all >= kTable));
}
static bool noPlace(int k, int who) {
    if (!full(k, who)) return false;
    if (!mayLook(undo::poolOf(keyOf(k).kind))) return true;
    for (int i = 0; i < kAllKeys; ++i)  // those are free at once
        if (carOfKey(k) >= 0 ? carOfKey(i) >= 0 : k < kVarKeys && i >= kTurnKeys && i < kVarKeys) if (!thereFor(i)) m.at[i].clear();
    return full(k, who);
}
static void dropMarkers() {  // those whose car or ped is gone, and those that the game dropped
    for (auto& x : m.markers) {
        if (x.second < 0) continue;
        const auto on = m.on.find(x.first);
        if ((on != m.on.end() && !thereOn(on->second)) || (vanished(x.first) && g_time - m.since[x.first] >= 1)) x.second = -1, m.on.erase(x.first);
    }
}
static undo::Limit markersFull(int who) {
    for (int look = 0;; ++look) {
        int mine = 0, all = 0;
        for (const auto& x : m.markers) mine += x.second == who, all += x.second >= 0;
        const undo::Limit hit = mine >= g_markerShare ? undo::Limit::Share : all >= 128 ? undo::Limit::Everyone : undo::Limit::None;
        if (hit == undo::Limit::None || look || !mayLook(undo::Pool::Markers)) return hit;
        dropMarkers();
    }
}
// Would ViceHook take this value now?
static bool takes(int k, const Value& v) {
    const bool luck = !g.unlucky;
    if (k < kTurnKeys) return v.f[0] > 0 && (luck || v.f[0] != kUnlucky);
    if (k < kMoveKeys) return luck || v.f[0] != kUnlucky;
    if (k < kVarKeys) return v.f[0] <= 1 && v.f[3] >= 0.1f;
    if (k < kStationKeys) return k != kStationKeys - 1 && (luck || v.f[0] != kUnlucky);
    if (k < kPresetKey) return k < kStationKeys + 2 && (luck || v.name != "Unlucky");
    if (k >= kSirenKeys) return true;  // the one that comes back is on already
    return k != kTuneKey || (g.radio && stationInModel(uint32_t(v.u)));
}
// The top as it comes back: refused ones go.
static void settle(int k) {
    while (!m.at[k].empty() && !takes(k, m.at[k].back().v)) m.at[k].pop_back();
}
static void retuneModel(int stationKey) {
    if (!m.at[kTuneKey].empty() && uint32_t(m.at[kTuneKey].back().v.u) == hashOf(kIds[stationKey - kStationKeys])) settle(kTuneKey);
}
static void presetIn() {  // the preset's top goes in the game
    const Layer& top = m.at[kPresetKey].back();
    if (top.who && m.slot == 2) return;  // an addon's waits
    m.slot = 1, m.strength = top.v.f[0], m.weak = top.who != 0;
}
// WHAT was in the game for this key, and it isn't the top any more.
static void changed(int k, const Value& was) {
    if (!thereFor(k)) return m.at[k].clear();
    if (k == kPresetKey) {
        if (!m.at[k].empty()) return presetIn();
        if (m.slot != 2 && m.weak) m.strength = 1, m.weak = false;
        if (m.slot == 1) m.slot = 0;
        return;
    }
    if (k >= kStationKeys && k < kPresetKey) {
        bool moved = m.at[k].empty();
        for (Value in = was; !m.at[k].empty();) {
            const Value& v = m.at[k].back().v;
            if (!moved && in.name == v.name && in.path == v.path && (v.u || !in.u)) break;
            moved = true;
            if (takes(k, v)) break;
            m.at[k].pop_back();
        }
        if (moved) retuneModel(k);
        return;
    }
    settle(k);
    if (k < kTurnKeys && m.at[k].empty())  // the car was reset: all of it goes on again
        for (int i = k / kFields * kFields; i < (k / kFields + 1) * kFields; ++i) settle(i);
}
static int layerOf(int k, int who) {
    for (size_t i = 0; i < m.at[k].size(); ++i) if (m.at[k][i].who == who) return int(i);
    return -1;
}
static void removeFrom(int k, int who) {
    const int i = layerOf(k, who);
    if (i < 0) return;
    const bool top = i + 1 == int(m.at[k].size());
    const Value was = m.at[k].back().v;
    m.at[k].erase(m.at[k].begin() + i);
    if (top) changed(k, was);
}
// Several owners at once: all their entries go first, then what each key shows is put right.
static void removeAll(const std::vector<int>& whos) {
    std::vector<std::pair<int, Value>> touched;
    auto gone = [&](const Layer& l) { return std::count(whos.begin(), whos.end(), l.who) > 0; };
    for (int k = 0; k < kAllKeys; ++k) {
        if (!m.at[k].empty() && gone(m.at[k].back())) touched.push_back({k, m.at[k].back().v});
        m.at[k].erase(std::remove_if(m.at[k].begin(), m.at[k].end(), gone), m.at[k].end());
    }
    for (const auto& t : touched) changed(t.first, t.second);  // in key order, so the tune is last
    for (auto& x : m.markers) if (std::count(whos.begin(), whos.end(), x.second)) x.second = -1, m.on.erase(x.first);  // gone, or kept by the game: settleMarkers
    for (auto it = m.sounds.begin(); it != m.sounds.end();) it = std::count(whos.begin(), whos.end(), it->second) ? m.sounds.erase(it) : std::next(it);
}
// All of one car's fields, or its siren traffic, in one go.
static bool unsetAllModel(int from, int to, int who) {
    std::vector<std::pair<int, Value>> touched;
    bool any = false;
    for (int k = from; k < to; ++k) {
        const int i = layerOf(k, who);
        if (i < 0) continue;
        any = true;
        if (i + 1 == int(m.at[k].size())) touched.push_back({k, m.at[k].back().v});
        m.at[k].erase(m.at[k].begin() + i);
    }
    for (const auto& t : touched) changed(t.first, t.second);
    return any;
}
static void settleMarkers() {  // the kept ones the game has let go of since
    for (auto it = m.markers.begin(); it != m.markers.end();) it = it->second == -1 && !g.markers.count(it->first) ? m.markers.erase(it) : std::next(it);
}

static Value randomValue(int k) {
    if (k < kTurnKeys) { const float v = float(rnd(8)); return num(v == 7 ? kUnlucky : v); }  // 0: refused
    if (k < kMoveKeys) return num(chance(8) ? kUnlucky : float(rnd(5)), float(rnd(5)));
    if (k < kVarKeys) return moveBy(chance(12) ? 2.f : 0.1f * float(rnd(5)), chance(12) ? 0.f : 1.f + float(rnd(3)));
    if (k < kStationKeys) return num(chance(8) ? kUnlucky : float(rnd(5)));
    if (k < kPresetKey) {
        static const char* const kNames[] = {"Red", "Blue", "Unlucky"};
        return fm(kIds[k - kStationKeys], kNames[rnd(3)], chance(2) ? L"a" : L"b", chance(2) ? 0 : 70 + rnd(2));
    }
    if (k == kTuneKey) { static const char* const kTo[] = {"one_fm", "two_fm", "radio_wave", "nothing_fm"}; return tuneTo(kTo[rnd(4)]); }
    if (k >= kSirenKeys) return Value{};
    if (k >= kTileKeys) return icon(1 + rnd(3));
    static const char* const kMods[] = {"night", "drunk", "rain", "nonsense"};
    return preset(kMods[rnd(chance(4) ? 4 : 3)], 0.1f * float(1 + rnd(9)));
}
static int randomKey() {
    switch (rnd(10)) {
        case 0: case 1: return int(rnd(kTurnKeys));
        case 2: return kTurnKeys + int(rnd(kMoveKeys - kTurnKeys));
        case 3: return kMoveKeys + int(rnd(kVarKeys - kMoveKeys));
        case 4: return kVarKeys + int(rnd(kStationKeys - kVarKeys));
        case 5: return kStationKeys + int(rnd(chance(5) ? 4 : 2));
        case 6: return kPresetKey;
        case 7: return kTileKeys + int(rnd(kSirenKeys - kTileKeys));
        case 8: return kSirenKeys + int(rnd(kRunCars));
        default: return kTuneKey;
    }
}

static void modelTick(double dt) {
    const bool pass = undo::g_busy && g_time + dt >= undo::g_next;
    frame(dt);
    if (!pass) return;
    for (int k = 0; k < kAllKeys; ++k) if (!thereFor(k)) m.at[k].clear();
    dropMarkers();
    for (auto it = m.sounds.begin(); it != m.sounds.end();) it = g.sounds.count(it->first) ? std::next(it) : m.sounds.erase(it);
    auto& p = m.at[kPresetKey];
    if (m.slot == 0 && !p.empty() && p.back().who) presetIn();
    if (m.slot == 0 && p.empty() && m.weak) m.strength = 1, m.weak = false;
}
// A preset is known, or dropped. (A mission's that comes in the few frames before can't be told from ours, in the game either.)
static void quiet() {
    for (int i = 0; i < 30 || (undo::g_slot.on && !undo::g_slot.sure && i < 100); ++i) modelTick(0.01);
}

static bool modelSet(int who, int k, const Value& v) {  // what set() should answer; the model with it
    if (!thereFor(k)) return false;
    if (k == kPresetKey && who && m.slot == 2) return false;
    if (noPlace(k, who)) return ++g_limited, false;
    const bool have = !m.at[k].empty();
    if (k == kSirenKeys + 3 && !have && g.unlucky && !g.car[3].siren && !g.car[3].real) return false;  // one that waits is taken over
    const Value was = have ? m.at[k].back().v : Value{};
    if (k >= kStationKeys && k < kPresetKey && have && was.name == v.name && was.path == v.path && (v.u || !was.u)) {
        // only the icon, or nothing at all
    } else if (!takes(k, v)) {
        if (k == kTuneKey) settle(k);
        if (k >= kStationKeys && k < kPresetKey && have) {
            settle(k);
            retuneModel(k);
        }
        return false;
    }
    const int i = layerOf(k, who);
    if (i >= 0) m.at[k].erase(m.at[k].begin() + i);
    m.at[k].push_back({who, v});
    if (k == kPresetKey) presetIn();
    if (k >= kStationKeys && k < kPresetKey && have && !(was.name == v.name && was.path == v.path && (v.u || !was.u))) retuneModel(k);
    return true;
}

// The game against the model: the first thing that differs, or "".
static std::string differs() {
    char b[200];
    for (int k = 0; k < kTurnKeys; ++k) {
        const Car& c = g.car[k / kFields];
        if (!c.there) continue;
        const int f = k % kFields;
        for (int w = 0; w < (f == kGrip ? 4 : 1); ++w) {
            const float want = !m.at[k].empty() ? m.at[k].back().v.f[0] : f == kGrip ? c.gripStock[w] : c.stock[f];
            const float is = f == kGrip ? c.grip[w] : c.now[f];
            if (f == kGrip && c.loose[w] && is == c.gripStock[w]) continue;
            if (is != want) return snprintf(b, sizeof b, "car %d field %d is %g, not %g", k / kFields, f, is, want), b;
        }
        float was = -1;
        if (undo::own(keyOf(k), &was) != !m.at[k].empty() || (!m.at[k].empty() && was != (f == kGrip ? c.gripStock[0] : c.stock[f])))
            return snprintf(b, sizeof b, "car %d field %d: its own value is %g", k / kFields, f, was), b;
    }
    for (int c = 0; c < kRunCars; ++c)
        if (g.car[c].there && g.car[c].real && !g.car[c].siren && !g.car[c].listed) return snprintf(b, sizeof b, "traffic doesn't hear car %d's own siren", c), b;
        else if (g.car[c].there && g.car[c].siren == m.at[kSirenKeys + c].empty() && !(g.car[c].siren && g.car[c].real)) return snprintf(b, sizeof b, "car %d's siren traffic is %d", c, g.car[c].siren), b;
    int turns = 0, moves = 0, wantTurns = 0, wantMoves = 0;
    for (const Bone& x : g.bone) {
        if (!x.on || !g.ped[x.ped - 1]) continue;
        const int at = int(x.ped - 1) * kTags + x.tag - 1;
        const auto &t = m.at[kTurnKeys + at], &v = m.at[kMoveKeys + at];
        turns += x.turn, moves += x.move;
        if (x.turn && (t.empty() || memcmp(x.t, t.back().v.f, sizeof x.t))) return snprintf(b, sizeof b, "ped %d bone %d is turned wrong", int(x.ped), x.tag), b;
        if (x.move && (v.empty() || memcmp(x.m, v.back().v.f, sizeof x.m))) return snprintf(b, sizeof b, "ped %d bone %d is moved wrong", int(x.ped), x.tag), b;
    }
    for (int k = kTurnKeys; k < kVarKeys; ++k) if (thereFor(k) && !m.at[k].empty()) ++(k < kMoveKeys ? wantTurns : wantMoves);
    if (turns != wantTurns || moves != wantMoves) return snprintf(b, sizeof b, "%d bones turned, not %d; %d moved, not %d", turns, wantTurns, moves, wantMoves), b;
    size_t vars = 0;
    for (int k = kVarKeys; k < kStationKeys; ++k) {
        if (m.at[k].empty()) continue;
        ++vars;
        const auto it = g.vars.find(uint32_t(keyOf(k).a));
        if (it == g.vars.end() || it->second != m.at[k].back().v.f[0]) return std::string("picture value ") + kVars[k - kVarKeys];
    }
    if (vars != g.vars.size()) return "a picture value too many";
    size_t tiles = 0;
    for (int k = kTileKeys; k < kSirenKeys; ++k) {
        if (m.at[k].empty()) continue;
        ++tiles;
        const auto it = g.tiles.find(uint32_t(keyOf(k).a));
        if (it == g.tiles.end() || it->second != m.at[k].back().v.u) return snprintf(b, sizeof b, "tile %d", k - kTileKeys), b;
    }
    if (tiles != g.tiles.size()) return "a tile too many";
    size_t stations = 4;
    for (int k = kStationKeys; k < kStationKeys + 2; ++k) {
        if (m.at[k].empty()) continue;
        ++stations;
        const RadioStation* s = stationAt(hashOf(kIds[k - kStationKeys]));
        const Value& v = m.at[k].back().v;
        if (!s || s->name != v.name || s->path != v.path || s->icon != (v.u ? v.u : 5)) return std::string("station ") + kIds[k - kStationKeys];
    }
    if (stations != g.stations.size()) return "the number of stations";
    const uint32_t tune = m.at[kTuneKey].empty() ? 0 : uint32_t(m.at[kTuneKey].back().v.u);
    if (onAir() != tune) return snprintf(b, sizeof b, "tuned to %08X, not %08X", onAir(), tune), b;
    if (tune && !marked()) return "the tune's mark";  // it stays until the radio has been looked at
    const uint32_t mod = m.slot == 2 ? kMissionMod : m.slot == 1 ? uint32_t(m.at[kPresetKey].back().v.u) : 0;
    if (shown() != mod) return snprintf(b, sizeof b, "preset %08X, not %08X", shown(), mod), b;
    if (g.strength != m.strength) return snprintf(b, sizeof b, "preset strength %g, not %g", g.strength, m.strength), b;
    size_t marks = 0;
    for (const auto& x : m.markers) marks += !vanished(x.first);
    if (g.markers.size() != marks || g.sounds.size() != m.sounds.size()) return "the number of markers or sounds";
    for (const auto& x : m.sounds) if (!g.sounds.count(x.first)) return "a sound is missing";
    for (int w = 0; w < 5; ++w) {
        int have[undo::kKinds] = {};
        for (int k = 0; k < kAllKeys; ++k) if (thereFor(k) && layerOf(k, w) >= 0) ++have[int(keyOf(k).kind)];
        for (const auto& x : m.markers) have[0] += x.second == w;
        for (const auto& x : m.sounds) have[1] += x.second == w;
        for (int k = 0; k < undo::kKinds; ++k) {
            if (k >= int(Kind::Handling) && k <= int(Kind::BoneMove) || k == int(Kind::SirenTraffic)) continue;  // these may have ones that just went
            if (undo::count(g_owner[w], Kind(k)) != have[k]) return snprintf(b, sizeof b, "owner %d has %d of kind %d, not %d", w, undo::count(g_owner[w], Kind(k)), k, have[k]), b;
        }
    }
    if (g.bad) return "a call that must never be made";
    return "";
}

static void renew(int who) { g_owner[who] = &g_ownerCells[g_nextOwner++]; }

static void randomRun(int steps, bool clearLag) {
    fresh();
    m = Model{};
    g_nextOwner = 0;
    g_owner[0] = K;
    for (int c = 2; c < kRunCars; ++c)  // these two's wheels change: then all four get the first one's grip back
        for (int w = 0; w < 4; ++w) g.car[c].gripStock[w] = g.car[c].grip[w] = g.car[c].gripStock[0];
    for (int i = 1; i < 5; ++i) renew(i);
    const std::string start = gameNow(false);
    int done[24] = {}, refused = 0, faulted = 0, wrong = 0;
    std::string what;
    for (int step = 0; step < steps && !wrong; ++step) {
        const uint32_t pick = rnd(113);
        seeLooks();
        if (step % 500 == 0) {
            undo::setShare(undo::Pool::Bones, g_boneShare = int(chance(3) ? 64 : 5 + rnd(40)));
            undo::setShare(undo::Pool::Tiles, g_tileShare = int(chance(3) ? 14 : 1 + rnd(8)));
            undo::setShare(undo::Pool::ChangedCars, g_carShare = int(chance(3) ? 32 : 1 + rnd(3)));
            undo::setShare(undo::Pool::Markers, g_markerShare = int(chance(3) ? 128 : 1 + rnd(60)));
        }
        g.clearLag = clearLag ? int(rnd(4)) : 0;
        const int who = int(1 + rnd(4));
        if (pick < 50) {  // set
            const int k = randomKey();
            const int by = k == kPresetKey && chance(3) ? 0 : who;
            Value v = randomValue(k);
            if (!by) v.u = hashOf(chance(2) ? "rain" : "hail");
            what = "set key " + std::to_string(k) + " by " + std::to_string(by);
            const bool nonsense = k == kPresetKey && v.u == hashOf("nonsense");
            if (nonsense) quiet();
            const bool want = nonsense ? m.slot != 2 : modelSet(by, k, v);
            g.lagNext = int(rnd(4));
            const bool got = undo::set(g_owner[by], keyOf(k), v);
            if (got != want) ++wrong, what += got ? ": wasn't refused" : ": was refused";
            refused += !got, ++done[0];
            if (nonsense && got) {  // the owner's entry is this one now; when it's dropped the one below comes back
                auto& p = m.at[k];
                if (const int i = layerOf(k, by); i >= 0) p.erase(p.begin() + i);
                m.weak = true;
                for (int i = 0; i < 12; ++i) modelTick(0.0001);
                if (p.empty()) m.slot = 0, m.strength = 1, m.weak = false;
                else presetIn();
                quiet();
            }
        } else if (pick < 62) {  // unset
            const int k = randomKey(), by = k == kPresetKey && chance(3) ? 0 : who;
            what = "unset key " + std::to_string(k) + " by " + std::to_string(by);
            const bool want = layerOf(k, by) >= 0;
            removeFrom(k, by);
            const bool got = undo::unset(g_owner[by], keyOf(k));
            // one on a car or ped that just went can be in the list still
            if (got != want && thereFor(k)) ++wrong;
            ++done[1];
        } else if (pick < 66) {  // a thing made
            what = "a thing made";
            for (int n = chance(12) ? int(rnd(200)) : 1; n-- > 0;) {
                const int by = int(1 + rnd(4));
                const int on = chance(2) ? int(rnd(kRunCars + kPeds)) : -1;
                const uint32_t style = chance(9) ? 666 : 0;
                seeLooks();
                const undo::Limit want = markersFull(by);
                const bool made = want == undo::Limit::None && !style && (on < 0 || thereOn(on));
                undo::Limit hit = undo::Limit::Share;
                g.keepNext = chance(4) ? int(1 + rnd(3)) : 0;
                const int id = on < 0 ? undo::marker(g_owner[by], Vector3{}, style, &hit)
                                      : undo::markerOn(g_owner[by], on < kRunCars ? Entity(car(on)) : Entity(ped(on - kRunCars)), style, &hit);
                g.keepNext = 0;
                if ((id != 0) != made || hit != want) ++wrong, what += ": the wrong answer";
                done[15] += want == undo::Limit::Share, done[16] += want == undo::Limit::Everyone;
                if (id) m.markers[id] = by, m.since[id] = g_time;
                if (id && on >= 0) m.on[id] = on;
            }
            if (const int id = undo::sound(g_owner[who], chance(9) ? L"none" : L"a", Vector3{}, 5, 1, false)) m.sounds[id] = who;
            ++done[2];
        } else if (pick < 69) {  // a thing removed
            what = "a thing removed";
            for (auto it = m.markers.begin(); it != m.markers.end(); ++it) {
                if (it->second <= 0 || !chance(3)) continue;
                const int other = it->second % 4 + 1;
                if (undo::remove(g_owner[other], Kind::Marker, it->first) || !undo::remove(g_owner[it->second], Kind::Marker, it->first)) ++wrong;
                it->second = -1, m.on.erase(it->first);
                break;
            }
            settleMarkers();
            ++done[3];
        } else if (pick >= 100 && pick < 104) {  // a marker moved, now and then with a fault: the addon is stopped for it
            what = "a marker moved";
            const int n = m.markers.empty() ? 0 : int(rnd(uint32_t(m.markers.size())));
            const auto it = std::next(m.markers.begin(), n);
            if (it == m.markers.end()) continue;
            const int id = it->first, by = chance(5) || it->second < 0 ? who : it->second;
            const float x = chance(6) ? 666.f : chance(6) ? std::nanf("") : float(rnd(100));
            const bool want = by == it->second && x < 666 && !vanished(id);
            g.faultIn = chance(6), g.faultAfter = chance(2);
            bool got = false;
            const bool fine = survives([&] { got = undo::moveMarker(g_owner[by], id, place(x)); });
            g.faultIn = 0;
            if (fine) {
                if (got != want || (got && (g.follow[id].at.x != x || g.follow[id].on.valid()))) ++wrong;
                if (got) m.on.erase(id);
            } else {
                undo::stop(g_owner[by], "faulted");
                removeAll({by}), renew(by), ++faulted;
            }
            ++done[13];
        } else if (pick >= 107 && pick < 109) {  // the game drops a marker
            what = "a marker vanished";
            if (g.markers.empty()) continue;
            g.markers.erase(std::next(g.markers.begin(), rnd(uint32_t(g.markers.size()))));
            ++done[17];
        } else if (pick >= 109 && pick < 111) {  // a car's wheel is made anew, or doesn't read right for one frame
            const int c = 2 + int(rnd(2)), w = int(rnd(4));
            Car& x = g.car[c];
            if (!x.there) continue;
            if (chance(2)) {
                what = "a wheel made anew";
                x.remake(w), ++done[18];
            } else {
                what = "a wheel at 0 for a frame";
                done[19] += x.held;
                x.grip[w] = 0;
                modelTick(0.016);
                x.grip[w] = x.gripStock[w], x.loose[w] = true;
            }
        } else if (pick >= 111) {  // a car's own siren
            what = "a car's own siren";
            Car& x = g.car[rnd(kRunCars)];
            if (x.there) x.ownSiren(!x.real), done[20] += !x.real && x.siren && m.at[size_t(kSirenKeys + (&x - g.car))].empty();
            modelTick(0.3);  // one of ours that waited for it is off by then
        } else if (pick >= 104) {  // one car as it was, or its siren, now and then with a fault: it's done all the same
            const int c = int(rnd(kRunCars));
            const bool handling = !chance(4);
            int by = who;
            for (int i = 1; i < 5; ++i) if (carPlace(c, i) && chance(2)) by = i;  // mostly one that has something there
            what = "unsetAll, car " + std::to_string(c) + " by " + std::to_string(by);
            const bool want = handling ? unsetAllModel(c * kFields, (c + 1) * kFields, by) : unsetAllModel(kSirenKeys + c, kSirenKeys + c + 1, by);
            const int resets = g.resets;
            const bool fault = chance(4);
            g.faultIn = fault ? int(1 + rnd(5)) : 0, g.faultAfter = chance(2);
            const bool got = undo::unsetAll(g_owner[by], handling ? field(c, 0) : sirenOf(c));
            if (fault && !g.faultIn) ++faulted;
            else if (g.resets > resets + 1) ++wrong, what += ": more than one reset";
            g.faultIn = 0;
            if (got != want && g.car[c].there) ++wrong;
            done[14] += got;
        } else if (pick < 71) {  // stop, now and then with a fault in it
            what = "stop " + std::to_string(who);
            const bool all = survives([who] { undo::stop(g_owner[who], "random"); });
            if (!all) ++wrong;
            removeAll({who}), settleMarkers();
            if (undo::set(g_owner[who], keyOf(kVarKeys), num(1))) ++wrong, what += ": it may still set";
            renew(who), ++done[4];
        } else if (pick < 72) {
            what = "clear " + std::to_string(who);
            undo::clear(g_owner[who]);
            removeAll({who}), settleMarkers(), ++done[5];
        } else if (pick < 73) {
            if (!chance(4)) continue;
            what = "allAddons";
            undo::allAddons();
            removeAll({1, 2, 3, 4}), settleMarkers(), ++done[6];
        } else if (pick < 75) {  // a car or ped deleted; another with its name later
            what = "deleted";
            const int i = int(rnd(4));
            if ((g.car[i].there && g.ped[i]) && !chance(3)) continue;  // most of the time most are there
            if (chance(2)) {
                if (g.car[i].there) g.car[i].there = false;
                else {
                    for (int n = 0; n < 5; ++n) modelTick(0.3);
                    g.car[i].own();
                }
            } else if (g.ped[i]) {
                g.ped[i] = false;
            } else {
                for (int n = 0; n < 5; ++n) modelTick(0.3);
                for (const Bone& x : g.bone) if (x.on && int(x.ped) == i + 1) ++wrong, what = "a deleted ped's bone kept its place";
                g.ped[i] = true;
            }
            ++done[7];
        } else if (pick < 77) {  // a sound ends
            what = "a sound ends";
            for (auto& s : g.sounds) if (chance(3)) { s.second = false; break; }
            ++done[8];
        } else if (pick < 79) {  // a mission's preset comes or goes, or the game drops ours
            what = "the game's preset";
            quiet();
            if (m.slot == 2) mission(false), m.slot = 0;
            else if (chance(2)) mission(true), m.slot = 2;
            else if (m.slot == 1) mission(false), m.slot = 0;
            ++done[9];
        } else if (pick < 81) {
            what = "luck";
            if (chance(2)) g.unlucky = !g.unlucky;
            else g.radio = !g.radio;
            ++done[10];
        } else if (pick < 84) {  // a call faults in a set: the addon is stopped for it
            const int k = randomKey();
            Value v = randomValue(k);
            if (k == kPresetKey && (v.u == hashOf("nonsense") || m.slot == 2)) continue;
            if (k >= kSirenKeys && g.car[k - kSirenKeys].real && !undo::g_sirens.empty()) {  // a second fault in a row there can cost the car's own siren its place
                const undo::Siren* const was = undo::ofCar(undo::g_sirens, keyOf(k));
                if (was && !was->sure) continue;
            }
            what = "a fault in key " + std::to_string(k);
            g.faultIn = int(1 + rnd(3)), g.faultAfter = chance(2);
            const bool fine = survives([&] { undo::set(g_owner[who], keyOf(k), v); });
            const int left = g.faultIn;
            g.faultIn = 0;
            if (fine || left) { modelSet(who, k, v); }
            else {
                ++faulted;
                noPlace(k, who);  // the set had looked for a place before the call: what was on a car or ped that's gone went then
                const bool have = !m.at[k].empty();
                const Value was = have ? m.at[k].back().v : Value{};
                const int i = layerOf(k, who);
                if (i >= 0) m.at[k].erase(m.at[k].begin() + i);
                if (thereFor(k) && undo::entryOf(g_owner[who], keyOf(k)) >= 0) m.at[k].push_back({who, v});  // not one that faulted while the car was read
            }
            undo::stop(g_owner[who], "faulted");
            removeAll({who}), settleMarkers(), renew(who);
            if (k >= kStationKeys && k < kPresetKey && !m.at[k].empty() && !(fine || left)) settle(k), retuneModel(k);
            if (k == kPresetKey && m.at[k].empty() && g.strength == 1) m.strength = 1;  // Snow's leftover, if the fault came after its own strength
            ++done[11];
        } else {
            what = "a tick";
            modelTick(chance(4) ? 0.5 : 0.016);
            settleMarkers();
            ++done[12];
        }
        settleMarkers();
        if (step % 50 == 0 && !changesRight()) ++wrong, printf("      step %d: changes()\n", step);
        const std::string d = wrong ? std::string("the answer") : differs();
        if (!d.empty()) ++wrong, printf("      step %d, %s: %s\n", step, what.c_str(), d.c_str());
    }
    check(!wrong, "the random run: the game is what the model says after each of " + std::to_string(steps) + " steps");
    printf("random run: %d sets (%d refused, %d of them by a limit), %d unsets, %d stops, %d allAddons, %d deleted, %d ticks, %d faults\n", done[0], refused, g_limited, done[1], done[4], done[6], done[7], done[12], faulted);

    printf("            %d markers moved, %d unsetAll, markers refused: %d by a share, %d by everyone's limit\n", done[13], done[14], done[15], done[16]);
    printf("            %d markers vanished, %d wheels made anew, %d grips forgotten\n", done[17], done[18], done[19]);
    check(done[17] > 100 && done[18] > 100 && done[19] > 20 && done[20] > 100, "and that, and sirens that waited: " + std::to_string(done[20]));
    check(done[13] > steps / 100 && done[14] > steps / 200 && done[15] && done[16], "the random run did all of that");

    // Everyone stops
    g.unlucky = false, g.radio = true;
    quiet();
    if (m.slot == 2) mission(false);
    for (int i = 1; i < 5; ++i) undo::stop(g_owner[i], "end");
    check(undo::onTop(K, kSlot) == (layerOf(kPresetKey, 0) >= 0), "Kerosene's own entry is still there");
    undo::unset(K, kSlot);
    for (int i = 0; i < 4; ++i) {
        if (!g.car[i].there) g.car[i].own();
        g.car[i].ownSiren(false);
        g.ped[i] = true;
    }
    frames(10, 1.1);
    check(gameNow(false) == start, "at the end the game is what it was at the start (but for the strength Snow leaves, as always)");
    for (Car& c : g.car) c.there = false;  // a forgotten grip is looked after for as long as its car is there
    frames(2, 1.1);
    check(undo::g_list.empty() && undo::g_todo.empty() && undo::g_kept.empty() && undo::g_stations.empty() && undo::g_grips.empty() && undo::g_sirens.empty() && !undo::g_busy && !g.bad, "and nothing is left in the lists");
}

// ---- (0.15.0) sounds on something, how loud they all are, whose a car is, and what's asked about presets
static void testSounds() {
    fresh();
    const std::string start = gameNow();
    undo::Limit hit = undo::Limit::None;
    check(!undo::sound(A, L"a", place(1), 0.f / 1, NAN, false) && !undo::sound(A, L"none", place(1), 10, 1, false) && !undo::sound(A, L"a", place(1), 0, 1, false, nullptr, car(0)), "no NaN, no file, and on a car it has a range");
    const int on = undo::sound(A, L"a", place(1), 10, 1, true, &hit, car(0)), here = undo::sound(A, L"a", place(1), 10, 1, true), all = undo::sound(A, L"a", place(1), 0, 0.5f, true);
    check(on && here && all && undo::report(A) == "3 sounds" && g_heard == "play 0.5 ", "on a car, at a place, everywhere", g_heard);
    g_heard.clear(), g_carsAt = 7, frame();
    check(g_heard == "to " + std::to_string(int(car(0).a) + 7) + " ", "only the one on the car moves with it", g_heard);
    check(!undo::moveSound(B, here, place(3)) && !undo::moveSound(A, all, place(3)) && !undo::moveSound(A, here, place(NAN)) && undo::moveSound(A, on, place(3)), "moved: only its own, and one that's somewhere");
    g_heard.clear(), frames(3);
    check(g_heard.empty() && !undo::g_following, "it let go of the car", g_heard);
    g.car[0].there = false, frame(1.1);
    check(undo::owns(A, Kind::Sound, on), "so it stays when the car goes");
    undo::loudness(0.5f);
    check(g_heard == "volume 0.5 volume 0.5 volume 0.25 ", "all of them at half", g_heard);
    g_heard.clear(), undo::loudness(0.5f), undo::loudness(NAN), undo::loudness(2);
    check(g_heard.empty(), "the same again, or no number: nothing");
    check(undo::soundVolume(A, all, 0.8f) && !undo::soundVolume(B, all, 1) && !undo::soundVolume(A, all, NAN) && g_heard == "volume 0.4 ", "one's own volume is under that", g_heard);
    g_heard.clear(), undo::loudness(0), undo::loudness(1);
    check(g_heard == "volume 0 volume 0 volume 0 volume 1 volume 1 volume 0.8 ", "silent, and back as each was", g_heard);
    const int gone = undo::sound(A, L"a", place(1), 10, 1, true, &hit, car(1));
    check(undo::soundPlaying(A, gone) && !undo::soundPlaying(B, gone), "it plays, for its owner");
    g.car[1].there = false, frame(1.1), frame();
    check(!undo::owns(A, Kind::Sound, gone) && !g.sounds.count(gone) && !undo::g_following, "it stops with its car");
    undo::setShare(undo::Pool::Sounds, 4);
    check(undo::sound(A, L"a", place(1), 10, 1, true, &hit) && !undo::sound(A, L"a", place(1), 10, 1, true, &hit) && hit == undo::Limit::Share && undo::sound(B, L"a", place(1), 10, 1, true, &hit) && hit == undo::Limit::None, "its share of sounds");
    g.sounds.begin()->second = false, frame(1.1);
    check(undo::sound(A, L"a", place(1), 10, 1, true, &hit), "one that's over makes room");
    undo::stop(A, "a"), undo::stop(B, "b");
    g.car[0].there = g.car[1].there = true;
    check(gameNow() == start && !g.bad, "stopped: silent");
}
static void testOwned() {
    fresh();
    undo::Limit hit = undo::Limit::None;
    const auto tag = [](int c) { return g_owners.count(ownerKey(car(c))) ? g_owners[ownerKey(car(c))] : std::string(); };
    check(undo::set(A, undo::owned(car(0)), who("a")) && tag(0) == "a" && undo::set(A, undo::owned(car(0)), who("a")) && undo::count(A, Kind::Owned) == 1, "marked, and the same again");
    check(!undo::set(B, undo::owned(car(0)), who("b")) && tag(0) == "a" && !undo::unset(B, undo::owned(car(0))), "nobody else gets it");
    g_owners[ownerKey(car(1))] = "another mod";
    check(!undo::set(A, undo::owned(car(1)), who("a")) && tag(1) == "another mod", "nor one that's another mod's");
    check(!undo::set(A, undo::owned(car(2)), who("")) && !undo::set(A, undo::owned(car(2)), who(std::string(65, 'x').c_str())) && !undo::set(A, undo::owned(Entity{}), who("a")) && !g.bad, "a name of 1 to 64 bytes, on something");
    check(undo::unset(A, undo::owned(car(0))) && tag(0).empty() && undo::set(B, undo::owned(car(0)), who("b")) && tag(0) == "b", "taken off: free again");
    g_owners[ownerKey(car(0))] = "another mod";
    undo::stop(B, "b");
    check(tag(0) == "another mod" && undo::g_tags.empty(), "one that another mod wrote over since is left as it is");
    check(undo::set(A, undo::owned(car(2)), who("a")) && undo::set(A, undo::owned(ped(0)), who("a")), "a car and a ped");
    g.car[2].there = false, frame(1.1);
    check(undo::count(A, Kind::Owned) == 1, "a car that's gone is forgotten");
    undo::setShare(undo::Pool::Owned, 1);
    check(!undo::set(A, undo::owned(car(3)), who("a"), &hit) && hit == undo::Limit::Share, "its share");
    g_owners[ownerKey(car(2))] = "another mod";
    check(!undo::set(A, undo::owned(car(2)), who("a")) && tag(2) == "another mod", "one that another mod wrote over since isn't taken back");
    undo::allAddons();
    check(undo::count(A, Kind::Owned) == 1, "Turn Everything Off leaves it: it changes nothing in the game");
    undo::stop(A, "a");
    g_owners.erase(ownerKey(car(1))), g_owners.erase(ownerKey(car(0))), g_owners.erase(ownerKey(car(2)));
    check(g_owners.empty() && !g.bad && undo::g_list.empty(), "stopped: none left");
}
static void testAsked() {
    fresh();
    const Value rain = preset("rain"), other = preset("rain", 0.5f);
    check(undo::preset(A) == undo::Preset::None && !undo::same(A, kSlot, rain), "none yet");
    undo::set(A, kSlot, rain);
    check(undo::preset(A) == undo::Preset::Waiting && undo::same(A, kSlot, rain) && !undo::same(A, kSlot, other) && !undo::same(B, kSlot, rain), "asked for: it waits");
    frames(60);
    check(undo::preset(A) == undo::Preset::On, "then it's on");
    undo::set(B, kSlot, other), frames(60);
    check(undo::preset(A) == undo::Preset::Covered && undo::preset(B) == undo::Preset::On && undo::same(A, kSlot, rain), "covered by another's");
    undo::unset(B, kSlot), frames(60);
    check(undo::preset(A) == undo::Preset::On && !undo::noPreset(hashOf("no such look")), "on again");
    undo::set(A, kSlot, preset("no such look")), frames(120);
    check(undo::preset(A) == undo::Preset::None && undo::noPreset(hashOf("no such look")) && logged("has no picture preset") == 1, "one the game hasn't got is dropped, and known for a while");
    frames(11, 1);
    check(!undo::noPreset(hashOf("no such look")), "not for ever");
    undo::set(A, undo::pictureValue(5), num(1)), undo::set(A, undo::pictureValue(6), num(1)), undo::set(B, undo::pictureValue(5), num(2));
    check(undo::unsetAll(A, Kind::PictureValue) && g.vars.size() == 1 && g.vars[5] == 2 && !undo::unsetAll(A, Kind::PictureValue) && !undo::unsetAll(A, Kind::Marker), "all of one kind, and only one's own");
    undo::stop(A, "a"), undo::stop(B, "b");
}

#include "undo_clothes_tests.inl"
// ============================================================================================
//  Bodies: the parts of one, and Body Shape's right of way
// ============================================================================================
static float bodyNow(int p, uint32_t id) { return bodyAt(p, id); }
static void testBodies() {
    fresh();
    const Key fat = undo::bodyPart(ped(0), 1), size = undo::bodyPart(ped(0), 5);
    check(undo::set(A, fat, part(0.8f, 2)) && bodyNow(0, 1) == 0.8f && bodyNow(0, 2) == 0, "more of a part with two controls: the one for less goes to 0");
    float v = 0.8f, less = 0, other = 0.7f;
    check(undo::bodyOwn(ped(0), 1, &v) && v == stockBody(0, 1) && undo::bodyOwn(ped(0), 2, &less) && less == stockBody(0, 2) && !undo::bodyOwn(ped(0), 1, &other) && other == 0.7f && !undo::bodyOwn(ped(1), 1, &other), "the game's own value, of both, and only under ours");
    check(undo::set(B, fat, part(-0.5f, 2)) && bodyNow(0, 1) == 0 && bodyNow(0, 2) == 0.5f && undo::set(A, size, part(-0.5f)) && bodyNow(0, 5) == -0.5f, "less of it, by another; and of one with one control");
    v = 0;
    check(undo::bodyOwn(ped(0), 1, &v) && v == stockBody(0, 1), "the own one is still the game's");
    const int calls = g.calls;
    frames(3, 1.1);
    check(g.calls - calls == 3, "nothing to do: one look a second for a whole body", std::to_string(g.calls - calls));
    check(!undo::set(B, fat, part(-3, 2)) && bodyNow(0, 1) == 0 && bodyNow(0, 2) == 0.5f && !undo::set(C, undo::bodyPart(ped(1), 3), part(-3, 4)) && gameNow().find("body 1.") == std::string::npos, "refused at the second control: both are as they were");
    check(!undo::set(A, undo::bodyPart(ped(0), 9), part(1)) && !undo::set(A, undo::bodyPart(ped(0), 1), part(std::nanf(""), 2)) && !undo::set(A, undo::bodyPart(ped(0), 0), part(1)), "no such control, no number, no control");
    undo::stop(B, "b");
    check(bodyNow(0, 1) == 0.8f && bodyNow(0, 2) == 0, "the one below is back");
    undo::stop(A, "a");
    check(gameNow().find("body") == std::string::npos && undo::g_parts.empty(), "and then the game's own");

    // The game sets it back
    fresh();
    undo::set(A, fat, part(0.8f, 2));
    bodyAt(0, 1) = 0.33f, frame(1.1);
    check(bodyNow(0, 1) == 0.8f, "the game set it back: on again within a second");
    undo::unset(A, fat);
    check(bodyNow(0, 1) == 0.33f && bodyNow(0, 2) == stockBody(0, 2), "undone: what the game had last");
    undo::set(A, fat, part(0.8f, 2)), bodyAt(0, 1) = 0.4f, undo::stop(A, "a");
    check(bodyNow(0, 1) == 0.4f, "changed by the game just before the undo: it keeps that");
    undo::set(B, size, part(0.8f));
    int back = 0;
    for (int i = 0; i < 30; ++i) bodyAt(0, 5) = 0.2f, frame(1.1), back += bodyNow(0, 5) == 0.8f;
    check(back == 5 && logged("keeps setting body control 00000005 back") == 1 && undo::count(B, Kind::BodyPart) == 1, "again and again: left to the game, said once", std::to_string(back));
    check(undo::set(B, size, part(0.9f)) && bodyNow(0, 5) == 0.9f, "set anew: tried again");
    bodyAt(0, 5) = 0.2f, undo::stop(B, "b");
    check(bodyNow(0, 5) == 0.2f && undo::g_parts.empty(), "stopped");
    for (int i = 0; i < 12; ++i) undo::set(C, fat, part(0.8f, 2)), bodyAt(0, 1) = 0.2f, frame(5), back += bodyNow(0, 1) == 0.8f;
    check(back == 17, "every few seconds: put back each time", std::to_string(back));

    // Body Shape
    fresh();
    undo::set(A, fat, part(0.8f, 2)), undo::set(A, undo::boneTurn(ped(0), 7), num(5)), undo::set(A, undo::boneMove(ped(0), 7), moveBy(0.5f));
    g.holds = {{ped(0).a, 1}, {ped(0).a, 7}};
    float base = bodyNow(0, 1), base2 = bodyNow(0, 2);
    undo::bodyOwn(ped(0), 1, &base), undo::bodyOwn(ped(0), 2, &base2);
    bodyAt(0, 1) = 1.2f, frame(1.1);
    check(base == stockBody(0, 1) && bodyNow(0, 1) == 1.2f && !g.bone[0].on && undo::count(A, Kind::BodyPart) == 1 && undo::count(A, Kind::BoneTurn) == 1, "the player sets it in Body Shape: ours waits, bones too");
    v = 0.8f;
    check(!undo::bodyOwn(ped(0), 1, &v) && undo::set(B, fat, part(0.6f, 2)) && undo::set(B, undo::boneTurn(ped(0), 7), num(9)) && bodyNow(0, 1) == 1.2f && !g.bone[0].on, "another one waits with it");
    undo::unset(B, fat), undo::unset(B, undo::boneTurn(ped(0), 7));
    check(bodyNow(0, 1) == 1.2f && !g.bone[0].on, "undone while it waits: Body Shape's stays");
    g.holds.clear(), bodyAt(0, 1) = base, bodyAt(0, 2) = base2, frame(1.1);
    check(bodyNow(0, 1) == 0.8f && g.bone[0].on && g.bone[0].turn && g.bone[0].move, "the player's is gone: ours is back");
    undo::stop(A, "a");
    check(gameNow().find("body") == std::string::npos && !g.bone[0].on && undo::g_boneWaits.empty() && !g.bad, "stopped: as it was");
    g.holds = {{ped(0).a, 1}, {ped(0).a, 7}}, bodyAt(0, 1) = 1.2f;
    undo::set(C, fat, part(0.8f, 2)), undo::set(C, undo::boneMove(ped(0), 7), moveBy(0.5f)), undo::stop(C, "c");
    check(bodyNow(0, 1) == 1.2f && undo::g_parts.empty() && undo::g_boneWaits.empty() && !g.bad, "only ever waited: nothing was touched");

    // The ped is in the look of a child: nothing of an addon's is on it, until that look is off (#494)
    fresh();
    undo::set(A, fat, part(0.8f, 2)), undo::set(A, undo::boneTurn(ped(0), 7), num(5));
    g_leftAlone = {ped(0).a}, frame(1.1);
    check(bodyNow(0, 1) == stockBody(0, 1) && bodyNow(0, 2) == stockBody(0, 2) && !g.bone[0].on, "left alone: its own body and bones are back");
    undo::set(B, size, part(0.8f)), undo::set(B, undo::boneMove(ped(0), 7), moveBy(0.5f)), frame(1.1);
    check(bodyNow(0, 5) == stockBody(0, 5) && !g.bone[0].on, "and nothing new goes on");
    g_leftAlone.clear(), frame(1.1);
    check(bodyNow(0, 1) == 0.8f && bodyNow(0, 5) == 0.8f && g.bone[0].turn && g.bone[0].move, "that look is off: they're on again");
    undo::stop(A, "a"), undo::stop(B, "b");
    check(gameNow().find("body") == std::string::npos && !g.bone[0].on && !g.bad, "stopped: as it was");

    // Peds, and how many
    fresh();
    undo::Limit hit = undo::Limit::None;
    undo::setShare(undo::Pool::Bodies, 2);
    for (int p = 0; p < 2; ++p) for (uint32_t id : {1u, 3u, 5u, 6u}) check(undo::set(A, undo::bodyPart(ped(p), id), part(0.5f, id < 5 ? id + 1 : 0)), "all of two bodies");
    check(undo::used(A, undo::Pool::Bodies) == 2 && !undo::set(A, undo::bodyPart(ped(2), 1), part(1, 2), &hit) && hit == undo::Limit::Share && undo::report(A) == "2 changed bodies", "a body is one place", undo::report(A));
    g.ped[1] = false;
    frame(1.1);
    check(undo::used(A, undo::Pool::Bodies) == 1 && undo::g_parts.size() == 4 && undo::set(A, undo::bodyPart(ped(2), 1), part(1, 2)), "a ped that's gone makes room, and is forgotten");
    g.ped[2] = false;
    undo::stop(A, "a");
    check(undo::g_parts.empty() && !g.bad, "one that went a moment ago isn't asked");
}
// Whatever goes wrong: a value of an addon that's on the ped is known, so Body Shape never saves it as the character's own.
static void testBodyKept() {
    const Key fat = undo::bodyPart(ped(0), 1);
    const auto base = [](uint32_t id = 1) { float v = bodyNow(0, id); undo::bodyOwn(ped(0), id, &v); return v == stockBody(0, id); };  // what readBase would save
    const auto isOwn = [] { return gameNow().find("body") == std::string::npos && undo::g_parts.empty(); };
    fresh();
    undo::set(A, fat, part(0.8f, 2)), frame(1.1);
    g_unread = true, bodyAt(0, 2) = 0, frame(1.1), g_unread = false;
    frame(1.1), frame(1.1);
    undo::stop(A, "a");
    check(isOwn(), "stopped 2 s after a body couldn't be read: it's asked again, and is its own");

    fresh();
    undo::set(A, fat, part(0.8f, 2)), undo::set(A, undo::bodyPart(ped(0), 5), part(0.7f)), frame(1.1);
    g_unread = true, undo::stop(A, "a");
    check(bodyNow(0, 1) == 0.8f && base() && base(2) && base(5) && undo::g_parts.size() == 2, "stopped while it can't be read: still known as the addon's");
    const int asked = g_bodyAsked;
    for (int i = 0; i < 3000; ++i) frame(0.02);
    check(base() && g_bodyAsked - asked <= 8 && logged("own body can't be put back") == 1, "a minute long: asked now and then, said once", std::to_string(g_bodyAsked - asked));
    g_unread = false, frames(70, 1.1);
    check(isOwn(), "read again: it's put back");

    fresh();
    undo::set(A, fat, part(0.8f, 2)), g_unset = true, undo::unset(A, fat);
    check(base() && base(2) && !undo::g_parts.empty(), "it can't be set: still known");
    check(!undo::set(B, fat, part(0.5f, 2)) && base(), "another one is refused then, and it's still known");
    g_unset = false, undo::set(B, fat, part(0.5f, 2)), undo::stop(B, "b");
    check(isOwn(), "another one takes it over: over the right own value");

    fresh();
    undo::set(A, fat, part(0.8f, 2)), g_unread = true, undo::stop(A, "a"), g.ped[0] = false, frames(12, 1.1);
    check(undo::g_parts.empty() && !g.bad, "a ped that goes meanwhile is forgotten");

    fresh();
    undo::set(A, fat, part(0.8f, 2)), g.loading = true, undo::stop(A, "a");
    check(!undo::g_parts.empty(), "stopped in a loading screen, where no ped is there: kept");
    g.loading = false, frames(12, 1.1);
    check(isOwn(), "and put back after it");

    // The slider's first move and the addon's end in one frame, before Body Shape has read the character's own
    for (const int way : {0, 1, 2}) {
        fresh();
        undo::set(A, fat, part(0.8f, 2)), g.holds = {{ped(0).a, 1}};
        if (way == 0) undo::stop(A, "a");
        else if (way == 1) undo::unset(A, fat);
        else undo::set(B, fat, part(0.6f, 2));
        check(base() && base(2) && bodyNow(0, 1) == stockBody(0, 1) && !g.bad, "Body Shape begins in the same frame, way " + std::to_string(way));
    }
    fresh();
    undo::set(A, fat, part(0.8f, 2)), g.holds = {{ped(0).a, 1}}, g_unread = true, undo::set(B, fat, part(0.6f, 2));
    check(base() && base(2), "and it can't be read just then: still known");
    bodyAt(0, 1) = 1.2f, g_unread = false, frames(12, 1.1), undo::stop(A, "a"), undo::stop(B, "b");
    check(bodyNow(0, 1) == 1.2f && undo::g_parts.empty(), "Body Shape's own value is left alone");

    // A set that's refused, or that faults, at any call, and can't be taken back
    fresh();
    g.faultIn = 0, g_unset = false;
    undo::set(A, fat, part(0.8f, 2));
    check(!undo::set(B, fat, part(-3, 2)) && base() && base(2), "refused at its second control: known");
    for (const bool after : {false, true}) for (int n = 1; n < 6; ++n) for (const bool had : {false, true}) {
        fresh();
        if (had) undo::set(A, fat, part(0.8f, 2));
        g.faultIn = n, g.faultAfter = after;
        survives([&] { undo::set(B, fat, part(-3, 2)); });
        g.faultIn = 0;
        check(base() && base(2), "a fault at call " + std::to_string(n) + (after ? ", after it" : ", before it") + ": known");
        undo::stop(B, "b"), undo::stop(A, "a"), frames(12, 1.1);
        check(isOwn(), "and put back");
    }

    // An Insert reload
    fresh(), undo::start();
    undo::set(A, fat, part(0.8f, 2)), undo::set(A, undo::bodyPart(ped(1), 5), part(-0.4f)), g_unread = true, g_unloadHandler();
    newKerosene(), undo::start();
    check(bodyNow(0, 1) == 0.8f && base() && base(2) && undo::g_parts.size() == 2, "an unload that can't read it: the next Kerosene knows it");
    g_unread = false, frame(1.1);
    check(isOwn(), "and puts it back");
    g_unloadHandler(), newKerosene(), undo::start();
    check(undo::g_parts.empty(), "once");
    for (const char* bad : {"x", "1 2 3", "1 2 0 0 0 0 0 0 0 0;", "1 2 3 0 7F800000 0 0 0 0 0;", ";;;"}) {
        SetEnvironmentVariableA("KEROSENE_BODIES", bad), undo::start();
        check(undo::g_parts.empty(), std::string("nonsense in the mark: ") + bad);
    }
}
// The same at random: whatever fails and whenever, Body Shape would read the character's own, and in the end it's on the ped.
static void bodyKeptRun(int steps) {
    fresh(), undo::start();
    for (int i = 1; i < 5; ++i) renew(i);
    std::string wrong, what;
    int failed = 0, reloads = 0;
    bool wrote[2] = {};  // Body Shape has set its own value
    const uint32_t ids[2][2] = {{1, 2}, {5, 0}};
    for (int step = 0; step < steps && wrong.empty(); ++step) {
        const int i = int(rnd(2)), who = int(1 + rnd(4)), pick = int(rnd(100));
        const Key k = undo::bodyPart(ped(0), ids[i][0]);
        const bool held = g.holds.count({ped(0).a, ids[i][0]}) != 0;
        if (chance(20)) g_unread = !g_unread;
        if (chance(20)) g_unset = !g_unset;
        g.faultIn = chance(10) ? int(1 + rnd(4)) : 0, g.faultAfter = chance(2);
        what = std::to_string(step) + ": " + std::to_string(pick) + " part " + std::to_string(i) + " by " + std::to_string(who);
        if (pick < 45) {
            if (!survives([&] { failed += !undo::set(g_owner[who], k, part(chance(9) ? -3.f : 0.25f * float(rnd(9)) - 1.06f, ids[i][1])); })) ++failed, g.faultIn = 0, undo::stop(g_owner[who], "faulted"), renew(who);
        } else if (pick < 60) undo::unset(g_owner[who], k);
        else if (pick < 66) undo::stop(g_owner[who], "x"), renew(who);
        else if (pick < 72) {
            g.faultIn = 0;
            if (!held) g.holds.insert({ped(0).a, ids[i][0]});
            else {
                for (uint32_t id : ids[i]) if (id && wrote[i]) bodyAt(0, id) = stockBody(0, id);
                g.holds.erase({ped(0).a, ids[i][0]}), wrote[i] = false;
            }
        } else if (pick < 76 && held) {
            for (uint32_t id : ids[i]) if (id) bodyAt(0, id) = 1.23f;
            wrote[i] = true;
        } else if (pick < 77) {
            g.faultIn = 0, ++reloads, g_unloadHandler(), newKerosene(), undo::start();
            for (int n = 1; n < 5; ++n) renew(n);
        } else survives([&] { frame(chance(2) ? 1.1 : 0.016); });
        g.faultIn = 0;
        for (int x = 0; x < 2; ++x) for (uint32_t id : ids[x]) {
            if (!id || wrote[x]) continue;
            float v = bodyAt(0, id);
            undo::bodyOwn(ped(0), id, &v);
            if (v != stockBody(0, id)) wrong = "control " + std::to_string(id) + " would be saved as " + std::to_string(v);
        }
        if (g.bad) wrong = "a call that must never be made";
    }
    check(wrong.empty(), "a body's own value at random: " + what, wrong);
    for (int x = 0; x < 2; ++x) for (uint32_t id : ids[x]) if (id && wrote[x]) bodyAt(0, id) = stockBody(0, id);
    g.holds.clear(), g_unread = g_unset = false, undo::allAddons(), frames(120, 1.1);
    check(gameNow().find("body") == std::string::npos && undo::g_parts.empty(), "and in the end it's on the ped", gameNow());
    printf("bodies kept: %d steps, %d sets failed, %d reloads\n", steps, failed, reloads);
}
// Everything at random, against the plain rule: the latest one set shows, unless Body Shape has the part.
static void bodyRun(int steps) {
    fresh();
    struct Lay { int who; float v; };
    static constexpr uint32_t kPart[] = {1, 3, 5, 6};
    std::vector<Lay> at[kPeds][4];
    std::map<std::pair<int, uint32_t>, float> own;  // the game's
    const auto less = [](int i) { return i < 2 ? kPart[i] + 1 : 0u; };
    const auto held = [](int p, int i) { return g.holds.count({ped(p).a, kPart[i]}) != 0; };
    const auto ownOf = [&](int p, uint32_t id) { return own.emplace(std::pair<int, uint32_t>{p, id}, stockBody(p, id)).first->second; };
    const auto settle = [&](int p, int i) { while (!held(p, i) && !at[p][i].empty() && (at[p][i].back().v == 3 || (at[p][i].back().v == -3 && less(i)))) at[p][i].pop_back(); };
    const auto drop = [&](int who) { for (int p = 0; p < kPeds; ++p) for (int i = 0; i < 4; ++i) {
        at[p][i].erase(std::remove_if(at[p][i].begin(), at[p][i].end(), [who](const Lay& l) { return l.who == who; }), at[p][i].end());
        settle(p, i);
    } };
    for (int i = 1; i < 5; ++i) renew(i);
    int done[8] = {}, faults = 0;
    std::string wrong, what;
    for (int step = 0; step < steps && wrong.empty(); ++step) {
        const int p = int(rnd(kPeds)), i = int(rnd(4)), who = int(1 + rnd(4)), pick = int(rnd(100));
        const Key k = undo::bodyPart(ped(p), kPart[i]);
        auto& here = at[p][i];
        const auto mine = [&] { return std::find_if(here.begin(), here.end(), [who](const Lay& l) { return l.who == who; }); };
        g.faultIn = chance(20) ? int(1 + rnd(4)) : 0, g.faultAfter = chance(2);
        const bool may = g.faultIn != 0;
        what = std::to_string(step) + ": ped " + std::to_string(p) + " part " + std::to_string(i) + " by " + std::to_string(who);
        if (pick < 45) {
            const float v = chance(9) ? (chance(2) ? 3.f : -3.f) : 0.25f * float(rnd(9)) - 1;
            const bool bad = std::fabs(v) == 3 && !held(p, i) && !(v < 0 && !less(i));
            const bool want = g.ped[p] && !bad;
            bool got = false;
            what += " set " + std::to_string(v);
            if (!survives([&] { got = undo::set(g_owner[who], k, part(v, less(i))); })) {
                g.faultIn = 0, ++faults;
                undo::stop(g_owner[who], "faulted"), renew(who), drop(who);
            } else if (got != want) wrong = "the wrong answer";
            else if (want) {
                if (mine() != here.end()) here.erase(mine());
                here.push_back({who, v});
            }
            ++done[0];
        } else if (pick < 60) {
            what += " unset";
            if (mine() != here.end()) here.erase(mine());
            settle(p, i), undo::unset(g_owner[who], k), ++done[1];
        } else if (pick < 63) {
            what += " stop";
            undo::stop(g_owner[who], "x"), renew(who), drop(who), ++done[2];
        } else if (pick < 73) {  // the player moves a slider, or puts it back to 0
            g.faultIn = 0;
            if (!g.ped[p]) continue;
            what += held(p, i) ? " let go" : " held";
            for (uint32_t id : {kPart[i], less(i)}) {
                if (!id) continue;
                if (held(p, i)) { bodyAt(p, id) = ownOf(p, id); continue; }
                float base = bodyAt(p, id);
                undo::bodyOwn(ped(p), id, &base);
                if (base != ownOf(p, id)) wrong = "Body Shape would have saved an addon's value";
                bodyAt(p, id) = 1.23f;
            }
            if (held(p, i)) g.holds.erase({ped(p).a, kPart[i]});
            else g.holds.insert({ped(p).a, kPart[i]});
            frame(1.1), settle(p, i), ++done[3];
        } else if (pick < 78) {  // the game sets another value. Seldom enough that it isn't left to it
            g.faultIn = 0;
            if (!g.ped[p] || held(p, i)) continue;
            what += " set back";
            bodyAt(p, kPart[i]) = own[{p, kPart[i]}] = 0.001f * float(10 + rnd(90));
            if (chance(2)) frame(1.1);
            else if (chance(2)) undo::allAddons(), drop(1), drop(2), drop(3), drop(4);
            else frame(1.1);
            for (int n = 0; n < 4; ++n) frame(4);
            ++done[4];
        } else if (pick < 80) {
            what += " gone";
            if (g.ped[p]) {
                g.ped[p] = false, g.faultIn = 0;
                for (int x = 0; x < 4; ++x) {
                    at[p][x].clear(), g.holds.erase({ped(p).a, kPart[x]});
                    for (uint32_t id : {kPart[x], less(x)}) own.erase({p, id}), g.body.erase({p, id});
                }
                frame(1.1);
            } else g.ped[p] = true;
            ++done[5];
        } else frame(chance(2) ? 1.1 : 0.016);
        g.faultIn = 0;
        if (may) frame(1.1), frame(1.1);
        for (int q = 0; q < kPeds && wrong.empty(); ++q) for (int x = 0; x < 4; ++x) {
            if (!g.ped[q]) continue;
            const float v = at[q][x].empty() ? 0 : at[q][x].back().v;
            for (uint32_t id : {kPart[x], less(x)}) {
                if (!id) continue;
                const float want = held(q, x) ? 1.23f : at[q][x].empty() ? ownOf(q, id) : id != kPart[x] ? std::max(-v, 0.f) : less(x) ? std::max(v, 0.f) : v;
                if (bodyAt(q, id) != want) wrong = "ped " + std::to_string(q) + " control " + std::to_string(id) + " is " + std::to_string(bodyAt(q, id)) + ", not " + std::to_string(want);
            }
        }
        if (g.bad) wrong = "a call that must never be made";
    }
    check(wrong.empty(), "bodies at random: " + what, wrong);
    for (int i = 1; i < 5; ++i) undo::stop(g_owner[i], "x");
    check(undo::g_parts.empty(), "bodies at random: nothing is left to remember");
    printf("bodies: %d sets, %d unsets, %d stops, %d by the player, %d by the game, %d peds came or went, %d faults\n", done[0], done[1], done[2], done[3], done[4], done[5], faults);
}

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    testBasics();
    testChanges();
    testStacks();
    testHandling();
    testBones();
    testBodies();
    testBodyKept();
    testShares();
    testThings();
    testMarkers();
    testCars();
    testSiren();
    testUnsetAll();
    testOwn();
    testGrip();
    testSirenCalls();
    testOwnSiren();
    testVanished();
    testInPlace();
    testRadio();
    testSongs();
    testVise();
    testRadioBack();
    testPreset();
    testUnload();
    testFaults();
    testBroken();
    testCaller();
    testSlow();
    testIdle();
    testSounds();
    testOwned();
    testAsked();
    testObjective();
    testPrompts();
    testBoxes();
    testAlerts();
    testPageBackground();
    testMessages();
    testClothes();
    messageRun(60000);
    testValuesAtRandom();
    randomRun(100000, false);
    randomRun(100000, true);  // the index lags after a clear as well
    bodyRun(60000);
    bodyKeptRun(200000);
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}
