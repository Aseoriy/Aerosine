// Aerosine - Play Time Export: the game's own TIME PLAYED stat, written to Aerosine\playtime.json (aero_playtime.cpp).
#pragma once

namespace aeroplaytime {
void tick(double now);  // UI fiber, every frame: reads the stat every 30 s once you're in the world
}  // namespace aeroplaytime
