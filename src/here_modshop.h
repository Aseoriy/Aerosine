// Kerosene - Mod Shop Anywhere, what its files share:
//   here_modshop.cpp             a session from the start to the end, also over a reload
//   here_modshop_controller.cpp  the menu's controller: made and run without a mod shop near you
//   here_modshop_parts.cpp       the parts of all mod shops in one
//   here_modshop_values.cpp      the figures and the preview follow each part
// The "Extras" tab is modshop_extras.h's.
#pragma once
#include "here.h"

#if defined(_WIN32) && defined(_MSC_VER)
namespace nativeWardrobe {
inline uintptr_t g_vccCtl = 0;  // the controller of the session, 0: none
inline bool g_vccBusy = false;  // a job of ours is on its way
// ---- here_modshop_controller.cpp
struct VccPlace { uintptr_t slot = 0, was = 0; uint64_t list = 0; };  // the borrowed place in the flow manager and whose it is; the story scope's list that keeps our controller
inline VccPlace g_vccPlace{};
bool vccReady(uintptr_t image, ScriptContext script);                      // there is one, or it was made now
uintptr_t vccInList(uintptr_t image, ScriptContext script, bool* old);     // where it is by now; old: it stays there
bool vccEnlist(uintptr_t image, ScriptContext script, uintptr_t ctl);      // the story runs it
void vccDismiss();                                                         // the place is its owner's again
// ---- here_modshop_parts.cpp
bool allShops(bool on);  // true: the menu gets the parts of every shop
// ---- here_modshop_values.cpp
void vccValues(double now);  // every frame while the menu is open
void vccValuesAnew();
}  // namespace nativeWardrobe
#endif
