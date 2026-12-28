// Aerosine - Save Backups (aero_saves.cpp): ViceHook's copies of the game saves, from the menu.
#pragma once

namespace aerosaves {
int buildMenu();        // the Save Backups page; its id
void tick(double now);  // UI fiber, every frame: says how a copy or a restore that was asked for went
}  // namespace aerosaves
