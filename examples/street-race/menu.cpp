// Teaches: pages, saved switches and hotkeys.
// What each function is for is in the .h file of the same name.
#include "menu.h"

#include "kero.h"
#include "race.h"
#include "recorder.h"
#include "sounds.h"

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace menu {
namespace {
using kero::api;
using kero::ctx;
KeroMenu g_tracks;
bool g_rebuild;
int g_places;  // how many tracks have their start in Teleport > Locations
char g_name[64] = "My Track";


// ---- what the rows do ------------------------------------------------------------------------------------------------------
void KEROSENE_CALL onStart(void*) { race::start(race::picked()); }
void KEROSENE_CALL onStop(void*) { race::stop("You stopped the race."); }
// user is whatever you gave with the row. Here it's the track's number, so one function serves every row.
void KEROSENE_CALL onTrack(void* user) { race::start(int(reinterpret_cast<intptr_t>(user))); }
void KEROSENE_CALL pickedText(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", race::tracks()[size_t(race::picked())].name.c_str()); }
void KEROSENE_CALL bestText(void*, char* out, uint32_t cap) {
    const double best = race::best(race::picked());
    if (best > 0) timeText(best, out, cap);
    else snprintf(out, cap, "-");
}
void KEROSENE_CALL soundText(void*, char* out, uint32_t cap) { snprintf(out, cap, "%s", sounds::busy() ? "Being made..." : "Ready"); }

void KEROSENE_CALL onSwitch(void* user, int32_t on) { *static_cast<bool*>(user) = on != 0; }
void KEROSENE_CALL onVolume(void*, int32_t percent) { sounds::volume(float(percent) / 100); }

void KEROSENE_CALL onRecord(void*) { recorder::start(); }
void KEROSENE_CALL onDrop(void*) { recorder::dropGate(); }
void KEROSENE_CALL onUndo(void*) { recorder::undoGate(); }
void KEROSENE_CALL onSave(void*) { recorder::finish(g_name); }
void KEROSENE_CALL onName(void*, const char* text) { snprintf(g_name, sizeof g_name, "%s", text); }
void KEROSENE_CALL recordText(void*, char* out, uint32_t cap) {
    if (recorder::on()) snprintf(out, cap, "%d gates", recorder::gates());
    else snprintf(out, cap, "Not recording");
}
void KEROSENE_CALL worksText(void* user, char* out, uint32_t cap) { snprintf(out, cap, "%s", *kero::why(kero::Part(reinterpret_cast<intptr_t>(user))) ? "No" : "Yes"); }

void KEROSENE_CALL onRaceKey(void*, KeroHotkey, uint32_t) {
    if (race::state() == race::State::Idle || race::state() == race::State::Finished) race::start(race::picked());
    else race::stop("You stopped the race.");
}
void KEROSENE_CALL onNitroKey(void*, KeroHotkey, uint32_t) {
    if (recorder::on()) recorder::dropGate();
    else race::useNitro();
}

// ---- building them -----------------------------------------------------------------------------------------------------------
void fillTracks() {
    api->menu_clear(ctx, g_tracks);
    int i = 0;
    for (const Track& t : race::tracks()) {
        char about[200], gold[16], silver[16], bronze[16];
        timeText(t.gold, gold, sizeof gold), timeText(t.silver, silver, sizeof silver), timeText(t.bronze, bronze, sizeof bronze);
        snprintf(about, sizeof about, "%.1f km, %d gates. Gold %s, silver %s, bronze %s.", t.road.length() / 1000, int(t.gates.size()), gold, silver, bronze);
        // A row keeps one void* for us. The track's number goes in, and onTrack takes it out again.
        api->add_action(ctx, g_tracks, t.name.c_str(), about, onTrack, reinterpret_cast<void*>(intptr_t(i++)));
        if (i <= g_places) continue;
        ++g_places;  // once each: there's no call that takes one away, so a second time it would be there twice
        // The start is a place in Teleport > Locations as well. One metre above the road: this kind of place is taken exactly, and a car set into the road gets stuck.
        api->add_location(ctx, (t.name + ": Start").c_str(), t.start.x, t.start.y, t.start.z + 1, nullptr, nullptr, "Starts");
    }
}
void addSwitch(KeroMenu page, const char* label, const char* about, bool* value, bool works = true, const char* whyNot = "") {
    char text[512];
    snprintf(text, sizeof text, "%s%s%s", about, works ? "" : " Not here: ", works ? "" : whyNot);
    const KeroItem row = api->add_toggle(ctx, page, label, text, *value, onSwitch, value);
    api->item_set_saved(ctx, row, 1);  // kept between sessions: Kerosene does it all
    if (!works) api->item_set_badge(ctx, row, KEROSENE_BADGE_NA);
}
void addSwitch(KeroMenu page, const char* label, const char* about, bool* value, kero::Part part) { addSwitch(page, label, about, value, kero::can(part), kero::why(part)); }
}  // namespace

void start() {
    race::Options& o = race::options;
    o = {}, g_rebuild = false, g_places = 0;

    // The first page you make is your entry on the Addons page.
    const KeroMenu page = api->menu_create(ctx, "Street Race");
    api->add_action(ctx, page, "Start Race", "Shows you the way to the start line. Stop there, and it counts down.", onStart, nullptr);
    api->add_action(ctx, page, "Stop Race", "Ends the race. Your car is as before.", onStop, nullptr);
    api->add_info(ctx, page, "Track", "Choose another one on the Tracks page.", pickedText, nullptr);
    api->add_info(ctx, page, "Best Time", "Your best time on this track. You race against that run.", bestText, nullptr);

    g_tracks = api->menu_create(ctx, "Tracks");
    api->add_link(ctx, page, "Tracks", "Pick one to race it.", g_tracks);
    fillTracks();

    const KeroMenu record = api->menu_create(ctx, "Record a Track");
    api->add_link(ctx, page, "Record a Track", "Drive a route of your own and race it.", record);
    api->add_action(ctx, record, "Start Recording", "Get in a car first. Then drive your route: gates are placed as you go.", onRecord, nullptr);
    api->add_info(ctx, record, "Recording", "How many gates there are so far.", recordText, nullptr);
    api->add_action(ctx, record, "Drop a Gate Here", "One more gate, where you are. The Nitro key does it too.", onDrop, nullptr);
    api->add_action(ctx, record, "Undo Last Gate", "Takes the last gate away.", onUndo, nullptr);
    const KeroItem name = api->add_text_input(ctx, record, "Track Name", "What it's called on the Tracks page.", "Name of the track", g_name, onName, nullptr);
    api->item_set_saved(ctx, name, 1);
    api->add_action(ctx, record, "Finish and Save", "The finish line is where you are now. The track is a file in the addon's tracks folder: send it to a friend.", onSave, nullptr);

    const KeroMenu settings = api->menu_create(ctx, "Race Options");
    api->add_link(ctx, page, "Race Options", "What a race has in it.", settings);
    addSwitch(settings, "Race Tuning", "More grip and stronger brakes while you race.", &o.tuning, kero::Handling);
    addSwitch(settings, "Bring a Race Car", "Come to the start on foot and one waits for you.", &o.bring);
    addSwitch(settings, "Starter and Crowd", "People at the start and at the finish.", &o.crowd);
    addSwitch(settings, "Ghost", "Drives your best run. Without one: a driver who gets silver.", &o.ghost);
    addSwitch(settings, "Near-Miss Points", "Pass a moving car very close, above 72 km/h.", &o.nearMiss, kero::WorldList);
    addSwitch(settings, "Traffic Stops for You", "Cars ahead stop, as for the police.", &o.traffic, kero::SirenTraffic);
    addSwitch(settings, "Race Music", "Puts your car's radio on Street Race FM. The radio must be on.", &o.music, kero::Radio);
    addSwitch(settings, "Photo Finish", "A picture as you cross the line, for the results.", &o.photo, kero::Screenshot);
    addSwitch(settings, "Starting Pistol", "The starter holds one, without bullets. People or the police may not like it.", &o.pistol, kero::GiveWeapon);
    addSwitch(settings, "Miles per Hour", "Off: kilometres per hour.", &o.mph);
    const KeroItem loud = api->add_int(ctx, settings, "Sound Volume", "The race's own sounds.", 80, 0, 100, 5, "%d%%", onVolume, nullptr);
    api->item_set_saved(ctx, loud, 1);
    sounds::volume(0.8f);

    // Hotkeys. The player can change them in Settings > Hotkeys > Addon Hotkeys, or on our own page.
    KeroHotkeyDescV1 nitro = {sizeof nitro};
    nitro.id = "nitro", nitro.name = "Nitro", nitro.description = "A short push. Gates and near misses fill the tank.";
    nitro.key = 'N', nitro.pad = KEROSENE_PAD_LB | KEROSENE_PAD_X;  // a pad combo is two buttons. Not both sticks: the game has that itself
    nitro.flags = KEROSENE_HOTKEY_IN_VEHICLE | KEROSENE_HOTKEY_KEEP_FROM_GAME, nitro.callback = onNitroKey;
    KeroHotkeyDescV1 go = {sizeof go};
    go.id = "race", go.name = "Start or Stop Race", go.description = "Starts the picked track, or stops the race.";
    go.callback = onRaceKey;  // no key at first: it waits for the player to pick one
    api->add_header(ctx, page, "Keys");
    api->add_hotkey_row(ctx, page, api->register_hotkey(ctx, &nitro));
    api->add_hotkey_row(ctx, page, api->register_hotkey(ctx, &go));

    const KeroMenu works = api->menu_create(ctx, "What Works Here");
    api->add_link(ctx, page, "What Works Here", "Each part of the race, and why one doesn't work on your PC.", works);
    api->add_info(ctx, works, "Sounds and Music", "Made on your PC the first time. That takes a few seconds.", soundText, nullptr);
    for (int i = 0; i < kero::kParts; ++i) {
        const auto part = kero::Part(i);
        api->add_info(ctx, works, kero::title(part), *kero::why(part) ? kero::why(part) : "It works here.", worksText, reinterpret_cast<void*>(intptr_t(i)));
    }
}
void tick() {
    if (g_rebuild) g_rebuild = false, fillTracks();
}
void tracksChanged() { g_rebuild = true; }  // not at once: this comes from a row's own function, and the rows must stay until that returns
}  // namespace menu
