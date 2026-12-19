// Kerosene - Search All (0.13.0): the whole menu by name, typed into in place, at the top of the Main Menu.
//
// Open it (Main Menu > Search All, / on any page, or its hotkey) and type: the results follow every letter, and Up /
// Down (the d-pad) move through them while you type. Enter uses the selected one and Esc stops typing (the results
// stay, to use with the menu's own keys). What's found:
//   - Every row and page of the menu, by its name in your language or in English, the pages on the way to it and (from
//     three letters) its description. A row found works right there, as on its own page: a switch flips, a number or a
//     list steps with Left / Right, an action runs, a page opens (Back comes back to the results). Right on an action, a
//     page or a text row goes to it in the menu instead. A row behind a link that sets something up first (a vehicle
//     category, a saved outfit) is found by its link: its pages aren't opened to search them.
//   - Things by name from the modules that offer them (search::addSource): vehicles, peds, animations and places,
//     made as their own search pages make them (Enter spawns, plays, teleports). Up to kPerSource each, and a row that
//     opens that module's own search with the text for the rest.
// Look In narrows it to the menu's rows or one kind of thing. = adds a row found to Favorites, as on its own page.
//
// The menu's rows are indexed when Search All opens (at most every kIndexAge seconds): a walk from the Main Menu
// through every link that sets nothing up, the pages built as when you open them. Typing only matches against that
// index and builds the rows shown, so it's quick on every letter. The last searches are kept in settings.ini
// (search_recent). UI fiber.
#include "kerosene.h"

#include <chrono>
#include <cctype>

namespace search {
namespace {
constexpr int kPerSource = 15;      // things of one kind shown (the rest: its own search)
constexpr int kMaxRows = 60;        // menu rows shown
constexpr double kIndexAge = 30.0;  // seconds an index is used before it's made again
constexpr int kRecent = 8;
constexpr int kMaxEntries = 20000;

struct Source {
    std::string name;
    std::function<void(ui::Menu&, const std::string&)> rows;
    std::function<void(const std::string&)> full;
    bool inEverything = true;  // false: only through Look In (a narrower view of things another source lists)
};
std::vector<Source> g_sources;

struct Entry {
    int page = -1, chain = -1;   // where the row is: its page, and the links to it (g_chains)
    std::string key, label;      // the row's English label and its name as shown
    std::string lowLabel, lowKey, lowDesc;
    ui::Type type = ui::Type::Action;
    bool live = false;           // nothing on the way sets something up: it can work right here
};
std::vector<std::vector<std::string>> g_chains;  // link keys from the Main Menu
std::vector<std::string> g_paths, g_lowPaths;     // "Player > Movement", per chain
std::vector<Entry> g_index;
double g_indexedAt = -1;
int g_indexedPages = 0, g_indexedMenus = -1;

int g_menu = -1;
std::string g_query;
int g_lookIn = 0;                // 0 everything, 1 the menu's rows, 2.. a source
std::vector<std::string> g_recent;
bool g_wantTyping = false;
int g_firstResult = -1;          // the first result's row on the page (selected as you type)

std::string lower(const std::string& s) {
    std::string o = s;
    for (char& c : o) c = char(std::tolower(static_cast<unsigned char>(c)));
    return o;
}
std::vector<std::string> words(const std::string& q) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : lower(q)) {
        if (c == ' ' || c == '\t') {
            if (!cur.empty()) out.push_back(cur), cur.clear();
        } else {
            cur += c;
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

// ---- the index -----------------------------------------------------------------------------------------------------
void buildIndex() {
    const auto t0 = std::chrono::steady_clock::now();
    g_index.clear();
    g_chains.assign(1, {});
    g_paths.assign(1, std::string());
    g_lowPaths.assign(1, std::string());
    const int pages = ui::menuCount();
    std::vector<char> seen(size_t(pages), 0);
    struct Q { int page, chain; bool setup; };
    std::vector<Q> queue{{0, 0, false}};
    seen[0] = 1;
    int walked = 0;
    for (size_t qi = 0; qi < queue.size() && int(g_index.size()) < kMaxEntries; ++qi) {
        const Q q = queue[qi];
        ui::Menu& m = ui::get(q.page);
        if (m.copies) continue;  // Favorites, Search All: copies of other pages' rows
        if (m.noSearch) continue;  // About: credits and versions, nothing to change (0.13.1)
        if (m.rebuild) {
            if (q.setup) continue;  // its rows depend on what a link set up: not searched (its link is)
            ui::rebuildMenu(q.page);  // as when you open it
        }
        ++walked;
        const size_t n = m.items.size();
        for (size_t i = 0; i < n; ++i) {
            const ui::Item& it = ui::get(q.page).items[i];  // read again each time: nothing below rebuilds this page
            if (it.label.empty() || it.key.empty()) continue;
            if (it.type == ui::Type::Link && it.target == g_menu) continue;  // Search All itself
            Entry e;
            e.page = q.page;
            e.chain = q.chain;
            e.key = it.key;
            e.label = it.label;
            e.lowLabel = lower(it.label);
            e.lowKey = lower(it.key);
            e.lowDesc = lower(it.desc);
            e.type = it.type;
            e.live = !q.setup;
            g_index.push_back(std::move(e));
            if (it.type != ui::Type::Link || it.target < 0 || it.target >= pages || seen[size_t(it.target)]) continue;
            const bool setup = q.setup || bool(it.fn);
            if (setup && ui::get(it.target).rebuild) continue;  // a category's page: what it shows depends on the link
            seen[size_t(it.target)] = 1;
            std::vector<std::string> chain = g_chains[size_t(q.chain)];
            chain.push_back(it.key);
            g_chains.push_back(std::move(chain));
            const std::string& up = g_paths[size_t(q.chain)];
            g_paths.push_back(up.empty() ? it.label : up + " > " + it.label);
            g_lowPaths.push_back(lower(g_paths.back()));
            queue.push_back({it.target, int(g_chains.size()) - 1, setup});
        }
    }
    g_indexedAt = util::now();
    g_indexedPages = walked;
    g_indexedMenus = pages;
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    util::log("search: %d rows on %d pages indexed in %.1f ms", int(g_index.size()), walked, ms);
}
bool indexStale() {
    return g_indexedAt < 0 || util::now() - g_indexedAt > kIndexAge || g_indexedMenus != ui::menuCount();
}

// How well an entry matches every word (0: not every word is in it). The name first, the English name, the pages on
// the way, then (words of three letters or more) the description.
int score(const Entry& e, const std::vector<std::string>& ws, const std::string& whole) {
    int total = 0;
    const std::string& path = g_lowPaths[size_t(e.chain)];
    for (const std::string& w : ws) {
        int s = 0;
        const size_t at = e.lowLabel.find(w);
        if (at == 0) s = 100;
        else if (at != std::string::npos && !std::isalnum(static_cast<unsigned char>(e.lowLabel[at - 1]))) s = 80;
        else if (at != std::string::npos) s = 45;
        else if (e.lowKey.find(w) != std::string::npos) s = e.lowKey.rfind(w, 0) == 0 ? 40 : 30;
        else if (path.find(w) != std::string::npos) s = 35;  // it's on that page: "repair vehicle" is Vehicle's Instant Repair
        else if (w.size() >= 3 && e.lowDesc.find(w) != std::string::npos) s = 3;  // only mentioned: a weak sign
        if (!s) return 0;
        total += s;
    }
    if (e.lowLabel == whole || e.lowKey == whole) total += 160;
    else if (e.lowLabel.rfind(whole, 0) == 0 || e.lowKey.rfind(whole, 0) == 0) total += 60;
    if (e.type == ui::Type::Link) total += 3;
    if (e.type == ui::Type::Info) total -= 20;
    if (!e.live) total -= 4;
    return std::max(total, 1);
}

ui::RowRef refOf(const Entry& e) {
    ui::RowRef r;
    r.chain = g_chains[size_t(e.chain)];
    r.page = ui::pageName(e.page);
    r.key = e.key;
    return r;
}

void addRecent(const std::string& q) {
    const std::string t = util::trim(q);
    if (t.empty()) return;
    g_recent.erase(std::remove(g_recent.begin(), g_recent.end(), t), g_recent.end());
    g_recent.insert(g_recent.begin(), t);
    if (int(g_recent.size()) > kRecent) g_recent.resize(size_t(kRecent));
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    std::string v;
    for (const std::string& r : g_recent) {
        std::string c = r;
        for (char& ch : c)
            if (ch == '|' || ch == '=' || ch == '\n' || ch == '\r') ch = ' ';
        v += (v.empty() ? "" : "|") + c;
    }
    ini.set("search_recent", v);
    ini.saveSoon(util::dataDir() + L"settings.ini", "# Aero Menu settings (written by the menu; safe to edit while the game is closed)\n");
    settingsm::save();
}

void startTyping();

// ---- the page ------------------------------------------------------------------------------------------------------
void addMenuResults(ui::Menu& m, const std::vector<std::string>& ws, const std::string& whole) {
    std::vector<std::pair<int, int>> hits;  // score, entry
    for (size_t i = 0; i < g_index.size(); ++i)
        if (const int s = score(g_index[i], ws, whole)) hits.push_back({s, int(i)});
    std::stable_sort(hits.begin(), hits.end(), [](const auto& a, const auto& b) {
        if (a.first != b.first) return a.first > b.first;
        return g_index[size_t(a.second)].label.size() < g_index[size_t(b.second)].label.size();
    });
    if (g_lookIn == 1 && hits.empty())
        m.info("No matches", "Nothing in the menu has that name. Fewer letters, or another word?");
    int shown = 0;
    for (const auto& h : hits) {
        if (shown >= kMaxRows) break;
        const Entry& e = g_index[size_t(h.second)];
        const ui::RowRef r = refOf(e);
        auto ref = std::make_shared<const ui::RowRef>(r);
        const std::string& path = g_paths[size_t(e.chain)];
        const std::string where = path.empty() ? i18n::tr("On the Main Menu.") : util::fmt(i18n::tr("In %s.").c_str(), path.c_str());
        int at = -1;
        bool live = false;
        const int page = e.live ? ui::findRef(r, &at, &live) : -1;
        if (page >= 0 && at >= 0 && live) {  // the row itself, working here
            ui::Item copy = ui::get(page).items[size_t(at)];
            copy.ref = ref;
            copy.desc = where + " " + copy.desc;
            copy.newIn = nullptr;
            copy.remember = false;
            if (!copy.adjustable()) {
                if (!copy.value && !path.empty()) copy.value = [path] { return path; };
                if (!copy.onRight) {
                    copy.onRight = [r] { if (!ui::goToRef(r, false)) util::notify("Couldn't find it in the menu: it may not be there now"); };
                    copy.rightHint = "Go To";
                }
            }
            m.items.push_back(std::move(copy));
        } else if (!e.live) {  // behind a link that sets something up: there, as you would go
            m.items.emplace_back();
            ui::Item& it = m.items.back();
            it.type = ui::Type::Action;
            it.label = e.label;
            it.key = e.key;
            it.desc = where + " " + i18n::tr("Enter goes there (Right too).");
            it.fn = [r] { if (!ui::goToRef(r, false)) util::notify("Couldn't find it in the menu: it may not be there now"); };
            it.onRight = it.fn;
            it.rightHint = "Go To";
            it.value = [path] { return path; };
            it.ref = ref;
            it.remember = false;
        } else {
            continue;  // gone since the index was made
        }
        ++shown;
    }
    if (int(hits.size()) > shown && shown >= kMaxRows)
        m.info("More", "Type more of the name to narrow it down.", [n = int(hits.size()) - shown] { return util::fmt("+%d", n); });
}

void addSourceResults(ui::Menu& m, size_t si, const std::string& q, bool only) {
    const Source& src = g_sources[si];
    ui::Menu rows;
    src.rows(rows, q);
    if (rows.items.empty()) {
        if (only) m.info("No matches", util::fmt(i18n::tr("No %s by that name.").c_str(), i18n::tr(src.name).c_str()));
        return;
    }
    const int n = int(rows.items.size());
    m.info(src.name, util::fmt(i18n::tr("%s found by that name.").c_str(), i18n::tr(src.name).c_str()),
           [n] { return util::fmt("%d", n); });
    const int most = only ? kMaxRows : kPerSource;
    for (int i = 0; i < n && i < most; ++i) {
        ui::Item it = rows.items[size_t(i)];
        it.desc = i18n::tr(src.name) + ". " + it.desc;
        it.remember = false;
        it.newIn = nullptr;
        m.items.push_back(std::move(it));
    }
    if (n > most && src.full)
        m.action(util::fmt(i18n::tr("All %d %s...").c_str(), n, i18n::tr(src.name).c_str()), "Opens its own search with this text.",
                 [si, q] { g_sources[si].full(q); });
}

void buildPage(ui::Menu& m) {
    m.action("Type to Search", "Type an option, page, vehicle, ped, animation or place. Up / Down move through "
             "results, Enter uses one, Esc stops typing. / starts a search anywhere.", [] { startTyping(); })
        .val([] { return ui::textInputLiveActive() ? i18n::tr("typing") : std::string("/"); });
    std::vector<std::string> look = {"Everything", "Menu Options"};
    for (const Source& s : g_sources) look.push_back(s.name);
    if (g_lookIn >= int(look.size())) g_lookIn = 0;
    m.list("Look In", &g_lookIn, look, "Everything, only the menu's own options and pages, or one kind of thing.", [] {
        ui::refresh();
    });
    g_firstResult = int(m.items.size());
    const std::string q = util::trim(g_query);
    if (q.empty()) {  // the last searches, and a tip
        for (const std::string& r : g_recent) {
            m.action(r, "A search you made. Enter searches it again.", [r] {
                g_query = r;
                ui::refresh();
                ui::select(g_firstResult);
            }).val([] { return i18n::tr("Recent"); });
            m.items.back().label = r;  // as typed, not translated
        }
        m.info("Tip", "Try god, teleport, weather, infernus, shark, dance or airport. = on a result adds it to Favorites.");
        return;
    }
    if (indexStale() && g_index.empty()) {
        m.info("Indexing the menu...", "A moment: every page of the menu is being read.");
        return;
    }
    const std::vector<std::string> ws = words(q);
    const std::string whole = lower(q);
    const size_t before = m.items.size();
    if (g_lookIn <= 1) addMenuResults(m, ws, whole);
    if (q.size() >= 2 || g_lookIn >= 2) {
        if (g_lookIn == 0) {
            for (size_t i = 0; i < g_sources.size(); ++i)
                if (g_sources[i].inEverything) addSourceResults(m, i, q, false);
        } else if (g_lookIn >= 2 && size_t(g_lookIn - 2) < g_sources.size()) {
            addSourceResults(m, size_t(g_lookIn - 2), q, true);
        }
    }
    if (m.items.size() == before)
        m.info("No matches", "Nothing has that name. Fewer letters, or another word? Look In: Everything searches the most.");
    // the first row you'd use: past the sources' headers
    g_firstResult = int(before);
    for (size_t i = before; i < m.items.size(); ++i)
        if (m.items[i].type != ui::Type::Info) { g_firstResult = int(i); break; }
}

void onChange(const std::string& q) {
    g_query = q;
    if (ui::currentMenu() != g_menu) return;
    ui::refresh();
    ui::select(g_firstResult);
}
void onEnter() {
    if (ui::currentMenu() != g_menu) return;
    const int sel = ui::selected();
    ui::Menu& m = ui::get(g_menu);
    if (sel < 0 || sel < g_firstResult || sel >= int(m.items.size())) return;
    if (!util::trim(g_query).empty()) addRecent(g_query);
    ui::Item& it = m.items[size_t(sel)];
    ui::runItem(it);  // may rebuild this page (a switch's change refreshes it): `it` isn't used after this
}
void onEnd() { addRecent(g_query); }  // Esc (or Backspace with nothing left): what was typed is a search made

void startTyping() {
    if (ui::currentMenu() != g_menu) return;
    ui::textInputLive(g_query, onChange, onEnter, onEnd);
}
}  // namespace

void addSource(const char* name, std::function<void(ui::Menu&, const std::string&)> rows, std::function<void(const std::string&)> full,
               bool inEverything) {
    g_sources.push_back({name, std::move(rows), std::move(full), inEverything});
}

bool onPage() { return ui::isOpen() && g_menu >= 0 && ui::currentMenu() == g_menu; }
void invalidate() { g_indexedAt = -1; }
void beginTyping() { g_wantTyping = true; }

void open(bool typing) {
    if (!ui::isOpen()) ui::open();
    if (ui::currentMenu() != g_menu) {
        ui::textInputStop();
        ui::push(g_menu);
    }
    if (typing) g_wantTyping = true;
}

void openIn(const char* source) {
    for (size_t i = 0; i < g_sources.size(); ++i)
        if (g_sources[i].name == source) g_lookIn = int(i) + 2;
    g_query.clear();
    open(true);
    ui::refresh();
}

void tick(double) {
    static bool wasOn = false;
    if (ui::hotkeyPressed(ui::Hotkey::Search)) {
        if (onPage() && !ui::textInputActive()) ui::close();  // its hotkey again: closed
        else open(true);
    }
    if (!onPage()) {
        g_wantTyping = false;
        wasOn = false;
        return;
    }
    const bool arrived = !wasOn;
    wasOn = true;
    // Indexed when you arrive (if the last index is old) or while there's none: here, between the frames' menu work,
    // never inside a row's code. Not again while you stay, so the results don't shift under you.
    if ((arrived && indexStale()) || g_index.empty()) {
        buildIndex();
        if (!util::trim(g_query).empty()) {
            const int sel = ui::selected();
            ui::refresh();
            if (sel >= 0) ui::select(sel);
        }
    }
    if (g_wantTyping && !ui::textInputActive()) {
        g_wantTyping = false;
        startTyping();
        if (!util::trim(g_query).empty()) ui::select(g_firstResult);
    }
}

int buildMenu() {
    // Look In's order: the kinds looked for most first (the modules add theirs as their menus are built).
    static const char* const kOrder[] = {"Vehicles", "Peds", "Weapons", "Locations", "Animations"};
    auto rank = [](const Source& s) {
        for (int i = 0; i < 5; ++i) if (s.name == kOrder[i]) return i;
        return 5;
    };
    std::stable_sort(g_sources.begin(), g_sources.end(), [&](const Source& a, const Source& b) { return rank(a) < rank(b); });
    g_menu = ui::create("Search All", "search_all");
    ui::Menu& m = ui::get(g_menu);
    m.remember = false;
    m.copies = true;
    m.search = &g_query;
    m.rebuild = buildPage;
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    for (const std::string& r : util::split(ini.get("search_recent"), '|'))
        if (!util::trim(r).empty() && int(g_recent.size()) < kRecent) g_recent.push_back(util::trim(r));
    return g_menu;
}

}  // namespace search
