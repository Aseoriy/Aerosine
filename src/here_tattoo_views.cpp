// Kerosene - Tattoo Anywhere: where a tattoo or a piercing sits: the view on it, the pose that shows it, and the hair out of its way.
#include "here_tattoo_views.h"
#include "tattoos.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <iterator>

namespace nativeWardrobe {
// The slot's own name says where it sits ("backfull", "armlwrltinn"): the part, lt / rt, then the side of it: out, inn, frt, bck. The camera
// goes there; turning and zooming start from that view.
std::string tatPlace(uint32_t slot) { return tattoos::place(slot); }
bool tatUnnamed(uint32_t slot) { return tattoos::is(slot) && tattoos::place(slot).empty(); }  // seen whole, not from the last place looked at
TatView tatView(const std::string& n) {
    const auto has = [&n](const char* w) { return n.find(w) != std::string::npos; };
    const auto starts = [&n](const char* w) { return n.rfind(w, 0) == 0; };
    const bool right = has("rt") && !(has("lt") && n.find("lt") < n.find("rt")) && n != "torsofrt" && !(starts("arm") && has("brt")) && !(starts("arm") && has("art"));
    const float side = right ? -1.f : 1.f;
    const bool lr = has("lt") || right, both = has("rtlt");
    TatView v;
    if (starts("bodylwr")) return {43312, 55120, 0.5f, 0.f, -4.f, 2.2f};
    if (starts("body")) return {kBPelvis, kBNeck, 0.45f, lr ? side * 45.f : 0.f, -4.f, has("upr") ? 1.7f : 2.6f};
    if (starts("butt")) return {kBPelvis, kBNeck, 0.f, 180.f - side * 15.f, -4.f, 1.0f};
    if (starts("arm") && both) return {kBPelvis, kBNeck, 0.5f, 0.f, -4.f, 1.8f};
    if (starts("hand") && both) return {kBPelvis, kBNeck, 0.1f, 0.f, -6.f, 1.5f};
    if (starts("back")) { v = {kBPelvis, kBNeck, has("upr") ? 0.85f : has("lwr") ? 0.22f : has("full") ? 0.66f : 0.55f, 180.f - (lr ? side * 15.f : 0.f), -4.f, has("full") ? 1.6f : 1.15f}; return v; }
    if (starts("torso")) { v = {kBPelvis, kBNeck, 0.55f, lr ? side * 25.f : 0.f, -4.f, 1.5f}; return v; }
    if (starts("chest")) { v = {kBPelvis, kBNeck, 0.8f, lr ? side * 15.f : 0.f, -6.f, has("full") ? 1.25f : 0.95f}; return v; }
    if (starts("stomach")) { v = {kBPelvis, kBNeck, 0.3f, lr ? side * 20.f : 0.f, -4.f, 1.0f}; return v; }
    if (starts("ribs")) { v = {kBPelvis, kBNeck, 0.6f, side * 45.f, -2.f, 1.15f}; return v; }
    if (starts("hip")) { v = {kBPelvis, kBNeck, 0.05f, side * 55.f, -4.f, 1.0f}; return v; }
    if (starts("collar")) { v = {kBPelvis, kBNeck, 0.95f, lr ? side * 20.f : 0.f, -8.f, 0.9f}; return v; }
    if (starts("neck")) { v = {kBNeck, kBHead, 0.3f, has("bck") ? 180.f : lr ? side * 75.f : 0.f, has("bck") ? -8.f : 0.f, 0.95f}; return v; }
    if (starts("head")) return {kBHead, kBHead, 0.02f, has("bck") ? 180.f : 25.f, -6.f, 0.9f};
    if (starts("face") && (!lr || both)) return {kBHead, kBHead, has("chin") || has("jaw") || has("lwr") ? -0.035f : has("fore") || has("brow") ? 0.03f : 0.f, 0.f, -2.f, 0.7f};
    if (starts("face")) { v = {kBHead, kBHead, 0.f, has("ear") ? side * 85.f : side * 40.f, -2.f, 0.7f}; return v; }
    // the limbs: the side they are seen from
    const float az = has("bck") ? side * 160.f : has("inn") ? side * -42.f : has("frt") ? side * 15.f : has("out") ? side * 90.f : side * 60.f;
    const int up = right ? 46065 : 37873, fore = right ? 54187 : 53675, hand = right ? 22798 : 34606;
    const int thigh = right ? 6884 : 65478, calf = right ? 43312 : 55120, foot = right ? 33646 : 45454;
    if (starts("leg") && has("rtlt")) {  // over both legs: from the middle
        if (starts("legupr")) return {6884, 55120, 0.5f, 0.f, -4.f, 1.35f};
        if (starts("legknee")) return {43312, 55120, 0.5f, 0.f, -6.f, 1.1f};
        return {43312, 55120, 0.5f, 0.f, -4.f, 2.2f};
    }
    if (starts("armshoulder")) return {up, fore, 0.25f, side * 75.f, -6.f, 0.95f};
    if (starts("armsleeve")) return {fore, fore, 0.f, side * 75.f, -4.f, 1.6f};
    const float palm = side * (g_here.jason ? 0.f : -45.f);  // the posed arm: where its inside looks (Lucia's turns to her leg)
    if (starts("armupr") && has("inn")) return {up, fore, 0.6f, side * (g_here.jason ? 10.f : -15.f), -25.f, 0.95f};
    if (starts("armlwr") && has("inn")) return {fore, hand, 0.5f, palm, g_here.jason ? -50.f : -40.f, 0.95f};
    if (starts("wrist") && has("inn")) return {fore, hand, 0.9f, palm, g_here.jason ? -50.f : -40.f, 0.65f};
    if (starts("armupr")) return {up, fore, 0.55f, az, -4.f, 0.95f};
    if (starts("armelbow")) return {fore, fore, 0.f, side * 150.f, -4.f, 0.8f};
    if (starts("armlwr")) return {fore, hand, 0.5f, az, -6.f, 0.95f};
    if (starts("wrist")) return {fore, hand, 0.92f, az, -8.f, 0.65f};
    if (starts("hand")) return {fore, hand, 1.25f, side * 80.f, -12.f, 0.65f};
    if (starts("legsleeve")) return {calf, calf, 0.f, side * 60.f, -4.f, 2.2f};
    if (starts("legupr")) return {thigh, calf, 0.5f, az, -4.f, 1.25f};
    if (starts("legknee")) return {calf, calf, 0.f, has("bck") ? 180.f : side * 10.f, -6.f, 0.9f};
    if (starts("leglwr")) return {calf, foot, 0.5f, az, -6.f, 1.2f};
    if (starts("ankle")) return {calf, foot, 0.92f, az, -12.f, 0.8f};
    if (starts("feet")) return {foot, foot, 0.f, side * 25.f, -35.f, 0.85f};
    return {kBPelvis, kBNeck, 0.4f, 0.f, -4.f, 2.6f};
}
// Where the body hides the tattoo when you stand (the inside of an arm, the ribs): the parlour's own customer pose from the waist up,
// held still while you go on standing (the customer sits, and there is no chair here)
// (scripted@businesses@store@generic@tattoos@shp_ts_ig1_tattoo_sequence@x@arms, <side>_arm_inner_<name>).
TatPose tatPose(const std::string& n) {
    const auto starts = [&n](const char* w) { return n.rfind(w, 0) == 0; };
    const bool inn = n.find("inn") != std::string::npos;
    const std::string side = n.find("lt") != std::string::npos ? "left" : "right", who = g_here.jason ? "jason" : "lucia";
    const uint32_t arms = g_here.jason ? 0x7B22B124u : 0x04C245AAu;
    if (((starts("arm") || starts("wrist")) && inn) || starts("ribs")) return {arms, util::joaat((side + "_arm_inner_" + who).c_str())};
    return {};
}
// A piercing's place by its name: the part of the head, and the side ("Left Brow Bar", "Right Helix & Flat Set").
TatView pierceView(const std::string& n) {
    const auto has = [&n](const char* w) { return n.find(w) != std::string::npos; };
    const float side = has("Right") ? -1.f : 1.f;
    if (has("Brow")) return {kBHead, kBHead, 0.03f, side * 25.f, -2.f, 0.45f};
    if (has("Nose") || has("Septum")) return {kBHead, kBHead, 0.f, 15.f, 4.f, 0.4f};
    if (has("Medusa") || has("Beauty Mark") || has("Lip")) return {kBHead, kBHead, -0.035f, has("Medusa") ? 0.f : side * 20.f, 0.f, 0.4f};
    return {kBHead, kBHead, 0.f, side * 80.f, -2.f, 0.5f};  // the ears
}
// The hairstyles with a part of their own for tied back (the way a parlour wears long hair), sorted.
const uint32_t kHairTies[] = {
    0x0099FBBC, 0x04978C49, 0x0532D9D4, 0x07F3877B, 0x090CCD62, 0x0A04CD26, 0x0C517518, 0x140A2F46, 0x1A13788B,
    0x1B4DBFC8, 0x211EC1B3, 0x29C6BDA7, 0x3B76E107, 0x43404776, 0x4BCCDD45, 0x4C4ECAE2, 0x4C940760, 0x4FB4048F,
    0x4FDCECF8, 0x5063C02A, 0x59A05B59, 0x59A58B7F, 0x629185D4, 0x645AA814, 0x73DC9FB7, 0x8092D98E, 0x89A8D826,
    0x89D3BD7C, 0x8EFB448A, 0x8F9032D6, 0x9121FB18, 0x935C3E48, 0x990817B3, 0x99F3DAD5, 0x9AB945D0, 0xA16F66BC,
    0xA187DEC1, 0xA1D959D6, 0xA6BEB8F3, 0xAE3555CF, 0xB213371A, 0xB82FE78D, 0xB85B7B98, 0xBF9D1D54, 0xC0C178E0,
    0xC3AEC1FA, 0xC803C0B1, 0xC81A2FCB, 0xCAD7DF59, 0xCC198669, 0xCDB118A2, 0xD037834B, 0xD6B0B4D1, 0xD7C5362A,
    0xDEEA2F5C, 0xE177AC06, 0xE5B081A3, 0xEAC54D48, 0xF002201B, 0xF1CC5E21, 0xF2DD4D8D, 0xF627EE5C, 0xF7D5F3DE,
    0xFBE074E4, 0xFC0BF729, 0xFDC422D2, 0xFE4ADA00, 0xFF092F84,
};
uint32_t hairTied(uint32_t own) { return std::binary_search(std::begin(kHairTies), std::end(kHairTies), own) ? 0xC9DA2588u : 0u; }
// The menu is browsed with the hair up, so none falls over the head, the neck and the back : put on before it
// opens and yours back after it (wardrobe::shopHairUp / shopDressed). Yours is tied back when it can be; this is for the rest.
uint32_t hairUpFor(uint32_t own) {
    const std::string n = wardrobe::pieceName(own);
    const auto has = [&n](const char* w) { return n.find(w) != std::string::npos; };
    if (!g_here.jason) return has("Buzz") || has("Pixie") || has("Top Knot") || has("Topknot") ? 0u : 0x96AA2F0Du;  // High Top Knot
    for (const char* w : {"Mullet", "Long", "Mid Length", "Shaggy", "Curtain", "Flow", "Tuck", "Skullet", "Braid", "Wavy", "Waves", "Center Part", "Rear Knot", "Rock Star"})
        if (has(w) && !has("Top Knot")) return 0xAB945CBEu;  // Undercut Top Knot
    return 0u;  // short: nothing in the way
}
}  // namespace nativeWardrobe
#endif
