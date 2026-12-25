// The simulator's events run (KEROSENE_SIM_EVENTS=1, 0.13.5, addon API 1.3). The game's events come from Kerosene's own
// watch of the game (the player dies and lives again, gets into a car and out, the stars, an autosave), never from
// ViceHook's event bus: on ViceHook 0.14.0 any subscription there makes ViceHook search the game's script heaps twice
// a second (the stutter of 2026-12-17). So on 0.14.0 Kerosene subscribes to nothing there; on 0.14.1 only to what
// addons ask for (mission_started and mission_ended by name, "*" for plugins' and Lua mods' events), and lets go when
// they stop. Then named events between addons (sender, JSON, patterns, never back to the sender, never twice when the
// bus echoes them), from a "Lua mod", Kerosene's own kerosene.* onto the bus, refusals, the queue's cap, json_get /
// json_quote, unsubscribing and an addon going away. The bus is a stand-in that delivers at the next tick, as ViceHook.
#include "kerosene.h"
#include "workshop_harness.h"

#include <map>

extern "C" void simSetHookVersion(uint32_t v);  // sim.cpp (in its extern "C" block of ViceHook stand-ins)

namespace {
// ---- ViceHook's bus, as its main.h describes it -----------------------------------------------------------------------
using VhHandler = void (*)(const char*, const char*, void*);
struct BusSub { int id; std::string name; VhHandler fn; void* ctx; HMODULE module; };
std::vector<BusSub> gBusSubs;
std::vector<std::pair<std::string, std::string>> gBusQueue, gBusSeen;  // waiting; every one emitted, ever
int gNextBusId = 1;
int gSaving = 0;  // autosaveRunning
int busSubscribe(HMODULE m, const char* name, VhHandler fn, void* ctx) {
    if (!name || !fn) return 0;
    gBusSubs.push_back({gNextBusId, name, fn, ctx, m});
    return gNextBusId++;
}
BOOL busUnsubscribe(int id) {
    for (size_t i = 0; i < gBusSubs.size(); ++i)
        if (gBusSubs[i].id == id) { gBusSubs.erase(gBusSubs.begin() + long(i)); return TRUE; }
    return FALSE;
}
BOOL busEmit(const char* name, const char* json) {
    gBusQueue.push_back({name, json ? json : "null"});
    gBusSeen.push_back(gBusQueue.back());
    return TRUE;
}
int eventsAutosaveRunning() { return gSaving; }  // not autosaveRunning: ViceHook's main.h declares that one
// The start of ViceHook's next tick: every waiting event to every handler of its name or "*".
void busTick() {
    std::vector<std::pair<std::string, std::string>> q;
    q.swap(gBusQueue);
    for (const auto& [n, j] : q) {
        const std::vector<BusSub> subs = gBusSubs;
        for (const BusSub& s : subs)
            if (s.name == "*" || s.name == n) s.fn(n.c_str(), j.c_str(), s.ctx);
    }
}
int busSeen(const std::string& name) {
    int c = 0;
    for (const auto& e : gBusSeen) c += e.first == name;
    return c;
}
const HMODULE kKerosene = reinterpret_cast<HMODULE>(0x5000);
int keroSubs(const char* name = nullptr) {  // Kerosene's subscriptions on the bus (to NAME; without one, all but kerosene.call,
    int c = 0;                               // which is always there since 0.15.0)
    for (const BusSub& s : gBusSubs) c += s.module == kKerosene && (name ? s.name == name : s.name != "kerosene.call");
    return c;
}

// ---- two addons ------------------------------------------------------------------------------------------------------
struct Got { uint32_t type; std::vector<uint8_t> data; std::string name, json, sender; };
struct Fake {
    const KeroseneApiV1* api = nullptr;
    std::vector<Got> got;
    int32_t subNamedAll = 0, subChat = 0, subLua = 0, subMission[2] = {0, 0};
    int count(uint32_t type) const { int c = 0; for (const Got& g : got) c += g.type == type; return c; }
    int named(const std::string& n) const { int c = 0; for (const Got& g : got) c += g.type == KEROSENE_EVENT_NAMED && g.name == n; return c; }
    const Got* last(uint32_t type) const { for (size_t i = got.size(); i-- > 0;) if (got[i].type == type) return &got[i]; return nullptr; }
    const Got* lastNamed(const std::string& n) const { for (size_t i = got.size(); i-- > 0;) if (got[i].type == KEROSENE_EVENT_NAMED && got[i].name == n) return &got[i]; return nullptr; }
} gA, gB;

void KEROSENE_CALL record(void* user, const KeroEventV1* e) {
    Fake* f = static_cast<Fake*>(user);
    Got g;
    g.type = e->type;
    if (e->type == KEROSENE_EVENT_NAMED) {
        const auto* n = static_cast<const KeroNamedEventV1*>(e->data);
        g.name = n->name, g.json = std::string(n->json, n->json_length), g.sender = n->sender;
    } else if (e->data) {
        g.data.assign(static_cast<const uint8_t*>(e->data), static_cast<const uint8_t*>(e->data) + e->data_size);
    }
    f->got.push_back(std::move(g));
}
template <class T> T as(const Got* g) { T t{}; if (g && g->data.size() == sizeof t) memcpy(&t, g->data.data(), sizeof t); return t; }

int32_t KEROSENE_CALL infoA(KeroseneAddonInfoV1* o) {
    o->abi_major = 1, o->abi_minor = 3;
    snprintf(o->id, sizeof o->id, "test.events.a"), snprintf(o->name, sizeof o->name, "Events A"), snprintf(o->version, sizeof o->version, "1.0");
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL initA(const KeroseneApiV1* a) {
    gA.api = a;
    for (uint32_t t = KEROSENE_EVENT_PLAYER_SPAWNED; t <= KEROSENE_EVENT_SAVE_DONE; ++t) {
        const int32_t s = a->subscribe(a->context, t, record, &gA);
        if (t == KEROSENE_EVENT_MISSION_STARTED) gA.subMission[0] = s;
        if (t == KEROSENE_EVENT_MISSION_ENDED) gA.subMission[1] = s;
    }
    gA.subNamedAll = a->subscribe(a->context, KEROSENE_EVENT_NAMED, record, &gA);  // every name
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL infoB(KeroseneAddonInfoV1* o) {
    o->abi_major = 1, o->abi_minor = 3;
    snprintf(o->id, sizeof o->id, "test.events.b"), snprintf(o->name, sizeof o->name, "Events B"), snprintf(o->version, sizeof o->version, "1.0");
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL initB(const KeroseneApiV1* a) {
    gB.api = a;
    a->subscribe(a->context, KEROSENE_EVENT_PLAYER_DIED, record, &gB);
    gB.subChat = a->subscribe_named(a->context, "chat.*", record, &gB);
    gB.subLua = a->subscribe_named(a->context, "lua.ping", record, &gB);
    return KEROSENE_OK;
}
void KEROSENE_CALL quiet() {}
}  // namespace

bool eventsTest(WsHarness& h) {
    simVhExports()["eventSubscribe"] = reinterpret_cast<FARPROC>(&busSubscribe);
    simVhExports()["eventUnsubscribe"] = reinterpret_cast<FARPROC>(&busUnsubscribe);
    simVhExports()["eventEmit"] = reinterpret_cast<FARPROC>(&busEmit);
    simVhExports()["autosaveRunning"] = reinterpret_cast<FARPROC>(&eventsAutosaveRunning);
    simSetHookVersion(0x000E00);  // ViceHook 0.14.0, the release
    h.attach();
    auto loggedSince = [&](const std::string& s, size_t from) { for (size_t i = from; i < h.logs->size(); ++i) if ((*h.logs)[i].find(s) != std::string::npos) return true; return false; };
    auto tick = [&] { busTick(); h.frames(1); };  // the bus's tick, then Kerosene's frame, which delivers
    auto ticks = [&](int n) { for (int i = 0; i < n; ++i) tick(); };

    printf("== 0.13.5 game events and named events (addon API 1.3)\n");
    printf("-- ViceHook 0.14.0: Kerosene never subscribes to its bus (any subscription there makes the game stutter)\n");
    h.check(keroSubs() == 0, "with no addon listening: no subscription on the bus");
    const size_t l0 = h.logs->size();
    addons::Module ma{infoA, initA, quiet, 0x7B00, "EventsA.asi"}, mb{infoB, initB, quiet, 0x7C00, "EventsB.asi"};
    h.check(addons::load(ma) && addons::load(mb), "two addons that listen to everything load");
    h.check(gA.subNamedAll > 0 && gB.subChat > 0 && gA.subMission[0] > 0, "subscribe, subscribe(NAMED) and subscribe_named give handles");
    ticks(3);
    h.check(keroSubs() == 0, util::fmt("with them listening to every event: still none (%d)", keroSubs()));
    h.check(loggedSince("mission events need ViceHook 0.14.1", l0), "the log says mission events need ViceHook 0.14.1");
    h.check(loggedSince("Lua mods' events reach addons with ViceHook 0.14.1", l0), "and that plugins' and Lua mods' events do too");
    void* ca = gA.api->context;
    void* cb = gB.api->context;

    printf("-- the game's events, from Kerosene's own watch\n");
    h.playerDead(true);
    ticks(2);
    const KeroPlayerEventV1 died = as<KeroPlayerEventV1>(gA.last(KEROSENE_EVENT_PLAYER_DIED));
    h.check(gA.count(KEROSENE_EVENT_PLAYER_DIED) == 1 && died.ped[0] == h.playerId() && died.model == h.playerModel(),
            util::fmt("dying: PLAYER_DIED once, with the player's ped and model (%llx, %llx)", (unsigned long long)died.ped[0], (unsigned long long)died.model));
    h.check(gB.count(KEROSENE_EVENT_PLAYER_DIED) == 1, "and to the other addon that subscribed");
    h.check(gA.count(KEROSENE_EVENT_PLAYER_SPAWNED) == 0, "no spawn while dead");
    h.playerDead(false);
    ticks(2);
    h.check(gA.count(KEROSENE_EVENT_PLAYER_SPAWNED) == 1 && gB.count(KEROSENE_EVENT_PLAYER_SPAWNED) == 0, "alive again: PLAYER_SPAWNED, only to who asked");
    h.check(gA.count(KEROSENE_EVENT_PLAYER_DIED) == 1, "and dying was told once");
    const uint64_t car = h.vehicle(true);
    ticks(2);
    const KeroVehicleEventV1 in = as<KeroVehicleEventV1>(gA.last(KEROSENE_EVENT_VEHICLE_ENTERED));
    h.check(gA.count(KEROSENE_EVENT_VEHICLE_ENTERED) == 1 && in.vehicle[0] == car && in.model != 0 && in.driver == 1,
            util::fmt("into a car: VEHICLE_ENTERED with it, its model and the driver's seat (%llx, %u)", (unsigned long long)in.model, in.driver));
    h.vehicle(false);
    ticks(2);
    const KeroVehicleEventV1 out = as<KeroVehicleEventV1>(gA.last(KEROSENE_EVENT_VEHICLE_EXITED));
    h.check(gA.count(KEROSENE_EVENT_VEHICLE_EXITED) == 1 && out.vehicle[0] == car && out.model == in.model && out.driver == 1,
            "out: VEHICLE_EXITED names the car left, and that they drove it");
    h.wanted(3);
    ticks(2);
    KeroWantedEventV1 w = as<KeroWantedEventV1>(gA.last(KEROSENE_EVENT_WANTED_CHANGED));
    h.check(w.level == 3 && w.was == 0, util::fmt("3 stars: WANTED_CHANGED 3, was 0 (%d, %d)", w.level, w.was));
    h.wanted(0);
    ticks(2);
    w = as<KeroWantedEventV1>(gA.last(KEROSENE_EVENT_WANTED_CHANGED));
    h.check(w.level == 0 && w.was == 3 && gA.count(KEROSENE_EVENT_WANTED_CHANGED) == 2, "lost: 0, was 3");
    gSaving = 1;
    ticks(2);
    gSaving = -1;  // ViceHook can't tell for a moment: nothing
    ticks(2);
    gSaving = 0;
    ticks(2);
    h.check(gA.count(KEROSENE_EVENT_SAVE_STARTED) == 1 && gA.count(KEROSENE_EVENT_SAVE_DONE) == 1, "an autosave: SAVE_STARTED, then SAVE_DONE");
    busEmit("mission_started", "{}");
    busEmit("player_died", "{}");
    ticks(2);
    h.check(gA.count(KEROSENE_EVENT_MISSION_STARTED) == 0 && gA.count(KEROSENE_EVENT_PLAYER_DIED) == 1,
            "the bus's own game events don't reach addons (Kerosene isn't listening)");
    h.check(gA.named("player_died") == 0, "the game's events aren't named events too");

    printf("-- named events between addons (no bus needed)\n");
    const size_t seen0 = gBusSeen.size();
    const int32_t r = gA.api->emit_event(ca, "chat.message", "{\"text\":\"hi\",\"n\":[1,2,3],\"who\":{\"name\":\"Jo\"}}");
    h.check(r == KEROSENE_OK, util::fmt("emit_event: OK (%d)", r));
    h.check(gB.named("chat.message") == 0, "not delivered inside the call");
    h.check(gBusSeen.size() == seen0 + 1 && gBusSeen.back().first == "chat.message", "and onto ViceHook's bus for plugins and Lua mods (sending is fine on 0.14.0)");
    ticks(2);
    const Got* m = gB.lastNamed("chat.message");
    h.check(gB.named("chat.message") == 1 && m && m->sender == "test.events.a", util::fmt("the other addon has it once, from test.events.a (%d)", gB.named("chat.message")));
    h.check(gA.named("chat.message") == 0, "never back to the addon that sent it");
    char buf[128];
    if (m) {
        int32_t k = gB.api->json_get(cb, m->json.c_str(), "text", buf, sizeof buf);
        h.check(k == KEROSENE_JSON_STRING && std::string(buf) == "hi", util::fmt("json_get \"text\": the string hi (%d, %s)", k, buf));
        k = gB.api->json_get(cb, m->json.c_str(), "n.#", buf, sizeof buf);
        h.check(k == KEROSENE_JSON_NUMBER && std::string(buf) == "3", util::fmt("json_get \"n.#\": 3 items (%s)", buf));
        k = gB.api->json_get(cb, m->json.c_str(), "who", buf, sizeof buf);
        h.check(k == KEROSENE_JSON_OBJECT && std::string(buf) == "{\"name\":\"Jo\"}", util::fmt("json_get \"who\": the object, compact (%s)", buf));
        h.check(gB.api->json_get(cb, m->json.c_str(), "nope", buf, sizeof buf) == KEROSENE_JSON_NONE && !*buf, "json_get: nothing there is NONE");
    }
    const uint32_t qn = gA.api->json_quote(ca, "Jo \"Jay\"\n", buf, sizeof buf);
    h.check(std::string(buf) == "\"Jo \\\"Jay\\\"\\n\"" && qn == strlen(buf), util::fmt("json_quote escapes for snprintf (%s)", buf));
    gB.api->emit_event(cb, "chat.typing", "{\"on\":true}");
    gB.api->emit_event(cb, "other.thing", nullptr);
    ticks(2);
    h.check(gA.named("chat.typing") == 1 && gA.lastNamed("chat.typing")->sender == "test.events.b", "every name to the addon that asked for all of them");
    h.check(gA.named("other.thing") == 1 && gA.lastNamed("other.thing")->json == "null", "a NULL JSON arrives as null");
    h.check(gB.named("chat.typing") == 0, "not back to its sender (B listens to chat.*)");
    busEmit("lua.ping", "{\"n\":1}");
    ticks(2);
    h.check(gB.named("lua.ping") == 0, "a Lua mod's event doesn't come in on 0.14.0 (Kerosene isn't listening)");

    printf("-- Kerosene's own events onto the bus\n");
    const int open0 = busSeen("kerosene.menu_opened");
    h.tap(VK_F7); h.frames(2);
    h.tap(VK_F7); h.frames(2);
    h.check(busSeen("kerosene.menu_opened") == open0 + 1 && busSeen("kerosene.menu_closed") >= 1, "kerosene.menu_opened / kerosene.menu_closed on the bus");

    printf("-- ViceHook 0.14.1: Kerosene listens, but only to what addons ask for\n");
    simSetHookVersion(0x000E01);
    ticks(2);
    h.check(keroSubs("*") == 1 && keroSubs("mission_started") == 1 && keroSubs("mission_ended") == 1 && keroSubs() == 3,
            util::fmt("\"*\" for named events, and the two mission names (%d subscriptions)", keroSubs()));
    h.check(keroSubs("player_died") == 0 && keroSubs("wanted_changed") == 0, "nothing for the game's other events: Kerosene's watch has them");
    h.check(loggedSince("addons: test.events.a asked for mission events", l0), "the log names the addon that asked for missions, and what it costs");
    busEmit("mission_started", "{}");
    tick();
    busEmit("mission_ended", "{}");
    ticks(2);
    h.check(gA.count(KEROSENE_EVENT_MISSION_STARTED) == 1 && gA.count(KEROSENE_EVENT_MISSION_ENDED) == 1,
            util::fmt("mission_started and mission_ended: once each, not again through \"*\" (%d, %d)", gA.count(KEROSENE_EVENT_MISSION_STARTED), gA.count(KEROSENE_EVENT_MISSION_ENDED)));
    busEmit("player_died", "{}");
    busEmit("wanted_changed", "{\"level\":5,\"was\":0}");
    ticks(2);
    h.check(gA.count(KEROSENE_EVENT_PLAYER_DIED) == 1 && gA.count(KEROSENE_EVENT_WANTED_CHANGED) == 2, "ViceHook's own game events through \"*\" are left to the watch: no doubles");
    busEmit("lua.ping", "{\"n\":2}");
    busEmit("chat.message", "{\"text\":\"from lua\"}");
    ticks(2);
    const Got* lua = gB.lastNamed("chat.message");
    h.check(gB.named("lua.ping") == 1 && gB.lastNamed("lua.ping")->sender.empty(), "lua.ping from the bus: an exact name, no sender");
    h.check(lua && lua->json == "{\"text\":\"from lua\"}" && lua->sender.empty() && gB.named("chat.message") == 2, "a Lua mod's chat.message reaches the addon");
    gA.api->emit_event(ca, "chat.message", "{\"text\":\"echo\"}");
    ticks(3);  // the bus hands it back to Kerosene too: it mustn't arrive twice
    h.check(gB.named("chat.message") == 3, util::fmt("an addon's event the bus hands back arrives once (%d)", gB.named("chat.message")));
    tick();
    h.check(gA.named("kerosene.menu_opened") == 0 && gA.named("mission_started") == 0, "kerosene.* and the game's names aren't named events for addons");

    printf("-- refusals and limits\n");
    const size_t l1 = h.logs->size();
    h.check(gA.api->emit_event(ca, "player_died", "{}") == KEROSENE_BAD_ARG, "the game's event names are taken");
    h.check(gA.api->emit_event(ca, "kerosene.teleported", "{}") == KEROSENE_BAD_ARG && gA.api->emit_event(ca, "mod_loaded", "{}") == KEROSENE_BAD_ARG,
            "so are kerosene.* and ViceMenu's");
    h.check(gA.api->emit_event(ca, "bad name", "{}") == KEROSENE_BAD_ARG && gA.api->emit_event(ca, "", "{}") == KEROSENE_BAD_ARG &&
                gA.api->emit_event(ca, std::string(129, 'a').c_str(), "{}") == KEROSENE_BAD_ARG,
            "a name with a space, empty, or past 128");
    h.check(gA.api->emit_event(ca, "chat.bad", "{oops") == KEROSENE_BAD_ARG && loggedSince("not JSON", l1), "JSON that isn't, refused and logged");
    h.check(gA.api->emit_event(ca, "chat.big", ("\"" + std::string(33000, 'x') + "\"").c_str()) == KEROSENE_BAD_ARG, "past 32 KiB");
    h.check(gA.api->subscribe_named(ca, "chat*x", record, &gA) == 0 && gA.api->subscribe_named(ca, "a b", record, &gA) == 0, "subscribe_named: a * only at the end");
    int full = 0, ok = 0;
    for (int i = 0; i < 2000 && !full; ++i) {
        const int32_t e = gA.api->emit_event(ca, "chat.flood", "{}");
        ok += e == KEROSENE_OK, full += e == KEROSENE_QUEUE_FULL;
    }
    h.frames(1);
    h.check(full == 1 && ok >= 256 && gB.named("chat.flood") == ok, util::fmt("a flood: queued up to the cap (%d), then KEROSENE_QUEUE_FULL; all queued ones arrive", ok));
    h.frames(1);
    h.check(gA.api->emit_event(ca, "chat.flood", "{}") == KEROSENE_OK, "the next frame takes more");
    gBusQueue.clear();

    printf("-- unsubscribing lets go of the bus too\n");
    h.check(gA.api->unsubscribe(ca, gA.subMission[0]) == KEROSENE_OK && gA.api->unsubscribe(ca, gA.subMission[1]) == KEROSENE_OK, "unsubscribe the missions");
    ticks(2);
    h.check(keroSubs("mission_started") == 0 && keroSubs("mission_ended") == 0 && keroSubs("*") == 1, "Kerosene drops the mission names (ViceHook's check stops)");
    h.check(gB.api->unsubscribe(cb, gB.subChat) == KEROSENE_OK, "unsubscribe a named subscription");
    const int before = gB.named("chat.message");
    gA.api->emit_event(ca, "chat.message", "{}");
    ticks(2);
    h.check(gB.named("chat.message") == before, "and its names stop coming");
    gB.api->unsubscribe(cb, gB.subLua);
    gA.api->unsubscribe(ca, gA.subNamedAll);
    ticks(2);
    h.check(keroSubs() == 0, util::fmt("no named subscriptions left: Kerosene is off the bus (%d)", keroSubs()));
    addons::reap({0x7C00});  // A's module is gone; B stays
    ticks(2);
    h.playerDead(true);
    ticks(2);
    h.playerDead(false);
    ticks(2);
    h.check(gB.count(KEROSENE_EVENT_PLAYER_DIED) == 2, "the addon still running is told of a death");
    simSetHookVersion(0x000E00);
    return true;
}
