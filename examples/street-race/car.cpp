// Teaches: spawning in a job, a plate, handling, revs, and passing cars closely.
// What each function is for is in the .h file of the same name.
#include "car.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace car {
namespace {
using kero::api;
using kero::can;
using kero::ctx;

constexpr const char* kModel = "banshee";     // the second word of a line in data\vehicles.txt. A wrong name still builds, and then no car comes
constexpr const char* kPlate = "GO   VI1";    // 1 to 8 letters, digits and blanks. The state's logo hides the 4th and 5th

Live g_live;
bool g_tuned, g_siren, g_nitro;
struct Id { uint64_t id[2]; };  // uint64_t[2] is the game's number for one car. It has two parts: compare both
uint64_t g_ours[2];
std::vector<Id> g_old;   // cars of ours from earlier races: you sat in them, so they stayed
std::vector<Id> g_late;  // came while the addon was off: they go when it starts again
bool g_coming;
int g_order;  // counts up with each bring() and putAway(), so a car that comes too late knows nobody waits for it any more

bool same(const uint64_t a[2], const uint64_t b[2]) { return a[0] == b[0] && a[1] == b[1]; }
bool none(const uint64_t a[2]) { return !a[0] && !a[1]; }

// Handling is set as a factor of what the car has by itself (own), never of what it has now (now): else every race would add up.
void factor(int32_t field, float by) {
    float own;
    if (api->vehicle_handling_get(ctx, g_live.id, field, nullptr, &own) == KEROSENE_OK) api->vehicle_handling_set(ctx, g_live.id, field, own * by);
}
void setTune() {
    if (!can(kero::Handling) || !g_live.driving) return;
    factor(KEROSENE_HANDLING_GRIP, g_nitro ? 1.35f : 1.2f);  // nitro needs more grip, or the wheels just spin
    factor(KEROSENE_HANDLING_BRAKES, 1.3f);
}
void setNitro() {
    if (!g_live.driving) return;
    if (can(kero::Handling)) {
        float gears = 0;  // reverse counts too, so a car with 6 gears says 7
        api->vehicle_handling_get(ctx, g_live.id, KEROSENE_HANDLING_GEAR_COUNT, &gears, nullptr);
        for (int g = 1; g < int(gears); ++g) {
            if (g_nitro) factor(KEROSENE_HANDLING_GEAR(g), 1.3f);  // a shorter gear pulls harder
            else api->vehicle_handling_reset(ctx, g_live.id, KEROSENE_HANDLING_GEAR(g));
        }
        if (!g_nitro && !g_tuned) api->vehicle_handling_reset(ctx, g_live.id, KEROSENE_HANDLING_GRIP);
    }
    // Shorter gears alone run out of revs, so the car may go faster too. KEROSENE_BUSY means the player's own Top Speed Boost is on: that wins.
    if (can(kero::GameValue)) {
        if (g_nitro) api->game_value_set(ctx, "vehicle.top_speed_boost", g_live.id, 40);
        else api->game_value_clear(ctx, "vehicle.top_speed_boost", g_live.id);
    }
}
void giveBack(const uint64_t id[2]) {
    if (none(id)) return;
    if (can(kero::Handling)) api->vehicle_handling_reset(ctx, id, KEROSENE_HANDLING_ALL);
    if (can(kero::SirenTraffic)) api->vehicle_siren_traffic(ctx, id, 0);
    if (can(kero::GameValue)) api->game_value_clear(ctx, nullptr, id);
    if (can(kero::Owner)) api->entity_owner_set(ctx, id, 0);
}
// The race puts its things on the car you sit in, also when you change cars on the way.
void applyAll() {
    if (!g_live.driving) return;
    if (g_tuned) {
        setTune();
        // Other mods clear cars away, or change them. With our name on it a well-behaved one leaves it alone.
        if (can(kero::Owner)) api->entity_owner_set(ctx, g_live.id, 1);
    }
    if (g_siren && can(kero::SirenTraffic)) api->vehicle_siren_traffic(ctx, g_live.id, 1);
    if (g_nitro) setNitro();
}

void KEROSENE_CALL onEntered(void*, const KeroEventV1* event) {
    const auto* e = static_cast<const KeroVehicleEventV1*>(event->data);
    g_live = {};
    g_live.driving = e->driver != 0;
    memcpy(g_live.id, e->vehicle, sizeof g_live.id);
    applyAll();
}
void KEROSENE_CALL onExited(void*, const KeroEventV1*) {
    giveBack(g_live.id);
    g_live = {};
}

// No event tells about a car you were in before the addon started, or that you slid over from the other seat. But nothing on foot goes
// 12 metres a second for a whole second, and the car nearest to you is then the one around you.
void findCar(float seconds) {
    static float fast;
    fast = !g_live.driving && g_live.speed > (none(g_live.id) ? 12 : 4) ? fast + seconds : 0;
    if (fast < 1) return;
    fast = 0;
    if (!none(g_live.id)) {  // we know the car already: only the seat was wrong
        g_live.driving = true;
        return applyAll();
    }
    if (!can(kero::WorldList)) return;
    KeroWorldOptionsV1 near = {sizeof near};
    near.radius = 3;
    uint64_t found[1][2];
    uint32_t count = 0;
    if (api->world_list(ctx, KEROSENE_ENTITY_VEHICLE, &near, found, 1, &count) != KEROSENE_OK || !count) return;
    memcpy(g_live.id, found[0], sizeof g_live.id);
    g_live.driving = true;
    applyAll();
}

void readDial() {
    if (!can(kero::GameValue) || !g_live.driving) return;
    double rpm, redline, gear;
    if (api->game_value_get(ctx, "vehicle.rpm", g_live.id, &rpm, nullptr) != KEROSENE_OK ||
        api->game_value_get(ctx, "vehicle.redline_rpm", g_live.id, &redline, nullptr) != KEROSENE_OK || redline < 1) {
        g_live.rpm = -1;  // an electric car, say
        return;
    }
    g_live.rpm = std::clamp(float(rpm / redline) * g_live.redline, 0.f, 1.f);
    g_live.gear = api->game_value_get(ctx, "vehicle.gear", g_live.id, &gear, nullptr) == KEROSENE_OK ? int(gear) : 0;
}

void remove(const uint64_t id[2]) {
    if (api->delete_spawned(ctx, id) == KEROSENE_NOT_ACTIVE) g_late.push_back({{id[0], id[1]}});
}

// Loading a model and making a car takes many frames. So it's done in a job, which may wait; the game goes on meanwhile.
struct Order { int number; Gate at; } g_ordered;
void KEROSENE_CALL bringJob(void*) {
    static int taken;
    const Order order = g_ordered;
    // Stop, then start again at once: two jobs are waiting, and both would read the newest order. So each order is taken once.
    if (order.number != g_order || order.number == taken) return;
    taken = order.number;
    uint64_t made[2] = {};
    const P3 f = forward(order.at.h);  // 6 metres before the line: a teleport puts you right on it
    const int32_t r = api->spawn_vehicle(ctx, api->model_key(ctx, kModel), order.at.x - f.x * 6, order.at.y - f.y * 6, order.at.z + 0.5f, order.at.h, made);
    // The plate must come right here: a car only takes one in its first second.
    if (r == KEROSENE_OK && can(kero::Plate)) api->vehicle_plate_set(ctx, made, kPlate);
    if (order.number != g_order) {  // the race was called off while we waited
        // made, whatever r says: switched off while it loaded, the answer is KEROSENE_NOT_ACTIVE, and the car may be there
        if (!none(made)) remove(made);
        return;
    }
    g_coming = false;
    if (r == KEROSENE_OK) memcpy(g_ours, made, sizeof g_ours);
    else kero::log("the race car didn't come (%d). Any car of your own works too", r);
}
}  // namespace

const Live& live() { return g_live; }

void start() {
    g_live = {}, g_tuned = g_siren = g_nitro = g_coming = false;
    g_ours[0] = g_ours[1] = 0;
    for (const Id& car : g_late) api->delete_spawned(ctx, car.id);
    g_late.clear();
    api->subscribe(ctx, KEROSENE_EVENT_VEHICLE_ENTERED, onEntered, nullptr);
    api->subscribe(ctx, KEROSENE_EVENT_VEHICLE_EXITED, onExited, nullptr);
}

void tick(P3 me, bool moved, float seconds) {
    static P3 last;
    // There's no call for the speed: it's the way since the last tick. One tick alone jumps about, so it's smoothed over a fifth of a second.
    if (!moved && seconds > 0) g_live.speed += (distance(last, me) / seconds - g_live.speed) * std::min(1.f, seconds / 0.2f);
    last = me;
    findCar(seconds);
    readDial();
}
void stop() {
    giveBack(g_live.id);
    putAway();
    g_tuned = g_siren = g_nitro = false;
}
void forget() {
    if (g_tuned && can(kero::Owner)) api->entity_owner_set(ctx, g_live.id, 0);  // Turn Everything Off leaves this one to us
    g_tuned = g_siren = g_nitro = false;
}

void bring(const Gate& at) {
    if (g_coming || !none(g_ours) || !KEROSENE_API_HAS(api, spawn_vehicle)) return;
    std::vector<Id> old;
    old.swap(g_old);
    for (const Id& car : old) {  // the cars of earlier races, now that a new one comes
        if (same(car.id, g_live.id)) g_old.push_back(car);
        else remove(car.id);
    }
    g_ordered = {++g_order, at};
    g_coming = api->post_job(ctx, "Street Race: the race car", bringJob, nullptr) == KEROSENE_OK;
}
void putAway() {
    ++g_order, g_coming = false;
    if (none(g_ours)) return;
    if (isOurs()) g_old.push_back({{g_ours[0], g_ours[1]}});  // you sit in it: keep it until another one is brought
    else remove(g_ours);
    g_ours[0] = g_ours[1] = 0;
}
bool isOurs() { return !none(g_ours) && same(g_ours, g_live.id); }
bool coming() { return g_coming; }

void raceTune(bool on) {
    if (g_tuned == on) return;
    g_tuned = on;
    if (on) applyAll();
    else if (!none(g_live.id)) {
        if (can(kero::Handling)) api->vehicle_handling_reset(ctx, g_live.id, KEROSENE_HANDLING_ALL);
        if (can(kero::Owner)) api->entity_owner_set(ctx, g_live.id, 0);
    }
}
void trafficStops(bool on) {
    if (g_siren == on) return;
    g_siren = on;
    if (can(kero::SirenTraffic) && !none(g_live.id)) api->vehicle_siren_traffic(ctx, g_live.id, on);
}
void nitro(bool on) {
    if (g_nitro == on) return;
    g_nitro = on;
    setNitro();
    if (g_tuned) setTune();
}

int nearMisses() {
    struct Passing { uint64_t id[2]; float speed; };
    static std::vector<Passing> passing;  // the ones beside you now
    static uint64_t counted[16][2];       // the last ones, so each car counts once
    static int at;
    if (!can(kero::WorldList) || !g_live.driving || g_live.speed < 20) return passing.clear(), 0;
    KeroWorldOptionsV1 near = {sizeof near};
    near.radius = 4.5f;  // from the middle of your car to the middle of theirs: about a metre between the mirrors
    uint64_t cars[8][2];
    uint32_t count = 0;
    if (api->world_list(ctx, KEROSENE_ENTITY_VEHICLE, &near, cars, 8, &count) != KEROSENE_OK) return 0;
    count = std::min(count, 8u);
    // It counts when it's behind you and you're still about as fast: a crash is no near miss. A trailer never gets behind, so it never counts.
    int fresh = 0;
    for (size_t i = passing.size(); i-- > 0;) {
        if (std::any_of(cars, cars + count, [&](const uint64_t* c) { return same(c, passing[i].id); })) continue;
        if (g_live.speed > passing[i].speed * 0.85f) ++fresh;
        memcpy(counted[at++ % 16], passing[i].id, sizeof counted[0]);
        passing.erase(passing.begin() + int(i));
    }
    for (uint32_t i = 0; i < count; ++i) {
        const auto isThis = [&](const uint64_t* p) { return same(p, cars[i]); };
        if (isThis(g_live.id) || std::any_of(counted, counted + 16, isThis) || std::any_of(passing.begin(), passing.end(), [&](const Passing& p) { return isThis(p.id); })) continue;
        double rpm = can(kero::GameValue) ? 0 : 1;  // a parked car is no challenge: its engine is off
        if (can(kero::GameValue)) api->game_value_get(ctx, "vehicle.rpm", cars[i], &rpm, nullptr);
        if (rpm > 0) passing.push_back({{cars[i][0], cars[i][1]}, g_live.speed});
    }
    return fresh;
}
}  // namespace car
