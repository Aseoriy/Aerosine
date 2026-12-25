// The simulator's services and dependencies run (KEROSENE_SIM_SERVICES=1, 0.13.5, addon API 1.3). Addons that need
// other addons (KEROSENE_ADDON_REQUIRES): found in one module scan they start dependencies first, optional ones before
// those who'd like them; the rest wait with the reason (not installed, too old, a line that can't be read, a loop, a
// rival, too old a Kerosene) and start the moment they can. Services: calls with JSON in and out, a reply, an error code
// of the provider's own, faults blamed on the provider, calls inside calls (and a loop stopped at 16), from a job, in a
// dependency's init and shutdown; interfaces; service_info, has_addon (versions compared part by part, pre-releases),
// addon_info, the built-in kerosene.*. The events (started, stopped, a service added or removed: what goes is told at
// once). Switching a library off stops what needs it first (latest started first) and brings it back after; a rival
// starts when the other is off; a missing dependency installed later; a module gone; plugins and Lua mods calling
// through kerosene.call on ViceHook's bus; and the shutdown, in reverse order.
#include "kerosene.h"
#include "workshop_harness.h"

#include <dlfcn.h>

#include <functional>

extern "C" void simSetHookVersion(uint32_t v);  // sim.cpp

namespace {
// ---- ViceHook's bus (as events_test.cpp's) -----------------------------------------------------------------------------
using VhHandler = void (*)(const char*, const char*, void*);
struct BusSub { int id; std::string name; VhHandler fn; void* ctx; HMODULE module; };
std::vector<BusSub> gBusSubs;
std::vector<std::pair<std::string, std::string>> gBusQueue, gBusSeen;
int gNextBusId = 1;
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
void busTick() {
    std::vector<std::pair<std::string, std::string>> q;
    q.swap(gBusQueue);
    for (const auto& [n, j] : q) {
        const std::vector<BusSub> subs = gBusSubs;
        for (const BusSub& s : subs)
            if (s.name == "*" || s.name == n) s.fn(n.c_str(), j.c_str(), s.ctx);
    }
}
const std::pair<std::string, std::string>* busLast(const std::string& name) {
    for (size_t i = gBusSeen.size(); i-- > 0;)
        if (gBusSeen[i].first == name) return &gBusSeen[i];
    return nullptr;
}
int keroSubs(const char* name) {
    int c = 0;
    for (const BusSub& s : gBusSubs) c += s.name == name;
    return c;
}

// ---- fake addons: id, name, version, KEROSENE_ADDON_REQUIRES lines, and what their init and shutdown do ----------------
struct F {
    std::string id, name, version;
    std::vector<std::string> reqs;
    char rows[KEROSENE_MAX_REQUIRES + 1][KEROSENE_MAX_REQUIRE] = {};
    const KeroseneApiV1* api = nullptr;
    void* ctx = nullptr;
    int inits = 0, shutdowns = 0;
    uint32_t reason = 99;
    bool failInit = false;
    std::function<void(F&)> onInit, onShutdown;
    std::vector<std::pair<uint32_t, std::vector<uint8_t>>> got;  // events
};
F gF[20];
std::vector<std::string> gOrder;  // "+id": its init ran; "-id": its shutdown ran

template <int N> int32_t KEROSENE_CALL fInfo(KeroseneAddonInfoV1* o) {
    o->abi_major = 1, o->abi_minor = 3;
    snprintf(o->id, sizeof o->id, "%s", gF[N].id.c_str());
    snprintf(o->name, sizeof o->name, "%s", gF[N].name.c_str());
    snprintf(o->version, sizeof o->version, "%s", gF[N].version.c_str());
    return KEROSENE_OK;
}
template <int N> int32_t KEROSENE_CALL fInit(const KeroseneApiV1* a) {
    F& f = gF[N];
    f.api = a, f.ctx = a->context;
    ++f.inits;
    f.reason = a->init_reason;
    gOrder.push_back("+" + f.id);
    if (f.onInit) f.onInit(f);
    return f.failInit ? KEROSENE_ERROR : KEROSENE_OK;
}
template <int N> void KEROSENE_CALL fDown() {
    F& f = gF[N];
    ++f.shutdowns;
    gOrder.push_back("-" + f.id);
    if (f.onShutdown) f.onShutdown(f);
}
template <int N> addons::Module mod() {
    F& f = gF[N];
    for (size_t i = 0; i < f.reqs.size(); ++i) snprintf(f.rows[i], KEROSENE_MAX_REQUIRE, "%s", f.reqs[i].c_str());
    addons::Module m{fInfo<N>, fInit<N>, fDown<N>, 0xA000 + uint64_t(N) * 0x100, f.id + ".asi"};
    if (!f.reqs.empty()) m.reqs = f.rows;
    return m;
}
void KEROSENE_CALL recordEvent(void* user, const KeroEventV1* e) {
    F* f = static_cast<F*>(user);
    std::vector<uint8_t> d;
    if (e->data) d.assign(static_cast<const uint8_t*>(e->data), static_cast<const uint8_t*>(e->data) + e->data_size);
    f->got.push_back({e->type, std::move(d)});
}
int count(const F& f, uint32_t type, const char* who = nullptr, int reason = -1) {
    int c = 0;
    for (const auto& [t, d] : f.got) {
        if (t != type) continue;
        if (who && (type == KEROSENE_EVENT_ADDON_STARTED || type == KEROSENE_EVENT_ADDON_STOPPED)) {
            const auto* e = reinterpret_cast<const KeroAddonEventV1*>(d.data());
            if (strcmp(e->id, who) != 0 || (reason >= 0 && int(e->reason) != reason)) continue;
        }
        if (who && (type == KEROSENE_EVENT_SERVICE_ADDED || type == KEROSENE_EVENT_SERVICE_REMOVED) &&
            strcmp(reinterpret_cast<const KeroServiceEventV1*>(d.data())->name, who) != 0)
            continue;
        ++c;
    }
    return c;
}

// ---- the library's services ----
struct Seen { std::string caller, json; int calls = 0; } gSeen;
int gLoopDepth = 0;
int32_t KEROSENE_CALL svcAdd(void* user, const KeroCallV1* c) {
    F& f = *static_cast<F*>(user);
    char a[32], b[32];
    if (f.api->json_get(f.ctx, c->json, "a", a, sizeof a) != KEROSENE_JSON_NUMBER || f.api->json_get(f.ctx, c->json, "b", b, sizeof b) != KEROSENE_JSON_NUMBER)
        return KEROSENE_BAD_ARG;
    ++gSeen.calls, gSeen.caller = c->caller, gSeen.json = std::string(c->json, c->json_length);
    char out[64];
    snprintf(out, sizeof out, "{\"sum\":%d}", atoi(a) + atoi(b));
    return f.api->call_reply(f.ctx, c, out);
}
int32_t KEROSENE_CALL svcEcho(void* user, const KeroCallV1* c) {
    F& f = *static_cast<F*>(user);
    gSeen.caller = c->caller, gSeen.json = std::string(c->json, c->json_length);
    return f.api->call_reply(f.ctx, c, c->json);
}
int32_t KEROSENE_CALL svcFail(void* user, const KeroCallV1* c) {
    F& f = *static_cast<F*>(user);
    f.api->call_reply(f.ctx, c, "{\"error\":\"nope\"}");
    return 105;  // a code of its own
}
int32_t KEROSENE_CALL svcCrash(void*, const KeroCallV1*) {
    throw 42;  // the simulator's fault (in the game: an access violation, caught the same way)
}
int32_t KEROSENE_CALL svcNested(void* user, const KeroCallV1* c) {
    F& f = *static_cast<F*>(user);
    const char* inner = nullptr;
    const int32_t r = f.api->call(f.ctx, "lib.add", "{\"a\":20,\"b\":1}", &inner);
    if (r != KEROSENE_OK) return r;
    char sum[16];
    f.api->json_get(f.ctx, inner, "sum", sum, sizeof sum);
    char out[64];
    snprintf(out, sizeof out, "{\"inner\":%s,\"doubled\":%d}", sum, atoi(sum) * 2);
    return f.api->call_reply(f.ctx, c, out);
}
int32_t KEROSENE_CALL svcLoop(void* user, const KeroCallV1*) {
    F& f = *static_cast<F*>(user);
    ++gLoopDepth;
    return f.api->call(f.ctx, "lib.loop", nullptr, nullptr);
}
int gBadReply = -1, gGoodReply = -1;
int32_t KEROSENE_CALL svcReplies(void* user, const KeroCallV1* c) {
    F& f = *static_cast<F*>(user);
    gBadReply = f.api->call_reply(f.ctx, c, "{oops");
    f.api->call_reply(f.ctx, c, "1");
    gGoodReply = f.api->call_reply(f.ctx, c, "[2]");  // the last one counts
    return KEROSENE_OK;
}
struct MathV1 {
    uint32_t size;
    int32_t(KEROSENE_CALL* add)(int32_t, int32_t);
};
int32_t KEROSENE_CALL mathAdd(int32_t x, int32_t y) { return x + y; }
const MathV1 kMath{sizeof(MathV1), mathAdd};

int gAppInitSum = -1, gAppDownResult = -1;
int gJobResult = -1;
std::string gJobReply;
void KEROSENE_CALL appJob(void* user) {
    F& f = *static_cast<F*>(user);
    const char* r = nullptr;
    gJobResult = f.api->call(f.ctx, "lib.add", "{\"a\":7,\"b\":8}", &r);
    gJobReply = r ? r : "";
}
}  // namespace

bool servicesTest(WsHarness& h) {
    simVhExports()["eventSubscribe"] = reinterpret_cast<FARPROC>(&busSubscribe);
    simVhExports()["eventUnsubscribe"] = reinterpret_cast<FARPROC>(&busUnsubscribe);
    simVhExports()["eventEmit"] = reinterpret_cast<FARPROC>(&busEmit);
    simSetHookVersion(0x000E01);  // ViceHook 0.14.1: plugins and Lua mods can call services (kerosene.call)
    h.attach();
    // 0.15.0: Kerosene's own services answer Lua mods with no addon there at all
    h.frames(2);
    h.check(keroSubs("kerosene.call") == 1, "with no addon at all, Kerosene listens to kerosene.call");
    busEmit("kerosene.call", "{\"service\":\"kerosene.paths\",\"reply\":\"lua.first\"}");
    busTick(), h.frames(2), busTick();
    h.check(busLast("lua.first") && busLast("lua.first")->second.find("\"result\":0") != std::string::npos && busLast("lua.first")->second.find("tools_dir") != std::string::npos,
            "and a Lua mod gets the folders from kerosene.paths");
    auto logged = [&](const std::string& s, size_t from) { for (size_t i = from; i < h.logs->size(); ++i) if ((*h.logs)[i].find(s) != std::string::npos) return true; return false; };
    auto loggedTimes = [&](const std::string& s, size_t from) { int c = 0; for (size_t i = from; i < h.logs->size(); ++i) c += (*h.logs)[i].find(s) != std::string::npos; return c; };
    auto noted = [&](const std::string& s, size_t from) { for (size_t i = from; i < h.notes->size(); ++i) if ((*h.notes)[i].find(s) != std::string::npos) return true; return false; };
    auto tick = [&] { busTick(); h.frames(1); };
    auto ticks = [&](int n) { for (int i = 0; i < n; ++i) tick(); };
    auto status = [&](F& by, const char* id) { KeroAddonStatusV1 s{}; s.size = sizeof s; return by.api->addon_info(by.ctx, id, &s) == KEROSENE_OK ? int(s.state) : 0; };
    auto reply = [&](F& by, const char* name, const char* json, int32_t* r) { const char* out = nullptr; *r = by.api->call(by.ctx, name, json, &out); return std::string(out ? out : "(none)"); };
    auto pos = [&](const std::string& tag) { for (size_t i = 0; i < gOrder.size(); ++i) if (gOrder[i] == tag) return int(i); return -1; };
    auto lastPos = [&](const std::string& tag) { for (size_t i = gOrder.size(); i-- > 0;) if (gOrder[i] == tag) return int(i); return -1; };

    printf("== 0.13.5 services and dependencies (addon API 1.3)\n");
    // The cast. Library offers services; App needs Library 1.2+ (and would like Extra); Top needs App; Observer hears all.
    F &lib = gF[0], &app = gF[1], &extra = gF[2], &top = gF[3], &obs = gF[4], &needsNew = gF[5], &missing = gF[6], &badLine = gF[7],
      &cyc1 = gF[8], &cyc2 = gF[9], &rival = gF[10], &newKero = gF[11], &nowhere = gF[12], &dup = gF[13], &pre = gF[14],
      &broken = gF[15], &needsBroken = gF[16];
    lib = F{"test.lib", "Library", "1.10.0"};
    lib.onInit = [](F& f) {
        f.api->publish(f.ctx, "lib.add", svcAdd, &f);
        f.api->publish(f.ctx, "lib.echo", svcEcho, &f);
        f.api->publish(f.ctx, "lib.fail", svcFail, &f);
        f.api->publish(f.ctx, "lib.crash", svcCrash, &f);
        f.api->publish(f.ctx, "lib.nested", svcNested, &f);
        f.api->publish(f.ctx, "lib.loop", svcLoop, &f);
        f.api->publish(f.ctx, "lib.replies", svcReplies, &f);
        f.api->publish_interface(f.ctx, "lib.math", &kMath);
    };
    app = F{"test.app", "App", "1.0", {"test.lib >= 1.2", "? test.extra"}};
    app.onInit = [](F& f) {  // what it requires is running in its init: it can call it
        const char* r = nullptr;
        if (f.api->call(f.ctx, "lib.add", "{\"a\":1,\"b\":2}", &r) == KEROSENE_OK) {
            char s[16];
            f.api->json_get(f.ctx, r, "sum", s, sizeof s);
            gAppInitSum = atoi(s);
        }
    };
    app.onShutdown = [](F& f) { gAppDownResult = f.api->call(f.ctx, "lib.add", "{\"a\":1,\"b\":1}", nullptr); };  // still there
    extra = F{"test.extra", "Extra", "2.0"};
    top = F{"test.top", "Top", "1.0", {"test.app"}};
    obs = F{"test.observer", "Observer", "1.0"};
    obs.onInit = [](F& f) {
        for (uint32_t t = KEROSENE_EVENT_ADDON_STARTED; t <= KEROSENE_EVENT_SERVICE_REMOVED; ++t) f.api->subscribe(f.ctx, t, recordEvent, &f);
    };
    needsNew = F{"test.needsnew", "Needs New", "1.0", {"test.lib >= 2"}};
    missing = F{"test.missing", "Missing", "1.0", {"io.nowhere.lib ^1.0"}};
    badLine = F{"test.badline", "Bad Line", "1.0", {"test.lib >= banana"}};
    cyc1 = F{"test.cycle1", "Cycle One", "1.0", {"test.cycle2"}};
    cyc2 = F{"test.cycle2", "Cycle Two", "1.0", {"test.cycle1"}};
    rival = F{"test.rival", "Rival", "1.0", {"! test.extra"}};
    newKero = F{"test.newkero", "New Kero", "1.0", {"kerosene >= 99"}};
    nowhere = F{"io.nowhere.lib", "Nowhere Lib", "1.4"};
    dup = F{"test.dup", "Dup", "1.0"};
    pre = F{"test.pre", "Pre", "2.0.0-beta.2"};
    broken = F{"test.broken", "Broken", "1.0"};
    broken.failInit = true;
    broken.onInit = [](F& f) { f.api->publish(f.ctx, "broken.x", svcEcho, &f); };
    needsBroken = F{"test.needsbroken", "Needs Broken", "1.0", {"test.broken"}};

    printf("-- one module scan: dependencies start first, whatever the order they were found in\n");
    h.check(addons::load(mod<4>()) && obs.inits == 1, "the observer, which needs nothing, starts at once (outside a scan)");
    const size_t l0 = h.logs->size(), n0 = h.notes->size();
    addons::scanBegin();
    bool all = true;
    for (bool ok : {addons::load(mod<3>()), addons::load(mod<1>()), addons::load(mod<2>()), addons::load(mod<0>()), addons::load(mod<5>()),
                    addons::load(mod<6>()), addons::load(mod<7>()), addons::load(mod<8>()), addons::load(mod<9>()), addons::load(mod<10>()),
                    addons::load(mod<11>()), addons::load(mod<14>()), addons::load(mod<15>()), addons::load(mod<16>())})
        all = all && ok;
    h.check(all, "the scan finds them all (none is refused)");
    h.check(top.inits == 0 && app.inits == 0 && lib.inits == 0, "inside the scan nothing starts yet");
    addons::scanEnd();
    h.check(lib.inits == 1 && app.inits == 1 && top.inits == 1 && extra.inits == 1, "at its end: Library, App, Top and Extra start");
    h.check(pos("+test.lib") < pos("+test.app") && pos("+test.app") < pos("+test.top"),
            "Library before App (it needs it), App before Top, though Top and App were found first");
    h.check(pos("+test.extra") >= 0 && pos("+test.extra") < pos("+test.app"), "Extra (App would like it: \"? test.extra\") before App");
    h.check(lib.reason == KEROSENE_INIT_FIRST_START && top.reason == KEROSENE_INIT_FIRST_START, "each with the first-start reason");
    h.check(gAppInitSum == 3, util::fmt("App's init calls Library's lib.add, which is running by then (1 + 2 = %d)", gAppInitSum));
    h.check(logged("test.app requires: test.lib >= 1.2; ? test.extra", l0), "the log lists what an addon requires");
    h.check(logged("addon test.lib 1.10.0 (test.lib.asi): loaded, 0 page(s), 8 service(s)", l0), "and how many services one started with");

    printf("-- what can't start waits, and says why\n");
    auto waits = [&](F& f, const char* why) {
        const bool w = status(obs, f.id.c_str()) == KEROSENE_ADDON_WAITING && f.inits == 0;
        const bool l = logged("addon " + f.id + " 1.0 (" + f.id + ".asi): waiting. " + why, l0);
        h.check(w && l, util::fmt("%s waits: \"%s\"%s%s", f.name.c_str(), why, w ? "" : " (not waiting)", l ? "" : " (not in the log)"));
    };
    waits(needsNew, "Needs Library 2 or later (1.10.0 is here)");
    waits(missing, "Needs io.nowhere.lib 1.0 or later, before 2, which isn't installed");
    waits(badLine, "Its requirement \"test.lib >= banana\" can't be read: \"banana\" isn't a version");
    waits(cyc1, "Needs Cycle Two, which needs it too: one of them must not");
    waits(cyc2, "Needs Cycle One, which needs it too: one of them must not");
    waits(rival, "Can't run beside Extra 2.0: switch one of them off");
    waits(newKero, "Needs Kerosene 99 or later (this is " KEROSENE_VERSION_STRING ")");
    waits(needsBroken, "Needs Broken, which failed to start");
    h.check(noted("Missing is waiting: Needs io.nowhere.lib", n0) && noted("Rival is waiting: Can't run beside Extra", n0),
            "the player is told once for each (a notification), with where to look");
    h.check(logged("addon test.lib: KEROSENE_ADDON_REQUIRES", l0) == false && logged("KEROSENE_ADDON_REQUIRES \"test.lib >= banana\"", l0),
            "the line that can't be read is named in the log");
    h.check(broken.inits == 1 && status(obs, "test.broken") == KEROSENE_ADDON_FAILED, "Broken ran its init, which failed: FAILED");
    h.check(count(obs, KEROSENE_EVENT_SERVICE_ADDED, "broken.x") == 0 && count(obs, KEROSENE_EVENT_SERVICE_REMOVED, "broken.x") == 0,
            "the service it published in that init came and went unheard of");

    printf("-- Addon Settings shows it\n");
    const int setId = addons::settingsMenu();
    ui::push(setId);
    h.frames(1);
    auto rowOf = [&](const std::string& label, int from = 0) {
        auto& it = ui::get(setId).items;
        for (size_t i = size_t(from); i < it.size(); ++i) if (it[i].label == label) return int(i);
        return -1;
    };
    const int mRow = rowOf("Missing");
    const int wRow = rowOf("    Waiting", mRow);
    h.check(mRow >= 0 && wRow == mRow + 2 && ui::get(setId).items[wRow].value() == "Needs io.nowhere.lib 1.0 or later, before 2, which isn't installed",
            "under its switch: Status, then Waiting with the reason");
    h.check(rowOf("    Get io.nowhere.lib", mRow) == wRow + 1, "and a row that opens the Workshop to get what's missing");
    const int aRow = rowOf("App");
    const int rq = rowOf("    Requires", aRow);
    h.check(rq > aRow && ui::get(setId).items[rq].value() == "2" &&
                ui::get(setId).items[rq].desc.find("test.lib >= 1.2: Library 1.10.0, Active") != std::string::npos &&
                ui::get(setId).items[rq].desc.find("? test.extra: Extra 2.0, Active (optional)") != std::string::npos,
            "App's Requires row lists each line with what's there");
    const int lRow = rowOf("Library");
    const int sv = rowOf("    Services", lRow);
    h.check(sv > lRow && ui::get(setId).items[sv].value() == "8" && ui::get(setId).items[sv].desc.find("lib.math, an interface") != std::string::npos,
            "Library's Services row: 8, each named (the interface too)");

    printf("-- calling a service\n");
    int32_t r = -1;
    std::string got = reply(app, "lib.add", "{\"a\":2,\"b\":40}", &r);
    h.check(r == KEROSENE_OK && got == "{\"sum\":42}", util::fmt("call lib.add {a:2,b:40}: OK, {\"sum\":42} (%d, %s)", r, got.c_str()));
    h.check(gSeen.caller == "test.app" && gSeen.json == "{\"a\":2,\"b\":40}", "the service sees the caller's id and the arguments as sent");
    char buf[64];
    const char* rp = nullptr;
    app.api->call(app.ctx, "lib.add", "{\"a\":5,\"b\":5}", &rp);
    h.check(app.api->json_get(app.ctx, rp, "sum", buf, sizeof buf) == KEROSENE_JSON_NUMBER && std::string(buf) == "10", "json_get reads the reply");
    got = reply(app, "lib.echo", nullptr, &r);
    h.check(r == KEROSENE_OK && gSeen.json == "null" && got == "null", "no arguments: the service sees null");
    got = reply(app, "lib.echo", "{\"name\":\"Jo \\\"J\\\"\",\"list\":[1,2,{\"x\":true}]}", &r);
    h.check(got == "{\"name\":\"Jo \\\"J\\\"\",\"list\":[1,2,{\"x\":true}]}", "any JSON goes through untouched, both ways");
    got = reply(app, "lib.fail", "{}", &r);
    h.check(r == 105 && got == "{\"error\":\"nope\"}", util::fmt("a service's own code (105) and its error reply come back (%d, %s)", r, got.c_str()));
    got = reply(app, "lib.add", "{\"a\":\"x\"}", &r);
    h.check(r == KEROSENE_BAD_ARG && got == "null", "a service may refuse its arguments (BAD_ARG), with no reply");
    size_t l1 = h.logs->size();
    h.check(app.api->call(app.ctx, "no.such", "{}", nullptr) == KEROSENE_NOT_FOUND && app.api->call(app.ctx, "no.such", "{}", nullptr) == KEROSENE_NOT_FOUND,
            "a service nobody offers: NOT_FOUND");
    h.check(loggedTimes("addon test.app: call no.such: no running addon offers it", l1) == 1, "logged once, not every call");
    h.check(app.api->call(app.ctx, "lib.add", "{oops", nullptr) == KEROSENE_BAD_ARG && app.api->call(app.ctx, "bad name", "{}", nullptr) == KEROSENE_BAD_ARG &&
                app.api->call(app.ctx, "lib.add", ("\"" + std::string((1u << 20) + 8, 'x') + "\"").c_str(), nullptr) == KEROSENE_BAD_ARG,
            "arguments that aren't JSON, a bad name, past 1 MiB: BAD_ARG");
    l1 = h.logs->size();
    got = reply(app, "lib.crash", "{}", &r);
    h.check(r == KEROSENE_ERROR && got == "null", "a service that faults: ERROR to the caller");
    h.check(logged("addon test.lib faulted in service lib.crash", l1) && !logged("addon test.app faulted", l1) &&
                status(obs, "test.app") == KEROSENE_ADDON_RUNNING,
            "the fault is Library's (counted against it), not the caller's");
    got = reply(app, "lib.nested", "{}", &r);
    h.check(r == KEROSENE_OK && got == "{\"inner\":21,\"doubled\":42}", util::fmt("a service calling another inside: both answer (%s)", got.c_str()));
    l1 = h.logs->size();
    gLoopDepth = 0;
    const int32_t loopR = app.api->call(app.ctx, "lib.loop", nullptr, nullptr);
    h.check(loopR == KEROSENE_LIMIT && gLoopDepth == 16, util::fmt("a service calling itself: stopped at 16 deep, LIMIT (%d deep, %d)", gLoopDepth, loopR));
    h.check(logged("more than 16 calls inside each other", l1), "and the log says why");
    got = reply(app, "lib.replies", "{}", &r);
    h.check(gBadReply == KEROSENE_BAD_ARG && gGoodReply == KEROSENE_OK && got == "[2]", "call_reply: JSON that isn't, refused; the last reply counts");
    h.check(lib.api->call_reply(lib.ctx, reinterpret_cast<const KeroCallV1*>(&kMath), "{}") == KEROSENE_BAD_HANDLE, "call_reply outside a call: BAD_HANDLE");
    h.check(app.api->post_job(app.ctx, "calls lib", appJob, &app) == KEROSENE_OK, "a job is posted");
    for (int i = 0; i < 30 && gJobResult < 0; ++i) h.frames(1);
    h.check(gJobResult == KEROSENE_OK && gJobReply == "{\"sum\":15}", "and a call from inside a job works too");

    printf("-- publishing: names, rivals, limits\n");
    h.check(addons::load(mod<13>()) && dup.api->publish(dup.ctx, "lib.add", svcEcho, &dup) == KEROSENE_DUPLICATE_ID, "a name another addon has: DUPLICATE_ID");
    h.check(dup.api->publish(dup.ctx, "kerosene.mine", svcEcho, &dup) == KEROSENE_BAD_ARG && dup.api->publish(dup.ctx, "a b", svcEcho, &dup) == KEROSENE_BAD_ARG &&
                dup.api->publish(dup.ctx, "dup.null", nullptr, &dup) == KEROSENE_BAD_ARG && dup.api->publish_interface(dup.ctx, "dup.null", nullptr) == KEROSENE_BAD_ARG,
            "kerosene.*, a bad name, no function or no table: BAD_ARG");
    {
        util::Ini ini;
        addons::writeSettings(ini);
        ini.seti("addon_max_services", 3);
        addons::readSettings(ini);
        int okN = 0, lim = 0;
        for (int i = 0; i < 5; ++i) {
            const int32_t e = dup.api->publish(dup.ctx, util::fmt("dup.s%d", i).c_str(), svcEcho, &dup);
            okN += e == KEROSENE_OK, lim += e == KEROSENE_LIMIT;
        }
        h.check(okN == 3 && lim == 2, util::fmt("Max Services (3 here): the 4th is LIMIT (%d ok, %d over)", okN, lim));
        ini.seti("addon_max_services", 64);
        addons::readSettings(ini);
        h.check(dup.api->unpublish(dup.ctx, "dup.s0") == KEROSENE_OK && dup.api->unpublish(dup.ctx, "dup.s0") == KEROSENE_NOT_FOUND &&
                    dup.api->unpublish(dup.ctx, "lib.add") == KEROSENE_NOT_FOUND,
                "unpublish: yours goes (NOT_FOUND the second time); another's can't be taken away");
    }

    printf("-- interfaces, and finding things out\n");
    const MathV1* m = static_cast<const MathV1*>(app.api->get_interface(app.ctx, "lib.math"));
    h.check(m && m->size == sizeof(MathV1) && m->add(40, 2) == 42, "get_interface: Library's table; calling through it works (40 + 2)");
    h.check(!app.api->get_interface(app.ctx, "lib.add") && !app.api->get_interface(app.ctx, "no.such"), "a function or nothing isn't an interface: NULL");
    h.check(app.api->call(app.ctx, "lib.math", "{}", nullptr) == KEROSENE_BAD_ARG, "and an interface can't be called");
    KeroServiceInfoV1 si{};
    si.size = sizeof si;
    h.check(app.api->service_info(app.ctx, "lib.add", &si) == KEROSENE_OK && std::string(si.provider) == "test.lib" && std::string(si.version) == "1.10.0" &&
                si.kind == KEROSENE_SERVICE_FUNCTION,
            "service_info lib.add: Library 1.10.0's function");
    h.check(app.api->service_info(app.ctx, "lib.math", &si) == KEROSENE_OK && si.kind == KEROSENE_SERVICE_INTERFACE, "lib.math: an interface");
    h.check(app.api->service_info(app.ctx, "kerosene.addons", &si) == KEROSENE_OK && std::string(si.provider) == "kerosene", "kerosene.addons: Kerosene's own");
    h.check(app.api->service_info(app.ctx, "no.such", &si) == KEROSENE_NOT_FOUND, "nothing: NOT_FOUND");
    si.size = 4;
    h.check(app.api->service_info(app.ctx, "lib.add", &si) == KEROSENE_BAD_ARG, "a size too small: BAD_ARG");
    struct Has { const char* req; int want; } has[] = {
        {"test.lib", 1}, {"test.lib >= 1.9", 1}, {"test.lib >= 1.10.0", 1}, {"test.lib < 1.9", 0}, {"test.lib >= 1.10.1", 0}, {"test.lib 1.10.1", 0},
        {"test.lib = 1.10", 1}, {"test.lib ^1.2", 1}, {"test.lib ^2", 0}, {"test.lib v1.2", 1}, {"test.lib>=1.2,<2", 1}, {"test.lib >= 1.2 < 1.10", 0},
        {"test.lib *", 1}, {"kerosene >= 0.13.5", 1}, {"kerosene > 99", 0}, {"test.missing", 0}, {"! test.lib", 0}, {"? test.lib", 1},
        {"test.pre >= 2.0.0", 0}, {"test.pre >= 2.0.0-beta.1", 1}, {"test.pre >= 2.0.0-beta.10", 0}, {"test.pre < 2.0.0", 1}, {"test.pre > 2.0.0-alpha", 1},
        {"test.pre >= 2.0.0-beta.2+build.5", 1}, {"test.lib >= banana", 0}, {"", 0}, {"no.such", 0},
    };
    int hasOk = 0;
    std::string hasBad;
    for (const Has& x : has) {
        const int got1 = app.api->has_addon(app.ctx, x.req);
        if (got1 == x.want) ++hasOk;
        else hasBad += util::fmt(" [%s: %d]", x.req, got1);
    }
    h.check(hasOk == int(sizeof has / sizeof has[0]), util::fmt("has_addon: %d of %d requirement lines answer right (part by part, ^, pre-releases, kerosene)%s", hasOk,
                                                               int(sizeof has / sizeof has[0]), hasBad.c_str()));
    KeroAddonStatusV1 st{};
    st.size = sizeof st;
    h.check(app.api->addon_info(app.ctx, "test.lib", &st) == KEROSENE_OK && st.state == KEROSENE_ADDON_RUNNING && std::string(st.name) == "Library" &&
                std::string(st.version) == "1.10.0",
            "addon_info: Library 1.10.0, running");
    h.check(app.api->addon_info(app.ctx, "kerosene", &st) == KEROSENE_OK && std::string(st.version) == KEROSENE_VERSION_STRING, "kerosene: Kerosene itself");
    h.check(app.api->addon_info(app.ctx, "io.nowhere.lib", &st) == KEROSENE_NOT_FOUND, "one that isn't installed: NOT_FOUND");
    got = reply(app, "kerosene.version", nullptr, &r);
    h.check(r == KEROSENE_OK && got.find(util::fmt("\"api\":\"1.%u\"", KEROSENE_ADDON_ABI_MINOR)) != std::string::npos && got.find(KEROSENE_VERSION_STRING) != std::string::npos,
            util::fmt("kerosene.version (%s)", got.c_str()));
    got = reply(app, "kerosene.paths", nullptr, &r);
    h.check(r == KEROSENE_OK && got.find("\"tools_dir\":") != std::string::npos && got.find("\"game_dir\":") != std::string::npos,
            util::fmt("kerosene.paths (%s)", got.c_str()));
    got = reply(app, "kerosene.addons", nullptr, &r);
    h.check(got.find("{\"id\":\"test.app\",\"name\":\"App\",\"version\":\"1.0\",\"state\":\"running\",\"requires\":[\"test.lib >= 1.2\",\"? test.extra\"]}") != std::string::npos &&
                got.find("\"id\":\"test.missing\"") != std::string::npos && got.find("\"state\":\"waiting\",\"why\":\"Needs io.nowhere.lib") != std::string::npos,
            "kerosene.addons: every addon, its state, why it waits and what it requires");
    got = reply(app, "kerosene.services", nullptr, &r);
    h.check(got.find("{\"name\":\"lib.add\",\"provider\":\"test.lib\",\"kind\":\"function\"}") != std::string::npos &&
                got.find("{\"name\":\"lib.math\",\"provider\":\"test.lib\",\"kind\":\"interface\"}") != std::string::npos,
            "kerosene.services: each with who offers it");

    printf("-- the events: what comes is told next frame, what goes at once\n");
    h.check(count(obs, KEROSENE_EVENT_ADDON_STARTED, "test.lib") == 1 && count(obs, KEROSENE_EVENT_ADDON_STARTED, "test.top") == 1 &&
                count(obs, KEROSENE_EVENT_ADDON_STARTED, "test.observer") == 0,
            "the observer heard Library and Top start (not itself)");
    h.check(count(obs, KEROSENE_EVENT_SERVICE_ADDED, "lib.add") == 1 && count(obs, KEROSENE_EVENT_SERVICE_ADDED, "lib.math") == 1,
            "and each service Library published in its init");
    lib.api->publish(lib.ctx, "lib.late", svcEcho, &lib);
    h.check(count(obs, KEROSENE_EVENT_SERVICE_ADDED, "lib.late") == 0, "a service published later: not told inside the call");
    h.frames(1);
    h.check(count(obs, KEROSENE_EVENT_SERVICE_ADDED, "lib.late") == 1, "but on the next frame");
    h.check(lib.api->unpublish(lib.ctx, "lib.late") == KEROSENE_OK && count(obs, KEROSENE_EVENT_SERVICE_REMOVED, "lib.late") == 1,
            "unpublished: SERVICE_REMOVED at once (before the caller goes on)");
    lib.api->publish(lib.ctx, "lib.blink", svcEcho, &lib);
    lib.api->unpublish(lib.ctx, "lib.blink");
    h.frames(1);
    h.check(count(obs, KEROSENE_EVENT_SERVICE_REMOVED, "lib.blink") == 1 && count(obs, KEROSENE_EVENT_SERVICE_ADDED, "lib.blink") == 0,
            "one that came and went in a frame: only its going is told");
    ticks(1);
    h.check(keroSubs("kerosene.call") == 1, "with services offered on ViceHook 0.14.1, Kerosene listens to kerosene.call");
    h.check(busLast("kerosene.addon_started") && busLast("kerosene.service_removed") &&
                busLast("kerosene.service_removed")->second == "{\"name\":\"lib.blink\",\"provider\":\"test.lib\",\"kind\":\"function\"}",
            "and plugins and Lua mods hear the same on the bus (kerosene.addon_started, kerosene.service_removed...)");

    printf("-- plugins and Lua mods call services through kerosene.call\n");
    busEmit("kerosene.call", "{\"service\":\"lib.add\",\"args\":{\"a\":1,\"b\":2},\"reply\":\"lua.sum\",\"id\":7}");
    ticks(2);
    const auto* ls = busLast("lua.sum");
    h.check(ls && ls->second == "{\"service\":\"lib.add\",\"result\":0,\"reply\":{\"sum\":3},\"id\":7}",
            util::fmt("lib.add from a Lua mod: the answer comes back on the bus as lua.sum, with its id (%s)", ls ? ls->second.c_str() : "nothing"));
    h.check(gSeen.caller.empty(), "the service sees the caller \"\" (not an addon)");
    busEmit("kerosene.call", "{\"service\":\"no.such\",\"reply\":\"lua.none\"}");
    busEmit("kerosene.call", "{\"service\":\"kerosene.version\",\"reply\":\"lua.ver\"}");
    l1 = h.logs->size();
    busEmit("kerosene.call", "{\"service\":\"lib.add\",\"args\":{\"a\":1,\"b\":1},\"reply\":\"player_died\"}");
    busEmit("kerosene.call", "[1,2]");
    ticks(2);
    h.check(busLast("lua.none") && busLast("lua.none")->second == "{\"service\":\"no.such\",\"result\":10,\"reply\":null,\"id\":null}",
            "one nobody offers: result 10 (KEROSENE_NOT_FOUND)");
    h.check(busLast("lua.ver") && busLast("lua.ver")->second.find(util::fmt("\"api\":\"1.%u\"", KEROSENE_ADDON_ABI_MINOR)) != std::string::npos, "the built-in kerosene.version too");
    h.check(!busLast("player_died") && logged("can't be a reply's name", l1) && logged("kerosene.call: not a JSON object", l1),
            "a reply named as a game event, or a call that isn't an object: refused, logged");

    printf("-- switching Library off stops what needs it first, then brings it back\n");
    const size_t o1 = gOrder.size();
    const size_t n1 = h.notes->size();
    gAppDownResult = -1;
    auto flip = [&](const char* name, bool on) { auto& it = ui::get(setId).items[rowOf(name)]; *it.b = on; it.fn(); h.frames(2); };
    ui::push(setId);
    h.frames(1);
    flip("Library", false);
    std::vector<std::string> stops(gOrder.begin() + long(o1), gOrder.end());
    std::string so;
    for (const std::string& x : stops) so += x + " ";
    h.check(stops.size() == 3 && stops[0] == "-test.top" && stops[1] == "-test.app" && stops[2] == "-test.lib",
            util::fmt("Top stops, then App, then Library: latest started first (%s)", so.c_str()));
    h.check(gAppDownResult == KEROSENE_OK, "App's shutdown could still call Library (it was still running)");
    h.check(noted("Also stopped: Top, App (needs Library)", n1), "the player is told what else stopped");
    h.check(status(obs, "test.app") == KEROSENE_ADDON_WAITING && status(obs, "test.top") == KEROSENE_ADDON_WAITING && status(obs, "test.lib") == KEROSENE_ADDON_OFF,
            "App and Top wait; Library is off");
    h.check(count(obs, KEROSENE_EVENT_ADDON_STOPPED, "test.top", KEROSENE_STOPPED_WAITING) == 1 && count(obs, KEROSENE_EVENT_ADDON_STOPPED, "test.app", KEROSENE_STOPPED_WAITING) == 1 &&
                count(obs, KEROSENE_EVENT_ADDON_STOPPED, "test.lib", KEROSENE_STOPPED_OFF) == 1 && count(obs, KEROSENE_EVENT_SERVICE_REMOVED, "lib.add") == 1,
            "the observer heard each stop with its reason (waiting, off), and Library's services go");
    h.check(obs.api->call(obs.ctx, "lib.add", "{\"a\":1,\"b\":1}", nullptr) == KEROSENE_NOT_FOUND && !obs.api->get_interface(obs.ctx, "lib.math"),
            "its services can't be called any more, nor its interface had");
    h.frames(2);
    const int appW = rowOf("    Waiting", rowOf("App"));
    h.check(appW > 0 && ui::get(setId).items[appW].value() == "Needs Library, which is switched off", "App's row: Needs Library, which is switched off");
    const size_t o2 = gOrder.size();
    flip("Library", true);
    std::vector<std::string> starts(gOrder.begin() + long(o2), gOrder.end());
    h.check(starts.size() == 3 && starts[0] == "+test.lib" && starts[1] == "+test.app" && starts[2] == "+test.top", "on again: Library, App, Top start, in that order");
    h.check(lib.reason == KEROSENE_INIT_REENABLED && app.reason == KEROSENE_INIT_DEPENDENCY && top.reason == KEROSENE_INIT_DEPENDENCY,
            "Library with the re-enabled reason; App and Top with KEROSENE_INIT_DEPENDENCY");
    h.check(app.api->call(app.ctx, "lib.add", "{\"a\":2,\"b\":2}", nullptr) == KEROSENE_OK, "and the calls work again");

    printf("-- a rival starts when the other is off; an optional one may come and go\n");
    flip("Extra", false);
    h.check(rival.inits == 1 && status(obs, "test.rival") == KEROSENE_ADDON_RUNNING, "Extra off: Rival (\"! test.extra\") starts");
    h.check(status(obs, "test.app") == KEROSENE_ADDON_RUNNING, "App, which only would like Extra, keeps running");
    flip("Extra", true);
    h.check(status(obs, "test.extra") == KEROSENE_ADDON_WAITING, "Extra on again: now it waits");
    const int exW = rowOf("    Waiting", rowOf("Extra"));
    h.check(exW > 0 && ui::get(setId).items[exW].value() == "Rival can't run beside it: switch one of them off", "Rival can't run beside it, says its row");
    flip("Rival", false);
    h.check(status(obs, "test.extra") == KEROSENE_ADDON_RUNNING, "Rival off: Extra starts");

    printf("-- what's missing, installed later\n");
    h.check(addons::load(mod<12>()), "io.nowhere.lib 1.4 is found (a rescan after it was installed)");
    h.check(missing.inits == 1 && missing.reason == KEROSENE_INIT_FIRST_START && status(obs, "test.missing") == KEROSENE_ADDON_RUNNING,
            "Missing starts at once, for the first time");

    printf("-- a module that goes away\n");
    std::vector<uint64_t> present;
    for (int i = 0; i < 20; ++i)
        if (i != 0) present.push_back(0xA000 + uint64_t(i) * 0x100);
    addons::reap(present);  // Library's .asi is gone
    h.check(status(obs, "test.lib") == 0 && status(obs, "test.app") == KEROSENE_ADDON_WAITING && status(obs, "test.top") == KEROSENE_ADDON_WAITING,
            "Library gone: App and Top wait for it again");
    h.check(count(obs, KEROSENE_EVENT_ADDON_STOPPED, "test.lib", KEROSENE_STOPPED_GONE) == 1, "the observer heard: gone");
    h.frames(2);
    const int appW2 = rowOf("    Waiting", rowOf("App"));
    h.check(appW2 > 0 && ui::get(setId).items[appW2].value() == "Needs Library 1.2 or later, which isn't installed" &&
                rowOf("    Get test.lib", rowOf("App")) == appW2 + 1,
            "App: Needs Library 1.2 or later, which isn't installed (and a row to get it)");
    // App's missing id is the dependency's own id: the Workshop's addon ids are the addons' ids.
    ticks(2);
    h.check(keroSubs("kerosene.call") == 1, "other addons still offer services: Kerosene still listens to kerosene.call");
    simSetHookVersion(0x000E00);
    ticks(2);
    h.check(keroSubs("kerosene.call") == 0, "on ViceHook 0.14.0 it never listens (listening there makes the game stutter)");
    simSetHookVersion(0x000E01);

    printf("-- examples\\library-addon: Wallet and Bounties, built from their own sources\n");
    if (const char* exdir = getenv("KEROSENE_SIM_EXAMPLES")) {
        auto open = [&](const char* name, uint64_t base, const char* file) {
            void* so = dlopen((std::string(exdir) + "/" + name).c_str(), RTLD_NOW | RTLD_LOCAL);
            addons::Module m{};
            if (!so) return m;
            m.info = reinterpret_cast<KeroseneAddonInfoFn>(dlsym(so, "kerosene_addon_info"));
            m.init = reinterpret_cast<KeroseneAddonInitFn>(dlsym(so, "kerosene_addon_init"));
            m.shutdown = reinterpret_cast<KeroseneAddonShutdownFn>(dlsym(so, "kerosene_addon_shutdown"));
            m.manifest = static_cast<const KeroseneAddonManifestV1*>(dlsym(so, "kerosene_addon_manifest"));
            m.reqs = static_cast<const char (*)[KEROSENE_MAX_REQUIRE]>(dlsym(so, "kerosene_addon_requires"));
            m.base = base, m.file = file;
            return m;
        };
        const addons::Module wallet = open("libwallet.so", 0xB100, "Wallet.asi"), bounties = open("libbounties.so", 0xB200, "Bounties.asi");
        h.check(wallet.init && bounties.init && wallet.reqs && bounties.reqs, "both built, each exporting its requirement list");
        const size_t le = h.logs->size(), ne = h.notes->size();
        addons::scanBegin();
        addons::load(bounties);  // found first: it waits for Wallet
        addons::load(wallet);
        addons::scanEnd();
        int wAt = -1, bAt = -1;
        for (size_t i = le; i < h.logs->size(); ++i) {
            if ((*h.logs)[i].find("addon io.github.you.wallet 1.2.0 (Wallet.asi): loaded, 1 page(s), 4 service(s)") != std::string::npos) wAt = int(i);
            if ((*h.logs)[i].find("addon io.github.you.bounties 1.0.0 (Bounties.asi): loaded") != std::string::npos) bAt = int(i);
        }
        h.check(wAt >= 0 && bAt > wAt, "Wallet starts first with its 4 services, then Bounties (which needs it, and was found first)");
        got = reply(obs, "wallet.balance", nullptr, &r);
        const long long start = atoll(got.c_str() + got.find(':') + 1);
        h.check(r == KEROSENE_OK && got.find("{\"cash\":") == 0, util::fmt("any addon can ask Wallet: wallet.balance %s", got.c_str()));
        h.wanted(2);
        ticks(3);
        h.wanted(0);
        ticks(3);
        h.check(noted(util::fmt("Bounty: $500 for losing the police. Cash: $%lld", start + 500), ne), "losing 2 stars: Bounties calls wallet.give, $500");
        got = reply(obs, "wallet.take", "{\"amount\":999999,\"why\":\"a yacht\"}", &r);
        h.check(r == 100 && got.find("\"error\":\"not enough\"") != std::string::npos, "wallet.take of too much: its own code (WALLET_NOT_ENOUGH, 100)");
        h.check(reply(obs, "wallet.take", "{\"amount\":20,\"why\":\"a snack\"}", &r) == util::fmt("{\"cash\":%lld}", start + 480) && r == KEROSENE_OK,
                "wallet.take $20: done");
        h.check(reply(obs, "wallet.give", "{\"amount\":-5}", &r) == "null" && r == KEROSENE_BAD_ARG, "wallet.give of -5: BAD_ARG (called wrongly)");
        ui::push(setId);
        h.frames(2);
        const size_t ns = h.notes->size();
        flip("Wallet", false);
        h.check(noted("Also stopped: Bounties (needs Wallet)", ns), "Wallet switched off: Bounties stops first, and the player is told");
        flip("Wallet", true);
        KeroAddonStatusV1 bs{};
        bs.size = sizeof bs;
        h.check(obs.api->addon_info(obs.ctx, "io.github.you.bounties", &bs) == KEROSENE_OK && bs.state == KEROSENE_ADDON_RUNNING, "on again: Bounties is back too");
    } else {
        printf("    (KEROSENE_SIM_EXAMPLES isn't set: the examples weren't built for this run)\n");
    }

    printf("-- the end: addons stop latest started first\n");
    std::vector<std::pair<uint64_t, std::string>> running;  // by the order they started
    std::vector<std::string> plus;
    for (const std::string& x : gOrder)
        if (x[0] == '+') plus.push_back(x.substr(1));
    std::vector<std::string> expect;  // the running ones, by their latest start, latest first
    for (size_t i = plus.size(); i-- > 0;) {
        const std::string& id = plus[i];
        if (status(obs, id.c_str()) == KEROSENE_ADDON_RUNNING && std::find(expect.begin(), expect.end(), id) == expect.end()) expect.push_back(id);
    }
    const size_t o3 = gOrder.size();
    addons::shutdown();
    std::vector<std::string> ends;
    for (size_t i = o3; i < gOrder.size(); ++i) ends.push_back(gOrder[i].substr(1));
    std::string a1, a2;
    for (const std::string& x : expect) a1 += x + " ";
    for (const std::string& x : ends) a2 += x + " ";
    h.check(!ends.empty() && ends == expect, util::fmt("shutdown order is the start order reversed (%s)", a2.c_str()));
    (void)lastPos;
    return true;
}
