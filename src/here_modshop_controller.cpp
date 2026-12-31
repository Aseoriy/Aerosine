// Kerosene - Mod Shop Anywhere: the mod shop menu's controller. The game only has one near a mod shop.
#include "here_modshop.h"
#include "script_heap.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <cstring>
#include <iterator>
#include <unordered_map>

namespace nativeWardrobe {
namespace {
constexpr uint32_t kVccIndex = 0x49EA;
constexpr uint64_t kVccHash = 0xA5BEC3F8F6B65BA6ull;
// The controller only exists near a mod shop (the world shop script makes it, 9866AF61:3BDD). Elsewhere we make one the same way:
// five small services of its own, the rest are the story's, then the game's own maker 0x78DC50.
using NewObj = void (*)(uint64_t* out, uintptr_t type);
constexpr uintptr_t kNewObj = 0x7CD470;
uint64_t newObject(uintptr_t image, uintptr_t type) {
    uint64_t out = 0;
    __try {
        reinterpret_cast<NewObj>(image + kNewObj)(&out, type);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        vmUncertain = true;
        return 0;
    }
    return out;
}
// The story's scope that holds the barber's controller, and the story's own context, which the services want (most of the scope's
// components hold it): 89C { +8: 47 { +8: 187 { +8: the array of components } } }
struct Scope { uintptr_t at = 0; uint64_t context = 0; uintptr_t program = 0; };
Scope storyScope(uintptr_t image, ScriptContext script, uintptr_t barber) {
    Scope found;
    found.program = read<uintptr_t>(uintptr_t(read<uint64_t>(read<uintptr_t>(barber + 0x18)) & kObjectTypeMask) + 0x50);
    unsigned n = 0;
    std::vector<uintptr_t> scopes;
    findOfType(image, script, 0x89C, 0xFE6A149559940832ull, &n, &scopes, found.program);
    const auto contextType = typeRecord(script.shared, 0x2337, 0x4F2AAAA52122C01Full);
    for (const auto s : scopes) {
        const auto list = read<uintptr_t>(read<uintptr_t>(s + 8) + 8), arr = list ? read<uintptr_t>(list + 8) : 0;
        const auto count = arr ? (std::min)(read<uint32_t>(arr + 8), 4096u) : 0u;
        const auto component = [arr](uint32_t i) { return read<uintptr_t>(arr + 0x28 + 8ull * i); };
        for (uint32_t i = 0; i < count; ++i) if (component(i) == barber) found.at = s;
        if (found.at != s) continue;
        for (uint32_t i = 0; i < count && contextType && !found.context; ++i)
            for (const int at : {8, 0x10}) {
                const auto x = component(i) ? read<uintptr_t>(component(i) + at) : 0;
                if (x > 0x10000 && !(x & 7) && isOfType(x, contextType)) found.context = x;
            }
    }
    util::log("vcc: %u scopes, the story's %llX, context %llX", n, (unsigned long long)found.at, (unsigned long long)found.context);
    return found;
}
// The services: type, where each holds the context, and its own start, which signs it up with the context.
struct Service { uint32_t index; uint64_t hash; int first, second; uint32_t begin; };
constexpr Service kServices[] = {{0x1A8, 0x039383F4159C45F0ull, 8, 0x18, 0x5FEF74},
                                 {0x3936, 0x8093B61158987181ull, 8, 0x18, 0x6D2001},
                                 {0x5259, 0xB8762006EA4143F1ull, 8, 0x10, 0x42E738},
                                 {0x186C, 0x37294FB0C79A3A59ull, 8, 0x58, 0x6516B8},
                                 {0x5811, 0xC4D57666847767D7ull, 8, 0x10, 0x72996C}};
uint64_t makeService(uintptr_t image, ScriptContext script, const Service& s, uint64_t context) {
    const auto type = typeRecord(script.shared, s.index, s.hash);
    const uint64_t made = type ? newObject(image, type) : 0;
    if (!made) return util::log("vcc: service %X not made", s.index), 0;
    write64(made + s.first, context);
    write64(made + s.second, context);
    uint64_t r[4] = {};
    FunctionRef begin{s.begin, 0, script.shared};
    if (!callOnStoryScript(script, &begin, 1, &made, 0, r)) return util::log("vcc: service %X did not start", s.index), 0;
    return made;
}
uintptr_t vccMake(uintptr_t image, ScriptContext script) {
    constexpr uint8_t code[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8D, 0x5C, 0x24, 0x28, 0x48, 0x89, 0xCE};
    if (memcmp(reinterpret_cast<const void*>(image + kNewObj), code, sizeof code)) return util::log("vcc: newobj isn't there"), 0;
    unsigned n = 0;
    const auto barber = findOfType(image, script, kBarberIndex, kBarberHash, &n);
    if (!barber || n != 1) return util::log("vcc: %u barber controllers", n), 0;
    const Scope scope = storyScope(image, script, barber);
    if (!scope.at || !scope.context) return 0;
    uint64_t made[std::size(kServices)] = {};
    for (size_t i = 0; i < std::size(kServices); ++i)
        if (!(made[i] = makeService(image, script, kServices[i], scope.context))) return 0;
    // (the maker would add the controller to the scope of its first argument; with the scope itself it leaves that to us)
    const auto p36 = read<uint64_t>(barber + 0x98), p5d = read<uint64_t>(barber + 0xA8), p5e = read<uint64_t>(barber + 0xB0);
    const uint64_t args[10] = {scope.at, p36, p5d, p5e, made[4], made[4], made[1], made[2], made[3], made[0]};
    uint64_t r[4] = {};
    FunctionRef make{0x78DC50, 0, script.shared};
    if (!callOnStoryScript(script, &make, 10, args, 1, r)) return util::log("vcc: the maker failed"), 0;
    // the list keeps it alive and the story runs it with the other components (187 2BCF501C40424374: add)
    const uint64_t list = read<uint64_t>(read<uintptr_t>(scope.at + 8) + 8), ctl = r[0];
    const auto before = read<uint32_t>(list + 0x10);
    g_vccPlace.list = list;
    const uint64_t two[2] = {list, ctl};
    FunctionRef add{0x22047, 0, scope.program};
    const bool ok = callOnStoryScript(script, &add, 2, two, 0, r);
    util::log("vcc: made %llX, added %d (%u -> %u components)", (unsigned long long)ctl, ok, before, read<uint32_t>(list + 0x10));
    return ok ? ctl : 0;
}
}  // namespace
// Our controller, found again in the list (the collector moves young objects)
uintptr_t vccInList(uintptr_t image, ScriptContext script, bool* old) {
    const auto rec = typeRecord(script.shared, kVccIndex, kVccHash);
    const auto arr = g_vccPlace.list ? read<uintptr_t>(g_vccPlace.list + 8) : 0;
    const auto n = arr ? (std::min)(read<uint32_t>(arr + 8), 4096u) : 0u;
    for (uint32_t i = n; rec && i-- > 0;) {
        const auto o = read<uintptr_t>(arr + 0x28 + 8 * i);
        if (!o || (read<uint64_t>(o) & kObjectTypeMask) != rec) continue;
        *old = scriptheap::settled(o, read<uintptr_t>(image + scriptheap::kYoungAt));
        return o;
    }
    return 0;
}
namespace {
// The flow manager (B1424161: F1D 9EEFDE7EF99DC8C8) of the story, which runs every controller in its array (+0x80): the one with the barber's
uintptr_t flowManager(uintptr_t image, uintptr_t barber) {
    const auto old = allocation(read<uintptr_t>(image + 0xABCE1E8));
    std::vector<uint64_t> b(32768);
    std::unordered_map<uintptr_t, bool> isManager;  // a few hundred types, asked about for every object there is
    MEMORY_BASIC_INFORMATION r{};
    for (auto cur = old; VirtualQuery(reinterpret_cast<const void*>(cur), &r, sizeof r) && reinterpret_cast<uintptr_t>(r.AllocationBase) == old;) {
        const auto end = reinterpret_cast<uintptr_t>(r.BaseAddress) + r.RegionSize;
        if (r.State == MEM_COMMIT && r.Protect == PAGE_READWRITE)
            for (; cur < end; cur += b.size() * 8) {
                SIZE_T got = 0;
                ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(cur), b.data(), (std::min)(size_t(end - cur), b.size() * 8), &got);
                for (size_t i = 0; i < got / 8; ++i) {
                    const auto t = uintptr_t(b[i] & kObjectTypeMask);
                    if ((b[i] >> 32) == 0 || t < 0x10000 || (b[i] & 7)) continue;
                    auto is = isManager.find(t);
                    if (is == isManager.end()) is = isManager.emplace(t, read<uint64_t>(t + 0x10) == 0x9EEFDE7EF99DC8C8ull && typeOk(t)).first;
                    if (!is->second) continue;
                    const auto arr = read<uintptr_t>(cur + i * 8 + 0x80);
                    const auto cnt = arr ? read<uint32_t>(arr + 8) : 0;
                    for (uint32_t k = 0; k < cnt && k < 4096; ++k) if (read<uintptr_t>(arr + 0x28 + 8ull * k) == barber) return cur + i * 8;
                }
            }
        cur = end;
    }
    return 0;
}
}  // namespace
bool vccEnlist(uintptr_t image, ScriptContext script, uintptr_t ctl) {
    unsigned n = 0;
    if (g_vccPlace.slot && read<uintptr_t>(g_vccPlace.slot) == ctl) return true;
    // Looking for them reads the whole script heap (some 40 ms, one long frame): once for each story session, then they are only checked
    static struct { uintptr_t thread, list, barber, manager; } s_known{};
    const auto holds = [](uintptr_t manager, uintptr_t barber) {
        const auto arr = read<uintptr_t>(manager + 0x80);
        const auto cnt = arr ? (std::min)(read<uint32_t>(arr + 8), 4096u) : 0u;
        for (uint32_t k = 0; k < cnt; ++k) if (read<uintptr_t>(arr + 0x28 + 8ull * k) == barber) return true;
        return false;
    };
    const bool known = s_known.manager && s_known.thread == script.thread && s_known.list == g_vccPlace.list &&
                       isOfType(s_known.barber, typeRecord(script.shared, kBarberIndex, kBarberHash)) &&
                       read<uint64_t>(uintptr_t(read<uint64_t>(s_known.manager) & kObjectTypeMask) + 0x10) == 0x9EEFDE7EF99DC8C8ull && holds(s_known.manager, s_known.barber);
    if (!known) {
        s_known = {script.thread, g_vccPlace.list, findOfType(image, script, kBarberIndex, kBarberHash, &n), 0};
        if (!s_known.barber) return false;
        s_known.manager = flowManager(image, s_known.barber);
    }
    const auto barber = s_known.barber, manager = s_known.manager;
    if (!manager) return util::log("vcc: no manager"), false;
    const auto arr = read<uintptr_t>(manager + 0x80);
    const auto cnt = read<uint32_t>(arr + 8);
    util::log("vcc: manager %llX, %u of %u", (unsigned long long)manager, cnt, read<uint32_t>(arr + 0xC));
    // Its tables are built for exactly these controllers, so ours borrows the barber's place while it runs
    for (uint32_t k = 0; k < cnt; ++k) {
        const auto at = arr + 0x28 + 8 * k;
        if (read<uintptr_t>(at) != barber) continue;
        if (!read<uint64_t>(ctl + 0x60)) write64(ctl + 0x60, read<uint64_t>(barber + 0x60));  // the manager's listener: one for all its controllers
        write64(at, ctl);
        g_vccPlace.slot = at; g_vccPlace.was = barber;
        util::log("vcc: in the barber's place, %u", k);
        break;
    }
    return true;
}
void vccDismiss() {
    if (g_vccPlace.slot && g_vccPlace.was && read<uintptr_t>(g_vccPlace.slot) == g_vccCtl) write64(g_vccPlace.slot, g_vccPlace.was);
    g_vccPlace.slot = g_vccPlace.was = 0;
}
bool vccReady(uintptr_t image, ScriptContext script) {
    if (read<uint64_t>(uintptr_t(read<uint64_t>(g_vccPlace.list) & kObjectTypeMask) + 0x10) != 0x2BCF501C40424374ull) g_vccPlace.list = 0;  // another story session
    bool old = false;
    return vccInList(image, script, &old) || vccMake(image, script);
}
}  // namespace nativeWardrobe
#endif
