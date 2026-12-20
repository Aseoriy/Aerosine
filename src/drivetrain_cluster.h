// Drawing helpers for the vehicle panel. All horizontal dimensions scale with its width.
#pragma once
#include "drivetrain_probe.h"

namespace drive::cluster {
constexpr uint32_t white = 0xf5f8ffff, muted = 0xb9c7d9ff, line = 0xc3d0ea36;
constexpr float height(int style) { return style == 1 ? .102f : style == 2 ? .064f : .095f; }
inline void fit(const std::string& str, float x, float y, float size, uint32_t color, int anchor, float room) {
    const float width = ui::textWidth(str, size);
    ui::text(str, x, y, width > room ? size * room / width : size, color, anchor);
}
inline void header(float x, float y, float w, int style, const std::string& gear, const char* mode, int speed,
                   const char* units, float rpm, float f, uint32_t accent, uint32_t flash) {
    const auto velocity = util::fmt("%d", speed);
    const auto revs = util::fmt("%d RPM", int(rpm + .5f));
    auto led = [&](float t) -> uint32_t {
        return flash ? flash : t < .75f ? accent : t < .875f ? 0xffba39ff : 0xf44740ff;
    };
    if (style == 2) {
        fit(gear, x + .135f*w, y + .029f, .033f, accent, 1, .185f*w);
        ui::rect(x + .25f*w, y + .012f, .004f*w, .032f, line);
        fit(velocity, x + .57f*w, y + .029f, .033f, white, 2, .29f*w);
        ui::text(units, x + .59f*w, y + .034f, .012f, muted, 0);
        fit(mode, x + .95f*w, y + .019f, .012f, accent, 2, .215f*w);
        fit(revs, x + .95f*w, y + .037f, .013f, white, 2, .215f*w);
        ui::rect(x + .05f*w, y + .052f, .90f*w, .004f, 0x45516aff);
        if (f > 0) ui::rect(x + .05f*w, y + .052f, .90f*w*f, .004f, led(f));
        return;
    }
    const bool sport = style == 1;
    if (sport) {
        ui::rect(x + .05f*w, y + .033f, .242f*w, .058f, 0xccddff1c);
        ui::rect(x + .05f*w, y + .033f, .009f*w, .058f, accent);
        fit(gear, x + .176f*w, y + .062f, .048f, accent, 1, .205f*w);
        fit(velocity, x + .736f*w, y + .054f, .052f, white, 2, .409f*w);
        ui::text(units, x + .78f*w, y + .063f, .015f, muted, 0);
        fit(mode, x + .34f*w, y + .085f, .014f, accent, 0, .26f*w);
        fit(revs, x + .95f*w, y + .085f, .015f, white, 2, .33f*w);
    } else {
        fit(gear, x + .16f*w, y + .043f, gear.size() > 1 ? .033f : .049f, accent, 1, .26f*w);
        fit(velocity, x + .68f*w, y + .035f, .043f, 0xffffffff, 2, .37f*w);
        ui::text(units, x + .73f*w, y + .043f, .015f, 0xccd0dbff, 0);
        fit(revs, x + .94f*w, y + .064f, .015f, 0xe6e9f1ff, 2, .33f*w);
        fit(mode, x + .32f*w, y + .064f, .014f, accent, 0, .27f*w);
    }
    constexpr int count = 24;
    const float step = w * .90f / count;
    for (int i = 0; i < count; ++i) {
        const float t = (i + .5f) / count;
        const float tall = sport ? .0055f + t * .011f : .007f;
        const auto color = t <= f ? led(t) : sport ? (led(t) & 0xffffff00u) | 0x43u : 0x555861afu;
        ui::rect(x + w * .05f + i * step, y + (sport ? .025f : .086f) - tall, step * .88f, tall, color);
    }
}

// Repack only available channels. There are no empty cells for a missing sensor.
struct Grid {
    enum Type { Engine, Oil, Air, Load, Voltage, Relative };
    struct Cell { Type type; float value; };
    Cell cells[6]{};
    int used = 0, style;
    Grid(int design, const probe::Instruments& cfg, const probe::Readings& data, float rpm) : style(design) {
        auto add = [&](bool show, Type type, float v) {
            if (show && std::isfinite(v)) cells[used++] = {type, v};
        };
        add(cfg.motor, Engine, data.direct.motor);
        add(cfg.oil, Oil, data.oil);
        add(cfg.outside, Air, data.direct.outside);
        add(cfg.load, Load, data.direct.load);
        add(cfg.voltage, Voltage, data.voltage);
        add(cfg.relative, Relative, rpm);
    }
    int rows() const { return (used + 2) / 3; }
    float stride() const { return style == 1 ? .044f : style == 2 ? .031f : .038f; }
    float height() const { return rows() * stride(); }
    void draw(float x, float y, float w, const probe::Instruments& cfg) const {
        constexpr const char* names[] = {"ENGINE", "OIL", "OUTSIDE", "LOAD", "VOLTS", "RPM"};
        int index = 0;
        for (int row = 0; row < rows(); ++row) {
            const int columns = std::min(used - index, used == 4 ? 2 : 3);
            const float dx = .94f*w / columns, top = y + stride()*row;
            ui::rect(x + .05f*w, top, .90f*w, .0008f, line);
            for (int col = 0; col < columns; ++col) {
                const auto [type, v] = cells[index++];
                const float cx = x + w*.03f + dx*(col + .5f);
                const bool hot = cfg.warnings && ((type == Engine && v >= cfg.motorLimit) || (type == Oil && v >= cfg.oilLimit));
                const uint32_t ink = hot ? 0xff695bff : type == Air ? 0xa2deffff : white;
                std::string value;
                if (type <= Air) {
                    const char* unit = cfg.scale ? "\xC2\xB0""F" : "\xC2\xB0""C";
                    value = util::fmt(cfg.decimal ? "%.1f%s" : "%.0f%s", cfg.degrees(v), unit);
                } else if (type == Voltage) value = util::fmt("%.1f V", v);
                else value = util::fmt("%d%%", int(std::round(v * 100.f)));
                if (col) ui::rect(cx - .5f*dx, top + .005f, .003f*w, stride() - .010f, line);
                const bool slim = style == 2;
                ui::text(names[type], cx, top + (slim ? .008f : .010f), slim ? .0103f : .0115f,
                         hot ? ink : muted, 1);
                fit(value, cx, top + (slim ? .021f : .026f), slim ? .0138f : .0165f, ink, 1, .90f*dx);
                if (style == 1) {
                    const float max[] = {float(cfg.motorLimit), float(cfg.oilLimit), 50.f, 1.f, 16.f, 1.f};
                    const float amount = std::clamp(std::abs(v) / max[type], 0.f, 1.f);
                    const bool signedBar = type == Load;
                    const float start = cx - .39f*dx, span = .78f*dx;
                    ui::rect(start, top + .037f, span, .002f, 0x44526bff);
                    if (amount > 0) {
                        const float fill = amount * span * (signedBar ? .5f : 1.f);
                        const auto color = hot ? ink : type == Air || v < 0.f ? 0x79cfffFFu : ui::accent();
                        ui::rect(signedBar ? cx - (v < 0 ? fill : 0) : start, top + .037f, fill, .002f, color);
                    }
                }
            }
        }
    }
};
} // namespace drive::cluster
