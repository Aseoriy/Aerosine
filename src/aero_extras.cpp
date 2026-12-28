// Aerosine - small rows ported from Saltline (crates/aseoriy-trainer: game.rs, game/n.rs, pages.rs). The native ids and
// argument shapes are Saltline's, checked in game on build 1.0.2.1; its docs/FEATURES.md says which rows are confirmed.
//
//   World     Blackout (EXP; Saltline: beta)   SET_ARTIFICIAL_LIGHTS_STATE(true): the city's lights out. Held every 2 s
//                                              while on (a story script may turn them back on), false once when off.
//             Missed Story Content (EXP rows)     Aerosine's own, not Saltline's: see Missed story content below.
//   Vehicle   Seat Belt (Saltline: works)      SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE(you, 1) in any vehicle, so a crash
//                                              doesn't throw you through the windscreen. Kerosene's No Vehicle Ejection
//                                              (Player > Health & Abilities) does the same on bikes only, and gives the
//                                              default back when you get off; this one holds it everywhere.
//             Never Dirty (Saltline: works)    SET_VEHICLE_DIRT_LEVEL(your vehicle, 0) every 2 s.
//   Player    Kill Player (Saltline: works)    SET_ENTITY_HEALTH(you, 0). Press twice; refused while God Mode is on.
//   Teleport  To Objective (Saltline: works)   The far end of the GPS line the game draws to the mission's marker (GPS
//                                              slots 1, 2, 3, then 0 unless it ends at your own waypoint), landed on the
//                                              ground by Kerosene's teleport. Saltline's fallback (the newest script
//                                              blip, from a blip-creation hook in its mods DLL) isn't ported: no GPS
//                                              line, no objective.
//             Forward 5 m (Saltline: works)    Five metres the way you (or the vehicle you drive) face, through walls.
//             Copy My Position (works)         "x, y, z" of you (or your vehicle) on the clipboard.
//
// Not ported, Kerosene has them: Freeze Time (World > Time & Weather > Freeze Clock, PAUSE_CLOCK) and Freeze Weather
// (Time & Weather > Keep This Weather, which freezes the weather type and puts it back if a script changes it).
#include "kerosene.h"
#include "aero_extras.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace aeroextras {
namespace {

// ---- natives (1.0.2.1 ids, as Saltline's game/n.rs has them) ---------------------------------------------------
constexpr uint64_t kArtificialLights = 0x48AD9944E854D3CDull;  // (bool) true: the city's lights out
constexpr uint64_t kKnockedOffVehicle = 0xE4B883B7859ACA96ull;  // (ped, int) 1 never knocked off, 0 the game's default
constexpr uint64_t kDirtLevel = 0x116EA2F58A73CB9Full;          // (vehicle, float)
constexpr uint64_t kSetHealth = 0x742054EA53D89812ull;          // (entity, health, instigator, bool, bool)
constexpr uint64_t kForwardVector = 0xA44F6468DBED263Full;      // (entity) -> vector
constexpr uint64_t kWaypointActive = 0x3954A11BDFD4E440ull;     // () -> bool
constexpr uint64_t kWaypointCoords = 0x3C0878C4D64CF2F8ull;     // () -> vector
constexpr uint64_t kGpsRoutePoints = 0x5A9D873E78161EBAull;     // (slot) -> points of the route in GPS slot 0-3
constexpr uint64_t kGpsRoutePoint = 0xD60E129B40A3CD50ull;      // (slot, *index (8 bytes), *vector (16, aligned)) -> bool
constexpr uint64_t kGpsBlipRouteLength = 0x0A37557A444BA3C3ull; // () -> metres of the route to a blip (slot 1); logged

constexpr int kKnockOffDefault = 0, kKnockOffNever = 1;

bool g_blackout = false, g_seatBelt = false, g_neverDirty = false;
bool g_blackoutSet = false;  // the lights were put out by us (so off sets them back once)
Ped g_beltPed;               // the ped Seat Belt holds (another one after a swap gets the default back)
double g_nextBlackout = 0, g_nextBelt = 0, g_nextDirt = 0, g_killArmed = 0;

bool has(uint64_t id) { return game::nativeOk(id); }

float flat(Vector3 a, Vector3 b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

void setLights(bool out) {
    if (!has(kArtificialLights)) return;
    vh::invoke<void>(kArtificialLights, BOOL(out ? TRUE : FALSE));
}

void belt(const Ped& p, bool on) {
    if (!p.valid() || !game::exists(p) || !has(kKnockedOffVehicle)) return;
    vh::invoke<void>(kKnockedOffVehicle, p, on ? kKnockOffNever : kKnockOffDefault);
}

// ---- Copy My Position --------------------------------------------------------------------------------------------
bool toClipboard(const std::string& text) {
    if (text.empty() || !OpenClipboard(nullptr)) return false;
    bool ok = false;
    EmptyClipboard();
    const std::wstring w = util::toWide(text);
    if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t))) {
        if (void* p = GlobalLock(g)) {
            std::memcpy(p, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(g);
            ok = SetClipboardData(CF_UNICODETEXT, g) != nullptr;
            if (!ok) GlobalFree(g);
        } else {
            GlobalFree(g);
        }
    }
    CloseClipboard();
    return ok;
}

void copyPosition() {
    const Entity e = game::mover();
    if (!game::exists(e)) return util::notify("No player");
    const Vector3 c = game::coords(e);
    const std::string text = util::fmt("%.2f, %.2f, %.2f", c.x, c.y, c.z);
    if (!toClipboard(text)) return util::notify("Could not use the clipboard");
    util::log("extras: position %s copied", text.c_str());
    util::notify("Copied: %s", text.c_str());
}

// ---- Forward 5 m -------------------------------------------------------------------------------------------------
void forward5() {
    const Entity e = game::mover();
    if (!game::exists(e)) return util::notify("No player");
    if (teleport::busy()) return util::notify("A teleport is still landing");
    const Vector3 c = game::coords(e);
    const Vector3 f = vh::invoke<Vector3>(kForwardVector, e);
    if (!std::isfinite(f.x) || !std::isfinite(f.y)) return util::notify("Can't tell which way you face");
    const Vector3 to = game::vec(c.x + f.x * 5.f, c.y + f.y * 5.f, c.z);
    bookmarks::rememberSpot();  // Undo Last Teleport comes back here
    game::teleport(e, to);
    util::log("extras: forward 5 m: (%.1f, %.1f, %.1f) -> (%.1f, %.1f, %.1f)", c.x, c.y, c.z, to.x, to.y, to.z);
}

// ---- To Objective ------------------------------------------------------------------------------------------------
// The title keeps four GPS route slots. Slot 1 is the route to a blip that has one (the line a mission draws to its
// marker); 2 and 3 are routes scripts make; 0 is looked at last and left out when it ends at your own waypoint (that's
// Teleport to Waypoint's). A route's points run from one end to the other: the end away from you is where it goes,
// the road nearest the marker. A route ending within 10 m is left out.
bool routePoint(int slot, int index, Vector3* out) {
    uint64_t i = uint64_t(uint32_t(index));
    alignas(16) Vector3 at{};
    const bool ok = vh::invoke<bool>(kGpsRoutePoint, slot, reinterpret_cast<uint64_t>(&i), reinterpret_cast<uint64_t>(&at));
    if (!ok || !std::isfinite(at.x) || !std::isfinite(at.y) || !std::isfinite(at.z)) return false;
    *out = at;
    return true;
}

bool objective(Vector3 me, Vector3* out, std::string* why) {
    if (!has(kGpsRoutePoints) || !has(kGpsRoutePoint)) {
        *why = "This game build doesn't have the GPS natives it needs";
        return false;
    }
    bool waypoint = has(kWaypointActive) && vh::invoke<bool>(kWaypointActive);
    const Vector3 wp = waypoint && has(kWaypointCoords) ? vh::invoke<Vector3>(kWaypointCoords) : Vector3{};
    std::string seen;
    bool found = false;
    for (int slot : {1, 2, 3, 0}) {
        const int count = vh::invoke<int>(kGpsRoutePoints, slot);
        if (count <= 0) continue;
        Vector3 first{}, last{};
        if (!routePoint(slot, 0, &first) || !routePoint(slot, count - 1, &last)) {
            seen += util::fmt("%sslot %d: %d points, not read", seen.empty() ? "" : "; ", slot, count);
            continue;
        }
        const Vector3 tip = flat(first, me) > flat(last, me) ? first : last;
        const bool toWaypoint = waypoint && flat(wp, tip) < 50.f;
        seen += util::fmt("%sslot %d: %d points, end (%.1f, %.1f, %.1f) %.0f m away%s", seen.empty() ? "" : "; ", slot, count,
                          tip.x, tip.y, tip.z, flat(tip, me), toWaypoint ? " (the waypoint's)" : "");
        if (!found && flat(tip, me) > 10.f && !(slot == 0 && toWaypoint)) {
            *out = tip;
            found = true;
        }
    }
    const int length = has(kGpsBlipRouteLength) ? vh::invoke<int>(kGpsBlipRouteLength) : -1;
    util::log("extras: to objective: GPS routes: %s; the blip route %d m", seen.empty() ? "none" : seen.c_str(), length);
    if (!found) *why = "No GPS route to a marker on the map";
    return found;
}

void toObjective() {
    const Entity e = game::mover();
    if (!game::exists(e)) return util::notify("No player");
    Vector3 at{};
    std::string why;
    if (!objective(game::coords(e), &at, &why)) return util::notify("%s", i18n::tr(why).c_str());
    teleport::Request r;
    r.to = at;  // a road point: its height is a good hint for the ground search
    r.mode = teleport::Mode::Ground;
    r.label = i18n::tr("the objective");
    teleport::go(r);
}

// ---- Kill Player -------------------------------------------------------------------------------------------------
void killPlayer() {
    const double t = util::now();
    if (t > g_killArmed) {
        g_killArmed = t + 3.0;
        return util::notify("Press Kill Player again within 3 s to confirm");
    }
    g_killArmed = 0;
    if (player::state().god) return util::notify("God Mode is on: turn it off first");
    const Ped me = game::me();
    if (!game::exists(me)) return util::notify("No player");
    vh::invoke<void>(kSetHealth, me, 0, Entity{}, BOOL(FALSE), BOOL(FALSE));
    util::log("extras: kill player: health set to 0");
}

// ---- Missed story content ----------------------------------------------------------------------------------------
// Both hunts start when you open the comments of a Snapmatic post. In the story flow (pack/story000 .. flow_core.zmt,
// flow_routes.zmt; build 1.0.2.1) each post is one node (type 35A6102BAC061A71) waiting for the result "continue". It has
// no end date and nothing cancels it, so it goes on waiting after the post is gone from the feed, and giving it that result
// starts the hunt as the comments do. ("completed", 362E5B2F, ends the node without starting anything: the hunt is then
// lost in that save.)
//   1010's murals: 57695A0B -> the five murals and the hunt. Found by comparing the active nodes before and after the
//     comments, then done on a 58% save (2026-12-21): the map listed the hunt at 0 / 5.
//   Peewees' billboards: 93487AC0 (@Peewees: "WAiNK our promotional billboards to enter!") -> DE262D47, the objective
//     "billboardspuzzle", which nothing else starts. Read in the flow files only (2026-12-27), not tried in game yet. Of
//     the 11 posts of this kind these are the two that start something you can't get another way.
struct Hunt {
    const char* name;
    const char* desc;
    const char* log;
    uint32_t wait;
    uint32_t nodes[6];  // any of them active: it's on
    const char* post;   // wait's result joaat("continue")
    const char* started;
};
constexpr Hunt kHunts[] = {
    {"Start 1010's Mural Hunt", "Find 1010's Murals, when you missed @1010's Snapmatic post in chapter 3. In free roam. Save first; press twice.",
     "1010's murals", 0x57695A0Bu, {0xF5025FF2u, 0x08845A64u, 0xB48D94E4u, 0x4CFD555Bu, 0x908F9392u, 0x90C310E2u},
     "post 0x57695A0B 0x304D4EDD", "The hunt has started: Map > Exploration > Find 1010's Murals"},
    {"Start Peewees' Billboard Hunt", "Find Peewees Billboards, when you missed @Peewees' Snapmatic post. Look for the post on their "
     "profile first: its comments start it too. In free roam. Save first; press twice.",
     "Peewees' billboards", 0x93487AC0u, {0xDE262D47u}, "post 0x93487AC0 0x304D4EDD",
     "The hunt has started: look for Find Peewees Billboards on the map and a text on your phone"},
};
constexpr int kHuntCount = int(sizeof kHunts / sizeof *kHunts);

enum class Step { Idle, Start, Check };
Step g_step = Step::Idle;
int g_hunt = 0, g_huntPage = -1;
double g_huntArmed = 0, g_huntNext = 0, g_huntUntil = 0;
enum class At { Unknown, NotNow, Waiting, On };
At g_at[kHuntCount] = {};

template <class F>
F hook(const char* name) {
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    return vh ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(vh, name))) : nullptr;
}

bool activeNodes(std::vector<uint32_t>* out) {
    static const auto get = hook<decltype(&::getFlowActiveNodes)>("getFlowActiveNodes");
    if (!get) return false;
    out->assign(8192, 0u);
    const int n = get(out->data(), int(out->size()));
    if (n <= 0 || n > int(out->size())) return false;
    out->resize(size_t(n));
    return true;
}

At huntAt(const Hunt& h, const std::vector<uint32_t>& nodes) {
    auto on = [&nodes](uint32_t id) { return id && std::find(nodes.begin(), nodes.end(), id) != nodes.end(); };
    for (uint32_t id : h.nodes)
        if (on(id)) return At::On;
    return on(h.wait) ? At::Waiting : At::NotNow;
}

void huntPressed(int which) {
    if (g_step != Step::Idle) return;
    const double t = util::now();
    if (t > g_huntArmed || which != g_hunt) {
        g_hunt = which;
        g_huntArmed = t + 6.0;
        return util::notify("Make a manual save first, then press again within 6 s to start the hunt");
    }
    g_huntArmed = 0;
    if (!hook<decltype(&::flowRun)>("flowRun") || !hook<decltype(&::getFlowState)>("getFlowState"))
        return util::notify("This needs a newer ViceHook");
    g_step = Step::Start;
    g_huntNext = t;
    g_huntUntil = t + 5.0;
}

void huntDone(const char* text) {
    g_step = Step::Idle;
    util::log("extras: %s: %s", kHunts[g_hunt].log, text);
    util::notify("%s", i18n::tr(text).c_str());
    if (ui::isOpen() && ui::currentMenu() == g_huntPage) ui::refresh();
}

void huntTick(double now) {
    if (g_step == Step::Idle || now < g_huntNext) return;
    const Hunt& h = kHunts[g_hunt];
    g_huntNext = now + 0.25;  // each look searches the script heaps for the flow: not every frame
    const bool late = now > g_huntUntil;
    std::vector<uint32_t> nodes;
    if (g_step == Step::Check) {
        if (activeNodes(&nodes) && huntAt(h, nodes) == At::On) return huntDone(h.started);
        if (late) huntDone("The hunt didn't start: load the save you made before");
        return;
    }
    // The flow can't be read on some frames (ViceHook says so): look again until the time is up.
    VhFlow flow{};
    if (!hook<decltype(&::getFlowState)>("getFlowState")(&flow) || !activeNodes(&nodes)) {
        if (late) huntDone("The story can't be read right now: try again in free roam");
        return;
    }
    if (!flow.running || !flow.ticking || flow.busy) return huntDone("Not during a mission: try again in free roam");
    const At at = huntAt(h, nodes);
    if (at == At::On) return huntDone("The hunt is already on");
    if (at != At::Waiting) return huntDone("This save isn't waiting for the hunt: it's too early in the story, or the hunt is done");
    char out[1024] = {};
    const int ok = hook<decltype(&::flowRun)>("flowRun")(h.post, out, int(sizeof(out)));
    out[sizeof(out) - 1] = 0;
    util::log("extras: %s: flow %s -> %d: %s", h.log, h.post, ok, out);
    if (ok != 1) return huntDone("The game didn't take it: nothing was started");
    g_step = Step::Check;
    g_huntUntil = now + 8.0;
}

int buildHunts() {
    g_huntPage = ui::create("Missed Story Content");
    ui::get(g_huntPage).rebuild = [](ui::Menu& m) {
        std::vector<uint32_t> nodes;
        const bool read = activeNodes(&nodes);  // once as the page opens
        for (int i = 0; i < kHuntCount; ++i) {
            g_at[i] = read ? huntAt(kHunts[i], nodes) : At::Unknown;
            m.action(kHunts[i].name, kHunts[i].desc, [i] { huntPressed(i); })
                .exp()
                .val([i] {
                    const At at = g_at[i];
                    return at == At::Unknown ? std::string() : i18n::tr(at == At::On ? "started" : at == At::Waiting ? "waiting for you" : "not now");
                });
        }
    };
    return g_huntPage;
}

}  // namespace

void addWorldRows(int worldMenu) {
    ui::get(worldMenu)
        .toggle("Blackout", &g_blackout, "The city's lights go out. Off turns them back on.", [] {
            g_nextBlackout = 0;  // the tick sets it at once
            util::log("extras: blackout %s", g_blackout ? "on" : "off");
        })
        .exp();
    if (!has(kArtificialLights)) ui::get(worldMenu).na();
    ui::get(worldMenu)
        .link("Missed Story Content", buildHunts(), "Start side content you can miss for good: the hunts that only start "
              "from a Snapmatic post.");
}

void addVehicleRows(int vehicleMenu) {
    ui::get(vehicleMenu)
        .toggle("Seat Belt", &g_seatBelt, "You're never thrown out of a vehicle, through the windscreen or off a bike.", [] {
            g_nextBelt = 0;
            util::log("extras: seat belt %s", g_seatBelt ? "on" : "off");
        })
        .toggle("Never Dirty", &g_neverDirty, "The vehicle you're in stays clean.", [] { g_nextDirt = 0; });
}

void addPlayerRows(int playerMenu) {
    ui::get(playerMenu).action("Kill Player", "Ends your character's life (wasted). Press twice. Turn God Mode off first.",
                               [] { killPlayer(); });
}

void addTeleportRows(int teleportMenu) {
    ui::get(teleportMenu)
        .action("Teleport to Objective", "Takes you to the mission's marker: the end of the GPS line the game draws to it.",
                [] { toObjective(); })
        .action("Forward 5 m", "A short step ahead the way you face, through walls (your vehicle too while you drive).",
                [] { forward5(); })
        .action("Copy My Position", "Puts your x, y, z on the clipboard (your vehicle's while you drive).",
                [] { copyPosition(); });
}

void tick(double now) {
    huntTick(now);

    // Blackout: held every 2 s while on, given back once.
    if (g_blackout) {
        if (now >= g_nextBlackout) {
            g_nextBlackout = now + 2.0;
            setLights(true);
            g_blackoutSet = true;
        }
    } else if (g_blackoutSet) {
        setLights(false);
        g_blackoutSet = false;
    }

    const Ped me = game::me();
    // Seat Belt: on the ped you control, every half second (getting in a vehicle or a mission may set it back);
    // a ped you left (a swap, a model change) and switching it off get the game's default once.
    if (g_seatBelt) {
        if (me != g_beltPed) {
            belt(g_beltPed, false);
            g_beltPed = me;
            g_nextBelt = 0;
        }
        if (now >= g_nextBelt) {
            g_nextBelt = now + 0.5;
            belt(me, true);
        }
    } else if (g_beltPed.valid()) {
        belt(g_beltPed, false);
        g_beltPed = Ped{};
    }

    // Never Dirty: every 2 s on the vehicle you're in.
    if (g_neverDirty && now >= g_nextDirt) {
        g_nextDirt = now + 2.0;
        const Vehicle v = game::vehicle();
        if (v.valid() && game::exists(v) && has(kDirtLevel)) vh::invoke<void>(kDirtLevel, v, 0.f);
    }
}

void reset() {
    g_blackout = g_seatBelt = g_neverDirty = false;
    g_killArmed = 0;
    g_step = Step::Idle;
    g_huntArmed = 0;
    if (g_blackoutSet) { setLights(false); g_blackoutSet = false; }
    if (g_beltPed.valid()) { belt(g_beltPed, false); g_beltPed = Ped{}; }
}

}  // namespace aeroextras
