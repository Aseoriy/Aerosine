// Kerosene - the camera of the Here menus. The game's own stand in the real shops, kilometres away: ours shows you where you are, framed as
// theirs, glides in from the game's view and back to it, and keeps out of walls.
#include "here.h"
#include "vhx.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <cmath>
#include <cstring>

namespace nativeWardrobe {
namespace {
int g_cam = -1;
std::vector<int> g_cams;  // every script camera there is, the session's own among them
CamAt g_glideFrom{}, g_camLast{};
float g_glide = 1.f;      // how far on the way in / out, 0..1
double g_glideNow = 0;    // its last frame
bool g_glideOut = false;  // on the way back already
double g_glideHeld = 0;   // waiting with the start since
// The game's automatic exposure takes the menu's dark side for a dark picture and brightens all of it over a few seconds. In a shop's
// lighting that fits; in the sun a face and a white shirt were washed out. So outdoors by day it goes no higher than daylight needs.
const uint32_t kExposureMax = uint32_t(util::joaat("postfx_exposure_max"));
bool g_sunOn = false;
void sunOff() {
    if (g_sunOn) vhx::calls().timecycleVarClear(kExposureMax);
    g_sunOn = false;
}
void sunOn() {
    if (g_sunOn || !vhx::ready(vhx::Feature::PictureValues) || INTERIOR::GET_INTERIOR_FROM_ENTITY(game::me()) != 0) return;
    const int hour = CLOCK::GET_CLOCK_HOURS();
    if (hour < 7 || hour > 18) return;
    const float high = hereNails() ? -11.2f : -10.7f;  // (hands seen from above have the sun full on them)
    g_sunOn = vhx::calls().timecycleVarSet(kExposureMax, hour < 8 || hour > 17 ? high + 1.2f : high) != FALSE;
}
}  // namespace
bool viewTaken() { return freecam::active() || spooner::active(); }  // theirs is the view (#378)
void camOff() {
    sunOff();
    if (g_cam < 0) return;
    CAM::SET_CAM_ACTIVE(g_cam, FALSE);
    CAM::DESTROY_CAM(g_cam, FALSE);
    if (!viewTaken()) CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    g_cam = -1;
}
namespace {
int g_camsAt = 0;
void camsLook(bool all) {
    for (int i = 0; i < (all ? 1024 : 32); ++i, g_camsAt = (g_camsAt + 1) & 1023)
        if (CAM::DOES_CAM_EXIST(g_camsAt) && std::find(g_cams.begin(), g_cams.end(), g_camsAt) == g_cams.end()) g_cams.push_back(g_camsAt);
    g_cams.erase(std::remove_if(g_cams.begin(), g_cams.end(), [](int id) { return !CAM::DOES_CAM_EXIST(id); }), g_cams.end());
}
int otherCams(bool off) {
    int n = 0;
    for (const int id : g_cams)
        if (id != g_cam && CAM::IS_CAM_ACTIVE(id)) {
            ++n;
            if (off) CAM::SET_CAM_ACTIVE(id, FALSE);
        }
    return n;
}
}  // namespace
void camTakeBack() {
    if (g_cam < 0) return;
    camsLook(!CAM::IS_CAM_RENDERING(g_cam));
    const int n = otherCams(true);
    if (n > 0 || !CAM::IS_CAM_RENDERING(g_cam)) {
        CAM::SET_CAM_ACTIVE(g_cam, TRUE);
        CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    }
}
namespace {
constexpr float kGlideIn = 1.7f, kGlideOut = 1.3f;
float glideOn(double now, float whole) {  // a hitch of the game (the menu loads) doesn't make it jump ahead
    g_glide = (std::min)(1.f, g_glide + float(std::clamp(now - g_glideNow, 0.0, 0.05)) / whole);
    g_glideNow = now;
    return g_glide;
}
}  // namespace
bool camRad() { return !game::rotUnitsKnown() || !game::rotIsDegrees(); }
namespace {
CamAt gameCam() {
    const Vector3 c = CAM::GET_GAMEPLAY_CAM_COORD(), rot = CAM::GET_GAMEPLAY_CAM_ROT(2);
    const float u = camRad() ? 57.2957795f : 1.f, fov = CAM::GET_GAMEPLAY_CAM_FOV();
    const float d = game::dist(c, game::coords(game::me()));
    return {c, rot.x * u, rot.z * u, fov, d < 12.f && fov > 5.f && fov < 120.f};
}
}  // namespace
// What is on the screen: after a while of standing still the game shows you from a camera of its own, metres from the usual one
CamAt seenCam() {
    const Vector3 c = CAM::GET_FINAL_RENDERED_CAM_COORD(), rot = CAM::GET_FINAL_RENDERED_CAM_ROT(2);
    const float u = camRad() ? 57.2957795f : 1.f, fov = CAM::GET_FINAL_RENDERED_CAM_FOV();
    if (game::dist(c, game::coords(game::me())) < 15.f && fov > 5.f && fov < 120.f) return {c, rot.x * u, rot.z * u, fov, true};
    return gameCam();
}
namespace {
float turnBetween(float a, float b) { float d = std::fmod(b - a, 360.f); if (d > 180.f) d -= 360.f; if (d < -180.f) d += 360.f; return d; }
// The way (round her or over her, and which way round) is chosen when a flight starts and kept: the game's camera and the pose move on
// meanwhile, and at about a quarter turn the picture jumped from one way to the other.
bool g_wayRound = false;
float g_wayTurn = 0.f, g_wayArc = 0.f, g_wayAt = 0.f;
float nearTurn(float d, float was) { return d + 360.f * std::round((was - d) / 360.f); }
// On the way from a to b. Over more than a quarter turn it goes round the figure, else over the head: never through it.
CamAt camBetween(const CamAt& a, const CamAt& b, float s) {
    const float w = s * s * s * (s * (s * 6.f - 15.f) + 10.f), k = 0.01745329252f;
    const bool first = s <= 0.f || s < g_wayAt;
    g_wayAt = s;
    const float turn = first ? turnBetween(a.yaw, b.yaw) : nearTurn(turnBetween(a.yaw, b.yaw), g_wayTurn);
    g_wayTurn = turn;
    if (first) g_wayRound = std::fabs(turn) > 90.f || (g_glideOut && hereNails());  // (from over her hands: round her head, not over it)
    CamAt o = b;
    o.pitch = a.pitch + (b.pitch - a.pitch) * w;
    o.yaw = a.yaw + turn * w;
    o.fov = 2.f / k * std::atan(std::tan(a.fov * 0.5f * k) + (std::tan(b.fov * 0.5f * k) - std::tan(a.fov * 0.5f * k)) * w);
    const Vector3 at = game::coords(game::me());
    o.p = game::vec(a.p.x + (b.p.x - a.p.x) * w, a.p.y + (b.p.y - a.p.y) * w, a.p.z + (b.p.z - a.p.z) * w);
    if (g_wayRound) {
        const float ax = a.p.x - at.x, ay = a.p.y - at.y, bx = b.p.x - at.x, by = b.p.y - at.y;
        const float wa = std::atan2(ay, ax) / k, ra = std::sqrt(ax * ax + ay * ay), rb = std::sqrt(bx * bx + by * by);
        float round = turnBetween(wa, std::atan2(by, bx) / k);
        if (!first) round = nearTurn(round, g_wayArc);
        else if (std::fabs(round) > 60.f && round * turn < 0.f) round += turn > 0.f ? 360.f : -360.f;  // the way round the view turns
        g_wayArc = round;
        const float g = (wa + round * w) * k, rr = ra + (rb - ra) * w;
        o.p.x = at.x + std::cos(g) * rr;
        o.p.y = at.y + std::sin(g) * rr;
    }
    if (!g_glideOut && hereNails()) {
        // Nails Anywhere, on the way in: over her shoulder or round her in one even arc, the hands in the middle all the way; the view narrows
        // once the head is behind it
        const auto ray = [k](const CamAt& c, float d) {
            return game::vec(c.p.x - std::sin(c.yaw * k) * std::cos(c.pitch * k) * d, c.p.y + std::cos(c.yaw * k) * std::cos(c.pitch * k) * d, c.p.z + std::sin(c.pitch * k) * d);
        };
        const Vector3 from = ray(a, (std::max)(1.f, game::dist(a.p, at))), to = ray(b, nailView().dist);
        o.p.z += 0.7f * w * w * (1.f - w) / 0.148f;
        const Vector3 v = game::vec(from.x + (to.x - from.x) * w - o.p.x, from.y + (to.y - from.y) * w - o.p.y, from.z + (to.z - from.z) * w - o.p.z);
        o.pitch = std::atan2(v.z, std::sqrt(v.x * v.x + v.y * v.y)) / k;
        o.yaw = std::atan2(-v.x, v.y) / k;
        const float h = std::clamp((s - 0.45f) / 0.55f, 0.f, 1.f), n = h * h * h * (h * (h * 6.f - 15.f) + 10.f);
        o.fov = 2.f / k * std::atan(std::tan(a.fov * 0.5f * k) + (std::tan(b.fov * 0.5f * k) - std::tan(a.fov * 0.5f * k)) * n);
        return o;
    }
    // well over the head wherever it comes near her (not at the two ends, which stay as they are)
    const float dx = o.p.x - at.x, dy = o.p.y - at.y, d = std::sqrt(dx * dx + dy * dy);
    const float near01 = std::clamp((1.5f - d) / 1.0f, 0.f, 1.f), ends = std::clamp((std::min)(s / (g_glideOut ? 0.1f : 0.22f), (1.f - s) / 0.22f), 0.f, 1.f);  // out: up at once, you stand where the menu's figure was
    const float want = at.z + 1.45f, much = near01 * near01 * (3.f - 2.f * near01) * ends * ends * (3.f - 2.f * ends);
    if (!g_wayRound && o.p.z < want) o.p.z += (want - o.p.z) * much;
    return o;
}
void camPut(const CamAt& c) {
    const float u = camRad() ? 0.01745329252f : 1.f;
    CAM::SET_CAM_COORD(g_cam, c.p, FALSE);
    CAM::SET_CAM_ROT(g_cam, game::vec(c.pitch * u, 0.f, c.yaw * u), 2, FALSE);
}
}  // namespace
void camStart() {
    g_cams.clear();
    g_glideFrom = seenCam();
    g_glideOut = false;
}
void camGoes(double now) {
    if (g_glideOut) return;
    g_glideOut = true;
    g_glide = 0.f;
    g_glideNow = now;
}
bool camLeaving() { return g_glideOut; }
bool camAway() {
    const Vector3 here = game::coords(game::me());
    return std::any_of(g_cams.begin(), g_cams.end(), [&](int id) { return id != g_cam && CAM::DOES_CAM_EXIST(id) && game::dist(CAM::GET_CAM_COORD(id), here) > 100.f; });
}
// after the session: from the menu's last view to where the game's camera is now. true: there (or no way to go)
bool camLeave(double now) {
    if (g_cam < 0 || !g_camLast.ok) return true;
    const float before = g_glide, s = glideOn(now, kGlideOut);
    // The game's camera can be away (at the shop) while the session ends and is back in one go: what it jumps is made up for over half a second
    static CamAt was{}, off{};
    static double at = 0;
    CamAt to = gameCam();
    if (!to.ok) to = was.ok && before > 0.f ? was : g_glideFrom;
    if (!to.ok) to = g_camLast;
    if (before <= 0.f || !was.ok) off = {};
    else {
        const float fade = float(std::exp(-6.0 * std::clamp(now - at, 0.0, 0.2)));
        off.p = game::vec(off.p.x * fade, off.p.y * fade, off.p.z * fade);
        off.pitch *= fade; off.yaw *= fade; off.fov *= fade;
        const float yaw = turnBetween(to.yaw, was.yaw);
        if (game::dist(to.p, was.p) > 0.3f || std::fabs(yaw) > 12.f || std::fabs(to.fov - was.fov) > 4.f) {
            off.p = game::vec(off.p.x + was.p.x - to.p.x, off.p.y + was.p.y - to.p.y, off.p.z + was.p.z - to.p.z);
            off.pitch += was.pitch - to.pitch; off.yaw += yaw; off.fov += was.fov - to.fov;
        }
    }
    was = to;
    at = now;
    to.p = game::vec(to.p.x + off.p.x, to.p.y + off.p.y, to.p.z + off.p.z);
    to.pitch += off.pitch; to.yaw += off.yaw; to.fov += off.fov;
    const CamAt c = camBetween(g_camLast, to, s);
    camPut(c);
    if (hereNails()) CAM::_SET_CAM_FOCUS_DISTANCE(g_cam, (std::max)(0.15f, game::dist(c.p, game::coords(game::me()))));
    CAM::SET_CAM_FOV(g_cam, c.fov);
    camTakeBack();
    return s >= 1.f && game::dist(off.p, Vector3{}) < 0.01f && std::fabs(off.yaw) < 0.3f;
}
namespace {
// How far from `at` the camera can stand that way (up to `want`): turned with the stick beside a wall or a fridge it stood inside.
// The nearest of three looks, a little to both sides: it moves in before it gets there. In quickly, out again slowly.
float camRoom(const Vector3& at, float yaw, float pitch, float want, float dt) {
    static float s_in = 0.f;  // how far it has moved in
    static double s_seen = 0;
    const float k = 0.01745329252f, kGap = 0.14f, reach = want + kGap;
    float room = 9.f;
    for (const float side : {0.f, -9.f, 9.f}) {
        const float a = (yaw + side) * k, p = pitch * k;
        const Vector3 to = game::vec(at.x + std::sin(a) * std::cos(p) * reach, at.y - std::cos(a) * std::cos(p) * reach, at.z - std::sin(p) * reach);
        Vector3 e;
        if (!wallBetween(at, to, 1 | 2 | 16, game::me(), &e)) continue;  // the world, vehicles, objects; no people
        room = (std::min)(room, game::dist(at, e));
    }
    const float need = (std::max)(0.f, want - (std::max)(0.3f, room - kGap));
    const double now = util::now();
    s_in = now - s_seen > 0.5 ? need : s_in + (need - s_in) * (1.f - std::exp((need > s_in ? -18.f : -5.f) * dt));
    s_seen = now;
    return (std::max)((std::min)(want, 0.3f), want - s_in);
}
}  // namespace
// Moved in, it sees wider: as much of you in the picture as from where it wanted to stand
float roomFov(float fov, float want, float dist) {
    const float k = 0.01745329252f;
    return dist > want - 0.01f ? fov : (std::max)(fov, (std::min)(62.f, 2.f / k * std::atan(std::tan(fov * 0.5f * k) * want / dist)));
}
Vector3 calmly(Vector3 from, Vector3 to, float near_, float dt) {
    const float far_ = std::clamp((game::dist(from, to) - near_) / 0.09f, 0.f, 1.f), go = 1.f - std::exp(-(0.7f + 6.3f * far_) * dt);
    return game::vec(from.x + (to.x - from.x) * go, from.y + (to.y - from.y) * go, from.z + (to.z - from.z) * go);
}
void camTick(double now) {
    if (viewTaken()) return;
    const Ped me = hereShown(now);  // the copy the menu shows, you when there is none
    const float k = 0.01745329252f;
    if (g_cam < 0) {
        g_cam = CAM::CREATE_CAMERA(util::joaat("DEFAULT_SCRIPTED_CAMERA"), FALSE);
        if (g_cam < 0) return;
        if (hereNails()) g_view = nailView();
        else g_view = {0.f, -6.f, 1.f, 28.f};  // as the barber's own camera: the face from the front
        if (hereTattoo()) tattooViewAnew();
        else if (!hereNails()) {
            const Vector3 at = game::coords(me), ahead = game::offset(me, 0.f, 1.f, 0.f);
            g_view.yaw = std::atan2(-(ahead.x - at.x), ahead.y - at.y) / k + 180.f;  // looking back at the face
        }
        CAM::SET_CAM_ACTIVE(g_cam, TRUE);
        g_glide = g_glideFrom.ok ? 0.f : 1.f;
        g_glideNow = g_glideHeld = now;
        g_camLast = {};
    }
    static double last = 0;
    const float dt = float((std::min)(0.1, (std::max)(0.0, now - last)));
    last = now;
    const float farthest = hereNails() ? 2.f : 4.f;
    if (!hereNails()) {  // (there they move her hand)
        if (ui::keyDown('J')) g_view.yaw += 90.f * dt;
        if (ui::keyDown('L')) g_view.yaw -= 90.f * dt;
    }
    if (ui::keyDown('I')) g_view.dist = (std::max)(hereTattoo() ? 0.3f : 0.5f, g_view.dist - 1.2f * dt);
    if (ui::keyDown('K')) g_view.dist = (std::min)(farthest, g_view.dist + 1.2f * dt);
    // the pad, as in Dudlydooo's wardrobe previews (#378): the right stick turns round you, LT / RT zoom out / in. Read along only
    // (no pads::keepCameraPad, which would take the d-pad, A and B from the shop's menu too); only LT / RT are kept from the game:
    // its shop camera zooms with them as well, and the picture went to and fro between the two
    pads::keepTriggers();
    util::Pad pad;
    if (util::padState(&pad)) {
        const float x = std::clamp(float(pad.rx) / 32767.f, -1.f, 1.f);
        if (std::fabs(x) > 0.15f && !hereNails()) g_view.yaw += x * 65.f * dt;
        const float z = (float(pad.leftTrigger) - float(pad.rightTrigger)) / 255.f;
        if (std::fabs(z) > 0.05f) g_view.dist = std::clamp(g_view.dist + z * 0.9f * dt, hereTattoo() ? 0.3f : 0.45f, farthest);
    }
    Vector3 t;
    float yaw = g_view.yaw, dist = g_view.dist;
    if (hereNails()) t = nailTarget(me, now, dt, &yaw);
    else if (hereTattoo()) t = tattooTarget(me, now, dt, &yaw, &dist);
    else {
        t = PED::GET_PED_BONE_COORDS(me, 21030, game::vec(0.f, 0.f, 0.f));  // the head
        // breathing and shifting feet moved the whole picture 2 to 4 cm: the view goes after the head slowly, as the shop's stands still
        // (not where the figure sinks or gets up again, as beside a sofa: its head left the picture)
        static Vector3 st;
        static double seen = 0;
        if (t.x != 0.f || t.y != 0.f) {
            st = now - seen > 0.5 || g_glide < 0.3f || game::dist(st, t) > 0.6f ? t : calmly(st, t, 0.06f, dt);
            seen = now;
            t = st;
        }
    }
    const bool gone = !hereNails() && t.x == 0.f && t.y == 0.f;
    if (gone) { t = game::coords(me); t.z += 0.62f; }
    float fov = g_view.fov;
    if (hereNails() && dist > nailView().dist) {  // zooming out widens the view: farther off the camera stood in the next wall
        fov = 2.f / k * std::atan(std::tan(g_view.fov * 0.5f * k) * dist / nailView().dist);
        dist = nailView().dist;
    }
    if (!hereNails() && !gone) {  // (the nails' view stays 0.95 m from the hands)
        const float want = dist;
        dist = camRoom(t, yaw, g_view.pitch, want, dt);
        fov = roomFov(fov, want, dist);
    }
    const Vector3 f = game::vec(-std::sin(yaw * k) * std::cos(g_view.pitch * k), std::cos(yaw * k) * std::cos(g_view.pitch * k), std::sin(g_view.pitch * k));
    CamAt put{game::vec(t.x - f.x * dist, t.y - f.y * dist, t.z - f.z * dist), g_view.pitch, yaw, fov, true};
    float focus = dist - kNailFocus;
    if ((gone || game::dist(put.p, game::coords(game::me())) > 30.f) && g_camLast.ok) put = g_camLast;  // the copy is just gone: its place reads 0, 0, 0
    if (g_glide < 1.f && g_glideFrom.ok) {
        // the menu's figure and its pose take the game a hitch: off only when they stand
        if (g_glide <= 0.f && now - g_glideHeld < 3.0 && !(hereFlags() & kVisible)) g_glideNow = now;
        put = camBetween(g_glideFrom, put, glideOn(now, kGlideIn));
        focus = game::dist(put.p, t) - kNailFocus;
    }
    camPut(put);
    g_camLast = put;
    if (hereNails()) {  // before the FOV: it throws the FOV away
        nailLens(g_cam);
        CAM::_SET_CAM_FOCUS_DISTANCE(g_cam, (std::max)(0.15f, focus));
    }
    CAM::SET_CAM_FOV(g_cam, put.fov);
    sunOn();
    camTakeBack();
}
}  // namespace nativeWardrobe
#endif
