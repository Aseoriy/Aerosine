// Kerosene - undoing what an addon changed, from the addon's side: the real addons.cpp, the real undo.cpp and the two real test
// addons (examples\api-test-addon) against a stand-in game that does what ViceHook does. The test presses the rows a player
// presses: change one of everything, stop the addon in every way there is, and the game must be what it was, with the Undo
// Test page saying so. undo.cpp's own rules are in undo_test.cpp.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /W4 /WX /wd4324 /D_CRT_SECURE_NO_WARNINGS /Isrc /Iinclude /Isdk\vicehook\inc tests\undo_addons_test.cpp /link user32.lib
// (/wd4324: engine.h pads a struct on purpose). It writes only to a folder of its own in %TEMP%, and removes it.
#define NOMINMAX
#define VICEHOOK_BUILDING  // the native calls are made here, not imported
#include <windows.h>

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

#pragma warning(disable : 4701)  // addons.cpp: a handle's page, set whenever the row is found
#pragma warning(push, 3)         // Kerosene's own sources are built with /W3
#include "../src/text_format.h"
#include "../src/undo.cpp"
#include "../src/json.cpp"
#include "../src/entities.cpp"
#include "../src/radio_songs.cpp"
#include "../src/addons.cpp"
#include "../src/hud.cpp"
#include "../src/input.cpp"
#include "../src/pixtex.cpp"
#pragma warning(pop)

// Both addons in one program, each in a namespace of its own, as in the simulator (APITEST_SIM: no exports).
#define APITEST_SIM
namespace apitest_main {
#include "../examples/api-test-addon/api_test_addon.cpp"
}
#undef AT_ID
#undef AT_NAME
#undef AT_REQUIRES
#undef AT_VERSION
#undef AT_MAIN_ID
#undef AT_PARTNER_ID
#undef INFO_ROW
#define APITEST_PARTNER
namespace apitest_partner {
#include "../examples/api-test-addon/api_test_addon.cpp"
}
namespace M = apitest_main;
namespace P = apitest_partner;

HMODULE g_module = nullptr;
bool g_unloaded = false;

// ============================================================================================
//  The stand-in game
// ============================================================================================
constexpr uint32_t kOwnStation = 0x1234, kMission = 0x3155104;
double g_time = 100;
// A car's handling but its weight and its grip, by ViceHook's names (sdk\vicehook\inc\main.h has a banshee's numbers).
const std::map<uint32_t, float> kStock = {
    {VH_HANDLING_TRACTION_BIAS, 0.5f}, {VH_HANDLING_BRAKE_FORCE, 0.45f}, {VH_HANDLING_BRAKE_BIAS, 0.58f}, {VH_HANDLING_HANDBRAKE_FORCE, 0.5f}, {VH_HANDLING_STEERING_LOCK, 0.735f},
    {VH_HANDLING_GEAR_RATIO(0), -3.06f}, {VH_HANDLING_GEAR_RATIO(1), 2.36f}, {VH_HANDLING_GEAR_RATIO(2), 1.6f}, {VH_HANDLING_GEAR_RATIO(3), 1.2f},
    {VH_HANDLING_GEAR_RATIO(4), 0.92f}, {VH_HANDLING_GEAR_RATIO(5), 0.73f}, {VH_HANDLING_GEAR_RATIO(6), 0.58f}};
const std::string kNoText(8, '\0');  // a plate's, until it's set or the game draws it
struct Car {
    bool there = true;
    float mass = 1560, massStock = 1560, grip[4] = {1, 1, 1, 1}, gripStock[4] = {1, 1, 1, 1};
    std::map<uint32_t, float> rest = kStock;
    int gears = 7;       // reverse included. 0: a boat
    bool wheels = true;
    int wheel[4] = {1, 2, 3, 4};  // which ones they are: the game can make a wheel anew
    // ViceHook holds a set grip: it writes it on every wheel each frame, and a reset only gives the wheels it knew their own back
    bool held = false;
    float heldGrip = 0, heldStock[4] = {};
    int heldWheel[4] = {};
    // Siren: ViceHook's, the car's own, and the game's list, which is what traffic goes by
    bool siren = false, ownSiren = false, listed = false, sirenUnsure = false;
    bool hasPlate = true;
    std::string plate = "AH3  76Y";
    double made = -1e9;
};
struct Mark { float x, y, z; uint32_t style, icon, color; float size; Entity on; };
struct RadioStation { std::string name; std::wstring path; uint64_t icon = 0; };
struct Sound { std::wstring path; float x, range, volume; bool loop; };  // range 0: everywhere
// The game's own messages
struct GameBox { std::string title, text; double until; };
struct GamePrompt { uint32_t action; std::string text; bool pressed; };
struct GamePage { std::string title, text, buttons; bool up; int pressed; };
struct Game {
    Car car[2];
    bool inCar = true;
    std::map<int, std::vector<float>> turned, moved;  // by bone
    std::map<uint32_t, float> vars, varsShown;        // a value set is read back a frame later
    std::map<uint32_t, RadioStation> stations;
    bool vise = false;  // VISE's ViceHook.dll takes no icon
    // The car's radio plays the first wish of its list. ViceHook writes its station into that one, and puts the old one back only
    // in the same list: the game makes a new one when you get out and in, with the wish as it is then.
    uint32_t wish = kOwnStation, was = 0, tuned = 0;  // tuned: what ViceHook wrote there, 0: nothing
    int list = 1, tunedList = 0, tunes = 0;
    std::map<int, Mark> markers;
    std::map<int, Sound> sounds;
    std::set<uint32_t> varNames;         // picture values the game has besides exposure
    std::map<std::pair<uint64_t, uint64_t>, std::string> tags;  // whose a car or ped is
    std::vector<Entity> pickups;
    int lists = 0, varAsks = 0;          // looks at the whole world, picture values asked for that the game hasn't got
    bool noList = false;                 // it can't be read
    int nextId = 1;
    int again = 0;                       // the id the game gives the next marker: one it had given before
    bool noMarkers = false, noMove = false;  // the game makes none, or moves none
    int keepsMarkers = 0;                // so many removes the game doesn't do
    int refusesLook = 0;                 // 1: the icon, 2: the color, 4: the size
    std::set<int> known;                 // the markers ViceHook made: it knows them still when the game has dropped them
    int hookLines = 0;                   // lines ViceHook wrote in its log because it refused something
    std::string sirenCalls;              // SET_VEHICLE_SIREN, in order
    std::set<uint32_t> unknown;          // handling this ViceHook hasn't got
    std::map<uint64_t, Car> madeCar;     // the spawned ones, by number
    bool announces = false;              // a spawn tells the other addons, as Kerosene's does
    uint32_t mod = 0, coming = 0;  // the script timecycle modifier. coming: put on, but the index doesn't say so yet
    int lag = 0;
    float strength = 1;
    bool fiber = true;
    int bad = 0;       // a call that must never be made
    int faultIn = 0;   // that many calls on, one faults
    bool late = false;               // it does its work first (only the calls for cars and markers can)
    const char* always = nullptr;    // this one faults every time
    const char* faultedIn = "";      // the last that did
    std::map<uint32_t, uint64_t> tiles;
    std::map<uint32_t, std::string> labels;
    // spawning
    std::map<uint64_t, int> made;     // cars and peds in the world, by number: its KEROSENE_ENTITY_*
    int creates = 0, waits = 0;
    int own[2] = {};                  // Kerosene's own spawns, by VH_WORLD_*
    bool refuses = false, timesOut = false, counts = true, loading = false;
    std::function<void()> whileMaking;  // what happens while a create waits
    int looks = 0;                    // what's asked of the game
    int keeps = 0;                    // so many deletes the game doesn't do
    int worldCounts = 0;                 // times the whole world was counted
    // The game's own messages. Each type of box (7 a hint, 4 a tip, 11 a toast) counts its ids by itself
    std::string line, lineOurs;                  // the objective line, and the words a plugin put there last
    std::map<std::pair<int, int>, GameBox> boxes;
    std::map<std::pair<int, int>, int> status;   // of each there ever was: 6 after a clear
    int statusUp = 4, statusOver = 0;            // what the game says of one that's up, and of one that ended by itself: nobody knows that one
    int nextBox[12] = {};
    bool boxesWait = false, statusNative = true; // boxesWait: the game shows them later, so their time doesn't pass
    std::map<uint32_t, GameBox> subtitles;
    std::map<int, GamePrompt> prompts;
    std::map<int, GamePage> pages;
    uint32_t nextSubtitle = 0x80000001;          // below 0 as an int
    int nextPrompt = 21518, nextPage = 1;
    uint32_t pressing = 0;                       // the control that's pressed in the next frame
    std::string takesNo;                         // letters of what it doesn't take: O P H S N (a tip) T (a toast) A
    int shows = 0, lineLooks = 0;                // asked to show one, asked what the line says
    std::vector<std::string> shown;              // the texts of all it took
} g;
std::vector<std::string> g_logs;
void (*g_unloadHandler)() = nullptr;
std::deque<std::function<void()>> g_jobs;
bool g_oldViceHook = false;
std::map<vhx::Feature, vhx::State> g_say;  // what ViceHook says about one, when it isn't ready
std::set<vhx::Feature> g_unsure;

void fault(const char* what) { g.faultedIn = what; RaiseException(0xC0000005, 0, 0, nullptr); }
void mayFault(const char* what = "another") {
    if (g.always && !strcmp(g.always, what)) fault(what);
    if (!g.late && g.faultIn && !--g.faultIn) fault(what);
}
BOOL did(const char* what, BOOL r = TRUE) {  // at the end of a call
    if (g.late && g.faultIn && !--g.faultIn) fault(what);
    return r;
}
bool isMe(const Entity& e) { return e.b == 0xBED && e.a == 1 && !g.loading; }
bool isMade(const Entity& e) { return e.b == 0x3ADE && g.made.count(e.a) && !g.loading; }
Car* carOf(const Entity& e) {
    if (e.b == 0xCA7) return e.a >= 1 && e.a <= 2 && g.car[e.a - 1].there ? &g.car[e.a - 1] : nullptr;
    return isMade(e) && g.made[e.a] == KEROSENE_ENTITY_VEHICLE ? &g.madeCar[e.a] : nullptr;
}
Vehicle car(int i) { Vehicle v; v.a = uint64_t(i) + 1, v.b = 0xCA7; return v; }

// What Kerosene must have refused itself counts as bad: ViceHook logs a line for each.
BOOL fHandlingSet(Vehicle v, uint32_t field, float value) {
    mayFault("handling set");
    Car* c = carOf(v);
    if (!c) return ++g.bad, FALSE;
    if (g.unknown.count(field) || (field == VH_HANDLING_GRIP && !c->wheels)) return ++g.hookLines, FALSE;
    const float size = fabsf(value);
    const bool gear = field - VH_HANDLING_GEAR_RATIO(0) < uint32_t(c->gears), split = field == VH_HANDLING_TRACTION_BIAS || field == VH_HANDLING_BRAKE_BIAS;
    if (!std::isfinite(value) || !(field == VH_HANDLING_MASS ? value > 1 : gear ? size > 0 && size < 100 : split ? value >= 0 && value <= 1 :
          field == VH_HANDLING_STEERING_LOCK ? value > 0 && value < 1.571f : (field == VH_HANDLING_GRIP || kStock.count(field)) && value > 0 && value < 10)) return ++g.bad, FALSE;
    if (field == VH_HANDLING_MASS) c->mass = value;
    else if (field == VH_HANDLING_GRIP) {
        if (!c->held) memcpy(c->heldStock, c->grip, sizeof c->grip), memcpy(c->heldWheel, c->wheel, sizeof c->wheel);
        c->held = true, c->heldGrip = value;
        for (float& w : c->grip) w = value;
    }
    else c->rest[field] = value;
    return did("handling set");
}
BOOL fHandlingGet(Vehicle v, uint32_t field, float* out) {
    mayFault("handling get");
    const Car* c = carOf(v);
    if (!c || g.unknown.count(field) || (field == VH_HANDLING_GRIP && !c->wheels) || (field == VH_HANDLING_GEAR_COUNT && !c->gears)) return FALSE;
    if (field - VH_HANDLING_GEAR_RATIO(0) < 100 && field - VH_HANDLING_GEAR_RATIO(0) >= uint32_t(c->gears)) return FALSE;
    if (field == VH_HANDLING_GEAR_COUNT) return *out = float(c->gears), TRUE;
    if (field == VH_HANDLING_MASS) return *out = c->mass, TRUE;
    if (field == VH_HANDLING_GRIP) return *out = c->grip[0], TRUE;
    return c->rest.count(field) ? (*out = c->rest.at(field), TRUE) : FALSE;
}
void fHandlingReset(Vehicle v) {
    mayFault("handling reset");
    Car* c = carOf(v);
    if (!c) { ++g.bad; return; }  // a null car would reset them all
    c->mass = c->massStock, c->rest = kStock;
    for (int i = 0; i < 4; ++i) for (int k = 0; k < 4 && c->held; ++k) if (c->wheel[i] == c->heldWheel[k]) c->grip[i] = c->heldStock[k];
    c->held = false;
    did("handling reset");
}
void holdGrip(Car& c) { if (c.held && c.wheels) for (float& w : c.grip) w = c.heldGrip; }
void newWheels(Car& c, int from) {  // the game makes them anew from this one on: with their own grip, and ViceHook doesn't know them
    static int next = 100;
    for (int i = from; i < 4; ++i) c.wheel[i] = ++next, c.grip[i] = c.gripStock[i] = c.gripStock[0];
}
BOOL fSiren(Vehicle v, BOOL on) {
    Car* c = carOf(v);
    if (!c) return ++g.bad, FALSE;
    c->sirenUnsure = c->sirenUnsure || (g.faultIn == 1 && !g.late) || (g.always && !strcmp(g.always, "siren"));
    mayFault("siren");
    if (c->siren == (on != FALSE) && !c->sirenUnsure) ++g.bad;  // on for its first addon and off after its last, once each
    c->siren = c->listed = on != FALSE;  // off takes it from the game's list, even while its own siren is on
    c->sirenUnsure = true;
    did("siren");
    c->sirenUnsure = false;
    return TRUE;
}
void drawPlate(Car& c) { if (c.plate == kNoText && g_time >= c.made + 1) c.plate = "XY4  20Z"; }  // the game's own, when nobody set one
BOOL fPlateGet(Vehicle v, char* out, int cap) {
    mayFault("plate get");
    Car* c = carOf(v);
    if (!c || cap < 9) return ++g.bad, FALSE;
    if (!c->hasPlate) return FALSE;
    drawPlate(*c);
    for (int i = 0; i < 8; ++i) out[i] = c->plate[size_t(i)] ? c->plate[size_t(i)] : ' ';
    return out[8] = 0, TRUE;
}
BOOL fPlateSet(Vehicle v, const char* text) {
    mayFault("plate set");
    Car* c = carOf(v);
    const size_t n = strlen(text);
    if (!c || !n || n > 8) return ++g.bad, FALSE;
    drawPlate(*c);
    if (!c->hasPlate || c->plate != kNoText) return FALSE;
    c->plate.assign(8, ' ');
    for (size_t i = 0; i < n; ++i) c->plate[i] = char(toupper(text[i]));
    return TRUE;
}
int g_bones = 1000;  // how many of API Test's names this body has
bool boneThere(int tag) {
    if (tag == 0x5226 || tag == 0xD1AB) return true;  // SKEL_HEAD, SKEL_L_FOREARM: as the game has them
    for (const char* n : {"SKEL_NECK1", "SKEL_SPINE4", "FB_JAW", "FB_L_EYEBALL", "FB_R_EYEBALL"}) if (tag == bodyshape::boneTag(n)) return true;
    const auto& names = apitest_main::boneNames();
    for (int i = 0; i < int(names.size()) && i < g_bones; ++i) if (int(apitest_main::boneTag(names[size_t(i)].c_str())) == tag) return true;
    return false;
}
bool boneRoom(int tag) {  // a bone's turn and move are one of ViceHook's 64
    std::map<int, int> used;
    for (const auto& b : g.turned) ++used[b.first];
    for (const auto& b : g.moved) ++used[b.first];
    return used.count(tag) || used.size() < 64;
}
BOOL fTurnSet(Ped p, int tag, float x, float y, float z) {
    mayFault();
    if (!isMe(p) || !boneThere(tag) || !boneRoom(tag)) return FALSE;
    return g.turned[tag] = {x, y, z}, TRUE;
}
BOOL fMoveSet(Ped p, int tag, float x, float y, float z, float sx, float sy, float sz) {
    mayFault();
    for (float s : {sx, sy, sz}) if (s < 0.1f || s > 4) return FALSE;
    if (!isMe(p) || !boneThere(tag) || !boneRoom(tag)) return FALSE;
    return g.moved[tag] = {x, y, z, sx, sy, sz}, TRUE;
}
void fTurnClear(Ped, int tag) { mayFault(); if (!tag) ++g.bad; g.turned.erase(tag); }
void fMoveClear(Ped, int tag) { mayFault(); if (!tag) ++g.bad; g.moved.erase(tag); }
uint32_t exposureVar() { return util::joaat("postfx_exposure"); }
bool varThere(uint32_t v) { return v == exposureVar() || g.varNames.count(v); }
BOOL fVarSet(uint32_t v, float value) { mayFault(); return varThere(v) ? (g.vars[v] = value, TRUE) : FALSE; }
BOOL fVarGet(uint32_t v, float* out) { return varThere(v) ? (*out = g.varsShown.count(v) ? g.varsShown[v] : 0.f, TRUE) : (++g.varAsks, FALSE); }
void fVarClear(uint32_t v) { mayFault(); if (!v) ++g.bad; g.vars.erase(v); }
int newMark(Vector3 at, uint32_t style, Entity on) {
    if (style != VH_MARKER_WAYPOINT && style != VH_MARKER_FRIENDLY && style != VH_MARKER_OBJECTIVE && style != VH_MARKER_SAFEHOUSE) ++g.bad;  // nobody could see it
    if (!g.fiber || g.noMarkers) return 0;
    const int id = g.again ? g.again : g.nextId++;
    g.again = 0;
    if (g.markers.count(id)) ++g.bad;
    g.known.insert(id);
    g.markers[id] = {at.x, at.y, at.z, style, 0, 0, 1, on};
    return id;
}
namespace game { Vector3 coords(const Entity& e); }
int fMarkerAdd(Vector3 at, uint32_t style) { mayFault("marker add"); return newMark(at, style, {}); }
int fMarkerOn(Entity e, uint32_t style) {
    mayFault("marker on");
    if (!carOf(e) && !isMe(e) && !isMade(e)) return 0;
    return newMark(game::coords(e), style, e);
}
// An id that ViceHook never gave: Kerosene didn't ask whose it is. One that the game has dropped: ViceHook calls the game all the same.
Mark* markOf(int id) {
    static Mark dropped;
    if (!g.known.count(id)) ++g.bad;
    const auto at = g.markers.find(id);
    return !g.fiber || !g.known.count(id) ? nullptr : at == g.markers.end() ? &dropped : &at->second;
}
BOOL fMarkerMove(int id, Vector3 at) {
    mayFault("marker move");
    Mark* m = markOf(id);
    if (!m) return FALSE;
    m->on = Entity{};  // before the game can refuse
    if (g.noMove || !g.markers.count(id)) return FALSE;
    m->x = at.x, m->y = at.y, m->z = at.z;
    return did("marker move");
}
BOOL fMarkerIcon(int id, uint32_t icon) {
    mayFault("marker icon");
    Mark* m = markOf(id);
    if (!m || !icon) return ++g.bad, FALSE;
    if (g.refusesLook & 1) return FALSE;
    m->icon = icon;
    return did("marker icon");
}
BOOL fMarkerColor(int id, uint32_t color) {
    mayFault("marker color");
    Mark* m = markOf(id);
    if (!m) return FALSE;
    if (g.refusesLook & 2) return FALSE;
    m->color = color;
    return did("marker color");
}
BOOL fMarkerSize(int id, float size) {
    mayFault("marker size");
    Mark* m = markOf(id);
    if (!m || !(size > 0 && size <= 10)) return ++g.bad, FALSE;
    if (g.refusesLook & 4) return FALSE;
    m->size = size;
    return did("marker size");
}
BOOL fMarkerRemove(int id) {
    mayFault("marker remove");
    if (!g.fiber || !g.known.count(id) || (g.keepsMarkers > 0 && g.keepsMarkers--)) return FALSE;
    g.markers.erase(id), g.known.erase(id);
    return did("marker remove");
}
int newSound(const wchar_t* path, float x, float range, float volume, BOOL loop) {
    mayFault();
    std::error_code ec;
    if (std::filesystem::file_size(path, ec) < 100 || ec) return 0;
    g.sounds[g.nextId] = {path, x, range, volume, loop != FALSE};
    return g.nextId++;
}
int fPlayAt(const wchar_t* path, Vector3 at, float range, float volume, BOOL loop) { return g.bad += !(range > 0), newSound(path, at.x, range, volume, loop); }
int fPlay(const wchar_t* path, float volume, BOOL loop) { return newSound(path, 0, 0, volume, loop); }
BOOL fSoundMove(int id, Vector3 at) { mayFault(); return g.sounds.count(id) && g.sounds[id].range > 0 ? (g.sounds[id].x = at.x, TRUE) : FALSE; }
BOOL fSoundVolume(int id, float volume) { mayFault(); return g.sounds.count(id) ? (g.sounds[id].volume = volume, TRUE) : FALSE; }
int fWorld(int kind, Entity* out, int cap) {
    ++g.lists;
    if (g.noList) return ++g.hookLines, -1;
    std::vector<Entity> all;
    const auto add = [&all](uint64_t a, uint64_t b) { Entity e; e.a = a, e.b = b, all.push_back(e); };
    if (kind == VH_WORLD_PEDS) add(1, 0xBED);
    if (kind == VH_WORLD_VEHICLES) for (int i = 0; i < 2; ++i) if (g.car[i].there) add(uint64_t(i) + 1, 0xCA7);
    for (const auto& m : g.made) if (m.second == kind) add(m.first, 0x3ADE);
    if (kind == VH_WORLD_PICKUPS) all = g.pickups;
    for (size_t i = 0; i < all.size() && int(i) < cap; ++i) out[i] = all[i];
    return int(all.size());
}
BOOL fOwnerSet(Entity e, const char* who) {
    if ((!carOf(e) && !isMe(e) && !isMade(e)) || (who && (!*who || strlen(who) > 64))) return ++g.bad, FALSE;
    return who ? (g.tags[{e.a, e.b}] = who, TRUE) : (g.tags.erase({e.a, e.b}), TRUE);
}
int fOwnerGet(Entity e, char* out, int cap) {
    const auto it = g.tags.find({e.a, e.b});
    snprintf(out, size_t(cap), "%s", it == g.tags.end() ? "" : it->second.c_str());
    return int(strlen(out));
}
BOOL fStop(int id) { mayFault(); return g.sounds.erase(id) ? TRUE : FALSE; }
int fPlaying(int id) { return g.sounds.count(id) ? 1 : -1; }
void untune() {
    if (g.tuned && g.tunedList == g.list && g.wish == g.tuned) g.wish = g.was;
    g.tuned = 0;
}
uint32_t fStationAdd(const char* id, const char* name, const wchar_t* folder) {
    mayFault();
    const uint32_t hash = util::joaat(id);
    std::error_code ec;
    if (!g.fiber || g.stations.count(hash) || !std::filesystem::is_directory(folder, ec)) return 0;
    g.stations[hash] = {name, folder};
    return hash;
}
BOOL fStationRemove(uint32_t hash) {
    mayFault();
    if (!g.fiber || !g.stations.erase(hash)) return FALSE;
    if (g.tuned == hash) untune();
    return TRUE;
}
BOOL fStationIcon(uint32_t hash, uint64_t icon) { return g.stations.count(hash) && icon != 13 && !g.vise ? (g.stations[hash].icon = icon, TRUE) : FALSE; }
BOOL fTune(uint32_t hash) {
    mayFault();
    if (!g.fiber) return FALSE;
    ++g.tunes;
    untune();  // before it can refuse
    if (!hash) return TRUE;
    if ((!g.stations.count(hash) && hash != kOwnStation) || !g.inCar) return FALSE;
    g.was = g.wish, g.wish = g.tuned = hash, g.tunedList = g.list;
    return TRUE;
}
BOOL fTileAdd(uint32_t id, uint64_t icon) {
    mayFault();
    if (!id || (!g.tiles.count(id) && g.tiles.size() >= 14)) return FALSE;
    return g.tiles[id] = icon, TRUE;
}
BOOL fTileRemove(uint32_t id) { mayFault(); return g.tiles.erase(id) ? TRUE : FALSE; }
int fTileShown(uint32_t id) { return g.tiles.count(id) ? 0 : -1; }
BOOL fLabelSet(uint32_t hash, const char* text) {
    mayFault();
    if (!hash || strlen(text) > 511 || (!g.labels.count(hash) && g.labels.size() >= 256)) return FALSE;
    return g.labels[hash] = text, TRUE;
}
void fLabelClear(uint32_t hash) { mayFault(); g.labels.erase(hash); }
BOOL fSpawnCount(int kind, int* count, int* limit) {
    ++g.looks, ++g.worldCounts;
    *count = kind < 2 ? g.own[kind] : 0, *limit = kind == VH_WORLD_PEDS ? 120 : kind == VH_WORLD_VEHICLES ? 98 : 0;
    for (const auto& m : g.made) *count += m.second == kind;  // KEROSENE_ENTITY_* and VH_WORLD_* have the same numbers
    return TRUE;
}
uint32_t fNow() { return g.inCar ? g.wish : 0; }

// ---- the game's own messages, as ViceHook makes them (src\\spawn.cpp, src\\pause.cpp there). What it would refuse with a line in its log is bad.
// One that gives an id faults only before it does anything: ViceHook catches what happens later.
bool messageFits(const char* t, size_t most, bool lines = false) {
    const size_t n = t ? strlen(t) : 0;
    for (size_t i = 0; i < n; ++i) if ((uint8_t(t[i]) < 0x20 && !(lines && t[i] == '\n')) || t[i] == 0x7F) return false;
    return n && n <= most && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, t, int(n), nullptr, 0) > 0;
}
bool takes(char what, bool good, const char* text) {
    ++g.shows, g.bad += !good;
    if (!good || g.takesNo.find(what) != std::string::npos) return false;
    return g.shown.push_back(text), true;
}
BOOL fObjective(const char* t, int ms) {
    mayFault("objective");
    if (!takes('O', messageFits(t, 255) && ms >= 0 && ms <= 60000 && (g.line.empty() || g.line == g.lineOurs), t)) return FALSE;
    g.line = g.lineOurs = t;
    return did("objective");
}
BOOL fObjectiveClear() {
    mayFault("objective clear");
    if (!g.line.empty() && g.line != g.lineOurs) return ++g.bad, FALSE;
    g.line.clear(), g.lineOurs.clear();
    return did("objective clear");
}
int fObjectiveGet(char* out, int cap) {
    mayFault("objective get");
    ++g.lineLooks;
    snprintf(out, size_t(cap), "%s", g.line.c_str());
    return int(g.line.size());
}
int newBox(int type, char what, const char* title, const char* t, float seconds) {
    if (!takes(what, messageFits(t, 255) && (!title || messageFits(title, 255)) && seconds > 0 && seconds <= 60, t)) return 0;
    const int id = ++g.nextBox[type];
    g.boxes[{type, id}] = {title ? title : "", t, g_time + seconds};
    return id;
}
void boxClear(int type, int id) { if (g.boxes.erase({type, id})) g.status[{type, id}] = 6; }
int fHint(const char* title, const char* t, float seconds) { mayFault("hint"); return newBox(7, 'H', title, t, seconds); }
void fHintClear(int id) { mayFault("hint clear"); boxClear(7, id), did("hint clear"); }
int fNotice(int look, const char* t, float seconds) {
    mayFault("notice");
    if (look != VH_NOTICE_TIP && look != VH_NOTICE_TOAST) return ++g.bad, 0;
    return newBox(look, look == VH_NOTICE_TOAST ? 'T' : 'N', nullptr, t, seconds);
}
void fNoticeClear(int look, int id) { mayFault("notice clear"); boxClear(look, id), did("notice clear"); }
uint32_t fSubtitle(const char* t, int ms) {
    mayFault("subtitle");
    if (!takes('S', messageFits(t, 511) && ms >= 1 && ms <= 30000, t)) return 0;
    g.subtitles[g.nextSubtitle] = {"", t, g_time + ms / 1000.0};
    return g.nextSubtitle++;
}
BOOL fSubtitleClear(uint32_t id) { mayFault("subtitle clear"); g.subtitles.erase(id); return did("subtitle clear"); }
int fPrompt(const char* t, uint32_t action) {
    mayFault("prompt");
    if (!takes('P', messageFits(t, 255) && action, t)) return 0;
    g.prompts[g.nextPrompt] = {action, t, false};
    return g.nextPrompt++;
}
BOOL fPromptShown(int id) { mayFault("prompt shown"); return g.prompts.count(id) ? TRUE : FALSE; }
BOOL fPromptPressed(int id) { mayFault("prompt pressed"); return g.prompts.count(id) && g.prompts[id].pressed ? TRUE : FALSE; }
void fPromptDelete(int id) { mayFault("prompt delete"); g.prompts.erase(id), did("prompt delete"); }
void* fPatternFind(const char*, int* count) { return *count = 0, nullptr; }  // the page's background: undo_test tries it
int fHookInstall(HMODULE, void*, void*, void**, const void*, int) { return 0; }
int fAlertOpen(const char* title, const char* t, const char* buttons) {
    mayFault("alert open");
    const std::string b = buttons ? buttons : "Back";
    int lines = 1;
    size_t longest = 0, from = 0;
    for (size_t i = 0; i <= b.size(); ++i) if (i == b.size() || b[i] == '\n') longest = i == from ? 999 : std::max(longest, i - from), from = i + 1, lines += i < b.size();
    if (!takes('A', messageFits(title, 127) && messageFits(t, 4095, true) && messageFits(b.c_str(), 4 * 63 + 3, true) && lines <= 4 && longest <= 63, t)) return 0;
    if (g.pages.size() >= 8) {  // the oldest one that a press closed and that was read makes room. The others can be other plugins' too
        const auto old = std::find_if(g.pages.begin(), g.pages.end(), [](const auto& p) { return !p.second.up && !p.second.pressed; });
        if (old == g.pages.end()) return ++g.hookLines, 0;
        g.pages.erase(old);
    }
    g.pages[g.nextPage] = {title, t, b, true, 0};
    return g.nextPage++;
}
int fAlertPoll(int id) {
    mayFault("alert poll");
    return g.pages.count(id) ? std::exchange(g.pages[id].pressed, 0) : -1;
}
int fAlertState(int id) {
    mayFault("alert state");
    return g.pages.count(id) ? int(g.pages[id].up) | (g.pages[id].pressed ? 2 : 0) : -1;
}
BOOL fAlertClose(int id) { mayFault("alert close"); g.pages.erase(id); return did("alert close"); }
void messagesFrame() {
    for (auto& p : g.prompts) p.second.pressed = p.second.action == g.pressing;
    g.pressing = 0;
    for (auto it = g.boxes.begin(); it != g.boxes.end();) {
        if (g.boxesWait || g_time < it->second.until) { ++it; continue; }
        g.status[it->first] = g.statusOver, it = g.boxes.erase(it);
    }
    for (auto it = g.subtitles.begin(); it != g.subtitles.end();) it = g_time < it->second.until ? std::next(it) : g.subtitles.erase(it);
}
std::string messagesNow() {  // all of them, as the player sees them
    std::string s = g.line.empty() ? "" : "line: " + g.line + ". ";
    for (const auto& b : g.boxes) s += (b.first.first == 7 ? "hint: " : b.first.first == VH_NOTICE_TIP ? "tip: " : "toast: ") + (b.second.title.empty() ? "" : "[" + b.second.title + "] ") + b.second.text + ". ";
    for (const auto& t : g.subtitles) s += "subtitle: " + t.second.text + ". ";
    for (const auto& p : g.prompts) {
        const uint32_t a = p.second.action;
        s += std::string("prompt ") + (a == 0x5181713D ? "A" : a == 0x3B24C470 ? "B" : a == 0xE3BF959B ? "X" : a == 0xD51B784F ? "Y" : "?") + ": " + p.second.text + ". ";
    }
    for (const auto& p : g.pages) s += (p.second.up ? "pop-up: [" : "closed pop-up: [") + p.second.title + "] " + p.second.text + " (" + p.second.buttons + "). ";
    return s;
}

int indexOf(uint32_t mod) {
    return mod == util::joaat("EquipmentNightVision") ? 747 : mod == util::joaat("w_mod_precip_100_heavyrain") ? 3282 : mod == util::joaat("rain") ? 3290 : mod == kMission ? 63 : -1;
}
uint64_t g_native, g_args[16], g_ret[4];
int g_argc;
void nativeInit(uint64_t id) { g_native = id, g_argc = 0; }
void nativePush64(uint64_t v) { g_args[g_argc++ & 15] = v; }
uint64_t* nativeCall() {
    memset(g_ret, 0, sizeof g_ret);
    ++g.looks;
    switch (g_native) {
    case 0x0B7E27F3006D85F6ull:  // SET_TRANSITION_TIMECYCLE_MODIFIER: a name it hasn't got does nothing
        mayFault();
        if (indexOf(uint32_t(g_args[0])) >= 0) g.coming = uint32_t(g_args[0]) == g.mod ? 0 : uint32_t(g_args[0]), g.lag = 2;
        break;
    case 0xEB31C3C7A18DFDD6ull: g_ret[0] = 0x3CA3D70A; break;               // GET_FRAME_TIME: 0.02
    case 0x3AB3C0C80248B363ull: memcpy(&g.strength, &g_args[0], 4); break;  // SET_TIMECYCLE_MODIFIER_STRENGTH
    case 0x29CB6E04F1C0B50Dull: mayFault(); g.mod = g.coming = 0; break;    // CLEAR_TIMECYCLE_MODIFIER
    case 0x6C1D4C2C58FAC6BDull: {                                           // GET_TIMECYCLE_MODIFIER_INDEX
        const int64_t i = g.mod ? indexOf(g.mod) : -1;
        memcpy(g_ret, &i, 8);
        break;
    }
    case 0xA03313B33C26950Bull: {  // IS_ENTITY_A_VEHICLE
        Entity e;
        e.a = g_args[0], e.b = g_args[1];
        g_ret[0] = carOf(e) != nullptr;
        break;
    }
    case 0xBF7F4C4E327D05E8ull:  // DOES_BLIP_EXIST
        mayFault("marker there");
        g_ret[0] = g.markers.count(int(g_args[0])) != 0;
        break;
    case 0x2BD8340A7E0612F6ull:    // IS_VEHICLE_SIREN_ON
    case 0x1B9107B9A2DDFF65ull: {  // SET_VEHICLE_SIREN. Off and on in one frame doesn't put it on the game's list again
        Entity e;
        e.a = g_args[0], e.b = g_args[1];
        Car* c = carOf(e);
        if (!c) { ++g.bad; break; }
        g_ret[0] = c->ownSiren;
        if (g_native == 0x2BD8340A7E0612F6ull) break;
        mayFault("own siren");
        const bool on = (g_args[2] & 0xFF) != 0;
        c->ownSiren = on;
        g.sirenCalls += on ? "on " : "off ";
        break;
    }
    case 0x333B03B7D4BE2E66ull: {  // _GET_MESSAGE_REQUEST_STATUS
        mayFault("message status");
        const std::pair<int, int> of{int(g_args[0]), int(g_args[1])};
        g.bad += !g.statusNative;
        g_ret[0] = uint64_t(g.boxes.count(of) ? g.statusUp : g.status.count(of) ? g.status[of] : 0);
        break;
    }
    case 0x41A551CEC0BD72F7ull: g_ret[0] = boneThere(int(g_args[2])) ? 1 : ~0ull; break;  // GET_PED_BONE_INDEX
    case 0x52BF8B2E503E358Aull: g_ret[0] = g_args[1] == 0x91C; break;  // DOES_PICKUP_EXIST
    case 0xE2DA35F466854298ull: g_ret[0] = g.inCar; break;  // IS_PED_IN_ANY_VEHICLE
    default: break;  // Kerosene's own watch of the player, for the addons' events: nothing happens
    }
    return g_ret;
}
uint32_t getGameVersion() { return 0; }
uint32_t getHookVersion() { return 0x001D02; }
void scriptWait(DWORD) { ++g.waits; }  // nothing in the undo may wait: isBack checks

namespace bodyshape { bool poseHookFirst() { return true; } }
#include "stand_in_bodies.inl"
#include "stand_in_clothes.inl"
bool valueCar(const Entity& e) { return carOf(e) != nullptr; }
bool valuePed(const Entity& e) { return isMe(e) || (isMade(e) && g.made[e.a] == KEROSENE_ENTITY_PED); }
void valueCall(bool set) { mayFault(set ? "game value" : "game value read"); }
void valueDone() { did("another"); }
#include "stand_in_values.inl"
#include "stand_in_phone.inl"
bool g_jobRuns = false;
void gunCall(char c) { static char n[] = "gun ?"; n[4] = c, mayFault(n); }
void gunDone() { did("another"); }
bool gunJob() { return g_jobRuns; }
bool gunPed(const Entity& e) { return valuePed(e); }
Entity gunMe() { Entity e; e.a = 1, e.b = 0xBED; return e; }
#include "stand_in_weapons.inl"
int fShot(const char* path, BOOL overlay);
int fShotIs(int id);
void fGradient(float x, float y, float w, float h, uint32_t from, uint32_t to, int dir, float radius, float line);
void fImagePart(int t, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float op);
int fDressed(Ped* out, int cap);
uint32_t fFocused();
std::set<uint64_t> g_dressedLately;
namespace metaped { bool dressedLately(const Entity& e) { return g_dressedLately.count(e.a) != 0; } }
void* getGameBase() { return nullptr; }
namespace vhx {
const Calls& calls() {
    static Calls now;
    static const Calls all = [] {
        Calls c;
        c.vehicleHandlingSet = fHandlingSet, c.vehicleHandlingGet = fHandlingGet, c.vehicleHandlingReset = fHandlingReset;
        c.pedBoneRotationSet = fTurnSet, c.pedBoneRotationClear = fTurnClear, c.pedBoneTransformSet = fMoveSet, c.pedBoneTransformClear = fMoveClear;
        c.timecycleVarSet = fVarSet, c.timecycleVarGet = fVarGet, c.timecycleVarClear = fVarClear;
        c.mapMarkerAdd = fMarkerAdd, c.mapMarkerAddForEntity = fMarkerOn, c.mapMarkerRemove = fMarkerRemove;
        c.mapMarkerMove = fMarkerMove, c.mapMarkerSprite = fMarkerIcon, c.mapMarkerColour = fMarkerColor, c.mapMarkerScale = fMarkerSize;
        c.vehicleSirenTraffic = fSiren, c.vehiclePlateGet = fPlateGet, c.vehiclePlateSet = fPlateSet;
        c.audioPlay = fPlay, c.audioMove = fSoundMove, c.audioVolume = fSoundVolume, c.worldGetAll = fWorld, c.entityOwnerSet = fOwnerSet, c.entityOwnerGet = fOwnerGet;
        c.audioPlayAt = fPlayAt, c.audioStop = fStop, c.audioPlaying = fPlaying;
        c.radioStationAdd = fStationAdd, c.radioStationRemove = fStationRemove, c.radioStationIcon = fStationIcon;
        c.radioStationTune = fTune, c.radioStationNow = fNow;
        c.phoneAppAdd = fTileAdd, c.phoneAppRemove = fTileRemove, c.phoneAppShown = fTileShown;
        c.textLabelSet = fLabelSet, c.textLabelClear = fLabelClear, c.scriptSpawnCount = fSpawnCount;
        c.hudObjective = fObjective, c.hudObjectiveClear = fObjectiveClear, c.hudObjectiveGet = fObjectiveGet, c.hudHint = fHint, c.hudHintClear = fHintClear;
        c.hudSubtitle = fSubtitle, c.hudSubtitleClear = fSubtitleClear, c.hudNotice = fNotice, c.hudNoticeClear = fNoticeClear;
        c.hudPromptFor = fPrompt, c.hudPromptShown = fPromptShown, c.hudPromptPressed = fPromptPressed, c.hudPromptDelete = fPromptDelete;
        c.alertOpen = fAlertOpen, c.alertPoll = fAlertPoll, c.alertState = fAlertState, c.alertClose = fAlertClose;
        c.patternFind = fPatternFind, c.hookInstall = fHookInstall;
        standInBodies(c), standInClothes(c), standInValues(c), standInPhone(c), standInWeapons(c);
        c.captureScreen = fShot, c.captureScreenState = fShotIs, c.drawGradient = fGradient, c.drawImagePart = fImagePart, c.pedsDressed = fDressed, c.phoneFocusedApp = fFocused;
        return c;
    }();
    // The calls for cars, markers and messages that this ViceHook hasn't got are null, as they'd be: calling one is a crash here too.
    now = all;
    const auto old = [](Feature f) { return state(f) != State::Ready; };
    if (old(Feature::Handling)) now.vehicleHandlingSet = nullptr, now.vehicleHandlingGet = nullptr, now.vehicleHandlingReset = nullptr;
    if (old(Feature::SirenTraffic)) now.vehicleSirenTraffic = nullptr;
    if (old(Feature::Plates)) now.vehiclePlateGet = nullptr, now.vehiclePlateSet = nullptr;
    if (old(Feature::MapMarkers)) now.mapMarkerAdd = nullptr, now.mapMarkerAddForEntity = nullptr, now.mapMarkerMove = nullptr, now.mapMarkerRemove = nullptr;
    if (old(Feature::MapMarkerLooks)) now.mapMarkerSprite = nullptr, now.mapMarkerColour = nullptr, now.mapMarkerScale = nullptr;
    if (old(Feature::Bodies)) now.pedBody = nullptr, now.pedBodySet = nullptr;
    if (old(Feature::BoneTurn)) now.pedBoneRotationSet = nullptr, now.pedBoneRotationClear = nullptr;
    if (old(Feature::BoneMove)) now.pedBoneTransformSet = nullptr, now.pedBoneTransformClear = nullptr;
    if (old(Feature::Objectives)) now.hudObjective = nullptr, now.hudObjectiveClear = nullptr, now.hudObjectiveGet = nullptr;
    if (old(Feature::Hints)) now.hudHint = nullptr, now.hudHintClear = nullptr;
    if (old(Feature::Subtitles)) now.hudSubtitle = nullptr, now.hudSubtitleClear = nullptr;
    if (old(Feature::Notices)) now.hudNotice = nullptr, now.hudNoticeClear = nullptr;
    if (old(Feature::Prompts)) now.hudPromptFor = nullptr, now.hudPromptShown = nullptr, now.hudPromptPressed = nullptr, now.hudPromptDelete = nullptr;
    if (old(Feature::GameValues)) now.gameFieldGet = nullptr, now.gameFieldSet = nullptr;
    if (old(Feature::Ammo)) now.pedAmmo = nullptr, now.pedAmmoSet = nullptr;
    if (old(Feature::WeaponStats)) now.weaponStatGet = nullptr, now.weaponStatSet = nullptr, now.weaponStatClear = nullptr;
    if (old(Feature::WheelItems)) now.wheelItemAdd = nullptr, now.wheelItemRemove = nullptr, now.wheelItemHas = nullptr;
    if (old(Feature::Screenshots)) now.captureScreen = nullptr, now.captureScreenState = nullptr;
    if (old(Feature::PedsDressed)) now.pedsDressed = nullptr;
    if (old(Feature::PhoneChoices)) now.phoneFocusedApp = nullptr;
    if (old(Feature::Alerts)) now.alertOpen = nullptr, now.alertPoll = nullptr, now.alertState = nullptr, now.alertClose = nullptr;
    return now;
}
bool viseBridge() { return g.vise; }
State state(Feature f) { return g_say.count(f) ? g_say[f] : g_oldViceHook || (f == Feature::SpawnCounts && !g.counts) ? State::OldViceHook : State::Ready; }
bool sure(Feature f) { return f != Feature::Alerts && !g_unsure.count(f); }  // as on 0.31.0
std::string why(Feature f) { return g_say.count(f) ? (g_say[f] == State::NotThisGame ? "not this game " : "old ViceHook ") + std::to_string(int(f)) : g_oldViceHook ? "Needs a newer ViceHook" : ""; }
}  // namespace vhx

// ============================================================================================
//  The rest of Kerosene, as little as addons.cpp needs of it
// ============================================================================================
std::string vfmt(const char* f, va_list a) { char b[8192]; vsnprintf(b, sizeof b, f, a); return b; }
std::wstring g_dir;  // stands in for <mods>\Kerosene\.
namespace util {
std::string fmt(const char* f, ...) { va_list a; va_start(a, f); std::string s = vfmt(f, a); va_end(a); return s; }
void log(const char* f, ...) { va_list a; va_start(a, f); g_logs.push_back(vfmt(f, a)); va_end(a); }
void notify(const char* f, ...) { va_list a; va_start(a, f); g_logs.push_back("notice: " + vfmt(f, a)); va_end(a); }
void toast(const char*, ...) {}
double now() { return g_time; }
uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) h += uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s), h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}
uint64_t modelKey(const std::string& name) { return joaat(name.c_str()); }
std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out(1);
    for (char c : s) if (c == sep) out.emplace_back(); else out.back() += c;
    return out;
}
size_t utf8Len(const std::string& s) { return size_t(std::count_if(s.begin(), s.end(), [](char c) { return (c & 0xC0) != 0x80; })); }
std::string utf8Prefix(const std::string& s, size_t chars) { return textfmt::utf8Prefix(s, chars); }
std::string upper(std::string s) { for (char& c : s) c = char(toupper(c)); return s; }
std::string lower(std::string s) { for (char& c : s) c = char(tolower(c)); return s; }
std::wstring toWide(const std::string& s) {
    std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0)), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), int(w.size()));
    return w;
}
std::string toUtf8(const std::wstring& w) {
    std::string s(size_t(WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr);
    return s;
}
bool fileExists(const std::wstring& p) { std::error_code ec; return std::filesystem::is_regular_file(p, ec); }
std::wstring dataDir() { return g_dir; }
std::wstring moduleDir() { return g_dir; }
std::string g_lentFile;  // lent_weapons.txt
bool isLentFile(const std::wstring& p) { return p.find(L"lent_weapons.txt") != std::wstring::npos; }
bool writeFile(const std::wstring& p, const std::string& text) { if (isLentFile(p)) g_lentFile = text; return true; }
std::vector<std::string> readLines(const std::wstring& p) {
    std::vector<std::string> all;
    std::istringstream in(isLentFile(p) ? g_lentFile : "");
    for (std::string s; std::getline(in, s);) all.push_back(s);
    return all;
}
bool onPluginUnload(void (*handler)()) { return g_unloadHandler = g_unloadHandler ? g_unloadHandler : handler, true; }  // the undo's comes first
bool Ini::load(const std::wstring&) { return false; }
bool Ini::save(const std::wstring&, const char*) const { return true; }
std::string Ini::get(const std::string& k, const std::string& def) const { for (const auto& e : kv) if (e.first == k) return e.second; return def; }
int Ini::geti(const std::string& k, int def) const { const std::string v = get(k); return v.empty() ? def : atoi(v.c_str()); }
void Ini::set(const std::string& k, const std::string& v) { for (auto& e : kv) if (e.first == k) { e.second = v; return; } kv.emplace_back(k, v); }
void Ini::seti(const std::string& k, int v) { set(k, std::to_string(v)); }
}  // namespace util
std::string g_reason;  // every sentence is this one, when it is set
namespace i18n {
std::map<std::string, std::string> g_words;  // another language
std::string tr(std::string_view s) { const auto it = g_words.find(std::string(s)); return !g_reason.empty() ? g_reason : it != g_words.end() ? it->second : std::string(s); }
const char* plural(long long n) { return n == 1 ? "" : "s"; }
}  // namespace i18n
namespace game {
Ped me() { Ped p; p.a = 1, p.b = 0xBED; return p; }
Vehicle vehicle() { return g.inCar ? car(0) : Vehicle{}; }
bool driverSeat() { return g.inCar; }
bool exists(const Entity& e) { ++g.looks; return isMe(e) || carOf(e) || isMade(e); }
bool isPed(const Entity& e) { return isMe(e) || (isMade(e) && g.made[e.a] == KEROSENE_ENTITY_PED); }
Vector3 vec(float x, float y, float z) { Vector3 v; v.x = x, v.y = y, v.z = z; return v; }
Vector3 coords(const Entity& e) { return isMe(e) ? vec(10, 20, 3) : e.a == 1 ? vec(18, 20, 3) : vec(12, 20, 3); }  // the second is nearer
float heading(const Entity&) { return 0; }
float dist(Vector3 a, Vector3 b) { return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }
std::vector<Vehicle> nearbyVehicles(float, int) {
    std::vector<Vehicle> v;
    for (int i = g.inCar ? 1 : 0; i < 2; ++i) if (g.car[i].there) v.push_back(car(i));
    return v;
}
uint64_t modelOf(const Entity&) { return 0; }
bool modelIsPed(uint64_t key) { return key == util::joaat("somebody"); }
bool modelIsVehicle(uint64_t key) { return key == util::joaat("buffalo"); }
bool modelValid(uint64_t) { return false; }
bool loadModel(uint64_t, int) { return true; }
void releaseModel(uint64_t) {}
bool make(int kind, Entity* out) {
    ++g.creates;
    if (const auto then = std::move(g.whileMaking)) g.whileMaking = nullptr, then();
    if (g.refuses || g.timesOut) return false;
    static uint64_t next = 0;  // never the same again, as the game's
    out->a = ++next, out->b = 0x3ADE;
    g.made[out->a] = kind;
    if (kind == KEROSENE_ENTITY_VEHICLE) g.madeCar[out->a].plate = kNoText, g.madeCar[out->a].made = g_time;
    if (g.announces) addons::entitySpawned(kind, 1, *out);
    return true;
}
bool createVehicle(uint64_t, Vector3, float, Vehicle* out) { return make(KEROSENE_ENTITY_VEHICLE, out); }
bool createPed(uint64_t, Vector3, float, Ped* out) { return make(KEROSENE_ENTITY_PED, out); }
bool createObject(uint64_t, Vector3, Object*, bool) { return false; }
bool deleteEntity(Entity& e) {
    if (g.keeps > 0) return --g.keeps, false;
    return e.b == 0x3ADE && g.made.erase(e.a) != 0;
}
bool nativeOk(uint64_t id) { return id != 0x333B03B7D4BE2E66ull || g.statusNative; }
bool worldToScreen(Vector3, float* x, float* y) { return *x = *y = 0.5f, true; }
}  // namespace game
namespace vspawn { bool lastTimedOut() { return g.timesOut; } }
namespace jobs {
bool post(const char*, std::function<void()> fn) { g_jobs.push_back(std::move(fn)); return true; }
size_t queued() { return g_jobs.size(); }
}  // namespace jobs
namespace models {
void load() {}
std::vector<Model>& list(Kind) { static std::vector<Model> none; return none; }
const Model* find(Kind, uint64_t) { return nullptr; }
}  // namespace models
namespace locations { void load() {} }
namespace npc { void reloadScenarios() {} }
namespace instance { void rescan() {} }
namespace settingsm { void save() {} }
namespace vpreview { std::wstring gameFolder() { return g_dir + L"game\\"; } }
namespace workshop {
bool g_on = false;
bool active() { return g_on; }
std::string itemForFile(const std::string&) { return ""; }
bool addonInfo(const std::string&, AddonInfo*) { return false; }
bool lists(const std::string&, std::string*, std::string*) { return false; }
bool openItem(const std::string&) { return g_on; }
void openMain() {}
}  // namespace workshop
// Nothing here is on the screen: hud.cpp's drawing is counted, and a picture is any file that is there.
int g_drawn = 0, g_nextTexture = 0;
extern "C" {
void drawRect(float x, float y, float w, float h, uint32_t c) { ++g_drawn, phoneItemAdd('R', x, y, w, h, c); }
void drawText(const char* t, float x, float y, float size, uint32_t c, int) { ++g_drawn, phoneItemAdd('T', x, y, 0, size, c, t); }
void drawImage(int, float x, float y, float w, float h, float) { ++g_drawn, phoneItemAdd('I', x, y, w, h, 0); }
int createTexture(const char* path) { return util::fileExists(util::toWide(path)) ? g_nextTexture++ : -1; }
void blockGameInput(uint32_t) {}
}
namespace util { int padFamily() { return 0; } }
namespace pads {
bool enabled() { return false; }
void block(uint32_t what) { g_ph.padKept = g_ph.padKept || (what & VH_BLOCK_PAD_NAV); }
bool blockKey(int vk) { return g_ph.kept && g_ph.keysKept.insert(vk).first != g_ph.keysKept.end(); }
bool layerButtons(uint32_t* out) { return *out = uint32_t(g_ph.layerPad), g_ph.layerPad != 0; }
void keepCameraPad(bool) {}
bool cameraPadKept() { return g_ph.kept; }
}  // namespace pads
namespace spooner { bool active() { return false; } }
namespace noclip { bool ownsKey(int) { return false; } }
namespace settingsm { bool hotkeyUses(int, std::string*) { return false; } bool hotkeyUsesPad(int, std::string*) { return false; } }
namespace keybinds { bool keyUsed(int, int, std::string*) { return false; } bool padUsed(int, std::string*) { return false; } }
namespace gamefont {
bool ready() { return false; }
bool can(const std::string&) { return false; }
float width(const std::string&, float) { return 0; }
void draw(const std::string&, float, float, float, float, uint32_t, float, float) {}
}  // namespace gamefont

// The menu: rows are kept, and pressed by their label.
namespace ui {
Settings settings;
std::deque<Menu> g_pages;
int create(const char* title, const char*) { g_pages.emplace_back(); g_pages.back().title = title; return int(g_pages.size()) - 1; }
Menu& get(int id) { return g_pages[size_t(id)]; }
bool g_open = true;
bool isOpen() { return g_open; }
void close() { g_open = false; }
int g_current = -1, g_refreshed = 0, g_selected = 0;
int currentMenu() { return g_current; }
int selected() { return g_selected; }
void select(int i) { g_selected = i; }
void refresh() { ++g_refreshed; }
int reloadThemes() { return 0; }
int captureState() { return 0; }
// Keys, the pad and typing: nobody touches them here.
std::string keyName(int vk) { return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') ? std::string(1, char(vk)) : vk >= VK_F1 && vk <= VK_F12 ? util::fmt("F%d", vk - VK_F1 + 1) : ""; }
std::string bindKeyName(int vk) { return vk == VK_SPACE ? "Space" : keyName(vk); }
int bindKeyFromName(const std::string& n) { for (int vk = 1; vk < 256; ++vk) if (!n.empty() && util::lower(bindKeyName(vk)) == util::lower(n)) return vk; return 0; }
std::string modsName(int m) { return std::string(m & kModCtrl ? "Ctrl+" : "") + (m & kModAlt ? "Alt+" : "") + (m & kModShift ? "Shift+" : ""); }
std::string padButtonName(int bit) { return bit == 0x1000 ? "A" : bit == 0x2000 ? "B" : bit == 0x4000 ? "X" : bit == 0x100 ? "LB" : bit == 0x200 ? "RB" : "Other"; }
std::string padComboName(int c, bool forIni) {
    std::string out;
    for (int bit = 1; bit < 0x10000; bit <<= 1) if (c & bit) out += (out.empty() ? "" : forIni ? "+" : " + ") + padButtonName(bit);
    return out;
}
int padComboFromName(const std::string&) { return 0; }
bool padCombosClash(int a, int b) { return a && a == b; }
bool padComboHeld(int) { return false; }
bool padComboPressed(int) { return false; }
int padBitsNow() { return g_ph.pad; }
int padBitsPrev() { return 0; }
bool padReading(util::Pad*) { return false; }
bool usingPad() { return false; }
bool g_held = false;  // W and Ctrl
bool keyDown(int vk) { return (g_held && vk == 'W') || g_ph.keys.count(vk); }
bool keyPressed(int) { return false; }
int keyMods(int) { return 0; }
int modsNow() { return g_held ? kModCtrl : 0; }

int capturedMods() { return 0; }
bool reservedKey(int, std::string*) { return false; }
bool capturingKey() { return false; }
void captureAnyKey(std::function<void(int)>) {}
std::string captureText() { return {}; }
bool askLoneButton(int) { return false; }
bool pickingRow() { return false; }
bool textInputActive() { return g_ph.typing; }
void collectTyped(bool) {}
std::string takeTyped() { return ""; }
float PX(float px) { return px / 1920; }
float PY(float px) { return px / 1080; }
void noteDrew() {}
uint32_t accent() { return 0xFF4080FF; }
float textEm(const std::string& s) { return 0.5f * float(s.size()); }
void textInput(const std::string&, const std::string&, std::function<void(const std::string&)>) {}
static Item& row(Menu& m, Type t, std::string& label, std::function<void()> fn = {}) {
    m.items.emplace_back();
    Item& i = m.items.back();
    i.type = t, i.label = label, i.fn = std::move(fn);
    return i;
}
Menu& Menu::action(std::string l, std::string, std::function<void()> f) { row(*this, Type::Action, l, f); return *this; }
Menu& Menu::toggle(std::string l, bool* v, std::string, std::function<void()> f) { row(*this, Type::Toggle, l, f).b = v; return *this; }
Menu& Menu::integer(std::string l, int* v, int, int, int, const char*, std::string, std::function<void()> f) { row(*this, Type::Int, l, f).i = v; return *this; }
Menu& Menu::real(std::string l, float* v, float mn, float mx, float, const char*, std::string, std::function<void()> f) {
    Item& i = row(*this, Type::Float, l, f);
    i.f = v, i.fmin = mn, i.fmax = mx;
    return *this;
}
Menu& Menu::list(std::string l, int* v, std::vector<std::string>, std::string, std::function<void()> f) { row(*this, Type::List, l, f).i = v; return *this; }
Menu& Menu::link(std::string l, int to, std::string, std::function<void()> f) { row(*this, Type::Link, l, f).target = to; return *this; }
Menu& Menu::info(std::string l, std::string d, std::function<std::string()> v) { Item& i = row(*this, Type::Info, l); i.value = std::move(v), i.desc = std::move(d); return *this; }
Menu& Menu::val(std::function<std::string()> v) { items.back().value = std::move(v); return *this; }
Menu& Menu::right(std::function<void()>, std::string) { return *this; }
Menu& Menu::exp() { return *this; }
Menu& Menu::na() { return *this; }
Menu& Menu::noSave() { return *this; }
Menu& Menu::noWrap() { return *this; }
Menu& Menu::markNew(const char*) { return *this; }
}  // namespace ui

// ============================================================================================
//  Helpers
// ============================================================================================
int g_pass = 0, g_fail = 0;
std::string g_case;
bool check(bool ok, const std::string& what, const std::string& detail = "") {
    ok ? ++g_pass : ++g_fail;
    if (!ok) printf("FAIL  %s: %s%s%s\n", g_case.c_str(), what.c_str(), detail.empty() ? "" : "\n      ", detail.c_str());
    return ok;
}
bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
int logged(const std::string& part) { int n = 0; for (const std::string& l : g_logs) n += has(l, part); return n; }

// The row, on the newest page of that name (a restarted addon makes its pages again).
ui::Item* rowOf(const std::string& page, const std::string& label) {
    for (size_t i = ui::g_pages.size(); i-- > 0;) {
        ui::Menu& m = ui::g_pages[i];
        if (m.title != page) continue;
        m.items.clear();
        if (m.rebuild) m.rebuild(m);
        for (ui::Item& it : m.items) if (it.label == label) return &it;
        return nullptr;
    }
    return nullptr;
}
bool press(const std::string& page, const std::string& label) {
    const ui::Item* it = rowOf(page, label);
    if (!check(it != nullptr, "the row " + label + " is on " + page)) return false;
    if (it->b) *it->b = !*it->b;
    const auto fn = it->fn;
    if (fn) fn();
    return true;
}
std::string text(const std::string& page, const std::string& label) {
    const ui::Item* it = rowOf(page, label);
    return it && it->value ? it->value() : "(no such row)";
}
const char* const kUndoPage = "API Test: Undo Test";
const char* const kSettings = "Addon Settings";
std::string answer() { return text(kUndoPage, "Is the Game Back?"); }

void runJobs() {
    std::deque<std::function<void()>> now;
    now.swap(g_jobs);
    g_jobRuns = true;
    for (auto& j : now) j();
    g_jobRuns = false;
}
void frame() {
    if (g.coming && --g.lag <= 0) g.mod = g.coming, g.coming = 0;
    g.varsShown = g.vars;
    g_time += 0.02;
    g_ph.padKept = false, g_ph.keysKept.clear();
    messagesFrame();
    bodiesFrame();
    for (Car& c : g.car) holdGrip(c);
    for (auto& m : g.madeCar) holdGrip(m.second);
    for (auto& m : g.markers) if (m.second.on.valid() && !game::exists(m.second.on)) m.second.on = Entity{};  // ViceHook leaves it there
    undo::tick(g_time);  // main.cpp's order
    input::tick(g_time);
    addons::tick(g_time, 0.02f);
    hud::draw(g_time);
    runJobs();
}
void frames(int n) { while (n-- > 0) frame(); }
constexpr int kTwoSeconds = 110;
constexpr int kAnswer = 5 * kTwoSeconds;  // until Is the Game Back? has its answer, also after a wait

std::string gameNow() {  // two that read the same are the same game
    std::string s;
    const auto one = [&s](const Car& c) {
        s += util::fmt("car %d %g kg, grip %g %g %g %g%s,", c.there, c.mass, c.grip[0], c.grip[1], c.grip[2], c.grip[3], c.siren ? ", siren" : "");
        s += util::fmt("%s%s", c.ownSiren ? " own siren," : "", c.listed ? " traffic stops," : "");
        for (const auto& f : c.rest) s += util::fmt(" %g", f.second);
        s += ". ";
    };
    for (const Car& c : g.car) one(c), s += c.plate + ". ";
    for (const auto& m : g.made) {  // a spawned one stays, and so does its plate: only what's changed on it
        const Car& c = g.madeCar[m.first];
        if (c.siren || c.mass != c.massStock || c.grip[0] != c.gripStock[0] || c.rest != kStock) s += util::fmt("made %d: ", int(m.first)), one(c);
    }
    for (const auto& m : g.markers) s += util::fmt("marker %08X at %g %g %g, icon %08X, color %08X, size %g, on %d. ", m.second.style, m.second.x, m.second.y, m.second.z, m.second.icon, m.second.color, m.second.size, int(m.second.on.a));
    for (const auto& b : g.turned) s += util::fmt("turned %X %g. ", b.first, b.second[2]);
    for (const auto& b : g.moved) s += util::fmt("moved %X %g. ", b.first, b.second[3]);
    s += bodiesNow();
    for (const auto& v : g.vars) s += util::fmt("var %08X %g. ", v.first, v.second);
    for (const auto& r : g.stations) s += "station " + r.second.name + ". ";
    for (const auto& t : g.tiles) s += util::fmt("tile %08X. ", t.first);
    for (const auto& l : g.labels) s += util::fmt("label %08X %s. ", l.first, l.second.c_str());
    s += util::fmt("radio %08X, %d sounds, preset %08X at %g", fNow(), int(g.sounds.size()), g.coming ? g.coming : g.mod, g.strength);
    s += phoneNow();
    return s + valuesNow() + gunsNow() + (messagesNow().empty() ? "" : ". " + messagesNow());
}

addons::Module moduleOf(KeroseneAddonInfoFn info, KeroseneAddonInitFn init, KeroseneAddonShutdownFn stop, const char* file, const char (*reqs)[KEROSENE_MAX_REQUIRE]) {
    addons::Module m{info, init, stop, reinterpret_cast<uint64_t>(GetModuleHandleW(nullptr)), file};
    m.reqs = reqs;
    return m;
}
bool loadMain() { return addons::load(moduleOf(M::at_info, M::at_init, M::at_shutdown, "APITest.asi", M::at_requires)); }
bool loadPartner() { return addons::load(moduleOf(P::at_info, P::at_init, P::at_shutdown, "APITestPartner.asi", P::at_requires)); }

std::string g_start;
// A new game with a new Kerosene in it.
void fresh(const char* name) {
    g_case = name;
    using namespace undo;
    g_list.clear(), g_todo.clear(), g_kept.clear(), g_stations.clear(), g_places.clear(), g_noIcon.clear(), g_grips.clear(), g_sirens.clear(), g_radio = Radio{}, g_sirenNext = 0, g_closed.clear(), std::fill(std::begin(g_look), std::end(g_look), 0.0), g_slot = Slot{}, g_untune = 0, g_down = g_busy = false, g_next = 0;
    undo::g_parts.clear(), undo::g_boneWaits.clear(), undo::g_noBody.clear(), g_bodyGame = BodyGame{};
    undo::g_line = undo::Line{}, g_live.clear(), g_liveAt = 0, g_values = GameValues{}, g_buttons.clear(), std::fill(std::begin(g_saidKind), std::end(g_saidKind), false), ui::g_open = true, addons::g_menuSeen = -1e9;
    for (auto& a : addons::g_addons) hud::removeAll(a.get()), input::removeAll(a.get());
    addons::g_addons.clear(), addons::g_services.clear(), addons::g_pending.clear(), addons::g_cfg = addons::Config{};
    addons::g_spawned.clear(), addons::countAgain(), ui::g_current = -1, ui::g_selected = 0, i18n::g_words.clear(),
        addons::g_shared.rows.clear(), addons::g_details.rows.clear(), addons::g_shared.at = addons::g_details.at = -1e9, g_bones = 1000;
    addons::g_shutting = addons::g_resolveDirty = false, addons::g_namedQueued = 0, addons::g_saidLost = 0;
    ui::g_pages.clear(), g_jobs.clear(), g_logs.clear(), g_oldViceHook = false, g_say.clear(), g_unsure.clear(), g_unloadHandler = nullptr;
    SetEnvironmentVariableA("KEROSENE_RADIO_TUNED", nullptr);
    closet::w = closet::World{}, g_worn.clear(), g_slotOf.clear(), g_packOf.clear(), g_badPieces.clear(), g_ownUntil = g_dressing = 0;
    g_guns = GunGame{}, g_dressedLately.clear(), g_wheel.clear(), g_wheelJob = g_wheelAway = g_tuned = false, g_wheelLead = -2, g_wheelNext = g_lentNext = 0, g_lentGuns.clear(), util::g_lentFile.clear(), g_tunedOwn.clear();
    g = Game{}, g_ph = PhoneGame{}, addons::g_phone = addons::Phone{}, hud::phoneForget();
    for (int i = 0; i < 2; ++i) {
        g.car[i].mass = g.car[i].massStock = 1560.f + 300 * float(i);
        for (int w = 0; w < 4; ++w) g.car[i].grip[w] = g.car[i].gripStock[w] = 1.f + 0.05f * float(w) + 0.2f * float(i);  // each wheel its own
    }
    M::g_before = {}, M::g_compareAt = 0, M::g_compareText = "not done yet", M::g_undoMissing.clear(), M::g_stage = M::IDLE, M::g_crash = false;
    for (M::Took& t : M::g_took) t = M::Took{};
    M::g_cars.clear(), M::g_carsBusy = false, M::g_partnerGot = M::g_carsText = "not done yet";
    M::g_changed.clear(), M::g_sirenOn = M::g_plateBusy = false, M::g_plateCar = {}, M::g_plateAt = 0, M::g_plateLine = "no car made yet";
    for (KeroMarker* m : {&M::g_around[0], &M::g_around[1], &M::g_around[2], &M::g_around[3], &M::g_onCar, &M::g_undoMarkers[0], &M::g_undoMarkers[1], &P::g_undoMarkers[0], &P::g_undoMarkers[1]}) *m = 0;
    M::g_show = {}, M::g_showText = "not run yet", M::g_put = 0, M::g_putRefused.clear(), M::g_leftNote = "nothing put up yet", M::g_leftAt = -1;
    M::g_undoSound = P::g_undoSound = 0, M::g_look = 0, M::g_carReadAt = -1;
    undo::start();
    addons::buildMenu();
}
void both(const char* name) {
    fresh(name);
    g_start = gameNow();
    addons::scanBegin();
    check(loadPartner() && loadMain(), "both addons load");
    addons::scanEnd();
    frames(5);
    check(M::U && P::U && gameNow() == g_start, "they run, have the undo test, and changed nothing yet");
}
void change() {
    press(kUndoPage, "Change One of Everything");
    frames(5);
    check(text(kUndoPage, "Couldn't Change") == "nothing: all of it worked", "one of everything changed", text(kUndoPage, "Couldn't Change"));
    const Car& c = g.car[g.inCar ? 0 : 1];
    check(g.markers.size() == 2 && g.sounds.size() == 1 && fabs(c.mass - 5 * c.massStock) < 1 && c.grip[3] < 0.5f && c.siren &&
          c.rest.at(VH_HANDLING_BRAKE_FORCE) < 0.14f && c.rest.at(VH_HANDLING_STEERING_LOCK) < 0.45f && c.rest.at(VH_HANDLING_GEAR_RATIO(1)) < 1.5f && g.moved.size() == 1 && g.turned.size() == 1 &&
          g.vars.size() == 1 && g.mod == util::joaat("EquipmentNightVision") && g.stations.size() == 1 && g.tuned == util::joaat(M::kStationId), "all of it is in the game", gameNow());
}
void partnerToo() {
    press(kUndoPage, "Partner Changes the Same Things");
    frames(5);
    check(g.markers.size() == 4 && g.sounds.size() == 2 && g.car[0].mass < 1000 && g.car[0].grip[0] > 1.5f && g.car[0].siren && g.car[0].rest[VH_HANDLING_BRAKE_FORCE] > 0.8f && g.vars.begin()->second > 0 &&
          g.mod == util::joaat("w_mod_precip_100_heavyrain") && g.stations.size() == 1 && g.stations.begin()->second.name == "Undo Test Partner FM" && g.tuned, "the partner's values win", gameNow());
}
void isBack(const char* when = "stopped") {
    check(gameNow() == g_start, std::string(when) + ": the game is what it was", "now " + gameNow() + "\n      was " + g_start);
    check(!g.bad && !g.waits && !g_guns.bad, "no call was made that never may be, and nothing waited", util::fmt("%d, %d", g.bad, g_guns.bad));
}
void saysYes() {
    frames(kAnswer);
    check(answer().rfind("yes, 9 of 9 back", 0) == 0, "the page says the game is back", answer());
    isBack("later");
}

// ============================================================================================
//  Every way to stop
// ============================================================================================
void testSwitchedOff() {
    both("switched off");
    change();
    check(has(text(kUndoPage, "What Is On Now"), "2 markers, 1 sound, handling on 1 car"), "the page says what's on", text(kUndoPage, "What Is On Now"));
    check(has(addons::diagnosticSummary(), "changes now: 2 markers, 1 sound"), "and so does the diagnostic log");
    g_logs.clear();
    press(kSettings, "API Test");
    isBack();  // at once, not a frame later
    check(logged("addon kerosene.apitest: undone: 2 markers, 1 sound, handling on 1 car") == 1 && logged("siren traffic on 1 car") == 1, "one log line says what was undone");
    check(!has(addons::diagnosticSummary(), "changes now"), "nothing is on any more");
    frames(20);
    press(kSettings, "API Test");
    saysYes();
    check(has(answer(), "it was switched off"), "and after what", answer());
    change();  // a second time, on the new record
    press(kSettings, "API Test");
    isBack("the second time");

    both("switched off, next to a car instead of in one");
    g.inCar = false;
    g_start = gameNow();
    press(kUndoPage, "Change One of Everything");
    frames(5);
    check(g.car[1].mass > 5000 && g.car[0].mass == g.car[0].massStock && !g.tuned, "the nearest car is taken, and no radio", gameNow());
    check(has(text(kUndoPage, "Couldn't Change"), "you're not in the car"), "which it says", text(kUndoPage, "Couldn't Change"));
    press(kSettings, "API Test");
    isBack();

    both("no car anywhere");
    g.inCar = g.car[0].there = g.car[1].there = false;
    frames(25);  // an addon's next notice shows 0.4 s after its last
    press(kUndoPage, "Change One of Everything");
    check(logged("no car nearby") == 1 && !M::g_before.on && g.markers.empty(), "it says so and changes nothing", g_logs.back());
}
void testAllOff() {
    both("all addons off");
    change(), partnerToo();
    press(kSettings, "Addons Enabled");
    isBack();
    frames(20);
    press(kSettings, "Addons Enabled");
    saysYes();
}
void testCrash() {
    for (const int limit : {1, 3, 10}) {
        both("Crash Me");
        addons::g_cfg.faultLimit = limit;
        change();
        press(kUndoPage, "Crash Me");
        frames(limit - 1);
        check(gameNow() != g_start, "not switched off before the limit");
        frame();
        isBack();
        check(logged("faulted in tick") == limit && logged("switched off after") == 1 && addons::contains(addons::g_cfg.off, "kerosene.apitest"), "switched off by its faults, and saved as off");
        frames(20);
        press(kSettings, "API Test");
        saysYes();
        check(has(answer(), "the crash"), "and after what", answer());
    }
}
void crashNow() { volatile int* p = nullptr; *p = 1; }
void KEROSENE_CALL faultingJob(void*) { crashNow(); }
void KEROSENE_CALL changingJob(void*) { M::changeOneOfEverything(M::g_before.p); }
void testJobFault() {
    both("a fault in a job");
    change();
    for (int i = 0; i < 3; ++i) check(M::A->post_job(M::C, "crash", faultingJob, nullptr) == KEROSENE_OK, "the job is taken");
    M::A->post_job(M::C, "late", changingJob, nullptr);  // behind them: it must not run any more
    frame();
    check(logged("faulted in job (access violation)") == 3, "three real faults");
    isBack();
    frames(20);
    press(kSettings, "API Test");
    saysYes();
}
int g_leaveIn = 0;
void KEROSENE_CALL leave(void*) {
    M::A->unregister_addon(M::C);
    const M::UndoTestKey k = {M::UNDOTEST_PICTURE_VALUE, M::joaat(M::kExposure), {0, 0}, nullptr};
    const M::UndoTestValue v = {{1}, 0, nullptr, nullptr};
    KeroMarker id = 5;
    const uint64_t p[2] = {car(0).a, car(0).b};
    g_leaveIn = M::U->set(M::C, &k, &v) == KEROSENE_NOT_ACTIVE && M::A->marker_add(M::C, 1, 2, 3, KEROSENE_MARKER_KIND_PIN, &id) == KEROSENE_NOT_ACTIVE && !id &&
                M::A->vehicle_handling_set(M::C, p, KEROSENE_HANDLING_MASS, 5000) == KEROSENE_NOT_ACTIVE && M::A->vehicle_siren_traffic(M::C, p, 1) == KEROSENE_NOT_ACTIVE;
}
void testUnregister() {
    both("unregister in a callback");
    change();
    M::A->add_action(M::C, M::g_undoPage, "Leave", "", leave, nullptr);
    press(kUndoPage, "Leave");
    check(g_leaveIn != 0, "inside the same callback, after leaving, it can't change anything any more");
    isBack();
    frames(20);
    check(loadMain(), "loaded again");
    saysYes();
}
int g_initHow = 0;
int32_t KEROSENE_CALL badInit(const KeroseneApiV1* api) {
    M::A = api, M::C = api->context;
    M::U = static_cast<const M::UndoTestV1*>(api->get_interface(api->context, "kerosene.undotest"));
    M::UndoBefore b;
    M::readBefore(&b);
    check(M::changeOneOfEverything(b.p).empty() && g.markers.size() == 2 && gameNow() != g_start, "init changed one of everything", gameNow());
    if (g_initHow) crashNow();
    return KEROSENE_ERROR;
}
void testInit() {
    for (g_initHow = 0; g_initHow < 2; ++g_initHow) {
        fresh(g_initHow ? "init changes things, then crashes" : "init changes things, then fails");
        g_start = gameNow();
        check(!addons::load(moduleOf(M::at_info, badInit, nullptr, "APITest.asi", nullptr)), "it's refused");
        isBack();
        frames(20);
        isBack("later");
    }
}
void testShutdown() {
    fresh("its own shutdown changes something");
    g_start = gameNow();
    check(addons::load(moduleOf(M::at_info, M::at_init, [] { M::UndoBefore b; M::readBefore(&b); M::changeOneOfEverything(b.p); }, "APITest.asi", M::at_requires)), "it loads");
    change();
    press(kSettings, "API Test");
    isBack();
}
void testPartner() {
    both("the partner's changes undone on the page");
    change();
    const std::string mine = gameNow();
    press(kUndoPage, "Stop the Partner's Changes");
    check(gameNow() == mine, "the partner has nothing on yet: nothing changes");
    partnerToo();
    check(has(text(kUndoPage, "What Is On Now"), "under the partner's: "), "the page says whose are on top", text(kUndoPage, "What Is On Now"));
    press(kUndoPage, "Stop the Partner's Changes");
    frames(5);
    check(gameNow() == mine, "ours are back", "now " + gameNow() + "\n      was " + mine);
    press(kUndoPage, "Undo It Myself");
    isBack("undone by itself");
    saysYes();

    both("the partner stops first");
    change();
    const std::string before = gameNow();
    partnerToo();
    press(kSettings, "API Test Partner");
    frames(5);
    check(gameNow() == before, "the earlier values are back", "now " + gameNow() + "\n      was " + before);
    press(kSettings, "API Test");
    isBack();
    press(kSettings, "API Test");
    saysYes();

    both("Undo It Myself with the partner's still on");
    change(), partnerToo();
    frames(kTwoSeconds), g_logs.clear();  // one message every 400 ms gets through
    press(kUndoPage, "Undo It Myself");
    check(logged("yours are undone. The partner's are still on") == 1, "the page says whose are still on");
    frames(kTwoSeconds);
    press(kUndoPage, "Partner Changes the Same Things");
    check(logged("the partner's changes are on already") == 1, "and that the partner's are on already");
    press(kUndoPage, "Stop the Partner's Changes");
    isBack();
    saysYes();

    both("the partner stops second");
    change(), partnerToo();
    press(kSettings, "API Test");
    frames(5);
    check(g.car[0].mass < 1000 && g.markers.size() == 2 && g.stations.begin()->second.name == "Undo Test Partner FM", "the partner's stay on", gameNow());
    press(kSettings, "API Test");
    frames(kAnswer);
    check(has(answer(), "waiting: the partner's changes"), "the page waits for them", answer());
    press(kSettings, "API Test Partner");
    isBack();
    saysYes();
}
void testEffectsOff() {
    both("Turn Everything Off");
    change(), partnerToo();
    g_logs.clear();
    addons::effectsOff();
    isBack("at once");
    check(logged("addons: undone: ") == 1, "one log line");
    M::A->post_job(M::C, "late", changingJob, nullptr);  // a job that didn't hear of it yet
    runJobs();
    check(gameNow() != g_start, "a job changed things before the addons were told");
    frame();
    isBack("undone again as they're told");
    saysYes();
    check(has(answer(), "Turn Everything Off") && has(text(kSettings, "    Status"), "Active"), "and both still run", answer());
    change(), partnerToo();  // they may go on
    addons::effectsOff();
    isBack("the second time");
}
// A flood of one kind of event never costs an event of another kind (until 0.15.0 all kinds shared one room of 64).
std::map<uint32_t, int> g_heardOf;
int g_heardNamed = 0;
void testEventRoom() {
    both("a flood of events");
    g_heardOf.clear(), g_heardNamed = 0;
    const uint32_t kinds[] = {KEROSENE_EVENT_ENTITY_SPAWNED, KEROSENE_EVENT_TELEPORTED, KEROSENE_EVENT_EFFECTS_OFF, KEROSENE_EVENT_PLAYER_DIED, KEROSENE_EVENT_SERVICE_ADDED};
    for (uint32_t k : kinds) P::A->subscribe(P::C, k, [](void*, const KeroEventV1* e) { ++g_heardOf[e->type]; }, nullptr);
    P::A->subscribe_named(P::C, "flood.*", [](void*, const KeroEventV1*) { ++g_heardNamed; }, nullptr);
    frames(2), g_heardOf.clear(), g_logs.clear();
    const auto theRest = [] {  // one of each other kind, as the game and Kerosene send them
        KeroPlayerEventV1 died{};
        addons::emit(KEROSENE_EVENT_PLAYER_DIED, &died, sizeof died);
        addons::teleported({1, 2, 3}, false);
        addons::effectsOff();
        check(M::A->publish(M::C, "flood.service", [](void*, const KeroCallV1*) -> int32_t { return KEROSENE_OK; }, nullptr) == KEROSENE_OK, "a service offered");
    };
    const auto allCame = [](const char* what) {
        check(g_heardOf[KEROSENE_EVENT_PLAYER_DIED] == 1 && g_heardOf[KEROSENE_EVENT_TELEPORTED] == 1 && g_heardOf[KEROSENE_EVENT_EFFECTS_OFF] == 1 &&
              g_heardOf[KEROSENE_EVENT_SERVICE_ADDED] == 1, what, util::fmt("died %d, teleported %d, effects off %d, service %d", g_heardOf[KEROSENE_EVENT_PLAYER_DIED],
              g_heardOf[KEROSENE_EVENT_TELEPORTED], g_heardOf[KEROSENE_EVENT_EFFECTS_OFF], g_heardOf[KEROSENE_EVENT_SERVICE_ADDED]));
    };
    int sent = 0;
    while (sent < 5000 && M::A->emit_event(M::C, "flood.now", "{}") == KEROSENE_OK) ++sent;
    check(sent == 256, "256 named events fit, then the sender is told", std::to_string(sent));
    theRest(), frames(2);
    check(g_heardNamed == sent, "every named event that was taken came", std::to_string(g_heardNamed));
    allCame("and none of the others was lost behind them");
    check(!logged("events of type"), "nothing was lost, so nothing in the log");

    M::A->unpublish(M::C, "flood.service"), frames(2), g_heardOf.clear();
    for (uint64_t i = 1; i <= 100; ++i) addons::entitySpawned(0, 1, Entity{i, 1});
    check(M::A->emit_event(M::C, "flood.now", "{}") == KEROSENE_OK, "a named event has its own room too");
    theRest(), frames(2);
    check(g_heardOf[KEROSENE_EVENT_ENTITY_SPAWNED] == 64, "100 spawns in one frame: 64 of them are told", std::to_string(g_heardOf[KEROSENE_EVENT_ENTITY_SPAWNED]));
    allCame("and the other events still came");
    check(g_heardNamed == sent + 1, "the named one as well");
    check(logged("events of type 3 ") == 1, "the log says once that some were lost", std::to_string(logged("events of type")));
    addons::entitySpawned(0, 1, Entity{1, 1}), frames(2);
    check(g_heardOf[KEROSENE_EVENT_ENTITY_SPAWNED] == 65, "the next frame has room again");
}
// As in the game on 2026-12-23: a station added and tuned, out of the car and in again, then API Test switched off.
void testRadioLeft() {
    both("the radio, out of the car and in again");
    change();
    check(g.wish == util::joaat(M::kStationId), "it's on our station");
    frames(kTwoSeconds), g.inCar = false, ++g.list, frames(kTwoSeconds), g.inCar = true, frames(kTwoSeconds);
    g.tunes = 0;
    press(kSettings, "API Test");
    check(g.stations.empty() && g.wish == util::joaat(M::kStationId), "off: the station is gone, and ViceHook left the radio on it");
    frames(2 * kTwoSeconds);
    check(g.wish == kOwnStation && g.tunes == 2, "a moment later it's on the one from before, with one more tune");
    isBack();
}
void testUnload() {
    both("Unload Kerosene");
    change(), partnerToo();
    addons::shutdown();
    isBack();
    g_unloadHandler();
    isBack("and after ViceHook's own unload");

    both("an Insert reload");
    change(), partnerToo();
    g.fiber = false;
    g_unloadHandler();
    for (const auto& s : g.stations) if (g.tuned == s.first) untune();
    g.stations.clear(), g.markers.clear();  // ViceHook drops a plugin's stations and markers itself, and no call for them works there
    isBack();
    changingJob(nullptr);
    isBack("and nothing goes on any more");
}
// A ViceHook call faults in the middle of Change One of Everything: whichever it is, stopping puts it all back.
void testViceHookFaults() {
    int faulted = 0;
    const int before = g_fail;
    for (int n = 1; n < 40; ++n) {
        both("a ViceHook call faults");
        g.faultIn = n;
        press(kUndoPage, "Change One of Everything");
        faulted += !g.faultIn;
        g.faultIn = 0;
        frames(3);
        press(kSettings, "API Test");
        isBack();
        if (g_fail > before) return;
    }
    check(faulted >= 18, "enough of them did", std::to_string(faulted));
}
void testDoor() {
    both("the door");
    check(M::A->get_interface(M::C, "kerosene.undotest") == P::A->get_interface(P::C, "kerosene.undotest"), "both test addons get it");
    addons::Addon* a = addons::byContext(M::C);
    snprintf(a->info.id, sizeof a->info.id, "io.github.someone");
    check(!M::A->get_interface(M::C, "kerosene.undotest"), "another addon doesn't");
}

// ============================================================================================
//  The shared limits
// ============================================================================================
const char* const kLimitsPage = "API Test: Limits Test";
const char* const kShared = "Shared Limits";
void setNumber(const char* row, int v) {
    const ui::Item* it = rowOf("Addon Limits", row);
    if (!check(it && it->i, std::string("the row ") + row)) return;
    *it->i = v;
    const auto fn = it->fn;
    if (fn) fn();
}
std::function<void()> g_inJob;
template <class Addon>  // M or P, by a call of theirs
void inJobOf(const KeroseneApiV1* api, Addon, std::function<void()> fn) {
    g_inJob = std::move(fn);
    api->post_job(api->context, "test", [](void*) { g_inJob(); }, nullptr);
    runJobs();
}
struct Made { int32_t r; uint64_t h[2]; };
Made spawnCar(const KeroseneApiV1* api) {
    Made m = {-99, {7, 7}};
    inJobOf(api, 0, [&] { m.r = api->spawn_vehicle(api->context, util::joaat("buffalo"), 1, 2, 3, 0, m.h); });
    return m;
}
Made spawnPed(const KeroseneApiV1* api) {
    Made m = {-99, {7, 7}};
    inJobOf(api, 0, [&] { m.r = api->spawn_ped(api->context, util::joaat("somebody"), 1, 2, 3, 0, m.h); });
    return m;
}
bool none(const Made& m) { return !m.h[0] && !m.h[1]; }

void testShares() {
    both("too much of each limit");
    g_logs.clear();
    press(kLimitsPage, "Ask for Too Much");
    check(text(kLimitsPage, "Bones") == "good: 32 of 32, one more: KEROSENE_LIMIT", "the bones", text(kLimitsPage, "Bones"));
    check(text(kLimitsPage, "Phone Tiles") == "good: 4 of 4, one more: KEROSENE_LIMIT", "the tiles", text(kLimitsPage, "Phone Tiles"));
    check(text(kLimitsPage, "Text Labels") == "good: 64 of 64, one more: KEROSENE_LIMIT", "the labels", text(kLimitsPage, "Text Labels"));
    check(g.moved.size() == 32 && g.tiles.size() == 4 && g.labels.size() == 64, "and that's what the game has");
    check(logged("notice: API Test: good: each limit answered KEROSENE_LIMIT") == 1, "it says so");
    check(logged("addon kerosene.apitest: its share of phone tiles is used up (4 of 4; everyone has 4 of 14): KEROSENE_LIMIT. Change it in Settings > Advanced > Addon Settings > Limits") == 1 &&
          logged("its share of moved bones is used up (32 of 32; everyone has 32 of 64)") == 1 && logged("its share of text labels is used up (64 of 64; everyone has 64 of 192)") == 1, "one clear log line each");
    press(kLimitsPage, "Does the Partner Get Some?");
    check(text(kLimitsPage, "The Partner") == "yes: a bone, a phone tile and a text label" && g.tiles.size() == 4, "the partner still gets its own, and gives it back", text(kLimitsPage, "The Partner"));
    check(has(addons::diagnosticSummary(), "shares: moved bones 32 of 32, phone tiles 4 of 4, text labels 64 of 64") && has(addons::diagnosticSummary(), "Shared limits: moved bones 32 of 64, phone tiles 4 of 14"), "the diagnostic log has the numbers");
    g_logs.clear();
    for (int i = 0; i < 20; ++i) press(kLimitsPage, "Ask for Too Much"), frames(200);  // 80 s
    check(!logged("is used up"), "asking on and on: not said again");
    press(kLimitsPage, "Give It All Back");
    isBack("given back");
    press(kLimitsPage, "Ask for Too Much");
    check(logged("its share of phone tiles is used up") == 1, "used up again after some was given back: said again");
    press(kLimitsPage, "Give It All Back"), press(kLimitsPage, "Ask for Too Much");
    check(logged("its share of phone tiles is used up") == 1, "but not twice in a minute");
    press(kSettings, "API Test");
    isBack();
    press(kSettings, "API Test");
    frames(5);
    press(kLimitsPage, "Ask for Too Much");
    check(has(text(kLimitsPage, "Bones"), "good: "), "switched on again: it gets its share");
    addons::effectsOff();
    isBack("Turn Everything Off");

    both("few bones");
    g_bones = 20;
    press(kLimitsPage, "Ask for Too Much");
    check(has(text(kLimitsPage, "Bones"), "skipped: only 20 bones known here, and the share is 32"), "a body with few bones: skipped, not failed", text(kLimitsPage, "Bones"));
    setNumber("Bones Per Addon", 10);
    press(kLimitsPage, "Give It All Back"), press(kLimitsPage, "Ask for Too Much");
    check(has(text(kLimitsPage, "Bones"), "good: 10 of 10"), "a smaller share counts at once", text(kLimitsPage, "Bones"));

    both("everyone's are used up");
    setNumber("Phone Tiles Per Addon", 14);
    g_logs.clear();
    press(kLimitsPage, "Ask for Too Much"), press(kLimitsPage, "Does the Partner Get Some?");
    check(g.tiles.size() == 14 && has(text(kLimitsPage, "The Partner"), "NO: bone, tile, label answered 0,7,0"), "one with a share of all 14 leaves none", text(kLimitsPage, "The Partner"));
    check(logged("addon kerosene.apitest.partner: no phone tiles left for addons (14 of 14 are used; this addon has 0 of its 14; the most: kerosene.apitest, 14): KEROSENE_LIMIT. See Settings > Advanced > Addon Settings > Shared Limits") == 1, "the log says who has them");
}

void testSpawns() {
    both("cars, on the page");
    press(kLimitsPage, "Spawn Cars Until Refused");
    runJobs();
    check(!g.creates && has(text(kLimitsPage, "Cars"), "set Vehicles Per Addon to 3 first (it's 49)"), "with the usual share it spawns nothing", text(kLimitsPage, "Cars"));
    setNumber("Vehicles Per Addon", 3);
    g_logs.clear();
    press(kLimitsPage, "Spawn Cars Until Refused");
    runJobs();
    check(has(text(kLimitsPage, "Cars"), "good: 3 of 3, one more: KEROSENE_LIMIT"), "three, then no", text(kLimitsPage, "Cars"));
    check(g.creates == 3 && !g.waits, "the game wasn't asked for the fourth");
    check(logged("addon kerosene.apitest: its share of vehicles is used up (3 of 3; everyone has 3 of 98): KEROSENE_LIMIT") == 1, "one log line");
    check(spawnPed(M::A).r == KEROSENE_OK && spawnCar(P::A).r == KEROSENE_OK, "a ped is another limit, and the partner gets its car");
    Made m = spawnCar(M::A);
    check(m.r == KEROSENE_LIMIT && none(m), "refused: the handle is zero");
    press(kLimitsPage, "Give It All Back");
    check(g.made.size() == 2 && spawnCar(M::A).r == KEROSENE_OK, "given back: there's room again");
    g.made.clear();  // despawned by the game, or deleted by the player
    for (int i = 0; i < 3; ++i) m = spawnCar(M::A);
    check(m.r == KEROSENE_OK && spawnCar(M::A).r == KEROSENE_LIMIT, "cars that are gone don't count");

    both("everyone's cars");
    g.own[VH_WORLD_VEHICLES] = 87;
    check(spawnCar(M::A).r == KEROSENE_OK, "the 88th");
    const int creates = g.creates;
    m = spawnCar(P::A);
    check(m.r == KEROSENE_LIMIT && none(m) && g.creates == creates && !g.waits, "the last ten are Kerosene's: refused at once");
    check(logged("addon kerosene.apitest.partner: no vehicles left for addons (88 of 98 are used; this addon has 0 of its 49; the most: kerosene.apitest, 1)") == 1, "and logged");
    g.worldCounts = 0;
    for (int i = 0; i < 100; ++i) spawnCar(P::A);
    check(g.worldCounts <= 2, "a hundred refused at once: the world is counted once, not a hundred times", std::to_string(g.worldCounts));
    g.own[VH_WORLD_PEDS] = 110, frames(20);
    check(spawnPed(P::A).r == KEROSENE_LIMIT, "peds: 110");
    g.counts = false, frames(20);
    check(spawnCar(P::A).r == KEROSENE_OK && spawnPed(P::A).r == KEROSENE_OK, "a ViceHook that can't count them: only the addons' own count");
    setNumber("Vehicles Per Addon", 88), setNumber("Max Spawned Entities", 512);
    while (g.made.size() < 100 && (m = spawnCar(M::A)).r == KEROSENE_OK) {}
    check(m.r == KEROSENE_LIMIT && addons::spawnsOf(nullptr, KEROSENE_ENTITY_VEHICLE) == 88, "88 of them");

    both("a car the game lets go of late");
    Made late = spawnCar(M::A), other = spawnCar(M::A);
    g.keeps = 3;
    check(M::A->delete_spawned(M::C, late.h) == KEROSENE_ERROR && g.made.size() == 2, "kept at first");
    frames(kTwoSeconds);
    check(g.made.size() == 1 && logged("addon kerosene.apitest: a vehicle deleted on try 4") == 1 && M::shareNow(M::UNDOTEST_SHARE_VEHICLES).mine == 1, "deleted by itself soon after, and only that one");
    g.keeps = 1000;
    check(M::A->delete_spawned(M::C, other.h) == KEROSENE_ERROR, "one the game keeps for good");
    frames(3 * kTwoSeconds);
    const int left = g.keeps;
    check(left > 900 && g.made.size() == 1 && M::shareNow(M::UNDOTEST_SHARE_VEHICLES).mine == 1, "given up on after 2 s, and still counted", std::to_string(left));
    frames(kTwoSeconds);
    check(g.keeps == left, "and left alone");
    g.keeps = 0;
    check(M::A->delete_spawned(M::C, other.h) == KEROSENE_OK && g.made.empty(), "asked again: gone");
    g.worldCounts = 0;
    for (int i = 0; i < 200; ++i) M::limitsHeld(), frames(1);
    check(!g.worldCounts, "the Limits Test page doesn't count the world", std::to_string(g.worldCounts));

    both("cars the player deleted, in the diagnostic log");
    spawnCar(M::A), spawnCar(M::A);
    check(has(addons::diagnosticSummary(), "shares: vehicles 2 of 49"), "two");
    g.made.clear(), frames(20);
    check(has(addons::diagnosticSummary(), "vehicles 0 of 98") && !has(addons::diagnosticSummary(), "shares:"), "gone: none", addons::diagnosticSummary());

    both("Max Spawned Entities");
    setNumber("Max Spawned Entities", 2);
    check(spawnCar(M::A).r == KEROSENE_OK && spawnPed(M::A).r == KEROSENE_OK && spawnPed(M::A).r == KEROSENE_LIMIT && spawnCar(M::A).r == KEROSENE_LIMIT, "counts them all together");
    check(logged("the limit for spawned entities is reached") == 1, "with its own log line");

    both("the game doesn't make it");
    g.refuses = true;
    check(spawnCar(M::A).r == KEROSENE_ERROR && g.creates == 2, "refused: asked for once more");
    g.refuses = false, g.timesOut = true, g.creates = g.waits = 0;
    check(spawnCar(M::A).r == KEROSENE_ERROR && g.creates == 1 && !g.waits, "not made in 12 s: it may still come, so not asked for again");

    both("switched off and on while a spawn waits");
    setNumber("Vehicles Per Addon", 2);
    g.whileMaking = [] { press(kSettings, "API Test"), press(kSettings, "API Test"), addons::resolve(); };
    const KeroseneApiV1* old = M::A;
    m = Made{-99, {}};
    inJobOf(old, 0, [&] { m.r = old->spawn_vehicle(old->context, util::joaat("buffalo"), 1, 2, 3, 0, m.h); });
    check(M::A != old && g.made.size() == 1, "it runs anew, and the car is there");
    check(spawnCar(M::A).r == KEROSENE_OK && spawnCar(M::A).r == KEROSENE_LIMIT, "the car counts");
    check(M::A->delete_spawned(M::C, m.h) == KEROSENE_OK && g.made.size() == 1 && P::A->delete_spawned(P::C, m.h) == KEROSENE_BAD_HANDLE, "and it can delete it");

    both("its DLL loaded again");
    setNumber("Vehicles Per Addon", 1);
    m = spawnCar(M::A);
    addons::retire(*addons::byContext(M::C), addons::State::Gone);
    frames(5);
    check(loadMain(), "loaded again");
    frames(5);
    check(spawnCar(M::A).r == KEROSENE_LIMIT && P::A->delete_spawned(P::C, m.h) == KEROSENE_BAD_HANDLE && M::A->delete_spawned(M::C, m.h) == KEROSENE_OK && spawnCar(M::A).r == KEROSENE_OK, "its car is still its own");

    both("a loading screen");
    setNumber("Vehicles Per Addon", 1);
    m = spawnCar(M::A);
    g.loading = true;
    check(spawnCar(M::A).r == KEROSENE_LIMIT, "nothing is there for a moment: not taken for gone");
    g.loading = false;
    check(M::A->delete_spawned(M::C, m.h) == KEROSENE_OK, "it's still the addon's");
}

std::string pageText(const char* page) {
    std::string s;
    rowOf(page, "");
    for (ui::Menu& m : ui::g_pages) if (m.title == page) for (const ui::Item& i : m.items) s += i.label + "=" + (i.value ? i.value() : "") + "|";
    return s;
}
void testSharedPage() {
    both("the Shared Limits page");
    check(pageText(kShared) == "Moved Bones=0 of 64|Phone Tiles=0 of 14|Text Labels=0 of 192|Map Markers=0 of 128|Changed Cars=0 of 32|Sounds=0 of 64|Radio Stations=0 of 16|Picture Values=0 of 192|Marked Things=0 of 512|Changed Bodies=0 of 128|Changed Clothes=0 of 128|Game Values=0 of 128|Weapon Changes=0 of 128|Wheel Weapons=0 of 16|Vehicles=0 of 98|Peds=0 of 120|", "nothing used", pageText(kShared));
    ui::g_current = addons::g_sharedId;
    frames(kTwoSeconds);
    const int refreshed = ui::g_refreshed;
    press(kLimitsPage, "Ask for Too Much");
    g.own[VH_WORLD_VEHICLES] = 5;
    spawnCar(P::A), spawnCar(P::A), spawnCar(M::A);
    check(P::takePlace(1, 0, nullptr) == KEROSENE_OK, "the partner has a tile");
    const uint64_t first[2] = {car(0).a, car(0).b}, second[2] = {car(1).a, car(1).b};
    KeroMarker mark = 0;
    check(P::A->marker_add(P::C, 1, 2, 3, KEROSENE_MARKER_KIND_PIN, &mark) == KEROSENE_OK && P::A->vehicle_siren_traffic(P::C, first, 1) == KEROSENE_OK, "and a marker, and a car");
    check(M::A->vehicle_handling_set(M::C, first, KEROSENE_HANDLING_GRIP, 0.5f) == KEROSENE_OK && M::A->vehicle_handling_set(M::C, second, KEROSENE_HANDLING_GRIP, 0.5f) == KEROSENE_OK &&
          M::A->vehicle_handling_set(M::C, second, KEROSENE_HANDLING_MASS, 900) == KEROSENE_OK, "and we have two cars, one of them the partner's too");
    frames(kTwoSeconds);
    check(ui::g_refreshed == refreshed + 1, "other rows: the page is built again, once", std::to_string(ui::g_refreshed - refreshed));
    const std::string want = "Moved Bones=32 of 64|    API Test=32 of 32, used up|Phone Tiles=5 of 14|    API Test=4 of 4, used up|    API Test Partner=1 of 4|"
                             "Text Labels=64 of 192|    API Test=64 of 64, used up|Map Markers=1 of 128|    API Test Partner=1 of 32|Changed Cars=2 of 32|    API Test=2 of 16|    API Test Partner=1 of 16|"
                             "Sounds=0 of 64|Radio Stations=0 of 16|Picture Values=0 of 192|Marked Things=0 of 512|Changed Bodies=0 of 128|Changed Clothes=0 of 128|Game Values=0 of 128|Weapon Changes=0 of 128|Wheel Weapons=0 of 16|Vehicles=8 of 98|    Everything else=5|    API Test Partner=2 of 49|    API Test=1 of 49|Peds=0 of 120|";
    check(pageText(kShared) == want, "who has what, the most first", pageText(kShared));
    g.looks = 0;
    pageText(kShared);
    check(!g.looks, "drawing it asks the game nothing", std::to_string(g.looks));
    press(kSettings, "API Test");
    frames(kTwoSeconds);
    check(has(pageText(kShared), "    API Test=1 of 49 (off)|") && has(pageText(kShared), "Moved Bones=0 of 64|Phone Tiles=1 of 14|    API Test Partner=1 of 4|") && has(pageText(kShared), "Changed Cars=1 of 32|    API Test Partner=1 of 16|"), "switched off: its car stays, the rest is undone", pageText(kShared));
    ui::g_current = -1;
    g.looks = 0;
    const double at = addons::g_shared.at;
    frames(kTwoSeconds);
    check(addons::g_shared.at == at, "not looked at while the page is closed");
}
// Addon Details. A look at it: "of an addon" is its rows, without the last one and what the test addons draw.
const char* const kDetails = "Addon Details";
std::string details() {
    std::string s = pageText(kDetails), out;
    check(has(s, "Not listed here=|") && s.rfind("Not listed here=|") == s.size() - 17, "the last row says what isn't here", s);
    s.resize(s.size() - std::min<size_t>(s.size(), 17));
    for (size_t i = 0, j; i < s.size(); i = j + 1) {
        j = s.find('|', i);
        if (s.compare(i, 15, "    HUD Widgets") != 0) out += s.substr(i, j + 1 - i);
    }
    return out;
}
std::string helpOf(const std::string& after, const std::string& label) {  // of the row `label` under the addon `after`
    rowOf(kDetails, "");
    for (ui::Menu& m : ui::g_pages) {
        if (m.title != kDetails) continue;
        bool in = false;
        for (const ui::Item& i : m.items) {
            if (i.label.compare(0, 4, "    ") != 0) in = i.label == after;
            if (in && i.label == label) return i.desc;
        }
    }
    return "(no such row)";
}
void testDetailsPage() {
    fresh("Addon Details, no addons");
    check(details() == "No addons loaded=|", "it says there are none", details());

    both("Addon Details");
    for (const char* page : {"Addons", "Addon Settings"}) {
        const ui::Item* it = rowOf(page, kDetails);
        check(it && it->target == addons::g_detailsId, std::string("the link is on ") + page);
    }
    rowOf("Addons", "");
    for (ui::Menu& m : ui::g_pages) if (m.title == "Addons") check(m.items.back().label == kDetails, "last, so no addon moves");
    addons::Addon* a = addons::runningAddon("kerosene.apitest");
    const int huds = hud::count(a);
    check(huds > 0 && has(pageText(kDetails), "API Test=|    HUD Widgets=" + std::to_string(huds) + "|"), "the widgets", pageText(kDetails));
    check(details() == "API Test=|API Test Partner=nothing|" || details() == "API Test=|API Test Partner=|", "nothing changed yet", details());
    const std::string partner = has(details(), "Partner=nothing") ? "API Test Partner=nothing|" : "API Test Partner=|";
    ui::g_current = addons::g_detailsId;
    change();
    frames(kTwoSeconds);
    const std::string all = "API Test=|    Map markers=2|    Sounds in the world=1|    Cars with changed handling=1|    Turned body parts=1|    Reshaped body parts=1|"
                            "    Exposure, light and color=1|    Picture filters=1|    Car radio station=1|    Radio stations=1|    Cars that traffic stops for=1|";
    check(details() == all + partner, "what it changed, in words for the player", details());
    check(helpOf("API Test", "    Map markers") == "Undone when you switch the addon off in Addon Settings.", "how to undo it", helpOf("API Test", "    Map markers"));
    check(helpOf("API Test", "API Test") == util::fmt("API Test %s (kerosene.apitest)", a->info.version), "its version and id", helpOf("API Test", "API Test"));

    // The page is built again only for other rows, and drawing it asks for nothing
    int built = ui::g_refreshed;
    frames(kTwoSeconds);
    check(ui::g_refreshed == built, "the same rows: not built again");
    g.looks = 0;
    pageText(kDetails);
    check(!g.looks, "drawing it asks the game nothing", std::to_string(g.looks));

    int looks = 0;
    for (double at = addons::g_details.at, i = 0; i < 100; ++i) {
        frame();
        looks += addons::g_details.at != at, at = addons::g_details.at;
    }
    check(looks == 2 || looks == 1, "looked at once a second", std::to_string(looks));

    // Covered, and nothing else is new: the help says so at once
    undo::Value rain;
    rain.u = util::joaat("w_mod_precip_100_heavyrain"), rain.f[0] = 1;
    built = ui::g_refreshed;
    check(undo::set(undo::kKerosene, undo::picturePreset(), rain), "Kerosene's own rain");
    frames(kTwoSeconds);
    check(ui::g_refreshed == built + 1 && has(details(), "    Picture filters=1 (1 covered)|") && has(helpOf("API Test", "    Picture filters"), "Covered:"), "Kerosene covers it, and the help says so", details());
    undo::unset(undo::kKerosene, undo::picturePreset());
    frames(kTwoSeconds);
    check(!has(details(), "covered"), "and no more", details());

    // Two on the same things: the one that shows, and the one that's covered. The player stays on their row
    const auto rowAt = [](const std::string& of, const std::string& label) {
        const auto& r = addons::g_details.rows;
        for (size_t i = 0; i < r.size(); ++i) if (r[i].of == of && r[i].label == label) return int(i);
        return -1;
    };
    ui::g_selected = rowAt("kerosene.apitest.partner", "API Test Partner");
    const int was = ui::g_selected;
    partnerToo();
    Made mine = spawnCar(M::A);
    frames(kTwoSeconds);
    check(ui::g_selected == was + 1 && ui::g_selected == rowAt("kerosene.apitest.partner", "API Test Partner"), "still on the same row, which moved down", util::fmt("%d, was %d", ui::g_selected, was));
    check(has(details(), "    Map markers=2|    Sounds in the world=1|    Cars with changed handling=1") && has(details(), "    Picture filters=1 (1 covered)|") && has(details(), "    Radio stations=1 (1 covered)|"), "covered", details());
    check(has(helpOf("API Test", "    Picture filters"), "Settings. Covered: something else changed"), "and the help says what that is", helpOf("API Test", "    Picture filters"));
    const std::string theirs = details().substr(details().find("API Test Partner="));
    check(has(theirs, "    Picture filters=1|") && !has(theirs, "covered"), "the partner's show", theirs);
    check(!has(helpOf("API Test Partner", "    Picture filters"), "Covered"), "so its help doesn't say it");

    // The same label under two addons: the player stays with theirs
    const Made person = spawnPed(P::A);
    frames(kTwoSeconds);
    ui::g_selected = rowAt("kerosene.apitest.partner", "    Peds");
    check(ui::g_selected > 0 && has(details(), "    Peds=1|"), "a ped is a ped", details());
    const Made other = spawnPed(M::A);
    frames(kTwoSeconds);
    check(ui::g_selected == rowAt("kerosene.apitest.partner", "    Peds") && ui::g_selected > rowAt("kerosene.apitest", "    Peds"), "on the partner's peds, not API Test's", std::to_string(ui::g_selected));
    check(P::A->delete_spawned(P::C, person.h) == KEROSENE_OK && M::A->delete_spawned(M::C, other.h) == KEROSENE_OK, "both deleted");
    const auto keep = g.made;
    g.made.clear();  // the player deleted the car
    frames(kTwoSeconds);
    check(!has(details(), "    Vehicles") && !has(details(), "    Peds"), "gone from the world: gone from the page", details());
    g.made = keep, mine = spawnCar(M::A);
    check(mine.r == KEROSENE_OK, "another car");
    addons::g_spawned.push_back({"kerosene.apitest", KEROSENE_ENTITY_OBJECT, addons::g_spawned.back().e});
    frames(kTwoSeconds);
    check(has(details(), "    Vehicles=1|    Objects=1|"), "an object is an object", details());
    addons::g_spawned.pop_back();

    // Another language
    i18n::g_words = {{"Map markers", "Kartenmarkierungen"}};  // (this test's fmt doesn't translate; the real one does)
    frames(kTwoSeconds);
    check(has(details(), "    Kartenmarkierungen=2|") && !has(details(), "Map markers"), "in the player's language", details());
    i18n::g_words.clear();

    // Off, with the page open
    press(kSettings, "API Test");
    frames(kTwoSeconds);
    check(has(details(), "API Test=Off|    Vehicles=1|") && !has(details(), "covered"), "switched off: its car stays, the rest is undone, the partner's isn't covering anything", details());
    check(helpOf("API Test", "    Vehicles") == "Spawned by this addon. They stay when you switch it off.", "and the help says so");
    frames(20);
    press(kSettings, "API Test");
    press(kUndoPage, "Stop the Partner's Changes");
    frames(kTwoSeconds);
    change();
    press(kUndoPage, "Crash Me");
    frames(kTwoSeconds);
    check(has(details(), "API Test=Faulted|    Vehicles=1|" + partner) || has(details(), partner + "API Test=Faulted|    Vehicles=1|"), "crashed: nothing left over but the car", details());

    // Closed
    double at = addons::g_details.at;
    ui::g_open = false;
    frames(kTwoSeconds);
    ui::g_open = true;
    check(addons::g_details.at == at, "not looked at while the menu is closed on it");
    ui::g_current = -1, at = addons::g_details.at;
    frames(kTwoSeconds);
    check(addons::g_details.at == at, "not looked at while the page is closed");

    // Gone (updated, removed) and back: listed once
    both("Addon Details, an addon that's gone");
    spawnCar(M::A);
    addons::Addon* old = addons::runningAddon("kerosene.apitest");
    addons::retire(*old, addons::State::Gone);
    frames(kTwoSeconds);
    check(has(details(), "API Test=Gone|    Vehicles=1|"), "gone, and its car is still there", details());
    check(loadMain(), "loaded again");
    frames(kTwoSeconds);
    const std::string twice = details();
    check(twice.find("API Test=") == twice.rfind("API Test=") && has(twice, "API Test=|    Vehicles=1|"), "listed once", twice);
    addons::g_spawned.clear();
    addons::retire(*addons::runningAddon("kerosene.apitest"), addons::State::Gone);
    frames(kTwoSeconds);
    check(!has(details(), "API Test="), "gone for good, with nothing left: not listed", details());

    both("Addon Details, nothing at all");
    hud::removeAll(addons::runningAddon("kerosene.apitest.partner"));
    check(has(pageText(kDetails), "API Test Partner=nothing|"), "it says nothing", pageText(kDetails));

    both("Addon Details, long names");
    a = addons::runningAddon("kerosene.apitest");
    for (const std::string& name : {std::string(sizeof a->info.name - 1, 'W'), std::string("\xD0\x9C\xD0\xBE\xD0\xB4 \xE6\x89\xA9\xE5\xB1\x95")}) {
        snprintf(a->info.name, sizeof a->info.name, "%s", name.c_str());
        frames(kTwoSeconds);
        check(has(details(), name + "=") && has(helpOf(name, name), name + " "), "whole, in the row and its help", details());
    }
}
void testShareSettings() {
    fresh("the shares in settings.ini");
    util::Ini ini;
    addons::writeSettings(ini);
    check(ini.get("addon_share_bones") == "32" && ini.get("addon_share_tiles") == "4" && ini.get("addon_share_labels") == "64" && ini.get("addon_share_markers") == "32" && ini.get("addon_share_changed_cars") == "16" && ini.get("addon_share_vehicles") == "49" && ini.get("addon_share_peds") == "60", "written");
    ini.set("addon_share_bones", "7"), ini.set("addon_share_tiles", "999"), ini.set("addon_share_labels", "-3"), ini.set("addon_share_markers", "129"), ini.set("addon_share_changed_cars", "0"), ini.set("addon_share_peds", "x");
    addons::readSettings(ini);
    check(addons::g_cfg.share[addons::BONES] == 7 && undo::g_share[0] == 7 && addons::g_cfg.share[addons::TILES] == 14 && addons::g_cfg.share[addons::LABELS] == 8 &&
          addons::g_cfg.share[addons::MARKERS] == 128 && undo::g_share[int(undo::Pool::Markers)] == 128 && addons::g_cfg.share[addons::CHANGED_CARS] == 1 &&
          undo::g_share[int(undo::Pool::ChangedCars)] == 1 && addons::g_cfg.share[addons::PEOPLE] == 1, "read, kept in bounds, and used");
}

// ============================================================================================
//  Cars and map markers (API 1.4)
// ============================================================================================
using Api = KeroseneApiV1;
using Ref = std::array<uint64_t, 2>;
Ref refOf(const Entity& e) { return {e.a, e.b}; }
Ref refOf(const Made& m) { return {m.h[0], m.h[1]}; }
Car& carAt(const Ref& r) { Entity e; e.a = r[0], e.b = r[1]; return *carOf(e); }
// The calls, made by either addon.
int32_t setOn(const Api* a, const Ref& car, int32_t field, float v) { return a->vehicle_handling_set(a->context, car.data(), field, v); }
int32_t resetOn(const Api* a, const Ref& car, int32_t field = KEROSENE_HANDLING_ALL) { return a->vehicle_handling_reset(a->context, car.data(), field); }
int32_t readOn(const Api* a, const Ref& car, int32_t field, float* now, float* own = nullptr) { return a->vehicle_handling_get(a->context, car.data(), field, now, own); }
int32_t sirenOn(const Api* a, const Ref& car, int32_t on) { return a->vehicle_siren_traffic(a->context, car.data(), on); }
int32_t setPlate(const Api* a, const Ref& car, const char* text) { return a->vehicle_plate_set(a->context, car.data(), text); }
int32_t mark(const Api* a, KeroMarker* m, float x = 1, uint32_t kind = KEROSENE_MARKER_KIND_PIN) { return a->marker_add(a->context, x, 2, 3, kind, m); }
int32_t markOn(const Api* a, const Ref& on, KeroMarker* m, uint32_t kind = KEROSENE_MARKER_KIND_DOT) { return a->marker_add_entity(a->context, on.data(), kind, m); }
int32_t moveTo(const Api* a, KeroMarker m, float x) { return a->marker_move(a->context, m, x, 5, 6); }
int32_t look(const Api* a, KeroMarker m, uint32_t icon, uint32_t color, float size) { return a->marker_look(a->context, m, icon, color, size); }
int32_t unmark(const Api* a, KeroMarker m) { return a->marker_remove(a->context, m); }
void clearBoth() { M::U->clear(M::C), P::U->clear(P::C); }
void nobodys(const Api* a, KeroMarker m, const char* what) {  // every call refuses it, and nothing on the map changes
    const std::string was = gameNow();
    const int32_t r[] = {moveTo(a, m, 50), look(a, m, KEROSENE_MARKER_ICON_BANK, KEROSENE_MARKER_COLOR_GOLD, 2), look(a, m, 0, 0, 0), unmark(a, m)};
    int good = 0;
    for (int32_t x : r) good += x == KEROSENE_BAD_HANDLE;
    check(good == 4 && gameNow() == was && !g.bad, std::string(what) + ": KEROSENE_BAD_HANDLE, and the map stays as it is", util::fmt("%d %d %d %d", r[0], r[1], r[2], r[3]));
}

// ============================================================================================
//  Sound and radio, the whole world, the picture (API 1.4)
// ============================================================================================
std::wstring folderOf(const Api* a) { char dir[600]; a->get_data_dir(a->context, dir, sizeof dir); return util::toWide(dir); }
void putFile(const std::wstring& path, size_t bytes = 200) {
    std::filesystem::create_directories(std::filesystem::path(path).parent_path());
    FILE* f = _wfopen(path.c_str(), L"wb");
    const std::string s(bytes, 'x');
    fwrite(s.data(), 1, s.size(), f), fclose(f);
}
int32_t play(const Api* a, const char* file, KeroSound* s, KeroSoundOptionsV1 o = {}) { o.size = sizeof o; return a->sound_play_at(a->context, file, 1, 2, 3, &o, s); }
void later(double seconds) { g_time += seconds, frames(2); }
std::string num(int32_t n) { return std::to_string(n); }

void testSoundCalls() {
    both("sounds");
    const Api *a = M::A, *b = P::A;
    void *c = M::C;
    KeroSound s = 9, t = 0;
    const std::wstring dir = folderOf(a);
    putFile(dir + L"horn.wav"), putFile(dir + L"sounds\\deep\\bell.wav"), putFile(dir + L"..\\outside.wav"), putFile(folderOf(b) + L"theirs.wav");
    check(a->sound_play_at(c, "horn.wav", 1, 2, 3, nullptr, &s) == KEROSENE_OK && g.sounds.size() == 1 && g.sounds[int(s)].range == 40 && g.sounds[int(s)].volume == 1 && !g.sounds[int(s)].loop, "the plain way: full volume, 40 m, once");
    check(a->sound_play_at(c, "sounds/deep\\bell.wav", 1, 2, 3, nullptr, nullptr) == KEROSENE_OK && g.sounds.size() == 2, "in a folder in it, and no handle wanted");
    for (const char* no : {"..\\outside.wav", "sounds/../../outside.wav", "sounds\\..\\horn.wav", "C:\\Windows\\Media\\ding.wav", "C:ding.wav", "\\\\server\\share\\a.wav", "/horn.wav", "\\horn.wav", "horn.wav:stream", "", "a\nb.wav", "\xFF.wav", "*.wav", ".. \\outside.wav"})
        check(play(a, no, &s) != KEROSENE_OK && s == 0 && g.sounds.size() == 2, std::string("not from there: ") + no);
    check(play(a, "../outside.wav", &s) == KEROSENE_BAD_ARG && play(a, "nothing.wav", &s) == KEROSENE_NOT_FOUND && play(a, "sounds", &s) == KEROSENE_NOT_FOUND, "outside: KEROSENE_BAD_ARG. Not there, or a folder: KEROSENE_NOT_FOUND");
    std::error_code ec;
    std::filesystem::create_directory_symlink(folderOf(b), dir + L"link", ec);
    if (!ec) check(play(a, "link/theirs.wav", &s) == KEROSENE_BAD_ARG, "nor by a link in the folder");
    else {  // no right to make one: a junction needs none
        const std::wstring cmd = L"cmd /d /c mklink /j \"" + dir + L"link\" \"" + folderOf(b) + L".\" >nul 2>&1";
        const bool made = _wsystem(cmd.c_str()) == 0;
        check(!made || play(a, "link/theirs.wav", &s) == KEROSENE_BAD_ARG, "nor by a junction in the folder");
        if (made) RemoveDirectoryW((dir + L"link").c_str());
    }
    const float nan = nanf("");
    KeroSoundOptionsV1 o{};
    for (const auto& [volume, range] : {std::pair{-0.1f, 0.f}, {1.1f, 0.f}, {nan, 0.f}, {1.f, 0.5f}, {1.f, 1001.f}, {1.f, nan}, {1.f, -2.f}})
        o = {}, o.volume = volume, o.range = range, check(play(a, "horn.wav", &s, o) == KEROSENE_BAD_ARG, "no such volume or range");
    o = {}, o.size = 4;
    check(a->sound_play_at(c, "horn.wav", 1, 2, 3, &o, &s) == KEROSENE_BAD_ARG && a->sound_play_at(c, "horn.wav", nan, 2, 3, nullptr, &s) == KEROSENE_BAD_ARG && a->sound_play_at(c, nullptr, 1, 2, 3, nullptr, &s) == KEROSENE_BAD_ARG, "too short, no place, no file");
    o = {}, o.entity[0] = 77, o.entity[1] = 0xCA7;
    check(play(a, "horn.wav", &s, o) == KEROSENE_BAD_HANDLE, "on a car that's gone");
    o.entity[0] = 2, o.range = KEROSENE_SOUND_EVERYWHERE;
    check(play(a, "horn.wav", &s, o) == KEROSENE_BAD_ARG && g.sounds.size() == 2, "on a car and everywhere doesn't go");
    o.range = 100, o.loop = 1, o.volume = 0.5f;
    check(play(a, "horn.wav", &s, o) == KEROSENE_OK && g.sounds[int(s)].x == 12 && g.sounds[int(s)].loop && g.sounds[int(s)].range == 100, "on a car: where that is");
    check(a->sound_move(c, s, 50, 1, 1) == KEROSENE_OK && g.sounds[int(s)].x == 50 && (frames(3), g.sounds[int(s)].x == 50), "moved: it lets go of the car");
    o = {}, o.range = KEROSENE_SOUND_EVERYWHERE;
    check(play(a, "horn.wav", &t, o) == KEROSENE_OK && g.sounds[int(t)].range == 0 && a->sound_move(c, t, 1, 1, 1) == KEROSENE_ERROR, "everywhere: it can't be moved");
    check(a->sound_volume(c, s, 0) == KEROSENE_OK && g.sounds[int(s)].volume == 0 && a->sound_volume(c, s, 1.5f) == KEROSENE_BAD_ARG && a->sound_volume(c, s, nan) == KEROSENE_BAD_ARG && a->sound_move(c, s, nan, 1, 1) == KEROSENE_BAD_ARG, "its volume");
    KeroMarker m = 0;
    mark(a, &m);
    for (const KeroSound no : {0u, 12345u, ~0u, s | 0x80000000u, m})
        check(a->sound_move(c, no, 1, 1, 1) == KEROSENE_BAD_HANDLE && a->sound_volume(c, no, 1) == KEROSENE_BAD_HANDLE && a->sound_stop(c, no) == KEROSENE_BAD_HANDLE && !a->sound_is_playing(c, no), "nobody's sound");
    check(b->sound_stop(b->context, s) == KEROSENE_BAD_HANDLE && !b->sound_is_playing(b->context, s) && a->sound_is_playing(c, s) == 1, "nor can another addon touch it");
    util::Ini ini;
    ini.set("addon_sound_volume", "50"), addons::readSettings(ini);
    check(g.sounds[int(t)].volume == 0.5f && g.sounds[int(s)].volume == 0, "Addon Sound Volume at 50: all of them, at once");
    ini.set("addon_sound_volume", "900"), addons::readSettings(ini);
    check(g.sounds[int(t)].volume == 1 && addons::g_cfg.soundVolume == 100, "and kept in bounds");
    check(a->sound_stop(c, s) == KEROSENE_OK && !g.sounds.count(int(s)) && a->sound_stop(c, s) == KEROSENE_BAD_HANDLE && !a->sound_is_playing(c, s), "stopped");

    a->marker_remove(c, m);
    later(10), g_logs.clear();
    int made = 0;
    while (play(a, "horn.wav", &s) == KEROSENE_OK) ++made;
    check(made == 13 && play(a, "horn.wav", &s) == KEROSENE_LIMIT && s == 0 && logged("its share of sounds is used up (16 of 16") == 1, "16 at once", num(made));
    check(play(b, "theirs.wav", &t) == KEROSENE_OK, "the partner still gets one");
    for (int i = 0; i < 40; ++i) play(a, "horn.wav", &s);
    g.sounds.clear(), later(1.2);
    int more = 0;
    while (more < 100 && play(a, "horn.wav", &s) == KEROSENE_OK) a->sound_stop(c, s), ++more;
    check(more >= 8 && more <= 16 && logged("sound_play_at: too many new sounds") == 1, "and not without end", num(more));
    press(kSettings, "API Test"), press(kSettings, "API Test Partner");
    isBack();
    check(a->sound_is_playing(c, 1) == 0 && a->sound_play_at(c, "horn.wav", 1, 2, 3, nullptr, &s) == KEROSENE_NOT_ACTIVE, "a stopped addon plays nothing");
}

void testStationCalls() {
    both("radio stations");
    const Api *a = M::A, *b = P::A;
    void *c = M::C;
    KeroStation s = 9, t = 0;
    const std::wstring dir = folderOf(a);
    putFile(dir + L"radio\\1.mp3"), putFile(dir + L"other\\b.FLAC"), putFile(dir + L"noise\\readme.txt"), putFile(folderOf(b) + L"radio\\1.wav");
    std::filesystem::create_directories(dir + L"noise\\folder.mp3");
    check(a->radio_station_add(c, "fm", "Test FM", "radio", 0, &s) == KEROSENE_OK && s == util::joaat("radio_kerosene.apitest.fm") && g.stations.size() == 1 && g.stations[s].name == "Test FM", "added, keyed by its addon's id and its own");
    check(b->radio_station_add(b->context, "fm", "Partner FM", "radio", 0, &t) == KEROSENE_OK && t != s && g.stations.size() == 2, "the partner's own fm");
    for (const char* id : {"", "FM", "a b", "a.b", "\xC3\xA9", "123456789012345678901234567890123"}) check(a->radio_station_add(c, id, "x", "radio", 0, &s) == KEROSENE_BAD_ARG && !s, std::string("no such id: ") + id);
    check(a->radio_station_add(c, "x", "", "radio", 0, &s) == KEROSENE_BAD_ARG && a->radio_station_add(c, "x", std::string(64, 'n').c_str(), "radio", 0, &s) == KEROSENE_BAD_ARG && a->radio_station_add(c, nullptr, "x", "radio", 0, &s) == KEROSENE_BAD_ARG &&
          a->radio_station_add(c, "x", "x", "../partner", 0, &s) == KEROSENE_BAD_ARG && a->radio_station_add(c, "x", "x", nullptr, 0, &s) == KEROSENE_BAD_ARG, "names and folders that don't go");
    check(a->radio_station_add(c, "x", "x", "nowhere", 0, &s) == KEROSENE_NOT_FOUND && a->radio_station_add(c, "x", "x", "noise", 0, &s) == KEROSENE_NOT_FOUND && a->radio_station_add(c, "x", "x", "radio/1.mp3", 0, &s) == KEROSENE_NOT_FOUND, "no folder, or no songs in it");
    later(60);
    a->radio_station_add(c, "fm", "Test FM", "radio", 0, &s);
    check(a->radio_station_now(c) == kOwnStation && a->radio_station_tune(c, s) == KEROSENE_OK && a->radio_station_now(c) == s, "tuned");
    const int tunes = g.tunes;
    for (int i = 0; i < 50; ++i) a->radio_station_tune(c, s), a->radio_station_add(c, "fm", "Test FM", "radio", 0, nullptr);
    check(g.tunes == tunes && g.stations.size() == 2, "the same again does nothing");
    g.wish = kOwnStation;
    check(a->radio_station_tune(c, s) == KEROSENE_OK && a->radio_station_now(c) == s, "the player picked another: tuned again");
    check(a->radio_station_add(c, "fm", "New FM", "other", 7, &s) == KEROSENE_OK && g.stations[s].name == "New FM" && g.stations[s].icon == 7, "another name, folder and icon: made anew");
    frames(200);
    check(a->radio_station_now(c) == s, "and the radio is on it still");
    check(a->radio_station_tune(c, 0) == KEROSENE_OK && a->radio_station_now(c) == kOwnStation && a->radio_station_tune(c, 0) == KEROSENE_OK, "0: the car's own again");
    const int refused = g.tunes;
    for (int i = 0; i < 20; ++i) check(a->radio_station_tune(c, 0x777) == KEROSENE_ERROR, "no such station");
    check(g.tunes <= refused + 2, "ViceHook is asked once a second, not each time", num(g.tunes - refused));
    g.inCar = false;
    const int walking = g.tunes;
    check(a->radio_station_tune(c, s) == KEROSENE_ERROR && a->radio_station_now(c) == 0 && g.tunes == walking, "on foot: it isn't asked at all");
    g.inCar = true;
    check(b->radio_station_remove(b->context, s) == KEROSENE_BAD_HANDLE && a->radio_station_remove(c, 0) == KEROSENE_BAD_HANDLE && a->radio_station_remove(c, kOwnStation) == KEROSENE_BAD_HANDLE, "only its own go");
    check(a->radio_station_remove(c, s) == KEROSENE_OK && !g.stations.count(s) && a->radio_station_remove(c, s) == KEROSENE_BAD_HANDLE, "removed");
    check(a->radio_station_add(c, "fm", "Test FM", "radio", 13, &s) == KEROSENE_ERROR && !s && g.stations.size() == 1, "an icon that's refused: KEROSENE_ERROR, and no station");
    g.vise = true;
    check(a->radio_station_add(c, "fm", "Test FM", "radio", 7, &s) == KEROSENE_OK && g.stations.count(s) && !g.stations[s].icon, "with VISE, which takes none: KEROSENE_OK, and the station is there");
    check(a->radio_station_remove(c, s) == KEROSENE_OK && a->radio_station_remove(c, s) == KEROSENE_BAD_HANDLE, "and removed");
    g.vise = false;
    later(100), g_logs.clear();
    int made = 0;
    for (const char* id : {"a", "b", "c", "d", "e"}) made += a->radio_station_add(c, id, "x", "radio", 0, nullptr) == KEROSENE_OK;
    check(made == 4 && g.stations.size() == 5, "4 of its own", num(made));
    later(60);
    check(a->radio_station_add(c, "e", "x", "radio", 0, nullptr) == KEROSENE_LIMIT && logged("its share of radio stations is used up (4 of 4") == 1, "the fifth: KEROSENE_LIMIT");
    for (int i = 0; i < 20; ++i) a->radio_station_add(c, "a", i % 2 ? "x" : "y", "radio", 0, nullptr);
    check(logged("radio_station_add: too many new stations") == 1, "and not made anew without end");
    later(60), a->radio_station_tune(c, util::joaat("radio_kerosene.apitest.a"));
    press(kSettings, "API Test"), press(kSettings, "API Test Partner"), frames(400);
    isBack();
}
void testStationStays() {
    both("a station that's made anew stays on");  // the player picked it on the wheel: removing and adding it is how new songs come in
    const Api *a = M::A, *b = P::A;
    KeroStation s = 0, t = 0;
    putFile(folderOf(a) + L"radio\\1.mp3"), putFile(folderOf(b) + L"radio\\1.wav");
    a->radio_station_add(M::C, "fm", "Test FM", "radio", 0, &s), frames(200), g.wish = s, frames(200);
    a->radio_station_remove(M::C, s), a->radio_station_add(M::C, "fm", "Test FM", "radio", 0, &s), frames(400);
    check(g.wish == s && !logged("was still on"), "the radio stays on it");
    b->radio_station_add(b->context, "p", "P", "radio", 0, &t), frames(100), press(kSettings, "API Test Partner"), frames(400);
    check(t && g.wish == s && !logged("was still on"), "also when another addon's station goes");
    press(kSettings, "API Test"), press(kSettings, "API Test Partner"), frames(400);
}
void testStationIds() {
    both("two ids that would join to one");
    const Api *a = M::A, *b = P::A;
    KeroStation s = 0, t = 0;
    addons::Addon *x = nullptr, *y = nullptr;
    for (auto& p : addons::g_addons) (p.get() == a->context ? x : p.get() == b->context ? y : x) = p.get();
    const std::string xi = x->info.id, yi = y->info.id;
    strcpy_s(x->info.id, "night"), strcpy_s(y->info.id, "night_city");
    putFile(folderOf(a) + L"radio\\1.mp3"), putFile(folderOf(b) + L"radio\\1.mp3");
    check(a->radio_station_add(a->context, "city_fm", "Mine", "radio", 0, &s) == KEROSENE_OK && b->radio_station_add(b->context, "fm", "Theirs", "radio", 0, &t) == KEROSENE_OK && s != t && g.stations.size() == 2, "two stations");
    a->radio_station_remove(a->context, s), b->radio_station_remove(b->context, t);
    strcpy_s(x->info.id, xi.c_str()), strcpy_s(y->info.id, yi.c_str());
}
void testSoundsWhileLoading() {
    both("sounds that end in a loading screen");
    const Api* a = M::A;
    putFile(folderOf(a) + L"horn.wav");
    KeroSoundOptionsV1 o = {sizeof o};
    o.range = KEROSENE_SOUND_EVERYWHERE;
    for (int i = 0; i < 16; ++i) a->sound_play_at(M::C, "horn.wav", 0, 0, 0, &o, nullptr);
    g.loading = true, g.sounds.clear(), later(10);
    check(a->sound_play_at(M::C, "horn.wav", 0, 0, 0, &o, nullptr) == KEROSENE_OK, "their places are free");
    g.loading = false, frames(5);
}

using List = std::vector<std::array<uint64_t, 2>>;
List worldOf(const Api* a, int32_t kind, KeroWorldOptionsV1 o = {}, uint32_t cap = 64) {
    uint64_t out[64][2];
    uint32_t n = 0;
    o.size = sizeof o;
    if (const int32_t bad = a->world_list(a->context, kind, &o, out, cap, &n)) return {{uint64_t(bad), ~0ull}};
    List l;
    for (uint32_t i = 0; i < std::min(n, cap); ++i) l.push_back({out[i][0], out[i][1]});
    return l;
}
void forgetWorld() { for (auto& l : entities::g_lists) l = {}; }
void testWorldList() {
    both("everything that's loaded");
    const Api* a = M::A;
    void* c = M::C;
    forgetWorld();
    const Made mine = spawnCar(a);
    const uint32_t all = 3;
    uint32_t n = 0;
    uint64_t one[1][2] = {};
    forgetWorld();
    check(a->world_list(c, KEROSENE_ENTITY_VEHICLE, nullptr, nullptr, 0, &n) == KEROSENE_OK && n == all, "only how many", num(int32_t(n)));
    check(a->world_list(c, KEROSENE_ENTITY_VEHICLE, nullptr, one, 1, &n) == KEROSENE_OK && n == all && a->world_list(c, KEROSENE_ENTITY_VEHICLE, nullptr, one, 1, nullptr) == KEROSENE_OK, "less room than there are");
    check(one[0][1] == 0x3ADE || one[0][0] == 2, "the nearest one");
    KeroWorldOptionsV1 o{};
    o.radius = 5;
    const List close = worldOf(a, KEROSENE_ENTITY_VEHICLE, o);
    check(std::none_of(close.begin(), close.end(), [](const auto& e) { return e[1] == 0xCA7 && e[0] == 1; }) && !close.empty(), "within 5 m: not the one 8 m away", num(int32_t(close.size())));
    const float away[3] = {500, 500, 0};
    o.at = away;
    check(worldOf(a, KEROSENE_ENTITY_VEHICLE, o).empty(), "nor any at another place");
    o = {}, o.owner = "kerosene.apitest";
    const List own = worldOf(a, KEROSENE_ENTITY_VEHICLE, o);
    check(own.size() == 1 && own[0][0] == mine.h[0] && own[0][1] == mine.h[1], "what this addon spawned, by its owner", num(int32_t(own.size())));
    o.owner = "nobody.at.all";
    check(worldOf(a, KEROSENE_ENTITY_VEHICLE, o).empty() && worldOf(a, KEROSENE_ENTITY_PED).size() == 1, "nobody's; and the player among the peds");
    Entity p;
    p.a = 5, p.b = 0x91C, g.pickups = {p}, forgetWorld();
    check(worldOf(a, KEROSENE_ENTITY_PICKUP).size() == 1, "a pickup");
    o = {}, o.radius = 100;
    check(worldOf(a, KEROSENE_ENTITY_PICKUP, o).empty(), "whose place isn't known: not with a radius");
    const int lists = g.lists;
    for (int i = 0; i < 50; ++i) worldOf(a, KEROSENE_ENTITY_VEHICLE), worldOf(P::A, KEROSENE_ENTITY_VEHICLE);
    check(g.lists <= lists + 1, "100 calls: one look at the world", num(g.lists - lists));
    g.made.erase(mine.h[0]);
    check(worldOf(a, KEROSENE_ENTITY_VEHICLE).size() == 2, "one that just went isn't given any more");
    later(1);
    worldOf(a, KEROSENE_ENTITY_VEHICLE);
    check(g.lists > lists, "a second later it looks again");
    const float bad[3] = {nanf(""), 0, 0};
    const auto refuses = [&](KeroWorldOptionsV1 w, int32_t kind = 0) { w.size = sizeof w; return a->world_list(c, kind, &w, one, 1, &n) == KEROSENE_BAD_ARG && n == 0; };
    KeroWorldOptionsV1 r1{}, r2{}, r3{}, r4{};
    r1.radius = -1, r2.radius = nanf(""), r3.at = bad, r4.owner = "";
    check(refuses(r1) && refuses(r2) && refuses(r3) && refuses(r4) && refuses({}, 4) && refuses({}, -1), "a radius, place, owner or kind that isn't one");
    r1 = {}, r1.size = 3;
    check(a->world_list(c, 0, &r1, one, 1, &n) == KEROSENE_BAD_ARG && a->world_list(c, 0, nullptr, nullptr, 5, &n) == KEROSENE_BAD_ARG && a->world_list(c, 0, nullptr, nullptr, 0, nullptr) == KEROSENE_BAD_ARG, "too short, no room, nothing wanted");
    later(3), g.noList = true;
    const int tries = g.lists;
    for (int i = 0; i < 100; ++i) check(a->world_list(c, 0, nullptr, one, 1, &n) == KEROSENE_ERROR, "it can't be read"), frame();
    check(g.lists == tries + 1, "and isn't asked for again at once: ViceHook logs each time", num(g.lists - tries));
    g.noList = false, forgetWorld();
}
void testOwners() {
    both("whose it is");
    const Api *a = M::A, *b = P::A;
    char who[65] = "x";
    const Ref first = refOf(car(0)), second = refOf(car(1));
    const auto ownerOf = [&](const Ref& r, const Api* by) { const int32_t is = by->entity_owner_get(by->context, r.data(), who, sizeof who); return is ? num(is) : std::string(who); };
    check(ownerOf(first, a) == num(KEROSENE_NOT_FOUND) && !*who, "nobody's");
    check(a->entity_owner_set(M::C, first.data(), 1) == KEROSENE_OK && ownerOf(first, b) == "kerosene.apitest", "ours: the partner sees it");
    check(b->entity_owner_set(P::C, first.data(), 1) == KEROSENE_ERROR && b->entity_owner_set(P::C, first.data(), 0) == KEROSENE_OK && ownerOf(first, b) == "kerosene.apitest", "and can't take it");
    check(a->entity_owner_get(M::C, first.data(), who, 5) == KEROSENE_LIMIT && !*who, "too little room");
    g.tags[{second[0], second[1]}] = "another mod";
    check(a->entity_owner_set(M::C, second.data(), 1) == KEROSENE_ERROR && ownerOf(second, a) == "another mod", "another mod's stays");
    const Ref none{}, gone{99, 0xCA7};
    check(a->entity_owner_set(M::C, none.data(), 1) == KEROSENE_BAD_ARG && a->entity_owner_set(M::C, nullptr, 1) == KEROSENE_BAD_ARG && a->entity_owner_get(M::C, first.data(), nullptr, 9) == KEROSENE_BAD_ARG &&
          a->entity_owner_set(M::C, gone.data(), 1) == KEROSENE_BAD_HANDLE && a->entity_owner_get(M::C, gone.data(), who, 65) == KEROSENE_BAD_HANDLE, "nothing, or one that's gone");
    const Ref spawned = refOf(spawnCar(a));
    check(ownerOf(spawned, b) == "kerosene.apitest" && a->entity_owner_set(M::C, spawned.data(), 0) == KEROSENE_OK && ownerOf(spawned, a) == "kerosene.apitest" && undo::count(addons::byContext(M::C), undo::Kind::Owned) == 1, "what it spawned is its own and stays it");
    check(a->entity_owner_set(M::C, first.data(), 0) == KEROSENE_OK && ownerOf(first, a) == num(KEROSENE_NOT_FOUND) && a->entity_owner_set(M::C, first.data(), 0) == KEROSENE_OK, "taken off");
    a->entity_owner_set(M::C, first.data(), 1);
    press(kSettings, "API Test");
    check(ownerOf(first, b) == num(KEROSENE_NOT_FOUND) && ownerOf(spawned, b) == "kerosene.apitest", "stopped: the mark goes, and what it spawned keeps its name");
    g.made.clear(), g.tags.clear();
}
void testBudget() {
    both("how many more");
    const Api* a = M::A;
    KeroSpawnBudgetV1 r{sizeof r};
    g.own[VH_WORLD_VEHICLES] = 3, addons::countAgain();
    spawnCar(a);
    check(a->spawn_budget(M::C, KEROSENE_ENTITY_VEHICLE, &r) == KEROSENE_OK && r.yours == 1 && r.share == 49 && r.left == 48 && r.all == 4 && r.most == 88, "vehicles", util::fmt("%d %d %d %d %d", r.left, r.yours, r.share, r.all, r.most));
    g.own[VH_WORLD_VEHICLES] = 85, addons::countAgain();
    check(a->spawn_budget(M::C, KEROSENE_ENTITY_VEHICLE, &r) == KEROSENE_OK && r.left == 2 && r.all == 86, "others have most of them", num(r.left));
    g.own[VH_WORLD_VEHICLES] = 95, addons::countAgain();
    check(a->spawn_budget(M::C, KEROSENE_ENTITY_VEHICLE, &r) == KEROSENE_OK && r.left == 0, "never less than none", num(r.left));
    addons::g_cfg.maxSpawns = 10;
    check(a->spawn_budget(M::C, KEROSENE_ENTITY_PED, &r) == KEROSENE_OK && r.left == 9 && r.share == 10 && a->spawn_budget(M::C, KEROSENE_ENTITY_OBJECT, &r) == KEROSENE_OK && r.left == 9 && r.most == 0 && r.all == 0, "Max Spawned Entities counts for all kinds");
    addons::g_cfg.maxSpawns = 64;
    r.size = 4;
    check(a->spawn_budget(M::C, 0, &r) == KEROSENE_BAD_ARG && a->spawn_budget(M::C, 0, nullptr) == KEROSENE_BAD_ARG && (r.size = sizeof r, a->spawn_budget(M::C, KEROSENE_ENTITY_PICKUP, &r)) == KEROSENE_BAD_ARG, "no such kind, or too short");
    g.own[VH_WORLD_VEHICLES] = 0, g.made.clear();
}
void testPicture() {
    both("the picture");
    const Api *a = M::A, *b = P::A;
    void *c = M::C, *d = P::C;
    float v = 9;
    check(a->picture_value_get(c, "postfx_exposure", &v) == KEROSENE_OK && v == 0 && a->picture_value_set(c, "PostFX_Exposure", 2) == KEROSENE_OK && g.vars[exposureVar()] == 2, "exposure, in any case");
    frames(2);
    check(a->picture_value_get(c, KEROSENE_PICTURE_EXPOSURE, &v) == KEROSENE_OK && v == 2, "read back a frame later");
    check(b->picture_value_set(d, KEROSENE_PICTURE_EXPOSURE, 3) == KEROSENE_OK && a->picture_value_set(c, KEROSENE_PICTURE_EXPOSURE, 2) == KEROSENE_OK && g.vars[exposureVar()] == 3, "the last one wins, and the same again doesn't take it back");
    check(b->picture_value_clear(d, KEROSENE_PICTURE_EXPOSURE) == KEROSENE_OK && g.vars[exposureVar()] == 2 && b->picture_value_clear(d, KEROSENE_PICTURE_EXPOSURE) == KEROSENE_OK, "cleared: the other's is back");
    const int asks = g.varAsks;
    for (int i = 0; i < 50; ++i) check(a->picture_value_set(c, "no_such_name", 1) == KEROSENE_NOT_FOUND && a->picture_value_get(c, "no_such_name", &v) == KEROSENE_NOT_FOUND && v == 0 && a->picture_value_clear(c, "no_such_name") == KEROSENE_NOT_FOUND, "no such name");
    check(g.varAsks == asks + 1, "asked once: ViceHook logs each time", num(g.varAsks - asks));
    later(11), a->picture_value_get(c, "no_such_name", &v);
    check(g.varAsks == asks + 2, "and again after a while");
    check(a->picture_value_set(c, "", 1) == KEROSENE_BAD_ARG && a->picture_value_set(c, nullptr, 1) == KEROSENE_BAD_ARG && a->picture_value_set(c, "a b", 1) == KEROSENE_BAD_ARG && a->picture_value_set(c, std::string(65, 'a').c_str(), 1) == KEROSENE_BAD_ARG &&
          a->picture_value_set(c, KEROSENE_PICTURE_EXPOSURE, nanf("")) == KEROSENE_BAD_ARG && a->picture_value_set(c, KEROSENE_PICTURE_EXPOSURE, 2e6f) == KEROSENE_BAD_ARG && a->picture_value_get(c, KEROSENE_PICTURE_EXPOSURE, nullptr) == KEROSENE_BAD_ARG, "names and numbers that don't go");
    int set = 0;
    for (int i = 0; i < 40; ++i) g.varNames.insert(util::joaat(util::fmt("value_%d", i).c_str())), set += a->picture_value_set(c, util::fmt("value_%d", i).c_str(), 1) == KEROSENE_OK;
    check(set == 31 && a->picture_value_set(c, "value_39", 1) == KEROSENE_LIMIT, "32 names", num(set));
    check(a->picture_value_clear(c, nullptr) == KEROSENE_OK && g.vars.empty(), "all of them back");

    check(a->picture_preset_state(c) == KEROSENE_PRESET_NONE && a->picture_preset_set(c, "EquipmentNightVision", 1, 0) == KEROSENE_OK && a->picture_preset_state(c) == KEROSENE_PRESET_WAITING, "a preset: asked for");
    frames(30);
    check(a->picture_preset_state(c) == KEROSENE_PRESET_ON && g.mod == util::joaat("equipmentnightvision"), "on");
    check(b->picture_preset_set(d, "rain", 0.5f, 0) == KEROSENE_OK && (frames(30), a->picture_preset_state(c)) == KEROSENE_PRESET_COVERED && a->picture_preset_set(c, "EquipmentNightVision", 1, 0) == KEROSENE_OK && (frames(30), b->picture_preset_state(d)) == KEROSENE_PRESET_ON, "covered by the partner's, and the same again changes nothing");
    b->picture_preset_clear(d), frames(30);
    check(a->picture_preset_state(c) == KEROSENE_PRESET_ON && a->picture_preset_clear(c) == KEROSENE_OK && a->picture_preset_state(c) == KEROSENE_PRESET_NONE && a->picture_preset_clear(c) == KEROSENE_OK, "back, then cleared");
    frames(120);
    check(a->picture_preset_set(c, "no_such_look", 1, 0) == KEROSENE_OK && (frames(200), a->picture_preset_state(c)) == KEROSENE_PRESET_NONE && a->picture_preset_set(c, "no_such_look", 1, 0) == KEROSENE_NOT_FOUND, "one the game hasn't got: known a little later");
    check(a->picture_preset_set(c, "rain", 1.1f, 0) == KEROSENE_BAD_ARG && a->picture_preset_set(c, "rain", nanf(""), 0) == KEROSENE_BAD_ARG && a->picture_preset_set(c, "rain", 1, 61) == KEROSENE_BAD_ARG && a->picture_preset_set(c, "rain", 1, -1) == KEROSENE_BAD_ARG && a->picture_preset_set(c, nullptr, 1, 0) == KEROSENE_BAD_ARG, "numbers that don't go");
    frames(200), g.mod = kMission;
    check(a->picture_preset_set(c, "rain", 1, 0) == KEROSENE_ERROR && a->picture_preset_state(c) == KEROSENE_PRESET_NONE, "a mission's is on");
    g.mod = 0;
    a->picture_preset_set(c, "rain", 1, 0), a->picture_value_set(c, KEROSENE_PICTURE_EXPOSURE, 4), frames(30);
    press(kSettings, "API Test"), frames(200);
    g.varsShown.clear();
    isBack();
}
void testNewCallsOld() {
    both("an older ViceHook has none of them");
    const Api* a = M::A;
    void* c = M::C;
    putFile(folderOf(a) + L"horn.wav"), putFile(folderOf(a) + L"radio\\1.mp3");
    g_oldViceHook = true, forgetWorld();
    float v;
    uint32_t n;
    char who[65];
    KeroSound s;
    const Ref r = refOf(car(0));
    KeroSpawnBudgetV1 left{sizeof left};
    check(play(a, "horn.wav", &s) == KEROSENE_ERROR && a->radio_station_add(c, "fm", "x", "radio", 0, nullptr) == KEROSENE_ERROR && a->radio_station_tune(c, 5) == KEROSENE_ERROR && !a->radio_station_now(c), "sound and radio");
    check(a->world_list(c, 0, nullptr, nullptr, 0, &n) == KEROSENE_ERROR && a->entity_owner_set(c, r.data(), 1) == KEROSENE_ERROR && a->entity_owner_get(c, r.data(), who, 65) == KEROSENE_ERROR, "the world");
    check(a->spawn_budget(c, 0, &left) == KEROSENE_OK && left.left == 60, "the budget goes by what addons spawned");
    check(a->picture_preset_set(c, "rain", 1, 0) == KEROSENE_ERROR && a->picture_value_get(c, "postfx_exposure", &v) == KEROSENE_ERROR && a->picture_value_set(c, "postfx_exposure", 1) == KEROSENE_ERROR && a->picture_value_clear(c, "postfx_exposure") == KEROSENE_ERROR && a->picture_value_clear(c, nullptr) == KEROSENE_OK, "the picture");
    const Made made = spawnCar(a);
    check(made.h[0] && g.tags.empty(), "and a spawn goes on without a mark");
    g_oldViceHook = false, g.made.clear(), forgetWorld();
}

struct Field { int32_t field; uint32_t hash; float low, high; };
const Field kFields[] = {  // kerosene_addon.h's ranges, by hand
    {KEROSENE_HANDLING_MASS, VH_HANDLING_MASS, 10, 500000}, {KEROSENE_HANDLING_GRIP, VH_HANDLING_GRIP, 0.01f, 9}, {KEROSENE_HANDLING_GRIP_BALANCE, VH_HANDLING_TRACTION_BIAS, 0, 1},
    {KEROSENE_HANDLING_BRAKES, VH_HANDLING_BRAKE_FORCE, 0.01f, 9}, {KEROSENE_HANDLING_BRAKE_BALANCE, VH_HANDLING_BRAKE_BIAS, 0, 1}, {KEROSENE_HANDLING_HANDBRAKE, VH_HANDLING_HANDBRAKE_FORCE, 0.01f, 9},
    {KEROSENE_HANDLING_STEERING, VH_HANDLING_STEERING_LOCK, 0.01f, 1.5f}, {KEROSENE_HANDLING_GEAR(0), VH_HANDLING_GEAR_RATIO(0), -50, -0.05f}, {KEROSENE_HANDLING_GEAR(1), VH_HANDLING_GEAR_RATIO(1), 0.05f, 50},
    {KEROSENE_HANDLING_GEAR(6), VH_HANDLING_GEAR_RATIO(6), 0.05f, 50}};
float inGame(const Car& c, uint32_t hash) { return hash == VH_HANDLING_MASS ? c.mass : hash == VH_HANDLING_GRIP ? c.grip[0] : c.rest.at(hash); }
float stockOf(const Car& c, uint32_t hash) { return hash == VH_HANDLING_MASS ? c.massStock : hash == VH_HANDLING_GRIP ? c.gripStock[0] : kStock.at(hash); }

void testHandlingCalls() {
    both("handling, each field to its ends");
    const Api* const A = M::A;
    const Ref mine = refOf(car(0));
    Car& c = g.car[0];
    for (const Field& f : kFields) {
        const std::string name = "field " + std::to_string(f.field);
        const float stock = stockOf(c, f.hash);
        float v = 99, own = 99;
        check(readOn(A, mine, f.field, &v, &own) == KEROSENE_OK && v == stock && own == stock, name + " reads what the car has, twice while nobody has set it", util::fmt("%g, %g", v, own));
        for (float end : {f.low, f.high})
            check(setOn(A, mine, f.field, end) == KEROSENE_OK && inGame(c, f.hash) == end && readOn(P::A, mine, f.field, &v, &own) == KEROSENE_OK && v == end && own == stock,
                  name + ": the end of its range goes in, and the partner reads it and the car's own", util::fmt("%g: %g, %g", end, v, own));
        const std::string was = gameNow();
        for (float past : {std::nextafter(f.low, -INFINITY), std::nextafter(f.high, INFINITY), NAN, INFINITY, -INFINITY, f.high < 0 ? 1.f : -1.f})
            check(setOn(A, mine, f.field, past) == KEROSENE_BAD_ARG && gameNow() == was, name + ": past it is refused, and nothing changes", util::fmt("%g", past));
        v = own = 99;
        check(readOn(A, mine, f.field, nullptr, &own) == KEROSENE_OK && own == stock && readOn(A, mine, f.field, &v, nullptr) == KEROSENE_OK && v == f.high && readOn(A, mine, f.field, nullptr, nullptr) == KEROSENE_BAD_ARG, name + ": one of the two may be NULL");
        check(resetOn(A, mine, f.field) == KEROSENE_OK && inGame(c, f.hash) == stock, name + " reset");
        isBack("after each field");  // the other car too
    }
    check(resetOn(A, mine) == KEROSENE_OK && resetOn(A, mine, KEROSENE_HANDLING_GRIP) == KEROSENE_OK, "a reset of nothing is fine");
    check(!g.hookLines, "ViceHook refused nothing", std::to_string(g.hookLines));

    g_case = "the car's own value";
    float v = 0, own = 0;
    setOn(A, mine, KEROSENE_HANDLING_MASS, 3000), setOn(P::A, mine, KEROSENE_HANDLING_MASS, 800), setOn(A, mine, KEROSENE_HANDLING_BRAKES, 0.1f);
    for (int i = 0; i < 5; ++i) {  // a factor of the own one doesn't add up
        readOn(A, mine, KEROSENE_HANDLING_MASS, &v, &own);
        check(own == 1560 && setOn(A, mine, KEROSENE_HANDLING_MASS, own * 2) == KEROSENE_OK && c.mass == 3120, "stays the car's, whoever changed it", util::fmt("%g, %g", v, own));
    }
    check(readOn(P::A, mine, KEROSENE_HANDLING_GRIP, &v, &own) == KEROSENE_OK && own == 1 && v == 1, "of a field nobody set, on a changed car");
    resetOn(A, mine);
    check(readOn(A, mine, KEROSENE_HANDLING_MASS, &v, &own) == KEROSENE_OK && v == 800 && own == 1560, "ours taken back: the partner's is on, the car's own is still known", util::fmt("%g, %g", v, own));
    clearBoth();
    c.mass = c.massStock = 1700;  // the game changed it meanwhile (a repair, a part)
    check(readOn(A, mine, KEROSENE_HANDLING_MASS, &v, &own) == KEROSENE_OK && own == 1700 && setOn(A, mine, KEROSENE_HANDLING_MASS, 900) == KEROSENE_OK && readOn(A, mine, KEROSENE_HANDLING_MASS, &v, &own) == KEROSENE_OK && own == 1700, "read anew once nobody has set it", util::fmt("%g", own));
    clearBoth();
    check(c.mass == 1700, "and that's what it goes back to");
    c.mass = c.massStock = 1560;
    isBack();

    g_case = "the gears";
    check(readOn(A, mine, KEROSENE_HANDLING_GEAR_COUNT, &v) == KEROSENE_OK && v == 7, "seven of them");
    for (int32_t f : {KEROSENE_HANDLING_GEAR(7), KEROSENE_HANDLING_GEAR(15), KEROSENE_HANDLING_GEAR(16), KEROSENE_HANDLING_GEAR(-1), KEROSENE_HANDLING_GEAR_COUNT + 0, KEROSENE_HANDLING_ALL + 0, INT_MAX, INT_MIN})
        check(setOn(A, mine, f, 1) == KEROSENE_BAD_ARG, "no gear to set: field " + std::to_string(f));
    v = own = 99;
    check(readOn(A, mine, KEROSENE_HANDLING_GEAR(7), &v, &own) == KEROSENE_ERROR && !v && !own, "a gear it hasn't got can't be read, and both are 0");
    c.gears = 1;
    check(setOn(A, mine, KEROSENE_HANDLING_GEAR(0), -2) == KEROSENE_OK && setOn(A, mine, KEROSENE_HANDLING_GEAR(1), 2) == KEROSENE_BAD_ARG, "a car with only reverse");
    g.unknown = {VH_HANDLING_GEAR_COUNT};
    check(setOn(A, mine, KEROSENE_HANDLING_GEAR(0), -3) == KEROSENE_ERROR && inGame(c, VH_HANDLING_GEAR_RATIO(0)) == -2, "a count that can't be read: no gear is tried");
    g.unknown.clear(), c.gears = 7;
    clearBoth();
    isBack();

    g_case = "a vehicle without wheels or gears";
    c.wheels = false, c.gears = 0;
    int errors = 0;
    for (int i = 0; i < 60; ++i, frame()) {  // an addon that asks every frame
        for (int32_t f : {KEROSENE_HANDLING_GRIP + 0, KEROSENE_HANDLING_GEAR(1)}) v = own = 99, errors += setOn(A, mine, f, 0.5f) == KEROSENE_ERROR && readOn(A, mine, f, &v, &own) == KEROSENE_ERROR && !v && !own;
    }
    check(errors == 120 && !g.hookLines && undo::g_list.empty(), "its grip and gears: KEROSENE_ERROR in 60 frames, no line from ViceHook, and no place used", util::fmt("%d, %d lines", errors, g.hookLines));
    check(setOn(A, mine, KEROSENE_HANDLING_MASS, 3000) == KEROSENE_OK && resetOn(A, mine) == KEROSENE_OK, "its weight works");
    c.wheels = true, c.gears = 7;
    isBack();

    g_case = "what isn't a car";
    const Made person = spawnPed(A);
    g.made[777] = KEROSENE_ENTITY_OBJECT;
    KeroMarker m = 9;
    for (const Ref& no : {refOf(game::me()), refOf(person), Ref{777, 0x3ADE}, Ref{55, 0xCA7}}) {
        char text[9] = "zz";
        v = own = 99;
        check(setOn(A, no, KEROSENE_HANDLING_MASS, 900) == KEROSENE_BAD_HANDLE && resetOn(A, no) == KEROSENE_BAD_HANDLE && readOn(A, no, KEROSENE_HANDLING_MASS, &v, &own) == KEROSENE_BAD_HANDLE && !v && !own &&
              sirenOn(A, no, 1) == KEROSENE_BAD_HANDLE && sirenOn(A, no, 0) == KEROSENE_BAD_HANDLE && setPlate(A, no, "AB") == KEROSENE_BAD_HANDLE &&
              A->vehicle_plate_get(A->context, no.data(), text, 9) == KEROSENE_BAD_HANDLE && !*text, "a ped, an object, nobody: KEROSENE_BAD_HANDLE", std::to_string(no[1]));
    }
    check(markOn(A, {777, 0x3ADE}, &m) == KEROSENE_BAD_HANDLE && !m, "no marker on an object");
    check(markOn(A, refOf(person), &m) == KEROSENE_OK && m && markOn(A, refOf(game::me()), &m) == KEROSENE_OK && g.markers.size() == 2, "one on a ped, and on yourself");
    clearBoth();
    isBack();
}

void testWheels() {
    const Ref mine = refOf(car(0));
    Car& c = g.car[0];
    const auto each = [&c] { return util::fmt("%g %g %g %g", c.grip[0], c.grip[1], c.grip[2], c.grip[3]); };
    const auto own = [&c] { return !memcmp(c.grip, c.gripStock, sizeof c.grip); };
    for (int from : {4, 3, 1, 0}) {
        both("wheels the game made anew");
        setOn(M::A, mine, KEROSENE_HANDLING_GRIP, 0.3f), setOn(M::A, mine, KEROSENE_HANDLING_MASS, 3000), setOn(P::A, mine, KEROSENE_HANDLING_BRAKES, 0.1f);
        frames(3), newWheels(c, from), frames(3);
        check(each() == "0.3 0.3 0.3 0.3", "the grip is held on the new ones", each());
        resetOn(M::A, mine, KEROSENE_HANDLING_MASS), frames(2);
        check(each() == "0.3 0.3 0.3 0.3" && c.mass == 1560, "another field taken back: the grip stays", each());
        newWheels(c, from == 4 ? 4 : 2), frames(2);
        press(kSettings, "API Test"), frames(3);
        check(own(), "after the stop every wheel has its own", each());
        press(kSettings, "API Test Partner"), frames(3);
        check(own() && c.rest == kStock, "and after the partner's too", each());
    }
}

void testSirens() {
    both("siren traffic, two addons");
    const Ref mine = refOf(car(0));
    Car& c = g.car[0];
    for (int i = 0; i < 3; ++i) check(sirenOn(M::A, mine, 1) == KEROSENE_OK && sirenOn(P::A, mine, 1) == KEROSENE_OK && c.listed, "on, however often: ViceHook is asked once");
    frames(kTwoSeconds);
    check(sirenOn(M::A, mine, 0) == KEROSENE_OK && c.listed && sirenOn(M::A, mine, 0) == KEROSENE_OK && c.listed && sirenOn(P::A, mine, 0) == KEROSENE_OK && !c.listed && sirenOn(P::A, mine, 0) == KEROSENE_OK, "off with the last of them");
    check(g.sirenCalls.empty(), "a car without a siren of its own: that's never touched", g.sirenCalls);
    isBack();
    for (const bool stop : {false, true}) {
        both("siren traffic, on a car with its own siren on");
        c.ownSiren = c.listed = true;
        g_start = gameNow();
        sirenOn(M::A, mine, 1), sirenOn(P::A, mine, 1);
        if (stop) press(kSettings, "API Test"); else sirenOn(M::A, mine, 0);
        check(c.listed && g.sirenCalls.empty(), "the partner still wants it: nothing to do", g.sirenCalls);
        if (stop) press(kSettings, "API Test Partner"); else sirenOn(P::A, mine, 0);
        check(c.listed && c.ownSiren && g.sirenCalls.empty() && undo::changes().empty(), "off: nobody has it any more, and traffic goes on hearing its own siren", g.sirenCalls);
        frames(kTwoSeconds);
        check(c.listed && logged("siren traffic: off once car") == 1 && !logged("siren traffic: off now"), "for as long as that's on");
        c.ownSiren = false;
        frames(kTwoSeconds);
        check(!c.listed && !c.siren && g.sirenCalls.empty() && logged("siren traffic: off now") == 1, "then ours goes off too, and its own was never touched", g.sirenCalls);
        c.ownSiren = c.listed = true;
        isBack();
    }
    both("its own siren goes off while ours is on");
    c.ownSiren = c.listed = true;
    sirenOn(M::A, mine, 1), c.ownSiren = false, sirenOn(M::A, mine, 0);
    check(!c.listed && !c.ownSiren && g.sirenCalls.empty(), "it isn't put on again", g.sirenCalls);
    isBack();
}

// Two addons on two cars, against the rule itself: the last one that set a field wins, and what's left counts when one goes.
void testTwoAddons() {
    const char* const rows[] = {"API Test", "API Test Partner"};
    for (int first = 0; first < 2; ++first) {
        both(first ? "two addons, the partner stops first" : "two addons, we stop first");
        const Ref c = refOf(car(0));
        check(setOn(M::A, c, KEROSENE_HANDLING_MASS, 3000) == KEROSENE_OK && setOn(P::A, c, KEROSENE_HANDLING_MASS, 800) == KEROSENE_OK && setOn(M::A, c, KEROSENE_HANDLING_BRAKES, 0.1f) == KEROSENE_OK &&
              setOn(P::A, c, KEROSENE_HANDLING_STEERING, 0.3f) == KEROSENE_OK && sirenOn(M::A, c, 1) == KEROSENE_OK && sirenOn(P::A, c, 1) == KEROSENE_OK, "both change one car");
        check(g.car[0].mass == 800 && g.car[0].siren && undo::used(nullptr, undo::Pool::ChangedCars) == 1, "the last one wins, and it's one car");
        press(kSettings, rows[first]);
        check(g.car[0].mass == (first ? 3000.f : 800.f) && g.car[0].rest[VH_HANDLING_BRAKE_FORCE] == (first ? 0.1f : 0.45f) && g.car[0].rest[VH_HANDLING_STEERING_LOCK] == (first ? 0.735f : 0.3f) && g.car[0].siren,
              "the other's stay, at once", gameNow());
        press(kSettings, rows[!first]);
        isBack("both stopped");
    }
    both("a reset takes only our own");
    const Ref c = refOf(car(0));
    setOn(P::A, c, KEROSENE_HANDLING_MASS, 800), setOn(P::A, c, KEROSENE_HANDLING_GRIP, 2), setOn(M::A, c, KEROSENE_HANDLING_MASS, 3000), setOn(M::A, c, KEROSENE_HANDLING_BRAKES, 0.1f);
    check(resetOn(M::A, c, KEROSENE_HANDLING_GRIP) == KEROSENE_OK && g.car[0].grip[0] == 2, "of a field that's only the partner's: it stays");
    check(resetOn(M::A, c) == KEROSENE_OK && g.car[0].mass == 800 && g.car[0].grip[0] == 2 && g.car[0].rest[VH_HANDLING_BRAKE_FORCE] == 0.45f, "of all: the partner's are there", gameNow());
    check(resetOn(P::A, c) == KEROSENE_OK, "the partner's too");
    isBack();

    both("two addons at random");
    struct Want { int who, car; int32_t field; float value; };  // field 0: siren traffic
    std::vector<Want> on;                                         // the oldest first
    uint32_t seed = 12345;
    const auto roll = [&seed](int n) { seed = seed * 1664525 + 1013904223; return int((seed >> 8) % uint32_t(n)); };
    const auto drop = [&on](auto which) { on.erase(std::remove_if(on.begin(), on.end(), which), on.end()); };
    const int before = g_fail;
    int faults = 0, stopped = 0;
    for (int n = 0; n < 4000 && g_fail == before; ++n) {
        const int who = roll(2), at = roll(2), what = roll(100);
        const Field& f = kFields[std::array<int, 5>{0, 1, 3, 6, 8}[size_t(roll(5))]];
        const Ref to = refOf(car(at));
        const Api* const a = who ? P::A : M::A;
        const auto his = [&](const Want& w) { return w.who == who && w.car == at; };
        int32_t r = KEROSENE_OK;
        if (roll(20) == 0) newWheels(g.car[at], roll(4)), holdGrip(g.car[at]);
        if (what >= 45 && what < 98 && roll(3) == 0) g.faultIn = 1 + roll(3), g.late = roll(2) != 0;  // an undo step that faults once is done again
        const int due = g.faultIn;
        if (what < 40) {
            const float v = std::max(0.06f, float(roll(100)) / 100) * (f.field == KEROSENE_HANDLING_MASS ? 9000.f : 1.4f);
            r = setOn(a, to, f.field, v);
            drop([&](const Want& w) { return his(w) && w.field == f.field; }), on.push_back({who, at, f.field, v});
        } else if (what < 45) {
            r = sirenOn(a, to, 1);
            drop([&](const Want& w) { return his(w) && !w.field; }), on.push_back({who, at, 0, 1});
        } else if (what < 65) {
            r = resetOn(a, to, f.field);
            drop([&](const Want& w) { return his(w) && w.field == f.field; });
        } else if (what < 80) {
            r = resetOn(a, to);
            drop([&](const Want& w) { return his(w) && w.field; });
        } else if (what < 90) {
            r = sirenOn(a, to, 0);
            drop([&](const Want& w) { return his(w) && !w.field; });
        } else if (what < 98) {
            r = (who ? P::U->clear(P::C) : M::U->clear(M::C));
            drop([&](const Want& w) { return w.who == who; });
        } else {
            press(kSettings, rows[who]), frames(2);
            press(kSettings, rows[who]), frames(3), ++stopped;
            drop([&](const Want& w) { return w.who == who; });
        }
        faults += due && !g.faultIn, g.faultIn = 0, g.late = false;
        bool good = r == KEROSENE_OK && !g.bad;
        for (int i = 0; i < 2; ++i) {
            const Car& c2 = g.car[i];
            for (const Field& k : kFields) {
                const Want* top = nullptr;
                for (const Want& w : on) if (w.car == i && w.field == k.field) top = &w;
                good = good && inGame(c2, k.hash) == (top ? top->value : stockOf(c2, k.hash));
                for (int wheel = 0; wheel < 4 && k.hash == VH_HANDLING_GRIP; ++wheel) good = good && c2.grip[wheel] == (top ? top->value : c2.gripStock[wheel]);
                float own = -1;
                good = good && readOn(M::A, refOf(car(i)), k.field, nullptr, &own) == KEROSENE_OK && own == stockOf(c2, k.hash);
            }
            good = good && c2.siren == std::any_of(on.begin(), on.end(), [i](const Want& w) { return w.car == i && !w.field; });
        }
        check(good, "the game has what the rule says", util::fmt("step %d: addon %d, car %d, did %d, field %d, answer %d, %d bad, fault in %d (%s)", n, who, at, what, f.field, r, g.bad, due, g.faultedIn) + "\n      " + gameNow());
    }
    check(faults > 100 && stopped > 20, "with enough faults and stops on the way", util::fmt("%d, %d", faults, stopped));
    clearBoth();
    check(g.car[0].mass == 1560 && g.car[1].mass == 1860 && g.car[0].rest == kStock && g.car[1].rest == kStock && !g.car[0].siren && undo::g_list.empty(), "all taken back");

    both("a car that goes");
    const Ref gone = refOf(spawnCar(M::A));
    setOn(M::A, gone, KEROSENE_HANDLING_MASS, 3000), setOn(P::A, gone, KEROSENE_HANDLING_MASS, 800), sirenOn(M::A, gone, 1);
    g.made.clear();
    check(resetOn(P::A, gone) == KEROSENE_BAD_HANDLE && sirenOn(M::A, gone, 0) == KEROSENE_BAD_HANDLE, "it's gone: KEROSENE_BAD_HANDLE");
    frames(60);
    check(undo::g_list.empty(), "nothing is kept for it", undo::report(addons::byContext(M::C)));
    setOn(M::A, refOf(car(0)), KEROSENE_HANDLING_MASS, 3000), setOn(P::A, refOf(car(0)), KEROSENE_HANDLING_MASS, 800);
    g.car[0].there = false;
    clearBoth();  // before anybody looked: no call for a car that's gone (g.bad)
    g.car[0].there = true, g.car[0].mass = g.car[0].massStock;
    isBack();
}

// ---- the page's own changes, on top of Change One of Everything
const char* const kCars = "API Test: Cars and Markers";
const char* const kPagePresses[] = {"Weak Brakes, Little Steering", "Heavy, Little Grip", "Low Gears", "Traffic Stops for This Car", "Put Four Markers Around Me", "Put One on the Car", "Next Look", "New Car with a Plate"};
std::string carRows() { return text(kCars, "Weight and Grip") + " | " + text(kCars, "Brakes and Steering") + " | " + text(kCars, "First Gear"); }
const Car& plateCar() { return g.madeCar[g.made.begin()->first]; }
void changesOnTop() {  // the page itself refuses while Undo Test has the car changed, so the calls are made here
    const Ref c = refOf(car(0));
    KeroMarker m[5] = {};
    for (const Field& f : kFields) check(setOn(M::A, c, f.field, f.low) == KEROSENE_OK, "field " + std::to_string(f.field) + " on top");
    for (int i = 0; i < 4; ++i) check(mark(M::A, &m[i], float(i), uint32_t(i)) == KEROSENE_OK, "a marker on top");
    check(markOn(M::A, refOf(car(1)), &m[4]) == KEROSENE_OK && look(M::A, m[4], KEROSENE_MARKER_ICON_CAR, KEROSENE_MARKER_COLOR_ORANGE, 2) == KEROSENE_OK && sirenOn(M::A, refOf(car(1)), 1) == KEROSENE_OK, "and on the other car");
    check(g.markers.size() == 7 && g.car[0].mass == 10 && g.car[1].siren && g.car[0].rest[VH_HANDLING_GEAR_RATIO(6)] == 0.05f, "all of it is in the game", gameNow());
}
void pageClean() {
    const ui::Item* t = rowOf(kCars, "Traffic Stops for This Car");
    check(text(kCars, "Markers") == "none" && t && t->b && !*t->b && !M::g_sirenOn && M::g_changed.empty(), "the page starts clean");
    M::g_carReadAt = -1;
    check(carRows() == "1560 kg, 1.00 | 0.45, 0.73 | 2.36" || carRows() == "1560 kg, 1.00 | 0.45, 0.74 | 2.36", "the car reads as it was", carRows());
}
struct Way { const char* name; void (*stop)(); void (*again)(); bool both; };
void leaveNow(void*) { M::A->unregister_addon(M::C); }
void toggleMain() { press(kSettings, "API Test"); }
const Way kWays[] = {
    {"switched off", toggleMain, toggleMain, false},
    {"all addons off", [] { press(kSettings, "Addons Enabled"); }, [] { press(kSettings, "Addons Enabled"); }, true},
    {"a crash", [] { press(kUndoPage, "Crash Me"), frames(3); }, toggleMain, false},
    {"a fault in a job", [] { for (int i = 0; i < 3; ++i) M::A->post_job(M::C, "crash", faultingJob, nullptr); frame(); }, toggleMain, false},
    {"unregister", [] { M::A->add_action(M::C, M::g_undoPage, "Leave", "", leaveNow, nullptr), press(kUndoPage, "Leave"); }, [] { check(loadMain(), "loaded again"); }, false},
    {"Turn Everything Off", [] { addons::effectsOff(); }, [] {}, true},
    {"Undo It Myself", [] { press(kUndoPage, "Undo It Myself"); }, [] {}, false},
    {"Unload Kerosene", [] { addons::shutdown(); }, nullptr, true},
    {"an Insert reload", [] { g.fiber = false, g_unloadHandler(), g.markers.clear(), g.stations.clear(), untune(); }, nullptr, true},
};
void testEveryWay() {
    for (const Way& w : kWays) {
        for (const bool withPartner : {false, true}) {
            both((std::string(w.name) + (withPartner ? ", with more on top, and the partner's" : ", with more on top")).c_str());
            change(), changesOnTop();
            if (withPartner) {
                press(kUndoPage, "Partner Changes the Same Things"), frames(3);
                check(g.markers.size() == 9 && g.car[0].mass < 1000 && g.car[0].mass > 10, "the partner's are on top", gameNow());
            }
            w.stop();
            if (withPartner && !w.both) {
                check(g.markers.size() == 2 && g.car[0].mass < 1000 && g.car[0].mass > 10 && g.car[0].siren && !g.car[1].siren && g.car[0].rest[VH_HANDLING_HANDBRAKE_FORCE] == 0.5f &&
                      g.car[0].rest[VH_HANDLING_GEAR_RATIO(6)] == 0.58f, "only the partner's are left", gameNow());
                press(kSettings, "API Test Partner");
            }
            isBack("at once");
            if (!w.again) continue;
            frames(20);
            w.again();
            saysYes();
            pageClean();
        }
    }
    for (const Way& w : kWays) {  // the page's own changes, without Undo Test's
        if (!w.again) continue;
        both((std::string(w.name) + ", with only the page's changes on").c_str());
        for (const char* b : kPagePresses) press(kCars, b), frames(2);
        const Car& c = g.car[0];
        check(g.markers.size() == 5 && c.siren && c.grip[3] < 0.5f && c.mass == 4680 && c.rest.at(VH_HANDLING_HANDBRAKE_FORCE) < 0.11f && c.rest.at(VH_HANDLING_GEAR_RATIO(6)) < 0.36f &&
              text(kCars, "Markers") == "5 on" && g.made.size() == 1 && plateCar().plate == "API  001", "they're in the game", gameNow());
        if (has(w.name, "crash")) M::g_crash = true, frames(3);  // Crash Me is only for Undo Test's own
        else w.stop();
        isBack("at once");
        frames(20);
        w.again();
        frames(5);
        pageClean();
        const bool started = !has(w.name, "Turn") && !has(w.name, "Myself");
        check(g.made.size() == (started ? 0u : 1u), "a new start deletes the car it made; without one it stays", std::to_string(g.made.size()));
        for (const char* b : {"Heavy, Little Grip", "Put One on the Car"}) press(kCars, b);
        check(c.mass == 4680 && g.markers.size() == 1, "and the page works again", gameNow());
    }
}

// ---- a call that faults, whichever it is
void testCarFaults() {
    std::set<std::string> on, off;
    const int before = g_fail;
    const auto pressAll = [] { for (const char* b : kPagePresses) press(kCars, b), frames(2); };
    for (const bool late : {false, true}) {
        for (int n = 1, reached = 1; reached && n < 200; ++n) {  // while it's changed
            both("a fault while cars and markers are changed");
            g.late = late, g.faultIn = n;
            pressAll();
            press(kCars, "Move Them"), press(kCars, "Put the Car Back"), press(kCars, "Remove the Markers");
            reached = !g.faultIn;
            if (reached) on.insert(g.faultedIn);
            g.faultIn = 0;
            frames(3);
            press(kSettings, "API Test");
            isBack(g.faultedIn);
            if (g_fail > before) return;
        }
        for (int n = 1, reached = 1; reached && n < 200; ++n) {  // while it's undone
            both("a fault while it's undone");
            press(kUndoPage, "Change One of Everything");
            changesOnTop();
            g.late = late, g.faultIn = n;
            press(kSettings, "API Test");
            reached = !g.faultIn;
            if (reached) off.insert(g.faultedIn);
            g.faultIn = 0;
            isBack(g.faultedIn);
            if (g_fail > before) return;
        }
    }
    for (const char* call : {"handling get", "handling set", "handling reset", "siren", "marker add", "marker on", "marker move", "marker icon", "marker color", "marker size", "marker remove", "plate set"})
        check(on.count(call) != 0, std::string("reached while changing: ") + call);
    for (const char* call : {"handling reset", "siren", "marker remove"}) check(off.count(call) != 0, std::string("reached while undoing: ") + call);

    // One that faults every time: its own thing stays, everything else goes back, and the stop comes to its end
    for (const char* call : {"handling reset", "siren", "marker remove"}) {
        both("a call that always faults");
        change();
        g.always = call, g_logs.clear();
        press(kSettings, "API Test");
        g.always = nullptr;
        const bool theCar = !strcmp(call, "handling reset"), theSiren = !strcmp(call, "siren");
        check(g.moved.empty() && g.turned.empty() && g.vars.empty() && g.sounds.empty() && g.stations.empty() && !g.mod && (theCar || (g.car[0].mass == g.car[0].massStock && g.car[0].rest == kStock)) &&
              g.car[0].siren == theSiren && g.markers.empty() == (theCar || theSiren), std::string(call) + ": everything else is back", gameNow());
        check(logged("couldn't be undone: it faults") >= 1 && undo::g_todo.empty() && undo::g_list.empty(), std::string(call) + ": it's said, and given up on");
    }

    both("a marker that went, though its remove faulted");
    KeroMarker m = 0, theirs = 0;
    mark(M::A, &m);
    g.late = true, g.faultIn = 1;
    check(unmark(M::A, m) == KEROSENE_OK && g.markers.empty(), "removed");
    g.late = false, g.faultIn = 0, g.again = int(m);
    check(mark(P::A, &theirs, 9) == KEROSENE_OK && theirs == m, "the game gives its number again, to the partner");
    frames(400);
    check(g.markers.size() == 1 && unmark(P::A, theirs) == KEROSENE_OK, "the partner's isn't taken for it");
    isBack();
}

// ---- the limits
void testCarLimits() {
    both("too many markers");
    KeroMarker m[33] = {};
    const Made made = spawnCar(M::A);
    int good = 0;
    for (int i = 0; i < 31; ++i) good += mark(M::A, &m[i], float(i)) == KEROSENE_OK;
    good += markOn(M::A, refOf(made), &m[31]) == KEROSENE_OK;
    const std::string full = gameNow();
    g_logs.clear();
    int refused = 0;
    for (int i = 0; i < 500; ++i) m[32] = 9, refused += (i & 1 ? mark(M::A, &m[32]) : markOn(M::A, refOf(car(0)), &m[32])) == KEROSENE_LIMIT && !m[32];
    check(good == 32 && refused == 500 && gameNow() == full, "32, and then KEROSENE_LIMIT with no handle", util::fmt("%d, %d", good, refused));
    check(g_logs.size() == 1 && logged("addon kerosene.apitest: its share of map markers is used up (32 of 32; everyone has 32 of 128): KEROSENE_LIMIT. Change it in Settings > Advanced > Addon Settings > Limits") == 1, "one log line for 500", g_logs.empty() ? "" : g_logs.back());
    check(mark(P::A, &m[32]) == KEROSENE_OK && unmark(P::A, m[32]) == KEROSENE_OK, "the partner still gets its own");
    check(look(M::A, m[0], KEROSENE_MARKER_ICON_CAR, 0, 0) == KEROSENE_OK && moveTo(M::A, m[0], 70) == KEROSENE_OK, "what we have can still be changed");
    g.made.clear(), g_time += 0.02;  // the car is deleted, and nobody has looked since: before a refusal that's done once a frame
    check(mark(M::A, &m[32]) == KEROSENE_OK && g.markers.size() == 32, "a marker on a car that's gone frees its place at once, and is off the map", std::to_string(g.markers.size()));
    nobodys(M::A, m[31], "the one whose car is gone");
    check(unmark(M::A, m[3]) == KEROSENE_OK && mark(M::A, &m[3]) == KEROSENE_OK && mark(M::A, &m[31]) == KEROSENE_LIMIT, "one removed makes room for one");
    unmark(M::A, m[3]), g_time += 100;
    mark(M::A, &m[3]), g_logs.clear();
    check(mark(M::A, &m[31]) == KEROSENE_LIMIT && logged("is used up") == 1, "used up again much later: said again");
    clearBoth();
    isBack();

    both("everyone's markers");
    setNumber("Map Markers Per Addon", 128);
    good = 0;
    while (good < 200 && mark(M::A, &m[0], float(good)) == KEROSENE_OK) ++good;
    g_logs.clear();
    check(good == 128 && mark(P::A, &m[1]) == KEROSENE_LIMIT && !m[1], "128 are everyone's", std::to_string(good));
    check(logged("addon kerosene.apitest.partner: no map markers left for addons (128 of 128 are used; this addon has 0 of its 128; the most: kerosene.apitest, 128): KEROSENE_LIMIT") == 1, "the log says who has them", g_logs.empty() ? "" : g_logs.back());
    const int own = undo::marker(undo::kKerosene, game::vec(1, 1, 1), VH_MARKER_WAYPOINT);
    check(own != 0 && undo::remove(undo::kKerosene, undo::Kind::Marker, own), "Kerosene's own is never refused");
    setNumber("Map Markers Per Addon", 5);
    check(g.markers.size() == 128 && mark(M::A, &m[1]) == KEROSENE_LIMIT, "a smaller share takes none away, and gives no more");
    clearBoth();
    good = 0;
    while (good < 200 && mark(M::A, &m[0], float(good)) == KEROSENE_OK) ++good;
    check(good == 5, "and then it's five", std::to_string(good));

    both("the game drops every marker, as loading a save may");
    good = 0;
    for (int i = 0; i < 32; ++i) good += mark(M::A, &m[i], float(i)) == KEROSENE_OK;
    KeroMarker theirs = 0;
    markOn(P::A, refOf(car(0)), &theirs);
    check(good == 32 && mark(M::A, &m[32]) == KEROSENE_LIMIT, "all in use");
    g.markers.clear();
    frames(60);
    check(undo::used(nullptr, undo::Pool::Markers) == 0, "within about a second their places are free", std::to_string(undo::used(nullptr, undo::Pool::Markers)));
    nobodys(M::A, m[0], "one the game dropped"), nobodys(P::A, theirs, "the partner's, on a car");
    good = 0;
    for (int i = 0; i < 32; ++i) good += mark(M::A, &m[i], float(i)) == KEROSENE_OK;
    check(good == 32 && g.markers.size() == 32, "and there's room for all again", std::to_string(good));
    frames(70);  // one that's new isn't asked about
    g.markers.clear(), g_time += 0.02;
    check(mark(M::A, &m[32]) == KEROSENE_OK, "in the next frame, too, for one who asks before that");
    frames(70);
    g.markers.clear(), g.again = int(m[32]);  // dropped, and its number given again before anybody looked
    check(mark(P::A, &theirs, 9) == KEROSENE_OK && theirs == m[32], "its number given again");
    nobodys(M::A, m[32], "the partner's now");
    press(kSettings, "API Test");
    check(g.markers.size() == 1 && unmark(P::A, theirs) == KEROSENE_OK, "our stop leaves the partner's");
    isBack();

    both("too many changed cars");
    std::vector<Ref> cars;
    for (int i = 0; i < 17; ++i) cars.push_back(refOf(spawnCar(M::A)));
    good = 0;
    for (int i = 0; i < 16; ++i) good += (i & 1 ? sirenOn(M::A, cars[size_t(i)], 1) : setOn(M::A, cars[size_t(i)], KEROSENE_HANDLING_MASS, 3000)) == KEROSENE_OK;
    const std::string sixteen = gameNow();
    g_logs.clear(), refused = 0;
    for (int i = 0; i < 500; ++i) refused += (i & 1 ? sirenOn(M::A, cars[16], 1) : setOn(M::A, cars[16], KEROSENE_HANDLING_GRIP, 0.5f)) == KEROSENE_LIMIT;
    check(good == 16 && refused == 500 && gameNow() == sixteen && g_logs.size() == 1 && logged("addon kerosene.apitest: its share of changed cars is used up (16 of 16; everyone has 16 of 32): KEROSENE_LIMIT") == 1, "16, then KEROSENE_LIMIT and one log line",
          util::fmt("%d, %d, %d lines", good, refused, int(g_logs.size())));
    good = 0;
    for (const Field& f : kFields) good += setOn(M::A, cars[0], f.field, f.high) == KEROSENE_OK;
    check(good == int(std::size(kFields)) && sirenOn(M::A, cars[0], 1) == KEROSENE_OK && undo::used(addons::byContext(M::C), undo::Pool::ChangedCars) == 16, "a car it has counts once, whatever is changed on it");
    check(setOn(P::A, cars[16], KEROSENE_HANDLING_GRIP, 0.5f) == KEROSENE_OK && resetOn(P::A, cars[16]) == KEROSENE_OK, "the partner still gets its own");
    check(resetOn(M::A, cars[0]) == KEROSENE_OK && setOn(M::A, cars[16], KEROSENE_HANDLING_MASS, 900) == KEROSENE_LIMIT, "its handling reset, its siren still on: still one of the 16");
    check(sirenOn(M::A, cars[0], 0) == KEROSENE_OK && setOn(M::A, cars[16], KEROSENE_HANDLING_MASS, 900) == KEROSENE_OK && setOn(M::A, cars[0], KEROSENE_HANDLING_MASS, 900) == KEROSENE_LIMIT, "given back: room for one");
    g.made.erase(cars[5][0]), g_time += 0.02;
    check(setOn(M::A, cars[0], KEROSENE_HANDLING_MASS, 900) == KEROSENE_OK, "a deleted car frees its place at once");
    press(kSettings, "API Test");
    isBack();

    both("everyone's changed cars");
    setNumber("Changed Cars Per Addon", 32);
    cars.clear();
    for (int i = 0; i < 33; ++i) cars.push_back(refOf(spawnCar(M::A)));
    good = 0;
    for (int i = 0; i < 32; ++i) good += setOn(M::A, cars[size_t(i)], KEROSENE_HANDLING_MASS, 3000) == KEROSENE_OK;
    check(good == 32 && setOn(M::A, cars[32], KEROSENE_HANDLING_MASS, 3000) == KEROSENE_LIMIT, "32 are everyone's");
    g_logs.clear();
    check(sirenOn(P::A, cars[32], 1) == KEROSENE_LIMIT && logged("addon kerosene.apitest.partner: no changed cars left for addons (32 of 32 are used; this addon has 0 of its 32; the most: kerosene.apitest, 32)") == 1, "none left for the partner", g_logs.empty() ? "" : g_logs.back());
    check(sirenOn(P::A, cars[3], 1) == KEROSENE_OK && setOn(P::A, cars[3], KEROSENE_HANDLING_MASS, 700) == KEROSENE_OK, "but a car that's changed already is no new one");
    addons::effectsOff();
    isBack();
}

// ---- the markers' handles and looks
void testMarkerHandles() {
    both("handles that are nobody's");
    KeroMarker m = 0, theirs = 0;
    mark(P::A, &theirs), look(P::A, theirs, KEROSENE_MARKER_ICON_TAXI, KEROSENE_MARKER_COLOR_RED, 1);
    nobodys(M::A, theirs, "the partner's");
    check(look(P::A, theirs, 0, 0, 0) == KEROSENE_OK, "the partner's own still works");
    for (KeroMarker no : {0u, 1000u, uint32_t(INT_MAX), uint32_t(INT_MAX) + 1, theirs | 0x80000000u, ~0u}) nobodys(M::A, no, "a number that isn't one");
    const int own = undo::marker(undo::kKerosene, game::vec(1, 1, 1), VH_MARKER_WAYPOINT);
    nobodys(M::A, uint32_t(own), "Kerosene's own");
    undo::remove(undo::kKerosene, undo::Kind::Marker, own);
    const std::string tone = M::toneFile();
    const float at[3] = {1, 2, 3};
    int32_t sound = 0;
    check(M::U->sound(M::C, tone.c_str(), at, 10, 0.5f, 1, &sound) == KEROSENE_OK, "a sound of ours");
    nobodys(M::A, uint32_t(sound), "our sound's");
    mark(M::A, &m), unmark(M::A, m);
    nobodys(M::A, m, "one we removed");
    g.again = int(m);
    KeroMarker again = 0;
    check(mark(P::A, &again, 9) == KEROSENE_OK && again == m, "the game gives its number again");
    nobodys(M::A, m, "one the game gave to the partner");
    unmark(P::A, again), mark(M::A, &m);
    press(kSettings, "API Test"), frames(2), press(kSettings, "API Test"), frames(5);
    nobodys(M::A, m, "one from before we were switched off");
    g.again = int(m);
    check(mark(P::A, &again, 9) == KEROSENE_OK && again == m, "given again after the stop");
    nobodys(M::A, m, "the partner's now");
    P::U->clear(P::C);

    Made made = spawnCar(M::A);
    markOn(M::A, refOf(made), &m), markOn(P::A, refOf(made), &theirs);
    frames(60);
    check(g.markers.size() == 2, "on a car that's there they stay");
    g.made.clear(), frames(60);
    check(g.markers.empty(), "its car is gone: within about a second both are off the map", std::to_string(g.markers.size()));
    nobodys(M::A, m, "one whose car is gone");
    made = spawnCar(M::A);
    markOn(M::A, refOf(made), &m);
    check(moveTo(M::A, m, 44) == KEROSENE_OK && !g.markers.begin()->second.on.valid(), "moved: it lets go of its car");
    g.made.clear(), frames(60);
    check(g.markers.size() == 1 && g.markers.begin()->second.x == 44 && unmark(M::A, m) == KEROSENE_OK, "and stays when that one goes");
    made = spawnCar(M::A);
    markOn(M::A, refOf(made), &m), g.noMove = true;
    check(moveTo(M::A, m, 44) == KEROSENE_ERROR && look(M::A, m, 0, 0, 0) == KEROSENE_OK, "a move the game refuses: KEROSENE_ERROR, and it's still ours");
    g.made.clear(), g.noMove = false, frames(60);
    check(g.markers.empty(), "and it still goes with its car");
    g.keepsMarkers = 2, mark(M::A, &m);
    check(unmark(M::A, m) == KEROSENE_OK && g.markers.size() == 1, "one the game keeps at first");
    nobodys(M::A, m, "it isn't ours any more");
    frames(kTwoSeconds + 60);
    isBack("taken off a little later");
}
void testMarkerLooks() {
    both("what a marker looks like");
    const uint32_t styles[] = {VH_MARKER_WAYPOINT, VH_MARKER_FRIENDLY, VH_MARKER_OBJECTIVE, VH_MARKER_SAFEHOUSE};
    KeroMarker m = 0;
    for (uint32_t k = 0; k < 4; ++k) {
        check(mark(M::A, &m, 1, k) == KEROSENE_OK && g.markers[int(m)].style == styles[k] && unmark(M::A, m) == KEROSENE_OK, "at a place: kind " + std::to_string(k));
        check(markOn(M::A, refOf(car(0)), &m, k) == KEROSENE_OK && g.markers[int(m)].style == styles[k] && unmark(M::A, m) == KEROSENE_OK, "on a car: kind " + std::to_string(k));
    }
    for (uint32_t k : {4u, 0x80000000u, uint32_t(VH_MARKER_WAYPOINT)}) {
        m = 9;
        check(mark(M::A, &m, 1, k) == KEROSENE_BAD_ARG && !m && markOn(M::A, refOf(car(0)), &m, k) == KEROSENE_BAD_ARG && g.markers.empty(), "no such kind: " + std::to_string(k));
    }
    mark(M::A, &m, 1, KEROSENE_MARKER_KIND_ICON);
    Mark& it = g.markers[int(m)];
    const uint32_t colors[] = {0, VH_MARKER_COLOUR_RED, VH_MARKER_COLOUR_GREEN, VH_MARKER_COLOUR_LIGHT_BLUE, VH_MARKER_COLOUR_YELLOW, VH_MARKER_COLOUR_GOLD,
                               VH_MARKER_COLOUR_ORANGE, VH_MARKER_COLOUR_PURPLE, VH_MARKER_COLOUR_PINK, VH_MARKER_COLOUR_WHITE, VH_MARKER_COLOUR_GREY};
    for (uint32_t c = 11; c-- > 0;) check(look(M::A, m, 0, c + 1, 0) == KEROSENE_OK && it.color == colors[c], "color " + std::to_string(c + 1));
    const std::pair<const char*, uint32_t> icons[] = {{"attention", KEROSENE_MARKER_ICON_ATTENTION}, {"location_bank", KEROSENE_MARKER_ICON_BANK}, {"boat", KEROSENE_MARKER_ICON_BOAT}, {"car", KEROSENE_MARKER_ICON_CAR},
        {"cash", KEROSENE_MARKER_ICON_CASH}, {"garage", KEROSENE_MARKER_ICON_GARAGE}, {"house", KEROSENE_MARKER_ICON_HOUSE}, {"lock", KEROSENE_MARKER_ICON_LOCK}, {"plane", KEROSENE_MARKER_ICON_PLANE}, {"taxi", KEROSENE_MARKER_ICON_TAXI}};
    for (const auto& i : icons) check(i.second == util::joaat((std::string("blip_") + i.first).c_str()) && look(M::A, m, i.second, 0, 0) == KEROSENE_OK && it.icon == i.second, std::string("the icon ") + i.first);
    check(look(M::A, m, 0, 0, 10) == KEROSENE_OK && it.size == 10 && look(M::A, m, 0, 0, 0.001f) == KEROSENE_OK && it.size == 0.001f, "the ends of the size");
    look(M::A, m, KEROSENE_MARKER_ICON_CAR, KEROSENE_MARKER_COLOR_GOLD, 2);
    const std::string was = gameNow();
    check(look(M::A, m, 0, 0, 0) == KEROSENE_OK && gameNow() == was, "three zeros: nothing changes");
    for (float size : {-0.001f, 10.001f, NAN, INFINITY, -INFINITY}) check(look(M::A, m, KEROSENE_MARKER_ICON_BOAT, 0, size) == KEROSENE_BAD_ARG && gameNow() == was, "a size that isn't one: nothing changes, the icon neither", util::fmt("%g", size));
    check(look(M::A, m, KEROSENE_MARKER_ICON_BOAT, 12, 1) == KEROSENE_BAD_ARG && gameNow() == was, "nor with a color there isn't");
    check(moveTo(M::A, m, 60) == KEROSENE_OK && it.x == 60 && it.y == 5 && it.z == 6 && it.icon == KEROSENE_MARKER_ICON_CAR && it.color == VH_MARKER_COLOUR_GOLD && it.size == 2, "moved, it keeps its look");
    for (int part : {1, 2, 4}) {
        look(M::A, m, KEROSENE_MARKER_ICON_CAR, KEROSENE_MARKER_COLOR_GOLD, 2);
        g.refusesLook = part;
        check(look(M::A, m, KEROSENE_MARKER_ICON_TAXI, KEROSENE_MARKER_COLOR_RED, 3) == KEROSENE_ERROR && it.icon == (part == 1 ? KEROSENE_MARKER_ICON_CAR : KEROSENE_MARKER_ICON_TAXI) &&
              it.color == (part == 2 ? VH_MARKER_COLOUR_GOLD : VH_MARKER_COLOUR_RED) && it.size == (part == 4 ? 2 : 3), "one part refused: KEROSENE_ERROR, and the others are there", gameNow());
        g.refusesLook = 0;
    }
    unmark(M::A, m);
    g.noMarkers = true, m = 9;
    check(mark(M::A, &m) == KEROSENE_ERROR && !m && markOn(M::A, refOf(car(0)), &m) == KEROSENE_ERROR && undo::g_list.empty(), "the game makes none: KEROSENE_ERROR, no handle, nothing counted");
    g.noMarkers = false;
    isBack();
}

// ---- plates
std::string plateOf(const Api* a, const Ref& car, uint32_t capacity = 9, int32_t* r = nullptr) {
    char b[16] = "zzzzzzzzzzzzzzz";
    const int32_t is = a->vehicle_plate_get(a->context, car.data(), b, capacity);
    if (r) *r = is;
    check(strlen(b) < std::max(1u, capacity), "the text ends in its room");
    return is == KEROSENE_OK ? b : is == KEROSENE_NOT_FOUND && !*b ? "(none)" : util::fmt("(%d)", is);
}
Ref g_heard;
int32_t g_heardSet = -1;
void testPlates() {
    both("plates");
    const auto spawned = [](const char* text, int32_t* r) {  // in the same job as the spawn
        Ref c = {};
        inJobOf(M::A, 0, [&] {
            if (M::A->spawn_vehicle(M::C, util::joaat("buffalo"), 1, 2, 3, 0, c.data()) == KEROSENE_OK && text) *r = setPlate(M::A, c, text);
        });
        return c;
    };
    int32_t r = -1;
    const Ref c = spawned("ABC  123", &r);
    check(r == KEROSENE_OK && plateOf(M::A, c) == "ABC  123" && plateOf(P::A, c, 16) == "ABC  123", "set in the same job: in time", plateOf(M::A, c));
    g_logs.clear();
    check(setPlate(M::A, c, "OTHER") == KEROSENE_ERROR && plateOf(M::A, c) == "ABC  123", "a second time is refused, and the first stays");
    check(logged("addon kerosene.apitest: vehicle_plate_set was refused: a plate can only be set in the first second after the car is made") == 1, "and the log says why");
    const Ref bare = spawned(nullptr, &r);
    check(plateOf(M::A, bare) == "(none)", "just made, no text yet: KEROSENE_NOT_FOUND", plateOf(M::A, bare));
    frames(kTwoSeconds);
    check(plateOf(M::A, c) == "ABC  123" && plateOf(M::A, bare) == "XY4  20Z", "two seconds later: ours, and the game's own");
    g_logs.clear();
    int refused = 0;
    for (int i = 0; i < 1000; ++i) refused += setPlate(i & 1 ? M::A : P::A, bare, "TOO LATE") == KEROSENE_ERROR;
    check(refused == 1000 && plateOf(M::A, bare) == "XY4  20Z" && g_logs.size() == 1 && logged("addon kerosene.apitest.partner: vehicle_plate_set was refused") == 1, "too late: KEROSENE_ERROR a thousand times, and one line for each addon in all", std::to_string(g_logs.size()));
    struct Text { const char *set, *reads; };
    for (const Text& t : {Text{"abc 12z", "ABC 12Z"}, Text{"A", "A"}, Text{"12345678", "12345678"}, Text{" A", " A"}, Text{"A      ", "A"}, Text{"       B", "       B"}}) {
        const Ref one = spawned(t.set, &r);
        check(r == KEROSENE_OK && plateOf(M::A, one) == t.reads, std::string("\"") + t.set + "\"", plateOf(M::A, one));
    }
    const Ref clean = spawned(nullptr, &r);
    for (const char* bad : {"", " ", "        ", "         ", "123456789", "ABCDEFGH ", "AB-1", "AB\t1", "\xC3\x84", "A\x7F", "a.b"})
        check(setPlate(M::A, clean, bad) == KEROSENE_BAD_ARG && plateOf(M::A, clean) == "(none)", std::string("no plate: \"") + bad + "\"");
    check(setPlate(M::A, clean, "STILL OK") == KEROSENE_OK, "and after all of those a good one still goes in");
    for (uint32_t cap : {1u, 8u}) check(plateOf(M::A, c, cap, &r) == "(7)", "room for " + std::to_string(cap) + ": KEROSENE_LIMIT");
    char keep = 'k';
    check(M::A->vehicle_plate_get(M::C, c.data(), &keep, 0) == KEROSENE_LIMIT && keep == 'k', "no room at all: nothing is written");
    g.car[1].hasPlate = false;
    check(plateOf(M::A, refOf(car(1))) == "(none)" && setPlate(M::A, refOf(car(1)), "AB") == KEROSENE_ERROR, "a car without a plate");

    g_case = "switched off and on while the car is being made";
    size_t cars = g.made.size();
    g.whileMaking = [] { press(kSettings, "API Test"), press(kSettings, "API Test"); };
    press(kCars, "New Car with a Plate"), frames(5);
    check(g.made.size() == cars && text(kCars, "Its Plate") == "no car made yet" && !M::g_plateBusy, "the car is deleted again, and the page starts clean", text(kCars, "Its Plate"));
    press(kCars, "New Car with a Plate"), frames(5);
    check(g.made.size() == cars + 1, "and the next one is made");
    press(kCars, "Delete That Car"), frames(2);

    g_case = "a plate from the spawn event";
    g.announces = true, g_heardSet = -1;
    P::A->subscribe(P::C, KEROSENE_EVENT_ENTITY_SPAWNED, [](void*, const KeroEventV1* e) {
        const auto* d = static_cast<const KeroEntitySpawnedV1*>(e->data);
        g_heard = {d->entity[0], d->entity[1]}, g_heardSet = setPlate(P::A, g_heard, "HEARD");
    }, nullptr);
    const Ref theirs = spawned(nullptr, &r);
    check(g_heardSet == -1, "not told yet");
    frames(2);
    check(g_heard == theirs && g_heardSet == KEROSENE_OK && plateOf(M::A, theirs) == "HEARD", "a frame later another addon hears of the car, and is in time", std::to_string(g_heardSet));
    press(kSettings, "API Test"), press(kSettings, "API Test Partner");
    check(g.madeCar[c[0]].plate == "ABC  123" && g.madeCar[theirs[0]].plate == "HEARD   ", "a plate stays when its addon stops");
    check(!g.bad && !g.waits, "nothing ViceHook would have logged, and nothing waited", std::to_string(g.bad));
}

// ---- a ViceHook without some of it. The calls it hasn't got are null in this game: one that's made is a crash.
void testOldCars() {
    using F = vhx::Feature;
    both("a ViceHook without these calls");
    const Ref c = refOf(car(0));
    KeroMarker m = 0;
    char why[200];
    const char* const names[] = {"vehicle_handling", "vehicle_plate", "vehicle_siren_traffic", "marker", "marker_look"};
    for (const char* n : names) check(M::A->has_feature(M::C, n, why, sizeof why) == KEROSENE_FEATURE_YES && !*why, std::string("a new one: yes to ") + n, why);
    int yes = 0;
    for (const addons::Part& p : addons::kParts) yes += M::A->has_feature(M::C, p.name, nullptr, 0) == KEROSENE_FEATURE_YES;
    check(yes == 34 && M::A->has_feature(M::C, "game_alert", nullptr, 0) == KEROSENE_FEATURE_UNKNOWN, "to five messages, sound, the world, the picture and what came after them; nobody knows of the pop-up until it's tried", std::to_string(yes));
    g_oldViceHook = true;
    float v = 9, own = 9;
    int errors = 0;
    for (const Field& f : kFields) errors += setOn(M::A, c, f.field, f.low) == KEROSENE_ERROR;
    check(errors == int(std::size(kFields)) && readOn(M::A, c, KEROSENE_HANDLING_MASS, &v, &own) == KEROSENE_ERROR && !v && !own && resetOn(M::A, c) == KEROSENE_ERROR, "an old one: handling is KEROSENE_ERROR", std::to_string(errors));
    KeroMarker a = 9, b = 9;
    check(mark(M::A, &a) == KEROSENE_ERROR && !a && markOn(M::A, c, &b) == KEROSENE_ERROR && !b && moveTo(M::A, 5, 1) == KEROSENE_BAD_HANDLE && unmark(M::A, 5) == KEROSENE_BAD_HANDLE, "no markers");
    int32_t r = 0;
    plateOf(M::A, c, 9, &r);
    check(r == KEROSENE_ERROR && setPlate(M::A, c, "AB") == KEROSENE_ERROR && sirenOn(M::A, c, 1) == KEROSENE_ERROR && sirenOn(M::A, c, 0) == KEROSENE_ERROR, "nor plates nor siren traffic");
    check(setOn(M::A, c, KEROSENE_HANDLING_MASS, 1) == KEROSENE_BAD_ARG && setPlate(M::A, c, "") == KEROSENE_BAD_ARG, "a bad number is still a bad number");
    for (const char* n : names) check(M::A->has_feature(M::C, n, why, sizeof why) == KEROSENE_FEATURE_NO && has(why, "Needs a newer ViceHook"), std::string("no, and why, to ") + n, why);
    for (const char* press_ : kPagePresses) press(kCars, press_), frames(kTwoSeconds);
    check(carRows() == "?, ? | ?, ? | ?" && has(text(kCars, "Its Plate"), "NO: it wasn't set: Needs a newer ViceHook"), "the page says so", carRows() + " | " + text(kCars, "Its Plate"));
    check(undo::g_list.empty(), "nothing is counted");
    isBack();

    for (const F one : {F::Handling, F::Plates, F::SirenTraffic, F::MapMarkers, F::MapMarkerLooks}) {
        both("a ViceHook without one of them");
        g_say[one] = vhx::State::OldViceHook;
        for (const char* press_ : kPagePresses) press(kCars, press_), frames(2);
        check((g.car[0].mass != g.car[0].massStock) == (one != F::Handling) && g.car[0].siren == (one != F::SirenTraffic) && g.markers.size() == (one == F::MapMarkers ? 0u : 5u) &&
              (plateCar().plate == "API  001") == (one != F::Plates), "the others work", gameNow());
        if (one == F::MapMarkerLooks) mark(M::A, &m), check(look(M::A, m, KEROSENE_MARKER_ICON_CAR, 0, 0) == KEROSENE_ERROR && moveTo(M::A, m, 3) == KEROSENE_OK && unmark(M::A, m) == KEROSENE_OK, "a marker without a look still moves and goes");
        press(kSettings, "API Test");
        isBack();
    }

    both("a ViceHook with some fields");  // 0.22.0 has the weight only
    g.unknown = {VH_HANDLING_GEAR_COUNT, VH_HANDLING_GRIP};
    for (const auto& f : kStock) g.unknown.insert(f.first);
    check(M::A->has_feature(M::C, "vehicle_handling", why, sizeof why) == KEROSENE_FEATURE_YES, "has_feature still says yes");
    errors = 0;
    for (const Field& f : kFields) v = own = 9, errors += f.field != KEROSENE_HANDLING_MASS && setOn(M::A, c, f.field, f.low) == KEROSENE_ERROR && readOn(M::A, c, f.field, &v, &own) == KEROSENE_ERROR && !v && !own;
    check(errors == int(std::size(kFields)) - 1 && undo::g_list.empty() && !g.hookLines, "what it hasn't got: KEROSENE_ERROR, no place used, and no line from ViceHook", util::fmt("%d, %d lines", errors, g.hookLines));
    check(setOn(M::A, c, KEROSENE_HANDLING_MASS, 3000) == KEROSENE_OK && setOn(M::A, c, KEROSENE_HANDLING_GRIP, 0.5f) == KEROSENE_ERROR && g.car[0].mass == 3000, "the weight works, and stays when another field is refused");
    check(resetOn(M::A, c) == KEROSENE_OK, "reset");
    isBack();
    press(kCars, "Low Gears"), press(kCars, "Weak Brakes, Little Steering"), press(kCars, "Heavy, Little Grip");
    check(g.car[0].mass == 4680, "the page changes what it can", carRows());
    press(kCars, "Put the Car Back"), press(kUndoPage, "Change One of Everything");
    check(has(text(kUndoPage, "Couldn't Change"), "the car's grip (this car or this ViceHook hasn't got it)"), "and Undo Test names the rest", text(kUndoPage, "Couldn't Change"));
    g.unknown = {VH_HANDLING_BRAKE_BIAS};  // 0.29.2
    check(setOn(M::A, c, KEROSENE_HANDLING_BRAKE_BALANCE, 0.5f) == KEROSENE_ERROR && setOn(M::A, c, KEROSENE_HANDLING_BRAKES, 0.5f) == KEROSENE_OK, "without the brakes' balance");
    press(kSettings, "API Test");
    isBack();
}

// ---- each button of Cars and Markers
std::string said() { for (size_t i = g_logs.size(); i-- > 0;) if (has(g_logs[i], "notice: ")) return g_logs[i].substr(8); return "(nothing)"; }
std::string pressedOn(const char* page, const char* row) { frames(25), g_logs.clear(), press(page, row), frames(3); return said(); }  // an addon's next notice shows 0.4 s after its last
std::string pressed(const char* row) { return pressedOn(kCars, row); }
void testCarsPage() {
    for (const bool inside : {true, false}) {
        both(inside ? "Cars and Markers, in a car" : "Cars and Markers, next to one");
        g.inCar = inside;
        g_start = gameNow();
        Car& c = g.car[inside ? 0 : 1];
        const int number = inside ? 1 : 2;
        const auto isNear = [](float a, float b) { return fabsf(a - b) < 0.001f; };
        for (int twice = 0; twice < 2; ++twice) {
            check(has(pressed("Weak Brakes, Little Steering"), "brakes and handbrake x0.2, steering x0.4") && isNear(c.rest[VH_HANDLING_BRAKE_FORCE], 0.09f) && isNear(c.rest[VH_HANDLING_HANDBRAKE_FORCE], 0.1f) && isNear(c.rest[VH_HANDLING_STEERING_LOCK], 0.294f), "weak brakes, and twice is the same", said());
            check(has(pressed("Heavy, Little Grip"), "weight x3, grip x0.4") && isNear(c.mass, 3 * c.massStock) && isNear(c.grip[0], 0.4f * c.gripStock[0]) && c.grip[3] == c.grip[0], "heavy", said());
            check(has(pressed("Low Gears"), "6 forward gears x0.6") && isNear(c.rest[VH_HANDLING_GEAR_RATIO(1)], 1.416f) && isNear(c.rest[VH_HANDLING_GEAR_RATIO(6)], 0.348f) && c.rest[VH_HANDLING_GEAR_RATIO(0)] == -3.06f, "low gears, reverse as it was", said());
        }
        frames(20);
        check(carRows() == util::fmt("%.0f kg, %.2f | 0.09, 0.29 | 1.42", c.mass, c.grip[0]), "its rows read the car", carRows());
        check(has(pressed("Traffic Stops for This Car"), "on: traffic should stop") && c.siren && has(pressed("Traffic Stops for This Car"), "off again") && !c.siren && has(pressed("Traffic Stops for This Car"), "on:") && c.siren, "the switch", said());
        check(has(pressedOn(kUndoPage, "Change One of Everything"), "first press Put the Car Back") && !M::g_before.on, "Undo Test waits until the page's car is back", said());
        check(has(answer(), "not started: on Cars and Markers, first press Put the Car Back"), "and the page says why", answer());
        check(has(pressed("Put the Car Back"), "1 car put back"), "put back", said());
        isBack("put back");
        check(has(pressed("Put the Car Back"), "nothing on this page is changed"), "nothing to put back", said());

        check(has(pressed("Next Look"), "first press") && has(pressed("Move Them"), "first press") && has(pressed("Remove the Markers"), "no markers from this page"), "no markers yet", said());
        for (int twice = 0; twice < 2; ++twice) check(has(pressed("Put Four Markers Around Me"), "4 of 4 markers are on") && g.markers.size() == 4, "four, and twice is still four", said());
        const auto around = [&](float far_) {
            const float want[4][2] = {{10, 20 + far_}, {10 + far_, 20}, {10, 20 - far_}, {10 - far_, 20}};
            int good = 0;
            for (int i = 0; i < 4; ++i) { const Mark& k = g.markers[int(M::g_around[i])]; good += k.x == want[i][0] && k.y == want[i][1]; }
            return good == 4;
        };
        check(around(60) && g.markers[int(M::g_around[3])].icon == KEROSENE_MARKER_ICON_BANK, "north, east, south and west, and the west one a bank", gameNow());
        for (int twice = 0; twice < 2; ++twice) check(has(pressed("Put One on the Car"), "an orange car icon is on the car") && g.markers.size() == 5, "one on the car", said());
        const Mark& on = g.markers[int(M::g_onCar)];
        check(on.on.a == uint64_t(number) && on.icon == KEROSENE_MARKER_ICON_CAR && on.color == VH_MARKER_COLOUR_ORANGE && text(kCars, "Markers") == "5 on", "on this one", gameNow());
        check(has(pressed("Move Them"), "4 moved, now 120 m") && around(120) && on.on.a == uint64_t(number), "moved, but not the car's", said());
        for (int i = 1; i <= 6; ++i) check(has(pressed("Next Look"), util::fmt("look %d of 6", i)) && on.size == (i == 6 ? 2 : 1), "look " + std::to_string(i), said());
        check(on.icon == KEROSENE_MARKER_ICON_LOCK && on.color == VH_MARKER_COLOUR_PURPLE && g.markers[int(M::g_around[3])].size == 2 && !g.markers[int(M::g_around[0])].icon, "the last look, on the bank and the car icon only", gameNow());
        check(has(pressed("Remove the Markers"), "5 markers removed") && text(kCars, "Markers") == "none", "removed", said());
        isBack("removed");

        check(has(pressed("Delete That Car"), "there is no car from this page"), "no car yet", said());
        check(has(pressed("New Car with a Plate"), "the car is there. Look at its plate"), "a car with a plate", said());
        frames(kTwoSeconds + 10);
        check(text(kCars, "Its Plate") == "API  001: right" && plateCar().plate == "API  001", "its plate is right", text(kCars, "Its Plate"));
        check(has(pressed("New Car with a Plate"), "the car is there") && g.made.size() == 1, "another: the first is deleted");
        KeroMarker m = 0;
        markOn(M::A, {g.made.begin()->first, 0x3ADE}, &m);
        check(has(pressed("Delete That Car"), "the car is deleted") && g.made.empty(), "deleted", said());
        frames(60);
        isBack("its marker went with it");
    }
    both("Cars and Markers, no car");
    g.inCar = g.car[0].there = g.car[1].there = false;
    g_start = gameNow();
    for (const char* b : {"Weak Brakes, Little Steering", "Heavy, Little Grip", "Low Gears", "Traffic Stops for This Car", "Put One on the Car"}) check(has(pressed(b), "no car nearby"), std::string("no car for ") + b, said());
    check(has(pressed("Put the Car Back"), "nothing on this page is changed") && carRows().rfind("no car | ", 0) == 0, "nothing changed", carRows());
    isBack();
    pressed("Put Four Markers Around Me"), pressed("New Car with a Plate");
    check(g.markers.size() == 4 && g.made.size() == 1, "markers and a new car need none");

    both("the car goes while the page has it changed");
    pressed("Heavy, Little Grip"), pressed("Traffic Stops for This Car"), pressed("Put One on the Car");
    g.car[0].there = false, g.inCar = false;
    frames(60);
    check(has(pressed("Traffic Stops for This Car"), "off: that car is gone") && has(pressed("Put the Car Back"), "0 cars put back, 1 gone") && has(pressed("Remove the Markers"), "no markers from this page"), "it says so", said());
    check(g.markers.empty() && undo::g_list.empty() && !g.bad, "and nothing is left");

    both("Undo Test's changes are on");
    change();
    const std::string was = gameNow();
    for (const char* b : {"Weak Brakes, Little Steering", "Heavy, Little Grip", "Low Gears", "Traffic Stops for This Car"}) check(has(pressed(b), "first press Undo It Myself on Undo Test") && gameNow() == was, std::string("the page leaves the car alone: ") + b, said());
    check(has(text(kUndoPage, "What Is On Now"), "15 changes"), "how many are on", text(kUndoPage, "What Is On Now"));

    both("a loading screen while a car is changed");
    const Ref kept = refOf(spawnCar(M::A));
    Car& it = carAt(kept);
    setOn(M::A, kept, KEROSENE_HANDLING_MASS, 3000), sirenOn(M::A, kept, 1);
    g.loading = true, frames(kTwoSeconds), g.loading = false, frames(5);
    press(kSettings, "API Test");
    check(it.mass == it.massStock && !it.siren, "still there after it: a stop puts it back", gameNow());

    // The partner's still on when we undo ours: the answer waits, and a marker from the page doesn't stop it for good
    both("Is the Game Back?, with a marker button in between");
    change(), partnerToo();
    press(kUndoPage, "Undo It Myself");
    frames(kAnswer);
    check(has(answer(), "waiting: the partner's changes"), "it waits for the partner", answer());
    pressed("Put Four Markers Around Me");
    press(kUndoPage, "Stop the Partner's Changes");
    frames(kAnswer);
    check(has(answer(), "waiting: changes from Cars and Markers or Limits Test are on"), "then for the page's markers", answer());
    pressed("Remove the Markers");
    frames(kAnswer);
    check(answer().rfind("yes, 9 of 9 back", 0) == 0, "and it comes to its answer", answer());
    isBack();
}

// ============================================================================================
//  has_feature
// ============================================================================================
void apiTestFeatures(const char* name) {
    M::g_res.clear(), M::g_pass = M::g_fail = M::g_skip = 0;
    M::testFeatures();
    std::string bad;
    for (const auto& r : M::g_res) if (r.status == "FAIL") bad += "\n      " + r.name + " (" + r.detail + ")";
    check(!M::g_fail && M::g_pass == int(std::size(M::kFeatures)) + 5, std::string("API Test's own checks: ") + name, std::to_string(M::g_pass) + " passed" + bad);
}
void testFeatures() {
    using vhx::Feature;
    using vhx::State;
    constexpr int NO = KEROSENE_FEATURE_NO, YES = KEROSENE_FEATURE_YES, UNKNOWN = KEROSENE_FEATURE_UNKNOWN;
    const std::string newer = "This Aerosine can't do this yet: a newer one is needed.", tryIt = "Aerosine can't tell if this works here until it's tried.";
    both("has_feature");

    std::set<std::string> names;
    int wrong = 0;
    check(std::size(addons::kParts) == std::size(M::kFeatures), "API Test knows as many names");
    for (size_t i = 0; i < std::size(addons::kParts); ++i) {
        const std::string n = addons::kParts[i].name;
        wrong += !names.insert(n).second || n.size() > 63 || n.find_first_not_of("abcdefghijklmnopqrstuvwxyz_") != std::string::npos || n != M::kFeatures[i].name;
    }
    check(!wrong, "each name once, a-z and _, and the same in API Test");

    // What's behind each, by hand: a wrong feature in kParts would be a wrong yes
    using F = Feature;
    const std::map<std::string, std::set<F>> behind = {
        {"vehicle_handling", {F::Handling}}, {"vehicle_plate", {F::Plates}}, {"vehicle_siren_traffic", {F::SirenTraffic}},
        {"marker", {F::MapMarkers}}, {"marker_look", {F::MapMarkers, F::MapMarkerLooks}}, {"game_objective", {F::Objectives}},
        {"game_hint", {F::Hints}}, {"game_subtitle", {F::Subtitles}}, {"game_notice", {F::Notices}}, {"game_prompt", {F::Prompts}},
        {"game_alert", {F::Alerts}}, {"sound", {F::WorldSounds}}, {"radio_station", {F::Radio}}, {"world_list", {F::WorldList}},
        {"entity_owner", {F::EntityOwners}}, {"spawn_budget", {F::SpawnCounts}}, {"picture_preset", {F::PicturePresets}},
        {"picture_value", {F::PictureValues}}, {"ped_body", {F::Bodies}}, {"ped_bone_turn", {F::BoneTurn}}, {"ped_bone_move", {F::BoneMove}},
        {"ped_worn", {F::WornPieces}}, {"ped_worn_equip", {F::WornEquip}}, {"game_value", {F::GameValues}},
        {"phone_app", {F::PhoneApps, F::PhoneScreens}}, {"weapon_give", {F::GiveWeapons}}, {"weapon_ammo", {F::Ammo}},
        {"weapon_stat", {F::WeaponStats}}, {"wheel_item", {F::WheelItems}}, {"screenshot", {F::Screenshots}}, {"draw_gradient", {F::Gradients}},
        {"draw_image_part", {F::ImageParts}}, {"wheel_item_chosen", {F::WheelItems}}, {"phone_select", {F::PhoneChoices}}, {"ped_dressed", {F::PedsDressed}},
        {"money", {F::Money}}, {"item_give", {F::Items}}, {"item_count", {F::ItemCounts}}, {"shop_item", {F::Shops}},
        {"catalog", {F::Catalogs}}, {"thumbnail", {F::Thumbnails}}, {"texture_replace", {F::Textures}}};
    check(behind.size() == std::size(addons::kParts), "as many by hand");
    for (const addons::Part& p : addons::kParts) {
        std::set<F> has;
        for (const F f : {p.needs, p.also}) if (f != addons::kNoFeature) has.insert(f);
        check(behind.count(p.name) && behind.at(p.name) == has, std::string(p.name) + ": the right ViceHook features");
    }
    // A yes means the call can be called: every call in the table is set
    const auto* slot = reinterpret_cast<void* const*>(&M::A->has_feature);
    const auto* first = reinterpret_cast<void* const*>(&M::A->menu_create);
    const auto* end = reinterpret_cast<void* const*>(reinterpret_cast<const char*>(M::A) + sizeof(KeroseneApiV1));
    wrong = 0;
    for (const auto* at = first; at < end; ++at) wrong += !*at;
    check(!wrong && first < slot && end > slot, "no call in the table is empty (fillApi)", std::to_string(wrong));

    // ViceHook's half, for every name
    for (const addons::Part& p : addons::kParts) {
        std::string why;
        const bool none = p.needs == addons::kNoFeature || p.needs == Feature::Alerts;
        check(addons::viceHookSays(p, &why) == (none ? UNKNOWN : YES) && why == (none ? tryIt : ""), std::string(p.name) + ": ready", why);
        for (const Feature f : {p.needs, p.also}) {
            if (f == addons::kNoFeature) continue;
            for (const State s : {State::OldViceHook, State::NotThisGame}) {
                g_say[f] = s, g_unsure = {f}, why.clear();
                check(addons::viceHookSays(p, &why) == NO && why == vhx::why(f) && !why.empty(), std::string(p.name) + ": off, with that reason", why);
            }
            g_say.clear(), why.clear();
            check(addons::viceHookSays(p, &why) == UNKNOWN && why == tryIt && addons::viceHookSays(p, nullptr) == UNKNOWN, std::string(p.name) + ": not sure is unknown", why);
            g_unsure.clear();
        }
    }

    // The whole answer: a yes only when Kerosene has the calls
    const auto answer = [](const addons::Part* p) { std::string why; const int is = addons::featureAnswer(p, &why); return std::to_string(is) + why; };
    addons::Part here{"x", true, Feature::Plates}, gone{"x", false, Feature::Plates}, event{"x", true};
    check(answer(&here) == "1" && answer(&gone) == "0" + newer && answer(&event) == "2" + tryIt && answer(nullptr) == "0" + newer, "yes, not in Kerosene, unknown, no such name");
    g_say[Feature::Plates] = State::OldViceHook;
    check(answer(&here) == "0" + vhx::why(Feature::Plates) && answer(&gone) == "0" + newer, "ViceHook too old: its reason, but only when Kerosene has the calls");
    g_say.clear();
    // `here` follows the header: what CALLS sees
#define CALLS(...) addons::inTable([](auto& t) -> decltype(void((__VA_ARGS__))) {})
    static_assert(CALLS(t.get_game_dir) && CALLS(t.get_game_dir, t.has_feature) && !CALLS(t.no_such_call) && !CALLS(t.get_game_dir, t.no_such_call), "a row is there once all of its calls are");
#undef CALLS

    // The call itself
    char why[300];
    for (const addons::Part& p : addons::kParts) {
        const std::string want = answer(&p);
        const int is = M::A->has_feature(M::C, p.name, why, sizeof why);
        check(std::to_string(is) + why == want && M::A->has_feature(M::C, p.name, nullptr, 0) == is, std::string(p.name) + ": the call says the same", why);
    }
    const std::string kLong(5000, 'm');
    g_logs.clear();
    for (const char* n : {static_cast<const char*>(nullptr), "", "Marker", "marker ", "markers", "marker_add", "100%s%n", kLong.c_str()})
        for (int i = 0; i < 100; ++i) check(M::A->has_feature(M::C, n, why, sizeof why) == NO && why == newer, "a name it doesn't know: no", why);
    check(logged("addon kerosene.apitest: has_feature: this Aerosine has nothing called \"Marker\"") == 1 && g_logs.size() == 7, "each logged once", std::to_string(g_logs.size()));
    // The name and the reason in one buffer: the log shows which name was read
    g_logs.clear();
    for (const addons::Part& p : addons::kParts) {
        snprintf(why, sizeof why, "%s", p.name);
        const int is = M::A->has_feature(M::C, why, why, sizeof why);
        check(std::to_string(is) + why == answer(&p), std::string(p.name) + ": one buffer for both", why);
    }
    snprintf(why, sizeof why, "one_buffer");
    check(M::A->has_feature(M::C, why, why, sizeof why) == NO && why == newer && g_logs.size() == 1 && logged("addon kerosene.apitest: has_feature: this Aerosine has nothing called \"one_buffer\"") == 1, "one buffer: the name is read first", std::to_string(g_logs.size()));
    g_logs.clear();
    for (int i = 0; i < 1000; ++i) M::A->has_feature(M::C, ("junk" + std::to_string(i)).c_str(), nullptr, 0);
    check(g_logs.size() < 64, "and not without end", std::to_string(g_logs.size()));
    int junk = 0;
    strcpy(why, "zz");
    check(M::A->has_feature(nullptr, "marker", why, sizeof why) == NO && !*why, "no context");
    strcpy(why, "zz");
    check(M::A->has_feature(&junk, "marker", why, sizeof why) == NO && !*why, "somebody else's context");

    // Every size of buffer, with a reason of three-byte characters
    addons::Addon* a = addons::byContext(M::C);
    g_reason = "\xE6\xAD\xA4\xE5\x8A\x9F\xE8\x83\xBD a \xE9\x9C\x80\xE8\xA6\x81";
    wrong = 0;
    for (uint32_t cap = 0; cap <= g_reason.size() + 4; ++cap) {
        memset(why, 'x', sizeof why);
        M::A->has_feature(M::C, "nothing", why, cap);  // always a no with a reason
        if (!cap) { wrong += why[0] != 'x'; continue; }
        const size_t n = strnlen(why, cap);
        wrong += n >= cap || why[cap] != 'x' || g_reason.compare(0, n, why) || (n < g_reason.size() && (uint8_t(g_reason[n]) & 0xC0) == 0x80) || (cap > g_reason.size() && n != g_reason.size());
    }
    g_reason.clear();
    check(!wrong && a, "every size: ended in time, no character cut in two", std::to_string(wrong));

    // The test addon's page and checks
    const char* const kPage = "API Test: What Works Here";
    const int all = int(std::size(addons::kParts));
    apiTestFeatures("all ready");
    // What the page should say follows from which calls are in the header by now
    const auto row = [&](const char* n) {
        const addons::Part* p = addons::partOf(n);
        std::string why;
        const int is = addons::viceHookSays(*p, &why);
        return p->here ? is == YES ? std::string("yes") : (is == NO ? "no: " : "unknown: ") + why
               : !M::U ? "no: " + newer : is == NO ? "no: " + why : std::string("not in Kerosene yet; ViceHook: ") + (is == YES ? "yes" : "unknown");
    };
    const auto counts = [&] {
        int n[3] = {};
        for (const addons::Part& p : addons::kParts) ++n[addons::featureAnswer(&p, nullptr)];
        return M::F("%d yes, %d no, %d unknown", n[YES], n[NO], n[UNKNOWN]);
    };
    check(text(kPage, "Has Feature Says") == counts() && text(kPage, "ViceHook Says") == M::F("%d yes, 0 no, 1 unknown", all - 1), "the counts", text(kPage, "ViceHook Says"));
    check(text(kPage, "marker") == row("marker") && text(kPage, "ped_dressed") == row("ped_dressed"), "a row", text(kPage, "marker"));
    g_oldViceHook = true;
    apiTestFeatures("an older ViceHook");
    check(text(kPage, "marker") == row("marker") && has(row("marker"), "Needs a newer ViceHook"), "a row that's off", text(kPage, "marker"));
    g_oldViceHook = false;
    const auto* door = M::U;
    M::U = nullptr;
    apiTestFeatures("without the test door");
    check(text(kPage, "marker") == row("marker"), "a row without it", text(kPage, "marker"));
    M::U = door;
    void* const was = M::C;
    press(kSettings, "API Test");
    frames(5);
    strcpy(why, "zz");
    check(door && P::A->has_feature(was, "marker", why, sizeof why) == NO && !*why, "switched off: no, and nothing in the buffer");
}

// ============================================================================================
//  Run All Automatic Tests: its undo checks
// ============================================================================================
void automatic(const char* name, int passes, int skips, void (*prepare)() = [] {}) {
    both(name);
    prepare();
    Ped person;
    game::make(KEROSENE_ENTITY_PED, &person);  // somebody to dress
    frames(5);
    g_start = gameNow();
    M::g_res.clear(), M::g_pass = M::g_fail = M::g_skip = 0;
    M::setStage(M::UNDO);
    for (int i = 0; i < 4000 && M::g_stage != M::FOLDER; ++i) frame();
    check(M::g_stage == M::FOLDER, "it gets to its end");
    M::g_stage = M::DONE;
    std::string bad;
    for (const auto& r : M::g_res) if (r.status == "FAIL") bad += "\n      " + r.name + " (" + r.detail + ")";
    check(!M::g_fail && M::g_pass >= passes && M::g_skip == skips, "the undo checks pass", util::fmt("%d passed, %d failed, %d skipped", M::g_pass, M::g_fail, M::g_skip) + bad);
    printf("automatic undo checks, %s: %d passed, %d failed, %d skipped\n", name, M::g_pass, M::g_fail, M::g_skip);
    isBack("after them");
}
void testAutomatic() {
    automatic("a share of all the tiles", 139, 1, [] { setNumber("Phone Tiles Per Addon", 14); });
    automatic("in a car", 140, 0);
    automatic("on foot", 139, 1, [] { g.inCar = false; });
    automatic("no car", 116, 6, [] { g.inCar = g.car[0].there = g.car[1].there = false; });
    automatic("no partner", 133, 3, [] { press(kSettings, "API Test Partner"); });
    automatic("Rain on", 140, 0, [] { undo::Value v; v.u = util::joaat("rain"), v.f[0] = 1; undo::set(undo::kKerosene, undo::picturePreset(), v); });
    automatic("in a mission", 135, 1, [] { g.mod = kMission; });
    automatic("an older ViceHook", 22, 39, [] { g_oldViceHook = true; });
    automatic("a boat", 138, 1, [] { g.car[0].wheels = g.car[1].wheels = false, g.car[0].gears = g.car[1].gears = 0; });
    automatic("a share of three markers", 133, 1, [] { setNumber("Map Markers Per Addon", 3); });
    automatic("a share of one car", 140, 0, [] { setNumber("Changed Cars Per Addon", 1); });
}

// examples\\api-test-addon\\old_addon.cpp, built with the header of each old API and loaded as Kerosene loads any .asi.
HMODULE g_old[3];
void buildOldAddons() {
    g_case = "old addons";
    const std::wstring dir = g_dir + L"build\\", from = L"examples\\api-test-addon\\";
    std::filesystem::create_directories(dir);
    for (int i = 0; i < 3; ++i) {
        const std::wstring n = std::to_wstring(i + 1), out = dir + L"APITestOld" + n + L".asi";
        _wsystem((L"cl /nologo /std:c++17 /EHsc /MT /LD /utf-8 /W4 /WX /DOLD_ADDS_DATA /I" + from + L"old_api\\1." + n + L" " + from + L"old_addon.cpp /Fo\"" + dir + n + L".obj\" /Fe\"" + out +
                  L"\" /link /NOLOGO > \"" + dir + n + L".log\" 2>&1").c_str());
        check((g_old[i] = LoadLibraryW(out.c_str())) != nullptr, "the addon for 1." + std::to_string(i + 1) + " builds (run this in the repo's folder, with cl in PATH) and loads");
    }
}
// The whole row, twice, as the player presses it.
void testWholeRow() {
    buildOldAddons();
    fresh("Run All Automatic Tests");
    addons::scanBegin();
    check(loadPartner() && loadMain(), "both addons load");
    for (int i = 0; i < 3; ++i) if (g_old[i]) addons::found(g_old[i], L"x\\APITestOld" + std::to_wstring(i + 1) + L".asi");
    addons::scanEnd();
    Ped person;
    game::make(KEROSENE_ENTITY_PED, &person);  // somebody to dress
    frames(5);
    M::g_commands = [] { return hud::g_rec ? int(hud::g_rec->cmds.size()) : 0; };
    for (int run = 0; run < 2; ++run) {
        const auto t0 = std::chrono::steady_clock::now();
        press("API Test", "Run All Automatic Tests");
        double worst = 0;
        int worstStage = 0, n = 0;
        for (; n < 3000 && M::g_stage != M::DONE; ++n) {
            const int st = M::g_stage;
            const auto t = std::chrono::steady_clock::now();
            frame();
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count();
            if (ms > worst) worst = ms, worstStage = st;
        }
        std::string bad;
        for (const auto& r : M::g_res) if (r.status == "FAIL" || r.status == "SKIP") bad += "\n      " + r.status + " [" + r.section + "] " + r.name + " (" + r.detail + ")";
        check(M::g_stage == M::DONE && !M::g_fail && M::g_skip == run, "the whole run passes, with nothing skipped but the second crash", bad);
        printf("the whole run: %s, %d frames, %.0f ms, worst frame %.1f ms in stage %d%s\n", M::g_lastRun.c_str(), n, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count(), worst, worstStage, bad.c_str());
    }
}

// Presses the row and waits for the end. The failures, in words.
std::string wholeRow() {
    press("API Test", "Run All Automatic Tests");
    for (int n = 0; n < 6000 && M::g_stage != M::DONE; ++n) frame();
    std::string bad = M::g_stage == M::DONE ? "" : "never finished";
    for (const auto& r : M::g_res) if (r.status == "FAIL") bad += "\n      [" + r.section + "] " + r.name + " (" + r.detail + ")";
    return bad;
}
void testRowAgain() {
    g_case = "the row again";
    for (const char* n : {"API Test 1.1", "API Test 1.2", "API Test 1.3"}) press(kSettings, n), frames(2), press(kSettings, n);
    frames(5);
    std::string bad = wholeRow();
    check(bad.empty(), "the old addons switched off and on again", bad);
    press(kSettings, "API Test Partner");
    frames(5);
    bad = wholeRow();
    check(bad.empty(), "the partner switched off", bad);
    press(kSettings, "API Test 1.2");
    frames(5);
    bad = wholeRow();
    int off = 0;
    for (const auto& r : M::g_res) off += r.status == "SKIP" && has(r.detail, "switched off in Addon Settings");
    check(bad.empty() && off == 1, "an old addon that's off is skipped, not failed", bad);

    // A call that crashes: in a section, in the widget's own checks and in the table. The run must end, and say so.
    auto* t = const_cast<KeroseneApiV1*>(M::A);
    const auto key = t->model_key;
    const auto arc = t->draw_arc;
    t->model_key = [](void*, const char*) -> uint64_t { return *static_cast<volatile uint64_t*>(nullptr); };
    t->draw_arc = [](void*, float, float, float, float, float, float, uint32_t) { *static_cast<volatile int*>(nullptr) = 1; };
    wholeRow();
    std::string crashed;
    for (const auto& r : M::g_res) if (r.status == "FAIL" && has(r.detail, "CRASHED")) crashed += r.section + ": " + r.name + "; ";
    check(M::g_stage == M::DONE && has(crashed, "Pages, rows and the rest (1.0 to 1.2): the rest of this section") && has(crashed, "Every call with bad input: model_key") &&
          has(crashed, "Every call with bad input: draw_arc") && has(crashed, "Drawing inside a widget: the rest of the drawing checks"), "a crash is a failure wherever it is", crashed);
    t->model_key = nullptr, t->draw_arc = arc;
    M::g_res.clear(), M::g_fail = 0, M::makeHandles(), M::runBadCalls(0, M::TICK, 1e9), M::dropHandles();
    check(M::g_fail >= 1 && has(M::g_res[0].detail + [] { std::string s; for (const auto& r : M::g_res) s += r.detail; return s; }(), "fillApi doesn't set it"), "a call that isn't in the table says so");
    t->model_key = key;
}

// What the test addon can't see for itself, or may not do to a player: what a row shows after a call, and Kerosene's lists.
void testCalls() {
    both("what the calls do");
    const char* const page = "API Test: Scratch";
    const KeroMenu m = M::g_scratch;
    const auto A = M::A;
    void* const C = M::C;
    const auto row = [&](const char* label) { ui::Item* it = rowOf(page, label); check(it != nullptr, std::string("the row ") + label); return it; };
    const KeroItem f = A->add_float(C, m, "f", "", NAN, 1, 2, 0.5f, "%f", nullptr, nullptr), i = A->add_int(C, m, "i", "", 50, 0, 9, 1, "%d", nullptr, nullptr);
    A->add_float(C, m, "endless", "", 3, -INFINITY, INFINITY, 1, "%f", nullptr, nullptr);
    if (const auto r = row("f")) check(*r->f == 1, "a float row that starts as not a number starts at the least", util::fmt("%f", *r->f));
    if (const auto r = row("endless")) check(std::isfinite(r->fmin) && std::isfinite(r->fmax) && *r->f == 3, "an endless range has ends");
    if (const auto r = row("i")) check(*r->i == 9, "a number past the most starts at the most");
    A->item_set_float(C, f, 1.5f), A->item_set_float(C, f, NAN), A->item_set_int(C, i, -5);
    if (const auto r = row("f")) check(*r->f == 1.5f, "item_set_float with not a number changes nothing", util::fmt("%f", *r->f));
    if (const auto r = row("i")) check(*r->i == 0, "item_set_int below the least: the least");
    A->item_set_label(C, i, std::string(5000, '\x80').c_str());
    bool found = false;
    rowOf(page, "f");
    for (ui::Menu& pg : ui::g_pages) if (pg.title == page) for (ui::Item& it : pg.items) if (it.label.size() > 20) found = it.label.size() <= 4 * KEROSENE_MAX_LABEL;
    check(found, "a label that isn't UTF-8 is cut too");
    KeroItem last = 0;
    for (int n = 0; n < 300; ++n) A->menu_clear(C, m), last = A->add_action(C, m, "x", "", nullptr, nullptr);
    check(A->item_set_label(C, last, "x") == KEROSENE_OK, "after 300 menu_clear calls a new row's handle works");
    int back = 0;
    for (int n = 300; n < 1400 && !back; ++n) {
        if (A->item_set_label(C, f, "x") != KEROSENE_BAD_HANDLE) back = n;
        A->menu_clear(C, m), A->add_action(C, m, "x", "", nullptr, nullptr);
    }
    check(!back, "and an old one never works again", std::to_string(back));

    static int32_t nowhere;
    nowhere = -1;
    A->post_job(C, "x", [](void*) { nowhere = M::A->spawn_vehicle(M::C, util::joaat("buffalo"), 0, 0, 0, 0, nullptr); }, nullptr);
    frame();
    check(nowhere == KEROSENE_BAD_ARG && !g.creates, "a good car with nowhere to put its handle isn't made", std::to_string(nowhere));
    nowhere = 0;
    A->post_job(C, "x", [](void*) {
        for (int at = 0; at < 4; ++at)
            for (float bad : {NAN, INFINITY, -INFINITY, 100001.f}) {
                float v[4] = {0, 0, 0, 0};
                v[at] = bad;
                uint64_t e[2];
                nowhere += M::A->spawn_vehicle(M::C, util::joaat("buffalo"), v[0], v[1], v[2], v[3], e) == KEROSENE_BAD_ARG;
            }
    }, nullptr);
    frame();
    check(nowhere == 16 && !g.creates, "nor a good car at a place or heading that isn't one", std::to_string(nowhere));

    // As many as there may be, and not one more
    const auto upTo = [&](const char* what, int most, auto one) {
        int n = 0;
        while (n < 20000 && one()) ++n;
        check(n == most, std::string("no more than its share: ") + what, util::fmt("%d of %d", n, most));
    };
    A->menu_clear(C, m);
    upTo("rows", addons::g_cfg.maxItems, [&] { return A->add_action(C, m, "x", "", nullptr, nullptr) != 0; });
    A->menu_clear(C, m);
    upTo("jobs", addons::g_cfg.jobCap, [&] { return A->post_job(C, "x", [](void*) {}, nullptr) == KEROSENE_OK; });
    check(A->post_job(C, "x", [](void*) {}, nullptr) == KEROSENE_QUEUE_FULL, "and it says the queue is full");
    frames(60);

    check(addons::dataLines(0).empty() && addons::dataLines(2).empty() && addons::dataLines(3).empty(), "nothing in the lists yet");
    for (const char* bad : {" ", "#x", " #x"}) check(A->add_data(C, 2, "x", bad, 1) == KEROSENE_BAD_ARG, std::string("a scenario called \"") + bad + "\" is refused");
    check(A->add_data(C, 0, "#x", "buffalo", 1) == KEROSENE_BAD_ARG && A->add_data(C, 0, "x", " ", 1) == KEROSENE_BAD_ARG, "so is a group that starts with #, and a blank vehicle");
    check(A->add_location(C, "x", 100001, 0, 0, "", "", "") == KEROSENE_BAD_ARG && A->add_location(C, " ", 0, 0, 0, "", "", "") == KEROSENE_BAD_ARG, "a place off any map, or without a name");
    check(A->add_data(C, 0, nullptr, "#1 car", 7) == KEROSENE_OK && A->add_data(C, 2, nullptr, "Sit", 5) == KEROSENE_OK && A->add_location(C, "Here", 1, 2, 3, nullptr, nullptr, nullptr) == KEROSENE_OK, "good ones are taken");
    const auto v = addons::dataLines(0), w = addons::dataLines(2), l = addons::dataLines(3);
    check(v.size() == 1 && has(v[0], "API Test: Other|#1 car|0x") && w.size() == 1 && has(w[0], "Sit|0x5") && l.size() == 1 && has(l[0], "|1.00|2.00|3.00|") && has(l[0], "Here"), "and all in Kerosene's lists");
    int pages = 0, data = 1, places = 1, r = 0;
    while (pages < 1000 && A->menu_create(C, "x")) ++pages;
    check(pages > 0 && pages < 64 && !A->menu_create(C, "x"), "no more pages than there may be", std::to_string(pages));
    while (data < 20000 && (r = A->add_data(C, 0, "x", "buffalo", 1)) == KEROSENE_OK) ++data;
    check(r == KEROSENE_LIMIT && data == addons::g_cfg.maxData, "nor vehicles", std::to_string(data));
    while (places < 20000 && (r = A->add_location(C, "x", 1, 2, 3, "", "", "")) == KEROSENE_OK) ++places;
    check(r == KEROSENE_LIMIT && places == addons::g_cfg.maxData, "nor places", std::to_string(places));
    press(kSettings, "API Test");
    check(addons::dataLines(0).empty() && addons::dataLines(2).empty() && addons::dataLines(3).empty(), "and gone when the addon stops");
}
// Every line of bad_calls.h, with the context of an addon that was stopped too.
void testBadCalls() {
    both("bad calls");
    M::g_stopped = P::C;
    ui::g_held = true;
    frames(2);
    check(M::A->key_state(M::C, 'W') && M::A->key_modifiers(M::C), "our own context sees the keys");
    press(kSettings, "API Test Partner");
    M::g_res.clear(), M::g_pass = M::g_fail = M::g_skip = 0;
    // With text typed, the pointer over the game and the Workshop on, so that a refusal can't be for want of those
    M::makeHandles();
    input::g_typing = input::g_mouseOk = workshop::g_on = true, input::g_typedNow = "typed";
    check(M::A->text_typed(M::C, nullptr, 0) == 5 && M::A->mouse_in_hud(M::C, M::g_hud1.live, nullptr) >= -1, "there is typed text");
    M::runBadCalls(0, M::TICK, 1e9);
    M::dropHandles();
    workshop::g_on = false, input::g_typedNow.clear();
    std::string first;
    for (const auto& r : M::g_res) if (r.status == "FAIL") first += "\n      " + r.name + ": " + r.detail;
    check(!M::g_fail, "each call refuses it with typed text, a pointer and the Workshop", first);
    M::g_res.clear(), M::g_pass = M::g_fail = M::g_skip = 0;
    M::setStage(M::BAD);
    for (int n = 0; n < 400 && M::g_stage != M::UNDO; ++n) frame();
    M::setStage(M::DONE);
    std::string bad;
    size_t calls = 0;
    for (const auto& r : M::g_res) {
        calls += r.section == "Every call with bad input";
        if (r.status == "FAIL") bad += "\n      " + r.name + ": " + r.detail;
    }
    check(!M::g_fail && calls == sizeof M::kCalls / sizeof *M::kCalls, "each call refuses it", std::to_string(calls) + " calls" + bad);
    printf("bad input: %d calls\n", int(calls));
    M::g_stopped = nullptr;
    ui::g_held = false;
}

// ============================================================================================
//  The game's own messages, called as an addon calls them
// ============================================================================================
using Opts = KeroGameOptionsV1;
using Told = KeroGameInfoV1;
constexpr int32_t kObjective = KEROSENE_GAME_OBJECTIVE, kHint = KEROSENE_GAME_HINT, kSubtitle = KEROSENE_GAME_SUBTITLE, kNotice = KEROSENE_GAME_NOTICE, kPrompt = KEROSENE_GAME_PROMPT, kAlert = KEROSENE_GAME_ALERT;
constexpr int32_t kEach[] = {kObjective, kHint, kSubtitle, kNotice, kPrompt, kAlert};
constexpr uint32_t kPad[] = {0, 0x5181713D, 0x3B24C470, 0xE3BF959B, 0xD51B784F};  // by place: joaat of INPUT_CONTEXT_A, _B, _X and _Y
const vhx::Feature kNeeds[] = {vhx::Feature::Objectives, vhx::Feature::Hints, vhx::Feature::Subtitles, vhx::Feature::Notices, vhx::Feature::Prompts, vhx::Feature::Alerts};  // kEach's
const char* const kGamePage = "API Test: Game Messages";
Opts with(float seconds, int32_t place = 0) {
    Opts o{};
    o.size = sizeof o, o.seconds = seconds, o.place = place;
    return o;
}
int32_t say(const Api* a, int32_t kind, const std::string& words, const Opts& o) { return a->game_show(a->context, kind, words.c_str(), &o); }
int32_t say(const Api* a, int32_t kind, const std::string& words) { return a->game_show(a->context, kind, words.c_str(), nullptr); }
int32_t hide(const Api* a, int32_t kind = 0, int32_t place = 0) { return a->game_hide(a->context, kind, place); }
int32_t poll(const Api* a, int32_t kind, int32_t place = 0) { return a->game_poll(a->context, kind, place); }
Told told(const Api* a, int32_t kind, int32_t place = 0) {
    Told t{};
    t.size = sizeof t;
    if (a->game_info(a->context, kind, place, &t) != KEROSENE_OK) t.up = -1;
    return t;
}
int listed(const Api* a) { return int(std::count_if(undo::g_list.begin(), undo::g_list.end(), [=](const undo::Entry& e) { return e.owner == addons::byContext(a->context) && undo::message(e.key.kind); })); }
void rest(double seconds = 3) { frames(int(seconds / 0.02) + 1); }  // until 8 new ones may come again
void closeMenu() { ui::g_open = false, frames(25); }
void pressButton(int32_t place) { g.pressing = kPad[place]; frame(); }
void pressPage(int slot, size_t which = 0) { GamePage& p = std::next(g.pages.begin(), int(which))->second; p.up = false, p.pressed = slot; }  // a press closes it
void isClean(const char* when) {
    check(messagesNow().empty() && !listed(M::A), std::string(when) + ": nothing is left in the game", messagesNow());
    check(!g.bad && !g.waits && !g_guns.bad, "no call was made that never may be, and nothing waited", util::fmt("%d, %d", g.bad, g_guns.bad));
}
// One of everything: all six kinds, all four buttons and three notices.
void allUp(const Api* a, const std::string& who) {
    Opts alert = with(0);
    alert.title = "T", alert.buttons = "Yes\nNo";
    for (const int32_t k : {kObjective, kHint, kSubtitle}) check(say(a, k, who + " words", with(k == kSubtitle ? 30.f : 60.f)) == KEROSENE_OK, who + " shows kind " + std::to_string(k));
    check(say(a, kAlert, who + " asks", alert) == KEROSENE_OK, who + " asks");
    for (int32_t p = 1; p <= 4; ++p) check(say(a, kPrompt, who + " prompt " + std::to_string(p), with(0, p)) == KEROSENE_OK, who + "'s prompt");
    for (int32_t p = 1; p <= 3; ++p) check(say(a, kNotice, who + " notice " + std::to_string(p), with(60, p)) == KEROSENE_OK, who + "'s notice");
}

void testMessages() {
    // Each kind with nothing but its words, then with every option it has
    const char* const plain[] = {"line: one. ", "hint: one. ", "subtitle: one. ", "tip: one. ", "prompt A: one. ", "pop-up: [API Test] one (Back). "};
    const char* const full[] = {"line: two. ", "hint: [T] two. ", "subtitle: two. ", "toast: two. ", "prompt X: two. ", "pop-up: [T] two\n2 (Yes\nNo). "};
    for (int i = 0; i < 6; ++i) {
        const int32_t k = kEach[i];
        both((std::string("a message: ") + M::kMessages[i].name).c_str());
        const bool fades = k == kHint || k == kSubtitle || k == kNotice;
        const int32_t knows = k == kSubtitle ? -1 : 1;
        Told t = told(M::A, k);
        check(poll(M::A, k) == -1 && !t.up && !t.covered && !t.seconds_left && !t.line[0], "none yet");
        check(hide(M::A, k) == KEROSENE_OK, "and hiding it is no fault");
        check(say(M::A, k, "one") == KEROSENE_OK && messagesNow() == plain[i] && g.shows == 1, "with no options", messagesNow());
        t = told(M::A, k);
        check(t.up == 1 && !t.covered && t.in_game == knows && t.seconds_left == (fades ? 4.f : 0.f) && t.line == std::string(k == kObjective ? "one" : "") && poll(M::A, k) == 0, "what's told of it", util::fmt("up %d, in the game %d, %g s, %s", t.up, t.in_game, t.seconds_left, t.line));
        const Opts longer = with(fades ? 30.f : 0.f, k == kNotice ? 1 : 0);
        if (fades) check(say(M::A, k, "one", longer) == KEROSENE_OK && messagesNow() == plain[i], "the same words for longer: a new one in its place", messagesNow());
        g.shows = 0;
        for (int n = 0; n < 600; ++n) frame(), check(say(M::A, k, "one", longer) == KEROSENE_OK, "the same");
        check(g.shows == 0 && messagesNow() == plain[i], "the same in 600 frames: not one more call", std::to_string(g.shows));

        Opts o = with(20, k == kPrompt ? 3 : k == kNotice ? 1 : 0);
        o.title = "T", o.buttons = "Yes\nNo", o.look = KEROSENE_GAME_LOOK_TOAST;
        check(say(M::A, k, k == kAlert ? "two\n2" : "two", o) == KEROSENE_OK, "other words, with every option");
        if (k == kPrompt) check(messagesNow() == std::string(plain[i]) + full[i] && hide(M::A, k, 1) == KEROSENE_OK && poll(M::A, k, 1) == -1 && poll(M::A, k, 3) == 0 && poll(M::A, k) == 0, "another button: both, until one is hidden", messagesNow());
        check(messagesNow() == full[i] && g.shows == 1 && listed(M::A) == 1, "it's there, alone", messagesNow());
        t = told(M::A, k);
        check(t.up == 1 && t.in_game == knows && fabs(t.seconds_left - 20) < 0.01, "with its time", util::fmt("%g", t.seconds_left));
        frames(100);
        t = told(M::A, k);
        check(fabs(t.seconds_left - 18) < 0.1, "which goes by", util::fmt("%g", t.seconds_left));
        check(hide(M::A, k) == KEROSENE_OK && messagesNow().empty() && poll(M::A, k) == -1 && !told(M::A, k).up && hide(M::A, k) == KEROSENE_OK, "hidden, and hidden again");

        // Its time: over at once for the addon, and gone from the game within a second
        rest(1);
        check(say(M::A, k, "short", with(2)) == KEROSENE_OK, "for 2 seconds");
        frames(98);
        check(poll(M::A, k) == 0 && told(M::A, k).up == 1, "still there just before");
        frames(4);
        check(poll(M::A, k) == -1 && !told(M::A, k).up && !told(M::A, k).seconds_left, "over");
        rest(1.1);
        isClean("a second later");
        check(say(M::A, k, "short", with(2)) == KEROSENE_OK && !messagesNow().empty(), "and the same may be shown again");
        frames(102);
        check(say(M::A, k, "short", with(2)) == KEROSENE_OK && poll(M::A, k) == 0 && listed(M::A) == 1, "at once when it's over, too");
        hide(M::A);
        isClean("all hidden");
    }

    both("game_info's struct");
    say(M::A, kObjective, "Go");
    struct { Told t; uint8_t more[32]; } big;
    memset(&big, 0xEE, sizeof big);
    big.t.size = sizeof(Told) - 1;
    check(M::A->game_info(M::C, kObjective, 0, &big.t) == KEROSENE_BAD_ARG && uint8_t(big.t.line[0]) == 0xEE && uint8_t(big.t.line[255]) == 0xEE, "a smaller one is refused and left alone");
    big.t.size = sizeof big;
    check(M::A->game_info(M::C, kObjective, 0, &big.t) == KEROSENE_OK && big.t.size == sizeof big && big.t.up == 1 && !strcmp(big.t.line, "Go") && std::all_of(big.more, std::end(big.more), [](uint8_t b) { return b == 0xEE; }), "a bigger one keeps the bytes after ours");

    // Every text at its longest gets into the game whole; one letter that's cut at the limit doesn't
    both("the longest texts");
    const size_t most[] = {255, 255, 511, 255, 255, 4095};
    for (int i = 0; i < 6; ++i) {
        std::string s;
        while (s.size() + 3 <= most[i]) s += "\xE4\xB8\xAD";
        s += std::string(most[i] - s.size(), 'x');
        check(say(M::A, kEach[i], s) == KEROSENE_OK && g.shown.back() == s, "kind " + std::to_string(kEach[i]) + ": whole");
        const size_t had = g.shown.size();
        check(say(M::A, kEach[i], s.substr(0, most[i] - 2) + "\xE4\xB8") == KEROSENE_BAD_ARG && say(M::A, kEach[i], s + "x") == KEROSENE_BAD_ARG && g.shown.size() == had, "a letter cut in two, or one byte more: refused");
    }
    check(!g.bad, "nothing that ViceHook would refuse", std::to_string(g.bad));

    both("three notices");
    for (int i = 1; i <= 3; ++i) check(say(M::A, kNotice, std::to_string(i), with(float(10 * i))) == KEROSENE_OK, "one more");
    check(messagesNow() == "tip: 1. tip: 2. tip: 3. " && told(M::A, kNotice, 2).seconds_left == 20, "side by side", messagesNow());
    check(say(M::A, kNotice, "2", with(20)) == KEROSENE_OK && g.shows == 3, "the same as the second: nothing");
    Opts toast = with(60);
    toast.look = KEROSENE_GAME_LOOK_TOAST;
    check(say(M::A, kNotice, "4", toast) == KEROSENE_OK && messagesNow() == "tip: 2. tip: 3. toast: 4. " && told(M::A, kNotice, 1).seconds_left == 60, "a fourth, a toast with the first one's number: the oldest one goes", messagesNow());
    check(hide(M::A, kNotice, 2) == KEROSENE_OK && messagesNow() == "tip: 3. toast: 4. " && say(M::A, kNotice, "5") == KEROSENE_OK && told(M::A, kNotice, 2).seconds_left == 4, "place 2 is free, and taken again", messagesNow());
    hide(M::A);
    isClean("hidden");

    // The game's word on a hint or a notice: nobody knows its numbers for one that waits, or that ended by itself
    for (const int32_t k : {kHint, kNotice}) {
        both(k == kHint ? "a hint that waits in the game" : "a notice that waits in the game");
        g.boxesWait = true, say(M::A, k, "late", with(5));
        rest(20);
        check(poll(M::A, k) == -1 && !messagesNow().empty() && listed(M::A) == 1, "its time is over, but the game has it: Kerosene still knows of it", messagesNow());
        check(hide(M::A, k) == KEROSENE_OK, "so it can be hidden");
        isClean("hidden late");
        say(M::A, k, "late", with(5)), rest(70);
        isClean("and not for ever: a minute at most");
        g.statusUp = 77, say(M::A, k, "odd", with(5)), rest(4);
        check(poll(M::A, k) == 0 && !told(M::A, k).in_game && listed(M::A) == 1, "a number nobody knows: its time decides");
        rest(3);
        isClean("then it's cleared");
        g.statusUp = 4, g.statusNative = false, say(M::A, k, "deaf", with(5)), rest(4);
        check(told(M::A, k).in_game == -1 && poll(M::A, k) == 0, "a game that can't be asked: -1, and its time decides");
        rest(3);
        isClean("over");
    }
}

// How often the game is asked.
void testMessageLimits() {
    for (int i = 0; i < 6; ++i) {
        const int32_t k = kEach[i], other = k == kHint ? kSubtitle : kHint;
        both((std::string("new words in every frame: ") + M::kMessages[i].name).c_str());
        int ok = 0, limit = 0;
        g_logs.clear();
        for (int n = 0; n < 600; ++n) {
            const int32_t r = say(M::A, k, "number " + std::to_string(n), with(30));
            ok += r == KEROSENE_OK, limit += r == KEROSENE_LIMIT;
            frame();
        }
        check(ok + limit == 600 && g.shows == ok && ok <= 8 + 4 * 12 + 1 && ok >= 8 + 4 * 12 - 2, "8, then 4 a second, else KEROSENE_LIMIT", util::fmt("%d ok, %d limit, %d asked", ok, limit, g.shows));
        check(logged("too many new messages") == 1 && g_logs.size() == 1, "one log line");
        check(say(M::A, other, "ours") == KEROSENE_OK && say(P::A, k, "theirs") == KEROSENE_OK, "another kind, and another addon, have their own");
        check(hide(M::A, k) == KEROSENE_OK && poll(M::A, k) == -1 && listed(M::A) == 1, "and hiding works still", messagesNow());
        hide(P::A), hide(M::A);
        isClean("hidden");
        check(!g.hookLines, "no line in ViceHook's log");
    }
    for (int i = 0; i <= 6; ++i) {  // 6: a toast
        const int32_t k = i == 6 ? kNotice : kEach[i];
        both((std::string("refused in every frame: ") + (i == 6 ? "toast" : M::kMessages[i].name)).c_str());
        g.takesNo = std::string(1, "OHSNPAT"[i]);
        Opts o = with(0);
        o.look = i == 6 ? KEROSENE_GAME_LOOK_TOAST : KEROSENE_GAME_LOOK_TIP;
        g_logs.clear();
        std::string at;
        const double from = g_time;
        for (int n = 0; n < 2400; ++n) {
            const int had = g.shows;
            check(say(M::A, k, "number " + std::to_string(n), o) == KEROSENE_ERROR, "KEROSENE_ERROR");
            if (g.shows > had) at += util::fmt("%.0f ", g_time - from);
            frame();
        }
        check(at == "0 1 3 7 15 25 35 45 " && !g.bad && g_logs.empty() && !listed(M::A), "asked after 1, 2, 4, 8, 10, 10 seconds, and nothing kept", at);
        check(say(M::A, k == kHint ? kSubtitle : kHint, "another kind") == KEROSENE_OK, "another kind is asked at once");
        if (i == 6) check(say(M::A, kNotice, "as a tip") == KEROSENE_OK, "and the same as a tip");
        g.takesNo.clear(), rest(10);
        check(say(M::A, k, "taken", o) == KEROSENE_OK && has(messagesNow(), "taken"), "taken as soon as the game does");
    }
    both("a refusal changes nothing");
    allUp(M::A, "ours");
    rest();
    const std::string was = messagesNow();
    g.takesNo = "OPHSNTA";
    for (const int32_t k : kEach) check(say(M::A, k, "other", with(9, k == kPrompt || k == kNotice ? 2 : 0)) == KEROSENE_ERROR, "refused");
    check(messagesNow() == was && listed(M::A) == 11, "all of them are as they were", messagesNow());
    g.takesNo.clear(), hide(M::A);
    isClean("hidden");
}

// The objective line and the buttons, which everybody shares.
void testMessageOwners() {
    both("the game's own objective");
    g.line = "Get in the car.";
    int looks = 0;
    for (int n = 0; n < 600; ++n) {
        const int had = g.lineLooks;
        check(say(M::A, kObjective, "ours") == KEROSENE_ERROR, "refused");
        looks += g.lineLooks - had;  // API Test's page looks too, in its tick
        frame();
    }
    check(!g.shows && looks == 4, "ViceHook isn't asked to, and the line is looked at once a wait", std::to_string(looks));
    Told t = told(M::A, kObjective);
    check(!g.bad && !g.hookLines && !listed(M::A) && !t.up && !strcmp(t.line, "Get in the car.") && poll(M::A, kObjective) == -1, "nothing is kept, and the addon can read it");
    hide(M::A), press(kSettings, "API Test"), press(kSettings, "API Test");
    check(g.line == "Get in the car.", "hiding, or stopping, leaves it", g.line);
    g.line.clear(), rest(1);
    check(say(M::A, kObjective, "ours") == KEROSENE_OK && g.line == "ours", "it's gone: ours is taken");
    for (int round = 0; round < 3; ++round) {
        g.line = "Lose the cops.";
        const int shows = g.shows;
        rest(30);
        t = told(M::A, kObjective);
        check(g.line == "Lose the cops." && g.shows == shows && t.up == 1 && !t.in_game && !strcmp(t.line, "Lose the cops.") && poll(M::A, kObjective) == 0, "it comes over ours: left alone, and ours waits");
        check(say(M::A, kObjective, "ours") == KEROSENE_OK && g.line == "Lose the cops.", "the same is still OK");
        g.line.clear(), rest(8);
        check(g.line == "ours" && told(M::A, kObjective).in_game == 1, "it goes: ours is back within some seconds", g.line);
        g.line = "Lose the cops.", rest(3);
        check(say(M::A, kObjective, "new words") == KEROSENE_OK && g.line == "Lose the cops." && say(P::A, kObjective, "a first one") == KEROSENE_ERROR && g.shows == shows + 1, "new words for ours are kept, a first one is refused");
        g.line.clear(), rest(8);
        check(g.line == "new words", "it goes: the new words are there", g.line);
        rest(10), say(M::A, kObjective, "ours");
    }
    g.line = "Lose the cops.", hide(M::A, kObjective), rest(3), g.line.clear(), rest(30);
    isClean("hidden while the game's was on: it doesn't come back");

    both("two addons on the objective line");
    const auto are = [](const char* line, bool mine, const char* what) {
        const Told m = told(M::A, kObjective), p = told(P::A, kObjective);
        check(g.line == line && m.up && p.up && m.covered == int(!mine) && p.covered == int(mine) && m.in_game == int(mine) && p.in_game == int(!mine) && !strcmp(m.line, line) && !strcmp(p.line, line), what, g.line);
    };
    check(say(M::A, kObjective, "ours") == KEROSENE_OK && say(P::A, kObjective, "theirs") == KEROSENE_OK, "both show one");
    are("theirs", false, "the last one wins");
    const int shows = g.shows;
    for (int n = 0; n < 5; ++n) say(M::A, kObjective, "ours " + std::to_string(n)), rest(1);
    are("theirs", false, "ours changes its words, and stays covered");
    check(g.shows == shows, "without a call to the game");
    g.line = "Get in the car.", rest(5), g.line.clear(), rest(8);
    are("theirs", false, "the game's comes and goes: theirs is back, not ours");
    hide(P::A, kObjective);
    check(g.line == "ours 4" && !told(M::A, kObjective).covered && poll(P::A, kObjective) == -1, "theirs goes: ours is back with its last words", g.line);
    say(P::A, kObjective, "theirs", with(4)), say(M::A, kObjective, "short", with(2)), rest(2.5);
    check(g.line == "theirs" && poll(M::A, kObjective) == -1, "ours is over while it's covered", g.line);
    rest(3);
    isClean("theirs too");

    both("two addons on the buttons");
    closeMenu();
    for (int32_t p = 1; p <= 4; ++p) check(say(M::A, kPrompt, "ours", with(0, p)) == KEROSENE_OK, "four of ours");
    check(messagesNow() == "prompt A: ours. prompt B: ours. prompt X: ours. prompt Y: ours. ", "a choice of four", messagesNow());
    for (const int32_t p : {3, 1, 4, 2}) {
        pressButton(p);
        check(poll(M::A, kPrompt) == p && poll(M::A, kPrompt, p) == p && poll(M::A, kPrompt, p % 4 + 1) == 0, "a press gives its place");
        frame();
        check(poll(M::A, kPrompt) == 0, "once");
    }
    check(say(P::A, kPrompt, "theirs", with(0, 2)) == KEROSENE_OK && messagesNow() == "prompt A: ours. prompt X: ours. prompt Y: ours. prompt B: theirs. ", "theirs on B: one button shows one", messagesNow());
    pressButton(2);
    check(poll(M::A, kPrompt) == 0 && poll(P::A, kPrompt) == 2 && told(M::A, kPrompt, 2).covered && !told(M::A, kPrompt, 1).covered, "B is theirs now");
    check(say(M::A, kPrompt, "ours, new", with(0, 2)) == KEROSENE_OK && has(messagesNow(), "B: theirs") && !has(messagesNow(), "new"), "covered and changed: it stays covered", messagesNow());
    hide(P::A);
    pressButton(2);
    check(has(messagesNow(), "prompt B: ours, new. ") && poll(M::A, kPrompt) == 2, "back, and pressed", messagesNow());
    hide(M::A);
    isClean("hidden");

    // The menu has the same buttons
    both("a prompt and the menu");
    say(M::A, kPrompt, "ours"), frames(3);
    pressButton(1);
    check(poll(M::A, kPrompt) == 0, "the menu is open: a press is the menu's");
    g.pressing = kPad[1], ui::g_open = false, frame();
    check(poll(M::A, kPrompt) == 0, "the press that closed the menu isn't for the prompt");
    for (int n = 2; n < 40; ++n) {
        pressButton(1);
        const int32_t is = poll(M::A, kPrompt);
        if (n < 20 ? is != 0 : n > 21 && is != 1) check(false, "none for 0.4 s, then all", util::fmt("frame %d: %d", n, is));
    }
    // Lost in a load, or by the game: made again
    g.prompts.clear();
    check(poll(M::A, kPrompt) == 0 && !told(M::A, kPrompt).in_game, "the game lost it");
    rest(8), pressButton(1);
    check(messagesNow() == "prompt A: ours. " && poll(M::A, kPrompt) == 1, "it's back within some seconds, and works", messagesNow());
    g.nextPrompt = g.prompts.begin()->first, g.prompts.clear();  // lost, and the game gives the same number again
    rest(10), pressButton(1);
    check(messagesNow() == "prompt A: ours. " && poll(M::A, kPrompt) == 1 && !g.bad, "the same number again: it stays up", messagesNow());
    // Another control
    Opts special = with(0, 1);
    special.action = 77;
    check(say(M::A, kPrompt, "special", special) == KEROSENE_OK && messagesNow() == "prompt ?: special. " && poll(M::A, kPrompt, 1) == 0, "another control for A's place: the one on A goes", messagesNow());
    special.place = 2;
    check(say(M::A, kPrompt, "twice", special) == KEROSENE_ERROR && messagesNow() == "prompt ?: special. ", "the same control for two places is refused", messagesNow());
    hide(M::A);
    isClean("hidden");
}

// More addons, for what two can't show: the least there can be.
template <int N> struct Small {
    static inline const Api* A = nullptr;
    static int32_t KEROSENE_CALL info(KeroseneAddonInfoV1* out) {
        out->abi_major = KEROSENE_ADDON_ABI_MAJOR, out->abi_minor = KEROSENE_ADDON_ABI_MINOR;
        snprintf(out->id, sizeof out->id, "test.small%d", N), snprintf(out->name, sizeof out->name, "Small %d", N), snprintf(out->version, sizeof out->version, "1");
        return KEROSENE_OK;
    }
    static int32_t KEROSENE_CALL init(const Api* api) { return A = api, KEROSENE_OK; }
    static bool load() { return addons::load(moduleOf(info, init, nullptr, ("Small" + std::to_string(N) + ".asi").c_str(), nullptr)); }
};
int g_asked = 0;
bool g_thenCrash = false, g_tickAsks = false, g_eventAsks = false;
void KEROSENE_CALL ask(void*) {
    M::A->game_show(M::C, kAlert, ("question " + std::to_string(++g_asked)).c_str(), nullptr);
    if (g_thenCrash) crashNow();
}
int32_t KEROSENE_CALL partnerAsks(void*, const KeroCallV1*) { return P::A->game_show(P::C, kAlert, ("theirs " + std::to_string(++g_asked)).c_str(), nullptr); }
void testPopUps() {
    both("pop-ups");
    M::A->add_action(M::C, M::g_scratch, "Ask", "", ask, nullptr);
    M::A->add_toggle(M::C, M::g_scratch, "Ask Too", "", 0, [](void*, int32_t) { ask(nullptr); }, nullptr);
    M::A->add_action(M::C, M::g_scratch, "Ask in a Job", "", [](void*) { M::A->post_job(M::C, "ask", ask, nullptr); }, nullptr);
    M::A->add_action(M::C, M::g_scratch, "The Partner Asks", "", [](void*) { const char* r; M::A->call(M::C, "test.asks", "null", &r); }, nullptr);
    check(P::A->publish(P::C, "test.asks", partnerAsks, nullptr) == KEROSENE_OK, "the partner's service");
    M::A->register_tick(M::C, [](void*, double) { if (std::exchange(g_tickAsks, false)) ask(nullptr); }, nullptr);
    M::A->subscribe(M::C, KEROSENE_EVENT_CLEAN_MODE_CHANGED, [](void*, const KeroEventV1*) { if (g_eventAsks) ask(nullptr); }, nullptr);
    const char* const scratch = "API Test: Scratch";
    const auto open = [] { ui::g_open = true, hide(M::A), hide(P::A), frames(2); };
    const auto up = [](const char* who) { return g.pages.size() == 1 && messagesNow() == std::string("pop-up: [API Test") + (*who == 't' ? " Partner" : "") + "] " + who + " " + std::to_string(g_asked) + " (Back). "; };
    open(), press(scratch, "Ask");
    check(up("question") && !ui::isOpen(), "from a row: the menu closes, so that it can be answered", messagesNow());
    pressPage(1);
    check(poll(M::A, kAlert) == 1 && poll(M::A, kAlert) == -1 && g.pages.empty(), "its Back is answer 1, told once");
    open(), press(scratch, "Ask Too");
    check(up("question") && !ui::isOpen(), "from a switch too");
    open(), press(scratch, "Ask in a Job");
    frames(2);
    check(up("question") && ui::isOpen(), "from a job: the menu stays", messagesNow());
    open(), g_tickAsks = true, frame();
    check(up("question") && ui::isOpen(), "from a tick: it stays");
    open(), g_eventAsks = true, ui::settings.cleanMode = !ui::settings.cleanMode, frames(2), g_eventAsks = false;
    check(up("question") && ui::isOpen(), "from an event: it stays");
    ui::settings.cleanMode = !ui::settings.cleanMode, frames(2);
    open(), rest(), press(scratch, "The Partner Asks");
    check(up("theirs") && ui::isOpen(), "another addon's, asked from our row: it stays", messagesNow());
    open(), g_thenCrash = true, press(scratch, "Ask"), g_thenCrash = false;
    check(up("question") && !ui::isOpen() && logged("faulted in action") == 1, "from a row that crashes after it: it's there, and known", messagesNow());
    open(), g_tickAsks = true, frame();
    check(up("question") && ui::isOpen(), "and a tick after that crash still leaves the menu open");
    open(), press(scratch, "Ask"), hide(M::A);
    isClean("hidden");

    // A new question and an old answer
    rest();
    Opts o = with(0);
    o.buttons = "1\n2\n3\n4";
    for (int slot = 1; slot <= 4; ++slot) {
        check(say(M::A, kAlert, "which " + std::to_string(slot), o) == KEROSENE_OK && poll(M::A, kAlert) == 0, "asked");
        pressPage(slot);
        check(poll(M::A, kAlert, 1) == slot && poll(M::A, kAlert) == -1 && g.pages.empty(), "each button by its number");
    }
    say(M::A, kAlert, "old", o), pressPage(3);
    check(say(M::A, kAlert, "new", o) == KEROSENE_OK && poll(M::A, kAlert) == 0 && g.pages.size() == 1, "the new question doesn't get the old answer", messagesNow());
    for (const float time : {0.f, 2.f}) {
        o.seconds = time;
        hide(M::A), rest(1), say(M::A, kAlert, "slow", o), frames(90), pressPage(2), rest(9);
        check(poll(M::A, kAlert) == 2 && poll(M::A, kAlert) == -1, "an answer waits 9 seconds for its addon, also when the pop-up's time is over");
        say(M::A, kAlert, "slower", o), frames(90), pressPage(2), rest(1.1);
        check(g.pages.empty(), "its page is closed at once: ViceHook has only 8", messagesNow());
        rest(11);
        check(poll(M::A, kAlert) == -1 && !listed(M::A), "but not for ever");
    }
    o.seconds = 0;
    say(M::A, kAlert, "unread", o), pressPage(2);
    check(say(M::A, kAlert, "unread", o) == KEROSENE_OK && g.pages.size() == 1 && !g.pages.begin()->second.up, "just answered: the same question doesn't come again");
    rest(2.1);
    check(say(M::A, kAlert, "unread", o) == KEROSENE_OK && g.pages.size() == 1 && g.pages.begin()->second.up && poll(M::A, kAlert) == 0, "2 seconds later nobody has asked for the answer: it does, without the old answer", messagesNow());
    o.seconds = 2;
    say(M::A, kAlert, "in time", o), pressPage(3), g_time += 2.5;  // and its time is over before anybody looked
    check(say(M::A, kAlert, "in time", o) == KEROSENE_OK && poll(M::A, kAlert) == 3, "answered just in time: showing it again doesn't lose the answer");
    o.seconds = 0;
    int answers = 0;
    hide(M::A), rest();
    for (int n = 0; n < 600; ++n) {  // the simplest addon: show, then ask, in every frame
        if (n % 30 == 7) pressPage(1 + n / 30 % 4);
        const bool shown = say(M::A, kAlert, "every frame", o) == KEROSENE_OK;
        const int32_t is = poll(M::A, kAlert);
        answers += is > 0;
        check(shown && is == (n % 30 == 7 ? 1 + n / 30 % 4 : 0), "show, then poll, in every frame: each answer once", std::to_string(is));
        frame();
    }
    check(answers == 20, "all of them", std::to_string(answers));
    hide(M::A), rest();
    say(M::A, kAlert, "timed", with(2)), rest(3.1);
    check(poll(M::A, kAlert) == -1 && g.pages.empty(), "nobody answers: it goes by itself");
    say(M::A, kAlert, "closed by the game"), g.pages.begin()->second.up = false, rest(1.1);
    check(poll(M::A, kAlert) == -1 && g.pages.empty(), "closed by the game: -1", messagesNow());
    say(M::A, kAlert, "lost"), g.pages.clear();
    check(poll(M::A, kAlert) == -1 && !listed(M::A), "one ViceHook doesn't know any more: -1");
    say(M::A, kAlert, "again"), say(M::A, kAlert, "again");
    check(g.pages.size() == 1, "the same again: one page");
    hide(M::A);
    isClean("hidden");

    // Four for all addons
    both("too many pop-ups");
    check(Small<1>::load() && Small<2>::load() && Small<3>::load(), "three more addons");
    const Api* const five[] = {M::A, P::A, Small<1>::A, Small<2>::A, Small<3>::A};
    for (int i = 0; i < 4; ++i) check(say(five[i], kAlert, "q") == KEROSENE_OK, "one each");
    g_logs.clear(), g.shows = 0;
    for (int n = 0; n < 300; ++n) check(say(five[4], kAlert, "q" + std::to_string(n)) == KEROSENE_LIMIT, "the fifth"), frame();
    check(!g.shows && logged("the pop-ups of all addons are up") == 1 && logged("KEROSENE_LIMIT") == 1, "the game isn't asked, and one log line", [] { std::string all; for (const auto& l : g_logs) all += l + " / "; return all; }());
    check(say(five[0], kAlert, "another") == KEROSENE_OK && g.pages.size() == 4, "who has one may change it");
    g.pages.begin()->second.up = false;  // the partner's, by the game
    check(say(five[4], kAlert, "now") == KEROSENE_OK && g.pages.size() == 4, "there's room as soon as one is closed", messagesNow());
    for (const Api* a : five) hide(a);
    isClean("hidden");
    for (int round = 0; round < 3; ++round) for (const Api* a : five) {  // nobody asks for an answer
        check(say(a, kAlert, "tell me") == KEROSENE_OK && g.pages.size() == 1, "each addon can show its own, again and again", messagesNow());
        pressPage(1), rest(2.1);
        check(g.pages.empty(), "answered", messagesNow());
    }
    rest(11);
    check(undo::g_list.empty(), "and nothing is kept in the end");
    for (int i = 0; i < 8; ++i) g.pages[1000 + i] = {"other", "plugin", "Back", true, 0};
    check(say(M::A, kAlert, "q") == KEROSENE_ERROR && g.pages.size() == 8 && !listed(M::A), "other plugins have all of ViceHook's 8: KEROSENE_ERROR, and theirs stay");
}

// Every way to stop, with everything up, in all kinds of moments.
struct Moment { const char* name; void (*set)(); void (*after)(); };
const Moment kMoments[] = {
    {"", [] {}, [] {}},
    {"in a loading screen", [] { g.loading = true, rest(2); }, [] { g.loading = false; }},
    {"with the game's own objective over ours", [] { g.line = "Get in the car."; rest(2); }, [] { check(g.line == "Get in the car.", "the game's own stays", g.line), g.line.clear(); }},
    {"with an answer that nobody read", [] { pressPage(2, 1); }, [] {}},
    {"when their time is over, but the game has them", [] { g.boxesWait = true; rest(65); }, [] { g.boxesWait = false; }},
    {"when the game refuses everything", [] { g.takesNo = "OPHSNTA"; }, [] { g.takesNo.clear(); }},
    {"with prompts and the line lost", [] { g.prompts.clear(), g.line.clear(); }, [] {}},
};
const Way kMoreWays[] = {
    {"module gone", [] { addons::byContext(M::C)->mod.base = 1, frames(55); }, [] { check(loadMain(), "loaded again"); }, false},
    {"the Workshop switches it off", [] { addons::switchOff("kerosene.apitest", "test"); }, toggleMain, false},
    {"game_hide", [] { hide(M::A); }, [] {}, false},
};
void testMessageStops() {
    std::vector<Way> ways(std::begin(kWays), std::end(kWays));
    ways.insert(ways.end(), std::begin(kMoreWays), std::end(kMoreWays));
    for (const Way& w : ways) for (int moment = 0; moment < int(std::size(kMoments)); ++moment) {
        const Moment& now = kMoments[moment];
        both((std::string("messages, ") + w.name + (moment ? ", " : "") + now.name).c_str());
        allUp(P::A, "their"), allUp(M::A, "our");
        check(listed(M::A) == 11 && listed(P::A) == 11 && g.line == "our words" && g.boxes.size() == 8 && g.subtitles.size() == 2 && g.prompts.size() == 4 && g.pages.size() == 2, "all of it is up", messagesNow());
        now.set();
        if (!strcmp(w.name, "a crash")) M::g_crash = true, frames(3);
        else w.stop();
        check(!has(messagesNow(), "our ") && (!w.both || messagesNow().empty() || g.line == "Get in the car."), "at once: none of ours is left", messagesNow());
        now.after();
        if (!w.both && moment != 4) check(has(messagesNow(), "] their asks") && has(messagesNow(), "tip: their notice 3. ") && has(messagesNow(), "hint: their words. ") && has(messagesNow(), "subtitle: their words. "), "the partner's own are there", messagesNow());
        if (!w.both && (moment == 0 || moment == 1 || moment == 3)) check(g.line == "their words" && g.prompts.size() == 4 && has(messagesNow(), "prompt B: their prompt 2. "), "and on the line and the buttons at once", messagesNow());
        rest(12);
        check(!has(messagesNow(), "our "), "and nothing comes back", messagesNow());
        if (!w.both) check((moment == 4 || g.line == "their words") && g.prompts.size() == 4, "the partner's line and buttons are back", messagesNow());
        check(!g.bad && !g.waits, "no call that may never be made", std::to_string(g.bad));
        if (!w.again) {
            check(say(P::A, kHint, "after the end") != KEROSENE_OK && messagesNow().empty(), "and nothing goes on any more", messagesNow());
            continue;
        }
        w.again(), rest(1);
        check(say(M::A, kHint, "our new life") == KEROSENE_OK && has(messagesNow(), "our new life"), "it can show them again", messagesNow());
        hide(M::A), hide(P::A);
        isClean("at the end");
    }

    // Shown where no addon should be able to leave one
    static int32_t r[6];
    both("shown while it's being stopped");
    M::A->add_action(M::C, M::g_undoPage, "Leave", "", [](void*) {
        const Api* a = M::A;
        void* c = M::C;
        a->game_show(c, kObjective, "last", nullptr), a->unregister_addon(c);
        for (int i = 0; i < 6; ++i) r[i] = a->game_show(c, kEach[i], "after", nullptr);
    }, nullptr);
    press(kUndoPage, "Leave");
    check(std::all_of(r, r + 6, [](int32_t x) { return x == KEROSENE_NOT_ACTIVE; }) && messagesNow().empty(), "after unregister_addon, in the same callback: KEROSENE_NOT_ACTIVE", messagesNow());
    both("a job that comes late");
    M::A->post_job(M::C, "late", [](void*) { M::A->game_show(M::C, kObjective, "late", nullptr); }, nullptr);
    press(kSettings, "API Test"), frames(3);
    check(messagesNow().empty(), "it doesn't run any more", messagesNow());
    for (int how = 0; how < 2; ++how) {
        fresh(how ? "its init shows messages, then crashes" : "its init shows messages, then fails");
        static bool crash;
        crash = how != 0;
        const KeroseneAddonInitFn init = [](const Api* api) -> int32_t {
            for (const int32_t k : kEach) check(api->game_show(api->context, k, "early", nullptr) == KEROSENE_OK, "init may show them");
            if (crash) crashNow();
            return KEROSENE_ERROR;
        };
        check(!addons::load(moduleOf(M::at_info, init, nullptr, "APITest.asi", nullptr)), "it's refused");
        check(messagesNow().empty() && !g.bad, "and none is left", messagesNow());
    }
    fresh("its shutdown shows messages");
    check(addons::load(moduleOf(M::at_info, M::at_init, [] { for (const int32_t k : kEach) M::A->game_show(M::C, k, "bye", nullptr); }, "APITest.asi", M::at_requires)), "it loads");
    allUp(M::A, "our");
    press(kSettings, "API Test");
    check(messagesNow().empty() && !g.bad, "none is left", messagesNow());

    both("Turn Everything Off, and an addon that shows one before it's told");
    allUp(M::A, "our");
    addons::effectsOff();
    check(messagesNow().empty(), "all gone", messagesNow());
    M::A->post_job(M::C, "late", [](void*) { M::A->game_show(M::C, kObjective, "late", nullptr); }, nullptr);
    runJobs();
    check(g.line == "late", "a job didn't hear of it yet");
    frame();
    isClean("undone again as they're told");
}

// A call that faults, whichever it is: whatever is in the game is known, and goes.
void testMessageFaults() {
    std::set<std::string> on, off;
    const int before = g_fail;
    static const auto everything = [] {
        for (const char* words : {"our one", "our two"}) {
            for (const int32_t k : kEach) say(M::A, k, words, with(0, k == kNotice ? 1 : 0));
            for (const int32_t k : kEach) M::A->game_poll(M::C, k, 0), told(M::A, k);
        }
        hide(M::A, kHint), hide(M::A, kObjective);
        for (const int32_t k : kEach) M::A->game_show(M::C, k, "our three", nullptr);
    };
    for (const bool late : {false, true}) for (const bool two : {false, true}) for (int n = 1, reached = 1; reached && n < 300; ++n) {
        both("a fault while messages are shown");
        if (two) say(P::A, kObjective, "their"), say(P::A, kPrompt, "their");
        g.late = late, g.faultIn = n;
        inJobOf(M::A, 0, everything);
        frames(120);
        reached = !g.faultIn;
        if (reached) on.insert(g.faultedIn);
        g.faultIn = 0;
        if (n % 2) rest(1);
        press(kSettings, "API Test");
        rest(8);
        check(messagesNow() == (two ? "line: their. prompt A: their. " : "") && undo::g_todo.empty(), std::string("a fault in ") + g.faultedIn + ": only the partner's are left", messagesNow());
        if (g_fail > before) return;
    }
    for (const bool late : {false, true}) for (const bool two : {false, true}) for (int n = 1, reached = 1; reached && n < 300; ++n) {
        both("a fault while they're taken down");
        if (two) say(P::A, kObjective, "their"), say(P::A, kPrompt, "their");
        allUp(M::A, "our");
        g.late = late, g.faultIn = n;
        press(kSettings, "API Test");
        reached = !g.faultIn;
        if (reached) off.insert(g.faultedIn);
        g.faultIn = 0;
        check(!has(messagesNow(), "our"), std::string("a fault in ") + g.faultedIn + ": nothing of ours at once", messagesNow());
        rest(8);
        check(messagesNow() == (two ? "line: their. prompt A: their. " : ""), "the partner's are back", messagesNow());
        if (g_fail > before) return;
    }
    for (const char* call : {"objective", "objective get", "objective clear", "hint", "hint clear", "subtitle", "subtitle clear", "notice", "notice clear", "prompt", "prompt shown", "prompt pressed", "prompt delete", "alert open", "alert poll", "alert state", "alert close", "message status"})
        check(on.count(call) != 0, std::string("reached while showing: ") + call);
    for (const char* call : {"objective clear", "objective get", "objective", "hint clear", "subtitle clear", "notice clear", "prompt", "prompt delete", "alert close"}) check(off.count(call) != 0, std::string("reached while taking down: ") + call);
    for (const char* call : {"objective clear", "hint clear", "subtitle clear", "notice clear", "prompt delete", "alert close"}) {
        both("a call that always faults");
        allUp(M::A, "our");
        g.always = call;
        press(kSettings, "API Test");
        g.always = nullptr;
        const std::string left = messagesNow();
        int kinds = 0;
        for (const char* k : {"line: ", "hint: ", "subtitle: ", "tip: ", "prompt ", "pop-up: "}) kinds += has(left, k);
        check(kinds == 1 && undo::g_todo.empty() && logged("couldn't be undone: it faults") >= 1, std::string(call) + ": only its own is left, and it's said", left);
    }
}

void testMessageDetails() {
    both("Addon Details, messages");
    ui::g_current = addons::g_detailsId;
    allUp(M::A, "our"), frames(60);
    check(has(details(), "API Test=|    Objective=1|    Button prompts=4|    Hint box=1|    Subtitles=1|    Notices=3|    Pop-ups=1|"), "each with its label and how many", details());
    check(has(text(kUndoPage, "What Is On Now"), "1 objective, 4 button prompts, 1 hint, 1 subtitle, 3 notices, 1 pop-up"), "and in the report", text(kUndoPage, "What Is On Now"));
    allUp(P::A, "their"), frames(60);
    const std::string all = details(), theirs = all.substr(all.find("API Test Partner="));
    check(has(all, "    Objective=1 (1 covered)|    Button prompts=4 (4 covered)|    Hint box=1|") && !has(theirs, "covered") && has(theirs, "    Objective=1|    Button prompts=4|"), "ours are covered, the partner's show", all);
    check(has(helpOf("API Test", "    Objective"), "Covered") && has(helpOf("API Test", "    Hint box"), "Undone when you switch the addon off"), "and the help says so", helpOf("API Test", "    Objective"));
    hide(P::A, kPrompt, 2), frames(60);
    check(has(details(), "    Button prompts=4 (3 covered)|"), "one of them is back", details());
    hide(P::A), hide(M::A), frames(60);
    check(!has(details(), "Objective") && !has(details(), "Button prompts") && !has(details(), "Pop-ups"), "gone", details());
}

void testOldMessages() {
    const auto none = [](int i, const char* what) {
        char why[200] = "";
        const int32_t k = kEach[i];
        const Told t = told(M::A, k);
        const int32_t r = say(M::A, k, "x");
        const bool no = M::A->has_feature(M::C, M::kMessages[i].feature, why, sizeof why) == KEROSENE_FEATURE_NO && *why;
        check(r == KEROSENE_ERROR && no && poll(M::A, k) == -1 && hide(M::A, k) == KEROSENE_OK && !t.up && t.in_game == -1 && !t.line[0], std::string(what) + ": KEROSENE_ERROR for " + M::kMessages[i].name + ", and why", why);
        check(say(M::A, k, "") == KEROSENE_BAD_ARG, "a bad text is still a bad text");
        if (g_say.count(kNeeds[i])) check(why == vhx::why(kNeeds[i]), "ViceHook's own reason", why);
    };
    both("messages on an older ViceHook");
    g_oldViceHook = true, g.lineLooks = 0;
    for (int i = 0; i < 6; ++i) none(i, "an older ViceHook");
    check(hide(M::A) == KEROSENE_OK && !g.shows && !g.lineLooks && !listed(M::A), "hiding all is OK, and nothing was asked", util::fmt("%d shows, %d looks, %d listed", g.shows, g.lineLooks, listed(M::A)));
    frames(kTwoSeconds);
    press(kSettings, "API Test");
    isBack();
    for (const vhx::State s : {vhx::State::OldViceHook, vhx::State::NotThisGame}) for (int i = 0; i < 6; ++i) {
        both((std::string("only without: ") + M::kMessages[i].name).c_str());
        g_say[kNeeds[i]] = s;
        for (int k = 0; k < 6; ++k) if (k != i) check(say(M::A, kEach[k], "x") == KEROSENE_OK && poll(M::A, kEach[k]) == 0, "the others work");
        none(i, "it alone");
        frames(kTwoSeconds);
        check(listed(M::A) == 5, "five are up", messagesNow());
        press(kSettings, "API Test");
        isBack();
    }
}

void testMessagesAndLoading() {
    for (const bool dropped : {false, true}) {
        both(dropped ? "a loading screen that loses the messages" : "a loading screen");
        for (const int32_t k : kEach) check(say(M::A, k, "brief", with(5)) == KEROSENE_OK, "for 5 seconds");
        say(P::A, kObjective, "theirs"), say(P::A, kPrompt, "theirs", with(0, 2));
        frames(50), g.loading = true;
        if (dropped) g.line.clear(), g.prompts.clear(), g.boxes.clear(), g.subtitles.clear();
        const int shows = g.shows;
        frames(100);
        for (const int32_t k : kEach) check(poll(M::A, k) == 0, "their time isn't over yet");
        frames(400);
        for (const int32_t k : kEach) check(poll(M::A, k) == -1 && !told(M::A, k).up, "over, in the middle of it");
        check(g.shows == shows, "nothing is shown in a loading screen");
        g.loading = false, rest(9);
        check(messagesNow() == "line: theirs. prompt B: theirs. " && !listed(M::A), "after it: ours are gone, and the partner's are there", messagesNow());
        hide(P::A);
        isClean("hidden");
        // Shown in it, over in it, and another before it ends
        g.loading = true, say(M::A, kHint, "in it", with(2)), rest(5), say(M::A, kHint, "after", with(60));
        check(messagesNow() == "hint: after. " && listed(M::A) == 1, "the next one takes its place", messagesNow());
        g.loading = false, rest(2), hide(M::A);
        isClean("at the end");
    }
}

// ---- API Test's page. Its words can change: only how a result starts, and what's in the game, is looked at
// A player: looks for two seconds, then presses START on the first pop-up, ONE at one prompt, FOUR at four, and LAST for the question. 0: nothing.
struct Player { int start = 1, one = 1, four = 3, last = 2; };
size_t g_mostUp = 0;
void play(const Player& p, int until = 99) {
    for (int n = 0, seen = 0; n < 9000 && M::g_show.at && M::g_show.at < until; ++n) {
        const bool page = !g.pages.empty(), prompts = !g.prompts.empty();
        seen = page || prompts ? seen + 1 : 0;
        if (seen > 100 && page) {
            const int slot = M::g_show.at == 1 ? p.start : p.last;
            if (slot) pressPage(slot), seen = 0;
        } else if (seen > 100 && prompts) {
            const int place = g.prompts.size() == 1 ? p.one : p.four;
            if (place) g.pressing = kPad[place], seen = 0;
        }
        frame();
        g_mostUp = std::max(g_mostUp, (g.line.empty() ? 0 : 1) + g.boxes.size() + g.subtitles.size() + g.prompts.size() + g.pages.size());
    }
}
std::string result() { return text(kGamePage, "Result"); }
std::string left() { return text(kGamePage, "Left"); }
bool starts(const std::string& s, const char* with_) { return s.rfind(with_, 0) == 0; }
void showThemAll(const Player& p, const char* want, const char* what) {
    ui::g_open = true, rest();
    press(kGamePage, "Show Them All");
    play(p);
    check(!M::g_show.at && starts(result(), want), what, result());
    printf("  Show Them All, %s: %s\n", what, result().c_str());
    frames(60);
    isClean(what);
}
void testMessagesPage() {
    both("Game Messages");
    ui::g_open = true;
    press(kGamePage, "Show Them All");
    check(!ui::isOpen() && g.pages.size() == 1, "it closes the menu and asks", messagesNow());
    g.shown.clear(), g_mostUp = 0;
    play({});
    check(starts(result(), "good"), "Show Them All to its end", result());
    check(g_mostUp == 4 && g.shown.size() >= 14, "one after the other: three notices and four prompts at once", util::fmt("%d up, %d shown", int(g_mostUp), int(g.shown.size())));
    int order = 1;
    for (const std::string& s : g.shown) { const int n = atoi(s.c_str()); if (n) check(n == order || n == order + 1, "in their order", s), order = n; }
    check(order == 10, "all ten");
    isClean("at its end");

    g.statusUp = 0;
    showThemAll({}, "good", "all seen, whatever the game's numbers say");
    g.statusUp = 4;
    showThemAll({1, 1, 3, 4}, "NO", "the player missed some");
    showThemAll({1, 1, 3, 3}, "good", "the player saw no toast");
    showThemAll({1, 0, 3}, "not finished", "nobody pressed the first prompt");
    showThemAll({1, 1, 0}, "not finished", "nor one of the four");
    showThemAll({1, 2, 4}, "not finished", "only B is pressed when it asks for A");
    showThemAll({1, 1, 3, 1}, "not finished", "Ask Again, and again");
    showThemAll({1, 1, 1, 0}, "not finished", "no answer at the end");
    showThemAll({2}, "not finished", "Stop");
    showThemAll({0}, "not finished", "nobody there");
    g.takesNo = "T";
    showThemAll({1, 1, 2, 3}, "good", "the toast is refused");
    g.takesNo = "A";
    ui::g_open = true, rest();
    press(kGamePage, "Show Them All");
    frames(100);
    check(ui::isOpen() && messagesNow().empty() && M::g_show.at == 2, "the pop-up is refused: the menu stays, and it waits", result());
    ui::g_open = false, play({});
    check(!M::g_show.at && !starts(result(), "good"), "the other nine, but not good", result());
    isClean("without the pop-up");
    for (const char* no : {"O", "H", "S", "N", "P"}) g.takesNo = no, showThemAll({}, "NO", "another one refused is a no");
    g.takesNo.clear();

    // The menu opened at each of them, for longer than it stays; and the addon stopped at each of them
    for (int at = 1; at <= 11; ++at) {
        ui::g_open = true, rest();
        press(kGamePage, "Show Them All");
        play({}, at), frames(60);
        check(M::g_show.at == at && !messagesNow().empty(), "it's at " + std::to_string(at), result());
        ui::g_open = true, rest(at % 2 ? 35 : 1);
        check(M::g_show.at == at && starts(result(), "running"), "the menu is open: it waits", result());
        ui::g_open = false, play({});
        check(starts(result(), "good"), "and goes on", result());
        isClean("at its end");
    }
    for (int at = 1; at <= 11; ++at) for (const bool stop : {false, true}) {
        ui::g_open = true, rest();
        press(kGamePage, "Show Them All");
        play({}, at), frames(60);
        check(M::g_show.at == at && !messagesNow().empty(), "it's at " + std::to_string(at), result());
        ui::g_open = true;
        if (stop) {
            press(kSettings, "API Test");
            check(messagesNow().empty(), "switched off in between: nothing is left", messagesNow());
            frames(5), press(kSettings, "API Test"), frames(5);
            check(!M::g_show.at, "a new start doesn't go on with it", result());
        } else {
            press(kGamePage, "Take Them Down");
            check(starts(left(), "none: good") && starts(result(), "not finished"), "taken down in between", left() + " | " + result());
        }
        ui::g_open = false, rest(8);
        isClean("nothing comes after it");
    }

    // Put Them All Up, Take Them Down
    both("Put Them All Up");
    press(kGamePage, "Put Them All Up");
    check(starts(left(), "5 up") && ui::isOpen() && !g.line.empty() && g.boxes.size() == 2 && g.subtitles.size() == 1 && g.prompts.size() == 1, "all five", left() + " | " + messagesNow());
    const int shows = g.shows;
    press(kGamePage, "Put Them All Up");
    check(g.shows == shows && starts(left(), "5 up"), "pressed again: nothing new", left());
    press(kGamePage, "Take Them Down");
    check(starts(left(), "none: good"), "taken down", left());
    isClean("down");
    for (int n = 0; n < 12; ++n) press(kGamePage, "Put Them All Up"), press(kGamePage, "Take Them Down");
    isClean("pressed fast");
    rest(), press(kGamePage, "Put Them All Up"), rest(65);
    check(starts(left(), "2 up"), "a minute later", left());
    press(kGamePage, "Take Them Down");
    check(starts(left(), "none: good"), "down", left());
    isClean("down");
    g.line = "Get in the car.", rest(12), press(kGamePage, "Put Them All Up");
    check(starts(left(), "4 up"), "the game's own objective is on", left());
    press(kGamePage, "Take Them Down");
    check(g.line == "Get in the car." && starts(left(), "none: good"), "and stays on", left());
    g.line.clear(), rest(12), press(kGamePage, "Put Them All Up");
    check(starts(left(), "5 up"), "five again", left());
    g_unloadHandler();
    check(messagesNow().empty() && !g.bad, "Insert: none is left on the screen", messagesNow());
}

// Two addons and the game at random: nothing in the game that Kerosene doesn't know of, and at the end nothing at all.
uint32_t g_seed = 1;
uint32_t rnd(uint32_t n) { return g_seed ^= g_seed << 13, g_seed ^= g_seed >> 17, g_seed ^= g_seed << 5, g_seed % n; }
std::string unknownNow(const std::string& game) {  // GAME: its own objective, "" for none
    const auto known = [](undo::Kind k, int id, uint32_t look) { return std::any_of(undo::g_list.begin(), undo::g_list.end(), [&](const undo::Entry& e) { return e.key.kind == k && e.id == id && e.key.sub == look; }); };
    std::string wrong;
    std::set<uint32_t> buttons;
    for (const auto& b : g.boxes) if (!(b.first.first == 7 ? known(undo::Kind::Hint, b.first.second, 0) : known(undo::Kind::Notice, b.first.second, uint32_t(b.first.first)))) wrong += "a box nobody knows. ";
    for (const auto& t : g.subtitles) if (!known(undo::Kind::Subtitle, int(t.first), 0)) wrong += "a subtitle nobody knows. ";
    for (const auto& p : g.pages) if (!known(undo::Kind::Alert, p.first, 0)) wrong += "a pop-up nobody knows. ";
    for (const auto& p : g.prompts) if (!buttons.insert(p.second.action).second || undo::topOf(undo::prompt(p.second.action)) < 0) wrong += "a prompt too many. ";
    if (!game.empty() && g.line != game) wrong += "the game's objective was replaced. ";
    if (game.empty() && !g.line.empty() && undo::topOf(undo::objective()) < 0) wrong += "an objective nobody has. ";
    return wrong;
}
void testMessagesAtRandom() {
    const int before = g_fail;
    int asked = 0, faults = 0;
    static const Api* a;
    static int32_t kind, place, what;
    static std::string words;
    static Opts o;
    for (uint32_t round = 1; round <= 40 && g_fail == before; ++round) {
        both(("messages at random, round " + std::to_string(round)).c_str());
        g_seed = round * 7919;
        const bool faulty = round % 2 == 0;
        addons::g_cfg.faultLimit = 1 << 30;
        std::string game;  // the game's own objective, while it shows one
        for (int step = 0; step < 1500 && g_fail == before; ++step) {
            a = rnd(2) ? M::A : P::A, kind = kEach[rnd(6)], what = int32_t(rnd(10)), words = std::string(1, char('a' + rnd(5)));
            o = with(rnd(3) ? float(1 + rnd(8)) : 0.f, kind == kPrompt ? int32_t(rnd(5)) : kind == kNotice ? int32_t(rnd(4)) : 0);
            place = o.place, o.look = int32_t(rnd(2)), o.action = rnd(6) ? 0 : 70 + rnd(3), o.title = rnd(2) ? "T" : nullptr, o.buttons = rnd(2) ? "1\n2" : nullptr;
            if (faulty && !rnd(12)) g.faultIn = 1 + int(rnd(4)), g.late = rnd(2) != 0;
            const bool mayFail = g.faultIn != 0;
            inJobOf(a, 0, [] {
                if (what < 6) a->game_show(a->context, kind, words.c_str(), &o);
                else if (what < 7) a->game_hide(a->context, rnd(4) ? kind : 0, place);
                else a->game_poll(a->context, kind, place), told(a, kind, place);
            });
            ++asked, faults += mayFail && !g.faultIn;
            switch (rnd(24)) {
            case 0: g.line = game = "the game's"; break;
            case 1: if (!game.empty()) g.line.clear(), game.clear(); break;
            case 2: if (!g.prompts.empty() && rnd(2)) g.nextPrompt = g.prompts.rbegin()->first; g.prompts.clear(); break;  // the same numbers again
            case 3: if (!g.pages.empty()) pressPage(1, rnd(uint32_t(g.pages.size()))); break;
            case 4: if (!g.pages.empty()) g.pages.begin()->second.up = false; break;
            case 5: g.loading = !g.loading; break;
            case 6: g.takesNo = rnd(3) ? "" : std::string(1, "OPHSNTA"[rnd(7)]); break;
            case 7: g.boxesWait = !rnd(3); break;
            case 8: ui::g_open = rnd(2) != 0; break;
            case 9: g.statusUp = rnd(3) ? 4 : int(rnd(9)); break;
            case 10: rest(rnd(6)); break;
            default: frames(int(rnd(4)));
            }
            g.faultIn = 0;
            const std::string wrong = undo::g_todo.empty() ? unknownNow(game) : "";  // a fault left something to do: the next frame does it
            if (g.bad || !wrong.empty()) check(false, "nothing in the game that Kerosene doesn't know, and nothing ViceHook refuses", util::fmt("step %d, %d bad, the last fault in \"%s\": ", step, g.bad, g.faultedIn) + wrong + messagesNow());
        }
        g.loading = false, g.takesNo.clear();
        if (game.empty() || round % 3 == 0) {  // left alone for a minute, the game has just what the last addon wants on the line and on each button
            game.clear(), g.line = g.line == "the game's" ? "" : g.line, g.boxesWait = false, rest(65);
            const auto wants = [](const undo::Key& k) { const int i = undo::topOf(k); return i < 0 ? std::string() : undo::g_list[size_t(i)].value.name; };
            check(g.line == wants(undo::objective()), "the line says what the last addon wants", g.line + " | " + wants(undo::objective()));
            std::map<uint32_t, std::string> on;
            for (const auto& p : g.prompts) on[p.second.action] += p.second.text;
            for (const uint32_t action : {kPad[1], kPad[2], kPad[3], kPad[4], 70u, 71u, 72u}) check(on[action] == wants(undo::prompt(action)), "and so does each button", on[action] + " | " + wants(undo::prompt(action)));
            check(g.boxes.empty() && g.subtitles.empty(), "and what fades is over", messagesNow());
        }
        if (round % 4 < 2) press(kSettings, "API Test"), press(kSettings, "API Test Partner");
        else hide(M::A), hide(P::A);
        if (!game.empty()) check(g.line == game, "the game's own stays", g.line), g.line.clear();
        check(messagesNow().empty(), "and at the end nothing is left", messagesNow());
    }
    printf("messages at random: %d calls, %d faults\n", asked, faults);
    check(faults > 100, "enough faults", std::to_string(faults));
}

#include "addon_bodies_tests.inl"
#include "addon_clothes_tests.inl"
#include "addon_values_tests.inl"
#include "addon_phone_tests.inl"
#include "addon_weapons_tests.inl"

int main() {
    setvbuf(stdout, nullptr, _IONBF, 0);
    g_module = GetModuleHandleW(nullptr);
    wchar_t temp[MAX_PATH];
    GetTempPathW(MAX_PATH, temp);
    g_dir = std::wstring(temp) + L"kerosene_undo_addons_" + std::to_wstring(GetCurrentProcessId()) + L"\\Kerosene\\";
    std::filesystem::create_directories(g_dir + L"game\\data\\ttdb\\ui");
    fclose(_wfopen((g_dir + L"game\\data\\ttdb\\ui\\ttdb_ui.ttpf").c_str(), L"wb"));
    pixtex::g_create = [](const uint32_t*, int, int) { return g_nextTexture++; };  // as ViceHook 0.31.0: from memory, not through files
    pixtex::g_set = [](int, const uint32_t*, int, int) -> BOOL { return TRUE; };
    pixtex::g_resolved = true;
    testSwitchedOff();
    testAllOff();
    testCrash();
    testJobFault();
    testUnregister();
    testInit();
    testShutdown();
    testPartner();
    testEffectsOff();
    testEventRoom();
    testUnload();
    testViceHookFaults();
    testDoor();
    testShares();
    testSpawns();
    testSharedPage();
    testDetailsPage();
    testShareSettings();
    testHandlingCalls();
    testWheels();
    testSirens();
    testRadioLeft();
    testTwoAddons();
    testEveryWay();
    testCarFaults();
    testCarLimits();
    testMarkerHandles();
    testMarkerLooks();
    testPlates();
    testOldCars();
    testCarsPage();
    testFeatures();
    testSoundCalls();
    testStationCalls();
    testStationStays();
    testStationIds();
    testSoundsWhileLoading();
    testWorldList();
    testOwners();
    testBudget();
    testPicture();
    testBodies();
    testClothes();
    testValues();
    testPhone();
    testWeapons();
    testNewCallsOld();
    testMessages();
    testMessageLimits();
    testMessageOwners();
    testPopUps();
    testMessageStops();
    testMessageFaults();
    testMessageDetails();
    testOldMessages();
    testMessagesAndLoading();
    testMessagesPage();
    testMessagesAtRandom();
    testAutomatic();
    testCalls();
    testBadCalls();
    testWholeRow();
    testRowAgain();
    addons::g_addons.clear();
    for (HMODULE h : g_old) if (h) FreeLibrary(h);
    std::error_code ec;
    std::filesystem::remove_all(std::filesystem::path(g_dir).parent_path().parent_path(), ec);  // ours alone: the process id is in its name
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}
