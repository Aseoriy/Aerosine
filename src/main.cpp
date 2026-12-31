// Kerosene - entry point. Two script fibers: the UI fiber (input, menu, per-frame features, HUD) never
// waits; the worker fiber (jobs.cpp) runs anything that has to wait for the game. Only one copy of Kerosene runs a
// game (instance.cpp): any other copy's UI fiber waits in instance::waitForTurn and does nothing.
#include "kerosene.h"
#include "aero_extras.h"
#include "aero_filter.h"
#include "aero_filter_kits.h"
#include "aero_law.h"
#include "aero_profiles.h"
#include "aero_saves.h"
#include "aero_mycar.h"
#include "aero_road.h"
#include "aero_playtime.h"
#include "aero_scenes.h"
#include "surface_grip.h"
#include "drivetrain.h"
#include "undo.h"
#include "vhx.h"
#include "fulltest.h"

#include <chrono>

HMODULE g_module = nullptr;
bool g_unloaded = false;

// The version, where update.bat and install.bat /list read it from Kerosene.asi without loading it (older builds are
// read by their "v<version>" string). Kept in the file by the linker's /include below.
extern "C" {
extern const char kerosene_version_marker[];
const char kerosene_version_marker[] = "AEROSINE-VERSION:" AEROSINE_VERSION_STRING ":";
}
#ifdef _MSC_VER
#pragma comment(linker, "/include:kerosene_version_marker")
#endif

namespace {
// ---- Per-frame timings (0.11.1, settings.ini perf_log=1) -------------------------------------------------------------
// What each of Kerosene's per-frame steps costs on the game's script thread, logged every 10 s (ViceHook.log, "perf:"):
// the whole frame's average and worst, and the five steps that took the most. Off: nothing is timed (one flag read a step).
namespace perf {
bool g_on = false;
struct Step { const char* name; double sum, worst; };
Step g_steps[64];
int g_count = 0;
double g_frameSum = 0, g_frameWorst = 0, g_since = -1;
int g_frames = 0;
std::chrono::steady_clock::time_point g_frameStart;
void addMs(const char* name, double ms) {
    for (int i = 0; i < g_count; ++i)
        if (g_steps[i].name == name) {
            g_steps[i].sum += ms;
            g_steps[i].worst = std::max(g_steps[i].worst, ms);
            return;
        }
    if (g_count < 64) g_steps[g_count++] = {name, ms, ms};
}
void add(const char* name, std::chrono::steady_clock::time_point t0) {
    addMs(name, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
}
void frameStart() { if (g_on) g_frameStart = std::chrono::steady_clock::now(); }
void frameEnd(double now) {
    if (!g_on) return;
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - g_frameStart).count();
    g_frameSum += ms;
    g_frameWorst = std::max(g_frameWorst, ms);
    ++g_frames;
    if (g_since < 0) g_since = now;
    if (now - g_since < 10.0 || g_frames == 0) return;
    Step top[5] = {};
    for (int i = 0; i < g_count; ++i) {
        Step s = g_steps[i];
        for (int k = 0; k < 5; ++k)
            if (!top[k].name || s.sum > top[k].sum) std::swap(s, top[k]);
    }
    std::string line;
    for (const Step& t : top)
        if (t.name) line += util::fmt("%s%s %.3f ms avg, %.2f worst", line.empty() ? "" : "; ", t.name, t.sum / g_frames, t.worst);
    util::log("perf: %d frames in %.0f s (%.1f a second): Aerosine %.3f ms a frame on average, %.2f ms at worst. Most: %s", g_frames,
              now - g_since, g_frames / (now - g_since), g_frameSum / g_frames, g_frameWorst, line.c_str());
    g_count = 0;
    g_frameSum = g_frameWorst = 0;
    g_frames = 0;
    g_since = now;
}
}  // namespace perf
#define PERF(name, call) \
    do { \
        if (!perf::g_on) { call; break; } \
        const auto perfT0_ = std::chrono::steady_clock::now(); \
        call; \
        perf::add(name, perfT0_); \
    } while (0)

// The menu (0.11.0 reorganized): eleven pages on one screen, in the order they're reached for. Player holds what's about
// you (Wardrobe, Model Changer and Animations too), Vehicle what's about the car you're in, Teleport every way to move
// yourself, Spawner every way to make someone or something appear, World the world (Time & Weather too). Each feature
// is in one place; Addons shows only while there's an addon.
void buildMenus() {
    const int home = ui::create("Main Menu", "main_menu");  // id 0: where the menu opens
    const int wardrobeM = wardrobe::buildMenu();
    const int animsM = anims::buildMenu();
    const int modelChangerM = peds::buildMenu();
    const int playerM = player::buildMenu(wardrobeM, modelChangerM, animsM);
    const int weaponsM = weapons::buildMenu();
    const int vehicleM = vehicles::buildOptions();
    const int locs = locations::buildMenu();
    const int teleportM = bookmarks::buildMenu();
    const int vspawner = vehicles::buildSpawner();
    const int guardsM = bodyguards::buildMenu();
    const int spawnerM = ui::create("Spawner", "spawner");
    const int timeM = world::buildTime();
    const int worldM = world::buildWorld(timeM);
    // Aerosine: the content filter, its own page on the main menu (outfit covers after its master switch).
    aerofilter::addRowsHook(aerofilterkits::addRows);
    aerofilterkits::setCutsceneCheck(&aerofilter::cutscenePlaying);
    const int filterM = aerofilter::buildMenu();
    // Aerosine: Saltline's rows and pages.
    {
        const int policeM = aerolaw::buildMenu();
        ui::get(playerM).link("Police", policeM, "Stealth, Clean Record (a thorough Never Wanted) and Cops Forget.");
        aeromycar::addRow(ui::get(vehicleM));
        const int scenesM = aeroscenes::buildMenu();
        ui::get(worldM).link("Scenes", scenesM, "Skip the cutscene playing now, how fast cutscenes play, and a log of the scenes the game plays.");
        aeroextras::addPlayerRows(playerM);
        aeroextras::addVehicleRows(vehicleM);
        aeroroad::addVehicleRows(vehicleM);
        aeroextras::addTeleportRows(teleportM);
        aeroextras::addWorldRows(worldM);
    }
    const int npcM = npc::buildMenu();
    const int visualsM = visuals::buildMenu();
    const int creator = freecam::buildMenu();
    const int spoonerM = spooner::buildMenu();
    const int sandboxM = sandbox::buildMenu();
    const int mission = world::buildMission();
    mtimers::addItems(mission);                   // 0.15.5: Pause Mission Timers, the page's last rows
    const int addonsM = addons::buildMenu();
    const int workshopM = workshop::buildMenu();  // 0.13.5
    hud::buildMenu();                             // 0.13.5: Settings > HUD Widgets (linked by settingsm)
    const int settingsM = settingsm::buildMenu();
    const int favoritesM = favorites::buildMenu();  // 0.13.0
    const int searchM = search::buildMenu();        // 0.13.0: last, so every page it searches exists
    (void)locs;

    ui::get(spawnerM)
        .link("Vehicle Spawner", vspawner, "Every vehicle by category, with police, coast guard, military and taxi "
              "versions. Spawn inside, no trackers, despawn the previous one.")
        .link("Ped Spawner", peds::spawnerMenu(), "Any ped in front of you: story characters, police, gangs, animals, by "
              "category or by name, and dressed as you like.")
        .link("Bodyguards", guardsM, "Armed guards that follow you, ride with you and fight anyone who comes for you.")
        .link("Spawn by Hash", hashspawn::buildMenu(), "Spawn anything by hash or name: vehicles, peds, objects, "
              "clothing, vehicle parts, weapons and presets. Ctrl+V pastes.",
              [] { hashspawn::preset(hashspawn::kAuto); })
        .markNew("0.12.0")
        .link("Item Spawner", items::buildMenu(), "Put any item in your inventory: STAKS cards, treasures, "
              "magazines, story items, food, tools and more. Missing Only shows what you missed.")
        .markNew("0.13.0");
    ui::get(creator)
        .toggle("Clean Recording Mode", &ui::settings.cleanMode,
                "For recording: while the menu is closed, Aerosine draws nothing on screen. Hotkey in Settings > "
                "Hotkeys.")
        .noSave();  // always starts off, so a fresh game never hides the menu's notifications
    settingsm::hotkeyRow(ui::get(creator), ui::Hotkey::CleanMode, "Clean Recording Hotkey");
    settingsm::hotkeyRow(ui::get(creator), ui::Hotkey::Ghost, "Ghost Observer Hotkey");
    ui::get(home).rebuild = [=](ui::Menu& m) {
        // 0.13.0: Search All and Favorites at the top.
        m.link("Search All", searchM, "Find anything as you type: every option and page, plus vehicles, peds, "
               "animations and places. Use a result there or press Right to go to it. / opens it anywhere.",
               [] { search::beginTyping(); })
            .markNew("0.13.0")
            .link("Favorites", favoritesM, "Your own shortlist of up to 50 rows and pages, plus favorite vehicles, "
                  "peds, weapons, items, places and animations. = adds or removes a row; Shift+= the page.")
            .val([] { return util::fmt("%d", favorites::count() + favorites::thingTotal()); })
            .markNew("0.13.0");
        m.link("Player", playerM, "God mode, health, wanted level, movement, clothes, becoming anyone, animations, "
               "first person, cash, Jason and Lucia.")
            .link("Weapons", weaponsM, "Every weapon by name, loadouts, infinite ammo, explosive rounds and gun modes.")
            .link("Vehicle", vehicleM, "Repair and flip, Auto Drive, mods (paint, presets, siren, nitrous), "
                  "performance, grip, vehicle jump, fuel and the speedometer.")
            .link("Teleport", teleportM, "The waypoint, Undo Last Teleport, 1,400+ named places, your saved locations, coordinates.")
            .link("Spawner", spawnerM, "Vehicles, peds and bodyguards, and anything by its hash.")
            .link("World", worldM, "Time and weather, clear the area, freeze traffic, riot mode, traffic and peds, gravity, "
                  "reveal the map.")
            .link("Content Filter", filterM, "What happens to intimate cutscenes (play, a skip key, auto skip, speed up or remove) and the outfit covers.")
            .link("NPC Inspector", npcM, "Director mode: scan, select and mark the peds around you, then command them, give them "
                  "weapons or dress them.")
            .link("Visuals", visualsM, "ESP for peds and vehicles, waypoint marker, crosshair, minimap blips, radar, "
                  "info panel, hide from capture.")
            .link("Creator & Freecam", creator, "Ghost Observer, detached freecam, clean recording mode.")
            .link("Spooner", spoonerM, "Place objects, vehicles and peds from a free camera: select, drag, turn, "
                  "edit and attach them. By Kyuhl (PR #106).")
            .link("Sandbox", sandboxM, "24 toys for the world: Tornado, Black Hole, Vehicle Gun, Super Punch, "
                  "Telekinesis, Meteor Shower and more. By Gamen0ut (PR #174).")
            .link("Mission", mission, "Skip the fail screen and cutscenes, or force a mission fail.")
            ;  // Aerosine: no Workshop (it is Kerosene's online service, kerosene.gg)
        (void)workshopM;
        if (addons::known() > 0)
            m.link("Addons", addonsM, "Pages added by other plugins that use Aerosine's addon API.");
        m.link("Settings", settingsM, "Appearance, language, hotkeys, Remember Options, NEW tags, experimental "
               "options, and turning everything off.");
    };
}

// The size the game's header gives, for the log; 0 when it can't be read.
uint32_t gameImageSize() {
#ifdef _MSC_VER
    __try {
        const auto* image = static_cast<const uint8_t*>(getGameBase());
        if (!image) return 0;
        const int32_t pe = *reinterpret_cast<const int32_t*>(image + 0x3C);
        return pe >= 0x40 && pe <= 0x1000 ? *reinterpret_cast<const uint32_t*>(image + pe + 0x50) : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
#endif
    return 0;
}

void uiMain() {
    // One UI per copy: a host that starts this script twice gets one menu, not two that both act on every key.
    static bool started = false;
    if (started) {
        util::log("UI script started a second time in this copy: the second one stops");
        return;
    }
    started = true;
    instance::waitForTurn();  // another copy of Kerosene may already run this game: then nothing below runs
    player::initIndoorSprint(g_module);
    surfaceGrip::init(g_module);
    srand(GetTickCount());
    settingsm::load();
    vhx::start();  // 0.15.0: ViceHook's newer calls, before the modules load and the menus ask which rows are off
    undo::start();  // 0.15.0: what addons change in the game, and the way back: before any addon starts
    {
        util::Ini ini;
        ini.load(util::dataDir() + L"settings.ini");
        perf::g_on = ini.geti("perf_log", 0) != 0;
        if (perf::g_on) {
            util::log("perf: perf_log=1: Aerosine's per-frame steps are timed and logged every 10 s");
            // ViceHook 0.3.4 times its own share too (the overlay's repaints, keys and pads): one switch for both.
            if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll"))
                if (auto on = reinterpret_cast<void (*)(BOOL)>(reinterpret_cast<void*>(GetProcAddress(vh, "setPerfLog"))))
                    on(TRUE);
        }
    }
    keybinds::load();
    remember::load();
    speedometer::load();
    drive::load();
    visuals::load();
    models::load();
    bookmarks::load();
    locations::load();
    buildMenus();
    remember::snapshotDefaults();  // every module has loaded its own settings: what the rows hold now is their default

    // One log line for the start (the notification says the same, so it isn't logged a second time).
    const uint32_t ver = getGameVersion();
    const std::string key = ui::keyName(ui::hotkey(ui::Hotkey::Menu));
    util::log("v%s ready (game %u, ViceHook %06X, %s): %s opens the menu", AEROSINE_VERSION_STRING, ver, getHookVersion(),
              ui::layerName(), key.c_str());
    // The same game comes in files of different sizes (a native port packs it into its own .exe): only said, never a condition (#532).
    if (const uint32_t size = gameImageSize()) util::log("game image: %08X bytes (the Xbox file has 0B06D000)", size);
    if (ver != KEROSENE_GAME_BUILD)
        util::toast("Aerosine v%s: untested game build %u (made for %s)", AEROSINE_VERSION_STRING, ver, KEROSENE_GAME_BUILD_STR);
    else if (ui::settings.startupNotification)
        util::toast("Aerosine v%s ready: %s opens the menu (pad: %s)", AEROSINE_VERSION_STRING, key.c_str(),
                    ui::padComboName(ui::padCombo(ui::Hotkey::Menu)).c_str());
    wine::startup();  // Linux (0.12.1): Wine, Proton and Gamescope; nothing on Windows

    bool recovered = false;
    double last = util::now();
    for (;;) {
        const double now = util::now();
        const float dt = float(std::min(0.1, std::max(0.0, now - last)));
        last = now;
        if (!instance::heartbeat(now)) {  // another copy took this game over: stand by until it's ours again
            mtimers::off(true);  // nothing here ends the pause any more, and the other copy can't put its own hooks in
            world::clockOff();
            weather::settle();
            instance::waitForTurn();
            last = util::now();
            continue;
        }
        if (!g_unloaded) {
            perf::frameStart();
            input::beginFrame();
            noclip::beginFrame();
            if (!recovered && game::me().valid()) {
                freecam::recoverAfterReload();
                noclip::recoverAfterReload();
                spooner::recoverAfterReload();
                sandbox::recoverAfterReload();
                recovered = true;
            }
            PERF("pads::tick", pads::tick());       // the pad reader's log lines; the game's GameInput filter (pads.cpp)
            PERF("hud::draw", hud::draw(now));    // 0.13.5: addons' HUD widgets, first, so the menu is drawn over them
            PERF("ui::tick", ui::tick(now, dt));  // input first: features below read this frame's keys
            if (ui::hotkeyPressed(ui::Hotkey::CleanMode)) {
                ui::settings.cleanMode = !ui::settings.cleanMode;
                if (!ui::settings.cleanMode) util::notify("Clean recording mode off");
            }
            // Reload Plugins' pad combo (0.11.0): its key is ViceHook's own, which reloads by itself.
            if (ui::hotkeyPressed(ui::Hotkey::ReloadPlugins)) {
                util::log("hotkeys: Reload Plugins (pad)");
                if (!ui::vhReload())
                    util::notify("This ViceHook.dll can't reload on a pad combo: install Aerosine 0.11.0's ViceHook.dll (update.bat)");
            }
            PERF("input::tick", input::tick(now));        // 0.13.5: addons' input and hotkeys (addon API 1.3), after the menu
            PERF("keybinds::tick", keybinds::tick(now));  // Key Bindings (0.11.0): after the menu, which had this frame's keys first
            PERF("search::tick", search::tick(now));        // Search All and Favorites' hotkeys (0.13.0)
            PERF("favorites::tick", favorites::tick(now));
            PERF("bookmarks::tickHotkeys", bookmarks::tickHotkeys());
            PERF("models::validateSome", models::validateSome(40));
            PERF("game::learnRotationUnits", game::learnRotationUnits());
            PERF("game::trackAim", game::trackAim(now));
            PERF("player::tick", player::tick(now));
            PERF("trainingMenu::tick", trainingMenu::tick(now));
            PERF("criminal::tick", criminal::tick(now));
            PERF("relation::tick", relation::tick(now));
            PERF("heat::tick", heat::tick(now));
            PERF("aerolaw::tick", aerolaw::tick(now));
            PERF("remember::tick", remember::tick(now));
            PERF("aerosaves::tick", aerosaves::tick(now));
            PERF("updates::tick", updates::tick(now));
            PERF("workshop::tick", workshop::tick(now));  // the Workshop (0.13.5): its downloads' results, its start check
            PERF("weapons::tick", weapons::tick(now));
            PERF("aimassist::tick", aimassist::tick(now));  // Aim Assist (0.12.1, selebate's #29): after the menu read this frame's keys
            PERF("vehicles::tick", vehicles::tick(now));
            PERF("aeromycar::tick", aeromycar::tick(now));
            PERF("aeroroad::tick", aeroroad::tick(now));
            PERF("aeroplaytime::tick", aeroplaytime::tick(now));  // Play Time Export: TIME PLAYED to playtime.json for Sail
            PERF("shots::tick", shots::tick(now));  // Take Screenshot (0.15.0)
            PERF("wardrobe::tick", wardrobe::tick(now));
            PERF("teleport::tick", teleport::tick(now));
            PERF("drive::tick", drive::tick(now));
            PERF("speedometer::tick", speedometer::tick(now));
            PERF("visuals::tick", visuals::tick(now));
            PERF("peds::tick", peds::tick(now));
            PERF("wearlook::tick", wearlook::tick(now));  // Wear Their Look: the look put back when the game dresses Jason or Lucia again (0.11.0)
            PERF("failsafe::tick", failsafe::tick(now));  // Restore Character (Failsafe): each lead's restore point, once a session (0.12.0)
            PERF("game::transformTick", game::transformTick(now));
            PERF("npc::tick", npc::tick(now));
            PERF("bodyguards::tick", bodyguards::tick(now));
            PERF("mtimers::tick", mtimers::tick(now));  // Pause Mission Timers (0.15.5, #387)
            PERF("world::tick", world::tick(now));
            PERF("aeroscenes::tick", aeroscenes::tick(now));
            PERF("aeroextras::tick", aeroextras::tick(now));
            PERF("aerofilter::tick", aerofilter::tick(now));
            PERF("aerofilterkits::tick", aerofilterkits::tick(now));
            PERF("restricted::tick", restricted::tick(now));  // No Restricted Areas
            PERF("sandbox::tick", sandbox::tick(now));  // Sandbox (0.12.0, Gamen0ut's #174)
            PERF("noclip::tick", noclip::tick(now, dt));
            PERF("animals::tick", animals::tick(now));
            PERF("freecam::tick", freecam::tick(now, dt));
            PERF("spooner::tick", spooner::tick(now, dt));
            PERF("vspawn::tickLate", vspawn::tickLate(now));  // 0.13.1: what a create given up on makes is removed  // Spooner (0.12.0, Kyuhl's #106): after the freecam
            PERF("firstperson::tick", firstperson::tick(now));
            PERF("selftest::tick", selftest::tick(now));
            PERF("lab::tick", lab::tick(now));
#ifdef KEROSENE_FULLTEST
            PERF("fulltest::tick", fulltest::tick(now));  // the 64-piece test: lab builds only
#endif
            PERF("bodyshape::tick", bodyshape::tick(now));
            PERF("keroradio::tick", keroradio::tick(now));  // KERO Radio (0.15.0)
            PERF("undo::tick", undo::tick(now));  // 0.15.0: before the addons, so they find what's gone already dropped
            PERF("addons::tick", addons::tick(now, dt));
            PERF("npc::drawHud", npc::drawHud());
            PERF("freecam::drawHud", freecam::drawHud());
            PERF("noclip::drawHud", noclip::drawHud());
#ifdef KEROSENE_FULLTEST
            fulltest::drawHud();
#endif
            PERF("spooner::drawHud", spooner::drawHud());
            PERF("visuals::draw", visuals::draw());
            PERF("aimassist::draw", aimassist::draw());
            bool tachometer = false;  // #211: Drivetrain & Sound's tachometer takes the speedometer's place while it shows
            PERF("drive::draw", tachometer = drive::draw());
            if (!tachometer) PERF("speedometer::draw", speedometer::draw());
            PERF("vpreview::drawPhone", vpreview::drawPhone(now));  // 0.14.2 (#257): the ScooterBros card
            wine::frame(now, ui::takeDrew());  // Gamescope: the overlay's last picture cleared (#38)
            perf::frameEnd(now);
        } else {
            metaped::askedTick(now);  // 0.15.5 (#551): the last pieces asked for are given back
            undo::tick(now);  // 0.15.0: what the unloading couldn't undo at once (a marker the game kept); then it's one check
        }
        WAIT(0);
    }
}
}  // namespace

namespace perflog {
bool on() { return perf::g_on; }
void add(const char* name, double ms) { if (perf::g_on) perf::addMs(name, ms); }
}  // namespace perflog

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        g_module = module;
        DisableThreadLibraryCalls(module);
        clothingRoom::raise();    // room for every piece of clothing, before the game makes the pool (no natives)
        scriptRegister(module, uiMain);
        scriptRegister(module, jobs::workerMain);
        keyboardHandlerRegister(ui::onKeyboard);
        npcClothes::start();      // the passers-by's clothes, into the item tables before a save loads (its own thread)
        break;
    case DLL_PROCESS_DETACH:
        aerofilterkits::reset();  // the kit lookup's bytes back (no natives)
        if (!reserved) drive::detach();  // #211: the gearbox back to its own values, the exhaust hooks off (no natives)
        pads::shutdown();         // the game gets every pad button back; the HID reader ends (no natives)
        bodyshape::shutdown(reserved != nullptr);  // our pose callbacks off, once no game thread is inside them (no natives)
        restricted::shutdown(reserved != nullptr);  // No Restricted Areas: its stubs straight through, the game's bytes back (no natives)
        clothingRoom::shutdown(); // the pool's configured size again, for a game that makes it later (no natives)
        npcClothes::shutdown();   // the game's own clothing lookup again (no natives)
        herePrices::restore();    // the item database's prices back (no natives)
        modshopExtras::close();   // the mod shop's own list of tabs back in the game (no natives)
        nhook::shutdown();        // Kerosene's jumps out of the game's native handlers (no natives)
        spooner::shutdown();      // the game window's messages stop coming to this DLL (no natives)
        ui::shutdownInput();      // the same for the text boxes' key-message guard (0.13.0)
        weatherfix::shutdown();   // Fix Game Weather's three bytes back as the game has them (0.13.0)
        weather::shutdown();      // the game's own snow cover look and snow level back (0.13.0)
        firstperson::shutdown();  // puts the game's camera call and view request back (no natives)
        wmods::shutdown();        // No Spread / No Recoil (Gamen0ut's #242): the game's values back (no natives)
        vpreview::shutdown();     // the vehicle pictures' thread stops (no natives)
        workshop::shutdown();     // the Workshop's download thread is told to stop (no natives)
        keyboardHandlerUnregister(ui::onKeyboard);
        scriptUnregister(module);
        instance::release();      // a copy that waits can take the game over (no natives)
        break;
    }
    return TRUE;
}
