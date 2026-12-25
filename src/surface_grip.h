#pragma once
#include "surface_grip_profile.h"

namespace surfaceGrip {
#if defined(_WIN32) && defined(_MSC_VER) && !defined(KEROSENE_NO_VEHICLE_AUDIO)
bool usable();  // game build 1.0.2.1, with ViceHook's unload handler (after init)
void init(HMODULE module);
void tick(const Vehicle& car);
void cancel();
extern int mode;
#else
// The simulator and builds without the vehicle hooks have no tyre listener.
inline bool usable() { return false; }
inline void init(HMODULE) {}
inline void tick(const Vehicle&) {}
inline void cancel() {}
inline int mode = 0;
#endif
inline void off() {
    mode = 0;
    cancel();
}
} // namespace surfaceGrip
