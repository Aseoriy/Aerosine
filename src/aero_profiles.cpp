// Aerosine - Profiles (Settings > Profiles, 1.2.0): whole sets of the menu's options, kept by name and switched at once.
//
// A profile is what Remember Options would keep: every option that isn't at its default (remember.cpp's snapshot and
// apply). Switching sets the profile's options, puts every other one back to its default, and runs each changed option's
// own code. What Remember Options leaves out stays as it is: the menu's look and hotkeys, noclip, the clock and the like.
//
// Kept in Aerosine\profiles.ini: <n>.name=<name>, then <n>.opt.<option>=<value>. UI fiber only.
#include "kerosene.h"
#include "aero_profiles.h"

#include <algorithm>
#include <map>
#include <string>
#include <vector>

namespace aeroprofiles {
namespace {
constexpr size_t kMost = 20;
struct Profile {
    std::string name;
    std::map<std::string, std::string> options;
};
std::vector<Profile> g_all;
std::string g_last;      // the one switched to or saved last, this session
size_t g_open = 0;       // the one its own page shows
double g_armed = 0;      // Delete, pressed once
int g_one = -1;

std::wstring path() { return util::dataDir() + L"profiles.ini"; }

std::string clean(std::string s) {
    for (char& c : s)
        if (c == '=' || c == '\n' || c == '\r') c = ' ';
    s = util::trim(s);
    if (s.size() > 40) {
        size_t n = 40;
        while (n && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;  // not in the middle of a letter
        s = util::trim(s.substr(0, n));
    }
    return s;
}

void load() {
    util::Ini ini;
    ini.load(path());
    std::map<int, Profile> found;
    for (const auto& [key, value] : ini.kv) {
        const size_t dot = key.find('.');
        const int n = atoi(key.c_str());
        if (dot == std::string::npos || n < 1) continue;
        const std::string what = key.substr(dot + 1);
        if (what == "name") found[n].name = value;
        else if (what.rfind("opt.", 0) == 0) found[n].options[what.substr(4)] = value;
    }
    g_all.clear();
    for (auto& f : found)
        if (!f.second.name.empty() && g_all.size() < kMost) g_all.push_back(std::move(f.second));
    util::log("profiles: %d", int(g_all.size()));
}

void save() {
    util::Ini ini;
    for (size_t i = 0; i < g_all.size(); ++i) {
        const std::string n = std::to_string(i + 1);
        ini.set(n + ".name", g_all[i].name);
        for (const auto& o : g_all[i].options) ini.set(n + ".opt." + o.first, o.second);
    }
    ini.saveSoon(path(), "# Aerosine profiles (Settings > Profiles; safe to edit while the game is closed)\n");
}

Profile* byName(const std::string& name) {
    for (Profile& p : g_all) if (p.name == name) return &p;
    return nullptr;
}

void switchTo(const std::string& name) {  // "": every option at its default
    const Profile* p = name.empty() ? nullptr : byName(name);
    if (!p && !name.empty()) return util::notify("That profile is gone");
    const std::map<std::string, std::string> want = p ? p->options : std::map<std::string, std::string>{};
    const int n = remember::apply(want);
    if (n < 0) return util::notify("Wait a moment: your options from last time are still coming back");
    g_last = name;
    util::log("profiles: switched to %s: %d option(s) changed", name.empty() ? "the defaults" : name.c_str(), n);
    util::notify(n == 1 ? "%s: %d option changed" : "%s: %d options changed", name.empty() ? i18n::tr("All Defaults").c_str() : name.c_str(), n);
    ui::refresh();
}

bool snapshotInto(Profile& p) {
    if (!remember::ready()) {
        util::notify("Wait a moment: your options from last time are still coming back");
        return false;
    }
    p.options = remember::snapshot();
    g_last = p.name;
    save();
    util::log("profiles: %s saved, %d option(s)", p.name.c_str(), int(p.options.size()));
    util::notify("%s saved: %d options", p.name.c_str(), int(p.options.size()));
    return true;
}

void saveNew() {
    if (g_all.size() >= kMost) return util::notify("%d profiles at most: delete one first", int(kMost));
    ui::textInput("Name this profile:", "", [](const std::string& s) {
        const std::string name = clean(s);
        if (name.empty()) return;
        if (byName(name)) return util::notify("There is a %s already: press Right on it to change it", name.c_str());
        Profile p;
        p.name = name;
        if (!snapshotInto(p)) return;
        g_all.push_back(std::move(p));
        save();
        ui::refresh();
    });
}

void rename() {
    if (g_open >= g_all.size()) return;
    const std::string was = g_all[g_open].name;
    ui::textInput("Name this profile:", was, [was](const std::string& s) {
        const std::string name = clean(s);
        Profile* p = byName(was);
        if (!p || name.empty() || name == was) return;
        if (byName(name)) return util::notify("There is a %s already", name.c_str());
        p->name = name;
        if (g_last == was) g_last = name;
        save();
        ui::refresh();
    });
}

void remove() {
    if (g_open >= g_all.size()) return;
    const double t = util::now();
    if (t > g_armed) {
        g_armed = t + 3.0;
        return util::notify("Press Delete again within 3 s to delete %s", g_all[g_open].name.c_str());
    }
    g_armed = 0;
    util::notify("%s deleted", g_all[g_open].name.c_str());
    if (g_last == g_all[g_open].name) g_last.clear();
    g_all.erase(g_all.begin() + g_open);
    save();
    ui::pop();
}
}  // namespace

int buildMenu() {
    load();
    const int id = ui::create("Profiles");
    g_one = ui::create("Profile");
    ui::get(id).remember = ui::get(g_one).remember = false;
    ui::get(g_one).noSearch = true;  // its rows are about the profile it was opened for
    ui::get(id).rebuild = [](ui::Menu& m) {
        m.action("Save Current Options As...", "Keeps every option as it is now under a name. The menu's look, the hotkeys, "
                 "noclip, the clock and such aren't part of a profile.", saveNew);
        for (size_t i = 0; i < g_all.size(); ++i) {
            const std::string name = g_all[i].name;
            m.action(name, "Press to switch to it: its options are set, and every other one goes back to its default. "
                     "Right: save over it, rename or delete it.", [name] { switchTo(name); })
                .val([name] { return name == g_last ? i18n::tr("in use") : std::string(); })
                .right([i] { g_open = i; g_armed = 0; ui::push(g_one); }, "Edit");
        }
        m.action("All Defaults", "Every option back to its default. Save your current options first if you want them back.",
                 [] { switchTo(""); });
    };
    ui::get(g_one).rebuild = [](ui::Menu& m) {
        if (g_open >= g_all.size()) return;
        const std::string name = g_all[g_open].name;
        m.info("Name", "This profile.", [name] { return name; })
            .action("Switch to It", "Its options are set, and every other one goes back to its default.", [name] { switchTo(name); })
            .action("Save Current Options Here", "Replaces what this profile has with every option as it is now.", [name] {
                if (Profile* p = byName(name)) snapshotInto(*p);
            })
            .action("Rename", "Another name for it.", rename)
            .action("Delete", "Press twice. Your options stay as they are.", remove);
    };
    return id;
}
}  // namespace aeroprofiles
