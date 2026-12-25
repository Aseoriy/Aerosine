// Kerosene - how its own cameras feel (0.15.0): Mouse Speed, Stick Speed and Camera Smoothing, one set for Spooner Mode, the
// Detached Freecam and Noclip. The movement itself is camera_motion.h.
#include "camera_motion.h"
#include "kerosene.h"

namespace camfeel {
namespace {
float g_mouse = 1.f, g_stick = 1.f;
int g_smooth = 30;  // percent
bool g_loaded = false;
void load() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    g_mouse = std::clamp(ini.getf("camera_mouse_speed", g_mouse), 0.f, 5.f);
    g_stick = std::clamp(ini.getf("camera_stick_speed", g_stick), 0.1f, 5.f);
    g_smooth = std::clamp(ini.geti("camera_smoothing", g_smooth), 0, 100);
}
void save() {
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    ini.setf("camera_mouse_speed", g_mouse);
    ini.setf("camera_stick_speed", g_stick);
    ini.seti("camera_smoothing", g_smooth);
    ini.saveSoon(util::dataDir() + L"settings.ini", nullptr);
}
}  // namespace

float mouse() { load(); return g_mouse; }
float stick() { load(); return g_stick; }
float smoothing() { load(); return float(g_smooth) / 100.f; }
void rows(ui::Menu& m) {
    load();
    m.real("Mouse Speed", &g_mouse, 0.f, 5.f, 0.05f, "%.2fx",
           "How fast the mouse turns Spooner Mode's camera and the Detached Freecam. 0: only the game's own camera turns them.", save).noSave();  // settings.ini has them, not Remember Options
    m.markNew("0.15.0");
    m.real("Stick Speed", &g_stick, 0.1f, 5.f, 0.05f, "%.2fx",
           "How fast the pad's right stick turns Spooner Mode's camera and the Detached Freecam.", save).noSave();
    m.markNew("0.15.0");
    m.integer("Camera Smoothing", &g_smooth, 0, 100, 5, "%d%%",
              "Spooner Mode, the Detached Freecam and Noclip. 0: the camera stops with your hand. Higher: softer turns, starts and stops, as filmed.", save).noSave();
    m.markNew("0.15.0");
}
void report(const char* who, const cammotion::Rig& r, const char* mouse) {
    if (r.stats.frames() < 60) return;
    char shown[64] = "not measured";
    if (r.shown.count() >= 10) snprintf(shown, sizeof shown, "%.1f frames after it's set", r.shown.frames());
    util::log("%s: camera: %d frames at %.1f fps, the longest %.0f ms; uneven by %.2f ms a frame, the camera's steps by %.2f ms; "
              "on screen %s; mouse: %s; smoothing %d%%", who, r.stats.frames(), r.stats.fps(), r.stats.worstMs(), r.stats.wobbleMs(),
              r.stats.usedMs(), shown, mouse, g_smooth);
}
}  // namespace camfeel
