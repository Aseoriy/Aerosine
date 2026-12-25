// Kerosene - Bodyguards: armed peds that follow you, ride with you and fight for you.
//
// Built on the engine (engine.h), not on the hook: no natives, no hook types, no build numbers here.
//
// Each guard takes the player's relationship group and joins the player's ped group when the game has one.
// Guards ignore the game's fear events and run only what the watchdog (tick) gives them:
//  * fight: anyone shooting, fighting or hurting you, or fighting a guard, is a foe until dead or calm.
//    The squad splits across them and shoots from where they stand. A bigger wave does not make them run:
//    the combat settings that make the game's combat task flee are switched off (kStandAndFight; the build
//    table in src/builds/ says what each one is called in the running game);
//  * regroup: if you move off during a fight, a guard left behind runs back to its slot, then fights again;
//  * follow: a follow task to their formation slot, used when nobody is shooting;
//  * ride: guards left outside your vehicle are seated in free passenger seats, and leave when you do;
//  * keep up: a guard left behind after a teleport, once the fight is over, is moved back;
//  * loyal: a guard never fights you. Police and security models lose their law role (makeOurs), you can't hurt a
//    guard by accident, one the game still turns on you is put back on your side (one that keeps turning is sent
//    away), one with you in its line of fire steps aside, and nobody on your side is ever a foe.
// Guard references are kept in state.ini so a hot reload keeps control of them.
//
// 0.14.0, from atatotata's pull request #90 (github.com/ACDevkit/Kerosene/pull/90), reworked:
//  * an ordered foe (Attack Aimed Target) ages out after kOrderTimeout or once out of range, dead or unseen, and the
//    squad goes back to following the moment the fight is over; one odd "after you" reading no longer reclaims;
//  * the aimed orders find a ped by free aim, aim assist's lock-on, or a narrow cone (game.cpp: aimedPed);
//  * Auto-attack Ped ESP Hostiles, Pursue Hostiles / Pursue Gang Peds (experimental), Formation Spacing,
//    When You Go Inside (wait at the door or patrol, EXP) and Climb & Vault (EXP);
//  * loadouts are read back from what the game put on the guard (Weapons below), Melee and Own Weapons;
//  * the page is grouped: the most-used rows first, then Status, Hire, Orders, Behaviour, Targets & Pursuit, When You
//    Go Inside, Climb & Vault and Your Guards. Their own values are kept in state.ini (bg_*).
//
// Translations (0.10.0): the guards' status text in the selected language, by xuanwoa (github.com/xuanwoa, pull
// request #15).
#include "core.h"
#include "engine.h"

#include <cmath>
#include <cstring>

namespace bodyguards {
namespace {
using engine::Handle;
using engine::Vec3;
namespace ent = engine::entity;
namespace pd = engine::ped;
namespace wd = engine::world;
namespace cb = engine::combat;
namespace wp = engine::weapon;

constexpr int kMax = 7;  // one per formation slot; the game's group took 12 in a test, so this is our limit
constexpr int kDefaultWeaponSet = 1;
constexpr int kWeaponNone = -1;   // Own Weapons: what the guard spawned with; never a set index
constexpr int kWeaponMelee = 100; // Melee: one melee weapon; never an index into the four game sets
constexpr float kCatchUp = 30.f, kThreatRadius = 70.f;
constexpr float kLineClear = 0.9f, kStep = 2.2f;  // you within 0.9 m of a guard's shot: it steps 2.2 m aside
constexpr int kTurnsToBanish = 3;                  // turned on you this often in 30 s: sent away
constexpr int kGangCombatRange = 20;               // close enough to stop chasing and stand-and-fight
constexpr double kPursueTimeout = 30.0, kPursueStall = 6.0, kPursueLogGap = 5.0;
constexpr double kPursueRetryAfter = 2.0, kPursueNoCombatAfter = 6.0;
constexpr double kPursueCooldown = 30.0;  // first failure; repeated failures on one target escalate
constexpr double kPursueCooldown2 = 90.0, kPursueCooldown3 = 300.0;
constexpr int kPursueMemo = 32, kProvokeMemo = 8, kPursueKindGang = 1, kPursueKindHostile = 2;
// When You Go Inside: 4 Hz sampling, 40 samples (10 s). Interior probes are noisy at a doorway, so entering
// needs three consecutive positives with the same id twice, and leaving needs five negatives (or the player
// stepping back to the door outdoors). A single big position jump is a teleport, not a walk through a door.
constexpr double kStationSampleGap = 0.25;
constexpr int kStationSamples = 40, kStationEnterHits = 3, kStationLeaveHits = 5;
constexpr float kStationDoorRange = 3.f, kStationRoofClearance = 2.5f;
constexpr float kStationJumpDist = 40.f, kStationJumpDz = 6.f;
constexpr float kPatrolSpeed = 2.5f, kPatrolPointTol = 1.5f, kPatrolStuckSpeed = 0.3f;
constexpr double kPatrolStuckAfter = 2.0, kPatrolTimeout = 8.0, kStationTaskGap = 1.0;
constexpr float kStationLeashScale = 1.5f;
const char* const kStationModes[] = {"off", "wait", "patrol"};

// Stand and shoot: no flee decision, no cover, no charge, no chase, no backing off, no flinching.
// The security models use the game's GUARD combat profiles, which can be overwhelmed and have a 30%
// last-man flee: that was the "more cops arrive and they run" decision.
const cb::Style& standAndFight() {
    static const cb::Style s = [] {
        using F = cb::Flag;
        using V = cb::Float;
        cb::Style st;
        st.ability = cb::Ability::Professional;
        st.movement = cb::Movement::Stationary;  // shoot from where they stand
        st.range = cb::Range::VeryFar;           // people spraying from down the street still get shot
        st.targetLoss = cb::TargetLoss::NeverLoseTarget;
        st.on = {F::AlwaysFight, F::DisableFleeFromCombat, F::DisableBulletReactions, F::DisableEntryReactions,
                 F::DisablePinnedDown, F::DisableReactToBuddyShot, F::DisableSeekDueToLineOfSight,
                 F::CanFightArmedPedsWhenNotArmed, F::UseVehicle, F::LeaveVehicles, F::DoDrivebys, F::CanShootFromBoat,
                 F::UseSweptSphereFriendlyBlockingDetection};  // no firing through you
        st.off = {F::AlwaysFlee, F::CanBeOverwhelmed, F::CanCharge, F::CanChaseTargetOnFoot, F::CanCommandeerVehicles,
                  F::CanInvestigate, F::FleeIfVehicleDamaged, F::FleeWhilstInVehicle, F::MaintainMinDistanceToTarget,
                  F::OpenCombatWhenDefensiveAreaIsReached, F::PermitChargeBeyondDefensiveArea,
                  F::QuitWhenTargetFleesInteractionFight, F::SwitchToAdvanceIfCantFindCover, F::UseCover,
                  F::FleeIfAnyPassengerDamagedByTarget, F::WaitToFleeUntilSiege, F::WaitToFleeUntilBreach,
                  F::AllowFleeAsAmbientBoatOwner, F::FleeIfAmbientAndInDifferentInteriorThanTarget,
                  F::IntimidatedWhenDisarmed,
                  F::CanArrest, F::CanExecuteTarget};  // the police and guard profiles' arrest moves
        st.floats = {{V::ChanceOfLastManFleeFromCombat, 0.f}, {V::BulletReactionChance, 0.f},
                     {V::StumbleOnShotAtChance, 0.f}, {V::DisarmWhenShotChance, 0.f},
                     {V::MinimumDistanceToTarget, 0.f}, {V::PinnedDownHeavilySuppressedAmount, -1.f},
                     {V::PinnedDownModeratelySuppressedAmount, -1.f}, {V::StartStandAndFireDistance, 250.f},
                     {V::MaxShootingDistance, 100.f}, {V::TriggerChargeTimeFar, 100000.f},
                     {V::TriggerChargeTimeNear, 100000.f}};
        return st;
    }();
    return s;
}

// Pursuit targets start neutral: a stationary combat task is ignored once they walk away. Keep the same
// no-flee/no-cover discipline but allow advancing and chasing on foot until one of ours actually engages.
const cb::Style& chaseFight() {
    static const cb::Style s = [] {
        using F = cb::Flag;
        using V = cb::Float;
        cb::Style st = standAndFight();
        st.movement = cb::Movement::WillAdvance;
        st.off.erase(std::remove(st.off.begin(), st.off.end(), F::CanChaseTargetOnFoot), st.off.end());
        st.on.push_back(F::CanChaseTargetOnFoot);
        for (auto& fv : st.floats) {
            if (fv.first == V::StartStandAndFireDistance) fv.second = 20.f;
            if (fv.first == V::MinimumDistanceToTarget) fv.second = 2.f;
            if (fv.first == V::MaxShootingDistance) fv.second = 80.f;
        }
        return st;
    }();
    return s;
}

struct Preset { const char* label; const char* models[3]; };
const Preset kPresets[] = {
    {"Private Security", {"s_m_x_aa_privatesecurityhighend_00", "s_m_x_aa_privatesecurityhigh_00", nullptr}},
    {"Elite Coast Guard", {"s_m_x_aa_elitecoastguardheavy_00", "s_m_x_aa_elitecoastguardlight_00", "s_m_x_aa_elitecoastguard_00"}},
    {"Penthouse Security", {"g_m_m_penthouse_security_00", "g_m_m_penthouse_security_01", nullptr}},
    {"Bouncers", {"s_m_m_aa_bouncerhigh_00", "s_m_x_aa_bouncerlow_00", nullptr}},
    {"Guardia", {"g_m_m_guardia_grd_00", "g_m_m_guardia_00", "g_f_m_guardia_00"}},
    {"Hitman", {"cs_the_hitman", "cs_hitman", nullptr}},
    {"Valentina's Bodyguard", {"cs_valentinabodyguard", nullptr, nullptr}},
    {"Female Security", {"s_f_x_aa_privatesecurityhighend_00", "s_f_x_di_privatesecurity_00", "s_f_x_aa_securityguard_00"}},
};
const char* const kHealthNames[] = {"Normal", "Tough (2x)", "Tank (4x)", "Invincible"};
const char* const kSpacingNames[] = {"Tight", "Normal", "Loose", "Wide"};
const float kSpacingScales[] = {0.6f, 1.f, 1.6f, 2.4f};
int g_spacing = 1;  // Formation Spacing: 1 Normal reproduces the old offsets and thresholds exactly
float spacingScale() { return kSpacingScales[g_spacing < 0 ? 0 : g_spacing > 3 ? 3 : g_spacing]; }
float spaced(float d) { return d * spacingScale(); }  // distance thresholds that follow the formation size
// Formation slots around the leader: x right, y forward (metres).
const float kSlots[kMax][2] = {{-1.4f, -1.2f}, {1.4f, -1.2f}, {-2.4f, -2.6f}, {2.4f, -2.6f}, {0.f, -3.0f}, {-3.4f, -0.2f}, {3.4f, -0.2f}};
Vec3 slotOffset(int slot) {
    const float s = spacingScale();
    float x = kSlots[slot % kMax][0] * s, y = kSlots[slot % kMax][1] * s;
    const float len = std::sqrt(x * x + y * y);
    if (len < 1.2f) {  // at Tight, keep guards out of the player's personal space
        if (len < 0.001f) y = -1.2f;
        else { x *= 1.2f / len; y *= 1.2f / len; }
    }
    return Vec3{x, y, 0.f};
}

struct Guard {
    Handle ped;
    std::string name;
    Handle target;              // who it was told to fight
    double deadAt = 0, seatSince = 0, exitSince = 0;
    double taskedAt = 0;        // when we last gave it a follow or combat task
    double stuckSince = 0;      // following, far from you and not moving
    double leashAt = 0;         // last time we put them back in their slot
    float lastDist = 0;         // distance to you last tick, to catch a guard bolting away
    Handle ride;                // the vehicle it rides in with you
    int followPace = 0;         // the pace of its follow task (1 walk, 2 run, 3 sprint), 0: none
    bool regrouping = false;    // in a fight, running back to its slot because you moved off
    bool stepping = false;      // in a fight, stepping out of the line that runs through you
    Vec3 stepOff;               // where to, in your frame
    double stepUntil = 0, stepAt = 0;
    double hurtYouAt = 0;       // the tick it hurt you
    int fightingYou = 0;        // ticks in a row the game said it was fighting you
    std::vector<double> turns;  // when it turned on you, the last 30 s
    bool banished = false;      // turned on you too often: removed after this tick
    int firingAtYou = 0;        // ticks in a row it fired with you in front of it and no foe there
    int afterYou = 0;           // ticks in a row it fired while the game reported you as its target
    double clearedTraceAt = 0;  // last "target cleared, following" trace line, at most one per 5 s
    std::vector<uint32_t> kit;  // what its loadout left on its body (read back after arming), for the lost-weapon check
    bool arming = false;        // an arming job is queued or running for it
    double armAt = 0;           // last weapon check, so a lost gun is replaced without probing every regroup
    double unarmedLogAt = 0;    // last "no gun, not chasing" line, once per guard per 30 s
    Handle meleeLogged;         // the target its one "melee engaged" line was written for
    // Gang pursuit is separate from g_foes: no foe cap, cleanup, forget timer or order timeout applies to it.
    Handle pursue;                 // gang or hostile ped this guard is chasing or fighting
    int pursueKind = 0;            // 1 gang, 2 hostile; hostiles are assigned first
    int pursuePhase = 0;           // 1 chase, 2 fight (combat task issued)
    double pursueAt = 0;           // startedAt: assigned here; chase timeout only
    double pursueProgressAt = 0;   // last time the guard got closer (chase only)
    double pursueLogAt = 0;        // one start/end line per guard per 5 s
    double pursueFightAt = 0;      // when the combat task was issued, for the 2 s retry / 6 s no-combat check
    bool pursueRetried = false;    // one retry only
    bool pursueProvoked = false;   // target was made to fight back (for bg trace)
    float pursueLastDist = 0;      // guard-to-target distance at pursueProgressAt
    int pursueHp = 0;              // target health at the last pursuit tick, for engagement proof
    double pursueHurtAt = 0;       // last time that health dropped (keeps a shooting fight from ending "no combat")
    enum class Station { None, Wait, Patrol };
    Station station = Station::None;  // what it does while you are inside
    Vec3 post;                        // entrance (wait) or current patrol point; also the leash centre
    int wp = 0;                       // current patrol point, 0..3
    float wpDist = 0;                 // distance to that point when it was assigned, to spot progress
    double wpAt = 0;                  // last time it made progress towards the point
    double stationAt = 0;             // last station task (also throttles re-issuing it)
    double stationLogAt = 0;          // one post/wp line per guard per 5 s
    // Climb / vault stall fallback. Episode = one stuck episode; it resets when the guard moves or reaches its goal.
    double climbAt = 0;               // last climb/straight attempt
    double climbEpisodeAt = 0;        // first attempt in this episode
    double climbLogAt = 0;            // one bg path line per guard per 5 s
    double climbApplyAt = 0;          // last capability re-apply in regroup
    int climbTries = 0;               // attempts in this episode
    bool climbGivenUp = false;        // this episode has used its tries/time
    bool climbGiveupPending = false;  // a give-up line waiting for the 5 s log gap
    Vec3 climbFrom;                   // guard position when the episode started
    float climbGoalDist = 0;          // distance to its goal when the episode started
    wd::ShapeResult climbProbe;       // last raw LOS probe, for lab bg path
    double climbProbeAt = 0;
};
std::vector<Guard> g_guards;

// Everyone the squad is fighting. A ped becomes a foe by fighting or hurting you or a guard, or by being
// shot at by you; it stays one until dead, gone, out of range, or calm for kForget seconds.
struct Foe {
    Handle ped;
    double seen = 0;
    bool ordered = false;  // Attack Aimed Target: everyone's priority until it ages out
    double orderedAt = 0;  // when that order was given
    bool direct = false;   // attacking or hurting you/your guards: preempts any pursuit of a different ped
};
std::vector<Foe> g_foes;
constexpr double kForget = 8.0;
// An order must not pin the squad forever: after this long, even a priority target is dropped.
constexpr double kOrderTimeout = 45.0;
int g_preset = 0, g_weapon = kDefaultWeaponSet, g_weaponChoice = kDefaultWeaponSet, g_health = 1, g_count = 2;  // weapon: set index, or kWeaponNone
bool g_defend = true, g_assist = true, g_rideAlong = true, g_keepUp = true, g_hold = false;
bool g_espAssault = false;  // Auto-attack Ped ESP Hostiles; off unless the menu turns it on
bool g_gangPursue = false;    // Pursue Gang Peds: off unless the menu turns it on
bool g_hostilePursue = false; // Pursue Hostiles: off unless the menu turns it on
int g_gangTargets = 0;      // 0: all gang peds, 1: hostile/shooting/fighting a guard only
int g_gangPoint = kMax;     // how many guards may chase gang peds; real threats always win
int g_gangRadius = 80;      // clamped to 25 .. visuals::pedEspRange() when used
Handle g_leader;
double g_nextThink = 0, g_nextRegroup = 0, g_nextRegister = 0;
bool g_loaded = false, g_dirty = false;  // dirty: the guard list changed, refresh the open menu (UI fiber)
int g_pending = 0;  // hires queued on the worker fiber, not created yet
bool g_trace = false;     // lab bg trace on: what each guard does in a fight, in ViceHook.log every 2 s
double g_nextTrace = 0;
double g_nextEspLog = 0;  // Ped ESP assault engagement log: at most once per 10 s
bool g_espWasOn = false;  // rising edge of the option/feed, for the first engagement line

int g_climb = 0;              // Climb & Vault: 0 off (default), 1 on
int g_drop = 0;               // deliberate drop height, 0..3 m; 0 never drops
bool g_avoidWater = true;     // refuse climb attempts near or into water
int g_climbGiveup = 4;        // seconds before a stuck episode gives up, 2..10
int g_station = 0;            // When You Go Inside: 0 off, 1 wait outside, 2 patrol
int g_stationMode = 0;        // mode the current stationing was applied with; a real change re-applies posts
int g_stationPatrol = 2;      // how many of the squad walk the ring; 0: everybody waits
int g_stationRadius = 6;      // patrol ring radius, 2..15 m
int g_stationLeash = 25;      // defended radius around a post, 10..60 m
bool g_stationed = false;     // any guard is currently stationed (all exemptions use this)
bool g_stationVisit = false;  // you are inside and this visit is eligible for stationing
bool g_stationSkipVisit = false;  // teleported in: no entrance, skip this visit
Vec3 g_entrance;              // last outdoor sample, ground-projected (heading kept in the ring sample)
float g_entranceHeading = 0.f;
bool g_haveEntrance = false;
Vec3 g_patrol[4];
bool g_patrolOk[4] = {};
bool g_inside = false, g_insideJump = false;  // hysteresis verdict and the teleport tick
Handle g_stationPlayer;                        // the ped stationing was started for
int g_insidePos = 0, g_insideNeg = 0, g_insideId = 0, g_insideIdStreak = 0, g_insideIdActive = 0;
Vec3 g_lastPos;
bool g_haveLastPos = false;
double g_nextInsideSample = 0, g_nextInsideLog = 0, g_stationClearAt = 0, g_nextRingLog = 0;  // clearAt gates Keep Up after exiting
struct InsideSample {
    Vec3 p;
    bool in = false;
    float heading = 0.f;
    double t = 0;
};
std::vector<InsideSample> g_insideSamples;

int clampi(int v, int lo, int hi) { return std::max(lo, std::min(v, hi)); }
int gangRadius() { return clampi(g_gangRadius, 25, std::max(25, visuals::pedEspRange())); }

// The game's police relationship group (GTA V's name, the same hash in this game). A ped made in it is a police
// model, and a police model can't be a bodyguard (research/bodyguards/POLICE.md): the game won't let it fight
// police, and when the police come for you it goes after you, whatever group, law flags or combat profile it is
// given. Kerosene doesn't hire or recruit one.
uint32_t copSide() {
    static const uint32_t h = util::joaat("COP");
    return h;
}

std::string ref(const Handle& e) { return util::fmt("%016llX:%016llX", (unsigned long long)e.a, (unsigned long long)e.b); }

// Recent pursuit refusals. Each target keeps one entry with a failure count shared by the squad: the first failure
// cools that guard for 30 s, the second makes it squad-wide for 90 s, the third and later for 300 s.
struct PursueMemo {
    Handle target;
    Handle guard;       // the guard that first failed; ignored once squad is set
    double until = 0;
    double lastFailure = 0;  // the last failure in this episode; close failures are one episode, not seven
    int failures = 0;
    int kind = 0;
    bool squad = false;
    bool logged = false;  // the one skip line for this cooldown was already written
};
PursueMemo g_pursueMemo[kPursueMemo];

void clearPursueMemo() {
    for (PursueMemo& m : g_pursueMemo) m = PursueMemo{};
}

PursueMemo* coolingMemo(const Handle& target, const Handle& guard, double now) {
    PursueMemo* best = nullptr;
    for (PursueMemo& m : g_pursueMemo)
        if (m.until > now && m.target == target && (m.squad || m.guard == guard))
            if (!best || m.until > best->until) best = &m;
    return best;
}

void rememberPursuit(const Handle& target, const Handle& guard, double now, bool squadWide, int kind) {
    PursueMemo* carry = nullptr;
    for (PursueMemo& m : g_pursueMemo)
        if (m.target == target && (!carry || m.until > carry->until)) carry = &m;
    PursueMemo* slot = carry;
    if (!slot) {
        slot = &g_pursueMemo[0];
        for (PursueMemo& m : g_pursueMemo) {
            if (m.until <= now) { slot = &m; break; }
            if (m.until < slot->until) slot = &m;
        }
    }
    // Seven guards can all fail the same target within a few seconds. That is one bad episode, not seven.
    const bool burst = carry && now - carry->lastFailure <= 15.0;
    int failures = carry ? carry->failures : 0;
    if (!burst) {
        // A target retried much later starts fresh at 30 s instead of inheriting a stale 300 s blackout.
        if (carry && carry->until < now - 60.0) failures = 0;
        ++failures;
    }
    const bool squad = squadWide || failures >= 2;
    double cooldown = failures >= 3 ? kPursueCooldown3 : failures == 2 ? kPursueCooldown2 : kPursueCooldown;
    if (kind == kPursueKindGang && squad) cooldown = std::min(cooldown, 90.0);  // gangs never get the 300 s tier
    slot->target = target;
    slot->guard = guard;
    slot->until = now + cooldown;
    slot->lastFailure = now;
    slot->failures = failures;
    slot->kind = kind;
    slot->squad = squad;
    slot->logged = false;
}

void save() {
    g_dirty = true;
    std::string v;
    for (const Guard& g : g_guards) {
        if (g.deadAt != 0) continue;  // a body waiting for cleanup is not a squad member on reload
        v += (v.empty() ? "" : ",") + ref(g.ped);
    }
    util::Ini ini;
    ini.load(util::dataDir() + L"state.ini");
    ini.set("bodyguards", v);
    ini.set("bg_esp_hostiles", g_espAssault ? "1" : "0");
    ini.set("bg_gang_pursue", g_gangPursue ? "1" : "0");
    ini.set("bg_hostile_pursue", g_hostilePursue ? "1" : "0");
    ini.set("bg_gang_targets", util::fmt("%d", g_gangTargets));
    ini.set("bg_gang_point", util::fmt("%d", g_gangPoint));
    ini.set("bg_gang_radius", util::fmt("%d", g_gangRadius));
    ini.set("bg_spacing", util::fmt("%d", g_spacing));
    ini.set("bg_weapon", util::fmt("%d", g_weapon));
    ini.set("bg_climb", util::fmt("%d", g_climb));
    ini.set("bg_drop", util::fmt("%d", g_drop));
    ini.set("bg_avoid_water", util::fmt("%d", g_avoidWater ? 1 : 0));
    ini.set("bg_climb_giveup", util::fmt("%d", g_climbGiveup));
    ini.set("bg_station", util::fmt("%d", g_station));
    ini.set("bg_station_patrol", util::fmt("%d", g_stationPatrol));
    ini.set("bg_station_radius", util::fmt("%d", g_stationRadius));
    ini.set("bg_station_leash", util::fmt("%d", g_stationLeash));
    ini.save(util::dataDir() + L"state.ini", "# Aerosine runtime state (used to recover after a hot reload)\n");
}

bool isGuard(const Handle& e) {
    for (const Guard& g : g_guards) if (g.ped == e) return true;
    return false;
}

// A foe still assigned to a live guard. Keeps an ordered target in the list while that guard is
// actually after it, even if the game stops reporting it as hostile for a moment.
bool isSquadTarget(const Handle& p) {
    for (const Guard& g : g_guards)
        if (g.deadAt == 0 && g.target == p) return true;
    return false;
}

int alive() {
    int n = 0;
    for (const Guard& g : g_guards) n += g.deadAt == 0 ? 1 : 0;
    return n;
}

Vec3 slotPos(const Handle& around, int slot) {
    const Vec3 o = slotOffset(slot);
    Vec3 p = ent::offset(around, o.x, o.y, 0.f);
    float z;
    if (wd::groundZ(p, &z) && std::fabs(z - p.z) < 2.5f) p.z = z;  // not a roof above you
    return p;
}

int maxHealth() { return g_health == 2 ? 800 : g_health == 1 ? 400 : 200; }

// No fear. They ignore the game's fear and shock events and run only our tasks: follow, or fight;
// the watchdog spots threats for them.
void harden(const Handle& p) {
    pd::ignoreEvents(p);
    pd::setAim(p, 100, 400);
    cb::apply(p, standAndFight());
    pd::resistKnockdown(p);
}

// Bullets must not knock an invincible guard around. Re-applied every tick: a burst of fire clears it.
void brace(const Handle& p) {
    pd::ignoreEvents(p);
    const bool god = g_health == 3;
    ent::setInvincible(p, god);
    pd::setRagdoll(p, !god);
}

// What makes a ped ours rather than the game's, re-applied every couple of seconds (game scripts reset peds):
//  * no law role. Police, SWAT, coast guard and security models carry law flags from their model, and with them
//    the game's law system runs the ped over our tasks: it won't fight for you, and it goes after you when you're
//    wanted or commit a crime near it. Cleared, it's a plain armed ped like a gang member;
//  * on your side, and kept there: the game puts a ped back in its model's own group (COP, SECURITY ...) now and
//    then, so that becomes your group too;
//  * nobody on your side can hurt it: you hitting it (a punch, a stray shot, your car) or a guard's crossfire used
//    to set it, and the rest of the squad with it, against you. Now there is nothing to answer.
// side 0: no player ped this frame, leave the sides alone.
void makeOurs(const Handle& p, uint32_t side) {
    pd::stripLaw(p);
    if (!side) return;
    pd::setSide(p, side);
    pd::setHomeSide(p, side);
    ent::shieldFrom(p, side);
}

// Everything that makes a ped one of yours. No waits: callable from either fiber.
void applyClimb(const Handle& p) {
    if (!ent::exists(p)) return;
    ent::setCanClimb(p, g_climb != 0);
    ent::setCanAutoVault(p, g_climb != 0);
}

void applyClimbAll() {
    for (const Guard& g : g_guards)
        if (g.deadAt == 0 && ent::exists(g.ped)) applyClimb(g.ped);
}

Guard* guardOf(const Handle& p) {
    for (Guard& g : g_guards)
        if (g.ped == p) return &g;
    return nullptr;
}

// ---- Weapons ---------------------------------------------------------------------------------------------------
// What a guard carries (atatotata's #90, reworked): one of four loadouts, Melee, or Own Weapons. The game's own
// loadouts (_GIVE_WEAPON_COLLECTION_TO_PED, LOADOUT_CHEAT_*) give a story character their weapons but give an NPC
// nothing: checked in game on 1.0.2.1 (2026-12-18), every loadout, every guard. So each loadout here is weapons from the
// game's item catalog (weapons_catalog.inc), given one by one the way the Weapons page gives them, after the guns the
// guard's model was made with come off: a loadout is what it carries, not an addition. The first one that lands goes in
// its hands. A character carries 2 long guns, 2 handguns and 1 melee weapon. Gives wait, so arming runs on the worker
// fiber; the game fiber only posts it. What it carries afterwards is kept as its kit, for the lost-weapon check.
constexpr uint32_t kLoadouts[4][3] = {
    {0xF238661Cu /* Moreland 850 pump shotgun */, 0x5875B5DCu /* Klose K17 */, 0},                       // Basic
    {0x63900E61u /* Duke Mustang .357 */, 0xB0942FB7u /* Hawk & Little .38 */, 0},                         // Gunslinger
    {0x5DD5E66Du /* Kozlov KZ-59 */, 0x8A47693Cu /* Goodwin Comshot 12 */, 0x29EB8AE0u /* Kalinga .50 */},  // Heavy
    {0xEDDA1BF8u /* Vom Feuer VF5C */, 0xA0F6D6A7u /* Scorpio Nipper .38 */, 0},                           // Stealth
};
constexpr uint32_t kFallbackGuns[] = {0x5875B5DCu /* Klose K17 */, 0x42A2194Au /* Schlamm DW-9 */};
constexpr uint32_t kMeleeWeapons[] = {0xED6E6008u /* Machete */, 0x29E48687u /* Baseball Bat */};
constexpr uint32_t kUnarmed = 0x5595784Fu;

int weaponSet() {
    const int sets = std::min(pd::weaponSetCount(), 4);
    if (g_weapon == kWeaponMelee) return kWeaponMelee;
    if (g_weapon == kWeaponNone || sets <= 0) return kWeaponNone;
    return (g_weapon >= 0 && g_weapon < sets) ? g_weapon : std::min(kDefaultWeaponSet, sets - 1);
}

const char* weaponName(int choice) {
    return choice == kWeaponMelee ? "Melee" : choice == kWeaponNone ? "Own Weapons" : pd::weaponSetNames()[choice];
}

std::string hashes(const std::vector<uint32_t>& ws) {
    std::string s;
    for (uint32_t w : ws) s += util::fmt("%s%08X", s.empty() ? "" : " ", w);
    return s.empty() ? "none" : s;
}

// Worker fiber only. Arms p with the chosen loadout and returns what it carries of it afterwards.
std::vector<uint32_t> armWith(const Handle& p, int choice) {
    std::vector<uint32_t> kit;
    if (!p.valid() || !ent::exists(p) || pd::isDown(p)) return kit;
    if (choice == kWeaponNone) {
        bool gun = false;
        for (uint32_t w : wp::carried(p)) {
            if (wp::isGun(w)) gun = true;
            if (wp::isGun(w) || wp::isMelee(w)) kit.push_back(w);
        }
        if (gun) {
            util::log("bodyguards: %s armed: Own Weapons %s", ref(p).c_str(), hashes(kit).c_str());
            return kit;
        }
        kit.clear();
        choice = kDefaultWeaponSet;
        util::log("bodyguards: %s Own Weapons: no gun, giving the %s loadout", ref(p).c_str(), weaponName(choice));
    }
    if (!wp::clearGuns(p)) util::log("bodyguards: %s: some of its own guns stayed on", ref(p).c_str());
    if (choice == kWeaponMelee) {
        for (uint32_t w : kMeleeWeapons)
            if (wp::carries(p, w) || wp::give(p, w)) { kit.push_back(w); break; }
    } else {
        for (uint32_t w : kLoadouts[choice]) {
            if (!w) continue;
            if (wp::carries(p, w) || wp::give(p, w)) kit.push_back(w);
            else util::log("bodyguards: %s: %08X of the %s loadout didn't land", ref(p).c_str(), w, weaponName(choice));
        }
        if (kit.empty()) {
            for (uint32_t w : kFallbackGuns)
                if (wp::carries(p, w) || wp::give(p, w)) kit.push_back(w);
            util::log("bodyguards: %s the %s loadout didn't land: %s given instead", ref(p).c_str(), weaponName(choice),
                      hashes(kit).c_str());
        }
    }
    if (!kit.empty() && !wp::equip(p, kit[0]))
        util::log("bodyguards: %s: the game didn't put %08X in its hands", ref(p).c_str(), kit[0]);
    util::log("bodyguards: %s armed: %s %s, holding %08X", ref(p).c_str(), weaponName(choice), hashes(kit).c_str(),
              wp::held(p));
    return kit;
}

// The worker fiber's arming of one guard, with the choice as it is when the gives are done: Weapons changed while they
// waited is put on straight after (a few presses through the list end on the last one, once).
void armOne(const Handle& p) {
    for (int pass = 0; pass < 3 && guardOf(p); ++pass) {
        const int choice = weaponSet();
        std::vector<uint32_t> kit = armWith(p, choice);
        Guard* g = guardOf(p);
        if (!g) return;
        g->kit = std::move(kit);
        g->armAt = util::now();
        if (weaponSet() == choice) break;
    }
    if (Guard* g = guardOf(p)) g->arming = false;
}

// Arms these guards on the worker fiber, one after another. A guard is looked up again after its gives (they wait, and
// the squad can change meanwhile): no reference into g_guards is held across a wait.
void armAsync(const std::vector<Handle>& peds, const char* label) {
    std::vector<Handle> todo;  // a guard already queued or being armed picks up the latest choice itself (armOne)
    for (const Handle& p : peds)
        if (Guard* g = guardOf(p))
            if (!g->arming) {
                g->arming = true;
                todo.push_back(p);
            }
    if (todo.empty()) return;
    if (!jobs::post(label, [todo] {
            for (const Handle& p : todo) armOne(p);
        })) {
        for (const Handle& p : todo)
            if (Guard* g = guardOf(p)) g->arming = false;
        util::log("bodyguards: arming not queued: the job queue is full");
    }
}

void armAll(const char* label) {
    std::vector<Handle> peds;
    for (const Guard& g : g_guards)
        if (g.deadAt == 0 && ent::exists(g.ped)) peds.push_back(g.ped);
    armAsync(peds, label);
}

void requestArm(Guard& g) {
    if (!g.arming) armAsync({g.ped}, "Arming a bodyguard");
}

// Something to fight with: a weapon in its hands, or one of its kit on its body (a combat task draws it).
bool armed(const Guard& g) {
    const uint32_t h = wp::held(g.ped);
    if (h && h != kUnarmed) return true;
    for (uint32_t w : g.kit)
        if (wp::carries(g.ped, w)) return true;
    return false;
}

// A melee guard has to walk up to its target to hit it.
bool meleeFighter(const Guard& g) {
    return (weaponSet() == kWeaponMelee && !g.kit.empty()) || wp::isMelee(wp::held(g.ped));
}

// Every 5 s: is the kit still on its body? Only a loadout that is really gone is given again; a guard whose arming
// left nothing (the log says so) isn't re-armed every 5 s.
void watchKit(Guard& g, double now) {
    if (g.arming || now - g.armAt <= 5.0) return;
    g.armAt = now;
    if (g.kit.empty()) return;
    for (uint32_t w : g.kit)
        if (wp::carries(g.ped, w)) return;
    util::log("bodyguards: %s lost its weapons (%s), arming again", ref(g.ped).c_str(), hashes(g.kit).c_str());
    requestArm(g);
}

void enlist(const Handle& p) {
    ent::keep(p);
    const Handle m = wd::player();
    makeOurs(p, pd::side(m));
    // The player's ped group. The game takes it away during a wanted chase (and won't make the player the
    // leader of a new one); guards then follow on our own task until it's back.
    const Handle group = pd::groupOf(m);
    if (!g_hold && group.valid()) {
        pd::joinGroup(p, group);
        // The game's own "catch up to the leader" teleport is the pop that looks like a respawn.
        pd::setGroupTeleport(p, group, false);
    } else {
        util::log("bodyguards: %s not put in the player's group: %s", ref(p).c_str(),
                  g_hold ? "hold position is on" : "no player ped group");
    }
    harden(p);
    ent::setHealth(p, maxHealth());
    brace(p);
    // A ped created into gunfire is already fleeing by the time we get the handle. Drop that task
    // before the watchdog gives them a real one, or the first thing they do is run.
    pd::clearTasks(p, true);
    applyClimb(p);
}

void applyHealth() {
    for (Guard& g : g_guards) {
        if (g.deadAt != 0 || !ent::exists(g.ped)) continue;
        ent::setHealth(g.ped, maxHealth());
        brace(g.ped);
    }
}

// The model to use for the n-th guard of a preset: its variants in turn, skipping ones the game rejects.
uint64_t presetModel(int preset, int n, std::string* name) {
    const Preset& pr = kPresets[preset];
    int count = 0;
    while (count < 3 && pr.models[count]) ++count;
    for (int k = 0; k < count; ++k) {
        const char* nm = pr.models[(n + k) % count];
        const uint64_t key = util::modelKey(nm);
        const models::Model* m = models::find(models::PEDS, key);
        if (m && m->state < 0) continue;
        *name = models::prettyName(nm);
        return key;
    }
    return 0;
}

int freeSeat(const Handle& v) {
    for (int s = 0; s < 8; ++s)
        if (engine::vehicle::seatFree(v, s)) return s;
    return -2;
}

bool seat(Guard& g, const Handle& v) {
    const int s = freeSeat(v);
    if (s < 0 || !pd::putInVehicle(g.ped, v, s)) return false;
    g.ride = v;
    return true;
}

void fight(Guard& g, const Handle& t, double now, bool clear, bool pursuing = false) {
    // Clearing every tick, which a stuck flee flag used to do under heavy fire, snaps the ped to idle
    // and back: they stand in place and twitch. Clear only on a direct order.
    if (clear) pd::clearTasks(g.ped, true);
    g.target = t;
    g.followPace = 0;
    g.taskedAt = now;
    g.regrouping = false;
    pd::fight(g.ped, t);
    const bool melee = meleeFighter(g);
    if (melee && !(g.meleeLogged == t)) {
        g.meleeLogged = t;  // one line per target: this runs on every regroup tick while the fight lasts
        util::log("bodyguards: %s melee engaged %s at %.1f m", ref(g.ped).c_str(), ref(t).c_str(),
                  engine::dist(ent::position(g.ped), ent::position(t)));
    }
    // A melee guard has to walk up to its target to hit it, so a direct foe gets the chase profile too.
    cb::apply(g.ped, (pursuing || melee) ? chaseFight() : standAndFight());  // task loads its own profile; put ours back
}

// refresh: this ped is hostile right now, so the forget-timer starts over. A ped only "in combat" because
// our guards are shooting them is recorded once and then ages out, so a downed body doesn't pin the squad.
void markFoe(const Handle& p, double now, bool ordered = false, bool refresh = true, bool direct = false) {
    for (Foe& f : g_foes)
        if (f.ped == p) {
            if (refresh) f.seen = now;
            if (ordered) {
                if (!f.ordered || refresh) f.orderedAt = now;
                f.ordered = true;
            }
            if (direct) f.direct = true;  // never downgrade an actual attack to a mere pursuit target
            return;
        }
    g_foes.push_back({p, now, ordered, ordered ? now : 0.0, direct});
}

bool isDirectFoe(const Handle& p) {
    for (const Foe& f : g_foes)
        if (f.ped == p) return f.direct;
    return false;
}

bool isFoe(const Handle& p) {
    for (const Foe& f : g_foes) if (f.ped == p) return true;
    return false;
}

// Who is with you. Someone in your ped group (another script's bodyguards, a second copy of Kerosene's squad) is
// never a foe. Someone in your relationship group (your story partner) is not one for shooting or for fighting
// a guard, only for actually fighting or hurting you or a guard. Asked only of peds about to be marked.
struct YourSide {
    Handle me, group;
    uint32_t side = 0;
    YourSide() : me(wd::player()), group(pd::groupOf(me)), side(pd::side(me)) {}
    bool inGroup(const Handle& p) const { return group.valid() && pd::inGroup(p, group); }
    bool with(const Handle& p) const { return (side != 0 && pd::side(p) == side) || inGroup(p); }
};

// A ped fighting one of ours is a target even if the ESP's "fighting you" test never fired: in this build the
// same relationship side can be reported for both, so side is deliberately not used as an ally filter here.
// Up to one game call per live guard, so each ped's answer is kept for a tenth of a second: the ESP feed, pursuit and
// the Targets & Pursuit page all ask about the same peds.
bool inCombatWithSquad(const Handle& p) {
    struct Answer { Handle ped; bool yes; };
    static std::vector<Answer> s_answers;
    static double s_at = -1;
    const double now = util::now();
    if (now - s_at > 0.1 || now < s_at) {
        s_answers.clear();
        s_at = now;
    }
    for (const Answer& a : s_answers)
        if (a.ped == p) return a.yes;
    bool yes = false;
    for (const Guard& g : g_guards) {
        if (g.deadAt != 0 || !ent::exists(g.ped)) continue;
        if (pd::inCombatWith(p, g.ped)) { yes = true; break; }
    }
    if (s_answers.size() < 128) s_answers.push_back({p, yes});
    return yes;
}

// Auto-attack Ped ESP Hostiles: a ped Ped ESP marks hostile, one shooting, or one fighting a guard is a foe like any
// other (it isn't an order: an Attack Aimed Target order and anyone attacking you still come first). Up to 12 new ones
// a look and 24 foes in all; one still hostile has its forget timer started over, so it's dropped kForget seconds
// after Ped ESP stops seeing it as one. Counts are logged even when the caps stop new ones.
void markEspHostiles(double now) {
    const YourSide yours;
    int peds = 0, eligible = 0, hostile = 0, shooting = 0, squad = 0;
    int known = 0, groupSkips = 0, downSkips = 0, added = 0;
    visuals::forPeds([&](const visuals::PedFlags& h) {
        ++peds;
        const Handle p = h.h;
        if (h.dead || !p.valid() || p == yours.me || !ent::exists(p) || pd::isDown(p)) {
            ++downSkips;
            return;
        }
        if (h.d > kThreatRadius * 1.5f) return;  // scanFoes drops a foe that far at once: no add-and-drop every tick
        if (isGuard(p) || yours.inGroup(p)) {
            ++groupSkips;
            return;
        }
        const bool bySquad = !h.hostile && !h.shooting && inCombatWithSquad(p);
        if (!h.hostile && !h.shooting && !bySquad) return;
        ++eligible;
        hostile += h.hostile ? 1 : 0;
        shooting += h.shooting ? 1 : 0;
        squad += bySquad ? 1 : 0;
        if (isFoe(p)) {
            markFoe(p, now);
            ++known;
            return;
        }
        if (added >= 12 || g_foes.size() >= 24) return;
        markFoe(p, now);
        ++added;
    });
    if ((added > 0 || !g_espWasOn) && now >= g_nextEspLog) {
        util::log("bodyguards: esp hostiles: peds %d eligible %d (hostile %d, shooting %d, squad %d) known %d skip: inGroup %d down %d added %d (range %d m)",
                  peds, eligible, hostile, shooting, squad, known, groupSkips, downSkips, added, visuals::pedEspRange());
        g_nextEspLog = now + 10.0;
    }
    g_espWasOn = true;
}

// Pursuit reads the same ESP snapshot as the ESP hostiles option, but its targets have their own per-guard
// state and give-up rules: no 105 m foe cleanup, 8/45 s expiry, 24-foe cap or stand-still combat profile applies.
struct PursuitCand { Handle ped; float d; int kind; };
const char* pursueKindName(int kind) { return kind == kPursueKindHostile ? "hostile" : "gang"; }
const char* pursuePhaseName(int phase) { return phase == 2 ? "fight" : "chase"; }

void collectPursuitCands(std::vector<PursuitCand>& out) {
    out.clear();
    if ((!g_gangPursue && !g_hostilePursue) || g_hold || g_stationed || wd::wantedLevel() >= 3 ||
        !visuals::pedEspOn()) return;
    const Handle me = wd::player();
    const Handle group = pd::groupOf(me);
    const Vec3 here = ent::position(me);
    const bool squadOnFoot = !wd::playerVehicle().valid();
    const int radius = gangRadius();
    const auto add = [&](const Handle& p, float d, int kind) {
        if (int(out.size()) >= kMax || d > float(radius)) return;
        if (!p.valid() || !ent::exists(p) || p == me || isGuard(p) || pd::isDown(p)) return;
        if (group.valid() && pd::inGroup(p, group)) return;
        if (squadOnFoot && pd::inAnyVehicle(p)) return;  // a guard on foot cannot chase a car
        for (PursuitCand& c : out)
            if (c.ped == p) { c.kind = std::max(c.kind, kind); return; }
        out.push_back({p, d, kind});
    };
    if (g_hostilePursue) {
        visuals::forPeds([&](const visuals::PedFlags& f) {
            if (f.dead) return;
            Handle p = f.h;
            if (f.hostile || f.shooting || inCombatWithSquad(p)) add(p, f.d, kPursueKindHostile);
        });
        for (const Foe& f : g_foes)
            add(f.ped, engine::dist(ent::position(f.ped), here), kPursueKindHostile);
    }
    if (g_gangPursue) {
        visuals::forPeds([&](const visuals::PedFlags& f) {
            if (f.dead || f.cat != visuals::kPedCatGang) return;
            Handle p = f.h;
            if (g_gangTargets == 1 && !(f.hostile || f.shooting || inCombatWithSquad(p))) return;
            add(p, f.d, kPursueKindGang);
        });
    }
    // Hostiles first: a hostile or an existing foe is a better pursuit than a peaceful gang member.
    std::sort(out.begin(), out.end(), [](const PursuitCand& a, const PursuitCand& b) {
        if (a.kind != b.kind) return a.kind > b.kind;
        return a.d < b.d;
    });
}

// Fixed memo: make one neutral target fight back per 5 s, no matter how many guards surround it.
Handle g_provokeTargets[kProvokeMemo];
double g_provokeAt[kProvokeMemo] = {};

bool provokeTarget(const Handle& p, const Handle& guard, double now) {
    int slot = -1, oldest = 0;
    for (int i = 0; i < kProvokeMemo; ++i) {
        if (g_provokeTargets[i] == p) { slot = i; break; }
        if (g_provokeAt[i] < g_provokeAt[oldest]) oldest = i;
    }
    if (slot < 0) { slot = oldest; g_provokeTargets[slot] = p; g_provokeAt[slot] = 0; }
    if (now - g_provokeAt[slot] < 5.0) return false;
    pd::registerTarget(guard, p);
    pd::fight(p, guard);  // existing wrapper: TASK_COMBAT_PED on the target, toward the nearest guard
    g_provokeAt[slot] = now;
    return true;
}

void endPursuit(Guard& g, const char* reason, double now, bool keepTarget = false) {
    if (!g.pursue.valid()) return;
    bool logEnd = now - g.pursueLogAt >= kPursueLogGap;
    if (std::strcmp(reason, "target down") == 0) {
        // One target going down ends every pursuing guard's episode in the same tick; log it once per target.
        static Handle lastTarget;
        static double lastAt = 0;
        if (lastTarget == g.pursue && now - lastAt < 1.0) logEnd = false;
        else { lastTarget = g.pursue; lastAt = now; }
    }
    if (logEnd) {
        util::log("bodyguards: pursue end %s: %s", g.name.c_str(), reason);
        g.pursueLogAt = now;
    }
    if (std::strcmp(reason, "no combat") == 0 || std::strcmp(reason, "stalled") == 0)
        rememberPursuit(g.pursue, g.ped, now, false, g.pursueKind);  // guard first, squad after a second failure
    else if (std::strcmp(reason, "vehicle") == 0 || std::strcmp(reason, "range") == 0 ||
             std::strcmp(reason, "timeout") == 0)
        rememberPursuit(g.pursue, g.ped, now, true, g.pursueKind);  // no guard should try a car, a far target or a timed-out chase
    g.pursue = Handle{};
    if (!keepTarget) g.target = Handle{};  // a real threat keeps its own combat target below
    g.taskedAt = 0;
    g.followPace = 0;
    g.pursueKind = 0;
    g.pursuePhase = 0;
    g.pursueFightAt = 0;
    g.pursueRetried = false;
    g.pursueProvoked = false;
    g.pursueLastDist = 0;
    g.pursueHp = 0;
    g.pursueHurtAt = 0;
}

bool beginPursuit(Guard& g, const PursuitCand& c, double now) {
    if (PursueMemo* m = coolingMemo(c.ped, g.ped, now)) {
        if (!m->logged) {  // one line per target per cooldown, not per guard per tick
            util::log("bodyguards: pursue skip %s: cooldown %ds (%d failures, %s)", ref(c.ped).c_str(),
                      int(m->until - now + 0.5), m->failures, m->squad ? "squad" : "guard");
            m->logged = true;
        }
        return false;
    }
    g.pursue = c.ped;
    g.target = Handle{};
    g.pursueKind = c.kind;
    g.pursuePhase = 1;
    g.pursueAt = now;
    g.pursueProgressAt = now;
    g.pursueFightAt = 0;
    g.pursueRetried = false;
    g.pursueProvoked = false;
    g.pursueLastDist = engine::dist(ent::position(c.ped), ent::position(g.ped));
    g.pursueHp = ent::exists(c.ped) ? ent::health(c.ped) : 0;
    g.pursueHurtAt = 0;
    g.taskedAt = 0;
    g.followPace = 0;
    // A guard can be re-begun in the same tick (end -> begin), and two guards can share a display name.
    // Remember the actual guard handle + target briefly so one episode writes one start line.
    struct Echo { Handle guard, target; double at; };
    static Echo echoes[8];
    static int nextEcho = 0;
    bool echo = false;
    for (const Echo& e : echoes)
        if (e.guard == g.ped && e.target == c.ped && now - e.at < 0.05) { echo = true; break; }
    if (!echo && now - g.pursueLogAt >= kPursueLogGap) {
        util::log("bodyguards: pursue %s (%s) -> %s (%s, %.0f m)", g.name.c_str(), ref(g.ped).c_str(),
                  ref(c.ped).c_str(), pursueKindName(c.kind), c.d);
        echoes[nextEcho] = Echo{g.ped, c.ped, now};
        nextEcho = (nextEcho + 1) % 8;
    }
    g.pursueLogAt = now;  // also stops a second start line for the same attempt
    return true;
}

// One guarded attempt to get a stalled guard over/around what is blocking it. Returns true when it issued a
// climb or a straight go-to task, so the caller must not overwrite it with the normal follow refresh.
bool tryClimb(Guard& g, const Vec3& at, double now, const Vec3& goal, float goalDist, float pace,
              const Handle& gv) {
    if (g_climb == 0) return false;
    if (g_stationed || g.station != Guard::Station::None) return false;  // station has its own patrol
    if (gv.valid() || g.ride.valid() || pd::inAnyVehicle(g.ped)) return false;
    if (pd::isRagdoll(g.ped) || pd::isFalling(g.ped) || pd::isDown(g.ped)) return false;
    if (goalDist <= 0.1f) return false;

    // Water/drop guard: the ground probe is false over water, and groundZ always probes from z=1000.
    float gz = 0.f;
    if (!wd::groundZ(at, &gz)) return false;
    const float drop = at.z - gz;
    if (drop > float(g_drop) + 0.05f) return false;
    const bool water = pd::inWater(g.ped) || pd::isSwimming(g.ped);
    if (g_avoidWater && water) return false;
    const float h = pd::heightAboveGround(g.ped);
    if (h < 0.f || h >= 1.2f) return false;

    // Episode: starts on the first attempt, restarts after the guard actually moves >1 m or reaches spaced(3)
    // of its goal. A guard that never moves keeps the same tries/give-up clock.
    const bool moved = g.climbEpisodeAt > 0 && engine::dist(at, g.climbFrom) > 1.0f;
    const bool reached = g.climbEpisodeAt > 0 && goalDist <= spaced(3.f);
    if (g.climbEpisodeAt == 0 || moved || reached) {
        g.climbEpisodeAt = now;
        g.climbTries = 0;
        g.climbGivenUp = false;
        g.climbGiveupPending = false;
        g.climbFrom = at;
        g.climbGoalDist = goalDist;
    }
    if (g.climbGivenUp) {
        if (g.climbGiveupPending && now - g.climbLogAt >= 5.0) {
            util::log("bg path: %s give up after %d tries (%.1f s) obstacle none", g.name.c_str(), g.climbTries,
                      now - g.climbEpisodeAt);
            g.climbLogAt = now;
            g.climbGiveupPending = false;
        }
        return false;
    }
    if (g.climbTries >= 3 || now - g.climbEpisodeAt >= double(g_climbGiveup)) {
        g.climbGivenUp = true;
        if (now - g.climbLogAt >= 5.0) {
            util::log("bg path: %s give up after %d tries (%.1f s) obstacle none", g.name.c_str(), g.climbTries,
                      now - g.climbEpisodeAt);
            g.climbLogAt = now;
        } else {
            g.climbGiveupPending = true;
        }
        return false;
    }
    if (g.climbAt > 0 && now - g.climbAt < 2.5) return false;

    // Chest-high LOS probe: only "hit within 2.5 m" is interpreted; the raw cells are kept for lab bg path.
    const Vec3 from{at.x, at.y, at.z + 1.0f}, to{goal.x, goal.y, goal.z + 1.0f};
    wd::ShapeResult probe;
    const bool answered = wd::losProbe(from, to, &probe, g.ped);
    g.climbProbe = probe;
    g.climbProbeAt = now;
    const bool obstacle = answered && probe.hit && probe.distance >= 0.f && probe.distance <= 2.5f;

    ++g.climbTries;
    g.climbAt = now;
    g.followPace = 0;
    g.taskedAt = now;
    bool issued = false;
    if (obstacle) {
        pd::faceCoord(g.ped, probe.point, 0);
        issued = pd::taskClimb(g.ped, false);
    }
    if (!issued) pd::goToCoord(g.ped, goal, pace, Handle{}, false, 0, 0.f);

    if (now - g.climbLogAt >= 5.0) {
        const std::string obs = obstacle ? util::fmt("%.1f", probe.distance) : "none";
        util::log("bg path: %s %s tries %d obstacle %s drop %.1f water %d", g.name.c_str(),
                  obstacle ? "climb" : "straight", g.climbTries, obs.c_str(), drop, water ? 1 : 0);
        g.climbLogAt = now;
    }
    return true;
}

// Chase until the target is close or shoots, then use a chase-capable combat profile. A neutral target is made
// to fight back once; the 2 s retry and 6 s no-combat check prove the task actually took.
void updatePursuit(Guard& g, bool preempting, double now, const Vec3& here, int radius, bool riding, const Handle& gv) {
    if (!g.pursue.valid()) return;
    const Handle p = g.pursue;
    const bool active = g.pursueKind == kPursueKindHostile ? g_hostilePursue : g_gangPursue;
    if (!active) return endPursuit(g, "off", now);
    if (g_hold) return endPursuit(g, "hold", now);
    if (g_stationed) return endPursuit(g, "station", now);
    if (wd::wantedLevel() >= 3) return endPursuit(g, "wanted", now);
    if (preempting) return endPursuit(g, "threat", now, true);
    if (!ent::exists(p)) return endPursuit(g, "gone", now);
    if (pd::isDown(p)) return endPursuit(g, "target down", now);
    const Handle group = pd::groupOf(wd::player());
    if (p == wd::player() || isGuard(p) || (group.valid() && pd::inGroup(p, group))) return endPursuit(g, "ally", now);
    const Vec3 tp = ent::position(p), at = ent::position(g.ped);
    const float pdist = engine::dist(tp, here);
    const float gd = engine::dist(at, tp);
    if (pdist > float(radius) * 1.5f) return endPursuit(g, "range", now);
    if (riding || (!gv.valid() && pd::inAnyVehicle(p))) return endPursuit(g, "vehicle", now);
    const bool squadEngaged = inCombatWithSquad(p);
    const int hp = ent::exists(p) ? ent::health(p) : 0;
    if (g.pursueHp > 0 && hp < g.pursueHp) {
        g.pursueHp = hp;
        g.pursueHurtAt = now;  // losing health proves the fight even when IS_PED_IN_COMBAT reads 0
    } else if (hp > g.pursueHp) g.pursueHp = hp;
    const bool targetHurt = g.pursueHurtAt != 0 && now - g.pursueHurtAt <= kPursueNoCombatAfter;
    const bool melee = meleeFighter(g);
    const float engageRange = melee ? 2.5f : float(kGangCombatRange);
    if (gd <= engageRange || pd::isShooting(p)) {
        g.pursuePhase = 2;
        const bool engaged = pd::inCombatWith(g.ped, p) || pd::isShooting(g.ped) || targetHurt;
        const bool quiet = g.target == p && now - g.taskedAt >= 6.0 && !engaged;
        const bool retry = !g.pursueRetried && g.pursueFightAt > 0 &&
                           now - g.pursueFightAt >= kPursueRetryAfter && !engaged;
        if (g.target != p || quiet || retry) {
            fight(g, p, now, false, true);  // chase-capable profile, not standAndFight()
            if (g.pursueFightAt == 0) g.pursueFightAt = now;
            if (retry) g.pursueRetried = true;
            if (!squadEngaged) g.pursueProvoked = provokeTarget(p, g.ped, now);
        }
        g.followPace = 0;
        // Once a combat task was issued, chase timeout/stall no longer apply: only the checks above and below.
        if (!engaged && g.pursueFightAt > 0 && now - g.pursueFightAt >= kPursueNoCombatAfter)
            return endPursuit(g, "no combat", now);
        return;
    }
    g.pursuePhase = 1;
    if (gd < g.pursueLastDist - 0.5f) {
        g.pursueLastDist = gd;
        g.pursueProgressAt = now;
    }
    if (now - g.pursueAt > kPursueTimeout) return endPursuit(g, "timeout", now);
    if (now - g.pursueProgressAt > kPursueStall) {
        const Vec3 pt = ent::position(p);
        if (tryClimb(g, ent::position(g.ped), now, pt, engine::dist(ent::position(g.ped), pt), 3.f, gv)) {
            g.pursueProgressAt = now;  // the climb/straight attempt is a new progress window
            return;
        }
        return endPursuit(g, "stalled", now);
    }
    // A zero offset settles at the task's stop distance beside the target; aim just in front so it closes in.
    // Melee must actually reach the target, so it stops much closer than a ranged guard. The pace is the fourth
    // argument (1 walk, 2 run, 3 sprint): melee used 0.8 there, which is a walk at best, so it never arrived.
    if (g.followPace != 3 || now - g.taskedAt > 1.0) {
        pd::follow(g.ped, p, Vec3{0.f, melee ? 0.5f : 1.5f, 0.f}, 3.f);
        g.followPace = 3;
        g.taskedAt = now;
    }
    g.target = Handle{};  // the chase task is not a combat target; g_foes.empty() handoff must not clear pursuit
}

int pursuingCount() {
    int n = 0;
    for (const Guard& g : g_guards) if (g.deadAt == 0 && g.pursue.valid()) ++n;
    return n;
}

// ---- When You Go Inside ---------------------------------------------------------------------------------
// Stationed guards have left the player's group, so none of the follow / regroup / Keep Up logic may touch them.
const char* stationName(Guard::Station s) {
    return s == Guard::Station::Patrol ? "patrol" : s == Guard::Station::Wait ? "wait" : "none";
}
int patrolCount() { return clampi(g_stationPatrol, 0, std::min(g_count, alive())); }

bool foeNearStation(const Handle& p) {
    if (!p.valid() || !ent::exists(p)) return false;
    const Vec3 at = ent::position(p);
    for (const Guard& g : g_guards)
        if (g.deadAt == 0 && g.station != Guard::Station::None &&
            engine::dist(at, g.post) <= float(g_stationLeash) * kStationLeashScale)
            return true;
    return false;
}

void buildPatrolRing(const Vec3& entrance, double now) {
    int dropped[4], nd = 0;
    float droppedZ[4] = {};
    for (int i = 0; i < 4; ++i) {
        // 0/90/180/270 around the door, in the player's frame as they walked in.
        const float a = g_entranceHeading + float(i) * 3.14159265358979323846f / 2.f;
        const Vec3 p{entrance.x + std::cos(a) * float(g_stationRadius),
                     entrance.y + std::sin(a) * float(g_stationRadius), entrance.z};
        float gz = 0.f;
        if (wd::groundZ(p, &gz) && std::fabs(gz - entrance.z) <= 3.f) {
            g_patrol[i] = Vec3{p.x, p.y, gz};
            g_patrolOk[i] = true;
        } else {
            g_patrolOk[i] = false;
            dropped[nd] = i;
            droppedZ[nd++] = gz;
        }
    }
    if (nd && now - g_nextRingLog >= 5.0) {
        util::log("bg station: patrol point %d dropped (ground %.1f vs door %.1f) at %.1f %.1f", dropped[0],
                  droppedZ[0], entrance.z, entrance.x, entrance.y);
        g_nextRingLog = now;
    }
}
int nextPatrolPoint(int from) {
    for (int k = 1; k <= 4; ++k) {
        const int i = (from + k) % 4;
        if (g_patrolOk[i]) return i;
    }
    return -1;
}

void issueStationTask(Guard& g, double now) {
    if (g.deadAt != 0 || !ent::exists(g.ped)) return;
    if (g.station == Guard::Station::Wait) {
        pd::standStill(g.ped);
        if (g_haveEntrance) pd::faceCoord(g.ped, g_entrance, 0);
    } else if (g.station == Guard::Station::Patrol) {
        if (!g_patrolOk[g.wp]) {
            const int next = nextPatrolPoint(g.wp);
            if (next >= 0) {
                g.wp = next;
                g.post = g_patrol[next];
                g.wpAt = now;
                g.wpDist = engine::dist(ent::position(g.ped), g.post);
            }
        }
        if (g_patrolOk[g.wp]) {
            if (!pd::goToCoord(g.ped, g.post, kPatrolSpeed, Handle{}, false, 0, 0.f)) pd::standStill(g.ped);
            g.wpAt = now;
            g.wpDist = engine::dist(ent::position(g.ped), g.post);
        } else {
            pd::standStill(g.ped);  // no usable ground at any patrol point: hold the door instead
            if (g_haveEntrance) pd::faceCoord(g.ped, g_entrance, 0);
        }
    }
    g.stationAt = now;
}

void captureEntrance(const Vec3& here, float heading, double now, bool jump) {
    g_stationVisit = true;
    if (jump) {
        // Teleport in: the last outdoor sample is wherever the game dropped us, not a door.
        g_stationSkipVisit = true;
        util::log("bg station: teleport in, no entrance (mode skipped)");
        return;
    }
    Vec3 p = here;
    bool found = false;
    for (int i = int(g_insideSamples.size()) - 1; i >= 0; --i) {
        if (!g_insideSamples[size_t(i)].in) {
            p = g_insideSamples[size_t(i)].p;
            heading = g_insideSamples[size_t(i)].heading;  // you walked in facing this way
            found = true;
            break;
        }
    }
    if (!found) {
        g_stationSkipVisit = true;
        util::log("bg station: no outdoor sample, mode skipped");
        return;
    }
    float gz = 0.f;
    if (wd::groundZ(p, &gz) && std::fabs(gz - p.z) < kStationRoofClearance) p.z = gz;  // reject a roof
    g_entrance = p;
    g_entranceHeading = heading;
    g_haveEntrance = true;
    g_stationSkipVisit = false;
}

bool stationGates(const Handle& veh, bool grounded) {
    return g_station != 0 && !veh.valid() && grounded && wd::wantedLevel() < 3 && g_haveEntrance &&
           !g_stationSkipVisit;
}

void enterStation(const Vec3& here, double now) {
    if (g_stationed || !stationGates(Handle{}, true)) return;
    g_stationMode = g_station;
    buildPatrolRing(g_entrance, now);
    const int limit = patrolCount();
    int slot = 0, nWait = 0, nPatrol = 0;
    for (Guard& g : g_guards) {
        if (g.deadAt != 0 || !ent::exists(g.ped)) continue;
        endPursuit(g, "station", now);
        pd::leaveGroup(g.ped);
        pd::clearTasks(g.ped, true);
        g.target = Handle{};
        g.followPace = 0;
        g.regrouping = g.stepping = false;
        g.lastDist = engine::dist(ent::position(g.ped), here);
        if (slot < limit) {
            g.station = Guard::Station::Patrol;
            int best = -1;
            float bestD = 0.f;
            for (int i = 0; i < 4; ++i) {
                if (!g_patrolOk[i]) continue;
                const float d = engine::dist2d(ent::position(g.ped), g_patrol[i]);
                if (best < 0 || d < bestD) { best = i; bestD = d; }
            }
            if (best >= 0) {
                g.wp = best;
                g.post = g_patrol[best];
                ++nPatrol;
            } else {
                g.station = Guard::Station::Wait;  // no ground for a ring: wait at the door
                g.post = g_entrance;
                ++nWait;
            }
        } else {
            g.station = Guard::Station::Wait;
            g.post = g_entrance;
            ++nWait;
        }
        issueStationTask(g, now);
        ++slot;
    }
    g_stationed = slot > 0;
    util::log("bg station: entrance %.1f %.1f %.1f, %d wait, %d patrol r %d", g_entrance.x, g_entrance.y,
              g_entrance.z, nWait, nPatrol, g_stationRadius);
}

// The user changed When You Go Inside while guards were posted. Keep the posts and the entrance: only the
// wait/patrol mix changes, so a mode flip never cancels a visit (and the entrance is not lost with it).
void reapplyStationMode(double now) {
    if (!g_stationed) return;
    buildPatrolRing(g_entrance, now);
    const int limit = g_station == 2 ? patrolCount() : 0;
    int slot = 0, n = 0;
    for (Guard& g : g_guards) {
        if (g.station == Guard::Station::None) continue;
        endPursuit(g, "station mode", now);
        if (slot < limit) {
            g.station = Guard::Station::Patrol;
            int best = -1;
            float bestD = 0.f;
            for (int i = 0; i < 4; ++i) {
                if (!g_patrolOk[i]) continue;
                const float d = engine::dist2d(ent::position(g.ped), g_patrol[i]);
                if (best < 0 || d < bestD) { best = i; bestD = d; }
            }
            if (best >= 0) {
                g.wp = best;
                g.post = g_patrol[best];
            } else {
                g.station = Guard::Station::Wait;  // no ground for a ring: wait at the door
                g.post = g_entrance;
            }
        } else {
            g.station = Guard::Station::Wait;
            g.post = g_entrance;
        }
        issueStationTask(g, now);
        ++n;
        ++slot;
    }
    g_stationMode = g_station;
    util::log("bg station: mode %s, %d posts re-applied", kStationModes[clampi(g_station, 0, 2)], n);
}

void exitStation(const char* why, double now) {
    if (!g_stationed) {
        g_stationVisit = false;
        return;
    }
    g_stationMode = 0;
    const Handle m = wd::player();
    int slot = 0, n = 0;
    for (Guard& g : g_guards) {
        if (g.station != Guard::Station::None) {
            endPursuit(g, "station exit", now);
            g.station = Guard::Station::None;
            g.post = Vec3{};
            g.wp = 0;
            g.wpDist = 0.f;
            g.wpAt = g.stationAt = g.stationLogAt = 0;
            g.target = Handle{};
            g.followPace = 0;
            g.regrouping = g.stepping = false;
            if (g.deadAt == 0 && ent::exists(g.ped) && m.valid() && !pd::vehicleUsing(g.ped).valid()) {
                pd::clearTasks(g.ped, false);
                pd::follow(g.ped, m, slotOffset(slot), 2.f);  // one follow task; Keep Up catches up later
                g.followPace = 2;
                g.taskedAt = now;
                g.leashAt = now;
            } else {
                g.taskedAt = 0;
            }
            ++n;
        }
        ++slot;
    }
    g_stationed = false;
    g_stationVisit = false;
    g_stationSkipVisit = false;
    g_haveEntrance = false;
    g_stationClearAt = now + 2.0;  // don't teleport a guard that was just outside at you
    util::log("bg station: exit (%s): %d guards following", why, n);
}

bool foeWithinPostLeash(const Guard& g, const Handle& p) {
    return g.station == Guard::Station::None || engine::dist(ent::position(p), g.post) <= float(g_stationLeash);
}

void stationGuardTick(Guard& g, const Vec3& at, double now) {
    if (g.station == Guard::Station::None || g.deadAt != 0 || !ent::exists(g.ped)) return;
    if (g.station == Guard::Station::Patrol) {
        const Vec3 wp = g_patrol[g.wp];
        const float d = engine::dist2d(at, wp);
        if (d < g.wpDist - 0.3f) { g.wpDist = d; g.wpAt = now; }  // still making progress
        const bool stuck = ent::speed(g.ped) < kPatrolStuckSpeed && now - g.wpAt > kPatrolStuckAfter;
        if (d < kPatrolPointTol || stuck || now - g.stationAt > kPatrolTimeout) {
            const int old = g.wp, next = nextPatrolPoint(g.wp);
            if (next >= 0) {
                g.wp = next;
                g.post = g_patrol[next];
                issueStationTask(g, now);
                if (now - g.stationLogAt >= 5.0) {
                    util::log("bg station: %s wp %d -> %d (%.1f %.1f %.1f, dist %.1f)", g.name.c_str(), old, next,
                              g.post.x, g.post.y, g.post.z, engine::dist(at, g.post));
                    g.stationLogAt = now;
                }
            }
        }
    } else if (now - g.stationAt > 5.0) {
        issueStationTask(g, now);  // re-face the door after the game turned it
    }
    if (now - g.stationLogAt >= 5.0) {
        util::log("bg station: %s %s post %.1f %.1f %.1f dist %.1f wp %d", g.name.c_str(), stationName(g.station),
                  g.post.x, g.post.y, g.post.z, engine::dist(at, g.post), g.wp);
        g.stationLogAt = now;
    }
}

void stationThink(const Handle& m, const Vec3& here, const Handle& veh, bool grounded, double now) {
    if (g_station == 0) {
        // Off is exactly the old behaviour: no probes, no logs, no task changes.
        if (g_stationed) exitStation("mode off", now);
        g_inside = false;
        g_insidePos = g_insideNeg = g_insideId = g_insideIdStreak = g_insideIdActive = 0;
        g_insideJump = false;
        g_stationVisit = g_stationSkipVisit = g_haveEntrance = g_haveLastPos = false;
        g_insideSamples.clear();
        return;
    }
    if (g_stationPlayer.valid() && g_stationPlayer != m && g_stationed) exitStation("player changed", now);
    g_stationPlayer = m;
    if (g_stationed && g_station != g_stationMode) {  // a real bg_station change, never menu noise
        util::log("bg station: mode changed %d -> %d", g_stationMode, g_station);
        reapplyStationMode(now);
    }
    wd::Inside in{};
    wd::inside(&in);
    const bool jump = g_haveLastPos && grounded &&
                      (engine::dist(here, g_lastPos) > kStationJumpDist ||
                       std::fabs(here.z - g_lastPos.z) > kStationJumpDz);
    g_insideJump = jump;
    g_lastPos = here;
    g_haveLastPos = true;
    const bool answered = in.nativeAnswered || in.roofKnown;
    const bool outdoors = answered && !in.positive && !in.roof && !jump;
    const bool verdict = in.positive || jump;
    const bool was = g_inside;

    if (jump) {
        if (!was) {
            g_inside = true;
            captureEntrance(here, ent::heading(m), now, true);
        } else {
            exitStation("teleport out", now);
            g_inside = false;
            g_insidePos = 0;
            g_insideId = 0;
            g_insideIdStreak = 0;
            g_stationSkipVisit = true;  // the way back is a teleport too, never capture its landing spot
        }
    } else if (answered && verdict) {
        g_insideNeg = 0;
        if (in.id == g_insideId) ++g_insideIdStreak;
        else { g_insideId = in.id; g_insideIdStreak = 1; }
        ++g_insidePos;
        if (!was && g_insidePos >= kStationEnterHits && g_insideIdStreak >= 2) {
            g_inside = true;
            g_insideIdActive = in.id;
            // A teleport inside is not a door: keep the skip until a real outdoor verdict clears it.
            if (!g_stationSkipVisit) captureEntrance(here, ent::heading(m), now, false);
            else g_stationVisit = false;
        } else if (was && !g_stationSkipVisit && (in.id != 0 || g_insideIdActive != 0) &&
                   in.id != g_insideIdActive && g_insideIdStreak >= 2) {
            // A different interior while still inside: new premises, new door, new posts.
            util::log("bg station: interior id %d -> %d, new premises", g_insideIdActive, in.id);
            g_insideIdActive = in.id;
            if (g_stationed) exitStation("new premises", now);  // clears the old entrance
            captureEntrance(here, ent::heading(m), now, false);
            g_stationVisit = !g_stationSkipVisit;
        }
    } else if (outdoors) {
        g_insidePos = 0;
        g_insideId = 0;
        g_insideIdStreak = 0;
        ++g_insideNeg;
        if (was && (g_insideNeg >= kStationLeaveHits ||
                    (g_insideNeg >= 2 && g_haveEntrance && engine::dist(here, g_entrance) < kStationDoorRange))) {
            g_inside = false;
            g_insideIdActive = 0;
        }
        if (!g_inside) g_stationSkipVisit = false;  // really outside again: the next door is a real one
    } else {
        // No probe answered (or a positive lost its streak): not a consecutive positive, so don't enter on it.
        g_insidePos = 0;
        g_insideId = 0;
        g_insideIdStreak = 0;
    }
    // A positive needs three consecutive ticks with the id stable twice; a negative needs five.
    const bool rising = !was && g_inside, falling = was && !g_inside;
    if (falling) {
        exitStation("indoors -> outside", now);
        g_insideIdActive = 0;
    }
    if (!g_inside) {
        g_stationVisit = false;
    } else if (g_station == 0 || g_hold || veh.valid() || wd::wantedLevel() >= 3) {
        if (g_stationed)
            exitStation(g_station == 0 ? "mode off" : g_hold ? "hold position" : veh.valid() ? "in vehicle" : "wanted 3+", now);
        g_stationVisit = false;
    }
    if (g_inside && g_stationVisit && !g_stationSkipVisit && !g_stationed &&
        stationGates(veh, grounded))
        enterStation(here, now);

    if (rising || falling || now >= g_nextInsideLog) {
        util::log("bg station: inside %d id %d room %08llX roof %d (gz %.1f, z %.1f) fallback %d verdict %d pos %d neg %d jump %d",
                  g_inside ? 1 : 0, in.id, (unsigned long long)in.room, in.roof ? 1 : 0, in.roofZ, here.z,
                  in.fallback ? 1 : 0, verdict ? 1 : 0, g_insidePos, g_insideNeg, jump ? 1 : 0);
        g_nextInsideLog = now + 5.0;
    }
    if (now >= g_nextInsideSample) {
        g_insideSamples.push_back({here, g_inside, ent::heading(m), now});
        if (int(g_insideSamples.size()) > kStationSamples) g_insideSamples.erase(g_insideSamples.begin());
        g_nextInsideSample = now + kStationSampleGap;
    }
}

// You stand in the shot from `from` to `to`: within kLineClear of the line, between the two.
bool inLineOfFire(const Vec3& from, const Vec3& to, const Vec3& you) {
    const float dx = to.x - from.x, dy = to.y - from.y, len2 = dx * dx + dy * dy;
    if (len2 < 1.f) return false;
    const float t = ((you.x - from.x) * dx + (you.y - from.y) * dy) / len2;
    if (t <= 0.f || t >= 1.f) return false;
    const float px = from.x + dx * t - you.x, py = from.y + dy * t - you.y, pz = from.z + (to.z - from.z) * t - you.z;
    return px * px + py * py < kLineClear * kLineClear && std::fabs(pz) < 2.f;
}

// Step the guard kStep sideways off its line to `to`, away from you, and fight again from there. Given as a
// follow to an offset in your frame: the move the regroup already uses mid-fight.
void stepAside(Guard& g, const Handle& m, const Vec3& at, const Vec3& to, const Vec3& here, double now) {
    float dx = to.x - at.x, dy = to.y - at.y;
    const float len = std::sqrt(dx * dx + dy * dy);
    if (len < 0.5f) return;
    dx /= len, dy /= len;
    float nx = -dy, ny = dx;
    if ((here.x - at.x) * nx + (here.y - at.y) * ny > 0.f) nx = -nx, ny = -ny;  // the side you're not on
    const float wx = at.x + nx * kStep - here.x, wy = at.y + ny * kStep - here.y;
    const Vec3 r = ent::offset(m, 1.f, 0.f, 0.f), f = ent::offset(m, 0.f, 1.f, 0.f);
    g.stepOff = Vec3{wx * (r.x - here.x) + wy * (r.y - here.y), wx * (f.x - here.x) + wy * (f.y - here.y), 0.f};
    pd::follow(g.ped, m, g.stepOff, 3.f);
    g.stepping = true;
    g.regrouping = false;
    g.stepAt = g.taskedAt = now;
    g.stepUntil = now + 2.0;
}

// The game turned this guard on you: drop that fight and put it back on your side. False once it has turned
// kTurnsToBanish times in 30 s (a police or guard model the game keeps sending after you): it goes.
bool reclaim(Guard& g, const Handle& m, double now, const char* why) {
    if (g_stationed) exitStation(why, now);  // a turned guard is never left outside
    g.turns.erase(std::remove_if(g.turns.begin(), g.turns.end(), [now](double t) { return now - t > 30.0; }), g.turns.end());
    g.turns.push_back(now);
    util::log("bodyguards: %s turned on you (%s; our target %s, side %08X, yours %08X): %s", g.name.c_str(), why,
              g.target.valid() ? ref(g.target).c_str() : "-",
              pd::side(g.ped), pd::side(m), int(g.turns.size()) >= kTurnsToBanish ? "sent away" : "put back on your side");
    if (int(g.turns.size()) >= kTurnsToBanish) return false;
    pd::clearTasks(g.ped, !pd::vehicleUsing(g.ped).valid());  // immediately throws it out of a vehicle
    pd::forgetTarget(g.ped, m);
    makeOurs(g.ped, pd::side(m));
    ent::clearDamage(g.ped);  // forget who hurt it, or it picks you again
    harden(g.ped);
    brace(g.ped);
    applyClimb(g.ped);
    g.climbAt = 0;
    g.climbEpisodeAt = 0;
    g.climbTries = 0;
    g.climbGivenUp = false;
    g.climbGiveupPending = false;
    g.armAt = 0;  // a reclaimed guard keeps a gun: the next regroup checks its weapons
    g.target = Handle{};
    g.followPace = 0;
    g.regrouping = g.stepping = false;
    g.taskedAt = 0;
    g.fightingYou = 0;
    return true;
}

// Group membership is kept for the game's own help (seat entry); following itself is our task, so it holds
// whether or not the game lets them in the group.
void regroup() {
    const Handle m = wd::player();
    const uint32_t side = pd::side(m);
    const double now = util::now();
    if (g_guards.empty()) return;
    const Handle group = pd::groupOf(m);
    for (Guard& g : g_guards) {
        if (g.deadAt != 0 || !ent::exists(g.ped)) continue;
        // Resetting combat style in the middle of a firefight restarts the shooting animation, and a chase runs on the
        // chase profile: putting stand-and-fight back on a pursuing guard every 2 s is what stopped it engaging.
        if (g_foes.empty() && !g.pursue.valid()) harden(g.ped);
        makeOurs(g.ped, side);
        if (now - g.climbApplyAt > 0.5) {  // cheap, but no need to re-apply every regroup
            applyClimb(g.ped);
            g.climbApplyAt = now;
        }
        watchKit(g, now);
        // In a fight the group follow task cancels combat, so they only rejoin the group once it's over.
        if (g_hold || g_stationed || !group.valid() || !g_foes.empty()) continue;
        if (!pd::inGroup(g.ped, group)) pd::joinGroup(g.ped, group);
        pd::setGroupTeleport(g.ped, group, false);
    }
}

void loadSaved() {
    g_loaded = true;
    util::Ini ini;
    ini.load(util::dataDir() + L"state.ini");
    g_espAssault = ini.get("bg_esp_hostiles") == "1";
    g_gangPursue = ini.get("bg_gang_pursue") == "1";
    g_hostilePursue = ini.get("bg_hostile_pursue") == "1";
    g_gangTargets = clampi(atoi(ini.get("bg_gang_targets").c_str()), 0, 1);
    // Missing keys keep the defaults (all guards, 80 m) instead of clamping atoi("")=0 up to the minimum.
    const std::string gp = ini.get("bg_gang_point"), gr = ini.get("bg_gang_radius");
    if (!gp.empty()) g_gangPoint = clampi(atoi(gp.c_str()), 1, kMax);
    if (!gr.empty()) g_gangRadius = clampi(atoi(gr.c_str()), 25, 500);  // ESP range caps it at use (gangRadius())
    const std::string spacing = ini.get("bg_spacing");
    if (!spacing.empty()) g_spacing = clampi(atoi(spacing.c_str()), 0, 3);  // missing: keep Normal
    // Weapon: 0..count-1 are real sets; -1 is Own Weapons (no loadout); 100 is Melee. A stale/out-of-range
    // value falls back to the default set instead of silently leaving every new guard unarmed.
    std::string wpv = ini.get("bg_weapon");
    if (wpv.empty()) {
        // Up to 0.13.5 Remember Options kept the Weapons row ("1|Gunslinger"; "Unarmed" left a guard with what it
        // spawned with, which is Own Weapons now). Taken over once; from here bg_weapon keeps it.
        util::Ini settings;
        settings.load(util::dataDir() + L"settings.ini");
        const std::string old = settings.get("remember.bodyguards.Weapons");
        const std::string name = old.find('|') == std::string::npos ? std::string() : old.substr(old.find('|') + 1);
        if (name == "Unarmed") wpv = std::to_string(kWeaponNone);
        for (int i = 0; i < pd::weaponSetCount() && !name.empty(); ++i)
            if (name == pd::weaponSetNames()[i]) wpv = std::to_string(i);
    }
    if (!wpv.empty()) {
        const int sets = pd::weaponSetCount(), v = atoi(wpv.c_str());
        if (v == kWeaponNone) {
            g_weapon = kWeaponNone;  // explicit Own Weapons (what it was hired with)
        } else if (v == kWeaponMelee) {
            g_weapon = kWeaponMelee;  // explicit Melee (one melee weapon)
        } else if (v >= 0 && v < sets) {
            g_weapon = v;
        } else {
            g_weapon = std::min(kDefaultWeaponSet, std::max(0, sets - 1));
            util::log("bodyguards: bg_weapon %d is out of range (0..%d), using %d", v, sets - 1, g_weapon);
        }
    }
    // Missing keys keep the climb defaults: off, no deliberate drop, avoid water, 4 s give-up.
    const std::string cl = ini.get("bg_climb"), dr = ini.get("bg_drop");
    const std::string aw = ini.get("bg_avoid_water"), cg = ini.get("bg_climb_giveup");
    if (!cl.empty()) g_climb = clampi(atoi(cl.c_str()), 0, 1);
    if (!dr.empty()) g_drop = clampi(atoi(dr.c_str()), 0, 3);
    if (!aw.empty()) g_avoidWater = clampi(atoi(aw.c_str()), 0, 1) != 0;
    if (!cg.empty()) g_climbGiveup = clampi(atoi(cg.c_str()), 2, 10);
    // Missing keys keep the defaults: off, two patrollers, 6 m ring, 25 m defend radius.
    const std::string st = ini.get("bg_station"), sp = ini.get("bg_station_patrol");
    const std::string sr = ini.get("bg_station_radius"), sl = ini.get("bg_station_leash");
    if (!st.empty()) g_station = clampi(atoi(st.c_str()), 0, 2);
    if (!sp.empty()) g_stationPatrol = clampi(atoi(sp.c_str()), 0, kMax);
    if (!sr.empty()) g_stationRadius = clampi(atoi(sr.c_str()), 2, 15);
    if (!sl.empty()) g_stationLeash = clampi(atoi(sl.c_str()), 10, 60);
    for (const std::string& s : util::split(ini.get("bodyguards"), ',')) {
        if (s.size() < 33 || s[16] != ':') continue;  // 34 with a P: a police guard saved by a 0.9.1 test build
        Handle p;
        p.a = strtoull(s.substr(0, 16).c_str(), nullptr, 16);
        p.b = strtoull(s.substr(17, 16).c_str(), nullptr, 16);
        if (!ent::exists(p) || ent::isDead(p) || p == wd::player() || isGuard(p)) continue;
        if (s.size() == 34) {  // a police model from a test build: not a guard any more
            ent::remove(p);
            continue;
        }
        Guard g;
        g.ped = p;
        g.name = models::prettyName(peds::nameOf(ent::model(p)));
        harden(p);
        makeOurs(p, pd::side(wd::player()));
        g_guards.push_back(g);
    }
    if (!g_guards.empty()) {
        util::log("bodyguards: %zu taken back after a reload", g_guards.size());
        regroup();
        armAll("Arming bodyguards");  // reads back what each one carries (a hot reload keeps their weapons)
    }
    save();
}

// Update the foe list: anyone in combat with you or a guard, anyone who hurt you or a guard, and the ped
// you're shooting at; never anyone on your side (YourSide). Damage is only looked up when the game says you or a
// guard took some; which guard hurt you is noted for the loyalty check in think().
void scanFoes(double now) {
    const Handle m = wd::player();
    const YourSide yours;
    if (g_assist && wd::playerShooting()) {
        const Handle t = wd::aimedPed();  // free aim, or the lock-on of aim assist
        if (ent::isPed(t) && t != m && !isGuard(t) && !pd::isDown(t) && !yours.inGroup(t)) markFoe(t, now);
    }
    std::vector<Handle> side{m}, hurt;
    for (const Guard& g : g_guards)
        if (g.deadAt == 0) side.push_back(g.ped);
    for (const Handle& e : side)
        if (ent::damagedByAnyPed(e)) hurt.push_back(e);
    if (!hurt.empty() && hurt[0] == m)
        for (Guard& g : g_guards)
            if (g.deadAt == 0 && ent::damagedBy(m, g.ped)) g.hurtYouAt = now;
    if (g_defend) {
        for (const Handle& p : wd::nearbyPeds(kThreatRadius, 64)) {
            if (p == m || isGuard(p) || pd::isDown(p)) continue;
            // Hostile: fighting you, or the one who just hurt you or a guard. Shooting counts too, unless it's
            // someone on your side shooting at someone else. That refreshes the timer. Fighting a guard only
            // counts once, so guards shooting a corpse don't keep it.
            bool attacks = pd::inCombatWith(p, m);
            for (size_t i = 0; i < hurt.size() && !attacks; ++i) attacks = ent::damagedBy(hurt[i], p);
            if (attacks) {
                if (!yours.inGroup(p)) markFoe(p, now, false, true, true);
                continue;
            }
            bool fights = pd::isShooting(p);
            for (size_t i = 1; i < side.size() && !fights; ++i) fights = pd::inCombatWith(p, side[i]);
            // Shooting at you specifically (not just at a guard) is also a direct threat.
            const bool atYou = fights && pd::isShooting(p) && pd::currentTarget(p) == m;
            if (fights && !yours.with(p)) markFoe(p, now, false, pd::isShooting(p), atYou);
        }
    }
    for (const Handle& e : hurt) ent::clearDamage(e);  // the flags stay set otherwise
    const Vec3 here = ent::position(m);
    g_foes.erase(std::remove_if(g_foes.begin(), g_foes.end(), [&](const Foe& f) {
        if (!ent::exists(f.ped) || pd::isDown(f.ped) || isGuard(f.ped)) return true;  // a recruited foe is one of yours now
        // A stationed guard defends its post, not the player's current position: keep a foe that threatens it.
        if (engine::dist(ent::position(f.ped), here) > kThreatRadius * 1.5f && !foeNearStation(f.ped)) return true;
        if (!f.ordered) return now - f.seen > kForget;
        if (now - f.orderedAt > kOrderTimeout) return true;
        return now - f.seen > kForget && !isSquadTarget(f.ped);
    }), g_foes.end());
}

// Pace to follow at: yours, one step up when they've fallen behind.
int followPace(const Handle& m, float behind) {
    const float v = ent::speed(m);
    int pace = v < 2.2f ? 1 : v < 5.f ? 2 : 3;
    if (behind > spaced(7.f)) pace = std::min(3, pace + 1);
    return pace;
}

void think(double now) {
    const Handle m = wd::player();
    if (!ent::exists(m)) return;
    // A model change, a story switch, or the game dropping the group during a chase:
    // put the guards back with the current player ped.
    if (m != g_leader || now >= g_nextRegroup) {
        g_leader = m;
        g_nextRegroup = now + 2.0;
        regroup();
    }
    bool changed = false;
    for (size_t i = 0; i < g_guards.size();) {
        Guard& g = g_guards[i];
        if (!ent::exists(g.ped)) {
            g_guards.erase(g_guards.begin() + long(i));
            changed = true;
            continue;
        }
        if (g.deadAt == 0 && ent::isDead(g.ped)) {
            g.deadAt = now;
            endPursuit(g, "guard down", now);
            g.target = Handle{};
            g.pursueHp = 0;
            g.pursueHurtAt = 0;
            changed = true;
            g_dirty = true;
            util::notify("Bodyguard down (%d left)", alive());
        }
        if (g.deadAt != 0 && now - g.deadAt > 10.0) {  // leave the body a moment, then clean up
            Handle p = g.ped;
            ent::remove(p);
            g_guards.erase(g_guards.begin() + long(i));
            changed = true;
            continue;
        }
        ++i;
    }
    if (changed) save();
    if (g_guards.empty()) {
        if (g_stationed) exitStation("no guards", now);
        return;
    }

    const Handle veh = wd::playerVehicle();
    const Vec3 here = ent::position(m);
    const bool grounded = !ent::inAir(m) && !pd::isFalling(m);  // no catching up mid-air
    stationThink(m, here, veh, grounded, now);
    scanFoes(now);
    if (!g_espAssault) {
        g_espWasOn = false;  // the option was turned off: the next feed gets a fresh first line
    } else if (!visuals::pedEspOn()) {
        if (now >= g_nextEspLog) {
            util::log("bodyguards: esp hostiles: Ped ESP is off");
            g_nextEspLog = now + 10.0;
        }
        g_espWasOn = false;
    } else {
        markEspHostiles(now);
    }
    std::vector<PursuitCand> pursuitCands;
    collectPursuitCands(pursuitCands);
    const int gangR = gangRadius();
    const bool pursuitCanStart = (g_gangPursue || g_hostilePursue) && !g_hold &&
                                 wd::wantedLevel() < 3 && visuals::pedEspOn();
    const bool hostilePursuit = g_hostilePursue && !g_hold && wd::wantedLevel() < 3 &&
                                visuals::pedEspOn();
    const bool tell = now >= g_nextRegister;
    // Ordered targets first, then whoever is closest to you. Stable enough that the squad does not
    // reshuffle every shot. Each guard keeps one until that ped is down, then takes the next free one.
    struct Cand { Handle ped; bool ordered; float d; };
    std::vector<Cand> cands;
    for (const Foe& f : g_foes) {
        if (!ent::exists(f.ped) || pd::isDown(f.ped)) continue;
        cands.push_back({f.ped, f.ordered, engine::dist(ent::position(f.ped), here)});
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
        if (a.ordered != b.ordered) return a.ordered;
        return a.d < b.d;
    });
    const auto isFoe = [&](const Handle& p) {
        for (const Cand& c : cands) if (c.ped == p) return true;
        return false;
    };
    std::vector<Handle> taken;
    int slot = 0;
    // lab bg trace on: what each guard does in a fight, as the game reports it, every 2 s.
    const bool trace = g_trace && (!g_foes.empty() || pursuingCount() > 0) && now >= g_nextTrace;
    if (trace) {
        g_nextTrace = now + 2.0;
        std::string fs;
        for (const Foe& f : g_foes)
            fs += util::fmt(" %s(%08X%s)", ref(f.ped).c_str(), pd::side(f.ped), f.ordered ? ", ordered" : "");
        util::log("bg fight: you %s group %08X; foes:%s", ref(m).c_str(), pd::side(m), fs.c_str());
    }
    for (Guard& g : g_guards) {
        if (g.deadAt != 0) continue;
        const bool hadTarget = g.target.valid();  // for the target-cleared/following trace below
        if (trace && ent::exists(g.ped)) {
            const Handle cur = pd::currentTarget(g.ped);
            const char* whose = !cur.valid() ? "nobody" : cur == m ? "YOU" : cur == g.target ? "ours" : isGuard(cur) ? "a guard" : "another";
            util::log("bg fight:   %s %s: ours %s, game's %s (%s), firing %d, in that fight %d, sees it %d, group %08X home %08X pursue %s%s%s station %s postDist %.1f wp %d",
                      g.name.c_str(), ref(g.ped).c_str(), g.target.valid() ? ref(g.target).c_str() : "-",
                      cur.valid() ? ref(cur).c_str() : "-", whose, pd::isShooting(g.ped) ? 1 : 0,
                      g.target.valid() && pd::inCombatWith(g.ped, g.target) ? 1 : 0,
                      g.target.valid() && pd::canSee(g.ped, g.target) ? 1 : 0, pd::side(g.ped), pd::homeSide(g.ped),
                      g.pursue.valid() ? ref(g.pursue).c_str() : "-",
                      g.regrouping ? ", regrouping" : "", g.stepping ? ", stepping aside" : "",
                      stationName(g.station),
                      g.station == Guard::Station::None ? -1.f : engine::dist(ent::position(g.ped), g.post), g.wp);
        }
        if (trace && g.pursue.valid() && ent::exists(g.pursue)) {
            const Handle p = g.pursue;
            const Vec3 tp = ent::position(p);
            util::log("bg pursue: %s -> %s %s %.1f %.1f %s %d %d %d %d", g.name.c_str(), ref(p).c_str(),
                      pursueKindName(g.pursueKind), engine::dist(tp, here),
                      engine::dist(ent::position(g.ped), tp), pursuePhaseName(g.pursuePhase),
                      pd::inCombatWith(g.ped, p) ? 1 : 0, pd::inCombatWith(p, g.ped) ? 1 : 0,
                      pd::isShooting(g.ped) ? 1 : 0, g.pursueProvoked ? 1 : 0);
        }
        const int mySlot = slot++;
        const Handle gv = pd::vehicleUsing(g.ped);
        const Vec3 at = ent::position(g.ped);
        brace(g.ped);

        // Loyal. It has turned on you if:
        //  * you are who it's after (its current target) and it's firing twice in a row: what a police model's law
        //    response shows (in game its chase is not "combat" and its shots may miss, so nothing else fired). One
        //    reading can also mean "the ped it follows" or a shot at a foe in front of you, so it isn't enough;
        //  * it's firing while facing you, and not at the foe we gave it;
        //  * with nobody of ours to shoot, the game says it's fighting you (twice running, so one odd reading does
        //    nothing) or it hurt you;
        //  * shooting one of our foes, it hurt you and the game says you're its fight.
        // A hit alone while it shoots one of our foes is a stray round: you're in its line of fire, and it steps
        // aside (below). Ignore the target reading while our own live foe is near you and in front of the guard:
        // the shot is going at the foe. A turned guard is put back on your side and forgets you.
        if (g.target.valid() && !isFoe(g.target) && g.target != g.pursue) g.target = Handle{};
        const bool fightingYou = pd::inCombatWith(g.ped, m);
        g.fightingYou = fightingYou ? g.fightingYou + 1 : 0;
        const bool hurtYou = g.hurtYouAt == now;
        const bool busy = g.target.valid();
        const bool firing = pd::isShooting(g.ped);
        const bool afterYou = firing && pd::currentTarget(g.ped) == m;
        g.afterYou = afterYou ? g.afterYou + 1 : 0;
        // Firing with you in front of it and no foe there, twice running: a guard still firing at a foe that just went
        // down past you (seen in game) is not turning, the next tick it has a new foe or has stopped.
        bool youInFront = !afterYou && firing && engine::dist(at, here) < 60.f && pd::facing(g.ped, m, 15.f);
        for (size_t i = 0; i < cands.size() && youInFront; ++i) youInFront = !pd::facing(g.ped, cands[i].ped, 30.f);
        g.firingAtYou = youInFront ? g.firingAtYou + 1 : 0;
        const bool firingAtYou = g.firingAtYou >= 2;
        // "After you" counts twice running and not while it faces a live foe of ours near you (#90): one reading, or one
        // with the foe in front of you, was enough to clear its fight, and the squad stood still after it.
        const bool shootingFoe = busy && ent::exists(g.target) && !pd::isDown(g.target) &&
                                 engine::dist(ent::position(g.target), here) <= 40.f && pd::facing(g.ped, g.target, 30.f);
        const bool turnedOnYou = g.afterYou >= 2 && !shootingFoe;
        if (turnedOnYou || firingAtYou || (busy ? (hurtYou && fightingYou) : (g.fightingYou >= 2 || hurtYou))) {
            const std::string why = util::fmt("after you %d, firing at you %d, fighting you %d, hurt you %d", g.afterYou,
                                              firingAtYou ? 1 : 0, fightingYou ? 1 : 0, hurtYou ? 1 : 0);
            if (!reclaim(g, m, now, why.c_str())) {
                g.banished = true;
                continue;
            }
            g.firingAtYou = 0;
            g.afterYou = 0;
        }

        // Ride with you: give the group AI a moment to walk in, then seat them.
        if (g_rideAlong && !g_hold && !g_stationed && veh.valid()) {
            if (gv == veh) { g.seatSince = 0; g.ride = veh; }
            else if (!gv.valid()) {
                if (g.seatSince == 0) g.seatSince = now;
                if (now - g.seatSince > 2.5 && engine::dist(at, here) < 60.f && seat(g, veh)) g.seatSince = 0;
            }
        } else {
            g.seatSince = 0;
        }
        // Get out when you do.
        if (!g_stationed && !veh.valid() && gv.valid() && gv == g.ride) {
            if (g.exitSince == 0) {
                g.exitSince = now;
                pd::leaveVehicle(g.ped);
            } else if (now - g.exitSince > 4.0 && grounded) {
                ent::teleport(g.ped, slotPos(m, mySlot));
                g.exitSince = 0;
                g.ride = Handle{};
            }
        } else if (!gv.valid()) {
            g.exitSince = 0;
            if (!veh.valid()) g.ride = Handle{};
        }

        // Stationed: stand/watch or walk the ring. No formation, Keep Up, ride-along, pursuit or group AI here;
        // only a threat inside this guard's defended radius pulls it out of its station task.
        if (g.station != Guard::Station::None) {
            if (gv.valid() || !ent::exists(g.ped)) {
                exitStation("vehicle or guard gone", now);
            } else {
                stationGuardTick(g, at, now);
                Handle best;
                for (const Foe& f : g_foes) {
                    if (f.ped == m || !ent::exists(f.ped) || ent::isDead(f.ped) || pd::isDown(f.ped)) continue;
                    if (!foeWithinPostLeash(g, f.ped)) continue;
                    best = f.ped;
                    break;
                }
                if (best.valid()) {
                    if (g.target != best || (now - g.taskedAt >= 6.0 && !pd::isShooting(g.ped))) fight(g, best, now, false);
                } else if (g.target.valid() ||
                           (engine::dist(at, g.post) > 2.f && now - g.stationAt > kStationTaskGap)) {
                    if (g.target.valid()) {
                        pd::forgetTarget(g.ped, g.target);
                        g.target = Handle{};
                    }
                    issueStationTask(g, now);
                }
            }
            continue;
        }

        // Tell them about new arrivals, but not every foe every tick: re-registering restarts their aim.
        if (tell)
            for (const Foe& f : g_foes) pd::registerTarget(g.ped, f.ped);

        // Fight. One combat task, kept until that target is down. Not while riding in your moving vehicle:
        // a combat task gets them out.
        const bool riding = veh.valid() && gv == veh && ent::speed(veh) > 3.f;
        if (!g_foes.empty() || g.pursue.valid()) {
            const Handle group = pd::groupOf(m);
            if (group.valid() && pd::inGroup(g.ped, group)) pd::leaveGroup(g.ped);
            // A defensive sphere makes them path around you. That path is the "running away".
            pd::clearDefensiveArea(g.ped);
        }
        // You moved off during a fight (they stand still while fighting). Run back to the slot, then fight
        // again from there. Not a teleport: that is what looked like respawning.
        const Vec3 off = slotOffset(mySlot);
        const float fromSlot = engine::dist2d(at, ent::offset(m, off.x, off.y, 0.f));
        const bool youMoving = ent::speed(m) > 1.5f;
        // Pursuing guards are exempt from regroup/formation: their chase task is their formation. So is a melee guard in
        // a fight: it has to be at its target to hit it, and being sent back to its slot every few seconds was the
        // "walks behind it in a fighting stance and never hits" seen in game (0.14.0).
        const bool melee = meleeFighter(g);
        const bool onFootFight = !g_foes.empty() && !g_hold && !veh.valid() && !gv.valid() && !g.pursue.valid() && !melee;
        const bool combatStance = !g_hold && !veh.valid() && !gv.valid() && (!g_foes.empty() || g.pursue.valid());
        if (onFootFight && !g.regrouping && fromSlot > spaced(7.f) && now - g.taskedAt > 1.5) {
            pd::follow(g.ped, m, off, 3.f);
            g.regrouping = true;
            g.stepping = false;
            g.taskedAt = now;
        } else if (g.regrouping && (!onFootFight || (fromSlot < spaced(3.f) && !youMoving) || fromSlot < spaced(1.5f))) {
            g.regrouping = false;
            g.target = Handle{};  // hand out a combat task below
            g.taskedAt = 0;
        }
        // You're in its line of fire (it stands still to shoot, and you may walk in front of it), or it just hit
        // you: a couple of steps aside, then it fights again from there.
        if (g.stepping && (!combatStance || now >= g.stepUntil || engine::dist2d(at, ent::offset(m, g.stepOff.x, g.stepOff.y, 0.f)) < 0.8f)) {
            g.stepping = false;
            g.target = Handle{};
            g.taskedAt = 0;
        } else if (combatStance && g.target.valid() && !melee && !g.regrouping && !g.stepping && now - g.stepAt > 2.5) {
            const Vec3 to = ent::position(g.target);
            if (hurtYou || inLineOfFire(at, to, here)) stepAside(g, m, at, to, here, now);
        }
        // A different foe that is shooting/hurting you (or a guard) preempts pursuit. A foe that IS this
        // guard's pursuit assignment is not a preemption: the chase is what made it a foe.
        bool preempting = g.target.valid() && isFoe(g.target) &&
                          (!hostilePursuit || !(g.pursue.valid() && g.target == g.pursue) || isDirectFoe(g.target));
        if (!riding && !cands.empty() && !g.regrouping && !g.stepping) {
            const auto takenAlready = [&](const Handle& p) {
                for (const Handle& u : taken) if (u == p) return true;
                return false;
            };
            Handle best;
            if (g.target.valid() && !takenAlready(g.target)) best = g.target;
            if (!best.valid()) {
                for (const Cand& c : cands)
                    if (!takenAlready(c.ped)) { best = c.ped; break; }
            }
            if (best.valid()) taken.push_back(best);
            // "In combat" reads 0 for guards that are shooting in this build, so this check is slow on purpose:
            // a fresh combat task restarts the aim.
            const bool cooled = now - g.taskedAt >= 6.0;
            const bool lost = !g.target.valid() || g.target != best;
            // Only nudge a guard who has gone quiet. Never clear: clearing under fire is the twitch. A melee guard never
            // shoots, so "not shooting" would restart its walk up to the target every 6 s: it's quiet only when it has
            // stopped short of the target.
            const bool quiet = cooled && best.valid() && best == g.target &&
                               (melee ? engine::dist(at, ent::position(best)) > 3.f && ent::speed(g.ped) < 0.5f
                                      : !pd::isShooting(g.ped) && !pd::inCombatWith(g.ped, best));
            // With Pursue Hostiles on, a distant non-direct foe is the chase assignment, not an immediate fight.
            const bool farHostile = hostilePursuit && best.valid() && !isDirectFoe(best) &&
                                    engine::dist(ent::position(best), here) > float(kGangCombatRange);
            if (best.valid() && (lost || quiet) && !farHostile) {
                const bool assignedPursuit = hostilePursuit && g.pursue.valid() && best == g.pursue &&
                                             !isDirectFoe(best);
                fight(g, best, now, false, assignedPursuit);  // keep the chase profile on a pursuit assignment
                // A non-direct foe we are already pursuing stays a pursuit; it is not a new threat.
                if (!assignedPursuit) preempting = true;
            }
        }
        // Only a guard with no preemption may chase. Several guards may share one target: targets are not
        // removed from the candidate list as they are handed out. Hostile candidates sort ahead of gang peds.
        if (g.pursue.valid()) updatePursuit(g, preempting, now, here, gangR, riding, gv);
        if (!preempting && !g.pursue.valid() && !pursuitCands.empty() && pursuitCanStart && !riding &&
            !g.regrouping && !g.stepping && !gv.valid() && pursuingCount() < std::min(g_gangPoint, kMax)) {
            if (!armed(g)) {
                // A chase without any weapon only ends in "no combat": arm first, and skip pursuit this tick.
                if (now - g.unarmedLogAt >= 30.0) {
                    util::log("bodyguards: %s pursue skip: nothing to fight with, arming it", ref(g.ped).c_str());
                    g.unarmedLogAt = now;
                }
                if (now - g.armAt > 5.0) requestArm(g);  // not again every tick when arming left it empty-handed
            } else {
                // The nearest candidate may be cooling for this guard: try the next one rather than idling.
                for (const PursuitCand& c : pursuitCands) {
                    if (!beginPursuit(g, c, now)) continue;
                    updatePursuit(g, false, now, here, gangR, riding, gv);
                    break;
                }
            }
        }

        // A pursuing guard's target is its own state, not a stale foe: exempt from the fight-over handoff.
        if (g_foes.empty() && (!g.pursue.valid() || g.target != g.pursue)) {
            // The fight is over: hand the guard straight back to the follow block below, on this tick.
            // Without this, a stale target can hold it in place until the next isFoe pass notices.
            if (hadTarget && g_trace && !g_hold && !veh.valid() && !gv.valid() &&
                (g.clearedTraceAt == 0 || now - g.clearedTraceAt >= 5.0)) {
                util::log("bg: %s target cleared, following (foes %zu)", g.name.c_str(), g_foes.size());
                g.clearedTraceAt = now;
            }
            g.regrouping = g.stepping = false;
            g.target = Handle{};
            g.taskedAt = 0;
        }
        // Keep Up: only once the fight is over (you teleported, or a guard got stuck far behind).
        // Keep Up is never allowed during station: the player is inside and the guards must stay outside.
        if (g_keepUp && !g_hold && !g_stationed && now >= g_stationClearAt && grounded && !gv.valid() &&
            g_foes.empty() && !g.pursue.valid()) {
            const float d = engine::dist(at, here);
            if (d > spaced(kCatchUp) && now - g.leashAt > 4.0) {
                ent::teleport(g.ped, slotPos(m, mySlot));
                ent::setHeading(g.ped, ent::heading(m));
                g.leashAt = now;
                g.followPace = 0;
            }
        }

        // Follow when there is nobody to shoot. A guard keeping up with a sprint falls back, and
        // that must not reset the task every tick.
        if (gv.valid() || g.target.valid() || g.regrouping || g.stepping) g.followPace = 0;
        if (!g_hold && !g.pursue.valid() && !g.target.valid() && !g.regrouping && !g.stepping && !veh.valid() && !gv.valid()) {
            const float d = engine::dist(at, here);
            const float gs = ent::speed(g.ped);
            const bool bolting = g.followPace == 0 && g.lastDist > 1.f && d > g.lastDist + spaced(1.2f) && gs > 3.f;
            const int pace = followPace(m, d);
            const bool stalled = d > spaced(6.f) && gs < 0.3f;
            if (!stalled) g.stuckSince = 0;
            else if (g.stuckSince == 0) g.stuckSince = now;
            const bool cooled = now - g.taskedAt > 1.0;
            const bool drifted = cooled && d > spaced(4.5f) && gs < 0.4f;
            const bool refresh = g.followPace == 0 || drifted || (bolting && cooled) ||
                                 (pace != g.followPace && cooled) || (g.stuckSince != 0 && now - g.stuckSince > 1.5);
            if (refresh) {
                const Vec3 goal = slotPos(m, mySlot);
                const bool climbTried =
                    g.stuckSince != 0 && now - g.stuckSince >= 1.5 &&
                    tryClimb(g, at, now, goal, engine::dist(at, goal), float(pace), gv);
                if (!climbTried) {
                    if (bolting) pd::clearTasks(g.ped, true);
                    pd::follow(g.ped, m, off, float(pace));
                    g.followPace = pace;
                    g.taskedAt = now;
                    g.stuckSince = 0;
                }
            }
        }
        g.lastDist = engine::dist(at, here);
    }
    if (tell) g_nextRegister = now + 2.0;
    // Sent away for turning on you again and again.
    bool sentAway = false;
    for (size_t i = 0; i < g_guards.size();) {
        if (!g_guards[i].banished) { ++i; continue; }
        Handle p = g_guards[i].ped;
        const std::string name = g_guards[i].name;
        if (ent::exists(p)) ent::remove(p);
        g_guards.erase(g_guards.begin() + long(i));
        util::notify("%s kept turning on you: sent away", name.c_str());
        sentAway = true;
    }
    if (sentAway) {
        clearPursueMemo();  // a sent-away guard leaves no cooldown behind for the fresh squad
        save();
    }
}

void spawn(int n) {
    const int room = kMax - int(g_guards.size()) - g_pending;
    if (room <= 0) {
        util::log("bodyguards: no spawn: %d guards + %d pending, max %d (asked for %d)",
                  int(g_guards.size()), g_pending, kMax, n);
        return util::notify(g_pending ? "Still hiring: wait a moment" : "You already have %d bodyguards (the most)", kMax);
    }
    n = std::min(n, room);
    g_pending += n;
    const int preset = g_preset;
    // No ViceHook native may run on the game thread: ped creation is queued for the worker script fiber.
    util::log("bodyguards: spawn(%d): queuing worker-fiber job; preset \"%s\", %d guards, %d pending",
              n, kPresets[preset].label, int(g_guards.size()), g_pending);
    if (!jobs::post(n == 1 ? "Spawning a bodyguard" : "Spawning bodyguards", [n, preset] {
        int made = 0, police = 0;
        std::vector<Handle> hired;
        for (int i = 0; i < n; ++i) {
            --g_pending;
            if (int(g_guards.size()) >= kMax) {
                util::log("bodyguards: hire %d/%d skipped: the squad is full", i + 1, n);
                continue;
            }
            std::string name;
            const uint64_t key = presetModel(preset, int(g_guards.size()), &name);
            if (!key) {
                g_pending -= n - i - 1;
                util::log("bodyguards: no %s model for slot %d: this game build rejects the preset models",
                          kPresets[preset].label, int(g_guards.size()));
                return util::notify("This game build rejects the %s models", i18n::tr(kPresets[preset].label).c_str());
            }
            if (!engine::assets::loadModel(key, 6000))
                util::log("bodyguards: model %016llX (%s) didn't report loaded; creating the ped anyway",
                          (unsigned long long)key, name.c_str());
            const Handle m = wd::player();
            const Handle veh = wd::playerVehicle();
            const int slot = int(g_guards.size());
            const Vec3 pos = veh.valid() ? ent::offset(veh, (slot % 2 ? 3.f : -3.f), -1.f - float(slot), 0.f) : slotPos(m, slot);
            Handle p;
            const bool ok = engine::assets::createPed(key, pos, ent::heading(m), &p);
            engine::assets::releaseModel(key);
            if (!ok || !ent::exists(p)) {
                util::log("bodyguards: couldn't create %s (%016llX) at slot %d", name.c_str(), (unsigned long long)key, slot);
                continue;
            }
            const uint32_t wasSide = pd::side(p), wasHome = pd::homeSide(p);
            if (wasSide == copSide() || wasHome == copSide()) {
                util::log("bodyguards: %s (%016llX) is a police model (group %08X): not hired", name.c_str(), (unsigned long long)key, wasSide);
                ent::remove(p);
                ++police;
                continue;
            }
            Guard g;
            g.ped = p;
            g.name = name;
            enlist(p);
            g.arming = true;  // armed below, once the whole squad is standing
            util::log("bodyguards: hired %s (%016llX): group %08X, home %08X -> group %08X, home %08X", name.c_str(),
                      (unsigned long long)key, wasSide, wasHome, pd::side(p), pd::homeSide(p));
            if (veh.valid() && g_rideAlong) seat(g, veh);
            if (g_guards.empty()) clearPursueMemo();  // a fresh squad is not bound by the dismissed one's cooldowns
            g_guards.push_back(g);
            hired.push_back(p);
            ++made;
        }
        save();
        util::log("bodyguards: spawn job finished: %d hired, %d police, %d guards, %d pending",
                  made, police, int(g_guards.size()), g_pending);
        if (made == 0 && police > 0) return util::notify("%s are police in this game: police can't be bodyguards", i18n::tr(kPresets[preset].label).c_str());
        if (made == 0) return util::notify("Couldn't spawn bodyguards (ViceHook.log)");
        util::notify(made == 1 ? "Bodyguard ready (%d with you)" : "%d bodyguards ready", made == 1 ? alive() : made);
        // Armed one after another, still on the worker fiber (gives wait): looked up again after each, as in armAsync.
        for (const Handle& p : hired) armOne(p);
    })) {
        util::log("bodyguards: spawn(%d) not queued: the worker-fiber job queue is full; no guard was created", n);
    }
}
}  // namespace

bool isBodyguard(const engine::Handle& e) { return isGuard(e); }

void labTrace(bool on) {
    g_trace = on;
    g_nextTrace = 0;
    util::log("lab: bg trace %s", on ? "on: bg fight lines every 2 s in a fight, with station/post/wp" : "off");
}

// bg inside: one probe dump (the same read the 4 Hz station probe makes).
void labInside() {
    wd::Inside in;
    const bool ok = wd::inside(&in);
    const Vec3 here = ent::position(wd::player());
    util::log("bg inside: id %d valid %d room %08llX scene %d answered %d roofKnown %d roof %d roofZ %.1f z %.1f roofGzZ %.1f fallback %d verdict %d ok %d pos %d neg %d idStreak %d inside %d stationed %d",
              in.id, in.valid, (unsigned long long)in.room, in.scene, in.nativeAnswered ? 1 : 0,
              in.roofKnown ? 1 : 0, in.roof ? 1 : 0, in.roofZ, here.z, in.roofZ - here.z,
              in.fallback ? 1 : 0, in.positive ? 1 : 0, ok ? 1 : 0, g_insidePos, g_insideNeg,
              g_insideIdStreak, g_inside ? 1 : 0, g_stationed ? 1 : 0);
}

// bg station [wait|patrol|off] [N]: set mode/count, or (no args) dump the state.
void labStation(int mode, int count) {
    const double now = util::now();
    if (mode >= 0) {
        g_station = clampi(mode, 0, 2);
        if (count >= 0) g_stationPatrol = clampi(count, 0, kMax);
        if (g_station == 0 && g_stationed) exitStation("lab off", now);
        g_dirty = true;
        save();
    }
    util::log("bg station: mode %s patrol %d r %d leash %d inside %d id %d pos %d neg %d skip %d entrance %d (%.1f %.1f %.1f) patrollers %d",
              kStationModes[clampi(g_station, 0, 2)], g_stationPatrol, g_stationRadius, g_stationLeash,
              g_inside ? 1 : 0, g_insideId, g_insidePos, g_insideNeg, g_stationSkipVisit ? 1 : 0,
              g_haveEntrance ? 1 : 0, g_entrance.x, g_entrance.y, g_entrance.z, patrolCount());
    for (size_t i = 0; i < g_guards.size(); ++i) {
        const Guard& g = g_guards[i];
        if (!ent::exists(g.ped)) continue;
        util::log("bg station:   %zu %s %s post %.1f %.1f %.1f wp %d dist %.1f", i, ref(g.ped).c_str(),
                  stationName(g.station), g.post.x, g.post.y, g.post.z, g.wp,
                  g.station == Guard::Station::None ? -1.f : engine::dist(ent::position(g.ped), g.post));
    }
}

// bg arm / bg rearm: the chosen loadout and what each guard carries of it, then arm them again.
void labArm() {
    const int set = weaponSet();
    util::log("bg arm: chosen %d (%s), %d guards", g_weapon, weaponName(set), int(g_guards.size()));
    for (const Guard& g : g_guards) {
        if (!ent::exists(g.ped)) continue;
        int kept = 0;
        for (uint32_t w : g.kit) kept += wp::carries(g.ped, w) ? 1 : 0;
        util::log("bg arm: %s kit %s, %d of it carried, holding %08X%s", ref(g.ped).c_str(), hashes(g.kit).c_str(), kept,
                  wp::held(g.ped), g.arming ? ", arming" : "");
    }
    armAll("Arming bodyguards");
}

void labRearm() {
    util::log("bg rearm: %d guards, chosen %d", int(g_guards.size()), g_weapon);
    armAll("Arming bodyguards");
}

// bg path: one line per guard with the climb settings, state reads and last raw shape-test cells.
void labPath() {
    const double now = util::now();
    util::log("bg path: climb %d drop %d avoidWater %d giveup %d", g_climb, g_drop, g_avoidWater ? 1 : 0, g_climbGiveup);
    for (const Guard& g : g_guards) {
        if (!ent::exists(g.ped)) continue;
        const wd::ShapeResult& p = g.climbProbe;
        util::log("bg path: %s climb %d drop %d avoidWater %d climbing %d vaulting %d falling %d ragdoll %d height %.2f water %d swimming %d pace %d stuck %.1f tries %d last %.1f givenUp %d answered %d status %d hit %d hitRaw %016llX:%016llX end %016llX:%016llX normal %016llX:%016llX ent %016llX:%016llX dist %.2f point %.1f %.1f %.1f",
                  g.name.c_str(), g_climb, g_drop, g_avoidWater ? 1 : 0, pd::isClimbing(g.ped) ? 1 : 0,
                  pd::isVaulting(g.ped) ? 1 : 0, pd::isFalling(g.ped) ? 1 : 0, pd::isRagdoll(g.ped) ? 1 : 0,
                  pd::heightAboveGround(g.ped), pd::inWater(g.ped) ? 1 : 0, pd::isSwimming(g.ped) ? 1 : 0,
                  g.followPace, g.stuckSince > 0 ? now - g.stuckSince : 0.0, g.climbTries,
                  g.climbAt > 0 ? now - g.climbAt : -1.0, g.climbGivenUp ? 1 : 0, p.answered ? 1 : 0, p.status,
                  p.hit ? 1 : 0, (unsigned long long)p.hitRaw[0], (unsigned long long)p.hitRaw[1],
                  (unsigned long long)p.endRaw[0], (unsigned long long)p.endRaw[1],
                  (unsigned long long)p.normalRaw[0], (unsigned long long)p.normalRaw[1],
                  (unsigned long long)p.entityRaw[0], (unsigned long long)p.entityRaw[1], p.distance,
                  p.point.x, p.point.y, p.point.z);
    }
}

// bg climb on|off|drop N: change the climb settings, re-apply to live guards, save.
void labClimb(const std::string& mode, int drop) {
    if (mode == "on") g_climb = 1;
    else if (mode == "off") g_climb = 0;
    else if (mode == "drop" && drop >= 0) g_drop = clampi(drop, 0, 3);
    applyClimbAll();
    save();
    util::log("bg path: climb %d drop %d avoidWater %d giveup %d", g_climb, g_drop, g_avoidWater ? 1 : 0, g_climbGiveup);
}

void dismissAll() {
    if (g_stationed) exitStation("dismissed", util::now());
    for (Guard& g : g_guards) {
        Handle p = g.ped;
        if (ent::exists(p)) ent::remove(p);
    }
    g_guards.clear();
    g_foes.clear();
    clearPursueMemo();
    save();
}

void spawnSquad(int n) { spawn(n); }

void logState() {
    const Handle m = wd::player();
    const Handle group = pd::groupOf(m);
    util::log("bg: me %s rel %08X group %s wanted %d foes %zu spacing %s %.1fx station %s (%d/%d r %d leash %d) inside %d climb %d drop %d water %d giveup %d%s build %u%s",
              ref(m).c_str(), pd::side(m), ref(group).c_str(), wd::wantedLevel(), g_foes.size(),
              kSpacingNames[clampi(g_spacing, 0, 3)], spacingScale(), kStationModes[clampi(g_station, 0, 2)],
              g_stationPatrol, patrolCount(), g_stationRadius, g_stationLeash, g_inside ? 1 : 0,
              g_climb, g_drop, g_avoidWater ? 1 : 0, g_climbGiveup,
              g_haveEntrance ? util::fmt(" entrance %.1f %.1f %.1f", g_entrance.x, g_entrance.y, g_entrance.z).c_str() : "",
              engine::build::id(), engine::build::known() ? "" : " (no table: using the newest)");
    for (const Foe& f : g_foes) {
        util::log("bg:   foe %s dist %.1f hp %d shoot %d ragdoll %d ordered %d seen %.1f s ago", ref(f.ped).c_str(),
                  engine::dist(ent::position(f.ped), ent::position(m)), ent::health(f.ped), pd::isShooting(f.ped) ? 1 : 0,
                  pd::isRagdoll(f.ped) ? 1 : 0, f.ordered ? 1 : 0, util::now() - f.seen);
    }
    for (const Guard& g : g_guards) {
        if (!ent::exists(g.ped)) continue;
        // The combat settings as the game holds them now: 1 1 0 0 0 and last-man 0 mean the stand-and-shoot style stuck.
        util::log("bg:   %s alwaysFight %d noFlee %d overwhelmed %d alwaysFlee %d cover %d lastMan %.2f move %d regroup %d",
                  ref(g.ped).c_str(), cb::flag(g.ped, cb::Flag::AlwaysFight), cb::flag(g.ped, cb::Flag::DisableFleeFromCombat),
                  cb::flag(g.ped, cb::Flag::CanBeOverwhelmed), cb::flag(g.ped, cb::Flag::AlwaysFlee), cb::flag(g.ped, cb::Flag::UseCover),
                  cb::value(g.ped, cb::Float::ChanceOfLastManFleeFromCombat), cb::movement(g.ped), g.regrouping ? 1 : 0);
        const double now = util::now();
        const int turned = int(std::count_if(g.turns.begin(), g.turns.end(), [now](double t) { return now - t <= 30.0; }));
        util::log("bg:   %s fighting you %d, turned on you %d times in 30 s, stepping aside %d, last hit you %.1f s ago",
                  ref(g.ped).c_str(), pd::inCombatWith(g.ped, m) ? 1 : 0, turned, g.stepping ? 1 : 0,
                  g.hurtYouAt > 0 ? now - g.hurtYouAt : -1.0);
        const Handle pursuit = g.pursue;
        const float pursueD = pursuit.valid() && ent::exists(pursuit) ? engine::dist(ent::position(pursuit), ent::position(m)) : -1.f;
        util::log("bg: %s %s pace %d flee %d dead %d member %d rel %08X relToMe %d dist %.1f hp %d veh %d combat %d target %s pursue %s %s/%s %.0f m station %s post %.1f %.1f %.1f postDist %.1f wp %d climb %d/%d",
                  g.name.c_str(), ref(g.ped).c_str(), g.followPace, pd::isFleeing(g.ped) ? 1 : 0, ent::isDead(g.ped) ? 1 : 0,
                  pd::inGroup(g.ped, group) ? 1 : 0, pd::side(g.ped), pd::relationTo(g.ped, m),
                  engine::dist(ent::position(g.ped), ent::position(m)), ent::health(g.ped), pd::vehicleUsing(g.ped).valid() ? 1 : 0,
                  g.target.valid() && pd::inCombatWith(g.ped, g.target) ? 1 : 0, g.target.valid() ? ref(g.target).c_str() : "-",
                  pursuit.valid() ? ref(pursuit).c_str() : "-", pursueKindName(g.pursueKind), pursuePhaseName(g.pursuePhase), pursueD,
                  stationName(g.station), g.post.x, g.post.y, g.post.z,
                  g.station == Guard::Station::None ? -1.f : engine::dist(ent::position(g.ped), g.post), g.wp,
                  g.climbTries, g.climbGivenUp ? 1 : 0);
    }
    const double memoNow = util::now();
    std::string memo;
    for (const PursueMemo& m : g_pursueMemo) {
        if (m.until <= memoNow) continue;
        if (!memo.empty()) memo += " | ";
        memo += util::fmt("%s %s f%d %s %.0fs", ref(m.target).c_str(), pursueKindName(m.kind), m.failures,
                          m.squad ? "squad" : "guard", m.until - memoNow);
    }
    util::log("bg: pursue memo %s", memo.empty() ? "none" : memo.c_str());
}

// One line, up to ten peds: the ESP flags and the side/group values behind the auto-attack's skip decisions.
void logEsp() {
    const Handle me = wd::player();
    const Handle group = pd::groupOf(me);
    std::string s = util::fmt("bg esp: option %d pedEsp %d range %d m mySide %08X", g_espAssault ? 1 : 0,
                              visuals::pedEspOn() ? 1 : 0, visuals::pedEspRange(), pd::side(me));
    if (visuals::pedEspOn()) {
        int n = 0;
        visuals::forPeds([&](const visuals::PedFlags& h) {
            if (n >= 10) return;
            Handle p = h.h;
            s += util::fmt(" | %s %.1f hostile %d shooting %d inGroup %d side %08X group %s", ref(p).c_str(), h.d,
                           h.hostile ? 1 : 0, h.shooting ? 1 : 0, group.valid() && pd::inGroup(p, group) ? 1 : 0,
                           pd::side(p), ref(group).c_str());
            ++n;
        });
    }
    util::log("%s", s.c_str());
}

// Rows shared by the root page and Hire / Orders, so the most-used ones are one press from the root and the same
// wherever they are.
void spawnSquadRow(ui::Menu& m) {
    m.action("Spawn Squad", "Hire the squad above. They spawn in formation around you, or in your vehicle's free seats.",
             [] { spawn(g_count); });
}

void squadSizeRow(ui::Menu& m) {
    m.integer("Squad Size", &g_count, 1, kMax, 1, "%d", "How many Spawn Squad hires.");
}

// bg_weapon keeps the choice (state.ini), so Remember Options doesn't keep a second copy.
void weaponsRow(ui::Menu& m, const std::vector<std::string>& names) {
    const int sets = pd::weaponSetCount();
    g_weaponChoice = g_weapon == kWeaponNone ? sets + 1 : g_weapon == kWeaponMelee ? sets : g_weapon;
    if (g_weaponChoice < 0 || g_weaponChoice > sets + 1) g_weaponChoice = std::min(kDefaultWeaponSet, std::max(0, sets - 1));
    m.list("Weapons", &g_weaponChoice, names,
           "What every guard carries. Basic: a pump shotgun and a pistol. Gunslinger: two revolvers. Heavy: an assault "
           "rifle, a combat shotgun and a .50 pistol. Stealth: a compact SMG and a compact pistol. Melee: a machete. "
           "Own Weapons: what it was hired with.",
           [] {
               const int n = pd::weaponSetCount();
               g_weapon = g_weaponChoice == n ? kWeaponMelee : g_weaponChoice > n ? kWeaponNone : g_weaponChoice;
               armAll("Arming bodyguards");
               save();
           })
        .noSave();
}

// The ped you aim at, for the two aimed orders; the log says which of the three ways found one (or that none did).
Handle aimedTarget() {
    const Handle t = wd::recentAimedPed(20.0);
    if (ent::isPed(t) && !pd::isPlayer(t)) return t;
    int free = 0, lock = 0, cone = 0, how = 0;
    wd::aimDiagnostics(&free, &lock, &cone, &how);
    util::log("bodyguards: no aimed ped (free aim %d, lock-on %d, cone %d)", free, lock, cone);
    return Handle{};
}

void attackAimedTargetRow(ui::Menu& m) {
    m.action("Attack Aimed Target", "Aim at a ped, open the menu and press this within 20 s: every guard "
                                    "attacks it until it's dead.", [] {
        const Handle t = aimedTarget();
        if (!t.valid() || isGuard(t)) return util::notify("Aim at a ped first, then press this");
        const double now = util::now();
        markFoe(t, now, true);
        int n = 0;
        for (Guard& g : g_guards) if (g.deadAt == 0 && ent::exists(g.ped)) { fight(g, t, now, true); ++n; }
        util::notify(n ? "Guards attacking" : "You have no bodyguards");
    });
}

void followMeRow(ui::Menu& m) {
    m.action("Follow Me", "Call off every fight and fall in behind you. They still defend you if attacked again.", [] {
        g_hold = false;
        const double now = util::now();
        if (g_stationed) exitStation("follow me", now);
        g_foes.clear();
        for (Guard& g : g_guards) {
            if (g.deadAt != 0 || !ent::exists(g.ped)) continue;
            endPursuit(g, "follow me", now);
            g.target = Handle{};
            g.followPace = 0;
            g.regrouping = g.stepping = false;
            pd::clearTasks(g.ped, false);
        }
        regroup();
        ui::refresh();
    });
}

void holdPositionRow(ui::Menu& m) {
    m.action("Hold Position", "They stay where they are and guard the spot until you say Follow Me.", [] {
        if (g_stationed) exitStation("hold position", util::now());
        g_hold = true;
        for (Guard& g : g_guards) {
            if (g.deadAt != 0 || !ent::exists(g.ped)) continue;
            pd::leaveGroup(g.ped);
            g.followPace = 0;
            pd::standStill(g.ped);
        }
        ui::refresh();
    }).exp();
}

void bringGuardsRow(ui::Menu& m) {
    m.action("Bring Guards to Me", "Move every guard into formation around you.", [] {
        if (g_stationed) exitStation("brought to you", util::now());
        const Handle me = wd::player();
        int slot = 0;
        for (Guard& g : g_guards) {
            if (g.deadAt != 0 || !ent::exists(g.ped)) continue;
            if (pd::vehicleUsing(g.ped).valid()) { ++slot; continue; }
            ent::teleport(g.ped, slotPos(me, slot++));
            ent::setHeading(g.ped, ent::heading(me));
        }
    });
}

void healGuardsRow(ui::Menu& m) {
    m.action("Heal Bodyguards", "Restore injured guards to full health without changing their toughness or orders.", [] {
        const Handle player = wd::player();
        int living = 0, injured = 0, healed = 0;
        for (const Guard& g : g_guards) {
            const Handle p = g.ped;
            if (g.deadAt != 0 || p == player || !ent::exists(p) || !ent::isPed(p) || pd::isKilled(p)) continue;
            const int hp = ent::health(p), limit = ent::maxHealth(p);
            if (hp <= 0 || limit <= 0) continue;
            ++living;
            util::log("bodyguards: heal: %s has %d of %d", g.name.c_str(), hp, limit);
            if (hp >= limit) continue;
            ++injured;
            // setHealth also replaces the maximum. Keep this guard's own limit.
            ent::setHealthBy(p, limit, {});
            if (ent::health(p) >= limit) ++healed;
        }
        if (!living) util::notify("No living bodyguards to heal");
        else if (!injured) util::notify("All bodyguards are already at full health");
        else util::notify("Bodyguards healed: %d of %d", healed, injured);
    }).markNew("0.15.0");
}

void dismissAllRow(ui::Menu& m) {
    m.action("Dismiss All", "Send every bodyguard away (they're removed).", [] {
        const size_t n = g_guards.size();
        dismissAll();
        util::notify(n ? "Bodyguards dismissed" : "You have no bodyguards");
    });
}

// Targets & Pursuit's live count: every Ped ESP ped asked whether it fights a guard is up to 7 game calls, so the
// text is worked out twice a second, not every frame the page is open.
std::string pursuitStatus() {
    static std::string s_text;
    static double s_at = -1;
    const double now = util::now();
    if (now - s_at < 0.5 && now >= s_at) return s_text;
    s_at = now;
    int gang = 0, hostile = 0;
    if (visuals::pedEspOn()) {
        const int radius = gangRadius();
        const Vec3 here = ent::position(wd::player());
        std::vector<Handle> counted;
        visuals::forPeds([&](const visuals::PedFlags& p) {
            if (p.dead || p.d > float(radius)) return;
            const bool gangPed = p.cat == visuals::kPedCatGang;
            const bool hostilePed = p.hostile || p.shooting || inCombatWithSquad(p.h);
            if (!gangPed && !hostilePed) return;
            counted.push_back(p.h);
            gang += gangPed ? 1 : 0;
            hostile += hostilePed ? 1 : 0;
        });
        for (const Foe& f : g_foes) {
            if (!ent::exists(f.ped) || engine::dist(ent::position(f.ped), here) > float(radius)) continue;
            if (std::find(counted.begin(), counted.end(), f.ped) == counted.end()) ++hostile;
        }
    }
    s_text = util::fmt(i18n::tr("%d gang, %d hostile in range, %d pursuing").c_str(), gang, hostile, pursuingCount());
    return s_text;
}

int buildMenu() {
    const int id = ui::create("Bodyguards", "bodyguards");
    const char* const* setNames = pd::weaponSetNames();
    std::vector<std::string> presets, weaponsL(setNames, setNames + pd::weaponSetCount()), health(kHealthNames, kHealthNames + 4);
    for (const Preset& p : kPresets) presets.push_back(p.label);
    weaponsL.push_back("Melee");
    weaponsL.push_back("Own Weapons");
    const std::vector<std::string> spacing(kSpacingNames, kSpacingNames + 4);

    // Rows that were on the Bodyguards page before it was split (0.14.0) keep its Remember Options name
    // (rememberUnder), so what was kept comes back. Pages whose values Bodyguards keeps itself (bg_* in state.ini) are
    // left out of Remember Options.
    const int status = ui::create("Status");
    const int hire = ui::create("Hire");
    const int orders = ui::create("Orders");
    const int behaviour = ui::create("Behaviour");
    const int targets = ui::create("Targets & Pursuit");
    const int station = ui::create("When You Go Inside");
    const int climb = ui::create("Climb & Vault");
    const int guards = ui::create("Your Guards");

    ui::get(status).rebuild = [](ui::Menu& m) {
        m.info("Orders", "Hold Position or Follow Me.", [] {
            if (g_hold) return i18n::tr("Holding position");
            if (g_stationed) return i18n::tr(g_station == 2 ? "Patrolling outside" : "Waiting outside");
            if (g_inside) return i18n::tr("You are inside");
            return i18n::tr("Following you");
        }).info("Guards", "Guards alive and the squad limit.", [] { return util::fmt("%d / %d", alive(), kMax); });
    };

    ui::get(hire).rebuild = [presets, weaponsL, health](ui::Menu& m) {
        m.list("Guard Type", &g_preset, presets, "Which guards you hire. No police: they'd turn on you when you're "
                                                 "wanted.")
            .rememberUnder("bodyguards");
        weaponsRow(m, weaponsL);
        m.list("Toughness", &g_health, health, "Health of every guard, applied to the ones you have too.", [] { applyHealth(); })
            .rememberUnder("bodyguards");
        squadSizeRow(m);
        m.noSave();  // the root page's Squad Size keeps it
        spawnSquadRow(m);
        m.val([] { return util::fmt("%d / %d", alive(), kMax); })
            .action("Spawn One Bodyguard", "Hire a single guard.", [] { spawn(1); })
            .action("Recruit Aimed Ped", "Aim at a ped (not police), open the menu and press this within 20 s: they "
                                         "join you as a bodyguard.", [] {
                if (int(g_guards.size()) + g_pending >= kMax) return util::notify("You already have %d bodyguards", kMax);
                const Handle t = aimedTarget();
                if (!t.valid()) return util::notify("Aim at a ped first, then press this");
                if (isGuard(t)) return util::notify("That's already one of your bodyguards");
                if (pd::side(t) == copSide() || pd::homeSide(t) == copSide())
                    return util::notify("Police can't be bodyguards: the game turns them on you when you're wanted");
                Guard g;
                g.ped = t;
                g.name = models::prettyName(peds::nameOf(ent::model(t)));
                pd::clearTasks(t, false);
                enlist(t);
                if (g_guards.empty()) clearPursueMemo();
                g_guards.push_back(g);
                requestArm(g_guards.back());
                g_foes.erase(std::remove_if(g_foes.begin(), g_foes.end(), [&](const Foe& f) { return f.ped == t; }), g_foes.end());
                save();
                util::notify("%s works for you now", g.name.c_str());
            });
    };

    ui::get(orders).rebuild = [](ui::Menu& m) {
        attackAimedTargetRow(m);
        followMeRow(m);
        holdPositionRow(m);
        bringGuardsRow(m);
        dismissAllRow(m);
    };

    ui::get(behaviour).rebuild = [spacing](ui::Menu& m) {
        m.toggle("Defend You", &g_defend, "The squad spreads out beside you and shoots anyone shooting at you or "
                                          "them.")
            .rememberUnder("bodyguards")
            .toggle("Back Up Your Shots", &g_assist, "Whoever you shoot at joins that same fight.")
            .rememberUnder("bodyguards")
            .toggle("Ride With You", &g_rideAlong, "Get in your vehicle's free seats, and out when you get out.")
            .rememberUnder("bodyguards")
            .toggle("Keep Up", &g_keepUp, "A guard left behind after you teleport is put back beside you once the shooting stops.")
            .rememberUnder("bodyguards")
            .list("Formation Spacing", &g_spacing, spacing,
                  "How far guards keep from you while following. Tight stays close; Wide spreads them out. Fights and "
                  "pursuits aren't affected.",
                  [] {
                      g_spacing = clampi(g_spacing, 0, 3);
                      util::log("bodyguards: formation spacing %s (%.1fx)", kSpacingNames[g_spacing], spacingScale());
                      save();
                  })
            .noSave();
    };

    ui::get(targets).rebuild = [](ui::Menu& m) {
        m.toggle("Auto-attack Ped ESP Hostiles", &g_espAssault,
                 "Guards go after peds Ped ESP marks hostile, peds shooting, and peds fighting a guard, within Ped ESP's "
                 "range. Needs Visuals > Ped ESP on.",
                 [] { save(); })
            .info("Ped ESP Hostiles", "What Ped ESP sees for the auto-attack right now.", [] {
                if (!visuals::pedEspOn()) return i18n::tr("Ped ESP: off");
                int n = 0, hostile = 0, shooting = 0;
                visuals::forPeds([&](const visuals::PedFlags& p) {
                    ++n;
                    hostile += p.hostile ? 1 : 0;
                    shooting += p.shooting ? 1 : 0;
                });
                return util::fmt(i18n::tr("%d peds, %d hostile, %d shooting, %d m").c_str(), n, hostile, shooting, visuals::pedEspRange());
            })
            .toggle("Pursue Hostiles", &g_hostilePursue,
                    "Experimental: guards chase hostile peds and current foes instead of waiting for them to come close. "
                    "Needs Ped ESP on; uses Point Guards and Pursuit Radius.",
                    [] { save(); })
            .toggle("Pursue Gang Peds", &g_gangPursue,
                    "Experimental: guards go after gang members within the pursuit radius. All Gang starts fights with "
                    "peaceful gang members and can raise your wanted level. Needs Ped ESP on, with its Gangs category.",
                    [] { save(); })
            .list("Gang Targets", &g_gangTargets, {"All Gang", "Threatening Only"},
                  "All Gang: every gang member in range. Threatening Only: one that is hostile, shooting or fighting a guard.",
                  [] { save(); })
            .integer("Point Guards", &g_gangPoint, 1, kMax, 1, "%d",
                     "How many guards may chase at once. Anyone attacking you always comes first.",
                     [] { g_gangPoint = clampi(g_gangPoint, 1, kMax); save(); })
            .integer("Pursuit Radius", &g_gangRadius, 25, std::max(25, visuals::pedEspRange()), 5, "%d m",
                     "How far from you a pursuit may start or go on. Ped ESP's range is the most.",
                     [] { g_gangRadius = gangRadius(); save(); })
            .info("Pursuit", "Pursuit targets in range and guards pursuing.", [] { return pursuitStatus(); });
    };

    ui::get(station).rebuild = [](ui::Menu& m) {
        m.list("When You Go Inside", &g_station, {"Off", "Wait Outside", "Patrol"},
               "Off: they follow you in. Wait Outside: they hold the door. Patrol: some walk a loop around it. They rejoin "
               "you when you come out.",
               [] { g_dirty = true; save(); })
            .exp()
            .integer("Guards Who Patrol", &g_stationPatrol, 0, kMax, 1, "%d",
                     "How many walk the loop. Zero: everyone waits at the door.",
                     [] { g_stationPatrol = clampi(g_stationPatrol, 0, kMax); g_dirty = true; save(); })
            .exp()
            .integer("Patrol Radius", &g_stationRadius, 2, 15, 1, "%d m",
                     "How far from the door the loop reaches. A point on a roof or past a drop is left out.",
                     [] { g_stationRadius = clampi(g_stationRadius, 2, 15); g_dirty = true; save(); })
            .exp()
            .integer("Defend Radius", &g_stationLeash, 10, 60, 5, "%d m",
                     "How far from its post a guard goes after a threat while you're inside.",
                     [] { g_stationLeash = clampi(g_stationLeash, 10, 60); g_dirty = true; save(); })
            .exp();
    };

    ui::get(climb).rebuild = [](ui::Menu& m) {
        m.list("Climb & Vault", &g_climb, {"Off", "On"},
               "A guard stuck behind a wall or fence climbs or vaults it.",
               [] {
                   g_climb = clampi(g_climb, 0, 1);
                   applyClimbAll();
                   save();
                   util::log("bodyguards: climb %s", g_climb ? "on" : "off");
               })
            .exp()
            .integer("Drop From Ledges", &g_drop, 0, 3, 1, "%d m", "How far a stuck guard may drop down. 0: never.",
                     [] { g_drop = clampi(g_drop, 0, 3); save(); })
            .exp()
            .toggle("Avoid Water", &g_avoidWater, "No climbing or dropping in water.", [] { save(); })
            .exp()
            .integer("Climb Give Up", &g_climbGiveup, 2, 10, 1, "%d s",
                     "How long a stuck guard keeps trying before it goes back to following you.",
                     [] { g_climbGiveup = clampi(g_climbGiveup, 2, 10); save(); })
            .exp();
    };

    ui::get(guards).rebuild = [](ui::Menu& m) {
        healGuardsRow(m);
        int n = 0;
        for (const Guard& g : g_guards) {
            if (!ent::exists(g.ped)) continue;
            const Handle p = g.ped;
            const bool dead = g.deadAt != 0;
            m.info(util::fmt("%d. %s", ++n, g.name.c_str()), "One of your bodyguards: health and distance.", [p, dead] {
                if (dead || !ent::exists(p) || ent::isDead(p)) return i18n::tr("Down");
                return util::fmt("HP %d  %.0f m", ent::health(p), engine::dist(ent::position(p), ent::position(wd::player())));
            });
        }
    };

    ui::get(id).rebuild = [status, hire, orders, behaviour, targets, station, climb, guards, weaponsL](ui::Menu& m) {
        spawnSquadRow(m);
        squadSizeRow(m);
        weaponsRow(m, weaponsL);
        attackAimedTargetRow(m);
        followMeRow(m);
        holdPositionRow(m);
        bringGuardsRow(m);
        healGuardsRow(m);
        dismissAllRow(m);
        m.link("Status", status, "How the squad is doing right now.")
            .val([] { return util::fmt("%d / %d", alive(), kMax); })
            .link("Hire", hire, "Spawn or recruit guards, and choose what they carry.")
            .link("Orders", orders, "Attack, follow, hold, come back or dismiss.")
            .link("Behaviour", behaviour, "Defend, back up your shots, ride along, keep up and formation spacing.")
            .val([] { return i18n::tr(g_defend ? "Defend on" : "Defend off"); })
            .link("Targets & Pursuit", targets, "Ped ESP hostiles, pursuits, gang targets and the pursuit radius.")
            .val([] { return util::fmt(i18n::tr("Pursuing %d").c_str(), pursuingCount()); })
            .link("When You Go Inside", station, "What guards do while you're inside: wait at the door, or patrol.")
            .val([] { return i18n::tr(g_station == 2 ? "Patrol" : g_station == 1 ? "Wait Outside" : "Off"); })
            .exp()
            .link("Climb & Vault", climb, "Let stuck guards climb, vault and drop from ledges.")
            .val([] { return i18n::tr(g_climb ? "On" : "Off"); })
            .exp()
            .link("Your Guards", guards, "Every bodyguard's health and distance.")
            .val([] { return util::fmt("%d", alive()); });
    };
    for (int p : {targets, station, climb}) ui::get(p).remember = false;
    return id;
}

void tick(double now) {
    if (!g_loaded) {
        if (!wd::player().valid()) return;
        loadSaved();
    }
    if (g_dirty) {
        g_dirty = false;
        if (ui::isOpen()) ui::refresh();
    }
    if (g_guards.empty()) return;
    if (now < g_nextThink) return;
    g_nextThink = now + 0.25;
    think(now);
}

}  // namespace bodyguards
