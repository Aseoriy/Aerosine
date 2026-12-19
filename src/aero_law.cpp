// Aero Menu - Police: Stealth, Never Wanted's Clean Record and Cops Forget, ported from Saltline's law.rs / game.rs
// (the research, the offsets and the in-game checks are Saltline's, trainer46 to trainer50, 2026-12-08 to 12-12).
//
// What Kerosene already has stays its own: the wanted level and its lock, Never Wanted (stars held at 0), Police Ignore
// You and Everyone Ignores You, Heat (the search after a chase, from the police records) and Criminal Profile. Added here:
//
//   Stealth (EXP; Saltline: beta)  every ped, the law and the passing police ignore you and you make no noise; no crime
//        seen becomes an incident and no shocking event (gunfire, a crash) reaches the peds. Every half second the peds
//        near you have their reactions to lasting events blocked (a threat seen or heard, gunfire), and one already
//        fighting you is stopped; a ped you hurt is let go, to fight back. With stars on, every 4 s the wanted
//        incident's last-seen point is put 1.5 km from you, so the police search there and the stars run out as in an
//        escape. Off: every ped blocked is let go, the flags back (Kerosene's own Police Ignore / Everyone Ignores You
//        are left on when they're on). Natives only.
//   Clean Record (EXP; Saltline's Never Wanted: beta)  rides on Kerosene's Never Wanted (turning it on turns that on):
//        while both are on, no new incident is made, and whenever stars or a wanted incident remain the wanted level, the
//        crime record and the witnesses are cleared and the police's descriptions of you made void (Cops Forget's look
//        and vehicle), so nothing comes back when Never Wanted goes off. Natives, plus Cops Forget when it's usable.
//   Cops Forget (Saltline: works)  your vehicle, your outfit, who you are, your whole look: the police's descriptions of
//        you made void through the game's own recognition checks (game functions by RVA, build 1.0.2.1 only); where you
//        were last seen: the wanted incident's last-seen point 1.5 km away (natives). The wanted level stays.
//
// How the game keeps what the police know (1.0.2.1, Saltline law.rs): each ped has a law record (0x144F68B80, from the
// entity's id at +0x9C) with a slot per law faction; a slot holds a person description (0x60 bytes, in use when byte
// +0x5E is 1) and a vehicle description (in use when bit 0 of its +0x40 is set), and witnesses keep their own of the
// same shapes. The recognition checks (0x142DC4940 vehicle, 0x142DC4350 appearance, 0x1410AA230 identity) return the
// description that best matches the ped now; the record's own faction is at +0xCC00. A description is made void by
// clearing its in-use mark; the outfit or the identity alone by zeroing that group's fields. None of the law natives
// touch these (trainer47), hence the game functions.
//
// Safety: the RVA parts run only when the image's build stamp and size are 1.0.2.1's (the build Saltline's RVAs were
// read from) and every function's first bytes match; otherwise they stay off, logged once, and the native parts still
// work. Every raw read and write, and every call into the game's code, is under SEH; a fault turns Cops Forget off for
// the session. Writes go only to descriptions the game's own checks returned, after a VirtualQuery check.
#include "kerosene.h"
#include "aero_law.h"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

namespace aerolaw {
namespace {

// ---- natives (1.0.2.1 ids, names and argument shapes as Saltline's game/n.rs reads them from the handlers) ----------
constexpr uint64_t kDisableIncidentsThisFrame = 0x6BB683296837DCDBull;  // () no law incident this frame
constexpr uint64_t kSuppressShockingEvents = 0xB1B1B1967B66B052ull;     // () no shocking event next frame
constexpr uint64_t kBlockNonTemporaryEvents = 0x9268240B607556B2ull;    // (ped, bool)
constexpr uint64_t kEveryoneIgnore = 0x76DA47ADCB9CF589ull;             // (ped, bool)
constexpr uint64_t kPoliceIgnore = 0x3CDC5451252F7504ull;               // (ped, bool)
constexpr uint64_t kLawIgnorePed = 0x3C5C1656AED113D2ull;               // (ped, bool) _SET_LAW_IGNORE_PED
constexpr uint64_t kAmbientLawIgnorePed = 0xE34DDDDEB5DCE9F9ull;        // (ped, bool) _SET_AMBIENT_LAW_IGNORE_PED
constexpr uint64_t kNoiseMultiplier = 0x77F2547ADB18F370ull;            // (player, float)
constexpr uint64_t kGetWantedLevel = 0xF6740262543ACD06ull;             // (ped) -> stars
constexpr uint64_t kClearWantedLevel = 0x6D738559B1B46693ull;           // (ped)
constexpr uint64_t kDisableWantedLevel = 0xC6E004E4798B2EC7ull;         // (ped, bool)
constexpr uint64_t kClearCrimeRecord = 0xDE5E897C76041647ull;           // (ped, int)
constexpr uint64_t kAbsolveFromWitnesses = 0x18C604751D80CE34ull;       // (ped, int, int)
constexpr uint64_t kAbsolveCrimes = 0x86C2F731EA528E4Dull;              // (ped, int, two cells)
constexpr uint64_t kWantedIncidentForPed = 0xC6083B9EAAA46238ull;       // (ped, faction, bool) -> incident (< 0 none)
constexpr uint64_t kIncidentPosition = 0x0AD17D3FEACC4526ull;           // (incident, bool) -> where the law saw the ped
constexpr uint64_t kSetIncidentLastSeen = 0xF851225DB2846A9Dull;        // (incident, vector): the search starts anew there
constexpr uint64_t kIsPedInCombat = 0x9959D871B7A60E03ull;              // (ped, target) -> bool
constexpr uint64_t kClearPedTasks = 0xE9500D321E10C3EDull;              // (ped, bool, bool)
constexpr uint64_t kRemoveTarget = 0xC2735C01B8F8163Dull;               // (ped, target)
constexpr uint64_t kDamagedBy = 0xEEBC537984918413ull;                  // (entity, by, bool, bool) -> bool
constexpr uint64_t kDeadOrDying = 0x7736AFC7CCE82124ull;                // (ped, bool) -> bool

constexpr float kLureFar = 1500.f;     // m: where the police are sent to look
constexpr float kLureNear = 500.f;     // m: a lure this close to you is moved again
constexpr int kMaxBlocked = 400;

bool has(uint64_t id) { return game::nativeOk(id); }
template <typename... A>
void call(uint64_t id, A... a) {
    if (has(id)) vh::invoke<void>(id, a...);
}
bool yes(uint64_t id, const Ped& a, const Ped& b) { return has(id) && vh::invoke<BOOL>(id, a, b) != FALSE; }

int starsOf(const Ped& p) { return has(kGetWantedLevel) ? vh::invoke<int>(kGetWantedLevel, p) : 0; }
int incidentOf(const Ped& p) { return has(kWantedIncidentForPed) ? vh::invoke<int>(kWantedIncidentForPed, p, 0, FALSE) : -1; }
Vector3 incidentPos(int incident) { return has(kIncidentPosition) ? vh::invoke<Vector3>(kIncidentPosition, incident, TRUE) : Vector3{}; }
bool zero(const Vector3& v) { return v.x == 0.f && v.y == 0.f && v.z == 0.f; }
float dist2d(const Vector3& a, const Vector3& b) { return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y)); }

// Where the police are sent when they lose where they saw you (at `me`, seen at `seen`): 1.5 km from you, on past the
// place they saw you (east when that is where you are).
Vector3 farFrom(const Vector3& me, const Vector3& seen) {
    const float dx = seen.x - me.x, dy = seen.y - me.y, len = std::sqrt(dx * dx + dy * dy);
    const float ux = len > 1.f ? dx / len : 1.f, uy = len > 1.f ? dy / len : 0.f;
    Vector3 to = me;
    to.x = me.x + ux * kLureFar;
    to.y = me.y + uy * kLureFar;
    return to;
}

// ==== Cops Forget: the game's recognition checks, by RVA (build 1.0.2.1) =============================================
constexpr uint32_t kImageSize = 0x0B06D000u;
struct Code {
    const char* name;
    uint32_t rva;
    uint8_t n;
    uint8_t head[24];
};
// Offsets and first bytes as Saltline's law.rs has them.
const Code kResolvePed = {"ped lookup", 0x0526E340u, 6, {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8}};
const Code kRecord = {"law record lookup", 0x04F68B80u, 14,
                      {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00, 0x75, 0x3A}};
const Code kVehicleCheck = {"vehicle recognition", 0x02DC4940u, 19,
                            {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x88,
                             0x00, 0x00, 0x00}};
const Code kAppearanceCheck = {"appearance recognition", 0x02DC4350u, 21,
                               {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xA0, 0x00,
                                0x00, 0x00, 0x40, 0x8A, 0xAC, 0x24}};
const Code kIdentityCheck = {"identity recognition", 0x010AA230u, 21,
                             {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0xA0, 0x00,
                              0x00, 0x00, 0x40, 0x8A, 0xAC, 0x24}};
const Code* const kCode[] = {&kResolvePed, &kRecord, &kVehicleCheck, &kAppearanceCheck, &kIdentityCheck};

constexpr uintptr_t kEntityId = 0x9C;        // an entity's id
constexpr uintptr_t kOwnFaction = 0xCC00;    // the record's own law faction
constexpr uintptr_t kPersonInUse = 0x5E;     // a person description's in-use byte (1)
constexpr uintptr_t kVehicleInUse = 0x40;    // a vehicle description's in-use byte (bit 0)
constexpr int kMost = 128;                   // descriptions of one kind found at most
// A person description's two fill groups (Saltline trainer49): what the ped wears (the appearance check reads +0x00 to
// +0x18) and who the ped is (the identity check reads +0x20 to +0x28 with three of the clothes' fields).
constexpr uintptr_t kOutfitFields[] = {0x00, 0x04, 0x08, 0x0C, 0x10, 0x14, 0x18, 0x1C, 0x48, 0x4C, 0x50};
constexpr uintptr_t kIdentityFields[] = {0x20, 0x24, 0x28, 0x34, 0x38, 0x3C, 0x40, 0x44, 0x54};

enum Kind { kVehicle, kAppearance, kIdentity };
const Code& codeOf(Kind k) { return k == kVehicle ? kVehicleCheck : k == kAppearance ? kAppearanceCheck : kIdentityCheck; }
uintptr_t inUseAt(Kind k) { return k == kVehicle ? kVehicleInUse : kPersonInUse; }
uint8_t inUseBits(Kind k) { return k == kVehicle ? uint8_t(1) : uint8_t(0xFF); }

int g_state = 0;  // 0 not checked, 1 usable, -1 off (g_why)
std::string g_why;
uintptr_t g_base = 0;

#if defined(_WIN32) && defined(_MSC_VER)
// ---- guarded access (no C++ objects in these: SEH rules) -------------------------------------------------------------
bool peek(uintptr_t p, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(p), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool poke8(uintptr_t p, uint8_t v) {
    __try {
        *reinterpret_cast<volatile uint8_t*>(p) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool poke32(uintptr_t p, uint32_t v) {
    __try {
        *reinterpret_cast<volatile uint32_t*>(p) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
using ResolveFn = uintptr_t (*)(const void* ref);
using RecordFn = uintptr_t (*)(uint32_t id);
using CheckFn = uintptr_t (*)(uintptr_t record, uint32_t faction, float* match, uint32_t own, uint8_t witnesses, uint8_t near);
bool callResolve(uintptr_t fn, const void* ref, uintptr_t* out) {
    __try {
        *out = reinterpret_cast<ResolveFn>(fn)(ref);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool callRecord(uintptr_t fn, uint32_t id, uintptr_t* out) {
    __try {
        *out = reinterpret_cast<RecordFn>(fn)(id);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool callCheck(uintptr_t fn, uintptr_t record, uint32_t faction, float* match, uintptr_t* out) {
    __try {
        // The arguments the recognition natives pass (ped 0 1 . 1 1) once faction 0 is the record's own.
        *out = reinterpret_cast<CheckFn>(fn)(record, faction, match, 1, 1, 1);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// [p, p + n) is committed memory we may read (write: and write), page by page.
bool mapped(uintptr_t p, size_t n, bool write) {
    const uintptr_t end = p + n;
    while (p < end) {
        MEMORY_BASIC_INFORMATION mi{};
        if (!VirtualQuery(reinterpret_cast<const void*>(p), &mi, sizeof mi) || mi.State != MEM_COMMIT) return false;
        if (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
        const DWORD ok = write ? (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)
                               : (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ |
                                  PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY);
        if (!(mi.Protect & ok)) return false;
        const uintptr_t next = reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize;
        if (next <= p) return false;
        p = next;
    }
    return true;
}
#else
// The simulator has no game image: Cops Forget stays off there (check() says so).
bool peek(uintptr_t, void*, size_t) { return false; }
bool poke8(uintptr_t, uint8_t) { return false; }
bool poke32(uintptr_t, uint32_t) { return false; }
bool callResolve(uintptr_t, const void*, uintptr_t*) { return false; }
bool callRecord(uintptr_t, uint32_t, uintptr_t*) { return false; }
bool callCheck(uintptr_t, uintptr_t, uint32_t, float*, uintptr_t*) { return false; }
bool mapped(uintptr_t, size_t, bool) { return false; }
#endif

template <typename T>
bool get(uintptr_t p, T* out) { return mapped(p, sizeof(T), false) && peek(p, out, sizeof(T)); }

// The build and the code, checked once a session; off (and logged once) when anything differs.
bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
#if defined(_WIN32) && defined(_MSC_VER)
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !peek(g_base + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !peek(g_base + pe + 8, &stamp, 4) ||
        !peek(g_base + pe + 0x18 + 0x38, &size, 4)) {
        g_why = "the game image can't be read";
    } else if (stamp != KEROSENE_GAME_BUILD || size != kImageSize) {
        g_why = util::fmt("it needs game build 1.0.2.1 (this one is %08X, %08X bytes)", stamp, size);
    } else {
        for (const Code* c : kCode) {
            uint8_t now[24] = {};
            if (!mapped(g_base + c->rva, c->n, false) || !peek(g_base + c->rva, now, c->n) || memcmp(now, c->head, c->n) != 0) {
                g_why = util::fmt("the game's %s isn't as expected (another mod may have changed it)", c->name);
                break;
            }
        }
    }
#else
    g_why = "it needs the game (not the simulator)";
#endif
    if (g_why.empty()) {
        g_state = 1;
        util::log("police: Cops Forget on (image %llX)", (unsigned long long)g_base);
    } else {
        util::log("police: Cops Forget off: %s; Stealth, Clean Record and Where You Were Last Seen still work", g_why.c_str());
    }
    return g_state > 0;
}

void fault(const char* where) {
    g_state = -1;
    g_why = util::fmt("a game function faulted (%s): off for this session", where);
    util::log("police: Cops Forget off: %s", g_why.c_str());
}

// The law record of ped p, as the recognition natives find it (0: none; *why says why).
uintptr_t recordOf(const Ped& p, std::string* why) {
    struct alignas(16) Ref { uint64_t a, b; };  // a ped's reference as scripts hold it (read by the engine only)
    const Ref ref{p.a, p.b};
    uintptr_t entity = 0, record = 0;
    uint32_t id = 0;
    if (!callResolve(g_base + kResolvePed.rva, &ref, &entity)) { fault("ped lookup"); *why = g_why; return 0; }
    if (!entity) { *why = "you're not there"; return 0; }
    if (!get(entity + kEntityId, &id)) { *why = "your ped can't be read"; return 0; }
    if (!callRecord(g_base + kRecord.rva, id, &record)) { fault("law record lookup"); *why = g_why; return 0; }
    if (!record || !mapped(record, kOwnFaction + 4, false)) { *why = "you have no law record"; return 0; }
    return record;
}

// The description of `kind` the game's check matches best now (0: none, or a fault).
uintptr_t best(uintptr_t record, Kind kind) {
    uint32_t faction = 0;
    if (!get(record + kOwnFaction, &faction)) return 0;
    float match = 0.f;
    uintptr_t d = 0;
    if (!callCheck(g_base + codeOf(kind).rva, record, faction, &match, &d)) { fault(codeOf(kind).name); return 0; }
    return d;
}

// Clears description d's in-use mark; its byte as it was in *was.
bool setAside(uintptr_t d, Kind kind, uint8_t* was) {
    const uintptr_t at = d + inUseAt(kind);
    return mapped(at, 1, true) && peek(at, was, 1) && poke8(at, uint8_t(*was & ~inUseBits(kind)));
}

// Every description of `kind` the check matches: each set aside so the next call finds the next, then all put back.
std::vector<uintptr_t> allOf(uintptr_t record, Kind kind) {
    std::vector<std::pair<uintptr_t, uint8_t>> found;
    while ((int)found.size() < kMost && g_state > 0) {
        const uintptr_t d = best(record, kind);
        if (!d) break;
        bool again = false;
        for (auto& f : found) again = again || f.first == d;
        uint8_t was = 0;
        if (again || !setAside(d, kind, &was)) break;
        found.push_back({d, was});
    }
    std::vector<uintptr_t> out;
    for (auto& f : found) {
        poke8(f.first + inUseAt(kind), f.second);  // back as it was
        out.push_back(f.first);
    }
    return out;
}

// The person descriptions matched as an appearance or as an identity.
std::vector<uintptr_t> personDescriptions(uintptr_t record) {
    std::vector<uintptr_t> out;
    for (Kind k : {kAppearance, kIdentity})
        for (uintptr_t d : allOf(record, k))
            if (std::find(out.begin(), out.end(), d) == out.end()) out.push_back(d);
    return out;
}

// Makes void every description of the kinds the checks match: how many.
int voidAll(uintptr_t record, std::initializer_list<Kind> kinds) {
    int n = 0;
    for (Kind kind : kinds) {
        std::vector<uintptr_t> seen;
        for (int i = 0; i < kMost && g_state > 0; ++i) {
            const uintptr_t d = best(record, kind);
            if (!d || std::find(seen.begin(), seen.end(), d) != seen.end()) break;
            seen.push_back(d);
            uint8_t was = 0;
            if (!setAside(d, kind, &was)) break;
            ++n;
        }
    }
    return n;
}

enum What { kForgetVehicle, kForgetOutfit, kForgetIdentity, kForgetLook };
const char* const kWhatLog[] = {"vehicle", "outfit", "identity", "look"};

// The police forget `what` of ped p: how many descriptions changed; -1 when it can't be done (*why).
int forget(const Ped& p, What what, std::string* why) {
    if (!check()) { *why = g_why; return -1; }
    if (!p.valid()) { *why = "you're not there"; return -1; }
    const uintptr_t record = recordOf(p, why);
    if (!record) return -1;
    int n = 0;
    if (what == kForgetVehicle) n = voidAll(record, {kVehicle});
    else if (what == kForgetLook) n = voidAll(record, {kAppearance, kIdentity});
    else {
        const uintptr_t* fields = what == kForgetOutfit ? kOutfitFields : kIdentityFields;
        const size_t count = what == kForgetOutfit ? sizeof kOutfitFields / sizeof *kOutfitFields
                                                   : sizeof kIdentityFields / sizeof *kIdentityFields;
        for (uintptr_t d : personDescriptions(record)) {
            for (size_t i = 0; i < count; ++i)
                if (mapped(d + fields[i], 4, true)) poke32(d + fields[i], 0);
            ++n;
        }
    }
    if (g_state < 0) { *why = g_why; return -1; }  // a fault on the way
    util::log("police: cops forget your %s: %d description(s) changed", kWhatLog[what], n);
    return n;
}

void forgetRow(What what) {
    static const char* const kThing[] = {"your vehicle", "your outfit", "who you are", "your look"};
    std::string why;
    const int n = forget(game::me(), what, &why);
    if (n < 0) return util::notify("Cops Forget is off: %s", i18n::tr(why).c_str());
    util::notify(n ? "The police forgot %s" : "The police didn't know %s", i18n::tr(kThing[what]).c_str());
}

bool lastSeenSupported() { return has(kWantedIncidentForPed) && has(kIncidentPosition) && has(kSetIncidentLastSeen); }

void forgetLastSeen() {
    const Ped p = game::me();
    if (!p.valid()) return;
    if (!lastSeenSupported()) return util::notify("Where You Were Last Seen needs natives this game build doesn't have");
    const int incident = incidentOf(p);
    const Vector3 was = incident >= 0 ? incidentPos(incident) : Vector3{};
    if (incident < 0 || zero(was)) {
        util::log("police: where you were seen: no incident (%d)", incident);
        return util::notify("The police are not looking for you");
    }
    const Vector3 to = farFrom(game::coords(p), was);
    vh::invoke<void>(kSetIncidentLastSeen, incident, to);
    util::log("police: where you were seen: incident %d, seen at (%.1f, %.1f, %.1f), now (%.1f, %.1f, %.1f)", incident,
              was.x, was.y, was.z, to.x, to.y, to.z);
    util::notify("The police lost where they saw you last");
}

// ==== Clean Record (on Kerosene's Never Wanted) =======================================================================
bool g_clean = false;
double g_nextClean = 0, g_nextHold = 0;
int g_cleanSaid = 0;

// When stars or a wanted incident remain (or `now`): the wanted level, the crime record and the witnesses cleared, and
// the police made to forget your look and vehicle.
void cleanRecord(const Ped& p, bool now) {
    const int stars = starsOf(p), incident = incidentOf(p);
    if (!now && stars == 0 && incident < 0) return;
    call(kClearWantedLevel, p);
    for (int which = 0; which < 2; ++which) call(kClearCrimeRecord, p, which);
    call(kAbsolveFromWitnesses, p, 0, 0);
    call(kAbsolveCrimes, p, 0, uint64_t(0), uint64_t(0));
    std::string why;
    int look = -1, car = -1;
    if (check()) {
        look = forget(p, kForgetLook, &why);
        car = forget(p, kForgetVehicle, &why);
    }
    if (g_cleanSaid < 30) {
        ++g_cleanSaid;
        util::log("police: clean record: %d star(s), incident %d, incident after %d; descriptions voided: look %d, vehicle %d",
                  stars, incident, incidentOf(p), look, car);
    }
}

void cleanChanged() {
    if (!g_clean) return util::notify("Clean Record off (Never Wanted stays as it is)");
    player::State& s = player::state();
    if (!s.neverWanted) {  // Kerosene's own switch, the way its row turns it on
        const player::State before = s;
        s.neverWanted = true;
        player::applyOffs(before);
    }
    const Ped p = game::me();
    if (p.valid()) cleanRecord(p, true);
    g_nextClean = 0;
    util::notify(check() ? "Clean Record on: your record, the witnesses and what the police know of you are cleared"
                         : "Clean Record on: your record and the witnesses are cleared (Cops Forget is off here)");
}

// ==== Stealth ===========================================================================================================
bool g_stealth = false;
bool g_stealthOn = false;  // the flags are set (on g_stealthPed)
Ped g_stealthPed;
double g_nextFlags = 0, g_nextPeds = 0, g_nextLure = 0;
std::vector<Ped> g_blocked, g_hurt;
int g_lureIncident = -1, g_lastStars = 0, g_said = 0;
Vector3 g_lureTo;

bool contains(const std::vector<Ped>& v, const Ped& e) { return std::find(v.begin(), v.end(), e) != v.end(); }

void flags(const Ped& p, bool on) {
    const player::State& s = player::state();  // Kerosene's own switches keep theirs on
    call(kEveryoneIgnore, p, BOOL(on || s.everyoneIgnore));
    call(kPoliceIgnore, p, BOOL(on || s.policeIgnore));
    call(kLawIgnorePed, p, BOOL(on));
    call(kAmbientLawIgnorePed, p, BOOL(on));
    call(kNoiseMultiplier, game::player(), on ? 0.f : 1.f);
}

void unblock(const Ped& e) {
    if (game::exists(e)) call(kBlockNonTemporaryEvents, e, FALSE);
}

// The peds near you blinded to lasting events; whoever is fighting you stopped; whoever you hurt let go.
void stealthPeds(const Ped& me) {
    int blocked = 0, calmed = 0;
    for (const Ped& e : game::nearbyPeds(150.f, 128)) {
        if (!e.valid() || e == me || contains(g_hurt, e) || bodyguards::isBodyguard(e)) continue;
        if (has(kDeadOrDying) && vh::invoke<BOOL>(kDeadOrDying, e, TRUE)) continue;
        if (has(kDamagedBy) && vh::invoke<BOOL>(kDamagedBy, e, me, TRUE, TRUE)) {
            unblock(e);
            g_blocked.erase(std::remove(g_blocked.begin(), g_blocked.end(), e), g_blocked.end());
            g_hurt.push_back(e);
            util::log("police: stealth: you hurt ped %llX:%llX: it may fight back", (unsigned long long)e.a, (unsigned long long)e.b);
            continue;
        }
        if (!contains(g_blocked, e)) {
            call(kBlockNonTemporaryEvents, e, TRUE);
            g_blocked.push_back(e);
            ++blocked;
        }
        if (yes(kIsPedInCombat, e, me)) {
            call(kRemoveTarget, e, me);
            call(kClearPedTasks, e, TRUE, FALSE);
            ++calmed;
        }
    }
    if ((int)g_blocked.size() > kMaxBlocked) {  // the oldest let go (most are long gone)
        for (int i = 0; i < kMaxBlocked / 2; ++i) unblock(g_blocked[i]);
        g_blocked.erase(g_blocked.begin(), g_blocked.begin() + kMaxBlocked / 2);
    }
    if (g_hurt.size() > 200) g_hurt.erase(g_hurt.begin(), g_hurt.begin() + 100);
    if ((blocked || calmed) && g_said < 40) {
        ++g_said;
        util::log("police: stealth: %d more ped(s) near you blinded, %d fighting you calmed (%d blinded in all)", blocked,
                  calmed, (int)g_blocked.size());
    }
}

// With stars on: the wanted incident's last-seen point 1.5 km from you, kept until you come within 500 m of it.
void lure(const Ped& me) {
    const int stars = starsOf(me);
    if (stars != g_lastStars) {
        util::log("police: stealth: wanted level %d -> %d", g_lastStars, stars);
        g_lastStars = stars;
    }
    const int incident = stars > 0 && lastSeenSupported() ? incidentOf(me) : -1;
    if (incident < 0) { g_lureIncident = -1; return; }
    const Vector3 at = game::coords(me);
    if (g_lureIncident != incident || dist2d(g_lureTo, at) < kLureNear) {
        const Vector3 crime = incidentPos(incident);
        g_lureTo = farFrom(at, zero(crime) ? at : crime);
        util::log("police: stealth: %d star(s): the police sent to look at (%.1f, %.1f, %.1f), 1.5 km away (incident %d)",
                  stars, g_lureTo.x, g_lureTo.y, g_lureTo.z, incident);
    }
    vh::invoke<void>(kSetIncidentLastSeen, incident, g_lureTo);
    g_lureIncident = incident;
}

void stealthOff() {
    if (g_stealthOn && game::exists(g_stealthPed)) flags(g_stealthPed, false);
    for (const Ped& e : g_blocked) unblock(e);
    if (!g_blocked.empty()) util::log("police: stealth: the %d ped(s) near you react again", (int)g_blocked.size());
    g_blocked.clear();
    g_hurt.clear();
    g_stealthOn = false;
    g_stealthPed = Ped{};
    g_lureIncident = -1;
    g_lastStars = 0;
}

void stealthChanged() {
    if (g_stealth) {
        g_nextFlags = g_nextPeds = g_nextLure = 0;  // at once, on the next tick
        util::notify("Stealth on");
    } else {
        stealthOff();
        util::notify("Stealth off");
    }
}

std::string cleanValue() {
    if (!g_clean) return std::string();
    return i18n::tr(player::state().neverWanted ? "with Never Wanted" : "waits for Never Wanted");
}
}  // namespace

bool copsForgetSupported(std::string* why) {
    const bool ok = check();
    if (why) *why = g_why;
    return ok;
}

void tick(double now) {
    const Ped p = game::me();
    if (!p.valid()) return;
    // ---- Stealth: the flags every second (story scripts set them back), the per-frame natives, the peds, the lure ----
    if (g_stealth) {
        if (g_stealthOn && p != g_stealthPed && game::exists(g_stealthPed)) flags(g_stealthPed, false);  // another ped now
        if (!g_stealthOn || p != g_stealthPed || now >= g_nextFlags) {
            if (!g_stealthOn || p != g_stealthPed) util::log("police: stealth on");
            flags(p, true);
            g_stealthOn = true;
            g_stealthPed = p;
            g_nextFlags = now + 1.0;
        }
        call(kDisableIncidentsThisFrame);
        call(kSuppressShockingEvents);
        if (now >= g_nextPeds) {
            g_nextPeds = now + 0.5;
            stealthPeds(p);
        }
        if (now >= g_nextLure) {
            g_nextLure = now + 4.0;
            lure(p);
        }
    } else if (g_stealthOn) {
        stealthOff();
        util::log("police: stealth off");
    }
    // ---- Clean Record: only while Kerosene's Never Wanted is on ----
    if (g_clean && player::state().neverWanted) {
        call(kDisableIncidentsThisFrame);
        if (now >= g_nextHold) {
            g_nextHold = now + 1.0;
            call(kDisableWantedLevel, p, TRUE);
        }
        if (now >= g_nextClean) {
            g_nextClean = now + 1.0 / 6.0;  // Saltline: every 10 frames
            cleanRecord(p, false);
        }
    }
}

void reset() {
    g_clean = false;
    g_stealth = false;
    if (g_stealthOn) stealthOff();
}

int buildMenu() {
    const int id = ui::create("Police");
    const int forgetM = ui::create("Cops Forget");
    ui::get(id)
        .toggle("Stealth", &g_stealth, "Enemies, people and police take no notice of you, even right in front of them; "
                "gunfire, noise and crimes they see bring no reaction. Enemies already fighting you stop. Anyone you hurt "
                "can fight back. With stars on, the police search 1.5 km away.", stealthChanged)
        .exp()  // Saltline: beta, not yet confirmed in play
        .toggle("Clean Record", &g_clean, "Never Wanted, thorough: also clears your crime record, the witnesses and the "
                "police's description of you, and blocks new incidents, so the stars don't come back when you turn Never "
                "Wanted off. Turns Never Wanted on.", cleanChanged)
        .exp()  // Saltline: beta, not yet confirmed in play
        .val(cleanValue)
        .link("Cops Forget", forgetM, "Make the police forget what they know of you, one thing at a time. Your wanted "
              "level stays.");
    ui::get(forgetM).rebuild = [](ui::Menu& m) {
        std::string why;
        const bool ok = copsForgetSupported(&why);
        const std::string off = ok ? std::string() : " " + util::fmt(i18n::tr("Not available: %s.").c_str(), i18n::tr(why).c_str());
        m.action("Your Vehicle", i18n::tr("The police forget the vehicle you are in, or were in last: seen in it again, "
                 "they have to recognise it anew. Your wanted level stays.") + off, [] { forgetRow(kForgetVehicle); });
        if (!ok) m.na();
        m.action("Your Outfit", i18n::tr("The police forget what you wear; they still know who you are. Your wanted "
                 "level stays.") + off, [] { forgetRow(kForgetOutfit); });
        if (!ok) m.na();
        m.action("Who You Are", i18n::tr("The police forget your face and build; they still know your outfit. Your "
                 "wanted level stays.") + off, [] { forgetRow(kForgetIdentity); });
        if (!ok) m.na();
        m.action("Your Whole Look", i18n::tr("Outfit and identity together: the police forget what you look like. Your "
                 "wanted level stays.") + off, [] { forgetRow(kForgetLook); });
        if (!ok) m.na();
        m.action("Where You Were Last Seen", "While they hunt you: the police lose where they saw you last and search "
                 "1.5 km away. Seen again, they know where you are.", forgetLastSeen);
        if (!lastSeenSupported()) m.na();
    };
    return id;
}

}  // namespace aerolaw
