// Kerosene - every person, vehicle, object and pickup that's loaded: see entities.h.
#include "kerosene.h"
#include "entities.h"
#include "vhx.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace entities {
namespace {
constexpr double kEvery = 0.25, kSeldom = 2, kSeldomer = 10;  // seconds between two looks; the last for objects and pickups
constexpr double kShare = 100;                // a look takes at most 1/100 of the time: one of 5 ms comes every half second
constexpr double kFrame = 0.008;              // two kinds aren't looked at in one frame, if the second can wait
constexpr double kRefused = 10;               // ViceHook writes a line in its log each time it can't
constexpr float kFast = 120;                  // m/s: nothing goes faster
constexpr const char* kNames[kKinds] = {"people", "vehicles", "objects", "pickups"};
constexpr uint64_t kPickupThere = 0x52BF8B2E503E358Aull, kPickupObject = 0x9CF4DA51AF6643AAull;  // DOES_PICKUP_EXIST, GET_PICKUP_OBJECT

struct List {
    std::vector<Seen> seen;
    double at = -1e9, every = kEvery, notBefore = -1e9;
    bool ok = false, said = false;
} g_lists[kKinds];
double g_lastLook = -1e9;  // of any kind

Vector3 placeOf(int kind, const Entity& e) {
    Entity on = e;
    if (kind == VH_WORLD_PICKUPS) on = game::nativeOk(kPickupObject) ? OBJECT::GET_PICKUP_OBJECT(e) : Entity{};
    if (game::exists(on)) return game::coords(on);
    Vector3 nowhere = game::vec(0, 0, 0);
    nowhere.x = std::numeric_limits<float>::quiet_NaN();
    return nowhere;
}

bool look(int kind, List& l) {
    static std::vector<Entity> found(1024);
    const auto ask = [&] { return vhx::calls().worldGetAll(kind, found.data(), int(found.size())); };
    int n = ask();
    if (n > int(found.size())) found.resize(size_t(n) + 256), n = ask();
    if (n < 0) return false;
    n = std::min(n, int(found.size()));
    l.seen.clear();
    l.seen.reserve(size_t(n));
    for (int i = 0; i < n; ++i) {
        const Entity& e = found[size_t(i)];
        Vector3 at;
        if (here(kind, e, &at)) l.seen.push_back({e, at});
    }
    return true;
}
}  // namespace

const std::vector<Seen>* all(int kind) {
    if (kind < 0 || kind >= kKinds || !vhx::ready(vhx::Feature::WorldList)) return nullptr;
    List& l = g_lists[kind];
    const double now = util::now(), age = now - l.at;
    if (now < l.notBefore) return nullptr;
    if (l.ok && (age < l.every || (age < 2 * l.every && now - g_lastLook < kFrame))) return &l.seen;
    l.ok = look(kind, l);
    if (!l.ok) {
        l.notBefore = now + kRefused;
        return nullptr;
    }
    l.at = g_lastLook = util::now();
    const double took = l.at - now;
    // There are far more objects, and nothing of Kerosene's own needs them: ViceHook 0.31.0 takes 7 to 21 ms for them.
    const bool things = kind == VH_WORLD_OBJECTS || kind == VH_WORLD_PICKUPS;
    l.every = std::min(things ? kSeldomer : kSeldom, std::max(kEvery, took * kShare * (things ? 3 : 1)));
    if (!l.said) {
        l.said = true;
        util::log("world list: %d %s, read in %.1f ms (again after %.2f s)", int(l.seen.size()), kNames[kind], took * 1000, l.every);
    }
    return &l.seen;
}
bool here(int kind, const Entity& e, Vector3* at) {
    if (kind == VH_WORLD_PICKUPS ? game::nativeOk(kPickupThere) && !OBJECT::DOES_PICKUP_EXIST(e) : !game::exists(e)) return false;
    *at = placeOf(kind, e);
    return true;
}
bool works(int kind) { return kind >= 0 && kind < kKinds && vhx::ready(vhx::Feature::WorldList) && util::now() >= g_lists[kind].notBefore; }
float moved(int kind) { return 5 + kFast * float(std::min(10.0, std::max(0.0, util::now() - g_lists[kind].at))); }

void mark(const Entity& e, const char* owner) {
    if (vhx::ready(vhx::Feature::EntityOwners)) vhx::calls().entityOwnerSet(e, owner);
}
std::string owner(const Entity& e) {
    char who[65] = "";
    if (vhx::ready(vhx::Feature::EntityOwners)) vhx::calls().entityOwnerGet(e, who, sizeof who);
    return who;
}
}  // namespace entities
