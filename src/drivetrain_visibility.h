#pragma once
#include <cstdint>
namespace drive {
struct HudVisibility {
    uint64_t last = 0, lastAdvance = 0, resume = 0;
    uint32_t clock = 0;
    bool visible(uint64_t now, uint32_t gameTime, bool map, bool gameplay) {
        if (now < last) *this = {};
        if (last && now - last > 230) resume = now + 65;
        if (!last || gameTime != clock) lastAdvance = now;
        last = now;
        clock = gameTime;
        // The game can stop dispatching plugin frames immediately after
        // processing the pause/map command. Omit the panel on that frame.
        if (map) resume = now + 250;
        return gameplay && now >= resume && now - lastAdvance < 120;
    }
};
namespace panel {
void publish(float x, float y, float width, float height);
void idle();
}
} // namespace drive
