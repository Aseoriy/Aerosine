// Kerosene - Mod Shop Anywhere: the figures on the right and the preview follow each part.
#include "here_modshop.h"
#include "script_heap.h"

#if defined(_WIN32) && defined(_MSC_VER)
namespace nativeWardrobe {
namespace {
// Each shop's own script gets an event for every part that has been fitted; the menu's preview and its performance values wait for it.
// Here the story runs the menu and never gets that event: the values stayed at the first kit's and the preview went on after 5 s only
// (its own fallback timer, +0x124). So once a new preview is on its way, both are told as the event would do it.
constexpr uint32_t kVccPreviewIndex = 0x4773;
constexpr uint64_t kVccPreviewHash = 0xA00706BD41F792ACull;
constexpr uint32_t kVccValuesIndex = 0x1AA2;  // the values on the right: +0x80 the car, +0x94/+0x98 the ratings
constexpr uint64_t kVccValuesHash = 0x3C07A8C8F4DE43FAull;
uintptr_t g_vccPreview = 0;
uint32_t g_vccTimer = 0;  // the preview's fallback timer: a new one for every change
double g_vccChanged = 0, g_vccLook = 0;
int g_vccTold = 0;
uintptr_t vccFind(uintptr_t from, uintptr_t type, int depth, std::string* path) {
    for (uint32_t at = 8; at < 0x190; at += 8) {
        const auto o = read<uintptr_t>(from + at);
        if (!scriptheap::plausible(o)) continue;
        if ((read<uint64_t>(o) & kObjectTypeMask) == type) { *path = util::fmt("+%X", at) + *path; return o; }
        if (depth > 1)
            if (const auto r = vccFind(o, type, depth - 1, path)) { *path = util::fmt("+%X", at) + *path; return r; }
    }
    return 0;
}
}  // namespace
void vccValuesAnew() { g_vccPreview = 0; }
void vccValues(double now) {
    const auto script = currentStoryScript();
    const auto type = typeRecord(script.shared, kVccPreviewIndex, kVccPreviewHash);
    if (!type) return;
    if (!g_vccPreview || (read<uint64_t>(g_vccPreview) & kObjectTypeMask) != type) {
        g_vccPreview = 0;
        if (now < g_vccLook) return;
        g_vccLook = now + 0.5;
        std::string path;
        g_vccPreview = vccFind(read<uintptr_t>(g_vccCtl + 0x148), type, 2, &path);
        if (!g_vccPreview) return;
        g_vccTimer = 0;
        util::log("Mod Shop Anywhere: preview at %s", path.c_str());
    }
    const auto timer = read<uint32_t>(g_vccPreview + 0x124);
    if (timer && timer != g_vccTimer) { g_vccTimer = timer; g_vccChanged = now; g_vccTold = 0; }
    static constexpr double kAt[3] = {0.6, 1.2, 2.0};
    if (!g_vccTimer || g_vccTold >= 3 || now - g_vccChanged < kAt[g_vccTold]) return;
    const bool sent = jobs::post("Mod Shop Anywhere", [] {
        g_vccBusy = false;
        const auto s = currentStoryScript();
        const auto p = g_vccPreview;
        if (!s.shared || vmUncertain || !p || !isOfType(p, typeRecord(s.shared, kVccPreviewIndex, kVccPreviewHash))) return;
        // the event: the car and the part (nobody reads the part)
        const auto values = read<uint64_t>(p + 0xD0), carA = read<uint64_t>(p + 0xA8), carB = read<uint64_t>(p + 0xB0);
        bool ok = true;
        if (values && isOfType(values, typeRecord(s.shared, kVccValuesIndex, kVccValuesHash))) ok = callShared(0x826488, {values, carA, carB, 0});
        if (ok && g_vccTold >= 3 && read<uint32_t>(p + 0x124) == g_vccTimer) ok = callShared(0x935BAA, {p, carA, carB, 0});
        if (!ok) util::log("%s", "Mod Shop Anywhere: the values were not updated");
    });
    if (sent) g_vccBusy = true, ++g_vccTold;  // else the queue is full: again next frame
}
}  // namespace nativeWardrobe
#endif
