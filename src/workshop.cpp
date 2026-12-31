// Kerosene - the Workshop (0.13.5): themes and addons from kerosene.gg, browsed, installed, updated and removed from the
// menu (Main Menu > Workshop). docs/WORKSHOP.md has the design.
//
// What kerosene.gg serves (made by the website from its Workshop listings: src/lib/workshop/game.ts there; only releases
// the team checked whose every file scanned clean), under https://kerosene.gg/workshop/v1/:
//   index.json        the catalog: every item, its version, and each of its files by SHA-256 and size
//   index.json.sig    an Ed25519 signature over index.json's exact bytes, 128 hex digits, by a key built into Kerosene
//   files/<sha256>    each file, named by its hash (never changes, so it can be cached forever)
//   thumbs/<sha256>.png  each item's picture
//
// Kerosene trusts the signature, not the server: a catalog whose signature doesn't check out, or that is older than one
// already seen (its `sequence`), is refused; a file whose SHA-256 or size isn't the catalog's is never put in place.
//
// Where things go (all under the mods folder):
//   Kerosene\workshop\installed.json         what the Workshop installed, file by file (it never touches other files)
//   Kerosene\workshop\cache\                 the last good catalog, its signature and ETag; thumbs\ (pictures)
//   Kerosene\workshop\staging\<id>\          downloads in progress
//   Kerosene\workshop\themes\<id>\           installed themes;  Kerosene\workshop\preview\<id>\  a theme being tried on
//   an addon's own files                       where its release zip puts them: its .asi beside Kerosene.asi, its data in
//                                            Kerosene\addons\<its folder>\ or a folder of its own (checkItem's rules)
//
// An install: every file is downloaded into staging and checked; then each file it replaces is renamed aside
// (<name>.kwold: Windows allows renaming a loaded DLL), the new one moved in, and installed.json written. Anything going
// wrong before installed.json is written puts the old files back. Leftover .kwold / .kwdel files go at the next start.
// A settings file of an addon (.ini, .json, .cfg, .toml, .txt, .xml) that the player changed is kept on an update and
// on Remove (Remove With Its Settings takes it, and the addon's own folders, too).
// Kerosene never loads an addon itself: ViceHook loads it on its next plugin reload, as it would a file copied by hand.
//
// Threads: the network and the disk work run on one background thread (Windows: CreateThread holding a reference on
// Kerosene's module, as the update check does; it ends after 5 s idle, or when a plugin reload starts a new copy). It touches no game state and no menu state: each
// task's result goes back to the UI fiber, which applies it. The simulator runs the tasks in tick(), in order.
#include "kerosene.h"
#include "search_text.h"
#include "version.h"
#include "workshop_keys.inc"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <cstring>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <set>

#ifndef MOVEFILE_WRITE_THROUGH
#define MOVEFILE_WRITE_THROUGH 8
#endif

namespace workshop {
namespace {
namespace fs = std::filesystem;

constexpr const char* kDefaultUrl = "https://kerosene.gg/workshop/v1/";
constexpr uint64_t kIndexMax = 4u << 20;      // the catalog
constexpr uint64_t kThumbMax = 256u << 10;    // a picture
constexpr uint64_t kThemeMax = 8u << 20;      // a theme, all its files
constexpr uint64_t kAddonMax = 64u << 20;     // an addon, all its files
constexpr int kMaxFiles = 64;                 // files in one item
constexpr double kStartDelay = 10.0;          // seconds after start before the first check (after the update check)
constexpr double kStale = 300.0;              // opening the Workshop re-checks a catalog older than this

// ---- settings (settings.ini) -----------------------------------------------------------------------------------------
struct Config {
    bool consent = false;     // the player turned the Workshop on (nothing touches the network before that)
    bool enabled = true;      // Settings > Advanced > Workshop > Workshop
    bool checkStart = true;   // look for updates a few seconds after the game starts
    bool autoThemes = true;   // install theme updates by themselves
    bool autoAddons = false;  // addon updates wait for Update All (they change code)
    bool showAddons = true;   // list addons (off: themes only)
    int thumbMb = 50;         // the picture cache
    uint64_t sequence = 0;    // the newest catalog seen: an older one is refused
    std::string url = kDefaultUrl;
} g_cfg;

// ---- the catalog -------------------------------------------------------------------------------------------------------
struct File {
    std::string path, sha;  // catalog: the package path ("theme.ini", "addon.asi", "data/vehicles.txt"); installed: the mods-relative path
    uint64_t size = 0;
};
struct Item {
    std::string id, type, name, author, summary, description, version, minKerosene, changelog, thumb, page, homepage, source,
        created, updated, scanned;
    int api = 0;              // addons: the addon API minor version it needs (1.x)
    bool reviewed = false, featured = false;
    uint64_t size = 0, downloads = 0;
    std::vector<std::string> tags;
    std::vector<std::string> targets;  // the Kerosene downloads it's made for ("victory-darner", "larp"); none: any
    std::vector<File> files;
    std::string addonId;               // (addon API 1.3) the addon's own id, when it isn't the item's (its manifest)
    std::vector<std::string> reqs;     // (addon API 1.3) its KEROSENE_ADDON_REQUIRES lines
    bool addon() const { return type == "addon"; }
    const std::string& addonIdOrId() const { return addonId.empty() ? id : addonId; }
};
struct Revoked { std::string id, version, reason; };
struct Catalog {
    bool loaded = false;
    uint64_t sequence = 0;
    double generated = 0;     // unix seconds
    std::vector<Item> items;
    std::vector<Revoked> revoked;
};
Catalog g_cat;
std::string g_catState;       // the status row: why it couldn't check, "offline"...
double g_checkedAt = -1;      // util::now() of the last answer from the server (a 200 or a 304)
bool g_cacheLoaded = false, g_cacheLoading = false;

// ---- what's installed (installed.json) --------------------------------------------------------------------------------
struct Record {
    std::string id, type, version, name, source = "workshop", when;
    std::vector<File> files;  // mods-relative paths, backslashes
    bool autoUpdate = true;
};
std::map<std::string, Record> g_installed;
std::map<std::string, bool> g_autoFlags;  // the Auto-Update rows' values (stable addresses: map nodes don't move)
bool g_installedLoaded = false;
std::set<std::string> g_reloadPending;    // addons installed or updated this session: a plugin reload starts them
std::set<std::string> g_revokedSaid;      // revocations told once a session

// ---- the menu --------------------------------------------------------------------------------------------------------
int g_main = -1, g_browse = -1, g_item = -1, g_installedM = -1, g_updatesM = -1, g_settingsM = -1;
std::string g_itemId;
std::string g_browseType = "theme";  // "theme", "addon", "" (search results: both)
std::string g_query;
int g_sort = 0, g_tag = 0;
std::vector<std::string> g_tagOpts{"All"};
double g_armed = 0;            // a second press within 4 s confirms (Remove, the first addon install)
std::string g_armedWhat;
bool g_addonWarned = false;    // the native-code warning was shown this session

// ---- jobs: one install, update or removal at a time --------------------------------------------------------------------
enum class Op { Refresh, Install, Preview, Remove, Adopt };
struct Job {
    Op op = Op::Refresh;
    std::string id;
    bool quiet = false;        // an automatic update: one summary at the end instead of a notification each
    bool removeData = false;   // Remove: the addon's settings folder too
    bool startup = false;      // Refresh: the start's own check (auto-updates follow)
};
std::deque<Job> g_jobs;
bool g_busy = false;
Job g_current;
std::string g_phase;           // "Downloading", "Installing"...
std::atomic<uint64_t> g_doneBytes{0}, g_totalBytes{0}, g_fileBytes{0};
int g_quietUpdated = 0, g_quietFailed = 0;
bool g_startupChecked = false;
double g_startAt = -1;

// ---- the preview of a theme --------------------------------------------------------------------------------------------
struct Preview {
    bool on = false;
    std::string id, file;      // the item, and the theme file being worn ("wsp:<id>/x.ini")
    int prevAccent = 0;
    std::string prevFile;      // the theme worn before ("" for a built-in one)
} g_preview;

// ---- pictures ---------------------------------------------------------------------------------------------------------
enum class Pic : uint8_t { Unknown, Fetching, Ready, Failed };
std::map<std::string, Pic> g_pics;     // by thumbnail hash
std::map<std::string, int> g_picTex;   // the texture made for it (once: ViceHook keeps textures)

// =======================================================================================================================
//  small helpers
// =======================================================================================================================
std::wstring W(const std::string& s) { return util::toWide(s); }
std::wstring wsDir() { return util::dataDir() + L"workshop\\"; }
std::wstring modsDir() { return util::moduleDir(); }
std::wstring backslashed(std::string s) {
    std::replace(s.begin(), s.end(), '/', '\\');
    return W(s);
}
fs::path P(const std::wstring& w) {
#ifdef _WIN32
    return fs::path(w);
#else
    return fs::path(simPath(w.c_str()));
#endif
}
bool exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
void mkdirs(const std::wstring& dir) {
    std::error_code ec;
    fs::create_directories(P(dir), ec);
}
void rmtree(const std::wstring& dir) {
    std::error_code ec;
    fs::remove_all(P(dir), ec);
}
std::string backslashedUtf8(std::string s) {
    std::replace(s.begin(), s.end(), '/', '\\');
    return s;
}
// Takes away the empty folders in dir (deepest first) and dir itself if that leaves it empty: never a file.
void removeEmptyDirs(const std::wstring& dir) {
    std::error_code ec;
    const fs::path root = P(dir);
    if (!fs::is_directory(root, ec)) return;
    std::vector<fs::path> dirs;
    for (fs::recursive_directory_iterator i(root, ec), end; !ec && i != end; i.increment(ec))
        if (i->is_directory(ec)) dirs.push_back(i->path());
    for (auto it = dirs.rbegin(); it != dirs.rend(); ++it)
        if (fs::is_empty(*it, ec)) fs::remove(*it, ec);
    if (fs::is_empty(root, ec)) fs::remove(root, ec);
}
std::wstring parentOf(const std::wstring& p) {
    const size_t s = p.find_last_of(L"\\/");
    return s == std::wstring::npos ? std::wstring() : p.substr(0, s + 1);
}
bool readFile(const std::wstring& path, std::string* out, uint64_t max) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    out->clear();
    std::vector<char> buf(65536);  // the heap: this runs on the game's script fiber too
    for (size_t got; (got = fread(buf.data(), 1, buf.size(), f)) > 0;) {
        out->append(buf.data(), got);
        if (out->size() > max) {
            fclose(f);
            return false;
        }
    }
    fclose(f);
    return true;
}
// A file written whole or not at all: a temporary file, then a rename over the old one.
bool writeAtomic(const std::wstring& path, const std::string& data) {
    mkdirs(parentOf(path));
    const std::wstring tmp = path + L".tmp";
    FILE* f = _wfopen(tmp.c_str(), L"wb");
    if (!f) return false;
    const bool ok = fwrite(data.data(), 1, data.size(), f) == data.size() && fflush(f) == 0;
    fclose(f);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return false;
    }
    return true;
}
std::string sizeText(uint64_t b) {
    if (b < 1024) return util::fmt("%llu B", (unsigned long long)b);
    if (b < 1024 * 1024) return util::fmt("%.0f KB", double(b) / 1024.0);
    return util::fmt("%.1f MB", double(b) / (1024.0 * 1024.0));
}
std::string nowDate() {
    const time_t t = time(nullptr);
    struct tm tmv{};
#ifdef _WIN32
    gmtime_s(&tmv, &t);
#else
    gmtime_r(&t, &tmv);
#endif
    char b[32];
    strftime(b, sizeof b, "%Y-%m-%d", &tmv);
    return b;
}
std::string ago(double seconds) {
    if (seconds < 90) return i18n::tr("just now");
    if (seconds < 5400) return util::fmt(i18n::tr("%d min ago").c_str(), int(seconds / 60 + 0.5));
    if (seconds < 172800) return util::fmt(i18n::tr("%d h ago").c_str(), int(seconds / 3600 + 0.5));
    return util::fmt(i18n::tr("%d days ago").c_str(), int(seconds / 86400 + 0.5));
}
bool armed(const std::string& what) {  // a second press within 4 s
    const double now = util::now();
    if (g_armedWhat == what && now < g_armed) {
        g_armed = 0;
        return true;
    }
    g_armedWhat = what;
    g_armed = now + 4.0;
    return false;
}

// ---- ids, versions and paths ------------------------------------------------------------------------------------------
bool validId(const std::string& id) {
    if (id.empty() || id.size() > 64 || id[0] == '.' || id[0] == '-') return false;
    for (char c : id)
        if (!isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '_' && c != '-') return false;
    const std::string l = util::lower(id);
    return l != "kerosene" && l != "vicehook";  // Kerosene's own files
}
bool reservedName(std::string seg) {
    seg = util::lower(seg);
    const size_t dot = seg.find('.');
    if (dot != std::string::npos) seg = seg.substr(0, dot);
    static const char* const kNames[] = {"con", "prn", "aux", "nul"};
    for (const char* n : kNames)
        if (seg == n) return true;
    return seg.size() == 4 && (seg.compare(0, 3, "com") == 0 || seg.compare(0, 3, "lpt") == 0) && seg[3] >= '0' && seg[3] <= '9';
}
std::string extOf(const std::string& p) {
    const size_t s = p.find_last_of("./");
    return s == std::string::npos || p[s] != '.' ? std::string() : util::lower(p.substr(s));
}
// A package path: relative, forward slashes, plain names only, at most 4 levels, 160 characters.
bool validPath(const std::string& p) {
    if (p.empty() || p.size() > 160 || p.back() == '/') return false;
    const std::vector<std::string> segs = util::split(p, '/');
    if (segs.size() > 6) return false;
    for (const std::string& s : segs) {
        if (s.empty() || s.size() > 64 || s == "." || s == ".." || s.back() == '.' || s.back() == ' ' || s.front() == ' ') return false;
        for (char c : s)
            if (!isalnum(static_cast<unsigned char>(c)) && c != '.' && c != '_' && c != '-' && c != ' ' && c != '(' && c != ')') return false;
        if (reservedName(s)) return false;
    }
    return true;
}
bool validSha(const std::string& s) {
    uint8_t b[32];
    return s.size() == 64 && wcrypto::unhex(s, b, 32) && util::lower(s) == s;
}
// Where a package file goes, relative to the mods folder; "" when it may not go anywhere.
std::string targetOf(const Item& it, const std::string& path, bool preview = false) {
    if (it.type == "theme") return (preview ? "Aerosine\\workshop\\preview\\" : "Aerosine\\workshop\\themes\\") + it.id + "\\" + util::toUtf8(backslashed(path));
    return util::toUtf8(backslashed(path));  // an addon's paths are the mods folder's (checkItem keeps them to safe places)
}
bool newer(const std::string& a, const std::string& b) { return updates::newer(a, b); }
// The Kerosene download this game runs: "victory-darner" or "larp" (the website's two zips and its listings' targets).
const char* myTarget() { return ui::layer() == ui::Layer::Larp || ui::layer() == ui::Layer::Vodka || ui::layer() == ui::Layer::Shadder ? "larp" : "victory-darner"; }
// No targets: made for either. Only a warning: the author may just not have said.
bool madeForThis(const Item& it) {
    return it.targets.empty() || std::find(it.targets.begin(), it.targets.end(), myTarget()) != it.targets.end();
}
bool compatible(const Item& it, std::string* why = nullptr) {
    if (!it.minKerosene.empty() && newer(it.minKerosene, KEROSENE_VERSION_STRING)) {
        if (why) *why = util::fmt(i18n::tr("Needs Aerosine %s or newer").c_str(), it.minKerosene.c_str());
        return false;
    }
    if (it.addon() && it.api > int(KEROSENE_ADDON_ABI_MINOR)) {
        if (why) *why = util::fmt(i18n::tr("Needs addon API 1.%d (a newer Aerosine)").c_str(), it.api);
        return false;
    }
    return true;
}

// Where an addon's file may go, as the mods folder has it: its .asi (and a DLL it loads) beside Kerosene.asi, data in a
// folder of its own or in Kerosene\\addons\\<its folder>\\. Never Kerosene's or ViceHook's own files, never a program or
// script, never a DLL with a name Windows or the game might pick up by mistake.
bool addonPathOk(const std::string& path, std::string* why) {
    const std::string l = util::lower(path), ext = extOf(l);
    const bool top = l.find('/') == std::string::npos;
    static const char* const kExt[] = {".asi", ".dll", ".ini", ".txt", ".json", ".png", ".bin", ".cfg", ".toml", ".lua", ".dat", ".xml", ".csv", ".lsix", ".bc1"};
    bool known = false;
    for (const char* e : kExt) known = known || ext == e;
    if (!known) return *why = "a kind of file an addon may not install: " + path, false;
    if ((ext == ".asi" || ext == ".dll") && !top) return *why = "an .asi or .dll goes beside Aerosine.asi, not in a folder: " + path, false;
    if (l == "kerosene.asi" || l == "vicehook.dll" || l == "vicehook.ini" || l.compare(0, 16, "kerosene-backup/") == 0)
        return *why = "Aerosine's own file: " + path, false;
    if (l.compare(0, 9, "kerosene/") == 0 && (l.compare(0, 16, "kerosene/addons/") != 0 || std::count(l.begin(), l.end(), '/') < 3))
        return *why = "an addon's files in Aerosine's folder go in Aerosine/addons/<its folder>/: " + path, false;
    if (ext == ".dll") {
        static const char* const kSystem[] = {"version", "winmm", "winhttp", "wininet", "dinput8", "dinput", "dsound", "dxgi", "d3d9", "d3d10",
                                              "d3d11", "d3d12", "d3dcompiler_47", "opengl32", "xinput1_3", "xinput1_4", "xinput9_1_0",
                                              "kernel32", "user32", "gdi32", "advapi32", "ws2_32", "bcrypt", "crypt32", "ntdll", "shell32",
                                              "ole32", "comctl32", "dbghelp", "msvcp140", "vcruntime140", "vcruntime140_1", "ucrtbase",
                                              "amd_ags_x64", "nvapi64", "sl.interposer", "nvngx_dlss", "libxess", "ffx_fsr2_api_x64"};
        const std::string stem = l.substr(0, l.size() - 4);
        for (const char* n : kSystem)
            if (stem == n) return *why = "a DLL named like one of Windows' or the game's: " + path, false;
    }
    return true;
}

// What a theme may hold (0.13.5): its .ini files (64 KB), pictures (.png, .jpg, .gif), fonts (.ttf, .otf, 4 MB) and
// sounds (.wav, .mp3, 1 MB). The website decodes each before a theme is listed (docs/WORKSHOP.md); this is the game's
// own line, so a catalog can't hand it anything else.
bool themeFileOk(const std::string& ext, uint64_t size, std::string* why) {
    static const struct { const char* ext; uint64_t max; } kKinds[] = {
        {".ini", 64u << 10}, {".png", 8u << 20}, {".jpg", 8u << 20}, {".jpeg", 8u << 20}, {".gif", 8u << 20},
        {".ttf", 4u << 20}, {".otf", 4u << 20}, {".wav", 1u << 20}, {".mp3", 1u << 20}};
    for (const auto& k : kKinds)
        if (ext == k.ext) return size <= k.max ? true : (*why = "too big for a theme's " + ext + " file", false);
    *why = "a kind of file a theme may not hold (.ini, .png, .jpg, .gif, .ttf, .otf, .wav, .mp3)";
    return false;
}

// The catalog's checks on one item; false (and why) skips it. Kerosene never takes the server's word for a path.
bool checkItem(const Item& it, std::string* why) {
    if (!validId(it.id)) return *why = "bad id", false;
    if (it.type != "theme" && it.type != "addon") return *why = "unknown type " + it.type, false;
    if (!updates::valid(it.version)) return *why = "bad version " + it.version, false;
    if (it.name.empty()) return *why = "no name", false;
    if (it.files.empty() || int(it.files.size()) > kMaxFiles) return *why = "no files, or too many", false;
    if (!it.thumb.empty() && !validSha(it.thumb)) return *why = "bad picture hash", false;
    uint64_t total = 0;
    int asi = 0, ini = 0;
    std::set<std::string> seen;
    for (const File& f : it.files) {
        if (!validPath(f.path)) return *why = "bad path " + f.path, false;
        if (!seen.insert(util::lower(f.path)).second) return *why = "the same path twice: " + f.path, false;
        if (!validSha(f.sha)) return *why = "bad hash for " + f.path, false;
        total += f.size;
        const std::string ext = extOf(f.path);
        if (it.type == "theme") {
            // 0.13.5: its pictures (PNG, JPG, GIF), font files and sounds too, each within the size the website checks
            if (!themeFileOk(ext, f.size, why)) return *why += ": " + f.path, false;
            if (ext == ".ini" && f.path.find('/') == std::string::npos) ++ini;
        } else {
            if (!addonPathOk(f.path, why)) return false;
            if (ext == ".asi") ++asi;
        }
    }
    if (it.type == "theme" && ini == 0) return *why = "a theme without an .ini at its top", false;
    if (it.type == "addon" && asi < 1) return *why = "an addon without an .asi", false;
    if (total > (it.type == "theme" ? kThemeMax : kAddonMax)) return *why = "too big", false;
    return true;
}

// ---- the server's address ----------------------------------------------------------------------------------------------
// https://kerosene.gg/... or a subdomain of it only (the simulator: any host, its web is a folder).
bool splitUrl(const std::string& url, std::wstring* host, std::string* path) {
    if (url.compare(0, 8, "https://") != 0) return false;
    const size_t slash = url.find('/', 8);
    if (slash == std::string::npos) return false;
    const std::string h = util::lower(url.substr(8, slash - 8));
    if (h.empty() || h.find_first_of(":@?#") != std::string::npos) return false;
#ifdef _WIN32
    if (h != "kerosene.gg" && (h.size() < 13 || h.compare(h.size() - 12, 12, ".kerosene.gg") != 0)) return false;
#endif
    *host = W(h);
    *path = url.substr(slash);
    if (path->back() != '/') *path += '/';
    return true;
}
bool request(const std::string& rel, net::Request* r) {
    std::string base;
    if (!splitUrl(g_cfg.url, &r->host, &base) && !splitUrl(kDefaultUrl, &r->host, &base)) return false;
    r->path = W(base + rel);
    return true;
}

// ---- the keys this build trusts (workshop_keys.inc; the simulator: KEROSENE_SIM_WORKSHOP_KEY) --------------------------
std::vector<std::array<uint8_t, 32>> trustedKeys() {
    std::vector<std::array<uint8_t, 32>> out;
    std::array<uint8_t, 32> k;
    for (const char* const* p = kWorkshopKeys; *p; ++p)
        if (wcrypto::unhex(*p, k.data(), 32)) out.push_back(k);
#ifndef _WIN32
    if (const char* e = getenv("KEROSENE_SIM_WORKSHOP_KEY"))
        if (wcrypto::unhex(e, k.data(), 32)) out.push_back(k);
#endif
    return out;
}
bool signedBy(const std::string& index, const std::string& sigText) {
    std::string s = util::trim(sigText);
    uint8_t sig[64];
    if (!wcrypto::unhex(s, sig, 64)) return false;
    for (const auto& k : trustedKeys())
        if (wcrypto::ed25519Verify(sig, reinterpret_cast<const uint8_t*>(index.data()), index.size(), k.data())) return true;
    return false;
}

// index.json's text to a Catalog: the signature is checked by the caller. log: the items skipped and why.
bool parseCatalog(const std::string& text, Catalog* out, std::string* err, std::vector<std::string>* log) {
    json::Value v;
    if (!json::parse(text, &v, err)) return false;
    if (v.type != json::Value::Object || v.n("kerosene_workshop") != 1) return *err = "not an Aerosine Workshop catalog", false;
    Catalog c;
    c.loaded = true;
    c.sequence = uint64_t(std::max(0.0, v.n("sequence")));
    c.generated = v.n("generated");
    std::set<std::string> ids;
    for (const json::Value& j : v.list("items")) {
        Item it;
        it.id = j.s("id");
        it.type = j.s("type");
        it.name = j.s("name");
        it.author = j.s("author");
        it.summary = j.s("summary");
        it.description = j.s("description");
        it.version = j.s("version");
        it.minKerosene = j.s("min_kerosene");
        it.changelog = j.s("changelog");
        it.thumb = j.s("thumb");
        it.page = j.s("page");
        it.homepage = j.s("homepage");
        it.source = j.s("source");
        it.created = j.s("created");
        it.updated = j.s("updated");
        it.scanned = j.s("scanned");
        it.api = int(j.n("api"));
        for (const json::Value& t : j.list("targets"))
            if (t.type == json::Value::String && (t.str == "victory-darner" || t.str == "larp")) it.targets.push_back(t.str);
        it.reviewed = j.flag("reviewed");
        it.featured = j.flag("featured");
        it.downloads = uint64_t(std::max(0.0, j.n("downloads")));
        for (const json::Value& t : j.list("tags"))
            if (t.type == json::Value::String && !t.str.empty() && it.tags.size() < 8) it.tags.push_back(util::utf8Prefix(t.str, 24));
        it.addonId = util::utf8Prefix(j.s("addon_id"), 64);  // (addon API 1.3)
        for (const json::Value& r : j.list("requires"))
            if (r.type == json::Value::String && !r.str.empty() && it.reqs.size() < 32) it.reqs.push_back(util::utf8Prefix(r.str, 127));
        for (const json::Value& f : j.list("files")) {
            File fl;
            fl.path = f.s("path");
            fl.sha = f.s("sha256");
            fl.size = uint64_t(std::max(0.0, f.n("size")));
            it.size += fl.size;
            it.files.push_back(fl);
        }
        it.name = util::utf8Prefix(it.name, 48);
        it.author = util::utf8Prefix(it.author, 48);
        it.summary = util::utf8Prefix(it.summary, 200);
        it.description = util::utf8Prefix(it.description, 1500);
        it.changelog = util::utf8Prefix(it.changelog, 1000);
        std::string why;
        if (!checkItem(it, &why)) {
            log->push_back(util::fmt("workshop: catalog item %s skipped: %s", it.id.c_str(), why.c_str()));
            continue;
        }
        if (!ids.insert(it.id).second) {
            log->push_back(util::fmt("workshop: catalog item %s listed twice; the first kept", it.id.c_str()));
            continue;
        }
        c.items.push_back(std::move(it));
    }
    for (const json::Value& r : v.list("revoked")) {
        Revoked rv{r.s("id"), r.s("version", "*"), util::utf8Prefix(r.s("reason"), 200)};
        if (validId(rv.id)) c.revoked.push_back(rv);
    }
    *out = std::move(c);
    return true;
}

// =======================================================================================================================
//  the background thread
// =======================================================================================================================
struct Task {
    bool low = false;                    // a picture: after everything else
    std::function<void()> work;          // background thread: network and disk only
    std::function<void()> done;          // UI fiber: applies the result
};
std::mutex g_mx;
std::condition_variable g_cv;
std::deque<std::shared_ptr<Task>> g_todo, g_todoLow, g_finished;
bool g_threadUp = false;
std::atomic<bool> g_stop{false}, g_cancel{false};

void runTask(const std::shared_ptr<Task>& t) {
    try {
        if (t->work) t->work();
    } catch (...) {
    }
    std::lock_guard<std::mutex> lk(g_mx);
    g_finished.push_back(t);
}

#if defined(_WIN32)
HMODULE g_self = nullptr;
DWORD WINAPI worker(void*) {
    for (;;) {
        std::shared_ptr<Task> t;
        {
            std::unique_lock<std::mutex> lk(g_mx);
            g_cv.wait_for(lk, std::chrono::seconds(5), [] { return g_stop.load() || !g_todo.empty() || !g_todoLow.empty(); });
            // A plugin reload started a new copy of Kerosene: this one's work is dropped (the new copy starts afresh).
            if (instance::otherCopyOwns()) {
                g_stop = true;
                g_todo.clear();
                g_todoLow.clear();
            }
            if (g_stop.load() || (g_todo.empty() && g_todoLow.empty())) {
                g_threadUp = false;
                break;
            }
            std::deque<std::shared_ptr<Task>>& q = g_todo.empty() ? g_todoLow : g_todo;
            t = q.front();
            q.pop_front();
        }
        runTask(t);
    }
    FreeLibraryAndExitThread(g_self, 0);
}
#endif

void post(std::shared_ptr<Task> t) {
    std::lock_guard<std::mutex> lk(g_mx);
    (t->low ? g_todoLow : g_todo).push_back(std::move(t));
#if defined(_WIN32)
    if (!g_threadUp && !g_stop.load()) {
        HMODULE self = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&worker), &self)) {
            g_self = self;
            HANDLE h = CreateThread(nullptr, 256 * 1024, worker, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
            if (h) {
                g_threadUp = true;
                SetThreadPriority(h, THREAD_PRIORITY_BELOW_NORMAL);
                CloseHandle(h);
            } else {
                FreeLibrary(self);
            }
        }
    }
    g_cv.notify_one();
#endif
}

// UI fiber: results back (the simulator runs the tasks here, in order).
void pump() {
#if !defined(_WIN32)
    for (;;) {
        std::shared_ptr<Task> t;
        {
            std::lock_guard<std::mutex> lk(g_mx);
            std::deque<std::shared_ptr<Task>>& q = g_todo.empty() ? g_todoLow : g_todo;
            if (q.empty()) break;
            t = q.front();
            q.pop_front();
        }
        runTask(t);
    }
#endif
    std::deque<std::shared_ptr<Task>> done;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        done.swap(g_finished);
    }
    for (auto& t : done)
        if (t->done) t->done();
}

// =======================================================================================================================
//  installed.json
// =======================================================================================================================
void loadInstalled() {
    if (g_installedLoaded) return;
    g_installedLoaded = true;
    std::string text;
    if (!readFile(wsDir() + L"installed.json", &text, 4u << 20)) return;
    json::Value v;
    std::string err;
    if (!json::parse(text, &v, &err)) {
        util::log("workshop: installed.json can't be read (%s); kept as installed.json.bad", err.c_str());
        MoveFileExW((wsDir() + L"installed.json").c_str(), (wsDir() + L"installed.json.bad").c_str(), MOVEFILE_REPLACE_EXISTING);
        return;
    }
    const json::Value* items = v.get("items");
    if (!items || items->type != json::Value::Object) return;
    for (const auto& kv : items->obj) {
        Record r;
        r.id = kv.first;
        r.type = kv.second.s("type");
        r.version = kv.second.s("version");
        r.name = kv.second.s("name", r.id);
        r.source = kv.second.s("source", "workshop");
        r.when = kv.second.s("installed");
        r.autoUpdate = kv.second.flag("auto_update", true);
        bool ok = validId(r.id) && (r.type == "theme" || r.type == "addon");
        for (const json::Value& f : kv.second.list("files")) {
            File fl{f.s("path"), f.s("sha256"), uint64_t(std::max(0.0, f.n("size")))};
            // A path in installed.json is one the Workshop wrote itself; still, nothing outside the mods folder.
            if (fl.path.empty() || fl.path.find("..") != std::string::npos || fl.path.find(':') != std::string::npos || fl.path[0] == '\\' ||
                fl.path[0] == '/')
                ok = false;
            r.files.push_back(fl);
        }
        if (!ok) {
            util::log("workshop: installed.json: %s skipped (not as the Workshop writes it)", r.id.c_str());
            continue;
        }
        g_autoFlags[r.id] = r.autoUpdate;
        g_installed[r.id] = std::move(r);
    }
}
void saveInstalled() {
    json::Value root = json::Value::object();
    root.set("kerosene_workshop_installed", json::Value::number(1));
    json::Value items = json::Value::object();
    for (auto& kv : g_installed) {
        Record& r = kv.second;
        r.autoUpdate = g_autoFlags.count(r.id) ? g_autoFlags[r.id] : r.autoUpdate;
        json::Value o = json::Value::object();
        o.set("type", json::Value::string(r.type));
        o.set("version", json::Value::string(r.version));
        o.set("name", json::Value::string(r.name));
        o.set("source", json::Value::string(r.source));
        o.set("installed", json::Value::string(r.when));
        o.set("auto_update", json::Value::boolean(r.autoUpdate));
        json::Value files = json::Value::array();
        for (const File& f : r.files) {
            json::Value fo = json::Value::object();
            fo.set("path", json::Value::string(f.path));
            fo.set("sha256", json::Value::string(f.sha));
            fo.set("size", json::Value::number(double(f.size)));
            files.arr.push_back(fo);
        }
        o.set("files", files);
        items.set(r.id, o);
    }
    root.set("items", items);
    if (!writeAtomic(wsDir() + L"installed.json", json::write(root)))
        util::log("workshop: couldn't write installed.json (the disk, or its folder)");
}

// =======================================================================================================================
//  pending-actions.json (declarative game patches, external tool deps, setup prompts for external Launcher)
// =======================================================================================================================
std::string normalizeSlash(std::string p) {
    for (char& c : p)
        if (c == '\\') c = '/';
    return p;
}

bool isAddonMetaPath(const std::string& path) {
    const std::string l = util::lower(normalizeSlash(path));
    return l.compare(0, 16, "kerosene/addons/") == 0 && l.size() > 27 &&
           l.compare(l.size() - 11, 11, "/addon.json") == 0 && std::count(l.begin(), l.end(), '/') == 3;
}

// The release's addon.json files. A release has one at most (kws.mjs refuses more); the caller refuses more too.
std::vector<std::string> findAddonMetaPaths(const Record& r) {
    std::vector<std::string> out;
    for (const File& f : r.files)
        if (isAddonMetaPath(f.path)) out.push_back(f.path);
    return out;
}

bool validMetaId(const std::string& s) {
    if (s.empty() || s.size() > 64) return false;
    for (unsigned char c : s)
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '_' || c == '-'))
            return false;
    return true;
}

bool safeRelPath(const std::string& p) {
    if (p.empty() || p.size() > 160 || p[0] == '/' || p[0] == '\\') return false;
    if (p.find(':') != std::string::npos || p.find('\\') != std::string::npos) return false;
    return validPath(p);
}

std::string patchIdentityKey(const json::Value& p) {
    const std::string kind = util::lower(p.s("kind"));
    const std::string target = util::lower(p.s("target"));
    if (kind == "ttpf_texture") return "ttpf:" + target + "#" + util::lower(p.s("slot"));
    return "file:" + target;
}

bool patchesOverlap(const json::Value& a, const json::Value& b) {
    const std::string ta = util::lower(a.s("target")), tb = util::lower(b.s("target"));
    if (ta.empty() || ta != tb) return false;
    const std::string ka = util::lower(a.s("kind")), kb = util::lower(b.s("kind"));
    if (ka == "game_file" || kb == "game_file") return true;
    return ka == "ttpf_texture" && kb == "ttpf_texture" && util::lower(a.s("slot")) == util::lower(b.s("slot"));
}

void recomputePatchConflicts(json::Value& actions) {
    for (size_t i = 0; i < actions.arr.size(); ++i) {
        json::Value& entry = actions.arr[i];
        std::vector<std::string> conflicts;
        if (entry.s("action") == "apply") {
            const std::string id = entry.s("item_id");
            const auto& myPatches = entry.list("game_patches");
            for (size_t j = 0; j < actions.arr.size(); ++j) {
                if (i == j) continue;
                const json::Value& other = actions.arr[j];
                if (other.s("action") != "apply") continue;
                const std::string otherId = other.s("item_id");
                if (otherId == id) continue;
                bool hit = false;
                for (const json::Value& mp : myPatches) {
                    for (const json::Value& op : other.list("game_patches")) {
                        if (patchesOverlap(mp, op)) {
                            hit = true;
                            break;
                        }
                    }
                    if (hit) break;
                }
                if (hit && std::find(conflicts.begin(), conflicts.end(), otherId) == conflicts.end())
                    conflicts.push_back(otherId);
            }
        }
        if (!conflicts.empty()) {
            json::Value ca = json::Value::array();
            for (const std::string& c : conflicts) ca.arr.push_back(json::Value::string(c));
            entry.set("conflict_with", std::move(ca));
            util::log("workshop: %s has game_patches overlapping with %s", entry.s("item_id").c_str(), conflicts.front().c_str());
        } else {
            entry.set("conflict_with", json::Value::array());
        }
    }
}

constexpr size_t kPendingActionsMaxBytes = 1u << 20;
constexpr size_t kAddonMetaMaxBytes = 256u << 10;

bool hasDuplicateKeys(const json::Value& v) {
    if (v.type == json::Value::Object) {
        for (size_t i = 0; i < v.obj.size(); ++i) {
            for (size_t j = i + 1; j < v.obj.size(); ++j)
                if (v.obj[i].first == v.obj[j].first) return true;
            if (hasDuplicateKeys(v.obj[i].second)) return true;
        }
    } else if (v.type == json::Value::Array) {
        for (const json::Value& el : v.arr)
            if (hasDuplicateKeys(el)) return true;
    }
    return false;
}

std::string clipMetaStr(const std::string& s, size_t maxBytes) {
    if (s.size() <= maxBytes) return s;
    size_t i = 0, lastGood = 0;
    while (i < s.size()) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        size_t len = 1;
        if ((c & 0x80) == 0) len = 1;
        else if ((c & 0xE0) == 0xC0) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if ((c & 0xF8) == 0xF0) len = 4;
        if (i + len > maxBytes || i + len > s.size()) break;
        i += len;
        lastGood = i;
    }
    return s.substr(0, lastGood);
}

// Loads pending-actions.json. Returns false if the file exists on disk but couldn't be read or parsed
// (so callers never overwrite or wipe other addons' queued work).
bool loadPendingActions(json::Value* out) {
    *out = json::Value::object();
    out->set("schema", json::Value::number(1));
    out->set("actions", json::Value::array());
    const std::wstring path = wsDir() + L"pending-actions.json";
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return true;
    std::string text;
    if (!readFile(path, &text, kPendingActionsMaxBytes)) {
        util::log("workshop: pending-actions.json exists but couldn't be read; leaving it untouched");
        return false;
    }
    json::Value parsed;
    std::string err;
    if (!json::parse(text, &parsed, &err) || parsed.type != json::Value::Object) {
        util::log("workshop: pending-actions.json couldn't be parsed (%s); leaving it untouched", err.c_str());
        return false;
    }
    const json::Value* acts = parsed.get("actions");
    if (!acts || acts->type != json::Value::Array) {
        util::log("workshop: pending-actions.json missing valid actions array; leaving it untouched");
        return false;
    }
    out->set("actions", *acts);
    return true;
}

bool savePendingActions(json::Value& root) {
    json::Value* acts = nullptr;
    for (auto& [k, v] : root.obj)
        if (k == "actions" && v.type == json::Value::Array) acts = &v;
    if (!acts) return false;
    const std::wstring path = wsDir() + L"pending-actions.json";
    if (acts->arr.empty()) {
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES && !DeleteFileW(path.c_str())) {
            util::log("workshop: couldn't remove empty pending-actions.json");
            return false;
        }
        return true;
    }
    recomputePatchConflicts(*acts);
    const std::string out = json::write(root);
    if (out.size() > kPendingActionsMaxBytes) {
        util::log("workshop: pending-actions.json would exceed %zu bytes (%zu); refusing to save", kPendingActionsMaxBytes, out.size());
        return false;
    }
    if (!writeAtomic(path, out)) {
        util::log("workshop: couldn't write pending-actions.json");
        return false;
    }
    return true;
}

// Check that a patch source path belongs to the installed release's files (either exact or relative to addon.json's folder).
bool patchSourceInRelease(const Record& r, const std::string& metaNorm, const std::string& source) {
    const std::string srcLower = util::lower(source);
    const size_t slash = metaNorm.find_last_of('/');
    const std::string baseDir = slash == std::string::npos ? std::string() : util::lower(metaNorm.substr(0, slash + 1));
    for (const File& f : r.files) {
        const std::string fl = util::lower(normalizeSlash(f.path));
        if (fl == srcLower || fl == baseDir + srcLower) return true;
    }
    return false;
}

enum class PendingStageResult { None, Staged, Failed };

PendingStageResult stagePendingActionsForInstall(const Record& r) {
    const std::vector<std::string> metaPaths = findAddonMetaPaths(r);
    if (metaPaths.size() > 1) {
        util::log("workshop: %s: %zu addon.json files in one release (one at most); leaving pending-actions.json unchanged",
                  r.id.c_str(), metaPaths.size());
        return PendingStageResult::Failed;
    }
    const std::string metaRel = metaPaths.empty() ? std::string() : metaPaths.front();
    json::Value patches = json::Value::array();
    json::Value tools = json::Value::array();
    json::Value prompts = json::Value::array();
    std::string metaNorm;

    // Validate and parse addon.json BEFORE touching pending-actions.json so an unreadable or invalid
    // metadata file never converts prior declarations into restore actions or overwrites the queue.
    if (!metaRel.empty()) {
        metaNorm = normalizeSlash(metaRel);
        std::string text;
        if (!readFile(modsDir() + util::toWide(metaRel), &text, kAddonMetaMaxBytes)) {
            util::log("workshop: %s: couldn't read %s; leaving pending-actions.json unchanged", r.id.c_str(), metaNorm.c_str());
            return PendingStageResult::Failed;
        }
        json::Value meta;
        std::string err;
        if (!json::parse(text, &meta, &err) || meta.type != json::Value::Object || meta.n("schema", 0) != 1 ||
            hasDuplicateKeys(meta)) {
            util::log("workshop: %s: %s invalid (schema/JSON/duplicate keys: %s); leaving pending-actions.json unchanged",
                      r.id.c_str(), metaNorm.c_str(), err.c_str());
            return PendingStageResult::Failed;
        }
        // list() is empty for a value that isn't an array, which would read as "every patch dropped" and queue restores.
        for (const char* key : {"game_patches", "external_tools", "setup_prompts"}) {
            const json::Value* v = meta.get(key);
            if (v && v->type != json::Value::Array) {
                util::log("workshop: %s: %s: %s isn't an array; leaving pending-actions.json unchanged", r.id.c_str(),
                          metaNorm.c_str(), key);
                return PendingStageResult::Failed;
            }
        }
        for (const json::Value& p : meta.list("game_patches")) {
            if (patches.arr.size() >= 32 || p.type != json::Value::Object) return PendingStageResult::Failed;
            const std::string pid = p.s("id"), kind = p.s("kind"), target = p.s("target"), source = p.s("source");
            if (!validMetaId(pid) || (kind != "ttpf_texture" && kind != "game_file") || !safeRelPath(target) || !safeRelPath(source))
                return PendingStageResult::Failed;
            if (kind == "ttpf_texture" && (p.s("slot").empty() || p.s("slot").size() > 128))
                return PendingStageResult::Failed;
            if (!patchSourceInRelease(r, metaNorm, source)) {
                util::log("workshop: %s: game_patch \"%s\" source \"%s\" not in release; leaving pending-actions.json unchanged",
                          r.id.c_str(), pid.c_str(), source.c_str());
                return PendingStageResult::Failed;
            }
            json::Value po = json::Value::object();
            po.set("id", json::Value::string(pid));
            po.set("kind", json::Value::string(kind));
            po.set("target", json::Value::string(target));
            po.set("source", json::Value::string(source));
            if (kind == "ttpf_texture") po.set("slot", json::Value::string(p.s("slot")));
            if (!p.s("description").empty()) po.set("description", json::Value::string(clipMetaStr(p.s("description"), 256)));
            patches.arr.push_back(std::move(po));
        }
        for (const json::Value& t : meta.list("external_tools")) {
            if (tools.arr.size() >= 8 || t.type != json::Value::Object) return PendingStageResult::Failed;
            const std::string tid = util::lower(t.s("id"));
            if (!validMetaId(tid)) return PendingStageResult::Failed;
            json::Value to = json::Value::object();
            to.set("id", json::Value::string(tid));
            to.set("optional", json::Value::boolean(t.flag("optional", true)));
            if (!t.s("reason").empty()) to.set("reason", json::Value::string(clipMetaStr(t.s("reason"), 256)));
            tools.arr.push_back(std::move(to));
        }
        for (const json::Value& pr : meta.list("setup_prompts")) {
            if (prompts.arr.size() >= 16 || pr.type != json::Value::Object) return PendingStageResult::Failed;
            const std::string prid = pr.s("id"), kind = pr.s("kind"), label = pr.s("label");
            if (!validMetaId(prid) || label.empty() || label.size() > 96) return PendingStageResult::Failed;
            if (kind != "text" && kind != "image" && kind != "folder" && kind != "toggle" && kind != "choice")
                return PendingStageResult::Failed;
            const std::string tf = pr.s("target_file");
            if (!tf.empty() && !safeRelPath(tf)) return PendingStageResult::Failed;
            const std::string defVal = pr.s("default");
            const std::string tkey = pr.s("target_key");
            if (defVal.size() > 128 || tkey.size() > 128) return PendingStageResult::Failed;
            json::Value pro = json::Value::object();
            pro.set("id", json::Value::string(prid));
            pro.set("kind", json::Value::string(kind));
            pro.set("label", json::Value::string(label));
            if (!defVal.empty()) pro.set("default", json::Value::string(defVal));
            if (!tf.empty()) pro.set("target_file", json::Value::string(tf));
            if (!tkey.empty()) pro.set("target_key", json::Value::string(tkey));
            prompts.arr.push_back(std::move(pro));
        }
    }

    json::Value root;
    if (!loadPendingActions(&root)) return PendingStageResult::Failed;
    json::Value* acts = nullptr;
    for (auto& [k, v] : root.obj)
        if (k == "actions" && v.type == json::Value::Array) acts = &v;
    if (!acts) return PendingStageResult::Failed;

    // Collect any prior game_patches for this item (apply or restore) so dropped targets are never lost.
    std::vector<json::Value> priorPatches;
    std::vector<std::string> priorKeys;
    for (const json::Value& e : acts->arr) {
        if (e.s("item_id") != r.id) continue;
        for (const json::Value& p : e.list("game_patches")) {
            const std::string k = patchIdentityKey(p);
            if (std::find(priorKeys.begin(), priorKeys.end(), k) == priorKeys.end()) {
                priorKeys.push_back(k);
                priorPatches.push_back(p);
            }
        }
    }

    // Remove previous entries for this item before rebuilding them cleanly.
    acts->arr.erase(std::remove_if(acts->arr.begin(), acts->arr.end(), [&](const json::Value& e) {
        return e.s("item_id") == r.id;
    }), acts->arr.end());

    // Preserve any dropped prior game_patches in a dedicated restore entry so Setup restores their stock backups.
    std::vector<std::string> newKeys;
    for (const json::Value& p : patches.arr) newKeys.push_back(patchIdentityKey(p));
    json::Value dropped = json::Value::array();
    for (const json::Value& oldP : priorPatches) {
        if (std::find(newKeys.begin(), newKeys.end(), patchIdentityKey(oldP)) == newKeys.end())
            dropped.arr.push_back(oldP);
    }
    if (!dropped.arr.empty()) {
        json::Value restoreEntry = json::Value::object();
        restoreEntry.set("item_id", json::Value::string(r.id));
        restoreEntry.set("name", json::Value::string(r.name));
        restoreEntry.set("version", json::Value::string(r.version));
        restoreEntry.set("action", json::Value::string("restore"));
        restoreEntry.set("updated_at", json::Value::string(nowDate()));
        restoreEntry.set("game_patches", std::move(dropped));
        acts->arr.push_back(std::move(restoreEntry));
    }

    const bool hasApply = !patches.arr.empty() || !tools.arr.empty() || !prompts.arr.empty();
    if (hasApply) {
        json::Value entry = json::Value::object();
        entry.set("item_id", json::Value::string(r.id));
        entry.set("name", json::Value::string(r.name));
        entry.set("version", json::Value::string(r.version));
        entry.set("action", json::Value::string("apply"));
        entry.set("addon_json", json::Value::string(metaNorm));
        entry.set("updated_at", json::Value::string(nowDate()));
        entry.set("game_patches", std::move(patches));
        entry.set("external_tools", std::move(tools));
        entry.set("setup_prompts", std::move(prompts));
        acts->arr.push_back(std::move(entry));
    }

    if (!savePendingActions(root)) return PendingStageResult::Failed;
    if (hasApply || !priorPatches.empty()) {
        util::log("workshop: %s staged pending launcher actions in Aerosine\\workshop\\pending-actions.json", r.id.c_str());
        return PendingStageResult::Staged;
    }
    return PendingStageResult::None;
}

bool stagePendingActionsForRemove(const Record& r) {
    json::Value root;
    if (!loadPendingActions(&root)) return false;
    json::Value* acts = nullptr;
    for (auto& [k, v] : root.obj)
        if (k == "actions" && v.type == json::Value::Array) acts = &v;
    if (!acts) return false;

    bool changed = false;
    for (auto it = acts->arr.begin(); it != acts->arr.end(); ) {
        if (it->s("item_id") == r.id) {
            changed = true;
            if (!it->list("game_patches").empty()) {
                it->set("action", json::Value::string("restore"));
                it->set("updated_at", json::Value::string(nowDate()));
                ++it;
            } else {
                it = acts->arr.erase(it);
            }
        } else {
            ++it;
        }
    }
    if (changed) {
        if (!savePendingActions(root)) return false;
        util::log("workshop: %s updated pending-actions.json for removal/restore", r.id.c_str());
    }
    return true;
}

// =======================================================================================================================
//  lookups
// =======================================================================================================================
const Item* findItem(const std::string& id) {
    for (const Item& it : g_cat.items)
        if (it.id == id) return &it;
    return nullptr;
}
const Record* findRecord(const std::string& id) {
    auto it = g_installed.find(id);
    return it == g_installed.end() ? nullptr : &it->second;
}
// (addon API 1.3) The addon with this addon id (the one KEROSENE_ADDON_REQUIRES names), by its manifest's id or its own.
const Item* findAddon(const std::string& addonId) {
    for (const Item& it : g_cat.items)
        if (it.addon() && it.addonIdOrId() == addonId) return &it;
    return nullptr;
}
// The addon ids an item needs: its requirement lines without "?" or "!", Kerosene itself left out.
struct Needed { std::string id, line; char kind; };
std::vector<Needed> neededBy(const Item& it) {
    std::vector<Needed> out;
    for (const std::string& raw : it.reqs) {
        const std::string l = util::trim(raw);
        size_t i = 0;
        const char kind = !l.empty() && (l[0] == '?' || l[0] == '!') ? l[i++] : 0;
        while (i < l.size() && (l[i] == ' ' || l[i] == '\t')) ++i;
        size_t e = i;
        while (e < l.size() && (isalnum(static_cast<unsigned char>(l[e])) || l[e] == '.' || l[e] == '_' || l[e] == '-')) ++e;
        if (e > i) out.push_back({l.substr(i, e - i), l, kind});
    }
    return out;
}
// Here already: Kerosene has it (running, off or waiting), or the Workshop installed it (it starts at the next reload).
bool haveAddon(const std::string& addonId) {
    for (const addons::Loaded& a : addons::loaded())
        if (a.id == addonId) return true;
    const Item* it = findAddon(addonId);
    return findRecord(it ? it->id : addonId) != nullptr;
}
const Revoked* revokedFor(const std::string& id, const std::string& version) {
    for (const Revoked& r : g_cat.revoked)
        if (r.id == id && (r.version == "*" || r.version == version)) return &r;
    return nullptr;
}
bool hasUpdate(const Record& r) {
    const Item* it = findItem(r.id);
    return it && it->type == r.type && newer(it->version, r.version) && compatible(*it);
}
// An addon the Workshop lists whose .asi is already in the mods folder, though the Workshop didn't put it there: a copy
// installed by hand (from the website's zip, say). file: its .asi.
bool manualCopy(const std::string& id, std::string* file = nullptr) {
    if (findRecord(id)) return false;
    const Item* it = findItem(id);
    if (!it || !it->addon()) return false;
    for (const File& f : it->files)
        if (extOf(f.path) == ".asi" && exists(modsDir() + backslashed(f.path))) {
            if (file) *file = f.path;
            return true;
        }
    return false;
}
// The ids of the addons Kerosene has loaded from these files (an item's or a record's top-level .asi files).
std::vector<std::string> addonIdsFor(const std::vector<File>& files) {
    std::vector<std::string> ids;
    for (const addons::Loaded& l : addons::loaded())
        for (const File& f : files)
            if (f.path.find_first_of("/\\") == std::string::npos && util::lower(f.path) == util::lower(l.file)) ids.push_back(l.id);
    return ids;
}
// What a config file is: kept when the player changed it (an update or Remove leaves their settings alone). path: from
// the mods folder, as a record has it.
bool configFile(const std::string& path) {
    // Kerosene/addons/<folder>/addon.json is reviewed package metadata, never a player-edited config file.
    if (isAddonMetaPath(path)) return false;
    const std::string e = extOf(util::lower(path));
    return e == ".ini" || e == ".json" || e == ".cfg" || e == ".toml" || e == ".txt" || e == ".xml";
}
// A settings file the player changed since the Workshop put it there (its hash isn't the recorded one). Worker thread.
bool edited(const std::wstring& abs, const File& recorded) {
    if (!configFile(recorded.path) || recorded.sha.empty()) return false;
    uint8_t h[32];
    return wcrypto::sha256File(abs, h, nullptr) && wcrypto::hex(h, 32) != recorded.sha;
}
// The folders an addon's files live in that are its own (Kerosene\addons\<x>\, or a folder of its own beside its .asi):
// what Remove With Its Settings takes away whole.
std::vector<std::string> ownFolders(const std::vector<File>& files) {
    std::set<std::string> seen;
    std::vector<std::string> out;
    for (const File& f : files) {
        std::vector<std::string> seg = util::split(backslashedUtf8(f.path), '\\');
        std::string dir;
        if (seg.size() >= 4 && util::lower(seg[0]) == "kerosene" && util::lower(seg[1]) == "addons") dir = seg[0] + "\\" + seg[1] + "\\" + seg[2];
        else if (seg.size() >= 2 && util::lower(seg[0]) != "kerosene") dir = seg[0];
        if (!dir.empty() && seen.insert(util::lower(dir)).second) out.push_back(dir);
    }
    return out;
}
std::string displayName(const std::string& id) {
    if (const Item* it = findItem(id)) return it->name;
    if (const Record* r = findRecord(id)) return r->name.empty() ? id : r->name;
    return id;
}
bool busyWith(const std::string& id) {
    if (g_busy && g_current.id == id && g_current.op != Op::Refresh) return true;
    for (const Job& j : g_jobs)
        if (j.id == id && j.op != Op::Refresh) return true;
    return false;
}
std::string progressText() {
    const uint64_t total = g_totalBytes.load(), done = g_doneBytes.load() + g_fileBytes.load();
    if (!total) return i18n::tr(g_phase.empty() ? "Working..." : g_phase.c_str());
    return util::fmt("%s %d%%", i18n::tr(g_phase.c_str()).c_str(), int(std::min<uint64_t>(100, done * 100 / total)));
}

// =======================================================================================================================
//  the catalog: from the cache, from the server
// =======================================================================================================================
void applyRevocations() {
    for (auto& kv : g_installed) {
        const Record& r = kv.second;
        const Revoked* rv = revokedFor(r.id, r.version);
        if (!rv || g_revokedSaid.count(r.id)) continue;
        g_revokedSaid.insert(r.id);
        util::log("workshop: %s %s was taken off the Workshop: %s", r.id.c_str(), r.version.c_str(), rv->reason.c_str());
        if (r.type == "addon") {
            for (const std::string& aid : addonIdsFor(r.files)) addons::switchOff(aid, "taken off the Workshop: " + rv->reason);
            if (!stagePendingActionsForRemove(r))
                util::log("workshop: couldn't withdraw pending setup actions for revoked addon %s", r.id.c_str());
            util::notify("Workshop: %s was taken off the Workshop and switched off (Workshop > Installed)", displayName(r.id).c_str());
        } else {
            util::notify("Workshop: the theme %s was taken off the Workshop (Workshop > Installed)", displayName(r.id).c_str());
        }
    }
}
void catalogArrived() {
    applyRevocations();
    search::invalidate();
    ui::refresh();
}

void loadCache() {
    if (g_cacheLoading || g_cacheLoaded) return;
    g_cacheLoading = true;
    struct Out {
        Catalog cat;
        bool ok = false;
        std::string err;
        std::vector<std::string> log;
    };
    auto o = std::make_shared<Out>();
    auto t = std::make_shared<Task>();
    const std::wstring dir = wsDir() + L"cache\\";
    t->work = [o, dir] {
        std::string index, sig;
        if (!readFile(dir + L"index.json", &index, kIndexMax) || !readFile(dir + L"index.json.sig", &sig, 1024)) return;
        if (!signedBy(index, sig)) {
            o->err = "the saved catalog's signature doesn't check out; it was deleted";
            DeleteFileW((dir + L"index.json").c_str());
            DeleteFileW((dir + L"index.etag").c_str());
            return;
        }
        o->ok = parseCatalog(index, &o->cat, &o->err, &o->log);
    };
    t->done = [o] {
        g_cacheLoading = false;
        g_cacheLoaded = true;
        for (const std::string& l : o->log) util::log("%s", l.c_str());
        if (!o->err.empty()) util::log("workshop: %s", o->err.c_str());
        if (o->ok && !g_cat.loaded) {
            g_cat = std::move(o->cat);
            util::log("workshop: the saved catalog: %zu item(s), sequence %llu", g_cat.items.size(), (unsigned long long)g_cat.sequence);
            catalogArrived();
        }
    };
    post(t);
}

// Refresh: the catalog from the server (If-None-Match: usually a 304 and nothing more).
void beginRefresh(const Job& job) {
    struct Out {
        bool answered = false, notModified = false, ok = false;
        Catalog cat;
        std::string err, etag;
        std::vector<std::string> log;
    };
    auto o = std::make_shared<Out>();
    net::Request rq, rs;
    if (!request("index.json", &rq) || !request("index.json.sig", &rs)) {
        g_catState = i18n::tr("The Workshop's address isn't a kerosene.gg one (workshop_url)");
        g_busy = false;
        return;
    }
    const std::wstring dir = wsDir() + L"cache\\";
    const uint64_t lastSeq = g_cfg.sequence;
    std::string etag;
    if (g_cat.loaded) readFile(dir + L"index.etag", &etag, 256);
    rq.etag = util::trim(etag);
    rq.maxBytes = kIndexMax;
    rq.accept = "application/json";
    rq.purpose = "workshop catalog";
    rq.cancel = &g_cancel;
    rs.maxBytes = 1024;
    rs.purpose = "workshop catalog";
    rs.cancel = &g_cancel;
    g_phase = "Checking";
    auto t = std::make_shared<Task>();
    t->work = [o, rq, rs, dir, lastSeq] {
        net::Answer a;
        if (!net::fetch(rq, &a)) {
            o->err = a.error;
            return;
        }
        o->answered = true;
        if (a.status == 304) {
            o->notModified = true;
            return;
        }
        if (a.status != 200) {
            o->err = util::fmt("the server answered %d", a.status);
            return;
        }
        net::Answer s;
        if (!net::fetch(rs, &s) || s.status != 200) {
            o->err = s.error.empty() ? util::fmt("the signature: the server answered %d", s.status) : s.error;
            return;
        }
        if (!signedBy(a.body, s.body)) {
            o->err = "the catalog's signature doesn't check out (not signed by a key this Aerosine trusts): refused";
            return;
        }
        Catalog c;
        if (!parseCatalog(a.body, &c, &o->err, &o->log)) return;
        if (c.sequence < lastSeq) {
            o->err = util::fmt("the catalog is older than one already seen (%llu, not %llu): refused", (unsigned long long)c.sequence,
                               (unsigned long long)lastSeq);
            return;
        }
        if (c.sequence == lastSeq && lastSeq != 0) {  // the same sequence: only the same catalog, byte for byte
            std::string cached;
            if (readFile(dir + L"index.json", &cached, kIndexMax) && cached != a.body) {
                o->err = "a different catalog with the same sequence: refused";
                return;
            }
        }
        writeAtomic(dir + L"index.json", a.body);
        writeAtomic(dir + L"index.json.sig", s.body);
        writeAtomic(dir + L"index.etag", a.etag);
        o->cat = std::move(c);
        o->ok = true;
    };
    t->done = [o, job] {
        g_busy = false;
        g_phase.clear();
        for (const std::string& l : o->log) util::log("%s", l.c_str());
        if (!o->answered) {
            g_catState = o->err == "cancelled" ? i18n::tr("Cancelled") : i18n::tr(g_cat.loaded ? "Offline: showing the saved list" : "Offline");
            util::log("workshop: couldn't reach the Workshop (%s)", o->err.c_str());
            if (!job.startup && !job.quiet) util::notify("Workshop: couldn't reach kerosene.gg (offline?)");
            return;
        }
        if (!o->err.empty()) {
            g_catState = i18n::tr("The server's catalog was refused (see ViceHook.log)");
            util::log("workshop: %s", o->err.c_str());
            if (!job.startup) util::notify("Workshop: the catalog was refused (ViceHook.log says why)");
            return;
        }
        g_checkedAt = util::now();
        g_catState.clear();
        if (o->ok) {
            g_cat = std::move(o->cat);
            g_cacheLoaded = true;
            if (g_cat.sequence > g_cfg.sequence) {
                g_cfg.sequence = g_cat.sequence;
                settingsm::save();
            }
            util::log("workshop: catalog %llu: %zu item(s)", (unsigned long long)g_cat.sequence, g_cat.items.size());
            catalogArrived();
        }
        if (job.startup) {
            // The start's check: updates that may install themselves do; the rest are counted once.
            int waiting = 0;
            for (auto& kv : g_installed) {
                const Record& r = kv.second;
                if (!hasUpdate(r) || revokedFor(r.id, findItem(r.id)->version)) continue;
                const bool autoOk = g_autoFlags[r.id] && (r.type == "theme" ? g_cfg.autoThemes : g_cfg.autoAddons);
                if (autoOk) {
                    Job j;
                    j.op = Op::Install;
                    j.id = r.id;
                    j.quiet = true;
                    g_jobs.push_back(j);
                } else {
                    ++waiting;
                }
            }
            if (waiting) util::toast("Workshop: %d update%s (Main Menu > Workshop > Updates)", waiting, i18n::plural(waiting));
        }
        ui::refresh();
    };
    post(t);
}

// =======================================================================================================================
//  install, update, preview, adopt
// =======================================================================================================================
struct Plan {
    Item item;
    Record old;                      // empty id: nothing installed yet
    bool preview = false, adopt = false;
    struct F {
        File pkg;                    // the catalog's file
        std::string target;          // mods-relative
        bool fetch = true;           // false: the installed file already is this one
        bool config = false;         // a settings file: the player's own changes to it are kept
        std::string oldSha;          // what the Workshop put there last time ("" for none, or a copy taken over)
    };
    std::vector<F> files;
    std::vector<File> drop;          // files of the old version the new one doesn't have (mods-relative, as recorded)
};

void finishJob() {
    g_busy = false;
    g_phase.clear();
    g_totalBytes = 0;
    g_doneBytes = 0;
    g_fileBytes = 0;
}

std::string firstIni(const std::wstring& dir);
void startPreviewTheme(const Item& it);
void endPreview(bool restore);

void beginInstall(const Job& job) {
    const Item* found = findItem(job.id);
    auto fail = [&](const std::string& why) {
        finishJob();
        util::log("workshop: %s: %s", job.id.c_str(), why.c_str());
        if (job.quiet) ++g_quietFailed;
        else util::notify("Workshop: %s", why.c_str());
        ui::refresh();
    };
    if (!found) return fail(i18n::tr("That isn't in the Workshop's list any more"));
    std::string why;
    if (!compatible(*found, &why)) return fail(why);
    if (const Revoked* rv = revokedFor(found->id, found->version)) return fail(util::fmt(i18n::tr("%s was taken off the Workshop: %s").c_str(), found->name.c_str(), rv->reason.c_str()));
    if (found->addon() && !g_cfg.showAddons) return fail(i18n::tr("Addons are hidden (Workshop Settings > Show Addons)"));
    Plan plan;
    plan.item = *found;
    plan.preview = job.op == Op::Preview;
    plan.adopt = job.op == Op::Adopt;
    if (const Record* r = findRecord(job.id)) plan.old = *r;
    if (!plan.preview && plan.old.id.empty() && manualCopy(job.id) && !plan.adopt)
        return fail(i18n::tr("It's already installed by hand: open it in Workshop > Installed to let the Workshop manage it"));
    if (plan.adopt && plan.old.id.empty()) {  // taking over a copy put in by hand: its files are the Workshop's from now on
        plan.old.id = job.id;
        plan.old.type = plan.item.type;
        for (const File& f : plan.item.files) {
            const std::string t = targetOf(plan.item, f.path);
            if (exists(modsDir() + W(t))) plan.old.files.push_back(File{t, "", 0});
        }
    }
    std::set<std::string> owned;
    for (const File& f : plan.old.files) owned.insert(util::lower(f.path));
    std::set<std::string> targets;
    for (const File& f : plan.item.files) {
        Plan::F pf;
        pf.pkg = f;
        pf.target = targetOf(plan.item, f.path, plan.preview);
        if (pf.target.empty()) return fail(util::fmt("%s has a file with nowhere to go (%s)", plan.item.name.c_str(), f.path.c_str()));
        targets.insert(util::lower(pf.target));
        if (!plan.preview) {
            const std::wstring abs = modsDir() + W(pf.target);
            const bool mine = owned.count(util::lower(pf.target)) > 0;
            if (exists(abs) && !mine)
                return fail(util::fmt(i18n::tr("A file the Workshop didn't put there is in the way: %s (move it, then try again)").c_str(), pf.target.c_str()));
            for (const File& o : plan.old.files)  // the same file already in place: not downloaded again
                if (util::lower(o.path) == util::lower(pf.target)) {
                    pf.oldSha = o.sha;
                    if (!o.sha.empty() && o.sha == f.sha) pf.fetch = false;
                }
            pf.config = plan.item.addon() && configFile(pf.target) && exists(abs);
        }
        plan.files.push_back(pf);
    }
    for (const File& o : plan.old.files)
        if (!targets.count(util::lower(o.path))) plan.drop.push_back(o);

    uint64_t total = 0;
    for (const Plan::F& f : plan.files)
        if (f.fetch) total += f.pkg.size;
    g_totalBytes = total;
    g_doneBytes = 0;
    g_fileBytes = 0;
    g_phase = "Downloading";
    g_cancel = false;

    struct Out {
        bool ok = false;
        std::string err;
        std::vector<std::string> log, backups;
    };
    auto o = std::make_shared<Out>();
    auto t = std::make_shared<Task>();
    std::vector<net::Request> reqs;
    for (const Plan::F& f : plan.files) {
        net::Request r;
        if (!request("files/" + f.pkg.sha, &r)) return fail(i18n::tr("The Workshop's address isn't a kerosene.gg one (workshop_url)"));
        r.maxBytes = f.pkg.size;
        r.purpose = "workshop download";
        r.cancel = &g_cancel;
        r.progress = &g_fileBytes;
        reqs.push_back(r);
    }
    const std::wstring mods = modsDir(), staging = wsDir() + L"staging\\" + W(plan.item.id) + L"\\";
    t->work = [o, plan, reqs, mods, staging] {
        rmtree(staging);
        mkdirs(staging);
        // 0. A settings file the player changed (or one of a copy taken over) stays as it is.
        std::vector<bool> keep(plan.files.size(), false);
        for (size_t i = 0; i < plan.files.size(); ++i) {
            const Plan::F& pf = plan.files[i];
            if (!pf.config || !pf.fetch) continue;
            uint8_t h[32];
            if (!wcrypto::sha256File(mods + util::toWide(pf.target), h, nullptr)) continue;
            const std::string cur = wcrypto::hex(h, 32);
            if (cur == pf.pkg.sha || plan.adopt || cur != pf.oldSha) {
                keep[i] = true;
                if (cur != pf.pkg.sha) o->log.push_back(util::fmt("workshop: %s: kept your own %s", plan.item.id.c_str(), pf.target.c_str()));
            }
        }
        // 1. Download and check every file.
        std::vector<std::wstring> staged(plan.files.size());
        for (size_t i = 0; i < plan.files.size(); ++i) {
            if (!plan.files[i].fetch || keep[i]) continue;
            const File& f = plan.files[i].pkg;
            net::Request r = reqs[i];
            r.saveTo = staging + util::toWide(util::fmt("%zu.bin", i));
            net::Answer a;
            if (!net::fetch(r, &a) || a.status != 200) {
                o->err = a.error == "cancelled" ? "cancelled"
                         : a.status && a.status != 200 ? util::fmt("the server answered %d for %s", a.status, f.path.c_str())
                                                       : util::fmt("the download of %s failed (%s)", f.path.c_str(), a.error.c_str());
                rmtree(staging);
                return;
            }
            if (a.bytes != f.size || wcrypto::hex(a.sha256, 32) != f.sha) {
                o->err = util::fmt("%s isn't the file the catalog lists (its hash or size differs): nothing was installed", f.path.c_str());
                rmtree(staging);
                return;
            }
            staged[i] = r.saveTo;
            g_doneBytes += f.size;
            g_fileBytes = 0;
        }
        // 2. A preview: its own folder, nothing else touched.
        if (plan.preview) {
            const std::wstring dir = mods + L"Aerosine\\workshop\\preview\\" + util::toWide(plan.item.id) + L"\\";
            rmtree(dir);
            for (size_t i = 0; i < plan.files.size(); ++i) {
                const std::wstring dst = mods + util::toWide(plan.files[i].target);
                mkdirs(parentOf(dst));
                if (!MoveFileExW(staged[i].c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING)) {
                    o->err = "couldn't put the preview in place";
                    rmtree(dir);
                    rmtree(staging);
                    return;
                }
            }
            rmtree(staging);
            o->ok = true;
            return;
        }
        // 3. Put them in place: each file being replaced renamed aside first, so it can come back.
        struct Moved { std::wstring dst, backup; bool hadOld; };
        std::vector<Moved> moved;
        auto rollback = [&] {
            for (auto it = moved.rbegin(); it != moved.rend(); ++it) {
                DeleteFileW(it->dst.c_str());
                if (it->hadOld) MoveFileExW(it->backup.c_str(), it->dst.c_str(), MOVEFILE_REPLACE_EXISTING);
            }
        };
        auto asideName = [](const std::wstring& p, const wchar_t* ext) {
            std::wstring b = p + ext;
            for (int n = 2; GetFileAttributesW(b.c_str()) != INVALID_FILE_ATTRIBUTES && n < 100; ++n) {
                if (DeleteFileW(b.c_str())) break;  // an old leftover that can go now
                b = p + ext + std::to_wstring(n);
            }
            return b;
        };
        for (size_t i = 0; i < plan.files.size(); ++i) {
            if (!plan.files[i].fetch || keep[i]) continue;
            const std::wstring dst = mods + util::toWide(plan.files[i].target);
            mkdirs(parentOf(dst));
            Moved m{dst, asideName(dst, L".kwold"), GetFileAttributesW(dst.c_str()) != INVALID_FILE_ATTRIBUTES};
            if (m.hadOld && !MoveFileExW(dst.c_str(), m.backup.c_str(), 0)) {
                o->err = util::fmt("couldn't move the old %s aside (in use?): nothing was changed", plan.files[i].target.c_str());
                rollback();
                rmtree(staging);
                return;
            }
            if (!MoveFileExW(staged[i].c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
                if (m.hadOld) MoveFileExW(m.backup.c_str(), dst.c_str(), MOVEFILE_REPLACE_EXISTING);
                o->err = util::fmt("couldn't put %s in place: nothing was changed", plan.files[i].target.c_str());
                rollback();
                rmtree(staging);
                return;
            }
            moved.push_back(m);
            if (m.hadOld) o->backups.push_back(util::toUtf8(m.backup));
        }
        // 4. Files the new version doesn't have: deleted, or renamed aside when Windows won't yet (a loaded DLL). A
        //    settings file the player changed stays.
        for (const File& d : plan.drop) {
            const std::wstring p = mods + util::toWide(d.path);
            if (plan.item.addon() && edited(p, d)) continue;
            if (!DeleteFileW(p.c_str()) && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES)
                MoveFileExW(p.c_str(), asideName(p, L".kwdel").c_str(), 0);
        }
        rmtree(staging);
        o->ok = true;
    };
    t->done = [o, plan, job] {
        finishJob();
        for (const std::string& l : o->log) util::log("%s", l.c_str());
        if (!o->ok) {
            util::log("workshop: %s %s: %s", plan.item.id.c_str(), plan.item.version.c_str(), o->err.c_str());
            if (job.quiet) ++g_quietFailed;
            else if (o->err == "cancelled") util::notify("Workshop: cancelled");
            else util::notify("Workshop: %s %s", plan.item.name.c_str(), i18n::tr("couldn't be installed (ViceHook.log says why)").c_str());
            ui::refresh();
            return;
        }
        if (plan.preview) {
            startPreviewTheme(plan.item);
            ui::refresh();
            return;
        }
        const bool fresh = plan.old.id.empty() || plan.adopt;
        Record r;
        r.id = plan.item.id;
        r.type = plan.item.type;
        r.version = plan.item.version;
        r.name = plan.item.name;
        r.when = nowDate();
        r.autoUpdate = g_autoFlags.count(r.id) ? g_autoFlags[r.id] : true;
        for (const Plan::F& f : plan.files) r.files.push_back(File{f.target, f.pkg.sha, f.pkg.size});
        g_installed[r.id] = r;
        g_revokedSaid.erase(r.id);  // another version: if this one is taken off too, that is acted on and said as well
        g_autoFlags[r.id] = r.autoUpdate;
        saveInstalled();
        // The old files kept aside go now (a loaded one stays until the next start).
        if (!o->backups.empty()) {
            auto c = std::make_shared<Task>();
            const std::vector<std::string> b = o->backups;
            c->work = [b] { for (const std::string& p : b) DeleteFileW(util::toWide(p).c_str()); };
            post(c);
        }
        util::log("workshop: %s %s installed (%s, %zu file(s))", r.id.c_str(), r.version.c_str(), r.type.c_str(), r.files.size());
        if (r.type == "theme") {
            const bool wearIt = g_preview.on && g_preview.id == r.id;  // installed from its preview: keep wearing it
            if (wearIt) endPreview(false);
            ui::reloadThemes();
            if (wearIt) {
                const int idx = ui::themeByFile("ws:" + r.id + "/" + firstIni(wsDir() + L"themes\\" + W(r.id) + L"\\"));
                if (idx >= 0) {
                    ui::settings.accent = idx;
                    settingsm::save();
                }
            }
            if (fresh && !job.quiet) util::notify("Workshop: %s installed (Settings > Appearance > Theme, or Use This Theme)", r.name.c_str());
            else if (!job.quiet) util::notify("Workshop: %s updated to %s", r.name.c_str(), r.version.c_str());
        } else {
            g_reloadPending.insert(r.id);
            const PendingStageResult stageRes = stagePendingActionsForInstall(r);
            for (const std::string& aid : addonIdsFor(r.files)) {
                if (fresh) addons::forgetSwitch(aid);  // a copy taken over starts switched on
                addons::updateReady(aid, r.version);
            }
            if (!job.quiet) {
                util::notify(ui::vhReloadable() ? "Workshop: %s %s is in place: Reload Plugins starts it (on its page)"
                                                : "Workshop: %s %s is in place: press ViceHook's reload key (Insert) to start it",
                             r.name.c_str(), r.version.c_str());
                if (stageRes == PendingStageResult::Staged)
                    util::notify("Workshop: %s also asks for changes Aerosine doesn't make itself (game files, extra tools or settings): see its page on kerosene.gg", r.name.c_str());
                else if (stageRes == PendingStageResult::Failed)
                    util::notify("Workshop: couldn't save pending setup actions for %s (ViceHook.log)", r.name.c_str());
            } else if (stageRes == PendingStageResult::Failed) {
                ++g_quietFailed;
            }
        }
        if (job.quiet) ++g_quietUpdated;
        ui::refresh();
    };
    post(t);
}

// ---- remove -----------------------------------------------------------------------------------------------------------
void beginRemove(const Job& job) {
    const Record* rec = findRecord(job.id);
    if (!rec) {
        finishJob();
        return;
    }
    const Record r = *rec;
    g_phase = "Removing";
    if (r.type == "theme") {
        // Wearing it: back to a built-in theme first, so the menu never draws from files that are going.
        const std::string worn = ui::themeFile(ui::settings.accent);
        if (worn.compare(0, 3 + r.id.size() + 1, "ws:" + r.id + "/") == 0) {
            ui::settings.accent = 0;
            settingsm::save();
        }
    } else {
        for (const std::string& aid : addonIdsFor(r.files)) addons::stopForRemoval(aid);
    }
    auto t = std::make_shared<Task>();
    const std::wstring mods = modsDir();
    const bool data = job.removeData;
    t->work = [r, mods, data] {
        for (const File& f : r.files) {
            const std::wstring p = mods + util::toWide(f.path);
            if (r.type == "addon" && !data && edited(p, f)) continue;  // the player's own settings stay (Remove With Its Settings takes them)
            if (!DeleteFileW(p.c_str()) && GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES) {
                std::wstring aside = p + L".kwdel";
                for (int n = 2; GetFileAttributesW(aside.c_str()) != INVALID_FILE_ATTRIBUTES && n < 100; ++n) aside = p + L".kwdel" + std::to_wstring(n);
                MoveFileExW(p.c_str(), aside.c_str(), 0);
            }
        }
        if (r.type == "theme") {
            rmtree(mods + L"Aerosine\\workshop\\themes\\" + util::toWide(r.id) + L"\\");
        } else {
            for (const std::string& d : ownFolders(r.files)) {
                const std::wstring dir = mods + util::toWide(d) + L"\\";
                if (data) rmtree(dir);
                else removeEmptyDirs(dir);
            }
        }
    };
    t->done = [r] {
        finishJob();
        g_installed.erase(r.id);
        g_autoFlags.erase(r.id);
        g_reloadPending.erase(r.id);
        saveInstalled();
        if (r.type == "theme") ui::reloadThemes();
        else if (!stagePendingActionsForRemove(r))
            util::notify("Workshop: couldn't save pending restore actions for %s (ViceHook.log)", r.name.empty() ? r.id.c_str() : r.name.c_str());
        util::log("workshop: %s removed", r.id.c_str());
        util::notify("Workshop: %s removed", r.name.empty() ? r.id.c_str() : r.name.c_str());
        if (ui::currentMenu() == g_item) ui::refresh();
        else ui::refresh();
    };
    post(t);
}

// ---- the queue -------------------------------------------------------------------------------------------------------
void queue(const Job& j) {
    if (j.op != Op::Refresh && busyWith(j.id)) return;
    if (j.op == Op::Refresh) {
        if (g_busy && g_current.op == Op::Refresh) return;
        for (const Job& q : g_jobs)
            if (q.op == Op::Refresh) return;
    }
    g_jobs.push_back(j);
}
void runQueue() {
    if (g_busy || g_jobs.empty()) return;
    g_current = g_jobs.front();
    g_jobs.pop_front();
    g_busy = true;
    switch (g_current.op) {
    case Op::Refresh: beginRefresh(g_current); break;
    case Op::Install:
    case Op::Preview:
    case Op::Adopt: beginInstall(g_current); break;
    case Op::Remove: beginRemove(g_current); break;
    }
}
void refreshNow(bool quiet) {
    Job j;
    j.op = Op::Refresh;
    j.quiet = quiet;
    queue(j);
}

// =======================================================================================================================
//  the preview
// =======================================================================================================================
std::string firstIni(const std::wstring& dir) {
    std::error_code ec;
    std::vector<std::string> inis;
    for (fs::directory_iterator d(P(dir), ec), end; !ec && d != end; d.increment(ec)) {
        if (!d->is_regular_file(ec)) continue;
        const std::string n = d->path().filename().u8string();
        if (extOf(n) == ".ini") inis.push_back(n);
    }
    std::sort(inis.begin(), inis.end());
    // 0.13.5: a folder theme's own file is theme.ini (the others may be what it imports)
    for (const std::string& n : inis) if (util::lower(n) == "theme.ini") return n;
    return inis.empty() ? std::string() : inis.front();
}
void startPreviewTheme(const Item& it) {
    if (!g_preview.on) {
        g_preview.prevAccent = ui::settings.accent;
        g_preview.prevFile = ui::themeFile(ui::settings.accent);
    }
    g_preview.on = true;
    g_preview.id = it.id;
    ui::reloadThemes();
    const std::string ini = firstIni(wsDir() + L"preview\\" + W(it.id) + L"\\");
    g_preview.file = "wsp:" + it.id + "/" + ini;
    const int idx = ui::themeByFile(g_preview.file);
    if (idx >= 0) ui::settings.accent = idx;
    util::toast("Previewing %s: leave this page to go back", it.name.c_str());
}
void endPreview(bool restore) {
    if (!g_preview.on) return;
    const std::string id = g_preview.id;
    g_preview.on = false;
    ui::reloadThemes();  // the preview theme leaves the list
    if (restore) {
        const int idx = g_preview.prevFile.empty() ? g_preview.prevAccent : ui::themeByFile(g_preview.prevFile);
        ui::settings.accent = std::max(0, std::min(idx < 0 ? 0 : idx, ui::themeCount() - 1));
    }
    settingsm::save();
    auto t = std::make_shared<Task>();
    const std::wstring dir = wsDir() + L"preview\\" + W(id) + L"\\";
    t->work = [dir] { rmtree(dir); };
    post(t);
}

// =======================================================================================================================
//  pictures
// =======================================================================================================================
std::wstring picPath(const std::string& sha) { return wsDir() + L"cache\\thumbs\\" + W(sha) + L".png"; }
void fetchPic(const std::string& sha) {
    Pic& state = g_pics[sha];
    if (state != Pic::Unknown) return;
    if (exists(picPath(sha))) {
        state = Pic::Ready;
        return;
    }
    state = Pic::Fetching;
    net::Request r;
    if (!request("thumbs/" + sha + ".png", &r)) {
        state = Pic::Failed;
        return;
    }
    r.maxBytes = kThumbMax;
    r.purpose = "workshop picture";
    r.accept = "image/png";
    r.saveTo = picPath(sha) + L".dl";
    auto ok = std::make_shared<bool>(false);
    auto t = std::make_shared<Task>();
    t->low = true;
    t->work = [r, sha, ok] {
        mkdirs(parentOf(r.saveTo));
        net::Answer a;
        if (net::fetch(r, &a) && a.status == 200 && wcrypto::hex(a.sha256, 32) == sha)
            *ok = MoveFileExW(r.saveTo.c_str(), picPath(sha).c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
        DeleteFileW(r.saveTo.c_str());
    };
    t->done = [sha, ok] { g_pics[sha] = *ok ? Pic::Ready : Pic::Failed; };
    post(t);
}
// The picture cache kept under its size: the oldest pictures go first.
void trimPictures() {
    auto t = std::make_shared<Task>();
    t->low = true;
    const std::wstring dir = wsDir() + L"cache\\thumbs\\";
    const uint64_t cap = uint64_t(std::max(5, g_cfg.thumbMb)) << 20;
    t->work = [dir, cap] {
        std::error_code ec;
        struct E { fs::path p; uint64_t size; fs::file_time_type at; };
        std::vector<E> all;
        uint64_t total = 0;
        for (fs::directory_iterator d(P(dir), ec), end; !ec && d != end; d.increment(ec)) {
            if (!d->is_regular_file(ec)) continue;
            E e{d->path(), uint64_t(d->file_size(ec)), d->last_write_time(ec)};
            total += e.size;
            all.push_back(e);
        }
        std::sort(all.begin(), all.end(), [](const E& a, const E& b) { return a.at < b.at; });
        for (const E& e : all) {
            if (total <= cap) break;
            if (fs::remove(e.p, ec)) total -= e.size;
        }
    };
    post(t);
}
bool cardFill(const std::string& id, ui::Card* c) {
    const Item* it = findItem(id);
    const Record* r = findRecord(id);
    if (!it && !r) return false;
    c->aspect = 16.f / 9.f;
    c->title = it ? it->name : (r->name.empty() ? id : r->name);  // the item's name, also on its own page's rows
    c->tags.push_back(i18n::tr(it ? (it->addon() ? "Addon" : "Theme") : (r->type == "addon" ? "Addon" : "Theme")));
    if (it) {
        c->tags.push_back("v" + it->version);
        if (!it->author.empty()) c->tags.push_back(it->author);
    }
    if (!ui::settings.pictures) return true;
    if (!it || it->thumb.empty()) {
        c->note = i18n::tr("No picture");
        return true;
    }
    fetchPic(it->thumb);
    switch (g_pics[it->thumb]) {
    case Pic::Ready: {
        auto tex = g_picTex.find(it->thumb);
        if (tex == g_picTex.end()) tex = g_picTex.emplace(it->thumb, createTexture(util::toUtf8(picPath(it->thumb)).c_str())).first;
        c->tex = tex->second;
        if (c->tex < 0) c->note = i18n::tr("The picture couldn't be shown");
        break;
    }
    case Pic::Failed: c->note = i18n::tr("The picture couldn't be downloaded"); break;
    default: c->loading = true; break;
    }
    return true;
}

// =======================================================================================================================
//  housekeeping at the start
// =======================================================================================================================
// Leftovers of earlier sessions: downloads cut off, previews, and the old files an install or removal kept aside
// (a loaded addon's): deleted now that nothing holds them.
void cleanup() {
    auto t = std::make_shared<Task>();
    const std::wstring ws = wsDir(), mods = modsDir();
    std::vector<std::wstring> dirs{mods, ws + L"themes\\"};
    for (const auto& kv : g_installed)
        if (kv.second.type == "addon") dirs.push_back(util::dataDir() + L"addons\\" + W(kv.first) + L"\\");
    t->work = [ws, dirs] {
        rmtree(ws + L"staging\\");
        rmtree(ws + L"preview\\");
        for (const std::wstring& d : dirs) {
            std::error_code ec;
            const bool deep = d.size() > ws.size() && d.compare(0, ws.size(), ws) == 0;  // the themes: every level
            auto visit = [&](const fs::path& p) {
                const std::string n = util::lower(p.filename().u8string());
                if (n.find(".kwold") != std::string::npos || n.find(".kwdel") != std::string::npos) fs::remove(p, ec);
            };
            if (deep) {
                for (fs::recursive_directory_iterator it(P(d), ec), end; !ec && it != end; it.increment(ec))
                    if (it->is_regular_file(ec)) visit(it->path());
            } else {
                for (fs::directory_iterator it(P(d), ec), end; !ec && it != end; it.increment(ec))
                    if (it->is_regular_file(ec)) visit(it->path());
            }
        }
    };
    post(t);
}

// =======================================================================================================================
//  the pages
// =======================================================================================================================
const char* const kSorts[] = {"Popular", "Newest", "Recently Updated", "Name"};
std::vector<const Item*> listed(const std::string& type, const std::string& query, const std::string& tag) {
    std::vector<const Item*> v;
    const std::vector<std::string> words = searchtext::terms(searchtext::fold(util::trim(query)));
    for (const Item& it : g_cat.items) {
        if (!type.empty() && it.type != type) continue;
        if (it.addon() && !g_cfg.showAddons) continue;
        if (!tag.empty() && std::find(it.tags.begin(), it.tags.end(), tag) == it.tags.end()) continue;
        if (!words.empty()) {
            std::string hay = searchtext::fold(it.name + " " + it.author + " " + it.summary + " " + it.id);
            for (const std::string& t : it.tags) hay += " " + searchtext::fold(t);
            bool all = true;
            for (const std::string& w : words)
                if (hay.find(w) == std::string::npos) all = false;
            if (!all) continue;
        }
        v.push_back(&it);
    }
    std::sort(v.begin(), v.end(), [](const Item* a, const Item* b) {
        switch (g_sort) {
        case 0: if (a->downloads != b->downloads) return a->downloads > b->downloads; break;
        case 1: if (a->created != b->created) return a->created > b->created; break;
        case 2: if (a->updated != b->updated) return a->updated > b->updated; break;
        default: break;
        }
        return util::lower(a->name) < util::lower(b->name);
    });
    return v;
}
std::string rowState(const std::string& id) {
    if (busyWith(id)) return g_busy && g_current.id == id ? progressText() : i18n::tr("Waiting");
    const Record* r = findRecord(id);
    if (!r) return manualCopy(id) ? i18n::tr("Installed by hand") : std::string();
    if (revokedFor(id, r->version)) return i18n::tr("Taken off the Workshop");
    if (hasUpdate(*r)) return i18n::tr("Update");
    if (g_reloadPending.count(id)) return i18n::tr("Reload to start");
    return i18n::tr("Installed");
}
void itemRow(ui::Menu& m, const Item& it) {
    const std::string id = it.id;
    std::string desc = it.summary.empty() ? it.description : it.summary;
    if (!it.author.empty()) desc += (desc.empty() ? "" : " ") + util::fmt(i18n::tr("By %s.").c_str(), it.author.c_str());
    m.link(it.name, g_item, desc, [id] { g_itemId = id; }).val([id] { return rowState(id); }).thing("workshop", id);
}
void addCatalogState(ui::Menu& m) {
    if (g_cat.loaded) return;
    if (g_busy && g_current.op == Op::Refresh)
        m.info("Loading the Workshop...", "Asking kerosene.gg for the list of themes and addons.", [] { return progressText(); });
    else
        m.info("The Workshop's list isn't here yet", "Check for New Items asks kerosene.gg for it.", [] { return g_catState; })
            .action("Check for New Items", "Asks kerosene.gg for the list of themes and addons.", [] { refreshNow(false); });
}

void reloadPlugins();

void buildMainPage(ui::Menu& m) {
    if (!g_cfg.consent) {
        m.info("Themes and Addons from kerosene.gg", "The Workshop lists themes and addons people made for Aerosine, and "
               "installs, updates and removes them for you, right here in the menu.")
            .info("What It Sends", "Nothing about you. It asks kerosene.gg for the list and downloads only what you pick. "
                  "Every file is checked against the signed list before it's used, so a file that was changed on the way "
                  "is never installed.")
            .info("Addons Are Code", "Themes only change how the menu looks. Addons run inside the game like any plugin: "
                  "each version on the Workshop is scanned and read before it's listed, but install only what you trust.")
            .action("Turn On the Workshop", "Lets the Workshop reach kerosene.gg from now on. Settings > Advanced > Workshop "
                    "turns it off again.", [] {
                g_cfg.consent = true;
                g_cfg.enabled = true;
                settingsm::save();
                loadCache();
                refreshNow(false);
                ui::refresh();
            })
            .action("No Thanks", "Nothing is downloaded. You can come back any time.", [] { ui::pop(); });
        return;
    }
    if (!g_cfg.enabled) {
        m.info("The Workshop Is Off", "It doesn't reach kerosene.gg while it's off. Installed themes and addons still work.")
            .action("Turn It On", "Lets the Workshop reach kerosene.gg again.", [] {
                g_cfg.enabled = true;
                settingsm::save();
                loadCache();
                refreshNow(false);
                ui::refresh();
            });
        return;
    }
    addCatalogState(m);
    if (g_busy && g_current.op != Op::Refresh)
        m.info("Working", "What the Workshop is doing now.", [] { return displayName(g_current.id) + ": " + progressText(); })
            .action("Cancel", "Stops the download. Nothing is changed until every file is in.", [] { g_cancel = true; });
    if (!g_reloadPending.empty() && ui::vhReloadable())
        m.action("Reload Plugins to Finish", "Addons installed or updated this session start when ViceHook reloads its "
                 "plugins (Aerosine too: the menu closes for a moment).", [] { reloadPlugins(); })
            .val([] { return util::fmt("%zu", g_reloadPending.size()); });
    if (g_cat.loaded) {
        m.link("Themes", g_browse, "New looks for the menu: colours, banners, backgrounds.", [] {
             g_browseType = "theme";
             g_query.clear();
             g_tag = 0;
         })
            .val([] { return util::fmt("%zu", listed("theme", "", "").size()); });
        if (g_cfg.showAddons)
            m.link("Addons", g_browse, "New pages and features for Aerosine, from other people's plugins.", [] {
                 g_browseType = "addon";
                 g_query.clear();
                 g_tag = 0;
             })
                .val([] { return util::fmt("%zu", listed("addon", "", "").size()); });
        m.action("Search the Workshop...", "Find themes and addons by name, author or tag.", [] {
            ui::textInput("Search the Workshop:", g_query, [](const std::string& s) {
                g_query = util::trim(s);
                g_browseType.clear();
                g_tag = 0;
                ui::push(g_browse);
            });
        });
    }
    m.link("Installed", g_installedM, "What the Workshop installed: use, update or remove it.")
        .val([] { return util::fmt("%zu", g_installed.size()); })
        .link("Updates", g_updatesM, "Newer versions of what you have.")
        .val([] { const int n = updateCount(); return n ? util::fmt("%d", n) : std::string(); });
    if (g_cat.loaded) {
        bool header = false;
        for (const Item& it : g_cat.items) {
            if (!it.featured || (it.addon() && !g_cfg.showAddons)) continue;
            if (!header) m.info("Featured", "Picked by the Aerosine team.");
            header = true;
            itemRow(m, it);
        }
    }
    m.action("Check for New Items", "Asks kerosene.gg for the latest list now (it also checks when the game starts).", [] {
         refreshNow(false);
         util::notify("Workshop: checking...");
     })
        .val([] {
            if (g_busy && g_current.op == Op::Refresh) return i18n::tr("checking...");
            if (!g_catState.empty()) return g_catState;
            if (g_checkedAt >= 0) return ago(util::now() - g_checkedAt);
            return g_cat.loaded ? i18n::tr("saved list") : std::string();
        })
        .link("Workshop Settings", g_settingsM, "Automatic updates, addons on or off, the picture cache.");
}

void buildBrowsePage(ui::Menu& m) {
    m.title = g_browseType == "theme" ? "Themes" : g_browseType == "addon" ? "Addons" : "Search the Workshop";
    addCatalogState(m);
    if (!g_cat.loaded) return;
    std::vector<std::string> sorts(kSorts, kSorts + 4);
    m.list("Sort By", &g_sort, sorts, "Popular: most downloaded first. Newest: newest items first. Recently Updated: latest "
           "versions first.", [] { ui::refresh(); })
        .noSave();
    // Tags of what's listed here.
    std::vector<std::string> tags;
    for (const Item* it : listed(g_browseType, g_query, ""))
        for (const std::string& t : it->tags)
            if (std::find(tags.begin(), tags.end(), t) == tags.end()) tags.push_back(t);
    std::sort(tags.begin(), tags.end(), [](const std::string& a, const std::string& b) { return util::lower(a) < util::lower(b); });
    g_tagOpts.assign(1, "All");
    g_tagOpts.insert(g_tagOpts.end(), tags.begin(), tags.end());
    if (g_tag >= int(g_tagOpts.size())) g_tag = 0;
    if (tags.size() > 0)
        m.list("Tag", &g_tag, g_tagOpts, "Only what has this tag.", [] { ui::refresh(); }).noSave();
    m.action(g_query.empty() ? "Search..." : util::fmt("Search: %s", g_query.c_str()), "Find by name, author or tag. Empty: everything.", [] {
        ui::textInput("Search the Workshop:", g_query, [](const std::string& s) {
            g_query = util::trim(s);
            ui::refresh();
        });
    });
    const std::vector<const Item*> v = listed(g_browseType, g_query, g_tag > 0 ? g_tagOpts[size_t(g_tag)] : "");
    if (v.empty()) m.info("Nothing Here Yet", g_query.empty() ? "Nothing of this kind is on the Workshop yet." : "Nothing matches that search.");
    for (const Item* it : v) itemRow(m, *it);
}

// ViceHook's reload, once nothing is being written (a reload in the middle of an install would cut it short).
void reloadPlugins() {
    if (g_busy || !g_jobs.empty()) return util::notify("Workshop: wait until it's done, then reload");
    if (!ui::vhReload()) util::notify("Press ViceHook's reload key (Insert unless you changed it)");
}

void install(const std::string& id, Op op = Op::Install) {
    Job j;
    j.op = op;
    j.id = id;
    queue(j);
    ui::refresh();
}

// (addon API 1.3) What installing an addon brings with it: what it needs (its KEROSENE_ADDON_REQUIRES lines without "?"
// or "!") that isn't here and the Workshop lists, and what those need, once each. Kerosene starts them in order.
std::vector<const Item*> alsoNeeded(const Item& root) {
    std::vector<const Item*> out, todo{&root};
    std::set<std::string> seen{root.addonIdOrId()};
    while (!todo.empty()) {
        const Item* cur = todo.back();
        todo.pop_back();
        for (const Needed& n : neededBy(*cur)) {
            if (n.kind || n.id == "kerosene" || !seen.insert(n.id).second || haveAddon(n.id)) continue;
            const Item* d = findAddon(n.id);
            if (!d || !compatible(*d) || revokedFor(d->id, d->version) || busyWith(d->id)) continue;
            out.push_back(d);
            todo.push_back(d);
        }
    }
    return out;
}
void installWithNeeds(const std::string& id) {
    install(id);
    const Item* it = findItem(id);
    if (!it || !it->addon()) return;
    std::string names;
    for (const Item* d : alsoNeeded(*it)) {
        install(d->id);
        names += (names.empty() ? "" : ", ") + d->name;
    }
    if (!names.empty()) util::notify("Workshop: installing %s too (%s needs it)", names.c_str(), it->name.c_str());
}
// The item page's Needs row: each line, and whether it's here.
std::string needsText(const Item& it, int* toInstall, int* unavailable) {
    std::string list;
    *toInstall = *unavailable = 0;
    for (const Needed& n : neededBy(it)) {
        const Item* d = n.id == "kerosene" ? nullptr : findAddon(n.id);
        const bool have = n.id != "kerosene" && haveAddon(n.id);
        std::string state;
        if (n.id == "kerosene") state = util::fmt(i18n::tr("this is %s").c_str(), KEROSENE_VERSION_STRING);
        else if (n.kind == '!') state = have ? i18n::tr("can't run beside it, and you have it") : i18n::tr("can't run beside it");
        else if (have) state = i18n::tr(n.kind == '?' ? "optional, you have it" : "you have it");
        else if (n.kind == '?') state = i18n::tr(d ? "optional, on the Workshop" : "optional, not installed");
        else if (d) state = util::fmt(i18n::tr("%s, installed with it").c_str(), d->name.c_str()), ++*toInstall;
        else state = i18n::tr("not on the Workshop: get it elsewhere"), ++*unavailable;
        list += (list.empty() ? "" : "\n") + n.line + ": " + state;
    }
    return list;
}

void buildItemPage(ui::Menu& m) {
    const std::string id = g_itemId;
    const Item* it = findItem(id);
    const Record* rec = findRecord(id);
    std::string manualFile;
    const bool byHand = manualCopy(id, &manualFile);
    if (!it && !rec) {
        m.info("Not on the Workshop", "This item isn't in the Workshop's list (yet, or any more).");
        return;
    }
    m.title = it ? it->name : (rec->name.empty() ? id : rec->name);
    const bool addon = it ? it->addon() : rec->type == "addon";
    std::string why;
    const bool ok = !it || compatible(*it, &why);
    const Revoked* rv = it ? revokedFor(id, it->version) : nullptr;
    const Revoked* rvInstalled = rec ? revokedFor(id, rec->version) : nullptr;

    const size_t first = m.items.size();
    // What you can do, first.
    if (busyWith(id)) {
        m.info(g_busy && g_current.id == id ? "Working" : "Waiting", "This item is being installed, updated or removed.",
               [] { return progressText(); })
            .action("Cancel", "Stops the download. Nothing is changed until every file is in.", [] { g_cancel = true; });
    } else if (rvInstalled) {
        m.info("Taken off the Workshop", util::fmt(i18n::tr("The version you have was taken off the Workshop: %s. Removing it is "
                                                           "recommended.").c_str(), rvInstalled->reason.c_str()))
            .na();
    } else if (it && !ok) {
        m.info(why, "This item needs a newer Aerosine than this one: update Aerosine first (update.bat).").na();
    } else if (it && rv && !rec) {
        m.info("Taken off the Workshop", rv->reason).na();
    } else if (byHand) {
        m.info("Installed by Hand", util::fmt(i18n::tr("You put %s in the mods folder yourself (%s).").c_str(), it->name.c_str(),
                                              manualFile.c_str()))
            .action("Let the Workshop Manage It", "The Workshop takes it over: from now on it updates and removes it. Its "
                    "files are replaced by the Workshop's copies of the latest version; settings files you changed are kept.", [id] {
                if (!armed("adopt:" + id)) return util::notify("Press again to let the Workshop manage it");
                install(id, Op::Adopt);
            });
    } else if (!rec && it) {
        m.action("Install", addon ? "Downloads it, checks every file, and puts it next to Aerosine.asi. It starts at the "
                                    "next plugin reload."
                                  : "Downloads it, checks every file, and adds it to Settings > Appearance > Theme.",
                 [id, addon] {
                     if (addon && !g_addonWarned) {
                         if (!armed("install:" + id))
                             return util::notify("Addons run inside the game like any plugin: install only what you trust. Press again to install");
                         g_addonWarned = true;
                     }
                     installWithNeeds(id);  // (addon API 1.3) and what it needs
                 })
            .val([id] { const Item* i = findItem(id); return i ? sizeText(i->size) : std::string(); });
        if (!addon) {
            if (g_preview.on && g_preview.id == id)
                m.action("Stop the Preview", "Back to the theme you had.", [] { endPreview(true); ui::refresh(); });
            else
                m.action("Preview", "Wears it while this page is open, without installing it. Leave the page and your own "
                         "theme comes back.", [id] { install(id, Op::Preview); });
        }
    } else if (rec) {
        if (it && hasUpdate(*rec))
            m.action(util::fmt(i18n::tr("Update to %s").c_str(), it->version.c_str()), "Downloads only the files that changed "
                     "(and installs any addon the new version needs that you don't have).",
                     [id] { installWithNeeds(id); })
                .val([id] { const Record* r = findRecord(id); return r ? "v" + r->version : std::string(); });
        if (!addon) {
            m.action("Use This Theme", "Wears it now (Settings > Appearance > Theme has it too).", [id] {
                for (const ThemeDir& d : themeDirs())
                    if (d.key == "ws:" + id) {
                        const int idx = ui::themeByFile(d.key + "/" + firstIni(d.dir));
                        if (idx >= 0) {
                            ui::settings.accent = idx;
                            settingsm::save();
                            return util::notify("Theme: %s", displayName(id).c_str());
                        }
                    }
                util::notify("Workshop: that theme's files are missing: Reinstall puts them back");
            });
        } else if (g_reloadPending.count(id)) {
            if (ui::vhReloadable())
                m.action("Reload Plugins Now", "Starts the new version: ViceHook reloads every plugin (the menu closes for a "
                         "moment).", [] { reloadPlugins(); });
            else
                m.info("Reload to Start It", "Press ViceHook's reload key (Insert unless you changed it).");
        }
    }

    // About it.
    if (it) {
        if (!madeForThis(*it))
            m.info("Made for Another Download", util::fmt(i18n::tr("Its author made it for Aerosine's %s download; you run %s. It may "
                                                                  "not work here.").c_str(),
                                                    it->targets[0] == "larp" ? "larp" : "VIctory / darner", ui::layerName()))
                .na();
        m.info("About", it->description.empty() ? it->summary : it->description);
        if (addon && !it->reqs.empty()) {  // (addon API 1.3) what it needs, and whether it's here
            int add = 0, missing = 0;
            const std::string list = needsText(*it, &add, &missing);
            m.info("Needs", list, [id] {
                const Item* i = findItem(id);
                int a = 0, mi = 0;
                if (i) needsText(*i, &a, &mi);
                return mi ? util::fmt(i18n::tr("%d not on the Workshop").c_str(), mi) : a ? util::fmt(i18n::tr("%d installed with it").c_str(), a)
                                                                                           : i18n::tr("all here");
            });
            (void)add, (void)missing;
        }
        if (!it->author.empty()) m.info("By", "Who made it.", [a = it->author] { return a; });
        m.info("Version", "The latest on the Workshop, and the one you have.", [id] {
            const Item* i = findItem(id);
            const Record* r = findRecord(id);
            std::string s = i ? "v" + i->version : std::string();
            if (r && (!i || r->version != i->version)) s += util::fmt(i18n::tr(" (you have v%s)").c_str(), r->version.c_str());
            return s;
        });
        if (!it->changelog.empty()) m.info("What's New", it->changelog);
        m.info("Size", "The download.", [n = it->size] { return sizeText(n); });
        if (!it->updated.empty()) m.info("Updated", "When this version was published.", [u = it->updated] { return u; });
        m.info("Downloads", "How many times it was downloaded.", [n = it->downloads] { return util::fmt("%llu", (unsigned long long)n); });
        std::string checks;
        if (!it->scanned.empty()) checks += util::fmt(i18n::tr("Scanned %s").c_str(), it->scanned.c_str());
        if (it->reviewed) checks += (checks.empty() ? "" : " · ") + i18n::tr("Checked by the team");
        if (!it->source.empty()) checks += (checks.empty() ? "" : " · ") + i18n::tr("Open source");
        if (checks.empty()) checks = i18n::tr("Checked");
        m.info("Checks", addon ? "Scanned: every file checked by dozens of antivirus engines (VirusTotal). Checked by the "
                                 "team: the Aerosine team tried this version before it was listed. Open source: its code "
                                 "is public (Source, below)."
                               : "Scanned: every file checked by dozens of antivirus engines (VirusTotal). Checked by the "
                                 "team: the Aerosine team looked at this version before it was listed.",
               [checks] { return checks; });
        if (!it->source.empty()) m.info("Source", "Where its code is.", [u = it->source] { return u; });
        if (!it->homepage.empty()) m.info("Homepage", "The author's page for it.", [u = it->homepage] { return u; });
        std::string page = it->page.empty() ? "kerosene.gg/workshop/" : it->page;
        if (page.compare(0, 8, "https://") == 0) page.erase(0, 8);
        m.info("On kerosene.gg", "Its page: pictures, every version, and Report if something's wrong with it.", [page] { return page; });
        if (addon)
            m.info("Native Code", "An addon runs inside the game like any plugin in your mods folder. Aerosine catches an "
                   "addon that crashes and switches it off, but can't stop one that sets out to do harm.");
    }
    if (rec) {
        g_autoFlags.emplace(id, rec->autoUpdate);
        m.toggle("Auto-Update", &g_autoFlags[id], addon ? "Updates it when the game starts, if Workshop Settings > Auto-Update "
                                                          "Addons is on too."
                                                        : "Updates it when the game starts, if Workshop Settings > Auto-Update "
                                                          "Themes is on too.",
                 [] { saveInstalled(); })
            .noSave();
        if (!busyWith(id)) {
            m.action("Remove", addon ? "Switches it off and deletes it. Its settings stay (in Aerosine\\addons), so a reinstall "
                                       "finds them."
                                     : "Deletes it. If you're wearing it, the menu goes back to a built-in theme.",
                     [id] {
                         if (!armed("remove:" + id)) return util::notify("Press Remove again to confirm");
                         Job j;
                         j.op = Op::Remove;
                         j.id = id;
                         queue(j);
                         ui::refresh();
                     });
            if (addon)
                m.action("Remove With Its Settings", "Deletes it and everything it saved (its folder in Aerosine\\addons).", [id] {
                    if (!armed("removeall:" + id)) return util::notify("Press again to remove it and its settings");
                    Job j;
                    j.op = Op::Remove;
                    j.id = id;
                    j.removeData = true;
                    queue(j);
                    ui::refresh();
                });
            if (it && !hasUpdate(*rec) && ok && !rv)
                m.action("Reinstall", "Downloads it again and puts back any file that went missing or was changed.", [id] {
                    if (Record* r = &g_installed[id]) for (File& f : r->files) f.sha.clear();  // every file fetched again
                    install(id);
                });
        }
        m.info("Installed", "When it was installed or last updated.", [id] { const Record* r = findRecord(id); return r ? r->when : std::string(); });
    }
    // Its picture stays beside the menu on every row of its page (and = puts the item on Favorites from any of them).
    if (it) {
        auto thing = std::make_shared<const ui::Thing>(ui::Thing{"workshop", id});
        for (size_t i = first; i < m.items.size(); ++i) m.items[i].thing = thing;
    }
}

void buildInstalledPage(ui::Menu& m) {
    if (g_installed.empty()) m.info("Nothing Installed Yet", "Themes and addons you install from the Workshop show here.");
    for (const auto& kv : g_installed) {
        const std::string id = kv.first;
        const Record& r = kv.second;
        const Item* it = findItem(id);
        m.link(displayName(id), g_item, util::fmt(i18n::tr("%s %s, installed %s.").c_str(), i18n::tr(r.type == "addon" ? "Addon" : "Theme").c_str(),
                                                  ("v" + r.version).c_str(), r.when.c_str()),
               [id] { g_itemId = id; })
            .val([id] { return rowState(id); });
        if (it) m.thing("workshop", id);
    }
    bool header = false;
    for (const Item& it : g_cat.items) {
        std::string file;
        if (!manualCopy(it.id, &file)) continue;
        if (!header) m.info("Installed by Hand", "Addons on the Workshop that you put in the mods folder yourself: open one "
                            "to let the Workshop manage it.");
        header = true;
        const std::string id = it.id;
        m.link(it.name, g_item, util::fmt(i18n::tr("%s, put there by hand.").c_str(), file.c_str()), [id] { g_itemId = id; })
            .val([] { return i18n::tr("by hand"); })
            .thing("workshop", id);
    }
}

void buildUpdatesPage(ui::Menu& m) {
    std::vector<std::string> ids;
    for (const auto& kv : g_installed)
        if (hasUpdate(kv.second) && !revokedFor(kv.first, findItem(kv.first)->version)) ids.push_back(kv.first);
    if (ids.empty()) {
        m.info("Everything Is Up to Date", "Check for New Items on the Workshop page asks kerosene.gg again.");
        return;
    }
    m.action(util::fmt(i18n::tr("Update All (%zu)").c_str(), ids.size()), "Updates everything listed here, one after another.", [ids] {
        for (const std::string& id : ids) install(id);
    });
    for (const std::string& id : ids) {
        const Item* it = findItem(id);
        m.link(it->name, g_item, util::fmt(i18n::tr("v%s is out (you have v%s).").c_str(), it->version.c_str(), g_installed[id].version.c_str()),
               [id] { g_itemId = id; })
            .val([id] { return rowState(id); })
            .thing("workshop", id);
    }
}

void buildSettingsPage(ui::Menu& m) {
    auto persist = [] { settingsm::save(); };
    m.toggle("Workshop", &g_cfg.enabled, "Off: the Workshop doesn't reach kerosene.gg at all. Installed themes and addons "
             "keep working.", [] {
         if (g_cfg.enabled) g_cfg.consent = true;
         settingsm::save();
     })
        .noSave()
        .toggle("Check at Start", &g_cfg.checkStart, "A few seconds after the game starts, asks kerosene.gg what's new (one "
                "small request; usually nothing to download).", persist)
        .noSave()
        .toggle("Auto-Update Themes", &g_cfg.autoThemes, "Installs new versions of your themes by themselves at the start.", persist)
        .noSave()
        .toggle("Auto-Update Addons", &g_cfg.autoAddons, "Installs new versions of your addons by themselves at the start "
                "(they start at the next plugin reload). Off: Updates lists them for you to install.", persist)
        .noSave()
        .toggle("Show Addons", &g_cfg.showAddons, "Off: the Workshop lists themes only.", persist)
        .noSave()
        .integer("Picture Cache", &g_cfg.thumbMb, 5, 500, 5, "%d MB", "How much room the Workshop's pictures may take on disk.", [] {
            settingsm::save();
            trimPictures();
        })
        .noSave()
        .action("Clear Cache", "Deletes the saved list and the pictures. Nothing installed is touched.", [] {
            auto t = std::make_shared<Task>();
            const std::wstring dir = wsDir() + L"cache\\";
            t->work = [dir] { rmtree(dir); };
            t->done = [] {
                g_pics.clear();
                util::notify("Workshop: cache cleared");
            };
            post(t);
        })
        .info("Catalog", "The list this Aerosine has: its number (it only ever goes up) and how many items it holds.", [] {
            return g_cat.loaded ? util::fmt("#%llu, %zu items", (unsigned long long)g_cat.sequence, g_cat.items.size()) : std::string("-");
        })
        .info("Server", "Where the Workshop's files come from (workshop_url in settings.ini; kerosene.gg only).", [] { return g_cfg.url; })
        .info("Trusted Keys", "How many Workshop signing keys this Aerosine trusts. 0: a developer build, which can't use "
              "the Workshop.", [] { return util::fmt("%zu", trustedKeys().size()); });
}

// The Favorites kind and the Search All source: Workshop items by name.
void registerOthers() {
    favorites::addKind("workshop", "Workshop", "Your favorite Workshop themes and addons: Enter opens one.", [](ui::Menu& m, const std::string& id) {
        const Item* it = findItem(id);
        if (!it) return false;
        itemRow(m, *it);
        return true;
    });
    search::addSource("Workshop", [](ui::Menu& m, const std::string& q) {
        if (!g_cfg.consent || !g_cat.loaded || util::trim(q).size() < 2) return;
        for (const Item* it : listed("", q, "")) itemRow(m, *it);
    }, [](const std::string& q) {
        g_query = util::trim(q);
        g_browseType.clear();
        g_tag = 0;
        ui::push(g_browse);
    });
    ui::cardFor("workshop", cardFill);
}
}  // namespace

// =======================================================================================================================
//  the module's calls
// =======================================================================================================================
int buildMenu() {
    loadInstalled();
    g_main = ui::create("Workshop", nullptr);
    g_browse = ui::create("Themes", nullptr);
    g_item = ui::create("Workshop Item", nullptr);
    g_installedM = ui::create("Installed", nullptr);
    g_updatesM = ui::create("Updates", nullptr);
    g_settingsM = ui::create("Workshop Settings", nullptr);
    for (int id : {g_main, g_browse, g_item, g_installedM, g_updatesM, g_settingsM}) ui::get(id).remember = false;
    ui::get(g_main).rebuild = buildMainPage;
    ui::get(g_browse).rebuild = buildBrowsePage;
    ui::get(g_item).rebuild = buildItemPage;
    ui::get(g_installedM).rebuild = buildInstalledPage;
    ui::get(g_updatesM).rebuild = buildUpdatesPage;
    ui::get(g_settingsM).rebuild = buildSettingsPage;
    registerOthers();
    return g_main;
}
int settingsMenu() { return g_settingsM; }

void tick(double now) {
    if (g_startAt < 0) {
        g_startAt = now;
        loadInstalled();
        if (exists(wsDir())) cleanup();
        if (g_cfg.consent && g_cfg.enabled) trimPictures();
    }
    // Turned on later (the first page, or Workshop Settings): the saved catalog is read then.
    if (g_cfg.consent && g_cfg.enabled && !g_cacheLoaded && !g_cacheLoading) loadCache();
    pump();
    // Opening the Workshop with an old list: ask again (a 304 most of the time).
    if (g_cfg.consent && g_cfg.enabled && g_cacheLoaded && ui::isOpen() && ui::currentMenu() == g_main && !g_busy && g_jobs.empty() &&
        (g_checkedAt < 0 ? g_startupChecked : now - g_checkedAt > kStale) && !g_catState.size()) {
        g_checkedAt = now;  // once per stale period, whatever the answer
        refreshNow(true);
    }
    if (!g_startupChecked && g_cfg.consent && g_cfg.enabled && g_cacheLoaded && now - g_startAt >= kStartDelay) {
        g_startupChecked = true;
        if (g_cfg.checkStart) {
            Job j;
            j.op = Op::Refresh;
            j.startup = true;
            j.quiet = true;
            queue(j);
        }
    }
    runQueue();
    // Automatic updates, said once when they're all done.
    if (!g_busy && g_jobs.empty() && (g_quietUpdated || g_quietFailed)) {
        if (g_quietUpdated) util::toast("Workshop: %d item%s updated", g_quietUpdated, i18n::plural(g_quietUpdated));
        if (g_quietFailed) util::notify("Workshop: %d update%s couldn't be installed (ViceHook.log says why)", g_quietFailed, i18n::plural(g_quietFailed));
        g_quietUpdated = g_quietFailed = 0;
    }
    // A preview lasts while its page is open.
    if (g_preview.on && !(g_busy && g_current.op == Op::Preview) &&
        (!ui::isOpen() || ui::currentMenu() != g_item || g_itemId != g_preview.id))
        endPreview(true);
}

int updateCount() {
    int n = 0;
    for (const auto& kv : g_installed)
        if (hasUpdate(kv.second)) ++n;
    return n;
}

void readSettings(const util::Ini& ini) {
    g_cfg.consent = ini.geti("workshop_consent", 0) != 0;
    g_cfg.enabled = ini.geti("workshop_enabled", 1) != 0;
    g_cfg.checkStart = ini.geti("workshop_check_start", 1) != 0;
    g_cfg.autoThemes = ini.geti("workshop_auto_themes", 1) != 0;
    g_cfg.autoAddons = ini.geti("workshop_auto_addons", 0) != 0;
    g_cfg.showAddons = ini.geti("workshop_show_addons", 1) != 0;
    g_cfg.thumbMb = std::clamp(ini.geti("workshop_picture_cache_mb", 50), 5, 500);
    g_cfg.sequence = strtoull(ini.get("workshop_sequence", "0").c_str(), nullptr, 10);
    const std::string url = util::trim(ini.get("workshop_url", kDefaultUrl));
    std::wstring h;
    std::string p;
    g_cfg.url = splitUrl(url, &h, &p) ? url : kDefaultUrl;
    if (g_cfg.url != url) util::log("workshop: workshop_url %s isn't a kerosene.gg https address; using %s", url.c_str(), kDefaultUrl);
    loadInstalled();
}
void writeSettings(util::Ini& ini) {
    ini.seti("workshop_consent", g_cfg.consent);
    ini.seti("workshop_enabled", g_cfg.enabled);
    ini.seti("workshop_check_start", g_cfg.checkStart);
    ini.seti("workshop_auto_themes", g_cfg.autoThemes);
    ini.seti("workshop_auto_addons", g_cfg.autoAddons);
    ini.seti("workshop_show_addons", g_cfg.showAddons);
    ini.seti("workshop_picture_cache_mb", g_cfg.thumbMb);
    ini.set("workshop_sequence", util::fmt("%llu", (unsigned long long)g_cfg.sequence));
    ini.set("workshop_url", g_cfg.url);
}

void shutdown() {
    g_stop = true;
    g_cancel = true;
#if defined(_WIN32)
    g_cv.notify_all();
#endif
}

std::vector<ThemeDir> themeDirs() {
    loadInstalled();
    std::vector<ThemeDir> out;
    for (const auto& kv : g_installed)
        if (kv.second.type == "theme")
            out.push_back(ThemeDir{"ws:" + kv.first, kv.second.name.empty() ? kv.first : kv.second.name,
                                   wsDir() + L"themes\\" + W(kv.first) + L"\\"});
    if (g_preview.on) {
        const Item* it = findItem(g_preview.id);
        out.push_back(ThemeDir{"wsp:" + g_preview.id, it ? it->name : g_preview.id, wsDir() + L"preview\\" + W(g_preview.id) + L"\\"});
    }
    return out;
}
std::wstring themeDirFor(const std::string& key) {
    for (const ThemeDir& d : themeDirs())
        if (d.key == key) return d.dir;
    return {};
}

std::string itemForFile(const std::string& asiFile) {
    const std::string f = util::lower(asiFile);
    if (f.empty()) return {};
    for (const auto& kv : g_installed)
        for (const File& x : kv.second.files)
            if (util::lower(x.path) == f) return kv.first;
    for (const Item& it : g_cat.items)
        if (it.addon())
            for (const File& x : it.files)
                if (util::lower(x.path) == f) return it.id;
    return {};
}
bool addonInfo(const std::string& asiFile, AddonInfo* out) {
    const std::string id = itemForFile(asiFile);
    if (id.empty()) return false;
    const Record* r = findRecord(id);
    const Item* it = findItem(id);
    if (!r && !it) return false;
    *out = AddonInfo{};
    out->fromWorkshop = r != nullptr;
    if (r) out->installed = r->version;
    if (it) out->latest = it->version;
    out->updateAvailable = r && hasUpdate(*r);
    out->updateStaged = g_reloadPending.count(id) > 0;
    out->revoked = r && revokedFor(id, r->version);
    return true;
}
bool active() { return g_cfg.consent && g_cfg.enabled; }
void openMain() {
    if (!ui::isOpen()) ui::open();
    ui::push(g_main);
}
// (API 1.3) An addon another one needs, by its addon id: is it in the catalog (its name and item there)?
bool lists(const std::string& addonId, std::string* name, std::string* item) {
    const Item* it = findAddon(addonId);
    if (!it) return false;
    if (name) *name = it->name;
    if (item) *item = it->id;
    return true;
}
bool openItem(const std::string& id) {
    if (!findItem(id) && !findRecord(id)) return false;
    g_itemId = id;
    if (!ui::isOpen()) ui::open();
    ui::push(g_item);
    return true;
}
std::string diagnosticSummary() {
    std::string out = util::fmt("  enabled=%s installed=%zu\n", active() ? "yes" : "no", g_installed.size());
    for (const auto& [id, r] : g_installed)
        out += util::fmt("  - %s (%s) v%s [%s]\n", r.id.c_str(), r.name.c_str(), r.version.c_str(), r.type.c_str());
    json::Value pending;
    if (!loadPendingActions(&pending)) {
        out += "  pending_launcher_actions=(unreadable pending-actions.json)\n";
        return out;
    }
    const auto& acts = pending.list("actions");
    if (!acts.empty()) {
        out += util::fmt("  pending_launcher_actions=%zu\n", acts.size());
        for (const json::Value& a : acts)
            out += util::fmt("    * %s [%s] patches=%zu tools=%zu prompts=%zu\n",
                             a.s("item_id").c_str(), a.s("action").c_str(),
                             a.list("game_patches").size(), a.list("external_tools").size(), a.list("setup_prompts").size());
    }
    return out;
}
}  // namespace workshop
