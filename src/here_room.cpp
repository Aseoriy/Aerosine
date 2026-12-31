// Kerosene - the Here menus: the place you open one at. What is in the way, how far down the floor is, and up from a seat first.
#include "here.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <cmath>
#include <cstring>

namespace nativeWardrobe {
bool wallBetween(Vector3 from, Vector3 to, int what, Ped but, Vector3* at) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, what, but, 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, hit, end, normal, ent, FALSE) != 2 || !(hit[0] & 0xFF)) return false;  // GET_SHAPE_TEST_RESULT
    memcpy(at, end, sizeof *at);
    return true;
}
float floorUnder(Vector3 at, Ped but) {
    Vector3 floor;
    return wallBetween(at, game::vec(at.x, at.y, at.z - 2.f), 1 | 16, but, &floor) ? at.z - floor.z : -1.f;
}
float floorBelow(Ped me) {
    const float down = floorUnder(game::coords(me), me);
    return down > 0.8f && down < 1.3f ? down : 1.027f;
}
// How far the view before you reaches (up to `reach`) if you faced `heading`: the menus' cameras stand up to about 1.5 m before you.
float roomBefore(Ped me, float heading, float reach, bool low) {
    const float k = 0.01745329252f;
    const Vector3 c = game::coords(me);
    float room = reach;
    const float wide = reach > 2.f ? 9.f : 18.f;
    for (const float side : {-wide, 0.f, wide})
        for (const float up : {0.1f, 0.6f, -0.7f}) {
            if (up < 0.f && !low) continue;
            const float a = (heading + side) * k;
            const Vector3 from = game::vec(c.x, c.y, c.z + up), to = game::vec(c.x - std::sin(a) * reach, c.y + std::cos(a) * reach, c.z + up);
            Vector3 at;
            if (!wallBetween(from, to, -1, me, &at)) continue;
            room = (std::min)(room, game::dist(from, at));
        }
    return room;
}
// Close before a wall the camera stood behind it and the menu showed the void: you turn to where there is room first
void turnToRoom(Ped me, float reach) {
    const float unit = camRad() ? 57.2957795f : 1.f, was = game::heading(me) * unit;  // the game's angles are radians here: the looks below are in degrees
    float best = was, room = roomBefore(me, was, reach);
    const float before = room;
    for (const float turn : {30.f, -30.f, 45.f, -45.f, 60.f, -60.f, 90.f, -90.f, 120.f, -120.f, 135.f, -135.f, 150.f, -150.f, 180.f}) {
        if (room >= reach - 0.3f) break;
        const float r = roomBefore(me, was + turn, reach);
        if (r > room + 0.1f) { room = r; best = was + turn; }
    }
    if (best == was) return;
    ENTITY::SET_ENTITY_HEADING(me, best / unit);
    util::log("Here: %.1f m of room before you, turned by %.0f degrees to %.1f m", before, best - was, room);
}
namespace {
// Sitting (the sofa at home) the shop menus never open, and the wardrobe takes the seat for the floor: up first, then on
void (*g_standThen)() = nullptr;
double g_standSince = 0, g_standOk = 0;
int g_standTry = 0;
bool sitting(Ped me) {
    const float down = floorUnder(game::coords(me), me);
    return down >= 0.f && down < 0.8f;
}
}  // namespace
bool standFirst(Ped me, void (*then)()) {  // true: not yet, `then` runs once you stand
    if (g_standThen) return true;
    if (!sitting(me)) return false;
    g_standThen = then;
    g_standSince = util::now();
    g_standOk = 0;
    g_standTry = 0;
    TASK::CLEAR_PED_TASKS(me, TRUE, FALSE);
    util::log("%s", "Here: you sit: standing up first");
    ui::close();
    return true;
}
void standTick(double now) {
    if (!g_standThen) return;
    const Ped me = game::me();
    const double t = now - g_standSince;
    if (!sitting(me)) {
        if (g_standOk == 0) g_standOk = now;
        if (now - g_standOk < 0.4) return;
        util::log("Here: standing after %.1f s", t);
        const auto then = g_standThen;
        if (jobs::post("Here", then)) g_standThen = nullptr;  // (the queue can be full: again next frame)
        return;
    }
    g_standOk = 0;
    if (t > 2.5 && g_standTry == 0) {
        g_standTry = 1;
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
        util::log("%s", "Here: still sitting: up at once");
    }
    if (t > 5.0) {
        g_standThen = nullptr;
        util::notify("%s", "Please stand up first");
    }
}
}  // namespace nativeWardrobe
#endif
