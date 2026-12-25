// Teaches: the rules, as a few states. Start reading at tick(), near the end: it calls one function for each state.
// What each function is for is in the .h file of the same name.
#include "race.h"

#include "car.h"
#include "kero.h"
#include "marks.h"
#include "messages.h"
#include "people.h"
#include "phone.h"
#include "recorder.h"
#include "screen.h"
#include "share.h"
#include "sounds.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace race {
Options options;

namespace {
// ---- the rules: change these ---------------------------------------------------------------------------------------------
constexpr float kStartCircle = 12;      // metres from the start line you may stand
constexpr float kFalseStart = 3;        // metres you may roll before GO
constexpr double kBackInCar = 8;        // seconds to get in again
constexpr float kNitroTime = 2;         // seconds one push lasts
constexpr float kNitroCost = 0.34f, kNitroGate = 0.2f, kNitroMiss = 0.12f;  // of a full tank
constexpr double kStreakTime = 6;       // seconds until a row of near misses is over
constexpr int kPrize[3] = {1000, 500, 250};  // gold, silver, bronze: dollars, with the Wallet addon

std::vector<Track> g_tracks;
std::vector<double> g_best;
int g_picked;

State g_state = State::Idle;
double g_time;           // seconds since GO, or in this state
float g_count;           // 3 to 0, then it runs on to -1 for the GO on the screen
Ghost g_ghost;           // who you race against
Ghost g_run;             // you, now: next time's ghost
size_t g_gate;           // the next one: how many you have passed
float g_along;           // metres along the road
P3 g_last, g_grid;       // where you were a tick ago, and at the countdown
double g_still, g_outside, g_sample, g_taskCheck, g_wrong, g_nitroLeft, g_missAge;
int g_missionSeen, g_misses, g_streak, g_points, g_beep;
float g_nitro, g_topSpeed;
bool g_atStart, g_finishCrowd, g_away;  // g_away: there was a loading screen

const Track& track() { return g_tracks[size_t(g_picked)]; }
P3 place(const Gate& g) { return {g.x, g.y, g.z}; }

// The ghost's file. Its name has a number made from the gates: change a track, and the old ghost isn't mixed up with it.
std::string ghostFile(const Track& t) {
    uint32_t h = 2166136261u;  // mixes all the numbers into one: a hash, called FNV-1a. This number and the next big one belong to it
    const auto mix = [&](int v) { h = (h ^ uint32_t(v)) * 16777619u; };
    for (const char c : t.name) mix(c);
    for (const Gate& g : t.gates) mix(int(std::lround(g.x))), mix(int(std::lround(g.y)));
    char name[32];
    snprintf(name, sizeof name, "ghosts\\%08x.txt", h);
    return kero::folder() + name;
}

GateView viewOf(const Gate& g, P3 me) { return {g.x, g.y, g.z, g.h, track().radius, distance(me, place(g))}; }

void showGates(P3 me) {  // on the map and in the world
    const Track& t = track();
    View& v = screen::view();
    v.next_count = 0;
    if (g_state == State::ToStart) {
        v.next[v.next_count++] = viewOf(t.start, me);
        marks::show(t.start, nullptr);
    } else if (g_gate < t.gates.size()) {
        const Gate* after = g_gate + 1 < t.gates.size() ? &t.gates[g_gate + 1] : nullptr;
        v.next[v.next_count++] = viewOf(t.gates[g_gate], me);
        if (after) v.next[v.next_count++] = viewOf(*after, me);
        marks::show(t.gates[g_gate], after);
    }
}

void enter(State s) {
    g_state = s, g_still = g_outside = 0;
    screen::show(s);
    phone::redraw();
}

// ---- to the start --------------------------------------------------------------------------------------------------------
void toStart(P3 me, float heading, double seconds) {
    const Track& t = track();
    const float far = distance(me, place(t.start));
    if (far < 120 && !g_atStart) {  // near enough: the game has loaded the street now, so things don't fall through it
        g_atStart = true;
        if (options.crowd) people::come(t.start, t.radius, true, options.pistol);
        if (options.bring && !car::live().driving) car::bring(t.start);
    }
    if (far > 400 && g_atStart) people::go(), g_atStart = false;  // gone again: the crowd needn't wait

    char text[128];
    const float turn = turnTo(me, heading, place(t.start));
    const P3 ahead = forward(t.start.h);
    const P3 beyond = {me.x + ahead.x * 50, me.y + ahead.y * 50, 0};
    const float facing = turnTo(me, heading, beyond);  // degrees between your nose and the road's way
    bool ready = false;
    if (!car::live().driving && car::coming()) snprintf(text, sizeof text, "Your race car is coming");
    else if (!car::live().driving) snprintf(text, sizeof text, "Get in a car");
    else if (far > kStartCircle) snprintf(text, sizeof text, "Drive to the start of %s", t.name.c_str());
    else if (std::fabs(facing) > 40) snprintf(text, sizeof text, "Turn round: look through the gate");
    else if (car::live().speed > 1) snprintf(text, sizeof text, "Stop at the start line");
    else snprintf(text, sizeof text, "Stay here: the race starts"), ready = true;
    messages::task(text);

    View& v = screen::view();
    v.bearing = turn, v.meters = far;
    const bool menuOpen = (kero::api->get_state(kero::ctx) & KEROSENE_STATE_MENU_OPEN) != 0;
    g_still = ready && !menuOpen && !phone::isOpen() ? g_still + seconds : 0;
    if (g_still < 0.8) return;
    g_count = 3, g_beep = 4, g_grid = me;
    messages::taskDone();
    messages::say("Ready? Wait for my arm.");
    people::armUp(true);
    enter(State::Countdown);
}

// ---- 3, 2, 1 --------------------------------------------------------------------------------------------------------------
void begin(P3 me) {
    g_time = 0, g_gate = 0, g_wrong = 0, g_sample = 0;
    g_run = {}, g_run.mine = true, g_run.drive.add(me, 0);
    g_along = track().road.along(me, 0);
    g_misses = g_streak = g_points = 0, g_missAge = 1e9;
    g_nitro = kNitroCost, g_topSpeed = 0;  // enough for one push
    screen::view().split_age = screen::view().pop_age = screen::view().passed_age = -1;
    people::armUp(false), people::cheer(true);
    sounds::play("go");
    screen::flash(1.5f);
    car::raceTune(options.tuning), car::trafficStops(options.traffic);
    messages::task("Drive through the gates");
    enter(State::Racing);
    share::started(track().name.c_str(), int(track().gates.size()));
}
void countdown(P3 me, double seconds) {
    if (!car::live().driving || (kero::api->get_state(kero::ctx) & KEROSENE_STATE_MENU_OPEN)) {
        people::armUp(false);
        return enter(State::ToStart);
    }
    if (distance(me, g_grid) > kFalseStart) {  // no call can hold a car, so the rule does it
        people::armUp(false);
        messages::say("Too early! Back to the line.");
        sounds::play("split_bad");
        return enter(State::ToStart);
    }
    // "if (n = ...; test)" makes n first, then tests it. ceil rounds up, so 2.3 is still "3".
    if (const int n = int(std::ceil(g_count)); n < g_beep) g_beep = n, sounds::play("count");  // 3, 2, 1
    g_count -= float(seconds);
    if (g_count <= 0) begin(me);
}

// ---- racing -------------------------------------------------------------------------------------------------------------------
void finish();

void passGate(double at) {
    const Track& t = track();
    View& v = screen::view();
    v.passed = v.next[0], v.passed_age = 0;
    at = hundredths(at) / 100.0;  // what the clock shows is what counts
    g_run.splits.push_back(float(at));
    if (options.ghost && g_gate < g_ghost.splits.size()) {
        v.split = float(at) - g_ghost.splits[g_gate], v.split_age = 0;
        sounds::play(v.split <= 0 ? "split_good" : "split_bad", 0.5f);
    }
    g_nitro = std::min(1.f, g_nitro + kNitroGate), g_points += 100;
    ++g_gate;
    share::gate(int(g_gate), at);
    phone::redraw();
    if (g_gate == t.gates.size()) return finish();
    char name[16];
    snprintf(name, sizeof name, "gate_%d", int((g_gate - 1) % 8) + 1);  // eight bells that go up: you hear how far you are
    sounds::play(g_gate + 1 == t.gates.size() ? "gate_last" : name);
}

void nearMiss(double seconds) {
    View& v = screen::view();
    g_missAge += seconds;
    if (g_missAge > kStreakTime) g_streak = 0;
    const int n = options.nearMiss ? car::nearMisses() : 0;
    if (!n) return;
    g_misses += n, g_streak += n, g_missAge = 0;
    v.pop_points = 50 * n * g_streak, v.pop_age = 0, v.streak = g_streak;
    snprintf(v.pop, sizeof v.pop, "%s", n > 1 ? "BETWEEN THEM" : g_streak > 4 ? "UNTOUCHABLE" : "NEAR MISS");
    g_points += v.pop_points;
    g_nitro = std::min(1.f, g_nitro + kNitroMiss * n);
    sounds::play("near_miss");
}

void wrongWay(P3 me, double seconds) {
    const Path& road = track().road;
    const P3 here = road.pointAt(g_along), there = road.pointAt(g_along + 8);
    const float dx = me.x - g_last.x, dy = me.y - g_last.y;
    const bool missed = g_along > track().gateMetres[g_gate];  // you're past your next gate: then back is the right way
    const bool back = !missed && distance(me, here) < 60 && car::live().speed > 8 && dx * (there.x - here.x) + dy * (there.y - here.y) < 0;
    const double was = g_wrong;
    g_wrong = back ? g_wrong + seconds : 0;
    if (was < 0.8 && g_wrong >= 0.8) sounds::play("wrong_way");
}

void racing(P3 me, float heading, double seconds) {
    const Track& t = track();
    const double before = g_time;
    g_time += seconds;
    if (before < 4 && g_time >= 4) messages::taskDone();
    if (before < 6 && g_time >= 6) people::go(), sounds::crowdQuiet();
    if (g_time < 6 && options.crowd) sounds::crowd(place(t.start));

    if (!car::live().driving) {
        const int was = int(kBackInCar - g_outside);
        g_outside += seconds;
        if (g_outside > kBackInCar) return stop("You left your car, so the race is over.");
        char text[48];
        snprintf(text, sizeof text, "Get back in: %d", int(kBackInCar - g_outside) + 1);
        if (was != int(kBackInCar - g_outside) || g_outside == seconds) messages::task(text);
    } else if (g_outside > 0) {
        g_outside = 0, messages::taskDone();
    }

    // Did the way since the last tick go through the gate? "at" says when in this tick (0 to 1), so the time is right to the hundredth.
    if (const float at = crossed(t.gates[g_gate], t.radius, g_last, me); at >= 0) {
        passGate(before + seconds * at);
        if (g_state != State::Racing) return;
    }
    // Far off the road we don't know where along it you are. Then it goes on from your last gate.
    if (distance(me, t.road.pointAt(g_along)) > 200) g_along = g_gate ? t.gateMetres[g_gate - 1] : 0;
    g_along = t.road.along(me, g_along);

    g_sample += seconds;
    if (g_sample >= 0.1) g_sample = 0, g_run.drive.add(me, float(g_time));
    g_topSpeed = std::max(g_topSpeed, car::live().speed);
    nearMiss(seconds);
    wrongWay(me, seconds);
    if (g_nitroLeft > 0 && (g_nitroLeft -= seconds) <= 0) car::nitro(false);
    if (!g_finishCrowd && options.crowd && g_gate + 1 == t.gates.size() && distance(me, place(t.gates.back())) < 220) {
        g_finishCrowd = true;
        people::come(t.gates.back(), t.radius, false, false), people::cheer(true);
    }
    if (g_finishCrowd) sounds::crowd(place(t.gates.back()));

    View& v = screen::view();
    const Gate& next = t.gates[g_gate];
    sounds::beacon(place(next));
    v.bearing = turnTo(me, heading, place(next));
    v.meters = std::max(distance(me, place(next)), t.gateMetres[g_gate] - g_along);  // along the road, round its bends
    const float from = g_gate ? t.gateMetres[g_gate - 1] : 0, way = std::max(t.gateMetres[g_gate] - from, 1.f);
    v.progress = (float(g_gate) + std::clamp((g_along - from) / way, 0.f, 1.f)) / float(t.gates.size());
    v.ghost = -1;
    if (options.ghost && !g_ghost.drive.empty()) {
        const float metres = g_ghost.drive.metresAt(float(g_time));
        const P3 p = g_ghost.drive.pointAt(metres);
        v.ghost = g_ghost.progress(float(g_time)), v.rival = p, v.rival_shown = distance(me, p) > 4;
        marks::ghost(p);
        sounds::ghostEngine(p, g_ghost.drive.metresAt(float(g_time) + 0.5f) * 2 - metres * 2);
    } else {
        v.rival_shown = false;
        marks::hideGhost(), sounds::ghostQuiet();  // switched off on the way
    }
}

// ---- the end --------------------------------------------------------------------------------------------------------------------
void putBack() {  // all that a race changes, however it ends
    marks::hide();
    messages::hide();
    sounds::quiet();
    sounds::music(false);
    car::nitro(false), car::raceTune(false), car::trafficStops(false);
    g_nitroLeft = 0;
    View& v = screen::view();
    v.next_count = 0, v.rival_shown = false, v.wrong_way = -1;
}

void finish() {
    const Track& t = track();
    const double time = g_run.splits.back(), old = g_best[size_t(g_picked)], rival = g_ghost.splits.empty() ? 0 : g_ghost.splits.back();
    const int medal = t.medal(time);
    const bool record = old <= 0 || time < old;
    putBack();
    if (record) {
        g_best[size_t(g_picked)] = time;
        g_run.drive.add(place(t.gates.back()), float(time));
        if (!saveGhost(g_run, ghostFile(t))) kero::log("your best run couldn't be saved");
    }
    View& v = screen::view();
    v.result_age = 0, v.time = time, v.best = old, v.medal = medal, v.record = record && old > 0;
    snprintf(v.track, sizeof v.track, "%s", t.name.c_str());
    const float unit = options.mph ? 2.23694f : 3.6f;
    v.rows[0] = {"Against the ghost", "", 0};
    if (rival > 0) snprintf(v.rows[0].value, sizeof v.rows[0].value, "%+.2f s", time - rival), v.rows[0].color = time <= rival ? 0x3DFFA2FF : 0xFF5470FF;
    else snprintf(v.rows[0].value, sizeof v.rows[0].value, "-");
    v.rows[1] = {"Top speed", "", 0}, v.rows[2] = {"Near misses", "", 0}, v.rows[3] = {"Points", "", 0xF5B921FF};
    snprintf(v.rows[1].value, sizeof v.rows[1].value, "%.0f %s", g_topSpeed * unit, options.mph ? "mph" : "km/h");
    snprintf(v.rows[2].value, sizeof v.rows[2].value, "%d", g_misses);
    snprintf(v.rows[3].value, sizeof v.rows[3].value, "%d", g_points);
    sounds::play(medal < 3 ? "win" : "lose");
    screen::flash(0.8f);
    if (options.photo) screen::photo(), sounds::play("shutter", 0.6f);
    enter(State::Finished);
    g_time = 0;
    const int won = medal < 3 ? share::prize(kPrize[medal]) : 0;
    if (won) {
        char text[64];
        snprintf(text, sizeof text, "Prize money: $%d", won);
        messages::news(text);
    }
    messages::askAgain();
    share::finished(t.name.c_str(), time, medal, record);
}
void finished(double seconds) {
    g_time += seconds;
    const int answer = messages::answer();
    if (answer == 1) return start(g_picked);
    if (answer == 2 || g_time > 25) stop(nullptr);
}

// A mission of the game's has its own objective. It goes first: the race makes room.
bool missionOn(double seconds) {
    g_taskCheck += seconds;
    if (g_taskCheck < 1) return false;
    g_taskCheck = 0;
    g_missionSeen = messages::gameHasTask() ? g_missionSeen + 1 : 0;
    return g_missionSeen >= 3;  // three seconds in a row: not a line that was just going away
}
}  // namespace

State state() { return g_state; }
const std::vector<Track>& tracks() { return g_tracks; }
int picked() { return g_picked; }
void pick(int i) { g_picked = std::clamp(i, 0, int(g_tracks.size()) - 1); }
double best(int i) { return i >= 0 && i < int(g_best.size()) ? g_best[size_t(i)] : 0; }

void load() {
    g_state = State::Idle, g_picked = 0;
    g_best.clear();
    g_tracks = builtInTracks();
    for (const std::string& file : filesIn(kero::folder() + "tracks", ".txt")) {
        Track t;
        if (loadTrack(file, &t)) g_tracks.push_back(std::move(t));
        else kero::log("%s isn't a track", file.c_str());
    }
    for (const Track& t : g_tracks) {
        Ghost g;
        g_best.push_back(loadGhost(ghostFile(t), t.gates.size(), &g) ? g.splits.back() : 0);
    }
}
void add(Track t) {
    if (g_state != State::Idle) stop(nullptr);
    g_tracks.push_back(std::move(t)), g_best.push_back(0);
    g_picked = int(g_tracks.size()) - 1;
}

void start(int i) {
    stop(nullptr);
    if (recorder::on()) recorder::cancel(), messages::news("Recording stopped: a race starts.");
    pick(i);
    const Track& t = track();
    // Your own best run if there is one, else a driver who gets silver.
    if (!loadGhost(ghostFile(t), t.gates.size(), &g_ghost)) g_ghost = pacer(t, t.silver);
    g_atStart = g_finishCrowd = g_away = false, g_missionSeen = 0, g_taskCheck = 0;
    View& v = screen::view();
    v.gates = int(t.gates.size()), v.gate = 0, v.progress = 0, v.ghost = -1, v.race_time = 0, v.result_age = -1;
    enter(State::ToStart);
    if (options.music) sounds::music(true);
    char text[250];
    snprintf(text, sizeof text, "Far away? In Kerosene's menu, open Teleport > Locations > By Category > Street Race: Starts, and choose \"%s: Start\".", t.name.c_str());
    messages::help(text);
}
void stop(const char* why) {
    if (g_state == State::Idle) return;
    const bool wasRace = g_state == State::Racing;
    putBack();
    people::go();
    car::putAway();
    screen::view().result_age = -1;
    enter(State::Idle);
    if (wasRace) share::stopped();
    if (why) messages::news(why);
}
void useNitro() {
    if (g_state != State::Racing || g_nitroLeft > 0 || g_nitro < kNitroCost || !car::live().driving) return;
    g_nitro -= kNitroCost, g_nitroLeft = kNitroTime;
    car::nitro(true);
    sounds::play("nitro");
}

void tick(P3 me, float heading, bool here, double seconds) {
    if (g_state == State::Idle) return;
    // A loading screen ends the race. But on it the car can't be reached, and then its handling couldn't be put back: so end it right after.
    if (!here) return void(g_away = true);
    if (g_away) return stop("The race is over.");
    if ((g_state == State::Racing || g_state == State::Countdown) && jumped(g_last, me, seconds)) return stop("You were moved, so the race is over.");
    if (g_state != State::Finished && missionOn(seconds)) return stop("The race stops for your mission.");

    switch (g_state) {
    case State::ToStart: toStart(me, heading, seconds); break;
    case State::Countdown: countdown(me, seconds); break;
    case State::Racing: racing(me, heading, seconds); break;
    case State::Finished: finished(seconds); break;
    default: break;
    }
    g_last = me;
    if (g_state == State::Idle || g_state == State::Finished) return;

    // The rest of what the screen shows. screen.cpp and hud_draw.cpp only draw it.
    View& v = screen::view();
    if (g_state == State::Racing && g_count > -1) g_count -= float(seconds);
    v.count = g_state == State::ToStart ? -1 : g_count;
    v.race_time = g_state == State::Racing ? g_time : 0;
    v.gate = int(g_gate) * (g_state == State::Racing);
    v.nitro = g_nitro, v.nitro_ready = g_nitro >= kNitroCost, v.boosting = g_nitroLeft > 0, v.wrong_way = g_wrong > 0 ? float(g_wrong) : -1;
    v.speed = car::live().speed * (options.mph ? 2.23694f : 3.6f), v.mph = options.mph;
    v.rpm = car::live().rpm, v.redline = car::live().redline, v.gear = car::live().gear;
    showGates(me);
}
}  // namespace race
