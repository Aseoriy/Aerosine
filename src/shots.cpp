// Kerosene - Take Screenshot (0.15.0, #305; Visuals > Recording & Capture): the game's picture as a PNG in
// mods\Kerosene\screenshots, without the menu. ViceHook takes it from the next frame (captureScreen) and writes the file.
//
// The game's pause menu and Photo Mode stop Kerosene's frames, and Photo Mode is where a screenshot is wanted most. So a
// thread watches the hotkey's key while no frame comes, and asks ViceHook itself (captureScreen takes any thread). The
// message that it's saved comes once you're back in the game.
#include "kerosene.h"
#include "vhx.h"

#include <atomic>
#include <mutex>

namespace shots {
namespace {
struct Shot { int id; std::string name; };
std::mutex g_mx;
std::vector<Shot> g_waiting;
int g_saved = 0, g_failed = 0;   // since the last message
std::string g_savedName;
std::wstring g_last;             // the last file asked for: two in one second get a number
std::wstring g_dir;              // set on the UI fiber, before the thread starts
std::atomic<int> g_key{0};
std::atomic<uint64_t> g_frame{0};  // GetTickCount64 at Kerosene's last frame
std::atomic<bool> g_stop{false};
constexpr uint64_t kStalled = 500;  // ms without a frame: the game is paused
double g_deaf = 0;                  // the hotkey's own press is ignored until then

void settle() {  // with the lock. Also while the game is paused: ViceHook has room for 8 at once
    for (size_t i = 0; i < g_waiting.size();) {
        const int is = vhx::calls().captureScreenState(g_waiting[i].id);
        if (!is) { ++i; continue; }
        if (is > 0) ++g_saved, g_savedName = g_waiting[i].name;
        else ++g_failed;
        g_waiting.erase(g_waiting.begin() + long(i));
    }
}
bool take() {  // any thread
    std::lock_guard<std::mutex> lock(g_mx);
    settle();
    if (g_waiting.size() >= 4) return false;
    CreateDirectoryW(g_dir.c_str(), nullptr);
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t base[40];
    swprintf(base, std::size(base), L"%04d-%02d-%02d %02d-%02d-%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    std::wstring name = std::wstring(base) + L".png";
    for (int i = 2; i < 100 && (name == g_last || GetFileAttributesW((g_dir + L"\\" + name).c_str()) != INVALID_FILE_ATTRIBUTES); ++i)
        name = std::wstring(base) + L" (" + std::to_wstring(i) + L").png";
    const int id = vhx::calls().captureScreen(util::toUtf8(g_dir + L"\\" + name).c_str(), FALSE);
    if (id <= 0) return false;
    g_last = name;
    g_waiting.push_back({id, util::toUtf8(name)});
    return true;
}

bool gameInFront() {
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    return pid == GetCurrentProcessId();
}
DWORD WINAPI watch(void* self) {
    bool was = true;
    while (!g_stop.load()) {
        const bool paused = GetTickCount64() - g_frame.load() > kStalled && !instance::otherCopyOwns();
        const int key = g_key.load();
        const bool down = paused && key && (GetAsyncKeyState(key) & 0x8000) && gameInFront();
        if (down && !was) take();
        was = paused ? down : true;  // held since before the pause: not a press
        Sleep(paused && key ? 15 : 200);
    }
    FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);
    return 0;
}
void unload() { g_stop = true; }
void startWatch() {
    static bool s_tried = false;
    if (s_tried) return;
    s_tried = true;
    HMODULE self = nullptr;
    if (!util::onPluginUnload(&unload)) return;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&watch), &self)) return;
    if (HANDLE h = CreateThread(nullptr, 256 * 1024, watch, self, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr)) CloseHandle(h);
    else FreeLibrary(self);
}
void press() {
    if (const std::string why = vhx::why(vhx::Feature::Screenshots); !why.empty()) return util::notify("%s", why.c_str());
    if (!take()) util::notify("Couldn't take a screenshot (ViceHook.log has the reason)");
}
}  // namespace

bool g_unloaded = false;

void tick(double now) {
    if (g_unloaded) return;  // Unload is a menu row: the rest of its frame still comes here
    if (!vhx::ready(vhx::Feature::Screenshots)) {
        if (ui::hotkeyPressed(ui::Hotkey::Screenshot)) press();
        return;
    }
    if (g_dir.empty()) g_dir = util::dataDir() + L"screenshots";
    const uint64_t ms = GetTickCount64(), before = g_frame.exchange(ms);
    if (before && ms - before > kStalled) g_deaf = now + 0.5;  // a press during the pause was the thread's, and can come in late
    const int key = ui::hotkey(ui::Hotkey::Screenshot);
    g_key = key;
    if (key) startWatch();
    if (ui::hotkeyPressed(ui::Hotkey::Screenshot) && now >= g_deaf) press();

    int saved = 0, failed = 0;
    std::string name;
    {
        std::lock_guard<std::mutex> lock(g_mx);
        if (g_waiting.empty() && !g_saved && !g_failed) return;
        settle();
        std::swap(saved, g_saved), std::swap(failed, g_failed);
        name = g_savedName;
    }
    if (saved == 1) util::notify(i18n::tr("Screenshot saved: %s").c_str(), name.c_str());
    else if (saved) util::notify(i18n::tr("%d screenshots saved").c_str(), saved);
    if (failed) util::notify("Couldn't save the screenshot (ViceHook.log has the reason)");
}

void stop() {  // Unload Kerosene: no frame comes any more, and that's no pause
    g_unloaded = true;
    g_key = 0;
}

void rows(ui::Menu& m) {
    m.action("Take Screenshot", "Saves the game's picture as a PNG in mods\\Aerosine\\screenshots, without the menu. A key you pick for it works in Photo Mode too, a pad combo doesn't.", [] { press(); })
        .markNew("0.15.0")
        .offIf(vhx::why(vhx::Feature::Screenshots));
    settingsm::hotkeyRow(m, ui::Hotkey::Screenshot, "Screenshot Hotkey");
    m.markNew("0.15.0");
}
}  // namespace shots
