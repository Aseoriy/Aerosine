// Kerosene - the game's script machine, for the Here menus, Wardrobe Anywhere and Make It My Personal Vehicle: the story script and the shared program it runs, objects of
// a type in the script heap, a function called on the story's thread, numbers in the shared program's code changed for a while.
// Xbox Series 1.0.2.1 only; every place is checked before it is touched.
#include "here.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <array>
#include <cstring>
#include <intrin.h>

namespace nativeWardrobe {
namespace {
constexpr uint32_t kShared = 0x08D17348;
constexpr uintptr_t kScriptCall = 0x3DE1F10;
using ScriptCall = void (*)(void*, FunctionRef*, uint32_t, const uint64_t*, uint64_t*, uint32_t);
}  // namespace
uintptr_t importProgram(uintptr_t root, uint32_t name) {
    if (read<uint32_t>(root + 0x10) == name) return root;
    const auto table = read<uintptr_t>(root + 0x148);
    const auto count = read<uint32_t>(root + 0x144);
    if (!table || count > 512) return 0;
    for (uint32_t i = 0; i < count; ++i) {
        const auto entry = table + 24ull * i;
        if (read<uint32_t>(entry + 8) != name) continue;
        const auto program = read<uintptr_t>(entry);
        if (read<uint32_t>(program + 0x10) == name) return program;
    }
    return 0;
}
ScriptContext currentStoryScript() {
    const auto slots = __readgsqword(0x58);
    if (!slots) return {};
    for (unsigned i = 0; i < 128; ++i) {
        const auto block = read<uintptr_t>(slots + i * sizeof(uintptr_t));
        if (!block) continue;
        const auto thread = read<uintptr_t>(block + 0x1478);
        if (!thread) continue;
        const auto root = read<uintptr_t>(thread + 0x20);
        const auto shared = importProgram(root, kShared);
        if (!shared || read<uint32_t>(shared + 0x24) != 0x07AF8090 ||
            read<uint32_t>(shared + 0xF8) != 0x009D2547) continue;
        if (importProgram(root, 0x17CA1D94) && importProgram(root, 0x0E8E47D1)) return {thread, shared, root};
    }
    return {};
}
uintptr_t allocation(uintptr_t ptr) {
    MEMORY_BASIC_INFORMATION region{};
    return ptr && VirtualQuery(reinterpret_cast<const void*>(ptr), &region, sizeof(region))
           ? reinterpret_cast<uintptr_t>(region.AllocationBase) : 0;
}
uintptr_t typeRecord(uintptr_t program, uint32_t index, uint64_t hash) {
    if (!program) return 0;
    const auto table = read<uintptr_t>(program + 0x30);
    if (!table || read<uint32_t>(program + 0x28) <= index) return 0;
    const auto type = table + 0x88ull * index;
    return read<uint64_t>(type + 0x10) == hash && read<uint32_t>(type + 0x1C) == index &&
           read<uintptr_t>(type + 0x50) == program ? type : 0;
}
bool typeOk(uintptr_t rec) {  // a type's record of any program
    if (rec < 0x10000 || (rec & 7)) return false;
    const auto prog = read<uintptr_t>(rec + 0x50);
    return prog > 0x10000 && typeRecord(prog, read<uint32_t>(rec + 0x1C), read<uint64_t>(rec + 0x10)) == rec;
}
uintptr_t findOfType(uintptr_t image, ScriptContext script, uint32_t index, uint64_t hash, unsigned* count,
                     std::vector<uintptr_t>* all, uintptr_t program, bool* whole) {
    const auto type = typeRecord(program ? program : script.shared, index, hash);
    *count = 0;
    if (!type) return 0;
    const auto oldHeap = allocation(read<uintptr_t>(image + 0xABCE1E8));
    const auto youngHeap = allocation(read<uintptr_t>(image + 0xABCE178));
    std::vector<uint64_t> block(32768);
    uintptr_t found = 0;
    size_t budget = 64 * 1024 * 1024;
    bool unread = false;
    for (const auto heap : {oldHeap, youngHeap == oldHeap ? uintptr_t(0) : youngHeap}) {
        if (!heap) continue;
        MEMORY_BASIC_INFORMATION region{};
        auto cursor = heap;
        while (budget && VirtualQuery(reinterpret_cast<const void*>(cursor), &region, sizeof(region)) &&
               reinterpret_cast<uintptr_t>(region.AllocationBase) == heap) {
            const auto end = reinterpret_cast<uintptr_t>(region.BaseAddress) + region.RegionSize;
            if (end <= cursor) break;
            if (region.State == MEM_COMMIT && region.Protect == PAGE_READWRITE) {
                while (cursor < end && budget) {
                    const auto amount = (std::min)({end - cursor, budget, block.size() * sizeof(uint64_t)});
                    SIZE_T copied = 0;
                    if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(cursor), block.data(), amount, &copied)) {
                        for (size_t i = 0; i < copied / sizeof(uint64_t); ++i)
                            if ((block[i] & kObjectTypeMask) == type) {
                                ++*count;
                                found = cursor + i * sizeof(uint64_t);
                                if (all && all->size() < 64) all->push_back(found);
                            }
                    } else unread = true;
                    cursor += amount;
                    budget -= amount;
                }
            }
            cursor = end;
        }
    }
    if (whole) *whole = budget && !unread;
    return found;
}
bool callOnStoryScript(ScriptContext context, FunctionRef* function,
                       uint32_t count, const uint64_t* arguments, uint32_t returns, uint64_t* result) {
    if (vmUncertain) return false;
    auto* state = reinterpret_cast<uint8_t*>(context.thread + 0x10);
    volatile uint8_t previous = 0;
    volatile bool saved = false;
    __try {
        previous = *state;
        saved = true;
        *state = 1;
        reinterpret_cast<ScriptCall>(reinterpret_cast<uintptr_t>(getGameBase()) + kScriptCall)(reinterpret_cast<void*>(context.thread), function, count, arguments, result, returns);
        const bool returned = *state == 2;
        *state = previous;
        vmUncertain = !returned;
        return returned;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (saved) *state = previous;
        vmUncertain = true;
        logLine("[Aerosine] Here: script VM call faulted");
        return false;
    }
}
bool scriptCallReady() {
    constexpr std::array<uint8_t, 21> prefix{0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,
                                            0x48,0x83,0xEC,0x30,0x48,0x8B,0x41,0x08,0x48,0x89,0xCE};
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    return image && getGameVersion() == kBuild && read<std::array<uint8_t, 21>>(image + kScriptCall) == prefix;
}
bool callShared(uint32_t offset, std::initializer_list<uint64_t> arguments, uint32_t returns, uint64_t* result) {
    const auto script = currentStoryScript();
    if (!script.shared || vmUncertain) return false;
    uint64_t none = 0;
    FunctionRef f{offset, 0, script.shared};
    return callOnStoryScript(script, &f, uint32_t(arguments.size()), arguments.begin(), returns, result ? result : &none);
}
bool write64(uintptr_t at, uint64_t v) { return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(at), &v, 8, nullptr) != 0; }
namespace {
// The operand bytes are encoded: e[k] = (value byte * 0x65) ^ key[k] (0x65 = 1 / 0x6D mod 256).
uint32_t vmOperand(uint32_t v) {
    static const uint8_t key[4] = {0x85, 0x94, 0xA7, 0xB6};
    uint32_t e = 0;
    for (int k = 0; k < 4; ++k) e |= uint32_t(uint8_t(uint8_t(v >> (8 * k)) * 0x65) ^ key[k]) << (8 * k);
    return e;
}
bool codeWrite(uintptr_t at, uint32_t v) {
    DWORD old = 0, tmp = 0;
    if (!VirtualProtect(reinterpret_cast<void*>(at), 4, PAGE_READWRITE, &old)) return false;
    memcpy(reinterpret_cast<void*>(at), &v, 4);
    VirtualProtect(reinterpret_cast<void*>(at), 4, old, &tmp);
    return true;
}
std::vector<CodeSet*> g_codeSets;  // ours just now
void codeSetsOff() { while (!g_codeSets.empty()) g_codeSets.back()->off(); }
}  // namespace
bool CodeSet::put(const CodeValue& v, uint32_t was, uint32_t now) const {
    const uint32_t mask = v.byte ? 0xFFu : ~0u, here = read<uint32_t>(code + v.at);
    return ((here ^ vmOperand(was)) & mask) == 0 && codeWrite(code + v.at, (here & ~mask) | (vmOperand(now) & mask));
}
bool CodeSet::change(size_t i, uint32_t now) {
    if (!code || i >= values.size()) return false;
    CodeValue& v = values[i];
    if (v.ours == now) return true;
    if (!put(v, v.ours, now)) return false;
    v.ours = now;
    return true;
}
void CodeSet::off() {
    if (!code) return;
    bool ok = true;
    for (const auto& v : values) ok &= put(v, v.ours, v.theirs);
    code = 0;
    g_codeSets.erase(std::remove(g_codeSets.begin(), g_codeSets.end(), this), g_codeSets.end());
    util::log("Here: %s: the game's own again%s", what, ok ? "" : " (NOT all)");
}
bool CodeSet::on(uintptr_t shared) {
    static const bool s_unload = util::onPluginUnload(&codeSetsOff);
    if (!s_unload) return util::log("Here: %s: left alone, this ViceHook can't tell before a reload (nothing would put them back)", what), false;
    off();
    code = shared ? read<uintptr_t>(shared + 0xE8) : 0;
    if (!code) return false;
    for (const auto& v : values)
        if (!put(v, v.theirs, v.theirs)) {
            code = 0;
            return util::log("Here: %s: %X isn't what 1.0.2.1 has, all left alone", what, v.at), false;
        }
    g_codeSets.push_back(this);
    bool ok = true;
    for (const auto& v : values) ok &= put(v, v.theirs, v.ours);
    if (!ok) return off(), false;
    util::log("Here: %s: ours", what);
    return true;
}
}  // namespace nativeWardrobe
#endif
