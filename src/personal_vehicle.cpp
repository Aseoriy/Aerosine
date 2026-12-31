// Kerosene - Make It My Personal Vehicle (EXP; fraustiz's #419). Vehicle > Make It My Personal Vehicle hands the vehicle you're driving to the
// story's vehicle manager, as the lead you play, so the game itself makes it the personal vehicle: no garage value is written here, and only
// one function that changes something is called, once (register, 0x3B079C). The manager is a field of the story services object (the one
// Wardrobe Anywhere finds).
// The game keeps two records: the vehicle equipped in the lead's garage and the one the story follows. Registering sets both, but the
// second can be left behind, so the garage is read again until both name this vehicle: Kerosene only waits for it. Never call the game's own
// function that sets the second one (0x3A1A82) again: in fraustiz's four tests in game the vehicle was gone right after it, until a save was loaded.
// A lead who has a personal vehicle is only given another after a second press, and whether the garage still lists the first is looked at after.
// The functions and layouts were found by the scripthook-vi project; this code is Kerosene's own.
// Xbox Series 1.0.2.1 only (here_script.cpp).
#include "here.h"
#include "personal_vehicle_rules.h"

#if defined(_WIN32) && defined(_MSC_VER)
namespace personalVehicle {
namespace {
using namespace nativeWardrobe;

constexpr uint32_t kSharedStory = 0xC3607FD5, kSharedProgram = 0x08D17348;
constexpr uint32_t kVehicles = 0x0E8E47D1;  // the story's vehicle program
constexpr uint32_t kLists = 0xB6CB0CEB, kItems = 0x48391B87;
constexpr int kSerialDecor = 0x45EEBD7D;
constexpr uint32_t kReason = 0x8DDD3E99;
constexpr DWORD kPollMs = 500;
constexpr double kConfirmFor = 15.0;

bool g_running = false;
struct { Vehicle car; uint32_t key = 0; double until = 0; } g_confirm;  // what the next press says yes to

uint32_t playing() { const int w = game::lead(); return w == 1 ? kJason : w == 0 ? kLucia : 0; }
const char* blocked() {  // game::npcSwitchBlocked without its on-foot rule, and no missions
    if (!game::exists(game::me()) || ENTITY::IS_ENTITY_DEAD(game::me())) return "the story character is not ready";
    if (STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return "Wait for the character switch to finish";
    if (CAM::IS_SCREEN_FADED_OUT()) return "Wait for the loading screen to finish";
    if (weatherfix::missionNow() == 1) return "not in a mission or activity";
    return nullptr;
}
bool driving(const Vehicle& v) { return game::driverSeat() && game::vehicle() == v; }
// Only cars, trucks and motorcycles were seen to work.
bool suits(const Vehicle& v) {
    const uint64_t m = game::modelOf(v);
    for (const uint64_t is : {0xA48BC4EA86630383ull, 0x6241EB3F464A92E9ull, 0x535078529427C5E3ull, 0x3E120E8B03F73707ull, 0xB9874E62FB539C94ull,
                              0xD7CA5AE9D45F5198ull})  // IS_THIS_MODEL_A_BOAT, _HELI, _PLANE, _TRAIN, _JETSKI, _BICYCLE
        if (!game::nativeOk(is) || (vh::invoke<uint64_t>(is, m) & 0xFF) != 0) return false;
    return m != 0;
}
uint32_t serialOf(const Vehicle& v) {
    const int serial = DECORATOR::DECOR_GET_INT(v, kSerialDecor);
    return serial == -1 ? 0 : uint32_t(serial);
}
// An object of type `index` of the program named `program`.
bool isType(uintptr_t object, uint32_t program, uint32_t index) {
    const auto type = uintptr_t(read<uint64_t>(object) & kObjectTypeMask);
    return typeOk(type) && read<uint32_t>(type + 0x1C) == index && read<uint32_t>(read<uintptr_t>(type + 0x50) + 0x10) == program;
}

struct ItemId {
    uint64_t a = 0, b = 0;
    bool valid() const { return a || b; }
};
struct Garage {
    bool readable = false;
    uint32_t equipped = 0, tracked = 0;
    std::vector<uint32_t> all;    // every vehicle of the lead's
};

struct Session {
    uintptr_t image = 0;
    ScriptContext script;
    uint32_t key = 0;

    bool call(uint32_t program, uint32_t offset, std::initializer_list<uint64_t> args, uint64_t* result = nullptr, uint32_t returns = 0) const {
        const auto owner = importProgram(script.root, program);
        if (!owner) return util::log("Personal Vehicle: program %08X isn't loaded", program), false;
        if (vmUncertain) return false;
        FunctionRef function{offset, 0, owner};
        uint64_t none[8] = {};
        return callOnStoryScript(script, &function, uint32_t(args.size()), args.begin(), returns, result ? result : none);
    }
    bool serves(uintptr_t manager) const { return isType(manager, kVehicles, 0x4D1) && read<uint32_t>(manager + 0x124) == key; }

    // This lead's vehicle manager; 0 when it isn't there or more than one could be it.
    uintptr_t manager() const {
        unsigned count = 0;
        bool whole = false;
        std::vector<uintptr_t> all;
        findOfType(image, script, 0x41A, 0xE9B5D96A49B84556ull, &count, &all, importProgram(script.root, kSharedStory), &whole);
        uintptr_t found = 0;
        bool several = false;
        for (const auto services : all) {
            auto candidate = read<uintptr_t>(services + 0x58);
            for (uintptr_t at = 8; !serves(candidate) && at < 0x200; at += 8) candidate = read<uintptr_t>(services + at);
            if (!serves(candidate)) continue;
            several |= found && found != candidate;
            found = candidate;
        }
        whole &= count == all.size();
        if (!found || several || !whole)
            util::log("Personal Vehicle: manager not usable (services %u, found %d, several %d, whole %d)", count, found ? 1 : 0, several ? 1 : 0, whole ? 1 : 0);
        return several || !whole ? 0 : found;
    }
    // The number `item` was registered with, when it is this lead's; 0 otherwise.
    uint32_t serialIn(uint64_t garage, const ItemId& item, bool* equipped) const {
        uint64_t entry = 0, known = 0, vehicle = 0;
        if (!call(kSharedProgram, 0x6F19F, {garage, item.a, item.b, reinterpret_cast<uint64_t>(&entry)}, &known, 1) || !uint32_t(known) || !entry) return 0;
        if (!call(kSharedProgram, 0x2756B9, {entry}, &vehicle, 1) || !isType(vehicle, kItems, 0x972) || read<uint32_t>(vehicle + 0x10) != key) return 0;
        *equipped = (read<uint32_t>(vehicle + 0x24) & 1u << 11) != 0;
        return read<uint32_t>(vehicle + 0x14);
    }
    // Every item of the garage. False when the game doesn't give the list.
    bool items(uint64_t garage, std::vector<ItemId>& out) const {
        uint64_t listed = 0, all = 0, size = 0;
        if (!call(kSharedProgram, 0x612CD5, {garage, reinterpret_cast<uint64_t>(&all)}, &listed, 1) || !all) return false;
        const uint64_t head = read<uint64_t>(all) & kObjectTypeMask;
        if (!call(kLists, 0x81050, {all}, &size, 1) || uint32_t(size) > 4096) return false;
        for (uint32_t n = 0; n < uint32_t(size); ++n) {
            uint64_t cells[8]{};  // a list element is eight cells, the item's id first
            if ((read<uint64_t>(all) & kObjectTypeMask) != head || !call(kLists, 0x810A2, {all, n}, cells, 8)) return false;  // (it was moved)
            out.push_back({cells[0], cells[1]});
        }
        return true;
    }
    Garage garage() const {
        Garage g;
        uint64_t tracked = 0, at = 0, open = 0;
        if (const auto m = manager(); !m || !call(kVehicles, 0x2373F9, {m, key}, &tracked, 1)) return g;
        if (uint32_t(tracked) != UINT32_MAX) g.tracked = uint32_t(tracked);
        const auto m = manager();  // that call may have moved it
        if (!m || !call(kVehicles, 0x4C5B7, {m, key, reinterpret_cast<uint64_t>(&at), 0}, &open, 1) || !uint32_t(open) || !at) return g;
        std::vector<ItemId> ids;
        if (!items(at, ids)) return g;
        int equipped = 0;
        for (const ItemId& id : ids) {
            bool on = false;
            const uint32_t serial = id.valid() ? serialIn(at, id, &on) : 0;
            if (vmUncertain) return g;
            if (!serial) continue;
            g.all.push_back(serial);
            if (on) g.equipped = serial, ++equipped;
        }
        g.readable = equipped < 2;  // two at once isn't what this knows
        return g;
    }
};

// Worker fiber. What to tell the player.
std::string registerVehicle(Session s, Vehicle v, bool confirmed) {
    const DWORD start = GetTickCount();
    DWORD askedAt = 0;
    uint32_t answers = 0;  // rounds since it was asked that could read the garage
    State at;
    at.confirmed = confirmed;
    std::vector<uint32_t> before;
    uint32_t had = 0;
    const char* const unconfirmed = "Personal Vehicle: the game didn't confirm it";
    const char* waiting = "Personal Vehicle: the game's vehicle manager is not ready";  // said when the time is over
    for (; goesOn(at.asked, GetTickCount() - start, GetTickCount() - askedAt, answers); WAIT(kPollMs)) {
        const bool same = !blocked() && playing() == s.key, here = same && game::exists(v);
        if (!at.asked && (!here || !driving(v))) return "Personal Vehicle: stay at the wheel until it's done";
        if (same && !here) return "Personal Vehicle: the vehicle is gone; loading your save may bring it back";
        if (!here) continue;
        // The script machine moves its objects: everything is found again at each round, and before a call that changes something.
        s.script = currentStoryScript();
        if (!s.script.shared || !s.manager()) continue;
        const Garage g = s.garage();
        if (vmUncertain) return "Personal Vehicle: the script call failed; restart the game";
        if (!g.readable) {
            if (!at.asked) waiting = "Personal Vehicle: the garage can't be read";
            continue;
        }
        if (at.asked) ++answers;
        else at.trackedBefore = g.tracked, before = g.all, had = g.equipped ? g.equipped : g.tracked;
        at.serial = serialOf(v);
        at.equipped = g.equipped;
        at.tracked = g.tracked;
        at.sinceAskedMs = at.asked ? GetTickCount() - askedAt : 0;
        const Step step = next(at);
        util::log("Personal Vehicle: this one %08X, equipped %08X, followed %08X, %zu in the garage: step %d", at.serial, g.equipped, g.tracked, g.all.size(), int(step));
        switch (step) {
        case Step::Wait:
            waiting = at.serial && at.serial == at.equipped ? "Personal Vehicle: registered, but the game hasn't caught up; load your save" : unconfirmed;
            continue;
        case Step::Already: return "Personal Vehicle: it's already yours";
        case Step::Another: return "Personal Vehicle: the game chose another vehicle meanwhile";
        case Step::Confirm:
            g_confirm = {v, s.key, util::now() + kConfirmFor};
            return s.key == kJason ? "Jason already has a personal vehicle. Save first, then press again within 15 s to make this one his instead"
                                   : "Lucia already has a personal vehicle. Save first, then press again within 15 s to make this one hers instead";
        case Step::Done:
            if (lost(had, before, g.all)) {
                util::log("Personal Vehicle: %08X, the one before, isn't in the garage any more", had);
                return "Personal Vehicle: this vehicle is now yours, but the one before is no longer in the garage. Load your save if you want it back";
            }
            return "Personal Vehicle: this vehicle is now yours";
        case Step::Register: break;
        }
        const auto now = s.manager();
        if (!now) continue;
        vehicles::letGo(v);  // the spawner never deletes it for room from here on
        at.asked = true;
        askedAt = GetTickCount();
        waiting = unconfirmed;
        if (!s.call(kVehicles, 0x3B079C, {now, v.a, v.b, 0, 0, 0, 1, 0, 1, 1, 0, 0, 0, kReason})) return "Personal Vehicle: the script call failed; restart the game";
    }
    return at.asked && !answers ? "Personal Vehicle: couldn't check it; retry as the same character, in the same vehicle" : waiting;
}
}  // namespace

void replace() {
    if (g_running) return;
    if (vmUncertain) return util::notify("Personal Vehicle: restart the game before retrying");
    if (!scriptCallReady()) return util::notify("Personal Vehicle: unsupported game build");
    if (nativeWardrobe::menuOpen()) return util::notify("%s", "A menu is already open");
    if (const char* why = blocked()) return util::notify("Personal Vehicle: %s", i18n::tr(why).c_str());
    Session s;
    s.image = reinterpret_cast<uintptr_t>(getGameBase());
    s.key = playing();
    const auto me = game::me();
    if (!s.key || game::transformed() || game::basePed() != me || !game::driverSeat())
        return util::notify("Personal Vehicle: drive the vehicle as Jason or Lucia in free roam");
    if (PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(s.key)) != me)
        return util::notify("Personal Vehicle: the story character is not ready");
    const Vehicle v = game::vehicle();
    if (!suits(v)) return util::notify("Personal Vehicle: only cars, trucks and motorcycles");
    const bool confirmed = g_confirm.car == v && g_confirm.key == s.key && util::now() < g_confirm.until;
    g_confirm = {};
    g_running = jobs::post("Make It My Personal Vehicle", [s, v, confirmed] {
        const std::string outcome = registerVehicle(s, v, confirmed);
        g_running = false;
        util::notify("%s", i18n::tr(outcome).c_str());
    });
}
}  // namespace personalVehicle
#else
namespace personalVehicle {
void replace() { util::notify("Personal Vehicle: unsupported game build"); }  // the simulator
}  // namespace personalVehicle
#endif
