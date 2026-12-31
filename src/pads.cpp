// Kerosene - controllers: pads Kerosene reads itself for the menu, and keeping the menu's buttons from the game
// whatever the layer reads the pad with (0.10.2).
//
// The problem (larp builds and the rest): a pad that works in the game, but not in the menu. ViceHook shows plugins two
// kinds of pad: XInput ones (Xbox pads, and whatever Steam Input or DS4Windows shows as one) and, under a layer that
// loads SDL3.dll, what the layer itself reads through SDL_GetGamepadButton (ViceHook src/input.cpp, "from its own
// reads"). Every other pad never reached Kerosene:
//   - PlayStation pads (DualShock 4, DualSense, DualSense Edge) under VIctory, foxhound, Ocean Drive and darner, which
//     read them from HID themselves;
//   - pads under a larp fork whose SDL isn't a separate SDL3.dll, or that reads its pads another way;
//   - Switch Pro controllers (and 8BitDo pads in Switch mode), the same way.
// So Kerosene reads those pads itself, straight from HID, over USB or Bluetooth (as the VISE port does,
// Kerosene-VISE src/vise/vise_pads.cpp; Switch Pro added here). Read only: devices are opened for reading and shared,
// and nothing is ever written to them, so the layer's own reading, rumble, light bar and adaptive triggers are untouched
// (Windows hands every open handle its own copy of each input report). Report layouts: the public ones Linux's
// hid-sony, hid-playstation and hid-nintendo drivers and SDL's HIDAPI drivers read. Nothing to install: HID is part of
// Windows.
//
// A thread of its own reads them, so a pad that stalls (a Bluetooth drop) can never hold up the game's frame. It holds a
// reference to Kerosene.asi and ends by itself 3 s after Kerosene stops asking for pads (unloaded, a hot reload, the
// pause menu), so Kerosene is never unmapped under it; the next read starts it again.
//
// The game: while the menu is open ViceHook hides the d-pad, A and B from XInput and SDL. A pad the layer reads from HID
// still reached the game, so the d-pad moved the menu and the game at once. Every layer hands the game its input
// through the Xbox GameInput interface the game imports (GameInputCreate, gameinput.dll): Kerosene asks that object for a
// reading and filters IGameInputReading::GetGamepadState for the game while the menu is open (d-pad, A, B), which
// covers every pad and every way a layer reads it. The filter is a small stub in memory of its own, never freed (no
// pointer into Kerosene.asi, so unloading or reloading Kerosene can't leave the game calling into nothing); it hides
// the buttons only until a time Kerosene renews every frame, so they come back by themselves 0.4 s after Kerosene stops.
// GameInput layout (GDK GameInput.h, v0; as larp's gameinput.rs implements it; VISE-PORT.md step 5):
//   IGameInput          slot 2 Release, 4 GetCurrentReading(kind, device, IGameInputReading**)
//   IGameInputReading   slot 2 Release, 22 GetGamepadState(GameInputGamepadState*) -> bool
//   GameInputGamepadState.buttons (first field): A 0x4, B 0x8, d-pad up 0x40, down 0x80, left 0x100, right 0x200
// A layer that runs the game as its own Windows program (darner's native mode) has no GameInput: it reads the pads itself
// and writes them into the game's pad objects. There the same filter takes them out again after the game's pad update (the
// native pads, below).
// settings.ini: pad_game_filter=0 turns the GameInput filter off (ViceHook's own XInput and SDL blocking stay).
// settings.ini: pad_input=0 leaves the pads to the game altogether: Kerosene reads none (no reader thread, no XInput,
// nothing from ViceHook), so no pad button opens or moves the menu or fires a combo, and nothing here or in ViceHook
// keeps a pad button, stick or trigger from the game. The menu and every hotkey are the keyboard's.
#include "kerosene.h"

#if defined(_WIN32)
extern "C" {
#include <hidsdi.h>  // some SDKs' hidsdi.h has no extern "C" of its own; wrapping it is harmless where it does
}
#include <setupapi.h>
#include <tlhelp32.h>
#ifdef _MSC_VER
#pragma comment(lib, "hid.lib")
#pragma comment(lib, "setupapi.lib")
#endif

#include <atomic>
#include <cctype>
#include <cstddef>
#include <cstring>
#include <cwctype>
#include <mutex>
#include <string>
#include <vector>

namespace pads {
namespace {

// ---- which pads ----------------------------------------------------------------------------------------------
enum Kind { kOther, kDs4, kDualSense, kSwitchPro };
Kind kindOf(USHORT vid, USHORT pid) {
    if (vid == 0x054C) {  // Sony
        if (pid == 0x05C4 || pid == 0x09CC || pid == 0x0BA0) return kDs4;  // DualShock 4 v1, v2, DS4 wireless adapter
        if (pid == 0x0CE6 || pid == 0x0DF2) return kDualSense;            // DualSense, DualSense Edge
    }
    if (vid == 0x057E && pid == 0x2009) return kSwitchPro;  // Nintendo Switch Pro (8BitDo pads in Switch mode too)
    return kOther;
}
const char* kindName(Kind k) {
    return k == kDs4 ? "DualShock 4" : k == kDualSense ? "DualSense" : k == kSwitchPro ? "Switch Pro controller" : "pad";
}
int familyOf(Kind k) { return k == kSwitchPro ? 2 : (k == kDs4 || k == kDualSense) ? 1 : 0; }

// The pad kinds the layer reads by itself (0.11.0), as bits (1 << kDs4, 1 << kDualSense, 1 << kSwitchPro): Kerosene
// never shows such a pad to the layer as an Xbox pad (below). Shown one, the layer would get the same pad twice
// (larp-dilih reads PlayStation pads in the slots XInput leaves free), or drop its own reading for Kerosene's copy and
// with it the DualSense's triggers, light bar, touchpad and the layer's own mouse and keyboard hand-off (LarpCity,
// larp-amd, MiniXS and Vodka read PlayStation pads only while no XInput pad is connected; foxhound the same). What the
// layer's program shows (layerLook) and what the layer was seen doing (emuTick) both go in.
std::atomic<unsigned> g_layerOwn{0};     // from the layer's program and SDL3.dll (layerLook)
std::atomic<unsigned> g_layerSeen{0};    // seen in play: the layer handed the game this kind's presses itself
std::atomic<bool> g_emuForce{false};     // settings.ini pad_emulation=2: emulate even a pad the layer reads itself
unsigned kindBit(Kind k) { return 1u << unsigned(k); }
constexpr unsigned kSonyBits = (1u << kDs4) | (1u << kDualSense);
constexpr unsigned kPadBits = kSonyBits | (1u << kSwitchPro);
// May this kind of pad be shown to the layer as an Xbox pad?
bool emulable(Kind k) {
    return k != kOther && (g_emuForce.load() || !((g_layerOwn.load() | g_layerSeen.load()) & kindBit(k)));
}

struct State {
    WORD buttons = 0;
    BYTE lt = 0, rt = 0;
    SHORT lx = 0, ly = 0, rx = 0, ry = 0;
};

// ---- reports -> XInput's layout ------------------------------------------------------------------------------
WORD hatToDpad(BYTE hat) {  // 0 up, then clockwise; 8 (or more) none
    static const WORD kHat[8] = {0x0001, 0x0001 | 0x0008, 0x0008, 0x0002 | 0x0008,
                                 0x0002, 0x0002 | 0x0004, 0x0004, 0x0001 | 0x0004};
    return hat < 8 ? kHat[hat] : 0;
}
SHORT clampAxis(int v) { return SHORT(v < -32768 ? -32768 : v > 32767 ? 32767 : v); }
SHORT axisX(BYTE v) { return SHORT(int(v) * 257 - 32768); }  // 0..255 -> -32768..32767
SHORT axisY(BYTE v) { return SHORT(32767 - int(v) * 257); }  // down positive -> up positive

// PlayStation: hat + face buttons, then shoulders / sticks / share / options. The PS button and the touchpad click
// have no XInput bit.
void sonyButtons(BYTE b0, BYTE b1, State& s) {
    WORD w = hatToDpad(b0 & 0x0F);
    if (b0 & 0x10) w |= 0x4000;  // square   -> X
    if (b0 & 0x20) w |= 0x1000;  // cross    -> A
    if (b0 & 0x40) w |= 0x2000;  // circle   -> B
    if (b0 & 0x80) w |= 0x8000;  // triangle -> Y
    if (b1 & 0x01) w |= 0x0100;  // L1 -> LB
    if (b1 & 0x02) w |= 0x0200;  // R1 -> RB
    if (b1 & 0x10) w |= 0x0020;  // share / create -> Back
    if (b1 & 0x20) w |= 0x0010;  // options -> Start
    if (b1 & 0x40) w |= 0x0040;  // L3
    if (b1 & 0x80) w |= 0x0080;  // R3
    s.buttons = w;
}
// DualShock 4 layout (also the short report either pad sends over Bluetooth until an app asks for the full one):
// lx ly rx ry b0 b1 b2 l2 r2, from p.
void ds4Layout(const BYTE* p, State& s) {
    s.lx = axisX(p[0]), s.ly = axisY(p[1]), s.rx = axisX(p[2]), s.ry = axisY(p[3]);
    sonyButtons(p[4], p[5], s);
    s.lt = p[7], s.rt = p[8];
}
// DualSense layout (full report): lx ly rx ry l2 r2 counter b0 b1 b2, from p.
void dualSenseLayout(const BYTE* p, State& s) {
    s.lx = axisX(p[0]), s.ly = axisY(p[1]), s.rx = axisX(p[2]), s.ry = axisY(p[3]);
    s.lt = p[4], s.rt = p[5];
    sonyButtons(p[7], p[8], s);
}
bool parseSony(Kind kind, size_t reportSize, const BYTE* b, DWORD n, State& s) {
    if (n < 10) return false;
    switch (b[0]) {
        case 0x01:
            // A DualSense on USB (64-byte reports) sends the full layout as report 1; over Bluetooth report 1 is the short
            // DS4-style one (Windows may pad it to the device's 78-byte report size).
            if (kind == kDualSense && reportSize == 64 && n >= 11) dualSenseLayout(b + 1, s);
            else ds4Layout(b + 1, s);
            return true;
        case 0x11:  // DualShock 4 over Bluetooth, full report
            if (n < 12) return false;
            ds4Layout(b + 3, s);
            return true;
        case 0x31:  // DualSense over Bluetooth, full report
            if (n < 12) return false;
            dualSenseLayout(b + 2, s);
            return true;
        default:
            return false;
    }
}

// Switch Pro, mapped by position (the bottom face button selects, as A does on an Xbox pad): B -> A, A -> B, Y -> X,
// X -> Y. Full reports 0x30 (and 0x21 / 0x31, which carry the same state) once something switched the pad to them (the
// layer's SDL, Steam); 0x3F, the simple report a pad sends over Bluetooth until then.
SHORT axis12(int v) { return clampAxis((v - 2048) * 16); }  // 12-bit, centre about 2048, up positive
bool parseSwitch(const BYTE* b, DWORD n, State& s) {
    if (b[0] == 0x30 || b[0] == 0x21 || b[0] == 0x31) {
        if (n < 12) return false;
        const BYTE r = b[3], m = b[4], l = b[5];
        WORD w = 0;
        if (l & 0x02) w |= 0x0001;  // up
        if (l & 0x01) w |= 0x0002;  // down
        if (l & 0x08) w |= 0x0004;  // left
        if (l & 0x04) w |= 0x0008;  // right
        if (r & 0x04) w |= 0x1000;  // B (bottom) -> A
        if (r & 0x08) w |= 0x2000;  // A (right)  -> B
        if (r & 0x01) w |= 0x4000;  // Y (left)   -> X
        if (r & 0x02) w |= 0x8000;  // X (top)    -> Y
        if (l & 0x40) w |= 0x0100;  // L -> LB
        if (r & 0x40) w |= 0x0200;  // R -> RB
        if (m & 0x01) w |= 0x0020;  // minus -> Back
        if (m & 0x02) w |= 0x0010;  // plus -> Start
        if (m & 0x08) w |= 0x0040;  // left stick click
        if (m & 0x04) w |= 0x0080;  // right stick click
        s.buttons = w;
        s.lt = (l & 0x80) ? 255 : 0;  // ZL
        s.rt = (r & 0x80) ? 255 : 0;  // ZR
        s.lx = axis12(b[6] | ((b[7] & 0x0F) << 8)), s.ly = axis12((b[7] >> 4) | (b[8] << 4));
        s.rx = axis12(b[9] | ((b[10] & 0x0F) << 8)), s.ry = axis12((b[10] >> 4) | (b[11] << 4));
        return true;
    }
    if (b[0] == 0x3F) {
        if (n < 12) return false;
        const BYTE b1 = b[1], b2 = b[2];
        WORD w = hatToDpad(b[3]);
        if (b1 & 0x01) w |= 0x1000;  // B -> A
        if (b1 & 0x02) w |= 0x2000;  // A -> B
        if (b1 & 0x04) w |= 0x4000;  // Y -> X
        if (b1 & 0x08) w |= 0x8000;  // X -> Y
        if (b1 & 0x10) w |= 0x0100;  // L
        if (b1 & 0x20) w |= 0x0200;  // R
        if (b2 & 0x01) w |= 0x0020;  // minus
        if (b2 & 0x02) w |= 0x0010;  // plus
        if (b2 & 0x04) w |= 0x0040;  // left stick click
        if (b2 & 0x08) w |= 0x0080;  // right stick click
        s.buttons = w;
        s.lt = (b1 & 0x40) ? 255 : 0, s.rt = (b1 & 0x80) ? 255 : 0;
        auto u16 = [&](int o) { return int(b[o]) | (int(b[o + 1]) << 8); };  // 0..65535, centre 0x8000, down positive
        s.lx = clampAxis(u16(4) - 32768), s.ly = clampAxis(32767 - u16(6));
        s.rx = clampAxis(u16(8) - 32768), s.ry = clampAxis(32767 - u16(10));
        return true;
    }
    return false;
}

// ---- what the reader thread hands over ----------------------------------------------------------------------
struct Latest {
    int id;
    Kind kind;
    State state;
    ULONGLONG at;  // when its newest report came
};
std::mutex g_mutex;               // guards g_latest and g_logs
std::vector<Latest> g_latest;     // one entry per open pad
std::vector<std::string> g_logs;  // lines for Kerosene's log, written on the script thread (pads::tick)
std::vector<std::pair<Kind, DWORD>> g_openPads;  // guarded by g_mutex: the open pads' kinds and report sizes (hidRules)

// Each pad's line once per game session (the reader thread starts again after every pause, load or hot reload).
std::vector<std::wstring> g_said;  // guarded by g_mutex
bool firstTime(const std::wstring& key) {
    std::lock_guard<std::mutex> lk(g_mutex);
    for (const std::wstring& k : g_said)
        if (k == key) return false;
    if (g_said.size() < 64) g_said.push_back(key);
    return true;
}

void logLater(const std::string& line) {
    std::lock_guard<std::mutex> lk(g_mutex);
    if (g_logs.size() < 64) g_logs.push_back(line);
}
void publish(int id, Kind kind, const State& s) {
    std::lock_guard<std::mutex> lk(g_mutex);
    for (Latest& l : g_latest)
        if (l.id == id) {
            l.state = s, l.at = GetTickCount64();
            return;
        }
    g_latest.push_back(Latest{id, kind, s, GetTickCount64()});
}
void forget(int id) {
    std::lock_guard<std::mutex> lk(g_mutex);
    for (size_t i = 0; i < g_latest.size(); ++i)
        if (g_latest[i].id == id) {
            g_latest.erase(g_latest.begin() + long(i));
            return;
        }
}

// ---- the reader thread ---------------------------------------------------------------------------------------
struct Dev {
    std::wstring path;
    HANDLE h = INVALID_HANDLE_VALUE;
    HANDLE ev = nullptr;
    OVERLAPPED ov{};
    std::vector<BYTE> buf;
    bool pending = false;
    Kind kind = kOther;
    int id = 0;
};
int g_nextId = 1;                      // reader thread only
std::atomic<ULONGLONG> g_wanted{0};    // the last time Kerosene asked for pads
std::atomic<bool> g_running{false};
std::atomic<bool> g_stop{false};
std::atomic<int> g_open{0};
std::atomic<bool> g_emuOn{false};      // a pad is emulated for the layer: the reader writes it (and keeps running)

void closeDev(Dev& d) {
    forget(d.id);
    if (d.h != INVALID_HANDLE_VALUE) {
        if (d.pending) {
            CancelIoEx(d.h, &d.ov);
            DWORD got = 0;
            GetOverlappedResult(d.h, &d.ov, &got, TRUE);  // the buffer stays ours until the cancelled read is done
        }
        CloseHandle(d.h);
    }
    if (d.ev) CloseHandle(d.ev);
    d.h = INVALID_HANDLE_VALUE;
    d.ev = nullptr;
    d.pending = false;
}

bool icontains(std::wstring s, const wchar_t* what) {
    for (auto& c : s) c = wchar_t(towlower(c));
    return s.find(what) != std::wstring::npos;
}

// HID devices already found not to be a pad Kerosene reads (keyboards, mice, headsets, a pad's other collections): never
// opened again (0.11.1: every one was opened and asked for its attributes on every look, every 2 s, for as long as
// Kerosene ran). A device keeps its path while it's plugged in, and gets the same one back when it's plugged in again.
std::vector<std::wstring> g_notPads;  // reader thread only
std::vector<std::wstring> g_lastPaths;  // every HID device the last look found, sorted (reader thread only)

// Pads present now that devs doesn't have open yet. True when the set of HID devices changed since the last look (one
// plugged in or out): the reader then asks XInput again too.
bool scan(std::vector<Dev>& devs) {
    GUID hid;
    HidD_GetHidGuid(&hid);
    HDEVINFO set = SetupDiGetClassDevsW(&hid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return false;
    std::vector<std::wstring> paths;
    SP_DEVICE_INTERFACE_DATA ifd{};
    ifd.cbSize = sizeof(ifd);
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(set, nullptr, &hid, i, &ifd); ++i) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &ifd, nullptr, 0, &need, nullptr);
        if (!need) continue;
        std::vector<BYTE> mem(need);
        auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(mem.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (!SetupDiGetDeviceInterfaceDetailW(set, &ifd, detail, need, nullptr, nullptr)) continue;
        const std::wstring path = detail->DevicePath;
        paths.push_back(path);
        bool have = false;
        for (const Dev& d : devs) have = have || d.path == path;
        if (have) continue;
        if (std::find(g_notPads.begin(), g_notPads.end(), path) != g_notPads.end()) continue;
        // Attributes first, with no access asked (keyboards and mice can be opened this way too, harmlessly).
        HANDLE probe = CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (probe == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES at{};
        at.Size = sizeof(at);
        const bool known = HidD_GetAttributes(probe, &at) != FALSE;
        const Kind kind = known ? kindOf(at.VendorID, at.ProductID) : kOther;
        // Only the pad's main collection (usage page 1, gamepad 5 or joystick 4): a pad can have others.
        bool padCollection = false, capsRead = false;
        PHIDP_PREPARSED_DATA pp = nullptr;
        HIDP_CAPS caps{};
        if (kind != kOther && HidD_GetPreparsedData(probe, &pp)) {
            if (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS) {
                capsRead = true;
                padCollection = caps.UsagePage == 0x01 && (caps.Usage == 0x05 || caps.Usage == 0x04);
            }
            HidD_FreePreparsedData(pp);
        }
        CloseHandle(probe);
        if (kind == kOther || !padCollection) {
            // Remembered as no pad only when the device answered (a read that failed is tried again at the next look).
            if (known && (kind == kOther || capsRead) && g_notPads.size() < 512) g_notPads.push_back(path);
            continue;
        }
        Dev d;
        d.path = path;
        d.kind = kind;
        d.id = g_nextId++;
        d.h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                          FILE_FLAG_OVERLAPPED, nullptr);
        if (d.h == INVALID_HANDLE_VALUE) {
            // Hidden (HidHide) or held exclusively: then a remapper shows it as an XInput pad, read through ViceHook.
            // Tried again at every look (it may come free); said once.
            if (firstTime(L"x" + path)) {
                logLater(util::fmt("pads: a %s is connected but can't be opened for reading (hidden by HidHide, or held "
                                   "by another program): it reaches the menu if a remapper shows it as an Xbox pad",
                                   kindName(kind)));
            }
            continue;
        }
        d.buf.assign(caps.InputReportByteLength ? caps.InputReportByteLength : 128, 0);
        d.ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        const bool bt = icontains(path, L"00001124-0000-1000-8000-00805f9b34fb") || icontains(path, L"bthledevice");
        if (firstTime(L"o" + path))
            logLater(util::fmt("pads: %s (%s) read for the menu by Aerosine itself (HID, read only)", kindName(kind),
                               bt ? "Bluetooth" : "USB"));
        devs.push_back(std::move(d));
    }
    SetupDiDestroyDeviceInfoList(set);
    // Changed: a device came or went since the last look (a pad that can't be opened, tried again each time, isn't news).
    std::sort(paths.begin(), paths.end());
    const bool changed = paths != g_lastPaths;
    g_lastPaths = std::move(paths);
    return changed;
}

void emuWrite(ULONGLONG now);
void xinputLook(ULONGLONG now);
ULONGLONG g_xinputNext = 0;  // when the reader asks XInput again (xinputLook); 0: at its next pass

void threadBody() {
    std::vector<Dev> devs;
    ULONGLONG nextScan = 0;
    while (!g_stop.load()) {
        const ULONGLONG now = GetTickCount64();
        // Kerosene stopped asking: end (a new read starts the thread again). The script thread may have written a time
        // just after `now` was taken, so a newer one counts as "just asked", never as an unsigned wrap. While the pad is
        // emulated for the layer the thread goes on (the game's pause menu stops Kerosene's frames, not the pad), unless
        // another copy of Kerosene runs the game now (after a hot reload): its own reader takes over.
        const ULONGLONG wanted = g_wanted.load();
        const bool idle = now > wanted && now - wanted > 3000;
        if (idle && (!g_emuOn.load() || instance::otherCopyOwns())) break;
        if (now >= nextScan) {
            nextScan = now + 5000;  // pads come and go: look for new ones every 5 s (0.11.1: 2 s)
            if (scan(devs)) g_xinputNext = 0;  // a device came or went: is an XInput pad there now?
        }
        // Start a read on every pad that has none running.
        for (Dev& d : devs) {
            if (d.h == INVALID_HANDLE_VALUE || d.pending) continue;
            ResetEvent(d.ev);
            d.ov = OVERLAPPED{};
            d.ov.hEvent = d.ev;
            if (ReadFile(d.h, d.buf.data(), DWORD(d.buf.size()), nullptr, &d.ov) || GetLastError() == ERROR_IO_PENDING) {
                d.pending = true;
            } else {
                logLater(util::fmt("pads: %s disconnected", kindName(d.kind)));
                closeDev(d);
            }
        }
        HANDLE evs[MAXIMUM_WAIT_OBJECTS];
        DWORD n = 0;
        for (Dev& d : devs)
            if (d.pending && n < MAXIMUM_WAIT_OBJECTS) evs[n++] = d.ev;
        if (n) WaitForMultipleObjects(n, evs, FALSE, 20);
        else Sleep(50);
        // Collect finished reads.
        for (Dev& d : devs) {
            if (!d.pending) continue;
            DWORD got = 0;
            if (!GetOverlappedResult(d.h, &d.ov, &got, FALSE)) {
                if (GetLastError() == ERROR_IO_INCOMPLETE) continue;
                d.pending = false;
                logLater(util::fmt("pads: %s disconnected", kindName(d.kind)));
                closeDev(d);
                continue;
            }
            d.pending = false;
            State s;
            const bool ok = d.kind == kSwitchPro ? parseSwitch(d.buf.data(), got, s)
                                                 : parseSony(d.kind, d.buf.size(), d.buf.data(), got, s);
            if (ok) publish(d.id, d.kind, s);
        }
        // Drop pads that went away (found again at the next look if they come back).
        for (size_t i = devs.size(); i-- > 0;)
            if (devs[i].h == INVALID_HANDLE_VALUE) devs.erase(devs.begin() + long(i));
        if (g_open.exchange(int(devs.size())) != int(devs.size()) || !devs.empty()) {
            std::lock_guard<std::mutex> lk(g_mutex);  // kept as it was once the thread ends: the layer still has the pads
            g_openPads.clear();
            for (const Dev& d : devs) g_openPads.emplace_back(d.kind, DWORD(d.buf.size()));
        }
        xinputLook(now);
        emuWrite(now);
    }
    for (Dev& d : devs) closeDev(d);
    g_open.store(0);
}

#ifdef _MSC_VER
DWORD runGuarded() {
    __try {
        threadBody();
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return GetExceptionCode();
    }
}
#else
DWORD runGuarded() {
    threadBody();
    return 0;
}
#endif

DWORD WINAPI threadMain(void* self) {
    const DWORD code = runGuarded();
    if (code) logLater(util::fmt("pads: the HID reader stopped (exception 0x%08lX); pads read through ViceHook still work",
                                 static_cast<unsigned long>(code)));
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        g_latest.clear();
    }
    g_running.store(false);
    // Lets Kerosene.asi go: if it was unloaded meanwhile, it unloads now, from this thread.
    FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);
    return 0;
}

std::atomic<bool> g_failedStart{false};
void ensureThread() {
    g_wanted.store(GetTickCount64());
    if (g_running.load() || g_stop.load() || g_failedStart.load()) return;
    // The thread's own reference to Kerosene.asi, so it is never unmapped while the thread runs.
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&threadMain), &self)) {
        g_failedStart = true;
        return;
    }
    g_running.store(true);
    HANDLE t = CreateThread(nullptr, 0, threadMain, self, 0, nullptr);
    if (!t) {
        g_running.store(false);
        g_failedStart = true;
        FreeLibrary(self);
        return;
    }
    CloseHandle(t);
}

// ---- the game: GameInput ---------------------------------------------------------------------------------------
// The stub that takes IGameInputReading::GetGamepadState's place (x64, assembled and checked; see the top). With its
// data block d: call d->orig(self, out); if it returned true and out isn't null: t = GetTickCount64(); if t < d->until,
// out->buttons &= d->keep (the menu's buttons); if t < d->injUntil, out->leftTrigger = max(it, d->injLT) and
// out->rightTrigger = max(it, d->injRT) (W and S in the driver's seat, below); 0.12.0: if t < d->zeroUntil, both
// triggers and the left stick read 0, and if t < d->zeroRUntil the right stick does (the camera modes: keepCameraPad);
// 0.13.0: then out->buttons &= d->gkeep, and if t < d->orUntil, out->buttons |= d->orBits (the pad combo guard:
// a combo's buttons are kept from the game and handed to it once they turn out not to be the combo; guardPad below);
// 0.13.1 (#258): both only while t < d->gUntil, a time Kerosene renews every frame, as it does the others. 0.13.0 kept
// the guard on with no end: once the game's pause menu (or its map, settings or photo mode) stopped Kerosene's
// frames, the guarded buttons (RB and d-pad Left by default; B with LB + B) never reached the game again until it
// was closed, and with them whatever the layer's stand-in pad makes of the keyboard (larp's mnk.rs).
// Return what the original returned. Source (GNU as, intel syntax; checked by tests\pads\stub_exec_test.c;
// 0.13.0's lines marked +, 0.13.1's *):
//   push rsi / push rbx / sub rsp,28h / mov rsi,rdx / mov r10,d / call [r10] / mov ebx,eax / test bl,bl / je next
//   (+ to the je below, ZF still set) / next: test rsi,rsi / * je near done (0F 84 rel32: done is past a short jump
//   from here) / mov r10,d / call [r10+10h] / mov r10,d / cmp rax,[r10+8] / jae guard / mov r11d,[r10+18h] /
//   and [rsi],r11d /
//   * guard: cmp rax,[r10+50h] / jae inj /
//   + mov r11d,[r10+40h] / and [rsi],r11d / cmp rax,[r10+48h] / jae inj / mov r11d,[r10+44h] / or [rsi],r11d /
//   inj: cmp rax,[r10+20h] / jae zero / movss xmm0,[rsi+4] / maxss xmm0,[r10+28h] / movss [rsi+4],xmm0 /
//   movss xmm0,[rsi+8] / maxss xmm0,[r10+2Ch] / movss [rsi+8],xmm0 / zero: cmp rax,[r10+30h] / jae zeroR / xor r11d,r11d /
//   mov [rsi+4],r11 / mov [rsi+0Ch],r11 / zeroR: cmp rax,[r10+38h] / jae done / xor r11d,r11d / mov [rsi+14h],r11 /
//   (zeroR's jae and fall-through go to zeroT: cmp rax,[r10+58h] / jae done / xor r11d,r11d / mov [rsi+4],r11: the triggers
//   alone, keepTriggers) /
//   done: mov eax,ebx / add rsp,28h / pop rbx / pop rsi / ret
// The three zeroed imm64 fields take d's address (kStubImm). (A stub of 0.10.2's first builds, without the triggers,
// is left in place after a hot reload and called by the new one.)
const unsigned char kStub[] = {
    0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xD6, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41,
    0xFF, 0x12, 0x89, 0xC3, 0x84, 0xDB, 0x74, 0x03, 0x48, 0x85, 0xF6, 0x0F, 0x84, 0x90, 0x00, 0x00, 0x00, 0x49, 0xBA, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x49, 0x3B, 0x42, 0x08, 0x73, 0x07, 0x45, 0x8B, 0x5A, 0x18, 0x44, 0x21, 0x1E, 0x49, 0x3B, 0x42, 0x50, 0x73, 0x14,
    0x45, 0x8B, 0x5A, 0x40, 0x44, 0x21, 0x1E, 0x49, 0x3B, 0x42, 0x48, 0x73, 0x07, 0x45, 0x8B, 0x5A, 0x44, 0x44, 0x09, 0x1E,
    0x49, 0x3B, 0x42, 0x20, 0x73, 0x20, 0xF3, 0x0F, 0x10, 0x46, 0x04, 0xF3, 0x41, 0x0F, 0x5F, 0x42, 0x28, 0xF3, 0x0F, 0x11,
    0x46, 0x04, 0xF3, 0x0F, 0x10, 0x46, 0x08, 0xF3, 0x41, 0x0F, 0x5F, 0x42, 0x2C, 0xF3, 0x0F, 0x11, 0x46, 0x08, 0x49, 0x3B,
    0x42, 0x30, 0x73, 0x0B, 0x45, 0x31, 0xDB, 0x4C, 0x89, 0x5E, 0x04, 0x4C, 0x89, 0x5E, 0x0C, 0x49, 0x3B, 0x42, 0x38, 0x73,
    0x07, 0x45, 0x31, 0xDB, 0x4C, 0x89, 0x5E, 0x14, 0x49, 0x3B, 0x42, 0x58, 0x73, 0x07, 0x45, 0x31, 0xDB, 0x4C, 0x89, 0x5E, 0x04, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x28, 0x5B, 0x5E, 0xC3};
// 0.13.1 to 0.14.x (no triggers-only zeroing): told apart after a hot reload, and replaced (hookReadingTable).
const unsigned char kStubV4[] = {
    0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xD6, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41,
    0xFF, 0x12, 0x89, 0xC3, 0x84, 0xDB, 0x74, 0x03, 0x48, 0x85, 0xF6, 0x0F, 0x84, 0x83, 0x00, 0x00, 0x00, 0x49, 0xBA, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x49, 0x3B, 0x42, 0x08, 0x73, 0x07, 0x45, 0x8B, 0x5A, 0x18, 0x44, 0x21, 0x1E, 0x49, 0x3B, 0x42, 0x50, 0x73, 0x14,
    0x45, 0x8B, 0x5A, 0x40, 0x44, 0x21, 0x1E, 0x49, 0x3B, 0x42, 0x48, 0x73, 0x07, 0x45, 0x8B, 0x5A, 0x44, 0x44, 0x09, 0x1E,
    0x49, 0x3B, 0x42, 0x20, 0x73, 0x20, 0xF3, 0x0F, 0x10, 0x46, 0x04, 0xF3, 0x41, 0x0F, 0x5F, 0x42, 0x28, 0xF3, 0x0F, 0x11,
    0x46, 0x04, 0xF3, 0x0F, 0x10, 0x46, 0x08, 0xF3, 0x41, 0x0F, 0x5F, 0x42, 0x2C, 0xF3, 0x0F, 0x11, 0x46, 0x08, 0x49, 0x3B,
    0x42, 0x30, 0x73, 0x0B, 0x45, 0x31, 0xDB, 0x4C, 0x89, 0x5E, 0x04, 0x4C, 0x89, 0x5E, 0x0C, 0x49, 0x3B, 0x42, 0x38, 0x73,
    0x07, 0x45, 0x31, 0xDB, 0x4C, 0x89, 0x5E, 0x14, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x28, 0x5B, 0x5E, 0xC3};
// 0.13.0's (a guard with no end, #258): told apart after a hot reload, and replaced (hookReadingTable).
const unsigned char kStubV3[] = {
    0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xD6, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41,
    0xFF, 0x12, 0x89, 0xC3, 0x84, 0xDB, 0x74, 0x03, 0x48, 0x85, 0xF6, 0x74, 0x7D, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x49, 0x3B, 0x42,
    0x08, 0x73, 0x07, 0x45, 0x8B, 0x5A, 0x18, 0x44, 0x21, 0x1E, 0x45, 0x8B, 0x5A, 0x40, 0x44, 0x21, 0x1E, 0x49, 0x3B, 0x42,
    0x48, 0x73, 0x07, 0x45, 0x8B, 0x5A, 0x44, 0x44, 0x09, 0x1E, 0x49, 0x3B, 0x42, 0x20, 0x73, 0x20, 0xF3, 0x0F, 0x10, 0x46,
    0x04, 0xF3, 0x41, 0x0F, 0x5F, 0x42, 0x28, 0xF3, 0x0F, 0x11, 0x46, 0x04, 0xF3, 0x0F, 0x10, 0x46, 0x08, 0xF3, 0x41, 0x0F,
    0x5F, 0x42, 0x2C, 0xF3, 0x0F, 0x11, 0x46, 0x08, 0x49, 0x3B, 0x42, 0x30, 0x73, 0x0B, 0x45, 0x31, 0xDB, 0x4C, 0x89, 0x5E,
    0x04, 0x4C, 0x89, 0x5E, 0x0C, 0x49, 0x3B, 0x42, 0x38, 0x73, 0x07, 0x45, 0x31, 0xDB, 0x4C, 0x89, 0x5E, 0x14, 0x89, 0xD8,
    0x48, 0x83, 0xC4, 0x28, 0x5B, 0x5E, 0xC3};
// 0.12.0 to 0.12.x (no chord guard): told apart after a hot reload, and replaced (hookReadingTable).
const unsigned char kStubV2[] = {
    0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xD6, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41,
    0xFF, 0x12, 0x89, 0xC3, 0x84, 0xDB, 0x74, 0x6E, 0x48, 0x85, 0xF6, 0x74, 0x69, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x49, 0x3B, 0x42,
    0x08, 0x73, 0x07, 0x45, 0x8B, 0x5A, 0x18, 0x44, 0x21, 0x1E, 0x49, 0x3B, 0x42, 0x20, 0x73, 0x20, 0xF3, 0x0F, 0x10, 0x46,
    0x04, 0xF3, 0x41, 0x0F, 0x5F, 0x42, 0x28, 0xF3, 0x0F, 0x11, 0x46, 0x04, 0xF3, 0x0F, 0x10, 0x46, 0x08, 0xF3, 0x41, 0x0F,
    0x5F, 0x42, 0x2C, 0xF3, 0x0F, 0x11, 0x46, 0x08, 0x49, 0x3B, 0x42, 0x30, 0x73, 0x0B, 0x45, 0x31, 0xDB, 0x4C, 0x89, 0x5E,
    0x04, 0x4C, 0x89, 0x5E, 0x0C, 0x49, 0x3B, 0x42, 0x38, 0x73, 0x07, 0x45, 0x31, 0xDB, 0x4C, 0x89, 0x5E, 0x14, 0x89, 0xD8,
    0x48, 0x83, 0xC4, 0x28, 0x5B, 0x5E, 0xC3};
// 0.11.1 and earlier (no zeroing): told apart after a hot reload from an older copy, and replaced (hookReadingTable).
const unsigned char kStubV1[] = {
    0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xD6, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41,
    0xFF, 0x12, 0x89, 0xC3, 0x84, 0xDB, 0x74, 0x50, 0x48, 0x85, 0xF6, 0x74, 0x4B, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x49, 0x3B, 0x42,
    0x08, 0x73, 0x07, 0x45, 0x8B, 0x5A, 0x18, 0x44, 0x21, 0x1E, 0x49, 0x3B, 0x42, 0x20, 0x73, 0x20, 0xF3, 0x0F, 0x10, 0x46,
    0x04, 0xF3, 0x41, 0x0F, 0x5F, 0x42, 0x28, 0xF3, 0x0F, 0x11, 0x46, 0x04, 0xF3, 0x0F, 0x10, 0x46, 0x08, 0xF3, 0x41, 0x0F,
    0x5F, 0x42, 0x2C, 0xF3, 0x0F, 0x11, 0x46, 0x08, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x28, 0x5B, 0x5E, 0xC3};
const size_t kStubImm[3] = {11, 39, 53};     // kStub's (0.13.1)
const size_t kStubOldImm[3] = {11, 35, 49};  // kStubV1, kStubV2, kStubV3's
struct StubData {
    void* orig;                 // +0  the reading's own GetGamepadState
    volatile ULONGLONG until;   // +8  hide the buttons while GetTickCount64() is below this
    void* now;                  // +16 GetTickCount64
    uint32_t keep;              // +24 the buttons left in
    uint32_t magic;             // +28 kMagic: a stub of Kerosene's (any copy's)
    volatile ULONGLONG injUntil;  // +32 add the triggers below while GetTickCount64() is below this
    volatile float injLT;       // +40 the least left trigger the game gets (brake / reverse)
    volatile float injRT;       // +44 the least right trigger (throttle)
    volatile ULONGLONG zeroUntil;   // +48 0.12.0: the triggers and the left stick read 0 while below this
    volatile ULONGLONG zeroRUntil;  // +56 0.12.0: the right stick too
    volatile uint32_t gkeep;        // +64 0.13.0: the buttons the game gets at all (the combo guard; ~0 none kept)
    volatile uint32_t orBits;       // +68 0.13.0: buttons handed to the game ...
    volatile ULONGLONG orUntil;     // +72 ... while GetTickCount64() is below this
    volatile ULONGLONG gUntil;      // +80 0.13.1: gkeep and orBits apply only while GetTickCount64() is below this (#258)
    volatile ULONGLONG zeroTUntil;  // +88 the triggers alone read 0 while below this (a shop menu opened here: keepTriggers)
};
static_assert(offsetof(StubData, until) == 8 && offsetof(StubData, now) == 16 && offsetof(StubData, keep) == 24 &&
                  offsetof(StubData, injUntil) == 32 && offsetof(StubData, injLT) == 40 && offsetof(StubData, injRT) == 44 &&
                  offsetof(StubData, zeroUntil) == 48 && offsetof(StubData, zeroRUntil) == 56 && offsetof(StubData, gkeep) == 64 &&
                  offsetof(StubData, orBits) == 68 && offsetof(StubData, orUntil) == 72 && offsetof(StubData, gUntil) == 80 &&
                  offsetof(StubData, zeroTUntil) == 88,
              "the stub reads these offsets");
constexpr size_t kStubV1DataSize = 48;  // an older copy's data block ends before zeroUntil
constexpr size_t kStubV2DataSize = 64;  // 0.12.x's ends before gkeep
constexpr size_t kStubV3DataSize = 80;  // 0.13.0's ends before gUntil
constexpr size_t kStubV4DataSize = 88;  // 0.13.1's ends before zeroTUntil
// 0.13.1 (#258): the combo guard holds this long past Kerosene's last frame. Longer than any frame of play, so a stutter
// doesn't let a combo's first button through; short enough that a button pressed in the game's pause menu (which
// stops Kerosene's frames) reaches it.
constexpr ULONGLONG kGuardLapseMs = 250;
constexpr uint32_t kMagic = 0x4E53524B;  // "KRSN"
constexpr uint32_t kGiNav = 0x4 | 0x8 | 0x40 | 0x80 | 0x100 | 0x200;  // A, B, d-pad
constexpr uint32_t kKindKeyboard = 0x10, kKindGamepad = 0x40000;
constexpr int kSlotGamepadState = 22;

std::vector<StubData*> g_stubs;  // script thread only
// With the native pad filter in (below), the GameInput gamepad stubs: they keep nothing from the game there (the pad is
// filtered once, in the game's pad objects), and only add the keyboard's throttle and brake (inject), as before.
std::vector<StubData*> g_addStubs;
extern bool g_native;
bool g_settingsRead = false;
bool g_filterEnabled = true;     // settings.ini pad_game_filter
bool g_emuEnabled = true;        // settings.ini pad_emulation
bool g_keysEnabled = true;       // settings.ini menu_keys_only
bool g_pressesEnabled = true;    // settings.ini menu_key_messages
bool g_driveEnabled = true;      // settings.ini keyboard_driving
bool g_padInput = true;          // settings.ini pad_input
void* g_giInput = nullptr;       // the layer's IGameInput, created once through the game's import and kept
bool g_giUnreachable = false;    // no GameInputCreate to be had (said in the log)
bool g_giPadDone = false;        // the gamepad reading's table has the pad filter (or it can't: said in the log)
bool g_giKeysDone = false;       // the keyboard reading's table has the key filter (or it can't)
ULONGLONG g_giNext = 0;
char g_giWhy[256] = "";
bool g_padSeen = false;
ULONGLONG g_lastKeep = 0;        // the last frame keepFromGame was asked for (the menu is open)
// 0.12.0: the camera modes (Spooner Mode, the Detached Freecam, Ghost Observer, Noclip) keep the whole pad from the game
// (keepCameraPad): every button, the triggers and the left stick (and the right stick), so a frozen character doesn't
// walk on the spot. The emulated Xbox pad is written on the reader thread, hence the atomics.
ULONGLONG g_camKeepAt = 0;                      // the last frame keepCameraPad was asked for (script thread); 0: given back
bool g_camAsked = false;                        // ... since the last tick
std::atomic<ULONGLONG> g_camEmuUntil{0};        // the emulated pad's buttons, triggers and left stick read 0 until then
std::atomic<bool> g_camEmuRight{false};         // ... and its right stick

bool readable(const void* p, size_t n) {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!p || !VirtualQuery(p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT) return false;
    if (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    return static_cast<const BYTE*>(p) + n <= static_cast<const BYTE*>(mbi.BaseAddress) + mbi.RegionSize;
}

// Is `code` a copy of `tmpl` (its imm64 fields aside)? Then its data block (the first imm64), else null.
void* stubDataOf(const void* code, const unsigned char* tmpl, size_t size, const size_t* imm, int nimm) {
    if (!readable(code, size)) return nullptr;
    const BYTE* c = static_cast<const BYTE*>(code);
    for (size_t i = 0; i < size; ++i) {
        bool inImm = false;
        for (int k = 0; k < nimm; ++k) inImm = inImm || (i >= imm[k] && i < imm[k] + 8);
        if (!inImm && c[i] != tmpl[i]) return nullptr;
    }
    void* d = nullptr;
    std::memcpy(&d, c + imm[0], sizeof(d));
    return d;
}

// A stub already in the slot (put there by an earlier copy of Kerosene, before a hot reload): its data, else null.
StubData* stubAt(void* code) {
    auto* d = static_cast<StubData*>(stubDataOf(code, kStub, sizeof(kStub), kStubImm, 3));
    return d && readable(d, sizeof(StubData)) && d->magic == kMagic ? d : nullptr;
}
// An older copy's stub (0.11.1 and earlier, before a hot reload into this one): what it calls, else null. Only the
// fields it has are read (its data block is shorter).
void* stubV1Orig(void* code) {
    auto* d = static_cast<StubData*>(stubDataOf(code, kStubV1, sizeof(kStubV1), kStubOldImm, 3));
    return d && readable(d, kStubV1DataSize) && d->magic == kMagic ? d->orig : nullptr;
}
void* stubV2Orig(void* code) {  // 0.12.x's stub (no combo guard)
    auto* d = static_cast<StubData*>(stubDataOf(code, kStubV2, sizeof(kStubV2), kStubOldImm, 3));
    return d && readable(d, kStubV2DataSize) && d->magic == kMagic ? d->orig : nullptr;
}
void* stubV3Orig(void* code) {  // 0.13.0's stub (a combo guard with no end, #258)
    auto* d = static_cast<StubData*>(stubDataOf(code, kStubV3, sizeof(kStubV3), kStubOldImm, 3));
    return d && readable(d, kStubV3DataSize) && d->magic == kMagic ? d->orig : nullptr;
}
void* stubV4Orig(void* code) {  // 0.13.1's stub (the triggers only with the left stick)
    auto* d = static_cast<StubData*>(stubDataOf(code, kStubV4, sizeof(kStubV4), kStubImm, 3));
    return d && readable(d, kStubV4DataSize) && d->magic == kMagic ? d->orig : nullptr;
}
// The layer's own function under any stub of Kerosene's.
void* layerFn(void* fn) {
    if (StubData* d = stubAt(fn)) return d->orig;
    if (void* o = stubV1Orig(fn)) return o;
    if (void* o = stubV2Orig(fn)) return o;
    if (void* o = stubV3Orig(fn)) return o;
    if (void* o = stubV4Orig(fn)) return o;
    return fn;
}

// Code from a template with its imm64 fields set to `data`, in executable memory of its own, never freed (the layer
// may call it at any time from then on). Null if memory can't be had.
void* makeCode(const unsigned char* tmpl, size_t size, const size_t* imm, int nimm, void* data) {
    auto* code = static_cast<BYTE*>(VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!code) return nullptr;
    std::memcpy(code, tmpl, size);
    for (int k = 0; k < nimm; ++k) std::memcpy(code + imm[k], &data, sizeof(data));
    DWORD old = 0;
    if (!VirtualProtect(code, size, PAGE_EXECUTE_READ, &old)) {
        VirtualFree(code, 0, MEM_RELEASE);
        return nullptr;
    }
    FlushInstructionCache(GetCurrentProcess(), code, size);
    return code;
}
void* tickCount64() { return reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetTickCount64")); }

// A new GetGamepadState stub calling orig: its data (code: where its code is). Null if memory can't be had.
StubData* makeStub(void* orig, void** codeOut) {
    auto* d = static_cast<StubData*>(VirtualAlloc(nullptr, sizeof(StubData), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!d) return nullptr;
    d->orig = orig;
    d->until = 0;
    d->now = tickCount64();
    d->keep = ~kGiNav;
    d->magic = kMagic;
    d->injUntil = 0;
    d->injLT = d->injRT = 0.0f;
    d->zeroUntil = d->zeroRUntil = 0;
    d->gkeep = ~0u;
    d->orBits = 0;
    d->orUntil = 0;
    d->gUntil = 0;
    d->zeroTUntil = 0;
    void* code = d->now ? makeCode(kStub, sizeof(kStub), kStubImm, 3, d) : nullptr;
    if (!code) {
        VirtualFree(d, 0, MEM_RELEASE);
        return nullptr;
    }
    *codeOut = code;
    return d;  // never freed, like its code
}

bool writeSlot(void** slot, void* value, void* was = nullptr) {  // was: only if that's what is there
    DWORD old = 0;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &old)) return false;
    const bool done = !was || InterlockedCompareExchangePointer(slot, value, was) == was;
    if (!was) InterlockedExchangePointer(slot, value);
    VirtualProtect(slot, sizeof(void*), old, &old);
    return done;
}

void useStub(StubData* d) {
    for (StubData* s : g_stubs)
        if (s == d) return;
    g_stubs.push_back(d);
}
// A GameInput gamepad stub's.
void useGiStub(StubData* d) {
    if (!g_native) return useStub(d);
    for (StubData* s : g_addStubs)
        if (s == d) return;
    g_addStubs.push_back(d);
}

// ---- the keyboard: only the menu's keys kept from the game ----------------------------------------------------
// Up to 0.10.1 the open menu kept the whole keyboard from the game (ViceHook's blockGameInput hides every key from
// GetAsyncKeyState): you couldn't walk or drive with WASD while it was open. As in the VISE port (Kerosene-VISE
// src/vise/vise_input.cpp, plan step 5, tested on every layer it scanned): with the menu open only the keys the menu
// uses are kept from the game (arrows, numpad 0 2 4 5 6 8, Enter, Backspace, -, / and = and the menu key); typing in a text box,
// setting a hotkey, freecam and noclip still keep every key. Every way a layer reads the keyboard is covered:
//   GetAsyncKeyState, GetKeyState   (larp and its forks poll every key with GetAsyncKeyState)  a blocked key reads 0
//   GetKeyboardState                a blocked key isn't held (its toggle bit stays)
//   GetRawInputData                 (VIctory, darner, Vodka, GIMZZY's build)  a blocked key's press becomes an unassigned
//                                   key (0xFF); its release passes, so nothing sticks
//   the game's GameInput reading    GetKeyCount / GetKeyState (slots 14 and 15) leave the blocked keys out
// The first four in the layer's own modules' import tables (its .exe and the DLLs beside it, and the game image), the
// last in the reading's vtable. Unlike VISE's (functions inside the plugin, put back on unload) these are stubs in
// memory of their own, never freed, reading one block (KeyBlock): the keys, and until when. Kerosene renews the time
// every frame it needs it, so the keys come back by themselves 0.4 s after the menu closes or Kerosene stops, and a hot
// reload's copy shares the same stubs. If none of the layer's keyboard imports turns up, the menu keeps the whole
// keyboard as before (ViceHook). settings.ini: menu_keys_only=0 does that anyway.
// Each stub: d->orig is the function it replaced, d->kb the block, d->now GetTickCount64 (and for GetKeyCount, d->orig2
// the reading's own GetKeyState). Assembled, and checked with Windows' calling convention (tests\pads\pads_test.cpp).
const unsigned char kKeyStub[] = {  // GetAsyncKeyState / GetKeyState(int vk) -> SHORT
    0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x89, 0xCE, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF,
    0x12, 0x89, 0xC3, 0x81, 0xFE, 0xFF, 0x00, 0x00, 0x00, 0x77, 0x2B, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x49,
    0x3B, 0x43, 0x08, 0x73, 0x09, 0x41, 0x0F, 0xA3, 0x73, 0x10, 0x73, 0x02, 0x31, 0xDB, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x28,
    0x5B, 0x5E, 0xC3};
const unsigned char kKbsStub[] = {  // GetKeyboardState(BYTE[256]) -> BOOL
    0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41,
    0xFF, 0x12, 0x89, 0xC3, 0x85, 0xDB, 0x74, 0x3E, 0x48, 0x85, 0xF6, 0x74, 0x39, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A,
    0x08, 0x49, 0x3B, 0x43, 0x08, 0x73, 0x17, 0x31, 0xC9, 0x41, 0x0F, 0xA3, 0x4B, 0x10, 0x73, 0x04, 0x80, 0x24, 0x0E, 0x7F,
    0xFF, 0xC1, 0x81, 0xF9, 0x00, 0x01, 0x00, 0x00, 0x72, 0xEB, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x28, 0x5B, 0x5E, 0xC3};
const unsigned char kRawStub[] = {  // GetRawInputData(h, cmd, data, size, headerSize) -> UINT
    0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x89, 0xD6, 0x4C, 0x89, 0xC7, 0x48, 0x8B, 0x44, 0x24, 0x70, 0x48, 0x89, 0x44,
    0x24, 0x20, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF, 0x12, 0x89, 0xC3, 0x81, 0xFE, 0x03,
    0x00, 0x00, 0x10, 0x75, 0x5D, 0x48, 0x85, 0xFF, 0x74, 0x58, 0x83, 0xFB, 0xFF, 0x74, 0x53, 0x83, 0xFB, 0x28, 0x72, 0x4E,
    0x83, 0x3F, 0x01, 0x75, 0x49, 0x66, 0xF7, 0x47, 0x1A, 0x01, 0x00, 0x75, 0x41, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A,
    0x08, 0x49, 0x3B, 0x43, 0x08, 0x73, 0x1F, 0x0F, 0xB7, 0x4F, 0x1E, 0x81, 0xF9, 0xFF, 0x00, 0x00, 0x00, 0x77, 0x13, 0x41,
    0x0F, 0xA3, 0x4B, 0x10, 0x73, 0x0C, 0x66, 0xC7, 0x47, 0x1E, 0xFF, 0x00, 0x66, 0xC7, 0x47, 0x18, 0x00, 0x00, 0x89, 0xD8,
    0x48, 0x83, 0xC4, 0x30, 0x5B, 0x5F, 0x5E, 0xC3};
const unsigned char kGisStub[] = {  // IGameInputReading::GetKeyState(count, GameInputKeyState*) -> uint32
    0x56, 0x57, 0x53, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x48, 0x81, 0xEC, 0x28, 0x0C, 0x00, 0x00, 0x48, 0x89, 0xCE, 0x41,
    0x89, 0xD4, 0x4D, 0x89, 0xC5, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49,
    0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x49, 0x3B, 0x43, 0x08, 0x73, 0x7B, 0x4D,
    0x85, 0xED, 0x74, 0x76, 0x48, 0x89, 0xF1, 0xBA, 0x00, 0x01, 0x00, 0x00, 0x4C, 0x8D, 0x44, 0x24, 0x20, 0x41, 0xFF, 0x12,
    0x89, 0xC3, 0x81, 0xFB, 0x00, 0x01, 0x00, 0x00, 0x76, 0x05, 0xBB, 0x00, 0x01, 0x00, 0x00, 0x45, 0x31, 0xF6, 0x31, 0xFF,
    0x39, 0xDF, 0x73, 0x42, 0x48, 0x6B, 0xC7, 0x0C, 0x48, 0x8D, 0x4C, 0x04, 0x20, 0x0F, 0xB6, 0x51, 0x08, 0x49, 0xBA, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x41, 0x0F, 0xA3, 0x53, 0x10, 0x72, 0x1C, 0x45, 0x39,
    0xE6, 0x73, 0x14, 0x4D, 0x6B, 0xCE, 0x0C, 0x48, 0x8B, 0x01, 0x4B, 0x89, 0x44, 0x0D, 0x00, 0x8B, 0x41, 0x08, 0x43, 0x89,
    0x44, 0x0D, 0x08, 0x41, 0xFF, 0xC6, 0xFF, 0xC7, 0xEB, 0xBA, 0x44, 0x89, 0xF0, 0x44, 0x39, 0xE0, 0x41, 0x0F, 0x47, 0xC4,
    0xEB, 0x16, 0x48, 0x89, 0xF1, 0x44, 0x89, 0xE2, 0x4D, 0x89, 0xE8, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x41, 0xFF, 0x12, 0x48, 0x81, 0xC4, 0x28, 0x0C, 0x00, 0x00, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5B, 0x5F, 0x5E,
    0xC3};
const unsigned char kGicStub[] = {  // IGameInputReading::GetKeyCount() -> uint32
    0x56, 0x57, 0x53, 0x41, 0x56, 0x48, 0x81, 0xEC, 0x28, 0x0C, 0x00, 0x00, 0x48, 0x89, 0xCE, 0x49, 0xBA, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D,
    0x8B, 0x5A, 0x08, 0x49, 0x3B, 0x43, 0x08, 0x73, 0x53, 0x48, 0x89, 0xF1, 0xBA, 0x00, 0x01, 0x00, 0x00, 0x4C, 0x8D, 0x44,
    0x24, 0x20, 0x41, 0xFF, 0x52, 0x20, 0x89, 0xC3, 0x81, 0xFB, 0x00, 0x01, 0x00, 0x00, 0x76, 0x05, 0xBB, 0x00, 0x01, 0x00,
    0x00, 0x45, 0x31, 0xF6, 0x31, 0xFF, 0x39, 0xDF, 0x73, 0x25, 0x48, 0x6B, 0xC7, 0x0C, 0x0F, 0xB6, 0x54, 0x04, 0x28, 0x49,
    0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x41, 0x0F, 0xA3, 0x53, 0x10, 0x72, 0x03,
    0x41, 0xFF, 0xC6, 0xFF, 0xC7, 0xEB, 0xD7, 0x44, 0x89, 0xF0, 0xEB, 0x10, 0x48, 0x89, 0xF1, 0x49, 0xBA, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF, 0x12, 0x48, 0x81, 0xC4, 0x28, 0x0C, 0x00, 0x00, 0x41, 0x5E, 0x5B, 0x5F, 0x5E,
    0xC3};
const size_t kKeyStubImm[] = {10, 33, 47};
const size_t kKbsStubImm[] = {11, 35, 49};
const size_t kRawStubImm[] = {24, 75, 89};
const size_t kGisStubImm[] = {27, 41, 119, 193};
const size_t kGicStubImm[] = {17, 31, 101, 137};
struct KeyBlock {
    uint32_t magic;
    uint32_t unused;
    volatile ULONGLONG until;  // +8  the keys are kept while GetTickCount64() is below this
    BYTE bits[32];             // +16 bit vk: kept from the game
};
static_assert(offsetof(KeyBlock, until) == 8 && offsetof(KeyBlock, bits) == 16, "the stubs read these offsets");
struct KeyData {
    void* orig;      // +0
    KeyBlock* kb;    // +8
    void* now;       // +16 GetTickCount64
    uint32_t magic;  // +24
    uint32_t kind;   // +28 the stub's template (KeyKind)
    void* orig2;     // +32 GetKeyCount's: the reading's own GetKeyState
};
static_assert(offsetof(KeyData, kb) == 8 && offsetof(KeyData, now) == 16 && offsetof(KeyData, orig2) == 32,
              "the stubs read these offsets");
enum KeyKind { kKeyPoll, kKeyBoard, kKeyRaw, kKeyGiState, kKeyGiCount };
struct KeyTemplate { const unsigned char* code; size_t size; const size_t* imm; int nimm; };
const KeyTemplate kKeyTemplates[] = {
    {kKeyStub, sizeof(kKeyStub), kKeyStubImm, 3}, {kKbsStub, sizeof(kKbsStub), kKbsStubImm, 3},
    {kRawStub, sizeof(kRawStub), kRawStubImm, 3}, {kGisStub, sizeof(kGisStub), kGisStubImm, 4},
    {kGicStub, sizeof(kGicStub), kGicStubImm, 4}};
constexpr uint32_t kKbMagic = 0x424B4B52;  // "RKKB"
constexpr uint32_t kKdMagic = 0x444B4B52;  // "RKKD"
constexpr int kSlotKeyCount = 14, kSlotKeyState = 15;

KeyBlock* g_kb = nullptr;  // made once (or found through an earlier copy's stub); never freed
int g_keyImports = 0;      // keyboard import slots of the layer with a stub
int g_giKeyTables = 0;     // GameInput reading tables with the key stubs
BYTE g_keyReq[32];         // this frame's requests (pads::block), put in g_kb by the next pads::tick
bool g_keyReqAny = false;
bool g_allKeysReq = false;       // this frame asked for every key (typing, a hotkey being set, freecam, noclip)
bool g_allKeysLast = false;      // ... and last frame's, as publishKeys saw it
bool g_menuKeysAsked = false;     // last frame asked for the menu's keys only (the menu is open): the check below
void** g_layerAsyncSlot = nullptr;  // the layer .exe's own GetAsyncKeyState import (with its stub), for the check

KeyData* keyStubAt(void* code) {
    for (const KeyTemplate& t : kKeyTemplates) {
        auto* d = static_cast<KeyData*>(stubDataOf(code, t.code, t.size, t.imm, t.nimm));
        if (d && readable(d, sizeof(KeyData)) && d->magic == kKdMagic && readable(d->kb, sizeof(KeyBlock)) &&
            d->kb->magic == kKbMagic)
            return d;
    }
    return nullptr;
}

KeyBlock* keyBlock() {
    if (g_kb) return g_kb;
    auto* b = static_cast<KeyBlock*>(VirtualAlloc(nullptr, sizeof(KeyBlock), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!b) return nullptr;
    b->magic = kKbMagic;
    g_kb = b;
    return b;
}

// 0.15.5 (#564): the imports that got a stub, so none gets a second one. VI Emotes hooks the same imports after Kerosene, and the
// next look (every 10 s) put a new stub over its hook; it then called that stub, the stub called it, and the stack ran out.
// In memory with a name of this process's own, whose handle stays open: after a hot reload the next copy finds it.
struct EmuState;
struct HookBook {
    uint32_t magic;
    uint32_t count;
    KeyBlock* kb;    // the block and the pad the stubs read: with another mod's hook on top they can't be found through a stub
    EmuState* emu;
    void** slot[500];
};
constexpr uint32_t kBookMagic = 0x4B424B52;  // "RKBK"
HookBook* g_book = nullptr;
int g_wrapped = 0;  // the last look: imports another mod has hooked over Kerosene's stub

HookBook* hookBook() {
    if (g_book) return g_book;
    wchar_t name[64];
    swprintf_s(name, L"Local\\Kerosene-input-hooks-%lu", GetCurrentProcessId());
    void* view = nullptr;
    if (HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(HookBook), name)) {
        view = MapViewOfFile(h, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(HookBook));
        if (!view) CloseHandle(h);  // else it stays open until the game ends
    }
    static HookBook own{};  // no such memory to be had: this copy's own
    g_book = view ? static_cast<HookBook*>(view) : &own;
    g_book->magic = kBookMagic;
    return g_book;
}
void bookSlot(void** slot) {
    HookBook* b = hookBook();
    for (uint32_t i = 0; i < b->count && i < std::size(b->slot); ++i)
        if (b->slot[i] == slot) return;
    if (b->count < std::size(b->slot)) b->slot[b->count++] = slot;
}
// slot had a stub, and what's there now is another mod's. Not when it's Windows' own function again (that mod let go, or the
// module was loaded anew): that gets a stub as the first time.
bool wrappedByOther(void** slot, void* cur) {
    const HookBook* b = hookBook();
    bool had = false;
    for (uint32_t i = 0; i < b->count && i < std::size(b->slot); ++i) had = had || b->slot[i] == slot;
    if (!had) return false;
    HMODULE mod = nullptr;
    wchar_t path[MAX_PATH] = L"";
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(cur), &mod) && GetModuleFileNameW(mod, path, MAX_PATH)) {
        const wchar_t* file = wcsrchr(path, L'\\');
        file = file ? file + 1 : path;
        if (_wcsicmp(file, L"user32.dll") == 0 || _wcsnicmp(file, L"xinput", 6) == 0) return false;
    }
    ++g_wrapped;
    return true;
}

// A key stub of `kind` for orig in slot (an import or a vtable entry), or the one already there (an earlier copy's).
bool putKeyStub(void** slot, KeyKind kind, void* orig2 = nullptr) {
    void* cur = *slot;
    if (KeyData* x = keyStubAt(cur)) {
        if (!g_kb) g_kb = x->kb;
        bookSlot(slot), hookBook()->kb = g_kb;
        return true;
    }
    if (wrappedByOther(slot, cur)) {
        KeyBlock* const kb = hookBook()->kb;
        if (!g_kb && readable(kb, sizeof(KeyBlock)) && kb->magic == kKbMagic) g_kb = kb;
        return g_kb != nullptr;
    }
    if (!readable(cur, 1) || !keyBlock()) return false;
    auto* d = static_cast<KeyData*>(VirtualAlloc(nullptr, sizeof(KeyData), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!d) return false;
    d->orig = cur;
    d->kb = g_kb;
    d->now = tickCount64();
    d->magic = kKdMagic;
    d->kind = uint32_t(kind);
    d->orig2 = orig2;
    const KeyTemplate& t = kKeyTemplates[kind];
    void* code = d->now ? makeCode(t.code, t.size, t.imm, t.nimm, d) : nullptr;
    if (!code || !writeSlot(slot, code)) return false;  // the data (and code) stay unused: harmless
    bookSlot(slot), hookBook()->kb = g_kb;
    return true;
}

// GameInput keyboard readings: GetKeyState, then GetKeyCount (which reads the keys through the original GetKeyState).
bool hookReadingKeys(void** vtbl) {
    if (!readable(vtbl + kSlotKeyCount, 2 * sizeof(void*))) return false;
    void* state = vtbl[kSlotKeyState];
    if (KeyData* x = keyStubAt(state)) state = x->orig;  // the original, for GetKeyCount's stub
    if (!putKeyStub(&vtbl[kSlotKeyState], kKeyGiState)) return false;
    return putKeyStub(&vtbl[kSlotKeyCount], kKeyGiCount, state);
}

// The keys the open menu uses (VISE-PORT.md step 5), or every key but the mouse buttons.
void addMenuKeys(BYTE* bits) {
    static const int kKeys[] = {VK_UP,      VK_DOWN,    VK_LEFT,    VK_RIGHT,   VK_RETURN,  VK_BACK,
                                VK_NUMPAD0, VK_NUMPAD2, VK_NUMPAD4, VK_NUMPAD5, VK_NUMPAD6, VK_NUMPAD8,
                                VK_OEM_MINUS,   // - : Back too (0.11.0)
                                VK_OEM_2,    VK_DIVIDE,  VK_OEM_PLUS, VK_ADD};  // / Search All, = Favorites (0.13.0)
    for (int vk : kKeys) bits[vk >> 3] |= BYTE(1 << (vk & 7));
    for (ui::Hotkey h : {ui::Hotkey::Menu, ui::Hotkey::FavoriteRow}) {  // and Add / Remove Favorite's key, wherever it is
        const int k = ui::hotkey(h);
        if (k > 0 && k < 256) bits[k >> 3] |= BYTE(1 << (k & 7));
    }
}
void addAllKeys(BYTE* bits) {
    for (int vk = 0x08; vk < 0xFF; ++vk) bits[vk >> 3] |= BYTE(1 << (vk & 7));
}

// The keys whose press messages are kept from the window (pressWanted): asked for in a frame, published by the next.
BYTE g_pressReq[32];
bool g_pressReqAny = false;
std::atomic<uint8_t> g_pressBits[32];
std::atomic<ULONGLONG> g_pressUntil{0};
void publishPresses() {
    for (int i = 0; i < 32; ++i) g_pressBits[i] = g_pressReq[i];
    g_pressUntil = g_pressReqAny ? GetTickCount64() + 400 : 0;
    std::memset(g_pressReq, 0, sizeof(g_pressReq));
    g_pressReqAny = false;
}

// The keyboard filter is in (some keyboard path of the layer, or of the game, has a stub).
bool keyFilterOn() { return g_keysEnabled && g_kb && (g_keyImports > 0 || g_giKeyTables > 0); }

// Script thread, start of every frame: last frame's requests go into the block (they hold 0.4 s, renewed each frame).
void publishKeys() {
    g_allKeysLast = g_allKeysReq;
    g_allKeysReq = false;
    if (!g_kb) {
        g_keyReqAny = false;
        return;
    }
    if (g_keyReqAny) {
        for (int i = 0; i < 32; ++i) g_kb->bits[i] = g_keyReq[i];
        g_kb->until = GetTickCount64() + 400;
    }
    std::memset(g_keyReq, 0, sizeof(g_keyReq));
    g_keyReqAny = false;
}

// Puts a stub in a gamepad reading vtable's GetGamepadState slot, or takes over the one an earlier copy of Kerosene put
// there.
bool hookReadingTable(void** vtbl) {
    if (!vtbl || !readable(vtbl + kSlotGamepadState, sizeof(void*))) return false;
    void* cur = vtbl[kSlotGamepadState];
    if (StubData* d = stubAt(cur)) {
        d->gUntil = 0;   // an earlier copy's guard (a hot reload): nothing kept until this one guards
        d->gkeep = ~0u;
        d->orUntil = 0;
        if (g_native) d->until = d->zeroUntil = d->zeroRUntil = 0;  // nor its menu's and camera's: the native filter keeps them
        useGiStub(d);
        return true;
    }
    // 0.12.0: an older copy's stub (a hot reload from 0.11.1 or earlier) can't zero the sticks: a new one takes its
    // place, calling what it called (the old one stays in memory, unused).
    if (void* o = stubV1Orig(cur)) cur = o;
    else if (void* o2 = stubV2Orig(cur)) cur = o2;  // 0.13.0: 0.12.x's can't guard a combo: replaced the same way
    else if (void* o4 = stubV4Orig(cur)) cur = o4;
    else if (void* o3 = stubV3Orig(cur)) {           // 0.13.1: 0.13.0's guard never lapses (#258): replaced too,
        static_cast<StubData*>(stubDataOf(cur, kStubV3, sizeof(kStubV3), kStubOldImm, 3))->gkeep = ~0u;  // let go first
        cur = o3;
    }
    if (g_native && !g_driveEnabled && cur == vtbl[kSlotGamepadState]) return true;  // no earlier copy's, and nothing to add
    if (!readable(cur, 1)) return false;
    void* code = nullptr;
    StubData* d = makeStub(cur, &code);
    if (!d) return false;
    if (!writeSlot(&vtbl[kSlotGamepadState], code)) return false;  // the stub stays unused: harmless
    useGiStub(d);
    return true;
}

// The layer's GameInputCreate, as the game imported it (the game image's import of gameinput.dll).
typedef HRESULT(WINAPI* GiCreateFn)(void** out);
typedef HRESULT(WINAPI* GiCurrentFn)(void* self, uint32_t kind, void* device, void** out);
typedef ULONG(WINAPI* GiReleaseFn)(void* self);
typedef bool(WINAPI* GiPadFn)(void* self, uint32_t* out);

GiCreateFn findGameInputCreate(BYTE* base) {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return nullptr;
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    std::snprintf(g_giWhy, sizeof(g_giWhy), "import directory rva 0x%X size 0x%X", unsigned(dir.VirtualAddress),
                  unsigned(dir.Size));
    if (!dir.VirtualAddress || dir.VirtualAddress >= nt->OptionalHeader.SizeOfImage) return nullptr;
    int descriptors = 0;
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name && descriptors < 512;
         ++d, ++descriptors) {
        if (d->Name >= nt->OptionalHeader.SizeOfImage) break;
        if (_stricmp(reinterpret_cast<const char*>(base + d->Name), "gameinput.dll") != 0) continue;
        auto* names = d->OriginalFirstThunk ? reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->OriginalFirstThunk) : nullptr;
        auto* iat = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->FirstThunk);
        for (size_t i = 0; iat[i].u1.Function; ++i) {
            bool match = !names;  // no names: GameInputCreate is gameinput.dll's only export
            if (names) {
                if (IMAGE_SNAP_BY_ORDINAL64(names[i].u1.Ordinal)) {
                    match = IMAGE_ORDINAL64(names[i].u1.Ordinal) == 1;
                } else {
                    const auto* ibn = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names[i].u1.AddressOfData);
                    match = std::strcmp(reinterpret_cast<const char*>(ibn->Name), "GameInputCreate") == 0;
                }
            }
            if (match) return reinterpret_cast<GiCreateFn>(iat[i].u1.Function);
        }
        return nullptr;
    }
    std::snprintf(g_giWhy + std::strlen(g_giWhy), sizeof(g_giWhy) - std::strlen(g_giWhy),
                  "; %d descriptors, none named GameInput.dll", descriptors);
    return nullptr;
}

// Layers may point the game's import directory at its last, empty entry once they have bound the imports (larp and
// its forks do). The entries are still there: find GameInput.dll's by its name, the 20-byte record whose Name field
// (offset 12) holds that name's address (VISE-PORT.md step 5; checked against the game file: entry at rva 0x6791DD4).
GiCreateFn findGameInputCreateByName(BYTE* base) {
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const DWORD imageSize = nt->OptionalHeader.SizeOfImage;
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    static const char kName[] = "GameInput.dll";
    for (WORD si = 0; si < nt->FileHeader.NumberOfSections; ++si) {
        const DWORD ch = sec[si].Characteristics;  // initialized, readable, not code (.rdata and the like)
        if ((ch & IMAGE_SCN_MEM_EXECUTE) || !(ch & IMAGE_SCN_MEM_READ) || sec[si].VirtualAddress >= imageSize) continue;
        BYTE* lo = base + sec[si].VirtualAddress;
        const size_t len = std::min<size_t>(sec[si].Misc.VirtualSize, imageSize - sec[si].VirtualAddress);
        if (!readable(lo, len)) continue;
        for (size_t i = 0; i + sizeof(kName) <= len; ++i) {
            if (lo[i] != 'G' || std::memcmp(lo + i, kName, sizeof(kName)) != 0) continue;  // includes the NUL
            const DWORD nameRva = DWORD(lo + i - base);
            for (size_t j = 12; j + 8 <= len; j += 4) {
                DWORD v;
                std::memcpy(&v, lo + j, 4);
                if (v != nameRva) continue;
                IMAGE_IMPORT_DESCRIPTOR d;
                std::memcpy(&d, lo + j - 12, sizeof(d));
                if (!d.FirstThunk || d.FirstThunk >= imageSize || d.OriginalFirstThunk >= imageSize) continue;
                const auto* iat = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + d.FirstThunk);
                std::snprintf(g_giWhy, sizeof(g_giWhy), "found by name: entry at rva 0x%X, IAT rva 0x%X",
                              unsigned(lo + j - 12 - base), unsigned(d.FirstThunk));
                const uintptr_t fn = uintptr_t(iat[0].u1.Function);
                const uintptr_t b = uintptr_t(base);
                // Bound: an address outside the game image (the layer's code), not an unbound ordinal or name RVA.
                if (fn && (fn < b || fn >= b + imageSize) && !(fn >> 63)) return reinterpret_cast<GiCreateFn>(fn);
                return nullptr;
            }
        }
    }
    std::snprintf(g_giWhy + std::strlen(g_giWhy), sizeof(g_giWhy) - std::strlen(g_giWhy),
                  "; the name GameInput.dll was not found in the image either");
    return nullptr;
}

// The layer's input object, made once through the game's own import. 0: have it; 1: no import; 2: create failed;
// 3: the game isn't found yet; 4: a fault.
int giCreate() {
    auto* base = static_cast<BYTE*>(getGameBase());
    if (!base) return 3;
    GiCreateFn create = findGameInputCreate(base);
    if (!create) create = findGameInputCreateByName(base);
    if (!create) return 1;
    void* input = nullptr;
    if (FAILED(create(&input)) || !input) return 2;
    g_giInput = input;  // kept (never released): asked for readings while the game runs
    return 0;
}
// Asks the input object for a reading of `kind` and puts the stubs in its table. False: the layer has no such reading
// yet (a gamepad reading only once it sees a pad).
bool giHookKind(uint32_t kind) {
    void** ivt = *static_cast<void***>(g_giInput);
    void* reading = nullptr;
    if (FAILED(reinterpret_cast<GiCurrentFn>(ivt[4])(g_giInput, kind, nullptr, &reading)) || !reading) return false;
    void** vtbl = *static_cast<void***>(reading);
    if (kind == kKindKeyboard) {
        if (hookReadingKeys(vtbl)) ++g_giKeyTables;  // the keyboard reading: GetKeyCount, GetKeyState
    } else {
        hookReadingTable(vtbl);  // the gamepad reading: GetGamepadState
    }
    reinterpret_cast<GiReleaseFn>(vtbl[2])(reading);
    return true;
}
int giHook(uint32_t kind) { return giHookKind(kind) ? 1 : 0; }
// An earlier copy's stub in the gamepad reading lets go of all it still keeps from the game. What it adds (the throttle
// and brake) isn't touched, and nothing is put in.
int giLetGo() {
    void** ivt = *static_cast<void***>(g_giInput);
    void* reading = nullptr;
    if (FAILED(reinterpret_cast<GiCurrentFn>(ivt[4])(g_giInput, kKindGamepad, nullptr, &reading)) || !reading) return 0;
    void** vtbl = *static_cast<void***>(reading);
    if (readable(vtbl + kSlotGamepadState, sizeof(void*)))
        if (StubData* d = stubAt(vtbl[kSlotGamepadState])) d->until = d->zeroUntil = d->zeroRUntil = d->zeroTUntil = d->gUntil = d->orUntil = 0;
    reinterpret_cast<GiReleaseFn>(vtbl[2])(reading);
    return 1;
}
// What the layer hands the game for its pads right now (the reading's own GetGamepadState, never Kerosene's stub):
// GameInputGamepadState, buttons then six floats (LT, RT, left stick X Y, right stick X Y). False: the layer has no
// gamepad reading (it sees no pad, and builds none from the keyboard).
bool giLayerPad(uint32_t state[7]) {
    std::memset(state, 0, 7 * sizeof(uint32_t));
    void** ivt = *static_cast<void***>(g_giInput);
    void* reading = nullptr;
    if (FAILED(reinterpret_cast<GiCurrentFn>(ivt[4])(g_giInput, kKindGamepad, nullptr, &reading)) || !reading) return false;
    void** rvt = *static_cast<void***>(reading);
    void* fn = layerFn(rvt[kSlotGamepadState]);
    const bool ok = reinterpret_cast<GiPadFn>(fn)(reading, state);
    reinterpret_cast<GiReleaseFn>(rvt[2])(reading);
    if (!ok) std::memset(state, 0, 7 * sizeof(uint32_t));
    return ok;
}
bool giLayerButtons(uint32_t* buttons) {
    uint32_t state[7];
    const bool ok = giLayerPad(state);
    *buttons = state[0];
    return ok;
}

#ifdef _MSC_VER
int giCreateGuarded() { __try { return giCreate(); } __except (EXCEPTION_EXECUTE_HANDLER) { return 4; } }
int giLetGoGuarded() { __try { return giLetGo(); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
int giHookGuarded(uint32_t kind) { __try { return giHook(kind); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
int giLayerButtonsGuarded(uint32_t* b) { __try { return giLayerButtons(b) ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
int giLayerPadGuarded(uint32_t* st) { __try { return giLayerPad(st) ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
#else
int giCreateGuarded() { return giCreate(); }
int giLetGoGuarded() { return giLetGo(); }
int giHookGuarded(uint32_t kind) { return giHook(kind); }
int giLayerButtonsGuarded(uint32_t* b) { return giLayerButtons(b) ? 1 : 0; }
int giLayerPadGuarded(uint32_t* st) { return giLayerPad(st) ? 1 : 0; }
#endif

void readSettings() {
    if (g_settingsRead) return;
    g_settingsRead = true;
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    g_filterEnabled = ini.geti("pad_game_filter", 1) != 0;
    const int emulation = ini.geti("pad_emulation", 1);
    g_emuEnabled = emulation != 0;
    g_emuForce.store(emulation == 2);
    g_keysEnabled = ini.geti("menu_keys_only", 1) != 0;
    g_pressesEnabled = ini.geti("menu_key_messages", 1) != 0;
    g_driveEnabled = ini.geti("keyboard_driving", 1) != 0;
    g_padInput = ini.geti("pad_input", 1) != 0;
    if (!g_padInput) {
        // 0.14.5 (#341, its CodeRabbit review): and no Xbox pad emulation, as with pad_emulation=0. It needs the HID
        // reader, and its check keeps buttons from the game with the menu open; a pad the layer doesn't read itself
        // needs DS4Windows or Steam Input.
        g_emuEnabled = false;
        util::log("pads: pad_input=0: no pad opens or moves the menu or fires a hotkey, and none of its buttons is kept "
                  "from the game; the menu and every hotkey are keyboard only. No Xbox pad emulation either: a pad the "
                  "layer doesn't read itself needs DS4Windows or Steam Input");
    }
    if (!g_driveEnabled)
        util::log("keyboard: keyboard_driving=0: W and S aren't added as the throttle and brake when the layer leaves them out");
    if (!g_keysEnabled)
        util::log("keyboard: menu_keys_only=0: the whole keyboard is kept from the game while the menu is open (as before 0.10.2)");
    if (!g_filterEnabled)
        util::log("pads: pad_game_filter=0: the game's GameInput isn't filtered (ViceHook still blocks XInput and SDL)");
    if (emulation == 0)  // 0.14.5 (#341): pad_input=0 says its own
        util::log("pads: pad_emulation=0: a pad the layer doesn't read isn't shown to it as an Xbox pad");
    if (g_emuForce.load() && g_padInput)
        util::log("pads: pad_emulation=2: a pad is shown to the layer as an Xbox pad even when the layer's program says it "
                  "reads that kind of pad itself (for a layer whose own reader is switched off in a way Aerosine can't see)");
}

// ---- the native pads: a layer that hands the game its pads itself ----------------------------------------------
// darner's native mode and its like replace the game's pad update (+0x7A4150: a jump, and int3 over the rest of its first
// 19 bytes): they read the pads themselves and write what they read into the game's pad objects, with no GameInput between
// (or one for mods only). The game calls that update once a frame for each pad object, through the objects' table of
// functions. A stub of Kerosene's in its place there lets it run and then takes out of the pad object what the game
// shouldn't get. No code of the game's is changed: one pointer in the table, as for the GameInput stubs.
// GameInput is looked for all the same: for the keyboard, the throttle and brake, and the pad where this can't go in.
// The stub reads a StubData like theirs, so everything that keeps the pad from the game (the open menu, the combo guard,
// the camera modes, the drivetrain) works the same, and lapses the same when Kerosene's frames stop. What is kept is kept
// on every pad object; what the combo guard hands on is only ever a press the stub itself kept back, on the pad object that
// had it: none is made up, whatever Kerosene's own reading of the pads says.
// Like theirs it's in memory of its own, never freed, with no pointer into Kerosene.asi: it stays when Kerosene is unloaded,
// passing through, and the next copy (a hot reload, or one that takes over) carries it on. Source: tests\pads\native_stub.c.
constexpr uint32_t kNatPadUpdate = 0x7A4150, kNatPad = 0x9AB1CE0;  // the update; the first player's pad object
constexpr size_t kNatPatched = 19;           // the bytes of the pad update the layer's jump and its int3s take
constexpr size_t kNatSlot = 2;               // the update's place in the pad objects' table
constexpr ULONGLONG kNatStaleMs = 500;       // no pad object with a pad updated for this long: no pad there
// The game's button numbers as GameInput's bits: LB, RB, Y, B, A, X, View, LS, RS, Menu, then the d-pad's up, right,
// down, left. 0: not a button Kerosene knows, never kept.
constexpr uint32_t kNatBits[16] = {0, 0, 0x400, 0x800, 0x20, 0x8, 0x4, 0x10, 0x2, 0x1000, 0x2000, 0x1, 0x40, 0x200, 0x80, 0x100};
const unsigned char kNatCode[] = {
    0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x48, 0x48, 0x89, 0xCE, 0x48,
    0xB8, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11, 0x48, 0x89, 0x44, 0x24, 0x40, 0x48, 0x8B, 0x7C, 0x24, 0x40, 0x4C,
    0x8D, 0xB7, 0xB8, 0x00, 0x00, 0x00, 0xFF, 0x17, 0x48, 0x8D, 0x9F, 0xB0, 0x05, 0x00, 0x00, 0xB8, 0xB8, 0x00, 0x00, 0x00,
    0x48, 0x8B, 0x0C, 0x07, 0x48, 0x39, 0xF1, 0x74, 0x14, 0x48, 0x85, 0xC9, 0x74, 0x0F, 0x48, 0x05, 0xA8, 0x01, 0x00, 0x00,
    0x3D, 0xB0, 0x05, 0x00, 0x00, 0x75, 0xE5, 0xEB, 0x06, 0x48, 0x01, 0xF8, 0x48, 0x89, 0xC3, 0x8A, 0x86, 0x5C, 0x04, 0x00,
    0x00, 0x3C, 0x01, 0x75, 0x5A, 0xFF, 0x57, 0x10, 0x48, 0x39, 0x33, 0x75, 0x10, 0x48, 0x89, 0xC1, 0x48, 0x2B, 0x4B, 0x08,
    0x48, 0x81, 0xF9, 0x2D, 0x01, 0x00, 0x00, 0x72, 0x12, 0x48, 0x89, 0x33, 0x48, 0xC7, 0x43, 0x20, 0x00, 0x00, 0x00, 0x00,
    0x0F, 0x57, 0xC0, 0x0F, 0x11, 0x43, 0x10, 0x48, 0x89, 0x43, 0x08, 0x8B, 0x6E, 0x30, 0x31, 0xC9, 0x45, 0x31, 0xFF, 0x8D,
    0x51, 0x02, 0x0F, 0xB6, 0xD2, 0x0F, 0xA3, 0xD5, 0x73, 0x05, 0x44, 0x0B, 0x7C, 0x8F, 0x7C, 0x48, 0xFF, 0xC1, 0x48, 0x83,
    0xF9, 0x0E, 0x75, 0xE7, 0x45, 0x85, 0xFF, 0x74, 0x1C, 0x48, 0x89, 0x77, 0x68, 0xEB, 0x1F, 0x48, 0x39, 0x33, 0x0F, 0x85,
    0x87, 0x03, 0x00, 0x00, 0x48, 0xC7, 0x43, 0x08, 0x00, 0x00, 0x00, 0x00, 0xE9, 0x7A, 0x03, 0x00, 0x00, 0x48, 0x8B, 0x4F,
    0x68, 0x48, 0x85, 0xC9, 0x74, 0xDB, 0x48, 0x8B, 0x4F, 0x68, 0x48, 0x39, 0xF1, 0x75, 0x08, 0x44, 0x89, 0x7F, 0x70, 0x48,
    0x89, 0x47, 0x60, 0x48, 0x8B, 0x4F, 0x08, 0x41, 0xB8, 0xFF, 0xFF, 0xFF, 0xFF, 0xBA, 0xFF, 0xFF, 0xFF, 0xFF, 0x48, 0x39,
    0xC8, 0x73, 0x03, 0x8B, 0x57, 0x18, 0x89, 0x54, 0x24, 0x2C, 0x48, 0x8B, 0x4F, 0x50, 0x31, 0xD2, 0xC7, 0x44, 0x24, 0x20,
    0x00, 0x00, 0x00, 0x00, 0x41, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x48, 0x39, 0xC8, 0x73, 0x2E, 0x44, 0x8B, 0x47, 0x40, 0x8B,
    0x4B, 0x10, 0x44, 0x09, 0xF9, 0x44, 0x8B, 0x97, 0xB4, 0x00, 0x00, 0x00, 0x41, 0x21, 0xCA, 0x48, 0x8B, 0x4F, 0x48, 0x48,
    0x39, 0xC8, 0x73, 0x09, 0x8B, 0x4F, 0x44, 0x89, 0x4C, 0x24, 0x20, 0xEB, 0x08, 0xC7, 0x44, 0x24, 0x20, 0x00, 0x00, 0x00,
    0x00, 0x44, 0x89, 0x44, 0x24, 0x28, 0x41, 0xB8, 0x33, 0x33, 0x33, 0x33, 0x45, 0x31, 0xC9, 0x49, 0x83, 0xF9, 0x03, 0x0F,
    0x87, 0x81, 0x00, 0x00, 0x00, 0x44, 0x89, 0xD1, 0xD1, 0xE9, 0x81, 0xE1, 0x55, 0x55, 0x55, 0x55, 0x45, 0x89, 0xD3, 0x41,
    0x29, 0xCB, 0x44, 0x89, 0xD9, 0x44, 0x21, 0xC1, 0x41, 0xC1, 0xEB, 0x02, 0x45, 0x21, 0xC3, 0x41, 0x01, 0xCB, 0x44, 0x89,
    0xD9, 0xC1, 0xE9, 0x04, 0x44, 0x01, 0xD9, 0x81, 0xE1, 0x0F, 0x0F, 0x0F, 0x0F, 0x69, 0xC9, 0x01, 0x01, 0x01, 0x01, 0xC1,
    0xE9, 0x18, 0x83, 0xF9, 0x01, 0x77, 0x43, 0x49, 0x39, 0xDE, 0x74, 0x2F, 0x48, 0x89, 0xC1, 0x49, 0x2B, 0x4E, 0x08, 0x48,
    0x81, 0xF9, 0x2C, 0x01, 0x00, 0x00, 0x77, 0x1F, 0x8B, 0x8F, 0xB4, 0x00, 0x00, 0x00, 0x41, 0x23, 0x4E, 0x10, 0x44, 0x8B,
    0x9F, 0xB4, 0x00, 0x00, 0x00, 0x45, 0x23, 0x5E, 0x10, 0x41, 0xFF, 0xCB, 0x44, 0x85, 0xD9, 0x44, 0x0F, 0x45, 0xD2, 0x49,
    0xFF, 0xC1, 0x49, 0x81, 0xC6, 0xA8, 0x01, 0x00, 0x00, 0xE9, 0x75, 0xFF, 0xFF, 0xFF, 0x89, 0x6C, 0x24, 0x34, 0x48, 0x89,
    0x74, 0x24, 0x38, 0x8B, 0x6B, 0x24, 0x44, 0x09, 0xD5, 0x89, 0x6B, 0x24, 0x41, 0xF7, 0xD2, 0x44, 0x23, 0x53, 0x18, 0x44,
    0x89, 0x53, 0x18, 0x89, 0x6C, 0x24, 0x24, 0xF7, 0xD5, 0x23, 0x6C, 0x24, 0x20, 0x45, 0x89, 0xFC, 0x41, 0xF7, 0xD4, 0x44,
    0x8B, 0x73, 0x20, 0x44, 0x8B, 0x4B, 0x10, 0x44, 0x8B, 0x6B, 0x1C, 0x45, 0x21, 0xCC, 0x41, 0xF7, 0xD1, 0x44, 0x89, 0x7C,
    0x24, 0x30, 0x45, 0x21, 0xF9, 0x45, 0x31, 0xDB, 0x45, 0x31, 0xC0, 0x42, 0x8B, 0x54, 0x9F, 0x7C, 0x89, 0xD6, 0xF7, 0xD6,
    0x41, 0x85, 0xD1, 0x74, 0x16, 0x4A, 0x89, 0x44, 0xDB, 0x38, 0x21, 0x73, 0x14, 0x41, 0x21, 0xF2, 0x44, 0x89, 0x53, 0x18,
    0x41, 0x21, 0xF5, 0x44, 0x89, 0x6B, 0x1C, 0x41, 0x85, 0xD6, 0x74, 0x1C, 0x4A, 0x3B, 0x84, 0xDB, 0x38, 0x01, 0x00, 0x00,
    0x73, 0x08, 0x89, 0xD1, 0x23, 0x4C, 0x24, 0x20, 0x75, 0x0A, 0x41, 0x21, 0xF6, 0x44, 0x89, 0x73, 0x20, 0x41, 0x09, 0xD0,
    0x41, 0x85, 0xD4, 0x74, 0x4E, 0x4A, 0x89, 0x84, 0xDB, 0xB8, 0x00, 0x00, 0x00, 0x8B, 0x4B, 0x14, 0x44, 0x8B, 0x7C, 0x24,
    0x24, 0x41, 0x09, 0xCF, 0x41, 0x85, 0xD7, 0x74, 0x23, 0x85, 0xEA, 0x74, 0x26, 0x4E, 0x8B, 0x7C, 0xDB, 0x38, 0x49, 0x83,
    0xC7, 0x3C, 0x4C, 0x39, 0xF8, 0x73, 0x18, 0x41, 0x09, 0xD6, 0x44, 0x89, 0x73, 0x20, 0x4E, 0x89, 0xBC, 0xDB, 0x38, 0x01,
    0x00, 0x00, 0xEB, 0x07, 0x41, 0x09, 0xD5, 0x44, 0x89, 0x6B, 0x1C, 0x21, 0xF1, 0x89, 0x4B, 0x14, 0x41, 0x21, 0xF2, 0x44,
    0x89, 0x53, 0x18, 0x41, 0x85, 0xD5, 0x74, 0x5D, 0x4A, 0x8B, 0x8C, 0xDB, 0xB8, 0x00, 0x00, 0x00, 0x49, 0x89, 0xC7, 0x49,
    0x29, 0xCF, 0x49, 0x81, 0xFF, 0x2D, 0x01, 0x00, 0x00, 0x72, 0x09, 0x41, 0x21, 0xF5, 0x44, 0x89, 0x6B, 0x1C, 0xEB, 0x3D,
    0x45, 0x89, 0xF7, 0x45, 0x09, 0xC7, 0x41, 0xF7, 0xD7, 0x41, 0x21, 0xEF, 0x41, 0x85, 0xD7, 0x74, 0x2C, 0x4A, 0x2B, 0x4C,
    0xDB, 0x38, 0x48, 0x83, 0xF9, 0x3D, 0x41, 0xBF, 0x3C, 0x00, 0x00, 0x00, 0x49, 0x0F, 0x42, 0xCF, 0x41, 0x21, 0xF5, 0x44,
    0x89, 0x6B, 0x1C, 0x41, 0x09, 0xD6, 0x44, 0x89, 0x73, 0x20, 0x48, 0x01, 0xC1, 0x4A, 0x89, 0x8C, 0xDB, 0x38, 0x01, 0x00,
    0x00, 0x49, 0xFF, 0xC3, 0x49, 0x83, 0xFB, 0x0E, 0x0F, 0x85, 0xF9, 0xFE, 0xFF, 0xFF, 0x44, 0x8B, 0x4C, 0x24, 0x30, 0x44,
    0x89, 0x4B, 0x10, 0x8B, 0x4C, 0x24, 0x24, 0x44, 0x21, 0xC9, 0x89, 0x4B, 0x24, 0x45, 0x09, 0xF0, 0x41, 0xF7, 0xD0, 0x44,
    0x21, 0xC5, 0x89, 0xEA, 0x44, 0x21, 0xCA, 0x44, 0x09, 0xD2, 0x89, 0x53, 0x18, 0x44, 0x8B, 0x54, 0x24, 0x28, 0x44, 0x89,
    0xD1, 0x44, 0x8B, 0x44, 0x24, 0x2C, 0x44, 0x21, 0xC1, 0x09, 0xD1, 0x44, 0x21, 0xC9, 0x09, 0x4B, 0x14, 0x44, 0x09, 0xD2,
    0x44, 0x21, 0xC2, 0x09, 0xEA, 0x44, 0x21, 0xCA, 0x44, 0x09, 0xF2, 0x44, 0x8B, 0x7C, 0x24, 0x34, 0x45, 0x89, 0xF8, 0x41,
    0xF7, 0xD0, 0x45, 0x31, 0xD2, 0x41, 0xBB, 0x00, 0x00, 0x80, 0x3F, 0x45, 0x89, 0xF9, 0x4C, 0x8B, 0x74, 0x24, 0x38, 0x42,
    0x8B, 0x74, 0x97, 0x7C, 0x49, 0x8D, 0x4A, 0x02, 0xBB, 0x01, 0x00, 0x00, 0x00, 0xD3, 0xE3, 0x85, 0xF6, 0x74, 0x20, 0x85,
    0xD6, 0x40, 0x0F, 0x94, 0xC5, 0x41, 0x0F, 0xA3, 0xC8, 0x40, 0x80, 0xDD, 0x00, 0x74, 0x10, 0x21, 0xD6, 0x41, 0x31, 0xD9,
    0x85, 0xF6, 0x41, 0x0F, 0x45, 0xF3, 0x43, 0x89, 0x74, 0x96, 0x50, 0x49, 0xFF, 0xC2, 0x49, 0x83, 0xFA, 0x0E, 0x75, 0xC3,
    0x45, 0x39, 0xF9, 0x74, 0x0B, 0x45, 0x89, 0x4E, 0x30, 0x45, 0x89, 0x8E, 0xA8, 0x04, 0x00, 0x00, 0x48, 0x8B, 0x4F, 0x30,
    0x48, 0x39, 0xC8, 0x73, 0x20, 0x41, 0xC7, 0x46, 0x3C, 0x00, 0x00, 0x00, 0x00, 0x41, 0xC7, 0x46, 0x38, 0x00, 0x00, 0x00,
    0x00, 0x41, 0xC7, 0x46, 0x4C, 0x00, 0x00, 0x00, 0x00, 0x41, 0xC7, 0x46, 0x48, 0x00, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x4F,
    0x38, 0x48, 0x39, 0xC8, 0x73, 0x10, 0x41, 0xC7, 0x46, 0x44, 0x00, 0x00, 0x00, 0x00, 0x41, 0xC7, 0x46, 0x40, 0x00, 0x00,
    0x00, 0x00, 0x48, 0x8B, 0x4F, 0x58, 0x48, 0x39, 0xC8, 0x73, 0x10, 0x41, 0xC7, 0x46, 0x4C, 0x00, 0x00, 0x00, 0x00, 0x41,
    0xC7, 0x46, 0x48, 0x00, 0x00, 0x00, 0x00, 0x48, 0x83, 0xC4, 0x48, 0x5B, 0x5D, 0x5F, 0x5E, 0x41, 0x5C, 0x41, 0x5D, 0x41,
    0x5E, 0x41, 0x5F, 0xC3};
const size_t kNatImm = 21;  // where its data block's address goes
struct NatData {
    StubData d;                      // what keeps buttons, triggers and sticks from the game, as for the GameInput stub
    volatile ULONGLONG seenAt;       // +96  when a pad object with a pad was last updated
    void* volatile active;           // +104 the pad object any button was last down on
    volatile uint32_t seen;          // +112 its buttons, before the filter (GameInput's bits)
    uint32_t bits[16];               // +116 kNatBits
    volatile uint32_t combo;         // +180 the buttons down as a combo right now (guardPad's used), while d.gUntil
    struct {
        void* pad;
        ULONGLONG at;
        uint32_t was, given, passed, owed, late, used;
        ULONGLONG from[16], letGo[16], over[16];
    } pads[4];                       // +184 the stub's own notes of each pad object's presses (native_stub.c)
};
static_assert(sizeof(StubData) == 96 && offsetof(NatData, seenAt) == 96 && offsetof(NatData, active) == 104 &&
                  offsetof(NatData, seen) == 112 && offsetof(NatData, bits) == 116 &&
                  offsetof(NatData, combo) == 180 && offsetof(NatData, pads) == 184 && sizeof(NatData) == 1880,
              "the stub reads these offsets");
NatData* g_natData = nullptr;                // the stub's, never freed
bool g_nativeLooked = false;                 // settled: such a layer's pads are filtered, or can't be, or it isn't one
ULONGLONG g_nativeNext = 0;                  // when to look again until then
bool g_nativeWait = false;                   // such a layer, but the game hasn't made its pad objects yet: no other pad filter goes in
bool g_native = false;                       // the filter is in

// Has the layer put its own function in the place of the game's pad update? Only then is anything here changed.
bool nativeLayer(const BYTE* base) {
    if (!readable(base, 0x400)) return false;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0x40 || dos->e_lfanew > 0x300) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->FileHeader.TimeDateStamp != KEROSENE_GAME_BUILD) return false;
    const BYTE* at = base + kNatPadUpdate;
    if (!readable(at, kNatPatched) || at[0] != 0xE9) return false;
    for (size_t i = 5; i < kNatPatched; ++i)
        if (at[i] != 0xCC) return false;
    return true;
}

// The data of a stub like this one (an earlier copy's), or null.
NatData* nativeStubAt(void* code) {
    auto* n = static_cast<NatData*>(stubDataOf(code, kNatCode, sizeof(kNatCode), &kNatImm, 1));
    return n && readable(n, sizeof(NatData)) && n->d.magic == kMagic ? n : nullptr;
}

// What an earlier copy of Kerosene filters before the layer writes the pad objects (the GameInput reading, darner's own pad
// reader) lets go, so the native filter gets the pad whole from its first update. giInstall and hidTick look once more after
// it's in: a pad the layer hasn't got yet has no reading here.
void hidLetGo();
void letGoEarlier() {
    if (!g_giInput && !g_giUnreachable) giCreateGuarded();  // giInstall says what came of it
    if (g_giInput) giLetGoGuarded();
    hidLetGo();
}

// Script thread, until it's true: settled, whether the filter went in (g_native) or not. False: to be looked at again.
bool nativeInstall() {
    auto* base = static_cast<BYTE*>(getGameBase());
    if (!base) return false;
    // Not one, once the layer is known to be done: the filters for the other layers can be in from then on.
    if (!g_nativeWait && (g_giInput || g_giUnreachable)) return true;
    g_nativeWait = false;
    if (!nativeLayer(base)) return false;
    void** table = readable(base + kNatPad, sizeof(void*)) ? *reinterpret_cast<void***>(base + kNatPad) : nullptr;
    void** slot = table && readable(table + kNatSlot, sizeof(void*)) ? table + kNatSlot : nullptr;
    void* const cur = slot ? *slot : nullptr;
    if (!cur) return g_nativeWait = true, false;  // no pad reaches the game before it has made them
    NatData* n = nativeStubAt(cur);
    if (n) {
        letGoEarlier();
        util::log("pads: this layer hands the game its pads itself: the filter an earlier copy of Aerosine put there goes on");
    } else {
        if (cur != base + kNatPadUpdate) {
            util::log("pads: this layer hands the game its pads itself, and the game's pad update isn't in its table where "
                      "1.0.2.1 has it (another mod's?): pad combos reach the game too");
            return true;
        }
        n = static_cast<NatData*>(VirtualAlloc(nullptr, sizeof(NatData), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!n) return true;
        n->d.orig = cur;
        n->d.now = tickCount64();
        n->d.keep = ~kGiNav;
        n->d.until = g_lastKeep + 400;  // the menu closed just now: keepFromGame's, as if this had been there
        if (g_camKeepAt) {  // and keepCameraPad's
            n->d.keep = 0;
            n->d.until = n->d.zeroUntil = g_camKeepAt + 400;
            if (g_camEmuRight.load()) n->d.zeroRUntil = g_camKeepAt + 400;
        }
        n->d.gkeep = ~0u;
        n->d.magic = kMagic;
        std::memcpy(n->bits, kNatBits, sizeof(kNatBits));
        void* code = n->d.now ? makeCode(kNatCode, sizeof(kNatCode), &kNatImm, 1, n) : nullptr;
        if (code) letGoEarlier();
        if (!code || !writeSlot(slot, code, cur)) {
            if (code && *slot != cur) return g_nativeWait = true, nativeInstall();  // another copy was first: its filter goes on
            util::log("pads: this layer hands the game its pads itself, and its pad update couldn't be filtered: pad combos "
                      "reach the game too");
            return true;
        }
        util::log("pads: this layer hands the game its pads itself: the d-pad, A and B are kept from the game while the menu "
                  "is open, and pad combos too, after the pad update (+0x%X, in the table at +0x%llX)", unsigned(kNatPadUpdate),
                  static_cast<unsigned long long>(reinterpret_cast<BYTE*>(slot) - base));
    }
    g_natData = n;
    g_native = true;
    useStub(&n->d);
    return true;
}
// Script thread, every frame: looked for every 3 s until it's settled, and every frame while only the pad objects are missing.
void nativeTick() {
    if (g_nativeLooked || !g_filterEnabled || !g_padInput) return;
    const ULONGLONG now = GetTickCount64();
    if (now < g_nativeNext && !g_nativeWait) return;
    g_nativeNext = now + 3000;
    g_nativeLooked = nativeInstall();
}

// Script thread, every frame: the layer's input object (once a pad is there, or at once for the keyboard filter), then
// the filters in its readings, every 3 s until the layer has the reading to hand out (a gamepad reading only once it
// sees a pad).
void giInstall() {
    if (g_giUnreachable || (!g_padSeen && !g_keysEnabled && !g_driveEnabled)) return;
    const ULONGLONG now = GetTickCount64();
    if (now < g_giNext) return;
    g_giNext = now + 3000;
    if (!g_giInput) {
        const int r = giCreateGuarded();
        if (r == 3) return;  // the game isn't there yet
        if (r != 0) {
            g_giUnreachable = true;
            if (g_native || g_nativeWait) {
                util::log("pads: no GameInput in the game (%s): not needed for the pad here",
                          r == 1 ? "no gameinput.dll import" : r == 2 ? "GameInputCreate failed" : "a fault");
                return;
            }
            util::log("pads: the game's GameInput couldn't be reached (%s; %s): the d-pad of a pad the layer reads from HID "
                      "may also move the game while the menu is open, and a pad the layer doesn't read isn't emulated",
                      r == 1 ? "no gameinput.dll import" : r == 2 ? "GameInputCreate failed" : "a fault",
                      g_giWhy[0] ? g_giWhy : "no detail");
            return;
        }
    }
    if (g_keysEnabled && !g_giKeysDone) {
        const int r = giHookGuarded(kKindKeyboard);
        if (r != 0) {
            g_giKeysDone = true;
            if (r > 0 && g_giKeyTables > 0)
                util::log("keyboard: the game's own keyboard input (GameInput) leaves out the keys Aerosine keeps from it");
            else if (r < 0)
                util::log("keyboard: a fault while filtering the game's GameInput keyboard: left alone");
        }
    }
    // The gamepad reading: the menu's filter (once a pad is seen) and the keyboard's throttle and brake (at once: a
    // layer builds its stand-in pad from the keyboard with no pad there). One stub does both.
    // With the native filter in, that one keeps the pad from the game (one is enough, and it's the last before the game):
    // the stub here only adds the throttle and brake then, where the layer hands the game what GameInput gives; without
    // those, it's only looked for one an earlier copy put there, to let go what that still keeps.
    if (!g_giPadDone && !g_nativeWait && (g_native || (g_filterEnabled && g_padSeen) || g_driveEnabled)) {
        const int r = giHookGuarded(kKindGamepad);
        if (r != 0) {
            g_giPadDone = true;
            if (r > 0 && g_native && g_driveEnabled && !g_addStubs.empty())
                util::log("pads: the game's own pad input (GameInput): %zu reading table(s) hooked, only for W and S as the "
                          "throttle and brake in the driver's seat when the layer leaves them out; nothing is kept from the "
                          "game there", g_addStubs.size());
            else if (r > 0 && !g_native && !g_stubs.empty())
                util::log("pads: the game's own pad input (GameInput): %zu reading table(s) hooked%s%s", g_stubs.size(),
                          g_filterEnabled ? "; keeps the d-pad, A and B from the game while the menu is open, for every pad "
                                            "and every way the layer reads it" : "",
                          g_driveEnabled ? "; W and S as the throttle and brake in the driver's seat when the layer leaves "
                                           "them out" : "");
            else if (r < 0)
                util::log("pads: a fault while filtering the game's GameInput: left alone");
        }
    }
}

// ---- the layer: an Xbox pad for a pad it doesn't read itself ----------------------------------------------------
// Some layers read pads only through XInput, which only knows Xbox pads: VIctory and Ocean Drive (PlayStation pads
// need DS4Windows there, tested 2026-12-06), and larp (CNF) or GIMZZY's build without SDL3.dll. A PlayStation or
// Switch pad does nothing in the game there unless DS4Windows or Steam Input shows it as one.
// Kerosene already reads those pads (above), so it can answer the layer's XInput calls with that pad itself, in an
// empty slot, inside the game's process: no driver, nothing to install. Like the GameInput filter, through stubs in
// memory of their own (never freed, no pointer into Kerosene.asi) put in the layer's import table:
//   XInputGetState / XInputGetStateEx (ordinal 100)  the original first; only if it says "not connected", for the
//                                     emulated slot, while the pad is fresh: the pad's state (d-pad, A, B left out while
//                                     the menu is open)
//   XInputGetCapabilities            the same, with an Xbox pad's capabilities
//   XInputSetState                   rumble for the emulated slot is accepted (not passed to the pad yet)
// The pad's state is written by Kerosene's reader thread into one block all of them read (EmuState); it stays fresh
// while the reader runs, so the pad goes away by itself within a second if Kerosene goes (and comes back with the next
// copy after a hot reload: the stubs and the block are found again and shared).
// When: only for a kind of pad the layer doesn't read itself (emulable), decided three ways (0.11.0; up to 0.10.2 only
// the third, which a layer holding its input back can fool: LarpCity hands the game an idle pad while it prewarms its
// pipelines or its F10 menu is open, so a DualSense it reads could look unread and be emulated too; LarpCity then took
// Kerosene's copy over its own reading, and its mouse camera went to the right stick until pad_emulation=0, as reported
// on LarpCity v1.3.1-amd-rc.4 with 0.10.2):
//   1. the layer's program (layerLook): with SDL3.dll in the process the layer reads PlayStation and Switch Pro pads
//      through SDL; a program with larp's PlayStation reader (LarpCity, larp-amd, MiniXS, Vodka, larp-dilih, darner,
//      VIctory-NVIDIA's forks: "PlayStation pad connected") or foxhound's ("a Sony pad on raw HID", and Ocean Drive's
//      if it kept foxhound's) reads DualShock 4 and DualSense pads itself, and one with darner's generic reader
//      ("generic pad disconnected") Switch Pro pads, unless the layer's own switch turns that reader off
//      (LARP_DUALSENSE, DARNER_DUALSENSE, VICTORY_DUALSENSE, VICTORY_HID_PADS, DARNER_GENERIC_PADS,
//      VICTORY_GENERIC_PADS = 0; darner's from darner-settings.txt too). Those kinds are never emulated;
//   2. with the menu open (probeNative): ViceHook keeps the d-pad, A and B of XInput and SDL pads from the layer and
//      the emulated pad leaves them out, so a press of them on a HID pad that still reaches the game came from the
//      layer's own HID reading. Twice, and that kind is the layer's for the run: an emulated pad of that kind stops;
//   3. with the menu closed, the game in front and a pad button held, Kerosene asks the layer's GameInput what the game
//      gets: shown, the layer has that kind of pad; none of it over 45 frames, 3 separate presses and 2 seconds, and the
//      pad is emulated.
// Never while an XInput pad (a real Xbox pad, DS4Windows, Steam Input) is connected: it stops at once if one turns up;
// and never beside a pad the layer reads itself (the emulated pad is away while one is connected: larp's forks and
// foxhound would drop their own reading for it). settings.ini: pad_emulation=0 turns it off, pad_emulation=2 skips 1
// and 2 (a reader switched off where Kerosene can't see it, as darner's F1 folder moved elsewhere).
const unsigned char kXiState[] = {
    0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x89, 0xCE, 0x48, 0x89, 0xD7, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x41, 0xFF, 0x12, 0x89, 0xC3, 0x81, 0xFB, 0x8F, 0x04, 0x00, 0x00, 0x75, 0x50, 0x48, 0x85, 0xFF, 0x74, 0x4B,
    0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x41, 0x3B, 0x33, 0x75, 0x38, 0x41,
    0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x49, 0x3B, 0x43,
    0x08, 0x73, 0x20, 0x49, 0x8B, 0x4B, 0x10, 0x49, 0x8B, 0x53, 0x18, 0x48, 0x89, 0x0F, 0x48, 0x89, 0x57, 0x08, 0x49, 0x3B,
    0x43, 0x20, 0x73, 0x09, 0x66, 0x41, 0x8B, 0x4B, 0x28, 0x66, 0x21, 0x4F, 0x04, 0x31, 0xDB, 0x89, 0xD8, 0x48, 0x83, 0xC4,
    0x20, 0x5B, 0x5F, 0x5E, 0xC3};
const unsigned char kXiCaps[] = {
    0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x89, 0xCE, 0x4C, 0x89, 0xC7, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x41, 0xFF, 0x12, 0x89, 0xC3, 0x81, 0xFB, 0x8F, 0x04, 0x00, 0x00, 0x75, 0x48, 0x48, 0x85, 0xFF, 0x74, 0x43,
    0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x41, 0x3B, 0x33, 0x75, 0x30, 0x41,
    0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x49, 0x3B, 0x43,
    0x08, 0x73, 0x18, 0x49, 0x8B, 0x4B, 0x30, 0x48, 0x89, 0x0F, 0x49, 0x8B, 0x4B, 0x38, 0x48, 0x89, 0x4F, 0x08, 0x41, 0x8B,
    0x4B, 0x40, 0x89, 0x4F, 0x10, 0x31, 0xDB, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0x5F, 0x5E, 0xC3};
const unsigned char kXiHere[] = {
    0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x89, 0xCE, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41, 0xFF,
    0x12, 0x89, 0xC3, 0x81, 0xFB, 0x8F, 0x04, 0x00, 0x00, 0x75, 0x2D, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x41, 0x3B, 0x33, 0x75, 0x1A, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x4D, 0x8B, 0x5A, 0x08, 0x49, 0x3B, 0x43, 0x08, 0x73, 0x02, 0x31, 0xDB, 0x89, 0xD8, 0x48, 0x83,
    0xC4, 0x28, 0x5B, 0x5E, 0xC3};
const size_t kXiImm[3] = {14, 42, 65};      // kXiState and kXiCaps
const size_t kXiHereImm[3] = {10, 33, 56};  // kXiHere
constexpr uint32_t kNoSlot = 0xFFFFFFFFu;
constexpr uint32_t kEmuMagic = 0x55454B52;  // "RKEU"
constexpr uint32_t kXiMagic = 0x58494B52;   // "RKIX"
constexpr WORD kXiNav = 0x0001 | 0x0002 | 0x0004 | 0x0008 | 0x1000 | 0x2000;  // d-pad, A, B
struct EmuState {
    volatile uint32_t slot;       // +0  the XInput slot the pad answers in, kNoSlot: none
    uint32_t magic;               // +4
    volatile ULONGLONG fresh;     // +8  the pad is there while GetTickCount64() is below this
    volatile ULONGLONG state[2];  // +16 its XINPUT_STATE: packet number, then the XINPUT_GAMEPAD
    volatile ULONGLONG block;     // +32 the menu is open: d-pad, A and B left out while below this
    uint16_t keep;                // +40
    uint16_t unused0;
    uint32_t unused1;
    BYTE caps[20];                // +48 its XINPUT_CAPABILITIES
};
static_assert(offsetof(EmuState, fresh) == 8 && offsetof(EmuState, state) == 16 && offsetof(EmuState, block) == 32 &&
                  offsetof(EmuState, keep) == 40 && offsetof(EmuState, caps) == 48, "the stubs read these offsets");
struct XiData {
    void* orig;       // +0  what the import pointed at
    EmuState* emu;    // +8
    void* now;        // +16 GetTickCount64
    uint32_t magic;   // +24
    uint32_t kind;    // +28 0 state, 1 capabilities, 2 set state
};
static_assert(offsetof(XiData, emu) == 8 && offsetof(XiData, now) == 16, "the stubs read these offsets");

enum EmuMode { kEmuUndecided, kEmuOn, kEmuOff };  // a kind the layer reads itself: g_layerOwn, g_layerSeen
EmuState* g_emu = nullptr;          // made once (or found in an earlier copy's stub); never freed
EmuMode g_emuMode = kEmuUndecided;  // script thread
int g_emuHits = 0, g_emuMisses = 0;
int g_emuPresses = 0;               // separate presses among the misses
ULONGLONG g_emuMissFrom = 0;        // the first miss
WORD g_emuPrevButtons = 0;
int g_xiPatched = 0;                // import slots with a stub (this copy's or found)
ULONGLONG g_xiNextScan = 0;
int g_xiScans = 0;
std::atomic<bool> g_xinputPad{false};   // the reader thread saw a pad through XInput (real, DS4Windows, Steam)
std::atomic<void*> g_xinputRaw{nullptr};  // XInputGetState as the xinput DLL exports it (not a stub of ours)
WORD g_hidButtons = 0;                  // script thread: this frame's buttons of the HID pads that may be emulated
Kind g_hidKind = kOther;                // and the pad's kind

XiData* xiStubAt(void* code) {
    void* d = stubDataOf(code, kXiState, sizeof(kXiState), kXiImm, 3);
    if (!d) d = stubDataOf(code, kXiCaps, sizeof(kXiCaps), kXiImm, 3);
    if (!d) d = stubDataOf(code, kXiHere, sizeof(kXiHere), kXiHereImm, 3);
    auto* x = static_cast<XiData*>(d);
    return x && readable(x, sizeof(XiData)) && x->magic == kXiMagic && readable(x->emu, sizeof(EmuState)) &&
                   x->emu->magic == kEmuMagic
               ? x
               : nullptr;
}

EmuState* emuState() {
    if (g_emu) return g_emu;
    auto* e = static_cast<EmuState*>(VirtualAlloc(nullptr, sizeof(EmuState), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!e) return nullptr;
    e->slot = kNoSlot;
    e->magic = kEmuMagic;
    e->keep = WORD(~kXiNav);
    // XINPUT_CAPABILITIES: a wired Xbox gamepad (type 1, subtype 1), every button and axis, no rumble motors reported.
    const BYTE caps[20] = {1, 1, 0, 0, 0xFF, 0xF3, 0xFF, 0xFF, 0xC0, 0xFF, 0xC0, 0xFF, 0xC0, 0xFF, 0xC0, 0xFF, 0, 0, 0, 0};
    std::memcpy(e->caps, caps, sizeof(caps));
    g_emu = e;
    return e;
}

// One import slot of a module: our stub there (or a stub found there, adopted). kind: 0 state, 1 caps, 2 set state.
bool patchImport(void** slot, int kind) {
    void* cur = *slot;
    if (XiData* x = xiStubAt(cur)) {
        if (!g_emu) g_emu = x->emu;  // an earlier copy's: share its pad block
        bookSlot(slot), hookBook()->emu = g_emu;
        return true;
    }
    if (wrappedByOther(slot, cur)) {  // 0.15.5 (#564)
        EmuState* const emu = hookBook()->emu;
        if (!g_emu && readable(emu, sizeof(EmuState)) && emu->magic == kEmuMagic) g_emu = emu;
        return g_emu != nullptr;
    }
    if (!readable(cur, 1) || !emuState()) return false;
    auto* d = static_cast<XiData*>(VirtualAlloc(nullptr, sizeof(XiData), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!d) return false;
    d->orig = cur;
    d->emu = g_emu;
    d->now = tickCount64();
    d->magic = kXiMagic;
    d->kind = uint32_t(kind);
    void* code = kind == 2 ? makeCode(kXiHere, sizeof(kXiHere), kXiHereImm, 3, d)
                           : makeCode(kind == 1 ? kXiCaps : kXiState, kind == 1 ? sizeof(kXiCaps) : sizeof(kXiState), kXiImm,
                                      3, d);
    if (!code || !d->now || !writeSlot(slot, code)) return false;  // the data (and any code) stay unused: harmless
    bookSlot(slot), hookBook()->emu = g_emu;
    return true;
}

bool startsWithI(const char* s, const char* prefix) {
    for (; *prefix; ++s, ++prefix)
        if (tolower(static_cast<unsigned char>(*s)) != tolower(static_cast<unsigned char>(*prefix))) return false;
    return true;
}

// The XInput and keyboard imports of one module get their stubs: how many of each there are now.
void patchModuleImports(HMODULE mod, int* xi, int* keys) {
    auto* base = reinterpret_cast<BYTE*>(mod);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return;
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    const DWORD size = nt->OptionalHeader.SizeOfImage;
    if (!dir.VirtualAddress || dir.VirtualAddress >= size) return;
    int descriptors = 0;
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name && d->Name < size && descriptors < 512;
         ++d, ++descriptors) {
        const bool xinputDll = startsWithI(reinterpret_cast<const char*>(base + d->Name), "xinput");
        if (!d->FirstThunk || d->FirstThunk >= size) continue;
        auto* names = d->OriginalFirstThunk && d->OriginalFirstThunk < size
                          ? reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->OriginalFirstThunk)
                          : nullptr;
        if (!names) continue;  // bound without names: nothing to go by
        auto* iat = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->FirstThunk);
        for (size_t i = 0; iat[i].u1.Function && i < 4096; ++i) {
            void** slot = reinterpret_cast<void**>(&iat[i].u1.Function);
            if (IMAGE_SNAP_BY_ORDINAL64(names[i].u1.Ordinal)) {
                if (!xinputDll || !g_emuEnabled) continue;
                const auto ord = IMAGE_ORDINAL64(names[i].u1.Ordinal);
                const int kind = ord == 2 || ord == 100 ? 0 : ord == 4 ? 1 : ord == 3 ? 2 : -1;  // GetState(Ex), GetCapabilities, SetState
                if (kind >= 0 && patchImport(slot, kind)) ++*xi;
                continue;
            }
            if (names[i].u1.AddressOfData >= size) continue;
            const char* fn = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names[i].u1.AddressOfData)->Name;
            if (xinputDll) {
                if (!g_emuEnabled) continue;
                int kind = -1;
                if (!std::strcmp(fn, "XInputGetState") || !std::strcmp(fn, "XInputGetStateEx")) kind = 0;
                else if (!std::strcmp(fn, "XInputGetCapabilities")) kind = 1;
                else if (!std::strcmp(fn, "XInputSetState")) kind = 2;
                if (kind >= 0 && patchImport(slot, kind)) ++*xi;
            } else if (g_keysEnabled) {  // user32.dll (or an api-set name for it): matched by the function's name
                int kind = -1;
                if (!std::strcmp(fn, "GetAsyncKeyState") || !std::strcmp(fn, "GetKeyState")) kind = kKeyPoll;
                else if (!std::strcmp(fn, "GetKeyboardState")) kind = kKeyBoard;
                else if (!std::strcmp(fn, "GetRawInputData")) kind = kKeyRaw;
                if (kind >= 0 && putKeyStub(slot, KeyKind(kind))) {
                    ++*keys;
                    if (!g_layerAsyncSlot && mod == GetModuleHandleW(nullptr) && !std::strcmp(fn, "GetAsyncKeyState"))
                        g_layerAsyncSlot = slot;
                }
            }
        }
    }
}

// The layer's own modules: its .exe and the DLLs in its folder, and the game image; not Windows', ViceHook's, SDL's, an
// xinput DLL itself (larp's loader) or Kerosene's. Overlays (Steam, Discord, the GPU's) and other tools stay untouched.
bool patchable(const wchar_t* path, HMODULE mod) {
    if (mod == GetModuleHandleW(nullptr) || mod == static_cast<HMODULE>(getGameBase())) return true;
    static wchar_t exeDir[MAX_PATH] = L"";
    if (!exeDir[0]) {
        GetModuleFileNameW(nullptr, exeDir, MAX_PATH);
        if (wchar_t* slash = wcsrchr(exeDir, L'\\')) slash[1] = 0;
    }
    const size_t el = wcslen(exeDir);
    if (!el || _wcsnicmp(path, exeDir, el) != 0) return false;
    const wchar_t* name = wcsrchr(path, L'\\');
    name = name ? name + 1 : path;
    if (_wcsnicmp(name, L"xinput", 6) == 0 || _wcsicmp(name, L"ViceHook.dll") == 0 || _wcsicmp(name, L"SDL3.dll") == 0)
        return false;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&patchable), &self);
    return mod != self;
}

bool patchLayer(int* xi, int* keys) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return false;
    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    for (BOOL ok = Module32FirstW(snap, &me); ok; ok = Module32NextW(snap, &me))
        if (patchable(me.szExePath, me.hModule)) patchModuleImports(me.hModule, xi, keys);
    CloseHandle(snap);
    return true;
}
#ifdef _MSC_VER
int patchLayerGuarded(int* xi, int* keys) { __try { return patchLayer(xi, keys) ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
#else
int patchLayerGuarded(int* xi, int* keys) { return patchLayer(xi, keys) ? 1 : 0; }
#endif

// ---- darner's own pad reader (0.15.0) ------------------------------------------------------------------------------
// darner 2026.12.24 (its native engine) answers the game's pad code itself: the game no longer asks GameInput
// (GameInputCreate fails), so the filter above has nowhere to sit and the d-pad worked the game's phone while it moved
// the menu. darner reads PlayStation and Switch pads with ReadFile on a handle of its own, and Windows gives every
// handle its own copy of each report. So there, and only there (the layer is darner AND the game's GameInput can't be
// had), three imports of the file that reads the pads get a stub: ReadFile, GetOverlappedResult and GetOverlappedResultEx.
// That file is darner_native.dll beside the game's darner.exe (checked in 2026.12.24.04), not darner.exe itself; it's
// found by what it imports (these and hid.dll's), so a new name or everything in one file works too. While the menu
// is open a pad's report leaves them with the d-pad, A and B let go; Kerosene's and ViceHook's own copies stay whole.
// This is what's left for when the game's pad objects can't be filtered (nativeInstall): it knows nothing of combos.
// Everything else darner reads goes through untouched: only a read of exactly a connected pad's report size, with that
// pad's report number in front, is ever changed. darner's PlayStation reader calls through the imports for every report;
// its reader for other pads keeps ReadFile's address from when the pad came, so a Switch Pro pad there before Kerosene
// isn't filtered (both read in 2026.12.24.04's darner_native.dll). Xbox pads come through XInput, which ViceHook blocks as before.
// Like the other stubs: memory of their own, never freed, no pointer into Kerosene.asi, and they let go by themselves
// 0.4 s after Kerosene's last frame with the menu open. Source: tests\pads\hid_stub.c.
const unsigned char kHidRead[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x57, 0x41, 0x54, 0x41, 0x55,
    0x41, 0x56, 0x41, 0x57, 0x48, 0x83, 0xEC, 0x40, 0x33, 0xF6, 0x48, 0xB8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x48, 0x89, 0x44, 0x24, 0x30, 0x45, 0x8B, 0xE0, 0x4C, 0x8B, 0x5C, 0x24, 0x30, 0x4D, 0x8B, 0xF1, 0x4C, 0x8B, 0xFA, 0x48,
    0x8B, 0xE9, 0x44, 0x8D, 0x46, 0x10, 0x44, 0x8D, 0x6E, 0x01, 0x49, 0x8B, 0x5B, 0x08, 0x4C, 0x8D, 0x53, 0x18, 0x41, 0x8A,
    0x42, 0x04, 0x84, 0xC0, 0x74, 0x0A, 0x41, 0x8B, 0x02, 0x41, 0x3B, 0xC4, 0x41, 0x0F, 0x44, 0xF5, 0x49, 0x83, 0xC2, 0x0C,
    0x4D, 0x2B, 0xC5, 0x75, 0xE5, 0x48, 0x8B, 0xBC, 0x24, 0x90, 0x00, 0x00, 0x00, 0x48, 0x85, 0xFF, 0x74, 0x63, 0x33, 0xC9,
    0x48, 0x8D, 0x93, 0xD8, 0x00, 0x00, 0x00, 0x44, 0x8D, 0x41, 0x08, 0x48, 0x8B, 0x02, 0x48, 0x3B, 0xC7, 0x75, 0x0C, 0x48,
    0xC7, 0x84, 0x19, 0xD8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x48, 0x83, 0xC1, 0x18, 0x48, 0x83, 0xC2, 0x18, 0x4D,
    0x2B, 0xC5, 0x75, 0xDF, 0x85, 0xF6, 0x74, 0x31, 0x33, 0xC9, 0x48, 0x63, 0xC1, 0x48, 0x8D, 0x14, 0x40, 0x33, 0xC0, 0xF0,
    0x48, 0x0F, 0xB1, 0xBC, 0xD3, 0xD8, 0x00, 0x00, 0x00, 0x74, 0x0A, 0x41, 0x03, 0xCD, 0x83, 0xF9, 0x08, 0x7C, 0xE3, 0xEB,
    0x10, 0x4C, 0x89, 0xBC, 0xD3, 0xE0, 0x00, 0x00, 0x00, 0x44, 0x89, 0xA4, 0xD3, 0xE8, 0x00, 0x00, 0x00, 0x45, 0x8B, 0xC4,
    0x48, 0x89, 0x7C, 0x24, 0x20, 0x49, 0x8B, 0xD7, 0x48, 0x8B, 0xCD, 0x41, 0xFF, 0x13, 0x8B, 0xE8, 0x85, 0xC0, 0x0F, 0x84,
    0xB6, 0x00, 0x00, 0x00, 0x85, 0xF6, 0x0F, 0x84, 0xAE, 0x00, 0x00, 0x00, 0x48, 0x85, 0xFF, 0x0F, 0x85, 0xA5, 0x00, 0x00,
    0x00, 0x4D, 0x85, 0xF6, 0x0F, 0x84, 0x9C, 0x00, 0x00, 0x00, 0x41, 0x8B, 0x3E, 0x83, 0xFF, 0x03, 0x0F, 0x82, 0x90, 0x00,
    0x00, 0x00, 0xFF, 0x13, 0x48, 0x8B, 0x4B, 0x08, 0x48, 0x3B, 0xC1, 0x0F, 0x83, 0x81, 0x00, 0x00, 0x00, 0x33, 0xD2, 0x4C,
    0x8D, 0x43, 0x1D, 0x41, 0x8A, 0x40, 0xFF, 0x84, 0xC0, 0x74, 0x23, 0x41, 0x8B, 0x40, 0xFB, 0x41, 0x3B, 0xC4, 0x75, 0x1A,
    0x41, 0x8A, 0x00, 0x41, 0x3A, 0x07, 0x75, 0x12, 0x41, 0x0F, 0xB6, 0x40, 0x01, 0x3B, 0xC7, 0x73, 0x09, 0x41, 0x0F, 0xB6,
    0x40, 0x04, 0x3B, 0xC7, 0x72, 0x0F, 0x49, 0x03, 0xD5, 0x49, 0x83, 0xC0, 0x0C, 0x48, 0x83, 0xFA, 0x10, 0x7C, 0xC8, 0xEB,
    0x41, 0x41, 0x0F, 0xB6, 0x48, 0x01, 0x41, 0x8A, 0x40, 0x02, 0x41, 0x8A, 0x50, 0x03, 0x42, 0x22, 0x04, 0x39, 0x0A, 0xD0,
    0x41, 0x0F, 0xB6, 0x40, 0x01, 0x42, 0x88, 0x14, 0x38, 0x41, 0x0F, 0xB6, 0x48, 0x04, 0x41, 0x8A, 0x40, 0x05, 0x41, 0x8A,
    0x50, 0x06, 0x42, 0x22, 0x04, 0x39, 0x0A, 0xD0, 0x41, 0x0F, 0xB6, 0x40, 0x04, 0x42, 0x88, 0x14, 0x38, 0x8B, 0x43, 0x14,
    0x41, 0x03, 0xC5, 0x89, 0x43, 0x14, 0x4C, 0x8D, 0x5C, 0x24, 0x40, 0x8B, 0xC5, 0x49, 0x8B, 0x5B, 0x30, 0x49, 0x8B, 0x6B,
    0x38, 0x49, 0x8B, 0x73, 0x40, 0x49, 0x8B, 0xE3, 0x41, 0x5F, 0x41, 0x5E, 0x41, 0x5D, 0x41, 0x5C, 0x5F, 0xC3};
const unsigned char kHidDone[] = {
    0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x18, 0x56, 0x57, 0x41, 0x56, 0x48, 0x83, 0xEC, 0x30, 0x48, 0xB8,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x49, 0x8B, 0xF8, 0x48, 0x89, 0x44, 0x24, 0x58, 0x48, 0x8B, 0xF2, 0x4C,
    0x8B, 0x54, 0x24, 0x58, 0x8B, 0x44, 0x24, 0x70, 0x89, 0x44, 0x24, 0x20, 0x49, 0x8B, 0x5A, 0x08, 0x41, 0xFF, 0x12, 0x8B,
    0xE8, 0x48, 0x85, 0xF6, 0x0F, 0x84, 0x1B, 0x01, 0x00, 0x00, 0x45, 0x33, 0xC9, 0x48, 0x8D, 0x93, 0xD8, 0x00, 0x00, 0x00,
    0x45, 0x33, 0xC0, 0x48, 0x8B, 0x0A, 0x48, 0x3B, 0xCE, 0x74, 0x15, 0x41, 0xFF, 0xC1, 0x49, 0xFF, 0xC0, 0x48, 0x83, 0xC2,
    0x18, 0x49, 0x83, 0xF8, 0x08, 0x7C, 0xE8, 0xE9, 0xF1, 0x00, 0x00, 0x00, 0x49, 0x63, 0xC1, 0x48, 0x8D, 0x0C, 0x40, 0x48,
    0x8B, 0xB4, 0xCB, 0xE0, 0x00, 0x00, 0x00, 0x44, 0x8B, 0xB4, 0xCB, 0xE8, 0x00, 0x00, 0x00, 0x85, 0xED, 0x75, 0x30, 0x65,
    0x8B, 0x04, 0x25, 0x68, 0x00, 0x00, 0x00, 0x3D, 0x02, 0x01, 0x00, 0x00, 0x74, 0x1A, 0x3D, 0xE4, 0x03, 0x00, 0x00, 0x74,
    0x13, 0x3D, 0xC0, 0x00, 0x00, 0x00, 0x74, 0x0C, 0x48, 0xC7, 0x84, 0xCB, 0xD8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x33, 0xC0, 0xE9, 0xA8, 0x00, 0x00, 0x00, 0x48, 0xC7, 0x84, 0xCB, 0xD8, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x48,
    0x85, 0xFF, 0x0F, 0x84, 0x91, 0x00, 0x00, 0x00, 0x8B, 0x3F, 0x83, 0xFF, 0x03, 0x0F, 0x82, 0x86, 0x00, 0x00, 0x00, 0xFF,
    0x13, 0x48, 0x8B, 0x4B, 0x08, 0x48, 0x3B, 0xC1, 0x73, 0x7B, 0x33, 0xD2, 0x4C, 0x8D, 0x43, 0x1D, 0x41, 0x8A, 0x40, 0xFF,
    0x84, 0xC0, 0x74, 0x22, 0x41, 0x8B, 0x40, 0xFB, 0x41, 0x3B, 0xC6, 0x75, 0x19, 0x41, 0x8A, 0x00, 0x3A, 0x06, 0x75, 0x12,
    0x41, 0x0F, 0xB6, 0x40, 0x01, 0x3B, 0xC7, 0x73, 0x09, 0x41, 0x0F, 0xB6, 0x40, 0x04, 0x3B, 0xC7, 0x72, 0x0F, 0x48, 0xFF,
    0xC2, 0x49, 0x83, 0xC0, 0x0C, 0x48, 0x83, 0xFA, 0x10, 0x7C, 0xC9, 0xEB, 0x3C, 0x41, 0x0F, 0xB6, 0x48, 0x01, 0x41, 0x8A,
    0x40, 0x02, 0x41, 0x8A, 0x50, 0x03, 0x22, 0x04, 0x31, 0x0A, 0xD0, 0x41, 0x0F, 0xB6, 0x40, 0x01, 0x88, 0x14, 0x30, 0x41,
    0x0F, 0xB6, 0x48, 0x04, 0x41, 0x8A, 0x40, 0x05, 0x41, 0x8A, 0x50, 0x06, 0x22, 0x04, 0x31, 0x0A, 0xD0, 0x41, 0x0F, 0xB6,
    0x40, 0x04, 0x88, 0x14, 0x30, 0x8B, 0x43, 0x14, 0xFF, 0xC0, 0x89, 0x43, 0x14, 0x8B, 0xC5, 0x48, 0x8B, 0x5C, 0x24, 0x50,
    0x48, 0x8B, 0x6C, 0x24, 0x60, 0x48, 0x83, 0xC4, 0x30, 0x41, 0x5E, 0x5F, 0x5E, 0xC3};
const size_t kHidReadImm[1] = {32}, kHidDoneImm[1] = {20};
constexpr uint32_t kHidMagic = 0x44494B52;      // "RKID"
constexpr uint32_t kHidSlotMagic = 0x53494B52;  // "RKIS"
struct HidRule {  // one kind of report: byte i becomes (byte & and) | or, for two bytes
    volatile uint32_t len;
    volatile BYTE on, id, i1, and1, or1, i2, and2, or2;
};
struct HidPend {  // a read under way
    volatile LONGLONG ov;
    BYTE* volatile buf;
    volatile uint32_t len, unused;
};
struct HidShared {
    void* now;                 // +0  GetTickCount64
    volatile ULONGLONG until;  // +8  the menu is open: cut while GetTickCount64() is below this
    uint32_t magic;            // +16
    volatile uint32_t cut;     // +20 reports cut so far
    HidRule rule[16];          // +24
    HidPend pend[8];           // +216
};
static_assert(sizeof(HidRule) == 12 && sizeof(HidPend) == 24 && offsetof(HidShared, until) == 8 &&
                  offsetof(HidShared, cut) == 20 && offsetof(HidShared, rule) == 24 && offsetof(HidShared, pend) == 216,
              "the stubs read these offsets");
struct HidSlot {
    void* orig;      // +0 what the import pointed at
    HidShared* s;    // +8
    uint32_t magic, kind;
};
HidShared* g_hid = nullptr;  // made once (or found in an earlier copy's stub); never freed
bool g_hidDone = false;      // the imports have their stubs, or weren't found (said in the log)
int g_hidTries = 0;
ULONGLONG g_hidNext = 0;
bool g_hidSaid = false;      // said the first report was cut
std::vector<std::pair<Kind, DWORD>> g_hidRulesFor;  // the pads the rules are for

HidSlot* hidSlotAt(void* code) {
    void* d = stubDataOf(code, kHidRead, sizeof(kHidRead), kHidReadImm, 1);
    if (!d) d = stubDataOf(code, kHidDone, sizeof(kHidDone), kHidDoneImm, 1);
    auto* x = static_cast<HidSlot*>(d);
    return x && readable(x, sizeof(HidSlot)) && x->magic == kHidSlotMagic && readable(x->s, sizeof(HidShared)) &&
                   x->s->magic == kHidMagic
               ? x
               : nullptr;
}

// Which bytes of a pad's reports hold the d-pad, A and B (parseSony's and parseSwitch's places).
std::vector<HidRule> hidRulesOf(const std::vector<std::pair<Kind, DWORD>>& pads) {
    std::vector<HidRule> out;
    const auto add = [&](DWORD len, BYTE id, BYTE i1, BYTE and1, BYTE or1, BYTE i2, BYTE and2, BYTE or2) {
        for (const HidRule& r : out) if (r.len == len && r.id == id) return;  // two pads of one kind
        if (out.size() < 16) out.push_back(HidRule{len, 1, id, i1, and1, or1, i2, and2, or2});
    };
    // Hat (low four bits) to 8, none; cross and circle let go. The second byte is left as it is.
    const auto sony = [&](DWORD len, BYTE id, BYTE at) { add(len, id, at, 0x90, 0x08, 0, 0xFF, 0x00); };
    const auto usb = [&](Kind k) {
        return std::any_of(pads.begin(), pads.end(), [&](const auto& p) { return p.first == k && p.second == 64; });
    };
    const bool mixed = usb(kDs4) && usb(kDualSense);  // the same report number and size, other places: neither is cut
    for (const auto& p : pads) {
        const DWORD len = p.second;
        if (p.first == kDualSense) {
            if (len != 64) sony(len, 0x31, 9), sony(len, 0x01, 5);
            else if (!mixed) sony(len, 0x01, 8);
        } else if (p.first == kDs4) {
            if (len != 64) sony(len, 0x11, 7);
            if (len != 64 || !mixed) sony(len, 0x01, 5);
        } else if (p.first == kSwitchPro) {
            for (BYTE id : {BYTE(0x30), BYTE(0x21), BYTE(0x31)}) add(len, id, 3, 0xF3, 0, 5, 0xF0, 0);
            add(len, 0x3F, 1, 0xFC, 0, 3, 0x00, 0x08);
        }
    }
    return out;
}

// Does this module read pads itself? Then its imports of ReadFile, GetOverlappedResult and GetOverlappedResultEx (null:
// not imported). Only a module that also imports hid.dll, which nothing but a HID reader has a use for.
bool hidImports(HMODULE mod, void** slots[3]) {
    auto* base = reinterpret_cast<BYTE*>(mod);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
    const IMAGE_DATA_DIRECTORY& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    const DWORD size = nt->OptionalHeader.SizeOfImage;
    slots[0] = slots[1] = slots[2] = nullptr;
    if (!dir.VirtualAddress || dir.VirtualAddress >= size) return false;
    bool hid = false;
    int descriptors = 0;
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress);
         d->Name && d->Name < size && descriptors < 512; ++d, ++descriptors) {
        if (!d->FirstThunk || d->FirstThunk >= size || !d->OriginalFirstThunk || d->OriginalFirstThunk >= size) continue;
        if (_stricmp(reinterpret_cast<const char*>(base + d->Name), "hid.dll") == 0) hid = true;
        const auto* names = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + d->OriginalFirstThunk);
        auto* iat = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->FirstThunk);
        for (size_t i = 0; names[i].u1.AddressOfData && iat[i].u1.Function && i < 4096; ++i) {
            if (IMAGE_SNAP_BY_ORDINAL64(names[i].u1.Ordinal) || names[i].u1.AddressOfData >= size) continue;
            const char* fn = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names[i].u1.AddressOfData)->Name;
            const int k = !std::strcmp(fn, "ReadFile") ? 0 : !std::strcmp(fn, "GetOverlappedResult") ? 1
                          : !std::strcmp(fn, "GetOverlappedResultEx") ? 2 : -1;
            if (k >= 0 && !slots[k]) slots[k] = reinterpret_cast<void**>(&iat[i].u1.Function);
        }
    }
    return hid && slots[0] && (slots[1] || slots[2]);
}

// How many of the module's three imports have a stub now (0: it reads no pads). letGo: none is put in; an earlier copy's
// lets go of what it still keeps, and isn't used.
int hidPatch(HMODULE mod, bool letGo = false) {
    void** slots[3];
    if (!hidImports(mod, slots)) return 0;
    if (letGo) {
        for (void** slot : slots)
            if (HidSlot* x = slot ? hidSlotAt(*slot) : nullptr) x->s->until = 0;
        return 0;
    }
    for (void** slot : slots)
        if (slot && !g_hid)
            if (HidSlot* x = hidSlotAt(*slot)) g_hid = x->s;  // an earlier copy's (a hot reload): carried on
    if (!g_hid) {
        auto* s = static_cast<HidShared*>(VirtualAlloc(nullptr, sizeof(HidShared), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!s) return 0;
        s->now = tickCount64();
        s->magic = kHidMagic;
        if (!s->now) return 0;
        g_hid = s;
    }
    int n = 0;
    for (int k = 2; k >= 0; --k) {  // ReadFile last: a read is remembered only once its end is seen too
        if (!slots[k]) continue;
        if (hidSlotAt(*slots[k])) { ++n; continue; }
        auto* d = static_cast<HidSlot*>(VirtualAlloc(nullptr, sizeof(HidSlot), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        if (!d) continue;
        *d = HidSlot{*slots[k], g_hid, kHidSlotMagic, uint32_t(k)};
        void* code = k == 0 ? makeCode(kHidRead, sizeof(kHidRead), kHidReadImm, 1, d)
                            : makeCode(kHidDone, sizeof(kHidDone), kHidDoneImm, 1, d);
        if (code && writeSlot(slots[k], code)) ++n;
    }
    return n;
}
// The layer's own files (patchable: the program, the DLLs beside it), whichever of them reads the pads; its name in `who`.
int hidPatchLayer(char* who, size_t cap, bool letGo) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE, GetCurrentProcessId());
    if (snap == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    int n = 0;
    for (BOOL ok = Module32FirstW(snap, &me); ok; ok = Module32NextW(snap, &me)) {
        if (!patchable(me.szExePath, me.hModule)) continue;
        const int k = hidPatch(me.hModule, letGo);
        if (k && !n) std::snprintf(who, cap, "%ls", me.szModule);
        n += k;
    }
    CloseHandle(snap);
    return n;
}
#ifdef _MSC_VER
int hidPatchGuarded(char* who, size_t cap, bool letGo = false) { __try { return hidPatchLayer(who, cap, letGo); } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
#else
int hidPatchGuarded(char* who, size_t cap, bool letGo = false) { return hidPatchLayer(who, cap, letGo); }
#endif

void hidLetGo() {
    char who[64] = "";
    if (ui::onDarnersEngine()) hidPatchGuarded(who, sizeof(who), true);
}

// Script thread, every frame: puts the stubs in once it's known they're needed, and keeps the rules to the pads there.
void hidTick() {
    if (!g_giUnreachable || !g_filterEnabled || !g_padInput || !ui::onDarnersEngine()) return;
    if (g_native || g_nativeWait) {  // the game's own pad objects are filtered (or will be): every pad, the combos too
        char who[64] = "";
        if (g_native && !g_hidDone) g_hidDone = true, hidPatchGuarded(who, sizeof(who), true);  // once: an earlier copy's
        return;
    }
    const ULONGLONG now = GetTickCount64();
    if (!g_hidDone && now >= g_hidNext) {
        g_hidNext = now + 3000;
        char who[64] = "";
        const int n = hidPatchGuarded(who, sizeof(who));
        g_hidDone = n != 0 || ++g_hidTries >= 5;
        if (n > 0)
            util::log("pads: %s reads the pads itself (%s): %d of its imports filtered; its copy of a PlayStation pad's "
                      "reports leaves out the d-pad, A and B while the menu is open (a Switch Pro pad's when it's connected after "
                      "the start)", ui::layerName(), who, n);
        else if (g_hidDone)
            util::log("pads: %s's own pad reader wasn't found%s: the d-pad may also move the game while the menu is open",
                      ui::layerName(), n < 0 ? " (a fault)" : "");
    }
    if (!g_hid) return;
    std::vector<std::pair<Kind, DWORD>> pads;
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        pads = g_openPads;
    }
    if (pads != g_hidRulesFor) {
        g_hidRulesFor = pads;
        const std::vector<HidRule> rules = hidRulesOf(pads);
        for (HidRule& r : g_hid->rule) r.on = 0;
        for (size_t i = 0; i < rules.size(); ++i) {
            HidRule& r = g_hid->rule[i];
            const HidRule& w = rules[i];
            r.len = w.len, r.id = w.id;
            r.i1 = w.i1, r.and1 = w.and1, r.or1 = w.or1;
            r.i2 = w.i2, r.and2 = w.and2, r.or2 = w.or2;
            r.on = 1;
        }
    }
    if (!g_hidSaid && g_hid->cut) {
        g_hidSaid = true;
        util::log("pads: the d-pad, A and B are being kept from darner while the menu is open");
    }
}

// The XInput DLL's own XInputGetState (ViceHook's hook on it included), for the reader's "is an XInput pad there".
void findXInputRaw() {
    if (g_xinputRaw.load()) return;
    for (const wchar_t* dll : {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"})
        if (HMODULE m = GetModuleHandleW(dll))
            if (void* f = reinterpret_cast<void*>(GetProcAddress(m, "XInputGetState"))) {
                g_xinputRaw.store(f);
                return;
            }
}

// GameInput's buttons for the XInput ones (to compare what the layer hands the game with the pad).
uint32_t toGameInput(WORD x) {
    static const struct { WORD xi; uint32_t gi; } kMap[] = {
        {0x1000, 0x4}, {0x2000, 0x8}, {0x4000, 0x10}, {0x8000, 0x20}, {0x0001, 0x40}, {0x0002, 0x80},
        {0x0004, 0x100}, {0x0008, 0x200}, {0x0100, 0x400}, {0x0200, 0x800}, {0x0010, 0x1}, {0x0020, 0x2},
        {0x0040, 0x1000}, {0x0080, 0x2000}};
    uint32_t g = 0;
    for (const auto& m : kMap)
        if (x & m.xi) g |= m.gi;
    return g;
}

// Reader thread: is an XInput pad there (a real Xbox pad, DS4Windows, Steam Input)? Through the XInput DLL's own function
// (an empty slot takes about a millisecond to answer: here, never on the game's frame). 0.11.1: when a HID device came or
// went (scan; an Xbox pad is one too), and every 30 s, not every 2 s: an empty slot is slow because XInput looks for the
// device, and the layer's own XInput calls wait on that.
void xinputLook(ULONGLONG now) {
    if (now < g_xinputNext) return;
    g_xinputNext = now + 30000;
    auto get = reinterpret_cast<DWORD(WINAPI*)(DWORD, void*)>(g_xinputRaw.load());
    if (!get) return;
    bool any = false;
    BYTE state[16];
    for (DWORD i = 0; i < 4 && !any; ++i) any = get(i, state) == ERROR_SUCCESS;
    g_xinputPad.store(any);
}

// Reader thread: the pad the layer is shown (every HID pad merged), with a new packet number when it changed, fresh for
// a second (renewed every pass, so it stays while the pad is open and the reader runs).
WORD g_emuLastButtons = 0xFFFF;
int16_t g_emuLast[4] = {};
BYTE g_emuLastT[2] = {};
uint32_t g_emuPacket = 0;
bool g_emuWasOn = false;
void emuWrite(ULONGLONG now) {
    EmuState* e = g_emu;
    if (!e) return;
    if (!g_emuOn.load()) {
        if (g_emuWasOn) e->fresh = 0;
        g_emuWasOn = false;
        return;
    }
    State m;
    bool any = false, layers = false;
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        for (const Latest& l : g_latest) {
            if (!emulable(l.kind)) {  // the layer reads this one itself: never in the emulated pad
                layers = true;
                continue;
            }
            any = true;
            m.buttons |= l.state.buttons;
            m.lt = std::max(m.lt, l.state.lt), m.rt = std::max(m.rt, l.state.rt);
            if (std::abs(int(l.state.lx)) + std::abs(int(l.state.ly)) > std::abs(int(m.lx)) + std::abs(int(m.ly))) m.lx = l.state.lx, m.ly = l.state.ly;
            if (std::abs(int(l.state.rx)) + std::abs(int(l.state.ry)) > std::abs(int(m.rx)) + std::abs(int(m.ry))) m.rx = l.state.rx, m.ry = l.state.ry;
        }
    }
    if (!any) {  // the pad went away: so does the emulated one
        e->fresh = 0;
        return;
    }
    if (now < g_camEmuUntil.load()) {  // 0.12.0: a camera mode has the pad (keepCameraPad)
        m.buttons = 0, m.lt = m.rt = 0, m.lx = m.ly = 0;
        if (g_camEmuRight.load()) m.rx = m.ry = 0;
    }
    // A pad the layer reads itself is connected too: no Xbox pad beside it, or larp's forks and foxhound would drop their
    // own reading of it for ours (they read PlayStation pads only while no XInput pad is there).
    static bool saidBeside = false;
    if (layers) {
        if (!saidBeside) {
            saidBeside = true;
            logLater("pads: the emulated Xbox pad is away while a pad the layer reads itself is connected (the layer would "
                     "drop its own reading of that pad for it)");
        }
        e->fresh = 0;
        return;
    }
    if (m.buttons != g_emuLastButtons || m.lx != g_emuLast[0] || m.ly != g_emuLast[1] || m.rx != g_emuLast[2] ||
        m.ry != g_emuLast[3] || m.lt != g_emuLastT[0] || m.rt != g_emuLastT[1]) {
        ++g_emuPacket;
        g_emuLastButtons = m.buttons;
        g_emuLast[0] = m.lx, g_emuLast[1] = m.ly, g_emuLast[2] = m.rx, g_emuLast[3] = m.ry;
        g_emuLastT[0] = m.lt, g_emuLastT[1] = m.rt;
        // XINPUT_STATE: dwPacketNumber, wButtons, bLeftTrigger, bRightTrigger, sThumbLX, sThumbLY, sThumbRX, sThumbRY.
        BYTE st[16];
        std::memcpy(st, &g_emuPacket, 4);
        std::memcpy(st + 4, &m.buttons, 2);
        st[6] = m.lt, st[7] = m.rt;
        std::memcpy(st + 8, &m.lx, 2), std::memcpy(st + 10, &m.ly, 2), std::memcpy(st + 12, &m.rx, 2), std::memcpy(st + 14, &m.ry, 2);
        ULONGLONG q[2];
        std::memcpy(q, st, 16);
        e->state[1] = q[1];  // the gamepad's second half first: a reader between the two stores sees the old packet
        e->state[0] = q[0];
    }
    e->fresh = now + 1000;
    g_emuWasOn = true;
}

void emuStart(const char* why) {
    EmuState* e = emuState();
    if (!e) return;
    e->slot = 0;  // slot 0 is empty: nothing is emulated while any XInput pad is there
    g_emuOn.store(true);
    g_emuMode = kEmuOn;
    util::log("pads: %s: shown to the layer as an Xbox pad (XInput slot 1), inside the game, nothing installed", why);
}
void emuResetCounts() {
    g_emuHits = g_emuMisses = g_emuPresses = 0;
    g_emuMissFrom = 0;
}
void emuStop(const char* why) {
    g_emuOn.store(false);
    if (g_emu) g_emu->slot = kNoSlot;
    g_emuMode = kEmuUndecided;
    emuResetCounts();
    util::log("pads: the emulated Xbox pad is off: %s", why);
}

// Script thread, every frame.
// Script thread, every frame: the layer's imports get their stubs (XInput for the emulation, the keyboard for the menu),
// looked at again every 10 s for the first 2 minutes (a layer may load its input DLL late).
bool g_scanFault = false;
void scanTick() {
    if (g_scanFault || g_xiScans >= 12 || (!g_emuEnabled && !g_keysEnabled)) return;
    const ULONGLONG now = GetTickCount64();
    if (now < g_xiNextScan) return;
    g_xiNextScan = now + 10000;
    ++g_xiScans;
    findXInputRaw();
    int xi = 0, keys = 0;
    static bool wrappedSaid = false;
    g_wrapped = 0;
    if (patchLayerGuarded(&xi, &keys) < 0) {
        g_scanFault = true;
        g_emuMode = kEmuOff;
        util::log("pads: a fault while looking at the layer's imports: no Xbox pad emulation, and the menu keeps the whole "
                  "keyboard from the game");
        return;
    }
    if (g_wrapped && !wrappedSaid) {
        wrappedSaid = true;
        util::log("pads: another mod hooked %d of the layer's keyboard and pad imports after Aerosine: left as they are", g_wrapped);
    }
    wchar_t exe[MAX_PATH] = L"";
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    const wchar_t* exeName = wcsrchr(exe, L'\\');
    if (keys > g_keyImports) {
        g_keyImports = keys;
        util::log("keyboard: with the menu open only its keys (arrows, numpad, Enter, Backspace, %s) are kept from the game, "
                  "WASD and the rest still reach it: %d keyboard import(s) of %s", ui::keyName(ui::hotkey(ui::Hotkey::Menu)).c_str(),
                  keys, util::toUtf8(exeName ? exeName + 1 : exe).c_str());
    }
    if (xi > g_xiPatched) {
        g_xiPatched = xi;
        util::log("pads: the layer's XInput (%d import(s)) passes through, ready to show a pad it doesn't read as an Xbox pad", xi);
    }
    if (g_xiScans == 12 && g_keysEnabled && !g_keyImports && !g_giKeyTables)
        util::log("keyboard: none of the layer's keyboard imports found: the menu keeps the whole keyboard from the game");
    if (g_emuEnabled && g_xiScans == 6 && g_xiPatched == 0 && g_emuMode == kEmuUndecided) {
        g_emuMode = kEmuOff;  // a minute: the layer doesn't read pads through XInput
        util::log("pads: the layer reads no pad through XInput: nothing to emulate (it reads them its own way)");
    }
    // An earlier copy (before a hot reload) was emulating: carry on.
    if (g_emu && g_emu->slot != kNoSlot && g_emuMode == kEmuUndecided && g_emuEnabled) {
        g_emuOn.store(true);
        g_emuMode = kEmuOn;
        util::log("pads: carrying on the emulated Xbox pad of the copy before");
    }
}

// ---- what the layer reads itself: its program -------------------------------------------------------------------
// Is `text` in the layer's program, as Windows mapped it (its data sections)? The Rust layers keep their log lines as
// plain text there, so a reader's own log line says the reader is in. Read only, never written.
bool programHas(const char* text) {
    const auto* base = reinterpret_cast<const BYTE*>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return false;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE) return false;
    const size_t n = std::strlen(text);
    const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
        const DWORD c = sec->Characteristics;
        if (!(c & IMAGE_SCN_MEM_READ) || (c & (IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_DISCARDABLE))) continue;
        const BYTE* p = base + sec->VirtualAddress;
        const size_t size = sec->Misc.VirtualSize;
        if (size < n || !readable(p, size)) continue;
        const BYTE* last = p + size - n;
        for (const BYTE* q = p; q <= last;) {
            q = static_cast<const BYTE*>(std::memchr(q, text[0], size_t(last - q) + 1));
            if (!q) break;
            if (!std::memcmp(q, text, n)) return true;
            ++q;
        }
    }
    return false;
}
#ifdef _MSC_VER
int programHasGuarded(const char* text) { __try { return programHas(text) ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; } }
#else
int programHasGuarded(const char* text) { return programHas(text) ? 1 : 0; }
#endif

// darner's settings file (darner-settings.txt in its home: DARNER_HOME, else %LOCALAPPDATA%\darner), where its
// switches live: darner clears its own environment at start and takes them from there. Read once.
std::string g_darnerSettings;
bool g_darnerSettingsRead = false;
const std::string& darnerSettings() {
    if (g_darnerSettingsRead) return g_darnerSettings;
    g_darnerSettingsRead = true;
    wchar_t dir[MAX_PATH] = L"";
    DWORD n = GetEnvironmentVariableW(L"DARNER_HOME", dir, MAX_PATH);
    std::wstring path;
    if (n && n < MAX_PATH) {
        path = dir;
    } else if ((n = GetEnvironmentVariableW(L"LOCALAPPDATA", dir, MAX_PATH)) && n < MAX_PATH) {
        path = std::wstring(dir) + L"\\darner";
    }
    if (path.empty()) return g_darnerSettings;
    HANDLE f = CreateFileW((path + L"\\darner-settings.txt").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return g_darnerSettings;
    char buf[4096];
    DWORD got = 0;
    while (g_darnerSettings.size() < 65536 && ReadFile(f, buf, sizeof(buf), &got, nullptr) && got) g_darnerSettings.append(buf, got);
    CloseHandle(f);
    return g_darnerSettings;
}

std::string trimLower(std::string s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.pop_back();
    size_t at = 0;
    while (at < s.size() && std::isspace(static_cast<unsigned char>(s[at]))) ++at;
    s = s.substr(at);
    for (char& ch : s) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return s;
}

// A layer's switch for one of its readers set to off ("0", "off", "false", "no"): in the process's environment, or for
// darner's switches (DARNER_*) in darner's settings file when the environment doesn't have it.
bool switchOff(const char* name) {
    char v[16] = "";
    const DWORD n = GetEnvironmentVariableA(name, v, sizeof(v));
    std::string value;
    if (n && n < sizeof(v)) {
        value = v;
    } else if (!n && !std::strncmp(name, "DARNER_", 7)) {
        const std::string& text = darnerSettings();
        const size_t len = std::strlen(name);
        for (size_t at = 0; at < text.size();) {  // the last "NAME=value" line counts
            size_t end = text.find('\n', at);
            if (end == std::string::npos) end = text.size();
            std::string line = text.substr(at, end - at);
            at = end + 1;
            const size_t eq = line.find('=');
            if (eq != std::string::npos && trimLower(line.substr(0, eq)) == trimLower(std::string(name, len)))
                value = line.substr(eq + 1);
        }
    }
    const std::string s = trimLower(value);
    return s == "0" || s == "off" || s == "false" || s == "no";
}

// The pad readers of the layers' own, by their log line in the program (read in each layer's source, 2026-12-11), the
// pad kinds each reads, and the switches that turn each off.
struct OwnReader {
    const char* text;
    unsigned kinds;
    const char* off[12];
    const char* who;
};
const OwnReader kOwnReaders[] = {
    // larp's PlayStation reader: LarpCity (v1.3.1-amd-rc.4, checked in its larp.exe), larp-amd, MiniXS, Vodka 0.5,
    // larp-dilih; darner (checked in its darner.exe); VIctory-NVIDIA's forks (kilo-nvidia).
    {"PlayStation pad connected", kSonyBits, {"LARP_DUALSENSE", "DARNER_DUALSENSE", "VICTORY_DUALSENSE", "SUSPECT_DUALSENSE",
                                              "SUSPECT_NATIVE_DUALSENSE", "LEILA_DUALSENSE", "CLANCY_DUALSENSE", "LEONIDA_DUALSENSE",
                                              "VCRR_DUALSENSE", "KN_DUALSENSE", "VICTORYX_DUALSENSE"},
     "a PlayStation reader of its own (larp's, as in LarpCity, larp-amd, MiniXS, Vodka, larp-dilih and darner)"},
    // foxhound's (crates/victory-hle/src/modules/gameinput/hid.rs), and Ocean Drive's if it kept it from foxhound.
    {"a Sony pad on raw HID", kSonyBits, {"VICTORY_HID_PADS", nullptr, nullptr},
     "a PlayStation reader of its own (foxhound's)"},
    // darner's and kilo-nvidia's generic HID reader: other pads, Switch Pro included (by its Nintendo layout).
    {"generic pad disconnected", 1u << kSwitchPro, {"DARNER_GENERIC_PADS", "VICTORY_GENERIC_PADS", "SUSPECT_NATIVE_GENERIC_PADS"},
     "a generic pad reader of its own (darner's), which reads Switch Pro pads"},
};
constexpr int kOwnReaderCount = int(sizeof(kOwnReaders) / sizeof(kOwnReaders[0]));

// Script thread, every 2 s: what the layer reads itself (g_layerOwn). SDL3.dll can load late; the program is read once.
ULONGLONG g_lookNext = 0;
int g_readersFound = -1;  // -1 not looked yet; else bit i: kOwnReaders[i] is in the program
// The layer's own pad readers (bit i: kOwnReaders[i]), read from its program once.
int ownReaders() {
    if (g_readersFound < 0) {
        g_readersFound = 0;
        for (int i = 0; i < kOwnReaderCount; ++i) {
            const int r = programHasGuarded(kOwnReaders[i].text);
            if (r < 0) {
                util::log("pads: a fault reading the layer's program: Aerosine decides from what the game gets alone");
                break;
            }
            if (r > 0) g_readersFound |= 1 << i;
        }
    }
    return g_readersFound;
}
void layerLook(ULONGLONG now) {
    if (now < g_lookNext) return;
    g_lookNext = now + 2000;
    ownReaders();
    unsigned own = 0;
    std::string why;
    if (GetModuleHandleW(L"SDL3.dll")) {
        own = kPadBits;
        why = "the layer loaded SDL3.dll, which reads DualShock 4, DualSense and Switch Pro pads";
    } else {
        for (int i = 0; i < kOwnReaderCount; ++i) {
            if (!(g_readersFound & (1 << i))) continue;
            const OwnReader& r = kOwnReaders[i];
            const char* offBy = nullptr;
            for (const char* name : r.off)
                if (name && switchOff(name)) offBy = name;
            if (!why.empty()) why += "; ";
            if (offBy) {
                why += util::fmt("its program has %s, but %s turns it off", r.who, offBy);
            } else {
                own |= r.kinds;
                why += util::fmt("its program has %s", r.who);
            }
        }
        if (why.empty()) why = "the layer reads pads through XInput (no SDL3.dll, no pad reader of its own found)";
        else why = "the layer: " + why;
    }
    static bool said = false;
    if (said && own == g_layerOwn.load()) return;
    said = true;
    g_layerOwn.store(own);
    std::string kinds;
    for (Kind k : {kDs4, kDualSense, kSwitchPro})
        if (own & kindBit(k)) kinds += std::string(kinds.empty() ? "" : ", ") + kindName(k);
    if (!kinds.empty())
        util::log("pads: %s. It reads these itself, so Aerosine never shows them to it as an Xbox pad: %s%s", why.c_str(),
                  kinds.c_str(), g_emuForce.load() ? " (pad_emulation=2 shows them anyway)" : "");
    if (own != kPadBits)
        util::log("pads: %s pads the layer doesn't read are shown to it as an Xbox pad", kinds.empty() ? "PlayStation and Switch Pro" : "the other");
}

// ---- SDL3.dll in a layer that reads PlayStation pads itself (0.11.1, #108) ----------------------------------------
// larp's forks read DualSense and DualShock 4 pads over HID themselves, and send the adaptive triggers, the light bar,
// the R2 notch and the PS5 rumble from that reader, but only without SDL3.dll: with it, SDL reads every pad and none of
// that reaches the pad (#108, fentmonster: Kerosene's installer had put SDL3.dll there since 0.10.2; it no longer does,
// and takes its own copy out). With SDL3.dll loaded, a reader of the layer's own in its program, not switched off, and
// a PlayStation pad connected: one log line, and a notification once ever (settings.ini sdl3_note). Every 5 s until
// it's decided, from the script thread.
bool g_sdlNoteDone = false;
ULONGLONG g_sdlNoteNext = 0;
// The SDL3.dll Kerosene's installer put in from 0.10.2 to 0.11.0 (SDL 3.4.22, the same file in each zip): its size and
// FNV-1a 64 of its bytes. Only that copy is worth a word: a layer's own SDL3.dll is the layer's choice.
constexpr uint64_t kOurSdlSize = 2876416, kOurSdlFnv = 0x42527D4348259676ull;
bool ourSdl(const wchar_t* path) {
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size{};
    bool ours = GetFileSizeEx(f, &size) && uint64_t(size.QuadPart) == kOurSdlSize;
    if (ours) {
        std::vector<unsigned char> buf(1 << 16);
        uint64_t h = 14695981039346656037ull, total = 0;
        DWORD got = 0;
        while (ReadFile(f, buf.data(), DWORD(buf.size()), &got, nullptr) && got) {
            for (DWORD i = 0; i < got; ++i) h = (h ^ buf[i]) * 1099511628211ull;
            total += got;
        }
        ours = total == kOurSdlSize && h == kOurSdlFnv;
    }
    CloseHandle(f);
    return ours;
}

void sdlNoteTick() {
    if (g_sdlNoteDone) return;
    const ULONGLONG now = GetTickCount64();
    if (now < g_sdlNoteNext) return;
    g_sdlNoteNext = now + 5000;
    const HMODULE sdl = GetModuleHandleW(L"SDL3.dll");
    if (!sdl || connectedFamily() != 1) return;  // SDL3.dll loads at start, a pad can come later: looked at again
    g_sdlNoteDone = true;
    if (!(ownReaders() & 1)) return;             // no PlayStation reader of the layer's own: SDL is how it reads them
    for (const char* name : kOwnReaders[0].off)
        if (name && switchOff(name)) return;     // switched off: SDL is the layer's way to read them
    wchar_t path[MAX_PATH] = L"";
    GetModuleFileNameW(sdl, path, MAX_PATH);
    // SHADDER and Coroq ship that very SDL3.dll themselves, and SHADDER needs it (0.15.0): only larp, its forks under its
    // name and Vodka ever got a copy from the installer.
    if (ui::layer() != ui::Layer::Larp && ui::layer() != ui::Layer::Vodka) return;
    if (!ourSdl(path)) return;                   // the layer's own: its choice
    util::log("pads: %s is the copy an earlier Aerosine installer put in, so the layer reads its pads through SDL and "
              "its own PlayStation reader is off: a DualSense's adaptive triggers, light bar and PS5 rumble get nothing "
              "(#108). update.bat or install.bat takes it out (an empty SDL3.keep beside it keeps it)",
              util::toUtf8(path).c_str());
    const std::wstring file = util::dataDir() + L"settings.ini";
    util::Ini ini;
    ini.load(file);
    if (ini.geti("sdl3_note", 0) != 0) return;
    ini.seti("sdl3_note", 1);
    ini.save(file, nullptr);
    util::notify("%s", wine::scripts(i18n::tr("Your PlayStation pad's adaptive triggers and light bar are off: SDL3.dll in the layer's "
                                "folder makes it read pads through SDL. Run update.bat, or delete that SDL3.dll "
                                "(ViceHook.log says where)")).c_str());
}

// ---- what the layer reads itself: seen in play ------------------------------------------------------------------
// The game window is in front (some layers hand the game no input otherwise; the keyboard in the driver's seat too).
bool g_assumeInFront = false;  // tests\pads: the test runs in a console
bool gameInFront() {
    if (g_assumeInFront) return true;
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    return fg && pid == GetCurrentProcessId();
}

// With the menu open, ViceHook keeps the d-pad, A and B of XInput and SDL pads from the layer, and the emulated pad
// leaves them out too: a press of them on a HID pad that still reaches the game came from the layer's own HID reading.
// Each press that starts with the menu open is watched for 0.3 s. True once the layer has shown two.
WORD g_probePrev = 0, g_probeBits = 0;
ULONGLONG g_probeUntil = 0;
bool g_probeSeen = false;
int g_probeProofs = 0;
Kind g_probeKind = kOther;
bool probeNative(ULONGLONG now) {
    const WORD nav = g_hidButtons & kXiNav;
    const WORD rising = WORD(nav & ~g_probePrev);
    g_probePrev = nav;
    if (now - g_lastKeep > 100) {  // the menu is closed
        g_probeUntil = 0;
        return false;
    }
    if (rising && now >= g_probeUntil) {
        g_probeUntil = now + 300;
        g_probeBits = rising;
        g_probeSeen = false;
        if (g_probeKind != g_hidKind) g_probeProofs = 0;
        g_probeKind = g_hidKind;
    }
    if (now >= g_probeUntil || g_probeSeen || !(nav & g_probeBits) || !g_giInput) return false;
    uint32_t layer = 0;
    if (giLayerButtonsGuarded(&layer) == 1 && (layer & toGameInput(g_probeBits))) {
        g_probeSeen = true;
        ++g_probeProofs;
    }
    return g_probeProofs >= 2;
}
// The layer was seen reading this kind of pad itself: it's the layer's for the rest of the run.
void layerReadsKind(Kind k, const char* how) {
    g_layerSeen.store(g_layerSeen.load() | kindBit(k));
    g_probeProofs = 0;
    util::log("pads: the layer reads your %s itself (%s): it isn't shown to it as an Xbox pad", kindName(k), how);
}

void emuTick() {
    if (!g_emuEnabled || !g_padInput || g_emuMode == kEmuOff) return;  // pad_input=0: no reading to show the layer
    const ULONGLONG now = GetTickCount64();
    layerLook(now);
    const WORD rising = WORD(g_hidButtons & ~g_emuPrevButtons);
    g_emuPrevButtons = g_hidButtons;
    const bool proof = !g_emuForce.load() && probeNative(now);  // every frame, so it sees each press start
    if (g_emuMode == kEmuOn) {
        if (g_xinputPad.load()) {
            emuStop("an XInput pad (Xbox, DS4Windows or Steam Input) is connected");
        } else if (proof) {
            const Kind k = g_probeKind;
            layerReadsKind(k, "it handed the game a press the emulated pad held back, with the menu open");
            emuStop(util::fmt("the layer reads your %s itself", kindName(k)).c_str());
        }
        return;
    }
    // Undecided: only with a button held on a pad that may be emulated (readHid), and no XInput pad.
    if (!g_xiPatched || !g_hidButtons || !emulable(g_hidKind) || g_xinputPad.load()) return;
    if (proof) {
        layerReadsKind(g_probeKind, "seen with the menu open");
        emuResetCounts();
        return;
    }
    // The rest with the menu closed (it keeps buttons from the game then) and the game in front.
    if (now - g_lastKeep < 600 || !gameInFront()) return;
    if (!g_giInput) {
        if (g_giUnreachable) {
            g_emuMode = kEmuOff;
            util::log("pads: without the game's GameInput Aerosine can't tell whether the layer reads your %s: no Xbox pad "
                      "emulation (DS4Windows or Steam Input for the game)", kindName(g_hidKind));
        }
        return;  // not yet made (giInstall, every 3 s)
    }
    uint32_t layer = 0;
    const int r = giLayerButtonsGuarded(&layer);
    if (r < 0) {
        g_emuMode = kEmuOff;
        util::log("pads: a fault asking the layer for its pad: no Xbox pad emulation");
        return;
    }
    if (r == 1 && (layer & toGameInput(g_hidButtons))) {
        ++g_emuHits;
    } else {
        ++g_emuMisses;
        if (!g_emuMissFrom) g_emuMissFrom = now;
        if (rising) ++g_emuPresses;
    }
    if (g_emuHits >= 3) {
        layerReadsKind(g_hidKind, "the game gets its presses");
        emuResetCounts();
    } else if (g_emuHits == 0 && g_emuMisses >= 45 && g_emuPresses >= 3 && now - g_emuMissFrom >= 2000) {
        emuStart(util::fmt("the layer doesn't read your %s (none of %d presses reached the game)", kindName(g_hidKind),
                           g_emuPresses).c_str());
    }
}

// ---- the keyboard in the driver's seat: W and S as the throttle and brake ------------------------------------------
// larp and its forks build a stand-in pad from the keyboard (mnk.rs): W and S are the left stick on foot, and the
// right and left triggers once the layer finds you in the driver's seat, unless its force on-foot mode is on (larp's
// F5 since 2026-12-06: the menu on F5 flipped it, so W and S did nothing in a car while A and D steered and a mouse
// click drove, #43 / #39 / MiniXS in 0.10.2; fixed at the root by moving the menu off F5, PR #49) or its seat check
// fails. Then W and S stay the stick, which a car ignores; this is the backstop. The game gets that pad through GameInput, where Kerosene's stub already sits (above), so: while you sit
// in the driver's seat of any vehicle and hold W or S, Kerosene asks the layer what it hands the game (its own
// GetGamepadState, about every 100 ms). If its trigger for that key is already pressed, the layer has it right and
// nothing is added. If not, the stub raises the trigger to full: never lowered, never in place of what the pad or the
// layer gives, so a layer that gets it right (or one with no stand-in pad) is unchanged. The same triggers drive cars,
// bikes, boats and aircraft on a pad. Not while typing, setting a hotkey, freecam or noclip (every key is the menu's
// then), not with another program in front, and off 0.25 s after the keys are let go or Kerosene stops.
// settings.ini: keyboard_driving=0 turns it off.
bool g_driver = false;           // in the driver's seat, as last looked at
ULONGLONG g_driveSeatAt = 0;     // when (0: look at once)
ULONGLONG g_driveLayerAt = 0;    // when the layer's pad was last looked at
bool g_driveNeedLT = false, g_driveNeedRT = false;
bool g_injOn = false;
bool g_driveFault = false;
int g_driveSaid = 0;             // 1: said the layer leaves them out; 2: said it has them

void inject(ULONGLONG until, float lt, float rt) {
    for (StubData* d : g_native ? g_addStubs : g_stubs) {
        if (!until) d->injUntil = 0;  // first: the stub stops adding before the values change
        d->injLT = lt, d->injRT = rt;
        if (until) d->injUntil = until;
    }
    g_injOn = until != 0;
}
void driveStop() {
    if (g_injOn) inject(0, 0.0f, 0.0f);
    g_driveSeatAt = g_driveLayerAt = 0;
}

// One frame: w and s held (and the game in front, nothing asking for every key), at `now`.
void driveStep(bool w, bool s, ULONGLONG now) {
    if (!w && !s) return driveStop();
    if (!g_driveSeatAt || now - g_driveSeatAt >= 250) {
        g_driveSeatAt = now;
        g_driver = game::driverSeat();
    }
    if (!g_driver) return driveStop();
    if (!g_driveLayerAt || now - g_driveLayerAt >= 100) {
        g_driveLayerAt = now;
        uint32_t st[7];
        const int r = giLayerPadGuarded(st);
        if (r < 0) {
            g_driveFault = true;
            inject(0, 0.0f, 0.0f);
            util::log("keyboard: a fault asking the layer for its pad: W and S aren't added as the throttle and brake");
            return;
        }
        if (r == 0) return driveStop();  // no pad reading at all: the game takes the keyboard itself
        float lt, rt, ly;
        std::memcpy(&lt, &st[1], 4), std::memcpy(&rt, &st[2], 4), std::memcpy(&ly, &st[4], 4);
        g_driveNeedRT = w && !(rt >= 0.5f);
        g_driveNeedLT = s && !(lt >= 0.5f);
        if ((g_driveNeedRT || g_driveNeedLT) && g_driveSaid != 1) {
            g_driveSaid = 1;
            util::log("keyboard: in the driver's seat the layer doesn't make %s the %s (its pad: LT %.2f, RT %.2f, left stick "
                      "Y %.2f): Aerosine adds it while the key is held (settings.ini keyboard_driving=0 turns this off)",
                      w ? "W" : "S", w ? "throttle" : "brake", lt, rt, ly);
        } else if (!g_driveNeedRT && !g_driveNeedLT && !g_driveSaid) {
            g_driveSaid = 2;
            util::log("keyboard: in the driver's seat the layer makes W and S the throttle and brake itself: nothing added");
        }
    }
    const bool lt = s && g_driveNeedLT, rt = w && g_driveNeedRT;
    if (lt || rt) inject(now + 250, lt ? 1.0f : 0.0f, rt ? 1.0f : 0.0f);
    else if (g_injOn) inject(0, 0.0f, 0.0f);
}

// Script thread, every frame (natives are safe here).
void driveAssist() {
    if (!g_driveEnabled || g_driveFault || (g_native ? g_addStubs : g_stubs).empty() || !g_giInput) return;
    const bool keys = !g_allKeysLast && gameInFront();
    const bool w = keys && GetAsyncKeyState('W') < 0, s = keys && GetAsyncKeyState('S') < 0;
    driveStep(w, s, GetTickCount64());
}

// ---- a check of the keyboard with the menu open: a few lines in Kerosene's log per run -----------------------------
// While the menu is open and you hold W, A, S or D (as Kerosene itself sees the key, through ViceHook), what each stage
// on the way to the game makes of it: the layer's own GetAsyncKeyState import (with Kerosene's stub: what the layer
// polls), Windows' GetAsyncKeyState (with ViceHook's hook), the game's GameInput keyboard reading, and the game's pad
// reading (the stand-in pad a layer builds from the keys: larp's W and S are the triggers when driving).
struct KeyCheck {
    int layer = -1, user32 = -1;  // 1 down, 0 up, -1 not looked at
    int keys = -1;                // the keyboard reading's keys, -1 none
    uint8_t vks[8] = {};
    bool pad = false;
    uint32_t buttons = 0;
    float lt = 0, rt = 0, lx = 0, ly = 0;
};
void keyCheckRead(int vk, KeyCheck* o) {
    if (g_layerAsyncSlot) o->layer = reinterpret_cast<SHORT(WINAPI*)(int)>(*g_layerAsyncSlot)(vk) < 0 ? 1 : 0;
    o->user32 = GetAsyncKeyState(vk) < 0 ? 1 : 0;
    if (!g_giInput) return;
    auto current = reinterpret_cast<GiCurrentFn>((*static_cast<void***>(g_giInput))[4]);
    void* r = nullptr;
    if (SUCCEEDED(current(g_giInput, kKindKeyboard, nullptr, &r)) && r) {
        void** vt = *static_cast<void***>(r);
        struct K { uint32_t sc, cp; uint8_t vk, dead, p0, p1; } k[16];
        const uint32_t n = reinterpret_cast<uint32_t(WINAPI*)(void*, uint32_t, K*)>(vt[kSlotKeyState])(r, 16, k);
        o->keys = int(n);
        for (uint32_t i = 0; i < n && i < 8; ++i) o->vks[i] = k[i].vk;
        reinterpret_cast<GiReleaseFn>(vt[2])(r);
    }
    r = nullptr;
    if (!g_padInput) return;  // 0.14.5 (#341, CodeRabbit): settings.ini pad_input=0: not the game's pad either
    if (SUCCEEDED(current(g_giInput, kKindGamepad, nullptr, &r)) && r) {
        void** vt = *static_cast<void***>(r);
        uint32_t st[7] = {};
        if (reinterpret_cast<GiPadFn>(vt[kSlotGamepadState])(r, st)) {
            o->pad = true;
            o->buttons = st[0];
            std::memcpy(&o->lt, &st[1], 4), std::memcpy(&o->rt, &st[2], 4);
            std::memcpy(&o->lx, &st[3], 4), std::memcpy(&o->ly, &st[4], 4);
        }
        reinterpret_cast<GiReleaseFn>(vt[2])(r);
    }
}
#ifdef _MSC_VER
int keyCheckGuarded(int vk, KeyCheck* o) { __try { keyCheckRead(vk, o); return 1; } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; } }
#else
int keyCheckGuarded(int vk, KeyCheck* o) { keyCheckRead(vk, o); return 1; }
#endif
int g_checkLines = 0;
ULONGLONG g_checkNext = 0;
void keyCheck(bool menuOpen) {
    if (!menuOpen || g_checkLines >= 8) return;
    int vk = 0;
    for (int k : {'W', 'S', 'A', 'D'})
        if (ui::keyDown(k)) {
            vk = k;
            break;
        }
    const ULONGLONG now = GetTickCount64();
    if (!vk || now < g_checkNext) return;
    g_checkNext = now + 1500;
    ++g_checkLines;
    KeyCheck o;
    if (!keyCheckGuarded(vk, &o)) {
        g_checkLines = 99;
        util::log("keyboard check: a fault reading the layer's input; no more checks this run");
        return;
    }
    auto yn = [](int v) { return v < 0 ? "not found" : v ? "down" : "UP"; };
    std::string keys = o.keys < 0 ? std::string("no keyboard reading") : o.keys == 0 ? std::string("no keys") : std::string();
    for (int i = 0; i < o.keys && i < 8; ++i)
        keys += (i ? " " : "") + (o.vks[i] >= 'A' && o.vks[i] <= 'Z' ? std::string(1, char(o.vks[i])) : util::fmt("0x%02X", o.vks[i]));
    const std::string pad = o.pad ? util::fmt("buttons 0x%04X, LT %.2f, RT %.2f, left stick %.2f %.2f", o.buttons, o.lt, o.rt, o.lx, o.ly)
                                  : std::string(g_padInput ? "no pad reading" : "not read (pad_input=0)");
    util::log("keyboard check (menu open, %c held): the layer's GetAsyncKeyState says %s; Windows' (through ViceHook) %s; "
              "the game's keyboard reading: %s; the game's pad: %s", vk, yn(o.layer), yn(o.user32), keys.c_str(), pad.c_str());
}

}  // namespace

// ==============================================================================================================

// settings.ini pad_input (on unless it says 0). Off: util::padState reads nothing and every keep below is a no-op.
bool enabled() {
    readSettings();
    return g_padInput;
}

bool readHid(util::Pad* io, int* family) {
    if (!enabled()) return false;  // before the reader thread: it is never started
    ensureThread();
    g_hidButtons = 0;
    if (g_open.load() == 0) return false;
    std::lock_guard<std::mutex> lk(g_mutex);
    const ULONGLONG now = GetTickCount64();  // under the lock: every stamp in g_latest is from before it
    bool any = false;
    int fam = -1;
    for (const Latest& l : g_latest) {
        if (now > l.at && now - l.at > 500) continue;  // a pad that's on reports many times a second
        any = true;
        const State& s = l.state;
        io->buttons |= s.buttons;
        io->leftTrigger = std::max(io->leftTrigger, s.lt), io->rightTrigger = std::max(io->rightTrigger, s.rt);
        if (std::abs(int(s.lx)) + std::abs(int(s.ly)) > std::abs(int(io->lx)) + std::abs(int(io->ly))) io->lx = s.lx, io->ly = s.ly;
        if (std::abs(int(s.rx)) + std::abs(int(s.ry)) > std::abs(int(io->rx)) + std::abs(int(io->ry))) io->rx = s.rx, io->ry = s.ry;
        if (s.buttons && fam < 0) fam = familyOf(l.kind);  // the pad being pressed decides the labels
        if (s.buttons && emulable(l.kind)) g_hidButtons |= s.buttons, g_hidKind = l.kind;  // for emuTick
    }
    if (family && fam >= 0) *family = fam;
    return any;
}

int connectedFamily() {
    std::lock_guard<std::mutex> lk(g_mutex);
    const ULONGLONG now = GetTickCount64();
    bool sony = false, nintendo = false;
    for (const Latest& l : g_latest) {
        if (now > l.at && now - l.at > 500) continue;
        sony = sony || familyOf(l.kind) == 1;
        nintendo = nintendo || familyOf(l.kind) == 2;
    }
    return sony ? 1 : nintendo ? 2 : 0;
}

void padSeen() { g_padSeen = true; }

// Drivetrain & Sound (#211, Daniel210191): the shift, clutch and range buttons the drivetrain has taken, kept from the
// game while it holds them. Renewed every frame on the script fiber, so they come back 95 ms after it stops asking (the
// game's pause menu, leaving the car, Kerosene going away). The menu and the camera modes come first: while the menu is
// open or a camera mode keeps the pad, this keeps nothing and says so (false: the drivetrain doesn't shift from the pad).
// For the 0.4 s the menu's keep lasts after it closes, the menu's own buttons (d-pad, A, B) stay kept beside the
// drivetrain's, so the press that closed the menu still doesn't reach the game (the PR's version replaced them after
// 110 ms).
bool drivingMask(unsigned int hide) {
    static bool owned = false;
    const ULONGLONG now = GetTickCount64();
    const bool menuOpen = g_lastKeep && now - g_lastKeep < 110;
    const bool camera = g_camKeepAt != 0;
    if (!g_padInput || !g_filterEnabled || g_stubs.empty() || menuOpen || camera) {
        owned = false;
        return false;
    }
    if (!hide && !owned) return true;
    const bool menuTail = g_lastKeep && now - g_lastKeep < 410;  // keepFromGame's until: 400 ms past the last frame
    for (StubData* d : g_stubs) {
        d->keep = ~(hide | (menuTail ? kGiNav : 0u));
        if (hide) {
            const ULONGLONG until = d->until;
            d->until = std::max<ULONGLONG>(until, now + 95);
        } else if (!menuTail) {
            d->until = 0;
        }
    }
    owned = hide != 0;
    return true;
}

void keepFromGame() {
    if (!enabled()) return;  // settings.ini pad_input=0: the pad is the game's
    const ULONGLONG now = GetTickCount64(), until = now + 400;
    g_lastKeep = now;
    if (g_filterEnabled)
        for (StubData* d : g_stubs) {
            if (!g_camKeepAt) d->keep = ~kGiNav;  // #211: the menu's buttons, not a driving mask left from before it opened
            d->until = until;
        }
    if (g_hid && g_filterEnabled) g_hid->until = until;  // darner's own reader (hidTick)
    if (g_emu) g_emu->block = until;  // the emulated Xbox pad too
}

void keepCameraPad(bool rightStick) {
    if (!enabled()) return;  // settings.ini pad_input=0: the pad is the game's
    const ULONGLONG now = GetTickCount64(), until = now + 400;
    g_camKeepAt = now;
    g_camAsked = true;
    if (!g_filterEnabled) return;  // settings.ini pad_game_filter=0: the game's pad is left alone
    for (StubData* d : g_stubs) {
        d->orUntil = 0;  // nor one the combo guard was handing on
        d->keep = 0;  // every button (the menu's own reading is Kerosene's, not the game's)
        d->until = until;
        d->zeroUntil = until;
        if (rightStick) d->zeroRUntil = until;
    }
    g_camEmuRight.store(rightStick);
    g_camEmuUntil.store(until);
}

// Only the triggers: the shop menus opened here zoom with them, and the game's own shop camera took the picture every other frame
// while one was held. Its menu needs everything else, the left stick too.
void keepTriggers() {
    if (!g_padInput || !g_filterEnabled) return;  // settings.ini pad_input=0: the pad is the game's
    const ULONGLONG until = GetTickCount64() + 200;
    for (StubData* d : g_stubs) d->zeroTUntil = until;
}

bool cameraPadKept() { return g_padInput && g_filterEnabled && !g_stubs.empty(); }

// 0.13.0, the pad combo guard (ui.cpp, every frame): XInput bits to GameInput's, and back (layerButtons).
const struct { uint32_t x, gi; } kGiMap[] = {
    {0x0001, 0x40}, {0x0002, 0x80}, {0x0004, 0x100}, {0x0008, 0x200}, {0x0010, 0x1}, {0x0020, 0x2}, {0x0040, 0x1000},
    {0x0080, 0x2000}, {0x0100, 0x400}, {0x0200, 0x800}, {0x1000, 0x4}, {0x2000, 0x8}, {0x4000, 0x10}, {0x8000, 0x20}};
uint32_t giBits(uint32_t x) {
    uint32_t g = 0;
    for (const auto& m : kGiMap) if (x & m.x) g |= m.gi;
    return g;
}
uint32_t xinputBits(uint32_t gi) {
    uint32_t x = 0;
    for (const auto& m : kGiMap) if (gi & m.gi) x |= m.x;
    return x;
}
// 0.13.1 (#258): the guard holds only kGuardLapseMs past the last call, so it lets go by itself when Kerosene's frames
// stop (the game's pause menu, its map and settings, a load) or Kerosene goes away; and with nothing to keep, it's off.
bool guardPad(uint32_t hide, uint32_t pass, uint32_t passMs, uint32_t used) {
    if (!g_padInput || !g_filterEnabled || g_stubs.empty()) return false;
    const ULONGLONG now = GetTickCount64();
    if (g_camKeepAt) pass = 0;  // a camera mode or an addon has the whole pad: nothing is handed on
    const uint32_t keep = ~giBits(hide), bits = giBits(pass);
    const ULONGLONG until = pass && passMs ? now + passMs : 0;
    const ULONGLONG guardUntil = hide || pass ? now + kGuardLapseMs : 0;
    if (g_native) g_natData->combo = giBits(used);
    for (StubData* d : g_stubs) {
        if (!guardUntil) d->gUntil = 0;  // first: the stub stops applying the guard before its values change
        d->orBits = bits;
        d->orUntil = until;
        d->gkeep = keep;
        if (guardUntil) d->gUntil = guardUntil;
    }
    return true;
}

// 0.13.1 (#258): the buttons the layer hands the game right now (its own GetGamepadState, before the stub), as XInput
// bits. Under larp and its forks that includes the stand-in pad it builds from the keyboard (mnk.rs), which Kerosene's
// own pad reading never sees: the combo guard hands such a press on (ui.cpp). False: none to be had (no GameInput, no
// gamepad reading, or a fault, said once in the log and not asked again).
bool g_layerButtonsFault = false;
bool layerButtons(uint32_t* xinput) {
    *xinput = 0;
    if (g_native) {  // the native pads: as the layer last wrote them, before the filter. Never GameInput's: that can be another pad
        if (!g_padInput || !g_filterEnabled || g_natData->seenAt + kNatStaleMs < GetTickCount64()) return false;
        *xinput = xinputBits(uint32_t(g_natData->seen));
        return true;
    }
    if (g_layerButtonsFault || !g_padInput || !g_filterEnabled || !g_giInput || g_stubs.empty()) return false;
    uint32_t gi = 0;
    const int r = giLayerButtonsGuarded(&gi);
    if (r < 0) {
        g_layerButtonsFault = true;
        util::log("pads: a fault asking the layer for its pad: the combo guard no longer tells the keyboard's stand-in "
                  "pad apart");
        return false;
    }
    if (r == 0) return false;
    *xinput = xinputBits(gi);
    return true;
}

void tick() {
    static bool said = false;
    if (!said && enabled()) {
        said = true;
        HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
        const bool padApi = vh && GetProcAddress(vh, "getPadState");
        util::log("pads: Xbox pads (and Steam Input / DS4Windows) through %s%s; PlayStation (DualShock 4, DualSense, Edge) "
                  "and Switch Pro pads read by Aerosine itself (HID, USB and Bluetooth, read only)",
                  padApi ? "ViceHook" : "XInput", GetModuleHandleW(L"SDL3.dll") ? ", and the layer's SDL3 pads through ViceHook" : "");
    }
    std::vector<std::string> lines;
    {
        std::lock_guard<std::mutex> lk(g_mutex);
        lines.swap(g_logs);
    }
    for (const std::string& l : lines) util::log("%s", l.c_str());
    readSettings();
    // 0.12.0: no camera mode asked for the pad since the last tick: the game's buttons are its own again but the menu's, and
    // its triggers and sticks with them. By the frame, not only by the clock: a slow frame doesn't let a button through
    // before the camera mode or the addon asks again (when frames stop altogether, all of it lapses 0.4 s after the last ask).
    if (g_camKeepAt && !g_camAsked && GetTickCount64() - g_camKeepAt > 60) {
        g_camKeepAt = 0;
        g_camEmuUntil.store(0);
        for (StubData* d : g_stubs) d->keep = ~kGiNav, d->zeroUntil = 0, d->zeroRUntil = 0;
    }
    g_camAsked = false;
    keyCheck(g_menuKeysAsked);  // with the menu open: where a held W, A, S or D gets to (a few log lines per run)
    g_menuKeysAsked = false;
    publishKeys();  // last frame's keyboard requests (pads::block)
    publishPresses();
    nativeTick();  // before GameInput: with the native pads filtered, its pad stub only adds the throttle and brake
    giInstall();
    hidTick();
    scanTick();
    emuTick();
    sdlNoteTick();
    driveAssist();
}

// A native build: the game is the process's own program, not an image a layer mapped. Not with VISE, whose plugins hear
// their keys from the same window messages: the menu would lose them (found by DarthPotato on Anachronic, #558). ViceHook
// asks Windows.
bool keepsPresses() {
    if (!g_pressesEnabled || !getGameBase() || getGameBase() != static_cast<void*>(GetModuleHandleW(nullptr))) return false;
    static const bool vise = GetModuleHandleW(L"vise_core.dll") != nullptr;
    static bool said = false;
    if (!said) {
        said = true;
        util::log(vise ? "keyboard: a native build with VISE: the menu's key presses can also reach the game"
                       : "keyboard: a native build, which also hears of keys from its window: the open menu's presses are kept from that "
                         "too (settings.ini menu_key_messages=0: not)");
    }
    return !vise;
}
bool pressWanted(int vk) {
    return vk > 0 && vk < 256 && GetTickCount64() < g_pressUntil.load() && (g_pressBits[vk >> 3].load() >> (vk & 7) & 1) != 0;
}

void block(uint32_t what) {
    // Not for the whole keyboard alone (Noclip, Freecam and Spooner Mode with the menu closed): the layer's own panel hears its
    // keys from the same messages.
    if ((what & kBlockMenuKeys) && keepsPresses()) {
        what & VH_BLOCK_KEYBOARD ? addAllKeys(g_pressReq) : addMenuKeys(g_pressReq);
        g_pressReqAny = true;
    }
    if (!enabled()) what &= ~uint32_t(VH_BLOCK_PAD_NAV);  // settings.ini pad_input=0: neither ViceHook's block nor ours
    uint32_t vh = what & VH_BLOCK_PAD_NAV;
    if (what & VH_BLOCK_KEYBOARD) {
        vh |= VH_BLOCK_KEYBOARD;  // ViceHook's too (GetAsyncKeyState for every caller), as before
        g_allKeysReq = true;
        addAllKeys(g_keyReq);
        g_keyReqAny = true;
    } else if (what & kBlockMenuKeys) {
        if (keyFilterOn()) {
            addMenuKeys(g_keyReq);
            g_keyReqAny = true;
            g_menuKeysAsked = true;
        } else {
            vh |= VH_BLOCK_KEYBOARD;  // no keyboard filter in this layer: the whole keyboard, as before 0.10.2
        }
    }
    if (vh) blockGameInput(vh);
    if (what & VH_BLOCK_PAD_NAV) keepFromGame();
}

// Key Bindings' Keep From Game (0.11.0): one key, this frame, through the same per-key filter as the open menu's keys.
bool blockKey(int vk) {
    if (vk <= 0 || vk >= 256 || !keyFilterOn()) return false;
    g_keyReq[vk >> 3] |= BYTE(1 << (vk & 7));
    g_keyReqAny = true;
    if (keepsPresses()) {
        g_pressReq[vk >> 3] |= BYTE(1 << (vk & 7));
        g_pressReqAny = true;
    }
    return true;
}

void shutdown() {
    g_stop.store(true);  // the reader ends at its next wake-up (it holds its own reference to Kerosene.asi)
    g_pressUntil = 0;
    if (instance::otherCopyOwns()) return;  // another copy took the game over: the stubs and what they keep are its now
    for (StubData* d : g_stubs) d->until = 0, d->injUntil = 0, d->zeroUntil = 0, d->zeroRUntil = 0, d->zeroTUntil = 0, d->gUntil = 0, d->gkeep = ~0u, d->orUntil = 0;  // the game's own buttons and triggers again at once; the
                                                                   // stubs stay, passing through
    for (StubData* d : g_addStubs) d->injUntil = 0;
    if (g_hid) g_hid->until = 0;
    if (g_emu) g_emu->block = 0;
    g_camEmuUntil.store(0);
    if (g_kb) g_kb->until = 0;  // every key back to the game at once; the key stubs stay, passing through
    // The emulated pad isn't stopped here: after a hot reload the next copy carries it on (its slot stays set), and
    // with no copy left it lapses by itself once the reader is gone (fresh for at most a second).
}

}  // namespace pads

#else  // not Windows (tests/sim): no HID, no GameInput

namespace pads {
bool enabled() { return true; }
bool readHid(util::Pad*, int*) { return false; }
int connectedFamily() { return 0; }
void padSeen() {}
void keepFromGame() {}
int g_simCamKeep = 0;           // frames a camera mode kept the pad from the game (sim.cpp)
bool g_simCamRight = false;     // ... with the right stick too, last time
void keepCameraPad(bool rightStick) { ++g_simCamKeep; g_simCamRight = rightStick; }
uint32_t g_simGuardHide = 0, g_simGuardPass = 0;  // the combo guard's last call (sim.cpp)
bool guardPad(uint32_t hide, uint32_t pass, uint32_t passMs, uint32_t) { g_simGuardHide = hide; g_simGuardPass = passMs ? pass : 0; return true; }
uint32_t g_simLayerButtons = 0;  // 0.13.1: what the simulated layer hands the game beyond the pad (its stand-in pad)
bool g_simLayerPad = false;      // ... and whether it has a gamepad reading at all
bool layerButtons(uint32_t* xinput) { *xinput = g_simLayerPad ? g_simLayerButtons : 0; return g_simLayerPad; }
void keepTriggers() {}
bool cameraPadKept() { return true; }  // the simulated game reads no pad of its own: nothing turns twice
void tick() {}
bool keepsPresses() { return false; }  // the simulator has no window
bool pressWanted(int) { return false; }
void block(uint32_t what) {  // the simulator: ViceHook's flags (no keyboard filter here, so the menu's keys are every key)
    uint32_t vh = what & (VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV);
    if (what & kBlockMenuKeys) vh |= VH_BLOCK_KEYBOARD;
    if (vh) blockGameInput(vh);
}
bool g_simKeyFilter = false;  // a test turns the keyboard filter on (sim.cpp)
std::vector<int> g_simBlocked;  // the keys blockKey kept this frame
bool blockKey(int vk) {
    if (!g_simKeyFilter || vk <= 0 || vk >= 256) return false;
    g_simBlocked.push_back(vk);
    return true;
}
bool drivingMask(unsigned int) { return false; }
void shutdown() {}
}  // namespace pads

#endif
