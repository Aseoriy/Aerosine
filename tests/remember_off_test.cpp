// Kerosene - Remember Options and rows that can't be used now, for a reason (Menu::offIf, 0.15.0) or as EXP rows while
// Experimental Options is off: the real remember.cpp with stand-in pages. What a player saved for such a row must survive
// the start, without its change code running, and come back with the row.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /W4 /WX /wd4324 /D_CRT_SECURE_NO_WARNINGS /Isrc /Isdk\vicehook\inc tests\remember_off_test.cpp
// (/wd4324: engine.h pads a struct on purpose)
#define NOMINMAX
#define VICEHOOK_BUILDING  // nothing is imported
#include "../src/remember.cpp"

#include <cstdarg>
#include <cstdio>
#include <deque>

static std::deque<ui::Menu> g_menus;
static std::map<std::wstring, util::Ini> g_disk;
static double g_time = 0;
static const wchar_t* const kIni = L"settings.ini";

namespace ui {
Settings settings;
Menu& get(int id) { return g_menus[size_t(id)]; }
int menuCount() { return int(g_menus.size()); }
void rebuildMenu(int id) {
    get(id).items.clear();
    auto build = get(id).rebuild;
    build(get(id));
    remember::pageBuilt(id);
}
}  // namespace ui
namespace util {
std::string fmt(const char* f, ...) { char b[2048]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }
void log(const char*, ...) {}
void notify(const char*, ...) {}
std::wstring dataDir() { return L""; }
std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
bool Ini::load(const std::wstring& p) { *this = g_disk[p]; return true; }
void Ini::saveSoon(const std::wstring& p, const char*) const { g_disk[p] = *this; }
std::string Ini::get(const std::string& k, const std::string& d) const { for (auto& x : kv) if (x.first == k) return x.second; return d; }
int Ini::geti(const std::string& k, int d) const { const std::string v = get(k); return v.empty() ? d : atoi(v.c_str()); }
void Ini::set(const std::string& k, const std::string& v) { for (auto& x : kv) if (x.first == k) { x.second = v; return; } kv.push_back({k, v}); }
void Ini::seti(const std::string& k, int v) { set(k, fmt("%d", v)); }
}  // namespace util
namespace settingsm { void save() {} }
namespace game {
Ped me() { Ped p{}; p.a = 1; return p; }
bool exists(const Entity&) { return true; }
}  // namespace game

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) { ok ? ++g_pass : ++g_fail; if (!ok) printf("FAIL  %s\n", what); }
static std::string stored(const char* k) { return g_disk[kIni].get(std::string("remember.") + k, "-"); }
static void store(const char* k, const char* v) { g_disk[kIni].set(std::string("remember.") + k, v); }

static void start() {  // the game starts again: only settings.ini is still there
    using namespace remember;
    g_menus.clear();
    g_enabled = true, g_loaded = g_restored = g_snapped = g_soon = false;
    g_inControlSince = -1, g_nextPoll = 0, g_lastFlush = -1e9, g_noted = 0;
    g_values.clear(), g_written.clear(), g_defaults.clear(), g_pageKeys.clear(), g_waiting.clear();
    g_time = 0, ui::settings.experimental = false;
}
static void run(double s) { for (const double e = g_time + s; g_time < e; g_time += 0.05) remember::tick(g_time); }
static void go() { remember::load(), remember::snapshotDefaults(), run(9); }
static int page(const char* title) { g_menus.emplace_back(); g_menus.back().title = title; return int(g_menus.size()) - 1; }
static ui::Item& row(int id, bool* b, const char* why, std::function<void()> fn = {}) {
    ui::Item it;
    it.type = ui::Type::Toggle, it.key = it.label = "Row", it.b = b, it.fn = std::move(fn), it.offWhy = why;
    if (*why) it.badge = ui::Badge::NA;
    g_menus[size_t(id)].items.push_back(std::move(it));
    return g_menus[size_t(id)].items.back();
}

int main() {
    bool a = false, b = false;
    int ran = 0;
    const char* const kOld = "Needs a newer ViceHook";

    // An old ViceHook, then a new one
    start(), store("P.Row", "1"), page("P"), row(0, &a, kOld, [&] { ++ran; }), go();
    check(!a && !ran && stored("P.Row") == "1", "off: not set, its change code not run, its value kept");
    start(), page("P"), row(0, &a, "", [&] { ++ran; }), go();
    check(a && ran == 1 && stored("P.Row") == "1", "on at the next start: set, its change code run once, still kept");

    // Two rows of one name keep their places
    a = b = false;
    start(), store("P.Row", "1"), store("P.Row#2", "1"), page("P"), row(0, &a, kOld), row(0, &b, ""), go();
    check(!a && b, "the first off, the second restored");
    b = false, run(4);
    check(stored("P.Row") == "1" && stored("P.Row#2") == "-", "the second switched off: only its own value goes");

    // Two pages that keep their rows under one name
    a = b = false;
    start(), store("P.Row", "-"), page("P"), page("Q"), g_menus[1].rememberAs = "P", row(0, &a, kOld), row(1, &b, ""), go();
    b = true, run(4);
    check(stored("P.Row") == "1", "a row that's off doesn't keep the other page's from being saved");

    // A page made when it's opened
    a = false;
    start(), g_disk.clear(), store("P.Row", "1"), page("P"), g_menus[0].rebuild = [&](ui::Menu&) { row(0, &a, kOld); }, go();
    ui::rebuildMenu(0), run(4);
    check(!a && stored("P.Row") == "1", "a dynamic page's row that's off keeps its value");

    // Remember Options switched off and on, and forgotten
    start(), g_disk.clear(), store("P.Row", "1"), page("P"), row(0, &a, kOld), go();
    remember::setEnabled(false), run(2), remember::setEnabled(true), run(4);
    check(stored("P.Row") == "1", "Remember Options off and on again: kept");
    remember::forget(), run(4);
    check(stored("P.Row") == "-", "Forget Remembered Options: gone");

    // Turn Everything Off
    start(), g_disk.clear(), store("P.Row", "1"), page("P"), row(0, &a, kOld), go();
    remember::beforeOff(), run(4);
    check(stored("P.Row") == "-", "Turn Everything Off: a switch that's off now doesn't come back after an update");

    // A plain N/A row is as it was: not listed, so the second row of that name has the first one's place
    a = b = false;
    start(), g_disk.clear(), store("P.Row", "1"), page("P"), row(0, &a, "").badge = ui::Badge::NA, row(0, &b, ""), go();
    check(!a && b, "plain N/A rows aren't counted, as before");

    // EXP rows, Experimental Options off at the start and switched on later
    auto exp = [&](int id, bool* v, std::function<void()> fn = {}) { row(id, v, "", std::move(fn)).badge = ui::Badge::Exp; };
    auto expStart = [&](std::function<void()> fn = {}) {
        a = false, ran = 0, g_disk.clear();
        start(), store("P.Row", "1"), page("P"), exp(0, &a, std::move(fn)), go();
    };
    expStart([&] { ++ran; });
    check(!a && !ran && stored("P.Row") == "1", "EXP, Experimental off: not set, kept");
    ui::settings.experimental = true, run(4);
    check(a && ran == 1 && stored("P.Row") == "1", "Experimental switched on: set back, its change code run once, still kept");
    a = false, run(4);
    check(!a && stored("P.Row") == "-", "then switched off by the player: forgotten, and it stays off");
    ui::settings.experimental = false, run(4), ui::settings.experimental = true, run(4);
    check(!a && ran == 1, "Experimental off and on again: nothing comes back twice");

    expStart(), ui::settings.experimental = true, remember::setEnabled(false);  // no tick in between
    check(!a && stored("P.Row") == "1", "written before the row got its value back: still kept");

    int n = 5;
    g_disk.clear(), start(), store("P.Number", "9"), page("P");
    ui::Item number;
    number.type = ui::Type::Int, number.key = number.label = "Number", number.i = &n, number.imax = 20, number.badge = ui::Badge::Exp;
    g_menus[0].items.push_back(number), go();
    ui::settings.experimental = true, n = 7, run(4);
    check(n == 7 && stored("P.Number") == "7", "changed by the player before it came back: theirs wins");

    expStart(), remember::beforeOff(), run(1), ui::settings.experimental = true, run(4);
    check(!a && stored("P.Row") == "-", "Turn Everything Off, then Experimental on: it stays off");

    a = false, g_disk.clear(), start(), store("P.Row", "1"), page("P"), exp(0, &a), remember::load(), remember::snapshotDefaults();
    remember::beforeOff(), run(9), ui::settings.experimental = true, run(4);
    check(!a && stored("P.Row") == "-", "the same, pressed before the restore");

    expStart(), remember::forget(), ui::settings.experimental = true, run(4);
    check(!a && stored("P.Row") == "-", "Forget Remembered Options, then Experimental on: it stays off");

    bool there = false;
    a = false, g_disk.clear(), start(), store("P.Row", "1"), page("P"), there = true;
    g_menus[0].rebuild = [&](ui::Menu&) { if (there) exp(0, &a); };
    go(), there = false, ui::rebuildMenu(0), ui::settings.experimental = true, run(4);
    check(!a && stored("P.Row") == "1", "a dynamic page without the row for now: kept");
    there = true, ui::rebuildMenu(0), run(4);
    check(a && stored("P.Row") == "1", "and set back once the row is there");

    a = false, g_disk.clear(), start(), ui::settings.experimental = true, store("P.Row", "1"), page("P"), exp(0, &a), go();
    check(a && stored("P.Row") == "1", "Experimental on from the start: restored as before");

    // Aerosine's Profiles: snapshot and apply
    using Map = std::map<std::string, std::string>;
    a = b = false, ran = 0, g_disk.clear(), start(), page("P"), page("Q"), row(0, &a, "", [&] { ++ran; }), row(1, &b, "");
    check(remember::apply({}) == -1, "profiles: nothing before last time's options are back");
    go(), a = true;
    const Map saved = remember::snapshot();
    check(saved == Map{{"P.Row", "1"}}, "profiles: only what isn't at its default is kept");
    a = false, b = true, run(4);
    check(remember::apply(saved) == 2 && a && !b && ran == 1, "profiles: its options on, the others back, change code run");
    run(4);
    check(stored("P.Row") == "1" && stored("Q.Row") == "-", "profiles: remembered for the next start too");
    check(remember::apply(saved) == 0 && ran == 1, "profiles: switching to it again changes nothing");
    check(remember::apply({}) == 1 && !a && ran == 2, "profiles: all defaults");
    check(remember::apply({{"P.Gone", "1"}, {"P.Row", "x"}}) == 0 && !a, "profiles: an option that's gone or a bad value: left alone");

    a = b = false, start(), g_disk.clear(), page("P"), g_menus[0].rebuild = [&](ui::Menu&) { row(0, &a, ""); }, go();
    check(remember::apply({{"P.Row", "1"}}) == 1 && a, "profiles: a page not opened yet is built for it");

    a = b = false, start(), g_disk.clear(), page("P"), row(0, &a, "", [&] { b = false; }), row(0, &b, ""), go(), b = true;
    check(remember::apply({{"P.Row", "1"}, {"P.Row#2", "1"}}) == 2 && a && b, "profiles: an option that switches another off, both in the profile");

    a = false, start(), g_disk.clear(), page("P"), row(0, &a, kOld), go();
    check(remember::apply({{"P.Row", "1"}}) == 0 && !a, "profiles: a row that can't be used stays off");
    a = false, start(), g_disk.clear(), page("P"), row(0, &a, ""), go(), remember::setEnabled(false), a = true;
    check(remember::snapshot() == Map{{"P.Row", "1"}} && remember::apply({}) == 1 && !a, "profiles: with Remember Options off too");

    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}
