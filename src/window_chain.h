// 0.15.0 (#385): Kerosene's procedures in front of the game's window (ui.cpp's for the keys, the Spooner's for the mouse)
// hand every message on to the one they were put in front of. An overlay that was there first, takes its own procedure
// off and puts it on again keeps Kerosene's as the one behind it, while Kerosene still hands on to the overlay's: every
// message then goes round between the two until the stack runs out (0xC00000FD, the game closes). pass() notices the
// same message coming back inside itself and hands on to the game's own procedure from then on.
// Tested by tests/window_chain_test.cpp.
#pragma once
#include <cstdint>

namespace winchain {
// One message being handed on; the one it's inside of is `outer`.
struct Frame {
    uint32_t msg;
    uint64_t wp, lp;
    const Frame* outer;
    int run;  // how many times in a row this same message has come in, each inside the last
};
inline Frame enter(const Frame* outer, uint32_t msg, uint64_t wp, uint64_t lp) {
    const bool same = outer && outer->msg == msg && outer->wp == wp && outer->lp == lp;
    return {msg, wp, lp, outer, same ? outer->run + 1 : 1};
}
// A window may send itself the message it's handling once or twice; nothing but a circle does it this often.
constexpr int kCircle = 8;
inline bool circle(const Frame& f) { return f.run >= kCircle; }
}  // namespace winchain

#ifdef _WIN32
#include <windows.h>
#include <atomic>

namespace winchain {
// The procedure that closed the last circle, for the log (written on the window's thread, logged on the script's).
inline std::atomic<uint64_t> g_circleWith{0};

// Hands a message on to ORIG. TOP: this forwarder's innermost message (0 when none); both are only used on the
// window's own thread.
inline LRESULT pass(uint64_t& orig, uint64_t& top, HWND h, UINT m, WPARAM wp, LPARAM lp) {
    const Frame f = enter(reinterpret_cast<const Frame*>(top), m, uint64_t(wp), uint64_t(lp));
    if (circle(f)) {
        g_circleWith = orig;
        orig = static_cast<uint64_t>(GetClassLongPtrW(h, GCLP_WNDPROC));  // the one the game made the window with
    }
    if (!orig) return DefWindowProcW(h, m, wp, lp);
    top = reinterpret_cast<uint64_t>(&f);
    const LRESULT r = CallWindowProcW(reinterpret_cast<WNDPROC>(orig), h, m, wp, lp);
    top = reinterpret_cast<uint64_t>(f.outer);
    return r;
}
}  // namespace winchain
#endif
