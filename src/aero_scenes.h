// Aerosine - Scenes: the cutscene controls ported from Saltline (skip the scene, playback rate, log scenes).
// See aero_scenes.cpp for how it finds the game's scene code. UI fiber only.
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace aeroscenes {
int buildMenu();          // the "Scenes" page; returns its id (link it from World or the Main Menu)
void tick(double now);    // every frame, from the main loop (UI fiber)

// ---- For the content filter (aero_filter.cpp). UI fiber only. ------------------------------------------------------
// A classifier sees every scene a game script makes (CREATE_ANIM_SCENE), as it's taken in on the tick: its name hash (the
// native's first argument) and its name when the script passed one as text ("" otherwise). It returns a tag kept on the
// scene: 0, not the filter's; any other value, the scene is "tagged". Tagged scenes are looked at every frame (others ten
// times a second), and a tagged scene that stops is kept (not dropped) so that a script starting it again is seen.
void setClassifier(std::function<int(uint32_t hash, const std::string& name)> fn);

struct Tagged {
    uint64_t id = 0;         // this scene's own number (never reused, unlike the game's handles)
    int tag = 0;             // what the classifier said
    uint32_t hash = 0;       // its name hash
    std::string name;        // its name, or "#hash"
    bool running = false;    // IsRunning at the last look (this frame's)
    int starts = 0;          // how many times it was seen to start running
    double startedAt = 0;    // when it last started (util::now())
    double endedAt = 0;      // when it last stopped (0: not yet)
};
std::vector<Tagged> tagged();          // the tagged scenes, oldest first

bool ready();                          // the scene methods were found and CREATE_ANIM_SCENE is watched
std::string status();                  // "Ready", "Searching", "Not available" (translated)
std::string why();                     // why it isn't available ("" when it is, or still searching)
bool hasMethod(const char* method);    // "TriggerSkip", "Abort", "SetRate", "IsFinished", "WasSkipped"...
// A method's bool answer on a scene: 1 or 0, -1 when it can't be asked (gone, the method not found, the page off).
// Methods: IsRunning, CanSkip, IsFinished, WasSkipped.
int ask(uint64_t id, const char* method);
bool triggerSkip(uint64_t id);         // the game's own skip (whether the scene takes it is up to the scene)
bool abort(uint64_t id);               // Abort(0,0,0): ends the scene
// The filter's speed on a scene: its scripts' own rate times `speed` (a scene its scripts hold at 0 stays held), kept
// on it as long as it runs. 1: its scripts' own rate exactly. 0: the filter lets go (the Scenes page's Playback Rate).
void setSpeed(uint64_t id, float speed);
void log(const std::string& line);     // a line in Aerosine\scenes.log, while Log Scenes is on
// Whether a scene a game script started still runs (as last polled: ten times a second, every frame for tagged ones),
// leaving out scenes tagged `exceptTag` (0: none left out). Any anim scene counts, ambient ones (a street loop) too.
bool anyPlaying(int exceptTag = 0);
}  // namespace aeroscenes
