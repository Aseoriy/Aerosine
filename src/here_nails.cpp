// Kerosene - Nails Anywhere: Lucia's hands held as in the nail salon, the left one moved with the right stick.
#include "here.h"
#include "nails/hand_mix.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <cmath>

namespace nativeWardrobe {
namespace {
constexpr uint32_t kNailDict = 0x9F316A49u;  // scripted@businesses@store@generic@nail
// The salon's customer from the waist up: the right hand flat, the left one curled, all nails in view. She stands: crouching at a table
// that isn't there looks bad.
constexpr uint32_t kNailClip = 0xD914EEF1u;
constexpr uint32_t kStandDict = 0xD2C33EB4u, kStandClip = 0x847DC46Cu;  // the rest of her: a standing pose, held too (her idle made the picture sway)
bool g_nailOn = false;
Ped g_nailOnPed{}, g_nailBase{};
struct NailView { float yaw, pitch, dist, fov, right, up; };
constexpr NailView kNailView{163.f, -85.f, 0.95f, 12.6f, -0.027f, 0.043f};
// The lens of the nail camera, numbers of the kind the game's own shop script sets: the hand sharp, what is behind it soft (without them
// the shirt was sharp and the hand blurred). The aperture: 22 was sharp for one hand only, they aren't at one height.
struct Lens { float aperture[3], b, c, d; uint8_t on[8]; };
constexpr Lens kNailLens{{64.f, 64.f, 64.f}, 25.f, 6.f, 120.f, {1, 1, 0, 1}};
double g_nailNext = 0, g_nailShown = 0;  // shown: when the pose was last put on
// The left hand follows the right stick (J / L, U / M) as in the salon, whose hand was recorded for this: how far the stick is out is how
// much of the resting pose gives way to a turning clip. Left / right is the place in that clip, fist to stretched hand; up / down blends the
// middle one into a higher or a lower one. The stick itself goes through two soft stages, so the hand sets off and stops gently.
constexpr uint32_t kNailClips[handMix::kClips] = {kNailClip, 0x22E5112Eu, 0x4227AF13u, 0x6AF7F01Eu};  // resting, then middle, high, low
constexpr float kNailRest = 0.96f, kNailSoft = 0.28f;  // the resting pose's place; seconds of each stage
struct NailHand { bool on; float soft[2][2]; double last, let; };
NailHand g_nailHand{};
int g_nailLearn = 0;       // the clip being learnt (hand_mix.h); kClips: all known
double g_nailLearnAt = 0;  // since when it has been on
bool g_nailMix = false;    // the hand can be moved
bool g_nailCan = false;    // the mixer works on this build
void nailHand(double now) {
    NailHand& h = g_nailHand;
    const float dt = float(std::clamp(now - h.last, 0.0, 0.1));
    h.last = now;
    float in[2] = {(ui::keyDown('L') ? 1.f : 0.f) - (ui::keyDown('J') ? 1.f : 0.f), (ui::keyDown('U') ? 1.f : 0.f) - (ui::keyDown('M') ? 1.f : 0.f)};
    util::Pad pad;
    if (util::padState(&pad)) {
        const float px = std::clamp(float(pad.rx) / 32767.f, -1.f, 1.f), py = std::clamp(float(pad.ry) / 32767.f, -1.f, 1.f);
        if (std::hypot(px, py) > 0.15f) { in[0] = px; in[1] = py; }
    }
    const float go = 1.f - std::exp(-dt / kNailSoft);
    for (int i = 0; i < 2; ++i) {
        h.soft[i][0] += (in[i] - h.soft[i][0]) * go;
        h.soft[i][1] += (h.soft[i][0] - h.soft[i][1]) * go;
    }
    const float x = h.soft[0][1], y = h.soft[1][1], out = std::hypot(x, y);
    const bool on = in[0] != 0.f || in[1] != 0.f || out > 0.004f;
    if (!on) h.soft[0][0] = h.soft[0][1] = h.soft[1][0] = h.soft[1][1] = 0.f;
    if (h.on && !on) h.let = now;
    h.on = on;
    const float turn = on ? (std::min)(out, 1.f) : 0.f, tilt = out > 0.f ? std::fabs(y) / out : 0.f, place = std::clamp(0.5f + 0.5f * x, 0.f, 0.98f);
    const handMix::Part parts[handMix::kClips] = {{kNailRest, 1.f - turn}, {place, turn * (1.f - tilt)}, {place, y > 0.f ? turn * tilt : 0.f}, {place, y > 0.f ? 0.f : turn * tilt}};
    handMix::set(parts);
}
// Each clip is put on her for a moment, so the mixer knows it. True: done, or it can't be done here.
bool nailLearn(Ped me, double now) {
    if (g_nailLearn >= handMix::kClips) return true;
    if (g_nailLearnAt > 0) {
        if (!handMix::knows(g_nailLearn) && now - g_nailLearnAt < 1.0) return false;
        if (!handMix::knows(g_nailLearn)) {
            g_nailLearnAt = 0;
            // The menu's first copy after a game start takes no clip at all and is exchanged for another after some seconds: wait for that one
            if (!ENTITY::IS_ENTITY_PLAYING_ANIM(me, int(kStandDict), int(kStandClip), 3)) { g_nailBase = Ped{}; return false; }
            util::log("Nails Anywhere: clip %d of the hand isn't seen, the hand stays still", g_nailLearn);
            g_nailLearn = handMix::kClips;
            return true;
        }
        g_nailLearnAt = 0;
        if (++g_nailLearn == handMix::kClips) return g_nailMix = true;
    }
    clipPlay(me, kNailDict, kNailClips[g_nailLearn], handMix::learnAt(g_nailLearn), 0.f, 0.f, true);
    g_nailLearnAt = now;
    return false;
}
void nailMixOff() {
    handMix::remove();
    g_nailMix = false;
    g_nailLearn = 0;
    g_nailLearnAt = 0;
    g_nailHand = {};
}
}  // namespace
void nailPose(double now) {  // every frame while Nails Anywhere runs: (again) when the clip isn't on, e.g. after a change of nails
    const Ped me = hereShown(now);
    if (g_nailMix) nailHand(now);
    if (now < g_nailNext) return;
    if (me == game::me() || !clipReady(kNailDict) || !clipReady(kStandDict)) return;
    if (!g_nailOn) {
        static const bool s_unload = util::onPluginUnload(&handMix::remove);
        (void)s_unload;
        nailMixOff();
        g_nailCan = handMix::install(reinterpret_cast<uintptr_t>(getGameBase()));
        if (!g_nailCan) {
            util::log("Nails Anywhere: the hand can't be moved on this build");
            g_nailLearn = handMix::kClips;
        }
    }
    g_nailOn = true;
    g_nailNext = now + 0.1;
    // The menu has its copy look at something: the game's look-at turned her upper back a hair's breadth anew each frame, up to a pixel or
    // two at her hands. Without it nothing moves.
    static double s_look = 0;
    if (now >= s_look && IK::_INVERSE_KINEMATICS_IS_ACTIVE(me, 6)) {
        TASK::TASK_CLEAR_LOOK_AT(me);
        s_look = now + 1.5;  // it lets go within a second
    }
    if (!(g_nailBase == me)) {
        clipPlay(me, kStandDict, kStandClip, 0.5f, 0.f, 0.2f, false);
        g_nailBase = me;
        if (g_nailCan && !g_nailMix) { g_nailLearn = 0; g_nailLearnAt = 0; }  // another copy: from the start
        g_nailNext = now + 0.15;
        return;
    }
    if (!nailLearn(me, now)) { g_nailNext = 0; return; }
    if (me == g_nailOnPed && ENTITY::IS_ENTITY_PLAYING_ANIM(me, int(kNailDict), int(kNailClip), 3)) {
        // The mixer no longer finds her clip (loaded anew elsewhere in memory): learn them again
        static unsigned s_shown = 0;
        static double s_moved = 0;
        const unsigned shown = handMix::shown();
        if (shown != s_shown || s_moved < g_nailShown) { s_shown = shown; s_moved = now; }
        if (g_nailMix && now - s_moved > 1.0) {
            util::log("Nails Anywhere: the hand's clips are learnt anew");
            handMix::forget();
            g_nailMix = false;
            g_nailLearn = 0;
            g_nailOnPed = Ped{};
        }
        return;
    }
    // (not at kNailRest: so near the clip's end the game takes none on)
    clipPlay(me, kNailDict, kNailClip, handMix::kHost, 0.f, 0.25f, true);
    g_nailOnPed = me;
    g_nailShown = now;
    g_nailNext = now + 0.5;
    util::log("Nails Anywhere: the pose is on");
}
void nailPoseOff() {
    g_nailOnPed = g_nailBase = Ped{};
    if (!g_nailOn) return;
    g_nailOn = false;
    g_nailNext = 0;
    nailMixOff();
    TASK::CLEAR_PED_TASKS(game::me(), TRUE, FALSE);
    g_double = Ped{};
}
bool nailsLoad() { return clipReady(kNailDict) & clipReady(kStandDict); }
CamView nailView() { return {0.f, kNailView.pitch, kNailView.dist, kNailView.fov}; }
void nailLens(int cam) {
    alignas(16) static Lens lens;
    lens = kNailLens;
    CAM::_SET_CAM_DOF_PARAMS(cam, Any(reinterpret_cast<uint64_t>(&lens)));
}
Vector3 nailTarget(Ped me, double now, float dt, float* turn) {
    const float k = 0.01745329252f;
    // From her own direction; the picture's middle is between the wrists, moved aside and up so the hands stand beside the menu
    const Vector3 zero = game::vec(0.f, 0.f, 0.f), a = PED::GET_PED_BONE_COORDS(me, 22798, zero), b = PED::GET_PED_BONE_COORDS(me, 34606, zero);
    Vector3 t = game::vec((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f);
    const Vector3 at = game::coords(me), ahead = game::offset(me, 0.f, 1.f, 0.f);
    const float facing = std::atan2(-(ahead.x - at.x), ahead.y - at.y) / k;
    const float yaw = *turn += facing + 180.f + kNailView.yaw;
    const float sp = -std::sin(g_view.pitch * k), cp = std::cos(g_view.pitch * k), sy = std::sin(yaw * k), cy = std::cos(yaw * k);  // the picture's right and up
    t = game::vec(t.x - cy * kNailView.right - sy * sp * kNailView.up, t.y - sy * kNailView.right + cy * sp * kNailView.up, t.z + cp * kNailView.up);
    // the hands move: the view goes after them slowly
    static Vector3 st;
    static double seen = 0;
    const float go = now - seen > 0.5 || now - g_nailShown < 0.8 ? 1.f : g_nailHand.on || now - g_nailHand.let < 0.6 ? 0.f : 1.f - std::exp(-2.f * dt);  // (still while you move her hand)
    seen = now;
    st = game::vec(st.x + (t.x - st.x) * go, st.y + (t.y - st.y) * go, st.z + (t.z - st.z) * go);
    return st;
}
}  // namespace nativeWardrobe
#endif
