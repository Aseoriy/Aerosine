// API Test: an addon that puts Kerosene's addon API (1.3, and 1.4 where Kerosene has it) through everything it has, to its limits.
//
// Two .asi files come from this one source (build.bat makes both):
//   APITest.asi         Addons > API Test. "Run All Automatic Tests" checks every call it can by itself (good and bad
//                       arguments, the limits, JSON, named events between two addons, a widget's drawing) and writes
//                       results.txt in Kerosene\addons\kerosene.apitest\. Its other pages are a checklist for what only
//                       a player can do (die, get into a car, press a hotkey, click a widget), with live readouts, and
//                       stress tests (thousands of shapes, event floods, a live picture every frame).
//   APITestPartner.asi  (APITEST_PARTNER) a second addon that answers APITest's named events, so addon-to-addon events
//                       are tested for real: pings and pongs, a burst kept in order, a flood counted at the other end,
//                       and a report of its own hotkey (the two addons ask for the same key: only one may get it). It is
//                       a small library too: services (add, echo, fail on purpose, crash on purpose, call back into API
//                       Test, publish one more on request) and an interface, which API Test calls. API Test lists it as
//                       an optional dependency ("? kerosene.apitest.partner"), so the partner starts first.
// It is a test, not an example to copy from: it calls things wrongly on purpose. examples\example-addon is the example.
#include "kerosene_addon.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <deque>
#include <string>
#include <vector>

#if defined(_WIN32) && !defined(APITEST_SIM)
#include <share.h>
#include <windows.h>
#endif

#define AT_VERSION "1.0.0"
#define AT_MAIN_ID "kerosene.apitest"
#define AT_PARTNER_ID "kerosene.apitest.partner"
#ifdef APITEST_PARTNER
#define AT_ID AT_PARTNER_ID
#define AT_NAME "API Test Partner"
#define AT_REQUIRES "kerosene >= 0.13.5"
#else
#define AT_ID AT_MAIN_ID
#define AT_NAME "API Test"
#define AT_REQUIRES "kerosene >= 0.13.5", "? kerosene.apitest.partner >= 1.0"
#endif

// ---- shared helpers ---------------------------------------------------------------------------------------------------
const KeroseneApiV1* A = nullptr;
void* C = nullptr;
double g_now = 0;  // seconds since init (summed tick dt)
long g_frame = 0;

std::string F(const char* f, ...) {
    char b[1024];
    va_list v;
    va_start(v, f);
    vsnprintf(b, sizeof b, f, v);
    va_end(v);
    return b;
}
void putText(char* out, uint32_t cap, const std::string& s) {
    if (!out || !cap) return;
    snprintf(out, cap, "%s", s.c_str());
}
std::string jsonText(const char* s) {  // s as a JSON string, through Kerosene's own json_quote
    std::vector<char> b(strlen(s ? s : "") * 6 + 8);
    A->json_quote(C, s, b.data(), uint32_t(b.size()));
    return b.data();
}
std::string jget(const char* json, const char* path, int* kind = nullptr) {
    char b[512];
    const int k = A->json_get(C, json, path, b, sizeof b);
    if (kind) *kind = k;
    return k == KEROSENE_JSON_NONE ? std::string() : std::string(b);
}

// Files in our data folder (UTF-8 path).
FILE* openFile(const std::string& path, const char* mode) {
#if defined(APITEST_SIM)
    std::string p = path;  // the simulator runs on Linux
    for (char& c : p) if (c == '\\') c = '/';
    return fopen(p.c_str(), mode);
#elif defined(_WIN32)
    wchar_t w[1024], m[8];
    if (!MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, w, 1024)) return nullptr;
    MultiByteToWideChar(CP_UTF8, 0, mode, -1, m, 8);
    return _wfsopen(w, m, _SH_DENYNO);
#else
    return fopen(path.c_str(), mode);
#endif
}
std::string dataDir() {
    char b[1024] = "";
    A->get_data_dir(C, b, sizeof b);
    return b;
}

// The partner's interface (apitest.partner.math): its functions, as its own header would describe them to other addons.
struct PartnerMathV1 {
    uint32_t size;  // sizeof(PartnerMathV1) of the partner's build: newer versions only add to the end
    int32_t(KEROSENE_CALL* add)(int32_t a, int32_t b);
    int32_t(KEROSENE_CALL* mul)(int32_t a, int32_t b);
    const char*(KEROSENE_CALL* version)(void);
};
int crashNow() {  // a fault, on purpose
#ifdef APITEST_SIM
    throw 1;  // the simulator's stand-in for an access violation
#else
    volatile int* p = nullptr;
    return *p;
#endif
}

// ---- the undo test (Kerosene 0.15.0): one of everything, changed by either addon ----------------------------------------
// Kerosene puts back what an addon changed when it stops. Cars and map markers have their calls (API 1.4). For the rest both
// addons use a private table (undo_test.h) until those have theirs. Both change the same things, each to its own values, so it
// shows whose are in the game.
#include "undo_test.h"
const UndoTestV1* U = nullptr;  // null on a Kerosene without it, or without the calls for cars and markers: before 0.15.0
const UndoTestV1* undoTable() {  // before those calls this table was another one
    const UndoTestV1* u = KEROSENE_API_HAS(A, marker_remove) ? static_cast<const UndoTestV1*>(A->get_interface(C, "kerosene.undotest")) : nullptr;
    return u && u->size >= sizeof(UndoTestV1) ? u : nullptr;
}

// What vehicle_handling_set takes, as kerosene_addon.h has it: both ends included.
struct HandlingRange { int32_t field; const char* name; float least, most; };
const HandlingRange kRanges[] = {
    {KEROSENE_HANDLING_MASS, "weight", 10.f, 500000.f}, {KEROSENE_HANDLING_GRIP, "grip", 0.01f, 9.f},
    {KEROSENE_HANDLING_GRIP_BALANCE, "grip balance", 0.f, 1.f}, {KEROSENE_HANDLING_BRAKES, "brakes", 0.01f, 9.f},
    {KEROSENE_HANDLING_BRAKE_BALANCE, "brake balance", 0.f, 1.f}, {KEROSENE_HANDLING_HANDBRAKE, "handbrake", 0.01f, 9.f},
    {KEROSENE_HANDLING_STEERING, "steering", 0.01f, 1.5f}};
HandlingRange rangeOf(int32_t field) {
    for (const HandlingRange& r : kRanges) if (r.field == field) return r;
    if (field == KEROSENE_HANDLING_GEAR(0)) return {field, "reverse gear", -50.f, -0.05f};
    return {field, field == KEROSENE_HANDLING_GEAR(1) ? "first gear" : "gears", 0.05f, 50.f};
}
float inRange(int32_t field, float v) {
    const HandlingRange r = rangeOf(field);
    return std::min<float>(std::max<float>(v, r.least), r.most);
}
// Just outside it. Next to 0 by a step one can see: the very next number may count as 0.
float tooLow(const HandlingRange& r) { return r.least == 0 ? -0.001f : nextafterf(r.least, -INFINITY); }
float tooHigh(const HandlingRange& r) { return r.least == 0 ? r.most + 0.001f : nextafterf(r.most, INFINITY); }
// What the car has now, whoever set it.
bool carRead(const uint64_t car[2], int32_t field, double* out) {
    float v = 0;
    if (A->vehicle_handling_get(C, car, field, &v, nullptr) != KEROSENE_OK) return false;
    *out = v;
    return true;
}
// Why one of the 1.4 calls said no, in words. FEATURE: has_feature's name for it.
std::string whyNot(int32_t r, const char* feature) {
    char why[256] = "";
    if (r == KEROSENE_ERROR && A->has_feature(C, feature, why, sizeof why) == KEROSENE_FEATURE_NO && *why) return why;
    return r == KEROSENE_ERROR ? "refused: KEROSENE_ERROR" : r == KEROSENE_LIMIT ? "no more allowed: KEROSENE_LIMIT" : r == KEROSENE_BAD_HANDLE ? "it's gone" : F("the answer was %d", r);
}

// What both addons change on the car. json: its name in what the partner gets.
struct UndoField { int32_t field; const char *what, *json, *show; double by; };  // by: how close is the same again
const UndoField kUndoFields[] = {
    {KEROSENE_HANDLING_MASS, "the car's weight", "mass", "%.0f kg, was %.0f", 0.01}, {KEROSENE_HANDLING_GRIP, "the car's grip", "grip", "%.2f, was %.2f", 0.02},
    {KEROSENE_HANDLING_BRAKES, "the car's brakes", "brakes", "%.2f, was %.2f", 0.02}, {KEROSENE_HANDLING_STEERING, "the car's steering", "steering", "%.2f, was %.2f", 0.02},
    {KEROSENE_HANDLING_GEAR(1), "the car's first gear", "gear", "%.2f, was %.2f", 0.02}};
constexpr int kUndoFieldCount = int(sizeof kUndoFields / sizeof *kUndoFields);

const uint32_t kMass = 0x4BC594CBu;  // VH_HANDLING_MASS: on_top goes by ViceHook's name of the field
const char* const kExposure = "postfx_exposure";  // 0 on most days: below is darker, above is brighter
const char* const kStationId = "radio_undo_test";  // the same for both addons, so one takes the other's over

struct UndoLook {
    float car[kUndoFieldCount];  // times the car's own: weight, grip, brakes, steering, first gear
    float head, arm;           // the head's scale, the left forearm's turn in degrees
    float exposure;            // added to the picture's own
    const char* preset;
    float strength;
    int hz;                    // the tone
    const char* station;
    uint32_t here, onCar;      // the markers' kinds
    float beside;              // metres its marker stands beside you, so one doesn't hide the other
};
#ifdef APITEST_PARTNER
const UndoLook kLook = {{0.5f, 2.f, 2.f, 1.3f, 1.5f}, 0.6f, -80, 1.f, "w_mod_precip_100_heavyrain", 1.f, 495, "Undo Test Partner FM", KEROSENE_MARKER_KIND_OBJECTIVE, KEROSENE_MARKER_KIND_ICON, 5};
#else
const UndoLook kLook = {{5.f, 0.3f, 0.3f, 0.6f, 0.6f}, 1.8f, 80, -1.5f, "EquipmentNightVision", 0.5f, 330, "Undo Test FM", KEROSENE_MARKER_KIND_PIN, KEROSENE_MARKER_KIND_DOT, 0};
#endif

// Where it all happens, and what the game had there before.
struct UndoPlace {
    uint64_t car[2] = {}, ped[2] = {};
    int32_t inside = 0;  // in the car: only then is there a radio to tune
    float at[3] = {};
    float had[kUndoFieldCount] = {};  // kUndoFields, 0: it can't be read
    float exposure = 0;
};

uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) {
        h += uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s);
        h += h << 10, h ^= h >> 6;
    }
    h += h << 3, h ^= h >> 11, h += h << 15;
    return h;
}
uint32_t boneTag(const char* s) {  // the game's tag of a bone: ElfHash of its upper-case name (ViceHook's main.h)
    uint32_t h = 0;
    for (; *s; ++s) {
        h = (h << 4) + uint8_t(*s >= 'a' && *s <= 'z' ? *s - 32 : *s);
        const uint32_t g = h & 0xF0000000u;
        if (g) h ^= g >> 24;
        h &= ~g;
    }
    return h % 0xFE8F + 0x170;
}
UndoTestKey undoKey(int32_t kind, uint32_t sub = 0, const uint64_t* entity = nullptr) {
    UndoTestKey k;
    memset(&k, 0, sizeof k);
    k.kind = kind, k.sub = sub;
    if (entity) k.entity[0] = entity[0], k.entity[1] = entity[1];
    if (kind == UNDOTEST_STATION) k.id = kStationId;
    return k;
}
UndoTestValue undoValue(float v = 0) {
    UndoTestValue o;
    memset(&o, 0, sizeof o);
    o.f[0] = v;
    return o;
}
bool undoRead(const UndoTestKey& k, double* out) { return U && U->read(C, &k, out) == KEROSENE_OK; }
std::string undoReport() {  // "2 markers, handling on 1 car", "" for nothing
    char b[256] = "";
    if (U) U->report(C, b, sizeof b);
    return b;
}
std::string withSlashOff(std::string dir) {
    while (!dir.empty() && (dir.back() == '\\' || dir.back() == '/')) dir.pop_back();
    return dir;
}

// A soft tone, four seconds of it: whole waves, so it loops without a click. Written once. "" when it can't be.
std::string toneFile() {
    const std::string path = dataDir() + "undo_tone.wav";
    const uint32_t rate = 44100, n = rate * 4, bytes = n * 2;
    if (FILE* f = openFile(path, "rb")) {
        fseek(f, 0, SEEK_END);
        const long have = ftell(f);
        fclose(f);
        if (have == long(bytes + 44)) return path;
    }
    std::vector<uint8_t> w;
    w.reserve(bytes + 44);
    auto put = [&w](uint32_t v, int size) { for (int i = 0; i < size; ++i) w.push_back(uint8_t(v >> (8 * i))); };
    auto tag = [&w](const char* s) { w.insert(w.end(), s, s + 4); };
    tag("RIFF"), put(bytes + 36, 4), tag("WAVE");
    tag("fmt "), put(16, 4), put(1, 2), put(1, 2), put(rate, 4), put(rate * 2, 4), put(2, 2), put(16, 2);  // PCM, one channel, 16 bits
    tag("data"), put(bytes, 4);
    for (uint32_t i = 0; i < n; ++i)
        put(uint16_t(int16_t(6000 * sin(6.283185307179586 * kLook.hz * double(i) / rate))), 2);
    FILE* f = openFile(path, "wb");
    if (!f) return "";
    const bool all = fwrite(w.data(), 1, w.size(), f) == w.size();
    return fclose(f) == 0 && all ? path : "";
}

KeroMarker g_undoMarkers[2] = {};  // this addon's last ones
int32_t g_undoSound = 0;

// Changes one of everything at P to this addon's values. What couldn't be changed, with why; "" when all of it was.
std::string changeOneOfEverything(const UndoPlace& p) {
    std::string missing;
    auto miss = [&missing](const char* what, const std::string& why) { missing += (missing.empty() ? "" : "; ") + std::string(what) + " (" + why + ")"; };
    auto ready = [&miss](int32_t kind, const char* what) {
        char why[160] = "";
        if (U->ready(C, kind, why, sizeof why)) return true;
        miss(what, *why ? why : "this ViceHook can't");
        return false;
    };
    auto set = [&miss](const UndoTestKey& k, const UndoTestValue& v, const char* what) {
        const int32_t r = U->set(C, &k, &v);
        if (r != KEROSENE_OK) miss(what, F("refused, %d", r));
        return r == KEROSENE_OK;
    };
    // The ones from the last time first, or they'd pile up. (Values don't: setting one again replaces it.)
    for (KeroMarker& m : g_undoMarkers) if (m) A->marker_remove(C, m), m = 0;
    if (g_undoSound) U->remove(C, UNDOTEST_SOUND, g_undoSound), g_undoSound = 0;

    if (ready(UNDOTEST_MARKER, "the markers")) {
        int32_t r = A->marker_add(C, p.at[0] + kLook.beside, p.at[1], p.at[2], kLook.here, &g_undoMarkers[0]);
        if (r != KEROSENE_OK) miss("the marker here", whyNot(r, "marker"));
        r = A->marker_add_entity(C, p.car, kLook.onCar, &g_undoMarkers[1]);
        if (r != KEROSENE_OK) miss("the marker on the car", whyNot(r, "marker"));
    }
    const std::string tone = toneFile();
    if (tone.empty()) miss("the tone and the station", "their sound file couldn't be written");
    else {
        if (ready(UNDOTEST_SOUND, "the tone") && U->sound(C, tone.c_str(), p.at, 30, 0.6f, 1, &g_undoSound) != KEROSENE_OK) miss("the tone", "refused");
        if (ready(UNDOTEST_STATION, "the station")) {
            const std::string folder = withSlashOff(dataDir());
            UndoTestValue v = undoValue();
            v.name = kLook.station, v.folder = folder.c_str();
            if (set(undoKey(UNDOTEST_STATION), v, "the station")) {
                v = undoValue();
                v.hash = joaat(kStationId);
                if (p.inside) set(undoKey(UNDOTEST_TUNE), v, "the car's radio");
                else miss("the car's radio", "you're not in the car");
            }
        }
    }
    if (ready(UNDOTEST_HANDLING, "the car"))
        for (int i = 0; i < kUndoFieldCount; ++i) {
            const UndoField& f = kUndoFields[i];
            if (!(p.had[i] > 0)) { miss(f.what, "this car or this ViceHook hasn't got it"); continue; }
            const int32_t r = A->vehicle_handling_set(C, p.car, f.field, inRange(f.field, p.had[i] * kLook.car[i]));
            if (r != KEROSENE_OK) miss(f.what, whyNot(r, "vehicle_handling"));
        }
    if (ready(UNDOTEST_SIREN, "traffic that stops for the car"))
        if (const int32_t r = A->vehicle_siren_traffic(C, p.car, 1); r != KEROSENE_OK) miss("traffic that stops for the car", whyNot(r, "vehicle_siren_traffic"));
    if (ready(UNDOTEST_BONE_MOVE, "your head")) {
        UndoTestValue v = undoValue();
        v.f[3] = v.f[4] = v.f[5] = kLook.head;
        set(undoKey(UNDOTEST_BONE_MOVE, boneTag("SKEL_HEAD"), p.ped), v, "your head");
    }
    if (ready(UNDOTEST_BONE_TURN, "your arm")) {
        UndoTestValue v = undoValue();
        v.f[2] = kLook.arm;
        set(undoKey(UNDOTEST_BONE_TURN, boneTag("SKEL_L_FOREARM"), p.ped), v, "your arm");
    }
    if (ready(UNDOTEST_PICTURE_VALUE, "the brightness"))
        set(undoKey(UNDOTEST_PICTURE_VALUE, joaat(kExposure)), undoValue(p.exposure + kLook.exposure), "the brightness");
    if (ready(UNDOTEST_PRESET, "the picture's look")) {
        UndoTestValue v = undoValue(kLook.strength);
        v.hash = joaat(kLook.preset);
        set(undoKey(UNDOTEST_PRESET), v, "the picture's look");
    }
    return missing;
}

// ---- the limits test (Kerosene 0.15.0): places every addon shares, and only so many for each ----------------------------
// The three that are taken with set: a bone moved by nothing, a camera tile on the phone, a text no part of the game shows.
const char* const kLimitNames[] = {"bones", "phone tiles", "text labels"};
constexpr int kLimits = 3;
static_assert(UNDOTEST_SHARE_BONES == 0 && UNDOTEST_SHARE_TILES == 1 && UNDOTEST_SHARE_LABELS == 2, "the ones taken with set come first");
const int32_t kLimitKinds[kLimits] = {UNDOTEST_BONE_MOVE, UNDOTEST_TILE, UNDOTEST_LABEL};
const uint64_t kCameraIcon = 0xC25D6A6B7CA1E49Full;  // APP_ICON_CAMERA
std::vector<std::string> makeBoneNames() {  // the usual names. Not every body has all of them: one it hasn't got is refused
    std::vector<std::string> v = {"SKEL_ROOT", "SKEL_PELVIS", "SKEL_SPINE_ROOT", "SKEL_SPINE0", "SKEL_SPINE1", "SKEL_SPINE2", "SKEL_SPINE3", "SKEL_NECK_1", "SKEL_HEAD"};
    for (const char* side : {"L", "R"}) {
        for (const char* part : {"CLAVICLE", "UPPERARM", "FOREARM", "HAND", "THIGH", "CALF", "FOOT", "TOE0"}) v.push_back(F("SKEL_%s_%s", side, part));
        for (int f = 0; f < 5; ++f) for (int j = 0; j < 3; ++j) v.push_back(F("SKEL_%s_FINGER%d%d", side, f, j));
    }
    return v;
}
const std::vector<std::string>& boneNames() {
    static const std::vector<std::string> all = makeBoneNames();
    return all;
}
int placesToTry(int which) { return which == UNDOTEST_SHARE_BONES ? int(boneNames().size()) : which == UNDOTEST_SHARE_TILES ? 15 : 200; }
UndoTestKey placeKey(int which, int n, const uint64_t ped[2]) {
#ifdef APITEST_PARTNER
    if (which == UNDOTEST_SHARE_BONES) n = int(boneNames().size()) - 1 - n;  // from the other end, so it needs a place of its own
#endif
    if (which == UNDOTEST_SHARE_BONES) return undoKey(UNDOTEST_BONE_MOVE, boneTag(boneNames()[size_t(n)].c_str()), ped);
    return undoKey(kLimitKinds[which], joaat(F("%s.%d", AT_ID, n).c_str()));
}
int32_t takePlace(int which, int n, const uint64_t ped[2]) {
    const UndoTestKey k = placeKey(which, n, ped);
    UndoTestValue v = undoValue();
    const std::string words = F("Limits Test %d", n);
    if (which == UNDOTEST_SHARE_BONES) v.f[3] = v.f[4] = v.f[5] = 1;
    else if (which == UNDOTEST_SHARE_TILES) v.hash = kCameraIcon;
    else v.name = words.c_str();
    return U->set(C, &k, &v);
}
void leavePlace(int which, int n, const uint64_t ped[2]) {
    const UndoTestKey k = placeKey(which, n, ped);
    U->unset(C, &k);
}

#ifdef APITEST_SIM
const char at_requires[][KEROSENE_MAX_REQUIRE] = {AT_REQUIRES, ""};  // the simulator loads it without the export
#endif

#ifdef APITEST_PARTNER
// =======================================================================================================================
// The partner: answers APITest's named events.
// =======================================================================================================================
KeroHotkey g_hk = 0;
KeroHud g_hud = 0;
KeroTexture g_picture = 0;
int g_flood = 0, g_got = 0;

void KEROSENE_CALL onNamed(void*, const KeroEventV1* e) {
    const KeroNamedEventV1* n = static_cast<const KeroNamedEventV1*>(e->data);
    ++g_got;
    if (!strcmp(n->name, "apitest.ping")) {
        // Back with the same number and text, and who we were told sent it.
        const std::string num = jget(n->json, "n"), text = jget(n->json, "text");
        const std::string j = "{\"n\":" + (num.empty() ? std::string("0") : num) + ",\"text\":" + jsonText(text.c_str()) +
                              ",\"seen_sender\":" + jsonText(n->sender) + "}";
        A->emit_event(C, "apitest.pong", j.c_str());
    } else if (!strcmp(n->name, "apitest.flood")) {
        ++g_flood;
    } else if (!strcmp(n->name, "apitest.flood_done")) {
        A->emit_event(C, "apitest.flood_count", F("{\"n\":%d}", g_flood).c_str());
        g_flood = 0;
    } else if (!strcmp(n->name, "apitest.report_request")) {
        KeroHotkeyInfoV1 hi;
        memset(&hi, 0, sizeof hi);
        hi.size = sizeof hi;
        A->hotkey_get_info(C, g_hk, &hi);
        A->emit_event(C, "apitest.report", F("{\"version\":\"%s\",\"hotkey\":%u,\"hotkey_key\":%u,\"hotkey_mods\":%u,"
                                              "\"hud\":%u,\"got\":%d}", AT_VERSION, g_hk, hi.key, hi.mods, g_hud, g_got).c_str());
    }
}
void KEROSENE_CALL drawPartner(void*, const KeroHudFrameV1* f) {
    KeroBoxStyleV1 s;
    memset(&s, 0, sizeof s);
    s.size = sizeof s, s.fill = 0x203040C0, s.radius = 8;
    A->draw_box(C, 0, 0, f->width, f->height, &s);
    A->draw_text(C, 12, f->height / 2, F("Partner: %d events", g_got).c_str(), 22, 0xFFFFFFFF, KEROSENE_TEXT_MIDDLE);
}

// Services: the partner is a small library too, for API Test's "Services and dependencies" checks.
int g_served = 0;
int32_t KEROSENE_CALL pAdd(void*, const KeroCallV1* c) {
    ++g_served;
    int ka = 0, kb = 0;
    const std::string a = jget(c->json, "a", &ka), b = jget(c->json, "b", &kb);
    if (ka != KEROSENE_JSON_NUMBER || kb != KEROSENE_JSON_NUMBER) return KEROSENE_BAD_ARG;
    return A->call_reply(C, c, F("{\"sum\":%g}", atof(a.c_str()) + atof(b.c_str())).c_str());
}
int32_t KEROSENE_CALL pEcho(void*, const KeroCallV1* c) {  // back: the arguments, the caller and the name it was called by
    ++g_served;
    const std::string j = "{\"args\":" + std::string(c->json, c->json_length) + ",\"caller\":" + jsonText(c->caller) +
                          ",\"name\":" + jsonText(c->name) + "}";
    return A->call_reply(C, c, j.c_str());
}
int32_t KEROSENE_CALL pFail(void*, const KeroCallV1* c) {  // a code of its own, with an error to read
    ++g_served;
    A->call_reply(C, c, "{\"error\":\"on purpose\"}");
    return 123;
}
int32_t KEROSENE_CALL pCrash(void*, const KeroCallV1*) { return crashNow(); }  // Kerosene blames this addon, not the caller
int32_t KEROSENE_CALL pNested(void*, const KeroCallV1* c) {  // calls back into API Test while API Test's own call waits
    ++g_served;
    const char* r = nullptr;
    const int32_t k = A->call(C, "apitest.main.square", c->json, &r);
    if (k != KEROSENE_OK) return k;
    return A->call_reply(C, c, ("{\"via\":\"partner\",\"square\":" + jget(r, "square") + "}").c_str());
}
int32_t KEROSENE_CALL pToggle(void*, const KeroCallV1* c) {  // {"on": true}: publishes apitest.partner.temp; false: takes it away
    ++g_served;
    const bool on = jget(c->json, "on") == "true";
    const int32_t r = on ? A->publish(C, "apitest.partner.temp", pEcho, nullptr) : A->unpublish(C, "apitest.partner.temp");
    A->call_reply(C, c, F("{\"result\":%d}", r).c_str());
    return r;
}
// {"do":"on"} changes what API Test's Undo Test changed, to the partner's values; "off" undoes the partner's; "mass" sets only
// the car's (the automatic run); "objective" shows an objective; "share" takes one place of each shared limit, says in "missing" what it got (0,0,0: all three), and
// gives them back; anything else only answers. Always back: what the partner has on, and what it couldn't change.
int32_t KEROSENE_CALL pUndo(void*, const KeroCallV1* c) {
    ++g_served;
    if (!U) return KEROSENE_NOT_FOUND;
    const std::string what = jget(c->json, "do");
    auto num = [c](const char* name) { return float(atof(jget(c->json, name).c_str())); };
    auto word = [c](const char* name) { return uint64_t(strtoull(jget(c->json, name).c_str(), nullptr, 16)); };
    UndoPlace p;
    p.car[0] = word("car0"), p.car[1] = word("car1"), p.ped[0] = word("ped0"), p.ped[1] = word("ped1");
    p.inside = num("inside") != 0;
    p.at[0] = num("x"), p.at[1] = num("y"), p.at[2] = num("z");
    for (int i = 0; i < kUndoFieldCount; ++i) p.had[i] = num(kUndoFields[i].json);
    p.exposure = num("exposure");
    std::string missing;
    int32_t r = KEROSENE_OK;
    if (what == "on") missing = changeOneOfEverything(p);
    else if (what == "off") r = U->clear(C);
    else if (what == "mass") r = A->vehicle_handling_set(C, p.car, KEROSENE_HANDLING_MASS, p.had[0]);
    else if (what == "objective") r = KEROSENE_API_HAS(A, game_info) ? A->game_show(C, KEROSENE_GAME_OBJECTIVE, "API Test Partner: an objective", nullptr) : KEROSENE_NOT_FOUND;
    else if (what == "share") {
        for (int which = 0; which < kLimits; ++which) {
            int32_t got = KEROSENE_ERROR;
            int n = 0;
            for (; n < placesToTry(which); ++n)  // a bone this body hasn't got is an error: the next one then
                if ((got = takePlace(which, n, p.ped)) != KEROSENE_ERROR || which != UNDOTEST_SHARE_BONES) break;
            if (got == KEROSENE_OK) leavePlace(which, n, p.ped);
            missing += F("%s%d", which ? "," : "", got);
        }
    }
    A->call_reply(C, c, ("{\"on\":" + jsonText(undoReport().c_str()) + ",\"missing\":" + jsonText(missing.c_str()) + "}").c_str());
    return r;
}
// This addon's own handles: API Test tries them as if they were its own. {"marker": true} puts a marker on the map for that,
// false takes it off, in the same frame. removed: what marker_remove answered.
KeroMarker g_lent = 0;
int32_t KEROSENE_CALL pHandles(void*, const KeroCallV1* c) {
    ++g_served;
    const std::string marker = jget(c->json, "marker");
    int32_t removed = KEROSENE_BAD_HANDLE;
    if (g_lent && !marker.empty()) removed = A->marker_remove(C, g_lent), g_lent = 0;
    float at[4];
    if (marker == "true" && KEROSENE_API_HAS(A, marker_remove) && A->get_player_position(C, at) == KEROSENE_OK) A->marker_add(C, at[0], at[1], at[2], KEROSENE_MARKER_KIND_PIN, &g_lent);
    return A->call_reply(C, c, F("{\"hud\":%u,\"hotkey\":%u,\"picture\":%u,\"marker\":%u,\"removed\":%d}", g_hud, g_hk, g_picture, g_lent, removed).c_str());
}
int32_t KEROSENE_CALL mathAdd(int32_t a, int32_t b) { return a + b; }
int32_t KEROSENE_CALL mathMul(int32_t a, int32_t b) { return a * b; }
const char* KEROSENE_CALL mathVersion(void) { return AT_VERSION; }
const PartnerMathV1 g_math = {sizeof(PartnerMathV1), mathAdd, mathMul, mathVersion};

int32_t KEROSENE_CALL at_info(KeroseneAddonInfoV1* o) {
    o->abi_major = 1, o->abi_minor = 3;
    snprintf(o->id, sizeof o->id, "%s", AT_ID);
    snprintf(o->name, sizeof o->name, "%s", AT_NAME);
    snprintf(o->version, sizeof o->version, "%s", AT_VERSION);
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL at_init(const KeroseneApiV1* api) {
    A = api, C = api->context;
    if (!KEROSENE_API_HAS(api, addon_info)) return KEROSENE_UNSUPPORTED_ABI;
    g_lent = 0;
    U = undoTable();
    const KeroMenu m = A->menu_create(C, "API Test Partner");
    A->add_info(C, m, "What This Is", "Answers API Test's named events, and offers services it calls. Run the tests from Addons > API Test.",
                [](void*, char* out, uint32_t cap) { putText(out, cap, F("%d events heard", g_got)); }, nullptr);
    A->add_info(C, m, "Services", "apitest.partner.add, .echo, .fail, .crash, .nested, .toggle and .undo, and the interface apitest.partner.math.",
                [](void*, char* out, uint32_t cap) { putText(out, cap, F("%d calls answered", g_served)); }, nullptr);
    A->add_info(C, m, "Changes On Now", "What API Test's Undo Test page had it change. Kerosene undoes it when this addon stops.",
                [](void*, char* out, uint32_t cap) { const std::string on = undoReport(); putText(out, cap, on.empty() ? "nothing" : on); }, nullptr);
    A->publish(C, "apitest.partner.add", pAdd, nullptr);
    A->publish(C, "apitest.partner.echo", pEcho, nullptr);
    A->publish(C, "apitest.partner.fail", pFail, nullptr);
    A->publish(C, "apitest.partner.crash", pCrash, nullptr);
    A->publish(C, "apitest.partner.nested", pNested, nullptr);
    A->publish(C, "apitest.partner.toggle", pToggle, nullptr);
    A->publish(C, "apitest.partner.undo", pUndo, nullptr);
    A->publish(C, "apitest.partner.handles", pHandles, nullptr);
    const uint32_t pixel = 0xFF;
    g_picture = A->texture_create(C, 1, 1, &pixel);
    A->publish_interface(C, "apitest.partner.math", &g_math);
    A->subscribe_named(C, "apitest.*", onNamed, nullptr);
    // The same hotkey as API Test's own Test Hotkey: one of the two addons must end up without it.
    KeroHotkeyDescV1 d;
    memset(&d, 0, sizeof d);
    d.size = sizeof d, d.id = "same-as-api-test", d.name = "Same Key as API Test";
    d.description = "Asks for Ctrl+Shift+T, as API Test's Test Hotkey does: only one of them may have it.";
    d.key = 'T', d.mods = KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT;
    g_hk = A->register_hotkey(C, &d);
    A->add_hotkey_row(C, m, g_hk);
    // A widget with the same id as one of API Test's: ids are per addon, so both exist.
    KeroHudDescV1 h;
    memset(&h, 0, sizeof h);
    h.size = sizeof h, h.id = "gallery", h.name = "Partner Widget", h.width = 260, h.height = 50;
    h.anchor = KEROSENE_ANCHOR_TOP_RIGHT, h.x = -20, h.y = 300, h.redraw_hz = 4, h.flags = KEROSENE_HUD_OFF_BY_DEFAULT;
    h.draw = drawPartner;
    g_hud = A->hud_create(C, &h);
    return KEROSENE_OK;
}
void KEROSENE_CALL at_shutdown() {}

#else
// =======================================================================================================================
// API Test
// =======================================================================================================================

// ---- results ----------------------------------------------------------------------------------------------------------
struct Result { std::string section, name, status, detail; };
std::vector<Result> g_res;
std::string g_section;
int g_pass = 0, g_fail = 0, g_skip = 0;
void section(const char* s) { g_section = s; }
bool ok(bool c, const std::string& name, const std::string& detail = "") {
    g_res.push_back({g_section, name, c ? "PASS" : "FAIL", detail});
    (c ? g_pass : g_fail)++;
    if (!c) A->log(C, KEROSENE_LOG_WARNING, ("FAIL " + g_section + ": " + name + (detail.empty() ? "" : " (" + detail + ")")).c_str());
    return c;
}
void skip(const std::string& name, const std::string& why) { g_res.push_back({g_section, name, "SKIP", why}); ++g_skip; }
void note(const std::string& name, const std::string& what) { g_res.push_back({g_section, name, "INFO", what}); }
bool eqs(const std::string& got, const std::string& want, const std::string& name) {
    return ok(got == want, name, got == want ? "" : "got \"" + got + "\", wanted \"" + want + "\"");
}

// ---- pages and state --------------------------------------------------------------------------------------------------
KeroMenu g_main, g_failPage, g_eventsPage, g_hudPage, g_inputPage, g_namedPage, g_stressPage, g_workshopPage, g_scratch, g_servicesPage, g_undoPage, g_limitsPage, g_featuresPage, g_carsPage, g_messagesPage, g_worldPage;
KeroItem g_runItem;
std::string g_lastRun = "not run yet";

// Seen events (the checklist): count and the last one's data, by KEROSENE_EVENT_* type.
struct Seen { int count = 0; std::string last; };
Seen g_seen[27];
struct Named { std::string name, sender, json; };
std::deque<Named> g_recentNamed;
int g_namedTotal = 0;
int32_t g_listenAll = 0;

// HUD widgets
KeroHud g_gallery = 0, g_markers = 0, g_click = 0, g_inputHud = 0, g_stressHud = 0, g_demand = 0;
bool g_galleryOn = false, g_markersOn = false, g_clickOn = false, g_inputOn = false, g_stressOn = false, g_galleryBig = true;
int g_clicks = 0, g_demandDraws = 0, g_demandValue = 0, g_galleryEdits = 0;
KeroTexture g_live = 0, g_bmp = 0;
int g_liveSize = 128;
std::vector<uint32_t> g_livePx;
int g_stressShapes = 0, g_stressTexts = 0;

// Frame times (last second)
std::deque<double> g_dts;

// Hotkeys
KeroHotkey g_hkTest = 0, g_hkVehicle = 0, g_hkFoot = 0, g_hkOff = 0, g_hkPolled = 0, g_hkInMenu = 0;
int g_hkDown = 0, g_hkUp = 0, g_hkRepeat = 0, g_hkVehicleN = 0, g_hkFootN = 0, g_hkOffN = 0, g_hkPolledN = 0, g_hkInMenuN = 0;

// Input readouts
std::string g_lastKey = "none yet", g_typed;
double g_captureUntil = 0, g_blockUntil = 0;
uint32_t g_captureWhat = 0, g_captureGot = 0;
int32_t g_blockResult = -1;
float g_wheel = 0;

// Stress
double g_floodUntil = 0, g_hkChurnUntil = 0, g_hudChurnUntil = 0, g_texChurnUntil = 0;
long g_floodSent = 0, g_floodFull = 0, g_churned = 0, g_churnFailed = 0;

// Partner
bool g_partner = false;
std::string g_partnerReport;
int g_pongs = 0;
std::vector<int> g_pongOrder;
std::string g_pongText, g_pongSeenSender;
int g_floodCount = -1;
int g_ownEcho = 0;  // our own events coming back to us: must stay 0
long g_pingFrame = 0, g_pongFrame = 0;

// ---- the automatic run (a few stages over several frames) -----------------------------------------------------------
enum Stage { IDLE, SECTIONS, PING, BURST, FLOOD, FLOOD_NEXT, FLOOD_WAIT, SVC_ON, SVC_WAIT, BAD, BAD_JOB, OLD, DRAW, UNDO, MESSAGES, UNDO_ON, UNDO_OFF, UNDO_NONAME, FOLDER, DONE };
Stage g_stage = IDLE;
long g_stageFrame = 0;
int g_floodSentAuto = 0;
bool g_floodNextOk = false;
KeroHud g_selfHud = 0;
bool g_selfDrawn = false, g_selfDone = false;
int32_t g_autoSub = 0;

void setStage(Stage s) { g_stage = s, g_stageFrame = g_frame; }
long inStage() { return g_frame - g_stageFrame; }

// ---- Sections -------------------------------------------------------------------------------------------------------
void testTable() {
    section("API table");
    ok(A->abi_major == 1, "abi_major is 1", F("%u", A->abi_major));
    ok(A->abi_minor >= 3, "abi_minor is 3 or more", F("1.%u", A->abi_minor));
    const unsigned upTo13 = unsigned(offsetof(KeroseneApiV1, get_game_dir));  // get_game_dir: the first 1.4 call
    ok(A->size >= upTo13, "size covers every 1.3 call", F("%u of %u bytes", A->size, upTo13));
    ok(A->kerosene_version && *A->kerosene_version, "kerosene_version is set", A->kerosene_version ? A->kerosene_version : "(null)");
    note("Kerosene", F("%s (%u.%u.%u), game build %u, init_reason %u", A->kerosene_version ? A->kerosene_version : "?",
                       A->kerosene_major, A->kerosene_minor, A->kerosene_patch, A->game_build, A->init_reason));
}

void testBasics() {
    section("Pages, rows and the rest (1.0 to 1.2)");
    ok(A->add_action(C, 0, "x", "", [](void*) {}, nullptr) == 0, "add_action on page 0 refused");
    ok(A->add_action(C, 0x7FFFFFF, "x", "", [](void*) {}, nullptr) == 0, "add_action on a page that isn't ours refused");
    ok(A->item_set_label(C, 0, "x") != KEROSENE_OK, "item_set_label on row 0 refused");
    ok(A->item_remove(C, 0x7FFFFFF) != KEROSENE_OK, "item_remove on a row that isn't ours refused");
    const KeroItem r = A->add_action(C, g_scratch, "Scratch", "", [](void*) {}, nullptr);
    ok(r != 0, "add_action on our own page works");
    ok(A->item_set_label(C, r, "Scratch Renamed") == KEROSENE_OK, "item_set_label works");
    ok(A->item_remove(C, r) == KEROSENE_OK, "item_remove works");
    ok(A->item_set_label(C, r, "x") != KEROSENE_OK, "a removed row's handle stops working");
    ok(A->menu_clear(C, g_scratch) == KEROSENE_OK, "menu_clear works");
    char tiny[4];  // not "small": a Windows header has a macro of that name
    ok(A->get_data_dir(C, tiny, sizeof tiny) == KEROSENE_LIMIT, "get_data_dir into 4 bytes: KEROSENE_LIMIT");
    const std::string dir = dataDir();
    ok(!dir.empty() && (dir.back() == '\\' || dir.back() == '/'), "get_data_dir ends with a backslash", dir);
    ok(dir.find(AT_ID) != std::string::npos, "the data folder is named after our id", dir);
    float pos[4] = {0, 0, 0, 0};
    const int32_t pr = A->get_player_position(C, pos);
    ok(pr == KEROSENE_OK || pr == KEROSENE_ERROR, "get_player_position answers", F("%d: %.1f %.1f %.1f, heading %.2f", pr, pos[0], pos[1], pos[2], pos[3]));
    ok(A->model_key(C, "") == 0, "model_key(\"\") is 0");
    ok(A->model_key(C, std::string(300, 'a').c_str()) == 0, "model_key of a 300-letter name is 0");
    ok(A->model_kind(C, 0) == -1, "model_kind(0) is -1");
    uint64_t out[2] = {1, 1};
    ok(A->spawn_vehicle(C, 1, pos[0], pos[1], pos[2], 0, out) == KEROSENE_NOT_IN_JOB, "spawn_vehicle outside a job: KEROSENE_NOT_IN_JOB");
    ok(out[0] == 0 && out[1] == 0, "and its out_handle is zeroed");
    const uint64_t bogus[2] = {0x1234, 0x5678};
    ok(A->delete_spawned(C, bogus) == KEROSENE_BAD_HANDLE, "delete_spawned of something not ours: KEROSENE_BAD_HANDLE");
    ok(A->post_job(C, "nothing", nullptr, nullptr) != KEROSENE_OK, "post_job with no function refused");
    note("get_state", F("0x%x", A->get_state(C)));
}

struct JCase { const char* path; int kind; const char* want; };
void testJson() {
    section("JSON: json_get and json_quote");
    const char* doc =
        "{\"s\":\"hi \\\"q\\\" \\u00e9\\n\",\"n\":-12.5,\"i\":42,\"big\":12345678901,\"e\":1e3,\"t\":true,\"f\":false,"
        "\"z\":null,\"a\":[1,\"two\",{\"x\":3}],\"o\":{\"k\":\"v\",\"deep\":{\"deeper\":[[0,1],[2,3]]}},\"empty\":{},"
        "\"ea\":[],\"uni\":\"\xE6\x97\xA5\xE6\x9C\xAC\",\"dot.key\":1}";
    const JCase cases[] = {
        {"s", KEROSENE_JSON_STRING, "hi \"q\" \xC3\xA9\n"}, {"n", KEROSENE_JSON_NUMBER, "-12.5"},
        {"i", KEROSENE_JSON_NUMBER, "42"}, {"big", KEROSENE_JSON_NUMBER, "12345678901"}, {"e", KEROSENE_JSON_NUMBER, "1000"},
        {"t", KEROSENE_JSON_BOOL, "true"}, {"f", KEROSENE_JSON_BOOL, "false"}, {"z", KEROSENE_JSON_NULL, "null"},
        {"a", KEROSENE_JSON_ARRAY, "[1,\"two\",{\"x\":3}]"}, {"a.#", KEROSENE_JSON_NUMBER, "3"},
        {"a.0", KEROSENE_JSON_NUMBER, "1"}, {"a.1", KEROSENE_JSON_STRING, "two"}, {"a.2.x", KEROSENE_JSON_NUMBER, "3"},
        {"a.3", KEROSENE_JSON_NONE, ""}, {"a.-1", KEROSENE_JSON_NONE, ""}, {"a.x", KEROSENE_JSON_NONE, ""},
        {"o.k", KEROSENE_JSON_STRING, "v"}, {"o.#", KEROSENE_JSON_NUMBER, "2"},
        {"o.deep.deeper.1.0", KEROSENE_JSON_NUMBER, "2"}, {"o.deep.deeper.#", KEROSENE_JSON_NUMBER, "2"},
        {"empty", KEROSENE_JSON_OBJECT, "{}"}, {"empty.#", KEROSENE_JSON_NUMBER, "0"}, {"ea", KEROSENE_JSON_ARRAY, "[]"},
        {"ea.#", KEROSENE_JSON_NUMBER, "0"}, {"uni", KEROSENE_JSON_STRING, "\xE6\x97\xA5\xE6\x9C\xAC"},
        {"nope", KEROSENE_JSON_NONE, ""}, {"s.x", KEROSENE_JSON_NONE, ""}, {"z.x", KEROSENE_JSON_NONE, ""},
        {"s.#", KEROSENE_JSON_NUMBER, "10"}, {"uni.#", KEROSENE_JSON_NUMBER, "6"}, {"i.#", KEROSENE_JSON_NONE, ""},
        {"o..k", KEROSENE_JSON_NONE, ""}, {"dot.key", KEROSENE_JSON_NONE, ""},
    };
    for (const JCase& c : cases) {
        int k = 99;
        const std::string got = jget(doc, c.path, &k);
        const bool good = k == c.kind && got == c.want;
        ok(good, F("json_get \"%s\"", c.path), good ? "" : F("kind %d \"%s\", wanted %d \"%s\"", k, got.c_str(), c.kind, c.want));
    }
    int k = 99;
    jget(doc, "", &k);
    ok(k == KEROSENE_JSON_OBJECT, "json_get \"\": the whole document, an object");
    ok(jget("5", "", &k) == "5" && k == KEROSENE_JSON_NUMBER, "a bare number");
    ok(jget("[10,20]", "1", &k) == "20", "an array at the top");
    ok(jget("\"str\"", "", &k) == "str" && k == KEROSENE_JSON_STRING, "a bare string");
    char b[16];
    for (const char* bad : {"{", "", "{\"a\":}", "[1,2", "{\"a\" 1}", "nul", "{'a':1}", "{\"a\":1}x", "01"})
        ok(A->json_get(C, bad, "", b, sizeof b) == KEROSENE_JSON_NONE && !*b, F("not JSON: \"%s\" is NONE, out empty", bad));
    ok(A->json_get(C, nullptr, "", b, sizeof b) == KEROSENE_JSON_NONE, "json_get(NULL) is NONE");
    ok(A->json_get(C, doc, nullptr, b, sizeof b) == KEROSENE_JSON_OBJECT, "a NULL path is the whole value");
    ok(A->json_get(C, doc, "i", nullptr, 0) == KEROSENE_JSON_NUMBER, "no out buffer: the kind still comes back");
    char c3[3];
    ok(A->json_get(C, doc, "s", c3, sizeof c3) == KEROSENE_JSON_STRING && std::string(c3) == "hi", "cut to 3 bytes: \"hi\"");
    char c4[4];
    ok(A->json_get(C, doc, "uni", c4, sizeof c4) == KEROSENE_JSON_STRING && std::string(c4) == "\xE6\x97\xA5", "cut at a whole character (3 of 6 bytes)");
    char c5[5];
    A->json_get(C, doc, "uni", c5, sizeof c5);
    ok(std::string(c5) == "\xE6\x97\xA5", "never half a character (4 bytes: still one)");
    // Nesting: 64 levels is the most (deeper isn't read: no stack overflow from a hostile sender).
    auto nested = [](int levels) {
        std::string s;
        for (int i = 0; i < levels; ++i) s += "{\"d\":";
        s += "7";
        for (int i = 0; i < levels; ++i) s += "}";
        return s;
    };
    std::string path;
    for (int i = 0; i < 64; ++i) path += i ? ".d" : "d";
    ok(jget(nested(64).c_str(), path.c_str()) == "7", "64 levels deep: read");
    ok(A->json_get(C, nested(65).c_str(), "", b, sizeof b) == KEROSENE_JSON_NONE, "65 levels deep: NONE");
    std::string arr = "[";
    for (int i = 0; i < 5000; ++i) arr += (i ? "," : "") + std::to_string(i * 2);
    arr += "]";
    ok(jget(arr.c_str(), "#") == "5000" && jget(arr.c_str(), "4999") == "9998", "an array of 5,000: count and the last");
    std::string bombs;
    for (int i = 0; i < 100000; ++i) bombs += '[';
    ok(A->json_get(C, bombs.c_str(), "", b, sizeof b) == KEROSENE_JSON_NONE, "100,000 open brackets: NONE, no crash");
    // Speed: the same text read many times (Kerosene keeps the last one parsed).
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 2000; ++i) A->json_get(C, arr.c_str(), "2500", b, sizeof b);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ok(ms < 200, "2,000 reads of a 5,000-item array", F("%.1f ms", ms));

    // json_quote
    char q[64];
    uint32_t n = A->json_quote(C, "plain", q, sizeof q);
    ok(std::string(q) == "\"plain\"" && n == 7, "json_quote plain", q);
    A->json_quote(C, "a\"b\\c\n\t\x01", q, sizeof q);
    eqs(q, "\"a\\\"b\\\\c\\n\\t\\u0001\"", "json_quote escapes quotes, backslashes and control characters");
    n = A->json_quote(C, "abcdef", q, 4);
    ok(n == 8 && std::string(q) == "\"ab", "json_quote cut: the whole length comes back", F("%u \"%s\"", n, q));
    ok(A->json_quote(C, "abc", nullptr, 0) == 5, "json_quote with no buffer: just the length");
    A->json_quote(C, nullptr, q, sizeof q);
    eqs(q, "\"\"", "json_quote(NULL) is \"\"");
    // Round trip: whatever goes through json_quote comes back out of json_get as it was.
    const char* trips[] = {"", "x", "\"", "\\", "\\\"", "line\nbreak\r\ttab", "\x01\x02\x1f", "\xC3\xA9t\xC3\xA9 \xE6\x97\xA5\xE6\x9C\xAC",
                           "\xF0\x9F\x9A\x97 car", "{\"not\":\"json\"}", "</script>", "a\x7f" "b"};
    int good = 0;
    for (const char* t : trips) good += jget(("{\"v\":" + jsonText(t) + "}").c_str(), "v") == t;
    ok(good == int(sizeof trips / sizeof *trips), "json_quote then json_get gives the text back", F("%d of %d", good, int(sizeof trips / sizeof *trips)));
}

void KEROSENE_CALL nothingEvent(void*, const KeroEventV1*) {}
void testNamesAndSubs() {
    section("Named events: what's refused");
    for (const char* bad : {"", "has space", "slash/no", "question?", "uml\xC3\xA4ut", "player_died", "player_spawned", "entered_vehicle",
                            "left_vehicle", "wanted_changed", "mission_started", "save_done", "menu_opened", "menu_closed",
                            "mod_loaded", "mods_reloading", "kerosene.anything", "kerosene.menu_opened"})
        ok(A->emit_event(C, bad, "{}") == KEROSENE_BAD_ARG, F("emit_event \"%s\" refused", bad));
    ok(A->emit_event(C, nullptr, "{}") == KEROSENE_BAD_ARG, "emit_event NULL name refused");
    ok(A->emit_event(C, std::string(129, 'a').c_str(), "{}") == KEROSENE_BAD_ARG, "a 129-character name refused");
    ok(A->emit_event(C, std::string(128, 'a').c_str(), "{}") == KEROSENE_OK, "a 128-character name sent");
    ok(A->emit_event(C, "apitest.Every_char-0:9.x", "{}") == KEROSENE_OK, "letters, digits and _ - : . are fine");
    ok(A->emit_event(C, "Player_Died", "{}") == KEROSENE_OK, "names are exact: Player_Died isn't player_died");
    for (const char* bad : {"{bad", "[1,2", "{\"a\":}", "undefined", "{} {}", "{\"a\":1,}", "'single'"})
        ok(A->emit_event(C, "apitest.bad_json", bad) == KEROSENE_BAD_ARG, F("JSON \"%s\" refused", bad));
    ok(A->emit_event(C, "apitest.null_json", nullptr) == KEROSENE_OK, "NULL JSON sent (as null)");
    ok(A->emit_event(C, "apitest.empty_json", "") == KEROSENE_OK, "\"\" JSON sent (as null)");
    for (const char* good : {"0", "\"s\"", "[]", "true", "null", " { \"spaced\" : 1 } "})
        ok(A->emit_event(C, "apitest.scalar", good) == KEROSENE_OK, F("JSON %s sent", good));
    const std::string big = "\"" + std::string(32766, 'x') + "\"", tooBig = "\"" + std::string(32767, 'x') + "\"";
    ok(A->emit_event(C, "apitest.size_ok", big.c_str()) == KEROSENE_OK, "32,768 bytes of JSON sent");
    ok(A->emit_event(C, "apitest.size_bad", tooBig.c_str()) == KEROSENE_BAD_ARG, "32,769 bytes refused");

    section("Subscriptions");
    for (const char* bad : {"", "a*b", "*x", "a b", "**", "a.**"})
        ok(A->subscribe_named(C, bad, nothingEvent, nullptr) == 0, F("subscribe_named \"%s\" refused", bad));
    ok(A->subscribe_named(C, std::string(129, 'a').c_str(), nothingEvent, nullptr) == 0, "a 129-character pattern refused");
    ok(A->subscribe_named(C, "apitest.x", nullptr, nullptr) == 0, "subscribe_named with no function refused");
    ok(A->subscribe_named(C, nullptr, nothingEvent, nullptr) == 0, "subscribe_named NULL refused");
    for (const char* good : {"exact.name", "prefix.*", "*", "player_died", "kerosene.menu_opened"}) {
        const int32_t s = A->subscribe_named(C, good, nothingEvent, nullptr);
        ok(s > 0 && A->unsubscribe(C, s) == KEROSENE_OK, F("subscribe_named \"%s\" and unsubscribe", good));
    }
    for (uint32_t t = KEROSENE_EVENT_MENU_OPENED; t <= KEROSENE_EVENT_PED_DRESSED; ++t) {
        const int32_t s = A->subscribe(C, t, nothingEvent, nullptr);
        ok(s > 0 && A->unsubscribe(C, s) == KEROSENE_OK, F("subscribe to event type %u", t));
    }
    for (uint32_t t : {0u, 27u, 1000u, 0xFFFFFFFFu}) ok(A->subscribe(C, t, nothingEvent, nullptr) == 0, F("event type %u refused", t));
    ok(A->subscribe(C, KEROSENE_EVENT_PLAYER_DIED, nullptr, nullptr) == 0, "subscribe with no function refused");
    const int32_t once = A->subscribe(C, KEROSENE_EVENT_PLAYER_DIED, nothingEvent, nullptr);
    A->unsubscribe(C, once);
    ok(A->unsubscribe(C, once) != KEROSENE_OK, "unsubscribe twice: the second refused");
    ok(A->unsubscribe(C, 0) != KEROSENE_OK && A->unsubscribe(C, -5) != KEROSENE_OK, "unsubscribe 0 and -5 refused");
    // The limit: as many as Max Event Subscriptions allows, then 0.
    std::vector<int32_t> subs;
    for (int i = 0; i < 1000; ++i) {
        const int32_t s = (i & 1) ? A->subscribe(C, KEROSENE_EVENT_TELEPORTED, nothingEvent, nullptr) : A->subscribe_named(C, "lim.*", nothingEvent, nullptr);
        if (!s) break;
        subs.push_back(s);
    }
    ok(!subs.empty() && subs.size() < 1000, "subscriptions stop at the limit", F("%d more fitted", int(subs.size())));
    int freed = 0;
    for (int32_t s : subs) freed += A->unsubscribe(C, s) == KEROSENE_OK;
    ok(freed == int(subs.size()), "and all of them unsubscribe");
    const int32_t again = A->subscribe(C, KEROSENE_EVENT_TELEPORTED, nothingEvent, nullptr);
    ok(again > 0, "room again after unsubscribing");
    A->unsubscribe(C, again);
}

void KEROSENE_CALL drawNothing(void*, const KeroHudFrameV1*) {}
KeroHudDescV1 hudDesc(const char* id, KeroHudDrawFn draw) {
    KeroHudDescV1 d;
    memset(&d, 0, sizeof d);
    d.size = sizeof d, d.id = id, d.name = id, d.width = 100, d.height = 50, d.draw = draw;
    return d;
}
void testHud() {
    section("HUD widgets");
    ok(A->hud_create(C, nullptr) == 0, "hud_create(NULL) refused");
    KeroHudDescV1 d = hudDesc("t.one", drawNothing);
    d.size = 0;
    ok(A->hud_create(C, &d) == 0, "a desc with size 0 refused");
    d = hudDesc("", drawNothing);
    ok(A->hud_create(C, &d) == 0, "an empty id refused");
    d = hudDesc(nullptr, drawNothing);
    ok(A->hud_create(C, &d) == 0, "no id refused");
    d = hudDesc("bad id!", drawNothing);
    ok(A->hud_create(C, &d) == 0, "an id with a space and ! refused");
    const std::string longId(65, 'w');
    d = hudDesc(longId.c_str(), drawNothing);
    ok(A->hud_create(C, &d) == 0, "a 65-character id refused");
    d = hudDesc("t.nodraw", nullptr);
    ok(A->hud_create(C, &d) == 0, "no draw function refused");
    d = hudDesc("t.anchor", drawNothing);
    d.anchor = 9;
    const KeroHud odd = A->hud_create(C, &d);
    ok(odd != 0, "anchor 9: made anyway, at the top left (logged)");
    A->hud_remove(C, odd);
    d = hudDesc("t.nan", drawNothing);
    d.width = NAN;
    ok(A->hud_create(C, &d) == 0, "a width that isn't a number refused");
    d = hudDesc("t.neg", drawNothing);
    d.height = -5;
    ok(A->hud_create(C, &d) == 0, "a negative height refused");
    d = hudDesc("t.one", drawNothing);
    const KeroHud h = A->hud_create(C, &d);
    ok(h != 0, "a good widget is made");
    ok(A->hud_create(C, &d) == 0, "a second with the same id refused");
    ok(A->hud_set_visible(C, h, 0) == KEROSENE_OK && A->hud_set_visible(C, h, 1) == KEROSENE_OK, "hud_set_visible");
    ok(A->hud_set_size(C, h, 300, 200) == KEROSENE_OK, "hud_set_size");
    ok(A->hud_set_size(C, h, 0, 200) != KEROSENE_OK && A->hud_set_size(C, h, NAN, 1) != KEROSENE_OK, "hud_set_size 0 or NaN refused");
    ok(A->hud_redraw(C, h) == KEROSENE_OK, "hud_redraw");
    KeroHudInfoV1 hi;
    memset(&hi, 0, sizeof hi);
    ok(A->hud_get_info(C, h, &hi) == KEROSENE_BAD_ARG, "hud_get_info with size 0: KEROSENE_BAD_ARG");
    hi.size = sizeof hi;
    ok(A->hud_get_info(C, h, &hi) == KEROSENE_OK && hi.scale > 0, "hud_get_info", F("x %.2f y %.2f w %.2f h %.2f, %.0f%%, opacity %.2f, %s",
                                                                              hi.x, hi.y, hi.width, hi.height, hi.scale * 100, hi.opacity, hi.enabled ? "on" : "off"));
    ok(A->hud_get_info(C, h, nullptr) != KEROSENE_OK, "hud_get_info(NULL) refused");
    ok(A->hud_remove(C, h) == KEROSENE_OK, "hud_remove");
    ok(A->hud_remove(C, h) == KEROSENE_BAD_HANDLE, "hud_remove twice: KEROSENE_BAD_HANDLE");
    ok(A->hud_set_visible(C, h, 1) == KEROSENE_BAD_HANDLE && A->hud_redraw(C, h) == KEROSENE_BAD_HANDLE &&
           A->hud_set_size(C, h, 10, 10) == KEROSENE_BAD_HANDLE && A->hud_get_info(C, h, &hi) == KEROSENE_BAD_HANDLE,
       "a removed widget's handle: KEROSENE_BAD_HANDLE everywhere");
    const KeroHud again = A->hud_create(C, &d);
    ok(again != 0 && again != h, "the same id can be made again, with a new handle");
    A->hud_remove(C, again);
    // Drawing outside a draw function does nothing (and doesn't crash).
    const float pts[6] = {0, 0, 10, 0, 5, 5}, w[3] = {0, 0, 0};
    float xy[2];
    A->draw_rect(C, 0, 0, 10, 10, 0xFFFFFFFF);
    A->draw_poly(C, pts, 3, 0xFFFFFFFF);
    A->draw_text(C, 0, 0, "outside", 20, 0xFFFFFFFF, 0);
    A->clip_begin(C, 0, 0, 1, 1, 0);
    A->clip_end(C);
    ok(A->world_to_screen(C, w, xy) != KEROSENE_OK, "world_to_screen outside a draw function refused");
    KeroTextStyleV1 st = KEROSENE_TEXT_STYLE(24, 0xFFFFFFFF);
    float th = 0;
    ok(A->measure_text(C, "Measure me", &st, &th) > 0 && th > 0, "measure_text works outside a draw function too", F("height %.1f", th));
    // The limit.
    std::vector<KeroHud> made;
    std::vector<std::string> ids;
    for (int i = 0; i < 200; ++i) ids.push_back("lim." + std::to_string(i));
    for (int i = 0; i < 200; ++i) {
        KeroHudDescV1 l = hudDesc(ids[size_t(i)].c_str(), drawNothing);
        l.flags = KEROSENE_HUD_OFF_BY_DEFAULT;
        const KeroHud x = A->hud_create(C, &l);
        if (!x) break;
        made.push_back(x);
    }
    ok(!made.empty() && made.size() < 200, "widgets stop at Max HUD Widgets", F("%d more fitted", int(made.size())));
    for (KeroHud x : made) A->hud_remove(C, x);
}

void writeBmp(const std::string& path, int w, int h) {  // 24-bit, bottom-up: a gradient with a white border
    FILE* f = openFile(path, "wb");
    if (!f) return;
    const int row = (w * 3 + 3) & ~3, size = 54 + row * h;
    unsigned char hd[54] = {'B', 'M'};
    auto put32 = [&](int at, int v) { hd[at] = uint8_t(v), hd[at + 1] = uint8_t(v >> 8), hd[at + 2] = uint8_t(v >> 16), hd[at + 3] = uint8_t(v >> 24); };
    put32(2, size), put32(10, 54), put32(14, 40), put32(18, w), put32(22, h);
    hd[26] = 1, hd[28] = 24;
    put32(34, row * h);
    fwrite(hd, 1, 54, f);
    std::vector<unsigned char> line(size_t(row), 0);
    for (int y = h - 1; y >= 0; --y) {
        for (int x = 0; x < w; ++x) {
            const bool edge = x == 0 || y == 0 || x == w - 1 || y == h - 1;
            line[size_t(x) * 3 + 0] = edge ? 255 : uint8_t(255 * y / h);       // B
            line[size_t(x) * 3 + 1] = edge ? 255 : uint8_t(128);               // G
            line[size_t(x) * 3 + 2] = edge ? 255 : uint8_t(255 * x / w);       // R
        }
        fwrite(line.data(), 1, line.size(), f);
    }
    fclose(f);
}
void testTextures() {
    section("Pictures and fonts");
    const uint32_t px1 = 0xFF0000FF;
    ok(A->texture_create(C, 0, 0, &px1) == 0, "texture_create 0 x 0 refused");
    ok(A->texture_create(C, 1, 1, nullptr) == 0, "texture_create with no pixels refused");
    ok(A->texture_create(C, 4097, 1, &px1) == 0 && A->texture_create(C, 1, 4097, &px1) == 0, "past 4,096 a side refused (without reading)");
    const KeroTexture t = A->texture_create(C, 1, 1, &px1);
    ok(t != 0, "a 1 x 1 picture");
    uint32_t sz[2] = {0, 0};
    ok(A->texture_size(C, t, sz) == KEROSENE_OK && sz[0] == 1 && sz[1] == 1, "texture_size 1 x 1");
    const uint32_t px6[6] = {0xFF0000FF, 0x00FF00FF, 0x0000FFFF, 0xFFFFFFFF, 0x000000FF, 0x80808080};
    ok(A->texture_update(C, t, 3, 2, px6) == KEROSENE_OK, "texture_update to 3 x 2");
    ok(A->texture_size(C, t, sz) == KEROSENE_OK && sz[0] == 3 && sz[1] == 2, "texture_size follows: 3 x 2", F("%u x %u", sz[0], sz[1]));
    ok(A->texture_update(C, t, 0, 2, px6) != KEROSENE_OK && A->texture_update(C, t, 3, 2, nullptr) != KEROSENE_OK, "texture_update 0 wide or no pixels refused");
    ok(A->texture_update(C, 0x7FFFFFF, 1, 1, &px1) != KEROSENE_OK, "texture_update of a picture that isn't ours refused");
    ok(A->texture_release(C, t) == KEROSENE_OK, "texture_release");
    ok(A->texture_release(C, t) == KEROSENE_BAD_HANDLE, "texture_release twice: KEROSENE_BAD_HANDLE");
    ok(A->texture_size(C, t, sz) != KEROSENE_OK, "a released picture's size refused");
    std::vector<uint32_t> big(512u * 512u);
    for (size_t i = 0; i < big.size(); ++i) big[i] = 0xFF000000u | uint32_t(i * 2654435761u >> 8) << 8 | 0xFF;
    const auto t0 = std::chrono::steady_clock::now();
    const KeroTexture tb = A->texture_create(C, 512, 512, big.data());
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    ok(tb != 0, "a 512 x 512 picture from pixels", F("%.1f ms", ms));
    A->texture_release(C, tb);
    // Files
    ok(A->texture_load(C, "does_not_exist.png") == 0, "texture_load of a missing file: 0");
    ok(A->texture_load(C, "") == 0 && A->texture_load(C, nullptr) == 0, "texture_load \"\" and NULL: 0");
    writeBmp(dataDir() + "apitest_16x8.bmp", 16, 8);
    const KeroTexture tf = A->texture_load(C, "apitest_16x8.bmp");
    ok(tf != 0, "texture_load of a BMP in our folder (relative path)");
    ok(A->texture_size(C, tf, sz) == KEROSENE_OK && sz[0] == 16 && sz[1] == 8, "its size read from the file: 16 x 8", F("%u x %u", sz[0], sz[1]));
    ok(A->texture_update(C, tf, 1, 1, &px1) != KEROSENE_OK, "texture_update of a file's picture refused");
    const KeroTexture tabs = A->texture_load(C, (dataDir() + "apitest_16x8.bmp").c_str());
#ifndef _WIN32
    skip("texture_load with the full path", "the simulator's paths aren't Windows paths");
#else
    ok(tabs != 0, "texture_load with the full path");
#endif
    A->texture_release(C, tf);
    A->texture_release(C, tabs);
    // The limit (1 x 1s), then every one released.
    std::vector<KeroTexture> made;
    for (int i = 0; i < 5000; ++i) {
        const KeroTexture x = A->texture_create(C, 1, 1, &px1);
        if (!x) break;
        made.push_back(x);
    }
    ok(!made.empty() && made.size() < 5000, "pictures stop at Max Textures", F("%d more fitted", int(made.size())));
    int rel = 0;
    for (KeroTexture x : made) rel += A->texture_release(C, x) == KEROSENE_OK;
    ok(rel == int(made.size()), "and all of them release");
    // Fonts
    ok(A->font_load(C, "no_such_font") == 0, "font_load of a missing folder: 0");
}

void KEROSENE_CALL onTestHotkey(void*, KeroHotkey, uint32_t e) {
    if (e == KEROSENE_HOTKEY_DOWN) ++g_hkDown;
    else if (e == KEROSENE_HOTKEY_UP) ++g_hkUp;
    else if (e == KEROSENE_HOTKEY_REPEATED) ++g_hkRepeat;
}
KeroHotkeyDescV1 hkDesc(const char* id, uint32_t key, uint32_t mods, uint32_t pad, uint32_t flags, KeroHotkeyFn fn) {
    KeroHotkeyDescV1 d;
    memset(&d, 0, sizeof d);
    d.size = sizeof d, d.id = id, d.name = id, d.key = key, d.mods = mods, d.pad = pad, d.flags = flags, d.callback = fn;
    return d;
}
KeroHotkeyInfoV1 hkInfo(KeroHotkey h) {
    KeroHotkeyInfoV1 i;
    memset(&i, 0, sizeof i);
    i.size = sizeof i;
    A->hotkey_get_info(C, h, &i);
    return i;
}
void testHotkeys() {
    section("Hotkeys");
    ok(A->register_hotkey(C, nullptr) == 0, "register_hotkey(NULL) refused");
    KeroHotkeyDescV1 d = hkDesc("t.x", 0, 0, 0, 0, onTestHotkey);
    d.size = 0;
    ok(A->register_hotkey(C, &d) == 0, "a desc with size 0 refused");
    d = hkDesc("", 0, 0, 0, 0, onTestHotkey);
    ok(A->register_hotkey(C, &d) == 0, "an empty id refused");
    d = hkDesc("bad id", 0, 0, 0, 0, onTestHotkey);
    ok(A->register_hotkey(C, &d) == 0, "an id with a space refused");
    // What can't be a hotkey is dropped (and logged); the hotkey is still made, for the player to give a key.
    d = hkDesc("t.mods", 'Y', KEROSENE_MOD_CTRL | 0x80, 0, 0, onTestHotkey);
    KeroHotkey odd = A->register_hotkey(C, &d);
    ok(odd != 0 && (hkInfo(odd).mods & ~7u) == 0, "unknown modifier bits: dropped", F("mods %u", hkInfo(odd).mods));
    A->hotkey_remove(C, odd);
    d = hkDesc("t.key", 300, 0, 0, 0, onTestHotkey);
    odd = A->register_hotkey(C, &d);
    ok(odd != 0 && hkInfo(odd).key == 0, "key 300: made with no key");
    A->hotkey_remove(C, odd);
    d = hkDesc("t.mouse", 0x01, 0, 0, 0, onTestHotkey);
    odd = A->register_hotkey(C, &d);
    ok(odd != 0 && hkInfo(odd).key == 0, "the left mouse button: made with no key");
    A->hotkey_remove(C, odd);
    d = hkDesc("t.pad3", 0, 0, KEROSENE_PAD_A | KEROSENE_PAD_B | KEROSENE_PAD_X, 0, onTestHotkey);
    odd = A->register_hotkey(C, &d);
    ok(odd != 0 && hkInfo(odd).pad == 0, "a pad combo of three buttons: made with no combo");
    A->hotkey_remove(C, odd);
    d = hkDesc("t.pad1", 0, 0, KEROSENE_PAD_A, 0, onTestHotkey);
    odd = A->register_hotkey(C, &d);
    ok(odd != 0 && hkInfo(odd).pad == 0, "a pad combo of one button: made with no combo");
    A->hotkey_remove(C, odd);
    d = hkDesc("t.noname", 0, 0, 0, 0, onTestHotkey);
    d.name = nullptr;
    ok(A->register_hotkey(C, &d) == 0, "no name refused");
    d = hkDesc("test", 'T', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, 0, onTestHotkey);
    ok(A->register_hotkey(C, &d) == 0, "a second hotkey with the id \"test\" refused");
    // Ours against ours: the second asking for Ctrl+Shift+T gets no key (or the partner already has it).
    d = hkDesc("t.clash", 'T', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, 0, onTestHotkey);
    const KeroHotkey clash = A->register_hotkey(C, &d);
    if (!hkInfo(g_hkTest).key && !A->has_addon(C, AT_PARTNER_ID)) skip("a default that's already our own hotkey's starts with no key", "Test Hotkey has no key itself");
    else ok(clash != 0 && hkInfo(clash).key == 0, "a default that's already our own hotkey's starts with no key");
    A->hotkey_remove(C, clash);
    // ViceHook's plugin reload key (Insert).
    d = hkDesc("t.insert", 0x2D, 0, 0, 0, onTestHotkey);
    const KeroHotkey ins = A->register_hotkey(C, &d);
    ok(ins != 0 && hkInfo(ins).key == 0, "a default on ViceHook's reload key (Insert) starts with no key", F("key %u", hkInfo(ins).key));
    A->hotkey_remove(C, ins);
    // get_info, enabled
    KeroHotkeyInfoV1 i;
    memset(&i, 0, sizeof i);
    ok(A->hotkey_get_info(C, g_hkTest, &i) == KEROSENE_BAD_ARG, "hotkey_get_info with size 0: KEROSENE_BAD_ARG");
    i = hkInfo(g_hkTest);
    ok(i.enabled == 1, "Test Hotkey starts enabled");
    note("Test Hotkey", F("key %u mods %u \"%s\", pad 0x%x \"%s\"", i.key, i.mods, i.key_text, i.pad, i.pad_text));
    ok(A->hotkey_set_enabled(C, g_hkTest, 0) == KEROSENE_OK && hkInfo(g_hkTest).enabled == 0, "hotkey_set_enabled 0");
    A->hotkey_set_enabled(C, g_hkTest, 1);
    const KeroHotkeyInfoV1 off = hkInfo(g_hkOff);
    if (off.key == 0 && off.pad == 0) ok(true, "an OFF_BY_DEFAULT hotkey has no key and no combo");
    else note("an OFF_BY_DEFAULT hotkey has no key and no combo", F("the player gave it one: \"%s\" \"%s\"", off.key_text, off.pad_text));
    // The limit, then the removed ones' handles.
    std::vector<KeroHotkey> made;
    std::vector<std::string> ids;
    for (int i2 = 0; i2 < 300; ++i2) ids.push_back("lim." + std::to_string(i2));
    for (int i2 = 0; i2 < 300; ++i2) {
        KeroHotkeyDescV1 l = hkDesc(ids[size_t(i2)].c_str(), 0, 0, 0, 0, nullptr);
        const KeroHotkey x = A->register_hotkey(C, &l);
        if (!x) break;
        made.push_back(x);
    }
    ok(!made.empty() && made.size() < 300, "hotkeys stop at Max Hotkeys", F("%d more fitted", int(made.size())));
    for (KeroHotkey x : made) A->hotkey_remove(C, x);
    const KeroHotkey gone = made.empty() ? 0x7FFFFFF : made[0];
    KeroHotkeyInfoV1 gi;
    memset(&gi, 0, sizeof gi);
    gi.size = sizeof gi;
    ok(A->hotkey_remove(C, gone) == KEROSENE_BAD_HANDLE, "hotkey_remove twice: KEROSENE_BAD_HANDLE");
    ok(A->hotkey_state(C, gone) == 0 && A->hotkey_set_enabled(C, gone, 1) != KEROSENE_OK && A->hotkey_get_info(C, gone, &gi) != KEROSENE_OK,
       "a removed hotkey's handle does nothing");
    ok(A->add_hotkey_row(C, g_scratch, gone) == 0, "add_hotkey_row of a removed hotkey refused");
    A->menu_clear(C, g_scratch);

    section("Reading input");
    char n[64];
    A->input_name(C, 0x75, 0, 0, n, sizeof n);
    eqs(n, "F6", "input_name F6");
    A->input_name(C, 'A', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, n, sizeof n);
    ok(strstr(n, "Ctrl") && strstr(n, "Shift") && strstr(n, "A"), "input_name Ctrl+Shift+A", n);
    A->input_name(C, 0, 0, KEROSENE_PAD_RB | KEROSENE_PAD_LEFT, n, sizeof n);
    ok(*n != 0, "input_name of a pad combo", n);
    A->input_name(C, 0, 0, KEROSENE_PAD_A, n, sizeof n);
    ok(*n != 0, "input_name of one pad button", n);
    A->input_name(C, 0x75, 0, KEROSENE_PAD_RB | KEROSENE_PAD_LEFT, n, sizeof n);
    ok(strstr(n, "F6") && strchr(n, '/'), "input_name of a key and a combo: \"F6 / ...\"", n);
    ok(A->input_name(C, 0, 0, 0, n, sizeof n) == 0 && !*n, "input_name of nothing: \"\"");
    char n3[3];
    ok(A->input_name(C, 0x75, KEROSENE_MOD_CTRL, 0, n3, sizeof n3) > 2 && strlen(n3) == 2, "input_name cut: the whole length back");
    ok(A->key_state(C, 0) == 0 && A->key_state(C, 300) == 0 && A->key_state(C, 0xFFFFFFFF) == 0, "key_state of keys that don't exist: 0");
    ok(A->text_typed(C, nullptr, 0) == 0 || true, "text_typed(NULL, 0) doesn't crash");
    KeroPadStateV1 p;
    memset(&p, 0, sizeof p);
    ok(A->pad_state(C, &p) == KEROSENE_BAD_ARG, "pad_state with size 0: KEROSENE_BAD_ARG");
    ok(A->pad_state(C, nullptr) == KEROSENE_BAD_ARG, "pad_state(NULL): KEROSENE_BAD_ARG");
    p.size = sizeof p;
    const int32_t pr = A->pad_state(C, &p);
    ok(pr == KEROSENE_OK || (pr == KEROSENE_ERROR && !p.connected), "pad_state answers", F("%s, kind %u", p.connected ? "a pad" : "no pad", p.kind));
    KeroMouseStateV1 m;
    memset(&m, 0, sizeof m);
    ok(A->mouse_state(C, &m) == KEROSENE_BAD_ARG, "mouse_state with size 0: KEROSENE_BAD_ARG");
    m.size = sizeof m;
    const int32_t mr = A->mouse_state(C, &m);
    ok(mr == KEROSENE_OK || mr == KEROSENE_ERROR, "mouse_state answers", F("%s %.2f, %.2f", m.inside ? "inside" : "outside", m.x, m.y));
    float xy[2];
    ok(A->mouse_in_hud(C, 0, xy) == -1 && A->mouse_in_hud(C, 0x7FFFFFF, nullptr) == -1, "mouse_in_hud of no widget: -1");
    ok(A->input_capture(C, 0) == 0, "input_capture(0) keeps nothing");
    ok((A->input_capture(C, 0x100) & 0x100) == 0, "input_capture of unknown bits keeps nothing of them");
    ok(A->block_key(C, 0) != KEROSENE_OK && A->block_key(C, 300) != KEROSENE_OK, "block_key of keys that don't exist refused");
}

void testWorkshop() {
    section("The Workshop");
    KeroWorkshopInfoV1 w;
    memset(&w, 0, sizeof w);
    ok(A->get_workshop_info(C, &w) == KEROSENE_BAD_ARG, "get_workshop_info with size 0: KEROSENE_BAD_ARG");
    ok(A->get_workshop_info(C, nullptr) == KEROSENE_BAD_ARG, "get_workshop_info(NULL): KEROSENE_BAD_ARG");
    w.size = sizeof w;
    const int32_t r = A->get_workshop_info(C, &w);
    ok(r == KEROSENE_OK || r == KEROSENE_ERROR, "get_workshop_info answers",
       r == KEROSENE_OK ? F("flags %u, installed \"%s\", latest \"%s\"", w.flags, w.installed_version, w.latest_version)
                        : std::string("not known to the Workshop (expected: API Test isn't on it)"));
}

// ---- Services and dependencies ----------------------------------------------------------------------------------------
// API Test's own services (published in init): a square for the partner to call back, a self-calling one for the depth
// limit, one that measures its arguments, one that tries call_reply wrongly; and an interface.
int g_recurse = 0, g_lastLen = -1, g_replyBad = -1, g_replyGood = -1;
std::string g_squareCaller;
bool g_partnerAtInit = false, g_crashTested = false;
int g_svcAdded0 = 0, g_svcRemoved0 = 0;
int32_t KEROSENE_CALL mSquare(void*, const KeroCallV1* c) {
    int k = 0;
    const std::string n = jget(c->json, "n", &k);
    if (k != KEROSENE_JSON_NUMBER) return KEROSENE_BAD_ARG;
    g_squareCaller = c->caller;
    const double v = atof(n.c_str());
    return A->call_reply(C, c, F("{\"square\":%g,\"caller\":%s}", v * v, jsonText(c->caller).c_str()).c_str());
}
int32_t KEROSENE_CALL mRecurse(void*, const KeroCallV1*) {
    ++g_recurse;
    return A->call(C, "apitest.main.recurse", nullptr, nullptr);
}
int32_t KEROSENE_CALL mLen(void*, const KeroCallV1* c) {
    g_lastLen = int(c->json_length);
    return A->call_reply(C, c, F("{\"bytes\":%u}", c->json_length).c_str());
}
int32_t KEROSENE_CALL mReplies(void*, const KeroCallV1* c) {
    g_replyBad = A->call_reply(C, c, "{not json");
    A->call_reply(C, c, "\"first\"");
    g_replyGood = A->call_reply(C, c, "\"last\"");  // the last one counts
    return KEROSENE_OK;
}
struct MainTableV1 {
    uint32_t size;
    int32_t(KEROSENE_CALL* twice)(int32_t v);
};
int32_t KEROSENE_CALL twice(int32_t v) { return v * 2; }
const MainTableV1 g_mainTable = {sizeof(MainTableV1), twice};
void publishOwn() {
    A->publish(C, "apitest.main.square", mSquare, nullptr);
    A->publish(C, "apitest.main.recurse", mRecurse, nullptr);
    A->publish(C, "apitest.main.len", mLen, nullptr);
    A->publish(C, "apitest.main.replies", mReplies, nullptr);
    A->publish_interface(C, "apitest.main.table", &g_mainTable);
}
// One call: its code and its reply.
int32_t callFor(const char* name, const char* json, std::string* reply) {
    const char* r = nullptr;
    const int32_t k = A->call(C, name, json, &r);
    if (reply) *reply = r ? r : "(NULL)";
    return k;
}

// (1.4) has_feature: every name it knows, in Kerosene's own order (kParts in src/addons.cpp), and the calls each is about. The calls are
// planned ones until they're in kerosene_addon.h.
struct FeatureRow { const char *group, *name, *calls; };
const FeatureRow kFeatures[] = {
    {"Vehicles", "vehicle_handling", "vehicle_handling_get, vehicle_handling_set, vehicle_handling_reset"},
    {nullptr, "vehicle_plate", "vehicle_plate_get, vehicle_plate_set"},
    {nullptr, "vehicle_siren_traffic", "vehicle_siren_traffic"},
    {"Map Markers", "marker", "marker_add, marker_add_entity, marker_move, marker_remove"},
    {nullptr, "marker_look", "marker_look"},
    {"The Game's Own Messages", "game_objective", "game_show, game_hide, game_poll, game_info"},
    {nullptr, "game_hint", "game_show, game_hide, game_poll, game_info"},
    {nullptr, "game_subtitle", "game_show, game_hide, game_poll, game_info"},
    {nullptr, "game_notice", "game_show, game_hide, game_poll, game_info"},
    {nullptr, "game_prompt", "game_show, game_hide, game_poll, game_info"},
    {nullptr, "game_alert", "game_show, game_hide, game_poll, game_info"},
    {"Sound and Radio", "sound", "sound_play_at, sound_move, sound_volume, sound_stop, sound_is_playing"},
    {nullptr, "radio_station", "radio_station_add, radio_station_tune, radio_station_now, radio_station_remove"},
    {"The Whole World", "world_list", "world_list"},
    {nullptr, "entity_owner", "entity_owner_set, entity_owner_get"},
    {nullptr, "spawn_budget", "spawn_budget"},
    {"Picture and Weather", "picture_preset", "picture_preset_set, picture_preset_clear, picture_preset_state"},
    {nullptr, "picture_value", "picture_value_get, picture_value_set, picture_value_clear"},
    {"Bodies and Looks", "ped_body", "ped_body_get, ped_body_set, ped_body_clear, ped_body_info"},
    {nullptr, "ped_bone_turn", "ped_bone_turn, ped_bone_clear"},
    {nullptr, "ped_bone_move", "ped_bone_move, ped_bone_scale, ped_bone_clear"},
    {nullptr, "ped_worn", "ped_worn_list"},
    {nullptr, "ped_worn_equip", "ped_worn_equip, ped_worn_remove, ped_worn_clear"},
    {"Live Game Values", "game_value", "game_value_get, game_value_set, game_value_clear, game_value_info"},
    {"The Phone", "phone_app", "phone_app_add, phone_app_remove, phone_app_open, phone_app_close, phone_app_redraw, phone_is_open"},
    {"Weapons", "weapon_give", "weapon_find, weapon_give"},
    {nullptr, "weapon_ammo", "weapon_list, weapon_ammo_get, weapon_ammo_set"},
    {nullptr, "weapon_stat", "weapon_stat_get, weapon_stat_set, weapon_stat_clear"},
    {nullptr, "wheel_item", "wheel_item_add, wheel_item_remove"},
    {"Screenshots and Drawing", "screenshot", "screenshot, screenshot_state"},
    {nullptr, "draw_gradient", "draw_gradient"},
    {nullptr, "draw_image_part", "draw_image_part"},
    {"New Events", "wheel_item_chosen", "An event: the player picked an item on the weapon wheel."},
    {nullptr, "phone_select", "An event: the player opened an app on the phone."},
    {nullptr, "ped_dressed", "An event: someone changed clothes."},
    {"Items, Shops and Money", "money", "money_get, money_add"},
    {nullptr, "item_give", "item_give"},
    {nullptr, "item_count", "item_count"},
    {nullptr, "shop_item", "shop_item_add, shop_item_remove"},
    {"Game Lists, Pictures and Textures", "catalog", "catalog_get"},
    {nullptr, "thumbnail", "thumbnail_get"},
    {nullptr, "texture_replace", "texture_replace, texture_restore"},
};
const char* answerName(int32_t is) { return is == KEROSENE_FEATURE_YES ? "yes" : is == KEROSENE_FEATURE_UNKNOWN ? "unknown" : is == KEROSENE_FEATURE_NO ? "no" : "?"; }
// A row's text: has_feature's answer, and while that's no only because the calls aren't in Kerosene yet, ViceHook's half of it.
std::string featureLine(const char* name) {
    char why[256] = "", behind[256] = "";
    const int32_t is = A->has_feature(C, name, why, sizeof why);
    if (is == KEROSENE_FEATURE_YES) return "yes";
    if (is != KEROSENE_FEATURE_NO || !U) return F("%s: %s", answerName(is), why);
    const int32_t vh = U->feature(C, name, behind, sizeof behind);
    return vh == KEROSENE_FEATURE_NO ? F("no: %s", behind) : F("not in Kerosene yet; ViceHook: %s", answerName(vh));
}
std::string countAnswers(bool viceHook) {
    int n[3] = {};
    for (const FeatureRow& r : kFeatures) {
        const int32_t is = viceHook ? U->feature(C, r.name, nullptr, 0) : A->has_feature(C, r.name, nullptr, 0);
        if (is >= 0 && is < 3) ++n[is];
    }
    return F("%d yes, %d no, %d unknown", n[KEROSENE_FEATURE_YES], n[KEROSENE_FEATURE_NO], n[KEROSENE_FEATURE_UNKNOWN]);
}
void testFeatures() {
    section("Does it work here? (1.4)");
    if (!KEROSENE_API_HAS(A, has_feature)) return note("has_feature", "this Kerosene doesn't have it: skipped");
    char why[256];
    for (const FeatureRow& r : kFeatures) {
        memcpy(why, "zz", 3);
        const int32_t is = A->has_feature(C, r.name, why, sizeof why);
        const bool good = is == KEROSENE_FEATURE_YES ? !*why : (is == KEROSENE_FEATURE_NO || is == KEROSENE_FEATURE_UNKNOWN) && *why && strcmp(why, "zz");
        ok(good && (!U || is == KEROSENE_FEATURE_NO || is == U->feature(C, r.name, nullptr, 0)), F("%s: yes, no or unknown, and why", r.name), featureLine(r.name));
    }
    memcpy(why, "zz", 3);
    ok(A->has_feature(C, "apitest_no_such_thing", why, sizeof why) == KEROSENE_FEATURE_NO && *why && strcmp(why, "zz"), "a name nobody has: no, and why", why);
    ok(A->has_feature(C, nullptr, why, sizeof why) == KEROSENE_FEATURE_NO && A->has_feature(C, "", nullptr, 0) == KEROSENE_FEATURE_NO, "no name: no");
    ok(A->has_feature(nullptr, "marker", why, sizeof why) == KEROSENE_FEATURE_NO && !*why, "no context: no, and nothing in the buffer");
    const int32_t is = A->has_feature(C, "marker", why, sizeof why);
    char cut[9] = {'x', 'x', 'x', 'x', 'x', 'x', 'x', 'x', 'x'};
    ok(A->has_feature(C, "marker", nullptr, sizeof why) == is && A->has_feature(C, "marker", cut, 0) == is && cut[0] == 'x', "no buffer, or no room: the same answer, nothing written");
    ok(A->has_feature(C, "marker", cut, 8) == is && strlen(cut) < 8 && cut[8] == 'x' && !strncmp(cut, why, strlen(cut)), "8 bytes: the start of it, ended in time", cut);
    note("has_feature", countAnswers(false));
    if (U) note("ViceHook's half of it", countAnswers(true));
}

// (1.4) The game's own messages, in the order of their numbers (KEROSENE_GAME_*).
struct MessageKind { int32_t kind; const char *feature, *name; int32_t undo; };
const MessageKind kMessages[] = {
    {KEROSENE_GAME_OBJECTIVE, "game_objective", "objective", UNDOTEST_OBJECTIVE}, {KEROSENE_GAME_HINT, "game_hint", "hint", UNDOTEST_HINT},
    {KEROSENE_GAME_SUBTITLE, "game_subtitle", "subtitle", UNDOTEST_SUBTITLE},     {KEROSENE_GAME_NOTICE, "game_notice", "notice", UNDOTEST_NOTICE},
    {KEROSENE_GAME_PROMPT, "game_prompt", "prompt", UNDOTEST_PROMPT},             {KEROSENE_GAME_ALERT, "game_alert", "pop-up", UNDOTEST_ALERT}};
constexpr int kMessageCount = int(sizeof kMessages / sizeof *kMessages);
bool hasMessages() { return U && KEROSENE_API_HAS(A, game_info); }
bool menuOpen() { return (A->get_state(C) & KEROSENE_STATE_MENU_OPEN) != 0; }
KeroGameOptionsV1 messageOptions(float seconds = 0) {
    KeroGameOptionsV1 o;
    memset(&o, 0, sizeof o);
    o.size = sizeof o, o.seconds = seconds;
    return o;
}
KeroGameInfoV1 messageInfo(int32_t kind, int32_t place = 0) {
    KeroGameInfoV1 i;
    memset(&i, 0, sizeof i);
    i.size = sizeof i;
    A->game_info(C, kind, place, &i);
    return i;
}
int messagesUp() {
    int n = 0;
    for (const MessageKind& k : kMessages) n += U->count(C, k.undo);
    return n;
}
// How many new ones of a kind Kerosene still takes: 8 at once, then 4 a second. A little less, so it never says no before we do.
struct { double left = 8, at = 0; } g_saved[kMessageCount + 1];
double& saved(int32_t kind) {
    auto& k = g_saved[kind];
    k.left = std::min<double>(8, k.left + (g_now - k.at) * 3.9), k.at = g_now;
    return k.left;
}
int32_t showMessage(int32_t kind, const char* text, const KeroGameOptionsV1* o = nullptr) {
    saved(kind) = std::max<double>(0, saved(kind) - 1);
    return A->game_show(C, kind, text, o);
}

// (1.4) The game's folder and the shared tools folder. Left out on a Kerosene that doesn't have them.
void testPaths() {
    section("Folders (1.4)");
    if (!KEROSENE_API_HAS(A, get_tools_dir)) return note("Folders", "this Kerosene has addon API 1.3: skipped");
    ok(A->abi_minor >= 4, "abi_minor is 4 or more when the table has get_tools_dir", F("1.%u", A->abi_minor));
    char dir[1024] = "zz";
    const auto endsRight = [&] { const size_t n = strlen(dir); return n > 3 && dir[n - 1] == '\\'; };
    const int32_t tr = A->get_tools_dir(C, dir, sizeof dir);  // before ok(): its last argument may be read first
    ok(tr == KEROSENE_OK && endsRight() && strstr(dir, "Kerosene\\tools\\"), "get_tools_dir ends with Kerosene\\tools\\", dir);
    ok(A->get_tools_dir(C, dir, 4) == KEROSENE_LIMIT && !dir[0], "get_tools_dir into 4 bytes: KEROSENE_LIMIT");
    ok(A->get_tools_dir(C, nullptr, 10) == KEROSENE_BAD_ARG, "get_tools_dir with no buffer: KEROSENE_BAD_ARG");
    ok(A->get_game_dir(C, nullptr, 10) == KEROSENE_BAD_ARG, "get_game_dir with no buffer: KEROSENE_BAD_ARG");
    const int32_t g = A->get_game_dir(C, dir, sizeof dir);
    ok((g == KEROSENE_OK && endsRight()) || (g == KEROSENE_NOT_FOUND && !dir[0]), "get_game_dir: a folder, or KEROSENE_NOT_FOUND while it's looked for", F("%d %s", g, dir));
    note("Game folder", g == KEROSENE_OK ? dir : "being looked for: asked again at the end of the run");
    std::string r;
    ok(callFor("kerosene.paths", nullptr, &r) == KEROSENE_OK && !jget(r.c_str(), "tools_dir").empty() && !jget(r.c_str(), "mods_dir").empty(), "kerosene.paths: the same folders", r);
}
// The index of an id in kerosene.addons' reply, or -1.
int addonIndex(const std::string& addons, const char* id) {
    const int n = atoi(jget(addons.c_str(), "addons.#").c_str());
    for (int i = 0; i < n; ++i)
        if (jget(addons.c_str(), F("addons.%d.id", i).c_str()) == id) return i;
    return -1;
}

void testServices() {
    section("Services and dependencies: finding addons");
    ok(A->has_addon(C, "kerosene >= 0.13.5") == 1, "has_addon(\"kerosene >= 0.13.5\"): 1 (the -alpha tag doesn't count)");
    ok(A->has_addon(C, "kerosene >= 999") == 0, "has_addon(\"kerosene >= 999\"): 0");
    struct H { const char* req; int want; } hs[] = {
        {AT_ID, 1}, {AT_ID " >= 1.0", 1}, {AT_ID " >= 1.0.1", 0}, {AT_ID " < 1.0", 0}, {AT_ID " = 1", 1}, {AT_ID " ^1", 1},
        {AT_ID " ^1.1", 0}, {AT_ID " > 1.0.0-beta", 1}, {AT_ID " 1.0.0", 1}, {AT_ID " 1.0.1", 0}, {AT_ID " v1", 1},
        {AT_ID " >= 1.0 < 2.0", 1}, {AT_ID " >=1.0,<2", 1}, {AT_ID " <= 0.9", 0}, {AT_ID " *", 1}, {"? " AT_ID, 1},
        {"! " AT_ID, 0}, {"", 0}, {"!", 0}, {"? ", 0}, {AT_ID " >= banana", 0}, {AT_ID " >=", 0}, {"no.such.addon", 0},
        {"has space", 0},
    };
    for (const H& x : hs) ok(A->has_addon(C, x.req) == x.want, F("has_addon(\"%s\"): %d", x.req, x.want));
    ok(A->has_addon(C, nullptr) == 0, "has_addon(NULL): 0");
    KeroAddonStatusV1 st;
    memset(&st, 0, sizeof st);
    ok(A->addon_info(C, AT_ID, &st) == KEROSENE_BAD_ARG, "addon_info with size 0: KEROSENE_BAD_ARG");
    st.size = sizeof st;
    ok(A->addon_info(C, AT_ID, nullptr) == KEROSENE_BAD_ARG && A->addon_info(C, nullptr, &st) == KEROSENE_BAD_ARG, "addon_info with NULL: KEROSENE_BAD_ARG");
    int32_t k = A->addon_info(C, AT_ID, &st);
    ok(k == KEROSENE_OK && st.state == KEROSENE_ADDON_RUNNING && !strcmp(st.name, AT_NAME) && !strcmp(st.version, AT_VERSION),
       "addon_info: ourselves, running, with our name and version", F("%d: state %u, %s %s", k, st.state, st.name, st.version));
    k = A->addon_info(C, "kerosene", &st);
    ok(k == KEROSENE_OK && st.state == KEROSENE_ADDON_RUNNING && !strcmp(st.version, A->kerosene_version),
       "addon_info(\"kerosene\"): Kerosene, its version", st.version);
    ok(A->addon_info(C, "no.such.addon", &st) == KEROSENE_NOT_FOUND, "addon_info of one that isn't installed: KEROSENE_NOT_FOUND");

    section("Services and dependencies: Kerosene's own services");
    std::string r;
    ok(callFor("kerosene.version", nullptr, &r) == KEROSENE_OK && jget(r.c_str(), "api") == F("1.%u", A->abi_minor) && jget(r.c_str(), "kerosene") == A->kerosene_version,
       "kerosene.version: the API and Kerosene's version", r);
    const std::string addons = (callFor("kerosene.addons", nullptr, &r), r);
    const int me = addonIndex(addons, AT_ID);
    ok(me >= 0 && jget(addons.c_str(), F("addons.%d.state", me).c_str()) == "running", "kerosene.addons lists us, running");
    ok(me >= 0 && jget(addons.c_str(), F("addons.%d.requires.#", me).c_str()) == "2" &&
           jget(addons.c_str(), F("addons.%d.requires.1", me).c_str()) == "? kerosene.apitest.partner >= 1.0",
       "with our two requirement lines (KEROSENE_ADDON_REQUIRES)", me >= 0 ? jget(addons.c_str(), F("addons.%d.requires", me).c_str()) : "not listed");
    ok(callFor("kerosene.services", nullptr, &r) == KEROSENE_OK && r.find("{\"name\":\"apitest.main.square\",\"provider\":\"" AT_ID "\",\"kind\":\"function\"}") != std::string::npos &&
           r.find("\"name\":\"apitest.main.table\",\"provider\":\"" AT_ID "\",\"kind\":\"interface\"") != std::string::npos,
       "kerosene.services lists ours: the functions and the interface");
    KeroServiceInfoV1 si;
    memset(&si, 0, sizeof si);
    ok(A->service_info(C, "apitest.main.square", &si) == KEROSENE_BAD_ARG, "service_info with size 0: KEROSENE_BAD_ARG");
    si.size = sizeof si;
    ok(A->service_info(C, "apitest.main.square", &si) == KEROSENE_OK && !strcmp(si.provider, AT_ID) && !strcmp(si.version, AT_VERSION) && si.kind == KEROSENE_SERVICE_FUNCTION,
       "service_info: ours, a function, with our version");
    ok(A->service_info(C, "apitest.main.table", &si) == KEROSENE_OK && si.kind == KEROSENE_SERVICE_INTERFACE, "service_info of our interface");
    ok(A->service_info(C, "kerosene.addons", &si) == KEROSENE_OK && !strcmp(si.provider, "kerosene"), "service_info of kerosene.addons: Kerosene's");
    ok(A->service_info(C, "apitest.no_such", &si) == KEROSENE_NOT_FOUND && A->service_info(C, nullptr, &si) == KEROSENE_BAD_ARG,
       "service_info of nothing: KEROSENE_NOT_FOUND; of NULL: KEROSENE_BAD_ARG");

    section("Services and dependencies: publishing");
    ok(A->publish(C, "apitest.main.square", mSquare, nullptr) == KEROSENE_DUPLICATE_ID, "publishing our own name again: KEROSENE_DUPLICATE_ID");
    for (const char* bad : {"", "has space", "slash/no", "kerosene.mine", "kerosene.version", "uml\xC3\xA4ut"})
        ok(A->publish(C, bad, mSquare, nullptr) == KEROSENE_BAD_ARG, F("publish \"%s\" refused", bad));
    ok(A->publish(C, std::string(129, 'a').c_str(), mSquare, nullptr) == KEROSENE_BAD_ARG, "a 129-character name refused");
    ok(A->publish(C, nullptr, mSquare, nullptr) == KEROSENE_BAD_ARG && A->publish(C, "apitest.nofn", nullptr, nullptr) == KEROSENE_BAD_ARG,
       "publish with a NULL name or function refused");
    ok(A->publish_interface(C, "apitest.notable", nullptr) == KEROSENE_BAD_ARG, "publish_interface with a NULL table refused");
    const std::string long128 = "apitest." + std::string(120, 'x');
    ok(A->publish(C, long128.c_str(), mSquare, nullptr) == KEROSENE_OK && A->unpublish(C, long128.c_str()) == KEROSENE_OK, "a 128-character name, published and unpublished");
    ok(A->unpublish(C, long128.c_str()) == KEROSENE_NOT_FOUND && A->unpublish(C, "apitest.no_such") == KEROSENE_NOT_FOUND && A->unpublish(C, nullptr) == KEROSENE_NOT_FOUND,
       "unpublish of what we don't have: KEROSENE_NOT_FOUND");
    std::vector<std::string> lim;
    for (int i = 0; i < 1000; ++i) {
        const std::string nm = F("apitest.lim.%d", i);
        const int32_t kp = A->publish(C, nm.c_str(), mSquare, nullptr);
        if (kp != KEROSENE_OK) { ok(kp == KEROSENE_LIMIT, "services stop at Max Services with KEROSENE_LIMIT", F("%d more fitted, then %d", int(lim.size()), kp)); break; }
        lim.push_back(nm);
    }
    int freed = 0;
    for (const std::string& nm : lim) freed += A->unpublish(C, nm.c_str()) == KEROSENE_OK;
    ok(!lim.empty() && freed == int(lim.size()), "and every one unpublishes", F("%d", freed));

    section("Services and dependencies: calling");
    ok(callFor("apitest.main.square", "{\"n\":7}", &r) == KEROSENE_OK && jget(r.c_str(), "square") == "49" && jget(r.c_str(), "caller") == AT_ID,
       "call our own service: 7 squared is 49, and it saw us calling", r);
    ok(callFor("apitest.main.square", "{\"n\":\"x\"}", &r) == KEROSENE_BAD_ARG && r == "null", "a service refusing its arguments: its code, reply null");
    ok(callFor("apitest.no_such", "{}", &r) == KEROSENE_NOT_FOUND && r == "null", "a service nobody offers: KEROSENE_NOT_FOUND, reply null");
    for (const char* bad : {"{bad", "[1,2", "{\"a\":}", "undefined", "{} {}", "{\"a\":1,}", "'single'"})
        ok(callFor("apitest.main.len", bad, &r) == KEROSENE_BAD_ARG, F("arguments \"%s\" refused", bad));
    for (const char* bad : {"", "has space", "kerosene.nothing"}) ok(A->call(C, bad, "{}", nullptr) != KEROSENE_OK, F("call \"%s\" refused", bad));
    ok(A->call(C, nullptr, "{}", nullptr) == KEROSENE_BAD_ARG, "call NULL refused");
    ok(callFor("apitest.main.len", nullptr, &r) == KEROSENE_OK && g_lastLen == 4, "NULL arguments arrive as null (4 bytes)", r);
    ok(A->call(C, "apitest.main.len", "{}", nullptr) == KEROSENE_OK, "reply may be NULL");
    const std::string mib = "\"" + std::string((1u << 20) - 2, 'x') + "\"", over = "\"" + std::string((1u << 20) - 1, 'x') + "\"";
    k = callFor("apitest.main.len", mib.c_str(), &r);
    ok(k == KEROSENE_OK && g_lastLen == (1 << 20), "1 MiB of arguments goes through", F("%d bytes", g_lastLen));
    ok(callFor("apitest.main.len", over.c_str(), &r) == KEROSENE_BAD_ARG, "1 MiB and a byte: refused");
    g_recurse = 0;
    k = A->call(C, "apitest.main.recurse", nullptr, nullptr);
    ok(k == KEROSENE_LIMIT && g_recurse == 16, "a service calling itself stops at 16 deep: KEROSENE_LIMIT", F("%d deep, %d", g_recurse, k));
    ok(callFor("apitest.main.replies", "{}", &r) == KEROSENE_OK && g_replyBad == KEROSENE_BAD_ARG && g_replyGood == KEROSENE_OK && r == "\"last\"",
       "call_reply: JSON that isn't refused; the last reply counts", r);
    KeroCallV1 fake;
    memset(&fake, 0, sizeof fake);
    ok(A->call_reply(C, &fake, "{}") == KEROSENE_BAD_HANDLE && A->call_reply(C, nullptr, "{}") == KEROSENE_BAD_HANDLE, "call_reply outside a call: KEROSENE_BAD_HANDLE");
    const MainTableV1* t = static_cast<const MainTableV1*>(A->get_interface(C, "apitest.main.table"));
    ok(t && t->size == sizeof(MainTableV1) && t->twice(21) == 42, "get_interface: our own table; calling through it works");
    ok(!A->get_interface(C, "apitest.main.square") && !A->get_interface(C, "apitest.no_such") && !A->get_interface(C, nullptr),
       "get_interface of a function, nothing, or NULL: NULL");
    ok(A->call(C, "apitest.main.table", "{}", nullptr) == KEROSENE_BAD_ARG, "an interface can't be called: KEROSENE_BAD_ARG");
    // How fast: a call checks its JSON and runs guarded; through an interface it's a plain function call.
    const auto c0 = std::chrono::steady_clock::now();
    int good = 0;
    for (int i = 0; i < 1000; ++i) good += A->call(C, "apitest.main.square", "{\"n\":3}", nullptr) == KEROSENE_OK;
    const auto c1 = std::chrono::steady_clock::now();
    int64_t sum = 0;
    for (int i = 0; i < 10000; ++i) {
        const MainTableV1* tt = static_cast<const MainTableV1*>(A->get_interface(C, "apitest.main.table"));
        sum += tt ? tt->twice(i) : 0;
    }
    const auto c2 = std::chrono::steady_clock::now();
    ok(good == 1000, "1,000 calls in a row all answer");
    note("a call", F("%.2f us each (1,000)", std::chrono::duration<double, std::micro>(c1 - c0).count() / 1000));
    note("get_interface and a call through it", F("%.3f us each (10,000; sum %lld)", std::chrono::duration<double, std::micro>(c2 - c1).count() / 10000, (long long)sum));

    section("Services and dependencies: the partner (a library we'd like to have)");
    if (!A->has_addon(C, AT_PARTNER_ID)) {
        skip("everything with the partner's services", "APITestPartner.asi isn't running: install it next to APITest.asi");
        return;
    }
    ok(g_partnerAtInit, "the partner (\"? kerosene.apitest.partner >= 1.0\") was running before our init: optional ones start first");
    ok(A->has_addon(C, AT_PARTNER_ID " >= 1.0") == 1, "has_addon(\"" AT_PARTNER_ID " >= 1.0\"): 1");
    ok(A->service_info(C, "apitest.partner.add", &si) == KEROSENE_OK && !strcmp(si.provider, AT_PARTNER_ID), "service_info: apitest.partner.add is the partner's");
    ok(callFor("apitest.partner.add", "{\"a\":2,\"b\":40}", &r) == KEROSENE_OK && jget(r.c_str(), "sum") == "42", "apitest.partner.add: 2 + 40 = 42", r);
    ok(callFor("apitest.partner.add", "{\"a\":0.5,\"b\":0.25}", &r) == KEROSENE_OK && jget(r.c_str(), "sum") == "0.75", "and 0.5 + 0.25 = 0.75", r);
    ok(callFor("apitest.partner.add", "{\"a\":1}", &r) == KEROSENE_BAD_ARG && r == "null", "a missing argument: the partner says KEROSENE_BAD_ARG");
    const std::string args = "{\"list\":[1,\"two\",{\"three\":3}],\"text\":" + jsonText("h\xC3\xA9llo \"q\" \\ \xE6\x97\xA5") + "}";
    ok(callFor("apitest.partner.echo", args.c_str(), &r) == KEROSENE_OK && jget(r.c_str(), "args.list.2.three") == "3" &&
           jget(r.c_str(), "args.text") == "h\xC3\xA9llo \"q\" \\ \xE6\x97\xA5" && jget(r.c_str(), "caller") == AT_ID && jget(r.c_str(), "name") == "apitest.partner.echo",
       "apitest.partner.echo: our JSON, our id and the name went there and back untouched (quotes, backslash, UTF-8)", r);
    ok(callFor("apitest.partner.fail", "{}", &r) == 123 && jget(r.c_str(), "error") == "on purpose", "apitest.partner.fail: its own code (123) and its error", r);
    g_squareCaller.clear();
    ok(callFor("apitest.partner.nested", "{\"n\":9}", &r) == KEROSENE_OK && jget(r.c_str(), "square") == "81" && jget(r.c_str(), "via") == "partner",
       "apitest.partner.nested calls our square while our call waits: 81, through the partner", r);
    eqs(g_squareCaller, AT_PARTNER_ID, "our square saw the partner calling");
    const PartnerMathV1* m = static_cast<const PartnerMathV1*>(A->get_interface(C, "apitest.partner.math"));
    ok(m && m->size >= sizeof(PartnerMathV1) && m->add(2, 3) == 5 && m->mul(6, 7) == 42 && !strcmp(m->version(), AT_VERSION),
       "the partner's interface: add, mul and version through its table");
    if (!g_crashTested) {
        g_crashTested = true;  // once a session: three faults in 30 s would switch the partner off
        ok(callFor("apitest.partner.crash", "{}", &r) == KEROSENE_ERROR && r == "null", "apitest.partner.crash faults: KEROSENE_ERROR to us");
        ok(A->has_addon(C, AT_PARTNER_ID) == 1, "the partner keeps running (one fault is below the Fault Limit); the log blames it, not us");
    } else {
        skip("a service that faults", "once a session (three faults in 30 s would switch the partner off)");
    }
    // apitest.partner.temp is published over the next frames: its SERVICE_ADDED comes on the next frame, its
    // SERVICE_REMOVED at once (the run's SVC_ON and SVC_WAIT stages).
}

std::string oneLine(const std::string& s);
// ---- The widget self-test: drawing with every call, and with bad arguments, inside a real draw ------------------------
#include "bad_calls.h"

void KEROSENE_CALL drawSelfTest(void*, const KeroHudFrameV1* f) {
    if (g_selfDrawn) return;
    g_selfDrawn = true;
    runBadCalls(0, DRAWING, 1e9);
    section("Drawing inside a widget");
    ok(f->size >= sizeof(KeroHudFrameV1), "the frame's size");
    ok(fabsf(f->width - 320) < 0.01f && fabsf(f->height - 200) < 0.01f, "the frame has our box size", F("%.1f x %.1f", f->width, f->height));
    ok(f->scale > 0 && f->window_width > 0 && f->window_height > 0, "scale and window", F("scale %.3f, window %.0f x %.0f", f->scale, f->window_width, f->window_height));
    // Every call, normally.
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = 0x101820E0, b.fill_to = 0x304060E0, b.radius = 12, b.border = 0xFFFFFF60, b.shadow = 0x00000080;
    A->draw_box(C, 0, 0, f->width, f->height, &b);
    A->draw_rect(C, 10, 10, 50, 20, 0xFF4040FF);
    A->draw_line(C, 10, 40, 100, 60, 3, 0x40FF40FF);
    const float zig[8] = {10, 80, 40, 100, 70, 80, 100, 100};
    A->draw_lines(C, zig, 4, 4, 0x4040FFFF, 0);
    const float tri[6] = {120, 10, 160, 60, 80, 60};
    A->draw_poly(C, tri, 3, 0xFFFF00FF);
    A->draw_circle(C, 200, 40, 25, 0, 0xFF00FFFF);
    A->draw_circle(C, 260, 40, 25, 5, 0x00FFFFFF);
    A->draw_arc(C, 200, 120, 40, 8, -120, 120, 0xFFFFFFFF);
    A->draw_arc(C, 280, 120, 30, 0, 0, 90, 0xFF8000FF);
    A->draw_text(C, 10, 150, "Self-test", 24, 0xFFFFFFFF, KEROSENE_TEXT_SHADOW);
    A->clip_begin(C, 200, 150, 40, 40, 20);
    A->draw_rect(C, 190, 140, 60, 60, 0x80FF80FF);
    A->clip_end(C);
    ok(true, "every draw call with good arguments");
    // And badly: NaN, negative, empty, too many points, unknown fonts and pictures, unbalanced clips. Nothing may crash.
    const float nanv = NAN, inf = INFINITY;
    A->draw_rect(C, nanv, 0, 10, 10, 0xFFFFFFFF);
    A->draw_rect(C, 0, 0, -10, -10, 0xFFFFFFFF);
    A->draw_rect(C, 0, 0, inf, inf, 0xFFFFFFFF);
    A->draw_box(C, 0, 0, 10, 10, nullptr);
    KeroBoxStyleV1 zero;
    memset(&zero, 0, sizeof zero);
    A->draw_box(C, 0, 0, 10, 10, &zero);
    b.radius = 1e9f, b.shadow_size = 1e9f;
    A->draw_box(C, 0, 0, 10, 10, &b);
    A->draw_line(C, 0, 0, 0, 0, 5, 0xFFFFFFFF);
    A->draw_line(C, nanv, nanv, inf, inf, -1, 0xFFFFFFFF);
    A->draw_lines(C, nullptr, 5, 1, 0xFFFFFFFF, 1);
    A->draw_lines(C, zig, 0, 1, 0xFFFFFFFF, 1);
    A->draw_lines(C, zig, 1, 1, 0xFFFFFFFF, 1);
    std::vector<float> many(2 * 5000);
    for (size_t i = 0; i < many.size(); ++i) many[i] = float((i * 37) % 300);
    A->draw_lines(C, many.data(), 5000, 1, 0xFFFFFF20, 0);
    A->draw_poly(C, nullptr, 3, 0xFFFFFFFF);
    A->draw_poly(C, tri, 2, 0xFFFFFFFF);
    A->draw_poly(C, many.data(), 65, 0xFFFFFFFF);
    A->draw_poly(C, many.data(), 64, 0xFFFFFF20);
    A->draw_circle(C, 10, 10, -5, 0, 0xFFFFFFFF);
    A->draw_circle(C, 10, 10, 1e7f, 1, 0xFFFFFF10);
    A->draw_arc(C, 10, 10, 10, 2, 0, 100000, 0xFFFFFFFF);
    A->draw_arc(C, 10, 10, 10, 2, 90, -90, 0xFFFFFFFF);
    A->draw_text(C, 0, 0, nullptr, 20, 0xFFFFFFFF, 0);
    A->draw_text(C, 0, 0, "", 20, 0xFFFFFFFF, 0);
    A->draw_text(C, 0, 0, "x", 0, 0xFFFFFFFF, 0);
    A->draw_text(C, 0, 0, "x", -20, 0xFFFFFFFF, 0);
    A->draw_text(C, 0, 0, "bad UTF-8: \xFF\xFE\xC3", 20, 0xFFFFFFFF, 0);
    const std::string longText(20000, 'W');
    KeroTextStyleV1 st = KEROSENE_TEXT_STYLE(18, 0xFFFFFF40);
    st.flags = KEROSENE_TEXT_WRAP, st.max_width = 300, st.max_lines = 3;
    A->draw_text_ex(C, 0, 0, longText.c_str(), &st);
    A->draw_text_ex(C, 0, 0, "x", nullptr);
    KeroTextStyleV1 badFont = KEROSENE_TEXT_STYLE(20, 0xFFFFFFFF);
    badFont.font = 999;
    A->draw_text_ex(C, 0, 0, "unknown font", &badFont);
    A->draw_image(C, 0, 0, 0, 10, 10, 1);
    A->draw_image(C, 0x7FFFFFF, 0, 0, 10, 10, 1);
    A->draw_image(C, g_live, 0, 0, 0, 0, 1);
    A->draw_image(C, g_live, 0, 0, -5, -5, 2);
    A->draw_image_glow(C, 0x7FFFFFF, 0, 0, 10, 10, 0xFFFFFFFF);
    A->clip_end(C);
    A->clip_end(C);
    for (int i = 0; i < 40; ++i) A->clip_begin(C, float(i), float(i), 200, 200, 5);  // left open: they end with the draw
    A->clip_begin(C, 0, 0, -5, -5, -1);
    A->clip_begin(C, nanv, 0, 10, 10, 0);
    ok(true, "bad arguments to every draw call: nothing crashed");  // the 40 clips stay open: Kerosene ends them with the draw
    // Measuring
    KeroTextStyleV1 m = KEROSENE_TEXT_STYLE(24, 0xFFFFFFFF);
    float h1 = 0, h2 = 0;
    const float w1 = A->measure_text(C, "Hello, world", &m, &h1);
    ok(w1 > 50 && w1 < 400 && h1 > 10 && h1 < 60, "measure_text of a line", F("%.1f x %.1f", w1, h1));
    m.flags = KEROSENE_TEXT_WRAP, m.max_width = 100;
    const float w2 = A->measure_text(C, "Hello, world, this is a long line that has to wrap a few times", &m, &h2);
    ok(w2 <= 100.5f && h2 > h1 * 2.5f, "measure_text wrapped to 100 units", F("%.1f x %.1f", w2, h2));
    m.flags = KEROSENE_TEXT_ELLIPSIS;
    const float w3 = A->measure_text(C, "Hello, world, this is a long line that gets cut", &m, nullptr);
    ok(w3 <= 100.5f && w3 > 20, "measure_text cut with ...", F("%.1f", w3));
    ok(A->measure_text(C, nullptr, &m, nullptr) == 0 && A->measure_text(C, "", &m, nullptr) == 0, "measure_text of nothing: 0");
    for (KeroFont fnt = KEROSENE_FONT_DEFAULT; fnt <= KEROSENE_FONT_PRICEDOWN_GOLD; ++fnt) {
        KeroTextStyleV1 s = KEROSENE_TEXT_STYLE(30, 0xFFFFFFFF);
        s.font = fnt;
        ok(A->measure_text(C, "Kerosene 123", &s, nullptr) > 30, F("measure_text in font %u", fnt));
    }
    // world_to_screen: a point in front of the camera usually projects; any answer is fine, a crash isn't.
    float pos[4], xy[2] = {-1, -1};
    if (A->get_player_position(C, pos) == KEROSENE_OK) {
        const float w[3] = {pos[0], pos[1], pos[2] + 1};
        const int32_t r = A->world_to_screen(C, w, xy);
        ok(r == KEROSENE_OK || r == KEROSENE_ERROR, "world_to_screen of the player", r == KEROSENE_OK ? F("at %.0f, %.0f units", xy[0], xy[1]) : std::string("not on screen"));
    } else skip("world_to_screen of the player", "no player position (loading?)");
    const float bad[3] = {NAN, 0, 0};
    ok(A->world_to_screen(C, bad, xy) != KEROSENE_OK, "world_to_screen of NaN refused");
    ok(A->world_to_screen(C, nullptr, xy) != KEROSENE_OK, "world_to_screen(NULL) refused");
    g_selfDone = true;
}

// ---- results.txt and the Failures page --------------------------------------------------------------------------------
std::string seenLine(int t);
const char* eventName(int t);
void writeUndoResults(FILE* f);
void writeLimitsResults(FILE* f);
void writeCarsResults(FILE* f);
void writeMessagesResults(FILE* f);
std::string oneLine(const std::string& s) {  // control characters shown, so each check stays on one line
    std::string o;
    for (unsigned char c : s) o += c == '\n' ? "\\n" : c == '\r' ? "\\r" : c == '\t' ? "\\t" : c < 0x20 ? F("\\x%02X", c) : std::string(1, char(c));
    return o;
}
void writeResults() {
    const std::string path = dataDir() + "results.txt";
    FILE* f = openFile(path, "wb");
    if (!f) { A->notify(C, "API Test: couldn't write results.txt"); return; }
    fprintf(f, "API Test %s on Kerosene %s, addon API 1.%u, game build %u\r\n", AT_VERSION, A->kerosene_version, A->abi_minor, A->game_build);
    fprintf(f, "%s\r\n\r\n", g_lastRun.c_str());
    std::string sec;
    for (const Result& r : g_res) {
        if (r.section != sec) fprintf(f, "\r\n== %s\r\n", (sec = r.section).c_str());
        fprintf(f, "%s  %s%s%s\r\n", r.status.c_str(), oneLine(r.name).c_str(), r.detail.empty() ? "" : "  -- ", oneLine(r.detail).c_str());
    }
    fprintf(f, "\r\n== By hand (Game Events page): what's been seen this session\r\n");
    for (int t = 1; t <= 23; ++t)
        if (t != KEROSENE_EVENT_NAMED) fprintf(f, "%-26s %s\r\n", eventName(t), seenLine(t).c_str());
    fprintf(f, "\r\n== By hand (Hotkeys and Input page)\r\n");
    fprintf(f, "Test Hotkey: down %d, up %d, repeated %d. Vehicle only %d, on foot only %d, off by default %d, polled %d, in menu %d\r\n",
            g_hkDown, g_hkUp, g_hkRepeat, g_hkVehicleN, g_hkFootN, g_hkOffN, g_hkPolledN, g_hkInMenuN);
    fprintf(f, "Last key: %s. Typed: \"%s\". Widget clicks: %d. On-demand draws: %d\r\n", g_lastKey.c_str(), g_typed.c_str(), g_clicks, g_demandDraws);
    fprintf(f, "Named events heard: %d\r\n", g_namedTotal);
    for (const Named& n : g_recentNamed)
        fprintf(f, "  %s from %s: %.200s\r\n", n.name.c_str(), n.sender.empty() ? "(plugin or Lua)" : n.sender.c_str(), oneLine(n.json).c_str());
    if (!g_partnerReport.empty()) fprintf(f, "Partner's report: %s\r\n", g_partnerReport.c_str());
    writeUndoResults(f);
    writeLimitsResults(f);
    writeCarsResults(f);
    writeMessagesResults(f);
    fclose(f);
}

void showFailures() {
    A->menu_clear(C, g_failPage);
    int shown = 0;
    for (const Result& r : g_res) {
        if (r.status != "FAIL") continue;
        if (++shown > 100) { A->add_info(C, g_failPage, "... and more", "Every one is in results.txt.", nullptr, nullptr); break; }
        A->add_info(C, g_failPage, r.name.c_str(), (r.section + (r.detail.empty() ? "" : ": " + r.detail)).c_str(), nullptr, nullptr);
    }
    if (!shown) A->add_info(C, g_failPage, g_res.empty() ? "Not run yet" : "Nothing failed", "", nullptr, nullptr);
}

// ---- named events -----------------------------------------------------------------------------------------------------
void KEROSENE_CALL onApitest(void*, const KeroEventV1* e) {
    const KeroNamedEventV1* n = static_cast<const KeroNamedEventV1*>(e->data);
    if (!strcmp(n->sender, AT_ID)) ++g_ownEcho;
    if (!strcmp(n->name, "apitest.pong")) {
        g_partner = true;
        ++g_pongs;
        g_pongFrame = g_frame;
        g_pongOrder.push_back(atoi(jget(n->json, "n").c_str()));
        g_pongText = jget(n->json, "text");
        g_pongSeenSender = jget(n->json, "seen_sender");
        if (strcmp(n->sender, AT_PARTNER_ID)) g_pongSeenSender = "(pong came from \"" + std::string(n->sender) + "\")";
    } else if (!strcmp(n->name, "apitest.flood_count")) {
        g_floodCount = atoi(jget(n->json, "n").c_str());
    } else if (!strcmp(n->name, "apitest.report")) {
        g_partner = true;
        g_partnerReport = std::string(n->json, n->json_length);
    }
}
void KEROSENE_CALL onAnyNamed(void*, const KeroEventV1* e) {
    const KeroNamedEventV1* n = static_cast<const KeroNamedEventV1*>(e->data);
    ++g_namedTotal;
    g_recentNamed.push_front({n->name, n->sender, std::string(n->json, std::min<uint32_t>(n->json_length, 300))});
    while (g_recentNamed.size() > 12) g_recentNamed.pop_front();
}

// ---- the run ----------------------------------------------------------------------------------------------------------
// ---- the Undo Test page ------------------------------------------------------------------------------------------------
int32_t callFor(const char* name, const char* json, std::string* reply);
bool g_crash = false;  // Crash Me: a fault every tick, until Kerosene switches this addon off

// What the game had before the changes. This addon can't watch itself being switched off, but its variables last from one
// start to the next: it reads the same again when it's back on, and says whether anything is different.
struct UndoBefore {
    bool on = false;  // there's something to compare
    UndoPlace p;
    double preset = -1, station = 0;
    bool hasExposure = false, hasPreset = false, hasStation = false;
} g_before;
double g_compareAt = 0;  // when to compare (g_now), 0: not waiting to
std::string g_compareWhy, g_compareText = "not done yet", g_undoMissing = "nothing tried yet";
std::vector<std::string> g_compareLines;  // for results.txt

UndoTestKey exposureKey() { return undoKey(UNDOTEST_PICTURE_VALUE, joaat(kExposure)); }

// Asks the partner; false when it isn't there, or is one without the undo test. ON: what it has changed now.
bool askPartner(const std::string& json, std::string* on, std::string* missing = nullptr) {
    std::string r;
    if (callFor("apitest.partner.undo", json.c_str(), &r) != KEROSENE_OK) return false;
    if (on) *on = jget(r.c_str(), "on");
    if (missing) *missing = jget(r.c_str(), "missing");
    return true;
}
std::string partnerHasOn() {
    std::string on;
    askPartner("{}", &on);
    return on;
}
std::string placeJson(const char* what, const UndoPlace& p) {
    std::string had;
    for (int i = 0; i < kUndoFieldCount; ++i) had += F("\"%s\":%.5f,", kUndoFields[i].json, p.had[i]);
    return F("{\"do\":\"%s\",\"car0\":\"%llx\",\"car1\":\"%llx\",\"ped0\":\"%llx\",\"ped1\":\"%llx\",\"inside\":%d,\"x\":%.3f,\"y\":%.3f,\"z\":%.3f,"
             "%s\"exposure\":%.5f}", what, (unsigned long long)p.car[0], (unsigned long long)p.car[1],
             (unsigned long long)p.ped[0], (unsigned long long)p.ped[1], p.inside, p.at[0], p.at[1], p.at[2], had.c_str(), p.exposure);
}

// You, the car and what they have now. "" or why it can't be done here.
std::string readBefore(UndoBefore* b) {
    *b = UndoBefore{};
    float pos[4];
    if (U->player(C, b->p.ped) != KEROSENE_OK || A->get_player_position(C, pos) != KEROSENE_OK) return "you're not in the game yet";
    for (int i = 0; i < 3; ++i) b->p.at[i] = pos[i];
    const bool car = U->car(C, b->p.car, &b->p.inside) == KEROSENE_OK;  // the picture is read without one too: the automatic run needs no car
    double v = 0;
    for (int i = 0; car && i < kUndoFieldCount; ++i) if (carRead(b->p.car, kUndoFields[i].field, &v)) b->p.had[i] = float(v);
    b->hasExposure = undoRead(exposureKey(), &v);
    if (b->hasExposure) b->p.exposure = float(v);
    b->hasPreset = undoRead(undoKey(UNDOTEST_PRESET), &b->preset);
    b->hasStation = undoRead(undoKey(UNDOTEST_TUNE), &b->station);
    return car ? "" : "no car nearby. Get in one, or stand next to one";
}

// Are the changes of Change One of Everything on? Other pages can have some of their own.
bool g_undoOn = false;
bool messagesPageHasOn();
bool worldPageHasOn();
bool valuesPageHasOn();
bool weaponsPageHasOn();
void messagesStopped(const char* by);
bool undoTestOn() {
    if (g_undoOn && undoReport().empty()) g_undoOn = false;
    return g_undoOn;
}
constexpr double kCompareAfter = 4;  // the picture takes a few frames to change back, the car's radio up to 2 s
bool g_compareWaited = false;        // for other changes to go: those take as long to be back
void startCompare(const char* why) {
    g_undoOn = false;  // they were just undone
    if (!g_before.on) return;
    g_compareAt = g_now + kCompareAfter;
    g_compareWaited = false;
    g_compareWhy = why;
    g_compareText = "checking...";
}
void stepCompare() {
    if (!g_compareAt || g_now < g_compareAt || !U) return;
    if (!undoReport().empty()) {  // another page's: Change One of Everything ends the wait
        g_compareText = messagesPageHasOn() ? "waiting: press Take Them Down on Game Messages" : worldPageHasOn() ? "waiting: press Take It All Away on Sound, World and Picture" : valuesPageHasOn() ? "waiting: press Put It All Back on Live Game Values" : "waiting: changes from Cars and Markers or Limits Test are on";
        g_compareAt = g_now + 0.5, g_compareWaited = true;
        return;
    }
    if (!partnerHasOn().empty()) {  // its values are in the game, so it can't be as it was yet
        g_compareText = "waiting: the partner's changes are still on";
        g_compareAt = g_now + 0.5, g_compareWaited = true;
        return;
    }
    if (g_compareWaited) {
        g_compareAt = g_now + kCompareAfter, g_compareWaited = false;
        g_compareText = "checking...";
        return;
    }
    g_compareAt = 0;
    std::string wrong;
    int checked = 0;
    g_compareLines.clear();
    auto line = [&](const char* what, bool good, const std::string& detail) {
        ++checked;
        g_compareLines.push_back(std::string(good ? "back  " : "NOT BACK  ") + what + "  -- " + detail);
        if (!good) wrong += (wrong.empty() ? "" : "; ") + std::string(what) + " " + detail;
    };
    auto near_ = [](double a, double b, double by) { return fabs(a - b) <= by; };
    double v = 0;
    const UndoPlace& p = g_before.p;
    for (int i = 0; i < kUndoFieldCount; ++i) {
        const UndoField& f = kUndoFields[i];
        if (!(p.had[i] > 0)) continue;
        if (carRead(p.car, f.field, &v)) line(f.what, near_(v, p.had[i], p.had[i] * f.by), F(f.show, v, p.had[i]));
        else if (!i) { g_compareLines.push_back("not checked  the car  -- it's gone"); break; }
    }
    if (g_before.hasExposure && undoRead(exposureKey(), &v)) line("the brightness", near_(v, p.exposure, 0.1), F("%.2f, was %.2f", v, p.exposure));
    if (g_before.hasPreset && undoRead(undoKey(UNDOTEST_PRESET), &v))  // -1 is none: Rain may have gone off meanwhile
        line("the picture's look", v == g_before.preset || v < 0, F("%.0f, was %.0f (-1: the game's own)", v, g_before.preset));
    if (g_before.hasStation && undoRead(undoKey(UNDOTEST_TUNE), &v))  // you may have changed cars or stations: only ours is wrong
        line("the radio", uint32_t(v) != joaat(kStationId), F("station %08X, was %08X", uint32_t(v), uint32_t(g_before.station)));
    if (g_undoSound) line("the tone", U->sound_playing(C, g_undoSound) != 1, U->sound_playing(C, g_undoSound) == 1 ? "still playing" : "stopped");
    g_before.on = false;
    g_compareText = !checked ? "nothing here could be read back" : wrong.empty() ? F("yes, %d of %d back (after %s)", checked, checked, g_compareWhy.c_str())
                                                                                 : "NO: " + wrong + " (after " + g_compareWhy + ")";
    A->log(C, wrong.empty() ? KEROSENE_LOG_INFO : KEROSENE_LOG_WARNING, ("Undo Test: is the game back? " + g_compareText).c_str());
    A->notify(C, wrong.empty() ? "API Test: what can be read is back to normal" : "API Test: something is NOT back: see the Undo Test page");
}

// ---- the Limits Test page ----------------------------------------------------------------------------------------------
struct Took {
    int tried = 0;  // the first so many places were asked for
    uint64_t ped[2] = {};
    bool good = false, skipped = false;
    std::string line = "not done yet";
} g_took[kLimits];
std::string g_partnerGot = "not done yet", g_carsText = "not done yet";
std::vector<std::array<uint64_t, 2>> g_cars;
bool g_carsBusy = false;
constexpr int kMostCars = 5;

UndoTestShare shareNow(int32_t which) {
    UndoTestShare s = {};
    U->share(C, which, &s);
    return s;
}
void giveBack(int which) {
    Took& t = g_took[which];
    for (int n = 0; n < t.tried; ++n) leavePlace(which, n, t.ped);
    t.tried = 0;
}
// Takes one after the other until Kerosene says no, and one more than that. What went on is in g_took.
void askForTooMuch(int which) {
    Took& t = g_took[which];
    const UndoTestShare before = shareNow(which);
    t.good = t.skipped = false;
    char why[160] = "";
    if (!U->ready(C, kLimitKinds[which], why, sizeof why)) { t.skipped = true, t.line = std::string("skipped: ") + (*why ? why : "this ViceHook can't"); return; }
    uint64_t me[2] = {};
    U->player(C, me);
    if (me[0] != t.ped[0] || me[1] != t.ped[1]) giveBack(which);  // another character now: the bones it holds are the old one's
    t.ped[0] = me[0], t.ped[1] = me[1];
    int got = 0, first = -1, n = 0;
    int32_t r = KEROSENE_OK;
    for (; n < placesToTry(which); ++n) {
        r = takePlace(which, n, t.ped);
        if (r == KEROSENE_LIMIT) break;
        if (r == KEROSENE_OK && first < 0) first = n;
        got += r == KEROSENE_OK;
    }
    if (n > t.tried) t.tried = n;
    const UndoTestShare now = shareNow(which);
    if (r != KEROSENE_LIMIT) {
        t.skipped = which == UNDOTEST_SHARE_BONES && got > 0 && now.mine < now.share;
        t.line = t.skipped ? F("skipped: only %d bones known here, and the share is %d. Set Bones Per Addon lower", got, now.share)
                           : F("NO: %d taken, and never KEROSENE_LIMIT (the last answer: %d)", got, r);
        return;
    }
    const bool everyone = now.mine < now.share;  // the others have the rest
    const bool again = first < 0 || takePlace(which, first, t.ped) == KEROSENE_OK;  // what it has it can always set again
    t.good = again && now.mine <= now.share && (!everyone || now.used >= now.most) && now.mine >= before.mine;
    t.line = F("%s%d of %d%s, one more: KEROSENE_LIMIT", t.good ? "good: " : "NO: ", now.mine, now.share, everyone ? " (all addons' are used up)" : "") +
             (again ? "" : ", but one it had couldn't be set again");
}
// "0,0,0": the partner got one of each. "": it isn't there.
std::string askPartnerShare() {
    UndoPlace p;
    U->player(C, p.ped);
    std::string got;
    return askPartner(placeJson("share", p), nullptr, &got) ? got : "";
}
bool limitsBusy() {
    if (g_stage == IDLE || g_stage == DONE) return false;
    A->notify(C, "API Test: wait until the automatic tests are done");
    return true;
}
void KEROSENE_CALL limitsAsk(void*) {
    if (limitsBusy()) return;
    if (messagesPageHasOn()) { A->notify(C, "API Test: first press Take Them Down on Game Messages"); return; }  // it would take these too
    int good = 0, skipped = 0;
    for (int i = 0; i < kLimits; ++i) askForTooMuch(i), good += g_took[i].good, skipped += g_took[i].skipped;
    A->notify(C, good == kLimits ? "API Test: good: each limit answered KEROSENE_LIMIT" : good + skipped == kLimits ? "API Test: some were skipped: see the rows" : "API Test: NOT as it should be: see the rows");
}
void KEROSENE_CALL limitsPartner(void*) {
    if (limitsBusy()) return;
    const std::string got = askPartnerShare();
    g_partnerGot = got.empty() ? "API Test Partner isn't running (or is an older one)" : got == "0,0,0" ? "yes: a bone, a phone tile and a text label"
                   : "NO: bone, tile, label answered " + got + " (0: got it, 7: KEROSENE_LIMIT)";
    A->notify(C, got == "0,0,0" ? "API Test: yes, the partner still gets its own" : ("API Test: " + g_partnerGot).c_str());
}
void KEROSENE_CALL carsJob(void*) {
    const UndoTestShare before = shareNow(UNDOTEST_SHARE_VEHICLES);
    float at[4];
    if (A->get_player_position(C, at) != KEROSENE_OK) { g_carsBusy = false, g_carsText = "you're not in the game yet"; return; }
    int32_t r = KEROSENE_OK;
    int made = 0;
    double ms = 0;
    for (int i = 0; i <= kMostCars && r == KEROSENE_OK; ++i) {
        const float ahead = 8.f + 7.f * float(i);
        std::array<uint64_t, 2> car = {};
        const auto t0 = std::chrono::steady_clock::now();
        r = A->spawn_vehicle(C, A->model_key(C, "buffalo"), at[0] - sinf(at[3]) * ahead, at[1] + cosf(at[3]) * ahead, at[2] + 0.5f, at[3], car.data());
        ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (r == KEROSENE_OK) g_cars.push_back(car), ++made;
        else if (car[0] || car[1]) r = -1;  // refused, but a handle came back
    }
    const UndoTestShare now = shareNow(UNDOTEST_SHARE_VEHICLES);
    g_carsBusy = false;
    const bool good = r == KEROSENE_LIMIT && now.mine == before.mine + made && (now.mine == now.share || now.used >= now.most);
    g_carsText = good ? F("good: %d of %d, one more: KEROSENE_LIMIT after %.0f ms", now.mine, now.share, ms) : F("NO: %d made (%d of %d), then the answer was %d", made, now.mine, now.share, r);
    A->notify(C, good ? "API Test: good: the car over the limit was refused" : ("API Test: " + g_carsText).c_str());
}
void KEROSENE_CALL limitsCars(void*) {
    if (limitsBusy() || g_carsBusy) return;
    const UndoTestShare s = shareNow(UNDOTEST_SHARE_VEHICLES);
    if (s.share > kMostCars) {  // the usual 49 cars would fill the street
        g_carsText = F("set Vehicles Per Addon to 3 first (it's %d)", s.share);
        A->notify(C, "API Test: first set Settings > Advanced > Addon Settings > Limits > Vehicles Per Addon to 3");
        return;
    }
    g_carsBusy = A->post_job(C, "Cars until refused", carsJob, nullptr) == KEROSENE_OK;
    g_carsText = g_carsBusy ? "spawning..." : "the job queue is full: try again";
}
void KEROSENE_CALL limitsBack(void*) {
    if (limitsBusy()) return;
    if (g_carsBusy) { A->notify(C, "API Test: wait until the cars are there"); return; }
    for (int i = 0; i < kLimits; ++i) giveBack(i);
    g_cars.erase(std::remove_if(g_cars.begin(), g_cars.end(), [](const std::array<uint64_t, 2>& car) { return A->delete_spawned(C, car.data()) != KEROSENE_ERROR; }), g_cars.end());
    A->notify(C, g_cars.empty() ? "API Test: all given back" : "API Test: all given back; the game keeps a car a moment longer, and Kerosene is still deleting it");
}
std::string limitsHeld() {
    std::string out;
    static const char* const kNames[UNDOTEST_SHARES] = {"bones", "tiles", "labels", "markers", "changed cars", "sounds", "stations", "picture values", "marked things", "changed bodies", "clothes", "game values", "weapon numbers", "wheel weapons", "cars", "peds"};
    static_assert(UNDOTEST_SHARES == 16, "name the new share");
    for (int i = 0; i < UNDOTEST_SHARES; ++i) {
        const UndoTestShare s = shareNow(i | UNDOTEST_SHARE_OWN);  // drawn every frame
        out += F("%s%s %d of %d", i ? ", " : "", kNames[i], s.mine, s.share);
    }
    return out;
}
void writeLimitsResults(FILE* f) {
    if (!U) return;
    fprintf(f, "\r\n== By hand (Limits Test page)\r\n");
    for (int i = 0; i < kLimits; ++i) fprintf(f, "  %s: %s\r\n", kLimitNames[i], oneLine(g_took[i].line).c_str());
    fprintf(f, "  the partner still gets some: %s\r\n  cars: %s\r\n  this addon has now: %s\r\n", oneLine(g_partnerGot).c_str(), oneLine(g_carsText).c_str(), limitsHeld().c_str());
}

// ---- the Cars and Markers page -----------------------------------------------------------------------------------------
// Kerosene undoes all of it when this addon stops, but the car made here. "The car" is the one you're in, or the nearest.
std::vector<std::array<uint64_t, 2>> g_changed;  // the cars whose handling this page changed
KeroItem g_sirenRow = 0;
bool g_sirenOn = false;
std::array<uint64_t, 2> g_sirenCar = {};
double g_carReadAt = -1;  // when the live rows were read last (g_now), below 0: read them now
std::string g_carRows[3];  // weight and grip, brakes and steering, first gear

const char* const kPlateText = "API  001";
std::array<uint64_t, 2> g_plateCar = {};  // the car made here
bool g_plateBusy = false;
double g_plateAt = 0;  // when to read it (g_now), 0: not waiting to
int32_t g_plateSet = 0;
std::string g_plateLine = "no car made yet";
int g_starts = 0;  // how often this addon started

KeroMarker g_around[4] = {}, g_onCar = 0;  // north, east, south, west
float g_aroundAt[3] = {}, g_aroundFar = 0;
int g_look = 0;

void say(const std::string& s) { A->notify(C, ("API Test: " + s).c_str()); }
bool markerThere(KeroMarker m) { return m && A->marker_look(C, m, KEROSENE_MARKER_ICON_KEEP, KEROSENE_MARKER_COLOR_KEEP, 0) != KEROSENE_BAD_HANDLE; }  // it changes nothing
int markersOn() {
    int n = markerThere(g_onCar);
    for (KeroMarker m : g_around) n += markerThere(m);
    return n;
}
bool carsPageHasOn() { return U && (!g_changed.empty() || g_sirenOn || markersOn()); }
void carsPageForget() {  // it's all undone already
    g_changed.clear(), g_carReadAt = -1;
    if (g_sirenOn) A->item_set_toggle(C, g_sirenRow, 0);
    g_sirenOn = false;
    for (KeroMarker& m : g_around) m = 0;
    g_onCar = 0, g_look = 0;
}
bool theCar(std::array<uint64_t, 2>* car) {
    int32_t inside = 0;
    if (U->car(C, car->data(), &inside) == KEROSENE_OK) return true;
    say("no car nearby. Get in one, or stand next to one");
    return false;
}

bool carsBlocked() {  // no more changes from this page now
    if (limitsBusy()) return true;
    if (messagesPageHasOn()) return say("first press Take Them Down on Game Messages"), true;
    if (!undoTestOn()) return false;
    say("first press Undo It Myself on Undo Test");  // or Put the Car Back takes its changes too
    return true;
}

struct Step { int32_t field; float times; };
void changeTheCar(const std::vector<Step>& steps, const char* done) {
    std::array<uint64_t, 2> car = {};
    if (!theCar(&car)) return;
    std::string refused;
    int changed = 0;
    for (const Step& st : steps) {
        float own = 0;  // before any addon changed it, so pressing twice doesn't add up
        int32_t r = A->vehicle_handling_get(C, car.data(), st.field, nullptr, &own);
        if (r == KEROSENE_OK) r = A->vehicle_handling_set(C, car.data(), st.field, inRange(st.field, own * st.times));
        if (r == KEROSENE_OK) ++changed;
        else if (refused.empty()) refused = std::string(rangeOf(st.field).name) + " (" + whyNot(r, "vehicle_handling") + ")";
    }
    if (changed && std::find(g_changed.begin(), g_changed.end(), car) == g_changed.end()) g_changed.push_back(car);
    g_carReadAt = -1;
    say(refused.empty() ? done : std::string(changed ? "not all of it: " : "nothing changed: ") + refused);
}
void KEROSENE_CALL carsWeak(void*) {
    if (!carsBlocked()) changeTheCar({{KEROSENE_HANDLING_BRAKES, 0.2f}, {KEROSENE_HANDLING_HANDBRAKE, 0.2f}, {KEROSENE_HANDLING_STEERING, 0.4f}}, "brakes and handbrake x0.2, steering x0.4");
}
void KEROSENE_CALL carsHeavy(void*) {
    if (!carsBlocked()) changeTheCar({{KEROSENE_HANDLING_MASS, 3}, {KEROSENE_HANDLING_GRIP, 0.4f}}, "weight x3, grip x0.4");
}
void KEROSENE_CALL carsGears(void*) {
    std::array<uint64_t, 2> car = {};
    if (carsBlocked() || !theCar(&car)) return;
    float count = 0;
    if (const int32_t r = A->vehicle_handling_get(C, car.data(), KEROSENE_HANDLING_GEAR_COUNT, &count, nullptr); r != KEROSENE_OK) return say("its gears can't be read: " + whyNot(r, "vehicle_handling"));
    std::vector<Step> steps;
    for (int n = 1; n < int(count); ++n) steps.push_back({KEROSENE_HANDLING_GEAR(n), 0.6f});
    if (steps.empty()) return say("this car has no forward gears");
    changeTheCar(steps, F("%d forward gears x0.6", int(steps.size())).c_str());
}
void KEROSENE_CALL carsSiren(void*, int32_t on) {
    if (on ? carsBlocked() : limitsBusy()) { A->item_set_toggle(C, g_sirenRow, g_sirenOn); return; }
    if (on) {
        int32_t r = KEROSENE_ERROR;
        if (theCar(&g_sirenCar)) {
            r = A->vehicle_siren_traffic(C, g_sirenCar.data(), 1);
            say(r == KEROSENE_OK ? "on: traffic should stop for this car" : "not on: " + whyNot(r, "vehicle_siren_traffic"));
        }
        g_sirenOn = r == KEROSENE_OK;
    } else {
        const int32_t r = A->vehicle_siren_traffic(C, g_sirenCar.data(), 0);
        g_sirenOn = r != KEROSENE_OK && r != KEROSENE_BAD_HANDLE;
        say(r == KEROSENE_OK ? "off again, on the same car" : r == KEROSENE_BAD_HANDLE ? "off: that car is gone" : "still on: " + whyNot(r, "vehicle_siren_traffic"));
    }
    A->item_set_toggle(C, g_sirenRow, g_sirenOn);
}
void KEROSENE_CALL carsBack(void*) {
    if (limitsBusy()) return;
    if (g_changed.empty() && !g_sirenOn) return say("nothing on this page is changed");
    int back = 0, gone = 0;
    std::string refused;
    if (g_sirenOn) {
        const int32_t r = A->vehicle_siren_traffic(C, g_sirenCar.data(), 0);
        g_sirenOn = r != KEROSENE_OK && r != KEROSENE_BAD_HANDLE;
        if (g_sirenOn) refused = whyNot(r, "vehicle_siren_traffic");
        else if (std::find(g_changed.begin(), g_changed.end(), g_sirenCar) == g_changed.end()) (r == KEROSENE_OK ? back : gone)++;
        A->item_set_toggle(C, g_sirenRow, g_sirenOn);
    }
    g_changed.erase(std::remove_if(g_changed.begin(), g_changed.end(), [&](const std::array<uint64_t, 2>& car) {
        const int32_t r = A->vehicle_handling_reset(C, car.data(), KEROSENE_HANDLING_ALL);
        if (r != KEROSENE_OK && r != KEROSENE_BAD_HANDLE) return refused = whyNot(r, "vehicle_handling"), false;
        (r == KEROSENE_OK ? back : gone)++;
        return true;
    }), g_changed.end());
    g_carReadAt = -1;
    say(!refused.empty() ? "not put back: " + refused : F("%d car%s put back", back, back == 1 ? "" : "s") + (gone ? F(", %d gone", gone) : ""));
}
const std::string& thisCar(int row) {  // drawn every frame, read 4 times a second
    if (g_carReadAt >= 0 && g_now < g_carReadAt + 0.25) return g_carRows[row];
    g_carReadAt = g_now;
    for (std::string& r : g_carRows) r.clear();
    uint64_t car[2] = {};
    int32_t inside = 0;
    if (U->car(C, car, &inside) != KEROSENE_OK) return g_carRows[0] = "no car", g_carRows[row];
    const auto now = [&car](int32_t field, const char* show) { double v = 0; return carRead(car, field, &v) ? F(show, v) : std::string("?"); };  // ?: it hasn't got one
    g_carRows[0] = now(KEROSENE_HANDLING_MASS, "%.0f kg") + ", " + now(KEROSENE_HANDLING_GRIP, "%.2f");
    g_carRows[1] = now(KEROSENE_HANDLING_BRAKES, "%.2f") + ", " + now(KEROSENE_HANDLING_STEERING, "%.2f");
    g_carRows[2] = now(KEROSENE_HANDLING_GEAR(1), "%.2f");
    return g_carRows[row];
}

int32_t deletePlateCar() {  // the car made here, if there is one
    const std::array<uint64_t, 2> car = g_plateCar;
    g_plateCar = {}, g_plateAt = 0;
    return car[0] || car[1] ? A->delete_spawned(C, car.data()) : KEROSENE_NOT_FOUND;
}
void KEROSENE_CALL plateJob(void*) {
    const int start = g_starts;
    float at[4];
    if (A->get_player_position(C, at) != KEROSENE_OK) { g_plateBusy = false, g_plateLine = "you're not in the game yet"; return say(g_plateLine); }
    std::array<uint64_t, 2> car = {};
    const int32_t r = A->spawn_vehicle(C, A->model_key(C, "buffalo"), at[0] - sinf(at[3]) * 8, at[1] + cosf(at[3]) * 8, at[2] + 0.5f, at[3], car.data());
    if (start != g_starts) {  // switched off and on while the game made it: the page starts clean
        if (r == KEROSENE_OK) A->delete_spawned(C, car.data());
        return;
    }
    g_plateBusy = false;
    if (r != KEROSENE_OK) { g_plateLine = F("the car wasn't made: spawn_vehicle answered %d", r); return say(g_plateLine); }
    // At once: a second later it's too late.
    g_plateSet = A->vehicle_plate_set(C, car.data(), kPlateText);
    g_plateCar = car, g_plateAt = g_now + 2, g_plateLine = "reading it in 2 seconds...";
    say(g_plateSet == KEROSENE_OK ? "the car is there. Look at its plate" : "the car is there, but its plate wasn't set: " + whyNot(g_plateSet, "vehicle_plate"));
}
void KEROSENE_CALL plateNew(void*) {
    if (limitsBusy()) return;
    if (g_plateBusy) return say("wait until the car is there");
    deletePlateCar();  // the one before, or they'd pile up
    g_plateBusy = A->post_job(C, "A car with a plate", plateJob, nullptr) == KEROSENE_OK;
    g_plateLine = g_plateBusy ? "making the car..." : "the job queue is full: try again";
    if (!g_plateBusy) say(g_plateLine);  // else the job says it when the car is there
}
void stepPlate() {
    if (!g_plateAt || g_now < g_plateAt) return;
    g_plateAt = 0;
    char now[16] = "";
    const int32_t late = A->vehicle_plate_set(C, g_plateCar.data(), "TOO LATE"), r = A->vehicle_plate_get(C, g_plateCar.data(), now, sizeof now);
    std::string wrong;
    auto add = [&wrong](const std::string& s) { wrong += (wrong.empty() ? "" : "; ") + s; };
    if (g_plateSet != KEROSENE_OK) add("it wasn't set: " + whyNot(g_plateSet, "vehicle_plate"));
    if (r != KEROSENE_OK) add(r == KEROSENE_NOT_FOUND ? "the car has no plate text" : "it can't be read: " + whyNot(r, "vehicle_plate"));
    else if (strcmp(now, kPlateText)) add(F("it reads \"%s\"", now));
    if (late != KEROSENE_ERROR && late != KEROSENE_BAD_HANDLE) add(F("TOO LATE should be refused, and the answer was %d", late));  // gone: said above
    g_plateLine = wrong.empty() ? std::string(kPlateText) + ": right" : "NO: " + wrong;
    say("its plate: " + g_plateLine);
}
void KEROSENE_CALL plateDelete(void*) {
    if (limitsBusy()) return;
    if (g_plateBusy) return say("wait until the car is there");
    const int32_t r = deletePlateCar();
    if (r != KEROSENE_NOT_FOUND) g_plateLine = "no car now";
    say(r == KEROSENE_NOT_FOUND ? "there is no car from this page" : r == KEROSENE_ERROR ? "the game keeps the car a moment longer, and Kerosene is still deleting it" : "the car is deleted");
}

struct Look { uint32_t icon, color; const char* what; };
const Look kLooks[] = {{KEROSENE_MARKER_ICON_GARAGE, KEROSENE_MARKER_COLOR_RED, "a red garage"}, {KEROSENE_MARKER_ICON_PLANE, KEROSENE_MARKER_COLOR_LIGHT_BLUE, "a light blue plane"},
                       {KEROSENE_MARKER_ICON_CASH, KEROSENE_MARKER_COLOR_GREEN, "green cash"}, {KEROSENE_MARKER_ICON_TAXI, KEROSENE_MARKER_COLOR_YELLOW, "a yellow taxi"},
                       {KEROSENE_MARKER_ICON_LOCK, KEROSENE_MARKER_COLOR_PURPLE, "a purple lock"}};
constexpr int kLookCount = int(sizeof kLooks / sizeof *kLooks);
int32_t placeAround(int i, bool move) {  // i: north, east, south, west
    static const float dx[] = {0, 1, 0, -1}, dy[] = {1, 0, -1, 0};
    const float x = g_aroundAt[0] + dx[i] * g_aroundFar, y = g_aroundAt[1] + dy[i] * g_aroundFar, z = g_aroundAt[2];
    static const uint32_t kinds[] = {KEROSENE_MARKER_KIND_PIN, KEROSENE_MARKER_KIND_DOT, KEROSENE_MARKER_KIND_OBJECTIVE, KEROSENE_MARKER_KIND_ICON};
    return move ? A->marker_move(C, g_around[i], x, y, z) : A->marker_add(C, x, y, z, kinds[i], &g_around[i]);
}
void KEROSENE_CALL markersAround(void*) {
    if (carsBlocked()) return;
    float at[4];
    if (A->get_player_position(C, at) != KEROSENE_OK) return say("you're not in the game yet");
    for (KeroMarker& m : g_around) if (m) A->marker_remove(C, m), m = 0;
    for (int i = 0; i < 3; ++i) g_aroundAt[i] = at[i];
    g_aroundFar = 60;
    int made = 0;
    std::string refused;
    for (int i = 0; i < 4; ++i) {
        const int32_t r = placeAround(i, false);
        if (r == KEROSENE_OK) ++made;
        else if (refused.empty()) refused = whyNot(r, "marker");
    }
    if (g_around[3])
        if (const int32_t r = A->marker_look(C, g_around[3], KEROSENE_MARKER_ICON_BANK, KEROSENE_MARKER_COLOR_GOLD, 0); r != KEROSENE_OK && refused.empty()) refused = "the bank icon: " + whyNot(r, "marker_look");
    say(F("%d of 4 markers are on, 60 m around you", made) + (refused.empty() ? "" : ". " + refused));
}
void KEROSENE_CALL markerOnCar(void*) {
    std::array<uint64_t, 2> car = {};
    if (carsBlocked() || !theCar(&car)) return;
    if (g_onCar) A->marker_remove(C, g_onCar), g_onCar = 0;
    int32_t r = A->marker_add_entity(C, car.data(), KEROSENE_MARKER_KIND_ICON, &g_onCar);
    if (r != KEROSENE_OK) return say("no marker: " + whyNot(r, "marker"));
    r = A->marker_look(C, g_onCar, KEROSENE_MARKER_ICON_CAR, KEROSENE_MARKER_COLOR_ORANGE, 0);
    say(r == KEROSENE_OK ? "an orange car icon is on the car" : "a marker is on the car, but without its icon: " + whyNot(r, "marker_look"));
}
void KEROSENE_CALL markersLook(void*) {
    if (limitsBusy()) return;
    const bool bigger = g_look == kLookCount;
    const Look look = bigger ? Look{KEROSENE_MARKER_ICON_KEEP, KEROSENE_MARKER_COLOR_KEEP, "size 2"} : kLooks[g_look];
    int changed = 0;
    std::string refused;
    for (KeroMarker m : {g_around[3], g_onCar}) {
        if (!markerThere(m)) continue;
        const int32_t r = A->marker_look(C, m, look.icon, look.color, bigger ? 2.f : 1.f);
        if (r == KEROSENE_OK) ++changed;
        else refused = whyNot(r, "marker_look");
    }
    if (!changed && refused.empty()) return say("first press Put Four Markers Around Me or Put One on the Car");
    if (!refused.empty()) return say("refused: " + refused);
    say(F("look %d of %d: %s", g_look + 1, kLookCount + 1, look.what));
    g_look = (g_look + 1) % (kLookCount + 1);
}
void KEROSENE_CALL markersMove(void*) {
    if (limitsBusy()) return;
    if (std::none_of(g_around, g_around + 4, markerThere)) return say("first press Put Four Markers Around Me");
    g_aroundFar += 60;
    int moved = 0;
    std::string refused;
    for (int i = 0; i < 4; ++i) {
        if (!g_around[i]) continue;
        const int32_t r = placeAround(i, true);
        if (r == KEROSENE_OK) ++moved;
        else refused = whyNot(r, "marker");
    }
    say(F("%d moved, now %.0f m from where you stood", moved, g_aroundFar) + (refused.empty() ? "" : ". " + refused));
}
void KEROSENE_CALL markersRemove(void*) {
    if (limitsBusy()) return;
    int removed = 0;
    std::string refused;
    for (KeroMarker* m : {&g_around[0], &g_around[1], &g_around[2], &g_around[3], &g_onCar}) {
        if (!*m) continue;
        const int32_t r = A->marker_remove(C, *m);
        if (r == KEROSENE_OK) ++removed;
        if (r == KEROSENE_OK || r == KEROSENE_BAD_HANDLE) *m = 0;  // one whose car is gone went with it
        else refused = whyNot(r, "marker");
    }
    g_look = 0;
    say(!refused.empty() ? "not removed: " + refused : removed ? F("%d marker%s removed", removed, removed == 1 ? "" : "s") : "no markers from this page are on");
}
void carsPageStart() {
    ++g_starts;
    if (!U) return;
    deletePlateCar();  // one that was still being made when this addon stopped, or a crash left
    carsPageForget();
    g_plateBusy = false, g_plateLine = "no car made yet";
}
void writeCarsResults(FILE* f) {
    if (U) fprintf(f, "\r\n== By hand (Cars and Markers page)\r\n  its plate: %s\r\n", oneLine(g_plateLine).c_str());
}

// ---- the Sound, World and Picture page ---------------------------------------------------------------------------------
// All of it is undone when this addon stops. What's on is always asked, never remembered: another page may have undone it.
bool hasNewCalls() { return U && KEROSENE_API_HAS(A, picture_value_clear); }
const char* const kTone = "undo_tone.wav";  // toneFile's
KeroSound g_toneHere = 0, g_toneOnCar = 0;
KeroStation g_station = 0;
const char* const kPresets[] = {"EquipmentNightVision", "w_mod_precip_100_heavyrain", "drunk", "underwater"};  // the first two are known to be there
int32_t g_lookPick = 0;

struct LiveText {  // drawn every frame, read twice a second
    double at = -1;
    std::string text;
    template <class F2> const std::string& get(F2 read) {
        if (at < 0 || g_now < at || g_now - at >= 0.5) text = read(), at = g_now;
        return text;
    }
};
LiveText g_liveTones, g_liveRadio, g_liveWorld, g_liveOwner, g_liveBudget, g_livePicture;
std::vector<std::array<uint64_t, 2>> g_marked;  // the cars this page marked

void worldPageForget() { g_toneHere = g_toneOnCar = 0, g_station = 0, g_marked.clear(); }  // it's all undone already
bool worldBlocked() {  // no more changes from this page now: they'd mix with the other tests' own
    if (limitsBusy()) return true;
    if (messagesPageHasOn()) return say("first press Take Them Down on Game Messages"), true;
    if (!undoTestOn()) return false;
    return say("first press Undo It Myself on Undo Test"), true;
}

void KEROSENE_CALL tonePlay(void*) {
    if (worldBlocked()) return;
    float at[4];
    if (toneFile().empty()) return say("the tone's file couldn't be written");
    if (A->get_player_position(C, at) != KEROSENE_OK) return say("you're not in the game yet");
    A->sound_stop(C, g_toneHere);
    KeroSoundOptionsV1 o = {sizeof o};
    o.range = 30, o.loop = 1;
    const int32_t r = A->sound_play_at(C, kTone, at[0], at[1], at[2], &o, &g_toneHere);
    say(r == KEROSENE_OK ? "a tone where you stand. Walk 30 m away" : "no tone: " + whyNot(r, "sound"));
}
void KEROSENE_CALL toneOnCar(void*) {
    if (worldBlocked()) return;
    std::array<uint64_t, 2> car = {};
    if (toneFile().empty()) return say("the tone's file couldn't be written");
    if (!theCar(&car)) return;
    A->sound_stop(C, g_toneOnCar);
    KeroSoundOptionsV1 o = {sizeof o};
    o.range = 30, o.loop = 1, o.entity[0] = car[0], o.entity[1] = car[1];
    const int32_t r = A->sound_play_at(C, kTone, 0, 0, 0, &o, &g_toneOnCar);
    say(r == KEROSENE_OK ? "a tone on the car. It moves along" : "no tone: " + whyNot(r, "sound"));
}
void KEROSENE_CALL tonesStop(void*) {
    if (limitsBusy()) return;
    A->sound_stop(C, g_toneHere), A->sound_stop(C, g_toneOnCar), say("the tones are off");
}

void KEROSENE_CALL stationAdd(void*) {
    if (worldBlocked()) return;
    if (toneFile().empty()) return say("the tone's file couldn't be written");
    const char* folder = "radio";  // your own songs, if there are any
    int32_t r = A->radio_station_add(C, "wheel", "API Test Wheel FM", folder, 0, &g_station);
    if (r == KEROSENE_NOT_FOUND) folder = ".", r = A->radio_station_add(C, "wheel", "API Test Wheel FM", folder, 0, &g_station);
    say(r != KEROSENE_OK ? "no station: " + whyNot(r, "radio_station") : std::string("API Test Wheel FM is there, with ") + (folder[0] == '.' ? "a tone" : "your songs") + ". Pick it on the radio wheel");
}
void KEROSENE_CALL stationTune(void*) {
    if (worldBlocked()) return;
    const int32_t r = g_station ? A->radio_station_tune(C, g_station) : KEROSENE_BAD_HANDLE;
    say(r == KEROSENE_OK ? "the car's radio is on it" : !g_station ? "first press Add a Radio Station" : "not tuned: get in a car with a radio");
}
void KEROSENE_CALL stationBack(void*) {
    if (!worldBlocked()) A->radio_station_tune(C, 0), say("the car has its own station back");
}
void KEROSENE_CALL stationRemove(void*) {
    if (limitsBusy()) return;
    say(A->radio_station_remove(C, g_station) == KEROSENE_OK ? "the station is gone" : "there was no station"), g_station = 0;
}

void KEROSENE_CALL ownCar(void* on) {
    if (worldBlocked()) return;
    std::array<uint64_t, 2> car = {};
    if (!theCar(&car)) return;
    const int32_t r = A->entity_owner_set(C, car.data(), on != nullptr);
    g_liveOwner.at = -1;
    if (r == KEROSENE_OK) g_marked.erase(std::remove(g_marked.begin(), g_marked.end(), car), g_marked.end());
    if (r == KEROSENE_OK && on) g_marked.push_back(car);
    say(r == KEROSENE_OK ? (on ? "that car is marked as API Test's" : "that car's mark is off") : r == KEROSENE_ERROR ? "that car is another mod's: it stays so" : whyNot(r, "entity_owner"));
}
void pictureTo(const char* name, float add, float times) {
    if (worldBlocked()) return;
    float v = 0;
    int32_t r = A->picture_value_get(C, name, &v);
    if (r == KEROSENE_OK) r = A->picture_value_set(C, name, v * times + add);
    g_livePicture.at = -1;
    if (r != KEROSENE_OK) say(std::string(name) + ": " + whyNot(r, "picture_value"));
}
void KEROSENE_CALL pictureLook(void*, int32_t i) { g_lookPick = i; }
void KEROSENE_CALL pictureLookOn(void*) {
    if (worldBlocked()) return;
    const int32_t r = A->picture_preset_set(C, kPresets[g_lookPick & 3], 1, 2);
    g_livePicture.at = -1;
    say(r == KEROSENE_OK ? std::string(kPresets[g_lookPick & 3]) + ": fades in over 2 seconds" : r == KEROSENE_NOT_FOUND ? "this game hasn't got that one" : "not now: " + whyNot(r, "picture_preset"));
}
void pictureClear() { A->picture_value_clear(C, nullptr), A->picture_preset_clear(C), g_livePicture.at = -1; }
void KEROSENE_CALL pictureBack(void*) {
    if (!worldBlocked()) pictureClear(), say("the picture is the game's own again");
}

// Has this page something on? Only what no other page makes: the other counts can be the Undo Test's.
bool worldPageHasOn() { return hasNewCalls() && !undoTestOn() && (U->count(C, UNDOTEST_SOUND) || U->count(C, UNDOTEST_STATION) || U->count(C, UNDOTEST_OWNED) || U->count(C, UNDOTEST_PICTURE_VALUE) || U->count(C, UNDOTEST_PRESET)); }
void KEROSENE_CALL worldAway(void*) {
    if (worldBlocked()) return;
    A->sound_stop(C, g_toneHere), A->sound_stop(C, g_toneOnCar);
    A->radio_station_tune(C, 0), A->radio_station_remove(C, g_station);
    for (const auto& car : g_marked) A->entity_owner_set(C, car.data(), 0);
    pictureClear(), worldPageForget();
    say(worldPageHasOn() ? "not all of it: see ViceHook.log" : "all of it is gone");
}
std::string readTones() {
    const int here = A->sound_is_playing(C, g_toneHere), car = A->sound_is_playing(C, g_toneOnCar);
    return here && car ? "one here, one on the car" : here ? "one here" : car ? "one on the car" : "none";
}
std::string readRadio() {
    const KeroStation now = A->radio_station_now(C);
    return !now ? std::string("no car with a radio") : now == g_station ? std::string("API Test Wheel FM") : F("another one (%08X)", now);
}
int loadedNow(int32_t kind) { uint32_t n = 0; return A->world_list(C, kind, nullptr, nullptr, 0, &n) == KEROSENE_OK ? int(n) : -1; }
std::string readWorld() {
    return F("%d people, %d vehicles, %d objects, %d pickups", loadedNow(KEROSENE_ENTITY_PED), loadedNow(KEROSENE_ENTITY_VEHICLE), loadedNow(KEROSENE_ENTITY_OBJECT), loadedNow(KEROSENE_ENTITY_PICKUP));
}
std::string readOwner() {
    std::array<uint64_t, 2> car = {};
    int32_t inside = 0;
    char who[65] = "";
    if (U->car(C, car.data(), &inside) != KEROSENE_OK) return "no car nearby";
    const int32_t r = A->entity_owner_get(C, car.data(), who, sizeof who);
    return r == KEROSENE_OK ? std::string(who) : r == KEROSENE_NOT_FOUND ? std::string("nobody") : whyNot(r, "entity_owner");
}
std::string readBudget() {
    int left[3] = {};
    for (int32_t kind = 0; kind < 3; ++kind) {
        KeroSpawnBudgetV1 b = {sizeof b};
        left[kind] = A->spawn_budget(C, kind, &b) == KEROSENE_OK ? b.left : -1;
    }
    return F("%d vehicles, %d peds, %d objects", left[KEROSENE_ENTITY_VEHICLE], left[KEROSENE_ENTITY_PED], left[KEROSENE_ENTITY_OBJECT]);
}
std::string readPicture() {
    static const char* const states[] = {"no look", "a look is coming", "a look is on", "another addon's look is on"};
    float exposure = 0, sun = 0;
    if (A->picture_value_get(C, KEROSENE_PICTURE_EXPOSURE, &exposure) != KEROSENE_OK || A->picture_value_get(C, KEROSENE_PICTURE_SUNLIGHT, &sun) != KEROSENE_OK) return "can't be read";
    return F("exposure %.2f, sunlight %.2f, %s", exposure, sun, states[A->picture_preset_state(C) & 3]);
}

// ---- the Game Messages page --------------------------------------------------------------------------------------------
// Show Them All: ten messages, one after the other, and a question. The tick shows them, and waits while the menu is open.
struct ShowStep { int32_t kind; const char *name, *text; float seconds; int places; };  // seconds: how long, or how long to wait for an answer
const ShowStep kShow[] = {
    {KEROSENE_GAME_ALERT, "pop-up", "1 of 10: a pop-up with two buttons.\nNext come nine more messages, a few seconds each.", 60, 1},
    {KEROSENE_GAME_OBJECTIVE, "objective", "2 of 10: an objective", 4, 1},
    {KEROSENE_GAME_HINT, "hint with a title", "3 of 10: a hint with a title", 4, 1},
    {KEROSENE_GAME_HINT, "hint", "4 of 10: a hint without a title", 4, 1},
    {KEROSENE_GAME_SUBTITLE, "subtitle", "5 of 10: a subtitle", 4, 1},
    {KEROSENE_GAME_NOTICE, "tip", "6 of 10: a notice (tip)", 4, 1},
    {KEROSENE_GAME_NOTICE, "toast", "7 of 10: a notice (toast)", 4, 1},
    {KEROSENE_GAME_NOTICE, "three notices", "8 of 10: three notices, maybe one after the other:", 16, 3},
    {KEROSENE_GAME_PROMPT, "prompt", "9 of 10: press this button", 20, 1},
    {KEROSENE_GAME_PROMPT, "four prompts", "10 of 10: press any,", 20, 4},
    {KEROSENE_GAME_ALERT, "question", "Did you see all of them?\nIt's fine if the three notices came one after the other.", 60, 1}};
constexpr int kShowCount = 10, kQuestion = 11, kToast = 7, kThree = 8, kPrompt = 9, kFour = 10;
const char* const kButtons[] = {"nothing", "A", "B", "X", "Y"};
struct Shown { bool taken = false; int32_t confirmed = 0; int places = 0; std::string why; };  // confirmed: KeroGameInfoV1's in_game. places: bits
struct ShowRun {
    int at = 0;  // which one, 0: not running
    bool up = false, menu = true, asks = true;  // up: it's shown. menu: was open the last time. asks: pop-ups work
    double clock = 0;  // since it was shown, or since the one before went
    double sure = 0;   // its clock when it was confirmed
    Shown shown[kShowCount];
    int pressed[2] = {};  // on 9 and 10
    int seen = 0, again = 0;  // the question's answer, and how often it was asked again
} g_show;
// What Result and Left say. The row has room for about 28 letters, so it shows the first sentence; its description, the log and
// results.txt have all of it.
std::string g_showText = "not run yet";
std::string firstWords(const std::string& s) { return s.substr(0, s.find(". ")); }
const char* const kTooFast = "too fast. Press it again in 3 seconds";

const char* const kUpTexts[] = {"API Test: an objective", "API Test: a hint", "API Test: a subtitle", "API Test: a notice", "API Test: a prompt"};
constexpr int kUpCount = int(sizeof kUpTexts / sizeof *kUpTexts);
int g_put = 0;  // what Put Them All Up put there and nobody took down: 1 << its number in kMessages
std::string g_putRefused, g_putWhy, g_leftNote = "nothing put up yet", g_leftText;
double g_leftAt = -1;  // when Left was read last (g_now), below 0: read it now

bool messagesPageHasOn() { return hasMessages() && (g_show.at || messagesUp()); }
bool otherChangesOn() {
    int n = 0;
    for (int k = 0; k < UNDOTEST_KINDS; ++k) n += U->count(C, k);
    return n > messagesUp();
}
std::string messagesWait() {  // why this page can't start now, "" when it can
    if (g_stage != IDLE && g_stage != DONE) return "tests running. Wait until the automatic tests are done";
    if (undoTestOn()) return "Undo Test is on. Press Undo It Myself there first";
    if (carsPageHasOn()) return "Cars page is on. On Cars and Markers, first press Put the Car Back and Remove the Markers";
    if (worldPageHasOn()) return "Sound page is on. On Sound, World and Picture, first press Take It All Away";
    if (valuesPageHasOn()) return "Values page is on. On Live Game Values, first press Put It All Back";
    if (weaponsPageHasOn()) return "Weapons page is on. On Weapons, first press Put It All Back";
    if (otherChangesOn()) return "Limits Test is on. Press Give It All Back there first";
    return "";
}
void addName(std::string* to, const std::string& s) { *to += (to->empty() ? "" : ", ") + s; }

int32_t showNumber(int n) {  // the first answer that isn't KEROSENE_OK
    const ShowStep& s = kShow[n - 1];
    int32_t first = KEROSENE_OK;
    for (int p = 1; p <= s.places; ++p) {
        static const float three[] = {4, 6, 16};  // they may wait for each other: each has time left when its turn comes
        KeroGameOptionsV1 o = messageOptions(s.kind == KEROSENE_GAME_ALERT ? 0.f : n == kThree ? three[p - 1] : 30.f);  // taken down here, after S.SECONDS
        std::string text = s.text;
        if (s.places > 1) o.place = p, text += s.kind == KEROSENE_GAME_PROMPT ? F(" this is %s", kButtons[p]) : F(" %d of %d", p, s.places);
        if (n == 1 || n == 3 || n == kQuestion) o.title = "API Test";
        if (n == 1) o.buttons = "Start\nStop";
        if (n == kQuestion) o.buttons = "Ask again\nI saw all of them\nNot the toast\nSome were missing";  // the game may press the first one by itself
        if (n == kToast) o.look = KEROSENE_GAME_LOOK_TOAST;
        const int32_t r = showMessage(s.kind, text.c_str(), &o);
        if (first == KEROSENE_OK) first = r;
    }
    return first;
}
int32_t confirmedNow(int n) {  // each of its places was in the game, now or before
    const ShowStep& s = kShow[n - 1];
    Shown& w = g_show.shown[n - 1];
    for (int p = 1; p <= s.places; ++p) {
        const int32_t is = messageInfo(s.kind, s.places > 1 ? p : 0).in_game;
        if (is < 0) return is;
        if (is) w.places |= 1 << p;
    }
    return w.places == (2 << s.places) - 2;
}
std::string showVerdict() {
    const ShowRun& s = g_show;
    int taken = 0, asked = 0, confirmed = 0, no = 0;  // no: refused, the toast aside: the game is known to refuse that at times
    std::string refused, missing, name;
    for (int i = 0; i < kShowCount; ++i) {
        const Shown& w = s.shown[i];
        if (!w.taken) {
            addName(&refused, kShow[i].name);
            if (i + 1 != kToast) ++no, name = kShow[i].name;
            continue;
        }
        ++taken;
        if (w.confirmed < 0) continue;  // a subtitle
        ++asked, confirmed += w.confirmed == 1;
        if (w.confirmed != 1) addName(&missing, kShow[i].name);
    }
    if (!s.asks && s.shown[0].taken) ++no, name = kShow[kQuestion - 1].name, addName(&refused, name);
    static const char* const seen[] = {"no answer", "all of them", "not the toast", "some were missing"};
    // "not confirmed" is only told: what the game says of its messages isn't sure, the player's eyes are
    const std::string result = no == 1 ? "NO: " + name + " refused" : no ? F("NO: %d were refused", no) : s.seen == 3 ? "NO: some were missing"
        : !s.pressed[0] || !s.pressed[1] ? "not finished: no button press" : !s.seen ? "not finished: no answer"
        : s.seen == 2 || !s.shown[kToast - 1].taken ? "good, no toast" : "good";
    return result + F(". Taken %d of %d", taken, kShowCount) + (refused.empty() ? "" : ", refused: " + refused) + F(", confirmed %d of %d", confirmed, asked) +
           (missing.empty() ? "" : ", not confirmed: " + missing) + F(", pressed %s then %s", kButtons[s.pressed[0]], kButtons[s.pressed[1]]) +
           ", seen: " + (s.asks ? seen[s.seen] : "it couldn't ask");
}
std::string showLine() {
    if (!g_show.at) return g_showText;
    return F("running %d of %d: close menu. It goes on when the menu is closed", std::min<int>(g_show.at, kShowCount), kShowCount) + (g_show.asks ? "" : ". The pop-up was refused");
}
void showEnd(const std::string& result) {
    A->game_hide(C, KEROSENE_GAME_ALL, 0);
    g_show.at = 0, g_show.up = false;
    g_showText = result, g_leftNote = "none: good", g_leftAt = -1;
    if (messagesUp()) g_showText = "NO: something is still up. See Left. It was: " + result;
    A->log(C, KEROSENE_LOG_INFO, ("Show Them All: " + g_showText).c_str());
    say(g_showText);
}
void showNext() {
    ShowRun& s = g_show;
    A->game_hide(C, kShow[s.at - 1].kind, 0);
    s.up = false, s.clock = 0;
    if (++s.at == kQuestion && !s.asks) showEnd(showVerdict());
}
void stepShow(double dt) {
    ShowRun& s = g_show;
    if (!s.at) return;
    if (menuOpen()) { s.menu = true; return; }
    const ShowStep& step = kShow[s.at - 1];
    if (s.menu) {
        s.menu = false;
        if (!s.up) s.clock = 0;
        else if (step.kind != KEROSENE_GAME_ALERT && !messageInfo(step.kind).up) s.up = false, s.clock = 0;  // its time was over meanwhile: once more
    }
    s.clock += dt;
    if (!s.up) {
        if (s.clock < (s.at == kQuestion ? 1 : 0.5) || saved(step.kind) < step.places) return;  // a moment between two, so the last press doesn't count for the next
        const int32_t r = showNumber(s.at);
        if (s.at == kQuestion) {
            if (r != KEROSENE_OK) return s.asks = false, showEnd(showVerdict());
        } else {
            Shown& w = s.shown[s.at - 1];
            w.taken = r == KEROSENE_OK;
            if (!w.taken) return w.why = whyNot(r, kMessages[step.kind - 1].feature), showNext();
        }
        s.up = true, s.clock = 0;
        return;
    }
    Shown* w = s.at <= kShowCount ? &s.shown[s.at - 1] : nullptr;
    if (w && !w->confirmed && s.clock >= 0.5) w->confirmed = confirmedNow(s.at), s.sure = s.clock;
    const bool late = s.clock >= step.seconds || (s.at == kThree && w->confirmed == 1 && s.clock >= s.sure + 4);
    if (step.kind != KEROSENE_GAME_ALERT && step.kind != KEROSENE_GAME_PROMPT) {
        if (late) showNext();
        return;
    }
    const int32_t p = A->game_poll(C, step.kind, 0);
    if (w && p > 0) w->confirmed = 1;  // answered: it was there
    if (s.at == kQuestion) {
        if (p > 0 && (p == 1 || s.clock < 0.3) && s.again++ < 5) return s.up = false, void(s.clock = 0);  // Ask Again, or faster than anybody reads
        if (p > 1) s.seen = p - 1;
        if (p || late) showEnd(showVerdict());
    } else if (step.kind == KEROSENE_GAME_PROMPT) {
        if (p > 0) s.pressed[s.at - kPrompt] = p;
        if (p || late) showNext();
    } else if (p == 1) showNext();
    else if (p || late) showEnd(p > 0 ? "not finished: Stop pressed" : p < 0 ? "not finished: pop-up closed. It went away without an answer" : "not finished: no Start. Nobody pressed it for 60 seconds");
}
// Something else took this page's messages down, or is about to.
void messagesStopped(const char* by) {
    if (g_show.at) g_showText = F("not finished: stopped at %d. It was stopped by %s", std::min<int>(g_show.at, kShowCount), by);
    if (g_put) g_leftNote = "none: good";
    g_show.at = 0, g_show.up = false, g_put = 0, g_leftAt = -1;
}
void KEROSENE_CALL messagesShow(void*) {
    std::string why = messagesWait();
    int no = 0;
    char reason[256] = "";
    for (const MessageKind& k : kMessages) no += A->has_feature(C, k.feature, reason, sizeof reason) == KEROSENE_FEATURE_NO;
    if (why.empty() && no == kMessageCount) why = std::string("none works here. ") + reason;
    if (!why.empty()) return g_showText = "not started: " + why, say(g_showText);
    messagesStopped("a new start");
    A->game_hide(C, KEROSENE_GAME_ALL, 0);
    g_show = ShowRun{};
    const int32_t r = showNumber(1);  // a row's pop-up closes the menu
    if (r == KEROSENE_LIMIT) return g_showText = std::string("not started: ") + kTooFast, say(g_showText);
    g_show.at = 1;
    g_show.up = g_show.asks = g_show.shown[0].taken = r == KEROSENE_OK;
    if (g_show.up) return;
    g_show.shown[0].why = whyNot(r, "game_alert");
    showNext();
    say("the pop-up was refused (" + g_show.shown[0].why + "). Close the menu to see the other nine");
}
void KEROSENE_CALL messagesPut(void*) {
    const std::string why = messagesWait();
    g_leftAt = -1;
    if (!why.empty()) return g_leftNote = "not started: " + why, say(g_leftNote);
    if (g_show.at) messagesStopped("Put Them All Up"), A->game_hide(C, KEROSENE_GAME_ALL, 0);
    bool tooFast = false;
    for (int i = 0; i < kUpCount; ++i) tooFast |= saved(kMessages[i].kind) < 1;
    if (messagesUp() < kUpCount && tooFast) return g_leftNote = std::string("not started: ") + kTooFast, say(g_leftNote);
    static const float longest[kUpCount] = {3600, 15, 30, 60, 3600};  // a notice may wait for the hint to go
    int up = 0;
    g_put = 0, g_putRefused.clear(), g_putWhy.clear();
    for (int i = 0; i < kUpCount; ++i) {
        const MessageKind& k = kMessages[i];
        const std::string line = messageInfo(k.kind).line;  // before ours is on it
        KeroGameOptionsV1 o = messageOptions(longest[i]);
        if (k.kind == KEROSENE_GAME_HINT) o.title = "API Test";
        if (k.kind == KEROSENE_GAME_NOTICE) o.place = 1;  // pressed again: the same one
        const int32_t r = showMessage(k.kind, kUpTexts[i], &o);
        if (r == KEROSENE_OK) { ++up, g_put |= 1 << i; continue; }
        const bool own = r == KEROSENE_ERROR && !line.empty();
        addName(&g_putRefused, k.name);
        addName(&g_putWhy, std::string(k.name) + ": " + (own ? "the game shows \"" + line + "\"" : whyNot(r, k.feature)));
    }
    if (!up) return g_leftNote = "not started: all refused. " + g_putWhy, say(g_leftNote);
    say(F("%d of %d up", up, kUpCount) + (g_putRefused.empty() ? "" : ", refused: " + g_putRefused) + ". Close the menu to look, then press Take Them Down");
}
std::string stillThere() {
    std::string names;
    for (const MessageKind& k : kMessages) {
        const KeroGameInfoV1 i = messageInfo(k.kind);
        // Our words on the objective line, though Kerosene has none of ours: left behind, by a reload too
        if (i.up || U->count(C, k.undo) > 0 || (k.kind == KEROSENE_GAME_OBJECTIVE && !strcmp(i.line, kUpTexts[0]))) addName(&names, k.name);
    }
    return names;
}
std::string readLeft() {
    if (g_stage != IDLE && g_stage != DONE) return "tests running. Wait until the automatic tests are done";
    if (g_show.at) return "Show Them All is running";
    if (!g_put) { const std::string there = stillThere(); return there.empty() ? g_leftNote : "NO: still up: " + there; }
    int up = 0;
    std::string over;
    for (int i = 0; i < kUpCount; ++i) {
        if (!(g_put >> i & 1)) continue;
        if (messageInfo(kMessages[i].kind).up) ++up;
        else addName(&over, kMessages[i].name);
    }
    return F("%d up", up) + (g_putRefused.empty() ? "" : ", refused: " + g_putRefused) + (over.empty() ? "" : ". Time is over: " + over) + (g_putWhy.empty() ? "" : ". Refused " + g_putWhy);
}
const std::string& leftLine() {  // drawn every frame, read 4 times a second
    if (g_leftAt < 0 || g_now >= g_leftAt + 0.25) g_leftText = readLeft(), g_leftAt = g_now;
    return g_leftText;
}
// All of it, in the row's description
KeroItem g_showRow = 0, g_leftRow = 0;
std::string g_rowText[2];  // what they say now
const char* const kShowHelp = "This is what Show Them All found.";
const char* const kLeftHelp = "This is how many are up: after Take Them Down it must say \"none: good\", and the screen must be clean.";
void describeRows() {
    if (!hasMessages() || !menuOpen()) return;
    const std::string now[] = {showLine() + ". " + kShowHelp, leftLine() + ". " + kLeftHelp};
    for (int i = 0; i < 2; ++i) if (now[i] != g_rowText[i]) A->item_set_description(C, i ? g_leftRow : g_showRow, now[i].c_str()), g_rowText[i] = now[i];
}
void KEROSENE_CALL messagesDown(void*) {
    if (limitsBusy()) return;
    const bool had = messagesPageHasOn();
    messagesStopped("Take Them Down");
    if (otherChangesOn()) A->game_hide(C, KEROSENE_GAME_ALL, 0);  // another page's changes stay
    else U->clear(C);  // the same as when the addon stops
    g_leftNote = "none: good";
    const std::string there = stillThere();
    say(!there.empty() ? "NOT all taken down, still there: " + there : had ? "all taken down. None may be left on the screen" : "nothing from this page was up");
}
void messagesPageStart() {
    messagesStopped("a restart of API Test");
    for (auto& k : g_saved) k = {8, g_now};
    for (std::string& t : g_rowText) t.clear();
}
void writeMessagesResults(FILE* f) {
    if (!hasMessages()) return;
    fprintf(f, "\r\n== By hand (Game Messages page)\r\n  Show Them All: %s\r\n", oneLine(showLine()).c_str());
    for (int i = 0; i < kShowCount; ++i) {
        const Shown& w = g_show.shown[i];
        if (w.taken || !w.why.empty())
            fprintf(f, "    %d %s: %s\r\n", i + 1, kShow[i].name, w.taken ? w.confirmed == 1 ? "taken, confirmed" : w.confirmed < 0 ? "taken, the game can't be asked" : "taken, NOT confirmed" : oneLine("refused: " + w.why).c_str());
    }
    fprintf(f, "  Left: %s\r\n", oneLine(readLeft()).c_str());
    if (!g_putWhy.empty()) fprintf(f, "  Put Them All Up was refused %s\r\n", oneLine(g_putWhy).c_str());
}

void writeUndoResults(FILE* f) {
    fprintf(f, "\r\n== By hand (Undo Test page): is the game back?\r\n%s\r\n", oneLine(g_compareText).c_str());
    for (const std::string& l : g_compareLines) fprintf(f, "  %s\r\n", oneLine(l).c_str());
    fprintf(f, "Couldn't change: %s\r\n", oneLine(g_undoMissing).c_str());
}

// Why Change One of Everything didn't start. The page says it too: a message is gone in a moment. An answer that's still
// coming stays.
void undoNotStarted(const std::string& why) {
    A->notify(C, ("API Test: " + why).c_str());
    if (!g_before.on) g_compareText = "not started: " + why;
}
void KEROSENE_CALL undoChange(void*) {
    if (g_stage != IDLE && g_stage != DONE) { A->notify(C, "API Test: wait until the automatic tests are done"); return; }
    if (carsPageHasOn()) return undoNotStarted("on Cars and Markers, first press Put the Car Back and Remove the Markers");  // or its Put the Car Back takes ours too
    if (messagesPageHasOn()) return undoNotStarted("first press Take Them Down on Game Messages");
    if (worldPageHasOn()) return undoNotStarted("on Sound, World and Picture, first press Take It All Away");
    if (!undoTestOn() || !g_before.on) {  // pressed again with it on: what was there before stays what it was
        if (!partnerHasOn().empty()) return undoNotStarted("press Stop the Partner's Changes first");
        UndoBefore b;
        const std::string why = readBefore(&b);
        if (!why.empty()) return undoNotStarted(why);
        g_before = b;
        g_before.on = true;
    }
    g_compareAt = 0, g_compareText = "not done yet: your changes are on";
    g_undoOn = true;
    g_undoMissing = changeOneOfEverything(g_before.p);
    A->notify(C, g_undoMissing.empty() ? "API Test: one of everything is changed" : "API Test: changed, but not all of it: see Couldn't Change");
    if (g_undoMissing.empty()) g_undoMissing = "nothing: all of it worked";
}
void KEROSENE_CALL undoPartner(void*) {
    if (g_stage != IDLE && g_stage != DONE) { A->notify(C, "API Test: wait until the automatic tests are done"); return; }
    if (!undoTestOn() || !g_before.on) {
        A->notify(C, partnerHasOn().empty() ? "API Test: press Change One of Everything first" : "API Test: the partner's changes are on already: press Stop the Partner's Changes");
        return;
    }
    std::string missing;
    if (!askPartner(placeJson("on", g_before.p), nullptr, &missing)) { A->notify(C, "API Test: API Test Partner isn't running (or is an older one)"); return; }
    A->notify(C, missing.empty() ? "API Test: the partner changed the same things" : ("API Test: the partner couldn't change " + missing).c_str());
}
void KEROSENE_CALL undoPartnerStop(void*) {
    std::string on;
    if (askPartner("{}", &on) && on.empty()) { A->notify(C, "API Test: the partner has nothing on. Press Partner Changes the Same Things first"); return; }
    A->notify(C, askPartner("{\"do\":\"off\"}", nullptr) ? "API Test: the partner's changes are undone" : "API Test: API Test Partner isn't running (or is an older one)");
}
void KEROSENE_CALL undoMine(void*) {
    if (g_stage != IDLE && g_stage != DONE) { A->notify(C, "API Test: wait until the automatic tests are done"); return; }
    const bool had = !undoReport().empty();
    U->clear(C);
    carsPageForget(), worldPageForget(), messagesStopped("Undo It Myself");
    startCompare("Undo It Myself");
    if (!partnerHasOn().empty())  // its small head and its tone are in the game: that isn't a failed undo
        A->notify(C, had ? "API Test: yours are undone. The partner's are still on: press Stop the Partner's Changes" : "API Test: only the partner's changes are on: press Stop the Partner's Changes");
}
void KEROSENE_CALL undoCrash(void*) {
    if (undoReport().empty()) { A->notify(C, "API Test: press Change One of Everything first"); return; }
    A->notify(C, "API Test: crashing. Switch it on again in Settings > Advanced > Addon Settings");
    g_crash = true;
}

// ---- undo, the checks that need no eyes --------------------------------------------------------------------------------
UndoBefore g_auto;
bool g_autoExposure = false, g_autoPreset = false, g_autoTune = false;  // set, and to be seen in the game a few frames on

bool undoIsReady(int32_t kind, const char* what) {
    char why[160] = "";
    if (U->ready(C, kind, why, sizeof why)) return true;
    skip(what, *why ? why : "this ViceHook can't");
    return false;
}
bool massIs(double want) {
    double v = 0;
    return carRead(g_auto.p.car, KEROSENE_HANDLING_MASS, &v) && fabs(v - want) <= want * 0.01;
}
void testUndoArguments() {
    const float at[3] = {0, 0, 0};
    const uint64_t none[2] = {0, 0};
    KeroMarker m = 0;
    int32_t id = 0;
    double v = 0;
    char b[8];
    ok(A->marker_add(C, 0, 0, 0, KEROSENE_MARKER_KIND_PIN, nullptr) == KEROSENE_BAD_ARG && A->marker_add(C, NAN, 0, 0, KEROSENE_MARKER_KIND_PIN, &m) == KEROSENE_BAD_ARG,
       "a marker with nowhere to put its handle, or a place that isn't one: refused");
    ok(A->marker_add_entity(C, nullptr, KEROSENE_MARKER_KIND_PIN, &m) == KEROSENE_BAD_ARG && A->marker_add_entity(C, none, KEROSENE_MARKER_KIND_PIN, &m) == KEROSENE_BAD_ARG, "a marker on nothing: refused");
    ok(U->sound(C, nullptr, at, 10, 1, 0, &id) == KEROSENE_BAD_ARG && U->sound(C, "", at, 10, 1, 0, &id) == KEROSENE_BAD_ARG &&
       U->sound(C, "x.wav", at, 0, 1, 0, &id) == KEROSENE_BAD_ARG && U->sound(C, "x.wav", at, 10, 2, 0, &id) == KEROSENE_BAD_ARG,
       "a sound with no file, no range or too loud: refused");
    ok(A->marker_remove(C, 0x7FFFFFF) == KEROSENE_BAD_HANDLE && U->remove(C, UNDOTEST_SOUND, 0x7FFFFFF) == KEROSENE_BAD_HANDLE,
       "removing a marker or sound that isn't ours: KEROSENE_BAD_HANDLE");
    ok(U->remove(C, UNDOTEST_HANDLING, 1) == KEROSENE_BAD_ARG && U->remove(C, UNDOTEST_MARKER, 1) == KEROSENE_BAD_ARG, "removing a value as if it were a thing, or a marker (it has its own call): refused");
    const UndoTestValue one = undoValue(1);
    UndoTestValue nan = undoValue(NAN);
    const UndoTestKey exposure = exposureKey(), noKind = undoKey(99), marker = undoKey(UNDOTEST_MARKER), car = undoKey(UNDOTEST_HANDLING, kMass, g_auto.p.car),
                      noBone = undoKey(UNDOTEST_BONE_TURN, 0, g_auto.p.ped), noValue = undoKey(UNDOTEST_PICTURE_VALUE), preset = undoKey(UNDOTEST_PRESET),
                      siren = undoKey(UNDOTEST_SIREN, 0, g_auto.p.car), tune = undoKey(UNDOTEST_TUNE), bone = undoKey(UNDOTEST_BONE_TURN, boneTag("SKEL_HEAD"), g_auto.p.ped);
    ok(U->set(C, nullptr, &one) == KEROSENE_BAD_ARG && U->set(C, &exposure, nullptr) == KEROSENE_BAD_ARG, "set with NULL: refused");
    int refused = 0;
    for (const UndoTestKey* k : {&noKind, &marker, &car, &siren, &noBone, &noValue}) refused += U->set(C, k, &one) == KEROSENE_BAD_ARG;
    ok(refused == 6, "set of no such kind, of what has its own call (a marker, handling, siren traffic), bone 0 or picture value 0: refused", F("%d of 6", refused));
    ok(U->unset(C, &car) == KEROSENE_BAD_ARG && U->read(C, &car, &v) == KEROSENE_BAD_ARG && U->unset(C, &siren) == KEROSENE_BAD_ARG && U->read(C, &siren, &v) == KEROSENE_BAD_ARG,
       "unset and read of those: refused too");
    ok(U->set(C, &exposure, &nan) == KEROSENE_BAD_ARG, "a value that isn't a number: refused");
    ok(U->set(C, &preset, &one) == KEROSENE_BAD_ARG && U->set(C, &tune, &one) == KEROSENE_BAD_ARG, "a preset or a station with no name: refused");
    ok(U->unset(C, &exposure) == KEROSENE_BAD_HANDLE && U->unset(C, nullptr) == KEROSENE_BAD_ARG, "unset of what we never set: KEROSENE_BAD_HANDLE");
    ok(U->on_top(C, &exposure) == 0 && U->on_top(C, nullptr) == 0, "and it isn't ours in the game");
    ok(U->read(C, &exposure, nullptr) == KEROSENE_BAD_ARG && U->read(C, &bone, &v) == KEROSENE_BAD_ARG, "read into NULL, or of a bone: refused");
    ok(U->count(C, -1) == -1 && U->count(C, UNDOTEST_KINDS) == -1, "count of a kind there isn't: -1");
    ok(U->report(C, nullptr, 8) == KEROSENE_BAD_ARG && U->report(C, b, 0) == KEROSENE_BAD_ARG, "report with no room: refused");
    std::string r;
    callFor("kerosene.services", nullptr, &r);
    ok(r.find("undotest") == std::string::npos, "the private table is listed nowhere");
}
void testUndoThings() {
    if (undoIsReady(UNDOTEST_MARKER, "markers")) {
        const float* at = g_auto.p.at;
        KeroMarker m = 0;
        ok(A->marker_add(C, at[0], at[1], at[2], KEROSENE_MARKER_KIND_PIN, &m) == KEROSENE_OK && m && U->count(C, UNDOTEST_MARKER) == 1, "a marker: made and counted", F("handle %u", m));
        ok(undoReport().find("marker") != std::string::npos, "and the report names it", undoReport());
        ok(U->remove(C, UNDOTEST_SOUND, int32_t(m)) == KEROSENE_BAD_HANDLE, "it can't be removed as a sound");
        ok(A->marker_remove(C, m) == KEROSENE_OK && U->count(C, UNDOTEST_MARKER) == 0, "removed");
        ok(A->marker_remove(C, m) == KEROSENE_BAD_HANDLE, "removed twice: the second refused");
    }
    if (undoIsReady(UNDOTEST_SOUND, "sounds")) {
        const std::string tone = toneFile();
        int32_t id = 0;
        if (ok(!tone.empty(), "the tone's file is written", tone)) {
            ok(U->sound(C, tone.c_str(), g_auto.p.at, 5, 0.01f, 1, &id) == KEROSENE_OK && U->count(C, UNDOTEST_SOUND) == 1 &&
               U->sound_playing(C, id) == 1, "a sound: playing and counted", F("id %d", id));
            ok(U->remove(C, UNDOTEST_SOUND, id) == KEROSENE_OK && U->sound_playing(C, id) != 1 && U->count(C, UNDOTEST_SOUND) == 0, "removed: it stopped");
        }
    }
    if (undoIsReady(UNDOTEST_BONE_TURN, "bones")) {
        const UndoTestKey arm = undoKey(UNDOTEST_BONE_TURN, boneTag("SKEL_L_FOREARM"), g_auto.p.ped), none = undoKey(UNDOTEST_BONE_TURN, 0x1234, g_auto.p.ped);
        const UndoTestValue v = undoValue(1);
        ok(U->set(C, &arm, &v) == KEROSENE_OK && U->on_top(C, &arm) == 1 && U->count(C, UNDOTEST_BONE_TURN) == 1, "a bone turned: ours, and counted");
        ok(U->set(C, &none, &v) == KEROSENE_ERROR && U->count(C, UNDOTEST_BONE_TURN) == 1, "a bone there isn't: refused, nothing changed");
        ok(U->unset(C, &arm) == KEROSENE_OK && U->on_top(C, &arm) == 0 && U->count(C, UNDOTEST_BONE_TURN) == 0, "and given back");
    }
}
// Too much of each shared limit: a clean KEROSENE_LIMIT, nothing taken from the partner, and all of it given back.
void testLimits() {
    UndoTestShare s;
    ok(U->share(C, UNDOTEST_SHARE_TILES, nullptr) == KEROSENE_BAD_ARG && U->share(C, -1, &s) == KEROSENE_BAD_ARG && U->share(C, UNDOTEST_SHARES, &s) == KEROSENE_BAD_ARG,
       "share with NULL or of nothing: refused");
    const Took before[kLimits] = {g_took[0], g_took[1], g_took[2]};  // the page's own answers stay
    bool all = true;
    for (int i = 0; i < kLimits; ++i) {
        const std::string name = std::string("too many ") + kLimitNames[i];
        askForTooMuch(i);
        all = all && g_took[i].good;
        if (g_took[i].skipped) skip(name, g_took[i].line);
        else ok(g_took[i].good, name + ": KEROSENE_LIMIT, and what it has can still be set", g_took[i].line);
    }
    bool room = true;
    for (int i = 0; i < kLimits; ++i) { const UndoTestShare s2 = shareNow(i); room = room && s2.used < s2.most; }
    if (all && !room) {
        skip("the partner still gets its own", "all addons' places are used up: the shares are set high, or other addons hold many");
    } else if (all) {
        const std::string got = askPartnerShare();
        if (got.empty()) skip("the partner still gets its own", "no partner (or an older one)");
        else ok(got == "0,0,0", "with our shares full the partner still gets a bone, a tile and a label", got);
    }
    int left = 0;
    for (int i = 0; i < kLimits; ++i) giveBack(i), left += shareNow(i).mine, g_took[i] = before[i];
    ok(left == 0 && undoReport().empty(), "all given back", undoReport());
}
void testUndoCar() {
    if (!undoIsReady(UNDOTEST_HANDLING, "the car: the last one wins")) return;
    if (!g_auto.p.car[0] && !g_auto.p.car[1]) { skip("the car: the last one wins", "no car within 40 m"); return; }
    const float own = g_auto.p.had[0];
    if (!ok(own > 0, "the car's weight can be read", F("%.0f kg", own))) return;
    const UndoTestKey k = undoKey(UNDOTEST_HANDLING, kMass, g_auto.p.car);
    auto set = [](float kg) { return A->vehicle_handling_set(C, g_auto.p.car, KEROSENE_HANDLING_MASS, kg); };
    ok(set(own * 1.5f) == KEROSENE_OK && massIs(own * 1.5), "the car's weight set, and it reads back");
    ok(set(own * 2) == KEROSENE_OK && massIs(own * 2) && U->count(C, UNDOTEST_HANDLING) == 1, "set again: the new value, still one entry", F("%d", U->count(C, UNDOTEST_HANDLING)));
    ok(set(0) == KEROSENE_BAD_ARG && massIs(own * 2) && U->on_top(C, &k) == 1, "0 kg is refused, and the value stays");
    UndoPlace p = g_auto.p;
    p.had[0] = own * 3;
    std::string on;
    if (askPartner(placeJson("mass", p), &on)) {
        ok(massIs(own * 3) && U->on_top(C, &k) == 0, "the partner sets it too: the last one wins", on);
        ok(askPartner("{\"do\":\"off\"}", &on) && on.empty() && massIs(own * 2) && U->on_top(C, &k) == 1, "the partner's undone: our value is back");
        ok(askPartner(placeJson("mass", p), nullptr) && A->vehicle_handling_reset(C, p.car, KEROSENE_HANDLING_MASS) == KEROSENE_OK && massIs(own * 3), "ours goes from under the partner's: nothing changes");
        ok(askPartner("{\"do\":\"off\"}", nullptr) && massIs(own), "then the partner's: the car's own is back");
    } else {
        skip("the last one wins", "no partner (or an older one), or it was refused");
        A->vehicle_handling_reset(C, p.car, KEROSENE_HANDLING_MASS);
    }
    ok(massIs(own) && U->count(C, UNDOTEST_HANDLING) == 0, "at the end the car weighs what it did");
}

// ---- cars and map markers (1.4), the checks that need no eyes: all of it is put back in the same frame ------------------
bool worksHere(const char* feature, const char* what) {
    char why[256] = "";
    if (A->has_feature(C, feature, why, sizeof why) != KEROSENE_FEATURE_NO) return true;
    skip(what, why);
    return false;
}
void testHandling() {
    if (!worksHere("vehicle_handling", "a car's handling")) return;
    const uint64_t* car = g_auto.p.car;
    const auto same = [](double a, double b) { return fabs(a - b) <= fabs(b) * 0.01 + 1e-5; };
    struct Had { HandlingRange r; float v, own; };  // now, and before any addon changed it
    const auto both = [car](int32_t field, float* now, float* own) { return A->vehicle_handling_get(C, car, field, now, own) == KEROSENE_OK && std::isfinite(*now) && std::isfinite(*own); };
    std::vector<Had> had;
    std::string values, unread;
    auto read = [&](int32_t field) {
        float v = 0, own = 0;
        if (both(field, &v, &own)) had.push_back({rangeOf(field), v, own}), values += F("%s%g", values.empty() ? "" : ", ", v);
        else unread += F("%s%s (field %d)", unread.empty() ? "" : ", ", rangeOf(field).name, field);
    };
    for (const HandlingRange& r : kRanges) read(r.field);
    double count = 0;
    if (!carRead(car, KEROSENE_HANDLING_GEAR_COUNT, &count) || !(count >= 1)) count = 0, unread += F("%sgears", unread.empty() ? "" : ", ");
    const int gears = int(std::min<double>(count, 16));  // Kerosene knows no more
    for (int n = 0; n < gears; ++n) read(KEROSENE_HANDLING_GEAR(n));
    if (!ok(!had.empty() && had[0].r.field == KEROSENE_HANDLING_MASS, "the car's handling reads as numbers", values)) return;
    if (!unread.empty()) skip("the fields this vehicle hasn't got", unread);  // a trailer has no gears, a boat no wheels
    auto isAsItWas = [&] {
        float v = 0, own = 0;
        for (const Had& h : had) if (!both(h.r.field, &v, &own) || !same(v, h.v) || !same(own, h.own)) return false;
        return U->count(C, UNDOTEST_HANDLING) == 0;
    };
    if (gears) ok(A->vehicle_handling_set(C, car, KEROSENE_HANDLING_GEAR(gears), 1) == KEROSENE_BAD_ARG, "a gear past the last: KEROSENE_BAD_ARG");
    ok(A->vehicle_handling_set(C, car, KEROSENE_HANDLING_GEAR_COUNT, 5) == KEROSENE_BAD_ARG, "the gear count can't be set: KEROSENE_BAD_ARG");
    std::string taken;
    for (const Had& h : had)
        for (float v : {tooLow(h.r), tooHigh(h.r), NAN})
            if (const int32_t r = A->vehicle_handling_set(C, car, h.r.field, v); r != KEROSENE_BAD_ARG) taken += F("%s%s %g: %d", taken.empty() ? "" : ", ", h.r.name, v, r);
    ok(taken.empty() && isAsItWas(), "too low, too high or not a number: KEROSENE_BAD_ARG, and nothing changed", taken);

    std::string wrong;
    for (const Had& h : had) {
        const float want = inRange(h.r.field, h.v * 0.9f);
        const int32_t r = A->vehicle_handling_set(C, car, h.r.field, want);
        float v = 0, own = 0;
        if (r != KEROSENE_OK || !both(h.r.field, &v, &own) || !same(v, want) || !same(own, h.own))
            wrong += F("%s%s set to %g: answer %d, now %g, its own %g and before %g", wrong.empty() ? "" : "; ", h.r.name, want, r, v, own, h.own);
    }
    ok(wrong.empty(), "each field set to nine tenths: it reads back, and the car's own stays what it was", wrong);
    const auto grips = std::find_if(had.begin(), had.end(), [](const Had& h) { return h.r.field == KEROSENE_HANDLING_GRIP; });
    if (grips != had.end()) {
        float grip = 0, own = 0;
        double mass = 0;
        const int before = U->count(C, UNDOTEST_HANDLING);
        const bool reset = A->vehicle_handling_reset(C, car, KEROSENE_HANDLING_GRIP) == KEROSENE_OK;
        ok(reset && U->count(C, UNDOTEST_HANDLING) == before - 1 && both(KEROSENE_HANDLING_GRIP, &grip, &own) && same(grip, grips->v) && same(own, grips->own) && carRead(car, KEROSENE_HANDLING_MASS, &mass) &&
           same(mass, inRange(KEROSENE_HANDLING_MASS, had[0].v * 0.9f)), "the grip reset: it's back, and the weight stays as we set it", F("grip %.2f, %.0f kg", grip, mass));
    }
    const int32_t first = A->vehicle_handling_reset(C, car, KEROSENE_HANDLING_ALL), second = A->vehicle_handling_reset(C, car, KEROSENE_HANDLING_ALL);
    ok(first == KEROSENE_OK && second == KEROSENE_OK && isAsItWas(), "KEROSENE_HANDLING_ALL, twice: OK, and the car is as it was", F("%d, %d", first, second));
}
void testSirenTraffic() {
    if (!worksHere("vehicle_siren_traffic", "siren traffic")) return;
    int32_t r[4];
    int on = 0;
    for (int i = 0; i < 4; ++i) {
        r[i] = A->vehicle_siren_traffic(C, g_auto.p.car, i < 2);
        if (i == 1) on = U->count(C, UNDOTEST_SIREN);
    }
    ok(!r[0] && !r[1] && !r[2] && !r[3] && on == 1 && U->count(C, UNDOTEST_SIREN) == 0, "siren traffic on, on again, off, off again: OK each time", F("%d, %d, %d, %d", r[0], r[1], r[2], r[3]));
}
void testPlate() {
    if (!worksHere("vehicle_plate", "a plate")) return;
    const uint64_t* car = g_auto.p.car;
    char plate[16] = "zz", now[16] = "", tight[9] = "zzzzzzzz";
    const int32_t r = A->vehicle_plate_get(C, car, plate, sizeof plate);
    ok(r == KEROSENE_OK ? *plate && strlen(plate) <= 8 : r == KEROSENE_NOT_FOUND && !*plate, "the car's plate: its text, or KEROSENE_NOT_FOUND and nothing", r == KEROSENE_OK ? plate : F("%d", r));
    ok(A->vehicle_plate_get(C, car, tight, 8) == KEROSENE_LIMIT && !*tight, "8 bytes of room: KEROSENE_LIMIT");
    if (r != KEROSENE_OK) return skip("a plate that's there can't be changed", "this car has no plate text");  // setting it could work
    const int32_t set = A->vehicle_plate_set(C, car, "API TEST");
    A->vehicle_plate_get(C, car, now, sizeof now);
    ok(set == KEROSENE_ERROR && !strcmp(now, plate), "a plate that's there can't be changed: KEROSENE_ERROR", F("%d, \"%s\"", set, now));
}
const uint32_t kIcons[] = {KEROSENE_MARKER_ICON_ATTENTION, KEROSENE_MARKER_ICON_BANK, KEROSENE_MARKER_ICON_BOAT, KEROSENE_MARKER_ICON_CAR, KEROSENE_MARKER_ICON_CASH,
                           KEROSENE_MARKER_ICON_GARAGE, KEROSENE_MARKER_ICON_HOUSE, KEROSENE_MARKER_ICON_LOCK, KEROSENE_MARKER_ICON_PLANE, KEROSENE_MARKER_ICON_TAXI};
void testMarkers(bool car) {
    const UndoTestShare s = shareNow(UNDOTEST_SHARE_MARKERS);
    if (s.share < 5) return skip("markers of each kind", F("Map Markers Per Addon is %d, and this needs 5", s.share));
    if (s.most - s.used < 5) return skip("markers of each kind", "other addons have too many on");
    const float x = g_auto.p.at[0], y = g_auto.p.at[1], z = g_auto.p.at[2];
    std::vector<KeroMarker> made;
    std::string wrong;
    for (uint32_t kind = KEROSENE_MARKER_KIND_PIN; kind <= KEROSENE_MARKER_KIND_ICON; ++kind) {
        KeroMarker m = 0;
        const int32_t r = A->marker_add(C, x, y, z, kind, &m);
        if (r == KEROSENE_OK && m && std::find(made.begin(), made.end(), m) == made.end()) made.push_back(m);
        else wrong += F(" kind %u: %d, handle %u.", kind, r, m);
    }
    if (ok(made.size() == 4 && U->count(C, UNDOTEST_MARKER) == 4, "a marker of each kind", wrong)) {
        const KeroMarker icon = made[3];
        KeroMarker none = 5;
        bool good = true;
        for (KeroMarker m : made) good = good && A->marker_move(C, m, x + 10, y, z) == KEROSENE_OK;
        ok(good, "each moved");
        ok(A->marker_add(C, x, y, z, 4, &none) == KEROSENE_BAD_ARG && !none && A->marker_add(C, x, INFINITY, z, KEROSENE_MARKER_KIND_PIN, &none) == KEROSENE_BAD_ARG &&
           A->marker_move(C, icon, x, y, NAN) == KEROSENE_BAD_ARG, "a kind or a place that isn't one: KEROSENE_BAD_ARG");
        ok(A->marker_look(C, icon, 0, 12, 0) == KEROSENE_BAD_ARG && A->marker_look(C, icon, 0, 0, -1) == KEROSENE_BAD_ARG && A->marker_look(C, icon, 0, 0, 10.1f) == KEROSENE_BAD_ARG &&
           A->marker_look(C, icon, 0, 0, NAN) == KEROSENE_BAD_ARG, "a color or a size that isn't one: KEROSENE_BAD_ARG");
        if (worksHere("marker_look", "a marker's look")) {
            wrong.clear();
            auto look = [&](uint32_t i, uint32_t c, float size) {
                if (const int32_t r = A->marker_look(C, icon, i, c, size); r != KEROSENE_OK) wrong += F(" icon %08X, color %u, size %g: %d.", i, c, size, r);
            };
            for (uint32_t i : kIcons) look(i, KEROSENE_MARKER_COLOR_KEEP, 0);
            for (uint32_t c = KEROSENE_MARKER_COLOR_KEEP; c <= KEROSENE_MARKER_COLOR_GREY; ++c) look(KEROSENE_MARKER_ICON_KEEP, c, 0);
            for (float size : {0.5f, 2.f, 10.f, 1.f}) look(KEROSENE_MARKER_ICON_KEEP, KEROSENE_MARKER_COLOR_KEEP, size);
            look(KEROSENE_MARKER_ICON_BANK, KEROSENE_MARKER_COLOR_GOLD, 1);
            ok(wrong.empty(), "each named icon, each color and a few sizes are taken", wrong);
        }
        if (car) {
            KeroMarker on = 0;
            const int32_t r = A->marker_add_entity(C, g_auto.p.car, KEROSENE_MARKER_KIND_DOT, &on);
            if (ok(r == KEROSENE_OK && on, "a marker on the car", F("%d", r))) made.push_back(on);
        } else skip("a marker on the car", "no car within 40 m");
    }
    int gone = 0, again = 0;
    for (KeroMarker m : made) gone += A->marker_remove(C, m) == KEROSENE_OK;
    for (KeroMarker m : made) again += A->marker_remove(C, m) == KEROSENE_BAD_HANDLE;
    ok(gone == int(made.size()) && again == gone && U->count(C, UNDOTEST_MARKER) == 0, "all removed; removed twice: KEROSENE_BAD_HANDLE", F("%d and %d of %d", gone, again, int(made.size())));
}
void testMarkerLimit() {
    const char* const name = "too many markers";
    const UndoTestShare s = shareNow(UNDOTEST_SHARE_MARKERS);
    if (s.share > 64) return skip(name, F("the share is %d: with Map Markers Per Addon at 64 or less this is tried", s.share));
    if (s.most - s.used < s.share) return skip(name, "other addons have too many on");
    const float x = g_auto.p.at[0], y = g_auto.p.at[1], z = g_auto.p.at[2];
    std::vector<KeroMarker> made;
    KeroMarker m = 0;
    int32_t r = KEROSENE_OK;
    while (int(made.size()) <= s.share && (r = A->marker_add(C, x, y, z, KEROSENE_MARKER_KIND_DOT, &m)) == KEROSENE_OK) made.push_back(m);
    if (ok(r == KEROSENE_LIMIT && !m && int(made.size()) == s.share && shareNow(UNDOTEST_SHARE_MARKERS).mine == s.share, "markers until KEROSENE_LIMIT: exactly the share",
           F("%d of %d, then %d", int(made.size()), s.share, r))) {
        A->marker_remove(C, made.back()), made.pop_back();
        r = A->marker_add(C, x, y, z, KEROSENE_MARKER_KIND_DOT, &m);
        if (r == KEROSENE_OK) made.push_back(m);
        ok(r == KEROSENE_OK && A->marker_add(C, x, y, z, KEROSENE_MARKER_KIND_DOT, &m) == KEROSENE_LIMIT, "one removed makes room for one", F("%d", r));
    }
    for (KeroMarker one : made) A->marker_remove(C, one);
    ok(shareNow(UNDOTEST_SHARE_MARKERS).mine == 0 && undoReport().empty(), "all of them removed", undoReport());
}
// ---- sound, the whole world and the picture (1.4), the checks that need no eyes or ears: all of it is put back in the same frame
void testSoundCalls() {
    if (!worksHere("sound", "sounds")) return;
    const float x = g_auto.p.at[0], y = g_auto.p.at[1], z = g_auto.p.at[2];
    if (!ok(!toneFile().empty(), "the tone's file is written")) return;
    KeroSoundOptionsV1 o = {sizeof o};
    o.volume = 0.01f, o.range = 5, o.loop = 1;
    KeroSound s = 0, all = 0;
    const int32_t r = A->sound_play_at(C, kTone, x, y, z, &o, &s);
    if (!ok(r == KEROSENE_OK && s && A->sound_is_playing(C, s) == 1, "a sound at a place", F("%d", r))) return;
    ok(A->sound_move(C, s, x + 1, y, z) == KEROSENE_OK && A->sound_volume(C, s, 0) == KEROSENE_OK, "moved, and made silent");
    ok(A->sound_play_at(C, "../undo_tone.wav", x, y, z, &o, nullptr) == KEROSENE_BAD_ARG && A->sound_play_at(C, (dataDir() + kTone).c_str(), x, y, z, &o, nullptr) == KEROSENE_BAD_ARG, "a file outside the addon's folder: KEROSENE_BAD_ARG");
    o.range = KEROSENE_SOUND_EVERYWHERE;
    ok(A->sound_play_at(C, kTone, 0, 0, 0, &o, &all) == KEROSENE_OK && A->sound_move(C, all, x, y, z) == KEROSENE_ERROR, "one that's everywhere: it can't be moved");
    const int32_t a = A->sound_stop(C, s), b = A->sound_stop(C, all), again = A->sound_stop(C, s);
    ok(a == KEROSENE_OK && b == KEROSENE_OK && again == KEROSENE_BAD_HANDLE && !A->sound_is_playing(C, s) && U->count(C, UNDOTEST_SOUND) == 0, "stopped; stopped twice: KEROSENE_BAD_HANDLE", F("%d, %d, %d", a, b, again));
}
void testStationCalls() {
    if (!worksHere("radio_station", "radio stations")) return;
    if (!ok(!toneFile().empty(), "the station's song is written")) return;
    KeroStation s = 0, same = 0;
    const int32_t r = A->radio_station_add(C, "auto", "API Test Auto FM", ".", 0, &s);
    if (r == KEROSENE_LIMIT) return skip("a station of our own", "too many new stations a moment ago: wait a minute");
    if (!ok(r == KEROSENE_OK && s, "a station of our own", F("%d", r))) return;
    ok(A->radio_station_add(C, "auto", "API Test Auto FM", ".", 0, &same) == KEROSENE_OK && same == s && U->count(C, UNDOTEST_STATION) == 1, "the same again: the same station");
    if (!A->radio_station_now(C)) ok(A->radio_station_tune(C, s) == KEROSENE_ERROR, "no car with a radio: it can't be tuned");
    ok(A->radio_station_remove(C, s) == KEROSENE_OK && A->radio_station_remove(C, s) == KEROSENE_BAD_HANDLE && U->count(C, UNDOTEST_STATION) == 0, "removed; removed twice: KEROSENE_BAD_HANDLE");
}
void testWorldCalls() {
    if (worksHere("world_list", "the whole world")) {
        static const char* const names[] = {"people", "vehicles", "objects", "pickups"};
        static uint64_t e[2048][2];
        uint64_t me[2] = {};
        U->player(C, me);
        for (int32_t kind = KEROSENE_ENTITY_PED; kind <= KEROSENE_ENTITY_PICKUP; ++kind) {
            uint32_t n = 0, near10 = 0;
            const auto t0 = std::chrono::steady_clock::now();
            const int32_t r = A->world_list(C, kind, nullptr, e, 2048, &n);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            KeroWorldOptionsV1 o = {sizeof o};
            o.radius = 10;
            const int32_t r2 = A->world_list(C, kind, &o, nullptr, 0, &near10);
            ok(r == KEROSENE_OK && r2 == KEROSENE_OK && near10 <= n, F("all %s that are loaded", names[kind]), F("%d, %u of them, %u within 10 m, %.2f ms", r, n, near10, ms));
            if (kind) continue;
            bool found = false;
            for (uint32_t i = 0; i < std::min<uint32_t>(n, 2048); ++i) found = found || (e[i][0] == me[0] && e[i][1] == me[1]);
            ok(found, "you're one of the people");
        }
    }
    if (const uint64_t* car = g_auto.p.car; !worksHere("entity_owner", "whose it is")) {
    } else if (!car[0] && !car[1]) skip("whose the car is", "no car within 40 m");
    else {
        char who[65] = "x";
        const int32_t r = A->entity_owner_get(C, car, who, sizeof who);
        if (r != KEROSENE_NOT_FOUND) {
            ok(r == KEROSENE_OK && *who, "whose the car is", who);
            skip("marking the car", "it has an owner already");
        } else {
            const int32_t set = A->entity_owner_set(C, car, 1), get = A->entity_owner_get(C, car, who, sizeof who);
            ok(set == KEROSENE_OK && get == KEROSENE_OK && !strcmp(who, AT_ID), "the car marked as ours", F("%d, %d, \"%s\"", set, get, who));
            ok(A->entity_owner_set(C, car, 0) == KEROSENE_OK && A->entity_owner_get(C, car, who, sizeof who) == KEROSENE_NOT_FOUND && !*who, "and the mark taken off");
        }
    }
    if (worksHere("spawn_budget", "how much can be spawned")) {
        std::string wrong, all;
        for (int32_t kind = KEROSENE_ENTITY_PED; kind <= KEROSENE_ENTITY_OBJECT; ++kind) {
            KeroSpawnBudgetV1 b = {sizeof b};
            const int32_t r = A->spawn_budget(C, kind, &b);
            all += F("%skind %d: %d left, %d of %d, everyone %d of %d", kind ? "; " : "", kind, b.left, b.yours, b.share, b.all, b.most);
            if (r != KEROSENE_OK || b.left < 0 || b.yours < 0 || b.share < 1 || b.left > b.share || b.all < b.yours) wrong += F(" kind %d", kind);
        }
        ok(wrong.empty(), "how many more of each kind can be spawned", all);
    }
}
// Time-cycle names of GTA V. Which of them this game has isn't written down anywhere, so the run finds out.
const char* const kPictureNames[] = {
    "light_dir_col_r", "light_dir_col_g", "light_dir_col_b", "light_dir_mult", "light_natural_amb_down_intensity", "light_natural_amb_up_intensity", "light_artificial_int_down_intensity",
    "light_ped_rim_mult", "light_ray_mult", "light_vol_mult", "sky_hdr", "sky_zenith_col_r", "sky_sun_col_r", "sky_sun_disc_size", "sky_moon_iten", "sky_stars_iten", "fog_start", "fog_density",
    "fog_alpha", "fog_haze_density", "fog_haze_start", "fog_near_col_r", "fog_far_col_r", "postfx_exposure", "postfx_exposure_min", "postfx_exposure_max", "postfx_bright_pass_thresh_width",
    "postfx_intensity_bloom", "postfx_correct_col_r", "postfx_correct_cutoff", "postfx_desaturation", "postfx_noise", "postfx_vignetting_intensity", "postfx_tonemap_filmic_a", "postfx_grad_midpoint",
    "dof_far", "dof_near", "dof_blur", "motionblur", "far_clip", "environment_blur", "reflection_hdr_mult", "water_reflection", "cloud_shadow_opacity", "ped_light_mult", "lens_artefacts_intensity"};
void testPictureCalls() {
    if (worksHere("picture_value", "picture values")) {
        float now = 0, then = 0;
        const int32_t r = A->picture_value_get(C, KEROSENE_PICTURE_EXPOSURE, &now);
        if (ok(r == KEROSENE_OK && std::isfinite(now), "the exposure is read", F("%d, %.3f", r, now)))
            ok(A->picture_value_set(C, KEROSENE_PICTURE_EXPOSURE, now) == KEROSENE_OK && U->count(C, UNDOTEST_PICTURE_VALUE) == 1 && A->picture_value_clear(C, KEROSENE_PICTURE_EXPOSURE) == KEROSENE_OK &&
               U->count(C, UNDOTEST_PICTURE_VALUE) == 0, "held, and given back");
        ok(A->picture_value_get(C, "apitest_no_such_name", &then) == KEROSENE_NOT_FOUND && then == 0 && A->picture_value_set(C, "apitest_no_such_name", 1) == KEROSENE_NOT_FOUND, "a name nobody has: KEROSENE_NOT_FOUND");
        std::string has, hasnt;
        for (const char* n : kPictureNames) {
            float v = 0;
            if (A->picture_value_get(C, n, &v) == KEROSENE_OK) has += F("%s%s %g", has.empty() ? "" : ", ", n, v);
            else hasnt += (hasnt.empty() ? "" : ", ") + std::string(n);
        }
        note("picture values this game has", has.empty() ? "none" : has);
        note("and hasn't", hasnt.empty() ? "none" : hasnt);
    }
    if (worksHere("picture_preset", "a look's state")) ok(A->picture_preset_state(C) == KEROSENE_PRESET_NONE && A->picture_preset_clear(C) == KEROSENE_OK, "no look of ours is on, and clearing none is fine");
}
#include "page_bodies.h"
#include "page_clothes.h"
#include "page_values.h"
#include "page_phone.h"
#include "page_weapons.h"
void testNewCalls() {
    section("Sound, world and picture (1.4)");
    if (!hasNewCalls()) return note("sound, world and picture", "this Kerosene doesn't have them: skipped");
    testSoundCalls(), testStationCalls(), testWorldCalls(), testPictureCalls();
    if (KEROSENE_API_HAS(A, phone_is_open)) testBodies(), testClothes(), testValues(), testPhone();
    if (KEROSENE_API_HAS(A, draw_image_part)) testWeapons(), testShots();
    ok(undoReport().empty(), "nothing of it is left on", undoReport());
    section("Undo (0.15.0)");
}
void testCarsAndMarkers() {
    section("Cars and map markers (1.4)");
    const bool car = g_auto.p.car[0] || g_auto.p.car[1];
    if (car) testHandling(), testSirenTraffic(), testPlate();
    else skip("handling, siren traffic and plates", "no car within 40 m");
    if (worksHere("marker", "map markers")) testMarkers(car), testMarkerLimit();
    section("Undo (0.15.0)");
}
// ---- the game's own messages (1.4), the checks that need no eyes ---------------------------------------------------------
bool g_works[kMessageCount + 1];  // by KEROSENE_GAME_*: shown once, so the later steps can use it
int g_messageStep = 0;
const char* const kPartnerObjective = "API Test Partner: an objective";
const std::string kMine = "API Test: ", kOurObjective = kMine + "objective, changed";

bool pollsUp(int32_t kind) {  // 0. With the menu closed somebody may press it
    const int32_t p = A->game_poll(C, kind, 0);
    return p == 0 || (p > 0 && !menuOpen());
}
void messageGone(int32_t kind) {
    const MessageKind& k = kMessages[kind - 1];
    const int32_t first = A->game_hide(C, kind, 0), again = A->game_hide(C, kind, 0), p = A->game_poll(C, kind, 0), up = messageInfo(kind).up, n = U->count(C, k.undo);
    ok(first == KEROSENE_OK && again == KEROSENE_OK && p == -1 && !up && !n, F("%s: hidden, twice: KEROSENE_OK, and it's gone", k.name), F("%d, %d; poll %d, up %d, count %d", first, again, p, up, n));
}
// With nothing but its words, the same again, then other words with every option the kind has. It's still up after it.
bool testMessage(int32_t kind) {
    const MessageKind& k = kMessages[kind - 1];
    if (!worksHere(k.feature, k.name)) return false;
    const std::string line = messageInfo(kind).line, first = kMine + k.name;
    std::string other = first + ", changed";
    const bool menu = menuOpen(), timed = kind == KEROSENE_GAME_HINT || kind == KEROSENE_GAME_SUBTITLE || kind == KEROSENE_GAME_NOTICE;
    int32_t r = showMessage(kind, first.c_str());
    if (r == KEROSENE_ERROR && !line.empty()) return skip(k.name, "the game shows an objective of its own, which stays: " + line), false;
    KeroGameInfoV1 i = messageInfo(kind);
    int n = U->count(C, k.undo);
    const bool left = timed ? i.seconds_left > 3.5f && i.seconds_left <= 15 : i.seconds_left == 0;
    if (!ok(r == KEROSENE_OK && i.up == 1 && !i.covered && left && n == 1 && pollsUp(kind), F("%s: shown with no options", k.name),
            r == KEROSENE_OK ? F("up %d, covered %d, %.1f s left, count %d", i.up, i.covered, i.seconds_left, n) : whyNot(r, k.feature))) return A->game_hide(C, kind, 0), false;
    r = A->game_show(C, kind, first.c_str(), nullptr), n = U->count(C, k.undo);
    ok(r == KEROSENE_OK && n == 1, F("%s: the same again: KEROSENE_OK, and still one", k.name), F("%d, count %d", r, n));

    KeroGameOptionsV1 o = messageOptions(20);
    if (kind == KEROSENE_GAME_HINT || kind == KEROSENE_GAME_ALERT) o.title = "A title";
    if (kind == KEROSENE_GAME_ALERT) o.buttons = "One\nTwo\nThree\nFour", other += "\nand a second line";
    if (kind == KEROSENE_GAME_NOTICE) o.place = 1, o.look = KEROSENE_GAME_LOOK_TOAST;
    if (kind == KEROSENE_GAME_PROMPT) o.place = KEROSENE_GAME_BUTTON_A, o.action = joaat("input_context_a");
    r = showMessage(kind, other.c_str(), &o);
    i = messageInfo(kind), n = U->count(C, k.undo);
    if (kind == KEROSENE_GAME_NOTICE && r == KEROSENE_ERROR) {
        skip("notice: as a toast", "refused: the game doesn't always take one");
        return ok(i.up == 1 && n == 1, "notice: and the tip is still up", F("up %d, count %d", i.up, n)), true;
    }
    ok(r == KEROSENE_OK && i.up == 1 && i.seconds_left > 15 && i.seconds_left <= 20 && n == 1 && pollsUp(kind), F("%s: other words, with all its options, in its place", k.name),
       r == KEROSENE_OK ? F("up %d, %.1f s left, count %d", i.up, i.seconds_left, n) : whyNot(r, k.feature));
    if (kind == KEROSENE_GAME_ALERT) {
        if (menu) ok(menuOpen(), "pop-up: one from the tick leaves the menu open");
        else skip("pop-up: one from the tick leaves the menu open", "the menu is closed");
    }
    return true;
}
void messageAlone(int32_t kind) { if (testMessage(kind)) g_works[kind] = true, messageGone(kind); }
bool ourObjective(const char* when) {
    const KeroGameInfoV1 i = messageInfo(KEROSENE_GAME_OBJECTIVE);
    const UndoTestKey k = undoKey(UNDOTEST_OBJECTIVE);
    return ok(i.up == 1 && !i.covered && U->on_top(C, &k) == 1 && i.line == kOurObjective, F("objective: %s: ours is on the line", when), i.line);
}
void messagePartner() {  // frames after it was shown
    if (!g_works[KEROSENE_GAME_OBJECTIVE]) return;
    ourObjective("a frame later");
    const char* const name = "objective: the partner's over ours";
    std::string on;
    const bool there = askPartner("{\"do\":\"objective\"}", &on);
    if (!there || on.empty()) return skip(name, "no partner (or an older one), or it was refused");
    const KeroGameInfoV1 i = messageInfo(KEROSENE_GAME_OBJECTIVE);
    ok(i.up == 1 && i.covered == 1 && !strcmp(i.line, kPartnerObjective), std::string(name) + ": the last one wins, and ours is covered", F("up %d, covered %d, ", i.up, i.covered) + i.line);
    ok(askPartner("{\"do\":\"off\"}", &on) && on.empty(), "objective: the partner takes its own down", on);
}
void messagePartnerGone() {
    if (!g_works[KEROSENE_GAME_OBJECTIVE]) return;
    ourObjective("after the partner's");
    messageGone(KEROSENE_GAME_OBJECTIVE);
}
void messagePrompts() {
    if (!g_works[KEROSENE_GAME_PROMPT]) return;
    std::string wrong;
    for (int32_t p = KEROSENE_GAME_BUTTON_B; p <= KEROSENE_GAME_BUTTON_Y; ++p) {
        KeroGameOptionsV1 o = messageOptions();
        o.place = p;
        if (const int32_t r = showMessage(KEROSENE_GAME_PROMPT, F("API Test: prompt %d of 4", p).c_str(), &o); r != KEROSENE_OK) addName(&wrong, F("%d: ", p) + whyNot(r, "game_prompt"));
    }
    int up = 0;
    for (int32_t p = KEROSENE_GAME_BUTTON_A; p <= KEROSENE_GAME_BUTTON_Y; ++p) up += messageInfo(KEROSENE_GAME_PROMPT, p).up;
    if (ok(wrong.empty() && up == 4 && U->count(C, UNDOTEST_PROMPT) == 4 && pollsUp(KEROSENE_GAME_PROMPT), "prompt: four at once", wrong.empty() ? F("%d up", up) : wrong)) {
        const int32_t r = A->game_hide(C, KEROSENE_GAME_PROMPT, KEROSENE_GAME_BUTTON_B);
        ok(r == KEROSENE_OK && A->game_poll(C, KEROSENE_GAME_PROMPT, KEROSENE_GAME_BUTTON_B) == -1 && U->count(C, UNDOTEST_PROMPT) == 3, "prompt: B hidden, the other three stay", F("%d, count %d", r, U->count(C, UNDOTEST_PROMPT)));
    }
    messageGone(KEROSENE_GAME_PROMPT);
}
void messageTwoNotices() {
    if (!g_works[KEROSENE_GAME_NOTICE]) return;
    int32_t r[2];
    for (int i = 0; i < 2; ++i) r[i] = showMessage(KEROSENE_GAME_NOTICE, F("API Test: notice %d", i + 2).c_str());
    ok(!r[0] && !r[1] && U->count(C, UNDOTEST_NOTICE) == 3 && messageInfo(KEROSENE_GAME_NOTICE, 2).up && messageInfo(KEROSENE_GAME_NOTICE, 3).up, "notice: three at once, each in a free place", F("%d, %d, count %d", r[0], r[1], U->count(C, UNDOTEST_NOTICE)));
}
void messageFourthNotice() {
    if (!g_works[KEROSENE_GAME_NOTICE]) return;
    const KeroGameOptionsV1 o = messageOptions(60);  // the others have less, so its place can be told
    const int32_t r = showMessage(KEROSENE_GAME_NOTICE, "API Test: notice 4", &o);
    const float left = messageInfo(KEROSENE_GAME_NOTICE, 1).seconds_left;
    ok(r == KEROSENE_OK && U->count(C, UNDOTEST_NOTICE) == 3 && left > 50, "notice: a fourth takes the oldest one's place", F("%d, count %d, %.1f s left in place 1", r, U->count(C, UNDOTEST_NOTICE), left));
    messageGone(KEROSENE_GAME_NOTICE);
}
int32_t floodKind(int32_t not_ = 0) {  // the first that works, 0: none
    for (int32_t k : {KEROSENE_GAME_OBJECTIVE, KEROSENE_GAME_SUBTITLE, KEROSENE_GAME_HINT, KEROSENE_GAME_PROMPT}) if (g_works[k] && k != not_) return k;
    return 0;
}
void messageFlood() {
    const int32_t kind = floodKind(), other = floodKind(kind);
    if (!kind) return;
    int good = 0;
    int32_t last = KEROSENE_OK;
    for (int i = 1; i <= 9; ++i) last = showMessage(kind, F("API Test: %d of 9 in one frame", i).c_str()), good += last == KEROSENE_OK;
    ok(good == 8 && last == KEROSENE_LIMIT, "nine new ones of a kind in one frame: 8 are taken, the ninth is KEROSENE_LIMIT", F("%d, then %d", good, last));
    ok(A->game_show(C, kind, "API Test: 8 of 9 in one frame", nullptr) == KEROSENE_OK, "the one that's up may still be shown again");
    if (other) {
        const int32_t r = showMessage(other, "API Test: another kind");
        ok(r == KEROSENE_OK, "and another kind is still taken: each has its own 8", F("%d", r));
        messageGone(other);
    }
    messageGone(kind);
}
void messageEnd() {
    const int32_t r = A->game_hide(C, KEROSENE_GAME_ALL, 0);
    ok(r == KEROSENE_OK && !messagesUp() && stillThere().empty(), "everything hidden: none of ours is left", F("%d, count %d ", r, messagesUp()) + stillThere());
}
// One a frame, once Kerosene takes as many new messages of that kind as it shows. The flood needs all 8.
struct MessageStep { int32_t kind; int shows; void (*run)(); };
const MessageStep kMessageSteps[] = {
    {KEROSENE_GAME_HINT, 2, [] { messageAlone(KEROSENE_GAME_HINT); }}, {KEROSENE_GAME_SUBTITLE, 2, [] { messageAlone(KEROSENE_GAME_SUBTITLE); }},
    {KEROSENE_GAME_ALERT, 2, [] { messageAlone(KEROSENE_GAME_ALERT); }},
    {KEROSENE_GAME_OBJECTIVE, 2, [] { g_works[KEROSENE_GAME_OBJECTIVE] = testMessage(KEROSENE_GAME_OBJECTIVE); }}, {0, 0, messagePartner}, {0, 0, messagePartnerGone},
    {KEROSENE_GAME_PROMPT, 2, [] { g_works[KEROSENE_GAME_PROMPT] = testMessage(KEROSENE_GAME_PROMPT); }}, {KEROSENE_GAME_PROMPT, 3, messagePrompts},
    {KEROSENE_GAME_NOTICE, 2, [] { g_works[KEROSENE_GAME_NOTICE] = testMessage(KEROSENE_GAME_NOTICE); }}, {KEROSENE_GAME_NOTICE, 2, messageTwoNotices},
    {KEROSENE_GAME_NOTICE, 1, messageFourthNotice}, {0, 8, messageFlood}, {0, 0, messageEnd}};  // 0: floodKind()
constexpr int kMessageStepCount = int(sizeof kMessageSteps / sizeof *kMessageSteps);
void stepMessages() {
    if (inStage() <= 1) {
        section("The game's own messages (1.4)");
        g_messageStep = 0;
        std::fill(std::begin(g_works), std::end(g_works), false);
        if (!hasMessages()) note("messages", "this Kerosene doesn't have them: skipped"), g_messageStep = kMessageStepCount;
    }
    if (g_messageStep < kMessageStepCount) {
        const MessageStep& step = kMessageSteps[g_messageStep];
        if (!step.shows || saved(step.kind ? step.kind : floodKind()) >= step.shows) ++g_messageStep, step.run();
        return;
    }
    section("Undo (0.15.0)");
    setStage(UNDO_ON);
}
// The first frame: all that answers at once, then what the game shows a few frames later is set.
void testUndo() {
    section("Undo (0.15.0)");
    g_autoExposure = g_autoPreset = g_autoTune = false;
    if (!U) { skip("everything", "this Kerosene has no undo test"); setStage(FOLDER); return; }
    if (g_before.on || !undoReport().empty() || !partnerHasOn().empty()) {
        skip("everything", "changes from the Undo Test, Limits Test, Cars and Markers, Game Messages or Sound, World and Picture page are on: undo them there, then run again");
        setStage(FOLDER);
        return;
    }
    const std::string why = readBefore(&g_auto);
    testUndoArguments();
    if (!g_auto.p.ped[0] && !g_auto.p.ped[1]) { skip("changing things", why); setStage(FOLDER); return; }
    testUndoThings();
    testLimits();
    testUndoCar();
    testCarsAndMarkers();
    testNewCalls();
    if (undoIsReady(UNDOTEST_PICTURE_VALUE, "a picture value")) {
        const UndoTestKey k = exposureKey(), none = undoKey(UNDOTEST_PICTURE_VALUE, joaat("undo_test_no_such_value"));
        const UndoTestValue v = undoValue(g_auto.p.exposure - 0.5f);
        ok(U->set(C, &none, &v) == KEROSENE_ERROR && U->count(C, UNDOTEST_PICTURE_VALUE) == 0, "a picture value this game hasn't got: refused");
        g_autoExposure = ok(g_auto.hasExposure && U->set(C, &k, &v) == KEROSENE_OK, "the brightness set");
    }
    if (g_auto.hasPreset && undoIsReady(UNDOTEST_PRESET, "a picture preset")) {
        const UndoTestKey k = undoKey(UNDOTEST_PRESET);
        UndoTestValue v = undoValue(0.05f);
        v.hash = joaat("EquipmentNightVision");
        g_autoPreset = U->set(C, &k, &v) == KEROSENE_OK;
        if (!g_autoPreset && g_auto.preset >= 0) skip("a picture preset", "the game has a look of its own on (a mission?)");
        else ok(g_autoPreset, "a picture preset set");
    }
    if (undoIsReady(UNDOTEST_STATION, "a radio station")) {
        const std::string tone = toneFile(), folder = withSlashOff(dataDir());
        const UndoTestKey k = undoKey(UNDOTEST_STATION), t = undoKey(UNDOTEST_TUNE);
        UndoTestValue v = undoValue();
        v.name = kLook.station;
        ok(U->set(C, &k, &v) == KEROSENE_BAD_ARG, "a station with no folder: refused");
        v.folder = folder.c_str();
        if (ok(!tone.empty() && U->set(C, &k, &v) == KEROSENE_OK && U->count(C, UNDOTEST_STATION) == 1, "a station added")) {
            v = undoValue();
            v.hash = joaat(kStationId);
            g_autoTune = g_auto.p.inside && U->set(C, &t, &v) == KEROSENE_OK;
            if (!g_autoTune) skip("the radio tuned to it", g_auto.p.inside ? "this car's radio can't be tuned now" : "you're not in a car");
        }
    }
    setStage(MESSAGES);
}
bool exposureIs(double want) {
    double v = 0;
    return undoRead(exposureKey(), &v) && fabs(v - want) <= 0.1;
}
double presetNow() {
    double v = -2;
    undoRead(undoKey(UNDOTEST_PRESET), &v);
    return v;
}
bool tunedToOurs() {
    double v = 0;
    return undoRead(undoKey(UNDOTEST_TUNE), &v) && uint32_t(v) == joaat(kStationId);
}
void stepUndoOn() {  // all of it seen in the game, or a second or two without
    const bool e = !g_autoExposure || exposureIs(g_auto.p.exposure - 0.5), p = !g_autoPreset || presetNow() >= 0, t = !g_autoTune || tunedToOurs();
    if (inStage() < 2 || (!(e && p && t) && inStage() < 90)) return;
    if (g_autoExposure) ok(e, "the brightness reads back");
    if (g_autoPreset) ok(p && U->count(C, UNDOTEST_PRESET) == 1, "the game has the preset on", F("index %.0f", presetNow()));
    if (g_autoTune) ok(t, "the radio is on our station");
    ok(U->clear(C) == KEROSENE_OK && undoReport().empty(), "everything undone in one call: nothing left", undoReport());
    int left = 0;
    for (int k = 0; k < UNDOTEST_KINDS; ++k) left += U->count(C, k);
    ok(left == 0, "and every count is 0", F("%d", left));
    setStage(UNDO_OFF);
}
void stepUndoOff() {
    const bool e = !g_autoExposure || exposureIs(g_auto.p.exposure), p = !g_autoPreset || presetNow() == g_auto.preset, t = !g_autoTune || !tunedToOurs();
    if (inStage() < 2 || (!(e && p && t) && inStage() < 90)) return;
    if (g_autoExposure) ok(e, "the brightness is back");
    if (g_autoPreset) ok(p, "the picture has its own look again", F("index %.0f, was %.0f", presetNow(), g_auto.preset));
    if (g_autoTune) ok(t, "the radio is off our station");
    if (!g_autoPreset) { setStage(FOLDER); return; }
    const UndoTestKey k = undoKey(UNDOTEST_PRESET);
    UndoTestValue v = undoValue(0.05f);
    v.hash = joaat("undo_test_no_such_preset");
    // The game says only frames later that it has none of that name, so this one is taken.
    if (ok(U->set(C, &k, &v) == KEROSENE_OK, "a preset this game hasn't got: taken at first")) setStage(UNDO_NONAME);
    else setStage(FOLDER);
}
void stepUndoNoName() {
    if ((U->count(C, UNDOTEST_PRESET) != 0 || presetNow() != g_auto.preset) && inStage() < 90) return;
    ok(U->count(C, UNDOTEST_PRESET) == 0 && presetNow() == g_auto.preset, "then dropped by itself, and the look is as it was",
       F("after %ld frames, index %.0f", inStage(), presetNow()));
    U->clear(C);
    setStage(FOLDER);
}

// What needs no frames, one a frame: all at once would hold the game up.
void (*const kSections[])() = {testTable, testBasics, testPaths, testFeatures, testJson, testNamesAndSubs, testHud, testTextures, testHotkeys, testWorkshop, testServices};
constexpr int kSectionCount = int(sizeof kSections / sizeof *kSections);
int g_nextSection = 0;
double g_slowest = 0;  // ms
std::string g_slowestName;
void stepSections() {
    if (g_nextSection < kSectionCount) {
        const auto t0 = std::chrono::steady_clock::now();
        kSections[g_nextSection++]();  // counted first: after a crash the next frame goes on with the next one
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        if (ms > g_slowest) g_slowest = ms, g_slowestName = g_section;
        return;
    }
    section("Timing");
    note("the slowest section", F("%.0f ms: %s", g_slowest, g_slowestName.c_str()));
    g_pongs = 0, g_pongOrder.clear(), g_floodCount = -1, g_ownEcho = 0, g_partnerReport.clear();
    A->emit_event(C, "apitest.ping", ("{\"n\":0,\"text\":" + jsonText("h\xC3\xA9llo \"partner\" \\ \xE6\x97\xA5") + "}").c_str());
    A->emit_event(C, "apitest.report_request", nullptr);
    g_pingFrame = g_frame;
    setStage(PING);
}

void runAll() {
    if (g_stage != IDLE && g_stage != DONE) { A->notify(C, "API Test: already running"); return; }
    if (messagesPageHasOn()) return g_lastRun = "not started: first press Take Them Down on Game Messages", say(g_lastRun);
    g_res.clear(), g_pass = g_fail = g_skip = 0;
    g_nextSection = 0, g_slowest = 0;
    setStage(SECTIONS);
    A->notify(C, "API Test: running (a few seconds)...");
}

// (1.4) The end of the run asks for the game's folder again: the first call only starts the search. True when there's an
// answer, or after 10 seconds without one.
bool folderChecked() {
    if (!KEROSENE_API_HAS(A, get_game_dir)) return true;
    char dir[1024] = "";
    const int32_t g = A->get_game_dir(C, dir, sizeof dir);
    static std::chrono::steady_clock::time_point since;
    if (inStage() <= 1) since = std::chrono::steady_clock::now();  // this stage is first stepped a frame after it is set
    const double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - since).count();
    if (g == KEROSENE_NOT_FOUND && waited < 10) return false;
    section("Folders (1.4): the game's");
    ok(g == KEROSENE_OK, "get_game_dir finds the game's folder", g == KEROSENE_OK ? std::string(dir) : F("%d after %.0f s", g, waited));
    if (g != KEROSENE_OK) return true;
    FILE* f = openFile(std::string(dir) + "data\\ttdb\\ui\\ttdb_ui.ttpf", "rb");
    ok(f != nullptr, "and the game's data\\ttdb\\ui\\ttdb_ui.ttpf is in it");
    if (f) fclose(f);
    std::string r;
    ok(callFor("kerosene.paths", nullptr, &r) == KEROSENE_OK && jget(r.c_str(), "game_dir") == dir, "kerosene.paths names the same one", jget(r.c_str(), "game_dir"));
    return true;
}

// The three addons of old_addon.cpp, built with the headers of Kerosene 0.10.0 to 0.14.5. They check themselves when they start.
// False while one is still at it. Their verdict comes from the loaded file itself, so it's never one from before.
bool oldAddonsChecked() {
    static const struct { const char *id, *file, *what; } old[] = {
        {"kerosene.apitest.old1", "APITestOld1.asi", "an addon built for API 1.0 and 1.1 (Kerosene 0.10.0)"},
        {"kerosene.apitest.old2", "APITestOld2.asi", "an addon built for API 1.2 (Kerosene 0.12.1)"},
        {"kerosene.apitest.old3", "APITestOld3.asi", "an addon built for API 1.3 (Kerosene 0.13.5)"}};
    std::string said[3];
    bool here[3] = {};  // ViceHook loaded the file: then Kerosene must know the addon
    for (int i = 0; i < 3; ++i) {
#ifdef _WIN32
        const HMODULE m = GetModuleHandleA(old[i].file);
        here[i] = m != nullptr;
        if (const FARPROC f = m ? GetProcAddress(m, "old_addon_result") : nullptr) said[i] = reinterpret_cast<const char*(KEROSENE_CALL*)(void)>(reinterpret_cast<void*>(f))();
#endif
        if (said[i].find("busy") == 0 && A->has_addon(C, old[i].id) && inStage() < 1300) return false;
    }
    section("Old addons still work");
    for (int i = 0; i < 3; ++i) {
        KeroAddonStatusV1 s;
        s.size = sizeof s;
        const int32_t r = A->addon_info(C, old[i].id, &s);
        if (r == KEROSENE_NOT_FOUND && !here[i]) skip(old[i].what, std::string(old[i].file) + " isn't installed");
        else if (r == KEROSENE_NOT_FOUND) ok(false, old[i].what, "Kerosene refused it: ViceHook.log says why");
        else if (r == KEROSENE_OK && s.state == KEROSENE_ADDON_OFF) skip(old[i].what, "it's switched off in Addon Settings");
        else if (r == KEROSENE_OK && s.state == KEROSENE_ADDON_RUNNING && said[i].find("not drawn") == 0) skip(old[i].what, "its widget hasn't been drawn yet (Show HUD Widgets off, or clean recording mode?)");
        else ok(r == KEROSENE_OK && s.state == KEROSENE_ADDON_RUNNING && said[i] == "ok", old[i].what, s.state != KEROSENE_ADDON_RUNNING ? F("state %u", s.state) : said[i].empty() ? "it says nothing" : said[i]);
    }
    return true;
}

size_t g_badNext = 0;
int g_jobRun = 0;  // 0 no job, 1 waiting for it, 2 done

void startDraw() {
    KeroHudDescV1 d = hudDesc("selftest", drawSelfTest);
    d.width = 320, d.height = 200, d.anchor = KEROSENE_ANCHOR_CENTER;
    g_selfDrawn = g_selfDone = false;
    g_selfHud = A->hud_create(C, &d);
    setStage(DRAW);
}

std::string crashedAfter() { return "CRASHED after: " + (g_res.empty() ? std::string("the start") : g_res.back().name); }
void finishRun() {
    setStage(DONE);
    g_lastRun = F("%d passed, %d failed, %d skipped", g_pass, g_fail, g_skip);
    writeResults();
    showFailures();
    A->notify(C, ("API Test: " + g_lastRun + ". results.txt is in Kerosene\\addons\\" AT_ID).c_str());
}

void stepStage() {
    switch (g_stage) {
    case SECTIONS: stepSections(); break;
    case PING:
        if (g_pongs >= 1 && !g_partnerReport.empty()) {
            section("Named events between two addons");
            ok(g_pongFrame - g_pingFrame <= 3, "the partner's answer came within 3 frames", F("%ld frames", g_pongFrame - g_pingFrame));
            eqs(g_pongText, "h\xC3\xA9llo \"partner\" \\ \xE6\x97\xA5", "the text came back as sent (quotes, backslash, UTF-8)");
            eqs(g_pongSeenSender, AT_ID, "the partner was told the sender: our id");
            ok(true, "the pong's sender is the partner's id");
            ok(jget(g_partnerReport.c_str(), "hud") != "0", "the partner's widget with the same id as ours exists (ids are per addon)");
            const bool mine = hkInfo(g_hkTest).key != 0, theirs = jget(g_partnerReport.c_str(), "hotkey_key") != "0";
            ok(mine != theirs, "Ctrl+Shift+T went to exactly one of the two addons", F("ours %s, the partner's %s", mine ? "has it" : "none", theirs ? "has it" : "none"));
            g_pongs = 0, g_pongOrder.clear();
            for (int i = 1; i <= 50; ++i) A->emit_event(C, "apitest.ping", F("{\"n\":%d,\"text\":\"burst\"}", i).c_str());
            setStage(BURST);
        } else if (inStage() > 240) {
            section("Named events between two addons");
            skip("everything with the partner", "no answer in 240 frames: is APITestPartner.asi installed and switched on?");
            setStage(FLOOD);
        }
        break;
    case BURST:
        if (g_pongs >= 50 || inStage() > 120) {
            bool inOrder = g_pongOrder.size() == 50;
            for (size_t i = 0; inOrder && i < 50; ++i) inOrder = g_pongOrder[i] == int(i) + 1;
            ok(g_pongs == 50, "a burst of 50 pings: 50 pongs", F("%d", g_pongs));
            ok(inOrder, "and in the order they were sent");
            setStage(FLOOD);
        }
        break;
    case FLOOD: {
        section("Named events: the queue's limit");
        g_floodSentAuto = 0;
        int32_t r = KEROSENE_OK;
        for (int i = 0; i < 100000 && r == KEROSENE_OK; ++i)
            if ((r = A->emit_event(C, "apitest.flood", "{}")) == KEROSENE_OK) ++g_floodSentAuto;
        ok(r == KEROSENE_QUEUE_FULL, "a flood in one frame ends with KEROSENE_QUEUE_FULL", F("after %d", g_floodSentAuto));
        ok(g_floodSentAuto >= 200, "at least 200 fitted first", F("%d", g_floodSentAuto));
        setStage(FLOOD_NEXT);
        break;
    }
    case FLOOD_NEXT:
        g_floodNextOk = A->emit_event(C, "apitest.flood", "{}") == KEROSENE_OK;
        ok(g_floodNextOk, "the next frame takes more");
        A->emit_event(C, "apitest.flood_done", nullptr);
        setStage(FLOOD_WAIT);
        break;
    case FLOOD_WAIT:
        if (const bool there = A->has_addon(C, AT_PARTNER_ID) != 0; g_floodCount >= 0 || inStage() > 120 || !there) {
            if (!there) skip("the partner counted every one", "no partner");
            else ok(g_floodCount == g_floodSentAuto + (g_floodNextOk ? 1 : 0), "the partner counted every one that was taken",
                    F("%d of %d", g_floodCount, g_floodSentAuto + 1));
            ok(g_ownEcho == 0, "we never got one of our own events back", F("%d", g_ownEcho));
            setStage(SVC_ON);
        }
        break;
    case SVC_ON:  // the partner publishes one more service: told on the next frame, not inside the call
        section("Services and dependencies: what comes and goes");
        if (!A->has_addon(C, AT_PARTNER_ID)) {
            skip("SERVICE_ADDED and SERVICE_REMOVED", "no partner");
            setStage(BAD);
            break;
        }
        g_svcAdded0 = g_seen[KEROSENE_EVENT_SERVICE_ADDED].count, g_svcRemoved0 = g_seen[KEROSENE_EVENT_SERVICE_REMOVED].count;
        ok(callFor("apitest.partner.toggle", "{\"on\":true}", nullptr) == KEROSENE_OK, "the partner publishes apitest.partner.temp");
        ok(g_seen[KEROSENE_EVENT_SERVICE_ADDED].count == g_svcAdded0, "SERVICE_ADDED isn't told inside the call that made it");
        setStage(SVC_WAIT);
        break;
    case SVC_WAIT:
        if (g_seen[KEROSENE_EVENT_SERVICE_ADDED].count > g_svcAdded0 || inStage() > 30) {
            ok(g_seen[KEROSENE_EVENT_SERVICE_ADDED].count == g_svcAdded0 + 1 && inStage() <= 2, "but on the next frame",
               F("%d frames: %s", int(inStage()), g_seen[KEROSENE_EVENT_SERVICE_ADDED].last.c_str()));
            ok(g_seen[KEROSENE_EVENT_SERVICE_ADDED].last.find("apitest.partner.temp, a function of " AT_PARTNER_ID) == 0, "naming the service and the partner");
            std::string r;
            ok(callFor("apitest.partner.temp", "{\"x\":1}", &r) == KEROSENE_OK && jget(r.c_str(), "args.x") == "1", "and it answers", r);
            ok(callFor("apitest.partner.toggle", "{\"on\":false}", nullptr) == KEROSENE_OK, "the partner takes it away");
            ok(g_seen[KEROSENE_EVENT_SERVICE_REMOVED].count == g_svcRemoved0 + 1, "SERVICE_REMOVED came at once, before that call returned");
            ok(callFor("apitest.partner.temp", "{}", nullptr) == KEROSENE_NOT_FOUND, "and calling it now: KEROSENE_NOT_FOUND");
            ok(callFor("apitest.partner.toggle", "{\"on\":false}", &r) == KEROSENE_NOT_FOUND, "taking it away twice: KEROSENE_NOT_FOUND", r);
            setStage(BAD);
        }
        break;
    case BAD:  // a few ms of it each frame
        if (inStage() <= 1) makeHandles(), g_badNext = 0;
        g_badNext = runBadCalls(g_badNext, TICK, 8);
        if (g_badNext < sizeof kCalls / sizeof *kCalls) break;
        g_jobRun = A->post_job(C, "bad input", [](void*) { if (g_jobRun == 1) runBadCalls(0, JOB, 1e9), g_jobRun = 2; }, nullptr) == KEROSENE_OK;
        setStage(BAD_JOB);
        break;
    case BAD_JOB:
        if (g_jobRun == 1 && inStage() < 1200) break;
        if (g_jobRun == 0) skip("the spawn calls", "Kerosene's worker has too much to do: run it again later");
        if (g_jobRun == 1) ok(false, "the spawn calls", "the job didn't run in 1,200 frames");
        g_jobRun = 0;  // one that still comes does nothing
        setStage(OLD);
        break;
    case OLD:
        if (oldAddonsChecked()) startDraw();
        break;
    case DRAW:
        if (g_selfDrawn || inStage() > 120) {
            if (!g_selfDrawn) {
                section("Drawing inside a widget");
                skip("everything in a draw", (A->get_state(C) & KEROSENE_STATE_CLEAN_MODE) ? "clean recording mode is on: widgets aren't drawn"
                                                                                            : "the widget wasn't drawn in 120 frames (Show HUD Widgets off?)");
            }
            else if (!g_selfDone) ok(false, "the rest of the drawing checks", crashedAfter());
            dropHandles();
            A->hud_remove(C, g_selfHud);
            g_selfHud = 0;
            setStage(UNDO);
        }
        break;
    case UNDO: testUndo(); break;
    case MESSAGES: stepMessages(); break;
    case UNDO_ON: stepUndoOn(); break;
    case UNDO_OFF: stepUndoOff(); break;
    case UNDO_NONAME: stepUndoNoName(); break;
    case FOLDER:
        if (folderChecked()) finishRun();
        break;
    default: break;
    }
}
// Kerosene catches a crash in here and calls us again next frame: that's a failure, and the run goes on with what comes after.
void stepRun() {
    static bool inside = false;
    if (inside && g_stage != IDLE && g_stage != DONE) {
        ok(false, "the rest of this section", crashedAfter());
        if (g_stage == FOLDER) finishRun();
        else if (g_stage > DRAW) { if (U) U->clear(C); setStage(FOLDER); }
        else if (g_stage == DRAW) A->hud_remove(C, g_selfHud), g_selfHud = 0, setStage(UNDO);
        else if (g_stage >= BAD) startDraw();
        else if (g_stage != SECTIONS) setStage(BAD);
    }
    inside = true;
    stepStage();
    inside = false;
}

// ---- the checklist of events ------------------------------------------------------------------------------------------
const char* eventName(int t) {
    static const char* n[] = {"", "Menu opened", "Menu closed", "Entity spawned", "Model changed", "Everything off", "Data reloaded",
                              "Teleported", "Clean mode", "Addon update ready", "Player spawned", "Player died", "Vehicle entered",
                              "Vehicle exited", "Wanted changed", "Mission started", "Mission ended", "Save started", "Save done", "Named",
                              "Addon started", "Addon stopped", "Service added", "Service removed", "Wheel weapon taken", "Phone: something chosen", "Somebody got dressed"};
    return t >= 0 && t < 27 ? n[t] : "?";
}
std::string seenLine(int t) {
    const Seen& s = g_seen[t];
    return s.count ? F("seen %dx: %s", s.count, s.last.c_str()) : "not yet";
}
std::string hex(uint64_t v) { return F("%016llX", (unsigned long long)v); }
void KEROSENE_CALL onEvent(void*, const KeroEventV1* e) {
    if (e->type >= sizeof g_seen / sizeof *g_seen || e->type == KEROSENE_EVENT_NAMED) return;
    Seen& s = g_seen[e->type];
    ++s.count;
    if (e->type == KEROSENE_EVENT_EFFECTS_OFF) carsPageForget(), worldPageForget(), messagesStopped("Turn Everything Off"), startCompare("Turn Everything Off");  // Kerosene undid it just before this
    std::string d = F("at %.1f s", g_now);
    switch (e->type) {
    case KEROSENE_EVENT_PLAYER_SPAWNED:
    case KEROSENE_EVENT_PLAYER_DIED: {
        const KeroPlayerEventV1* p = static_cast<const KeroPlayerEventV1*>(e->data);
        if (e->data_size == sizeof *p) d = F("ped %llx, model %s", (unsigned long long)p->ped[0], hex(p->model).c_str());
        else d = "WRONG DATA SIZE";
        break;
    }
    case KEROSENE_EVENT_VEHICLE_ENTERED:
    case KEROSENE_EVENT_VEHICLE_EXITED: {
        const KeroVehicleEventV1* v = static_cast<const KeroVehicleEventV1*>(e->data);
        if (e->data_size == sizeof *v) d = F("vehicle %llx, model %s, %s", (unsigned long long)v->vehicle[0], hex(v->model).c_str(), v->driver ? "driver" : "passenger");
        else d = "WRONG DATA SIZE";
        break;
    }
    case KEROSENE_EVENT_WANTED_CHANGED: {
        const KeroWantedEventV1* w = static_cast<const KeroWantedEventV1*>(e->data);
        d = e->data_size == sizeof *w ? F("%d stars (was %d)", w->level, w->was) : std::string("WRONG DATA SIZE");
        break;
    }
    case KEROSENE_EVENT_TELEPORTED: {
        const KeroTeleportedV1* t = static_cast<const KeroTeleportedV1*>(e->data);
        d = F("%.0f, %.0f, %.0f%s", t->x, t->y, t->z, t->water ? " (water)" : "");
        break;
    }
    case KEROSENE_EVENT_PLAYER_MODEL_CHANGED: {
        const KeroModelChangedV1* m = static_cast<const KeroModelChangedV1*>(e->data);
        d = hex(m->old_model) + " to " + hex(m->new_model);
        break;
    }
    case KEROSENE_EVENT_ENTITY_SPAWNED: {
        const KeroEntitySpawnedV1* x = static_cast<const KeroEntitySpawnedV1*>(e->data);
        d = F("%s, model %s", x->kind == KEROSENE_ENTITY_VEHICLE ? "a vehicle" : "a ped", hex(x->model).c_str());
        break;
    }
    case KEROSENE_EVENT_CLEAN_MODE_CHANGED: d = static_cast<const KeroCleanModeV1*>(e->data)->on ? "on" : "off"; break;
    case KEROSENE_EVENT_ADDON_UPDATE_READY: {
        const KeroAddonUpdateV1* u = static_cast<const KeroAddonUpdateV1*>(e->data);
        d = std::string(u->id) + " " + u->version;
        break;
    }
    case KEROSENE_EVENT_ADDON_STARTED:
    case KEROSENE_EVENT_ADDON_STOPPED: {
        const KeroAddonEventV1* a = static_cast<const KeroAddonEventV1*>(e->data);
        static const char* const why[] = {"switched off", "faulted", "waiting for what it needs", "gone"};
        d = e->data_size != sizeof *a ? std::string("WRONG DATA SIZE")
            : F("%s %s (%s)%s", a->name, a->version, a->id, e->type == KEROSENE_EVENT_ADDON_STOPPED ? (std::string(": ") + why[a->reason < 4 ? a->reason : 0]).c_str() : "");
        break;
    }
    case KEROSENE_EVENT_SERVICE_ADDED:
    case KEROSENE_EVENT_SERVICE_REMOVED: {
        const KeroServiceEventV1* v = static_cast<const KeroServiceEventV1*>(e->data);
        d = e->data_size != sizeof *v ? std::string("WRONG DATA SIZE")
            : F("%s, %s of %s", v->name, v->kind == KEROSENE_SERVICE_INTERFACE ? "an interface" : "a function", v->provider);
        break;
    }
    case KEROSENE_EVENT_WHEEL_ITEM_CHOSEN: d = weaponName(static_cast<const KeroWheelItemEventV1*>(e->data)->weapon); break;
    case KEROSENE_EVENT_PHONE_SELECT: {
        const KeroPhoneSelectEventV1* p = static_cast<const KeroPhoneSelectEventV1*>(e->data);
        d = F("%s, app %08X, item %08X", p->home ? "on the home screen" : "in an app", p->app, p->item);
        break;
    }
    case KEROSENE_EVENT_PED_DRESSED: d = "ped " + hex(static_cast<const KeroPedDressedEventV1*>(e->data)->ped[0]); break;
    default: break;
    }
    s.last = d;
    if (e->type >= KEROSENE_EVENT_PLAYER_SPAWNED && e->type != KEROSENE_EVENT_SERVICE_ADDED && e->type != KEROSENE_EVENT_SERVICE_REMOVED && (e->type != KEROSENE_EVENT_PED_DRESSED || s.count == 1))  // people on the street: too many to say, but for the first
        A->notify(C, (std::string("API Test: ") + eventName(int(e->type)) + ": " + d).c_str());
}

// ---- widgets ----------------------------------------------------------------------------------------------------------
void KEROSENE_CALL drawGallery(void*, const KeroHudFrameV1* f) {
    const float W = f->width, H = f->height;
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = 0x0B0F1AE8, b.fill_to = 0x1B2340E8, b.radius = 16, b.border = 0xFFFFFF50, b.border_width = 2;
    b.shadow = 0x000000A0, b.shadow_size = 20, b.shadow_y = 6;
    A->draw_box(C, 0, 0, W, H, &b);
    KeroTextStyleV1 title = KEROSENE_TEXT_STYLE(34, 0xFFFFFFFF);
    title.font = KEROSENE_FONT_PRICEDOWN;
    A->draw_text_ex(C, 20, 14, "API Test Gallery", &title);
    if (f->flags & KEROSENE_FRAME_EDITING) {
        ++g_galleryEdits;
        A->draw_text(C, W - 20, 24, "EDITING (FRAME_EDITING)", 18, 0xFFD040FF, KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_OUTLINE);
    }
    // Row 1: the eight fonts
    for (int i = 0; i < 8; ++i) {
        KeroTextStyleV1 s = KEROSENE_TEXT_STYLE(22, 0xFFFFFFFF);
        s.font = KeroFont(i);
        A->draw_text_ex(C, 20 + (i % 4) * (W - 40) / 4, 62.f + float(i / 4) * 30, F("Font %d: Ab12", i).c_str(), &s);
    }
    // Row 2: shapes
    const float y = 140;
    A->draw_rect(C, 20, y, 60, 40, 0xE04040FF);
    KeroBoxStyleV1 g;
    memset(&g, 0, sizeof g);
    g.size = sizeof g, g.fill = 0x40C0FFFF, g.fill_to = 0x4040FFFF, g.horizontal = 1, g.radius = 10, g.border = 0xFFFFFFFF, g.border_width = 2;
    A->draw_box(C, 95, y, 90, 40, &g);
    const float spin = float(f->time);
    float star[20];
    for (int i = 0; i < 10; ++i) {
        const float r = (i & 1) ? 9.f : 22.f, a = spin + float(i) * 0.6283f;
        star[2 * i] = 230 + r * sinf(a), star[2 * i + 1] = y + 20 - r * cosf(a);
    }
    A->draw_poly(C, star, 10, 0xFFD040FF);
    A->draw_circle(C, 290, y + 20, 20, 0, 0x60E080FF);
    A->draw_circle(C, 345, y + 20, 20, 5, 0xE060E0FF);
    const float speed = 0.5f + 0.5f * sinf(spin);
    A->draw_arc(C, 410, y + 24, 24, 7, -120, 120, 0xFFFFFF40);
    A->draw_arc(C, 410, y + 24, 24, 7, -120, -120 + 240 * speed, 0x40FF80FF);
    A->draw_arc(C, 470, y + 20, 20, 0, 0, 360 * speed, 0xFF8040FF);
    float wave[2 * 40];
    for (int i = 0; i < 40; ++i) wave[2 * i] = 510 + float(i) * 5, wave[2 * i + 1] = y + 20 + 14 * sinf(spin * 3 + float(i) * 0.4f);
    A->draw_lines(C, wave, 40, 3, 0x80C0FFFF, 0);
    A->draw_line(C, 720, y, 760, y + 40, 4, 0xFFFFFFFF);
    // Row 3: pictures, a glow, a round clip
    const float y3 = 200;
    if (g_live) A->draw_image(C, g_live, 20, y3, 120, 120, 1);
    if (g_bmp) A->draw_image(C, g_bmp, 155, y3, 120, 60, 1);
    if (g_bmp) A->draw_image(C, g_bmp, 155, y3 + 64, 120, 0, 0.5f);  // height from its shape, half see-through
    // The glow is of the BMP: ViceHook builds with createTextureFromPixels before the pull request's fix can't glow a
    // picture from pixels (it logs "could not decode texture" at each new frame of it).
    if (g_bmp) A->draw_image_glow(C, g_bmp, 290, y3, 120, 60, 0xFFC08080);
    A->clip_begin(C, 430, y3, 120, 120, 60);
    if (g_live) A->draw_image(C, g_live, 400 + 20 * sinf(spin), y3 - 20, 180, 180, 1);
    A->draw_text(C, 490, y3 + 60, "ROUND", 30, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE | KEROSENE_TEXT_OUTLINE);
    A->clip_end(C);
    // Text effects
    KeroTextStyleV1 w = KEROSENE_TEXT_STYLE(18, 0xFFFFFFFF);
    w.flags = KEROSENE_TEXT_WRAP, w.max_width = W - 600, w.max_lines = 4;
    A->draw_text_ex(C, 570, y3, "Wrapped text that keeps going so it has to break onto several lines, and the last one "
                                "gets cut with three dots because max_lines is four and this is longer than that.", &w);
    A->draw_text(C, 570, y3 + 100, "Shadow", 24, 0xFFFFFFFF, KEROSENE_TEXT_SHADOW);
    A->draw_text(C, 680, y3 + 100, "Outline", 24, 0x101010FF, KEROSENE_TEXT_OUTLINE);
    KeroTextStyleV1 el = KEROSENE_TEXT_STYLE(20, 0xC0C0C0FF);
    el.flags = KEROSENE_TEXT_ELLIPSIS, el.max_width = 300;
    A->draw_text_ex(C, 20, H - 40, F("%.0f x %.0f units, scale %.2f, window %.0f x %.0f, %.0f fps; this line is cut with an ellipsis", W, H,
                                     f->scale, f->window_width, f->window_height, f->dt > 0 ? 1 / f->dt : 0).c_str(), &el);
    A->draw_text(C, W - 20, H - 30, "UTF-8: \xC3\xA9 \xC3\xBC \xC3\xB1 \xE2\x82\xAC", 20, 0xFFFFFFFF, KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_MIDDLE);
}

void KEROSENE_CALL drawMarkers(void*, const KeroHudFrameV1* f) {
    float pos[4];
    if (A->get_player_position(C, pos) != KEROSENE_OK) return;
    struct M { float dx, dy, dz; const char* label; uint32_t c; } ms[] = {
        {0, 0, 1.2f, "You", 0x40FF80FF}, {0, 10, 0, "10 m north", 0xFFD040FF}, {10, 0, 0, "10 m east", 0x40C0FFFF},
        {-sinf(pos[3]) * 5, cosf(pos[3]) * 5, 0.5f, "5 m ahead", 0xFF6060FF}};
    for (const M& m : ms) {
        const float w[3] = {pos[0] + m.dx, pos[1] + m.dy, pos[2] + m.dz};
        float xy[2];
        if (A->world_to_screen(C, w, xy) != KEROSENE_OK) continue;
        const float d[8] = {xy[0], xy[1] - 12, xy[0] + 9, xy[1], xy[0], xy[1] + 12, xy[0] - 9, xy[1]};
        A->draw_poly(C, d, 4, m.c);
        A->draw_text(C, xy[0], xy[1] - 18, m.label, 20, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_BOTTOM | KEROSENE_TEXT_OUTLINE);
    }
    A->draw_text(C, f->width / 2, 40, "API Test: World Markers (a FULLSCREEN widget)", 20, 0xFFFFFFC0, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_SHADOW);
}

void KEROSENE_CALL drawClick(void*, const KeroHudFrameV1* f) {
    float xy[2];
    const bool over = A->mouse_in_hud(C, g_click, xy) == 1;
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = over ? 0x3060C0F0 : 0x203040E0, b.radius = 12, b.border = over ? 0xFFFFFFFF : 0xFFFFFF60, b.border_width = 2;
    A->draw_box(C, 0, 0, f->width, f->height, &b);
    A->draw_text(C, f->width / 2, f->height / 2 - 12, "Click Me", 28, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
    A->draw_text(C, f->width / 2, f->height / 2 + 18, over ? F("pointer at %.0f, %.0f; %d clicks", xy[0], xy[1], g_clicks).c_str()
                                                           : F("%d clicks", g_clicks).c_str(), 18, 0xC0C0C0FF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
}

std::string padLine() {
    KeroPadStateV1 p;
    memset(&p, 0, sizeof p);
    p.size = sizeof p;
    if (A->pad_state(C, &p) != KEROSENE_OK || !p.connected) return "no pad";
    static const char* kinds[] = {"?", "Xbox", "PlayStation", "Nintendo"};
    char btn[40] = "";
    if (p.buttons) A->input_name(C, 0, 0, p.buttons & 0xFFFF, btn, sizeof btn);
    return F("%s%s: %s L %.2f,%.2f R %.2f,%.2f LT %.2f RT %.2f", kinds[p.kind & 3], p.in_use ? " (in use)" : "", p.buttons ? btn : "-",
             p.left_x, p.left_y, p.right_x, p.right_y, p.left_trigger, p.right_trigger);
}
std::string mouseLine() {
    KeroMouseStateV1 m;
    memset(&m, 0, sizeof m);
    m.size = sizeof m;
    if (A->mouse_state(C, &m) != KEROSENE_OK) return "the game isn't in front";
    return F("%.3f, %.3f, moved %.0f,%.0f, buttons %u, wheel %.0f", m.x, m.y, m.dx, m.dy, m.buttons, g_wheel);
}
std::string modsLine() {
    const uint32_t m = A->key_modifiers(C);
    return m ? F("%s%s%s", m & KEROSENE_MOD_CTRL ? "Ctrl " : "", m & KEROSENE_MOD_ALT ? "Alt " : "", m & KEROSENE_MOD_SHIFT ? "Shift" : "") : "none";
}
std::string captureLine() {
    if (g_now < g_captureUntil) return F("keeping 0x%x (took 0x%x), %.0f s left: Esc stops", g_captureWhat, g_captureGot, g_captureUntil - g_now);
    if (g_now < g_blockUntil) return F("blocking W (%s), %.0f s left", g_blockResult == KEROSENE_OK ? "per key" : "this setup can't", g_blockUntil - g_now);
    return "off";
}
void KEROSENE_CALL drawInput(void*, const KeroHudFrameV1* f) {
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = 0x000000B0, b.radius = 8;
    A->draw_box(C, 0, 0, f->width, f->height, &b);
    const std::string lines[] = {"Last key: " + g_lastKey, "Held: " + modsLine(), "Typed: " + g_typed, "Pad: " + padLine(),
                                 "Mouse: " + mouseLine(), "Keeping from the game: " + captureLine(),
                                 F("Test Hotkey: down %d up %d repeat %d", g_hkDown, g_hkUp, g_hkRepeat)};
    KeroTextStyleV1 s = KEROSENE_TEXT_STYLE(18, 0xFFFFFFFF);
    s.flags = KEROSENE_TEXT_ELLIPSIS, s.max_width = f->width - 20;
    float y = 10;
    for (const std::string& l : lines) A->draw_text_ex(C, 10, y, l.c_str(), &s), y += 24;
}

uint32_t g_rng = 12345;
uint32_t rnd() { g_rng = g_rng * 1664525u + 1013904223u; return g_rng >> 8; }
void KEROSENE_CALL drawStress(void*, const KeroHudFrameV1* f) {
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = 0x000000A0;
    A->draw_box(C, 0, 0, f->width, f->height, &b);
    g_rng = 12345;
    for (int i = 0; i < g_stressShapes; ++i) {
        const float x = float(rnd() % 580), y = float(rnd() % 330) + 40;
        switch (i % 4) {
        case 0: A->draw_rect(C, x, y, 8, 8, 0x800000FF | (rnd() << 8)); break;
        case 1: A->draw_circle(C, x, y, 5, 0, 0x008000FF | (rnd() << 8)); break;
        case 2: A->draw_line(C, x, y, x + 12, y + 7, 2, 0x000080FF | (rnd() << 8)); break;
        default: { const float t[6] = {x, y, x + 10, y, x + 5, y + 9}; A->draw_poly(C, t, 3, 0x808080FF | (rnd() << 8)); }
        }
    }
    for (int i = 0; i < g_stressTexts; ++i) A->draw_text(C, float(rnd() % 520), float(rnd() % 320) + 40, "text", 14, 0xFFFFFFC0, 0);
    double sum = 0, worst = 0;
    for (double d : g_dts) sum += d, worst = d > worst ? d : worst;
    A->draw_text(C, 10, 8, F("%d shapes, %d texts: %.1f ms a frame on average, %.1f worst (last second)", g_stressShapes, g_stressTexts,
                             g_dts.empty() ? 0 : 1000 * sum / double(g_dts.size()), 1000 * worst).c_str(), 18, 0xFFFF80FF, KEROSENE_TEXT_SHADOW);
}

void KEROSENE_CALL drawDemand(void*, const KeroHudFrameV1* f) {
    ++g_demandDraws;
    KeroBoxStyleV1 b;
    memset(&b, 0, sizeof b);
    b.size = sizeof b, b.fill = 0x402060E0, b.radius = 10;
    A->draw_box(C, 0, 0, f->width, f->height, &b);
    A->draw_text(C, f->width / 2, f->height / 2, F("On demand: value %d, drawn %d times", g_demandValue, g_demandDraws).c_str(), 20,
                 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
}

void makeLivePicture(double t) {  // a moving plasma, g_liveSize a side
    const int n = g_liveSize;
    g_livePx.resize(size_t(n) * size_t(n));
    for (int y = 0; y < n; ++y)
        for (int x = 0; x < n; ++x) {
            const float fx = float(x) / float(n), fy = float(y) / float(n), tt = float(t);
            const float v = sinf(fx * 10 + tt) + sinf(fy * 8 - tt * 1.3f) + sinf((fx + fy) * 6 + tt * 0.7f);
            const uint32_t r = uint32_t(127 + 127 * sinf(v)), g = uint32_t(127 + 127 * sinf(v + 2.1f)), bl = uint32_t(127 + 127 * sinf(v + 4.2f));
            g_livePx[size_t(y) * size_t(n) + size_t(x)] = r << 24 | g << 16 | bl << 8 | 0xFF;
        }
}

// ---- the tick ---------------------------------------------------------------------------------------------------------
void KEROSENE_CALL onTick(void*, double dt) {
    g_now += dt, ++g_frame;
    if (g_crash) crashNow();  // every tick: Kerosene's Fault Limit says how many it takes
    g_dts.push_back(dt);
    double total = 0;
    for (double d : g_dts) total += d;
    while (g_dts.size() > 2 && total > 1.0) total -= g_dts.front(), g_dts.pop_front();
    stepRun();
    stepCompare();
    stepPlate();
    stepShow(dt);
    describeRows();

    // Live picture: 10 times a second (every frame while the stress row asks for a big one).
    static double lastPic = 0;
    if (g_live && (g_galleryOn || g_stressOn) && (g_now - lastPic > 0.1 || g_liveSize >= 512)) {
        lastPic = g_now;
        makeLivePicture(g_now);
        A->texture_update(C, g_live, uint32_t(g_liveSize), uint32_t(g_liveSize), g_livePx.data());
    }

    // Input readouts
    for (uint32_t vk = 1; vk < 255; ++vk)
        if (A->key_state(C, vk) & KEROSENE_INPUT_PRESSED) {
            char n[48];
            A->input_name(C, vk, 0, 0, n, sizeof n);
            g_lastKey = F("%s (0x%02X)", *n ? n : "?", vk);
        }
    char typed[64];
    if (A->text_typed(C, typed, sizeof typed)) {
        g_typed += typed;
        if (g_typed.size() > 60) g_typed.erase(0, g_typed.size() - 60);
    }
    if (A->key_state(C, 0x08) & (KEROSENE_INPUT_PRESSED | KEROSENE_INPUT_REPEATED)) {  // Backspace (a whole UTF-8 character)
        while (!g_typed.empty() && (uint8_t(g_typed.back()) & 0xC0) == 0x80) g_typed.pop_back();
        if (!g_typed.empty()) g_typed.pop_back();
    }
    KeroMouseStateV1 m;
    memset(&m, 0, sizeof m);
    m.size = sizeof m;
    if (A->mouse_state(C, &m) == KEROSENE_OK) {
        g_wheel += m.wheel;
        if (g_clickOn && (m.pressed & KEROSENE_MOUSE_LEFT) && A->mouse_in_hud(C, g_click, nullptr) == 1) ++g_clicks;
    }
    if (g_now < g_captureUntil) {
        g_captureGot = A->input_capture(C, g_captureWhat);
        if (A->key_state(C, 0x1B) & KEROSENE_INPUT_PRESSED) g_captureUntil = 0;
    }
    if (g_now < g_blockUntil) g_blockResult = A->block_key(C, 'W');
    if (A->hotkey_state(C, g_hkPolled) & KEROSENE_INPUT_PRESSED) ++g_hkPolledN;

    // Stress
    if (g_now < g_floodUntil)
        for (int i = 0; i < 100000; ++i) {
            const int32_t r = A->emit_event(C, "apitest.stress", "{\"x\":1}");
            if (r == KEROSENE_QUEUE_FULL) { ++g_floodFull; break; }
            ++g_floodSent;
        }
    if (g_now < g_hkChurnUntil)
        for (int i = 0; i < 10; ++i) {
            KeroHotkeyDescV1 d = hkDesc("churn", 0, 0, 0, 0, nullptr);
            const KeroHotkey h = A->register_hotkey(C, &d);
            h ? ++g_churned : ++g_churnFailed;
            A->hotkey_remove(C, h);
        }
    if (g_now < g_hudChurnUntil) {
        KeroHudDescV1 d = hudDesc("churn", drawNothing);
        const KeroHud h = A->hud_create(C, &d);
        h ? ++g_churned : ++g_churnFailed;
        A->hud_remove(C, h);
    }
    if (g_now < g_texChurnUntil)
        for (int i = 0; i < 10; ++i) {
            const uint32_t px[4] = {0xFF0000FF, 0x00FF00FF, 0x0000FFFF, 0xFFFFFFFF};
            const KeroTexture t = A->texture_create(C, 2, 2, px);
            t ? ++g_churned : ++g_churnFailed;
            A->texture_release(C, t);
        }
}

// ---- hotkey callbacks -------------------------------------------------------------------------------------------------
void KEROSENE_CALL onVehicleKey(void*, KeroHotkey, uint32_t e) { if (e == KEROSENE_HOTKEY_DOWN) ++g_hkVehicleN, A->notify(C, "API Test: the In a Vehicle hotkey"); }
void KEROSENE_CALL onFootKey(void*, KeroHotkey, uint32_t e) { if (e == KEROSENE_HOTKEY_DOWN) ++g_hkFootN, A->notify(C, "API Test: the On Foot hotkey"); }
void KEROSENE_CALL onOffKey(void*, KeroHotkey, uint32_t e) { if (e == KEROSENE_HOTKEY_DOWN) ++g_hkOffN, A->notify(C, "API Test: the Off by Default hotkey"); }
void KEROSENE_CALL onInMenuKey(void*, KeroHotkey, uint32_t e) { if (e == KEROSENE_HOTKEY_DOWN) ++g_hkInMenuN, A->notify(C, "API Test: the In the Menu Too hotkey"); }

// ---- pages ------------------------------------------------------------------------------------------------------------
#define INFO_ROW(page, label, desc, expr) \
    A->add_info(C, page, label, desc, [](void*, char* out, uint32_t cap) { putText(out, cap, (expr)); }, nullptr)

void buildPages() {
    g_main = A->menu_create(C, "API Test");
    g_failPage = A->menu_create(C, "API Test: Failures");
    g_eventsPage = A->menu_create(C, "API Test: Game Events");
    g_hudPage = A->menu_create(C, "API Test: Drawing");
    g_inputPage = A->menu_create(C, "API Test: Hotkeys and Input");
    g_namedPage = A->menu_create(C, "API Test: Named Events");
    g_stressPage = A->menu_create(C, "API Test: Stress");
    g_workshopPage = A->menu_create(C, "API Test: Workshop");
    g_scratch = A->menu_create(C, "API Test: Scratch");
    A->menu_set_visible(C, g_scratch, 0);
    g_servicesPage = A->menu_create(C, "API Test: Services");
    g_undoPage = A->menu_create(C, "API Test: Undo Test");
    g_limitsPage = A->menu_create(C, "API Test: Limits Test");
    g_featuresPage = A->menu_create(C, "API Test: What Works Here");
    g_carsPage = A->menu_create(C, "API Test: Cars and Markers");
    g_messagesPage = A->menu_create(C, "API Test: Game Messages");
    g_worldPage = A->menu_create(C, "API Test: Sound, World and Picture");

    // Main
    A->add_header(C, g_main, "Automatic");
    g_runItem = A->add_action(C, g_main, "Run All Automatic Tests", "Every call with good and bad arguments, the limits, JSON, events "
                              "with the partner addon and drawing in a widget. Takes a few seconds; writes results.txt.",
                              [](void*) { runAll(); }, nullptr);
    INFO_ROW(g_main, "Result", "The last run. Every check, with what it got, is in results.txt in Kerosene\\addons\\kerosene.apitest\\.",
             g_stage != IDLE && g_stage != DONE ? std::string("running...") : g_lastRun);
    A->add_link(C, g_main, "Failures", "What failed in the last run, one row each.", g_failPage);
    A->add_action(C, g_main, "Save Results Now", "Writes results.txt again, with what you've done by hand so far.",
                  [](void*) { writeResults(); A->notify(C, "API Test: results.txt saved"); }, nullptr);
    INFO_ROW(g_main, "Partner Addon", "APITestPartner.asi answers named events. Install it next to APITest.asi.",
             g_partner ? std::string("answering") : std::string("not heard from yet (run the tests)"));
    A->add_header(C, g_main, "By hand");
    A->add_link(C, g_main, "Game Events", "Die, get in a car, get a wanted level...: each one ticks off as it arrives.", g_eventsPage);
    A->add_link(C, g_main, "Drawing", "Widgets with every drawing call, world markers, a clickable widget.", g_hudPage);
    A->add_link(C, g_main, "Hotkeys and Input", "Hotkeys of every kind, and live keys, typing, pad and mouse.", g_inputPage);
    A->add_link(C, g_main, "Named Events", "Every named event heard (other addons, plugins, Lua mods), and sending some.", g_namedPage);
    A->add_link(C, g_main, "Stress", "Thousands of shapes a frame, event floods, churning hotkeys, widgets and pictures.", g_stressPage);
    A->add_link(C, g_main, "Workshop", "get_workshop_info and open_workshop_page.", g_workshopPage);
    A->add_link(C, g_main, "Services", "What addons offer and need, the partner's services, and addons and services coming and going.", g_servicesPage);
    A->add_link(C, g_main, "What Works Here", "Every name has_feature knows, and its answer on this PC.", g_featuresPage);
    A->add_link(C, g_main, "Cars and Markers", "Real handling, plates, traffic that stops for a siren, and markers on the game's map.", g_carsPage);
    A->add_link(C, g_main, "Game Messages", "The game's own messages: objective, hint, subtitle, notice, button prompt and pop-up. Do they show, and do they go?", g_messagesPage);
    A->add_link(C, g_main, "Sound, World and Picture", "Sounds in the world, a radio station, everything that's loaded, and the picture's light and color.", g_worldPage);
    A->add_link(C, g_main, "Undo Test", "Changes one of everything in the game, then you stop the addon: does the game go back to normal?", g_undoPage);
    A->add_link(C, g_main, "Limits Test", "Asks for more than its share of bones, phone tiles, text labels and cars: does it get a clean no?", g_limitsPage);
    if (KEROSENE_API_HAS(A, phone_is_open)) buildBodiesPage(), buildClothesPage(), buildValuesPage(), buildPhonePage();
    buildWeaponsPages();
    showFailures();

    // What Works Here
    if (!KEROSENE_API_HAS(A, has_feature)) {
        A->add_info(C, g_featuresPage, "Not in This Kerosene", "has_feature needs Kerosene 0.15.0.", nullptr, nullptr);
    } else {
        INFO_ROW(g_featuresPage, "Has Feature Says", "What an addon gets when it asks. No until this Kerosene has the calls.", countAnswers(false));
        INFO_ROW(g_featuresPage, "ViceHook Says", "The other half: what the answers will be once the calls are in Kerosene.", U ? countAnswers(true) : "needs Kerosene 0.15.0");
        for (const FeatureRow& r : kFeatures) {
            if (r.group) A->add_header(C, g_featuresPage, r.group);
            A->add_info(C, g_featuresPage, r.name, r.calls, [](void* u, char* out, uint32_t cap) { putText(out, cap, featureLine(static_cast<const char*>(u))); }, const_cast<char*>(r.name));
        }
    }

    // Cars and Markers
    if (!U) {
        A->add_info(C, g_carsPage, "Not in This Kerosene", "Changing cars and adding map markers needs Kerosene 0.15.0.", nullptr, nullptr);
    } else {
        A->add_header(C, g_carsPage, "Handling");
        A->add_action(C, g_carsPage, "Weak Brakes, Little Steering", "The car you're in, or the nearest: brakes and handbrake x0.2, steering x0.4.", carsWeak, nullptr);
        A->add_action(C, g_carsPage, "Heavy, Little Grip", "The car you're in, or the nearest: weight x3, grip x0.4.", carsHeavy, nullptr);
        A->add_action(C, g_carsPage, "Low Gears", "The car you're in, or the nearest: every forward gear x0.6. It should gain speed slower.", carsGears, nullptr);
        g_sirenRow = A->add_toggle(C, g_carsPage, "Traffic Stops for This Car", "Cars ahead should stop for it, as for a siren. No sound or light. Off goes for the same car, even if you're in another one by then.", 0, carsSiren, nullptr);
        A->add_action(C, g_carsPage, "Put the Car Back", "Takes back the handling and the siren traffic, on each car changed here.", carsBack, nullptr);
        INFO_ROW(g_carsPage, "Weight and Grip", "What the car you're in, or the nearest, has now. \"?\": it can't be read.", thisCar(0));
        INFO_ROW(g_carsPage, "Brakes and Steering", "What the car you're in, or the nearest, has now. \"?\": it can't be read.", thisCar(1));
        INFO_ROW(g_carsPage, "First Gear", "What the car you're in, or the nearest, has now. \"?\": it can't be read.", thisCar(2));
        A->add_header(C, g_carsPage, "Plates");
        A->add_action(C, g_carsPage, "New Car with a Plate", "Makes a car 8 m ahead of you with the plate \"API  001\". Two seconds later it tries \"TOO LATE\", which must be refused.", plateNew, nullptr);
        INFO_ROW(g_carsPage, "Its Plate", "Read 2 seconds after the car is made.", g_plateLine);
        A->add_action(C, g_carsPage, "Delete That Car", "The car made here. A marker on it should go within about a second. Do this before Insert: a reload leaves it standing.", plateDelete, nullptr);
        A->add_header(C, g_carsPage, "Map markers");
        A->add_action(C, g_carsPage, "Put Four Markers Around Me", "60 m from you: north a green pin, east a blue dot, south a pink dot, west a gold bank.", markersAround, nullptr);
        A->add_action(C, g_carsPage, "Put One on the Car", "An orange car icon on the car you're in, or the nearest. It should move along.", markerOnCar, nullptr);
        A->add_action(C, g_carsPage, "Next Look", "The bank and the car icon get the next of 5 icons and colors, then size 2. It isn't known if the size shows.", markersLook, nullptr);
        A->add_action(C, g_carsPage, "Move Them", "The four around you, 60 m further out.", markersMove, nullptr);
        A->add_action(C, g_carsPage, "Remove the Markers", "All that this page put on the map.", markersRemove, nullptr);
        INFO_ROW(g_carsPage, "Markers", "How many from this page are on.", ([] { const int n = markersOn(); return n ? F("%d on", n) : std::string("none"); }()));
    }

    // Game Messages
    if (!hasMessages()) {
        A->add_info(C, g_messagesPage, "Not in This Kerosene", "The game's own messages need Kerosene 0.15.0.", nullptr, nullptr);
    } else {
        A->add_action(C, g_messagesPage, "Show Them All", "Closes the menu and shows ten numbered messages, one after the other, about a minute. Press the button when one asks, and answer the question at "
                      "the end. To stop early, open this menu again and press Take Them Down.", messagesShow, nullptr);
        g_showRow = INFO_ROW(g_messagesPage, "Result", kShowHelp, firstWords(showLine()));
        A->add_action(C, g_messagesPage, "Put Them All Up", "An objective, a hint, a subtitle, a notice and a button prompt. Close the menu to look: the notice may come after the hint. Then press Take Them Down, or Insert to reload: either way all of them must go.", messagesPut, nullptr);
        A->add_action(C, g_messagesPage, "Take Them Down", "Takes down everything this page shows, the way Kerosene does when an addon stops. It stops Show Them All too.", messagesDown, nullptr);
        g_leftRow = INFO_ROW(g_messagesPage, "Left", kLeftHelp, firstWords(leftLine()));
    }

    // Sound, World and Picture
    if (!hasNewCalls()) {
        A->add_info(C, g_worldPage, "Not in This Kerosene", "Sounds, radio stations, the whole world and the picture need Kerosene 0.15.0.", nullptr, nullptr);
    } else {
        A->add_action(C, g_worldPage, "Take It All Away", "Everything this page has on, in one go.", worldAway, nullptr);
        A->add_header(C, g_worldPage, "Sound");
        A->add_action(C, g_worldPage, "Play a Tone Here", "A soft tone where you stand. Walk away: it gets quieter, and is gone 30 m on.", tonePlay, nullptr);
        A->add_action(C, g_worldPage, "Put a Tone on the Car", "On the car you're in, or the nearest. It should move along with it.", toneOnCar, nullptr);
        A->add_action(C, g_worldPage, "Stop the Tones", "Both of them.", tonesStop, nullptr);
        INFO_ROW(g_worldPage, "Tones", "What plays now.", g_liveTones.get(readTones));
        A->add_header(C, g_worldPage, "Radio");
        A->add_action(C, g_worldPage, "Add a Radio Station", "API Test Wheel FM. Then get in a car and pick it on the radio wheel. It plays the songs in Kerosene\\addons\\kerosene.apitest\\radio, or a tone when "
                      "that folder isn't there.", stationAdd, nullptr);
        A->add_action(C, g_worldPage, "Tune the Car to It", "The same station, without the wheel.", stationTune, nullptr);
        A->add_action(C, g_worldPage, "Give the Radio Back", "The car gets its own station again.", stationBack, nullptr);
        A->add_action(C, g_worldPage, "Remove the Station", "It goes from the wheel too.", stationRemove, nullptr);
        INFO_ROW(g_worldPage, "The Radio Is On", "The station of the car you're in, also with the radio off.", g_liveRadio.get(readRadio));
        A->add_header(C, g_worldPage, "The whole world");
        INFO_ROW(g_worldPage, "Loaded Now", "What the game has loaded and has a handle for, near and far, whoever made it. -1: it can't be read now.", g_liveWorld.get(readWorld));
        INFO_ROW(g_worldPage, "The Car Belongs To", "The car you're in, or the nearest. One that Kerosene made says kerosene.", g_liveOwner.get(readOwner));
        A->add_action(C, g_worldPage, "Mark It as Mine", "Other mods can then see that API Test needs that car.", ownCar, &g_main);
        A->add_action(C, g_worldPage, "Take the Mark Off", "Nobody's again.", ownCar, nullptr);
        INFO_ROW(g_worldPage, "I Can Still Spawn", "How many more of each kind this addon may make now.", g_liveBudget.get(readBudget));
        A->add_header(C, g_worldPage, "Picture");
        A->add_action(C, g_worldPage, "Brighter", "The exposure up by one: about twice as bright. Each press adds one.", [](void*) { pictureTo(KEROSENE_PICTURE_EXPOSURE, 1, 1); }, nullptr);
        A->add_action(C, g_worldPage, "Darker", "The exposure down by one: about half as bright.", [](void*) { pictureTo(KEROSENE_PICTURE_EXPOSURE, -1, 1); }, nullptr);
        A->add_action(C, g_worldPage, "Weak Sun", "The sunlight at a fifth of what it is, each press. You see it best outside on a clear day.", [](void*) { pictureTo(KEROSENE_PICTURE_SUNLIGHT, 0, 0.2f); }, nullptr);
        A->add_list(C, g_worldPage, "Look", "Which of the game's own looks to put on. The game may not have them all: Picture Now tells.", kPresets, 4, g_lookPick, pictureLook, nullptr);
        A->add_action(C, g_worldPage, "Put the Look On", "It fades in over 2 seconds.", pictureLookOn, nullptr);
        A->add_action(C, g_worldPage, "Picture Back to Normal", "Everything of this page's picture part.", pictureBack, nullptr);
        INFO_ROW(g_worldPage, "Picture Now", "What the game has in this moment.", g_livePicture.get(readPicture));
    }

    // Undo Test
    if (!U) {
        A->add_info(C, g_undoPage, "Not in This Kerosene", "The undo test needs Kerosene 0.15.0.", nullptr, nullptr);
    } else {
        A->add_action(C, g_undoPage, "Change One of Everything", "Be in a car, or next to one. A pin on the map where you stand and a dot on the car, a "
                      "soft tone, a radio station (tuned if you're in the car), a big head, a bent left arm, a darker, greenish picture, and a heavy "
                      "car with little grip, weak brakes, little steering and a low first gear. Traffic should stop for it.", undoChange, nullptr);
        INFO_ROW(g_undoPage, "What Is On Now", "What Kerosene has to undo for this addon.", ([] {
            const std::string on = undoReport();
            if (on.empty()) return std::string("nothing");
            int n = 0;
            for (int k = 0; k < UNDOTEST_KINDS; ++k) n += U->count(C, k);
            const UndoTestKey e = exposureKey();
            const bool under = !U->on_top(C, &e) && !partnerHasOn().empty();
            return F("%d changes%s: ", n, under ? ", under the partner's" : "") + on;  // first what matters: a row's text is cut at 128 characters
        }()));
        INFO_ROW(g_undoPage, "Couldn't Change", "What the last press couldn't change, and why.", g_undoMissing);
        A->add_header(C, g_undoPage, "Two addons, the same things");
        A->add_action(C, g_undoPage, "Partner Changes the Same Things", "A second test addon, not a player, changes the same things after you: its values win. A small head, the arm the other way, a "
                      "light car with a lot of grip, strong brakes and more steering, a brighter picture, a higher tone and its own two markers.", undoPartner, nullptr);
        A->add_action(C, g_undoPage, "Stop the Partner's Changes", "Yours should come back: the big head, the heavy car, the dark picture.", undoPartnerStop, nullptr);
        INFO_ROW(g_undoPage, "The Partner Has On", "", ([] { const std::string on = partnerHasOn(); return on.empty() ? std::string("nothing") : on; }()));
        A->add_header(C, g_undoPage, "Stop it, and look");
        A->add_info(C, g_undoPage, "Switch API Test Off", "The real test. Everything should be normal at once. Switch it on again, and Is the Game Back says what it found.",
                    [](void*, char* out, uint32_t cap) { putText(out, cap, "Settings > Advanced > Addon Settings"); }, nullptr);
        A->add_action(C, g_undoPage, "Undo It Myself", "The addon undoes its own changes and keeps running. The partner's stay on.", undoMine, nullptr);
        A->add_action(C, g_undoPage, "Crash Me", "Crashes on purpose until Kerosene switches this addon off, and its changes with it. After, switch it on "
                      "again in Settings > Advanced > Addon Settings.", undoCrash, nullptr);
        INFO_ROW(g_undoPage, "Is the Game Back?", "Compared with before the change: the car, the brightness, the look, the radio and the tone. Your head and arm, "
                 "the map and the traffic can't be read: look at them.", g_compareText);
    }

    // Limits Test
    if (!U) {
        A->add_info(C, g_limitsPage, "Not in This Kerosene", "The limits test needs Kerosene 0.15.0.", nullptr, nullptr);
    } else {
        A->add_action(C, g_limitsPage, "Ask for Too Much", "Takes bones, phone tiles and text labels until Kerosene says no. You don't see it, except that "
                      "the phone's home screen gets a few more camera tiles.", limitsAsk, nullptr);
        INFO_ROW(g_limitsPage, "Bones", "What happened.", g_took[UNDOTEST_SHARE_BONES].line);
        INFO_ROW(g_limitsPage, "Phone Tiles", "What happened.", g_took[UNDOTEST_SHARE_TILES].line);
        INFO_ROW(g_limitsPage, "Text Labels", "What happened.", g_took[UNDOTEST_SHARE_LABELS].line);
        A->add_action(C, g_limitsPage, "Does the Partner Get Some?", "While this addon holds all of its own, the partner asks for one of each, and gives it back.", limitsPartner, nullptr);
        INFO_ROW(g_limitsPage, "The Partner", "What happened.", g_partnerGot);
        A->add_action(C, g_limitsPage, "Spawn Cars Until Refused", "Stand on foot with an empty road or lot in front of you. First set Settings > Advanced > Addon Settings > Limits > "
                      "Vehicles Per Addon to 3.", limitsCars, nullptr);
        INFO_ROW(g_limitsPage, "Cars", "What happened.", g_carsText);
        A->add_action(C, g_limitsPage, "Give It All Back", "The bones, tiles, labels and cars this page took.", limitsBack, nullptr);
        INFO_ROW(g_limitsPage, "This Addon Has", "The same numbers are in Settings > Advanced > Addon Settings > Shared Limits.", limitsHeld());
    }

    // Services: live readouts, calls to make, and the four events as they arrive
    INFO_ROW(g_servicesPage, "Services Offered", "kerosene.services: every function and interface addons publish.",
             [] { std::string r; callFor("kerosene.services", nullptr, &r); return jget(r.c_str(), "services.#") + " (ours: 4 and an interface)"; }());
    INFO_ROW(g_servicesPage, "Addons", "kerosene.addons: every addon Kerosene knows, running or not.",
             [] { std::string r; callFor("kerosene.addons", nullptr, &r); return jget(r.c_str(), "addons.#") + " known"; }());
    INFO_ROW(g_servicesPage, "Partner", "has_addon(\"" AT_PARTNER_ID " >= 1.0\"): API Test would like it, and runs without it.",
             A->has_addon(C, AT_PARTNER_ID " >= 1.0") ? std::string("running") : std::string("not running"));
    A->add_action(C, g_servicesPage, "Call the Partner: 2 + 40", "apitest.partner.add {\"a\":2,\"b\":40}.", [](void*) {
        std::string r;
        const int32_t k = callFor("apitest.partner.add", "{\"a\":2,\"b\":40}", &r);
        A->notify(C, F("API Test: apitest.partner.add answered %d: %s", k, r.c_str()).c_str());
    }, nullptr);
    A->add_action(C, g_servicesPage, "Partner: Publish or Take Away a Service", "apitest.partner.toggle: watch Service Added and Removed tick below.", [](void*) {
        static bool on = false;
        on = !on;
        std::string r;
        callFor("apitest.partner.toggle", on ? "{\"on\":true}" : "{\"on\":false}", &r);
        A->notify(C, F("API Test: apitest.partner.temp %s (%s)", on ? "published" : "taken away", r.c_str()).c_str());
    }, nullptr);
    A->add_header(C, g_servicesPage, "Switch API Test Partner off and on (Settings > Advanced > Addon Settings)");
    struct SRow { int type; const char* label; const char* how; };
    const SRow svcRows[] = {
        {KEROSENE_EVENT_ADDON_STOPPED, "Another Addon Stopped", "Switch the partner off: it comes at once. API Test keeps running (the partner is optional)."},
        {KEROSENE_EVENT_SERVICE_REMOVED, "A Service Removed", "With it, each of its services, at once."},
        {KEROSENE_EVENT_ADDON_STARTED, "Another Addon Started", "Switch it back on: on the next frame."},
        {KEROSENE_EVENT_SERVICE_ADDED, "A Service Added", "Its services, published in its init."},
    };
    for (const SRow& r : svcRows) {
        A->subscribe(C, uint32_t(r.type), onEvent, nullptr);
        A->add_info(C, g_servicesPage, r.label, r.how, [](void* u, char* out, uint32_t cap) { putText(out, cap, seenLine(int(intptr_t(u)))); },
                    reinterpret_cast<void*>(intptr_t(r.type)));
    }

    // Game events: one row each, "not yet" until it arrives.
    struct Row { int type; const char* label; const char* how; };
    const Row rows[] = {
        {KEROSENE_EVENT_PLAYER_DIED, "Die", "Any way you like."},
        {KEROSENE_EVENT_PLAYER_SPAWNED, "Respawn (or Change Model)", "After dying, or a new player ped."},
        {KEROSENE_EVENT_VEHICLE_ENTERED, "Get Into a Vehicle", "Driver's seat, then try a passenger seat."},
        {KEROSENE_EVENT_VEHICLE_EXITED, "Get Out of It", "It should name the same vehicle."},
        {KEROSENE_EVENT_WANTED_CHANGED, "Get a Wanted Level, Then Lose It", "Each change of stars."},
        {KEROSENE_EVENT_MISSION_STARTED, "Start a Story Mission", "Turn on Listen for Story Missions first. Game build 1.0.2.1 and ViceHook 0.14.1 or later."},
        {KEROSENE_EVENT_MISSION_ENDED, "End It (Pass or Fail)", "Turn on Listen for Story Missions first."},
        {KEROSENE_EVENT_SAVE_STARTED, "Autosave Started", "Wait for a free-roam autosave (not a pause-menu save)."},
        {KEROSENE_EVENT_SAVE_DONE, "Autosave Done", ""},
        {KEROSENE_EVENT_MENU_OPENED, "Menu Opened", "Kerosene's own."},
        {KEROSENE_EVENT_MENU_CLOSED, "Menu Closed", ""},
        {KEROSENE_EVENT_TELEPORTED, "Teleport", "Teleport > Locations."},
        {KEROSENE_EVENT_ENTITY_SPAWNED, "Spawn a Vehicle or Ped", "With Kerosene's spawners."},
        {KEROSENE_EVENT_PLAYER_MODEL_CHANGED, "Change Model", "Peds > change model."},
        {KEROSENE_EVENT_EFFECTS_OFF, "Turn Everything Off", "Settings."},
        {KEROSENE_EVENT_DATA_RELOADED, "Reload Data Files", "Settings."},
        {KEROSENE_EVENT_CLEAN_MODE_CHANGED, "Clean Recording Mode", "Switch it on and off."},
        {KEROSENE_EVENT_ADDON_UPDATE_READY, "An Addon Update Is Ready", "Only when the Workshop updates an addon."},
        {KEROSENE_EVENT_WHEEL_ITEM_CHOSEN, "Take a Wheel Weapon", "First Weapons > Lend Me a Weapon. Then take another weapon in hand, and that one again."},
        {KEROSENE_EVENT_PHONE_SELECT, "Choose Something on the Phone", "Open an app, or choose something in one."},
        {KEROSENE_EVENT_PED_DRESSED, "Somebody Gets Dressed", "Comes by itself as people turn up on the street."},
    };
    A->add_header(C, g_eventsPage, "Do each, then come back: it says what arrived");
    // Story missions only while asked: ViceHook finds them by searching the game's script heaps, a hitch every few seconds
    // (and never on ViceHook 0.14.0, where listening for them made the game stutter).
    A->add_toggle(C, g_eventsPage, "Listen for Story Missions", "Off by default: ViceHook 0.14.1 and later find missions by searching "
                  "the game's scripts, a short hitch every few seconds while anyone listens. 0.14.0 never sends them.", 0, [](void*, int32_t v) {
        static int32_t subs[2] = {0, 0};
        if (v && !subs[0]) subs[0] = A->subscribe(C, KEROSENE_EVENT_MISSION_STARTED, onEvent, nullptr), subs[1] = A->subscribe(C, KEROSENE_EVENT_MISSION_ENDED, onEvent, nullptr);
        if (!v && subs[0]) A->unsubscribe(C, subs[0]), A->unsubscribe(C, subs[1]), subs[0] = subs[1] = 0;
    }, nullptr);
    for (const Row& r : rows) {
        if (r.type != KEROSENE_EVENT_MISSION_STARTED && r.type != KEROSENE_EVENT_MISSION_ENDED) A->subscribe(C, uint32_t(r.type), onEvent, nullptr);
        A->add_info(C, g_eventsPage, r.label, r.how, [](void* u, char* out, uint32_t cap) { putText(out, cap, seenLine(int(intptr_t(u)))); },
                    reinterpret_cast<void*>(intptr_t(r.type)));
    }

    // Drawing
    auto toggle = [](KeroMenu p, const char* label, const char* desc, bool* flag, KeroHud* hud) {
        struct T { bool* f; KeroHud* h; };
        A->add_toggle(C, p, label, desc, 0, [](void* u, int32_t v) {
            T* t = static_cast<T*>(u);
            *t->f = v != 0;
            A->hud_set_visible(C, *t->h, v);
        }, new T{flag, hud});
    };
    A->add_header(C, g_hudPage, "Widgets (Settings > HUD Widgets places them)");
    toggle(g_hudPage, "Gallery", "Every drawing call: eight fonts, shapes, gauges, a live picture from pixels, a BMP, a glow, a round clip, wrapped and cut text.", &g_galleryOn, &g_gallery);
    toggle(g_hudPage, "World Markers", "Markers on you and 10 m north, 10 m east and 5 m ahead of you (world_to_screen).", &g_markersOn, &g_markers);
    toggle(g_hudPage, "Click Me", "A widget you click with the mouse (mouse_in_hud).", &g_clickOn, &g_click);
    toggle(g_hudPage, "Input Readout", "Last key, modifiers, typed text, pad, mouse, what's kept from the game.", &g_inputOn, &g_inputHud);
    A->add_action(C, g_hudPage, "Make the Gallery Smaller / Bigger", "hud_set_size: 900 x 560 or 640 x 400.", [](void*) {
        g_galleryBig = !g_galleryBig;
        A->hud_set_size(C, g_gallery, g_galleryBig ? 900.f : 640.f, g_galleryBig ? 560.f : 400.f);
    }, nullptr);
    A->add_action(C, g_hudPage, "Change the On-Demand Widget", "It draws only after hud_redraw: the count should go up by one per press.",
                  [](void*) { ++g_demandValue; A->hud_redraw(C, g_demand); }, nullptr);
    INFO_ROW(g_hudPage, "On-Demand Draws", "Turn the On Demand widget on in Settings > HUD Widgets (it starts off).", F("%d", g_demandDraws));
    INFO_ROW(g_hudPage, "Gallery Placing Draws", "Draws with FRAME_EDITING: open the gallery in Settings > HUD Widgets.", F("%d", g_galleryEdits));
    INFO_ROW(g_hudPage, "Where the Gallery Is", "hud_get_info.", ([] {
        KeroHudInfoV1 i;
        memset(&i, 0, sizeof i);
        i.size = sizeof i;
        A->hud_get_info(C, g_gallery, &i);
        return F("%.2f, %.2f; %.0f%%, opacity %.2f, %s%s", i.x, i.y, i.scale * 100, i.opacity, i.enabled ? "on" : "off (yours)", i.on_screen ? ", on screen" : "");
    }()));

    // Hotkeys and input
    A->add_header(C, g_inputPage, "Hotkeys (also in Settings > Hotkeys > Addon Hotkeys)");
    A->add_hotkey_row(C, g_inputPage, g_hkTest);
    INFO_ROW(g_inputPage, "Test Hotkey Count", "Press, hold (repeats) and let go.", F("down %d, up %d, repeated %d", g_hkDown, g_hkUp, g_hkRepeat));
    A->add_toggle(C, g_inputPage, "Test Hotkey Enabled", "hotkey_set_enabled: off, it does nothing and keeps its key.", 1,
                  [](void*, int32_t v) { A->hotkey_set_enabled(C, g_hkTest, v); }, nullptr);
    A->add_hotkey_row(C, g_inputPage, g_hkVehicle);
    INFO_ROW(g_inputPage, "In a Vehicle Count", "Only works in a vehicle.", F("%d", g_hkVehicleN));
    A->add_hotkey_row(C, g_inputPage, g_hkFoot);
    INFO_ROW(g_inputPage, "On Foot Count", "Only works on foot.", F("%d", g_hkFootN));
    A->add_hotkey_row(C, g_inputPage, g_hkOff);
    INFO_ROW(g_inputPage, "Off by Default Count", "No key until you give it one.", F("%d", g_hkOffN));
    A->add_hotkey_row(C, g_inputPage, g_hkPolled);
    INFO_ROW(g_inputPage, "Polled Count", "No callback: hotkey_state in the tick.", F("%d", g_hkPolledN));
    A->add_hotkey_row(C, g_inputPage, g_hkInMenu);
    INFO_ROW(g_inputPage, "In the Menu Too Count", "Works with the menu open as well.", F("%d", g_hkInMenuN));
    A->add_header(C, g_inputPage, "Live");
    INFO_ROW(g_inputPage, "Last Key", "Any key you press (key_state, input_name).", g_lastKey);
    INFO_ROW(g_inputPage, "Held", "key_modifiers.", modsLine());
    INFO_ROW(g_inputPage, "Typed", "text_typed, in your keyboard layout (Backspace removes).", g_typed.empty() ? std::string("(type something)") : g_typed);
    INFO_ROW(g_inputPage, "Pad", "pad_state.", padLine());
    INFO_ROW(g_inputPage, "Mouse", "mouse_state.", mouseLine());
    INFO_ROW(g_inputPage, "Widget Clicks", "Turn on Drawing > Click Me, then click it.", F("%d", g_clicks));
    A->add_header(C, g_inputPage, "Keeping input from the game (10 s; close the menu; Esc stops)");
    auto capRow = [](const char* label, const char* desc, uint32_t what) {
        A->add_action(C, g_inputPage, label, desc, [](void* u) {
            g_captureWhat = uint32_t(uintptr_t(u)), g_captureUntil = g_now + 10;
            A->notify(C, "API Test: keeping it from the game for 10 s (Esc stops)");
        }, reinterpret_cast<void*>(uintptr_t(what)));
    };
    capRow("Keep the Keyboard", "Type: the game shouldn't move; Key Bindings and other addons' hotkeys wait.", KEROSENE_CAPTURE_KEYBOARD);
    capRow("Keep the Whole Pad", "Sticks, triggers and buttons don't reach the game.", KEROSENE_CAPTURE_PAD);
    capRow("Keep the Pad's D-Pad, A and B", "You can still drive and look around.", KEROSENE_CAPTURE_PAD_NAV);
    capRow("Keep the Mouse", "Clicks and the wheel don't reach the game.", KEROSENE_CAPTURE_MOUSE);
    capRow("Keep Everything", "Keyboard, pad and mouse.", KEROSENE_CAPTURE_KEYBOARD | KEROSENE_CAPTURE_PAD | KEROSENE_CAPTURE_MOUSE);
    A->add_action(C, g_inputPage, "Block W Only", "block_key: W doesn't walk; every other key does.", [](void*) { g_blockUntil = g_now + 10; }, nullptr);
    INFO_ROW(g_inputPage, "Keeping", "", captureLine());

    // Named events
    A->add_toggle(C, g_namedPage, "Hear Every Named Event", "subscribe_named(\"*\"): other addons', ViceHook plugins' and Lua mods' "
                  "(ViceMenu's mod_loaded too).", 1, [](void*, int32_t v) {
        if (v && !g_listenAll) g_listenAll = A->subscribe_named(C, "*", onAnyNamed, nullptr);
        if (!v && g_listenAll) A->unsubscribe(C, g_listenAll), g_listenAll = 0;
    }, nullptr);
    A->add_action(C, g_namedPage, "Ping the Partner", "apitest.ping; the partner answers apitest.pong.", [](void*) {
        g_pongs = 0;
        g_pingFrame = g_frame;
        A->emit_event(C, "apitest.ping", "{\"n\":1,\"text\":\"by hand\"}");
    }, nullptr);
    INFO_ROW(g_namedPage, "Partner", "", g_partner ? F("answers, %ld frame(s) round trip", g_pongFrame - g_pingFrame) : std::string("no answer yet"));
    A->add_action(C, g_namedPage, "Send apitest.hello", "For a Lua mod or plugin listening on ViceHook's bus: {\"text\":\"hello\",\"time\":...}.",
                  [](void*) { A->emit_event(C, "apitest.hello", F("{\"text\":\"hello\",\"time\":%.2f}", g_now).c_str()); }, nullptr);
    A->add_text_input(C, g_namedPage, "Send a Named Event", "Type name=json (\"chat.message={\\\"text\\\":\\\"hi\\\"}\"). The result shows here.",
                      "name=json", "", [](void*, const char* v) {
        const char* eq = strchr(v, '=');
        const std::string name = eq ? std::string(v, eq) : std::string(v), json = eq ? std::string(eq + 1) : std::string();
        const int32_t r = A->emit_event(C, name.c_str(), json.c_str());
        static const char* codes[] = {"OK", "ERROR", "BAD_ARG", "BAD_HANDLE", "QUEUE_FULL", "?", "?", "LIMIT", "NOT_ACTIVE"};
        A->notify(C, F("emit_event(\"%s\"): KEROSENE_%s", name.c_str(), r >= 0 && r <= 8 ? codes[r] : "?").c_str());
    }, nullptr);
    INFO_ROW(g_namedPage, "Heard", "", F("%d named events", g_namedTotal));
    A->add_header(C, g_namedPage, "The last 12 (newest first)");
    for (int i = 0; i < 12; ++i)
        A->add_info(C, g_namedPage, F("#%d", i + 1).c_str(), "name, who sent it, its JSON", [](void* u, char* out, uint32_t cap) {
            const size_t i = size_t(uintptr_t(u));
            if (i >= g_recentNamed.size()) { putText(out, cap, "-"); return; }
            const Named& n = g_recentNamed[i];
            putText(out, cap, n.name + " from " + (n.sender.empty() ? "a plugin or Lua mod" : n.sender) + ": " + n.json);
        }, reinterpret_cast<void*>(uintptr_t(i)));

    // Stress
    A->add_toggle(C, g_stressPage, "Stress Widget", "Draws what's below every frame, with the frame time.", 0,
                  [](void*, int32_t v) { g_stressOn = v != 0; A->hud_set_visible(C, g_stressHud, v); }, nullptr);
    A->add_int(C, g_stressPage, "Shapes Each Frame", "Rectangles, circles, lines and triangles.", 0, 0, 20000, 500, "%d",
               [](void*, int32_t v) { g_stressShapes = v; }, nullptr);
    A->add_int(C, g_stressPage, "Texts Each Frame", "", 0, 0, 2000, 100, "%d", [](void*, int32_t v) { g_stressTexts = v; }, nullptr);
    static const char* sizes[] = {"128", "256", "512 (every frame)", "1024 (every frame)"};
    A->add_list(C, g_stressPage, "Live Picture Size", "The gallery's live picture: texture_update with this many pixels a side.", sizes, 4, 0,
                [](void*, int32_t i) {
                    static const int s[] = {128, 256, 512, 1024};
                    g_liveSize = s[i & 3];
                }, nullptr);
    A->add_action(C, g_stressPage, "Flood Named Events for 5 s", "Sends until KEROSENE_QUEUE_FULL, every frame.", [](void*) { g_floodUntil = g_now + 5; }, nullptr);
    INFO_ROW(g_stressPage, "Flood", "", F("%ld sent, queue full %ld times", g_floodSent, g_floodFull));
    A->add_action(C, g_stressPage, "Churn Hotkeys for 5 s", "10 registered and removed a frame.", [](void*) { g_hkChurnUntil = g_now + 5; }, nullptr);
    A->add_action(C, g_stressPage, "Churn Widgets for 5 s", "One made and removed a frame.", [](void*) { g_hudChurnUntil = g_now + 5; }, nullptr);
    A->add_action(C, g_stressPage, "Churn Pictures for 5 s", "10 made and released a frame.", [](void*) { g_texChurnUntil = g_now + 5; }, nullptr);
    INFO_ROW(g_stressPage, "Churned", "Made and removed; failed should stay 0.", F("%ld, failed %ld", g_churned, g_churnFailed));
    INFO_ROW(g_stressPage, "Frame Time", "The last second, from the tick.", ([] {
        double s = 0, w = 0;
        for (double d : g_dts) s += d, w = d > w ? d : w;
        return F("%.1f ms average, %.1f worst", g_dts.empty() ? 0 : 1000 * s / double(g_dts.size()), 1000 * w);
    }()));

    // Workshop
    INFO_ROW(g_workshopPage, "What the Workshop Knows", "get_workshop_info.", ([] {
        KeroWorkshopInfoV1 w;
        memset(&w, 0, sizeof w);
        w.size = sizeof w;
        return A->get_workshop_info(C, &w) == KEROSENE_OK ? F("flags %u, installed \"%s\", latest \"%s\"", w.flags, w.installed_version, w.latest_version)
                                                          : std::string("never heard of it (API Test isn't on the Workshop)");
    }()));
    A->add_action(C, g_workshopPage, "Open My Workshop Page", "open_workshop_page(NULL): API Test isn't listed, so KEROSENE_ERROR.", [](void*) {
        A->notify(C, F("open_workshop_page: %d", A->open_workshop_page(C, nullptr)).c_str());
    }, nullptr);
    A->add_action(C, g_workshopPage, "Open Heavy Weight's Page", "open_workshop_page(\"heavy-weight\"): the menu should jump there.", [](void*) {
        const int32_t r = A->open_workshop_page(C, "heavy-weight");
        if (r != KEROSENE_OK) A->notify(C, F("open_workshop_page: %d (%s)", r, r == KEROSENE_NOT_ACTIVE ? "the Workshop is off" : "not listed").c_str());
    }, nullptr);
}

void makeWidgets() {
    KeroHudDescV1 d = hudDesc("gallery", drawGallery);
    d.name = "API Test: Gallery", d.description = "Every drawing call.";
    d.width = 900, d.height = 560, d.anchor = KEROSENE_ANCHOR_CENTER, d.redraw_hz = 30;
    g_gallery = A->hud_create(C, &d);
    d = hudDesc("markers", drawMarkers);
    d.name = "API Test: World Markers", d.flags = KEROSENE_HUD_FULLSCREEN;
    g_markers = A->hud_create(C, &d);
    d = hudDesc("click", drawClick);
    d.name = "API Test: Click Me", d.width = 260, d.height = 110, d.anchor = KEROSENE_ANCHOR_LEFT, d.x = 40, d.redraw_hz = 30;
    g_click = A->hud_create(C, &d);
    d = hudDesc("input", drawInput);
    d.name = "API Test: Input Readout", d.width = 620, d.height = 180, d.anchor = KEROSENE_ANCHOR_BOTTOM_LEFT, d.x = 40, d.y = -200, d.redraw_hz = 20;
    g_inputHud = A->hud_create(C, &d);
    d = hudDesc("stress", drawStress);
    d.name = "API Test: Stress", d.width = 600, d.height = 380, d.anchor = KEROSENE_ANCHOR_TOP_LEFT, d.x = 40, d.y = 120;
    g_stressHud = A->hud_create(C, &d);
    for (KeroHud h : {g_gallery, g_markers, g_click, g_inputHud, g_stressHud}) A->hud_set_visible(C, h, 0);  // our own switches start off
    d = hudDesc("ondemand", drawDemand);
    d.name = "API Test: On Demand", d.width = 420, d.height = 60, d.anchor = KEROSENE_ANCHOR_TOP, d.y = 40;
    d.flags = KEROSENE_HUD_ON_DEMAND | KEROSENE_HUD_OFF_BY_DEFAULT | KEROSENE_HUD_HIDE_IN_MENU;
    g_demand = A->hud_create(C, &d);
    makeLivePicture(0);
    g_live = A->texture_create(C, uint32_t(g_liveSize), uint32_t(g_liveSize), g_livePx.data());
    writeBmp(dataDir() + "gallery.bmp", 64, 32);
    g_bmp = A->texture_load(C, "gallery.bmp");
}

void makeHotkeys() {
    KeroHotkeyDescV1 d = hkDesc("test", 'T', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, KEROSENE_PAD_LB | KEROSENE_PAD_X,
                                KEROSENE_HOTKEY_RELEASE | KEROSENE_HOTKEY_REPEAT, onTestHotkey);
    d.name = "Test Hotkey", d.description = "Counts presses, repeats and releases. API Test Partner asks for the same key.";
    g_hkTest = A->register_hotkey(C, &d);
    d = hkDesc("vehicle", 'J', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, KEROSENE_HOTKEY_IN_VEHICLE, onVehicleKey);
    d.name = "In a Vehicle", d.description = "Only in a vehicle.";
    g_hkVehicle = A->register_hotkey(C, &d);
    d = hkDesc("foot", 'K', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, KEROSENE_HOTKEY_ON_FOOT | KEROSENE_HOTKEY_KEEP_FROM_GAME, onFootKey);
    d.name = "On Foot (Kept from the Game)", d.description = "Only on foot; the game never sees it.";
    g_hkFoot = A->register_hotkey(C, &d);
    d = hkDesc("off", 'L', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, KEROSENE_HOTKEY_OFF_BY_DEFAULT, onOffKey);
    d.name = "Off by Default", d.description = "No key until you pick one (Right puts Ctrl+Shift+L on it).";
    g_hkOff = A->register_hotkey(C, &d);
    d = hkDesc("polled", 'P', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, 0, nullptr);
    d.name = "Polled", d.description = "No callback: read with hotkey_state.";
    g_hkPolled = A->register_hotkey(C, &d);
    d = hkDesc("inmenu", 'M', KEROSENE_MOD_CTRL | KEROSENE_MOD_SHIFT, 0, KEROSENE_HOTKEY_IN_MENU, onInMenuKey);
    d.name = "In the Menu Too", d.description = "Works with Kerosene's menu open as well.";
    g_hkInMenu = A->register_hotkey(C, &d);
}

int32_t KEROSENE_CALL at_info(KeroseneAddonInfoV1* o) {
    o->abi_major = 1, o->abi_minor = 3;
    snprintf(o->id, sizeof o->id, "%s", AT_ID);
    snprintf(o->name, sizeof o->name, "%s", AT_NAME);
    snprintf(o->version, sizeof o->version, "%s", AT_VERSION);
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL at_init(const KeroseneApiV1* api) {
    A = api, C = api->context;
    if (!KEROSENE_API_HAS(api, json_quote)) return KEROSENE_UNSUPPORTED_ABI;
    U = undoTable();
    startCompare(g_crash ? "the crash" : "it was switched off");  // only if the last start left changes on
    g_crash = false;
    g_stage = IDLE;  // a run it was stopped in the middle of doesn't go on
    g_partnerAtInit = A->has_addon(C, AT_PARTNER_ID) == 1;  // an optional dependency: if it's installed, it started first
    g_sirenRow = 0;  // the last start's
    carsPageStart();
    worldPageForget();
    messagesPageStart();
    publishOwn();
    makeHotkeys();
    makeWidgets();
    buildPages();
    A->subscribe_named(C, "apitest.*", onApitest, nullptr);
    g_listenAll = A->subscribe_named(C, "*", onAnyNamed, nullptr);
    A->register_tick(C, onTick, nullptr);
    return KEROSENE_OK;
}
void KEROSENE_CALL at_shutdown() {
    for (const auto& car : g_cars) A->delete_spawned(C, car.data());  // Kerosene undoes the rest itself, but a car stays
    g_cars.clear();
    if (U) deletePlateCar();
}
#endif  // APITEST_PARTNER

// ---- exports ----------------------------------------------------------------------------------------------------------
#ifndef APITEST_SIM
KEROSENE_ADDON_MANIFEST(AT_ID, AT_NAME, AT_VERSION, 3);
KEROSENE_ADDON_REQUIRES(AT_REQUIRES);
extern "C" KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) { return at_info(out); }
extern "C" KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) { return at_init(api); }
extern "C" KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) { at_shutdown(); }
#endif
