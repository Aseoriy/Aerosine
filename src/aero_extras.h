// Aerosine - small rows ported from Saltline (aero_extras.cpp), added to Kerosene's own pages.
//
// Each add*Rows function appends rows to a page that already exists, given its ui menu id (ui::get(id) chains rows
// onto any page, as weather::addItems does on Time & Weather). Call them in buildMenus() right after the page is
// built and before remember::load(), so Remember Options brings the toggles back. UI fiber throughout.
#pragma once

namespace aeroextras {
void addWorldRows(int worldMenu);       // World: Blackout, Start 1010's Mural Hunt (EXP)
void addVehicleRows(int vehicleMenu);   // Vehicle: Seat Belt, Never Dirty
void addPlayerRows(int playerMenu);     // Player: Kill Player (press twice)
void addTeleportRows(int teleportMenu); // Teleport: To Objective, Forward 5 m, Copy My Position
void tick(double now);                  // UI fiber, every frame: holds Blackout, Seat Belt and Never Dirty
void reset();                           // Turn Everything Off / Unload: the three switches off, the game's defaults back
}  // namespace aeroextras
