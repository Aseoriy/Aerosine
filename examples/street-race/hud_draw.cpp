// Teaches: how the screen looks. It knows nothing about the race.
// What each function is for is in the .h file of the same name.
#include "hud_draw.h"
#include "icons.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace {
const KeroseneApiV1* g_api;
void* g_c;
KeroTexture g_sheet;

// ---- the look, all in one place: change these first ---------------------------------------------------------------------
// Colours are 0xRRGGBBAA: red, green, blue, then how solid it is. FF is solid, 00 is invisible.
constexpr uint32_t kInk = 0x0A0E18FF, kPanel = 0x0A0E18D0, kPanelTo = 0x141A2AD0, kEdge = 0xFFFFFF24, kTrack = 0xFFFFFF26;
constexpr uint32_t kWhite = 0xFFFFFFFF, kDim = 0xFFFFFFA8, kCyan = 0x22D3EEFF, kPink = 0xFF3D9AFF, kGood = 0x3DFFA2FF, kBad = 0xFF5470FF;
constexpr uint32_t kGold = 0xF5B921FF, kGhost = 0xB79CFFFF;
constexpr uint32_t kNum = KEROSENE_FONT_CONDENSED, kLabel = KEROSENE_FONT_SEMICONDENSED;
constexpr uint32_t kMid = KEROSENE_TEXT_MIDDLE, kCenter = KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE, kRight = KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_MIDDLE;

uint32_t alpha(uint32_t c, float a) { return (c & 0xFFFFFF00u) | uint32_t(float(c & 0xFF) * std::clamp(a, 0.f, 1.f) + 0.5f); }
float clamp01(float v) { return std::clamp(v, 0.f, 1.f); }
// Movement that starts fast and settles looks alive; the same speed all the way looks like a machine.
float easeOut(float t) { t = 1 - clamp01(t); return 1 - t * t * t; }
float easeBack(float t) { t = clamp01(t) - 1; return 1 + 2.7f * t * t * t + 1.7f * t * t; }  // a little too far, then back

void text(float x, float y, const char* s, float size, uint32_t color, uint32_t font, uint32_t flags) {
    KeroTextStyleV1 st = KEROSENE_TEXT_STYLE(size, color);
    st.font = font, st.flags = flags;
    st.effect_size = std::min(size / 14, 2.5f), st.effect_color = alpha(0x00000090, float(color & 0xFF) / 255);  // the usual shadow is too heavy on big numbers
    g_api->draw_text_ex(g_c, x, y, s, &st);
}
void icon(int cell, float x, float y, float size, float opacity = 1) {
    if (!g_sheet || !KEROSENE_API_HAS(g_api, draw_image_part)) return;  // Kerosene before 0.15.0: no icons, and everything else as it is
    g_api->draw_image_part(g_c, g_sheet, float(cell % icons::kCols * icons::kCell), float(cell / icons::kCols * icons::kCell), icons::kCell, icons::kCell, x, y, size, size, opacity);
}
// A rectangle that fades from one colour to another. line above 0: only its outline. An older Kerosene draws it with draw_box, which looks
// the same and costs more.
void fade(float x, float y, float w, float h, uint32_t from, uint32_t to, int across, float radius, float line) {
    if (KEROSENE_API_HAS(g_api, draw_gradient)) { g_api->draw_gradient(g_c, x, y, w, h, from, to, across, radius, line); return; }
    KeroBoxStyleV1 box = {sizeof box};
    box.radius = radius;
    if (line > 0) box.border = from, box.border_width = line;
    else box.fill = from, box.fill_to = to, box.horizontal = uint32_t(across);
    g_api->draw_box(g_c, x, y, w, h, &box);
}
void panel(float x, float y, float w, float h, float r, float a = 1) {
    KeroBoxStyleV1 shadow = {sizeof shadow};
    shadow.radius = r, shadow.shadow = alpha(0x00000070, a), shadow.shadow_size = 14, shadow.shadow_y = 4;
    g_api->draw_box(g_c, x, y, w, h, &shadow);
    fade(x, y, w, h, alpha(kPanelTo, a), alpha(kPanel, a), 0, r, 0);
    fade(x, y, w, h, alpha(0xFFFFFF38, a), alpha(0xFFFFFF0A, a), 0, r, 1.5f);  // light from above on the edge
}
// "1:02" big and ".37" small, both from the same point: the digits stay where they are while they count
void timer(float x, float y, double t, float size, uint32_t color) {
    const int cs = hundredths(t);
    char a[16], b[8];
    snprintf(a, sizeof a, "%d:%02d", cs / 6000, cs / 100 % 60), snprintf(b, sizeof b, ".%02d", cs % 100);
    text(x, y, a, size, color, kNum, KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_BASELINE | KEROSENE_TEXT_SHADOW);
    text(x + size * 0.03f, y, b, size * 0.58f, alpha(color, 0.8f), kNum, KEROSENE_TEXT_LEFT | KEROSENE_TEXT_BASELINE | KEROSENE_TEXT_SHADOW);
}
}  // namespace

void hudInit(const KeroseneApiV1* api, KeroTexture sheet) { g_api = api, g_c = api->context, g_sheet = sheet; }

void drawStrip(const View& v, const KeroHudFrameV1*) {
    panel(20, 12, 600, 92, 20);
    // the next gate: an arrow that turns, and how far
    const float a = v.bearing * 0.0174533f, cx = 62, cy = 58, s = std::sin(a), c = std::cos(a);
    const auto turn = [&](float x, float y, float* o) { o[0] = cx + x * c - y * s, o[1] = cy + x * s + y * c; };
    float arrow[8];
    turn(0, -19, arrow), turn(11, 13, arrow + 2), turn(0, 8, arrow + 4), turn(-11, 13, arrow + 6);
    g_api->draw_circle(g_c, cx, cy, 27, 2, kTrack);
    g_api->draw_poly(g_c, arrow, 4, std::fabs(v.bearing) > 90 ? kBad : kCyan);
    char t[48];
    snprintf(t, sizeof t, v.meters >= 1000 ? "%.1f km" : "%.0f m", v.meters >= 1000 ? v.meters / 1000 : v.meters);
    text(100, 46, "NEXT GATE", 14, kDim, kLabel, kMid);
    text(100, 70, t, 28, kWhite, kNum, kMid);
    timer(342, 80, v.race_time, 66, kWhite);
    // gates
    text(600, 46, "GATE", 14, kDim, kLabel, kRight);
    snprintf(t, sizeof t, "/%d", v.gates);
    text(600, 70, t, 22, kDim, kNum, kRight);
    snprintf(t, sizeof t, "%d", v.gate);
    text(570, 68, t, 34, kWhite, kNum, kRight);
    // the way: a bar with a notch for each gate, you, and the ghost
    const float x = 40, w = 560, y = 112;
    fade(x - 4, y - 2, w + 8, 12, kPanel, kPanel, 0, 6, 0);
    fade(x, y + 1, w, 6, kTrack, kTrack, 0, 3, 0);
    if (v.progress > 0.01f) fade(x, y + 1, w * clamp01(v.progress), 6, 0x1693A5FF, kCyan, 1, 3, 0);
    for (int i = 1; i < v.gates && v.gates <= 40; ++i) g_api->draw_rect(g_c, x + w * i / v.gates - 1, y + 1, 2, 6, 0x0A0E18B0);
    if (v.ghost >= 0) icon(icons::Ghost, x + w * clamp01(v.ghost) - 13, y - 9, 26, 0.75f);
    g_api->draw_circle(g_c, x + w * clamp01(v.progress), y + 4, 9, 0, kInk);
    g_api->draw_circle(g_c, x + w * clamp01(v.progress), y + 4, 7, 0, kCyan);
}

void drawDash(const View& v, const KeroHudFrameV1* f) {
    const float cx = 165, cy = 160, r = 132, from = -130, to = 130, span = to - from;
    char t[32];
    KeroBoxStyleV1 disc = {sizeof disc};  // a box as round as it's wide is a disc, and a box can have a shadow
    disc.radius = r + 10, disc.shadow = 0x00000060, disc.shadow_size = 16;
    g_api->draw_box(g_c, cx - r - 10, cy - r - 10, 2 * r + 20, 2 * r + 20, &disc);
    fade(cx - r - 10, cy - r - 10, 2 * r + 20, 2 * r + 20, 0x141A2AC0, 0x0A0E18E0, 0, r + 10, 0);
    // revs: 26 short pieces that light up. They look finer than one bar, and the colour can change along the way
    const bool revs = v.rpm >= 0;
    for (int i = 0; i < 26; ++i) {
        const float a = from + span * i / 26, x = (i + 0.5f) / 26;
        const uint32_t on = x > v.redline ? kBad : x > v.redline - 0.18f ? kPink : kCyan;
        g_api->draw_arc(g_c, cx, cy, r, 14, a + 1, a + span / 26 - 1, revs && x < v.rpm ? on : x > v.redline ? 0xFF547048 : kTrack);
    }
    if (v.rpm > v.redline && std::fmod(f->time, 0.12) < 0.06) g_api->draw_circle(g_c, cx, cy, r + 5, 3, kBad);  // shift!
    // nitro: a thin arc inside
    g_api->draw_arc(g_c, cx, cy, r - 21, 6, from, to, kTrack);
    const float pulse = v.boosting ? 0.75f + 0.25f * float(std::sin(f->time * 30)) : 1;
    if (v.nitro > 0.005f) g_api->draw_arc(g_c, cx, cy, r - 21, 6, from, from + span * clamp01(v.nitro), alpha(v.boosting ? kPink : kGold, pulse));
    icon(v.nitro_ready || v.boosting ? icons::Bolt : icons::Bolt + icons::kAccent, cx - 13, cy - 92, 26, v.nitro_ready ? 1 : 0.35f);
    snprintf(t, sizeof t, "%.0f", v.speed);
    text(cx, cy - 8, t, 92, kWhite, kNum, kCenter | KEROSENE_TEXT_SHADOW);
    text(cx, cy + 42, v.mph ? "MPH" : "KM/H", 17, kDim, kLabel, kCenter);
    if (v.gear) {
        if (v.gear < 0) snprintf(t, sizeof t, "R");
        else snprintf(t, sizeof t, "%d", v.gear);
        fade(cx - 24, cy + 66, 48, 48, v.rpm > v.redline ? kBad : alpha(kCyan, 0.19f), v.rpm > v.redline ? kBad : alpha(kCyan, 0.09f), 0, 12, 0);
        fade(cx - 24, cy + 66, 48, 48, kCyan, alpha(kCyan, 0.38f), 0, 12, 2);
        text(cx, cy + 90, t, 38, kWhite, kNum, kCenter);
    }
}

void drawCallouts(const View& v, const KeroHudFrameV1* f) {
    const float cx = f->width / 2;
    char t[48];
    // split against the ghost: drops in, stays 2.5 s, fades
    if (v.split_age >= 0 && v.split_age < 3) {
        const float in = easeBack(v.split_age / 0.25f), a = clamp01((3 - v.split_age) / 0.5f) * clamp01(v.split_age / 0.1f), y = 6 + 24 * in;
        const uint32_t col = v.split <= 0 ? kGood : kBad;
        fade(cx - 86, y, 172, 48, alpha(0x0A0E18E0, a), alpha(0x0A0E18E0, a), 0, 24, 0);
        fade(cx - 86, y, 172, 48, alpha(col, a), alpha(col, a * 0.4f), 0, 24, 2);
        icon(icons::Ghost, cx - 74, y + 8, 32, a * 0.8f);
        snprintf(t, sizeof t, "%+.2f", v.split);
        text(cx + 22, y + 24, t, 34, alpha(col, a), kNum, kCenter);
    }
    // 3, 2, 1: each number lands big and shrinks into place, while a ring runs out
    if (v.count > 0 && v.count <= 3) {
        const int n = int(std::ceil(v.count));
        const float age = n - v.count, size = 190 * (1 + 1.1f * (1 - easeOut(age / 0.22f))), a = clamp01(age / 0.08f) * clamp01((1 - age) / 0.25f);
        g_api->draw_circle(g_c, cx, 150, 128, 0, alpha(0x0A0E1890, clamp01((3 - v.count) / 0.2f)));
        g_api->draw_circle(g_c, cx, 150, 128, 5, kTrack);
        g_api->draw_arc(g_c, cx, 150, 128, 5, 0, 360 * (1 - age), n == 1 ? kPink : kCyan);
        snprintf(t, sizeof t, "%d", n);
        text(cx, 150, t, size, alpha(kWhite, a), kNum, kCenter | KEROSENE_TEXT_SHADOW);
    } else if (v.count <= 0 && v.count > -0.9f) {
        const float age = -v.count, a = clamp01((0.9f - age) / 0.45f);
        g_api->draw_circle(g_c, cx, 150, 128 + 170 * easeOut(age / 0.7f), 6 * a + 1, alpha(kCyan, a * 0.8f));
        text(cx, 150, "GO!", 200 + 60 * easeOut(age / 0.6f), alpha(kCyan, a), kNum, kCenter | KEROSENE_TEXT_SHADOW);
    }
    if (v.wrong_way > 0.8f) {  // not at once: a slide in a bend isn't the wrong way
        const float a = clamp01((v.wrong_way - 0.8f) / 0.2f) * (0.75f + 0.25f * float(std::sin(f->time * 9)));
        fade(cx - 170, 116, 340, 78, alpha(0x3A0A16E8, a), alpha(0x7A1030E8, a), 0, 16, 0);
        fade(cx - 170, 116, 340, 78, alpha(kBad, a), alpha(kBad, a), 0, 16, 3);
        icon(icons::UTurn, cx - 154, 127, 56, a);
        text(cx + 34, 155, "WRONG WAY", 46, alpha(kWhite, a), kNum, kCenter);
    }
    if (v.pop_age >= 0 && v.pop_age < 1.4f && v.pop[0]) {  // rises and fades, beside the road and not on it
        const float px = cx + 290;
        const float a = clamp01((1.4f - v.pop_age) / 0.5f), y = 330 - 46 * easeOut(v.pop_age / 1.2f), s = 0.6f + 0.4f * easeBack(v.pop_age / 0.22f);
        text(px, y - 24 * s, v.pop, 26 * s, alpha(kWhite, a), kLabel, kCenter | KEROSENE_TEXT_SHADOW);
        snprintf(t, sizeof t, v.streak > 1 ? "+%d  x%d" : "+%d", v.pop_points, v.streak);
        text(px, y + 10 * s, t, 44 * s, alpha(kGold, a), kNum, kCenter | KEROSENE_TEXT_SHADOW);
    }
}

namespace {
// A gate: an arch of 24 points in the world. A point off the screen can't be placed (world_to_screen says no), so only the
// stretches you can see are drawn. grow: for the burst when you go through.
void arch(const GateView& g, uint32_t color, float a, float grow, bool curtain) {
    constexpr int N = 24;
    const float rx = std::cos(g.heading), ry = std::sin(g.heading), w = g.half_width * grow, h = 5.5f * grow;
    float xy[N][2];
    bool seen[N];
    int all = 0;
    for (int i = 0; i < N; ++i) {
        const float t = 3.14159265f * i / (N - 1), cx = -std::cos(t), cy = std::sin(t);
        // a circle to the power 0.45 is a rounded doorway: straight posts, soft corners
        const float px = std::copysign(std::pow(std::fabs(cx), 0.45f), cx) * w, pz = std::pow(std::max(cy, 0.f), 0.45f) * h;
        const float at[3] = {g.x + rx * px, g.y + ry * px, g.z + pz};
        seen[i] = g_api->world_to_screen(g_c, at, xy[i]) == KEROSENE_OK;
        all += seen[i];
    }
    if (all < 2) return;
    const float thick = std::clamp(0.35f * 1000 / std::max(g.meters, 4.f), 2.5f, 26.f);  // 35 cm wide, but never too thin to see
    if (curtain && all == N) g_api->draw_poly(g_c, xy[0], N, alpha(color, a * 0.10f));
    // Each layer is a ribbon: down one side of the line and back up the other, as one shape. Separate lines would overlap at the joints,
    // and see-through colours show that. 24 points make 48 corners, and draw_poly takes 64.
    for (int from = 0; from < N;) {
        if (!seen[from]) { ++from; continue; }
        int to = from;
        while (to + 1 < N && seen[to + 1]) ++to;
        const int n = to - from + 1;
        for (int layer = 0; layer < 3 && n > 1; ++layer) {  // wide and faint, then narrow and bright: that reads as light
            static const float wide[3] = {3.2f, 1.8f, 0.8f}, strong[3] = {0.13f, 0.30f, 1.f};
            float ribbon[2 * N][2];
            for (int i = 0; i < n; ++i) {
                const float *p = xy[from + std::max(i - 1, 0)], *q = xy[from + std::min(i + 1, n - 1)], *o = xy[from + i];
                const float dx = q[0] - p[0], dy = q[1] - p[1], k = thick * wide[layer] * 0.5f / std::max(std::sqrt(dx * dx + dy * dy), 0.01f);
                ribbon[i][0] = o[0] - dy * k, ribbon[i][1] = o[1] + dx * k;
                ribbon[2 * n - 1 - i][0] = o[0] + dy * k, ribbon[2 * n - 1 - i][1] = o[1] - dx * k;
            }
            g_api->draw_poly(g_c, ribbon[0], uint32_t(2 * n), alpha(layer == 2 ? 0xE6FCFFFF : color, a * strong[layer]));
        }
        from = to + 1;
    }
}
float gateAlpha(float m) {  // all there from 12 to 150 m, down to a third at 400 m, and gone as you reach it, so it never blocks the view
    return clamp01((m - 3) / 9) * (1 - 0.67f * clamp01((m - 150) / 250));
}
}  // namespace

void drawWorld(const View& v, const KeroHudFrameV1*) {
    for (int i = v.next_count - 1; i >= 0; --i) arch(v.next[i], i ? kGhost : kCyan, gateAlpha(v.next[i].meters) * (i ? 0.45f : 1), 1, i == 0);
    if (v.rival_shown) {  // the ghost: its icon, over the road where it drives
        const float at[3] = {v.rival.x, v.rival.y, v.rival.z + 1.5f};
        float s[2];
        if (g_api->world_to_screen(g_c, at, s) == KEROSENE_OK) icon(icons::Ghost, s[0] - 28, s[1] - 28, 56, 0.8f);
    }
    if (v.passed_age >= 0 && v.passed_age < 0.4f) arch(v.passed, kGood, 1 - v.passed_age / 0.4f, 1 + 0.35f * easeOut(v.passed_age / 0.4f), false);
    if (v.next_count && v.next[0].meters > 40) {  // far away, a sign over the gate
        const GateView& g = v.next[0];
        const float top[3] = {g.x, g.y, g.z + 8.5f};
        float s[2];
        if (g_api->world_to_screen(g_c, top, s) != KEROSENE_OK) return;
        const float a = clamp01((g.meters - 40) / 30);
        char t[24];
        snprintf(t, sizeof t, "%.0f m", g.meters);
        fade(s[0] - 54, s[1] - 38, 108, 32, alpha(0x0A0E18C8, a), alpha(0x0A0E18C8, a), 0, 16, 0);
        icon(icons::Gate + icons::kAccent, s[0] - 48, s[1] - 34, 24, a);
        text(s[0] + 14, s[1] - 22, t, 22, alpha(kWhite, a), kNum, kCenter);
    }
}

void drawResults(const View& v, const KeroHudFrameV1* f) {
    if (v.result_age < 0) return;
    const float in = easeOut(v.result_age / 0.45f), oy = 40 * (1 - in), w = f->width - 40, h = f->height - 60;
    const uint32_t medalColor = v.medal == 0 ? kGold : v.medal == 1 ? 0xB4C0CCFF : v.medal == 2 ? 0xD0814AFF : kDim;
    char t[48];
    panel(20, 20 + oy, w, h, 26, in);
    fade(46, 20 + oy, w - 52, 4, alpha(kCyan, in), alpha(kPink, in), 1, 2, 0);
    text(52, 66 + oy, v.track, 34, alpha(kWhite, in), kLabel, kMid);
    text(52, 98 + oy, v.medal == 3 ? "FINISHED" : v.medal == 0 ? "GOLD MEDAL" : v.medal == 1 ? "SILVER MEDAL" : "BRONZE MEDAL", 18, alpha(medalColor, in), kLabel, kMid);
    // the photo finish, or its place while it's being saved
    const float px = 52, py = 124 + oy, pw = 420, ph = 236;
    fade(px, py, pw, ph, alpha(0xFFFFFF10, in), alpha(0xFFFFFF08, in), 0, 8, 0);
    const float flash = clamp01(1 - (v.result_age - 0.5f) / 0.35f);
    if (v.photo && v.photo_w > 0 && KEROSENE_API_HAS(g_api, draw_image_part)) {  // the middle of it, in the frame's shape: a wide screen isn't squeezed
        const float shape = pw / ph, cw = std::min(v.photo_w, v.photo_h * shape), ch = cw / shape;
        g_api->draw_image_part(g_c, v.photo, (v.photo_w - cw) / 2, (v.photo_h - ch) / 2, cw, ch, px, py, pw, ph, in);
    } else if (v.photo) g_api->draw_image(g_c, v.photo, px, py, pw, ph, in);
    else icon(icons::Camera, px + pw / 2 - 32, py + ph / 2 - 32, 64, 0.35f * in);
    if (v.photo && flash < 1 && flash > 0) g_api->draw_rect(g_c, px, py, pw, ph, alpha(kWhite, flash));
    fade(px, py, pw, ph, alpha(0xFFFFFF50, in), alpha(0xFFFFFF20, in), 0, 4, 2);
    text(px, py + ph + 24, "PHOTO FINISH", 14, alpha(kDim, in), kLabel, kMid);
    // the time counts up in 0.8 s
    const float c = easeOut((v.result_age - 0.3f) / 0.8f);
    timer(690, 178 + oy, v.time * c, 84, alpha(kWhite, in));
    if (v.record && c >= 1) {
        const float s = easeBack((v.result_age - 1.1f) / 0.3f);
        fade(640 - 88 * s, 196 + oy, 176 * s, 32, kPink, 0xFF7A3DFF, 1, 16, 0);
        if (s > 0.8f) text(640, 212 + oy, "NEW RECORD", 19, kWhite, kLabel, kCenter);
    } else if (v.best > 0) {
        char best[16];
        timeText(v.best, best, sizeof best), snprintf(t, sizeof t, "Best  %s", best);
        text(640, 212 + oy, t, 22, alpha(kDim, in), kNum, kCenter);
    }
    for (int i = 0; i < 4; ++i) {  // one row after the other
        const float a = easeOut((v.result_age - 0.5f - 0.12f * i) / 0.3f), y = 262 + 38.f * i + oy;
        text(500 + 20 * (1 - a), y, v.rows[i].label, 21, alpha(kDim, a), kLabel, kMid);
        text(808, y, v.rows[i].value, 26, alpha(v.rows[i].color ? v.rows[i].color : kWhite, a), kNum, kRight);
        if (i < 3) g_api->draw_rect(g_c, 500, y + 18, 308, 1, alpha(kEdge, a));
    }
    // the medal drops in last
    const float m = (v.result_age - 1.0f) / 0.35f;
    if (m > 0) {
        const float s = 112 * (2 - easeOut(m)), mx = px + pw - 40, my = py + ph - 24;
        if (v.medal < 3) icon(icons::Glow, mx - s, my - s, s * 2, 0.35f * clamp01(m));
        icon(icons::Gold + v.medal, mx - s / 2, my - s / 2, s, clamp01(m * 2));
    }
}

// ---- the phone: 512 x 1024. Left and right: the tabs. Up and down: the row. Select: do it ------------------------------------
void drawPhone(const PhoneView& p, const View& v, const KeroHudFrameV1* f) {
    static const char* const kTabs[3] = {"RACE", "RECORDS", "LIVE"};
    char t[48];
    fade(0, 0, f->width, f->height, 0x1B1440FF, 0x0A0E18FF, 0, 0, 0);
    fade(0, 0, f->width, 300, 0xFF3D9A50, 0xFF3D9A00, 0, 0, 0);
    icon(icons::Flag, 32, 66, 56);
    text(100, 94, "Street Race", 44, kWhite, KEROSENE_FONT_DEFAULT, kMid);
    for (int i = 0; i < 3; ++i) {
        const float x = 32 + 152.f * i;
        if (i == p.tab) fade(x, 150, 144, 52, kCyan, 0x1AA7C4FF, 0, 26, 0);
        text(x + 72, 176, kTabs[i], 24, i == p.tab ? kInk : kDim, kLabel, kCenter);
    }
    if (p.tab == 2) {  // while you race
        timer(305, 380, v.race_time, 120, kWhite);
        snprintf(t, sizeof t, "Gate %d of %d", v.gate, v.gates);
        text(256, 440, p.racing ? t : "No race now", 34, kDim, kLabel, kCenter);
        fade(40, 500, 432, 14, kTrack, kTrack, 0, 7, 0);
        if (v.progress > 0.03f) fade(40, 500, 432 * clamp01(v.progress), 14, kCyan, kPink, 1, 7, 0);
        if (v.ghost >= 0) icon(icons::Ghost, 40 + 432 * clamp01(v.ghost) - 20, 520, 40, 0.8f);
        text(256, 940, p.racing ? "Select: stop the race" : "Pick a track under RACE", 26, kDim, kLabel, kCenter);
        return;
    }
    const int top = std::clamp(p.row - 2, 0, std::max(0, p.count - 5));  // five cards fit; the picked one stays in view
    for (int i = 0; i < 5 && top + i < p.count; ++i) {
        const int n = top + i;
        const float y = 230 + 132.f * i;
        const bool on = n == p.row;
        fade(24, y, 464, 120, on ? alpha(kCyan, 0.25f) : 0xFFFFFF14, on ? alpha(kCyan, 0.09f) : 0xFFFFFF0A, 0, 20, 0);
        if (on) fade(24, y, 464, 120, kCyan, alpha(kCyan, 0.44f), 0, 20, 3);
        KeroTextStyleV1 name = KEROSENE_TEXT_STYLE(34, kWhite);
        name.flags = kMid | KEROSENE_TEXT_ELLIPSIS, name.max_width = 330;
        g_api->draw_text_ex(g_c, 48, y + 42, p.tracks[n], &name);
        text(48, y + 84, p.tab == 0 ? p.lengths[n] : p.bests[n], 26, kDim, kNum, kMid);
        icon(icons::Gold + p.medals[n], 392, y + 16, 84);
    }
    text(256, 940, p.tab == 0 ? "Select: set the route and go" : "Select: race your ghost", 26, kDim, kLabel, kCenter);
    if (p.count > 5) for (int i = 0; i < p.count; ++i) g_api->draw_circle(g_c, 256 + 18 * (i - (p.count - 1) / 2.f), 900, i == p.row ? 6.f : 4.f, 0, i == p.row ? kCyan : kTrack);
}
