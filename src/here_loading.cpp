// Kerosene - the Anywhere menus' loading: how much of their lists the game's scripts build in a frame follows the frames (load_pace.h).
#include "here.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>

namespace nativeWardrobe {
namespace {
loadPace::Usual g_usual;
loadPace::Pace g_pace;
struct Loading {
    CodeSet* set = nullptr;   // the numbers that follow the pace: from its second value on the points, and with slots its first one too
    std::string what;
    bool slots = false, shown = false;
    double since = 0, usual = 0, longest = 0;
    int frames = 0, first = 0, most = 0;
} g_load;
constexpr int kPointsPerSlot = 35;  // the game's own numbers: 350 points and 10 slots
uint32_t slotsFor(int points) { return uint32_t((std::min)((std::max)(points / kPointsPerSlot, 10), 200)); }
}  // namespace
void paceStart(CodeSet& set, const char* what, const loadPace::Limits& limits, bool slots) {
    set.off();
    g_load = {};
    g_load.set = &set;
    g_load.what = what;
    g_load.slots = slots;
    g_load.since = util::now();
    g_load.usual = g_usual.ms();
    const int points = g_pace.start(limits, g_load.usual);
    g_load.first = g_load.most = points;
    if (slots) set.values[0].ours = slotsFor(points);
    set.values[1].ours = set.values[2].ours = uint32_t(points);
}
void paceTick(double now, bool shown, bool quiet) {
    static double s_last = 0;
    const double ms = s_last > 0 ? (now - s_last) * 1000.0 : 0.0;
    s_last = now;
    if (!g_load.set || !g_load.set->code) {  // nothing loads
        g_load.set = nullptr;
        if (quiet) g_usual.add(ms);
        return;
    }
    if (!g_load.shown) {
        ++g_load.frames;
        g_load.longest = (std::max)(g_load.longest, ms);
        g_load.most = (std::max)(g_load.most, g_pace.points());
        if (shown) {  // lists still come while it is open: no faster than what went well so far
            g_load.shown = true;
            g_pace.settle();
            util::log("%s: loaded in %.2f s: %d frames, the longest %.0f ms (usually %.0f ms), %d to %d points a frame", g_load.what.c_str(), now - g_load.since,
                      g_load.frames, g_load.longest, g_load.usual, g_load.first, g_load.most);
        }
    }
    const int points = g_pace.next(ms, g_load.shown ? 0.0 : now - g_load.since);
    if (g_load.slots) g_load.set->change(0, slotsFor(points));
    g_load.set->change(1, uint32_t(points));
    g_load.set->change(2, uint32_t(points));
}
}  // namespace nativeWardrobe
#endif
