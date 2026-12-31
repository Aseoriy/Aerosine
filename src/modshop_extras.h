// Kerosene - the "Extras" tab of Mod Shop Anywhere, what its files share:
//   modshop_extras.cpp        the tab from the menu's start to its end, and the parts it puts on itself
//   modshop_extras_tab.cpp    the tab in the game's shop catalog
//   modshop_extras_shop.cpp   what the game tells the shop about the car while the tab is there, "fit" and "take off"
//   modshop_upgrade.cpp       the full upgrades: which one is on, its parts on the car
//   modshop_upgrade_file.h    the bought ones in Kerosene\vehicle_upgrades.txt (no game in it: tests/modshop_upgrade_test.cpp)
// The rest of Kerosene uses what kerosene.h names.
#pragma once
#include "kerosene.h"

#include <vector>

#ifdef _MSC_VER
namespace modshopExtras {
constexpr uint32_t kGlassSlot = 0xBF7DCC43, kBodySlot = 0x76694229, kTyreSlot = 0xC496B855, kSteerSlot = 0x4C41A65E;
constexpr uint32_t kFullSlot = 0x4B581001;  // no slot of the game's: a full upgrade
constexpr uint32_t kOwnPages[] = {kGlassSlot, kBodySlot, kTyreSlot, kSteerSlot};  // the car's slots with a page in the tab: no full upgrade touches them
// names of our own (kit_hook.cpp); the other texts are the game's
constexpr uint32_t kExtras = 0x4B581002, kFull = 0x4B581003, kAllround = 0x4B581004, kRoad = 0x4B581005, kOffroad = 0x4B581006,
                   kSteering = 0x4B581007, kSteer54 = 0x4B581008, kSteer75 = 0x4B581009, kStock = 0x4B58100A;
constexpr uint32_t kGoalItem = 0x4B581010, kSteerStock = 0x4B581014;  // no parts of the game's either
// The part, its slot, and what stands for it in the shop: a motorcycle's part no car menu offers, with the article that one is sold as;
// then its name, a text of the game.
// The stand-ins are all of one motorcycle slot (parts of others move the camera, or the shop fits them as a whole kit): asked for the
// slot of one, the game says ours.
struct Part { uint32_t item, slot, stand, article, name; };
constexpr uint32_t kBulletproof = 0x199C3CE8;
constexpr Part kParts[] = {
    {0xB8F23806, kGlassSlot, 0x3F4A6782, 0x28E6762F, kBulletproof},
    {0x814A5969, kTyreSlot, 0x565BD799, 0x99D6475A, kBulletproof},
    {0xCDFB47AB, kBodySlot, 0x280C86E3, 0xD3B89CFC, 0xE74DDCC8},  // Level 1
    {0xDB37E224, kBodySlot, 0x68F8D5A2, 0xEC853E58, 0x9C661738},
    {0xF9951EE2, kBodySlot, 0x322E2292, 0x5F0E2A14, 0x2EF5DF59},
    {0x06F8B9A9, kBodySlot, 0x2A33F552, 0x3921509A, 0x5D50AF31},  // Maximum
    {kSteerStock, kSteerSlot, 0xF5E691E2, 0xF0A63ECF, kStock},  // the game offers no "None" for this slot nor for the next
    {0x831D42B5, kSteerSlot, 0xDE5B99E2, 0x35F087D7, kSteer54},
    {0xAE9699A7, kSteerSlot, 0xD9A9E891, 0xF5C88662, kSteer75},
    // no parts of the game's: the full upgrades, for vperf::Goal 0 to 2, and what was there before
    {kGoalItem + 3, kFullSlot, 0x201E2D5A, 0x6C73686F, kStock},
    {kGoalItem, kFullSlot, 0xF6D5C170, 0x9701A5BF, kAllround},
    {kGoalItem + 1, kFullSlot, 0x3014D8BC, 0xD8A305A3, kRoad},
    {kGoalItem + 2, kFullSlot, 0xDC9895F1, 0x13DE342D, kOffroad},
};

inline bool g_on = false;  // the menu runs with our tab
inline Vehicle g_car{};
inline bool ours(const uint64_t* a) { return a[0] == g_car.a && a[1] == g_car.b; }
inline const Part* partOf(uint32_t item) {  // ours, or the one that stands for it
    for (const Part& p : kParts) if (item && (p.item == item || p.stand == item)) return &p;
    return nullptr;
}
template <typename T> bool get(uintptr_t at, T& v) { return at && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), &v, sizeof v, nullptr); }
template <typename T> bool put(uintptr_t at, const T& v) { return at && WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), &v, sizeof v, nullptr); }
// ---- modshop_extras_tab.cpp
bool addTab();
void takeTab();
bool hasPage(uint32_t slot);  // the car menu has one for it
// ---- modshop_extras_shop.cpp
bool answersOn();   // all of them or none
void answersOff();
std::vector<uint32_t> takeFits();  // the parts the menu wanted on since the last call
// ---- modshop_upgrade.cpp. An upgrade is a number: 0 none, else vperf::Goal + 1, kStockGoal the car as it was
constexpr int kStockGoal = 4;
inline int goalOf(const Part* p) { return p && p->slot == kFullSlot ? int(p->item - kGoalItem) + 1 : 0; }
uint32_t goalStand();                   // what stands for the one that is on, 0: none
void goalAsked(int goal, bool fit);     // the shop puts it on or takes it off
void shopChanges(bool otherPartOn);     // the shop puts any part on or takes it off
void goalOpen();
void goalClose();
void goalTick();
}  // namespace modshopExtras
#endif
