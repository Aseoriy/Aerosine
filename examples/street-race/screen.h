// What's on the screen, and when: five HUD widgets, the photo finish and the flash. How they look is in hud_draw.cpp.
#pragma once
#include "hud_draw.h"
#include "race.h"

namespace screen {
View& view();             // the numbers on the screen: the race writes them, the widgets draw them
void start();
void tick(double seconds);
void show(race::State state);  // which widgets this part of the race needs
void photo();             // takes the picture for the results
void flash(float strength);    // the whole picture gets bright for a moment
void forget();            // Turn Everything Off has put the brightness back
}  // namespace screen
