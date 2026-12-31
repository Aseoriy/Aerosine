// Kerosene - the Here menus: the game's own lock on its shops. A shop controller drops a start without a word while something else locks its key
// ("barber"). A mission does, and so does a load; the game's small pastimes do too (key E2B88C6A: the scene at home after a load is one), and
// that one has no end while you only stand there. A pastime alone doesn't keep our menus out: the start is taken under a key of our own.
#include "here.h"

#if defined(_WIN32) && defined(_MSC_VER)
namespace nativeWardrobe {
namespace {
constexpr uint64_t kKeyHeld = 0x5BCEDE49ECAADB25ull;              // is this key locked by something else?
constexpr uint64_t kAddLocked = 0xB08642659114809Dull;            // (holder, key, 0): the holder locks this key too, at once if it's on
constexpr uint64_t kDropLocked = 0x98681D8AAD9781C2ull;           // (holder, key): no longer
constexpr uint32_t kProbe = 0x4B686570u;                          // no key of the game either
// Everything that locks the barber or the wardrobe, but for the pastimes (95D37E3D: missions and loads)
constexpr uint32_t kHolders[] = {0x95D37E3Du, 0x4E3759DBu, 0xE7E965D1u, 0xB1F0ADAAu, 0x61C1B6BFu, 0x0C89E461u, 0x3C747756u, 0x92157EA2u};
constexpr uint32_t kOurKey = 0x4B686572u;                         // no key of the game
constexpr uint32_t kConditionIndex = 0x51AF;                      // the condition "my key is free": +0x10 the key, +0x14 what it holds of it
constexpr uint64_t kConditionHash = 0xB726B229B2A7A1F3ull;
uintptr_t g_condition = 0, g_lockCtl = 0;  // under our key just now, and whose it is
uint32_t g_was = 0;

bool held(uint32_t key) { return vh::invoke<BOOL>(kKeyHeld, key) != 0; }
bool heldForGood() {  // by more than a pastime: a key of our own under all the others, only for the question
    for (const uint32_t h : kHolders) vh::invoke<void>(kAddLocked, h, kProbe, 0);
    const bool yes = held(kProbe);
    for (const uint32_t h : kHolders) vh::invoke<void>(kDropLocked, h, kProbe);
    return yes;
}
bool setKey(uintptr_t condition, uint32_t key) {
    return WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(condition + 0x10), &key, sizeof key, nullptr) != 0;
}
uintptr_t conditionOf(ScriptContext script, uintptr_t ctl) {  // the controller's conditions: +0x10, their list +8 {.. +8 items, +0x10 how many}
    const auto type = typeRecord(script.shared, kConditionIndex, kConditionHash);
    const auto list = read<uintptr_t>(read<uintptr_t>(ctl + 0x10) + 8), items = read<uintptr_t>(list + 8);
    if (!type || !list || !items) return 0;
    for (int o = 8; o < 0x100; o += 8)
        if (const auto c = read<uintptr_t>(items + o); c > 0x10000 && !(c & 7) && isOfType(c, type)) return c;
    return 0;
}
}  // namespace

void lockBack() {  // the condition has its own key again. What it took under ours it gives back by itself
    if (!g_condition) return;
    if (const auto script = currentStoryScript(); isOfType(g_condition, typeRecord(script.shared, kConditionIndex, kConditionHash)) &&
                                                  read<uint32_t>(g_condition + 0x10) == kOurKey)
        setKey(g_condition, g_was);
    g_condition = 0;
}
void lockTick() {  // the start was taken or dropped (+0x20 bit 1: asked for)
    if (g_condition && !(read<uint32_t>(g_lockCtl + 0x20) & 1)) lockBack();
}
Lock lockOf(ScriptContext script, uintptr_t ctl) {
    lockBack();
    const auto c = conditionOf(script, ctl);
    const uint32_t key = c ? read<uint32_t>(c + 0x10) : 0;
    if (!key || !held(key)) return Lock::Free;
    return heldForGood() ? Lock::Held : Lock::Pastime;
}
bool lockPass(ScriptContext script, uintptr_t ctl) {  // right before the start
    static const bool s_unload = util::onPluginUnload(&lockBack);
    (void)s_unload;
    const auto c = conditionOf(script, ctl);
    if (!c || held(kOurKey)) return false;
    g_was = read<uint32_t>(c + 0x10);
    if (!setKey(c, kOurKey)) return false;
    g_condition = c, g_lockCtl = ctl;
    return true;
}
}  // namespace nativeWardrobe
#endif
