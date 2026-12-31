// Kerosene - an "Extras" tab in Mod Shop Anywhere, with what no shop of the game sells: a full upgrade (all-round, road, off-road), the game's
// own bulletproof windows, tires and body armour, and its two drift steering parts. A full upgrade is many parts: "fit" puts them all on,
// so the shop's figures show it, and the shop itself puts back what was there when nothing is bought. Everything is the game's own again
// when the menu closes. modshop_extras.h lists the files.
#include "modshop_extras.h"
#include "npcclothes/kit_hook.h"

#include <iterator>

#ifdef _MSC_VER
namespace modshopExtras {
namespace {
constexpr uint64_t kIsBike = 0xDEDA33888CCE42E0ull;  // IS_THIS_MODEL_A_BIKE
constexpr kitHook::Text kNames[] = {{kExtras, "Extras", "Extras"}, {kFull, "Full Upgrade", "Maximale Aufr\xC3\xBCstung"}, {kAllround, "All-Round", "Allround"},
                                    {kRoad, "Road", "Stra\xC3\x9F" "e"}, {kOffroad, "Off-Road", "Offroad"}, {kSteering, "Steering Angle Kit", "Lenkwinkelkit"},
                                    {kSteer54, "More Steering (54\xC2\xB0)", "Mehr Lenkeinschlag (54\xC2\xB0)"},
                                    {kSteer75, "Drift Steering (75\xC2\xB0)", "Drift-Lenkung (75\xC2\xB0)"}, {kStock, "Stock", "Serienm\xC3\xA4\xC3\x9Fig"}};
double g_late = 0;  // the menu runs already, but our names aren't there yet (a reload with it open): tried again until then
bool motorcycle(const Vehicle& v) { return game::nativeOk(kIsBike) && vh::invoke<BOOL>(kIsBike, game::modelOf(v)) != 0; }
// The steering the car had, or none where that was one of ours.
void steerStock() {
    const auto was = vshop::stockParts(g_car, false);
    const auto at = was.find(kSteerSlot);
    std::vector<uint32_t> refused;
    vshop::putParts(g_car, {{kSteerSlot, at == was.end() || partOf(at->second) ? 0 : at->second}}, &refused);
    util::log("extras: steering as it was%s", refused.empty() ? "" : ": FAILED");
}
// The game's own "fit" had its turn: where the car's kit refused the part, ViceHook's add puts it on.
void fitPart(uint32_t item) {
    static const auto add = reinterpret_cast<BOOL (*)(Vehicle, uint32_t)>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("ViceHook.dll"), "addVehiclePart")));
    const Part* part = partOf(item);
    const int64_t in = part ? vshop::readSlot(g_car, part->slot) : 0;
    const bool there = part && (in == int64_t(item) || (g_on && in == int64_t(part->stand)));
    const BOOL ok = there ? TRUE : add ? add(g_car, item) : FALSE;
    util::log("extras: fit %08X: %s", item, there ? "by the game" : ok ? "by ViceHook" : "FAILED");
}
}  // namespace

void open(const Vehicle& car) {
    if (g_on) return;
    if (motorcycle(car)) return util::log("extras: not for a motorcycle");  // they have a menu of their own, and the stand-ins are their parts
    g_car = car;
    if (!wardrobe::uiTexts() || !kitHook::addMenuTexts(reinterpret_cast<uintptr_t>(getGameBase()), kNames, int(std::size(kNames)))) {
        if (g_late > 0) return;
        g_late = util::now() + 15.0;
        return util::log("extras: the names aren't there yet (the text lookup: %s)", kitHook::textState());
    }
    g_late = 0;
    goalOpen();
    if (answersOn()) {
        g_on = addTab();
        if (!g_on) answersOff();
    }
    util::log("extras: tab %d", g_on);
}
void close() {
    g_late = 0;
    if (!g_on) return;
    goalClose();
    g_on = false;
    takeTab();
    answersOff();
}
void tick() {
    if (g_late > util::now()) open(g_car);
    goalTick();
    for (const uint32_t item : takeFits()) {
        if (!game::exists(g_car)) return;
        if (item == kSteerStock) steerStock();
        else fitPart(item);
    }
}
}  // namespace modshopExtras
#else
namespace modshopExtras {
void open(const Vehicle&) {}
void close() {}
void tick() {}
}  // namespace modshopExtras
#endif
