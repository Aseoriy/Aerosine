// Kerosene - Body Shape (0.10.0, Wardrobe > Body Shape): Jason's and Lucia's body sliders, body size, face shape,
// clothes fit and bounce.
//
// Credits. How all of this is done comes from the Modmee Character Editor by Modmee
// (github.com/Modmee/modmee-character-editor, GPL-3.0-or-later), used with its author's permission; Kerosene's code here
// is its own, written from that method. Modmee is built on the research and data of KLVS and Z-ROX (GPL-3.0-or-later),
// whose notice asks every work made from it to credit "KLVS and Z-ROX": the body-control store chain, the setter and
// the bone look-up are theirs. The game's own names of its body controls come from SixNG by holdmysocks, the library
// behind OpenVI by TheoBIET (GPL-3.0).
//
// How (game build 1.0.2.1 only; every routine's first bytes below were checked against game_scarlett_master.exe 1.0.2.1,
// PE timestamp 1794606036, before any code was written):
//   Body controls. A ped's body is shaped by named controls (fat and muscle per body part, breasts, hips...), each a
//   float in a parameter store. The store: the ped's ECS id (+0x9C) -> entity (0x04D9FA40) -> component slots picked
//   by three type indices (globals 0x0ABC3B18, 0x099A9FE8, 0x0A95DF30) -> store. Its controls: +0x20 a list of
//   12-byte entries {id, type, .., slot u16 at +0xA}, +0x50 their count, +0x68 the values by slot; body controls have
//   type 0x2DEEFADD. The game's setter 0x04F95310 (store, id, value) writes one. Many controls have a "more" and a
//   "less" input; one slider here drives both. Values are written on top of the character's own (read once, kept in
//   bodyshape.ini), and written again whenever the game puts its own back; a control the game keeps setting (one its
//   animation drives) is left to the game. The setter does nothing at all until the store is live (its first test: the
//   byte at +0xE8 is 1), so nothing is written, or counted as set back, before that. After a load, a switch or a change of
//   clothes everything set is written a few times more once things have settled (0.15.5, #415, #452; body_hold.h, from
//   akarakalp's pull request #421).
//   Size. Rows 1 and 2 of the ped's entity matrix (+0x40) hold "size - 1" in their spare w slots (+0x1C, +0x2C), and so
//   do three more matrices the ped owns (+0x28 -> +0x160 and +0x1E0, +0x38 -> +0x50). The game puts them back, so they
//   are held every frame. Never below the character's own size (Lucia 0.942).
//   Pose hook. The game poses a skeleton from an animation frame in one routine (0x04DA5740, three register
//   arguments, no stack arguments). Its first 19 bytes (eight pushes and a sub rsp) are replaced by a jump to a small
//   stub that runs them, the rest of the routine, then calls Kerosene with the skeleton. The stub lives in its own page
//   that is never freed, so a game thread can never fall into freed memory; an Insert reload or Unload only clears the
//   callback (and waits until no thread is inside it). The code is written while every other thread is suspended and
//   none is inside those bytes. In the callback, bone offsets go on top of the game's own pose, and the skeleton's
//   object-space transforms are rebuilt (0x04DA4DB0):
//     face shape   head bones moved and scaled (bone index 0x000746E0, world position 0x04FB4F10 and rotation
//                  0x05129280 to steer by the head's own directions);
//     bounce       breast and butt bones on a damped spring that follows the body;
//     clothes fit  a garment's own bones (gm_*) moved outward or inward from the body bone they hang on; build: upper
//                  arms and forearms lengthened along their own line;
//     standing     a body taller than the character's own would stand on bent knees (the game holds the hips at the
//                  rig's height): the root is lifted and the legs straightened so the feet stay where they were. The
//                  frame the skeleton was posed from is read from the pose job's registers (rsi, rdi at the call at
//                  0x048AB43B), and two more hooks of the same kind (the copy job 0x048ADB00, the pose job 0x048AB3F0)
//                  carry the lift into the copies hair, lashes and cloth are worked out from.
// What keeps it safe:
//   - Jason and Lucia only, never a model you became in Model Changer: adult bodies only. Size never goes below the character's
//     own, head and eye growth are capped, the game's head-scale control is never offered.
//   - game build 1.0.2.1 only (build stamp, every routine's first bytes); a routine another mod already
//     changed is left alone, and only what needs it is switched off;
//   - every read and write of game memory and every game call is under SEH; a fault switches that part off for the
//     session and says so;
//   - nothing is written while every slider is at its start; Unload Kerosene puts the character's own body back.
#include "kerosene.h"
#include "body_hold.h"
#include "hair_lift.h"
#include "body_parts.h"
#include "bodyshape.h"
#include "foreign_hook.h"
#include "undo.h"

#include <atomic>
#include <cstring>
#include <map>
#include <set>

#if defined(_WIN32) && defined(_MSC_VER)
#include <intrin.h>
#include <tlhelp32.h>
#endif

namespace bodyshape {
namespace {

// ============================================================================================
//  What the sliders are
// ============================================================================================
// The parts themselves are in body_parts.h: addons use the same names.
const char* const kGroupName[G_COUNT] = {"Chest", "Belly & Waist", "Hips & Butt", "Legs", "Arms & Shoulders", "Back & Neck"};
const char* const kGroupDesc[G_COUNT] = {
    "Chest fat and muscle, breast size, height, spacing and roundness, cleavage, chest height.",
    "Belly fat, muscle and roundness, love handles.",
    "Hip fat, muscle, width and height; butt fat, muscle and size.",
    "Thigh and calf fat and muscle.",
    "Shoulder, upper arm and forearm fat and muscle, biceps, triceps.",
    "Back fat and muscle, neck fat and muscle."};

constexpr float kMaxSize = 1.25f;                   // the largest body size (the floor is the character's own)

// Face shape: head bones moved or scaled. Kinds: scale along the head's side / up / forward / all axes, move sideways
// (mirrored on the right), up, forward, back. lo / hi in the bone's units (scale share or metres). Adults only: the
// head and the eyes can only grow a little (0.10 and 0.12), and with the size floor no child-like proportions can be
// made. Don't widen these.
enum FaceKind { F_SIDE, F_UP, F_FWD, F_ALL, F_MSIDE, F_MUP, F_MFWD, F_MBACK };
struct FaceCtl { const char* key; const char* label; int section; const char* bone[2]; int kind; float lo, hi; bool random; };
enum FaceSection { S_HEAD, S_JAW, S_CHEEKS, S_EYES, S_EARS, S_NECK, S_COUNT };
const char* const kFaceSection[S_COUNT] = {"Head", "Jaw & Chin", "Cheeks", "Eyes", "Ears", "Teeth & Neck"};
const FaceCtl kFace[] = {
    {"head_w", "Head Width", S_HEAD, {"bm_head", nullptr}, F_SIDE, -0.15f, 0.10f, true},
    {"head_h", "Head Height", S_HEAD, {"bm_head", nullptr}, F_UP, -0.15f, 0.10f, true},
    {"head_d", "Head Depth", S_HEAD, {"bm_head", nullptr}, F_FWD, -0.15f, 0.10f, true},
    {"occ", "Back of the Head", S_HEAD, {"bm_occipitalis", nullptr}, F_MBACK, -0.010f, 0.012f, true},
    {"jaw_s", "Jaw Size", S_JAW, {"fb_jaw", nullptr}, F_ALL, -0.12f, 0.12f, true},
    {"jaw_w", "Jaw Width", S_JAW, {"fb_jaw", nullptr}, F_SIDE, -0.25f, 0.25f, true},
    {"jaw_f", "Jaw Forward", S_JAW, {"fb_jaw", nullptr}, F_MFWD, -0.012f, 0.012f, true},
    {"jaw_u", "Jaw Height", S_JAW, {"fb_jaw", nullptr}, F_MUP, -0.012f, 0.012f, true},
    {"chin_s", "Chin Size", S_JAW, {"bm_chin", nullptr}, F_ALL, -0.30f, 0.30f, true},
    {"chin_w", "Chin Width", S_JAW, {"bm_chin", nullptr}, F_SIDE, -0.30f, 0.30f, true},
    {"chin_f", "Chin Forward", S_JAW, {"bm_chin", nullptr}, F_MFWD, -0.012f, 0.012f, true},
    {"chin_u", "Chin Height", S_JAW, {"bm_chin", nullptr}, F_MUP, -0.012f, 0.012f, true},
    {"cheek_s", "Cheek Fullness", S_CHEEKS, {"bm_l_cheek", "bm_r_cheek"}, F_ALL, -0.30f, 0.30f, true},
    {"cheek_o", "Cheeks Out", S_CHEEKS, {"bm_l_cheek", "bm_r_cheek"}, F_MSIDE, -0.010f, 0.010f, true},
    {"cheek_u", "Cheek Height", S_CHEEKS, {"bm_l_cheek", "bm_r_cheek"}, F_MUP, -0.010f, 0.010f, true},
    {"eye_s", "Eye Size", S_EYES, {"fb_l_eyeball", "fb_r_eyeball"}, F_ALL, -0.12f, 0.12f, true},
    {"eye_o", "Eye Spacing", S_EYES, {"fb_l_eyeball", "fb_r_eyeball"}, F_MSIDE, -0.004f, 0.004f, true},
    {"eye_u", "Eye Height", S_EYES, {"fb_l_eyeball", "fb_r_eyeball"}, F_MUP, -0.004f, 0.004f, true},
    {"eye_f", "Eye Depth", S_EYES, {"fb_l_eyeball", "fb_r_eyeball"}, F_MFWD, -0.004f, 0.004f, true},
    {"iris_s", "Iris Size", S_EYES, {"fb_l_iris", "fb_r_iris"}, F_ALL, -0.25f, 0.25f, false},
    {"pupil_s", "Pupil Size", S_EYES, {"fb_l_pupil", "fb_r_pupil"}, F_ALL, -0.50f, 0.80f, false},
    {"ear_s", "Ear Size", S_EARS, {"earrig_l_canal", "earrig_r_canal"}, F_ALL, -0.25f, 0.30f, true},
    {"ear_o", "Ears Out", S_EARS, {"earrig_l_canal", "earrig_r_canal"}, F_MSIDE, -0.008f, 0.008f, true},
    {"ear_u", "Ear Height", S_EARS, {"earrig_l_canal", "earrig_r_canal"}, F_MUP, -0.008f, 0.008f, true},
    {"ear_lobe", "Earlobe Size", S_EARS, {"earrig_l_lobe", "earrig_r_lobe"}, F_ALL, -0.40f, 0.60f, true},
    {"ear_top_u", "Ear Tips Height", S_EARS, {"earrig_l_top", "earrig_r_top"}, F_MUP, -0.006f, 0.008f, true},
    {"ear_top_o", "Ear Tips Out", S_EARS, {"earrig_l_top", "earrig_r_top"}, F_MSIDE, -0.006f, 0.008f, true},
    {"teeth_s", "Teeth Size", S_NECK, {"fb_teeth_root_top", "fb_teeth_root_bot"}, F_ALL, -0.12f, 0.15f, false},
    {"throat", "Throat", S_NECK, {"bm_throat2", nullptr}, F_MFWD, -0.008f, 0.010f, true},
    {"neck_w", "Neck Sides", S_NECK, {"bm_l_mastoid2", "bm_r_mastoid2"}, F_MSIDE, -0.008f, 0.010f, true},
};
constexpr int NF = int(sizeof kFace / sizeof kFace[0]);

// Clothes fit, in centimetres: a garment's own bones move outward (or inward) from the body. The last two move body
// bones along their own line (shoulder width, arm length), only longer.
struct FitCtl { const char* key; const char* label; const char* desc; float lo; };
const FitCtl kFit[] = {
    {"chest", "Clothes at the Chest", "Moves the clothes away from the body (or onto it) around the chest.", -6.f},
    {"waist", "Clothes at the Waist", "Around the waist and belly.", -6.f},
    {"hips", "Clothes at the Hips", "Around the hips and the butt.", -6.f},
    {"legs", "Clothes at the Legs", "Around the thighs and knees.", -6.f},
    {"shoulders", "Clothes at the Shoulders", "Around the shoulders and the neck.", -6.f},
    {"bust", "Bust of the Clothes", "The cups of a bra or a top's bust.", -6.f},
    {"shoulder_w", "Shoulder Width", "Each shoulder further out: the body and what's worn on it move together.", 0.f},
    {"arm_len", "Arm Length", "Longer arms: the body and what's worn on it move together.", 0.f},
};
constexpr int NFIT = int(sizeof kFit / sizeof kFit[0]);
constexpr int kFitAxial = 6;     // groups from here on move along the bone
constexpr float kFitHi = 10.f;   // centimetres
struct FitBone { const char* name; int grp; };
const FitBone kFitBones[] = {
    {"gm_bra_c_spine4_c", 5}, {"gm_bra_l_breast01_c", 5}, {"gm_bra_l_breast02_c", 5}, {"gm_bra_l_breast02_i", 5},
    {"gm_bra_l_breast02_o", 5}, {"gm_bra_l_breast03_c", 5}, {"gm_bra_l_breast03_i", 5}, {"gm_bra_l_breast03_o", 5},
    {"gm_bra_l_breast04_c", 5}, {"gm_bra_l_breast04_i", 5}, {"gm_bra_l_strap01_c", 5}, {"gm_bra_r_breast01_c", 5},
    {"gm_bra_r_breast02_c", 5}, {"gm_bra_r_breast02_i", 5}, {"gm_bra_r_breast02_o", 5}, {"gm_bra_r_breast03_c", 5},
    {"gm_bra_r_breast03_i", 5}, {"gm_bra_r_breast03_o", 5}, {"gm_bra_r_breast04_c", 5}, {"gm_bra_r_breast04_i", 5},
    {"gm_bra_r_strap01_c", 5},
    {"gm_l01_c_pelvis_cb", 2}, {"gm_l01_c_pelvis_cf", 2}, {"gm_l01_c_pelvis_cm", 2}, {"gm_l01_c_pelvis_l", 2},
    {"gm_l01_c_pelvis_lb", 2}, {"gm_l01_c_pelvis_lf", 2}, {"gm_l01_c_pelvis_r", 2}, {"gm_l01_c_pelvis_rb", 2},
    {"gm_l01_c_pelvis_rf", 2},
    {"gm_l01_c_spine0_cb", 1}, {"gm_l01_c_spine0_cf", 1}, {"gm_l01_c_spine0_l", 1}, {"gm_l01_c_spine0_lb", 1},
    {"gm_l01_c_spine0_lf", 1}, {"gm_l01_c_spine0_r", 1}, {"gm_l01_c_spine0_rb", 1}, {"gm_l01_c_spine0_rf", 1},
    {"gm_l01_c_spine1_cb", 1}, {"gm_l01_c_spine1_cf", 1}, {"gm_l01_c_spine1_l", 1}, {"gm_l01_c_spine1_lb", 1},
    {"gm_l01_c_spine1_lf", 1}, {"gm_l01_c_spine1_r", 1}, {"gm_l01_c_spine1_rb", 1}, {"gm_l01_c_spine1_rf", 1},
    {"gm_l01_l_knee_cb", 3}, {"gm_l01_l_knee_cf", 3}, {"gm_l01_l_knee_i", 3}, {"gm_l01_l_knee_o", 3},
    {"gm_l01_l_thigh01_cb", 3}, {"gm_l01_l_thigh01_cf", 3}, {"gm_l01_l_thigh01_i", 3}, {"gm_l01_l_thigh01_o", 3},
    {"gm_l01_l_thigh02_cb", 3}, {"gm_l01_l_thigh02_cf", 3}, {"gm_l01_l_thigh02_i", 3}, {"gm_l01_l_thigh02_o", 3},
    {"gm_l01_l_thighbutt_cb", 2},
    {"gm_l01_r_knee_cb", 3}, {"gm_l01_r_knee_cf", 3}, {"gm_l01_r_knee_i", 3}, {"gm_l01_r_knee_o", 3},
    {"gm_l01_r_thigh01_cb", 3}, {"gm_l01_r_thigh01_cf", 3}, {"gm_l01_r_thigh01_i", 3}, {"gm_l01_r_thigh01_o", 3},
    {"gm_l01_r_thigh02_cb", 3}, {"gm_l01_r_thigh02_cf", 3}, {"gm_l01_r_thigh02_i", 3}, {"gm_l01_r_thigh02_o", 3},
    {"gm_l01_r_thighbutt_cb", 2},
    {"gm_u01_c_neck1_cb", 4}, {"gm_u01_c_neck1_cf", 4}, {"gm_u01_c_neck1_lb", 4}, {"gm_u01_c_neck1_lf", 4},
    {"gm_u01_c_neck1_rb", 4}, {"gm_u01_c_neck1_rf", 4},
    {"gm_u01_c_pelvis_cb", 2}, {"gm_u01_c_pelvis_cf", 2}, {"gm_u01_c_pelvis_l", 2}, {"gm_u01_c_pelvis_lb", 2},
    {"gm_u01_c_pelvis_lf", 2}, {"gm_u01_c_pelvis_r", 2}, {"gm_u01_c_pelvis_rb", 2}, {"gm_u01_c_pelvis_rf", 2},
    {"gm_u01_c_spine0_cb", 1}, {"gm_u01_c_spine0_cf", 1}, {"gm_u01_c_spine0_l", 1}, {"gm_u01_c_spine0_lb", 1},
    {"gm_u01_c_spine0_lf", 1}, {"gm_u01_c_spine0_r", 1}, {"gm_u01_c_spine0_rb", 1}, {"gm_u01_c_spine0_rf", 1},
    {"gm_u01_c_spine1_cb", 1}, {"gm_u01_c_spine1_cf", 1}, {"gm_u01_c_spine1_l", 1}, {"gm_u01_c_spine1_lb", 1},
    {"gm_u01_c_spine1_lf", 1}, {"gm_u01_c_spine1_r", 1}, {"gm_u01_c_spine1_rb", 1}, {"gm_u01_c_spine1_rf", 1},
    {"gm_u01_c_spine3_cb", 0}, {"gm_u01_c_spine3_cf", 0}, {"gm_u01_c_spine3_l", 0}, {"gm_u01_c_spine3_lb", 0},
    {"gm_u01_c_spine3_lf", 0}, {"gm_u01_c_spine3_r", 0}, {"gm_u01_c_spine3_rb", 0}, {"gm_u01_c_spine3_rf", 0},
    {"gm_u01_c_spine4_cb", 0}, {"gm_u01_c_spine4_cf", 0}, {"gm_u01_c_spine4_lb", 0}, {"gm_u01_c_spine4_lf", 0},
    {"gm_u01_c_spine4_rb", 0}, {"gm_u01_c_spine4_rf", 0},
    {"gm_u01_c_spine5_cb", 0}, {"gm_u01_c_spine5_cf", 0}, {"gm_u01_c_spine5_lb", 0}, {"gm_u01_c_spine5_lf", 0},
    {"gm_u01_c_spine5_rb", 0}, {"gm_u01_c_spine5_rf", 0},
    {"gm_u01_c_thigh01_cb", 3}, {"gm_u01_c_thigh01_cf", 3}, {"gm_u01_c_trap", 4},
    {"gm_u01_l_armpit", 0}, {"gm_u01_l_delt_b", 4}, {"gm_u01_l_delt_f", 4}, {"gm_u01_l_delt_o", 4},
    {"gm_u01_l_thigh01_cb", 3}, {"gm_u01_l_thigh01_cf", 3}, {"gm_u01_l_thigh01_o", 3}, {"gm_u01_l_trap", 4},
    {"gm_u01_r_armpit", 0}, {"gm_u01_r_delt_b", 4}, {"gm_u01_r_delt_f", 4}, {"gm_u01_r_delt_o", 4},
    {"gm_u01_r_thigh01_cb", 3}, {"gm_u01_r_thigh01_cf", 3}, {"gm_u01_r_thigh01_o", 3}, {"gm_u01_r_trap", 4},
    {"skel_l_upperarm", 6}, {"skel_r_upperarm", 6},
    {"skel_l_forearm", 7}, {"skel_r_forearm", 7}, {"skel_l_hand", 7}, {"skel_r_hand", 7},
};
constexpr int NFB = int(sizeof kFitBones / sizeof kFitBones[0]);

// Bounce: 0 is the game's own motion.
struct BounceCtl { const char* key; const char* label; const char* desc; float hi, def; };
const BounceCtl kBounce[] = {
    {"breast", "Breast Bounce", "Breasts bounce as the body moves (0: the game's own motion). Clothing moves with "
                                "them.", 200.f, 0.f},
    {"butt", "Butt Bounce", "The butt bounces as the body moves (0: the game's own motion). Clothing moves with it.", 200.f, 0.f},
    {"soft", "Bounce Softness", "How slowly it swings: higher is softer and slower.", 100.f, 50.f},
    {"settle", "Bounce Settling", "How long it keeps swinging after a move: higher swings on for longer.", 100.f, 50.f},
};
const char* const kBounceBone[2][2] = {{"sec_l_full_breast", "sec_r_full_breast"}, {"bm_l_butt", "bm_r_butt"}};

// ============================================================================================
//  Each character's choices (Kerosene\bodyshape.ini)
// ============================================================================================
enum Who { JASON = 0, LUCIA = 1 };
constexpr uint32_t kJasonHash = 0x072B3FF4u, kLuciaHash = 0xD058819Fu;
struct Shape {
    float body[NC] = {};       // percent: + the "more" input, - the "less" input
    float size = 100.f;        // percent of the character's own size (never below 100)
    float face[NF] = {};       // percent of the control's range, -100 .. 100
    float fit[NFIT] = {};      // centimetres
    float bounce[4] = {0.f, 0.f, 50.f, 50.f};
    bool stand = true;         // a taller body stands on straight legs
    std::map<uint32_t, float> base;  // the character's own control values, read before anything was written
    float own = 0.f;           // the character's own size factor (0: not read yet)
};
Shape g_s[2];
int g_who = -1;                // whose body is on screen now: JASON, LUCIA, or -1 (none: another model, no game)
Shape& cur() { return g_s[g_who == JASON ? JASON : LUCIA]; }
const char* whoKey(int w) { return w == JASON ? "jason" : "lucia"; }
const char* whoName(int w) { return w == JASON ? "Jason" : "Lucia"; }
bool g_loaded = false, g_dirtySave = false;
double g_saveAt = 0;
float g_macro[2] = {};         // the Body Fat and Body Muscle rows (an average, set from the controls when a page opens)
int g_presetMenu = -1;
int g_root = -1, g_groupMenu[G_COUNT] = {}, g_faceMenu = -1, g_faceSect[S_COUNT] = {}, g_fitMenu = -1, g_bounceMenu = -1;
bool g_faceDirty = true, g_fitDirty = true, g_bounceDirty = true, g_bodyDirty = true;

std::wstring iniPath() { return util::dataDir() + L"bodyshape.ini"; }

// 0.15.5 (#494): the lead you play shows the look of someone who is left alone (metaped::handsOff): none of this on them while
// they do. Asked ten times a second, and not while a look is going on or coming off (what's on them then is in between).
bool leftAlone() {
    static Ped ped;
    static double at = 0;
    static bool is = false;
    const Ped me = game::me();
    const double now = util::now();
    if (me == ped && now >= at && (now - at < 0.1 || (is && wearlook::applying()))) return is;
    ped = me, at = now;
    return is = metaped::handsOff(me) || (wearlook::applying() && wearlook::lookOn(me) && !metaped::mayChange(wearlook::model()));
}

void load() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    if (!ini.load(iniPath())) return;
    for (int w = 0; w < 2; ++w) {
        Shape& s = g_s[w];
        const std::string p = std::string(whoKey(w)) + ".";
        for (int i = 0; i < NC; ++i) s.body[i] = std::min(150.f, std::max(-100.f, ini.getf(p + "body." + kControls[i].key, 0.f)));
        s.size = std::min(200.f, std::max(100.f, ini.getf(p + "size", 100.f)));
        for (int i = 0; i < NF; ++i) s.face[i] = std::min(100.f, std::max(-100.f, ini.getf(p + "face." + kFace[i].key, 0.f)));
        for (int i = 0; i < NFIT; ++i) s.fit[i] = std::min(kFitHi, std::max(kFit[i].lo, ini.getf(p + "fit." + kFit[i].key, 0.f)));
        for (int i = 0; i < 4; ++i) s.bounce[i] = std::min(kBounce[i].hi, std::max(0.f, ini.getf(p + "bounce." + kBounce[i].key, kBounce[i].def)));
        s.stand = ini.geti(p + "stand", 1) != 0;
        const float own = ini.getf(p + "own_size", 0.f);
        s.own = std::isfinite(own) && own > 0.8f && own < 1.25f ? own : 0.f;
        const std::string bp = p + "base.";
        for (const auto& kv : ini.kv) {
            if (kv.first.compare(0, bp.size(), bp) != 0) continue;
            const uint32_t id = uint32_t(strtoul(kv.first.c_str() + bp.size(), nullptr, 16));
            const float v = strtof(kv.second.c_str(), nullptr);
            if (id && std::isfinite(v) && s.base.size() < 4096) s.base[id] = std::min(kCtlMax, std::max(kCtlMin, v));
        }
    }
}

void save() {
    util::Ini ini;
    auto num = [](float v) { char b[32]; snprintf(b, sizeof b, "%g", double(v)); return std::string(b); };
    for (int w = 0; w < 2; ++w) {
        const Shape& s = g_s[w];
        const std::string p = std::string(whoKey(w)) + ".";
        for (int i = 0; i < NC; ++i) if (s.body[i] != 0) ini.set(p + "body." + kControls[i].key, num(s.body[i]));
        if (s.size != 100.f) ini.set(p + "size", num(s.size));
        for (int i = 0; i < NF; ++i) if (s.face[i] != 0) ini.set(p + "face." + kFace[i].key, num(s.face[i]));
        for (int i = 0; i < NFIT; ++i) if (s.fit[i] != 0) ini.set(p + "fit." + kFit[i].key, num(s.fit[i]));
        for (int i = 0; i < 4; ++i) if (s.bounce[i] != kBounce[i].def) ini.set(p + "bounce." + kBounce[i].key, num(s.bounce[i]));
        if (!s.stand) ini.seti(p + "stand", 0);
        if (s.own > 0) ini.set(p + "own_size", num(s.own));
        for (const auto& b : s.base) { char k[16]; snprintf(k, sizeof k, "%08X", b.first); ini.set(p + "base." + k, num(b.second)); }
    }
    if (!ini.save(iniPath(), "# Aerosine Body Shape (Wardrobe > Body Shape): what you set for Jason and Lucia.\n"
                             "# base.* are the character's own body values, read before anything was changed: delete this file to start over.\n"))
        util::log("bodyshape: could not write bodyshape.ini");
}
void touch() {
    failsafe::beforeChange("Body Shape");  // 0.12.0: the lead's restore point, before their first change (a flag check after that)
    g_dirtySave = true;
    g_saveAt = util::now() + 1.0;
}

bool anyBody(const Shape& s) { for (float v : s.body) if (v != 0) return true; return false; }
bool anyFace(const Shape& s) { for (float v : s.face) if (v != 0) return true; return false; }
bool anyFit(const Shape& s) { for (float v : s.fit) if (v != 0) return true; return false; }
bool anyBounce(const Shape& s) { return s.bounce[0] > 0 || s.bounce[1] > 0; }
bool anyActive(const Shape& s) { return anyBody(s) || s.size > 100.f || anyFace(s) || anyFit(s) || anyBounce(s); }
float faceValue(int i, float pct) { return pct >= 0 ? pct / 100.f * kFace[i].hi : -pct / 100.f * kFace[i].lo; }

// ============================================================================================
//  The game (build 1.0.2.1, MSVC builds only)
// ============================================================================================
bool g_simOn = false;          // the simulator: the menu acts as if the game were there (no game access)
int g_simWho = LUCIA;
std::string g_why;             // why the body controls can't run ("" when they can)
std::string g_poseWhy;         // why face / fit / bounce / standing can't run
int g_state = 0;               // 0 not checked, 1 usable, -1 not usable

#if defined(_WIN32) && defined(_MSC_VER)
constexpr uint32_t kImageSize = 0x0B06D000u;  // only a range for pointers (inImage), not a check of the build
constexpr uint32_t kEntityFromId = 0x04D9FA40, kSetParam = 0x04F95310;
constexpr uint32_t kBoneIndex = 0x000746E0, kSkelUpdate = 0x04DA4DB0, kSkelPose = 0x04DA5740;
constexpr uint32_t kWorldPos = 0x04FB4F10, kWorldRot = 0x05129280;
constexpr uint32_t kCopyJob = 0x048ADB00, kPoseJob = 0x048AB3F0, kPoseJobRet = 0x048AB43B;
constexpr uint32_t kType3 = 0x0ABC3B18, kType1 = 0x099A9FE8, kType2 = 0x0A95DF30;
constexpr uint32_t kBodyDof = 0x2DEEFADD;
constexpr size_t kEcsOff = 0x9C;
struct Sig { uint32_t rva; uint8_t n; uint8_t b[24]; };
const Sig kCoreSigs[] = {
    {kEntityFromId, 16, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x09, 0x48, 0x8B}},
    {kSetParam, 16, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x58}},
    // the three component types, each where the game reads it: movzx ecx,[type] and the lookup component() / storeOf() copy
    {0x0006D6C5, 20, {0x0F, 0xB6, 0x0D, 0x4C, 0x64, 0xB5, 0x0A, 0x01, 0xC9, 0x48, 0x8D, 0x0C, 0x49, 0x8A, 0x54, 0x08, 0x18, 0x80, 0xFA, 0x1E}},
    {0x0046EF37, 20, {0x0F, 0xB6, 0x0D, 0xAA, 0xB0, 0x53, 0x09, 0x01, 0xC9, 0x48, 0x8D, 0x0C, 0x49, 0x8A, 0x54, 0x08, 0x18, 0x80, 0xFA, 0x1E}},
    {0x00B496BD, 20, {0x0F, 0xB6, 0x0D, 0x6C, 0x48, 0xE1, 0x09, 0x0F, 0xB6, 0x8C, 0x08, 0xC0, 0x00, 0x00, 0x00, 0x48, 0x81, 0xF9, 0xFF, 0x00}},
};
const Sig kPoseSigs[] = {
    {kBoneIndex, 16, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38}},
    {kSkelUpdate, 16, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x8B, 0x81, 0xD4, 0x01, 0x00, 0x00, 0x85, 0xC0, 0x7E, 0x4A}},
    {kWorldPos, 16, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x50, 0x41, 0x83, 0xF8, 0xFF}},
    {kWorldRot, 16, {0x56, 0x57, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00, 0xC5, 0x78, 0x29, 0x8C, 0x24, 0x80, 0x00}},
};
// The body setter's first tests, past its first bytes (another mod may have those): cmp byte ptr [rcx+E8h],1 (the store is
// live; if not it returns), then [rcx+E9h] (its values can be written now, or are kept for its next pass).
const Sig kLiveSig = {kSetParam + 0x1C, 16, {0x80, 0xB9, 0xE8, 0x00, 0x00, 0x00, 0x01, 0x75, 0x3A, 0x80, 0xB9, 0xE9, 0x00, 0x00, 0x00, 0x01}};
// The hooked routines' first whole instructions (what the stub runs before jumping on).
const Sig kPoseRoutine = {kSkelPose, 19, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x28, 0x01, 0x00, 0x00}};
const Sig kCopyRoutine = {kCopyJob, 16, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38}};
const Sig kPoseJobRoutine = {kPoseJob, 15, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8B, 0x41, 0x40}};

uintptr_t g_base = 0;

bool peek(uintptr_t a, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(a), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
template <class T> bool rd(uintptr_t a, T& v) { return a > 0x10000 && peek(a, &v, sizeof(T)); }
bool readable(uintptr_t a, size_t n) {
    if (a < 0x10000 || !n) return false;
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(reinterpret_cast<const void*>(a), &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)))
        return false;
    return a + n <= reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize;
}
bool inImage(uintptr_t a) { return a >= g_base && a < g_base + kImageSize; }
bool sigOk(const Sig& s) {
    uint8_t now[24] = {};
    return g_base && peek(g_base + s.rva, now, s.n) && memcmp(now, s.b, s.n) == 0;
}
// 0.15.5: an addon that keeps the body itself (Heavy Weight) hooks the setter. At a start its hook comes after this check, after a
// ViceHook reload before it, and Body Shape was N/A then. The game's own calls go through that hook, and so do Kerosene's.
bool setterHookedBefore(const Sig& s) {
    uint8_t now[24] = {};
    if (s.rva != kSetParam || !peek(g_base + s.rva, now, s.n)) return false;
    const uint64_t to = foreign_hook::target(now, s.b, s.n, g_base + s.rva);
    MEMORY_BASIC_INFORMATION mi{};
    return to && VirtualQuery(reinterpret_cast<const void*>(to), &mi, sizeof mi) && mi.State == MEM_COMMIT && (mi.Protect & 0xF0) &&
           !(mi.Protect & PAGE_GUARD);
}
bool writeFloat(uintptr_t a, float v) {
    if (!readable(a, 4)) return false;
    __try {
        *reinterpret_cast<volatile float*>(a) = v;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uintptr_t>(getGameBase());
    uint32_t pe = 0, stamp = 0;
    if (!g_base || !rd(g_base + 0x3C, pe) || pe < 0x40 || pe > 0x1000 || !rd(g_base + pe + 8, stamp)) {
        g_why = "the game image can't be read";
        return false;
    }
    if (stamp != KEROSENE_GAME_BUILD) {
        g_why = "needs game build 1.0.2.1";
        return false;
    }
    for (const Sig& s : kCoreSigs)
        if (!sigOk(s) && !setterHookedBefore(s)) {
            g_why = "the game's body-shape routines aren't where 1.0.2.1 has them";
            util::log("bodyshape: locked: the bytes at RVA %08X don't match", s.rva);
            return false;
        }
    g_poseWhy.clear();
    for (const Sig& s : kPoseSigs)
        if (!sigOk(s)) {
            g_poseWhy = "the game's skeleton routines aren't where 1.0.2.1 has them";
            util::log("bodyshape: face, fit, bounce and standing locked: the bytes at RVA %08X don't match", s.rva);
            break;
        }
    g_state = 1;
    util::log("bodyshape: bound (image %llX)%s", (unsigned long long)g_base, g_poseWhy.empty() ? "" : "; pose features off");
    return true;
}

// ---- body controls ------------------------------------------------------------------------
std::atomic<bool> g_coreFault{false};
uintptr_t guardedEntity(uint32_t id) {
    __try {
        return reinterpret_cast<uintptr_t (*)(uint32_t)>(g_base + kEntityFromId)(id);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_coreFault = true;
        return 0;
    }
}
bool guardedSet(uintptr_t store, uint32_t id, float v) {
    __try {
        reinterpret_cast<void (*)(uintptr_t, uint32_t, float)>(g_base + kSetParam)(store, id, v);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_coreFault = true;
        return false;
    }
}
// A component of an object by its type: six candidate slots at +0x18 + type * 6, 0x1E meaning none; the slot's
// pointer is at +0xA0 + slot * 8.
uintptr_t component(uintptr_t obj, size_t type) {
    for (int k = 0; k < 6; ++k) {
        uint8_t s = 0;
        if (!rd(obj + 0x18 + type * 6 + k, s)) return 0;
        if (s != 0x1E) {
            uintptr_t v = 0;
            return rd(obj + 0xA0 + size_t(s) * 8, v) ? v : 0;
        }
    }
    return 0;
}
uintptr_t storeOf(uintptr_t ped) {
    uint32_t ecs = 0;
    if (!ped || !rd(ped + kEcsOff, ecs) || !ecs) return 0;
    const uintptr_t ent = guardedEntity(ecs);
    uint8_t t3 = 0, t1 = 0, t2 = 0;
    if (!ent || !rd(g_base + kType3, t3) || !rd(g_base + kType1, t1) || !rd(g_base + kType2, t2)) return 0;
    const uintptr_t x = component(ent, t3);
    uintptr_t obj = 0, c = 0, s = 0;
    if (!x || !rd(x + 8, obj) || !obj) return 0;
    const uintptr_t a = component(obj, t1);
    uint8_t i = 0xFF;
    if (!a || !rd(a + 0x18, c) || !c || !rd(c + 0xC0 + t2, i) || i == 0xFF || !rd(c + 0x10 + size_t(i) * 8, s)) return 0;
    return s;
}
// Does the setter write into this store now (0.15.5, #415)? As before when its test isn't where 1.0.2.1 has it.
bool storeLive(uintptr_t store) {
    static const bool known = sigOk(kLiveSig);
    uint8_t live = 0;
    return !known || (rd(store + 0xE8, live) && live == 1);
}
struct Dof { uint32_t id; float value; bool has; };
void dofsOf(uintptr_t s, std::vector<Dof>& out) {
    out.clear();
    uintptr_t list = 0, frame = 0;
    uint32_t n = 0;
    if (!s || !rd(s + 0x20, list) || !rd(s + 0x50, n) || n == 0 || n > 50000) return;
    rd(s + 0x68, frame);
    for (uint32_t k = 0; k < n; ++k) {
        uint32_t id = 0, ty = 0;
        uint16_t slot = 0;
        if (!rd(list + k * 12, id) || !rd(list + k * 12 + 4, ty) || !rd(list + k * 12 + 0xA, slot)) break;
        if (ty != kBodyDof) continue;
        Dof d{id, 0.f, false};
        if (frame) d.has = rd(frame + size_t(slot) * 4, d.value) && std::isfinite(d.value);
        out.push_back(d);
    }
}

// ---- size ---------------------------------------------------------------------------------
void sizeWas(int k);  // lab builds: the game had put its own size back in matrix k
// The four matrices that hold the size; only the ones that look like the ped's (same place, a size pair) are written.
bool sizeSet(uintptr_t ped, float want, float* old = nullptr) {
    float pm[16];
    if (!ped || !peek(ped + 0x40, pm, sizeof pm)) return false;
    uintptr_t oa = 0, ob = 0;
    rd(ped + 0x28, oa);
    rd(ped + 0x38, ob);
    const uintptr_t mats[4] = {ped + 0x40, oa > 0x10000 ? oa + 0x160 : 0, oa > 0x10000 ? oa + 0x1E0 : 0, ob > 0x10000 ? ob + 0x50 : 0};
    bool wrote = false;
    for (int k = 0; k < 4; ++k) {
        float m[16];
        if (!mats[k] || !readable(mats[k], sizeof m) || !peek(mats[k], m, sizeof m)) continue;
        const float w1 = m[7], w2 = m[11];
        if (!std::isfinite(w1) || !std::isfinite(w2) || std::fabs(w1) > 0.3f || std::fabs(w2) > 0.3f || std::fabs(w1 - w2) > 1e-5f) continue;
        if (std::fabs(m[12] - pm[12]) > 1.f || std::fabs(m[13] - pm[13]) > 1.f || std::fabs(m[14] - pm[14]) > 1.f) continue;
        if (k == 0 && old) *old = w1;
        if (std::fabs(w1 - want) < 1e-5f) continue;
        sizeWas(k);
        if (writeFloat(mats[k] + 0x1C, want) && writeFloat(mats[k] + 0x2C, want)) wrote = true;
    }
    return wrote;
}
float sizeNow(uintptr_t ped) {
    float m[16];
    if (!ped || !peek(ped + 0x40, m, sizeof m) || !std::isfinite(m[7]) || std::fabs(m[7]) > 0.3f || std::fabs(m[7] - m[11]) > 1e-5f) return 0.f;
    return 1.f + m[7];
}

// ============================================================================================
//  The pose hook
// ============================================================================================
constexpr uint64_t kPoseMagic = 0x3145534F504F524Bull;     // "KROPOSE1"
constexpr uint64_t kCopyMagic = 0x3259504F434F524Bull;     // "KROCOPY2"
constexpr uint64_t kPoseJobMagic = 0x33424F4A504F524Bull;  // "KROPJOB3"
struct Hook {
    uint64_t magic;
    uint64_t target;
    void* volatile cb;          // void (*)(uintptr_t first argument), or null
    volatile LONG busy;         // threads inside the callback
    uint32_t installed;
    uint8_t saved[24];
    uint64_t tramp;             // address of tramp (for the stub's indirect call)
    RUNTIME_FUNCTION rf;
    uint8_t unwind[12];
    uint8_t stub[0x60];
    uint8_t trampCode[0x40];
};
struct HookSite { const char* what; const char* env; uint64_t magic; const Sig* sig; Hook* h; };
HookSite g_sites[3] = {
    {"pose", "KEROSENE_POSE_HOOK", kPoseMagic, &kPoseRoutine, nullptr},
    {"copy job", "KEROSENE_COPY_HOOK", kCopyMagic, &kCopyRoutine, nullptr},
    {"pose job", "KEROSENE_POSEJOB_HOOK", kPoseJobMagic, &kPoseJobRoutine, nullptr},
};
enum { H_POSE, H_COPY, H_POSEJOB };

void emit(uint8_t*& p, std::initializer_list<uint8_t> b) { for (uint8_t x : b) *p++ = x; }
void rel32(uint8_t*& p, const volatile void* target) {
    const int32_t r = int32_t(reinterpret_cast<intptr_t>(const_cast<void*>(target)) - reinterpret_cast<intptr_t>(p + 4));
    memcpy(p, &r, 4);
    p += 4;
}
// The stub: push rbx; push rsi; sub rsp,28h; mov rbx,rcx; call [tramp] (the routine's first bytes, then on into it);
// mov rsi,rax; lock inc [busy]; mov rax,[cb]; if rax: mov rcx,rbx; call rax; lock dec [busy]; mov rax,rsi; return.
// rdx, r8 and r9 reach the routine untouched (it takes no stack arguments: checked in the executable).
void buildHook(Hook* h, uintptr_t target, size_t patch, uint64_t magic) {
    memset(h, 0, sizeof *h);
    h->magic = magic;
    h->target = target;
    memcpy(h->saved, reinterpret_cast<const void*>(target), patch);
    uint8_t* t = h->trampCode;
    memcpy(t, h->saved, patch);
    t += patch;
    emit(t, {0xFF, 0x25, 0, 0, 0, 0});
    const uint64_t back = target + patch;
    memcpy(t, &back, 8);
    h->tramp = reinterpret_cast<uint64_t>(h->trampCode);
    uint8_t* p = h->stub;
    emit(p, {0x53, 0x56, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCB});
    emit(p, {0xFF, 0x15});
    rel32(p, &h->tramp);
    emit(p, {0x48, 0x89, 0xC6, 0xF0, 0xFF, 0x05});
    rel32(p, &h->busy);
    emit(p, {0x48, 0x8B, 0x05});
    rel32(p, &h->cb);
    emit(p, {0x48, 0x85, 0xC0, 0x74, 0x05, 0x48, 0x89, 0xD9, 0xFF, 0xD0});
    emit(p, {0xF0, 0xFF, 0x0D});
    rel32(p, &h->busy);
    emit(p, {0x48, 0x89, 0xF0, 0x48, 0x83, 0xC4, 0x28, 0x5E, 0x5B, 0xC3});
    // unwind data (push rbx, push rsi, sub rsp 28h), so the system and RtlVirtualUnwind can walk through the stub
    const uint8_t uw[12] = {0x01, 0x06, 0x03, 0x00, 0x06, 0x42, 0x02, 0x60, 0x01, 0x30, 0x00, 0x00};
    memcpy(h->unwind, uw, sizeof uw);
    const auto base = reinterpret_cast<uintptr_t>(h);
    h->rf.BeginAddress = DWORD(reinterpret_cast<uintptr_t>(h->stub) - base);
    h->rf.EndAddress = DWORD(reinterpret_cast<uintptr_t>(p) - base);
    h->rf.UnwindData = DWORD(reinterpret_cast<uintptr_t>(h->unwind) - base);
}
// Writes n bytes over code while every other thread is held, and only if none of them is inside the first `guard`
// bytes. Nothing in the held part allocates or takes a lock. Returns the threads held, or -1/-2/-3.
int patchCode(uintptr_t target, const uint8_t* bytes, size_t n, size_t guard) {
    HANDLE th[1024];
    char held[1024] = {};
    int count = 0;
    const DWORD pid = GetCurrentProcessId(), me = GetCurrentThreadId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return -1;
    THREADENTRY32 te{};
    te.dwSize = sizeof te;
    if (Thread32First(snap, &te))
        do {
            if (te.th32OwnerProcessID == pid && te.th32ThreadID != me && count < 1024)
                if (HANDLE h = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID)) th[count++] = h;
        } while (Thread32Next(snap, &te));
    CloseHandle(snap);
    int result = 0;
    for (int i = 0; i < count; ++i) held[i] = SuspendThread(th[i]) != DWORD(-1);
    for (int i = 0; i < count && result == 0; ++i) {
        if (!held[i]) continue;
        CONTEXT c;
        c.ContextFlags = CONTEXT_CONTROL;
        if (GetThreadContext(th[i], &c) && c.Rip >= target && c.Rip < target + guard) result = -2;
    }
    if (result == 0) {
        DWORD old = 0;
        if (VirtualProtect(reinterpret_cast<void*>(target), n, PAGE_EXECUTE_READWRITE, &old)) {
            memcpy(reinterpret_cast<void*>(target), bytes, n);
            VirtualProtect(reinterpret_cast<void*>(target), n, old, &old);
            FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(target), n);
            result = 1;
        } else
            result = -3;
    }
    for (int i = 0; i < count; ++i) {
        if (held[i]) ResumeThread(th[i]);
        CloseHandle(th[i]);
    }
    return result == 1 ? count : result;
}
// A stub put in place by an earlier Kerosene in this game (before an Insert reload): found by its address, kept in
// the process environment.
Hook* findHook(const HookSite& s) {
    char v[40] = {};
    if (!GetEnvironmentVariableA(s.env, v, sizeof v)) return nullptr;
    const auto a = uintptr_t(_strtoui64(v, nullptr, 16));
    Hook probe{};
    if (a < 0x10000 || !readable(a, sizeof(Hook)) || !peek(a, &probe, sizeof probe) || probe.magic != s.magic || probe.target != g_base + s.sig->rva)
        return nullptr;
    return reinterpret_cast<Hook*>(a);
}
// Our jump: jmp [rip+0] to the stub, the rest nops.
void jumpBytes(const Hook* h, uint8_t* out, size_t n) {
    memset(out, 0x90, n);
    out[0] = 0xFF, out[1] = 0x25;
    out[2] = out[3] = out[4] = out[5] = 0;
    const uint64_t to = reinterpret_cast<uint64_t>(h->stub);
    memcpy(out + 6, &to, 8);
}
// "" or why not.
std::string installHook(int which) {
    HookSite& s = g_sites[which];
    if (!s.h) s.h = findHook(s);
    const uintptr_t target = g_base + s.sig->rva;
    if (s.h && s.h->installed) {
        uint8_t want[24], now[24] = {};
        jumpBytes(s.h, want, s.sig->n);
        // Ours, or ours under a 5-byte jump: ViceHook's bone calls hook this routine too, on top (0.15.0, poseHookFirst).
        if (peek(target, now, s.sig->n) && (now[0] == 0xE9 || memcmp(now, want, 5) == 0) && memcmp(now + 5, want + 5, s.sig->n - 5) == 0) return "";
        return std::string("the game's ") + s.what + " routine was changed by something else";
    }
    if (!sigOk(*s.sig)) return std::string("the game's ") + s.what + " routine isn't what 1.0.2.1 has (another mod may hook it)";
    if (!s.h) {
        auto* h = static_cast<Hook*>(VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        if (!h) return "no memory for the stub";
        buildHook(h, target, s.sig->n, s.magic);
        FlushInstructionCache(GetCurrentProcess(), h, 0x1000);
        if (!RtlAddFunctionTable(&h->rf, 1, reinterpret_cast<DWORD64>(h))) util::log("bodyshape: %s stub: unwind data not registered (continuing)", s.what);
        char v[40];
        snprintf(v, sizeof v, "%llx", static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(h)));
        SetEnvironmentVariableA(s.env, v);
        s.h = h;
    }
    uint8_t jmp[24];
    jumpBytes(s.h, jmp, s.sig->n);
    int r = -2;
    for (int tries = 0; tries < 20 && r == -2; ++tries) r = patchCode(target, jmp, s.sig->n, s.sig->n);
    if (r < 0) return r == -1 ? "could not list the game's threads" : r == -2 ? "a game thread stayed inside the routine" : "the game's code can't be changed";
    s.h->installed = 1;
    util::log("bodyshape: %s hook in place at %p (stub %p, %d threads held for the write)", s.what, reinterpret_cast<void*>(target), static_cast<void*>(s.h->stub), r);
    return "";
}
void attach(int which, void (*cb)(uintptr_t)) {
    Hook* h = g_sites[which].h;
    if (h && h->installed) InterlockedExchangePointer(&h->cb, reinterpret_cast<void*>(cb));
}
void detachAll(bool wait) {
    for (HookSite& s : g_sites) {
        if (!s.h) s.h = findHook(s);
        if (s.h) InterlockedExchangePointer(&s.h->cb, nullptr);
    }
    if (!wait) return;
    for (HookSite& s : g_sites)
        if (s.h)
            for (int i = 0; i < 2000 && s.h->busy > 0; ++i) Sleep(1);
}

// ---- the skeleton ---------------------------------------------------------------------------
// A skeleton object: +0 the pose buffer (48 bytes per slot: rotation, translation, scale; locals for n slots, then the
// root and the object-space transforms, then the bone -> slot table), +0x1D0 bones of the rig, +0x1D4 all bones,
// +0x1D8 posed slots.
struct Skel {
    uintptr_t obj = 0, buf = 0;
    int n = 0;
    uint32_t count = 0, n0 = 0;
    uintptr_t slotTab() const { return buf + size_t(2 * n + 1) * 48; }
};
uintptr_t guardedGetter(uintptr_t fn, uintptr_t ctx) {
    __try {
        return reinterpret_cast<uintptr_t (*)(uintptr_t)>(fn)(ctx);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
bool openSkel(uintptr_t ped, Skel& s) {
    s = {};
    uintptr_t vt = 0, fn = 0, parts = 0;
    if (!ped || !rd(ped, vt) || !inImage(vt) || !rd(vt + 0xA8, fn) || !inImage(fn)) return false;
    const uintptr_t obj = guardedGetter(fn, ped);
    int32_t n = 0;
    uint32_t p = 0;
    if (obj < 0x10000 || !rd(obj, s.buf) || !rd(obj + 0x14, p) || !rd(obj + 0x1D0, s.n0) || !rd(obj + 0x1D4, s.count) || !rd(obj + 0x1D8, n)) return false;
    (void)parts;
    if (n <= 0 || n > 2048 || s.count == 0 || s.count > 4096 || p == 0 || p > 48 || s.n0 > s.count) return false;
    s.n = n;
    if (!readable(s.buf, size_t(2 * n + 1) * 48 + size_t(s.count) * 4)) return false;
    s.obj = obj;
    return true;
}
int boneIndex(uintptr_t skel, const char* name) {
    int ix = -1;
    const uint32_t id = util::joaat(name);
    __try {
        if (!reinterpret_cast<bool (*)(uintptr_t, uint32_t, int*)>(g_base + kBoneIndex)(skel, id, &ix)) ix = -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ix = -1;
    }
    return ix;
}
int slotOf(const Skel& s, int bone) {
    int16_t slot = -1;
    if (bone < 0 || bone >= int(s.count) || !rd(s.slotTab() + size_t(bone) * 2, slot) || slot < 0 || slot >= s.n) return -1;
    return slot;
}
int parentOf(const Skel& s, int bone) {
    int16_t parent = -1;
    if (bone < 0) return -1;
    if (bone < int(s.n0)) {
        uintptr_t sd = 0, par0 = 0;
        if (rd(s.obj + 0x18, sd) && sd > 0x10000 && rd(sd + 0x40, par0) && par0 > 0x10000) rd(par0 + size_t(bone) * 2, parent);
    } else {
        uintptr_t par1 = 0;
        if (rd(s.obj + 0x198, par1) && par1 > 0x10000) rd(par1 + size_t(bone - s.n0) * 2, parent);
    }
    return parent;
}
struct alignas(16) V4 { float x = 0, y = 0, z = 0, w = 0; };
bool worldPos(uintptr_t skel, int bone, float* o) {
    V4 v;
    if (bone < 0) return false;
    __try {
        reinterpret_cast<void (*)(uintptr_t, V4*, int)>(g_base + kWorldPos)(skel, &v, bone);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!std::isfinite(v.x + v.y + v.z)) return false;
    o[0] = v.x, o[1] = v.y, o[2] = v.z;
    return true;
}
bool worldRot(uintptr_t skel, int bone, float* q) {
    V4 v;
    if (bone < 0) return false;
    __try {
        reinterpret_cast<void (*)(uintptr_t, V4*, int)>(g_base + kWorldRot)(skel, &v, bone);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
    if (!std::isfinite(v.x + v.y + v.z + v.w)) return false;
    q[0] = v.x, q[1] = v.y, q[2] = v.z, q[3] = v.w;
    return true;
}
inline void qrot(const float* q, const float* v, float* o) {
    const float tx = 2 * (q[1] * v[2] - q[2] * v[1]), ty = 2 * (q[2] * v[0] - q[0] * v[2]), tz = 2 * (q[0] * v[1] - q[1] * v[0]);
    const float x = v[0] + q[3] * tx + (q[1] * tz - q[2] * ty);
    const float y = v[1] + q[3] * ty + (q[2] * tx - q[0] * tz);
    const float z = v[2] + q[3] * tz + (q[0] * ty - q[1] * tx);
    o[0] = x, o[1] = y, o[2] = z;
}
inline void qmul(const float* a, const float* b, float* o) {
    const float x = a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1];
    const float y = a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0];
    const float z = a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3];
    const float w = a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2];
    o[0] = x, o[1] = y, o[2] = z, o[3] = w;
}
inline float vlen(const float* v) { return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); }
inline void arc(const float* a, const float* b, float* q) {  // the shortest turn taking direction a to direction b
    const float la = vlen(a), lb = vlen(b);
    q[0] = q[1] = q[2] = 0, q[3] = 1;
    if (la < 1e-5f || lb < 1e-5f) return;
    const float ua[3] = {a[0] / la, a[1] / la, a[2] / la}, ub[3] = {b[0] / lb, b[1] / lb, b[2] / lb};
    const float d = ua[0] * ub[0] + ua[1] * ub[1] + ua[2] * ub[2];
    if (d < -0.999f) return;
    const float c[4] = {ua[1] * ub[2] - ua[2] * ub[1], ua[2] * ub[0] - ua[0] * ub[2], ua[0] * ub[1] - ua[1] * ub[0], 1 + d};
    const float n = std::sqrt(c[0] * c[0] + c[1] * c[1] + c[2] * c[2] + c[3] * c[3]);
    if (n < 1e-6f) return;
    for (int i = 0; i < 4; ++i) q[i] = c[i] / n;
}
using UpdateFn = void (*)(uintptr_t);

// Sets are bound on the UI fiber and read by whichever game thread poses the skeleton. Three of each rotate and a set
// is rebound at most every 100 ms, so a set a pose thread still reads is never the one being filled.
template <class T> struct Ring {
    T sets[3];
    std::atomic<T*> live{nullptr};
    int next = 0;
    double boundAt = -1;
    T* fresh() { T* s = &sets[next]; next = (next + 1) % 3; *s = T{}; return s; }
};

// ---- face shape -----------------------------------------------------------------------------
struct FaceEnt { int slot = -1, bone = -1; float t[3] = {0, 0, 0}, s[3] = {1, 1, 1}, lt[3] = {}, bt[3] = {}, ls[3] = {}, bs[3] = {1, 1, 1}; bool seen = false; };
struct FaceSet { uintptr_t skel = 0; int n = 0, slots = 0; FaceEnt e[40]; };
Ring<FaceSet> g_face;
void facePose(uintptr_t skel) {
    FaceSet* S = g_face.live.load(std::memory_order_acquire);
    if (!S || S->skel != skel) return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots) return;
    for (int i = 0; i < S->n; ++i) {
        FaceEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n) continue;
        float* d = reinterpret_cast<float*>(buf + size_t(e.slot) * 48);
        if (!e.seen || d[4] != e.lt[0] || d[5] != e.lt[1] || d[6] != e.lt[2]) e.bt[0] = d[4], e.bt[1] = d[5], e.bt[2] = d[6];  // the game's own value
        if (!e.seen || d[8] != e.ls[0] || d[9] != e.ls[1] || d[10] != e.ls[2]) e.bs[0] = d[8], e.bs[1] = d[9], e.bs[2] = d[10];
        const float nt[3] = {e.bt[0] + e.t[0], e.bt[1] + e.t[1], e.bt[2] + e.t[2]};
        const float ns[3] = {e.bs[0] * e.s[0], e.bs[1] * e.s[1], e.bs[2] * e.s[2]};
        if (!std::isfinite(nt[0] + nt[1] + nt[2] + ns[0] + ns[1] + ns[2])) continue;
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        d[8] = ns[0], d[9] = ns[1], d[10] = ns[2];
        memcpy(e.lt, nt, 12), memcpy(e.ls, ns, 12);
        e.seen = true;
    }
    reinterpret_cast<UpdateFn>(g_base + kSkelUpdate)(skel);
}
// (Re)binds the face offsets to the player's skeleton; false when none could be bound.
bool faceBind(uintptr_t ped, const Shape& sh) {
    if (!anyFace(sh)) { g_face.live.store(nullptr, std::memory_order_release); return true; }
    Skel s;
    if (!openSkel(ped, s)) return false;
    auto idx = [&](const char* nm) { return boneIndex(s.obj, nm); };
    float el[3], er[3], hd[3], nk[3];
    if (!worldPos(s.obj, idx("fb_l_eyeball"), el) || !worldPos(s.obj, idx("fb_r_eyeball"), er) || !worldPos(s.obj, idx("skel_head"), hd) ||
        !worldPos(s.obj, idx("skel_neck1"), nk))
        return false;
    auto norm = [](float* v) {
        const float l = vlen(v);
        if (!(l > 1e-6f)) return false;
        v[0] /= l, v[1] /= l, v[2] /= l;
        return true;
    };
    // the head's own directions in the world right now: side (to the left), up, forward
    float side[3] = {el[0] - er[0], el[1] - er[1], el[2] - er[2]}, up[3] = {hd[0] - nk[0], hd[1] - nk[1], hd[2] - nk[2]};
    if (!norm(side)) return false;
    const float du = up[0] * side[0] + up[1] * side[1] + up[2] * side[2];
    for (int i = 0; i < 3; ++i) up[i] -= side[i] * du;
    if (!norm(up)) return false;
    float fwd[3] = {side[1] * up[2] - side[2] * up[1], side[2] * up[0] - side[0] * up[2], side[0] * up[1] - side[1] * up[0]};
    const float em[3] = {(el[0] + er[0]) / 2 - hd[0], (el[1] + er[1]) / 2 - hd[1], (el[2] + er[2]) / 2 - hd[2]};
    if (fwd[0] * em[0] + fwd[1] * em[1] + fwd[2] * em[2] < 0) fwd[0] = -fwd[0], fwd[1] = -fwd[1], fwd[2] = -fwd[2];
    const float* dir[3] = {side, up, fwd};
    FaceSet* live = g_face.live.load();
    FaceSet* S = g_face.fresh();
    S->skel = s.obj, S->slots = s.n;
    auto entry = [&](const char* bone) -> FaceEnt* {
        const int b = idx(bone), slot = slotOf(s, b);
        if (slot < 0) return nullptr;
        for (int i = 0; i < S->n; ++i)
            if (S->e[i].slot == slot) return &S->e[i];
        if (S->n >= 40) return nullptr;
        FaceEnt& e = S->e[S->n++];
        e.slot = slot, e.bone = b;
        if (live && live->skel == S->skel)  // what is known of the game's own values carries over
            for (int i = 0; i < live->n; ++i)
                if (live->e[i].slot == slot && live->e[i].seen) {
                    memcpy(e.lt, live->e[i].lt, 12), memcpy(e.bt, live->e[i].bt, 12), memcpy(e.ls, live->e[i].ls, 12), memcpy(e.bs, live->e[i].bs, 12);
                    e.seen = true;
                }
        return &e;
    };
    for (int c = 0; c < NF; ++c) {
        const float v = std::min(kFace[c].hi, std::max(kFace[c].lo, faceValue(c, sh.face[c])));
        for (int k = 0; k < 2; ++k) {
            if (!kFace[c].bone[k]) continue;
            FaceEnt* e = entry(kFace[c].bone[k]);
            if (!e || v == 0) continue;
            const int kind = kFace[c].kind;
            if (kind == F_ALL) {
                for (float& x : e->s) x *= 1.f + v;
            } else if (kind <= F_FWD) {  // scale along the bone axis closest to the head's side / up / forward
                float q[4];
                if (!worldRot(s.obj, e->bone, q)) continue;
                int best = 0;
                float bd = -1;
                for (int a = 0; a < 3; ++a) {
                    const float ax[3] = {a == 0 ? 1.f : 0.f, a == 1 ? 1.f : 0.f, a == 2 ? 1.f : 0.f};
                    float w[3];
                    qrot(q, ax, w);
                    const float d = std::fabs(w[0] * dir[kind][0] + w[1] * dir[kind][1] + w[2] * dir[kind][2]);
                    if (d > bd) bd = d, best = a;
                }
                e->s[best] *= 1.f + v;
            } else {  // move: the head's direction, turned into the parent bone's space
                float q[4];
                if (!worldRot(s.obj, parentOf(s, e->bone), q)) continue;
                const float* want = dir[kind == F_MBACK ? 2 : kind - F_MSIDE];
                const float sg = (kind == F_MSIDE && k == 1) || kind == F_MBACK ? -1.f : 1.f;
                const float wv[3] = {want[0] * v * sg, want[1] * v * sg, want[2] * v * sg};
                const float qc[4] = {-q[0], -q[1], -q[2], q[3]};
                float lv[3];
                qrot(qc, wv, lv);
                if (!std::isfinite(lv[0] + lv[1] + lv[2])) continue;
                for (int i = 0; i < 3; ++i) e->t[i] += lv[i];
            }
        }
    }
    g_face.live.store(S, std::memory_order_release);
    return true;
}

// ---- bounce -----------------------------------------------------------------------------------
struct BounceEnt { int slot = -1, pslot = -1, grp = 0, side = 0; float bt[3] = {}, lt[3] = {}, x[3] = {}, v[3] = {}; bool seen = false, init = false; };
struct BounceSet { uintptr_t skel = 0; int n = 0, slots = 0; float amt[2] = {}, k = 0, c = 0; int64_t last = 0; BounceEnt e[4]; };
Ring<BounceSet> g_bounce;
constexpr float kBounceMax = 0.05f;  // metres a bone may leave its place
// This pass's swing per spring (left / right breast, left / right butt), in object space: the clothes over them get the
// same push. Written by the bounce and read by the fit in the same pass, on the thread posing the player's skeleton.
// (Plain globals, not thread_local: larp redirects the game's thread-local storage.)
float g_swing[4][3];
std::atomic<uintptr_t> g_swingSkel{0};
void bouncePose(uintptr_t skel) {
    BounceSet* S = g_bounce.live.load(std::memory_order_acquire);
    if (g_swingSkel.load(std::memory_order_relaxed) == skel) g_swingSkel.store(0, std::memory_order_relaxed);
    if (!S || S->skel != skel) return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots) return;
    static double qpf = 0;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    if (qpf == 0) {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        qpf = double(f.QuadPart);
    }
    double dt = S->last ? double(now.QuadPart - S->last) / qpf : 0;
    const bool fresh = dt <= 0 || dt > 0.25;    // first pass, or the game stood still (pause, loading): from rest
    const bool again = !fresh && dt < 0.002;    // a second pass in the same frame: no time passes
    if (!again) S->last = now.QuadPart;
    dt = again ? 0 : std::min(dt, 1.0 / 30);
    const auto upd = reinterpret_cast<UpdateFn>(g_base + kSkelUpdate);
    upd(skel);  // this pose's object-space transforms (the parents' places are read from them)
    bool wrote = false;
    memset(g_swing, 0, sizeof g_swing);
    for (int i = 0; i < S->n; ++i) {
        BounceEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n || e.pslot < 0 || e.pslot >= n) continue;
        float* d = reinterpret_cast<float*>(buf + size_t(e.slot) * 48);
        const float* P = reinterpret_cast<const float*>(buf + size_t(n + 1 + e.pslot) * 48);
        if (!e.seen || d[4] != e.lt[0] || d[5] != e.lt[1] || d[6] != e.lt[2]) e.bt[0] = d[4], e.bt[1] = d[5], e.bt[2] = d[6];
        const float sv[3] = {e.bt[0] * P[8], e.bt[1] * P[9], e.bt[2] * P[10]};
        float r[3];
        qrot(P, sv, r);
        const float pt[3] = {P[4] + r[0], P[5] + r[1], P[6] + r[2]};  // where the animation puts it
        if (!std::isfinite(pt[0] + pt[1] + pt[2])) continue;
        const float dx = e.x[0] - pt[0], dy = e.x[1] - pt[1], dz = e.x[2] - pt[2];
        if (fresh || !e.init || dx * dx + dy * dy + dz * dz > 0.09f) {
            memcpy(e.x, pt, 12);
            e.v[0] = e.v[1] = e.v[2] = 0;
            e.init = true;
        }
        const int steps = again ? 0 : std::max(1, int(std::ceil(dt * 240.0)));
        const float h = steps ? float(dt / steps) : 0.f;
        for (int st = 0; st < steps; ++st)
            for (int a = 0; a < 3; ++a) {
                e.v[a] += (-S->k * (e.x[a] - pt[a]) - S->c * e.v[a]) * h;
                e.x[a] += e.v[a] * h;
            }
        float off[3] = {(e.x[0] - pt[0]) * S->amt[e.grp], (e.x[1] - pt[1]) * S->amt[e.grp], (e.x[2] - pt[2]) * S->amt[e.grp]};
        float len = vlen(off);
        if (!std::isfinite(len)) { e.init = false; continue; }
        if (len > kBounceMax) for (float& o : off) o *= kBounceMax / len;
        memcpy(g_swing[(e.grp * 2 + e.side) & 3], off, 12);
        const float qc[4] = {-P[0], -P[1], -P[2], P[3]};
        float lo[3];
        qrot(qc, off, lo);
        for (int a = 0; a < 3; ++a) lo[a] = std::fabs(P[8 + a]) > 1e-3f ? lo[a] / P[8 + a] : 0.f;
        const float nt[3] = {e.bt[0] + lo[0], e.bt[1] + lo[1], e.bt[2] + lo[2]};
        if (!std::isfinite(nt[0] + nt[1] + nt[2])) continue;
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        memcpy(e.lt, nt, 12);
        e.seen = true;
        wrote = true;
    }
    g_swingSkel.store(skel, std::memory_order_relaxed);
    if (wrote) upd(skel);
}
bool bounceBind(uintptr_t ped, const Shape& sh) {
    if (!anyBounce(sh)) { g_bounce.live.store(nullptr, std::memory_order_release); return true; }
    Skel s;
    if (!openSkel(ped, s)) return false;
    BounceSet* live = g_bounce.live.load();
    BounceSet* S = g_bounce.fresh();
    S->skel = s.obj, S->slots = s.n;
    S->amt[0] = std::min(2.f, std::max(0.f, sh.bounce[0] / 100.f)), S->amt[1] = std::min(2.f, std::max(0.f, sh.bounce[1] / 100.f));
    const float hz = 6.0f - 3.5f * std::min(1.f, std::max(0.f, sh.bounce[2] / 100.f));      // softer: slower
    const float zeta = 0.45f - 0.37f * std::min(1.f, std::max(0.f, sh.bounce[3] / 100.f));  // settling: swings on
    const float w = 6.2831853f * hz;
    S->k = w * w, S->c = 2.f * zeta * w;
    for (int g = 0; g < 2; ++g)
        for (int k = 0; k < 2 && S->amt[g] > 0; ++k) {
            const int b = boneIndex(s.obj, kBounceBone[g][k]);
            const int sl = slotOf(s, b), ps = b >= 0 ? slotOf(s, parentOf(s, b)) : -1;
            if (sl < 0 || ps < 0) continue;
            BounceEnt& e = S->e[S->n++];
            e.slot = sl, e.pslot = ps, e.grp = g, e.side = k;
            if (live && live->skel == S->skel)  // the swing carries over
                for (int i = 0; i < live->n; ++i)
                    if (live->e[i].slot == sl) e = live->e[i], e.grp = g, e.side = k, e.pslot = ps;
        }
    g_bounce.live.store(S, std::memory_order_release);
    return true;
}

// ---- clothes fit ------------------------------------------------------------------------------
struct FitEnt { int slot = -1, grp = 0, pslot = -1, follow = -1; float fw = 0, bt[3] = {}, lt[3] = {}; bool seen = false; };
struct FitSet { uintptr_t skel = 0; int n = 0, slots = 0; float off[NFIT] = {}; FitEnt e[NFB]; };
Ring<FitSet> g_fit;
// Which bounce spring a garment bone lies over (0/1 breasts, 2/3 butt; -1 none), and how much of its swing it takes.
int followOf(const char* name, float& w) {
    const std::string s = name;
    auto has = [&](const char* k) { return s.find(k) != std::string::npos; };
    w = 1.f;
    if (has("gm_bra_l_")) return 0;
    if (has("gm_bra_r_")) return 1;
    if (has("thighbutt")) return has("_l_thighbutt") ? 2 : 3;
    w = 0.6f;
    if (has("spine4_lf") || has("spine5_lf")) return 0;
    if (has("spine4_rf") || has("spine5_rf")) return 1;
    if (has("pelvis_lb") || has("gm_u01_l_thigh01_cb") || has("gm_l01_l_thigh01_cb")) return 2;
    if (has("pelvis_rb") || has("gm_u01_r_thigh01_cb") || has("gm_l01_r_thigh01_cb")) return 3;
    return -1;
}
void fitPose(uintptr_t skel) {
    FitSet* S = g_fit.live.load(std::memory_order_acquire);
    if (!S || S->skel != skel) return;
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || n != S->slots) return;
    const bool swing = g_swingSkel.load(std::memory_order_relaxed) == skel;  // g_swing is of this pass
    bool wrote = false;
    for (int i = 0; i < S->n; ++i) {
        FitEnt& e = S->e[i];
        if (e.slot < 0 || e.slot >= n) continue;
        float jl[3] = {0, 0, 0};  // the swing of the body under this bone, in its parent's space
        if (swing && e.follow >= 0 && e.pslot >= 0 && e.pslot < n) {
            const float* P = reinterpret_cast<const float*>(buf + size_t(n + 1 + e.pslot) * 48);
            const float qc[4] = {-P[0], -P[1], -P[2], P[3]};
            const float wo[3] = {g_swing[e.follow][0] * e.fw, g_swing[e.follow][1] * e.fw, g_swing[e.follow][2] * e.fw};
            qrot(qc, wo, jl);
            for (int a = 0; a < 3; ++a) jl[a] = std::fabs(P[8 + a]) > 1e-3f ? jl[a] / P[8 + a] : 0.f;
            if (!std::isfinite(jl[0] + jl[1] + jl[2])) jl[0] = jl[1] = jl[2] = 0;
        }
        float* d = reinterpret_cast<float*>(buf + size_t(e.slot) * 48);
        if (!e.seen || d[4] != e.lt[0] || d[5] != e.lt[1] || d[6] != e.lt[2]) e.bt[0] = d[4], e.bt[1] = d[5], e.bt[2] = d[6];
        if (e.grp >= kFitAxial) {  // longer along its own line; the arm length is shared by upper arm and forearm
            const float al = vlen(e.bt);
            const float ao = std::max(0.f, S->off[e.grp]) * (e.grp == 7 ? 0.5f : 1.f);
            if (!std::isfinite(al) || al < 0.01f) continue;
            const float k = 1.f + ao / al;
            const float at[3] = {e.bt[0] * k, e.bt[1] * k, e.bt[2] * k};
            d[4] = at[0], d[5] = at[1], d[6] = at[2];
            memcpy(e.lt, at, 12);
            e.seen = wrote = true;
            continue;
        }
        // outward: away from the body bone's own line (its x axis runs along the bone)
        const float len = std::sqrt(e.bt[1] * e.bt[1] + e.bt[2] * e.bt[2]);
        if (!std::isfinite(len)) continue;
        float o = len < 0.01f ? 0.f : S->off[e.grp];
        if (o < -len * 0.8f) o = -len * 0.8f;  // never through the bone
        const float ul = len < 0.01f ? 1.f : len;
        const float nt[3] = {e.bt[0] + jl[0], e.bt[1] + e.bt[1] / ul * o + jl[1], e.bt[2] + e.bt[2] / ul * o + jl[2]};
        d[4] = nt[0], d[5] = nt[1], d[6] = nt[2];
        memcpy(e.lt, nt, 12);
        e.seen = wrote = true;
    }
    if (wrote) reinterpret_cast<UpdateFn>(g_base + kSkelUpdate)(skel);
}
bool fitBind(uintptr_t ped, const Shape& sh) {
    if (!anyFit(sh) && !anyBounce(sh)) { g_fit.live.store(nullptr, std::memory_order_release); return true; }
    Skel s;
    if (!openSkel(ped, s)) return false;
    FitSet* live = g_fit.live.load();
    FitSet* S = g_fit.fresh();
    S->skel = s.obj, S->slots = s.n;
    for (int c = 0; c < NFIT; ++c) S->off[c] = std::min(kFitHi, std::max(kFit[c].lo, sh.fit[c])) * 0.01f;
    for (const FitBone& b : kFitBones) {
        float fw = 0;
        int follow = followOf(b.name, fw);
        if (follow >= 0 && sh.bounce[follow / 2] <= 0) follow = -1;
        if (S->off[b.grp] == 0 && follow < 0) continue;
        const int bi = boneIndex(s.obj, b.name), slot = slotOf(s, bi);
        if (slot < 0) continue;
        int pslot = -1;
        if (follow >= 0 && (pslot = slotOf(s, parentOf(s, bi))) < 0) follow = -1;
        if (S->off[b.grp] == 0 && follow < 0) continue;
        FitEnt& e = S->e[S->n++];
        if (live && live->skel == S->skel)
            for (int i = 0; i < live->n; ++i)
                if (live->e[i].slot == slot) e = live->e[i];
        e.slot = slot, e.grp = b.grp, e.pslot = pslot, e.follow = follow, e.fw = fw;
    }
    g_fit.live.store(S, std::memory_order_release);
    return true;
}

// ---- standing height ----------------------------------------------------------------------------
// The game holds the hips at the rig's own height whatever size the body has, so a bigger body stands on bent knees.
// The root is lifted by the share its legs are longer by, the legs are straightened so the feet stay where they were,
// and the lift goes into the frame the skeleton was posed from and its copies (hair, lashes and cloth are worked out
// from those).
std::atomic<uintptr_t> g_hlSkel{0};
std::atomic<int> g_hlSlot{-1};
std::atomic<float> g_hlOff{0};       // share of the hip height to lift by; 0 = off
int g_hlLeg[2][3] = {{-1, -1, -1}, {-1, -1, -1}};  // thigh, calf, foot slots (written before g_hlSkel)
float g_hlLast[3] = {};
bool g_hlSeen = false;
std::atomic<uintptr_t> g_hlOwner{0}, g_hlMap{0};
hairlift::Book g_hlBook;             // which frames hold a lift, and the next one (hair_lift.h); under g_hlLock
#ifdef KEROSENE_LAB
// Lab builds: what moves the hair, counted (hairLog)
enum { D_PASS, D_LIFTED, D_FRAME, D_COPY, D_GIVEN, D_HAD, D_INPUT, D_MISSED, D_FLIP, D_ALONE, D_DROP, D_SIZE0, D_SIZE1, D_SIZE2, D_SIZE3, D_COUNT };
std::atomic<uint32_t> g_diag[D_COUNT] = {};
std::atomic<float> g_diagMin{1e9f}, g_diagMax{0}, g_diagStep{0};
#define HAIR_COUNT(i) g_diag[i].fetch_add(1, std::memory_order_relaxed)
#else
#define HAIR_COUNT(i) ((void)0)
#endif
std::atomic_flag g_hlLock = ATOMIC_FLAG_INIT;
struct HlLock {
    HlLock() { while (g_hlLock.test_and_set(std::memory_order_acquire)) _mm_pause(); }
    ~HlLock() { g_hlLock.clear(std::memory_order_release); }
};
void sizeWas(int k) { (void)k; HAIR_COUNT(D_SIZE0 + k); }
#ifdef KEROSENE_LAB
void hairCopy(uintptr_t to, bool lifted) {  // lock held: a frame that has the lift in one copy and not in the next is what flickers
    static struct { uintptr_t f; bool on; } s[64] = {};
    static int next = 0;
    for (auto& e : s)
        if (e.f == to) {
            if (e.on != lifted) HAIR_COUNT(D_FLIP);
            e.on = lifted;
            return;
        }
    s[next] = {to, lifted};
    next = (next + 1) % 64;
}
#else
inline void hairCopy(uintptr_t, bool) {}
#endif
inline float* hlFrameZ(uintptr_t frame, uintptr_t map, size_t lim) {  // the root's height in a frame, or null
    if (frame < 0x10000 || map < 0x10000 || (frame & 3)) return nullptr;
    const uint16_t ix = *reinterpret_cast<const uint16_t*>(map);
    if (ix == 0xFFFF || (lim && size_t(ix & 0x7FFF) * 4 + 12 > lim)) return nullptr;
    return reinterpret_cast<float*>(frame + size_t(ix & 0x7FFF) * 4) + 2;
}
// The frame this skeleton was posed from: the pose job holds it in rsi and the bone -> frame map in rdi across the call
// at 0x048AB43B; they're read back by unwinding out of the stub. Nothing unless the caller is exactly that call.
bool hlJobFrame(uintptr_t skel, uintptr_t& frame, uintptr_t& map) {
    const Hook* h = g_sites[H_POSE].h;
    if (!h) return false;
    const uintptr_t stub = reinterpret_cast<uintptr_t>(h->stub);
    CONTEXT c;
    RtlCaptureContext(&c);
    if (!gameCaller(c, stub, stub + sizeof h->stub, g_base, g_base + kImageSize)) return false;
    if (c.Rip != g_base + kPoseJobRet || c.Rbx != skel) return false;
    frame = uintptr_t(c.Rsi);
    map = uintptr_t(c.Rdi);
    return frame > 0x10000 && map > 0x10000 && (frame & 15) == 0;
}
// After the game's pose job: which character's jobs are the player's.
void hlPoseJob(uintptr_t job) {
    if (g_hlOff.load(std::memory_order_relaxed) == 0) return;
    const uintptr_t skel = *reinterpret_cast<const uintptr_t*>(job + 0x30);
    if (!skel || skel != g_hlSkel.load(std::memory_order_acquire)) return;
    g_hlMap.store(*reinterpret_cast<const uintptr_t*>(job + 0x38), std::memory_order_relaxed);
    g_hlOwner.store(*reinterpret_cast<const uintptr_t*>(job + 0x40), std::memory_order_relaxed);
}
// After one of the game's frame copies: a copy of the player's frame carries the lift (the input the movement works
// from never does: lifting that sank the body into the ground).
void hlCopyJob(uintptr_t job) {
    if (g_hlOff.load(std::memory_order_relaxed) == 0) return;
    const uintptr_t owner = *reinterpret_cast<const uintptr_t*>(job + 0x58);
    if (owner < 0x10000 || owner != g_hlOwner.load(std::memory_order_relaxed)) return;
    if (!*reinterpret_cast<const uint8_t*>(job + 0x40)) return;  // another layout: not a plain copy
    const uintptr_t to = *reinterpret_cast<const uintptr_t*>(job + 0x28), from = *reinterpret_cast<const uintptr_t*>(job + 0x30);
    const uintptr_t map = g_hlMap.load(std::memory_order_relaxed);
    const size_t lim = *reinterpret_cast<const uint32_t*>(job + 0x50);
    float* zt = hlFrameZ(to, map, lim);
    const float* zf = hlFrameZ(from, map, lim);
    if (!zt || !zf || lim < 16) return;
    // the game's memory is read and written outside the lock: a fault there must not leave it taken
    const float vt = *zt, vf = *zf;
    float put = vt;
    hairlift::Copy was;
    {
        HlLock lk;
        was = g_hlBook.copy(from, to, vf, vt, &put);
        if (was == hairlift::Copy::Given || was == hairlift::Copy::Had) hairCopy(to, true);
        if (was == hairlift::Copy::None) hairCopy(to, false);
    }
    if (memcmp(&put, &vt, 4) != 0) *zt = put;
    HAIR_COUNT(D_COPY);
    if (was == hairlift::Copy::Input) HAIR_COUNT(D_INPUT);
    if (was == hairlift::Copy::Given) HAIR_COUNT(D_GIVEN);
    if (was == hairlift::Copy::Had) HAIR_COUNT(D_HAD);
    if (was == hairlift::Copy::Other) HAIR_COUNT(D_MISSED);
}
void hipPose(uintptr_t skel) {
    const float off = g_hlOff.load(std::memory_order_relaxed);
    const int slot = g_hlSlot.load(std::memory_order_relaxed);
    if (off == 0 || slot < 0 || skel != g_hlSkel.load(std::memory_order_acquire)) return;
    float after = 0;  // the next pass's lift: its copies are made before its pose
    struct Out { float& v; ~Out() { HlLock lk; g_hlBook.now(v); } } out{after};
    const uintptr_t buf = *reinterpret_cast<uintptr_t*>(skel);
    const int n = *reinterpret_cast<int32_t*>(skel + 0x1D8);
    if (!buf || slot >= n) return;
    for (auto& lg : g_hlLeg)
        for (int sl : lg)
            if (sl < 0 || sl >= n) return;
    const auto L = [&](int sl) { return reinterpret_cast<float*>(buf + size_t(sl) * 48); };
    const auto G = [&](int sl) { return reinterpret_cast<float*>(buf + size_t(n + 1 + sl) * 48); };
    const auto upd = reinterpret_cast<UpdateFn>(g_base + kSkelUpdate);
    float* d = L(slot);
    uintptr_t frame = 0, fmap = 0;
    float* fz = nullptr;
    hairlift::Book::Pose p;
    float now = 0;
    if (hlJobFrame(skel, frame, fmap)) fz = hlFrameZ(frame, fmap, 0);
    const float at[3] = {d[4], d[5], d[6]}, v = fz ? *fz : 0.f;  // (the game's memory: outside the lock)
    {
        HlLock lk;
        now = g_hlBook.now();
        if (fz) p = g_hlBook.pose(frame, v);
        else p.lift = hairlift::applied(now);
    }
    if (!fz && g_hlSeen && at[0] == g_hlLast[0] && at[1] == g_hlLast[1] && at[2] == g_hlLast[2]) {
        after = now;
        return;  // still our own pose: the game hasn't written a new one
    }
    if (!(p.pre > 0 && std::fabs(at[2] - v) < 1e-4f)) p.pre = 0;
    const float pre = p.pre;
    if (pre > 0) {  // posed from a frame we lifted already: out first
        d[6] -= pre;
        upd(skel);
    }
    const float base[3] = {d[4], d[5], d[6]};
    // before: where the feet are (they stay there), and how high the hips stand over the lower foot
    float F[2][3], Qf[2][4], T0[2][3];
    for (int k = 0; k < 2; ++k) {
        memcpy(F[k], G(g_hlLeg[k][2]) + 4, 12);
        memcpy(Qf[k], G(g_hlLeg[k][2]), 16);
        memcpy(T0[k], G(g_hlLeg[k][0]) + 4, 12);
    }
    const float hip = std::min(T0[0][2], T0[1][2]) - std::min(F[0][2], F[1][2]);
    // only a body standing on its legs is lifted (seated, in a car, lying or swimming the hips are where they belong),
    // and never further than both legs reach
    float cap = 1e9f, legs = 0;
    for (int k = 0; k < 2; ++k) {
        const float* K = G(g_hlLeg[k][1]) + 4;
        const float a[3] = {K[0] - T0[k][0], K[1] - T0[k][1], K[2] - T0[k][2]}, b[3] = {F[k][0] - K[0], F[k][1] - K[1], F[k][2] - K[2]};
        const float reach = (vlen(a) + vlen(b)) * 0.995f;
        const float dx = F[k][0] - T0[k][0], dy = F[k][1] - T0[k][1], dz = T0[k][2] - F[k][2];
        const float room = reach * reach - dx * dx - dy * dy;
        cap = std::min(cap, room > 0 ? std::sqrt(room) - dz : 0.f);
        legs = std::max(legs, reach);
    }
    if (!(legs > 0.05f)) return;
    const float up = std::min(1.f, std::max(0.f, (hip * (1.f + off) / legs - 0.62f) / 0.14f));  // 0 seated .. 1 standing
    after = hairlift::next(now, std::min(off * hip * up * up * (3 - 2 * up), cap));
    const float lift = p.lift;  // what this frame's copies have: hair and clothes stay with the body (0.15.5)
    HAIR_COUNT(D_PASS);
    if (!p.copied) HAIR_COUNT(D_ALONE);
    if (lift <= 0) {
        if (now > 0) HAIR_COUNT(D_DROP);
        g_hlSeen = false;
        return;
    }
    d[6] = base[2] + lift;
    if (fz && std::fabs(*fz - (base[2] + pre)) < 1e-4f) {
        *fz = d[6];
        HlLock lk;
        g_hlBook.lifted(frame, d[6], lift);
        HAIR_COUNT(D_FRAME);
    }
#ifdef KEROSENE_LAB
    HAIR_COUNT(D_LIFTED);
    if (lift < g_diagMin.load()) g_diagMin.store(lift);
    if (lift > g_diagMax.load()) g_diagMax.store(lift);
    if (std::fabs(after - lift) > g_diagStep.load()) g_diagStep.store(std::fabs(after - lift));
#endif
    g_hlLast[0] = d[4], g_hlLast[1] = d[5], g_hlLast[2] = d[6];
    g_hlSeen = true;
    upd(skel);
    // the legs: two-bone reach back to where each foot was
    for (int k = 0; k < 2; ++k) {
        const int st = g_hlLeg[k][0], sc = g_hlLeg[k][1], sf = g_hlLeg[k][2];
        float T[3], K[3], E[3], Qt[4], Qc[4];
        memcpy(T, G(st) + 4, 12), memcpy(K, G(sc) + 4, 12), memcpy(E, G(sf) + 4, 12);
        memcpy(Qt, G(st), 16), memcpy(Qc, G(sc), 16);
        const float a[3] = {K[0] - T[0], K[1] - T[1], K[2] - T[2]}, b[3] = {E[0] - K[0], E[1] - K[1], E[2] - K[2]};
        const float tf[3] = {F[k][0] - T[0], F[k][1] - T[1], F[k][2] - T[2]};
        const float l1 = vlen(a), l2 = vlen(b);
        float dist = vlen(tf);
        if (l1 < 1e-3f || l2 < 1e-3f || dist < 1e-3f) continue;
        const float reach = (l1 + l2) * 0.998f;
        const float dir[3] = {tf[0] / dist, tf[1] / dist, tf[2] / dist};
        if (dist > reach) dist = reach;
        const float ad = a[0] * dir[0] + a[1] * dir[1] + a[2] * dir[2];
        float pole[3] = {a[0] - dir[0] * ad, a[1] - dir[1] * ad, a[2] - dir[2] * ad};  // the knee stays on its side
        float pl = vlen(pole);
        if (pl < 1e-4f) {
            const float bd = b[0] * dir[0] + b[1] * dir[1] + b[2] * dir[2];
            pole[0] = -(b[0] - dir[0] * bd), pole[1] = -(b[1] - dir[1] * bd), pole[2] = -(b[2] - dir[2] * bd);
            pl = vlen(pole);
            if (pl < 1e-5f) continue;
        }
        const float x = (l1 * l1 - l2 * l2 + dist * dist) / (2 * dist);
        const float y = std::sqrt(std::max(0.f, l1 * l1 - x * x));
        const float nk[3] = {dir[0] * x + pole[0] / pl * y, dir[1] * x + pole[1] / pl * y, dir[2] * x + pole[2] / pl * y};
        const float nf[3] = {dir[0] * dist - nk[0], dir[1] * dist - nk[1], dir[2] * dist - nk[2]};
        float r1[4], r2[4], b1[3], nQt[4], nQc[4], t[4];
        arc(a, nk, r1);
        qrot(r1, b, b1);
        arc(b1, nf, r2);
        qmul(r1, Qt, nQt);
        qmul(r1, Qc, t);
        qmul(r2, t, nQc);
        float* lt = L(st);
        float* lc = L(sc);
        float* lf = L(sf);
        float qp[4], inv[4], o[4];
        const float ltc[4] = {-lt[0], -lt[1], -lt[2], lt[3]};
        qmul(Qt, ltc, qp);  // the thigh's parent, in object space
        inv[0] = -qp[0], inv[1] = -qp[1], inv[2] = -qp[2], inv[3] = qp[3];
        qmul(inv, nQt, o);
        if (!std::isfinite(o[0] + o[1] + o[2] + o[3])) continue;
        float oc[4], of[4];
        inv[0] = -nQt[0], inv[1] = -nQt[1], inv[2] = -nQt[2], inv[3] = nQt[3];
        qmul(inv, nQc, oc);
        inv[0] = -nQc[0], inv[1] = -nQc[1], inv[2] = -nQc[2], inv[3] = nQc[3];
        qmul(inv, Qf[k], of);
        if (!std::isfinite(oc[0] + oc[1] + oc[2] + oc[3] + of[0] + of[1] + of[2] + of[3])) continue;
        memcpy(lt, o, 16), memcpy(lc, oc, 16), memcpy(lf, of, 16);
    }
    upd(skel);
}
// "" or why not.
std::string hipBind(uintptr_t ped, float off) {
    if (off == 0) {
        g_hlOff.store(0);
        return "";
    }
    Skel s;
    if (!openSkel(ped, s)) return "no skeleton";
    const int slot = slotOf(s, boneIndex(s.obj, "skel_root"));
    const char* names[2][3] = {{"skel_l_thigh", "skel_l_calf", "skel_l_foot"}, {"skel_r_thigh", "skel_r_calf", "skel_r_foot"}};
    int leg[2][3];
    for (int k = 0; k < 2; ++k)
        for (int j = 0; j < 3; ++j)
            if ((leg[k][j] = slotOf(s, boneIndex(s.obj, names[k][j]))) < 0) return std::string("no bone ") + names[k][j];
    if (slot < 0) return "no root bone";
    if (g_hlSkel.load() != s.obj || g_hlSlot.load() != slot) {
        g_hlOff.store(0);
        g_hlSkel.store(0);
        g_hlOwner.store(0);
        {
            HlLock lk;
            g_hlBook.clear();
        }
        g_hlSeen = false;
        memcpy(g_hlLeg, leg, sizeof leg);
        g_hlSlot.store(slot);
        g_hlSkel.store(s.obj, std::memory_order_release);
    }
    g_hlOff.store(std::min(0.45f, std::max(0.f, off)));
    return "";
}

// ---- the callbacks the stubs call --------------------------------------------------------------
std::atomic<int> g_poseFault{0};  // 1: a fault inside the pose callback switched the pose features off
void poseCallback(uintptr_t skel) {
    __try {
        hipPose(skel);
        facePose(skel);
        bouncePose(skel);
        fitPose(skel);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_face.live.store(nullptr);
        g_bounce.live.store(nullptr);
        g_fit.live.store(nullptr);
        g_hlOff.store(0);
        g_poseFault.store(1);
    }
}
void copyJobCallback(uintptr_t job) {
    __try {
        hlCopyJob(job);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_hlOff.store(0);
        g_poseFault.store(1);
    }
}
void poseJobCallback(uintptr_t job) {
    __try {
        hlPoseJob(job);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_hlOff.store(0);
        g_poseFault.store(1);
    }
}
#endif  // _WIN32 && _MSC_VER

// ============================================================================================
//  Applying: UI fiber, every frame
// ============================================================================================
uintptr_t g_ped = 0;            // the ped the values were last written to
int g_pedWho = -1;
bodyhold::Held g_held;          // the body controls we wrote, and which are left to the game (body_hold.h)
bodyhold::Again g_again;        // when everything set is written once more (0.15.5, #415)
Ped g_pedRef;                   // g_ped as the script knows it: a load can put a new ped at the same address
bool g_sizeWritten = false;
bool g_poseOk = false;          // the pose hook is in place and the callbacks attached
int g_poseTries = 0;
double g_poseRetryAt = 0;
bool g_hipJobs = false;         // the two job hooks for standing height
double g_nextBind = 0;
uintptr_t g_boundSkel = 0;
int g_bindTries = 0;            // binds that failed on this skeleton (not all there yet)
constexpr int kBindTries = 20;
int g_boundSlots = 0;
bool g_said = false;
bool g_baseRead = false;        // this character's own body was read on this ped
double g_heldSaid = -100;       // another mod sets the body too: said at most every 10 s

// The values each control should have for this character: base + the slider (more / less), clamped.
void wanted(const Shape& sh, const std::vector<std::pair<uint32_t, bool>>& present, std::map<uint32_t, float>& out) {
    out.clear();
    auto has = [&](uint32_t id) {
        for (auto& p : present) if (p.first == id) return true;
        return false;
    };
    auto baseOf = [&](uint32_t id) { auto it = sh.base.find(id); return it != sh.base.end() ? it->second : 0.f; };
    for (int i = 0; i < NC; ++i) {
        const Control& c = kControls[i];
        if (!has(c.more) || sh.body[i] == 0) continue;
        const float s = sh.body[i] / 100.f;
        const bool pair = c.less && has(c.less);
        out[c.more] = std::min(kCtlMax, std::max(kCtlMin, baseOf(c.more) + (pair ? std::max(s, 0.f) : s)));
        if (pair) out[c.less] = std::min(kCtlMax, std::max(kCtlMin, baseOf(c.less) + std::max(-s, 0.f)));
    }
}

#if defined(_WIN32) && defined(_MSC_VER)
std::vector<Dof> g_dofs;
uint64_t pedObject() { return metaped::pedObject(game::me()); }

// The character played now (JASON, LUCIA), or -1 for anyone else (a model from Peds, no ped).
// Which story character a ped is. VI_GET_PERSCHAR_CHARACTER_HASH answers 0 for the live ped in most of the game (it
// wants the persistent record), so, as game.cpp does, Jason's and Lucia's records are also asked which ped is theirs.
int whoOf(const Ped& p) {
    const uint32_t ch = uint32_t(PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(p));
    if (ch == kJasonHash) return JASON;
    if (ch == kLuciaHash) return LUCIA;
    for (int w : {JASON, LUCIA}) {
        const Entity pc = PERSCHAR::_CREATE_PERSISTENT_CHARACTER(w == JASON ? kJasonHash : kLuciaHash);
        if (pc.valid() && PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc) == p) return w;
    }
    return -1;
}
// The answer is kept for the same ped (a switch between Jason and Lucia is another ped) and asked again every 2 s.
Ped g_whoPed;
int g_whoCached = -1;
uint64_t g_whoAt = 0;
int playedWho() {
    if (game::transformed()) return -1;
    const Ped me = game::me();
    if (!game::exists(me)) return -1;
    const uint64_t t = GetTickCount64();
    if (me == g_whoPed && t - g_whoAt < 2000) return g_whoCached;
    const int who = whoOf(me);
    if (who != g_whoCached || me != g_whoPed)
        util::log("bodyshape: the ped played is %s", who == JASON ? "Jason" : who == LUCIA ? "Lucia" : "not Jason or Lucia");
    g_whoPed = me, g_whoCached = who, g_whoAt = t;
    return who;
}

bool ours(uint32_t id) {
    for (const Control& c : kControls)
        if (c.more == id || (c.less && c.less == id)) return true;
    return false;
}
void readBase(uintptr_t store, Shape& sh, int who) {
    dofsOf(store, g_dofs);
    int added = 0;
    for (const Dof& d : g_dofs)
        if (d.has && ours(d.id) && !sh.base.count(d.id)) {
            float own = d.value;
            undo::bodyOwn(game::me(), d.id, &own);  // an addon's value on it now isn't the character's: this is saved
            sh.base[d.id] = std::min(kCtlMax, std::max(kCtlMin, own));
            ++added;
        }
    if (added) {
        util::log("bodyshape: %s's own body read: %d control values kept as the base", whoName(who), added);
        touch();
    }
}

// Whose code runs when the game's body setter is called: its first jumps followed to a module's file name, without .asi.
std::string setterOwner() {
    uintptr_t at = g_base + kSetParam;
    for (int hop = 0; hop < 6; ++hop) {
        uint8_t b[14] = {};
        int32_t rel = 0;
        uintptr_t to = 0;
        if (!peek(at, b, sizeof b)) break;
        if (b[0] == 0xE9) {
            memcpy(&rel, b + 1, 4);
            to = at + 5 + rel;
        } else if (b[0] == 0xFF && b[1] == 0x25) {
            memcpy(&rel, b + 2, 4);
            if (!rd(at + 6 + rel, to)) break;
        } else if (b[0] == 0x48 && b[1] == 0xB8 && b[10] == 0xFF && b[11] == 0xE0) {
            memcpy(&to, b + 2, 8);
        } else {
            break;
        }
        at = to;
        HMODULE mod = nullptr;
        if (inImage(at) || !GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                               reinterpret_cast<LPCWSTR>(at), &mod))
            continue;  // a stub on the way
        char path[MAX_PATH] = {};
        if (!GetModuleFileNameA(mod, path, MAX_PATH - 1)) break;
        std::string name = path;
        name = name.substr(name.find_last_of("\\/") + 1);
        name = name.substr(0, name.rfind('.'));
        return util::lower(name) == "vicehook" ? std::string() : name;
    }
    return std::string();
}

bool setterHooked() { return !sigOk(kCoreSigs[1]); }
void sayHeld(size_t values, double now) {
    if (now - g_heldSaid < 10.0) return;
    g_heldSaid = now;
    std::string who = setterOwner();
    if (who.empty()) who = i18n::tr("another mod");
    util::log("bodyshape: %d values were replaced, by %s, which has the game's body setter: left to it", int(values), who.c_str());
    util::notify("Body Shape: %s sets this body, so only the size changes. Turn that mod off to use the sliders and presets", who.c_str());
}

#ifdef KEROSENE_LAB
std::map<uint32_t, int> g_diagPut;  // corrections of each control
int g_diagAgain = 0;
// Lab builds, every 5 s while the body is shaped: everything of Kerosene's that could move the hair, and every piece that
// came or went meanwhile. 400 lines at most.
void hairLog(uintptr_t ped, const Shape& sh, double now) {
    static double at = 0, look = 0;
    static int lines = 0;
    static std::map<uint32_t, uint64_t> had;
    if (lines >= 400) return;
    if (now >= look) {
        look = now + 0.1;
        std::vector<metaped::Component> c;
        if (metaped::look(game::me(), &c, nullptr) && !c.empty()) {
            std::map<uint32_t, uint64_t> has;
            for (const auto& x : c) has[x.cat] = x.def;
            std::string s;
            int n = 0;
            for (const auto& x : has)
                if (auto f = had.find(x.first); !had.empty() && (f == had.end() || f->second != x.second) && ++n < 12)
                    s += util::fmt(" +%s:%08X", metaped::name(x.first).c_str(), uint32_t(x.second));
            for (const auto& x : had)
                if (!has.count(x.first) && ++n < 12) s += util::fmt(" -%s", metaped::name(x.first).c_str());
            if (n) ++lines, util::log("hair [lab]: %d pieces changed:%s", n, s.c_str());
            had = has;
        }
    }
    if (now < at) return;
    const bool first = at == 0;
    at = now + 5.0;
    uint32_t d[D_COUNT];
    for (int i = 0; i < D_COUNT; ++i) d[i] = g_diag[i].exchange(0);
    const float lo = g_diagMin.exchange(1e9f), hi = g_diagMax.exchange(0), step = g_diagStep.exchange(0);
    std::string puts;
    for (const auto& p : g_diagPut) puts += util::fmt(" %08X:%d", p.first, p.second);
    g_diagPut.clear();
    const int again = g_diagAgain;
    g_diagAgain = 0;
    if (first) return;
    ++lines;
    util::log("hair [lab]: 5 s: stand %d size %.0f%% (now %.3f) bounce %.0f/%.0f | lift %.1f-%.1f mm, step %.1f mm, %u passes, %u lifted, %u in their frame, %u dropped | "
              "copies %u: given %u, had %u, input %u, missed %u, FLIPS %u | without copies %u | size put back %u/%u/%u/%u | written again %d | controls set back:%s",
              sh.stand ? 1 : 0, sh.size, sizeNow(ped), sh.bounce[0], sh.bounce[1], lo > 1e8f ? 0.f : lo * 1000, hi * 1000, step * 1000, d[D_PASS], d[D_LIFTED], d[D_FRAME],
              d[D_DROP], d[D_COPY], d[D_GIVEN], d[D_HAD], d[D_INPUT], d[D_MISSED], d[D_FLIP], d[D_ALONE], d[D_SIZE0], d[D_SIZE1], d[D_SIZE2], d[D_SIZE3], again,
              puts.empty() ? " none" : puts.c_str());
}
#endif

// Every frame while there's something to hold: the body controls, put back when the game resets them.
void applyBody(uintptr_t ped, const Shape& sh, double now) {
    const uintptr_t store = storeOf(ped);
    if (!store || !storeLive(store)) return;  // not live: the setter would do nothing (0.15.5, #415)
    dofsOf(store, g_dofs);
    std::vector<std::pair<uint32_t, bool>> present;
    present.reserve(g_dofs.size());
    for (const Dof& d : g_dofs) present.emplace_back(d.id, d.has);
    std::map<uint32_t, float> want;
    wanted(sh, present, want);
    const bodyhold::Pass pass = g_held.frame(
        want, now,
        [](uint32_t id, float* v) {
            for (const Dof& x : g_dofs)
                if (x.id == id) { *v = x.value; return x.has ? 1 : 0; }
            return -1;
        },
        [store](uint32_t id, float v) { return guardedSet(store, id, v); },
        [&sh](uint32_t id, float* v) {
            const auto b = sh.base.find(id);
            if (b == sh.base.end()) return false;
            *v = b->second;
            return true;
        });
    const std::vector<std::pair<uint32_t, float>>& put = pass.put;
#ifdef KEROSENE_LAB
    for (const auto& w : put) ++g_diagPut[w.first];
#endif
    const size_t lost = pass.lost;
    static int s_told = 0;  // a trial after a load can say it again: at most 40 lines a session
    for (uint32_t id : pass.left)
        if (s_told < 40) ++s_told, util::log("bodyshape: the game keeps setting control %08X back: left to the game", id);
    const bool hooked = (lost >= 6 || put.size() >= 6) && setterHooked();
    if (hooked && lost >= 6) return sayHeld(lost, now);
    if (!hooked || put.size() < 6) return;
    // Read straight back: when most aren't what was just written, another mod sits in the game's setter and puts its own body
    // in (Heavy Weight). Writing them again every frame can't win, so they're left to it, and you're told why.
    dofsOf(store, g_dofs);
    size_t other = 0;
    for (const auto& w : put)
        for (const Dof& d : g_dofs)
            if (d.id == w.first) other += std::fabs(d.value - w.second) > 0.01f;
    if (other * 2 <= put.size()) return;
    g_held.leave(want);
    sayHeld(other, now);
}

// What the ped is made of, as one number: its value store, its skeleton and its pieces. A load, a switch or other clothes
// change it. Not hair, nails and make-up (0.15.5): writing the body again moves every control a hair, three times.
uint64_t madeOf(uintptr_t ped) {
    uint64_t h = 1469598103934665603ull;
    const auto add = [&h](uint64_t v) { h = (h ^ v) * 1099511628211ull; };
    add(storeOf(ped));
    Skel s;
    if (openSkel(ped, s)) add(s.obj), add(uint64_t(s.n));
    std::vector<metaped::Component> pieces;
    if (metaped::look(game::me(), &pieces, nullptr))
        for (const metaped::Component& c : pieces)
            if (!metaped::hair(c.cat) && !metaped::facePiece(c.cat)) add(c.cat), add(c.def);
    return h;
}
// Twice a second while something is set: true when it should all be written once more (body_hold.h, Again).
bool writeAgain(uintptr_t ped, double now) {
    if (!g_again.look(now)) return false;
    if (!g_again.due(now, CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS(), madeOf(ped))) return false;
    g_held.again(g_again.load());
#ifdef KEROSENE_LAB
    ++g_diagAgain;
#endif
    static int s_told = 0;
    if (s_told < 9) ++s_told, util::log("bodyshape: what's set is written again (%s)", g_again.load() ? "a load or a character switch" : "other clothes");
    return true;
}

// The pose features (face, bounce, fit, standing): bound again when a value changed, and once a second if the
// skeleton changed (a load, a model change, other clothes).
void applyPose(uintptr_t ped, const Shape& sh, double now, bool changed) {
    const float own = sh.own > 0 ? sh.own : 1.f;
    const float onPed = sizeNow(ped);
    const float hipShare = sh.stand && onPed > 0 ? std::max(0.f, onPed / own - 1.f) : 0.f;
    const bool need = anyFace(sh) || anyBounce(sh) || anyFit(sh) || hipShare >= 0.01f;
    if (!need) {
        if (g_face.live.load() || g_bounce.live.load() || g_fit.live.load() || g_hlOff.load() != 0) {
            g_face.live.store(nullptr);
            g_bounce.live.store(nullptr);
            g_fit.live.store(nullptr);
            g_hlOff.store(0);
        }
        return;
    }
    if (!g_poseWhy.empty() || g_poseFault.load()) return;
    if (!g_poseOk) {
        // a game thread can be inside the routine's first bytes at that moment: tried again a few times, 5 s apart
        if (now < g_poseRetryAt) return;
        const std::string why = installHook(H_POSE);
        if (!why.empty()) {
            if (++g_poseTries < 4 && why.find("stayed inside") != std::string::npos) {
                g_poseRetryAt = now + 5.0;
                util::log("bodyshape: pose hook not in place yet (%s): trying again in 5 s", why.c_str());
                return;
            }
            g_poseWhy = why;
            util::log("bodyshape: face, fit, bounce and standing can't run: %s", why.c_str());
            util::toast("Body Shape: face, fit and bounce aren't available: %s", i18n::tr(why).c_str());
            return;
        }
        attach(H_POSE, &poseCallback);
        g_poseOk = true;
    }
    if (hipShare >= 0.01f && !g_hipJobs) {
        g_hipJobs = true;  // tried once
        std::string why = installHook(H_COPY);
        if (why.empty()) why = installHook(H_POSEJOB);
        if (why.empty()) {
            attach(H_COPY, &copyJobCallback);
            attach(H_POSEJOB, &poseJobCallback);
        } else
            util::log("bodyshape: standing height: hair and lashes may not follow a taller body: %s", why.c_str());
    }
    bool again = changed;
    if (now >= g_nextBind) {
        g_nextBind = now + 1.0;
        Skel s;
        if (openSkel(ped, s) && (s.obj != g_boundSkel || s.n != g_boundSlots)) {
            g_boundSkel = s.obj, g_boundSlots = s.n;
            g_bindTries = 0;
            again = true;
        } else if (g_bindTries > 0 && g_bindTries < kBindTries) {  // it wasn't all there at the last bind (0.15.5, #452)
            again = true;
        }
        if (std::fabs(g_hlOff.load() - std::min(0.45f, hipShare)) > 0.002f) again = true;
    }
    if (!again) return;
    // a drag moves a slider every frame: bind at most every 100 ms (the ring's set a pose thread still reads is safe)
    static double lastBind = -1;
    if (now - lastBind < 0.1) { g_faceDirty = true; return; }  // not g_bodyDirty: no body slider moved
    lastBind = now;
    const bool face = faceBind(ped, sh), bounce = bounceBind(ped, sh), fit = fitBind(ped, sh);  // all three, whatever one says
    const bool ok = face && bounce && fit;
    const bool hip = hipBind(ped, hipShare >= 0.01f ? hipShare : 0.f).empty();
    g_bindTries = ok && hip ? 0 : g_bindTries + 1;
    if (!ok && !g_said) {
        g_said = true;
        util::log("bodyshape: this body has no skeleton to shape yet (loading?): tried again in a second");
    }
}
#endif

}  // namespace

// ============================================================================================
//  Public
// ============================================================================================
bool supported(std::string* why) {
#if defined(_WIN32) && defined(_MSC_VER)
    const bool ok = check();
    if (!ok && why) *why = g_why;
    return ok;
#else
    if (g_simOn) return true;
    if (why) *why = "needs game build 1.0.2.1";
    return false;
#endif
}
bool poseHookFirst() {
#if defined(_WIN32) && defined(_MSC_VER)
    static double s_again = 0;  // each try holds every thread of the game for a moment: not each frame
    if (util::now() < s_again) return false;
    if (!check() || !g_poseWhy.empty()) return true;
    const std::string why = installHook(H_POSE);
    if (why.find("stayed inside") == std::string::npos) return true;
    s_again = util::now() + 1.0;
    util::log("bodyshape: pose hook not in place yet (%s): no bone is changed until it is", why.c_str());
    return false;
#else
    return true;
#endif
}
bool holdsControl(Ped ped, uint32_t control) {
#if defined(_WIN32) && defined(_MSC_VER)
    if (!(ped == game::me())) return false;
    load();
    if (!check() || g_coreFault.load()) return false;
    for (int i = 0; i < NC; ++i) {
        const Control& c = kControls[i];
        if (c.more != control && (!c.less || c.less != control)) continue;
        if ((g_held.written.count(c.more) || g_held.written.count(c.less)) && g_ped == uintptr_t(pedObject())) return true;
        const int who = playedWho();
        return who >= 0 && g_s[who].body[i] != 0;
    }
#else
    (void)ped, (void)control;
#endif
    return false;
}
bool holdsBone(Ped ped, int tag) {
#if defined(_WIN32) && defined(_MSC_VER)
    if (!(ped == game::me())) return false;
    load();
    if (!check() || !g_poseWhy.empty() || g_poseFault.load()) return false;
    const int who = playedWho();
    if (who < 0) return false;
    const Shape& sh = g_s[who];
    for (int i = 0; i < NF; ++i)
        for (const char* bone : kFace[i].bone)
            if (sh.face[i] != 0 && bone && boneTag(bone) == tag) return true;
    for (int i = 0; i < 2; ++i)
        for (const char* bone : kBounceBone[i])
            if (sh.bounce[i] > 0 && boneTag(bone) == tag) return true;
    if (anyFit(sh) || anyBounce(sh))
        for (const FitBone& b : kFitBones) {
            if (boneTag(b.name) != tag) continue;
            float share = 0;
            const int follow = followOf(b.name, share);
            if (sh.fit[b.grp] != 0 || (follow >= 0 && sh.bounce[follow / 2] > 0)) return true;
        }
    if (g_hlOff.load() != 0)
        for (const char* bone : {"skel_root", "skel_l_thigh", "skel_l_calf", "skel_l_foot", "skel_r_thigh", "skel_r_calf", "skel_r_foot"})
            if (boneTag(bone) == tag) return true;
#else
    (void)ped, (void)tag;
#endif
    return false;
}
void simSet(bool on, int who) {
    g_simOn = on;
    g_simWho = who == JASON ? JASON : LUCIA;
}

void tick(double now) {
    load();
    if (g_dirtySave && now >= g_saveAt) {
        g_dirtySave = false;
        save();
    }
#if defined(_WIN32) && defined(_MSC_VER)
    if (!check()) return;
    if (g_coreFault.load()) {
        static bool told = false;
        if (!told) {
            told = true;
            util::log("bodyshape: a game call faulted: Body Shape is off until you restart");
            util::toast("Body Shape: a game call failed; it's off until you restart (ViceHook.log)");
        }
        return;
    }
    if (g_poseFault.load() == 1) {
        g_poseFault.store(2);
        util::log("bodyshape: a fault inside the game's pose: face, fit, bounce and standing are off until you restart");
        util::toast("Body Shape: face, fit and bounce switched off after a fault (ViceHook.log)");
    }
    // One of our pages is open: who is played is followed even with nothing set, so a page opened before the character
    // was there doesn't stay on "Not Available".
    bool ours = false;
    if (g_root >= 0 && ui::isOpen()) {
        const int m = ui::currentMenu();
        ours = m == g_root || m == g_presetMenu || m == g_faceMenu || m == g_fitMenu || m == g_bounceMenu;
        for (int g : g_groupMenu) ours = ours || m == g;
        for (int g : g_faceSect) ours = ours || m == g;
    }
    // The character the open page shows. Only this function sets it: g_who also moves when a row's text is drawn, or when
    // the search index or Key Bindings builds one of these pages.
    static int shown = -2;  // -2: none of our pages is open
    if (!ours) shown = -2;
    // Nothing set for either character and nothing of ours on the game: nothing to do (not even asking who is played).
    if (!ours && !anyActive(g_s[0]) && !anyActive(g_s[1]) && g_held.written.empty() && !g_sizeWritten && !g_face.live.load() && !g_bounce.live.load() &&
        !g_fit.live.load() && g_hlOff.load() == 0)
        return;
    const int who = playedWho();
    const bool alone = who >= 0 && leftAlone();
    g_who = alone ? -1 : who;
    if (ours && g_who != shown) {  // also once as a page of ours opens
        shown = g_who;
        ui::refresh();
    }
    if (who < 0) {  // another model: its skeleton isn't shaped
        if (g_face.live.load() || g_bounce.live.load() || g_fit.live.load()) {
            g_face.live.store(nullptr);
            g_bounce.live.store(nullptr);
            g_fit.live.store(nullptr);
        }
        g_hlOff.store(0);
        return;
    }
    // 0.15.5 (#494): left alone: as if nothing were set, which gives the character's own body and size back
    static Shape none;
    static bool was = false;
    if (alone) none = Shape{}, none.base = g_s[who].base, none.own = g_s[who].own;
    if (alone != was) was = alone, g_bodyDirty = true;  // the face and the bones are bound again afterwards
    Shape& sh = alone ? none : g_s[who];
    const uintptr_t ped = uintptr_t(pedObject());
    if (!ped) return;
    const Ped me = game::me();
    if (ped != g_ped || who != g_pedWho || !(me == g_pedRef)) {
        const bool same = ped == g_ped && me == g_pedRef;  // 0.15.5: not a new ped where the last one was
        // Jason and Lucia can share one ped: what was written for the one played before goes back to that one's own
        if (same && g_pedWho >= 0 && !g_held.written.empty()) {
            const uintptr_t store = storeOf(ped);
            for (const auto& w : g_held.written) {
                auto b = g_s[g_pedWho].base.find(w.first);
                if (store && b != g_s[g_pedWho].base.end()) guardedSet(store, w.first, b->second);
            }
        }
        if (same && g_pedWho >= 0 && g_sizeWritten && g_s[g_pedWho].own > 0) sizeSet(ped, g_s[g_pedWho].own - 1.f);
        g_held.clear();
        g_again.reset();
        g_sizeWritten = false;
        g_ped = ped, g_pedWho = who, g_pedRef = me;
        g_boundSkel = 0;
        g_bindTries = 0;
        if (!same) g_hlSkel.store(0);  // a skeleton where the last one was: standing height starts afresh on it (0.15.5, #452)
        g_bodyDirty = true;
        g_baseRead = false;
    }
    // the character's own size and body, read the first time something is set, before anything of ours is on them
    // (kept in bodyshape.ini, so later starts and an Insert reload use the same)
    if (sh.own <= 0 && anyActive(sh)) {
        const float s = sizeNow(ped);
        if (s > 0.8f && s < 1.25f) {
            sh.own = s;
            util::log("bodyshape: %s's own size is %.3f", whoName(who), s);
            touch();
        }
    }
    if (!g_baseRead && anyBody(sh)) {
        if (const uintptr_t store = storeOf(ped); store && storeLive(store)) {
            readBase(store, sh, who);
            g_baseRead = true;
        }
    }
    if (g_bodyDirty) g_held.fresh();  // a slider moved: controls the game took back are tried again
    const bool again = anyActive(sh) && writeAgain(ped, now);
    if ((anyBody(sh) && g_baseRead) || !g_held.written.empty()) applyBody(ped, sh, now);
    // size: held every frame (the game puts its own back); back to the character's own once. Not before the
    // character's own size is known (it's the floor).
    const float own = sh.own > 0 ? sh.own : 1.f;
    const float want = std::min(kMaxSize, std::max(own, own * sh.size / 100.f));
    if (sh.own > 0 && want > own + 1e-4f) {
        sizeSet(ped, want - 1.f);
        g_sizeWritten = true;
    } else if (g_sizeWritten) {
        sizeSet(ped, own - 1.f);
        g_sizeWritten = false;
    }
    const bool changed = again || g_bodyDirty || g_faceDirty || g_fitDirty || g_bounceDirty;
    g_bodyDirty = g_faceDirty = g_fitDirty = g_bounceDirty = false;
    applyPose(ped, sh, now, changed);
#ifdef KEROSENE_LAB
    hairLog(ped, sh, now);
#endif
#else
    (void)now;
#endif
}

void off() {
#if defined(_WIN32) && defined(_MSC_VER)
    if (g_state > 0 && g_ped && g_pedWho >= 0) {
        if (const uintptr_t store = storeOf(g_ped))
            for (const auto& w : g_held.written) {
                auto b = g_s[g_pedWho].base.find(w.first);
                if (b != g_s[g_pedWho].base.end()) guardedSet(store, w.first, b->second);
            }
        if (g_sizeWritten && g_s[g_pedWho].own > 0) sizeSet(g_ped, g_s[g_pedWho].own - 1.f);
        util::log("bodyshape: the character's own body put back");
    }
    g_held.clear();
    g_again.reset();
    g_sizeWritten = false;
    g_face.live.store(nullptr);
    g_bounce.live.store(nullptr);
    g_fit.live.store(nullptr);
    g_hlOff.store(0);
    g_ped = 0;
    g_pedWho = -1;
    g_pedRef = Ped{};
#endif
    if (g_dirtySave) {
        g_dirtySave = false;
        save();
    }
}

void shutdown(bool processExit) {
#if defined(_WIN32) && defined(_MSC_VER)
    // DllMain: no game calls. The stubs stay (they're never freed); only our callbacks go, once no thread is inside
    // them. When the whole game is exiting its other threads are gone already: nothing to wait for.
    g_face.live.store(nullptr);
    g_bounce.live.store(nullptr);
    g_fit.live.store(nullptr);
    g_hlOff.store(0);
    if (g_state > 0) detachAll(!processExit);
#else
    (void)processExit;
#endif
}

// ============================================================================================
//  The menu: Wardrobe > Body Shape
// ============================================================================================
namespace {
void refreshWho(bool fresh = false) {  // fresh: the game is asked now, not the answer kept for 2 s
#if defined(_WIN32) && defined(_MSC_VER)
    if (fresh) g_whoPed = Ped{};
    if (check()) g_who = playedWho();
#else
    (void)fresh;
    g_who = g_simOn ? g_simWho : -1;
#endif
    if (g_who >= 0 && leftAlone()) g_who = -1;  // 0.15.5 (#494)
}
std::string status() {
    std::string why;
    if (!supported(&why)) return why;
    refreshWho();
    if (g_who < 0) return leftAlone() ? "-" : "Only on Jason or Lucia";
    return whoName(g_who);
}
}  // namespace
std::string simStatus() { return status(); }  // the simulator's
namespace {
bool usable(std::string* why) {
    if (!supported(why)) return false;
    refreshWho();
    if (g_who < 0) {
        if (why && leftAlone()) *why = metaped::kHandsOff;
        else if (why) *why = "Body Shape works on Jason and Lucia: go back to your story character (Model Changer > Restore Original Character).";
        return false;
    }
    return true;
}
// A page that can't shape anything says why, and nothing else.
bool header(ui::Menu& m) {
    std::string why;
    if (usable(&why)) return true;
    m.info("Not Available", why, [why] { return i18n::tr(why); });
    return false;
}
float avgOf(const Shape& s, int kind) {
    float sum = 0;
    int n = 0;
    for (int i = 0; i < NC; ++i)
        if (kControls[i].kind == kind) sum += s.body[i], ++n;
    return n ? sum / n : 0.f;
}
void setAll(Shape& s, int kind, float v) {
    for (int i = 0; i < NC; ++i)
        if (kControls[i].kind == kind) s.body[i] = v;
}
// The body controls the character's body has (a man's body has no breast controls, say).
std::set<uint32_t> presentControls() {
    std::set<uint32_t> out;
#if defined(_WIN32) && defined(_MSC_VER)
    if (!check() || g_coreFault.load()) return out;
    if (const uintptr_t store = storeOf(uintptr_t(pedObject()))) {
        dofsOf(store, g_dofs);
        for (const Dof& d : g_dofs) out.insert(d.id);
    }
#endif
    return out;
}
float rnd(float lo, float hi) { return lo + (hi - lo) * float(rand() % 10001) / 10000.f; }
float snap(float v, float step) { return std::round(v / step) * step; }

void randomBody(Shape& s) {
    const float fat = rnd(-45.f, 70.f), mus = rnd(-10.f, 60.f);
    for (int i = 0; i < NC; ++i) {
        const Control& c = kControls[i];
        if (c.kind == 1) s.body[i] = snap(fat + rnd(-15.f, 15.f), 5.f);
        else if (c.kind == 2) s.body[i] = snap(mus + rnd(-12.f, 12.f), 5.f);
        else s.body[i] = snap(c.less ? rnd(-40.f, 45.f) : rnd(-15.f, 50.f), 5.f);
    }
}
// Body Presets: ready-made body types. Each sets every fat control to `fat`, every muscle control to `muscle`, the
// shape controls to 0, then the listed controls to their own value, and the size. Face, clothes fit and bounce stay.
// A control the character doesn't have (breasts on Jason) is ignored by the game.
// Scale: 100% adds 1.0 to a control, and a body the game made itself sits at 0.2-0.6 on its controls (Modmee's
// measured shape: hip width 0.6, breast size and thigh fat 0.4, fat and muscle 0.2 elsewhere; Lucia's own hip, butt and
// thigh fat 0.25-0.30). So the everyday types stay within about +-60%, and only the extremes (Bodybuilder, Heavyset,
// Strongman) go near 100%. The proportions follow the usual definitions: hourglass bust ~ hips with a waist-hip ratio
// near 0.70; pear hips wider than the bust and full thighs; a V-taper for a bodybuilder; dad bod and heavyset carry the
// fat at the waist. The curvy types widen the hips rather than pile on fat (five controls all grow the hips and butt,
// and Lucia is curvy already: double these values came out far too wide in game), a bigger bust sits lower, and
// roundness and cleavage stay small (high values look implanted). Tried on Lucia in game, 2026-12-11.
struct PresetVal { const char* key; float v; };
struct BodyPreset { const char* label; const char* desc; float fat, muscle, size; std::vector<PresetVal> vals; };
const BodyPreset kBodyPresets[] = {
    {"Slim", "Lean and narrow: little fat, a flat belly.", -40.f, -10.f, 100.f,
     {{"belly_fat", -50.f}, {"love_handles", -40.f}, {"hip_width", -20.f}, {"neck_fat", -30.f}, {"breast_size", -20.f}, {"breast_round", -10.f}}},
    {"Athletic", "Fit and toned: low fat, visible muscle, a flat stomach.", -30.f, 35.f, 100.f,
     {{"belly_fat", -45.f}, {"belly_muscle", 40.f}, {"shoulder_muscle", 45.f}, {"chest_muscle", 40.f}, {"thigh_muscle", 40.f}, {"breast_size", -10.f}, {"breast_round", 10.f}}},
    {"Bodybuilder", "Big, defined muscle everywhere, very low fat, a little bigger.", -60.f, 90.f, 103.f,
     {{"chest_muscle", 110.f}, {"shoulder_muscle", 120.f}, {"back_muscle", 110.f}, {"biceps", 100.f}, {"triceps", 100.f},
      {"thigh_muscle", 100.f}, {"calf_muscle", 80.f}, {"neck_muscle", 70.f}, {"belly_fat", -80.f}, {"love_handles", -80.f},
      {"belly_muscle", 70.f}, {"breast_size", -40.f}, {"breast_round", -20.f}}},
    {"Latina Curves", "Full hips, a big round butt, thick thighs and a small waist.", 0.f, 10.f, 100.f,
     {{"hip_width", 35.f}, {"hip_fat", 15.f}, {"butt_size", 20.f}, {"butt_fat", 15.f}, {"butt_muscle", 20.f}, {"thigh_fat", 10.f}, {"belly_fat", -25.f}, {"love_handles", -15.f}, {"breast_size", 35.f}, {"breast_height", -25.f}, {"breast_round", 10.f}, {"cleavage", 10.f}, {"chest_fat", 10.f}}},
    {"Hourglass", "Bust and hips in balance, a narrow waist.", 5.f, 0.f, 100.f,
     {{"hip_width", 30.f}, {"butt_size", 10.f}, {"belly_fat", -35.f}, {"love_handles", -35.f}, {"belly_muscle", 10.f}, {"breast_size", 40.f}, {"breast_height", -25.f}, {"breast_round", 10.f}, {"cleavage", 10.f}}},
    {"Full Bust", "A large, full, round bust with a defined waist; hips in proportion.", 5.f, 0.f, 100.f,
     {{"breast_size", 60.f}, {"breast_height", -45.f}, {"breast_round", 15.f}, {"cleavage", 15.f}, {"chest_fat", 20.f}, {"hip_width", 10.f}, {"belly_fat", -20.f}, {"love_handles", -15.f}}},
    {"Pear", "Narrow shoulders and chest, wide hips and full thighs.", 5.f, 0.f, 100.f,
     {{"hip_width", 40.f}, {"hip_fat", 15.f}, {"butt_size", 15.f}, {"butt_fat", 10.f}, {"thigh_fat", 25.f}, {"calf_fat", 15.f}, {"shoulder_fat", -20.f}, {"chest_fat", -15.f}, {"breast_size", -15.f}, {"upper_arm_fat", -10.f}}},
    {"Fitness Model", "Gym-toned: a lifted round butt, strong legs, flat abs.", -20.f, 25.f, 100.f,
     {{"butt_muscle", 30.f}, {"butt_size", 15.f}, {"thigh_muscle", 40.f}, {"calf_muscle", 25.f}, {"belly_fat", -45.f}, {"belly_muscle", 35.f}, {"hip_width", 15.f}, {"shoulder_muscle", 25.f}, {"breast_size", 5.f}, {"breast_round", 10.f}}},
    {"Runway Model", "Very slim and long-limbed.", -55.f, -20.f, 101.f,
     {{"belly_fat", -65.f}, {"love_handles", -60.f}, {"hip_width", -15.f}, {"neck_fat", -50.f},
      {"thigh_fat", -50.f}, {"breast_size", -30.f}, {"breast_round", -10.f}}},
    {"Dad Bod", "Soft around the middle, some muscle underneath.", 30.f, 15.f, 100.f,
     {{"belly_fat", 65.f}, {"belly_round", 50.f}, {"love_handles", 50.f}, {"chest_fat", 30.f}, {"neck_fat", 25.f}, {"thigh_fat", 10.f}, {"breast_size", 15.f}}},
    {"Heavyset", "Big and heavy all over.", 80.f, 15.f, 102.f,
     {{"belly_fat", 100.f}, {"belly_round", 85.f}, {"love_handles", 90.f}, {"chest_fat", 80.f}, {"neck_fat", 70.f}, {"thigh_fat", 75.f}, {"upper_arm_fat", 70.f}, {"breast_size", 45.f}, {"breast_height", -40.f}}},
    {"Strongman", "Huge and powerful: lots of muscle under some fat, a bigger frame.", 45.f, 85.f, 106.f,
     {{"belly_fat", 65.f}, {"belly_round", 45.f}, {"chest_muscle", 95.f}, {"shoulder_muscle", 100.f}, {"back_muscle", 100.f},
      {"neck_muscle", 100.f}, {"upper_arm_muscle", 95.f}, {"biceps", 90.f}, {"thigh_muscle", 95.f}, {"calf_muscle", 70.f}, {"breast_size", -20.f}}},
};

void applyBodyPreset(Shape& s, const BodyPreset& p) {
    for (int i = 0; i < NC; ++i) {
        const Control& c = kControls[i];
        float v = c.kind == 1 ? p.fat : c.kind == 2 ? p.muscle : 0.f;
        for (const PresetVal& pv : p.vals)
            if (std::strcmp(pv.key, c.key) == 0) v = pv.v;
        s.body[i] = std::min(150.f, std::max(c.less ? -100.f : -50.f, v));
    }
    const float own = s.own > 0 ? s.own : 1.f;
    s.size = std::min(std::floor(kMaxSize / own * 100.f), std::max(100.f, p.size));
}

void randomFace(Shape& s) {
    for (int i = 0; i < NF; ++i) s.face[i] = kFace[i].random ? snap(rnd(-60.f, 60.f), 5.f) : 0.f;
}

void groupPage(ui::Menu& m, int g) {
    if (!header(m)) return;
    Shape& s = cur();
    const std::set<uint32_t> have = presentControls();  // empty: not known (no game, loading): every row shows
    for (int i = 0; i < NC; ++i) {
        const Control& c = kControls[i];
        if (c.group != g || (!have.empty() && !have.count(c.more))) continue;
        const bool pair = c.less != 0;
        std::string desc = c.kind == 1 ? "More (right) or less (left) fat here than the character has. Body Fat "
                                         "moves this with the rest."
                         : c.kind == 2 ? "Muscle here: right is more. Body Muscle moves it with the rest."
                         : pair ? "Right is more, left is less than the character's own."
                                : "Right is more than the character's own.";
        m.real(c.label, &s.body[i], pair ? -100.f : -50.f, 150.f, 5.f, "%+.0f%%", desc, [] { g_bodyDirty = true; touch(); }).exp();
    }
    m.action("Reset This Page", "Every slider on this page back to the character's own.", [g] {
        Shape& s = cur();
        for (int i = 0; i < NC; ++i)
            if (kControls[i].group == g) s.body[i] = 0;
        g_bodyDirty = true;
        touch();
        ui::refresh();
    });
}

void facePage(ui::Menu& m, int sect) {
    if (!header(m)) return;
    Shape& s = cur();
    for (int i = 0; i < NF; ++i) {
        if (kFace[i].section != sect) continue;
        m.real(kFace[i].label, &s.face[i], -100.f, 100.f, 5.f, "%+.0f%%", "Right is more, left is less. 0 is the character's own.",
               [] { g_faceDirty = true; touch(); }).exp();
    }
}
}  // namespace

int buildMenu() {
    load();
    const int firstPage = ui::menuCount();  // every page made here keeps its values in bodyshape.ini, not Remember Options
    g_root = ui::create("Body Shape", "body_shape");
    for (int g = 0; g < G_COUNT; ++g) {
        g_groupMenu[g] = ui::create(kGroupName[g]);
        ui::get(g_groupMenu[g]).rebuild = [g](ui::Menu& m) { groupPage(m, g); };
    }
    g_faceMenu = ui::create("Face Shape");
    for (int f = 0; f < S_COUNT; ++f) {
        g_faceSect[f] = ui::create(kFaceSection[f]);
        ui::get(g_faceSect[f]).rebuild = [f](ui::Menu& m) { facePage(m, f); };
    }
    ui::get(g_faceMenu).rebuild = [](ui::Menu& m) {
        if (!header(m)) return;
        static const char* const desc[S_COUNT] = {"Head width, height and depth, the back of the head.", "Jaw and chin: size, width, forward, height.",
                                                  "Cheek fullness, out, height.", "Eye size, spacing, height and depth; iris and pupil size.",
                                                  "Ear size, out, height; earlobes, ear tips.", "Teeth size, throat, neck sides."};
        for (int f = 0; f < S_COUNT; ++f) m.link(kFaceSection[f], g_faceSect[f], desc[f]);
        m.action("Random Face", "A random face shape (again for another one).", [] { randomFace(cur()); g_faceDirty = true; touch(); ui::refresh(); }).exp();
        m.action("Reset Face", "Every face slider back to the character's own.", [] {
            for (float& v : cur().face) v = 0;
            g_faceDirty = true;
            touch();
            ui::refresh();
        });
    };
    g_fitMenu = ui::create("Clothes Fit");
    ui::get(g_fitMenu).rebuild = [](ui::Menu& m) {
        if (!header(m)) return;
        Shape& s = cur();
        for (int i = 0; i < NFIT; ++i)
            m.real(kFit[i].label, &s.fit[i], kFit[i].lo, kFitHi, 0.5f, "%+.1f cm", kFit[i].desc, [] { g_fitDirty = true; touch(); }).exp();
        m.action("Reset Clothes Fit", "Everything back to the game's own fit.", [] {
            for (float& v : cur().fit) v = 0;
            g_fitDirty = true;
            touch();
            ui::refresh();
        });
    };
    g_bounceMenu = ui::create("Bounce");
    ui::get(g_bounceMenu).rebuild = [](ui::Menu& m) {
        if (!header(m)) return;
        Shape& s = cur();
        for (int i = 0; i < 4; ++i)
            m.real(kBounce[i].label, &s.bounce[i], 0.f, kBounce[i].hi, i < 2 ? 10.f : 5.f, "%.0f%%", kBounce[i].desc, [] { g_bounceDirty = true; touch(); }).exp();
        m.action("Bounce Off", "Back to the game's own motion.", [] {
            Shape& s = cur();
            for (int i = 0; i < 4; ++i) s.bounce[i] = kBounce[i].def;
            g_bounceDirty = true;
            touch();
            ui::refresh();
        });
    };
    g_presetMenu = ui::create("Body Presets");
    ui::get(g_presetMenu).rebuild = [](ui::Menu& m) {
        if (!header(m)) return;
        const int builtFor = g_who;
        for (const BodyPreset& p : kBodyPresets) {
            const BodyPreset* pp = &p;
            // Compare against the current character only when rebuilding this page.
            Shape candidate{};
            candidate.own = cur().own;
            applyBodyPreset(candidate, p);
            const bool active = candidate.size == cur().size && std::equal(candidate.body, candidate.body + NC, cur().body);
            m.action(p.label, std::string(i18n::tr(p.desc)) + " " + i18n::tr("Sets the body sliders and size; face, clothes fit and bounce stay. Fine-tune it on the pages after."),
                     [pp, builtFor] {
                         refreshWho(true);
                         std::string why;
                         if (!usable(&why)) return (void)util::notify("%s", i18n::tr(why).c_str());
                         // the other character since the page was built: its Active mark first, then you pick again
                         if (g_who != builtFor) return ui::refresh();
                         applyBodyPreset(cur(), *pp);
                         g_bodyDirty = true;
                         touch();
                         ui::refresh();
                         util::log("bodyshape: preset %s on %s", pp->label, whoName(g_who));
                         util::notify("Body Shape: %s", i18n::tr(pp->label).c_str());
                     }).exp();
            if (active) m.val([] { return i18n::tr("Active"); });
        }
    };
    ui::get(g_root).rebuild = [](ui::Menu& m) {
        m.info("Character", "Body Shape works on the story character you play. Jason and Lucia keep separate "
                            "settings, put back every time you play them.", [] { return i18n::tr(status()); });
        if (!header(m)) return;
        Shape& s = cur();
        g_macro[0] = avgOf(s, 1);
        g_macro[1] = avgOf(s, 2);
        m.real("Body Fat", &g_macro[0], -100.f, 120.f, 5.f, "%+.0f%%", "More (right) or less (left) fat everywhere "
                                                                       "at once. The pages below fine-tune each "
                                                                       "part.",
               [] { setAll(cur(), 1, g_macro[0]); g_bodyDirty = true; touch(); }).exp();
        m.real("Body Muscle", &g_macro[1], -40.f, 120.f, 5.f, "%+.0f%%", "Muscle on every body part at once. The pages below fine-tune each part.",
               [] { setAll(cur(), 2, g_macro[1]); g_bodyDirty = true; touch(); }).exp();
        const float own = s.own > 0 ? s.own : 1.f;
        const float maxPct = std::floor(kMaxSize / own * 100.f);
        m.real("Body Size", &s.size, 100.f, maxPct, 1.f, "%.0f%%", "The whole body bigger, as a share of the "
                                                                   "character's own size (100%). It never goes "
                                                                   "smaller.",
               [] { g_bodyDirty = true; touch(); }).exp();
        m.toggle("Stand Straight When Taller", &s.stand, "A taller body stands on bent knees in this game. This "
                 "raises the hips and straightens the legs so the feet stay on the ground.", [] { g_bodyDirty = true; touch(); }).exp();
        m.link("Body Presets", g_presetMenu, "Ready-made body types: Slim, Athletic, Bodybuilder, Latina Curves, Hourglass, Full Bust, Pear and more.").markNew("0.15.0");
        for (int g = 0; g < G_COUNT; ++g) m.link(kGroupName[g], g_groupMenu[g], kGroupDesc[g]);
        m.link("Face Shape", g_faceMenu, "Head, jaw, chin, cheeks, eyes, ears, teeth and neck.");
        m.link("Clothes Fit", g_fitMenu, "Clothes further from the body or closer, in centimetres; shoulder width and arm length.");
        m.link("Bounce", g_bounceMenu, "Breast and butt bounce, softness and settling.");
        m.action("Random Body", "A random body: fat, muscle and shape (again for another one).", [] {
            randomBody(cur());
            g_bodyDirty = true;
            touch();
            ui::refresh();
        }).exp();
        m.action("Reset Body", "Every body slider and the size back to the character's own (face, fit and bounce stay).", [] {
            Shape& s = cur();
            for (float& v : s.body) v = 0;
            s.size = 100.f;
            g_bodyDirty = true;
            touch();
            ui::refresh();
        });
        m.action("Reset Everything", "Body, size, face, clothes fit and bounce all back to the character's own.", [] {
            Shape& s = cur();
            const auto base = s.base;
            const float own = s.own;
            s = Shape{};
            s.base = base, s.own = own;
            g_bodyDirty = g_faceDirty = g_fitDirty = g_bounceDirty = true;
            touch();
            ui::refresh();
            util::notify("Body Shape: %s's own body is back", i18n::tr(whoName(g_who)).c_str());
        });
    };
    for (int id = firstPage; id < ui::menuCount(); ++id) ui::get(id).remember = false;
    return g_root;
}

// Reset Kerosene (0.12.0, #101): both characters' body, size, face, fit and bounce back to their own, saved at once.
void resetAll() {
    for (Shape& s : g_s) {
        const auto base = s.base;
        const float own = s.own;
        s = Shape{};
        s.base = base, s.own = own;
    }
    g_bodyDirty = g_faceDirty = g_fitDirty = g_bounceDirty = true;
    g_dirtySave = true;
    g_saveAt = util::now();
}

}  // namespace bodyshape
