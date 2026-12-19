// Aero Menu - Scenes: the cutscene controls ported from Saltline (skip the scene, playback rate, log scenes).
// See aero_scenes.cpp for how it finds the game's scene code. UI fiber only.
#pragma once

namespace aeroscenes {
int buildMenu();          // the "Scenes" page; returns its id (link it from World or the Main Menu)
void tick(double now);    // every frame, from the main loop (UI fiber)
}  // namespace aeroscenes
