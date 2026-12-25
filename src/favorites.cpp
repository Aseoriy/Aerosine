// Kerosene - Favorites (0.13.0): your own shortlist of the menu's rows and pages, at the top of the Main Menu.
//
// = on any row of any page adds it (on a link: the page it opens) or takes it off again; Favorites > Add Favorite does
// the same by picking a row, for a pad. Up to kMax. On the Favorites page each one works as on its own page: a switch
// flips, a number or list steps with Left / Right, an action runs, a page opens (Back comes back to Favorites). Right on
// an action, a page or a text row goes to it in the menu instead (the page it's on, the row selected).
//
// A favorite is kept as where its row is (ui::RowRef): the links pressed from the Main Menu to its page, the page's name
// and the row's English label, so a language switch, rows added around it or a page moved within the menu don't lose
// it. A row behind a link that sets something up first (a vehicle category, a saved outfit) is shown by its name and
// reached as you would reach it: Enter goes there and does what Enter does on it, so what the link sets up is right. A
// row that isn't there any more (a saved item deleted, an older version's row) stays listed, dimmed, until you take it
// off.
//
// Organize Favorites: move them (or Shift+Up / Shift+Down on either page), give one a name of your own, take one or all
// off. Kept in settings.ini as favorite.N=<page>|<row>|<chain known: 1/0>|<your name>|<its name when added>|<link 1>|...
// (settings.cpp keeps keys it doesn't own). UI fiber.
//
// Things (0.13.0, expanded): = on a row that stands for one thing of a list (ui::Thing: a vehicle, a ped or animal, a
// weapon or unique variant, an item, a place, an animation) puts the thing itself on Favorites, wherever the row is: its
// category, a search, Search All's results. Each kind has its own page on Favorites, its rows made again by the module's
// own code (favorites::addKind), so a vehicle spawns, a weapon is given, a place is teleported to, as on its own page.
// Up to kThingMax of each kind, kept as favthing.N=<kind>|<id>|<its name when added>. All Switches On / Off turns every
// favorite switch on or off at once (the idea of lemonteaau's pull request #103).
#include "kerosene.h"

#include <set>

namespace favorites {
namespace {
constexpr const char* kPrefix = "favorite.";

struct Fav {
    ui::RowRef ref;
    std::string name;   // your own name for it (Rename), "" for the row's own
    std::string label;  // the row's name when it was added: shown when it can't be found now
};
std::vector<Fav> g_favs;
struct ThingFav { std::string kind, id, name; };
std::vector<ThingFav> g_things;
struct Kind {
    std::string kind, title, desc;
    std::function<bool(ui::Menu&, const std::string&)> row;
};
std::vector<Kind> g_kinds;
int g_kindMenu = -1, g_kindShown = -1;
constexpr const char* kThingPrefix = "favthing.";
const Kind* kindOf(const std::string& k) {
    for (const Kind& x : g_kinds)
        if (x.kind == k) return &x;
    return nullptr;
}
int thingIndex(const std::string& kind, const std::string& id) {
    for (size_t i = 0; i < g_things.size(); ++i)
        if (g_things[i].kind == kind && g_things[i].id == id) return int(i);
    return -1;
}
int thingCount(const std::string& kind) {
    int n = 0;
    for (const ThingFav& t : g_things) n += t.kind == kind;
    return n;
}
std::set<std::string> g_marks;  // "<page>|<row>" of each, for the menu's marks
int g_menu = -1, g_orgMenu = -1, g_itemMenu = -1;
int g_edit = -1;                // the favorite Organize's own page shows
double g_clearAskedAt = -1;     // Remove All: pressed once at this time (a second press within 3 s removes them)

std::wstring path() { return util::dataDir() + L"settings.ini"; }
std::string clean(std::string s) {
    for (char& c : s)
        if (c == '|' || c == '=' || c == '\n' || c == '\r') c = ' ';
    return s;
}
// A reference as it's kept (the separators settings.ini can't hold taken out), so a kept one and a row's compare equal.
ui::RowRef kept(ui::RowRef r) {
    r.page = clean(r.page);
    r.key = clean(r.key);
    for (std::string& k : r.chain) k = clean(k);
    return r;
}
std::string markOf(const std::string& page, const std::string& key) { return page + "|" + key; }
void remark() {
    g_marks.clear();
    for (const Fav& f : g_favs) g_marks.insert(markOf(f.ref.page, f.ref.key));
}
int indexOf(const ui::RowRef& r) {
    const ui::RowRef k = kept(r);
    for (size_t i = 0; i < g_favs.size(); ++i)
        if (g_favs[i].ref == k) return int(i);
    return -1;
}

void save() {
    util::Ini ini;
    ini.load(path());
    std::vector<std::pair<std::string, std::string>> others;
    for (auto& kv : ini.kv)
        if (kv.first.rfind(kPrefix, 0) != 0 && kv.first.rfind(kThingPrefix, 0) != 0) others.push_back(kv);
    ini.kv = std::move(others);
    for (size_t i = 0; i < g_favs.size(); ++i) {
        const Fav& f = g_favs[i];
        std::string v = f.ref.page + "|" + f.ref.key + "|" + (f.ref.chainKnown ? "1" : "0") + "|" + clean(f.name) + "|" + clean(f.label);
        for (const std::string& k : f.ref.chain) v += "|" + k;
        ini.set(kPrefix + std::to_string(i + 1), v);
    }
    for (size_t i = 0; i < g_things.size(); ++i) {
        const ThingFav& t = g_things[i];
        ini.set(kThingPrefix + std::to_string(i + 1), clean(t.kind) + "|" + clean(t.id) + "|" + clean(t.name));
    }
    ini.saveSoon(path(), "# Aerosine settings (written by the menu; safe to edit while the game is closed)\n");
    settingsm::save();  // its own header back; it keeps the favorite.* keys (it keeps keys it doesn't own)
    remark();
}

void load() {
    util::Ini ini;
    ini.load(path());
    std::vector<std::pair<int, Fav>> found;
    for (const auto& kv : ini.kv) {
        if (kv.first.rfind(kPrefix, 0) != 0) continue;
        const int n = atoi(kv.first.c_str() + strlen(kPrefix));
        const std::vector<std::string> p = util::split(kv.second, '|');
        if (n <= 0 || p.size() < 5 || p[0].empty() || p[1].empty()) {
            util::log("favorites: %s = %s isn't a favorite Aerosine can read: left out", kv.first.c_str(), kv.second.c_str());
            continue;
        }
        Fav f;
        f.ref.page = p[0];
        f.ref.key = p[1];
        f.ref.chainKnown = p[2] != "0";
        f.name = util::trim(p[3]);
        f.label = p[4];
        for (size_t i = 5; i < p.size(); ++i) f.ref.chain.push_back(p[i]);
        found.push_back({n, std::move(f)});
    }
    std::stable_sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    g_favs.clear();
    for (auto& kv : found) {
        if (int(g_favs.size()) >= kMax) {
            util::log("favorites: more than %d in settings.ini: the rest are left out", kMax);
            break;
        }
        if (indexOf(kv.second.ref) < 0) g_favs.push_back(std::move(kv.second));
    }
    std::vector<std::pair<int, ThingFav>> things;
    for (const auto& kv : ini.kv) {
        if (kv.first.rfind(kThingPrefix, 0) != 0) continue;
        const int n = atoi(kv.first.c_str() + strlen(kThingPrefix));
        const std::vector<std::string> p = util::split(kv.second, '|');
        if (n <= 0 || p.size() < 3 || p[0].empty() || p[1].empty()) continue;
        things.push_back({n, ThingFav{p[0], p[1], p[2]}});
    }
    std::stable_sort(things.begin(), things.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    g_things.clear();
    for (auto& kv : things)
        if (thingIndex(kv.second.kind, kv.second.id) < 0 && thingCount(kv.second.kind) < kThingMax) g_things.push_back(std::move(kv.second));
    remark();
    util::log("favorites: %d rows and pages, %d things", int(g_favs.size()), int(g_things.size()));
}

// "Player > Movement": the links pressed to reach the row's page, by the names the menu shows them by.
std::string pathOf(const ui::RowRef& r) {
    if (!r.chainKnown) {
        for (int id = 0; id < ui::menuCount(); ++id)
            if (ui::pageName(id) == r.page) return i18n::tr(ui::get(id).title);
        return r.page;
    }
    std::string out;
    int page = 0;
    for (const std::string& k : r.chain) {
        const ui::Item* link = nullptr;
        if (page >= 0 && page < ui::menuCount())
            for (const ui::Item& it : ui::get(page).items)
                if (it.type == ui::Type::Link && it.key == k) { link = &it; break; }
        out += (out.empty() ? "" : " > ") + (link ? link->label : i18n::tr(k));
        page = link ? link->target : -1;
    }
    return out.empty() ? i18n::tr("Main Menu") : out;
}

std::string shownName(const Fav& f, const ui::Item* row) {
    if (!f.name.empty()) return f.name;
    return row ? row->label : i18n::tr(f.label);
}

void goTo(const ui::RowRef& r) {
    if (!ui::goToRef(r, false)) util::notify("Couldn't find it in the menu: it may not be there now");
}

void add(const ui::RowRef& r, const std::string& label, bool page) {
    const std::string shown = i18n::tr(label);
    if (indexOf(r) >= 0) return util::notify("Already in Favorites: %s", shown.c_str());
    if (int(g_favs.size()) >= kMax)
        return util::notify("Favorites is full (%d): take one off first (= on it)", kMax);
    Fav f;
    f.ref = kept(r);
    f.label = label;
    g_favs.push_back(std::move(f));
    save();
    if (page) util::notify("Added the page %s to Favorites (%d / %d)", shown.c_str(), int(g_favs.size()), kMax);
    else util::notify("Added to Favorites (%d / %d): %s", int(g_favs.size()), kMax, shown.c_str());
}
void toggleThing(const ui::Thing& t, const std::string& label) {
    const Kind* k = kindOf(t.kind);
    const std::string kindName = k ? i18n::tr(k->title) : t.kind;
    const int i = thingIndex(t.kind, t.id);
    if (i >= 0) {
        g_things.erase(g_things.begin() + i);
        save();
        util::notify("Removed from Favorites > %s: %s", kindName.c_str(), label.c_str());
        return;
    }
    if (thingCount(t.kind) >= kThingMax)
        return util::notify("Favorites > %s is full (%d): take one off first (= on it)", kindName.c_str(), kThingMax);
    g_things.push_back(ThingFav{t.kind, t.id, label});
    save();
    util::notify("Added to Favorites > %s (%d): %s", kindName.c_str(), thingCount(t.kind), label.c_str());
}
// The favorite rows that are switches (live, on their pages now) turned on or off at once, through their own change code.
int setAllSwitches(bool on) {
    int changed = 0;
    for (const Fav& f : g_favs) {
        int at = -1;
        bool live = false;
        const int page = ui::findRef(f.ref, &at, &live);
        if (page < 0 || at < 0 || !live) continue;
        ui::Item& it = ui::get(page).items[size_t(at)];
        if (it.type != ui::Type::Toggle || !it.b || it.badge == ui::Badge::NA) continue;
        if (it.badge == ui::Badge::Exp && !ui::settings.experimental) continue;
        if (*it.b == on) continue;
        *it.b = on;
        if (it.fn) it.fn();
        ++changed;
    }
    return changed;
}
int switchCount() {
    int n = 0;
    for (const Fav& f : g_favs) {
        int at = -1;
        bool live = false;
        const int page = ui::findRef(f.ref, &at, &live);
        n += page >= 0 && at >= 0 && live && ui::get(page).items[size_t(at)].type == ui::Type::Toggle;
    }
    return n;
}

// What a row is, for Organize Favorites.
const char* kindOf(const ui::Item* row) {
    if (!row) return "Not found";
    switch (row->type) {
    case ui::Type::Link: return "Page";
    case ui::Type::Toggle: return "Switch";
    case ui::Type::Int: case ui::Type::Float: return "Number";
    case ui::Type::List: return "List";
    case ui::Type::Info: return "Info";
    default: return "Action";
    }
}
void remove(int i) {
    if (i < 0 || i >= int(g_favs.size())) return;
    const std::string name = g_favs[size_t(i)].name.empty() ? i18n::tr(g_favs[size_t(i)].label) : g_favs[size_t(i)].name;
    g_favs.erase(g_favs.begin() + i);
    save();
    util::notify("Removed from Favorites: %s", name.c_str());
}
bool move(int from, int to) {
    if (from < 0 || to < 0 || from >= int(g_favs.size()) || to >= int(g_favs.size()) || from == to) return false;
    Fav f = std::move(g_favs[size_t(from)]);
    g_favs.erase(g_favs.begin() + from);
    g_favs.insert(g_favs.begin() + to, std::move(f));
    save();
    return true;
}

// The row's English label (its key) for the current page's selected row, translated, as the name it was added under.
std::string selectedLabel() {
    const int sel = ui::selected();
    if (sel < 0) return std::string();
    const ui::Item& it = ui::get(ui::currentMenu()).items[size_t(sel)];
    return it.ref ? it.ref->key : it.key;
}

void buildFavorites(ui::Menu& m) {
    if (g_favs.empty() && g_things.empty()) {
        m.info("No favorites yet", "Press = on any row to add it here, or Shift+= to add the page you're on (up to "
               "50). = on a vehicle, ped, weapon, item, place or animation adds that thing to its own list.");
    }
    for (size_t i = 0; i < g_favs.size(); ++i) {
        const Fav& f = g_favs[i];
        auto ref = std::make_shared<const ui::RowRef>(f.ref);
        int at = -1;
        bool live = false, setup = false;
        const int page = ui::findRef(f.ref, &at, &live, &setup);
        const ui::Item* row = page >= 0 && at >= 0 ? &ui::get(page).items[size_t(at)] : nullptr;
        const std::string path = pathOf(f.ref);
        const std::string where = row && row->type == ui::Type::Link ? util::fmt(i18n::tr("A page, in %s.").c_str(), path.c_str())
                                                                     : util::fmt(i18n::tr("In %s.").c_str(), path.c_str());
        const std::string name = shownName(f, row);
        if (row && live) {  // the row itself, working here
            ui::Item copy = *row;
            copy.ref = ref;
            copy.label = name;
            copy.desc = where + " " + row->desc;
            copy.newIn = nullptr;
            copy.remember = false;
            if (!copy.adjustable() && !copy.onRight) {
                copy.onRight = [r = f.ref] { goTo(r); };
                copy.rightHint = "Go To";
            }
            m.items.push_back(std::move(copy));
            continue;
        }
        if (page >= 0 && (row || setup)) {
            // Behind a link that sets something up (a category): Enter goes there as you would and does what Enter does.
            m.items.emplace_back();
            ui::Item& it = m.items.back();
            it.type = ui::Type::Action;
            it.label = name;
            it.key = f.ref.key;
            it.desc = where + " " + i18n::tr("Enter goes there and uses it; Right only goes there.") + (row ? " " + row->desc : "");
            it.fn = [r = f.ref] {
                if (!ui::goToRef(r, true)) util::notify("Couldn't find it in the menu: it may not be there now");
            };
            it.onRight = [r = f.ref] { goTo(r); };
            it.rightHint = "Go To";
            it.value = [] { return i18n::tr("Go"); };
            it.ref = ref;
            it.remember = false;
            if (row) m.offIf(row->offWhy);  // 0.15.0: off there, so off here, for the same reason
            continue;
        }
        m.items.emplace_back();  // gone: listed until it's taken off
        ui::Item& it = m.items.back();
        it.type = ui::Type::Info;
        it.label = name;
        it.key = f.ref.key;
        it.desc = where + " " + i18n::tr("Not in the menu now (a saved item deleted, or a row of another version). = takes it off.");
        it.value = [] { return i18n::tr("Not found"); };
        it.ref = ref;
        it.remember = false;
    }
    // Things, a page for each kind that has any.
    for (size_t k = 0; k < g_kinds.size(); ++k) {
        const int n = thingCount(g_kinds[k].kind);
        if (!n) continue;
        const int idx = int(k);
        m.link(i18n::tr(g_kinds[k].title), g_kindMenu, g_kinds[k].desc, [idx] { g_kindShown = idx; })
            .val([n] { return util::fmt("%d", n); });
    }
    if (switchCount() > 1) {
        m.action("All Switches On", "Turns on every switch in Favorites (EXP ones only with Experimental Features "
                 "on).", [] {
            const int n = setAllSwitches(true);
            util::notify(n ? "Turned on %d switches" : "Every favorite switch is on already", n);
            ui::refresh();
        });
        m.action("All Switches Off", "Turns every switch on Favorites off.", [] {
            const int n = setAllSwitches(false);
            util::notify(n ? "Turned off %d switches" : "Every favorite switch is off already", n);
            ui::refresh();
        });
    }
    m.action("Add Favorite...", "Go to any row and press Enter to add it (Right on a page's row adds the page). "
             "Quicker: = on any row, Shift+= for the page you're on.", [] {
        if (int(g_favs.size()) >= kMax) return util::notify("Favorites is full (%d): take one off first (= on it)", kMax);
        util::notify("Go to the row and press Enter (Right on a page's row adds the page)");
        ui::pickRow([](int, int) {
            ui::RowRef r;
            if (!ui::currentRef(&r)) return util::notify("That row can't be a favorite");
            const ui::Item& it = ui::get(ui::currentMenu()).items[size_t(ui::selected())];
            add(r, selectedLabel(), it.type == ui::Type::Link);
        });
        ui::pop();
    })
        .val([] { return util::fmt("%d / %d", int(g_favs.size()), kMax); });
    m.link("Organize Favorites", g_orgMenu, "Move them, give one a name of your own, take one or all off.");
    settingsm::hotkeyRow(m, ui::Hotkey::Favorites, "Favorites Hotkey");
    settingsm::hotkeyRow(m, ui::Hotkey::FavoriteRow, "Add / Remove Favorite Key");
    settingsm::hotkeyRow(m, ui::Hotkey::Search, "Search All Hotkey");
}

// One kind's things, each made by its module's own row code (works as on its own page). = on one takes it off;
// Shift+Up / Shift+Down move it.
std::vector<int> kindRows;  // g_things indexes of the page shown, in order
void buildKind(ui::Menu& m) {
    kindRows.clear();
    if (g_kindShown < 0 || g_kindShown >= int(g_kinds.size())) return;
    const Kind& k = g_kinds[size_t(g_kindShown)];
    m.title = i18n::tr(k.title);
    for (size_t i = 0; i < g_things.size(); ++i) {
        const ThingFav& t = g_things[i];
        if (t.kind != k.kind) continue;
        kindRows.push_back(int(i));
        const size_t before = m.items.size();
        if (!k.row || !k.row(m, t.id) || m.items.size() != before + 1) {
            m.items.resize(before);
            m.info(t.name, "Not in the game or the lists now. = takes it off.", [] { return i18n::tr("Not found"); });
            m.items.back().thing = std::make_shared<const ui::Thing>(ui::Thing{t.kind, t.id});
        }
        m.items.back().remember = false;
        m.items.back().newIn = nullptr;
    }
    if (kindRows.empty()) m.info("None left", "= on one of them anywhere in the menu adds it again.");
    else
        m.action(util::fmt(i18n::tr("Remove All %s").c_str(), i18n::tr(k.title).c_str()), "Press twice to take every one of these off.", [] {
            if (g_kindShown < 0 || g_kindShown >= int(g_kinds.size())) return;
            const std::string kind = g_kinds[size_t(g_kindShown)].kind;
            const double now = util::now();
            if (g_clearAskedAt < 0 || now - g_clearAskedAt > 3.0) {
                g_clearAskedAt = now;
                return util::notify("Press it again to take all %d off", thingCount(kind));
            }
            g_clearAskedAt = -1;
            g_things.erase(std::remove_if(g_things.begin(), g_things.end(), [&](const ThingFav& t) { return t.kind == kind; }), g_things.end());
            save();
            ui::pop();
        });
}
bool moveThing(int from, int to) {
    if (from < 0 || to < 0 || from >= int(kindRows.size()) || to >= int(kindRows.size()) || from == to) return false;
    const int a = kindRows[size_t(from)], b = kindRows[size_t(to)];
    std::swap(g_things[size_t(a)], g_things[size_t(b)]);
    save();
    return true;
}

void buildOrganize(ui::Menu& m) {
    if (g_favs.empty()) m.info("No favorites yet", "Press = on any row of any page to add it.");
    for (size_t i = 0; i < g_favs.size(); ++i) {
        const Fav& f = g_favs[i];
        int at = -1;
        const int page = ui::findRef(f.ref, &at, nullptr);
        const ui::Item* row = page >= 0 && at >= 0 ? &ui::get(page).items[size_t(at)] : nullptr;
        const std::string name = util::fmt("%d. %s", int(i) + 1, shownName(f, row).c_str());
        m.link(name, g_itemMenu, util::fmt(i18n::tr("In %s. Move it, rename it or take it off. Shift+Up / Shift+Down moves it here too.").c_str(),
                                           pathOf(f.ref).c_str()),
               [i] { g_edit = int(i); })
            .val([k = kindOf(row)] { return i18n::tr(k); });
        m.items.back().label = name;
    }
    if (!g_favs.empty())
        m.action("Remove All Favorites", "Press twice to take every favorite off.", [] {
            const double now = util::now();
            if (g_clearAskedAt < 0 || now - g_clearAskedAt > 3.0) {
                g_clearAskedAt = now;
                return util::notify("Press Remove All Favorites again to take all %d off", int(g_favs.size()));
            }
            g_clearAskedAt = -1;
            const int n = int(g_favs.size());
            g_favs.clear();
            save();
            util::notify("Removed all %d favorites", n);
            ui::refresh();
        });
}

void buildItem(ui::Menu& m) {
    if (g_edit < 0 || g_edit >= int(g_favs.size())) {
        m.info("Gone", "That favorite isn't there any more.");
        return;
    }
    const Fav& f = g_favs[size_t(g_edit)];
    int at = -1;
    const int page = ui::findRef(f.ref, &at, nullptr);
    const ui::Item* row = page >= 0 && at >= 0 ? &ui::get(page).items[size_t(at)] : nullptr;
    m.title = shownName(f, row);
    m.info("Where", "The page it's on, as you reach it from the Main Menu.", [r = f.ref] { return pathOf(r); });
    m.action("Go To", "The menu goes to it: its page, the row selected.", [r = f.ref] { goTo(r); });
    m.action("Move Up", "One place up in Favorites.", [] {
        if (move(g_edit, g_edit - 1)) --g_edit, ui::refresh();
    });
    m.action("Move Down", "One place down in Favorites.", [] {
        if (move(g_edit, g_edit + 1)) ++g_edit, ui::refresh();
    });
    m.action("Move to Top", "First in Favorites.", [] {
        if (move(g_edit, 0)) g_edit = 0, ui::refresh();
    });
    m.action("Rename...", "A name of your own for it, shown on Favorites.", [] {
        if (g_edit < 0 || g_edit >= int(g_favs.size())) return;
        ui::textInput("Name for this favorite:", g_favs[size_t(g_edit)].name, [](const std::string& s) {
            if (g_edit < 0 || g_edit >= int(g_favs.size())) return;
            g_favs[size_t(g_edit)].name = s;
            save();
            ui::refresh();
        });
    })
        .val([] { return g_edit >= 0 && g_edit < int(g_favs.size()) && !g_favs[size_t(g_edit)].name.empty() ? g_favs[size_t(g_edit)].name
                                                                                                         : std::string(); });
    if (!f.name.empty())
        m.action("Use Its Own Name", "Back to the row's own name.", [] {
            if (g_edit < 0 || g_edit >= int(g_favs.size())) return;
            g_favs[size_t(g_edit)].name.clear();
            save();
            ui::refresh();
        });
    m.action("Remove from Favorites", "Takes it off Favorites (the row itself stays where it is).", [] {
        remove(g_edit);
        g_edit = -1;
        ui::pop();
    });
}
}  // namespace

int count() { return int(g_favs.size()); }
int thingTotal() { return int(g_things.size()); }
void addKind(const char* kind, const char* title, const char* desc, std::function<bool(ui::Menu&, const std::string&)> row) {
    for (Kind& k : g_kinds)
        if (k.kind == kind) { k.row = std::move(row); return; }
    g_kinds.push_back(Kind{kind, title, desc, std::move(row)});
}
bool has(const ui::RowRef& r) { return indexOf(r) >= 0; }

bool marked(int menu, const ui::Item& it) {
    if (menu == g_menu || menu == g_orgMenu || menu == g_itemMenu || menu == g_kindMenu) return false;  // Favorites: every row is one
    // 0.14.2 (#151): a kind Favorites doesn't keep (the Spooner's rows, which carry one only for their picture) is a row
    // favorite, as toggleSelected treats it
    if (it.thing && kindOf(it.thing->kind)) return thingIndex(it.thing->kind, it.thing->id) >= 0;
    if (g_marks.empty()) return false;
    if (it.ref) return g_marks.count(markOf(clean(it.ref->page), clean(it.ref->key))) != 0;
    if (it.key.empty() || ui::get(menu).copies) return false;
    return g_marks.count(markOf(clean(ui::pageName(menu)), clean(it.key))) != 0;
}

void toggleSelected() {
    const int cur = ui::currentMenu();
    if (cur == g_orgMenu || cur == g_itemMenu) return;
    const int sel = ui::selected();
    if (sel >= 0 && sel < int(ui::get(cur).items.size())) {
        const ui::Item& it = ui::get(cur).items[size_t(sel)];
        if (it.thing && kindOf(it.thing->kind)) {  // a vehicle, a weapon, an item...: the thing itself
            toggleThing(*it.thing, it.label);
            if (cur == g_kindMenu || cur == g_menu) ui::refresh();
            return;
        }
    }
    ui::RowRef r;
    if (!ui::currentRef(&r)) return util::notify("This row can't be a favorite");
    const int i = indexOf(r);
    if (i >= 0) {
        remove(i);
        if (cur == g_menu) ui::refresh();
        return;
    }
    const ui::Item& it = ui::get(cur).items[size_t(sel)];
    add(r, it.ref ? it.ref->key : it.key, it.type == ui::Type::Link);
}

void toggleCurrentPage() {
    const int cur = ui::currentMenu();
    if (cur < 0) return;
    if (ui::get(cur).copies) return util::notify("This page can't be a favorite");
    ui::RowRef r;
    if (!ui::currentPageRef(&r)) {
        if (cur == 0) return util::notify("The Main Menu is always there: open a page and press Shift+= on it");
        return util::notify("Add this page with = on the row that opens it");
    }
    const int i = indexOf(r);
    if (i >= 0) return remove(i);
    add(r, r.key, true);
}

bool pageIsFavorite() {
    if (g_favs.empty() || !ui::isOpen()) return false;
    const int cur = ui::currentMenu();
    if (cur < 0 || ui::get(cur).copies) return false;
    ui::RowRef r;
    return ui::currentPageRef(&r) && indexOf(r) >= 0;
}

void open() {
    if (!ui::isOpen()) ui::open();
    ui::textInputStop();
    if (ui::currentMenu() != g_menu) ui::push(g_menu);
}

void tick(double) {
    if (!ui::hotkeyPressed(ui::Hotkey::Favorites)) return;
    if (ui::isOpen() && ui::currentMenu() == g_menu) ui::close();  // its hotkey again: closed
    else open();
}

int buildMenu() {
    load();
    g_menu = ui::create("Favorites", "favorites");
    g_orgMenu = ui::create("Organize Favorites", "favorites_organize");
    g_itemMenu = ui::create("Favorite", "favorites_item");
    g_kindMenu = ui::create("Favorites", "favorites_kind");
    for (int id : {g_menu, g_orgMenu, g_itemMenu, g_kindMenu}) {
        ui::get(id).remember = false;
        ui::get(id).copies = true;  // its rows are favorites (copies) or its own: never favorited or searched themselves
    }
    ui::get(g_menu).rebuild = buildFavorites;
    ui::get(g_orgMenu).rebuild = buildOrganize;
    ui::get(g_itemMenu).rebuild = buildItem;
    ui::get(g_kindMenu).rebuild = buildKind;
    ui::get(g_kindMenu).reorder = [](int from, int to) {
        if (!moveThing(from, to)) return false;
        ui::refresh();
        return true;
    };
    auto reorder = [](int from, int to) {
        if (from >= int(g_favs.size()) || to >= int(g_favs.size()) || !move(from, to)) return false;
        ui::refresh();
        return true;
    };
    ui::get(g_menu).reorder = reorder;
    ui::get(g_orgMenu).reorder = reorder;
    return g_menu;
}

}  // namespace favorites
