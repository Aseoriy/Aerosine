// Aero Menu - Request My Car (aero_mycar.cpp): the car you drove last brought to a road near you, out of sight when a
// place is, and marked on the map; made again (its model and parts 1:1) when the game has let it go. Free. Never during
// a mission. Ported from Saltline's mycar.rs.
#pragma once

#include "core.h"

namespace aeromycar {
// Adds the "Request My Car" row to a page (the Vehicle page): select it to bring your car; its value is the car's name.
void addRow(ui::Menu& m);
// Request My Car, as the row does (for a key binding). UI fiber.
void request();
// UI fiber, every frame: notices the car you drive (a minute of driving makes it yours), keeps its parts, and takes the
// waypoint off once you're in the car it was brought for.
void tick(double now);
}  // namespace aeromycar
