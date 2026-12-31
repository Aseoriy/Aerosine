// Kerosene - Clothes Anywhere: what the game's wardrobe (native_wardrobe.cpp opens it) gets while it is open: its lists load in one go, the
// shop's pieces are among yours, and it has room for its camera.
#include "here.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <cmath>

namespace wardrobe { void shopWardrobe(bool open); void wardrobeFilling(bool filling); void wardrobeOpen(); }
namespace nativeWardrobe {
namespace {
// The wardrobe. The game gives an interaction 7 s to load (5A872 returns 7000), then drops the session. The loop that makes the list (6B1B9B,
// and its sister 5E9D90) hands over to the next frame once it has 400 points of work (5 and more a piece), 1 to 2 ms of a 32 ms frame: a full
// wardrobe took about 7 s, one with every piece 18 s. Ours follow the frames (here_loading.cpp).
CodeSet g_wardrobeLoad{"the lists' load limits", {{0x5A877, 7000, uint32_t(kWardrobeLoad * 1000), false}, {0x6B1BE9, 400, 4000, false}, {0x5E9E75, 400, 4000, false}}};
constexpr loadPace::Limits kListPace{400, 4000, 100.0, 60.0};  // (a point here is far less work than one of the mod shop's)
double g_limitUntil = 0;
}  // namespace
void wardrobeLoadOff() { g_wardrobeLoad.off(); }
void wardrobeLoadOn(uintptr_t shared, double more, const char* what) {  // shared 0: only longer
    if (shared) {
        paceStart(g_wardrobeLoad, what, kListPace, false);
        g_wardrobeLoad.on(shared);
    }
    if (g_wardrobeLoad.code) g_limitUntil = util::now() + more;
}
bool wardrobeOn(uintptr_t ctl) {
    const auto shared = currentStoryScript().shared;
    if (shared && !isOfType(ctl, typeRecord(shared, 0x1BFF, 0x3EDA3A7ABD0045D0ull))) return false;  // gone with its story
    return read<uintptr_t>(ctl + 0x68) || read<uintptr_t>(ctl + 0x130);
}
namespace {
uintptr_t g_openCtl = 0;  // the wardrobe being opened, and since when
double g_openAt = 0;
uintptr_t g_shopCtl = 0;  // the wardrobe that lists the shop's pieces, until it's closed
bool g_shopSeen = false;
double g_shopSince = 0;
void shopTick(double now) {
    if (!g_shopCtl) return wardrobe::shopWardrobe(false);  // it didn't open
    const bool on = wardrobeOn(g_shopCtl);
    if (on && !g_shopSeen && read<uintptr_t>(g_shopCtl + 0x68)) g_shopSeen = true, g_shopSince = now;
    wardrobe::wardrobeFilling(!g_shopSeen || now - g_shopSince < 1.0);
    static double s_look = 0;
    if (on && g_shopSeen && now - g_shopSince > 1.0 && now - s_look > 1.0) { s_look = now; wardrobe::wardrobeOpen(); }
    if (on || (!g_shopSeen && now - g_openAt < 62.0)) return;
    g_shopCtl = 0;
    g_shopSeen = false;
    wardrobe::wardrobeFilling(false);
    if (!g_here.ctl) wardrobeLoadOff();
}
}  // namespace
void clothesOpened(uintptr_t controller) {
    g_openCtl = g_shopCtl = controller;
    g_shopSeen = false;
    g_openAt = util::now();
}
bool wardrobeThere() { return g_shopCtl && read<uintptr_t>(g_shopCtl + 0x68) != 0; }
bool wardrobeShown() { return (g_openCtl && util::now() - g_openAt < 10.0) || (g_shopCtl && wardrobeOn(g_shopCtl)); }
void loadLimitTick(double now) {
    shopTick(now);
    if (g_wardrobeLoad.code && now > g_limitUntil) g_wardrobeLoad.off();
    if (!g_openCtl) return;
    if (read<uintptr_t>(g_openCtl + 0x68)) util::log("Clothes Anywhere: the menu is there after %.1f s", now - g_openAt);
    else if (now - g_openAt < 62.0) return;
    g_openCtl = 0;
}
namespace {
// The wardrobe keeps the game's own camera. Only where a room is too narrow for it (it stood behind the wall) this one takes its place:
// the same look, before the wall, and wider for it
int g_wCam = -1;
void wardCamOff() {
    if (g_wCam < 0) return;
    CAM::SET_CAM_ACTIVE(g_wCam, FALSE);
    CAM::DESTROY_CAM(g_wCam, FALSE);
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    g_wCam = -1;
}
// The free way from you to a view of the menu, and how far it stands from you
float wardRoom(const CamAt& c, Vector3 fig, float* whole, Vector3* at, Vector3* f) {
    const float k = 0.01745329252f, flat = std::cos(c.pitch * k);
    *f = game::vec(-std::sin(c.yaw * k) * flat, std::cos(c.yaw * k) * flat, std::sin(c.pitch * k));
    *whole = ((fig.x - c.p.x) * f->x + (fig.y - c.p.y) * f->y) / (flat * flat);
    *at = game::vec(c.p.x + f->x * *whole, c.p.y + f->y * *whole, c.p.z + f->z * *whole);
    float room = *whole;
    const Vector3 body = game::vec(fig.x, fig.y, at->z);  // (from you, not from the middle of the picture: a door beside you is no wall)
    for (const float side : {-0.2f, 0.f, 0.2f}) {  // the walls beside the lens as well
        const Vector3 to = game::vec(c.p.x + std::cos(c.yaw * k) * side, c.p.y + std::sin(c.yaw * k) * side, c.p.z);
        Vector3 e;
        if (!wallBetween(body, to, 1 | 2 | 16, game::me(), &e)) continue;
        room = (std::min)(room, game::dist(body, e) - 0.14f);
    }
    return room;
}
}  // namespace
void wardCam(double now) {
    static CamAt s_was{}, s_full{};  // the last picture, and the menu's view of all of you
    static Vector3 s_ours{};
    static int s_shown = 0, s_still = 0;
    static bool s_left = false;  // the menu's camera has been closer since ours went
    if (!g_shopCtl || !read<uintptr_t>(g_shopCtl + 0x68) || freecam::active() || spooner::active()) {
        wardCamOff();
        s_full.ok = s_was.ok = false;
        return;
    }
    static const bool s_unload = util::onPluginUnload(&wardCamOff);
    (void)s_unload;
    const CamAt c = seenCam(), was = s_was;
    s_was = c;
    static double s_chosen = 0;  // when a list was chosen last: only then the menu's camera goes closer, not for LB / RB
    util::Pad pad;
    if (ui::keyDown(VK_SPACE) || ui::keyDown(VK_RETURN) || ui::keyDown(VK_LBUTTON) || (util::padState(&pad) && (pad.buttons & 0x1000))) s_chosen = now;
    if (g_wCam >= 0) {
        // The menu goes closer for a list of tops, shoes and so on and shows its own camera again by itself: ours is over then
        if (game::dist(c.p, s_ours) < 0.02f) { s_shown = 100; return; }
        if (++s_shown < 4) return;
        CAM::SET_CAM_ACTIVE(g_wCam, FALSE);
        CAM::DESTROY_CAM(g_wCam, FALSE);
        g_wCam = -1;
        s_left = now - s_chosen > 0.6;
        s_still = 0;
        if (s_left && s_full.ok) s_was = s_full;
    }
    if (!c.ok || !was.ok) return;
    const Vector3 fig = game::coords(hereShown(now));
    const bool still = game::dist(c.p, was.p) < 0.002f && std::fabs(c.yaw - was.yaw) < 0.05f;
    s_still = still ? s_still + 1 : 0;
    if (s_full.ok && game::dist(c.p, s_full.p) > 0.4f) s_left = true;
    if (s_full.ok && !s_left && s_still < 4) return;  // only just setting out for the closer view
    float whole = 0.f, room = 0.f;
    Vector3 at{}, f{};
    CamAt view = c;
    if (!still) {  // on its way back from a closer view: straight to the end of it, else the wall shows for a moment
        if (!s_full.ok || game::dist(c.p, s_full.p) > game::dist(was.p, s_full.p)) return;
        room = wardRoom(c, fig, &whole, &at, &f);
        if (room > whole - 0.02f) return;
        view = s_full;
    }
    room = wardRoom(view, fig, &whole, &at, &f);
    if (whole < (s_full.ok ? 0.6f : 2.8f) || whole > 3.9f) return;  // the menu's view isn't there yet
    if (!s_full.ok) s_full = c;
    if (room > whole - 0.05f) return;
    room = (std::max)(room, 0.8f);
    g_wCam = CAM::CREATE_CAMERA(util::joaat("DEFAULT_SCRIPTED_CAMERA"), FALSE);
    if (g_wCam < 0) return;
    const float u = camRad() ? 0.01745329252f : 1.f;
    s_ours = game::vec(at.x - f.x * room, at.y - f.y * room, at.z - f.z * room);
    s_shown = 0;
    CAM::SET_CAM_COORD(g_wCam, s_ours, FALSE);
    CAM::SET_CAM_ROT(g_wCam, game::vec(view.pitch * u, 0.f, view.yaw * u), 2, FALSE);
    CAM::SET_CAM_FOV(g_wCam, roomFov(view.fov, whole, room));
    CAM::SET_CAM_ACTIVE(g_wCam, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    util::log("Clothes Anywhere: a wall before the camera: %.2f of %.2f m, fov %.0f", room, whole, roomFov(view.fov, whole, room));
}
// The wardrobe's camera stands 3.2 m before you: you turn to where it has room, and in a narrow place step back for the rest
void wardSpot(Ped me) {
    constexpr float need = 3.4f;
    const float unit = camRad() ? 57.2957795f : 1.f, was = game::heading(me) * unit;
    float best = 0.f, bestRoom = -1.f, bestStep = 0.f;
    for (const float turn : {0.f, 30.f, -30.f, 60.f, -60.f, 90.f, -90.f, 120.f, -120.f, 150.f, -150.f, 180.f}) {
        const float front = roomBefore(me, was + turn, need);
        float step = 0.f;
        if (front < need - 0.01f) step = std::clamp(roomBefore(me, was + turn + 180.f, 1.9f, true) - 0.45f, 0.f, need - front);
        if (step < 0.1f) step = 0.f;
        if (front + step > bestRoom + 0.05f) bestRoom = front + step, best = turn, bestStep = step;
        if (bestRoom >= need - 0.05f) break;
    }
    if (best == 0.f && bestStep == 0.f) return;
    const float a = (was + best) * 0.01745329252f;
    const Vector3 c = game::coords(me), to = game::vec(c.x + std::sin(a) * bestStep, c.y - std::cos(a) * bestStep, c.z);
    ENTITY::SET_ENTITY_HEADING(me, (was + best) / unit);
    if (bestStep > 0.f) {  // only onto the same floor
        const float down = floorUnder(to, me);
        if (down >= 0.f && std::fabs(down - floorBelow(me)) < 0.12f) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, to, FALSE, FALSE, FALSE, -1.0f);
        else bestStep = 0.f;
    }
    util::log("Clothes Anywhere: turned by %.0f degrees, %.2f m back, %.2f m of room for the camera", best, bestStep, bestRoom);
}
}  // namespace nativeWardrobe
#endif
