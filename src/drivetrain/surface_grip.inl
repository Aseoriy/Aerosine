// Kerosene - per-wheel surface grip selection. Build 1.0.2.1 only.
#include "surface_grip.h"
#if !defined(KEROSENE_NO_VEHICLE_AUDIO)

namespace surfaceGrip {
int mode = 0;
namespace {
constexpr uintptr_t site = 0x52995ba;
constexpr uintptr_t managerSlot = 0xa9b33c0;
uintptr_t image = 0;
std::atomic<uint64_t> request{0};
std::atomic<bool> running{false}, attached{false}, stopping{false}, fault{false};
std::atomic<uint32_t> samples{0}, overrides{0}, rejected{0}, lastOther{0};
bool supported = false;

bool compatible() {
    // The lookup consumes the contact material. Only its per-call return
    // value is substituted before the game calculates the tyre coefficients.
    __try {
        return !std::memcmp((void*)(image+0x529954f), "\x48\x8b\x81\x60\x11\x00\x00\x48\x89\xce\x4c\x89\xc3\x48\x89\xd7\x8b\x88\x9c\x00\x00\x00",22)
            && !std::memcmp((void*)(image+0x52995a7), "\x48\x8b\x0d\x12\x9e\x71\x05\x48\x8b\x96\x28\x01\x00\x00\xe8\xd6\x4b\xef\xff",19)
            && !std::memcmp((void*)(image+site), "\xc5\xfa\x10\x57\x10\x4c\x8b\x8e\x78\x11\x00\x00\x48\x81\xc6\xe0\x0a\x00\x00\x48\x89\xc2\xc7\x44\x24\x20\x00\x00\x80\xbf\x48\x89\xf1\xe8\xd0\x9b\x1d\xfb",38)
            && !std::memcmp((void*)(image+0x518e1ad), "\x48\x8b\x81\xc0\x03\x00\x00\x3b\x91\xbc\x03\x00\x00\x73\x0a\x89\xd1\x48\x6b\xc9\x5c\x48\x01\xc8\xc3",25)
            && !std::memcmp((void*)(image+0x4731ce), "\x80\x7a\x58\x01\x8a\x42\x59\xc5\xf8\x28\xf2\x48\x89\xd6\x48\x89",16);
    } __except(EXCEPTION_EXECUTE_HANDLER) { return false; }
}

void contact(SafetyHookContext& v) {
    const auto key = request.load(std::memory_order_acquire);
    if (!key || stopping || fault) return;
    const auto driver = ownerOf(key, GetTickCount());
    if (!driver) return;
    __try {
        const auto c = select(driver, v.rsi, readAt<uintptr_t>(image + managerSlot), v.rax, modeOf(key));
        if (!c.matched || !sameTarget(key,request.load())) return;
        if (!c.profile) { ++rejected; return; }
        ++samples;
        if (c.profile == v.rax) return;
        lastOther.store(c.source, std::memory_order_relaxed);
        ++overrides;
        v.rax = c.profile;
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        fault = true;
        request = 0;
    }
}

// Install on demand outside both the game script and DllMain. Pin the module
// until the listener is detached. A stale heartbeat disables the callback
// immediately, even when the game is paused or the trainer is reloaded.
void listen() {
    for (int attempt=0; attempt<12 && !stopping && !instance::otherCopyOwns(); ++attempt) {
        if (compatible()) {
            auto hook = safetyhook::create_mid(image + site, contact);
            if (!hook) { fault = true; return; }
            attached = true;
            auto last = GetTickCount();
            while (!stopping && !fault && !instance::otherCopyOwns()) {
                const auto now = GetTickCount();
                if (ownerOf(request.load(), now)) last = now;
                else if (now-last > 2500) break;
                Sleep(35);
            }
            attached = false;
            // No new contacts first, then time for one already in the callback to leave it: freeing the hook's code under
            // a physics thread would crash the game.
            if (!hook.disable()) {
                // Still installed: its code and this module stay. The callback does nothing without a request.
                request = 0;
                fault = true;
                new SafetyHookMid(std::move(hook));  // never freed
                HMODULE pin = nullptr;
                GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN,
                                   reinterpret_cast<LPCWSTR>(&contact), &pin);
                return;
            }
            Sleep(150);
            hook.reset();
            return;
        }
        Sleep(50); // A hot-reloaded copy may still be detaching.
    }
    if (!stopping && !instance::otherCopyOwns()) fault = true;
}
DWORD WINAPI worker(void* self) {
    try { listen(); } catch (...) { fault = true; }
    attached = false;
    running = false;
    FreeLibraryAndExitThread(static_cast<HMODULE>(self),0);
    return 0;
}
void shutdown() {
    request = 0;
    stopping = true;
}
void start() {
    HMODULE self = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&worker), &self)) {
        fault = true;
        return;
    }
    running = true;
    if (HANDLE h = CreateThread(nullptr,0,worker,self,0,nullptr)) CloseHandle(h);
    else {
        running = false;
        fault = true;
        FreeLibrary(self);
    }
}
} // namespace

void init(HMODULE module) {
    if (getGameVersion()!=KEROSENE_GAME_BUILD || !getGameBase()) return;
    const auto vh = GetModuleHandleW(L"ViceHook.dll");
    if (!vh) return;
    using Register = void (*)(HMODULE, void (*)());
    const auto add = reinterpret_cast<Register>(reinterpret_cast<void*>(GetProcAddress(vh,"unloadHandlerRegister")));
    if (!add) return;
    image = uintptr_t(getGameBase());
    add(module,shutdown);
    supported = true;
}
bool usable() { return supported; }
void cancel() {
    if (request.exchange(0)) {
        util::log("Surface grip: stopped. contacts=%u changed=%u rejected=%u", samples.load(), overrides.load(), rejected.load());
    }
}
void tick(const Vehicle& car) {
    if (!active(mode) || stopping) { if (request.load()) cancel(); return; }
    if (!supported || fault) {
        cancel();
        mode = 0;
        util::log("Surface grip: unsupported vehicle code or unavailable listener. Disabled.");
        util::notify("Surface grip unavailable");
        return;
    }
    if (!car.valid() || !game::driverSeat() || game::vehicle()!=car ||
        STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || CAM::IS_SCREEN_FADED_OUT() ||
        noclip::active() || teleport::busy() || spooner::active() || vautodrive::active()) return cancel();
    const auto ecs = vmods::vehicleEcs(car);
    if (!ecs) return cancel();
    const auto now = GetTickCount();
    static uint32_t started=0, previous=0, diagnostic=0;
    const auto target=stamp(ecs,now,mode);
    if (!sameTarget(request.load(),target)) {
        cancel();
        samples=0; overrides=0; rejected=0; lastOther=0;
        started=now; previous=0; diagnostic=0;
        util::log("Surface grip: listening for driver wheel contacts (%s)",profiles[mode].label);
    }
    request.store(target,std::memory_order_release);
    if (!running) start();
    const auto count = samples.load(), changed = overrides.load(), invalid = rejected.load();
    if (!previous && count) {
        previous = count;
        util::log("Surface grip: confirmed local tyre contact");
    }
    if (!(diagnostic&1) && changed) {
        diagnostic |= 1;
        util::log("Surface grip: first profile change %08X -> %08X",lastOther.load(),profiles[mode].hash);
    }
    if (!count && invalid>=8 && now-started>=500) {
        util::log("Surface grip: incompatible profile %s, restoring original",profiles[mode].label);
        mode=0;
        cancel();
        util::notify("Surface grip unavailable");
        return;
    }
    if (!(diagnostic&2) && attached && !count && now-started>4000) {
        diagnostic |= 2;
        util::log("Surface grip: no confirmed contact yet. Rejected=%u",invalid);
    }
}
} // namespace surfaceGrip
#endif
