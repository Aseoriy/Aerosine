// 0.15.5 (#574): the open menu's key presses, kept from the game's window in a native build. Such a build shows the game
// what is held (GetAsyncKeyState, which pads.cpp filters) and also every press its window heard of (WM_KEYDOWN), so each
// arrow in the menu was a tap in the game: Up opened the phone. After UnexpectedRobot's pull request #558.
// Used by ui.cpp's guardProc, on the window's thread. Tested by tests/menu_press_test.cpp.
#pragma once
#include <atomic>

namespace menupress {
class Keeper {
    std::atomic<bool> kept_[256] = {};  // keys whose press was kept: their repeats and their release are too

public:
    // A key-down message. wanted: the open menu (or a Keep From Game binding) has the key now. true: keep it from the window.
    // A repeat goes where its press went, so the window never gets a press without its release, or the other way round.
    // With Alt held it's the window's: Alt+Enter, and an Alt that seems pressed alone would open the window's own menu.
    bool keyDown(int vk, bool repeat, bool alt, bool wanted) {
        if (vk < 0 || vk > 255) return false;
        if (!repeat) kept_[vk] = wanted && !alt;
        return kept_[vk];
    }
    bool keyUp(int vk) { return vk >= 0 && vk <= 255 && kept_[vk].exchange(false); }
    void clear() {  // the window lost the keyboard: the releases go elsewhere
        for (auto& k : kept_) k = false;
    }
};
}  // namespace menupress
