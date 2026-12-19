// Aerosine - Content Filter: what happens to intimate cutscenes (play, a skip key, auto skip, speed up, remove), ported
// from the Aseoriy Content Filter (crates/aseoriy-mods/src/scenes.rs). See aero_filter.cpp. UI fiber only.
//
// The page is shared: the outfit covers (aero_filter_kits.cpp) add their rows to it. For them:
//   - addRowsHook(fn): fn(page) adds rows. A hook registered before buildMenu() runs inside it, right after the
//     "Content Filter" switch (the covers come before the cutscene rows, as in the Rust menu), in the order registered;
//     one registered after buildMenu() runs at once and its rows go at the end of the page.
//   - enabled(): the master switch ("Content Filter", on by default). The covers apply only while it's true.
//   - settings() and save(): the page's own settings file, Aerosine\content-filter.ini (key=value, unknown keys kept on
//     save). The page isn't in Remember Options (Menu::remember = false): its rows save themselves, so the filter holds
//     from the first frame and whatever Remember Options is set to. Covers may keep their keys there too (cover_nudity=1
//     ...): read them in the hook or after buildMenu(), call save() after a change. Keys this file writes: enabled,
//     scene_mode, scene_speed, scenes_strip_club, scenes_passing, scenes_suggestive.
//   - page(): the page's id (-1 before buildMenu()).
//   - cutscenePlaying(): for the covers' "In Cutscenes" (aerofilterkits::setCutsceneCheck(&aerofilter::cutscenePlaying)).
#pragma once

#include <functional>

namespace ui { struct Menu; }
namespace util { struct Ini; }

namespace aerofilter {
int buildMenu();          // the "Content Filter" page; returns its id (link it from World or the Main Menu)
void tick(double now);    // every frame, from the main loop, right after aeroscenes::tick (UI fiber)
void reset();             // Turn Everything Off / Unload: the black cover comes down and flagged scenes get their own
                          // rate back. The filter's settings stay as they are (it is not an effect).
void addRowsHook(std::function<void(ui::Menu&)> fn);
bool enabled();           // the "Content Filter" switch
int page();               // the page's id, -1 before buildMenu()
util::Ini& settings();    // Aerosine\content-filter.ini, as loaded by buildMenu()
void save();              // writes settings() (soon, off the game's frame)
// Whether a cutscene plays now (for the covers' "In Cutscenes"): a scene a game script started still runs, other than one
// flagged as in passing. Any anim scene counts (the game makes no difference between a cutscene and, say, a street
// performer's loop); false while the game's scene code isn't found. Fits aerofilterkits::setCutsceneCheck.
bool cutscenePlaying();
}  // namespace aerofilter
