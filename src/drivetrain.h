#pragma once
#include "drivetrain_logic.h"

namespace drive {
int buildMenu();
void load();
void tick(double seconds);
bool menuHasControls();
bool draw();
void off();
void detach();
void unloadNow();  // ViceHook's unload handler (util::onPluginUnload): the car's own gearbox back, natives allowed
void preview();
void resetTimes();
void save();
void fit(int kind);
void rangeButton(int function);
const char* status();
const char* launchResult();
const char* equipment();
const char* tractionStatus();
extern Options settings;
extern bool requestedNeutral, requestedRestart;
} // namespace drive
namespace pads {
bool drivingMask(unsigned int hide);
}
