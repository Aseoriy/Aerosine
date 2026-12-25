// Teaches: a crowd, arms that move, and a pistol.
// What each function is for is in the .h file of the same name.
#include "people.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace people {
namespace {
using kero::api;
using kero::can;
using kero::ctx;

constexpr const char* kStarter = "cs_amb_race_organizer";
constexpr const char* kCrowd[] = {"a_m_y_aa_tourist_casual_mixed_mid_00", "a_f_m_aa_touristhigh_mixed_mixed_high_00", "a_m_x_aa_tourist_casual_xxl_low_00",
                                  "a_f_x_aa_tourist_casual_mixed_low_00", "a_m_o_aa_tourist_mixed_mixed_high_00", "a_m_y_aa_touristgeneral_mixed_mixed_mid_00"};

struct Person { uint64_t id[2]; bool starter; };
std::vector<Person> g_people;
std::vector<Person> g_late;  // made after the addon was switched off: deleted when it starts again
int g_order;                 // as in car.cpp: a crowd that comes too late goes at once
struct Order { int number; Gate at; float radius; bool starter, pistol; } g_ordered;
bool g_armUp, g_cheer;
float g_time;

// The bone's own directions differ from bone to bone, and the turn goes on top of what the ped does anyway. These were found by trying.
void raise(const Person& p, float upper, float fore) {
    api->ped_bone_turn(ctx, p.id, "right_upper_arm", 0, 0, upper);
    api->ped_bone_turn(ctx, p.id, "right_forearm", 0, 0, fore);
}

bool make(const Order& order, const char* model, float ahead, float side, float heading, bool starter) {
    const P3 f = forward(order.at.h);
    const float x = order.at.x + f.x * ahead + f.y * side, y = order.at.y + f.y * ahead - f.x * side;
    Person p = {{}, starter};
    // A ped's place is its middle, a metre above its feet.
    if (api->spawn_ped(ctx, api->model_key(ctx, model), x, y, order.at.z + 1, heading, p.id) != KEROSENE_OK) return true;
    if (order.number != g_order) {  // while we waited the race was called off
        if (api->delete_spawned(ctx, p.id) == KEROSENE_NOT_ACTIVE) g_late.push_back(p);
        return false;
    }
    g_people.push_back(p);
    return true;
}

void KEROSENE_CALL comeJob(void*) {
    static int taken;  // as in car.cpp: two jobs must not both make the newest crowd
    const Order order = g_ordered;
    if (order.number != g_order || order.number == taken) return;
    taken = order.number;
    int room = 1 + int(sizeof kCrowd / sizeof *kCrowd);
    if (can(kero::SpawnBudget)) {  // ask before spawning a crowd: the peds are shared by all addons
        KeroSpawnBudgetV1 budget = {sizeof budget};
        if (api->spawn_budget(ctx, KEROSENE_ENTITY_PED, &budget) == KEROSENE_OK) room = std::min(room, budget.left);
    }
    constexpr float kHalfTurn = 3.14159f;
    if (order.starter && room-- > 0) {
        if (!make(order, kStarter, 16, 6, order.at.h + kHalfTurn, true)) return;  // ahead of the line and to the right, looking at you
        // A gun in someone's hands can bring the police, so it's off until the player wants it. No bullets in it either way.
        if (order.pistol && can(kero::GiveWeapon) && !g_people.empty() && g_people.back().starter) {
            const Person p = g_people.back();
            const uint32_t gun = api->weapon_find(ctx, "Duke 1922");
            if (gun && api->weapon_give(ctx, p.id, gun, KEROSENE_WEAPON_IN_HAND) == KEROSENE_OK && can(kero::Ammo)) api->weapon_ammo_set(ctx, p.id, gun, 0, 0);
            if (order.number != g_order) return;
        }
    }
    const float beside = std::max(9.f, order.radius * 0.7f);  // metres from the middle: a wide gate is on a wide road
    int i = 0;
    for (const char* model : kCrowd) {
        if (room-- <= 0) return;
        const float side = i % 2 ? beside : -beside;
        if (!make(order, model, 3 + 1.6f * float(i / 2), side, order.at.h + (side > 0 ? 1.57f : -1.57f), false)) return;  // looking at the road
        // The same six models each time, but not the same six bodies.
        if (can(kero::Body) && !g_people.empty()) api->ped_body_set(ctx, g_people.back().id, "belly_fat", 0.15f * float((i * 7) % 5));
        ++i;
    }
}
}  // namespace

void start() {
    for (const Person& p : g_late) api->delete_spawned(ctx, p.id);
    g_late.clear();
}
void come(const Gate& at, float radius, bool starter, bool pistol) {
    go();
    if (!KEROSENE_API_HAS(api, spawn_ped)) return;
    g_ordered = {g_order, at, radius, starter, pistol};
    api->post_job(ctx, "Street Race: the crowd", comeJob, nullptr);
}
void go() {
    ++g_order;
    for (const Person& p : g_people) api->delete_spawned(ctx, p.id);  // their arms go back with them
    g_people.clear();
    g_armUp = g_cheer = false;
}
void armUp(bool up) { g_armUp = up; }
void cheer(bool on) { g_cheer = on; }

void tick(float seconds) {
    static bool was;
    g_time += seconds;
    if (!can(kero::BoneTurn)) return;
    if (g_armUp || g_cheer) {
        int i = 0;
        for (const Person& p : g_people) {
            ++i;
            if (p.starter ? g_armUp : g_cheer) raise(p, p.starter ? 80.f : 70 + 18 * std::sin(g_time * 9 + float(i) * 1.7f), p.starter ? 60.f : 45.f);  // everyone in their own rhythm
            else api->ped_bone_clear(ctx, p.id, nullptr);
        }
    } else if (was) {
        for (const Person& p : g_people) api->ped_bone_clear(ctx, p.id, nullptr);
    }
    was = g_armUp || g_cheer;
}
}  // namespace people
