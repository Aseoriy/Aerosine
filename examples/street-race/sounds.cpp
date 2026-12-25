// Teaches: sounds at a place, loops that move, and a radio station.
// What each function is for is in the .h file of the same name.
#include "sounds.h"

#include "car.h"
#include "kero.h"
#include "synth.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

namespace sounds {
namespace {
using kero::api;
using kero::ctx;

constexpr const char* kDone = "sounds\\made_1.txt";  // change the 1 when you change synth.cpp, and everyone's files are made again
std::unique_ptr<synth::Studio> g_studio;
bool g_ready;       // the files are there
float g_volume = 0.8f;

struct Loop { const char* file; float range, loud; KeroSound id; };
Loop g_beacon = {"sounds/beacon.wav", 90, 0.5f, 0}, g_crowd = {"sounds/crowd.wav", 70, 0.9f, 0};
Loop g_engine[3] = {{"sounds/engine_1.wav", 60, 0.6f, 0}, {"sounds/engine_2.wav", 60, 0.6f, 0}, {"sounds/engine_3.wav", 60, 0.6f, 0}};

KeroStation g_station;
bool g_music, g_wantMusic;
float g_tryStation;

void loopAt(Loop& l, P3 p, float loud) {
    if (!kero::can(kero::Sound) || !g_ready) return;
    if (l.id && api->sound_move(ctx, l.id, p.x, p.y, p.z + 1) != KEROSENE_OK) l.id = 0;
    if (!l.id) {
        KeroSoundOptionsV1 o = {sizeof o};
        o.range = l.range, o.loop = 1;
        o.volume = 0.001f;  // 0 would mean "as loud as it goes" here, so it starts at next to nothing
        if (api->sound_play_at(ctx, l.file, p.x, p.y, p.z + 1, &o, &l.id) != KEROSENE_OK) return;
    }
    api->sound_volume(ctx, l.id, std::clamp(l.loud * loud * g_volume, 0.f, 1.f));
}
void end(Loop& l) {
    if (l.id) api->sound_stop(ctx, l.id);
    l.id = 0;
}
// A station needs a song in its folder, so it waits until the song is made. It also fails while the game is still loading: then again later.
void addStation() {
    if (g_station || !g_ready || !kero::can(kero::Radio) || --g_tryStation > 0) return;
    if (api->radio_station_add(ctx, "street_race", "Street Race FM", "sounds/radio", 0, &g_station) != KEROSENE_OK) g_station = 0, g_tryStation = 900;  // ticks: about 15 s
}
}  // namespace

void start() {
    forget();
    g_studio.reset();
    g_music = g_wantMusic = false;
    std::string done;
    g_ready = readFile(kero::folder() + kDone, &done);
    if (g_ready || !kero::can(kero::Sound)) return;
    g_studio = std::make_unique<synth::Studio>((kero::folder() + "sounds").c_str());
    g_studio->queueEffects();
    g_studio->queueSong();
}
void tick() {
    if (g_studio && !g_studio->work(1)) {  // 1 millisecond a tick: nobody feels it, and in a few seconds it's all there
        g_ready = !g_studio->failed() && writeFile(kero::folder() + kDone, "The sounds next to this file are made. Delete this file to have them made again.\n");
        if (!g_ready) kero::log("the sounds couldn't be written to %ssounds: is the disk full?", kero::folder().c_str());
        g_studio.reset();
    }
    addStation();
    if (g_wantMusic && !g_music && g_station && car::live().driving && api->radio_station_tune(ctx, g_station) == KEROSENE_OK) g_music = true;
}
bool busy() { return g_studio != nullptr; }
void volume(float v) { g_volume = v; }

void play(const char* name, float loud) {
    if (!kero::can(kero::Sound) || !g_ready || g_volume * loud <= 0) return;
    char file[64];
    snprintf(file, sizeof file, "sounds/%s.wav", name);
    KeroSoundOptionsV1 o = {sizeof o};
    o.range = KEROSENE_SOUND_EVERYWHERE;  // at a place, you'd be out of its range before it's over
    o.volume = std::min(loud * g_volume, 1.f);
    api->sound_play_at(ctx, file, 0, 0, 0, &o, nullptr);
}
void beacon(P3 where) { loopAt(g_beacon, where, 1); }
void crowd(P3 where) { loopAt(g_crowd, where, 1); }
void ghostEngine(P3 where, float speed) {
    // No call changes a sound's pitch. So there are three engines, low, middle and high, and the speed says how much you hear of each.
    const float x = std::clamp(speed / 55, 0.f, 1.f) * 2;
    for (int i = 0; i < 3; ++i) loopAt(g_engine[i], where, std::max(0.f, 1 - std::fabs(x - float(i))));
}
void ghostQuiet() {
    for (Loop& l : g_engine) end(l);
}
void quiet() { end(g_beacon), end(g_crowd), ghostQuiet(); }
void crowdQuiet() { end(g_crowd); }
void forget() {
    g_beacon.id = g_crowd.id = 0;
    for (Loop& l : g_engine) l.id = 0;
    g_station = 0, g_tryStation = 0, g_music = false;  // the station is added again by tick()
}
void music(bool on) {
    g_wantMusic = on;
    if (!on && g_music) api->radio_station_tune(ctx, 0), g_music = false;  // the car gets its own station back
}
}  // namespace sounds
