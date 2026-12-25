// Street Race: an example addon for Kerosene. Drive through the gates, against the clock and a ghost, for a medal.
//
// This file is the way in: Kerosene calls kerosene_addon_info, then kerosene_addon_init, then our tick in every frame, and
// kerosene_addon_shutdown at the end. The race itself is in race.cpp. README.md says which file teaches what.
//
// Two things you'll see everywhere: a comma often joins two short statements ("a = 1, b = 2;" is the same as "a = 1; b = 2;"), and every
// function that Kerosene calls has KEROSENE_CALL in front of its name.
#include "car.h"
#include "kero.h"
#include "marks.h"
#include "menu.h"
#include "messages.h"
#include "people.h"
#include "phone.h"
#include "race.h"
#include "recorder.h"
#include "screen.h"
#include "share.h"
#include "sounds.h"

#include <algorithm>
#include <cstdio>

#define ID "io.github.you.streetrace"  // yours must be your own: nobody else may have it
#define VERSION "1.0.0"
// We need API 1.3 (Kerosene 0.13.5). All we use of 1.4 is optional and asked for with has_feature. If this said 4, an older Kerosene
// would refuse the addon, and it couldn't even tell the player why.
#define NEEDS_MINOR 3

namespace {
double g_before;

void KEROSENE_CALL tick(void*, double) {  // void*: a value of your own, given to register_tick. We gave none
    // Kerosene says how many seconds have passed, but never more than 0.1: good for moving things, wrong for a race clock on a slow
    // PC. So the race has its own clock. Half a second is the most it counts, or the pause menu would cost you the race.
    const double now = kero::clock(), seconds = std::clamp(now - g_before, 0.0001, 0.5);
    g_before = now;

    static P3 last;
    float at[4] = {};
    const bool here = kero::api->get_player_position(kero::ctx, at) == KEROSENE_OK;  // not on a loading screen
    const P3 me = here ? P3{at[0], at[1], at[2]} : last;

    car::tick(me, jumped(last, me, seconds), float(seconds));
    last = me;
    recorder::tick(me, here, seconds);
    share::tick();
    phone::tick();
    race::tick(me, at[3], here, seconds);
    people::tick(float(seconds));
    messages::tick(seconds);
    screen::tick(seconds);
    sounds::tick();
    menu::tick();
}

void KEROSENE_CALL onEvent(void*, const KeroEventV1* event) {
    switch (event->type) {
    case KEROSENE_EVENT_PLAYER_DIED: race::stop("The race is over."); break;
    case KEROSENE_EVENT_PLAYER_SPAWNED: race::stop(nullptr); break;  // another character, or back from the hospital
    case KEROSENE_EVENT_TELEPORTED:
        // To the start line is fine. Out of a race it isn't.
        if (race::state() == race::State::Racing) race::stop("You teleported, so the race is over.");
        break;
    case KEROSENE_EVENT_EFFECTS_OFF:
        // The player chose Turn Everything Off. Kerosene has taken back what we changed in the game: markers, sounds, handling, the
        // phone app. Our numbers for those mean nothing now, so forget them first, then end the race.
        marks::forget(), sounds::forget(), car::forget(), screen::forget();
        phone::start();  // the app is a way in, not something that's on: it comes back
        race::stop(nullptr);
        recorder::cancel();
        break;
    default: break;
    }
}
}  // namespace

extern "C" {
// For tools that read the file without running it, and for the Workshop. The same id and version as below.
KEROSENE_ADDON_MANIFEST(ID, "Street Race", VERSION, NEEDS_MINOR);
// "?" means: nice to have. With the Wallet addon (examples\library-addon) a medal pays money, without it everything else works.
KEROSENE_ADDON_REQUIRES("kerosene >= 0.13.5", "? io.github.you.wallet >= 1.2");

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = NEEDS_MINOR;
    snprintf(out->id, sizeof out->id, "%s", ID);
    snprintf(out->name, sizeof out->name, "%s", "Street Race");
    snprintf(out->version, sizeof out->version, "%s", VERSION);
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (!KEROSENE_API_HAS(api, addon_info)) return KEROSENE_UNSUPPORTED_ABI;  // the last call of API 1.3: all of 1.3 is there
    // The player can switch the addon off and on. The file stays loaded, so every variable still has its old value: each start() sets its own again.
    kero::start(api);
    g_before = kero::clock();
    car::start();
    people::start();
    screen::start();
    race::load();
    sounds::start();
    phone::start();
    menu::start();
    share::start();
    marks::forget();
    recorder::cancel();
    for (const uint32_t type : {KEROSENE_EVENT_PLAYER_DIED, KEROSENE_EVENT_PLAYER_SPAWNED, KEROSENE_EVENT_TELEPORTED, KEROSENE_EVENT_EFFECTS_OFF})
        api->subscribe(kero::ctx, type, onEvent, nullptr);
    api->register_tick(kero::ctx, tick, nullptr);
    kero::log("started with %d tracks", int(race::tracks().size()));
    return KEROSENE_OK;
}

// The addon is switched off. Kerosene takes back markers, sounds, handling and so on by itself, but not what we spawned.
KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {
    race::stop(nullptr);
    people::go();
    car::stop();
}
}
