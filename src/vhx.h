// Kerosene - the newer ViceHook calls, in one place (0.15.0). Each is looked up once at the start, never imported, so an
// older ViceHook.dll still loads Kerosene: a call it doesn't have only turns its feature off, and the row says why.
//
//   if (vhx::ready(vhx::Feature::Plates)) vhx::calls().vehiclePlateSet(...);
//   m.action("Plate", ...).offIf(vhx::why(vhx::Feature::Plates));
//
// Never call one of these by its plain name: that imports it, and Kerosene then can't load on a ViceHook without it
// (tools/check_vicehook_calls.py finds that in a built Kerosene.asi). A new call is one line in vhx_calls.inc.
//
// Ready means ViceHook has every call of the feature and doesn't say one can't work in this game. It isn't a promise:
// each call can still fail by itself, so check what it returns. Threads: start on the UI fiber; the rest on either fiber
// (what each ViceHook call wants is in its notes in sdk/vicehook/inc/main.h).
#pragma once
#include "main.h"

#include <cstdint>
#include <string>

namespace vhx {
enum class Feature : uint8_t {
#define VHX_FEATURE(id, name) id,
#define VHX_CALL(name, a, b, c)
#include "vhx_calls.inc"
#undef VHX_FEATURE
#undef VHX_CALL
    Count
};

// Every call's pointer, null when this ViceHook doesn't have it.
struct Calls {
#define VHX_FEATURE(id, name)
#define VHX_CALL(name, a, b, c) decltype(&::name) name = nullptr;
#include "vhx_calls.inc"
#undef VHX_FEATURE
#undef VHX_CALL
};

enum class State : uint8_t {
    Ready,
    OldViceHook,  // a call isn't in this ViceHook.dll
    NotThisGame,  // ViceHook has the calls and says one can't work in this game
};

// UI fiber, before the menus are built: looks everything up, asks ViceHook and writes one log line. The answers hold for
// the session: ViceHook has searched the game before it loads Kerosene, so its no can't turn into a yes.
void start();

const Calls& calls();
// Is ViceHook.dll the one that VISE brings (its "bridge")? Its radio works in another way: see stationOn in undo.cpp.
bool viseBridge();
State state(Feature f);
inline bool ready(Feature f) { return state(f) == State::Ready; }
// Is ready more than "nobody said no"? False for what ViceHook can't answer for: ask() in vhx.cpp says which.
bool sure(Feature f);
// Why it's off, for the player: a whole translated sentence. "" when it's ready.
std::string why(Feature f);

const char* name(Feature f);     // English (i18n::tr it to show it)
uint32_t needs(Feature f);       // the first ViceHook release with all its calls, 0xMMmmpp
int readyCount();                // of int(Feature::Count)
std::string report();            // English, several lines: for the diagnostic log
}  // namespace vhx
