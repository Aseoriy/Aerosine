// Teaches: widgets, a photo and a flash.
// What each function is for is in the .h file of the same name.
#include "screen.h"

#include "icons.h"
#include "kero.h"
#include "sounds.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace screen {
namespace {
using kero::api;
using kero::ctx;
using race::State;

View g_view;
enum { Strip, Dash, Callouts, World, Results, kWidgets };
KeroHud g_hud[kWidgets];
State g_state = State::Idle;

// The picture of all icons is drawn by code, a cell a tick, and handed over when it's done.
std::vector<uint32_t> g_sheet;
int g_cell;

int32_t g_shot;  // the photo that's being saved. 0: none
KeroTexture g_photo;
float g_flash, g_usual;
bool g_flashing;

// While the player places a widget in Settings > HUD Widgets, it has to show something, race or no race.
const View& sample() {
    static View v;
    if (v.gates) return v;
    v.race_time = 42.37, v.gate = 7, v.gates = 14, v.progress = 0.52f, v.ghost = 0.47f, v.bearing = 24, v.meters = 138, v.speed = 187, v.rpm = 0.7f, v.gear = 4;
    v.nitro = 0.62f, v.nitro_ready = true, v.split = -0.38f, v.split_age = 1, v.pop_age = 0.4f, v.pop_points = 150, v.streak = 3;
    v.result_age = 5, v.time = 98.42, v.best = 101.7, v.medal = 0, v.record = true;
    strcpy_s(v.pop, "NEAR MISS"), strcpy_s(v.track, "Beach Loop");
    v.rows[0] = {"Against the ghost", "-1.31 s", 0x3DFFA2FF}, v.rows[1] = {"Top speed", "231 km/h", 0}, v.rows[2] = {"Near misses", "12", 0}, v.rows[3] = {"Points", "4850", 0xF5B921FF};
    return v;
}
// Makes a widget out of each draw function of hud_draw.cpp. While the player places widgets it draws the sample.
template <void (*Draw)(const View&, const KeroHudFrameV1*)> void KEROSENE_CALL widget(void*, const KeroHudFrameV1* frame) {
    Draw(frame->flags & KEROSENE_FRAME_EDITING ? sample() : g_view, frame);
}

KeroHud make(const char* id, const char* name, const char* about, float w, float h, uint32_t anchor, float x, float y, float hz, uint32_t flags, KeroHudDrawFn draw) {
    KeroHudDescV1 d = {sizeof d};
    d.id = id, d.name = name, d.description = about;
    d.width = w, d.height = h, d.anchor = anchor, d.x = x, d.y = y;
    d.redraw_hz = hz;  // the clock needs 30 a second. What moves with the world needs every frame
    d.flags = flags | KEROSENE_HUD_HIDE_IN_MENU, d.draw = draw;
    const KeroHud hud = api->hud_create(ctx, &d);
    api->hud_set_visible(ctx, hud, 0);  // our own switch: shown when there's a race
    return hud;
}
}  // namespace

View& view() { return g_view; }

void start() {
    g_view = {}, g_state = State::Idle, g_shot = 0, g_photo = 0, g_flashing = false;
    hudInit(api, 0);
    g_sheet.assign(size_t(icons::kWidth * icons::kHeight), 0), g_cell = 0;
    g_hud[World] = make("world", "Race Gates", "The gates over the road, and the ghost.", 0, 0, KEROSENE_ANCHOR_TOP_LEFT, 0, 0, 0, KEROSENE_HUD_FULLSCREEN, widget<drawWorld>);
    g_hud[Strip] = make("strip", "Race Clock", "The time, the next gate and how far you are.", 640, 150, KEROSENE_ANCHOR_TOP, 0, 24, 30, 0, widget<drawStrip>);
    g_hud[Dash] = make("dash", "Race Dial", "Speed, revs, gear and nitro.", 330, 300, KEROSENE_ANCHOR_BOTTOM_RIGHT, -36, -36, 60, 0, widget<drawDash>);
    g_hud[Callouts] = make("callouts", "Race Messages", "3, 2, 1, split times, near misses and Wrong Way.", 900, 420, KEROSENE_ANCHOR_CENTER, 0, -130, 60, 0, widget<drawCallouts>);
    g_hud[Results] = make("results", "Race Results", "Your time, your medal and the photo finish.", 860, 484, KEROSENE_ANCHOR_CENTER, 0, 0, 60, 0, widget<drawResults>);
}

void show(State s) {
    g_state = s;
    const bool race = s == State::ToStart || s == State::Countdown || s == State::Racing;
    const bool on[kWidgets] = {race, race, race, race, s == State::Finished};
    for (int i = 0; i < kWidgets; ++i) api->hud_set_visible(ctx, g_hud[i], on[i]);
}

void tick(double seconds) {
    const float dt = float(seconds);
    for (float* age : {&g_view.split_age, &g_view.pop_age, &g_view.passed_age, &g_view.result_age})
        if (*age >= 0) *age += dt;

    if (!g_sheet.empty() && !sounds::busy()) {  // one after the other: both in one tick would be slow
        icons::drawCell(g_sheet, g_cell++);
        if (g_cell == icons::kCells) {
            hudInit(api, api->texture_create(ctx, icons::kWidth, icons::kHeight, g_sheet.data()));
            g_sheet = {};  // Kerosene has its own copy now
        }
    }
    if (g_shot) {
        char path[1024];
        const int32_t state = api->screenshot_state(ctx, g_shot, path, sizeof path);
        if (state != KEROSENE_SHOT_WAITING) g_shot = 0;
        if (state == KEROSENE_SHOT_SAVED) {
            g_photo = api->texture_load(ctx, path);
            uint32_t size[2] = {};
            if (g_photo) api->texture_size(ctx, g_photo, size);
            g_view.photo = g_photo, g_view.photo_w = float(size[0]), g_view.photo_h = float(size[1]);
        }
    }
    if (g_flashing) {
        g_flash -= dt * 2.5f;
        if (g_flash > 0) api->picture_value_set(ctx, KEROSENE_PICTURE_EXPOSURE, g_usual + g_flash);
        else api->picture_value_clear(ctx, KEROSENE_PICTURE_EXPOSURE), g_flashing = false;
    }
}

void photo() {
    // It has the same file name each time, and a loaded picture is known by its file: let go of the old one first, or you see that again.
    if (g_photo) api->texture_release(ctx, g_photo);
    g_photo = g_view.photo = 0;
    if (g_shot || !kero::can(kero::Screenshot)) return;
    if (api->screenshot(ctx, "shots/finish.png", 0, &g_shot) != KEROSENE_OK) g_shot = 0;  // it's saved in the next frames: tick() looks after it
}
void flash(float strength) {
    if (!kero::can(kero::PictureValue)) return;
    // The usual brightness changes with the weather and the hour, so it's read, and only before the first change: afterwards it's ours.
    if (!g_flashing && api->picture_value_get(ctx, KEROSENE_PICTURE_EXPOSURE, &g_usual) != KEROSENE_OK) return;
    g_flash = strength, g_flashing = true;
}
void forget() { g_flashing = false; }
}  // namespace screen
