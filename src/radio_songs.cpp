// Kerosene - the songs of addons' radio stations: see radio_songs.h.
#include "kerosene.h"
#include "radio_songs.h"
#include "vhx.h"

#include <algorithm>
#include <random>
#include <vector>

namespace songs {
namespace {
// The game's radio manager (a global) and its function for the player's radio, the car's or the phone's. ViceHook finds them by the same bytes.
constexpr char kManager[] = "48 8B 05 ? ? ? ? 8B 80 64 09 00 00 C3";
constexpr char kPlayersRadio[] = "56 48 83 EC 20 48 89 CE 8B 89 A0 0F 00 00 48 8B 96 A8 0F 00 00 E8";
// Where they are in build 1.0.2.1: looked at first, because a search through the whole game holds it up for about 70 ms.
constexpr uintptr_t kManagerAt = 0x4C08390, kPlayersRadioAt = 0x4FD4560;
constexpr size_t kState = 0x200, kIsOn = 0x3D7;  // in a radio: 1 on, 2 off (1 too in a car whose radio nobody touched yet); and see the header
using PlayersRadio = uint8_t* (*)(uint8_t* manager);

struct Song {
    std::wstring path;
    double least = 0;  // seconds: one that's over sooner didn't play
};
struct Station {
    uint32_t hash;
    std::vector<Song> songs;
};
std::vector<Station> g_stations;
uint8_t** g_manager = nullptr;
PlayersRadio g_players = nullptr;
bool g_looked = false;
uint32_t g_hearing = 0;  // the station whose turn it is
size_t g_at = 0;         // the song that plays, or is next
int g_sound = 0;
double g_since = 0;
float g_loud = 1;
struct Own {
    uint32_t station = 0;
    float level = 1;
    bool shuffle = false;
    std::wstring next;  // it goes on with this song. Empty: from the start
} g_own;  // KERO Radio's

bool radioOn() {
    __try {
        uint8_t* const manager = *g_manager;
        const uint8_t* const radio = manager ? g_players(manager) : nullptr;
        return radio && *reinterpret_cast<const uint32_t*>(radio + kState) == 1 && radio[kIsOn] == 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool isAt(const uint8_t* p, const char* bytes) {  // "48 8B ? C3"
    __try {
        for (; *bytes; ++p) {
            if (*bytes != '?' && *p != uint8_t(strtoul(bytes, nullptr, 16))) return false;
            while (*bytes && *bytes != ' ') ++bytes;
            while (*bytes == ' ') ++bytes;
        }
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
uint8_t* find(const char* bytes, uintptr_t known) {
    uint8_t* const base = static_cast<uint8_t*>(getGameBase());
    if (base && isAt(base + known, bytes)) return base + known;
    int found = 0;
    uint8_t* const at = vhx::calls().patternFind ? static_cast<uint8_t*>(vhx::calls().patternFind(bytes, &found)) : nullptr;
    return found == 1 ? at : nullptr;
}
int32_t dispAt(const uint8_t* p) {
    int32_t v;
    memcpy(&v, p, sizeof v);
    return v;
}
// A song of this size lasts at least this long, at the most bytes a second its kind has. Up to 10 s: ViceHook has said no by then, also to one
// that's too long for it (about 12 minutes).
double least(const wchar_t* file, uint64_t size) {
    const wchar_t* const dot = wcsrchr(file, L'.');
    const bool packed = dot && (!_wcsicmp(dot, L".mp3") || !_wcsicmp(dot, L".aac"));
    return std::clamp(double(size) / (packed ? 45e3 : 600e3), 0.5, 10.0);
}
float loudOf(uint32_t station) { return station == g_own.station ? g_own.level : g_loud; }
template <class F> void eachSong(const std::wstring& folder, F fn) {
    WIN32_FIND_DATAW f;
    const HANDLE h = FindFirstFileW((folder + L"\\*").c_str(), &f);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!(f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && isSong(f.cFileName)) fn(f);
    } while (FindNextFileW(h, &f));
    FindClose(h);
}
std::vector<Song> songsIn(const std::wstring& folder) {
    std::vector<Song> songs;
    eachSong(folder, [&](const WIN32_FIND_DATAW& f) {
        songs.push_back({folder + L"\\" + f.cFileName, least(f.cFileName, uint64_t(f.nFileSizeHigh) << 32 | f.nFileSizeLow)});
    });
    return songs;
}
// In the station's order. PLAYS, if it's one of them, stays the one that plays. False: it isn't.
bool arrange(Station& s, const std::wstring& plays = {}) {
    std::sort(s.songs.begin(), s.songs.end(), [](const Song& x, const Song& y) { return _wcsicmp(x.path.c_str(), y.path.c_str()) < 0; });
    const bool shuffled = s.hash == g_own.station && g_own.shuffle;
    static std::mt19937 s_random{std::random_device{}()};
    if (shuffled) std::shuffle(s.songs.begin(), s.songs.end(), s_random);
    const auto at = std::find_if(s.songs.begin(), s.songs.end(), [&](const Song& x) { return x.path == plays; });
    if (at == s.songs.end()) return false;
    if (shuffled) std::iter_swap(s.songs.begin(), at), g_at = 0;  // all the others come after it
    else g_at = size_t(at - s.songs.begin());
    return true;
}
size_t placeOf(const Station& s, const std::wstring& path) {
    return size_t(std::find_if(s.songs.begin(), s.songs.end(), [&](const Song& x) { return x.path == path; }) - s.songs.begin());
}
// The radio goes off this station. KERO Radio goes on with its next song the next time.
void leave() {
    for (const Station& s : g_stations)
        if (s.hash == g_hearing && s.hash == g_own.station && g_sound) g_own.next = g_at + 1 < s.songs.size() ? s.songs[g_at + 1].path : std::wstring();
}
void stopSong() {
    const int id = g_sound;
    g_sound = 0;
    if (id) vhx::calls().audioStop(id);  // one that's over too: until then it stays in memory
}
}  // namespace

bool can() {
    if (!vhx::ready(vhx::Feature::Radio) || !vhx::ready(vhx::Feature::WorldSounds)) return false;
    if (!g_looked) {
        g_looked = true;
        uint8_t* const manager = find(kManager, kManagerAt);
        uint8_t* const players = manager ? find(kPlayersRadio, kPlayersRadioAt) : nullptr;
        if (manager && players) g_manager = reinterpret_cast<uint8_t**>(manager + 7 + dispAt(manager + 3)), g_players = reinterpret_cast<PlayersRadio>(players);
        else util::log("radio: the game's radio wasn't found, so ViceHook plays the addons' stations");
    }
    return g_players != nullptr;
}

bool isSong(const wchar_t* file) {
    const wchar_t* const dot = wcsrchr(file, L'.');
    if (!dot) return false;
    for (const wchar_t* ext : {L".wav", L".mp3", L".flac", L".wma", L".m4a", L".aac"})
        if (!_wcsicmp(dot, ext)) return true;
    return false;
}

void add(uint32_t station, const std::wstring& folder) {
    remove(station);
    g_stations.push_back({station, songsIn(folder)});
    arrange(g_stations.back());
}
void reread(uint32_t station, const std::wstring& folder) {
    const auto s = std::find_if(g_stations.begin(), g_stations.end(), [&](const Station& x) { return x.hash == station; });
    if (s == g_stations.end()) return;  // ViceHook plays this one
    const bool hears = g_hearing == station && g_sound && g_at < s->songs.size();
    const std::wstring plays = hears ? s->songs[g_at].path : std::wstring();
    s->songs = songsIn(folder);
    if (!arrange(*s, plays) && g_hearing == station) stopSong(), g_at = 0;
}
void own(uint32_t station, float level, bool shuffle) {
    const bool order = g_own.station != station || g_own.shuffle != shuffle;
    g_own = {station, level, shuffle, g_own.station == station ? g_own.next : std::wstring()};
    if (g_sound && g_hearing == station) vhx::calls().audioVolume(g_sound, level);
    if (!order) return;
    for (Station& s : g_stations)
        if (s.hash == station) arrange(s, g_hearing == station && g_sound && g_at < s.songs.size() ? std::wstring(s.songs[g_at].path) : std::wstring());
}
int count(uint32_t station) {
    for (const Station& s : g_stations)
        if (s.hash == station) return int(s.songs.size());
    return 0;
}
uint64_t look(const std::wstring& folder) {
    uint64_t is = 0;
    eachSong(folder, [&](const WIN32_FIND_DATAW& f) {  // the order of the files doesn't count
        uint64_t h = 0xcbf29ce484222325;
        const auto add = [&h](uint64_t v) { h = (h ^ v) * 0x100000001b3; };
        for (const wchar_t* c = f.cFileName; *c; ++c) add(*c);
        add(f.nFileSizeHigh), add(f.nFileSizeLow), add(f.ftLastWriteTime.dwHighDateTime), add(f.ftLastWriteTime.dwLowDateTime);
        is += h | 1;
    });
    return is;
}
void remove(uint32_t station) {
    if (g_hearing == station) stopSong(), g_hearing = 0;
    g_stations.erase(std::remove_if(g_stations.begin(), g_stations.end(), [&](const Station& s) { return s.hash == station; }), g_stations.end());
}
bool any() { return !g_stations.empty(); }
void loudness(float level) {
    g_loud = level;
    if (g_sound) vhx::calls().audioVolume(g_sound, loudOf(g_hearing));
}

void tick(double now) {
    if (g_stations.empty()) return;
    const uint32_t on = radioOn() ? vhx::calls().radioStationNow() : 0;
    const auto s = std::find_if(g_stations.begin(), g_stations.end(), [&](const Station& x) { return x.hash == on; });
    if (s == g_stations.end()) {
        if (g_hearing) util::log("radio: station 0x%08X stops (%s)", g_hearing, on ? "another one is on" : "the radio is off");
        leave(), stopSong(), g_hearing = 0;
        return;
    }
    if (g_hearing != on) {
        leave(), stopSong(), g_hearing = on;
        g_at = on == g_own.station && !g_own.next.empty() ? placeOf(*s, g_own.next) : s->songs.size();
        if (g_at >= s->songs.size()) g_at = 0, arrange(*s);
    }
    if (g_sound) {
        if (vhx::calls().audioPlaying(g_sound) == 1) return;
        stopSong();
        // Over so soon: ViceHook couldn't play it (its log says why). Not tried again until the station is made anew.
        if (g_at < s->songs.size() && now - g_since < s->songs[g_at].least) {
            util::log("radio: %s can't be played: left out", util::toUtf8(s->songs[g_at].path).c_str());
            s->songs.erase(s->songs.begin() + ptrdiff_t(g_at));
            if (s->songs.empty()) util::log("radio: station 0x%08X has no songs left that can be played", on);
        } else {
            ++g_at;
        }
    }
    if (s->songs.empty()) return;
    if (g_at >= s->songs.size()) {
        const std::wstring last = s->songs.back().path;
        g_at = 0, arrange(*s);
        if (on == g_own.station && g_own.shuffle && s->songs.front().path == last) std::swap(s->songs.front(), s->songs.back());  // not twice in a row
    }
    g_since = now;
    g_sound = vhx::calls().audioPlay(s->songs[g_at].path.c_str(), loudOf(on), FALSE);
    if (g_sound) return util::log("radio: %s plays on station 0x%08X", util::toUtf8(s->songs[g_at].path).c_str(), on);
    util::log("radio: %s can't be played: left out", util::toUtf8(s->songs[g_at].path).c_str());  // this PC can't, or there's no such file any more
    s->songs.erase(s->songs.begin() + ptrdiff_t(g_at));
}
}  // namespace songs
