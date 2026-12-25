// Every sound of the race. The files are made on the player's PC by synth.cpp the first time, so the addon is one file to install.
#pragma once
#include "track.h"

namespace sounds {
void start();               // makes the files if they aren't there yet
void tick();                // a little of that work, each time
bool busy();                // still making them
void volume(float zeroToOne);
void play(const char* name, float loud = 1);  // the same everywhere: "go", "gate_3"
void beacon(P3 where);      // a pulse that comes from the next gate: louder as you get near
void ghostEngine(P3 where, float speed);
void ghostQuiet();
void crowd(P3 where);
void quiet();               // stops the three above
void crowdQuiet();
void forget();              // Turn Everything Off has stopped them
void music(bool on);        // the race's own radio station in your car
}  // namespace sounds
