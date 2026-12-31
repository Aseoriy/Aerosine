// Kerosene - menu engine: theme, drawing, navigation, input, text entry.
//
// Input comes from ViceHook's keyboard handler, not GetAsyncKeyState: while a plugin blocks the game's
// input, ViceHook's GetAsyncKeyState hook answers "nothing pressed" to every caller except ViceHook
// itself (vicehook/src/input.cpp), plugins included. The handler is fed from the real key state, only
// while the game window has focus, once per game frame.
//
// Translations (0.10.0): menu text translated where items are made and drawn, wide-character widths and cuts,
// non-Latin titles in the normal font, by xuanwoa (github.com/xuanwoa, pull request #15).
//
// 0.13.0: text boxes with a caret, held keys repeating and the keyboard layout's characters, typed into in place on a
// page (Search All), and kept from everything else while open (the game window's key messages too); rows named by where
// they are (RowRef, each page's chain of links) for Favorites and Search All; / and = as the menu's keys.
#include "kerosene.h"
#include "tap_rescue.h"
#include "menu_press.h"
#include "window_chain.h"
#include "dpad_axis.h"
#include "menu_stack.h"
#include "row_step.h"
#if defined(_WIN32) && defined(_MSC_VER)
#include <xinput.h>  // 0.14.2 (#335): the pad tap thread's XINPUT_STATE (no import: looked up by ordinal)
#endif
#include "toast_layout.h"
#include <atomic>
#include <cctype>
#include <cstring>
#include <cwchar>
#include <initializer_list>
#include <iterator>
#include <sstream>
#include <type_traits>

#include <deque>
#include <fstream>
#include <map>
#include <unordered_set>
#include <mutex>

namespace ui {

Settings settings;

// ---------------------------------------------------------------------------------------------
//  Theme
// ---------------------------------------------------------------------------------------------
namespace {
constexpr uint32_t WithA(uint32_t c, uint32_t a) { return (c & 0xFFFFFF00u) | (a & 0xFFu); }

uint32_t LerpColor(uint32_t a, uint32_t b, float t) {
    uint32_t out = 0;
    for (int sh = 0; sh <= 24; sh += 8) {
        float ca = float((a >> sh) & 0xFF), cb = float((b >> sh) & 0xFF);
        out |= uint32_t(ca + (cb - ca) * t + 0.5f) << sh;
    }
    return out;
}

struct Accent { const char* name; uint32_t primary, secondary; };
const Accent kAccents[] = {
    {"Vice Violet", 0xA66BFFFF, 0xFF5FA8FF},
    {"Neon Pink", 0xFF3EA5FF, 0x2EE6FFFF},
    {"Ocean Cyan", 0x2EE6FFFF, 0xFF3EA5FF},
    {"Sunset Drive", 0xFF8A3DFF, 0xFF3E7EFF},
    {"Miami Mint", 0x3CF5BEFF, 0x2EE6FFFF},
    {"Christmas (Limited)", 0xFF3B4EFF, 0x34D67AFF},  // holiday edition: red-green banner, snow, candy-cane title bar
};

// Everything a theme file (Kerosene\themes\*.ini) can set. X(variable, default, key in the theme file).
// The built-in themes use these defaults; a custom theme starts from them and overrides what it lists.
#define KEROSENE_THEME_COLORS(X) \
    X(BannerTop, 0x2A1450FF, "banner_top") X(BannerBottom, 0x0F0A1CFF, "banner_bottom") \
    X(TitleBar, 0x0A0713F5, "title_bar") X(CrumbBar, 0x140E22F0, "breadcrumb") X(Panel, 0x0E0A17E0, "panel") \
    X(RowStripe, 0xFFFFFF07, "row_stripe") X(DescBg, 0x0A0712F0, "description") X(FooterBg, 0x07050DF5, "footer") \
    X(Track, 0xFFFFFF16, "scrollbar") X(Text, 0xE9E4F5FF, "text") X(TextSel, 0xFFFFFFFF, "text_selected") \
    X(TextDim, 0xA59CBDFF, "text_dim") X(TextMuted, 0x6E6585FF, "text_muted") X(Shadow, 0x000000B0, "text_shadow") \
    X(On, 0x3CF5BEFF, "toggle_on") X(Off, 0x857C99FF, "toggle_off") X(TrackOff, 0x2C2639FF, "toggle_track") \
    X(Exp, 0xFFB547FF, "badge_exp") X(NA, 0x7A7290FF, "badge_na") X(Border, 0x00000000, "border_color") \
    X(New, 0x00000000, "badge_new") /* 0: the theme's accent */ \
    X(SelectedArrow, 0x00000000, "selected_arrow") /* 0: arrow_text, else the accent */ \
    X(Sel, 0x00000000, "selection_color") X(Glow, 0x00000000, "glow_color")
#define KEROSENE_THEME_SIZES(X) \
    X(BannerH, 0.088f, "banner_height") X(TitleH, 0.036f, "title_height") X(CrumbH, 0.024f, "breadcrumb_height") \
    X(RowH, 0.0335f, "row_height") X(PadX, 0.012f, "padding") X(FooterRowH, 0.021f, "footer_row_height") \
    X(TextTitle, 0.022f, "text_title") X(TextRow, 0.0180f, "text_row") X(TextDesc, 0.0150f, "text_description") \
    X(TextSmall, 0.0135f, "text_small") X(TextFooter, 0.0125f, "text_footer") X(BorderPx, 0.f, "border_width") \
    X(GlowPx, 0.f, "glow_size")
namespace th {
#define X(v, d, k) uint32_t v = d;
KEROSENE_THEME_COLORS(X)
#undef X
#define X(v, d, k) float v = d;
KEROSENE_THEME_SIZES(X)
#undef X
int MaxVisible = 11;
constexpr float SliderBoxW = 0.076f, ListBoxW = 0.104f;
constexpr float TitleAspect = 1024.0f / 128.0f;   // Kerosene\titles\*.png canvas
// Segoe UI (ViceHook's overlay font): baseline 1.079 em below the box top, cap height 0.70 em.
constexpr float CapCentre = 0.74f;
}  // namespace th
}  // namespace

const char* const kAccentNames[] = {"Vice Violet", "Neon Pink", "Ocean Cyan", "Sunset Drive", "Miami Mint", "Christmas (Limited)"};
const int kAccentCount = 6;
const int kChristmasAccent = 5;
constexpr uint32_t kXmasBannerTop = 0x7A1426FF, kXmasBannerBottom = 0x0D2617FF;  // its red-green banner

// ---- custom themes: Kerosene\themes\*.ini (see themes\README.txt) ----
namespace {
// file: "x.ini" in themes\, "dir:<folder>/theme.ini" (0.13.5: a theme in its own folder in themes\), or
// "<addon id>/x.ini" in the addon's own themes folder
struct CustomTheme { std::string file, name; };
std::vector<CustomTheme> g_custom;
int g_applied = -1;                 // settings.accent the th:: values were last built for
std::string g_appliedFile;
FILETIME g_appliedTime{};
std::vector<std::pair<std::wstring, FILETIME>> g_appliedFiles;  // the theme's file and those it imports (0.13.5)
double g_nextWatch = 0;
uint32_t g_acc = 0, g_acc2 = 0;
struct ThemeLook {
    bool snow = false, candy = false, stripes = true, bannerLines = true, site = true, version = true,
         pageTitles = true, selBar = true;
    int logo = -1, banner = -1, background = -1, selection = -1, description = -1, footer = -1;
    float logoAspect = 1.f, logoScale = 1.f, bannerAlpha = 1.f, backgroundAlpha = 1.f, selectionAlpha = 1.f;
};
ThemeLook g_look;
std::map<std::string, int> g_texCache;
struct GifInfo { int frames = 0, ms = 0; double retry = 0; };  // a picture's frames (themeImage, 0.13.5)
std::map<int, GifInfo> g_gifs;
std::wstring themesDir() { return util::dataDir() + L"themes\\"; }
// Where a theme file (and the images next to it) lives.
std::wstring themeDirOf(const std::string& file) {
    const size_t s = file.find('/');
    // 0.13.5: a Workshop theme ("ws:<id>/x.ini"), or the one being previewed ("wsp:<id>/x.ini")
    if (s != std::string::npos && (file.compare(0, 3, "ws:") == 0 || file.compare(0, 4, "wsp:") == 0))
        return workshop::themeDirFor(file.substr(0, s));
    if (s != std::string::npos && file.compare(0, 4, "dir:") == 0) return themesDir() + util::toWide(file.substr(4, s - 4)) + L"\\";
    return s == std::string::npos ? themesDir() : util::dataDir() + L"addons\\" + util::toWide(file.substr(0, s)) + L"\\themes\\";
}
std::wstring themePathOf(const std::string& file) {
    const size_t s = file.find('/');
    return themeDirOf(file) + util::toWide(s == std::string::npos ? file : file.substr(s + 1));
}
std::wstring g_imageDir;  // the applied theme's folder: its images are found there

bool parseColor(std::string v, uint32_t* out) {
    v = util::trim(v);
    if (v.empty()) return false;
    if (v[0] == '#') {
        v = v.substr(1);
        if (v.size() != 6 && v.size() != 8) return false;
        for (char c : v) if (!isxdigit(uint8_t(c))) return false;
        uint32_t x = uint32_t(strtoul(v.c_str(), nullptr, 16));
        *out = v.size() == 6 ? (x << 8 | 0xFF) : x;
        return true;
    }
    int c[4] = {0, 0, 0, 255}, n = 0;  // r, g, b[, a]
    for (const std::string& part : util::split(v, ','))
        if (n < 4) c[n++] = std::max(0, std::min(255, atoi(util::trim(part).c_str())));
    if (n < 3) return false;
    *out = uint32_t(c[0]) << 24 | uint32_t(c[1]) << 16 | uint32_t(c[2]) << 8 | uint32_t(c[3]);
    return true;
}
float pngAspect(const std::wstring& path) {
    unsigned char h[24] = {};
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return 0.f;
    fread(h, 1, sizeof(h), f);
    fclose(f);
    auto be = [&](int o) { return float(uint32_t(h[o]) << 24 | uint32_t(h[o + 1]) << 16 | uint32_t(h[o + 2]) << 8 | h[o + 3]); };
    return be(20) > 0.f ? be(16) / be(20) : 0.f;
}
// A full path (an imported theme's files are given so: loadThemeFile), not a name in the theme's folder.
bool isAbsolutePath(const std::string& v) { return v.size() > 2 && (v[1] == ':' || v[0] == '\\' || v[0] == '/'); }
int themeImage(const util::Ini& ini, const char* key, float* aspect = nullptr) {
    std::string v = util::trim(ini.get(key));
    if (v.empty()) return -1;
    std::wstring path = isAbsolutePath(v) ? util::toWide(v) : (g_imageDir.empty() ? themesDir() : g_imageDir) + util::toWide(v);
    if (aspect) *aspect = pngAspect(path);
    auto it = g_texCache.find(util::toUtf8(path));
    if (it != g_texCache.end()) return it->second;
    int t = util::fileExists(path) ? createTexture(util::toUtf8(path).c_str()) : -1;
    if (t < 0) util::log("theme: image %s not found or not a PNG", v.c_str());
    g_texCache[util::toUtf8(path)] = t;
    return t;
}
bool fileTime(const std::wstring& p, FILETIME* t) {
    WIN32_FILE_ATTRIBUTE_DATA d;
    if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &d)) return false;
    *t = d.ftLastWriteTime;
    return true;
}

// ---- The style engine (0.13.5) --------------------------------------------------------------------------------------
// Every part of the menu has one Style, and the menu draws its parts only from them (drawBox for a part's box, label for
// its text). A theme key is a part's name, then a property: select_radius = 8, footer_top = #101010, desc_text = #FFFFFF.
// applyTheme builds the styles in three steps: today's keys and built-in looks first (so a theme with none of the new
// keys draws exactly as before), then every <part>_<property> key in the file, then corner_radius for the parts that
// stand on their own. Nothing else in the menu reads theme keys. themes\README.txt lists the parts and properties.
enum Part : uint8_t {
    PMenu, PBanner, PLogo, PTitle, PCrumb, PPanel, PRow, PRowAlt, PSelect, PIndicator, PHeading, PDisabled, PArrow,
    PToggle, PToggleOn, PToggleOff, PSlider, PSliderFill, PSliderKnob, PList, PBadge, PScrollbar, PThumb, PDesc, PFooter,
    PSearch, PNotify, PBackdrop, PartCount
};
const char* const kPartNames[PartCount] = {
    "menu", "banner", "logo", "title", "crumb", "panel", "row", "row_alt", "select", "indicator", "heading", "disabled",
    "arrow", "toggle", "toggle_on", "toggle_off", "slider", "slider_fill", "slider_knob", "list", "badge", "scrollbar",
    "thumb", "desc", "footer", "search", "notify", "backdrop"};
// Longer names for three parts, as today's keys spell them (breadcrumb_height, selection_image, description_image).
const struct { const char* name; Part part; } kPartAliases[] = {
    {"breadcrumb", PCrumb}, {"selection", PSelect}, {"description", PDesc}};

enum Prop : uint8_t {
    QColor, QTop, QBottom, QLeft, QRight, QAlpha, QImage, QImageFit, QImageOpacity, QImageTint, QRadius, QBorderColor,
    QBorderWidth, QShadowColor, QShadowSize, QShadowX, QShadowY, QText, QTextShadow, QTextSize, QCase, QHeight, QWidth,
    QPaddingX, QPaddingY, QVisible, QFont, QAlign, QMargin, QSize, QScale, QTextOffset, PropCount
};
const char* const kPropNames[PropCount] = {
    "color", "top", "bottom", "left", "right", "alpha", "image", "image_fit", "image_opacity", "image_tint", "radius",
    "border_color", "border_width", "shadow_color", "shadow_size", "shadow_x", "shadow_y", "text", "text_shadow",
    "text_size", "case", "height", "width", "padding_x", "padding_y", "visible", "font", "align", "margin", "size", "scale",
    "text_offset"};

enum Fit : uint8_t { FitStretch, FitContain, FitCover, FitTile, FitLeft, FitRight, FitCenter };
const char* const kFitNames[] = {"stretch", "contain", "cover", "tile", "left", "right", "center"};
enum Case : uint8_t { CaseNormal, CaseUpper, CaseLower, CaseTitle };

struct Style {
    // The fill: a colour, or a gradient from a to b (grad 1 top to bottom, 2 left to right).
    uint32_t color = 0, a = 0, b = 0;
    uint8_t grad = 0;
    float alpha = 1.f;            // multiplies everything the part draws
    int image = -1;               // a texture, drawn over the fill
    uint8_t fit = FitStretch;
    float imageOpacity = 1.f, imageAspect = 0.f;  // aspect: width / height, 0 when the file's size couldn't be read
    int imageH = 0;                                // its height in pixels (tile)
    float radius[4] = {-1.f, -1.f, -1.f, -1.f};   // corners, top left clockwise, in pixels at 1080p; -1: corner_radius
    uint32_t borderColor = 0, shadowColor = 0;
    float borderWidth = 0.f, shadowSize = 0.f, shadowX = 0.f, shadowY = 0.f;  // pixels at 1080p
    bool rawBorder = false, rawShadow = false;    // border_width and glow_size, today's keys: window pixels
    uint32_t text = 0, textShadow = 0;
    float textSize = 0.f;         // a fraction of the screen's height
    uint8_t textCase = CaseNormal;
    float height = -1.f, width = -1.f, padX = -1.f, padY = -1.f;  // -1: the part's own default
    float margin[2] = {0.f, 0.f};  // pixels at 1080p left clear inside the part's place: across, down (rows as cards)
    float size = -1.f;             // pixels at 1080p: a control's size (toggle height, slider thickness, knob, badge)
    float scale = 1.f;             // its text size times this (the menu's: everything)
    float textOffset = 0.f;        // pixels at 1080p its text moves down (up when negative): a font that sits high
    int font = -1;                 // a font slot (fontSlot): -1 the theme's font, 0 Segoe UI (the overlay's)
    int8_t align = -1;             // its text: -1 its own default, 0 left, 1 centre, 2 right
    std::string fontName;          // _font as the file gave it
    bool visible = true;
    uint32_t stops[4] = {};       // top, bottom, left, right as the file gave them (styleResolve makes a and b)
    uint32_t set = 0;             // the properties the theme's file set (1 << Prop)
    bool has(Prop p) const { return (set >> p) & 1u; }
    bool hasFill() const { return (color & 0xFFu) || (grad && ((a | b) & 0xFFu)); }
    bool hasBox() const { return hasFill() || image >= 0 || ((borderColor & 0xFFu) && borderWidth > 0.f) || ((shadowColor & 0xFFu) && shadowSize > 0.f); }
    bool rounded() const { return radius[0] > 0.f || radius[1] > 0.f || radius[2] > 0.f || radius[3] > 0.f; }
};
Style g_styles[PartCount];
const Style& S(Part p) { return g_styles[p]; }

// A picture's size from its header: PNG, GIF, JPEG or BMP. False when it isn't one of those (or can't be read).
bool imageSize(const std::wstring& path, int* w, int* h) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    unsigned char b[32] = {};
    const size_t n = fread(b, 1, sizeof(b), f);
    bool ok = false;
    auto be32 = [&](int o) { return int(uint32_t(b[o]) << 24 | uint32_t(b[o + 1]) << 16 | uint32_t(b[o + 2]) << 8 | b[o + 3]); };
    if (n >= 24 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G') {
        *w = be32(16), *h = be32(20), ok = true;
    } else if (n >= 10 && b[0] == 'G' && b[1] == 'I' && b[2] == 'F') {
        *w = b[6] | b[7] << 8, *h = b[8] | b[9] << 8, ok = true;
    } else if (n >= 26 && b[0] == 'B' && b[1] == 'M') {
        *w = int(b[18] | b[19] << 8 | b[20] << 16 | uint32_t(b[21]) << 24);
        const int hh = int(b[22] | b[23] << 8 | b[24] << 16 | uint32_t(b[25]) << 24);
        *h = hh < 0 ? -hh : hh, ok = true;
    } else if (n >= 4 && b[0] == 0xFF && b[1] == 0xD8) {  // JPEG: walk the segments to a start of frame
        fseek(f, 2, SEEK_SET);
        for (int guard = 0; guard < 512 && !ok; ++guard) {
            int c = fgetc(f);
            while (c == 0xFF) c = fgetc(f);  // fill bytes
            if (c == EOF || c == 0xD9 || c == 0xDA) break;
            unsigned char len[2];
            if (fread(len, 1, 2, f) != 2) break;
            const int l = len[0] << 8 | len[1];
            if (l < 2) break;
            if (c >= 0xC0 && c <= 0xCF && c != 0xC4 && c != 0xC8 && c != 0xCC) {
                unsigned char s[5];
                if (fread(s, 1, 5, f) == 5) *h = s[1] << 8 | s[2], *w = s[3] << 8 | s[4], ok = true;
            } else if (fseek(f, l - 2, SEEK_CUR) != 0) {
                break;
            }
        }
    }
    fclose(f);
    return ok && *w > 0 && *h > 0;
}
// A theme's picture by its file name (in the theme's folder), with its aspect; -1 when it can't be loaded.
int styleImage(const std::string& file, float* aspect, int* height = nullptr) {
    const std::string v = util::trim(file);
    if (v.empty() || util::lower(v) == "none") return -1;
    const std::wstring path = isAbsolutePath(v) ? util::toWide(v) : (g_imageDir.empty() ? themesDir() : g_imageDir) + util::toWide(v);
    int iw = 0, ih = 0;
    *aspect = imageSize(path, &iw, &ih) ? float(iw) / float(ih) : 0.f;
    if (height) *height = *aspect > 0.f ? ih : 0;
    const std::string key = util::toUtf8(path);
    auto it = g_texCache.find(key);
    if (it != g_texCache.end()) return it->second;
    const int t = util::fileExists(path) ? createTexture(key.c_str()) : -1;
    if (t < 0) util::log("theme: image %s not found or not a picture ViceHook can load", v.c_str());
    g_texCache[key] = t;
    return t;
}

bool parseFloat(const std::string& v, float* out) {
    const std::string t = util::trim(v);
    if (t.empty()) return false;
    char* end = nullptr;
    const float f = strtof(t.c_str(), &end);
    if (end == t.c_str() || !std::isfinite(f)) return false;
    while (*end == ' ' || *end == '\t') ++end;
    if (*end && std::strcmp(end, "px") != 0 && std::strcmp(end, "%") != 0) return false;
    *out = *end == '%' ? f / 100.f : f;
    return true;
}
bool parseBool(const std::string& v, bool* out) {
    const std::string t = util::lower(util::trim(v));
    if (t == "1" || t == "true" || t == "yes" || t == "on" || t == "show") return *out = true, true;
    if (t == "0" || t == "false" || t == "no" || t == "off" || t == "hide" || t == "none") return *out = false, true;
    return false;
}
// A colour, or none / transparent / off for nothing.
bool parseStyleColor(const std::string& v, uint32_t* out) {
    const std::string t = util::lower(util::trim(v));
    if (t == "none" || t == "transparent" || t == "off" || t == "0") return *out = 0, true;
    if (t == "accent") return *out = g_acc, true;
    if (t == "accent2") return *out = g_acc2, true;
    return parseColor(v, out);
}

// The keys for the whole theme (0.13.5): see "Keys for the whole theme" below.
const char* const kThemeWideKeys[] = {"corner_radius", "select_style", "indicator_side", "font", "text_align", "menu_x",
                                      "menu_y", "selection_speed", "open_fade", "sound_nav", "sound_select", "sound_back",
                                      "sound_toggle", "sound_open", "sound_close", "sound_error", "sound_volume", "import",
                                      "animation_fps", "particles", "particle_image", "particle_count", "particle_speed",
                                      "particle_size", "particle_color", "particle_area", "particle_direction", "font_headers",
                                      "font_body", "font_small"};
// Today's keys: read by applyTheme as before, never by the parser below (some, such as title_height or banner_image,
// are also a part and a property, with the same meaning).
const std::set<std::string>& legacyKeys() {
    static const std::set<std::string> s = [] {
        std::set<std::string> k = {"name", "base", "accent", "accent2", "text_scale", "size_scale", "rows_visible", "snow",
                                   "candy_cane", "row_stripes", "banner_lines", "show_site", "show_version", "page_title_images",
                                   "selection_bar", "logo_image", "banner_image", "background_image", "selection_image",
                                   "description_image", "footer_image", "logo_scale", "banner_image_opacity",
                                   "background_image_opacity", "selection_image_opacity", "requires_kerosene", "corner_radius"};
        for (const char* w : kThemeWideKeys) k.insert(w);
#define X(v, d, key) k.insert(key);
        KEROSENE_THEME_COLORS(X)
        KEROSENE_THEME_SIZES(X)
#undef X
        return k;
    }();
    return s;
}
// A key's part and property: the longest part name (or alias) followed by _ and a property. False for any other key.
bool splitKey(const std::string& key, Part* part, Prop* prop) {
    size_t best = 0;
    auto tryName = [&](const char* name, Part p) {
        const size_t n = std::strlen(name);
        if (key.size() <= n + 1 || key.compare(0, n, name) != 0 || key[n] != '_' || n <= best) return;
        const std::string rest = key.substr(n + 1);
        for (int q = 0; q < PropCount; ++q)
            if (rest == kPropNames[q]) { best = n, *part = p, *prop = Prop(q); return; }
    };
    for (int p = 0; p < PartCount; ++p) tryName(kPartNames[p], Part(p));
    for (const auto& a : kPartAliases) tryName(a.name, a.part);
    return best > 0;
}
// One <part>_<property> key into its style. Values out of range are held to it; a value that can't be read is a
// warning (in *bad) and changes nothing.
void styleKey(Style& s, Part part, Prop q, const std::string& v, float textScale, float sizeScale, bool* bad) {
    uint32_t c = 0;
    float f = 0.f;
    bool b = false;
    auto colour = [&](uint32_t* out) { if (parseStyleColor(v, &c)) *out = c; else *bad = true; };
    auto number = [&](float lo, float hi, float* out, float k = 1.f) {
        if (parseFloat(v, &f)) *out = std::max(lo, std::min(hi, f)) * k; else *bad = true;
    };
    switch (q) {
    case QColor: colour(&s.color); break;
    case QTop: colour(&s.stops[0]); break;  // which of them make the fill: styleResolve
    case QBottom: colour(&s.stops[1]); break;
    case QLeft: colour(&s.stops[2]); break;
    case QRight: colour(&s.stops[3]); break;
    case QAlpha: number(0.f, 1.f, &s.alpha); break;
    case QImage: s.image = styleImage(v, &s.imageAspect, &s.imageH); break;
    case QImageFit: {
        const std::string t = util::lower(util::trim(v));
        int k = -1;
        for (int i = 0; i < int(sizeof(kFitNames) / sizeof(kFitNames[0])); ++i) if (t == kFitNames[i]) k = i;
        if (t == "fill") k = FitStretch;
        if (t == "centre") k = FitCenter;
        if (k < 0) *bad = true; else s.fit = uint8_t(k);
        break;
    }
    case QImageOpacity: number(0.f, 1.f, &s.imageOpacity); break;
    case QRadius: {  // one value for every corner, or four: top left, top right, bottom right, bottom left
        std::string t = v;
        for (char& ch : t) if (ch == ',') ch = ' ';
        std::vector<float> r;
        for (const std::string& part : util::split(util::trim(t), ' ')) {
            if (util::trim(part).empty()) continue;
            if (!parseFloat(part, &f)) { *bad = true; return; }
            r.push_back(std::max(0.f, std::min(999.f, f)));
        }
        if (r.size() == 1) for (float& x : s.radius) x = r[0];
        else if (r.size() == 4) for (int i = 0; i < 4; ++i) s.radius[i] = r[size_t(i)];
        else *bad = true;
        break;
    }
    case QBorderColor: colour(&s.borderColor); break;
    case QBorderWidth: number(0.f, 64.f, &s.borderWidth); s.rawBorder = false; break;
    case QShadowColor: colour(&s.shadowColor); break;
    case QShadowSize: number(0.f, 200.f, &s.shadowSize); s.rawShadow = false; break;
    case QShadowX: number(-200.f, 200.f, &s.shadowX); break;
    case QShadowY: number(-200.f, 200.f, &s.shadowY); break;
    case QText: colour(&s.text); break;
    case QTextShadow: colour(&s.textShadow); break;
    case QTextSize: number(0.004f, 0.2f, &s.textSize, textScale); break;
    case QCase: {
        const std::string t = util::lower(util::trim(v));
        if (t == "normal" || t == "none") s.textCase = CaseNormal;
        else if (t == "upper" || t == "uppercase") s.textCase = CaseUpper;
        else if (t == "lower" || t == "lowercase") s.textCase = CaseLower;
        else if (t == "title" || t == "capitalize") s.textCase = CaseTitle;
        else *bad = true;
        break;
    }
    case QHeight: number(0.f, 0.5f, &s.height, sizeScale); break;
    case QWidth:  // pixels; the menu's: a fraction of the screen's width up to 1, else pixels at 1080p
        number(0.f, part == PMenu ? 4000.f : 2000.f, &s.width);
        break;
    case QPaddingX: number(0.f, 0.2f, &s.padX); break;
    case QPaddingY: number(0.f, 0.2f, &s.padY); break;
    case QVisible: if (parseBool(v, &b)) s.visible = b; else *bad = true; break;
    case QFont: s.fontName = util::trim(v); break;  // made a font slot by buildStyles (fontSlot)
    case QAlign: {
        const std::string t = util::lower(util::trim(v));
        if (t == "left" || t == "start") s.align = 0;
        else if (t == "center" || t == "centre" || t == "middle") s.align = 1;
        else if (t == "right" || t == "end") s.align = 2;
        else *bad = true;
        break;
    }
    case QMargin: {  // one value for every side, or two: across, down
        std::string t = v;
        for (char& ch : t) if (ch == ',') ch = ' ';
        std::vector<float> m;
        for (const std::string& piece : util::split(util::trim(t), ' ')) {
            if (util::trim(piece).empty()) continue;
            if (!parseFloat(piece, &f)) { *bad = true; return; }
            m.push_back(std::max(0.f, std::min(200.f, f)));
        }
        if (m.size() == 1) s.margin[0] = s.margin[1] = m[0];
        else if (m.size() == 2) s.margin[0] = m[0], s.margin[1] = m[1];
        else *bad = true;
        break;
    }
    case QSize: number(0.f, 200.f, &s.size); break;
    case QScale: number(0.25f, 4.f, &s.scale); break;
    case QTextOffset: number(-100.f, 100.f, &s.textOffset); break;
    case QImageTint: break;  // read, drawn by a later version (README: coming next)
    case PropCount: break;
    }
}
// The fill from the keys the file set: a vertical gradient wins over a horizontal one, either over a colour. A stop left
// out is the part's colour before the file (or the matching stop of its own gradient).
void styleResolve(Style& s, const Style& before) {
    const bool v = s.has(QTop) || s.has(QBottom), h = s.has(QLeft) || s.has(QRight);
    auto stop = [&](bool first) { return before.grad ? (first ? before.a : before.b) : before.color; };
    if (v || h) {
        s.grad = v ? 1 : 2;
        s.a = s.has(v ? QTop : QLeft) ? s.stops[v ? 0 : 2] : stop(true);
        s.b = s.has(v ? QBottom : QRight) ? s.stops[v ? 1 : 3] : stop(false);
        s.color = 0;
    } else if (s.has(QColor)) {
        s.grad = 0;
        s.a = s.b = 0;
    }
}

// Keys that later versions read: not warned about as unknown, said once as coming (none now).
bool comingKey(const std::string&) { return false; }  // 0.13.5 draws every key it knows (particles too)

// ---- Keys for the whole theme (0.13.5) -------------------------------------------------------------------------------
// select_style, indicator_side, font, text_align, menu_x / menu_y, selection_speed, open_fade, the sounds and import.
// (menu_width and menu_scale are the menu part's _width and _scale.)
enum SelStyle : uint8_t { SelFade, SelSolid, SelPill, SelOutline, SelUnderline, SelGlow, SelImage };
const char* const kSelStyles[] = {"gradient_fade", "solid", "pill", "outline", "underline", "glow", "image"};
enum Sfx : uint8_t { SfxNav, SfxSelect, SfxBack, SfxToggle, SfxOpen, SfxClose, SfxError, SfxCount };
const char* const kSfxKeys[SfxCount] = {"sound_nav", "sound_select", "sound_back", "sound_toggle", "sound_open", "sound_close",
                                        "sound_error"};
struct ThemeWide {
    uint8_t selStyle = SelFade;
    bool indLeft = true, indRight = false;  // indicator_side
    float menuX = -1.f, menuY = -1.f;       // up to 1 a fraction of the screen, else pixels at 1080p; -1: the player's
    float selRate = 24.f;                   // the highlight's slide: 1 - e^(-dt * rate) a frame (selection_speed)
    float fadeTime = 0.14f;                 // open_fade, seconds
    std::wstring sounds[SfxCount];          // the sound files (full paths)
    float soundVolume = 1.f;
    // Particles (0.13.5): particles = snow, rain, sparks, bubbles, stars, confetti or image (particle_image), in the
    // banner, over the whole menu or over the screen, on the theme's animation clock (animation_fps, 20 a second).
    uint8_t pKind = 0;                      // kParticleKinds; 0 none
    int pCount = 40;
    float pSpeed = 1.f, pSize = -1.f;       // speed times, size in pixels at 1080p (-1: the kind's own)
    uint32_t pColor = 0;                    // 0: the kind's own
    uint8_t pArea = 0;                      // 0 banner, 1 menu, 2 screen
    int8_t pDir = 0;                        // 0 the kind's own, 1 down, -1 up
    int pTex = -1;
    float pAspect = 1.f;
    float animFps = 20.f;                   // the clock particles, snow and the theme's GIFs move on
    bool animSet = false;                   // animation_fps given: GIFs step on that clock too
};
const char* const kParticleKinds[] = {"none", "snow", "rain", "sparks", "bubbles", "stars", "confetti", "image"};
const char* const kParticleAreas[] = {"banner", "menu", "screen"};
ThemeWide g_wide;
// 0.13.5: the clock the theme's snow, particles and GIFs move on: animation_fps, 20 a second unless it says.
double animHz() { return double(g_wide.animFps); }

// ---- Fonts (0.13.5) --------------------------------------------------------------------------------------------------
// A part's text in one of ViceHook's fonts (drawTextFont: Segoe UI, Impact, three Bahnschrifts, Georgia), the
// game's own Pricedown (the title only), or a font file in the theme's folder / an installed font by name (createFont, a
// ViceHook 0.15.0 and later; older ones draw Segoe UI). Each font has where its capitals' middle sits below the top of its
// text box, in em (so text sits in the middle of its row), and its width against Segoe UI's for measuring when
// ViceHook can't measure it (getTextWidthFont).
struct FontSlot {
    std::string key;            // how a theme names it (lower case), or the file's path
    int vh = 0;                 // drawTextFont's font; 0 drawText's (Segoe UI Semibold)
    float cap = 0.74f;          // th::CapCentre for Segoe UI
    float ratio = 1.f;          // width against Segoe UI Semibold
    bool pricedown = false;
};
std::vector<FontSlot> g_fonts{FontSlot{"segoe"}};
int g_font = 0;                 // the slot text() and estW() use now (TextScope)
float g_textDy = 0.f;           // ... and how far its text moves down (a part's _text_offset)
struct VhText {
    void (*textFont)(const char*, float, float, float, uint32_t, int, int) = nullptr;
    float (*widthFont)(const char*, float, int) = nullptr;
    int (*createFont)(const char*, int, BOOL) = nullptr;
    int (*play)(const wchar_t*, float, BOOL) = nullptr;
    BOOL (*stop)(int) = nullptr;
    BOOL (*imageInfo)(int, int*, int*, int*, int*) = nullptr;            // getImageInfo (0.15.0 and later): a GIF's frames
    void (*imageFrame)(int, int, float, float, float, float, float) = nullptr;  // drawImageFrame: one of them
    double tried = -1e9;
} g_vt;
void resolveText() {
    if (g_vt.textFont && g_vt.widthFont && g_vt.createFont && g_vt.play && g_vt.stop && g_vt.imageInfo && g_vt.imageFrame) return;
    const double now = util::now();
    if (now - g_vt.tried < 5.0 && now >= g_vt.tried) return;
    g_vt.tried = now;
    HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    if (!m) return;
    auto find = [&](const char* name, auto& out) {
        if (!out) out = reinterpret_cast<std::remove_reference_t<decltype(out)>>(reinterpret_cast<void*>(GetProcAddress(m, name)));
    };
    find("drawTextFont", g_vt.textFont);
    find("getTextWidthFont", g_vt.widthFont);
    find("createFont", g_vt.createFont);
    find("audioPlay", g_vt.play);
    find("audioStop", g_vt.stop);
    find("getImageInfo", g_vt.imageInfo);
    find("drawImageFrame", g_vt.imageFrame);
}
// A theme's font: its slot in g_fonts (0, Segoe UI, when it can't be had; *why says so). The value is a name, then how
// heavy and whether italic, each after a comma: "Montserrat.ttf, bold", "Arial Black", "georgia, 300, italic". Weights:
// 100 to 900, or thin, extralight, light, regular, medium, semibold, bold, extrabold, black. A style needs createFont (a
// ViceHook 0.15.0 and later), which makes the face from the file or the installed family (a face the font lacks is made from
// the nearest); without it, the font is drawn as it comes.
struct FontAsk { std::string name; int weight = 0; bool italic = false, styled = false; std::string bad; };
FontAsk fontAsk(const std::string& given) {
    FontAsk a;
    const std::vector<std::string> parts = util::split(given, ',');
    a.name = parts.empty() ? std::string() : util::trim(parts[0]);
    static const struct { const char* word; int w; } kWeights[] = {
        {"thin", 100}, {"hairline", 100}, {"extralight", 200}, {"ultralight", 200}, {"light", 300}, {"regular", 400},
        {"normal", 400}, {"book", 400}, {"medium", 500}, {"semibold", 600}, {"demibold", 600}, {"bold", 700},
        {"extrabold", 800}, {"ultrabold", 800}, {"black", 900}, {"heavy", 900}};
    for (size_t i = 1; i < parts.size(); ++i) {
        std::string t = util::lower(util::trim(parts[i]));
        t.erase(std::remove(t.begin(), t.end(), ' '), t.end());
        if (t.empty()) continue;
        if (t == "italic" || t == "oblique") { a.italic = a.styled = true; continue; }
        if (t == "bolditalic") { a.weight = 700, a.italic = a.styled = true; continue; }
        if (std::isdigit(static_cast<unsigned char>(t[0]))) { a.weight = std::max(1, std::min(999, atoi(t.c_str()))), a.styled = true; continue; }
        bool known = false;
        for (const auto& w : kWeights) if (t == w.word) a.weight = w.w, a.styled = known = true;
        if (!known && a.bad.empty()) a.bad = t;
    }
    return a;
}
int fontSlot(const std::string& given, std::string* why) {
    const FontAsk ask = fontAsk(given);
    auto say = [why](const std::string& m) { *why += (why->empty() ? "" : "; ") + m; };  // every reason, in order
    const std::string name = ask.name, k = util::lower(name);
    if (!ask.bad.empty()) say(given + ": \"" + ask.bad + "\" isn't a weight (100 to 900, light, bold...) or italic: left out");
    const bool plain = k.empty() || k == "segoe" || k == "segoe_ui" || k == "segoe ui" || k == "default";
    if (plain && !ask.styled) return 0;
    static const struct { const char* key; int vh; float cap, ratio; const char* family; } kBuiltIn[] = {
        // widths on the wide side, so text measured this way never runs past its box
        {"impact", 1, 0.61f, 0.94f, "Impact"},           {"bahnschrift", 2, 0.67f, 0.86f, "Bahnschrift"},
        {"bahnschrift_bold", 2, 0.67f, 0.86f, "Bahnschrift"}, {"bahnschrift_condensed", 2, 0.67f, 0.86f, "Bahnschrift"},
        {"bahnschrift_semi", 3, 0.67f, 0.93f, "Bahnschrift"}, {"bahnschrift_light", 4, 0.67f, 0.99f, "Bahnschrift"},
        {"georgia", 5, 0.58f, 1.10f, "Georgia"}};
    const std::string style = ask.styled ? util::fmt("|%d|%d", ask.weight, ask.italic ? 1 : 0) : std::string();
    if (k == "pricedown") {  // the game's own font (gamefont.cpp): no weights
        for (size_t i = 0; i < g_fonts.size(); ++i) if (g_fonts[i].key == k) return int(i);
        if (ask.styled) say(given + ": Pricedown's letters have no weights or italic: drawn as they are");
        g_fonts.push_back(FontSlot{k, 0, 0.74f, 1.f, true});
        return int(g_fonts.size() - 1);
    }
    const char* family = plain ? "Segoe UI" : nullptr;
    int builtIn = -1;
    for (int i = 0; i < int(sizeof(kBuiltIn) / sizeof(kBuiltIn[0])); ++i) if (k == kBuiltIn[i].key) builtIn = i, family = kBuiltIn[i].family;
    for (size_t i = 0; i < g_fonts.size(); ++i) if (g_fonts[i].key == k + style) return int(i);
    auto builtInSlot = [&]() -> int {  // the overlay's own font, as it comes
        if (builtIn < 0) return 0;
        for (size_t i = 0; i < g_fonts.size(); ++i) if (g_fonts[i].key == k) return int(i);
        const auto& b = kBuiltIn[builtIn];
        g_fonts.push_back(FontSlot{k, b.vh, b.cap, b.ratio});
        return int(g_fonts.size() - 1);
    };
    if ((builtIn >= 0 || plain) && !ask.styled) return builtInSlot();
    // A file in the theme's folder (.ttf, .otf, .ttc), a font installed in Windows by its name, or a built-in one with a
    // weight or italic: made by ViceHook's createFont.
    resolveText();
    const std::string ext = k.size() > 4 ? k.substr(k.size() - 4) : std::string();
    const bool file = ext == ".ttf" || ext == ".otf" || ext == ".ttc";
    std::string target = family ? std::string(family) : name;
    if (file) {
        const std::wstring path = isAbsolutePath(name) ? util::toWide(name) : (g_imageDir.empty() ? themesDir() : g_imageDir) + util::toWide(name);
        if (!util::fileExists(path)) { say(name + " isn't in the theme's folder"); return 0; }
        target = util::toUtf8(path);
    }
    if (!g_vt.createFont) {
        if (builtIn >= 0 || plain) { say(given + ": this ViceHook.dll can't make weights or italic (ViceHook 0.15.0 and later can): drawn as it comes"); return builtInSlot(); }
        say(name + ": this ViceHook.dll can't load fonts (ViceHook 0.15.0 and later can): Segoe UI instead");
        return 0;
    }
    static std::map<std::string, int> s_made;  // ViceHook keeps a font for good: made once per file or name and style
    const std::string madeKey = util::lower(target) + style;
    auto it = s_made.find(madeKey);
    const int id = it != s_made.end() ? it->second : (s_made[madeKey] = g_vt.createFont(target.c_str(), ask.weight, ask.italic ? TRUE : FALSE));
    if (id <= 0) {
        say(name + ": ViceHook couldn't load it as a font: " + (builtIn >= 0 ? "drawn as it comes" : "Segoe UI instead"));
        return builtIn >= 0 ? builtInSlot() : 0;
    }
    const float cap = builtIn >= 0 ? kBuiltIn[builtIn].cap : 0.74f;
    const std::string slotKey = (file ? util::lower(target) : k) + style;  // a file by its whole path: one slot a theme
    for (size_t i = 0; i < g_fonts.size(); ++i) if (g_fonts[i].key == slotKey) return int(i);
    g_fonts.push_back(FontSlot{slotKey, id, cap, 1.f});
    return int(g_fonts.size() - 1);
}

// ---- Theme files: import and $variables (0.13.5) --------------------------------------------------------------------
// A theme starts from the theme it imports (its keys, then this file's over them), up to 4 deep; then every $name in
// a value becomes what `$name = ...` says. A file an imported theme names (a picture, a font, a sound) is found in that
// theme's own folder.
std::wstring dirOfPath(const std::wstring& p) {
    const size_t s = p.find_last_of(L"\\/");
    return s == std::wstring::npos ? std::wstring() : p.substr(0, s + 1);
}
std::wstring findImport(const std::wstring& from, const std::string& name) {
    const std::wstring n = util::toWide(util::trim(name));
    for (const std::wstring& base : {dirOfPath(from), themesDir()})
        for (const std::wstring& tail : {std::wstring(), std::wstring(L".ini"), std::wstring(L"\\theme.ini")})
            if (util::fileExists(base + n + tail)) return base + n + tail;
    return std::wstring();
}
void loadThemeFile(const std::wstring& path, util::Ini& out, std::vector<std::wstring>& files, int depth, std::vector<std::string>* notes) {
    files.push_back(path);
    util::Ini own;
    own.load(path);
    const std::string imp = util::trim(own.get("import"));
    if (!imp.empty()) {
        const std::wstring ip = findImport(path, imp);
        const bool loop = std::find(files.begin(), files.end(), ip) != files.end();
        if (ip.empty()) notes->push_back("import = " + imp + ": no such theme");
        else if (loop || depth >= 4) notes->push_back("import = " + imp + (loop ? ": it imports itself" : ": more than 4 deep"));
        else {
            util::Ini base;
            loadThemeFile(ip, base, files, depth + 1, notes);
            const std::wstring dir = dirOfPath(ip);
            static const char* const kFileExt[] = {".png", ".jpg", ".jpeg", ".gif", ".bmp", ".ttf", ".otf", ".ttc", ".wav", ".mp3"};
            for (auto& kv : base.kv) {  // its files, by their full paths (a font's file before its ", bold")
                const size_t comma = kv.second.find(',');
                const std::string file = util::trim(kv.second.substr(0, comma)), rest = comma == std::string::npos ? std::string() : kv.second.substr(comma);
                const std::string v = util::lower(file);
                bool isFile = false;
                for (const char* e : kFileExt) isFile |= v.size() > std::strlen(e) && v.compare(v.size() - std::strlen(e), std::string::npos, e) == 0;
                if (isFile && !isAbsolutePath(file) && util::fileExists(dir + util::toWide(file)))
                    kv.second = util::toUtf8(dir + util::toWide(file)) + rest;
                out.set(kv.first, kv.second);
            }
        }
    }
    for (const auto& kv : own.kv) if (util::lower(kv.first) != "import") out.set(kv.first, kv.second);
}
// $variables: `$gold = #FFC94A`, then `accent = $gold` anywhere in the theme (or the themes it imports).
void expandVariables(util::Ini& ini, std::vector<std::string>* notes) {
    std::map<std::string, std::string> vars;
    std::vector<std::pair<std::string, std::string>> keep;
    for (const auto& kv : ini.kv) {
        if (!kv.first.empty() && kv.first[0] == '$') vars[util::lower(kv.first.substr(1))] = util::trim(kv.second);
        else keep.push_back(kv);
    }
    auto expand = [&](std::string v, int depth, auto& self) -> std::string {
        std::string out;
        for (size_t i = 0; i < v.size();) {
            if (v[i] != '$') { out += v[i++]; continue; }
            size_t j = i + 1;
            while (j < v.size() && (std::isalnum(static_cast<unsigned char>(v[j])) || v[j] == '_')) ++j;
            const std::string name = util::lower(v.substr(i + 1, j - i - 1));
            auto it = vars.find(name);
            if (name.empty() || it == vars.end()) {
                if (!name.empty()) notes->push_back("$" + name + " isn't a variable of this theme");
                out += v.substr(i, j - i);
            } else {
                out += depth < 4 ? self(it->second, depth + 1, self) : it->second;
            }
            i = j;
        }
        return out;
    };
    for (auto& kv : keep) kv.second = expand(kv.second, 0, expand);
    ini.kv = keep;
}

// The styles for the theme in th:: and g_look (applyTheme has read today's keys), then the file's own part keys.
std::vector<std::string> g_loadNotes;  // import and $variable problems of the theme being applied (said by buildStyles)
// What the theme in effect was built with, for themeValue (the Theme Studio shows a key's value as the file would say it).
float g_textScaleNow = 1.f, g_sizeScaleNow = 1.f, g_cornerNow = 0.f;
std::string g_fontNow, g_fontGroupNow[3];
// The Theme Studio (0.13.5): the keys of the theme it's editing, applied from memory instead of the file (themeOverride).
bool g_override = false;
std::string g_overrideFile;
util::Ini g_overrideIni;
void buildStyles(const util::Ini* ini, float textScale, float sizeScale) {
    for (Style& s : g_styles) s = Style{};
    g_wide = ThemeWide{};
    g_fonts.resize(1);
    g_textScaleNow = textScale, g_sizeScaleNow = sizeScale, g_cornerNow = 0.f;
    g_fontNow.clear();
    for (std::string& f : g_fontGroupNow) f.clear();
    Style* st = g_styles;
    const uint32_t selc = th::Sel ? th::Sel : g_acc;
    // Today's look, part by part (drawMenu draws these exactly as it drew before the style engine).
    st[PMenu].borderColor = th::Border, st[PMenu].borderWidth = th::BorderPx, st[PMenu].rawBorder = true;
    st[PMenu].shadowColor = th::Glow, st[PMenu].shadowSize = th::GlowPx, st[PMenu].rawShadow = true;
    {
        Style& s = st[PBanner];
        const bool xmasBanner = g_applied == kChristmasAccent;  // the built-in one (a theme based on it has them in th::)
        s.grad = 1, s.a = xmasBanner ? kXmasBannerTop : th::BannerTop, s.b = xmasBanner ? kXmasBannerBottom : th::BannerBottom;
        s.image = g_look.banner, s.imageOpacity = g_look.bannerAlpha, s.height = th::BannerH;
    }
    st[PLogo].image = g_look.logo, st[PLogo].imageAspect = g_look.logoAspect;
    {
        Style& s = st[PTitle];
        s.color = th::TitleBar, s.text = th::TextSel, s.textShadow = th::Shadow, s.textSize = th::TextTitle, s.height = th::TitleH;
    }
    st[PCrumb].color = th::CrumbBar, st[PCrumb].text = th::TextDim, st[PCrumb].textSize = th::TextSmall, st[PCrumb].height = th::CrumbH;
    st[PPanel].color = th::Panel, st[PPanel].image = g_look.background, st[PPanel].imageOpacity = g_look.backgroundAlpha;
    st[PRow].text = th::Text, st[PRow].textSize = th::TextRow, st[PRow].height = th::RowH;
    st[PRowAlt].color = th::RowStripe, st[PRowAlt].visible = g_look.stripes;
    {
        Style& s = st[PSelect];
        if (g_look.selection >= 0) s.image = g_look.selection, s.imageOpacity = g_look.selectionAlpha;  // the picture instead
        else s.grad = 2, s.a = WithA(selc, 0x58), s.b = WithA(selc, 0x1C);
        s.text = th::TextSel;
    }
    st[PIndicator].color = selc, st[PIndicator].visible = g_look.selBar;
    st[PHeading].text = th::TextDim;
    st[PDisabled].text = th::TextMuted;
    st[PArrow].text = th::TextMuted;
    st[PToggle].color = th::TrackOff, st[PToggleOn].color = th::On, st[PToggleOff].color = th::Off;
    st[PSlider].color = th::Track, st[PSliderFill].color = g_acc, st[PSliderKnob].color = th::TextSel;
    st[PList].text = th::Text;
    st[PScrollbar].color = th::Track;
    st[PThumb].color = g_acc;
    {
        Style& s = st[PDesc];
        s.color = th::DescBg, s.image = g_look.description, s.text = th::TextDim, s.textSize = th::TextDesc;
    }
    {
        Style& s = st[PFooter];
        s.color = th::FooterBg, s.image = g_look.footer, s.text = th::TextDim, s.textSize = th::TextFooter;
        s.height = th::FooterRowH * 2.f;
    }
    st[PSearch].text = th::Text;
    st[PList].text = th::Text, st[PSlider].text = th::Text;
    st[PSliderKnob].visible = false;  // no knob unless the theme asks for one (slider_knob_color, _size or _visible)
    st[PNotify].color = th::DescBg, st[PNotify].text = th::Text, st[PNotify].textSize = th::TextDesc * 1.06f;
    if (!ini) {  // a built-in theme: nothing more
        for (Style& s : g_styles) for (float& r : s.radius) r = std::max(r, 0.f);
        return;
    }

    // Today's picture keys: their shape, for _image_fit (the texture is the one applyTheme loaded, from the cache).
    auto shapeOf = [&](Part p, const char* key) { if (st[p].image >= 0) styleImage(ini->get(key), &st[p].imageAspect, &st[p].imageH); };
    shapeOf(PBanner, "banner_image"), shapeOf(PLogo, "logo_image"), shapeOf(PPanel, "background_image");
    shapeOf(PSelect, "selection_image"), shapeOf(PDesc, "description_image"), shapeOf(PFooter, "footer_image");

    std::vector<std::string> unknown, bad, coming;
    // select_style: a look for the selected row to start from (its select_* keys change it further).
    {
        const std::string v = util::lower(util::trim(ini->get("select_style")));
        int k = -1;
        for (int i = 0; i < int(sizeof(kSelStyles) / sizeof(kSelStyles[0])); ++i) if (v == kSelStyles[i]) k = i;
        if (v == "fade" || v == "gradient" || v == "default") k = SelFade;
        if (!v.empty() && k < 0) bad.push_back("select_style = " + v);
        Style& s = st[PSelect];
        auto plain = [&](uint32_t c) { s.grad = 0, s.a = s.b = 0, s.color = c, s.image = -1; };
        switch (k) {
        case SelSolid: plain(WithA(selc, 0x50)); break;
        case SelPill: plain(WithA(selc, 0x50)); for (float& r : s.radius) r = 999.f; s.margin[0] = 6.f, s.margin[1] = 3.f; break;
        case SelOutline: plain(0); s.borderColor = selc, s.borderWidth = 1.f; s.margin[0] = 4.f, s.margin[1] = 2.f; break;
        case SelUnderline: plain(WithA(selc, 0x18)); break;
        case SelGlow:
            plain(WithA(selc, 0x38));
            s.shadowColor = WithA(selc, 0xA0), s.shadowSize = 10.f;
            for (float& r : s.radius) r = 6.f;
            s.margin[0] = 6.f, s.margin[1] = 3.f;
            break;
        case SelImage: if (s.image < 0) bad.push_back("select_style = image (but no select_image)"); else s.grad = 0, s.color = 0; break;
        default: break;
        }
        if (k > SelFade && k != SelImage) st[PIndicator].visible = false;  // the shapes stand on their own
        if (k >= 0) g_wide.selStyle = uint8_t(k);
    }
    // indicator_side: where the accent bar beside the selected row goes.
    {
        const std::string v = util::lower(util::trim(ini->get("indicator_side")));
        if (v == "right") g_wide.indLeft = false, g_wide.indRight = true;
        else if (v == "both") g_wide.indLeft = g_wide.indRight = true;
        else if (v == "none") st[PIndicator].visible = false;
        else if (!v.empty() && v != "left") bad.push_back("indicator_side = " + v);
    }

    // The file's <part>_<property> keys.
    Style before[PartCount];
    std::copy(std::begin(g_styles), std::end(g_styles), before);
    const std::set<std::string>& legacy = legacyKeys();
    for (const auto& kv : ini->kv) {
        const std::string key = util::lower(util::trim(kv.first));
        if (key.empty() || legacy.count(key)) continue;
        Part p = PMenu;
        Prop q = QColor;
        if (!splitKey(key, &p, &q)) {
            (comingKey(key) ? coming : unknown).push_back(key);
            continue;
        }
        if (q == QImageTint) coming.push_back(key);
        bool wrong = false;
        styleKey(st[p], p, q, kv.second, textScale, sizeScale, &wrong);
        if (wrong) bad.push_back(key + " = " + util::trim(kv.second));
        else st[p].set |= 1u << q;
    }
    for (int p = 0; p < PartCount; ++p) styleResolve(st[p], before[p]);
    // A picture for the selected row replaces its highlight, as selection_image always has (unless the file gives a fill).
    {
        Style& s = st[PSelect];
        const bool fillKeys = s.has(QColor) || s.has(QTop) || s.has(QBottom) || s.has(QLeft) || s.has(QRight);
        if (s.image >= 0 && !fillKeys) s.grad = 0, s.color = 0;
    }
    // corner_radius: the menu's corners and every part that stands on its own; the bars stacked inside the menu (banner,
    // title, breadcrumb, panel, rows, description, footer) stay square unless their own _radius says otherwise, since the
    // menu's corners already round the stack.
    float corner = 0.f;
    parseFloat(ini->get("corner_radius"), &corner);
    corner = std::max(0.f, std::min(999.f, corner));
    g_cornerNow = corner;
    g_fontNow = util::trim(ini->get("font"));
    static const Part kStacked[] = {PBackdrop /* the whole screen: square */, PBanner, PLogo, PTitle, PCrumb, PPanel, PRow, PRowAlt, PDesc, PFooter, PHeading, PDisabled,
                                    PIndicator /* cut to the highlight's corners instead */};
    for (int p = 0; p < PartCount; ++p) {
        const bool stacked = std::find(std::begin(kStacked), std::end(kStacked), Part(p)) != std::end(kStacked);
        for (float& r : st[p].radius) if (r < 0.f) r = stacked ? 0.f : corner;
    }
    // Fonts: the theme's font, then a part's own.
    std::vector<std::string> notes = g_loadNotes;
    // 0.13.5: font_headers (the banner, title bar, path bar and heading rows), font_body (the rows and their values) and
    // font_small (the description, footer, tags and notifications) for groups of parts; a part's own _font wins over its
    // group's, a group's over font.
    {
        std::string why;
        const int all = fontSlot(ini->get("font"), &why);
        if (!why.empty()) notes.push_back("font = " + why);
        static const char* const kGroupKeys[] = {"font_headers", "font_body", "font_small"};
        int group[3] = {-1, -1, -1};
        for (int g = 0; g < 3; ++g) {
            const std::string v = util::trim(ini->get(kGroupKeys[g]));
            if (v.empty()) continue;
            why.clear();
            group[g] = fontSlot(v, &why);
            if (!why.empty()) notes.push_back(std::string(kGroupKeys[g]) + " = " + why);
            g_fontGroupNow[g] = v;
        }
        auto groupOf = [](int p) {
            switch (p) {
            case PBanner: case PTitle: case PCrumb: case PHeading: return 0;
            case PRow: case PRowAlt: case PSelect: case PDisabled: case PArrow: case PToggle: case PToggleOn: case PToggleOff:
            case PSlider: case PList: case PSearch: return 1;
            case PDesc: case PFooter: case PBadge: case PNotify: return 2;
            default: return -1;
            }
        };
        for (int p = 0; p < PartCount; ++p) {
            why.clear();
            const int g = groupOf(p);
            const int fallback = g >= 0 && group[g] >= 0 ? group[g] : all;
            st[p].font = st[p].fontName.empty() ? fallback : fontSlot(st[p].fontName, &why);
            if (!why.empty()) notes.push_back(std::string(kPartNames[p]) + "_font = " + why);
            if (p != PTitle && st[p].font > 0 && g_fonts[size_t(st[p].font)].pricedown) {
                if (!st[p].fontName.empty()) notes.push_back(std::string(kPartNames[p]) + "_font = pricedown: Pricedown's letters are for the title only");
                st[p].font = all > 0 && !g_fonts[size_t(all)].pricedown ? all : 0;  // a group's Pricedown: the title only
            }
        }
    }
    // text_align: the rows' labels, unless row_align says.
    {
        const std::string v = util::lower(util::trim(ini->get("text_align")));
        if (st[PRow].align < 0 && !v.empty()) {
            if (v == "left") st[PRow].align = 0;
            else if (v == "center" || v == "centre") st[PRow].align = 1;
            else if (v == "right") st[PRow].align = 2;
            else bad.push_back("text_align = " + v);
        }
    }
    // _scale: a part's text size (the menu's _scale was folded into every size by applyTheme).
    for (int p = 0; p < PartCount; ++p) if (p != PMenu) st[p].textSize *= st[p].scale;
    // Where the menu sits, how fast it moves, its sounds.
    auto place = [&](const char* key, float* out) {  // a fraction of the screen up to 1, else pixels at 1080p (menuX)
        float v = 0.f;
        const std::string t = util::trim(ini->get(key));
        if (t.empty()) return;
        if (!parseFloat(t, &v)) { bad.push_back(std::string(key) + " = " + t); return; }
        *out = std::max(0.f, std::min(4000.f, v));
    };
    place("menu_x", &g_wide.menuX);
    place("menu_y", &g_wide.menuY);
    {
        float v = 0.f;
        if (parseFloat(ini->get("selection_speed"), &v)) g_wide.selRate = v <= 0.001f ? 1e6f : 3.f / std::min(2.f, v);
        if (parseFloat(ini->get("open_fade"), &v)) g_wide.fadeTime = std::max(0.f, std::min(2.f, v));
        if (parseFloat(ini->get("sound_volume"), &v)) g_wide.soundVolume = std::max(0.f, std::min(1.f, v));
    }
    for (int k = 0; k < SfxCount; ++k) {
        const std::string v = util::trim(ini->get(kSfxKeys[k]));
        if (v.empty() || util::lower(v) == "none") continue;
        const std::wstring path = isAbsolutePath(v) ? util::toWide(v) : (g_imageDir.empty() ? themesDir() : g_imageDir) + util::toWide(v);
        if (util::fileExists(path)) g_wide.sounds[k] = path;
        else notes.push_back(std::string(kSfxKeys[k]) + " = " + v + ": no such file in the theme's folder");
    }
    // Particles and the animation clock.
    {
        float v = 0.f;
        const std::string fps = util::trim(ini->get("animation_fps"));
        if (!fps.empty()) {
            if (parseFloat(fps, &v)) g_wide.animFps = std::max(1.f, std::min(60.f, v)), g_wide.animSet = true;
            else bad.push_back("animation_fps = " + fps);
        }
        const std::string kind = util::lower(util::trim(ini->get("particles")));
        if (!kind.empty()) {
            int k = -1;
            for (int i = 0; i < int(sizeof(kParticleKinds) / sizeof(kParticleKinds[0])); ++i) if (kind == kParticleKinds[i]) k = i;
            if (kind == "off" || kind == "0") k = 0;
            if (k < 0) bad.push_back("particles = " + kind);
            else g_wide.pKind = uint8_t(k);
        }
        auto num = [&](const char* key, float lo, float hi, float* out) {
            const std::string t = util::trim(ini->get(key));
            if (t.empty()) return;
            if (parseFloat(t, &v)) *out = std::max(lo, std::min(hi, v)); else bad.push_back(std::string(key) + " = " + t);
        };
        float count = float(g_wide.pCount);
        num("particle_count", 1.f, 300.f, &count);
        g_wide.pCount = int(count);
        num("particle_speed", 0.05f, 5.f, &g_wide.pSpeed);
        num("particle_size", 1.f, 64.f, &g_wide.pSize);
        {
            const std::string c = util::trim(ini->get("particle_color"));
            if (!c.empty() && !parseStyleColor(c, &g_wide.pColor)) bad.push_back("particle_color = " + c);
        }
        {
            const std::string a = util::lower(util::trim(ini->get("particle_area")));
            int k = -1;
            for (int i = 0; i < 3; ++i) if (a == kParticleAreas[i]) k = i;
            if (!a.empty() && k < 0) bad.push_back("particle_area = " + a);
            else if (k >= 0) g_wide.pArea = uint8_t(k);
        }
        {
            const std::string d = util::lower(util::trim(ini->get("particle_direction")));
            if (d == "down" || d == "fall") g_wide.pDir = 1;
            else if (d == "up" || d == "rise") g_wide.pDir = -1;
            else if (!d.empty() && d != "auto" && d != "default") bad.push_back("particle_direction = " + d);
        }
        const std::string img = util::trim(ini->get("particle_image"));
        if (!img.empty() && util::lower(img) != "none") {
            g_wide.pTex = styleImage(img, &g_wide.pAspect);
            if (g_wide.pAspect <= 0.f) g_wide.pAspect = 1.f;
            if (g_wide.pTex < 0) notes.push_back("particle_image = " + img + ": no such picture in the theme's folder");
            if (g_wide.pKind == 0 && kind.empty()) g_wide.pKind = 7;  // a picture alone: falling pictures
        }
        if (g_wide.pKind == 7 && g_wide.pTex < 0) {
            notes.push_back("particles = image needs particle_image: none drawn");
            g_wide.pKind = 0;
        }
    }
    // Sizes the rest of Kerosene reads from th:: (the picture card, the text box, panels like the menu): the parts' own.
    th::BannerH = st[PBanner].height, th::TitleH = st[PTitle].height, th::CrumbH = st[PCrumb].height, th::RowH = st[PRow].height;
    th::FooterRowH = st[PFooter].height * 0.5f;
    th::TextTitle = st[PTitle].textSize, th::TextRow = st[PRow].textSize, th::TextDesc = st[PDesc].textSize;
    th::TextFooter = st[PFooter].textSize;
    // Said once per saved version of the file (applyTheme's log line decides): what was skipped, and why.
    static std::string s_said;
    const std::string sayKey = g_appliedFile + util::fmt("|%u|%u", g_appliedTime.dwLowDateTime, g_appliedTime.dwHighDateTime);
    if (s_said != sayKey) {
        s_said = sayKey;
        auto join = [](const std::vector<std::string>& v) {
            std::string o;
            for (size_t i = 0; i < v.size() && i < 12; ++i) o += (i ? ", " : "") + v[i];
            if (v.size() > 12) o += util::fmt(" and %d more", int(v.size() - 12));
            return o;
        };
        if (!unknown.empty()) util::log("theme: %s: unknown key(s), ignored: %s", g_appliedFile.c_str(), join(unknown).c_str());
        if (!bad.empty()) util::log("theme: %s: value(s) Aerosine can't read, ignored: %s", g_appliedFile.c_str(), join(bad).c_str());
        if (!coming.empty()) util::log("theme: %s: key(s) for a later Aerosine, not drawn yet: %s", g_appliedFile.c_str(), join(coming).c_str());
        for (const std::string& n : notes) util::log("theme: %s: %s", g_appliedFile.c_str(), n.c_str());
    }
}

// Build th:: and the accents for settings.accent: a built-in theme, or a file in themes\.
void applyTheme() {
    const int idx = settings.accent;
#define X(v, d, k) th::v = d;
    KEROSENE_THEME_COLORS(X)
    KEROSENE_THEME_SIZES(X)
#undef X
    th::MaxVisible = 11;
    g_look = ThemeLook{};
    g_appliedFile.clear();
    g_applied = idx;
    if (idx < kAccentCount) {
        const Accent& a = kAccents[std::max(0, idx)];
        g_acc = a.primary;
        g_acc2 = a.secondary;
        buildStyles(nullptr, 1.f, 1.f);
        return;
    }
    if (idx - kAccentCount >= int(g_custom.size())) {  // the file went away
        settings.accent = g_applied = 0;
        g_acc = kAccents[0].primary;
        g_acc2 = kAccents[0].secondary;
        buildStyles(nullptr, 1.f, 1.f);
        return;
    }
    const CustomTheme& ct = g_custom[size_t(idx - kAccentCount)];
    const std::wstring path = themePathOf(ct.file);
    g_imageDir = themeDirOf(ct.file);
    // 0.13.5: with what it imports, and its $variables
    util::Ini ini;
    std::vector<std::wstring> files;
    g_loadNotes.clear();
    if (g_override && g_overrideFile == ct.file) {  // the Theme Studio's keys (flat: no import, no $variables)
        ini = g_overrideIni;
        files.push_back(path);
    } else {
        loadThemeFile(path, ini, files, 0, &g_loadNotes);
        expandVariables(ini, &g_loadNotes);
    }
    g_appliedFile = ct.file;
    fileTime(path, &g_appliedTime);
    g_appliedFiles.clear();  // every file it read: saving any of them applies it again (watchTheme)
    for (const std::wstring& f : files) {
        FILETIME t{};
        fileTime(f, &t);
        g_appliedFiles.push_back({f, t});
    }
    // base: a built-in theme to start from (its accents; Christmas also brings snow and the candy cane)
    int base = 0;
    const std::string b = util::lower(util::trim(ini.get("base")));
    for (int i = 0; i < kAccentCount; ++i)
        if (!b.empty() && util::lower(kAccents[i].name).find(b) == 0) base = i;
    g_acc = kAccents[base].primary;
    g_acc2 = kAccents[base].secondary;
    if (base == kChristmasAccent) {
        g_look.snow = g_look.candy = true;
        th::BannerTop = kXmasBannerTop;
        th::BannerBottom = kXmasBannerBottom;
    }
    parseColor(ini.get("accent"), &g_acc);
    parseColor(ini.get("accent2"), &g_acc2);
#define X(v, d, k) parseColor(ini.get(k), &th::v);
    KEROSENE_THEME_COLORS(X)
#undef X
    // menu_scale (0.13.5): the whole menu bigger or smaller, every text and every bar (and its width: menuWidth)
    float menuScale = 1.f;
    if (parseFloat(ini.get("menu_scale"), &menuScale)) menuScale = std::max(0.5f, std::min(2.f, menuScale));
    else menuScale = 1.f;
    const float textScale = std::max(0.5f, std::min(2.f, ini.getf("text_scale", 1.f))) * menuScale;
    const float sizeScale = std::max(0.5f, std::min(2.f, ini.getf("size_scale", 1.f))) * menuScale;
#define X(v, d, k) th::v = std::max(0.f, std::min(0.3f, ini.getf(k, th::v)));
    KEROSENE_THEME_SIZES(X)
#undef X
    // 0.13.5: the frame and the glow are pixels, not fractions of the screen (held to 0.3 above, they never showed)
    th::BorderPx = std::max(0.f, std::min(64.f, ini.getf("border_width", 0.f)));
    th::GlowPx = std::max(0.f, std::min(200.f, ini.getf("glow_size", 0.f)));
    for (float* t : {&th::TextTitle, &th::TextRow, &th::TextDesc, &th::TextSmall, &th::TextFooter}) *t *= textScale;
    for (float* t : {&th::BannerH, &th::TitleH, &th::CrumbH, &th::RowH, &th::FooterRowH}) *t *= sizeScale;
    th::MaxVisible = std::max(4, std::min(20, ini.geti("rows_visible", th::MaxVisible)));
    auto flag = [&](const char* k, bool* v) { *v = ini.geti(k, *v ? 1 : 0) != 0; };
    flag("snow", &g_look.snow);
    flag("candy_cane", &g_look.candy);
    flag("row_stripes", &g_look.stripes);
    flag("banner_lines", &g_look.bannerLines);
    flag("show_site", &g_look.site);
    flag("show_version", &g_look.version);
    flag("page_title_images", &g_look.pageTitles);
    flag("selection_bar", &g_look.selBar);
    g_look.logo = themeImage(ini, "logo_image", &g_look.logoAspect);
    g_look.banner = themeImage(ini, "banner_image");
    g_look.background = themeImage(ini, "background_image");
    g_look.selection = themeImage(ini, "selection_image");
    g_look.description = themeImage(ini, "description_image");
    g_look.footer = themeImage(ini, "footer_image");
    g_look.logoScale = std::max(0.2f, std::min(1.5f, ini.getf("logo_scale", 1.f)));
    auto opacity = [&](const char* k) {  // 0 to 1, or a percentage (0.13.5)
        float v = ini.getf(k, 1.f);
        const std::string t = util::trim(ini.get(k));
        if (!t.empty() && t.back() == '%') parseFloat(t, &v);
        return std::max(0.f, std::min(1.f, v));
    };
    g_look.bannerAlpha = opacity("banner_image_opacity");
    g_look.backgroundAlpha = opacity("background_image_opacity");
    g_look.selectionAlpha = opacity("selection_image_opacity");
    buildStyles(&ini, textScale, sizeScale);
    // Opening the menu re-reads the theme (reloadThemes): only a different file, or the same file saved again, is news.
    static std::string s_loggedFile;
    static FILETIME s_loggedTime{};
    if (s_loggedFile != ct.file || CompareFileTime(&s_loggedTime, &g_appliedTime) != 0) {
        s_loggedFile = ct.file;
        s_loggedTime = g_appliedTime;
        util::log("theme: %s (%s) applied", ct.name.c_str(), ct.file.c_str());
    }
}
void ensureTheme() {
    if (g_applied != settings.accent) applyTheme();
}
void watchTheme() {  // drawMenu only
    // Live editing: save the theme file and it's re-read within a second.
    const double now = util::now();
    if (g_appliedFile.empty() || now < g_nextWatch) return;
    g_nextWatch = now + 1.0;
    if (g_override && g_overrideFile == g_appliedFile) return;  // the Theme Studio has it (and watches its file itself)
    bool changed = false;
    for (const auto& f : g_appliedFiles) {  // the theme's file, and the ones it imports
        FILETIME t;
        if (fileTime(f.first, &t) && CompareFileTime(&t, &f.second) != 0) changed = true;
    }
    if (changed) {
        g_texCache.clear();  // images may have changed too (the old textures stay with ViceHook)
        g_gifs.clear();
        applyTheme();
    }
}
}  // namespace

std::vector<std::string> themeNames() {
    std::vector<std::string> v(kAccentNames, kAccentNames + kAccentCount);
    for (const CustomTheme& t : g_custom) v.push_back(t.name);
    return v;
}
int themeCount() { return kAccentCount + int(g_custom.size()); }
std::string themeFile(int idx) { return idx >= kAccentCount && idx < themeCount() ? g_custom[size_t(idx - kAccentCount)].file : ""; }
int themeByFile(const std::string& file) {
    for (size_t i = 0; i < g_custom.size(); ++i)
        if (util::lower(g_custom[i].file) == util::lower(file)) return kAccentCount + int(i);
    return -1;
}
static void refreshThemeLists(const std::vector<std::string>& names);
int reloadThemes() {
    const std::string keep = themeFile(settings.accent);
    std::vector<CustomTheme> found;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((themesDir() + L"*.ini").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            CustomTheme t;
            t.file = util::toUtf8(fd.cFileName);
            util::Ini ini;
            ini.load(themesDir() + fd.cFileName);
            t.name = util::trim(ini.get("name"));
            if (t.name.empty()) t.name = t.file.substr(0, t.file.size() - 4);
            found.push_back(t);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    // 0.13.5: a theme in a folder of its own, themes\<folder>\theme.ini, its pictures, fonts and sounds beside it.
    h = FindFirstFileW((themesDir() + L"*").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.') continue;
            const std::wstring ini = themesDir() + fd.cFileName + L"\\theme.ini";
            if (!util::fileExists(ini)) continue;
            CustomTheme t;
            t.file = "dir:" + util::toUtf8(fd.cFileName) + "/theme.ini";
            util::Ini meta;
            meta.load(ini);
            t.name = util::trim(meta.get("name"));
            if (t.name.empty()) t.name = util::toUtf8(fd.cFileName);
            found.push_back(t);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    // Themes of addons: "<addon name>: <name>", and never replacing a built-in or another theme.
    for (const auto& src : addons::themeSources()) {
        const std::wstring dir = util::dataDir() + L"addons\\" + util::toWide(src.first) + L"\\themes\\";
        WIN32_FIND_DATAW ad;
        HANDLE ah = FindFirstFileW((dir + L"*.ini").c_str(), &ad);
        if (ah == INVALID_HANDLE_VALUE) continue;
        int n = 0;
        do {
            if ((ad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || ++n > 50) continue;
            CustomTheme t;
            t.file = src.first + "/" + util::toUtf8(ad.cFileName);
            util::Ini ini;
            ini.load(dir + ad.cFileName);
            std::string nm = util::trim(ini.get("name"));
            if (nm.empty()) nm = util::toUtf8(ad.cFileName).substr(0, util::toUtf8(ad.cFileName).size() - 4);
            t.name = src.second + ": " + nm;
            found.push_back(t);
        } while (FindNextFileW(ah, &ad));
        FindClose(ah);
    }
    // Workshop themes (0.13.5): "Workshop: <name>"; the one being tried on, "Preview: <name>".
    for (const workshop::ThemeDir& src : workshop::themeDirs()) {
        WIN32_FIND_DATAW wd;
        HANDLE wh = FindFirstFileW((src.dir + L"*.ini").c_str(), &wd);
        if (wh == INVALID_HANDLE_VALUE) continue;
        do {
            if (wd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            CustomTheme t;
            const std::string fn = util::toUtf8(wd.cFileName);
            t.file = src.key + "/" + fn;
            util::Ini ini;
            ini.load(src.dir + wd.cFileName);
            std::string nm = util::trim(ini.get("name"));
            if (nm.empty()) nm = src.name;
            t.name = (src.key.compare(0, 4, "wsp:") == 0 ? "Preview: " : "Workshop: ") + nm;
            found.push_back(t);
        } while (FindNextFileW(wh, &wd));
        FindClose(wh);
    }
    std::sort(found.begin(), found.end(), [](const CustomTheme& a, const CustomTheme& b) { return util::lower(a.name) < util::lower(b.name); });
    g_custom = found;
    // Keep the selected custom theme selected (its index can move); a deleted one falls back to Vice Violet.
    if (!keep.empty()) {
        const int i = themeByFile(keep);
        settings.accent = i >= 0 ? i : 0;
    }
    settings.accent = std::max(0, std::min(settings.accent, themeCount() - 1));
    g_applied = -1;  // re-read the selected file (images stay cached by path: no new textures)
    // The theme pickers (every list row bound to settings.accent) get the new names.
    refreshThemeLists(themeNames());
    return int(g_custom.size());
}
uint32_t accent() { ensureTheme(); return g_acc; }
uint32_t accent2() { ensureTheme(); return g_acc2; }
// 0.12.0: the theme in effect for panels drawn like the menu (the Spooner's object browser). Made again only when the
// theme changes.
const PanelLook& panelLook() {
    ensureTheme();
    static PanelLook l;
    static int s_for = -2;
    static std::string s_file;
    if (s_for != g_applied || s_file != g_appliedFile) {
        s_for = g_applied;
        s_file = g_appliedFile;
        l.titleBar = th::TitleBar, l.crumbBar = th::CrumbBar, l.panel = th::Panel, l.stripe = th::RowStripe;
        l.descBg = th::DescBg, l.footerBg = th::FooterBg, l.track = th::Track, l.text = th::Text, l.textSel = th::TextSel;
        l.textDim = th::TextDim, l.textMuted = th::TextMuted, l.sel = th::Sel ? th::Sel : g_acc, l.shadow = th::Shadow;
        l.titleH = th::TitleH, l.crumbH = th::CrumbH, l.rowH = th::RowH, l.padX = th::PadX, l.footerRowH = th::FooterRowH;
        l.textTitle = th::TextTitle, l.textRow = th::TextRow, l.textDesc = th::TextDesc, l.textSmall = th::TextSmall;
        l.textFooter = th::TextFooter;
    }
    return l;
}

// 0.13.5: where the menu is and how wide: the theme's menu_x, menu_y and menu_width (a fraction of the screen up to 1,
// else pixels at 1080p) and menu_scale, else the player's Position X / Y and Menu Width.
float menuX() {
    ensureTheme();
    const float v = g_wide.menuX;
    return v < 0.f ? settings.x : v <= 1.f ? v : v / (1080.f * winAspect());  // pixels at 1080p
}
float menuY() {
    ensureTheme();
    const float v = g_wide.menuY;
    return v < 0.f ? settings.y : v <= 1.f ? v : v / 1080.f;
}
float menuWidth() {
    ensureTheme();
    const Style& m = S(PMenu);
    float base = settings.width;
    if (m.width >= 0.f) base = std::max(0.08f, std::min(0.95f, m.width <= 1.f ? m.width : m.width / (1080.f * winAspect())));
    return base * m.scale;
}

// ---------------------------------------------------------------------------------------------
//  Menu model
// ---------------------------------------------------------------------------------------------
namespace {
std::deque<Menu> g_menus;  // deque: references stay valid while menus are created during building
// chain (0.13.0): the link keys pressed from the Main Menu to reach this page (RowRef::chain); null when it was opened
// some other way (an action that pushes a page), so where it is isn't known.
using Chain = std::shared_ptr<const std::vector<std::string>>;
struct Frame { int menu; int sel; int top; Chain chain; };
std::vector<Frame> g_nav;
std::vector<uint32_t> g_builtAt;  // per page: the frame its rows were last built by findRef (one build per page a frame)
uint32_t g_frameNo = 1;
std::vector<int> g_building;      // pages whose rebuild() is running now (never built again from inside it)
bool g_open = false, g_blockLinger = false;

// ---- A theme's sounds (0.13.5) ----------------------------------------------------------------------------------------
// sound_nav (moving, and a value changing), sound_select, sound_back, sound_toggle, sound_open, sound_close, sound_error
// (something refused): WAV or MP3 files in the theme's folder, played by ViceHook (audioPlay, 0.14.0 and later) at
// sound_volume times Settings > Appearance > Menu Sounds Volume, only while the menu is open (a Key Binding running a
// row with the menu closed plays nothing). Moving fast stops the last move's sound rather than piling them up.
std::vector<std::string> g_sfxPlayed;  // the simulator: what played
void playSfx(Sfx k) {
    if (!settings.menuSounds || settings.menuSoundVolume <= 0 || (!g_open && k != SfxClose)) return;
    ensureTheme();
    const std::wstring& file = g_wide.sounds[k];
    if (file.empty()) return;
    resolveText();
    static bool s_said = false;
    if (!g_vt.play) {
        if (!s_said) util::log("theme: this ViceHook.dll can't play sounds (ViceHook 0.14.0 and later can): the theme's sounds are off");
        s_said = true;
        return;
    }
    static int s_last[SfxCount] = {};
    static double s_when[SfxCount] = {};
    const double now = util::now();
    if (s_last[k] > 0 && now - s_when[k] < 0.25 && g_vt.stop) g_vt.stop(s_last[k]);  // a held key: the newest only
    const float vol = g_wide.soundVolume * float(settings.menuSoundVolume) / 100.f;
    s_last[k] = g_vt.play(file.c_str(), vol, FALSE);
    // (0.15.0) ViceHook keeps a sound in memory until it's stopped, also one that's over.
    static std::vector<std::pair<int, double>> s_played;
    while (!s_played.empty() && now - s_played.front().second > 60) {
        if (g_vt.stop) g_vt.stop(s_played.front().first);
        s_played.erase(s_played.begin());
    }
    if (s_last[k] > 0) s_played.push_back({s_last[k], now});
    s_when[k] = now;
    if (g_sfxPlayed.size() < 256) g_sfxPlayed.push_back(kSfxKeys[k]);
}
float g_fade = 0.f, g_hl = 0.f;
bool g_snap = true;

void clampScroll(Frame& f, int n) {
    int vis = std::min(n, th::MaxVisible);
    if (n <= 0) { f.sel = f.top = 0; return; }
    f.sel = std::max(0, std::min(f.sel, n - 1));
    if (f.sel < f.top) f.top = f.sel;
    if (f.sel >= f.top + vis) f.top = f.sel - vis + 1;
    f.top = std::max(0, std::min(f.top, n - vis));
}
}  // namespace

int create(const char* title, const char* image) {
    g_menus.emplace_back();
    g_menus.back().title = title ? title : "";
    g_menus.back().image = image ? image : "";
    return int(g_menus.size() - 1);
}
Menu& get(int id) { return g_menus[size_t(id)]; }
int menuCount() { return int(g_menus.size()); }
static void refreshThemeLists(const std::vector<std::string>& names) {
    for (Menu& m : g_menus)
        for (Item& it : m.items)
            if (it.i == &settings.accent) it.opts = names;
}
int currentMenu() { return g_nav.empty() ? -1 : g_nav.back().menu; }
std::string pageName(int id) {
    if (id < 0 || id >= int(g_menus.size())) return std::string();
    const Menu& m = g_menus[size_t(id)];
    return m.image.empty() ? m.title : m.image;
}

static Item& addItem(Menu& m, Type t, std::string label, std::string desc) {
    m.items.emplace_back();
    Item& it = m.items.back();
    it.type = t;
    it.key = label;
    it.label = i18n::tr(label);
    it.desc = i18n::tr(desc);
    return it;
}
Menu& Menu::action(std::string l, std::string d, std::function<void()> fn) {
    addItem(*this, Type::Action, std::move(l), std::move(d)).fn = std::move(fn);
    return *this;
}
Menu& Menu::toggle(std::string l, bool* v, std::string d, std::function<void()> c) {
    Item& it = addItem(*this, Type::Toggle, std::move(l), std::move(d));
    it.b = v; it.fn = std::move(c);
    return *this;
}
Menu& Menu::integer(std::string l, int* v, int mn, int mx, int step, const char* f, std::string d, std::function<void()> c) {
    Item& it = addItem(*this, Type::Int, std::move(l), std::move(d));
    it.i = v; it.imin = mn; it.imax = mx; it.istep = step; it.fmt = f; it.fn = std::move(c);
    return *this;
}
Menu& Menu::real(std::string l, float* v, float mn, float mx, float step, const char* f, std::string d, std::function<void()> c) {
    Item& it = addItem(*this, Type::Float, std::move(l), std::move(d));
    it.f = v; it.fmin = mn; it.fmax = mx; it.fstep = step; it.fmt = f; it.fn = std::move(c);
    return *this;
}
Menu& Menu::list(std::string l, int* idx, std::vector<std::string> o, std::string d, std::function<void()> c) {
    Item& it = addItem(*this, Type::List, std::move(l), std::move(d));
    it.i = idx; it.opts = std::move(o); it.fn = std::move(c);
    return *this;
}
Menu& Menu::link(std::string l, int target, std::string d, std::function<void()> before) {
    Item& it = addItem(*this, Type::Link, std::move(l), std::move(d));
    it.target = target; it.fn = std::move(before);
    return *this;
}
Menu& Menu::info(std::string l, std::string d, std::function<std::string()> v) {
    addItem(*this, Type::Info, std::move(l), std::move(d)).value = std::move(v);
    return *this;
}
static const std::string kSoon = "Coming soon.";  // soon()'s reason: drawValue tags such a row COMING SOON, a copy in Favorites too
Menu& Menu::exp() { if (!items.empty() && items.back().offWhy.empty()) items.back().badge = Badge::Exp; return *this; }
Menu& Menu::na() { if (!items.empty()) items.back().badge = Badge::NA; return *this; }
// The row's description is left as it is: the reason is put before it when it's drawn. Favorites and Search All copy both.
Menu& Menu::offIf(std::string why) {
    if (!items.empty() && !why.empty()) items.back().badge = Badge::NA, items.back().offWhy = std::move(why);
    return *this;
}
Menu& Menu::soon() { return offIf(i18n::tr(kSoon)); }
Menu& Menu::val(std::function<std::string()> v) { if (!items.empty()) items.back().value = std::move(v); return *this; }
Menu& Menu::noWrap() { if (!items.empty()) items.back().wrap = false; return *this; }
Menu& Menu::onEnter(std::function<void()> fn) { if (!items.empty()) items.back().enter = std::move(fn); return *this; }
Menu& Menu::noSave() { if (!items.empty()) items.back().remember = false; return *this; }
Menu& Menu::quietRestore() { if (!items.empty()) items.back().quiet = true; return *this; }
Menu& Menu::keyNames() { if (!items.empty()) items.back().rawOpts = true; return *this; }
Menu& Menu::saveAs(std::string key) { if (!items.empty()) items.back().key = std::move(key); return *this; }
Menu& Menu::setsHotkey(Hotkey h) { if (!items.empty()) items.back().hotkeyRow = int(h); return *this; }
Menu& Menu::markNew(const char* version) { if (!items.empty()) items.back().newIn = version; return *this; }
Menu& Menu::rememberUnder(const char* page) { if (!items.empty()) items.back().rememberAs = page; return *this; }
Menu& Menu::swatch(std::function<uint32_t()> c) { if (!items.empty()) items.back().swatch = std::move(c); return *this; }
Menu& Menu::thing(const char* kind, std::string id) {
    if (!items.empty()) items.back().thing = std::make_shared<const Thing>(Thing{kind, std::move(id)});
    return *this;
}

// ---- NEW tags (0.11.0) ---------------------------------------------------------------------------------------------
// A row marked new in this version (markNew("0.11.0")) shows a small NEW pill after its name, in the theme's accent,
// until you've seen it: resting on it for 0.6 s, or using it. A page new in this version (Menu::newIn) shows the pill on
// the rows that link to it, until you open it; its own rows aren't tagged. A link to a page with something new in it
// further down shows only a small dot, so the pages above stay quiet. Tags of an older version never show: nothing to
// clean up at the next release. Seen ones are kept in settings.ini (new_seen=<version>:<ids>); Settings > NEW Tags
// switches them all off.
namespace {
std::unordered_set<uint32_t> g_seenNew;
bool g_newDirty = false;          // seen something: settings.ini is written when the menu closes, or a few seconds on
double g_newSavedAt = 0;
int g_dwellMenu = -1, g_dwellSel = -1;
double g_dwellSince = 0;
int g_newGen = 0;                 // bumped when what's seen changes: the page dots are worked out again
std::vector<int8_t> g_pageNew;    // per page: 1 something unseen in it or under it, 0 nothing (-1 not worked out)
int g_pageNewGen = -1;
double g_pageNewAt = -1;
constexpr double kNewDwell = 0.6;

// NEW tags belong to a release series: in 0.11.1 a row marked "0.11.0" or "0.11.1" is new, so a fix release keeps the
// tags of the feature release before it (and what you've seen of them) and its own new rows get one too. versionNow()
// names the series ("0.11.0" for every 0.11.x): it keys new_seen= in settings.ini, so what you've seen carries over
// from one 0.11.x to the next. Made once (0.11.1: it was built twice for every row the menu drew).
const std::string& versionNow() {
    static const std::string v = [] {
        const std::string s = KEROSENE_VERSION_STRING;  // "0.11.1-alpha"
        const size_t dot = s.find('.', s.find('.') + 1);
        return (dot == std::string::npos ? s.substr(0, s.find('-')) : s.substr(0, dot)) + ".0";
    }();
    return v;
}
// The patch number of a version in this series up to this build ("0.11.0" -> 0, "0.11.1" -> 1), else -1.
int seriesPatch(const char* v) {
    if (!v) return -1;
    const std::string& base = versionNow();
    const size_t n = base.size() - 1;  // "0.11."
    if (strncmp(v, base.c_str(), n) != 0) return -1;
    char* end = nullptr;
    const long p = strtol(v + n, &end, 10);
    if (end == v + n || *end || p < 0 || p > KEROSENE_VERSION_PATCH || p > 63) return -1;
    return int(p);
}
uint64_t g_allSeenPatches = 0;  // bit k: Mark All as Seen covered version <series>.k (worked out when what's seen is set)
bool thisVersion(const char* v) {
    const int p = seriesPatch(v);
    return p >= 0 && !((g_allSeenPatches >> p) & 1);
}
uint32_t fnv32(const std::string& s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) { h ^= c; h *= 16777619u; }
    return h;
}
uint32_t rowId(int menu, const Item& it) { return fnv32(pageName(menu) + "|" + (it.key.empty() ? it.label : it.key)); }
uint32_t pageId(int menu) { return fnv32("page|" + pageName(menu)); }
// Mark All as Seen, one id per version ("all|0.11.0", as 0.11.0 wrote it): pages not built yet too. A later fix
// release's own new rows still get their tags.
uint32_t allSeenId(int patch) {
    const std::string& base = versionNow();
    return fnv32("all|" + base.substr(0, base.size() - 1) + std::to_string(patch));
}
void workOutAllSeen() {
    g_allSeenPatches = 0;
    for (int k = 0; k <= KEROSENE_VERSION_PATCH && k < 64; ++k)
        if (g_seenNew.count(allSeenId(k))) g_allSeenPatches |= uint64_t(1) << k;
}
bool tagsOn() { return settings.newTags; }
bool pageIsNew(int menu) {  // the page itself, not opened yet
    return tagsOn() && thisVersion(g_menus[size_t(menu)].newIn) && !g_seenNew.count(pageId(menu));
}
bool rowIsNew(int menu, const Item& it) { return tagsOn() && thisVersion(it.newIn) && !g_seenNew.count(rowId(menu, it)); }
void seeNew(uint32_t id) {
    if (g_seenNew.insert(id).second) { g_newDirty = true; ++g_newGen; }
}
// Something unseen on this page or on a page it links to (worked out for every page at once, a depth-first walk).
bool pageHasNewInside(int menu) {
    const double now = util::now();
    if (g_pageNewGen != g_newGen || g_pageNew.size() != g_menus.size() || now - g_pageNewAt > 2.0) {  // dynamic pages change
        g_pageNew.assign(g_menus.size(), -1);
        g_pageNewGen = g_newGen;
        g_pageNewAt = now;
    }
    int8_t& c = g_pageNew[size_t(menu)];
    if (c >= 0) return c != 0;
    c = 0;  // a page linking back to one being worked out counts it as nothing (no loops)
    bool found = false;
    const Menu& m = g_menus[size_t(menu)];
    for (const Item& it : m.items) {
        if (found) break;
        if (rowIsNew(menu, it)) { found = true; break; }
        if (it.type == Type::Link && it.target >= 0 && it.target < int(g_menus.size()) &&
            (pageIsNew(it.target) || pageHasNewInside(it.target))) { found = true; break; }
    }
    g_pageNew[size_t(menu)] = found ? 1 : 0;
    return found;
}
}  // namespace

// Simulator only: does a link to this page show the NEW dot (something unseen on it or further in)?
bool testPageDot(int menu) { return menu >= 0 && menu < menuCount() && tagsOn() && pageHasNewInside(menu); }
int testPageByTitle(const char* title) {
    for (int i = 0; i < menuCount(); ++i)
        if (g_menus[size_t(i)].title == title) return i;
    return -1;
}
namespace { std::string valueText(const Item& it); }  // Rendering, below
// Simulator only: the value a row shows, in the current language (key: the row's English label); "" if no such row.
std::string testRowValue(int menu, const char* key) {
    if (menu < 0 || menu >= menuCount()) return "";
    for (const Item& it : g_menus[size_t(menu)].items)
        if (it.key == key) return valueText(it);
    return "";
}
// Simulator only (0.15.5): Ghost Observer's pad buttons, Pad Combo Window, and the lone buttons the player knows about.
int& testGhostPad() { return settings.pads[int(Hotkey::Ghost)]; }
int& testPadWindow() { return settings.padWindow; }
int& testLoneTold() { return settings.loneTold; }

// Simulator only (0.13.0): the text box, the page shown and its selected row.
std::string testTextValue();
std::string testCurrentTitle() { return g_nav.empty() ? std::string() : g_menus[size_t(g_nav.back().menu)].title; }
std::string testSelectedLabel() {
    if (g_nav.empty()) return "";
    const Frame& f = g_nav.back();
    const std::vector<Item>& items = g_menus[size_t(f.menu)].items;
    return f.sel >= 0 && f.sel < int(items.size()) ? items[size_t(f.sel)].label : std::string();
}
int testRowToggle(int menu, const char* key) {  // a switch's value (1 / 0), -1 if no such switch
    if (menu < 0 || menu >= menuCount()) return -1;
    for (const Item& it : g_menus[size_t(menu)].items)
        if (it.key == key && it.type == Type::Toggle && it.b) return *it.b ? 1 : 0;
    return -1;
}
std::vector<std::string> testRowLabels() {
    std::vector<std::string> out;
    if (g_nav.empty()) return out;
    for (const Item& it : g_menus[size_t(g_nav.back().menu)].items) out.push_back(it.label);
    return out;
}

std::string seenNewList() {
    std::string out = versionNow() + ":";
    bool first = true;
    for (uint32_t id : g_seenNew) { out += (first ? "" : ",") + util::fmt("%08x", id); first = false; }
    return out;
}
void setSeenNewList(const std::string& list) {
    g_seenNew.clear();
    g_allSeenPatches = 0;
    const size_t colon = list.find(':');
    if (colon == std::string::npos || list.substr(0, colon) != versionNow()) return;  // another version's: none seen
    size_t p = colon + 1;
    while (p < list.size()) {
        size_t e = list.find(',', p);
        if (e == std::string::npos) e = list.size();
        if (e > p) g_seenNew.insert(uint32_t(strtoul(list.substr(p, e - p).c_str(), nullptr, 16)));
        p = e + 1;
    }
    workOutAllSeen();
    ++g_newGen;
}
void markAllNewSeen() {
    for (int id = 0; id < int(g_menus.size()); ++id) {
        if (thisVersion(g_menus[size_t(id)].newIn)) g_seenNew.insert(pageId(id));
        for (const Item& it : g_menus[size_t(id)].items)
            if (thisVersion(it.newIn)) g_seenNew.insert(rowId(id, it));
    }
    for (int k = 0; k <= KEROSENE_VERSION_PATCH && k < 64; ++k) g_seenNew.insert(allSeenId(k));
    workOutAllSeen();
    g_newDirty = true;
    ++g_newGen;
}
// A row used (changed, pressed) is seen too.
static void usedNew(const Item& it) {
    if (!it.newIn || g_nav.empty()) return;
    const int menu = g_nav.back().menu;
    const std::vector<Item>& items = g_menus[size_t(menu)].items;
    if (&it >= items.data() && &it < items.data() + items.size() && thisVersion(it.newIn)) seeNew(rowId(menu, it));
}
// Every frame: resting on a NEW row sees it; what's seen is written to settings.ini when the menu closes (or every 5 s).
static void newTick(double now) {
    if (g_open && !g_nav.empty()) {
        const Frame& f = g_nav.back();
        const std::vector<Item>& items = g_menus[size_t(f.menu)].items;
        if (f.sel >= 0 && f.sel < int(items.size())) {
            if (f.menu != g_dwellMenu || f.sel != g_dwellSel) {
                g_dwellMenu = f.menu, g_dwellSel = f.sel, g_dwellSince = now;
            } else if (now - g_dwellSince >= kNewDwell && rowIsNew(f.menu, items[size_t(f.sel)])) {
                seeNew(rowId(f.menu, items[size_t(f.sel)]));
            }
        }
    }
    if (g_newDirty && (!g_open || now - g_newSavedAt > 5.0)) {
        g_newDirty = false;
        g_newSavedAt = now;
        settingsm::save();
    }
}
int unseenNewCount() {
    // Settings' NEW count shows every frame its row does: worked out again when something is seen, or once a second
    // (pages built meanwhile), not by walking every row of every page each frame (0.11.1).
    static int n = 0, gen = -1;
    static bool tags = false;
    static size_t pages = 0;
    static double at = -1;
    const double now = util::now();
    if (gen == g_newGen && tags == tagsOn() && pages == g_menus.size() && at >= 0 && now - at < 1.0) return n;
    gen = g_newGen;
    tags = tagsOn();
    pages = g_menus.size();
    at = now;
    n = 0;
    for (int id = 0; id < int(g_menus.size()); ++id) {
        if (pageIsNew(id)) ++n;
        for (const Item& it : g_menus[size_t(id)].items) n += rowIsNew(id, it);
    }
    return n;
}
Menu& Menu::right(std::function<void()> fn, std::string hint) {
    if (!items.empty()) items.back().onRight = std::move(fn), items.back().rightHint = std::move(hint);
    return *this;
}

static void runRebuild(int id) {
    Menu& m = get(id);
    if (m.rebuild) {
        g_building.push_back(id);
        m.items.clear();
        auto build = m.rebuild;  // a copy: a page may replace its own rebuild
        build(m);
        g_building.pop_back();
        remember::pageBuilt(id);  // the first build of a dynamic page gives its rows' defaults
    }
}
void rebuildMenu(int id) { if (id >= 0 && id < menuCount()) runRebuild(id); }

// The chain of a page about to be opened from the page shown (0.13.0): that page's chain and the key of its link to
// `id` (the selected row first; a copy of a link goes by its original). Unknown when the page shown has no chain or no
// link to it (an action opened it).
static Chain g_pushChain;  // set just before a push that knows its chain (Favorites, Search All, goToRef)
static Chain chainFor(int id) {
    if (g_pushChain) {
        Chain c = std::move(g_pushChain);
        g_pushChain = nullptr;
        return c;
    }
    if (g_nav.empty()) return id == 0 ? std::make_shared<const std::vector<std::string>>() : nullptr;
    const Frame& top = g_nav.back();
    const std::vector<Item>& items = g_menus[size_t(top.menu)].items;
    int found = -1;
    if (top.sel >= 0 && top.sel < int(items.size()) && items[size_t(top.sel)].type == Type::Link && items[size_t(top.sel)].target == id)
        found = top.sel;
    for (int i = 0; found < 0 && i < int(items.size()); ++i)
        if (items[size_t(i)].type == Type::Link && items[size_t(i)].target == id) found = i;
    if (found < 0) return nullptr;
    const Item& link = items[size_t(found)];
    if (link.ref) {
        if (!link.ref->chainKnown) return nullptr;
        auto c = std::make_shared<std::vector<std::string>>(link.ref->chain);
        c->push_back(link.ref->key);
        return c;
    }
    if (!top.chain) return nullptr;
    auto c = std::make_shared<std::vector<std::string>>(*top.chain);
    c->push_back(link.key);
    return c;
}

void push(int id) {
    if (id < 0 || id >= int(g_menus.size())) return;
    // 0.15.0 (#411): the Main Menu goes under the first page, whoever opens it (a key binding, before the menu was opened
    // once): without it Back had nowhere to go, and the page was the menu's first one until a restart.
    if (menustack::homeFirst(g_nav.size(), id)) {
        Chain chain = std::move(g_pushChain);  // it's the page's, not the Main Menu's
        g_pushChain = nullptr;
        push(menustack::kHome);
        g_pushChain = std::move(chain);
    }
    if (thisVersion(g_menus[size_t(id)].newIn)) seeNew(pageId(id));  // a new page, opened: its NEW tag has done its job
    Chain chain = chainFor(id);
    runRebuild(id);
    g_nav.push_back({id, 0, 0, std::move(chain)});
    g_snap = true;
}
void pop() {
    if (g_nav.size() > 1) {
        playSfx(SfxBack);
        g_nav.pop_back();
        runRebuild(g_nav.back().menu);
        clampScroll(g_nav.back(), int(get(g_nav.back().menu).items.size()));
        g_snap = true;
    } else {
        close();
    }
}
void refresh() {
    if (g_nav.empty()) return;
    runRebuild(g_nav.back().menu);
    clampScroll(g_nav.back(), int(get(g_nav.back().menu).items.size()));
}
void open() {
    if (g_nav.empty()) push(0);
    else refresh();
    g_open = true;
    reloadThemes();  // pick up theme files added while the menu was closed
    g_snap = true;
    playSfx(SfxOpen);
}
namespace {
std::function<void(int, int)> g_pick;  // pickRow (Key Bindings): the next Enter / A on a row picks it instead of running it
}  // namespace
void close() {
    if (g_open) playSfx(SfxClose);
    g_open = false;
    g_blockLinger = true;
    if (g_pick) {
        g_pick = nullptr;
        util::notify("Key binding cancelled");
    }
}
bool isOpen() { return g_open; }
std::vector<std::string> testSounds() { auto v = g_sfxPlayed; g_sfxPlayed.clear(); return v; }
bool hidden() { return settings.cleanMode && !g_open; }

// ---------------------------------------------------------------------------------------------
//  Input
// ---------------------------------------------------------------------------------------------
namespace {
bool g_down[256];
int g_presses[256];       // presses since last frame (a tap shorter than a frame still counts)
bool g_pressedNow[256];   // this frame's view
int g_pressMods[256];     // the modifiers held when each key was last pressed (kModCtrl | kModAlt | kModShift)
int g_capturedMods = 0;   // the modifiers held with the key a capture got (captureAnyKey)
double g_keepAllUntil = 0;  // every key kept from the game until then: Esc that ended a capture (no pause menu)
int modsFrom(BOOL alt) {
    int m = 0;
    if (g_down[VK_CONTROL] || g_down[VK_LCONTROL] || g_down[VK_RCONTROL]) m |= kModCtrl;
    if (alt || g_down[VK_MENU] || g_down[VK_LMENU] || g_down[VK_RMENU]) m |= kModAlt;
    if (g_down[VK_SHIFT] || g_down[VK_LSHIFT] || g_down[VK_RSHIFT]) m |= kModShift;
    return m;
}
bool isModifier(int vk) {
    return vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL || vk == VK_MENU || vk == VK_LMENU ||
           vk == VK_RMENU || vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT;
}
bool g_usingPad = false;
util::Pad g_padRaw{};      // 0.13.5: the reading pollPad got this frame (addons' pad_state, input.cpp)
bool g_padRawAny = false;
DWORD g_pollPressAt[256] = {};      // when the direct pad poll counted a press (GetTickCount)
DWORD g_handlerPressAt[256] = {};   // when ViceHook's keyboard handler counted one

// 0.14.2 (#335): presses between two of ViceHook's key reads (tap_rescue.h). ViceHook reads keys and pads once a script
// frame, 12 to 40 times a second on many PCs, so a quick tap could fall between two reads and never reach the menu
// ("press twice"). The game window's key messages (guardProc, below; each press and release, with the time Windows
// took it) and Xbox pads read from XInput on a thread of Kerosene's own (padTapMain) catch every tap; the menu gets the
// ones ViceHook didn't show it. Only the menu's own keys: its moves while it's open, and the key that opens it.
taps::Rescue g_rescue;                    // script thread: the presses ViceHook gave
std::atomic<bool> g_rescueKey[256];       // the keys taps are kept for (set on the script thread)
std::mutex g_tapMx;                       // the finished taps, from the window's thread and the pad thread
std::vector<taps::Tap> g_tapQueue;
taps::Edges g_msgEdges;                   // the window's key messages (under g_tapMx)
std::atomic<bool> g_legacyKeys{false};    // the window gets WM_KEYDOWN (else its raw input is read for keys)
std::atomic<bool> g_consoleMaybe{false};  // ViceHook's console key pressed: no keys reach plugins until it's closed
std::atomic<int> g_consoleKey{0xC0};      // VK_OEM_3 (`) unless ViceHook.ini has another
std::atomic<uint32_t> g_consoleAt{0};     // when it was pressed (GetTickCount)
int g_rescued = 0;                        // taps given to the menu this session (logged the first few times)
// #386: the pad thread's press numbers (taps::Debounce's gen), and the ones ViceHook showed the menu (script thread):
// a pad tap whose press ViceHook showed is never added, however late the menu's clock read it.
std::atomic<uint32_t> g_padGen[256];
std::atomic<bool> g_padDown[256];       // the pad thread has the button down (Debounce::down)
std::atomic<uint32_t> g_padUpAt[256];   // when its last release began (fineNowMs)
taps::GenSet g_padSawGen[256];
uint32_t g_padShownAt[256] = {};        // GetTickCount of the last padShown, per button
// A clock in whole milliseconds for the debounce (GetTickCount moves in steps of 10 to 16 ms).
uint32_t fineNowMs() {
    static LARGE_INTEGER s_f{};
    if (!s_f.QuadPart) QueryPerformanceFrequency(&s_f);
    LARGE_INTEGER c{};
    QueryPerformanceCounter(&c);
    return s_f.QuadPart ? uint32_t(uint64_t(c.QuadPart) * 1000ull / uint64_t(s_f.QuadPart)) : uint32_t(GetTickCount());
}
// #386: ViceHook showed the menu a new press of pad button vk (its down edge, script thread): that press of the pad
// thread's is marked seen, so its tap is never added too (taps::shownPress says which press it is).
void padShown(int vk) {
    if (vk <= 0 || vk >= 256) return;
    const uint32_t gen = g_padGen[vk].load(std::memory_order_relaxed), now = uint32_t(GetTickCount());
    const bool down = g_padDown[vk].load(std::memory_order_relaxed), shown = g_padSawGen[vk].has(gen);
    if (!down && shown && now - g_padShownAt[vk] < 100) return;  // the handler and the poll both gave this press
    g_padShownAt[vk] = now;
    g_padSawGen[vk].mark(taps::shownPress(gen, down, fineNowMs() - g_padUpAt[vk].load(std::memory_order_relaxed), shown));
}
// settings.ini tap_rescue=0 (#386): no taps added at all, as before 0.14.2 (and no pad thread). Read once.
bool tapRescueOn() {
    static int s_on = -1;
    if (s_on < 0) {
        util::Ini ini;
        ini.load(util::dataDir() + L"settings.ini");
        s_on = ini.geti("tap_rescue", 1) != 0 ? 1 : 0;
        if (!s_on) util::log("input: tap_rescue=0: the menu gets only the presses ViceHook shows it (no quick taps added)");
    }
    return s_on == 1;
}
// A key message or raw key, on the window's thread: the taps of the menu's keys are queued.
void noteWindowKey(int vk, bool down, uint32_t t) {
    if (vk <= 0 || vk >= 256) return;
    if (down && vk == g_consoleKey.load(std::memory_order_relaxed)) {
        std::lock_guard<std::mutex> lk(g_tapMx);
        if (!g_msgEdges.isDown(vk)) g_consoleMaybe = !g_consoleMaybe.load(), g_consoleAt = t;
    }
    std::lock_guard<std::mutex> lk(g_tapMx);
    if (down) { g_msgEdges.down(vk, t); return; }
    taps::Tap tap;
    if (g_msgEdges.up(vk, t, &tap) && g_rescueKey[vk].load(std::memory_order_relaxed) && g_tapQueue.size() < 256)
        g_tapQueue.push_back(tap);
}
void forgetWindowKeys() {  // the window lost the keyboard: its releases won't come
    std::lock_guard<std::mutex> lk(g_tapMx);
    g_msgEdges.clear();
}

#if defined(_WIN32) && defined(_MSC_VER)
// Xbox pads (and Steam Input / DS4Windows, anything XInput shows), every 4 ms: the taps of the menu's buttons. Its own
// reference to Kerosene, as the other threads (FreeLibraryAndExitThread); ends on unload. Not ViceHook's getPadState,
// which is for the script thread only; the layer's SDL pads and the PlayStation pads Kerosene reads over HID still
// come once a frame.
std::atomic<bool> g_padTapStop{false}, g_padTapRunning{false};
DWORD WINAPI padTapMain(void* self) {
    using GetState = DWORD(WINAPI*)(DWORD, XINPUT_STATE*);
    HMODULE x = GetModuleHandleW(L"xinput1_4.dll");
    if (!x) x = LoadLibraryW(L"xinput1_4.dll");
    // XInputGetStateEx (ordinal 100, the same state and the Guide button; Windows 8 and newer, and Wine): ViceHook's hook
    // on XInputGetState takes the d-pad, A and B out for every caller but ViceHook while the menu is open, and those are
    // the menu's buttons. Without it XInputGetState, which shows none of them while the menu is open: no pad taps then.
    GetState get = x ? reinterpret_cast<GetState>(reinterpret_cast<void*>(GetProcAddress(x, MAKEINTRESOURCEA(100)))) : nullptr;
    if (!get && x) get = reinterpret_cast<GetState>(reinterpret_cast<void*>(GetProcAddress(x, "XInputGetState")));
    static const struct { WORD bit; int vk; } kMap[] = {
        {0x0001, VK_GAMEPAD_DPAD_UP}, {0x0002, VK_GAMEPAD_DPAD_DOWN}, {0x0004, VK_GAMEPAD_DPAD_LEFT},
        {0x0008, VK_GAMEPAD_DPAD_RIGHT}, {0x0200, VK_GAMEPAD_RIGHT_SHOULDER}, {0x1000, VK_GAMEPAD_A}, {0x2000, VK_GAMEPAD_B}};
    // #386: the buttons debounced (tap_rescue.h): the contacts' chatter and a rocking d-pad made taps of their own,
    // each one a second press in the menu. kUpMs on a clock of whole milliseconds (GetTickCount's steps are 10-16 ms).
    taps::Debounce deb;
    bool connected[4] = {};
    DWORD lookedAt = 0;
    while (get && !g_padTapStop.load()) {
        const DWORD now = GetTickCount();
        const bool look = now - lookedAt >= 1000;  // a slot with no pad is slow to ask: once a second
        if (look) lookedAt = now;
        WORD buttons = 0;
        bool any = false;
        for (DWORD i = 0; i < 4; ++i) {
            if (!connected[i] && !look) continue;
            XINPUT_STATE s{};
            connected[i] = get(i, &s) == ERROR_SUCCESS;
            if (connected[i]) buttons |= s.Gamepad.wButtons, any = true;
        }
        const uint32_t t = GetTickCount(), fine = fineNowMs();
        for (const auto& m : kMap) {
            taps::Tap tap;
            const bool done = deb.sample(m.vk, (buttons & m.bit) != 0, t, fine, &tap);
            g_padUpAt[m.vk].store(deb.lastUp(m.vk), std::memory_order_relaxed);
            g_padDown[m.vk].store(deb.down(m.vk), std::memory_order_relaxed);
            g_padGen[m.vk].store(deb.gen(m.vk), std::memory_order_relaxed);
            if (done && g_rescueKey[m.vk].load(std::memory_order_relaxed)) {
                std::lock_guard<std::mutex> lk(g_tapMx);
                if (g_tapQueue.size() < 256) g_tapQueue.push_back(tap);
            }
        }
        Sleep(any ? 4 : 250);
    }
    g_padTapRunning = false;
    FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);
    return 0;
}
void padTapUnload() { g_padTapStop = true; }
void padTapStart() {
    static bool s_tried = false;
    if (s_tried || g_padTapRunning.load()) return;
    s_tried = true;
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&padTapMain), &self)) return;
    util::onPluginUnload(&padTapUnload);
    g_padTapRunning = true;
    if (HANDLE h = CreateThread(nullptr, 64 * 1024, padTapMain, self, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr)) {
        CloseHandle(h);
    } else {
        g_padTapRunning = false;
        FreeLibrary(self);
    }
}
void padTapStop() { g_padTapStop = true; }
#else
void padTapStart() {}
void padTapStop() {}
#endif

enum Btn { B_UP, B_DOWN, B_LEFT, B_RIGHT, B_SELECT, B_BACK, B_TOGGLE, B_COUNT };
struct BtnState { bool down = false, pressed = false, fired = false; double downAt = 0, nextAt = 0; };
BtnState g_btn[B_COUNT];
bool g_btnSwallow[B_COUNT];  // held when a text box closed: no press or repeat until it's let go (0.13.0)
constexpr double kRepeatDelay = 0.32, kRepeatRate = 0.075, kRepeatFast = 0.030, kFastAfter = 1.2;

bool isPadKey(int vk) { return vk >= VK_GAMEPAD_A && vk <= VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT; }

// 0.13.1 (#252, #260): a key that Windows reads as held when nobody holds it doesn't run the menu away. Windows can
// lose a key's release (Shift with a numpad key and NumLock on, #260; numpad 6 on rxsvid's PC, #252), and then it reads
// that key as held, for every program, until it's pressed and let go again: the menu moved or switched a row every
// frame, by itself. Two rules, for the keys the menu moves with:
//   - a key already held when the menu opens isn't the menu's until it's let go (a menu opened with a key stuck down
//     works as usual: #252);
//   - a key that has repeated for kRepeatMost isn't the menu's until it's let go either, and the same goes for a text
//     box's repeat (#260). Nobody holds a menu key that long on purpose: the long lists have page steps and Search.
// A keyboard key that's still read as held a few seconds on is named in a notification, once: pressing it and letting
// go frees it.
constexpr double kRepeatMost = 8.0, kStaleSay = 3.0;
bool g_keyStale[256];      // read as held, but not the menu's until it's let go
double g_staleAt[256];     // since when
bool g_staleSaid[256];     // named in a notification (once a session per key)
bool g_menuWasOpen = false;
void markStale(int vk, double now, bool sayNow) {
    if (vk <= 0 || vk >= 256 || g_keyStale[vk]) return;
    g_keyStale[vk] = true;
    g_staleAt[vk] = sayNow ? now - kStaleSay : now;
}
// The menu keys held when it opens, the pad's too (the Left of RB + Left): not the menu's until they're let go.
const int kMenuNavKeys[] = {VK_UP,      VK_NUMPAD8, VK_DOWN,    VK_NUMPAD2, VK_LEFT,    VK_NUMPAD4, VK_RIGHT,
                            VK_NUMPAD6, VK_RETURN,  VK_NUMPAD5, VK_BACK,    VK_NUMPAD0, VK_OEM_MINUS,
                            VK_GAMEPAD_DPAD_UP, VK_GAMEPAD_DPAD_DOWN, VK_GAMEPAD_DPAD_LEFT, VK_GAMEPAD_DPAD_RIGHT,
                            VK_GAMEPAD_A, VK_GAMEPAD_B};
// The keyboard keys of each menu button (B_UP to B_BACK), for the repeat limit.
const int kBtnKeys[][3] = {{VK_UP, VK_NUMPAD8, 0}, {VK_DOWN, VK_NUMPAD2, 0}, {VK_LEFT, VK_NUMPAD4, 0},
                           {VK_RIGHT, VK_NUMPAD6, 0}, {VK_RETURN, VK_NUMPAD5, 0}, {VK_BACK, VK_NUMPAD0, VK_OEM_MINUS}};
static_assert(std::size(kBtnKeys) == B_TOGGLE, "one row of keys per menu button up to B_TOGGLE");
// A key's name as printed on it, for the notification (the hotkeys' names leave out the menu's own keys). Not
// translated: it's what the key says.
std::string stuckKeyName(int vk) {
    switch (vk) {
    case VK_UP: return "Up";
    case VK_DOWN: return "Down";
    case VK_LEFT: return "Left";
    case VK_RIGHT: return "Right";
    case VK_RETURN: return "Enter";
    case VK_BACK: return "Backspace";
    case VK_OEM_MINUS: return "-";
    default: break;
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return "Num " + std::to_string(vk - VK_NUMPAD0);
    return util::fmt("0x%02X", vk);  // a text box's repeat: Kerosene's hotkey names come first (below)
}
}  // namespace

// ---- hotkeys ----------------------------------------------------------------------------------
namespace {
struct KeyName { int vk; const char* name; };
// Keys that can be hotkeys: none the menu navigates with (arrows, Enter, Backspace, - (0.11.0), numpad 0-8), none ViceHook
// uses (` console, Insert reload: reservedKey says so, and Insert is free once the reload has another key), no letters
// or digits the game is played with.
const KeyName kKeyNames[] = {
    {VK_INSERT, "Insert"},  // 0.11.0: free once ViceHook's plugin reload has another key (Settings > Hotkeys)
    {VK_F1, "F1"}, {VK_F2, "F2"}, {VK_F3, "F3"}, {VK_F4, "F4"}, {VK_F5, "F5"}, {VK_F6, "F6"}, {VK_F7, "F7"},
    {VK_F8, "F8"}, {VK_F9, "F9"}, {VK_F10, "F10"}, {VK_F11, "F11"}, {VK_F12, "F12"}, {VK_HOME, "Home"},
    {VK_END, "End"}, {VK_PRIOR, "Page Up"}, {VK_NEXT, "Page Down"}, {VK_DELETE, "Delete"}, {VK_MULTIPLY, "Num *"},
    {VK_DIVIDE, "Num /"}, {VK_SUBTRACT, "Num -"}, {VK_ADD, "Num +"}, {VK_SCROLL, "Scroll Lock"}, {VK_PAUSE, "Pause"},
    // 0.11.0 (akarakalp's #92): letters but W, A, S and D (walking, driving, the menu with the keyboard), digits, Num 9,
    // Num . and punctuation. They also reach the game: picking one the game uses is up to you.
    {VK_NUMPAD9, "Num 9"}, {VK_DECIMAL, "Num ."},
    {'B', "B"}, {'C', "C"}, {'E', "E"}, {'F', "F"}, {'G', "G"}, {'H', "H"}, {'I', "I"}, {'J', "J"}, {'K', "K"},
    {'L', "L"}, {'M', "M"}, {'N', "N"}, {'O', "O"}, {'P', "P"}, {'Q', "Q"}, {'R', "R"}, {'T', "T"}, {'U', "U"},
    {'V', "V"}, {'X', "X"}, {'Y', "Y"}, {'Z', "Z"},
    {'0', "0"}, {'1', "1"}, {'2', "2"}, {'3', "3"}, {'4', "4"}, {'5', "5"}, {'6', "6"}, {'7', "7"}, {'8', "8"}, {'9', "9"},
    {VK_OEM_1, ";"}, {VK_OEM_7, "'"}, {VK_OEM_COMMA, ","}, {VK_OEM_PERIOD, "."}, {VK_OEM_2, "/"}, {VK_OEM_4, "["},
    {VK_OEM_6, "]"}, {VK_OEM_PLUS, "="},  // not -: the menu's other Back key (0.11.0)
};
const char* const kHotkeyLabels[] = {"Open / Close Menu", "Clean Recording Mode", "Ghost Observer", "Noclip", "First Person",
                                     "Teleport to Waypoint", "Undo Last Teleport", "Auto Drive to Waypoint", "Vehicle Jump",
                                     "Restore Original Character", "Spooner Mode", "Reload Plugins", "Search All",
                                     "Favorites", "Add / Remove Favorite", "Noclip Faster", "Noclip Slower", "Take Screenshot", "Get Away Clean"};
const char* const kHotkeyIni[] = {"menu_key", "clean_key", "ghost_key", "noclip_key", "first_person_key", "waypoint_key",
                                  "undo_teleport_key", "auto_drive_key", "vehicle_jump_key", "restore_character_key",
                                  "spooner_key", "reload_plugins_key", "search_key", "favorites_key", "favorite_row_key",
                                  "noclip_faster_key", "noclip_slower_key", "screenshot_key", "get_away_key"};  // reload_plugins_key isn't written: ViceHook keeps its key (ViceHook.ini)
const int kAutoVictory[] = {VK_F7, VK_F8, VK_F9, VK_F11, VK_F5, 0, 0, 0, 0, 0, VK_F6, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// darner (v2026.12.24.04, read 2026-12-24) has F1 and F10 (menu), F2 to F4, F7 (first person), F9 (performance) and F12
// (screenshot). F5, F6 and F8 are its on-foot, mouse and camera keys only with its own controls or its Classic mode, not
// with the default TrueKeys. Until 0.15.0 these were F10, F9 and F12 for Clean Recording, Ghost Observer and Spooner.
const int kAutoDarner[] = {VK_F6, VK_F8, VK_HOME, VK_F11, VK_F5, 0, 0, 0, 0, 0, VK_END, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// larp and its forks (0.10.2, PR #49 by Marek-Codex; issues #43 and #39). larp uses F6 (lets the mouse go, in its
// mouse-and-keyboard mode), F7 (its first-person view, since 4.3), F9 (its performance panel) and F10 (its settings
// menu); GIMZZY's build F2 (lets the mouse go). Read in larp-amd's source, 2026-12-06 (crates/larp-hle/src/modules/
// gameinput.rs, gameinput/mnk.rs; issue #5). larpcity/larp added F5 (force on-foot: W and S stop being the throttle and
// brake, commit eca5641) and F8 (vehicle camera auto-center, 4494143) in gameinput/mouse.rs on 2026-12-06, and its
// forks (LarpCity, MiniXS, Vodka, bandaid) have them too: Kerosene's menu on F5 flipped force on-foot with every
// opening, so W and S stopped driving after an odd number (#43, #39). So under larp the menu is F4, clean recording F3,
// Ghost Observer F1, and F5 and F8 are larp's. Applies to larp, GIMZZY's build, larp-amd, LarpCity and bandaid.
const int kAutoLarp[] = {VK_F4, VK_F3, VK_F1, VK_F11, VK_F12, 0, 0, 0, 0, 0, VK_HOME, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// Nerr (larp one folder down, runtime\bin\larp.exe beside "Nerr Launcher.exe") keeps F1 to F4 (settings, FPS advisor,
// performance and pipeline panels), F7 (Menyoo) and F9 (the mouse) itself, so larp's F4 / F3 / F1 can't be its keys:
// the menu stays on F5 there (tested on Nerr 4.0 r5 in 0.10.1; its larp has no force on-foot key: no such text in its
// larp.exe, 2026-12-10), clean recording F8, Ghost Observer Home.
const int kAutoNerr[] = {VK_F5, VK_F8, VK_HOME, VK_F11, VK_F12, 0, 0, 0, 0, 0, VK_END, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// Nerr 7 (read 2026-12-24) keeps F1 to F10 (F4 its Native Controls, F5 on-foot, F7 first person, F8 vehicle camera or
// Menyoo) and Home. It also writes Kerosene's keys itself at every Play, over "auto" and any key it uses: these are the same.
const int kAutoNerr7[] = {VK_F11, VK_NEXT, VK_PRIOR, VK_END, VK_F12, 0, 0, 0, 0, 0, VK_DELETE, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// MiniXS (Androtim/MiniXS, read 2026-12-10: crates/larp-hle/src/modules/gameinput.rs, gameinput/mouse.rs) uses F1 and
// F10 (its menu), F3 (its performance panel), F5 (force on-foot), F6 (mouse capture), F7 (first person), F8 (vehicle
// camera auto-center) and F12 (screenshots); F9 it leaves to PresentMon.
const int kAutoMiniXS[] = {VK_F4, VK_F2, VK_HOME, VK_F11, VK_END, 0, 0, 0, 0, 0, VK_F9, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// larp-more-better (git.gtahub.st/larp-more-better, 0.13.1): larp's bin\larp.exe (and bin\larp-znver5.exe) with larp's
// keys (F5 force on-foot, F7 first person, F8 vehicle camera auto-center, F9 its performance HUD, F10 its settings
// panel) plus Shift+F9, Shift+F10 and Ctrl+F12 (a bug bundle). Read in v0.6.3's larp.exe and README, 2026-12-17;
// the same in v0.8.1's, 2026-12-24. 0.9.1's F9, F10 and Ctrl+F12 are the same (read 2026-12-28).
// larp's keys but First Person on End, so Ctrl+F12 never toggles it (and hotkeyPressed ignores Ctrl+F12 there).
const int kAutoLmb[] = {VK_F4, VK_F3, VK_F1, VK_F11, VK_END, 0, 0, 0, 0, 0, VK_HOME, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// Vodka (skuza's fork of larp) uses F5 (force on-foot), F6 (cursor lock), F7 (first person), F8 (vehicle camera
// auto-center), F9 (performance HUD) and F10 (settings menu), plus [ and ] for aim sensitivity and Alt+Enter. Read in
// Vodka's source, 2026-12-09 (crates/larp-hle/src/modules/gameinput.rs, gameinput/mnk.rs, settings/menu.rs).
// Its default bindings.ini has no F1-F4, F11 or F12.
const int kAutoVodka[] = {VK_F4, VK_F3, VK_F2, VK_F11, VK_F12, 0, 0, 0, 0, 0, VK_F1, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// SHADDER (shadder6/SHADDER, 0.13.1): a fork of larp (its engine, engine\shadder-v10-engine.exe, is larp's apps\larp with
// larp's mods.rs, LARP_* switches and Vodka's live hotkeys). Read in v10.0's engine and HOW-TO-PLAY.txt, 2026-12-17:
// F5 on-foot mode, F6 cursor lock, F7 first person, F8 vehicle camera auto-center, F9 performance HUD, F10 its settings
// menu, F11 borderless full screen, [ and ] aim sensitivity. Vodka's keys but F11, so Noclip goes to Home. worldsmith,
// which SHADDER ships switched on in engine\mods, has F5, F6 and F8 (none of these). v12.0 (read 2026-12-24): Insert cycles
// the vehicle camera auto-center now, Page Up / Page Down are its Self Radio's, and Home opens its ReShade panel, so
// Noclip is End (0.15.0).
// VIctory Bogdy (3.1.1, read 2026-12-24; not played): built on Vodka, with F5 to F10 its own and F2 its Bogdy Menu.
const int kAutoBogdy[] = {VK_F4, VK_F3, VK_END, VK_F11, VK_F12, 0, 0, 0, 0, 0, VK_HOME, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// Its V3.2 Deluxe (0.15.5; read in its source, 2026-12-29) is built on darner: F1 its advanced menu, F2 Bogdy Menu, End a screenshot.
const int kAutoBogdyDeluxe[] = {VK_F4, VK_F3, VK_PAUSE, VK_F11, VK_F12, 0, 0, 0, 0, 0, VK_HOME, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
const int kAutoShadder[] = {VK_F4, VK_F3, VK_F2, VK_END, VK_F12, 0, 0, 0, 0, 0, VK_F1, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// Tequila (0.15.5; read in 0.8.1's source, its normal and its native version, 2026-12-28): Vodka's F5 to F10, [ and ], plus F1 its
// menu (native), F3 DLSS 5 on and off (native: a panel), F11 dismisses its alerts and F12 takes a screenshot (native).
const int kAutoTequila[] = {VK_F4, VK_SCROLL, VK_F2, VK_HOME, VK_END, 0, 0, 0, 0, 0, VK_PAUSE, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// Coroq (coroq.app, a fork of Kelvaroq, 0.15.5): native\coroq-engine.exe. Read in 1.5.0 and its docs, 2026-12-24: F9 its
// performance panel, F10 its menu, F11 the window, F12 screenshots, Insert its advanced panel (so ViceHook's reload moves).
const int kAutoCoroq[] = {VK_F7, VK_F8, VK_F3, VK_END, VK_F5, 0, 0, 0, 0, 0, VK_F6, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// DarlingLucia (0.15.0): bin\victory.exe beside bin\DarlingLucia.exe. Read in 2.5.1 and its source, 2026-12-24: F1 and F10
// its settings, F3 its overlay, F4 and Insert its own mod menu, F5 on-foot keys, F6 the mouse, F7 first person, F8
// auto-center, F12 screenshots, [ and ] mouse sensitivity.
const int kAutoLucia[] = {VK_F9, VK_NEXT, VK_HOME, VK_F11, VK_END, 0, 0, 0, 0, 0, VK_PRIOR, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// Suspect (DKSus17/Suspect, 0.15.5; read in 3.2.0's source, 2026-12-29). Its Native engine is built on darner and has darner's
// keys: F5, F6 and F8 are free with its default controls, F1 to F4, F7, F9, F10 and F12 are not, and F11 it counts as its own.
// Its Classic engine has larp's F5 to F10, F3 to compare settings, F11 screenshots (kept from the game), End to switch the
// keyboard and mouse off, Ctrl+F12 (its bug bundle), [ and ]. molotovah found F11 and End (#625).
// No automatic key of a launcher added in 0.15.5 is one Spooner Mode uses itself (Page Up, Page Down), but SHADDER Native's Delete (#625).
const int kAutoSuspectNative[] = {VK_F6, VK_F8, VK_HOME, VK_END, VK_F5, 0, 0, 0, 0, 0, VK_PAUSE, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
const int kAutoSuspect[] = {VK_F4, VK_F2, VK_F1, VK_HOME, VK_F12, 0, 0, 0, 0, 0, VK_PAUSE, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// Leila (tshadofr/Leila, 0.15.5; read in 2.4.1's source, 2026-12-29): F1 its settings, F4 its own mod menu, F5 on-foot, F6 the
// mouse, F7 first person, F8 auto-center, F9 its FPS counter, [ and ] mouse sensitivity.
const int kAutoLeila[] = {VK_F3, VK_SCROLL, VK_F2, VK_F11, VK_F12, 0, 0, 0, 0, 0, VK_HOME, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// Mandy (MandyFR/mandy, 0.15.5; read in its source, 2026-12-29): F1 its settings, F3 its stats, F4 its trainer (off unless switched
// on), F5 and F6 mouse and keyboard, F7 first person, F8 auto-center, in both its engines.
const int kAutoMandy[] = {VK_F2, VK_SCROLL, VK_END, VK_F11, VK_F12, 0, 0, 0, 0, 0, VK_HOME, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// SHADDER Native (0.15.5; the release of 2026-12-29, played): its game is Tequila's native engine, in engine\native\tequila.exe,
// with Tequila's keys (F1 its trainer, F3 a panel, F5 to F12), and Page Up and Page Down are SHADDER's Self Radio.
// Pause is ViceHook's reload in that folder (shadderInsertTick), so Clean Recording has Delete: not while Spooner Mode is on
// (spooner::ownsKey).
const int kAutoShadderNative[] = {VK_F4, VK_DELETE, VK_F2, VK_HOME, VK_END, 0, 0, 0, 0, 0, VK_SCROLL, 0, 0, 0, VK_OEM_PLUS, VK_OEM_PERIOD, VK_OEM_COMMA, 0, 0};
// Teleport to Waypoint, Undo Last Teleport, Auto Drive (0.11.0, akarakalp's #92 and #94), Vehicle Jump (0.11.0,
// Gamen0ut's #72: its F3 under larp is larp's clean recording key now, and larp has no F key left) and Restore Original
// Character (0.11.0, issue #41) and Take Screenshot (0.15.0, #305) have no automatic key (0 above) on any layer (Spooner Mode, 0.12.0, Kyuhl's #106, has one:
// entering a camera mode is harmless, and its key is one no emulator uses and no other automatic hotkey has): a stray press would move you, take the
// wheel or end your model, so they're off until you pick a key for them (Settings > Hotkeys; Auto Drive's, Vehicle
// Jump's and Restore Original Character's also on their own pages).
static_assert(std::size(kHotkeyLabels) == size_t(Hotkey::Count) && std::size(kHotkeyIni) == size_t(Hotkey::Count) &&
                  std::size(kAutoVictory) == size_t(Hotkey::Count) && std::size(kAutoDarner) == size_t(Hotkey::Count) &&
                  std::size(kAutoLarp) == size_t(Hotkey::Count) && std::size(kAutoNerr) == size_t(Hotkey::Count) &&
                  std::size(kAutoMiniXS) == size_t(Hotkey::Count) && std::size(kAutoVodka) == size_t(Hotkey::Count) &&
                  std::size(kAutoShadder) == size_t(Hotkey::Count) && std::size(kAutoLmb) == size_t(Hotkey::Count) &&
                  std::size(kAutoNerr7) == size_t(Hotkey::Count) && std::size(kAutoBogdy) == size_t(Hotkey::Count) && std::size(kAutoCoroq) == size_t(Hotkey::Count) && std::size(kAutoLucia) == size_t(Hotkey::Count) &&
                  std::size(kAutoSuspect) == size_t(Hotkey::Count) && std::size(kAutoSuspectNative) == size_t(Hotkey::Count) &&
                  std::size(kAutoLeila) == size_t(Hotkey::Count) && std::size(kAutoMandy) == size_t(Hotkey::Count) &&
                  std::size(kAutoBogdyDeluxe) == size_t(Hotkey::Count) && std::size(kAutoShadderNative) == size_t(Hotkey::Count) &&
                  std::size(kAutoTequila) == size_t(Hotkey::Count),
              "every hotkey table has one entry per ui::Hotkey");
static_assert(size_t(Hotkey::Count) <= sizeof(Settings::keys) / sizeof(int), "Settings::keys holds every hotkey");
// Where an automatic hotkey goes when its key is taken (by a key you picked for another hotkey): the first free one.
const int kSpare[] = {VK_F5, VK_F4, VK_F12, VK_F11, VK_F8, VK_F3, VK_F6, VK_F9, VK_F7, VK_F10, VK_F1, VK_F2,
                      VK_HOME, VK_END, VK_PRIOR, VK_NEXT, VK_DELETE, VK_PAUSE, VK_SCROLL};

std::function<void(int)> g_captureDone;
bool g_capturing = false;
bool g_captureAny = false;  // captureAnyKey: bindKeyName's keys count too, with their modifiers
int g_captured = -1;        // set by the keyboard handler, handed to g_captureDone on the UI fiber
double g_captureSince = 0;
int g_swallowUp = 0;        // the captured key: its release is not a press for the menu
// The pad (0.11.0): every button of every pad Kerosene reads, this frame and last (padBits()), and the buttons held when
// a capture began or ended, which are ignored until they're let go (the A that pressed the row, the combo just picked).
WORD g_padNow = 0, g_padPrev = 0, g_padSwallow = 0;
WORD g_capFirst = 0;        // capturing: the first pad button held (a combo is it and the next one pressed)
bool g_capLone = false;     // capturing: a single button was pressed and let go (the row says to hold it)
constexpr WORD kMenuPadAuto = 0x0200 | 0x0004;  // RB + d-pad left
constexpr WORD kPadNav = 0x0001 | 0x0002 | 0x0004 | 0x0008 | 0x1000 | 0x2000;  // what the open menu moves with
}  // namespace

// The program the game runs in: its file name (no folder), and the folder it is in (ending in a slash).
static void programPath(std::wstring& folder, std::wstring& name) {
    std::wstring path(32768, L'\0');  // long paths too: a cut-off path would name the wrong program
    const DWORD length = GetModuleFileNameW(nullptr, path.data(), DWORD(path.size()));
    if (length == 0 || length >= path.size()) return;
    path.resize(length);
    const size_t slash = path.find_last_of(L"\\/");
    folder = slash == std::wstring::npos ? std::wstring() : path.substr(0, slash + 1);
    name = path.substr(slash == std::wstring::npos ? 0 : slash + 1);
}
// MiniXS: a fork of larp (MiniXS.exe, beside the game's own files; its mods in %LOCALAPPDATA%\larp\mods). Its
// settings are larp's (LARP_* variables, F7 its first-person view, F10 its menu) plus F1 for the same menu and F3 for
// its performance panel (read in its settings.ini, 2026-12-10).
bool underMiniXS() {
    static const bool detected = [] {
        std::wstring folder, name;
        programPath(folder, name);
        return _wcsnicmp(name.c_str(), L"minixs", 6) == 0;
    }();
    return detected;
}
// bandaid (dasidk/bandaid): a fork of larp built from source, bandaid.exe in its target\release folder. Its keys are
// larp's (LARP_* switches, F10 its settings menu and the mouse release, F9 its performance panel, F7 its optional
// first-person view; read in its README, 2026-12-10).
static bool underBandaid() {
    static const bool detected = [] {
        std::wstring folder, name;
        programPath(folder, name);
        return _wcsnicmp(name.c_str(), L"bandaid", 7) == 0;
    }();
    return detected;
}
// Nerr: larp.exe in Nerr-Windows-x64\runtime\bin, with "Nerr Launcher.exe" two folders up.
static bool underNerr() {
    static const bool detected = [] {
        std::wstring folder, name;
        programPath(folder, name);
        if (folder.empty() || _wcsnicmp(name.c_str(), L"larp", 4) != 0) return false;
        for (const wchar_t* exe : {L"..\\..\\Nerr Launcher.exe", L"..\\..\\Nerr.exe"}) {
            const DWORD a = GetFileAttributesW((folder + exe).c_str());
            if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY)) return true;
        }
        return false;
    }();
    return detected;
}
// Nerr 7 (0.15.0): hustler_game.dll beside its larp.exe. A folder upgraded from an older Nerr may keep Nerr Launcher.exe.
static bool underNerr7() {
    static const bool detected = [] {
        std::wstring folder, name;
        programPath(folder, name);
        const DWORD a = GetFileAttributesW((folder + L"hustler_game.dll").c_str());
        return underNerr() && a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
    }();
    return detected;
}
// larp-more-better (0.13.1): larp*.exe in bin, with BUILD.txt ("larp-more-better v0.6.3 for Windows x64") or README.md
// ("# larp-more-better") one folder up. 0.8.1 has BUILD.txt in bin, and calls itself "LarpMoreBetter 0.8.1 for Windows x64".
// 0.9 has none of those: its larp.exe is beside larp-launcher.exe and larp_runtime.dll, which no other larp has (0.15.5).
static bool underLarpMoreBetter() {
    static const bool detected = [] {
        std::wstring folder, name;
        programPath(folder, name);
        if (folder.empty() || _wcsnicmp(name.c_str(), L"larp", 4) != 0) return false;
        const auto beside = [&folder](const wchar_t* file) {
            const DWORD a = GetFileAttributesW((folder + file).c_str());
            return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
        };
        if (beside(L"larp_runtime.dll") && beside(L"larp-launcher.exe")) return true;
        for (const wchar_t* file : {L"BUILD.txt", L"..\\BUILD.txt", L"..\\README.md"}) {
            char head[24] = {};
            FILE* f = _wfopen((folder + file).c_str(), L"rb");
            if (!f) continue;
            const size_t n = fread(head, 1, sizeof head - 1, f);
            fclose(f);
            const char* h = head;
            if (n >= 2 && h[0] == '#' && h[1] == ' ') h += 2;
            if (_strnicmp(h, "larp-more-better", 16) == 0 || _strnicmp(h, "LarpMoreBetter", 14) == 0) return true;
        }
        return false;
    }();
    return detected;
}
// 0.15.5: Vodka Continued. Its native version (the default since its 1.1.4) runs the game in a larp.exe in its own cache folder
// (%APPDATA%\app.skuza.vodka\cache\native), so there it's known by the program beside the mods folder.
static bool underVodkaContinued() {
    static const bool detected = [] {
        std::wstring folder, name;
        programPath(folder, name);
        if (_wcsnicmp(name.c_str(), L"vodka-continued", 15) == 0) return true;
        if (_wcsnicmp(name.c_str(), L"larp", 4) != 0 && _wcsnicmp(name.c_str(), L"vodka-native", 12) != 0) return false;
        const DWORD a = GetFileAttributesW((util::moduleDir() + L"..\\vodka-continued.exe").c_str());
        return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
    }();
    return detected;
}
// 0.15.5: darner's engine makes the game a program of its own, in a folder named native beside the launcher's.
static bool inNativeFolder(const std::wstring& folder) {
    const size_t n = folder.size();
    return n >= 8 && _wcsnicmp(folder.c_str() + n - 8, L"\\native\\", 8) == 0;
}
// 0.15.5: SHADDER Native runs the game in engine\native\tequila.exe, with shadder-native.exe in the folder above.
static bool shadderNative(const std::wstring& folder, const std::wstring& name) {
    if (_wcsnicmp(name.c_str(), L"shadder-native", 14) == 0) return true;
    if (_wcsnicmp(name.c_str(), L"tequila", 7) != 0 || !inNativeFolder(folder)) return false;
    const DWORD a = GetFileAttributesW((folder + L"..\\shadder-native.exe").c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
// The layer, by the name of the program the game runs in: vodka*.exe (Vodka), darner*.exe, larp*.exe (listed as
// CNF), coroq*.exe (Coroq), victory.exe beside DarlingLucia.exe (DarlingLucia), minixs*.exe (MiniXS) and bandaid*.exe (bandaid; both forks of larp: larp's keys), else VIctory. Vodka is a fork of larp, and its releases
// before the rename shipped the runtime as larp.exe: a larp*.exe with vodka-launcher.exe beside it is Vodka (it has
// Vodka's keys, not larp's).
Layer layer() {
    static const Layer detected = [] {
        std::wstring folder, nameBuf;
        programPath(folder, nameBuf);
        if (nameBuf.empty()) return Layer::Victory;
        const wchar_t* name = nameBuf.c_str();
        if (_wcsnicmp(name, L"vodka", 5) == 0) return Layer::Vodka;  // vodka-continued.exe too
        if (shadderNative(folder, nameBuf)) return Layer::Shadder;    // before Tequila: its game runs in a tequila.exe
        // 0.15.0: Tequila and VIctory Bogdy are built on Vodka, with its keys.
        if (_wcsnicmp(name, L"tequila", 7) == 0 || _wcsnicmp(name, L"victory-amd", 11) == 0) return Layer::Vodka;
        if (_wcsnicmp(name, L"shadder", 7) == 0) return Layer::Shadder;  // shadder-v10-engine.exe (0.13.1)
        if (_wcsnicmp(name, L"darner", 6) == 0) return Layer::Darner;
        if (_wcsnicmp(name, L"coroq", 5) == 0) return Layer::Coroq;  // coroq-engine.exe, coroq-engine-znver5.exe (0.15.5)
        // 0.15.5: Suspect's engines (suspect-native.exe, suspect-classic.exe, before 3.0.0 victory-suspect*.exe) and Leila.
        if (_wcsnicmp(name, L"suspect", 7) == 0 || _wcsnicmp(name, L"victory-suspect", 15) == 0) return Layer::Suspect;
        if (_wcsnicmp(name, L"leila", 5) == 0) return Layer::Leila;
        // 0.15.5: forks of larp with its keys, and Mandy (keys of its own below). clancy-larp's native engine is darner's, keys too.
        if (_wcsnicmp(name, L"clancy", 6) == 0) return inNativeFolder(folder) ? Layer::Darner : Layer::Larp;
        for (const wchar_t* fork : {L"leonida", L"vcrr", L"kestrel-next", L"revive-runtime"})
            if (_wcsnicmp(name, fork, wcslen(fork)) == 0) return Layer::Larp;
        // 0.15.0: DarlingLucia runs the game in a victory.exe of its own, beside DarlingLucia.exe.
        if (_wcsnicmp(name, L"darlinglucia", 12) == 0) return Layer::DarlingLucia;
        if (_wcsnicmp(name, L"victory", 7) == 0) {
            const DWORD a = GetFileAttributesW((folder + L"DarlingLucia.exe").c_str());
            if (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY)) return Layer::DarlingLucia;
        }
        if (_wcsnicmp(name, L"minixs", 6) == 0) return Layer::Larp;
        if (_wcsnicmp(name, L"bandaid", 7) == 0) return Layer::Larp;
        if (_wcsnicmp(name, L"larp", 4) == 0) {
            if (underVodkaContinued()) return Layer::Vodka;
            const DWORD a = GetFileAttributesW((folder + L"vodka-launcher.exe").c_str());
            return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY) ? Layer::Vodka : Layer::Larp;
        }
        return Layer::Victory;
    }();
    return detected;
}
bool underDarner() { return layer() == Layer::Darner; }
static bool programIs(const wchar_t* start) {
    std::wstring folder, name;
    programPath(folder, name);
    return _wcsnicmp(name.c_str(), start, wcslen(start)) == 0;
}
static bool underBogdy() {
    static const bool detected = programIs(L"victory-amd");
    return detected;
}
static bool programInNativeFolder() {
    std::wstring folder, name;
    programPath(folder, name);
    return inNativeFolder(folder);
}
static bool underBogdyDeluxe() {
    static const bool detected = underBogdy() && programInNativeFolder();
    return detected;
}
static bool underMandy() {
    static const bool detected = programIs(L"leonida");
    return detected;
}
static bool underSuspectNative() {
    static const bool detected = programIs(L"suspect-native") || programIs(L"victory-suspect-native");
    return detected;
}
bool onDarnersEngine() {
    static const bool detected = underDarner() || underSuspectNative() || underBogdyDeluxe() || programIs(L"leonida-native");
    return detected;
}
bool underShadderNative() {
    static const bool detected = [] {
        std::wstring folder, name;
        programPath(folder, name);
        return shadderNative(folder, name);
    }();
    return detected;
}
static bool underTequila() {  // its native version runs in a tequila.exe too
    static const bool detected = programIs(L"tequila") && !underShadderNative();
    return detected;
}
// 0.13.1: vodka-rdna (VGLALALA's AMD fork of Vodka): the same vodka.exe, vodka-launcher.exe and keys, so it's Vodka
// to everything here but its name, which its README beside vodka.exe gives ("# vodka-rdna").
static bool underVodkaRdna() {
    static const bool detected = [] {
        if (layer() != Layer::Vodka) return false;
        std::wstring folder, name;
        programPath(folder, name);
        char head[16] = {};
        FILE* f = _wfopen((folder + L"README.md").c_str(), L"rb");
        if (!f) return false;
        const size_t n = fread(head, 1, sizeof head - 1, f);
        fclose(f);
        return n >= 12 && strncmp(head, "# vodka-rdna", 12) == 0;
    }();
    return detected;
}
const char* layerName() {
    switch (layer()) {
        case Layer::Darner: return programIs(L"clancy") ? "clancy-larp (native)" : "darner";
        case Layer::Larp: return underMiniXS() ? "MiniXS (larp)" : underBandaid() ? "bandaid (larp)" : underNerr() ? "Nerr (larp)"
                               : underLarpMoreBetter() ? "larp-more-better (larp)" : underMandy() ? "Mandy" : programIs(L"clancy") ? "clancy-larp"
                               : programIs(L"vcrr") ? "vcrr" : programIs(L"kestrel-next") ? "Kestrel Next" : programIs(L"revive-runtime") ? "ReVIve"
                               : "larp (CNF)";
        case Layer::Vodka: return underBogdy() ? "VIctory Bogdy" : underTequila() ? "Tequila (Vodka)"
                                : underVodkaContinued() ? "Vodka Continued" : underVodkaRdna() ? "vodka-rdna (Vodka)" : "Vodka";
        case Layer::Shadder: return underShadderNative() ? "SHADDER Native" : "SHADDER (larp)";
        case Layer::Coroq: return "Coroq";
        case Layer::DarlingLucia: return "DarlingLucia";
        case Layer::Suspect: return underSuspectNative() ? "Suspect Native" : "Suspect Classic";
        case Layer::Leila: return "Leila";
        default: return "VIctory";
    }
}
std::string keyName(int vk) {
    for (const KeyName& k : kKeyNames) if (k.vk == vk) return k.name;
    return "";
}
int keyFromName(const std::string& name) {
    const std::string n = util::lower(util::trim(name));
    if (n.size() > 2 && n[0] == '0' && n[1] == 'x') {
        const int vk = int(strtol(n.c_str(), nullptr, 16));
        return keyName(vk).empty() ? 0 : vk;
    }
    for (const KeyName& k : kKeyNames) if (util::lower(k.name) == n) return k.vk;
    return 0;
}
bool reservedKey(int vk, std::string* who) {
    if (underTequila()) {  // 0.15.5: Vodka's keys and four more
        static const struct { int vk; const char* who; } kTequila[] = {
            {VK_F1, "Tequila's menu"}, {VK_F3, "Tequila's DLSS 5 switch"}, {VK_F5, "Tequila's on-foot mode"},
            {VK_F6, "Tequila's cursor lock"}, {VK_F7, "Tequila's first-person view"},
            {VK_F8, "Tequila's vehicle camera auto-center"}, {VK_F9, "Tequila's performance panel"},
            {VK_F10, "Tequila's settings menu"}, {VK_F11, "Tequila's alerts"}, {VK_F12, "Tequila's screenshot"},
            {VK_OEM_4, "Tequila's aim sensitivity"}, {VK_OEM_6, "Tequila's aim sensitivity"}};
        for (const auto& t : kTequila)
            if (t.vk == vk) {
                if (who) *who = t.who;
                return true;
            }
    }
    if (layer() == Layer::Vodka && vk >= VK_F5 && vk <= VK_F10) {
        static const char* const actions[] = {
            "Vodka's Force On-Foot toggle", "Vodka's cursor lock", "Vodka's first-person view",
            "Vodka's vehicle camera auto-center", "Vodka's performance HUD", "Vodka's settings menu",
        };
        if (who) *who = actions[vk - VK_F5];
        return true;
    }
    if (layer() == Layer::Vodka && (vk == VK_OEM_4 || vk == VK_OEM_6)) {  // 0.11.0: [ and ] can be hotkeys, not under Vodka
        if (who) *who = "Vodka's aim sensitivity";
        return true;
    }
    if (underBogdyDeluxe() && (vk == VK_F1 || vk == VK_F2 || vk == VK_END)) {  // 0.15.5
        if (who) *who = vk == VK_F1 ? "Bogdy's advanced menu" : vk == VK_F2 ? "Bogdy Menu" : "Bogdy's screenshot";
        return true;
    }
    if (underShadderNative()) {  // 0.15.5: the four it has besides SHADDER's own below
        const char* mine = vk == VK_F1 ? "SHADDER's own trainer" : vk == VK_F3 ? "SHADDER's stats panel" : vk == VK_F12 ? "SHADDER's screenshot"
                           : vk == VK_PRIOR || vk == VK_NEXT ? "SHADDER's Self Radio" : nullptr;
        if (mine) {
            if (who) *who = mine;
            return true;
        }
    }
    if (layer() == Layer::Shadder && ((vk >= VK_F5 && vk <= VK_F11) || vk == VK_OEM_4 || vk == VK_OEM_6 || vk == VK_INSERT)) {  // 0.13.1
        static const char* const actions[] = {
            "SHADDER's on-foot mode", "SHADDER's cursor lock", "SHADDER's first-person view",
            "SHADDER's vehicle camera auto-center", "SHADDER's performance HUD", "SHADDER's settings menu",
            "SHADDER's borderless full screen",
        };
        if (who) *who = vk >= VK_F5 && vk <= VK_F11 ? actions[vk - VK_F5] : vk == VK_INSERT ? actions[3] : "SHADDER's aim sensitivity";
        return true;
    }
    struct Taken { int vk; const char* who; };
    if (underDarner()) {
        static const Taken kDarner[] = {
            {VK_F1, "darner's settings menu"}, {VK_F2, "darner's what-limits-fps line"}, {VK_F3, "darner's stats panel"},
            {VK_F4, "darner's FPS line"}, {VK_F7, "darner's first-person view"}, {VK_F9, "darner's performance panel"},
            {VK_F10, "darner's settings menu"}, {VK_F12, "darner's screenshot"}, {0, nullptr}};
        for (const Taken* t = kDarner; t->vk; ++t)
            if (t->vk == vk) {
                if (who) *who = programIs(L"clancy") ? "clancy-larp" : t->who;
                return true;
            }
    }
    if (layer() == Layer::Coroq || layer() == Layer::DarlingLucia) {  // 0.15.0
        static const Taken kCoroq[] = {
            {VK_F9, "Coroq's performance panel"}, {VK_F10, "Coroq's menu"}, {VK_F11, "Coroq's full screen"},
            {VK_F12, "Coroq's screenshot"}, {VK_INSERT, "Coroq's advanced panel"}, {0, nullptr}};
        static const Taken kLucia[] = {
            {VK_F1, "DarlingLucia's settings menu"}, {VK_F3, "DarlingLucia's performance overlay"},
            {VK_F4, "DarlingLucia's mod menu"}, {VK_F5, "DarlingLucia's on-foot keys"},
            {VK_F6, "DarlingLucia's mouse release"}, {VK_F7, "DarlingLucia's first-person view"},
            {VK_F8, "DarlingLucia's camera auto-center"}, {VK_F10, "DarlingLucia's settings menu"},
            {VK_F12, "DarlingLucia's screenshot"}, {VK_INSERT, "DarlingLucia's mod menu"},
            {VK_OEM_4, "DarlingLucia's mouse sensitivity"}, {VK_OEM_6, "DarlingLucia's mouse sensitivity"}, {0, nullptr}};
        for (const Taken* t = layer() == Layer::Coroq ? kCoroq : kLucia; t->vk; ++t)
            if (t->vk == vk) {
                if (who) *who = t->who;
                return true;
            }
    }
    if (layer() == Layer::Suspect || layer() == Layer::Leila) {  // 0.15.5
        static const Taken kNative[] = {
            {VK_F1, "Suspect's menu"}, {VK_F2, "Suspect's what-limits-FPS box"}, {VK_F3, "Suspect's stats panel"},
            {VK_F4, "Suspect's FPS line"}, {VK_F7, "Suspect's first-person view"}, {VK_F9, "Suspect's performance panel"},
            {VK_F10, "Suspect's menu"}, {VK_F11, "Suspect"}, {VK_F12, "Suspect's screenshot"}, {0, nullptr}};
        static const Taken kClassic[] = {
            {VK_F3, "Suspect's settings comparison"}, {VK_F5, "Suspect's on-foot keys"}, {VK_F6, "Suspect's mouse release"},
            {VK_F7, "Suspect's first-person view"}, {VK_F8, "Suspect's camera auto-center"},
            {VK_F9, "Suspect's performance monitor"}, {VK_F10, "Suspect's settings menu"},
            {VK_F11, "Suspect's screenshot"}, {VK_END, "Suspect's keyboard and mouse switch"},
            {VK_OEM_4, "Suspect's mouse sensitivity"}, {VK_OEM_6, "Suspect's mouse sensitivity"}, {0, nullptr}};
        static const Taken kLeila[] = {
            {VK_F1, "Leila's settings menu"}, {VK_F4, "Leila's mod menu"}, {VK_F5, "Leila's on-foot keys"},
            {VK_F6, "Leila's mouse release"}, {VK_F7, "Leila's first-person view"}, {VK_F8, "Leila's camera auto-center"},
            {VK_F9, "Leila's FPS counter"}, {VK_OEM_4, "Leila's mouse sensitivity"},
            {VK_OEM_6, "Leila's mouse sensitivity"}, {0, nullptr}};
        for (const Taken* t = layer() == Layer::Leila ? kLeila : underSuspectNative() ? kNative : kClassic; t->vk; ++t)
            if (t->vk == vk) {
                if (who) *who = t->who;
                return true;
            }
    }
    if (layer() == Layer::Larp) {
        static const Taken kLarp[] = {
            {VK_F2, "the mouse release in GIMZZY's larp"}, {VK_F5, "larp's force on-foot toggle"},
            {VK_F6, "larp's mouse release"}, {VK_F7, "larp's first-person view"},
            {VK_F8, "larp's vehicle camera auto-center"}, {VK_F9, "larp's performance panel"},
            {VK_F10, "larp's settings menu"}, {0, nullptr}};
        static const Taken kNerr[] = {
            {VK_F1, "Nerr's settings"}, {VK_F2, "Nerr's FPS advisor"}, {VK_F3, "Nerr's performance panel"},
            {VK_F4, "Nerr's pipeline panel"}, {VK_F6, "larp's mouse release"}, {VK_F7, "Nerr's Menyoo"},
            {VK_F9, "Nerr's mouse release"}, {VK_F10, "larp's settings menu"}, {0, nullptr}};
        static const Taken kMiniXS[] = {
            {VK_F1, "MiniXS's settings menu"}, {VK_F3, "MiniXS's performance panel"},
            {VK_F5, "MiniXS's force on-foot toggle"}, {VK_F6, "MiniXS's mouse capture"},
            {VK_F7, "MiniXS's first-person view"}, {VK_F8, "MiniXS's vehicle camera auto-center"},
            {VK_F10, "MiniXS's settings menu"}, {VK_F12, "MiniXS's screenshot"}, {0, nullptr}};
        static const Taken kNerr7[] = {  // 0.15.0
            {VK_F1, "Nerr's settings"}, {VK_F2, "Nerr's FPS panel"}, {VK_F3, "Nerr's performance panel"},
            {VK_F4, "Nerr's controls menu"}, {VK_F5, "Nerr's on-foot keys"}, {VK_F6, "Nerr's mouse release"},
            {VK_F7, "Nerr's first-person view"}, {VK_F8, "Nerr's vehicle camera, or Menyoo"}, {VK_F9, "Nerr"},
            {VK_F10, "Nerr"}, {VK_HOME, "Nerr's ReShade panel"}, {0, nullptr}};
        static const Taken kMandy[] = {  // 0.15.5
            {VK_F1, "Mandy's settings menu"}, {VK_F3, "Mandy's stats panel"}, {VK_F4, "Mandy's trainer"},
            {VK_F5, "Mandy's keyboard controls"}, {VK_F6, "Mandy's keyboard controls"}, {VK_F7, "Mandy's first-person view"},
            {VK_F8, "Mandy's vehicle camera auto-center"}, {0, nullptr}};
        const Taken* t = underMandy() ? kMandy : underMiniXS() ? kMiniXS : underNerr7() ? kNerr7 : underNerr() ? kNerr : kLarp;
        for (; t->vk; ++t)
            if (t->vk == vk) {
                if (who) *who = t->who;
                return true;
            }
    }
    // ViceHook's own keys (0.11.0): it takes their presses before any plugin sees them.
    if (vk > 0 && vk == vhKey(0)) {
        if (who) *who = "ViceHook's console";
        return true;
    }
    if (vk > 0 && vk == vhKey(1)) {
        if (who) *who = "ViceHook's plugin reload (Settings > Hotkeys > Reload Plugins)";
        return true;
    }
    return false;
}

// ViceHook's keys (0.11.0): ViceHook 0.3.3 (Kerosene 0.11.0's) exports getHookKey / setHookKey / requestPluginReload. An
// older ViceHook.dll, or another one, has ` and Insert for good.
namespace {
struct VhKeys {
    int (*get)(int) = nullptr;
    BOOL (*set)(int, int) = nullptr;
    void (*reload)() = nullptr;
};
const VhKeys& vhKeys() {
    static const VhKeys k = [] {
        VhKeys r;
        if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
            r.get = reinterpret_cast<int (*)(int)>(reinterpret_cast<void*>(GetProcAddress(vh, "getHookKey")));
            r.set = reinterpret_cast<BOOL (*)(int, int)>(reinterpret_cast<void*>(GetProcAddress(vh, "setHookKey")));
            r.reload = reinterpret_cast<void (*)()>(reinterpret_cast<void*>(GetProcAddress(vh, "requestPluginReload")));
        }
        if (!r.get || !r.set) r.get = nullptr, r.set = nullptr;
        return r;
    }();
    return k;
}
}  // namespace
int vhKey(int which) {
    if (which < 0 || which > 1) return 0;
    if (const auto get = vhKeys().get) {
        const int vk = get(which);
        return vk > 0 && vk < 256 ? vk : 0;
    }
    return which == 0 ? VK_OEM_3 : VK_INSERT;
}
bool vhKeysChangeable() { return vhKeys().set != nullptr; }
bool vhSetKey(int which, int vk) {
    if (!vhKeys().set || which < 0 || which > 1) return false;
    if (vhKeys().set(which, vk) == FALSE) return false;
    if (vk && vk < 256 && g_swallowUp == vk) g_swallowUp = 0;  // ViceHook takes its release now: nothing left to swallow
    return true;
}
bool vhReloadable() { return vhKeys().reload != nullptr; }
bool vhReload() {
    if (!vhKeys().reload) return false;
    vhKeys().reload();
    return true;
}
// A key you picked that Kerosene keeps: one it can use, and not one the emulator has (it would do both).
static bool pickedKey(int vk) { return vk && !keyName(vk).empty() && !reservedKey(vk, nullptr); }
int autoHotkey(Hotkey h) {
    switch (layer()) {
        case Layer::Darner: return kAutoDarner[int(h)];
        case Layer::Larp: return (underMiniXS() ? kAutoMiniXS : underNerr7() ? kAutoNerr7 : underNerr() ? kAutoNerr : underLarpMoreBetter() ? kAutoLmb : underMandy() ? kAutoMandy : kAutoLarp)[int(h)];
        case Layer::Vodka: return (underBogdyDeluxe() ? kAutoBogdyDeluxe : underBogdy() ? kAutoBogdy : underTequila() ? kAutoTequila : kAutoVodka)[int(h)];
        case Layer::Shadder: return (underShadderNative() ? kAutoShadderNative : kAutoShadder)[int(h)];
        case Layer::Coroq: return kAutoCoroq[int(h)];
        case Layer::DarlingLucia: return kAutoLucia[int(h)];
        case Layer::Suspect: return (underSuspectNative() ? kAutoSuspectNative : kAutoSuspect)[int(h)];
        case Layer::Leila: return kAutoLeila[int(h)];
        default: return kAutoVictory[int(h)];
    }
}
// The key in effect: the one you picked, else this emulator's automatic one, else (when a key you picked for
// another hotkey, or an automatic one before it, has that) the first spare nobody has. Two hotkeys never share a key.
int hotkey(Hotkey h) {
    if (h == Hotkey::ReloadPlugins) return vhKey(1);  // ViceHook's own key (Insert unless changed), 0 for none
    const int i = int(h);
    if (settings.keys[i] < 0) return 0;  // no key (0.11.0: Esc on its row)
    if (pickedKey(settings.keys[i])) return settings.keys[i];
    int used[int(Hotkey::Count)] = {}, n = 0;
    for (int j = 0; j < int(Hotkey::Count); ++j)
        if (j != int(Hotkey::ReloadPlugins) && pickedKey(settings.keys[j])) used[n++] = settings.keys[j];
    const auto free = [&](int vk) {
        for (int k = 0; k < n; ++k) if (used[k] == vk) return false;
        return !reservedKey(vk, nullptr);
    };
    // The automatic ones before it first, in order (one pass: asking hotkey() for each doubled the work with every hotkey).
    for (int j = 0;; ++j) {
        const Hotkey o = Hotkey(j);
        if (o != Hotkey::ReloadPlugins && (settings.keys[j] < 0 || pickedKey(settings.keys[j]))) continue;  // never h itself (above)
        int vk = o == Hotkey::ReloadPlugins ? vhKey(1) : autoHotkey(o);
        if (o != Hotkey::ReloadPlugins && vk && !free(vk)) {  // 0: no automatic key (Teleport to Waypoint, Auto Drive...)
            if (noclipSpeedKey(o)) vk = 0;
            else for (int s : kSpare) if (free(s)) { vk = s; break; }
        }
        if (j == i) return vk;
        used[n++] = vk;
    }
}
const char* hotkeyLabel(Hotkey h) { return kHotkeyLabels[int(h)]; }
const char* hotkeyIniKey(Hotkey h) { return kHotkeyIni[int(h)]; }
void captureKey(std::function<void(int)> done) {
    g_captureAny = false;
    g_capturedMods = 0;
    g_captureDone = std::move(done);
    g_captured = -1;
    g_capFirst = 0;
    g_capLone = false;
    g_padSwallow |= g_padNow;  // the A that pressed the row isn't the first button of a combo
    g_captureSince = util::now();
    g_capturing = true;
}
bool capturingKey() { return g_capturing; }
void captureAnyKey(std::function<void(int)> done) {
    captureKey(std::move(done));
    g_captureAny = true;
}

// Keys a key binding can use (0.11.0): every hotkey key, plus W, A, S, D, Space, Tab and the numpad keys the menu doesn't
// use. Not the menu's own (arrows, Enter, Backspace, -, numpad 0 2 4 5 6 8), Esc (the game's pause menu; it clears a key
// being picked), the modifiers, or ViceHook's console key (`).
std::string bindKeyName(int vk) {
    std::string n = keyName(vk);
    if (!n.empty()) return n;
    switch (vk) {
    case 'W': return "W";
    case 'A': return "A";
    case 'S': return "S";
    case 'D': return "D";
    case VK_SPACE: return "Space";
    case VK_TAB: return "Tab";
    case VK_NUMPAD1: return "Num 1";
    case VK_NUMPAD3: return "Num 3";
    case VK_NUMPAD7: return "Num 7";
    }
    return "";
}
int bindKeyFromName(const std::string& name) {
    const std::string n = util::lower(util::trim(name));
    if (n.empty()) return 0;
    if (n.size() > 2 && n[0] == '0' && n[1] == 'x') {
        const int vk = int(strtol(n.c_str(), nullptr, 16));
        return bindKeyName(vk).empty() ? 0 : vk;
    }
    for (int vk = 1; vk < 256; ++vk) {
        const std::string k = bindKeyName(vk);
        if (!k.empty() && util::lower(k) == n) return vk;
    }
    return 0;
}

void pickRow(std::function<void(int, int)> done) { g_pick = std::move(done); }
bool pickingRow() { return bool(g_pick); }
void cancelPick() { g_pick = nullptr; }

// ---- pad combos (0.11.0) ----
namespace {
struct PadButton { WORD bit; const char* ini; const char* xbox; const char* ps; const char* nin; };
// In the order a combo is named: the button you hold first (shoulders, triggers), then the one you press. Nintendo
// labels by position, as the menu's own (the bottom button is B there, as A is on Xbox).
const PadButton kPadButtons[] = {
    {0x0100, "LB", "LB", "L1", "L"},       {0x0200, "RB", "RB", "R1", "R"},       {kPadLT, "LT", "LT", "L2", "ZL"},
    {kPadRT, "RT", "RT", "R2", "ZR"},       {0x0040, "LS", "LS", "L3", "L Stick"}, {0x0080, "RS", "RS", "R3", "R Stick"},
    {0x0020, "View", "View", "Share", "-"}, {0x0010, "Menu", "Menu", "Options", "+"},
    {0x1000, "A", "A", "Cross", "B"},       {0x2000, "B", "B", "Circle", "A"},     {0x4000, "X", "X", "Square", "Y"},
    {0x8000, "Y", "Y", "Triangle", "X"},    {0x0001, "Up", "Up", "Up", "Up"},      {0x0002, "Down", "Down", "Down", "Down"},
    {0x0004, "Left", "Left", "Left", "Left"}, {0x0008, "Right", "Right", "Right", "Right"},
};
int bitCount(int m) { int n = 0; for (; m; m &= m - 1) ++n; return n; }
// 0.15.0 (#283): one button on its own (X, Y, a shoulder, a stick click, the d-pad, View) is a "combo" too; not A, B or Menu
// (the menu's select and back, and the game's pause menu), nor LT or RT (analog, never kept from the game: every shot
// would run it). Its button is then the hotkey's: the game doesn't get it (padGuard).
constexpr int kNoSingle = 0x1000 | 0x2000 | 0x0010 | kPadLT | kPadRT;
bool validCombo(int c) {
    if (c <= 0 || c > 0xFFFF) return false;
    const int n = bitCount(c);
    return n == 2 || (n == 1 && !(c & kNoSingle));
}
WORD g_comboFresh = 0;  // 0.13.0: the combos whose two buttons went down within the window, this frame (padGuard)
bool comboPressed(int c) {
    const WORD live = WORD(g_padNow & ~g_padSwallow);
    if (!validCombo(c) || (live & c) != c || (g_padPrev & c) == c) return false;
    if (bitCount(c) == 1) return true;  // one button: no second to wait for
    // A combo is two buttons pressed together, not one held for gameplay and another pressed later (R1 held in cover,
    // then Left): the second has to come within the window of the first.
    return settings.padWindow <= 0 || (g_comboFresh & c) == c;
}
}  // namespace
int padCombo(Hotkey h) {
    const int c = settings.pads[int(h)];
    if (validCombo(c)) return c;
    return h == Hotkey::Menu ? kMenuPadAuto : 0;
}
std::string padComboName(int combo, bool forIni) {
    if (!validCombo(combo)) return std::string();
    const int fam = util::padFamily();
    std::string out;
    for (const PadButton& b : kPadButtons) {
        if (!(combo & b.bit)) continue;
        if (!out.empty()) out += forIni ? "+" : " + ";
        out += forIni ? b.ini : fam == 1 ? b.ps : fam == 2 ? b.nin : b.xbox;
    }
    return out;
}
std::string padButtonName(int bit) {  // 0.12.0: one button, in the labels of the pad in use ("A", "Cross", "RB")
    const int fam = util::padFamily();
    for (const PadButton& b : kPadButtons)
        if (b.bit == bit) return fam == 1 ? b.ps : fam == 2 ? b.nin : b.xbox;
    return std::string();
}
int padComboFromName(const std::string& s) {
    int c = 0;
    size_t at = 0;
    const std::string n = util::lower(util::trim(s));
    while (at <= n.size()) {
        size_t plus = n.find('+', at);
        if (plus == std::string::npos) plus = n.size();
        const std::string part = util::trim(n.substr(at, plus - at));
        int bit = 0;
        for (const PadButton& b : kPadButtons) if (util::lower(b.ini) == part) bit = b.bit;
        if (!bit || (c & bit)) return 0;
        c |= bit;
        at = plus + 1;
    }
    return validCombo(c) ? c : 0;
}
bool reservedPad(int combo, std::string* who) {
    if (padCombosClash(combo, 0x0200 | 0x0008)) {  // RB + d-pad right, or RB or Right alone (they'd fire on it too)
        if (who) *who = "ViceMenu's menu";
        return true;
    }
    return false;
}
bool padCombosClash(int a, int b) {  // the same combo, or one button on its own that's part of the other
    if (a <= 0 || b <= 0) return false;
    return a == b || ((a & b) && (bitCount(a) == 1 || bitCount(b) == 1));
}
// 0.15.5: what the game loses to a one-button hotkey (a player set X and couldn't punch any more). The buttons a hotkey can have
// alone, as the game uses them on foot and in a car. RB and Right alone are ViceMenu's (reservedPad).
namespace {
const struct { WORD bit; const char* loses; } kLoneLoses[] = {
    {0x4000, "With %s alone as a hotkey you can't punch or reload"},
    {0x8000, "With %s alone as a hotkey you can't get in or out of a car"},
    {0x0100, "With %s alone as a hotkey you can't open the weapon wheel"},
    {0x0040, "With %s alone as a hotkey you can't use Focus"},
    {0x0080, "With %s alone as a hotkey you can't look behind you or use Focus"},
    {0x0020, "With %s alone as a hotkey the game never gets that button"},
    {0x0001, "With %s alone as a hotkey you can't open your phone"},
    {0x0002, "With %s alone as a hotkey you can't change the minimap"},
    {0x0004, "With %s alone as a hotkey you can't use the radio"},
};
int g_loneAsked = 0;         // asked about this button...
double g_loneUntil = 0;      // ... until then: pressed again, it's set
bool g_loneAgain = false;    // the capture waits for that second press
int g_loneNow = 0;           // the one-button hotkeys set (padGuard, every frame)
std::string loneLoses(int combo) {  // "": two buttons, or the game gets them anyway (no combo window, no guard)
    if (settings.padWindow > 0)
        for (const auto& l : kLoneLoses)
            if (l.bit == combo) return util::fmt(i18n::tr(l.loses).c_str(), padComboName(combo).c_str());
    return std::string();
}
// One-button hotkeys set before Kerosene asked, or in settings.ini: said once, the first time the menu opens with them.
void loneTell() {
    int told = 0;
    for (const auto& l : kLoneLoses) {
        const std::string loses = (g_loneNow & ~settings.loneTold & l.bit) ? loneLoses(l.bit) : std::string();
        if (loses.empty()) continue;
        util::notify("%s. %s", loses.c_str(), i18n::tr("Settings > Hotkeys changes it").c_str());
        told |= l.bit;
    }
    if (!told) return;
    settings.loneTold |= told;
    settingsm::save();
}
}  // namespace
bool askLoneButton(int combo) {
    const std::string loses = loneLoses(combo);
    if (loses.empty()) return false;
    const double now = util::now();
    if (combo == g_loneAsked && now < g_loneUntil) {
        g_loneAsked = 0;
        settings.loneTold |= combo;  // no need to say it again when the menu opens
        settingsm::save();
        return false;
    }
    g_loneAsked = combo, g_loneUntil = now + 12.0, g_loneAgain = true;
    // Always shown (never as a warning, which can be switched off): it's a question.
    util::notify("%s. %s", loses.c_str(), util::fmt(i18n::tr("Press %s again to set it anyway").c_str(), padComboName(combo).c_str()).c_str());
    return true;
}
std::string captureText() {
    if (g_capturing && g_capLone) return i18n::tr("Hold one, press another");
    if (g_capturing && g_loneAgain && g_loneAsked) return util::fmt(i18n::tr("%s again to set it").c_str(), padComboName(g_loneAsked).c_str());
    return i18n::tr("Key or 1-2 pad buttons...");
}
bool padComboHeld(int combo) { return validCombo(combo) && (WORD(g_padNow & ~g_padSwallow) & combo) == combo; }
bool padComboPressed(int combo) { return !textInputActive() && !g_capturing && comboPressed(combo); }
// A hotkey's key, or its pad combo, went down this frame. A combo with a button the open menu moves with (the d-pad, A,
// B) waits until the menu is closed, so it never moves the menu as well.
bool hotkeyPressed(Hotkey h) {
    if (textInputActive() || g_capturing) return false;
    const int vk = hotkey(h);  // looked up once: it isn't free, and this runs for every hotkey every frame
    // While flying with noclip, its speed keys change the speed: a hotkey on one of them waits (its pad combo doesn't).
    if (h != Hotkey::ReloadPlugins && keyPressed(vk) && !noclip::ownsKey(vk) && !spooner::ownsKey(vk)) {  // ViceHook runs its own reload key
        // larp-more-better's Ctrl+F12 (its bug bundle) is its own, not an F12 for a hotkey (0.13.1); Suspect Classic's too
        if (!(vk == VK_F12 && (keyMods(VK_F12) & kModCtrl) && (underLarpMoreBetter() || layer() == Layer::Suspect))) return true;
    }
    const int c = padCombo(h);
    if (!c || (isOpen() && (c & kPadNav))) return false;
    return comboPressed(c);
}

// Keyboard handler (script thread). While a key is being captured, key presses go to the capture, not the menu.
// 0.13.5 (addon API 1.3, text_typed): what a key press types, collected on the keyboard handler's thread (keyToText
// reads the modifiers held now, so it must be then), while an addon asked for typed text.
namespace {
using KeyTextFn = int (*)(DWORD, char*, int);
KeyTextFn keyTextFn();
char charFor(int vk, bool shift);
}  // namespace
std::atomic<bool> g_typedWanted{false};
std::mutex g_typedMx;
std::string g_typedBuf;
static void noteTyped(int vk, BOOL alt) {
    char buf[16] = {};
    int n = 0;
    if (KeyTextFn fn = keyTextFn()) {
        n = fn(DWORD(vk), buf, int(sizeof buf) - 1);
        n = n > 0 && n < int(sizeof buf) ? n : 0;
    } else if (!(modsFrom(alt) & (kModCtrl | kModAlt))) {
        if (const char c = charFor(vk, (modsFrom(alt) & kModShift) != 0)) buf[0] = c, n = 1;
    }
    if (n <= 0) return;
    std::lock_guard<std::mutex> lock(g_typedMx);
    if (g_typedBuf.size() + size_t(n) <= 1024) g_typedBuf.append(buf, size_t(n));  // nobody took it: a cap, not a backlog
}
void onKeyboard(DWORD key, WORD, BYTE, BOOL, BOOL alt, BOOL wasDown, BOOL isUp) {
    if (key >= 256) return;
    if (isPadKey(int(key)) && !pads::enabled()) return;  // settings.ini pad_input=0: the pad buttons ViceHook passes here too
    if (!isUp) {
        const uint32_t t = uint32_t(GetTickCount());
        g_rescue.seen(int(key), t);  // 0.14.2 (#335): ViceHook gave this press
        if (isPadKey(int(key)) && !wasDown) padShown(int(key));  // #386
        if (t - g_consoleAt.load() > 300) g_consoleMaybe = false;  // a press reached plugins: ViceHook's console is closed
    }
    if (g_capturing && !isUp) {
        if (isPadKey(int(key)) || isModifier(int(key))) {  // pad buttons: held, for a combo (when only this handler sees
            g_down[key] = true;                          // the pad), never a press; Ctrl / Alt / Shift: held for Alt+E
            return;
        }
        if (wasDown || g_captured >= 0) return;  // auto-repeat (the Enter that started it); one key per capture
        // Esc: no key (0.11.0; it's the game's pause menu, so it's kept from the game until it's let go). Backspace,
        // - or Num 0 (the menu's Back keys): cancelled, nothing changes.
        if (key == VK_ESCAPE) {
            g_captured = kCaptureClear;
            g_swallowUp = int(key);
            g_down[key] = true;
        } else if (key == VK_BACK || key == VK_OEM_MINUS || key == VK_NUMPAD0) {
            g_captured = 0;
            g_swallowUp = int(key);
        } else if (!(g_captureAny ? bindKeyName(int(key)) : keyName(int(key))).empty()) {
            g_captured = int(key), g_swallowUp = int(key);
            g_capturedMods = g_captureAny ? modsFrom(alt) : 0;
        }
        return;  // a key that can't be a hotkey: keep waiting, and don't let it move the menu
    }
    if (isUp && int(key) == g_swallowUp) {
        g_swallowUp = 0;
        g_down[key] = false;
        return;
    }
    g_down[key] = !isUp;
    if (isUp) g_keyStale[key] = false;  // let go: the menu's again
    if (!isUp) {
        if (isPadKey(int(key))) {
            const DWORD t = GetTickCount();
            if (t - g_pollPressAt[key] < 300) return;  // the poll already counted this press
            g_handlerPressAt[key] = t;
        }
        ++g_presses[key];
        g_pressMods[key] = modsFrom(alt);
        g_usingPad = isPadKey(int(key));
        if (g_typedWanted.load(std::memory_order_relaxed) && !isPadKey(int(key))) noteTyped(int(key), alt);
    }
}

// UI fiber, each frame: finish a capture.
static void captureTick(double now) {
    if (!g_capturing) return;
    // The pad: hold one button and press another. A single button let go on its own isn't a hotkey (B: cancel).
    if (g_captured < 0) {
        const WORD live = WORD(g_padNow & ~g_padSwallow), fresh = WORD(live & ~g_padPrev);
        auto lowest = [](WORD m) { return WORD(m & (~m + 1)); };
        if (!g_capFirst && fresh) {
            g_capFirst = lowest(fresh);
            const WORD more = WORD(fresh & ~g_capFirst);
            if (more) g_captured = kPadCaptured | g_capFirst | lowest(more);  // two pressed at once
        } else if (g_capFirst && (live & g_capFirst) && (fresh & ~g_capFirst)) {
            g_captured = kPadCaptured | g_capFirst | lowest(WORD(fresh & ~g_capFirst));
        } else if (g_capFirst && !(live & g_capFirst)) {
            if (g_capFirst == 0x2000 && !live) g_captured = 0;  // B alone: cancel
            else if (!live && validCombo(g_capFirst)) g_captured = kPadCaptured | g_capFirst;  // 0.15.0: one button alone
            else g_capLone = true;  // A or Menu alone: hold it and press another
            g_capFirst = 0;
        }
    }
    int got = g_captured;
    if (got < 0 && now - g_captureSince > 10.0) got = 0;  // nothing pressed: give up
    if (got < 0) return;
    g_capturing = false;
    g_captured = -1;
    g_capFirst = 0;
    g_capLone = false;
    g_loneAgain = false;  // askLoneButton, in the callback, asks for another capture
    g_padSwallow |= g_padNow;  // the buttons of the combo (or the B) don't reach the menu as they're let go
    if (got == kCaptureClear) g_keepAllUntil = now + 0.5;  // Esc: kept from the game (its pause menu) a moment longer
    auto done = std::move(g_captureDone);
    g_captureDone = nullptr;
    if (done) done(got);
}

bool keyDown(int vk) { return vk > 0 && vk < 256 && g_down[vk]; }
bool padReading(util::Pad* out) { *out = g_padRaw; return g_padRawAny; }
int padBitsNow() { return g_padNow; }
int padBitsPrev() { return g_padPrev; }
bool usingPad() { return g_usingPad; }
void collectTyped(bool on) {
    if (!on) {
        std::lock_guard<std::mutex> lock(g_typedMx);
        g_typedBuf.clear();
    }
    g_typedWanted.store(on);
}
std::string takeTyped() {
    std::lock_guard<std::mutex> lock(g_typedMx);
    std::string out;
    out.swap(g_typedBuf);
    return out;
}
bool keyPressed(int vk) { return vk > 0 && vk < 256 && g_pressedNow[vk]; }
int keyMods(int vk) { return vk > 0 && vk < 256 ? g_pressMods[vk] : 0; }
int modsNow() { return modsFrom(FALSE); }
int capturedMods() { return g_capturedMods; }
std::string modsName(int mods) {
    std::string s;
    if (mods & kModCtrl) s += "Ctrl+";
    if (mods & kModAlt) s += "Alt+";
    if (mods & kModShift) s += "Shift+";
    return s;
}

// The pad, read directly every frame as well (0.9.2). ViceHook only passes pad buttons to the keyboard handler while
// the window it picked as the game's has focus; under some larp builds in full screen that check fails (reported:
// the pad wouldn't open the menu), so the buttons the menu uses are also taken from getPadState / XInput here.
// Both routes set the same keys, so a press seen by both is still one press. Only while a window of this process
// is in front, so a pad never works the menu from behind another program; or (0.11.0, with a ViceHook that has
// gameInView) while another program is in front but the game is in plain view, nothing of that program over it:
// Discord on the other monitor. ViceHook keeps the menu shown then. The keyboard still needs the game in front: keys
// are typed into the program in front.
static bool gameInFront() {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return fg && pid == GetCurrentProcessId();
}
static bool padReachesMenu() {
    if (gameInFront()) return true;
    using InView = BOOL (*)();
    static const InView inView = [] {
        HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
        return vh ? reinterpret_cast<InView>(reinterpret_cast<void*>(GetProcAddress(vh, "gameInView"))) : nullptr;
    }();
    return inView && inView() != FALSE;
}

// Every button of every pad (0.11.0, for pad combos): util::padState (XInput, the layer's SDL through ViceHook, HID
// pads), the triggers as LT / RT (on past half way, off under a quarter, so a resting finger doesn't flicker), and,
// when padState has no pad at all, the pad buttons ViceHook passed to the keyboard handler.
static WORD padBits(const util::Pad& pad, bool any) {
    static bool lt = false, rt = false;
    lt = pad.leftTrigger > (lt ? 64 : 128);
    rt = pad.rightTrigger > (rt ? 64 : 128);
    WORD b = WORD((any ? pad.buttons : 0) & ~(kPadLT | kPadRT));
    if (lt) b |= kPadLT;
    if (rt) b |= kPadRT;
    if (!any) {
        static const struct { int vk; WORD bit; } kKeys[] = {
            {VK_GAMEPAD_A, 0x1000}, {VK_GAMEPAD_B, 0x2000}, {VK_GAMEPAD_X, 0x4000}, {VK_GAMEPAD_Y, 0x8000},
            {VK_GAMEPAD_LEFT_SHOULDER, 0x0100}, {VK_GAMEPAD_RIGHT_SHOULDER, 0x0200}, {VK_GAMEPAD_LEFT_TRIGGER, kPadLT},
            {VK_GAMEPAD_RIGHT_TRIGGER, kPadRT}, {VK_GAMEPAD_DPAD_UP, 0x0001}, {VK_GAMEPAD_DPAD_DOWN, 0x0002},
            {VK_GAMEPAD_DPAD_LEFT, 0x0004}, {VK_GAMEPAD_DPAD_RIGHT, 0x0008}, {VK_GAMEPAD_MENU, 0x0010},
            {VK_GAMEPAD_VIEW, 0x0020}, {VK_GAMEPAD_LEFT_THUMBSTICK_BUTTON, 0x0040}, {VK_GAMEPAD_RIGHT_THUMBSTICK_BUTTON, 0x0080}};
        for (const auto& k : kKeys) if (g_down[k.vk]) b |= k.bit;
    }
    return b;
}

// The pad combo guard (0.13.0). Pressing a combo's first button used to reach the game at once (RB + Left: RB, take
// cover). Now the buttons of every pad combo set (the menu's and the hotkeys') are kept from the game's pad reading
// (pads::guardPad) the moment they go down, and either:
//   - the other button of a combo follows within the window (pad_combo_window, 150 ms): a combo; the game never gets
//     either button, until both are let go;
//   - the window passes with it still held: it's the game's; handed on from then while it's held;
//   - it's let go first (a tap): handed on to the game as a tap of the same length (60 ms at least), just later.
// So a combo is two buttons pressed together, and the buttons on their own still do in the game what they did, up to
// the window late. With the window at 0, or where the game's pad reading has no filter, nothing is kept (as before).
// 0.13.1 (#258, and DeceasedBrainAPP on Discord): 0.13.0 kept the buttons from the game with no end, so once the game's
// pause menu, map, settings or photo mode stopped Kerosene's frames, they stayed kept: RB and d-pad Left (B with
// LB + B) did nothing there, and neither did the keys the layer turns into them. The game's filter now lets go by
// itself 250 ms after Kerosene's last frame (pads::guardPad). And a guarded button the layer hands the game that
// Kerosene's own pad reading doesn't have (larp's stand-in pad from the keyboard, or a pad Kerosene can't read) is
// handed on as soon as it's clearly not the pad's (layerOnly below): only a pad Kerosene reads makes a combo.
namespace {
enum : uint8_t { kGIdle, kGPending, kGPassed, kGChord };
struct GuardBit { uint8_t state = kGIdle; double since = 0, replayUntil = 0; };
GuardBit g_guard[16];
bool g_guardOn = false;
// 0.13.1: a guarded button the layer has and Kerosene's pad doesn't. It counts only from a press that starts that way
// (Kerosene's pad hasn't had the button for kLayerQuiet), and stops counting the moment Kerosene's pad has it (the
// layer saw that pad first): after kLayerFrames frames and kLayerSecs it's handed on while held; let go sooner, it's
// handed on as a tap, as a pad's tap is.
struct LayerBit { int frames = 0; double since = 0, padAt = -1e9, replayUntil = 0; bool passed = false; };
LayerBit g_layerOnly[16];
WORD g_layerPrev = 0;
// The menu's own buttons (kPadNav) that went down for the open menu: the menu's until they're let go, also once it has
// closed. Without this, B in a combo (RB + B) and pressed to close the menu was a combo's button that didn't become the
// combo, and the game got it as a tap right after. Only presses that begin while it's open: a button held for the game
// since before is the game's again when the menu closes.
WORD g_menuTook = 0, g_heldPrev = 0;
constexpr int kLayerFrames = 3;
constexpr double kLayerSecs = 0.05, kLayerQuiet = 0.1;
void layerOnly(WORD all, WORD down, double now) {
    uint32_t got = 0;
    const bool have = pads::layerButtons(&got);
    const WORD layer = have ? WORD(got) : 0, rose = WORD(layer & ~g_layerPrev);
    g_layerPrev = layer;
    for (int x = 0; x < 16; ++x) {
        const WORD bit = WORD(1u << x);
        LayerBit& lb = g_layerOnly[x];
        if (!(all & bit) || !have) { lb = LayerBit{}; continue; }
        if (down & bit) {  // Kerosene's pad has it: the guard's own (and a press the layer saw first isn't the keyboard's)
            lb.padAt = now, lb.frames = 0, lb.passed = false;
            continue;
        }
        if (!(layer & bit)) {
            if (lb.frames && !lb.passed) lb.replayUntil = now + std::max(now - lb.since, 0.06);  // a tap
            lb.frames = 0, lb.passed = false;
            continue;
        }
        if (!lb.frames) {
            if (!(rose & bit) || now - lb.padAt < kLayerQuiet) continue;  // held over from the pad (a combo let go)
            lb.since = now;
        }
        ++lb.frames;
        if (lb.frames >= kLayerFrames && now - lb.since >= kLayerSecs) lb.passed = true;
    }
}
void layerOnlyReset() {
    for (LayerBit& lb : g_layerOnly) lb = LayerBit{};
    g_layerPrev = 0;
}
void padGuard(bool reading, double now) {
    g_comboFresh = 0;
    const double win = settings.padWindow / 1000.0;
    int combos[int(Hotkey::Count) + 128];
    int n = 0;
    WORD all = 0;
    g_loneNow = 0;
    for (int h = 0; h < int(Hotkey::Count); ++h) {
        if (noclipSpeedKey(Hotkey(h)) && !noclip::active()) continue;  // the game's while you don't fly
        const int c = padCombo(Hotkey(h));
        if (validCombo(c)) combos[n++] = c;
        if (bitCount(c) == 1 && !noclipSpeedKey(Hotkey(h))) g_loneNow |= c;
    }
    const int own = n;
    n += keybinds::padCombos(combos + n, 64);  // Key Bindings' pad combos too
    n += input::padCombos(combos + n, 64);     // and addons' hotkeys' (0.13.5)
    for (int i = own; i < n; ++i)
        if (bitCount(combos[i]) == 1) g_loneNow |= combos[i];
    {
        int k = 0;
        for (int i = 0; i < n; ++i)
            if (validCombo(combos[i])) combos[k++] = combos[i], all |= WORD(combos[i]);
        n = k;
    }
    const WORD down = g_padNow, prev = g_padPrev, fresh = WORD(down & ~prev);
    for (int x = 0; x < 16; ++x) {
        const WORD bit = WORD(1u << x);
        GuardBit& gb = g_guard[x];
        if (!(all & bit)) { gb = GuardBit{}; continue; }
        if (fresh & bit) {
            bool chord = false;
            for (int i = 0; i < n; ++i) {
                if (!(combos[i] & bit)) continue;
                const WORD other = WORD(combos[i] & ~bit);
                if (!other) {  // 0.15.0: a hotkey on this one button: it's the hotkey's, never handed to the game
                    chord = true;
                    continue;
                }
                int y = 0;
                while (y < 15 && !(other & (1u << y))) ++y;
                const bool otherNew = (fresh & other) != 0;
                const bool otherWaiting = (down & other) && g_guard[y].state == kGPending && now - g_guard[y].since <= win;
                if (otherNew || otherWaiting || g_guard[y].state == kGChord) {
                    if (otherNew || otherWaiting) g_comboFresh |= WORD(combos[i]);
                    g_guard[y].state = kGChord;
                    chord = true;
                }
            }
            gb.state = chord ? kGChord : kGPending;
            gb.since = now;
            continue;
        }
        if (!(down & bit)) {
            if (gb.state == kGPending) gb.replayUntil = now + std::max(now - gb.since, 0.06);  // a tap: the game gets it now
            gb.state = kGIdle;
        } else if (gb.state == kGPending && now - gb.since > win) {
            gb.state = kGPassed;
        }
    }
    // 0.13.1 (#251): a button waiting to see if it's a combo, and another button pressed with it that makes no combo
    // with it (LB + RB, L3 + R3, a trigger): that's the game's own two-button press, so the game gets it now, not up
    // to the window late or after the other button (Focus wouldn't start).
    if (const WORD freshAny = WORD(fresh & ~g_padSwallow)) {
        for (int x = 0; x < 16; ++x) {
            GuardBit& gb = g_guard[x];
            if (gb.state != kGPending) continue;
            const WORD bit = WORD(1u << x);
            WORD partners = 0;
            for (int i = 0; i < n; ++i)
                if (combos[i] & bit) partners |= WORD(combos[i] & ~bit);
            if (freshAny & WORD(~(bit | partners))) gb.state = kGPassed;
        }
    }
    if (win <= 0 || !reading || !all) {  // no guard: the game reads the buttons as it always did
        if (g_guardOn) pads::guardPad(0, 0, 0), g_guardOn = false;
        layerOnlyReset();
        g_heldPrev = down;
        return;
    }
    layerOnly(all, down, now);
    const WORD heldNow = WORD(down | g_layerPrev);
    if (isOpen()) g_menuTook |= WORD(heldNow & ~g_heldPrev & kPadNav);
    g_heldPrev = heldNow;
    for (int x = 0; x < 16; ++x) {
        const WORD bit = WORD(1u << x);
        if (!(g_menuTook & bit)) continue;
        g_guard[x].replayUntil = 0, g_layerOnly[x].replayUntil = 0;  // let go: no tap for the game
        if (!(heldNow & bit)) g_menuTook &= WORD(~bit);
    }
    WORD pass = 0;
    double passFor = 0;
    WORD used = 0;  // down as a combo
    for (int x = 0; x < 16; ++x) {
        const GuardBit& gb = g_guard[x];
        const LayerBit& lb = g_layerOnly[x];
        if (gb.state == kGChord) used |= WORD(1u << x);
        if (gb.state == kGPassed || lb.passed) pass |= WORD(1u << x), passFor = std::max(passFor, 0.15);
        else if (gb.replayUntil > now) pass |= WORD(1u << x), passFor = std::max(passFor, gb.replayUntil - now);
        else if (lb.replayUntil > now) pass |= WORD(1u << x), passFor = std::max(passFor, lb.replayUntil - now);
    }
    if (isOpen()) pass &= WORD(~kPadNav);  // the open menu's own buttons stay the menu's
    pass &= WORD(~g_menuTook);             // and the one that closed it, until it's let go
    const WORD hide = WORD(all & ~(kPadLT | kPadRT));  // the triggers are analog to the game: never kept
    g_guardOn = pads::guardPad(hide, pass, uint32_t(passFor * 1000.0 + 0.5), used) || g_guardOn;
}
}  // namespace

static void pollPad() {
    static const struct { WORD bit; int vk; } kMap[] = {
        {0x0001, VK_GAMEPAD_DPAD_UP}, {0x0002, VK_GAMEPAD_DPAD_DOWN}, {0x0004, VK_GAMEPAD_DPAD_LEFT},
        {0x0008, VK_GAMEPAD_DPAD_RIGHT}, {0x0200, VK_GAMEPAD_RIGHT_SHOULDER}, {0x1000, VK_GAMEPAD_A},
        {0x2000, VK_GAMEPAD_B},
    };
    static WORD s_last = 0;
    util::Pad pad{};
    const bool front = padReachesMenu();
    const bool any = util::padState(&pad) && front;
    g_padRaw = any ? pad : util::Pad{};  // 0.13.5: for addons (pad_state)
    g_padRawAny = any;
    g_padPrev = g_padNow;
    g_padNow = front ? padBits(pad, any) : 0;
    g_padSwallow &= g_padNow;  // a swallowed button counts again once it's been let go
    padGuard(front && any, util::now());
    // #386: each new press ViceHook shows (swallowed or not) marks the pad thread's press of it as seen.
    static WORD s_rawLast = 0;
    const WORD raw = any ? pad.buttons : 0;
    for (const auto& m : kMap)
        if ((raw & m.bit) && !(s_rawLast & m.bit)) padShown(m.vk);
    s_rawLast = raw;
    const WORD now = (any && !g_capturing) ? WORD(pad.buttons & ~g_padSwallow) : 0;
    for (const auto& m : kMap) {
        const bool was = (s_last & m.bit) != 0, is = (now & m.bit) != 0;
        if (is && !was) {
            g_down[m.vk] = true;
            const DWORD t = GetTickCount();
            g_rescue.seen(m.vk, uint32_t(t));  // 0.14.2 (#335): a press the menu got (a tap the poll saw is no tap to add)
            if (t - g_handlerPressAt[m.vk] >= 300) {  // not already counted by the handler: one press, one step
                ++g_presses[m.vk];
                g_usingPad = true;
                g_pollPressAt[m.vk] = t;
            }
        } else if (!is && was) g_down[m.vk] = false;
    }
    s_last = now;
}

// ViceHook's overlay window ("ViceHookOverlay", this process), kept once found and checked with IsWindow; while there is
// none, looked for at most once a second (0.11.1: both callers listed every window on the desktop, one of them every frame).
static HWND overlayWindow(double now) {
    static HWND s_found = nullptr;
    static double s_lookedAt = -1e9;
    if (s_found && IsWindow(s_found)) return s_found;
    s_found = nullptr;
    if (now - s_lookedAt < 1.0) return nullptr;
    s_lookedAt = now;
    struct Find { HWND hwnd; } f{nullptr};
    EnumWindows([](HWND h, LPARAM p) -> BOOL {
        DWORD wp = 0;
        GetWindowThreadProcessId(h, &wp);
        wchar_t cls[32] = {};
        if (wp == GetCurrentProcessId() && GetClassNameW(h, cls, 32) && wcscmp(cls, L"ViceHookOverlay") == 0) {
            reinterpret_cast<Find*>(p)->hwnd = h;
            return FALSE;
        }
        return TRUE;
    }, reinterpret_cast<LPARAM>(&f));
    return s_found = f.hwnd;
}

// Full-screen check (0.9.2). ViceHook draws the menu in its own see-through window ("ViceHookOverlay") laid over the
// game window. Before the ViceHook build shipped with 0.10.0 it picked that window once at start and showed the menu
// only while it was in front, so under larp's full screen (a borderless window) the menu could stay hidden; the new
// build covers whichever game window is in front and logs it ("overlay: ..." lines). If the menu is open, the game is
// in front, and the overlay still isn't showing, say why in the log (once per open): which window was in front,
// whether it fills the screen, and which window the overlay covers.
static void overlayWatch(double now, bool open) {
    static double s_hiddenSince = 0;
    static bool s_logged = false;
    if (!open) { s_hiddenSince = 0; s_logged = false; return; }
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    if (!fg || pid != GetCurrentProcessId()) { s_hiddenSince = 0; return; }
    // The overlay's window, kept once found (0.11.1: every window on the desktop was listed every frame the menu was open,
    // on the game's script thread): looked for again at most once a second while it isn't there.
    struct Find { HWND hwnd; } f{overlayWindow(now)};
    if (f.hwnd && IsWindowVisible(f.hwnd)) { s_hiddenSince = 0; return; }
    if (!s_hiddenSince) s_hiddenSince = now;
    if (s_logged || now - s_hiddenSince < 2.0) return;
    s_logged = true;
    RECT wr{}, mr{};
    GetWindowRect(fg, &wr);
    MONITORINFO mi{sizeof mi};
    if (GetMonitorInfoW(MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST), &mi)) mr = mi.rcMonitor;
    wchar_t cls[64] = {};
    GetClassNameW(fg, cls, 64);
    const bool fills = wr.left <= mr.left && wr.top <= mr.top && wr.right >= mr.right && wr.bottom >= mr.bottom;
    HWND owner = f.hwnd ? GetWindow(f.hwnd, GW_OWNER) : nullptr;
    util::log("menu open but ViceHook's overlay isn't showing: game window %p (class %ls, %ldx%ld%s, style 0x%08lX), "
              "overlay %s, drawn over window %p%s. Use the ViceHook.dll from the latest Aerosine download (its log has "
              "an \"overlay: ready\" line); with it, the overlay: lines above say why the menu is hidden.",
              (void*)fg, cls, wr.right - wr.left, wr.bottom - wr.top, fills ? ", fills the screen" : "",
              (unsigned long)GetWindowLongW(fg, GWL_STYLE), f.hwnd ? "exists" : "not created", (void*)owner,
              owner && owner != fg ? " (not the window in front: ViceHook picked another window)" : "");
}

// 0.14.2 (#335): the finished taps ViceHook never showed the menu become presses (tap_rescue.h). The keys watched: the
// menu's moves while it's open, the key that opens it always; nothing while a text box, a hotkey capture or ViceHook's
// console has the keys, or for a pad the game doesn't let reach the menu.
static void rescueTaps() {
    const bool open = isOpen();
    const int menuKey = hotkey(Hotkey::Menu);
    for (int k = 0; k < 256; ++k) g_rescueKey[k].store(false, std::memory_order_relaxed);
    if (!tapRescueOn()) {  // settings.ini tap_rescue=0 (#386): no key is watched, so no tap is queued
        g_rescue.prune(uint32_t(GetTickCount()));
        return;
    }
    if (open)
        for (int vk : kMenuNavKeys) g_rescueKey[vk].store(true, std::memory_order_relaxed);
    if (open) g_rescueKey[VK_PRIOR] = true, g_rescueKey[VK_NEXT] = true;
    if (menuKey > 0 && menuKey < 256 && !isPadKey(menuKey)) g_rescueKey[menuKey] = true;
    if (pads::enabled()) padTapStart();  // settings.ini pad_input=0: no XInput thread either
    static bool s_keyLooked = false;  // ViceHook's console key (ViceHook.ini [keys] console_key), once
    if (!s_keyLooked) {
        s_keyLooked = true;
        using GetHookKey = int (*)(int);
        if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll"))
            if (auto get = reinterpret_cast<GetHookKey>(reinterpret_cast<void*>(GetProcAddress(vh, "getHookKey"))))
                g_consoleKey = get(0);  // VH_KEY_CONSOLE; 0: no console key
    }
    std::vector<taps::Tap> fresh, got;
    {
        std::lock_guard<std::mutex> lk(g_tapMx);
        fresh.swap(g_tapQueue);
    }
    // #386: a pad tap waits one frame before it's looked at, so the menu's poll (pollPad, which ran just before this)
    // has read the pad once more after the press ended: a press ViceHook showed it late is marked seen by then.
    static std::vector<taps::Tap> s_padHeld;
    got.swap(s_padHeld);
    for (const taps::Tap& tap : fresh) (tap.gen ? s_padHeld : got).push_back(tap);
    const uint32_t t = uint32_t(GetTickCount());
    g_rescue.frame(t);
    const bool blocked = g_capturing || textInputActive() || g_consoleMaybe.load();
    const bool padOk = padReachesMenu();
    for (const taps::Tap& tap : got) {
        const bool missed = g_rescue.missed(tap);  // always asked: a press it matches is used up
        // #386: a pad tap is one of the pad thread's own presses (Debounce's gen), added only when ViceHook never showed
        // the menu that press. The clocks aren't asked: GetTickCount's steps and a menu frame that runs late made a read
        // after the release look like one inside it (a press lost), or one inside like one after it (a press twice).
        if (tap.gen ? g_padSawGen[tap.key].has(tap.gen) : !missed) continue;
        if (blocked || !g_rescueKey[tap.key].load() || (isPadKey(tap.key) && !padOk)) continue;
        ++g_presses[tap.key];
        g_pressMods[tap.key] = modsFrom(FALSE);
        if (isPadKey(tap.key)) g_usingPad = true;
        if (++g_rescued <= 5)
            util::log("input: a %ld ms tap of key 0x%02X fell between two of ViceHook's key reads; the menu got it%s",
                      long(tap.up - tap.down), unsigned(tap.key), g_rescued == 5 ? " (not logged again)" : "");
    }
    g_rescue.prune(t);
}

static void updateInput(double now) {
    overlayWatch(now, isOpen());
    pollPad();
    rescueTaps();
    for (int k = 0; k < 256; ++k) {
        g_pressedNow[k] = g_presses[k] > 0;
        g_presses[k] = 0;
    }
    // 0.13.1 (#252, #260): stuck keys (above).
    const bool openNow = isOpen();
    if (openNow && !g_menuWasOpen)
        for (int vk : kMenuNavKeys)
            if (g_down[vk] && !g_pressedNow[vk]) markStale(vk, now, false);
    g_menuWasOpen = openNow;
    for (int k = 0; k < 256; ++k) {
        if (!g_keyStale[k]) continue;
        if (!g_down[k]) { g_keyStale[k] = false; continue; }
        if (!isPadKey(k) && !g_staleSaid[k] && now - g_staleAt[k] >= kStaleSay) {
            g_staleSaid[k] = true;
            std::string name = keyName(k);
            if (name.empty()) name = stuckKeyName(k);
            util::notify(i18n::tr("%s reads as held, so the menu leaves it alone. If you aren't pressing it, Windows "
                                  "missed its release: press %s and let go once.").c_str(), name.c_str(), name.c_str());
        }
    }
    auto live = [](int vk) { return !g_keyStale[vk]; };
    // The menu's pad combo (RB + d-pad left until you pick another): while its other button is held, a menu button in
    // it is the combo, not a step (RB + Left closes the menu without moving a value first).
    const int menuPad = padCombo(Hotkey::Menu);
    const WORD livePad = WORD(g_padNow & ~g_padSwallow);
    // 0.14.5: the d-pad keeps to the axis pressed first (dpad_axis.h): a thumb rolling onto Right while it holds Down
    // no longer pages the list to the bottom (or moves a slider); Left / Right on their own page as before.
    static dpad::AxisLock s_axis;
    const bool padHeld[4] = {g_down[VK_GAMEPAD_DPAD_UP] && live(VK_GAMEPAD_DPAD_UP),
                             g_down[VK_GAMEPAD_DPAD_DOWN] && live(VK_GAMEPAD_DPAD_DOWN),
                             g_down[VK_GAMEPAD_DPAD_LEFT] && live(VK_GAMEPAD_DPAD_LEFT),
                             g_down[VK_GAMEPAD_DPAD_RIGHT] && live(VK_GAMEPAD_DPAD_RIGHT)};
    s_axis.frame(padHeld);
    auto padDir = [](int vk) {
        switch (vk) {
        case VK_GAMEPAD_DPAD_UP: return int(dpad::Up);
        case VK_GAMEPAD_DPAD_DOWN: return int(dpad::Down);
        case VK_GAMEPAD_DPAD_LEFT: return int(dpad::Left);
        case VK_GAMEPAD_DPAD_RIGHT: return int(dpad::Right);
        }
        return -1;
    };
    auto navPad = [&](int vk, WORD bit) -> std::pair<bool, bool> {
        if ((menuPad & bit) && (livePad & (menuPad & ~bit))) return {false, false};
        if (!s_axis.allowed(padDir(vk))) return {false, false};
        return {g_down[vk] && live(vk), g_pressedNow[vk] && live(vk)};
    };
    auto raw = [&](int b) -> std::pair<bool, bool> {  // {held, pressed this frame}
        auto any = [&](std::initializer_list<int> vks, int padVk, WORD padBit) {
            bool h = false, p = false;
            for (int vk : vks) { h = h || (g_down[vk] && live(vk)); p = p || (g_pressedNow[vk] && live(vk)); }
            const auto pd = navPad(padVk, padBit);
            return std::make_pair(h || pd.first, p || pd.second);
        };
        switch (b) {
        case B_UP:     return any({VK_UP, VK_NUMPAD8}, VK_GAMEPAD_DPAD_UP, 0x0001);
        case B_DOWN:   return any({VK_DOWN, VK_NUMPAD2}, VK_GAMEPAD_DPAD_DOWN, 0x0002);
        case B_LEFT:   return any({VK_LEFT, VK_NUMPAD4}, VK_GAMEPAD_DPAD_LEFT, 0x0004);
        case B_RIGHT:  return any({VK_RIGHT, VK_NUMPAD6}, VK_GAMEPAD_DPAD_RIGHT, 0x0008);
        case B_SELECT: return any({VK_RETURN, VK_NUMPAD5}, VK_GAMEPAD_A, 0x1000);
        // Back: Backspace, Num 0 or - (0.11.0: builds with MFG Unlocker use Backspace for their own key).
        case B_BACK:   return any({VK_BACK, VK_NUMPAD0, VK_OEM_MINUS}, VK_GAMEPAD_B, 0x2000);
        case B_TOGGLE: {
            // The menu hotkey, or its pad combo (RB + d-pad LEFT unless you picked another; ViceMenu uses RB + d-pad right).
            const bool pad = !g_capturing && padComboHeld(menuPad);
            const bool padP = !g_capturing && comboPressed(menuPad);
            const int key = hotkey(Hotkey::Menu);
            const bool kb = !textInputActive();  // a letter or digit menu key while you type a name is text, not the menu
            return {(kb && g_down[key]) || pad, (kb && g_pressedNow[key]) || padP};
        }
        }
        return {false, false};
    };
    for (int b = 0; b < B_COUNT; ++b) {
        auto [held, pressed] = raw(b);
        BtnState& s = g_btn[b];
        if (g_btnSwallow[b]) {  // the Backspace (Enter...) that was typing: not the menu's, even held
            if (held) { s.pressed = s.fired = false; s.down = held; continue; }
            g_btnSwallow[b] = false;
        }
        s.pressed = pressed;
        s.fired = false;
        if (pressed) {
            s.downAt = now;
            s.nextAt = now + kRepeatDelay;
            s.fired = true;
        } else if (held && s.down && now >= s.nextAt) {
            bool stuck = false;  // 0.13.1: repeating for kRepeatMost: its keyboard keys aren't the menu's till let go
            if (b < B_TOGGLE && now - s.downAt > kRepeatMost)
                for (int vk : kBtnKeys[b])
                    if (vk && g_down[vk] && live(vk)) markStale(vk, now, true), stuck = true;
            if (stuck) {
                held = raw(b).first;  // a pad button held as well still counts
                s.downAt = s.nextAt = now + kRepeatDelay;
            } else {
                s.nextAt = now + ((now - s.downAt) > kFastAfter ? kRepeatFast : kRepeatRate);
                s.fired = true;  // one step per frame at most: holding never skips a row
            }
        }
        s.down = held;
    }
}

static bool anyMenuKeyHeld() {
    for (const BtnState& s : g_btn)
        if (s.down) return true;
    return false;
}

// ---------------------------------------------------------------------------------------------
//  Text entry
// ---------------------------------------------------------------------------------------------
namespace {
// 0.13.0: a caret, editing keys, held keys repeating, the keyboard layout's characters, a live mode (Search All), and
// nothing else hearing the keys while you type.
// ViceHook calls the keyboard handler once per key transition (never for Windows' auto-repeat), so a held key repeats
// here: after kRepeatDelay, every kRepeatRate (Windows' defaults are about 0.5 s and 30 a second).
constexpr double kRepeatDelayText = 0.42, kRepeatRateText = 0.033;
constexpr size_t kTextMax = 40;  // characters (not bytes) a text box takes, typed or pasted

struct TextEntry {
    bool active = false, live = false;
    bool all = false;            // Ctrl+A: everything selected (the next character, paste or delete replaces it)
    std::string prompt, value;   // value: UTF-8
    size_t caret = 0;            // byte offset, on a character boundary
    std::function<void(const std::string&)> done;  // a text box: Enter
    std::function<void(const std::string&)> onChange;  // live
    std::function<void()> onEnter, onEnd;              // live
    int repVk = 0;               // the key that repeats while held (the last one pressed), 0 none
    double repNext = 0;
    double repSince = 0;         // 0.13.1: when it was pressed (a repeat stops after kRepeatMost: a stuck key, #260)
} g_text;
// Keys held when a text box closed: kept from the game (and the key messages from the game window) until let go, so the
// Enter or Esc that closed it, or a held Backspace, doesn't reach it (Esc is the game's pause menu).
// 0.14.1 (issue #332 by XIYBHK): while any of them read as held, the whole keyboard and the pad's d-pad, A and B were kept
// from the game, with no way out: one key whose release was never seen (Vodka, typing through an IME) left the game
// without keyboard and pad until a restart. Now only keyboard keys are kept (pad buttons have g_btnSwallow; mouse buttons
// and the IME's VK_PROCESSKEY / VK_PACKET never move the menu), a key the stuck-key rules gave up on (g_keyStale) no
// longer counts, and after kTypedLingerMost whatever still reads as held is handed to those rules (the menu leaves it
// alone until it's let go, and names it after kStaleSay), so the game gets its input back.
constexpr double kTypedLingerMost = 2.0;
bool g_typedHeld[256];
bool g_typedLinger = false;
double g_typedSince = 0;  // when the text box closed
bool typedKeeps(int vk) {
    return vk > VK_XBUTTON2 && vk < 256 && !isPadKey(vk) && vk != VK_PROCESSKEY && vk != VK_PACKET && !g_keyStale[vk];
}
// Every frame while lingering, the text box closed: false once nothing kept is held (or kTypedLingerMost is up).
bool typedLingerTick(double now) {
    bool any = false;
    for (int k = 0; k < 256; ++k) {
        if (g_typedHeld[k] && (!g_down[k] || g_keyStale[k])) g_typedHeld[k] = false;
        any = any || g_typedHeld[k];
    }
    if (!any || now - g_typedSince < kTypedLingerMost) return any;
    std::string held;
    for (int k = 0; k < 256; ++k) {
        if (!g_typedHeld[k]) continue;
        g_typedHeld[k] = false;
        markStale(k, now, false);
        std::string name = keyName(k);
        if (name.empty()) name = stuckKeyName(k);
        held += util::fmt("%s%s (0x%02X)", held.empty() ? "" : ", ", name.c_str(), k);
    }
    util::log("text input: %s still read as held %.0f s after the text box closed: the game gets the keyboard and pad "
              "back, the menu leaves the key alone until it's let go (#332)", held.c_str(), kTypedLingerMost);
    return false;
}

using KeyTextFn = int (*)(DWORD, char*, int);
KeyTextFn keyTextFn() {  // ViceHook's keyToText (newer than 0.9.1; Kerosene's ViceHook has it), else null
    static const KeyTextFn fn = [] {
        HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
        return vh ? reinterpret_cast<KeyTextFn>(reinterpret_cast<void*>(GetProcAddress(vh, "keyToText"))) : nullptr;
    }();
    return fn;
}

char charFor(int vk, bool shift) {
    if (vk >= 'A' && vk <= 'Z') return shift ? char(vk) : char(vk + 32);
    if (vk >= '0' && vk <= '9' && !shift) return char(vk);
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return char('0' + vk - VK_NUMPAD0);
    switch (vk) {
    case VK_SPACE: return ' ';
    case VK_OEM_MINUS: return shift ? '_' : '-';
    case VK_SUBTRACT: return '-';
    case VK_ADD: return '+';
    case VK_MULTIPLY: return '*';
    case VK_DIVIDE: return '/';
    case VK_OEM_PERIOD: case VK_DECIMAL: return shift ? '>' : '.';
    case VK_OEM_COMMA: return shift ? '<' : ',';
    case VK_OEM_PLUS: return shift ? '+' : '=';
    case VK_OEM_2: return shift ? '?' : '/';
    case VK_OEM_1: return shift ? ':' : ';';
    case VK_OEM_7: return shift ? '"' : '\'';
    case VK_OEM_4: return shift ? '{' : '[';
    case VK_OEM_6: return shift ? '}' : ']';
    case '1': return '!';
    case '2': return '@';
    case '3': return '#';
    case '4': return '$';
    case '5': return '%';
    case '7': return '&';
    case '8': return '*';
    case '9': return '(';
    case '0': return ')';
    }
    return 0;
}

// UTF-8 steps: the start of the character before / after byte i.
size_t cpPrev(const std::string& s, size_t i) {
    if (i == 0) return 0;
    --i;
    while (i > 0 && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) --i;
    return i;
}
size_t cpNext(const std::string& s, size_t i) {
    if (i >= s.size()) return s.size();
    ++i;
    while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80) ++i;
    return i;
}
size_t cpCount(const std::string& s) {
    size_t n = 0;
    for (unsigned char c : s) n += (c & 0xC0) != 0x80;
    return n;
}
bool wordChar(const std::string& s, size_t i) {  // letters, digits, _ and anything not ASCII are a word's
    const unsigned char c = static_cast<unsigned char>(s[i]);
    return c >= 0x80 || std::isalnum(c) || c == '_';
}
// Ctrl+Left / Ctrl+Backspace: back over spaces and punctuation, then over the word.
size_t wordLeft(const std::string& s, size_t i) {
    while (i > 0 && !wordChar(s, cpPrev(s, i))) i = cpPrev(s, i);
    while (i > 0 && wordChar(s, cpPrev(s, i))) i = cpPrev(s, i);
    return i;
}
size_t wordRight(const std::string& s, size_t i) {
    while (i < s.size() && wordChar(s, i)) i = cpNext(s, i);
    while (i < s.size() && !wordChar(s, i)) i = cpNext(s, i);
    return i;
}

// The clipboard's text for a text box: its first line (tabs as spaces, other control characters left out), spaces at
// the ends trimmed. Empty when the clipboard has no text.
std::string clipboardLine() {
    std::string out;
#ifdef _WIN32
    if (!OpenClipboard(nullptr)) return out;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h))) {
            std::wstring line;
            for (size_t i = 0; w[i] && w[i] != L'\r' && w[i] != L'\n' && i < 4096; ++i)
                if (w[i] == L'\t') line += L' ';
                else if (w[i] >= 32 && w[i] != 127) line += w[i];
            out = util::toUtf8(line);
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
#endif
    return util::trim(out);
}
void clipboardSet(const std::string& text) {
#ifdef _WIN32
    if (text.empty() || !OpenClipboard(nullptr)) return;
    EmptyClipboard();
    const std::wstring w = util::toWide(text);
    if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, (w.size() + 1) * sizeof(wchar_t))) {
        if (void* p = GlobalLock(g)) {
            memcpy(p, w.c_str(), (w.size() + 1) * sizeof(wchar_t));
            GlobalUnlock(g);
            if (!SetClipboardData(CF_UNICODETEXT, g)) GlobalFree(g);
        } else {
            GlobalFree(g);
        }
    }
    CloseClipboard();
#endif
}

// Puts text in at the caret (in place of everything after Ctrl+A), as much as fits in kTextMax characters.
bool insertText(std::string t, bool sayCut) {
    if (g_text.all) {
        g_text.value.clear();
        g_text.caret = 0;
        g_text.all = false;
    }
    const size_t have = cpCount(g_text.value), room = have < kTextMax ? kTextMax - have : 0;
    if (cpCount(t) > room) {
        size_t cut = 0;
        for (size_t k = 0; k < room; ++k) cut = cpNext(t, cut);
        t.resize(cut);
        if (sayCut) util::notify("Text cut to %d characters", int(kTextMax));
    }
    if (t.empty()) return false;
    g_text.value.insert(g_text.caret, t);
    g_text.caret += t.size();
    return true;
}
bool eraseRange(size_t from, size_t to) {
    if (from >= to || to > g_text.value.size()) return false;
    g_text.value.erase(from, to - from);
    g_text.caret = from;
    return true;
}
bool clearAll() {
    g_text.all = false;
    if (g_text.value.empty()) return false;
    g_text.value.clear();
    g_text.caret = 0;
    return true;
}

// Ends the typing (no callback here): what's held now is kept from the game until it's let go.
void endTyping() {
    g_text.active = false;
    g_text.live = false;
    g_text.repVk = 0;
    for (int k = 0; k < 256; ++k) g_typedHeld[k] = g_down[k] && typedKeeps(k);
    for (int b = 0; b < B_COUNT; ++b) g_btnSwallow[b] = g_btn[b].down;
    g_typedLinger = true;
    g_typedSince = util::now();
}

// The keys that repeat while held: not Enter or Esc, the modifiers, pad buttons, or the Ctrl shortcuts but Backspace /
// Delete / the arrows.
bool repeatable(int vk, bool ctrl) {
    if (vk == VK_RETURN || vk == VK_ESCAPE || vk == VK_TAB || isModifier(vk) || isPadKey(vk)) return false;
    if (ctrl) return vk == VK_BACK || vk == VK_DELETE || vk == VK_LEFT || vk == VK_RIGHT;
    return true;
}

enum class KeyResult { None, Changed, Done, Cancel, Leave };

// One key (a press, or a repeat of the held one) in the text box.
KeyResult textKey(int vk, bool repeat, bool shift, bool ctrl, bool alt) {
    std::string& v = g_text.value;
    size_t& c = g_text.caret;
    if (c > v.size()) c = v.size();
    if (vk == VK_RETURN || vk == VK_GAMEPAD_A) return KeyResult::Done;
    if (vk == VK_ESCAPE || vk == VK_GAMEPAD_B) return KeyResult::Cancel;
    switch (vk) {
    case VK_BACK:
        if (g_text.all) return clearAll() ? KeyResult::Changed : KeyResult::None;
        if (v.empty() || c == 0) return g_text.live && v.empty() && !repeat ? KeyResult::Leave : KeyResult::None;
        return eraseRange(ctrl ? wordLeft(v, c) : cpPrev(v, c), c) ? KeyResult::Changed : KeyResult::None;
    case VK_DELETE:
        if (g_text.all) return clearAll() ? KeyResult::Changed : KeyResult::None;
        return eraseRange(c, ctrl ? wordRight(v, c) : cpNext(v, c)) ? KeyResult::Changed : KeyResult::None;
    case VK_LEFT:
        if (g_text.all) { g_text.all = false; c = 0; return KeyResult::None; }
        c = ctrl ? wordLeft(v, c) : cpPrev(v, c);
        return KeyResult::None;
    case VK_RIGHT:
        if (g_text.all) { g_text.all = false; c = v.size(); return KeyResult::None; }
        c = ctrl ? wordRight(v, c) : cpNext(v, c);
        return KeyResult::None;
    case VK_HOME: g_text.all = false; c = 0; return KeyResult::None;
    case VK_END: g_text.all = false; c = v.size(); return KeyResult::None;
    case VK_UP: case VK_DOWN: case VK_PRIOR: case VK_NEXT:
        return KeyResult::None;  // live: they move through the page (tick); a text box: nothing
    default: break;
    }
    if (isPadKey(vk) || isModifier(vk)) return KeyResult::None;
    if (ctrl && !alt) {  // shortcuts (Ctrl+Alt is AltGr: a character on many layouts)
        switch (vk) {
        case 'A': g_text.all = !v.empty(); return KeyResult::None;
        case 'C': clipboardSet(v); return KeyResult::None;
        case 'X': clipboardSet(v); return clearAll() ? KeyResult::Changed : KeyResult::None;
        case 'V': return insertText(clipboardLine(), true) ? KeyResult::Changed : KeyResult::None;
        default: return KeyResult::None;  // other Ctrl+letters type nothing (Ctrl+A isn't an "a")
        }
    }
    std::string t;
    if (KeyTextFn fn = keyTextFn()) {
        char buf[16] = {};
        const int n = fn(DWORD(vk), buf, int(sizeof buf));
        if (n > 0 && n < int(sizeof buf)) t.assign(buf, size_t(n));
        for (unsigned char ch : t)
            if (ch < 0x20 || ch == 0x7F) { t.clear(); break; }  // a control character: not text
    } else if (const char ch = charFor(vk, shift)) {
        t.assign(1, ch);
    }
    if (t.empty()) return KeyResult::None;
    return insertText(t, false) ? KeyResult::Changed : KeyResult::None;
}

// A frame of typing: every key pressed since the last frame, then the held key's repeats.
void textInputFrame(double now) {
    if (!g_text.active) return;
    const bool shift = g_down[VK_SHIFT] || g_down[VK_LSHIFT] || g_down[VK_RSHIFT];
    const bool ctrl = g_down[VK_CONTROL] || g_down[VK_LCONTROL] || g_down[VK_RCONTROL];
    const bool alt = g_down[VK_MENU] || g_down[VK_LMENU] || g_down[VK_RMENU];
    bool changed = false;
    KeyResult end = KeyResult::None;
    auto handle = [&](int vk, bool repeat) {
        const KeyResult r = textKey(vk, repeat, shift, ctrl, alt);
        if (r == KeyResult::Changed) changed = true;
        else if (r != KeyResult::None) end = r;
    };
    for (int vk = 1; vk < 256 && end == KeyResult::None; ++vk) {
        if (!g_pressedNow[vk]) continue;
        handle(vk, false);
        if (repeatable(vk, ctrl)) {
            g_text.repVk = vk;
            g_text.repNext = now + kRepeatDelayText;
            g_text.repSince = now;
        }
    }
    // The held key repeats (one that was let go stops; a press of it this frame has just been handled).
    const int rv = g_text.repVk;
    if (end == KeyResult::None && rv) {
        if (!g_down[rv] || !repeatable(rv, ctrl) || g_keyStale[rv]) {
            g_text.repVk = 0;
        } else if (now - g_text.repSince > kRepeatMost) {
            markStale(rv, now, true);  // 0.13.1: no key is held to type for this long (#260)
            g_text.repVk = 0;
        } else if (!g_pressedNow[rv]) {
            if (g_text.repNext < now - 0.25) g_text.repNext = now;  // a long frame: no burst
            for (int k = 0; k < 3 && now >= g_text.repNext && end == KeyResult::None; ++k) {
                handle(rv, true);
                g_text.repNext += kRepeatRateText;
            }
        }
    }
    if (changed && g_text.live && g_text.onChange) {
        auto cb = g_text.onChange;  // a copy: it may start another text box
        cb(g_text.value);
    }
    if (end == KeyResult::None) return;
    if (g_text.live) {
        auto cb = end == KeyResult::Done ? g_text.onEnter : g_text.onEnd;
        endTyping();
        if (cb) cb();
        return;
    }
    if (end == KeyResult::Done) {
        std::string v = util::trim(g_text.value);
        auto cb = std::move(g_text.done);
        endTyping();
        if (cb) cb(v);
    } else if (end == KeyResult::Cancel) {
        endTyping();
    }
}

// ---- the game window's key messages, while typing ------------------------------------------------------------------
// The game gets no key while you type (pads::block, every way it reads the keyboard). Another mod that reads the key
// messages of the game window itself, as overlay menus do (MFG Unlocker's Backspace), still got them. While a text box is
// open a forwarder in front of the window's procedure keeps the keyboard messages (key presses, characters, keyboard raw
// input) from everything behind it, and afterwards the releases of the keys it kept. A release of a key pressed before
// the typing passes, so nothing sticks. As the Spooner's forwarder: a few bytes of code in memory of its own, never
// freed, that call guardProc while it's set and otherwise pass every message straight on; DllMain's detach clears it.
#if defined(_WIN32) && defined(_MSC_VER)
std::atomic<int> g_guardMode{0};     // 0 off, 1 typing: keep the keys, 2 typing ended: only the releases of kept keys
std::atomic<bool> g_guardAte[256];   // keys whose press message was kept (their release and repeats are kept too)
std::atomic<bool> g_guardAteRaw[256];  // the same for keyboard raw input (a window may get only that)
menupress::Keeper g_menuPresses;       // 0.15.5 (#574): the open menu's presses in a native build, whatever the mode
struct GuardFwd {
    volatile uint64_t fn;     // guardProc, or 0
    uint64_t orig;            // the procedure it was put in front of
    uint64_t callWindowProc;  // user32!CallWindowProcW
    uint64_t top;             // 0.15.0 (#385): the message being handed on (window_chain.h)
    uint8_t code[64];
};
std::vector<std::pair<HWND, GuardFwd*>> g_guards;
const wchar_t kGuardProp[] = L"Aerosine.TextGuard.WndProcForwarder.1";

GuardFwd* guardOf(HWND h) {
    for (auto& g : g_guards) if (g.first == h) return g.second;
    return nullptr;
}
// The window's thread (not the script thread): only the atomics and the window's own property are read here.
LRESULT CALLBACK guardProc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    GuardFwd* f = static_cast<GuardFwd*>(GetPropW(h, kGuardProp));
    const int mode = g_guardMode.load(std::memory_order_relaxed);
    const int vk = int(wp & 0xFF);
    switch (m) {  // 0.14.2 (#335): every key's press and release noted first, in every mode (noteWindowKey)
    case WM_KEYDOWN: case WM_SYSKEYDOWN: case WM_KEYUP: case WM_SYSKEYUP:
        g_legacyKeys = true;
        noteWindowKey(vk, m == WM_KEYDOWN || m == WM_SYSKEYDOWN, uint32_t(GetMessageTime()));
        break;
    case WM_KILLFOCUS:
        forgetWindowKeys();
        g_menuPresses.clear();
        break;
    case WM_INPUT:
        if (!g_legacyKeys.load(std::memory_order_relaxed)) {  // a window with raw input only (no WM_KEYDOWN)
            RAWINPUTHEADER hd;
            UINT hs = sizeof hd;
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_HEADER, &hd, &hs, sizeof(RAWINPUTHEADER)) != UINT(-1) &&
                hd.dwType == RIM_TYPEKEYBOARD) {
                RAWINPUT ri;
                UINT size = sizeof ri;
                if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) != UINT(-1))
                    noteWindowKey(ri.data.keyboard.VKey & 0xFF, (ri.data.keyboard.Flags & RI_KEY_BREAK) == 0,
                                  uint32_t(GetMessageTime()));
            }
        }
        break;
    default: break;
    }
    switch (m) {
    case WM_KEYDOWN: case WM_SYSKEYDOWN:
        if (m == WM_SYSKEYDOWN && wp == VK_F4) break;  // Alt+F4 still closes the game
        if (mode == 1) { g_guardAte[vk] = true; return 0; }
        if (mode == 2 && g_guardAte[vk].load()) return 0;  // a kept key's auto-repeat
        // The menu still gets it: ViceHook asks Windows for the keys, and noteWindowKey has seen it above.
        if (g_menuPresses.keyDown(vk, (lp & (1 << 30)) != 0, (lp & (1 << 29)) != 0, pads::pressWanted(vk))) return 0;
        break;
    case WM_KEYUP: case WM_SYSKEYUP: {
        const bool typed = g_guardAte[vk].exchange(false), menu = g_menuPresses.keyUp(vk);  // a key can be both
        if (typed || menu) return 0;
        break;
    }
    case WM_CHAR: case WM_SYSCHAR: case WM_DEADCHAR: case WM_SYSDEADCHAR: case WM_UNICHAR:
        if (mode != 0) return 0;
        break;
    case WM_INPUT:
        if (mode != 0) {
            RAWINPUT ri;
            UINT size = sizeof ri;
            if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) != UINT(-1) &&
                ri.header.dwType == RIM_TYPEKEYBOARD) {
                const int rvk = ri.data.keyboard.VKey & 0xFF;
                const bool up = (ri.data.keyboard.Flags & RI_KEY_BREAK) != 0;
                // A press while typing, a kept key's repeat and its release: to Windows only (it frees the input).
                bool keep = false;
                if (up) keep = g_guardAteRaw[rvk].exchange(false);
                else if (mode == 1) keep = true, g_guardAteRaw[rvk] = true;
                else keep = g_guardAteRaw[rvk].load();
                if (keep) return DefWindowProcW(h, m, wp, lp);
            }
        }
        break;
    default: break;
    }
    return f ? winchain::pass(f->orig, f->top, h, m, wp, lp) : DefWindowProcW(h, m, wp, lp);
}
void guardPut64(uint8_t*& p, uint64_t v) { memcpy(p, &v, 8); p += 8; }
void guardPut(uint8_t*& p, std::initializer_list<uint8_t> b) { for (uint8_t x : b) *p++ = x; }
GuardFwd* makeGuard() {
    auto* f = static_cast<GuardFwd*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!f) return nullptr;
    f->fn = 0;
    f->callWindowProc = reinterpret_cast<uint64_t>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "CallWindowProcW"));
    uint8_t* p = f->code;
    guardPut(p, {0x48, 0xA1}); guardPut64(p, reinterpret_cast<uint64_t>(&f->fn));             // mov rax, [fn]
    guardPut(p, {0x48, 0x85, 0xC0});                                                     // test rax, rax
    guardPut(p, {0x74, 0x02});                                                           // jz +2
    guardPut(p, {0xFF, 0xE0});                                                           // jmp rax (same arguments)
    guardPut(p, {0x48, 0x83, 0xEC, 0x38});                                               // sub rsp, 38h
    guardPut(p, {0x4C, 0x89, 0x4C, 0x24, 0x20});                                         // mov [rsp+20h], r9 (lParam, 5th)
    guardPut(p, {0x4D, 0x89, 0xC1});                                                     // mov r9, r8 (wParam)
    guardPut(p, {0x49, 0x89, 0xD0});                                                     // mov r8, rdx (message)
    guardPut(p, {0x48, 0x89, 0xCA});                                                     // mov rdx, rcx (window)
    guardPut(p, {0x48, 0xA1}); guardPut64(p, reinterpret_cast<uint64_t>(&f->orig));           // mov rax, [orig]
    guardPut(p, {0x48, 0x89, 0xC1});                                                     // mov rcx, rax
    guardPut(p, {0x48, 0xA1}); guardPut64(p, reinterpret_cast<uint64_t>(&f->callWindowProc)); // mov rax, [CallWindowProcW]
    guardPut(p, {0xFF, 0xD0});                                                           // call rax
    guardPut(p, {0x48, 0x83, 0xC4, 0x38});                                               // add rsp, 38h
    guardPut(p, {0xC3});                                                                 // ret
    FlushInstructionCache(GetCurrentProcess(), f, 4096);
    return f;
}
// The window the keys go to: the focused window of the game's window in front (this process only).
HWND keyWindow() {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    const DWORD tid = fg ? GetWindowThreadProcessId(fg, &pid) : 0;
    if (!fg || pid != GetCurrentProcessId()) return nullptr;
    GUITHREADINFO gi{};
    gi.cbSize = sizeof gi;
    if (GetGUIThreadInfo(tid, &gi) && gi.hwndFocus) {
        DWORD fp = 0;
        GetWindowThreadProcessId(gi.hwndFocus, &fp);
        if (fp == GetCurrentProcessId()) return gi.hwndFocus;
    }
    return fg;
}
// Whose code an address is in, for the log: the module's file name.
std::string moduleAt(uint64_t a) {
    HMODULE mod = nullptr;
    char path[MAX_PATH] = "";
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCSTR>(a), &mod) || !GetModuleFileNameA(mod, path, MAX_PATH))
        return "an unknown module";
    const char* name = strrchr(path, '\\');
    return name ? name + 1 : path;
}
void guardAttach(HWND w) {
    if (!w || guardOf(w)) return;
    GuardFwd* f = static_cast<GuardFwd*>(GetPropW(w, kGuardProp));  // a forwarder from an earlier load
    if (!f) {
        f = makeGuard();
        if (!f || !f->callWindowProc) return;
        // 0.15.0: known before Kerosene's goes in, so a message in between still reaches the game (as the Spooner's)
        f->orig = static_cast<uint64_t>(GetWindowLongPtrW(w, GWLP_WNDPROC));
        if (!f->orig) return;
        const LONG_PTR was = SetWindowLongPtrW(w, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(f->code));
        if (!was) return;  // the code page stays unused: harmless
        f->orig = static_cast<uint64_t>(was);
        SetPropW(w, kGuardProp, f);
        util::log("input: key messages of window %p seen by Aerosine (the menu's quick taps; kept from the game and other "
                  "mods only while typing%s), in front of %s's", (void*)w, pads::keepsPresses() ? ", and the open menu's own keys" : "",
                  moduleAt(f->orig).c_str());
    }
    g_guards.push_back({w, f});
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&f->fn), reinterpret_cast<LONG64>(&guardProc));
}
// Every frame: typing (keep the keys), or not (only the releases of kept keys, until they're all let go).
void typingGuard(bool typing) {
    if (const uint64_t with = winchain::g_circleWith.exchange(0))
        util::log("input: %s put its window procedure in front of Aerosine's again, and the game window's messages went "
                  "round between the two (#385): Aerosine hands them to the game's own from now on", moduleAt(with).c_str());
    // 0.14.2 (#335): on the game's window from the start (not only once a text box was used), so its key messages give
    // the menu the taps ViceHook's once-a-frame read missed; once a second while the game is in front.
    static DWORD s_attachAt = 0;
    // 0.15.0 (#385): not with tap_rescue=0, which is as before 0.14.2, but where the menu's presses are kept (#574).
    if (!typing && (tapRescueOn() || pads::keepsPresses()) && GetTickCount() - s_attachAt >= 1000) {
        s_attachAt = GetTickCount();
        guardAttach(keyWindow());
    }
    if (typing) {
        guardAttach(keyWindow());
        g_guardMode = 1;
        return;
    }
    if (g_guardMode.load() == 0) return;
    for (int k = 0; k < 256; ++k)  // a key let go whose release message never came (the game lost the focus)
        if (!g_down[k] && (g_guardAte[k].load() || g_guardAteRaw[k].load())) g_guardAte[k] = false, g_guardAteRaw[k] = false;
    bool any = false;
    for (int k = 0; k < 256 && !any; ++k) any = g_guardAte[k].load() || g_guardAteRaw[k].load();
    g_guardMode = any ? 2 : 0;
}
void guardShutdown() {
    g_guardMode = 0;
    for (auto& g : g_guards) InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&g.second->fn), 0);
    g_guards.clear();
}
#else
void typingGuard(bool) {}
void guardShutdown() {}
#endif
}  // namespace

void textInput(const std::string& prompt, const std::string& initial, std::function<void(const std::string&)> done) {
    g_text = TextEntry{};
    g_text.active = true;
    g_text.prompt = i18n::tr(prompt);
    g_text.value = initial;
    g_text.caret = initial.size();
    g_text.done = std::move(done);
}
void textInputLive(const std::string& initial, std::function<void(const std::string&)> onChange, std::function<void()> onEnter,
                   std::function<void()> onEnd) {
    g_text = TextEntry{};
    g_text.active = g_text.live = true;
    g_text.value = initial;
    g_text.caret = initial.size();
    g_text.onChange = std::move(onChange);
    g_text.onEnter = std::move(onEnter);
    g_text.onEnd = std::move(onEnd);
}
bool textInputActive() { return g_text.active; }
std::string testTextValue() { return g_text.value; }
bool textInputLiveActive() { return g_text.active && g_text.live; }
void textInputStop() { if (g_text.active) endTyping(); }
void shutdownInput() {
    guardShutdown();
    padTapStop();
}

// ---------------------------------------------------------------------------------------------
//  Drawing primitives
// ---------------------------------------------------------------------------------------------
namespace {
float g_winW = 1920.f, g_winH = 1080.f, g_alpha = 1.f;
float g_menuBottom = 0.f;  // where the open menu ends on screen (0.13.1: notifications keep clear of it)

// The size ViceHook draws at (0.13.1): its overlay paints over the game's own window, the largest visible window of
// the process that isn't a console or the overlay (ViceHook's findGameWindow). Before, this read whichever window of
// the game was in front, so with ViceHook's console or a dialog in front the menu's pixel snapping was off and its
// colour bands showed seams (the banner looked striped and see-through until the game was in front again).
HWND gameWindow() {
    static HWND s_game = nullptr;
    static int s_check = 0;
    if (s_game && IsWindow(s_game) && IsWindowVisible(s_game) && ++s_check < 20) return s_game;  // re-found every 10 s
    s_check = 0;
    struct Best { HWND hwnd; long area; } best{nullptr, 0};
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
        wchar_t cls[64] = {};
        GetClassNameW(h, cls, 64);
        if (wcscmp(cls, L"ConsoleWindowClass") == 0 || wcscmp(cls, L"ViceHookOverlay") == 0) return TRUE;
        RECT r{};
        GetClientRect(h, &r);
        const long area = long(r.right - r.left) * long(r.bottom - r.top);
        Best* b = reinterpret_cast<Best*>(lp);
        if (area > b->area) *b = {h, area};
        return TRUE;
    }, reinterpret_cast<LPARAM>(&best));
    if (best.hwnd) return s_game = best.hwnd;
    HWND fg = GetForegroundWindow();  // none found (never seen): the game's window in front, as before
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return s_game = (fg && pid == GetCurrentProcessId()) ? fg : nullptr;
}
void updateWindowMetrics() {
    HWND game = gameWindow();
    RECT rc;
    if (game && GetClientRect(game, &rc)) {
        float w = float(rc.right - rc.left), h = float(rc.bottom - rc.top);
        if (w > 64.f && h > 64.f) { g_winW = w; g_winH = h; }  // a minimized window (0 x 0) keeps the last size
    }
}
uint32_t Faded(uint32_t c) {
    uint32_t a = uint32_t(float(c & 0xFFu) * g_alpha + 0.5f);
    return (c & 0xFFFFFF00u) | std::min(a, 255u);
}
float SnapX(float x) { return std::round(x * g_winW) / g_winW; }
float SnapY(float y) { return std::round(y * g_winH) / g_winH; }
}  // namespace

float PX(float px) { return px / g_winW; }
float PY(float py) { return py / g_winH; }
float winAspect() { return g_winW / g_winH; }

namespace {
bool g_drew = false;  // rect or text drew this frame (wine::frame: Gamescope, #38)
}
void noteDrew() { g_drew = true; }
bool takeDrew() {
    const bool d = g_drew;
    g_drew = false;
    return d;
}

// ---- Shapes for the style engine (0.13.5) -----------------------------------------------------------------------------
// Rounded boxes are polygons (ViceHook's drawPoly: 3 to 64 points), built in window pixels with their straight edges on
// whole pixels, so a rounded part meets a square one without a seam. Pictures in rounded boxes, or cut to their box
// (cover, tile), go through ViceHook's mask. Both calls are looked up in ViceHook.dll; without them (a ViceHook older than
// 0.11.0) boxes are square and pictures stretched, and ViceHook.log says so once.
namespace {
struct ShapeCalls {
    void (*poly)(const float*, int, uint32_t) = nullptr;
    void (*maskOn)(const uint8_t*, int, int) = nullptr;
    void (*maskOff)() = nullptr;
    double tried = -1e9;
    bool saidPoly = false, saidMask = false;
} g_sh;
void resolveShapes() {
    if (g_sh.poly && g_sh.maskOn && g_sh.maskOff) return;
    const double now = util::now();
    if (now - g_sh.tried < 5.0 && now >= g_sh.tried) return;
    g_sh.tried = now;
    HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    if (!m) return;
    auto find = [&](const char* name, auto& out) {
        if (!out) out = reinterpret_cast<std::remove_reference_t<decltype(out)>>(reinterpret_cast<void*>(GetProcAddress(m, name)));
    };
    find("drawPoly", g_sh.poly);
    find("beginMask", g_sh.maskOn);
    find("endMask", g_sh.maskOff);
}
bool havePoly() {
    resolveShapes();
    if (!g_sh.poly && !g_sh.saidPoly) {
        g_sh.saidPoly = true;
        util::log("theme: this ViceHook.dll has no drawPoly (ViceHook 0.11.0 and later have it): rounded corners are drawn square");
    }
    return g_sh.poly != nullptr;
}
bool haveMask() {
    resolveShapes();
    if (!(g_sh.maskOn && g_sh.maskOff) && !g_sh.saidMask) {
        g_sh.saidMask = true;
        util::log("theme: this ViceHook.dll has no beginMask (ViceHook 0.11.0 and later have it): pictures are stretched to their box");
    }
    return g_sh.maskOn && g_sh.maskOff;
}

// A box in window pixels with its corners' radii, top left clockwise.
struct RBox {
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float r[4] = {0, 0, 0, 0};
    bool rounded() const { return r[0] > 0.f || r[1] > 0.f || r[2] > 0.f || r[3] > 0.f; }
    bool same(const RBox& o) const {
        return x0 == o.x0 && y0 == o.y0 && x1 == o.x1 && y1 == o.y1 && r[0] == o.r[0] && r[1] == o.r[1] && r[2] == o.r[2] && r[3] == o.r[3];
    }
};
// Radii too big for the box shrink together, as CSS does (999 makes a pill).
void fitRadii(RBox& b) {
    const float w = b.x1 - b.x0, h = b.y1 - b.y0;
    float k = 1.f;
    auto limit = [&](float side, float p, float q) { if (p + q > side && p + q > 0.f) k = std::min(k, std::max(0.f, side) / (p + q)); };
    limit(w, b.r[0], b.r[1]), limit(w, b.r[3], b.r[2]), limit(h, b.r[0], b.r[3]), limit(h, b.r[1], b.r[2]);
    for (float& r : b.r) r = std::max(0.f, r * k);
}
// Points on a quarter circle of radius r: an error under a quarter of a pixel, 2 to 13 steps.
int arcSteps(float r) {
    if (r < 0.5f) return 0;
    const float step = 2.f * std::acos(std::max(0.f, 1.f - 0.25f / r));
    return std::max(2, std::min(13, int(std::ceil(1.5707964f / std::max(step, 0.01f)))));
}
// Corner c's arc, clockwise on screen (top left: from the left edge to the top edge), or the other way round.
void cornerArc(const RBox& b, int c, bool reverse, std::vector<float>& out) {
    const float r = b.r[c];
    const float cx = (c == 0 || c == 3) ? b.x0 + r : b.x1 - r, cy = (c < 2) ? b.y0 + r : b.y1 - r;
    const int n = arcSteps(r);
    if (n == 0) {
        out.push_back(c == 0 || c == 3 ? b.x0 : b.x1);
        out.push_back(c < 2 ? b.y0 : b.y1);
        return;
    }
    const float a0 = 3.14159265f * (1.f + 0.5f * float(c));
    for (int i = 0; i <= n; ++i) {
        const float a = a0 + 1.5707964f * float(reverse ? n - i : i) / float(n);
        out.push_back(cx + r * std::cos(a));
        out.push_back(cy + r * std::sin(a));
    }
}
std::vector<float> outline(const RBox& b) {
    std::vector<float> p;
    p.reserve(112);
    for (int c = 0; c < 4; ++c) cornerArc(b, c, false, p);
    return p;
}
// A convex polygon cut to an axis-aligned box (Sutherland-Hodgman against its four sides).
std::vector<float> clipToBox(const std::vector<float>& poly, float x0, float y0, float x1, float y1) {
    std::vector<float> cur = poly, next;
    auto side = [&](int axis, float v, bool keepAbove) {
        next.clear();
        const size_t n = cur.size() / 2;
        for (size_t i = 0; i < n; ++i) {
            const float ax = cur[i * 2], ay = cur[i * 2 + 1], bx = cur[(i + 1) % n * 2], by = cur[(i + 1) % n * 2 + 1];
            const float ka = axis ? ay : ax, kb = axis ? by : bx;
            const bool ina = keepAbove ? ka >= v : ka <= v, inb = keepAbove ? kb >= v : kb <= v;
            if (ina) next.push_back(ax), next.push_back(ay);
            if (ina != inb) {
                const float t = (v - ka) / (kb - ka);
                next.push_back(ax + (bx - ax) * t);
                next.push_back(ay + (by - ay) * t);
            }
        }
        cur.swap(next);
    };
    side(0, x0, true), side(0, x1, false), side(1, y0, true), side(1, y1, false);
    return cur;
}
// A polygon in window pixels, colour already faded. More than 64 points (never from the shapes here) becomes a fan.
void polyPx(const std::vector<float>& px, uint32_t c) {
    const int n = int(px.size() / 2);
    if (n < 3 || (c & 0xFFu) == 0 || !g_sh.poly) return;
    g_drew = true;
    std::vector<float> f(px.size());
    for (size_t i = 0; i < px.size(); i += 2) f[i] = px[i] / g_winW, f[i + 1] = px[i + 1] / g_winH;
    if (n <= 64) { g_sh.poly(f.data(), n, c); return; }
    for (int s = 1; s + 1 < n; s += 62) {
        const int m = std::min(63, n - s);
        std::vector<float> piece{f[0], f[1]};
        piece.insert(piece.end(), f.begin() + s * 2, f.begin() + (s + m) * 2);
        g_sh.poly(piece.data(), int(piece.size() / 2), c);
    }
}

// The menu's rounded outline while its column is drawn (menu_radius, corner_radius): every rect() that reaches into a
// rounded corner is cut to it, so bars, lines and stripes follow the corner without knowing about it.
struct MenuClip {
    bool on = false;
    RBox box;
    std::vector<float> shape;
} g_clip;
bool inCorners(const RBox& m, float x0, float y0, float x1, float y1) {
    for (int c = 0; c < 4; ++c) {
        const float r = m.r[c];
        if (r <= 0.f) continue;
        const float zx0 = (c == 0 || c == 3) ? m.x0 : m.x1 - r, zy0 = c < 2 ? m.y0 : m.y1 - r;
        if (x0 < zx0 + r && x1 > zx0 && y0 < zy0 + r && y1 > zy0) return true;
    }
    return false;
}
// A rect (window pixels, faded colour) under the menu's clip: true when drawn here (as the part inside the outline).
bool clippedRect(float x0, float y0, float x1, float y1, uint32_t c) {
    if (!inCorners(g_clip.box, x0, y0, x1, y1) || !havePoly()) return false;
    polyPx(clipToBox(g_clip.shape, x0, y0, x1, y1), c);
    return true;
}
}  // namespace

void rect(float x, float y, float w, float h, uint32_t c) {
    c = Faded(c);
    if ((c & 0xFFu) == 0) return;
    g_drew = true;
    float x0 = SnapX(x), y0 = SnapY(y), x1 = SnapX(x + w), y1 = SnapY(y + h);
    if (x1 <= x0) x1 = x0 + PX(1);
    if (y1 <= y0) y1 = y0 + PY(1);
    if (g_clip.on && clippedRect(std::round(x0 * g_winW), std::round(y0 * g_winH), std::round(x1 * g_winW), std::round(y1 * g_winH), c)) return;
    drawRect(x0, y0, x1 - x0, y1 - y0, c);
}

void text(const std::string& s, float x, float cy, float size, uint32_t c, int align) {
    c = Faded(c);
    if ((c & 0xFFu) == 0 || s.empty()) return;
    g_drew = true;
    // 0.13.5: in the part's font (TextScope), where ViceHook has drawTextFont
    if (g_font > 0 && size_t(g_font) < g_fonts.size() && g_fonts[size_t(g_font)].vh > 0) {
        resolveText();
        const FontSlot& f = g_fonts[size_t(g_font)];
        if (g_vt.textFont) {
            g_vt.textFont(s.c_str(), x, cy + g_textDy - size * (f.cap - settings.textNudge), size, c, align, f.vh);
            return;
        }
    }
    drawText(s.c_str(), x, cy + g_textDy - size * (th::CapCentre - settings.textNudge), size, c, align);
}

namespace {
void textShadow(const std::string& s, float x, float cy, float size, uint32_t c, int align) {
    text(s, x + PX(1), cy + PY(1), size, th::Shadow, align);
    text(s, x, cy, size, c, align);
}
// Bands a gradient needs: one per ~3 levels of the largest channel change (a flat colour is one rect).
int gradSteps(uint32_t a, uint32_t b, int px, int cap) {
    int d = 0;
    for (int sh = 0; sh < 32; sh += 8) d = std::max(d, std::abs(int((a >> sh) & 0xFF) - int((b >> sh) & 0xFF)));
    return std::max(1, std::min({px, cap, (d + 2) / 3}));
}
void vgrad(float x, float y, float w, float h, uint32_t top, uint32_t bot) {
    int p0 = int(std::round(y * g_winH)), p1 = int(std::round((y + h) * g_winH));
    int rows = std::max(1, p1 - p0), steps = gradSteps(top, bot, rows, 32);
    const bool solid = (Faded(top) & 0xFFu) == 0xFFu && (Faded(bot) & 0xFFu) == 0xFFu;
    for (int i = 0; i < steps; ++i) {
        int a = p0 + rows * i / steps, b = p0 + rows * (i + 1) / steps;
        // Each band but the last reaches one pixel into the next when both are opaque: their shared edge then never
        // shows the game through it (Direct2D smooths an edge that isn't on a whole pixel, as when the window's
        // size changed a moment ago or a scaler draws the game bigger).
        const int over = (i + 1 < steps && solid) ? 1 : 0;
        rect(x, a / g_winH, w, (b - a + over) / g_winH, LerpColor(top, bot, (i + 0.5f) / steps));
    }
}
void hgrad(float x, float y, float w, float h, uint32_t l, uint32_t r) {
    int p0 = int(std::round(x * g_winW)), p1 = int(std::round((x + w) * g_winW));
    int cols = std::max(1, p1 - p0), steps = gradSteps(l, r, cols, 40);
    const bool solid = (Faded(l) & 0xFFu) == 0xFFu && (Faded(r) & 0xFFu) == 0xFFu;
    for (int i = 0; i < steps; ++i) {
        int a = p0 + cols * i / steps, b = p0 + cols * (i + 1) / steps;
        const int over = (i + 1 < steps && solid) ? 1 : 0;  // as vgrad: no seam between bands
        rect(a / g_winW, y, (b - a + over) / g_winW, h, LerpColor(l, r, (i + 0.5f) / steps));
    }
}

// ---- The style engine's drawing (0.13.5) ----------------------------------------------------------------------------
// drawBox draws a part's box from its Style: shadow, fill (a colour or a gradient), picture, border, with its corners
// rounded; label draws its text. A square box with a colour, a gradient or a stretched picture is the very calls the menu
// made before styles (rect, vgrad, hgrad, drawImage), so a theme without the new keys draws exactly as it did.
float px1080(float v) { return v * g_winH / 1080.f; }  // pixels at 1080p to window pixels
// The box (window fractions) in window pixels, snapped as rect() snaps, with the style's corners. Corners on the
// menu's own rounded corners take the larger radius, so a rounded part there follows the menu's outline.
RBox pixelBox(float x, float y, float w, float h, const float radius[4]) {
    RBox b;
    b.x0 = std::round(x * g_winW), b.y0 = std::round(y * g_winH);
    b.x1 = std::max(b.x0 + 1.f, std::round((x + w) * g_winW)), b.y1 = std::max(b.y0 + 1.f, std::round((y + h) * g_winH));
    for (int c = 0; c < 4; ++c) b.r[c] = px1080(std::max(0.f, radius[c]));
    if (g_clip.on && b.rounded()) {
        const RBox& m = g_clip.box;
        const bool l = std::fabs(b.x0 - m.x0) < 1.f, r = std::fabs(b.x1 - m.x1) < 1.f;
        const bool t = std::fabs(b.y0 - m.y0) < 1.f, bt = std::fabs(b.y1 - m.y1) < 1.f;
        if (t && l) b.r[0] = std::max(b.r[0], m.r[0]);
        if (t && r) b.r[1] = std::max(b.r[1], m.r[1]);
        if (bt && r) b.r[2] = std::max(b.r[2], m.r[2]);
        if (bt && l) b.r[3] = std::max(b.r[3], m.r[3]);
    }
    fitRadii(b);
    return b;
}
// A rounded box's fill: one polygon, or bands of a gradient each cut to the outline (as many as vgrad/hgrad would draw).
void fillRounded(const RBox& b, uint8_t grad, uint32_t c, uint32_t ca, uint32_t cb) {
    const std::vector<float> shape = outline(b);
    if (!grad) { polyPx(shape, Faded(c)); return; }
    const bool vert = grad == 1;
    const float p0 = vert ? b.y0 : b.x0, p1 = vert ? b.y1 : b.x1;
    const int len = std::max(1, int(p1 - p0)), steps = gradSteps(ca, cb, len, vert ? 32 : 40);
    const bool solid = (Faded(ca) & 0xFFu) == 0xFFu && (Faded(cb) & 0xFFu) == 0xFFu;
    for (int i = 0; i < steps; ++i) {
        const float a = p0 + float(len * i / steps), e = p0 + float(len * (i + 1) / steps) + ((i + 1 < steps && solid) ? 1.f : 0.f);
        const uint32_t col = Faded(LerpColor(ca, cb, (i + 0.5f) / float(steps)));
        polyPx(vert ? clipToBox(shape, b.x0, a, b.x1, e) : clipToBox(shape, a, b.y0, e, b.y1), col);
    }
}
// The band between two outlines (outer, then inner inside it) as two C-shaped halves, split at a whole pixel.
void ringRounded(const RBox& o, const RBox& in, uint32_t c) {
    if (in.x1 <= in.x0 || in.y1 <= in.y0) { polyPx(outline(o), c); return; }
    const float mx = std::round((o.x0 + o.x1) * 0.5f);
    std::vector<float> p;
    p.reserve(128);
    p.insert(p.end(), {mx, o.y0});
    cornerArc(o, 1, false, p), cornerArc(o, 2, false, p);
    p.insert(p.end(), {mx, o.y1, mx, in.y1});
    cornerArc(in, 2, true, p), cornerArc(in, 1, true, p);
    p.insert(p.end(), {mx, in.y0});
    polyPx(p, c);
    p.clear();
    p.insert(p.end(), {mx, o.y1});
    cornerArc(o, 3, false, p), cornerArc(o, 0, false, p);
    p.insert(p.end(), {mx, o.y0, mx, in.y0});
    cornerArc(in, 0, true, p), cornerArc(in, 3, true, p);
    p.insert(p.end(), {mx, in.y1});
    polyPx(p, c);
}
RBox grow(const RBox& b, float e) {
    RBox g = b;
    g.x0 -= e, g.y0 -= e, g.x1 += e, g.y1 += e;
    for (float& r : g.r) r = r > 0.f ? std::max(0.f, r + e) : 0.f;
    return g;
}

// Masks (pictures cut to a rounded box, or to their box): ViceHook's grid over the whole window, 255 where the picture
// shows. Made once per shape and window size and kept (the last 8): the overlay repaints everything when a grid changes.
struct MaskGrid {
    RBox box, clip;
    bool clipped = false;
    int winW = 0, winH = 0, gw = 0, gh = 0;
    std::vector<uint8_t> grid;
};
std::deque<MaskGrid> g_maskGrids;
float roundedDistance(const RBox& b, float px, float py) {  // negative inside
    const float cx = (b.x0 + b.x1) * 0.5f, cy = (b.y0 + b.y1) * 0.5f, hx = (b.x1 - b.x0) * 0.5f, hy = (b.y1 - b.y0) * 0.5f;
    const float r = px < cx ? (py < cy ? b.r[0] : b.r[3]) : (py < cy ? b.r[1] : b.r[2]);
    const float qx = std::fabs(px - cx) - (hx - r), qy = std::fabs(py - cy) - (hy - r);
    return std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - r;
}
const MaskGrid& maskGrid(const RBox& b, const RBox* clip) {
    const int W = int(g_winW), H = int(g_winH);
    for (auto it = g_maskGrids.begin(); it != g_maskGrids.end(); ++it)
        if (it->box.same(b) && it->clipped == (clip != nullptr) && (!clip || it->clip.same(*clip)) && it->winW == W && it->winH == H) {
            if (it != g_maskGrids.begin()) {
                MaskGrid keep = std::move(*it);
                g_maskGrids.erase(it);
                g_maskGrids.push_front(std::move(keep));
            }
            return g_maskGrids.front();
        }
    MaskGrid m;
    m.box = b, m.clipped = clip != nullptr, m.winW = W, m.winH = H;
    if (clip) m.clip = *clip;
    m.gw = std::min(512, std::max(1, W)), m.gh = std::min(512, std::max(1, H));
    m.grid.assign(size_t(m.gw) * size_t(m.gh), 0);
    const float cw = float(W) / float(m.gw), ch = float(H) / float(m.gh);
    const int gx0 = std::max(0, int((b.x0 - cw) / cw)), gx1 = std::min(m.gw - 1, int((b.x1 + cw) / cw));
    const int gy0 = std::max(0, int((b.y0 - ch) / ch)), gy1 = std::min(m.gh - 1, int((b.y1 + ch) / ch));
    for (int gy = gy0; gy <= gy1; ++gy)
        for (int gx = gx0; gx <= gx1; ++gx) {
            const float px = (float(gx) + 0.5f) * cw, py = (float(gy) + 0.5f) * ch;
            float d = roundedDistance(b, px, py);
            if (clip) d = std::max(d, roundedDistance(*clip, px, py));
            // one cell of soft edge: the cell's size across the nearer kind of edge
            const float dx = std::min(px - b.x0, b.x1 - px), dy = std::min(py - b.y0, b.y1 - py);
            const float cell = dx < dy ? cw : ch;
            m.grid[size_t(gy) * size_t(m.gw) + size_t(gx)] = uint8_t(std::max(0.f, std::min(1.f, 0.5f - d / cell)) * 255.f + 0.5f);
        }
    g_maskGrids.push_front(std::move(m));
    if (g_maskGrids.size() > 8) g_maskGrids.pop_back();
    return g_maskGrids.front();
}

// A part's _margin: its box inside its place (rows with gaps between them, a pill inside the row).
inline void inset(const Style& s, float& x, float& y, float& w, float& h) {
    if (s.margin[0] <= 0.f && s.margin[1] <= 0.f) return;
    const float mx = PX(px1080(s.margin[0])), my = PY(px1080(s.margin[1]));
    x += mx, y += my, w -= mx * 2.f, h -= my * 2.f;
}
// A part's picture in its box (window fractions), by its fit, at the opacity the part is drawn at.
// A theme's picture (0.13.5). An animated GIF plays where ViceHook can play one (0.15.0 and later): at its own pace, or on
// the theme's clock when it sets animation_fps (drawImageFrame, so it repaints at most that often); with Settings >
// Appearance > Theme Animations off, it stays on its first frame. Anything else, or an older ViceHook: drawImage.
void themeImage(int tex, float x, float y, float w, float h, float op) {
    resolveText();
    if (tex >= 0 && g_vt.imageInfo && g_vt.imageFrame) {
        GifInfo& gi = g_gifs[tex];
        const double now = util::now();
        if (gi.frames == 0 && now >= gi.retry) {
            int frames = 0, ms = 0;
            if (g_vt.imageInfo(tex, nullptr, nullptr, &frames, &ms)) gi.frames = std::max(1, frames), gi.ms = std::max(0, ms);
            else gi.retry = now + 1.0;  // not read yet: ask again in a second
        }
        if (gi.frames > 1) {
            if (settings.themeAnimations && !g_wide.animSet) return drawImage(tex, x, y, w, h, op);  // ViceHook plays it as browsers do
            int frame = 0;
            if (settings.themeAnimations && gi.ms > 0) {
                const double t = std::floor(now * animHz()) / animHz();
                frame = int(std::fmod(t * 1000.0, double(gi.ms)) / double(gi.ms) * double(gi.frames)) % gi.frames;
            }
            return g_vt.imageFrame(tex, frame, x, y, w, h, op);
        }
    }
    drawImage(tex, x, y, w, h, op);
}

void drawPicture(const Style& s, float x, float y, float w, float h) {
    inset(s, x, y, w, h);
    if (s.image < 0 || s.imageOpacity <= 0.f || w <= 0.f || h <= 0.f) return;
    const float op = g_alpha * s.imageOpacity;
    const RBox box = pixelBox(x, y, w, h, s.radius);
    const bool cornered = g_clip.on && inCorners(g_clip.box, box.x0, box.y0, box.x1, box.y1);
    uint8_t fit = s.imageAspect > 0.f ? s.fit : uint8_t(FitStretch);
    // Where the picture (or its tiles) go, in fractions.
    struct Place { float x, y, w, h; };
    std::vector<Place> places;
    const float boxAspect = (w * g_winW) / (h * g_winH);
    auto keepAspect = [&](float bw, float bh) { return Place{0, 0, bw, bh}; };
    bool overflows = false;
    switch (fit) {
    case FitContain:
    case FitCover: {
        const bool wide = s.imageAspect > boxAspect;
        const bool byWidth = fit == FitContain ? wide : !wide;
        Place p = byWidth ? keepAspect(w, w * g_winW / s.imageAspect / g_winH) : keepAspect(h * g_winH * s.imageAspect / g_winW, h);
        p.x = x + (w - p.w) * 0.5f, p.y = y + (h - p.h) * 0.5f;
        places.push_back(p);
        overflows = fit == FitCover && (p.w > w * 1.001f || p.h > h * 1.001f);
        break;
    }
    case FitLeft:
    case FitRight:
    case FitCenter: {
        Place p = keepAspect(h * g_winH * s.imageAspect / g_winW, h);
        p.y = y;
        p.x = fit == FitLeft ? x : fit == FitRight ? x + w - p.w : x + (w - p.w) * 0.5f;
        places.push_back(p);
        overflows = p.w > w * 1.001f;
        break;
    }
    case FitTile: {
        // Tiles at the picture's own size on a 1080p screen (scaled with the screen), at most 64 of them.
        float th_ = s.imageH > 0 ? float(s.imageH) / 1080.f : h;
        float tw = th_ * g_winH * s.imageAspect / g_winW;
        while (std::ceil(w / tw) * std::ceil(h / th_) > 64.f) tw *= 1.25f, th_ *= 1.25f;
        for (float ty = y; ty < y + h - 1e-5f; ty += th_)
            for (float tx = x; tx < x + w - 1e-5f; tx += tw) places.push_back({tx, ty, tw, th_});
        overflows = true;
        break;
    }
    default:
        places.push_back({x, y, w, h});
        break;
    }
    const bool needMask = overflows || box.rounded() || cornered;
    const bool mask = needMask && haveMask();
    if (needMask && !mask && overflows) places.assign(1, {x, y, w, h});  // no mask: stretched, never past its box
    if (mask) {
        const MaskGrid& g = maskGrid(box, cornered ? &g_clip.box : nullptr);
        g_sh.maskOn(g.grid.data(), g.gw, g.gh);
    }
    for (const Place& p : places) themeImage(s.image, p.x, p.y, p.w, p.h, op);
    if (mask) g_sh.maskOff();
}

// A shadow (or glow) round a box: 4 layers growing to its size, each a fifth of its colour's alpha (glow_size's look).
void drawShadow(const Style& s, float x, float y, float w, float h) {
    if (!(s.shadowColor & 0xFFu) || s.shadowSize <= 0.f) return;
    inset(s, x, y, w, h);
    const uint32_t ga = s.shadowColor & 0xFF;
    const uint32_t col = WithA(s.shadowColor, uint32_t(ga * g_alpha / 5.f));
    const float ox = PX(px1080(s.shadowX)), oy = PY(px1080(s.shadowY));
    const RBox base = s.rounded() && havePoly() ? pixelBox(x + ox, y + oy, w, h, s.radius) : RBox{};
    for (int k = 4; k >= 1; --k) {
        const float e = s.shadowSize * float(k) / 4.f, ep = s.rawShadow ? e : px1080(e);
        const float g = PX(ep), gy = PY(ep);
        if (base.rounded()) polyPx(outline(grow(base, ep)), Faded(col));
        else rect(x - g + ox, y - gy + oy, w + g * 2.f, h + gy * 2.f, col);
    }
}
// A part's border, inside its box (the menu's own is outside: drawFrameBorder).
void drawBorder(const Style& s, float x, float y, float w, float h) {
    if (!(s.borderColor & 0xFFu) || s.borderWidth <= 0.f) return;
    inset(s, x, y, w, h);
    const float bwp = s.rawBorder ? s.borderWidth : std::max(1.f, std::round(px1080(s.borderWidth)));
    const RBox b = pixelBox(x, y, w, h, s.radius);
    if (b.rounded() && havePoly()) {
        RBox in = b;
        in.x0 += bwp, in.y0 += bwp, in.x1 -= bwp, in.y1 -= bwp;
        for (float& r : in.r) r = std::max(0.f, r - bwp);
        ringRounded(b, in, Faded(s.borderColor));
        return;
    }
    const float bx = PX(bwp), by = PY(bwp);
    rect(x, y, w, by, s.borderColor);
    rect(x, y + h - by, w, by, s.borderColor);
    rect(x, y + by, bx, h - by * 2.f, s.borderColor);
    rect(x + w - bx, y + by, bx, h - by * 2.f, s.borderColor);
}
// A part's fill: its colour or gradient, rounded or not.
void drawFill(const Style& s, float x, float y, float w, float h) {
    inset(s, x, y, w, h);
    if (!s.hasFill() || !(w > 0.f) || !(h > 0.f)) return;
    const RBox b = s.rounded() ? pixelBox(x, y, w, h, s.radius) : RBox{};
    if (b.rounded() && havePoly()) fillRounded(b, s.grad, s.color, s.a, s.b);
    else if (s.grad == 1) vgrad(x, y, w, h, s.a, s.b);
    else if (s.grad == 2) hgrad(x, y, w, h, s.a, s.b);
    else rect(x, y, w, h, s.color);
}
// A part's box: shadow, fill, picture, border.
void drawBox(const Style& s, float x, float y, float w, float h) {
    if (!s.visible || !(w > 0.f) || !(h > 0.f)) return;
    drawShadow(s, x, y, w, h);
    drawFill(s, x, y, w, h);
    drawPicture(s, x, y, w, h);
    drawBorder(s, x, y, w, h);
}
// The menu's frame, outside its box: the glow (shadow) under everything, the border over it. Square: the calls the
// menu made before styles (glow_size's four layers, border_width's four bars).
void drawFrameBorder(const Style& s, float x, float top, float w, float bottom, float h) {
    if (s.borderWidth <= 0.f || !(s.borderColor & 0xFF)) return;
    const float bwp = s.rawBorder ? s.borderWidth : std::max(1.f, std::round(px1080(s.borderWidth)));
    const uint32_t bc = WithA(s.borderColor, uint32_t(float(s.borderColor & 0xFF) * g_alpha));
    const RBox b = s.rounded() ? pixelBox(x, top, w, h, s.radius) : RBox{};
    if (b.rounded() && havePoly()) {
        ringRounded(grow(b, bwp), b, Faded(bc));
        return;
    }
    const float bx = PX(bwp), by = PY(bwp);
    rect(x - bx, top - by, w + bx * 2.f, by, bc);
    rect(x - bx, bottom, w + bx * 2.f, by, bc);
    rect(x - bx, top, bx, h, bc);
    rect(x + w, top, bx, h, bc);
}
// Multiplies what a part draws by its _alpha while it's in scope.
struct PartAlpha {
    float keep;
    explicit PartAlpha(const Style& s) : keep(g_alpha) { g_alpha *= s.alpha; }
    ~PartAlpha() { g_alpha = keep; }
};
// A part's font and _text_offset for the text drawn (and measured) while it's in scope.
struct TextScope {
    int keepFont;
    float keepDy;
    explicit TextScope(const Style& s) : keepFont(g_font), keepDy(g_textDy) {
        g_font = s.font > 0 && size_t(s.font) < g_fonts.size() && !g_fonts[size_t(s.font)].pricedown ? s.font : 0;
        g_textDy = s.textOffset != 0.f ? PY(px1080(s.textOffset)) : 0.f;
    }
    ~TextScope() { g_font = keepFont, g_textDy = keepDy; }
};
// A rect inside a rounded box (the indicator in a rounded highlight, a notification's bar): cut to its corners.
void rectIn(const RBox& shape, float x, float y, float w, float h, uint32_t c) {
    if (!shape.rounded() || !havePoly()) { rect(x, y, w, h, c); return; }
    polyPx(clipToBox(outline(shape), std::round(x * g_winW), std::round(y * g_winH), std::round((x + w) * g_winW),
                     std::round((y + h) * g_winH)),
           Faded(c));
}
// A colour at a fraction of its alpha (an unselected slider's fill: 0x70 of the accent's 0xFF, as before).
uint32_t dimmed(uint32_t c, uint32_t of256) { return WithA(c, (c & 0xFFu) * of256 / 0xFFu); }
// Text in a part's case (the letters A to Z; other scripts as they are).
std::string cased(const std::string& s, uint8_t c) {
    if (c == CaseNormal) return s;
    std::string o = s;
    bool start = true;
    for (char& ch : o) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (u >= 0x80) { start = false; continue; }
        if (c == CaseUpper || (c == CaseTitle && start)) ch = char(std::toupper(u));
        else ch = char(std::tolower(u));
        start = !std::isalnum(u) && u != '\'';
    }
    return o;
}
// A part's text: its shadow (one pixel down and right) when it has one, then the text.
void label(const std::string& s, float x, float cy, float size, uint32_t col, uint32_t shadow, int align) {
    if (shadow & 0xFFu) text(s, x + PX(1), cy + PY(1), size, shadow, align);
    text(s, x, cy, size, col, align);
}
// Text widths (0.11.0): each character's own advance in the overlay's font, Segoe UI Semibold, in em. ASCII from
// Selawik (Microsoft's open font made to Segoe UI's metrics; Semibold two thirds of the way from Regular to Bold),
// checked against the game's own rendering: every row label of the Player page came out at 24.7-25.4 px per em, within
// 1.5%. The single average used before (0.56 em) put a NEW dot on the last letter of "Movement" (10% short) and far
// after "Health & Abilities" (24% long), and wrapped descriptions a fifth early.
const float kAdvance[95] = {
    0.275f, 0.313f, 0.459f, 0.592f, 0.563f, 0.851f, 0.833f, 0.272f, 0.347f, 0.347f, 0.442f, 0.699f,
    0.253f, 0.403f, 0.253f, 0.425f, 0.563f, 0.563f, 0.563f, 0.563f, 0.563f, 0.563f, 0.563f, 0.563f,
    0.563f, 0.563f, 0.253f, 0.253f, 0.699f, 0.699f, 0.699f, 0.441f, 0.954f, 0.684f, 0.618f, 0.622f,
    0.725f, 0.523f, 0.509f, 0.703f, 0.747f, 0.300f, 0.416f, 0.626f, 0.498f, 0.937f, 0.776f, 0.757f,
    0.596f, 0.757f, 0.635f, 0.551f, 0.565f, 0.711f, 0.652f, 0.981f, 0.633f, 0.589f, 0.595f, 0.347f,
    0.417f, 0.347f, 0.699f, 0.415f, 0.299f, 0.528f, 0.609f, 0.474f, 0.609f, 0.535f, 0.360f, 0.609f,
    0.590f, 0.270f, 0.270f, 0.538f, 0.270f, 0.898f, 0.592f, 0.603f, 0.609f, 0.609f, 0.381f, 0.435f,
    0.372f, 0.592f, 0.521f, 0.772f, 0.521f, 0.520f, 0.470f, 0.347f, 0.297f, 0.347f, 0.699f,
};
// Next code point of s from i (advances i); a broken sequence is its first byte.
uint32_t nextCp(const std::string& s, size_t& i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    uint32_t cp = c;
    size_t n = 1;
    if ((c & 0xE0) == 0xC0 && i + 1 < s.size()) { cp = (c & 0x1F) << 6 | (static_cast<unsigned char>(s[i + 1]) & 0x3F); n = 2; }
    else if ((c & 0xF0) == 0xE0 && i + 2 < s.size()) {
        cp = (c & 0x0F) << 12 | (static_cast<unsigned char>(s[i + 1]) & 0x3F) << 6 |
             (static_cast<unsigned char>(s[i + 2]) & 0x3F); n = 3;
    } else if ((c & 0xF8) == 0xF0 && i + 3 < s.size()) {
        cp = (c & 0x07) << 18 | (static_cast<unsigned char>(s[i + 1]) & 0x3F) << 12 |
             (static_cast<unsigned char>(s[i + 2]) & 0x3F) << 6 | (static_cast<unsigned char>(s[i + 3]) & 0x3F); n = 4;
    }
    i += n;
    return cp;
}
bool wideCp(uint32_t cp) { return cp >= 0x1100 && (cp <= 0x115F || cp >= 0x2E80); }  // CJK, Hangul, fullwidth: 1 em
float advanceEm(uint32_t cp) {
    if (cp >= 32 && cp <= 126) return kAdvance[cp - 32];
    if (wideCp(cp)) return 1.0f;
    switch (cp) {
        case 0x2026: return 0.852f;  // ...
        case 0x2014: return 1.0f;
        case 0x2013: return 0.5f;
        case 0x203A: case 0x2039: return 0.335f;
        case 0x00B0: return 0.379f;
        case 0x00A0: return 0.275f;
        default: return 0.567f;     // the average of Latin-1 and Latin Extended-A
    }
}
float emWidth(const std::string& s) {
    float em = 0.f;
    for (size_t i = 0; i < s.size();) em += advanceEm(nextCp(s, i));
    return em;
}
float utf8Units(const std::string& s) {  // 2 for a wide (CJK) character, else 1: where a line may break
    float units = 0.f;
    for (size_t i = 0; i < s.size();) units += wideCp(nextCp(s, i)) ? 2.f : 1.f;
    return units;
}
// 0.13.5: a text's width in a theme's font (TextScope): ViceHook measures it where it can (getTextWidthFont, kept for
// the texts a frame draws), else Segoe UI's advances times the font's width against them.
float fontWidth(const std::string& s, float size) {
    const FontSlot& f = g_fonts[size_t(g_font)];
    if (f.vh > 0) {
        resolveText();
        if (g_vt.widthFont) {
            static std::unordered_map<std::string, float> s_w;
            const std::string key = util::fmt("%d|%.5f|", f.vh, size) + s;
            auto it = s_w.find(key);
            if (it != s_w.end()) return it->second;
            if (s_w.size() > 4096) s_w.clear();
            const float w = g_vt.widthFont(s.c_str(), size, f.vh) * 1.02f;
            if (w > 0.f) return s_w[key] = w;
        }
    }
    return emWidth(s) * 1.02f * size * (g_winH / g_winW) * f.ratio;
}
// 2% over the font's advances: the ink of a last letter and ClearType can reach a little past its advance.
float estW(const std::string& s, float size) {
    if (g_font > 0 && size_t(g_font) < g_fonts.size()) return fontWidth(s, size);
    return emWidth(s) * 1.02f * size * (g_winH / g_winW);
}
std::string fit(const std::string& s, float maxW, float size) {
    if (estW(s, size) <= maxW) return s;
    float perEm = 1.02f * size * (g_winH / g_winW);
    if (g_font > 0 && size_t(g_font) < g_fonts.size()) {  // another font: Segoe UI's advances scaled to this text's width
        const float em = emWidth(s);
        if (em > 0.f) perEm = estW(s, size) / em;
    }
    const float room = std::max(0.f, maxW - estW("...", size));
    float used = 0.f;
    size_t end = 0;
    for (size_t i = 0; i < s.size();) {
        const float w = advanceEm(nextCp(s, i)) * perEm;
        if (used + w > room) break;
        used += w;
        end = i;
    }
    return end ? s.substr(0, end) + "..." : std::string("...");
}
// Breaks at spaces, and between the characters of wide (CJK) text, which has no spaces; a run of narrow text too
// long for a line on its own (a long word, a path) is cut by character instead of ending in "...".
std::vector<std::string> wrap(const std::string& s, float maxW, float size, size_t maxLines) {
    std::vector<std::string> lines;
    std::string cur;
    bool overflow = false;
    auto u8len = [](unsigned char c) -> size_t { return (c & 0x80) == 0 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4; };
    // One piece onto the current line, or a new line; false once maxLines are full (the rest is dropped).
    auto place = [&](const std::string& piece, bool space) {
        if (overflow) return false;
        const std::string trial = cur.empty() ? piece : cur + (space ? " " : "") + piece;
        if (cur.empty() || estW(trial, size) <= maxW) { cur = trial; return true; }
        lines.push_back(cur);
        cur = piece;
        if (lines.size() == maxLines) overflow = true;
        return !overflow;
    };
    auto placeRun = [&](const std::string& run, bool space) {  // narrow text: whole if it fits a line, else by character
        if (estW(run, size) <= maxW) return place(run, space);
        for (size_t i = 0; i < run.size();) {
            const size_t n = std::min(u8len(static_cast<unsigned char>(run[i])), run.size() - i);
            if (!place(run.substr(i, n), space && i == 0)) return false;
            i += n;
        }
        return true;
    };
    for (const std::string& w : util::split(s, ' ')) {
        if (w.empty()) continue;
        bool space = true;  // a space before this word's first piece
        std::string run;
        for (size_t i = 0; i < w.size() && !overflow;) {
            const size_t n = std::min(u8len(static_cast<unsigned char>(w[i])), w.size() - i);
            const std::string ch = w.substr(i, n);
            i += n;
            if (utf8Units(ch) < 2.f) { run += ch; continue; }
            if (!run.empty()) { placeRun(run, space); space = false; run.clear(); }
            place(ch, space);
            space = false;
        }
        if (!run.empty()) placeRun(run, space);
        if (overflow) break;
    }
    if (!overflow && !cur.empty()) lines.push_back(cur);
    if (overflow && !lines.empty()) lines.back() = fit(lines.back() + " ...", maxW, size);
    for (auto& l : lines) l = fit(l, maxW, size);
    return lines;
}

// ---- textures ----
int loadTexture(const std::string& rel) {
    std::wstring w = util::dataDir() + util::toWide(rel);
    if (util::fileExists(w)) {
        int t = createTexture(util::toUtf8(w).c_str());
        if (t >= 0) return t;
    }
    return -1;
}
int g_logo = -2;
float g_logoAspect = 1.f;
int logoTex() {
    if (g_logo == -2) {
        g_logo = loadTexture("banner.png");
        unsigned char hdr[24] = {};
        if (FILE* f = _wfopen((util::dataDir() + L"banner.png").c_str(), L"rb")) {
            fread(hdr, 1, sizeof(hdr), f);
            fclose(f);
        }
        auto be32 = [&](int o) { return float(uint32_t(hdr[o]) << 24 | uint32_t(hdr[o + 1]) << 16 | uint32_t(hdr[o + 2]) << 8 | hdr[o + 3]); };
        const float pw = be32(16), ph = be32(20);  // PNG IHDR
        if (pw > 0.f && ph > 0.f) g_logoAspect = pw / ph;
        else g_logo = -1;
        util::log(g_logo >= 0 ? "banner.png loaded" : "Aerosine\\banner.png not found: drawing the wordmark");
    }
    return g_logo;
}
int titleTex(Menu& m) {
    if (m.tex == -2) m.tex = m.image.empty() ? -1 : loadTexture("titles\\" + m.image + ".png");
    return m.tex;
}

// ---- Pricedown headings: the game's own font, drawn by ViceHook (gamefont.cpp, 0.15.0) ----
namespace pd {
bool can(const std::string& s) { return settings.pricedown && gamefont::can(s); }

// Width of s in screen units when its capitals are capH (screen-height units) tall. track: extra space between
// letters, as a share of the capital height (0.13.0: the picture card's big names, whose outlines otherwise touch).
float width(const std::string& s, float capH, float track = 0.f) { return gamefont::width(s, track) * capH * (g_winH / g_winW); }

// Draws s in white with its capitals centred on cy; align 0 left, 1 centre, 2 right.
void draw(const std::string& s, float x, float cy, float capH, int align, float track = 0.f) {
    const float left = x - (align == 1 ? width(s, capH, track) * 0.5f : align == 2 ? width(s, capH, track) : 0.f);
    const uint32_t alpha = uint32_t(std::lround(std::clamp(g_alpha, 0.f, 1.f) * 255.f));
    gamefont::draw(s, SnapX(left) * g_winW, SnapY(cy + capH * 0.5f) * g_winH, capH * g_winH, track, 0xFFFFFF00u | alpha, g_winW, g_winH);
}
}  // namespace pd
}  // namespace
// 0.12.0: the same, for panels outside the menu.
float textWidth(const std::string& s, float size) { return estW(s, size); }
float textEm(const std::string& s) { return emWidth(s) * 1.02f; }
std::string fitText(const std::string& s, float maxW, float size) { return fit(s, maxW, size); }

// ---- 0.13.1: notifications in the menu's look ------------------------------------------------------------------
// ViceHook's own notification is a fixed box a third of the screen wide with the text on one line, so a long notice ran
// out of its box and off the screen. Kerosene's are wrapped to fit (up to four lines, then "..."), drawn like the menu's
// description panel with the theme's accent (amber for a warning), stacked bottom-left in the menu's column (beside an
// open menu that reaches down to them), the newest at the bottom. A notice shows for 4.5 s plus a little per letter (at
// most 10 s), counted only while the game can be seen, and fades. The same notice again while it's shown is counted
// ("x2") instead of stacked. Warnings and errors (util::isWarning) show only with Settings > Appearance > Warning &
// Error Notifications on; ViceHook.log has every one either way.
namespace {
struct Toast { std::string text; bool warn = false; int count = 1; double born = 0, shown = 0, life = 0; };
std::mutex g_toastLock;
std::vector<Toast> g_toastList;  // oldest first
constexpr size_t kToastsKept = 12, kToastsShown = 4;
constexpr double kToastFade = 0.35;
double toastLife(const std::string& t) { return std::min(10.0, 4.5 + 0.035 * double(t.size())); }
}  // namespace
void notice(const std::string& text, bool warn) {
#ifndef _WIN32
    showNotification(text.c_str());  // the simulator's record of every notice (its tests read them, shown or not)
#endif
    if (text.empty() || (warn && !settings.warnings)) return;
    std::lock_guard<std::mutex> lock(g_toastLock);
    for (Toast& t : g_toastList)
        if (t.text == text) {  // the same notice again: counted, and shown afresh
            ++t.count;
            t.shown = 0;
            t.life = toastLife(text);
            return;
        }
    Toast t;
    t.text = text;
    t.warn = warn;
    t.life = toastLife(text);
    g_toastList.push_back(std::move(t));
    if (g_toastList.size() > kToastsKept) g_toastList.erase(g_toastList.begin());
}
void testWarnings(bool on) { settings.warnings = on; std::lock_guard<std::mutex> lock(g_toastLock); g_toastList.clear(); }
std::vector<std::string> testToasts() {
    std::lock_guard<std::mutex> lock(g_toastLock);
    std::vector<std::string> out;
    for (const Toast& t : g_toastList) out.push_back(t.text);
    return out;
}
namespace {
void drawToasts(double dt) {
    std::lock_guard<std::mutex> lock(g_toastLock);
    if (g_toastList.empty()) return;
    const bool seen = padReachesMenu();  // the game in front, or in plain view behind another program
    // Only the newest few are shown; their time runs while the game can be seen. Older ones wait their turn.
    const size_t first = g_toastList.size() > kToastsShown ? g_toastList.size() - kToastsShown : 0;
    for (size_t i = first; i < g_toastList.size(); ++i)
        if (seen) g_toastList[i].shown += dt;
    g_toastList.erase(std::remove_if(g_toastList.begin(), g_toastList.end(), [](const Toast& t) { return t.shown >= t.life; }),
                      g_toastList.end());
    if (g_toastList.empty() || settings.cleanMode) return;
    ensureTheme();
    const Style& ns = S(PNotify);  // 0.13.5: notify_* (box, text, font, width in pixels, its bar's side: indicator_side)
    if (!ns.visible) return;
    TextScope tscope(ns);
    const float size = ns.textSize, lineH = size * 1.42f, padY = ns.padY >= 0.f ? ns.padY : size * 0.55f;
    const float padX = ns.padX >= 0.f ? ns.padX : defaultToastPadding(th::PadX, winAspect());
    const float mw = menuWidth();
    const float w = ns.width >= 0.f ? PX(px1080(ns.width)) :
        defaultToastWidth(mw, winAspect(), S(PMenu).width > 1.f);
    const float mx = menuX();
    float x = mx;
    const float bottom = 0.955f;
    // Laid out from the newest up; beside the menu when it's open and they would reach it.
    struct Laid { const Toast* t; std::vector<std::string> lines; float h; };
    std::vector<Laid> laid;
    float total = 0.f;
    const size_t from = g_toastList.size() > kToastsShown ? g_toastList.size() - kToastsShown : 0;
    for (size_t i = g_toastList.size(); i-- > from;) {
        const Toast& t = g_toastList[i];
        const std::string shownText = t.count > 1 ? t.text + util::fmt("  (x%d)", t.count) : t.text;
        Laid l{&t, wrap(shownText, w - padX * 2.f - PX(4), size, 4), 0.f};
        if (l.lines.empty()) l.lines.push_back(shownText);
        l.h = padY * 2.f + lineH * float(l.lines.size());
        total += l.h + PY(6);
        laid.push_back(std::move(l));
    }
    if (g_fade > 0.05f && bottom - total < g_menuBottom + PY(8) && x < mx + mw) x = mx + mw + PX(14);
    const float keepAlpha = g_alpha;
    const uint32_t acc = accent();
    float y = bottom;
    for (const Laid& l : laid) {
        const Toast& t = *l.t;
        const double left = t.life - t.shown;
        const float in = float(std::min(1.0, (t.shown + 0.0001) / 0.18));  // a quick fade in
        g_alpha = std::min(in, float(std::min(1.0, left / kToastFade))) * ns.alpha;
        y -= l.h;
        drawBox(ns, x, y, w, l.h);
        float bx = x, by = y, bw2 = w, bh = l.h;
        inset(ns, bx, by, bw2, bh);
        const RBox shape = ns.rounded() ? pixelBox(bx, by, bw2, bh, ns.radius) : RBox{};
        if (shape.rounded()) rectIn(shape, bx, by, PX(3), bh, t.warn ? th::Exp : acc);
        else rect(x, y, PX(3), l.h, t.warn ? th::Exp : acc);
        float ty = y + padY + lineH * 0.5f;
        const int na = ns.align < 0 ? 0 : ns.align;
        for (const std::string& line : l.lines) {
            label(line, na == 1 ? x + w * 0.5f : na == 2 ? x + w - padX : x + padX, ty, size, ns.text, ns.textShadow, na);
            ty += lineH;
        }
        y -= PY(6);
    }
    g_alpha = keepAlpha;
}
}  // namespace
void panelHGrad(float x, float y, float w, float h, uint32_t l, uint32_t r) { hgrad(x, y, w, h, l, r); }
void panelVGrad(float x, float y, float w, float h, uint32_t top, uint32_t bot) { vgrad(x, y, w, h, top, bot); }

// ---------------------------------------------------------------------------------------------
//  Item behaviour
// ---------------------------------------------------------------------------------------------
namespace {
bool gateExperimental(const Item& it) {
    if (it.badge == Badge::NA || (it.badge == Badge::Exp && !settings.experimental)) playSfx(SfxError);
    if (!it.offWhy.empty()) {
        util::notify("%s: %s", it.label.c_str(), it.offWhy.c_str());
        return false;
    }
    if (it.badge == Badge::NA) {
        util::notify("%s: not available in this game build", it.label.c_str());
        return false;
    }
    if (it.badge == Badge::Exp && !settings.experimental) {
        util::notify("Experimental options are off (Settings > Experimental Options)");
        return false;
    }
    return true;
}

void adjust(Item& it, int dir) {
    usedNew(it);
    if (!gateExperimental(it)) return;
    bool changed = false;
    switch (it.type) {
    case Type::Toggle: *it.b = !*it.b; changed = true; break;
    case Type::Int: {
        const int v = dir == rowstep::kToStart ? it.imin : rowstep::stepInt(*it.i, dir, it.istep, it.imin, it.imax);
        changed = v != *it.i;
        *it.i = v;
        break;
    }
    case Type::Float: {
        const float v = rowstep::stepFloat(*it.f, dir, it.fstep, it.fmin, it.fmax);
        changed = std::fabs(v - *it.f) > 1e-6f;
        *it.f = v;
        break;
    }
    case Type::List: {
        int n = int(it.opts.size());
        if (n > 0) {
            const int next = it.wrap ? ((*it.i + dir) % n + n) % n : std::max(0, std::min(n - 1, *it.i + dir));
            changed = next != *it.i;
            *it.i = next;
        }
        break;
    }
    default: break;
    }
    if (changed) playSfx(it.type == Type::Toggle ? SfxToggle : SfxNav);
    const bool remembered = it.remember;  // read first: the handler may rebuild the page and replace this item
    if (changed && it.fn) {
        auto action = it.fn;  // a copy: an onChange that refreshes the page (Show Rejected Models) replaces this item
        action();
    }
    if (changed && remembered) remember::changed();  // written within a second (any other change is found by polling)
}

void activate(Item& it) {
    usedNew(it);
    if (!it.offWhy.empty()) { gateExperimental(it); return; }  // every kind of row says why (a plain N/A number says nothing)
    if ((it.type == Type::Action && it.fn) || (it.type == Type::Link && it.badge != Badge::NA) || (it.type == Type::List && it.enter))
        if (it.badge == Badge::None || (it.badge == Badge::Exp && settings.experimental)) playSfx(SfxSelect);
    switch (it.type) {
    case Type::Action:
        if (gateExperimental(it) && it.fn) {
            auto action = it.fn;  // a copy: the action may rebuild the menu, which replaces this item (woxa99, #20)
            action();
        }
        break;
    case Type::Toggle: adjust(it, +1); break;
    case Type::Int:
    case Type::List:
        if (it.enter && gateExperimental(it)) {
            auto action = it.enter;  // a copy, as for actions
            action();
        }
        break;
    case Type::Link:
        if (it.badge == Badge::NA) { gateExperimental(it); break; }
        if (it.fn) it.fn();
        push(it.target);
        break;
    case Type::Info:
        if (it.badge == Badge::NA) gateExperimental(it);
        break;
    default: break;
    }
}

// Key Bindings' pick (0.11.0) on a copy of a row (Favorites, Search All, 0.13.0): the original is the one bound.
void pickDone(int menu, int index) {
    auto done = std::move(g_pick);
    g_pick = nullptr;
    const Item& it = get(menu).items[size_t(index)];
    if (it.ref) {
        int at = -1;
        const int page = findRef(*it.ref, &at, nullptr);
        if (page < 0 || at < 0) {
            util::notify("Open that row's own page and pick it there");
            g_pick = std::move(done);  // still picking
            return;
        }
        menu = page, index = at;
    }
    done(menu, index);
}
// 0.13.0: one of the menu's own keys pressed (not a hotkey's): / Search All, = add or take off a favorite.
bool menuKey(int vk1, int vk2) {
    return (g_pressedNow[vk1] && !hotkeyUsesKey(vk1)) || (g_pressedNow[vk2] && !hotkeyUsesKey(vk2));
}

void navigate() {
    if (g_nav.empty()) return;
    if (!g_pick && !g_capturing && menuKey(VK_OEM_2, VK_DIVIDE)) {  // / : Search All, typing
        search::open(true);
        return;
    }
    // = (Add / Remove Favorite in Settings > Hotkeys, or its pad combo; Num + too): this row (a page's link: the page)
    if (!g_pick && !g_capturing && (hotkeyPressed(Hotkey::FavoriteRow) || menuKey(VK_ADD, VK_ADD))) {
        if (g_down[VK_SHIFT] || g_down[VK_LSHIFT] || g_down[VK_RSHIFT]) favorites::toggleCurrentPage();  // Shift+= : this page
        else favorites::toggleSelected();
        return;
    }
    Frame& f = g_nav.back();
    std::vector<Item>& items = get(f.menu).items;
    const int n = int(items.size());
    // Shift+Up / Shift+Down on a page that can be reordered (Favorites): the row moves.
    const bool shift = g_down[VK_SHIFT] || g_down[VK_LSHIFT] || g_down[VK_RSHIFT];
    if (n > 0 && shift && get(f.menu).reorder && (g_btn[B_UP].fired || g_btn[B_DOWN].fired)) {
        const int to = f.sel + (g_btn[B_UP].fired ? -1 : 1);
        auto reorder = get(f.menu).reorder;  // a copy: it rebuilds the page
        if (to >= 0 && to < n && reorder(f.sel, to)) {
            Frame& now = g_nav.back();
            now.sel = to;
            clampScroll(now, int(get(now.menu).items.size()));
        }
        return;
    }
    if (n > 0) {
        const int selBefore = f.sel;
        if (g_btn[B_UP].fired) {
            if (f.sel > 0) f.sel--;
            else if (g_btn[B_UP].pressed) { f.sel = n - 1; g_snap = true; }
        }
        if (g_btn[B_DOWN].fired) {
            if (f.sel < n - 1) f.sel++;
            else if (g_btn[B_DOWN].pressed) { f.sel = 0; g_snap = true; }
        }
        clampScroll(f, n);
        if (f.sel != selBefore) playSfx(SfxNav);
        Item& it = items[size_t(f.sel)];
        // A row with a second action (Menu::right): one press of Right runs it, held Right doesn't repeat it, and Right
        // doesn't page that row's list.
        // Picking a row for a key binding (0.11.0): Right on a link binds its page (the key opens the menu there).
        if (g_pick && it.type == Type::Link && g_btn[B_RIGHT].pressed && !g_btn[B_SELECT].pressed) {
            pickDone(f.menu, f.sel);
            return;
        }
        if (it.onRight && g_btn[B_RIGHT].pressed && !g_btn[B_SELECT].pressed) {
            if (gateExperimental(it)) {
                auto action = it.onRight;  // a copy: the action may rebuild the menu, which replaces this item
                action();
            }
            return;
        }
        if (it.adjustable()) {
            // One of the two: an adjustment may refresh the page, and `it` is gone after that.
            if (g_btn[B_LEFT].fired) adjust(it, -1);
            else if (g_btn[B_RIGHT].fired) adjust(it, +1);
        } else if (n > th::MaxVisible) {
            // Long lists: Left / Right jump a page.
            int page = th::MaxVisible - 1;
            const int pageBefore = f.sel;
            if (g_btn[B_LEFT].fired) { f.sel = std::max(0, f.sel - page); g_snap = true; }
            if (!it.onRight && g_btn[B_RIGHT].fired) { f.sel = std::min(n - 1, f.sel + page); g_snap = true; }
            clampScroll(f, n);
            if (f.sel != pageBefore) playSfx(SfxNav);
        }
        if (g_btn[B_SELECT].pressed && g_pick && items[size_t(f.sel)].type != Type::Link) {
            pickDone(f.menu, f.sel);  // Key Bindings: this row is the one to bind, not to run
            return;
        }
        if (g_btn[B_SELECT].pressed) { activate(items[size_t(f.sel)]); return; }  // may push / pop
    }
    if (g_btn[B_BACK].pressed) pop();
}
std::string valueText(const Item& it);  // Rendering, below

}  // namespace

// Key Bindings (0.11.0): a row run from outside the menu, the way the menu would run it. An action runs, a switch flips,
// a list steps to its next option (or does what Enter does on it), a number steps up (back to its lowest past its
// highest), a link opens the menu on its page. Info rows can't be run. Something the row starts that needs the menu (a
// name to type, a key to press, a page it opens) opens the menu.
bool runnable(const Item& it) { return it.type != Type::Info; }
bool runRow(int menu, int index) {
    if (menu < 0 || menu >= menuCount()) return false;
    std::vector<Item>& items = get(menu).items;
    if (index < 0 || index >= int(items.size())) return false;
    Item& it = items[size_t(index)];
    if (!runnable(it)) return false;
    const std::string label = it.label, key = it.key;
    const size_t navBefore = g_nav.size();
    // The value after a change, read from the row as it is then (a change can rebuild its page).
    auto valueNow = [&]() -> std::string {
        std::vector<Item>& now = get(menu).items;
        if (index >= int(now.size()) || now[size_t(index)].key != key) return std::string();
        const Item& r = now[size_t(index)];
        if (r.type == Type::Toggle) return i18n::tr(*r.b ? "on" : "off");
        return valueText(r);
    };
    auto say = [&] {
        const std::string v = valueNow();
        if (!v.empty()) util::notify("%s: %s", label.c_str(), v.c_str());
    };
    switch (it.type) {
    case Type::Action: activate(it); break;
    case Type::Toggle:
        if (!gateExperimental(it)) break;
        adjust(it, +1);  // may rebuild the page: `it` may be gone after this
        say();
        break;
    case Type::List: {
        if (it.enter) { activate(it); break; }
        if (!gateExperimental(it)) break;
        const int n = int(it.opts.size());
        if (n <= 0) break;
        adjust(it, !it.wrap && *it.i >= n - 1 ? -(n - 1) : +1);  // a list that stops at its ends: back to the first
        say();
        break;
    }
    case Type::Int: {
        if (it.enter) { activate(it); break; }
        if (!gateExperimental(it)) break;
        adjust(it, rowstep::lastInt(*it.i, std::max(1, it.istep), it.imax) ? rowstep::kToStart : +1);
        say();
        break;
    }
    case Type::Float: {
        if (!gateExperimental(it)) break;
        adjust(it, rowstep::lastFloat(*it.f, it.fstep > 0 ? it.fstep : 1.f, it.fmax) ? rowstep::kToStart : +1);
        say();
        break;
    }
    case Type::Link: {
        if (it.badge == Badge::NA) { gateExperimental(it); break; }
        const int target = it.target;
        if (target < 0 || target >= menuCount()) return false;
        if (it.fn) { auto before = it.fn; before(); }
        if (!g_open) open();
        if (currentMenu() != target) push(target);
        break;
    }
    default: return false;
    }
    // A row that asks for a name or a key (the menu opens on the row), or opens a page of its own (on that page).
    const bool opened = g_nav.size() > navBefore;  // the row pushed a page
    if (!g_open && (textInputActive() || g_capturing || g_pick || opened)) {
        if (!opened && currentMenu() != menu) push(menu);
        if (g_nav.empty()) push(0);
        if (currentMenu() == menu && index < int(get(menu).items.size())) {
            g_nav.back().sel = index;
            clampScroll(g_nav.back(), int(get(menu).items.size()));
        }
        g_open = true;
        g_snap = true;
    }
    return true;
}

// ---- Favorites and Search All (0.13.0) -------------------------------------------------------------------------
namespace {
// A key as kept in settings.ini may have had | = and line ends made spaces (Favorites, Key Bindings): equal then too.
bool sameKey(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        const char x = a[i], y = b[i];
        if (x == y) continue;
        const bool xs = x == '|' || x == '=' || x == '\n' || x == '\r', ys = y == '|' || y == '=' || y == '\n' || y == '\r';
        if (!((xs && y == ' ') || (ys && x == ' '))) return false;
    }
    return true;
}
int linkByKey(const std::vector<Item>& items, const std::string& key) {
    for (size_t i = 0; i < items.size(); ++i)
        if (items[i].type == Type::Link && sameKey(items[i].key, key)) return int(i);
    return -1;
}
int rowByKey(const std::vector<Item>& items, const std::string& key) {
    for (size_t i = 0; i < items.size(); ++i)
        if (sameKey(items[i].key, key)) return int(i);
    return -1;
}
// Builds a dynamic page's rows now, once a frame (findRef of many rows on one page builds it once).
void buildOnce(int id) {
    Menu& m = get(id);
    if (!m.rebuild || std::find(g_building.begin(), g_building.end(), id) != g_building.end()) return;
    if (g_builtAt.size() < g_menus.size()) g_builtAt.resize(g_menus.size(), 0);
    if (g_builtAt[size_t(id)] == g_frameNo) return;
    g_builtAt[size_t(id)] = g_frameNo;
    runRebuild(id);
}
// A page by its name (a reference without a chain): a page built once first, then one built when opened.
int pageByName(const std::string& name) {
    for (int pass = 0; pass < 2; ++pass)
        for (int id = 0; id < int(g_menus.size()); ++id)
            if (bool(g_menus[size_t(id)].rebuild) == (pass == 1) && (sameKey(pageName(id), name) || sameKey(g_menus[size_t(id)].title, name)))
                return id;
    return -1;
}
}  // namespace

// ---- the picture card (0.13.0; kipavy's side card from pull request #221, drawn from memory) ----
namespace {
std::map<std::string, std::function<bool(const std::string&, Card*)>> g_cardFill;
struct CardShown { std::string key; int tex = -1; double since = 0; };
CardShown g_cardShown;
}  // namespace
void cardFor(const char* kind, std::function<bool(const std::string& id, Card* out)> fill) { g_cardFill[kind] = std::move(fill); }

int selected() {
    if (g_nav.empty()) return -1;
    const Frame& f = g_nav.back();
    return f.sel >= 0 && f.sel < int(get(f.menu).items.size()) ? f.sel : -1;
}
void select(int index) {
    if (g_nav.empty()) return;
    Frame& f = g_nav.back();
    const int n = int(get(f.menu).items.size());
    if (n <= 0) return;
    f.sel = std::max(0, std::min(n - 1, index));
    clampScroll(f, n);
    g_snap = true;
}
// The page shown, as the link that opens it (0.13.0: Shift+= adds the page you're on to Favorites): the links pressed to
// reach its parent, the parent's name and the link's key. False on the Main Menu, or when how it was reached isn't known.
bool currentPageRef(RowRef* out) {
    if (g_nav.empty()) return false;
    const Frame& f = g_nav.back();
    if (!f.chain || f.chain->empty()) return false;
    int page = 0;  // the parent: follow the links but the last (by their targets: nothing runs, nothing is built)
    for (size_t i = 0; i + 1 < f.chain->size(); ++i) {
        const int li = linkByKey(get(page).items, (*f.chain)[i]);
        if (li < 0) return false;
        page = get(page).items[size_t(li)].target;
        if (page < 0 || page >= int(g_menus.size())) return false;
    }
    RowRef r;
    r.chain.assign(f.chain->begin(), f.chain->end() - 1);
    r.page = pageName(page);
    r.key = f.chain->back();
    *out = std::move(r);
    return true;
}
bool currentRef(RowRef* out) {
    const int sel = selected();
    if (sel < 0) return false;
    const Frame& f = g_nav.back();
    const Menu& m = get(f.menu);
    const Item& it = m.items[size_t(sel)];
    if (it.ref) {
        *out = *it.ref;
        return true;
    }
    if (m.copies || it.key.empty()) return false;  // a page's own rows of Favorites / Search All
    RowRef r;
    r.page = pageName(f.menu);
    r.key = it.key;
    if (f.chain) r.chain = *f.chain;
    else r.chainKnown = false;
    *out = std::move(r);
    return true;
}
int findRef(const RowRef& r, int* index, bool* live, bool* setupOut) {
    if (index) *index = -1;
    if (live) *live = false;
    if (setupOut) *setupOut = false;
    if (r.key.empty()) return -1;
    int page = -1;
    bool setup = false;  // a link on the way sets something up first (a category): the rows behind it need it
    if (r.chainKnown) {
        page = 0;
        for (const std::string& k : r.chain) {
            if (!setup) buildOnce(page);  // rows that depend only on the game's state: built afresh
            const std::vector<Item>& items = get(page).items;
            const int li = linkByKey(items, k);
            if (li < 0) return -1;
            const Item& link = items[size_t(li)];
            if (link.fn) setup = true;
            page = link.target;
            if (page < 0 || page >= int(g_menus.size())) return -1;
        }
        if (!setup) buildOnce(page);
    } else {
        page = pageByName(r.page);
        if (page < 0) return -1;
        setup = true;  // opened by an action: what it set up isn't known
    }
    const int i = rowByKey(get(page).items, r.key);
    if (index) *index = i;
    if (live) *live = i >= 0 && !setup;
    if (setupOut) *setupOut = setup;
    return page;
}
bool goToRef(const RowRef& r, bool run) {
    if (!g_open) open();
    textInputStop();
    g_nav.clear();
    push(0);
    // 0.14.5 (#364): where a favorite or a search result couldn't be reached, in ViceHook.log (a clothing favorite that
    // did nothing until its category had been opened once said only "Couldn't find it in the menu").
    auto lost = [&](const char* why, const std::string& what) {
        util::log("menu: couldn't reach \"%s\" (page %s, %zu link(s) on the way): %s \"%s\" on page %s (%zu rows)",
                  r.key.c_str(), r.page.c_str(), r.chain.size(), why, what.c_str(), get(g_nav.back().menu).title.c_str(),
                  get(g_nav.back().menu).items.size());
        return false;
    };
    if (r.chainKnown) {
        for (const std::string& k : r.chain) {
            Frame& f = g_nav.back();
            std::vector<Item>& items = get(f.menu).items;
            const int li = linkByKey(items, k);
            if (li < 0) return lost("no link", k);
            f.sel = li;
            clampScroll(f, int(items.size()));
            Item& link = items[size_t(li)];
            const int target = link.target;
            if (!link.offWhy.empty()) { gateExperimental(link); return true; }  // found, and off: it says why, on that link
            if (link.badge == Badge::NA || !gateExperimental(link)) return lost("can't open (N/A or experimental) link", k);
            activate(link);  // what the link sets up, then its page
            if (g_nav.back().menu != target) return lost("another page opened from link", k);
        }
    } else {
        const int page = pageByName(r.page);
        if (page < 0) return lost("no page named", r.page);
        if (page != 0) push(page);
    }
    Frame& f = g_nav.back();
    std::vector<Item>& items = get(f.menu).items;
    const int i = rowByKey(items, r.key);
    if (i < 0) return lost("no row", r.key);
    f.sel = i;
    clampScroll(f, int(items.size()));
    g_snap = true;
    if (run) activate(items[size_t(i)]);
    return true;
}
bool runItem(Item& it) {
    if (it.type == Type::Info && it.badge != Badge::NA) return false;
    activate(it);
    return true;
}
bool hotkeyUsesKey(int vk) {
    if (vk <= 0 || vk >= 256) return false;
    if (noclip::ownsKey(vk)) return true;  // the Noclip speed keys are a hotkey's only while flying
    for (int j = 0; j < int(Hotkey::Count); ++j)
        if (!noclipSpeedKey(Hotkey(j)) && hotkey(Hotkey(j)) == vk) return true;
    return false;
}

namespace {

// ---------------------------------------------------------------------------------------------
//  Rendering
// ---------------------------------------------------------------------------------------------
std::string valueText(const Item& it) {
    switch (it.type) {
    case Type::Int: return it.value ? it.value() : util::fmt(it.fmt ? it.fmt : "%d", *it.i);  // value: words (Pill, Auto)
    case Type::Float: return it.value ? it.value() : util::fmt(it.fmt ? it.fmt : "%.2f", *it.f);
    case Type::List: {
        if (it.opts.empty()) return "-";
        const std::string& o = it.opts[size_t(*it.i) % it.opts.size()];
        // 0.12.1: key names (Spooner > Controls) as on the key; translated, "Down" was 倒地 (a downed bodyguard) in Chinese
        return it.rawOpts && o != "None" ? o : i18n::tr(o);
    }
    default: return it.value ? it.value() : std::string();
    }
}
float fraction(const Item& it) {
    if (it.type == Type::Int) return rowstep::share(*it.i, it.imin, it.imax);
    if (it.type == Type::Float) return rowstep::share(*it.f, it.fmin, it.fmax);
    return 0.f;
}

// A tag (EXP, N/A, NEW): its colour tinted behind it with a bar of it on the left, or badge_* (0.13.5): a rounded
// pill (badge_radius), its own fill, text colour, size and case.
void badge(const char* txt, float right, float cy, uint32_t col, uint32_t textCol = 0) {
    const Style& b = S(PBadge);
    if (!b.visible) return;
    PartAlpha pa(b);
    const std::string t = cased(txt, b.textCase);
    const float size = b.has(QTextSize) ? b.textSize : th::TextSmall;
    float w = estW(t, size) + PX(10), h = b.size >= 0.f ? PY(px1080(b.size)) : PY(16);
    if (b.rounded() || b.hasFill() || (b.borderColor & 0xFF) || b.image >= 0) {
        Style bg = b;
        bg.margin[0] = bg.margin[1] = 0.f;
        if (!b.hasFill() && b.image < 0) bg.grad = 0, bg.color = WithA(col, 0x30);
        drawShadow(bg, right - w, cy - h * 0.5f, w, h);
        drawFill(bg, right - w, cy - h * 0.5f, w, h);
        drawPicture(bg, right - w, cy - h * 0.5f, w, h);  // badge_image (0.13.5: a GIF plays)
        drawBorder(bg, right - w, cy - h * 0.5f, w, h);
        if (!b.rounded()) rect(right - w, cy - h * 0.5f, PX(2), h, col);
    } else {
        rect(right - w, cy - h * 0.5f, w, h, WithA(col, 0x30));
        rect(right - w, cy - h * 0.5f, PX(2), h, col);
    }
    text(t, right - w * 0.5f + PX(1), cy, size - 0.001f, b.has(QText) ? b.text : textCol ? textCol : col, 1);
}

// The arrows (< > of lists and sliders, > of links): arrow_text on every row where the theme sets it, else muted, and the
// accent on the selected row.
uint32_t arrowColour(bool sel, uint32_t acc) {
    const Style& a = S(PArrow);
    return a.has(QText) ? a.text : sel ? acc : th::TextMuted;
}
void arrow(const char* glyph, float x, float cy, uint32_t c, int align) {
    const Style& a = S(PArrow);
    if (!a.visible) return;
    PartAlpha pa(a);
    text(glyph, x, cy, a.has(QTextSize) ? a.textSize : th::TextRow, c, align);
}

// A colour chip (Item::swatch): see-through colours over a small checkerboard, in a thin frame.
float drawSwatch(uint32_t c, float right, float cy) {
    if (c == 0) return right;  // no colour at all (None, nothing copied): no chip, the value says so
    const float w = PX(24), h = std::max(PY(8), th::RowH * 0.44f), x = right - w, y = cy - h * 0.5f;
    rect(x - PX(1), y - PY(1), w + PX(2), h + PY(2), WithA(th::TextMuted, 0x90));
    if ((c & 0xFFu) != 0xFFu) {
        for (int i = 0; i < 4; ++i)
            for (int j = 0; j < 2; ++j)
                rect(x + w * 0.25f * float(i), y + h * 0.5f * float(j), w * 0.25f, h * 0.5f, ((i + j) & 1) ? 0x9A9A9AFFu : 0x5A5A5AFFu);
    }
    if (c & 0xFFu) rect(x, y, w, h, c);
    return x - PX(8);
}

// Draws the right side of a row; returns where the label must end.
float drawValue(const Item& it, float right, float rowY, float cy, bool sel) {
    const uint32_t acc = accent();
    float end = right;
    if (it.badge == Badge::NA) {
        const std::string na = !it.offWhy.empty() && it.offWhy == i18n::tr(kSoon) ? i18n::tr("COMING SOON") : i18n::tr("N/A");
        badge(na.c_str(), right, cy, th::NA);
        return right - std::max(PX(52), estW(na, th::TextSmall) + PX(18));  // a longer translation (N/D, Н/Д...)
    }
    switch (it.type) {
    case Type::Toggle: {
        // toggle_*: the track (its colour when off); toggle_on / toggle_off: each state's colour (the knob, the word, and
        // the track tinted with it when on). toggle_size: the track's height in pixels, toggle_width its width;
        // toggle_radius rounds both; toggle_text = none hides ON / OFF. Pictures (0.13.5): toggle_image over every track
        // (the knob on top); toggle_on_image / toggle_off_image the whole switch in that state (no knob over it).
        const Style &tg = S(PToggle), &tOn = S(PToggleOn), &tOff = S(PToggleOff);
        const bool on = *it.b;
        const Style& statePic = on ? tOn : tOff;
        const bool wholePic = statePic.image >= 0;
        auto drawTogglePic = [&](const Style& shape, float px, float py, float pw, float ph) {
            const Style& src = wholePic ? statePic : tg;
            if (src.image < 0) return;
            Style pic = src;
            pic.margin[0] = pic.margin[1] = 0.f;
            for (int c = 0; c < 4; ++c) pic.radius[c] = shape.radius[c];
            drawPicture(pic, px, py, pw, ph);
        };
        const uint32_t stateCol = on ? tOn.color : tOff.color;
        float tw = PX(30), tht = PY(14);
        if (tg.size >= 0.f) tht = PY(px1080(tg.size)), tw = PX(px1080(tg.size) * 2.15f);
        if (tg.width >= 0.f) tw = PX(px1080(tg.width));
        const float tx = right - tw, ty = cy - tht * 0.5f;
        if (tg.visible) {
            PartAlpha pa(tg);
            const uint32_t track = on ? WithA(tOn.color, 0x48) : tg.color;
            if (tg.rounded() && havePoly()) {
                Style t = tg;
                t.margin[0] = t.margin[1] = 0.f, t.grad = 0, t.color = track, t.image = -1;
                drawShadow(t, tx, ty, tw, tht);
                drawFill(t, tx, ty, tw, tht);
                drawTogglePic(t, tx, ty, tw, tht);
                drawBorder(t, tx, ty, tw, tht);
                if (!wholePic) {
                    const float gapY = std::max(PY(1.f), tht * 0.15f), kh = tht - gapY * 2.f, kw = kh * (g_winH / g_winW);
                    Style k = t;
                    k.color = stateCol, k.borderColor = 0, k.shadowColor = 0;
                    for (int c = 0; c < 4; ++c) k.radius[c] = std::max(0.f, t.radius[c] - gapY * 1080.f);
                    drawFill(k, on ? tx + tw - kw - gapY * (g_winH / g_winW) : tx + gapY * (g_winH / g_winW), cy - kh * 0.5f, kw, kh);
                }
            } else {
                drawShadow(tg, tx, ty, tw, tht);
                rect(tx, ty, tw, tht, track);
                drawTogglePic(tg, tx, ty, tw, tht);
                if (!wholePic) {
                    rect(tx, ty, tw, PY(1), on ? WithA(tOn.color, 0x90) : 0xFFFFFF18);
                    const float kw = tw * (12.f / 30.f), kh = tht * (10.f / 14.f), gap = tw * (2.f / 30.f);
                    if (tg.size < 0.f && tg.width < 0.f)  // today's: exactly as before
                        rect(on ? tx + tw - PX(12) - PX(2) : tx + PX(2), cy - PY(10) * 0.5f, PX(12), PY(10), stateCol);
                    else
                        rect(on ? tx + tw - kw - gap : tx + gap, cy - kh * 0.5f, kw, kh, stateCol);
                }
                drawBorder(tg, tx, ty, tw, tht);
            }
        }
        const Style& ts = on ? tOn : tOff;
        const uint32_t wordCol = ts.has(QText) ? ts.text : tg.has(QText) ? tg.text : stateCol;
        const float tx2 = tg.visible ? tx - PX(8) : right;
        if (wordCol & 0xFF) {
            const std::string state = cased(i18n::tr(on ? "ON" : "OFF"), tg.textCase);
            const float size = tg.has(QTextSize) ? tg.textSize : th::TextSmall;
            text(state, tx2, cy, size, wordCol, 2);
            end = tx2 - estW(state, size) - PX(8);
        } else {
            end = tx2;
        }
        break;
    }
    case Type::Int:
    case Type::Float: {
        // slider_*: the track (and the value's text: slider_text); slider_fill: how far along; slider_knob: a knob at the
        // fill's end (none unless the theme gives it a colour, size or visible = 1). slider_size: the track's thickness.
        const Style &sl = S(PSlider), &sf = S(PSliderFill), &sk = S(PSliderKnob);
        // #211: a value in words (a gear, a mode, a pressure) widens the box to fit it, then shrinks the text if it must.
        const std::string label = valueText(it);
        float bw = sl.width >= 0.f ? PX(px1080(sl.width)) : th::SliderBoxW, font = th::TextRow;
        if (it.type == Type::Int && it.value) {
            const float width = estW(label, font);
            bw = std::clamp(width + PX(32), bw, std::max(bw, th::ListBoxW + PX(32)));
            if (width > bw - PX(28)) font *= (bw - PX(28)) / width;
        }
        float bx = right - bw, t = fraction(it);
        uint32_t chev = arrowColour(sel, acc);
        arrow("<", bx, cy, t <= 0.0001f ? WithA(chev, 0x40) : chev, 0);
        arrow(">", right, cy, t >= 0.9999f ? WithA(chev, 0x40) : chev, 2);
        text(label, bx + bw * 0.5f, cy, font, sl.has(QText) ? sl.text : sel ? th::TextSel : th::Text, 1);
        float barX = bx + PX(14), barW = bw - PX(28), barY = rowY + th::RowH - PY(5), barH = PY(2);
        if (sl.size >= 0.f) barH = PY(std::max(1.f, std::round(px1080(sl.size)))), barY = rowY + th::RowH - PY(3) - barH;
        if (sl.visible) {
            PartAlpha pa(sl);
            Style track = sl;
            track.margin[0] = track.margin[1] = 0.f;
            drawBox(track, barX, barY, barW, barH);
        }
        Style fill = sf;
        fill.margin[0] = fill.margin[1] = 0.f;
        if (!sel) fill.color = dimmed(fill.color, 0x70), fill.a = dimmed(fill.a, 0x70), fill.b = dimmed(fill.b, 0x70);
        const float fw = std::max(PX(2), barW * t);
        if (fill.visible) {
            PartAlpha pa(sf);
            if (!fill.rounded() && !fill.grad && fill.image < 0 && !(fill.shadowColor & 0xFF) && !(fill.borderColor & 0xFF))
                rect(barX, barY, fw, barH, fill.color);  // today's
            else
                drawBox(fill, barX, barY, fw, barH);
        }
        const bool knob = sk.visible || sk.has(QColor) || sk.size >= 0.f;
        if (knob) {
            PartAlpha pa(sk);
            Style k = sk;
            k.visible = true, k.margin[0] = k.margin[1] = 0.f;
            const float kp = PY(px1080(sk.size >= 0.f ? sk.size : 9.f)), kwid = kp * (g_winH / g_winW);
            drawBox(k, barX + fw - kwid * 0.5f, barY + barH * 0.5f - kp * 0.5f, kwid, kp);
        }
        end = bx - PX(8);
        break;
    }
    case Type::List: {
        // list_*: a box behind the value (none by default), list_width its width in pixels, list_text the value's colour
        const Style& ls = S(PList);
        float bw = ls.width >= 0.f ? PX(px1080(ls.width)) : th::ListBoxW, bx = right - bw;
        if (ls.visible && ls.hasBox()) {
            PartAlpha pa(ls);
            drawBox(ls, bx - PX(4), rowY + th::RowH * 0.14f, bw + PX(8), th::RowH * 0.72f);
        }
        uint32_t chev = arrowColour(sel, acc);
        arrow("<", bx, cy, chev, 0);
        arrow(">", right, cy, chev, 2);
        text(fit(valueText(it), bw - PX(30), th::TextRow), bx + bw * 0.5f, cy, th::TextRow,
             ls.has(QText) ? ls.text : sel ? th::TextSel : th::Text, 1);
        end = bx - PX(8);
        break;
    }
    case Type::Link: {
        // selected_arrow: the > of the selected link row (left out: arrow_text, else the accent)
        arrow(">", right, cy, sel && th::SelectedArrow ? th::SelectedArrow : arrowColour(sel, acc), 2);
        end = right - PX(18);
        if (it.swatch) end = drawSwatch(it.swatch(), end, cy);
        std::string v = it.value ? it.value() : std::string();
        if (!v.empty()) {
            text(v, end, cy, th::TextSmall, th::TextMuted, 2);
            end -= estW(v, th::TextSmall) + PX(8);
        }
        break;
    }
    case Type::Action:
    case Type::Info: {
        float r = right;
        if (it.swatch) r = end = drawSwatch(it.swatch(), right, cy);
        std::string v = it.value ? it.value() : std::string();
        if (!v.empty()) {
            v = fit(v, th::ListBoxW + PX(20), th::TextSmall);
            text(v, r, cy, th::TextSmall, it.type == Type::Info ? th::TextDim : th::TextMuted, 2);
            end = r - estW(v, th::TextSmall) - PX(8);
        }
        break;
    }
    }
    if (it.badge == Badge::Exp) {
        const std::string exp = i18n::tr("EXP");
        badge(exp.c_str(), end, cy, th::Exp);
        end -= std::max(PX(44), estW(exp, th::TextSmall) + PX(18));  // a longer translation (DENEYSEL), PR #51
    }
    return end;
}

std::string breadcrumb(float maxW, float size, uint8_t textCase) {
    std::vector<std::string> parts;
    for (size_t i = 0; i < g_nav.size(); ++i)
        parts.push_back(cased(i == 0 ? i18n::tr("HOME") : i18n::heading(get(g_nav[i].menu).title), textCase));
    auto join = [&](size_t from) {
        std::string s = from > 0 ? "... > " : "";
        for (size_t i = from; i < parts.size(); ++i) s += (i > from ? "  >  " : "") + parts[i];
        return s;
    };
    size_t first = 0;
    std::string s = join(first);
    while (first + 1 < parts.size() && estW(s, size) > maxW) s = join(++first);
    return fit(s, maxW, size);
}

// A key hint in the footer: footer_text (a hint that does nothing now: that colour at 44% of its alpha; today's look
// without footer_text: text_muted at 0x70).
void footerCell(const char* t, float x, float w, float cy, bool active) {
    const Style& s = S(PFooter);
    const uint32_t idle = s.has(QText) ? WithA(s.text, (s.text & 0xFF) * 0x70 / 0xFF) : WithA(th::TextMuted, 0x70);
    label(cased(t, s.textCase), x + w * 0.5f, cy, s.textSize, active ? s.text : idle, s.textShadow, 1);
}

// ---- Christmas (Limited) -------------------------------------------------------------------
namespace xmas {
constexpr uint32_t Gold = 0xFFD36BFF;

float frac(float v) { return v - std::floor(v); }
float hash(int i) { return frac(std::sin(float(i) * 12.9898f) * 43758.5453f); }

// Snowflakes drifting down inside a box. The overlay repaints the whole screen-sized layer whenever the draw
// list changes, so the snow moves on a 20 Hz clock, not every frame: at most 20 repaints a second for it,
// and flakes this slow (12-30 px/s) still move about a pixel a step.
void snow(float x, float y, float w, float h, int count, uint32_t alpha) {
    const float t = float(std::floor(util::now() * animHz()) / animHz());
    for (int i = 0; i < count; ++i) {
        const float speed = 0.10f + hash(i * 3 + 1) * 0.16f;
        const float fy = frac(hash(i) + t * speed);
        const float fx = frac(hash(i * 7 + 2) + 0.025f * std::sin(t * (0.8f + hash(i) * 0.9f) + float(i)));
        const float s = hash(i * 5 + 3) > 0.75f ? 3.f : 2.f;
        const uint32_t a = uint32_t(float(alpha) * (fy < 0.15f ? fy / 0.15f : fy > 0.85f ? (1.f - fy) / 0.15f : 1.f));
        rect(x + fx * w, y + fy * (h - PY(s)), PX(s), PY(s), WithA(0xFFFFFFFF, a));
    }
}

// Snow lying on the banner's top edge, with a few uneven drifts (without data\xmas: the rectangles).
void snowCap(float x, float y, float w) {
    rect(x, y, w, PY(3), 0xF4F8FFF0);
    const int n = std::max(6, int(w / PX(26)));
    for (int i = 0; i < n; ++i) {
        const float bw = PX(10.f + hash(i + 40) * 22.f), bh = PY(1.f + hash(i + 80) * 3.f);
        const float bx = x + (w - bw) * float(i) / float(n - 1);
        rect(bx, y + PY(3), bw, bh, 0xE8F0FFD8);
        rect(bx + bw * 0.2f, y + PY(3) + bh, bw * 0.6f, PY(1), 0xE8F0FF70);
    }
}

// ---- The holiday banner (0.11.0) ----------------------------------------------------------------------------------
// Pictures drawn for it (tools\gen_xmas_sprites.py, nothing downloaded), in Kerosene\xmas: two layers of snow (soft
// flakes far off, turning crystal flakes near), bokeh lights and twinkling stars behind the logo, two swags of string
// lights framing it with holly where they hang, snow with icicles on the top edge, and a candy-cane edge at the bottom.
// Everything moves on the snow's 20 Hz clock, so the overlay
// repaints at most 20 times a second for it, as before, and Snow off stops all of it (the lights stay lit, nothing
// moves: the menu is still). About 120 draws, sizes from the banner's height so they scale with the resolution. A
// missing picture: the plain rectangles above.
enum { Colours = 5 };  // red, gold, green, blue, white
struct Sprites {
    int flake[4], dot, bulb[Colours], glow[Colours], bokeh[3], star, holly[2], cap, stripe;
    bool ok = false;
};
const Sprites& sprites() {
    static Sprites s;
    static bool tried = false;
    if (tried) return s;
    tried = true;
    static const char* const kCol[Colours] = {"red", "gold", "green", "blue", "white"};
    int missing = 0;
    auto load = [&](const std::string& name) {
        const int t = loadTexture("xmas\\" + name + ".png");
        missing += t < 0;
        return t;
    };
    for (int i = 0; i < 4; ++i) s.flake[i] = load(util::fmt("flake_%d", i));
    s.dot = load("dot");
    for (int i = 0; i < Colours; ++i) {
        s.bulb[i] = load(std::string("bulb_") + kCol[i]);
        s.glow[i] = load(std::string("glow_") + kCol[i]);
    }
    s.bokeh[0] = load("bokeh_red");
    s.bokeh[1] = load("bokeh_gold");
    s.bokeh[2] = load("bokeh_green");
    s.star = load("star");
    s.holly[0] = load("holly_left");
    s.holly[1] = load("holly_right");
    s.cap = load("snowcap");
    s.stripe = load("stripe");
    s.ok = missing == 0;
    util::log(s.ok ? "xmas: the holiday banner's pictures loaded" : "xmas: %d picture(s) missing from Aerosine\\xmas: plain snow", missing);
    return s;
}
bool fancy() { return sprites().ok; }

// The clock everything moves on: the snow's 20 Hz steps, or still (0) with Snow off.
float clock(bool moving) { return moving ? float(std::floor(util::now() * animHz()) / animHz()) : 0.f; }

// The banner's box: the overlay doesn't clip, so every picture is kept inside it.
float g_bx = 0.f, g_by = 0.f, g_bw = 0.f, g_bh = 0.f;
// A picture `hh` tall (screen height units) whose source is aspect (w / h) wide, centred on cx, cy, moved in to stay
// inside the banner.
void sprite(int tex, float cx, float cy, float hh, float aspect, float opacity) {
    if (opacity <= 0.004f) return;
    const float ww = hh * aspect * (g_winH / g_winW);
    const float l = std::clamp(cx - ww * 0.5f, g_bx, std::max(g_bx, g_bx + g_bw - ww));
    const float t = std::clamp(cy - hh * 0.5f, g_by, std::max(g_by, g_by + g_bh - hh));
    drawImage(tex, l, t, ww, hh, std::min(1.f, opacity) * g_alpha);
}

// Behind the logo: bokeh lights drifting slowly, and stars twinkling.
void backdrop(float x, float y, float w, float bh, float t) {
    const Sprites& s = sprites();
    static const float kBokeh[6][4] = {  // x, y (of the banner), size (of its height), colour
        {0.10f, 0.55f, 0.70f, 1}, {0.33f, 0.35f, 0.55f, 0}, {0.52f, 0.62f, 0.62f, 2}, {0.70f, 0.38f, 0.50f, 1},
        {0.90f, 0.55f, 0.66f, 0}, {0.20f, 0.30f, 0.40f, 2}};
    for (int i = 0; i < 6; ++i) {
        const float* b = kBokeh[i];
        const float dx = 0.02f * std::sin(t * 0.11f + float(i) * 1.7f), dy = 0.05f * std::sin(t * 0.07f + float(i));
        const float a = 0.17f + 0.07f * std::sin(t * 0.35f + float(i) * 2.1f);
        sprite(s.bokeh[int(b[3])], x + (b[0] + dx) * w, y + (b[1] + dy) * bh, b[2] * bh, 1.f, a);
    }
    static const float kStars[8][3] = {{0.05f, 0.35f, 0.14f}, {0.16f, 0.18f, 0.10f}, {0.24f, 0.52f, 0.08f}, {0.38f, 0.20f, 0.09f},
                                       {0.63f, 0.16f, 0.10f}, {0.77f, 0.55f, 0.08f}, {0.86f, 0.22f, 0.13f}, {0.97f, 0.42f, 0.09f}};
    for (int i = 0; i < 8; ++i) {
        const float tw = std::max(0.f, std::sin(t * (0.9f + hash(i + 300) * 1.3f) + hash(i + 200) * 6.28f));
        const float a = t == 0.f ? 0.6f : 0.18f + 0.82f * tw * tw * tw;
        sprite(s.star, x + kStars[i][0] * w, y + kStars[i][1] * bh, kStars[i][2] * bh * (0.8f + 0.2f * tw), 1.f, a);
    }
}

// Snow: far soft flakes, and near crystal flakes turning as they fall (four drawings of a 60-degree turn).
void snowfall(float x, float y, float w, float bh, float t, bool nearLayer) {
    if (t == 0.f) return;
    const Sprites& s = sprites();
    const int n = nearLayer ? 9 : 24;
    for (int i = 0; i < n; ++i) {
        const int k = i + (nearLayer ? 100 : 0);
        const float speed = nearLayer ? 0.20f + hash(k * 3 + 1) * 0.12f : 0.07f + hash(k * 3 + 1) * 0.08f;
        const float fy = frac(hash(k) + t * speed);
        const float sway = (nearLayer ? 0.035f : 0.02f) * std::sin(t * (0.6f + hash(k) * 0.8f) + float(k));
        const float fx = frac(hash(k * 7 + 2) + sway);
        const float edge = fy < 0.12f ? fy / 0.12f : fy > 0.88f ? (1.f - fy) / 0.12f : 1.f;
        if (nearLayer) {
            const float size = (0.10f + hash(k * 5 + 3) * 0.06f) * bh;
            const int frame = int(t * (3.f + hash(k + 9) * 2.f) + float(k)) & 3;
            sprite(s.flake[frame], x + fx * w, y + size * 0.5f + fy * (bh - size), size, 1.f, 0.88f * edge);
        } else {
            const float size = (0.035f + hash(k * 5 + 3) * 0.03f) * bh;
            sprite(s.dot, x + fx * w, y + fy * bh, size, 1.f, 0.65f * edge);
        }
    }
}

// How a light shines: twinkling, chasing, then breathing, 7 s each; still (Snow off): lit.
float lit(int idx, float t) {
    switch (t == 0.f ? -1 : int(t / 7.f) % 3) {
        case 0: return hash(idx * 13 + int(t * 2.5f) * 7) > 0.35f ? 1.f : 0.15f;  // twinkle
        case 1: return ((idx + 100 - int(t * 6.f)) % 3) == 0 ? 1.f : 0.2f;         // chase
        case 2: return 0.55f + 0.45f * std::sin(t * 2.2f + float(idx) * 0.5f);      // breathe
        default: return 0.85f;
    }
}

// Two swags of string lights beside the logo, hung from holly at the top corners.
void lights(float x, float y, float w, float bh, float t) {
    const Sprites& s = sprites();
    constexpr int kPer = 5;
    constexpr float kBulbAspect = 28.f / 44.f;
    const float bulbH = 0.17f * bh, glowH = 0.46f * bh;
    const float wire = PY(1.6f) > 0.0012f * bh ? PY(1.6f) : 0.0012f * bh;
    int idx = 0;
    for (int side = 0; side < 2; ++side) {
        // beside the logo (the middle 52% of the banner), from holly at the top corners
        const float x0 = side ? 0.775f : 0.045f, x1 = side ? 0.955f : 0.225f, y0 = 0.17f, sag = 0.30f;
        // the wire: small squares along the curve
        constexpr int kDots = 26;
        for (int j = 0; j <= kDots; ++j) {
            const float u = float(j) / float(kDots), px = x + (x0 + (x1 - x0) * u) * w;
            const float py = y + (y0 + sag * 4.f * u * (1.f - u)) * bh;
            rect(px - PX(1.f), py - wire * 0.5f, PX(2.f), wire, 0x0E3A1CE6);
        }
        for (int j = 0; j < kPer; ++j, ++idx) {
            const float u = (float(j) + 0.5f) / float(kPer), px = x + (x0 + (x1 - x0) * u) * w;
            const float py = y + (y0 + sag * 4.f * u * (1.f - u)) * bh;
            const float on = lit(idx, t);
            const int c = idx % Colours;
            const float gcy = py + bulbH * 0.62f;
            sprite(s.glow[c], px, gcy, glowH, 1.f, 0.95f * on);
            sprite(s.bulb[c], px, py + bulbH * 0.5f, bulbH, kBulbAspect, 0.55f + 0.45f * on);
        }
    }
    constexpr float kHollyAspect = 144.f / 96.f;
    const float hollyH = 0.44f * bh;
    sprite(s.holly[0], x, y + 0.22f * bh, hollyH, kHollyAspect, 1.f);  // pushed in against the corners
    sprite(s.holly[1], x + w, y + 0.22f * bh, hollyH, kHollyAspect, 1.f);
}

// The snow and icicles on the top edge, and the candy cane along the bottom.
void edges(float x, float y, float w, float bh) {
    const Sprites& s = sprites();
    drawImage(s.cap, x, y, w, 0.21f * bh, g_alpha);
    const float sh = std::max(PY(3.f), 0.035f * bh), natural = sh * (512.f / 12.f) * (g_winH / g_winW);
    const int tiles = std::max(1, int(std::lround(w / natural)));  // whole tiles, a touch wider or narrower
    for (int i = 0; i < tiles; ++i) drawImage(s.stripe, x + w * float(i) / float(tiles), y + bh - sh, w / float(tiles), sh, g_alpha);
}
}  // namespace xmas

// ---- Particles (0.13.5) ----------------------------------------------------------------------------------------------
// particles = snow, rain, sparks, bubbles, stars, confetti or image, particle_count of them in the banner, over the
// whole menu or over the screen while the menu is open (particle_area), at particle_speed and particle_size, in
// particle_color (or each kind's own), falling or rising (particle_direction). Every particle's place is worked out
// from the time alone (no state to keep), on the theme's animation clock: animation_fps steps a second at most, so the
// overlay repaints at most that often for them. Settings > Appearance > Theme Animations off: none.
namespace particles {
using xmas::frac;
using xmas::hash;
// A circle as a polygon (window pixels), or a square where ViceHook has no drawPoly.
void dot(float cx, float cy, float r, uint32_t c) {
    const float px = cx * g_winW, py = cy * g_winH, rp = std::max(0.75f, r);
    if (!havePoly() || rp < 1.6f) return rect(cx - PX(rp), cy - PY(rp), PX(rp * 2.f), PY(rp * 2.f), c);
    c = Faded(c);  // rect() fades its own colour; a polygon's is faded here
    if (!(c & 0xFFu)) return;
    std::vector<float> pts;
    const int n = rp > 6.f ? 14 : 10;
    for (int i = 0; i < n; ++i) {
        const float a = 6.2831853f * float(i) / float(n);
        pts.push_back(px + std::cos(a) * rp), pts.push_back(py + std::sin(a) * rp);
    }
    polyPx(pts, c);
}
void draw(float x, float y, float w, float h, uint32_t acc, uint32_t acc2) {
    const ThemeWide& p = g_wide;
    if (!p.pKind || !settings.themeAnimations || w <= 0.f || h <= 0.f) return;
    const double hz = animHz();
    const float t = float(std::floor(util::now() * hz) / hz);
    const float k = std::max(0.05f, p.pSpeed);
    const float px = px1080(1.f);  // a 1080p pixel in window pixels
    auto edge = [](float f) { return f < 0.12f ? f / 0.12f : f > 0.88f ? (1.f - f) / 0.12f : 1.f; };  // fade in and out
    auto alphaOf = [](uint32_t c, float a) { return (c & 0xFFFFFF00u) | uint32_t(std::max(0.f, std::min(1.f, a)) * float(c & 0xFFu)); };
    const int n = std::max(1, std::min(300, p.pCount));
    switch (p.pKind) {
    case 1: {  // snow
        const uint32_t c = p.pColor ? p.pColor : 0xFFFFFFC8u;
        const bool up = p.pDir < 0;
        for (int i = 0; i < n; ++i) {
            float fy = frac(hash(i) + t * (0.10f + hash(i * 3 + 1) * 0.16f) * k);
            if (up) fy = 1.f - fy;
            const float fx = frac(hash(i * 7 + 2) + 0.025f * std::sin(t * (0.8f + hash(i) * 0.9f) + float(i)));
            const float sz = (p.pSize > 0.f ? p.pSize : (hash(i * 5 + 3) > 0.75f ? 3.f : 2.f)) * px;
            rect(x + fx * (w - PX(sz)), y + fy * (h - PY(sz)), PX(sz), PY(sz), alphaOf(c, edge(up ? 1.f - fy : fy)));
        }
        break;
    }
    case 2: {  // rain: thin streaks, fast
        const uint32_t c = p.pColor ? p.pColor : 0xA8C8FFA0u;
        const bool up = p.pDir < 0;
        for (int i = 0; i < n; ++i) {
            const float len = (p.pSize > 0.f ? p.pSize * 4.f : 9.f + hash(i * 5 + 3) * 9.f) * px;
            float fy = frac(hash(i) + t * (1.0f + hash(i * 3 + 1) * 0.7f) * k);
            if (up) fy = 1.f - fy;
            const float fx = hash(i * 7 + 2);
            rect(x + fx * (w - PX(1.f)), y + fy * std::max(0.f, h - PY(len)), PX(std::max(1.f, px)), PY(len), alphaOf(c, edge(up ? 1.f - fy : fy)));
        }
        break;
    }
    case 3: {  // sparks: rising embers that flicker
        const uint32_t c = p.pColor ? p.pColor : 0xFFB347E0u;
        const bool down = p.pDir > 0;
        for (int i = 0; i < n; ++i) {
            float fy = frac(hash(i) + t * (0.16f + hash(i * 3 + 1) * 0.26f) * k);
            if (!down) fy = 1.f - fy;
            const float fx = frac(hash(i * 7 + 2) + 0.03f * std::sin(t * 2.1f + float(i) * 1.7f));
            const float sz = (p.pSize > 0.f ? p.pSize : 2.f) * px;
            const float flicker = 0.55f + 0.45f * std::sin(t * 9.f + float(i) * 3.1f);
            rect(x + fx * (w - PX(sz)), y + fy * (h - PY(sz)), PX(sz), PY(sz), alphaOf(c, edge(down ? fy : 1.f - fy) * flicker));
        }
        break;
    }
    case 4: {  // bubbles: rising, wobbling circles with a shine
        const uint32_t c = p.pColor ? p.pColor : 0x9FE8FF60u;
        const bool down = p.pDir > 0;
        for (int i = 0; i < n; ++i) {
            float fy = frac(hash(i) + t * (0.06f + hash(i * 3 + 1) * 0.10f) * k);
            if (!down) fy = 1.f - fy;
            const float r = (p.pSize > 0.f ? p.pSize * 0.5f : 2.f + hash(i * 5 + 3) * 3.f) * px;
            const float fx = frac(hash(i * 7 + 2) + 0.02f * std::sin(t * 1.6f + float(i)));
            const float cx = x + PX(r) + fx * (w - PX(r * 2.f)), cy = y + PY(r) + fy * (h - PY(r * 2.f));
            const float a = edge(down ? fy : 1.f - fy);
            dot(cx, cy, r, alphaOf(c, a));
            dot(cx - PX(r * 0.35f), cy - PY(r * 0.35f), r * 0.3f, alphaOf(0xFFFFFFB0u, a));
        }
        break;
    }
    case 5: {  // stars: still, twinkling crosses
        const uint32_t c = p.pColor ? p.pColor : 0xFFFFFFE0u;
        for (int i = 0; i < n; ++i) {
            const float fx = hash(i * 7 + 2), fy = hash(i * 11 + 5);
            const float tw = 0.5f + 0.5f * std::sin(t * (1.2f + hash(i) * 2.2f) * k + float(i) * 2.3f);
            const float arm = (p.pSize > 0.f ? p.pSize : 2.f + hash(i * 5 + 3) * 2.f) * px;
            const float cx = x + PX(arm) + fx * (w - PX(arm * 2.f)), cy = y + PY(arm) + fy * (h - PY(arm * 2.f));
            const uint32_t col = alphaOf(c, 0.25f + 0.75f * tw);
            rect(cx - PX(arm), cy - PY(px * 0.5f), PX(arm * 2.f), PY(std::max(1.f, px)), col);
            rect(cx - PX(px * 0.5f), cy - PY(arm), PX(std::max(1.f, px)), PY(arm * 2.f), col);
        }
        break;
    }
    case 6: {  // confetti: tumbling pieces in the accents (or one colour)
        const uint32_t pal[4] = {acc, acc2, 0xFFD23FFFu, 0xFFFFFFFFu};
        const bool up = p.pDir < 0;
        for (int i = 0; i < n; ++i) {
            float fy = frac(hash(i) + t * (0.12f + hash(i * 3 + 1) * 0.18f) * k);
            if (up) fy = 1.f - fy;
            const float fx = frac(hash(i * 7 + 2) + 0.04f * std::sin(t * 1.3f + float(i)));
            const float sz = (p.pSize > 0.f ? p.pSize : 5.f) * px;
            const float turn = std::fabs(std::cos(t * (3.f + hash(i) * 4.f) + float(i)));
            const uint32_t c = p.pColor ? p.pColor : pal[i & 3];
            const float pw = std::max(px, sz * turn), ph = sz * 0.55f;
            rect(x + fx * (w - PX(sz)) + PX((sz - pw) * 0.5f), y + fy * (h - PY(ph)), PX(pw), PY(ph), alphaOf(c, edge(up ? 1.f - fy : fy)));
        }
        break;
    }
    case 7: {  // the theme's picture, falling (or rising)
        if (p.pTex < 0) break;
        const bool up = p.pDir < 0;
        const float baseH = (p.pSize > 0.f ? p.pSize : 16.f) * px;
        const int m = std::min(n, 80);
        for (int i = 0; i < m; ++i) {
            float fy = frac(hash(i) + t * (0.08f + hash(i * 3 + 1) * 0.12f) * k);
            if (up) fy = 1.f - fy;
            const float hh = baseH * (0.7f + hash(i * 5 + 3) * 0.6f), ww = hh * p.pAspect;
            const float fx = frac(hash(i * 7 + 2) + 0.03f * std::sin(t * (0.7f + hash(i)) + float(i)));
            const float a = edge(up ? 1.f - fy : fy) * float(p.pColor ? (p.pColor & 0xFFu) : 0xFFu) / 255.f;
            themeImage(p.pTex, x + fx * (w - PX(ww)), y + fy * (h - PY(hh)), PX(ww), PY(hh), a * g_alpha);
            g_drew = true;
        }
        break;
    }
    default: break;
    }
}
}  // namespace particles

// The search field's magnifier (0.13.0), drawn pixel by pixel with each pixel's coverage as its alpha (4 x 4 samples), so
// it's smooth at any size without a picture file: a ring, and a handle with round ends at 45 degrees. Worked out once per
// size; full pixels side by side are one rect.
void searchIcon(float x, float cy, float sizePx, uint32_t col) {
    struct Px { int dx, dy, run; float a; };
    static std::map<int, std::vector<Px>> cache;
    const int S = std::max(8, int(sizePx));
    std::vector<Px>& px = cache[S];
    if (px.empty()) {
        const float c = S * 0.41f, ro = S * 0.36f, t = std::max(1.6f, S * 0.125f), ri = ro - t;
        const float hx0 = c + ro * 0.62f, hx1 = S - 1.0f, hr = t * 0.62f;  // the handle, along the diagonal
        auto inside = [&](float sx, float sy) {
            const float d = std::hypot(sx - c, sy - c);
            if (d >= ri && d <= ro) return true;
            // distance to the segment (hx0, hx0) - (hx1, hx1)
            const float k = std::max(0.f, std::min(1.f, ((sx - hx0) + (sy - hx0)) / (2.f * (hx1 - hx0))));
            const float qx = hx0 + k * (hx1 - hx0), qy = qx;
            return std::hypot(sx - qx, sy - qy) <= hr;
        };
        for (int j = 0; j < S; ++j) {
            for (int i = 0; i < S; ++i) {
                int hit = 0;
                for (int sj = 0; sj < 4; ++sj)
                    for (int si = 0; si < 4; ++si) hit += inside(i + (si + 0.5f) / 4.f, j + (sj + 0.5f) / 4.f);
                if (hit < 1) continue;
                const float a = hit / 16.f;
                if (a >= 0.95f && !px.empty() && px.back().dy == j && px.back().a >= 0.95f && px.back().dx + px.back().run == i)
                    ++px.back().run;
                else
                    px.push_back({i, j, 1, a});
            }
        }
    }
    const float ox = SnapX(x), oy = SnapY(cy - PY(S * 0.5f));
    const uint32_t a0 = col & 0xFFu;
    for (const Px& p : px)
        rect(ox + PX(float(p.dx)), oy + PY(float(p.dy)), PX(float(p.run)), PY(1), WithA(col, uint32_t(a0 * std::min(1.f, p.a) + 0.5f)));
}

// A text box's value with its caret (0.13.0): scrolled so the caret stays in view, everything highlighted after Ctrl+A.
void textWithCaret(const std::string& v, size_t caret, bool all, bool caretOn, float x, float cy, float maxW, float size,
                   uint32_t col, uint32_t selCol) {
    caret = std::min(caret, v.size());
    size_t from = 0;  // the first character shown: enough cut from the front for the caret to fit
    while (from < caret && estW(v.substr(from, caret - from), size) > maxW - PX(6)) from = cpNext(v, from);
    const std::string shown = fit(v.substr(from), maxW, size);
    if (all && !v.empty()) rect(x - PX(2), cy - size * 0.62f, std::min(maxW, estW(shown, size)) + PX(4), size * 1.24f, selCol);
    text(shown, x, cy, size, col, 0);
    if (caretOn && !all) {
        const float cx = x + estW(v.substr(from, caret - from), size);
        rect(cx, cy - size * 0.55f, PX(2), size * 1.1f, col);
    }
}

// The picture card (0.13.0; from kipavy's side card, pull request #221): the picture is the card. Level with the
// menu's title bar, to its right (left when the menu sits at the screen's right edge): the picture edge to edge, the
// accent line across its top and bottom, small tags in its top left corner (the first in the accent colour), and the
// name big along its bottom over a dark fade, in Pricedown like the page titles, with a short accent stroke under it.
// A new picture rises into place and fades in; while one decodes, a shimmer runs across the card.
// The card itself at (cx, top), cw by ch, `ease` how far its fade-in has come (0.14.2: shared with the ScooterBros
// phone card, Daniel210191's #257). The caller sets g_alpha.
void drawCardFace(const Card& c, float cx, float top, float cw, float ch, float ease) {
    const uint32_t acc = accent(), acc2 = accent2();
    const Style& frame = S(PMenu);  // the card wears the menu's frame: its glow, border and corners
    const float padX = PX(14), padY = PY(12);
    // glow (the theme's), then the picture or what stands in for it
    drawShadow(frame, cx, top, cw, ch);
    // A rounded menu (menu_radius, corner_radius): everything on the card is cut to the same corners.
    bool masked = false;
    if (frame.rounded() && haveMask()) {
        const MaskGrid& g = maskGrid(pixelBox(cx - PX(1), top - PY(1), cw + PX(2), ch + PY(2), frame.radius), nullptr);
        g_sh.maskOn(g.grid.data(), g.gw, g.gh);
        masked = true;
    }
    rect(cx - PX(1), top - PY(1), cw + PX(2), ch + PY(2), WithA(0x000000FF, uint32_t(0x60 * g_alpha)));  // a soft edge
    if (c.tex >= 0 && c.iconAspect > 0.f) {
        // 0.14.2 (afkarxyz's #151): inventory art is transparent and square or wide: fitted above the name on the
        // card's backdrop, never stretched to the card
        vgrad(cx, top, cw, ch, th::TitleBar, th::Panel);
        const float h = std::min(ch * .67f, cw * .92f * (g_winW / g_winH) / c.iconAspect);
        const float iw = h * c.iconAspect * (g_winH / g_winW);
        drawImage(c.tex, cx + (cw - iw) * .5f, top + ch * .38f - h * .5f, iw, h, g_alpha);
    } else if (c.tex >= 0) {
        drawImage(c.tex, cx, top, cw, ch, g_alpha);
    } else {
        vgrad(cx, top, cw, ch, th::TitleBar, th::Panel);
        if (c.loading) {  // a band of light sweeping across while it decodes (a few milliseconds)
            const float t = float(std::fmod(util::now(), 1.1) / 1.1), bw = cw * 0.35f, bx = cx - bw + (cw + bw) * t;
            const float l = std::max(cx, bx), r = std::min(cx + cw, bx + bw);
            if (r > l) hgrad(l, top, r - l, ch, WithA(acc, 0x00), WithA(acc, 0x26));
        } else if (!c.note.empty()) {
            text(fit(c.note, cw - padX * 2.f, th::TextSmall), cx + cw * 0.5f, top + ch * 0.42f, th::TextSmall, th::TextDim, 1);
        }
    }
    // the dark fade the name sits on, over the lower half
    const float fadeH = ch * 0.58f;
    vgrad(cx, top + ch - fadeH, cw, fadeH, 0x06040C00, 0x06040CF0);
    // accent lines, top and bottom
    hgrad(cx, top, cw, PY(2), acc, acc2);
    hgrad(cx, top + ch - PY(2), cw, PY(2), acc2, acc);
    // tags, top left: small pills (the first one filled with the accent)
    {
        const float th_ = PY(19), size = th::TextSmall * 0.92f, py = top + padY;
        float px = cx + padX;
        for (size_t i = 0; i < c.tags.size(); ++i) {
            if (c.tags[i].empty()) continue;
            const std::string tag = fit(c.tags[i], cw * 0.45f, size);
            const float tw = estW(tag, size) + PX(16);
            if (px + tw > cx + cw - padX) break;
            if (i == 0) {
                hgrad(px, py, tw, th_, WithA(acc, 0xEE), WithA(acc2, 0xEE));
                text(tag, px + tw * 0.5f, py + th_ * 0.5f, size, 0xFFFFFFFF, 1);
            } else {
                rect(px, py, tw, th_, 0x06040CB8);
                rect(px, py, PX(2), th_, WithA(acc2, 0xD0));
                text(tag, px + tw * 0.5f + PX(1), py + th_ * 0.5f, size, th::TextDim, 1);
            }
            px += tw + PX(6);
        }
    }
    // the name, big, along the bottom, sliding in from the left with the fade-in. Pricedown, its letters spaced
    // apart a little (its outlines touch at this size); one line when it fits at a good size, else two lines split
    // at the space that balances them best, else smaller. Always inside the card.
    {
        const float slide = PX(10.f * (1.f - ease));
        const float room = cw - padX * 2.f - PX(4);
        const float base = top + ch - padY - PY(6);  // the stroke under the name sits here
        const std::string head = i18n::heading(c.title);
        if (pd::can(head)) {
            constexpr float kTrack = 0.10f;  // a tenth of the capital height between letters
            const float want = std::min(ch * 0.15f, PY(38)), least = want * 0.62f;
            std::vector<std::string> lines{head};
            float cap = want;
            if (pd::width(head, cap, kTrack) > room) {
                const float one = want * room / pd::width(head, want, kTrack);
                // two lines at the space that makes the longer of them shortest
                size_t best = std::string::npos;
                float bestW = 1e9f;
                for (size_t sp = head.find(' '); sp != std::string::npos; sp = head.find(' ', sp + 1)) {
                    const float wl = std::max(pd::width(head.substr(0, sp), want, kTrack), pd::width(head.substr(sp + 1), want, kTrack));
                    if (wl < bestW) bestW = wl, best = sp;
                }
                const float two = best == std::string::npos ? 0.f : std::min(want * 0.82f, want * room / bestW);
                if (one >= least || two <= one) {
                    cap = one;
                } else {
                    lines = {head.substr(0, best), head.substr(best + 1)};
                    cap = two;
                }
            }
            const float lineH = cap * 1.32f;
            float cy = base - PY(9) - cap * 0.5f - lineH * float(lines.size() - 1);
            for (const std::string& l : lines) {
                pd::draw(l, cx + padX + slide, cy, cap, 0, kTrack);
                cy += lineH;
            }
        } else {
            const float size = std::min(th::TextTitle * 1.35f, ch * 0.15f);
            textShadow(fit(c.title, room, size), cx + padX + slide, base - PY(9) - size * 0.55f, size, th::TextSel, 0);
        }
        hgrad(cx + padX + slide, base, PX(44), PY(3), acc, acc2);
    }
    if (masked) g_sh.maskOff();
    drawFrameBorder(frame, cx, top, cw, top + ch, ch);
}

void drawCard(Menu& m, const Frame& f, float x, float w, float menuTop) {
    const Item* it = f.sel >= 0 && f.sel < int(m.items.size()) ? &m.items[size_t(f.sel)] : nullptr;
    auto fill = it && it->thing ? g_cardFill.find(it->thing->kind) : g_cardFill.end();
    Card c;
    if (fill == g_cardFill.end() || !fill->second(it->thing->id, &c)) { g_cardShown = CardShown{}; return; }
    if (c.title.empty()) c.title = it->label;
    const std::string key = it->thing->kind + "|" + it->thing->id;
    if (c.loading && g_cardShown.key == key && g_cardShown.tex >= 0) c.tex = g_cardShown.tex;  // keep it while it reloads
    if (key != g_cardShown.key) g_cardShown = CardShown{key, c.tex, util::now()};
    else if (c.tex != g_cardShown.tex) g_cardShown.tex = c.tex, g_cardShown.since = util::now();
    const float in = std::min(1.f, float(util::now() - g_cardShown.since) / 0.20f);
    const float ease = 1.f - (1.f - in) * (1.f - in) * (1.f - in);  // ease-out cubic
    const float menuAlpha = g_alpha;
    g_alpha = menuAlpha * (0.25f + 0.75f * ease);
    const Style& frame = S(PMenu);
    const float frameBorder = frame.rawBorder ? frame.borderWidth : frame.borderWidth > 0.f ? std::max(1.f, std::round(px1080(frame.borderWidth))) : 0.f;
    const float cw = w * 1.04f, gap = PX(14.f + frameBorder);
    float cx = x + w + gap;
    if (cx + cw > 0.995f) cx = x - gap - cw;
    cx = SnapX(cx);
    const float ch = cw / std::clamp(c.aspect, 0.5f, 4.f) * (g_winW / g_winH);
    const float top = SnapY(menuTop + th::BannerH + PY(6.f * (1.f - ease)));
    drawCardFace(c, cx, top, cw, ch, ease);
    g_alpha = menuAlpha;
}

void drawMenu() {
    if (g_nav.empty()) return;
    ensureTheme();
    watchTheme();
    const uint32_t acc = accent(), acc2 = accent2();
    const Style &sMenu = S(PMenu), &sBanner = S(PBanner), &sLogo = S(PLogo), &sTitle = S(PTitle), &sCrumb = S(PCrumb);
    const Style &sPanel = S(PPanel), &sRow = S(PRow), &sAlt = S(PRowAlt), &sSel = S(PSelect), &sInd = S(PIndicator);
    const Style &sDesc = S(PDesc), &sFooter = S(PFooter), &sSearch = S(PSearch), &sBar = S(PScrollbar), &sThumb = S(PThumb);
    const Style &sHead = S(PHeading), &sOff = S(PDisabled);
    const float ease = 1.f - (1.f - g_fade) * (1.f - g_fade);
    g_alpha = ease * sMenu.alpha;
    const float x = menuX() - (1.f - ease) * 0.015f, w = menuWidth();
    float y = menuY();
    Frame& f = g_nav.back();
    Menu& m = get(f.menu);
    const int n = int(m.items.size());
    const bool builtinXmas = settings.accent == kChristmasAccent;
    const bool snowOn = (builtinXmas || g_look.snow) && settings.snow;

    // 0. The layout first, so the frame (glow, rounded corners, a picture behind the whole menu) knows the menu's height.
    const float menuTop = y;
    const bool showBanner = sBanner.visible, showTitle = sTitle.visible;
    const bool searchBar = m.search != nullptr;
    const float barH = sSearch.height >= 0.f ? sSearch.height : th::RowH + PY(16);  // Search All's bar
    const int vis = std::min(n, th::MaxVisible);
    const float listH = float(std::max(vis, 1)) * th::RowH;
    const bool scroll = n > th::MaxVisible;
    const bool hints = settings.showHints && sFooter.visible;
    float yDesc = menuTop;
    if (showBanner) yDesc += th::BannerH;
    if (showTitle) yDesc += th::TitleH;
    if (searchBar) yDesc += barH;
    else if (sCrumb.visible) yDesc += th::CrumbH;
    yDesc += listH;
    // The description: every line of it, never cut with "..." (0.11.0). The box fits the selected row's text, and there is none
    // for a row without one (0.15.5). Only with a theme's picture behind the menu, the description or the footer is it as tall as
    // the page's longest description (0.14.0), so that the picture stays still while you scroll. The text keeps one size on a
    // page: if the longest would run past the bottom of the screen (under the footer), the page's text
    // gets a little smaller, down to 80%, and if even that is too tall it's all shown anyway. Worked out once per page
    // (its rows, width, size and room), and each row's text wrapped once per text, not every frame.
    const Item* cur = n > 0 ? &m.items[size_t(f.sel)] : nullptr;
    auto rowDesc = [&](const Item* it) {  // a row's description as the box shows it (before the theme's case)
        std::string d = it ? it->desc : i18n::tr("Nothing here yet.");
        if (it && tagsOn() && thisVersion(it->newIn)) d = util::fmt(i18n::tr("New in %s.").c_str(), it->newIn) + " " + d;
        if (it && !it->offWhy.empty()) d = it->offWhy + (d.empty() ? "" : " ") + d;  // why it's off comes first (0.15.0)
        if (it && it->badge == Badge::Exp)
            d += settings.experimental ? "  [" + i18n::tr("EXP: built on natives not yet checked in game") + "]"
                                       : "  [" + i18n::tr("EXP: locked, see Settings") + "]";
        return d;
    };
    std::string desc = rowDesc(cur);
    if (jobs::busy()) desc = i18n::tr("Working: ") + i18n::tr(jobs::current()) + "...   " + desc;
    desc = cased(desc, sDesc.textCase);
    const float descPadX = sDesc.padX >= 0.f ? sDesc.padX : th::PadX, descPadY = sDesc.padY >= 0.f ? sDesc.padY : PY(6);
    const float descW = w - descPadX * 2.f - PX(6);
    const float footerH = settings.showHints && sFooter.visible ? th::FooterRowH * 2.f + PY(4) : 0.f;
    const float room = 1.f - PY(6) - footerH - yDesc;
    // The page: its text size and the most lines any of its rows' descriptions take. Its rows are hashed every frame (a
    // page can rebuild with new text), and only a change wraps them again.
    static size_t s_pageSig = 0, s_pageLines = 1;
    static float s_pageW = -1.f, s_pageRoom = -1.f, s_pageBase = 0.f, s_pagePad = 0.f, s_pageSize = 0.f;
    static int s_pageFont = 0;
    {
        auto mix = [](size_t h, size_t v) { return h ^ (v + size_t(0x9E3779B97F4A7C15ull) + (h << 6) + (h >> 2)); };
        size_t sig = mix(mix(mix(std::hash<int>{}(f.menu), size_t(n)), size_t(tagsOn()) | size_t(settings.experimental) << 1),
                         mix(size_t(sDesc.textCase), size_t(g_allSeenPatches)));
        for (const Item& it : m.items) {
            sig = mix(sig, mix(std::hash<std::string>{}(it.desc), size_t(reinterpret_cast<uintptr_t>(it.newIn)) ^ size_t(it.badge)));
            if (!it.offWhy.empty()) sig = mix(sig, std::hash<std::string>{}(it.offWhy));
        }
        if (sig != s_pageSig || descW != s_pageW || std::fabs(room - s_pageRoom) > 0.002f || s_pageBase != th::TextDesc ||
            s_pagePad != descPadY || s_pageFont != sDesc.font) {
            TextScope ts(sDesc);  // measured in the description's font
            std::vector<std::string> texts;  // each different text once
            texts.reserve(m.items.size() + 1);
            for (const Item& it : m.items) texts.push_back(cased(rowDesc(&it), sDesc.textCase));
            if (texts.empty()) texts.push_back(cased(rowDesc(nullptr), sDesc.textCase));
            std::sort(texts.begin(), texts.end());
            texts.erase(std::unique(texts.begin(), texts.end()), texts.end());
            // A long list (Search All, the catalogs): the widest 64 texts, which are the ones that take the most lines.
            if (texts.size() > 64) {
                std::vector<std::pair<float, size_t>> wide;
                wide.reserve(texts.size());
                for (size_t i = 0; i < texts.size(); ++i) wide.emplace_back(estW(texts[i], th::TextDesc), i);
                std::partial_sort(wide.begin(), wide.begin() + 64, wide.end(), [](const auto& l, const auto& r) { return l.first > r.first; });
                std::vector<std::string> top;
                for (size_t i = 0; i < 64; ++i) top.push_back(std::move(texts[wide[i].second]));
                texts.swap(top);
            }
            for (const float k : {1.f, 0.93f, 0.87f, 0.8f}) {
                s_pageSize = th::TextDesc * k;
                s_pageLines = 1;
                for (const std::string& t : texts) s_pageLines = std::max(s_pageLines, wrap(t, descW, s_pageSize, size_t(-1)).size());
                if (descPadY * 2.f + s_pageSize * 1.38f * float(s_pageLines) <= room) break;
            }
            s_pageSig = sig;
            s_pageW = descW;
            s_pageRoom = room;
            s_pageBase = th::TextDesc;
            s_pagePad = descPadY;
            s_pageFont = sDesc.font;
        }
    }
    // The selected row's text, at the page's size.
    static std::string s_descKey;
    static float s_descW = -1.f, s_descSize = 0.f;
    static int s_descFont = 0;
    static std::vector<std::string> s_lines;
    if (desc != s_descKey || descW != s_descW || s_descSize != s_pageSize || s_descFont != sDesc.font) {
        TextScope ts(sDesc);
        s_lines = wrap(desc, descW, s_pageSize, size_t(-1));
        s_descKey = desc;
        s_descW = descW;
        s_descSize = s_pageSize;
        s_descFont = sDesc.font;
    }
    const std::vector<std::string>& lines = s_lines;
    const float descSize = s_descSize;
    const float lineH = descSize * 1.38f;
    const bool still = S(PMenu).image >= 0 || sDesc.image >= 0 || sFooter.image >= 0;
    // (a "Working: ..." note or a text past the widest 64 can be longer than the page's longest)
    const size_t rows = still ? std::max(std::max<size_t>(lines.size(), 1), s_pageLines) : desc.empty() ? 0 : lines.size();
    float descH = rows ? descPadY * 2.f + lineH * float(rows) : 0.f;
    if (sDesc.height >= 0.f) descH = std::max(descH, sDesc.height);
    float yEnd = yDesc;
    if (sDesc.visible) yEnd += descH;
    const float fh = th::FooterRowH;
    if (hints) yEnd += fh * 2.f + PY(4);
    else yEnd += PY(2);
    const float menuH = yEnd - menuTop;

    // backdrop_* (0.13.5): a colour or picture (a GIF plays) over the whole screen behind the menu while it's open.
    g_clip.on = false;
    if (const Style& sBack = S(PBackdrop); sBack.visible && (sBack.hasFill() || sBack.image >= 0)) {
        PartAlpha ba(sBack);
        drawFill(sBack, 0.f, 0.f, 1.f, 1.f);
        drawPicture(sBack, 0.f, 0.f, 1.f, 1.f);
    }
    // Particles over the screen (particle_area = screen), behind the menu.
    if (g_wide.pKind && g_wide.pArea == 2) particles::draw(0.f, 0.f, 1.f, 1.f, acc, acc2);

    // The frame: glow (shadow) under everything, then the menu's rounded outline for everything drawn in it, and a fill
    // or picture behind the whole menu.
    drawShadow(sMenu, x, menuTop, w, menuH);
    g_clip.on = false;
    if (sMenu.rounded() && havePoly()) {
        g_clip.box = pixelBox(x, menuTop, w, menuH, sMenu.radius);
        g_clip.shape = outline(g_clip.box);
        g_clip.on = g_clip.box.rounded();
    }
    drawFill(sMenu, x, menuTop, w, menuH);
    drawPicture(sMenu, x, menuTop, w, menuH);

    // 1. Banner
    if (showBanner) {
        PartAlpha pa(sBanner);
        TextScope ts(sBanner);
        drawShadow(sBanner, x, y, w, th::BannerH);
        drawFill(sBanner, x, y, w, th::BannerH);
        drawPicture(sBanner, x, y, w, th::BannerH);
        // The holiday banner (0.11.0): its pictures when Kerosene\xmas has them, else the plain snow.
        const bool holiday = builtinXmas && xmas::fancy(), fancySnow = snowOn && xmas::fancy();
        const float xt = xmas::clock(snowOn);
        xmas::g_bx = x; xmas::g_by = y; xmas::g_bw = w; xmas::g_bh = th::BannerH;
        if (holiday) {
            xmas::backdrop(x, y, w, th::BannerH, xt);
        }
        if (fancySnow) xmas::snowfall(x, y, w, th::BannerH, xt, false);
        else if (snowOn) xmas::snow(x, y, w, th::BannerH, 34, 0xC8);
        if (g_wide.pKind && g_wide.pArea == 0) particles::draw(x, y, w, th::BannerH, acc, acc2);  // the theme's particles
        if (g_look.bannerLines)
            for (int i = 0; i < 3; ++i)
                rect(x, y + th::BannerH - PY(7.f + i * 6.f), w, PY(1), WithA(acc2, uint32_t(0x34 - i * 0x10)));
        hgrad(x, y, w, PY(2), acc, acc2);
        if (sLogo.visible) {
            PartAlpha la(sLogo);
            int logo = settings.showLogo ? (sLogo.image >= 0 ? sLogo.image : logoTex()) : -1;
            const float logoAspect = sLogo.image >= 0 && sLogo.imageAspect > 0.f ? sLogo.imageAspect : g_logoAspect;
            if (logo >= 0) {
                float lh = th::BannerH * 0.70f * g_look.logoScale, lw = lh * logoAspect * (g_winH / g_winW);
                if (lw > w * 0.80f) { lw = w * 0.80f; lh = lw / (logoAspect * (g_winH / g_winW)); }
                themeImage(logo, SnapX(x + (w - lw) * 0.5f), SnapY(y + (th::BannerH - lh) * 0.45f), lw, lh, g_alpha * sLogo.imageOpacity);
            } else {
                float cx = x + w * 0.5f, cy = y + th::BannerH * 0.46f;
                text("AEROSINE", cx + PX(3), cy + PY(3), 0.044f, WithA(acc2, 0xB0), 1);
                text("AEROSINE", cx, cy, 0.044f, acc, 1);
            }
        }
        if (g_look.version) {   // green when the update check says it's the latest (or newer), red when an update is out (updates.cpp)
            const uint32_t verCol = settings.versionState == 1 ? 0x5BE38AFF : settings.versionState == 2 ? 0xFF5468FF : WithA(th::TextDim, 0xC0);
            if (settings.versionState) text("v" KEROSENE_VERSION_STRING, x + w - PX(12) + PX(1), y + th::BannerH - PY(17) + PY(1),
                                            th::TextFooter - 0.001f, 0x00000090, 2);  // a shadow, so the colour reads on any banner
            text("v" KEROSENE_VERSION_STRING, x + w - PX(12), y + th::BannerH - PY(17), th::TextFooter - 0.001f, verCol, 2);
        }
        // (Kerosene drew its site name here; Aerosine has none.)
        if (holiday) xmas::lights(x, y, w, th::BannerH, xt);
        if (fancySnow) xmas::snowfall(x, y, w, th::BannerH, xt, true);
        if (holiday) {
            xmas::edges(x, y, w, th::BannerH);  // icicles on top, the candy cane at the bottom
        }
        else {
            if (fancySnow) drawImage(xmas::sprites().cap, x, y, w, 0.21f * th::BannerH, g_alpha);
            else if (snowOn) xmas::snowCap(x, y, w);
            hgrad(x, y + th::BannerH - PY(2), w, PY(2), acc, acc2);
        }
        drawBorder(sBanner, x, y, w, th::BannerH);
        y += th::BannerH;
    }

    // 2. Title bar
    if (showTitle) {
        PartAlpha pa(sTitle);
        drawShadow(sTitle, x, y, w, th::TitleH);
        drawFill(sTitle, x, y, w, th::TitleH);
        drawPicture(sTitle, x, y, w, th::TitleH);
        if (builtinXmas || g_look.candy) {  // candy cane
            const float bh = th::TitleH - PY(16), seg = PY(4);
            for (int k = 0; float(k) * seg < bh; ++k)
                rect(x, y + PY(8) + float(k) * seg, PX(3), std::min(seg, bh - float(k) * seg), (k & 1) ? 0xFFFFFFFF : acc);
        } else {
            rect(x, y + PY(8), PX(3), th::TitleH - PY(16), acc2);
        }
        const float padX = sTitle.padX >= 0.f ? sTitle.padX : th::PadX;
        float tcy = y + th::TitleH * 0.5f;
        int tt = g_look.pageTitles ? titleTex(m) : -1;
        // title_align: left (today's), centre, or right (before the count)
        const int talign = sTitle.align < 0 ? 0 : sTitle.align;
        const float tax = talign == 1 ? x + w * 0.5f : talign == 2 ? x + w - padX - PX(64) : x + padX;
        if (tt >= 0) {
            float h = th::TitleH * 0.66f, tw = h * th::TitleAspect * (g_winH / g_winW);
            const float ix = talign == 1 ? tax - tw * 0.5f : talign == 2 ? tax - tw : tax;
            drawImage(tt, SnapX(ix), SnapY(tcy - h * 0.5f), tw, h, g_alpha);
        } else {
            TextScope ts(sTitle);
            const std::string title = cased(g_nav.size() == 1 ? i18n::tr("MAIN MENU") : i18n::heading(m.title), sTitle.textCase);
            // The game's Pricedown is drawn in white: a theme's own title_text colour, size or font draws the title as
            // text instead; title_font = pricedown asks for the letters.
            const bool pdFont = sTitle.font > 0 && size_t(sTitle.font) < g_fonts.size() && g_fonts[size_t(sTitle.font)].pricedown;
            const bool ownLook = sTitle.has(QText) || sTitle.has(QTextSize) || (sTitle.font > 0 && !pdFont);
            if ((pdFont || !ownLook) && pd::can(title)) {
                float cap = th::TitleH * 0.50f * sTitle.scale;
                const float tw = pd::width(title, cap), room = w * 0.68f;
                if (tw > room) cap *= room / tw;
                pd::draw(title, tax, tcy, cap, talign);
            } else {
                label(fit(title, w * 0.68f, sTitle.textSize), tax, tcy, sTitle.textSize, sTitle.text, sTitle.textShadow, talign);
            }
        }
        {
            const std::string count = util::fmt("%d / %d", n > 0 ? f.sel + 1 : 0, n);
            text(count, x + w - padX, tcy, th::TextSmall, th::TextDim, 2);
            if (favorites::pageIsFavorite()) {  // 0.13.0: this page is on Favorites: the diamond before the count
                const float dx = x + w - padX - estW(count, th::TextSmall) - PX(12), d = PY(2.5f);
                rect(dx, tcy - d * 2.f, PX(2), d, acc2);
                rect(dx - PX(1), tcy - d, PX(4), d * 2.f, acc2);
                rect(dx, tcy + d, PX(2), d, acc2);
            }
        }
        drawBorder(sTitle, x, y, w, th::TitleH);
        y += th::TitleH;
    }

    // 3. Breadcrumb (+ search filter); 0.13.0: on Search All a search field in its place, where you type in place: a bar a
    // little taller than a row, the field inset in it with a 1 px border (the accent while you type), a magnifier, the text
    // a row's size with its caret. The bar is the breadcrumb's (crumb_*), the field is search_*.
    if (searchBar) {
        PartAlpha pa(sCrumb);
        const bool typing = g_text.active && g_text.live;
        const std::string& q = typing ? g_text.value : *m.search;
        drawShadow(sCrumb, x, y, w, barH);
        drawFill(sCrumb, x, y, w, barH);
        drawPicture(sCrumb, x, y, w, barH);
        const float fx0 = SnapX(x + PX(12)), fx1 = SnapX(x + w - PX(12)), fy0 = SnapY(y + PY(8)), fy1 = SnapY(y + barH - PY(8));
        const float fw = fx1 - fx0, fh = fy1 - fy0, cy = fy0 + fh * 0.5f;
        PartAlpha sa(sSearch);
        TextScope sts(sSearch);
        if (sSearch.set == 0 && !sSearch.rounded()) {  // today's field
            if (typing) {  // a soft glow round the field
                rect(fx0 - PX(1), fy0 - PY(2), fw + PX(2), PY(1), WithA(acc, 0x38));
                rect(fx0 - PX(1), fy1 + PY(1), fw + PX(2), PY(1), WithA(acc, 0x38));
                rect(fx0 - PX(2), fy0 - PY(1), PX(1), fh + PY(2), WithA(acc, 0x38));
                rect(fx1 + PX(1), fy0 - PY(1), PX(1), fh + PY(2), WithA(acc, 0x38));
            }
            rect(fx0, fy0, fw, fh, typing ? 0x0A0712F0 : 0x00000060);
            // the border, its corners left out (a slightly rounded look)
            const uint32_t edge = typing ? acc : 0xFFFFFF2A;
            rect(fx0 + PX(1), fy0, fw - PX(2), PY(1), edge);
            rect(fx0 + PX(1), fy1 - PY(1), fw - PX(2), PY(1), edge);
            rect(fx0, fy0 + PY(1), PX(1), fh - PY(2), edge);
            rect(fx1 - PX(1), fy0 + PY(1), PX(1), fh - PY(2), edge);
        } else {  // the theme's field: what it left out as today's
            Style fs = sSearch;
            if (!fs.hasFill() && fs.image < 0) fs.grad = 0, fs.color = typing ? 0x0A0712F0 : 0x00000060;
            if (typing || !fs.has(QBorderColor)) fs.borderColor = typing ? acc : 0xFFFFFF2A;
            if (!fs.has(QBorderWidth)) fs.borderWidth = 1.f, fs.rawBorder = true;
            if (typing && !fs.has(QShadowColor)) fs.shadowColor = WithA(acc, 0x60), fs.shadowSize = 3.f, fs.rawShadow = true;
            drawBox(fs, fx0, fy0, fw, fh);
        }
        const float iconPx = std::max(11.f, std::round(fh * g_winH * 0.46f));
        const float ix = fx0 + PX(11);
        searchIcon(ix, cy, iconPx, typing ? th::TextSel : th::TextDim);
        const float tx = ix + PX(iconPx) + PX(10), tw = fx1 - PX(12) - tx;
        const float size = sSearch.has(QTextSize) ? sSearch.textSize : th::TextRow;
        const bool blink = std::fmod(util::now(), 1.0) < 0.55;
        if (q.empty()) {
            if (typing && blink) rect(tx, cy - size * 0.55f, PX(2), size * 1.1f, th::TextSel);
            text(fit(i18n::tr(typing ? "Type to search the whole menu" : "Press Enter or / to search"), tw - PX(6), size * 0.92f),
                 tx + PX(6), cy, size * 0.92f, th::TextMuted, 0);
        } else {
            textWithCaret(q, typing ? g_text.caret : q.size(), typing && g_text.all, typing && blink, tx, cy, tw, size,
                          sSearch.has(QText) ? sSearch.text : typing ? th::TextSel : th::Text, WithA(acc, 0x70));
        }
        drawBorder(sCrumb, x, y, w, barH);
        y += barH;
    } else if (sCrumb.visible) {
        PartAlpha pa(sCrumb);
        drawShadow(sCrumb, x, y, w, th::CrumbH);
        drawFill(sCrumb, x, y, w, th::CrumbH);
        drawPicture(sCrumb, x, y, w, th::CrumbH);
        TextScope ts(sCrumb);
        const float padX = sCrumb.padX >= 0.f ? sCrumb.padX : th::PadX;
        std::string crumb = breadcrumb(w - padX * 2.f - (m.filter.empty() ? 0.f : 0.08f), sCrumb.textSize, sCrumb.textCase);
        const int ca = sCrumb.align < 0 ? 0 : sCrumb.align;
        label(crumb, ca == 1 ? x + w * 0.5f : ca == 2 ? x + w - padX : x + padX, y + th::CrumbH * 0.5f, sCrumb.textSize, sCrumb.text,
              sCrumb.textShadow, ca);
        if (!m.filter.empty())
            text("\"" + fit(m.filter, 0.07f, sCrumb.textSize) + "\"", x + w - padX, y + th::CrumbH * 0.5f, sCrumb.textSize, acc2, 2);
        drawBorder(sCrumb, x, y, w, th::CrumbH);
        y += th::CrumbH;
    }

    // 4. Rows
    {
        PartAlpha pa(sPanel);
        drawBox(sPanel, x, y, w, listH);
    }
    if (n == 0) {
        text(i18n::tr(m.filter.empty() ? "(empty)" : "(no matches)"), x + w * 0.5f, y + th::RowH * 0.5f, th::TextRow, S(PDisabled).text, 1);
    } else {
        if (sRow.hasBox()) {  // row_*: a box for every row, under the highlight
            PartAlpha ra(sRow);
            for (int i = 0; i < vis; ++i) drawBox(sRow, x, y + float(i) * th::RowH, w, th::RowH);
        }
        float hy = y + g_hl * th::RowH;
        {
            PartAlpha sa(sSel);
            drawBox(sSel, x, hy, w, th::RowH);
            if (sSel.visible && g_wide.selStyle == SelUnderline) {  // select_style = underline: a line under the label
                const float padU = sRow.padX >= 0.f ? sRow.padX : th::PadX;
                rect(x + padU, hy + th::RowH - PY(3), w - padU * 2.f, PY(2), sInd.color);
            }
        }
        if (sInd.visible) {
            // The accent bar beside the selected row, with a thin second line inside it: on the left (today's), the
            // right, or both (indicator_side); indicator_width wide; indicator_radius rounds it (then on its own).
            PartAlpha ia(sInd);
            const float iw = sInd.width >= 0.f ? PX(std::max(1.f, std::round(px1080(sInd.width)))) : PX(4);
            float sx = x, sy = hy, sw = w, sh = th::RowH;  // the highlight's box (its margin in): a bar is cut to it
            inset(sSel, sx, sy, sw, sh);
            const RBox shape = sSel.visible && sSel.rounded() ? pixelBox(sx, sy, sw, sh, sSel.radius) : RBox{};
            for (int side = 0; side < 2; ++side) {
                if (!(side == 0 ? g_wide.indLeft : g_wide.indRight)) continue;
                const float bx = side == 0 ? x : x + w - iw, lx2 = side == 0 ? x + iw : x + w - iw - PX(2);
                if (sInd.rounded() || sInd.grad || sInd.image >= 0 || (sInd.borderColor & 0xFF) || (sInd.shadowColor & 0xFF)) {
                    drawBox(sInd, bx, hy, iw, th::RowH);
                } else if (side == 0 && !shape.rounded()) {  // today's
                    rect(x, hy, iw, th::RowH, sInd.color);
                    rect(x + iw, hy, PX(2), th::RowH, WithA(acc2, 0x90));
                } else {
                    rectIn(shape, bx, hy, iw, th::RowH, sInd.color);
                    rectIn(shape, lx2, hy, PX(2), th::RowH, WithA(acc2, 0x90));
                }
            }
        }
        const float padX = sRow.padX >= 0.f ? sRow.padX : th::PadX;
        const float right = x + w - padX - (scroll ? PX(8) : 0.f);
        for (int i = 0; i < vis; ++i) {
            int idx = f.top + i;
            const Item& it = m.items[size_t(idx)];
            bool sel = idx == f.sel;
            float rowY = y + float(i) * th::RowH, cy = rowY + th::RowH * 0.5f;
            const bool alt = (idx & 1) != 0;
            if (!sel && alt && sAlt.visible) {
                PartAlpha aa(sAlt);
                drawBox(sAlt, x, rowY, w, th::RowH);
            }
            // heading_* (rows that only show something, Info) and disabled_* (rows that can't be used, N/A): a box of
            // their own where the theme gives one
            const bool na = it.badge == Badge::NA, info = it.type == Type::Info;
            const Style& own = na ? sOff : sHead;
            if (!sel && (na || info) && own.visible && own.hasBox()) {
                PartAlpha oa(own);
                drawBox(own, x, rowY, w, th::RowH);
            }
            PartAlpha ra(sRow);
            TextScope rts(sRow);
            float lx = x + padX + (sel ? PX(4) : 0.f);
            if (favorites::marked(f.menu, it)) {  // 0.13.0: a favorite (a small diamond in the accent, left of the name)
                const float dx = x + PX(sel ? 9.f : 5.f), d = PY(2.f);
                rect(dx, cy - d * 2.f, PX(2), d, acc2);
                rect(dx - PX(1), cy - d, PX(4), d * 2.f, acc2);
                rect(dx, cy + d, PX(2), d, acc2);
            }
            float end = drawValue(it, right, rowY, cy, sel);
            // The label: the selected row's own text style where select_* sets it, every other row's alternate one where
            // row_alt_* does, else row_*.
            // The label: the selected row's own text style where select_* sets it, headings' and disabled rows' where
            // theirs do, every other row's alternate one where row_alt_* does, else row_*.
            const Style& ts = sel ? sSel : (alt && sAlt.has(QText)) ? sAlt : sRow;
            uint32_t col = na ? sOff.text : ts.text;
            if (info && !sel) col = sHead.text;
            const Style& look = sel ? sSel : na ? sOff : info ? sHead : sRow;  // size, case, shadow, alignment: its own, or row_*'s
            auto pick = [&](Prop q) -> const Style& { return look.has(q) ? look : (alt && !sel && sAlt.has(q)) ? sAlt : sRow; };
            const float size = pick(QTextSize).textSize;
            const uint8_t tcase = pick(QCase).textCase;
            const uint32_t tshadow = pick(QTextShadow).textShadow;
            const int lalign = pick(QAlign).align < 0 ? 0 : pick(QAlign).align;
            // NEW tags: a pill after the name (the row, or the new page it opens), else a dot (something new further in).
            const bool linkTarget = it.type == Type::Link && it.target >= 0 && it.target < int(g_menus.size());
            const bool pill = rowIsNew(f.menu, it) || (linkTarget && pageIsNew(it.target));
            const bool dot = !pill && linkTarget && tagsOn() && pageHasNewInside(it.target);
            const uint32_t newCol = th::New ? th::New : acc;
            static const std::string s_new = "NEW";
            const std::string newTxt = pill ? i18n::tr(s_new) : std::string();
            const float tagW = pill ? estW(newTxt, th::TextSmall) + PX(10) + PX(6) : dot ? PX(11) : 0.f;
            const std::string shown = fit(cased(it.label, tcase), end - lx - tagW, size);
            const float shownW = estW(shown, size);
            // row_align / text_align: left (today's), centred in the room the row leaves, or right against its value
            const float left = lalign == 1 ? lx + std::max(0.f, (end - lx - tagW - shownW) * 0.5f)
                             : lalign == 2 ? std::max(lx, end - tagW - shownW) : lx;
            label(shown, lalign == 0 ? lx : left, cy, size, col, tshadow, 0);
            const float after = left + shownW + PX(6);
            if (pill) badge(newTxt.c_str(), after + estW(newTxt, th::TextSmall) + PX(10), cy, newCol, sel ? th::TextSel : 0);  // white on the selection
            else if (dot) rect(after, cy - PY(2.5f), PX(5), PY(5), newCol);
        }
        if (scroll) {
            const float sw = sBar.width >= 0.f ? PX(std::max(1.f, std::round(px1080(sBar.width)))) : PX(3);
            float tx = sBar.width >= 0.f ? x + w - PX(4) - sw : x + w - PX(7), ty = y + PY(4), tH = listH - PY(8);
            float thumbH = std::max(PY(16), tH * float(vis) / float(n));
            float thumbY = ty + (tH - thumbH) * float(f.top) / float(n - vis);
            const float thw = sThumb.width >= 0.f ? PX(std::max(1.f, std::round(px1080(sThumb.width)))) : sw;
            {
                PartAlpha ba(sBar);
                drawBox(sBar, tx, ty, sw, tH);
            }
            {
                PartAlpha ta(sThumb);
                drawBox(sThumb, tx + (sw - thw) * 0.5f, thumbY, thw, thumbH);
            }
            if (f.top > 0) hgrad(x, y, w, PY(2), WithA(acc2, 0), acc2);
            if (f.top + vis < n) hgrad(x, y + listH - PY(2), w, PY(2), acc2, WithA(acc2, 0));
        }
    }
    y += listH;

    // 5. Description
    if (sDesc.visible && descH > 0.f) {
        PartAlpha pa(sDesc);
        TextScope ts(sDesc);
        drawShadow(sDesc, x, y, w, descH);
        drawFill(sDesc, x, y, w, descH);
        drawPicture(sDesc, x, y, w, descH);
        hgrad(x, y, w, PY(1), WithA(acc, 0xA0), WithA(acc2, 0x40));
        rect(x, y + PY(6), PX(2), descH - PY(12), acc2);
        const int da = sDesc.align < 0 ? 0 : sDesc.align;
        const float dx = da == 1 ? x + w * 0.5f : da == 2 ? x + w - descPadX : x + descPadX + PX(4);
        for (size_t i = 0; i < lines.size(); ++i)
            label(lines[i], dx, y + descPadY + lineH * (float(i) + 0.5f), descSize, sDesc.text, sDesc.textShadow, da);
        drawBorder(sDesc, x, y, w, descH);
        y += descH;
    }

    // 6. Footer
    if (hints) {
        PartAlpha pa(sFooter);
        TextScope ts(sFooter);
        bool adj = cur && cur->adjustable();
        const bool pickLink = g_pick && cur && cur->type == Type::Link;  // Key Bindings: Right binds the page
        const bool alternate = cur && (bool(cur->onRight) || pickLink);
        const std::string rightHint = pickLink ? std::string("Bind This Page") : cur ? cur->rightHint : std::string();
        bool page = !adj && !alternate && n > th::MaxVisible;
        drawShadow(sFooter, x, y, w, fh * 2.f + PY(4));
        drawFill(sFooter, x, y, w, fh * 2.f + PY(4));
        drawPicture(sFooter, x, y, w, fh * 2.f + PY(4));
        hgrad(x, y + fh * 2.f + PY(2), w, PY(2), acc, acc2);
        float r1 = y + PY(2) + fh * 0.5f, r2 = r1 + fh;
        if (g_text.active && g_text.live) {  // 0.13.0: typing in Search All
            footerCell(i18n::tr("Type: Search").c_str(), x, w * 0.5f, r1, true);
            footerCell(i18n::tr("Up/Down: Results").c_str(), x + w * 0.5f, w * 0.5f, r1, true);
            footerCell(i18n::tr("Enter: Use").c_str(), x, w / 3.f, r2, true);
            footerCell(i18n::tr("Esc: Stop Typing").c_str(), x + w / 3.f, w / 3.f, r2, true);
            footerCell(i18n::tr("Ctrl+Backspace: Word").c_str(), x + w * 2.f / 3.f, w / 3.f, r2, true);
        } else if (!g_usingPad) {
            footerCell(i18n::tr("Up/Down: Navigate").c_str(), x, w * 0.5f, r1, true);
            footerCell((alternate ? i18n::tr("Right") + ": " + i18n::tr(rightHint) : i18n::tr(page ? "Left/Right: Page" : "Left/Right: Adjust")).c_str(),
                       x + w * 0.5f, w * 0.5f, r1, adj || page || alternate);
            footerCell(i18n::tr(g_pick ? "Enter: Bind This Row" : "Enter: Select").c_str(), x, w / 3.f, r2, true);
            footerCell(i18n::tr("Backspace / -: Back").c_str(), x + w / 3.f, w / 3.f, r2, true);
            footerCell((keyName(hotkey(Hotkey::Menu)) + ": " + i18n::tr("Close")).c_str(), x + w * 2.f / 3.f, w / 3.f, r2, true);
        } else {
            footerCell(i18n::tr("D-Pad: Navigate").c_str(), x, w * 0.5f, r1, true);
            footerCell((alternate ? i18n::tr("D-Pad Right") + ": " + i18n::tr(rightHint) : i18n::tr(page ? "D-Pad L/R: Page" : "D-Pad L/R: Adjust")).c_str(),
                       x + w * 0.5f, w * 0.5f, r1, adj || page || alternate);
            // The labels of the pad in use: Xbox A / B / RB, PlayStation cross / circle / R1, Nintendo B / A / R (by
            // position: the bottom button selects, as A does on Xbox). The translated Xbox labels with the button swapped.
            const int fam = util::padFamily();
            auto relabel = [](std::string s, const char* from, const char* to) {
                const size_t n = std::strlen(from);
                if (s.compare(0, n, from) == 0) s.replace(0, n, to);
                return s;
            };
            const char* sel = fam == 1 ? "\xE2\x9C\x95" : fam == 2 ? "B" : "A";   // cross (U+2715)
            const char* back = fam == 1 ? "\xE2\x97\x8B" : fam == 2 ? "A" : "B";  // circle (U+25CB)
            const char* shoulder = fam == 1 ? "R1" : fam == 2 ? "R" : "RB";
            footerCell(relabel(i18n::tr(g_pick ? "A: Bind This Row" : "A: Select"), "A", sel).c_str(), x, w / 3.f, r2, true);
            footerCell(relabel(i18n::tr("B: Back"), "B", back).c_str(), x + w / 3.f, w / 3.f, r2, true);
            (void)shoulder;
            std::string combo = padComboName(padCombo(Hotkey::Menu));  // in this pad's labels, without the spaces
            for (size_t at; (at = combo.find(" + ")) != std::string::npos;) combo.replace(at, 3, "+");
            footerCell(util::fmt(i18n::tr("%s: Close").c_str(), combo.c_str()).c_str(), x + w * 2.f / 3.f, w / 3.f, r2, true);
        }
        drawBorder(sFooter, x, y, w, fh * 2.f + PY(4));
        y += fh * 2.f + PY(4);
    } else {
        hgrad(x, y, w, PY(2), acc, acc2);
        y += PY(2);
    }
    g_menuBottom = y;
    if (g_wide.pKind && g_wide.pArea == 1) particles::draw(x, menuTop, w, y - menuTop, acc, acc2);  // over the whole menu
    g_clip.on = false;
    drawFrameBorder(sMenu, x, menuTop, w, y, y - menuTop);  // frame around the whole menu

    // 6b. The picture card (0.13.0): beside the menu, for the selected row's thing
    if (!(g_text.active && !g_text.live)) drawCard(m, f, x, w, menuTop);

    // 7. Text entry box over the list (a live one types into the page's search field instead)
    if (g_text.active && !g_text.live) {
        float bw = w - PX(24), bh = PY(84), bx = x + PX(12), by = menuY() + (showBanner ? th::BannerH : 0.f) + (showTitle ? th::TitleH : 0.f) + PY(40);
        rect(bx - PX(2), by - PY(2), bw + PX(4), bh + PY(4), acc);
        rect(bx, by, bw, bh, 0x0B0814FA);
        text(g_text.prompt, bx + PX(12), by + PY(18), th::TextSmall, th::TextDim, 0);
        rect(bx + PX(12), by + PY(32), bw - PX(24), PY(28), 0x1A1428FF);
        const bool caret = std::fmod(util::now(), 1.0) < 0.55;
        textWithCaret(g_text.value, g_text.caret, g_text.all, caret, bx + PX(20), by + PY(46), bw - PX(48), th::TextRow, th::TextSel,
                      WithA(acc, 0x70));
        text(fit(i18n::tr("Enter: save  Esc: cancel  Ctrl+Backspace: word  Ctrl+V: paste"),
                 bw - PX(24), th::TextFooter),
             bx + bw - PX(12), by + PY(74), th::TextFooter, th::TextMuted, 2);
    }
    g_alpha = 1.f;
}
}  // namespace

// The ScooterBros card (0.14.2, Daniel210191's #257): the menu's card in the same theme, apart from the menu's selection
// and its last picture. On the left, its edge level with the game's minimap inset (62 px of 3840), centred a little above
// the middle of the screen so the minimap stays clear. Only while the menu is closed and gone.
void drawPhoneCard(const Card& c) {
    if (g_fade > .001f || hidden() || isOpen()) return;
    ensureTheme();
    const float aspect = winAspect();
    if (!(aspect > .25f && aspect < 12.f)) return;
    const float w = std::min(.29f, .46f / aspect), h = w * aspect / 2.f;
    constexpr float left = 31.f / 1920.f;
    const float alpha = g_alpha;
    g_alpha = 1.f;
    drawCardFace(c, SnapX(left), SnapY(.43f - h * .5f), w, h, 1.f);
    g_alpha = alpha;
}

// ---------------------------------------------------------------------------------------------
//  Frame
// ---------------------------------------------------------------------------------------------
// ---- Hide From Capture -------------------------------------------------------------------------
namespace {
bool g_capWant = false;
int g_capState = 0;
double g_capNext = 0;
void displayCaptureTick(double now) {
    if (now < g_capNext) return;
    g_capNext = now + 2.0;
    // 0.11.1: nothing to do while Hide From Capture is off and Kerosene hasn't hidden the overlay itself (this listed every
    // window on the desktop every 2 s on the game's script thread for everyone). Off, it never shows the overlay to
    // capture on its own either: ViceHook 0.3.4 keeps it out of a scaler's capture (Lossless Scaling, Magpie, #61), and
    // putting it back would show the menu twice again.
    if (!g_capWant && g_capState == 0) return;
#ifdef _WIN32
    const DWORD kExclude = 0x00000011;  // WDA_EXCLUDEFROMCAPTURE (Windows 10 2004+)
    HWND w = overlayWindow(now);
    if (!w) { if (!g_capWant) g_capState = 0; return; }  // no overlay yet (nothing drawn so far): looked at again once it's there
    DWORD cur = 0;
    GetWindowDisplayAffinity(w, &cur);
    const DWORD want = g_capWant ? kExclude : 0;  // 0: WDA_NONE
    if (cur == want) { g_capState = g_capWant ? 1 : 0; return; }
    if (SetWindowDisplayAffinity(w, want)) {
        g_capState = g_capWant ? 1 : 0;
        util::log("capture: overlay %s screen capture", g_capWant ? "hidden from" : "visible to");
    } else if (g_capWant) {
        if (g_capState != -1) util::log("capture: Windows refused to hide the overlay from capture (error %lu)", GetLastError());
        g_capState = -1;
    }
#else
    g_capState = 0;
#endif
}
}  // namespace

void hideFromCapture(bool on) {
    g_capWant = on;
    g_capNext = 0;
    displayCaptureTick(util::now());
}
int captureState() { return g_capState; }

// 0.13.1: worldsmith (worldsmithh's trainer, which SHADDER ships switched on in engine\mods) opens its menu on RB + d-pad
// left too, so with both loaded one press opens both menus. Said once ever (settings.ini worldsmith_note), and only while
// Kerosene's menu combo is still the automatic one; looked at every 5 s, as worldsmith may load after Kerosene.
static void worldsmithNoteTick(double now) {
    static bool done = false;
    static double next = 0;
    if (done || now < next) return;
    next = now + 5.0;
    if (!GetModuleHandleW(L"worldsmith.dll")) return;
    done = true;
    if (padCombo(Hotkey::Menu) != kMenuPadAuto) return;  // a combo of your own: nothing shared
    util::log("worldsmith.dll is loaded: it opens its menu on RB + d-pad left too (and F8). Aerosine's pad combo can be "
              "changed in Settings > Hotkeys%s", layer() == Layer::Shadder ? "; SHADDER: Launcher > Mods > Trainer Mod "
              "Menu switches worldsmith off" : "");
    const std::wstring file = util::dataDir() + L"settings.ini";
    util::Ini ini;
    ini.load(file);
    if (ini.geti("worldsmith_note", 0) != 0) return;
    ini.seti("worldsmith_note", 1);
    ini.save(file, nullptr);
    util::notify("%s", (layer() == Layer::Shadder
        ? i18n::tr("SHADDER's built-in trainer (worldsmith) also opens on RB + d-pad left. Switch it off in SHADDER's "
                   "Launcher > Mods > Trainer Mod Menu, or give Aerosine another combo in Settings > Hotkeys.")
        : i18n::tr("worldsmith is loaded too and also opens on RB + d-pad left. Give Aerosine another combo in "
                   "Settings > Hotkeys, or worldsmith another in its own settings.")).c_str());
}

// 0.15.0: Insert is SHADDER 12's camera auto-center and ViceHook's plugin reload as shipped, so one press did both: under
// SHADDER the reload moves to Pause (ViceHook.ini keeps it). Once (settings.ini shadder_insert): a key picked later stays.
// The same under Coroq (its advanced panel) and DarlingLucia (its mod menu).
static void shadderInsertTick() {
    static bool done = false;
    if (done) return;
    done = true;
    const Layer l = layer();
    if (l != Layer::Shadder && l != Layer::Coroq && l != Layer::DarlingLucia) return;
    if (!vhKeysChangeable() || vhKey(1) != VK_INSERT) return;
    const std::wstring file = util::dataDir() + L"settings.ini";
    util::Ini ini;
    ini.load(file);
    if (ini.geti("shadder_insert", 0) != 0) return;
    const bool pause = vhSetKey(1, VK_PAUSE);
    if (!pause && !vhSetKey(1, 0)) return;
    ini.seti("shadder_insert", 1);
    ini.save(file, nullptr);
    util::log("%s has Insert itself: ViceHook's plugin reload is %s now (Settings > Hotkeys > Reload Plugins)", layerName(),
              pause ? "on Pause" : "off");
}

// ---- The Theme Studio's view of the theme engine (0.13.5, studio.cpp) ------------------------------------------------
ThemeRef themeRef(int idx) {
    ThemeRef r;
    if (idx < kAccentCount) {
        r.builtIn = true;
        r.name = kAccentNames[std::max(0, idx)];
        return r;
    }
    if (idx - kAccentCount >= int(g_custom.size())) return r;
    const CustomTheme& ct = g_custom[size_t(idx - kAccentCount)];
    r.file = ct.file, r.name = ct.name;
    r.dir = themeDirOf(ct.file), r.path = themePathOf(ct.file);
    r.folder = ct.file.compare(0, 4, "dir:") == 0;
    return r;
}
bool themeKeys(int idx, util::Ini* out) {
    const ThemeRef r = themeRef(idx);
    if (r.builtIn || r.file.empty()) return false;
    std::vector<std::wstring> files;
    std::vector<std::string> notes;
    out->kv.clear();
    loadThemeFile(r.path, *out, files, 0, &notes);
    expandVariables(*out, &notes);
    return true;
}
std::wstring themesFolder() { return themesDir(); }
void themeOverride(const std::string& file, const util::Ini* keys) {
    g_override = keys != nullptr && !file.empty();
    g_overrideFile = g_override ? file : std::string();
    g_overrideIni = g_override ? *keys : util::Ini{};
    if (!g_override) themeWrote();  // the file as the Studio left it is the one applied: no reload for it
}
void themeApplyNow() {
    if (g_applied == settings.accent) applyTheme();
    else ensureTheme();
}
void themeWrote() {
    for (auto& f : g_appliedFiles) fileTime(f.first, &f.second);
}
bool themeColor(const std::string& value, uint32_t* out) {
    ensureTheme();
    return parseStyleColor(value, out);
}
// A key from before 0.13.5 (today's keys read by applyTheme; not the theme-wide keys 0.13.5 added to that list).
bool themeKeyIsLegacy(const std::string& key) {
    const std::string k = util::lower(util::trim(key));
    for (const char* w : kThemeWideKeys) if (k == w) return false;
    return legacyKeys().count(k) > 0;
}
// Two keys that set the same thing get the same id: a part's longer names (breadcrumb_, selection_, description_) and
// today's keys that are a part's property (panel is panel_color, background_image panel_image). Keys whose meaning or
// unit differs stay apart (selection_color tints the highlight and the bar; border_width counts window pixels).
std::string themeKeyId(const std::string& key) {
    const std::string k = util::lower(util::trim(key));
    static const std::map<std::string, std::string> kSame = {
        {"title_bar", "title_color"}, {"breadcrumb", "crumb_color"}, {"panel", "panel_color"},
        {"description", "desc_color"}, {"footer", "footer_color"}, {"row_stripe", "row_alt_color"},
        {"scrollbar", "scrollbar_color"}, {"toggle_track", "toggle_color"}, {"toggle_on", "toggle_on_color"},
        {"toggle_off", "toggle_off_color"}, {"background_image", "panel_image"},
        {"background_image_opacity", "panel_image_opacity"}, {"border_color", "menu_border_color"},
        {"glow_color", "menu_shadow_color"}, {"row_stripes", "row_alt_visible"}, {"selection_bar", "indicator_visible"},
        {"text_align", "row_align"}, {"text_title", "title_text_size"}, {"text_row", "row_text_size"},
        {"text_description", "desc_text_size"}, {"text_footer", "footer_text_size"}};
    auto it = kSame.find(k);
    if (it != kSame.end()) return it->second;
    if (k == "selection_color" || k == "logo_scale" || k == "border_width" || k == "glow_size") return k;
    Part p = PMenu;
    Prop q = QColor;
    if (splitKey(k, &p, &q)) return std::string(kPartNames[p]) + "_" + kPropNames[q];
    return k;
}
int themePartCount() { return PartCount; }
const char* themePartName(int p) { return p >= 0 && p < PartCount ? kPartNames[p] : ""; }

namespace {
std::string hexOf(uint32_t c) {
    return (c & 0xFFu) == 0xFFu ? util::fmt("#%06X", c >> 8) : util::fmt("#%08X", c);
}
std::string numOf(float f) {
    std::string s = util::fmt("%.4f", f);
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s == "-0" ? "0" : s;
}
const char* const kAlignNames[] = {"left", "center", "right"};
const char* const kCaseNames[] = {"normal", "upper", "lower", "title"};
}  // namespace

// What the theme in effect draws for a key, written as the key's value would be (sizes before text_scale, size_scale
// and menu_scale, as the file gives them). "" when there's nothing to say (a picture, a sound: the file's own value).
// Two more for the Studio: <part>_fill (none, solid, vertical or horizontal) and menu_place (1: the theme places it).
std::string themeValue(const std::string& key) {
    ensureTheme();
    const std::string k = util::lower(util::trim(key));
    if (k == "accent") return hexOf(g_acc);
    if (k == "accent2") return hexOf(g_acc2);
    if (k == "corner_radius") return numOf(g_cornerNow);
    if (k == "select_style") return kSelStyles[g_wide.selStyle];
    if (k == "indicator_side") {
        if (!S(PIndicator).visible) return "none";
        return g_wide.indLeft && g_wide.indRight ? "both" : g_wide.indRight ? "right" : "left";
    }
    if (k == "font") return g_fontNow.empty() ? "segoe" : g_fontNow;
    if (k == "font_headers") return g_fontGroupNow[0];
    if (k == "font_body") return g_fontGroupNow[1];
    if (k == "font_small") return g_fontGroupNow[2];
    if (k == "menu_x") return g_wide.menuX < 0.f ? "" : numOf(g_wide.menuX);
    if (k == "menu_y") return g_wide.menuY < 0.f ? "" : numOf(g_wide.menuY);
    if (k == "selection_speed") return numOf(g_wide.selRate >= 1e5f ? 0.f : 3.f / g_wide.selRate);
    if (k == "open_fade") return numOf(g_wide.fadeTime);
    if (k == "sound_volume") return numOf(g_wide.soundVolume);
    if (k == "rows_visible") return util::fmt("%d", th::MaxVisible);
    if (k == "logo_scale") return numOf(g_look.logoScale);
    if (k == "text_scale" || k == "size_scale" || k == "menu_scale") {
        const util::Ini* ini = nullptr;
        util::Ini file;
        if (g_override && g_overrideFile == g_appliedFile) ini = &g_overrideIni;
        else if (!g_appliedFile.empty()) { file.load(themePathOf(g_appliedFile)); ini = &file; }
        float v = 1.f;
        if (ini) v = ini->getf(k, 1.f);
        return numOf(std::max(k == "menu_scale" ? 0.5f : 0.5f, std::min(2.f, v)));
    }
    if (k == "snow") return g_look.snow ? "1" : "0";
    if (k == "candy_cane") return g_look.candy ? "1" : "0";
    if (k == "row_stripes") return g_look.stripes ? "1" : "0";
    if (k == "banner_lines") return g_look.bannerLines ? "1" : "0";
    if (k == "show_site") return g_look.site ? "1" : "0";
    if (k == "show_version") return g_look.version ? "1" : "0";
    if (k == "page_title_images") return g_look.pageTitles ? "1" : "0";
    if (k == "selection_bar") return S(PIndicator).visible ? "1" : "0";
    if (k == "banner_image_opacity") return numOf(S(PBanner).imageOpacity);
    if (k == "background_image_opacity") return numOf(S(PPanel).imageOpacity);
    if (k == "selection_image_opacity") return numOf(S(PSelect).imageOpacity);
    if (k == "selection_color") return th::Sel ? hexOf(th::Sel) : "accent";
    if (k == "badge_new") return th::New ? hexOf(th::New) : "accent";
    // 0.14.1 (#228): left out it follows arrow_text, so an empty value, never "accent" (the Studio would write that back)
    if (k == "selected_arrow") return th::SelectedArrow ? hexOf(th::SelectedArrow) : "";
    if (k == "border_width") return numOf(th::BorderPx);
    if (k == "glow_size") return numOf(th::GlowPx);
    if (k == "padding") return numOf(th::PadX);
    if (k == "particles") return kParticleKinds[g_wide.pKind < 8 ? g_wide.pKind : 0];
    if (k == "particle_count") return util::fmt("%d", g_wide.pCount);
    if (k == "particle_speed") return numOf(g_wide.pSpeed);
    if (k == "particle_size") return g_wide.pSize > 0.f ? numOf(g_wide.pSize) : "";
    if (k == "particle_color") return g_wide.pColor ? hexOf(g_wide.pColor) : "";
    if (k == "particle_area") return kParticleAreas[g_wide.pArea < 3 ? g_wide.pArea : 0];
    if (k == "particle_direction") return g_wide.pDir > 0 ? "down" : g_wide.pDir < 0 ? "up" : "auto";
    if (k == "animation_fps") return numOf(g_wide.animFps);
    if (k == "menu_place") return g_wide.menuX >= 0.f || g_wide.menuY >= 0.f || S(PMenu).width >= 0.f ? "1" : "0";
#define X(v, d, key) if (k == key) return hexOf(th::v);
    KEROSENE_THEME_COLORS(X)
#undef X
    {
        const float ts = std::max(0.01f, g_textScaleNow), ss = std::max(0.01f, g_sizeScaleNow);
        if (k == "text_title") return numOf(th::TextTitle / ts);
        if (k == "text_row") return numOf(th::TextRow / ts);
        if (k == "text_description") return numOf(th::TextDesc / ts);
        if (k == "text_small") return numOf(th::TextSmall / ts);
        if (k == "text_footer") return numOf(th::TextFooter / ts);
        if (k == "footer_row_height") return numOf(th::FooterRowH / ss);
    }
    // A part's property (and today's keys that are one: themeKeyId).
    const std::string id = themeKeyId(k);
    const bool fillAsk = id.size() > 5 && id.compare(id.size() - 5, 5, "_fill") == 0;
    Part p = PMenu;
    Prop q = QColor;
    if (fillAsk) {
        const std::string name = id.substr(0, id.size() - 5);
        int found = -1;
        for (int i = 0; i < PartCount; ++i) if (name == kPartNames[i]) found = i;
        if (found < 0) return "";
        const Style& s = S(Part(found));
        if (s.grad == 1) return "vertical";
        if (s.grad == 2) return "horizontal";
        return (s.color & 0xFFu) ? "solid" : "none";
    }
    if (!splitKey(id, &p, &q)) return "";
    const Style& s = S(p);
    const float ts = std::max(0.01f, g_textScaleNow), ss = std::max(0.01f, g_sizeScaleNow);
    switch (q) {
    case QColor: return hexOf(s.grad ? s.a : s.color);
    case QTop: case QLeft: return hexOf(s.grad ? s.a : s.color);
    case QBottom: case QRight: return hexOf(s.grad ? s.b : s.color);
    case QAlpha: return numOf(s.alpha);
    case QImage: return "";
    case QImageFit: return kFitNames[s.fit < 7 ? s.fit : 0];
    case QImageOpacity: return numOf(s.imageOpacity);
    case QImageTint: return "";
    case QRadius: {
        const float r0 = std::max(0.f, s.radius[0]);
        bool same = true;
        for (float r : s.radius) same = same && std::fabs(std::max(0.f, r) - r0) < 0.01f;
        if (same) return numOf(r0);
        return numOf(std::max(0.f, s.radius[0])) + " " + numOf(std::max(0.f, s.radius[1])) + " " +
               numOf(std::max(0.f, s.radius[2])) + " " + numOf(std::max(0.f, s.radius[3]));
    }
    case QBorderColor: return hexOf(s.borderColor);
    case QBorderWidth: return numOf(s.rawBorder ? s.borderWidth * 1080.f / std::max(1.f, g_winH) : s.borderWidth);
    case QShadowColor: return hexOf(s.shadowColor);
    case QShadowSize: return numOf(s.rawShadow ? s.shadowSize * 1080.f / std::max(1.f, g_winH) : s.shadowSize);
    case QShadowX: return numOf(s.shadowX);
    case QShadowY: return numOf(s.shadowY);
    case QText: return hexOf(s.text);
    case QTextShadow: return hexOf(s.textShadow);
    case QTextSize: return numOf(s.textSize / (ts * (p == PMenu ? 1.f : std::max(0.01f, s.scale))));
    case QCase: return kCaseNames[s.textCase < 4 ? s.textCase : 0];
    case QHeight: return s.height < 0.f ? "" : numOf(s.height / ss);
    case QWidth: return s.width < 0.f ? "" : numOf(s.width);
    case QPaddingX: return numOf(s.padX >= 0.f ? s.padX : th::PadX);
    case QPaddingY: return s.padY < 0.f ? "" : numOf(s.padY);
    case QVisible: return s.visible ? "1" : "0";
    case QFont: return s.fontName;
    case QAlign: return s.align < 0 ? "" : kAlignNames[std::min<int>(2, s.align)];
    case QMargin: return numOf(s.margin[0]) + " " + numOf(s.margin[1]);
    case QSize: return s.size < 0.f ? "" : numOf(s.size);
    case QScale: return numOf(s.scale);
    case QTextOffset: return numOf(s.textOffset);
    case PropCount: break;
    }
    return "";
}
// A sound file now (the Theme Studio's Play), at Menu Sounds Volume, whether Menu Sounds is on or not.
bool themePlaySound(const std::wstring& path) {
    resolveText();
    if (!g_vt.play || !util::fileExists(path)) return false;
    static int s_last = 0;
    if (s_last > 0 && g_vt.stop) g_vt.stop(s_last);
    s_last = g_vt.play(path.c_str(), std::max(0.05f, float(settings.menuSoundVolume) / 100.f), FALSE);
    if (g_sfxPlayed.size() < 256) g_sfxPlayed.push_back("play:" + util::toUtf8(path));
    return s_last > 0;
}

void tick(double now, float dt) {
    ++g_frameNo;
    worldsmithNoteTick(now);
    shadderInsertTick();
    displayCaptureTick(now);
    updateInput(now);
    captureTick(now);

    if (g_text.active && g_text.live && (!g_open || g_nav.empty() || !get(g_nav.back().menu).search))
        textInputStop();  // a live text box belongs to its page: the menu closed or moved on
    if (g_text.active) {
        const bool live = g_text.live;  // Search All
        // Live (Search All): Up / Down (the arrows, the d-pad; not Num 8 / 2, which type) and Page Up / Down move through
        // the page while you type; the menu key (when it types nothing) closes the menu.
        if (live && !g_nav.empty()) {
            Frame& f = g_nav.back();
            const int n = int(get(f.menu).items.size());
            int step = 0;
            if (g_btn[B_UP].fired && !g_down[VK_NUMPAD8]) step = -1;
            if (g_btn[B_DOWN].fired && !g_down[VK_NUMPAD2]) step = +1;
            if (g_pressedNow[VK_PRIOR]) step = -(th::MaxVisible - 1);
            if (g_pressedNow[VK_NEXT]) step = th::MaxVisible - 1;
            if (step && n > 0) {
                f.sel = std::max(0, std::min(n - 1, f.sel + step));
                clampScroll(f, n);
            }
            const int mk = hotkey(Hotkey::Menu);
            if ((mk > 0 && mk < 256 && g_pressedNow[mk] && !charFor(mk, false) && !(mk >= 'A' && mk <= 'Z')) ||
                g_btn[B_TOGGLE].pressed) {
                textInputStop();
                close();
            }
        }
        if (g_text.active) textInputFrame(now);
        pads::block(VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV);  // typing: every key
    } else {
        if (g_btn[B_TOGGLE].pressed) { if (g_open) close(); else open(); }
        else if (g_open) navigate();
        static bool s_open = false;
        if (g_open && !s_open) loneTell();  // 0.15.5
        s_open = g_open;
        newTick(now);
        // Every key while a hotkey is being set, and (0.11.0) while the Esc that cleared one is held and half a second
        // after: Esc is the game's pause menu. 0.13.0: and while a key held when a text box closed is still held.
        if (g_swallowUp == VK_ESCAPE && g_down[VK_ESCAPE]) g_keepAllUntil = std::max(g_keepAllUntil, now + 0.25);
        if (g_typedLinger && !typedLingerTick(now)) {
            g_typedLinger = false;
            g_keepAllUntil = std::max(g_keepAllUntil, now + 0.15);
        }
        const bool keepAll = g_capturing || now < g_keepAllUntil || g_typedLinger;
        if (g_open || keepAll || (g_blockLinger && anyMenuKeyHeld())) {
            // Only the menu's own keys (WASD still walks and drives), every key while a hotkey is being set; the pad's
            // d-pad, A and B whichever way the layer reads the pad (pads.cpp).
            pads::block((keepAll ? VH_BLOCK_KEYBOARD : 0) | pads::kBlockMenuKeys | VH_BLOCK_PAD_NAV);
        } else {
            g_blockLinger = false;
        }
    }
    typingGuard(g_text.active);

    // Animation
    ensureTheme();
    float target = g_open ? 1.f : 0.f, step = g_wide.fadeTime > 0.f ? dt / g_wide.fadeTime : 1.f;  // open_fade
    g_fade = g_fade < target ? std::min(target, g_fade + step) : std::max(target, g_fade - step);
    if (!g_nav.empty()) {
        Frame& f = g_nav.back();
        clampScroll(f, int(get(f.menu).items.size()));
        float hlT = float(f.sel - f.top);
        if (g_snap) { g_hl = hlT; g_snap = false; }
        else g_hl += (hlT - g_hl) * (1.f - std::exp(-dt * g_wide.selRate));  // selection_speed
        if (std::fabs(hlT - g_hl) < 0.002f) g_hl = hlT;
    }
    static double nextMetrics = 0;
    if (now >= nextMetrics) { updateWindowMetrics(); nextMetrics = now + 0.5; }
    if (g_fade > 0.001f) drawMenu();
    drawToasts(dt);  // 0.13.1: Kerosene's own notifications (over or beside the menu)
    studio::tick(now);  // 0.13.5: the Theme Studio saves, follows Undo / Redo keys, shows changes made elsewhere
}

}  // namespace ui
