// Aerosine - Content Filter, outfit covers (aero_filter_kits.cpp): revealing clothing swapped for modest pieces of the
// same kind, ported from the Aseoriy Content Filter's outfits.rs. The rows go on the Content Filter page (aero_filter.cpp).
//
// UI fiber: addRows when the page is built, tick every frame. reset() takes the game's code back as it was and makes no
// native call, so it is also what DllMain's DLL_PROCESS_DETACH calls (a hot reload must not leave the game jumping into
// an unloaded Aerosine.asi).
#pragma once

namespace ui {
struct Menu;
}

namespace aerofilterkits {
void addRows(ui::Menu& page);  // Cover Nudity, Cover Lingerie, Cover Swimwear, Cover Dancer Wear, Outfit Swap Table
void tick(double now);         // UI fiber, every frame: the table, the hook, the covers on now
void reset();                  // unhooks (the game's bytes back); safe from DllMain. The next tick hooks again if needed
// "In Cutscenes" needs to know a cutscene is playing. Whoever knows (aero_scenes / aero_filter) passes a function here
// (UI fiber; called once a frame while a cover is In Cutscenes). Until one is set, In Cutscenes covers all the time.
void setCutsceneCheck(bool (*playing)());
}  // namespace aerofilterkits
