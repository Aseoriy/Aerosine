// ViceHook 0.3.5 retains its last list when the pause screen stops the
// script thread before it can publish an empty frame. Clip only this panel
// during such a stall. No input, game natives or drawing on the worker.
#include "kerosene.h"
#include "drivetrain_visibility.h"
#include <atomic>
#include <cmath>
namespace drive::panel {
#if defined(_WIN32)
namespace {
struct Frame {
    uint64_t at;
    float x, y, w, h;
};
Frame latest{};
SRWLOCK lock = SRWLOCK_INIT;
std::atomic<bool> running{false};
Frame readFrame() {
    AcquireSRWLockShared(&lock);
    const auto copy = latest;
    ReleaseSRWLockShared(&lock);
    return copy;
}
bool overlay(HWND window) {
    DWORD pid = 0;
    wchar_t cls[40]{};
    return window && GetWindowThreadProcessId(window, &pid) && pid == GetCurrentProcessId() &&
           GetClassNameW(window, cls, 40) && wcscmp(cls, L"ViceHookOverlay") == 0;
}
struct Clip {
    HWND window = nullptr;
    HRGN expected = nullptr;
    bool apply(HWND w, const Frame& frame) {
        RECT r{};
        if (!overlay(w) || !GetClientRect(w, &r) || r.right < 64 || r.bottom < 64) return false;
        HRGN whole = CreateRectRgn(0, 0, r.right, r.bottom);
        HRGN hole = CreateRectRgn(int(std::floor(frame.x * r.right)) - 2, int(std::floor(frame.y * r.bottom)) - 2,
                                  int(std::ceil((frame.x + frame.w) * r.right)) + 2,
                                  int(std::ceil((frame.y + frame.h) * r.bottom)) + 2);
        HRGN copy = CreateRectRgn(0, 0, 0, 0);
        // Leave any existing custom region untouched. Windows takes ownership
        // of whole only if SetWindowRgn succeeds.
        if (whole && hole && copy && GetWindowRgn(w, copy) == ERROR &&
            CombineRgn(whole, whole, hole, RGN_DIFF) == COMPLEXREGION &&
            CombineRgn(copy, whole, nullptr, RGN_COPY) != ERROR && SetWindowRgn(w, whole, TRUE)) {
            expected = copy;
            window = w;
        } else {
            if (whole) DeleteObject(whole);
            if (copy) DeleteObject(copy);
        }
        if (hole) DeleteObject(hole);
        return expected != nullptr;
    }
    void restore() {
        if (!expected) return;
        HRGN current = CreateRectRgn(0, 0, 0, 0);
        if (current && overlay(window) && GetWindowRgn(window, current) != ERROR && EqualRgn(current, expected))
            SetWindowRgn(window, nullptr, TRUE);
        if (current) DeleteObject(current);
        DeleteObject(expected);
        expected = nullptr;
        window = nullptr;
    }
};
HWND findOverlay() {
    HWND w = nullptr;
    while ((w = FindWindowExW(nullptr, w, L"ViceHookOverlay", nullptr)) != nullptr)
        if (overlay(w) && IsWindowVisible(w)) return w;
    return nullptr;
}
DWORD WINAPI watch(void* module) {
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    Clip clip;
    uint64_t attempted = 0, idleSince = 0;
    while (!instance::otherCopyOwns()) {
        const auto frame = readFrame();
        const auto now = GetTickCount64();
        if (clip.expected && frame.at != attempted) clip.restore();
        if (!frame.at) {
            if (!idleSince) idleSince = now;
            if (now - idleSince > 1500) break;
        } else {
            idleSince = 0;
            if (now > frame.at && now - frame.at >= 230 && attempted != frame.at) {
                attempted = frame.at;
                HWND w = findOverlay();
                if (w && readFrame().at == frame.at && !instance::otherCopyOwns())
                    clip.apply(w, frame);
            }
        }
        Sleep(clip.expected ? 25 : 55);
    }
    clip.restore();
    running = false;
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
    return 0;
}
} // namespace
void publish(float x, float y, float width, float height) {
    AcquireSRWLockExclusive(&lock);
    latest = {GetTickCount64(), x, y, width, height};
    ReleaseSRWLockExclusive(&lock);
    if (running) return;
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&watch), &self)) return;
    running = true;
    if (HANDLE worker = CreateThread(nullptr, 0, watch, self, 0, nullptr))
        CloseHandle(worker);
    else {
        running = false;
        FreeLibrary(self);
    }
}
void idle() {
    AcquireSRWLockExclusive(&lock);
    latest.at = 0;
    ReleaseSRWLockExclusive(&lock);
}
#else
void publish(float, float, float, float) {}
void idle() {}
#endif
} // namespace drive::panel
