// Kerosene - Wardrobe Anywhere (0.14.1, EXP; Solilord's pull request #206, written with Codex's help as its author says).
// Wardrobe > Wardrobe Anywhere opens the game's own wardrobe where you stand, as Jason or Lucia: its outfits and its
// vehicle trunk storage, the same screen a safehouse wardrobe opens, with nothing of Kerosene's own in between. It finds
// the story script's wardrobe controller in the script heap (the one story000 creates when the game loads, so it isn't
// only near a safehouse: D-E-N-U's report on the PR), prepares its provider once if needed, and calls the game's script
// function that starts a wardrobe session, on the story script's thread, with your position and your character.
// Build-specific: Xbox Series 1.0.2.1 only (the script-call entry's bytes checked first); the offsets agree with
// ViceHook's own patterns (script_call game+0x3DE1F10, young_space +0xABCE178, old_space +0xABCE1E8). Refused in a
// vehicle, as a non-story ped, while a switch, death or loading screen blocks you, or with a session already open;
// after an uncertain script call it stays off until the game restarts. No mission check is known: free roam only.
// Windows (MSVC) only: it reads the TLS slots and guards the call with SEH, which the Linux simulator can't build.
#include "kerosene.h"
#include "undo.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <intrin.h>
#include <vector>

namespace nativeWardrobe {
namespace {
// Verified against Xbox Series 1.0.2.1 / build 1794606036 under Vodka.
// These internal VM offsets are build-specific, not public SDK entry points.
constexpr uint32_t kBuild = 1794606036;
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
constexpr uint32_t kShared = 0x08D17348;
constexpr uint32_t kSharedStory = 0xC3607FD5;
constexpr uint64_t kObjectTypeMask = 0x00FFFFFFFFFFFFFFull;
constexpr uintptr_t kScriptCall = 0x3DE1F10;
constexpr uint32_t kStart = 0x167C57;
constexpr uint32_t kPrepareProvider = 0x65CCB5;
constexpr uintptr_t kProvider = 0x128;

template <typename T> T read(uintptr_t address) {
    T value{};
    if (address && !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address),
                                      &value, sizeof(value), nullptr)) return {};
    return value;
}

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

struct ScriptContext { uintptr_t thread = 0, shared = 0, root = 0; };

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

struct ControllerSearch {
    uintptr_t controller = 0;
    bool storyOwned = false;
};

ControllerSearch findController(uintptr_t image, ScriptContext script) {
    const auto type = typeRecord(script.shared, 0x1BFF, 0x3EDA3A7ABD0045D0ull);
    if (!type) return {};
    // story000:04F44D creates the controller and :050969 stores it in the story services object.
    const auto ownerType = typeRecord(importProgram(script.root, kSharedStory), 0x41A, 0xE9B5D96A49B84556ull);
    const auto oldHeap = allocation(read<uintptr_t>(image + 0xABCE1E8));
    const auto youngHeap = allocation(read<uintptr_t>(image + 0xABCE178));
    std::vector<uint64_t> block(32768);
    uintptr_t controller = 0;
    uintptr_t storyController = 0;
    unsigned controllers = 0;
    unsigned storyOwners = 0;
    unsigned readFailures = 0;
    size_t budget = 32 * 1024 * 1024;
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
                    if (ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(cursor),
                                          block.data(), amount, &copied)) {
                        for (size_t i = 0; i < copied / sizeof(uint64_t); ++i) {
                            const auto objectType = block[i] & kObjectTypeMask;
                            const auto object = cursor + i * sizeof(uint64_t);
                            if (objectType == type) {
                                ++controllers;
                                controller = object;
                            } else if (ownerType && objectType == ownerType) {
                                const auto owned = read<uintptr_t>(object + 0x88);
                                if (owned && (read<uint64_t>(owned) & kObjectTypeMask) == type) {
                                    ++storyOwners;
                                    storyController = owned;
                                }
                            }
                        }
                    } else ++readFailures;
                    cursor += amount;
                    budget -= amount;
                }
            }
            cursor = end;
        }
    }
    const auto selected = storyOwners == 1 ? storyController : controllers == 1 ? controller : 0;
    util::log("Wardrobe Anywhere: controllers=%u storyOwners=%u provider=%d budgetExhausted=%d readFailures=%u",
              controllers, storyOwners, selected && read<uintptr_t>(selected + kProvider) ? 1 : 0,
              budget ? 0 : 1, readFailures);
    if (!budget || readFailures || storyOwners > 1) return {};
    return {selected, storyOwners == 1};
}

struct FunctionRef { uint32_t offset, padding; uintptr_t program; };
using ScriptCall = void (*)(void*, FunctionRef*, uint32_t, const uint64_t*, uint64_t*, uint32_t);
bool vmUncertain = false;

bool callOnStoryScript(uintptr_t entry, ScriptContext context, FunctionRef* function,
                       uint32_t count, const uint64_t* arguments, uint32_t returns, uint64_t* result) {
    auto* state = reinterpret_cast<uint8_t*>(context.thread + 0x10);
    volatile uint8_t previous = 0;
    volatile bool saved = false;
    __try {
        previous = *state;
        saved = true;
        *state = 1;
        reinterpret_cast<ScriptCall>(entry)(reinterpret_cast<void*>(context.thread), function, count,
                                            arguments, result, returns);
        const bool returned = *state == 2;
        *state = previous;
        vmUncertain = !returned;
        return returned;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        if (saved) *state = previous;
        vmUncertain = true;
        logLine("[Aerosine] Wardrobe Anywhere: script VM call faulted");
        return false;
    }
}

bool compatibleEntry(uintptr_t address) {
    constexpr std::array<uint8_t, 21> prefix{0x41,0x57,0x41,0x56,0x41,0x54,0x56,0x57,0x55,0x53,
                                            0x48,0x83,0xEC,0x30,0x48,0x8B,0x41,0x08,0x48,0x89,0xCE};
    return read<std::array<uint8_t, 21>>(address) == prefix;
}
uintptr_t g_controller = 0, g_controllerType = 0;
double g_opened = -1e9;
}  // namespace

// 0.15.0: is the game's wardrobe open, by Wardrobe Anywhere or by the game itself? Only asked while an addon dresses a lead. Four
// reads in 0.25 s. The controller is looked for (a search in the script heap) when it isn't where it was, and now and then
// while a session is on, since what's left of a moved one would stay "open".
bool session() {
    static bool on = false;
    static double next = 0, findAt = 0;
    static Ped who;
    const double now = util::now();
    // Another character or a loaded save: the controller can be a new one, and the old one's memory still look like it
    if (const Ped me = game::me(); game::exists(me) && !(me == who)) who = me, g_controller = 0, findAt = 0, on = false;
    if (now < g_opened + 5) return findAt = 0, on = true;  // it's starting
    if (now < next) return on;
    next = now + 0.25;
    const auto there = [] { return g_controller && (read<uint64_t>(g_controller) & kObjectTypeMask) == g_controllerType; };
    if (now >= findAt && (on || !there())) {
        findAt = now + 30;
        const auto image = reinterpret_cast<uintptr_t>(getGameBase());
        const auto script = image && getGameVersion() == kBuild ? currentStoryScript() : ScriptContext{};
        if (const auto type = typeRecord(script.shared, 0x1BFF, 0x3EDA3A7ABD0045D0ull)) {
            if (const auto found = findController(image, script).controller) g_controller = found, g_controllerType = type;
            else if (!on) findAt = now + 300;  // the search takes a while, and it isn't there
        }
    }
    return on = there() && (read<uintptr_t>(g_controller + 0x68) || read<uintptr_t>(g_controller + 0x130));
}

void open() {
    const auto me = game::me();
    if (vmUncertain) return util::notify("Wardrobe Anywhere: restart the game before retrying");
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    if (!image || getGameVersion() != kBuild || !compatibleEntry(image + kScriptCall))
        return util::notify("Wardrobe Anywhere: unsupported game build");
    if (!game::exists(me) || game::basePed() != me || game::exists(game::vehicle()))
        return util::notify("Wardrobe Anywhere: use Jason or Lucia on foot in free roam");
    // Reuse the existing, known-native guard for death, character switching, fading and vehicles.
    // No reliable mission-state check is known here; use this experimental action in free roam only.
    // 0.14.1: says why (a loading screen, a switch...), as the Model Changer does, not only "wait"
    if (const char* why = game::npcSwitchBlocked())
        return util::notify("Wardrobe Anywhere: %s", i18n::tr(why).c_str());
    const auto character = uint32_t(PLAYER::VI_GET_PLAYER_CHARACTER_HASH(0));
    if (character != kJason && character != kLucia)
        return util::notify("Wardrobe Anywhere: use Jason or Lucia on foot in free roam");
    const auto storyPed = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(character));
    if (!game::exists(storyPed) || storyPed != me)
        return util::notify("Wardrobe Anywhere: the story character is not ready");
    // 0.15.0: it can save what they wear, and that must not be an addon's
    undo::playerDresses();
    if (!undo::ownLook()) return util::notify("Wardrobe Anywhere: your own clothes are coming back on first. Try again in a moment");
    const auto script = currentStoryScript();
    if (!script.shared) return util::notify("Wardrobe Anywhere: the story script is not ready");
    const auto search = findController(image, script);
    auto controller = search.controller;
    if (!controller)
        return util::notify("Wardrobe Anywhere: the wardrobe controller is not ready");
    if (read<uintptr_t>(controller + 0x68) || read<uintptr_t>(controller + 0x130))
        return util::notify("Wardrobe Anywhere: a wardrobe session is already active");

    const auto position = game::coords(me);
    const auto heading = game::heading(me);
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z) || !std::isfinite(heading))
        return util::notify("Wardrobe Anywhere: player position unavailable");

    if (!read<uintptr_t>(controller + kProvider)) {
        if (!search.storyOwned) return util::notify("Wardrobe Anywhere: the wardrobe controller is not ready");
        // shared:85514E calls this initializer with true before a wardrobe interaction.
        FunctionRef prepare{kPrepareProvider, 0, script.shared};
        const uint64_t prepareArgs[]{controller, 1};
        uint64_t ready = 0;
        if (!callOnStoryScript(image + kScriptCall, script, &prepare, 2, prepareArgs, 1, &ready))
            return util::notify("Wardrobe Anywhere: the script call failed; restart the game");
        util::log("Wardrobe Anywhere: story provider initialized, ready=%d", ready ? 1 : 0);
        // Preparing may allocate in the moving VM heap. Resolve the owner again before using the controller.
        if (!ready) return util::notify("Wardrobe Anywhere: the wardrobe controller is not ready");
        const auto refreshed = findController(image, script);
        if (!refreshed.storyOwned || !read<uintptr_t>(refreshed.controller + kProvider))
            return util::notify("Wardrobe Anywhere: the wardrobe controller is not ready");
        controller = refreshed.controller;
    }
    // The controller copies six VM cells and sets bit 0x80 in the second word of cell 2.
    // Stock wardrobe traces on this build agree on the non-spatial words except word 6,
    // which is the persistent-character hash of the active lead (Jason or Lucia).
    const std::array<float, 5> location{position.x, position.y, position.z, position.x, heading};
    std::array<uint32_t, 12> payload{0, 0, 0, 0, 0, 0x52, character, 0xA5B6815E,
                                     0x2E2FE61D, 0x402D9168, 0xBEB3B646, 0};
    std::memcpy(payload.data(), location.data(), sizeof(location));
    uint64_t args[9]{controller, 2};
    std::memcpy(args + 2, payload.data(), sizeof(payload));  // argument 8 stays null, selecting the game's task creation path
    uint64_t result{};
    FunctionRef function{kStart, 0, script.shared};
    g_controller = controller, g_controllerType = read<uint64_t>(controller) & kObjectTypeMask, g_opened = util::now();
    if (!callOnStoryScript(image + kScriptCall, script, &function, 9, args, 1, &result))
        return util::notify("Wardrobe Anywhere: the script call failed; restart the game");
    logLine("[Aerosine] Wardrobe Anywhere: wardrobe initialization returned");
    ui::close();
}
}  // namespace nativeWardrobe
#else
namespace nativeWardrobe {
void open() { util::notify("Wardrobe Anywhere: unsupported game build"); }  // the simulator
bool session() { return false; }
}  // namespace nativeWardrobe
#endif
