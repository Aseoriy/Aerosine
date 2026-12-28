// Aerosine - Police: Stealth, Never Wanted's Clean Record and Cops Forget, ported from Saltline's law.rs / game.rs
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
//   Cops Forget (Saltline: works)  your vehicle, your outfit, your appearance, your whole look: the police's descriptions
//        of you made void through the game's own recognition checks (game functions by RVA, build 1.0.2.1 only); who you
//        were with: the same for the other lead, whose descriptions are in a law record of their own (nothing in yours
//        names them); where you were last seen: the wanted incident's last-seen point 1.5 km away (natives). The wanted
//        level stays. While a heat is on, the icon that goes with the row is hidden too (heat::hideKnown).
//
// How the game keeps what the police know (1.0.2.1, Saltline law.rs): each ped has a law record (0x144F68B80, from the
// entity's id at +0x9C) with a slot per law faction; a slot holds a person description (0x60 bytes, in use when byte
// +0x5E is 1) and a vehicle description (in use when bit 0 of its +0x40 is set), and witnesses keep their own of the
// same shapes. The recognition checks (0x142DC4940 vehicle, 0x142DC4350 appearance, 0x1410AA230 identity) return the
// description that best matches the ped now; the record's own faction is at +0xCC00. A description is made void by
// clearing its in-use mark; the outfit or the identity alone by zeroing that group's fields. None of the law natives
// touch these (trainer47), hence the game functions.
//
// Safety: the RVA parts run only when the image's build stamp is 1.0.2.1's (the build Saltline's RVAs were read from),
// the image is at least as big as that file's and every function's first bytes match; otherwise they stay off, logged
// once, and the native parts still work. A bigger image is fine (1.1.1): LMB 0.9 plays the game from its own larp.exe,
// the same sections at the same addresses with its own added after them (0B545000 bytes). Every raw read and write, and every call into the game's code, is under SEH; a fault turns Cops Forget off for
// the session. Writes go only to descriptions the game's own checks returned, after a VirtualQuery check.
#include "kerosene.h"
#include "aero_law.h"

#include <algorithm>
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
constexpr uint32_t kImageSize = 0x0B06D000u;  // the Xbox file's; a port's own .exe may be bigger, never smaller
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
// What a ped looks like now, as a description (the recognition checks make one of you this way to compare with what is
// known). Only What the Police Know and Auto-Forget need it: missing, just they say less or stay off.
const Code kDescribe = {"look reader", 0x04FD5630u, 21,
                        {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x41, 0x83, 0xF8,
                         0x01, 0x7F, 0x7F, 0x48, 0x89}};
const Code* const kCode[] = {&kResolvePed, &kRecord, &kVehicleCheck, &kAppearanceCheck, &kIdentityCheck};

constexpr uintptr_t kEntityId = 0x9C;        // an entity's id
constexpr uintptr_t kOwnFaction = 0xCC00;    // the record's own law faction
constexpr uintptr_t kPersonInUse = 0x5E;     // a person description's in-use byte (1)
constexpr uintptr_t kVehicleInUse = 0x40;    // a vehicle description's in-use byte (bit 0)
constexpr int kMost = 128;                   // descriptions of one kind found at most
// A person description's two fill groups, as the game's own copy (0x144FD5720) splits them. Appearance: hair +0x00, face
// +0x04, hat +0x08, glasses +0x10 (each with its pack after it), a third worn piece +0x18 (a mask, by its place), the
// hair's length and colour +0x4C, +0x50. Outfit: tops +0x20 and +0x24, trousers +0x28, and what describes them. Saltline (and Aerosine before 1.1.1) had
// the two the wrong way round. A police heat record holds this same description from its +0x10 (0x142AECE10 copies it),
// and there the hair, hat and glasses are the appearance icon, the shirt and trousers the clothing one (heat.cpp, checked
// in game).
constexpr uintptr_t kAppearanceFields[] = {0x00, 0x04, 0x08, 0x0C, 0x10, 0x14, 0x18, 0x1C, 0x48, 0x4C, 0x50};
constexpr uintptr_t kOutfitFields[] = {0x20, 0x24, 0x28, 0x34, 0x38, 0x3C, 0x40, 0x44, 0x54};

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
using DescribeFn = void (*)(uint8_t* out, uintptr_t entity, int depth, uint8_t outfit, uint8_t appearance);
bool callDescribe(uintptr_t fn, uintptr_t entity, uint8_t* out) {
    __try {
        reinterpret_cast<DescribeFn>(fn)(out, entity, 1, 1, 1);  // as the appearance check calls it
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
bool callDescribe(uintptr_t, uintptr_t, uint8_t*) { return false; }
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
    } else if (stamp != KEROSENE_GAME_BUILD || size < kImageSize) {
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
uintptr_t best(uintptr_t record, Kind kind, float* howMuch = nullptr) {
    uint32_t faction = 0;
    if (!get(record + kOwnFaction, &faction)) return 0;
    float match = 0.f;
    uintptr_t d = 0;
    if (!callCheck(g_base + codeOf(kind).rva, record, faction, &match, &d)) { fault(codeOf(kind).name); return 0; }
    if (howMuch) *howMuch = match;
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

enum What { kForgetVehicle, kForgetOutfit, kForgetAppearance, kForgetLook };
const char* const kWhatLog[] = {"vehicle", "outfit", "appearance", "look"};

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
        const uintptr_t* fields = what == kForgetOutfit ? kOutfitFields : kAppearanceFields;
        const size_t count = what == kForgetOutfit ? sizeof kOutfitFields / sizeof *kOutfitFields
                                                   : sizeof kAppearanceFields / sizeof *kAppearanceFields;
        for (uintptr_t d : personDescriptions(record)) {
            for (size_t i = 0; i < count; ++i)
                if (mapped(d + fields[i], 4, true)) poke32(d + fields[i], 0);
            ++n;
        }
    }
    if (g_state < 0) { *why = g_why; return -1; }  // a fault on the way
    util::log("police: cops forget the %s of %s: %d description(s) changed", kWhatLog[what],
              p == game::me() ? "you" : "the other lead", n);
    return n;
}

void forgetRow(What what) {
    static const char* const kThing[] = {"your vehicle", "your outfit", "your appearance", "your look"};
    std::string why;
    const int n = forget(game::me(), what, &why);
    // After a chase the search has its own copy of the description: the icons under the minimap.
    const bool heat = heat::hideKnown(what == kForgetAppearance || what == kForgetLook,
                                      what == kForgetOutfit || what == kForgetLook, what == kForgetVehicle);
    if (n < 0 && !heat) return util::notify("Cops Forget is off: %s", i18n::tr(why).c_str());
    util::notify(n > 0 || heat ? "The police forgot %s" : "The police didn't know %s", i18n::tr(kThing[what]).c_str());
}

// Who you were with: the other lead's own law record, their look and vehicle. As someone else (a model, an NPC): both leads'.
void forgetCompanion() {
    std::string why;
    if (!check()) return util::notify("Cops Forget is off: %s", i18n::tr(g_why).c_str());
    const int you = game::lead();
    std::string names;
    bool here = false;
    int n = 0;
    for (int lead : {1, 0}) {
        if (lead == you) continue;
        const Ped p = game::leadPedNow(lead);
        if (!game::exists(p) || p == game::me()) continue;
        here = true;
        names += (names.empty() ? "" : ", ") + i18n::tr(lead ? "Jason" : "Lucia");
        for (What what : {kForgetLook, kForgetVehicle}) {
            const int one = forget(p, what, &why);
            if (one > 0) n += one;
            else if (one < 0) util::log("police: who you were with: %s: %s", lead ? "Jason" : "Lucia", why.c_str());  // no record: not known
            if (g_state < 0) return util::notify("Cops Forget is off: %s", i18n::tr(g_why).c_str());
        }
    }
    if (!here) return util::notify("%s isn't around right now", i18n::tr(you == 1 ? "Lucia" : you == 0 ? "Jason" : "Your partner").c_str());
    util::notify(n ? "The police forgot %s" : "The police didn't know %s", names.c_str());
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

// ==== What the Police Know: a look at the same descriptions, nothing changed ===========================================
struct Look {
    alignas(16) uint8_t raw[0x80] = {};  // a person description (0x60 bytes), with room to spare
    uint32_t at(uintptr_t off) const { uint32_t v; std::memcpy(&v, raw + off, 4); return v; }
};
int g_describe = 0;  // 0 not checked, 1 usable, -1 not
// How the ped with this law record looks now. False: it can't be told.
bool describe(uintptr_t record, Look* out) {
    if (g_state <= 0 || g_describe < 0) return false;
    const uintptr_t fn = g_base + kDescribe.rva;
    if (!g_describe) {
        uint8_t now[24] = {};
        const bool ok = mapped(fn, kDescribe.n, false) && peek(fn, now, kDescribe.n) && memcmp(now, kDescribe.head, kDescribe.n) == 0;
        g_describe = ok ? 1 : -1;
        if (!ok) util::log("police: the game's %s isn't as expected: Auto-Forget is off", kDescribe.name);
        if (!ok) return false;
    }
    uintptr_t entity = 0;
    if (!get(record + 8, &entity) || !(entity &= ~uintptr_t(15))) return false;  // the record's own ped, as the check reads it
    *out = Look{};
    if (!callDescribe(fn, entity, out->raw)) {
        g_describe = -1;
        util::log("police: the game's %s faulted: Auto-Forget is off for this session", kDescribe.name);
        return false;
    }
    return out->raw[kPersonInUse] == 1;
}

// The pieces that say what somebody wears, and what goes with each (its pack, colours): forgotten together.
struct Piece { uintptr_t key; uintptr_t with[4]; int withs; bool outfit; };
constexpr Piece kPieces[] = {
    {0x20, {}, 0, true}, {0x24, {}, 0, true}, {0x28, {}, 0, true},
    {0x00, {0x48, 0x4C, 0x50}, 3, false}, {0x04, {}, 0, false}, {0x08, {0x0C}, 1, false},
    {0x10, {0x14}, 1, false}, {0x18, {0x1C}, 1, false},
};

enum class Knows { No, Old, Partly, Yes };  // Old: only pieces you don't wear now
Knows compare(const Look& known, const Look* now, bool outfit) {
    int has = 0, same = 0;
    for (const Piece& p : kPieces) {
        if (p.outfit != outfit || !known.at(p.key)) continue;
        ++has;
        same += !now || known.at(p.key) == now->at(p.key);
    }
    return !has ? Knows::No : same == has ? Knows::Yes : same ? Knows::Partly : Knows::Old;
}
struct Known { bool read = false; Knows outfit = Knows::No, face = Knows::No, car = Knows::No; };

Known knownOf(const Ped& p) {
    Known k;
    std::string why;
    if (!check() || !game::exists(p)) return k;
    const uintptr_t record = recordOf(p, &why);
    if (!record) return k;
    Look now;
    const bool told = describe(record, &now);
    for (Kind kind : {kAppearance, kIdentity}) {
        Look known;
        const uintptr_t d = best(record, kind);
        if (!d || !mapped(d, 0x60, false) || !peek(d, known.raw, 0x60)) continue;
        k.outfit = std::max(k.outfit, compare(known, told ? &now : nullptr, true));
        k.face = std::max(k.face, compare(known, told ? &now : nullptr, false));
    }
    float match = 0.f;
    if (best(record, kVehicle, &match)) k.car = match >= 0.999f ? Knows::Yes : match > 0.f ? Knows::Partly : Knows::Old;
    k.read = g_state > 0;
    return k;
}

// Can a police officer near you see you now? Their way of looking doesn't count, so this errs towards yes.
bool policeSee(const Ped& me) {
    namespace eng = engine;
    const eng::Handle you = toHandle(me);
    const eng::Vec3 chest = eng::entity::position(you);
    const eng::Handle car = eng::ped::inAnyVehicle(you) ? eng::ped::vehicleUsing(you) : eng::Handle{};
    int looked = 0;
    for (const Ped& e : game::nearbyPeds(120.f, 128)) {
        const eng::Handle h = toHandle(e);
        const models::Model* m = models::find(models::PEDS, eng::entity::model(h));
        if (!m || (m->category != "Police & Law" && m->category != "SWAT & Tactical" && m->category != "Military & Coast Guard")) continue;
        if (eng::ped::isKilled(h) || bodyguards::isBodyguard(e)) continue;
        if (++looked > 12) return true;  // that many around you: one of them does
        eng::Vec3 eyes = eng::entity::position(h), at;
        eyes.z += 0.6f;
        eng::Handle hit;
        const eng::Handle own = eng::ped::inAnyVehicle(h) ? eng::ped::vehicleUsing(h) : h;
        const auto seen = eng::world::probe(eyes, chest, own, &at, &hit);
        if (seen != eng::world::Probe::Hit || hit == you || (car.valid() && hit == car) || eng::dist(at, chest) <= 0.65f) return true;
    }
    return false;
}

int g_knowPage = -1;
struct Seen { Known you, lead[2]; bool here[2] = {}; bool sees = false; double at = -1; } g_seen;  // lead: 0 Lucia, 1 Jason
const Seen& seen() {  // read again twice a second, only while the page draws it
    const double now = util::now();
    if (g_seen.at >= 0 && now - g_seen.at < 0.5 && now >= g_seen.at) return g_seen;
    g_seen = Seen{};
    g_seen.at = now;
    const Ped me = game::me();
    if (!game::exists(me)) return g_seen;
    g_seen.you = knownOf(me);
    g_seen.sees = policeSee(me);
    for (int lead : {0, 1}) {
        const Ped p = game::leadPedNow(lead);
        if (lead == game::lead() || !game::exists(p) || p == me) continue;
        g_seen.here[lead] = true;
        g_seen.lead[lead] = knownOf(p);
    }
    return g_seen;
}
std::string knowsText(bool read, Knows k, bool car) {
    if (!read) return "-";
    if (k == Knows::Yes) return i18n::tr("Known");
    if (k == Knows::Partly) return i18n::tr(car ? "One like it" : "Partly known");
    if (k == Knows::Old) return i18n::tr(car ? "Another one" : "An old one");
    return i18n::tr("Not known");
}
std::string leadText(int lead) {
    const Seen& s = seen();
    if (!s.here[lead]) return i18n::tr("Not around");
    const Known& k = s.lead[lead];
    if (!k.read) return "-";
    std::string out;
    auto add = [&out](Knows w, const char* what) { if (w != Knows::No) out += (out.empty() ? "" : ", ") + i18n::tr(what); };
    add(k.outfit, "Outfit");
    add(k.face, "Appearance");
    add(k.car, "Vehicle");
    return out.empty() ? i18n::tr("Not known") : out;
}
std::string lastSeenText() {
    const Ped p = game::me();
    if (!lastSeenSupported() || !game::exists(p)) return "-";
    const int incident = incidentOf(p);
    const Vector3 at = incident >= 0 ? incidentPos(incident) : Vector3{};
    if (incident < 0 || zero(at)) return i18n::tr("Not looking");
    return util::fmt("%.0f m", dist2d(game::coords(p), at));
}

// ==== Auto-Forget: what you changed out of the police's sight ==========================================================
bool g_auto = false;
double g_nextAuto = 0;
Ped g_autoPed;
Look g_autoLook, g_autoNext;      // what they may know you by; a change waiting to be the same twice (a change of clothes takes a moment)
Vehicle g_autoCar;

bool samePieces(const Look& a, const Look& b) {
    for (const Piece& p : kPieces)
        if (a.at(p.key) != b.at(p.key)) return false;
    return true;
}

// The pieces of `was` you don't wear any more, taken out of every description that has them. How many went.
int forgetChanged(uintptr_t record, const Look& was, const Look& now) {
    int n = 0;
    bool outfitLeft = false;
    for (const Piece& p : kPieces) outfitLeft = outfitLeft || (p.outfit && was.at(p.key) && was.at(p.key) == now.at(p.key));
    for (uintptr_t d : personDescriptions(record)) {
        for (const Piece& p : kPieces) {
            const uint32_t old = was.at(p.key);
            uint32_t known = 0;
            if (!old || old == now.at(p.key) || !get(d + p.key, &known) || known != old || !mapped(d + p.key, 4, true)) continue;
            poke32(d + p.key, 0);
            for (int i = 0; i < p.withs; ++i)
                if (mapped(d + p.with[i], 4, true)) poke32(d + p.with[i], 0);
            ++n;
        }
        if (!outfitLeft)  // nothing of the outfit is the same: what describes it goes too
            for (uintptr_t f : {0x34, 0x38, 0x3C, 0x40, 0x44, 0x54})
                if (mapped(d + f, 4, true)) poke32(d + f, 0);
    }
    if (n && !outfitLeft) heat::hideKnown(false, true, false);
    return n;
}

// Every vehicle they know but the one you're in now: how many.
int forgetOtherVehicles(uintptr_t record) {
    std::vector<std::pair<uintptr_t, uint8_t>> mine;
    int n = 0;
    for (int i = 0; i < kMost && g_state > 0; ++i) {
        float match = 0.f;
        uint8_t was = 0;
        const uintptr_t d = best(record, kVehicle, &match);
        if (!d || !setAside(d, kVehicle, &was)) break;
        if (match >= 0.999f) mine.push_back({d, was});
        else ++n;
    }
    for (auto& m : mine) poke8(m.first + inUseAt(kVehicle), m.second);  // back as it was
    if (n && mine.empty()) heat::hideKnown(false, false, true);
    return n;
}

void autoTick(const Ped& me) {
    std::string why;
    if (!check() || !game::exists(me)) return;
    const uintptr_t record = recordOf(me, &why);
    Look now;
    if (!record || !describe(record, &now)) return;
    const engine::Handle you = toHandle(me);
    const Vehicle car = engine::ped::inAnyVehicle(you) ? game::vehicle() : Vehicle{};
    if (me != g_autoPed) {  // the first look, another character, a load
        g_autoPed = me;
        g_autoLook = g_autoNext = now;
        g_autoCar = car;
        return;
    }
    const bool changed = !samePieces(now, g_autoLook) && samePieces(now, g_autoNext);
    const bool moved = car.valid() && car != g_autoCar;
    g_autoNext = now;
    if (!changed && !moved) return;
    const bool sees = policeSee(me);
    int pieces = 0, cars = 0;
    if (!sees && changed) pieces = forgetChanged(record, g_autoLook, now);
    if (!sees && moved && g_autoCar.valid()) cars = forgetOtherVehicles(record);
    if (changed) g_autoLook = now;
    if (moved) g_autoCar = car;
    util::log("police: auto-forget: %s%s%s: %d piece(s), %d vehicle(s) forgotten", changed ? "a change of look" : "",
              changed && moved ? " and " : "", moved ? "another vehicle" : "", pieces, cars);
    if (sees) util::log("police: auto-forget: a police officer could see it");
    if (pieces) util::notify("The police don't know your new look");
    if (cars) util::notify("The police don't know this vehicle");
}

void autoChanged() {
    g_autoPed = Ped{};
    g_nextAuto = 0;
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

// ==== Get Away Clean: the stars, the search, the record and what they know of you and the other lead, in one go ==========
double g_cleanUntil = 0, g_nextWipe = 0;
constexpr double kWipeFor = 4.0;  // police still looking at you note you down again: wiped again until the stars are gone

int wipe() {
    int n = 0;
    std::string why;
    for (int lead : {-1, 0, 1}) {
        const Ped p = lead < 0 ? game::me() : game::leadPedNow(lead);
        if (!game::exists(p) || (lead >= 0 && p == game::me())) continue;
        for (What what : {kForgetLook, kForgetVehicle})
            if (check()) n += std::max(0, forget(p, what, &why));
    }
    return n;
}

void getAway() {
    const Ped p = game::me();
    if (!game::exists(p)) return util::notify("No player");
    util::log("police: get away clean: %d star(s)", starsOf(p));
    player::clearWanted();  // Clear Wanted Level: the stars, then the heat; it says how that went
    cleanRecord(p, true);
    heat::hideKnown(true, true, true);
    g_nextWipe = util::now() + 0.5;
    g_cleanUntil = util::now() + kWipeFor;
}

void getAwayTick(double now) {
    if (g_cleanUntil <= 0 || now < g_nextWipe) return;
    g_nextWipe = now + 0.5;
    const bool last = now >= g_cleanUntil;
    const Ped p = game::me();
    if (!game::exists(p)) { g_cleanUntil = 0; return; }
    wipe();
    if (!last) return;
    g_cleanUntil = 0;
    const int stars = starsOf(p);
    util::log("police: get away clean: done, %d star(s) left", stars);
    if (stars > 0) return;  // Clear Wanted Level said so
    if (g_state > 0) util::notify("You got away clean: the police know nothing about you");
    else util::notify("The stars and your record are cleared, but Cops Forget is off: %s", i18n::tr(g_why).c_str());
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
    if (ui::hotkeyPressed(ui::Hotkey::GetAway)) getAway();
    getAwayTick(now);
    if (g_auto && now >= g_nextAuto) {
        g_nextAuto = now + 0.5;
        autoTick(game::me());
    }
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
    g_auto = false;
    g_cleanUntil = 0;
    g_stealth = false;
    if (g_stealthOn) stealthOff();
}

int buildMenu() {
    const int id = ui::create("Police");
    const int forgetM = ui::create("Cops Forget");
    g_knowPage = ui::create("What the Police Know");
    ui::get(id)
        .action("Get Away Clean", "Everything at once: your stars, the search after them, your crime record, and what "
                "the police know about you and whoever you were with.", getAway);
    settingsm::hotkeyRow(ui::get(id), ui::Hotkey::GetAway, "Get Away Clean Hotkey");
    ui::get(id)
        .link("What the Police Know", g_knowPage, "Live: whether they know your outfit, your appearance, your vehicle and "
              "the other lead, and whether one of them can see you.")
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
              "level stays.")
        .toggle("Auto-Forget", &g_auto, "Change clothes, your hat, glasses or hair, or get into another vehicle where no "
                "police can see you, and they forget the old one. What you keep on, they still know.", autoChanged)
        .exp();
    ui::get(g_knowPage).rebuild = [](ui::Menu& m) {
        std::string why;
        const bool ok = copsForgetSupported(&why);
        const std::string off = ok ? std::string() : util::fmt(i18n::tr("Not available: %s.").c_str(), i18n::tr(why).c_str());
        m.info("Wanted Level", "Your stars now.", [] { return util::fmt("%d", starsOf(game::me())); })
            .info("Search Level", "The search after the stars are gone: 3 down to 1, then it's over.", heat::levelText)
            .info("Can They See You", "Whether an officer within 120 m has a clear line to you, whichever way they look.",
                  [] { return i18n::tr(seen().sees ? "Yes" : "No"); })
            .info("Where They Saw You", "How far you are from where the police saw you last.", lastSeenText)
            .info("Your Outfit", "Partly known: you changed some of it. An old one: they know clothes you don't wear now.",
                  [] { return knowsText(seen().you.read, seen().you.outfit, false); })
            .offIf(off)
            .info("Your Appearance", "Hair, face, hat and glasses. Partly known: you changed some of it.",
                  [] { return knowsText(seen().you.read, seen().you.face, false); })
            .offIf(off)
            .info("Your Vehicle", "The one you're in, or were in last. Another one: they know a vehicle, but not this one.",
                  [] { return knowsText(seen().you.read, seen().you.car, true); })
            .offIf(off);
        for (int lead : {1, 0}) {
            if (lead == game::lead()) continue;
            m.info(lead ? "Jason" : "Lucia", "What they know about whoever you were with.", [lead] { return leadText(lead); }).offIf(off);
        }
        m.action("Get Away Clean", "Makes them forget all of it, and clears your stars and the search.", getAway);
    };
    ui::get(forgetM).rebuild = [](ui::Menu& m) {
        std::string why;
        const bool ok = copsForgetSupported(&why);
        const std::string off = ok ? std::string() : " " + util::fmt(i18n::tr("Not available: %s.").c_str(), i18n::tr(why).c_str());
        m.action("Your Vehicle", i18n::tr("The police forget the vehicle you are in, or were in last: seen in it again, "
                 "they have to recognise it anew. Your wanted level stays.") + off, [] { forgetRow(kForgetVehicle); });
        if (!ok) m.na();
        m.action("Your Outfit", i18n::tr("The police forget your clothes; they still know your appearance. Your wanted "
                 "level stays.") + off, [] { forgetRow(kForgetOutfit); });
        if (!ok) m.na();
        m.action("Your Appearance", i18n::tr("The police forget your hair, face, hat and glasses; they still know "
                 "your clothes. Your wanted level stays.") + off, [] { forgetRow(kForgetAppearance); });
        if (!ok) m.na();
        m.action("Your Whole Look", i18n::tr("Outfit and appearance together: the police forget what you look like. Your "
                 "wanted level stays.") + off, [] { forgetRow(kForgetLook); });
        if (!ok) m.na();
        m.action("Who You Were With", i18n::tr("The police forget Jason or Lucia, whichever of them you aren't: their "
                 "look and their vehicle. They have to be out in the world.") + off, forgetCompanion);
        if (!ok) m.na();
        m.action("Where You Were Last Seen", "While they hunt you: the police lose where they saw you last and search "
                 "1.5 km away. Seen again, they know where you are.", forgetLastSeen);
        if (!lastSeenSupported()) m.na();
    };
    return id;
}

}  // namespace aerolaw
