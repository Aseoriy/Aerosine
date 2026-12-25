// Tracks and the maths of a race: gates, the road between them, ghosts. Nothing in here knows Kerosene or the game, so you can test it
// without either (tests/street_race_test.cpp does), and copy it into anything with gates.
//
// The game's numbers: metres, z is up. A heading is in radians: 0 looks along +y, and ahead is (-sin h, cos h).
#pragma once
#include <string>
#include <vector>

// A point in the world, in metres.
struct P3 { float x = 0, y = 0, z = 0; };
struct Gate { float x, y, z, h; };  // the middle of the road, on the ground, and the way you drive through

// When in the move from a to b (last tick to this one) did we go through the gate, in its direction? 0 to 1, or -1 for no.
// It looks at the whole line between two ticks: at 300 km/h you move 1.4 metres in each at 60 frames a
// second, and 4 at 20. A look at one point only could miss the gate.
float crossed(const Gate& gate, float radius, P3 a, P3 b);
// Too far for one tick: a teleport or a respawn, not driving.
bool jumped(P3 a, P3 b, double seconds);
// "1:02.37". Every time on the screen comes from here, so two places never show a different one.
void timeText(double seconds, char* out, size_t size);
int hundredths(double seconds);  // whole ones: 62.379 is 6237, as a stopwatch counts
std::string cleanName(const std::string& name);  // fit to be shown: up to 40 bytes, whole letters, nothing invisible
float distance(P3 a, P3 b);  // on the ground: height isn't counted
P3 forward(float heading);
float turnTo(P3 from, float heading, P3 to);  // degrees clockwise from straight ahead: -180 to 180

// A way through the world, with the metres from its start and the time at each point: the road of a track, or a ghost's drive.
struct Path {
    std::vector<P3> points;
    std::vector<float> metres, seconds;
    void clear() { points.clear(), metres.clear(), seconds.clear(); }
    void add(P3 point, float time);
    bool empty() const { return points.size() < 2; }
    float length() const { return metres.empty() ? 0 : metres.back(); }
    float along(P3 where, float last, float back = 40, float ahead = 150) const;  // metres of the nearest point, looking only around `last`:
                                                                                  // else a loop's end would be its start
    float metresAt(float time) const;   // how far the ghost is now
    P3 pointAt(float at) const;         // where that is
};

struct Track {
    std::string name;
    Gate start = {};
    std::vector<Gate> gates;  // the last one is the finish
    float radius = 14;        // metres from the middle of a gate to its post
    float gold = 0, silver = 0, bronze = 0;  // seconds
    Path road;                // the road from the start to the finish
    bool mine = false;        // recorded by the player
    std::vector<float> gateMetres;  // along the road
    void measure();           // fills gateMetres and the road's length. Call it when a track is ready
    int medal(double seconds) const;  // 0 gold, 1 silver, 2 bronze, 3 none
};

// Who you race against: your best run, or a driver with an even pace.
struct Ghost {
    Path drive;
    std::vector<float> splits;  // seconds at each gate
    bool mine = false;          // your own best run
    float progress(float time) const;  // 0 to 1, gate by gate
};
Ghost pacer(const Track& track, float seconds);  // drives the track in that time

std::vector<Track> builtInTracks();  // tracks_built_in.cpp

// Text files, so a track can be read, changed and sent to a friend. Paths are UTF-8.
bool saveTrack(const Track& track, const std::string& path);
bool loadTrack(const std::string& path, Track* out);
bool saveGhost(const Ghost& ghost, const std::string& path);
bool loadGhost(const std::string& path, size_t gates, Ghost* out);
bool writeFile(const std::string& path, const std::string& text);  // writes beside it and renames: never half a file
bool readFile(const std::string& path, std::string* out);
std::vector<std::string> filesIn(const std::string& folder, const char* extension);  // full paths, by name
