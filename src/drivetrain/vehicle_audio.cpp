// For the VIper vehicle research, build constraints and credits, see docs/DRIVETRAIN.md.
// Drivetrain & Sound, in-car exhaust. The normal engine event owns position,
// camera mix and effects. In N only the audio snapshot receives the free
// revs. Nothing is written to a sound bank or model.
#include "kerosene.h"
#include "drivetrain_wheelbrake.h"
#include "version.h"
#include "drivetrain_car.h"
#include "drivetrain_routes.h"
#include "drivetrain_lift_routes.h"
#include "drivetrain_wheelread.h"
#if defined(_WIN32) && defined(_MSC_VER)
#include <atomic>
#include <cstring>
#include <safetyhook.hpp>
#include <vector>
namespace drive {
namespace {
using Addr = uintptr_t;
Addr base = 0;
// Build 1.0.2.1: final normalized engine speed in the vehicle audio
// snapshot. Check the vehicle ID read, engine speed read and RPM store.
constexpr uint32_t rpmSite = 0x83ea47;
bool rpmLayout() {
    __try {
        return !memcmp((void*)(base + 0x83e8ff), "\x8b\xa8\x9c\x00\x00\x00", 6) &&
               !memcmp((void*)(base + 0x83ea0b), "\xc5\xfa\x10\x44\x11\x34\x48\x8d\x04\x11", 10) &&
               !memcmp((void*)(base + rpmSite - 4),
                       "\xc5\xf0\x55\xca\xc5\xfa\x11\x0e\xc5\xfa\x10\x4c\x11\x78\xc5\xfa\x11\x4e\x04", 19);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
constexpr uint32_t mixSite = 0x500604c;
std::atomic<DWORD> wanted{0};
std::atomic<uint32_t> allowed{0};
std::atomic<bool> liftMode{false};
std::atomic<unsigned> liftSpacing{0};
exhaust::PlayingLift playing;
unsigned clipCursor[exhaust::count]{};
std::atomic<uint32_t> turboOwner{0};
std::atomic<Addr> turboEngine{0};
std::atomic<bool> turboReady{false};
std::atomic<bool> turboSeen{false};
bool attemptedTurbo = false;  // script thread
bool stagingTurbo = false;
std::atomic<bool> selected{false}, running{false}, ready{false}, stopping{false}, fault{false};
std::atomic<uint64_t> heartbeat{0};
std::atomic<unsigned> users{0};
// Wheel speed telemetry. Sample before the per-car gearbox branches.
constexpr uint32_t wheelSite = 0x5198abf;
wheeldata::Feed wheelFeed;
std::atomic<bool> wheelReady{false};
bool wheelLayout() {
    __try {
        return !memcmp((void*)(base + wheelSite), "\x48\x8b\x46\x08\xc5\xf8\x28\xf8\x80\x78\x71\x00", 12) &&
               !memcmp((void*)(base + 0x519895d), "\x4e\x8b\xac\xf8\xe8\x02\x00\x00\x41\xf6\x85\x98\x11\x00\x00\x10", 16) &&
               !memcmp((void*)(base + 0x5198ab9), "\xc5\x7a\x59\x64\x24\x7c", 6) &&
               !memcmp((void*)(base + 0x5198b80), "\xe8\x6b\x0d\x00\x00", 5) &&
               !memcmp((void*)(base + 0x519c2ca), "\xc4\xc1\x7a\x58\x47\x14", 6);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
bool readWheels(const SafetyHookContext& v, wheeldata::Sample& s) {
    __try { return wheeldata::collect(v, s); }
    __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void wheelFrame(SafetyHookContext& v) {
    if (!v.rdi || wheelFeed.wanted.load(std::memory_order_relaxed) != v.rdi || stopping || !wheelReady) return;
    wheeldata::Sample p{};
    if (readWheels(v,p)) {
        p.time = GetTickCount64();
        wheelFeed.publish(v.rdi, v.rbx, p);
    }
}

// Called once after the last per-wheel accumulator, before the epilogue
// reloads xmm6. RSI is still this vehicle's context. Version 1.0.2.1 only.
constexpr uint32_t brakeSite = 0x51911f8;
bool brakeLayout() {
    __try {
        return !memcmp((void*)(base + 0x5190e2b), "\xe8\x60\x7a\x00\x00\x48\x8d\x4c\x24\x78\xe8\x36\x02\x00\x00",15) &&
               !memcmp((void*)(base + 0x51910a4), "\x48\x89\xce\x48\x8b\x49\x10",7) &&
               !memcmp((void*)(base + 0x519118c), "\x4b\x8b\xbc\xfc\x70\x12\x00\x00",8) &&
               !memcmp((void*)(base + 0x51911cb), "\xc5\xfa\x10\x50\x48\xc5\xaa\x59\xc8\xe8\x77\x00\x00\x00",14) &&
               !memcmp((void*)(base + brakeSite), "\xc5\xf8\x28\x74\x24\x20\xc5\xf8\x28\x7c\x24\x30",12) &&
               !memcmp((void*)(base + 0x5191230), "\xc5\xea\x59\xc1\xc5\xfa\x5e\x01\xc5\xfa\x58\x41\x0c\xc5\xfa\x11\x41\x0c\xc3",19) &&
               !memcmp((void*)(base + 0x5191250), "\xc5\xea\x59\xc1\xc5\xfa\x5e\x01\xc5\xfa\x58\x41\x10\xc5\xfa\x11\x41\x10\xc3",19) &&
               !memcmp((void*)(base + 0x518eb90), "\x48\xc7\x41\x0c\x00\x00\x00\x00\xc3",9);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void brakeFrame(SafetyHookContext& v) {
    auto& ch = wheelbrake::channel;
    if (!ch.enabled.load(std::memory_order_relaxed) || stopping || !wheelReady || ch.failed) return;
    wheelbrake::Request r;
    if (!ch.take(r) || wheelFeed.wanted.load() != r.box) return;
    const auto now = GetTickCount64();
    __try {
        bool reduced=false;
        if (wheelbrake::intervene(v.rsi,r,now,&reduced)) {
            if (reduced) ch.clipped.store(r.bits);
            ch.seen.store(r.bits);
            ch.last.store(now);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        ch.failed.store(true);
        ch.cancel();
    }
}

// At the final dashboard publish site the game's
// own 51-float instrument array is complete. Copy only its 18 engine values.
probe::Feed instruments;
std::atomic<bool> instrumentReady{false};
constexpr uint32_t instrumentSite = 0x3d3d80e;
bool instrumentLayout() {
    __try {
        return !memcmp((void*)(base + 0x3d3c40d), "\x48\x8b\x79\x08\x48\x89\xcd\x48\x83\xe7\xf0", 11) &&
               !memcmp((void*)(base + 0x3d3d785), "\x8b\x9f\x9c\x00\x00\x00", 6) &&
               !memcmp((void*)(base + 0x3d3d7e4), "\x48\x8d\x7c\x24\x70\xc5\xf8\x5b\xc0", 9) &&
               !memcmp((void*)(base + instrumentSite), "\x8b\x55\x10\x48\x89\xc1\x49\x89\xf8\xe8\xb4\x9a\x6f\xfd", 14) &&
               !memcmp((void*)(base + 0x14372e3), "\x48\x8d\x4c\x24\x2c\x41\xb8\xcc\x00\x00\x00\x48\x89\xc2", 14);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
void dashboardFrame(SafetyHookContext& v) {
    const uint32_t id = instruments.target.load();
    if (!id || id != uint32_t(v.rbx) || !v.rdi || !v.rbp || stopping) return;
    probe::Packet frame;
    __try {
        const Addr car = *reinterpret_cast<const Addr*>(v.rbp + 8) & ~Addr(15);
        if (!car || *reinterpret_cast<const uint32_t*>(car + 0x9c) != id) return;
        memcpy(frame.fields, reinterpret_cast<const void*>(v.rdi), sizeof frame.fields);
    } __except (EXCEPTION_EXECUTE_HANDLER) { return; }
    frame.id = id;
    frame.time = GetTickCount64();
    instruments.publish(frame);
}

// Synchronise the in-car throttle sound and the existing exhaust particle effect
// with free revs. Match the car before touching the local effect sample.
std::atomic<Addr> controller{0};
std::atomic<uint32_t> vehicle{0};
std::atomic<float> revInput{-1.f}, visual{-1.f};
std::atomic<bool> hasEffects{false};
bool fresh() {
    const auto t = heartbeat.load();
    return t && GetTickCount64() - t <= 250;
}
// Match the audio engine back to the same physical car used to select the
// gearbox. The mixer itself resolves this owner before reading car telemetry.
Addr vehicleEngine(uint32_t id) {
    if (!id || id != turboOwner.load() || !fresh() || stopping) return 0;
    __try {
        const Addr entity = reinterpret_cast<Addr (*)(uint32_t)>(base + 0x506c3d0)(id);
        if (!entity) return 0;
        const Addr module = reinterpret_cast<Addr (*)(Addr)>(base + 0x7a0c50)(entity);
        if (!module) return 0;
        const Addr engine = *reinterpret_cast<const Addr*>(module + 0x68);
        if (!engine) return 0;
        const Addr source = *reinterpret_cast<const Addr*>(engine + 0x10);
        if (!source) return 0;
        const Addr owner = *reinterpret_cast<const Addr*>(source + 0x40);
        if (!owner || owner != entity) return 0;
        const Addr physical = reinterpret_cast<Addr (*)(Addr)>(base + 0x4da3240)(owner);
        if (!physical || *reinterpret_cast<const uint32_t*>(physical + 0x9c) != id) return 0;
        return engine;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
// The game already checked the turbo is fitted and selected its active branch.
// At this site RAX is the resolved engine audio instance, RSI its turbo module.
// Change only the two local inputs before the native curve and smoothing.
// The physical engine, the base engine voice and the sound banks are untouched.
constexpr uint32_t turboSite = 0xa9f4a5;
bool turboLayout() {
    __try {
        return !memcmp((void*)(base + 0x4da3240), "\xe9\x0b\x00\x00\x00", 5) &&
               !memcmp((void*)(base + 0x84081f), "\x4c\x8b\x70\x40", 4) &&
               !memcmp((void*)(base + 0x84087d), "\x4c\x89\xf1\xe8\xbb\x29\x56\x04\x8b\x88\x9c\x00\x00\x00", 14) &&
               !memcmp((void*)(base + 0xa9f457), "\x48\x8b\x40\x68\x83\x78\x18\x03", 8) &&
               !memcmp((void*)(base + 0xa9f46f), "\xc5\x7a\x10\x90\x14\x02\x00\x00", 8) &&
               !memcmp((void*)(base + 0xa9f490), "\x83\xb8\x2c\x02\x00\x00\x01\x0f\x85\x0b\x01\x00\x00", 13) &&
               !memcmp((void*)(base + turboSite - 8), "\xc5\xfa\x10\x88\x40\x02\x00\x00\x48\x8d\x8e\xa0\x00\x00\x00"
                       "\xe8\xbf\x0a\x30\x04\xc5\xaa\x59\xc8", 24);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void spoolTurbo(SafetyHookContext& v) {
    const Addr engine = turboEngine.load(std::memory_order_acquire);
    if (!engine || v.rax != engine || !v.rsi || stopping || !fresh()) return;
    const auto id = turboOwner.load();
    if (!id || vehicle.load() != id) return;
    __try {
        const Addr module = *reinterpret_cast<const Addr*>(engine + 0x10);
        if (!module || *reinterpret_cast<const Addr*>(module + 0x40) != *reinterpret_cast<const Addr*>(v.rsi + 0x40)) return;
        if (turboEngine.load() != engine || id != turboOwner.load()) return;
        v.xmm1.f32[0] = 1.f;
        v.xmm10.f32[0] = 1.f;
        turboSeen = true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        turboEngine = 0;
    }
}
// Publish the owner and both audio values together. EBP is the entity ID
// used by this snapshot to resolve the transmission, controls and engine.
std::atomic<uint64_t> neutralVoice{0};
uint64_t voiceFor(uint32_t id, float throttle, float pitch) {
    if (!id || !(pitch >= 0.f && pitch <= 1.f && throttle >= 0.f && throttle <= 1.f)) return 0;
    return (uint64_t(id) << 32) | (uint64_t(throttle * 65535.f + .5f) << 16) | uint64_t(pitch * 65535.f + .5f);
}
uint64_t voiceAt(const SafetyHookContext& v) {
    const auto sample = neutralVoice.load(std::memory_order_relaxed);
    if (!sample || uint32_t(sample >> 32) != uint32_t(v.rbp) || stopping || !fresh()) return 0;
    return sample;
}
void rpmLayer(SafetyHookContext& v) {
    if (const auto sample = voiceAt(v)) v.xmm1.f32[0] = float(sample & 0xffffu) / 65535.f;
}
void revLayer(SafetyHookContext& v) {
    if (const auto sample = voiceAt(v)) {
        v.xmm0.f32[0] = float((sample >> 16) & 0xffffu) / 65535.f;
        return;
    }
    if (!v.rbx || v.rbx != controller.load() || !fresh()) return;
    const auto throttle = revInput.load();
    if (throttle >= 0) v.xmm0.f32[0] = std::max(throttle, v.xmm0.f32[0]);
}
void exhaustLayer(SafetyHookContext& v, uint32_t id) {
    if (!id || id != vehicle.load() || !fresh()) return;
    const auto smoke = visual.load();
    if (smoke >= 0) v.xmm0.f32[0] = smoke;
}
void exhaustFront(SafetyHookContext& v) {
    exhaustLayer(v, uint32_t(v.rbp));
}
void exhaustRear(SafetyHookContext& v) {
    exhaustLayer(v, uint32_t(v.rbx));
}
struct Layer {
    unsigned at;
    const char* bytes;
    void (*sample)(SafetyHookContext&);
};
constexpr Layer layers[] = {
    {0x83e959, "\xe8\x02\x44\x68\x04\x48\x89\xd9\xc5\xfa\x11\x46\x08", revLayer},
    {0x83e966, "\xe8\xf5\x43\x68\x04\x48\x89\xd9\xc5\xfa\x11\x46\x0c", revLayer},
    {0x3966c6, "\xe8\x95\xc6\xb2\x04\xc4\xe2\x79\x18\x0d\x3c\x08\xc3", exhaustFront},
    {0x3967ff, "\xe8\x5c\xc5\xb2\x04\xc4\xe2\x79\x18\x0d\x03\x07\xc3", exhaustFront},
    {0x396b18, "\xe8\x43\xc2\xb2\x04\xc4\xe2\x79\x18\x0d\xea\x03\xc3", exhaustRear},
    {0x396baf, "\xe8\xac\xc1\xb2\x04\xc4\xe2\x79\x18\x0d\x53\x03\xc3", exhaustRear},
};
bool fxLayout() {
    __try {
        for (auto& layer : layers)
            if (memcmp((void*)(base + layer.at), layer.bytes, 13)) return false;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The mixer constructs this layer synchronously. Stock audio, other threads,
// child events, and every other emitter keep their original selection.
void chooseExhaust(SafetyHookContext& voice) {
    DWORD owner = wanted.load(std::memory_order_acquire);
    if (!owner || owner != GetCurrentThreadId()) return;
    const auto* route = exhaust::match(voice.rcx, allowed.load());
    if (route && wanted.compare_exchange_strong(owner, 0)) {
        if (liftMode.load()) {
            const auto index = route - exhaust::routes;
            const auto& layer = exhaust::liftRoutes[index];
            const auto& clip = exhaust::clips[layer.first + clipCursor[index]++ % layer.count];
            voice.rcx = exhaust::voiceId(clip.id);
            liftSpacing = clip.ms + 25;
        } else {
            voice.rcx = exhaust::voiceId(route->pair);
        }
        selected.store(true);
    }
}
bool layoutOk() {
    __try {
        return !memcmp((void*)(base + mixSite), "\xe8\x9f\x01\x00\x00\x48\x85\xc0", 8) &&
               !memcmp((void*)(base + 0x50061f0), "\x41\x56\x56\x57\x53\x48\x83\xec\x28", 9) &&
               !memcmp((void*)(base + 0x506c3d0), "\xe9\x4b\x6d\xd6\xff", 5) &&
               !memcmp((void*)(base + 0x7a0c50), "\x48\x83\xec\x28\x48\x85\xc9\x75", 8) &&
               !memcmp((void*)(base + 0x8407b0), "\x41\x57\x41\x56\x41\x54\x56\x57", 8) &&
               !memcmp((void*)(base + 0x4e66270), "\x48\x83\xec\x38\x48\x8d\x54\x24", 8) &&
               !memcmp((void*)(base + 0x52b3070), "\x56\x57\x48\x83\xec\x28\xc5\xfa", 8) &&
               !memcmp((void*)(base + 0x4de1380), "\xe9\x0b\x00\x00\x00", 5) &&
               !memcmp((void*)(base + 0x3e1f30), "\x8b\x41\x44\x48\x85\xc0\x74\x17", 8);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// 0.15.5 (#486): the hooks leave the game's code first; their memory is freed a moment later, when the threads inside are through.
// reset() does both at once, but the game's own instructions run from that memory (at the mixer a call, which returns into
// it), so a game thread caught inside crashed. The hooks come out each time you leave the car, switch Drivetrain & Sound
// off or reload. Worker thread only: the wait holds up no frame.
void takeOut(const std::vector<SafetyHookMid*>& hooks) {
    for (auto* h : hooks)
        if (*h) (void)h->disable();
    Sleep(250);
    for (auto* h : hooks)
        h->reset();
}
// Keep this plugin alive only while the event listener exists. Never call
// ViceHook natives, wait for a worker or install/remove a listener in DllMain.
// On Insert the old owner stops receiving frames and the new one takes over.
void lifetime() {
    if (!layoutOk()) return;
    auto listener = safetyhook::create_mid(base + mixSite, chooseExhaust);
    if (!listener) {
        fault = true;
        return;
    }
    SafetyHookMid fx[std::size(layers)];
    if (fxLayout()) {
        bool ok = true;
        for (size_t i = 0; i < std::size(layers); ++i) {
            fx[i] = safetyhook::create_mid(base + layers[i].at + 5, layers[i].sample);
            if (!fx[i]) {
                ok = false;
                break;
            }
        }
        if (!ok) {
            std::vector<SafetyHookMid*> in;
            for (auto& f : fx)
                in.push_back(&f);
            takeOut(in);
        }
        hasEffects = ok;
    }
    SafetyHookMid turbo;
    if (turboLayout()) turbo = safetyhook::create_mid(base + turboSite, spoolTurbo);
    turboReady = bool(turbo);
    SafetyHookMid rpm;
    if (rpmLayout()) rpm = safetyhook::create_mid(base + rpmSite, rpmLayer);
    SafetyHookMid dash;
    if (instrumentLayout()) dash = safetyhook::create_mid(base + instrumentSite, dashboardFrame);
    instrumentReady = bool(dash);
    SafetyHookMid wheels;
    if (wheelLayout()) wheels = safetyhook::create_mid(base + wheelSite, wheelFrame);
    wheelReady = bool(wheels);
    SafetyHookMid brake;
    bool attemptedBrake = false;
    ready = true;
    for (;;) {
        Sleep(30);
        const auto now = GetTickCount64(), last = heartbeat.load();
        if (stopping || instance::otherCopyOwns() || !last || (now > last && now - last > 5000)) break;
        // Don't install an extra physics listener until ESC needs a wheel correction.
        if (!attemptedBrake && wheelReady && wheelbrake::channel.enabled && !wheelbrake::channel.failed) {
            attemptedBrake = true;
            if (brakeLayout()) brake = safetyhook::create_mid(base + brakeSite, brakeFrame);
            if (!brake) wheelbrake::channel.failed = true;
        }
    }
    ready = false;
    instrumentReady = false;
    wheelReady = false;
    wheelbrake::channel.cancel();
    wheelFeed.wanted = 0;
    turboReady = false;
    turboEngine = 0;
    while (users.load() != 0)
        Sleep(1);
    wanted = 0;
    hasEffects = false;
    std::vector<SafetyHookMid*> all{&brake, &wheels, &dash, &turbo, &rpm, &listener};
    for (auto& f : fx)
        all.push_back(&f);
    takeOut(all);
}
DWORD WINAPI soundWorker(void* module) {
    try {
        lifetime();
    } catch (...) {
        fault = true;
    }
    ready = false;
    running = false;
    FreeLibraryAndExitThread(static_cast<HMODULE>(module), 0);
    return 0;
}
uint32_t verifiedRoutes(bool lift) {
    using Resolve = uint32_t (*)(uint32_t);
    auto hash = reinterpret_cast<Resolve>(base + 0x4e66270);
    return lift ? exhaust::verifiedLift(hash) : exhaust::verified(hash);
}
void param(unsigned char* p, uint32_t name, float value) {
    uint32_t bits;
    memcpy(&bits, &value, 4);
    reinterpret_cast<void (*)(void*, uint32_t, uint32_t)>(base + 0x3e1f30)(p, name, bits);
}
// Preserve the vehicle emitter, the native throttle-release event and its
// cooldown. Select only its rumble branch on the calling thread.
bool liftLayout() {
    // Same append and stop sites used by the engine's own exhaust list.
    return !memcmp((void*)(base + 0x840a06),
             "\x8d\x50\x01\x48\x8b\x8e\xf8\x01\x00\x00\x89\xc0\x89\x96\xf4\x01\x00\x00"
             "\x48\x8b\x54\x24\x28\x48\x89\x14\xc1", 27) &&
           !memcmp((void*)(base + 0x8379b5), "\x4a\x8b\x0c\x33\xba\x5d\xd4\x85\x75\xe8\x4d\x54\xc6\x04", 14) &&
           !memcmp((void*)(base + 0x549ce10), "\x56\x48\x83\xec\x30\x48\x8d\x44\x24\x28\x89\xd6\x48\x89\x08", 15);
}
void stopOwnLift(exhaust::PlayingLift old) {
    __try {
        if (fault || !ready || !old.engine || vehicleEngine(old.vehicle) != old.engine || !liftLayout()) return;
        const auto count = *reinterpret_cast<const unsigned*>(old.engine + 0x1f4);
        const auto list = *reinterpret_cast<const uint64_t* const*>(old.engine + 0x1f8);
        if (!list || count > 128) return;
        // The game can compact the list. Never stop by array position or
        // by vehicle alone. Its own stop helper also validates the generation.
        for (unsigned i=0; i<count; ++i) {
            if (list[i] != old.token) continue;
            reinterpret_cast<void (*)(uint64_t, uint32_t)>(base + 0x549ce10)(old.token, 0x7585d45d);
            break;
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { fault = true; }
}
bool requestLift(uint32_t id, Addr engine, unsigned char* init, float intensity) {
    if (playing.token || !liftLayout() || vehicleEngine(id) != engine) return false;
    if (memcmp((void*)(base + 0x837740),
               "\xba\x3d\x99\xcd\xef\xc5\xf8\x28\xd6\x41\xb1\x01\xe8\xcf\x41\xc1\x04"
               "\x48\x89\xf1\xba\x92\xe4\x9a\xd0\x49\x89\xd8\xe8\x4f\x90\x00\x00", 33) ||
        memcmp((void*)(base + 0x544b920), "\xc5\xf9\x7e\xd0\x25\xff\xff\xff\x7f", 9))
        return false;
    using AppendFloat = bool (*)(void*, uint32_t, float, bool);
    if (!reinterpret_cast<AppendFloat>(base + 0x544b920)(init, 0xefcd993d, intensity, true)) return false;
    const auto* count = reinterpret_cast<volatile const unsigned*>(engine + 0x1f4);
    const auto before = *count;
    if (before >= 128) return false;
    reinterpret_cast<void (*)(Addr, uint32_t, void*)>(base + 0x8407b0)(engine, 0xd09ae492, init);
    if (!selected.load() || *count != before+1 || !liftSpacing.load()) return false;
    const auto list = *reinterpret_cast<const uint64_t* const*>(engine + 0x1f8);
    if (!list || !list[before]) return false;
    playing = {list[before], GetTickCount64() + liftSpacing.load(), engine, id};
    return true;
}
bool request(uint32_t id, bool exhaustOnly, tuning::Note note) {
    __try {
        const Addr entity = reinterpret_cast<Addr (*)(uint32_t)>(base + 0x506c3d0)(id);
        if (!entity) return false;
        const Addr audio = reinterpret_cast<Addr (*)(Addr)>(base + 0x7a0c50)(entity);
        if (!audio) return false;
        const Addr engine = *reinterpret_cast<Addr*>(audio + 0x68);
        if (!engine) return false;
        const uint32_t mask = exhaustOnly ? verifiedRoutes(note.nativeLift) : 0;
        if ((exhaustOnly && !mask) || (note.nativeLift && !exhaustOnly)) return false;
        alignas(16) unsigned char init[0x3b0] = {};
        reinterpret_cast<Addr (*)(void*)>(base + 0x52b3070)(init);
        bool result = false;
        __try {
            if (note.nativeLift) {
                if (note.db < 0.f && note.db >= -40.f) memcpy(init + 0x14c, &note.db, sizeof note.db);
                selected = false;
                liftSpacing = 0;
                allowed = mask;
                liftMode = true;
                wanted = GetCurrentThreadId();
                return requestLift(id, engine, init, note.intensity);
            }
            // Sound parameters apply to the individual event, never to the mixer.
            if (exhaustOnly) {
                param(init, 0xb8f9d92f, .25f);
                param(init, 0xefcd993d, note.intensity);
                param(init, 0xe326fbea, .01f);
                param(init, 0x37b8b90d, 1.f);
                param(init, 0xdb13ffbf, 0.f);
                param(init, 0xda8f8d9b, 1.f);
                param(init, 0x7c46ecec, 0.f);
                param(init, 0x742323d9, 1.f);
                param(init, 0xbb304615, .1f);
            }
            const unsigned active = *reinterpret_cast<volatile unsigned*>(engine + 0x1f4);
            selected = false;
            allowed = mask;
            wanted = exhaustOnly ? GetCurrentThreadId() : 0;
            *reinterpret_cast<unsigned*>(engine + 0x210) = *reinterpret_cast<unsigned*>(base + 0xabbef40) - 64;
            reinterpret_cast<void (*)(Addr, uint32_t, void*)>(base + 0x8407b0)(engine, 0x5f6b9093, init);
            result = (!exhaustOnly || selected.load()) && *reinterpret_cast<volatile unsigned*>(engine + 0x1f4) > active;
        } __finally {
            wanted = 0;
            liftMode = false;
            allowed = 0;
            reinterpret_cast<void (*)(void*)>(base + 0x4de1380)(init + 0x37a);
        }
        return result;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        wanted = 0;
        fault = true;
        return false;
    }
}
} // namespace
bool wheeldata::poll(uintptr_t box, uintptr_t engine, uint32_t id, wheeldata::Sample& out) {
    wheelFeed.poll(box, engine, id, out);
    return wheelReady.load();
}
void sampleDashboard(uint32_t id, probe::Packet& out, Ms& now, bool& installed) {
    instruments.poll(id, out);
    now = GetTickCount64();
    installed = instrumentReady.load();
}
bool emitterReady() {
    return ready && !fault;
}
unsigned liftGap() { return liftSpacing.load(); }
const char* soundState() {
    return fault     ? "Stopped after a fault"
           : ready   ? (hasEffects ? "Vehicle emitter ready" : "Emitter only - no extra FX")
           : running ? "Connecting"
                     : "Standby";
}
void effects(const Car& a, float throttle, float smoke, float pitch) {
    neutralVoice.store(voiceFor(a.ecs, throttle, pitch));
    if (controller.load() != a.control || vehicle.load() != a.ecs) {
        controller = 0;
        vehicle = 0;
    }
    revInput = throttle;
    visual = smoke;
    controller = a.control;
    vehicle = a.ecs;
}
const char* turboState() {
    if (!settings.launchTurbo) return "Off";
    if (!turboOwner.load()) return "No vehicle";
    if (!turboReady) return ready ? "Unavailable" : "Connecting";
    if (!attemptedTurbo) return "Ready";
    if (stagingTurbo && !turboEngine.load()) return "Waiting for engine";
    if (!turboSeen.load()) return stagingTurbo ? "Waiting for turbo" : "No active turbo";
    return stagingTurbo ? "Spooling" : "Last launch active";
}
void soundTick(uint32_t seated, bool fullTurbo, bool keepLift) {
    if (fault || stopping) seated = 0;
    if (playing.ended(seated, GetTickCount64(), keepLift))
        playing.finish(stopOwnLift);
    if (!fullTurbo || seated != turboOwner.load()) turboEngine = 0;
    if (seated != turboOwner.load() || (fullTurbo && !stagingTurbo)) {
        turboSeen = false;
        attemptedTurbo = false;
    }
    turboOwner = seated;
    stagingTurbo = seated && fullTurbo;
    if (!seated) {
        heartbeat = 0;
        return;
    }
    auto now = GetTickCount64();
    heartbeat = now;
    if (stagingTurbo) {
        attemptedTurbo = true;
        turboEngine = ready && turboReady ? vehicleEngine(seated) : 0;
    }
    static uint64_t retry = 0;
    if (running || now < retry || getGameVersion() != KEROSENE_GAME_BUILD) return;
    retry = now + 1200;
    base = Addr(getGameBase());
    if (!base || !layoutOk()) return;
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&soundWorker), &module)) return;
    running = true;
    if (HANDLE h = CreateThread(nullptr, 0, soundWorker, module, 0, nullptr))
        CloseHandle(h);
    else {
        running = false;
        FreeLibrary(module);
        fault = true;
    }
}
bool sound(const Car& a, bool clean, tuning::Note note) {
    if (!ready || !a.ecs || fault || stopping) return false;
    ++users;
    const bool ok = ready && request(a.ecs, clean, note);
    --users;
    return ok;
}
void shutdownSound() {
    wheelbrake::channel.cancel();
    stopping = true;
    turboEngine = 0;
    turboOwner = 0;
    neutralVoice = 0;
    heartbeat = 0;
}
} // namespace drive

// This is the Windows build's C++23 translation unit for SafetyHook callbacks.
#include "surface_grip.inl"
#endif
