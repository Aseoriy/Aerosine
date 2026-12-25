// The Main Menu stays at the bottom of the menu's pages (0.15.0, #411, src/menu_stack.h), so Back always leads to it.
#include "../src/menu_stack.h"

#include <cstdio>
#include <vector>

namespace {
constexpr int kHotkeys = 7, kSearch = 9;
struct Menu {
    bool fixed;
    std::vector<int> nav;
    bool open = false;
    int current() const { return nav.empty() ? -1 : nav.back(); }
    // ui::push, ui::open, ui::pop
    void push(int id) {
        if (fixed && menustack::homeFirst(nav.size(), id)) push(menustack::kHome);
        nav.push_back(id);
    }
    void openMenu() {
        if (nav.empty()) push(menustack::kHome);
        open = true;
    }
    void back() {
        if (nav.size() > 1) nav.pop_back();
        else open = false;
    }
    // ui::runRow on a row that waits for a key (Hotkeys), or whose action opens a page itself (`opens`)
    void runRow(int page, int opens = -1) {
        const std::size_t before = nav.size();
        if (opens >= 0) push(opens);
        const bool opened = nav.size() > before;
        if (open) return;
        if (!opened && current() != page) push(page);
        if (nav.empty()) push(menustack::kHome);
        open = true;
    }
    bool backReachesHome() {
        for (int i = 0; i < 10 && open; ++i) {
            if (current() == menustack::kHome) return true;
            back();
        }
        return false;
    }
};
}  // namespace

int main() {
    int failed = 0;
    auto check = [&](bool ok, const char* what) {
        printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        failed += !ok;
    };
    {   // as 0.11.0 to 0.14.5 did it: the report
        Menu m{false, {}};
        m.runRow(kHotkeys);
        check(m.nav == std::vector<int>{kHotkeys}, "before: a binding on a Hotkeys row, menu never opened: Hotkeys is the bottom page");
        check(!m.backReachesHome() && !m.open, "before: Back only closes the menu");
        m.openMenu();
        check(m.current() == kHotkeys && !m.backReachesHome(), "before: opened again, still Hotkeys and no way out");
    }
    {
        Menu m{true, {}};
        m.runRow(kHotkeys);
        check(m.open && m.nav == std::vector<int>{menustack::kHome, kHotkeys}, "now: Hotkeys opens with the Main Menu under it");
        check(m.backReachesHome(), "now: Back leads to the Main Menu");
        m.back();
        check(!m.open && m.current() == menustack::kHome, "now: Back there closes the menu");
        m.openMenu();
        check(m.current() == menustack::kHome, "now: it opens on the Main Menu again");
    }
    {   // an action that opens a page of its own
        Menu m{true, {}};
        m.runRow(kHotkeys, kSearch);
        check(m.nav == std::vector<int>{menustack::kHome, kSearch} && m.backReachesHome(), "a row that opens its own page: Main Menu under it");
    }
    {   // what worked before still does
        Menu m{true, {}};
        m.openMenu();
        check(m.nav == std::vector<int>{menustack::kHome}, "a normal first open: the Main Menu, once");
        m.push(kHotkeys);
        check(m.nav.size() == 2 && m.current() == kHotkeys, "a page opened from it: one more");
        m.open = false;
        m.runRow(kHotkeys);
        check(m.nav.size() == 2, "a binding on the page that's already there adds nothing");
        Menu h{true, {}};
        h.runRow(menustack::kHome);
        check(h.nav == std::vector<int>{menustack::kHome}, "a binding on a Main Menu row: the Main Menu, once");
    }
    printf("%s\n", failed ? "FAILED" : "all passed");
    return failed ? 1 : 0;
}
