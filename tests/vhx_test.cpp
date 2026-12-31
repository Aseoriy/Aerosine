// Kerosene - the newer ViceHook calls (src/vhx.cpp): the real vhx.cpp against a stand-in ViceHook.dll of any version, made
// from src/vhx_calls.inc. An older one must only turn features off, with the right sentence, and one line in the log.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /W4 /WX /wd4324 /D_CRT_SECURE_NO_WARNINGS /Isrc /Isdk\vicehook\inc tests\vhx_test.cpp
// (/wd4324: engine.h pads a struct on purpose)
#define NOMINMAX
#define VICEHOOK_BUILDING  // getHookVersion is made here, not imported
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

static HMODULE testModule(const wchar_t* name);
static FARPROC testProc(HMODULE, const char* name);
#define GetModuleHandleW testModule
#define GetProcAddress testProc
#include "../src/vhx.cpp"
#undef GetModuleHandleW
#undef GetProcAddress

using vhx::Feature;
using vhx::State;

static std::vector<std::string> g_logs;
static std::string vfmt(const char* f, va_list a) { char b[8192]; vsnprintf(b, sizeof b, f, a); return b; }
namespace util {
std::string fmt(const char* f, ...) { va_list a; va_start(a, f); auto s = vfmt(f, a); va_end(a); return s; }
void log(const char* f, ...) { va_list a; va_start(a, f); g_logs.push_back(vfmt(f, a)); va_end(a); }  // not cut, so a line that's too long shows
}  // namespace util
namespace i18n { std::string tr(std::string_view s) { return std::string(s); } }
namespace wine { std::string scripts(std::string s) { return s; } }  // the real one names install.sh under Wine

// The stand-in ViceHook.dll: its version, the calls it lacks or has against that version, and those it says 0 to.
struct Known { std::string name; uint32_t since; int feature; };
static std::vector<Known> g_known;
static std::vector<std::string> g_features;
static bool g_dllThere = true, g_allZero = false, g_vise = false;
static uint32_t g_have = 0x001D02;
static std::set<std::string> g_stripped, g_zero;
static int g_lookups = 0, g_asked = 0, g_wrongAsks = 0, g_soundAsks = 0;

uint32_t getHookVersion() { return g_have; }
static bool exported(const std::string& n) {
    if (g_stripped.count(n)) return false;
    if (n == "getHookFeature") return g_have >= 0x000C00;
    if (n == "vise_compat_vicehook_init") return g_vise;
    for (const Known& k : g_known) if (k.name == n) return k.since <= g_have;
    return false;
}
static int fakeFeature(const char* n) {
    ++g_asked;
    g_soundAsks += !strncmp(n, "audio", 5);
    if (!exported(n)) return ++g_wrongAsks, -1;
    return g_allZero || g_zero.count(n) ? 0 : 1;
}
static void fakeCall() {}
static HMODULE testModule(const wchar_t* name) { return !wcscmp(name, L"vise_core.dll") || (g_dllThere && !wcscmp(name, L"ViceHook.dll")) ? reinterpret_cast<HMODULE>(1) : nullptr; }
static FARPROC testProc(HMODULE m, const char* name) {
    ++g_lookups;
    if (!m || !exported(name)) return nullptr;
    return !strcmp(name, "getHookFeature") ? reinterpret_cast<FARPROC>(reinterpret_cast<void*>(&fakeFeature))
                                           : reinterpret_cast<FARPROC>(reinterpret_cast<void*>(&fakeCall));
}

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const std::string& what) { ok ? ++g_pass : ++g_fail; if (!ok) printf("FAIL  %s\n", what.c_str()); }
static bool has(const std::string& s, const std::string& part) { return s.find(part) != std::string::npos; }
static bool endsWith(const std::string& s, const std::string& e) { return s.size() >= e.size() && !s.compare(s.size() - e.size(), e.size(), e); }

static void dll(uint32_t version) {  // a clean ViceHook of this version
    g_dllThere = true, g_allZero = false, g_have = version;
    g_stripped.clear(), g_zero.clear();
}
static void start() {
    g_logs.clear(), g_lookups = g_asked = 0;
    vhx::start();
}

static std::string ver(uint32_t v) { return util::fmt("%u.%u.%u", v >> 16, v >> 8 & 0xFF, v & 0xFF); }
static uint32_t needOf(int f) { uint32_t m = 0; for (const Known& k : g_known) if (k.feature == f && k.since > m) m = k.since; return m; }
static const char* const kGame = "ViceHook can't do this in this game version yet.";
static const char* const kPart = "Your ViceHook.dll is missing a part this needs: close the game and run install.bat from the newest Aerosine zip.";
static std::string sentence(const std::string& need, const std::string& have) {
    return "Needs ViceHook " + need + " or newer. You have " + have + ": close the game and run install.bat from the newest Aerosine zip.";
}
static bool oneGoodLine() { return g_logs.size() == 1 && g_logs[0].size() < 1024 - 1 && !g_logs[0].compare(0, 10, "vicehook: "); }

// A ViceHook of this version: exactly the features it's too old for are off, each with its own sentence.
static void onVersion(uint32_t v, const std::vector<Feature>& on, const std::vector<Feature>& off) {
    const std::string at = ver(v) + ": ";
    dll(v), start();
    int ready = 0, wrong = 0;
    for (int f = 0; f < int(Feature::Count); ++f) {
        const bool want = needOf(f) <= v;
        const Feature id = Feature(f);
        ready += want;
        const bool ok = vhx::ready(id) == want && vhx::state(id) == (want ? State::Ready : State::OldViceHook) &&
                        vhx::why(id) == (want ? std::string() : sentence(ver(needOf(f)), ver(v)));
        if (!ok) ++wrong, printf("      %s%s: \"%s\"\n", at.c_str(), vhx::name(id), vhx::why(id).c_str());
    }
    check(!wrong, at + "every feature on or off as its calls say, with its sentence");
    check(vhx::readyCount() == ready, at + "readyCount");
    // By hand, so a mistake in the sum above shows
    for (Feature f : on) check(vhx::ready(f), at + vhx::name(f) + " is ready");
    for (Feature f : off) check(vhx::state(f) == State::OldViceHook, at + vhx::name(f) + " is off");
    check(oneGoodLine() && has(g_logs[0], "ViceHook " + ver(v)), at + "one log line, with the version");
}

int main() {
#define VHX_FEATURE(id, name) g_features.push_back(name);
#define VHX_CALL(name, a, b, c) g_known.push_back({#name, (a) << 16 | (b) << 8 | (c), int(g_features.size()) - 1});
#include "../src/vhx_calls.inc"
#undef VHX_FEATURE
#undef VHX_CALL
    const int features = int(Feature::Count);
    std::set<std::string> callNames;
    for (const Known& k : g_known) callNames.insert(k.name);
    const int calls = int(callNames.size());

    int sounds = 0;
    for (const Known& k : g_known) sounds += !k.name.compare(0, 5, "audio");

    // All there and working
    dll(0x002000), start();
    check(vhx::readyCount() == features, "0.32.0: everything ready");
    check(vhx::calls().vehiclePlateSet && vhx::calls().captureScreen, "the pointers are there");
    check(g_lookups == int(g_known.size()) + 2 && g_asked == int(g_known.size()) - sounds, "each call looked up once and asked once");
    check(!vhx::viseBridge(), "the real ViceHook, with vise_core.dll beside it: not VISE's");
    g_vise = true, start();
    check(vhx::viseBridge() && vhx::readyCount() == features, "VISE's own ViceHook.dll is known by its export");
    g_dllThere = false, start();
    check(!vhx::viseBridge(), "no ViceHook.dll: not VISE's");
    g_vise = false, dll(0x002000), start();
    check(sounds == 6 && g_soundAsks == 0, "but not the sound calls: asking would start Windows' sound");
    check(oneGoodLine() && g_logs[0] == util::fmt("vicehook: ViceHook 0.32.0, %d of %d calls found, every feature is ready", calls, calls), "one short log line");
    check(vhx::why(Feature::Plates).empty(), "no reason");
    check(!strcmp(vhx::name(Feature::Plates), "License plates") && vhx::needs(Feature::Plates) == 0x001500, "name and needs");
    check(vhx::needs(Feature::Prompts) == 0x001000 && vhx::needs(Feature::WornPieces) == 0x001C00 && vhx::needs(Feature::WornEquip) == 0x001D00, "needs is the newest of its calls");
    for (int f = 0; f < features; ++f) check(vhx::name(Feature(f)) == g_features[f], "the name of " + g_features[f]);

    // Sure of a yes: not for sound, what needs vicerpf, or without getHookFeature
    using F = Feature;
    const std::set<F> unsure = {F::WorldSounds, F::Catalogs, F::Thumbnails, F::Textures, F::Alerts};
    for (int f = 0; f < features; ++f) check(vhx::sure(F(f)) == !unsure.count(F(f)), "0.32.0: sure or not about " + g_features[f]);
    dll(0x000B00), start();
    check(vhx::ready(F::GiveWeapons) && !vhx::sure(F::GiveWeapons) && !vhx::sure(F::MapMarkers), "0.11.0, no getHookFeature: ready, not sure");
    dll(0x001000), start();
    check(vhx::ready(F::MapMarkerLooks) && !vhx::sure(F::MapMarkerLooks) && vhx::sure(F::MapMarkers), "0.16.0: a marker's colour does nothing yet: not sure");
    dll(0x001100), start();
    check(vhx::sure(F::MapMarkerLooks), "0.17.0: it does");
    dll(0x002000), g_zero = {"catalogGet"}, start();
    check(vhx::state(F::Catalogs) == State::NotThisGame && vhx::sure(F::Plates), "a no about the game lists is still a no");

    // Older ones
    onVersion(0x002000, {F::Alerts, F::Ammo, F::WheelItems, F::NewItems, F::SirenTraffic, F::WornEquip}, {});
    onVersion(0x001F00, {F::Alerts, F::Ammo}, {F::SaveCopies});
    onVersion(0x001D02, {F::Alerts, F::Ammo, F::WheelItems, F::NewItems, F::SirenTraffic, F::WornEquip}, {});
    onVersion(0x001B00, {F::Handling, F::Plates, F::Radio, F::Textures, F::PhoneScreens, F::Gradients},
              {F::Alerts, F::Ammo, F::WeaponStats, F::WheelItems, F::NewItems, F::SirenTraffic, F::WornPieces, F::Bodies, F::BoneMove});
    check(vhx::why(F::Alerts) == "Needs ViceHook 0.29.0 or newer. You have 0.27.0: close the game and run install.bat from the newest Aerosine zip.", "0.27.0: the sentence, word for word");
    check(vhx::why(F::Bodies) == "Needs ViceHook 0.28.1 or newer. You have 0.27.0: close the game and run install.bat from the newest Aerosine zip.", "0.27.0: another feature, its own version");
    check(has(g_logs[0], "missing (get ViceHook 0.32.0 or newer): vehicleSirenTraffic, alertOpen") && has(g_logs[0], "savesCancel") && !has(g_logs[0], "more"), "0.27.0: the log names them all");
    onVersion(0x001400, {F::BoneTurn, F::GameValues, F::PictureValues, F::Shops, F::ItemCounts, F::ImageParts, F::PhoneApps}, {F::Plates, F::Handling, F::EntityOwners, F::Gradients, F::PhoneScreens, F::Catalogs});
    onVersion(0x000F00, {F::MapMarkers, F::MapMarkerLooks, F::Objectives, F::Hints, F::Subtitles, F::Notices, F::WorldList, F::PicturePresets, F::Money, F::OtherMenus, F::Items, F::PhoneApps},
              {F::Prompts, F::WorldSounds, F::ItemCounts, F::PhoneScreens});
    check(!vhx::calls().hudPromptFor && vhx::calls().hudPromptShown, "0.15.0: half a feature's calls there, the feature off");
    onVersion(0x000B00, {F::MapMarkers, F::GiveWeapons, F::PhoneApps}, {F::OtherMenus, F::MapMarkerLooks, F::PhoneScreens});
    check(g_asked == 0 && has(g_logs[0], "no getHookFeature"), "0.11.0: no getHookFeature, not asked, and the log says so");
    onVersion(0x000300, {}, {F::MapMarkers, F::GiveWeapons, F::Handling});
    check(vhx::readyCount() == 0 && !vhx::calls().giveWeapon, "0.3.0: all off");

    // One call can't work here
    dll(0x002000), g_zero = {"vehiclePlateSet"}, start();
    check(vhx::state(F::Plates) == State::NotThisGame && vhx::why(F::Plates) == kGame, "a 0: can't work in this game, at once");
    check(vhx::readyCount() == features - 1, "the others are ready");
    check(oneGoodLine() && endsWith(g_logs[0], "; can't work in this game version: vehiclePlateSet") && !has(g_logs[0], "missing"), "the log names it");
    check(has(vhx::report(), "License plates: can't work in this game version; ViceHook says no to vehiclePlateSet\n"), "so does the report");

    // Missing beats 0
    dll(0x000F00), g_zero = {"hudPrompt"}, start();
    check(vhx::state(F::Prompts) == State::OldViceHook && vhx::why(F::Prompts) == sentence("0.16.0", "0.15.0"), "missing beats 0");
    check(oneGoodLine() && has(g_logs[0], "missing (get ViceHook 0.32.0 or newer)") && has(g_logs[0], "can't work in this game version: hudPrompt"), "the log has both");

    // No ViceHook.dll
    dll(0x001D02), g_dllThere = false, start();
    check(vhx::readyCount() == 0 && !vhx::calls().giveWeapon && vhx::state(F::GiveWeapons) == State::OldViceHook, "no ViceHook.dll: all off, no crash");
    check(vhx::why(F::GiveWeapons) == kPart && oneGoodLine() && has(g_logs[0], "wasn't found"), "and it says so");

    // New enough by its number, but a call isn't there
    dll(0x002000), g_stripped = {"alertPoll"}, start();
    check(vhx::state(F::Alerts) == State::OldViceHook && vhx::why(F::Alerts) == kPart && vhx::readyCount() == features - 1, "a call gone from a new ViceHook.dll: its own sentence");
    check(oneGoodLine() && endsWith(g_logs[0], "missing, though this version should have them: alertPoll"), "and in the log");
    check(has(vhx::report(), "Game pop-ups: this ViceHook.dll should have it, but doesn't; missing alertPoll\n"), "and in the report");

    // The longest lines
    dll(0x000300), start();
    check(oneGoodLine() && has(g_logs[0], " and ") && endsWith(g_logs[0], " more"), "all missing: under 1,024 bytes, ends in \"and N more\"");
    const size_t from = g_logs[0].find("newer): ") + 8, cut = g_logs[0].rfind(" and ");
    int named = 1;
    for (size_t i = from; i < cut; ++i) named += g_logs[0][i] == ',';
    check(named + atoi(g_logs[0].c_str() + cut + 5) == calls, "named and \"more\" add up to every call");
    dll(0x001D02), g_allZero = true, start();
    check(vhx::readyCount() == 1 && vhx::ready(F::WorldSounds) && oneGoodLine() && endsWith(g_logs[0], " more"), "a no to everything asked: the same, and only the sounds are ready");
    dll(0x001600), g_allZero = true, start();
    check(oneGoodLine() && has(g_logs[0], " more; can't work in this game version: ") && endsWith(g_logs[0], " more"), "both long: each list has its \"more\"");
    printf("longest log line: %d bytes\n", int(g_logs[0].size()));

    // Every line of the report
    dll(0x001B00), start();
    const std::string r = vhx::report();
    check(!r.compare(0, 16, "ViceHook 0.27.0,") && has(r, util::fmt("; %d of %d features ready\n", vhx::readyCount(), features)), "the report starts with the counts");
    check(has(r, "Game pop-ups: needs ViceHook 0.29.0; missing alertOpen, alertPoll, alertClose, alertState\n") && !has(r, "License plates"), "then only what's off");
    check(int(std::count(r.begin(), r.end(), '\n')) == 1 + features - vhx::readyCount() && r.back() == '\n', "one line each");
    check(g_wrongAsks == 0, "getHookFeature was never asked about a call that isn't there");

    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}
