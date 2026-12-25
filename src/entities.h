// Kerosene - the people, vehicles, objects and pickups that are loaded (0.15.0), from the game's own lists (ViceHook's
// worldGetAll). Only what has a script handle: some traffic and most of the world's own objects have none. One look goes through a whole list of the game's, so all of Kerosene and its addons share one: it's done again
// after a quarter of a second, or later on a PC where it takes long. Everything Kerosene looks for around you starts here
// (game::nearbyPeds and game::nearbyVehicles). Before, it had only the game's short list for the player, about 16 people (#162).
//
// UI fiber or worker fiber; nothing here waits. all() can be another list after a WAIT: don't keep it.
#pragma once
#include "main.h"

#include <vector>

namespace entities {
constexpr int kKinds = 4;  // VH_WORLD_PEDS, _VEHICLES, _OBJECTS, _PICKUPS
struct Seen {
    Entity e;       // it was there at the last look: ask game::exists (a pickup is no entity: DOES_PICKUP_EXIST)
    Vector3 at;     // and where. A pickup whose place isn't known: x isn't finite
};
const std::vector<Seen>* all(int kind);  // you too. Null: this ViceHook can't, or not now
bool works(int kind);                    // can it? False too for some seconds after a look that failed
bool here(int kind, const Entity& e, Vector3* at);  // is it still there, and where (as Seen::at)?
float moved(int kind);                   // metres that anything can have moved since it, at most

// Whose it is, for every mod that asks ViceHook. "kerosene": made by the menu. An addon's: its id.
void mark(const Entity& e, const char* owner);
std::string owner(const Entity& e);      // "": nobody says
}  // namespace entities
