// Theme Studio (0.13.5): Settings > Appearance > Theme Studio.
//
// Your own theme, made and changed from the menu, live. Edit This Theme copies the theme you're wearing into a folder
// of its own (themes\My <name>\theme.ini, its pictures, fonts and sounds beside it) and puts the copy on; the original
// is never changed. Then every key a theme has is a row: colours open a Color page (hue, saturation, brightness,
// opacity, a typed code, the accents, recent colours), numbers are sliders in pixels as on a 1080p screen, pictures,
// fonts and sounds are lists of the files in the theme's folder. Quick Look has what most people want first; the
// pages after it go part by part, and Every Part has every property of every part of the menu.
//
// How it works: the Studio holds the theme's keys (flat: what it imports and its $variables filled in) and hands them
// to the theme engine (ui::themeOverride), which builds the look from them instead of the file, so a change shows on
// the next frame. The file is written a second after the last change, with only the keys the theme sets, grouped like
// the Studio's pages. Undo and Redo (also Ctrl+Z and Ctrl+Y on any Studio page) go back up to 50 changes; a held
// slider is one change. A theme the Studio made says so on its first line, and Edit This Theme changes it in place.
#include "kerosene.h"
#include "theme_delete.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <set>

namespace studio {
namespace {

constexpr const char* kMark = "# Made in Aerosine's Theme Studio";
using KV = std::vector<std::pair<std::string, std::string>>;

// ---- The theme being edited ------------------------------------------------------------------------------------------
struct Session {
    bool on = false;
    std::string file;              // "dir:<folder>/theme.ini"
    std::wstring dir, path;
    KV keys, start;                // now, and as it was when the Studio opened it (Reset, Revert All Changes)
    std::vector<KV> undo, redo;
    std::string lastId;            // the key the last change set, and when: a held slider is one Undo step
    double lastAt = -1e9;
    bool dirty = false, failed = false;
    double saveAt = 0;
    FILETIME wrote{};              // the file's time after the Studio last wrote or read it
    double nextPoll = 0;
};
Session g_s;
int g_gen = 0;                     // bumped when keys change other than by the row being used: pages show it again

bool fileTimeOf(const std::wstring& p, FILETIME* t) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return false;
    *t = d.ftLastWriteTime;
    return true;
}
bool sameTime(const FILETIME& a, const FILETIME& b) { return a.dwLowDateTime == b.dwLowDateTime && a.dwHighDateTime == b.dwHighDateTime; }

std::string idOf(const std::string& key) { return ui::themeKeyId(key); }
const std::string* keyText(const std::string& key) {
    const std::string id = idOf(key);
    for (const auto& kv : g_s.keys) if (idOf(kv.first) == id) return &kv.second;
    return nullptr;
}
// The file a value names: a font's file comes before its ", bold" (fileOf).
std::string fileOf(const std::string& v) { return util::trim(v.substr(0, v.find(','))); }
bool isFileKey(const std::string& v) {
    static const char* const kExt[] = {".png", ".jpg", ".jpeg", ".gif", ".bmp", ".ttf", ".otf", ".ttc", ".wav", ".mp3"};
    const std::string l = util::lower(fileOf(v));
    for (const char* e : kExt) {
        const size_t n = std::strlen(e);
        if (l.size() > n && l.compare(l.size() - n, n, e) == 0) return true;
    }
    return false;
}

void apply() {
    util::Ini ini;
    ini.kv = g_s.keys;
    ui::themeOverride(g_s.file, &ini);
    ui::themeApplyNow();
}

// The file: a note on the first lines (it marks a Studio theme), name and base, then the keys grouped like the pages.
std::string fileText();
bool save() {
    if (!g_s.on) return false;
    const bool ok = util::writeFile(g_s.path, fileText());
    g_s.dirty = false;
    if (!ok && !g_s.failed) util::notify("Theme Studio couldn't save %s", util::toUtf8(g_s.path).c_str());
    g_s.failed = !ok;
    fileTimeOf(g_s.path, &g_s.wrote);
    ui::themeWrote();
    return ok;
}

void changed() {
    g_s.dirty = true;
    g_s.saveAt = util::now() + 1.0;
    apply();
}
// Before a change: one Undo step, unless it's the same key changed again within a second (a slider held down).
void snapshot(const std::string& id) {
    const double now = util::now();
    if (id.empty() || id != g_s.lastId || now - g_s.lastAt > 1.0) {
        g_s.undo.push_back(g_s.keys);
        if (g_s.undo.size() > 50) g_s.undo.erase(g_s.undo.begin());
        g_s.redo.clear();
    }
    g_s.lastId = id, g_s.lastAt = now;
}
// A value as the key can read it: today's colour keys know neither "none" nor "accent".
std::string valueFor(const std::string& key, const std::string& v) {
    if (!ui::themeKeyIsLegacy(key)) return v;
    const std::string l = util::lower(util::trim(v));
    if (l == "none" || l == "transparent" || l == "off") return "#00000000";
    if (l == "accent" || l == "accent2") {
        const uint32_t c = l == "accent" ? ui::accent() : ui::accent2();
        return (c & 0xFFu) == 0xFFu ? util::fmt("#%06X", c >> 8) : util::fmt("#%08X", c);
    }
    return v;
}
// Sets a key without an Undo step: the key the theme already uses for it keeps its name (panel stays panel, not
// panel_color), every other spelling of it goes.
void put(const std::string& key, const std::string& v) {
    const std::string id = idOf(key);
    bool done = false;
    for (auto it = g_s.keys.begin(); it != g_s.keys.end();) {
        if (idOf(it->first) != id) { ++it; continue; }
        if (!done) { it->second = valueFor(it->first, v); done = true; ++it; }
        else it = g_s.keys.erase(it);
    }
    if (!done) g_s.keys.push_back({key, valueFor(key, v)});
}
void drop(const std::string& key) {
    const std::string id = idOf(key);
    g_s.keys.erase(std::remove_if(g_s.keys.begin(), g_s.keys.end(), [&](const auto& kv) { return idOf(kv.first) == id; }),
                   g_s.keys.end());
}
void set(const std::string& key, const std::string& v) {
    if (!g_s.on) return;
    if (const std::string* now = keyText(key); now && *now == valueFor(key, v)) return;
    snapshot(idOf(key));
    put(key, v);
    changed();
}
void unset(const std::string& key) {
    if (!g_s.on || !keyText(key)) return;
    snapshot(idOf(key));
    drop(key);
    changed();
}
// Several keys as one change (one Undo step); the pages show the new values.
void many(const std::vector<std::pair<std::string, std::string>>& puts, const std::vector<std::string>& drops = {}) {
    if (!g_s.on) return;
    snapshot("");
    for (const std::string& k : drops) drop(k);
    for (const auto& kv : puts) put(kv.first, kv.second);
    changed();
    ++g_gen;
}

// ---- Values as the pages show them -------------------------------------------------------------------------------------
float firstNumber(const std::string& v, float def) {
    const std::string t = util::trim(v);
    if (t.empty()) return def;
    char* end = nullptr;
    const float f = strtof(t.c_str(), &end);
    if (end == t.c_str() || !std::isfinite(f)) return def;
    return *end == '%' ? f / 100.f : f;
}
std::string valueOf(const std::string& key) { return ui::themeValue(key); }
float num(const std::string& key, float def) { return firstNumber(valueOf(key), def); }
std::string hexText(uint32_t c) { return (c & 0xFFu) == 0xFFu ? util::fmt("#%06X", c >> 8) : util::fmt("#%08X", c); }
std::string numText(float f) {
    std::string s = util::fmt("%.4f", f);
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}
uint32_t colourOf(const std::string& key) {
    uint32_t c = 0;
    const std::string* t = keyText(key);
    // 0.14.1 (#228): selected_arrow left out is the Arrows colour
    if (key == "selected_arrow" && !t && valueOf(key).empty()) return colourOf("arrow_text");
    if (!ui::themeColor(t ? *t : valueOf(key), &c)) ui::themeColor(valueOf(key), &c);
    return c;
}
std::string colourText(const std::string& key) {
    if (const std::string* t = keyText(key)) {
        const std::string l = util::lower(util::trim(*t));
        if (l == "accent") return i18n::tr("Accent");
        if (l == "accent2") return i18n::tr("Accent 2");
    } else if (valueOf(key) == "accent") {
        return i18n::tr("Accent");
    }
    if (key == "selected_arrow" && !keyText(key) && valueOf(key).empty()) return i18n::tr("As Arrows");
    const uint32_t c = colourOf(key);
    if ((c & 0xFFu) == 0 && key == "particle_color") return i18n::tr("Their Own");
    return (c & 0xFFu) == 0 ? i18n::tr("None") : hexText(c);
}

// HSV, for the Color page and the palettes: h 0..360, s and v 0..1.
void toHsv(uint32_t c, float* h, float* s, float* v) {
    const float r = float((c >> 24) & 0xFF) / 255.f, g = float((c >> 16) & 0xFF) / 255.f, b = float((c >> 8) & 0xFF) / 255.f;
    const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b)), d = mx - mn;
    *v = mx;
    *s = mx > 0.f ? d / mx : 0.f;
    float hh = 0.f;
    if (d > 0.f) {
        if (mx == r) hh = std::fmod((g - b) / d, 6.f);
        else if (mx == g) hh = (b - r) / d + 2.f;
        else hh = (r - g) / d + 4.f;
        hh *= 60.f;
        if (hh < 0.f) hh += 360.f;
    }
    *h = hh;
}
uint32_t fromHsv(float h, float s, float v, uint32_t alpha) {
    h = std::fmod(std::max(0.f, h), 360.f), s = std::max(0.f, std::min(1.f, s)), v = std::max(0.f, std::min(1.f, v));
    const float c = v * s, x = c * (1.f - std::fabs(std::fmod(h / 60.f, 2.f) - 1.f)), m = v - c;
    float r = 0, g = 0, b = 0;
    if (h < 60) r = c, g = x;
    else if (h < 120) r = x, g = c;
    else if (h < 180) g = c, b = x;
    else if (h < 240) g = x, b = c;
    else if (h < 300) r = x, b = c;
    else r = c, b = x;
    auto byte = [](float f) { return uint32_t(std::lround(std::max(0.f, std::min(1.f, f)) * 255.f)); };
    return byte(r + m) << 24 | byte(g + m) << 16 | byte(b + m) << 8 | (alpha & 0xFFu);
}

// ---- Files ---------------------------------------------------------------------------------------------------------------
std::vector<std::string> filesIn(const std::wstring& dir, std::initializer_list<const char*> exts) {
    std::vector<std::string> out;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const std::string n = util::toUtf8(fd.cFileName), l = util::lower(n);
        for (const char* e : exts) {
            const size_t k = std::strlen(e);
            if (l.size() > k && l.compare(l.size() - k, k, e) == 0) { out.push_back(n); break; }
        }
    } while (FindNextFileW(h, &fd) && out.size() < 200);
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return util::lower(a) < util::lower(b); });
    return out;
}
bool copyFile(const std::wstring& from, const std::wstring& to) {
    FILE* a = _wfopen(from.c_str(), L"rb");
    if (!a) return false;
    FILE* b = _wfopen(to.c_str(), L"wb");
    if (!b) { fclose(a); return false; }
    std::vector<char> buf(65536);
    bool ok = true;
    for (size_t n; (n = fread(buf.data(), 1, buf.size(), a)) > 0;) ok = ok && fwrite(buf.data(), 1, n, b) == n;
    fclose(a);
    fclose(b);
    return ok;
}
bool exists(const std::wstring& p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }
bool isStudioFile(const std::wstring& path) {
    const std::vector<std::string> lines = util::readLines(path);
    return !lines.empty() && lines[0].compare(0, std::strlen(kMark), kMark) == 0;
}
// A folder name from a theme's name: what Windows allows, at most 48 bytes.
std::string folderName(const std::string& name) {
    std::string out;
    for (unsigned char c : name) {
        if (c >= 0x80 || std::isalnum(c) || c == ' ' || c == '-' || c == '_' || c == '(' || c == ')' || c == '\'' || c == '&' || c == '!')
            out += char(c);
        else if (c == '.' || c == ',' || c == ':') out += ' ';
    }
    std::string squeezed;
    for (char c : out) if (!(c == ' ' && (squeezed.empty() || squeezed.back() == ' '))) squeezed += c;
    squeezed = util::trim(squeezed);
    if (squeezed.size() > 48) {
        size_t n = 48;
        while (n > 0 && (uint8_t(squeezed[n]) & 0xC0) == 0x80) --n;  // not in the middle of a character
        squeezed = util::trim(squeezed.substr(0, n));
    }
    return squeezed.empty() ? std::string("My Theme") : squeezed;
}
std::string freeFolder(const std::string& want) {
    const std::wstring root = ui::themesFolder();
    if (!exists(root + util::toWide(want))) return want;
    for (int i = 2; i < 1000; ++i) {
        const std::string n = util::fmt("%s %d", want.c_str(), i);
        if (!exists(root + util::toWide(n))) return n;
    }
    return want + " New";
}

// ---- Starting and ending -------------------------------------------------------------------------------------------------
std::string deleteTarget;
double deleteUntil = 0;
void endSession() {
    deleteTarget.clear();
    if (!g_s.on) return;
    if (g_s.dirty) save();
    ui::themeOverride("", nullptr);
    g_s = Session{};
    ++g_gen;
}
void beginSession(int idx, const ui::ThemeRef& t) {
    util::Ini ini;
    if (!ui::themeKeys(idx, &ini)) return;
    g_s = Session{};
    g_s.on = true;
    g_s.file = t.file, g_s.dir = t.dir, g_s.path = t.path;
    g_s.keys = g_s.start = ini.kv;
    fileTimeOf(g_s.path, &g_s.wrote);
    g_s.nextPoll = util::now() + 1.0;
    apply();
    ++g_gen;
}
// The theme you're wearing, if the Studio made it: edited from now on (another one ends the last).
void ensureSession() {
    const int idx = ui::settings.accent;
    if (g_s.on && ui::themeFile(idx) == g_s.file) return;
    endSession();
    const ui::ThemeRef t = ui::themeRef(idx);
    if (t.folder && isStudioFile(t.path)) beginSession(idx, t);
}
bool editing() { ensureSession(); return g_s.on; }
std::string themeName() {
    const std::string* n = keyText("name");
    return n && !util::trim(*n).empty() ? util::trim(*n) : ui::themeRef(ui::settings.accent).name;
}
void wear(const std::string& file) {
    ui::reloadThemes();
    const int i = ui::themeByFile(file);
    if (i >= 0) ui::settings.accent = i;
    settingsm::save();
    ensureSession();
}
// A new theme in a folder of its own, from the one at idx (blank: Kerosene's default look), put on to be edited.
void makeTheme(int idx, bool blank, std::string name) {
    endSession();
    const ui::ThemeRef t = ui::themeRef(idx);
    if (name.empty()) {
        std::string base = t.name;
        if (!t.builtIn && !t.folder) {  // "Workshop: Neon", "<addon>: Retro": the name alone
            const size_t c = base.find(": ");
            if (c != std::string::npos) base = base.substr(c + 2);
        }
        name = blank ? std::string("My Theme") : base.compare(0, 3, "My ") == 0 ? base : "My " + base;
    }
    const std::string folder = freeFolder(folderName(name));
    const std::wstring dir = ui::themesFolder() + util::toWide(folder) + L"\\";
    CreateDirectoryW(ui::themesFolder().c_str(), nullptr);
    if (!CreateDirectoryW(dir.substr(0, dir.size() - 1).c_str(), nullptr) && !exists(dir)) {
        util::notify("Couldn't make the folder themes\\%s", folder.c_str());
        return;
    }
    KV keys{{"name", folder}};
    int copied = 0, missing = 0;
    if (!blank && t.builtIn) {
        keys.push_back({"base", util::lower(t.name)});
    } else if (!blank) {
        util::Ini ini;
        ui::themeKeys(idx, &ini);
        std::set<std::string> used;
        for (auto kv : ini.kv) {
            const std::string k = util::lower(util::trim(kv.first));
            if (k == "name" || k == "import" || k == "requires_kerosene") continue;
            if (isFileKey(kv.second)) {  // its pictures, fonts and sounds come along into the new folder
                const size_t comma = kv.second.find(',');
                const std::string rest = comma == std::string::npos ? std::string() : kv.second.substr(comma);  // ", bold"
                const std::string v = fileOf(kv.second);
                const bool abs = v.size() > 2 && (v[1] == ':' || v[0] == '\\' || v[0] == '/');
                const std::wstring from = abs ? util::toWide(v) : t.dir + util::toWide(v);
                std::string leaf = v.substr(v.find_last_of("\\/") == std::string::npos ? 0 : v.find_last_of("\\/") + 1);
                if (exists(from)) {
                    if (!used.count(util::lower(leaf)) && (exists(dir + util::toWide(leaf)) || copyFile(from, dir + util::toWide(leaf)))) {
                        used.insert(util::lower(leaf));
                        ++copied;
                    }
                    kv.second = leaf + rest;
                } else {
                    ++missing;
                }
            }
            keys.push_back({kv.first, kv.second});
        }
    }
    g_s = Session{};
    g_s.on = true;  // for fileText
    g_s.keys = keys;
    const std::string text = fileText();
    g_s = Session{};
    if (!util::writeFile(dir + L"theme.ini", text)) {
        util::notify("Couldn't write themes\\%s\\theme.ini", folder.c_str());
        return;
    }
    wear("dir:" + folder + "/theme.ini");
    ++g_gen;
    if (missing) util::notify("Made %s and put it on (%d of its files weren't found)", folder.c_str(), missing);
    else util::notify("Made %s and put it on: change anything, it shows at once", folder.c_str());
    (void)copied;
}

// ---- Undo, Redo, Reset ---------------------------------------------------------------------------------------------------
void undo() {
    if (!g_s.on || g_s.undo.empty()) return util::toast("Nothing to undo");
    g_s.redo.push_back(g_s.keys);
    g_s.keys = g_s.undo.back();
    g_s.undo.pop_back();
    g_s.lastId.clear();
    changed();
    ++g_gen;
    util::toast("Undone (%d more)", int(g_s.undo.size()));
}
void redo() {
    if (!g_s.on || g_s.redo.empty()) return util::toast("Nothing to redo");
    g_s.undo.push_back(g_s.keys);
    g_s.keys = g_s.redo.back();
    g_s.redo.pop_back();
    g_s.lastId.clear();
    changed();
    ++g_gen;
    util::toast("Redone");
}
// These keys (every spelling of each) back to how they were when the Studio opened the theme.
void resetKeys(const std::vector<std::string>& keys) {
    if (!g_s.on) return;
    std::set<std::string> ids;
    for (const std::string& k : keys) ids.insert(idOf(k));
    KV next;
    for (const auto& kv : g_s.keys) if (!ids.count(idOf(kv.first))) next.push_back(kv);
    for (const auto& kv : g_s.start) if (ids.count(idOf(kv.first))) next.push_back(kv);
    if (next == g_s.keys) return util::toast("Nothing changed here since you opened the theme");
    snapshot("");
    g_s.keys = next;
    changed();
    ++g_gen;
}
void resetPart(const std::string& part) {
    if (!g_s.on) return;
    const std::string pre = part + "_";
    auto mine = [&](const std::string& k) {
        const std::string id = idOf(k);
        if (id.compare(0, pre.size(), pre) != 0) return false;
        // not a longer part's key (row_alt_ is not row_, toggle_on_ is not toggle_, slider_fill_ is not slider_)
        for (int p = 0; p < ui::themePartCount(); ++p) {
            const std::string other = ui::themePartName(p);
            if (other.size() > part.size() && other.compare(0, pre.size(), pre) == 0 && id.compare(0, other.size() + 1, other + "_") == 0)
                return false;
        }
        return true;
    };
    std::vector<std::string> ks;
    for (const auto& kv : g_s.keys) if (mine(kv.first)) ks.push_back(kv.first);
    for (const auto& kv : g_s.start) if (mine(kv.first)) ks.push_back(kv.first);
    if (ks.empty()) return util::toast("Nothing changed here since you opened the theme");
    resetKeys(ks);
}

void openFolder() {
    if (!g_s.on) return;
    using ShellExec = void*(WINAPI*)(HWND, const wchar_t*, const wchar_t*, const wchar_t*, const wchar_t*, int);
    HMODULE sh = LoadLibraryW(L"shell32.dll");
    auto fn = sh ? reinterpret_cast<ShellExec>(reinterpret_cast<void*>(GetProcAddress(sh, "ShellExecuteW"))) : nullptr;
    const std::wstring dir = g_s.dir;
    if (!fn || reinterpret_cast<intptr_t>(fn(nullptr, L"open", dir.c_str(), nullptr, nullptr, 1 /* SW_SHOWNORMAL */)) <= 32)
        return util::notify("Couldn't open the folder: it's %s", util::toUtf8(dir).c_str());
    util::toast("Opened the theme's folder: drop pictures, fonts and sounds in, then come back");
}

// ---- The pages -----------------------------------------------------------------------------------------------------------
// A row's value lives in a slot of its page, made again each time the page is.
struct Slot { int i = 0, i2 = 0; float f = 0.f, f2 = 0.f; bool b = false; std::vector<std::string> vals; };
struct PageState { std::deque<Slot> slots; int gen = -1; };
std::map<int, PageState> g_pages;
int g_main = -1, g_parts = -1, g_part = -1, g_colour = -1;
std::vector<int> g_sectionPages;

enum class K : uint8_t {
    Colour, Percent, Px, Height, TextPx, PadX, PadY, Scale, Seconds, Toggle, Choice, Picture, Sound, Font, TitleFont,
    Corners, Margin, Count, ScreenPct, WidthPct,
    Palette, Place, TypeFont, OpenFolder, SoundNote  // rows of their own (no key)
};
struct Field {
    const char* key;
    const char* label;
    K kind;
    const char* desc;
    float lo = 0.f, hi = 0.f, step = 1.f;
    const char* const* opts = nullptr;  // Choice: "value|Label", ending in nullptr
    const char* needs = nullptr;        // shown only while this key has a value (a picture's fit and opacity)
    bool autoZero = false;              // 0 is "Auto": the key goes (the part's own size)
};

const char* const kSelOpts[] = {"gradient_fade|Gradient Fade", "solid|Solid", "pill|Pill", "outline|Outline",
                                "underline|Underline", "glow|Glow", "image|Picture", nullptr};
const char* const kAlignOpts[] = {"left|Left", "center|Center", "right|Right", nullptr};
const char* const kAlignOrDefault[] = {"|Default", "left|Left", "center|Center", "right|Right", nullptr};
const char* const kCaseOpts[] = {"normal|As Written", "upper|CAPITALS", "lower|lower case", "title|Title Case", nullptr};
const char* const kSideOpts[] = {"left|Left", "right|Right", "both|Both Sides", "none|None", nullptr};
const char* const kParticleOpts[] = {"none|None", "snow|Snow", "rain|Rain", "sparks|Sparks", "bubbles|Bubbles", "stars|Stars",
                                     "confetti|Confetti", "image|Picture", nullptr};
const char* const kAreaOpts[] = {"banner|In the Banner", "menu|Over the Menu", "screen|Over the Screen", nullptr};
const char* const kDirOpts[] = {"auto|Auto", "down|Down", "up|Up", nullptr};
const char* const kFitOpts[] = {"stretch|Stretch", "contain|Whole Picture", "cover|Fill and Crop", "tile|Tile",
                                "left|Left Side", "right|Right Side", "center|Middle", nullptr};

// The pages, in the order the Studio shows them (Quick Look first). The file groups its keys by them too.
struct Section { const char* title; const char* desc; std::vector<Field> fields; };
const std::vector<Section>& sections() {
    static const std::vector<Section> s = {
        {"Quick Look", "Start here: the accents, colors made from them, the selected row's style, corners, font and size.",
         {
             {"accent", "Accent", K::Colour, "The theme's main color: the selected row, sliders, the scrollbar and more."},
             {"accent2", "Accent 2", K::Colour, "The second color: the thin line beside the selection, gradients, favorites."},
             {"", "Auto Colors", K::Palette, "Pick a style with Left / Right, then press Enter: the backgrounds, bars and text get "
              "colors made from your Accent. Undo brings back what you had."},
             {"select_style", "Selected Row Style", K::Choice, "How the selected row is shown. Pill, Outline, Underline and Glow "
              "leave out the bar beside it.", 0, 0, 1, kSelOpts},
             {"corner_radius", "Rounded Corners", K::Px, "The menu's corners, and everything that stands on its own: the "
              "selected row, switches, sliders, tags, notifications.", 0, 40, 1},
             {"font", "Font", K::Font, "Every text of the menu (a part's own font, on Text & Fonts, wins)."},
             {"menu_scale", "Menu Size", K::Scale, "The whole menu bigger or smaller: its text, bars and width.", 50, 200, 5},
             {"snow", "Snow", K::Toggle, "Snow falling over the banner, with twinkling lights."},
         }},
        {"Colors", "Every color of the theme, from the text to the tags.",
         {
             {"accent", "Accent", K::Colour, "The theme's main color: the selected row, sliders, the scrollbar and more."},
             {"accent2", "Accent 2", K::Colour, "The second color: the thin line beside the selection, gradients, favorites."},
             {"text", "Text", K::Colour, "Every row's name (a part's own text color wins)."},
             {"text_selected", "Selected Text", K::Colour, "The selected row's name and the page title."},
             {"text_dim", "Secondary Text", K::Colour, "The path bar, descriptions, the footer and headings."},
             {"text_muted", "Faint Text", K::Colour, "Rows that can't be used, and the arrows."},
             {"text_shadow", "Text Shadow", K::Colour, "A shadow one pixel under the titles' text (None: no shadow)."},
             {"selection_color", "Selection", K::Colour, "The selected row's highlight and the bar beside it."},
             {"banner_top", "Banner Top", K::Colour, "The banner's gradient, at the top."},
             {"banner_bottom", "Banner Bottom", K::Colour, "The banner's gradient, at the bottom."},
             {"title_bar", "Title Bar", K::Colour, "The bar with the page's title."},
             {"breadcrumb", "Path Bar", K::Colour, "The bar under the title that shows where you are."},
             {"panel", "Background", K::Colour, "Behind the rows."},
             {"row_stripe", "Every Other Row", K::Colour, "The faint stripe on every other row."},
             {"description", "Description Box", K::Colour, "The box under the rows that says what a row does."},
             {"footer", "Footer", K::Colour, "The key hints at the bottom."},
             {"scrollbar", "Tracks", K::Colour, "The scrollbar's track and the sliders' track."},
             {"toggle_on", "Switch On", K::Colour, "A switch that's on: its knob and its word."},
             {"toggle_off", "Switch Off", K::Colour, "A switch that's off."},
             {"toggle_track", "Switch Track", K::Colour, "A switch's track while it's off."},
             {"badge_new", "NEW Tag", K::Colour, "The NEW tag on what's new in this version."},
             {"badge_exp", "EXP Tag", K::Colour, "The tag on experimental options."},
             {"badge_na", "N/A Tag", K::Colour, "The tag on options that can't be used here."},
             {"menu_border_color", "Frame", K::Colour, "A frame round the menu (give it a width on Frame & Effects)."},
             {"menu_shadow_color", "Glow", K::Colour, "A glow round the menu (give it a size on Frame & Effects)."},
         }},
        {"Header & Title", "The banner and logo, the title bar and the path bar.",
         {
             {"banner_visible", "Show Banner", K::Toggle, "Off: no banner at the top."},
             {"banner_height", "Banner Height", K::Height, "How tall the banner is.", 20, 250, 1},
             {"banner_top", "Banner Top", K::Colour, "The banner's gradient, at the top."},
             {"banner_bottom", "Banner Bottom", K::Colour, "The banner's gradient, at the bottom."},
             {"banner_image", "Banner Picture", K::Picture, "A picture from the theme's folder over the banner."},
             {"banner_image_fit", "Banner Picture Fit", K::Choice, "How the picture fills the banner.", 0, 0, 1, kFitOpts, "banner_image"},
             {"banner_image_opacity", "Banner Picture Opacity", K::Percent, "How see-through the picture is.", 0, 100, 5, nullptr, "banner_image"},
             {"logo_visible", "Show Logo", K::Toggle, "Off: no logo in the banner."},
             {"logo_image", "Logo Picture", K::Picture, "Your own logo, from the theme's folder (a PNG with see-through edges looks best)."},
             {"logo_scale", "Logo Size", K::Scale, "How big the logo is.", 20, 150, 5},
             {"banner_lines", "Banner Lines", K::Toggle, "The thin accent lines across the banner."},
             {"show_site", "Show Site Name", K::Toggle, "Unused in Aerosine (Kerosene showed its site name here)."},
             {"show_version", "Show Version", K::Toggle, "Aerosine's version in the banner."},
             {"title_visible", "Show Title Bar", K::Toggle, "Off: no title bar."},
             {"title_bar", "Title Bar", K::Colour, "The bar with the page's title."},
             {"title_text", "Title Text", K::Colour, "The page's title."},
             {"title_font", "Title Font", K::TitleFont, "The page's title (Pricedown: the GTA letters)."},
             {"title_scale", "Title Size", K::Scale, "How big the title is.", 50, 200, 5},
             {"title_align", "Title Position", K::Choice, "Where the title sits in its bar.", 0, 0, 1, kAlignOpts},
             {"title_case", "Title Letters", K::Choice, "Capitals, lower case or as written.", 0, 0, 1, kCaseOpts},
             {"page_title_images", "Page Title Pictures", K::Toggle, "Aerosine's own pictures for page titles. Off: the title as text."},
             {"title_height", "Title Bar Height", K::Height, "How tall the title bar is.", 16, 120, 1},
             {"candy_cane", "Candy Cane Title Bar", K::Toggle, "Red and white stripes along the title bar."},
             {"crumb_visible", "Show Path Bar", K::Toggle, "Off: no path bar under the title."},
             {"breadcrumb", "Path Bar", K::Colour, "The bar under the title that shows where you are."},
             {"crumb_text", "Path Bar Text", K::Colour, "Its text."},
             {"crumb_height", "Path Bar Height", K::Height, "How tall the path bar is.", 12, 80, 1},
         }},
        {"Rows & Selection", "The rows, the selected row and the bar beside it.",
         {
             {"select_style", "Selected Row Style", K::Choice, "How the selected row is shown. Pill, Outline, Underline and Glow "
              "leave out the bar beside it.", 0, 0, 1, kSelOpts},
             {"selection_color", "Selection Color", K::Colour, "The selected row's highlight and the bar beside it."},
             {"select_text", "Selected Row Text", K::Colour, "The selected row's name."},
             {"select_radius", "Selected Row Corners", K::Corners, "Rounded corners on the highlight."},
             {"select_margin", "Selected Row Gap", K::Margin, "Room left round the highlight inside its row.", 0, 30, 1},
             {"select_shadow_color", "Selected Row Glow", K::Colour, "A glow round the highlight."},
             {"select_shadow_size", "Selected Row Glow Size", K::Px, "How far the glow reaches.", 0, 40, 1},
             {"indicator_side", "Selection Bar", K::Choice, "Where the bar beside the selected row goes.", 0, 0, 1, kSideOpts},
             {"indicator_color", "Selection Bar Color", K::Colour, "The bar's color."},
             {"indicator_width", "Selection Bar Width", K::Px, "How wide the bar is.", 0, 16, 1, nullptr, nullptr, true},
             {"row_text", "Row Text", K::Colour, "Every row's name."},
             {"row_scale", "Row Text Size", K::Scale, "How big the rows' names are.", 50, 200, 5},
             {"text_align", "Row Text Position", K::Choice, "Where the rows' names sit.", 0, 0, 1, kAlignOpts},
             {"row_case", "Row Letters", K::Choice, "Capitals, lower case or as written.", 0, 0, 1, kCaseOpts},
             {"row_height", "Row Height", K::Height, "How tall every row is.", 18, 90, 1},
             {"rows_visible", "Rows Shown", K::Count, "How many rows the menu shows before it scrolls.", 4, 20, 1},
             {"row_color", "Row Box", K::Colour, "A box behind every row. With Row Gap and Row Corners, the rows become cards."},
             {"row_radius", "Row Corners", K::Corners, "Rounded corners on every row's box."},
             {"row_margin", "Row Gap", K::Margin, "Room round every row's box: gaps between the rows.", 0, 30, 1},
             {"row_stripes", "Stripes", K::Toggle, "A faint stripe on every other row."},
             {"row_stripe", "Stripe Color", K::Colour, "The stripe's color."},
             {"heading_text", "Heading Text", K::Colour, "Rows that only show something."},
             {"disabled_text", "Disabled Text", K::Colour, "Rows that can't be used here."},
             {"selection_speed", "Selection Slide", K::Seconds, "How long the highlight takes to slide to the next row.", 0, 0.6f, 0.01f},
         }},
        {"Switches, Sliders & Lists", "Switches, sliders, lists, arrows, tags and the scrollbar.",
         {
             {"toggle_track", "Switch Track", K::Colour, "A switch's track while it's off."},
             {"toggle_on", "Switch On", K::Colour, "A switch that's on: its knob, its word, and its track tinted."},
             {"toggle_off", "Switch Off", K::Colour, "A switch that's off."},
             {"toggle_radius", "Switch Corners", K::Corners, "Rounded switches (Pill: fully round)."},
             {"toggle_size", "Switch Size", K::Px, "How tall a switch is.", 0, 30, 1, nullptr, nullptr, true},
             {"slider_color", "Slider Track", K::Colour, "A slider's track."},
             {"slider_fill_color", "Slider Fill", K::Colour, "How far along a slider is."},
             {"slider_size", "Slider Thickness", K::Px, "How thick a slider's track is.", 0, 12, 1, nullptr, nullptr, true},
             {"slider_radius", "Slider Corners", K::Corners, "Rounded slider tracks."},
             {"slider_knob_visible", "Slider Knob", K::Toggle, "A knob at the end of a slider's fill."},
             {"slider_knob_color", "Knob Color", K::Colour, "The knob's color."},
             {"slider_knob_size", "Knob Size", K::Px, "How big the knob is.", 0, 24, 1, nullptr, nullptr, true},
             {"list_color", "List Box", K::Colour, "A box behind a list's value."},
             {"list_text", "List Text", K::Colour, "A list's value."},
             {"list_radius", "List Box Corners", K::Corners, "Rounded list boxes."},
             {"arrow_text", "Arrows", K::Colour, "The < > of lists and sliders, and the > of links."},
             // 0.14.1 (artinMirzay's #228): the theme key existed, the Studio couldn't set it
             {"selected_arrow", "Selected Arrow", K::Colour, "The > on the row you're on, when it opens a page. Left out: as Arrows."},
             {"arrow_visible", "Show Arrows", K::Toggle, "Off: no arrows."},
             {"badge_color", "Tag Color", K::Colour, "Behind the NEW, EXP and N/A tags (instead of their own tint)."},
             {"badge_text", "Tag Text", K::Colour, "The tags' words."},
             {"badge_radius", "Tag Corners", K::Corners, "Rounded tags (Pill: fully round)."},
             {"badge_visible", "Show Tags", K::Toggle, "Off: no NEW, EXP or N/A tags."},
             {"scrollbar_color", "Scrollbar", K::Colour, "The scrollbar's track."},
             {"scrollbar_width", "Scrollbar Width", K::Px, "How wide the scrollbar is.", 0, 12, 1, nullptr, nullptr, true},
             {"thumb_color", "Scrollbar Handle", K::Colour, "The part of the scrollbar that moves."},
             {"thumb_width", "Handle Width", K::Px, "How wide the handle is.", 0, 12, 1, nullptr, nullptr, true},
         }},
        {"Text & Fonts", "Fonts, text sizes and text colors.",
         {
             {"font", "Font", K::Font, "Every text of the menu (a group's or a part's own font, below, wins)."},
             {"font_headers", "Header Font", K::Font, "The big text: the title bar, the path bar, the banner and heading rows."},
             {"font_body", "Text Font", K::Font, "The rows: their names and values, switches, lists and the search box."},
             {"font_small", "Small Text Font", K::Font, "The small print: the description, the key hints, tags and notifications."},
             {"", "Type a Font Name", K::TypeFont, "Any font installed in Windows, by its name (Arial Black, Consolas). Needs "
              "ViceHook 0.15.0 or later; older ones draw Segoe UI."},
             {"text_scale", "Text Size", K::Scale, "Every text bigger or smaller.", 50, 200, 5},
             {"text", "Text", K::Colour, "Every row's name."},
             {"text_dim", "Secondary Text", K::Colour, "The path bar, descriptions, the footer and headings."},
             {"text_shadow", "Text Shadow", K::Colour, "A shadow one pixel under the titles' text (None: no shadow)."},
             {"title_font", "Title Font", K::TitleFont, "The page's title (Pricedown: the GTA letters)."},
             {"title_scale", "Title Size", K::Scale, "How big the title is.", 50, 200, 5},
             {"row_font", "Row Font", K::Font, "The rows' names."},
             {"row_scale", "Row Text Size", K::Scale, "How big the rows' names are.", 50, 200, 5},
             {"row_text_offset", "Row Text Nudge", K::Px, "Moves the rows' text down (or up), for a font that sits high or low.", -10, 10, 0.5f},
             {"desc_font", "Description Font", K::Font, "The description under the rows."},
             {"desc_scale", "Description Size", K::Scale, "How big the description is.", 50, 200, 5},
             {"desc_text", "Description Text", K::Colour, "The description's color."},
             {"desc_align", "Description Position", K::Choice, "Where the description sits.", 0, 0, 1, kAlignOpts},
             {"desc_case", "Description Letters", K::Choice, "Capitals, lower case or as written.", 0, 0, 1, kCaseOpts},
             {"footer_font", "Footer Font", K::Font, "The key hints."},
             {"footer_scale", "Footer Size", K::Scale, "How big the key hints are.", 50, 200, 5},
             {"footer_text", "Footer Text", K::Colour, "The key hints' color."},
         }},
        {"Pictures", "Pictures from the theme's folder (PNG, JPG, or a GIF that plays): the banner, logo, background and more.",
         {
             {"", "Open Theme Folder", K::OpenFolder, "Opens the theme's folder in Windows: put PNG, JPG or GIF pictures in it "
              "(a GIF plays), then come back to this page to pick them. Every Part puts a picture on any other part."},
             {"banner_image", "Banner", K::Picture, "Over the banner at the top."},
             {"banner_image_fit", "Banner Fit", K::Choice, "How the picture fills its place.", 0, 0, 1, kFitOpts, "banner_image"},
             {"banner_image_opacity", "Banner Opacity", K::Percent, "How see-through it is.", 0, 100, 5, nullptr, "banner_image"},
             {"logo_image", "Logo", K::Picture, "Your own logo in the banner."},
             {"logo_image_opacity", "Logo Opacity", K::Percent, "How see-through it is.", 0, 100, 5, nullptr, "logo_image"},
             {"background_image", "Background", K::Picture, "Behind the rows."},
             {"panel_image_fit", "Background Fit", K::Choice, "How the picture fills its place.", 0, 0, 1, kFitOpts, "background_image"},
             {"background_image_opacity", "Background Opacity", K::Percent, "How see-through it is.", 0, 100, 5, nullptr, "background_image"},
             {"selection_image", "Selected Row", K::Picture, "Instead of the selected row's highlight."},
             {"select_image_fit", "Selected Row Fit", K::Choice, "How the picture fills its place.", 0, 0, 1, kFitOpts, "selection_image"},
             {"selection_image_opacity", "Selected Row Opacity", K::Percent, "How see-through it is.", 0, 100, 5, nullptr, "selection_image"},
             {"title_image", "Title Bar", K::Picture, "Behind the page's title."},
             {"title_image_fit", "Title Bar Fit", K::Choice, "How the picture fills its place.", 0, 0, 1, kFitOpts, "title_image"},
             {"title_image_opacity", "Title Bar Opacity", K::Percent, "How see-through it is.", 0, 100, 5, nullptr, "title_image"},
             {"crumb_image", "Path Bar", K::Picture, "Behind the path bar."},
             {"crumb_image_fit", "Path Bar Fit", K::Choice, "How the picture fills its place.", 0, 0, 1, kFitOpts, "crumb_image"},
             {"description_image", "Description Box", K::Picture, "Behind the description."},
             {"desc_image_fit", "Description Fit", K::Choice, "How the picture fills its place.", 0, 0, 1, kFitOpts, "description_image"},
             {"desc_image_opacity", "Description Opacity", K::Percent, "How see-through it is.", 0, 100, 5, nullptr, "description_image"},
             {"footer_image", "Footer", K::Picture, "Behind the key hints."},
             {"footer_image_fit", "Footer Fit", K::Choice, "How the picture fills its place.", 0, 0, 1, kFitOpts, "footer_image"},
             {"footer_image_opacity", "Footer Opacity", K::Percent, "How see-through it is.", 0, 100, 5, nullptr, "footer_image"},
             {"backdrop_image", "Behind the Menu", K::Picture, "A picture or GIF over the whole screen behind the menu while it's open."},
             {"backdrop_image_fit", "Behind the Menu Fit", K::Choice, "How the picture fills the screen.", 0, 0, 1, kFitOpts, "backdrop_image"},
             {"backdrop_image_opacity", "Behind the Menu Opacity", K::Percent, "How see-through it is.", 0, 100, 5, nullptr, "backdrop_image"},
             {"backdrop_color", "Behind the Menu Color", K::Colour, "A colour over the whole screen behind the menu while it's open: a see-through black dims the game."},
             {"menu_image", "Whole Menu", K::Picture, "Behind every part of the menu."},
             {"menu_image_fit", "Whole Menu Fit", K::Choice, "How the picture fills its place.", 0, 0, 1, kFitOpts, "menu_image"},
             {"menu_image_opacity", "Whole Menu Opacity", K::Percent, "How see-through it is.", 0, 100, 5, nullptr, "menu_image"},
         }},
        {"Sounds", "Sounds as you move, select, go back, switch, and open or close the menu.",
         {
             {"", "Menu Sounds", K::SoundNote, ""},
             {"", "Open Theme Folder", K::OpenFolder, "Opens the theme's folder in Windows: put WAV or MP3 files in it (short ones "
              "are best), then come back to this page to pick them."},
             {"sound_nav", "Move", K::Sound, "Moving up and down, and changing a value."},
             {"sound_select", "Select", K::Sound, "Pressing Enter on a row."},
             {"sound_back", "Back", K::Sound, "Going back a page."},
             {"sound_toggle", "Switch", K::Sound, "Turning a switch on or off."},
             {"sound_open", "Open Menu", K::Sound, "Opening the menu."},
             {"sound_close", "Close Menu", K::Sound, "Closing the menu."},
             {"sound_error", "Refused", K::Sound, "Something that can't be done."},
             {"sound_volume", "Theme Volume", K::Percent, "How loud the theme's sounds are (times Appearance > Menu Sounds Volume).", 0, 100, 5},
         }},
        {"Size & Position", "Where the menu sits, how big it is, and how tall its bars are.",
         {
             {"", "Use My Position & Width", K::Place, "On: the menu sits where Settings > Appearance > Position X / Y and Menu "
              "Width say. Off: the theme says where, for everyone who wears it."},
             {"menu_x", "Menu Left Edge", K::ScreenPct, "How far from the left of the screen the menu starts.", 0, 95, 1, nullptr, "menu_place"},
             {"menu_y", "Menu Top Edge", K::ScreenPct, "How far from the top of the screen the menu starts.", 0, 90, 1, nullptr, "menu_place"},
             {"menu_width", "Menu Width", K::WidthPct, "How wide the menu is, as part of the screen's width.", 10, 70, 1, nullptr, "menu_place"},
             {"menu_scale", "Menu Size", K::Scale, "The whole menu bigger or smaller: its text, bars and width.", 50, 200, 5},
             {"text_scale", "Text Size", K::Scale, "Every text bigger or smaller.", 50, 200, 5},
             {"size_scale", "Bar Sizes", K::Scale, "Every bar taller or shorter (the banner, title, rows, footer).", 50, 200, 5},
             {"rows_visible", "Rows Shown", K::Count, "How many rows the menu shows before it scrolls.", 4, 20, 1},
             {"banner_height", "Banner Height", K::Height, "How tall the banner is.", 20, 250, 1},
             {"title_height", "Title Bar Height", K::Height, "How tall the title bar is.", 16, 120, 1},
             {"crumb_height", "Path Bar Height", K::Height, "How tall the path bar is.", 12, 80, 1},
             {"row_height", "Row Height", K::Height, "How tall every row is.", 18, 90, 1},
             {"footer_height", "Footer Height", K::Height, "How tall the key hints are (both lines).", 20, 120, 1},
             {"padding", "Text Inset", K::PadX, "How far in from the menu's edge the text starts.", 4, 80, 1},
         }},
        {"Particles", "Snow, rain, sparks, bubbles, stars, confetti or your own picture, in the banner, over the menu or the screen.",
         {
             {"particles", "Particles", K::Choice, "What falls (or rises): snow, rain, sparks, bubbles, twinkling stars, confetti in "
              "your accents, or a picture of yours (Particle Picture).", 0, 0, 1, kParticleOpts},
             {"particle_area", "Where", K::Choice, "In the banner, over the whole menu, or over the screen behind the menu (while "
              "the menu is open).", 0, 0, 1, kAreaOpts, "particles_on"},
             {"particle_count", "How Many", K::Count, "How many particles at once.", 5, 300, 5, nullptr, "particles_on"},
             {"particle_speed", "Speed", K::Scale, "Slower or faster than the kind's own speed.", 10, 500, 10, nullptr, "particles_on"},
             {"particle_size", "Size", K::Px, "How big each one is (Auto: the kind's own sizes).", 0, 40, 1, nullptr, "particles_on", true},
             {"particle_color", "Particle Color", K::Colour, "Their color (None: each kind's own colors; confetti uses your "
              "accents).", 0, 0, 1, nullptr, "particles_on"},
             {"particle_direction", "Direction", K::Choice, "Falling or rising (Auto: snow, rain, confetti and pictures fall; "
              "sparks and bubbles rise).", 0, 0, 1, kDirOpts, "particles_on"},
             {"particle_image", "Particle Picture", K::Picture, "A picture from the theme's folder as the particle (a PNG with "
              "see-through edges, or a GIF that plays). Picking one makes the particles pictures."},
             {"animation_fps", "Animation Steps", K::Count, "How many times a second particles, snow and animated pictures move "
              "(more is smoother, fewer repaints less). Settings > Appearance > Theme Animations stops particles and GIFs, Snow the snow.", 5, 60, 5},
             {"snow", "Snow", K::Toggle, "Snow falling over the banner, with twinkling lights (the Christmas look; Particles is "
              "for everything else)."},
         }},
        {"Frame & Effects", "Corners, the frame and glow round the menu, and how it moves.",
         {
             {"corner_radius", "Rounded Corners", K::Px, "The menu's corners, and everything that stands on its own: the "
              "selected row, switches, sliders, tags, notifications.", 0, 40, 1},
             {"menu_radius", "Menu Corners", K::Corners, "The menu's own corners (Rounded Corners, unless you set these)."},
             {"menu_border_color", "Frame", K::Colour, "A frame round the menu."},
             {"menu_border_width", "Frame Width", K::Px, "How thick the frame is (0: none).", 0, 8, 0.5f},
             {"menu_shadow_color", "Glow", K::Colour, "A glow or shadow round the menu."},
             {"menu_shadow_size", "Glow Size", K::Px, "How far it reaches (0: none).", 0, 80, 1},
             {"menu_shadow_x", "Glow Across", K::Px, "Moves the glow right (or left): a drop shadow.", -30, 30, 1},
             {"menu_shadow_y", "Glow Down", K::Px, "Moves the glow down (or up): a drop shadow.", -30, 30, 1},
             {"menu_color", "Behind Everything", K::Colour, "A color behind every part of the menu."},
             {"open_fade", "Open and Close Fade", K::Seconds, "How long the menu takes to fade in and out.", 0, 1, 0.01f},
             {"selection_speed", "Selection Slide", K::Seconds, "How long the highlight takes to slide to the next row.", 0, 0.6f, 0.01f},
             {"snow", "Snow", K::Toggle, "Snow falling over the banner, with twinkling lights."},
             {"candy_cane", "Candy Cane Title Bar", K::Toggle, "Red and white stripes along the title bar."},
         }},
    };
    return s;
}

// The parts, as Every Part lists them, and what each can do: V shown, F fill, P picture, C corners, B border, G glow,
// T text color, D text shadow, S text size, L letters, N font, A text position, O text nudge, H height, W width,
// X text inset, Y inset top and bottom, M gap, Z size, Q opacity.
struct PartInfo { const char* key; const char* name; const char* desc; const char* can; };
const PartInfo kParts[] = {
    {"menu", "Whole Menu", "Its corners, frame, glow, and a fill or picture behind every part.", "FPCBGQ"},
    {"banner", "Banner", "The header at the top, with the logo.", "VFPCBGHQ"},
    {"logo", "Logo", "The logo in the banner.", "VPQ"},
    {"title", "Title Bar", "The bar with the page's title.", "VFPCBGTDSLNAOHXQ"},
    {"crumb", "Path Bar", "The bar under the title that shows where you are.", "VFPCBGTDSLNAOHXQ"},
    {"panel", "Background", "Behind the rows.", "VFPCBGQ"},
    {"row", "Rows", "Every row: its name, and a box behind it.", "FPCBGTDSLNAOHXMQ"},
    {"row_alt", "Every Other Row", "Every other row: a stripe, and its own text color.", "VFPCBTQ"},
    {"select", "Selected Row", "The highlight on the selected row, and its name.", "VFPCBGTDSLNAOMQ"},
    {"indicator", "Selection Bar", "The bar beside the selected row.", "VFPCBGWQ"},
    {"heading", "Headings", "Rows that only show something.", "VFPCBTDSLNAQ"},
    {"disabled", "Disabled Rows", "Rows that can't be used here (N/A).", "VFPCBTDSLNAQ"},
    {"arrow", "Arrows", "The < > of lists and sliders, and the > of links.", "VTSQ"},
    {"toggle", "Switches", "A switch's track, its size and its ON / OFF word.", "VFPCBGTSLZWQ"},
    {"toggle_on", "Switch On", "A switch that's on. Its picture is the whole switch while it's on (no knob over it).", "FPT"},
    {"toggle_off", "Switch Off", "A switch that's off. Its picture is the whole switch while it's off (no knob over it).", "FPT"},
    {"slider", "Sliders", "A slider's track and its value.", "VFPCBGTZWQ"},
    {"slider_fill", "Slider Fill", "How far along a slider is.", "VFPCBGQ"},
    {"slider_knob", "Slider Knob", "A knob at the end of the fill (none unless you show it).", "VFPCBGZQ"},
    {"list", "List Values", "A list's value, and a box behind it.", "VFPCBGTWQ"},
    {"badge", "Tags", "The NEW, EXP and N/A tags.", "VFPCBTSLZQ"},
    {"scrollbar", "Scrollbar", "The scrollbar's track.", "VFPCBWQ"},
    {"thumb", "Scrollbar Handle", "The part of the scrollbar that moves.", "VFPCBGWQ"},
    {"desc", "Description", "The box under the rows that says what a row does.", "VFPCBGTDSLNAOHXYQ"},
    {"footer", "Footer", "The key hints at the bottom.", "VFPCBGTDSLNOHQ"},
    {"search", "Search Box", "Search All's text box: its box and the text you type.", "FPCBGTSNQ"},
    {"notify", "Notifications", "Aerosine's notifications.", "VFPCBGTDSLNAWXYQ"},
    {"backdrop", "Behind the Menu", "The whole screen behind the menu while it's open: dim the game with a color, or put a picture "
     "(or a GIF that plays) there.", "VFPQ"},
};
constexpr int kPartCount = int(sizeof(kParts) / sizeof(kParts[0]));
int g_partIdx = 0;

// ---- Building rows -----------------------------------------------------------------------------------------------------
Slot& slot(int page) { return g_pages[page].slots.emplace_back(); }
std::string descOf(const std::string& desc, const std::string& key) {
    const std::string d = i18n::tr(desc);
    return key.empty() ? d : d + (d.empty() ? "" : "  ") + util::fmt("Key: %s.", key.c_str());
}
bool hasValue(const char* needs) {
    if (!needs || !*needs) return true;
    if (std::strcmp(needs, "menu_place") == 0) return valueOf("menu_place") == "1";
    if (std::strcmp(needs, "particles_on") == 0) return valueOf("particles") != "none";
    const std::string* t = keyText(needs);
    return t && !util::trim(*t).empty() && util::lower(util::trim(*t)) != "none";
}
void splitOpts(const char* const* opts, std::vector<std::string>* vals, std::vector<std::string>* labels) {
    for (const char* const* o = opts; o && *o; ++o) {
        const char* bar = std::strchr(*o, '|');
        vals->push_back(bar ? std::string(*o, size_t(bar - *o)) : std::string(*o));
        labels->push_back(bar ? std::string(bar + 1) : std::string(*o));
    }
}
int indexOf(const std::vector<std::string>& vals, const std::string& v) {
    const std::string l = util::lower(util::trim(v));
    for (size_t i = 0; i < vals.size(); ++i) if (util::lower(vals[i]) == l) return int(i);
    return -1;
}
void openColour(const std::string& key, const std::string& label);

// The fonts: the overlay's, a font file in the theme's folder, or a name the theme already has; and under it its Style
// (how heavy, italic), written after a comma: "Orbitron.ttf, bold".
std::string styleOf(const std::string& v) {
    const size_t c = v.find(',');
    if (c == std::string::npos) return std::string();
    std::string out;
    for (const std::string& piece : util::split(v.substr(c + 1), ',')) {
        const std::string t = util::lower(util::trim(piece));
        if (!t.empty()) out += (out.empty() ? "" : ", ") + t;
    }
    return out;
}
std::string withStyle(const std::string& name, const std::string& style) { return style.empty() ? name : name + ", " + style; }
void fontRow(ui::Menu& m, int page, const std::string& key, const std::string& label, const std::string& desc, bool title, bool theme) {
    Slot& s = slot(page);
    std::vector<std::string> labels;
    if (!theme) s.vals.push_back(""), labels.push_back("Theme's Font");
    static const char* const kBuiltIn[] = {"segoe|Segoe UI", "impact|Impact", "bahnschrift|Bahnschrift Bold",
                                           "bahnschrift_semi|Bahnschrift", "bahnschrift_light|Bahnschrift Light",
                                           "georgia|Georgia", nullptr};
    splitOpts(kBuiltIn, &s.vals, &labels);
    if (title) s.vals.push_back("pricedown"), labels.push_back("Pricedown");
    for (const std::string& f : filesIn(g_s.dir, {".ttf", ".otf", ".ttc"})) s.vals.push_back(f), labels.push_back(f);
    const std::string* t = keyText(key);
    std::string now = t ? fileOf(*t) : std::string();
    if (now.empty() && theme) now = "segoe";
    s.i = indexOf(s.vals, now);
    if (s.i < 0 && !now.empty()) s.vals.push_back(now), labels.push_back(now), s.i = int(s.vals.size() - 1);
    if (s.i < 0) s.i = 0;
    m.list(label, &s.i, labels, descOf(util::fmt("%s A font file in the theme's folder is listed too (Open Theme Folder).",
                                                 i18n::tr(desc).c_str()), key), [key, &s, theme] {
        const std::string& v = s.vals[size_t(s.i)];
        const std::string* cur = keyText(key);
        const std::string style = cur ? styleOf(*cur) : std::string();
        if (v.empty() || (theme && v == "segoe" && style.empty())) unset(key);
        else set(key, withStyle(v, style));
        ++g_gen;  // its Style row comes or goes
    }).noSave().keyNames();
    if (!theme && now.empty()) return;  // the theme's font: no style of its own
    if (now == "pricedown") return;      // Pricedown's letters: no weights
    Slot& st = slot(page);
    static const char* const kStyles[] = {"|Regular", "light|Light", "medium|Medium", "semibold|Semibold", "bold|Bold", "black|Black",
                                          "italic|Italic", "light, italic|Light Italic", "bold, italic|Bold Italic", nullptr};
    std::vector<std::string> styleLabels;
    splitOpts(kStyles, &st.vals, &styleLabels);
    const std::string style = t ? styleOf(*t) : std::string();
    st.i = indexOf(st.vals, style);
    if (st.i < 0) st.vals.push_back(style), styleLabels.push_back(style), st.i = int(st.vals.size() - 1);
    m.list(util::fmt("%s Style", i18n::tr(label).c_str()), &st.i, styleLabels,
           descOf("How heavy, and whether italic. Weights the font doesn't have are made from the nearest (ViceHook 0.15.0 or "
                  "later; older ones draw the font as it comes).", key),
           [key, &st, theme] {
               const std::string* cur = keyText(key);
               std::string name = cur ? fileOf(*cur) : std::string();
               if (name.empty()) name = theme ? "segoe" : "";
               if (name.empty()) return;
               const std::string& sv = st.vals[size_t(st.i)];
               if (theme && name == "segoe" && sv.empty()) unset(key);
               else set(key, withStyle(name, sv));
           }).noSave();
}

void addField(ui::Menu& m, int page, const Field& f) {
    const std::string key = f.key, label = f.label, desc = descOf(f.desc, key);
    if (!hasValue(f.needs)) return;
    switch (f.kind) {
    case K::Colour:
        m.link(label, g_colour, desc, [key, label] { openColour(key, label); })
            .val([key] { return colourText(key); })
            .swatch([key] { return colourOf(key); });
        break;
    case K::Percent: {
        Slot& s = slot(page);
        s.i = int(std::lround(num(key, 1.f) * 100.f));
        m.integer(label, &s.i, int(f.lo), int(f.hi), int(f.step), "%d%%", desc, [key, &s] { set(key, util::fmt("%d%%", s.i)); }).noSave();
        break;
    }
    case K::Px: {
        Slot& s = slot(page);
        s.f = num(key, 0.f);
        const float lo = f.lo, hi = f.hi;
        s.f = std::max(lo, std::min(hi, s.f));
        const bool az = f.autoZero;
        m.real(label, &s.f, lo, hi, f.step, f.step < 1.f ? "%.1f px" : "%.0f px", desc, [key, &s, az] {
            if (az && s.f <= 0.001f) unset(key);
            else set(key, numText(s.f));
        }).noSave();
        if (az) m.val([&s, step = f.step] { return s.f <= 0.001f ? i18n::tr("Auto") : util::fmt(step < 1.f ? "%.1f px" : "%.0f px", s.f); });
        break;
    }
    case K::Height:
    case K::TextPx:
    case K::PadY:
    case K::PadX: {
        Slot& s = slot(page);
        const float k = f.kind == K::PadX ? 1920.f : 1080.f;
        const std::string v = valueOf(key);
        s.f = v.empty() ? 0.f : std::round(firstNumber(v, 0.f) * k);
        s.f = std::max(f.lo, std::min(f.hi, s.f));
        const bool az = f.autoZero || v.empty();
        m.real(label, &s.f, f.lo, f.hi, f.step, "%.0f px", desc, [key, &s, k, az] {
            if (az && s.f <= 0.001f) unset(key);
            else set(key, util::fmt("%.4f", s.f / k));
        }).noSave();
        if (az) m.val([&s] { return s.f <= 0.001f ? i18n::tr("Auto") : util::fmt("%.0f px", s.f); });
        break;
    }
    case K::Scale: {
        Slot& s = slot(page);
        s.i = int(std::lround(num(key, 1.f) * 100.f / f.step) * f.step);
        s.i = std::max(int(f.lo), std::min(int(f.hi), s.i));
        m.integer(label, &s.i, int(f.lo), int(f.hi), int(f.step), "%d%%", desc, [key, &s] {
            if (s.i == 100) unset(key);
            else set(key, util::fmt("%.2f", float(s.i) / 100.f));
        }).noSave();
        break;
    }
    case K::Seconds: {
        Slot& s = slot(page);
        s.f = std::max(f.lo, std::min(f.hi, num(key, 0.f)));
        m.real(label, &s.f, f.lo, f.hi, f.step, "%.2f s", desc, [key, &s] { set(key, util::fmt("%.2f", s.f)); })
            .noSave()
            .val([&s] { return s.f <= 0.001f ? i18n::tr("At Once") : util::fmt("%.2f s", s.f); });
        break;
    }
    case K::Toggle: {
        Slot& s = slot(page);
        s.b = valueOf(key) != "0";
        m.toggle(label, &s.b, desc, [key, &s] { set(key, s.b ? "1" : "0"); }).noSave();
        break;
    }
    case K::Count: {
        Slot& s = slot(page);
        s.i = std::max(int(f.lo), std::min(int(f.hi), int(num(key, f.lo))));
        m.integer(label, &s.i, int(f.lo), int(f.hi), int(f.step), "%d", desc, [key, &s] { set(key, util::fmt("%d", s.i)); }).noSave();
        break;
    }
    case K::Choice: {
        Slot& s = slot(page);
        std::vector<std::string> labels;
        splitOpts(f.opts, &s.vals, &labels);
        const std::string* t = keyText(key);
        s.i = indexOf(s.vals, t ? *t : valueOf(key));
        if (s.i < 0) s.i = indexOf(s.vals, valueOf(key));
        if (s.i < 0) s.i = 0;
        m.list(label, &s.i, labels, desc, [key, &s] {
            const std::string& v = s.vals[size_t(s.i)];
            if (v.empty()) unset(key); else set(key, v);
            if (key == "select_style" || key == "particles") ++g_gen;  // other rows' values (or the rows) change: show them again
        }).noSave();
        break;
    }
    case K::Picture:
    case K::Sound: {
        Slot& s = slot(page);
        const bool pic = f.kind == K::Picture;
        std::vector<std::string> labels{"None"};
        s.vals.push_back("");
        for (const std::string& n : pic ? filesIn(g_s.dir, {".png", ".jpg", ".jpeg", ".gif", ".bmp"}) : filesIn(g_s.dir, {".wav", ".mp3"}))
            s.vals.push_back(n), labels.push_back(n);
        const std::string* t = keyText(key);
        const std::string now = t ? util::trim(*t) : std::string();
        s.i = now.empty() || util::lower(now) == "none" ? 0 : indexOf(s.vals, now);
        if (s.i < 0) s.vals.push_back(now), labels.push_back(util::fmt("%s (missing)", now.c_str())), s.i = int(s.vals.size() - 1);
        std::string d = pic ? desc : util::fmt("%s  Left / Right picks one, Enter plays it.  Key: %s.", i18n::tr(f.desc).c_str(), key.c_str());
        if (labels.size() == 1)
            d = pic ? util::fmt("%s  No pictures in the theme's folder yet: Open Theme Folder and put some in.  Key: %s.",
                                i18n::tr(f.desc).c_str(), key.c_str())
                    : util::fmt("%s  No sounds in the theme's folder yet: Open Theme Folder and put some in.  Key: %s.",
                                i18n::tr(f.desc).c_str(), key.c_str());
        m.list(label, &s.i, labels, d, [key, &s, pic] {
            const std::string& v = s.vals[size_t(s.i)];
            if (v.empty()) unset(key); else set(key, v);
            if (pic) ++g_gen;  // its fit and opacity rows come or go
        }).noSave().keyNames();
        if (!pic) {  // Enter plays it (Left / Right pick another)
            m.onEnter([&s] {
                const std::string& v = s.vals[size_t(s.i)];
                if (v.empty()) return util::toast("Pick a sound with Left / Right first");
                if (!ui::themePlaySound(g_s.dir + util::toWide(v))) util::toast("This ViceHook can't play sounds (0.14.0 and later can)");
            });
        }
        break;
    }
    case K::Font:
    case K::TitleFont:
        fontRow(m, page, key, label, f.desc, f.kind == K::TitleFont, key == "font");
        break;
    case K::Corners: {
        Slot& s = slot(page);
        const float r = firstNumber(valueOf(key), 0.f);
        s.i = r >= 300.f ? 41 : std::max(0, std::min(40, int(std::lround(r))));
        m.integer(label, &s.i, 0, 41, 1, "%d px", desc, [key, &s] { set(key, s.i >= 41 ? "999" : util::fmt("%d", s.i)); })
            .noSave()
            .val([&s] { return s.i == 0 ? i18n::tr("Square") : s.i >= 41 ? i18n::tr("Pill") : util::fmt("%d px", s.i); });
        break;
    }
    case K::Margin: {
        Slot& s = slot(page);
        const std::string v = valueOf(key);
        s.f = firstNumber(v, 0.f);
        const size_t sp = util::trim(v).find(' ');
        s.f2 = sp == std::string::npos ? s.f : firstNumber(util::trim(v).substr(sp + 1), s.f);
        s.f = std::max(f.lo, std::min(f.hi, s.f)), s.f2 = std::max(f.lo, std::min(f.hi, s.f2));
        auto write = [key, &s] { set(key, numText(s.f) + " " + numText(s.f2)); };
        m.real(util::fmt("%s (Sides)", i18n::tr(label).c_str()), &s.f, f.lo, f.hi, f.step, "%.0f px",
               descOf(util::fmt("%s Left and right.", i18n::tr(f.desc).c_str()), key), write).noSave();
        m.real(util::fmt("%s (Top and Bottom)", i18n::tr(label).c_str()), &s.f2, f.lo, f.hi, f.step, "%.0f px",
               descOf(util::fmt("%s Above and below.", i18n::tr(f.desc).c_str()), key), write).noSave();
        break;
    }
    case K::ScreenPct:
    case K::WidthPct: {
        Slot& s = slot(page);
        float v = firstNumber(valueOf(key), -1.f);
        const bool across = key != "menu_y";
        if (v < 0.f) v = key == "menu_x" ? ui::settings.x : key == "menu_y" ? ui::settings.y : ui::settings.width;
        else if (v > 1.f) v = v / (across ? 1920.f : 1080.f);
        s.i = std::max(int(f.lo), std::min(int(f.hi), int(std::lround(v * 100.f))));
        m.integer(label, &s.i, int(f.lo), int(f.hi), int(f.step), "%d%%", desc, [key, &s] { set(key, util::fmt("%.3f", float(s.i) / 100.f)); }).noSave();
        break;
    }
    case K::Palette: {
        Slot& s = slot(page);
        m.list(label, &s.i, {"Dark", "Deep Black", "Tinted", "Glass"}, desc).noSave().onEnter([&s] {
            const uint32_t acc = colourOf("accent");
            float h = 0, sat = 0, v = 0;
            toHsv(acc, &h, &sat, &v);
            struct C { const char* key; float s, v; int a; };
            static const C kDark[] = {{"panel", .40f, .085f, 0xE6}, {"title_bar", .45f, .055f, 0xF5}, {"breadcrumb", .40f, .11f, 0xF0},
                                      {"description", .45f, .05f, 0xF0}, {"footer", .45f, .035f, 0xF5}, {"banner_top", .65f, .34f, 0xFF},
                                      {"banner_bottom", .60f, .10f, 0xFF}, {"toggle_track", .30f, .20f, 0xFF}, {"text", .06f, .95f, 0xFF},
                                      {"text_dim", .18f, .74f, 0xFF}, {"text_muted", .22f, .50f, 0xFF}};
            static const C kBlack[] = {{"panel", 0.f, .025f, 0xF0}, {"title_bar", 0.f, .01f, 0xFA}, {"breadcrumb", 0.f, .05f, 0xF5},
                                       {"description", 0.f, .015f, 0xF5}, {"footer", 0.f, .0f, 0xFA}, {"banner_top", .75f, .26f, 0xFF},
                                       {"banner_bottom", 0.f, .02f, 0xFF}, {"toggle_track", 0.f, .18f, 0xFF}, {"text", 0.f, .94f, 0xFF},
                                       {"text_dim", 0.f, .68f, 0xFF}, {"text_muted", 0.f, .44f, 0xFF}};
            static const C kTint[] = {{"panel", .60f, .16f, 0xE6}, {"title_bar", .65f, .11f, 0xF5}, {"breadcrumb", .60f, .21f, 0xF0},
                                      {"description", .65f, .10f, 0xF0}, {"footer", .65f, .08f, 0xF5}, {"banner_top", .75f, .46f, 0xFF},
                                      {"banner_bottom", .70f, .16f, 0xFF}, {"toggle_track", .50f, .30f, 0xFF}, {"text", .10f, .97f, 0xFF},
                                      {"text_dim", .30f, .80f, 0xFF}, {"text_muted", .35f, .58f, 0xFF}};
            static const C kGlass[] = {{"panel", .40f, .085f, 0xA0}, {"title_bar", .45f, .055f, 0xC0}, {"breadcrumb", .40f, .11f, 0xB0},
                                       {"description", .45f, .05f, 0xC0}, {"footer", .45f, .035f, 0xC8}, {"banner_top", .65f, .34f, 0xD8},
                                       {"banner_bottom", .60f, .10f, 0xD8}, {"toggle_track", .30f, .20f, 0xFF}, {"text", .06f, .97f, 0xFF},
                                       {"text_dim", .18f, .78f, 0xFF}, {"text_muted", .22f, .55f, 0xFF}};
            const C* set4[] = {kDark, kBlack, kTint, kGlass};
            const C* c = set4[std::max(0, std::min(3, s.i))];
            std::vector<std::pair<std::string, std::string>> puts;
            for (int i = 0; i < 11; ++i) puts.push_back({c[i].key, hexText(fromHsv(h, c[i].s, c[i].v, uint32_t(c[i].a)))});
            puts.push_back({"row_stripe", s.i == 1 ? "#FFFFFF06" : "#FFFFFF07"});
            many(puts);
            static const char* const kNames[] = {"Dark", "Deep Black", "Tinted", "Glass"};
            util::toast("Colors made from your Accent (%s): Undo brings back what you had",
                        i18n::tr(kNames[std::max(0, std::min(3, s.i))]).c_str());
        });
        break;
    }
    case K::Place: {
        Slot& s = slot(page);
        s.b = valueOf("menu_place") != "1";
        m.toggle(label, &s.b, desc, [&s] {
            if (s.b) many({}, {"menu_x", "menu_y", "menu_width"});
            else many({{"menu_x", util::fmt("%.3f", ui::settings.x)}, {"menu_y", util::fmt("%.3f", ui::settings.y)},
                       {"menu_width", util::fmt("%.3f", ui::settings.width)}});
        }).noSave();
        break;
    }
    case K::TypeFont:
        m.action(label, desc, [] {
            const std::string* t = keyText("font");
            ui::textInput("Font name (an installed font, as Arial Black)", t ? *t : std::string(), [](const std::string& v) {
                const std::string n = util::trim(v);
                if (n.empty()) unset("font"); else set("font", n);
                ++g_gen;
            });
        }).val([] { const std::string* t = keyText("font"); return t ? *t : std::string(); });
        break;
    case K::OpenFolder:
        m.action(label, desc, openFolder);
        break;
    case K::SoundNote:
        if (!ui::settings.menuSounds)
            m.info("Menu Sounds Are Off", "Settings > Appearance > Menu Sounds is off: you'll hear a theme's sounds once it's "
                   "on. Enter on a sound plays it anyway.");
        break;
    }
}

// Every key a page's rows set, for Reset This Page.
std::vector<std::string> keysOf(const Section& sec) {
    std::vector<std::string> ks;
    for (const Field& f : sec.fields)
        if (f.key && *f.key) ks.push_back(f.key);
        else if (f.kind == K::Place) ks.insert(ks.end(), {"menu_x", "menu_y", "menu_width"});
        else if (f.kind == K::Palette) ks.insert(ks.end(), {"panel", "title_bar", "breadcrumb", "description", "footer", "banner_top",
                                                             "banner_bottom", "toggle_track", "text", "text_dim", "text_muted", "row_stripe"});
    return ks;
}

void begin(ui::Menu& m, int page) {
    ensureSession();
    g_pages[page].slots.clear();
    g_pages[page].gen = g_gen;
    m.items.clear();
}
// A Studio page when no theme is being edited (its theme was changed meanwhile): the way back to the start.
bool notEditing(ui::Menu& m) {
    if (g_s.on) return false;
    m.info("Nothing to Edit", "The theme you're wearing isn't one you made in the Theme Studio. Go back to Theme Studio: "
           "Edit This Theme makes your own copy of it.");
    return true;
}

void buildSection(ui::Menu& m, size_t i) {
    const int page = g_sectionPages[i];
    begin(m, page);
    if (notEditing(m)) return;
    const Section& sec = sections()[i];
    for (const Field& f : sec.fields) addField(m, page, f);
    m.action("Reset This Page", "Puts everything on this page back to how it was when you opened the theme (Undo brings "
             "your changes back).", [i] { resetKeys(keysOf(sections()[i])); });
}

// A part's page: every property it has, in the order Every Part's letters say.
void buildPart(ui::Menu& m) {
    begin(m, g_part);
    if (notEditing(m)) return;
    const PartInfo& P = kParts[std::max(0, std::min(kPartCount - 1, g_partIdx))];
    const std::string p = P.key, can = P.can;
    auto key = [&](const char* prop) { return p + "_" + prop; };
    auto has = [&](char c) { return can.find(c) != std::string::npos; };
    auto field = [&](const std::string& k, const char* label, K kind, const char* desc, float lo = 0, float hi = 0, float step = 1,
                     const char* const* opts = nullptr, bool autoZero = false) {
        static std::deque<std::string> s_keys;  // the Field keeps a pointer: kept for good (a few hundred short names at most)
        auto it = std::find(s_keys.begin(), s_keys.end(), k);
        const char* kp = it != s_keys.end() ? it->c_str() : s_keys.emplace_back(k).c_str();
        Field f{kp, label, kind, desc, lo, hi, step, opts, nullptr, autoZero};
        addField(m, g_part, f);
    };
    if (has('V')) field(key("visible"), "Show", K::Toggle, "Off hides it.");
    if (has('F')) {
        Slot& s = slot(g_part);
        const std::string fill = valueOf(key("fill"));
        s.i = fill == "solid" ? 1 : fill == "vertical" ? 2 : fill == "horizontal" ? 3 : 0;
        m.list("Fill", &s.i, {"None", "One Color", "Top to Bottom", "Left to Right"},
               "Its background: none, one color, or a gradient of two.", [p, &s] {
                   uint32_t a = colourOf(p + "_top"), b = colourOf(p + "_bottom");
                   if (!(a & 0xFFu)) a = (ui::accent() & 0xFFFFFF00u) | 0x60u;
                   if (!(b & 0xFFu)) b = (a & 0xFFFFFF00u) | 0x18u;
                   const std::vector<std::string> all{p + "_color", p + "_top", p + "_bottom", p + "_left", p + "_right"};
                   switch (s.i) {
                   case 0: many({{p + "_color", "none"}}, all); break;
                   case 1: many({{p + "_color", hexText(a)}}, all); break;
                   case 2: many({{p + "_top", hexText(a)}, {p + "_bottom", hexText(b)}}, all); break;
                   default: many({{p + "_left", hexText(a)}, {p + "_right", hexText(b)}}, all); break;
                   }
               }).noSave();
        if (s.i == 1) field(key("color"), "Color", K::Colour, "Its color.");
        if (s.i == 2) field(key("top"), "Top Color", K::Colour, "The gradient's color at the top."),
                      field(key("bottom"), "Bottom Color", K::Colour, "The gradient's color at the bottom.");
        if (s.i == 3) field(key("left"), "Left Color", K::Colour, "The gradient's color on the left."),
                      field(key("right"), "Right Color", K::Colour, "The gradient's color on the right.");
    }
    if (has('P')) {
        field(key("image"), "Picture", K::Picture, "A picture from the theme's folder, over its fill.");
        if (hasValue(key("image").c_str())) {
            field(key("image_fit"), "Picture Fit", K::Choice, "How the picture fills its place.", 0, 0, 1, kFitOpts);
            field(key("image_opacity"), "Picture Opacity", K::Percent, "How see-through the picture is.", 0, 100, 5);
        }
    }
    if (has('C')) {
        Slot& s = slot(g_part);
        const std::string v = util::trim(valueOf(key("radius")));
        float r[4] = {0, 0, 0, 0};
        {
            std::string t = v;
            for (char& ch : t) if (ch == ',') ch = ' ';
            int n = 0;
            for (const std::string& piece : util::split(t, ' ')) if (!util::trim(piece).empty() && n < 4) r[n++] = firstNumber(piece, 0.f);
            if (n == 1) r[1] = r[2] = r[3] = r[0];
        }
        const float big = std::max(std::max(r[0], r[1]), std::max(r[2], r[3]));
        s.i = big >= 300.f ? 41 : std::max(0, std::min(40, int(std::lround(big))));
        auto on = [&](int c) { return r[c] > 0.f; };
        s.i2 = (on(0) && on(1) && on(2) && on(3)) || big <= 0.f ? 0 : (on(0) && on(1)) ? 1 : (on(2) && on(3)) ? 2 : (on(0) && on(3)) ? 3 : 4;
        auto write = [k = key("radius"), &s] {
            const std::string r0 = s.i >= 41 ? "999" : util::fmt("%d", s.i);
            static const char* const kWhich[] = {"1111", "1100", "0011", "1001", "0110"};
            const char* w = kWhich[std::max(0, std::min(4, s.i2))];
            if (s.i2 == 0) return set(k, r0);
            std::string out;
            for (int c = 0; c < 4; ++c) out += (c ? " " : "") + (w[c] == '1' ? r0 : std::string("0"));
            set(k, out);
        };
        m.integer("Corners", &s.i, 0, 41, 1, "%d px", descOf("Rounded corners (Pill: fully round).", key("radius")), write)
            .noSave()
            .val([&s] { return s.i == 0 ? i18n::tr("Square") : s.i >= 41 ? i18n::tr("Pill") : util::fmt("%d px", s.i); });
        m.list("Which Corners", &s.i2, {"All Four", "Top Two", "Bottom Two", "Left Two", "Right Two"},
               descOf("Which corners are rounded.", key("radius")), write).noSave();
    }
    if (has('B')) {
        field(key("border_color"), "Border", K::Colour, "A border inside its edge (the whole menu's is outside).");
        field(key("border_width"), "Border Width", K::Px, "How thick the border is (0: none).", 0, 8, 0.5f);
    }
    if (has('G')) {
        field(key("shadow_color"), "Glow", K::Colour, "A soft glow or shadow round it.");
        field(key("shadow_size"), "Glow Size", K::Px, "How far it reaches (0: none).", 0, 80, 1);
        field(key("shadow_x"), "Glow Across", K::Px, "Moves the glow right (or left).", -30, 30, 1);
        field(key("shadow_y"), "Glow Down", K::Px, "Moves the glow down (or up): a drop shadow.", -30, 30, 1);
    }
    if (has('T')) field(key("text"), "Text Color", K::Colour, "Its text.");
    if (has('D')) field(key("text_shadow"), "Text Shadow", K::Colour, "A shadow one pixel under its text (None: no shadow).");
    if (has('S')) field(key("text_size"), "Text Size", K::TextPx, "How big its text is, as on a 1080p screen.", 6, 60, 1);
    if (has('L')) field(key("case"), "Letters", K::Choice, "Capitals, lower case or as written.", 0, 0, 1, kCaseOpts);
    if (has('N')) {
        const std::string k = key("font");
        static std::deque<std::string> s_fk;
        auto it = std::find(s_fk.begin(), s_fk.end(), k);
        const char* kp = it != s_fk.end() ? it->c_str() : s_fk.emplace_back(k).c_str();
        addField(m, g_part, Field{kp, "Font", p == "title" ? K::TitleFont : K::Font, "Its text's font."});
    }
    if (has('A')) field(key("align"), "Text Position", K::Choice, "Where its text sits.", 0, 0, 1, kAlignOrDefault);
    if (has('O')) field(key("text_offset"), "Text Nudge", K::Px, "Moves its text down (or up).", -20, 20, 0.5f);
    if (has('H')) field(key("height"), "Height", K::Height, "How tall it is (Auto: its own height).", 0, 250, 1, nullptr, true);
    if (has('W')) field(key("width"), "Width", K::Px, "How wide it is (Auto: its own width).", 0, 400, 1, nullptr, true);
    if (has('X')) field(key("padding_x"), "Text Inset", K::PadX, "How far in from its edge the text starts.", 0, 120, 1, nullptr, true);
    if (has('Y')) field(key("padding_y"), "Inset Top and Bottom", K::PadY, "Room above and below its text.", 0, 60, 1, nullptr, true);
    if (has('M')) field(key("margin"), "Gap", K::Margin, "Room left round its box inside its place.", 0, 30, 1);
    if (has('Z')) field(key("size"), "Size", K::Px, "How big it is (Auto: its own size).", 0, 60, 1, nullptr, true);
    if (has('Q')) field(key("alpha"), "Opacity", K::Percent, "Everything it draws, more or less see-through.", 0, 100, 5);
    if (p == "notify") m.action("Show a Test Notification", "Shows a notification, so you can see it as you change it.",
                                [] { util::toast("This is how Aerosine's notifications look"); });
    m.action(util::fmt("Reset %s", i18n::tr(P.name).c_str()), "Puts this part back to how it was when you opened the theme (Undo brings your "
             "changes back).", [p] { resetPart(p); });
}

void buildParts(ui::Menu& m) {
    begin(m, g_parts);
    if (notEditing(m)) return;
    for (int i = 0; i < kPartCount; ++i)
        m.link(kParts[i].name, g_part, util::fmt("%s  Its keys start with %s_.", i18n::tr(kParts[i].desc).c_str(), kParts[i].key), [i] {
            g_partIdx = i;
            ui::get(g_part).title = kParts[i].name;
        });
}

// ---- The Color page --------------------------------------------------------------------------------------------------------
struct ColourEdit { std::string key, label; int h = 0, s = 0, v = 0, a = 100; uint32_t before = 0; };
ColourEdit g_ce;
std::vector<uint32_t> g_recent;
uint32_t g_clip = 0;
bool g_haveClip = false;
void syncHsv() {
    const uint32_t c = colourOf(g_ce.key);
    float h, s, v;
    toHsv(c, &h, &s, &v);
    g_ce.h = int(std::lround(h)) % 360, g_ce.s = int(std::lround(s * 100.f)), g_ce.v = int(std::lround(v * 100.f));
    g_ce.a = int(std::lround(float(c & 0xFFu) * 100.f / 255.f));
}
void openColour(const std::string& key, const std::string& label) {
    g_ce = ColourEdit{};
    g_ce.key = key, g_ce.label = label;
    g_ce.before = colourOf(key);
    syncHsv();
    ui::get(g_colour).title = label;
}
void setColour(const std::string& v) {
    set(g_ce.key, v);
    syncHsv();
}
void fromSliders() {
    set(g_ce.key, hexText(fromHsv(float(g_ce.h), float(g_ce.s) / 100.f, float(g_ce.v) / 100.f, uint32_t(std::lround(g_ce.a * 2.55f)))));
}
void noteRecent(uint32_t c) {
    g_recent.erase(std::remove(g_recent.begin(), g_recent.end(), c), g_recent.end());
    g_recent.insert(g_recent.begin(), c);
    if (g_recent.size() > 8) g_recent.resize(8);
}
void buildColour(ui::Menu& m) {
    begin(m, g_colour);
    if (notEditing(m)) return;
    const std::string key = g_ce.key;
    m.info("Now", descOf(util::fmt("What %s looks like now. Every change shows on the menu at once.",
                                   i18n::tr(g_ce.label).c_str()), key),
           [] { return colourText(g_ce.key); })
        .swatch([] { return colourOf(g_ce.key); });
    m.integer("Hue", &g_ce.h, 0, 359, 3, "%d", "The color itself, round the rainbow: red, yellow, green, cyan, blue, "
              "magenta and back to red.", fromSliders).noSave();
    m.integer("Saturation", &g_ce.s, 0, 100, 2, "%d%%", "How strong the color is (0: grey).", fromSliders).noSave();
    m.integer("Brightness", &g_ce.v, 0, 100, 2, "%d%%", "How light it is (0: black).", fromSliders).noSave();
    m.integer("Opacity", &g_ce.a, 0, 100, 5, "%d%%", "How see-through it is (0: invisible, 100: solid).", fromSliders).noSave();
    m.action("Type a Color Code", "A code as #FF3EA5 (#RRGGBB), #FF3EA580 (the last two: opacity) or 255, 62, 165.", [] {
        ui::textInput("Color (#RRGGBB, #RRGGBBAA or R, G, B)", hexText(colourOf(g_ce.key)), [](const std::string& v) {
            uint32_t c = 0;
            const std::string t = util::trim(v);
            std::string code = t;
            if (!code.empty() && code[0] != '#' && code.find(',') == std::string::npos) code = "#" + code;  // FF3EA5
            if (!ui::themeColor(code, &c) || util::lower(t) == "accent" || util::lower(t) == "accent2")
                return util::notify("%s isn't a color code: try #FF3EA5", t.c_str());
            setColour(hexText(c));
        });
    }).val([] { return hexText(colourOf(g_ce.key)); });
    if (key != "accent") m.action("Use Accent", "The theme's Accent (and it follows the Accent when that changes).", [] { setColour("accent"); })
                             .swatch([] { return colourOf("accent"); });
    if (key != "accent2" && key != "accent") m.action("Use Accent 2", "The theme's Accent 2 (and it follows it).", [] { setColour("accent2"); })
                             .swatch([] { return colourOf("accent2"); });
    if (key != "accent" && key != "accent2") m.action("None", "See-through: nothing drawn in this color.", [] { setColour("none"); });
    m.action("Copy Color", "Keeps this color, to paste on another color with Paste Color.", [] {
        g_clip = colourOf(g_ce.key), g_haveClip = true;
        util::toast("Copied %s", hexText(g_clip).c_str());
    });
    m.action("Paste Color", "The color you copied last.", [] {
        if (!g_haveClip) return util::toast("Copy a color first");
        setColour(hexText(g_clip));
    }).swatch([] { return g_haveClip ? g_clip : 0u; }).val([] { return g_haveClip ? hexText(g_clip) : i18n::tr("Nothing copied"); });
    m.action("Put It Back", "The color this was when you opened this page.", [] { setColour(hexText(g_ce.before)); })
        .swatch([] { return g_ce.before; });
    for (uint32_t c : g_recent) {
        if (c == colourOf(key)) continue;
        m.action(util::fmt("Recent: %s", hexText(c).c_str()), "A color you picked a moment ago.", [c] { setColour(hexText(c)); }).swatch([c] { return c; });
    }
}

// ---- Export as Workshop Theme --------------------------------------------------------------------------------------------
// Kerosene\exports\<folder>-<version>.zip: the theme as it sits in a mods folder (Kerosene\themes\<folder>\theme.ini and
// the pictures, fonts and sounds its keys name), so it installs by unzipping into the mods folder, and the Workshop takes
// it as a release as it is. Each export of the same theme gets the next version (1.0.0, 1.0.1...). A plain zip (stored,
// no compression): small code, and the pictures and sounds are compressed already.
uint32_t crc32(const std::string& d) {
    static uint32_t table[256];
    static bool made = false;
    if (!made) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
        made = true;
    }
    uint32_t c = 0xFFFFFFFFu;
    for (unsigned char b : d) c = table[(c ^ b) & 0xFFu] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}
bool readAll(const std::wstring& path, std::string* out) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    out->clear();
    char buf[65536];
    for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) out->append(buf, n);
    fclose(f);
    return true;
}
// name/data pairs into a zip (stored entries, UTF-8 names, today's date).
std::string makeZip(const std::vector<std::pair<std::string, std::string>>& files) {
    std::time_t now = std::time(nullptr);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    const uint16_t dosTime = uint16_t(tm.tm_hour << 11 | tm.tm_min << 5 | tm.tm_sec / 2);
    const uint16_t dosDate = uint16_t(std::max(0, tm.tm_year - 80) << 9 | (tm.tm_mon + 1) << 5 | tm.tm_mday);
    std::string out, central;
    auto u16 = [](std::string& s, uint32_t v) { s += char(v & 0xFF), s += char((v >> 8) & 0xFF); };
    auto u32 = [&](std::string& s, uint32_t v) { u16(s, v & 0xFFFF), u16(s, v >> 16); };
    for (const auto& f : files) {
        const uint32_t crc = crc32(f.second), size = uint32_t(f.second.size()), at = uint32_t(out.size());
        u32(out, 0x04034b50u), u16(out, 20), u16(out, 0x0800), u16(out, 0), u16(out, dosTime), u16(out, dosDate);
        u32(out, crc), u32(out, size), u32(out, size), u16(out, uint32_t(f.first.size())), u16(out, 0);
        out += f.first;
        out += f.second;
        u32(central, 0x02014b50u), u16(central, 20), u16(central, 20), u16(central, 0x0800), u16(central, 0);
        u16(central, dosTime), u16(central, dosDate), u32(central, crc), u32(central, size), u32(central, size);
        u16(central, uint32_t(f.first.size())), u16(central, 0), u16(central, 0), u16(central, 0), u16(central, 0), u32(central, 0);
        u32(central, at);
        central += f.first;
    }
    const uint32_t cdAt = uint32_t(out.size()), cdSize = uint32_t(central.size());
    out += central;
    u32(out, 0x06054b50u), u16(out, 0), u16(out, 0), u16(out, uint32_t(files.size())), u16(out, uint32_t(files.size()));
    u32(out, cdSize), u32(out, cdAt), u16(out, 0);
    return out;
}
// The next version for this theme's exports: one more than the newest <folder>-x.y.z.zip there.
std::string nextVersion(const std::wstring& dir, const std::string& folder) {
    int best[3] = {-1, 0, 0};
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*.zip").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const std::string n = util::toUtf8(fd.cFileName);
            int v[3] = {0, 0, 0};
            if (n.size() > folder.size() + 5 && util::lower(n.substr(0, folder.size() + 1)) == util::lower(folder + "-") && std::sscanf(n.c_str() + folder.size() + 1, "%d.%d.%d.zip", &v[0], &v[1], &v[2]) == 3 &&
                std::lexicographical_compare(best, best + 3, v, v + 3))
                std::copy(v, v + 3, best);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    if (best[0] < 0) return "1.0.0";
    return util::fmt("%d.%d.%d", best[0], best[1], best[2] + 1);
}
std::string g_lastExport;
void exportTheme() {
    if (!g_s.on) return;
    // requires_kerosene: 0.13.5 once the theme uses a key from it (an older Kerosene greys it out on the Workshop).
    bool newer = false;
    for (const auto& kv : g_s.keys) {
        const std::string k = util::lower(util::trim(kv.first));
        if (k != "name" && k != "base" && k != "requires_kerosene" && !ui::themeKeyIsLegacy(k)) newer = true;
    }
    if (const std::string* r = keyText("requires_kerosene"); newer && (!r || *r != "0.13.5")) {
        put("requires_kerosene", "0.13.5");
        apply();
        g_s.dirty = true;
    }
    if (g_s.dirty) save();
    const size_t slash = g_s.file.find('/');
    const std::string folder = g_s.file.compare(0, 4, "dir:") == 0 && slash != std::string::npos ? g_s.file.substr(4, slash - 4) : themeName();
    // theme.ini, then every file a key names that's in the folder (each once).
    std::vector<std::pair<std::string, std::string>> files;
    std::string data;
    if (!readAll(g_s.path, &data)) return util::notify("Couldn't read %s", util::toUtf8(g_s.path).c_str());
    const std::string base = "Aerosine/themes/" + folder + "/";
    files.push_back({base + "theme.ini", data});
    std::set<std::string> taken{"theme.ini"};
    uint64_t total = data.size();
    std::vector<std::string> missing, notTaken;
    static const char* const kWorkshop[] = {".png", ".jpg", ".jpeg", ".gif", ".ttf", ".otf", ".wav", ".mp3"};
    for (const auto& kv : g_s.keys) {
        const std::string v = fileOf(kv.second);
        if (!isFileKey(v) || v.find_first_of("\\/:") != std::string::npos) continue;  // a file in the folder, by its name
        if (!taken.insert(util::lower(v)).second) continue;
        if (!readAll(g_s.dir + util::toWide(v), &data)) { missing.push_back(v); continue; }
        const std::string ext = util::lower(v.substr(v.find_last_of('.')));
        bool ok = false;
        for (const char* e : kWorkshop) ok = ok || ext == e;
        if (!ok) notTaken.push_back(v);
        total += data.size();
        files.push_back({base + v, data});
    }
    const std::wstring dir = util::dataDir() + L"exports\\";
    CreateDirectoryW(dir.substr(0, dir.size() - 1).c_str(), nullptr);
    const std::string version = nextVersion(dir, folder);
    const std::string name = folder + "-" + version + ".zip";
    if (!util::writeFile(dir + util::toWide(name), makeZip(files))) return util::notify("Couldn't write Aerosine\\exports\\%s", name.c_str());
    g_lastExport = name;
    std::string warn;
    if (!missing.empty()) warn += util::fmt(" %d file(s) it names aren't in its folder (%s).", int(missing.size()), missing[0].c_str());
    if (!notTaken.empty()) warn += util::fmt(" The Workshop won't take %s (a BMP: save it as PNG).", notTaken[0].c_str());
    if (total > 8u * 1024u * 1024u) warn += i18n::tr(" It's over the Workshop's 8 MB for a theme.");
    if (files.size() > 64) warn += i18n::tr(" It's over the Workshop's 64 files.");
    util::notify("Exported Aerosine\\exports\\%s: upload it on kerosene.gg/workshop, or unzip it into a mods folder.%s", name.c_str(), warn.c_str());
}
void openExports() {
    const std::wstring dir = util::dataDir() + L"exports\\";
    CreateDirectoryW(dir.substr(0, dir.size() - 1).c_str(), nullptr);
    using ShellExec = void*(WINAPI*)(HWND, const wchar_t*, const wchar_t*, const wchar_t*, const wchar_t*, int);
    HMODULE sh = LoadLibraryW(L"shell32.dll");
    auto fn = sh ? reinterpret_cast<ShellExec>(reinterpret_cast<void*>(GetProcAddress(sh, "ShellExecuteW"))) : nullptr;
    if (!fn || reinterpret_cast<intptr_t>(fn(nullptr, L"open", dir.c_str(), nullptr, nullptr, 1)) <= 32)
        util::notify("Couldn't open the folder: it's %s", util::toUtf8(dir).c_str());
}

// ---- The Theme Studio page -------------------------------------------------------------------------------------------------
void deleteStudioTheme(const std::string& file) {
    const auto t = ui::themeRef(ui::settings.accent);
    if (!g_s.on || !t.folder || t.file != file || g_s.file != file || t.path != g_s.path) return;
    const auto root = ui::themesFolder();
    if (root.empty() || t.dir.compare(0, root.size(), root) != 0) return;
    const auto name = t.dir.substr(root.size());
    if (name.size() < 2 || name.back() != L'\\') return;
    const auto leaf = name.substr(0, name.size()-1);
    const auto src = root + leaf;
    if (leaf.back() == L'.' || leaf.back() == L' ' || leaf.find_first_of(L"\\/:") != std::wstring::npos ||
        t.path != src + L"\\theme.ini" || !isStudioFile(t.path)) return;
#ifdef _WIN32
    for (const auto& p : {src, t.path, root.substr(0, root.size()-1)}) {
        const DWORD attr = GetFileAttributesW(p.c_str());
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_REPARSE_POINT))
            return util::notify("Can't delete a linked theme folder");
    }
#endif
    const double now = util::now();
    if (deleteTarget != file || now > deleteUntil) {
        deleteTarget = file;
        deleteUntil = now + 4.0;
        return util::notify("Press again to permanently delete %s and all its files", themeName().c_str());
    }
    deleteTarget.clear();
    namespace fs = std::filesystem;
    std::error_code ec;
#ifdef _WIN32
    const fs::path folder(src);
    // Reject junctions and other reparse points before removing any files.
    for (fs::recursive_directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
        const DWORD attr = GetFileAttributesW(it->path().c_str());
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_REPARSE_POINT))
            return util::notify("Can't delete a linked theme folder");
    }
    if (ec) return util::notify("Couldn't read the theme folder");
#else
    const fs::path folder(simPath(src.c_str()));
#endif
    const themedelete::Result done = themedelete::removeTheme(folder);
    if (done.why)
        util::log("theme: deleting %s: %s: error %d (%s); %d file(s) left, folder %s", file.c_str(), done.whyFile.c_str(),
                  done.why.value(), done.why.message().c_str(), done.left, done.folderLeft ? "left" : "gone");
    if (!done.deleted) return util::notify("Couldn't delete the theme (Windows error %d). Nothing was deleted.", done.why.value());
    g_s.dirty = false;  // Don't save pending edits back into the deleted folder.
    endSession();
    ui::settings.accent = ui::Settings{}.accent;
    ui::reloadThemes();
    settingsm::save();
    if (done.left) util::notify("Theme deleted. Files still in use go when you next start the game.");
    else util::notify("Theme permanently deleted");
}

void buildMain(ui::Menu& m) {
    begin(m, g_main);
    const int worn = ui::settings.accent;
    const ui::ThemeRef t = ui::themeRef(worn);
    if (!g_s.on) {
        m.info("You're Wearing", "The theme you have on now. Settings > Appearance > Theme picks another.", [] {
            return ui::themeRef(ui::settings.accent).name;
        });
        m.action("Edit This Theme", util::fmt("Makes your own copy of %s in a folder of its own and puts it on: change "
                 "anything, and it shows at once. %s itself stays as it is.", t.name.c_str(), t.name.c_str()),
                 [] { makeTheme(ui::settings.accent, false, ""); });
        m.action("New From Blank", "A new theme from Aerosine's own look (Vice Violet), to build up from scratch.",
                 [] { makeTheme(0, true, ""); });
        for (int i = 0; i < ui::themeCount(); ++i) {
            const ui::ThemeRef r = ui::themeRef(i);
            if (!r.folder || !isStudioFile(r.path)) continue;
            const std::string file = r.file;
            m.action(util::fmt("Edit %s", r.name.c_str()), "A theme you made here: puts it on and opens it.", [file] { wear(file); ++g_gen; });
        }
        m.info("How It Works", "Your theme is a folder in Aerosine\\themes with a theme.ini and its pictures, fonts and sounds. "
               "Every change shows at once and is saved a second later; Undo and Redo (Ctrl+Z, Ctrl+Y) go back up to 50 "
               "changes. Share it: zip the folder, or put it on the Workshop.");
        return;
    }
    m.action("Theme Name", "Its name in the Theme list. Enter types a new one.", [] {
        ui::textInput("Theme name", themeName(), [](const std::string& v) {
            const std::string n = util::trim(v);
            if (n.empty()) return;
            set("name", n);
            ui::reloadThemes();
            ++g_gen;
        });
    }).val(themeName);
    const auto& secs = sections();
    for (size_t i = 0; i < secs.size(); ++i) m.link(secs[i].title, g_sectionPages[i], secs[i].desc);
    m.link("Every Part", g_parts, "Every property of every part of the menu, one page per part: full control.");
    m.action("Undo", "Goes back one change (up to 50). Ctrl+Z on any Theme Studio page does it too.", undo)
        .val([] { return g_s.undo.empty() ? i18n::tr("Nothing") : util::fmt("%d", int(g_s.undo.size())); });
    m.action("Redo", "Brings back what Undo took away. Ctrl+Y on any Theme Studio page does it too.", redo)
        .val([] { return g_s.redo.empty() ? i18n::tr("Nothing") : util::fmt("%d", int(g_s.redo.size())); });
    m.action("Revert All Changes", "The theme as it was when you opened it here (Undo brings your changes back).", [] {
        if (g_s.keys == g_s.start) return util::toast("Nothing changed since you opened the theme");
        snapshot("");
        g_s.keys = g_s.start;
        changed();
        ++g_gen;
        util::toast("Back to how it was when you opened it");
    });
    m.action("Open Theme Folder", "Opens the theme's folder in Windows: put pictures, fonts and sounds in it, then pick them "
             "on Pictures, Text & Fonts and Sounds.", openFolder);
    m.action("Duplicate Theme", "A copy of this theme in a new folder, put on to change, so you can try something and keep "
             "this one as it is.", [] {
        flush();
        makeTheme(ui::settings.accent, false, themeName() + i18n::tr(" Copy"));
    });
    m.action("Export as Workshop Theme", "A zip of your theme in Aerosine\\exports, laid out like a mods folder: upload it on "
             "kerosene.gg/workshop, send it to a friend, or unzip it into a mods folder. Each export is the next version "
             "(1.0.0, 1.0.1...). It also sets requires_kerosene when the theme needs this Aerosine.", exportTheme)
        .val([] { return g_lastExport; });
    m.action("Open Exports Folder", "Opens Aerosine\\exports in Windows, where Export as Workshop Theme puts its zips.", openExports);
    m.action("Delete This Theme", "Press twice within 4 seconds to permanently delete this theme folder and all its files. This cannot be undone.",
             [file = g_s.file] { deleteStudioTheme(file); }).markNew("0.15.0");
    m.info("Saved", util::fmt("Saved a second after every change, to %s. Aerosine\\themes\\README.txt has "
           "every key, to change the file by hand too.", util::toUtf8(g_s.path).c_str()), [] {
        return g_s.failed ? i18n::tr("Couldn't save") : g_s.dirty ? i18n::tr("Saving...") : i18n::tr("Saved");
    });
}

// ---- The file --------------------------------------------------------------------------------------------------------------
std::string fileText() {
    std::string out = std::string(kMark) + ": Settings > Appearance > Theme Studio.\n"
                      "# The Studio writes this file again as you change the theme there: its comments and the order of its keys\n"
                      "# aren't kept. Change it by hand too if you like (Aerosine applies it within a second). Every key:\n"
                      "# Aerosine\\themes\\README.txt.\n";
    std::vector<bool> done(g_s.keys.size(), false);
    auto line = [&](size_t i) { out += g_s.keys[i].first + " = " + g_s.keys[i].second + "\n"; done[i] = true; };
    for (const char* top : {"name", "base", "requires_kerosene"})
        for (size_t i = 0; i < g_s.keys.size(); ++i)
            if (!done[i] && util::lower(util::trim(g_s.keys[i].first)) == top) line(i);
    auto group = [&](const std::string& title, const std::function<bool(const std::string&)>& mine) {
        bool head = false;
        for (size_t i = 0; i < g_s.keys.size(); ++i) {
            if (done[i] || !mine(g_s.keys[i].first)) continue;
            if (!head) out += "\n# " + title + "\n", head = true;
            line(i);
        }
    };
    const auto& secs = sections();
    for (size_t s = 1; s < secs.size(); ++s) {  // Quick Look's keys are on the pages after it too
        std::set<std::string> ids;
        for (const Field& f : secs[s].fields) if (f.key && *f.key) ids.insert(idOf(f.key));
        if (secs[s].title == std::string("Size & Position")) ids.insert({"menu_x", "menu_y", "menu_width"});
        group(secs[s].title, [&](const std::string& k) { return ids.count(idOf(k)) > 0; });
    }
    for (int p = 0; p < kPartCount; ++p) {
        const std::string pre = std::string(kParts[p].key) + "_";
        group(kParts[p].name, [&](const std::string& k) {
            const std::string id = idOf(k);
            if (id.compare(0, pre.size(), pre) != 0) return false;
            for (int q = 0; q < kPartCount; ++q) {  // a longer part's key (row_alt_ is not row_)
                const std::string o = std::string(kParts[q].key) + "_";
                if (o.size() > pre.size() && id.compare(0, o.size(), o) == 0) return false;
            }
            return true;
        });
    }
    group("More", [](const std::string&) { return true; });
    return out;
}

std::set<int> studioPages() {
    std::set<int> s{g_main, g_parts, g_part, g_colour};
    for (int p : g_sectionPages) s.insert(p);
    return s;
}
int g_lastPage = -1;
std::string g_wornSeen = "?";  // the theme worn when a Studio page last looked
}  // namespace

void flush() {
    if (g_s.on && g_s.dirty) save();
}

int buildMenu() {
    if (g_main >= 0) return g_main;
    // What a deleted theme left behind because it was still in use (Delete This Theme).
#ifdef _WIN32
    const std::filesystem::path themes(ui::themesFolder());
#else
    const std::filesystem::path themes(simPath(ui::themesFolder().c_str()));
#endif
    if (const int n = themedelete::sweep(themes)) util::log("theme: finished deleting %d theme folder(s)", n);
    g_main = ui::create("Theme Studio");
    auto setup = [](int id, std::function<void(ui::Menu&)> fn) {
        ui::Menu& m = ui::get(id);
        m.remember = false;
        m.noSearch = true;  // its rows only mean something while a theme is open in it
        m.rebuild = std::move(fn);
    };
    setup(g_main, buildMain);
    for (size_t i = 0; i < sections().size(); ++i) {
        const int id = ui::create(sections()[i].title);
        g_sectionPages.push_back(id);
        setup(id, [i](ui::Menu& m) { buildSection(m, i); });
    }
    g_parts = ui::create("Every Part");
    setup(g_parts, buildParts);
    g_part = ui::create("Part");
    setup(g_part, buildPart);
    g_colour = ui::create("Color");
    setup(g_colour, buildColour);
    return g_main;
}

void tick(double now) {
    // The theme was changed (Appearance > Theme, or its file went away): the Studio lets go of the one it had.
    if (g_s.on && ui::themeFile(ui::settings.accent) != g_s.file) endSession();
    if (g_s.on && g_s.dirty && now >= g_s.saveAt) save();
    if (g_s.on && !ui::isOpen() && g_s.dirty) save();  // the menu closed: at once
    // Changed by hand while the Studio has it: read again (once it has nothing of its own waiting).
    if (g_s.on && now >= g_s.nextPoll) {
        g_s.nextPoll = now + 1.0;
        FILETIME t{};
        if (!g_s.dirty && fileTimeOf(g_s.path, &t) && !sameTime(t, g_s.wrote)) {
            util::Ini ini;
            if (ui::themeKeys(ui::settings.accent, &ini) && ini.kv != g_s.keys) {
                snapshot("");
                g_s.keys = ini.kv;
                apply();
                ++g_gen;
                util::toast("Theme Studio: %s changed on disk, so it was read again (Undo goes back)", themeName().c_str());
            }
            g_s.wrote = t;
        }
    }
    const int cur = ui::isOpen() ? ui::currentMenu() : -1;
    const bool here = cur >= 0 && studioPages().count(cur) > 0;
    // The Color page left: the colour it ended on is a recent one.
    if (g_lastPage == g_colour && cur != g_colour && g_s.on && !g_ce.key.empty()) {
        const uint32_t c = colourOf(g_ce.key);
        if (c != g_ce.before && (c & 0xFFu)) noteRecent(c);
    }
    g_lastPage = cur;
    if (!here || ui::textInputActive()) return;
    // Another theme put on while a Studio page is open (Undo can't do it, Appearance > Theme can): its own pages.
    if (const std::string w = ui::themeFile(ui::settings.accent); w != g_wornSeen) {
        g_wornSeen = w;
        ensureSession();
        ++g_gen;
    }
    if (g_s.on && (ui::modsNow() & ui::kModCtrl)) {
        if (ui::keyPressed('Z')) undo();
        else if (ui::keyPressed('Y')) redo();
    }
    if (g_pages[cur].gen != g_gen) ui::refresh();  // changed from elsewhere (Undo, a palette, a reset): show it again
}

}  // namespace studio
