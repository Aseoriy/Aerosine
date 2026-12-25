// Teaches: pictures made by code.
// What each function is for is in the .h file of the same name.
#include "icons.h"

#include <algorithm>
#include <cmath>

// Each shape is a DISTANCE: how far a point is from its edge, below 0 inside. From that, a soft edge is one line of code (cover), and
// shapes combine: min is "both together", max(a, -b) is "a with b cut out". Coordinates: -1..1 in the cell, y down.
namespace icons {
namespace {
struct P { float x, y; };
float len(P p) { return std::sqrt(p.x * p.x + p.y * p.y); }
float disc(P p, P c, float r) { return len({p.x - c.x, p.y - c.y}) - r; }
float ring(P p, P c, float r, float w) { return std::fabs(disc(p, c, r)) - w * 0.5f; }
float box(P p, P c, P half, float round = 0) {
    const float dx = std::fabs(p.x - c.x) - half.x + round, dy = std::fabs(p.y - c.y) - half.y + round;
    return len({std::max(dx, 0.f), std::max(dy, 0.f)}) + std::min(std::max(dx, dy), 0.f) - round;
}
float line(P p, P a, P b, float w) {
    const float vx = b.x - a.x, vy = b.y - a.y, t = std::clamp(((p.x - a.x) * vx + (p.y - a.y) * vy) / (vx * vx + vy * vy), 0.f, 1.f);
    return len({p.x - a.x - vx * t, p.y - a.y - vy * t}) - w * 0.5f;
}
template <int N> float poly(P p, const P (&v)[N]) {  // any outline
    float d = 1e9f;
    bool in = false;
    for (int i = 0, j = N - 1; i < N; j = i++) {
        d = std::min(d, line(p, v[j], v[i], 0));
        if ((v[i].y > p.y) != (v[j].y > p.y) && p.x < (v[j].x - v[i].x) * (p.y - v[i].y) / (v[j].y - v[i].y) + v[i].x) in = !in;
    }
    return in ? -d : d;
}
float star(P p, P c, float r) {
    static const auto pts = [] { struct A { P v[10]; } a; for (int i = 0; i < 10; ++i) { const float t = i * 0.6283185f, k = i % 2 ? 0.45f : 1.f; a.v[i] = {std::sin(t) * k, -std::cos(t) * k}; } return a; }();
    return poly<10>({(p.x - c.x) / r, (p.y - c.y) / r}, pts.v) * r;
}
float cover(float d) { return std::clamp(0.5f - d * (kCell / 2), 0.f, 1.f); }  // the edge fades over one pixel

struct Color { float r, g, b, a; };
Color rgb(uint32_t c, float a = 1) { return {float(c >> 16 & 255), float(c >> 8 & 255), float(c & 255), a}; }
Color mix(Color a, Color b, float t) { return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }
void over(Color& to, Color c, float cov) {  // paint c on top of what's there
    const float a = c.a * cov, out = a + to.a * (1 - a);
    if (out <= 0) return;
    to = {(c.r * a + to.r * to.a * (1 - a)) / out, (c.g * a + to.g * to.a * (1 - a)) / out, (c.b * a + to.b * to.a * (1 - a)) / out, out};
}

float shape(int icon, P p) {
    switch (icon) {
    case Flag: {
        const float wave = 0.07f * std::sin(p.x * 5), y = p.y + wave;
        const float cloth = box({p.x, y}, {0.1f, -0.28f}, {0.58f, 0.40f}, 0.04f);
        const int cx = int(std::floor((p.x + 0.48f) / 0.29f)), cy = int(std::floor((y + 0.68f) / 0.267f));
        const float gx = std::fabs(std::fmod(p.x + 0.48f + 2.9f, 0.29f) - 0.145f) - 0.145f, gy = std::fabs(std::fmod(y + 0.68f + 2.67f, 0.267f) - 0.1335f) - 0.1335f;
        const float square = std::max(gx, gy);
        const float dark = (cx + cy) & 1 ? square : -square;  // every second square is a hole
        const float frame = std::fabs(cloth) - 0.03f;
        return std::min({std::max(cloth, dark), frame, line(p, {-0.56f, -0.72f}, {-0.56f, 0.80f}, 0.12f)});
    }
    case Watch:
        return std::min({ring(p, {0, 0.12f}, 0.58f, 0.14f), line(p, {0, 0.12f}, {0.22f, -0.14f}, 0.12f), box(p, {0, -0.70f}, {0.20f, 0.07f}, 0.04f), box(p, {0, -0.56f}, {0.07f, 0.12f}),
                         line(p, {0.48f, -0.46f}, {0.58f, -0.36f}, 0.14f)});
    case Ghost: {
        float d = std::min(disc(p, {0, -0.16f}, 0.54f), box(p, {0, 0.22f}, {0.54f, 0.38f}));
        d = std::max(d, p.y - 0.52f - 0.10f * std::cos(p.x * 17.4f));
        return std::max({d, -disc(p, {-0.20f, -0.16f}, 0.11f), -disc(p, {0.20f, -0.16f}, 0.11f)});
    }
    case Bolt: { static const P v[6] = {{0.18f, -0.82f}, {-0.46f, 0.12f}, {-0.06f, 0.12f}, {-0.18f, 0.82f}, {0.46f, -0.16f}, {0.06f, -0.16f}}; return poly(p, v) - 0.03f; }
    case Star: return star(p, {0, 0.05f}, 0.78f) - 0.03f;
    case Camera: {
        const float body = std::min(box(p, {0, 0.10f}, {0.74f, 0.48f}, 0.12f), box(p, {0, -0.40f}, {0.26f, 0.14f}, 0.06f));
        return std::max(body, -(std::fabs(disc(p, {0, 0.12f}, 0.28f)) - 0.055f));
    }
    case Gate: return std::min({std::max(ring(p, {0, -0.04f}, 0.62f, 0.15f), p.y + 0.04f), box(p, {-0.62f, 0.36f}, {0.075f, 0.42f}), box(p, {0.62f, 0.36f}, {0.075f, 0.42f}), line(p, {-0.2f, 0.42f}, {0, 0.18f}, 0.14f), line(p, {0, 0.18f}, {0.2f, 0.42f}, 0.14f)});
    case UTurn: {
        static const P head[3] = {{-0.80f, 0.12f}, {-0.08f, 0.12f}, {-0.44f, 0.60f}};
        return std::min({std::max(ring(p, {0, -0.2f}, 0.44f, 0.2f), p.y + 0.2f), box(p, {0.44f, 0.22f}, {0.10f, 0.44f}), box(p, {-0.44f, 0.0f}, {0.10f, 0.22f}), poly(p, head)});
    }
    }
    return 1;
}
Color medal(P p, uint32_t light, uint32_t mid, uint32_t dark) {
    Color c{0, 0, 0, 0};
    static const P left[4] = {{-0.52f, -0.95f}, {-0.16f, -0.95f}, {0.14f, -0.20f}, {-0.16f, -0.10f}}, right[4] = {{0.52f, -0.95f}, {0.16f, -0.95f}, {-0.14f, -0.20f}, {0.16f, -0.10f}};
    over(c, rgb(0x1693A5), cover(poly(p, left)));
    over(c, rgb(0x22D3EE), cover(poly(p, right)));
    const P m{0, 0.28f};
    over(c, rgb(0x000000, 0.35f), std::clamp(0.5f - disc(p, {0, 0.33f}, 0.62f) * 8, 0.f, 1.f));  // a soft shadow on the ribbon
    const float turn = std::fabs(std::sin(std::atan2(p.y - m.y, p.x - m.x) * 1.f + 0.8f));  // light that sweeps round, like brushed metal
    over(c, mix(rgb(dark), rgb(light), turn), cover(disc(p, m, 0.60f)));
    over(c, mix(rgb(light), rgb(mid), std::clamp((p.y + 0.2f) / 0.9f, 0.f, 1.f)), cover(disc(p, m, 0.48f)));
    over(c, rgb(dark, 0.55f), cover(ring(p, m, 0.48f, 0.03f)));
    over(c, rgb(dark), cover(star(p, {0, 0.30f}, 0.31f)));
    over(c, rgb(0xFFFFFF, 0.85f), cover(star(p, {0, 0.275f}, 0.30f)));
    return c;
}
Color cellColor(int cell, P p) {
    switch (cell) {
    case Gold: return medal(p, 0xFFF1B0, 0xF5B921, 0xA86A08);
    case Silver: return medal(p, 0xFFFFFF, 0xB4C0CC, 0x66727F);
    case Bronze: return medal(p, 0xFFD9B8, 0xD0814A, 0x7A4220);
    case NoMedal: { Color c{0, 0, 0, 0}; over(c, rgb(0xFFFFFF, 0.10f), cover(disc(p, {0, 0.28f}, 0.58f))); over(c, rgb(0xFFFFFF, 0.35f), cover(ring(p, {0, 0.28f}, 0.56f, 0.05f))); return c; }
    case Trophy: {
        Color c{0, 0, 0, 0};
        const float cup = std::max(std::min(box(p, {0, -0.42f}, {0.44f, 0.34f}), disc(p, {0, -0.10f}, 0.44f)), -(p.y + 0.76f));
        const float d = std::min({cup, ring(p, {-0.46f, -0.40f}, 0.22f, 0.10f), ring(p, {0.46f, -0.40f}, 0.22f, 0.10f), box(p, {0, 0.46f}, {0.08f, 0.2f}), box(p, {0, 0.72f}, {0.36f, 0.10f}, 0.04f)});
        over(c, mix(rgb(0xFFF1B0), rgb(0xE09A12), std::clamp((p.x + 0.5f) * 0.9f, 0.f, 1.f)), cover(d));
        over(c, rgb(0xFFFFFF, 0.9f), cover(star(p, {0, -0.30f}, 0.22f)));
        return c;
    }
    case Glow: { const float d = std::max(0.f, 1 - len(p)); return rgb(0xFFFFFF, d * d); }  // a soft ball of light: draw_image_part it under things
    default: break;
    }
    if (cell >= Flag && cell < Flag + 16) {
        const bool accent = cell >= Flag + kAccent;
        Color c{0, 0, 0, 0};
        over(c, rgb(accent ? 0x22D3EE : 0xFFFFFF), cover(shape(accent ? cell - kAccent : cell, p)));
        return c;
    }
    return {0, 0, 0, 0};
}
}  // namespace

void drawCell(std::vector<uint32_t>& sheet, int cell) {
    if (sheet.size() != size_t(kWidth) * kHeight) sheet.assign(size_t(kWidth) * kHeight, 0);
    for (int y = 0; y < kCell; ++y)
        for (int x = 0; x < kCell; ++x) {
            const Color c = cellColor(cell, {(x + 0.5f) / (kCell / 2) - 1, (y + 0.5f) / (kCell / 2) - 1});
            const auto b = [](float v) { return uint32_t(std::clamp(v + 0.5f, 0.f, 255.f)); };
            sheet[size_t(cell / kCols * kCell + y) * kWidth + size_t(cell % kCols * kCell + x)] = b(c.r) << 24 | b(c.g) << 16 | b(c.b) << 8 | b(c.a * 255);
        }
}
}  // namespace icons
