// Teaches: making a track by driving.
// What each function is for is in the .h file of the same name.
#include "recorder.h"

#include "car.h"
#include "kero.h"
#include "menu.h"
#include "messages.h"
#include "race.h"
#include "sounds.h"

#include <cmath>
#include <cstdio>

namespace recorder {
namespace {
constexpr float kGateEvery = 160;   // metres, on a straight road
constexpr float kGateInBend = 60;   // metres, once the road has turned
constexpr float kBend = 0.8f;       // radians: about 45 degrees
constexpr float kPedAboveRoad = 0.8f;  // you sit this far above the road, and gates stand on it

bool g_on, g_begun;
Track g_track;
P3 g_last;
double g_time;
std::vector<double> g_gateTimes;

float headingOf(P3 a, P3 b) { return std::atan2(-(b.x - a.x), b.y - a.y); }
float between(float a, float b) { return std::fabs(std::remainder(a - b, 6.2831853f)); }
Gate gateHere() {
    const std::vector<P3>& p = g_track.road.points;
    const P3 b = p.back(), a = p[p.size() > 2 ? p.size() - 3 : 0];  // the way you drove over the last metres: in a slide the car points elsewhere
    return {b.x, b.y, b.z, headingOf(a, b)};
}
}  // namespace

bool on() { return g_on; }
int gates() { return int(g_track.gates.size()); }

void start() {
    race::stop(nullptr);
    if (!car::live().driving) return messages::news("Get in a car first, then start recording.");
    g_on = true, g_begun = false, g_time = 0, g_track = {}, g_gateTimes.clear();
    messages::help("Drive your route. Gates are placed as you go. When you're at the end, choose Finish and Save on the same page.");
}
void cancel() { g_on = false; }

void dropGate() {
    if (!g_on || g_track.road.points.size() < 3) return;
    g_track.gates.push_back(gateHere()), g_gateTimes.push_back(g_time);
    sounds::play("ui_ok");
}
void undoGate() {
    if (!g_on || g_track.gates.empty()) return;
    g_track.gates.pop_back(), g_gateTimes.pop_back();
    sounds::play("ui_move");
}

void tick(P3 me, bool here, double seconds) {
    if (!g_on) return;
    if (!here || (g_begun && jumped(g_last, me, seconds))) return cancel(), messages::news("Recording stopped: you were moved.");
    g_last = me;
    const P3 road = {me.x, me.y, me.z - kPedAboveRoad};
    if (!g_begun) {  // the clock starts when you drive off
        if (car::live().speed < 2) return;
        g_begun = true, g_track.road.add(road, 0);
    }
    g_time += seconds;
    if (distance(g_track.road.points.back(), road) < 5) return;  // a point every 5 metres is enough to follow any road
    g_track.road.add(road, float(g_time));
    if (g_track.road.points.size() == 2) {
        const P3 a = g_track.road.points[0];
        g_track.start = {a.x, a.y, a.z, headingOf(a, road)};
    }
    const Gate from = g_track.gates.empty() ? g_track.start : g_track.gates.back();
    const float far = distance({from.x, from.y, from.z}, road);
    if (g_track.gates.size() < 100 && (far > kGateEvery || (far > kGateInBend && between(gateHere().h, from.h) > kBend))) dropGate();
}

void finish(const char* name) {
    if (!g_on) return messages::news("Nothing is being recorded.");
    if (g_track.road.length() < 250) return messages::news("Too short for a race: drive a little further.");
    // The end of your drive is the finish. A gate that stands right before it would be one too many.
    if (!g_track.gates.empty() && distance({g_track.gates.back().x, g_track.gates.back().y, 0}, g_track.road.points.back()) < 40) undoGate();
    dropGate();
    Track& t = g_track;
    t.mine = true, t.name = cleanName(name ? name : "");
    if (t.name.empty()) t.name = "My Track";
    if (t.name.size() > 34) t.name = cleanName(t.name.substr(0, 34));  // room for a number
    int same = 1;
    for (const Track& other : race::tracks()) same += other.name.compare(0, t.name.size(), t.name) == 0;
    if (same > 1) t.name += " " + std::to_string(same);
    // Your own drive is the measure: as fast as this is silver.
    t.silver = float(g_time), t.gold = t.silver * 0.92f, t.bronze = t.silver * 1.25f;
    t.measure();
    std::string file, there;
    for (int i = 1; file.empty() || readFile(file, &there); ++i) {  // the first number that's free: never write over another track
        char part[32];
        snprintf(part, sizeof part, "tracks\\track_%03d.txt", i);
        file = kero::folder() + part;
    }
    // Race what the file says, not what we have here: it rounds a little, and a ghost belongs to exactly those gates (ghostFile in race.cpp).
    if (!saveTrack(t, file) || !loadTrack(file, &t)) return messages::news("The track couldn't be saved. Is the disk full? Try Finish and Save again.");
    g_on = false;
    messages::news(("Saved: " + t.name).c_str());
    race::add(t);
    menu::tracksChanged();
}
}  // namespace recorder
