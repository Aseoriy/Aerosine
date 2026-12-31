// The open menu's key presses kept from the game's window in a native build (src/menu_press.h, #574).
// The game here counts presses as Tequila 0.8.1's native version does (native/crates/tequila-input/src/keys.rs): what is
// down, and a press its window heard of that no frame has shown yet is shown in the next one.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\menu_press_test.cpp /Fe:build\menu_press_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/menu_press_test.cpp -o build/menu_press_test
#include "../src/menu_press.h"
#include <cstdio>
#include <set>

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) {
    ok ? ++g_pass : ++g_fail;
    if (!ok) std::printf("FAILED: %s\n", what);
}

constexpr int kUp = 0x26, kDown = 0x28, kEnter = 0x0D, kW = 0x57, kAlt = 0x12;

struct Game {
    std::set<int> pressed;  // presses no frame has shown
    int downs = 0, ups = 0;
    void keyDown(int vk, bool repeat) {
        ++downs;
        if (!repeat) pressed.insert(vk);
    }
    void keyUp(int) { ++ups; }
    bool frame(int vk, bool down) {  // is vk shown to the game in this frame?
        const bool shown = down || pressed.count(vk) != 0;
        pressed.erase(vk);
        return shown;
    }
};

// The keyboard, Kerosene's guard in front of the window, and the game behind it.
struct Rig {
    menupress::Keeper keeper;
    Game game;
    bool guard = true;
    std::set<int> menu;  // the keys the open menu asks for now
    void down(int vk, bool repeat = false, bool alt = false) {
        if (guard && keeper.keyDown(vk, repeat, alt, menu.count(vk) != 0)) return;
        game.keyDown(vk, repeat);
    }
    void up(int vk) {
        if (guard && keeper.keyUp(vk)) return;
        game.keyUp(vk);
    }
};

int main() {
    {  // the problem: the held key is hidden from the game (its GetAsyncKeyState says up), the press still gets there
        Rig r;
        r.guard = false;
        r.menu = {kUp};
        r.down(kUp);
        check(r.game.frame(kUp, false), "without the guard: the game is shown Up although it's hidden (the phone opens)");
    }
    {
        Rig r;
        r.menu = {kUp, kDown, kEnter};
        for (int vk : {kUp, kDown, kEnter}) {
            r.down(vk);
            check(!r.game.frame(vk, false), "with the menu open its key isn't shown to the game");
            r.down(vk, true), r.down(vk, true);
            check(!r.game.frame(vk, false), "nor held down");
            r.up(vk);
            check(!r.game.frame(vk, false), "nor let go");
        }
        check(r.game.downs == 0 && r.game.ups == 0, "the window hears nothing of the menu's keys");
        r.down(kW);
        check(r.game.frame(kW, true), "W still walks with the menu open");
        r.up(kW);
        check(r.game.ups == 1, "and is let go");
    }
    {  // the press that closes the menu
        Rig r;
        r.menu = {kEnter};
        r.down(kEnter);
        r.menu.clear();
        r.down(kEnter, true);
        r.up(kEnter);
        check(r.game.downs == 0 && r.game.ups == 0, "a press kept as the menu closed stays kept to its release");
        r.down(kEnter);
        check(r.game.frame(kEnter, true), "the next one is the game's");
        r.up(kEnter);
        check(r.game.ups == 1, "with its release");
    }
    {  // held for the game since before the menu opened
        Rig r;
        r.down(kUp);
        r.game.frame(kUp, true);
        r.menu = {kUp};
        r.down(kUp, true);
        check(!r.game.frame(kUp, false), "a repeat alone is no press to the game");
        r.up(kUp);
        check(r.game.ups == 1, "a press the window got is let go there too: nothing sticks");
    }
    {  // the release never came: another window had the keyboard by then
        Rig r;
        r.menu = {kUp};
        r.down(kUp);
        r.keeper.clear();
        r.menu.clear();
        r.down(kUp);
        check(r.game.frame(kUp, true), "after the window lost the keyboard a new press is the game's");
        r.up(kUp);
        check(r.game.ups == 1, "with its release");
        Rig s;
        s.menu = {kUp};
        s.down(kUp);
        s.menu.clear();
        s.down(kUp);
        check(s.game.frame(kUp, true), "and so is a new press after a release that was lost");
        s.up(kUp);
        check(s.game.ups == 1, "with its release too");
    }
    {  // with Alt: the window's (Alt+Enter, Alt+F4), and Alt never looks as if pressed alone
        Rig r;
        r.menu = {kEnter};
        r.down(kAlt, false, true);
        r.down(kEnter, false, true);
        r.up(kEnter);
        r.up(kAlt);
        check(r.game.downs == 2 && r.game.ups == 2, "Alt+Enter reaches the window whole");
    }
    {
        menupress::Keeper k;
        check(!k.keyDown(-1, false, false, true) && !k.keyDown(256, false, false, true) && !k.keyUp(256), "no key: the window's");
    }
    std::printf("menu_press_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
