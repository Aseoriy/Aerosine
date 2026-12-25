// Kerosene - Weapons > Aim Assist (0.12.1): your shots go to the person nearest your crosshair, inside a circle around it.
//
// From selebate's pull request #29 (github.com/selebate), which he tested in game on LarpCity: the two silent-aim modes,
// the target filters, the FOV circle and lock indicator, the head and chest aim points, the line-of-sight check on the
// few people nearest the crosshair, and the bullet mode's check that the bullet landed. Reworked on merge:
//  - on the engine (core.h + engine.h, no hook code), as bodyguards, the speedometer and Visuals are;
//  - the options are kept by Remember Options like every other page (no settings.ini keys of its own), so Turn
//    Everything Off, Forget Remembered Options, Reset Kerosene and Key Bindings treat it like the rest;
//  - who's nearest the crosshair is worked out 15 times a second and on the frame you fire (the lock just follows its
//    target in between); only the people inside the circle are checked further (dead, bodyguard, in your vehicle, the
//    filter), and only those left get a line-of-sight test (three at most). The scan of who's around runs 4 times a
//    second, keeps what it knew of each ped, and reaches past your own short list through 4 others' (#29 asked every
//    ped's list, every scan);
//  - nothing at all while the weapon in your hands isn't a gun (the circle hides too), and no lock is looked for when
//    neither the circle nor the indicator is shown, except on the frame you fire;
//  - the bullet mode checks each shot 0.15 s after it (#29 checked the next frame, before a bullet had always landed,
//    so a hit could be counted twice), keeps up to 16 shots in flight (a fast gun replaced #29's one), and a missed
//    shot made up for lowers what the next checks expect;
//  - the line-of-sight test ignores your vehicle while you're in one, counts a hit on the target's vehicle as seeing it,
//    and doesn't block every lock if the game gives no answer;
//  - "Police & Gangs" uses the ped list's real categories (police, SWAT, military, security, gangs, criminals);
//  - the log says when it starts and what a fallback did, not every shot.
// 0.14.0: shots with the menu open count (they were skipped, so it seemed to do nothing while you set it up), and the
// log says when Mode is changed.
// Not taken: "Force Native Lock-On (Pad)" (SET_PLAYER_TARGETING_MODE changes the game's own targeting setting, with no
// way back from the menu, and its arguments aren't confirmed for GTA VI).
#include "core.h"
#include "engine.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace aimassist {
namespace {
using engine::Handle;
using engine::Vec3;
namespace eng = engine;

enum Mode { kOff, kBullet, kDirect };
enum Filter { kHostile, kHostileLawGangs, kAll };
constexpr int kMaxCandidates = 64, kMaxProbes = 3, kMaxInFlight = 16;
constexpr float kHeadUp = 0.62f, kChestUp = 0.22f;  // above the ped's origin (Visuals' proportions)
constexpr double kScanEvery = 0.25, kSelectEvery = 1.0 / 15.0, kShotGap = 0.05, kBulletCheck = 0.15, kForgetRejected = 5.0;

int g_mode = kOff, g_part = 0, g_filter = kHostileLawGangs, g_fov = 12, g_maxDist = 100, g_damage = 100;
bool g_los = true, g_showFov = true, g_showLock = true;

struct Candidate {
    Handle ped;
    uint64_t model = 0;
    bool lawOrGang = false;
};
struct Lock {
    Handle ped;
    uint64_t model = 0;
    bool lawOrGang = false;
    Vec3 aim;
    float sx = 0, sy = 0, distance = 0, radius = 0;
};
struct Shot {
    Handle target;
    uint32_t weapon = 0;
    int hpBefore = 0, damage = 0;
    Vec3 dir;
    double due = 0;
};

std::vector<Candidate> g_candidates;
std::vector<Handle> g_rejected;  // not people (animals): skipped by the scan until kForgetRejected
Lock g_lock;
std::vector<Shot> g_inFlight;
double g_nextScan = 0, g_nextSelect = 0, g_nextShot = 0, g_nextMissLog = 0, g_nextFallbackLog = 0, g_forgetAt = 0;
uint32_t g_weapon = 0;
bool g_armed = false, g_probeWarned = false, g_logged = false;

void clearTracking() {
    g_lock = {};
    g_inFlight.clear();
    g_candidates.clear();
    g_rejected.clear();
    g_nextScan = g_nextSelect = g_nextShot = 0;
    g_armed = false;
    g_weapon = 0;
}

bool lawOrGangCategory(const std::string& c) {
    for (const char* k : {"Police & Law", "SWAT & Tactical", "Military & Coast Guard", "Security & Guards", "Gangs",
                          "Criminals & Prisoners"})
        if (c == k) return true;
    return false;
}

// Who's around (4 times a second): living people within reach, not you, not your story character. What doesn't change
// about a ped (its model, category, being a person) is kept from the last scan, so a ped seen before costs one check.
void scan(double now, Handle me) {
    g_weapon = eng::weapon::held(me);
    g_armed = eng::weapon::isGun(g_weapon);
    std::vector<Candidate> prev;
    prev.swap(g_candidates);
    if (!g_armed) return;
    if (now >= g_forgetAt) {
        g_rejected.clear();
        g_forgetAt = now + kForgetRejected;
    }
    const Handle story = eng::world::storyCharacter();
    const Vec3 origin = eng::entity::position(me);
    const float reach = float(g_maxDist) + 15.f;
    auto add = [&](const Handle& p, bool inReach) {  // inReach: from your own list, already checked to be there and near
        if (int(g_candidates.size()) >= kMaxCandidates || !p.valid() || p == me || p == story) return;
        for (const Candidate& c : g_candidates)
            if (c.ped == p) return;
        for (const Handle& r : g_rejected)
            if (r == p) return;
        if (!inReach && (!eng::entity::exists(p) || eng::dist(eng::entity::position(p), origin) > reach)) return;
        if (eng::entity::isDead(p)) return;
        for (const Candidate& c : prev)
            if (c.ped == p) {
                g_candidates.push_back(c);
                return;
            }
        Candidate c{p, eng::entity::model(p), false};
        const models::Model* m = models::find(models::PEDS, c.model);
        if (!eng::ped::isHuman(p) || (m && m->category.rfind("Animals", 0) == 0)) {
            if (g_rejected.size() < 128) g_rejected.push_back(p);
            return;
        }
        c.lawOrGang = m && lawOrGangCategory(m->category);
        g_candidates.push_back(c);
    };
    const std::vector<Handle> around = eng::world::nearbyPeds(float(g_maxDist), 4 * kMaxCandidates);  // the dead and animals among them don't count
    for (const Handle& p : around) add(p, true);
    // Your own nearby list is short (about 16 people). When it's full, the lists of the farthest few on it reach further.
    if (around.size() >= 12)
        for (size_t i = around.size() - 4; i < around.size() && int(g_candidates.size()) < kMaxCandidates; ++i)
            for (const Handle& p : eng::world::pedsNear(around[i], 16)) add(p, false);
}

bool visible(const Lock& t, Vec3 cam, Handle ignore) {
    Vec3 at;
    Handle hit;
    switch (eng::world::probe(cam, t.aim, ignore, &at, &hit)) {
    case eng::world::Probe::Clear:
        return true;
    case eng::world::Probe::Hit:
        return hit == t.ped || eng::dist(at, t.aim) <= 0.65f ||
               (hit.valid() && eng::ped::inAnyVehicle(t.ped) && eng::ped::vehicleUsing(t.ped) == hit);
    default:
        if (!g_probeWarned) {
            g_probeWarned = true;
            util::log("aim assist: the game gave no line-of-sight answer; targets aren't checked for walls");
        }
        return true;
    }
}

// The person nearest the crosshair inside the circle who passes the filter (and the line-of-sight test).
Lock select(Handle me, Vec3 cam) {
    if (!g_armed || g_candidates.empty()) return {};
    const Vec3 origin = eng::entity::position(me);
    const float aspect = ui::winAspect(), maxRadius = float(g_fov) * 0.01f;
    Lock in[kMaxCandidates];
    int n = 0;
    for (const Candidate& c : g_candidates) {
        Vec3 pos = eng::entity::position(c.ped);  // one gone since the scan reads as far away
        const float d = eng::dist(pos, origin);
        if (!(d <= float(g_maxDist))) continue;
        pos.z += g_part == 0 ? kHeadUp : kChestUp;
        float sx, sy;
        if (!eng::screen::project(pos, &sx, &sy)) continue;
        const float dx = (sx - 0.5f) * aspect, dy = sy - 0.5f, r = std::sqrt(dx * dx + dy * dy);
        if (!(r <= maxRadius)) continue;
        in[n++] = {c.ped, c.model, c.lawOrGang, pos, sx, sy, d, r};
    }
    std::sort(in, in + n, [](const Lock& a, const Lock& b) {
        if (a.radius != b.radius) return a.radius < b.radius;
        return a.ped == g_lock.ped && b.ped != g_lock.ped;  // keep the lock on a tie
    });
    const Handle myVeh = eng::ped::inAnyVehicle(me) ? eng::world::playerVehicle() : Handle{};
    int probes = 0;
    for (int i = 0; i < n; ++i) {
        const Lock& t = in[i];
        if (!eng::entity::exists(t.ped) || eng::entity::isDead(t.ped) || bodyguards::isBodyguard(t.ped)) continue;
        if (myVeh.valid() && eng::ped::inAnyVehicle(t.ped) && eng::ped::vehicleUsing(t.ped) == myVeh) continue;
        const bool byType = g_filter == kAll || (g_filter == kHostileLawGangs && t.lawOrGang);
        if (!byType && !eng::ped::inCombatWith(t.ped, me)) continue;
        if (g_los) {
            if (probes++ >= kMaxProbes) break;
            if (!visible(t, cam, myVeh.valid() ? myVeh : me)) continue;
        }
        return t;
    }
    return {};
}

// Between full looks (15 a second) the lock just follows its target: false once it leaves the circle or your reach.
bool follow(Handle me) {
    Vec3 pos = eng::entity::position(g_lock.ped);
    const float d = eng::dist(pos, eng::entity::position(me));
    if (!(d <= float(g_maxDist))) return false;
    pos.z += g_part == 0 ? kHeadUp : kChestUp;
    float sx, sy;
    if (!eng::screen::project(pos, &sx, &sy)) return false;
    const float dx = (sx - 0.5f) * ui::winAspect(), dy = sy - 0.5f, r = std::sqrt(dx * dx + dy * dy);
    if (!(r <= float(g_fov) * 0.01f)) return false;
    g_lock.aim = pos;
    g_lock.sx = sx;
    g_lock.sy = sy;
    g_lock.distance = d;
    g_lock.radius = r;
    return true;
}

void hit(Handle me, const Shot& s, int hp, bool fallback) {
    const int next = hp > s.damage ? hp - s.damage : 0;
    eng::entity::setHealthBy(s.target, next, me);
    if (next == 0) {
        eng::entity::push(s.target, Vec3{s.dir.x * 6.f, s.dir.y * 6.f, s.dir.z * 2.f + 1.5f});
        if (g_lock.ped == s.target) g_lock = {};
    }
    if (!fallback) return;
    // Shots still in flight at this target expect its health from before this one: lower them by what it took.
    for (Shot& o : g_inFlight)
        if (o.target == s.target) o.hpBefore -= hp - next;
    const double now = util::now();
    if (now >= g_nextFallbackLog) {
        g_nextFallbackLog = now + 5.0;
        util::log("aim assist: a bullet (weapon %08X) didn't hurt its target; %d health taken instead (%d -> %d)",
                  s.weapon, hp - next, hp, next);
    }
}

// Bullets fired kBulletCheck ago: one that didn't hurt its target is made up for.
void settle(double now, Handle me) {
    for (size_t i = 0; i < g_inFlight.size();) {
        if (now < g_inFlight[i].due) {
            ++i;
            continue;
        }
        const Shot s = g_inFlight[i];
        g_inFlight.erase(g_inFlight.begin() + long(i));
        if (!eng::entity::exists(s.target) || eng::entity::isDead(s.target)) continue;
        const int hp = eng::entity::health(s.target);
        if (hp < s.hpBefore) continue;  // it landed
        hit(me, s, hp, true);
    }
}

void fire(double now, Handle me, Vec3 cam) {
    g_nextShot = now + kShotGap;
    if (!g_lock.ped.valid()) {
        if (now >= g_nextMissLog) {
            g_nextMissLog = now + 10.0;
            util::log("aim assist: a shot with nobody locked (%d people around, filter %d, circle %d%%, line of sight %s)",
                      int(g_candidates.size()), g_filter, g_fov, g_los ? "on" : "off");
        }
        return;
    }
    const Vec3 to = g_lock.aim;
    const float len = eng::dist(cam, to);
    Vec3 dir{0, 1, 0};
    if (len > 0.001f && std::isfinite(len)) dir = Vec3{(to.x - cam.x) / len, (to.y - cam.y) / len, (to.z - cam.z) / len};
    const Shot s{g_lock.ped, g_weapon, eng::entity::health(g_lock.ped), g_part == 0 ? g_damage * 2 : g_damage, dir, now + kBulletCheck};
    if (!g_logged) {
        g_logged = true;
        util::log("aim assist: first shot this session (%s, weapon %08X, %.0f m)",
                  g_mode == kDirect ? "direct hit" : "bullet", g_weapon, g_lock.distance);
    }
    if (g_mode == kDirect) {
        hit(me, s, s.hpBefore, false);
        return;
    }
    // From just before the aim point to just past it, so the bullet crosses the target's body.
    const Vec3 from{to.x - dir.x * 0.60f, to.y - dir.y * 0.60f, to.z - dir.z * 0.60f};
    const Vec3 through{to.x + dir.x * 1.20f, to.y + dir.y * 1.20f, to.z + dir.z * 1.20f};
    eng::weapon::fireBullet(from, through, s.damage, g_weapon, me);
    if (int(g_inFlight.size()) < kMaxInFlight) g_inFlight.push_back(s);
}

void dot(float x, float y, float w, float h, uint32_t colour) { ui::rect(x - w * 0.5f, y - h * 0.5f, w, h, colour); }

void drawRing(float aspect) {
    constexpr float kTau = 6.2831853f;
    const float radius = float(g_fov) * 0.01f;
    const float size = std::max(ui::PY(1.5f), 0.0018f);
    const int segments = std::clamp(int(kTau * radius / (3.f * size)), 32, 96);
    const uint32_t colour = g_lock.ped.valid() ? 0x91DDC695u : 0xE1E8EF68u;
    const float step = kTau / float(segments), c = std::cos(step), s = std::sin(step);
    float x = radius, y = 0;
    for (int i = 0; i < segments; ++i) {
        dot(0.5f + x / aspect, 0.5f + y, size / aspect, size, colour);
        const float nx = x * c - y * s;
        y = x * s + y * c;
        x = nx;
    }
}

void drawLock(float aspect) {
    const float x = g_lock.sx, y = g_lock.sy;
    const float half = std::max(ui::PY(4.f), 0.0045f), side = half * 2.f;
    const float stroke = std::max(ui::PY(1.f), 0.0012f);
    if (g_lock.radius > half * 1.5f) {  // a dotted line from the crosshair to the box
        const float end = 1.f - half * 1.5f / g_lock.radius;
        for (int i = 1; i <= 12; ++i) {
            const float t = end * float(i) / 13.f;
            dot(0.5f + (x - 0.5f) * t, 0.5f + (y - 0.5f) * t, stroke / aspect, stroke, 0x91DDC678u);
        }
    }
    const uint32_t colour = 0x91DDC6E8u;
    const float left = x - half / aspect, top = y - half;
    ui::rect(left, top, side / aspect, stroke, colour);
    ui::rect(left, top + side - stroke, side / aspect, stroke, colour);
    ui::rect(left, top + stroke, stroke / aspect, side - 2.f * stroke, colour);
    ui::rect(left + (side - stroke) / aspect, top + stroke, stroke / aspect, side - 2.f * stroke, colour);
}

bool paused() { return freecam::active() || noclip::active() || spooner::active(); }
}  // namespace

int buildMenu() {
    const int id = ui::create("Aim Assist");
    ui::get(id).newIn = "0.12.1";
    ui::get(id)
        .list("Mode", &g_mode, {"Off", "Silent Aim (Bullet)", "Silent Aim (Direct Hit)"},
              "Your shots hit the person nearest the crosshair inside the circle. Bullet fires a real bullet at "
              "them; Direct Hit takes the damage straight off.",
              [] {
                  clearTracking();
                  g_logged = false;  // the next shot says it went through
                  util::log("aim assist: %s (filter %d, circle %d%%, %d m, line of sight %s)",
                            g_mode == kOff ? "off" : g_mode == kDirect ? "on, direct hit" : "on, bullet", g_filter, g_fov,
                            g_maxDist, g_los ? "on" : "off");
              })
        .list("Aim Part", &g_part, {"Head", "Chest"}, "Where the shots go. Head shots deal double damage.")
        .list("Target Filter", &g_filter, {"Hostile Only", "Hostile, Police & Gangs", "All Living Peds"},
              "Who it can lock on to: people fighting you, also police and gangs, or anyone. Never you, your guards, "
              "your passengers or animals.")
        .integer("FOV Radius", &g_fov, 3, 35, 1, "%d%%", "The circle around your crosshair, as a share of the screen's height.")
        .integer("Max Distance", &g_maxDist, 20, 300, 10, "%d m", "The farthest a target can be from you.")
        .integer("Damage", &g_damage, 20, 500, 20, "%d",
                 "Damage per shot: the bullet's damage in Bullet mode, the health taken in Direct Hit mode.")
        .toggle("Line-of-Sight Check", &g_los, "Only people you can see: the three nearest the crosshair are checked for walls.")
        .toggle("Show FOV Circle", &g_showFov, "The circle around your crosshair, while you hold a gun.")
        .toggle("Show Lock Indicator", &g_showLock, "A box on the aim point and a dotted line to it.")
        .info("Locked Target", "Who your shots go to now, and how far away.", [] {
            if (!g_lock.ped.valid()) return i18n::tr("None");
            const std::string name = peds::nameOf(g_lock.model);
            return util::fmt(i18n::tr("%.0f m  %s").c_str(), g_lock.distance, name.c_str());
        });
    return id;
}

void tick(double now) {
    if (g_mode == kOff) return;
    const Handle me = eng::world::player();
    if (paused() || !eng::entity::exists(me) || eng::entity::isDead(me)) {
        if (!g_candidates.empty() || g_lock.ped.valid() || !g_inFlight.empty()) clearTracking();
        return;
    }
    settle(now, me);
    if (now >= g_nextScan) {
        scan(now, me);
        g_nextScan = now + kScanEvery;
    }
    if (!g_armed) {
        g_lock = {};
        return;
    }
    // A shot counts with the menu open too (0.14.0): IS_PED_SHOOTING says the game fired your gun, so the menu didn't
    // take that press, and skipping it made Aim Assist look dead while you set it up.
    const bool shot = now >= g_nextShot && eng::world::playerShooting();
    if (!shot && !g_showFov && !g_showLock) {
        g_lock = {};
        return;
    }
    if (shot || now >= g_nextSelect) {
        const Vec3 cam = eng::screen::gameplayCameraPosition();
        g_lock = select(me, cam);
        g_nextSelect = now + kSelectEvery;
        if (shot) fire(now, me, cam);
    } else if (g_lock.ped.valid() && !follow(me)) {
        g_lock = {};
        g_nextSelect = 0;  // look again next frame
    }
}

void draw() {
    if (g_mode == kOff || !g_armed || ui::hidden() || paused()) return;
    const float aspect = ui::winAspect();
    if (g_showFov) drawRing(aspect);
    if (g_showLock && g_lock.ped.valid()) drawLock(aspect);
}

void off() {
    g_mode = kOff;
    clearTracking();
}

void testSet(int mode, int part, int filter, int fov, int maxDist, int damage, bool los) {
    g_mode = mode;
    g_part = part;
    g_filter = filter;
    g_fov = fov;
    g_maxDist = maxDist;
    g_damage = damage;
    g_los = los;
    clearTracking();
}
uint64_t testLocked() { return g_lock.ped.a; }
int testInFlight() { return int(g_inFlight.size()); }
}  // namespace aimassist
