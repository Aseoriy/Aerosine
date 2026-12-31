// Kerosene - Spooner: place objects, vehicles and peds from a free camera, in the spirit of Menyoo's Object Spooner
// for GTA V (0.10.3, by Kyuhl; first released as the Spooner addon, github.com/Kyuhl/spooner-kerosene).
//
// Spooner Mode (its hotkey: Settings > Hotkeys): a script camera you fly (WASD, mouse look), a crosshair, and a
// box around what's under it. Left click selects an object, vehicle or ped, holding the left button drags it with the
// camera, the wheel pushes it nearer or farther, and Shift / Alt / Ctrl with the wheel turn it. Every key used in
// Spooner Mode can be changed (Spooner > Controls). Pages: spawn objects (objects.txt), vehicles and peds (Kerosene's
// own lists), edit the selected one exactly, attach it to a vehicle, and the list of everything the Spooner touched.
//
// Rotations: the camera's units are settled when Spooner Mode starts (g_camDeg); entity rotations are learnt from the first entity read
// (radians on build 1.0.2.1). The pages show degrees.
//
// The mouse (tested in game on larp, 2026-12-11): the left and right buttons are polled each frame with win32u's
// NtUserGetAsyncKeyState, the system call under GetAsyncKeyState (ViceHook's keyboard block hides keys from
// GetAsyncKeyState for every caller). The wheel arrives only as WM_MOUSEWHEEL in the game window's procedure (larp:
// crates/larp-hle/src/modules/lifecycle.rs -> gameinput::mouse::handle_window_message), so the Spooner puts a forwarder
// in front of that procedure: a few bytes of code in memory of its own, never freed, that calls the Spooner's function
// while one is set and otherwise passes every message straight on. DllMain's detach only clears the function, so the
// window never calls into a Kerosene.asi that's gone, and a reload reuses the same forwarder (found through a window
// property). While Spooner Mode has the mouse, the forwarder keeps the wheel and the clicks from the game (no weapon
// switching); the game's firing is switched off as well, since larp also polls the buttons.
// Tried and dropped: low-level mouse and keyboard hooks, a WH_GETMESSAGE hook (no events; the keyboard hook crashed).
//
// 0.12.0, on merge: the pad (every pad Kerosene reads, util::padState): left stick flies, right stick looks, the
// triggers fly down and up, A selects and drags, B deselects, LB / RB turn the selection (held with the right stick:
// rotate it freely), and the rest as on Spooner > Controls; the game gets none of the pad meanwhile
// (pads::keepCameraPad), so your frozen character no longer walks on the spot. The flight eases in and out. The object
// browser (Tab / Y): everything you can spawn without leaving Spooner Mode, drawn where the menu sits in its theme.
#include "kerosene.h"
#include "click_claim.h"
#include "mouse_turn.h"
#include "camera_motion.h"
#include "toast_layout.h"
#include "window_chain.h"

#include <atomic>
#include <cctype>
#include <cstring>
#include <unordered_map>
#if defined(_WIN32) && defined(_MSC_VER)
#include <initializer_list>
#endif

namespace spooner {
namespace {
// ---- small maths ----
Vector3 vec(float x, float y, float z) { return game::vec(x, y, z); }
Vector3 add(Vector3 a, Vector3 b) { return vec(a.x + b.x, a.y + b.y, a.z + b.z); }
Vector3 sub(Vector3 a, Vector3 b) { return vec(a.x - b.x, a.y - b.y, a.z - b.z); }
Vector3 mul(Vector3 a, float k) { return vec(a.x * k, a.y * k, a.z * k); }
float dot(Vector3 a, Vector3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vector3 cross(Vector3 a, Vector3 b) { return vec(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
float len(Vector3 a) { return std::sqrt(dot(a, a)); }
float wrapDeg(float a) {
    while (a > 180.f) a -= 360.f;
    while (a < -180.f) a += 360.f;
    return a;
}
bool exists(const Entity& e) { return game::exists(e); }

// ============================================================================================
//  mouse: buttons polled, the wheel through a forwarder in front of the game window's procedure
// ============================================================================================
namespace mouse {
std::atomic<int> g_wheel{0};
std::atomic<bool> g_eat{false};
std::atomic<bool> g_regrabClick{false};  // the left click that gave larp the mouse back: not a Spooner click

bool gameFocused() {
    HWND w = GetForegroundWindow();
    DWORD pid = 0;
    if (w) GetWindowThreadProcessId(w, &pid);
    return w && pid == GetCurrentProcessId();
}

#if defined(_WIN32) && defined(_MSC_VER)
bool g_ateL = false, g_ateR = false, g_ateM = false;  // window thread only
clicks::Claim g_claim;                                // window thread only
// For the log, which is the script thread's: a click the layer got, or its first one that didn't bring the mouse back.
enum { kNoteGiven = 1, kNoteKept = 2 };
std::atomic<int> g_note{0};
RECT g_noteClip{}, g_noteWin{};  // written before g_note is set, read after
void note(HWND h, int what) {
    if (g_note.load() != 0) return;
    GetClipCursor(&g_noteClip);
    GetWindowRect(h, &g_noteWin);
    g_note = what;
}
void logNote() {
    const int n = g_note.load();
    if (!n) return;
    util::log("spooner: the layer doesn't hold the mouse (cursor kept in %ld %ld to %ld %ld, window %ld %ld to %ld %ld): %s",
              g_noteClip.left, g_noteClip.top, g_noteClip.right, g_noteClip.bottom, g_noteWin.left, g_noteWin.top,
              g_noteWin.right, g_noteWin.bottom,
              n == kNoteGiven ? "this left click is the layer's, to take it back" : "the clicks are the Spooner's all the same");
    g_note = 0;
}

struct Fwd {
    volatile uint64_t fn;     // the Spooner's procedure, or 0
    uint64_t orig;            // the procedure it was put in front of
    uint64_t callWindowProc;  // user32!CallWindowProcW
    uint64_t top;             // 0.15.0 (#385): the message being handed on (window_chain.h)
    uint8_t code[64];
};
Fwd* g_fwd = nullptr;
const wchar_t kProp[] = L"Aerosine.Spooner.WndProcForwarder.1";

// larp holds the mouse (for mouse look) by clipping the cursor to a 1x1 box at the window's centre. It lets go when the
// window loses focus (Alt+Tab) and takes it again on the next left click in the window. Only larp and its forks are known
// to work that way (Vodka since 0.10.1, SHADDER since 0.13.1: their F6 cursor lock is larp's): anywhere else an unclipped
// cursor proves nothing, and letting clicks through would let the game have them.
// 0.14.1 (Maksim1235678901's pull request #293): Vodka 0.7.7 holds it by clipping the cursor one pixel inside each edge
// of the window's client area instead, so every left click looked like the one that takes the mouse back, and Spooner's
// left-click select and drag never worked there (X did). On Vodka exactly that rectangle counts as held too. An
// unclipped fullscreen desktop is the client area with no inset, so it still lets the first click after Alt+Tab through.
bool vodkaClip(const RECT& clip, POINT tl, POINT br) {
    return br.x - tl.x > 4 && br.y - tl.y > 4 &&
           clip.left == tl.x + 1 && clip.top == tl.y + 1 &&
           clip.right == br.x - 1 && clip.bottom == br.y - 1;
}

bool larpHasMouse(HWND h) {
    if (ui::layer() != ui::Layer::Larp && ui::layer() != ui::Layer::Vodka && ui::layer() != ui::Layer::Shadder) return true;
    RECT r;
    if (!GetClipCursor(&r)) return true;
    if (r.right - r.left <= 4 && r.bottom - r.top <= 4) return true;
    if (ui::layer() != ui::Layer::Vodka && !ui::underShadderNative()) return false;  // SHADDER Native: Tequila's engine (0.15.5)
    RECT client;
    if (!GetClientRect(h, &client)) return false;
    POINT tl{client.left, client.top}, br{client.right, client.bottom};
    return ClientToScreen(h, &tl) && ClientToScreen(h, &br) && vodkaClip(r, tl, br);
}

// 0.15.0: the camera turned by the cursor's own steps (mouse_turn.h). While the layer doesn't hold the mouse it's kept in
// the game's window (one pixel further in than Vodka does, to tell the two apart) and hidden.
std::atomic<bool> g_ours{false};
RECT g_ourClip{}, g_ourWish{};  // as Windows set it, and as asked for
mouseturn::Turn g_turn;
bool g_turnSaid = false;
// The mouse's own counts, from the raw input messages the layer asked Windows for (camera_motion.h, Source).
std::atomic<bool> g_rawOn{false};
std::atomic<long> g_rawX{0}, g_rawY{0};
cammotion::Source g_source;
const char* g_sourceName = "not moved";
void noteRaw(LPARAM lp) {
    RAWINPUT ri;
    UINT size = sizeof ri;
    if (GetRawInputData(reinterpret_cast<HRAWINPUT>(lp), RID_INPUT, &ri, &size, sizeof(RAWINPUTHEADER)) == UINT(-1) ||
        ri.header.dwType != RIM_TYPEMOUSE || (ri.data.mouse.usFlags & MOUSE_MOVE_ABSOLUTE))
        return;  // absolute: a tablet or a remote desktop
    g_rawX += ri.data.mouse.lLastX;
    g_rawY += ri.data.mouse.lLastY;
}
void letGo() {
    if (!g_ours.exchange(false)) return;
    RECT now;
    if (GetClipCursor(&now) && EqualRect(&now, &g_ourClip)) ClipCursor(nullptr);
}
// Script thread, each frame. RAWOK: the mouse's own counts may be used. GAME: how far the game's camera turned, in radians.
// The steps to turn by, in counts or pixels; true: counts.
bool turn(HWND h, bool on, bool rawOk, float game, float* dx, float* dy) {
    *dx = *dy = 0.f;
    const long rx = g_rawX.exchange(0), ry = g_rawY.exchange(0);
    RECT clip, client;
    POINT cur, tl{0, 0};
    static POINT s_cur{0, 0};
    on = on && h && GetForegroundWindow() == h && GetClipCursor(&clip) && GetClientRect(h, &client) && client.right > 16 &&
         client.bottom > 16 && ClientToScreen(h, &tl) && GetCursorPos(&cur);
    g_rawOn = on && rawOk;
    if (!on) {
        letGo();
        g_turn.frame(false, 0, 0, 0.f);
        if (!h) g_source.reset(), g_sourceName = "not moved";
        return false;
    }
    const ui::Layer l = ui::layer();
    const bool known = l == ui::Layer::Larp || l == ui::Layer::Vodka || l == ui::Layer::Shadder;
    const bool box = clip.right - clip.left <= 4 && clip.bottom - clip.top <= 4;  // larp's: the cursor can't move
    if (larpHasMouse(h)) {
        g_ours = false;  // the layer's own clip is in place by now
    } else {
        const RECT wish{tl.x + 2, tl.y + 2, tl.x + client.right - 2, tl.y + client.bottom - 2};
        if (!g_ours.load() || !EqualRect(&clip, &g_ourClip) || !EqualRect(&wish, &g_ourWish)) {
            ClipCursor(&wish);
            GetClipCursor(&g_ourClip);  // cut to the screen where the window reaches past it
            g_ourWish = wish;
        }
        g_ours = true;
    }
    const bool cursorMoved = !box && std::labs(cur.x - s_cur.x) + std::labs(cur.y - s_cur.y) >= 8;
    s_cur = cur;
    if (g_source.raw(rawOk, rx || ry, cursorMoved)) {
        g_turn.frame(false, 0, 0, 0.f);
        g_sourceName = "its own counts";
        *dx = float(rx);
        *dy = float(ry);
        return true;
    }
    if (!known || box) {
        g_turn.frame(false, 0, 0, 0.f);
        g_sourceName = "through the game's camera";
        return false;
    }
    const mouseturn::Step s = g_turn.frame(true, cur.x, cur.y, game);
    if (s.putBack) {
        SetCursorPos(tl.x + client.right / 2, tl.y + client.bottom / 2);
        if (GetCursorPos(&cur)) g_turn.rests(cur.x, cur.y);
        s_cur = cur;
    }
    *dx = s.dx;
    *dy = s.dy;
    if (s.dx != 0.f || s.dy != 0.f) {
        g_sourceName = "the cursor's steps";
        if (!g_turnSaid) util::log("spooner: the mouse's own counts don't reach Aerosine: the cursor's steps turn the camera");
        g_turnSaid = true;
    } else if (g_turn.games()) {
        g_sourceName = "through the game's camera";
    }
    return false;
}

LRESULT CALLBACK proc(HWND h, UINT m, WPARAM wp, LPARAM lp) {
    const bool eat = g_eat.load();
    switch (m) {
    case WM_SETCURSOR:
        if (g_ours.load() && LOWORD(lp) == HTCLIENT) {  // no arrow over the crosshair
            SetCursor(nullptr);
            return TRUE;
        }
        break;
    case WM_INPUT:
        if (g_rawOn.load(std::memory_order_relaxed)) noteRaw(lp);
        break;
    case WM_MOUSEWHEEL:
        g_wheel += short(HIWORD(wp)) / WHEEL_DELTA;
        if (eat) return 0;
        break;
    case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK:
        if (eat) {
            const bool held = g_ours.load() || larpHasMouse(h);  // or Kerosene does (turn)
            if (g_claim.layers(held)) {  // let larp take the mouse back (after Alt+Tab); not a Spooner click
                g_regrabClick = true;
                note(h, kNoteGiven);
                break;
            }
            static bool s_kept = false;  // 0.15.0: once per loss is enough for the log
            if (!held && !s_kept) note(h, kNoteKept);
            s_kept = !held;
            g_ateL = true;
            return 0;
        }
        break;
    case WM_KILLFOCUS:
        g_claim.focusLost();
        break;
    case WM_LBUTTONUP:
        if (g_ateL) { g_ateL = false; return 0; }
        break;
    case WM_RBUTTONDOWN: case WM_RBUTTONDBLCLK:
        if (eat) { g_ateR = true; return 0; }
        break;
    case WM_RBUTTONUP:
        if (g_ateR) { g_ateR = false; return 0; }
        break;
    case WM_MBUTTONDOWN: case WM_MBUTTONDBLCLK:
        if (eat) { g_ateM = true; return 0; }
        break;
    case WM_MBUTTONUP:
        if (g_ateM) { g_ateM = false; return 0; }
        break;
    default:
        break;
    }
    return winchain::pass(g_fwd->orig, g_fwd->top, h, m, wp, lp);
}

void put64(uint8_t*& p, uint64_t v) { memcpy(p, &v, 8); p += 8; }
void put(uint8_t*& p, std::initializer_list<uint8_t> b) { for (uint8_t x : b) *p++ = x; }

Fwd* makeForwarder() {
    auto* f = static_cast<Fwd*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    if (!f) return nullptr;
    f->fn = 0;
    f->callWindowProc = reinterpret_cast<uint64_t>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "CallWindowProcW"));
    uint8_t* p = f->code;
    put(p, {0x48, 0xA1}); put64(p, reinterpret_cast<uint64_t>(&f->fn));             // mov rax, [fn]
    put(p, {0x48, 0x85, 0xC0});                                                     // test rax, rax
    put(p, {0x74, 0x02});                                                           // jz +2
    put(p, {0xFF, 0xE0});                                                           // jmp rax (same arguments)
    put(p, {0x48, 0x83, 0xEC, 0x38});                                               // sub rsp, 38h
    put(p, {0x4C, 0x89, 0x4C, 0x24, 0x20});                                         // mov [rsp+20h], r9 (lParam, 5th)
    put(p, {0x4D, 0x89, 0xC1});                                                     // mov r9, r8 (wParam)
    put(p, {0x49, 0x89, 0xD0});                                                     // mov r8, rdx (message)
    put(p, {0x48, 0x89, 0xCA});                                                     // mov rdx, rcx (window)
    put(p, {0x48, 0xA1}); put64(p, reinterpret_cast<uint64_t>(&f->orig));           // mov rax, [orig]
    put(p, {0x48, 0x89, 0xC1});                                                     // mov rcx, rax
    put(p, {0x48, 0xA1}); put64(p, reinterpret_cast<uint64_t>(&f->callWindowProc)); // mov rax, [CallWindowProcW]
    put(p, {0xFF, 0xD0});                                                           // call rax
    put(p, {0x48, 0x83, 0xC4, 0x38});                                               // add rsp, 38h
    put(p, {0xC3});                                                                 // ret
    FlushInstructionCache(GetCurrentProcess(), f, 4096);
    return f;
}

bool attach(HWND w) {
    if (!w) return false;
    if (!g_fwd) g_fwd = static_cast<Fwd*>(GetPropW(w, kProp));  // a forwarder from an earlier load
    if (!g_fwd) {
        Fwd* f = makeForwarder();
        if (!f || !f->callWindowProc) return false;
        f->orig = static_cast<uint64_t>(GetWindowLongPtrW(w, GWLP_WNDPROC));
        if (!f->orig) return false;
        const LONG_PTR was = SetWindowLongPtrW(w, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(f->code));
        if (!was) return false;
        f->orig = static_cast<uint64_t>(was);
        SetPropW(w, kProp, f);
        g_fwd = f;
    }
    InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&g_fwd->fn), reinterpret_cast<LONG64>(&proc));
    return true;
}
void detach() {
    g_eat = false;
    g_rawOn = false;
    letGo();
    if (g_fwd) InterlockedExchange64(reinterpret_cast<volatile LONG64*>(&g_fwd->fn), 0);  // pass everything on again
}

using AsyncFn = SHORT(WINAPI*)(int);
AsyncFn asyncFn() {
    static AsyncFn fn = [] {
        AsyncFn f = nullptr;
        if (HMODULE w = GetModuleHandleW(L"win32u.dll")) f = reinterpret_cast<AsyncFn>(GetProcAddress(w, "NtUserGetAsyncKeyState"));
        if (!f) util::log("spooner: NtUserGetAsyncKeyState not found, using GetAsyncKeyState (clicks may not register)");
        return f ? f : &GetAsyncKeyState;
    }();
    return fn;
}
bool button(int vk) {
    if (!gameFocused()) return false;
    const bool isDown = (asyncFn()(vk) & 0x8000) != 0;
    if (vk == VK_LBUTTON && g_regrabClick.load()) {
        if (!isDown) g_regrabClick = false;  // that click is over
        return false;
    }
    return isDown;
}
#else
bool attach(HWND) { return false; }
void logNote() {}
void letGo() {}
const char* g_sourceName = "the game's camera";
bool turn(HWND, bool, bool, float, float* dx, float* dy) { *dx = *dy = 0.f; return false; }
void detach() {}
bool button(int) { return false; }
#endif
void take(bool on) { g_eat = on; }
int takeWheel() { return g_wheel.exchange(0); }
}  // namespace mouse

// ============================================================================================
//  models: sizes, names and lists
// ============================================================================================
constexpr uint64_t kGetModelDimensions = 0x2FAB58182347222Aull;
constexpr uint64_t kGetShapeTestResult = 0xAEF704E212175383ull;

// The model's box (min and max corners, model space); a 1 m cube when the game gives nothing usable. Cached.
struct Box { Vector3 mn, mx; bool real = false; };
Box dims(uint64_t key) {
    static std::unordered_map<uint64_t, Box> cache;
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    Box b{vec(-0.5f, -0.5f, -0.5f), vec(0.5f, 0.5f, 0.5f), false};
    alignas(16) float mn[8] = {}, mx[8] = {};
    if (key && game::nativeOk(kGetModelDimensions)) vh::invoke<void>(kGetModelDimensions, key, reinterpret_cast<Any>(mn), reinterpret_cast<Any>(mx));
    const float w = mx[0] - mn[0], l = mx[1] - mn[1], h = mx[2] - mn[2];
    if (std::isfinite(w) && std::isfinite(l) && std::isfinite(h) && w > 0.01f && l > 0.01f && h > 0.01f && w < 300.f &&
        l < 300.f && h < 300.f) {
        b.mn = vec(mn[0], mn[1], mn[2]);
        b.mx = vec(mx[0], mx[1], mx[2]);
        b.real = true;
    }
    if (cache.size() < 4096) cache[key] = b;
    return b;
}

// Entity rotation units: 0 not known yet (radians assumed), 1 degrees, 2 radians.
int g_entUnits = 0;
float entToDeg(float v) { return g_entUnits == 1 ? v : v * 57.2957795f; }
float degToEnt(float d) { return g_entUnits == 1 ? d : d * 0.0174532925f; }
void learnUnits(const Entity& e) {
    if (g_entUnits || !exists(e)) return;
    const float h = ENTITY::GET_ENTITY_HEADING(e);
    const Vector3 r = ENTITY::GET_ENTITY_ROTATION(e, 2);
    if (std::fabs(h) < 0.3f) return;  // too small to tell
    if (std::fabs(h) > 6.4f || std::fabs(r.z) > 6.4f) g_entUnits = 1;
    else if (std::fabs(r.z - h) < 0.03f) g_entUnits = 2;
    else if (std::fabs(r.z - h * 57.2957795f) < 1.5f) g_entUnits = 1;
    if (g_entUnits) util::log("spooner: entity rotations are %s", g_entUnits == 1 ? "degrees" : "radians");
}
Vector3 rotDeg(const Entity& e) {
    learnUnits(e);
    const Vector3 r = ENTITY::GET_ENTITY_ROTATION(e, 2);
    return vec(entToDeg(r.x), entToDeg(r.y), entToDeg(r.z));
}
void setRotDeg(const Entity& e, Vector3 d) {
    ENTITY::SET_ENTITY_ROTATION(e, vec(degToEnt(wrapDeg(d.x)), degToEnt(wrapDeg(d.y)), degToEnt(wrapDeg(d.z))), 2, TRUE);
}

enum Kind { kObject = 0, kVehicle = 1, kPed = 2 };
struct Item { std::string name; uint64_t key = 0; };
struct Cat { std::string name; std::vector<Item> items; };
std::vector<Cat> g_groups[3];  // objects (objects.txt), vehicles, peds (Kerosene's lists), by category
std::unordered_map<uint64_t, std::string> g_objNames;
unsigned g_listsGen = 0;  // bumped by loadLists (the object browser's rows point into g_groups)

bool isHexKey(const std::string& s) { return s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'); }
uint64_t keyFrom(const std::string& s) { return isHexKey(s) ? strtoull(s.c_str() + 2, nullptr, 16) : util::modelKey(s); }


// objects.txt: "category|name" or "category|name|0xKEY", grouped by category in the order they first appear.
void loadLists() {
    ++g_listsGen;
    for (auto& g : g_groups) g.clear();
    g_objNames.clear();
    auto catOf = [](std::vector<Cat>& v, const std::string& name) -> Cat& {
        for (Cat& c : v)
            if (c.name == name) return c;
        v.push_back(Cat{name, {}});
        return v.back();
    };
    for (const std::string& raw : util::readLines(util::dataDir() + L"objects.txt")) {
        const std::string l = util::trim(raw);
        if (l.empty() || l[0] == '#') continue;
        const std::vector<std::string> f = util::split(l, '|');
        if (f.size() < 2) continue;
        Item it{util::trim(f[1]), 0};
        it.key = f.size() > 2 && isHexKey(util::trim(f[2])) ? keyFrom(util::trim(f[2])) : util::modelKey(it.name);
        if (it.name.empty() || !it.key) continue;
        g_objNames.emplace(it.key, it.name);
        catOf(g_groups[kObject], util::trim(f[0])).items.push_back(it);
    }
    const models::Kind kinds[2] = {models::VEHICLES, models::PEDS};
    for (int k = 0; k < 2; ++k) {
        std::vector<models::Model>& list = models::list(kinds[k]);
        for (const models::Category& c : models::categories(kinds[k])) {
            Cat cat{i18n::name("category", c.name, c.name), {}};
            for (int i : c.items) {
                if (i < 0 || size_t(i) >= list.size() || list[size_t(i)].state < 0) continue;  // the game turned it down
                const models::Model& m = list[size_t(i)];
                cat.items.push_back(Item{k == 0 ? models::vehicleName(m) : peds::nameOf(m.key), m.key});
            }
            if (!cat.items.empty()) g_groups[k + 1].push_back(std::move(cat));
        }
    }
}
size_t groupSize(int g) {
    size_t n = 0;
    for (const Cat& c : g_groups[g]) n += c.items.size();
    return n;
}
std::string nameOf(uint64_t key) {
    if (const models::Model* m = models::find(models::VEHICLES, key)) return models::vehicleName(*m);
    if (models::find(models::PEDS, key)) return peds::nameOf(key);
    auto it = g_objNames.find(key);
    return it != g_objNames.end() ? it->second : util::fmt("0x%016llX", (unsigned long long)key);
}
int kindOfModel(uint64_t key) {
    if (!key) return kObject;
    if (models::find(models::VEHICLES, key) || game::modelIsVehicle(key)) return kVehicle;
    if (models::find(models::PEDS, key) || game::modelIsPed(key)) return kPed;
    return kObject;
}
bool isVeh(const Entity& e) { return exists(e) && ENTITY::IS_ENTITY_A_VEHICLE(e) != FALSE; }
bool isPedE(const Entity& e) { return exists(e) && ENTITY::IS_ENTITY_A_PED(e) != FALSE; }

// ============================================================================================
//  what the Spooner has touched
// ============================================================================================
struct Rec {
    int id = 0;
    Entity e;
    uint64_t key = 0;
    std::string name;
    bool spawned = false, frozen = true, collision = true, visible = true;
    int alpha = 255;
    Entity att;  // attached to (a vehicle), or none
    Vector3 attOff, attRot;
    bool attCollision = true;
    bool solid = true;       // attached the Spooner's way (other vehicles hit it), not the game's
    Vector3 carrierWas;      // the vehicle's position last frame (Moving style: its speed)
    bool haveCarrierWas = false;
    int releaseFrames = 0;
    bool releaseRetried = false;  // 0.14.1: woken twice already: the next look decides
    float releaseZ = 0.f;         // its height when let go
};
std::vector<Rec> g_db;
int g_nextId = 1;
Entity g_selE;
bool g_pagesDirty = true, g_dbDirty = true;

Rec* find(const Entity& e) {
    if (!e.valid()) return nullptr;
    for (Rec& r : g_db)
        if (r.e == e) return &r;
    return nullptr;
}
Rec* sel() { return find(g_selE); }
void prune() {
    const size_t n = g_db.size();
    g_db.erase(std::remove_if(g_db.begin(), g_db.end(), [](const Rec& r) { return !exists(r.e); }), g_db.end());
    if (g_db.size() != n) g_dbDirty = true;
    if (g_selE.valid() && !find(g_selE)) { g_selE = Entity{}; g_pagesDirty = true; }
}
Rec& adopt(const Entity& e, bool spawned, bool freeze) {
    if (Rec* r = find(e)) return *r;
    Rec r;
    r.id = g_nextId++;
    r.e = e;
    r.key = game::modelOf(e);
    r.name = nameOf(r.key);
    r.spawned = spawned;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);  // ours now: the game won't clean it up or reset it
    r.collision = !ENTITY::GET_ENTITY_COLLISION_DISABLED(e);
    r.visible = ENTITY::IS_ENTITY_VISIBLE(e) != FALSE;
    r.frozen = freeze;
    if (freeze) ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    g_db.push_back(r);
    g_dbDirty = true;
    learnUnits(e);
    return g_db.back();
}
void select(const Entity& e) {
    if (e != g_selE) g_pagesDirty = true;
    g_selE = e;
}

// ============================================================================================
//  controls (Spooner > Controls; kept in settings.ini)
// ============================================================================================
// Every key Spooner Mode uses can be changed; Spooner Mode itself is a hotkey (Settings > Hotkeys). Mouse buttons
// and the wheel are fixed: left selects / drags, right deselects, the wheel does what Nearer / Farther do.
struct KeyOpt { int vk; std::string name; };
std::vector<KeyOpt> g_keyOpts;
std::vector<std::string> g_keyOptNames;
void makeKeyOpts() {
    if (!g_keyOpts.empty()) return;
    auto add = [](int vk, const std::string& n) { g_keyOpts.push_back({vk, n}); };
    add(0, "None");
    for (char c = 'A'; c <= 'Z'; ++c) add(c, std::string(1, c));
    for (char c = '0'; c <= '9'; ++c) add(c, std::string(1, c));
    add(VK_SPACE, "Space"); add(VK_SHIFT, "Shift"); add(VK_CONTROL, "Ctrl"); add(VK_MENU, "Alt");
    add(VK_TAB, "Tab"); add(VK_CAPITAL, "Caps Lock"); add(VK_RETURN, "Enter"); add(VK_BACK, "Backspace");
    add(VK_DELETE, "Delete"); add(VK_HOME, "Home"); add(VK_END, "End"); add(VK_PRIOR, "Page Up"); add(VK_NEXT, "Page Down");
    add(VK_UP, "Up"); add(VK_DOWN, "Down"); add(VK_LEFT, "Left"); add(VK_RIGHT, "Right");
    for (int i = 1; i <= 12; ++i) add(VK_F1 + i - 1, "F" + std::to_string(i));
    for (int i = 0; i <= 9; ++i) add(VK_NUMPAD0 + i, "Num " + std::to_string(i));
    add(VK_ADD, "Num +"); add(VK_SUBTRACT, "Num -"); add(VK_MULTIPLY, "Num *"); add(VK_DIVIDE, "Num /"); add(VK_DECIMAL, "Num .");
    add(VK_OEM_1, ";"); add(VK_OEM_PLUS, "="); add(VK_OEM_COMMA, ","); add(VK_OEM_MINUS, "-"); add(VK_OEM_PERIOD, ".");
    add(VK_OEM_2, "/"); add(VK_OEM_3, "`"); add(VK_OEM_4, "["); add(VK_OEM_5, "\\"); add(VK_OEM_6, "]"); add(VK_OEM_7, "'");
    add(VK_PAUSE, "Pause");
    for (const KeyOpt& k : g_keyOpts) g_keyOptNames.push_back(k.name);
}
int keyOptIndex(int vk) {
    for (size_t i = 0; i < g_keyOpts.size(); ++i)
        if (g_keyOpts[i].vk == vk) return int(i);
    return 0;
}

enum Act {
    aFwd, aBack, aLeft, aRight, aUp, aUp2, aDown, aFast, aSlow, aLookL, aLookR, aLookU, aLookD,
    aGrab, aNear, aFar, aYaw, aPitch, aRoll, aGround, aFreeze, aLevel, aCopy, aAgain, aAttach, aDelete, aBrowse, aHide, aCount
};
// 0.12.1: the camera rows say "Fly ..." (they were Forward, Back, Left, Right, Up, Down, whose translations elsewhere in
// the menu mean other things: "Down" is knocked down). Their keys are saved by `ini`, so nothing saved changes.
struct Bind { const char* group; const char* label; const char* ini; const char* desc; int def; };
const Bind kBinds[aCount] = {
    {"Camera", "Fly Forward", "forward", "", 'W'},
    {"Camera", "Fly Back", "back", "", 'S'},
    {"Camera", "Fly Left", "left", "", 'A'},
    {"Camera", "Fly Right", "right", "", 'D'},
    {"Camera", "Fly Up", "up", "", VK_SPACE},
    {"Camera", "Fly Up (Second Key)", "up2", "", 'E'},
    {"Camera", "Fly Down", "down", "", 'Q'},
    {"Camera", "Fast (Hold)", "fast", "Four times the speed while held.", VK_SHIFT},
    {"Camera", "Slow (Hold)", "slow", "A quarter of the speed while held.", VK_MENU},
    {"Camera", "Look Left", "look_left", "Turn the camera without the mouse.", VK_LEFT},
    {"Camera", "Look Right", "look_right", "", VK_RIGHT},
    {"Camera", "Look Up", "look_up", "", VK_UP},
    {"Camera", "Look Down", "look_down", "", VK_DOWN},
    {"Editing", "Select / Drag", "grab", "Does what the left mouse button does: a tap selects, held drags.", 'X'},
    {"Editing", "Nearer / Faster", "nearer", "Wheel forward: pulls a held thing nearer, otherwise flies faster. With "
                                             "a turn key held: turns it.", VK_PRIOR},
    {"Editing", "Farther / Slower", "farther", "What the wheel does backwards.", VK_NEXT},
    {"Editing", "Turn: Yaw (Hold)", "yaw", "Hold with the wheel (or Nearer / Farther) to turn the selection left and right.", VK_SHIFT},
    {"Editing", "Turn: Pitch (Hold)", "pitch", "Hold with the wheel to tip it forwards and back.", VK_MENU},
    {"Editing", "Turn: Roll (Hold)", "roll", "Hold with the wheel to roll it sideways.", VK_CONTROL},
    {"Editing", "Place on Ground", "ground", "", 'G'},
    {"Editing", "Freeze / Unfreeze", "freeze", "", 'F'},
    {"Editing", "Level", "level", "Pitch and roll back to 0.", 'R'},
    {"Editing", "Copy", "copy", "A copy in the same place, selected.", 'C'},
    {"Editing", "Spawn Last Again", "again", "", 'V'},
    {"Editing", "Attach / Detach", "attach", "Attach the selection to the vehicle under the crosshair, or detach it.", 'T'},
    {"Editing", "Delete", "delete", "", VK_DELETE},
    {"Editing", "Object Browser", "browser", "Opens the Spooner's object browser: everything you can spawn by "
     "category, with search, recent spawns and placed items. Pad: Y.", VK_TAB},
    // 0.14.1: a clean view, for screenshots and for looking at what you built
    {"Editing", "Hide HUD", "hide_hud", "Hides everything Spooner Mode draws (crosshair, boxes, names and the key "
     "guide) for a clean view. Press again to bring it back.", 'H'},
};
int g_bindIdx[aCount];  // index into g_keyOpts (the Controls rows edit these)
int vkOf(Act a) { return g_keyOpts[size_t(std::clamp(g_bindIdx[a], 0, int(g_keyOpts.size()) - 1))].vk; }
void resetBinds() {
    makeKeyOpts();
    for (int i = 0; i < aCount; ++i) g_bindIdx[i] = keyOptIndex(kBinds[i].def);
}
bool keyHeld(int vk) {
    switch (vk) {
    case VK_SHIFT: return ui::keyDown(VK_SHIFT) || ui::keyDown(VK_LSHIFT) || ui::keyDown(VK_RSHIFT);
    case VK_CONTROL: return ui::keyDown(VK_CONTROL) || ui::keyDown(VK_LCONTROL) || ui::keyDown(VK_RCONTROL);
    case VK_MENU: return ui::keyDown(VK_MENU) || ui::keyDown(VK_LMENU) || ui::keyDown(VK_RMENU);
    default: return ui::keyDown(vk);
    }
}
bool g_keysOff = false;  // typing in a text box, or capturing a hotkey
bool held(Act a) { const int vk = vkOf(a); return vk && !g_keysOff && keyHeld(vk); }
std::string keyOf(Act a) { const int vk = vkOf(a); return vk ? g_keyOpts[size_t(g_bindIdx[a])].name : "(none)"; }
std::string modeKey() { return ui::keyName(ui::hotkey(ui::Hotkey::Spooner)); }
bool g_actWas[aCount];
bool pressedAct(Act a) {  // the moment its key goes down
    const bool d = held(a);
    const bool edge = d && !g_actWas[a];
    g_actWas[a] = d;
    return edge;
}

// ============================================================================================
//  the pad (0.12.0): every pad Kerosene reads (util::padState), the game gets none of it in Spooner Mode
// ============================================================================================
// Left stick flies, right stick looks, LT / RT down / up, A selects (held: drags), B deselects, LB / RB turn the
// selection (else the flight speed), d-pad up / down nearer / farther (dragging) or faster / slower, d-pad left copies,
// d-pad right attaches, X places on the ground, Start freezes, R3 levels, View deletes (twice), L3 fast, Y the object
// browser.
constexpr WORD kPadA = 0x1000, kPadB = 0x2000, kPadX = 0x4000, kPadY = 0x8000, kPadLB = 0x0100, kPadRB = 0x0200,
               kPadBack = 0x0020, kPadStart = 0x0010, kPadL3 = 0x0040, kPadR3 = 0x0080, kPadUp = 0x0001,
               kPadDown = 0x0002, kPadLeft = 0x0004, kPadRight = 0x0008;
struct PadIn {
    bool have = false;
    float lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0;
    WORD btn = 0, prev = 0;
} g_pad;
WORD g_padSwallow = 0;     // buttons held when Spooner Mode started (or the browser opened): nothing until let go
bool g_padUsed = false;    // the pad was used last, not the keyboard or mouse: the bar shows its buttons
bool g_padFast = false;    // L3: four times the speed until pressed again
bool g_ownRight = false;   // the right stick is Spooner Mode's (the game doesn't get it: pads::keepCameraPad)

// A stick axis past its dead zone, rescaled to 0..1 and curved: fine control near the middle, full speed at the edge.
float curveAxis(float f, float dead, float lin) {
    const float a = std::fabs(f);
    if (a <= dead) return 0.f;
    const float k = std::min(1.f, (a - dead) / (1.f - dead));
    return std::copysign(k * (lin + (1.f - lin) * k * k), f);
}
void readPad() {
    g_pad.prev = g_pad.btn;
    util::Pad p{};
    g_pad.have = util::padState(&p);
    if (!g_pad.have) {
        g_pad = PadIn{};
        g_padSwallow = 0;
        return;
    }
    g_pad.btn = p.buttons;
    g_padSwallow &= g_pad.btn;  // let go: usable again
    // The left stick by its length (a round dead zone: no snapping to the axes), the right one per axis.
    const float lx = float(p.lx) / 32767.f, ly = float(p.ly) / 32767.f, ll = std::sqrt(lx * lx + ly * ly);
    const float lk = ll > 0.f ? curveAxis(std::min(ll, 1.f), 0.16f, 0.45f) / ll : 0.f;
    g_pad.lx = lx * lk;
    g_pad.ly = ly * lk;
    g_pad.rx = curveAxis(std::clamp(float(p.rx) / 32767.f, -1.f, 1.f), 0.14f, 0.35f);
    g_pad.ry = curveAxis(std::clamp(float(p.ry) / 32767.f, -1.f, 1.f), 0.14f, 0.35f);
    g_pad.lt = curveAxis(float(p.leftTrigger) / 255.f, 0.08f, 0.6f);
    g_pad.rt = curveAxis(float(p.rightTrigger) / 255.f, 0.08f, 0.6f);
    if (g_pad.btn != g_pad.prev || std::fabs(g_pad.lx) + std::fabs(g_pad.ly) + std::fabs(g_pad.rx) + std::fabs(g_pad.ry) > 0.2f ||
        g_pad.lt + g_pad.rt > 0.2f)
        g_padUsed = true;
}
bool padHeld(WORD bit) { return (g_pad.btn & bit) && !(g_padSwallow & bit); }
bool padPressed(WORD bit) { return padHeld(bit) && !(g_pad.prev & bit); }
// A pad combo of Kerosene's being pressed (the menu's RB + d-pad left, Spooner Mode's own): the buttons in it do nothing else.
bool padComboBusy() {
    const int menu = ui::padCombo(ui::Hotkey::Menu), mode = ui::padCombo(ui::Hotkey::Spooner);
    return (menu && (g_pad.btn & menu) == menu) || (mode && (g_pad.btn & mode) == mode);
}
// A press, then repeats while held (0.35 s, then every `every` s). 1 when it fires this frame.
struct Repeat { bool was = false; double next = 0; };
int repeatStep(Repeat& r, bool down, double t, double every = 0.08) {
    int n = 0;
    if (down && !r.was) { n = 1; r.next = t + 0.35; }
    else if (down && t >= r.next) { n = 1; r.next = t + every; }
    r.was = down;
    return n;
}
// A shoulder button: a step when tapped (let go with no other button pressed meanwhile), repeating while held past
// 0.3 s; held with another button it's a combo (the menu's RB + d-pad left), not a step.
struct Bumper { bool down = false, clean = false, repeated = false; double next = 0; };
Bumper g_lbWorld, g_rbWorld, g_lbBrowser, g_rbBrowser;
int bumperSteps(Bumper& b, WORD bit, double t) {
    const bool d = padHeld(bit);
    int n = 0;
    if (d && !b.down) {
        b.down = b.clean = true;
        b.repeated = false;
        b.next = t + 0.3;
    } else if (d) {
        if (WORD(g_pad.btn & ~g_pad.prev & ~(kPadLB | kPadRB))) b.clean = false;
        if (std::fabs(g_pad.rx) + std::fabs(g_pad.ry) > 0.05f) b.clean = false;  // held with the right stick: rotating, not a step
        if (b.clean && t >= b.next) { n = 1; b.repeated = true; b.next = t + 0.1; }
    } else if (b.down) {
        if (b.clean && !b.repeated) n = 1;
        b.down = false;
    }
    return n;
}
std::string padName(WORD bit) { return ui::padButtonName(bit); }
double g_rotShowUntil = 0;  // the selection's label shows its rotation until then (it was just turned)

// ============================================================================================
//  settings (rows on the Spooner page, kept in settings.ini)
// ============================================================================================
const float kMoveSteps[] = {0.01f, 0.05f, 0.1f, 0.25f, 0.5f, 1.f, 5.f};
const float kTurnSteps[] = {1.f, 5.f, 15.f, 45.f, 90.f};
int g_moveIdx = 2, g_turnIdx = 2;
float g_speed = 1.f, g_fov = 60.f;
bool g_freezePlaced = true, g_spawnGround = true;
bool g_showPanel = true;  // 0.14.1: the key guide in the corner (Spooner > Controls Panel; spooner_show_panel)
bool g_hudOff = false;    // 0.14.1: Hide HUD: nothing Spooner Mode draws (not saved: back on in each Spooner Mode)
bool g_freezeVehicles = false;  // vehicles land on their wheels and roll; peds stand and fall
// How things go on vehicles. Solid (default): the Spooner moves it with the vehicle every frame, and other vehicles
// hit it; the game's own attach (ATTACH_ENTITY_TO_ENTITY) is perfectly smooth, but nothing else hits it under any of its
// flags (tested 2026-12-11).
bool g_solidDefault = true;
// Solid style. Fixed: frozen and moved each frame (immovable, but physics sees it standing still, so cars sink in a
// little before they bounce). Moving: not frozen, no gravity, moved each frame and given the vehicle's speed, so physics
// sees it coming (a light prop may be knocked about for a moment before it's put back). Moving tested better in game.
int g_solidStyle = 1;
float moveStep() { return kMoveSteps[std::clamp(g_moveIdx, 0, 6)]; }
float turnStep() { return kTurnSteps[std::clamp(g_turnIdx, 0, 4)]; }

const wchar_t* kSettingsFile = L"settings.ini";
// What you spawned last (0.12.0, the object browser's Recent): newest first, kept in settings.ini as
// spooner_recent=0x<key>|<name>;... (written when it changes).
struct RecentItem { uint64_t key; std::string name; };
std::vector<RecentItem> g_recent;
constexpr size_t kRecentMax = 24;
unsigned g_recentGen = 0;  // bumped when it changes (the browser's rows)
void loadRecent(const util::Ini& ini) {
    g_recent.clear();
    for (const std::string& part : util::split(ini.get("spooner_recent", ""), ';')) {
        const size_t bar = part.find('|');
        if (bar == std::string::npos || g_recent.size() >= kRecentMax) continue;
        const uint64_t key = strtoull(part.c_str(), nullptr, 16);
        const std::string name = util::trim(part.substr(bar + 1));
        if (key && !name.empty()) g_recent.push_back({key, name});
    }
    ++g_recentGen;
}
void pushRecent(uint64_t key, const std::string& name) {
    if (!key) return;
    if (!g_recent.empty() && g_recent.front().key == key) return;  // the same again: nothing changes
    g_recent.erase(std::remove_if(g_recent.begin(), g_recent.end(), [key](const RecentItem& r) { return r.key == key; }), g_recent.end());
    g_recent.insert(g_recent.begin(), RecentItem{key, name});
    if (g_recent.size() > kRecentMax) g_recent.resize(kRecentMax);
    ++g_recentGen;
    std::string v;
    for (const RecentItem& r : g_recent) {
        if (!v.empty()) v += ';';
        v += util::fmt("0x%016llX|", (unsigned long long)r.key) + r.name;
    }
    util::Ini ini;
    ini.load(util::dataDir() + kSettingsFile);
    ini.set("spooner_recent", v);
    ini.saveSoon(util::dataDir() + kSettingsFile, nullptr);
}
void loadPrefs() {
    util::Ini ini;
    ini.load(util::dataDir() + kSettingsFile);
    g_speed = std::clamp(ini.getf("spooner_speed", g_speed), 0.05f, 20.f);
    g_fov = std::clamp(ini.getf("spooner_fov", g_fov), 20.f, 110.f);
    g_moveIdx = std::clamp(ini.geti("spooner_move_step", g_moveIdx), 0, 6);
    g_turnIdx = std::clamp(ini.geti("spooner_turn_step", g_turnIdx), 0, 4);
    g_freezePlaced = ini.geti("spooner_freeze_placed", 1) != 0;
    g_freezeVehicles = ini.geti("spooner_freeze_vehicles", 0) != 0;
    g_spawnGround = ini.geti("spooner_spawn_on_ground", 1) != 0;
    g_solidDefault = ini.geti("spooner_attach_solid", 1) != 0;
    g_solidStyle = std::clamp(ini.geti("spooner_solid_style", 1), 0, 1);
    g_showPanel = ini.geti("spooner_show_panel", 1) != 0;
    loadRecent(ini);
    resetBinds();
    for (int i = 0; i < aCount; ++i) {
        const std::string v = ini.get(std::string("spooner_key_") + kBinds[i].ini, "");
        if (v.empty()) continue;
        for (size_t k = 0; k < g_keyOpts.size(); ++k)
            if (util::lower(g_keyOpts[k].name) == util::lower(util::trim(v))) g_bindIdx[i] = int(k);
    }
}
void savePrefs() {
    util::Ini ini;
    ini.load(util::dataDir() + kSettingsFile);
    ini.setf("spooner_speed", g_speed);
    ini.setf("spooner_fov", g_fov);
    ini.seti("spooner_move_step", g_moveIdx);
    ini.seti("spooner_turn_step", g_turnIdx);
    ini.seti("spooner_freeze_placed", g_freezePlaced ? 1 : 0);
    ini.seti("spooner_freeze_vehicles", g_freezeVehicles ? 1 : 0);
    ini.seti("spooner_spawn_on_ground", g_spawnGround ? 1 : 0);
    ini.seti("spooner_attach_solid", g_solidDefault ? 1 : 0);
    ini.seti("spooner_solid_style", g_solidStyle);
    ini.seti("spooner_show_panel", g_showPanel ? 1 : 0);
    for (int i = 0; i < aCount; ++i) ini.set(std::string("spooner_key_") + kBinds[i].ini, g_keyOpts[size_t(g_bindIdx[i])].name);
    ini.saveSoon(util::dataDir() + kSettingsFile, nullptr);  // 0.12.0: off the game's frame, as the menu's own settings
}

// ============================================================================================
//  the camera
// ============================================================================================
struct Cam {
    int h = -1;
    Vector3 pos;
    float yaw = 0, pitch = 0;  // radians
    bool verified = false;
    double verifyAt = 0;
    Vector3 lastGp;
    bool haveGp = false;
} g_cam;
bool g_on = false, g_want = false;
HWND g_hwnd = nullptr;
cammotion::Rig g_rig;  // 0.15.0: even steps, the look let out smoothly, the speed eased (camera_motion.h)
void browserOpen(bool on);  // the object browser (below)
const wchar_t* kStateFile = L"state.ini";

// The camera's units, settled when Spooner Mode starts: Kerosene's if it has learnt them, else from the gameplay camera's
// angles (radians never pass +-3.2). Guessing degrees in a radians game leaves the view right but flying flat and
// off the mouse, as the movement uses the angles 57 times too small.
bool g_camDeg = false;
float camRad(float v) { return g_camDeg ? v * 0.0174532925f : v; }
float camGame(float rad) { return g_camDeg ? rad * 57.2957795f : rad; }
Vector3 camDir() {
    return vec(-std::sin(g_cam.yaw) * std::cos(g_cam.pitch), std::cos(g_cam.yaw) * std::cos(g_cam.pitch), std::sin(g_cam.pitch));
}
float camYawDeg() { return wrapDeg(g_cam.yaw * 57.2957795f); }

// The camera type the Detached Freecam found that renders (freecam_cam_hash), else the usual one.
uint32_t cameraType() {
    util::Ini ini;
    ini.load(util::dataDir() + kSettingsFile);
    const uint32_t saved = uint32_t(strtoul(ini.get("freecam_cam_hash", "0").c_str(), nullptr, 0));
    return saved ? saved : util::joaat("DEFAULT_SCRIPTED_CAMERA");
}

// The game's own window (for the wheel), not ViceHook's overlay: a see-through window the same size that never gets
// clicks. The window you play in has the focus (you just pressed the Spooner key in it).
bool overlayLike(HWND w) {
    const LONG_PTR ex = GetWindowLongPtrW(w, GWL_EXSTYLE);
    return (ex & (WS_EX_TRANSPARENT | WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW)) != 0;
}
HWND gameWindow() {
    HWND fg = GetForegroundWindow();
    DWORD pid = 0;
    if (fg) GetWindowThreadProcessId(fg, &pid);
    if (fg && pid == GetCurrentProcessId() && !overlayLike(fg)) return fg;
    std::pair<HWND, long> best{nullptr, 0};
    EnumWindows([](HWND w, LPARAM lp) -> BOOL {
        DWORD p = 0;
        GetWindowThreadProcessId(w, &p);
        if (p != GetCurrentProcessId() || !IsWindowVisible(w) || GetWindow(w, GW_OWNER) || overlayLike(w)) return TRUE;
        RECT rc;
        if (!GetClientRect(w, &rc)) return TRUE;
        auto* b = reinterpret_cast<std::pair<HWND, long>*>(lp);
        const long area = (rc.right - rc.left) * (rc.bottom - rc.top);
        if (area > b->second) *b = {w, area};
        return TRUE;
    }, reinterpret_cast<LPARAM>(&best));
    return best.first;
}

void saveState(bool on) {
    util::Ini ini;
    ini.load(util::dataDir() + kStateFile);
    ini.seti("spooner_active", on ? 1 : 0);
    ini.saveSoon(util::dataDir() + kStateFile, "# Aerosine runtime state (used to recover after a hot reload)\n");
}

void applyCam() {
    if (g_cam.h < 0) return;
    CAM::SET_CAM_COORD(g_cam.h, g_cam.pos, FALSE);
    CAM::SET_CAM_ROT(g_cam.h, vec(camGame(g_cam.pitch), 0.f, camGame(g_cam.yaw)), 2, FALSE);
    CAM::SET_CAM_FOV(g_cam.h, g_fov);
}

// ---- grab state and the crosshair ----
bool g_grabbing = false;
Entity g_grabE;
float g_grabDist = 5.f, g_grabWant = 5.f;  // how far off it is, and is going to be (the wheel, 0.15.0)
Vector3 g_grabOff;
bool g_press = false;
double g_pressAt = 0;
Entity g_pressTarget;
float g_pressYaw = 0, g_pressPitch = 0;
bool g_hitOk = false;
Vector3 g_hitPos;
Entity g_hover;
bool g_hoverVeh = false;
Entity g_recentObj;  // the last entity under the crosshair, and when
double g_recentObjAt = 0;
Entity g_lastVeh;
uint64_t g_lastKey = 0;
std::string g_lastName;

// Letting go of something (0.14.1, Maksim1235678901's pull request #294). Turning Frozen off cleared the freeze but
// left the game's physics asleep, so a car frozen mid-drag and then freed with F (or the Frozen row) hung in the air
// until it was grabbed again. The end of a drag, F and the Frozen row now share one release: the object you chose to
// freeze stays frozen; a free one has its physics woken, and two frames later, if the game still has it frozen or
// static, once more. While it's being dragged the choice waits for the release (the drag holds it frozen); anything
// deleted, attached or grabbed again is left alone.
// A prop of the map (a streetlight, a sign) is a fixed object to the game until something knocks it over: woken, it still
// hung in the air where a car fell (in game, 0.14.1). Made dynamic, as the Sandbox's Gravity Gun and money do, and with
// its gravity back (the Gravity Gun takes it away), it falls like anything else. Vehicles and peds are dynamic already.
// A push starts it: the Sandbox's Money Gun props fall in game once made dynamic and given a speed, where woken alone they
// stayed put. So an object gets a small speed downwards too.
void wake(const Entity& e) {
    const bool object = !isVeh(e) && !isPedE(e);
    if (object) {
        ENTITY::SET_ENTITY_DYNAMIC(e, TRUE);
        ENTITY::SET_ENTITY_HAS_GRAVITY(e, TRUE);
    }
    PHYSICS::ACTIVATE_PHYSICS(e);
    if (object) ENTITY::SET_ENTITY_VELOCITY(e, game::vec(0.f, 0.f, -0.5f));
}

void restoreAfterGrab(Rec& r) {
    r.releaseFrames = 0;
    if (!exists(r.e) || r.att.valid() || ENTITY::IS_ENTITY_ATTACHED(r.e)) return;
    ENTITY::FREEZE_ENTITY_POSITION(r.e, r.frozen ? TRUE : FALSE);
    if (r.frozen) return;
    // 0.14.1: it lands instead of falling through the map (in game): its collision on with physics (unless you switched
    // it off), and the map's collision loaded around it, which the game otherwise does only near you, not the camera.
    if (!isVeh(r.e) && !isPedE(r.e)) {
        if (r.collision) ENTITY::SET_ENTITY_COLLISION(r.e, TRUE, TRUE, FALSE);
        ENTITY::SET_ENTITY_LOAD_COLLISION_FLAG(r.e, TRUE);
        STREAMING::REQUEST_COLLISION_AT_COORD(game::coords(r.e));
    }
    wake(r.e);
    r.releaseFrames = 2;
    r.releaseRetried = false;
    r.releaseZ = game::coords(r.e).z;
}

void setSpoonerFrozen(Rec& r, bool frozen) {
    r.frozen = frozen;
    r.releaseFrames = 0;
    const bool heldByGrab = g_grabbing && g_grabE == r.e;
    // The temporary grab freeze owns the entity until endGrab applies the new choice.
    if (!heldByGrab && !r.att.valid()) restoreAfterGrab(r);
}

void checkRelease(Rec& r) {
    if (!r.releaseFrames) return;
    if (r.frozen || r.att.valid() || (g_grabbing && g_grabE == r.e) ||
        !exists(r.e) || ENTITY::IS_ENTITY_ATTACHED(r.e)) {
        r.releaseFrames = 0;
        return;
    }
    // Give the game two ticks to resume simulation, then wake it once more if it still stands; a third of a second after
    // that, an object that hasn't moved and still hangs in the air is one the game holds fixed: say so (once a model a
    // session) and put the numbers in ViceHook.log, instead of leaving it looking like a bug.
    if (--r.releaseFrames) return;
    const bool frozen = ENTITY::_IS_ENTITY_FROZEN(r.e) != FALSE;
    const bool stationary = ENTITY::IS_ENTITY_STATIC(r.e) != FALSE;
    if (!frozen && !stationary) return;  // it moves
    if (!r.releaseRetried) {
        r.releaseRetried = true;
        if (frozen) ENTITY::FREEZE_ENTITY_POSITION(r.e, FALSE);
        wake(r.e);
        r.releaseFrames = 20;
        return;
    }
    if (isVeh(r.e) || isPedE(r.e)) return;
    const Vector3 at = game::coords(r.e);
    if (std::fabs(at.z - r.releaseZ) > 0.05f) return;  // it moved, and has come to rest
    const Box b = dims(r.key);
    float gz = 0.f;
    const bool ground = game::groundZ(at, &gz);
    const float above = ground ? at.z + (b.real ? b.mn.z : 0.f) - gz : 999.f;
    if (above < 0.3f) return;  // lying on the ground: nothing to fall
    util::log("spooner: %s (0x%016llX) let go %.1f m above the ground: frozen %d, static %d after waking it twice; "
              "the game holds it fixed", r.name.c_str(), (unsigned long long)r.key, above, frozen ? 1 : 0, stationary ? 1 : 0);
    static std::vector<uint64_t> s_told;
    if (std::find(s_told.begin(), s_told.end(), r.key) == s_told.end()) {
        s_told.push_back(r.key);
        util::notify(i18n::tr("%s is fixed in place by the game: it can't fall").c_str(), r.name.c_str());
    }
}

void endGrab() {
    if (!g_grabbing) return;
    g_grabbing = false;
    if (Rec* r = find(g_grabE)) restoreAfterGrab(*r);
    g_grabE = Entity{};
    g_pagesDirty = true;
}

void finishTurn();
void leave() {
    endGrab();
    if (g_cam.h >= 0) {
        CAM::SET_CAM_ACTIVE(g_cam.h, FALSE);
        CAM::DESTROY_CAM(g_cam.h, FALSE);
    }
    g_cam.h = -1;
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    STREAMING::CLEAR_FOCUS();
    const Ped p = game::me();
    if (exists(p) && !player::state().freeze) ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    mouse::take(false);
    finishTurn();
    camfeel::report("spooner", g_rig, mouse::g_sourceName);
    float mx = 0.f, my = 0.f;
    mouse::turn(nullptr, false, false, 0.f, &mx, &my);  // the cursor is let go, and starts afresh next time
    browserOpen(false);
    g_on = g_want = false;
    g_press = false;
    saveState(false);
}

int g_clickLog = 0;  // clicks logged this Spooner Mode
bool enter() {
    const Ped p = game::me();
    if (!exists(p)) { util::notify("Spooner: no player yet"); return false; }
    g_hudOff = false;  // each Spooner Mode starts with its HUD shown
    const Vector3 gp = CAM::GET_GAMEPLAY_CAM_COORD(), gr = CAM::GET_GAMEPLAY_CAM_ROT(2);
    g_camDeg = game::rotUnitsKnown() ? game::rotIsDegrees() : (std::fabs(gr.x) > 3.2f || std::fabs(gr.z) > 6.4f);
    g_cam.pos = gp;
    g_cam.yaw = camRad(gr.z);
    g_cam.pitch = camRad(gr.x);
    g_cam.h = CAM::CREATE_CAMERA(cameraType(), FALSE);
    if (g_cam.h < 0) {
        util::notify("Spooner: the game made no camera. Use Creator & Freecam > Detached Freecam once, then try again.");
        return false;
    }
    CAM::SET_CAM_ACTIVE(g_cam.h, TRUE);
    applyCam();
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
    g_cam.verified = false;
    g_cam.verifyAt = util::now() + 0.6;
    g_cam.haveGp = false;
    g_hwnd = gameWindow();
    if (!mouse::attach(g_hwnd)) util::log("spooner: no wheel (couldn't reach the game window's procedure); the Nearer / Farther keys still work");
    mouse::takeWheel();
    g_clickLog = 0;
    for (bool& w : g_actWas) w = true;  // a key held while entering doesn't fire
    readPad();
    g_padSwallow = g_pad.btn;  // nor a pad button (A on the menu's Spooner Mode row)
    g_rig = {};
    g_on = true;
    saveState(true);
    return true;
}

void detach(Rec& r);
void startGrab(const Entity& e) {
    Rec& r = adopt(e, false, (isVeh(e) || isPedE(e)) ? g_freezeVehicles : g_freezePlaced);
    select(e);
    r.releaseFrames = 0;
    if (r.att.valid()) detach(r);
    const Vector3 p = game::coords(e);
    const Vector3 d = camDir();
    const Vector3 hp = (g_hitOk && g_hover == e) ? g_hitPos : p;
    g_grabDist = g_grabWant = std::max(0.5f, dot(sub(hp, g_cam.pos), d));
    g_grabOff = sub(p, add(g_cam.pos, mul(d, g_grabDist)));
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    if (++g_clickLog <= 12) util::log("spooner: dragging %s", r.name.c_str());
    g_grabbing = true;
    g_grabE = e;
}

// The map under a point (a straight-down probe), or false. Flags 7, as the crosshair's: the map and props on it (it
// can stand on a ramp), never the entity itself.
bool groundBelow(Vector3 from, const Entity& ignore, float* z) {
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, vec(from.x, from.y, from.z - 80.f), 7, ignore, 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    const uint32_t st = vh::invoke<uint32_t>(kGetShapeTestResult, h, hit, end, normal, ent, FALSE);
    if (st != 2 || !(hit[0] & 0xFF)) return false;
    float p[3];
    memcpy(p, end, sizeof p);
    *z = p[2];
    return true;
}
// Settle it on what's under it: objects flat on the ground, vehicles on their wheels, peds on their feet.
void putOnGround(const Entity& e) {
    if (isVeh(e) || isPedE(e)) {
        // SET_VEHICLE_ON_GROUND_PROPERLY says yes but only settles a vehicle already at the ground, so: upright, dropped
        // onto what's under it (the bottom of its box on the surface), then the native settles the wheels.
        const bool veh = isVeh(e);
        const Vector3 d = rotDeg(e);
        setRotDeg(e, vec(0.f, 0.f, d.z));
        Vector3 p = game::coords(e);
        float gz = 0.f;
        const Box b = dims(game::modelOf(e));
        if (groundBelow(vec(p.x, p.y, p.z + (veh ? 1.5f : 1.f)), e, &gz)) {
            p.z = gz + (b.real ? -b.mn.z : veh ? 0.8f : 1.f) + (veh ? 0.05f : 0.f);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(e, p, FALSE, FALSE, FALSE, -1.0f);
        }
        if (veh) VEHICLE::SET_VEHICLE_ON_GROUND_PROPERLY(e, FALSE, 0, FALSE);
    } else {
        OBJECT::PLACE_OBJECT_ON_GROUND_PROPERLY(e, FALSE, FALSE);
    }
}

// ============================================================================================
//  spawning (a job on the worker fiber)
// ============================================================================================
struct SpawnReq {
    uint64_t key = 0;
    std::string name;
    Vector3 pos;
    Vector3 rot;  // degrees
    bool rotGiven = false;
    bool copy = false;  // a duplicate: these switches as well
    bool frozen = true, collision = true, visible = true;
    int alpha = 255;
};

void spawnJob(const SpawnReq& q) {
    if (!game::modelValid(q.key)) {
        util::notify("%s isn't a model in this game build", q.name.c_str());
        return;
    }
    if (!game::loadModel(q.key, 6000)) util::log("spooner: %s not loaded after 6 s, creating anyway", q.name.c_str());
    const Box b = dims(q.key);
    Vector3 pos = q.pos;
    if (!q.rotGiven && b.real) pos.z += -b.mn.z;  // stand on the surface under the crosshair, not in it
    const int kind = kindOfModel(q.key);
    Entity o;
    auto make = [&] {
        Vehicle v;
        Ped p;
        Object ob;
        const bool ok = kind == kVehicle ? game::createVehicle(q.key, pos, 0.f, &v)
                        : kind == kPed   ? game::createPed(q.key, pos, 0.f, &p)
                                         : game::createObject(q.key, pos, &ob, true);  // 0.14.1: made dynamic (see vspawn::object)
        o = kind == kVehicle ? Entity(v) : kind == kPed ? Entity(p) : Entity(ob);
        return ok;
    };
    bool ok = make();
    if (!ok) {
        WAIT(250);
        ok = make();
    }
    game::releaseModel(q.key);
    if (!ok || !exists(o)) {
        util::notify("Couldn't create %s", q.name.c_str());
        return;
    }
    // 0.14.1: whether the game made it with physics, for ViceHook.log (props made static never fell, whatever was done)
    if (kind == kObject) util::log("spooner: made %s: static %d, frozen %d", q.name.c_str(), ENTITY::IS_ENTITY_STATIC(o) ? 1 : 0,
                                   ENTITY::_IS_ENTITY_FROZEN(o) ? 1 : 0);
    Rec& r = adopt(o, true, q.copy ? q.frozen : kind != kObject ? g_freezeVehicles : g_freezePlaced);
    r.name = q.name;
    if (kind == kPed) PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(o, TRUE);  // stands where put, doesn't run off
    setRotDeg(o, q.rotGiven ? q.rot : vec(0.f, 0.f, g_on ? camYawDeg() : entToDeg(ENTITY::GET_ENTITY_HEADING(game::me()))));
    if (!q.rotGiven && g_spawnGround) putOnGround(o);
    if (!q.copy && kind == kObject && !r.collision) {  // 0.14.1: made without collision, it fell through the map and the
        ENTITY::SET_ENTITY_COLLISION(o, TRUE, TRUE, FALSE);  // crosshair couldn't find it
        r.collision = true;
    }
    if (q.copy) {
        if (!q.collision) { ENTITY::SET_ENTITY_COLLISION(o, FALSE, FALSE, FALSE); r.collision = false; }
        if (!q.visible) { ENTITY::SET_ENTITY_VISIBLE(o, FALSE); r.visible = false; }
        if (q.alpha < 255) { ENTITY::SET_ENTITY_ALPHA(o, q.alpha, FALSE); r.alpha = q.alpha; }
    }
    // 0.14.1: let go of as a drag is (#294): frozen stays put; not frozen is woken (made dynamic, its physics on, checked
    // again two frames on), so one placed in the air with Freeze When Placed off falls instead of hanging there.
    restoreAfterGrab(r);
    select(o);
    g_lastKey = q.key;
    g_lastName = q.name;
}
void queueSpawn(const SpawnReq& q) { jobs::post(util::fmt("Spooner: spawning %s", q.name.c_str()).c_str(), [q] { spawnJob(q); }); }

// Where a new one goes: under the crosshair in Spooner Mode, else 8 m in front of you.
Vector3 spawnPoint() {
    if (g_on) return g_hitOk && len(sub(g_hitPos, g_cam.pos)) < 250.f ? g_hitPos : add(g_cam.pos, mul(camDir(), 10.f));
    Vector3 at = game::offset(game::me(), 0.f, 8.f, 0.f);
    at.z -= 1.f;
    return at;
}
void spawnModel(uint64_t key, const std::string& name) {
    pushRecent(key, name);
    SpawnReq q;
    q.key = key;
    q.name = name;
    q.pos = spawnPoint();
    queueSpawn(q);
}
void duplicate(const Rec& r) {
    finishTurn();
    SpawnReq q;
    q.key = r.key;
    q.name = r.name;
    q.pos = game::coords(r.e);
    q.rot = rotDeg(r.e);
    q.rotGiven = true;
    q.copy = true;
    q.frozen = r.frozen;
    q.collision = r.collision;
    q.visible = r.visible;
    q.alpha = r.alpha;
    queueSpawn(q);
}

// ============================================================================================
//  attaching
// ============================================================================================
// The offset rotation is kept in degrees as Euler angles in the game's rotation order 2 (yaw, then pitch, then roll:
// R = Rz * Rx * Ry), worked out from the entities' own axes so it's exact at any angle.
struct M3 { float m[3][3]; };
M3 axesOf(const Entity& e) {  // columns: the entity's right, forward, up in the world
    const Vector3 o = game::coords(e);
    const Vector3 c[3] = {sub(game::offset(e, 1.f, 0.f, 0.f), o), sub(game::offset(e, 0.f, 1.f, 0.f), o), sub(game::offset(e, 0.f, 0.f, 1.f), o)};
    M3 r;
    for (int j = 0; j < 3; ++j) {
        r.m[0][j] = c[j].x;
        r.m[1][j] = c[j].y;
        r.m[2][j] = c[j].z;
    }
    return r;
}
M3 mulM(const M3& a, const M3& b) {
    M3 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
            for (int k = 0; k < 3; ++k) r.m[i][j] += a.m[i][k] * b.m[k][j];
    return r;
}
M3 transposeM(const M3& a) {
    M3 r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i][j] = a.m[j][i];
    return r;
}
M3 fromDeg(Vector3 d) {  // x pitch, y roll, z yaw
    const float k = 0.0174532925f;
    const float cx = std::cos(d.x * k), sx = std::sin(d.x * k), cy = std::cos(d.y * k), sy = std::sin(d.y * k),
                cz = std::cos(d.z * k), sz = std::sin(d.z * k);
    M3 r;
    r.m[0][0] = cz * cy - sz * sx * sy; r.m[0][1] = -sz * cx; r.m[0][2] = cz * sy + sz * sx * cy;
    r.m[1][0] = sz * cy + cz * sx * sy; r.m[1][1] = cz * cx;  r.m[1][2] = sz * sy - cz * sx * cy;
    r.m[2][0] = -cx * sy;               r.m[2][1] = sx;       r.m[2][2] = cx * cy;
    return r;
}
Vector3 toDeg(const M3& r) {
    const float k = 57.2957795f;
    const float x = std::asin(std::clamp(r.m[2][1], -1.f, 1.f));
    return vec(x * k, std::atan2(-r.m[2][0], r.m[2][2]) * k, std::atan2(-r.m[0][1], r.m[1][1]) * k);
}

bool solidTo(const Rec& r) { return r.att.valid() && r.solid; }
// A hit hard enough breaks many props (a piece comes off, or it's torn loose), and what you see no longer follows the
// handle the Spooner moves: Solid attachments are unbreakable while attached.
void toughen(const Entity& e, bool on) {
    const BOOL t = on ? TRUE : FALSE;
    if (ENTITY::IS_ENTITY_AN_OBJECT(e)) {
        PHYSICS::SET_DISABLE_BREAKING(e, t);
        PHYSICS::SET_DISABLE_FRAG_DAMAGE(e, t);
    }
    ENTITY::SET_ENTITY_INVINCIBLE(e, t);
    ENTITY::SET_ENTITY_CAN_BE_DAMAGED(e, on ? FALSE : TRUE);
}
void placeSolid(Rec& r) {
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(r.e, game::offset(r.att, r.attOff.x, r.attOff.y, r.attOff.z), FALSE, FALSE, FALSE, -1.0f);
    setRotDeg(r.e, toDeg(mulM(axesOf(r.att), fromDeg(r.attRot))));
}
void applyAttach(Rec& r) {
    if (r.solid) {
        if (ENTITY::IS_ENTITY_ATTACHED(r.e)) ENTITY::DETACH_ENTITY(r.e, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(r.e, g_solidStyle == 0 ? TRUE : FALSE);
        ENTITY::SET_ENTITY_HAS_GRAVITY(r.e, g_solidStyle == 0 ? TRUE : FALSE);
        ENTITY::SET_ENTITY_COLLISION(r.e, r.attCollision ? TRUE : FALSE, TRUE, FALSE);
        toughen(r.e, true);
        r.haveCarrierWas = false;
        placeSolid(r);
        return;
    }
    toughen(r.e, false);
    ENTITY::SET_ENTITY_HAS_GRAVITY(r.e, TRUE);
    ENTITY::FREEZE_ENTITY_POSITION(r.e, FALSE);
    const Vector3 rot = vec(degToEnt(r.attRot.x), degToEnt(r.attRot.y), degToEnt(r.attRot.z));
    ENTITY::ATTACH_ENTITY_TO_ENTITY(r.e, r.att, 0, r.attOff, rot, FALSE, FALSE, r.attCollision ? TRUE : FALSE, FALSE, 2);
}
// Every frame: Solid attachments follow their vehicle (and keep out of its way).
void followSolid(float dt) {
    static int told = 0;  // what went wrong, a few times, for the log
    for (Rec& r : g_db) {
        if (!solidTo(r) || (g_grabbing && g_grabE == r.e)) continue;
        if (!exists(r.att) || !exists(r.e)) {
            if (told < 4) { ++told; util::log("spooner: %s: %s", r.name.c_str(), exists(r.e) ? "the vehicle it was on is gone" : "gone while attached"); }
            if (!exists(r.att)) { r.att = Entity{}; g_pagesDirty = true; }
            continue;
        }
        ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(r.e, r.att, TRUE);
        ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(r.att, r.e, TRUE);
        const Vector3 cp = game::coords(r.att);
        Vector3 vel = vec(0.f, 0.f, 0.f);
        if (r.haveCarrierWas && dt > 0.0005f) vel = mul(sub(cp, r.carrierWas), 1.f / dt);  // no GET_ENTITY_VELOCITY in the SDK
        if (len(vel) > 150.f) vel = vec(0.f, 0.f, 0.f);  // a teleport, not a speed
        r.carrierWas = cp;
        r.haveCarrierWas = true;
        if (g_solidStyle == 0) {
            ENTITY::FREEZE_ENTITY_POSITION(r.e, TRUE);  // a hit can unfreeze it
            placeSolid(r);
        } else {
            ENTITY::FREEZE_ENTITY_POSITION(r.e, FALSE);
            placeSolid(r);
            ENTITY::SET_ENTITY_VELOCITY(r.e, vel);
            ENTITY::SET_ENTITY_ANGULAR_VELOCITY(r.e, vec(0.f, 0.f, 0.f));
        }
    }
}
// What e is on: the game's attachment, or a Solid one.
Entity carrierOf(const Entity& e) {
    if (const Rec* r = find(e))
        if (solidTo(*r)) return r->att;
    return ENTITY::IS_ENTITY_ATTACHED(e) ? ENTITY::GET_ENTITY_ATTACHED_TO(e) : Entity{};
}
void attach(Rec& r, const Entity& veh) {
    if (!exists(veh) || veh == r.e) return util::notify("Point at another vehicle first");
    int depth = 0;  // no loops: a vehicle can't go on something that's (through others) already on it
    for (Entity up = veh; up.valid() && exists(up) && depth < 32; up = carrierOf(up), ++depth)
        if (up == r.e) return util::notify("%s is attached to %s: detach it first", nameOf(game::modelOf(veh)).c_str(), r.name.c_str());
    r.attOff = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(veh, game::coords(r.e));
    r.attRot = toDeg(mulM(transposeM(axesOf(veh)), axesOf(r.e)));
    r.att = veh;
    r.solid = g_solidDefault;
    applyAttach(r);
    const bool on = r.solid || ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(r.e, veh) != FALSE;
    if (on) util::notify("Attached %s to %s%s", r.name.c_str(), nameOf(game::modelOf(veh)).c_str(), r.solid ? i18n::tr(" (solid)").c_str() : "");
    else util::notify("The game didn't attach %s", r.name.c_str());
    g_pagesDirty = true;
}
void detach(Rec& r) {
    if (!r.att.valid()) return;
    if (ENTITY::IS_ENTITY_ATTACHED(r.e)) ENTITY::DETACH_ENTITY(r.e, TRUE, r.collision ? TRUE : FALSE);
    if (r.solid) {
        toughen(r.e, false);
        ENTITY::SET_ENTITY_HAS_GRAVITY(r.e, TRUE);
        ENTITY::SET_ENTITY_COLLISION(r.e, r.collision ? TRUE : FALSE, TRUE, FALSE);
        if (exists(r.att)) ENTITY::SET_ENTITY_NO_COLLISION_ENTITY(r.e, r.att, FALSE);  // they may touch again
    }
    r.att = Entity{};
    ENTITY::FREEZE_ENTITY_POSITION(r.e, r.frozen ? TRUE : FALSE);
    g_pagesDirty = true;
    util::notify("Detached %s", r.name.c_str());
}

// ============================================================================================
//  actions on the selection
// ============================================================================================
Rec* needSel() {
    Rec* r = sel();
    if (!r) util::notify("Select something first");
    return r;
}
void groundSel() {
    Rec* r = needSel();
    if (!r) return;
    if (r->att.valid()) return util::notify("It's attached: detach it first");
    finishTurn();
    if (g_grabbing && g_grabE == r->e) {  // dragging it: let go here (the drag would put it straight back)
        endGrab();
        g_press = false;  // and the held button doesn't pick it up again
    }
    putOnGround(r->e);
}
void levelSel() {
    Rec* r = needSel();
    if (!r) return;
    finishTurn();
    const Vector3 d = rotDeg(r->e);
    setRotDeg(r->e, vec(0.f, 0.f, d.z));
}
void deleteSel() {
    Rec* r = needSel();
    if (!r) return;
    const std::string n = r->name;
    if (r->e == Entity(game::vehicle())) return util::notify("You're in it: get out first");
    if (r->e == Entity(game::me())) return util::notify("That's you");
    if (g_grabbing && g_grabE == r->e) endGrab();
    Entity e = r->e;
    if (game::deleteEntity(e)) util::notify("Deleted %s", n.c_str());
    else util::notify("Couldn't delete %s", n.c_str());
    prune();
}
void freezeSel() {
    Rec* r = needSel();
    if (!r) return;
    setSpoonerFrozen(*r, !r->frozen);
    util::notify("%s: %s", r->name.c_str(), i18n::tr(r->frozen ? "frozen" : "free (physics)").c_str());
}
// 0.15.0: a wheel click's turn glides there. The angles asked for are kept: the game gives a tip past 90 degrees back as
// other angles for the same pose, so reading them each time stuck there.
struct Turning {
    Entity e;
    Vector3 d, back;  // the angles asked for, and what the game says they are (known once BACKED)
    bool backed = false, going = false;
    cammotion::Glide left[3];
} g_turning;
bool sameAngles(Vector3 a, Vector3 b) {
    return std::fabs(wrapDeg(a.x - b.x)) + std::fabs(wrapDeg(a.y - b.y)) + std::fabs(wrapDeg(a.z - b.z)) < 0.1f;
}
void turnFrame(float dt, float tau) {
    Turning& t = g_turning;
    if (!t.going) return;
    Rec* r = find(t.e);
    if (!r || !exists(t.e) || r->att.valid()) {
        t = {};
        return;
    }
    const Vector3 now = rotDeg(t.e);
    if (!(t.backed && sameAngles(now, t.back))) t.d = now;  // turned by something else since (physics, a menu row)
    float* v[3] = {&t.d.x, &t.d.y, &t.d.z};
    t.going = false;
    for (int i = 0; i < 3; ++i) {
        *v[i] = wrapDeg(*v[i] + t.left[i].step(dt, tau, 0.02f));
        t.going = t.going || t.left[i].left() != 0.f;
    }
    setRotDeg(t.e, t.d);
    t.back = rotDeg(t.e);
    t.backed = true;
}
void finishTurn() { turnFrame(0.f, 0.f); }  // the rest of it at once: before anything else reads or sets the rotation
void turnSel(int axis, float deg) {
    Rec* r = g_grabbing ? find(g_grabE) : sel();
    if (!r) return;
    g_rotShowUntil = util::now() + 1.5;
    if (r->att.valid()) {
        float* v = axis == 0 ? &r->attRot.x : axis == 1 ? &r->attRot.y : &r->attRot.z;
        *v = wrapDeg(*v + deg);
        applyAttach(*r);
        return;
    }
    if (g_turning.e != r->e) {
        finishTurn();
        g_turning = {};
        g_turning.e = r->e;
    }
    g_turning.left[axis].add(deg);
    g_turning.going = true;
}
void deleteAllSpawned() {
    endGrab();
    prune();
    int n = 0;
    const Entity mine = game::vehicle();
    for (Rec& r : g_db) {
        Entity e = r.e;
        if (r.spawned && e != mine) n += game::deleteEntity(e) ? 1 : 0;
    }
    prune();
    if (n) util::notify("Deleted %d", n);
    else util::notify("Nothing to delete");
}
void spawnAgain() {
    if (g_lastKey) spawnModel(g_lastKey, g_lastName);
    else util::notify("Spawn something from Spooner > Spawn first");
}
void attachKey() {
    finishTurn();
    Rec* s = sel();
    if (!s) util::notify("Select something, then point at a vehicle and press %s", keyOf(aAttach).c_str());
    else if (s->att.valid()) detach(*s);
    else if (g_hoverVeh && g_hover != s->e) attach(*s, g_hover);
    else if (exists(g_lastVeh) && g_lastVeh != s->e) attach(*s, g_lastVeh);
    else util::notify("Point the crosshair at a vehicle and press %s", keyOf(aAttach).c_str());
}

// ============================================================================================
//  the object browser (0.12.0): spawn without leaving Spooner Mode
// ============================================================================================
// A panel where the menu sits, in the menu's theme: Recent, Objects, Vehicles, Peds and Placed (what the Spooner spawned
// or took over). Type to search the tab (keyboard), Enter / A spawns at the crosshair and the browser stays open, so you
// can place one thing after another; on Placed, Enter / A selects it and turns the camera to it, Delete / X deletes it.
// Its rows are indices into the lists (no copies), worked out again only when the tab, the category, the search or the
// lists change; only the rows in view are drawn.
enum BrowserTab { tRecent, tObjects, tVehicles, tPeds, tPlaced, tCount };
enum RowKind : uint8_t { rCat, rItem, rRecent, rPlaced };
struct BRow { RowKind kind; int g, c, i; };  // rCat: g, c; rItem: g, c, i; rRecent: i; rPlaced: i = the Rec's id
struct SearchEntry { int c, i; std::string low; };
struct Browser {
    bool open = false;
    int tab = tObjects;
    int cat = -1;          // the category open on Objects / Vehicles / Peds; -1: the categories
    int sel = 0, top = 0;
    int catSel[3] = {0, 0, 0};  // where you were in the categories, for going back
    std::string query;
    std::vector<BRow> rows;
    bool dirty = true;
    unsigned listsGen = ~0u, recentGen = ~0u;
    double placedAt = 0;   // Placed is looked at again 4 times a second (things come and go)
    std::vector<SearchEntry> search[3];  // lower-case names per group, made at the first search
    unsigned searchGen = ~0u;
    Repeat up, down, pgUp, pgDown, back;
    int wheel = 0;         // the mouse wheel, while it's open
    double deleteAt = 0;   // View on the pad: the first press of two
} g_br;
constexpr int kBrowserRows = 12;
std::string lower(const std::string& s) {
    std::string o = s;
    for (char& ch : o) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return o;
}
const char* kindLabel(uint64_t key) {
    if (models::find(models::VEHICLES, key)) return "Vehicle";
    if (models::find(models::PEDS, key)) return "Ped";
    return "Object";
}
Rec* recById(int id) {
    for (Rec& r : g_db)
        if (r.id == id) return &r;
    return nullptr;
}
// The search's words (lower case): a name matches when it has every one, in any order ("cone road" finds
// prop_roadcone01a; an underscore is a space).
std::vector<std::string> g_words;
bool matches(const std::string& low) {
    for (const std::string& w : g_words)
        if (low.find(w) == std::string::npos) return false;
    return true;
}
void browserRebuild() {
    Browser& b = g_br;
    b.rows.clear();
    b.listsGen = g_listsGen;
    b.recentGen = g_recentGen;
    std::string q = lower(util::trim(b.query));
    for (char& ch : q)
        if (ch == '_') ch = ' ';
    g_words.clear();
    for (const std::string& w : util::split(q, ' '))
        if (!w.empty()) g_words.push_back(w);
    if (b.tab == tRecent) {
        for (size_t i = 0; i < g_recent.size(); ++i)
            if (q.empty() || matches(lower(g_recent[i].name))) b.rows.push_back({rRecent, 0, 0, int(i)});
    } else if (b.tab == tPlaced) {
        b.placedAt = util::now();
        for (const Rec& r : g_db)
            if (q.empty() || matches(lower(r.name))) b.rows.push_back({rPlaced, 0, 0, r.id});
    } else {
        const int g = b.tab - tObjects;
        const std::vector<Cat>& cats = g_groups[g];
        if (!q.empty()) {
            if (b.searchGen != g_listsGen) {  // the lower-case names, once per load of the lists
                for (auto& v : b.search) v.clear();
                b.searchGen = g_listsGen;
            }
            std::vector<SearchEntry>& se = b.search[g];
            if (se.empty())
                for (size_t c = 0; c < cats.size(); ++c)
                    for (size_t i = 0; i < cats[c].items.size(); ++i) se.push_back({int(c), int(i), lower(cats[c].items[i].name)});
            for (const SearchEntry& e : se)
                if (matches(e.low)) b.rows.push_back({rItem, g, e.c, e.i});
        } else if (b.cat < 0 || size_t(b.cat) >= cats.size()) {
            b.cat = -1;
            for (size_t c = 0; c < cats.size(); ++c) b.rows.push_back({rCat, g, int(c), 0});
        } else {
            for (size_t i = 0; i < cats[size_t(b.cat)].items.size(); ++i) b.rows.push_back({rItem, g, b.cat, int(i)});
        }
    }
    const int n = int(b.rows.size());
    b.sel = n ? std::clamp(b.sel, 0, n - 1) : 0;
    b.dirty = false;
}
// The row's name (no copy kept), or null if what it points at is gone.
const std::string* rowName(const BRow& r) {
    switch (r.kind) {
    case rCat: return &g_groups[r.g][size_t(r.c)].name;
    case rItem: return &g_groups[r.g][size_t(r.c)].items[size_t(r.i)].name;
    case rRecent: return size_t(r.i) < g_recent.size() ? &g_recent[size_t(r.i)].name : nullptr;
    case rPlaced: { Rec* x = recById(r.i); return x ? &x->name : nullptr; }
    }
    return nullptr;
}
void browserOpen(bool on) {
    if (on == g_br.open) return;
    g_br.open = on;
    if (on) {
        if (g_groups[kObject].empty() && g_groups[kVehicle].empty()) loadLists();
        g_br.dirty = true;
        g_br.wheel = 0;
        g_lbBrowser = g_rbBrowser = Bumper{};
        g_padSwallow |= g_pad.btn;  // the button that opened it does nothing more
        for (bool& w : g_actWas) w = true;  // nor a key held now
    } else {
        g_br.query.clear();
        g_br.dirty = true;
        g_padSwallow |= g_pad.btn;  // the button that closed it (Y, B) doesn't open it again or deselect
    }
}
void browserSetTab(int t) {
    t = (t + tCount) % tCount;
    if (t == g_br.tab) return;
    g_br.tab = t;
    g_br.cat = -1;
    g_br.sel = g_br.top = 0;
    if (t >= tObjects && t <= tPeds) g_br.sel = g_br.catSel[t - tObjects];
    g_br.dirty = true;
}
// Turn the camera to a thing, flying in to 12 m first when it's far.
void lookAt(const Entity& e) {
    const Vector3 p = game::coords(e);
    Vector3 d = sub(p, g_cam.pos);
    float l = len(d);
    if (l > 40.f) {
        g_cam.pos = add(g_cam.pos, mul(d, (l - 12.f) / l));
        d = sub(p, g_cam.pos);
        l = len(d);
    }
    if (l < 0.01f) return;
    g_cam.yaw = std::atan2(-d.x, d.y);
    g_cam.pitch = std::clamp(std::asin(std::clamp(d.z / l, -1.f, 1.f)), -1.55f, 1.55f);
}
void browserActivate() {
    Browser& b = g_br;
    if (b.sel < 0 || size_t(b.sel) >= b.rows.size()) return;
    const BRow r = b.rows[size_t(b.sel)];
    switch (r.kind) {
    case rCat:
        b.catSel[r.g] = b.sel;
        b.cat = r.c;
        b.sel = b.top = 0;
        b.dirty = true;
        break;
    case rItem: {
        const Item& it = g_groups[r.g][size_t(r.c)].items[size_t(r.i)];
        spawnModel(it.key, it.name);  // Recent changes: the row it's on stays (Recent's rows are rebuilt, not these)
        break;
    }
    case rRecent:
        if (size_t(r.i) < g_recent.size()) {
            const RecentItem it = g_recent[size_t(r.i)];
            spawnModel(it.key, it.name);
            b.sel = 0;  // it's first now
        }
        break;
    case rPlaced:
        if (Rec* x = recById(r.i)) {
            select(x->e);
            lookAt(x->e);
        }
        break;
    }
}
void browserDelete() {
    Browser& b = g_br;
    if (b.tab != tPlaced || b.sel < 0 || size_t(b.sel) >= b.rows.size()) return;
    if (Rec* x = recById(b.rows[size_t(b.sel)].i)) {
        select(x->e);
        deleteSel();
        b.dirty = true;
    }
}
void browserBack() {
    Browser& b = g_br;
    if (!b.query.empty()) { b.query.pop_back(); b.dirty = true; return; }
    if (b.cat >= 0 && b.tab >= tObjects && b.tab <= tPeds) {
        b.sel = b.catSel[b.tab - tObjects];
        b.cat = -1;
        b.dirty = true;
        return;
    }
    browserOpen(false);
}
// Typed text for the search: letters, digits, space, - _ and . (Shift for _).
char typedChar() {
    for (int vk = 'A'; vk <= 'Z'; ++vk)
        if (ui::keyPressed(vk)) return char(vk - 'A' + 'a');
    for (int vk = '0'; vk <= '9'; ++vk)
        if (ui::keyPressed(vk)) return char(vk);
    for (int vk = VK_NUMPAD0; vk <= VK_NUMPAD9; ++vk)
        if (ui::keyPressed(vk)) return char('0' + vk - VK_NUMPAD0);
    if (ui::keyPressed(VK_SPACE)) return ' ';
    if (ui::keyPressed(VK_OEM_MINUS)) return keyHeld(VK_SHIFT) ? '_' : '-';
    if (ui::keyPressed(VK_OEM_PERIOD)) return '.';
    return 0;
}
bool typeable(int vk) {
    return (vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9') || vk == VK_SPACE || vk == VK_OEM_MINUS || vk == VK_OEM_PERIOD;
}
// One frame of the browser's own input (Spooner Mode on, the menu closed).
void browserInput(double t) {
    Browser& b = g_br;
    if (!b.open) return;
    if (b.listsGen != g_listsGen || (b.tab == tRecent && b.recentGen != g_recentGen) ||
        (b.tab == tPlaced && t - b.placedAt > 0.25))
        b.dirty = true;
    if (b.dirty) browserRebuild();
    int move = 0;
    bool act = false, back = false, del = false;
    if (!g_keysOff) {
        if (char ch = typedChar()) {
            if (b.query.size() < 40) { b.query += ch; b.dirty = true; b.sel = b.top = 0; }
        }
        move -= repeatStep(b.up, ui::keyDown(VK_UP), t);
        move += repeatStep(b.down, ui::keyDown(VK_DOWN), t);
        move -= kBrowserRows * repeatStep(b.pgUp, ui::keyDown(VK_PRIOR), t, 0.15);
        move += kBrowserRows * repeatStep(b.pgDown, ui::keyDown(VK_NEXT), t, 0.15);
        if (ui::keyPressed(VK_HOME)) move = -100000;
        if (ui::keyPressed(VK_END)) move = 100000;
        if (ui::keyPressed(VK_LEFT)) browserSetTab(b.tab - 1);
        if (ui::keyPressed(VK_RIGHT)) browserSetTab(b.tab + 1);
        act = ui::keyPressed(VK_RETURN);
        back = repeatStep(b.back, ui::keyDown(VK_BACK), t, 0.05) != 0;
        del = ui::keyPressed(VK_DELETE);
        if (ui::keyPressed(VK_ESCAPE)) { browserOpen(false); return; }
    }
    if (g_pad.have && padComboBusy()) g_lbBrowser.clean = g_rbBrowser.clean = false;  // a combo, not a tab change
    if (g_pad.have && !padComboBusy()) {
        static Repeat pu, pd;
        move -= repeatStep(pu, padHeld(kPadUp), t);
        move += repeatStep(pd, padHeld(kPadDown), t);
        const int l = bumperSteps(g_lbBrowser, kPadLB, t), r = bumperSteps(g_rbBrowser, kPadRB, t);
        if (l) browserSetTab(b.tab - 1);
        if (r) browserSetTab(b.tab + 1);
        if (padPressed(kPadLeft)) move -= kBrowserRows;
        if (padPressed(kPadRight)) move += kBrowserRows;
        act = act || padPressed(kPadA);
        if (padPressed(kPadB)) {
            if (!b.query.empty()) { b.query.clear(); b.dirty = true; }
            else back = true;
        }
        if (padPressed(kPadX)) del = true;
        if (padPressed(kPadY)) { browserOpen(false); return; }
    }
    move -= b.wheel;  // the wheel forwards goes up the list
    b.wheel = 0;
    if (b.dirty) browserRebuild();
    const int n = int(b.rows.size());
    if (move && n) {
        if (move <= -100000) b.sel = 0;
        else if (move >= 100000) b.sel = n - 1;
        else if (std::abs(move) == 1 && (b.sel + move < 0 || b.sel + move >= n)) b.sel = (b.sel + move + n) % n;  // wraps, as the menu
        else b.sel = std::clamp(b.sel + move, 0, n - 1);
    }
    if (act) browserActivate();
    if (del) browserDelete();
    if (back) browserBack();
    if (b.dirty) browserRebuild();
    const int nn = int(b.rows.size());
    if (b.sel < b.top) b.top = b.sel;
    if (b.sel >= b.top + kBrowserRows) b.top = b.sel - kBrowserRows + 1;
    b.top = std::clamp(b.top, 0, std::max(0, nn - kBrowserRows));
}

// The pad (0.12.0): a shoulder button held with something selected makes the right stick turn it instead of the camera.
// LB: left / right turns it round (yaw), up / down tips it forwards and back (pitch). RB: left / right rolls it, up /
// down pushes a dragged thing farther or nearer. Up to 120 degrees a second, finer near the stick's middle.
bool padRotateMode() {
    return g_on && g_pad.have && !g_br.open && !ui::isOpen() && (padHeld(kPadLB) || padHeld(kPadRB)) && (g_grabbing || sel());
}
void padRotate(float dt) {
    if (!padRotateMode() || std::fabs(g_pad.rx) + std::fabs(g_pad.ry) < 0.001f) return;
    const float rate = 120.f * dt;
    if (padHeld(kPadLB)) {
        if (g_pad.rx != 0.f) turnSel(2, -g_pad.rx * rate);
        if (g_pad.ry != 0.f) turnSel(0, g_pad.ry * rate);
    } else {
        if (g_pad.rx != 0.f) turnSel(1, g_pad.rx * rate);
        if (g_pad.ry != 0.f && g_grabbing) g_grabWant = std::clamp(g_grabWant * std::pow(2.5f, g_pad.ry * dt), 0.5f, 400.f);
    }
}
// ============================================================================================
//  one frame in Spooner Mode
// ============================================================================================
bool turnByMouse(bool on, bool sticksKept, float gameTurned, float fov, float* yaw, float* pitch) {
    static HWND s_wnd = nullptr;
    if (on && (!s_wnd || GetForegroundWindow() != s_wnd)) {
        s_wnd = mouse::gameFocused() ? gameWindow() : nullptr;
        if (s_wnd) mouse::attach(s_wnd);  // the counts come through there, and the arrow is hidden
    }
    const bool raw = mouse::turn(s_wnd, on && camfeel::mouse() > 0.f, sticksKept, gameTurned, yaw, pitch);
    const float k = 0.002f * camfeel::mouse() * fov / 60.f;  // slower the closer the view, as the stick
    *yaw *= k;
    *pitch *= k;
    return raw;
}
void look(bool menuOpen, float dt) {
    const Vector3 gr = CAM::GET_GAMEPLAY_CAM_ROT(2);
    float gy = 0.f, gp = 0.f;  // how far the game's camera turned: the mouse, where its own counts don't get here
    if (g_cam.haveGp && !menuOpen) {
        gy = camRad(gr.z) - camRad(g_cam.lastGp.z);
        while (gy > 3.14159265f) gy -= 6.2831853f;
        while (gy < -3.14159265f) gy += 6.2831853f;
        gp = camRad(gr.x) - camRad(g_cam.lastGp.x);
    }
    g_cam.lastGp = gr;
    g_cam.haveGp = true;
    float yaw = 0.f, pitch = 0.f, mx = 0.f, my = 0.f;
    if (!turnByMouse(!menuOpen, g_ownRight, std::fabs(gy) + std::fabs(gp), g_fov, &mx, &my)) yaw += gy, pitch += gp;
    yaw -= mx;
    pitch -= my;
    if (!menuOpen) {
        const float turn = 1.6f * dt;
        if (!g_br.open) {  // the arrows move in the browser while it's open
            if (held(aLookL)) yaw += turn;
            if (held(aLookR)) yaw -= turn;
            if (held(aLookU)) pitch += turn;
            if (held(aLookD)) pitch -= turn;
        }
        // 0.12.0: the right stick, Spooner Mode's own (curved; faster the wider the view)
        if (g_ownRight && g_pad.have && !padRotateMode()) {  // a shoulder held with a selection: the stick turns it
            const float k = g_fov / 60.f * camfeel::stick() * dt;
            yaw -= g_pad.rx * 2.7f * k;
            pitch += g_pad.ry * 1.9f * k;
        }
    }
    const float tau = cammotion::lookTau(camfeel::smoothing());
    g_rig.yaw.add(yaw);
    g_rig.pitch.add(pitch);
    g_cam.yaw += g_rig.yaw.step(dt, tau);
    g_cam.pitch += g_rig.pitch.step(dt, tau);
    while (g_cam.yaw > 3.14159265f) g_cam.yaw -= 6.2831853f;
    while (g_cam.yaw < -3.14159265f) g_cam.yaw += 6.2831853f;
    if (std::fabs(g_cam.pitch) > 1.55f) {
        g_cam.pitch = std::clamp(g_cam.pitch, -1.55f, 1.55f);
        g_rig.pitch.clear();
    }
}

void fly(bool menuOpen, float dt) {
    float fwd = 0.f, side = 0.f, up = 0.f, mult = 1.f;
    if (!menuOpen) {
        if (!g_br.open) {  // letters type in the browser's search while it's open
            fwd = (held(aFwd) ? 1.f : 0.f) - (held(aBack) ? 1.f : 0.f);
            side = (held(aRight) ? 1.f : 0.f) - (held(aLeft) ? 1.f : 0.f);
            up = ((held(aUp) || held(aUp2)) ? 1.f : 0.f) - (held(aDown) ? 1.f : 0.f);
            if (fwd != 0.f || side != 0.f || up != 0.f) g_padUsed = false;
            mult = (held(aFast) ? 4.f : 1.f) * (held(aSlow) ? 0.25f : 1.f);
        }
        if (g_pad.have) {  // the sticks fly while browsing too
            fwd += g_pad.ly;
            side += g_pad.lx;
            up += g_pad.rt - g_pad.lt;
            if (g_padFast) mult *= 4.f;
        }
    }
    fwd = std::clamp(fwd, -1.f, 1.f);
    side = std::clamp(side, -1.f, 1.f);
    up = std::clamp(up, -1.f, 1.f);
    const float v = 10.f * g_speed * mult, tau = cammotion::flyTau(camfeel::smoothing());
    const Vector3 f = camDir(), r = vec(std::cos(g_cam.yaw), std::sin(g_cam.yaw), 0.f);
    const float x = g_rig.x.step((f.x * fwd + r.x * side) * v, dt, tau), y = g_rig.y.step((f.y * fwd + r.y * side) * v, dt, tau),
                z = g_rig.z.step((f.z * fwd + up) * v, dt, tau);
    g_cam.pos = add(g_cam.pos, vec(x, y, z));
}

// 0.14.1: the crosshair's line only finds what the game says it hit, so something Spooner placed without a collision
// shape (or with its collision off) could never be pointed at, selected or dragged (in game). When the line finds
// nothing to pick, or something farther, the boxes of everything the Spooner knows are tried too: the nearest box the
// line passes through. Pieces built into the map aren't entities at all: those stay out of reach (a limit of the game).
bool rayBox(const Rec& r, Vector3 from, Vector3 dir, float maxT, float* tOut) {
    const Box b = dims(r.key);
    const Vector3 mn = b.real ? b.mn : vec(-0.5f, -0.5f, -0.5f), mx = b.real ? b.mx : vec(0.5f, 0.5f, 0.5f);
    const Vector3 c = game::coords(r.e);
    const float reach = len(sub(mx, mn)) * 0.5f + len(vec((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, (mn.z + mx.z) * 0.5f));
    const Vector3 oc = sub(c, from);
    const float along = dot(oc, dir);
    if (along < -reach || along > maxT + reach || len(sub(oc, mul(dir, along))) > reach) return false;  // nowhere near the line
    const Vector3 o = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(r.e, from);
    const Vector3 o2 = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(r.e, add(from, dir));
    const Vector3 ld = sub(o2, o);
    const float oa[3] = {o.x, o.y, o.z}, da[3] = {ld.x, ld.y, ld.z}, lo[3] = {mn.x, mn.y, mn.z}, hi[3] = {mx.x, mx.y, mx.z};
    float t0 = 0.f, t1 = maxT;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(da[i]) < 1e-6f) {
            if (oa[i] < lo[i] || oa[i] > hi[i]) return false;
            continue;
        }
        float a = (lo[i] - oa[i]) / da[i], z = (hi[i] - oa[i]) / da[i];
        if (a > z) std::swap(a, z);
        t0 = std::max(t0, a);
        t1 = std::min(t1, z);
        if (t0 > t1) return false;
    }
    *tOut = t0;
    return true;
}

void ray() {
    const Vector3 d = camDir();
    const Vector3 to = add(g_cam.pos, mul(d, 600.f));
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(g_cam.pos, to, -1, game::me(), 7);
    alignas(16) uint64_t hit[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    const uint32_t st = vh::invoke<uint32_t>(kGetShapeTestResult, h, hit, end, normal, ent, FALSE);
    g_hitOk = st == 2 && (hit[0] & 0xFF);
    g_hover = Entity{};
    g_hoverVeh = false;
    Entity e;
    float hitT = 600.f;
    if (g_hitOk) {
        float p[3];
        memcpy(p, end, sizeof p);
        g_hitPos = vec(p[0], p[1], p[2]);
        hitT = len(sub(g_hitPos, g_cam.pos));
        e.a = ent[0];
        e.b = ent[1];
        bool pickable = exists(e) && e != Entity(game::me());
        if (pickable) {
            const bool o = ENTITY::IS_ENTITY_AN_OBJECT(e) != FALSE;
            pickable = o || ENTITY::IS_ENTITY_A_VEHICLE(e) != FALSE || ENTITY::IS_ENTITY_A_PED(e) != FALSE;
        }
        if (!pickable) e = Entity{};
    }
    // The Spooner's own: a box the line passes through before what it hit (or with nothing picked)
    float best = e.valid() ? hitT : std::min(hitT + 0.25f, 600.f);
    Entity boxed;
    for (const Rec& r : g_db) {
        if (r.e == e || !exists(r.e) || !r.visible || r.e == Entity(game::vehicle())) continue;
        float t = 0.f;
        if (rayBox(r, g_cam.pos, d, best, &t) && t < best) best = t, boxed = r.e;
    }
    if (boxed.valid()) {
        e = boxed;
        g_hitOk = true;
        g_hitPos = add(g_cam.pos, mul(d, best));
    }
    if (!e.valid()) return;
    const bool obj = ENTITY::IS_ENTITY_AN_OBJECT(e) != FALSE, veh = !obj && ENTITY::IS_ENTITY_A_VEHICLE(e) != FALSE;
    const bool ped = !obj && !veh && ENTITY::IS_ENTITY_A_PED(e) != FALSE;
    if (!obj && !veh && !ped) return;
    g_hover = e;
    g_hoverVeh = veh;
    g_recentObj = e;
    g_recentObjAt = util::now();
    if (veh && e != g_selE) g_lastVeh = e;  // the attach target: never the thing you'd attach
}

// 0.15.0: what the first clicks of each Spooner Mode did, for the log.
void logClick(const char* what, const char* name) {
    if (++g_clickLog <= 12) util::log("spooner: click: %s", util::fmt(what, name).c_str());
}
void mouseFrame(double t) {
    // Left button or Select / Drag: select (a tap) or drag (held). Right button: deselect.
    static bool lWas = false, rWas = false;
    const bool mouseL = mouse::button(VK_LBUTTON), mouseR = mouse::button(VK_RBUTTON);
    const bool padOk = g_pad.have && !g_br.open && !padComboBusy();  // the browser has the pad's buttons while it's open
    const bool nowL = mouseL || (!g_br.open && held(aGrab)) || (padOk && padHeld(kPadA));
    const bool nowR = mouseR || (padOk && padHeld(kPadB));
    if (mouseL || mouseR) g_padUsed = false;
    const bool lp = nowL && !lWas, lr = !nowL && lWas, rp = nowR && !rWas;
    lWas = nowL;
    rWas = nowR;
    // Nearer / Farther do the wheel's jobs: a step a press, repeating while held.
    static double pgNext = 0;
    static int pgWas = 0;
    const int pg = g_br.open ? 0 : (held(aNear) ? 1 : 0) - (held(aFar) ? 1 : 0);  // Page Up / Down page the browser
    int wheel = mouse::takeWheel();
    if (wheel) g_padUsed = false;
    if (g_br.open) {  // the wheel scrolls the browser
        g_br.wheel += wheel;
        wheel = 0;
    }
    if (pg && pg != pgWas) { wheel += pg; pgNext = t + 0.35; }
    else if (pg && t >= pgNext) { wheel += pg; pgNext = t + 0.08; }
    pgWas = pg;
    // The pad: d-pad up / down do the wheel's job; LB / RB turn the selection (else change the speed).
    int padTurn = 0;
    if (g_pad.have && padComboBusy()) g_lbWorld.clean = g_rbWorld.clean = false;  // a combo (the menu's RB + Left), not a turn
    if (padOk) {
        static Repeat du, dd;
        wheel += repeatStep(du, padHeld(kPadUp), t, 0.1) - repeatStep(dd, padHeld(kPadDown), t, 0.1);
        padTurn = bumperSteps(g_rbWorld, kPadRB, t) - bumperSteps(g_lbWorld, kPadLB, t);
    } else {
        g_lbWorld = g_rbWorld = Bumper{};
    }
    if (lp) {
        g_press = true;
        g_pressAt = t;
        // What's under the crosshair, or what was a moment ago (the ray flickers between a prop and what's behind it
        // while the camera moves).
        g_pressTarget = g_hover.valid() ? g_hover
                        : (g_recentObj.valid() && t - g_recentObjAt < 0.25 && exists(g_recentObj)) ? g_recentObj
                                                                                                    : Entity{};
        g_pressYaw = g_cam.yaw;
        g_pressPitch = g_cam.pitch;
    }
    if (g_press && !g_grabbing && nowL && g_pressTarget.valid() && exists(g_pressTarget)) {
        const float moved = std::fabs(g_cam.yaw - g_pressYaw) + std::fabs(g_cam.pitch - g_pressPitch);
        if (t - g_pressAt > 0.2 || moved > 0.01f) startGrab(g_pressTarget);
    }
    if (lr || (g_grabbing && !nowL)) {
        if (g_grabbing) endGrab();
        else if (g_press) {
            if (g_pressTarget.valid() && exists(g_pressTarget)) {
                const Rec& picked = adopt(g_pressTarget, false, false);
                logClick("selected %s", picked.name.c_str());
                select(g_pressTarget);
            } else {
                logClick(g_hitOk ? "nothing that can be picked there%s" : "nothing in reach there%s", "");
                select(Entity{});
            }
        }
        g_press = false;
    }
    if (rp && !g_grabbing) select(Entity{});
    if (padTurn) {
        if (g_grabbing || sel()) turnSel(2, -turnStep() * float(padTurn));  // RB: clockwise, as the right stick looks right
        else g_speed = std::clamp(g_speed * std::pow(1.25f, float(padTurn)), 0.05f, 20.f);
    }
    if (wheel) {
        const bool sh = held(aYaw), al = held(aPitch), ct = held(aRoll);
        if (sh || al || ct) {
            if (++g_clickLog <= 12) util::log("spooner: wheel: turning %s", sel() ? sel()->name.c_str() : "nothing (nothing is selected)");
            turnSel(sh ? 2 : al ? 0 : 1, turnStep() * float(wheel));
        }
        else if (g_grabbing) g_grabWant = std::clamp(g_grabWant * std::pow(1.12f, float(wheel)), 0.5f, 400.f);
        else g_speed = std::clamp(g_speed * std::pow(1.25f, float(wheel)), 0.05f, 20.f);
    }
}

void keys(bool menuOpen, double now) {
    bool g = pressedAct(aGround), f = pressedAct(aFreeze), c = pressedAct(aCopy), v = pressedAct(aAgain),
         t = pressedAct(aAttach), del = pressedAct(aDelete), r = pressedAct(aLevel);
    const bool br = pressedAct(aBrowse);
    const bool hide = pressedAct(aHide);
    if (menuOpen) return;
    if (g_br.open) {
        // The browser has the keys (letters type in its search) and the pad's buttons; its own key closes it unless
        // it's one that types.
        if (br && !typeable(vkOf(aBrowse))) browserOpen(false);
        return;
    }
    if (br) {
        browserOpen(true);
        return;
    }
    if (hide) {
        g_hudOff = !g_hudOff;
        if (g_hudOff) util::notify(i18n::tr("Spooner HUD hidden: %s shows it again").c_str(), keyOf(aHide).c_str());
    }
    if (g_pad.have && !padComboBusy()) {
        if (padPressed(kPadY)) { browserOpen(true); return; }
        g = g || padPressed(kPadX);
        f = f || padPressed(kPadStart);
        r = r || padPressed(kPadR3);
        c = c || padPressed(kPadLeft);
        t = t || padPressed(kPadRight);
        if (padPressed(kPadL3)) {
            g_padFast = !g_padFast;
            util::notify(g_padFast ? "Spooner: fast (x4)" : "Spooner: normal speed");
        }
        if (padPressed(kPadBack)) {  // twice, so a stray press of the small button never deletes
            if (!sel()) util::notify("Select something first");
            else if (now - g_br.deleteAt < 1.5) { del = true; g_br.deleteAt = 0; }
            else { g_br.deleteAt = now; util::notify("Press %s again to delete it", padName(kPadBack).c_str()); }
        }
    }
    if (g) groundSel();
    if (f) freezeSel();
    if (r) levelSel();
    if (del) deleteSel();
    if (c) {
        if (Rec* s = sel()) duplicate(*s);
        else util::notify("Select something to copy");
    }
    if (v) spawnAgain();
    if (t) attachKey();
}

void updateGrab(float dt) {
    if (!g_grabbing) return;
    if (!exists(g_grabE)) { g_grabbing = false; return; }
    g_grabDist *= std::pow(g_grabWant / g_grabDist, cammotion::part(dt, 0.06f));  // a wheel click glides there
    const Vector3 target = add(add(g_cam.pos, mul(camDir(), g_grabDist)), g_grabOff);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_grabE, target, FALSE, FALSE, FALSE, -1.0f);
}

// ============================================================================================
//  drawing
// ============================================================================================
bool project(Vector3 w, float* sx, float* sy) {
    const Vector3 f = camDir();
    const Vector3 r = vec(std::cos(g_cam.yaw), std::sin(g_cam.yaw), 0.f);
    const Vector3 u = cross(r, f);
    const Vector3 d = sub(w, g_cam.pos);
    const float z = dot(d, f);
    if (z < 0.05f) return false;
    const float th = std::tan(g_fov * 0.5f * 0.0174532925f);
    *sx = 0.5f + dot(d, r) / (z * th * ui::winAspect()) * 0.5f;
    *sy = 0.5f - dot(d, u) / (z * th) * 0.5f;
    return true;
}
void dotted(float x0, float y0, float x1, float y1, uint32_t c) {
    const float px = (x1 - x0) / ui::PX(1.f), py = (y1 - y0) / ui::PY(1.f);
    const int n = std::clamp(int(std::sqrt(px * px + py * py) / 4.f), 2, 120);
    const float w = ui::PX(2.f), h = ui::PY(2.f);
    for (int i = 0; i <= n; ++i) {
        const float k = float(i) / float(n);
        const float x = x0 + (x1 - x0) * k, y = y0 + (y1 - y0) * k;
        if (x < 0.f || x > 1.f || y < 0.f || y > 1.f) continue;
        ui::rect(x - w * 0.5f, y - h * 0.5f, w, h, c);
    }
}
// The model's box around an entity; returns the top centre on screen for a label.
bool box(const Entity& e, uint32_t c, float* lx, float* ly) {
    const Box b = dims(game::modelOf(e));
    float sx[8], sy[8];
    bool on[8];
    for (int i = 0; i < 8; ++i) {
        const Vector3 corner = game::offset(e, i & 1 ? b.mx.x : b.mn.x, i & 2 ? b.mx.y : b.mn.y, i & 4 ? b.mx.z : b.mn.z);
        on[i] = project(corner, &sx[i], &sy[i]);
    }
    static const int kEdges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
    for (const auto& ed : kEdges)
        if (on[ed[0]] && on[ed[1]]) dotted(sx[ed[0]], sy[ed[0]], sx[ed[1]], sy[ed[1]], c);
    return project(game::offset(e, (b.mn.x + b.mx.x) * 0.5f, (b.mn.y + b.mx.y) * 0.5f, b.mx.z), lx, ly);
}
// textC: the text's colour, if not the stripe's (the theme's accent can be as dark as the panel: an empty box, in game).
void label(const std::string& s, float x, float y, uint32_t c, uint32_t textC = 0) {
    // 0.14.1: in the theme's panel colour with a stripe in the label's own colour (selected, dragged, a vehicle)
    const ui::PanelLook& L = ui::panelLook();
    const float size = 0.0135f;
    const float w = ui::textWidth(s, size) * 1.06f + ui::PX(22), h = ui::PY(24), top = y - ui::PY(32);
    ui::rect(x - w * 0.5f, top, w, h, (L.panel & 0xFFFFFF00u) | 0xD8u);
    ui::rect(x - w * 0.5f, top, ui::PX(2), h, c);
    ui::text(s, x + ui::PX(1), top + h * 0.5f, size, textC ? textC : c, 1);
}

// The object browser, where the menu sits and in its theme. Only the rows in view are drawn.
void drawBrowser() {
    Browser& b = g_br;
    if (b.dirty) browserRebuild();
    const ui::PanelLook& L = ui::panelLook();
    const uint32_t acc = ui::accent(), acc2 = ui::accent2();
    auto withA = [](uint32_t c, uint32_t a) { return (c & 0xFFFFFF00u) | (a & 0xFF); };
    const float x = ui::menuX(), w = std::max(ui::menuWidth(), 0.235f);
    float y = ui::menuY();
    const int n = int(b.rows.size());

    // Where the next one goes: a marker at the crosshair's spot.
    float mx, my;
    if (g_hitOk && project(spawnPoint(), &mx, &my)) {
        const float s = ui::PX(7), t = ui::PY(7);
        ui::rect(mx - s, my - ui::PY(1), s * 2.f, ui::PY(2), acc);
        ui::rect(mx - ui::PX(1), my - t, ui::PX(2), t * 2.f, acc);
        ui::rect(mx - ui::PX(3), my - ui::PY(3), ui::PX(6), ui::PY(6), withA(acc2, 0xC0));
        label(i18n::tr("Spawns here") + util::fmt("  %.0f m", len(sub(spawnPoint(), g_cam.pos))), mx, my - ui::PY(12), acc,
              L.textSel);
    }

    // Title
    ui::rect(x, y, w, L.titleH, L.titleBar);
    ui::panelHGrad(x, y, w, ui::PY(2), acc, acc2);
    ui::rect(x, y + ui::PY(8), ui::PX(3), L.titleH - ui::PY(16), acc2);
    const float tcy = y + L.titleH * 0.5f;
    static const std::string s_title = "OBJECT BROWSER";
    ui::text(i18n::tr(s_title), x + L.padX + ui::PX(1), tcy + ui::PY(1), L.textTitle, L.shadow, 0);
    ui::text(i18n::tr(s_title), x + L.padX, tcy, L.textTitle, L.textSel, 0);
    ui::text(util::fmt("%d / %d", n ? b.sel + 1 : 0, n), x + w - L.padX, tcy, L.textSmall, L.textDim, 2);
    y += L.titleH;

    // Tabs
    static const char* const kTabs[tCount] = {"Recent", "Objects", "Vehicles", "Peds", "Placed"};
    const float tabH = L.crumbH * 1.25f, tabW = w / float(tCount);
    ui::rect(x, y, w, tabH, L.crumbBar);
    for (int i = 0; i < tCount; ++i) {
        const float tx = x + tabW * float(i);
        const bool on = i == b.tab;
        if (on) {
            ui::panelHGrad(tx, y, tabW, tabH, withA(L.sel, 0x40), withA(L.sel, 0x14));
            ui::rect(tx + ui::PX(4), y + tabH - ui::PY(2), tabW - ui::PX(8), ui::PY(2), acc);
        }
        ui::text(ui::fitText(i18n::tr(kTabs[i]), tabW - ui::PX(6), L.textSmall), tx + tabW * 0.5f, y + tabH * 0.5f, L.textSmall,
                 on ? L.textSel : L.textDim, 1);
    }
    y += tabH;

    // Search, or where you are
    ui::rect(x, y, w, L.crumbH, withA(L.crumbBar, 0xFF));
    const float ccy = y + L.crumbH * 0.5f;
    if (!b.query.empty()) {
        ui::text(ui::fitText(i18n::tr("Search:") + " " + b.query + "_", w - L.padX * 2.f - ui::PX(60), L.textSmall), x + L.padX, ccy,
                 L.textSmall, acc2, 0);
        ui::text(util::fmt(i18n::tr("%d found").c_str(), n), x + w - L.padX, ccy, L.textSmall, L.textDim, 2);
    } else if (b.cat >= 0 && b.tab >= tObjects && b.tab <= tPeds && size_t(b.cat) < g_groups[b.tab - tObjects].size()) {
        ui::text(ui::fitText(i18n::tr(kTabs[b.tab]) + "  >  " + g_groups[b.tab - tObjects][size_t(b.cat)].name, w - L.padX * 2.f,
                             L.textSmall), x + L.padX, ccy, L.textSmall, L.textDim, 0);
    } else {
        ui::text(i18n::tr(g_padUsed ? "Search with the keyboard: just type" : "Type to search"), x + L.padX, ccy, L.textSmall,
                 L.textMuted, 0);
    }
    y += L.crumbH;

    // Rows
    const int vis = std::min(std::max(n, 1), kBrowserRows);
    const float listH = float(kBrowserRows) * L.rowH;
    ui::rect(x, y, w, listH, L.panel);
    const bool scroll = n > kBrowserRows;
    const float right = x + w - L.padX - (scroll ? ui::PX(8) : 0.f);
    if (n == 0) {
        const char* empty = !b.query.empty()          ? "(no matches)"
                            : b.tab == tRecent        ? "Nothing spawned yet: what you spawn shows here"
                            : b.tab == tPlaced        ? "Nothing placed yet"
                            : b.tab == tObjects       ? "objects.txt is missing or empty"
                                                      : "(empty)";
        ui::text(ui::fitText(i18n::tr(empty), w - L.padX * 2.f, L.textRow), x + w * 0.5f, y + L.rowH * 0.5f, L.textRow, L.textMuted, 1);
    } else {
        for (int k = 0; k < vis && b.top + k < n; ++k) {
            const int idx = b.top + k;
            const BRow& r = b.rows[size_t(idx)];
            const float ry = y + float(k) * L.rowH, cy = ry + L.rowH * 0.5f;
            const bool on = idx == b.sel;
            if (on) {
                ui::panelHGrad(x, ry, w, L.rowH, withA(L.sel, 0x58), withA(L.sel, 0x1C));
                ui::rect(x, ry, ui::PX(4), L.rowH, L.sel);
                ui::rect(x + ui::PX(4), ry, ui::PX(2), L.rowH, withA(acc2, 0x90));
            } else if (idx & 1) {
                ui::rect(x, ry, w, L.rowH, L.stripe);
            }
            // The right side: a count and an arrow for a category, the kind, the category (search), or how far.
            std::string val;
            switch (r.kind) {
            case rCat: val = util::fmt("%zu  >", g_groups[r.g][size_t(r.c)].items.size()); break;
            case rItem: if (!b.query.empty()) val = g_groups[r.g][size_t(r.c)].name; break;
            case rRecent: if (size_t(r.i) < g_recent.size()) val = i18n::tr(kindLabel(g_recent[size_t(r.i)].key)); break;
            case rPlaced:
                if (Rec* x2 = recById(r.i))
                    val = util::fmt("%s%.0f m", x2->spawned ? "" : (i18n::tr("taken") + "  ").c_str(),
                                    exists(x2->e) ? len(sub(game::coords(x2->e), g_cam.pos)) : 0.f);
                break;
            }
            float end = right;
            if (!val.empty()) {
                const std::string v = ui::fitText(val, w * 0.38f, L.textSmall);
                ui::text(v, right, cy, L.textSmall, on ? L.textSel : L.textDim, 2);
                end = right - ui::textWidth(v, L.textSmall) - ui::PX(10);
            }
            const std::string* nm = rowName(r);
            const float lx = x + L.padX + (on ? ui::PX(4) : 0.f);
            if (nm) ui::text(ui::fitText(*nm, end - lx, L.textRow), lx, cy, L.textRow, on ? L.textSel : L.text, 0);
        }
        if (scroll) {
            const float tx = x + w - ui::PX(7), ty = y + ui::PY(4), tH = listH - ui::PY(8);
            const float thumbH = std::max(ui::PY(16), tH * float(kBrowserRows) / float(n));
            const float thumbY = ty + (tH - thumbH) * float(b.top) / float(std::max(1, n - kBrowserRows));
            ui::rect(tx, ty, ui::PX(3), tH, L.track);
            ui::rect(tx, thumbY, ui::PX(3), thumbH, acc);
        }
    }
    y += listH;

    // What the row does
    std::string desc;
    if (n && size_t(b.sel) < b.rows.size()) {
        const BRow& r = b.rows[size_t(b.sel)];
        switch (r.kind) {
        case rCat: desc = i18n::tr("Open the category."); break;
        case rItem: {
            const Item& it = g_groups[r.g][size_t(r.c)].items[size_t(r.i)];
            desc = i18n::tr("Spawns at the crosshair; the browser stays open for the next one.") +
                   util::fmt("  0x%016llX", (unsigned long long)it.key);
            break;
        }
        case rRecent: desc = i18n::tr("Spawns it again at the crosshair."); break;
        case rPlaced: desc = i18n::tr("Select it and turn the camera to it. Delete removes it."); break;
        }
    } else if (b.tab == tObjects && b.query.empty()) {
        desc = i18n::tr("Not every object in the game: Spooner > Spawn > Spawn by Model Name takes any other.");
    }
    const float descH = L.rowH * 0.95f;
    ui::rect(x, y, w, descH, L.descBg);
    ui::panelHGrad(x, y, w, ui::PY(1), withA(acc, 0xA0), withA(acc2, 0x40));
    ui::rect(x, y + ui::PY(6), ui::PX(2), descH - ui::PY(12), acc2);
    ui::text(ui::fitText(desc, w - L.padX * 2.f - ui::PX(6), L.textDesc), x + L.padX + ui::PX(4), y + descH * 0.5f, L.textDesc,
             L.textDim, 0);
    y += descH;

    // Keys
    std::string hint;
    if (g_padUsed)
        hint = util::fmt(i18n::tr("%s spawn   %s back   %s / %s tabs   %s delete   %s close").c_str(), padName(kPadA).c_str(),
                         padName(kPadB).c_str(), padName(kPadLB).c_str(), padName(kPadRB).c_str(), padName(kPadX).c_str(),
                         padName(kPadY).c_str());
    else
        hint = util::fmt(i18n::tr("Enter spawn   Backspace back   Left / Right tabs   Wheel scroll   %s close").c_str(),
                         typeable(vkOf(aBrowse)) ? "Esc" : keyOf(aBrowse).c_str());
    const float fh = L.footerRowH + ui::PY(4);
    ui::rect(x, y, w, fh, L.footerBg);
    ui::panelHGrad(x, y + fh - ui::PY(2), w, ui::PY(2), acc, acc2);
    ui::text(ui::fitText(hint, w - L.padX * 2.f, L.textFooter), x + w * 0.5f, y + fh * 0.5f - ui::PY(1), L.textFooter, L.textDim, 1);
}

// ---- the key guide (0.14.1) -----------------------------------------------------------------------------------------
// Up to 0.14.0 a single line across the bottom of the screen named every key at once (about fifteen, shrunk to fit), hard
// to read and in the way. Now a small card in the menu's look, bottom right (notifications are bottom left), says only
// what you can do now: with nothing selected, how to fly and pick something; with something selected, how to move and
// change it; while dragging, how to place it. Keys as you bound them (Controls), the pad's buttons when the pad was used
// last. The top left says how to open the object browser. Hide HUD (H) hides it all; Spooner > Controls Panel off keeps
// only the browser hint.
struct GuideRow { std::string key, what; };
std::vector<GuideRow> guideRows(const Rec* s) {
    auto tr = [](const char* t) { return i18n::tr(t); };
    auto join = [](std::initializer_list<std::string> ks) {
        std::string o;
        for (const std::string& k : ks) o += (o.empty() ? "" : " / ") + k;
        return o;
    };
    const std::string turn = util::fmt(i18n::tr("Turn %.0f\xC2\xB0").c_str(), turnStep());
    const std::string turnAll = util::fmt(i18n::tr("Turn %.0f\xC2\xB0 (%s tip, %s roll)").c_str(), turnStep(), keyOf(aPitch).c_str(),
                                          keyOf(aRoll).c_str());
    std::vector<GuideRow> r;
    if (g_padUsed) {
        const std::string a = padName(kPadA);
        if (g_grabbing) {
            r.push_back({tr("Release") + " " + a, tr("Place it")});
            r.push_back({join({padName(kPadUp), padName(kPadDown)}), tr("Nearer / farther")});
            r.push_back({join({padName(kPadLB), padName(kPadRB)}), turn});
            r.push_back({padName(kPadStart), tr("Freeze it there")});
        } else if (s) {
            r.push_back({tr("Hold") + " " + a, tr("Drag")});
            r.push_back({padName(kPadB), tr("Deselect")});
            r.push_back({join({padName(kPadLB), padName(kPadRB)}), turn});
            r.push_back({join({padName(kPadX), padName(kPadStart), padName(kPadR3)}), tr("Ground / freeze / level")});
            r.push_back({join({padName(kPadLeft), padName(kPadRight)}), tr("Copy / attach")});
            r.push_back({padName(kPadBack) + " x2", tr("Delete")});
        } else {
            r.push_back({a, tr("Select, hold to drag")});
            r.push_back({tr("Left stick"), tr("Fly")});
            r.push_back({tr("Right stick"), tr("Look")});
            r.push_back({join({padName(WORD(ui::kPadLT)), padName(WORD(ui::kPadRT))}), tr("Down / up")});
            r.push_back({join({padName(kPadUp), padName(kPadDown)}), tr("Faster / slower")});
            r.push_back({padName(kPadL3), g_padFast ? tr("Fast mode (on)") : tr("Fast mode")});
        }
        return r;
    }
    const std::string sel = tr("Mouse") + " / " + keyOf(aGrab);
    if (g_grabbing) {
        r.push_back({tr("Let go"), tr("Place it")});
        r.push_back({tr("Wheel"), tr("Nearer / farther")});
        r.push_back({keyOf(aYaw) + " + " + tr("Wheel"), turnAll});
        r.push_back({keyOf(aFreeze), tr("Freeze it there")});
    } else if (s) {
        r.push_back({tr("Hold") + " " + sel, tr("Drag")});
        r.push_back({tr("Right click"), tr("Deselect")});
        r.push_back({keyOf(aYaw) + " + " + tr("Wheel"), turnAll});
        r.push_back({join({keyOf(aGround), keyOf(aFreeze), keyOf(aLevel)}), tr("Ground / freeze / level")});
        r.push_back({join({keyOf(aCopy), keyOf(aAttach)}), tr("Copy / attach")});
        r.push_back({keyOf(aDelete), tr("Delete")});
    } else {
        r.push_back({sel, tr("Select, hold to drag")});
        r.push_back({join({keyOf(aFwd), keyOf(aLeft), keyOf(aBack), keyOf(aRight)}), tr("Fly")});
        r.push_back({join({keyOf(aUp), keyOf(aDown)}), tr("Up / down")});
        r.push_back({join({keyOf(aFast), keyOf(aSlow)}), tr("Fast / slow (hold)")});
        r.push_back({tr("Wheel"), tr("Flight speed")});
        r.push_back({keyOf(aAgain), tr("Spawn last again")});
    }
    return r;
}

// The look (0.14.1): minimal, in the theme in effect. One accent stripe down the left edge, hairlines for edges and
// dividers, keys drawn as keycaps (a faint fill and a thin outline in the theme's text colour), no bars or underlines.
uint32_t withAlpha(uint32_t c, uint32_t a) { return (c & 0xFFFFFF00u) | (a & 0xFFu); }
void hairBox(float x, float y, float w, float h, uint32_t c) {
    const float px = ui::PX(1), py = ui::PY(1);
    ui::rect(x, y, w, py, c);
    ui::rect(x, y + h - py, w, py, c);
    ui::rect(x, y, px, h, c);
    ui::rect(x + w - px, y, px, h, c);
}
// A card: the theme's panel colour, a hairline edge and the accent stripe (accent to accent2, top to bottom).
void card(float x, float y, float w, float h, uint32_t stripeTop, uint32_t stripeBot) {
    const ui::PanelLook& L = ui::panelLook();
    ui::rect(x, y, w, h, L.panel);
    hairBox(x, y, w, h, withAlpha(L.text, 0x1C));
    ui::panelVGrad(x, y, ui::PX(3), h, stripeTop, stripeBot);
}

// A key as a keycap; returns its width.
float keyChip(const std::string& k, float x, float cy, float size, bool draw = true) {
    const ui::PanelLook& L = ui::panelLook();
    const float ks = size * 0.92f;
    const float w = std::max(ui::PX(26), ui::textWidth(k, ks) * 1.08f + ui::PX(16)), h = ui::PY(22);
    if (draw) {
        ui::rect(x, cy - h * 0.5f, w, h, withAlpha(L.text, 0x14));
        hairBox(x, cy - h * 0.5f, w, h, withAlpha(L.text, 0x48));
        ui::text(k, x + w * 0.5f, cy, ks, L.textSel, 1);
    }
    return w;
}

// Top left, where the menu opens (it isn't open now): how to open the object browser.
void drawBrowseHint() {
    const ui::PanelLook& L = ui::panelLook();
    const std::string key = g_padUsed ? padName(kPadY) : keyOf(aBrowse);
    const std::string what = i18n::tr("Object browser");
    const float size = L.textSmall, h = ui::PY(34), x = ui::menuX(), y = ui::menuY(), cy = y + h * 0.5f;
    const float kw = keyChip(key, 0.f, 0.f, size, false);
    const float w = ui::PX(3) + L.padX + kw + ui::PX(10) + ui::textWidth(what, size) + L.padX;
    card(x, y, w, h, ui::accent(), ui::accent2());
    keyChip(key, x + ui::PX(3) + L.padX, cy, size);
    ui::text(what, x + ui::PX(3) + L.padX + kw + ui::PX(10), cy, size, L.text, 0);
}

// Bottom right: what you can do now.
void drawPanel(const Rec* s) {
    const ui::PanelLook& L = ui::panelLook();
    const uint32_t acc = ui::accent(), acc2 = ui::accent2();
    // Made again only when something on it changes (the keys, the selection, dragging, the pad, the speed).
    static std::vector<GuideRow> s_rows;
    static float s_keyW = 0.f, s_w = 0.f;
    static uint64_t s_key = ~0ull;
    uint64_t bindHash = 1469598103934665603ull;
    for (int i = 0; i < aCount; ++i) bindHash = (bindHash ^ uint64_t(g_bindIdx[i] + 1)) * 1099511628211ull;
    const uint64_t key = bindHash ^ ((uint64_t(g_padUsed) << 0) | (uint64_t(g_grabbing) << 1) | (uint64_t(s != nullptr) << 2) |
                                     (uint64_t(g_padFast) << 3) | (uint64_t(util::padFamily() & 3) << 4) |
                                     (uint64_t(g_turnIdx & 7) << 6) | (uint64_t(ui::hotkey(ui::Hotkey::Spooner) & 0xFFFF) << 9) |
                                     (uint64_t(std::lround(ui::winAspect() * 100.f) & 0x3FF) << 26));
    const float size = L.textSmall;
    const std::string hideK = keyOf(aHide), exitK = modeKey();
    const std::string hideW = i18n::tr("Hide HUD"), exitW = i18n::tr("Exit");
    const float inX = ui::PX(3) + L.padX;  // past the stripe
    if (key != s_key) {
        s_key = key;
        s_rows = guideRows(s);
        s_keyW = 0.f;
        float whatW = 0.f;
        for (const GuideRow& r : s_rows) {
            s_keyW = std::max(s_keyW, keyChip(r.key, 0.f, 0.f, size, false));
            whatW = std::max(whatW, ui::textWidth(r.what, size));
        }
        float footW = keyChip(exitK, 0.f, 0.f, size, false) + ui::PX(8) + ui::textWidth(exitW, size);
        if (!g_padUsed) footW += keyChip(hideK, 0.f, 0.f, size, false) + ui::PX(8) + ui::textWidth(hideW, size) + ui::PX(18);
        // its limits as fractions of a 16:9 screen, so it isn't wider than it needs on an ultrawide one (#334's scale)
        const float sc = ui::toastAspectScale(ui::winAspect());
        s_w = std::clamp(std::max(s_keyW + ui::PX(12) + whatW, footW) + inX + L.padX, 0.15f * sc, 0.30f * sc);
    }
    const float rowH = ui::PY(28), headH = ui::PY(32), footH = ui::PY(32), gap = ui::PY(6);
    const float h = headH + gap + rowH * float(s_rows.size()) + gap + footH;
    const float x = 1.f - s_w - ui::PX(24), y0 = 0.975f - h;
    card(x, y0, s_w, h, acc, acc2);
    float y = y0;

    // Header: SPOONER in the accent, and the flight speed (or what's in your hands)
    ui::text(i18n::tr("SPOONER"), x + inX, y + headH * 0.5f, size, acc, 0);
    std::string right = util::fmt("%.2fx%s", g_speed, g_padFast ? "  FAST" : "");
    if (g_grabbing && s) right = ui::fitText(s->name, s_w * 0.6f, size);
    ui::text(right, x + s_w - L.padX, y + headH * 0.5f, size, L.textDim, 2);
    y += headH;
    ui::rect(x + inX, y, s_w - inX - L.padX, ui::PY(1), withAlpha(L.text, 0x22));
    y += gap;

    // The rows: a keycap, what it does
    for (const GuideRow& r : s_rows) {
        const float cy = y + rowH * 0.5f;
        const float kw = keyChip(r.key, 0.f, 0.f, size, false);
        keyChip(r.key, x + inX + s_keyW - kw, cy, size);  // keycaps end on one line, next to what they do
        ui::text(r.what, x + inX + s_keyW + ui::PX(12), cy, size, L.text, 0);
        y += rowH;
    }
    y += gap;

    // Footer: hiding it all, and leaving, as keycaps too
    ui::rect(x + inX, y, s_w - inX - L.padX, ui::PY(1), withAlpha(L.text, 0x22));
    const float fcy = y + footH * 0.5f;
    float fx = x + inX;
    if (!g_padUsed) {
        fx += keyChip(hideK, fx, fcy, size) + ui::PX(8);
        ui::text(hideW, fx, fcy, size, L.textDim, 0);
        fx += ui::textWidth(hideW, size) + ui::PX(18);
    }
    fx += keyChip(exitK, fx, fcy, size) + ui::PX(8);
    ui::text(exitW, fx, fcy, size, L.textDim, 0);
}

void draw(bool menuOpen) {
    if (g_hudOff) {  // Hide HUD (0.14.1): nothing but the object browser, if you open it
        if (!menuOpen && g_br.open) drawBrowser();
        return;
    }
    const uint32_t cc = g_hover.valid() ? (g_hoverVeh ? 0x6FB7FFFF : 0xFFFFFFFF) : 0xFFFFFFA0;
    ui::rect(0.5f - ui::PX(10), 0.5f - ui::PY(1), ui::PX(20), ui::PY(2), cc);  // crosshair
    ui::rect(0.5f - ui::PX(1), 0.5f - ui::PY(10), ui::PX(2), ui::PY(20), cc);

    float lx, ly;
    Rec* s = sel();
    if (s && exists(s->e)) {
        const uint32_t c = g_grabbing ? 0x5DFF8AFF : 0xFFD27AFF;
        if (box(s->e, c, &lx, &ly)) {
            std::string t = s->name + (s->att.valid() ? "  [attached]" : s->frozen ? "  [frozen]" : "");
            if (util::now() < g_rotShowUntil) {  // just turned: how it stands (pitch / roll / yaw, as the Selected page)
                const Vector3 d = s->att.valid() ? s->attRot : rotDeg(s->e);
                t += util::fmt("   %.0f\xC2\xB0 / %.0f\xC2\xB0 / %.0f\xC2\xB0", wrapDeg(d.x), wrapDeg(d.y), wrapDeg(d.z));
            }
            label(t, lx, ly, c);
        }
    }
    if (g_hover.valid() && !(s && g_hover == s->e)) {
        const uint32_t c = g_hoverVeh ? 0x6FB7FFFF : 0xFFFFFFFF;
        if (box(g_hover, c, &lx, &ly)) label(nameOf(game::modelOf(g_hover)) + util::fmt("  %.0f m", len(sub(game::coords(g_hover), g_cam.pos))), lx, ly, c);
    }
    if (menuOpen) return;
    if (g_br.open) {
        drawBrowser();
        return;
    }
    drawBrowseHint();
    if (g_showPanel) drawPanel(s && exists(s->e) ? s : nullptr);
}

// ============================================================================================
//  pages
// ============================================================================================
int g_mainM = -1, g_spawnM = -1, g_groupM = -1, g_catM = -1, g_editM = -1, g_attachM = -1, g_dbM = -1, g_controlsM = -1;
int g_group = 0, g_cat = 0;
const char* const kGroupNames[3] = {"Objects", "Vehicles", "Peds"};
// The edit pages' rows show these; tick() keeps them in step with the selection.
struct EditVals {
    float pos[3] = {}, rot[3] = {}, off[3] = {}, offRot[3] = {};
    bool frozen = true, collision = true, visible = true, attCollision = true, solid = true;
    int alpha = 255;
} g_ed;
Entity g_pagesFor;

void syncEdit() {
    Rec* r = sel();
    if (!r || !exists(r->e)) return;
    const Vector3 p = game::coords(r->e), d = rotDeg(r->e);
    g_ed.pos[0] = p.x; g_ed.pos[1] = p.y; g_ed.pos[2] = p.z;
    g_ed.rot[0] = d.x; g_ed.rot[1] = d.y; g_ed.rot[2] = d.z;
    g_ed.off[0] = r->attOff.x; g_ed.off[1] = r->attOff.y; g_ed.off[2] = r->attOff.z;
    g_ed.offRot[0] = r->attRot.x; g_ed.offRot[1] = r->attRot.y; g_ed.offRot[2] = r->attRot.z;
    g_ed.frozen = r->frozen;
    g_ed.collision = r->collision;
    g_ed.visible = r->visible;
    g_ed.alpha = r->alpha;
    g_ed.attCollision = r->attCollision;
    g_ed.solid = r->solid;
}
void applyPos() {
    Rec* r = sel();
    if (!r || r->att.valid()) return;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(r->e, vec(g_ed.pos[0], g_ed.pos[1], g_ed.pos[2]), FALSE, FALSE, FALSE, -1.0f);
}
void applyRot() {
    Rec* r = sel();
    if (!r || r->att.valid()) return;
    g_turning = {};
    setRotDeg(r->e, vec(g_ed.rot[0], g_ed.rot[1], g_ed.rot[2]));
}
void applyOffset() {
    Rec* r = sel();
    if (!r || !r->att.valid()) return;
    r->attOff = vec(g_ed.off[0], g_ed.off[1], g_ed.off[2]);
    r->attRot = vec(wrapDeg(g_ed.offRot[0]), wrapDeg(g_ed.offRot[1]), wrapDeg(g_ed.offRot[2]));
    applyAttach(*r);
}

void buildEdit(ui::Menu& m) {
    Rec* r = sel();
    g_pagesFor = r ? r->e : Entity{};
    if (!r) {
        m.info("Nothing selected", "Turn on Spooner Mode and left-click an object, vehicle or ped, or pick one in Spooner Objects.");
        return;
    }
    syncEdit();
    const bool v = isVeh(r->e), pd = isPedE(r->e);
    m.info(v ? "Vehicle" : pd ? "Ped" : "Object",
           util::fmt("Model 0x%016llX. %s", (unsigned long long)r->key,
                     r->spawned ? i18n::tr("Spawned by the Spooner.").c_str()
                     : v        ? i18n::tr("A vehicle the Spooner took over (traffic, yours, or another mod's).").c_str()
                     : pd       ? i18n::tr("A ped the Spooner took over (from the street or another mod).").c_str()
                                : i18n::tr("A prop the Spooner took over (from the map or another mod).").c_str()),
           [] { Rec* s = sel(); return s ? s->name : i18n::tr("nothing"); });
    if (r->att.valid()) {
        m.link("Attached: move it on Attach to Vehicle", g_attachM, "Its offset from the vehicle is set there.");
    } else {
        const char* const ax[3] = {"X", "Y", "Z"};
        for (int i = 0; i < 3; ++i)
            m.real(ax[i], &g_ed.pos[i], -100000.f, 100000.f, moveStep(), "%.2f", "Position in the world, in metres. The step is Move Step on the Spooner page.", applyPos);
        const char* const rn[3] = {"Pitch", "Roll", "Yaw"};
        for (int i = 0; i < 3; ++i)
            m.real(rn[i], &g_ed.rot[i], -180.f, 180.f, turnStep(), "%.1f\xC2\xB0", "Rotation in degrees. The step is Turn Step on the Spooner page.", applyRot);
    }
    m.toggle("Frozen", &g_ed.frozen, i18n::tr("On: it stays exactly where it is. Off: physics, it can fall or be pushed. Key: ") + keyOf(aFreeze) + ".", [] {
        if (Rec* s = sel()) setSpoonerFrozen(*s, g_ed.frozen);
    });
    m.toggle("Collision", &g_ed.collision, "Off: you and cars pass through it.", [] {
        if (Rec* s = sel()) {
            s->collision = g_ed.collision;
            ENTITY::SET_ENTITY_COLLISION(s->e, s->collision ? TRUE : FALSE, s->collision ? TRUE : FALSE, FALSE);
        }
    });
    m.toggle("Visible", &g_ed.visible, "Off: invisible (it still collides unless Collision is off).", [] {
        if (Rec* s = sel()) {
            s->visible = g_ed.visible;
            ENTITY::SET_ENTITY_VISIBLE(s->e, s->visible ? TRUE : FALSE);
        }
    });
    m.integer("Opacity", &g_ed.alpha, 0, 255, 15, "%d", "255 is solid.", [] {
        if (Rec* s = sel()) {
            s->alpha = g_ed.alpha;
            if (s->alpha >= 255) ENTITY::RESET_ENTITY_ALPHA(s->e);
            else ENTITY::SET_ENTITY_ALPHA(s->e, s->alpha, FALSE);
        }
    });
    m.action("Place on Ground", i18n::tr("Settle it on the ground under it. Key: ") + keyOf(aGround) + ".", groundSel);
    m.action("Level", i18n::tr("Pitch and roll back to 0, keeping the way it faces. Key: ") + keyOf(aLevel) + ".", levelSel);
    m.action("Duplicate", i18n::tr("A copy in the same place, selected (drag it away). Key: ") + keyOf(aCopy) + ".", [] { if (Rec* s = needSel()) duplicate(*s); });
    m.action("Delete", i18n::tr("Remove it from the world. Key: ") + keyOf(aDelete) + ".", deleteSel);
    m.action("Deselect", "Right click does the same in Spooner Mode.", [] { select(Entity{}); });
    m.link("Attach to Vehicle", g_attachM, "Attach it to a car or truck, and move it there.");
}

void buildAttach(ui::Menu& m) {
    Rec* r = sel();
    if (r) syncEdit();
    m.info("Selected", "What to attach.", [] { Rec* s = sel(); return s ? s->name : i18n::tr("nothing"); });
    m.info("Attached To", "", [] { Rec* s = sel(); return s && s->att.valid() ? nameOf(game::modelOf(s->att)) : i18n::tr("nothing"); });
    m.info("Last Pointed Vehicle", "The last vehicle under the crosshair in Spooner Mode.",
           [] { return exists(g_lastVeh) ? nameOf(game::modelOf(g_lastVeh)) : i18n::tr("none yet"); });
    if (!r) return;
    m.action("Attach to Last Pointed Vehicle",
             i18n::tr("Keeps it where it is now, relative to the vehicle. In Spooner Mode: point at the vehicle and press ") + keyOf(aAttach) + ".",
             [] { if (Rec* s = needSel()) attach(*s, g_lastVeh); });
    m.action("Attach to My Vehicle", "The vehicle you're in.", [] {
        if (Rec* s = needSel()) {
            const Vehicle v = game::vehicle();
            if (!exists(v)) return util::notify("You're not in a vehicle");
            attach(*s, v);
        }
    });
    if (!r->att.valid()) return;
    m.action("Detach", "Leave it where it is. Key: " + keyOf(aAttach) + ".", [] { if (Rec* s = needSel()) detach(*s); });
    m.toggle("Collision While Attached", &g_ed.attCollision, "Off: nothing bumps into it.", [] {
        if (Rec* s = sel()) {
            s->attCollision = g_ed.attCollision;
            if (s->att.valid()) applyAttach(*s);
        }
    });
    m.toggle("Solid", &g_ed.solid,
             "On: other vehicles hit it. Off: the game's own attach, perfectly smooth, but other vehicles pass "
             "through it.",
             [] {
                 Rec* s = sel();
                 if (!s || g_ed.solid == s->solid) return;
                 if (s->att.valid() && ENTITY::IS_ENTITY_ATTACHED(s->e)) ENTITY::DETACH_ENTITY(s->e, FALSE, FALSE);
                 s->solid = g_ed.solid;
                 if (s->att.valid()) applyAttach(*s);
             });
    const char* const on[3] = {"Offset X (right)", "Offset Y (forward)", "Offset Z (up)"};
    for (int i = 0; i < 3; ++i)
        m.real(on[i], &g_ed.off[i], -30.f, 30.f, moveStep(), "%.2f", "Metres from the vehicle's centre. The step is Move Step.", applyOffset);
    const char* const rn[3] = {"Pitch", "Roll", "Yaw"};
    for (int i = 0; i < 3; ++i)
        m.real(rn[i], &g_ed.offRot[i], -180.f, 180.f, turnStep(), "%.1f\xC2\xB0", "Degrees, relative to the vehicle. The step is Turn Step.", applyOffset);
}

void buildDb(ui::Menu& m) {
    prune();
    g_dbDirty = false;
    m.action("Delete All Spawned", "Remove everything the Spooner spawned. What it took over from the map or traffic stays.", deleteAllSpawned);
    m.action("Forget Taken Over", "Stop tracking things you moved but didn't spawn. They stay where you put them "
                                  "until the area reloads.", [] {
        for (Rec& r : g_db)
            if (!r.spawned) ENTITY::SET_ENTITY_AS_MISSION_ENTITY(r.e, FALSE, TRUE);
        g_db.erase(std::remove_if(g_db.begin(), g_db.end(), [](const Rec& r) { return !r.spawned; }), g_db.end());
        if (!find(g_selE)) select(Entity{});
        ui::refresh();
    });
    m.info(util::fmt("%zu in the list", g_db.size()), "");
    int shown = 0;
    for (const Rec& r : g_db) {
        if (++shown > 300) break;
        const Vector3 p = game::coords(r.e);
        const bool v = isVeh(r.e), pd = isPedE(r.e);
        const int id = r.id;
        m.action(v ? r.name + i18n::tr("  (vehicle)") : pd ? r.name + i18n::tr("  (ped)") : r.name,
                 util::fmt("%s at %.1f, %.1f, %.1f. Select it.",
                           i18n::tr(r.spawned ? "Spawned" : (v || pd) ? "Taken over" : "Map prop").c_str(), p.x, p.y, p.z),
                 [id] {
                     for (const Rec& x : g_db)
                         if (x.id == id) {
                             select(x.e);
                             util::notify("Selected %s", x.name.c_str());
                         }
                 });
    }
}

void buildControls(ui::Menu& m) {
    m.info("Spooner Mode On / Off", "A hotkey: change it in Settings > Hotkeys.", [] { return modeKey(); });
    m.info("Mouse", "Fixed: left click selects (hold to drag), right click deselects, the wheel does Nearer / Farther.",
           [] { return i18n::tr("left, right, wheel"); });
    // 0.12.0: the pad's buttons are fixed (every pad Kerosene reads; the game gets none of it in Spooner Mode)
    m.info("Pad: Fly and Look", "Left stick flies, right stick looks, triggers go down and up, left stick click "
           "toggles fast mode.",
           [] { return i18n::tr("sticks, triggers"); });
    m.info("Pad: Select and Rotate", "A selects (hold to drag), B deselects. LB / RB turn it; hold LB or RB with the "
           "right stick to turn, tip or roll it. D-pad up / down: nearer or farther.", [] { return ui::padButtonName(kPadA) + ", " + ui::padButtonName(kPadLB) + " / " + ui::padButtonName(kPadRB); });
    m.info("Pad: Actions", "X drops to the ground, Start freezes, right stick click levels, d-pad left copies, d-pad "
           "right attaches, View deletes (twice), Y opens the browser.",
           [] { return ui::padButtonName(kPadY) + " " + i18n::tr("objects"); });
    const char* group = "";
    for (int i = 0; i < aCount; ++i) {
        if (strcmp(group, kBinds[i].group) != 0) {
            group = kBinds[i].group;
            m.info(std::string("---- ") + i18n::tr(group) + " ----", "");  // 0.12.1: the group's name translated
        }
        m.list(kBinds[i].label, &g_bindIdx[i], g_keyOptNames, kBinds[i].desc, [i] {
            g_actWas[i] = true;  // a key held while rebinding doesn't fire it
            savePrefs();
        }).keyNames();  // 0.12.1: "Down", "Delete" and the rest as on the key, not translated as words
    }
    m.action("Reset to Defaults", "WASD, Space / E / Q, G F R C V T Delete, Tab and the rest, as they came.", [] {
        resetBinds();
        savePrefs();
        util::notify("Spooner controls back to their defaults");
        ui::refresh();
    });
}

void buildSpawn(ui::Menu& m) {
    loadLists();  // on every visit: Reload Data Files and the Vehicle / Ped checks show up here
    m.action("Spawn by Model Name", "Type a model's internal name, or a 64-bit key (0x...).", [] {
        ui::textInput("Model name or 0x key:", "", [](const std::string& s) {
            const std::string t = util::trim(s);
            if (!t.empty()) spawnModel(keyFrom(t), t);
        });
    });
    m.action("Spawn Last Again", util::fmt(i18n::tr("The last model you spawned. In Spooner Mode: %s.").c_str(), keyOf(aAgain).c_str()),
             spawnAgain);
    for (int g = 0; g < 3; ++g)
        m.link(util::fmt("%s (%zu)", i18n::tr(kGroupNames[g]).c_str(), groupSize(g)), g_groupM,
               g == 0 ? "Props from objects.txt, by category. Spawn by Model Name takes any object not listed here." :g == 1 ? "Every vehicle in Aerosine's list." : "Every ped in Aerosine's list.",
               [g] { g_group = g; })
            .saveAs(kGroupNames[g]);  // known by its English name (Remember Options, Key Bindings), shown translated
}

// A category's name in the menu's language (0.12.1): the game's category names (name.category.*, as the Vehicle and Ped
// Spawners show them), else Kerosene's own text; an animal's path (Animals/Mammals/Land) part by part. It was shown in
// English in every language.
std::string catName(const std::string& c) {
    auto one = [](const std::string& s) { return i18n::name("category", s, i18n::tr(s)); };
    if (c.find('/') == std::string::npos) return one(c);
    std::string out;
    for (const std::string& part : util::split(c, '/')) out += (out.empty() ? "" : "/") + one(part);
    return out;
}

void buildGroup(ui::Menu& m) {
    m.title = kGroupNames[g_group];
    const std::vector<Cat>& cats = g_groups[g_group];
    if (cats.empty()) m.info(g_group == 0 ? "objects.txt is missing or empty" : "Nothing in the list", "");
    else if (g_group == 0)
        m.info("Not every object in the game",
               "GTA VI's model name lists are scrambled, so objects.txt holds the ~4,800 names read in game. Spawn "
               "by Model Name takes any other; you can add lines to objects.txt.");
    for (size_t c = 0; c < cats.size(); ++c)
        m.link(util::fmt("%s (%zu)", catName(cats[c].name).c_str(), cats[c].items.size()), g_catM, "Pick one to spawn it.", [c] { g_cat = int(c); })
            .saveAs(cats[c].name);
}

void buildCat(ui::Menu& m) {
    const std::vector<Cat>& cats = g_groups[g_group];
    if (g_cat < 0 || size_t(g_cat) >= cats.size()) return;
    m.title = catName(cats[size_t(g_cat)].name);
    for (const Item& it : cats[size_t(g_cat)].items) {
        const uint64_t key = it.key;
        const std::string name = it.name;
        m.action(name, util::fmt("0x%016llX. Spawns at the crosshair in Spooner Mode, else in front of you.", (unsigned long long)key),
                 [key, name] { spawnModel(key, name); })
            .thing("spooner", util::fmt("%016llX", (unsigned long long)key));  // 0.14.2 (#151): its picture card only
    }
}

std::string status() {
    Rec* r = sel();
    std::string s = i18n::tr(g_on ? "on" : "off");
    if (r) s += util::fmt(", selected: %s", r->name.c_str());
    return s;
}
}  // namespace

// ============================================================================================
//  public
// ============================================================================================
bool active() { return g_on; }

void off() {
    if (g_on) leave();
    g_want = false;
}

void shutdown() { mouse::detach(); }

void recoverAfterReload() {
    util::Ini ini;
    if (!ini.load(util::dataDir() + kStateFile) || ini.geti("spooner_active", 0) == 0) return;
    // Kerosene was unloaded (hot reload or crash) in Spooner Mode: give the player back the normal camera.
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    STREAMING::CLEAR_FOCUS();
    const Ped p = game::me();
    if (exists(p)) ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
    saveState(false);
    util::log("spooner: recovered the camera after an unload in Spooner Mode");
}

int buildMenu() {
    loadPrefs();
    loadLists();
    g_mainM = ui::create("Spooner");
    ui::get(g_mainM).newIn = "0.12.0";  // NEW on the Spooner link until it's opened
    g_controlsM = ui::create("Controls");
    g_spawnM = ui::create("Spawn");
    g_groupM = ui::create("Objects");
    g_catM = ui::create("Category");
    g_editM = ui::create("Selected");
    g_attachM = ui::create("Attach to Vehicle");
    g_dbM = ui::create("Spooner Objects");
    ui::get(g_controlsM).rebuild = buildControls;
    ui::get(g_spawnM).rebuild = buildSpawn;
    ui::get(g_groupM).rebuild = buildGroup;
    ui::get(g_catM).rebuild = buildCat;
    ui::get(g_editM).rebuild = buildEdit;
    ui::get(g_attachM).rebuild = buildAttach;
    ui::get(g_dbM).rebuild = buildDb;
    // 0.12.0: not Remember Options' to bring back. The Spooner keeps its own settings in settings.ini, Spooner Mode must
    // never switch itself on at a game start, and the Selected and Attach pages are about a thing that's gone by then.
    for (int id : {g_mainM, g_controlsM, g_spawnM, g_groupM, g_catM, g_editM, g_attachM, g_dbM}) ui::get(id).remember = false;

    static const std::vector<std::string> kMoveNames = {"0.01 m", "0.05 m", "0.1 m", "0.25 m", "0.5 m", "1 m", "5 m"};
    static const std::vector<std::string> kTurnNames = {"1\xC2\xB0", "5\xC2\xB0", "15\xC2\xB0", "45\xC2\xB0", "90\xC2\xB0"};
    ui::get(g_mainM)
        .toggle("Spooner Mode", &g_want,
                "A free camera with a crosshair. WASD fly, Space / Q up and down. Left click selects (hold to drag), "
                "the wheel moves it nearer or farther, right click deselects.",
                [] { if (g_want) ui::close(); })  // turned on here: close the menu so the camera, mouse and keys are the Spooner's at once
        .info("Status", "Spooner Mode's hotkey is in brackets.", [] { return status() + " (" + modeKey() + ")"; })
        .link("Controls", g_controlsM, "Every key Spooner Mode uses.");
    settingsm::hotkeyRow(ui::get(g_mainM), ui::Hotkey::Spooner, "Spooner Mode Hotkey");
    ui::get(g_mainM)
        .link("Spawn", g_spawnM, "Objects (objects.txt), vehicles and peds, at the crosshair.")
        .link("Selected", g_editM, "Exact position and rotation, freeze, collision, visibility, copy, delete.")
        .link("Attach to Vehicle", g_attachM, "Attach the selection to a vehicle and move it there.")
        .link("Spooner Objects", g_dbM, "Everything the Spooner spawned or took over.")
        .info("---- Settings ----", "")
        .real("Flight Speed", &g_speed, 0.05f, 20.f, 0.05f, "%.2fx", "10 m/s times this. The wheel changes it in Spooner Mode when nothing is held.", savePrefs)
        .real("Camera FOV", &g_fov, 20.f, 110.f, 5.f, "%.0f", "The Spooner camera's field of view.", savePrefs);
    camfeel::rows(ui::get(g_mainM));
    ui::get(g_mainM)
        .list("Move Step", &g_moveIdx, kMoveNames, "The step of the X / Y / Z and offset rows.", savePrefs)
        .list("Turn Step", &g_turnIdx, kTurnNames, "Degrees per wheel click when turning, and the step of the rotation rows.", savePrefs)
        .toggle("Controls Panel", &g_showPanel, "Spooner Mode's short key guide in the bottom right corner, for what you can "
                "do right now. Off: only the object browser hint. Hide HUD (H, see Controls) hides everything for a clean view.", savePrefs)
        .markNew("0.14.1")
        .toggle("Freeze When Placed", &g_freezePlaced, "New objects, and props you pick up, stay frozen where you leave them.", savePrefs)
        .toggle("Freeze Vehicles & Peds When Placed", &g_freezeVehicles,
                "On: spawned or moved vehicles and peds stay frozen where you leave them. Off: they roll, fall or "
                "walk off once you let go.", savePrefs)
        .toggle("Spawn on Ground", &g_spawnGround, "Settle new ones on the ground: objects flat, vehicles on their wheels, peds on their feet.", savePrefs)
        .toggle("Attach Solid", &g_solidDefault,
                "How things attach to vehicles. On: other vehicles hit them. Off: the game's smooth attach, but "
                "vehicles pass through. Each attachment can be changed on its own page.", savePrefs)
        .list("Solid Style", &g_solidStyle, {"Fixed", "Moving"},
              "Fixed: immovable, though cars sink in slightly before bouncing. Moving: carries the vehicle's speed "
              "so hits feel right, but light props may jiggle.",
              [] {
                  savePrefs();
                  for (Rec& x : g_db)
                      if (solidTo(x) && exists(x.e) && exists(x.att)) applyAttach(x);
              })
        .action("Delete All Spawned", "Remove everything the Spooner spawned.", deleteAllSpawned);
    return g_mainM;
}

void tick(double now, float dt) {
    g_keysOff = ui::textInputActive() || ui::capturingKey();
    if (ui::keyPressed(ui::hotkey(ui::Hotkey::Spooner)) && !g_keysOff) g_want = !g_want;

    // The pages follow the selection while they're open.
    if (ui::isOpen()) {
        const int cur = ui::currentMenu();
        Rec* r = sel();
        const Entity forE = r ? r->e : Entity{};
        if ((cur == g_editM || cur == g_attachM) && (g_pagesDirty || forE != g_pagesFor)) {
            g_pagesDirty = false;
            ui::refresh();
        } else if (cur == g_dbM && g_dbDirty) {
            ui::refresh();
        }
    }
    static double nextPrune = 0;
    if (now >= nextPrune) {
        nextPrune = now + 0.25;
        prune();
    }
    syncEdit();
    for (Rec& r : g_db) if (r.releaseFrames) checkRelease(r);
    followSolid(std::clamp(dt, 0.f, 0.1f));

    // On and off. The Detached Freecam and Noclip move the same camera and player: one at a time.
    if (g_on && (!g_want || freecam::active() || noclip::active())) {
        leave();
        return;
    }
    if (g_want && !g_on) {
        if (freecam::active() || freecam::ghostOn()) {
            freecam::ghost(false);
            freecam::setActive(false);  // it stops in its own tick; Spooner Mode starts the frame after
            return;
        }
        if (noclip::active()) noclip::off();
        if (!enter()) g_want = false;
        return;
    }
    if (!g_on) return;

    const Ped p = game::me();
    if (!exists(p)) { leave(); return; }
    const bool menuOpen = ui::isOpen();
    // WASD and the rest are Spooner Mode's while the menu is closed, and the menu's while it's open: never the game's
    // (0.12.0: with the menu open WASD reached the game and the frozen character walked on the spot).
    pads::block(VH_BLOCK_KEYBOARD);
    // 0.12.0: the pad is Spooner Mode's too: the game gets no buttons and no sticks, so you don't walk on the spot, and
    // the right stick turns the Spooner camera itself (where the game's reading can't be reached it still turns the
    // game's camera, which the Spooner follows, as it does the mouse).
    pads::keepCameraPad(true);
    g_ownRight = pads::cameraPadKept();
    readPad();
    if (menuOpen) g_padSwallow |= g_pad.btn;  // the menu's A, B and d-pad do nothing here when it closes
    // Clicks reach the game as well (larp polls the buttons): no shooting in Spooner Mode.
    PLAYER::DISABLE_PLAYER_FIRING(static_cast<Any>(game::player()), TRUE);
    mouse::take(!menuOpen && mouse::gameFocused());  // the wheel and clicks are ours, not the game's
    mouse::logNote();
    ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
    if (!g_cam.verified && now >= g_cam.verifyAt) {
        const Vector3 rc = CAM::GET_FINAL_RENDERED_CAM_COORD();
        if (CAM::IS_CAM_RENDERING(g_cam.h) || len(sub(rc, g_cam.pos)) < 2.f) {
            g_cam.verified = true;
        } else {
            leave();
            util::notify("Spooner: the camera didn't show. Use Creator & Freecam > Detached Freecam once (it finds a camera that works), then try again.");
            return;
        }
    }
    const float fdt = g_rig.step(dt);  // 0.15.0: even steps
    {
        const Vector3 rc = CAM::GET_FINAL_RENDERED_CAM_COORD();
        g_rig.shown.seen(rc.x, rc.y, rc.z);
    }
    look(menuOpen, fdt);
    padRotate(fdt);
    fly(menuOpen, fdt);
    applyCam();
    g_rig.shown.set(g_cam.pos.x, g_cam.pos.y, g_cam.pos.z);
    STREAMING::SET_FOCUS_POS_AND_VEL(g_cam.pos, vec(0, 0, 0));  // stream the world around the camera
    ray();
    if (!menuOpen) browserInput(now);
    mouseFrame(now);
    keys(menuOpen, now);
    turnFrame(fdt, 0.05f);
    updateGrab(fdt);
}

bool browserShown() { return g_on && g_br.open && !ui::isOpen(); }
bool hudHidden() { return g_on && g_hudOff; }
// Spooner Mode's Delete deletes, and no hotkey on the same key runs with it (0.15.5; the idea: molotovah's #625).
bool ownsKey(int vk) { return vk && g_on && !ui::isOpen() && (vk == vkOf(aDelete) || (g_br.open && vk == VK_DELETE)); }
bool mouseTurn(bool on, bool sticksKept, float gameTurned, float fov, float* yaw, float* pitch) {
    if (on) return turnByMouse(true, sticksKept, gameTurned, fov, yaw, pitch);
    return mouse::turn(nullptr, false, false, 0.f, yaw, pitch);
}
const char* mouseSource() { return mouse::g_sourceName; }

void drawHud() {
    if (!g_on || ui::hidden()) return;
    draw(ui::isOpen());
}

}  // namespace spooner
