// Kerosene - what a training reward leaves of the health or stamina under the maximum (#617). No game here: tests/training_rewards_test.cpp.
//
// The game keeps two numbers for each: the maximum (attribute 30 or 31) and the rank under it (0 or 1). Its own rewards move both: what was
// missing from the maximum before is missing from the new one too.
#pragma once
#include <algorithm>

namespace training {
// The rank under a maximum that went from oldMax to newMax. -1: one of the numbers isn't known, so nothing is to be written.
inline int movedBase(int oldMax, int oldBase, int newMax) {
    if (oldMax < 1 || newMax < 0 || oldBase < 0)
        return -1;
    const int deficit = (std::max)(0, oldMax - oldBase);
    return (std::min)((std::max)(newMax - deficit, 0), newMax);
}
} // namespace training
