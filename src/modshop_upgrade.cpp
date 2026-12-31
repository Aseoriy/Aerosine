// Kerosene - the full upgrades in Mod Shop Anywhere's "Extras" tab. For the shop each is one part; on the car it is up to ten. They are chosen
// while the car is as it was and put on when the shop shows the upgrade. Which one is on is read from the car: the shop also changes parts
// without a word about ours (a kit, leaving a page without buying).
#include "modshop_extras.h"
#include "modshop_upgrade_file.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string>

#ifdef _MSC_VER
namespace modshopExtras {
namespace {
using upgradeFile::Parts;
int g_goal = 0, g_goalOn = 0;  // the one the shop asked for, the one on the car
double g_goalAt = 0;           // when it asked
Parts g_plan[3];               // each goal's parts
size_t g_planned = 0;          // the car's parts they were chosen for (partsSignature), 0: not chosen yet
Parts g_before;                // what the car had before an upgrade of an earlier session
// Put on last: what is missing goes on again for a while (goalAgain).
Parts g_put;
double g_putAt = 0, g_againAt = 0;
constexpr double kAgainEvery = 0.25, kAgainFor = 2.0;
// The shop changes all parts of a set at once: a kit, or the car as it was after one.
constexpr int kWholeSet = 4;  // that many others at once are a set
double g_setAt = 0;           // the shop's last change, and how many parts of the game's it put on then
int g_setOf = 0;

Parts without(Parts parts) {
    for (const uint32_t slot : kOwnPages) parts.erase(slot);
    return parts;
}
// What the slots of a full upgrade held before Kerosene changed them.
Parts stock() {
    Parts out = vshop::stockParts(g_car, true);
    for (const auto& [slot, item] : vshop::stockParts(g_car, false))
        if (std::any_of(std::begin(g_plan), std::end(g_plan), [s = slot](const Parts& plan) { return plan.count(s) != 0; })) out[slot] = item;
    for (const auto& [slot, item] : g_before) out[slot] = item;
    return without(std::move(out));
}
Parts partsFor(int goal) { return goal == kStockGoal ? stock() : g_plan[goal - 1]; }
// All its slots: where another goal changed one this goal has nothing for, what was there before.
Parts wholeFor(int goal) {
    Parts out = stock();
    if (goal != kStockGoal) for (const auto& [slot, item] : g_plan[goal - 1]) out[slot] = item;
    return out;
}
int missing(const Parts& parts) {
    return int(std::count_if(parts.begin(), parts.end(), [](const auto& p) { return vshop::readSlot(g_car, p.first) != int64_t(p.second); }));
}
bool onCar(int goal) {
    const Parts parts = partsFor(goal);
    return (goal == kStockGoal || !parts.empty()) && missing(parts) == 0;
}
void putAgain(Parts parts) {
    g_put = std::move(parts);
    g_putAt = util::now();
    g_againAt = g_putAt + kAgainEvery;
}

std::wstring filePath() { return util::dataDir() + L"vehicle_upgrades.txt"; }
void keep() {
    const upgradeFile::Car car{game::modelOf(g_car), g_goal, stock(), {g_plan[0], g_plan[1], g_plan[2]}};
    if (!util::writeFile(filePath(), upgradeFile::withCar(car, util::readLines(filePath())))) util::log("%s", "extras: vehicle_upgrades.txt can't be written");
}
void find() {
    const uint64_t model = game::modelOf(g_car);
    upgradeFile::Car car;
    for (const std::string& line : util::readLines(filePath())) {
        if (!upgradeFile::carFrom(line, &car) || car.model != model || missing(car.plans[car.goal - 1])) continue;
        std::move(std::begin(car.plans), std::end(car.plans), std::begin(g_plan));
        g_before = std::move(car.before);
        g_goal = g_goalOn = car.goal;
        g_planned = 1;
        return util::log("extras: full upgrade %d from before", g_goal);
    }
}

// The shop itself puts back what was on the car when its page closes without a purchase.
void readFromCar() {
    static double s_next = 0;
    const double now = util::now();
    if (!g_on || g_goal != g_goalOn || now < s_next || now - g_putAt < 1.2 || !game::exists(g_car)) return;
    s_next = now + 0.2;
    if (g_goalOn && onCar(g_goalOn)) return;
    int on = 0;
    for (const int goal : {kStockGoal, 1, 2, 3}) if (!on && onCar(goal)) on = goal;
    if (on == g_goalOn) return;
    util::log("extras: full upgrade %d isn't on the car (any more), %d is", g_goalOn, on);
    g_goal = g_goalOn = on;
}
// True once each goal has its parts, chosen for the car without a full upgrade.
bool plan() {
    const size_t sig = vshop::partsSignature(g_car) | 1;
    if (g_planned && (g_planned == sig || (g_goalOn && g_goalOn != kStockGoal))) return true;
    if (!vperf::ready(g_car) && util::now() - g_goalAt < 8.0) return false;  // (some 5 s at 26 frames per second) a car the game can't rate gets the highest stages
    for (int i = 0; i < 3; ++i) {
        if (!vshop::upgradePlan(g_car, i, &g_plan[i])) g_plan[i].clear();
        g_plan[i] = without(std::move(g_plan[i]));
    }
    g_planned = sig;
    return true;
}
// The shop takes the last choice's parts off a moment after it said so: one that both have was still on the car when ours went on, and
// gone then.
void goalAgain() {
    const double now = util::now();
    if (g_put.empty() || now < g_againAt) return;
    if (!g_goal || g_goal != g_goalOn || now - g_putAt > kAgainFor || !game::exists(g_car)) return g_put.clear();
    g_againAt = now + kAgainEvery;
    std::vector<uint32_t> refused;
    if (const int n = vshop::putParts(g_car, g_put, &refused); n > 0) util::log("extras: full upgrade %d: %d parts again", g_goal, n);
    for (const uint32_t slot : refused) g_put.erase(slot);
}
// Between two kits the shop asks for the bought upgrade too, along with the parts of the next kit: it stays off then. After the last kit
// the shop puts the upgrade's own parts back itself, all but a few.
bool askedWithSet() { return g_setOf >= kWholeSet && std::fabs(g_setAt - g_goalAt) < 0.05; }
void putOn() {
    const bool set = askedWithSet();
    if (set && missing(partsFor(g_goal)) > 2) {
        g_goal = g_goalOn = 0;
        return;
    }
    if (g_goal != kStockGoal && !set && !plan()) return;  // (back after a kit: its parts are the ones chosen before)
    Parts parts = wholeFor(g_goal);
    std::vector<uint32_t> refused;
    const int n = vshop::putParts(g_car, parts, &refused);
    if (n < 0) {  // this ViceHook can't change parts: nothing went on
        g_goal = g_goalOn = 0;
        return util::log("%s", "extras: full upgrade: this ViceHook has no way to change a car's parts");
    }
    util::log("extras: full upgrade %d (was %d): %d of %zu slots changed, %zu refused", g_goal, g_goalOn, n, parts.size(), refused.size());
    for (const uint32_t slot : refused) {
        if (g_goal != kStockGoal) g_plan[g_goal - 1].erase(slot);
        parts.erase(slot);
    }
    g_goalOn = g_goal;
    putAgain(std::move(parts));
}
}  // namespace

uint32_t goalStand() {
    for (const Part& p : kParts) if (g_goal && goalOf(&p) == g_goal) return p.stand;
    return 0;
}
void goalAsked(int goal, bool fit) {
    if (fit) g_goal = goal;
    else if (g_goal == goal) g_goal = 0;
    g_goalAt = util::now();
}
void shopChanges(bool otherPartOn) {
    const double now = util::now();
    if (now - g_setAt > 0.03) g_setOf = 0;
    g_setAt = now;
    if (otherPartOn && ++g_setOf == kWholeSet) g_put.clear();
}
void goalOpen() {
    static Vehicle s_car;
    g_goal = g_goalOn = 0;
    g_planned = 0;
    if (s_car == g_car) return;  // its parts of before are still known
    s_car = g_car;
    g_before.clear();
    for (Parts& p : g_plan) p.clear();
    find();
}
// The shop puts parts of before back a moment after it closed, tires with their grip among them, and what it asked for last (the bought
// one again after a look at another) had no tick any more: goalAgain() sees to both.
void goalClose() {
    g_put.clear();
    if (!g_goal || !game::exists(g_car) || (g_goal != kStockGoal && g_plan[g_goal - 1].empty())) return;
    putAgain(wholeFor(g_goal));
    g_goalOn = g_goal;
    if (g_goal != kStockGoal) keep();
}
void goalTick() {
    if (g_on) vperf::want();
    readFromCar();
    if (!g_goal) g_goalOn = 0;  // taken off: the shop puts back what was there
    if (g_on && g_goal && g_goal != g_goalOn) {
        if (util::now() - g_goalAt >= 0.05 && game::exists(g_car)) return putOn();  // (a moment after the shop's last change)
    }
    goalAgain();
}
}  // namespace modshopExtras
#endif
