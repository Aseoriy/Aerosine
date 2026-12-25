// Teaches: an app on the in-game phone.
// What each function is for is in the .h file of the same name.
#include "phone.h"

#include "hud_draw.h"
#include "kero.h"
#include "race.h"
#include "screen.h"
#include "sounds.h"

#include <algorithm>
#include <cstdio>

namespace phone {
namespace {
using kero::api;
using kero::ctx;
KeroPhoneApp g_app;
int g_tab, g_row;
int g_wanted = -1;  // picked on the phone: it starts once the phone is away
enum { Tracks, Records, Live, kTabs };

void KEROSENE_CALL draw(void*, const KeroHudFrameV1* frame) {
    // Strings for the picture. static: drawPhone only gets pointers to them.
    static char lengths[8][32], bests[8][32];
    const auto& tracks = race::tracks();
    // The view has room for 8 rows. With more tracks it shows the eight around the picked one.
    PhoneView p;
    const int all = int(tracks.size()), top = std::clamp(g_row - 4, 0, std::max(0, all - 8));
    p.tab = g_tab, p.row = g_row - top, p.count = std::min(all, 8), p.racing = race::state() == race::State::Racing;
    for (int i = 0; i < p.count; ++i) {
        const Track& t = tracks[size_t(top + i)];
        const double best = race::best(top + i);
        snprintf(lengths[i], sizeof lengths[i], "%.1f km   %d gates", t.road.length() / 1000, int(t.gates.size()));
        if (best > 0) timeText(best, bests[i], sizeof bests[i]);
        else snprintf(bests[i], sizeof bests[i], "Not raced yet");
        p.tracks[i] = t.name.c_str(), p.lengths[i] = lengths[i], p.bests[i] = bests[i], p.medals[i] = best > 0 ? t.medal(best) : 3;
    }
    drawPhone(p, screen::view(), frame);
}

int32_t KEROSENE_CALL onEvent(void*, const KeroPhoneEventV1* e) {
    const int all = int(race::tracks().size());
    switch (e->event) {
    case KEROSENE_PHONE_OPENED:
        g_row = race::picked(), g_tab = race::state() == race::State::Racing ? Live : Tracks;
        break;
    case KEROSENE_PHONE_LEFT: g_tab = (g_tab + kTabs - 1) % kTabs; break;
    case KEROSENE_PHONE_RIGHT: g_tab = (g_tab + 1) % kTabs; break;
    case KEROSENE_PHONE_UP: g_row = (g_row + all - 1) % all; break;
    case KEROSENE_PHONE_DOWN: g_row = (g_row + 1) % all; break;
    case KEROSENE_PHONE_SELECT:
        sounds::play("ui_ok", 0.6f);
        if (g_tab == Live) race::stop("You stopped the race.");
        else g_wanted = g_row, api->phone_app_close(ctx, g_app);
        return 0;
    case KEROSENE_PHONE_BACK:
        if (g_tab == Tracks) return 0;  // 0: the app closes
        g_tab = Tracks;
        return 1;                       // 1: it stays, we went back a page of our own
    default: return 0;                  // events that come in a later version
    }
    sounds::play("ui_move", 0.6f);
    return 0;
}
}  // namespace

void start() {
    g_app = 0, g_tab = Tracks, g_wanted = -1;
    if (!kero::can(kero::Phone)) return;
    KeroPhoneAppDescV1 d = {sizeof d};
    d.id = "streetrace", d.name = "Street Race";
    d.icon = KEROSENE_PHONE_ICON_PLAIN;
    d.redraw_hz = 10;  // the clock on the LIVE page. It's only drawn while the app is open
    d.draw = draw, d.event = onEvent;
    if (api->phone_app_add(ctx, &d, &g_app) != KEROSENE_OK) kero::log("the phone app couldn't be added");
}
void tick() {
    if (g_wanted >= 0 && !isOpen()) race::start(g_wanted), g_wanted = -1;
}
void redraw() {
    if (g_app) api->phone_app_redraw(ctx, g_app);
}
bool isOpen() { return kero::can(kero::Phone) && api->phone_is_open(ctx) != KEROSENE_PHONE_IS_CLOSED; }
}  // namespace phone
