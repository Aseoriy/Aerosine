// Kerosene - the songs of addons' radio stations (src/radio_songs.cpp) against a stand-in for the game's radio and ViceHook's sounds.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /W4 /WX /wd4324 /D_CRT_SECURE_NO_WARNINGS /Isrc /Isdk\vicehook\inc tests\radio_songs_test.cpp
#define VICEHOOK_BUILDING  // getGameBase is made here, not imported
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>
#include "../src/radio_songs.cpp"

static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) ++g_failed, printf("FAILED: %s\n", what);
}

// ---- the game: a manager in a global that code points at, and the function for the player's radio
static uint8_t g_radio[0x480];
static bool g_noRadio = false, g_badRadio = false;
static uint8_t* playersRadio(uint8_t*) { return g_badRadio ? reinterpret_cast<uint8_t*>(16) : g_noRadio ? nullptr : g_radio; }
struct Code { uint8_t bytes[16]; uint8_t* global; };
static uint8_t g_managerObject;
static Code g_code = {{0x48, 0x8B, 0x05, 9, 0, 0, 0, 0x8B, 0x80, 0x64, 0x09, 0, 0, 0xC3}, &g_managerObject};  // 7 + 9: the global
static int g_finds = 0, g_found = 1;
static void* fPatternFind(const char* bytes, int* count) {
    ++g_finds;
    *count = g_found;
    return !g_found ? nullptr : bytes[0] == '4' ? static_cast<void*>(&g_code) : reinterpret_cast<void*>(&playersRadio);
}
static uint8_t* g_base = nullptr;
void* getGameBase() { return g_base; }
static uint32_t g_station = 0;
static uint32_t fNow() { return g_station; }
// The values as the watcher saw them in game: 0x3D8 is 1 for two frames after a switch, then 0
static void radio(bool on, uint32_t station) {
    const uint32_t state = on ? 1 : 2;
    memcpy(g_radio + 0x200, &state, 4);
    g_radio[0x3D7] = on, g_radio[0x3D8] = 0;
    g_station = station;
}

// ---- ViceHook's sounds
struct Sound { std::wstring path; float volume; bool over; };
static std::map<int, Sound> g_sounds;
static int g_next = 1, g_plays = 0;
static bool g_refuse = false;
static int fPlay(const wchar_t* path, float volume, BOOL) {
    ++g_plays;
    if (g_refuse) return 0;
    g_sounds[g_next] = {path, volume, false};
    return g_next++;
}
static BOOL fStop(int id) { return g_sounds.erase(id) ? TRUE : FALSE; }
static BOOL fVolume(int id, float v) { return g_sounds.count(id) ? (g_sounds[id].volume = v, TRUE) : FALSE; }
static int fPlaying(int id) { return !g_sounds.count(id) ? -1 : g_sounds[id].over ? 0 : 1; }

static bool g_off = false;
namespace vhx {
const Calls& calls() {
    static const Calls c = [] {
        Calls x;
        x.patternFind = fPatternFind, x.radioStationNow = fNow;
        x.audioPlay = fPlay, x.audioStop = fStop, x.audioVolume = fVolume, x.audioPlaying = fPlaying;
        return x;
    }();
    return c;
}
State state(Feature) { return g_off ? State::OldViceHook : State::Ready; }
}  // namespace vhx
static std::vector<std::string> g_logs;
namespace util {
void log(const char* f, ...) { char b[2048]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); g_logs.push_back(b); }
std::string toUtf8(const std::wstring& w) {
    std::string s(size_t(WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), nullptr, 0, nullptr, nullptr)), 0);
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), s.data(), int(s.size()), nullptr, nullptr);
    return s;
}
}  // namespace util

static std::wstring playing() {  // the one song that plays, by its file name
    if (g_sounds.size() != 1) return g_sounds.empty() ? L"" : L"(several)";
    return std::filesystem::path(g_sounds.begin()->second.path).filename().wstring();
}
static double g_time = 100;
static void frames(int n) { while (n--) songs::tick(g_time += 0.016); }
static void songEnds(double after) {
    g_time += after;
    if (!g_sounds.empty()) g_sounds.begin()->second.over = true;
    frames(1);
}

int main() {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("kero_radio_songs_test_" + std::to_string(GetCurrentProcessId()));
    fs::create_directories(dir / "sub.mp3");
    const auto file = [&](const wchar_t* name, size_t size = 10) { std::ofstream(dir / name, std::ios::binary) << std::string(size, 'x'); };
    file(L"02 b.MP3"), file(L"01 a.wav"), file(L"03 \u00fcn\u00ef.flac"), file(L"readme.txt"), file(L"noext");
    const std::wstring folder = dir.wstring();

    g_off = true;
    check(!songs::can() && !g_finds, "an older ViceHook: no, and nothing is looked for");
    g_off = false;
    check(songs::can() && songs::can() && g_finds == 2, "found, and looked for once");

    {  // the known places of build 1.0.2.1
        const uint8_t manager[] = {0x48, 0x8B, 0x05, 1, 2, 3, 4, 0x8B, 0x80, 0x64, 0x09, 0, 0, 0xC3};
        g_base = static_cast<uint8_t*>(VirtualAlloc(nullptr, 0x5000000, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
        memcpy(g_base + songs::kManagerAt, manager, sizeof manager);
        g_finds = 0;
        check(songs::find(songs::kManager, songs::kManagerAt) == g_base + songs::kManagerAt && !g_finds, "at its known place: no search");
        g_base[songs::kManagerAt + 13] = 0;
        check(songs::find(songs::kManager, songs::kManagerAt) == reinterpret_cast<uint8_t*>(&g_code) && g_finds == 1, "other bytes there: searched");
        VirtualFree(g_base, 0, MEM_RELEASE);
        check(songs::find(songs::kManager, songs::kManagerAt) == reinterpret_cast<uint8_t*>(&g_code) && g_finds == 2, "nothing to read there: searched, no crash");
        g_base = nullptr;
    }
    check(songs::least(L"a.mp3", 90000) == 2 && songs::least(L"a.wav", 1200000) == 2 && songs::least(L"a.wav", 100) == 0.5 && songs::least(L"a.mp3", 1ull << 33) == 10, "how long a file lasts at least");
    check(songs::isSong(L"a.mp3") && songs::isSong(L"A.B.FLAC") && !songs::isSong(L"mp3") && !songs::isSong(L"a.mp3.txt") && !songs::isSong(L""), "what a song is");

    frames(3);
    check(!songs::any() && !g_plays, "no station: nothing");
    songs::add(7, folder);
    radio(false, 7);
    frames(3);
    check(songs::any() && !g_plays, "on ours, but switched off: silent");
    radio(true, 99);
    frames(3);
    check(!g_plays, "on another station: silent");

    radio(true, 7);
    g_radio[0x3D8] = 1;
    frames(2);
    check(playing() == L"01 a.wav" && g_plays == 1, "picked: the first song by name");
    g_radio[0x3D8] = 0;  // where ViceHook 0.31.0 stops it
    frames(600);
    check(playing() == L"01 a.wav" && g_plays == 1, "it plays on when the switching is over");
    songEnds(60);
    check(playing() == L"02 b.MP3" && g_sounds.size() == 1, "then the next one, and the one before is let go");
    songEnds(60);
    check(playing() == L"03 \u00fcn\u00ef.flac", "a name with other letters");
    songEnds(60);
    check(playing() == L"01 a.wav" && g_plays == 4, "after the last one the first; no folder, no text file");

    songs::loudness(0.5f);
    check(g_sounds.begin()->second.volume == 0.5f, "softer while it plays");
    songEnds(60);
    check(g_sounds.begin()->second.volume == 0.5f && playing() == L"02 b.MP3", "and the next one too");

    radio(false, 7);
    frames(1);
    check(g_sounds.empty(), "switched off: it stops at once");
    radio(true, 7);
    frames(1);
    check(playing() == L"01 a.wav", "on again: from the first song");
    radio(true, 99);
    frames(1);
    check(g_sounds.empty(), "another station: it stops");
    radio(true, 7), frames(1);
    g_noRadio = true, frames(1);
    check(g_sounds.empty(), "out of the car: it stops");
    g_noRadio = false, frames(1);
    g_badRadio = true, frames(2);
    check(g_sounds.empty(), "a radio that can't be read: silent, no crash");
    g_badRadio = false;
    g_code.global = nullptr, frames(1);
    check(g_sounds.empty(), "no manager yet: silent");
    g_code.global = &g_managerObject;

    songs::add(8, folder);
    radio(true, 7), frames(1);
    radio(true, 8), frames(1);
    check(playing() == L"01 a.wav" && g_sounds.size() == 1, "from one of ours to the other: one song at a time");
    songs::remove(7);
    check(g_sounds.size() == 1, "taking away the other one changes nothing");
    songs::remove(8);
    check(g_sounds.empty() && !songs::any(), "taking away the one that plays stops it");
    songs::remove(8);
    check(!songs::any(), "twice is fine");

    // Files that aren't songs: each tried once
    file(L"02 b.MP3", 2 * 1024 * 1024);
    songs::add(7, folder);
    radio(true, 7), frames(1);
    songEnds(0.1);
    check(playing() == L"02 b.MP3", "a small file that's over at once is left out");
    songEnds(8);
    check(playing() == L"03 \u00fcn\u00ef.flac", "a big one that's over after 8 s too");
    songEnds(3);
    check(playing() == L"03 \u00fcn\u00ef.flac", "a short sound that did play is played again");
    songEnds(0.1);
    int was = g_plays;
    frames(2000);
    check(g_sounds.empty() && g_plays == was, "none left: nothing is tried again and again");
    songs::add(7, folder);
    frames(1);
    check(playing() == L"01 a.wav", "made anew: all of them again");

    songs::add(7, folder);
    g_refuse = true, was = g_plays;
    frames(2000);
    check(g_sounds.empty() && g_plays == was + 3, "a PC that can't play sounds: each file asked for once");
    g_refuse = false;

    songs::add(9, folder + L"\\nowhere");
    radio(true, 9), frames(5);
    check(g_sounds.empty() && songs::any(), "a folder that's gone: a silent station");

    songs::remove(7), songs::remove(9);
    std::error_code ec;
    fs::remove_all(dir, ec);
    printf("%d checks, %d failed\n", g_checks, g_failed);
    return g_failed ? 1 : 0;
}
