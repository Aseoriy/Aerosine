// Messages going round between Kerosene's window procedure and an overlay's (src/window_chain.h, #385).
//   cl /std:c++17 /EHsc /W4 /WX tests\window_chain_test.cpp user32.lib
//   g++ -std=c++17 -Wall -Wextra -Werror tests/window_chain_test.cpp   (the first part only)
#include "../src/window_chain.h"
#include <cstdio>

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) {
    ok ? ++g_pass : ++g_fail;
    if (!ok) printf("FAILED: %s\n", what);
}

#ifdef _WIN32
#pragma comment(lib, "user32.lib")
static int g_game = 0, g_overlayGot = 0;
static bool g_again = false;
static LRESULT CALLBACK gameProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_APP) ++g_game;
    if (m == WM_APP + 1 && g_again) {  // a window that sends itself the message it's handling, once
        g_again = false;
        SendMessageW(h, m, w, l);
        ++g_game;
    }
    return m == WM_APP ? 77 : DefWindowProcW(h, m, w, l);
}
// Kerosene's forwarders, as ui.cpp's and the Spooner's
struct Fwd { uint64_t orig = 0, top = 0; };
static Fwd g_keys, g_mouse;
static LRESULT CALLBACK keysProc(HWND h, UINT m, WPARAM w, LPARAM l) { return winchain::pass(g_keys.orig, g_keys.top, h, m, w, l); }
static LRESULT CALLBACK mouseProc(HWND h, UINT m, WPARAM w, LPARAM l) { return winchain::pass(g_mouse.orig, g_mouse.top, h, m, w, l); }
static void put(HWND h, Fwd& f, WNDPROC p) {
    f = Fwd{};
    f.orig = uint64_t(GetWindowLongPtrW(h, GWLP_WNDPROC));
    SetWindowLongPtrW(h, GWLP_WNDPROC, LONG_PTR(p));
}
// An overlay as they're commonly written: taken off only if it's still in front, put on again whatever is there now
static WNDPROC g_overlayOrig = nullptr;
static LRESULT CALLBACK overlayProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_APP) ++g_overlayGot;
    return g_overlayOrig ? CallWindowProcW(g_overlayOrig, h, m, w, l) : DefWindowProcW(h, m, w, l);
}
static void overlayOn(HWND h) { g_overlayOrig = WNDPROC(SetWindowLongPtrW(h, GWLP_WNDPROC, LONG_PTR(&overlayProc))); }
static void overlayOff(HWND h) {
    if (WNDPROC(GetWindowLongPtrW(h, GWLP_WNDPROC)) == &overlayProc) SetWindowLongPtrW(h, GWLP_WNDPROC, LONG_PTR(g_overlayOrig));
    g_overlayOrig = nullptr;
}
static HWND window() {
    static ATOM cls = 0;
    if (!cls) {
        WNDCLASSW c{};
        c.lpfnWndProc = gameProc;
        c.hInstance = GetModuleHandleW(nullptr);
        c.lpszClassName = L"KeroseneChainTest";
        cls = RegisterClassW(&c);
    }
    return CreateWindowW(L"KeroseneChainTest", L"", WS_OVERLAPPEDWINDOW, 0, 0, 90, 90, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
}
static LRESULT send(HWND h) {
    g_game = g_overlayGot = 0;
    winchain::g_circleWith = 0;
    return SendMessageW(h, WM_APP, 1, 2);
}
static void windows() {
    HWND h = window();
    check(h != nullptr, "a window to test with");
    put(h, g_keys, keysProc);
    check(send(h) == 77 && g_game == 1 && !winchain::g_circleWith, "Kerosene alone: the game gets the message once");
    g_again = true, g_game = 0;
    SendMessageW(h, WM_APP + 1, 0, 0);
    check(g_game == 1 && !winchain::g_circleWith, "a window sending itself the same message isn't a circle");
    DestroyWindow(h);

    h = window();
    overlayOn(h);
    put(h, g_keys, keysProc);
    check(send(h) == 77 && g_game == 1 && g_overlayGot == 1 && !winchain::g_circleWith, "an overlay behind Kerosene gets it too");
    overlayOff(h), overlayOn(h);  // #385: before the fix this ran out of stack
    check(send(h) == 77 && g_game == 1, "the overlay off and on again: the game gets the message once, and its answer comes back");
    check(winchain::g_circleWith == uint64_t(&overlayProc), "the circle is noticed, with whose procedure closed it");
    check(send(h) == 77 && g_game == 1 && g_overlayGot == 1 && !winchain::g_circleWith, "from then on: the overlay and the game once each");
    overlayOff(h), overlayOn(h);
    check(send(h) == 77 && g_game == 1 && !winchain::g_circleWith, "the overlay off and on once more: no circle left to make");
    DestroyWindow(h);

    h = window();
    overlayOn(h);
    put(h, g_keys, keysProc);
    put(h, g_mouse, mouseProc);
    overlayOff(h), overlayOn(h);
    check(send(h) == 77 && g_game == 1, "with the Spooner's in front as well");
    check(send(h) == 77 && g_game == 1 && g_overlayGot == 1 && !winchain::g_circleWith, "and once each after that");
    DestroyWindow(h);
}
#endif

int main() {
    using namespace winchain;
    const Frame a = enter(nullptr, 0x100, 65, 1);
    check(a.run == 1 && !circle(a), "a message on its own");
    const Frame b = enter(&a, 0x100, 65, 1);
    check(b.run == 2 && !circle(b), "the same one inside it: not a circle yet");
    const Frame c = enter(&b, 0x101, 65, 1);
    check(c.run == 1, "another message starts over");
    check(enter(&b, 0x100, 66, 1).run == 1 && enter(&b, 0x100, 65, 2).run == 1, "the same message about another key is another message");
    Frame f[kCircle];
    for (int i = 0; i < kCircle; ++i) f[i] = enter(i ? &f[i - 1] : nullptr, 0x20, 5, 6);
    check(!circle(f[kCircle - 2]) && circle(f[kCircle - 1]), "a circle at the eighth");
#ifdef _WIN32
    windows();
#endif
    printf("window_chain_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
