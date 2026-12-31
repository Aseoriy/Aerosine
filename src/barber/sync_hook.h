// Kerosene - the Here menus: keeps you where you stand when a barber's, nail salon's or tattoo parlour's session ends.
// The game's exit puts the session's end place (the salon chair the shop record names) into the player's
// transform-sync component (+0x70..+0x7C: x, y relative to a map sector, z, sector) and the engine's per-entity sync
// (game+0x5557E0) moves the player there. While armed, the hook puts the player's own packed position (fwEntity +0x70)
// into that target once, right before the engine applies it. Build 1.0.2.1 only.
#pragma once
#include <cstdint>

namespace barberSync {
bool install(uintptr_t gameBase);  // once; false when the hook can't be placed
void arm(uint64_t playerEntity);   // the next far target of this entity is replaced, once
void disarm();
void remove();                     // Kerosene unloaded: the game's own again
bool takeReplaced();               // true once after the hook replaced a target
}
