// Kerosene - the Here menus: who is in the picture. The menu shows a copy of you and hides you: finding the copy, clips and a face for it,
// and you yourself where there is none.
#include "here.h"
#include "vhx.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <cstring>
#include <set>

namespace nativeWardrobe {
namespace {
double g_doubleNext = 0;
}  // namespace
namespace {
Ped g_fetched{};  // the far one that was taken for the copy, and where it stood
Vector3 g_fetchedFrom{};
}  // namespace
Ped hereShown(double now) {
    const Ped me = game::me();
    if (now >= g_doubleNext) {
        g_doubleNext = now + 0.25;
        if (!(g_double == Ped{}) && !(g_double == g_fetched) && ENTITY::DOES_ENTITY_EXIST(g_double) && ENTITY::IS_ENTITY_VISIBLE(g_double) && game::dist(game::coords(g_double), game::coords(me)) < 5.f) return g_double;
        static Entity all[512];
        const int n = vhx::ready(vhx::Feature::WorldList) ? (std::min)(512, vhx::calls().worldGetAll(0, all, 512)) : 0;
        const Hash model = ENTITY::GET_ENTITY_MODEL(me);
        const Vector3 at = game::coords(me);
        Ped best{};
        float bestD = 5.f;
        Ped away{};
        float awayD = 0.f;
        for (int i = 0; i < n; ++i) {
            if (all[i] == me || !ENTITY::DOES_ENTITY_EXIST(all[i]) || !(ENTITY::GET_ENTITY_MODEL(all[i]) == model)) continue;
            const float d = game::dist(game::coords(all[i]), at);
            if (all[i] == g_fetched && d < 5.f) continue;  // only if no other stands here
            const bool vis = ENTITY::IS_ENTITY_VISIBLE(all[i]) != 0;
            if (vis && d < bestD) { bestD = d; best = all[i]; }
            if (vis && d > 50.f) { awayD = d; away = all[i]; }
        }
        // The far one was somebody else, and the copy came by itself: two of you in the picture (first menu after a load). Back with it
        if (!(g_fetched == Ped{})) {
            const bool there = ENTITY::DOES_ENTITY_EXIST(g_fetched) && game::dist(game::coords(g_fetched), at) < 5.f;
            if (best == Ped{} && there && ENTITY::IS_ENTITY_VISIBLE(g_fetched)) { best = g_fetched; bestD = 0.f; }
            else {
                if (there) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_fetched, g_fetchedFrom, FALSE, FALSE, FALSE, -1.0f), util::log("%s", "Here: the menu's own copy came: the fetched one goes back");
                g_fetched = Ped{};
            }
        }
        // Seldom (about 1 of 5) the menu sets the copy down at the real shop's chair, 5 km off, and the picture here stays empty: fetched
        static double s_ready = 0;  // (the menu has its copy from "ready" on: before that the far one is somebody else)
        if ((hereFlags() & kReady) == 0) s_ready = 0;
        else if (s_ready == 0) s_ready = now;
        if (best == Ped{} && !(away == Ped{}) && s_ready > 0 && now - s_ready > 0.4 && (g_meShown || !ENTITY::IS_ENTITY_VISIBLE(me))) {
            g_fetched = away;
            g_fetchedFrom = game::coords(away);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(away, at, FALSE, FALSE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_HEADING(away, ENTITY::GET_ENTITY_HEADING(me));
            util::log("Here: the menu's copy of you stood %.0f m away: fetched (now %.2f m)", awayD, game::dist(game::coords(away), at));
            best = away;
            bestD = 0.f;
        }
        if (!(best == g_double)) {
            util::log("Here: %d peds, copy %s at %.2f m, you visible %d", n, bestD < 5.f ? "found" : "none", bestD, ENTITY::IS_ENTITY_VISIBLE(me) ? 1 : 0);
            g_double = best;
        }
    }
    return g_double == Ped{} ? me : g_double;
}

// ---- Clips on the menu's copy: the dictionaries are given back at the session's end
namespace {
std::set<uint32_t> g_clipDicts;
}  // namespace
bool clipReady(uint32_t dict) {
    if (STREAMING::HAS_ANIM_DICT_LOADED(int(dict))) return true;
    STREAMING::REQUEST_ANIM_DICT(int(dict));
    g_clipDicts.insert(dict);
    return false;
}
// PLAY_ENTITY_SCRIPTED_ANIM takes a block: +8 dictionary, +C clip, +10 start phase, +14 rate, +18 weight, +1C filter, +20/+24 blend in/out,
// +28 time (-1), +40 a second clip over the main one, +50 -1.
// upper: only from the waist up (upperbody_filter, as the shared script plays it: with 1 at +40), the legs go on standing.
void clipPlay(Ped p, uint32_t dict, uint32_t clip, float phase, float rate, float blend, bool upper) {
    alignas(16) static uint8_t blocks[16][0x100];
    static int next = 0;
    uint8_t* b = blocks[next++ & 15];
    memset(b, 0, 0x100);
    auto put = [b](int at, auto v) { memcpy(b + at, &v, sizeof v); };
    put(0x08, dict); put(0x0C, clip);
    put(0x10, phase); put(0x14, rate); put(0x18, 1.0f); put(0x20, blend); put(0x24, phase > 0.7f ? 0.05f : blend);  // out: longer than what is left of the clip = over at once
    if (upper) { put(0x1C, 0x35B1D869u); put(0x40, uint64_t(1)); }  // +40: a second clip over the main one
    put(0x28, int32_t(-1)); put(0x50, -1.0f);
    TASK::PLAY_ENTITY_SCRIPTED_ANIM(p, reinterpret_cast<uint64_t>(b));
}
// A friendly face, as in the hairdresser's chair (face@face_human@gen_x@moods@base). Not the chair's own clip (x_base_idle_x of
// ...@generic@hairdresser): it brings a worried face of its own, which covers this one.
namespace {
struct Face { uint32_t clip, dict; };
constexpr Face kSmile[2] = {{0x72CBC38Au, 0x5D28DF5Au}, {0x94529E3Fu, 0x1B2CC2D9u}};  // Jason, Lucia: mouth closed
constexpr Face kTeeth[2] = {{0x5D307D1Au, 0x4C974A2Eu}, {0xBBB13931u, 0xD0C9A97Eu}};  // for Tattoo Anywhere's grillz (face@face_human@jason|lucia@selfies@loop)
double g_faceNext = 0;
}  // namespace
void hereFace(double now) {
    const bool back = hereTattoo() && !g_grillz;  // the teeth away again
    if (back && !g_teethOff) return;
    const Face& f = (hereTattoo() && !back ? kTeeth : kSmile)[g_here.jason ? 0 : 1];
    const Ped copy = hereShown(now);
    static Ped s_on{};
    static uint32_t s_clip = 0;
    if ((!back && now < g_faceNext && s_on == copy && s_clip == f.clip) || !clipReady(f.dict)) return;
    PED::PLAY_FACIAL_ANIM(copy, int(f.clip), int(f.dict));
    if (!(s_on == copy) || s_clip != f.clip) util::log("%s: face %08X", shopName(), f.clip);
    g_teethOff = false;
    g_faceNext = back ? 0 : now + (hereTattoo() ? 2.0 : 5.0);
    s_on = copy;
    s_clip = f.clip;
}
void clipsOff() {  // the session is over: nothing posed any more
    for (const uint32_t d : g_clipDicts) STREAMING::REMOVE_ANIM_DICT(int(d));
    g_clipDicts.clear();
    g_double = Ped{};
    if (!(g_fetched == Ped{}) && ENTITY::DOES_ENTITY_EXIST(g_fetched)) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_fetched, g_fetchedFrom, FALSE, FALSE, FALSE, -1.0f);
    g_fetched = Ped{};
    g_faceNext = 0;
}
// The menu hides you a few frames before its copy stands, and takes the copy away before you're back (0.05 to 0.25 s with nobody in the
// picture): you fill those gaps yourself.
void hereFill(double now, bool leaving, uint32_t flags) {
    const Ped me = game::me();
    if (!leaving && (flags & 0x48)) g_doubleNext = 0;  // the copy comes about now: looked for every frame
    const Ped who = leaving ? (g_double == Ped{} ? me : g_double) : hereShown(now);
    const bool copy = !(who == me) && ENTITY::DOES_ENTITY_EXIST(who) && ENTITY::IS_ENTITY_VISIBLE(who);
    if (copy && g_meShown && !leaving) { ENTITY::SET_ENTITY_VISIBLE(me, FALSE); g_meShown = false; }
    if (!copy && !ENTITY::IS_ENTITY_VISIBLE(me)) {
        ENTITY::SET_ENTITY_VISIBLE(me, TRUE);
        g_meShown = true;
        util::log("Here: nobody in the picture: you, visible now %d", ENTITY::IS_ENTITY_VISIBLE(me) ? 1 : 0);
    }
}
// The menu made no copy of you (seldom) and the picture stays empty: you then
void hereNobody(double now) {
    static double s_since = 0;
    const Ped me = game::me();
    if (now - g_here.since < 4.0 || !(hereShown(now) == me) || ENTITY::IS_ENTITY_VISIBLE(me)) { s_since = 0; return; }
    if (s_since == 0) s_since = now;
    if (now - s_since < 2.0) return;
    s_since = 0;
    ENTITY::SET_ENTITY_VISIBLE(me, TRUE);
    util::log("%s", "Here: the menu made no copy of you: you are shown yourself");
}
}  // namespace nativeWardrobe
#endif
