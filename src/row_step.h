// Kerosene - a number row's Left, Right and Enter, without the game, so tests/row_step_test.cpp runs it.
//
// 0.15.0: an addon may give a row any range. From -2,147,483,648 to 2,147,483,647 one step more wrapped around to the other
// end, and with an endless range the first press made the number "nan" for good.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace rowstep {
constexpr int kToStart = -(1 << 30);  // as DIR: back to the least (Enter on the most)

inline int stepInt(int v, int dir, int step, int least, int most) {
    return int(std::clamp(int64_t(v) + int64_t(dir) * step, int64_t(least), int64_t(most)));
}
inline bool lastInt(int v, int step, int most) { return int64_t(v) + step > most; }

inline float stepFloat(float v, int dir, float step, float least, float most) {
    if (dir == kToStart) return least;
    // On the grid from the least, so 0.1 ten times is 1. Past 2^23 steps a float can't count them: from the value then.
    const float k = std::round((v - least) / step);
    v = std::fabs(k) < 8388608.f ? least + (k + float(dir)) * step : v + float(dir) * step;
    if (v >= most - step * 0.01f) v = most;
    if (v <= least + step * 0.01f) v = least;
    return v;
}
inline bool lastFloat(float v, float step, float most) { return v >= most - step * 0.01f; }

// How full the row's bar is, 0 to 1.
inline float share(double v, double least, double most) { return most > least ? float((v - least) / (most - least)) : 0.f; }
}  // namespace rowstep
