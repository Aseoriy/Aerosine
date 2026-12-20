// Aerosine - Play Time Export.
//
// The save is encrypted on disk, but once it's loaded the game's stats are readable through the STAT_ID natives.
// TIME PLAYED (the stats screen's row) is the stat totalplayingtimems (0xFCF37417) for the owner story000 (0x5B5EEFFE),
// with charjason / charlucia for the two leads; names from gta6-hash-database's stat tables, layout as in
// training_data.cpp's syncStat: {base, qualifier, owner, ~0}. It's milliseconds in an int64.
//
// Every 30 s, once you're in the world, the three are read and written to Aerosine\playtime.json (only when they
// change), so the Sail plugin "GTA VI Builds" can set Sail's play time from it. Read only: nothing in the game changes.
#include "aero_playtime.h"
#include "kerosene.h"
#include <cstdio>
#include <ctime>

namespace aeroplaytime {
namespace {
constexpr unsigned kBase = 0xFCF37417u;     // totalplayingtimems
constexpr unsigned kTotal = 0x5B5EEFFEu;    // story000
constexpr unsigned kJason = 0x25350E5Cu;    // charjason
constexpr unsigned kLucia = 0xB3634B85u;    // charlucia
constexpr uint64_t kIsValid = 0xE368BC003B701E68ull, kGetInt = 0x37FD10C1898043D5ull;
constexpr double kEvery = 30.0;

double g_next = 20.0;  // the first read 20 s after Aerosine starts, after the save has loaded its stats
int64_t g_last[3] = {-1, -1, -1};
bool g_logged = false, g_off = false;

// -1 when the stat isn't there (no save loaded yet, or a build where the natives differ).
int64_t read(unsigned owner) {
    unsigned id[4] = {kBase, 0u, owner, ~0u};
    const Any key = reinterpret_cast<Any>(id);
    // The native writes 32 bits (checked in game: the low halves were 27.9 h total = Jason 17.9 h + Lucia 10.1 h, the
    // high half was what was there before), so the rest is zeroed first and only the low 32 bits are kept.
    alignas(16) int64_t value = 0;
    if (!STATS::STAT_ID_IS_VALID(key) || !STATS::STAT_ID_GET_INT(key, reinterpret_cast<Any>(&value)))
        return -1;
    return int64_t(uint32_t(value));
}

void write(const int64_t v[3]) {
    const std::wstring path = util::dataDir() + L"playtime.json", tmp = path + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return;
    std::fprintf(f, "{\"schema\":1,\"stat\":\"totalplayingtimems\",\"totalMs\":%lld,\"jasonMs\":%lld,\"luciaMs\":%lld,\"written\":%lld}\n",
                 (long long)v[0], (long long)v[1], (long long)v[2], (long long)std::time(nullptr));
    std::fclose(f);
    MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
}  // namespace

void tick(double now) {
    if (g_off || now < g_next) return;
    g_next = now + kEvery;
    if (!game::nativeOk(kIsValid) || !game::nativeOk(kGetInt)) {
        g_off = true;
        util::log("play time: the stat natives aren't in this build; play time export off");
        return;
    }
    if (!game::exists(game::me())) return;
    const int64_t v[3] = {read(kTotal), read(kJason), read(kLucia)};
    if (!g_logged) {
        g_logged = true;
        util::log("play time: TIME PLAYED %lld ms (Jason %lld, Lucia %lld)", (long long)v[0], (long long)v[1], (long long)v[2]);
    }
    if (v[0] <= 0) return;  // not loaded yet, or not this stat: nothing is written
    if (v[0] == g_last[0] && v[1] == g_last[1] && v[2] == g_last[2]) return;
    for (int i = 0; i < 3; ++i) g_last[i] = v[i];
    write(v);
}

}  // namespace aeroplaytime
