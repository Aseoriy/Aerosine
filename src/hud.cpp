// Kerosene - HUD widgets (0.13.5, addon API 1.3): what addons draw on the screen, each in a box the player places.
//
// An addon makes a widget (addons.cpp: hud_create) with a size in units (1 unit = 1 pixel of a 1080-pixel-tall window at
// 100%) and a draw function. Kerosene calls draw as often as the addon asked (every frame, N times a second, or only when
// asked again) and RECORDS what it draws: rectangles, boxes, lines, shapes, text and pictures, in units. Every frame the
// last recording is REPLAYED through ViceHook's overlay, placed and scaled where the player put the widget (Settings >
// HUD Widgets: shown or not, anchor, position, size, opacity, with the menu open, in clean recording mode). So moving or
// resizing a widget never needs the addon, a widget that draws 10 times a second costs a tenth of one that draws every
// frame, and ViceHook (which repaints only when the frame's list changes) repaints only when the drawing changed.
//
// Everything is drawn with the overlay calls of the ViceHook in Kerosene's zips (0.11.0 and later: drawTextFont, drawPoly,
// drawLine, beginMask / endMask, drawImageAdd), looked up with GetProcAddress: on an older ViceHook the parts it can't
// draw are left out and ViceHook.log says so once. Pictures from pixels go through pixtex.cpp (from memory where
// ViceHook has createTextureFromPixels, else PNG files createTexture loads).
//
// Shapes ViceHook doesn't draw itself are built here, in units, at record time: a rounded box is a polygon (at most 64
// points, ViceHook's limit), a circle or a ring is one or more polygons with as many sides as its size on screen needs, a
// gradient is bands, a shadow is a few soft layers, a line through many points is lines plus round joins. Text is laid
// out here too (wrapping, "...", the vertical alignments, shadow and outline). An addon's own picture font becomes one
// picture per letter, and Pricedown is the game's own font (gamefont.cpp). Clipping (clip_begin) is ViceHook's mask: a
// 512 x 288 grid over the window, made from the clip's box on screen and kept until the box moves.
//
// The settings are kept in settings.ini: hud_enabled, hud_scale, and one hud_widget.<addon id>.<widget id> line per
// widget the player changed (on, anchor, x, y, size %, opacity %, with the menu, in recordings).
#include "kerosene.h"
#include "vhx.h"

#include <deque>
#include <sstream>

namespace hud {
namespace {

// ---- ViceHook's overlay calls beyond the SDK's four ---------------------------------------------------------------------
struct Vh {
    void (*textFont)(const char*, float, float, float, uint32_t, int, int) = nullptr;
    void (*poly)(const float*, int, uint32_t) = nullptr;
    void (*line)(float, float, float, float, float, uint32_t) = nullptr;
    void (*maskOn)(const uint8_t*, int, int) = nullptr;
    void (*maskOff)() = nullptr;
    void (*glow)(int, float, float, float, float, uint32_t) = nullptr;
    void (*release)(int) = nullptr;
} g_vh;
double g_vhTried = -1e9;
bool g_vhSaid = false;

template <class F> void find(HMODULE m, const char* name, F& out) {
    if (!out) out = reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, name)));
}
void resolve(double now) {
    const bool all = g_vh.textFont && g_vh.poly && g_vh.line && g_vh.maskOn && g_vh.maskOff && g_vh.glow && g_vh.release;
    if (all || now - g_vhTried < 5.0) return;
    g_vhTried = now;
    HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    if (!m) return;
    find(m, "drawTextFont", g_vh.textFont);
    find(m, "drawPoly", g_vh.poly);
    find(m, "drawLine", g_vh.line);
    find(m, "beginMask", g_vh.maskOn);
    find(m, "endMask", g_vh.maskOff);
    find(m, "drawImageAdd", g_vh.glow);
    find(m, "releaseTexture", g_vh.release);
}
void missing(const char* what) {
    if (g_vhSaid) return;
    g_vhSaid = true;
    util::log("hud: this ViceHook.dll can't draw %s (ViceHook 0.11.0 and later can): those parts of HUD widgets are left out", what);
}

// ---- settings --------------------------------------------------------------------------------------------------------
struct Config {
    bool enabled = true;
    int scale = 100;  // every widget's size, %
} g_cfg;
std::map<std::string, std::string> g_saved;  // hud_widget.<owner>.<id> lines of settings.ini

const char* const kAnchors[] = {"Top Left", "Top", "Top Right", "Left", "Center", "Right", "Bottom Left", "Bottom", "Bottom Right"};

struct Layout {
    bool on = true;
    int anchor = KEROSENE_ANCHOR_TOP_LEFT;
    int x = 0, y = 0;     // units, from the anchor
    int scale = 100;      // %
    int opacity = 100;    // %
    bool hideMenu = false;
    bool showClean = false;
    bool operator==(const Layout& o) const {
        return on == o.on && anchor == o.anchor && x == o.x && y == o.y && scale == o.scale && opacity == o.opacity &&
               hideMenu == o.hideMenu && showClean == o.showClean;
    }
};
std::string layoutText(const Layout& l) {
    return util::fmt("%d,%d,%d,%d,%d,%d,%d,%d", l.on ? 1 : 0, l.anchor, l.x, l.y, l.scale, l.opacity, l.hideMenu ? 1 : 0, l.showClean ? 1 : 0);
}
bool parseLayout(const std::string& s, Layout* out) {
    int v[8] = {};
    if (sscanf(s.c_str(), "%d,%d,%d,%d,%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7]) != 8) return false;
    out->on = v[0] != 0;
    out->anchor = std::clamp(v[1], 0, 8);
    out->x = std::clamp(v[2], -4000, 4000);
    out->y = std::clamp(v[3], -4000, 4000);
    out->scale = std::clamp(v[4], 25, 400);
    out->opacity = std::clamp(v[5], 10, 100);
    out->hideMenu = v[6] != 0;
    out->showClean = v[7] != 0;
    return true;
}

// ---- recorded drawing ------------------------------------------------------------------------------------------------
enum class Op : uint8_t { Rect, Poly, Line, Text, GameText, Image, ImagePart, Gradient, Glow, ClipOn, ClipOff };
struct Cmd {
    Op op;
    uint8_t align = 0, font = 0;
    uint32_t color = 0;
    float a = 0, b = 0, c = 0, d = 0, e = 0;  // Rect/Image/Glow/Clip: x y w h (e: opacity, radius); Line: x0 y0 x1 y1 width; Text: x y size
                                              // GameText: x, baseline, cap height, letter spacing
    float s[4] = {};                          // ImagePart: the part, x y w h in the picture's pixels. Gradient (e: radius): its line's width
    uint32_t to = 0;                          // Gradient: the colour it ends in; align 1: left to right
    int tex = -1;                             // Image, ImagePart, Glow: ViceHook's texture id
    uint32_t first = 0, count = 0;            // Poly: its points in Widget::pts
    std::string text;
};

struct Mask {  // a clip's grid, kept while its box on screen is the same
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0, r = 0;
    int winW = 0, winH = 0;
    std::vector<uint8_t> grid;
};
constexpr int kGridW = 512, kGridH = 288, kPhoneGridH = 512;  // the phone's screen is twice as tall as wide
constexpr size_t kMaxCmds = 8192, kMaxPts = 65536;

struct Widget {
    Handle h = 0;
    void* owner = nullptr;
    std::string ownerId, ownerName;
    Desc d;
    DrawFn draw;
    Layout lay, def;        // the player's, and the addon's defaults
    float w = 0, hgt = 0;   // the box now, units
    bool addonVisible = true;
    bool removed = false;
    bool phone = false;     // not a widget: the phone's screen (g_phone)
    bool want = true;       // draw on the next frame
    bool drawn = false;     // has a recording
    bool onScreen = false;
    double last = -1e9;     // last draw
    float k = 0;            // pixels per unit at the last draw
    std::vector<Cmd> cmds;
    std::vector<float> pts;
    std::vector<Mask> masks;
    bool overSaid = false;
    double msAvg = 0, msPeak = 0;
    // where it was last drawn, window fractions (hud_get_info)
    float sx = 0, sy = 0, sw = 0, sh = 0;
    float bw = 0, bh = 0;   // ... and its box then, units (mouse_in_hud)
};
std::deque<std::unique_ptr<Widget>> g_widgets;  // a handle is the index + 1; removed ones stay (rows may point at them)

Widget* get(Handle h) {
    if (!h || h > g_widgets.size()) return nullptr;
    Widget* w = g_widgets[h - 1].get();
    return w->removed ? nullptr : w;
}

// (API 1.4) What an addon draws on the in-game phone: recorded like a widget, but never in g_widgets, so no page lists it.
Widget g_phone = [] { Widget w; w.phone = true; return w; }();

// The widget being drawn, while its draw function runs, and how many pixels a unit is then.
Widget* g_rec = nullptr;
float g_recK = 1.f;
float g_recOx = 0, g_recOy = 0;

// ---- textures --------------------------------------------------------------------------------------------------------
struct Tex {
    void* owner = nullptr;
    int vh = -1;
    uint32_t w = 0, h = 0;
    bool pixels = false;
    bool released = false;
};
std::deque<Tex> g_tex;           // a handle is the index + 1
std::vector<int> g_freePixels;   // ViceHook ids of released pixel textures, for the next texture_create

// A picture file's size from its header: PNG, JPEG, BMP, GIF. False for anything else (TIFF).
bool imageSize(const std::wstring& path, uint32_t* w, uint32_t* h) {
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    unsigned char b[64] = {};
    const size_t n = fread(b, 1, sizeof b, f);
    bool ok = false;
    auto be16 = [&](const unsigned char* p) { return uint32_t(p[0]) << 8 | p[1]; };
    auto be32 = [&](const unsigned char* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; };
    auto le32 = [&](const unsigned char* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; };
    if (n >= 24 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G') {
        *w = be32(b + 16), *h = be32(b + 20), ok = true;
    } else if (n >= 10 && b[0] == 'G' && b[1] == 'I' && b[2] == 'F') {
        *w = uint32_t(b[6]) | uint32_t(b[7]) << 8, *h = uint32_t(b[8]) | uint32_t(b[9]) << 8, ok = true;
    } else if (n >= 26 && b[0] == 'B' && b[1] == 'M') {
        *w = le32(b + 18);
        const int32_t hh = static_cast<int32_t>(le32(b + 22));
        *h = uint32_t(hh < 0 ? -hh : hh), ok = true;
    } else if (n >= 4 && b[0] == 0xFF && b[1] == 0xD8) {  // JPEG: walk the segments to a start of frame
        fseek(f, 2, SEEK_SET);
        for (int guard = 0; guard < 512 && !ok; ++guard) {
            unsigned char m[4];
            if (fread(m, 1, 4, f) != 4 || m[0] != 0xFF) break;
            const uint32_t len = be16(m + 2);
            if (m[1] >= 0xC0 && m[1] <= 0xCF && m[1] != 0xC4 && m[1] != 0xC8 && m[1] != 0xCC) {
                unsigned char s[5];
                if (fread(s, 1, 5, f) == 5) *h = be16(s + 1), *w = be16(s + 3), ok = true;
                break;
            }
            if (len < 2 || fseek(f, long(len) - 2, SEEK_CUR) != 0) break;
        }
    }
    fclose(f);
    return ok && *w > 0 && *h > 0 && *w < 65536 && *h < 65536;
}

// 0xRRGGBBAA, straight, to ViceHook's premultiplied BGRA (0xAARRGGBB).
std::vector<uint32_t> toBgra(const uint32_t* rgba, size_t n) {
    std::vector<uint32_t> out(n);
    for (size_t i = 0; i < n; ++i) {
        const uint32_t p = rgba[i], a = p & 0xFF;
        const uint32_t r = (p >> 24) * a / 255, g = ((p >> 16) & 0xFF) * a / 255, b = ((p >> 8) & 0xFF) * a / 255;
        out[i] = a << 24 | r << 16 | g << 8 | b;
    }
    return out;
}

// ---- fonts -----------------------------------------------------------------------------------------------------------
// Windows' fonts (ViceHook's drawTextFont 0-5): widths as a share of Segoe UI Semibold's (ui::textEm), and where the
// baseline and the capitals' middle are below the line's top, and how tall a line is, in ems. From the fonts' own
// metrics; the widths of the five others are an average over text, close rather than exact.
struct SysFont { float width, ascent, cap, line; };
const SysFont kSys[6] = {
    {1.00f, 1.079f, 0.700f, 1.330f},  // Segoe UI Semibold
    {0.86f, 1.009f, 0.790f, 1.220f},  // Impact
    {0.78f, 1.000f, 0.700f, 1.200f},  // Bahnschrift Bold Condensed
    {0.88f, 1.000f, 0.700f, 1.200f},  // Bahnschrift SemiBold SemiCondensed
    {0.95f, 1.000f, 0.700f, 1.200f},  // Bahnschrift Light
    {1.06f, 0.917f, 0.693f, 1.136f},  // Georgia
};

// A font of pictures (an addon's, font_load): metrics.txt ("font cap pad height baseline", "c code adv
// width", "k a b adjust", in the glyphs' pixels) and one PNG per character.
struct BFont {
    void* owner = nullptr;
    float cap = 1, pad = 0, height = 1, baseline = 0;
    struct G { float adv = 0, width = 0; int tex = -1; } g[128];
    std::map<int, float> kern;
    bool ok = false;
};
std::deque<BFont> g_fonts;  // a font_load id is 256 + index
bool g_pdWaited = false;  // text was laid out in the menu's font because Pricedown wasn't there (yet)

bool loadBFont(const std::wstring& dir, const char* prefix, BFont* f) {
    std::string text;
    for (const std::string& l : util::readLines(dir + L"metrics.txt")) text += l + "\n";
    if (text.empty()) return false;
    std::istringstream in(text);
    std::string kind;
    int glyphs = 0;
    while (in >> kind) {
        if (kind == "font") {
            in >> f->cap >> f->pad >> f->height >> f->baseline;
        } else if (kind == "c") {
            int code;
            float adv, width;
            in >> code >> adv >> width;
            if (code < 32 || code > 126) continue;
            f->g[code].adv = adv;
            f->g[code].width = width;
            if (code == 32) continue;
            for (const char* pre : {prefix, "", "w_"}) {
                const std::wstring p = dir + util::toWide(util::fmt("%s%03d.png", pre, code));
                if (!util::fileExists(p)) continue;
                f->g[code].tex = createTexture(util::toUtf8(p).c_str());
                break;
            }
            if (f->g[code].tex >= 0) ++glyphs;
        } else if (kind == "k") {
            int a, b;
            float k;
            in >> a >> b >> k;
            f->kern[a << 8 | b] = k;
        } else {
            std::getline(in, kind);
        }
    }
    f->ok = glyphs >= 10 && f->cap > 0 && f->height > 0;
    return f->ok;
}
const BFont* bfont(uint32_t id) {
    if (id >= 256 && id - 256 < g_fonts.size() && g_fonts[id - 256].ok) return &g_fonts[id - 256];
    return nullptr;
}
// Text in one of the two Pricedowns that can be drawn in the game's own (gamefont.cpp); else it's in the default font.
bool inPricedown(uint32_t id, const std::string& s) {
    if (id != KEROSENE_FONT_PRICEDOWN && id != KEROSENE_FONT_PRICEDOWN_GOLD) return false;
    if (gamefont::can(s)) return true;
    if (!gamefont::ready()) g_pdWaited = true;
    return false;
}
float bkern(const BFont& f, unsigned char a, unsigned char b) {
    auto it = f.kern.find(int(a) << 8 | int(b));
    return it == f.kern.end() ? 0.f : it->second;
}
bool asciiOnly(const std::string& s) {
    for (unsigned char c : s)
        if (c >= 0x80) return false;
    return true;
}

// ---- text layout (units) -----------------------------------------------------------------------------------------------
struct Style {
    uint32_t font = 0;
    float size = 24;
    uint32_t color = 0xFFFFFFFF;
    uint32_t flags = 0;
    float maxW = 0;
    uint32_t maxLines = 0;
    float lineH = 0;
    uint32_t effect = 0;
    float effectSize = 0;
    float spacing = 0;
};
Style styleOf(const KeroTextStyleV1* s) {
    Style o;
    if (!s || s->size < offsetof(KeroTextStyleV1, flags)) return o;
    auto has = [&](size_t off, size_t len) { return s->size >= off + len; };
    o.font = s->font;
    o.size = std::isfinite(s->font_size) && s->font_size > 0 ? std::min(s->font_size, 2000.f) : 24.f;
    o.color = s->color;
    if (has(offsetof(KeroTextStyleV1, flags), 4)) o.flags = s->flags;
    if (has(offsetof(KeroTextStyleV1, max_width), 4) && std::isfinite(s->max_width)) o.maxW = std::max(0.f, s->max_width);
    if (has(offsetof(KeroTextStyleV1, max_lines), 4)) o.maxLines = s->max_lines;
    if (has(offsetof(KeroTextStyleV1, line_height), 4) && std::isfinite(s->line_height)) o.lineH = std::clamp(s->line_height, 0.f, 10.f);
    if (has(offsetof(KeroTextStyleV1, effect_color), 4)) o.effect = s->effect_color;
    if (has(offsetof(KeroTextStyleV1, effect_size), 4) && std::isfinite(s->effect_size)) o.effectSize = std::clamp(s->effect_size, 0.f, 100.f);
    if (has(offsetof(KeroTextStyleV1, letter_spacing), 4) && std::isfinite(s->letter_spacing)) o.spacing = std::clamp(s->letter_spacing, -100.f, 100.f);
    return o;
}

// Width of one line in units.
float lineWidth(const std::string& s, const Style& st) {
    if (inPricedown(st.font, s)) {
        const auto gaps = std::count_if(s.begin(), s.end(), [](char c) { return c != ' ' && (c & 0xC0) != 0x80; }) - (!s.empty() && s.back() != ' ');
        return gamefont::width(s) * st.size * 0.70f + float(gaps) * st.spacing;
    }
    if (const BFont* f = bfont(st.font); f && asciiOnly(s)) {
        const float sc = st.size * 0.70f / f->cap;
        float px = 0;
        int letters = 0;
        for (size_t i = 0; i < s.size(); ++i) {
            const unsigned char c = (unsigned char)s[i];
            if (c < 32 || c > 126) continue;
            px += f->g[c].adv + (i + 1 < s.size() ? bkern(*f, c, (unsigned char)s[i + 1]) : 0.f);
            if (c != ' ' && i + 1 < s.size()) ++letters;
        }
        return px * sc + letters * st.spacing;
    }
    const SysFont& sf = kSys[st.font < 6 ? st.font : 0];
    return ui::textEm(s) * sf.width * st.size;
}
const SysFont& sysOf(const Style& st) { return kSys[st.font < 6 ? st.font : 0]; }

size_t u8len(unsigned char c) { return (c & 0x80) == 0 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : 4; }
bool wideAt(const std::string& s, size_t i) {  // CJK, Hangul, fullwidth: a line may break between them
    const unsigned char c = (unsigned char)s[i];
    if ((c & 0xF0) != 0xE0 || i + 2 >= s.size()) return (c & 0xF8) == 0xF0;
    const uint32_t cp = (c & 0x0F) << 12 | ((unsigned char)s[i + 1] & 0x3F) << 6 | ((unsigned char)s[i + 2] & 0x3F);
    return cp >= 0x1100 && (cp <= 0x115F || cp >= 0x2E80);
}
std::string ellipsis(const std::string& s, float maxW, const Style& st) {
    if (maxW <= 0 || lineWidth(s, st) <= maxW) return s;
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const size_t n = std::min(u8len((unsigned char)s[i]), s.size() - i);
        if (lineWidth(out + s.substr(i, n) + "...", st) > maxW) break;
        out += s.substr(i, n);
        i += n;
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return out + "...";
}
// Lines of text: explicit line breaks always; with WRAP, broken at spaces (and between wide characters) to fit maxW;
// ELLIPSIS (or WRAP's last allowed line) cuts with "...".
std::vector<std::string> layoutLines(const std::string& text, const Style& st) {
    std::vector<std::string> out;
    const bool wrap = (st.flags & KEROSENE_TEXT_WRAP) && st.maxW > 0;
    for (const std::string& para : util::split(text, '\n')) {
        if (!wrap) {
            out.push_back(st.flags & KEROSENE_TEXT_ELLIPSIS ? ellipsis(para, st.maxW, st) : para);
            continue;
        }
        // pieces: words, and wide characters one by one
        std::vector<std::pair<std::string, bool>> pieces;  // text, a space before it
        bool space = false;
        std::string cur;
        auto flush = [&] { if (!cur.empty()) { pieces.push_back({cur, space}); space = false; cur.clear(); } };
        for (size_t i = 0; i < para.size();) {
            const size_t n = std::min(u8len((unsigned char)para[i]), para.size() - i);
            if (para[i] == ' ') { flush(); space = true; i += 1; continue; }
            if (wideAt(para, i)) { flush(); pieces.push_back({para.substr(i, n), space}); space = false; i += n; continue; }
            cur += para.substr(i, n);
            i += n;
        }
        flush();
        std::string line;
        for (auto& [p, sp] : pieces) {
            const std::string trial = line.empty() ? p : line + (sp ? " " : "") + p;
            if (line.empty() || lineWidth(trial, st) <= st.maxW) { line = trial; continue; }
            out.push_back(line);
            line = p;
        }
        out.push_back(line);
    }
    // long single words: cut by characters
    std::vector<std::string> lines;
    for (const std::string& l : out) {
        if (!wrap || lineWidth(l, st) <= st.maxW) { lines.push_back(l); continue; }
        std::string part;
        for (size_t i = 0; i < l.size();) {
            const size_t n = std::min(u8len((unsigned char)l[i]), l.size() - i);
            if (!part.empty() && lineWidth(part + l.substr(i, n), st) > st.maxW) { lines.push_back(part); part.clear(); }
            part += l.substr(i, n);
            i += n;
        }
        if (!part.empty()) lines.push_back(part);
    }
    if (wrap && st.maxLines && lines.size() > st.maxLines) {
        lines.resize(st.maxLines);
        lines.back() = ellipsis(lines.back() + "...", st.maxW, st);
    }
    return lines;
}
float lineStep(const Style& st) { return st.size * (st.lineH > 0 ? st.lineH : (st.flags & KEROSENE_TEXT_WRAP) ? 1.25f : sysOf(st).line); }

// ---- recording helpers -------------------------------------------------------------------------------------------------
bool room(size_t cmds = 1, size_t pts = 0) {
    Widget& w = *g_rec;
    if (w.cmds.size() + cmds <= kMaxCmds && w.pts.size() + pts <= kMaxPts) return true;
    if (!w.overSaid) {
        w.overSaid = true;
        util::log("hud: %s's %s %s draws more than %zu things at once: the rest is left out", w.ownerId.c_str(), w.phone ? "phone app" : "widget", w.d.id.c_str(), kMaxCmds);
    }
    return false;
}
bool fin(float v) { return std::isfinite(v) && std::fabs(v) < 1e6f; }
void push(Cmd&& c) { if (room()) g_rec->cmds.push_back(std::move(c)); }
void pushPoly(const std::vector<float>& xy, uint32_t color) {
    const size_t n = xy.size() / 2;
    if (n < 3 || n > 64 || !(color & 0xFF) || !room(1, xy.size())) return;
    Cmd c{Op::Poly};
    c.color = color;
    c.first = uint32_t(g_rec->pts.size());
    c.count = uint32_t(n);
    g_rec->pts.insert(g_rec->pts.end(), xy.begin(), xy.end());
    g_rec->cmds.push_back(std::move(c));
}
// Sides for a curve of radius r units: enough that it looks round at this size on screen (an error under 0.35 px).
int sidesFor(float r, float turn = 1.f) {
    const float px = std::max(1.f, r * g_recK);
    const float step = 2.f * std::acos(std::max(0.f, 1.f - 0.35f / px));
    return std::clamp(int(std::ceil(6.2831853f * turn / std::max(step, 0.01f))), 8, 512);
}
constexpr float kPi = 3.14159265f;
// A point on a circle, angle in radians clockwise from 12 o'clock.
void at(float cx, float cy, float r, float a, std::vector<float>& out) {
    out.push_back(cx + r * std::sin(a));
    out.push_back(cy - r * std::cos(a));
}
// The outline of a rounded rectangle, clockwise from the top left corner's end (at most 60 points).
std::vector<float> roundRect(float x, float y, float w, float h, float r) {
    r = std::clamp(r, 0.f, std::min(w, h) * 0.5f);
    std::vector<float> p;
    if (r * g_recK < 0.5f) return {x, y, x + w, y, x + w, y + h, x, y + h};
    const int n = std::clamp(sidesFor(r, 0.25f), 2, 14);
    const float cx[4] = {x + w - r, x + w - r, x + r, x + r}, cy[4] = {y + r, y + h - r, y + h - r, y + r};
    for (int c = 0; c < 4; ++c)  // top right, bottom right, bottom left, top left
        for (int i = 0; i <= n; ++i) at(cx[c], cy[c], r, kPi * 0.5f * c + kPi * 0.5f * float(i) / n, p);
    return p;
}
// The part of a convex polygon between y0 and y1 (horizontal: x0 and x1): Sutherland-Hodgman against two lines.
std::vector<float> clipBand(const std::vector<float>& poly, float lo, float hi, bool horizontal) {
    auto clip = [&](const std::vector<float>& in, float v, bool keepAbove) {
        std::vector<float> out;
        const size_t n = in.size() / 2;
        for (size_t i = 0; i < n; ++i) {
            const float ax = in[i * 2], ay = in[i * 2 + 1], bx = in[(i + 1) % n * 2], by = in[(i + 1) % n * 2 + 1];
            const float ka = horizontal ? ax : ay, kb = horizontal ? bx : by;
            const bool ina = keepAbove ? ka >= v : ka <= v, inb = keepAbove ? kb >= v : kb <= v;
            if (ina) { out.push_back(ax); out.push_back(ay); }
            if (ina != inb) {
                const float t = (v - ka) / (kb - ka);
                out.push_back(ax + (bx - ax) * t);
                out.push_back(ay + (by - ay) * t);
            }
        }
        return out;
    };
    return clip(clip(poly, lo, true), hi, false);
}
uint32_t lerpColor(uint32_t a, uint32_t b, float t) {
    uint32_t o = 0;
    for (int sh = 0; sh < 32; sh += 8) {
        const float ca = float((a >> sh) & 0xFF), cb = float((b >> sh) & 0xFF);
        o |= uint32_t(std::lround(ca + (cb - ca) * t)) << sh;
    }
    return o;
}
uint32_t withAlpha(uint32_t c, float mul) { return (c & 0xFFFFFF00u) | uint32_t(std::clamp(float(c & 0xFF) * mul + 0.5f, 0.f, 255.f)); }

// A ring's part (or a slice when inner is 0), from a0 to a1 (radians clockwise from 12), as polygons of at most 64 points.
void ringPart(float cx, float cy, float outer, float inner, float a0, float a1, uint32_t color) {
    if (a1 < a0) std::swap(a0, a1);
    const float span = std::min(a1 - a0, 2.f * kPi);
    if (span <= 0 || outer <= 0) return;
    const int sides = sidesFor(outer, span / (2.f * kPi));
    const bool slice = inner <= 0.f;
    const int per = slice ? 62 : 31;  // rim steps per polygon
    const int pieces = (sides + per - 1) / per;
    const float overlap = 0.35f / std::max(1.f, outer * g_recK);  // a hair of overlap: no seam between pieces
    for (int p = 0; p < pieces; ++p) {
        const float b0 = a0 + span * p / pieces, b1 = a0 + span * (p + 1) / pieces + (p + 1 < pieces ? overlap : 0.f);
        const int n = std::max(1, (sides + pieces - 1) / pieces);
        std::vector<float> xy;
        for (int i = 0; i <= n; ++i) at(cx, cy, outer, b0 + (b1 - b0) * i / n, xy);
        if (slice) {
            if (span < 2.f * kPi - 1e-4f || pieces > 1) { xy.push_back(cx); xy.push_back(cy); }
        } else {
            for (int i = n; i >= 0; --i) at(cx, cy, inner, b0 + (b1 - b0) * i / n, xy);
        }
        pushPoly(xy, color);
    }
}

// A drop shadow, a fill (flat or a gradient) and a border, for a box with rounded corners (r 0: square).
void box(float x, float y, float w, float h, const KeroBoxStyleV1& s) {
    if (!(w > 0) || !(h > 0)) return;
    const float r = std::clamp(s.radius, 0.f, std::min(w, h) * 0.5f);
    if (s.shadow & 0xFF) {
        const float spread = s.shadow_size > 0 ? s.shadow_size : 8.f;
        const int layers = std::clamp(int(spread * g_recK / 2.f), 2, 6);
        for (int i = layers; i >= 1; --i) {
            const float e = spread * i / layers;
            const auto p = roundRect(x + s.shadow_x - e, y + s.shadow_y - e, w + 2 * e, h + 2 * e, r + e);
            pushPoly(p, withAlpha(s.shadow, 1.f / layers));
        }
    }
    const bool grad = (s.fill_to & 0xFF) && s.fill_to != s.fill;
    if ((s.fill & 0xFF) || grad) {
        const auto shape = roundRect(x, y, w, h, r);
        if (!grad) {
            if (shape.size() == 8) push(Cmd{Op::Rect, 0, 0, s.fill, x, y, w, h});
            else pushPoly(shape, s.fill);
        } else {
            const bool hz = s.horizontal != 0;
            const float len = hz ? w : h;
            int d = 0;  // bands: one per ~3 levels of the largest channel change, at most one per pixel and 48
            for (int sh = 0; sh < 32; sh += 8) d = std::max(d, std::abs(int((s.fill >> sh) & 0xFF) - int((s.fill_to >> sh) & 0xFF)));
            const int steps = std::clamp(std::min((d + 2) / 3, int(len * g_recK)), 1, 48);
            const float over = (steps > 1) ? 0.5f / std::max(g_recK, 0.01f) : 0.f;  // half a pixel: no seam
            for (int i = 0; i < steps; ++i) {
                const float a = (hz ? x : y) + len * i / steps, b = (hz ? x : y) + len * (i + 1) / steps + (i + 1 < steps ? over : 0.f);
                const uint32_t c = lerpColor(s.fill, s.fill_to, (i + 0.5f) / steps);
                if (shape.size() == 8) {
                    if (hz) push(Cmd{Op::Rect, 0, 0, c, a, y, b - a, h});
                    else push(Cmd{Op::Rect, 0, 0, c, x, a, w, b - a});
                } else {
                    pushPoly(clipBand(shape, a, b, hz), c);
                }
            }
        }
    }
    if (s.border & 0xFF) {
        const float bw = std::min(s.border_width > 0 ? s.border_width : 1.f, std::min(w, h) * 0.5f);
        if (r * g_recK < 0.5f) {
            push(Cmd{Op::Rect, 0, 0, s.border, x, y, w, bw});
            push(Cmd{Op::Rect, 0, 0, s.border, x, y + h - bw, w, bw});
            push(Cmd{Op::Rect, 0, 0, s.border, x, y + bw, bw, h - 2 * bw});
            push(Cmd{Op::Rect, 0, 0, s.border, x + w - bw, y + bw, bw, h - 2 * bw});
        } else {
            // Two halves of the band between the outer and the inner outline, each a simple polygon.
            const float ri = std::max(0.f, r - bw);
            const int n = std::clamp(sidesFor(r, 0.25f), 2, 14);
            auto corner = [&](float ccx, float ccy, float rr, float a0, float a1, std::vector<float>& out) {
                for (int i = 0; i <= n; ++i) at(ccx, ccy, rr, a0 + (a1 - a0) * i / n, out);
            };
            const float ox0 = x + r, ox1 = x + w - r, oy0 = y + r, oy1 = y + h - r;
            const float ix0 = x + bw + ri, ix1 = x + w - bw - ri, iy0 = y + bw + ri, iy1 = y + h - bw - ri;
            const float mid = y + h * 0.5f, ov = 0.4f / std::max(g_recK, 0.01f);
            std::vector<float> top, bot;
            top.insert(top.end(), {x, mid + ov});
            corner(ox0, oy0, r, -kPi * 0.5f, 0.f, top);          // top left, outer: from the left side to the top
            corner(ox1, oy0, r, 0.f, kPi * 0.5f, top);           // top right, outer
            top.insert(top.end(), {x + w, mid + ov, x + w - bw, mid + ov});
            corner(ix1, iy0, ri, kPi * 0.5f, 0.f, top);          // top right, inner (backwards)
            corner(ix0, iy0, ri, 0.f, -kPi * 0.5f, top);         // top left, inner
            top.insert(top.end(), {x + bw, mid + ov});
            bot.insert(bot.end(), {x + w, mid - ov});
            corner(ox1, oy1, r, kPi * 0.5f, kPi, bot);           // bottom right, outer
            corner(ox0, oy1, r, kPi, kPi * 1.5f, bot);           // bottom left, outer
            bot.insert(bot.end(), {x, mid - ov, x + bw, mid - ov});
            corner(ix0, iy1, ri, kPi * 1.5f, kPi, bot);          // bottom left, inner (backwards)
            corner(ix1, iy1, ri, kPi, kPi * 0.5f, bot);          // bottom right, inner
            bot.insert(bot.end(), {x + w - bw, mid - ov});
            pushPoly(top, s.border);
            pushPoly(bot, s.border);
        }
    }
}

// One line of text at (x, top), already aligned horizontally by `align`, with its effects.
void textLine(float x, float top, const std::string& s, const Style& st, int align) {
    if (s.empty()) return;
    if (inPricedown(st.font, s)) {
        Cmd c{Op::GameText};
        c.a = x - (align == 1 ? lineWidth(s, st) * 0.5f : align == 2 ? lineWidth(s, st) : 0.f);
        c.b = top + st.size * kSys[0].ascent, c.c = st.size * 0.70f, c.d = st.spacing;
        c.color = (st.font == KEROSENE_FONT_PRICEDOWN_GOLD ? 0xFFD36B00u : 0xFFFFFF00u) | (st.color & 0xFF);
        c.text = s;
        push(std::move(c));
        return;
    }
    const BFont* bf = bfont(st.font);
    if (bf && asciiOnly(s)) {  // a picture font: one picture per letter
        const float sc = st.size * 0.70f / bf->cap;
        const float base = top + st.size * kSys[0].ascent;
        float pen = x - (align == 1 ? lineWidth(s, st) * 0.5f : align == 2 ? lineWidth(s, st) : 0.f);
        const float op = float(st.color & 0xFF) / 255.f;
        for (size_t i = 0; i < s.size(); ++i) {
            const unsigned char c = (unsigned char)s[i];
            if (c < 32 || c > 126) continue;
            const BFont::G& g = bf->g[c];
            if (g.tex >= 0 && room()) {
                Cmd cm{Op::Image};
                cm.tex = g.tex;
                cm.a = pen - bf->pad * sc, cm.b = base - bf->baseline * sc, cm.c = g.width * sc, cm.d = bf->height * sc, cm.e = op;
                g_rec->cmds.push_back(std::move(cm));
            }
            pen += (g.adv + (i + 1 < s.size() ? bkern(*bf, c, (unsigned char)s[i + 1]) : 0.f)) * sc + (c != ' ' ? st.spacing : 0.f);
        }
        return;
    }
    const uint8_t font = uint8_t(st.font < 6 ? st.font : 0);
    auto one = [&](float dx, float dy, uint32_t color) {
        Cmd c{Op::Text};
        c.align = uint8_t(align), c.font = font, c.color = color, c.a = x + dx, c.b = top + dy, c.c = st.size;
        c.text = s;
        push(std::move(c));
    };
    const float e = st.effectSize > 0 ? st.effectSize : std::max(1.f / std::max(g_recK, 0.01f), st.size / 14.f);
    const uint32_t ec = (st.effect & 0xFF) ? st.effect : withAlpha(0x000000FFu, float(st.color & 0xFF) / 255.f * 0.85f);
    if (st.flags & KEROSENE_TEXT_OUTLINE) {
        const float dd = e * 0.7071f;
        const float off[8][2] = {{-e, 0.f}, {e, 0.f}, {0.f, -e}, {0.f, e}, {-dd, -dd}, {dd, -dd}, {-dd, dd}, {dd, dd}};
        for (const auto& o : off) one(o[0], o[1], ec);
    }
    if (st.flags & KEROSENE_TEXT_SHADOW) one(e, e, ec);
    one(0, 0, st.color);
}

void text(float x, float y, const std::string& s, const Style& st) {
    if (s.empty() || !(st.color & 0xFF)) return;
    const std::vector<std::string> lines = layoutLines(s, st);
    if (lines.empty()) return;
    const SysFont& sf = bfont(st.font) ? kSys[0] : sysOf(st);
    const float step = lineStep(st);
    const int align = int(st.flags & 3) == 3 ? 0 : int(st.flags & 3);
    float top = y;
    switch (st.flags & 12) {
        case KEROSENE_TEXT_MIDDLE: top = y - (step * float(lines.size() - 1) * 0.5f + st.size * (sf.ascent - sf.cap * 0.5f)); break;
        case KEROSENE_TEXT_BASELINE: top = y - st.size * sf.ascent; break;
        case KEROSENE_TEXT_BOTTOM: top = y - (step * float(lines.size() - 1) + st.size * sf.line); break;
        default: break;
    }
    for (size_t i = 0; i < lines.size(); ++i) textLine(x, top + step * float(i), lines[i], st, align);
}

// ---- replay ----------------------------------------------------------------------------------------------------------
struct Place {
    float ox = 0, oy = 0, k = 1;  // the box's top left on the window and pixels per unit
    float W = 1, H = 1;           // the window, pixels
    float op = 1;                 // opacity
};
inline float fx(const Place& p, float u) { return (p.ox + u * p.k) / p.W; }
inline float fy(const Place& p, float u) { return (p.oy + u * p.k) / p.H; }
uint32_t fade(uint32_t c, float op) { return op >= 0.999f ? c : withAlpha(c, op); }

// The clip's grid: 255 inside the rounded box, soft over about one cell at the edge.
const std::vector<uint8_t>& maskFor(Widget& w, size_t index, const Place& p, const Cmd& c) {
    if (w.masks.size() <= index) w.masks.resize(index + 1);
    Mask& m = w.masks[index];
    const float x0 = p.ox + c.a * p.k, y0 = p.oy + c.b * p.k, x1 = x0 + c.c * p.k, y1 = y0 + c.d * p.k;
    const float r = std::clamp(c.e * p.k, 0.f, std::min(x1 - x0, y1 - y0) * 0.5f);
    if (!m.grid.empty() && m.x0 == x0 && m.y0 == y0 && m.x1 == x1 && m.y1 == y1 && m.r == r && m.winW == int(p.W) && m.winH == int(p.H))
        return m.grid;
    const int gridH = w.phone ? kPhoneGridH : kGridH;
    m = Mask{x0, y0, x1, y1, r, int(p.W), int(p.H), std::vector<uint8_t>(size_t(kGridW) * gridH, 0)};
    const float cw = p.W / kGridW, ch = p.H / gridH, cell = std::max(cw, ch);
    const int gx0 = std::max(0, int((x0 - cell) / cw)), gx1 = std::min(kGridW - 1, int((x1 + cell) / cw));
    const int gy0 = std::max(0, int((y0 - cell) / ch)), gy1 = std::min(gridH - 1, int((y1 + cell) / ch));
    for (int gy = gy0; gy <= gy1; ++gy)
        for (int gx = gx0; gx <= gx1; ++gx) {
            const float px = (gx + 0.5f) * cw, py = (gy + 0.5f) * ch;
            // signed distance to the rounded box (negative inside)
            const float qx = std::fabs(px - (x0 + x1) * 0.5f) - ((x1 - x0) * 0.5f - r);
            const float qy = std::fabs(py - (y0 + y1) * 0.5f) - ((y1 - y0) * 0.5f - r);
            const float out = std::hypot(std::max(qx, 0.f), std::max(qy, 0.f)) + std::min(std::max(qx, qy), 0.f) - r;
            const float cover = std::clamp(0.5f - out / cell, 0.f, 1.f);
            m.grid[size_t(gy) * kGridW + gx] = uint8_t(cover * 255.f + 0.5f);
        }
    return m.grid;
}

void endClip(std::vector<bool>& square) {
    const bool own = !square.empty() && square.back();
    if (!square.empty()) square.pop_back();
    if (own) vhx::calls().clipEnd();
    else if (g_vh.maskOff) g_vh.maskOff();
}
void replay(Widget& w, const Place& p) {
    size_t clips = 0;
    int open = 0;
    std::vector<bool> square;  // the phone: which open clips are ViceHook's own, sharp to the pixel, and not a mask
    for (const Cmd& c : w.cmds) {
        switch (c.op) {
            case Op::Rect: {
                const uint32_t col = fade(c.color, p.op);
                if (!(col & 0xFF)) break;
                // whole pixels, as the menu's own rectangles: crisp edges, no gap between neighbours
                const float x0 = std::round(p.ox + c.a * p.k), y0 = std::round(p.oy + c.b * p.k);
                float x1 = std::round(p.ox + (c.a + c.c) * p.k), y1 = std::round(p.oy + (c.b + c.d) * p.k);
                if (x1 <= x0) x1 = x0 + 1;
                if (y1 <= y0) y1 = y0 + 1;
                drawRect(x0 / p.W, y0 / p.H, (x1 - x0) / p.W, (y1 - y0) / p.H, col);
                break;
            }
            case Op::Poly: {
                if (!g_vh.poly) { missing("shapes"); break; }
                float xy[128];
                for (uint32_t i = 0; i < c.count; ++i) {
                    xy[i * 2] = fx(p, w.pts[c.first + i * 2]);
                    xy[i * 2 + 1] = fy(p, w.pts[c.first + i * 2 + 1]);
                }
                g_vh.poly(xy, int(c.count), fade(c.color, p.op));
                break;
            }
            case Op::Line:
                if (!g_vh.line) { missing("lines"); break; }
                g_vh.line(fx(p, c.a), fy(p, c.b), fx(p, c.c), fy(p, c.d), c.e * p.k / p.H, fade(c.color, p.op));
                break;
            case Op::Text: {
                const float size = c.c * p.k / p.H;
                if (g_vh.textFont) g_vh.textFont(c.text.c_str(), fx(p, c.a), fy(p, c.b), size, fade(c.color, p.op), c.align, c.font);
                else drawText(c.text.c_str(), fx(p, c.a), fy(p, c.b), size, fade(c.color, p.op), c.align);
                break;
            }
            case Op::GameText:
                gamefont::draw(c.text, p.ox + c.a * p.k, p.oy + c.b * p.k, c.c * p.k, c.d / c.c, fade(c.color, p.op), p.W, p.H);
                break;
            case Op::Image:
                drawImage(c.tex, fx(p, c.a), fy(p, c.b), c.c * p.k / p.W, c.d * p.k / p.H, std::clamp(c.e * p.op, 0.f, 1.f));
                break;
            case Op::ImagePart:
                if (!vhx::calls().drawImagePart) { missing("parts of images"); break; }
                vhx::calls().drawImagePart(c.tex, c.s[0], c.s[1], c.s[2], c.s[3], fx(p, c.a), fy(p, c.b), c.c * p.k / p.W, c.d * p.k / p.H, std::clamp(c.e * p.op, 0.f, 1.f));
                break;
            case Op::Gradient: {
                if (!vhx::calls().drawGradient) { missing("gradients"); break; }
                // whole pixels, as Rect
                const float x0 = std::round(p.ox + c.a * p.k), y0 = std::round(p.oy + c.b * p.k);
                const float w1 = std::max(1.f, std::round(p.ox + (c.a + c.c) * p.k) - x0), h1 = std::max(1.f, std::round(p.oy + (c.b + c.d) * p.k) - y0);
                const float line = c.s[0] > 0 ? std::max(1.f, c.s[0] * p.k) : 0;
                vhx::calls().drawGradient(x0 / p.W, y0 / p.H, w1 / p.W, h1 / p.H, fade(c.color, p.op), fade(c.to, p.op), c.align, c.e * p.k / p.H, line / p.H);
                break;
            }
            case Op::Glow:
                if (!g_vh.glow) { missing("glows"); break; }
                if (open == 0) g_vh.glow(c.tex, fx(p, c.a), fy(p, c.b), c.c * p.k / p.W, c.d * p.k / p.H, fade(c.color, p.op));
                break;
            case Op::ClipOn: {
                if (w.phone) {
                    square.push_back(c.e * p.k < 0.5f);
                    if (square.back()) {
                        const float x0 = std::round(p.ox + c.a * p.k), y0 = std::round(p.oy + c.b * p.k);
                        const float x1 = std::round(p.ox + (c.a + c.c) * p.k), y1 = std::round(p.oy + (c.b + c.d) * p.k);
                        vhx::calls().clipBegin(x0 / p.W, y0 / p.H, (x1 - x0) / p.W, (y1 - y0) / p.H);
                        ++open;
                        break;
                    }
                }
                if (!g_vh.maskOn || !g_vh.maskOff) { missing("clipping"); break; }
                const std::vector<uint8_t>& grid = maskFor(w, clips++, p, c);
                g_vh.maskOn(grid.data(), kGridW, w.phone ? kPhoneGridH : kGridH);
                ++open;
                break;
            }
            case Op::ClipOff:
                if (open > 0) { endClip(square); --open; }
                break;
        }
    }
    while (open-- > 0) endClip(square);  // one left open ends with the widget
}

// Where a widget is this frame: its top left in window pixels and pixels per unit.
Place placeOf(const Widget& w, float W, float H) {
    Place p;
    p.W = W, p.H = H;
    const float base = H / 1080.f;
    if (w.d.flags & KEROSENE_HUD_FULLSCREEN) {
        p.k = base;
        return p;
    }
    const float all = base * float(g_cfg.scale) / 100.f;
    p.k = all * float(w.lay.scale) / 100.f;
    p.op = float(w.lay.opacity) / 100.f;
    const float ww = w.w * p.k, hh = w.hgt * p.k;
    const int ax = w.lay.anchor % 3, ay = w.lay.anchor / 3;
    p.ox = float(ax) * (W - ww) * 0.5f + float(w.lay.x) * all;
    p.oy = float(ay) * (H - hh) * 0.5f + float(w.lay.y) * all;
    // kept on the window (a widget bigger than it sits at its top left)
    p.ox = ww >= W ? 0.f : std::clamp(p.ox, 0.f, W - ww);
    p.oy = hh >= H ? 0.f : std::clamp(p.oy, 0.f, H - hh);
    return p;
}

// ---- the pages -------------------------------------------------------------------------------------------------------
int g_page = -1, g_widgetPage = -1;
Handle g_sel = 0;

std::string savedKey(const Widget& w) { return "hud_widget." + w.ownerId + "." + w.d.id; }
void persist(Widget& w) {
    if (w.lay == w.def) g_saved.erase(savedKey(w));
    else g_saved[savedKey(w)] = layoutText(w.lay);
    w.want = true;
    settingsm::save();
}

// An anchor's default offset: 24 units in from the edges it's at, none on a centred axis.
void anchorMargins(int anchor, int* x, int* y) {
    const int ax = anchor % 3, ay = anchor / 3;
    *x = ax == 0 ? 24 : ax == 2 ? -24 : 0;
    *y = ay == 0 ? 24 : ay == 2 ? -24 : 0;
}

void rebuildWidget(ui::Menu& m) {
    Widget* w = get(g_sel);
    if (!w) {
        m.info("Gone", "This widget's addon stopped, so the widget went with it.");
        return;
    }
    m.title = w->d.name;
    const bool full = w->d.flags & KEROSENE_HUD_FULLSCREEN;
    m.toggle("Show", &w->lay.on, "Draw this widget. Its addon can still hide it at times (a speedometer on foot).",
             [w] { persist(*w); });
    if (!full) {
        m.list("Anchor", &w->lay.anchor, {std::begin(kAnchors), std::end(kAnchors)},
               "The point of the screen it keeps to. Changing it puts the widget there, then Horizontal and Vertical move it.",
               [w] { anchorMargins(w->lay.anchor, &w->lay.x, &w->lay.y); persist(*w); })
            .noWrap();
        m.integer("Horizontal", &w->lay.x, -4000, 4000, 4, "%d px", "Moves it left or right from its anchor (pixels at 1080p; "
                  "hold Left or Right to move faster).", [w] { persist(*w); });
        m.integer("Vertical", &w->lay.y, -4000, 4000, 4, "%d px", "Moves it up or down from its anchor (pixels at 1080p).",
                  [w] { persist(*w); });
        m.integer("Size", &w->lay.scale, 25, 400, 5, "%d%%", "How big it is. Settings > HUD Widgets > Size of All "
                  "scales every widget too.", [w] { persist(*w); });
        m.integer("Opacity", &w->lay.opacity, 10, 100, 5, "%d%%", "See-through at lower values.", [w] { persist(*w); });
    }
    m.toggle("Hide While the Menu Is Open", &w->lay.hideMenu, "Out of the way while you use Aerosine's menu.", [w] { persist(*w); });
    m.toggle("Keep in Clean Recording Mode", &w->lay.showClean, "Clean recording mode hides everything Aerosine draws; "
             "on, this widget stays (a speedometer in a video).", [w] { persist(*w); });
    m.action("Reset", "Back to where and how its addon put it.", [w] {
        w->lay = w->def;
        persist(*w);
        ui::refresh();
    });
    m.info("From", "The addon that draws it.", [w] { return w->ownerName; });
    if (!w->d.desc.empty()) m.info("About", w->d.desc);
    m.info("Draw Time", "How long its addon takes to draw it: on average, and at most so far. Aerosine shows the last "
           "drawing between draws, so a slow draw only costs when it happens.",
           [w] { return w->drawn ? util::fmt("%.2f ms (most %.2f)", w->msAvg, w->msPeak) : std::string("-"); });
    m.info("Draws", "How often its addon redraws it.", [w] {
        if (w->d.flags & KEROSENE_HUD_ON_DEMAND) return i18n::tr("when it changes");
        if (w->d.hz <= 0) return i18n::tr("every frame");
        return util::fmt(i18n::tr("%g a second").c_str(), double(w->d.hz));
    });
}

void rebuildPage(ui::Menu& m) {
    m.toggle("Show HUD Widgets", &g_cfg.enabled, "Every widget addons draw on the screen. Off hides them all at once "
             "(your choices for each stay).", [] { settingsm::save(); });
    m.integer("Size of All", &g_cfg.scale, 50, 200, 5, "%d%%", "Every widget bigger or smaller, on top of its own Size.",
              [] { for (auto& w : g_widgets) w->want = true; settingsm::save(); });
    bool any = false;
    for (auto& up : g_widgets) {
        Widget* w = up.get();
        if (w->removed) continue;
        if (!any) m.info("---- Widgets ----", "");
        any = true;
        const Handle h = w->h;
        m.link(w->d.name, g_widgetPage, util::fmt(i18n::tr("From %s. Open it to show or hide, move, resize or fade it: it's "
                                                           "drawn with a frame while you do.").c_str(), w->ownerName.c_str()),
               [h] { g_sel = h; })
            .val([w] { return i18n::tr(w->lay.on ? (w->onScreen ? "On" : "On, hidden now") : "Off"); });
    }
    if (!any)
        m.info("No widgets yet", "Addons that draw on the screen (speedometers, minimaps, custom HUDs) put a widget here "
               "for each thing they show, to place and size as you like.");
}

}  // namespace

// ============================================================================================================================
//  The module's interface (kerosene.h)
// ============================================================================================================================
Handle create(void* owner, const std::string& ownerId, const std::string& ownerName, const Desc& d, DrawFn draw) {
    for (auto& w : g_widgets)
        if (!w->removed && w->owner == owner && w->d.id == d.id) return 0;
    auto w = std::make_unique<Widget>();
    w->h = Handle(g_widgets.size() + 1);
    w->owner = owner;
    w->ownerId = ownerId;
    w->ownerName = ownerName;
    w->d = d;
    w->draw = std::move(draw);
    w->w = d.w, w->hgt = d.h;
    Layout def;
    def.on = !(d.flags & KEROSENE_HUD_OFF_BY_DEFAULT);
    def.anchor = std::clamp(d.anchor, 0, 8);
    def.x = int(std::lround(std::clamp(d.x, -4000.f, 4000.f)));
    def.y = int(std::lround(std::clamp(d.y, -4000.f, 4000.f)));
    def.scale = std::clamp(int(std::lround(d.scale * 100.f)), 25, 400);
    def.hideMenu = (d.flags & KEROSENE_HUD_HIDE_IN_MENU) != 0;
    w->def = w->lay = def;
    if (auto it = g_saved.find(savedKey(*w)); it != g_saved.end()) parseLayout(it->second, &w->lay);
    const Handle h = w->h;
    g_widgets.push_back(std::move(w));
    return h;
}
bool remove(void* owner, Handle h) {
    Widget* w = get(h);
    if (!w || w->owner != owner) return false;
    w->removed = true;
    w->cmds.clear(), w->pts.clear(), w->masks.clear();
    if (g_rec != w) w->draw = nullptr;  // a widget removed from inside its own draw lets go of it once the draw is over
    if (g_sel == h) ui::refresh();
    return true;
}
void removeAll(void* owner) {
    for (auto& w : g_widgets)
        if (!w->removed && w->owner == owner) remove(owner, w->h);
    for (Tex& t : g_tex)
        if (t.owner == owner && !t.released) {
            t.released = true;
            if (t.pixels) g_freePixels.push_back(t.vh);
            else if (g_vh.release) g_vh.release(t.vh);
        }
    for (BFont& f : g_fonts)
        if (f.owner == owner && f.ok) {
            f.ok = false;
            for (auto& g : f.g)
                if (g.tex >= 0 && g_vh.release) g_vh.release(g.tex);
        }
    if (g_rec && g_rec->owner == owner) g_rec = nullptr;
}
int count(void* owner) {
    int n = 0;
    for (auto& w : g_widgets) n += !w->removed && w->owner == owner;
    return n;
}
bool setVisible(void* owner, Handle h, bool v) {
    Widget* w = get(h);
    if (!w || w->owner != owner) return false;
    if (w->addonVisible != v) w->want = true;
    w->addonVisible = v;
    return true;
}
bool setSize(void* owner, Handle h, float wd, float ht) {
    Widget* w = get(h);
    if (!w || w->owner != owner || !(wd > 0) || !(ht > 0) || wd > 8000 || ht > 8000) return false;
    w->w = wd, w->hgt = ht, w->want = true;
    return true;
}
bool redraw(void* owner, Handle h) {
    Widget* w = get(h);
    if (!w || w->owner != owner) return false;
    w->want = true;
    return true;
}
bool info(void* owner, Handle h, KeroHudInfoV1* out) {
    Widget* w = get(h);
    if (!w || w->owner != owner) return false;
    out->enabled = w->lay.on ? 1u : 0u;
    out->on_screen = w->onScreen ? 1u : 0u;
    out->x = w->sx, out->y = w->sy, out->width = w->sw, out->height = w->sh;
    out->scale = float(w->lay.scale) / 100.f;
    out->opacity = float(w->lay.opacity) / 100.f;
    return true;
}

bool recording(void* owner) { return g_rec && g_rec->owner == owner; }

void rect(float x, float y, float w, float h, uint32_t color) {
    if (!g_rec || !(color & 0xFF) || !fin(x) || !fin(y) || !fin(w) || !fin(h) || w <= 0 || h <= 0) return;
    push(Cmd{Op::Rect, 0, 0, color, x, y, w, h});
}
void boxStyled(float x, float y, float w, float h, const KeroBoxStyleV1* s) {
    if (!g_rec || !s || s->size < offsetof(KeroBoxStyleV1, radius) || !fin(x) || !fin(y) || !fin(w) || !fin(h)) return;
    KeroBoxStyleV1 st{};
    memcpy(&st, s, std::min<size_t>(s->size, sizeof st));
    for (float* f : {&st.radius, &st.border_width, &st.shadow_size, &st.shadow_x, &st.shadow_y})
        if (!fin(*f)) *f = 0;
    st.radius = std::max(0.f, st.radius);
    box(x, y, w, h, st);
}
void line(float x0, float y0, float x1, float y1, float width, uint32_t color) {
    if (!g_rec || !(color & 0xFF) || !fin(x0) || !fin(y0) || !fin(x1) || !fin(y1) || !fin(width)) return;
    Cmd c{Op::Line, 0, 0, color, x0, y0, x1, y1, std::max(0.f, width)};
    push(std::move(c));
}
void lines(const float* xy, uint32_t n, float width, uint32_t color, bool closed) {
    if (!g_rec || !xy || n < 2 || n > 4096 || !(color & 0xFF) || !fin(width)) return;
    for (uint32_t i = 0; i < 2 * n; ++i)
        if (!fin(xy[i])) return;
    const uint32_t segs = closed && n > 2 ? n : n - 1;
    for (uint32_t i = 0; i < segs; ++i) line(xy[i * 2], xy[i * 2 + 1], xy[(i + 1) % n * 2], xy[(i + 1) % n * 2 + 1], width, color);
    // round joins where the line turns, once it's thick enough for the corners to show
    if (width * g_recK >= 3.f)
        for (uint32_t i = closed ? 0 : 1; i < (closed ? n : n - 1); ++i) circle(xy[i * 2], xy[i * 2 + 1], width * 0.5f, 0, color);
}
void poly(const float* xy, uint32_t n, uint32_t color) {
    if (!g_rec || !xy || n < 3 || n > 64) return;
    for (uint32_t i = 0; i < 2 * n; ++i)
        if (!fin(xy[i])) return;
    pushPoly(std::vector<float>(xy, xy + 2 * n), color);
}
void circle(float cx, float cy, float r, float width, uint32_t color) {
    if (!g_rec || !(color & 0xFF) || !fin(cx) || !fin(cy) || !fin(r) || !fin(width) || r <= 0) return;
    if (width <= 0 || width >= r) {
        const int sides = sidesFor(r);
        if (sides <= 64) {
            std::vector<float> xy;
            for (int i = 0; i < sides; ++i) at(cx, cy, r, 2.f * kPi * i / sides, xy);
            pushPoly(xy, color);
        } else {
            ringPart(cx, cy, r, 0.f, 0.f, 2.f * kPi, color);
        }
        return;
    }
    ringPart(cx, cy, r, r - width, 0.f, 2.f * kPi, color);
}
void arc(float cx, float cy, float r, float width, float a0, float a1, uint32_t color) {
    if (!g_rec || !(color & 0xFF) || !fin(cx) || !fin(cy) || !fin(r) || !fin(width) || !fin(a0) || !fin(a1) || r <= 0) return;
    const float d2r = kPi / 180.f;
    ringPart(cx, cy, r, width <= 0 ? 0.f : std::max(0.f, r - width), a0 * d2r, a1 * d2r, color);
}
void textSimple(float x, float y, const char* s, float size, uint32_t color, uint32_t flags) {
    if (!g_rec || !s || !fin(x) || !fin(y) || !fin(size) || size <= 0) return;
    Style st;
    st.size = std::min(size, 2000.f), st.color = color, st.flags = flags & ~uint32_t(KEROSENE_TEXT_WRAP | KEROSENE_TEXT_ELLIPSIS);
    text(x, y, util::utf8Prefix(s, 4000), st);
}
void textStyled(float x, float y, const char* s, const KeroTextStyleV1* style) {
    if (!g_rec || !s || !style || !fin(x) || !fin(y)) return;
    text(x, y, util::utf8Prefix(s, 4000), styleOf(style));
}
float measure(const char* s, const KeroTextStyleV1* style, float* outH) {
    if (outH) *outH = 0;
    if (!s || !style) return 0;
    const Style st = styleOf(style);
    const std::vector<std::string> ls = layoutLines(util::utf8Prefix(s, 4000), st);
    float w = 0;
    for (const std::string& l : ls) w = std::max(w, lineWidth(l, st));
    const SysFont& sf = bfont(st.font) ? kSys[0] : sysOf(st);
    if (outH) *outH = ls.empty() ? 0.f : lineStep(st) * float(ls.size() - 1) + st.size * sf.line;
    return w;
}
void image(uint32_t tex, float x, float y, float w, float h, float opacity, uint32_t glow) {
    if (!g_rec || !tex || tex > g_tex.size() || !fin(x) || !fin(y) || !fin(w) || !fin(h) || !fin(opacity)) return;
    const Tex& t = g_tex[tex - 1];
    if (t.released || t.owner != g_rec->owner || t.vh < 0) return;
    if (w <= 0 && h <= 0) w = float(t.w), h = float(t.h);
    else if (h <= 0) h = t.w ? w * float(t.h) / float(t.w) : w;
    else if (w <= 0) w = t.h ? h * float(t.w) / float(t.h) : h;
    if (!(w > 0) || !(h > 0)) return;
    Cmd c{glow ? Op::Glow : Op::Image};
    c.tex = t.vh, c.a = x, c.b = y, c.c = w, c.d = h, c.e = std::clamp(opacity, 0.f, 1.f), c.color = glow;
    push(std::move(c));
}
void imagePart(uint32_t tex, const float src[4], float x, float y, float w, float h, float opacity) {
    if (!g_rec || !tex || tex > g_tex.size() || !fin(x) || !fin(y) || !fin(w) || !fin(h) || !fin(opacity)) return;
    const Tex& t = g_tex[tex - 1];
    if (t.released || t.owner != g_rec->owner || t.vh < 0) return;
    float sx = src[0], sy = src[1], sw = src[2], sh = src[3];
    if (!fin(sx) || !fin(sy) || !fin(sw) || !fin(sh) || !(sw > 0) || !(sh > 0)) return;
    if (w <= 0 && h <= 0) w = sw, h = sh;
    else if (h <= 0) h = w * sh / sw;
    else if (w <= 0) w = h * sw / sh;
    // Only what's in the picture, and that in its own place.
    const float x0 = std::max(sx, 0.f), y0 = std::max(sy, 0.f), x1 = std::min(sx + sw, float(t.w)), y1 = std::min(sy + sh, float(t.h));
    if (!(x1 > x0) || !(y1 > y0)) return;
    const float kx = w / sw, ky = h / sh;
    Cmd c{Op::ImagePart};
    c.tex = t.vh, c.e = std::clamp(opacity, 0.f, 1.f);
    c.a = x + (x0 - sx) * kx, c.b = y + (y0 - sy) * ky, c.c = (x1 - x0) * kx, c.d = (y1 - y0) * ky;
    c.s[0] = x0, c.s[1] = y0, c.s[2] = x1 - x0, c.s[3] = y1 - y0;
    if (!fin(c.a) || !fin(c.b) || !fin(c.c) || !fin(c.d) || !(c.c > 0) || !(c.d > 0)) return;
    push(std::move(c));
}
void gradient(float x, float y, float w, float h, uint32_t from, uint32_t to, bool across, float radius, float line) {
    if (!g_rec || !((from | to) & 0xFF) || !fin(x) || !fin(y) || !fin(w) || !fin(h) || !fin(radius) || !fin(line) || w <= 0 || h <= 0) return;
    Cmd c{Op::Gradient, uint8_t(across), 0, from, x, y, w, h, std::clamp(radius, 0.f, std::min(w, h) * 0.5f)};
    c.s[0] = std::max(0.f, line), c.to = to;
    push(std::move(c));
}
void clipBegin(float x, float y, float w, float h, float radius) {
    if (!g_rec || !fin(x) || !fin(y) || !fin(w) || !fin(h) || !fin(radius)) return;
    push(Cmd{Op::ClipOn, 0, 0, 0, x, y, std::max(0.f, w), std::max(0.f, h), std::max(0.f, radius)});
}
void clipEnd() {
    if (g_rec) push(Cmd{Op::ClipOff});
}
bool worldToUnits(const float xyz[3], float out[2]) {
    if (!g_rec || g_rec->phone || !xyz || !out || !fin(xyz[0]) || !fin(xyz[1]) || !fin(xyz[2])) return false;
    float sx = 0, sy = 0;
    if (!game::worldToScreen(Vector3{xyz[0], xyz[1], xyz[2]}, &sx, &sy)) return false;
    const float W = 1.f / ui::PX(1.f), H = 1.f / ui::PY(1.f);
    out[0] = (sx * W - g_recOx) / g_recK;
    out[1] = (sy * H - g_recOy) / g_recK;
    return std::isfinite(out[0]) && std::isfinite(out[1]);
}

uint32_t textureLoad(void* owner, const std::wstring& path) {
    if (!util::fileExists(path)) return 0;
    const int vh = createTexture(util::toUtf8(path).c_str());
    if (vh < 0) return 0;
    Tex t;
    t.owner = owner, t.vh = vh;
    imageSize(path, &t.w, &t.h);
    g_tex.push_back(t);
    return uint32_t(g_tex.size());
}
uint32_t textureCreate(void* owner, uint32_t w, uint32_t h, const uint32_t* rgba) {
    resolve(util::now());
    if (!rgba || !w || !h || w > 4096 || h > 4096) return 0;
    const std::vector<uint32_t> px = toBgra(rgba, size_t(w) * h);
    int vh = -1;
    if (!g_freePixels.empty()) {  // ViceHook never forgets a texture: a released one is used again
        vh = pixtex::update(g_freePixels.back(), px.data(), int(w), int(h));
        g_freePixels.pop_back();
    }
    if (vh < 0) vh = pixtex::create(px.data(), int(w), int(h));
    if (vh < 0) return 0;
    Tex t;
    t.owner = owner, t.vh = vh, t.w = w, t.h = h, t.pixels = true;
    g_tex.push_back(t);
    return uint32_t(g_tex.size());
}
int textureUpdate(void* owner, uint32_t tex, uint32_t w, uint32_t h, const uint32_t* rgba) {
    if (!tex || tex > g_tex.size()) return KEROSENE_BAD_HANDLE;
    Tex& t = g_tex[tex - 1];
    if (t.owner != owner || t.released) return KEROSENE_BAD_HANDLE;
    if (!t.pixels || !rgba || !w || !h || w > 4096 || h > 4096) return KEROSENE_BAD_ARG;
    const std::vector<uint32_t> px = toBgra(rgba, size_t(w) * h);
    const int vh = pixtex::update(t.vh, px.data(), int(w), int(h));
    if (vh < 0) return KEROSENE_ERROR;
    t.vh = vh, t.w = w, t.h = h;
    return KEROSENE_OK;
}
int textureSize(void* owner, uint32_t tex, uint32_t out[2]) {
    if (!tex || tex > g_tex.size()) return KEROSENE_BAD_HANDLE;
    const Tex& t = g_tex[tex - 1];
    if (t.owner != owner || t.released) return KEROSENE_BAD_HANDLE;
    if (!out) return KEROSENE_BAD_ARG;
    out[0] = t.w, out[1] = t.h;
    return t.w && t.h ? KEROSENE_OK : KEROSENE_ERROR;
}
int textureRelease(void* owner, uint32_t tex) {
    if (!tex || tex > g_tex.size()) return KEROSENE_BAD_HANDLE;
    Tex& t = g_tex[tex - 1];
    if (t.owner != owner || t.released) return KEROSENE_BAD_HANDLE;
    t.released = true;
    bool shared = false;  // ViceHook gives one file one id: another live handle may still draw it
    for (const Tex& o : g_tex) shared = shared || (&o != &t && !o.released && o.vh == t.vh);
    if (t.pixels) g_freePixels.push_back(t.vh);
    else if (!shared && g_vh.release) g_vh.release(t.vh);
    return KEROSENE_OK;
}
int textureCount(void* owner) {
    int n = 0;
    for (const Tex& t : g_tex) n += t.owner == owner && !t.released;
    return n;
}
uint32_t fontLoad(void* owner, const std::wstring& dir) {
    BFont f;
    f.owner = owner;
    std::wstring d = dir;
    if (!d.empty() && d.back() != L'\\' && d.back() != L'/') d += L'\\';
    if (!loadBFont(d, "", &f)) return 0;
    g_fonts.push_back(std::move(f));
    return uint32_t(256 + g_fonts.size() - 1);
}

void draw(double now) {
    resolve(now);
    const float W = 1.f / ui::PX(1.f), H = 1.f / ui::PY(1.f);
    if (!(W > 1) || !(H > 1)) return;
    const bool clean = ui::settings.cleanMode, menu = ui::isOpen();
    const Handle editing = menu && ui::currentMenu() == g_widgetPage ? g_sel : 0;
    if (g_pdWaited && gamefont::ready()) {  // the game's Pricedown came: text laid out without it is drawn again
        g_pdWaited = false;
        for (auto& w : g_widgets) w->want = true;
        g_phone.want = true;
    }
    for (size_t i = 0; i < g_widgets.size(); ++i) {
        Widget& w = *g_widgets[i];
        w.onScreen = false;
        if (w.removed) continue;
        const bool edit = w.h == editing;
        const bool show = edit || (g_cfg.enabled && w.lay.on && w.addonVisible && (!clean || w.lay.showClean) && !(menu && w.lay.hideMenu));
        if (!show) continue;
        const Place p = placeOf(w, W, H);
        const bool full = w.d.flags & KEROSENE_HUD_FULLSCREEN;
        const float bw = full ? W / p.k : w.w, bh = full ? 1080.f : w.hgt;
        const bool onDemand = w.d.flags & KEROSENE_HUD_ON_DEMAND;
        const bool due = edit || w.want || !w.drawn || std::fabs(p.k - w.k) > 1e-4f * w.k ||
                         (!onDemand && (w.d.hz <= 0 || now - w.last >= 1.0 / w.d.hz - 0.002 || now < w.last));
        if (due && w.draw) {
            KeroHudFrameV1 fr{};
            fr.size = sizeof fr;
            fr.hud = w.h;
            fr.flags = (edit ? KEROSENE_FRAME_EDITING : 0u) | (menu ? KEROSENE_FRAME_MENU_OPEN : 0u) | (clean ? KEROSENE_FRAME_RECORDING : 0u);
            fr.width = bw, fr.height = bh, fr.scale = p.k, fr.window_width = W, fr.window_height = H;
            fr.time = now, fr.dt = w.drawn ? std::max(0.0, now - w.last) : 0.0;
            w.cmds.clear(), w.pts.clear();
            g_rec = &w, g_recK = p.k, g_recOx = p.ox, g_recOy = p.oy;
            const double t0 = util::now();
            const bool ok = w.draw(fr);
            const double ms = (util::now() - t0) * 1000.0;
            g_rec = nullptr;
            if (w.removed) {  // removed while it drew (its addon stopped, or it removed itself)
                w.draw = nullptr;
                continue;
            }
            if (!ok) w.cmds.clear(), w.pts.clear();
            w.msAvg = w.drawn ? w.msAvg * 0.9 + ms * 0.1 : ms;
            w.msPeak = std::max(w.msPeak, ms);
            w.drawn = true, w.want = false, w.last = now, w.k = p.k;
        }
        replay(w, p);
        if (edit) {  // a frame round it while its page is open, and its name; an empty one shows where it is
            const uint32_t ac = ui::accent();
            const float x0 = std::round(p.ox), y0 = std::round(p.oy), x1 = std::round(p.ox + bw * p.k), y1 = std::round(p.oy + bh * p.k);
            if (w.cmds.empty()) drawRect(x0 / W, y0 / H, (x1 - x0) / W, (y1 - y0) / H, 0x0A071360u);
            for (int e = 0; e < 2; ++e) {
                drawRect(x0 / W, (y0 + e) / H, (x1 - x0) / W, 1 / H, ac);
                drawRect(x0 / W, (y1 - 1 - e) / H, (x1 - x0) / W, 1 / H, ac);
                drawRect((x0 + e) / W, y0 / H, 1 / W, (y1 - y0) / H, ac);
                drawRect((x1 - 1 - e) / W, y0 / H, 1 / W, (y1 - y0) / H, ac);
            }
            const float ts = std::max(13.f, 15.f * H / 1080.f);
            drawText(w.d.name.c_str(), x0 / W, (y0 - ts * 1.45f < 0 ? y1 + 2 : y0 - ts * 1.45f) / H, ts / H, 0xFFFFFFFFu, 0);
        }
        w.onScreen = true;
        if (!w.cmds.empty() || edit) ui::noteDrew();
        w.sx = p.ox / W, w.sy = p.oy / H, w.sw = bw * p.k / W, w.sh = bh * p.k / H;
        w.bw = bw, w.bh = bh;
    }
}

// ---- (API 1.4) the phone's screen: addon_phone.inl says whose, and puts it there --------------------------------------
bool phoneDraw(void* owner, const std::string& ownerId, const std::string& id, float hz, const DrawFn& fn, double now) {
    resolve(now);
    Widget& w = g_phone;
    if (w.owner != owner || w.d.id != id) phoneForget(), w.owner = owner, w.ownerId = ownerId, w.d.id = id;
    if (!w.want && w.drawn && hz > 0 && now - w.last < 1.0 / hz - 0.002 && now >= w.last) return true;
    KeroHudFrameV1 fr{};
    fr.size = sizeof fr;
    fr.flags = (ui::isOpen() ? KEROSENE_FRAME_MENU_OPEN : 0u) | (ui::settings.cleanMode ? KEROSENE_FRAME_RECORDING : 0u);
    fr.width = KEROSENE_PHONE_WIDTH, fr.height = KEROSENE_PHONE_HEIGHT, fr.scale = 1;
    fr.window_width = 1.f / ui::PX(1.f), fr.window_height = 1.f / ui::PY(1.f);
    fr.time = now, fr.dt = w.drawn ? std::max(0.0, now - w.last) : 0.0;
    w.cmds.clear(), w.pts.clear(), w.want = false;
    g_rec = &w, g_recK = 1, g_recOx = g_recOy = 0;
    const bool ok = fn(fr);
    g_rec = nullptr;
    if (w.owner != owner) return false;  // removed while it drew: phoneForget has emptied it, and it may have drawn on
    if (!ok) w.cmds.clear(), w.pts.clear();
    w.drawn = true, w.last = now;
    return ok;
}
// The app's name under its tile: a pill where the game puts its own.
void phonePill(const std::string& name) {
    constexpr float kSize = 26, kPad = 26, kTop = 870, kHigh = 56, kMost = KEROSENE_PHONE_WIDTH - 32;
    phoneForget();
    Style st;
    st.size = kSize, st.flags = KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE;
    const std::string s = ellipsis(name, kMost - 2 * kPad, st);
    const float w = std::clamp(lineWidth(s, st) + 2 * kPad, 2 * kHigh, kMost), mid = KEROSENE_PHONE_WIDTH / 2.f;
    g_rec = &g_phone, g_recK = 1;
    pushPoly(roundRect(mid - w / 2, kTop, w, kHigh, kHigh / 2), 0x2A5CAADC);
    text(mid, kTop + kHigh / 2, s, st);
    g_rec = nullptr;
}
void phoneRedraw() { g_phone.want = true; }
// What was recorded last, into the layer ViceHook is recording. BLACK: the whole screen, so the game's own doesn't show through.
void phoneReplay(bool black) {
    if (black) drawRect(0, 0, 1, 1, 0x000000FF);
    Place p;
    p.W = KEROSENE_PHONE_WIDTH, p.H = KEROSENE_PHONE_HEIGHT;
    replay(g_phone, p);
}
void phoneForget() {
    Widget& w = g_phone;
    w.cmds.clear(), w.pts.clear(), w.masks.clear(), w.d.id.clear(), w.ownerId.clear();
    w.owner = nullptr, w.want = true, w.drawn = w.overSaid = false;
}

// (API 1.3, mouse_in_hud) A point of the window (0..1) in a widget's units: 1 inside its box, 0 outside, -1 when it
// isn't on the screen, -2 when it isn't the owner's.
int pointIn(void* owner, Handle h, float fx, float fy, float* ux, float* uy) {
    const Widget* w = get(h);
    if (!w || w->owner != owner) return -2;
    if (!w->onScreen || !(w->sw > 0) || !(w->sh > 0)) return -1;
    *ux = (fx - w->sx) / w->sw * w->bw;
    *uy = (fy - w->sy) / w->sh * w->bh;
    return *ux >= 0 && *uy >= 0 && *ux < w->bw && *uy < w->bh ? 1 : 0;
}

int buildMenu() {
    g_page = ui::create("HUD Widgets");
    g_widgetPage = ui::create("HUD Widget");
    ui::get(g_page).remember = false;  // saved by this file (settings.ini: hud_enabled, hud_scale, hud_widget.*)
    ui::get(g_widgetPage).remember = false;
    ui::get(g_page).rebuild = rebuildPage;
    ui::get(g_widgetPage).rebuild = rebuildWidget;
    return g_page;
}
int menu() { return g_page; }

void readSettings(const util::Ini& ini) {
    g_cfg.enabled = ini.geti("hud_enabled", 1) != 0;
    g_cfg.scale = std::clamp(ini.geti("hud_scale", 100), 50, 200);
    g_saved.clear();
    for (const auto& kv : ini.kv)
        if (kv.first.compare(0, 11, "hud_widget.") == 0) g_saved[kv.first] = kv.second;
    for (auto& w : g_widgets)
        if (!w->removed) {
            w->lay = w->def;
            if (auto it = g_saved.find(savedKey(*w)); it != g_saved.end()) parseLayout(it->second, &w->lay);
        }
}
void writeSettings(util::Ini& ini) {
    ini.seti("hud_enabled", g_cfg.enabled ? 1 : 0);
    ini.seti("hud_scale", g_cfg.scale);
    // a widget put back to its addon's defaults loses its line; one of an addon not loaded now keeps it
    for (auto& w : g_widgets)
        if (!w->removed && w->lay == w->def) {
            const std::string k = savedKey(*w);
            ini.kv.erase(std::remove_if(ini.kv.begin(), ini.kv.end(), [&](const auto& p) { return p.first == k; }), ini.kv.end());
        }
    for (const auto& [k, v] : g_saved) ini.set(k, v);
}

std::vector<std::string> testDrawn() {  // the simulator: name of each widget on screen
    std::vector<std::string> out;
    for (auto& w : g_widgets)
        if (!w->removed && w->onScreen) out.push_back(w->ownerId + "/" + w->d.id);
    return out;
}
}  // namespace hud
