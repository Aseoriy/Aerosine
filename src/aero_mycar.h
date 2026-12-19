// Aerosine - Request My Car (aero_mycar.cpp): one of your cars (a dropdown) brought to a road near you, out of sight when a
// place is, and marked on the map; made again (its model and parts 1:1) when the game has let it go. Free. Never during
// a mission. Ported from Saltline's mycar.rs.
#pragma once

#include "core.h"

namespace aeromycar {
// Adds the "Request My Car" link to a page (the Vehicle page): its page has the dropdown of your cars.
void addRow(ui::Menu& m);
// Brings the car picked in the dropdown (for a key binding). UI fiber.
void request();
// UI fiber, every frame: adds the game.s personal vehicle to your cars when it.s near, keeps parts, and takes the
// waypoint off once you're in the car it was brought for.
void tick(double now);
}  // namespace aeromycar
