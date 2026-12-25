// examples\street-race, the whole addon as it is, on a stand-in Kerosene: it drives every built-in track to the finish, ends a race in every way
// there is, records a track, and runs on a Kerosene without API 1.4 and on one where every 1.4 call fails. After each race nothing may be left:
// no marker, no sound, no changed car, nobody beside the road.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /W4 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /Iinclude /Iexamples\street-race tests\street_race_test.cpp examples\street-race\*.cpp
// It writes only to a folder of its own in %TEMP%, and removes it.
#include "car.h"
#include "race.h"
#include "recorder.h"
#include "screen.h"
#include "sounds.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

extern "C" {
int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1*);
int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1*);
void KEROSENE_CALL kerosene_addon_shutdown(void);
}

static int g_ok, g_bad;
static void check(bool ok, const char* what) {
    ++(ok ? g_ok : g_bad);
    if (!ok) printf("FAILED: %s\n", what);
}

// ---- the stand-in Kerosene and its game ------------------------------------------------------------------------------------
struct Row { std::string label; KeroActionFn action; KeroToggleFn toggle; KeroTextFn text; void* user; KeroMenu page; };
struct World {
    double time = 1000;
    float at[4] = {0, 0, 2, 0};
    bool loading = false;
    uint32_t state = 0;
    uint64_t next = 100;
    std::map<uint64_t, std::string> spawned;
    std::set<uint32_t> markers, sounds;
    std::map<uint64_t, std::set<int>> handling;
    std::set<uint64_t> siren, boosted, owned;
    std::set<std::pair<uint64_t, std::string>> bones;
    bool exposure = false, station = false, tuned = false, phoneOpen = false;
    std::string objective, objectiveNow, notice, plate;
    std::map<int, std::string> prompts;
    int pressed = 0, shot = 0;
    std::vector<std::pair<KeroJobFn, void*>> jobs;
    std::vector<std::pair<uint32_t, KeroEventFn>> subs;
    std::vector<Row> rows;
    std::map<std::string, KeroHotkeyFn> keys;
    std::map<std::string, KeroServiceFn> services;
    std::vector<std::string> events;
    std::vector<uint64_t> near;
    KeroTickFn tick = nullptr;
    std::vector<KeroHudDescV1> huds;
    std::map<uint32_t, bool> shown;
    KeroPhoneAppDescV1 app = {};
    bool hasApp = false, stopped = false;
    int dead = 0, texts = 0, drawn = 0, played = 0, wallet = 0;
    std::function<void()> inSpawn;
    std::string reply;
};
static World w;
static std::string g_dir;
static bool g_fail;  // every 1.4 call says KEROSENE_ERROR
#define API(...) [](void* __VA_ARGS__) -> int32_t
#define FAIL14 if (g_fail) return KEROSENE_ERROR

static int32_t made(uint64_t out[2], const char* what) {
    out[0] = w.next++, out[1] = 7;
    if (w.inSpawn) { auto f = w.inSpawn; w.inSpawn = nullptr; f(); }  // the game goes on while a job waits
    w.spawned[out[0]] = what;
    return w.stopped ? KEROSENE_NOT_ACTIVE : KEROSENE_OK;
}
static KeroItem row(KeroMenu page, const char* label, KeroActionFn a, KeroToggleFn t, KeroTextFn x, void* u) { w.rows.push_back({label, a, t, x, u, page}); return KeroItem(w.rows.size()); }

static KeroseneApiV1 table(bool with14) {
    KeroseneApiV1 t = {};
    t.size = with14 ? uint32_t(sizeof t) : uint32_t(offsetof(KeroseneApiV1, get_game_dir));
    t.abi_major = 1, t.abi_minor = with14 ? 4 : 3, t.context = &w;
    t.register_tick = API(, KeroTickFn fn, void*) { w.tick = fn; return 0; };
    t.post_job = API(, const char*, KeroJobFn fn, void* u) { w.jobs.push_back({fn, u}); return 0; };
    t.menu_create = [](void*, const char*) -> KeroMenu { static KeroMenu n; return ++n; };
    t.menu_clear = API(, KeroMenu m) { for (Row& r : w.rows) if (r.page == m) r = {}; return 0; };
    t.add_action = [](void*, KeroMenu m, const char* l, const char*, KeroActionFn f, void* u) { return row(m, l, f, nullptr, nullptr, u); };
    t.add_toggle = [](void*, KeroMenu m, const char* l, const char*, int32_t, KeroToggleFn f, void* u) { return row(m, l, nullptr, f, nullptr, u); };
    t.add_int = [](void*, KeroMenu m, const char* l, const char*, int32_t, int32_t, int32_t, int32_t, const char*, KeroIntFn, void*) { return row(m, l, nullptr, nullptr, nullptr, nullptr); };
    t.add_info = [](void*, KeroMenu m, const char* l, const char*, KeroTextFn f, void* u) { return row(m, l, nullptr, nullptr, f, u); };
    t.add_link = [](void*, KeroMenu m, const char* l, const char*, KeroMenu) { return row(m, l, nullptr, nullptr, nullptr, nullptr); };
    t.add_header = [](void*, KeroMenu m, const char* l) { return row(m, l, nullptr, nullptr, nullptr, nullptr); };
    t.add_text_input = [](void*, KeroMenu m, const char* l, const char*, const char*, const char*, KeroStringFn, void*) { return row(m, l, nullptr, nullptr, nullptr, nullptr); };
    t.item_set_saved = API(, KeroItem, int32_t) { return 0; };
    t.item_set_badge = API(, KeroItem, int32_t) { return 0; };
    t.add_location = API(, const char* name, float, float, float z, const char*, const char*, const char*) { check(z > 1 && strlen(name) <= 64, "a place Kerosene takes, with its real height"); return 0; };
    t.notify = [](void*, const char* s) { w.notice = s; };
    t.log = [](void*, int32_t, const char*) {};
    t.subscribe = API(, uint32_t type, KeroEventFn fn, void*) { w.subs.push_back({type, fn}); return 1; };
    t.get_data_dir = API(, char* out, uint32_t cap) { snprintf(out, cap, "%s", g_dir.c_str()); return 0; };
    t.get_state = [](void*) -> uint32_t { return w.state; };
    t.get_player_position = API(, float out[4]) { if (w.loading) return KEROSENE_ERROR; memcpy(out, w.at, sizeof w.at); return 0; };
    t.model_key = [](void*, const char* n) -> uint64_t { return std::hash<std::string>{}(n) | 1; };
    t.spawn_vehicle = API(, uint64_t, float, float, float, float, uint64_t out[2]) { return made(out, "car"); };
    t.spawn_ped = API(, uint64_t, float, float, float, float, uint64_t out[2]) { return made(out, "ped"); };
    t.delete_spawned = API(, const uint64_t h[2]) { if (w.stopped) return KEROSENE_NOT_ACTIVE; if (!w.spawned.erase(h[0])) { ++w.dead; return KEROSENE_BAD_HANDLE; }
        for (auto i = w.bones.begin(); i != w.bones.end();) i = i->first == h[0] ? w.bones.erase(i) : std::next(i);
        return 0; };
    t.hud_create = [](void*, const KeroHudDescV1* d) -> KeroHud { w.huds.push_back(*d); return KeroHud(w.huds.size()); };
    t.hud_set_visible = API(, KeroHud h, int32_t on) { w.shown[h] = on != 0; return 0; };
    t.register_hotkey = [](void*, const KeroHotkeyDescV1* d) -> KeroHotkey { w.keys[d->id] = d->callback; return KeroHotkey(w.keys.size()); };
    t.add_hotkey_row = [](void*, KeroMenu, KeroHotkey) -> KeroItem { return 1; };
    t.publish = API(, const char* n, KeroServiceFn f, void*) { w.services[n] = f; return 0; };
    t.emit_event = API(, const char* n, const char* json) { w.events.push_back(std::string(n) + " " + json); return 0; };
    t.json_quote = [](void*, const char* s, char* out, uint32_t cap) -> uint32_t { return uint32_t(snprintf(out, cap, "\"%s\"", s)); };
    t.json_get = API(, const char* json, const char*, char* out, uint32_t cap) { if (!strcmp(json, "null")) return KEROSENE_JSON_NONE; const bool text = *json == '"'; std::string s = text ? std::string(json + 1, strlen(json) - 2) : json; snprintf(out, cap, "%s", s.c_str()); return text ? KEROSENE_JSON_STRING : KEROSENE_JSON_NUMBER; };
    t.call = API(, const char* n, const char* json, const char**) { if (strcmp(n, "wallet.give")) return KEROSENE_NOT_FOUND; return sscanf(json, "{\"amount\":%d", &w.wallet) == 1 ? KEROSENE_OK : KEROSENE_BAD_ARG; };
    t.call_reply = API(, const KeroCallV1*, const char* json) { w.reply = json; return 0; };
    t.addon_info = API(, const char*, KeroAddonStatusV1*) { return KEROSENE_NOT_FOUND; };
    // drawing: count it, and hold it to its limits
    t.draw_rect = [](void*, float, float, float, float, uint32_t) { ++w.drawn; };
    t.draw_box = [](void*, float, float, float, float, const KeroBoxStyleV1* s) { check(s->size == sizeof *s, "draw_box: its size"); ++w.drawn; };
    t.draw_circle = [](void*, float, float, float, float, uint32_t) { ++w.drawn; };
    t.draw_arc = [](void*, float, float, float, float, float, float, uint32_t) { ++w.drawn; };
    t.draw_poly = [](void*, const float* xy, uint32_t n, uint32_t) { if (n < 3 || n > 64) check(false, "draw_poly: 3 to 64 points"); for (uint32_t i = 0; i < 2 * n; ++i) if (!std::isfinite(xy[i])) { check(false, "draw_poly: a real number"); break; } ++w.drawn; };
    t.draw_text_ex = [](void*, float, float, const char*, const KeroTextStyleV1*) { ++w.texts; };
    t.draw_image = [](void*, KeroTexture, float, float, float, float, float) { ++w.drawn; };
    t.world_to_screen = API(, const float p[3], float out[2]) { const float dx = p[0] - w.at[0], dy = p[1] - w.at[1], d = -dx * std::sin(w.at[3]) + dy * std::cos(w.at[3]); if (d < 0.5f) return KEROSENE_ERROR; out[0] = 960 + 900 * (dx * std::cos(w.at[3]) + dy * std::sin(w.at[3])) / d, out[1] = 540 - 900 * (p[2] - w.at[2]) / d; return 0; };
    t.texture_create = [](void*, uint32_t, uint32_t, const uint32_t*) -> KeroTexture { return 1; };
    t.texture_load = [](void*, const char* p) -> KeroTexture { check(strstr(p, "finish.png") != nullptr, "the photo that was saved is the one that's loaded"); return 2; };
    t.texture_size = API(, KeroTexture, uint32_t out[2]) { out[0] = 3440, out[1] = 1440; return 0; };
    t.texture_release = API(, KeroTexture) { return 0; };
    if (!with14) return t;
    t.has_feature = API(, const char*, char* why, uint32_t cap) { snprintf(why, cap, "%s", ""); return KEROSENE_FEATURE_YES; };
    t.vehicle_handling_get = API(, const uint64_t*, int32_t f, float* now, float* own) { FAIL14; const float v = f == KEROSENE_HANDLING_GEAR_COUNT ? 7.f : 1.f; if (now) *now = v * 9; if (now && f == KEROSENE_HANDLING_GEAR_COUNT) *now = v; if (own) *own = v; return 0; };
    t.vehicle_handling_set = API(, const uint64_t v[2], int32_t f, float x) { FAIL14; check(v[0] && x > 0.01f && x < 1.6f, "handling: a factor of the car's own, not of what we made of it"); w.handling[v[0]].insert(f); return 0; };
    t.vehicle_handling_reset = API(, const uint64_t v[2], int32_t f) { FAIL14; if (f) { w.handling[v[0]].erase(f); if (w.handling[v[0]].empty()) w.handling.erase(v[0]); } else w.handling.erase(v[0]); return 0; };
    t.vehicle_plate_set = API(, const uint64_t*, const char* s) { FAIL14; w.plate = s; return 0; };
    t.vehicle_siren_traffic = API(, const uint64_t v[2], int32_t on) { FAIL14; if (on) w.siren.insert(v[0]); else w.siren.erase(v[0]); return 0; };
    t.marker_add = API(, float, float, float, uint32_t, KeroMarker* out) { *out = 0; FAIL14; w.markers.insert(*out = uint32_t(w.next++)); return 0; };
    t.marker_move = API(, KeroMarker m, float, float, float) { if (w.markers.count(m)) return 0; ++w.dead; return KEROSENE_BAD_HANDLE; };
    t.marker_look = API(, KeroMarker, uint32_t, uint32_t, float) { FAIL14; return 0; };
    t.marker_remove = API(, KeroMarker m) { if (w.markers.erase(m)) return 0; ++w.dead; return KEROSENE_BAD_HANDLE; };
    t.game_show = API(, int32_t kind, const char* s, const KeroGameOptionsV1* o) { check(*s && strlen(s) <= 255, "a message Kerosene takes"); FAIL14; if (kind == KEROSENE_GAME_OBJECTIVE) w.objective = w.objectiveNow = s; if (kind == KEROSENE_GAME_NOTICE) w.notice = s; if (kind == KEROSENE_GAME_PROMPT) w.prompts[o->place] = s; return 0; };
    t.game_hide = API(, int32_t kind, int32_t) { if (kind == KEROSENE_GAME_OBJECTIVE) w.objective = w.objectiveNow = ""; if (kind == KEROSENE_GAME_PROMPT) w.prompts.clear(); return 0; };
    t.game_poll = API(, int32_t, int32_t) { return w.prompts.empty() ? -1 : w.pressed; };
    t.game_info = API(, int32_t, int32_t, KeroGameInfoV1* out) { FAIL14; snprintf(out->line, sizeof out->line, "%s", w.objectiveNow.c_str()); return 0; };
    t.sound_play_at = API(, const char* f, float, float, float, const KeroSoundOptionsV1* o, KeroSound* out) { if (out) *out = 0; FAIL14; check(std::filesystem::exists(std::filesystem::u8path(g_dir + f)), f); check(o->volume > 0 && o->volume <= 1, "a volume above 0"); ++w.played; if (out) w.sounds.insert(*out = uint32_t(w.next++)); return 0; };
    t.sound_move = API(, KeroSound s, float, float, float) { if (w.sounds.count(s)) return 0; ++w.dead; return KEROSENE_BAD_HANDLE; };
    t.sound_volume = API(, KeroSound s, float) { if (w.sounds.count(s)) return 0; ++w.dead; return KEROSENE_BAD_HANDLE; };
    t.sound_stop = API(, KeroSound s) { if (w.sounds.erase(s)) return 0; ++w.dead; return KEROSENE_BAD_HANDLE; };
    t.radio_station_add = API(, const char*, const char*, const char* folder, uint64_t, KeroStation* out) { FAIL14; check(!filesIn(g_dir + folder, ".wav").empty(), "a station with a song in its folder"); w.station = true; *out = 5; return 0; };
    t.radio_station_tune = API(, KeroStation s) { FAIL14; w.tuned = s != 0; return 0; };
    t.world_list = API(, int32_t, const KeroWorldOptionsV1*, uint64_t (*out)[2], uint32_t cap, uint32_t* n) { FAIL14; *n = uint32_t(w.near.size()); for (uint32_t i = 0; i < std::min(cap, *n); ++i) out[i][0] = w.near[i], out[i][1] = 7; return 0; };
    t.entity_owner_set = API(, const uint64_t e[2], int32_t on) { FAIL14; if (on) w.owned.insert(e[0]); else w.owned.erase(e[0]); return 0; };
    t.spawn_budget = API(, int32_t, KeroSpawnBudgetV1* b) { FAIL14; b->left = 4; return 0; };
    t.picture_value_get = API(, const char*, float* out) { FAIL14; *out = 0.5f; return 0; };
    t.picture_value_set = API(, const char*, float) { w.exposure = true; return 0; };
    t.picture_value_clear = API(, const char*) { w.exposure = false; return 0; };
    t.ped_body_set = API(, const uint64_t*, const char*, float v) { check(v >= -0.5f && v <= 1.5f, "a body shape in range"); FAIL14; return 0; };
    t.ped_bone_turn = API(, const uint64_t p[2], const char* b, float, float, float) { FAIL14; w.bones.insert({p[0], b}); check(w.bones.size() <= 32, "at most 32 bones"); return 0; };
    t.ped_bone_clear = API(, const uint64_t p[2], const char*) { for (auto i = w.bones.begin(); i != w.bones.end();) i = i->first == p[0] ? w.bones.erase(i) : std::next(i); return 0; };
    t.game_value_get = API(, const char* n, const uint64_t*, double* now, double*) { FAIL14; *now = strstr(n, "redline") ? 7000 : strstr(n, "gear") ? 4 : 5000; return 0; };
    t.game_value_set = API(, const char*, const uint64_t e[2], double) { FAIL14; w.boosted.insert(e[0]); return 0; };
    t.game_value_clear = API(, const char*, const uint64_t e[2]) { w.boosted.erase(e[0]); return 0; };
    t.phone_app_add = API(, const KeroPhoneAppDescV1* d, KeroPhoneApp* out) { *out = 0; FAIL14; w.app = *d, w.hasApp = true; *out = 9; return 0; };
    t.phone_app_close = API(, KeroPhoneApp) { w.phoneOpen = false; return 0; };
    t.phone_app_redraw = API(, KeroPhoneApp) { return w.hasApp ? 0 : (++w.dead, KEROSENE_BAD_HANDLE); };
    t.phone_is_open = API() { return w.phoneOpen ? 2 : 0; };
    t.weapon_find = [](void*, const char*) -> uint32_t { return 77; };
    t.weapon_give = API(, const uint64_t p[2], uint32_t, uint32_t) { FAIL14; check(w.spawned.count(p[0]) > 0, "the pistol goes to somebody who's there"); return 0; };
    t.weapon_ammo_set = API(, const uint64_t*, uint32_t, int32_t, int32_t) { FAIL14; return 0; };
    t.screenshot = API(, const char*, int32_t, int32_t* out) { FAIL14; *out = w.shot = 3; return 0; };
    t.screenshot_state = API(, int32_t, char* p, uint32_t cap) { snprintf(p, cap, "%sshots\\finish.png", g_dir.c_str()); return KEROSENE_SHOT_SAVED; };
    t.draw_gradient = [](void*, float, float, float, float, uint32_t, uint32_t, int32_t, float, float) { ++w.drawn; };
    t.draw_image_part = [](void*, KeroTexture, float, float, float, float, float, float, float, float, float) { ++w.drawn; };
    return t;
}

static void event(uint32_t type, const void* data = nullptr, uint32_t size = 0) {
    KeroEventV1 e = {sizeof e, type, w.time, data, size};
    for (auto& s : std::vector(w.subs)) if (s.first == type) s.second(nullptr, &e);
}
static void frame(double dt = 1 / 60.0) {
    w.time += dt;
    for (uint32_t i = 0; i < w.huds.size(); ++i) {
        const auto& d = w.huds[i];
        KeroHudFrameV1 f = {sizeof f};
        f.width = d.width ? d.width : 1920, f.height = d.height ? d.height : 1080, f.scale = 1, f.time = w.time, f.dt = dt;
        if (w.shown[i + 1]) d.draw(d.user, &f);
    }
    w.tick(nullptr, std::min(dt, 0.1));
    auto jobs = std::move(w.jobs);
    w.jobs.clear();
    for (auto& j : jobs) j.first(j.second);
}
static void frames(int n) { while (n--) frame(); }
static uint64_t enterCar(uint64_t id = 0) {
    KeroVehicleEventV1 e = {};
    if (!id) for (auto& s : w.spawned) if (s.second == "car") id = s.first;
    e.vehicle[0] = id ? id : 55, e.vehicle[1] = 7, e.driver = 1;
    event(KEROSENE_EVENT_VEHICLE_ENTERED, &e, sizeof e);
    return e.vehicle[0];
}
static void leaveCar() { KeroVehicleEventV1 e = {}; event(KEROSENE_EVENT_VEHICLE_EXITED, &e, sizeof e); }
static void put(P3 p, float h) { w.at[0] = p.x, w.at[1] = p.y, w.at[2] = p.z + 0.8f, w.at[3] = h; }
static void toLine(const Track& t) { put({t.start.x, t.start.y, t.start.z}, t.start.h); }
static void begin(const KeroseneApiV1* api) {  // the game goes on: what's in it stays
    const auto there = w.spawned;
    const uint64_t next = w.next;
    w = {}, w.spawned = there, w.next = next;
    check(kerosene_addon_init(api) == KEROSENE_OK, "it starts"); frames(1200); check(!sounds::busy(), "the sounds are made in 20 seconds of frames"); }
static bool clean() {
    const bool ok = w.markers.empty() && w.sounds.empty() && w.handling.empty() && w.siren.empty() && w.boosted.empty() && w.owned.empty() && w.bones.empty() && !w.exposure && !w.tuned && w.objective.empty() && w.prompts.empty() && !w.dead;
    if (!ok) printf("  left: %zu markers, %zu sounds, %zu cars tuned, %zu siren, %zu boost, %zu owned, %zu bones, flash %d, radio %d, text '%s', %zu prompts, %d calls on something gone\n", w.markers.size(), w.sounds.size(), w.handling.size(), w.siren.size(), w.boosted.size(), w.owned.size(), w.bones.size(), w.exposure, w.tuned, w.objective.c_str(), w.prompts.size(), w.dead);
    return ok;
}
// Up to GO: at the line, in the car the race brought (or one of our own), standing still.
static void toGo(int track) {
    race::start(track);
    toLine(race::tracks()[size_t(track)]);
    frames(5);
    enterCar();
    frames(60);
    check(race::state() == race::State::Countdown, "it counts down when you stand at the line");
    frames(200);
    check(race::state() == race::State::Racing, "and then it's GO");
}
// Drives the road at that speed, swinging 4 metres to each side, as people do.
static double drive(float speed, float upTo = 1, double dt = 1 / 60.0) {
    const Track& t = race::tracks()[size_t(race::picked())];
    float at = t.road.along({t.start.x, t.start.y, t.start.z}, 0);
    double time = screen::view().race_time;  // GO was a few frames ago
    for (; race::state() == race::State::Racing && at < t.road.length() * upTo + 30; time += dt) {
        at += float(speed * dt);
        const P3 a = t.road.pointAt(at), b = t.road.pointAt(at + 4);
        const float h = distance(a, b) > 0.1f ? std::atan2(-(b.x - a.x), b.y - a.y) : w.at[3];
        P3 p = at > t.road.length() ? P3{a.x + forward(w.at[3]).x * (at - t.road.length()), a.y + forward(w.at[3]).y * (at - t.road.length()), a.z} : a;
        const float side = 4 * std::sin(at / 40);
        put({p.x + std::cos(h) * side, p.y + std::sin(h) * side, p.z}, at > t.road.length() ? w.at[3] : h);
        frame(dt);
    }
    return time;
}
static const Row* find(const char* label) { for (const Row& r : w.rows) if (r.label == label) return &r; return nullptr; }

int main() {
    namespace fs = std::filesystem;
    g_dir = (fs::temp_directory_path() / fs::u8path(u8"kerosene street race t\u00e9st")).u8string() + "\\";  // a name with an accent: players have those
    fs::remove_all(fs::u8path(g_dir));
    fs::create_directories(fs::u8path(g_dir));
    kero::clock = [] { return w.time; };

    // ---- the maths
    {
        std::mt19937 r(1);
        std::uniform_real_distribution<float> u(-1, 1);
        int missed = 0;
        for (int i = 0; i < 100000; ++i) {  // through it at up to 300 km/h with 20 frames a second
            const Gate g = {u(r) * 3000, u(r) * 3000, 5, u(r) * 3.14f};
            const P3 f = forward(g.h);
            const float side = u(r) * 13, step = 0.3f + std::fabs(u(r)) * 4, first = -step * 4 * std::fabs(u(r)) - 0.01f;
            int through = 0;
            P3 a;
            for (int k = 0; k < 12; ++k) {
                const float d = first + step * float(k);
                const P3 b = {g.x + f.x * d + f.y * side, g.y + f.y * d - f.x * side, 5.8f};
                if (k) through += crossed(g, 14, a, b) >= 0, missed += crossed(g, 14, b, a) >= 0;
                a = b;
            }
            missed += through != 1;
        }
        check(!missed, "every gate counts once, whatever the speed, and never backwards");
        check(crossed({0, 0, 0, 0}, 14, {20, -1, 0}, {20, 1, 0}) < 0 && crossed({0, 0, 0, 0}, 14, {0, -1, 12}, {0, 1, 12}) < 0, "not beside it, nor on the bridge over it");
        check(std::fabs(turnTo({0, 0, 0}, 0, {5, 0, 0}) - 90) < 0.01f && std::fabs(turnTo({0, 0, 0}, 0, {-5, 5, 0}) + 45) < 0.01f, "right is above 0");
    }
    for (const Track& t : builtInTracks()) {
        bool up = t.gateMetres.size() == t.gates.size() && t.gateMetres.front() > 50, near = true, same = true;
        for (size_t i = 1; i < t.gateMetres.size(); ++i) up &= t.gateMetres[i] > t.gateMetres[i - 1] + 50;
        for (size_t i = 0; i < t.gates.size(); ++i) {
            const Gate& g = t.gates[i];
            near &= distance(t.road.pointAt(t.gateMetres[i]), {g.x, g.y, 0}) < 3;
            const P3 a = t.road.pointAt(t.gateMetres[i] - 5), b = t.road.pointAt(t.gateMetres[i] + 5), f = forward(g.h);
            same &= (b.x - a.x) * f.x + (b.y - a.y) * f.y > 0;
        }
        check(up, "gates follow each other along the road");
        check(near && same, "each gate stands on the road and looks along it");
        check(t.gold < t.silver && t.silver < t.bronze, "gold is faster than silver");
        const Ghost g = pacer(t, t.silver);
        check(std::fabs(g.splits.back() - t.silver) < 0.6f && std::is_sorted(g.splits.begin(), g.splits.end()) && std::is_sorted(g.drive.seconds.begin(), g.drive.seconds.end()), "the driver who gets silver takes that long");
        Track back;
        check(saveTrack(t, g_dir + "one.txt") && loadTrack(g_dir + "one.txt", &back) && back.gates.size() == t.gates.size() && std::fabs(back.road.length() - t.road.length()) < 5, "a track saved and loaded is the same one");
    }
    for (const char* bad : {"", "name x\n", "name x\nmedals 1 2 3\nstart 0 0 0 0\n", "name x\nmedals 1 2 3\nstart nan 0 0 0\ngate 1 2 3 4\n", "name x\nmedals 3 2 1\nstart 0 0 0 0\ngate 0 9 0 0\n", "gate 1e99 1 1 1\n\xff\xfe\nname \n"}) {
        Track t;
        writeFile(g_dir + "bad.txt", bad);
        check(!loadTrack(g_dir + "bad.txt", &t), "a broken track file is refused");
    }

    // ---- the race, on Kerosene 0.15.0
    const KeroseneApiV1 new14 = table(true);
    KeroseneAddonInfoV1 info = {sizeof info};
    check(kerosene_addon_info(&info) == KEROSENE_OK && info.abi_minor == 3, "an older Kerosene may start it");
    begin(&new14);
    check(w.station, "its radio station is there once the song is made");
    check(w.hasApp && w.huds.size() == 5, "the phone app and five widgets");
    for (int track = 0; track < 3; ++track) {
        toGo(track);
        check(!w.handling.empty() && w.tuned, "the car is tuned and the music is on");
        check(track || w.plate == "GO   VI1", "the car it brought has its plate");
        const Track& t = race::tracks()[size_t(track)];
        const double time = drive(t.road.length() / t.silver * 1.03f);
        printf("%s: %.2f s driven, best %.2f, medal %d, %zu gates\n", t.name.c_str(), time, race::best(track), t.medal(race::best(track)), t.gates.size());
        check(race::state() == race::State::Finished && std::fabs(race::best(track) - time) < 0.1, "through every gate, and the time is right");
        check(t.medal(race::best(track)) == 1 && w.wallet == 500, "silver, and the Wallet pays for it");
        check(w.prompts.size() == 2 && w.shown[5] && !w.shown[2], "the results are up, with their two buttons");
        frames(30);
        check(screen::view().photo == 2 && screen::view().photo_w == 3440, "the photo finish is on them");
        w.pressed = 2, frame(), w.pressed = 0;
        frames(90);
        check(race::state() == race::State::Idle && clean(), "closed: nothing is left of the race");
        leaveCar(), frames(5);
    }
    check(std::count_if(w.events.begin(), w.events.end(), [](const std::string& e) { return e.rfind("streetrace.gate", 0) == 0; }) == 11 + 12 + 16, "an event for each gate");
    // again: now the ghost is your own run, and this time you beat it
    const double before = race::best(0);
    toGo(0);
    drive(32, 0.5f);
    check(screen::view().split < 0 && screen::view().ghost > 0 && screen::view().ghost < screen::view().progress, "faster than last time: the ghost is behind");
    drive(32);
    // drive() starts at the line again, so that was a jump
    check(race::state() == race::State::Idle && clean(), "a teleport in a race ends it");
    toGo(0);
    drive(32);
    check(race::state() == race::State::Finished && race::best(0) < before && screen::view().record, "a new record");
    w.pressed = KEROSENE_GAME_BUTTON_X, frame(), w.pressed = 0;
    check(race::state() == race::State::ToStart, "Race Again");
    race::stop(nullptr), frames(90);
    check(clean(), "stopped on the way to the start");
    leaveCar();

    // ---- everything that ends a race
    const auto ends = [&](const char* what, const std::function<void()>& act, int after = 1) {
        toGo(0);
        drive(30, 0.2f);
        check(race::state() == race::State::Racing, "racing");
        act(), frames(after);
        check(race::state() == race::State::Idle, what);
        w.loading = false, frames(90);
        if (!clean()) check(false, what);
        leaveCar(), frames(200);
        size_t left = 0;
        for (auto& s : w.spawned) left += s.second == "ped";
        check(!left, "nobody stands beside the road any more");
    };
    ends("dying", [] { event(KEROSENE_EVENT_PLAYER_DIED); });
    ends("a teleport", [] { event(KEROSENE_EVENT_TELEPORTED); });
    ends("a loading screen", [] { w.loading = true, frames(30), check(!w.handling.empty(), "not while the car can't be reached"), w.loading = false; });
    ends("leaving the car for 9 seconds", [] { leaveCar(); }, 9 * 60);
    ends("a mission of the game", [] { w.objectiveNow = "Go to the marina."; }, 5 * 60);
    w.objectiveNow = "";
    ends("Turn Everything Off", [] { w.markers.clear(), w.sounds.clear(), w.handling.clear(), w.siren.clear(), w.boosted.clear(), w.bones.clear(), w.exposure = w.station = w.tuned = w.hasApp = false, w.objective = w.objectiveNow = "", w.prompts.clear(); event(KEROSENE_EVENT_EFFECTS_OFF); }, 20);
    check(w.hasApp && w.station, "after it the phone app and the radio station are there again");
    toGo(0);
    leaveCar(), frames(120), enterCar(77), frames(5);
    check(race::state() == race::State::Racing && w.handling.size() == 1 && w.handling.count(77), "another car on the way: that one is tuned, the first one isn't any more");
    for (int i = 0; i < 40; ++i) frame(3);  // 3 seconds each: the pause menu
    check(race::state() == race::State::Racing && screen::view().race_time < 40, "a pause costs no more than half a second");
    race::stop(nullptr), leaveCar(), frames(60);

    // ---- the start line
    race::start(0), toLine(race::tracks()[0]), frames(5), enterCar(), frames(60);
    w.state = KEROSENE_STATE_MENU_OPEN, frames(2);
    check(race::state() == race::State::ToStart, "the menu stops the countdown");
    w.state = 0, frames(60);
    check(race::state() == race::State::Countdown, "it counts again");
    for (int i = 0; i < 40; ++i) w.at[1] += 0.12f, frame();
    check(race::state() == race::State::ToStart, "a false start");
    toLine(race::tracks()[0]), w.at[3] += 3.1f, frames(120);
    check(race::state() == race::State::ToStart && w.objective.find("Turn round") == 0, "the wrong way round");
    race::stop(nullptr), leaveCar(), frames(60);

    // ---- called off while the crowd is still being made
    race::start(0), toLine(race::tracks()[0]);
    w.inSpawn = [] { race::stop(nullptr); };
    frames(60);
    size_t left = 0;
    for (auto& s : w.spawned) left += s.second == "ped";
    check(!left, "whoever comes too late goes at once");

    // ---- stopped and started again before the first job ran
    w.jobs.clear();
    race::start(0), toLine(race::tracks()[0]), w.tick(nullptr, 0.016), race::stop(nullptr), race::start(0), w.tick(nullptr, 0.016);
    frames(5);
    size_t cars = 0, peds = 0;
    for (auto& s : w.spawned) ++(s.second == "car" ? cars : peds);
    check(peds <= 4, "one crowd, not two");
    race::stop(nullptr), frames(5);
    size_t carsLeft = 0;
    for (auto& s : w.spawned) carsLeft += s.second == "car";
    check(carsLeft + 1 == cars, "the car nobody got into is gone");

    // ---- in from the other side: the game says passenger, and you slide over
    race::start(0), toLine(race::tracks()[0]), frames(5);
    KeroVehicleEventV1 seat = {};
    seat.vehicle[0] = 56, seat.vehicle[1] = 7;
    event(KEROSENE_EVENT_VEHICLE_ENTERED, &seat, sizeof seat), frames(5);
    check(!car::live().driving, "a passenger isn't driving");
    for (int i = 0; i < 90; ++i) w.at[1] += 0.12f, frame();
    check(car::live().driving, "but who drives off is");
    race::stop(nullptr), leaveCar(), frames(60);

    // ---- nitro, near misses, keys, the phone, other addons
    toGo(0);
    drive(30, 0.15f);
    w.keys["nitro"](nullptr, 1, KEROSENE_HOTKEY_DOWN), frame();
    check(!w.boosted.empty() && w.handling.begin()->second.size() == 8, "nitro: six gears, grip and brakes");
    frames(150);
    check(w.boosted.empty() && w.handling.begin()->second.size() == 2, "after 2 seconds it's over");
    race::stop(nullptr), leaveCar(), frames(60);
    toGo(0);
    w.near = {900, 901};
    drive(30, 0.1f);
    check(!screen::view().streak || screen::view().pop_age < 0, "cars beside you don't count yet");
    w.near.clear(), frame();
    check(screen::view().pop_points == 200 && screen::view().streak == 2, "two cars passed very close, once each");
    w.near = {902}, frames(3), w.near.clear();
    for (int i = 0; i < 60; ++i) frame();  // standing: that was a crash
    check(screen::view().streak == 2, "a crash is no near miss");
    race::options.ghost = false, frames(2);
    check(w.markers.size() == 2 && w.sounds.size() <= 1, "the ghost switched off on the way: it's gone from the map, and silent");
    race::options.ghost = true;
    race::stop(nullptr), leaveCar(), frames(60);
    w.keys["race"](nullptr, 1, KEROSENE_HOTKEY_DOWN);
    check(race::state() == race::State::ToStart, "the race key starts");
    w.keys["race"](nullptr, 1, KEROSENE_HOTKEY_DOWN);
    check(race::state() == race::State::Idle, "and stops");
    const auto press = [](int32_t e) { KeroPhoneEventV1 p = {sizeof p, 9, e}; return w.app.event(nullptr, &p); };
    w.phoneOpen = true, press(KEROSENE_PHONE_OPENED);
    KeroHudFrameV1 screenFrame = {sizeof screenFrame};
    screenFrame.width = 512, screenFrame.height = 1024;
    for (int i = 0; i < 3; ++i) w.texts = 0, w.app.draw(nullptr, &screenFrame), check(w.texts > 3, "each page of the app has something on it"), press(KEROSENE_PHONE_RIGHT);
    press(KEROSENE_PHONE_RIGHT);
    check(press(KEROSENE_PHONE_BACK) == 1 && press(KEROSENE_PHONE_BACK) == 0, "Back goes to the first page, then out");
    press(KEROSENE_PHONE_OPENED), press(KEROSENE_PHONE_DOWN), press(KEROSENE_PHONE_SELECT), frames(2);
    check(race::state() == race::State::ToStart && race::picked() == (0 + 1), "a track picked on the phone");
    race::stop(nullptr);
    const auto service = [](const char* name, const char* json) { KeroCallV1 c = {sizeof c, name, json, uint32_t(strlen(json)), "test"}; return w.services[name](nullptr, &c); };
    check(service("streetrace.start", "\"Interstate Run\"") == KEROSENE_OK && race::state() == race::State::Idle, "another addon asks for a race");
    frame();
    check(race::state() == race::State::ToStart && race::picked() == 2, "it starts in our own tick");
    service("streetrace.status", "null");
    check(w.reply.find("\"to_start\"") != std::string::npos && w.reply.find("Interstate Run") != std::string::npos, "and it can ask how it goes");
    check(service("streetrace.start", "\"Nowhere\"") == KEROSENE_NOT_FOUND && service("streetrace.start", "99") == KEROSENE_NOT_FOUND, "a track there isn't");
    service("streetrace.stop", "null"), frame();
    check(race::state() == race::State::Idle, "stopped by another addon");

    // ---- record a track
    enterCar(55);
    put({0, 0, 5}, 0), frames(3);
    find("Start Recording")->action(nullptr);
    for (int i = 0; i < 1200; ++i) w.at[i < 700 ? 1 : 0] += 0.5f, frame();
    check(recorder::gates() >= 3, "gates are placed as you go");
    find("Finish and Save")->action(nullptr), frames(2);
    check(race::tracks().size() == 4 && race::tracks()[3].name == "My Track" && find("My Track"), "the track is in the list");
    check(race::tracks()[3].gateMetres.back() > 550 && filesIn(g_dir + "tracks", ".txt").size() == 1, "and in its file");
    toGo(3);
    drive(33);
    check(race::state() == race::State::Finished, "it can be raced, start to finish");
    race::stop(nullptr), leaveCar(), frames(60);

    // ---- more tracks: one is deleted, and a new one takes no other's file. A start while recording ends the recording
    const auto record = [&](float step) {
        enterCar(55), put({0, 0, 5}, 0), frames(3);
        find("Start Recording")->action(nullptr);
        for (int i = 0; i < 1000; ++i) w.at[1] += step, w.at[0] += 0.0371f, frame();
        find("Finish and Save")->action(nullptr), frames(2);
        leaveCar(), frames(5);
    };
    record(0.47f), record(0.53f);
    fs::remove(fs::u8path(g_dir + "tracks\\track_002.txt"));
    std::string third, now;
    readFile(g_dir + "tracks\\track_003.txt", &third);
    record(0.51f);
    readFile(g_dir + "tracks\\track_003.txt", &now);
    check(!third.empty() && now == third && filesIn(g_dir + "tracks", ".txt").size() == 3, "a new track never takes another one's file");
    toGo(5);
    drive(33);
    const double kept = race::best(5);
    race::stop(nullptr), leaveCar(), frames(60);
    race::load();
    bool found = false;
    for (int i = 3; i < int(race::tracks().size()); ++i) found |= kept > 0 && race::best(i) == kept;
    check(found, "a recorded track keeps its best time after a restart");
    for (int n = 2; n < 4; ++n) fs::remove(fs::u8path(g_dir + "tracks\\track_00" + std::to_string(n) + ".txt"));
    race::load();
    enterCar(55), frames(3), find("Start Recording")->action(nullptr), race::start(0);
    check(!recorder::on(), "a race ends the recording");
    race::stop(nullptr), leaveCar(), frames(60);
    check(cleanName(u8"\x01 Stra\u00dfe | " + std::string(33, 'x') + u8"\u00e9\u00e9") == u8"Stra\u00dfe  " + std::string(31, 'x') || cleanName(std::string(39, 'x') + u8"\u00e9") == std::string(39, 'x'), "a name isn't cut inside a letter");
    char text[24];
    timeText(59.997, text, sizeof text);
    check(!strcmp(text, "0:59.99"), "never 0:60.00");

    // ---- past a gate you missed: back is the right way
    toGo(0);
    {
        const Track& t = race::tracks()[0];
        for (float at = 0; at < t.gateMetres[0] + 60; at += 0.5f) {
            const P3 a = t.road.pointAt(at), b = t.road.pointAt(at + 4);
            const float h = std::atan2(-(b.x - a.x), b.y - a.y), side = std::clamp(std::min(at - t.gateMetres[0] + 60, t.gateMetres[0] + 60 - at), 0.f, 20.f);
            put({a.x + std::cos(h) * side, a.y + std::sin(h) * side, a.z}, h), frame();
        }
        check(screen::view().gate == 0, "the first gate was missed");
        bool wrong = false;
        for (float at = t.gateMetres[0] + 60; at > t.gateMetres[0] + 5; at -= 0.4f) {
            const P3 a = t.road.pointAt(at);
            put({a.x, a.y, a.z}, w.at[3]), frame(), wrong |= screen::view().wrong_way > 0.8f;
        }
        check(!wrong && race::state() == race::State::Racing, "no Wrong Way on the way back to it");
        for (float at = t.gateMetres[0] + 5; at > 5; at -= 0.4f) {
            const P3 a = t.road.pointAt(at);
            put({a.x, a.y, a.z}, w.at[3]), frame(), wrong |= screen::view().wrong_way > 0.8f;
        }
        check(wrong, "but there is one further back");
    }
    race::stop(nullptr), leaveCar(), frames(60);

    // ---- switched off in the middle, then on again
    toGo(0);
    kerosene_addon_shutdown();
    w.exposure = false;  // the flash at GO was still on: Kerosene takes that back itself
    check(clean(), "switched off in a race: nothing is left");
    left = 0;
    for (auto& s : w.spawned) left += s.second == "ped";
    check(!left, "nobody is left either");
    begin(&new14);
    check(race::tracks().size() == 4 && race::best(0) > 0 && race::best(3) > 0, "the next time your track and your times are there");
    for (const Row& r : w.rows) if (r.text) { char s[128] = ""; r.text(r.user, s, sizeof s); check(*s != 0, r.label.c_str()); }

    // ---- a game where nothing of 1.4 works, though it says it does; then Kerosene 0.13.5
    for (int old = 0; old < 2; ++old) {
        kerosene_addon_shutdown();
        g_fail = !old;
        const KeroseneApiV1 api13 = table(false);
        w = {};
        check(kerosene_addon_init(old ? &api13 : &new14) == KEROSENE_OK, "it starts");
        frames(1200);
        w.time += 1;
        race::start(0);
        toLine(race::tracks()[0]), frames(5), enterCar(), frames(260);
        check(race::state() == race::State::Racing, "without API 1.4 it races too");
        drive(32);
        check(race::state() == race::State::Finished && w.drawn > 1000, old ? "Kerosene 0.13.5: to the finish" : "every new call fails: to the finish");
        race::stop(nullptr), frames(60);
        if (old) for (const Row& r : w.rows) if (r.text) { char s[128] = ""; r.text(r.user, s, sizeof s); }
    }
    kerosene_addon_shutdown();
    fs::remove_all(fs::u8path(g_dir));
    printf("%d ok, %d failed\n", g_ok, g_bad);
    return g_bad ? 1 : 0;
}
