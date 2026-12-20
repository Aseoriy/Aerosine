// Kerosene - Teleport landing: every teleport that crosses the map (Locations, Teleport to Waypoint, bookmarks, Go to
// Coordinates, Undo Last Teleport) lands here, so you arrive on the ground, quickly, and never under it.
//
// Why (0.9.2, "nature areas put me underground"): the old way held you 800 m up and asked for the ground every 50 ms.
// The game streams collision around where *you* are, and from 800 m up the ground's collision is out of range: cities
// came in after 3-5 s of hovering (or not at all), and the countryside never did, so after 5 s you were dropped at
// z 5, under every hill, and fell through the map. Now:
//
//  1. You (or the vehicle you're in) are frozen and held low over the spot: 40 m first (most of Leonida is lower),
//     then higher and lower in turn (140, 8, 280, 450, 650, 850 m) until the ground's collision has streamed in under
//     you. Each frame the collision is requested around you and the ground is probed from 1,000 m down (the highest
//     solid surface: a roof counts, as before).
//  2. Once found, you're held just above it until the answer stays the same (more detail can still stream in, a
//     hill's top) and the game says the collision around you has loaded, then let go with no speed.
//  3. A roof (Locations places only, 0.14.0, from MaximiliumM's pull request #84: a waypoint or coordinates on a roof
//     still mean the roof): the probe answers the highest surface, so a place's map pin on a building gave its roof.
//     On foot, the game's ped navigation is asked for a safe spot on the ground there (GET_SAFE_COORD_FOR_PED, not in
//     an interior, not in water); one within 40 m and at least 3 m lower is the street beside the building, and you're
//     put there. A walkable roof (a rooftop bar, a pool deck) answers a spot on the roof: asked again from under it,
//     8 m deeper each time. Not for Nature & Landmarks places (from inside a hill the answer is its slope). In a
//     vehicle, the nearest road node instead (a ped's safe spot is a pavement against the wall). No answer: the roof.
//     Changes from #84: the first ask is repeated for up to 1.5 s while you're held over the roof, as the navigation
//     data streams in after the collision (asked once at once, a long teleport found none and kept the roof); a
//     vehicle goes to the road, not the pavement; a hotel's door spot puts a vehicle on the road by it, facing the door.
//  4. Water: where the game reports water above the ground found (a river, a canal, a bay), you're put on its
//     surface. Ground below sea level with no water reported (the sea bed) counts as the sea.
//  5. If the ground never comes (off the map), you're put back where you started, never left in the air or dropped.
//  6. For 2.5 s after landing you're watched: if you sink through the ground anyway (collision still loading), you're
//     put back on top and held again, twice at most, then taken back to where you started.
//
// Exact spots (a bookmark, a fixed location, coordinates with a height, Undo) go straight to their spot, held there
// until its collision has loaded, and get the same watch.
//
// Translations (0.10.0): the landing notifications in the selected language, by xuanwoa (github.com/xuanwoa, pull
// request #15).
#include "kerosene.h"

namespace teleport {
namespace {
// Where you're held while the collision streams in, and for how long at most. The game streams collision around
// the player, so the hold height has to be near the ground's own height range; a hill's collision reaches from its
// foot to its top, so any height in that range works.
struct Step { float h; int ms; };
constexpr Step kSteps[] = {{40.f, 1400}, {140.f, 700}, {8.f, 700}, {280.f, 600}, {450.f, 600}, {650.f, 600}, {850.f, 600}};
constexpr int kGroundBudgetMs = 10000;  // two laps of kSteps, roughly
constexpr int kSettleMinMs = 200;       // the ground answer has to stay the same this long
constexpr int kSettleMaxMs = 1500;      // ... and the game's "collision loaded" is waited for at most this long
constexpr int kExactMinMs = 250;
constexpr int kExactMaxMs = 3000;
constexpr double kWatchSecs = 2.5;

bool g_busy = false;
uint32_t g_gen = 0;  // one per landing: a rescue queued for an older one does nothing

struct Watch {
    bool on = false;
    Entity e;
    Vector3 at;           // where it was put
    float floor = 0.f;    // below this it has fallen through
    Vector3 home;         // where the teleport started (the last resort)
    float homeHeading = 0.f;
    std::string label;
    double until = 0;
    int rescues = 0;
};
Watch g_watch;

bool usable(const Entity& e) { return game::exists(e) && !ENTITY::IS_ENTITY_DEAD(e); }

// The mover's own freeze is ours while we hold it; afterwards it goes back to what the menu wants (Freeze Player)
// and noclip keeps its own (it freezes and places the entity every frame).
void hold(const Entity& e) {
    if (!noclip::active()) ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
}
void release(const Entity& e) {
    if (!game::exists(e) || noclip::active()) return;
    const bool keepFrozen = game::isPed(e) && e == game::me() && player::state().freeze;
    ENTITY::FREEZE_ENTITY_POSITION(e, keepFrozen ? TRUE : FALSE);
    ENTITY::SET_ENTITY_VELOCITY(e, game::vec(0.f, 0.f, 0.f));
}

// How high above the surface the entity's origin goes: a ped's root is about 1 m above its feet; a vehicle's origin is
// its model's own height above its wheels' base (vehicles.cpp reads it from the model, 1 m when the game won't say).
float lift(const Entity& e) {
    if (game::isPed(e)) return 1.0f;
    return vehicles::baseHeight(e) + 0.3f;
}

// The water surface at x, y above `ground`, if the game reports one there. The reference height is tried just above
// the ground and higher up (the native's height parameter decides which water body it looks at).
bool waterAt(float x, float y, float ground, float* out) {
    static const bool have = game::nativeOk(0x5D9D3FC0230C96F5ull);
    if (!have) return false;
    const float refs[] = {ground + 3.f, std::max(ground, 0.f) + 40.f};
    for (float ref : refs) {
        alignas(16) float h[4] = {};
        if (!WATER::GET_WATER_HEIGHT_NO_WAVES(game::vec(x, y, ref), reinterpret_cast<Any>(h))) continue;
        const float w = h[0];
        if (std::isfinite(w) && w > ground + 0.3f && w < ground + 80.f && w > -20.f && w < 300.f) {
            *out = w;
            return true;
        }
    }
    return false;
}

void request(float x, float y, float z) {
    STREAMING::REQUEST_COLLISION_AT_COORD(game::vec(x, y, z));
}

void face(const Entity& e, const Request& r) {
    if (r.heading) ENTITY::SET_ENTITY_HEADING(e, r.headingRad);
}

// Hold e at p until the collision there has loaded: the game says so, or the ground probe has answered for 0.6 s
// (the probe only answers where collision is loaded; it answers the highest surface, so an interior under a roof
// leans on the game's answer, and on the watch after it). Worker fiber.
bool holdUntilLoaded(const Entity& e, Vector3 p, int minMs, int maxMs, const Request* r, bool* gameSaid) {
    const double start = util::now();
    double probeSince = -1;
    hold(e);
    game::teleport(e, p);
    if (r) face(e, *r);
    for (;;) {
        if (!usable(e)) return false;
        const int t = int((util::now() - start) * 1000.0);
        request(p.x, p.y, p.z);
        game::teleport(e, p);  // the game can nudge a frozen ped; it stays exactly here
        float gz;
        if (game::groundZ(p, &gz)) { if (probeSince < 0) probeSince = util::now(); }
        else probeSince = -1;
        const bool loaded = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e) != FALSE;
        if (loaded && gameSaid) *gameSaid = true;
        const bool probeLong = probeSince >= 0 && util::now() - probeSince >= 0.6;
        if (t >= minMs && (loaded || probeLong)) return true;
        if (t >= maxMs) return false;
        WAIT(0);
    }
}

// ---- The street beside a building (0.14.0, #84) ----
constexpr float kStreetMaxGap = 40.f, kStreetMinDrop = 3.f, kStreetStep = 8.f;
constexpr int kStreetSteps = 6;
constexpr int kStreetWaitMs = 1500;  // the navigation data around you streams in after the collision
constexpr float kRoadNear = 60.f;    // a road node this close at the ground's height: the ground is the street, not a roof
constexpr int kSafeNotInterior = 4, kSafeNotWater = 8;  // GTA V's GSC_FLAG_* values (unchecked in GTA VI)
constexpr uint64_t kSafeCoord = 0x75BE663549E37178ull, kVehicleNode = 0x34DBCCABDC3002B3ull;

// One ask of the game's ped navigation for a safe spot on the ground near `at`.
bool safeSpot(Vector3 at, Vector3* out) {
    alignas(16) float s[4] = {};
    if (!PATHFIND::GET_SAFE_COORD_FOR_PED(at, TRUE, reinterpret_cast<Any>(s), kSafeNotInterior | kSafeNotWater)) return false;
    if (!std::isfinite(s[0]) || !std::isfinite(s[1]) || !std::isfinite(s[2])) return false;
    *out = game::vec(s[0], s[1], s[2]);
    return true;
}
// The road node nearest `at` (Auto Drive's call, checked in game). Its heading isn't used: its unit is unchecked.
bool roadNode(Vector3 at, Vector3* out) {
    alignas(16) float pos[8] = {};
    alignas(16) float hdg[4] = {};
    if (!PATHFIND::GET_CLOSEST_VEHICLE_NODE_WITH_HEADING(at, reinterpret_cast<Any>(pos), reinterpret_cast<Any>(hdg), 1, 3.0f, FALSE)) return false;
    if (!std::isfinite(pos[0]) || !std::isfinite(pos[1]) || !std::isfinite(pos[2])) return false;
    *out = game::vec(pos[0], pos[1], pos[2]);
    return true;
}

// The road node near a building: asked from its roof's height, then lower (from a tower's roof the nearest node by
// distance can be out of the game's reach), within kRoadNear.
bool roadNear(float x, float y, float ground, bool deeper, Vector3* out) {
    if (!game::nativeOk(kVehicleNode)) return false;
    for (float z : {ground, ground - 40.f, ground - 80.f, ground - 120.f, 5.f}) {
        if (z > ground || (!deeper && z != ground)) continue;
        Vector3 n;
        if (roadNode(game::vec(x, y, z), &n) && std::hypot(n.x - x, n.y - y) <= kRoadNear) return *out = n, true;
    }
    return false;
}

// The street beside a building whose roof the probe found at x, y (`ground`): close and clearly lower. Worker fiber, with
// the mover held over the roof. Logged either way. below: not a Nature & Landmarks place (there a lower spot is the
// hill's slope, so only the roof's own height is asked).
// In game (0.14.0, Vice Beach): asked from the roof, ten buildings up to 35 m gave the street; towers (107 m, 146 m)
// and a large block gave no spot from any height #84 asked from (down to 48 m below the roof): the game looks for a
// spot near the height it's asked from, and from high up the street is out of its reach, as it is from the middle of a
// big footprint. So with a road near, the street is asked for at the road's height (under the roof, then from the road
// itself), and the road node is the last answer; with none, the deeper asks go down to sea level.
bool streetBeside(const Entity& e, float x, float y, float ground, bool below, Vector3* out) {
    const bool ped = game::isPed(e);
    if (!game::nativeOk(ped ? kSafeCoord : kVehicleNode)) return false;
    const auto lower = [&](const Vector3& s) { return s.z <= ground - kStreetMinDrop; };
    const auto gap = [&](const Vector3& s) { return std::hypot(s.x - x, s.y - y); };
    Vector3 road;
    const bool haveRoad = roadNear(x, y, ground, below, &road);
    // Only a roof: when the nearest road is at the height found, it's the street already (no wait, no asks). Asked from
    // below anyway, a place at street level could be moved down to a walkway, an underpass or a canal path.
    if (haveRoad && !lower(road)) {
        util::log("teleport: (%.1f, %.1f) ground %.1f is at street level (road %.1f): kept", x, y, ground, road.z);
        return false;
    }
    if (!ped) {
        if (haveRoad) return *out = road, true;
        util::log("teleport: street check at (%.1f, %.1f) ground %.1f: no road node within %.0f m: the roof stays", x, y, ground, kRoadNear);
        return false;
    }
    struct Ask { Vector3 at; float maxGap; };
    std::vector<Ask> asks;
    if (haveRoad) {
        asks.push_back({game::vec(x, y, road.z + 1.f), kStreetMaxGap});  // under the roof, at the street's height
        asks.push_back({game::vec(road.x, road.y, road.z + 1.f), kRoadNear});  // from the road itself (a big footprint)
    } else {
        asks.push_back({game::vec(x, y, ground), kStreetMaxGap});
        // a walkable roof answers a spot on it: asked again from under it, down to sea level (a tower's street too)
        const float step = std::max(kStreetStep, std::max(ground, 0.f) / kStreetSteps);
        for (int i = 1; below && i <= kStreetSteps; ++i) asks.push_back({game::vec(x, y, ground - i * step), kStreetMaxGap});
    }
    // Every ask once; again for up to 1.5 s while the game has no answer to any of them (its navigation data around you
    // streams in after the collision), not once one came and didn't fit (waiting won't change that).
    const Vector3 hold = game::coords(e);
    std::string why;
    for (const double start = util::now();;) {
        bool answered = false;
        why.clear();
        for (const Ask& a : asks) {
            Vector3 s;
            const bool got = safeSpot(a.at, &s);
            answered |= got;
            if (got && lower(s) && gap(s) <= a.maxGap) return *out = s, true;
            why += got ? util::fmt(" [from (%.0f, %.0f, %.0f): (%.1f, %.1f, %.1f), %.0f m away, %.1f m lower]", a.at.x, a.at.y, a.at.z, s.x, s.y,
                                   s.z, gap(s), ground - s.z)
                       : util::fmt(" [from (%.0f, %.0f, %.0f): no spot]", a.at.x, a.at.y, a.at.z);
        }
        if (answered || (util::now() - start) * 1000.0 >= kStreetWaitMs || !usable(e)) break;
        WAIT(0);
        game::teleport(e, hold);  // still held over the roof meanwhile
    }
    if (haveRoad) {  // no walking spot near: the road beside it
        util::log("teleport: street check at (%.1f, %.1f) ground %.1f: no safe spot%s: the road at (%.1f, %.1f, %.1f)", x, y, ground, why.c_str(),
                  road.x, road.y, road.z);
        return *out = road, true;
    }
    util::log("teleport: street check at (%.1f, %.1f) ground %.1f: no road within %.0f m and no safe spot within %.0f m and %.0f m lower, "
              "the roof stays:%s", x, y, ground, kRoadNear, kStreetMaxGap, kStreetMinDrop, why.c_str());
    return false;
}

struct Landing { bool ok = false, water = false, seaLevel = false; float ground = 0.f, z = 0.f; int ms = 0; float heldAt = 0.f; bool gameSaid = false; };

// Find the ground under x, y with e held over it. Worker fiber.
Landing findGround(const Entity& e, float x, float y, float hint) {
    Landing L;
    const double start = util::now();
    std::vector<Step> steps(std::begin(kSteps), std::end(kSteps));
    if (hint > 1.f) steps.insert(steps.begin(), Step{hint + 30.f, 700});  // the place's own height (a waypoint's) first
    hold(e);
    float cand = 0.f;
    bool have = false;
    for (size_t lap = 0; !have; ++lap) {
        for (const Step& s : steps) {
            const double stepStart = util::now();
            const Vector3 at = game::vec(x, y, s.h);
            game::teleport(e, at);
            for (;;) {
                if (!usable(e)) return L;
                request(x, y, s.h);
                if (s.h > 60.f) request(x, y, 20.f);  // in case the game streams around requests too
                game::teleport(e, at);
                if (game::groundZ(at, &cand)) { have = true; L.heldAt = s.h; break; }
                if ((util::now() - stepStart) * 1000.0 >= s.ms || (util::now() - start) * 1000.0 >= kGroundBudgetMs) break;
                WAIT(0);
            }
            if (have || (util::now() - start) * 1000.0 >= kGroundBudgetMs) break;
        }
        if ((util::now() - start) * 1000.0 >= kGroundBudgetMs) break;
    }
    if (!have) {
        // Nothing solid streamed in: open sea with no bed, or off the map. Water still counts.
        float w;
        if (waterAt(x, y, -30.f, &w)) {
            L.ok = L.water = true;
            L.ground = -30.f;
            L.z = w;
        }
        L.ms = int((util::now() - start) * 1000.0);
        return L;
    }

    // Settle: held just above it while more detail streams in, until the answer stays put and the game says the
    // collision around you is loaded (or a moment has passed with the same answer).
    const float up = lift(e);
    double sameSince = util::now();
    const double settleStart = util::now();
    for (;;) {
        if (!usable(e)) return L;
        const Vector3 at = game::vec(x, y, cand + up);
        game::teleport(e, at);
        request(x, y, cand);
        float again;
        if (game::groundZ(at, &again) && std::fabs(again - cand) > 0.3f) {
            cand = again;  // more came in (a hilltop's detail, a roof): follow it
            sameSince = util::now();
        }
        const bool loaded = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(e) != FALSE;
        if (loaded) L.gameSaid = true;
        const double same = (util::now() - sameSince) * 1000.0, total = (util::now() - settleStart) * 1000.0;
        if (same >= kSettleMinMs && (loaded || total >= 600.0)) break;
        if (total >= kSettleMaxMs) break;
        WAIT(0);
    }
    L.ok = true;
    L.ground = cand;
    L.z = cand;
    float w;
    if (waterAt(x, y, cand, &w)) { L.water = true; L.z = w; }
    else if (cand < -0.5f) { L.water = L.seaLevel = true; L.z = 0.f; }  // the sea bed: the surface is sea level
    L.ms = int((util::now() - start) * 1000.0);
    return L;
}

void goHome(const Entity& e, Vector3 home, float heading) {
    Request back;
    back.heading = true;
    back.headingRad = heading;
    holdUntilLoaded(e, home, kExactMinMs, kExactMaxMs, &back, nullptr);
    release(e);
}

void watch(const Entity& e, Vector3 at, float floor, Vector3 home, float homeHeading, const std::string& label) {
    g_watch.on = true;
    g_watch.e = e;
    g_watch.at = at;
    g_watch.floor = floor;
    g_watch.home = home;
    g_watch.homeHeading = homeHeading;
    g_watch.label = label;
    g_watch.until = util::now() + kWatchSecs;
    g_watch.rescues = 0;
}

}  // namespace

static Result landImpl(Request r);
Result land(Request r) {
    const Vector3 to = r.to;
    const Result out = landImpl(std::move(r));
    if (out.ok) addons::teleported(Vector3{to.x, to.y, out.z}, out.water);
    return out;
}
static Result landImpl(Request r) {
    struct Busy { Busy() { g_busy = true; ++g_gen; } ~Busy() { g_busy = false; } } busy;
    Result out;
    Entity e = game::mover();
    if (!usable(e)) { util::notify(i18n::tr("Can't teleport right now").c_str()); return out; }
    const Vector3 home = game::coords(e);
    const float homeHeading = game::heading(e);
    if (r.remember) bookmarks::rememberSpot();
    g_watch.on = false;
    const std::string label = r.label.empty() ? i18n::tr("there") : r.label;
    const float x = r.to.x, y = r.to.y;

    if (r.mode == Mode::Exact) {
        if (r.onSurface) {  // a floor (a hotel's door, #84): on foot at the door; a vehicle on the road by it, facing the door
            Vector3 n;
            if (!game::isPed(e) && game::nativeOk(kVehicleNode) && roadNode(r.to, &n) && std::hypot(n.x - r.to.x, n.y - r.to.y) <= kStreetMaxGap &&
                std::fabs(n.z - r.to.z) < 6.f)
                r.to = n;
            else if (!game::isPed(e) && r.heading)  // no road near: back from the door by the vehicle's length
                r.to.x += std::sin(r.headingRad) * 5.f, r.to.y -= std::cos(r.headingRad) * 5.f;
            r.to.z += lift(e);
        }
        const double start = util::now();
        bool gameSaid = false;
        const bool loaded = holdUntilLoaded(e, r.to, kExactMinMs, kExactMaxMs, &r, &gameSaid);
        release(e);
        out.ms = int((util::now() - start) * 1000.0);
        util::log("teleport: %s: exact spot (%.1f, %.1f, %.1f), collision %s in %d ms", label.c_str(), x, y, r.to.z,
                  loaded ? (gameSaid ? "reported loaded" : "found by probe") : "not confirmed", out.ms);
        watch(e, r.to, r.to.z - 8.f, home, homeHeading, label);
        if (!r.quiet) util::notify("Teleported to %s", label.c_str());
        out.ok = true;
        out.ground = out.z = r.to.z;
        return out;
    }

    const Landing L = findGround(e, x, y, r.to.z);
    out.ms = L.ms;
    if (!usable(e)) return out;
    if (!L.ok) {
        util::log("teleport: %s: no ground at (%.1f, %.1f) after %d ms: back where you were", label.c_str(), x, y, L.ms);
        goHome(e, home, homeHeading);
        if (r.remember) bookmarks::forgetLastSpot();
        util::notify(i18n::tr("%s: the ground there didn't load (off the map?), so you're back where you were").c_str(), label.c_str());
        return out;
    }
    const float up = L.water && game::isPed(e) ? 0.5f : lift(e);
    Vector3 surf = game::vec(x, y, L.z);
    if (r.street && !L.water && streetBeside(e, x, y, L.ground, r.streetBelow, &surf))
        util::log("teleport: %s: ground %.1f is a roof: the street at (%.1f, %.1f, %.1f) instead", label.c_str(), L.ground, surf.x, surf.y, surf.z);
    if (!usable(e)) return out;
    const Vector3 at = game::vec(surf.x, surf.y, surf.z + up);
    game::teleport(e, at);
    face(e, r);
    release(e);
    const std::string waterNote = !L.water ? std::string() : L.seaLevel ? std::string(", sea level") : util::fmt(", water %.1f", L.z);
    util::log("teleport: %s: (%.1f, %.1f) ground %.1f%s found in %d ms (held at %.0f m, collision %s), put at %.1f", label.c_str(), x, y,
              L.ground, waterNote.c_str(), L.ms, L.heldAt, L.gameSaid ? "reported loaded" : "found by probe", at.z);
    watch(e, at, (L.water ? std::min(L.ground, L.z) - 10.f : surf.z - 4.f), home, homeHeading, label);
    if (!r.quiet) util::notify(i18n::tr(L.water ? "Teleported to %s (in the water)" : "Teleported to %s").c_str(), label.c_str());
    out.ok = true;
    out.water = L.water;
    out.ground = L.water ? L.ground : surf.z;
    out.z = at.z;
    return out;
}

bool go(const Request& r) {
    if (freecam::active()) { util::notify("Turn the freecam off first"); return false; }
    if (g_busy) { util::notify(i18n::tr("Still teleporting").c_str()); return false; }
    g_busy = true;
    if (!jobs::post("Teleporting", [r] { land(r); g_busy = false; })) { g_busy = false; return false; }
    return true;
}

bool busy() { return g_busy; }

// UI fiber, every frame: the 2.5 s after a landing. Sinking through the ground puts you back on top, held until the
// collision is in (as a job); a third time, or if the job can't run, takes you back where you started.
void tick(double now) {
    if (!g_watch.on || g_busy) return;
    if (now > g_watch.until || !usable(g_watch.e) || noclip::active() || freecam::active()) { g_watch.on = false; return; }
    const Vector3 p = game::coords(g_watch.e);
    if (p.z >= g_watch.floor) return;
    const Watch w = g_watch;
    g_watch.on = false;
    g_busy = true;
    util::log("teleport: %s: sank to z %.1f (floor %.1f): %s", w.label.c_str(), p.z, w.floor, w.rescues < 2 ? "put back on top" : "going back");
    const uint32_t gen = g_gen;
    const bool posted = jobs::post("Teleporting", [w, gen] {
        if (gen != g_gen) { g_busy = false; return; }
        Watch again = w;
        if (w.rescues < 2) {
            holdUntilLoaded(w.e, w.at, 500, kExactMaxMs, nullptr, nullptr);
            release(w.e);
            again.rescues = w.rescues + 1;
            again.until = util::now() + kWatchSecs;
            g_watch = again;
            g_watch.on = true;
        } else {
            goHome(w.e, w.home, w.homeHeading);
            util::notify(i18n::tr("%s: the ground there wouldn't hold you, so you're back where you were").c_str(), w.label.c_str());
        }
        g_busy = false;
    });
    if (!posted) g_busy = false;
}

}  // namespace teleport
