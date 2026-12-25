// The app on the in-game phone: pick a track, see your records, follow the race.
#pragma once
namespace phone {
void start();   // also after Turn Everything Off: that takes apps away
void tick();
void redraw();  // something on it changed
bool isOpen();  // the phone is in the player's hand
}  // namespace phone
