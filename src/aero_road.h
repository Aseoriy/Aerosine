// Aerosine - Clear Road: traffic ahead doesn't cut into your path while you drive fast (aero_road.cpp).
#pragma once

namespace aeroroad {
void addVehicleRows(int vehicleMenu);  // Vehicle: Clear Road (EXP) and its speed
void tick(double now);                 // UI fiber, every frame
void reset();                          // Turn Everything Off / Unload
}  // namespace aeroroad
