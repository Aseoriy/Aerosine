// The car: which one the player drives, how fast it goes, and what the race changes on it. Everything here is put back at the end.
#pragma once
#include "kero.h"
#include "track.h"

namespace car {
struct Live {
    bool driving = false;       // in the driver's seat
    uint64_t id[2] = {};        // the game's reference to the car
    float speed = 0;            // metres a second
    float rpm = -1, redline = 0.86f;  // 0 to 1 on the dial. rpm -1: can't be read here
    int gear = 0;               // -1 reverse, 0 not known
};
const Live& live();

void start();                   // listens for getting in and out
void tick(P3 me, bool moved, float seconds);  // moved: this was a teleport, so it says nothing about speed
void stop();                    // everything back, for the end of the addon
void forget();                  // Turn Everything Off has put it all back already

void bring(const Gate& at);     // a race car of our own, with its own plate
void putAway();                 // deletes it, unless the player sits in it
bool isOurs();                  // the player drives the one we brought
bool coming();                  // it's still being made

void raceTune(bool on);         // more grip and better brakes
void trafficStops(bool on);     // other drivers stop, as if you had a siren
void nitro(bool on);            // a push
int nearMisses();               // how many cars you have just passed very close
}  // namespace car
