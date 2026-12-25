// Kerosene - the menu's stack of open pages: the Main Menu is always at the bottom. No game here:
// tests/menu_stack_test.cpp.
//
// 0.15.0 (#411): Back leaves a page by taking it off the stack, and on the last one it closes the menu. A key binding
// used before the menu had been opened once put its own page on the empty stack (Hotkeys, drawn as "MAIN MENU"), so Back
// only closed the menu and it opened there again until a restart.
#pragma once
#include <cstddef>

namespace menustack {
constexpr int kHome = 0;  // the Main Menu's page id
// Page `id` is about to open on a stack of `depth` pages: whether the Main Menu has to go under it first.
inline bool homeFirst(std::size_t depth, int id) { return depth == 0 && id != kHome; }
}  // namespace menustack
