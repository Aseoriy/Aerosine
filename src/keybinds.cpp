// Kerosene - Key Bindings (0.11.0): any key, a combination such as Alt+E, or two pad buttons run a menu row with the
// menu closed. From Gamen0ut's pull request #109, extended on merge: pad combos, every kind of row, Esc for no key, and
// no key shared with a hotkey or with ViceHook's own keys.
//
// Settings > Key Bindings > Add Binding: go to the row you want on any page (the footer says "Enter: Bind This Row";
// on a link, Right binds the page itself), press Enter, then the key, alone or with Ctrl, Alt and Shift held (Alt+E: a
// combination only runs with exactly those modifiers, so E and Alt+E can be two bindings), or hold one pad button and
// press another. From then on, with the menu closed, it does what Enter would do on the row: an action runs, a switch
// flips, a list steps to its next option (or does what Enter does on it), a number steps up (back to its lowest past
// its highest), and a link opens the menu on its page. A row that asks for a name or a key opens the menu on it.
//
// A binding works Always, On Foot or In a Vehicle, and with Keep From Game the game doesn't get its key while it can
// run, through the per-key keyboard filter that lets WASD through with the menu open (pads.cpp; a layer without one
// still gets the key). Pad buttons always reach the game too, as the hotkeys' do.
//
// A row is named by its page (ui::pageName: the page's image name, else its English title) and its English label
// (Item::key), so a language switch doesn't lose a binding and any page works, addon pages too. Kept in settings.ini as
// keybind.N=<[Ctrl+][Alt+][Shift+]key or none>|<pad combo or none>|<when>|<keep>|<page>|<row>|<page title>
// (settings.cpp keeps keys it doesn't own; #109's keybind.N=<key>|<when>|<keep>|<page title>|<row> is read too). UI fiber.
#include "kerosene.h"

namespace keybinds {
namespace {
constexpr const char* kPrefix = "keybind.";
constexpr int kMax = 30;
enum When { Always, OnFoot, InVehicle, WhenCount };
const char* const kWhenNames[] = {"Always", "On Foot", "In a Vehicle"};

struct Binding {
    int vk = 0;     // 0: no key
    int mods = 0;   // ui::kModCtrl | kModAlt | kModShift: held with the key
    int pad = 0;    // two pad buttons (ui::padComboName); 0: none
    int when = Always;
    bool keep = true;
    std::string page, row, title;  // ui::pageName of its page, the row's English label, the page's English title
};
std::vector<Binding> g_binds;
int g_menu = -1, g_editMenu = -1;
int g_edit = -1;          // the binding its page shows
int g_waitRow = -1;       // a key is being captured: 0 for the Key row (or a new binding), 1 for the Pad Combo row
bool g_keepWarned = false;

std::wstring path() { return util::dataDir() + L"settings.ini"; }
bool valid(int i) { return i >= 0 && i < int(g_binds.size()); }

std::string keyText(const Binding& b) { return b.vk ? ui::modsName(b.mods) + ui::bindKeyName(b.vk) : std::string(); }
std::string padText(const Binding& b) { return b.pad ? ui::padComboName(b.pad) : std::string(); }
// "Alt+E / RB + Y", "Alt+E", "RB + Y", "-"
std::string inputText(const Binding& b) {
    const std::string k = keyText(b), p = padText(b);
    if (!k.empty() && !p.empty()) return k + " / " + p;
    if (!k.empty()) return k;
    return p.empty() ? std::string("-") : p;
}
std::string describe(const Binding& b) {
    return i18n::tr(b.title.empty() ? b.page : b.title) + " > " + i18n::tr(b.row);
}

// "Ctrl+Alt+E" -> mods and key ("Num +" is a key of its own: only the known prefixes are modifiers).
void parseKey(const std::string& text, int* mods, int* vk) {
    std::string t = util::trim(text);
    *mods = 0;
    *vk = 0;
    if (util::lower(t) == "none" || t.empty()) return;
    static const std::pair<const char*, int> kPre[] = {{"ctrl+", ui::kModCtrl}, {"alt+", ui::kModAlt}, {"shift+", ui::kModShift}};
    for (bool more = true; more;) {
        more = false;
        const std::string low = util::lower(t);
        for (const auto& p : kPre) {
            const size_t n = strlen(p.first);
            if (low.size() > n && low.compare(0, n, p.first) == 0) {
                *mods |= p.second;
                t = t.substr(n);
                more = true;
                break;
            }
        }
    }
    *vk = ui::bindKeyFromName(t);
    if (!*vk) *mods = 0;
}
std::vector<std::string> modNames() {
    std::vector<std::string> v;
    for (int m = 0; m < 8; ++m) {
        const std::string n = ui::modsName(m);
        v.push_back(n.empty() ? "None" : n.substr(0, n.size() - 1));
    }
    return v;
}

std::string clean(std::string s) {
    for (char& c : s)
        if (c == '|' || c == '=' || c == '\n' || c == '\r') c = ' ';
    return s;
}

void save() {
    util::Ini ini;
    ini.load(path());
    std::vector<std::pair<std::string, std::string>> kept;
    for (auto& kv : ini.kv)
        if (kv.first.rfind(kPrefix, 0) != 0) kept.push_back(kv);
    ini.kv = std::move(kept);
    for (size_t i = 0; i < g_binds.size(); ++i) {
        const Binding& b = g_binds[i];
        ini.set(kPrefix + std::to_string(i + 1),
                (b.vk ? keyText(b) : std::string("none")) + "|" + (b.pad ? ui::padComboName(b.pad, true) : std::string("none")) +
                    "|" + std::to_string(b.when) + "|" + (b.keep ? "1" : "0") + "|" + clean(b.page) + "|" + clean(b.row) +
                    "|" + clean(b.title));
    }
    ini.save(path(), "# Aerosine settings (written by the menu; safe to edit while the game is closed)\n");
    settingsm::save();  // rewrites the file with its full header, keeping the keybind.* keys (it keeps keys it doesn't own)
}

// The page and row of a binding now: (page id, row index), or (-1, -1). Pages that build their rows when opened are
// built first, so the row is current (and there at all).
std::pair<int, int> locate(const Binding& b) {
    for (int pass = 0; pass < 2; ++pass) {
        for (int id = 0; id < ui::menuCount(); ++id) {
            ui::Menu& m = ui::get(id);
            if (ui::pageName(id) != b.page && m.title != b.page) continue;
            if (bool(m.rebuild) != (pass == 1)) continue;
            if (pass == 1) ui::rebuildMenu(id);
            for (size_t i = 0; i < m.items.size(); ++i)
                if (m.items[i].key == b.row) return {id, int(i)};
        }
    }
    return {-1, -1};
}

// A key a binding can't use: the emulator's or ViceHook's (reservedKey), a hotkey's (with any modifiers: the hotkey would
// run too), another binding's with the same modifiers (`except`: the one being changed), or W, A, S or D alone (you walk
// and drive with them).
bool keyTaken(int vk, int mods, int except, std::string* why) {
    std::string who;
    if (ui::reservedKey(vk, &who)) {
        *why = util::fmt(i18n::tr("%s is %s").c_str(), ui::bindKeyName(vk).c_str(), i18n::tr(who).c_str());
        return true;
    }
    if (settingsm::hotkeyUses(vk, why)) return true;
    if (input::keyUsed(vk, mods, why)) return true;  // an addon's hotkey (0.13.5)
    for (size_t i = 0; i < g_binds.size(); ++i)
        if (int(i) != except && g_binds[i].vk == vk && g_binds[i].mods == mods) {
            *why = util::fmt(i18n::tr("%s already runs %s").c_str(), keyText(g_binds[i]).c_str(), describe(g_binds[i]).c_str());
            return true;
        }
    if (!mods && (vk == 'W' || vk == 'A' || vk == 'S' || vk == 'D')) {
        *why = util::fmt(i18n::tr("%s alone walks and drives: hold Ctrl, Alt or Shift with it").c_str(), ui::bindKeyName(vk).c_str());
        return true;
    }
    return false;
}
bool padTaken(int combo, int except, std::string* why) {
    if (settingsm::hotkeyUsesPad(combo, why)) return true;
    if (input::padUsed(combo, why)) return true;  // an addon's hotkey (0.13.5)
    for (size_t i = 0; i < g_binds.size(); ++i)
        if (int(i) != except && ui::padCombosClash(g_binds[i].pad, combo)) {
            *why = util::fmt(i18n::tr("%s already runs %s").c_str(), padText(g_binds[i]).c_str(), describe(g_binds[i]).c_str());
            return true;
        }
    return false;
}

// Captures a key or two pad buttons for binding `index` (-1: the new binding `fresh`), then saves it. `row`: 0 the Key
// row, 1 the Pad Combo row (what Esc clears). Esc on a new binding, Backspace or B alone: nothing changes.
// again: the button that was just asked about (ui::askLoneButton).
void askKey(int index, int row, Binding fresh, bool again = false) {
    g_waitRow = row;
    g_edit = index;
    if (!again)
        util::notify("Press the key for %s (Ctrl, Alt or Shift too), or hold one pad button and press another. Esc: no key, "
                     "Backspace: cancel",
                     describe(index < 0 ? fresh : g_binds[size_t(index)]).c_str());
    ui::captureAnyKey([index, row, fresh](int got) mutable {
        g_waitRow = -1;
        if (index >= 0 && !valid(index)) return ui::refresh();  // deleted meanwhile
        if (!got || (got == ui::kCaptureClear && index < 0)) {
            util::notify(index < 0 ? "Key binding cancelled" : "Key binding unchanged");
            return ui::refresh();
        }
        Binding& b = index < 0 ? fresh : g_binds[size_t(index)];
        std::string why;
        if (got == ui::kCaptureClear) {  // Esc: this row's input goes
            if (row == 1) b.pad = 0;
            else b.vk = 0, b.mods = 0;
            save();
            util::notify(b.vk || b.pad ? "%s: now %s" : "%s: no key or pad combo (it does nothing until you give it one)",
                         describe(b).c_str(), inputText(b).c_str());
            return ui::refresh();
        }
        if (got & ui::kPadCaptured) {
            const int combo = got & 0xFFFF;
            if (padTaken(combo, index, &why)) {
                util::notify("%s: pick another", why.c_str());
                return ui::refresh();
            }
            if (ui::askLoneButton(combo)) return askKey(index, row, fresh, true);  // 0.15.5
            b.pad = combo;
        } else {
            const int mods = ui::capturedMods();
            if (keyTaken(got, mods, index, &why)) {
                util::notify("%s: pick another key", why.c_str());
                return ui::refresh();
            }
            b.vk = got;
            b.mods = mods;
        }
        if (index < 0) {
            g_binds.push_back(fresh);
            g_edit = int(g_binds.size()) - 1;
        }
        save();
        const Binding& s = g_binds[size_t(g_edit)];
        util::log("keybinds: %s runs %s (%s|%s)", inputText(s).c_str(), describe(s).c_str(), s.page.c_str(), s.row.c_str());
        util::notify("%s now runs %s", inputText(s).c_str(), describe(s).c_str());
        ui::refresh();
    });
    ui::refresh();
}

void startAdd() {
    if (int(g_binds.size()) >= kMax) return util::notify("At most %d key bindings: delete one first", kMax);
    util::notify("Go to the row you want, on any page, and press Enter (Right on a link binds its page)");
    ui::pickRow([](int menu, int index) {
        const ui::Menu& m = ui::get(menu);
        if (index < 0 || index >= int(m.items.size())) return;
        const ui::Item& it = m.items[size_t(index)];
        if (menu == g_menu || menu == g_editMenu) return util::notify("Key Bindings' own rows can't be bound");
        if (!ui::runnable(it) || it.key.empty())
            return util::notify("%s can't be bound: it only shows something", it.label.c_str());
        // 0.15.0 (#411): a key on such a row opened its page and waited for a key each time, instead of doing what it says.
        if (it.hotkeyRow >= 0) return util::notify("%s is a hotkey: press Enter on its row and pick the key there", it.label.c_str());
        if (!it.offWhy.empty()) return util::notify("%s: %s", it.label.c_str(), it.offWhy.c_str());  // 0.15.0: off, and why
        if (it.badge == ui::Badge::NA) return util::notify("%s: not available in this game build", it.label.c_str());
        Binding b;
        b.page = ui::pageName(menu);
        b.title = m.title;
        b.row = it.key;
        ui::push(g_menu);
        askKey(-1, 0, b);
    });
    ui::pop();  // back where you came from, to go and find the row
}

bool inVehicle() { return game::vehicle().valid(); }
}  // namespace

bool keyUsed(int vk, int mods, std::string* who) {
    if (vk <= 0) return false;
    for (const Binding& b : g_binds)
        if (b.vk == vk && (mods < 0 || b.mods == mods)) {
            if (who) *who = util::fmt(i18n::tr("%s runs %s").c_str(), keyText(b).c_str(), describe(b).c_str());
            return true;
        }
    return false;
}
int padCombos(int* out, int max) {
    int n = 0;
    for (const Binding& b : g_binds)
        if (b.pad && n < max) out[n++] = b.pad;
    return n;
}
bool padUsed(int combo, std::string* who) {
    if (combo <= 0) return false;
    for (const Binding& b : g_binds)
        if (ui::padCombosClash(b.pad, combo)) {
            if (who) *who = util::fmt(i18n::tr("%s runs %s").c_str(), padText(b).c_str(), describe(b).c_str());
            return true;
        }
    return false;
}

void load() {
    util::Ini ini;
    ini.load(path());
    g_binds.clear();
    for (const auto& kv : ini.kv) {
        if (kv.first.rfind(kPrefix, 0) != 0) continue;
        const std::vector<std::string> f = util::split(kv.second, '|');
        Binding b;
        size_t at = 0;
        if (f.size() == 5) {  // #109's: key|when|keep|page title|row
            parseKey(f[0], &b.mods, &b.vk);
            at = 1;
            b.title = util::trim(f[3]);
            b.page = b.title;
        } else if (f.size() >= 6) {  // key|pad|when|keep|page|row[|page title]
            parseKey(f[0], &b.mods, &b.vk);
            const std::string p = util::lower(util::trim(f[1]));
            b.pad = p.empty() || p == "none" ? 0 : ui::padComboFromName(p);
            at = 2;
            b.page = util::trim(f[4]);
            b.title = f.size() >= 7 ? util::trim(f[6]) : b.page;
        } else {
            util::log("keybinds: %s = %s isn't a key binding; skipped", kv.first.c_str(), kv.second.c_str());
            continue;
        }
        b.when = std::max(0, std::min(int(WhenCount) - 1, atoi(f[at].c_str())));
        b.keep = util::trim(f[at + 1]) != "0";
        b.row = util::trim(f[f.size() == 5 ? 4 : 5]);
        if (b.page.empty() || b.row.empty()) continue;
        if (int(g_binds.size()) >= kMax) {
            util::log("keybinds: more than %d bindings in settings.ini; the rest are skipped", kMax);
            break;
        }
        // A key or combo something else took since (an edited file, ViceHook's reload moved onto it): this binding
        // gives it up, said once, so the two never both run.
        std::string why;
        if (b.vk && keyTaken(b.vk, b.mods, int(g_binds.size()), &why)) {
            util::log("keybinds: %s: %s; the binding keeps no key", kv.first.c_str(), why.c_str());
            util::toast("Key binding %s: %s", describe(b).c_str(), why.c_str());
            b.vk = b.mods = 0;
        }
        if (b.pad && padTaken(b.pad, int(g_binds.size()), &why)) {
            util::log("keybinds: %s: %s; the binding keeps no pad combo", kv.first.c_str(), why.c_str());
            b.pad = 0;
        }
        g_binds.push_back(b);
    }
    if (!g_binds.empty()) util::log("keybinds: %zu binding(s) loaded", g_binds.size());
}

int buildMenu() {
    g_menu = ui::create("Key Bindings", "key_bindings");
    g_editMenu = ui::create("Key Binding", "key_binding");
    ui::get(g_menu).remember = false;  // saved by save() itself
    ui::get(g_editMenu).remember = false;
    ui::get(g_menu).newIn = "0.11.0";

    ui::get(g_menu).rebuild = [](ui::Menu& m) {
        m.action("Add Binding",
                 "Put any menu row on a key, a combo like Alt+E, or two pad buttons. Press this, pick the row "
                 "(Enter), then press the key. With the menu closed it does what Enter does there.",
                 [] { startAdd(); })
            .val([] {
                if (ui::pickingRow()) return i18n::tr("Pick a row...");
                if (g_waitRow >= 0 && g_edit < 0 && ui::capturingKey()) return ui::captureText();
                return util::fmt("%zu / %d", g_binds.size(), kMax);
            });
        for (size_t i = 0; i < g_binds.size(); ++i) {
            const Binding& b = g_binds[i];
            m.link(inputText(b) + "  " + describe(b), g_editMenu,
                   "Change its key or pad combo, when it works, whether the game still gets the key, or delete it.",
                   [i] { g_edit = int(i); })
                .saveAs("binding " + std::to_string(i + 1))
                .val([i] { return valid(int(i)) ? i18n::tr(kWhenNames[g_binds[i].when]) : std::string(); });
        }
        if (g_binds.empty()) m.info("No key bindings yet", "Add Binding above.");
        m.info("How They Run", "Works with the menu closed: an action runs, a switch flips, a list or number steps "
               "on, a link opens its page. A key already used by a hotkey, the emulator or ViceHook can't be used.");
    };

    ui::get(g_editMenu).rebuild = [](ui::Menu& m) {
        if (!valid(g_edit)) {
            m.info("No key binding", "Go back and pick one.");
            return;
        }
        Binding& b = g_binds[size_t(g_edit)];
        static int when = 0, mods = 0;
        static bool keep = true;
        when = b.when;
        keep = b.keep;
        mods = b.mods;
        m.info("Runs", "The row this binding runs, and its page.", [] { return valid(g_edit) ? describe(g_binds[size_t(g_edit)]) : std::string(); });
        m.action("Key", "Press this, then the key, holding Ctrl, Alt or Shift for a combination (Alt+E). Esc: no "
                 "key. Right clears it.",
                 [] { if (valid(g_edit)) askKey(g_edit, 0, Binding()); })
            .val([] {
                if (g_waitRow == 0 && ui::capturingKey()) return ui::captureText();
                if (!valid(g_edit)) return std::string();
                const std::string k = keyText(g_binds[size_t(g_edit)]);
                return k.empty() ? std::string("-") : k;
            })
            .right([] {
                if (!valid(g_edit)) return;
                Binding& x = g_binds[size_t(g_edit)];
                x.vk = x.mods = 0;
                save();
                util::notify("%s: no key", describe(x).c_str());
                ui::refresh();
            }, "Clear Key");
        m.list("Modifier", &mods, modNames(),
               "Keys held with it. E and Alt+E can run different rows; E alone still works while Shift is held to "
               "sprint.",
               [] {
                   if (!valid(g_edit)) return;
                   Binding& x = g_binds[size_t(g_edit)];
                   std::string why;
                   if (x.vk && keyTaken(x.vk, mods, g_edit, &why)) {
                       util::notify("%s: pick another", why.c_str());
                       mods = x.mods;
                       return;
                   }
                   x.mods = x.vk ? mods : 0;
                   if (!x.vk) mods = 0;
                   save();
               })
            .noWrap();
        m.action("Pad Combo", "Press this, then hold one pad button and press another (B alone cancels). Esc: no "
                 "combo. Right clears it. The two buttons don't reach the game.",
                 [] { if (valid(g_edit)) askKey(g_edit, 1, Binding()); })
            .val([] {
                if (g_waitRow == 1 && ui::capturingKey()) return ui::captureText();
                if (!valid(g_edit)) return std::string();
                const std::string p = padText(g_binds[size_t(g_edit)]);
                return p.empty() ? std::string("-") : p;
            })
            .right([] {
                if (!valid(g_edit)) return;
                Binding& x = g_binds[size_t(g_edit)];
                x.pad = 0;
                save();
                util::notify("%s: no pad combo", describe(x).c_str());
                ui::refresh();
            }, "Clear Pad Combo");
        m.list("When", &when, {kWhenNames[0], kWhenNames[1], kWhenNames[2]},
               "Always, only on foot, or only in a vehicle. Lets one key do two things: E runs your row in a vehicle "
               "and stays the game's E on foot.",
               [] {
                   if (!valid(g_edit)) return;
                   g_binds[size_t(g_edit)].when = when;
                   save();
               });
        m.toggle("Keep From Game", &keep,
                 "On: the game doesn't get the key while the binding can run, so it only runs your row. Needs the "
                 "layer's keyboard filter; without one the game always gets it.",
                 [] {
                     if (!valid(g_edit)) return;
                     g_binds[size_t(g_edit)].keep = keep;
                     save();
                 });
        m.action("Try It", "Runs the row now, as the binding would.", [] {
            if (!valid(g_edit)) return;
            const Binding b = g_binds[size_t(g_edit)];
            const auto at = locate(b);
            if (at.first < 0 || !ui::runRow(at.first, at.second))
                util::notify("%s isn't in the menu now", describe(b).c_str());
        });
        m.action("Delete Binding", "Removes this key binding.", [] {
            if (!valid(g_edit)) return;
            util::notify("%s no longer bound (%s)", describe(g_binds[size_t(g_edit)]).c_str(), inputText(g_binds[size_t(g_edit)]).c_str());
            g_binds.erase(g_binds.begin() + g_edit);
            g_edit = -1;
            save();
            ui::pop();
        });
    };
    return g_menu;
}

void tick(double) {
    if (g_binds.empty() || ui::isOpen() || ui::textInputActive() || ui::capturingKey() || ui::pickingRow()) return;
    // Spooner Mode (0.12.0, Kyuhl's #106) has the keyboard: G, F, C, V, T and the rest are its own there, so a binding on
    // one of them (G for God Mode) would fire as well
    if (spooner::active()) return;
    // 0.13.5: an addon's own screen has the keyboard (input_capture): its keys are that screen's
    if (input::keyboardCaptured()) return;
    bool anyWhen = false;
    for (const Binding& b : g_binds) anyWhen = anyWhen || b.when != Always;
    const bool vehicle = anyWhen && inVehicle();
    const int modsNow = ui::modsNow();
    auto canRun = [&](const Binding& b) { return !((b.when == OnFoot && vehicle) || (b.when == InVehicle && !vehicle)); };
    for (const Binding& b : g_binds) {
        // Keep From Game: a plain key whenever the binding can run, a combination while its modifiers are held.
        if (!b.vk || !b.keep || !canRun(b) || (b.mods != 0 && modsNow != b.mods)) continue;
        if (!pads::blockKey(b.vk) && !g_keepWarned) {
            g_keepWarned = true;
            util::log("keybinds: no keyboard filter in this layer: Keep From Game can't keep %s from the game",
                      ui::bindKeyName(b.vk).c_str());
        }
    }
    // One row a frame (a row can rebuild pages). A key pressed with exactly a binding's modifiers runs that binding; a
    // key with no binding for the modifiers held runs its plain binding (E while Shift is held to sprint), so Alt+E and E
    // stay two bindings.
    int run = -1;
    for (size_t i = 0; i < g_binds.size() && run < 0; ++i) {
        const Binding& b = g_binds[i];
        if (!canRun(b)) continue;
        if ((b.vk && !noclip::ownsKey(b.vk) && ui::keyPressed(b.vk) && ui::keyMods(b.vk) == b.mods) || (b.pad && ui::padComboPressed(b.pad))) run = int(i);
    }
    for (size_t i = 0; i < g_binds.size() && run < 0; ++i) {
        const Binding& b = g_binds[i];
        if (!canRun(b) || !b.vk || b.mods || noclip::ownsKey(b.vk) || !ui::keyPressed(b.vk)) continue;
        const int held = ui::keyMods(b.vk);
        bool other = false;  // a binding for exactly the modifiers held (not runnable now): that press is its, not this one's
        for (const Binding& o : g_binds) other = other || (o.vk == b.vk && o.mods == held);
        if (!other) run = int(i);
    }
    if (run < 0) return;
    const Binding b = g_binds[size_t(run)];  // a copy: running the row can change the bindings
    const auto at = locate(b);
    util::log("keybinds: %s -> %s%s", inputText(b).c_str(), describe(b).c_str(), at.first < 0 ? " (not in the menu now)" : "");
    if (at.first < 0) return util::notify("%s: %s isn't in the menu now", inputText(b).c_str(), describe(b).c_str());
    // 0.15.0 (#411): one saved before on Open / Close Menu opens the menu, as its name says, not the page to change its key.
    if (ui::get(at.first).items[size_t(at.second)].hotkeyRow == int(ui::Hotkey::Menu)) return ui::open();
    ui::runRow(at.first, at.second);
}

}  // namespace keybinds
