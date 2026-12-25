// The game's own Pricedown (0.15.0), for the page titles, the picture card's names and addons' KEROSENE_FONT_PRICEDOWN.
//
// Kerosene ships no letters: ViceHook draws them from the outlines in the player's own game files (data.rpf), as one
// distance field picture (gameAtlasSdf) that drawImagePartSdf makes sharp at any size and in any colour. ViceHook 0.32.0
// and later read the files by themselves; 0.20.0 to 0.31.0 need vicerpf.exe for it. The first call starts it, on
// ViceHook's own thread, and it takes well under a second. Until it's ready, or when it can't be had, can() says no and
// the text is drawn in the menu's font; ViceHook.log says why, once.
//
// GTA VI's Pricedown has one set of letters: "A" and "a" are the same picture, most as tall as a digit, b, d and h taller
// and g, q and y with a tail. It also has the accented letters of French, German, Italian, Spanish, Portuguese and Polish, and
// Cyrillic.
//
// The letters get a black outline and a small shadow here. All outlines are drawn before the first letter, so a letter
// never lies under its neighbour's outline.
#include "kerosene.h"

#include <cmath>
#include <type_traits>
#include <unordered_map>

namespace gamefont {
namespace {

const char* const kFont = "pricedown";
// In cap heights: the outline, the shadow's distance and the space added between letters (the game's font sets them so
// close that outlined ones would run together).
constexpr float kOutline = 0.085f, kShadow = 0.06f, kSpace = 0.045f;

struct Api {
    int (*sdf)(const char*, int*, int*, int*, float*, float*) = nullptr;
    int (*error)(const char*, char*, int) = nullptr;
    BOOL (*glyph)(const char*, const char*, uint32_t, VhAtlasPlace*) = nullptr;
    void (*part)(int, float, float, float, float, float, float, float, float, uint32_t, float) = nullptr;
    double tried = -1e9;
    bool all() const { return sdf && error && glyph && part; }
} g_api;

std::unordered_map<uint32_t, VhAtlasPlace> g_letters;  // by code point
const VhAtlasPlace* letter(uint32_t code) {
    const auto it = g_letters.find(code);
    return it == g_letters.end() ? nullptr : &it->second;
}
// The code point of UTF-8 text at i, which moves past it; a byte that isn't UTF-8 is U+FFFD (no font letter).
uint32_t next(const std::string& s, size_t& i) {
    const unsigned char a = (unsigned char)s[i++];
    const int more = a < 0x80 ? 0 : a >= 0xC2 && a < 0xE0 ? 1 : a >= 0xE0 && a < 0xF0 ? 2 : a >= 0xF0 && a < 0xF5 ? 3 : -1;
    if (more <= 0) return more ? 0xFFFD : a;
    uint32_t code = a & (0x3F >> more);
    for (int k = 0; k < more; ++k) {
        if (i >= s.size() || ((unsigned char)s[i] & 0xC0) != 0x80) return 0xFFFD;
        code = code << 6 | ((unsigned char)s[i++] & 0x3F);
    }
    return code;
}
int g_state = 0;  // 0 not yet, 1 ready, -1 not to be had
int g_tex = -1;
float g_cap = 1.f, g_spread = 1.f;  // the height of most letters and the field's reach, in the picture's pixels

void fail(const std::string& why) {
    g_state = -1;
    util::log("the game's Pricedown isn't available, so titles use the menu's font: %s", why.c_str());
}

bool resolve() {
    if (g_api.all()) return true;
    const double now = util::now();
    if (now - g_api.tried < 5.0 && now >= g_api.tried) return false;
    g_api.tried = now;
    HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    if (!m) return false;
    auto find = [&](const char* name, auto& out) {
        out = reinterpret_cast<std::remove_reference_t<decltype(out)>>(reinterpret_cast<void*>(GetProcAddress(m, name)));
    };
    find("gameAtlasSdf", g_api.sdf);
    find("gameAtlasSdfError", g_api.error);
    find("gameAtlasSdfGlyph", g_api.glyph);
    find("drawImagePartSdf", g_api.part);
    if (!g_api.all()) fail("it needs ViceHook 0.20.0 or later");
    return g_api.all();
}

// Where the game is, for ViceHook: it looks in fewer places than Kerosene (vpreview.cpp also goes through the files the game
// has open), and it looks once. So Kerosene's answer is waited for, 10 s at most, and lent to it as VICEHOOK_GAME_DIR, the
// name it reads, until the letters are there. A name that is set already, or ViceHook.ini's [vicerpf] game=, wins.
#ifdef _WIN32
const wchar_t* const kDirName = L"VICEHOOK_GAME_DIR";
bool g_lent = false;
bool folderKnown() {
    static bool done = false;
    static double since = -1.0;
    if (done) return true;
    if (GetEnvironmentVariableW(kDirName, nullptr, 0)) return done = true;
    if (since < 0.0) since = util::now();
    std::wstring dir = vpreview::gameFolder();
    if (dir.empty() && vpreview::gameFolderLooking() && util::now() - since < 10.0) return false;
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    if (!dir.empty() && util::fileExists(dir + L"\\data.rpf") && util::fileExists(dir + L"\\game_scarlett_master.exe"))
        g_lent = SetEnvironmentVariableW(kDirName, dir.c_str()) != FALSE;
    return done = true;
}
void takeBack() {
    if (g_lent) SetEnvironmentVariableW(kDirName, nullptr);
    g_lent = false;
}
#else
bool folderKnown() { return true; }
void takeBack() {}
#endif

}  // namespace

bool ready() {
    if (g_state) return g_state > 0;
    if (!resolve() || !folderKnown()) return false;
    float spread = 0.f;
    const int st = g_api.sdf(kFont, &g_tex, nullptr, nullptr, nullptr, &spread);
    if (st == 0) return false;  // being made: asked again next frame
    takeBack();
    if (st < 0) {
        char why[512] = {};
        g_api.error(kFont, why, sizeof why);
        fail(why + (getHookVersion() < 0x002000 ? std::string(" (ViceHook 0.32.0 and later don't need vicerpf)") : std::string()));
        return false;
    }
    // Latin with its accents, Cyrillic, and punctuation
    for (const auto& range : {std::pair<uint32_t, uint32_t>{0x20, 0x2DD}, {0x400, 0x45F}, {0x2010, 0x2044}, {0x2116, 0x2122}})
        for (uint32_t c = range.first; c <= range.second; ++c) {
            VhAtlasPlace at{};
            if (g_api.glyph(kFont, kFont, c, &at)) g_letters[c] = at;
        }
    const int found = int(g_letters.size());
    const VhAtlasPlace* flat = letter('0');  // as tall as most letters: H isn't, its shape is an h with the tall stem
    g_spread = spread;
    g_cap = flat ? flat->originY - spread : 0.f;
    if (!(g_cap > 1.f) || !(spread > 0.f) || !letter('A')) {
        fail("its letters couldn't be read");
        return false;
    }
    if (!letter(' ')) g_letters[' '] = VhAtlasPlace{0, 0, 0, 0, 0.f, 0.f, g_cap * 0.35f};
    g_state = 1;
    util::log("titles use the game's own Pricedown (%d letters)", found);
    return true;
}

// Translated text goes in the menu's font whole when a letter of it is missing here.
bool can(const std::string& s) {
    if (!ready()) return false;
    for (size_t i = 0; i < s.size();)
        if (!letter(next(s, i))) return false;
    return true;
}

float width(const std::string& s, float track) {
    float w = 0.f;
    for (size_t i = 0; i < s.size();) {
        const uint32_t c = next(s, i);
        const VhAtlasPlace* p = letter(c);
        if (!p) continue;
        w += p->advance / g_cap;
        if (i < s.size()) w += kSpace + (c == ' ' ? 0.f : track);
    }
    return w;
}

void draw(const std::string& s, float x, float base, float cap, float track, uint32_t rgba, float winW, float winH) {
    if (!ready() || !(cap > 0.f) || !(winW > 0.f) || !(winH > 0.f)) return;
    // ViceHook keeps a picture of each letter per colour, so a fade goes in eighths: a few pictures, not one a frame.
    const float a = std::ceil(float(rgba & 0xFF) / 255.f * 8.f) / 8.f;
    if (a <= 0.f) return;
    const float k = cap / g_cap;
    auto pass = [&](float dx, float dy, uint32_t color) {
        float pen = x + dx;
        for (size_t i = 0; i < s.size();) {
            const uint32_t c = next(s, i);
            const VhAtlasPlace* at = letter(c);
            if (!at) continue;
            const VhAtlasPlace& p = *at;
            if (c != ' ' && p.w > 0 && p.h > 0)
                g_api.part(g_tex, float(p.x), float(p.y), float(p.w), float(p.h), (pen - p.originX * k) / winW,
                           (base + dy - p.originY * k) / winH, float(p.w) * k / winW, float(p.h) * k / winH, color, g_spread);
            pen += p.advance * k + kSpace * cap + (c == ' ' ? 0.f : track * cap);
        }
    };
    // The outline's copies lie over each other: each a share of the opacity, so a faded title's outline fades too.
    const float share = a >= 1.f ? 1.f : 1.f - std::pow(1.f - a, 0.25f);
    const uint32_t black = uint32_t(std::lround(share * 255.f));
    const float o = kOutline * cap, d = o * 0.7071f, sh = kShadow * cap;
    const float at[9][2] = {{sh + d, sh + d}, {-o, 0.f}, {o, 0.f}, {0.f, -o}, {0.f, o}, {-d, -d}, {d, -d}, {-d, d}, {d, d}};
    for (const auto& p : at) pass(p[0], p[1], &p == &at[0] ? black * 3 / 5 : black);  // the shadow first, softer
    pass(0.f, 0.f, (rgba & 0xFFFFFF00u) | uint32_t(std::lround(a * 255.f)));
}

}  // namespace gamefont
