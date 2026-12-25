// The simulator's API Test run (KEROSENE_SIM_APITEST=1, 0.13.5): examples\api-test-addon, the addon that puts addon
// API 1.3 through everything, loaded as it is (with its partner) into a simulated game with ViceHook's event bus. Its
// own automatic run must pass every check twice; then its by-hand pages are driven (game events, hotkeys, its widgets
// switched on, the stress tests), and the addon must still be running and its results.txt written.
#include "kerosene.h"
#include "workshop_harness.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <deque>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

extern "C" void simSetHookVersion(uint32_t v);  // sim.cpp

#define APITEST_SIM 1
namespace apitest_main {
#include "../../examples/api-test-addon/api_test_addon.cpp"
}
#undef AT_VERSION
#undef AT_MAIN_ID
#undef AT_PARTNER_ID
#undef AT_ID
#undef AT_NAME
#undef INFO_ROW
#define APITEST_PARTNER 1
namespace apitest_partner {
#include "../../examples/api-test-addon/api_test_addon.cpp"
}

namespace {
// ViceHook's event bus, as in events_test.cpp: delivered at the next tick.
using VhHandler = void (*)(const char*, const char*, void*);
struct BusSub { int id; std::string name; VhHandler fn; void* ctx; };
std::vector<BusSub> gSubs;
std::vector<std::pair<std::string, std::string>> gQueue;
int gNextId = 1, gBusEmitted = 0;
int busSubscribe(HMODULE, const char* name, VhHandler fn, void* ctx) {
    if (!name || !fn) return 0;
    gSubs.push_back({gNextId, name, fn, ctx});
    return gNextId++;
}
BOOL busUnsubscribe(int id) {
    for (size_t i = 0; i < gSubs.size(); ++i)
        if (gSubs[i].id == id) { gSubs.erase(gSubs.begin() + long(i)); return TRUE; }
    return FALSE;
}
BOOL busEmit(const char* name, const char* json) {
    gQueue.push_back({name, json ? json : "null"});
    ++gBusEmitted;
    return TRUE;
}
void busTick() {
    std::vector<std::pair<std::string, std::string>> q;
    q.swap(gQueue);
    for (const auto& [n, j] : q) {
        const std::vector<BusSub> subs = gSubs;
        for (const BusSub& s : subs)
            if (s.name == "*" || s.name == n) s.fn(n.c_str(), j.c_str(), s.ctx);
    }
}
}  // namespace

bool apitestTest(WsHarness& h) {
    simVhExports()["eventSubscribe"] = reinterpret_cast<FARPROC>(&busSubscribe);
    simVhExports()["eventUnsubscribe"] = reinterpret_cast<FARPROC>(&busUnsubscribe);
    simVhExports()["eventEmit"] = reinterpret_cast<FARPROC>(&busEmit);
    simSetHookVersion(0x000E00);  // ViceHook 0.14.0, the release (and the user's own game)
    h.attach();
    auto frame = [&](int n) { for (int i = 0; i < n; ++i) { busTick(); h.frames(1); } };
    namespace M = apitest_main;
    namespace P = apitest_partner;

    printf("== 0.13.5 API Test addon (examples\\api-test-addon)\n");
    addons::Module partner{P::at_info, P::at_init, P::at_shutdown, 0x7D00, "APITestPartner.asi"};
    addons::Module main{M::at_info, M::at_init, M::at_shutdown, 0x7E00, "APITest.asi"};
    partner.reqs = P::at_requires, main.reqs = M::at_requires;  // as KEROSENE_ADDON_REQUIRES exports them
    h.check(addons::load(partner), "API Test Partner loads");
    h.check(addons::load(main), "API Test loads");
    frame(5);
    h.check(gSubs.empty(), util::fmt("on ViceHook 0.14.0 nothing subscribes to its event bus, even with API Test listening to "
                                     "everything (%d subscriptions)", int(gSubs.size())));
    simSetHookVersion(0x000E02);  // 0.14.2: Kerosene may listen now, but only to what's asked
    frame(3);
    auto subTo = [&](const char* n) { int c = 0; for (const BusSub& b : gSubs) c += b.name == n; return c; };
    h.check(subTo("mission_started") == 0 && subTo("mission_ended") == 0,
            "on ViceHook 0.14.2, API Test doesn't make ViceHook look for missions (its Listen for Story Missions is off)");
    h.check(subTo("*") == 1, "(it does listen for plugins' and Lua mods' named events: that costs nothing)");
    M::A->subscribe(M::C, KEROSENE_EVENT_MISSION_STARTED, M::onEvent, nullptr);
    frame(2);
    h.check(subTo("mission_started") == 1, "an addon asking for missions starts it, as it should");
    simSetHookVersion(0x000E00);
    frame(2);

    auto run = [&](const char* which) {
        M::runAll();
        for (int i = 0; i < 2000 && M::g_stage != M::DONE; ++i) frame(1);
        h.check(M::g_stage == M::DONE, util::fmt("%s run finished (%s)", which, M::g_lastRun.c_str()));
        int fails = 0;
        for (const M::Result& r : M::g_res)
            if (r.status == "FAIL") { ++fails; printf("    FAIL  [%s] %s  -- %s\n", r.section.c_str(), r.name.c_str(), r.detail.c_str()); }
            else if (r.status == "SKIP") printf("    skip  [%s] %s  -- %s\n", r.section.c_str(), r.name.c_str(), r.detail.c_str());
        h.check(fails == 0 && M::g_pass > 500, util::fmt("%s run: %d passed, %d failed, %d skipped", which, M::g_pass, M::g_fail, M::g_skip));
    };
    run("first");
    if (getenv("KEROSENE_SIM_APITEST_INFO"))
        for (const M::Result& r : M::g_res)
            if (r.status == "INFO" || r.status == "PASS") printf("    %s  [%s] %s  -- %s\n", r.status.c_str(), r.section.c_str(), r.name.c_str(), r.detail.c_str());
    std::ifstream rf(h.root + "mods/Kerosene/addons/kerosene.apitest/results.txt");
    std::stringstream rs;
    rs << rf.rdbuf();
    h.check(rs.str().find("PASS  json_quote") != std::string::npos, "results.txt written, with every call of the API");

    printf("-- by hand: game events, hotkeys, widgets\n");
    h.playerDead(true);
    h.wanted(2);
    h.vehicle(true);
    frame(3);
    h.playerDead(false);
    frame(2);
    h.check(M::g_seen[KEROSENE_EVENT_PLAYER_DIED].count == 1 && M::g_seen[KEROSENE_EVENT_WANTED_CHANGED].last.find("2 stars (was 0)") == 0,
            "Game Events page: died, and 2 stars (was 0)");
    h.check(M::g_seen[KEROSENE_EVENT_VEHICLE_ENTERED].last.find("driver") != std::string::npos, util::fmt("vehicle entered: %s", M::g_seen[KEROSENE_EVENT_VEHICLE_ENTERED].last.c_str()));
    h.tap(VK_F7); frame(3); h.tap(VK_F7); frame(3);
    h.check(M::g_seen[KEROSENE_EVENT_MENU_OPENED].count >= 1 && M::g_seen[KEROSENE_EVENT_MENU_CLOSED].count >= 1, "menu opened and closed ticked off");
    // Ctrl+Shift+J: the In a Vehicle hotkey (we're in one); Ctrl+Shift+P: the polled one
    for (int vk : {'J', 'P'}) {
        h.key(VK_CONTROL, true), h.key(VK_SHIFT, true), frame(1);
        h.key(vk, true), frame(2), h.key(vk, false), frame(1);
        h.key(VK_SHIFT, false), h.key(VK_CONTROL, false), frame(2);
    }
    h.check(M::g_hkVehicleN == 1, util::fmt("In a Vehicle hotkey in a vehicle (%d)", M::g_hkVehicleN));
    h.check(M::g_hkPolledN == 1, util::fmt("Polled hotkey seen with hotkey_state (%d)", M::g_hkPolledN));
    h.check(M::g_lastKey.find("0x50") != std::string::npos, "Last Key readout: " + M::g_lastKey);

    printf("-- every widget on, the stress tests at their biggest\n");
    M::g_galleryOn = M::g_markersOn = M::g_clickOn = M::g_inputOn = M::g_stressOn = true;
    for (KeroHud w : {M::g_gallery, M::g_markers, M::g_click, M::g_inputHud, M::g_stressHud}) M::A->hud_set_visible(M::C, w, 1);
    M::g_stressShapes = 20000, M::g_stressTexts = 2000, M::g_liveSize = 1024;
    M::g_floodUntil = M::g_hkChurnUntil = M::g_hudChurnUntil = M::g_texChurnUntil = M::g_now + 0.5;
    const auto t0 = std::chrono::steady_clock::now();
    frame(30);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    h.check(M::g_floodSent > 0 && M::g_floodFull > 0, util::fmt("event flood: %ld sent, queue full %ld times", M::g_floodSent, M::g_floodFull));
    h.check(M::g_churned > 0 && M::g_churnFailed == 0, util::fmt("churn: %ld made and removed, %ld failed", M::g_churned, M::g_churnFailed));
    printf("    30 frames with everything on: %.0f ms\n", ms);
    M::g_liveSize = 128, M::g_stressShapes = M::g_stressTexts = 0;
    M::writeResults();
    frame(5);
    run("second (after the stress)");
    h.check(P::g_got > 300, util::fmt("the partner heard %d events", P::g_got));
    h.check(gSubs.empty(), "and still nothing on the bus afterwards");
    return true;
}
