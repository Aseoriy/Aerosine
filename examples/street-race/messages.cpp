// Teaches: the game's own text, and buttons to press.
// What each function is for is in the .h file of the same name.
#include "messages.h"

#include "kero.h"

#include <cstring>
#include <deque>
#include <string>

namespace messages {
namespace {
using kero::api;
using kero::can;
using kero::ctx;
char g_task[128], g_lastTask[128];
bool g_asked;

std::deque<std::string> g_waiting;
double g_rest;  // seconds until the next one may go

// Kerosene drops a corner message that comes less than 0.4 seconds after the last one. So they wait for each other here.
void corner(const char* text) {
    if (g_waiting.size() < 4) g_waiting.push_back(text);
}
}  // namespace

void task(const char* text) {
    if (can(kero::Objective)) {
        if (api->game_show(ctx, KEROSENE_GAME_OBJECTIVE, text, nullptr) != KEROSENE_OK) return;  // nothing happens while it's up already
    } else if (strcmp(text, g_task) != 0) {
        corner(text);
    }
    strncpy_s(g_task, text, _TRUNCATE), strncpy_s(g_lastTask, text, _TRUNCATE);
}
void tick(double seconds) {
    g_rest -= seconds;
    if (g_waiting.empty() || g_rest > 0) return;
    api->notify(ctx, g_waiting.front().c_str());
    g_waiting.pop_front(), g_rest = 0.5;
}
void taskDone() {
    if (g_task[0] && can(kero::Objective)) api->game_hide(ctx, KEROSENE_GAME_OBJECTIVE, 0);
    g_task[0] = 0;
}
void say(const char* text) {
    if (!can(kero::Subtitle) || api->game_show(ctx, KEROSENE_GAME_SUBTITLE, text, nullptr) != KEROSENE_OK) corner(text);
}
void news(const char* text) {
    KeroGameOptionsV1 o = {sizeof o};  // the first field is the struct's size: it tells Kerosene which version you know. All the others are 0
    o.place = 1;  // always the same place: a new line takes the old one's, so they never pile up
    if (!can(kero::Notice) || api->game_show(ctx, KEROSENE_GAME_NOTICE, text, &o) != KEROSENE_OK) corner(text);
}
void help(const char* text) {
    KeroGameOptionsV1 o = {sizeof o};
    o.title = "Street Race";
    if (!can(kero::Hint) || api->game_show(ctx, KEROSENE_GAME_HINT, text, &o) != KEROSENE_OK) corner(text);
}
void askAgain() {
    if (!can(kero::Prompt)) return;
    KeroGameOptionsV1 o = {sizeof o};
    o.place = KEROSENE_GAME_BUTTON_X;  // not Y: a button still does what it does in the game, and that one can be "get out"
    api->game_show(ctx, KEROSENE_GAME_PROMPT, "Race again", &o);
    o.place = KEROSENE_GAME_BUTTON_B;
    api->game_show(ctx, KEROSENE_GAME_PROMPT, "Close", &o);
    g_asked = true;
}
int answer() {
    if (!g_asked) return 0;
    const int32_t button = api->game_poll(ctx, KEROSENE_GAME_PROMPT, 0);  // only seen in the frame it's pressed: ask in every tick
    return button == KEROSENE_GAME_BUTTON_X ? 1 : button == KEROSENE_GAME_BUTTON_B ? 2 : 0;
}
void hide() {
    taskDone();
    if (g_asked) api->game_hide(ctx, KEROSENE_GAME_PROMPT, 0);
    g_asked = false;
}
bool gameHasTask() {
    if (!can(kero::Objective)) return false;
    KeroGameInfoV1 now = {sizeof now};
    if (api->game_info(ctx, KEROSENE_GAME_OBJECTIVE, 0, &now) != KEROSENE_OK) return false;
    // Not ours, not our last one on its way out, and not another addon's in front of ours.
    return now.line[0] && !now.covered && strcmp(now.line, g_task) != 0 && strcmp(now.line, g_lastTask) != 0;
}
}  // namespace messages
