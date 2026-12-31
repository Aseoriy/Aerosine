// Kerosene - Weather (0.9.2 rewrite): every weather type of the game, set at once and kept; rain, wind, snow (EXP),
// lightning.
//
// How the game takes SET_WEATHER_TYPE (0x01F6A4A5A6E8B0E5, 7 cells), read from its handler in 1.0.2.1
// (research/weather/NOTES.md):
//   (hash, now, persist, overTime, seconds, flags, p6)
//   - the hash goes through the remap table (OVERCAST -> CLOUDS, HAIL -> AM_HAIL, which doesn't exist...), then the
//     list of weather types; a name that isn't a weather type does nothing at all;
//   - overTime && seconds > 0: an override transition to it over that time;
//   - now && persist: forced now and persistent: the previous and next weather are both set to it and the weather
//     cycle stops while it's persistent; flags bit 1 also switches the clouds over at once;
//   - now && !persist: a jump to where that weather sits in the current weather cycle, which then carries on. A
//     weather that isn't in the cycle (every AM_ weather of the main list) is ignored. This is what Kerosene passed
//     up to 0.9.1 (TRUE, FALSE, TRUE, 0): why the weather "didn't apply", or changed back soon after;
//   - !now && persist: kept for the next change only.
// CLEAR_WEATHER_TYPE_PERSIST hands it back to the cycle. _SET_WEATHER_TYPE_FROZEN(TRUE) makes the game skip its
// weather update: no cycle and no script transitions. SET_WIND_SPEED stores an override (negative: the weather's).
//
// Falling rain in this game comes only from the timecycle: each weather's precipitation module (W_MOD_precip_*) sets
// the rain probability and the GPU drops. SET_RAIN stores a value nothing visible reads (tested: rain 1.0 drew no rain),
// so Rain applies those modules as the script timecycle modifier (SET_TRANSITION_TIMECYCLE_MODIFIER(hash, seconds)).
// The same GPU drops can be hail (W_MOD_misc_Hail), white pellets: Snow is that on a precipitating weather, plus the
// game's snow level (below). One script modifier at a time, so Rain and Snow take turns.
//
// Translations (0.10.0): weather names in the selected language, by xuanwoa (github.com/xuanwoa, pull request #15).
#include "kerosene.h"
#include "undo.h"
#include "version.h"
#include "weather_hold.h"
#include <algorithm>

namespace weather {
namespace {

struct Type { const char* id; const char* label; int group; };
#include "weather_types.inc"   // kTypes: every weather type of the game

const int kTypeCount = int(sizeof(kTypes) / sizeof(kTypes[0]));
const char* const kGroupNames[] = {"", "Classic", "Winter", "Spring", "Summer", "Autumn", "Mission Weather"};
const char* const kGroupDesc[] = {
    "",
    "The older weather types the game still has (GTA V style), Sandstorm among them.",
    "The winter versions of the weathers, as the game uses them in winter.",
    "The spring versions of the weathers.",
    "The summer versions of the weathers.",
    "The autumn versions of the weathers.",
    "Weathers made for single story missions.",
};

const char* const kRainNames[] = {"Weather Decides", "None", "Drizzle", "Light Rain", "Rain", "Heavy Rain"};
const char* const kRainMods[] = {nullptr, "w_mod_precip_0", "w_mod_precip_100_drizzle", "w_mod_precip_40_rain",
                                 "w_mod_precip_100_rain", "w_mod_precip_100_heavyrain"};
const char* const kWindNames[] = {"Weather Decides", "Calm", "Breeze", "Windy", "Strong", "Gale"};
const float kWind[] = {-1.0f, 0.0f, 3.0f, 6.0f, 9.0f, 12.0f};

// Snow on the Ground (0.13.0: the rows Snow on the Ground, White Christmas and Snow Cover Settings, Snow's Whiteout,
// and ground snow under Snow and Snow Day) is built into lab builds only (build.bat lab, which defines KEROSENE_LAB),
// until it's seen working in game: in Vodka and in darner (15 Dec) every setting was right and nothing lay on the
// ground, even with the coverage texture white. A release build has Snow as 0.12.1 had it: falling snow and the snow
// level (snow on cars, specks on the grass). KEROSENE_SNOW_GROUND builds it in without the lab (the simulator).
#if defined(KEROSENE_LAB) || defined(KEROSENE_SNOW_GROUND)
constexpr bool kGroundBuiltIn = true;
#else
constexpr bool kGroundBuiltIn = false;
#endif

// Snow: the weather it sits on (it needs one that precipitates), the hail module's strength, the wind, the snow level
// without Snow on the Ground (0.12.1's), and how much lies on the ground with it (kGround, below: Follow the Snow).
struct SnowLevel { const char* name; const char* weather; float hail; float wind; float level; int ground; };
const SnowLevel kSnowLevels[] = {
    {"Off", nullptr, 0.f, -1.f, -0.01f, 0},
    {"Flurries", "am_drizzle", 0.6f, -1.f, 0.4f, 1},
    {"Light", "am_drizzle", 1.0f, -1.f, 0.6f, 2},
    {"Medium", "am_rain", 1.0f, -1.f, 0.8f, 2},
    {"Heavy", "am_heavyrain", 1.0f, -1.f, 1.0f, 3},
    {"Blizzard", "am_heavyrain", 1.0f, 12.f, 1.0f, 3},
    {"Whiteout", "am_heavyrain", 1.0f, 12.f, 1.0f, 4},  // 0.13.0, lab builds: the most of everything (last: left out)
};
const int kSnowCount = int(sizeof kSnowLevels / sizeof kSnowLevels[0]) - (kGroundBuiltIn ? 0 : 1);

std::vector<int> g_main;  // kTypes index of each row of the Weather list
int g_sel = 0;            // the Weather list's position
int g_cur = -1;           // kTypes index in force (any group), -1: the game's own
int g_rain = 0, g_wind = 0, g_snow = 0;  // g_snow: the snow level in force (0 off)
int g_snowSel = 0;        // the Snow list's position
int g_beforeSnow = -1;    // the weather before Snow took over
bool g_keep = false;      // Keep This Weather
// Random Weather (0.15.5): one of these every few minutes, the everyday ones of the main list (no hurricane or sandstorm).
const char* const kEveryday[] = {"am_highpressure", "am_clear", "am_sunny", "am_scattered_clouds", "am_clouds", "am_mixed",
                                 "am_overcast_light", "am_overcast", "am_haze", "am_misty", "am_fog", "am_drizzle",
                                 "am_shower", "am_rain", "am_heavyrain", "am_thunder", "am_thunder_storm"};
bool g_random = false;
int g_randomMin = 5;      // minutes each one stays
int g_drawn = -1;         // the one it set (kTypes index), -1 none
double g_nextDraw = 0;
uint32_t g_hash = 0;      // what we asked for
uint32_t g_seen = 0;      // the type the game reports for it
uint32_t g_gameHash = 0;  // the game's own weather when Kerosene first took over (it's in the cycle)
double g_check = 0;
int g_reapplied = 0;
weatherhold::State g_hold;  // the frozen flag's flips, which keep a launcher's weather fix from letting go of it (0.15.6)

// Our script timecycle modifier: its hash, strength and the index the game gave it. The slot itself is undo.cpp's
// (0.15.0): an addon's picture preset can be over ours, and then ours waits below it.
uint32_t g_tcHash = 0;
float g_tcStrength = 1.f;
int g_tcIndex = -1;
double g_tcCheck = 0;
int g_tcReapplied = 0;

constexpr uint64_t kSetWeather = 0x01F6A4A5A6E8B0E5ull;
constexpr uint64_t kFrozen = 0x247EEB5028B53208ull;
constexpr uint64_t kForced = 0x0A2C87B322A9F541ull;

uint32_t forcedPersist() {
    if (!game::nativeOk(kForced)) return 0;
    uint32_t persist = 0, other = 0;
    vh::invoke<void>(kForced, &persist, &other);
    return persist;
}

void force(bool clouds) {
    if (!game::nativeOk(kSetWeather)) return;
    vh::invoke<void>(kSetWeather, g_hash, 1, 1, 0, 0.0f, clouds ? 2 : 0, 0);  // now, persistent; 2: clouds too
}

void putFrozen(bool on) {
    if (game::nativeOk(kFrozen)) vh::invoke<void>(kFrozen, on ? 1 : 0);
}

// For good: a flip under way (holdTick) is over.
void setFrozen(bool on) {
    putFrozen(on);
    weatherhold::start(g_hold, util::now());
}

// 0.15.6 (#644): may the frozen flag flip now? Not in an activity, the one flag that has the launchers' weather fixes wait (they
// count on through SET_MISSION_FLAG's), not over a weather that a script or a mission put in place of ours, and not while an
// addon's weather.frozen is still in the game: undo.cpp takes that out within a moment of a pick, and leaves the flag alone for as
// long as the weather is ours (hasFrozen). The log says when that changes: a player's log then shows who took a weather away.
bool mayFlip() {
    if (!game::nativeOk(kFrozen)) return false;
    enum { None, Holding, Activity, Gone };
    static int s_was = None, s_lines = 0;
    const uint32_t is = forcedPersist();
    const bool ours = is && (is == g_hash || is == g_seen);
    const int state = !ours ? Gone : weatherfix::activityNow() > 0 ? Activity : Holding;
    if (state != s_was && s_lines < 40) {
        ++s_lines;
        if (state == Holding)
            util::log("weather: holding %s: the frozen flag flips for a moment every %.0f s, so a launcher's weather fix doesn't let go of it",
                      kTypes[g_cur].label, weatherhold::kEvery);
        else
            util::log("weather: %s %s: forced 0x%08X, the game shows 0x%08X -> 0x%08X (mission or activity %d, activity %d)", kTypes[g_cur].label,
                      state == Gone ? "was taken away by the game, a script or a launcher" : "is in, no flips during an activity", is,
                      MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME(), weatherfix::missionNow(), weatherfix::activityNow());
    }
    s_was = state;
    float own = 0;
    return state == Holding && !undo::own(undo::gameValue(util::joaat("weather.frozen"), {}), &own);
}

void holdTick(double now) {
    if (g_cur >= 0 && weatherhold::due(g_hold, now) && weatherhold::step(g_hold, now, mayFlip())) putFrozen(weatherhold::flag(g_hold, g_keep));
}

// ---- the script timecycle modifier (Rain, Snow) ----
void tcPut(float seconds) {
    undo::Value v;
    v.u = g_tcHash, v.f[0] = g_tcStrength, v.f[1] = seconds;
    if (undo::set(undo::kKerosene, undo::picturePreset(), v)) g_tcIndex = GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX();
}
bool tcOurs() { return g_tcHash && undo::onTop(undo::kKerosene, undo::picturePreset()); }
void tcApply(float seconds) {
    if (tcOurs()) tcPut(seconds);  // never over an addon's
}

void tcSet(const char* name, float strength) {
    g_tcHash = util::joaat(name);
    g_tcStrength = strength;
    g_tcReapplied = 0;
    tcPut(1.0f);
    g_tcCheck = util::now() + 2.0;
    util::log("weather: timecycle module %s (0x%08X) at %.2f, index %d", name, g_tcHash, strength, g_tcIndex);
}

void tcClear() {
    if (!g_tcHash) return;
    undo::unset(undo::kKerosene, undo::picturePreset());  // only ours: another script's modifier (a mission's) is left alone
    g_tcHash = 0;
    g_tcIndex = -1;
}

// ---- the snow level ----
// Worked out every frame in 0x1F6D020 as `override >= 0 ? override : blend(prev.Snow, next.Snow)`, the override being
// a float at 0xAB46408 that the game starts at -0.01 and never changes, and no native sets. It puts snow on cars and
// specks on grass. Kerosene writes it only on 1.0.2.1, after checking the code that reads it.
constexpr uint32_t kSnowReaderRva = 0x01F6D020;   // sub rsp,28h; vmovss xmm0,[rip+08BD93DCh] (-> 0xAB46408)
constexpr uint32_t kSnowOverrideRva = 0x0AB46408;
const uint8_t kSnowReader[] = {0x48, 0x83, 0xEC, 0x28, 0xC5, 0xFA, 0x10, 0x05, 0xDC, 0x93, 0xBD, 0x08};
int g_snowState = 0;  // 0 unchecked, 1 ok, -1 not this build
float* g_snowLevel = nullptr;

// The game's weather type table (read by the hash lookup at 0x1CD5210), for the lab's `wdump`: count at 0xAB45E80,
// array at 0xAB45EB8, 0x38 bytes each: +0x00 name hash, +0x28 the type's data. Remap table: count 0xAB45ED4, pairs
// {from, to} at 0xAB45ED8.
constexpr uint32_t kTypeCountRva = 0x0AB45E80, kTypeArrayRva = 0x0AB45EB8;
constexpr uint32_t kRemapCountRva = 0x0AB45ED4, kRemapArrayRva = 0x0AB45ED8;

bool snowOk() {
    if (g_snowState) return g_snowState > 0;
    g_snowState = -1;
    const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
    if (!base) return false;
    MEMORY_BASIC_INFORMATION mi;
    uint32_t pe = 0, stamp = 0;
    if (!VirtualQuery(base, &mi, sizeof mi) || mi.State != MEM_COMMIT) return false;
    memcpy(&pe, base + 0x3C, 4);
    if (pe < 0x40 || pe > 0x1000) return false;
    memcpy(&stamp, base + pe + 8, 4);
    if (stamp != KEROSENE_GAME_BUILD) { util::log("weather: snow level off: game build %u isn't 1.0.2.1", stamp); return false; }
    if (!VirtualQuery(base + kSnowReaderRva, &mi, sizeof mi) || mi.State != MEM_COMMIT ||
        memcmp(base + kSnowReaderRva, kSnowReader, sizeof kSnowReader) != 0) {
        util::log("weather: snow level off: the snow code isn't where 1.0.2.1 has it");
        return false;
    }
    if (!VirtualQuery(base + kSnowOverrideRva, &mi, sizeof mi) || mi.State != MEM_COMMIT ||
        !(mi.Protect & 0xCC)) {  // PAGE_READWRITE, _WRITECOPY, _EXECUTE_READWRITE, _EXECUTE_WRITECOPY
        util::log("weather: snow level off: its value isn't writable (protect 0x%X)", unsigned(mi.Protect));
        return false;
    }
    g_snowLevel = reinterpret_cast<float*>(const_cast<uint8_t*>(base) + kSnowOverrideRva);
    g_snowState = 1;
    util::log("weather: snow level ready (override now %.2f)", *g_snowLevel);
    return true;
}

bool readMem(uint64_t p, void* out, size_t n) {
    if (p < 0x10000) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof mi) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
    memcpy(out, reinterpret_cast<const void*>(p), n);
    return true;
}

bool setSnowLevel(float v) {
    if (!snowOk()) return false;
    *g_snowLevel = v;
    util::log("weather: snow level %.2f (game snow level %.2f)", v, MISC::GET_SNOW_LEVEL());
    return true;
}

// ---- the snow on the ground (0.13.0) ----
// The game has a whole renderer for snow lying on the ground, unused (read in 1.0.2.1, research/weather/SNOW-NOTES.md):
// one object, made at boot (0x5778780 -> 0x5780C90), its pointer at image+0x92E32C8 (0x850 bytes):
//   +0x220 the coverage type, as Red Dead Redemption 2's: 0 primary, 1 secondary (both "secondary_coverage"),
//          2 xmas ("xmas_coverage"), 3 xmas secondary. Only 0 is ever set (0x5780FF0); nothing in this build sets 2.
//   +0x228 CFallenSnowData (common:/data/effects/fallensnow.xml): +0x228 Enabled, +0x230 its eight items (0x40 bytes:
//          SnowIntensity, SnowWrap, ... SnowFadeStart +0x1C, SnowFadeEnd +0x20, ... Threshold +0x2C, NoiseOff +0x30,
//          Season +0x34, Channel +0x38), +0x238 their count.
//   +0x2A0, +0x2A8, +0x2B0 the GPU constant buffers made from the items once, at boot (0x5782540): winter, spring and
//          the third set. The draw (0x3A07860) binds +0x2A0 (types 0, 1) or +0x2B0 (types 2, 3), and +0x2A8.
// Whether it draws at all (0xF6D430): the winter items' furthest fade (210 m) has to be over a limit (0xF6D4E0): 512 m
// for types 0 and 1, so the ground never gets snow there; 0 for the xmas types. That is the switch: type 2 draws
// everywhere, with the third set's thin look (threshold 0.7). Snow on the Ground sets type 2 and points the buffers it
// binds at winter's full cover (Covered and up), and gives the items winter's values pushed out (they're read live for
// the draw's limit and for where feet and wheels sink in). Everything is put back when it's off.
// The second gate (first in-game test, 15 Dec: only grass and verges got speckled white): each frame 0x3A07860 works
// out how much snow has built up from the air temperature at the camera (0x506F480: the timecycle's temperature plus the
// area's), full at 2.5 C or colder, none from 4 C (+0x814 / +0x818), into the per-frame block (0x91651D0); that and
// +0x808 pick the draw with the built-up layer (0x3A083DC). In Leonida it's never cold, so it's always 0. +0x810 set
// skips the temperature (the factor is 1): Snow on the Ground sets +0x810 and +0x808, and puts them back after.
struct FallenItem {
    float intensity, wrap, specInt, roughness, bumpScale, sharpness, normalBlend, fadeStart, fadeEnd, noise1, noise2,
        threshold;
    int32_t noiseOff, season, channel;
    float extra;
};
static_assert(sizeof(FallenItem) == 0x40, "CFallenSnowData item");

struct Ground { const char* name; float level; float wrap; float fadeStart, fadeEnd; bool solid; bool winterLook; };
const Ground kGround[] = {
    {"None", -0.01f, 0.f, 0.f, 0.f, false, false},
    {"Light", 0.5f, 0.f, 0.f, 0.f, false, false},             // the xmas coverage with its own thin look
    {"Covered", 0.85f, 0.7f, 600.f, 800.f, false, true},      // winter's full cover
    {"Deep", 1.0f, 1.0f, 1500.f, 2000.f, true, true},
    {"Extreme", 1.0f, 1.0f, 8000.f, 10000.f, true, true},
};
const int kGroundCount = int(sizeof kGround / sizeof kGround[0]);
const char* const kGroundPicks[] = {"Follow the Snow", "None", "Light", "Covered", "Deep", "Extreme"};

constexpr uint32_t kSnowObjRva = 0x092E32C8;   // the fallen snow renderer (set at 0x57787A5)
constexpr int kTypeOff = 0x220, kEnabledOff = 0x228, kItemsOff = 0x230, kCountOff = 0x238, kBufOff = 0x2A0;
// The third gate (in-game tests in Vodka and darner, 15 Dec: type 2, built up, every setting right, and still nothing on
// the ground): the coverage texture, which says where snow lies. The draw (0x3A07D10) binds the xmas coverage, a texture
// pointer at image+0x9165038 that the streamer fills from asset 0xD90A0D368B5154D6 only while it's empty (0xF6D36C), or
// when there's none the engine's default, image+0xA958670: the 1x1 opaque black made at boot (0x5BFE430, 0xFF000000).
// That asset isn't in 1.0.2.1, so the coverage is black and no snow lies anywhere. Snow on the Ground puts the engine's
// 1x1 white (image+0x9DD6F30, made beside it: 0x5BFE957) in the slot: snow everywhere the shader draws. Only the type's
// set-up (0x3A07550) clears the slot; it's put back when Snow on the Ground is off.
constexpr uint32_t kCoverRva = 0x09165038, kWhiteTexRva = 0x09DD6F30;
struct CodeSig { uint32_t rva; uint8_t n; uint8_t b[24]; };
const CodeSig kSnowCode[] = {
    {0x057787A5, 7, {0x48, 0x89, 0x35, 0x1C, 0xAB, 0xB6, 0x03}},                    // mov [0x92E32C8], rsi
    {0x05780CC4, 7, {0x0F, 0xB7, 0x86, 0x38, 0x02, 0x00, 0x00}},                    // movzx eax, word [rsi+238h]
    {0x05780CD4, 7, {0x48, 0x8B, 0x8E, 0x30, 0x02, 0x00, 0x00}},                    // mov rcx, [rsi+230h]
    {0x03A07AEE, 6, {0x8B, 0x8E, 0x20, 0x02, 0x00, 0x00}},                          // mov ecx, [rsi+220h]
    {0x03A07B06, 8, {0x48, 0x8B, 0x84, 0x06, 0xA0, 0x02, 0x00, 0x00}},              // mov rax, [rsi+rax+2A0h]
    {0x03A07B58, 7, {0x48, 0x8B, 0x86, 0xA8, 0x02, 0x00, 0x00}},                    // mov rax, [rsi+2A8h]
    {0x00F6D5CF, 13, {0x8B, 0x8E, 0x20, 0x02, 0x00, 0x00, 0xC5, 0xF8, 0x28, 0xF0, 0x83, 0xF9, 0x03}},
    {0x05780FF0, 17, {0x83, 0xB9, 0x20, 0x02, 0x00, 0x00, 0x00, 0xC7, 0x81, 0x20, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00}},
    {0x03A07550, 11, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x40, 0xC5, 0xF8, 0x57, 0xC0}},  // coverage type set up
    // mov rax, [0x9165038]; test rax, rax; jne; mov rax, [0xA958670]: the coverage texture, the black default without
    {0x03A07D10, 19, {0x48, 0x8B, 0x05, 0x21, 0xD3, 0x75, 0x05, 0x48, 0x85, 0xC0, 0x75, 0x07, 0x48, 0x8B, 0x05, 0x4D, 0x09, 0xF5, 0x06}},
    {0x00F6D36C, 8, {0x48, 0x83, 0x3D, 0xC4, 0x7C, 0x1F, 0x08, 0x00}},              // cmp [0x9165038], 0: fills an empty slot only
    {0x05BFE93D, 10, {0x48, 0xB9, 0xB0, 0x57, 0xFC, 0xD6, 0x0A, 0xB0, 0x74, 0xEF}},  // movabs rcx, the 1x1 white's name
    {0x05BFE957, 7, {0x48, 0x89, 0x05, 0xD2, 0x85, 0x1D, 0x04}},                    // mov [0x9DD6F30], rax: the 1x1 white
};

uint8_t* g_snowObj = nullptr;       // the renderer, once checked
FallenItem* g_fallen = nullptr;     // its eight items
FallenItem g_fallenOrig[8];         // as the game had them
uint64_t g_bufOrig[3] = {};         // its three constant buffers
int32_t g_typeOrig = 0;
uint8_t g_flagsOrig[2] = {};        // +0x808 (the built-up layer) and +0x810 (no temperature) as the game had them
bool g_fallenChanged = false;
int g_fallenState = 0;              // 0 not looked, 1 ready, -1 not this build / not made yet
std::string g_fallenWhy;
int g_groundSel = 0;                // the Snow on the Ground list: 0 follow the snow, else kGround index + 1
int g_groundNow = 0;                // kGround index in force
bool g_winterHeld = false;          // the season held at winter (renderer not usable)
float g_levelNow = -0.01f, g_levelTarget = -0.01f;  // the snow level, eased towards its target
double g_groundCheck = 0;
void* g_testSnowObj = nullptr;      // the simulator's renderer (testFallen)
uint8_t* g_testImage = nullptr;     // the simulator's image (testSnowImage): the coverage slot and the white texture
uint64_t g_coverOrig = 0;           // the coverage slot as the game had it
bool g_coverSet = false;            // the 1x1 white is in it

bool fallenShape(const FallenItem* it) {
    for (int i = 0; i < 8; ++i) {
        const FallenItem& f = it[i];
        if (f.channel != (i & 1) || f.season < 0 || f.season > 3 || f.season != it[i & ~1].season) return false;
        if (!(f.fadeStart > 0.f && f.fadeEnd >= f.fadeStart && f.fadeEnd < 1e6f) || !(f.intensity >= 0.f && f.intensity <= 10.f))
            return false;
    }
    return it[0].season == 0;
}

template <class T> T objAt(int off) { T v; memcpy(&v, g_snowObj + off, sizeof v); return v; }
template <class T> void objSet(int off, T v) { memcpy(g_snowObj + off, &v, sizeof v); }

// The coverage texture: the engine's 1x1 white while there's snow on the ground, the game's own (black) after.
void coverApply(bool on) {
    uint8_t* base = g_testImage ? g_testImage : g_testSnowObj ? nullptr : static_cast<uint8_t*>(getGameBase());
    if (!base) return;
    const uint64_t slot = reinterpret_cast<uint64_t>(base) + kCoverRva;
    uint64_t cur = 0, white = 0;
    if (!readMem(slot, &cur, 8)) return;
    if (!on) {
        if (g_coverSet && readMem(reinterpret_cast<uint64_t>(base) + kWhiteTexRva, &white, 8) && cur == white)
            memcpy(reinterpret_cast<void*>(slot), &g_coverOrig, 8);
        g_coverSet = false;
        return;
    }
    if (!readMem(reinterpret_cast<uint64_t>(base) + kWhiteTexRva, &white, 8) || !white || cur == white) return;
    if (!g_coverSet) util::log("weather: snow on the ground: coverage texture %llX -> the 1x1 white %llX", (unsigned long long)cur,
                               (unsigned long long)white);
    g_coverOrig = cur;  // the game's (0: none streamed, the black default drawn), or what its set-up left
    memcpy(reinterpret_cast<void*>(slot), &white, 8);
    g_coverSet = true;
}

// The renderer, checked: the build, the code that sets and reads each field, then the object itself.
bool fallenReady() {
    if (g_fallenState) return g_fallenState > 0;
    if (g_testSnowObj) {
        g_snowObj = static_cast<uint8_t*>(g_testSnowObj);
    } else {
        if (!snowOk()) { g_fallenState = -1; g_fallenWhy = "1.0.2.1 only"; return false; }
        const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
        for (const CodeSig& c : kSnowCode) {
            uint8_t got[24] = {};
            if (!readMem(reinterpret_cast<uint64_t>(base) + c.rva, got, c.n) || memcmp(got, c.b, c.n) != 0) {
                g_fallenState = -1;
                g_fallenWhy = "the snow renderer's code isn't where 1.0.2.1 has it";
                util::log("weather: snow on the ground off: code at 0x%X differs", c.rva);
                return false;
            }
        }
        uint64_t obj = 0;
        if (!readMem(reinterpret_cast<uint64_t>(base) + kSnowObjRva, &obj, 8) || !obj) {
            g_fallenWhy = "the snow renderer isn't made yet";  // looked at again next time
            return false;
        }
        uint8_t probe[0x2C0];
        if (!readMem(obj, probe, sizeof probe)) { g_fallenWhy = "the snow renderer can't be read"; return false; }
        g_snowObj = reinterpret_cast<uint8_t*>(obj);
    }
    const uint64_t items = objAt<uint64_t>(kItemsOff);
    const uint16_t count = objAt<uint16_t>(kCountOff);
    FallenItem probe[8];
    if (count != 8 || !readMem(items, probe, sizeof probe) || !fallenShape(probe) || !objAt<uint64_t>(kBufOff) ||
        !objAt<uint64_t>(kBufOff + 8) || !objAt<uint64_t>(kBufOff + 16)) {
        g_fallenState = -1;
        g_fallenWhy = "the snow renderer isn't as 1.0.2.1 makes it";
        util::log("weather: snow on the ground off: renderer at %p: %u items at 0x%llX, buffers %llX %llX %llX", g_snowObj, count,
                  (unsigned long long)items, (unsigned long long)objAt<uint64_t>(kBufOff), (unsigned long long)objAt<uint64_t>(kBufOff + 8),
                  (unsigned long long)objAt<uint64_t>(kBufOff + 16));
        g_snowObj = nullptr;
        return false;
    }
    g_fallen = reinterpret_cast<FallenItem*>(items);
    memcpy(g_fallenOrig, g_fallen, sizeof g_fallenOrig);
    for (int i = 0; i < 3; ++i) g_bufOrig[i] = objAt<uint64_t>(kBufOff + 8 * i);
    g_typeOrig = objAt<int32_t>(kTypeOff);
    g_flagsOrig[0] = objAt<uint8_t>(0x808);
    g_flagsOrig[1] = objAt<uint8_t>(0x810);
    g_fallenState = 1;
    util::log("weather: snow on the ground: renderer at %p (coverage type %d, enabled %u, items at %p, buffers %llX %llX %llX)",
              g_snowObj, g_typeOrig, unsigned(objAt<uint8_t>(kEnabledOff)), (void*)g_fallen, (unsigned long long)g_bufOrig[0],
              (unsigned long long)g_bufOrig[1], (unsigned long long)g_bufOrig[2]);
    return true;
}

// The look for one strength (0 none: the game's own, put back).
void fallenApply(int g) {
    if (g_fallenState != 1) return;
    if (!fallenShape(g_fallen)) {  // the renderer was remade (a reload): check it again next time
        util::log("weather: snow on the ground: the renderer changed; checking again");
        g_fallenState = 0;
        g_fallenChanged = false;
        return;
    }
    if (g <= 0) {
        if (g_fallenChanged) {
            memcpy(g_fallen, g_fallenOrig, sizeof g_fallenOrig);
            for (int i = 0; i < 3; ++i) objSet<uint64_t>(kBufOff + 8 * i, g_bufOrig[i]);
            objSet<int32_t>(kTypeOff, g_typeOrig);
            objSet<uint8_t>(0x808, g_flagsOrig[0]);
            objSet<uint8_t>(0x810, g_flagsOrig[1]);
            coverApply(false);
        }
        g_fallenChanged = false;
        return;
    }
    const Ground& k = kGround[g];
    for (int i = 0; i < 8; ++i) {
        FallenItem v = g_fallenOrig[i & 1];  // winter, terrain or props
        v.season = g_fallenOrig[i].season;
        v.channel = g_fallenOrig[i].channel;
        v.extra = g_fallenOrig[i].extra;
        if (k.wrap > 0.f) {
            v.wrap = std::max(v.wrap, k.wrap);
            v.threshold = 0.f;
            v.intensity = std::max(v.intensity, 1.f);
        }
        if (k.fadeEnd > 0.f) {
            v.fadeStart = std::max(v.fadeStart, k.fadeStart);
            v.fadeEnd = std::max(v.fadeEnd, k.fadeEnd);
        }
        if (k.solid) v.noiseOff = 1;
        if (memcmp(&g_fallen[i], &v, sizeof v) != 0) g_fallen[i] = v;
    }
    // The buffers the draw binds: winter's full cover for Covered and up, the game's own (the xmas look) for Light.
    for (int i = 0; i < 3; ++i) {
        const uint64_t want = k.winterLook ? g_bufOrig[0] : g_bufOrig[i];
        if (objAt<uint64_t>(kBufOff + 8 * i) != want) objSet<uint64_t>(kBufOff + 8 * i, want);
    }
    if (objAt<int32_t>(kTypeOff) != 2) objSet<int32_t>(kTypeOff, 2);  // xmas coverage: drawn everywhere
    if (objAt<uint8_t>(0x810) != 1) objSet<uint8_t>(0x810, 1);        // built up whatever the temperature
    if (objAt<uint8_t>(0x808) != 1) objSet<uint8_t>(0x808, 1);        // and drawn with the built-up layer
    coverApply(true);                                                   // and lying everywhere (the coverage white)
    g_fallenChanged = true;
}

std::string nameOf(uint32_t h) {
    if (!h) return "-";
    for (const Type& t : kTypes)
        if (util::joaat(t.id) == h) return t.group >= 2 ? std::string(t.label) + " (" + kGroupNames[t.group] + ")" : t.label;
    char buf[16];
    snprintf(buf, sizeof buf, "0x%08X", h);
    return buf;
}

std::string displayNameOf(uint32_t h) {
    if (!h) return "-";
    for (const Type& t : kTypes)
        if (util::joaat(t.id) == h) {
            std::string out = i18n::tr(t.label);
            if (t.group >= 2) out += " (" + i18n::tr(kGroupNames[t.group]) + ")";
            return out;
        }
    char buf[16];
    snprintf(buf, sizeof buf, "0x%08X", h);
    return buf;
}

int indexOf(const char* id) {
    for (int i = 0; i < kTypeCount; ++i)
        if (!strcmp(kTypes[i].id, id)) return i;
    return -1;
}
}  // namespace

void apply(int i) {
    if (i < 0 || i >= kTypeCount) return;
    const uint32_t before = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
    if (g_cur < 0) g_gameHash = before;  // the game's own weather, to hand back to later
    g_cur = i;
    g_hash = util::joaat(kTypes[i].id);
    g_seen = 0;
    g_reapplied = 0;
    force(true);
    if (g_keep || g_hold.flipped) setFrozen(g_keep);
    weatherhold::start(g_hold, util::now());
    const uint32_t prev = MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), next = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
    if (prev == next && next) g_seen = next;
    const bool refused = next != g_hash && next == before && prev == before;
    util::log("weather: %s (%s 0x%08X): game now 0x%08X -> 0x%08X%s", kTypes[i].label, kTypes[i].id, g_hash, prev, next,
              next == g_hash ? "" : refused ? " (NOT TAKEN: not a loaded weather type)" : " (remapped)");
    if (refused) {
        const std::string msg = util::fmt(i18n::tr("%s isn't a weather this game has loaded").c_str(), displayNameOf(g_hash).c_str());
        util::notify("%s", msg.c_str());
    }
    for (size_t r = 0; r < g_main.size(); ++r)
        if (g_main[r] == i) g_sel = int(r);
    g_check = util::now() + 0.5;
    g_nextDraw = util::now() + g_randomMin * 60.0;  // Random Weather: this one stays its time, one you picked too
    if (g_tcHash) tcApply(0.5f);  // a weather change can drop the script modifier
}

// The weather back to the game's (not rain, wind or snow).
void releaseWeather() {
    g_keep = false;
    g_cur = -1;
    setFrozen(false);
    MISC::CLEAR_OVERRIDE_WEATHER();
    MISC::CLEAR_WEATHER_TYPE_PERSIST();
    // A forced weather that isn't in the cycle stays persistent after the clear (the cycle stays stopped). Setting a
    // weather that is in the cycle the cycle's way (now, not persistent) ends it: the game's own weather from before
    // Kerosene took over, or else the one the clear moved to.
    for (uint32_t h : {g_gameHash, MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME()}) {
        if (!forcedPersist()) break;
        if (h && game::nativeOk(kSetWeather)) vh::invoke<void>(kSetWeather, h, 1, 0, 0, 0.0f, 0, 0);
    }
    if (forcedPersist()) {  // still: a random weather of the cycle, then that one the cycle's way
        MISC::SET_RANDOM_WEATHER_TYPE(FALSE, FALSE);
        const uint32_t h = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
        if (h && game::nativeOk(kSetWeather)) vh::invoke<void>(kSetWeather, h, 1, 0, 0, 0.0f, 0, 0);
    }
    g_gameHash = 0;
}

// Random Weather, every frame. Keep This Weather, Snow and a mission's own weather go first: it waits, and its time starts
// when they let go.
void drawWeather(double now) {
    if (g_keep || g_snow || weatherfix::missionNow() > 0) { g_nextDraw = now + g_randomMin * 60.0; return; }
    if (now < g_nextDraw) return;
    constexpr int n = int(sizeof(kEveryday) / sizeof(kEveryday[0]));
    int k = rand() % n;
    if (indexOf(kEveryday[k]) == g_cur) k = (k + 1 + rand() % (n - 1)) % n;  // always another one
    g_drawn = indexOf(kEveryday[k]);
    apply(g_drawn);
}

// The weather it set back to the game's own. One you picked since stays, and so does one Keep This Weather holds.
void dropDrawn() {
    if (g_drawn < 0) return;
    if (g_snow) { if (g_beforeSnow == g_drawn) g_beforeSnow = -1; }  // Snow Off hands the weather to the game then
    else if (g_cur == g_drawn && !g_keep) releaseWeather();
    g_drawn = -1;
}
void settle() { if (g_hold.flipped) setFrozen(g_keep); }
void unloadNow() { dropDrawn(); settle(); }  // before a plugin reload (world.cpp)

// Snow on the Ground: what Snow and the list ask for, the snow level eased to it (tick), the look of the game's own
// fallen snow, and winter held where the look can't be set.
int groundWanted() {
    if (!kGroundBuiltIn) return 0;
    return g_groundSel > 0 ? std::min(g_groundSel - 1, kGroundCount - 1) : kSnowLevels[g_snow].ground;
}

void groundUpdate() {
    if (!kGroundBuiltIn) {  // a release build: the snow level as 0.12.1 set it, at once
        g_groundNow = 0;
        g_levelNow = g_levelTarget = kSnowLevels[g_snow].level;
        setSnowLevel(g_levelNow);
        return;
    }
    const int g = groundWanted();
    if (g > 0) fallenReady();
    if (g != g_groundNow) util::log("weather: snow on the ground: %s -> %s (renderer %s)", kGround[g_groundNow].name, kGround[g].name,
                                    g_fallenState == 1 ? "ready" : g_fallenState < 0 ? g_fallenWhy.c_str() : "not made yet");
    g_groundNow = g;
    g_levelTarget = kGround[g].level;
    if (g <= 0 && g_levelNow >= 0.f) { g_levelNow = -0.01f; setSnowLevel(-0.01f); }
    fallenApply(g);
    const bool hold = g > 0 && g_fallenState == -1;
    if (hold != g_winterHeld) {
        g_winterHeld = hold;
        weatherfix::holdSeason(hold ? 0 : -1);
    }
}

void snowOff() {
    g_snowSel = 0;
    if (!g_snow) return;
    g_snow = 0;
    groundUpdate();
    tcClear();
    if (g_wind) { g_wind = 0; MISC::SET_WIND_SPEED(-1.0f); }
    if (g_beforeSnow >= 0) apply(g_beforeSnow);
    else releaseWeather();
    g_beforeSnow = -1;
}

void snowOn(int level) {
    if (level <= 0 || level >= kSnowCount) return snowOff();
    const SnowLevel& s = kSnowLevels[level];
    if (!g_snow) g_beforeSnow = g_cur;
    if (g_rain) g_rain = 0;  // one script modifier: the snow's
    g_snow = g_snowSel = level;
    const int w = indexOf(s.weather);
    if (w >= 0 && g_cur != w) apply(w);
    tcSet("w_mod_misc_hail", s.hail);
    groundUpdate();
    if (!snowOk()) util::log("weather: snow without the snow level (not 1.0.2.1)");
    if (s.wind >= 0.f) { g_wind = 5; MISC::SET_WIND_SPEED(s.wind); }
    else if (g_wind == 5) { g_wind = 0; MISC::SET_WIND_SPEED(-1.0f); }
}

void setRain(int i) {
    if (i < 0 || i >= int(sizeof kRainMods / sizeof kRainMods[0])) return;
    if (g_snow) snowOff();
    g_rain = i;
    if (kRainMods[i]) tcSet(kRainMods[i], 1.f);
    else tcClear();
}

void backToNormal() {
    g_random = false;
    g_drawn = -1;
    if (g_snow) snowOff();
    if (g_groundSel || g_groundNow) { g_groundSel = 0; groundUpdate(); }
    tcClear();
    releaseWeather();
    g_rain = g_wind = 0;
    MISC::SET_RAIN(-1.0f);  // up to 0.9.1 the Rain list set this; hand it back too
    MISC::SET_WIND_SPEED(-1.0f);
    util::log("weather: back to the game's (persistent now 0x%08X, next 0x%08X)", forcedPersist(),
              MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME());
}

bool applyName(const std::string& name) {
    for (int i = 0; i < kTypeCount; ++i)
        if (util::lower(name) == kTypes[i].id || util::lower(name) == util::lower(kTypes[i].label)) { apply(i); return true; }
    util::log("weather: no weather type \"%s\"", name.c_str());
    return false;
}

void logState(const char* tag) {
    uint32_t persist = 0, other = 0;
    if (game::nativeOk(kForced)) vh::invoke<void>(kForced, &persist, &other);
    util::log("weather %s: 0x%08X -> 0x%08X (%s), persistent 0x%08X, other 0x%08X, wind %.1f, snow %.2f (override %.2f), "
              "timecycle modifier %d (ours %d)", tag,
              MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME(),
              nameOf(MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME()).c_str(), persist, other, MISC::GET_WIND_SPEED(),
              MISC::GET_SNOW_LEVEL(), snowOk() ? *g_snowLevel : -99.f, GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX(), g_tcIndex);
}

void snowLevelLab(float v) { setSnowLevel(v); }

void snowLab(float v) {
    if (v < 0.f) return snowOff();
    int best = 1;
    auto lv = [](int i) { return kGroundBuiltIn ? kGround[kSnowLevels[i].ground].level : kSnowLevels[i].level; };
    for (int i = 1; i < kSnowCount; ++i)
        if (std::fabs(lv(i) - v) < std::fabs(lv(best) - v)) best = i;
    snowOn(best);
}

// Lab `wdump`: the weather types the running game has loaded, the remap table, and the data of the weather now
// shown as floats, to match against weather.xml's <WeatherTypeDatas>.
void dumpTypes() {
    if (!snowOk()) return util::log("weather dump: not on 1.0.2.1");
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t count = 0, rcount = 0;
    uint64_t arr = 0, rarr = 0;
    if (!readMem(base + kTypeCountRva, &count, 4) || !readMem(base + kTypeArrayRva, &arr, 8) || count > 1000)
        return util::log("weather dump: type table unreadable (count %u)", count);
    readMem(base + kRemapCountRva, &rcount, 4);
    readMem(base + kRemapArrayRva, &rarr, 8);
    util::log("weather dump: %u types at 0x%llX, %u remaps", count, (unsigned long long)arr, rcount);
    for (uint32_t i = 0; i < rcount && i < 64; ++i) {
        uint32_t pair[2] = {};
        if (readMem(rarr + i * 8ull, pair, 8)) util::log("weather dump: remap %s -> %s", nameOf(pair[0]).c_str(), nameOf(pair[1]).c_str());
    }
    const uint32_t shown = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
    std::string line;
    for (uint32_t i = 0; i < count; ++i) {
        uint8_t e[0x38] = {};
        if (!readMem(arr + i * 0x38ull, e, sizeof e)) break;
        uint32_t h;
        uint64_t dat;
        memcpy(&h, e, 4);
        memcpy(&dat, e + 0x28, 8);
        line += util::fmt("%u:%s ", i, nameOf(h).c_str());
        if (line.size() > 400) { util::log("weather dump: types %s", line.c_str()); line.clear(); }
        if (h == shown) {
            float f[128] = {};
            if (!readMem(dat, f, sizeof f)) { util::log("weather dump: %s data unreadable", nameOf(h).c_str()); continue; }
            for (int k = 0; k < 128; k += 16) {
                std::string row;
                for (int j = k; j < k + 16; ++j) row += util::fmt(" %g", f[j]);
                util::log("weather dump: %s data +0x%03X:%s", nameOf(h).c_str(), k * 4, row.c_str());
            }
        }
    }
    if (!line.empty()) util::log("weather dump: types %s", line.c_str());
}

bool owned() { return g_cur >= 0 || g_keep || g_snow; }
int hasFrozen() { return g_keep ? 2 : owned() ? 1 : 0; }

void reset() {
    if (g_cur >= 0 || g_keep || g_random || g_rain || g_wind || g_snow || g_tcHash || g_groundSel || g_groundNow) backToNormal();
}

// Lab (0.13.0): the fallen snow settings, one field of them, and Snow on the Ground by number.
void fallenLab() {
    fallenReady();
    if (g_fallenState != 1) return util::log("weather lab: snow renderer not ready (%s)", g_fallenWhy.c_str());
    const char* const seasons[] = {"winter", "spring", "third", "fall"};
    for (int i = 0; i < 8; ++i) {
        const FallenItem& f = g_fallen[i];
        util::log("weather lab: fallen %d (%s %s): intensity %.2f wrap %.2f spec %.2f rough %.2f bump %.3f sharp %.3f nblend %.3f "
                  "fade %.0f-%.0f noise %.0f/%.0f threshold %.2f noiseOff %d extra %.2f", i, seasons[f.season & 3],
                  f.channel ? "props" : "terrain", f.intensity, f.wrap, f.specInt, f.roughness, f.bumpScale, f.sharpness, f.normalBlend,
                  f.fadeStart, f.fadeEnd, f.noise1, f.noise2, f.threshold, f.noiseOff, f.extra);
    }
    float limits[2];
    memcpy(limits, g_snowObj + 0x3E8, 8);
    util::log("weather lab: renderer %p: coverage type %d (game's %d), enabled %u, draw limit %.1f / stream limit %.1f, buffers "
              "%llX %llX %llX (game's %llX %llX %llX), flags 808-811 %02X %02X %02X %02X %02X %02X %02X %02X %02X %02X, txd %llX",
              g_snowObj, objAt<int32_t>(kTypeOff), g_typeOrig, unsigned(objAt<uint8_t>(kEnabledOff)), limits[0], limits[1],
              (unsigned long long)objAt<uint64_t>(kBufOff), (unsigned long long)objAt<uint64_t>(kBufOff + 8),
              (unsigned long long)objAt<uint64_t>(kBufOff + 16), (unsigned long long)g_bufOrig[0], (unsigned long long)g_bufOrig[1],
              (unsigned long long)g_bufOrig[2], g_snowObj[0x808], g_snowObj[0x809], g_snowObj[0x80A], g_snowObj[0x80B], g_snowObj[0x80C],
              g_snowObj[0x80D], g_snowObj[0x80E], g_snowObj[0x80F], g_snowObj[0x810], g_snowObj[0x811], (unsigned long long)objAt<uint64_t>(0x840));
    const uint8_t* base = static_cast<const uint8_t*>(getGameBase());
    float frame[36] = {};
    if (base && readMem(reinterpret_cast<uint64_t>(base) + 0x091651B8, frame, sizeof frame))
        util::log("weather lab: per-frame block: %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f %.2f", frame[0], frame[1], frame[2],
                  frame[3], frame[4], frame[5], frame[6], frame[7], frame[8], frame[9]);
    uint64_t cover[3] = {};
    if (base && readMem(reinterpret_cast<uint64_t>(base) + kCoverRva, &cover[0], 8) &&
        readMem(reinterpret_cast<uint64_t>(base) + kWhiteTexRva, &cover[1], 8) && readMem(reinterpret_cast<uint64_t>(base) + 0x0A958670, &cover[2], 8))
        util::log("weather lab: coverage texture %llX (the 1x1 white %llX, the black default %llX; game's %llX, ours %s)",
                  (unsigned long long)cover[0], (unsigned long long)cover[1], (unsigned long long)cover[2], (unsigned long long)g_coverOrig,
                  g_coverSet ? "in" : "not in");
    util::log("weather lab: snow level %.2f (target %.2f), game snow level %.2f, season %s", g_levelNow, g_levelTarget,
              MISC::GET_SNOW_LEVEL(), g_winterHeld ? "held at winter" : "the game's");
}

void fallenSetLab(const std::string& which, const std::string& field, float v) {
    fallenReady();
    if (g_fallenState != 1) return util::log("weather lab: wfset: snow renderer not ready (%s)", g_fallenWhy.c_str());
    if (field == "type") {  // wfset - type N [reinit]: the coverage type; `wfset reinit type N` also runs the game's set-up
        objSet<int32_t>(kTypeOff, int32_t(v));
        g_fallenChanged = true;
#if defined(_WIN32) && defined(_MSC_VER)
        if (which == "reinit" && !g_testSnowObj) {  // the game's own set-up for the type (0x3A07550): textures, streaming
            using Fn = void(__fastcall*)(void*);
            reinterpret_cast<Fn>(static_cast<uint8_t*>(getGameBase()) + 0x03A07550)(g_snowObj);
        }
#endif
        return util::log("weather lab: coverage type %d%s", int32_t(v), which == "reinit" ? " (set up by the game)" : "");
    }
    if (field == "byte" || field == "float") {  // wfset OFFSET byte|float VALUE: one field of the renderer (hex offset)
        const int off = int(strtol(which.c_str(), nullptr, 16));
        if (off < 0 || off > 0x84C) return util::log("weather lab: wfset: offset 0..84C");
        if (field == "byte") objSet<uint8_t>(off, uint8_t(v));
        else objSet<float>(off, v);
        g_fallenChanged = true;
        return util::log("weather lab: renderer +0x%X = %g", off, v);
    }
    if (field == "buf") {  // wfset SLOT buf FROM: the draw's buffer SLOT (0..2) made the game's buffer FROM (0..2)
        const int slot = atoi(which.c_str()), from = int(v);
        if (slot < 0 || slot > 2 || from < 0 || from > 2) return util::log("weather lab: wfset: slot and buffer 0..2");
        objSet<uint64_t>(kBufOff + 8 * slot, g_bufOrig[from]);
        g_fallenChanged = true;
        return util::log("weather lab: buffer slot %d = the game's buffer %d", slot, from);
    }
    static const char* const names[] = {"intensity", "wrap", "spec", "rough", "bump", "sharp", "nblend", "fadestart", "fadeend",
                                        "noise1", "noise2", "threshold", "noiseoff"};
    int f = -1;
    for (int i = 0; i < 13; ++i) if (field == names[i]) f = i;
    if (f < 0) return util::log("weather lab: wfset: no field %s", field.c_str());
    for (int i = 0; i < 8; ++i) {
        if (which != "all" && atoi(which.c_str()) != i) continue;
        if (f == 12) g_fallen[i].noiseOff = int32_t(v);
        else reinterpret_cast<float*>(&g_fallen[i])[f] = v;
    }
    g_fallenChanged = true;
    util::log("weather lab: fallen %s %s = %.3f", which.c_str(), field.c_str(), v);
}

void groundLab(int g) {
    g_groundSel = g <= 0 ? 1 : std::min(g, kGroundCount - 1) + 1;
    groundUpdate();
}

// Simulator only: a renderer standing in for the game's (its eight items, three buffers, coverage type).
void testFallen(void* obj) {
    g_testSnowObj = obj;
    g_snowObj = nullptr;
    g_fallen = nullptr;
    g_fallenState = 0;
}
void testSnowImage(void* image) { g_testImage = static_cast<uint8_t*>(image); g_coverSet = false; }
int testGroundState() { return g_fallenState; }
float testSnowLevelNow() { return g_levelNow; }

// DllMain detach: the game's own fallen snow look and snow level back (memory only, no natives).
void shutdown() {
    if (g_fallenChanged && g_fallenState == 1 && g_snowObj && fallenShape(g_fallen)) {
        memcpy(g_fallen, g_fallenOrig, sizeof g_fallenOrig);
        for (int i = 0; i < 3; ++i) objSet<uint64_t>(kBufOff + 8 * i, g_bufOrig[i]);
        objSet<int32_t>(kTypeOff, g_typeOrig);
        objSet<uint8_t>(0x808, g_flagsOrig[0]);
        objSet<uint8_t>(0x810, g_flagsOrig[1]);
        coverApply(false);
    }
    g_fallenChanged = false;
    if (g_snowState > 0 && g_snowLevel && g_levelNow >= 0.f) *g_snowLevel = -0.01f;
}

void addItems(int menu) {
    // The other groups' submenus first (ui::create can move the menus).
    int sub[7] = {};
    for (int g = 1; g <= 6; ++g) {
        sub[g] = ui::create(kGroupNames[g]);
        for (int i = 0; i < kTypeCount; ++i) {
            if (kTypes[i].group != g) continue;
            const std::string desc = util::fmt(i18n::tr("%s weather (%s).").c_str(), i18n::tr(kGroupNames[g]).c_str(), kTypes[i].id);
            ui::get(sub[g]).action(kTypes[i].label, desc,
                                   [i] { apply(i); })
                .val([i] { return g_cur == i ? i18n::tr("On") : std::string(); });
        }
    }
    const int more = ui::create("More Weather Types");
    for (int g = 1; g <= 6; ++g) ui::get(more).link(kGroupNames[g], sub[g], kGroupDesc[g]);

    std::vector<std::string> names, snowNames;
    g_main.clear();
    for (int i = 0; i < kTypeCount; ++i)
        if (kTypes[i].group == 0) { g_main.push_back(i); names.push_back(kTypes[i].label); }
    for (int i = 0; i < kSnowCount; ++i) snowNames.push_back(kSnowLevels[i].name);  // Whiteout in lab builds only
    ui::get(menu)
        .list("Weather", &g_sel, names, "Sets the weather at once, clouds and all, and it stays: the weather cycle waits.",
              [] { if (g_sel >= 0 && g_sel < int(g_main.size())) apply(g_main[size_t(g_sel)]); })
        .quietRestore()  // the pick comes back; Keep This Weather (if it was on) puts it on again (Remember Options)
        .link("More Weather Types", more, "Every other weather type of the game: classic, seasonal and mission weathers.")
        .toggle("Keep This Weather", &g_keep,
                "Also stops the game's weather updates, and puts the weather back at once if a mission or script "
                "changes it.",
                [] {
                    setFrozen(g_keep);
                    if (g_keep && g_cur < 0) apply(g_main.empty() ? 0 : g_main[size_t(g_sel)]);
                })
        .toggle("Random Weather", &g_random,
                "Another everyday weather every few minutes: sun, clouds, fog, rain or thunder, no hurricane or sandstorm. "
                "Waits in a mission, and while Keep This Weather or Snow is on. Off: the game's own weather goes on.",
                [] { g_nextDraw = 0; if (!g_random) dropDrawn(); })
        .exp()
        .markNew("0.15.5")
        .integer("New Weather Every", &g_randomMin, 1, 30, 1, "%d min",
                 "How long Random Weather leaves each one. A weather you pick yourself stays that long too.",
                 [] { g_nextDraw = std::min(g_nextDraw, util::now() + g_randomMin * 60.0); })
        .markNew("0.15.5")
        .list("Rain", &g_rain, std::vector<std::string>(std::begin(kRainNames), std::end(kRainNames)),
              "Rain on top of any weather. Weather Decides hands it back. Rain and Snow take turns.",
              [] { setRain(g_rain); })
        .exp()
        .list("Wind", &g_wind, std::vector<std::string>(std::begin(kWindNames), std::end(kWindNames)),
              "Wind speed: trees, flags, waves. Weather Decides hands it back.",
              [] { MISC::SET_WIND_SPEED(kWind[g_wind]); });
    ui::Menu& m = ui::get(menu);
    if (!kGroundBuiltIn) {  // a release build: Snow and Snow Day as 0.12.1 had them
        m.list("Snow", &g_snowSel, snowNames,
               "GTA VI has no falling snow, so this uses its hail effect (white flakes) on a rainy sky, with snow on "
               "cars and grass. Off restores the weather.",
               [] { if (g_snowSel) snowOn(g_snowSel); else snowOff(); })
            .exp()
            .action("Snow Day", "Heavy snow, straight away.", [] { snowOn(4); })
            .exp();
    } else {
    m.list("Snow", &g_snowSel, snowNames,
              "Falling snow (the game's white hail flakes) on a snowy sky, with snow on the ground and cars. "
              "Whiteout adds a gale. Off restores the weather.",
              [] { if (g_snowSel) snowOn(g_snowSel); else snowOff(); })
        .exp()
        .list("Snow on the Ground", &g_groundSel, std::vector<std::string>(std::begin(kGroundPicks), std::end(kGroundPicks)),
              "The game's snow cover on the ground, roofs, trees and cars. Follow the Snow matches the Snow row; "
              "Deep and Extreme reach farther. Builds up over a few seconds.",
              [] { groundUpdate(); })
        .exp()
        .markNew("0.13.0")
        .action("Snow Day", "Heavy snow, straight away, deep on the ground.", [] { snowOn(4); })
        .exp()
        .action("White Christmas", "A blanket of snow on everything to the horizon under light flurries.", [] {
            g_groundSel = 5;  // Extreme
            snowOn(1);
        })
        .exp()
        .markNew("0.13.0")
        .info("Snow Cover Settings", "Whether Aerosine has found the game's snow cover settings (looked for the "
              "first time snow settles).", [] {
            if (g_fallenState == 0 && g_groundNow <= 0) return i18n::tr("Not looked for yet");
            fallenReady();
            if (g_fallenState == 1) return i18n::tr(g_fallenChanged ? "Found: snow cover on" : "Found");
            if (g_fallenState < 0) return snowOk() ? i18n::tr("Not found: winter season used") : i18n::tr("1.0.2.1 only");
            return i18n::tr("Not made yet");
        });
    }
    m.action("Lightning Strike", "A lightning flash and thunder, now.", [] { MISC::FORCE_LIGHTNING_FLASH(); })
        .action("Back to Normal Weather", "Hands the weather, rain, wind and snow back to the game.", [] { backToNormal(); })
        .info("Current Weather", "What the game shows now (previous -> next while it changes).", [] {
            const uint32_t prev = MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), next = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
            return prev == next ? displayNameOf(next) : displayNameOf(prev) + " -> " + displayNameOf(next);
        });
}

// World tick, every frame. While Keep This Weather is on (two native reads), and every 2 s while a Rain or Snow module is ours
// (one read): each puts back what the game or a script took away.
void tick(double now) {
    // Snow on the Ground: the search's result, the snow level eased to its target (it builds up), the look kept.
    static double s_last = now;
    const double dt = std::min(0.25, std::max(0.0, now - s_last));
    s_last = now;
    if (g_groundNow > 0 && g_fallenState == 0 && now >= g_groundCheck) groundUpdate();  // the renderer made since
    if (g_groundNow > 0 && snowOk() && g_levelNow != g_levelTarget) {
        if (g_levelNow < 0.f) g_levelNow = 0.f;
        g_levelNow = std::min(g_levelTarget, g_levelNow + float(dt) * 0.12f);  // about 8 s to cover the ground
        if (g_levelNow > g_levelTarget) g_levelNow = g_levelTarget;
        *g_snowLevel = g_levelNow;
    }
    if (g_groundNow > 0 && now >= g_groundCheck) {
        g_groundCheck = now + 3.0;
        if (g_fallenState == 1) fallenApply(g_groundNow);           // kept (a load can put the game's type back)
        if (snowOk() && *g_snowLevel != g_levelNow) *g_snowLevel = g_levelNow;
        if (g_winterHeld) weatherfix::holdSeason(0);                // a loaded save put another season back
    }
    if (now >= g_tcCheck && tcOurs()) {
        g_tcCheck = now + 2.0;
        const int idx = GRAPHICS::GET_TIMECYCLE_MODIFIER_INDEX();
        if (idx != g_tcIndex) {
            tcApply(0.5f);
            if (++g_tcReapplied <= 10 || g_tcReapplied % 100 == 0)
                util::log("weather: timecycle module 0x%08X put back (was index %d, now %d)", g_tcHash, idx, g_tcIndex);
        }
    }
    if (g_random) drawWeather(now);
    holdTick(now);
    if (g_cur < 0 || !g_keep || now < g_check) return;
    const uint32_t prev = MISC::GET_PREV_WEATHER_TYPE_HASH_NAME(), next = MISC::GET_NEXT_WEATHER_TYPE_HASH_NAME();
    if (!g_seen && prev == next && next) g_seen = next;
    const uint32_t want = g_seen ? g_seen : g_hash;
    if (prev == want && next == want) return;
    // At once, then not again for half a second: a script that sets its own every frame isn't fought every frame. Without the
    // clouds: another weather that was there for a tick hasn't moved them, and switching them at once would show.
    g_check = now + 0.5;
    force(false);
    if (!g_hold.flipped) putFrozen(true);
    if (++g_reapplied <= 20 || g_reapplied % 100 == 0)
        util::log("weather: kept %s: the game had 0x%08X -> 0x%08X, put back (%d)", kTypes[g_cur].label, prev, next, g_reapplied);
}
}  // namespace weather
