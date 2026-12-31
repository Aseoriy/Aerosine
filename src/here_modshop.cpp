// Kerosene - Mod Shop Anywhere: the game's own mod shop menu on the vehicle you sit in, anywhere, with the parts of every shop, free of charge.
#include "here_modshop.h"
#include "script_heap.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <cstring>

namespace nativeWardrobe {
namespace {
// The mod shop. It asks for the parts of 10 slots a frame (5AA423; a car has some 400), then builds its pages with 350 points a frame (99F01D).
// That takes 5 s and more; 200 and 7000 took one, with frames of 100 to 330 ms. So ours follow the frames (here_loading.cpp).
CodeSet g_modShopLoad{"the mod shop's load limits", {{0x5AA693, 10, 20, true}, {0x99F183, 350, 700, false}, {0x99F199, 350, 700, false}}, 0};
constexpr loadPace::Limits kModShopPace{200, 7000, 28.0, 21.0};
// Mod Shop Anywhere: the game's own mod shop menu on the car you sit in, anywhere. Steps, as the shop's own script does them:
// make the controller (vccReady), let it run in the story's flow manager (vccEnlist), prepare and start it, say "go" (3BD79F: the
// shop does that once the car is parked), and after you leave say "done" (3BD839), which gives the camera and controls back.
enum class Vcc { Off, Made, Started, Open, Leaving };
Vcc g_vcc = Vcc::Off;
double g_vccSince = 0;
Vehicle g_vccCar{};
// The menu is the one of Vice Auto Customs (store, title, place from its data files, and the game's number for its trade).
constexpr uint32_t kVccStore = 0x53424D30, kVccTitle = 0x4AF2946E, kVccPlace = 0xA7A53F4C, kVccTrade = 10;
// Where the session stands, for the next copy of Kerosene: a reload with the menu open would leave the car held and the barber's place
// taken for good, and nobody to say "done" to the menu.
struct VccNote { uint32_t size, state; uint64_t ctl, slot, was, list; Vehicle car; int owed; };
int g_vccOwed = 0;  // how often the menu still has to be told "done"
VccNote* vccNote() {
    static VccNote* const n = static_cast<VccNote*>(util::keptMemory(L"modshophere", sizeof(VccNote)));
    return n;
}
void vccState(Vcc s, double now) {
    g_vcc = s;
    g_vccSince = now;
    if (VccNote* n = vccNote()) *n = {uint32_t(sizeof(VccNote)), uint32_t(s), g_vccCtl, g_vccPlace.slot, g_vccPlace.was, g_vccPlace.list, g_vccCar, g_vccOwed};
}
// What holds while the menu runs: its parts, all of them free (as in the other Here menus).
void shopOn() {
    if (allShops(true) && game::exists(g_vccCar)) modshopExtras::open(g_vccCar);
    herePrices::free(true);
}
void holdCar(bool on) {  // no rolling away meanwhile (a hill, a ledge)
    if (game::exists(g_vccCar)) ENTITY::FREEZE_ENTITY_POSITION(g_vccCar, on ? TRUE : FALSE);
}
void shopOff() {
    modshopExtras::close();
    allShops(false);
    herePrices::restore();
    holdCar(false);
}
void vccGiveBack() {
    vccDismiss();
    g_modShopLoad.off();
    shopOff();
    g_vccCar = Vehicle{};
    g_vccCtl = 0;
    g_vccOwed = 0;
}
// Before a reload (natives, no waiting): what holds only while this copy is there. The menu itself goes on, the next copy takes it over.
void vccUnload() {
    if (g_vcc != Vcc::Off) shopOff();
}
// The session of the copy before this one, once that one is gone. False: not yet.
bool vccTakeOver(ScriptContext script, double now) {
    const VccNote* n = vccNote();
    if (!n || n->size != sizeof(VccNote) || n->state < uint32_t(Vcc::Started) || n->state > uint32_t(Vcc::Leaving)) return true;
    if (!script.shared || !npcClothes::alone()) return false;
    const VccNote was = *n;
    if (!was.slot || read<uintptr_t>(was.slot) != was.ctl) { vccState(Vcc::Off, now); return true; }  // another story session by now
    g_vccCtl = was.ctl;
    g_vccPlace.slot = was.slot;
    g_vccPlace.was = was.was;
    g_vccPlace.list = was.list;
    g_vccCar = was.car;
    g_vccOwed = was.owed;
    holdCar(true);
    shopOn();
    if (Vcc(was.state) == Vcc::Started) {  // it was still loading
        paceStart(g_modShopLoad, "Mod Shop Anywhere", kModShopPace, true);
        g_modShopLoad.on(script.shared);
    }
    vccState(Vcc(was.state), now);
    util::log("Mod Shop Anywhere: goes on after the reload (state %u)", was.state);
    return true;
}
Vehicle g_vccAsked{};  // the one the row was pressed in
// You aren't at its wheel any more, or the game needs you elsewhere.
bool carLost(const Vehicle& v) {
    const Ped me = game::me();
    return !game::exists(v) || !game::exists(me) || ENTITY::IS_ENTITY_DEAD(me) || VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) != me ||
           STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || weatherfix::missionOn();
}
bool vccCall(uint32_t at, uint64_t* r) {
    return g_vccCtl && callShared(at, {g_vccCtl}, r ? 1 : 0, r);
}
bool vccStart(uintptr_t image, ScriptContext script, uintptr_t ctl) {
    const Vehicle v = game::vehicle();
    // looked at again: up to 5 s have gone by since the row was pressed
    if (!(v == g_vccAsked) || carLost(v) || ENTITY::GET_ENTITY_SPEED(v) > 1.f) return util::log("Mod Shop Anywhere: the vehicle moved, or it's another one now"), false;
    if (!vccEnlist(image, script, ctl)) return false;
    g_vccCtl = ctl;
    g_vccCar = v;
    paceStart(g_modShopLoad, "Mod Shop Anywhere", kModShopPace, true);
    g_modShopLoad.on(script.shared);
    shopOn();
    uint64_t r = 0;
    if (!vccCall(0x3BD6B2, &r)) return false;
    uint32_t c[28] = {};
    auto f = [&](int at, float x) { memcpy(&c[at], &x, 4); };
    const Vector3 p = game::coords(v);
    const Ped me = game::me();
    const uint64_t va = v.a, vb = v.b, ma = me.a, mb = me.b;
    memcpy(c, &ctl, 8);
    c[2] = kVccTrade; c[3] = kVccStore; f(4, 1.f);
    memcpy(&c[5], &va, 8); memcpy(&c[7], &vb, 8);  // the car (+0xF4)
    c[10] = kVccTitle;            // +0x108
    f(12, p.x); f(13, p.y); f(14, p.z); f(16, game::heading(v)); c[17] = kVccPlace;  // where it stands
    memcpy(&c[18], &ma, 8); memcpy(&c[20], &mb, 8);  // you (+0x130)
    c[24] = 1;
    uint64_t args[14];
    memcpy(args, c, sizeof args);
    args[13] = 0;
    FunctionRef start{0x943085, 0, script.shared};
    if (!callOnStoryScript(script, &start, 14, args, 1, &r)) return false;
    holdCar(true);
    return true;
}
}  // namespace
bool modShopOpen() { return g_vcc != Vcc::Off; }
bool modShopShown() { return g_vcc == Vcc::Open; }
void modShopHere() {
    jobs::post("Mod Shop Anywhere", [] {
        const auto image = reinterpret_cast<uintptr_t>(getGameBase());
        const auto script = currentStoryScript();
        const double now = util::now();
        const VccNote* n = vccNote();  // also one a reload left open, not taken over yet
        if (g_vcc == Vcc::Made || g_vcc == Vcc::Started) return util::notify("Still opening the mod shop, one moment");
        if (g_vcc != Vcc::Off || menuOpen() || (n && n->size == sizeof(VccNote) && n->state >= uint32_t(Vcc::Started))) return util::notify("A menu is already open");
        if (vmUncertain) return util::notify("Mod Shop Anywhere is off after an error: restart the game");
        if (!script.shared) return util::notify("Not possible right now");
        if (!game::exists(game::vehicle())) return util::notify("Get in a vehicle first");
        if (vpresets::unmoddable(game::vehicle())) return util::notify("This vehicle can't be modded");
        if (VEHICLE::GET_PED_IN_VEHICLE_SEAT(game::vehicle(), -1) != game::me()) return util::notify("Get in the driver's seat first");
        if (ENTITY::GET_ENTITY_SPEED(game::vehicle()) > 1.f) return util::notify("Stop the vehicle first");
        if (weatherfix::missionNow() == 1) return util::notify("Mod Shop Anywhere: not in a mission or activity");
        if (!npcClothes::alone()) return util::notify("One moment, Aerosine was just reloaded. Try again in a few seconds");
        if (!vccReady(image, script)) return util::notify("Mod Shop Anywhere doesn't work here");
        util::notify("Opening the mod shop...");
        g_vccAsked = game::vehicle();
        vccState(Vcc::Made, now);
    });
}
void modShopTick(double now) {
    static const bool s_unload = util::onPluginUnload(&vccUnload);
    (void)s_unload;
    static bool s_taken = false;
    if (!s_taken && !(s_taken = vccTakeOver(currentStoryScript(), now))) return;
    modshopExtras::tick();
    if (g_vcc == Vcc::Off || g_vccBusy) return;
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    const auto script = currentStoryScript();
    const double t = now - g_vccSince;
    if (!script.shared || vmUncertain) {
        if (vmUncertain) util::notify("Mod Shop Anywhere is off after an error: restart the game");
        vccGiveBack();
        return vccState(Vcc::Off, now);
    }
    static double s_lost = 0;  // for a moment only it can be a glitch
    if (!(g_vcc == Vcc::Started || g_vcc == Vcc::Open) || !carLost(g_vccCar)) s_lost = 0;
    else if (s_lost == 0) s_lost = now;
    else if (now - s_lost > 0.5) {
        s_lost = 0;
        util::log("%s", "Mod Shop Anywhere: you aren't at the wheel any more, or a mission started: closed");
        vccValuesAnew();
        g_vccOwed = 2;
        return vccState(Vcc::Leaving, now);
    }
    // false: the queue is full, so the step stays as it is and comes again next frame (a job runs in the worker's turn, never in here)
    auto post = [](void (*job)()) { return jobs::post("Mod Shop Anywhere", [job] { job(); g_vccBusy = false; }) && (g_vccBusy = true); };
    const auto menu = g_vccCtl ? read<uintptr_t>(g_vccCtl + 0x148) : 0;
    const uint32_t flags = menu ? read<uint32_t>(menu + 0x60) : 0;
    switch (g_vcc) {
    case Vcc::Made: {  // the collector takes it to the old heap within a frame or so; its address stays from then on
        bool old = false;
        const auto ctl = vccInList(image, script, &old);
        if ((!ctl || !old) && t < 5) return;
        post([] {
            const auto img = reinterpret_cast<uintptr_t>(getGameBase());
            const auto s = currentStoryScript();
            bool o = false;
            const auto c = vccInList(img, s, &o);
            if (!c || !o) util::log("Mod Shop Anywhere: the controller isn't ready (it's at %llX, the short-term heap starts at %llX; 0: not found)", (unsigned long long)c, (unsigned long long)read<uintptr_t>(img + scriptheap::kYoungAt));
            const bool ok = c && o && vccStart(img, s, c);
            util::log("Mod Shop Anywhere: start %s", ok ? "run" : "FAILED");
            if (!ok) { vccGiveBack(); util::notify("Mod Shop Anywhere doesn't work here"); }
            vccState(ok ? Vcc::Started : Vcc::Off, util::now());
        });
        return;
    }
    case Vcc::Started:
        if (menu && (flags & 4) != 0 && read<uint32_t>(g_vccCtl + 0x170) == 0) {  // loading: "go"
            post([] { util::log("Mod Shop Anywhere: go %d", vccCall(0x3BD79F, nullptr)); });
            return;
        }
        if ((flags & 0x10) != 0) { util::log("Mod Shop Anywhere: open after %.2f s", t); return vccState(Vcc::Open, now); }
        if (t < 17) return;  // (the game itself gives up after 15 s: 3BD7D5)
        util::log("Mod Shop Anywhere: not open in time (menu %llX flags %X): stopped", (unsigned long long)menu, flags);
        util::notify("Mod Shop Anywhere doesn't work here");
        g_vccOwed = 2;
        return vccState(Vcc::Leaving, now);
    case Vcc::Open:  // leaving in the menu clears +0x158 and waits for the shop to say "done"
        if (menu && read<uint32_t>(g_vccCtl + 0x158) != 0) return vccValues(now);
        vccValuesAnew();
        g_vccOwed = 1;
        return vccState(Vcc::Leaving, now);
    case Vcc::Leaving:
        if (g_vccOwed > 0) {  // noted only once it was said: a reload in between says it again
            post([] {
                static int s_failed = 0;  // a call that didn't go through is made again, a few times
                const bool said = vccCall(0x3BD839, nullptr);
                util::log("Mod Shop Anywhere: done %d", said);
                if (!said && ++s_failed < 5) return;
                s_failed = 0;
                --g_vccOwed;
                if (VccNote* n = vccNote()) n->owed = g_vccOwed;
            });
            return;
        }
        if ((menu || read<uint32_t>(g_vccCtl + 0x20) != 0) && t < 10) return;
        util::log("Mod Shop Anywhere: over %.2f s after leaving (state %X)", t, read<uint32_t>(g_vccCtl + 0x20));
        vccGiveBack();
        return vccState(Vcc::Off, now);
    default: return;
    }
}
}  // namespace nativeWardrobe
#endif
