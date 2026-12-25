// Teaches: how other addons and Lua mods start a race and hear how it went.
// What each function is for is in the .h file of the same name.
#include "share.h"

#include "kero.h"
#include "race.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace share {
namespace {
using kero::api;
using kero::ctx;
int g_wanted = -1;  // the track another addon asked for
bool g_stop;

// A name can have a quote in it, and then "%s" makes broken JSON. json_quote writes it so that it's always right, quotes included.
struct Quoted {
    char text[256];
    explicit Quoted(const char* s) { api->json_quote(ctx, s, text, sizeof text); }
};

int32_t KEROSENE_CALL startService(void*, const KeroCallV1* call) {
    char value[128];
    const int32_t kind = api->json_get(ctx, call->json, "track", value, sizeof value);
    const auto& tracks = race::tracks();
    int found = kind == KEROSENE_JSON_NONE ? race::picked() : -1;
    if (kind == KEROSENE_JSON_NUMBER) found = atoi(value) - 1;
    if (kind == KEROSENE_JSON_STRING)
        for (size_t i = 0; i < tracks.size(); ++i)
            if (tracks[i].name == value) found = int(i);
    if (found < 0 || found >= int(tracks.size())) return KEROSENE_NOT_FOUND;
    g_wanted = found;  // this runs inside the other addon's call, maybe in its job: only note it, and do it in our own tick
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL stopService(void*, const KeroCallV1*) {
    g_stop = true;
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL statusService(void*, const KeroCallV1* call) {
    static const char* const names[] = {"idle", "to_start", "countdown", "racing", "finished"};
    const int i = race::picked();
    char json[512];
    snprintf(json, sizeof json, "{\"state\":\"%s\",\"track\":%s,\"best\":%.2f,\"tracks\":%d}", names[int(race::state())],
             Quoted(race::tracks()[size_t(i)].name.c_str()).text, race::best(i), int(race::tracks().size()));
    return api->call_reply(ctx, call, json);
}
}  // namespace

void start() {
    g_wanted = -1, g_stop = false;
    api->publish(ctx, "streetrace.start", startService, nullptr);
    api->publish(ctx, "streetrace.stop", stopService, nullptr);
    api->publish(ctx, "streetrace.status", statusService, nullptr);
}
void tick() {
    if (g_stop) race::stop(nullptr);
    if (g_wanted >= 0) race::start(g_wanted);
    g_stop = false, g_wanted = -1;
}

void started(const char* track, int gates) {
    char json[400];
    snprintf(json, sizeof json, "{\"track\":%s,\"gates\":%d}", Quoted(track).text, gates);
    api->emit_event(ctx, "streetrace.started", json);
}
void gate(int number, double seconds) {
    char json[80];
    snprintf(json, sizeof json, "{\"gate\":%d,\"seconds\":%.2f}", number, seconds);
    api->emit_event(ctx, "streetrace.gate", json);
}
void finished(const char* track, double seconds, int medal, bool record) {
    static const char* const names[] = {"gold", "silver", "bronze", "none"};
    char json[400];
    snprintf(json, sizeof json, "{\"track\":%s,\"seconds\":%.2f,\"medal\":\"%s\",\"record\":%s}", Quoted(track).text, seconds, names[medal], record ? "true" : "false");
    api->emit_event(ctx, "streetrace.finished", json);
}
void stopped() { api->emit_event(ctx, "streetrace.stopped", "{}"); }

int prize(int dollars) {
    // The Wallet addon (examples\library-addon) is optional: KEROSENE_NOT_FOUND only means that nobody pays.
    char json[80];
    snprintf(json, sizeof json, "{\"amount\":%d,\"why\":\"a street race\"}", dollars);
    return api->call(ctx, "wallet.give", json, nullptr) == KEROSENE_OK ? dollars : 0;
}
}  // namespace share
