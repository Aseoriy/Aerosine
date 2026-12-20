// For the VIper vehicle research, build constraints and credits, see docs/DRIVETRAIN.md.
// Local build 1.0.2.1: re-resolve through the entity handle at each script update.
// No retained script entities, changes to handling files or shared model data.
#include "kerosene.h"
#include "drivetrain_car.h"
#include "version.h"
#include <cstring>
namespace drive {
#if defined(_WIN32) && defined(_MSC_VER)
namespace {
uintptr_t image = 0;
constexpr float rpmPerRad = 9.549296586f;
using Address = uintptr_t;
template <class T> T& field(Address p, size_t offset) {
    return *reinterpret_cast<T*>(p + offset);
}
Address component(uint32_t rva, uint32_t ecs) {
    return reinterpret_cast<Address (*)(uint32_t)>(image + rva)(ecs);
}
bool valid(Address addr) {
    return addr >= 0x10000 && addr < 0x800000000000ull && !(addr & 7);
}
// ---- Hot reload: the gearbox's stock values, for the next copy ----------------------------------------------------
// While Kerosene drives a gearbox it writes its gear limits (and, with low range or the splitter, its final drive) every
// frame, and puts the stock values back when you get out or switch it off (restoreDrive). A copy that goes away while
// you drive (ViceHook's plugin reload, an update) can't always do that first: the new copy takes the game over before
// the old one is unloaded. The new copy would then read the old copy's limits as the car's stock ones, and that car
// would keep them after you got out: stuck in one gear. So the stock values a copy is holding back live in a small
// block named after the game's process (as instance.cpp's election), which no copy ever frees: the new copy finds the
// record of the gearbox it mounts and takes it over (adopt), or, when no new copy took it, the old one puts the gearbox
// back as it unloads (keepsRecord, main.cpp's DLL_PROCESS_DETACH through drive::detach).
struct Handoff {
    volatile LONG64 owner;  // the copy holding it back (its record's address in that copy's image), 0: none
    uint64_t box;
    uint32_t ecs, magic;
    int lo, hi, count, first, reverse;
    float final;
};
constexpr uint32_t kHandoffMagic = 0x44525654;  // "TVRD"
Handoff* handoff() {
    static Handoff* block = [] () -> Handoff* {
        wchar_t name[64];
        swprintf(name, 64, L"Local\\Aerosine.Drivetrain.%lu", GetCurrentProcessId());
        HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Handoff), name);
        if (!mapping) return nullptr;
        // Never unmapped or closed: the block has to outlive this copy for the next one.
        return static_cast<Handoff*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Handoff)));
    }();
    return block;
}
LONG64 self() {
    static const char here = 0;
    return LONG64(reinterpret_cast<uintptr_t>(&here));
}
void hold(const Car& a) {
    Handoff* h = handoff();
    if (!h || (h->owner == self() && h->box == a.box && h->ecs == a.ecs)) return;  // this gearbox's, already held
    InterlockedExchange64(&h->owner, 0);  // a record nobody can match while it's written
    h->box = a.box, h->ecs = a.ecs, h->magic = kHandoffMagic;
    h->lo = a.stockLo, h->hi = a.stockHi, h->final = a.stockFinal;
    h->count = a.count, h->first = a.first, h->reverse = a.reverse;
    InterlockedExchange64(&h->owner, self());
}
void letGo(const Car& a) {
    Handoff* h = handoff();
    if (h && h->box == a.box) InterlockedCompareExchange64(&h->owner, 0, self());
}
int layout() {
    if (getGameVersion() != KEROSENE_GAME_BUILD || !getGameBase()) return 0;
    image = Address(getGameBase());
    const unsigned char accessor[] = {0x89, 0xc8, 0x25, 0, 0, 0x3e, 0, 0x3d, 0, 0, 4, 0, 0x75, 0x3a, 0x81, 0xe1};
    const unsigned char channel[] = {0x48, 0x83, 0xec, 0x38, 0x8b, 0x44, 0x24, 0x60,
                                     0x4d, 0x8b, 0x10, 0x4c, 0x8d, 0x44, 0x24, 0x30};
    const unsigned char stock[] = {0xe8, 0x6b, 0x0d, 0, 0};
    __try {
        if (memcmp((void*)(image + 0x5198b80), stock, sizeof stock)) return -1;
        if (memcmp((void*)(image + 0x575280), accessor, 13) || memcmp((void*)(image + 0x5056860), accessor, sizeof accessor) ||
            memcmp((void*)(image + 0x50572a0), accessor, sizeof accessor) ||
            memcmp((void*)(image + 0x4ec2d10), accessor, sizeof accessor) ||
            memcmp((void*)(image + 0x5299a50), channel, sizeof channel))
            return 0;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 0;
    }
}
int logical(const Car& a, int n) {
    return n == a.reverse ? -1 : n - a.first + 1;
}
int physical(const Car& a, int n) {
    return n < 0 ? a.reverse : a.first + n - 1;
}
bool same(const Car& a) {
    if (!a.box || !a.ecs || !image) return false;
    return component(0x5056860, a.ecs) + 0x10 == a.box && field<int>(a.box, 0xd4) == a.count &&
           field<int>(a.box, 0xe8) == a.first && field<int>(a.box, 0xe4) == a.reverse;
}
bool read(const vmods::Info& obj, Car& a, Input& v) {
    __try {
        if (!obj.vehicle || !obj.ecs || component(0x00575280, obj.ecs)) return false;
        a.ecs = obj.ecs;
        const auto trans = component(0x5056860, a.ecs), eng = component(0x50572a0, a.ecs);
        a.control = component(0x4ec2d10, a.ecs);
        if (!valid(trans) || !valid(eng) || !valid(a.control)) return false;
        a.engine = field<Address>(eng, 0xf0);
        if (!valid(a.engine)) return false;
        auto t = a.box = trans + 0x10;
        a.count = field<int>(t, 0xd4);
        a.first = field<int>(t, 0xe8);
        a.reverse = field<int>(t, 0xe4);
        a.cvt = field<unsigned char>(t, 0xf5) != 0;
        // On gearboxes without reverse, slot zero can be the first forward
        // ratio. Neutral is a clutch state, never a physical index.
        if (a.count < 1 || a.count > 16 || a.first < 0 || a.first >= a.count || a.reverse < -1 || a.reverse >= a.first)
            return false;
        v.top = a.count - a.first;
        v.hasR = a.reverse >= 0;
        int now = field<int>(t, 0xc4), want = field<int>(t, 0xcc);
        if (now < 0 || now >= a.count) return false;
        v.current = logical(a, now);
        v.target = want >= 0 && want < a.count ? logical(a, want) : v.current;
        a.stockLo = field<int>(t, 0xdc);
        a.stockHi = field<int>(t, 0xd8);
        a.stockFinal = field<float>(t, 0x78);
        if (!std::isfinite(a.stockFinal) || a.stockFinal <= .0001f || a.stockFinal > 200) return false;
        auto ratios = field<Address>(t, 0x28);
        if (!valid(ratios)) return false;
        if (!a.telemetryOnly() && (a.first == 0 || tuning::readRatios())) {
            for (int i = 1; i <= v.top; ++i) {
                const float ratio = field<float>(ratios, (a.first + i - 1) * 4);
                if (a.first == 0 && !(ratio > 0.f && ratio < 100.f)) return false;
                a.ratios.value[i] = ratio;
            }
        }
        float first = field<float>(ratios, a.first * 4), last = field<float>(ratios, (a.count - 1) * 4);
        a.factor = first > last && last > 0 && v.top > 1 ? std::pow(last / first, .5f / (v.top - 1)) : .85f;
        v.rpm = field<float>(a.engine, 0x34) * rpmPerRad;
        v.idle = field<float>(a.engine, 0x74) * rpmPerRad;
        v.redline = field<float>(a.engine, 0x70) * rpmPerRad;
        if (!std::isfinite(v.rpm) || v.rpm < 0 || v.rpm > 40000 || !std::isfinite(v.redline) || v.redline < 1000 ||
            v.redline > 25000)
            return false;
        if (!std::isfinite(v.idle) || v.idle < 300 || v.idle >= v.redline * .6f) v.idle = std::min(850.f, v.redline * .4f);
        if (valid(obj.comp)) memcpy(&a.plate, (void*)(obj.comp + 0x508), sizeof a.plate);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
void pedal(Address controller, uint64_t action, float value, int duration = 55) {
    // A short-lived driver input. Never renew a pedal in a passenger seat or after unload.
    float pair[2] = {value, 0};
    using Write = int64_t (*)(Address, uint64_t, const float*, int, int);
    reinterpret_cast<Write>(image + 0x5299a50)(controller, action, pair, 1, duration);
}
void clutch(Address t, bool engaged) {
    field<float>(t, 0x58) = field<float>(t, 0x60) = engaged ? 1.f : 0.f;
    field<unsigned char>(t, 0x6c) = engaged ? 0 : 1;
}
// Caller has validated the transmission identity. Restore only once when
// entering native drive, then keep reading telemetry without writing anything.
void restoreDrive(Car& a) {
    if (!a.touched) return;
    field<int>(a.box, 0xdc) = a.stockLo;
    field<int>(a.box, 0xd8) = a.stockHi;
    if (a.changedRatio) {
        field<float>(a.box, 0x78) = a.stockFinal;
        const int gear = field<int>(a.box, 0xc4);
        const Address ratios = field<Address>(a.box, 0x28);
        if (gear >= 0 && gear < a.count && valid(ratios)) {
            const float ratio = field<float>(ratios, 4 * gear) * a.stockFinal;
            if (std::isfinite(ratio)) field<float>(a.box, 0x84) = ratio;
        }
    }
    if (a.open) clutch(a.box, true);
    a.touched = a.changedRatio = a.factorChanged = a.open = a.neutral = false;
    letGo(a);
}
// 1.0.2.1: verify the same component lookup as the engine mix and the
// final control sent by the turbo voice after its curve and smoothing.
bool boostLayout() {
    if (!image || getGameVersion() != KEROSENE_GAME_BUILD) return false;
    __try {
        return !memcmp((void*)(image + 0x506c3d0), "\xe9\x4b\x6d\xd6\xff", 5) &&
               !memcmp((void*)(image + 0x83d711), "\x48\x8b\x01\xff\x90\x60\x01\x00\x00\x48\x89\xc1"
                                                   "\xba\x3e\x9f\xcb\x63\xe8\x49\xc5\x59\x04", 22) &&
               !memcmp((void*)(image + 0x4dd9c70), "\x48\x83\xec\x28\xe8\x17\x00\x00\x00", 9) &&
               !memcmp((void*)(image + 0xa9f3b5), "\xc5\xfa\x10\x56\x68\x48\x8b\x4e\x40\xba\xf8\x02\xcf\x5e", 14) &&
               field<Address>(image, 0x662efa0) == image + 0xa9f3a0 &&
               field<Address>(image, 0x662efc0) == image + 0x4538dc0 &&
               !memcmp((void*)(image + 0x4538dc0), "\xb8\x3e\x9f\xcb\x63\xc3", 6);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool probeLayout() {
    if (!image || getGameVersion() != KEROSENE_GAME_BUILD) return false;
    __try {
        return !memcmp((void*)(image + 0x23713a7), "\xc5\xfa\x11\x05\xa9\x4f\x7d\x08", 8) &&
               !memcmp((void*)(image + 0x4fe416d), "\xc5\xf9\x6e\x15\xe3\x21\xb6\x05", 8) &&
               !memcmp((void*)(image + 0xa30374), "\xc4\x21\x7a\x11\x4c\x33\x68\x49\x81\xc6\x20\x01\x00\x00", 14) &&
               !memcmp((void*)(image + 0x3cfd7a0), "\xc5\xfa\x10\x42\x68\xc3", 6) &&
               !memcmp((void*)(image + 0x3d3c692), "\xe8\xb9\xcc\x45\x01\xc4\xc1\x7b\x10\x87\xd8\x00\x00\x00"
                                                   "\xc5\x3a\x58\x44\x24\x54", 20) &&
               !memcmp((void*)(image + 0x3d3c748), "\xc4\xe3\x79\x0a\xc0\x0b\xc5\xfa\x11\x84\x24\x88\x00\x00\x00", 15) &&
               !memcmp((void*)(image + 0x3d3c775), "\xc5\xfa\x10\x2d\xbb\x73\x43\x02", 8) &&
               !memcmp((void*)(image + 0x3d3c820), "\xc5\xfa\x10\x2d\x24\x27\xe8\x06\xc5\xf8\x2e\xe2"
                                                   "\xc5\xd2\x59\x2d\x98\xf2\x41\x02", 20) &&
               !memcmp((void*)(image + 0x3d3c5a2), "\x41\xf6\xc5\x04", 4) &&
               !memcmp((void*)(image + 0x3d3c91b), "\xc4\xe3\x79\x21\x05\xe7\xc2\x43\x02\x30\xc5\xf8\x28\x0d\xe3\xc2\x43\x02", 18) &&
               field<float>(image, 0x6173b38) == probe::oilFactor && field<float>(image, 0x615bacc) == probe::oilRate;
    } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}
probe::Direct directValues(const Car& car) {
    probe::Direct out;
    __try {
        out.outside = probe::range(field<float>(image, 0xab46358), -90.f, 80.f);
        out.frameStep = probe::range(field<float>(image, 0xabbef4c), 0.f, .5f);
        const auto drive = component(0x50572a0, car.ecs);
        if (!valid(drive) || field<Address>(drive, 0xf0) != car.engine) return out;
        const auto n = field<int>(drive, 0xec);
        if (n <= 0 || n > 16) return out;
        float load = 0.f, motor = 0.f;
        bool combustion = false;
        for (int i = 0; i < n; ++i) {
            const auto eng = car.engine + 0x120 * i;
            motor += field<float>(eng, 0x68);
            load += field<float>(eng, 0x44);
            combustion |= field<uint8_t>(eng, 0xed) == 0;
        }
        out.motor = probe::range(motor / n, -90.f, 350.f);
        out.load = probe::range(load, -100.f, 100.f);
        if (combustion) {
            const auto running = field<uint32_t>(drive, 0x10) & 4;
            out.voltage = probe::range(field<float>(image, running ? 0x6178c1c : 0x6178c0c), 1.f, 60.f);
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { return {}; }
    return out;
}
boost::Sample readBoost(const Car& car) {
    __try {
        const auto owner = component(0x506c3d0, car.ecs);
        if (!valid(owner)) return {};
        const auto table = field<Address>(owner, 0);
        if (!valid(table)) return {};
        const auto getter = field<Address>(table, 0x160);
        if (getter < image + 0x1000 || getter >= image + 0x5f41000) return {};
        const auto set = reinterpret_cast<Address (*)(Address)>(getter)(owner);
        if (!valid(set)) return {};
        using Find = Address (*)(Address, uint32_t);
        // joaat("turbo"), not the generic engine, a tuning slot or a shared
        // compressor update function. No pointers are reused on the next tick.
        const auto module = reinterpret_cast<Find>(image + 0x4dd9c70)(set, 0x63cb9f3e);
        if (!valid(module)) return {};
        return boost::verified(module, owner, field<Address>(module, 0x40), image + 0x662ef90,
                               field<Address>(module, 0), field<float>(module, 0x68));
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return {};
    }
}
} // namespace
probe::Direct engineProbe(const Car& car) {
    if (!image || !car.ecs || !valid(car.engine)) return {};
    static const bool ok = probeLayout();
    return ok ? directValues(car) : probe::Direct{};
}
boost::Sample turboSignal(const Car& car) {
    if (!car.ecs || !image) return {};
    static const bool supported = boostLayout();
    return supported ? readBoost(car) : boost::Sample{};
}
bool inspectCar(const Vehicle& v, Car& a, Input& in, const char*& why) {
    static const int ok = layout();
    if (ok != 1) {
        why = ok < 0 ? "Another gearbox mod is active. Restart without it." : "Unsupported game build or modified controls";
        return false;
    }
    vmods::Info obj;
    if (!vmods::inspect(v, &obj) || !read(obj, a, in)) {
        why = "Waiting for a supported vehicle";
        return false;
    }
    return true;
}
bool apply(Car& a, const Command& o, float multiplier) {
    __try {
        if (!same(a) || a.telemetryOnly() || component(0x4ec2d10, a.ecs) != a.control ||
            field<Address>(component(0x50572a0, a.ecs), 0xf0) != a.engine)
            return false;
        if (o.neutral) {
            if (!a.neutral) restoreDrive(a);
            hold(a);  // before the first write of this stretch: the stock values, for a hot reload
            // The tachometer and the vehicle mixer share a free-rev signal.
            // Keep it out of the physical engine, even when the car is rolling.
            a.touched = a.open = a.neutral = true;
            clutch(a.box, false);
            pedal(a.control, 0xEA0151DC00000000ull, 0.f);
            if (o.overrideBrake) pedal(a.control, 0x0E83633C00000000ull, o.brake);
            return true;
        }
        a.neutral = false;
        if (o.nativeDrive) {
            restoreDrive(a);
            // Yield the gearbox during a slide. A short ESC accelerator
            // cap still has to reach the game while this branch is active.
            if (o.escLimit && o.overrideGas && o.gas>=0.f && o.gas<1.f)
                pedal(a.control, 0xEA0151DC00000000ull, o.gas, std::clamp(o.tractionMs,20,55));
            return true;
        }
        const int lo = physical(a, o.lo), hi = physical(a, o.hi);
        if (lo < 0 || hi < lo || hi >= a.count) return false;
        Address t = a.box;
        int now = field<int>(t, 0xc4), target = field<int>(t, 0xcc);
        int gear = o.force ? physical(a, o.force) : std::clamp(now, lo, hi);
        if (gear < lo || gear > hi) return false;
        const Address ratios = field<Address>(t, 0x28);
        if (!valid(ratios)) return false;
        float drive = a.stockFinal * multiplier;
        const float effective = field<float>(ratios, 4 * gear) * drive;
        if (!std::isfinite(effective) || std::abs(effective) < .0001f || std::abs(effective) > 1000.f) return false;
        if (!a.touched) hold(a);
        a.touched = true;
        field<int>(t, 0xdc) = lo;
        field<int>(t, 0xd8) = hi;
        if (a.changedRatio || multiplier != 1.f) {
            field<float>(t, 0x78) = drive;
            a.changedRatio = multiplier != 1.f;
        }
        // When holding a gear, reject a conflicting target without repeatedly
        // resetting an already engaged clutch and re-applying its ratio.
        const bool pendingOnly = o.ownRange && gear==now && !o.force && (target<lo || target>hi);
        if(pendingOnly){
            field<int>(t,0xcc) = gear;
            field<float>(t,0x70) = 0.f;
        }
        const bool sync = !pendingOnly && (gear != now || o.force != 0 || target < lo || target > hi);
        if (sync) {
            field<int>(t, 0xc4) = gear;
            field<int>(t, 0xcc) = gear;
            field<float>(t, 0x70) = 0.f;
        }
        if (sync || multiplier != 1.f || a.factorChanged) field<float>(t, 0x84) = effective;
        a.factorChanged = multiplier != 1.f;
        if (o.disengage || a.open || sync) clutch(t, !o.disengage);
        a.open = o.disengage;
        if (o.rev >= 0 && o.rev <= 25000) field<float>(a.engine, 0x34) = o.rev / rpmPerRad;
        if (o.overrideGas) pedal(a.control, 0xEA0151DC00000000ull, o.gas, o.tractionMs ? o.tractionMs : 55);
        if (o.overrideBrake) pedal(a.control, 0x0E83633C00000000ull, o.brake);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool adopt(Car& a) {
    Handoff* h = handoff();
    if (!h || h->magic != kHandoffMagic || h->box != a.box || h->ecs != a.ecs || h->count != a.count ||
        h->first != a.first || h->reverse != a.reverse)
        return false;
    const LONG64 previous = h->owner;
    if (!previous || previous == self() || InterlockedCompareExchange64(&h->owner, self(), previous) != previous)
        return false;
    // The gearbox still has the other copy's limits: its stock values are the record's, and they go back as usual.
    a.stockLo = h->lo, a.stockHi = h->hi, a.stockFinal = h->final;
    a.touched = a.changedRatio = a.open = true;
    return true;
}
bool keepsRecord(const Car& a) {
    if (!a.touched) return false;  // nothing written (and no block opened from DllMain for nothing)
    Handoff* h = handoff();
    return h && h->owner == self() && h->box == a.box;
}
void release(Car& a) {
    if (a.touched) {
        __try {
            if (same(a)) restoreDrive(a);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
        letGo(a);  // the car is gone (deleted, despawned): nothing to put back, and nothing for the next copy either
    }
    a = {};
}
#else
probe::Direct engineProbe(const Car&) { return {}; }
boost::Sample turboSignal(const Car&) { return {}; }
bool inspectCar(const Vehicle&, Car&, Input&, const char*& why) {
    why = "Simulation";
    return false;
}
bool apply(Car&, const Command&, float) {
    return false;
}
void release(Car& a) {
    a = {};
}
bool adopt(Car&) { return false; }
bool keepsRecord(const Car&) { return false; }
#endif
#if !defined(_WIN32) || !defined(_MSC_VER) || defined(KEROSENE_NO_VEHICLE_AUDIO)
void sampleDashboard(uint32_t, probe::Packet& out, Ms& now, bool& installed) {
    out = {};
    installed = false;
    now = 0;
}
void effects(const Car&, float, float, float) {
}
bool emitterReady() {
    return false;
}
unsigned liftGap() { return 0; }
void soundTick(uint32_t, bool, bool) {
}
const char* turboState() { return soundState(); }
bool sound(const Car&, bool, tuning::Note) {
    return false;
}
const char* soundState() {
#if defined(KEROSENE_NO_VEHICLE_AUDIO)
    return "Vehicle audio unavailable in this build";
#else
    return "Simulation";
#endif
}
void shutdownSound() {
}
#endif
} // namespace drive
