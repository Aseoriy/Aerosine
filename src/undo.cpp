// Kerosene - what addons change in the game, and the way back (0.15.0): what undo.h promises. One table row per kind
// (kRows) puts a change in the game and takes it off; the rest is the same for all of them.
//
// A call into ViceHook or the game can fault. Putting a change on is guarded where the addon is called, further out, and
// goes past every destructor here: so a value is in the list before that call. (A marker, a sound or a message can't be: its
// id comes with the answer.) An undo has no such guard around it (the addon is gone, or it's the frame's own work), so each
// step of one is guarded here (safely), and what is to be undone is in g_todo before anything leaves the list: a step that
// faulted is done again, the others go on.
#include "kerosene.h"
#include "bodyshape.h"
#include "game_values.h"
#include "radio_songs.h"
#include "undo.h"
#include "look_dress.h"
#include "vhx.h"

#include <atomic>
#include <initializer_list>
#include <iterator>
#include <map>
#include <set>
#include <tuple>

namespace undo {
namespace {
const char kMe = 0;
}
const Owner kKerosene = &kMe;

namespace {
constexpr int kKinds = int(Kind::Count);
constexpr double kEvery = 1.0;    // seconds between two looks at what's gone
constexpr double kLookAgain = 0.015;  // and before a refusal: about a frame, however many are refused in it
constexpr double kNew = 1.0;      // a marker this new isn't asked about: the game may not know it yet
constexpr int kKeptTries = 5;     // a map marker the game kept
constexpr int kTuneTries = 5;     // giving the car's radio its own choice back
constexpr double kTuneShows = 1.0;  // by then radioStationNow tells what came of it
constexpr size_t kOurs = 32;      // stations of ours that are remembered
constexpr double kSirenLook = 0.25;
constexpr double kSlowMs = 50;    // a change that takes this long is logged
constexpr int kFixTries = 3;      // an undo step that faulted
constexpr int kPresetFrames = 10; // as long as ViceHook's timecycleSet waits for a preset's index
constexpr double kGone = 0.25;    // as long as the index of a modifier that was cleared can go on showing, and
constexpr int kGoneFrames = 5;    // at least so many frames
constexpr int kAny = -2;          // it was cleared before its index was known
constexpr size_t kLabelText = 511;  // ViceHook's textLabelSet takes no more bytes
constexpr double kAgain = 5, kAgainMost = 60;  // seconds until an objective or a prompt that the game dropped is put on again:
                                               // twice as long each time that doesn't help
constexpr double kAnswerNew = 0.9, kAnswerKept = 10;  // a pop-up's answer that nobody asks for: a look later the same pop-up
                                                      // is a new one, and then it's forgotten
constexpr double kOverdue = 60;   // a hint or notice that the game still has when its time is over may stay this much longer
constexpr int kPools = int(Pool::Count);
constexpr size_t kOwnerText = 64;  // the longest name that ViceHook's entityOwnerSet takes
// ViceHook has 256 labels, and its own pause menu rows and the radio stations use some. It holds the weight of 32 cars.
constexpr int kMost[] = {64, 14, 192, 128, 32, 64, 16, 192, 512, 128, 128, 128, 128, 16};
static_assert(std::size(kMost) == size_t(kPools), "a number for each Pool");
// Kept by the process, so they outlive an Insert reload.
constexpr const char* kTunedMark = "KEROSENE_RADIO_TUNED";
constexpr const char* kStrengthMark = "KEROSENE_PRESET_STRENGTH";

struct Entry {
    Owner owner = nullptr;
    Key key;        // a thing: its kind, for a marker the car or ped it's on (a and b, 0: at a place), for a notice its look (sub)
    int id = 0;     // a thing: ViceHook's id of it
    Value value;
    float own = 0;     // a handling value: what the car had before anybody set it here. The same in all entries of its key
    double since = 0;  // a marker: when it was made. A pop-up's answer: when it was taken
    int answer = 0;    // a pop-up that was answered: ViceHook's page is closed, and poll() tells it once
    bool old = false;  // and it had a second to ask
};
struct Todo {
    Key key;
    int id;  // a thing's, or a prompt's handle that another took the place of. 0: a value, as the list has it
    int tries;
};
struct Kept {
    int id, tries;
};
// A car whose grip is set here. ViceHook puts back only the wheels it remembers: one that the game made anew in between keeps
// an addon's grip, and when one wheel reads 0 for a frame ViceHook forgets them all (its handlingTick). So the car's own is
// set on every wheel before a reset, and it's read again after it. The first wheel is the only one that can be read.
struct Grip {
    uint64_t a, b;
    float own;
    float last, next;  // what was set last, and what is being set now
    bool lost;         // ViceHook forgot what the wheels had, and puts wrong ones back at each reset: the own grip is set
                       // again after it, and stays set for as long as the car is there
    bool blind = false;  // the look at it in each frame faulted: not tried again
};
// A car that traffic stops for, once however many want it: the game's list has 32 places, and nobody knows if it takes a car
// twice. Not sure: a fault came in between.
struct Siren {
    uint64_t a, b;
    bool sure;
    bool waits = false;  // nobody wants it any more, but its own siren is on
    bool said = false;
    int faults = 0;
};
// The car's radio. ViceHook gives a car its own station back only while the car's list of wishes is the one it wrote into, and the
// game makes a new list when the player gets out and in, with our station in it. After that radioStationTune(0) and
// radioStationRemove leave the radio where it is, so the station from before is remembered here.
struct Radio {
    uint32_t before = 0;         // the last one that wasn't ours. 0: not known
    std::vector<uint32_t> ours;  // tuned here, or removed: the car may still have one of these
    std::vector<uint32_t> gone;  // of those, the ones that were only removed, never tuned here
    bool look = false;           // see what the radio is on, from then on
    double from = 0;
    int tries = 0;
};
// A station of ours, as it's in the game now. Not sure: a fault came in between, so it may be there or not.
struct Station {
    uint32_t hash;
    bool sure;
    std::string name;
    std::wstring path;
    uint64_t icon;
};
// With VISE: a station's place on the radio wheel. It's there until the game is closed, also while nobody wants the station.
struct Place {
    uint32_t hash;
    std::string name;
};
// The game's one script timecycle modifier, while one of ours is on it. The index the game gives it is known only some
// frames later (3282 for w_mod_precip_0, read -1 at first): until then it isn't sure.
struct Slot {
    bool on = false, sure = false;
    bool addon = false;  // an addon's, not Kerosene's
    uint32_t hash = 0;
    int index = -1;      // not sure yet: the one it's known to have, if any
    int before = -1;     // the index when it was put on: the game goes on giving that one at first
    bool mine = false;   // and that was one of ours too
    int frames = 0;      // since then
    int faults = 0;      // looks at the index that faulted
    double fade = 0;     // seconds of the game's time left until its fade is over: slow motion and a pause make it take longer
};
// The one we cleared last: its index can still show for a moment, as the one before a new one's does.
struct Gone {
    int index = -1, frames = 0;
    double until = 0;
};
// The objective line. Next: what is being put there now; after a fault either of the two can be on it.
struct Line {
    std::string last, next;
    double put = 0, wait = kAgain;
};
struct Tag {  // what we wrote on a car, ped or object: whose it is. Another plugin can have written its own over it since
    uint64_t a, b;
    std::string who;
};
// A control's prompt in the game. Handle 0: it has none now, and one is tried again.
struct Button {
    uint32_t action;
    int handle;
    std::string text;
    double put, wait;
};

std::vector<Entry> g_list;  // oldest set first, so the last one with a key is its top
std::vector<Todo> g_todo;   // taken from the back
std::vector<Kept> g_kept;
std::vector<Station> g_stations;
std::vector<Place> g_places;
std::vector<uint32_t> g_noIcon;  // stations that VISE took no icon for: said once each
std::vector<Grip> g_grips;
std::vector<Siren> g_sirens;
Radio g_radio;
Line g_line;
std::vector<Button> g_buttons;
bool g_saidKind[kKinds] = {};  // what the game does with a kind of message, said once
double g_sirenNext = 0;  // no look at a car's own siren until then
std::vector<Owner> g_closed;
int g_share[kPools] = {kMost[0], kMost[1], kMost[2], kMost[3], kMost[4], kMost[5], kMost[6], kMost[7], kMost[8], kMost[9], kMost[10], kMost[11]};
float g_loud = 1;         // of all sounds
std::vector<std::pair<uint32_t, double>> g_missing;  // presets the game hasn't got, and until when they aren't asked for again
constexpr double kMissing = 10;
bool g_following = false; // a sound is on a car, ped or object
std::vector<Tag> g_tags;
std::vector<std::pair<uint32_t, int>> g_known;  // each preset the game has taken on, and its index: the same every time
Slot g_slot;
Gone g_gone;
bool g_strength = false;  // the game's modifier strength is still an addon's. kStrengthMark says the same
int g_untune = 0;     // tries left to give the car's radio its own choice back
bool g_down = false;  // ViceHook is unloading Kerosene: no fiber, and nothing may be set any more
bool g_poseFirst = false;
bool g_busy = false;  // there's something to look after
std::vector<std::string> g_saidFault;  // what faulted
double g_next = 0;
double g_look[kPools] = {};  // no look before a refusal until then

// False: F faulted. A function of its own, not inlined: __try and destructors don't go together.
#ifdef _WIN32
template <class F>
__declspec(noinline) bool safely(const F& f) {
    __try {
        f();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
#else
template <class F>
bool safely(const F& f) {
    try { f(); return true; } catch (...) { return false; }
}
#endif
// The same for what's done each second anyway: said once for each thing.
template <class F>
void look(const char* what, const F& f) {
    if (safely(f) || std::find(g_saidFault.begin(), g_saidFault.end(), what) != g_saidFault.end()) return;
    g_saidFault.push_back(what);
    util::log("undo: looking after a %s faulted: tried again each second", what);
}

void mark(const char* name, bool on) {
#ifdef _WIN32
    SetEnvironmentVariableA(name, on ? "1" : nullptr);
#else
    (void)name, (void)on;
#endif
}
// The radio's: the station from before and ours, for the next Kerosene.
void markRadio() {
#ifdef _WIN32
    if (g_radio.ours.empty()) return mark(kTunedMark, false);
    char text[9 * (kOurs + 1) + 1];
    int n = snprintf(text, sizeof text, "%08X", g_radio.before);
    for (uint32_t hash : g_radio.ours) n += snprintf(text + n, sizeof text - size_t(n), " %08X", hash);
    SetEnvironmentVariableA(kTunedMark, text);
#endif
}
void readRadioMark() {
#ifdef _WIN32
    char text[9 * (kOurs + 1) + 1] = {};
    if (GetEnvironmentVariableA(kTunedMark, text, sizeof text) >= sizeof text) return;
    char* at = text;
    g_radio.before = strtoul(at, &at, 16);
    while (*at == ' ') g_radio.ours.push_back(strtoul(at, &at, 16));
#endif
}
bool hasMark(const char* name) {
#ifdef _WIN32
    char v[4] = {};
    return GetEnvironmentVariableA(name, v, sizeof v) != 0;
#else
    return (void)name, false;
#endif
}

bool operator==(const Key& x, const Key& y) { return x.a == y.a && x.b == y.b && x.sub == y.sub && x.kind == y.kind; }
bool thing(Kind k) { return k == Kind::Marker || k == Kind::Sound || (k >= Kind::Hint && k <= Kind::Alert); }
Entity entityOf(const Key& k) {
    Entity e;
    e.a = k.a, e.b = k.b;
    return e;
}

// The place in the list of a key's top, or of one owner's entry. -1: none.
int topOf(const Key& k) {
    for (int i = int(g_list.size()); i-- > 0;)
        if (g_list[i].key == k) return i;
    return -1;
}
int entryOf(Owner o, const Key& k) {
    for (int i = int(g_list.size()); i-- > 0;)
        if (g_list[i].owner == o && g_list[i].key == k) return i;
    return -1;
}
int thingOf(Owner o, Kind kind, int id) {
    for (size_t i = 0; i < g_list.size(); ++i)
        if (g_list[i].id == id && g_list[i].key.kind == kind && g_list[i].owner == o && thing(kind)) return int(i);
    return -1;
}

// Room before ViceHook is asked: afterwards nothing may fail.
template <class T>
void room(std::vector<T>& v, size_t more = 1) {
    if (v.capacity() - v.size() < more) v.reserve(std::max(v.size() + more, v.capacity() * 2));
}
// The radio last, and once: it may be on a station that goes. An old prompt last too: it's found while run() is at another.
void later(const Key& k, int id = 0) {
    if (k.kind == Kind::RadioTune && std::any_of(g_todo.begin(), g_todo.end(), [](const Todo& t) { return t.key.kind == Kind::RadioTune; })) return;
    room(g_todo);
    g_todo.insert(k.kind == Kind::RadioTune || k.kind == Kind::Prompt && id ? g_todo.begin() : g_todo.end(), Todo{k, id, 0});
}

// ---- the kinds ------------------------------------------------------------------------------
bool putTop(const Key& k);
bool playerThere();

// The game stands still while a change is made: a slow one gets a line, so the log says which.
void ifSlow(double since, const char* did, Kind kind);

// The game can drop a marker by itself (a load may do that).
constexpr uint64_t kBlipExists = 0xBF7F4C4E327D05E8ull;  // DOES_BLIP_EXIST
// Markers moved off their car or ped. ViceHook 0.39.0 gives one a new number in the game then: its own calls still take the
// old one, but the game can't be asked about it, so it counts as there until ViceHook has removed it.
std::vector<int> g_renumbered;
bool renumbered(int id) { return std::find(g_renumbered.begin(), g_renumbered.end(), id) != g_renumbered.end(); }
void forgetNumber(int id) { g_renumbered.erase(std::remove(g_renumbered.begin(), g_renumbered.end(), id), g_renumbered.end()); }
bool blipThere(int id) { return renumbered(id) || !game::nativeOk(kBlipExists) || HUD::DOES_BLIP_EXIST(id); }
void markerOff(const Key&, int id) {
    if (vhx::calls().mapMarkerRemove(id) || !blipThere(id)) return forgetNumber(id);
    room(g_kept);
    g_kept.push_back({id, 0});  // the game kept it
}
// ViceHook leaves a marker where its car or ped was last (since 0.39.0 it goes with it).
bool markerThere(Entry& e) {
    if ((e.key.a || e.key.b) && !game::exists(entityOf(e.key))) return false;
    return util::now() - e.since < kNew || blipThere(e.id);
}

void soundOff(const Key&, int id) { vhx::calls().audioStop(id); }
bool soundThere(Entry& e) {
    if ((e.key.a || e.key.b) && !game::exists(entityOf(e.key))) return false;
    return vhx::calls().audioPlaying(e.id) == 1;
}
// Each frame, while there's one on something.
void soundsFollow() {
    g_following = false;
    for (const Entry& e : g_list) {
        if (e.key.kind != Kind::Sound || !(e.key.a || e.key.b)) continue;
        g_following = true;
        const Entity on = entityOf(e.key);
        if (game::exists(on)) vhx::calls().audioMove(e.id, game::coords(on));
    }
}

bool entityThere(Entry& e) { return game::exists(entityOf(e.key)); }

template <class T>
T* ofCar(std::vector<T>& all, const Key& k) {
    const auto at = std::find_if(all.begin(), all.end(), [&k](const T& x) { return x.a == k.a && x.b == k.b; });
    return at == all.end() ? nullptr : &*at;
}
template <class T>
void forget(std::vector<T>& all, const T* one) { all.erase(all.begin() + (one - all.data())); }

bool readHandling(const Key& k, float* out) {
    return vhx::calls().vehicleHandlingGet(entityOf(k), k.sub, out) && std::isfinite(*out);
}
Key gripKey(const Key& k) { return {Kind::Handling, k.a, k.b, VH_HANDLING_GRIP}; }
bool gripSet(Grip& g, float value) {
    const Key k{Kind::Handling, g.a, g.b, VH_HANDLING_GRIP};
    float is = 0;
    if (!readHandling(k, &is)) return false;  // ViceHook would refuse it too, with a line in its log
    if (is != g.last && is != g.next) g.lost = true;
    g.last = is, g.next = value;  // after a fault either of the two was on it, and if this is refused it stays
    const bool ok = vhx::calls().vehicleHandlingSet(entityOf(k), k.sub, value) != FALSE;
    (ok ? g.last : g.next) = ok ? value : g.last;
    return ok;
}
bool handlingOn(Entry& e) {
    if (e.key.sub != VH_HANDLING_GRIP) return vhx::calls().vehicleHandlingSet(entityOf(e.key), e.key.sub, e.value.f[0]) != FALSE;
    Grip* g = ofCar(g_grips, e.key);
    const bool first = !g;
    if (first) {
        room(g_grips);
        g_grips.push_back({e.key.a, e.key.b, e.own, e.own, e.own, false});
        g = &g_grips.back();
    }
    const bool ok = gripSet(*g, e.value.f[0]);
    if (!ok && first) g_grips.pop_back();
    return ok;
}
// ViceHook can only reset the whole car: then what's still wanted on it is set again.
void handlingOff(const Key& k, int) {
    const auto onCar = [&k](const Key& x) { return x.kind == Kind::Handling && x.a == k.a && x.b == k.b; };
    Grip* grip = ofCar(g_grips, k);
    if (grip) gripSet(*grip, grip->own);
    vhx::calls().vehicleHandlingReset(entityOf(k));
    float is = 0;
    if (grip && !(readHandling(gripKey(k), &is) && is == grip->own)) grip->lost = true;
    for (int i = 0; i < int(g_list.size()); ++i) {
        const Key at = g_list[i].key;
        if (!onCar(at) || topOf(at) != i) continue;
        const size_t before = g_list.size();
        putTop(at);
        i -= int(before - g_list.size());  // the refused ones went, and they were here or before
    }
    if (grip && topOf(gripKey(k)) < 0) {
        if (grip->lost) gripSet(*grip, grip->own);
        else forget(g_grips, grip);
    }
    // This car's other fields are done too. The last one is this one: run() takes it off.
    if (!g_todo.empty())
        g_todo.erase(std::remove_if(g_todo.begin(), g_todo.end() - 1, [&](const Todo& t) { return onCar(t.key); }), g_todo.end() - 1);
}

// Body Shape and ViceHook's bones hook the same routine of the game, and Body Shape's hook must be the first there.
bool poseReady() {
    if (!g_poseFirst) g_poseFirst = bodyshape::poseHookFirst();
    return g_poseFirst;
}
bool boneHeld(const Key& k, void (*off)(const Key&, int));  // undo_body.inl: Body Shape uses it now
void boneWait(const Key& k, bool on);
void boneTurnOff(const Key& k, int);
void boneMoveOff(const Key& k, int);
bool boneTurnOn(Entry& e) {
    const float* f = e.value.f;
    if (boneHeld(e.key, boneTurnOff)) return true;
    return poseReady() && vhx::calls().pedBoneRotationSet(entityOf(e.key), int(e.key.sub), f[0], f[1], f[2]);
}
void boneTurnOff(const Key& k, int) {
    boneWait(k, false);
    vhx::calls().pedBoneRotationClear(entityOf(k), int(k.sub));
}
bool boneMoveOn(Entry& e) {
    const float* f = e.value.f;
    if (boneHeld(e.key, boneMoveOff)) return true;
    return poseReady() && vhx::calls().pedBoneTransformSet(entityOf(e.key), int(e.key.sub), f[0], f[1], f[2], f[3], f[4], f[5]);
}
void boneMoveOff(const Key& k, int) {
    boneWait(k, false);
    vhx::calls().pedBoneTransformClear(entityOf(k), int(k.sub));
}

bool pictureOn(Entry& e) { return vhx::calls().timecycleVarSet(uint32_t(e.key.a), e.value.f[0]) != FALSE; }
void pictureOff(const Key& k, int) { vhx::calls().timecycleVarClear(uint32_t(k.a)); }

// ---- the picture preset: the same natives as ViceHook's timecycleSet, which would wait
constexpr uint64_t kTransition = 0x0B7E27F3006D85F6ull;  // SET_TRANSITION_TIMECYCLE_MODIFIER(hash, seconds)
constexpr uint64_t kFrameTime = 0xEB31C3C7A18DFDD6ull;   // GET_FRAME_TIME

bool presetWaiting() { return g_slot.on && !g_slot.sure && (g_slot.frames < kPresetFrames || g_slot.fade > 0); }
// Can this be the index of one we have just cleared?
bool lingers(int index) {
    return (g_gone.frames > 0 || util::now() < g_gone.until) && (g_gone.index == kAny || index == g_gone.index);
}
// Is this index our modifier's? Until it's sure, any can be, but only for as long as the game takes to give it its own.
// After that one it isn't known by is a mission's, unless it was ours before: a name the game doesn't have changes nothing.
bool ours(int index) {
    if (!g_slot.on || g_slot.sure) return g_slot.on && index == g_slot.index;
    return index < 0 || index == g_slot.index || (g_slot.mine && index == g_slot.before) || presetWaiting() || lingers(index);
}
// Somebody else's modifier is on (a mission's): it can't be read, so it couldn't be put back.
bool foreign(int index) { return index >= 0 && !ours(index) && !lingers(index); }

void clearModifier() {
    g_gone.index = g_slot.sure ? g_slot.index : kAny, g_gone.frames = kGoneFrames, g_gone.until = util::now() + kGone;
    g_busy = true;  // tick counts the frames
    GRAPHICS::CLEAR_TIMECYCLE_MODIFIER();
}
void strengthIs(bool addons) {
    if (g_strength != addons) mark(kStrengthMark, addons);
    g_strength = addons;
}

int knownIndex(uint32_t hash) {
    for (const auto& k : g_known)
        if (k.first == hash) return k.second;
    return -1;
}

bool presetOn(Entry& e) {
    if (!game::nativeOk(kTransition)) return false;
    const bool addon = e.owner != kKerosene;
    const uint32_t hash = uint32_t(e.value.u);
    int index = GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX();
    if (addon && foreign(index)) return false;
    const bool early = presetWaiting();
    // The same one again keeps its index, or goes on waiting for it.
    if (!(g_slot.on && g_slot.hash == hash && (g_slot.sure ? index == g_slot.index : early))) {
        // One put on moments ago can still get its index, which isn't this one's: wait until that's over. And nobody can
        // say whose the index is now, so a new name starts from none, or it might never be told from a wrong one.
        const int known = knownIndex(hash);
        if (early && known < 0) clearModifier(), index = -1;
        const bool mine = ours(index);
        g_slot = Slot{};
        g_slot.before = index, g_slot.mine = mine, g_slot.index = known, g_slot.frames = early ? -kPresetFrames : 0;
    }
    g_slot.on = true, g_slot.addon = addon, g_slot.hash = hash;
    g_slot.fade = e.value.f[1] > 0 ? e.value.f[1] * 1.1 + 0.25 : 0;  // the index comes when the fade is over: some to spare
    if (addon) strengthIs(true);
    // The strength first: the game takes the fade's speed from it (strength / seconds), so with the old look's it could take
    // for ever. Not 0, for the same reason.
    GRAPHICS::SET_TIMECYCLE_MODIFIER_STRENGTH(std::max(0.001f, e.value.f[0]));
    vh::invoke<void>(kTransition, hash, e.value.f[1]);
    if (!addon) strengthIs(false);
    return true;
}
// Back to 1 after an addon's, but not while a mission's modifier is on: presetAgain does it then.
void strengthBack() {
    if (!g_strength) return;
    GRAPHICS::SET_TIMECYCLE_MODIFIER_STRENGTH(1.f);
    strengthIs(false);
}
void presetOff(const Key&, int) {
    const int index = GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX();
    if (ours(index)) {
        clearModifier();
        strengthBack();
    } else if (index < 0) {
        strengthBack();
    }
    g_slot = Slot{};
}
// Each frame until the game has given it its index. A name the game doesn't have never gets one.
void presetWatch(double now) {
    const Key slot = picturePreset();
    const int top = topOf(slot);
    if (g_slot.fade > 0) {
        const float dt = game::nativeOk(kFrameTime) ? MISC::GET_FRAME_TIME() : 1.f / 60;
        if (dt > 0 && dt < 1) g_slot.fade -= dt;
    }
    if (++g_slot.frames <= 0 || top < 0) return;
    const int index = GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX();
    if (index >= 0 && (g_slot.index >= 0 ? index == g_slot.index : index != g_slot.before)) {
        if (lingers(index)) return;  // it can still be the one just cleared
        if (g_slot.index < 0) g_known.push_back({g_slot.hash, index});
        g_slot.sure = true, g_slot.index = index;
        return;
    }
    // Kerosene's own modules are the game's: they're waited for as long as it takes.
    if (presetWaiting() || !g_slot.addon || g_slot.index >= 0) return;
    if (!noPreset(g_slot.hash)) {
        if (g_missing.size() >= 32) g_missing.erase(g_missing.begin());
        util::log("undo: the game has no picture preset 0x%08X: taken off again", g_slot.hash);
        g_missing.push_back({g_slot.hash, now + kMissing});
    }
    later(slot);
    g_list.erase(g_list.begin() + top);
}
// Once a second: an addon's preset that the game dropped (a load does that), or that waited for a mission's to go.
void presetAgain() {
    const int top = topOf(picturePreset());
    if (top < 0 ? !g_strength : g_list[top].owner == kKerosene) return;  // weather.cpp looks after Kerosene's
    if (presetWaiting() || GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX() >= 0) return;
    if (top >= 0) presetOn(g_list[top]);
    else strengthBack();
}

// ---- the radio
std::vector<Station>::iterator stationOf(uint32_t hash) {
    return std::find_if(g_stations.begin(), g_stations.end(), [hash](const Station& s) { return s.hash == hash; });
}
// The ViceHook.dll that VISE (1.2) brings puts a station in the place of one of the game's own on the radio wheel, and removing it only takes it
// off VISE's list. Added again it takes one more, and after a few of those the game crashes (#614). So there a station whose songs Kerosene
// plays isn't removed: without them it's silent, and it's used again when somebody wants it.
std::vector<Place>::iterator placeOf(uint32_t hash) {
    return std::find_if(g_places.begin(), g_places.end(), [hash](const Place& p) { return p.hash == hash; });
}
// VISE only takes pictures that were loaded through it, so never one of the game's. The station is fine without.
bool iconOn(uint32_t hash, uint64_t icon) {
    if (vhx::calls().radioStationIcon(hash, icon)) return true;
    if (!vhx::viseBridge()) return false;
    if (std::find(g_noIcon.begin(), g_noIcon.end(), hash) == g_noIcon.end()) {
        g_noIcon.push_back(hash);
        util::log("undo: VISE took no icon for radio station 0x%08X: it stays without one", hash);
    }
    return true;
}
bool isOurs(uint32_t hash) { return std::find(g_radio.ours.begin(), g_radio.ours.end(), hash) != g_radio.ours.end(); }
void addOurs(uint32_t hash) {
    if (isOurs(hash)) return;
    if (g_radio.ours.size() >= kOurs) g_radio.ours.erase(g_radio.ours.begin());
    g_radio.ours.push_back(hash);
    markRadio();
}
void notGone(uint32_t hash) { g_radio.gone.erase(std::remove(g_radio.gone.begin(), g_radio.gone.end(), hash), g_radio.gone.end()); }
// Before each change of ours.
void seeRadio() {
    const uint32_t now = vhx::calls().radioStationNow();
    if (!now || now == g_radio.before || isOurs(now) || stationOf(now) != g_stations.end()) return;
    g_radio.before = now;
    if (!g_radio.ours.empty()) markRadio();
}
void lookAtRadio() { g_radio.look = true, g_radio.from = util::now() + kTuneShows, g_radio.tries = kTuneTries; }
bool tuneOn(Entry& e) {
    const uint32_t hash = uint32_t(e.value.u);
    if (placeOf(hash) != g_places.end() && stationOf(hash) == g_stations.end()) return false;  // VISE would tune to it, but nobody has it on
    seeRadio();
    const bool was = isOurs(hash);
    addOurs(hash);
    if (!vhx::calls().radioStationTune(hash)) {
        if (!was) g_radio.ours.pop_back(), markRadio();  // the radio never was on it
        return false;
    }
    g_untune = 0, g_radio.look = false, notGone(hash);
    return true;
}
void tuneOff(const Key&, int) {
    if (g_down) return;  // refused here: the mark stays, and the next Kerosene does it
    if (vhx::calls().radioStationTune(0)) g_untune = 0, lookAtRadio();
    else g_untune = kTuneTries;
}
// Some time after an undo, once the player is in a car with a radio: is it still on a station of ours?
void radioBack() {
    if (!PED::IS_PED_IN_ANY_VEHICLE(game::me(), FALSE, FALSE, FALSE)) return;
    const uint32_t now = vhx::calls().radioStationNow();
    if (!now) return;
    if (!isOurs(now)) {  // back by itself, or the player picked another
        g_radio = {};
        return markRadio();
    }
    if (!g_radio.before || !g_radio.tries) {
        g_radio.look = false;
        return util::log("undo: the car's radio is still on station 0x%08X, and couldn't be put back on 0x%08X", now, g_radio.before);
    }
    --g_radio.tries;
    if (!vhx::calls().radioStationTune(g_radio.before)) return;
    // This one stays tuned: ViceHook took ours for the car's own choice, so radioStationTune(0) would bring that back. So would
    // the next undo, or an Insert reload: ours and the mark stay for them.
    util::log("undo: the car's radio was still on station 0x%08X: put back on 0x%08X", now, g_radio.before);
    g_radio.look = false;
    g_radio.ours = {now};
    markRadio();
}

// The radio is on this station by our doing, and changing the station takes it off.
void retune(uint32_t hash) {
    const int top = topOf(radioTune());
    if (top >= 0 && uint32_t(g_list[top].value.u) == hash) later(radioTune());
}
bool stationOn(Entry& e) {
    const vhx::Calls& vh = vhx::calls();
    const uint32_t hash = uint32_t(e.key.a);
    const Value& v = e.value;
    auto at = stationOf(hash);
    if (at != g_stations.end()) {
        const bool same = at->sure && at->name == v.name && at->path == v.path;
        if (same && at->icon == v.u) return true;
        const auto place = placeOf(hash);
        if (vhx::viseBridge() && (same || (place != g_places.end() && at->name == v.name))) {  // never made anew for its folder or icon
            if (!same) songs::add(hash, v.path);
            at->sure = true, at->path = v.path;
            if (v.u && at->icon != v.u) iconOn(hash, v.u);
            at->icon = v.u;
            return true;
        }
        if (place != g_places.end()) g_places.erase(place);
        const bool was = at->sure;
        if (same && v.u) {  // Symphony FM's icon only comes with a new station
            at->sure = false;
            const bool ok = vh.radioStationIcon(hash, v.u) != FALSE;
            at->sure = true;
            if (ok) at->icon = v.u;
            return ok;
        }
        at->sure = false;
        seeRadio();
        songs::remove(hash);
        if (!vh.radioStationRemove(hash) && was) {
            at->sure = true;
            return false;
        }
        retune(hash);
        g_stations.erase(at);
    }
    seeRadio();
    const auto place = placeOf(hash);
    const bool back = place != g_places.end() && place->name == v.name && songs::can();
    if (place != g_places.end() && !back) {  // VISE still has it, under another name
        vh.radioStationRemove(hash);
        g_places.erase(place);
    }
    room(g_stations), room(g_places);
    g_stations.push_back({hash, false, v.name, v.path, 0});
    // Kerosene plays the songs itself (radio_songs.h), so ViceHook gets a folder that isn't there: a station without songs. A ViceHook that
    // refuses that gets the real one, and plays them.
    const bool plays = back || (songs::can() && vh.radioStationAdd(v.id.c_str(), v.name.c_str(), (v.path + L"\\(Aerosine plays these)").c_str()));
    if (!plays && !vh.radioStationAdd(v.id.c_str(), v.name.c_str(), v.path.c_str())) {  // the game's own, another plugin's, or no room
        g_stations.pop_back();
        return false;
    }
    if (plays && !back && vhx::viseBridge()) g_places.push_back({hash, v.name});
    if (v.u && !back && !iconOn(hash, v.u)) {
        vh.radioStationRemove(hash);
        g_stations.pop_back();
        return false;
    }
    if (vhx::viseBridge()) util::log("undo: radio station 0x%08X %s (VISE)", hash, back ? "is used again, in the place it had on the wheel" : "takes the place of one of the game's on the wheel until the game is closed");
    if (plays) songs::add(hash, v.path);
    g_stations.back().sure = true, g_stations.back().icon = v.u;
    if (std::find(g_radio.gone.begin(), g_radio.gone.end(), hash) != g_radio.gone.end()) {  // it's there again: a player who picked it stays on it
        notGone(hash);
        g_radio.ours.erase(std::remove(g_radio.ours.begin(), g_radio.ours.end(), hash), g_radio.ours.end());
        markRadio();
    }
    return true;
}
void stationOff(const Key& k, int) {
    songs::remove(uint32_t(k.a));
    const auto at = stationOf(uint32_t(k.a));
    if (g_down || at == g_stations.end()) return;  // ViceHook drops them itself when it unloads Kerosene
    if (placeOf(uint32_t(k.a)) == g_places.end() && !vhx::calls().radioStationRemove(uint32_t(k.a)) && at->sure) util::log("undo: ViceHook didn't remove radio station 0x%08X", uint32_t(k.a));
    g_stations.erase(at);
    if (!isOurs(uint32_t(k.a))) {
        if (g_radio.gone.size() >= kOurs) g_radio.gone.erase(g_radio.gone.begin());
        g_radio.gone.push_back(uint32_t(k.a));
    }
    addOurs(uint32_t(k.a)), lookAtRadio();
    retune(uint32_t(k.a));
}

// ---- the phone and the game's texts
bool tileOn(Entry& e) { return vhx::calls().phoneAppAdd(uint32_t(e.key.a), e.value.u) != FALSE; }
void tileOff(const Key& k, int) { vhx::calls().phoneAppRemove(uint32_t(k.a)); }
bool labelOn(Entry& e) { return vhx::calls().textLabelSet(uint32_t(e.key.a), e.value.name.c_str()) != FALSE; }
void labelOff(const Key& k, int) { vhx::calls().textLabelClear(uint32_t(k.a)); }

// ---- traffic that stops for a car
constexpr uint64_t kSirenIsOn = 0x2BD8340A7E0612F6ull;  // IS_VEHICLE_SIREN_ON: the car's own, ours doesn't show in it
// The car's own siren is on the same list of the game, and ours going off takes the car off it. Its own off and on again doesn't
// bring it back, so that is never touched: ours waits for it to go off.
// True: this one is done with.
bool sirenDone(Siren& s) {
    const Key k{Kind::SirenTraffic, s.a, s.b, 0};
    if (!game::exists(entityOf(k))) return g_down || playerThere();
    const bool own = !g_down && game::nativeOk(kSirenIsOn) && VEHICLE::IS_VEHICLE_SIREN_ON(entityOf(k));
    if (own && !s.said) util::log("undo: siren traffic: off once car %llX's own siren is off (IS_VEHICLE_SIREN_ON 1)", static_cast<unsigned long long>(s.a));
    s.said = s.said || own;
    if (own) return false;
    s.sure = false;
    vhx::calls().vehicleSirenTraffic(entityOf(k), FALSE);
    if (s.said && !g_down) util::log("undo: siren traffic: off now for car %llX (IS_VEHICLE_SIREN_ON 0)", static_cast<unsigned long long>(s.a));
    return true;
}
bool sirenOn(Entry& e) {
    Siren* s = ofCar(g_sirens, e.key);
    if (s && s->sure) return s->waits = false, true;
    if (s) {
        vhx::calls().vehicleSirenTraffic(entityOf(e.key), FALSE);  // it may be on
    } else {
        room(g_sirens);
        g_sirens.push_back({e.key.a, e.key.b, false});
        s = &g_sirens.back();
    }
    s->waits = false;
    s->sure = vhx::calls().vehicleSirenTraffic(entityOf(e.key), TRUE) != FALSE;
    if (s->sure) return true;
    forget(g_sirens, s);
    return false;
}
void sirenOff(const Key& k, int) {
    Siren* s = ofCar(g_sirens, k);
    if (!s) return;
    if (sirenDone(*s)) return forget(g_sirens, s);
    s->waits = true, s->faults = 0;
    g_sirenNext = util::now() + kSirenLook;
}
// Those that wait. Some time later a car's own siren is off, or the car is gone.
void sirensWait(double now) {
    if (now < g_sirenNext) return;
    g_sirenNext = now + kSirenLook;
    for (size_t i = g_sirens.size(); i-- > 0;) {
        Siren& s = g_sirens[i];
        if (!s.waits) continue;
        bool done = false;
        if (!safely([&] { done = sirenDone(s); }) && ++s.faults >= kFixTries) {
            util::log("undo: a siren traffic change couldn't be undone: it faults");
            done = true;
        }
        if (done) forget(g_sirens, &s);
    }
}

// ---- whose a car, ped or object is
std::string ownerOf(const Key& k) {  // what's written on it now, by any plugin
    char who[kOwnerText + 1] = "";
    vhx::calls().entityOwnerGet(entityOf(k), who, sizeof who);
    return who;
}
bool ownedOn(Entry& e) {
    if (!vhx::calls().entityOwnerSet(entityOf(e.key), e.value.id.c_str())) return false;
    if (Tag* t = ofCar(g_tags, e.key)) t->who = e.value.id;
    else g_tags.push_back({e.key.a, e.key.b, e.value.id});
    return true;
}
void ownedOff(const Key& k, int) {
    Tag* t = ofCar(g_tags, k);
    if (!t) return;
    if (game::exists(entityOf(k)) && ownerOf(k) == t->who) vhx::calls().entityOwnerSet(entityOf(k), nullptr);
    forget(g_tags, t);
}

// ---- the game's own messages
constexpr uint64_t kMessageStatus = 0x333B03B7D4BE2E66ull;  // _GET_MESSAGE_REQUEST_STATUS(type, id)
constexpr int kUp = 4, kCleared = 6;  // seen in the game. What it says of one that waits, or that ended by itself, isn't known
constexpr int kHintType = 7;          // a notice's type is its look

bool message(Kind k) { return k >= Kind::Objective && k <= Kind::Alert; }
bool over(const Entry& e) { return e.value.until > 0 && util::now() >= e.value.until; }

enum class Holds : uint8_t { Unread, Nothing, Ours, Theirs };
// ViceHook replaces any plugin's text, and logs each time it's asked to replace the game's: so the line is read first.
Holds lineHolds() {
    char is[512] = "";
    if (vhx::calls().hudObjectiveGet(is, sizeof is) < 0) return Holds::Unread;
    if (!*is) return Holds::Nothing;
    if (!g_line.next.empty() && is == g_line.next) g_line.last.swap(g_line.next), g_line.next.clear();
    return is == g_line.last ? Holds::Ours : Holds::Theirs;
}
bool objectiveOn(Entry& e) {
    const Holds is = lineHolds();
    if (is == Holds::Ours && g_line.last == e.value.name) return true;
    if (is != Holds::Nothing && is != Holds::Ours) return false;
    g_line.next = e.value.name, g_line.put = util::now();
    const bool ok = vhx::calls().hudObjective(e.value.name.c_str(), 0) != FALSE;  // 0: it stays. Its time is counted here
    if (ok) g_line.last.swap(g_line.next);
    g_line.next.clear();
    return ok;
}
void objectiveOff(const Key&, int) {
    const Holds is = lineHolds();
    if (is == Holds::Unread) return;  // objectiveAgain asks again
    if (is == Holds::Ours) vhx::calls().hudObjectiveClear();
    g_line.last.clear(), g_line.next.clear();
}
void sayDropped(Kind k, const char* what) {
    if (!g_saidKind[int(k)]) util::log("undo: the game dropped %s: put on again", what);
    g_saidKind[int(k)] = true;
}
// Once a second. The game's own is on the line: ours waits for it to go. It was dropped (a load does that): put on again.
void objectiveAgain(double now) {
    const int top = topOf(objective());
    if (top < 0) return g_line.last.empty() ? void() : objectiveOff({}, 0);
    const Holds is = lineHolds();
    if (is == Holds::Theirs || (is == Holds::Ours && g_line.last == g_list[top].value.name)) g_line.wait = kAgain;
    else if ((is == Holds::Nothing || is == Holds::Ours) && now >= g_line.put + g_line.wait) {
        g_line.wait = std::min(g_line.wait * 2, kAgainMost);
        if (is == Holds::Nothing && !g_line.last.empty()) sayDropped(Kind::Objective, "an objective");
        objectiveOn(g_list[top]);
    }
}

Button* buttonOf(const Key& k) {
    const auto at = std::find_if(g_buttons.begin(), g_buttons.end(), [&k](const Button& b) { return b.action == uint32_t(k.a); });
    return at == g_buttons.end() ? nullptr : &*at;
}
// A prompt's text can't be changed: the new one comes first, and run() takes the old one away.
bool promptOn(Entry& e) {
    Button* b = buttonOf(e.key);
    if (b && b->handle && b->text == e.value.name) return true;
    if (!b) {
        room(g_buttons);
        g_buttons.push_back({uint32_t(e.key.a), 0, {}, 0, kAgain});
        b = &g_buttons.back();
    }
    room(g_todo);
    b->text.reserve(e.value.name.size());
    b->put = util::now();
    const int handle = vhx::calls().hudPromptFor(e.value.name.c_str(), b->action);
    if (!handle) return false;
    if (b->handle && b->handle != handle) later(e.key, b->handle);  // one that was dropped can have its number given again
    b->handle = handle, b->text = e.value.name;
    return true;
}
void promptOff(const Key& k, int id) {
    if (id) return vhx::calls().hudPromptDelete(id);
    Button* b = buttonOf(k);
    if (!b) return;
    if (b->handle) vhx::calls().hudPromptDelete(b->handle);
    b->handle = 0;  // promptsAgain forgets it once nobody wants it
}
bool promptShown(const Key& k) {
    const Button* b = buttonOf(k);
    return b && b->handle && vhx::calls().hudPromptShown(b->handle);
}
// Once a second: those that the game dropped, or didn't take.
void promptsAgain(double now) {
    for (size_t i = g_buttons.size(); i-- > 0;) {
        Button& b = g_buttons[i];
        const Key k = prompt(b.action);
        const int top = topOf(k);
        const bool shown = top >= 0 && promptShown(k);
        if (top < 0) {
            forget(g_buttons, &b);
        } else if (shown && b.text == g_list[top].value.name) {  // else a call that faulted left the old words on
            b.wait = kAgain;
        } else if (now >= b.put + b.wait) {
            b.wait = std::min(b.wait * 2, kAgainMost);
            if (b.handle && !shown) sayDropped(Kind::Prompt, "a button prompt");
            b.text.clear();  // so that it isn't taken for the one that's there
            promptOn(g_list[top]);
        }
    }
}

int typeOf(const Entry& e) { return e.key.kind == Kind::Hint ? kHintType : int(e.key.sub); }
int statusOf(const Entry& e) { return vh::invoke<int>(kMessageStatus, typeOf(e), e.id); }
// A hint or a notice. They wait for each other in the game, so one can still be up, or still to come, when its time is over.
bool boxThere(Entry& e) {
    const bool late = over(e);
    if (!game::nativeOk(kMessageStatus)) return !late;
    const int status = statusOf(e);
    if (status == kCleared || !late) return status != kCleared;
    bool& said = g_saidKind[int(e.key.kind)];
    if (status != kUp && !said) said = true, util::log("undo: a %s's status is %d when its time is over", e.key.kind == Kind::Hint ? "hint" : "notice", status);
    return status >= 1 && status <= kUp && util::now() < e.value.until + kOverdue;
}
bool timeLeft(Entry& e) { return !over(e); }
void hintOff(const Key&, int id) { vhx::calls().hudHintClear(id); }
void subtitleOff(const Key&, int id) { vhx::calls().hudSubtitleClear(uint32_t(id)); }
void noticeOff(const Key& k, int id) { vhx::calls().hudNoticeClear(int(k.sub), id); }

// alertState's bits
constexpr int kPageUp = 1, kPressWaits = 2;
bool pressWaits(const Entry& e) {
    const int state = vhx::calls().alertState(e.id);
    return state > 0 && state & kPressWaits;
}
// ViceHook keeps a page, one of 8 for all plugins, until somebody asks for its press. So the answer is taken here, and the page
// goes at once.
bool alertThere(Entry& e) {
    if (e.answer) {
        e.old = e.old || util::now() >= e.since + kAnswerNew;
        return util::now() < e.since + kAnswerKept;
    }
    const int state = vhx::calls().alertState(e.id);
    if (state <= 0 || !(state & kPressWaits)) return state > 0 && !over(e);
    e.answer = std::max(0, vhx::calls().alertPoll(e.id));
    if (e.answer) e.since = util::now(), later(e.key, e.id);
    return e.answer != 0;
}
// Is this what its addon has on now? A pop-up is until its addon had the time to ask for the answer: it may show it again
// in every frame, before it asks.
bool still(const Entry& e) {
    if (e.answer) return !e.old;
    return !over(e) || (e.key.kind == Kind::Alert && pressWaits(e));
}
void alertOff(const Key&, int id) { vhx::calls().alertClose(id); }

#include "undo_body.inl"     // body parts, and Body Shape's right of way for bones
#include "undo_clothes.inl"  // what peds wear
#include "undo_values.inl"   // live game values

#include "undo_weapons.inl"

// ---- the table ------------------------------------------------------------------------------
struct Row {
    const char* what;                       // for the log
    const char* label;                      // for the player: Addon Details
    const char *before, *one, *many;        // the report: "handling on " 2 " cars"
    vhx::Feature needs;
    bool (*on)(Entry& e);                   // false: refused. Null: a thing, which marker(), sound() or show() makes
    void (*off)(const Key& k, int id);
    bool (*there)(Entry& e);                // null: it can't go by itself
    bool offWhenGone;                       // ViceHook (or this file: g_sirens) still holds something for it then
    bool disturbs;                          // a refused `on` can have taken the old value off
    Pool pool = Pool::Count;                // the places it uses up. Count: none that are shared
};
constexpr Row kRows[] = {
    {"map marker", "Map markers", "", " marker", " markers", vhx::Feature::MapMarkers, nullptr, markerOff, markerThere, true, false, Pool::Markers},
    {"sound", "Sounds in the world", "", " sound", " sounds", vhx::Feature::WorldSounds, nullptr, soundOff, soundThere, true, false, Pool::Sounds},
    {"handling value", "Cars with changed handling", "handling on ", " car", " cars", vhx::Feature::Handling, handlingOn, handlingOff, entityThere, false, false, Pool::ChangedCars},
    {"bone turn", "Turned body parts", "", " turned bone", " turned bones", vhx::Feature::BoneTurn, boneTurnOn, boneTurnOff, entityThere, true, false, Pool::Bones},
    {"bone move", "Reshaped body parts", "", " moved bone", " moved bones", vhx::Feature::BoneMove, boneMoveOn, boneMoveOff, entityThere, true, false, Pool::Bones},
    {"picture value", "Exposure, light and color", "", " picture value", " picture values", vhx::Feature::PictureValues, pictureOn, pictureOff, nullptr, false, false, Pool::Pictures},
    {"picture preset", "Picture filters", "", " picture preset", " picture presets", vhx::Feature::PicturePresets, presetOn, presetOff, nullptr, false, false},
    {"radio tune", "Car radio station", "", " radio tune", " radio tunes", vhx::Feature::Radio, tuneOn, tuneOff, nullptr, false, true},
    {"radio station", "Radio stations", "", " radio station", " radio stations", vhx::Feature::Radio, stationOn, stationOff, nullptr, false, true, Pool::Stations},
    {"phone tile", "Phone apps", "", " phone tile", " phone tiles", vhx::Feature::PhoneApps, tileOn, tileOff, nullptr, false, false, Pool::Tiles},
    {"text label", "Changed game texts", "", " text label", " text labels", vhx::Feature::TextLabels, labelOn, labelOff, nullptr, false, false, Pool::Labels},
    {"siren traffic change", "Cars that traffic stops for", "siren traffic on ", " car", " cars", vhx::Feature::SirenTraffic, sirenOn, sirenOff, entityThere, true, false, Pool::ChangedCars},
    {"objective", "Objective", "", " objective", " objectives", vhx::Feature::Objectives, objectiveOn, objectiveOff, timeLeft, true, false},
    {"button prompt", "Button prompts", "", " button prompt", " button prompts", vhx::Feature::Prompts, promptOn, promptOff, timeLeft, true, false},
    {"hint", "Hint box", "", " hint", " hints", vhx::Feature::Hints, nullptr, hintOff, boxThere, true, false},
    {"subtitle", "Subtitles", "", " subtitle", " subtitles", vhx::Feature::Subtitles, nullptr, subtitleOff, timeLeft, true, false},
    {"notice", "Notices", "", " notice", " notices", vhx::Feature::Notices, nullptr, noticeOff, boxThere, true, false},
    {"pop-up", "Pop-ups", "", " pop-up", " pop-ups", vhx::Feature::Alerts, nullptr, alertOff, alertThere, true, false},
    {"owner's name", "Marked as its own", "", " thing marked as its own", " things marked as its own", vhx::Feature::EntityOwners, ownedOn, ownedOff, entityThere, true, false, Pool::Owned},
    {"body part", "Changed bodies", "", " changed body", " changed bodies", vhx::Feature::Bodies, bodyPartOn, bodyPartOff, entityThere, true, false, Pool::Bodies},
    {"piece of clothes", "Changed clothes", "", " piece of clothes", " pieces of clothes", vhx::Feature::WornEquip, wornOn, wornOff, entityThere, false, false, Pool::Worn},
    {"game value", "Changed game values", "", " game value", " game values", vhx::Feature::GameValues, gameValueOn, gameValueOff, gameValueThere, true, true, Pool::Values},
    {"weapon number", "Changed weapons", "", " weapon number", " weapon numbers", vhx::Feature::WeaponStats, statOn, statOff, nullptr, false, true, Pool::WeaponStats},
    {"weapon in the wheel", "Weapons in the wheel", "", " weapon in the wheel", " weapons in the wheel", vhx::Feature::WheelItems, wheelOn, wheelOff, nullptr, false, false, Pool::WheelItems},
};
static_assert(std::size(kRows) == size_t(kKinds), "a row for each Kind, in its order");
const Row& rowOf(Kind k) { return kRows[int(k)]; }
// The car or ped a value is on isn't there any more. One of the world's has none.
bool entityGone(const Key& k) { return (rowOf(k.kind).there == entityThere || (k.kind == Kind::GameValue && (k.a || k.b))) && !game::exists(entityOf(k)); }

// The key's top in the game. One that's refused goes, and the one below is tried. False: none left.
bool putTop(const Key& k) {
    for (int i; (i = topOf(k)) >= 0;) {
        if (rowOf(k.kind).on(g_list[i])) return true;
        // A mission's modifier is on: an addon's preset waits for it to go (presetAgain).
        if (k.kind == Kind::PicturePreset && game::nativeOk(kTransition)) return g_slot = Slot{}, true;
        // The game's own objective is on the line, or it takes no prompt now: ours waits (objectiveAgain, promptsAgain).
        if (message(k.kind)) return rowOf(k.kind).off(k, 0), true;
        if (k.kind == Kind::GameValue && gameValueWaits(k)) return true;
        util::log("undo: the %s from before was refused: dropped", rowOf(k.kind).what);
        g_list.erase(g_list.begin() + i);
    }
    return false;
}

void ifSlow(double since, const char* did, Kind kind) {
    const double ms = (util::now() - since) * 1000;
    if (ms >= kSlowMs) util::log("undo: %s a %s held the game up for %.0f ms", did, rowOf(kind).what, ms);
}

// One thing removed, or one value as the list has it now.
void fix(const Key& k, int id) {
    const Row& row = rowOf(k.kind);
    if (thing(k.kind) || id) return row.off(k, id);
    if (entityGone(k)) {
        g_list.erase(std::remove_if(g_list.begin(), g_list.end(), [&k](const Entry& e) { return e.key == k; }), g_list.end());
        if (row.offWhenGone) row.off(k, 0);
        return;
    }
    if (!putTop(k)) row.off(k, 0);
}
void run() {
    while (!g_todo.empty()) {
        const Todo t = g_todo.back();  // it stays until it's done
        const int tries = ++g_todo.back().tries;
        const double since = util::now();
        const bool done = safely([&t] { fix(t.key, t.id); });
        ifSlow(since, "undoing", t.key.kind);
        if (!done) {
            if (tries < kFixTries) continue;
            util::log("undo: a %s couldn't be undone: it faults", rowOf(t.key.kind).what);
        }
        g_todo.pop_back();
    }
}

// Takes out all entries that WHICH picks, then puts each thing they changed right, once.
template <class Which>
void takeOut(Which which) {
    room(g_todo, g_list.size());
    for (size_t i = 0; i < g_list.size(); ++i) {
        const Entry& e = g_list[i];
        if (which(e) && (thing(e.key.kind) || topOf(e.key) == int(i))) later(e.key, e.id);
    }
    g_list.erase(std::remove_if(g_list.begin(), g_list.end(), which), g_list.end());
    run();
}

// Not in a loading screen: then a car that's missing may only not be there yet (addons.cpp counts spawned ones the same way).
bool playerThere() {
    bool there = false;
    look("player", [&] { there = game::exists(game::me()); });
    return there;
}
// Gone by itself: a sound that ended, a car or ped that was deleted (and the marker on it), a message whose time is over.
template <class Which>
void dropGone(Which which) {
    const bool loading = !playerThere();  // what's missing now may only not be there yet. But a sound that's over is over
    room(g_todo, g_list.size());
    for (size_t i = g_list.size(); i-- > 0;) {
        Entry& e = g_list[i];
        const Row& row = rowOf(e.key.kind);
        if (!row.there || !which(e) || (loading && e.key.kind != Kind::Sound)) continue;
        bool there = true;
        look(row.what, [&] { there = loading ? vhx::calls().audioPlaying(e.id) == 1 : row.there(e); });
        if (there) continue;
        if (thing(e.key.kind) || topOf(e.key) == int(i)) later(e.key, e.id);
        g_list.erase(g_list.begin() + i);
    }
    run();
}

// ViceHook's unload handler (an Insert reload, an update): natives work, there is no fiber. Nothing goes back on, and
// no addon is called.
void unload() {
    g_down = true;
    takeOut([](const Entry&) { return true; });
    // One that waits goes off now: left on, traffic would stop for that car for good. ViceHook does the same in an Insert reload.
    // Its own siren is heard again once the player switches it off and on.
    g_sirenNext = 0;
    sirensWait(util::now());
    clothesUnload();
    bodiesUnload();
}

bool closed(Owner o) { return !o || g_down || std::find(g_closed.begin(), g_closed.end(), o) != g_closed.end(); }

bool finite(std::initializer_list<float> all) {
    return std::all_of(all.begin(), all.end(), [](float f) { return std::isfinite(f); });
}
// What ViceHook doesn't check itself: 0 for a bone or a picture value would clear them all, NaN would reach the game.
bool sane(const Key& k, const Value& v) {
    if (!finite({v.f[0], v.f[1], v.f[2], v.f[3], v.f[4], v.f[5]})) return false;
    switch (k.kind) {
        case Kind::Handling: case Kind::BoneTurn: case Kind::BoneMove: return (k.a || k.b) && k.sub;
        case Kind::PictureValue: return k.a && !(k.a >> 32);
        case Kind::PicturePreset: return v.u && !(v.u >> 32) && v.f[1] >= 0;
        case Kind::RadioTune: return v.u && !(v.u >> 32);
        case Kind::Station: return k.a && k.a == util::joaat(v.id.c_str()) && !v.name.empty();
        case Kind::PhoneTile: return k.a && !(k.a >> 32) && v.u;
        case Kind::TextLabel: return k.a && !(k.a >> 32) && v.name.size() <= kLabelText;
        case Kind::SirenTraffic: return k.a || k.b;
        case Kind::Owned: return (k.a || k.b) && !v.id.empty() && v.id.size() <= kOwnerText;
        case Kind::BodyPart: return (k.a || k.b) && k.sub;
        case Kind::Worn: return (k.a || k.b) && k.sub && !(v.u >> 32) && (!v.u || v.id.size() == 12);
        case Kind::GameValue: {
            const values::Row* r = values::byHash(k.sub);
            return r && !r->why && (k.a || k.b) == (r->on != values::On::World) && v.f[0] >= r->low && v.f[0] <= r->high;
        }
        case Kind::WeaponStat: return k.a && !(k.a >> 32) && statName(k.sub) && v.f[0] >= 0 && v.f[0] <= 100;
        case Kind::WheelItem: return k.a && !(k.a >> 32);
        case Kind::Objective: case Kind::Prompt: return v.place && !v.name.empty();  // show() has looked at the rest
        default: return false;
    }
}
// The ten tiles the game puts on the phone itself (build 1.0.2.1, ViceHook's docs/lua-api.md): messages, contacts, camera,
// fitness, gallery, social media, news, weather, one without a name yet, settings. ViceHook takes a tile with one of these ids,
// and then adds nobody's: it thinks its own are on the phone already.
bool gameTile(uint32_t id) {
    constexpr uint32_t kGame[] = {0xDE4C1007, 0xDAAF4950, 0x25584DB6, 0x00945AD8, 0x1A7E17BC, 0x590C3B27, 0x6EAF6B7D, 0x5E18DE2B, 0xC55F9698, 0xA4FEB6F7};
    return std::find(std::begin(kGame), std::end(kGame), id) != std::end(kGame);
}
// Somebody else's (the game's, another plugin's), which ViceHook would let us change: undoing it would then take theirs away.
bool taken(Owner o, const Key& k, const Value& v) {
    const uint32_t hash = uint32_t(k.a);
    switch (k.kind) {
        case Kind::PhoneTile: return topOf(k) < 0 && (gameTile(hash) || vhx::calls().phoneAppShown(hash) >= 0);
        // A station's name is a label too, and "VH.." are ViceHook's own.
        case Kind::TextLabel: return stationOf(hash) != g_stations.end() || hash >> 16 == 0x5648;
        case Kind::Station: return topOf(textLabel(hash)) >= 0;
        case Kind::Owned: {  // one that's marked can't be taken from its owner
            if (const int top = topOf(k); top >= 0 && g_list[top].owner != o) return true;
            const std::string who = ownerOf(k);  // also when it was this one's: another mod can have written its own name since
            return !who.empty() && who != v.id;
        }
        default: return false;
    }
}

// Do two entries share one place? A thing never does: two markers can have the same key. A car or a body is one place whatever is
// changed on it.
bool samePlace(const Key& x, const Key& y) {
    const Pool p = rowOf(x.kind).pool;
    return !thing(x.kind) && p == rowOf(y.kind).pool && x.a == y.a && x.b == y.b && (x.sub == y.sub || p == Pool::ChangedCars || p == Pool::Bodies);
}
// Does this need a place that this owner can't have? Kerosene's own changes are never refused.
Limit noPlace(Owner o, const Key& k) {
    const Pool p = rowOf(k.kind).pool;
    if (p == Pool::Count || o == kKerosene) return Limit::None;
    const auto full = [&] {
        bool there = false;
        for (const Entry& e : g_list) {
            if (!samePlace(e.key, k)) continue;
            if (e.owner == o) return Limit::None;
            there = true;
        }
        if (used(o, p) >= g_share[int(p)]) return Limit::Share;
        return !there && used(nullptr, p) >= most(p) ? Limit::Everyone : Limit::None;
    };
    const Limit first = full();
    if (first == Limit::None || util::now() < g_look[int(p)]) return first;
    g_look[int(p)] = util::now() + kLookAgain;
    dropGone([p](const Entry& e) { return rowOf(e.key.kind).pool == p; });  // what was on a car or ped that just went is free
    return full();
}

int made(Owner o, const Key& key, int id, Value value = {}) {  // the room is there already
    if (!id) return 0;
    // An id the game has given again isn't the one it kept, nor one that it dropped since. Each kind, and look, has its own.
    if (key.kind == Kind::Marker) forgetNumber(id);
    if (key.kind == Kind::Marker) g_kept.erase(std::remove_if(g_kept.begin(), g_kept.end(), [id](const Kept& k) { return k.id == id; }), g_kept.end());
    g_list.erase(std::remove_if(g_list.begin(), g_list.end(), [&](const Entry& e) { return e.id == id && e.key.kind == key.kind && e.key.sub == key.sub; }), g_list.end());
    g_list.emplace_back();
    g_list.back().owner = o, g_list.back().key = key, g_list.back().id = id, g_list.back().since = util::now();
    std::swap(g_list.back().value, value);
    g_busy = true;
    return id;
}
bool mayMake(Owner o, Kind kind) {
    if (closed(o) || !vhx::ready(rowOf(kind).needs)) return false;
    room(g_list);
    return true;
}
bool mayMakeOne(Owner o, Kind kind, Limit* hit) {  // of a pool
    if (!mayMake(o, kind)) return false;
    const Limit full = noPlace(o, Key{kind});
    if (hit) *hit = full;
    return full == Limit::None;
}

// ---- show() and the rest of the messages
Key keyOf(const Message& m) {
    return m.kind == Kind::Prompt ? prompt(m.action) : Key{m.kind, 0, 0, m.kind == Kind::Notice ? m.look : 0u};
}
int placesOf(Kind k) { return k == Kind::Prompt ? kPrompts : k == Kind::Notice ? kNotices : 1; }
bool fits(const Message& m) {
    if (!message(m.kind) || m.text.empty() || !std::isfinite(m.seconds) || m.seconds < 0) return false;
    if (m.place < (m.kind == Kind::Notice ? 0 : 1) || m.place > placesOf(m.kind)) return false;
    switch (m.kind) {
        case Kind::Objective: return true;
        case Kind::Prompt: return m.action != 0;
        case Kind::Notice: return m.seconds > 0 && (m.look == VH_NOTICE_TIP || m.look == VH_NOTICE_TOAST);
        case Kind::Alert: return !m.title.empty();
        default: return m.seconds > 0;
    }
}
// The owner's message in a place, 0: in any, the lowest first. -1: none, or its time is over (ALSO: then too).
int messageOf(Owner o, Kind k, int place, bool also = false) {
    int at = -1;
    for (int i = 0; message(k) && i < int(g_list.size()); ++i) {
        const Entry& e = g_list[i];
        if (e.owner != o || e.key.kind != k || (place && e.value.place != place) || (!also && over(e))) continue;
        if (at < 0 || e.value.place < g_list[at].value.place) at = i;
    }
    return at;
}
// A notice's place 0: a free one, or the oldest one's.
int noticePlace(Owner o) {
    for (int p = 1; p <= kNotices; ++p)
        if (messageOf(o, Kind::Notice, p) < 0) return p;
    return std::find_if(g_list.begin(), g_list.end(), [o](const Entry& e) { return e.owner == o && e.key.kind == Kind::Notice; })->value.place;
}

// The objective line or a button: one place for everyone, so it's a value.
bool showValue(Owner o, const Key& k, Value&& v) {
    int at = entryOf(o, k);
    const int place = v.place;
    if (at >= 0 && g_list[at].value.place != place && !over(g_list[at])) return false;  // the control of its other prompt
    if (at >= 0 && at != topOf(k)) {
        // Covered: it only gets the new words. Else two addons that change theirs all the time would fight.
        if (!over(g_list[at])) return std::swap(g_list[at].value, v), true;
        g_list.erase(g_list.begin() + at);  // its time is over: this is a first one
    }
    if (!set(o, k, v)) {
        // The game's own objective covers ours: the same.
        if (at < 0 || k.kind != Kind::Objective || over(g_list[at]) || lineHolds() != Holds::Theirs) return false;
        return std::swap(g_list[at].value, v), true;
    }
    // This prompt was on another control
    for (at = int(g_list.size()); at-- > 0;)
        if (g_list[at].owner == o && g_list[at].key.kind == k.kind && g_list[at].value.place == place && !(g_list[at].key == k)) return unset(o, Key(g_list[at].key));
    return true;
}
// ---- a pop-up's background. The game's function that opens the page is told which one. ViceHook (0.31.0) tells it none, and then the page
// is plain white under its white text. So the game's own default for a page that a script opens is put in, for our pop-ups only.
// ViceHook takes the hook away before Kerosene's DLL goes. (Build 1.0.2.1: game+0x23598B0; a script's default at game+0x44CEF55.)
constexpr uint32_t kScriptPage = 0x9E2894F1;
constexpr char kPageOpen[] = "41 57 41 56 41 54 56 57 55 53 48 83 EC 50 40 8A AC 24 B0 00 00 00 44 8B A4 24 B8 00 00 00 89 D3 49 89 CE 31 C9 4C 89 C2 4C 89 CE 4C 89 C7 E8";
using PageOpen = uint64_t (*)(void* manager, uint32_t title, const char* text, const void* buttons, uint8_t flag, uint32_t background);
PageOpen g_pageOpen = nullptr;           // the game's
std::atomic<DWORD> g_opensPage{0};       // the thread that opens one of ours now (no thread_local: see bodyshape.cpp)
bool g_pageTried = false;
uint64_t pageOpen(void* manager, uint32_t title, const char* text, const void* buttons, uint8_t flag, uint32_t background) {
    if (!background && g_opensPage == GetCurrentThreadId()) background = kScriptPage;
    return g_pageOpen(manager, title, text, buttons, flag, background);
}
void darkPages() {  // once, before the first pop-up
    if (g_pageTried) return;
    g_pageTried = true;
    int found = 0;
    void* const at = vhx::calls().patternFind(kPageOpen, &found);
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&pageOpen), &self);
    if (!at || found != 1 || !vhx::calls().hookInstall(self, at, reinterpret_cast<void*>(&pageOpen), reinterpret_cast<void**>(&g_pageOpen), nullptr, 0))
        util::log("undo: pop-ups keep a white background: %s", found == 1 ? "ViceHook refused the hook" : "the game's function wasn't found");
}
int openPage(const Value& v) {
    darkPages();
    g_opensPage = GetCurrentThreadId();
    const int id = vhx::calls().alertOpen(v.id.c_str(), v.name.c_str(), v.buttons.empty() ? nullptr : v.buttons.c_str());
    g_opensPage = 0;
    return id;
}

// Its id, 0: refused. ViceHook tells whose a pop-up is by where the call comes from: showThing goes on after this, so it's
// never the addon's (a call at a function's very end can become a jump).
int post(const Key& k, const Value& v) {
    const vhx::Calls& vh = vhx::calls();
    switch (k.kind) {
        case Kind::Hint: return vh.hudHint(v.id.empty() ? nullptr : v.id.c_str(), v.name.c_str(), v.f[0]);
        case Kind::Subtitle: return int(vh.hudSubtitle(v.name.c_str(), int(v.f[0] * 1000)));
        case Kind::Notice: return vh.hudNotice(int(k.sub), v.name.c_str(), v.f[0]);
        case Kind::Alert: return openPage(v);
        default: return 0;
    }
}
// The others are the owner's alone. The new one first, then the old one goes: a refusal changes nothing.
bool showThing(Owner o, const Key& k, Value&& v, Limit* hit) {
    if (!mayMake(o, k.kind)) return false;
    if (k.kind == Kind::Alert) {
        // One of its own gives its place. One that was answered has none.
        const auto full = [o] { return std::count_if(g_list.begin(), g_list.end(), [o](const Entry& e) { return e.key.kind == Kind::Alert && !e.old && e.owner != o; }) >= kAlerts; };
        if (full()) dropGone([](const Entry& e) { return e.key.kind == Kind::Alert; });
        if (full()) {
            if (hit) *hit = Limit::Everyone;
            return false;
        }
    }
    if (!v.place) v.place = noticePlace(o);
    const int place = v.place;
    room(g_todo);
    const double since = util::now();
    const int id = post(k, v);
    ifSlow(since, "making", k.kind);
    if (!made(o, k, id, std::move(v))) return false;
    for (int i = int(g_list.size()) - 1; i-- > 0;) {
        const Entry& e = g_list[i];
        if (e.owner != o || e.key.kind != k.kind || e.value.place != place) continue;
        later(e.key, e.id);
        g_list.erase(g_list.begin() + i);
    }
    run();
    return true;
}

// Cars and bodies are counted, not what is changed on them.
Key counted(Key k) {
    if (k.kind == Kind::Handling || k.kind == Kind::BodyPart) k.sub = 0;
    return k;
}
template <class Which>
std::string reportOf(Which which) {
    std::string out;
    for (int k = 0; k < kKinds; ++k) {
        int n = 0;
        for (size_t i = 0; i < g_list.size(); ++i) {
            const Entry& e = g_list[i];
            if (int(e.key.kind) != k || !which(e)) continue;
            bool again = false;  // a value two addons set is one
            for (size_t j = 0; j < i && !again && !thing(e.key.kind); ++j) again = which(g_list[j]) && counted(g_list[j].key) == counted(e.key);
            n += !again;
        }
        // not util::fmt, which would translate it
        if (n) out += (out.empty() ? "" : ", ") + std::string(kRows[k].before) + std::to_string(n) + (n == 1 ? kRows[k].one : kRows[k].many);
    }
    return out;
}
}  // namespace

Key handling(Vehicle car, uint32_t field) { return {Kind::Handling, car.a, car.b, field}; }
Key boneTurn(Ped ped, int tag) { return {Kind::BoneTurn, ped.a, ped.b, uint32_t(tag)}; }
Key boneMove(Ped ped, int tag) { return {Kind::BoneMove, ped.a, ped.b, uint32_t(tag)}; }
Key pictureValue(uint32_t joaat) { return {Kind::PictureValue, joaat, 0, 0}; }
Key picturePreset() { return {Kind::PicturePreset, 0, 0, 0}; }
Key radioTune() { return {Kind::RadioTune, 0, 0, 0}; }
Key station(const char* id) { return {Kind::Station, id && *id ? util::joaat(id) : 0u, 0, 0}; }
Key phoneTile(uint32_t id) { return {Kind::PhoneTile, id, 0, 0}; }
Key textLabel(uint32_t hash) { return {Kind::TextLabel, hash, 0, 0}; }
Key sirenTraffic(Vehicle car) { return {Kind::SirenTraffic, car.a, car.b, 0}; }
Key owned(Entity e) { return {Kind::Owned, e.a, e.b, 0}; }
Key bodyPart(Ped ped, uint32_t control) { return {Kind::BodyPart, ped.a, ped.b, control}; }
Key worn(Ped ped, uint32_t category) { return {Kind::Worn, ped.a, ped.b, category}; }
Key gameValue(uint32_t name, Entity on) { return {Kind::GameValue, on.a, on.b, name}; }
Key weaponStat(uint32_t weapon, uint32_t stat) { return {Kind::WeaponStat, weapon, 0, stat}; }
Key wheelItem(uint32_t weapon) { return {Kind::WheelItem, weapon, 0, 0}; }
Key objective() { return {Kind::Objective, 0, 0, 0}; }
Key prompt(uint32_t action) { return {Kind::Prompt, action, 0, 0}; }

Pool poolOf(Kind k) { return k < Kind::Count ? rowOf(k).pool : Pool::Count; }
int most(Pool p) { return p < Pool::Count ? kMost[int(p)] : 0; }
void setShare(Pool p, int each) {
    if (p < Pool::Count) g_share[int(p)] = std::max(1, std::min(each, most(p)));
}
int used(Owner o, Pool p) {
    if (p >= Pool::Count) return 0;
    const auto counts = [&](const Entry& e) { return rowOf(e.key.kind).pool == p && (!o || e.owner == o); };
    int n = 0;
    for (size_t i = 0; i < g_list.size(); ++i) {
        if (!counts(g_list[i])) continue;
        bool again = false;
        if (!thing(g_list[i].key.kind) && p != Pool::Owned)  // (one owner only.) Backwards: a car's fields are mostly set one after another
            for (size_t j = i; j-- > 0 && !again;) again = samePlace(g_list[j].key, g_list[i].key) && counts(g_list[j]);
        n += !again;
    }
    return n;
}

void start() {
    util::onPluginUnload(&unload);
    // What the Kerosene before the reload couldn't put back: the radio's own choice, and the preset's strength while a
    // mission's was on. It can be too early here: tick does it.
    if (hasMark(kTunedMark) && vhx::ready(vhx::Feature::Radio)) readRadioMark(), g_untune = kTuneTries, g_busy = true;
    if (hasMark(kStrengthMark)) g_strength = g_busy = true;
    readClothesMark();
    readBodiesMark();
    lentRead(), g_busy |= !g_lentGuns.empty();
}

int marker(Owner o, Vector3 at, uint32_t style, Limit* hit) {
    if (hit) *hit = Limit::None;
    if (!finite({at.x, at.y, at.z}) || !mayMakeOne(o, Kind::Marker, hit)) return 0;
    const double since = util::now();
    const int id = made(o, {Kind::Marker}, vhx::calls().mapMarkerAdd(at, style));
    ifSlow(since, "making", Kind::Marker);
    return id;
}
int markerOn(Owner o, Entity on, uint32_t style, Limit* hit) {
    if (hit) *hit = Limit::None;
    if (!mayMakeOne(o, Kind::Marker, hit)) return 0;
    const double since = util::now();
    const int id = made(o, {Kind::Marker, on.a, on.b}, vhx::calls().mapMarkerAddForEntity(on, style));
    ifSlow(since, "making", Kind::Marker);
    return id;
}
bool moveMarker(Owner o, int id, Vector3 at) {
    const int i = thingOf(o, Kind::Marker, id);
    if (i < 0 || closed(o) || !finite({at.x, at.y, at.z}) || !vhx::ready(vhx::Feature::MapMarkers)) return false;
    // ViceHook lets go of the car or ped even when the game refuses the move: then the entry still goes with that one.
    if ((g_list[i].key.a || g_list[i].key.b) && getHookVersion() >= 0x002700 && !renumbered(id)) g_renumbered.push_back(id);
    if (!vhx::calls().mapMarkerMove(id, at)) return false;
    g_list[i].key.a = g_list[i].key.b = 0;
    return true;
}
int sound(Owner o, const wchar_t* path, Vector3 at, float range, float volume, bool loop, Limit* hit, Entity on) {
    if (hit) *hit = Limit::None;
    const bool follows = on.valid();
    if (!path || !finite({at.x, at.y, at.z, range, volume}) || (follows && (!(range > 0) || !game::exists(on))) || !mayMakeOne(o, Kind::Sound, hit)) return 0;
    if (follows) at = game::coords(on);
    const vhx::Calls& vh = vhx::calls();
    Value v;
    v.f[0] = volume, v.f[1] = range;
    const double since = util::now();
    const BOOL again = loop ? TRUE : FALSE;
    const int id = made(o, follows ? Key{Kind::Sound, on.a, on.b} : Key{Kind::Sound},
                        range > 0 ? vh.audioPlayAt(path, at, range, volume * g_loud, again) : vh.audioPlay(path, volume * g_loud, again), v);
    g_following = g_following || (id && follows);
    ifSlow(since, "making", Kind::Sound);
    return id;
}
bool moveSound(Owner o, int id, Vector3 at) {
    const int i = thingOf(o, Kind::Sound, id);
    if (i < 0 || !(g_list[i].value.f[1] > 0) || !finite({at.x, at.y, at.z}) || !vhx::calls().audioMove(id, at)) return false;
    g_list[i].key.a = g_list[i].key.b = 0;
    return true;
}
bool soundVolume(Owner o, int id, float volume) {
    const int i = thingOf(o, Kind::Sound, id);
    if (i < 0 || !finite({volume}) || !vhx::calls().audioVolume(id, volume * g_loud)) return false;
    g_list[i].value.f[0] = volume;
    return true;
}
bool soundPlaying(Owner o, int id) { return thingOf(o, Kind::Sound, id) >= 0 && vhx::calls().audioPlaying(id) == 1; }
void loudness(float level) {
    if (!(level >= 0 && level <= 1) || level == g_loud) return;
    g_loud = level;
    look("sound", [] {
        for (const Entry& e : g_list)
            if (e.key.kind == Kind::Sound) vhx::calls().audioVolume(e.id, e.value.f[0] * g_loud);
        songs::loudness(g_loud);
    });
}
bool owns(Owner o, Kind kind, int id) { return thingOf(o, kind, id) >= 0; }
bool remove(Owner o, Kind kind, int id) {
    const int i = thingOf(o, kind, id);
    if (i < 0) return false;
    later(g_list[i].key, id);
    g_list.erase(g_list.begin() + i);
    run();
    return true;
}

bool set(Owner o, const Key& k, const Value& v, Limit* hit) {
    if (hit) *hit = Limit::None;
    if (closed(o) || !sane(k, v)) return false;
    const Row& row = rowOf(k.kind);
    // Rain and Snow only need the natives, which presetOn asks about: they work on any ViceHook.
    if (!(k.kind == Kind::PicturePreset && o == kKerosene) && !vhx::ready(row.needs)) return false;
    if (entityGone(k)) return false;
    if (taken(o, k, v)) return false;
    int top = topOf(k);
    const int at = top >= 0 && g_list[top].owner == o ? top : entryOf(o, k);
    float was = 0;
    if (at < 0) {
        if (const Limit full = noPlace(o, k); full != Limit::None) {
            if (hit) *hit = full;
            return false;
        }
        top = topOf(k);  // the look can have dropped some
        if (top >= 0) {
            was = g_list[top].own;
        } else if (k.kind == Kind::Handling) {
            if (!readHandling(k, &was)) return false;  // a car without it: ViceHook would log each refusal
            if (const Grip* g = k.sub == VH_HANDLING_GRIP ? ofCar(g_grips, k) : nullptr) was = g->own;
        } else if (k.kind == Kind::WeaponStat && !readStat(k, &was)) {
            return false;
        }
    }

    // On top of its key first, then the game, then back as it was if that's refused. One that's the top already stays where
    // it is in the list: an addon may set all of its values in each frame.
    Value other = v;  // the new one, then the old one
    if (at < 0) {
        room(g_list);
        g_list.emplace_back();
        g_list.back().owner = o, g_list.back().key = k, g_list.back().own = was;
    } else if (at != top) {
        std::rotate(g_list.begin() + at, g_list.begin() + at + 1, g_list.end());
    }
    Entry& e = at >= 0 && at == top ? g_list[at] : g_list.back();
    std::swap(e.value, other);
    g_busy = true;
    const double since = util::now();
    const bool ok = row.on(e);
    ifSlow(since, "setting", k.kind);
    if (!ok) {
        std::swap(e.value, other);
        if (at < 0) g_list.pop_back();
        else if (at != top) std::rotate(g_list.begin() + at, g_list.end() - 1, g_list.end());
        if (row.disturbs) later(k);
    }
    run();
    return ok;
}

bool unset(Owner o, const Key& k) {
    const int i = entryOf(o, k);
    if (i < 0 || thing(k.kind)) return false;
    if (topOf(k) == i) later(k);
    g_list.erase(g_list.begin() + i);
    run();
    return true;
}
void tuneOver(Owner o) {
    const int i = entryOf(o, radioTune());
    if (i < 0) return;
    g_list.erase(g_list.begin() + i);
    if (topOf(radioTune()) >= 0 || isOurs(vhx::calls().radioStationNow())) return;
    g_radio = {};
    markRadio();
}
bool unsetAll(Owner o, Kind kind) {
    const auto his = [&](const Entry& e) { return e.owner == o && e.key.kind == kind; };
    if (thing(kind) || std::none_of(g_list.begin(), g_list.end(), his)) return false;
    takeOut(his);
    return true;
}
bool unsetAll(Owner o, const Key& k) {
    const auto his = [&](const Entry& e) { return e.owner == o && e.key.kind == k.kind && e.key.a == k.a && e.key.b == k.b; };
    if (thing(k.kind) || std::none_of(g_list.begin(), g_list.end(), his)) return false;
    takeOut(his);
    return true;
}
bool unsetEverywhere(Owner o, const Key& k) {
    const auto his = [&](const Entry& e) { return e.owner == o && e.key.kind == k.kind && e.key.sub == k.sub; };
    if (thing(k.kind) || std::none_of(g_list.begin(), g_list.end(), his)) return false;
    takeOut(his);
    return true;
}
bool top(const Key& k, float* out) {
    const int i = topOf(k);
    if (i >= 0) *out = g_list[i].value.f[0];
    return i >= 0;
}
bool playersOwn(const Key& k) {
    if (k.kind == Kind::WeaponStat) return tunes(k);
    const values::Row* r = k.kind == Kind::GameValue ? values::byHash(k.sub) : nullptr;
    return r && !r->why && mine(*r, entityOf(k)) != Mine::Free;
}
bool own(const Key& k, float* out) {
    if (k.kind == Kind::GameValue) return gameValueOwn(k, out);
    const int i = k.kind == Kind::Handling || k.kind == Kind::WeaponStat ? topOf(k) : -1;
    if (i >= 0) *out = g_list[i].own;
    return i >= 0;
}
bool statNow(const Key& k, float* out) { return readStat(k, out); }
void playerTunes(bool on) {
    if (on == g_tuned) return;
    std::vector<Entry*> tops;
    for (size_t i = 0; i < g_list.size(); ++i)
        if (g_list[i].key.kind == Kind::WeaponStat && topOf(g_list[i].key) == int(i)) tops.push_back(&g_list[i]);
    g_tuned = true;
    for (Entry* e : tops) if (tunes(e->key)) look("weapon number", [&] { on ? statOff(e->key, 0) : void(vhx::calls().weaponStatSet(uint32_t(e->key.a), statName(e->key.sub), e->value.f[0])); });
    g_tuned = on;
}
bool inWheel(uint32_t w) { return topOf(wheelItem(w)) >= 0; }
bool wheelLent(uint32_t w) {
    const Wheel* x = wheelAt(w);
    uint64_t guid[2];
    return (x && x->of[game::lead() + 1].is == Whose::Lent) || lentNow(w, guid);
}
void wheelStart(uint32_t w) {
    wheelFaulted();
    if (!wheelAt(w)) room(g_wheel), g_wheel.emplace_back(), g_wheel.back().weapon = w, g_wheel.back().games = weapons::valid(w);
    wheelAt(w)->adding = g_busy = true;
}
bool wheelAlone(uint32_t w) {
    const Wheel* x = w ? wheelAt(w) : nullptr;
    if (w) return x && !x->listed && !x->adding && wanted(*x) && util::now() - x->given >= 2;
    return std::any_of(g_wheel.begin(), g_wheel.end(), [](const Wheel& a) { return !a.listed && wanted(a); });
}
void wheelEnd(uint32_t w, bool had, bool ok, bool listed) {
    Wheel* x = wheelAt(w);
    if (!x) return;
    x->adding = false;
    x->listed |= listed, x->gave |= !had && listed;
    if (ok) {
        auto& me = x->of[game::lead() + 1];
        x->missing = x->retry = 0;
        if (!had) wheelLent(*x);
        else if (me.is == Whose::Unknown) me.is = lentNow(w, me.guid) ? Whose::Lent : Whose::Theirs;
    }
    g_wheelNext = 0;
}
void nowTheirs(uint32_t w) {
    uint64_t guid[2];
    if (lentNow(w, guid)) lentDrop(w, guid);
    if (Wheel* x = wheelAt(w)) x->of[game::lead() + 1].is = Whose::Theirs;
}
bool bodyOwn(Ped ped, uint32_t control, float* value) {
    for (const Part& p : g_parts)
        for (int i = 0; i < 2; ++i)
            if (p.a == ped.a && p.b == ped.b && p.id[i] == control && control && isOurs(p, i, *value)) return *value = p.own[i], true;
    return false;
}
const std::vector<VhBodyControl>* bodyNow(Ped ped) { return readBody(ped) ? &g_controls : nullptr; }
bool valueOf(Owner o, const Key& k, Value* out) {
    const int i = entryOf(o, k);
    if (i >= 0) *out = g_list[i].value;
    return i >= 0;
}
bool onTop(Owner o, const Key& k) {
    const int i = topOf(k);
    return i >= 0 && g_list[i].owner == o;
}

bool same(Owner o, const Key& k, const Value& v) {
    const int i = entryOf(o, k);
    if (i < 0) return false;
    const Value& is = g_list[i].value;
    return std::equal(std::begin(v.f), std::end(v.f), std::begin(is.f)) && is.u == v.u && is.id == v.id && is.name == v.name && is.path == v.path;
}
bool noPreset(uint32_t hash) {
    return std::any_of(g_missing.begin(), g_missing.end(), [&](const auto& m) { return m.first == hash && util::now() < m.second; });
}
Preset preset(Owner o) {
    const int i = entryOf(o, picturePreset());
    if (i < 0) return Preset::None;
    if (i != topOf(picturePreset())) return Preset::Covered;
    // A mission's can be on in its place, and a load drops it.
    return g_slot.on && g_slot.sure && GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX() == g_slot.index ? Preset::On : Preset::Waiting;
}

bool says(Owner o, const Message& m) {
    const Key k = keyOf(m);
    return std::any_of(g_list.begin(), g_list.end(), [&](const Entry& e) {
        const Value& v = e.value;
        return e.owner == o && message(m.kind) && e.key == k && (v.place == m.place || (!m.place && m.kind == Kind::Notice)) &&
               v.f[0] == m.seconds && v.name == m.text && v.id == m.title && v.buttons == m.buttons && still(e);
    });
}
bool show(Owner o, const Message& m, Limit* hit) {
    if (hit) *hit = Limit::None;
    if (closed(o) || !fits(m)) return false;
    Value v;
    v.name = m.text, v.id = m.title, v.buttons = m.buttons;
    v.f[0] = m.seconds, v.place = m.place, v.until = m.seconds > 0 ? util::now() + m.seconds : 0;
    return thing(m.kind) ? showThing(o, keyOf(m), std::move(v), hit) : showValue(o, keyOf(m), std::move(v));
}
void hide(Owner o, Kind k, int place) {
    if (messageOf(o, k, place, true) >= 0)
        takeOut([=](const Entry& e) { return e.owner == o && e.key.kind == k && (!place || e.value.place == place); });
}
int poll(Owner o, Kind k, int place) {
    if (k == Kind::Alert) {
        const int at = messageOf(o, k, place, true);  // the player can have answered it just before its time was over
        if (at < 0) return -1;
        const int id = g_list[at].id, answer = g_list[at].answer ? g_list[at].answer : vhx::calls().alertPoll(id);
        if (answer) remove(o, k, id);  // told once. -1: ViceHook has no such page
        return answer || !over(g_list[at]) ? answer : -1;
    }
    if (k != Kind::Prompt) return messageOf(o, k, place) < 0 ? -1 : 0;
    int is = -1;
    for (int p = place ? place : 1; p <= (place ? place : kPrompts); ++p) {
        const int at = messageOf(o, k, p);
        if (at < 0) continue;
        is = 0;
        const Button* b = topOf(g_list[at].key) == at ? buttonOf(g_list[at].key) : nullptr;
        if (b && b->handle && vhx::calls().hudPromptPressed(b->handle)) return p;
    }
    return is;
}
Info info(Owner o, Kind k, int place) {
    Info out;
    const int at = messageOf(o, k, place);
    if (at < 0) return out;
    const Entry& e = g_list[at];
    out.up = true, out.covered = !thing(k) && topOf(e.key) != at;
    if (e.value.until > 0) out.left = float(e.value.until - util::now());
    if (out.covered) return out;
    switch (k) {
        case Kind::Objective: out.inGame = lineHolds() == Holds::Ours && g_line.last == e.value.name; break;
        case Kind::Prompt: out.inGame = promptShown(e.key); break;
        case Kind::Alert: out.inGame = std::max(0, vhx::calls().alertState(e.id)) & kPageUp; break;
        case Kind::Subtitle: out.inGame = -1; break;
        default: out.inGame = !game::nativeOk(kMessageStatus) ? -1 : statusOf(e) == kUp;
    }
    return out;
}

// ---- clothes
uint32_t wornSlot(uint32_t category) { return slotOfCategory(category); }
void wornSeen(Ped p) {
    std::vector<VhWornKey> on;
    if (vhx::ready(vhx::Feature::WornEquip)) readWorn(p, &on);
}
bool wearing(Owner o, Ped p, uint32_t item) {
    const auto asked = [&](uint32_t sub) {
        const int i = entryOf(o, worn(p, sub));
        return i >= 0 && g_list[i].value.u == item;
    };
    const auto slot = g_slotOf.find(item);
    return item && (asked(item) || (slot != g_slotOf.end() && asked(slot->second)));
}
bool takenOff(Owner o, Ped p, uint32_t item, uint32_t slot) {
    if (item) {
        const auto known = g_slotOf.find(item);
        slot = known == g_slotOf.end() ? 0 : known->second;
    } else {
        slot = slotOfCategory(slot);
    }
    const int i = slot ? entryOf(o, worn(p, slot)) : -1;
    if (i < 0 || g_list[i].value.u) return false;
    const WornSlot* s = item ? slotAt(worn(p, slot)) : nullptr;
    return !item || (s && s->read && wears(s->own, item));
}
void ownWear(Owner o, Ped p) {
    takeOut([&](const Entry& e) { return e.owner == o && e.key.kind == Kind::Worn && ((!p.a && !p.b) || (e.key.a == p.a && e.key.b == p.b)); });
}
Dress wear(Owner o, Ped p, uint32_t item, Limit* hit) {
    if (hit) *hit = Limit::None;
    if (closed(o) || !item || !vhx::ready(vhx::Feature::WornEquip) || !metaped::canWear()) return Dress::Refused;
    const bool lead = isLead(p);
    if (lead && keroseneDresses(p)) return Dress::Kerosene;
    if (wearing(o, p, item)) return Dress::Ok;
    std::vector<VhWornKey> on;
    if (!readWorn(p, &on)) return Dress::Refused;
    bool known = false;
    const uint32_t slot = slotOfItem(item, &known);
    if (wardrobe::bodyItem(item) || (slot && metaped::bodyPart(slot))) return Dress::Body;
    if (slot && !metaped::listable(slot)) return Dress::Fixed;
    if (lead && !known) return Dress::None;  // it could be a head
    if (wasBad(p, item)) return Dress::Refused;
    const WornSlot* s = slot ? slotAt(worn(p, slot)) : nullptr;
    if (!s && wears(on, item)) return Dress::Ok;  // its own: nothing to do, and nothing to undo
    std::vector<VhWornKey> own = s && s->read ? s->own : inSlot(on, slot);
    if (!allKeyed(p, own)) return Dress::Fixed;
    Value v;
    v.u = item, v.id.resize(12), v.place = slot ? 0 : 1;
    const auto had = std::find_if(own.begin(), own.end(), [item](const VhWornKey& x) { return x.item == item; });
    if (had != own.end()) {
        memcpy(&v.id[0], had->key, 12);
    } else {
        // In the pack it was seen in on somebody, else as the Wardrobe finds it
        metaped::PieceKey k;
        const auto pack = g_packOf.find(item);
        if (!(pack != g_packOf.end() && metaped::pieceKey(p, item, &k, nullptr, pack->second)) && !wardrobe::buildKey(p, item, &k)) return Dress::None;
        // The game doesn't know it now. Asked for all the same it would never load again, not even for the Wardrobe.
        if (metaped::itemFits(item, k.gender) == 0) return Dress::None;
        keyInto(k, reinterpret_cast<uint8_t*>(&v.id[0]));
    }
    return set(o, worn(p, slot ? slot : item), v, hit) ? Dress::Ok : Dress::Refused;
}
Dress takeOff(Owner o, Ped p, uint32_t item, uint32_t slot, Limit* hit) {
    if (hit) *hit = Limit::None;
    if (closed(o) || !item == !slot || !vhx::ready(vhx::Feature::WornEquip) || !metaped::canWear()) return Dress::Refused;
    const bool lead = isLead(p);
    if (lead && keroseneDresses(p)) return Dress::Kerosene;
    if (takenOff(o, p, item, slot)) return Dress::Ok;
    std::vector<VhWornKey> on;
    if (!readWorn(p, &on)) return Dress::Refused;
    if (item) {
        if (const Key guess = worn(p, item); entryOf(o, guess) >= 0) return unset(o, guess), Dress::Ok;  // it was still loading
        const auto known = g_slotOf.find(item);
        if (known == g_slotOf.end()) return Dress::None;
        slot = known->second;
    } else {
        slot = slotOfCategory(slot);
    }
    if (metaped::bodyPart(slot)) return Dress::Body;
    const Key k = worn(p, slot);
    const WornSlot* s = slotAt(k);
    const int mine = entryOf(o, k), top = topOf(k);
    const bool own = s && s->read && (item ? wears(s->own, item) : !s->own.empty());
    if (mine >= 0 && !g_list[mine].value.u && (!item || own || wasBad(p, 0))) return Dress::Ok;  // done already
    const std::vector<VhWornKey> here = inSlot(on, slot);
    const bool coming = top >= 0 && g_list[top].value.u && (!item || g_list[top].value.u == item);
    if (!coming && !(item ? wears(here, item) : !here.empty())) return Dress::None;
    if (!metaped::listable(slot) || !bodyUnder(on, slot, lead) || wasBad(p, 0)) return Dress::Fixed;
    std::vector<VhWornKey> was = s && s->read ? s->own : here;
    if (!allKeyed(p, was)) return Dress::Fixed;
    return set(o, k, Value{}, hit) ? Dress::Ok : Dress::Refused;
}

void ownClothes(const Ped& p, std::vector<metaped::Worn>* worn) {
    for (const WornSlot& s : g_worn) {
        if (!s.lead || !s.read || !pedIs(s, p)) continue;
        const auto on = [&](uint32_t item) { return std::any_of(worn->begin(), worn->end(), [item](const metaped::Worn& x) { return x.item == item; }); };
        const auto drop = [&](uint32_t item) {
            if (!wears(s.own, item)) worn->erase(std::remove_if(worn->begin(), worn->end(), [item](const metaped::Worn& x) { return x.item == item; }), worn->end());
        };
        if (s.guess && !(s.put > 0)) continue;
        if (s.guess) drop(s.sub);
        // Somebody else has dressed it since: that's the ped's own now
        const bool any = std::any_of(worn->begin(), worn->end(), [&s](const metaped::Worn& x) { return x.item && slotOfCategory(x.cat) == s.sub; });
        if (!s.guess && s.sure && (s.left ? !on(s.left) : any)) continue;
        if (gaveUp(s) && std::any_of(worn->begin(), worn->end(), [&s](const metaped::Worn& x) { return x.item && slotOfCategory(x.cat) == s.sub && !wears(s.own, x.item) && !sameHas(s.ours, x.item); })) continue;
        for (const uint32_t item : s.ours) drop(item);
        const size_t before = worn->size();
        for (const VhWornKey& x : s.own) {
            if (std::any_of(worn->begin(), worn->begin() + ptrdiff_t(before), [&x](const metaped::Worn& w) { return w.item == x.item; })) continue;
            metaped::Worn w;
            w.item = x.item, w.cat = x.category, w.key = pieceOf(x.key), w.keyAt = x.hasKey ? 0 : -1;
            worn->push_back(w);
        }
    }
}
bool ownLook() { return !leadTouched(); }
bool ownMissing() {
    return std::any_of(g_worn.begin(), g_worn.end(), [](const WornSlot& s) { return s.lead && s.lacks && game::exists(entityOf(keyOf(s))); });
}
void playerDresses() {
    g_ownUntil = std::max(g_ownUntil, util::now() + 1), g_dressing = util::now() + 60;
    takeOut([](const Entry& e) {
        const WornSlot* s = e.key.kind == Kind::Worn ? slotAt(e.key) : nullptr;
        return s && s->lead;
    });
    for (WornSlot& s : g_worn) if (s.lead && gaveUp(s)) dropMissing(s);
    hurryLeads();
    if (ownLook()) return;
    if (jobs::here()) ownClothesBack();
    else jobs::post("Putting your own clothes back on", [] { ownClothesBack(); });  // before the one that dresses
}
bool ownClothesBack(double seconds) {
    const double end = util::now() + seconds;
    g_ownUntil = end + 1, g_dressing = end + 60;
    hurryLeads();
    if (jobs::here())
        while (leadTouched() && util::now() < end && !g_down) WAIT(50);
    g_ownUntil = util::now() + 3;  // after a save the game can dress them once more
    return ownLook();
}

void clear(Owner o) {
    takeOut([o](const Entry& e) { return e.owner == o; });
}
void stop(Owner o, const char* who) {
    if (closed(o)) return;
    g_closed.push_back(o);
    const std::string what = report(o);
    if (!what.empty()) util::log("addon %s: undone: %s", who ? who : "?", what.c_str());
    clear(o);
}
void allAddons() {
    const auto addons = [](const Entry& e) { return e.owner != kKerosene && e.key.kind != Kind::Owned; };  // whose a car is changes nothing in the game
    const std::string what = reportOf(addons);
    if (!what.empty()) util::log("addons: undone: %s", what.c_str());
    takeOut(addons);
}

void tick(double now) {
    if (!g_busy) return;
    if (g_gone.frames > 0) --g_gone.frames;
    run();  // what a fault in a set left
    if (g_slot.on && !g_slot.sure && g_slot.faults < kFixTries) {
        if (!safely([now] { presetWatch(now); }) && ++g_slot.faults == kFixTries) util::log("undo: the picture preset's index can't be read: it faults");
        run();
    }
    if (!g_sirens.empty()) sirensWait(now);
    // Each frame: ViceHook forgets a car's grip right after the scripts, and the next set makes it take the addon's for the car's own.
    for (Grip& g : g_grips) {
        if (g.lost || g.blind || (g.last == g.own && g.next == g.own)) continue;
        g.blind = true;
        look("car's grip", [&g] {
            const Key k{Kind::Handling, g.a, g.b, VH_HANDLING_GRIP};
            float is = 0;
            g.lost = game::exists(entityOf(k)) && !readHandling(k, &is);
            g.blind = false;
        });
    }
    if (g_following) look("sound", soundsFollow);
    if (songs::any()) look("radio station", [now] { songs::tick(now); });
    if (!g_live.empty()) holdValues(now);
    clothesTick(now);
    wheelTick(now);
    if (now < g_next) return;
    g_next = now + kEvery;

    dropGone([](const Entry&) { return true; });
    look("picture preset", presetAgain);
    bodiesAgain(now);
    if ((topOf(objective()) >= 0 || !g_line.last.empty() || !g_buttons.empty()) && playerThere()) {
        look("objective", [now] { objectiveAgain(now); });
        look("button prompt", [now] { promptsAgain(now); });
        run();
    }
    for (size_t i = g_kept.size(); i-- > 0;) {
        const int id = g_kept[i].id;
        const bool last = ++g_kept[i].tries >= kKeptTries;
        bool gone = false;
        look("map marker", [&] { gone = vhx::calls().mapMarkerRemove(id) || !blipThere(id); });
        if (!gone && last) util::log("undo: the game kept map marker %d", id);
        if (gone || last) forgetNumber(id), g_kept.erase(g_kept.begin() + i);
    }
    for (size_t i = !g_grips.empty() && playerThere() ? g_grips.size() : 0; i-- > 0;) {
        Grip& g = g_grips[i];
        const Key k{Kind::Handling, g.a, g.b, VH_HANDLING_GRIP};
        bool there = true;
        look("car's grip", [&] {
            there = game::exists(entityOf(k));
            float is = 0;  // nobody wants one, but it couldn't be put back (a wheel that didn't read right just then)
            if (there && topOf(k) < 0 && readHandling(k, &is) && is != g.own) gripSet(g, g.own);
        });
        if (!there) forget(g_grips, &g);
    }
    if (g_untune > 0) {
        bool ok = false;
        look("radio tune", [&] { ok = vhx::calls().radioStationTune(0) != FALSE; });
        if (ok) g_untune = 0, lookAtRadio();
        else if (!--g_untune) util::log("undo: the car's radio couldn't be given its own choice back");
    } else if (g_radio.look && now >= g_radio.from && topOf(radioTune()) < 0) {
        look("car radio", radioBack);
    }
    g_busy = !g_list.empty() || !g_todo.empty() || !g_kept.empty() || !g_grips.empty() || !g_line.last.empty() || !g_buttons.empty() || !g_live.empty() || !g_wheel.empty() || !g_lentGuns.empty() || !g_worn.empty() || !g_parts.empty() || g_untune || g_radio.look || g_strength ||
             std::any_of(g_sirens.begin(), g_sirens.end(), [](const Siren& s) { return s.waits; }) || g_gone.frames > 0;
}

int count(Owner o, Kind k) {
    return int(std::count_if(g_list.begin(), g_list.end(), [=](const Entry& e) { return e.owner == o && e.key.kind == k; }));
}
std::vector<Change> changes() {
    using At = std::tuple<Kind, uint64_t, uint64_t, uint32_t>;
    const auto at = [](const Key& k) { return At{k.kind, k.a, k.b, k.sub}; };
    std::set<At> seen;                           // from the newest back: the first of a key is the one in the game
    std::map<std::pair<Owner, At>, bool> shows;  // each thing once per owner: does any of it show?
    for (size_t i = g_list.size(); i-- > 0;) {
        const Entry& e = g_list[i];
        if (thing(e.key.kind)) {
            shows[{e.owner, At{e.key.kind, uint64_t(e.id), 0, e.key.sub}}] = true;
            continue;
        }
        const bool top = seen.insert(at(e.key)).second;
        bool& s = shows[{e.owner, at(counted(e.key))}];
        s = s || top;
    }
    std::vector<Change> out;
    for (const auto& [whose, shown] : shows) {
        const Kind k = std::get<0>(whose.second);
        if (out.empty() || out.back().owner != whose.first || out.back().kind != k) out.push_back({whose.first, k, 0, 0});
        ++out.back().count, out.back().covered += !shown;
    }
    return out;
}
const char* label(Kind k) { return k < Kind::Count ? rowOf(k).label : ""; }
std::string report(Owner o) {
    return reportOf([o](const Entry& e) { return e.owner == o; });
}
}  // namespace undo
