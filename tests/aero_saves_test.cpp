// Aerosine - Save Backups (src/aero_saves.cpp) over a stand-in for ViceHook's save calls.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /D_CRT_SECURE_NO_WARNINGS /Isrc /Isdk\vicehook\inc tests\aero_saves_test.cpp /link /FORCE:UNRESOLVED user32.lib
// (what the menu page needs isn't here, and isn't called)
#define NOMINMAX
#define VICEHOOK_BUILDING
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include "../src/aero_saves.cpp"

static std::vector<std::string> g_notes;
static double g_time = 10;
namespace util {
std::string fmt(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); return b; }
void log(const char*, ...) {}
void notify(const char* f, ...) { char b[1024]; va_list a; va_start(a, f); vsnprintf(b, sizeof b, f, a); va_end(a); g_notes.push_back(b); }
double now() { return g_time; }
}  // namespace util
namespace ui { void refresh() {} bool isOpen() { return false; } int currentMenu() { return 0; } }
static std::string g_list, g_info;
static int g_st = 0, g_backups = 0, g_ok = 1;
static std::string g_restored;
static int give(const std::string& s, char* out, int cap) {
    if (cap > 0) { const int n = std::min(int(s.size()), cap - 1); memcpy(out, s.data(), size_t(n)); out[n] = 0; }
    return int(s.size());
}
static vhx::Calls g_calls = [] {
    vhx::Calls c;
    c.savesState = [] { return g_st; };
    c.savesInfo = [](char* o, int n) { return give(g_info, o, n); };
    c.savesList = [](char* o, int n) { return give(g_list, o, n); };
    c.savesBackup = [] { ++g_backups; return g_ok; };
    c.savesRestore = [](const char* id) { g_restored = id; return g_ok; };
    c.savesCancel = [] { return g_ok; };
    return c;
}();
namespace vhx { const Calls& calls() { return g_calls; } }

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) { ok ? ++g_pass : ++g_fail; if (!ok) printf("FAIL  %s\n", what); }
int main() {
    using namespace aerosaves;
    g_info = "C:\\x\\saves\n20261227-103905\nall good";
    g_list = "{\"id\": \"20261227-103905\", \"before\": false, \"time\": \"20261227-103905\", \"runner\": \"larp.exe\", \"bytes\": 1607759, \"saves\": [\"SARC0000\", \"SARC0001\", \"Player\"]}\n"
             "{\"id\":\"before-20261226-181504\",\"before\":true,\"time\":\"20261226-181504\",\"runner\":\"\",\"bytes\":0,\"saves\":[]}\n";
    read();
    check(g_copies.size() == 2 && g_queued == "20261227-103905" && g_said == "all good", "the list and the info");
    check(g_copies[0].id == "20261227-103905" && g_copies[0].when == "2026-12-27 10:39" && g_copies[0].saves == 3 && !g_copies[0].before && g_copies[0].mb > 1.6 && g_copies[0].mb < 1.61, "a copy's line");
    check(g_copies[1].id == "before-20261226-181504" && g_copies[1].before && g_copies[1].saves == 0, "one from before a restore, without spaces");
    std::string big;
    for (int i = 0; i < 400; ++i) big += "{\"id\": \"c" + std::to_string(i) + "\", \"time\": \"20261227-103905\", \"bytes\": 5, \"saves\": [\"A\"]}\n";
    const std::string keep = g_list;
    g_list = big, read();
    check(g_copies.size() == 400 && g_copies[399].id == "c399", "a list longer than the first buffer");
    g_list = "", read();
    check(g_copies.empty(), "no copies");
    g_list = "junk\n{\"id\": \n{", read();
    check(g_copies.empty(), "a broken list");
    g_list = keep;

    restore("a", "then");
    check(g_restored.empty(), "one press restores nothing");
    restore("b", "then");
    check(g_restored.empty(), "nor does a press on another copy");
    g_time += 7, restore("b", "then");
    check(g_restored.empty(), "nor a second one too late");
    restore("b", "then");
    check(g_restored == "b" && g_asked == Asked::Restore, "the second press asks ViceHook");
    g_st = VH_SAVES_BUSY, g_notes.clear(), tick(g_time);
    check(g_notes.empty() && g_asked == Asked::Restore, "still checking the copy");
    backup();
    check(g_backups == 0, "no copy while it works");
    g_st = VH_SAVES_PENDING, g_time += 1, tick(g_time);
    check(g_asked == Asked::Nothing && g_notes.back().find("start it again") != std::string::npos, "queued: says to restart");
    g_st = VH_SAVES_IDLE, g_ok = 0, g_info = "\n\nthe save folder is gone", backup();
    check(g_asked == Asked::Nothing && g_notes.back() == "ViceHook: the save folder is gone", "refused: says why");
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}
