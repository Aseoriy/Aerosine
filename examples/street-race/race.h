// The race: what happens when. It tells the other files what to do, and it's the only one with rules in it.
//
//   Idle -> ToStart -> Countdown -> Racing -> Finished -> Idle
//
// Each state says in tick() what ends it. Whatever ends a race, it ends in stop(): that's the one place that puts everything back.
#pragma once
#include "track.h"

#include <cstdint>

namespace race {
enum class State { Idle, ToStart, Countdown, Racing, Finished };

struct Options {  // the menu's switches
    bool tuning = true, bring = true, crowd = true, ghost = true, nearMiss = true, music = true, photo = true, traffic = false, pistol = false, mph = false;
};
extern Options options;

void load();                       // the tracks and the best times. At the start of the addon
State state();
const std::vector<Track>& tracks();
int picked();                      // which track, from 0
void pick(int track);
double best(int track);            // seconds, or 0: never finished
void add(Track track);             // one the player recorded

void start(int track);             // on to the start line of this one
void stop(const char* why);        // why: told to the player. Null: say nothing. Calling it twice does no harm
void useNitro();
void tick(P3 me, float heading, bool here, double seconds);  // here: there is a player (not on a loading screen)
}  // namespace race
