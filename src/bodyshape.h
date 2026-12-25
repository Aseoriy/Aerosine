// Kerosene - the parts of Body Shape (bodyshape.cpp; the rest is in kerosene.h) that have to do with ViceHook's bone calls,
// which addons use (0.15.0).
#pragma once
#include "main.h"
#include <cstdint>
#if defined(_WIN32) && defined(_MSC_VER)
#include <windows.h>
#endif

namespace bodyshape {
// ViceHook's bone calls hook the same routine of the game as Body Shape's face, fit and bounce, which want the game's own
// bytes there. So before the first bone is changed: Body Shape's hook in first, and ViceHook's goes on top of it.
// False: a game thread was in the way, ask again later. True as well where Body Shape can't run: there's nothing to do.
bool poseHookFirst();

// Does what the player set in Body Shape use this now? Always false for a ped that isn't the player's. Then an addon's change of it
// waits (undo_body.inl): the player's own setting wins.
bool holdsControl(Ped ped, uint32_t control);  // one of a body part's controls. True as well until the game's own value is back on it
bool holdsBone(Ped ped, int tag);              // face, clothes fit, bounce, and the legs of a body that was made taller

#if defined(_WIN32) && defined(_MSC_VER)
// Unwinds C to the game's code that called the stub at [stub, stubEnd). While a bone is changed ViceHook's hook is between
// the two: up to four frames outside the game's image [image, imageEnd) are passed over. False: none of the game's found.
inline bool gameCaller(CONTEXT& c, uintptr_t stub, uintptr_t stubEnd, uintptr_t image, uintptr_t imageEnd) {
    bool out = false;
    for (int left = 10; left > 0; --left) {
        const bool inStub = c.Rip >= stub && c.Rip < stubEnd;
        DWORD64 base = 0;
        PRUNTIME_FUNCTION rf = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
        if (!rf) return false;
        void* hd = nullptr;
        DWORD64 ef = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, rf, &c, &hd, &ef, nullptr);
        if (inStub && !out) out = true, left = 5;
        if (out && c.Rip >= image && c.Rip < imageEnd) return true;
    }
    return false;
}
#endif
}  // namespace bodyshape
