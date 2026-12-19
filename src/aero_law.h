// Aero Menu - Police (aero_law.cpp): Stealth, Never Wanted's Clean Record and Cops Forget, ported from Saltline.
//
// Kerosene's own wanted level, lock, Never Wanted, Police Ignore You, Heat and Criminal Profile stay where they are;
// this page adds only what they don't do. UI fiber: buildMenu once with the other pages, tick every frame.
#pragma once

#include <string>

namespace aerolaw {
int buildMenu();          // the Police page (with its Cops Forget page); its id
void tick(double now);    // UI fiber, every frame: Stealth and Clean Record (both need a per-frame native)
void reset();             // Turn Everything Off / Unload: Stealth and Clean Record off, what they set put back
// Cops Forget's game functions (build 1.0.2.1, checked once): usable here? why not, when not.
bool copsForgetSupported(std::string* why = nullptr);
}  // namespace aerolaw
