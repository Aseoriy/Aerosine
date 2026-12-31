// Kerosene - vehicle pictures (0.13.0, Discord: "Vehicle Spawn Previews"): each vehicle's own picture from the game,
// in a card beside the menu when its row is selected (in a category, a search, Search All or Favorites).
//
// Where they come from: the game's own studio pictures of its vehicles (the Progress menu's Vehicles page), kept in its
// texture store data\ttdb\ui\ttdb_ui.ttpf as GRID_SML_L_VEH_<MODEL>. Kerosene ships no picture and writes none: it
// reads the one picture asked for from that file (one read of ~100 KB), decodes it in memory (ttpf.cpp: zlib or
// BCPack, then BC7) on a thread of its own, and hands the pixels to ViceHook's overlay (pixtex.cpp: from memory where
// ViceHook has createTextureFromPixels, else through a PNG file it loads, 0.13.5). Nothing runs on the game's threads,
// so scrolling stays smooth; a picture shows a few milliseconds after its row is selected and stays cached (the last
// 24). Without the store (another build, a moved file), the card says so and nothing else changes.
//
// The idea is from kipavy's pull request #221 (a picture card beside the Vehicle Spawner, from a folder of your own)
// and afkarxyz's #151 (picture packs); the store's format is from bcpack-rs (Ahmet Dedeler) and the research notes in
// research/vehicles/PICTURES.md.
#include "kerosene.h"
#include "picture_keys.h"
#include "vpreview_store.h"
#include "scooter_focus.h"    // 0.14.2: ScooterBros (Daniel210191's #257)
#if __has_include("ttpf.h")
#include "ttpf.h"
#else  // (while ttpf.cpp is being written: no pictures)
namespace ttpf {
struct Picture { int width = 0, height = 0; std::vector<uint32_t> bgra; };
inline bool open(const std::wstring&, std::string* why) { if (why) *why = "no picture reader in this build"; return false; }
inline bool isOpen() { return false; }
inline uint64_t name64(const std::string&) { return 0; }
inline bool has(uint64_t) { return false; }
inline bool decode(uint64_t, Picture*, int, std::string*) { return false; }
}  // namespace ttpf
#endif

#if defined(_WIN32) && defined(_MSC_VER)
#include <psapi.h>
#pragma comment(lib, "psapi.lib")
#endif
#include <atomic>
#include <cwctype>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <thread>

namespace vpreview {
namespace {

constexpr size_t kSlots = 24;  // pictures kept (512 x 256: 512 KB each)
// 0.14.2 (#151): model is a vehicle's name, or "#" and a texture key (animals, weapons, items, props: afkarxyz's
// picture_keys.h), so pictures that share art (a gun's unique variants) decode once; aspect: the picture's own.
struct Slot { int tex = -1; std::string model; uint64_t used = 0; float aspect = 2.f; };
enum class State { Unknown, Queued, Ready, None, Failed };
struct Entry { State state = State::Unknown; int slot = -1; std::string why; };

std::mutex g_lock;
std::condition_variable g_cv;
std::atomic<bool> g_stop{false}, g_running{false};
bool g_started = false;
constexpr double kIdle = 20.0;  // the thread ends after this long with nothing asked (as pads.cpp's reader does)
std::string g_storeWhy;  // why there are no pictures at all ("" while it works)
bool g_storeOpen = false;
std::wstring g_gameDir;  // cached game root folder (with closing backslash), from findStore()
double g_gameDirChecked = -1e9;
bool g_gameDirLooking = false;  // its thread runs (g_lock)
std::deque<std::string> g_queue;  // models to decode, newest first
std::map<std::string, Entry> g_entries;
Slot g_slots[kSlots];
uint64_t g_useClock = 1;

// The game's picture names that aren't GRID_SML_L_VEH_<MODEL> (research/vehicles/PICTURES.md): spelled with an
// underscore, or only as one of the model's presets.
const std::pair<const char*, const char*> kNames[] = {
    {"cometretro", "GRID_SML_L_VEH_COMET_RETRO"},
    {"italirsx", "GRID_SML_L_VEH_ITALI_RSX"},
    {"wymankitcar", "GRID_SML_L_VEH_WYMAN_KITCAR"},
    {"216cstreamer", "GRID_SML_L_VEH_216C_STREAMER"},
    {"comet7", "GRID_SML_L_VEH_COMET7_EXCON_MOTEL_SALTON_PRESET1"},
    {"gauntlet5", "GRID_SML_L_VEH_GAUNTLET5_EXCON_SHIPPINGCONTAINER_PRESET1"},
    {"tulip2", "GRID_SML_L_VEH_TULIP2_CMP_S4S_IMPORTGARAGE_PRESET01"},
    {"baller8", "GRID_SML_L_VEH_BALLER8_UNIQUE_WASHINGTONBEACH_BLACK_PRESET1"},
    {"coastguard", "GRID_SML_L_VEH_COASTGUARD_POLICE"},
    {"polmav", "GRID_SML_L_VEH_POLMAV_UNIQUE_POLICESPECIAL_PRESET1"},
    {"digger", "GRID_SML_L_VEH_DIGGER_BUCKET"},
    {"taco", "GRID_SML_L_VEH_TACO_TRUCK"},
    {"inflatableflamingo", "GRID_SML_L_VEH_FLAMINGO"},  // 0.14.2: from afkarxyz's #151 (279 of 327 vehicles)
};
std::string textureName(const std::string& model) {
    for (const auto& [m, n] : kNames)
        if (model == m) return n;
    std::string up = "GRID_SML_L_VEH_";
    for (char c : model) up += char(c >= 'a' && c <= 'z' ? c - 32 : c);
    return up;
}

// The store, data\ttdb\ui\ttdb_ui.ttpf under the game's folder. Where that folder is depends on how the game runs, and
// most layers don't run from it: Vodka maps the game into vodka.exe, larp's forks keep their own folder, some unpack
// the game's image elsewhere. 0.13.0 looked at the game's module, the executable, the working directory and Vodka's
// launcher settings, and many players got "set game_folder= in settings.ini". 0.13.1 asks the running game instead:
// whatever layer runs it, the game reads its own files through this process, so the files it has open (its handles)
// and the ones mapped into memory name its folder. That works for every layer with no setting; the old places and
// settings.ini's game_folder= (it still wins when set) are kept. Each folder tried, and up to 4 above it: the largest
// store of those levels and of all the folders of one kind, as a pack's folder has a patch layer of its own with no
// vehicle picture (#308, arnaudaprahamian's #371: vpreview_store.h).
long long fileSize(const std::wstring& p) {  // bytes, below 0 when there is no such file
    WIN32_FILE_ATTRIBUTE_DATA d{};
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d) || (d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) return -1;
    return static_cast<long long>((static_cast<uint64_t>(d.nFileSizeHigh) << 32) | d.nFileSizeLow);
}

// 0.14.2 (#308): whether the store opened has vehicle pictures at all, from three the game's own store holds (decoded
// in game in #371's test). A pack's patch layer has none of them: every card would stay empty with nothing said.
int vehiclePicturesIn() {
    int n = 0;
    for (const char* m : {"buccaneer", "chino", "deviant"}) n += ttpf::has(ttpf::name64(textureName(m))) ? 1 : 0;
    return n;
}
std::wstring jsonString(const std::string& json, const char* key) {  // "key": "C:\\Games\\..." (no full JSON parser needed)
    const size_t k = json.find(std::string("\"") + key + "\"");
    if (k == std::string::npos) return std::wstring();
    size_t q = json.find('"', json.find(':', k) + 1);
    std::string v;
    for (size_t i = q + 1; q != std::string::npos && i < json.size() && json[i] != '"'; ++i) {
        if (json[i] == '\\' && i + 1 < json.size()) ++i;
        v += json[i];
    }
    return util::toWide(v);
}
#if defined(_WIN32) && defined(_MSC_VER)
// A file the game has open or mapped: the folder above its "\data\" (the game's root), else its own folder (climbed by
// storeUnder). Pieces of the system and of Kerosene itself aren't the game's.
void addFileDir(std::wstring path, std::vector<std::wstring>* dirs) {
    if (path.rfind(L"\\\\?\\UNC\\", 0) == 0) path = L"\\\\" + path.substr(8);
    else if (path.rfind(L"\\\\?\\", 0) == 0) path = path.substr(4);
    std::wstring low = path;
    for (wchar_t& c : low) c = towlower(c);
    if (low.find(L"\\windows\\") != std::wstring::npos || low.find(L"\\programdata\\") != std::wstring::npos) return;
    std::wstring dir;
    if (const size_t d = low.rfind(L"\\data\\"); d != std::wstring::npos) dir = path.substr(0, d);
    else if (const size_t s = path.find_last_of(L"\\/"); s != std::wstring::npos) dir = path.substr(0, s);
    if (dir.empty()) return;
    for (const std::wstring& x : *dirs)
        if (_wcsicmp(x.c_str(), dir.c_str()) == 0) return;
    if (dirs->size() < 400) dirs->push_back(dir);
}
// The files this process has open: its handle list (NtQueryInformationProcess, ProcessHandleSnapshotInformation, Windows
// 8 and up), or under Wine, which doesn't have that, the first handle values one by one. Only disk files are asked
// their path (a pipe can block GetFinalPathNameByHandle).
struct HandleEntry { HANDLE value; ULONG_PTR handleCount, pointerCount; ULONG access, typeIndex, attributes, reserved; };
struct HandleSnapshot { ULONG_PTR count, reserved; HandleEntry handles[1]; };
using NtQueryInformationProcessFn = LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);
void openFileDirs(std::vector<std::wstring>* dirs, int* seen) {
    std::vector<HANDLE> hs;
    if (auto q = reinterpret_cast<NtQueryInformationProcessFn>(
            reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess")))) {
        std::vector<unsigned char> buf(1 << 20);
        for (int i = 0; i < 4; ++i) {
            ULONG need = 0;
            const LONG st = q(GetCurrentProcess(), 51, buf.data(), ULONG(buf.size()), &need);
            if (st >= 0) {
                const auto* s = reinterpret_cast<const HandleSnapshot*>(buf.data());
                for (ULONG_PTR k = 0; k < s->count; ++k) hs.push_back(s->handles[k].value);
                break;
            }
            if (st != LONG(0xC0000004)) break;  // not STATUS_INFO_LENGTH_MISMATCH: not supported here
            buf.resize(std::max<size_t>(need + 65536, buf.size() * 2));
        }
    }
    if (hs.empty())
        for (uintptr_t v = 4; v < 0x20000; v += 4) hs.push_back(reinterpret_cast<HANDLE>(v));
    std::vector<wchar_t> path(4096);
    for (HANDLE h : hs) {
        if (GetFileType(h) != FILE_TYPE_DISK) continue;
        const DWORD n = GetFinalPathNameByHandleW(h, path.data(), DWORD(path.size() - 1), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
        if (n == 0 || n >= path.size() - 1) continue;
        ++*seen;
        addFileDir(std::wstring(path.data(), n), dirs);
    }
}
// The files mapped into this process (the game's image and anything the layer maps whole), by their device path.
void mappedFileDirs(std::vector<std::wstring>* dirs, int* seen) {
    std::vector<std::pair<std::wstring, std::wstring>> drives;  // \Device\HarddiskVolume3 -> C:
    wchar_t letters[512] = {};
    if (GetLogicalDriveStringsW(511, letters))
        for (const wchar_t* d = letters; *d; d += wcslen(d) + 1) {
            const std::wstring drive(d, 2);
            wchar_t dev[512] = {};
            if (QueryDosDeviceW(drive.c_str(), dev, 511)) drives.emplace_back(dev, drive);
        }
    wchar_t name[2048];
    const void* lastBase = nullptr;
    MEMORY_BASIC_INFORMATION mbi;
    for (const char* a = nullptr; VirtualQuery(a, &mbi, sizeof mbi) == sizeof mbi; a = static_cast<const char*>(mbi.BaseAddress) + mbi.RegionSize) {
        if ((mbi.Type == MEM_MAPPED || mbi.Type == MEM_IMAGE) && mbi.AllocationBase != lastBase) {
            lastBase = mbi.AllocationBase;
            const DWORD n = GetMappedFileNameW(GetCurrentProcess(), mbi.BaseAddress, name, 2047);
            if (n) {
                std::wstring p(name, n);
                for (const auto& [dev, drive] : drives)
                    if (p.size() > dev.size() && _wcsnicmp(p.c_str(), dev.c_str(), dev.size()) == 0 && p[dev.size()] == L'\\') {
                        p = drive + p.substr(dev.size());
                        break;
                    }
                ++*seen;
                addFileDir(p, dirs);
            }
        }
        if (static_cast<const char*>(mbi.BaseAddress) + mbi.RegionSize < static_cast<const char*>(mbi.BaseAddress)) break;
    }
}
#endif
std::wstring findStore(std::string* tried) {
    if (const char* sim = getenv("KEROSENE_SIM_TTPF")) return util::toWide(sim);
    std::vector<std::wstring> dirs;
    {
        util::Ini ini;
        ini.load(util::dataDir() + L"settings.ini");
        if (const std::string own = ini.get("game_folder", ""); !own.empty()) dirs.push_back(util::toWide(own));
    }
    // 0.14.2 (#308): the largest store any of the folders leads to, not the first one found: the files the game has open
    // are in its own folder and in its packs' folders, in no particular order, and a pack can have a patch layer of the
    // store with no vehicle picture in it. Each store's size is asked once.
    auto tryDirs = [&](const std::vector<std::wstring>& ds, const char* from) {
        std::wstring best = largestStoreOf(ds, fileSize);
        if (!best.empty() && tried) *tried = from;
        return best;
    };
    if (std::wstring p = tryDirs(dirs, "settings.ini game_folder="); !p.empty()) return p;
#if defined(_WIN32) && defined(_MSC_VER)
    // the running game first: the files it has open, then the ones mapped into memory (right under every layer)
    int open = 0, mapped = 0;
    dirs.clear();
    openFileDirs(&dirs, &open);
    if (std::wstring p = tryDirs(dirs, "a file the game has open"); !p.empty()) return p;
    dirs.clear();
    mappedFileDirs(&dirs, &mapped);
    if (std::wstring p = tryDirs(dirs, "a file mapped into the game"); !p.empty()) return p;
    // then where 0.13.0 looked: the game's module, the program, the working directory, Vodka's launcher settings
    dirs.clear();
    wchar_t buf[2048] = {};
    for (HMODULE m : {reinterpret_cast<HMODULE>(getGameBase()), GetModuleHandleW(nullptr)})
        if (m && GetModuleFileNameW(m, buf, 2047)) dirs.push_back(buf);
    if (GetCurrentDirectoryW(2047, buf)) dirs.push_back(buf);
    if (GetEnvironmentVariableW(L"APPDATA", buf, 2047)) {  // Vodka's launcher settings
        const std::wstring cfg = std::wstring(buf) + L"\\app.skuza.vodka\\launcher-config.json";
        if (FILE* f = _wfopen(cfg.c_str(), L"rb")) {
            std::string json(64 * 1024, '\0');
            json.resize(fread(&json[0], 1, json.size(), f));
            fclose(f);
            if (const std::wstring g = jsonString(json, "gameDir"); !g.empty()) dirs.push_back(g);
        }
    }
    if (std::wstring p = tryDirs(dirs, "the game's module, the program or Vodka's settings"); !p.empty()) return p;
    if (tried) *tried = util::fmt("%d files the game has open, %d mapped, the game's module, the program, the working directory, Vodka's settings", open, mapped);
#else
    if (tried) *tried = "settings.ini game_folder=";
#endif
    return std::wstring();
}

}  // namespace
std::wstring gameFolderNow() {
    const std::wstring store = findStore(nullptr), tail = L"\\data\\ttdb\\ui\\ttdb_ui.ttpf";
    return store.size() > tail.size() ? store.substr(0, store.size() - tail.size()) : std::wstring();
}
namespace {

// The thread: opens the store once, then decodes what's asked, newest first. It holds its own reference to
// Kerosene.asi and ends by itself after kIdle seconds with nothing asked, or when Kerosene unloads, so a plugin
// reload never waits on it and the DLL is never unmapped under it (pads.cpp's reader does the same).
std::atomic<double> g_lookedAt{-1e9};  // when the store was last looked for (not found: looked for again after kLookAgain)
constexpr double kLookAgain = 30.0;
// The texture key of a cache entry: "#<hex>" names one directly (0.14.2, #151), else it's a vehicle's model name.
uint64_t textureKey(const std::string& entry) {
    if (!entry.empty() && entry[0] == '#') return strtoull(entry.c_str() + 1, nullptr, 16);
    return ttpf::name64(textureName(entry));
}
void openStoreIfDue() {
    if (!ttpf::isOpen() && util::now() - g_lookedAt > kLookAgain) {
        g_lookedAt = util::now();
        std::string tried;
        const double t0 = util::now();
        const std::wstring path = findStore(&tried);
        std::string why;
        const bool ok = !path.empty() && ttpf::open(path, &why);
        std::lock_guard<std::mutex> lk(g_lock);
        g_storeOpen = ok;
        if (!path.empty()) {
            const std::wstring root = gameDirFromStore(path);
            if (!root.empty()) g_gameDir = root;
        }
        g_storeWhy = path.empty() ? "The game's picture file wasn't found (ViceHook.log says where Aerosine looked)" : ok ? "" : why;
        if (!ok)  // asked again on the next pictures wanted after kLookAgain (the game may not have its files open yet)
            for (auto& [model, e] : g_entries)
                if (e.state == State::None) e = Entry{};
        util::log("vpreview: %s", ok ? util::fmt("the game's vehicle pictures, from %s (found through %s, %.0f ms)", util::toUtf8(path).c_str(),
                                                 tried.c_str(), (util::now() - t0) * 1000.0).c_str()
                                     : util::fmt("%s (looked at: %s; settings.ini game_folder= can name the game's folder)", g_storeWhy.c_str(),
                                                 tried.c_str()).c_str());
        if (ok && vehiclePicturesIn() == 0)  // #308: said, not silent (the store stays open: one per session)
            util::log("vpreview: %s has none of the vehicle pictures looked for (a pack's patch layer?): the cards will stay empty; "
                      "settings.ini game_folder= can name the game's folder", util::toUtf8(path).c_str());
    }
}
void worker() {
    openStoreIfDue();
    for (;;) {
        std::string model;
        {
            std::unique_lock<std::mutex> lk(g_lock);
            if (!g_cv.wait_for(lk, std::chrono::milliseconds(int(kIdle * 1000)), [] { return g_stop.load() || !g_queue.empty(); }) ||
                g_stop) {
                g_running = false;
                return;
            }
            model = g_queue.front();
            g_queue.pop_front();
        }
        // 0.14.2 (from #151): a store not found when the thread started is looked for again while it keeps working
        // (scrolling keeps it alive past kLookAgain), not only when a new thread starts.
        if (!g_storeOpen) openStoreIfDue();
        ttpf::Picture pic;
        std::string why;
        const uint64_t key = textureKey(model);
        const bool have = g_storeOpen && ttpf::has(key);
        const double t0 = util::now();
        const bool ok = have && ttpf::decode(key, &pic, 1, &why) && pic.width > 0 && pic.height > 0;
        std::lock_guard<std::mutex> lk(g_lock);
        Entry& e = g_entries[model];
        if (!have) {
            e.state = State::None;
            continue;
        }
        if (!ok) {
            e.state = State::Failed;
            e.why = why;
            util::log("vpreview: %s (%016llX): %s", model.c_str(), (unsigned long long)key, why.c_str());
            continue;
        }
        // a slot: a free one, else the one used longest ago (its model goes back to unknown)
        size_t best = 0;
        for (size_t i = 0; i < kSlots; ++i) {
            if (g_slots[i].model.empty()) { best = i; break; }
            if (g_slots[i].used < g_slots[best].used) best = i;
        }
        Slot& s = g_slots[best];
        if (!s.model.empty()) g_entries[s.model] = Entry{};
        bool shown = false;
        if (s.tex < 0) {
            s.tex = pixtex::create(pic.bgra.data(), pic.width, pic.height);
            shown = s.tex >= 0;
        } else {
            const int now = pixtex::update(s.tex, pic.bgra.data(), pic.width, pic.height);  // may be another id (pixtex.cpp)
            shown = now >= 0;
            if (shown) s.tex = now;
        }
        if (!shown) {
            e.state = State::Failed;
            e.why = "ViceHook didn't take the picture";
            continue;
        }
        s.model = model;
        s.aspect = float(pic.width) / float(pic.height);
        s.used = g_useClock++;
        e.state = State::Ready;
        e.slot = int(best);
        static int logged = 0;
        if (logged++ < 3) util::log("vpreview: %s decoded in %.1f ms (%dx%d)", model.c_str(), (util::now() - t0) * 1000.0, pic.width, pic.height);
    }
}

#if defined(_WIN32) && defined(_MSC_VER)
DWORD WINAPI threadMain(LPVOID self) {
    worker();
    FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);
    return 0;
}
void ensureThread() {
    if (g_running || g_stop) return;
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&threadMain), &self)) return;
    g_running = true;
    HANDLE t = CreateThread(nullptr, 256 * 1024, threadMain, self, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!t) {
        g_running = false;
        FreeLibrary(self);
        return;
    }
    CloseHandle(t);
}
#else  // the simulator
void ensureThread() {
    if (g_running || g_stop) return;
    g_running = true;
    std::thread(worker).detach();
}
#endif

bool start() {
    // 0.13.5: any ViceHook draws the pictures (pixtex.cpp: from memory where ViceHook can, else through PNG files)
    g_started = true;
    return true;
}

// A vehicle's card: its tags, and its picture (asked for, ready, or why there is none). The menu's rows and, 0.14.2,
// the ScooterBros card (Daniel210191's #257) both use it.
bool fillVehicle(const models::Model* m, ui::Card* c) {
    if (!m) return false;
    // the name is the row's (a version's own name too); tags: its category, then its spawn code
    if (!m->category.empty()) c->tags.push_back(i18n::name("category", m->category, m->category));
    c->tags.push_back(m->name);
    c->aspect = 2.f;
    if (!start()) {
        c->note = i18n::tr(g_storeWhy);
        return true;
    }
    std::lock_guard<std::mutex> lk(g_lock);
    Entry& e = g_entries[m->name];
    // 0.13.1: the store not found yet: looked for again (the game may not have had its files open the first time)
    if (e.state == State::None && !g_storeOpen && util::now() - g_lookedAt.load() > kLookAgain) e = Entry{};
    switch (e.state) {
    case State::Ready:
        c->tex = g_slots[size_t(e.slot)].tex;
        g_slots[size_t(e.slot)].used = g_useClock++;
        return true;
    case State::None:
        c->note = i18n::tr(g_storeWhy.empty() ? "The game has no picture of this one" : g_storeWhy);
        return true;
    case State::Failed:
        c->note = i18n::tr("The picture couldn't be read (the log says why)");
        return true;
    case State::Unknown:
        ensureThread();
        e.state = State::Queued;
        g_queue.push_front(m->name);
        if (g_queue.size() > 8) {  // scrolled past: only the latest few still wanted
            g_entries[g_queue.back()].state = State::Unknown;
            g_queue.pop_back();
        }
        g_cv.notify_one();
        [[fallthrough]];
    case State::Queued:
        ensureThread();  // (it ended while this waited: idle, never in practice)
        c->loading = true;
        return true;
    }
    return true;
}

// The card for a vehicle row (ui::cardFor "vehicle": "<model key>|<setup>").
bool fill(const std::string& id, ui::Card* c) {
    if (!ui::settings.pictures) return false;
    const size_t bar = id.find('|');
    const uint64_t key = strtoull(id.substr(0, bar).c_str(), nullptr, 16);
    return fillVehicle(models::find(models::VEHICLES, key), c);
}

// ---- Animals, weapons, items and props (0.14.2, afkarxyz's #151) -------------------------------------------------
// The same store, thread and cache as the vehicles; the row's id is looked up in picture_keys.h for the picture's key.
// Unlike a vehicle, a row whose picture the game doesn't have (most people, many items) shows no card at all, rather than
// a card saying so: these lists are mostly without pictures. icon: the game's inventory art (transparent, square or wide),
// fitted on the card instead of filling it.
bool fillTexture(uint64_t key, ui::Card* c, bool icon) {
    if (!key || !ui::settings.pictures || !start()) return false;
    const std::string entry = util::fmt("#%016llX", (unsigned long long)key);
    std::lock_guard<std::mutex> lk(g_lock);
    Entry& e = g_entries[entry];
    if (e.state == State::None && !g_storeOpen && util::now() - g_lookedAt.load() > kLookAgain) e = Entry{};
    switch (e.state) {
    case State::Ready:
        c->tex = g_slots[size_t(e.slot)].tex;
        if (icon) c->iconAspect = g_slots[size_t(e.slot)].aspect;
        g_slots[size_t(e.slot)].used = g_useClock++;
        return true;
    case State::None:
    case State::Failed:
        return false;
    case State::Unknown:
        ensureThread();
        e.state = State::Queued;
        g_queue.push_front(entry);
        if (g_queue.size() > 8) {
            g_entries[g_queue.back()].state = State::Unknown;
            g_queue.pop_back();
        }
        g_cv.notify_one();
        [[fallthrough]];
    case State::Queued:
        ensureThread();
        if (!g_storeOpen || !ttpf::has(key)) return false;  // no card at all while it isn't known to be there
        c->loading = true;
        return true;
    }
    return false;
}
// A row's id (fixed-width hex: "%016llX" for models, "%08X" for items) in one of the tables; malformed ids (an old
// favorite) fail closed.
template <size_t N>
bool fillFrom(const picture_keys::Binding (&rows)[N], const std::string& id, size_t digits, ui::Card* c, bool icon) {
    if (id.size() != digits || id.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false;
    return fillTexture(picture_keys::lookup(rows, strtoull(id.c_str(), nullptr, 16)), c, icon);
}

// ---- ScooterBros (0.14.2, Daniel210191's #257) ---------------------------------------------------------------------
// The phone app's highlighted vehicle, read from the game's memory (scooter_focus.h: the app object, found in the
// script heap the game names at image +0xABCE178 / +0xABCE1B0, build 1.0.2.1 only). Reads only, through
// ReadProcessMemory: a page gone or guarded fails the read instead of faulting.
#ifdef _WIN32
bool readStory(uintptr_t p, void* dest, size_t size) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(p), dest, size, &got) && got == size;
}
// The heap, checked to be committed read-write memory from end to end. The check (a VirtualQuery per region) is kept 2 s
// while the heap's base and size stay the same (#257 walked it every frame the phone was looked for).
scooter::Arena storyArena(double now) {
    static scooter::Arena seen{}, result{};
    static double checkedAt = -1e9;
    const uintptr_t image = reinterpret_cast<uintptr_t>(getGameBase());
    scooter::Arena a{};
    if (!image || !readStory(image + 0xabce178, &a.base, sizeof(a.base)) || !readStory(image + 0xabce1b0, &a.size, sizeof(a.size)) ||
        !a.valid())
        return {};
    if (a.base == seen.base && a.size == seen.size && now - checkedAt < 2.0) return result;
    seen = a;
    checkedAt = now;
    result = {};
    for (uintptr_t p = a.base; p < a.base + a.size;) {
        MEMORY_BASIC_INFORMATION r{};
        if (!VirtualQuery(reinterpret_cast<const void*>(p), &r, sizeof(r)) || r.State != MEM_COMMIT ||
            (r.Type != MEM_PRIVATE && r.Type != MEM_MAPPED) || (r.Protect != PAGE_READWRITE && r.Protect != PAGE_WRITECOPY))
            return {};
        const uintptr_t next = uintptr_t(r.BaseAddress) + r.RegionSize;
        if (next <= p) return {};
        p = next;
    }
    result = a;
    return a;
}
#endif
}  // namespace

// The ScooterBros card for this model (the game's picture), drawn this frame. A new card every frame: scrolling never
// shows the last vehicle's picture while the next one decodes.
void drawPhoneVehicle(uint64_t key) {
    if (!key || ui::hidden() || ui::isOpen() || !ui::settings.scooterPreview) return;
    const auto* model = models::find(models::VEHICLES, key);
    ui::Card card;
    if (!fillVehicle(model, &card)) return;
    card.title = models::vehicleName(*model);
    ui::drawPhoneCard(card);
}

// UI fiber, every frame: the vehicle highlighted in ScooterBros (its list, or the request screen), and its card. Off
// while the menu is open, during a character switch or a fade, and on other game builds.
void drawPhone(double now) {
#ifdef _WIN32
    static scooter::Focus focus;
    static double wake = 0;
    static uint64_t previous = 0;
    if (now < wake) return;
    if (!ui::settings.scooterPreview || ui::hidden() || ui::isOpen() || getGameVersion() != KEROSENE_GAME_BUILD ||
        !game::me().valid() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || CAM::IS_SCREEN_FADED_OUT()) {
        focus.reset();
        previous = 0;
        wake = now + .10;
        return;
    }
    // The phone task only wakes the search up: in a vehicle it needn't be running. Without it the heap is looked through
    // a little at a time (scooter_focus.h), and once the app is found only its object is read.
    const bool up = !focus.bound() && PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(game::me(), FALSE);
    const uint64_t key = focus.poll(storyArena(now), readStory, now, up);
    wake = now + ((up || focus.bound()) ? 0 : .055);
    if (key != previous) {
        const auto* m = key ? models::find(models::VEHICLES, key) : nullptr;
        util::log("ScooterBros: %s", m ? m->name.c_str() : (key ? "unknown model" : "hidden"));
        previous = key;
    }
    drawPhoneVehicle(key);
#else
    (void)now;
#endif
}

bool* enabled() { return &ui::settings.pictures; }  // Settings > Appearance > Picture Previews (saved there)
void init() {
    ui::cardFor("vehicle", fill);
    // 0.14.2 (#151): Model Changer's and the Ped Spawner's animals, Give Weapons, the unique variants (their gun's icon,
    // as the game has none of its own for them), the Item Spawner, the Spooner's props
    ui::cardFor("ped", [](const std::string& id, ui::Card* c) { return fillFrom(picture_keys::animals, id, 16, c, false); });
    ui::cardFor("weapon", [](const std::string& id, ui::Card* c) { return fillFrom(picture_keys::weapons, id, 8, c, true); });
    ui::cardFor("weapon_variant", [](const std::string& id, ui::Card* c) {
        if (id.size() != 8 || id.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false;
        const uint32_t base = weapons::variantPictureBase(uint32_t(strtoul(id.c_str(), nullptr, 16)));
        if (!fillTexture(picture_keys::lookup(picture_keys::weapons, base), c, true)) return false;
        c->tags.push_back(i18n::tr("Base icon"));
        return true;
    });
    ui::cardFor("item", [](const std::string& id, ui::Card* c) { return fillFrom(picture_keys::items, id, 8, c, true); });
    ui::cardFor("spooner", [](const std::string& id, ui::Card* c) {
        if (fillFrom(picture_keys::props, id, 16, c, true)) return true;
        if (fillFrom(picture_keys::animals, id, 16, c, false)) return true;
        return fill(id, c);  // a vehicle in the Spooner's list
    });
}
// DllMain detach: the thread is told to end (it holds its own reference to the DLL, so it's never waited on here).
void shutdown() {
    {
        std::lock_guard<std::mutex> lk(g_lock);
        g_stop = true;
    }
    g_cv.notify_all();
}
// 0.15.0 (#381): the game's folder, for addons (get_game_dir) and the diagnostic report. Looking for it goes through every
// file the game has open, which can take long or block (openFileDirs), so it never runs on the caller's thread, the
// game's own: "" until the thread has found it, and again for kLookAgain after a search that found nothing.
void lookForGameDir() {
    const std::wstring root = gameDirFromStore(findStore(nullptr));
    std::lock_guard<std::mutex> lk(g_lock);
    if (!root.empty()) g_gameDir = root;
    g_gameDirLooking = false;
}
#if defined(_WIN32) && defined(_MSC_VER)
DWORD WINAPI gameDirThread(LPVOID self) {  // holds its own reference to Kerosene.asi, as threadMain does
    lookForGameDir();
    FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);
    return 0;
}
bool startGameDirThread() {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&gameDirThread), &self)) return false;
    HANDLE t = CreateThread(nullptr, 256 * 1024, gameDirThread, self, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!t) {
        FreeLibrary(self);
        return false;
    }
    CloseHandle(t);
    return true;
}
#else  // the simulator
bool startGameDirThread() {
    std::thread(lookForGameDir).detach();
    return true;
}
#endif
std::wstring gameFolder() {
    std::lock_guard<std::mutex> lk(g_lock);
    if (!g_gameDir.empty() || g_gameDirLooking || g_stop || util::now() - g_gameDirChecked < kLookAgain) return g_gameDir;
    g_gameDirChecked = util::now();
    g_gameDirLooking = startGameDirThread();  // it waits for g_lock before it writes
    return {};
}
bool lookForPictures() {
    std::lock_guard<std::mutex> lk(g_lock);
    if (!g_storeOpen && util::now() - g_lookedAt.load() > kLookAgain) ensureThread();
    return g_storeOpen;
}
bool gameFolderLooking() {
    std::lock_guard<std::mutex> lk(g_lock);
    return g_gameDirLooking;
}
}  // namespace vpreview
