// Kerosene - notification sizes on any screen (0.14.1, Paladin173's pull request #334).
// Notifications' default width and side padding were fractions of the whole screen width while their text isn't, so on
// a screen wider than 16:9 they grew (576 px at 16:9, 768 px at 21:9, 1,152 px at 32:9 on a 1080-line screen) with the
// same text inside. Wider than 16:9 they're scaled against a 16:9 screen; 16:9 and narrower are as before. A theme's own
// notify width and padding, and a menu width given in pixels, are already right on any screen and stay as they are.
// Header-only so tests/toast_layout_test.cpp checks the numbers without the game.
#pragma once

#include <algorithm>

namespace ui {
inline float toastAspectScale(float aspect) {
    return std::min(1.f, (16.f / 9.f) / aspect);
}

inline float defaultToastWidth(float menuWidth, float aspect, bool menuInPixels) {
    const float scale = toastAspectScale(aspect);
    const float menuScale = menuInPixels ? 1.f : scale;
    return std::max(0.20f * scale, std::min(0.34f * scale, menuWidth * 1.2f * menuScale));
}

inline float defaultToastPadding(float padding, float aspect) {
    return padding * toastAspectScale(aspect);
}
}  // namespace ui
