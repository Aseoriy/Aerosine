// The people beside the road: a starter who raises an arm for the countdown, and a crowd that cheers.
#pragma once
#include "kero.h"
#include "track.h"

namespace people {
void start();
void come(const Gate& at, float radius, bool starter, bool pistol);  // beside this gate. Those from before go
void go();                     // away with them
void armUp(bool up);           // the starter
void cheer(bool on);           // the crowd
void tick(float seconds);      // moves the arms
}  // namespace people
