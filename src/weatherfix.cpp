// Kerosene - Fix Game Weather (0.13.0, EXP): the game's own weather, working on 1.0.2.1.
//
// The bug (confirmed in game_scarlett_master.exe 1.0.2.1, research/weather/FIX-NOTES.md): the launch build's weather
// gets stuck for hours, what Rockstar's 1.0.2.2 notes call "weather not changing for extended periods of time". Three
// things in the code do it:
//   1. The season never moves. The weather plays from four seasons (sets) of two parts (cycles) each, but the only
//      code that changes them is a save being loaded (which puts back the season the save had) and one script native
//      (0xA1AFF1EBFAAD1345) the story never calls the right way: every save stays on early winter, the driest weather.
//   2. Weathers that scripts set stay forced. SET_WEATHER_TYPE's handler (0x3E950F0) passes "stay after the change"
//      = 1 to its timed change (mov r8b,1 at 0x3E95141) whatever the script asked, so a mission's passing weather
//      becomes the forced weather (0xAB461CC) when the change ends, and while a weather is forced the update
//      (0x2370F50) skips the weather cycle. Nothing lets go of it until a script clears it, which most never do.
//   3. Hold times (0xAB461C8) worked out without the schedule's day and time offsets can lie a day or more ahead; the
//      weather sits on one slot of the day until then.
// What this does, only with Fix Game Weather on and only on 1.0.2.1 with every address checked in the running game:
//   - Season Follows the Story: the five story conditions that start each season (the game's own condition set,
//     0x9DF7A28) give the season the story stands at; when the game's is behind, the season is moved forward through
//     the game's own native, in free roam. Or a season you pick (Season), kept.
//   - Let Go of Stuck Weather: a forced, frozen or overridden weather that stays in free roam (no mission, no
//     activity, no scripted change in progress, the clock running) is handed back to the weather cycle the game's own
//     way after a while: 20 s after a mission ends, 30 s after a loading screen, 3 minutes otherwise. Weather that
//     Kerosene's own Time & Weather rows set is never touched.
//   - Timed Weather Ends Properly: the three bytes at 0x3E95141 become mov r8b,bl, so a timed change stays only when
//     the script asked it to (the bytes are checked first and put back when it's turned off).
//   - Holds more than a day ahead, or already past, are cleared.
// Nothing runs during a mission, a scripted weather change, an activity or a loading screen.
//
// Researched from the game code, with the published findings of lowbit (ps5-gta6-weather), VI-Patch (ZiZc3, TaPiOn-,
// idarius: the story conditions of each season), sov87 / maxdoorman (larp-weather-fix: the 1.0.2.1 addresses of the
// condition set, the mission flags and the overtime patch) and the larp authors (larpcity's weather fix). Written for
// Kerosene; no code of theirs is in it. Credits: release/THIRD-PARTY.txt.
#include "kerosene.h"
#include "undo.h"
#include "version.h"
#include <chrono>

namespace weatherfix {
namespace {

// ---- the game's weather state (Xbox 1.0.2.1), each address checked against the instruction that uses it ----
constexpr uint32_t kForced = 0x0AB461CC;        // i32: the forced (persistent) weather type, -1 none
constexpr uint32_t kFrozen = 0x0AB461D0;        // u8: _SET_WEATHER_TYPE_FROZEN
constexpr uint32_t kOver = 0x0AB461B0;          // i32: the type of a timed change in progress, -1 none
constexpr uint32_t kStayAfter = 0x0AB461C5;     // u8: the timed change becomes the forced weather when it ends
constexpr uint32_t kReleasing = 0x0AB461C6;     // u8: a release back to the cycle in progress
constexpr uint32_t kHold = 0x0AB461C8;          // i32: hold the slot until (game seconds since 1970), 0 none
constexpr uint32_t kScripted = 0x0AB461E8;      // i32: a scripted weather change in progress, -1 none
constexpr uint32_t kOverride = 0x0AB46418;      // i32: SET_OVERRIDE_WEATHER, -1 none
constexpr uint32_t kDayOffset = 0x0AB46140;     // i32: the schedule's day offset
constexpr uint32_t kTimeOffset = 0x0AB46144;    // f32: the schedule's time-of-day offset (a fraction of a day)
constexpr uint32_t kSets = 0x0AB46538;          // ptr: the seasons, 0x18 bytes each (+0 name hash, +8 parts, +0x10 count)
constexpr uint32_t kSetCount = 0x0AB46540;      // u16
constexpr uint32_t kActiveSet = 0x0AB46548;     // u32: the season now (0 winter .. 3 autumn)
constexpr uint32_t kActiveCycle = 0x0AB4654C;   // u32: its part (0 early, 1 late); parts are 0x28 bytes (+0 name hash)
constexpr uint32_t kCondSlots = 0x09DF7A28;     // u32: the story condition set's slot count (a power of two)
constexpr uint32_t kCondTable = 0x09DF7A30;     // ptr: its slots, 12 bytes each, +0 the condition's hash (0 empty)
constexpr uint32_t kActivity = 0x09E40E38;      // u8: set by native 0x37A6A63FE57FA549 (an activity or mission)
constexpr uint32_t kMission = 0x098F84A8;       // u8: SET_MISSION_FLAG / GET_MISSION_FLAG
constexpr uint32_t kAtmosMgr = 0x0856E340;      // ptr: the atmosphere presets (+4: how many are active)

struct Ref { uint32_t insn; uint8_t dispAt, len; uint32_t target; };
const Ref kRefs[] = {
    {0x02370F62, 2, 7, kFrozen},  {0x02370F9B, 2, 7, kForced},     {0x02370FA8, 2, 6, kActiveSet},
    {0x02370FAE, 3, 7, kSets},    {0x02370FB5, 2, 6, kActiveCycle}, {0x02371055, 2, 10, kHold},
    {0x02371079, 2, 6, kOverride}, {0x02370976, 2, 6, kScripted},   {0x02370ECF, 2, 6, kOver},
    {0x02370EEC, 3, 7, kStayAfter}, {0x02370E28, 2, 7, kReleasing}, {0x023710A9, 2, 6, kDayOffset},
    {0x023710C3, 4, 8, kTimeOffset}, {0x02370891, 4, 8, kSetCount}, {0x000FCE84, 3, 7, kCondSlots},
    {0x000FCE93, 3, 7, kCondTable}, {0x03E95DE0, 2, 6, kActivity},  {0x03EB0740, 2, 6, kMission},
    {0x017F9695, 3, 7, kAtmosMgr},
};

// SET_WEATHER_TYPE's timed change: `mov ecx,eax; mov r8b,1; call 0x2370EB0`, the script's "stay" in ebx (mov ebx,r8d).
constexpr uint32_t kPatchRva = 0x03E95141;
const uint8_t kPatchOld[] = {0x41, 0xB0, 0x01};  // mov r8b, 1
const uint8_t kPatchNew[] = {0x41, 0x88, 0xD8};  // mov r8b, bl
constexpr uint32_t kStayArgRva = 0x03E950FF;     // 44 89 C3: mov ebx, r8d
constexpr uint32_t kTimedCallRva = 0x03E95144;   // E8 -> 0x2370EB0
constexpr uint32_t kTimedChangeRva = 0x02370EB0;

constexpr uint64_t kSetSeason = 0xA1AFF1EBFAAD1345ull;    // (season name hash, part name hash) -> 0x2370890
constexpr uint64_t kSetWeather = 0x01F6A4A5A6E8B0E5ull;
constexpr uint64_t kFreeze = 0x247EEB5028B53208ull;
constexpr uint64_t kClockEpoch = 0xED1BC94D87027417ull;   // VI_GET_CLOCK_EPOCH_SECONDS: the clock, seconds since 1970

// The story conditions that start each season (VI-Patch, lowbit, larp-weather-fix), latest first. Rank = season * 2 + part.
struct Stage { uint32_t cond; int rank; };
const Stage kStages[] = {{0x98175B29u, 6}, {0x47B03A5Cu, 4}, {0x35C1167Eu, 3}, {0x63F7F2EBu, 2}, {0x01612DBBu, 1}};
const char* const kRankNames[] = {"Early Winter", "Late Winter", "Early Spring", "Late Spring",
                                  "Early Summer", "Late Summer", "Early Autumn", "Late Autumn"};
const char* const kSeasonPicks[] = {"Follow the Story", "Early Winter", "Late Winter", "Early Spring", "Late Spring",
                                    "Early Summer", "Late Summer", "Early Autumn", "Late Autumn"};

constexpr double kAfterMission = 20.0, kAfterLoad = 30.0, kAnyTime = 180.0, kRecent = 600.0;

int g_state = 0;  // 0 unchecked, 1 ready, -1 not available (g_why)
std::string g_why;
uint8_t* g_base = nullptr;
void* g_testBase = nullptr;  // the simulator's stand-in for the game (testUseImage)
bool g_on = false, g_letGo = true, g_timedFix = true;
int g_seasonPick = 0;
bool g_patched = false;    // our three bytes are in
bool g_patchSeen = false;  // the bytes were already mov r8b,bl (another weather fix)
bool g_patchFail = false;  // the bytes couldn't go in: not tried again each pass (it logged and checked every half second)
double g_holdLog = -1e9;

double g_next = 0, g_readyAt = 0;
double g_missionEnd = -1e9, g_loadEnd = -1e9;
bool g_wasBusy = false, g_wasFaded = false;
int64_t g_lastEpoch = 0;
double g_epochChanged = -1e9;
double g_held = 0;           // seconds a leftover lock has stood in free roam (the clock running)
uint64_t g_heldKey = ~0ull;  // the lock it was (forced type, frozen, override)
int g_seasons = 0, g_releases = 0, g_holds = 0;
std::string g_last;  // the last thing the fix did, for the menu
double g_lastAt = 0;
double g_nextSeason = 0;  // the next season try
double g_lastTick = 0;
double g_setTimes[8] = {};  // when the last eight seasons were set (a season set reloads the weather: never in a loop)
int g_setCount = 0;
double g_setPause = 0;
int g_slowLogs = 0;
int g_holdRank = -1, g_holdPrev = -1;  // a season Kerosene's snow holds (winter), and the one before it

template <class T> T rd(uint32_t rva) { T v; memcpy(&v, g_base + rva, sizeof v); return v; }
template <class T> void wr(uint32_t rva, T v) { memcpy(g_base + rva, &v, sizeof v); }

// 0.13.1 (#255: lag spikes with Fix Game Weather on, Vodka): each call asked the system about every page it touched,
// and the story's condition table is read up to five times a pass; under Wine that costs milliseconds each time. The
// pages the game's own tables sit on don't come and go, so a page found readable is trusted for 2 seconds.
bool readable(uint64_t p, size_t n) {
    if (p < 0x10000) return false;
    static uint64_t s_page[8];
    static double s_until[8];
    static int s_next = 0;
    const double now = util::now();
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000) {
        bool known = false;
        for (int i = 0; i < 8 && !known; ++i) known = s_page[i] == q && now < s_until[i];
        if (known) continue;
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof mi) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
        s_page[s_next] = q;
        s_until[s_next] = now + 2.0;
        s_next = (s_next + 1) & 7;
    }
    return true;
}

bool readAt(uint64_t p, void* out, size_t n) {
    if (!readable(p, n)) return false;
    memcpy(out, reinterpret_cast<const void*>(p), n);
    return true;
}

bool writeCode(uint32_t rva, const uint8_t* bytes, size_t n) {
    void* at = g_base + rva;
#if defined(_WIN32) && defined(_MSC_VER)
    DWORD old = 0;
    if (!VirtualProtect(at, n, PAGE_EXECUTE_READWRITE, &old)) return false;
    bool ok = true;
    __try {
        memcpy(at, bytes, n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ok = false;
    }
    DWORD tmp = 0;
    VirtualProtect(at, n, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), at, n);
    return ok;
#else
    memcpy(at, bytes, n);
    return true;
#endif
}

// Every address above checked in the running game: the build, then each instruction that uses one.
bool ready() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = static_cast<uint8_t*>(g_testBase ? g_testBase : getGameBase());
    if (!g_base || !readable(reinterpret_cast<uint64_t>(g_base), 0x400)) { g_why = "the game isn't found"; return false; }
    uint32_t pe = 0, stamp = 0;
    memcpy(&pe, g_base + 0x3C, 4);
    if (pe < 0x40 || pe > 0x1000) { g_why = "the game isn't found"; return false; }
    memcpy(&stamp, g_base + pe + 8, 4);
    if (stamp != KEROSENE_GAME_BUILD) {
        g_why = "only for " KEROSENE_GAME_BUILD_STR " (Rockstar fixed the weather in 1.0.2.2)";
        util::log("weather fix: off: game build %u isn't %s", stamp, KEROSENE_GAME_BUILD_STR);
        return false;
    }
    for (const Ref& r : kRefs) {
        int32_t disp = 0;
        if (!readable(reinterpret_cast<uint64_t>(g_base) + r.insn, r.len) ||
            !readable(reinterpret_cast<uint64_t>(g_base) + r.target, 8)) {
            g_why = "the weather code isn't where 1.0.2.1 has it";
            util::log("weather fix: off: 0x%X or 0x%X unreadable", r.insn, r.target);
            return false;
        }
        memcpy(&disp, g_base + r.insn + r.dispAt, 4);
        if (uint32_t(int64_t(r.insn) + r.len + disp) != r.target) {
            g_why = "the weather code isn't where 1.0.2.1 has it";
            util::log("weather fix: off: the instruction at 0x%X points at 0x%llX, not 0x%X", r.insn,
                      (unsigned long long)(int64_t(r.insn) + r.len + disp), r.target);
            return false;
        }
    }
    if (!game::nativeOk(kSetSeason) || !game::nativeOk(kSetWeather) || !game::nativeOk(kClockEpoch)) {
        g_why = "a weather native is missing";
        util::log("weather fix: off: native missing (season %d, weather %d, clock %d)", game::nativeOk(kSetSeason) ? 1 : 0,
                  game::nativeOk(kSetWeather) ? 1 : 0, game::nativeOk(kClockEpoch) ? 1 : 0);
        return false;
    }
    g_state = 1;
    util::log("weather fix: ready on %s (season %u part %u, forced %d, frozen %u, timed %d, hold %d)",
              KEROSENE_GAME_BUILD_STR, rd<uint32_t>(kActiveSet), rd<uint32_t>(kActiveCycle), rd<int32_t>(kForced),
              unsigned(rd<uint8_t>(kFrozen)), rd<int32_t>(kOver), rd<int32_t>(kHold));
    return true;
}

// ---- Timed Weather Ends Properly: the three bytes ----
bool patchContextOk() {
    static const uint8_t stay[] = {0x44, 0x89, 0xC3};
    int32_t rel = 0;
    if (!readable(reinterpret_cast<uint64_t>(g_base) + kStayArgRva, 0x50)) return false;
    memcpy(&rel, g_base + kTimedCallRva + 1, 4);
    return memcmp(g_base + kStayArgRva, stay, 3) == 0 && g_base[kPatchRva - 2] == 0x89 && g_base[kPatchRva - 1] == 0xC1 &&
           g_base[kTimedCallRva] == 0xE8 && uint32_t(int64_t(kTimedCallRva) + 5 + rel) == kTimedChangeRva;
}

void setPatch(bool on) {
    if (g_state <= 0) return;
    if (on && !g_patched) {
        if (!patchContextOk()) { g_patchFail = true; util::log("weather fix: timed weather left as it is: the code around it isn't 1.0.2.1's"); return; }
        if (memcmp(g_base + kPatchRva, kPatchNew, 3) == 0) {
            if (!g_patchSeen) util::log("weather fix: timed weather is already fixed (another weather fix is on)");
            g_patchSeen = true;
            return;
        }
        if (memcmp(g_base + kPatchRva, kPatchOld, 3) != 0) { g_patchFail = true; util::log("weather fix: timed weather: unexpected bytes, left alone"); return; }
        g_patched = writeCode(kPatchRva, kPatchNew, 3);
        if (!g_patched) g_patchFail = true;
        util::log("weather fix: timed weather now ends as the script asked (%s)", g_patched ? "patched" : "FAILED");
    } else if (!on && g_patched) {
        if (memcmp(g_base + kPatchRva, kPatchNew, 3) == 0) writeCode(kPatchRva, kPatchOld, 3);
        g_patched = false;
        util::log("weather fix: timed weather back as the game has it");
    }
}

// ---- the story's season ----
int condState(uint32_t h) {  // 1 set, 0 not, -1 unreadable
    const uint32_t slots = rd<uint32_t>(kCondSlots);
    const uint64_t table = rd<uint64_t>(kCondTable);
    if (!slots) return 0;
    if (slots & (slots - 1) || slots > (1u << 22)) return -1;
    const uint32_t mask = slots - 1;
    for (uint32_t i = h & mask, n = 0; n < slots; ++n, i = (i + 1) & mask) {
        uint32_t e = 0;
        if (!readAt(table + uint64_t(i) * 12, &e, 4)) return -1;  // only the slots looked at, not the whole table
        if (e == h) return 1;
        if (!e) return 0;
    }
    return 0;
}

int storyRankNow() {
    for (const Stage& s : kStages) {
        const int st = condState(s.cond);
        if (st < 0) return -1;
        if (st) return s.rank;
    }
    return 0;
}

// The story changes slowly: read it again at most every 5 seconds (the menu's row asks every frame).
int g_story = -1;
double g_storyAt = -1e9;
int storyRank() {
    const double now = util::now();
    if (now - g_storyAt >= 5.0 || now < g_storyAt) { g_story = storyRankNow(); g_storyAt = now; }
    return g_story;
}

int seasonRank() {
    const uint32_t s = rd<uint32_t>(kActiveSet), c = rd<uint32_t>(kActiveCycle);
    return s < 4 && c < 2 ? int(s * 2 + c) : -1;
}

// The season's and its part's name hashes, from the game's own tables.
bool rankHashes(int rank, uint32_t* set, uint32_t* cycle) {
    const uint16_t count = rd<uint16_t>(kSetCount);
    const uint64_t sets = rd<uint64_t>(kSets);
    if (rank < 0 || rank > 7 || count < 4 || count > 16) return false;
    uint8_t e[0x18];
    if (!readAt(sets + uint64_t(rank / 2) * 0x18, e, sizeof e)) return false;
    uint64_t parts = 0;
    uint16_t n = 0;
    memcpy(set, e, 4);
    memcpy(&parts, e + 8, 8);
    memcpy(&n, e + 0x10, 2);
    if (n < 2 || n > 16 || !readAt(parts + uint64_t(rank % 2) * 0x28, cycle, 4)) return false;
    return *set && *cycle;
}

bool setSeason(int rank, const char* why, bool counted = true) {
    uint32_t set = 0, cycle = 0;
    const int before = seasonRank();
    if (!rankHashes(rank, &set, &cycle)) { util::log("weather fix: no season %d in the game's tables", rank); return false; }
    vh::invoke<void>(kSetSeason, set, cycle);
    const int after = seasonRank();
    util::log("weather fix: season %s -> %s (%s; 0x%08X / 0x%08X)%s", before >= 0 ? kRankNames[before] : "?",
              after >= 0 ? kRankNames[after] : "?", why, set, cycle, after == rank ? "" : " NOT TAKEN");
    if (after != rank) return false;
    if (!counted) return true;
    ++g_seasons;
    g_last = util::fmt(i18n::tr("Season set to %s").c_str(), i18n::tr(kRankNames[rank]).c_str());
    g_lastAt = util::now();
    return true;
}

// ---- free roam and the locks ----
bool busy() {  // a mission, an activity, or an atmosphere preset of one
    if (rd<uint8_t>(kMission) || rd<uint8_t>(kActivity)) return true;
    const uint64_t mgr = rd<uint64_t>(kAtmosMgr);
    uint32_t presets = 0;
    return mgr && readAt(mgr + 4, &presets, 4) && presets > 0 && presets < 1000;
}

int64_t shiftedNow(int64_t epoch) {
    return epoch + int64_t(rd<int32_t>(kDayOffset)) * 86400 + int64_t(rd<float>(kTimeOffset) * 86400.f);
}

uint64_t lockKey() {
    const int32_t forced = rd<int32_t>(kForced), over = rd<int32_t>(kOverride);
    const bool frozen = rd<uint8_t>(kFrozen) != 0;
    if (forced < 0 && over < 0 && !frozen) return 0;
    return (uint64_t(uint32_t(forced)) << 32) ^ (uint64_t(uint32_t(over)) << 1) ^ (frozen ? 1 : 0) ^ 0x8000000000000000ull;
}

// An addon holds it still (weather.frozen, 0.15.0): not a stuck one.
bool addonFroze() {
    float on = 0;
    return undo::top(undo::gameValue(util::joaat("weather.frozen"), {}), &on) && on > 0;
}

// Hands the weather back to the cycle the game's own way. Only what is still held is touched.
void letGo(const char* why) {
    const int32_t forced0 = rd<int32_t>(kForced), override0 = rd<int32_t>(kOverride);
    const bool frozen0 = rd<uint8_t>(kFrozen) != 0;
    if (frozen0) vh::invoke<void>(kFreeze, 0);
    if (override0 >= 0) MISC::CLEAR_OVERRIDE_WEATHER();
    if (rd<int32_t>(kOver) != -1 && rd<uint8_t>(kStayAfter)) wr<uint8_t>(kStayAfter, 0);  // a change in progress ends free
    if (rd<int32_t>(kForced) >= 0) MISC::CLEAR_WEATHER_TYPE_PERSIST();  // back into the cycle at that weather, or a cycle weather
    // Still forced with no change under way: the weather isn't in this season's days. The one shown now, set the
    // cycle's way (now, not kept), ends it once it's a weather of the cycle.
    if (rd<int32_t>(kForced) >= 0 && rd<int32_t>(kOver) == -1) {
        const uint32_t h = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
        if (h) vh::invoke<void>(kSetWeather, h, 1, 0, 0, 0.0f, 0, 0);
    }
    const int32_t forced1 = rd<int32_t>(kForced);
    util::log("weather fix: let go of %s weather (%s): forced %d -> %d, override %d -> %d, frozen %d -> %u, timed change %d",
              forced0 >= 0 || override0 >= 0 || frozen0 ? "a stuck" : "no", why, forced0, forced1, override0,
              rd<int32_t>(kOverride), frozen0 ? 1 : 0, unsigned(rd<uint8_t>(kFrozen)), rd<int32_t>(kOver));
    ++g_releases;
    g_last = i18n::tr("Let go of a stuck weather");
    g_lastAt = util::now();
    g_held = 0;
    g_heldKey = ~0ull;
}

std::string ago(double t) {
    const int s = int(util::now() - t);
    return s < 60 ? util::fmt(i18n::tr("%d s ago").c_str(), s) : util::fmt(i18n::tr("%d min ago").c_str(), s / 60);
}

// ---- the menu's status rows ----
std::string statusText() {
    if (!g_on) return i18n::tr("Off");
    if (!ready()) return i18n::tr("Not available");
    if (busy()) return i18n::tr("Waiting: a mission or activity has the weather");
    if (rd<int32_t>(kScripted) != -1) return i18n::tr("Waiting: a scripted weather change");
    if (g_holdRank >= 0) return i18n::tr("Waiting: Snow on the Ground holds winter");
    if (weather::owned()) return i18n::tr("Waiting: your Time & Weather settings are in force");
    return i18n::tr("Working");
}

std::string lockText() {
    if (!ready()) return "-";
    const int32_t forced = rd<int32_t>(kForced), over = rd<int32_t>(kOverride), timed = rd<int32_t>(kOver);
    const bool frozen = rd<uint8_t>(kFrozen) != 0;
    if (weather::owned() && (forced >= 0 || frozen)) return i18n::tr("Aerosine's weather");
    if (forced < 0 && over < 0 && !frozen) return timed != -1 ? i18n::tr("Changing") : i18n::tr("None: following the season");
    if (!g_on || !g_letGo || g_held <= 0) return i18n::tr("Held by a script");
    return util::fmt(i18n::tr("Held by a script for %d s").c_str(), int(g_held));
}
}  // namespace

bool on() { return g_on; }

void addItems(int timeMenu) {
    const int id = ui::create("Fix Game Weather", "weather_fix");
    ui::get(id)
        .toggle("Fix Game Weather", &g_on,
                "The game's weather is stuck on 1.0.2.1: always winter, and mission weather lingers for hours. This "
                "moves the season with your story and frees stuck weather, in free roam only.",
                [] {
                    if (g_on && !ready()) {
                        util::notify("Fix Game Weather isn't available: %s", i18n::tr(g_why.c_str()).c_str());
                        g_on = false;
                        return;
                    }
                    g_readyAt = util::now() + 5.0;
                    g_storyAt = -1e9;
                    g_lastTick = 0;
                    g_patchFail = false;
                    setPatch(g_on && g_timedFix);
                    g_held = 0;
                    g_heldKey = ~0ull;
                    util::log("weather fix: %s", g_on ? "on" : "off");
                })
        .exp()
        .list("Season", &g_seasonPick, std::vector<std::string>(std::begin(kSeasonPicks), std::end(kSeasonPicks)),
              "Follow the Story moves the season to where your story is (saves start in early winter). Or pick a "
              "season and keep it. Summer and autumn bring the most rain.",
              [] { g_nextSeason = util::now() + 1.0; })  // once you stop scrolling, not each season on the way
        .toggle("Let Go of Stuck Weather", &g_letGo,
                "Weather a mission left forced goes back to the normal cycle in free roam (20 s after a mission, 30 "
                "s after loading, 3 min otherwise). Never during missions.")
        .toggle("Timed Weather Ends Properly", &g_timedFix,
                "Timed weather a script sets ends when it should instead of staying for good (a 3-byte fix, undone "
                "when this is off).",
                [] { g_patchFail = false; setPatch(g_on && g_timedFix); })
        .action("Let Go of Stuck Weather Now", "Hands a forced weather back to the weather cycle now (not during a mission).",
                [] {
                    if (!ready()) return util::notify("Fix Game Weather isn't available: %s", i18n::tr(g_why.c_str()).c_str());
                    if (busy()) return util::notify("A mission or activity has the weather: try again in free roam");
                    if (weather::owned()) return util::notify("Your Time & Weather settings have the weather: use Back to Normal Weather there");
                    if (addonFroze()) return util::notify("An addon holds the weather still: switch it off in Addon Settings first");
                    if (!lockKey()) return util::notify("The weather isn't stuck: it follows the season");
                    letGo("asked for");
                    util::notify("Weather handed back to the weather cycle");
                })
        .info("Status", "What the fix is doing now.", [] { return statusText(); })
        .info("Season Now", "The game's season now.", [] {
            const int r = ready() ? seasonRank() : -1;
            return r >= 0 ? i18n::tr(kRankNames[r]) : std::string("-");
        })
        .info("Story Season", "Where your story is: the season it should be.", [] {
            const int r = ready() ? storyRank() : -1;
            return r >= 0 ? i18n::tr(kRankNames[r]) : std::string("-");
        })
        .info("Weather Lock", "Whether a script holds the weather now.", [] { return lockText(); })
        .info("Fixed This Session", "What the fix has done since the game started, and the last thing.", [] {
            std::string s = util::fmt(i18n::tr("%d season changes, %d weathers let go, %d holds cleared").c_str(), g_seasons, g_releases, g_holds);
            if (!g_last.empty()) s += " (" + g_last + ", " + ago(g_lastAt) + ")";
            return s;
        });
    ui::get(timeMenu)
        .link("Fix Game Weather", id,
              "The game's weather is stuck on 1.0.2.1: always winter, and mission weather never leaves. Fix it, pick "
              "a season, see what it's doing.")
        .val([] { return i18n::tr(g_on ? "On" : "Off"); })
        .exp()
        .markNew("0.13.0");
}

void tickWork(double now, double dt);

// Once a second (it was twice a second): a pass is a few reads of the game's memory and three natives, timed, and
// logged when one is slow so a report says what it cost.
void tick(double now) {
    if (!g_on || now < g_next) return;
    g_next = now + 1.0;
    const double dt = g_lastTick > 0 && now > g_lastTick ? (now - g_lastTick < 2.0 ? now - g_lastTick : 2.0) : 1.0;
    g_lastTick = now;
    const auto t0 = std::chrono::steady_clock::now();
    tickWork(now, dt);
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    if (ms > 3.0 && g_slowLogs < 5) {
        ++g_slowLogs;
        util::log("weather fix: a pass took %.1f ms (%d of 5 logged)", ms, g_slowLogs);
    }
}

void tickWork(double now, double dt) {
    if (!ready()) { g_on = false; return; }
    if (g_timedFix != g_patched && !g_patchSeen && !(g_timedFix && g_patchFail)) setPatch(g_timedFix);

    // What's going on: a mission, a loading screen, the clock.
    const bool isBusy = busy();
    if (g_wasBusy && !isBusy) g_missionEnd = now;
    g_wasBusy = isBusy;
    const bool faded = CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS();
    if (g_wasFaded && !faded) g_loadEnd = now;
    g_wasFaded = faded;
    const int64_t epoch = vh::invoke<int>(kClockEpoch);
    if (epoch != g_lastEpoch) { g_lastEpoch = epoch; g_epochChanged = now; }
    const bool clockRuns = now - g_epochChanged < 5.0;
    if (now < g_readyAt || faded || isBusy) { g_held = 0; return; }
    const bool scripted = rd<int32_t>(kScripted) != -1;
    const bool timed = rd<int32_t>(kOver) != -1 || rd<uint8_t>(kReleasing);
    const bool ours = weather::owned() || addonFroze();

    // A hold more than a day ahead (worked out without the offsets) or already past.
    const int32_t hold = rd<int32_t>(kHold);
    if (hold > 0 && !scripted && !timed && epoch > 0) {
        const int64_t t = shiftedNow(epoch);
        if (hold < t || hold > t + 86400) {
            wr<int32_t>(kHold, 0);
            ++g_holds;
            if (now - g_holdLog >= 60.0) { g_holdLog = now; util::log("weather fix: cleared a weather hold %+lld s from now", (long long)(int64_t(hold) - t)); }
        }
    }

    // The season: the story's, forward only, or the one picked. At most one try every 10 s (a save can put another back).
    const int season = seasonRank();
    const uint64_t key = lockKey();
    const bool lockedByScript = key && !ours;
    if (season >= 0 && !scripted && !timed && !lockedByScript && now >= g_nextSeason && g_holdRank < 0) {
        int want = -1;
        if (g_seasonPick > 0) want = g_seasonPick - 1;
        else {
            const int story = storyRank();
            if (story > season) want = story;
        }
        if (want >= 0 && want != season) {
            g_nextSeason = now + 10.0;
            // Something that keeps putting the season back (a save, another mod) would have the weather reloaded every
            // ten seconds: after eight in ten minutes the fix stops for ten minutes.
            const bool loop = g_setCount >= 8 && now - g_setTimes[g_setCount & 7] < 600.0;
            if (loop) {
                g_setPause = now + 600.0;
                g_nextSeason = g_setPause;
                util::log("weather fix: the season was set 8 times in 10 minutes and keeps changing back: waiting 10 minutes");
                g_setCount = 0;
            } else {
                g_setTimes[g_setCount & 7] = now;
                ++g_setCount;
                setSeason(want, g_seasonPick > 0 ? "picked" : "as the story stands");
            }
        }
    }

    // A lock left behind: let go of it after a while in free roam, with the clock running.
    if (!g_letGo || !lockedByScript || scripted || timed) {
        g_held = 0;
        g_heldKey = ~0ull;
        return;
    }
    if (key != g_heldKey) { g_heldKey = key; g_held = 0; }
    if (clockRuns) g_held += dt;
    const double target = now - g_missionEnd < kRecent ? kAfterMission : now - g_loadEnd < kRecent ? kAfterLoad : kAnyTime;
    if (g_held >= target) letGo(now - g_missionEnd < kRecent ? "after a mission" : now - g_loadEnd < kRecent ? "after loading" : "left behind");
}

// Snow on the Ground (weather.cpp, 0.13.0): where it can't give every season the winter look, it holds the season at
// winter (rank 0) while snow lies there, and hands back the season before when it's off (if it's still winter then).
// Works with Fix Game Weather off too; the story's season waits meanwhile.
void holdSeason(int rank) {
    if (rank < 0) {
        if (g_holdRank >= 0 && g_state > 0 && seasonRank() == g_holdRank && g_holdPrev >= 0 && g_holdPrev != g_holdRank)
            setSeason(g_holdPrev, "snow on the ground off", false);
        g_holdRank = g_holdPrev = -1;
        return;
    }
    if (!ready()) return;
    if (g_holdRank < 0) {
        g_holdPrev = seasonRank();
        g_holdRank = rank;
    }
    if (seasonRank() != rank) setSeason(rank, "snow on the ground", false);
}

void letGoNow() {
    if (!ready()) return util::log("weather fix: not available (%s)", g_why.c_str());
    letGo("lab");
}

void logState() {
    if (!ready()) return util::log("weather fix state: not available (%s)", g_why.c_str());
    const int64_t epoch = vh::invoke<int>(kClockEpoch);
    const int sr = seasonRank(), st = storyRank();
    std::string conds;
    for (const Stage& s : kStages) conds += util::fmt(" %08X=%d", s.cond, condState(s.cond));
    util::log("weather fix state: on %d, season %s (%u/%u), story %s, conditions%s", g_on ? 1 : 0, sr >= 0 ? kRankNames[sr] : "?",
              rd<uint32_t>(kActiveSet), rd<uint32_t>(kActiveCycle), st >= 0 ? kRankNames[st] : "?", conds.c_str());
    util::log("weather fix state: forced %d, frozen %u, override %d, timed %d (stays %u, releasing %u), scripted %d, hold %d "
              "(now %lld, shifted %lld, day offset %d, time offset %.3f), mission %u, activity %u, busy %d, ours %d, patch %s, "
              "held %.1f s", rd<int32_t>(kForced), unsigned(rd<uint8_t>(kFrozen)), rd<int32_t>(kOverride), rd<int32_t>(kOver),
              unsigned(rd<uint8_t>(kStayAfter)), unsigned(rd<uint8_t>(kReleasing)), rd<int32_t>(kScripted), rd<int32_t>(kHold),
              (long long)epoch, (long long)shiftedNow(epoch), rd<int32_t>(kDayOffset), rd<float>(kTimeOffset),
              unsigned(rd<uint8_t>(kMission)), unsigned(rd<uint8_t>(kActivity)), busy() ? 1 : 0, weather::owned() ? 1 : 0,
              g_patched ? "ours" : g_patchSeen ? "another's" : memcmp(g_base + kPatchRva, kPatchOld, 3) == 0 ? "off" : "unknown",
              g_held);
    for (int r = 0; r < 8; ++r) {
        uint32_t set = 0, cycle = 0;
        if (rankHashes(r, &set, &cycle)) util::log("weather fix state: %s = 0x%08X / 0x%08X", kRankNames[r], set, cycle);
    }
}

// Simulator only: a stand-in for the game's image (the addresses above filled in), checked afresh.
void testUseImage(void* base) {
    g_testBase = base;
    g_state = 0;
    g_patched = g_patchSeen = g_patchFail = false;
}
// 0.13.1: the failsafe's automatic repair waits for free roam (a mission's own outfit isn't a broken look).
int missionNow() {
    if (!ready()) return -1;
    return rd<uint8_t>(kMission) || rd<uint8_t>(kActivity) ? 1 : 0;
}

int activityNow() { return ready() ? rd<uint8_t>(kActivity) != 0 : -1; }

bool missionOn() { return ready() && rd<uint8_t>(kMission) != 0; }

// DllMain detach: the three bytes back (no natives).
void shutdown() {
    if (g_patched && g_base && memcmp(g_base + kPatchRva, kPatchNew, 3) == 0) writeCode(kPatchRva, kPatchOld, 3);
    g_patched = false;
}
}  // namespace weatherfix
