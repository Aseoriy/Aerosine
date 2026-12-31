// Kerosene - Menu settings, diagnostics, about. Settings live in Kerosene\settings.ini.
//
// Translations (0.10.0): Settings > Language, by xuanwoa (github.com/xuanwoa, pull request #15).
#include "kerosene.h"
#include "aero_extras.h"
#include "aero_law.h"
#include "aero_profiles.h"
#include "aero_saves.h"
#include "aero_filter.h"
#include "aero_filter_kits.h"
#include "aero_road.h"
#include "drivetrain.h"
#include "surface_grip.h"
#include "vhx.h"
#include "workshop.h"
#include "fulltest.h"

#include <ctime>

extern bool g_unloaded;  // main.cpp

namespace settingsm {
namespace {
std::wstring path() { return util::dataDir() + L"settings.ini"; }
int g_waiting = -1;  // the hotkey waiting for a key press (Settings > Hotkeys), or -1
int g_languageChoice = 0;

// Read the last maxBytes of a log file without failing if another module has it open for writing.
std::string readLogTail(const std::wstring& filePath, size_t maxBytes, bool* found) {
    if (found) *found = false;
#if defined(_WIN32) && defined(_MSC_VER)
    HANDLE h = CreateFileW(filePath.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return {};
    if (found) *found = true;
    LARGE_INTEGER sz{};
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart <= 0) {
        CloseHandle(h);
        return {};
    }
    const uint64_t total = static_cast<uint64_t>(sz.QuadPart);
    const bool truncated = total > maxBytes;
    const uint64_t toRead = truncated ? maxBytes : total;
    if (truncated) {
        LARGE_INTEGER off{};
        off.QuadPart = static_cast<LONGLONG>(total - toRead);
        SetFilePointerEx(h, off, nullptr, FILE_BEGIN);
    }
    std::string buf(static_cast<size_t>(toRead), '\0');
    DWORD got = 0;
    if (!ReadFile(h, &buf[0], static_cast<DWORD>(toRead), &got, nullptr)) {
        CloseHandle(h);
        return {};
    }
    CloseHandle(h);
    buf.resize(got);
    if (truncated) {
        const size_t nl = buf.find('\n');
        if (nl != std::string::npos && nl + 1 < buf.size()) buf.erase(0, nl + 1);
        return util::fmt("... (truncated: showing last %zu KB of %llu KB)\n", buf.size() / 1024,
                         static_cast<unsigned long long>(total / 1024)) + buf;
    }
    return buf;
#else
    FILE* f = _wfopen(filePath.c_str(), L"rb");
    if (!f) return {};
    if (found) *found = true;
    fseek(f, 0, SEEK_END);
    const long total = ftell(f);
    if (total <= 0) {
        fclose(f);
        return {};
    }
    const bool truncated = static_cast<size_t>(total) > maxBytes;
    const size_t toRead = truncated ? maxBytes : static_cast<size_t>(total);
    if (truncated) fseek(f, total - static_cast<long>(toRead), SEEK_SET);
    else fseek(f, 0, SEEK_SET);
    std::string buf(toRead, '\0');
    buf.resize(fread(&buf[0], 1, toRead, f));
    fclose(f);
    return buf;
#endif
}

// Resolve the active Windows Desktop (via dynamic SHGetKnownFolderPath so we need no static shell32/ole32 link),
// falling back to %USERPROFILE%\Desktop, %OneDrive%\Desktop, or mods\Kerosene\.
std::wstring diagnosticExportDir(bool* isDesktop) {
    if (isDesktop) *isDesktop = false;
#if defined(_WIN32) && defined(_MSC_VER)
    auto dirExists = [](const std::wstring& d) {
        const DWORD a = GetFileAttributesW(d.c_str());
        return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
    };
    struct RawGuid { uint32_t d1; uint16_t d2, d3; uint8_t d4[8]; };
    static const RawGuid kFolderDesktop = {0xB4BFCC3Au, 0xDB2Cu, 0x424Cu, {0xB0, 0x29, 0x7F, 0xE9, 0x9A, 0x87, 0xC6, 0x41}};
    using GetKnownFn = long(WINAPI*)(const RawGuid*, DWORD, HANDLE, wchar_t**);
    using FreeFn = void(WINAPI*)(void*);
    HMODULE sh = LoadLibraryW(L"shell32.dll");
    HMODULE ole = LoadLibraryW(L"ole32.dll");
    if (sh && ole) {
        auto getKnown = reinterpret_cast<GetKnownFn>(reinterpret_cast<void*>(GetProcAddress(sh, "SHGetKnownFolderPath")));
        auto freeMem = reinterpret_cast<FreeFn>(reinterpret_cast<void*>(GetProcAddress(ole, "CoTaskMemFree")));
        if (getKnown && freeMem) {
            wchar_t* raw = nullptr;
            if (getKnown(&kFolderDesktop, 0, nullptr, &raw) >= 0 && raw && *raw) {
                std::wstring d(raw);
                freeMem(raw);
                while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
                if (dirExists(d)) {
                    FreeLibrary(ole);
                    FreeLibrary(sh);
                    if (isDesktop) *isDesktop = true;
                    return d + L"\\";
                }
            } else if (raw) {
                freeMem(raw);
            }
        }
    }
    if (ole) FreeLibrary(ole);
    if (sh) FreeLibrary(sh);
    wchar_t buf[2048] = {};
    for (const wchar_t* env : {L"USERPROFILE", L"OneDrive"}) {
        const DWORD n = GetEnvironmentVariableW(env, buf, 2047);
        if (n > 0 && n < 2047) {
            std::wstring d(buf, n);
            while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
            d += L"\\Desktop";
            if (dirExists(d)) {
                if (isDesktop) *isDesktop = true;
                return d + L"\\";
            }
        }
    }
#endif
    return util::dataDir();
}

void exportDiagnosticLog() {
    if (!jobs::post("Export Diagnostic Log", [] {
            std::time_t now = std::time(nullptr);
            std::tm tm{};
#ifdef _WIN32
            localtime_s(&tm, &now);
#else
            localtime_r(&now, &tm);
#endif
            char stamp[32] = {};
            std::strftime(stamp, sizeof(stamp), "%Y%m%d-%H%M%S", &tm);
            char iso[32] = {};
            std::strftime(iso, sizeof(iso), "%Y-%m-%d %H:%M:%S", &tm);

            const uint32_t gv = getGameVersion();
            const uint32_t vh = getHookVersion();
            const std::wstring mods = util::moduleDir();
            const std::wstring data = util::dataDir();
            const std::wstring tools = data + L"tools\\";
            for (int i = 0; i < 50 && vpreview::gameFolder().empty() && vpreview::gameFolderLooking(); ++i) WAIT(100);  // at most 5 s
            const std::wstring game = vpreview::gameFolder();

            std::string report;
            report.reserve(32768);
            report += "=== Aerosine Diagnostic Report ===\n";
            report += util::fmt("Generated:    %s\n", iso);
            report += util::fmt("Aerosine:     v%s (Kerosene " KEROSENE_VERSION_STRING ", Addon API %u.%u)\n", AEROSINE_VERSION_STRING,
                                KEROSENE_ADDON_ABI_MAJOR, KEROSENE_ADDON_ABI_MINOR);
            report += util::fmt("Game Build:   %u (%s)\n", gv, gv == KEROSENE_GAME_BUILD ? KEROSENE_GAME_BUILD_STR " OK" : "untested");
            report += util::fmt("ViceHook:     %u.%u.%u\n", (vh >> 16) & 0xFF, (vh >> 8) & 0xFF, vh & 0xFF);
            report += util::fmt("Layer:        %s\n", ui::layerName());
            report += util::fmt("Wine/Proton:  %s (Gamescope: %s)\n", wine::detected() ? "yes" : "no",
                                wine::gamescope() ? "yes" : "no");
            report += util::fmt("One Copy:     %s\n", instance::status().c_str());
            report += util::fmt("Spawning:     %s\n", vspawn::status().c_str());
            report += "\n=== ViceHook Features ===\n";
            report += vhx::report();
            report += "\n=== Paths ===\n";
            report += "Mods:         " + util::toUtf8(mods) + "\n";
            report += "Data:         " + util::toUtf8(data) + "\n";
            report += "Tools:        " + util::toUtf8(tools) + "\n";
            report += "Game:         " + (game.empty() ? std::string("(not detected)") : util::toUtf8(game)) + "\n";
            report += "\n=== Addons ===\n";
            report += addons::diagnosticSummary();
            report += "\n=== Workshop ===\n";
            report += workshop::diagnosticSummary();

            auto parentOf = [](std::wstring d) {
                while (!d.empty() && (d.back() == L'\\' || d.back() == L'/')) d.pop_back();
                const size_t s = d.find_last_of(L"\\/");
                return s == std::wstring::npos ? std::wstring() : d.substr(0, s + 1);
            };
            const std::wstring parent = parentOf(mods);
            constexpr size_t kTailBytes = 256u * 1024u;
            const std::pair<const char*, std::wstring> logs[] = {
                {"ViceHook.log", mods + L"ViceHook.log"},
                {"ViceHook.log (parent)", parent.empty() ? L"" : parent + L"ViceHook.log"},
                {"vise.log", mods + L"vise.log"},
                {"vise.log (parent)", parent.empty() ? L"" : parent + L"vise.log"},
            };
            bool anyLog = false;
            for (const auto& [label, logPath] : logs) {
                if (logPath.empty()) continue;
                bool found = false;
                std::string tail = readLogTail(logPath, kTailBytes, &found);
                if (!found) continue;
                anyLog = true;
                report += util::fmt("\n=== %s (%s) ===\n", label, util::toUtf8(logPath).c_str());
                report += tail;
                if (!report.empty() && report.back() != '\n') report += '\n';
            }
            if (!anyLog) report += "\n=== Logs ===\n  (no ViceHook.log or vise.log found next to Aerosine.asi)\n";

            bool onDesktop = false;
            const std::wstring outDir = diagnosticExportDir(&onDesktop);
            auto tryWriteIn = [&](const std::wstring& dir, std::string* savedName, std::wstring* savedPath) {
                std::string name = util::fmt("Aerosine-Diagnostic-%s.txt", stamp);
                std::wstring p = dir + util::toWide(name);
                for (int seq = 2; util::fileExists(p) && seq < 100; ++seq) {
                    name = util::fmt("Aerosine-Diagnostic-%s-%d.txt", stamp, seq);
                    p = dir + util::toWide(name);
                }
                if (!util::writeFile(p, report)) return false;
                *savedName = std::move(name);
                *savedPath = std::move(p);
                return true;
            };
            std::string fileName;
            std::wstring outPath;
            bool ok = tryWriteIn(outDir, &fileName, &outPath);
            if (!ok && onDesktop) {
                onDesktop = false;
                ok = tryWriteIn(util::dataDir(), &fileName, &outPath);
            }
            if (ok) {
                util::log("diagnostic report exported to %s", util::toUtf8(outPath).c_str());
                util::toast(onDesktop ? "Diagnostic log saved to Desktop: %s" : "Diagnostic log saved to Aerosine folder: %s",
                            fileName.c_str());
            } else {
                util::notify("Couldn't export diagnostic log (ViceHook.log)");
            }
        })) {
        util::notify("Couldn't queue diagnostic log export (worker busy)");
    }
}

// Diagnostics > ViceHook Features (0.15.0): what the newer ViceHook calls (vhx.h) give Kerosene here, what's off first, with
// why. Built when it's opened.
void buildVhxPage(ui::Menu& m) {
    using vhx::Feature;
    using vhx::State;
    std::vector<Feature> order;
    for (State s : {State::OldViceHook, State::NotThisGame, State::Ready})
        for (int i = 0; i < int(Feature::Count); ++i)
            if (vhx::state(Feature(i)) == s) order.push_back(Feature(i));

    // What to do comes first. One update fixes every row an older ViceHook turns off: the newest version any of them needs.
    std::string what = "Everything Aerosine uses from ViceHook is ready.";
    const State worst = vhx::state(order.front());
    if (worst == State::OldViceHook) {
        Feature most = order.front();
        for (Feature f : order)
            if (vhx::state(f) == State::OldViceHook && vhx::needs(f) > vhx::needs(most)) most = f;
        what = i18n::tr("Some features are off.") + " " + vhx::why(most);
    } else if (worst == State::NotThisGame) {
        what = "ViceHook can't do some things in this game version yet. Nothing is wrong with your files.";
    }
    m.info("Ready to Use", what, [] { return util::fmt("%d of %d", vhx::readyCount(), int(Feature::Count)); });
    for (Feature f : order) {
        const State s = vhx::state(f);
        m.info(vhx::name(f), s == State::Ready ? "Your ViceHook.dll has this." : vhx::why(f),
               [s] { return i18n::tr(s == State::Ready ? "ready" : "off"); });
    }
}

struct NativeCheck { const char* feature; const char* name; uint64_t id; };
// The natives each feature group stands on, checked with nativeExists in the running game.
const NativeCheck kChecks[] = {
    {"Spawner", "spawnVehicle (ViceHook)", 0},
    {"Spawner", "IS_MODEL_A_VEHICLE", 0xD21824F5CAB09D98ull},
    {"Spawner", "SET_PED_INTO_VEHICLE", 0x61E3F9C208A4F29Dull},
    {"Spawner", "DELETE_VEHICLE", 0x73B58F071DF56F62ull},
    {"Vehicle", "SET_VEHICLE_FIXED", 0x562E51A9867EED7Dull},
    {"Vehicle", "SET_VEHICLE_CHEAT_POWER_INCREASE", 0xAD41E5E73182066Bull},
    {"Vehicle", "MODIFY_VEHICLE_TOP_SPEED", 0x8B353295CA526C73ull},
    {"Vehicle", "GET_ENTITY_SPEED (speedometer)", 0x5ACC207E04945AEFull},
    {"Model", "SET_PLAYER_MODEL", 0x895CEAF912BFC7FFull},
    {"Model", "IS_MODEL_A_PED", 0x292E82253C0F6216ull},
    {"Story", "_CREATE_PERSISTENT_CHARACTER", 0x9A7C26AEB0891C98ull},
    {"NPC", "GET_PED_NEARBY_PEDS", 0x8173B594DC070A03ull},
    {"NPC", "GET_CLOSEST_PED", 0x58807E9B3CC54789ull},
    {"NPC", "GET_SCREEN_COORD_FROM_WORLD_COORD", 0x3374F13934AF2850ull},
    {"NPC", "TASK_COMBAT_PED", 0xF8453B7B0E991B7Bull},
    {"NPC", "TASK_FLEE_PED", 0x9202831602BAE8A5ull},
    {"NPC", "_GIVE_WEAPON_COLLECTION_TO_PED", 0x338DA2FB7665FB50ull},
    {"Weapons", "VI_GIVE_ITEM_TO_PED_ASYNC", 0xF6B90B9A3B4F8493ull},
    {"Weapons", "IS_PED_CARRYING_WEAPON (loadouts)", 0x2BD74AAD0D65E791ull},
    {"Weapons", "_REMOVE_PED_WEAPONS_OF_TYPE (loadouts)", 0xEA2BB98924C11E6Cull},
    {"Freecam", "CREATE_CAMERA", 0x15B993B9A8320786ull},
    {"Freecam", "RENDER_SCRIPT_CAMS", 0x1B6BD1B0CCD7EE98ull},
    {"World", "SET_TIME_SCALE", 0xAF7AB7A9697D509Full},
    {"World", "SET_WEATHER_TYPE", 0x01F6A4A5A6E8B0E5ull},
    {"World", "_SET_WEATHER_TYPE_FROZEN (Keep This Weather)", 0x247EEB5028B53208ull},
    {"World", "_GET_FORCED_WEATHER", 0x0A2C87B322A9F541ull},
    {"World", "CLEAR_AREA", 0x15882A4EC477D569ull},
};
}  // namespace

// settings.ini's name for a hotkey's pad combo: menu_key -> menu_pad.
static std::string padIniKey(ui::Hotkey h) {
    std::string k = ui::hotkeyIniKey(h);
    if (k.size() > 4 && k.compare(k.size() - 4, 4, "_key") == 0) k.resize(k.size() - 4);
    return k + "_pad";
}

// A pad combo picked for h (0.11.0): not one another mod uses, not one another hotkey has (the menu's automatic RB +
// d-pad left included: pick another for the menu first).
static void bindPad(ui::Hotkey h, int combo) {
    std::string who;
    const std::string name = ui::padComboName(combo);
    if (ui::reservedPad(combo, &who)) {
        util::notify("%s is %s: pick another pair", name.c_str(), i18n::tr(who).c_str());
        return ui::refresh();
    }
    for (int j = 0; j < int(ui::Hotkey::Count); ++j) {
        if (j == int(h) || !ui::padCombosClash(ui::padCombo(ui::Hotkey(j)), combo)) continue;
        util::notify("%s is already %s: change that one first", name.c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
        return ui::refresh();
    }
    if (keybinds::padUsed(combo, &who)) {  // a key binding's (0.11.0)
        util::notify("%s: change that key binding first", who.c_str());
        return ui::refresh();
    }
    if (input::padUsed(combo, &who)) {  // an addon's hotkey (0.13.5)
        util::notify("%s: change that one first (Addon Hotkeys)", who.c_str());
        return ui::refresh();
    }
    if (!ui::noclipSpeedKey(h) && ui::askLoneButton(combo)) return rebindHotkey(h);  // 0.15.5: once more, or another button
    ui::settings.pads[int(h)] = combo;
    save();
    if (combo & (0x0001 | 0x0002 | 0x0004 | 0x0008 | 0x1000 | 0x2000)) {
        if (h == ui::Hotkey::Menu)
            util::notify("%s: %s on a pad", i18n::tr(ui::hotkeyLabel(h)).c_str(), name.c_str());
        else  // a combo with a button the open menu moves with: it runs with the menu closed
            util::notify("%s: %s on a pad (with the menu closed)", i18n::tr(ui::hotkeyLabel(h)).c_str(), name.c_str());
    } else {
        util::notify("%s: %s on a pad", i18n::tr(ui::hotkeyLabel(h)).c_str(), name.c_str());
    }
    ui::refresh();
}

// Reload Plugins (0.11.0): its key is ViceHook's own (Insert unless changed; ViceHook.ini), changed through ViceHook 0.3.3's
// setHookKey. Asked for on Discord: OptiScaler's overlay is on Insert too, so opening it reloaded every plugin.
static void rebindReload(int vk) {
    const ui::Hotkey h = ui::Hotkey::ReloadPlugins;
    const int now = ui::vhKey(1);
    if (!ui::vhKeysChangeable()) {
        util::notify("This ViceHook.dll keeps Insert for Reload Plugins: install Aerosine 0.11.0's ViceHook.dll (update.bat)");
        return ui::refresh();
    }
    if (vk == ui::kCaptureClear) vk = 0;  // Esc: no key
    if (vk == now) {
        util::notify("%s unchanged", i18n::tr(ui::hotkeyLabel(h)).c_str());
        return ui::refresh();
    }
    std::string who;
    if (vk) {
        if (ui::reservedKey(vk, &who)) {
            util::notify("%s is %s: pick another key", ui::keyName(vk).c_str(), i18n::tr(who).c_str());
            return ui::refresh();
        }
        for (int j = 0; j < int(ui::Hotkey::Count); ++j) {
            if (j == int(h) || ui::hotkey(ui::Hotkey(j)) != vk) continue;
            if (ui::settings.keys[j] > 0) {  // picked: change that one first; automatic: it moves to a spare key
                util::notify("%s is already %s: change that one first", ui::keyName(vk).c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
                return ui::refresh();
            }
        }
        if (keybinds::keyUsed(vk, -1, &who)) {
            util::notify("%s: change that key binding first", who.c_str());
            return ui::refresh();
        }
        if (input::keyUsed(vk, -1, &who)) {  // an addon's hotkey (0.13.5)
            util::notify("%s: change that one first (Addon Hotkeys)", who.c_str());
            return ui::refresh();
        }
    }
    if (!ui::vhSetKey(1, vk)) {
        util::notify("ViceHook didn't take %s for Reload Plugins", vk ? ui::keyName(vk).c_str() : i18n::tr("no key").c_str());
        return ui::refresh();
    }
    util::log("hotkeys: ViceHook's plugin reload: %s -> %s", now ? ui::keyName(now).c_str() : "none",
              vk ? ui::keyName(vk).c_str() : "none");
    if (vk)
        util::notify("%s: %s (kept in ViceHook.ini)", i18n::tr(ui::hotkeyLabel(h)).c_str(), ui::keyName(vk).c_str());
    else
        util::notify("%s: no key (the console's reload command and a pad combo still work)", i18n::tr(ui::hotkeyLabel(h)).c_str());
    ui::refresh();
}

// Press a hotkey's row, then the new key, or hold two pad buttons together (0.11.0). Esc: no key (the menu's goes back
// to automatic); Backspace, - or B alone: cancelled. Two hotkeys can't share a key or a combo, nor a hotkey and a key
// binding. Also for the pages of the features a hotkey runs (Vehicle > Auto Drive, Vehicle Jump). From akarakalp's #92
// (0.11.0).
void rebindHotkey(ui::Hotkey h) {
    g_waiting = int(h);
    ui::refresh();
    ui::captureKey([h](int vk) {
        g_waiting = -1;
        if (!vk) {
            util::notify("%s unchanged", i18n::tr(ui::hotkeyLabel(h)).c_str());
            return ui::refresh();
        }
        if (vk & ui::kPadCaptured) return bindPad(h, vk & 0xFFFF);
        if (h == ui::Hotkey::ReloadPlugins) return rebindReload(vk);
        if (vk == ui::kCaptureClear) {  // Esc: no key; the menu can't be without one, so its goes back to automatic
            ui::settings.keys[int(h)] = h == ui::Hotkey::Menu ? 0 : -1;
            save();
            if (h == ui::Hotkey::Menu)
                util::notify("%s: back to %s (the menu always has a key)", i18n::tr(ui::hotkeyLabel(h)).c_str(), ui::keyName(ui::hotkey(h)).c_str());
            else
                util::notify("%s: no key", i18n::tr(ui::hotkeyLabel(h)).c_str());
            return ui::refresh();
        }
        std::string who;
        if (ui::reservedKey(vk, &who)) {
            util::notify("%s is %s: pick another key", ui::keyName(vk).c_str(), i18n::tr(who).c_str());
            return ui::refresh();
        }
        if (keybinds::keyUsed(vk, -1, &who)) {  // a key binding's, with or without Ctrl / Alt / Shift (0.11.0)
            util::notify("%s: change that key binding first", who.c_str());
            return ui::refresh();
        }
        if (input::keyUsed(vk, -1, &who)) {  // an addon's hotkey, with any modifiers (0.13.5)
            util::notify("%s: change that one first (Addon Hotkeys)", who.c_str());
            return ui::refresh();
        }
        // A key you picked for another hotkey: change that one first. One an automatic hotkey has: that one moves to a
        // spare key.
        int moved = -1;
        for (int j = 0; j < int(ui::Hotkey::Count); ++j) {
            if (j == int(h) || ui::hotkey(ui::Hotkey(j)) != vk) continue;
            if (ui::settings.keys[j] > 0) {
                util::notify("%s is already %s: change that one first", ui::keyName(vk).c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
                return ui::refresh();
            }
            moved = j;
        }
        ui::settings.keys[int(h)] = vk;
        save();
        if (moved >= 0)
            util::notify("%s: %s (%s moves to %s)", i18n::tr(ui::hotkeyLabel(h)).c_str(), ui::keyName(vk).c_str(),
                         i18n::tr(ui::hotkeyLabel(ui::Hotkey(moved))).c_str(),
                         ui::hotkey(ui::Hotkey(moved)) ? ui::keyName(ui::hotkey(ui::Hotkey(moved))).c_str() : i18n::tr("no key").c_str());
        else
            util::notify("%s: %s", i18n::tr(ui::hotkeyLabel(h)).c_str(), ui::keyName(vk).c_str());
        ui::refresh();
    });
}

// Its key and its pad combo, short enough for the row: "F11", "F4 (auto) / RB+Left", "- / LB+Down", "-".
std::string hotkeyValue(ui::Hotkey h) {
    if (g_waiting == int(h) && ui::capturingKey()) return ui::captureText();
    const std::string name = ui::keyName(ui::hotkey(h));
    const bool own = ui::settings.keys[int(h)] > 0 || h == ui::Hotkey::ReloadPlugins;  // ViceHook's key isn't "auto"
    std::string out = name.empty() ? std::string("-") : own ? name : util::fmt("%s (auto)", name.c_str());
    const int combo = ui::padCombo(h);
    if (combo) {
        std::string pad = ui::padComboName(combo);
        for (size_t at; (at = pad.find(" + ")) != std::string::npos;) pad.replace(at, 3, "+");
        out += " / " + pad;
    }
    return out;
}

// Right on a hotkey's row: its key back to automatic (none for the hotkeys without one), and no pad combo (the menu's
// back to RB + d-pad left).
void clearHotkey(ui::Hotkey h) {
    if (h == ui::Hotkey::ReloadPlugins && ui::vhKeysChangeable() && ui::vhKey(1) != VK_INSERT) {
        // ViceHook's key back to Insert, unless a hotkey or a key binding has Insert now.
        std::string who;
        bool taken = keybinds::keyUsed(VK_INSERT, -1, &who) || input::keyUsed(VK_INSERT, -1, &who);
        for (int j = 0; j < int(ui::Hotkey::Count) && !taken; ++j)
            if (j != int(h) && ui::hotkey(ui::Hotkey(j)) == VK_INSERT)
                taken = true, who = util::fmt("Insert is the %s hotkey", i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
        if (taken)
            util::notify("%s: Reload Plugins keeps its key", who.c_str());
        else
            ui::vhSetKey(1, VK_INSERT);
    }
    ui::settings.keys[int(h)] = 0;
    ui::settings.pads[int(h)] = 0;
    save();
    const std::string v = hotkeyValue(h);
    util::notify("%s cleared: %s", i18n::tr(ui::hotkeyLabel(h)).c_str(), v == "-" ? i18n::tr("no key").c_str() : v.c_str());
    ui::refresh();
}

// A key or a pad combo a hotkey has (ViceHook's reload key too, as Reload Plugins): who names it. For Key Bindings
// (0.11.0). ViceHook's console key and the emulator's keys are ui::reservedKey's.
void hotkeyRow(ui::Menu& m, ui::Hotkey h, const char* label) {
    m.action(label, util::fmt(i18n::tr("The %s hotkey. Press this, then a key, or hold one pad button and press "
                                       "another. Esc: no key. Right: back to automatic.").c_str(), i18n::tr(ui::hotkeyLabel(h)).c_str()),
             [h] { rebindHotkey(h); })
        .val([h] { return hotkeyValue(h); })
        .right([h] { clearHotkey(h); }, "Clear Hotkey")
        .setsHotkey(h)
        .noSave();
}

bool hotkeyUses(int vk, std::string* who) {
    if (vk <= 0) return false;
    for (int j = 0; j < int(ui::Hotkey::Count); ++j)
        // (Add / Remove Favorite works only in the open menu, the Noclip speed keys only while flying: noclip::ownsKey)
        if (j != int(ui::Hotkey::FavoriteRow) && !ui::noclipSpeedKey(ui::Hotkey(j)) && ui::hotkey(ui::Hotkey(j)) == vk) {
            if (who) *who = util::fmt("%s is the %s hotkey", ui::keyName(vk).c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
            return true;
        }
    return false;
}
bool hotkeyUsesPad(int combo, std::string* who) {
    std::string w;
    if (ui::reservedPad(combo, &w)) {
        if (who) *who = util::fmt("%s is %s", ui::padComboName(combo).c_str(), i18n::tr(w).c_str());
        return true;
    }
    for (int j = 0; j < int(ui::Hotkey::Count); ++j)
        if (ui::padCombosClash(ui::padCombo(ui::Hotkey(j)), combo)) {
            if (who) *who = util::fmt("%s is the %s hotkey", ui::padComboName(ui::padCombo(ui::Hotkey(j))).c_str(), i18n::tr(ui::hotkeyLabel(ui::Hotkey(j))).c_str());
            return true;
        }
    return false;
}

void load() {
    util::Ini ini;
    ini.load(path());
    i18n::setLanguage(ini.get("language", "en-US"));
    ui::Settings& s = ui::settings;
    s.language = i18n::language();
    s.x = std::max(0.f, std::min(0.75f, ini.getf("menu_x", s.x)));
    s.y = std::max(0.f, std::min(0.40f, ini.getf("menu_y", s.y)));
    s.width = std::max(0.20f, std::min(0.34f, ini.getf("menu_width", s.width)));
    ui::reloadThemes();
    s.accent = std::max(0, std::min(ui::themeCount() - 1, ini.geti("accent", s.accent)));
    if (int t = ui::themeByFile(ini.get("theme_file")); t >= 0) s.accent = t;  // custom themes are kept by file name
    // The 2026 holiday edition starts in the Christmas theme once; a theme picked after that is kept.
    if (!ini.geti("holiday_2026", 0)) s.accent = ui::kChristmasAccent;
    s.showLogo = ini.geti("show_logo", s.showLogo) != 0;
    // 0.11.1: off by default, for everyone once: it repainted the whole overlay 20 times a second while the menu was open.
    // Kept as snow2, so a settings.ini that saved snow=1 under the old default doesn't turn it back on; switching it on
    // in Settings > Appearance keeps it on.
    s.snow = ini.geti("snow2", s.snow) != 0;
    s.themeAnimations = ini.geti("theme_animations", s.themeAnimations ? 1 : 0) != 0;  // 0.13.5
    s.showHints = ini.geti("show_hints", s.showHints) != 0;
    s.startupNotification = ini.geti("startup_notification", s.startupNotification) != 0;
    s.menuSounds = ini.geti("menu_sounds", s.menuSounds) != 0;
    s.menuSoundVolume = std::max(0, std::min(100, ini.geti("menu_sound_volume", s.menuSoundVolume)));
    s.warnings = ini.geti("warning_notifications", s.warnings) != 0;  // 0.13.1
    s.pictures = ini.geti("picture_previews", s.pictures) != 0;
    s.scooterPreview = ini.geti("scooterbros_preview", s.scooterPreview) != 0;  // 0.14.2 (#257)
    s.padWindow = std::clamp(ini.geti("pad_combo_window", s.padWindow), 0, 400);
    s.loneTold = ini.geti("pad_alone_told", s.loneTold);  // 0.15.5
    s.pricedown = ini.geti("pricedown_headings", s.pricedown) != 0;
    s.textNudge = std::max(-0.3f, std::min(0.3f, ini.getf("text_nudge", s.textNudge)));
    s.experimental = ini.geti("experimental", s.experimental) != 0;
    s.newTags = ini.geti("new_tags", s.newTags) != 0;
    updates::enabled() = ini.geti("update_check", 1) != 0;
    vehicles::setPlate(ini.get("vehicle_plate"));
    keroradio::read(ini);
    ui::setSeenNewList(ini.get("new_seen"));
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        const ui::Hotkey h = ui::Hotkey(i);
        if (h == ui::Hotkey::ReloadPlugins) continue;  // ViceHook's key, kept in ViceHook.ini
        const std::string v = util::lower(util::trim(ini.get(ui::hotkeyIniKey(h), "auto")));
        if (v == "none" && h != ui::Hotkey::Menu) {  // 0.11.0: no key (Esc on its row); the menu always has one
            s.keys[i] = -1;
            continue;
        }
        s.keys[i] = (v.empty() || v == "auto") ? 0 : ui::keyFromName(v);
        if (!s.keys[i] && !v.empty() && v != "auto")
            util::log("settings: %s = %s is not a key Aerosine can use; using %s", ui::hotkeyIniKey(h), v.c_str(),
                      ui::keyName(ui::autoHotkey(h)).c_str());
    }
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {  // pad combos (0.11.0): two buttons, RB+Left, or one (0.15.0); none / auto: 0
        const ui::Hotkey h = ui::Hotkey(i);
        const std::string v = util::lower(util::trim(ini.get(padIniKey(h).c_str(), "none")));
        s.pads[i] = (v.empty() || v == "none" || v == "auto") ? 0 : ui::padComboFromName(v);
        if (s.pads[i] && ui::reservedPad(s.pads[i], nullptr)) s.pads[i] = 0;
        if (!s.pads[i] && !v.empty() && v != "none" && v != "auto")
            util::log("settings: %s = %s is not two pad buttons Aerosine knows; none", padIniKey(h).c_str(), v.c_str());
    }
    for (int i = 0; i < int(ui::Hotkey::Count); ++i)  // two hotkeys on one combo (an edited file): the later one gives way
        for (int j = 0; j < i; ++j)
            if (s.pads[i] && ui::padCombosClash(ui::padCombo(ui::Hotkey(j)), s.pads[i])) {
                util::log("settings: %s = %s is %s's too; none", padIniKey(ui::Hotkey(i)).c_str(),
                          ui::padComboName(s.pads[i], true).c_str(), ui::hotkeyLabel(ui::Hotkey(j)));
                s.pads[i] = 0;
            }
    // A key the emulator uses would do both (F7 is larp's first-person view since larp 4.3: issue #5): back to
    // automatic, said once. After every key is read, so the key named is the one in effect.
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        const ui::Hotkey h = ui::Hotkey(i);
        std::string who;
        if (s.keys[i] <= 0 || !ui::reservedKey(s.keys[i], &who)) continue;
        const std::string was = ui::keyName(s.keys[i]);
        s.keys[i] = 0;
        util::log("settings: %s = %s is %s; using %s instead", ui::hotkeyIniKey(h), was.c_str(), who.c_str(),
                  ui::keyName(ui::hotkey(h)).c_str());
        util::toast("%s: %s is %s, so it's %s now", i18n::tr(ui::hotkeyLabel(h)).c_str(), was.c_str(), i18n::tr(who).c_str(), ui::keyName(ui::hotkey(h)).c_str());
    }
    addons::readSettings(ini);
    workshop::readSettings(ini);  // 0.13.5
    hud::readSettings(ini);       // 0.13.5: HUD widgets
    input::readSettings(ini);     // 0.13.5: addons' hotkeys
    wardrobe::readSettings(ini);  // 0.15.0 (#407)
    // Clean recording mode always starts off, so a fresh game never hides the menu's notifications.
}

void save() {
    util::Ini ini;
    ini.load(path());  // keep keys other modules store here (freecam_cam_hash)
    const ui::Settings& s = ui::settings;
    ini.setf("menu_x", s.x);
    ini.setf("menu_y", s.y);
    ini.setf("menu_width", s.width);
    ini.seti("accent", s.accent);
    ini.set("theme_file", ui::themeFile(s.accent));
    ini.seti("holiday_2026", 1);
    ini.seti("show_logo", s.showLogo);
    ini.seti("snow2", s.snow);
    ini.seti("theme_animations", s.themeAnimations);
    ini.seti("show_hints", s.showHints);
    ini.seti("startup_notification", s.startupNotification);
    ini.seti("menu_sounds", s.menuSounds);
    ini.seti("menu_sound_volume", s.menuSoundVolume);
    ini.seti("warning_notifications", s.warnings);
    ini.seti("picture_previews", s.pictures);
    ini.seti("scooterbros_preview", s.scooterPreview);
    ini.seti("pad_combo_window", s.padWindow);
    ini.seti("pad_alone_told", s.loneTold);
    ini.seti("pricedown_headings", s.pricedown);
    ini.set("language", s.language.empty() ? "en-US" : s.language);
    ini.setf("text_nudge", s.textNudge);
    ini.seti("experimental", s.experimental);
    ini.seti("new_tags", s.newTags);
    ini.seti("update_check", updates::enabled());
    ini.set("new_seen", ui::seenNewList());
    for (int i = 0; i < int(ui::Hotkey::Count); ++i) {
        if (i != int(ui::Hotkey::ReloadPlugins))  // ViceHook keeps that key (ViceHook.ini [keys] reload_key)
            ini.set(ui::hotkeyIniKey(ui::Hotkey(i)), s.keys[i] > 0 ? ui::keyName(s.keys[i]) : std::string(s.keys[i] < 0 ? "none" : "auto"));
        ini.set(padIniKey(ui::Hotkey(i)).c_str(), s.pads[i] ? ui::padComboName(s.pads[i], true) : std::string(i ? "none" : "auto"));
    }
    ini.set("vehicle_plate", vehicles::plate());  // 0.15.0
    keroradio::write(ini);
    addons::writeSettings(ini);
    workshop::writeSettings(ini);  // 0.13.5
    hud::writeSettings(ini);       // 0.13.5
    input::writeSettings(ini);     // 0.13.5: addons' hotkeys
    ini.saveSoon(path(), "# Aerosine settings (written by the menu; safe to edit while the game is closed)\n"
                         "# Hotkeys (menu_key, clean_key, ghost_key, noclip_key, first_person_key, waypoint_key, undo_teleport_key,\n"
                         "# auto_drive_key, vehicle_jump_key, restore_character_key, spooner_key, search_key, favorites_key,\n"
                         "# favorite_row_key: the open menu's Add / Remove Favorite key, = unless changed; noclip_faster_key and\n"
                         "# noclip_slower_key: . and , unless changed, only while flying in Noclip; screenshot_key, get_away_key):\n"
                         "# F1-F12, B-Z (not W/A/S/D), 0-9, Home, End,\n"
                         "# Page Up, Page Down, Delete, Insert (once ViceHook's plugin reload has another key), Num 9, Num *, Num /,\n"
                         "# Num -, Num +, Num ., Scroll Lock, Pause, ; ' , . / [ ] =, none (no key; not for menu_key),\n"
                         "# or auto (F7/F8/F9/F11/F5; F6/F8/Home/F11/F5 under darner;\n"
                         "# F4/F3/F1/F11/F12 under larp (End for First Person under larp-more-better); F5/F8/Home/F11/F12 under\n"
                         "# Nerr (F11/Page Down/Page Up/End/F12 under Nerr 7); F4/F2/Home/F11/End under MiniXS;\n"
                         "# F4/F3/F2/F11/F12 under Vodka; F4/Scroll Lock/F2/Home/End under Tequila; F4/F3/F2/End/F12 under SHADDER;\n"
                         "# F4/Delete/F2/Home/End under SHADDER Native;\n"
                         "# F7/F8/F3/End/F5 under Coroq; F9/Page Down/Home/F11/End under DarlingLucia;\n"
                         "# F6/F8/Home/End/F5 under Suspect Native, F4/F2/F1/Home/F12 under Suspect Classic;\n"
                         "# F3/Scroll Lock/F2/F11/F12 under Leila; F2/Scroll Lock/End/F11/F12 under Mandy). Not the emulator's own keys: darner\n"
                         "# F1-F4/F7/F9/F10/F12, larp F2/F5-F10, Nerr F1-F4/F6/F7/F9/F10, MiniXS F1/F3/F5-F8/F10/F12, Vodka F5-F10,\n"
                         "# Tequila F1/F3/F5-F12, SHADDER F5-F11/Insert (Native: F1/F3/F12/Page Up/Page Down too), Coroq F9-F12/Insert, DarlingLucia F1/F3-F8/F10/F12/Insert,\n"
                         "# Suspect Native F1-F4/F7/F9-F12, Suspect Classic F3/F5-F11/End, Leila F1/F4-F9, Mandy F1/F3-F8.\n"
                         "# Pad combos (menu_pad, clean_pad, ...: two buttons held together): two of A B X Y LB RB LT RT LS RS\n"
                         "# View Menu Up Down Left Right, as RB+Left, or one alone (not A, B, Menu, LT or RT), as X; none (menu_pad: auto, RB+Left). Not RB+Right (ViceMenu's).\n"
                         "# Reload Plugins: its key is ViceHook's own (ViceHook.ini beside ViceHook.dll: [keys] reload_key=Insert, or\n"
                         "# none); reload_plugins_pad is Aerosine's.\n"
                         "# Key Bindings: keybind.N=<[Ctrl+][Alt+][Shift+]key, or none>|<pad combo, or none>|<when: 0 always, 1 on\n"
                         "# foot, 2 in a vehicle>|<keep from game: 0/1>|<page>|<row> (the page and row by their English names).\n");
}

int buildMenu() {
    // 0.11.0: Settings (was Menu Settings): what's changed often on its page, the menu's look on Appearance, and what's
    // rarely needed on Advanced (addon settings, diagnostics, reloading, unloading). Clean Recording Mode moved to
    // Creator & Freecam.
    int id = ui::create("Settings", "menu_settings");
    ui::get(id).remember = false;  // saved by settingsm::save itself
    const int appearanceM = ui::create("Appearance", "menu_appearance");
    const int advancedM = ui::create("Advanced", "menu_advanced");
    ui::get(appearanceM).remember = false;
    ui::get(advancedM).remember = false;
    int diag = ui::create("Diagnostics", "diagnostics");
    const int vhxM = ui::create("ViceHook Features", "vicehook_features");
    ui::get(vhxM).rebuild = buildVhxPage;
    ui::get(vhxM).noSearch = true;  // "Radio stations: ready" is nothing to use: Search All finds the page itself
    int about = ui::create("About", "about");
    ui::get(about).noSearch = true;  // 0.13.1: Search All's results were landing people on About's rows
    int keysM = ui::create("Hotkeys", "hotkeys");
    const int bindM = keybinds::buildMenu();  // Key Bindings (0.11.0, Gamen0ut's #109)
    std::vector<std::string> accents = ui::themeNames();
    ui::Settings& s = ui::settings;
    g_languageChoice = i18n::languageIndex(s.language);
    auto persist = [] { save(); };

    // 0.13.0: in the order people reach for them: the theme, where the menu sits and how big, what it shows, then the
    // fine adjustment and the reset.
    ui::get(appearanceM)
        .list("Theme", &s.accent, accents, "How the menu looks: Aerosine's own themes (Christmas adds a holiday banner), "
              "then yours, the Workshop's and your addons'. Your own: Theme Studio, just below, or a .ini file in "
              "Aerosine\\themes (see its README).", persist)
        .saveAs("Accent Color")  // 0.13.5: renamed; Key Bindings and Favorites made before still find it
        .link("Theme Studio", studio::buildMenu(), "Make your own theme, right here: copy the one you're wearing, then "
              "change any color, font, picture, sound, corner or size, and see it at once. Saved as you go, with Undo.")
        .markNew("0.13.5")
        .action("Reload Themes", "Re-scan Aerosine\\themes for theme files (also done every time the menu opens).", [] {
            int n = ui::reloadThemes();
            util::notify("%d custom theme%s found", n, i18n::plural(n));
        })
        .real("Position X", &s.x, 0.0f, 0.75f, 0.005f, "%.3f", "Horizontal position (0 = left edge). Saved automatically.", persist)
        .real("Position Y", &s.y, 0.0f, 0.40f, 0.005f, "%.3f", "Vertical position (0 = top edge).", persist)
        .real("Menu Width", &s.width, 0.20f, 0.34f, 0.005f, "%.3f", "Width as a fraction of the screen.", persist)
        // The picture options together (0.14.2): the menu's card, then the ScooterBros phone app's (Daniel210191's #257).
        // Each switch works on its own.
        .toggle("Picture Previews", &s.pictures, "Shows vehicle pictures beside the Aerosine menu. "
                "ScooterBros has its own switch.", persist)
        .markNew("0.13.0")
        .toggle("ScooterBros Preview", &s.scooterPreview, "Shows the vehicle on the left while browsing or requesting it in "
                "ScooterBros. Paint and upgrades may differ.", persist)
        .markNew("0.14.2")
        .toggle("Show Logo Banner", &s.showLogo, "The Aerosine banner (Aerosine\\banner.png) in the header, or the drawn wordmark.", persist)
        .toggle("Pricedown Headings", &s.pricedown, "Page titles in the GTA Pricedown font. Off: the overlay's Segoe UI.", persist)
        .toggle("Snow", &s.snow, "The Christmas banner's snow, twinkling lights and stars. Off: nothing moves, so "
                                 "the menu stays completely still.", persist)
        .toggle("Theme Animations", &s.themeAnimations, "A theme's particles (snow, rain, sparks, bubbles, stars, confetti) "
                "and its animated pictures (GIFs). Off: none of them move, so the menu stays still.", persist)
        .markNew("0.13.5")
        .toggle("Footer Key Hints", &s.showHints, "Show the controls under the menu.", persist)
        .toggle("Show Startup Notification", &s.startupNotification, "Show the ready message when Aerosine starts. "
                "Turning this off keeps the log entry and game version warnings.", persist)
        .markNew("0.15.5")
        .toggle("Warning & Error Notifications", &s.warnings, "Notifications that say why something didn't work or what to "
                "watch out for. Off: only confirmations show, and ViceHook.log keeps every message.", persist)
        .markNew("0.13.1")
        .toggle("NEW Tags", &s.newTags, "A small NEW tag on what's new in this version until you've seen it, and a "
                "dot on pages that lead to something new.", persist)
        .action("Mark All as Seen", "Takes every NEW tag of this version away at once.", [] {
            ui::markAllNewSeen();
            save();
            util::notify("Every NEW tag marked as seen");
        })
        .val([] { const int n = ui::unseenNewCount(); return n ? util::fmt("%d", n) : std::string(); })
        .real("Text Vertical Nudge", &s.textNudge, -0.30f, 0.30f, 0.02f, "%+.2f", "Raise or lower text inside its rows if it sits off-centre on your setup.", persist)
        .toggle("Menu Sounds", &s.menuSounds, "The sounds of a theme that has them, as you move, select, go back, switch "
                "and open or close the menu. Aerosine's own themes have none.", persist)
        .markNew("0.13.5")
        .integer("Menu Sounds Volume", &s.menuSoundVolume, 0, 100, 5, "%d%%", "How loud a theme's sounds play.", persist)
        .markNew("0.13.5")
        .action("Reset UI", "Default position, size and colours.", [] {
            ui::Settings keep = ui::settings;
            ui::settings = ui::Settings{};
            ui::settings.experimental = keep.experimental;
            for (int i = 0; i < int(ui::Hotkey::Count); ++i) {  // Hotkeys has its own reset: keys and pad combos stay
                ui::settings.keys[i] = keep.keys[i];
                ui::settings.pads[i] = keep.pads[i];
            }
            ui::settings.loneTold = keep.loneTold;
            ui::settings.newTags = keep.newTags;
            save();
            util::notify("Menu UI reset");
        });
    ui::get(advancedM)
        .toggle("Check for Updates", &updates::enabled(), "Checks for a new Aerosine version when the game starts. "
                "Green version in the banner: up to date. Red: an update is out. Nothing is downloaded or sent.", [] {
            save();
            if (updates::enabled()) updates::checkNow();
        })
        .markNew("0.11.0")
        .action("Latest Release", "The latest release, as git.kerosene.gg or GitHub said at this start. Press to check "
                "again.", [] {
            if (!updates::enabled()) return util::notify("Check for Updates is off");
            updates::checkNow();
            util::notify("Checking for updates...");
        })
        .val([] { return updates::status(); })
        .link("Addon Settings", addons::settingsMenu(), "Switch addons on and off, rescan for new ones, their limits.")
        .link("Diagnostics", diag, "What this game build supports, checked live.")
        .action("Reload Data Files", "Re-read vehicles.txt, peds.txt, bookmarks.txt and locations.txt from the Aerosine folder.", [] {
            models::load();
            bookmarks::load();
            locations::load();
            util::notify("Data files reloaded");
            addons::event(KEROSENE_EVENT_DATA_RELOADED);
        })
        .action("Unload Aerosine", "Turns everything off and ignores the menu key until the game restarts (or ViceHook's Insert reload).", [] {
            if (fulltest::on()) return util::notify("%s", "The 64-piece test is running: wait for its result");  // lab builds: it still has clothes to put back
            // 0.15.5: a shop menu opened where you are is closed by Kerosene's own ticks (its camera, prices, your clothes)
            if (nativeWardrobe::menuOpen()) return util::notify("%s", "A menu is already open");
            freecam::ghost(false);
            freecam::setActive(false);
            noclip::off();
            spooner::off();
            firstperson::off();
            player::reset();
            world::reset();
            mtimers::off(true);  // 0.15.5: at once, nothing ticks after this
            aerolaw::reset();
            aeroextras::reset();
            aeroroad::reset();
            aerofilter::reset();
            aerofilterkits::reset();
            sandbox::reset();
            visuals::reset();
            npc::reset();
            drive::off();
            vautodrive::reset();
            vehicles::reset();  // 0.14.1: nothing left indestructible or boosted (#275, #320)
            shots::stop();
            keroradio::off();
            aimassist::off();
            surfaceGrip::off();
            wardrobe::alwaysShoelessOff();
            bodyshape::off();
            addons::shutdown();
            studio::flush();
            ui::close();
            g_unloaded = true;
            util::notify("Aerosine unloaded");
        });
    // 0.13.0, by what's reached for most: how the menu looks and the keys first, then the language, what's kept between
    // sessions and Experimental Options, then the ways out (Turn Everything Off, Reset Kerosene), and what's rarely
    // needed (Advanced, About). NEW Tags moved to Appearance, with the rest of what the menu shows.
    ui::get(id)
        .link("Appearance", appearanceM, "Theme and Theme Studio, menu position and width, picture previews, banner, "
              "heading font, snow, key hints, NEW tags and menu sounds.")
        .link("HUD Widgets", hud::menu(), "What addons draw on the screen (speedometers, minimaps, custom HUDs): show or "
              "hide each one, move it, resize it, fade it, or hide them all.")
        .markNew("0.13.5")
        .link("Hotkeys", keysM, "Keys and pad combos for the menu, clean recording, Ghost Observer, Noclip, First "
              "Person, teleports, Auto Drive and more. Press one, then the new key or buttons.")
        .link("Key Bindings", bindM, "Run any menu row with the menu closed, from a key, a combo like Alt+E, or two "
              "pad buttons. Add Binding, pick the row, press Enter, then the key.")
        .markNew("0.11.0")
        .list("Language", &g_languageChoice, i18n::languages(), "Saved to settings.ini; reload the plugin for the new language to take effect.", [] {
            ui::settings.language = i18n::languageCode(g_languageChoice);
            save();
            util::notify("Language saved: %s. Reload Aerosine to apply it.", ui::settings.language.c_str());
        })
        .toggle("Remember Options", &remember::enabled(),
                "Every switch, number and list you set comes back next time you play. A few, like Noclip and the "
                "freezes, always start off. Off: nothing comes back.",
                [] {
                    remember::setEnabled(remember::enabled());
                    util::notify(remember::enabled() ? "Remember Options on: what you have set comes back next time"
                                                     : "Remember Options off: your options start as usual next time");
                })
        .markNew("0.11.0")
        .action("Forget Remembered Options", "Clears every remembered option. What's on now stays on until you close "
                "the game.", [] {
            remember::forget();
            util::notify("Remembered options forgotten");
        })
        .val([] { return util::fmt("%d", remember::count()); })
        .toggle("Experimental Options", &s.experimental,
                "EXP options use natives whose GTA VI arguments aren't confirmed in game yet. Off: they're locked.", persist)
        .action("Turn Everything Off", "Turns off every Aerosine effect: player, world, visuals, NPCs, freecam, "
                                       "noclip, Spooner Mode and the Sandbox.", [] {
            remember::beforeOff();
            freecam::ghost(false);
            freecam::setActive(false);
            noclip::off();
            spooner::off();
            firstperson::off();
            player::reset();
            world::reset();
            mtimers::off();
            aerolaw::reset();
            aeroextras::reset();
            aeroroad::reset();
            aerofilter::reset();
            sandbox::reset();
            visuals::reset();
            npc::reset();
            drive::off();
            vautodrive::reset();
            vehicles::reset();  // 0.14.1: Indestructible, Auto Repair (#266, #275), Engine Power and Top Speed Boost (#320)
            vtuner::save();     // 0.15.0: the Handling Tuner stays off at the next start too
            keroradio::switchOff();
            save();
            aimassist::off();
            surfaceGrip::off();
            wardrobe::alwaysShoelessOff();
            util::notify("All Aerosine effects off");
            addons::effectsOff();  // 0.15.0: what addons changed goes back, then they're told
        })
        .link("Reset Aerosine", resetkero::buildMenu(), "Every setting back to default, and Jason and Lucia back to "
              "how they were before Aerosine, together or separately. Your saves stay.")
        .markNew("0.12.0")
        .link("Profiles", aeroprofiles::buildMenu(), "Keep whole sets of options, such as one for normal play and one for "
              "chaos, and switch between them at once.")
        .link("Save Backups", aerosaves::buildMenu(), "Copies of your game saves: make one now, or put one back at the "
              "next start.")
        .link("Advanced", advancedM, "Updates, addon settings, diagnostics, reloading the data files, unloading Aerosine.")
        .link("About", about, "Version, credits and licences.");

    // Hotkeys: press a row, then the new key (Esc: no key; Backspace cancels). Two hotkeys can't share a key.
    // 0.12.1 (Maksim1235678901's #172): built once, here, instead of each time it opens. Its NEW dot (on Settings > Hotkeys)
    // then comes from its rows and what you've seen of them; it used to come from a version stamped on the page while it
    // wasn't built yet ("0.11.0"), so the dot came back at every start once you had seen every row (0.11.x), and showed
    // nothing for the 0.12.0 row (Spooner Mode). Nothing on it needs rebuilding: every value is read when it's drawn.
    {
        ui::Menu& m = ui::get(keysM);
        // 0.13.0: in the order they're used: the menu and its own keys, the modes, the teleports and the rest, ViceHook's
        // reload last. Each says what it does first.
        using H = ui::Hotkey;
        static const std::pair<H, const char*> kOrder[] = {
            {H::Menu, "Opens and closes the menu."},
            {H::Search, "Opens the menu on Search All, typing."},
            {H::Favorites, "Opens the menu on Favorites (again: closes it)."},
            {H::FavoriteRow, "With the menu open: adds the selected row to Favorites or removes it (Shift: the page "
                             "you're on). = by default; a pad combo works too."},
            {H::Noclip, "Noclip on and off."},
            {H::NoclipFaster, "While flying in Noclip: faster. Num + works too."},
            {H::NoclipSlower, "While flying in Noclip: slower. Num - works too."},
            {H::FirstPerson, "First Person on and off."},
            {H::Spooner, "Spooner Mode on and off."},
            {H::Ghost, "Ghost Observer on and off."},
            {H::CleanMode, "Clean Recording Mode on and off: nothing Aerosine draws shows while the menu is closed."},
            {H::Waypoint, "Teleports you to the waypoint."},
            {H::UndoTeleport, "Takes you back to where you were before the last teleport."},
            {H::AutoDrive, "Auto Drive to the waypoint, on and off."},
            {H::VehicleJump, "Your vehicle hops."},
            {H::RestoreCharacter, "Back to Jason or Lucia as they were (Restore Original Character)."},
            {H::Screenshot, "Saves the game's picture as a PNG, without the menu. A key works in Photo Mode too, a pad combo doesn't."},
            {H::GetAway, "Clears your stars, the search, and everything the police know about you and whoever you were with."},
            {H::ReloadPlugins, ""},
        };
        static_assert(std::size(kOrder) == size_t(H::Count), "every hotkey on the page");
        for (const auto& [h, what] : kOrder) {
            if (h == ui::Hotkey::ReloadPlugins) {  // ViceHook's own key (0.11.0)
                m.action(ui::hotkeyLabel(h),
                         "ViceHook's key that reloads every plugin (Insert by default). Press this, then the new "
                         "key; Esc: no key (for OptiScaler, which uses Insert). Right: back to Insert.",
                         [h] { rebindHotkey(h); })
                    .val([h] { return hotkeyValue(h); })
                    .right([h] { clearHotkey(h); }, "Back to Insert")
                    .setsHotkey(h)
                    .markNew("0.11.0");
                continue;
            }
            m.action(ui::hotkeyLabel(h),
                     i18n::tr(what) + " " + i18n::tr("Press this, then a key (Esc: none), or hold one pad button and press another."),
                     [h] { rebindHotkey(h); })
                .val([h] { return hotkeyValue(h); })
                .right([h] { clearHotkey(h); }, "Clear Hotkey")
                .setsHotkey(h);
            if (h == ui::Hotkey::Waypoint || h == ui::Hotkey::UndoTeleport || h == ui::Hotkey::AutoDrive ||
                h == ui::Hotkey::VehicleJump || h == ui::Hotkey::RestoreCharacter)
                m.markNew("0.11.0");
            if (ui::noclipSpeedKey(h) || h == ui::Hotkey::Screenshot) m.markNew("0.15.0");
            if (h == ui::Hotkey::Spooner) m.markNew("0.12.0");  // Kyuhl's #106
            if (h == ui::Hotkey::Search || h == ui::Hotkey::Favorites || h == ui::Hotkey::FavoriteRow) m.markNew("0.13.0");
        }
        // 0.13.5: addons' own hotkeys (addon API 1.3, register_hotkey), on a page of their own: they come and go with
        // their addons
        m.link("Addon Hotkeys", input::menu(), "Hotkeys your addons add: change, clear or reset each one here (or on "
               "the addon's own page, if it shows one). Two can't share a key or a pad combo, nor one with Aerosine's "
               "hotkeys or Key Bindings.")
            .markNew("0.13.5");
        m.integer("Pad Combo Window", &ui::settings.padWindow, 0, 400, 10, "%d ms",
                  "How close together a pad combo's two buttons must be pressed. Until then neither reaches the "
                  "game, so RB + Left won't take cover. 0: the game gets every button at once.", [] { save(); })
            .noSave()
            .markNew("0.13.0");
        m.action("Reset Hotkeys", "Back to the automatic keys for your emulator (menu, clean recording, Ghost "
                 "Observer, Noclip, First Person, Spooner). Other hotkeys and pad combos are cleared, except the "
                 "menu's.", [] {
                for (int& k : ui::settings.keys) k = 0;
                for (int& k : ui::settings.pads) k = 0;
                save();
                util::notify("Hotkeys reset: %s / %s / %s / %s / %s / %s", ui::keyName(ui::hotkey(ui::Hotkey::Menu)).c_str(),
                             ui::keyName(ui::hotkey(ui::Hotkey::CleanMode)).c_str(), ui::keyName(ui::hotkey(ui::Hotkey::Ghost)).c_str(),
                             ui::keyName(ui::hotkey(ui::Hotkey::Noclip)).c_str(), ui::keyName(ui::hotkey(ui::Hotkey::FirstPerson)).c_str(),
                             ui::keyName(ui::hotkey(ui::Hotkey::Spooner)).c_str());
                ui::refresh();
            })
            .info("Pad", "Any hotkey can be a pad combo: on its row, hold one button and press another (Xbox, "
                  "PlayStation and Switch pads). The menu's is RB + d-pad left.",
                  [] { return ui::padComboName(ui::padCombo(ui::Hotkey::Menu)); })
            .markNew("0.11.0")
            .info("Emulator", "Sets the automatic keys. Keys an emulator uses itself can't be hotkeys: picking one says whose it is.",
                  [] { return std::string(ui::layerName()); });
    }

    ui::get(diag).rebuild = [vhxM](ui::Menu& m) {
        m.action("Export Diagnostic Log", "Save Aerosine version, paths, loaded addons, Workshop state and the recent ViceHook/VISE log to a single text file on your Desktop (or Aerosine folder) for support. It names folders on your PC, so look through it before you share it.",
                 [] { exportDiagnosticLog(); })
#ifdef KEROSENE_LAB
            .action("Test: 64 Pieces", "Lab builds only. Fills the character you play up to 64 pieces and tries one more every way there is, "
                    "then puts everything back as it was. Two to three minutes: stand on foot in the open, press nothing, don't save.",
                    [] { ui::close(); fulltest::start(); })
            .val([] { return fulltest::status(); })
#endif
            .info("Aerosine", "Plugin version (and the Kerosene version it is based on).", [] { return std::string("v" AEROSINE_VERSION_STRING " (Kerosene " KEROSENE_VERSION_STRING ")"); })
            .info("Game Build", "Aerosine was built and checked against " KEROSENE_GAME_BUILD_STR ".", [] {
                uint32_t v = getGameVersion();
                return v == KEROSENE_GAME_BUILD ? std::string(KEROSENE_GAME_BUILD_STR " (OK)") : util::fmt("%u (untested)", v);
            })
            .info("ViceHook", "Hook version.", [] {
                uint32_t v = getHookVersion();
                return util::fmt("%u.%u.%u", (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF);
            })
            .link("ViceHook Features", vhxM, "What Aerosine can use from your ViceHook.dll, and why anything is off.")
            .val([] { return util::fmt("%d of %d", vhx::readyCount(), int(vhx::Feature::Count)); })
            .markNew("0.15.0")
            .info("One Copy Check", "Only one copy of Aerosine runs: any other copy in the mods folder waits, so "
                  "nothing happens twice.", [] { return instance::status(); })
            .info("Spawning", "Whether the game script Aerosine runs in can create vehicles, peds and objects: yes, lent (a "
                  "script program it imports lends its own for each create, 0.13.1) or NO (spawning and model changes fail here).", [] {
                static double at = -10;
                static std::string text;
                if (util::now() - at > 5) { at = util::now(); text = vspawn::status(); }
                return text;
            })
            .info("Vehicle Models", "Accepted by the game / checked / listed. A model the game doesn't accept isn't in this "
                  "game build: it can't be spawned or become (the same for everyone).", [] {
                return util::fmt("%d / %d / %zu", models::accepted(models::VEHICLES), models::checked(models::VEHICLES), models::list(models::VEHICLES).size());
            })
            .info("Ped Models", "Accepted by the game / checked / listed. A model the game doesn't accept isn't in this game "
                  "build: it can't be spawned or become (the same for everyone).", [] {
                return util::fmt("%d / %d / %zu", models::accepted(models::PEDS), models::checked(models::PEDS), models::list(models::PEDS).size());
            })
            .info("Camera Rotation Units", "Learned in game from the gameplay camera.", [] { return i18n::tr(game::rotIsDegrees() ? "degrees" : "radians"); })
            .info("Background Job", "", [] { return jobs::busy() ? i18n::tr(jobs::current()) : i18n::tr("idle"); })
            .info("Weapon Carry Classes", "Loadouts sort weapons into long guns, handguns and melee by the class the "
                  "game itself uses (build 1.0.2.1).", [] {
                std::string why;
                return carry::supported(&why) ? i18n::tr("read from the game") : util::fmt("by weapon group (%s)", i18n::tr(why).c_str());
            });
        for (const NativeCheck& c : kChecks) {
            bool ok = c.id == 0 || game::nativeOk(c.id);
            m.info(util::fmt("%s: %s", i18n::tr(c.feature).c_str(), c.name), ok ? "Bound in this game build." : "NOT found in this game build: the feature can't work.",
                   [ok] { return i18n::tr(ok ? "bound" : "MISSING"); });
            if (!ok) m.na();
        }
    };

    // 0.13.1: what powers Kerosene (libraries, data, research), not who helped: contributors and issue reporters are in
    // docs/CREDITS.md and the changelog.
    ui::get(about)
        .info("Aerosine", "A story-mode menu for GTA VI, built on the ViceHook SDK.", [] { return std::string("v" AEROSINE_VERSION_STRING); })
        .info("Based on Kerosene", "Aerosine is a fork of Kerosene by ACDevkit and the Kerosene contributors "
              "(MIT License): github.com/ACDevkit/Kerosene. Thank you.", [] { return std::string("Kerosene " KEROSENE_VERSION_STRING); })
        .info("Target", "", [] { return std::string(KEROSENE_GAME_BUILD_STR); })
        .info("ViceHook", "Script hook, overlay and spawn calls: github.com/0x000NULL/vicehook (MIT).")
        .info("GTA VI NativeDB", "Native names and signatures: ScriptHook VI's NativeDB (CC BY 4.0), github.com/modpapi/scripthook-vi.")
        .info("Model Names", "Public GTA VI name list (ViceViewerVI, MIT; OpenVI-CE file list). Keys are MurmurHash3 of the names.")
        .info("Ped Categories", "Peds sorted by DurtyFree's GTA VI data dumps (github.com/DurtyFree/gta-vi-data-dumps, the game's ped data) and the public name list.")
        .info("Research", "Methods and natives studied, no code taken: VISE by letilav0 (MIT), the Protagonist Swap Mod by Sweet-Victory, "
              "VIper's Ped Shared Assets, worldsmith by worldsmithh, the Modmee Character Editor by Modmee, SixNG by holdmysocks, "
              "oakboat/gta6master (MIT), and the weather fixes of lowbit, ZiZc3, sov87 and larp.")
        .info("Vehicle Pictures", "The picture reader is a port of bcpack-rs by Ahmet Dedeler (MIT), with Microsoft's silicon-rans tables (MIT).")
        .info("SDL 3", "In the larp zip, for larp builds without one: the official SDL3.dll (zlib licence), libsdl.org.")
        .info("Offline Only", "Story mode only. Aerosine never touches online play.");
    return id;
}

}  // namespace settingsm
