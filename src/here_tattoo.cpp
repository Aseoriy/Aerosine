// Kerosene - Tattoo Anywhere: the tattoo parlour's menu (tattoos, piercings, grillz) where you stand.
#include "here_tattoo_views.h"
#include "tattoo_rules.h"
#include "tattoos.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <cstring>
#include <iterator>
#include <map>
#include <set>

namespace nativeWardrobe {
// Barber, nail salon, mirror and tattoo parlour share one menu; what it sells is the store id the controller's methods
// push (shared 8C1E2A, 8C2143, 8C223D: the barber's 1546FB62 for Lucia, 50D3744E for Jason). For Tattoo Anywhere those constants are
// the tattoo parlour's while the session runs (its own controller exists only inside a parlour: script worldshops makes it there).
CodeSet g_parlour{"the tattoo parlour's goods in the barber's menu", {
    {0x8C2072, 0x1546FB62u, kTattooLucia, false}, {0x8C21FD, 0x1546FB62u, kTattooLucia, false}, {0x8C239B, 0x1546FB62u, kTattooLucia, false},
    {0x8C208C, 0x50D3744Eu, kTattooJason, false}, {0x8C2216, 0x50D3744Eu, kTattooJason, false}, {0x8C23B4, 0x50D3744Eu, kTattooJason, false}}};
// The barber's menu leaves its make-up page (114C7BD5) out unless a flag of the salon's is set (shared 0A69A1). While a session of ours runs,
// that comparison is for a page there isn't, so the page shows.
CodeSet g_makeup{"the make-up page", {{0xA69DC, 0x114C7BD5u, 1, false}}};
namespace {
constexpr uint32_t kGrillSlot = 0xB1B19590u;  // the slot of the parlour's grillz (its name isn't known)
double g_grillMute = 0;  // the grillz tab was left: the menu puts the grill you own back on a moment later, which isn't a look at it
// You put on the game's own Underwear outfit before the menu opens (wardrobe::shopUnderwear), so the copy it shows wears it too,
// and your clothes again after it. The piece the menu puts on the copy tells where on the body the tattoo under the cursor is.
double g_tatNext = 0;
std::set<uint32_t> g_tatOn;
TatView g_tatNow = kTatWhole;
TatPose g_tatPose{}, g_tatPosed{};
Ped g_tatPosedOn{};
double g_tatPoseNext = 0;
}  // namespace
void tattooPose(double now) {
    if (now < g_tatPoseNext) return;
    g_tatPoseNext = now + 0.1;
    const Ped copy = hereShown(now);
    if (copy == game::me()) return;
    if (!g_tatPose.clip) {
        if (g_tatPosed.clip) { TASK::CLEAR_PED_TASKS(copy, TRUE, FALSE); g_tatPosed = {}; }
        return;
    }
    if (!clipReady(g_tatPose.dict)) return;
    if (g_tatPosed.clip == g_tatPose.clip && g_tatPosedOn == copy && ENTITY::IS_ENTITY_PLAYING_ANIM(copy, int(g_tatPose.dict), int(g_tatPose.clip), 3)) return;
    clipPlay(copy, g_tatPose.dict, g_tatPose.clip, 0.5f, 0.f, 0.35f, true);
    g_tatPosed = g_tatPose;
    g_tatPosedOn = copy;
    g_tatPoseNext = now + 0.5;
    util::log("Tattoo Anywhere: pose %08X", g_tatPose.clip);
}
namespace {
bool g_tatNew = true;  // a new place: turning and zooming start again from its view
bool g_headOn = false;        // the grillz or the piercings: tabs of their own
void tatLook(uint32_t cat, const std::string& catName, uint32_t item = 0) {
    const std::string place = tatPlace(cat);
    TatView v;
    std::string what;
    const std::string piece = item ? wardrobe::pieceName(item) : std::string();
    const bool pierce = catName.find("pierc") != std::string::npos || cat == 0x5C2426FAu || cat == 0xC003799Bu || cat == 0xDF1E409Bu || cat == 0x0F327CC6u || cat == 0x93D0787Eu || cat == 0xCC2298F7u;
    if ((cat == kGrillSlot || pierce) && util::now() < g_grillMute) return;
    if (!place.empty()) { v = tatView(place); what = place; }
    else if (cat == kGrillSlot || catName.find("gril") != std::string::npos) { v = {kBHead, kBHead, 0.f, 0.f, -2.f, 0.45f}; what = "the teeth"; }
    else if (pierce) { v = pierceView(piece); what = "the piercing " + piece; }
    else if (cat == 0x18C93ACD) { v = {6884, 55120, 0.35f, 180.f, -4.f, 1.7f}; what = "both legs, behind"; }  // Lucia's Bed of Roses, the only one there
    else if (tatUnnamed(cat)) { v = kTatWhole; what = util::fmt("all of you (%08X)", cat); }
    else return;
    if (g_grillz && cat != kGrillSlot) g_teethOff = true;
    g_grillz = cat == kGrillSlot || catName.find("gril") != std::string::npos;
    g_tatPose = place.empty() ? TatPose{} : tatPose(place);
    g_headOn = g_grillz || pierce;
    if (!memcmp(&v, &g_tatNow, sizeof v)) return;
    g_tatNow = v;
    g_tatNew = true;
    util::log("Tattoo Anywhere: the camera on %s", what.c_str());
}
// Another tab of the parlour's menu (Tab / Q, LB / RB) while the teeth or a piercing are shown: back to all of you (the piece you own stays on, so
// the copy doesn't tell). A grill looked at after that brings the teeth back.
void grillTab() {
    if (!g_headOn) return;
    util::Pad pad;
    if (!ui::keyDown(VK_TAB) && !ui::keyDown('Q') && !(util::padState(&pad) && (pad.buttons & (0x100 | 0x200)))) return;
    g_teethOff = g_grillz;
    g_grillz = g_headOn = false;
    g_grillMute = util::now() + 1.0;
    g_tatNow = kTatWhole;
    g_tatNew = true;
    util::log("%s", "Tattoo Anywhere: another tab: the camera on all of you");
}
// Back from a page to the menu's list the game dresses the copy in the look it began with: a tattoo bought since was gone from it until
// the next page. What the copy has shown, you wear and it lacks goes back on, unless it is trying something on.
std::set<uint32_t> g_tatShown;  // what came onto the copy since the menu opened
double g_tatShort = 0;          // the copy lacks one of yours since
double g_tatQuick = 0;          // looked at every frame or two until then: a new look is being put on
std::map<uint32_t, tattoorules::Tries> g_offTries;
// And what isn't to be there comes off it: the menu's own clothes, and a tattoo you took off that came back with that first look.
void copyOff(Ped copy, uint32_t item, const char* what, double now) {
    tattoorules::Tries& t = g_offTries[item];
    if (!t.go(now)) return;
    std::string why;
    const bool sent = metaped::removeItem(copy, item, &why);
    if (t.n == 1 || t.last() || !sent)
        util::log("Tattoo Anywhere: %08X (%s) off the copy, try %d: %s", item, what, t.n, sent ? "asked" : why.c_str());
}
void copyKeeps(Ped copy, const std::vector<metaped::Worn>& worn, double now) {
    std::vector<metaped::Worn> mine;
    if (copy == game::me() || !metaped::worn(game::me(), &mine) || mine.empty()) return;
    std::set<uint32_t> on;
    std::vector<tattoorules::OnCopy> there;
    const std::vector<uint32_t> extras = wardrobe::shopExtras(worn);
    for (const uint32_t i : extras) copyOff(copy, i, "the menu's clothes", now);
    const uint32_t under = tattooUnderCursor();
    for (const auto& x : worn) {
        if (!x.item) continue;
        on.insert(x.item);
        bool justOff = false, off = false;
        if (tattoos::bodyArt(x.cat) && tattooIsOff(x.item, &justOff)) {
            const bool yours = std::any_of(mine.begin(), mine.end(), [&x](const metaped::Worn& y) { return y.item == x.item; });
            off = tattoorules::offCopy(x.item, true, yours, under, justOff ? x.item : 0);
            if (off) copyOff(copy, x.item, "you took it off", now);
        }
        there.push_back({x.item, metaped::covers(x.cat), off});
    }
    for (auto it = g_offTries.begin(); it != g_offTries.end();) it = on.count(it->first) || !it->second.over(now) ? std::next(it) : g_offTries.erase(it);  // (not as soon as it's gone: it can come back each time)
    std::vector<metaped::Worn> lacks;
    std::set<uint32_t> own;
    for (const auto& x : mine) {
        own.insert(x.item);
        if (x.item && g_tatShown.count(x.item) && !on.count(x.item) && !metaped::covers(x.cat)) lacks.push_back(x);
    }
    if (lacks.empty() || tattoorules::trying(there, g_tatShown, own)) { g_tatShort = 0; return; }
    if (g_tatShort <= 0) g_tatShort = now;
    if (now - g_tatShort < 0.2) return;
    g_tatShort = now + 1.0;  // (the next try, should it not hold)
    for (const auto& x : lacks) {
        metaped::PieceKey k = x.key;
        const bool known = x.keyAt >= 0 || metaped::pieceKey(copy, x.item, &k);
        const int there = known ? metaped::pieceLoaded(k) : -1;
        if (there == 0) {
            metaped::requestPiece(k, nullptr);
            g_tatShort = now;
        } else {
            util::log("Tattoo Anywhere: %08X on the copy again: %d", x.item, there == 1 ? int(metaped::wearPiece(copy, k)) : -1);
        }
    }
}
}  // namespace
void tattooTick(double now) {
    grillTab();
    tattooRemoveTick(now);
    if (now < g_tatNext) return;
    if (looksBetween()) g_tatQuick = now + 2.0;
    g_tatNext = now + (now < g_tatQuick ? 0.03 : 0.1);
    const Ped copy = hereShown(now);  // or you, when the menu shows you yourself
    if (copy == game::me() && !ENTITY::IS_ENTITY_VISIBLE(copy)) return;
    std::vector<metaped::Worn> w;
    if (!metaped::worn(copy, &w) || w.empty()) return;
    std::set<uint32_t> on;
    std::string plus;
    static int s_cover = -1;
    int cover = 0;
    for (const auto& x : w) cover += x.item && metaped::covers(x.cat) ? 1 : 0;
    if (cover != s_cover) util::log("Tattoo Anywhere: the copy wears %d clothes", s_cover = cover);
    for (const auto& x : w) {
        if (!x.item) continue;
        on.insert(x.item);
        if (!g_tatOn.empty() && !g_tatOn.count(x.item)) {
            plus += util::fmt(" %08X (%s)", x.item, metaped::name(x.cat).c_str());
            g_tatShown.insert(x.item);
            tatLook(x.cat, metaped::name(x.cat), x.item);
        }
    }
    if (!plus.empty()) util::log("Tattoo Anywhere: on the copy now:%s", plus.substr(0, 400).c_str());
    g_tatOn = on;
    copyKeeps(copy, w, now);
}
void tattooOff() {
    tattooRemoveOff();
    g_tatNow = kTatWhole;
    g_tatNew = true;
    g_tatOn.clear();
    g_tatShown.clear();
    g_tatShort = g_tatQuick = 0;
    g_offTries.clear();
    g_tatNext = g_tatPoseNext = g_grillMute = 0;
    g_tatPose = g_tatPosed = {};
    g_tatPosedOn = g_double = Ped{};
    g_grillz = g_teethOff = g_headOn = false;
    if (!jobs::post("Tattoo Anywhere", [] { wardrobe::shopDressed(); })) wardrobe::shopOwe();
}
void tattooViewAnew() { g_tatNew = true; }
Vector3 tattooTarget(Ped me, double now, float dt, float* view, float* away) {
    const float k = 0.01745329252f;
    const Vector3 zero = game::vec(0.f, 0.f, 0.f);
    const Vector3 a = PED::GET_PED_BONE_COORDS(me, g_tatNow.from, zero), b = PED::GET_PED_BONE_COORDS(me, g_tatNow.to, zero);
    Vector3 t = game::vec(a.x + (b.x - a.x) * g_tatNow.at, a.y + (b.y - a.y) * g_tatNow.at, a.z + (b.z - a.z) * g_tatNow.at);
    if (g_tatNow.from == g_tatNow.to && g_tatNow.from == kBHead && g_tatNow.dist < 0.6f) t.z += g_tatNow.at;  // (a height, for a piercing)
    if (g_grillz) t.z -= 0.04f;  // the head's bone is level with the nose
    const Vector3 at = game::coords(me), ahead = game::offset(me, 0.f, 1.f, 0.f);
    const float want = std::atan2(-(ahead.x - at.x), ahead.y - at.y) / k + 180.f + g_tatNow.az;
    // the view glides from place to place
    static Vector3 st;
    static float sYaw = 0.f, sPitch = 0.f, sDist = 0.f;
    if (g_tatNew) { g_tatNew = false; sYaw += g_view.yaw; g_view.yaw = 0.f; g_view.dist = g_tatNow.dist; }  // on from where you had turned it
    static double seen = 0;
    const float w = now - seen > 0.5 ? 1.f : 1.f - std::exp(-7.f * dt);
    seen = now;
    if (w >= 1.f) { st = t; sYaw = want; sPitch = g_tatNow.pitch; sDist = g_view.dist; }
    float turn = std::fmod(want - sYaw, 360.f);
    if (turn > 180.f) turn -= 360.f;
    if (turn < -180.f) turn += 360.f;
    sYaw += w >= 1.f ? turn * w : std::clamp(turn * w, -240.f * dt, 240.f * dt);  // (a turn right round her started with 30 degrees a frame)
    sPitch += (g_tatNow.pitch - sPitch) * w;
    sDist += (g_view.dist - sDist) * w;
    // quick from place to place, slow once there: following each breath and shift of weight made the whole picture sway
    if (w < 1.f) st = calmly(st, t, 0.03f, dt);
    *view = sYaw + g_view.yaw;
    *away = sDist;
    g_view.pitch = sPitch;
    return st;
}
}  // namespace nativeWardrobe
#endif
