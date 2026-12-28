// Aerosine - Save Backups (Settings > Save Backups, 1.2.0): ViceHook's copies of the game saves, from the menu.
//
// ViceHook 0.32.0 copies the saves at every start and can put a copy back at the next one, before the game reads them; it
// checks each file, and keeps the saves it replaces ("before a restore" in the list). This page only asks it to. Aerosine
// never reads or writes a save itself, and nothing here changes the saves of the running game.
#include "kerosene.h"
#include "aero_saves.h"
#include "vhx.h"

#include <string>
#include <vector>

namespace aerosaves {
namespace {
constexpr auto kFeature = vhx::Feature::SaveCopies;
struct Copy {
    std::string id, when;
    bool before = false;
    int saves = 0;
    double mb = 0;
};
std::vector<Copy> g_copies;
std::string g_queued, g_said;  // savesInfo's second and third line
int g_state = VH_SAVES_IDLE, g_page = -1;
enum class Asked { Nothing, Backup, Restore } g_asked = Asked::Nothing;
double g_next = 0, g_armed = 0;
std::string g_armedId;

using ReadFn = int (*)(char*, int);
std::string text(ReadFn read) {  // a call that gives the whole length and fills what fits
    std::string s(size_t(16 * 1024), '\0');
    int n = read(s.data(), int(s.size()));
    if (n >= int(s.size())) {
        s.assign(size_t(n) + 1024, '\0');
        n = read(s.data(), int(s.size()));
    }
    s.resize(size_t(std::max(0, std::min(n, int(s.size()) - 1))));
    return s.c_str();  // up to the first 0
}

std::vector<std::string> lines(const std::string& s) {
    std::vector<std::string> out(1);
    for (char c : s) {
        if (c == '\n') out.emplace_back();
        else if (c != '\r') out.back() += c;
    }
    return out;
}

// One value of a line of savesList: a flat object of plain strings, numbers and one list of names.
std::string field(const std::string& line, const char* name) {
    size_t at = line.find("\"" + std::string(name) + "\"");
    if (at == std::string::npos || (at = line.find(':', at)) == std::string::npos) return {};
    at = line.find_first_not_of(" ", at + 1);
    if (at == std::string::npos) return {};
    if (line[at] == '"') {
        const size_t end = line.find('"', at + 1);
        return end == std::string::npos ? std::string() : line.substr(at + 1, end - at - 1);
    }
    if (line[at] == '[') {
        const size_t end = line.find(']', at);
        return end == std::string::npos ? std::string() : line.substr(at, end - at + 1);
    }
    return line.substr(at, line.find_first_of(",}", at) - at);
}

std::string dateOf(const std::string& t) {  // 20261227-103905 -> 2026-12-27 10:39
    if (t.size() < 13) return t;
    return t.substr(0, 4) + "-" + t.substr(4, 2) + "-" + t.substr(6, 2) + " " + t.substr(9, 2) + ":" + t.substr(11, 2);
}

void read() {
    const auto& vh = vhx::calls();
    g_state = vh.savesState();
    const std::vector<std::string> info = lines(text(vh.savesInfo));
    g_queued = info.size() > 1 ? info[1] : std::string();
    g_said = info.size() > 2 ? info[2] : std::string();
    g_copies.clear();
    for (const std::string& line : lines(text(vh.savesList))) {
        Copy c;
        c.id = field(line, "id");
        if (c.id.empty()) continue;
        c.when = dateOf(field(line, "time"));
        c.before = field(line, "before") == "true";
        c.mb = atof(field(line, "bytes").c_str()) / 1e6;
        bool in = false;
        for (char ch : field(line, "saves"))
            if (ch == '"' && (in = !in)) ++c.saves;
        g_copies.push_back(std::move(c));
    }
}

const char* stateText() {
    switch (g_state) {
    case VH_SAVES_OFF: return "Save folder not found";
    case VH_SAVES_BUSY: return "Working...";
    case VH_SAVES_PENDING: return "A copy goes in at the next start";
    case VH_SAVES_FINISHING: return "The next start finishes a restore";
    case VH_SAVES_ASKING: return "Your saves are newer: asking";
    default: return "Ready";
    }
}

void refused() {
    read();
    util::log("saves: refused: %s", g_said.c_str());
    if (g_said.empty()) util::notify("ViceHook couldn't do that now");
    else util::notify("ViceHook: %s", g_said.c_str());
    ui::refresh();
}

void backup() {
    if (g_asked != Asked::Nothing || vhx::calls().savesState() == VH_SAVES_BUSY) return util::notify("Still working on the last one");
    if (!vhx::calls().savesBackup()) return refused();
    g_asked = Asked::Backup;
    g_next = 0;
}

void restore(const std::string& id, const std::string& when) {
    if (g_asked != Asked::Nothing || vhx::calls().savesState() == VH_SAVES_BUSY) return util::notify("Still working on the last one");
    const double t = util::now();
    if (t > g_armed || g_armedId != id) {
        g_armed = t + 6.0;
        g_armedId = id;
        return util::notify("Press again within 6 s: the next start puts back all your saves from %s", when.c_str());
    }
    g_armed = 0;
    if (!vhx::calls().savesRestore(id.c_str())) return refused();
    util::log("saves: restore of %s asked for", id.c_str());
    g_asked = Asked::Restore;
    g_next = 0;
}

void cancel() {
    if (!vhx::calls().savesCancel()) return refused();
    util::log("saves: the queued restore cancelled");
    util::notify("Cancelled: your saves stay as they are");
    ui::refresh();
}
}  // namespace

void tick(double now) {
    if (g_asked == Asked::Nothing || now < g_next) return;
    g_next = now + 0.5;
    if (vhx::calls().savesState() == VH_SAVES_BUSY) return;
    const Asked was = g_asked;
    g_asked = Asked::Nothing;
    read();
    util::log("saves: done, state %d: %s", g_state, g_said.c_str());
    if (was == Asked::Restore && g_state == VH_SAVES_PENDING) util::notify("Ready: close the game and start it again to get those saves back");
    else if (!g_said.empty()) util::notify("ViceHook: %s", g_said.c_str());
    if (ui::isOpen() && ui::currentMenu() == g_page) ui::refresh();
}

int buildMenu() {
    g_page = ui::create("Save Backups");
    ui::get(g_page).remember = false;
    ui::get(g_page).rebuild = [](ui::Menu& m) {
        const std::string why = vhx::why(kFeature);
        if (!why.empty()) {
            m.action("Back Up Now", "Makes a copy of all your saves.", [] {}).offIf(why);
            return;
        }
        read();
        m.info("Status", "ViceHook copies your saves at every start. A copy only goes back in at a start, never while you play.",
               [] { return i18n::tr(stateText()); })
            .action("Back Up Now", "Makes a copy of all your saves as they are on disk. Save your game first.", backup);
        if (g_state == VH_SAVES_PENDING || g_state == VH_SAVES_ASKING)
            m.action("Cancel the Restore", "The next start changes nothing.", cancel);
        for (const Copy& c : g_copies) {
            const std::string id = c.id, when = c.when;
            std::string value = util::fmt(i18n::tr(c.saves == 1 ? "%d save, %.1f MB" : "%d saves, %.1f MB").c_str(), c.saves, c.mb);
            if (id == g_queued) value = i18n::tr("at the next start");
            m.action(when + (c.before ? " (" + i18n::tr("before a restore") + ")" : std::string()),
                     "Press twice to put these saves back at the next start. All your saves go back to then; the ones you "
                     "have now are kept, and show up in this list.", [id, when] { restore(id, when); })
                .val([value] { return value; });
        }
        if (g_copies.empty()) m.info("No Copies Yet", "Back Up Now makes the first one.");
    };
    return g_page;
}
}  // namespace aerosaves
