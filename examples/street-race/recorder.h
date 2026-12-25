// Record a Track: you drive, and it drops gates behind you. The track is a small text file you can send to a friend.
#pragma once
#include "track.h"

namespace recorder {
bool on();
void start();
void dropGate();
void undoGate();
void finish(const char* name);  // saves it, ready to race
void cancel();
int gates();
void tick(P3 me, bool here, double seconds);
}  // namespace recorder
