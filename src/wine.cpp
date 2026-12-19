// Kerosene - Linux: Wine, Proton and Gamescope (0.12.1).
//
// Kerosene runs under Wine and Proton just as it does on Windows: the same Kerosene.asi and ViceHook.dll, loaded by the
// same layers. This file only notices Wine and helps where Linux differs; on Windows ntdll has no wine_get_version, so
// nothing here does anything there.
//  - One log line with what a Linux bug report needs: Wine's version, the host, the session (X11 or Wayland), the
//    desktop, Gamescope, Proton's Wayland driver (#22, #38, #87).
//  - Gamescope (Steam Deck's game mode, a gamescope session): Wine's X11 driver keeps the keyboard from the game when it
//    asks the window manager for focus, so the menu never sees a key (#38, To0wnn). With UseTakeFocus=N (Wine's
//    HKCU\Software\Wine\X11 Driver) it doesn't. Set once, only when it isn't set at all (yours is left alone), and the
//    player is told to restart once: Wine reads it when the game starts.
//  - Gamescope keeps showing the overlay's last picture when ViceHook hides its window (nothing left to draw): the menu
//    or a notification seems to stay on screen (#38). A pixel with an alpha of 1 (not visible) for a moment after
//    Kerosene's last drawing and its last notification lets Gamescope show the empty overlay first.
//  - Wayland without Proton's Wayland driver: the menu can be black, invisible or flicker (#22, #87). One tip, once.
#include "kerosene.h"

#include <cstdio>
#include <cstring>

#pragma comment(lib, "advapi32.lib")

namespace wine {
namespace {
bool g_checked = false, g_wine = false, g_gamescope = false, g_wayland = false;
char g_version[64] = "";
std::string g_host;
double g_lastDraw = -1e9, g_lastToast = -1e9;
// ViceHook shows a notification for 4.5 s and fades it for 0.4 s (overlay.cpp kToastMs, kFadeMs); then Gamescope needs
// a frame or two of the empty overlay.
constexpr double kLinger = 0.4, kToastLinger = 4.5 + 0.4 + 0.4;

std::string env(const char* name) {
    char b[1024];
    const DWORD n = GetEnvironmentVariableA(name, b, sizeof(b));
    return n > 0 && n < sizeof(b) ? std::string(b, n) : std::string();
}

void check() {
    if (g_checked) return;
    g_checked = true;
    HMODULE nt = GetModuleHandleW(L"ntdll.dll");
    if (!nt) return;
    using VersionFn = const char*(__cdecl*)();
    auto version = reinterpret_cast<VersionFn>(reinterpret_cast<void*>(GetProcAddress(nt, "wine_get_version")));
    if (!version) return;
    g_wine = true;
    if (const char* v = version()) snprintf(g_version, sizeof(g_version), "%s", v);
    using HostFn = void(__cdecl*)(const char**, const char**);
    if (auto host = reinterpret_cast<HostFn>(reinterpret_cast<void*>(GetProcAddress(nt, "wine_get_host_version")))) {
        const char* sys = nullptr;
        const char* rel = nullptr;
        host(&sys, &rel);
        g_host = std::string(sys ? sys : "?") + (rel ? std::string(" ") + rel : std::string());
    }
    g_gamescope = !env("GAMESCOPE_WAYLAND_DISPLAY").empty() || util::lower(env("XDG_CURRENT_DESKTOP")) == "gamescope";
    g_wayland = util::lower(env("XDG_SESSION_TYPE")) == "wayland" || !env("WAYLAND_DISPLAY").empty();
}

bool waylandDriver() {
    // Proton's Wayland driver (PROTON_ENABLE_WAYLAND=1; Wine's winewayland.drv): the game draws straight to Wayland.
    return GetModuleHandleW(L"winewayland.drv") != nullptr || env("PROTON_ENABLE_WAYLAND") == "1";
}

const char* orNone(const std::string& s) { return s.empty() ? "-" : s.c_str(); }

// Gamescope: Wine's UseTakeFocus off, once, if it isn't set (#38).
void takeFocus() {
    static const char kKey[] = "Software\\Wine\\X11 Driver";
    HKEY k = nullptr;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, kKey, 0, KEY_QUERY_VALUE, &k) == ERROR_SUCCESS) {
        char v[32] = "";
        DWORD type = 0, size = sizeof(v) - 1;
        const LONG r = RegQueryValueExA(k, "UseTakeFocus", nullptr, &type, reinterpret_cast<BYTE*>(v), &size);
        RegCloseKey(k);
        if (r == ERROR_SUCCESS) {
            v[size < sizeof(v) ? size : sizeof(v) - 1] = 0;
            util::log("Linux: Gamescope; Wine's UseTakeFocus is set (%s), left as it is (N lets the menu get your keys)", v);
            return;
        }
    }
    k = nullptr;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, kKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr) != ERROR_SUCCESS) {
        util::log("Linux: Gamescope, but Wine's settings (HKCU\\%s) couldn't be opened to turn UseTakeFocus off: if the "
                  "menu doesn't get your keys, set UseTakeFocus=N there yourself (INSTALL.txt, Linux)", kKey);
        return;
    }
    const LONG r = RegSetValueExA(k, "UseTakeFocus", 0, REG_SZ, reinterpret_cast<const BYTE*>("N"), 2);
    RegCloseKey(k);
    if (r != ERROR_SUCCESS) {
        util::log("Linux: Gamescope, but UseTakeFocus=N couldn't be saved in HKCU\\%s (error %ld)", kKey, long(r));
        return;
    }
    util::log("Linux: Gamescope: set UseTakeFocus=N in HKCU\\%s (it wasn't set), so Wine hands the game the keyboard "
              "from the next start on (#38)", kKey);
    util::notify("Gamescope: Aero Menu turned off Wine's UseTakeFocus so the menu gets your keys. Restart the game once");
}
}  // namespace

bool detected() {
    check();
    return g_wine;
}
bool gamescope() {
    check();
    return g_wine && g_gamescope;
}

void startup() {
    if (!detected()) return;
    const bool wl = waylandDriver();
    util::log("Linux: Wine %s on %s; session %s (WAYLAND_DISPLAY %s, DISPLAY %s), desktop %s, Gamescope %s, "
              "Proton's Wayland driver %s",
              g_version[0] ? g_version : "?", g_host.empty() ? "?" : g_host.c_str(), orNone(env("XDG_SESSION_TYPE")),
              orNone(env("WAYLAND_DISPLAY")), orNone(env("DISPLAY")), orNone(env("XDG_CURRENT_DESKTOP")),
              g_gamescope ? "yes" : "no", wl ? "on" : "off");
    if (g_gamescope) {
        takeFocus();
        return;
    }
    if (!g_wayland || wl) return;
    // Wayland through XWayland: the overlay can come out black or not at all (#22) or flicker (#87). Once, ever.
    util::log("Linux: Wayland through XWayland: if the menu is black, invisible or flickers, play borderless (Alt+Enter) "
              "or start the game with PROTON_ENABLE_WAYLAND=1 (#22, #87)");
    const std::wstring file = util::dataDir() + L"settings.ini";
    util::Ini ini;
    ini.load(file);
    if (ini.geti("linux_wayland_tip", 0) != 0) return;
    ini.seti("linux_wayland_tip", 1);
    ini.save(file, nullptr);
    util::notify("Linux on Wayland: menu black or flickering? Play borderless (Alt+Enter), or add "
                 "PROTON_ENABLE_WAYLAND=1 to the game's launch options");
}

void frame(double now, bool drew) {
    if (!gamescope()) return;
    if (drew) {
        g_lastDraw = now;
        return;
    }
    if (now - g_lastDraw < kLinger || now - g_lastToast < kToastLinger)
        drawRect(0.f, 0.f, ui::PX(1.f), ui::PY(1.f), 0x00000001u);
}

void noteToast() {
    if (detected()) g_lastToast = util::now();
}

std::string scripts(std::string s) {
    if (!detected()) return s;
    for (const char* from : {"update.bat", "install.bat"}) {
        const std::string f = from, t = f.substr(0, f.size() - 3) + "sh";
        for (size_t p = s.find(f); p != std::string::npos; p = s.find(f, p + t.size())) s.replace(p, f.size(), t);
    }
    return s;
}
}  // namespace wine
