// Addons' hotkeys and input (0.13.5, addon API 1.3). register_hotkey's hotkeys: listed under Settings > Hotkeys > Addon
// Hotkeys, where the player changes, clears or resets them, and kept in settings.ini (addon_hotkey.<addon>.<id>=key|pad,
// only once the player changed one). A key or a pad combo is never shared: an addon's default that's already taken
// (Kerosene's hotkeys, ViceHook's and the emulator's keys, Key Bindings, another addon's) starts with no key, and Kerosene's
// own rebinding asks keyUsed / padUsed here. Also the input addons read (key_state, text_typed, pad_state, mouse_state),
// taken once a frame after the menu read its keys, and what they keep from the game while their own screen is open
// (input_capture, block_key), through the same filters the menu and Key Bindings use (pads.cpp).
#include "kerosene.h"

#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <memory>

namespace input {
namespace {

constexpr uint32_t kVhBlockMouse = 4;  // ViceHook 0.12.0's VH_BLOCK_MOUSE (Kerosene builds against an older SDK header)
constexpr double kRepeatDelay = 0.45, kRepeatEvery = 0.05;  // a held hotkey with KEROSENE_HOTKEY_REPEAT, as a held key types

struct Bind {
    int key = 0, mods = 0, pad = 0;
    bool operator==(const Bind& o) const { return key == o.key && mods == o.mods && pad == o.pad; }
    bool operator!=(const Bind& o) const { return !(*this == o); }
};

struct Hotkey {
    uint32_t h = 0;
    void* owner = nullptr;
    std::string ownerId, ownerName;
    HotkeyDesc d;
    Bind def;     // the addon's key and combo (what Right puts back)
    Bind start;   // what it has until the player changes it: def, or nothing with OFF_BY_DEFAULT
    Bind now;     // what it has
    HotkeyFn fn;
    bool enabled = true;
    bool removed = false;
    // this frame
    bool latched = false, byPad = false;
    double nextRep = 0;
    uint32_t state = 0;
};
std::deque<std::unique_ptr<Hotkey>> g_keys;  // a handle is the index + 1; removed ones stay (rows may point at them)
std::map<std::string, std::string> g_saved;  // settings.ini's addon_hotkey.* lines, those of addons not loaded too
uint32_t g_waiting = 0;                      // the hotkey whose key is being picked
int g_page = -1;

// This frame's keys (after the menu read them): held, held last frame, pressed (a typing repeat too).
bool g_cur[256], g_prev[256], g_pr[256];
bool g_quiet = false;     // Kerosene's text box is open or a key is being picked: nothing reads as pressed
uint64_t g_frame = 0;
// Who keeps what from the game (input_capture), and the last frame they asked.
void* g_kbBy = nullptr;
uint64_t g_kbFrame = 0;
void* g_padBy = nullptr;
uint64_t g_padFrame = 0;
// The pad and the mouse as addons see them this frame.
KeroPadStateV1 g_pad{};
bool g_padOk = false;
KeroMouseStateV1 g_mouse{};
bool g_mouseOk = false;
bool g_mouseSeen = false;   // a reading to measure movement and the wheel against
int32_t g_wheelTotal = 0;
float g_mx = 0, g_my = 0;
// Typed text: collected while an addon asked for it in the last few seconds.
bool g_typing = false;
double g_typedAsked = -1e9;
std::string g_typedNow;
double g_now = 0;

Hotkey* get(uint32_t h) {
    if (!h || h > g_keys.size()) return nullptr;
    Hotkey* k = g_keys[h - 1].get();
    return k->removed ? nullptr : k;
}
Hotkey* mine(void* owner, uint32_t h) {
    Hotkey* k = get(h);
    return k && k->owner == owner ? k : nullptr;
}
std::string savedKey(const Hotkey& k) { return "addon_hotkey." + k.ownerId + "." + k.d.id; }

std::string keyText(int key, int mods) {
    if (!key) return std::string();
    std::string n = ui::bindKeyName(key);
    if (n.empty()) n = ui::keyName(key);
    if (n.empty()) n = util::fmt("0x%02X", key);
    return ui::modsName(mods) + n;
}
// "RB+Left" (compact, for a row) or "RB + Left".
std::string padText(int combo, bool compact) {
    if (!combo) return std::string();
    std::string p = ui::padComboName(combo);
    if (compact)
        for (size_t at; (at = p.find(" + ")) != std::string::npos;) p.replace(at, 3, "+");
    return p;
}
std::string bindText(const Bind& b) {  // settings.ini: "Ctrl+F6|RB+Left", "none|none"
    return (b.key ? keyText(b.key, b.mods) : std::string("none")) + "|" + (b.pad ? ui::padComboName(b.pad, true) : std::string("none"));
}
bool parseBind(const std::string& text, Bind* out) {
    Bind b;
    const size_t bar = text.find('|');
    std::string k = util::trim(text.substr(0, bar)), p = bar == std::string::npos ? std::string() : util::trim(text.substr(bar + 1));
    static const std::pair<const char*, int> kPre[] = {{"ctrl+", ui::kModCtrl}, {"alt+", ui::kModAlt}, {"shift+", ui::kModShift}};
    if (!k.empty() && util::lower(k) != "none") {
        for (bool more = true; more;) {
            more = false;
            const std::string low = util::lower(k);
            for (const auto& [pre, bit] : kPre) {
                const size_t n = strlen(pre);
                if (low.size() > n && low.compare(0, n, pre) == 0) {
                    b.mods |= bit;
                    k = k.substr(n);
                    more = true;
                    break;
                }
            }
        }
        b.key = ui::bindKeyFromName(k);
        if (!b.key) return false;
    }
    if (!b.key) b.mods = 0;
    if (!p.empty() && util::lower(p) != "none") {
        b.pad = ui::padComboFromName(p);
        if (!b.pad) return false;
    }
    *out = b;
    return true;
}

int bits(int v) {
    int n = 0;
    for (; v; v &= v - 1) ++n;
    return n;
}

// Is this key (with exactly these modifiers) or this combo free for `self`? why: whose it is.
bool keyTaken(int key, int mods, const Hotkey* self, std::string* why) {
    std::string who;
    if (ui::reservedKey(key, &who)) {
        *why = util::fmt(i18n::tr("%s is %s").c_str(), keyText(key, 0).c_str(), i18n::tr(who).c_str());
        return true;
    }
    if (settingsm::hotkeyUses(key, why)) return true;  // Kerosene's hotkeys run with any modifiers held
    if (keybinds::keyUsed(key, mods, &who)) {
        *why = who;
        return true;
    }
    for (const auto& o : g_keys)
        if (!o->removed && o.get() != self && o->now.key == key && o->now.mods == mods) {
            *why = util::fmt(i18n::tr("%s is %s's %s").c_str(), keyText(key, mods).c_str(), o->ownerName.c_str(), o->d.name.c_str());
            return true;
        }
    return false;
}
bool padTaken(int combo, const Hotkey* self, std::string* why) {
    if (settingsm::hotkeyUsesPad(combo, why)) return true;
    std::string who;
    if (keybinds::padUsed(combo, &who)) {
        *why = who;
        return true;
    }
    for (const auto& o : g_keys)
        if (!o->removed && o.get() != self && ui::padCombosClash(o->now.pad, combo)) {
            *why = util::fmt(i18n::tr("%s is %s's %s").c_str(), ui::padComboName(o->now.pad).c_str(), o->ownerName.c_str(), o->d.name.c_str());
            return true;
        }
    return false;
}

// The player's choice: kept in settings.ini while it differs from what the hotkey starts with.
void remember(Hotkey& k) {
    if (k.now == k.start) g_saved.erase(savedKey(k));
    else g_saved[savedKey(k)] = bindText(k.now);
    settingsm::save();
}

// A key or combo that was saved or is the addon's default, but is someone else's now: dropped for this session (the
// saved line stays, so it comes back once the other one moves).
void settle(Hotkey& k, bool fromSettings) {
    std::string why;
    if (k.now.key && keyTaken(k.now.key, k.now.mods, &k, &why)) {
        util::log("addon %s: hotkey %s starts with no key: %s%s", k.ownerId.c_str(), k.d.id.c_str(), why.c_str(),
                  fromSettings ? "" : " (Settings > Hotkeys > Addon Hotkeys picks another)");
        k.now.key = 0, k.now.mods = 0;
    }
    if (k.now.pad && padTaken(k.now.pad, &k, &why)) {
        util::log("addon %s: hotkey %s starts with no pad combo: %s", k.ownerId.c_str(), k.d.id.c_str(), why.c_str());
        k.now.pad = 0;
    }
}

bool inVehicle() { return game::vehicle().valid(); }

// The player released the hotkey, or it can't run any more while held: let go (told with KEROSENE_HOTKEY_RELEASE).
void letGo(Hotkey& k, std::vector<std::pair<uint32_t, uint32_t>>& events) {
    if (!k.latched) return;
    k.latched = false;
    k.state |= KEROSENE_INPUT_RELEASED;
    if (k.d.flags & KEROSENE_HOTKEY_RELEASE) events.push_back({k.h, uint32_t(KEROSENE_HOTKEY_UP)});
}

using MouseFn = BOOL (*)(void*);
struct VhMouseState { uint32_t size; float x, y; BOOL inside; uint32_t buttons; int32_t wheel; };
MouseFn mouseFn() {
    static const MouseFn fn = [] {
        HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
        return vh ? reinterpret_cast<MouseFn>(reinterpret_cast<void*>(GetProcAddress(vh, "getMouseState"))) : nullptr;
    }();
    return fn;
}
using BlockKeyFn = void (*)(int);
BlockKeyFn vhBlockKey() {
    static const BlockKeyFn fn = [] {
        HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
        return vh ? reinterpret_cast<BlockKeyFn>(reinterpret_cast<void*>(GetProcAddress(vh, "blockGameKey"))) : nullptr;
    }();
    return fn;
}

void readMouse() {
    const uint32_t was = g_mouse.buttons;
    KeroMouseStateV1 m{};
    m.size = sizeof m;
    bool ok = false;
    int32_t wheel = g_wheelTotal;
    if (MouseFn fn = mouseFn()) {
        VhMouseState v{};
        v.size = sizeof v;
        ok = fn(&v) != FALSE;
        if (ok) {
            m.inside = v.inside ? 1u : 0u;
            m.x = v.x, m.y = v.y;
            m.buttons = v.buttons & 7u;
            wheel = v.wheel;
        }
    }
#if defined(_WIN32)
    else {  // a ViceHook older than 0.12.0: the cursor and the buttons from Windows (no wheel)
        HWND w = GetForegroundWindow();
        DWORD pid = 0;
        if (w) GetWindowThreadProcessId(w, &pid);
        POINT pt{};
        RECT r{};
        if (w && pid == GetCurrentProcessId() && GetCursorPos(&pt) && ScreenToClient(w, &pt) && GetClientRect(w, &r) &&
            r.right > 0 && r.bottom > 0) {
            ok = true;
            m.x = float(pt.x) / float(r.right), m.y = float(pt.y) / float(r.bottom);
            m.inside = m.x >= 0 && m.y >= 0 && m.x < 1 && m.y < 1 ? 1u : 0u;
            if (GetAsyncKeyState(VK_LBUTTON) & 0x8000) m.buttons |= KEROSENE_MOUSE_LEFT;
            if (GetAsyncKeyState(VK_RBUTTON) & 0x8000) m.buttons |= KEROSENE_MOUSE_RIGHT;
            if (GetAsyncKeyState(VK_MBUTTON) & 0x8000) m.buttons |= KEROSENE_MOUSE_MIDDLE;
        }
    }
#endif
    if (ok) {
        const float W = 1.f / ui::PX(1.f), H = 1.f / ui::PY(1.f);
        if (g_mouseSeen) {
            m.dx = (m.x - g_mx) * W, m.dy = (m.y - g_my) * H;
            m.wheel = float(wheel - g_wheelTotal) / 120.f;
        }
        g_mx = m.x, g_my = m.y, g_wheelTotal = wheel;
        g_mouseSeen = true;
        m.pressed = m.buttons & ~was;
        m.released = was & ~m.buttons;
    } else {
        m.released = was;  // the window went to the back: what was held is let go
        g_mouseSeen = false;
    }
    g_mouse = m;
    g_mouseOk = ok;
}

float stick(SHORT v, SHORT other, float dead) {  // one axis, with a round dead zone over both, rescaled to reach 1
    const float x = std::max(-1.f, float(v) / 32767.f), y = std::max(-1.f, float(other) / 32767.f);
    const float len = std::sqrt(x * x + y * y);
    if (len <= dead) return 0.f;
    const float k = std::min(1.f, (len - dead) / (1.f - dead)) / len;
    return std::max(-1.f, std::min(1.f, x * k));
}

void readPad() {
    util::Pad raw{};
    const bool ok = ui::padReading(&raw);
    KeroPadStateV1 p{};
    p.size = sizeof p;
    const uint32_t now = uint32_t(ui::padBitsNow()) & 0xFFFFu, prev = uint32_t(ui::padBitsPrev()) & 0xFFFFu;
    p.connected = ok ? 1u : 0u;
    p.in_use = ui::usingPad() ? 1u : 0u;
    p.buttons = now;
    p.pressed = now & ~prev;
    p.released = prev & ~now;
    if (ok) {
        const int fam = util::padFamily();
        p.kind = fam == 1 ? KEROSENE_PAD_KIND_PLAYSTATION : fam == 2 ? KEROSENE_PAD_KIND_NINTENDO : KEROSENE_PAD_KIND_XBOX;
        p.left_x = stick(raw.lx, raw.ly, 0.24f), p.left_y = stick(raw.ly, raw.lx, 0.24f);
        p.right_x = stick(raw.rx, raw.ry, 0.265f), p.right_y = stick(raw.ry, raw.rx, 0.265f);
        p.left_trigger = raw.leftTrigger / 255.f, p.right_trigger = raw.rightTrigger / 255.f;
    }
    g_pad = p;
    g_padOk = ok;
}

void buildPage(ui::Menu& m);

}  // namespace

// ---- hotkeys ---------------------------------------------------------------------------------------------------------
uint32_t hotkeyAdd(void* owner, const std::string& ownerId, const std::string& ownerName, const HotkeyDesc& d, HotkeyFn fn) {
    for (const auto& k : g_keys)
        if (!k->removed && k->owner == owner && k->d.id == d.id) return 0;
    auto k = std::make_unique<Hotkey>();
    k->h = uint32_t(g_keys.size() + 1);
    k->owner = owner, k->ownerId = ownerId, k->ownerName = ownerName;
    k->d = d;
    k->fn = std::move(fn);
    k->def = Bind{d.key, d.key ? d.mods & 7 : 0, d.pad};
    k->start = (d.flags & KEROSENE_HOTKEY_OFF_BY_DEFAULT) ? Bind{} : k->def;
    k->now = k->start;
    Bind saved;
    const auto it = g_saved.find(savedKey(*k));
    const bool fromSettings = it != g_saved.end() && parseBind(it->second, &saved);
    if (fromSettings) k->now = saved;
    Hotkey& ref = *k;
    g_keys.push_back(std::move(k));
    settle(ref, fromSettings);
    util::log("addon %s: hotkey %s (%s): %s", ownerId.c_str(), d.id.c_str(), d.name.c_str(), valueText(ref.h).c_str());
    if (g_page >= 0) ui::refresh();
    return ref.h;
}

bool hotkeyRemove(void* owner, uint32_t h) {
    Hotkey* k = mine(owner, h);
    if (!k) return false;
    k->removed = true;
    k->fn = nullptr;
    if (g_waiting == h) g_waiting = 0;
    if (g_page >= 0) ui::refresh();
    return true;
}

void removeAll(void* owner) {
    bool any = false;
    for (auto& k : g_keys)
        if (!k->removed && k->owner == owner) {
            k->removed = true;
            k->fn = nullptr;
            any = true;
        }
    if (g_kbBy == owner) g_kbBy = nullptr, g_kbFrame = 0;
    if (g_padBy == owner) g_padBy = nullptr, g_padFrame = 0;
    if (any && g_page >= 0) ui::refresh();
}

int hotkeyCount(void* owner) {
    int n = 0;
    for (const auto& k : g_keys) n += !k->removed && k->owner == owner;
    return n;
}
bool hotkeyMine(void* owner, uint32_t h) { return mine(owner, h) != nullptr; }
uint32_t hotkeyState(void* owner, uint32_t h) {
    const Hotkey* k = mine(owner, h);
    return k ? k->state : 0u;
}
bool hotkeySetEnabled(void* owner, uint32_t h, bool on) {
    Hotkey* k = mine(owner, h);
    if (!k) return false;
    k->enabled = on;
    return true;
}
bool hotkeyInfo(void* owner, uint32_t h, HotkeyNow* out) {
    const Hotkey* k = mine(owner, h);
    if (!k) return false;
    out->key = k->now.key, out->mods = k->now.mods, out->pad = k->now.pad;
    out->enabled = k->enabled;
    out->keyText = keyText(k->now.key, k->now.mods);
    out->padText = padText(k->now.pad, false);
    return true;
}
std::string hotkeyName(uint32_t h) {
    const Hotkey* k = get(h);
    return k ? k->d.name : std::string();
}
std::string hotkeyHelp(uint32_t h) {
    const Hotkey* k = get(h);
    if (!k) return std::string();
    std::string s = k->d.desc;
    if (!s.empty() && s.back() != '.' && s.back() != '!' && s.back() != '?') s += '.';
    if (!s.empty()) s += ' ';
    const std::string def = inputName(k->def.key, k->def.mods, k->def.pad);
    return s + util::fmt(i18n::tr("Press this, then a key (Ctrl, Alt or Shift too), or hold one pad button and press "
                                  "another. Esc: none. Right: back to the addon's (%s).").c_str(),
                         def.empty() ? i18n::tr("none").c_str() : def.c_str());
}

std::string valueText(uint32_t h) {
    const Hotkey* k = get(h);
    if (!k) return "-";
    if (g_waiting == h && ui::capturingKey())
        return i18n::tr(ui::captureLonePad() ? "Hold one, press another" : "Key or 1-2 pad buttons...");
    std::string out = k->now.key ? keyText(k->now.key, k->now.mods) : std::string();
    if (k->now.pad) out += (out.empty() ? "" : " / ") + padText(k->now.pad, true);
    if (out.empty()) out = "-";
    if (!k->enabled) out += i18n::tr(" (paused)");
    return out;
}

void rebind(uint32_t h) {
    if (!get(h)) return;
    g_waiting = h;
    ui::refresh();
    ui::captureAnyKey([h](int got) {
        g_waiting = 0;
        Hotkey* k = get(h);
        if (!k) return ui::refresh();
        const std::string name = k->d.name;
        if (!got) {
            util::notify("%s unchanged", name.c_str());
            return ui::refresh();
        }
        std::string why;
        if (got & ui::kPadCaptured) {
            const int combo = got & 0xFFFF;
            if (padTaken(combo, k, &why)) {
                util::notify("%s: pick another pair", why.c_str());
                return ui::refresh();
            }
            k->now.pad = combo;
            remember(*k);
            util::notify("%s: %s on a pad", name.c_str(), ui::padComboName(combo).c_str());
            return ui::refresh();
        }
        if (got == ui::kCaptureClear) {  // Esc: nothing (no key and no combo)
            k->now = Bind{};
            k->latched = false;
            remember(*k);
            util::notify("%s: no key", name.c_str());
            return ui::refresh();
        }
        const int mods = ui::capturedMods();
        if (keyTaken(got, mods, k, &why)) {
            util::notify("%s: pick another key", why.c_str());
            return ui::refresh();
        }
        k->now.key = got, k->now.mods = mods;
        k->latched = false;
        remember(*k);
        util::notify("%s: %s", name.c_str(), keyText(got, mods).c_str());
        ui::refresh();
    });
}

void toDefault(uint32_t h) {
    Hotkey* k = get(h);
    if (!k) return;
    k->now = k->def;
    k->latched = false;
    std::string why;
    std::string lost;
    if (k->now.key && keyTaken(k->now.key, k->now.mods, k, &why)) k->now.key = 0, k->now.mods = 0, lost = why;
    if (k->now.pad && padTaken(k->now.pad, k, &why)) k->now.pad = 0, lost = lost.empty() ? why : lost;
    remember(*k);
    if (!lost.empty()) util::notify("%s: %s (%s)", k->d.name.c_str(), valueText(h).c_str(), lost.c_str());
    else util::notify("%s: back to %s", k->d.name.c_str(), valueText(h) == "-" ? i18n::tr("none").c_str() : valueText(h).c_str());
    ui::refresh();
}

bool keyUsed(int vk, int mods, std::string* who) {
    if (vk <= 0) return false;
    for (const auto& k : g_keys)
        if (!k->removed && k->now.key == vk && (mods < 0 || k->now.mods == mods)) {
            if (who) *who = util::fmt(i18n::tr("%s is %s's %s").c_str(), keyText(vk, k->now.mods).c_str(), k->ownerName.c_str(), k->d.name.c_str());
            return true;
        }
    return false;
}
bool padUsed(int combo, std::string* who) {
    if (combo <= 0) return false;
    for (const auto& k : g_keys)
        if (!k->removed && ui::padCombosClash(k->now.pad, combo)) {  // the same, or one button of the other alone
            if (who) *who = util::fmt(i18n::tr("%s is %s's %s").c_str(), ui::padComboName(k->now.pad).c_str(), k->ownerName.c_str(), k->d.name.c_str());
            return true;
        }
    return false;
}
int padCombos(int* out, int max) {
    int n = 0;
    for (const auto& k : g_keys)
        if (!k->removed && k->now.pad && n < max) out[n++] = k->now.pad;
    return n;
}

// ---- reading input -----------------------------------------------------------------------------------------------------
uint32_t keyState(int vk) {
    if (vk <= 0 || vk >= 256) return 0;
    if (vk == VK_LBUTTON || vk == VK_RBUTTON || vk == VK_MBUTTON) {
        const uint32_t bit = vk == VK_LBUTTON ? KEROSENE_MOUSE_LEFT : vk == VK_RBUTTON ? KEROSENE_MOUSE_RIGHT : KEROSENE_MOUSE_MIDDLE;
        return ((g_mouse.buttons & bit) ? uint32_t(KEROSENE_INPUT_DOWN) : 0u) | ((g_mouse.pressed & bit) ? uint32_t(KEROSENE_INPUT_PRESSED) : 0u) |
               ((g_mouse.released & bit) ? uint32_t(KEROSENE_INPUT_RELEASED) : 0u);
    }
    if (g_quiet) return 0;
    uint32_t s = 0;
    if (g_cur[vk]) s |= KEROSENE_INPUT_DOWN;
    if (g_pr[vk]) s |= g_prev[vk] ? KEROSENE_INPUT_REPEATED : KEROSENE_INPUT_PRESSED;
    if ((g_prev[vk] || g_pr[vk]) && !g_cur[vk]) s |= KEROSENE_INPUT_RELEASED;
    return s;
}
int modifiers() { return g_quiet ? 0 : ui::modsNow(); }
std::string typed() {
    g_typedAsked = g_now;
    if (!g_typing) {
        g_typing = true;
        ui::collectTyped(true);
    }
    return g_typedNow;
}
bool pad(KeroPadStateV1* out) {
    *out = g_pad;
    return g_padOk;
}
bool mouse(KeroMouseStateV1* out) {
    *out = g_mouse;
    return g_mouseOk;
}

uint32_t capture(void* owner, uint32_t what) {
    uint32_t got = 0;
    if (!pads::enabled()) what &= ~uint32_t(KEROSENE_CAPTURE_PAD | KEROSENE_CAPTURE_PAD_NAV);  // pad_input=0: the game's
    if (what & KEROSENE_CAPTURE_KEYBOARD) {
        pads::block(VH_BLOCK_KEYBOARD);
        g_kbBy = owner, g_kbFrame = g_frame;
        got |= KEROSENE_CAPTURE_KEYBOARD;
    }
    if (what & KEROSENE_CAPTURE_PAD) {
        pads::keepCameraPad(true);       // buttons, sticks and triggers, through Kerosene's GameInput filter
        pads::block(VH_BLOCK_PAD_NAV);   // and ViceHook's, for an Xbox pad read through XInput
        g_padBy = owner, g_padFrame = g_frame;
        got |= pads::cameraPadKept() ? uint32_t(KEROSENE_CAPTURE_PAD) : uint32_t(KEROSENE_CAPTURE_PAD_NAV);
    } else if (what & KEROSENE_CAPTURE_PAD_NAV) {
        pads::block(VH_BLOCK_PAD_NAV);
        got |= KEROSENE_CAPTURE_PAD_NAV;
    }
    if ((what & KEROSENE_CAPTURE_MOUSE) && mouseFn()) {  // getMouseState and VH_BLOCK_MOUSE came in ViceHook 0.12.0
        blockGameInput(kVhBlockMouse);
        got |= KEROSENE_CAPTURE_MOUSE;
    }
    return got;
}
bool blockKey(int vk) {
    if (vk <= 0 || vk >= 256) return false;
    if (pads::blockKey(vk)) return true;
    if (BlockKeyFn fn = vhBlockKey()) {
        fn(vk);
        return true;
    }
    return false;
}
bool keyboardCaptured() { return g_kbBy && g_kbFrame + 1 >= g_frame; }

std::string inputName(int key, int mods, int pad) {
    std::string out = key ? keyText(key, mods & 7) : std::string();
    std::string p;
    if (bits(pad & 0xFFFF) == 2) p = ui::padComboName(pad & 0xFFFF);
    else if (bits(pad & 0xFFFF) == 1) p = ui::padButtonName(pad & 0xFFFF);
    if (!p.empty()) out += (out.empty() ? "" : " / ") + p;
    return out;
}

// ---- each frame ----------------------------------------------------------------------------------------------------------
void beginFrame() { ++g_frame; }
void tick(double now) {
    g_now = now;
    g_quiet = ui::textInputActive() || ui::capturingKey();
    for (int k = 0; k < 256; ++k) {
        g_prev[k] = g_cur[k];
        g_cur[k] = ui::keyDown(k);
        g_pr[k] = ui::keyPressed(k);
    }
    readPad();
    readMouse();
    if (g_typing) {
        g_typedNow = ui::takeTyped();
        if (g_quiet) g_typedNow.clear();  // Kerosene's text box has the keys
        if (now - g_typedAsked > 5.0) {   // nobody asked for a while: stop collecting
            g_typing = false;
            g_typedNow.clear();
            ui::collectTyped(false);
        }
    }
    if (g_keys.empty()) return;

    // The hotkeys. Not while the player types or picks a key or a row, nor in Spooner Mode (it has the keyboard).
    const bool paused = g_quiet || ui::pickingRow() || spooner::active();
    const bool menu = ui::isOpen();
    const int held = ui::modsNow();
    void* const kbBy = keyboardCaptured() ? g_kbBy : nullptr;
    void* const padBy = g_padBy && g_padFrame + 1 >= g_frame ? g_padBy : nullptr;
    int vehicle = -1;  // asked once, when a hotkey cares
    std::vector<std::pair<uint32_t, uint32_t>> events;
    for (size_t i = 0; i < g_keys.size(); ++i) {
        Hotkey& k = *g_keys[i];
        if (k.removed) continue;
        k.state = 0;
        bool can = k.enabled && !paused && (!menu || (k.d.flags & KEROSENE_HOTKEY_IN_MENU));
        if (can && (k.d.flags & (KEROSENE_HOTKEY_ON_FOOT | KEROSENE_HOTKEY_IN_VEHICLE))) {
            if (vehicle < 0) vehicle = inVehicle() ? 1 : 0;
            can = (k.d.flags & (vehicle ? KEROSENE_HOTKEY_IN_VEHICLE : KEROSENE_HOTKEY_ON_FOOT)) != 0;
        }
        if (!can) {
            letGo(k, events);
            continue;
        }
        const bool keys = k.now.key && (!kbBy || kbBy == k.owner);  // another addon's screen has the keyboard
        const bool pads = k.now.pad && (!padBy || padBy == k.owner);
        if (keys && (k.d.flags & KEROSENE_HOTKEY_KEEP_FROM_GAME) && (!k.now.mods || held == k.now.mods)) blockKey(k.now.key);
        if (!k.latched) {
            bool byKey = false;
            const int vk = k.now.key;
            if (keys && g_pr[vk] && !g_prev[vk]) {
                const int with = ui::keyMods(vk);
                if (with == k.now.mods) byKey = true;
                else if (!k.now.mods) {  // E with Shift held (sprinting) still runs E, unless Shift+E is something else's
                    bool other = keybinds::keyUsed(vk, with, nullptr);
                    for (const auto& o : g_keys) other = other || (!o->removed && o->now.key == vk && o->now.mods == with);
                    byKey = !other;
                }
            }
            // Kerosene's own hotkey on the same key or combo (its automatic keys can move after "Reset Hotkeys"): its,
            // not both
            if (byKey && settingsm::hotkeyUses(vk, nullptr)) byKey = false;
            if (byKey && noclip::ownsKey(vk)) byKey = false;  // the noclip speed keys, while flying
            bool byPad = !byKey && pads && ui::padComboPressed(k.now.pad);
            if (byPad && settingsm::hotkeyUsesPad(k.now.pad, nullptr)) byPad = false;
            if (byKey || byPad) {
                k.latched = true, k.byPad = byPad;
                k.nextRep = now + kRepeatDelay;
                k.state |= KEROSENE_INPUT_DOWN | KEROSENE_INPUT_PRESSED;
                events.push_back({k.h, uint32_t(KEROSENE_HOTKEY_DOWN)});
            }
        } else {
            // (a key held as Noclip starts, on a speed key, is let go: Noclip's from then on)
            const bool still = k.byPad ? ui::padComboHeld(k.now.pad) : (k.now.key && g_cur[k.now.key] && !noclip::ownsKey(k.now.key));
            if (!still) {
                letGo(k, events);
            } else {
                k.state |= KEROSENE_INPUT_DOWN;
                if (now >= k.nextRep) {
                    k.nextRep = std::max(k.nextRep + kRepeatEvery, now);  // a slow frame repeats once, not a burst
                    k.state |= KEROSENE_INPUT_REPEATED;
                    if (k.d.flags & KEROSENE_HOTKEY_REPEAT) events.push_back({k.h, uint32_t(KEROSENE_HOTKEY_REPEATED)});
                }
            }
        }
    }
    for (const auto& [h, ev] : events) {  // after the loop: a callback may add or remove hotkeys
        Hotkey* k = get(h);
        if (!k || !k->fn) continue;
        if (ev == KEROSENE_HOTKEY_DOWN) util::log("addon %s: hotkey %s (%s)", k->ownerId.c_str(), k->d.id.c_str(), valueText(h).c_str());
        HotkeyFn fn = k->fn;  // a copy: the callback may remove it
        fn(h, ev);
    }
}

// ---- Settings > Hotkeys > Addon Hotkeys ----------------------------------------------------------------------------------
namespace {
void buildPage(ui::Menu& m) {
    std::vector<std::string> owners;  // in the order they came
    for (const auto& k : g_keys)
        if (!k->removed && std::find(owners.begin(), owners.end(), k->ownerId) == owners.end()) owners.push_back(k->ownerId);
    if (owners.empty()) {
        m.info("No addon hotkeys yet", "Addons add hotkeys of their own here (register_hotkey, docs/ADDONS.md).",
               [] { return std::string(); });
        return;
    }
    for (const std::string& id : owners) {
        std::string name;
        for (const auto& k : g_keys)
            if (!k->removed && k->ownerId == id) name = k->ownerName;
        m.info("---- " + name + " ----", util::fmt(i18n::tr("The hotkeys of the addon %s.").c_str(), name.c_str()),
               [] { return std::string(); });
        for (const auto& k : g_keys) {
            if (k->removed || k->ownerId != id) continue;
            const uint32_t h = k->h;
            m.action(k->d.name, hotkeyHelp(h), [h] { rebind(h); })
                .val([h] { return valueText(h); })
                .right([h] { toDefault(h); }, "Addon's Default")
                .noSave();
        }
    }
    m.action("Reset Addon Hotkeys", "Every addon hotkey back to what its addon gives it.", [] {
        int n = 0;
        for (auto& k : g_keys) {
            if (k->removed) continue;
            k->now = k->start;
            k->latched = false;
            g_saved.erase(savedKey(*k));
            ++n;
        }
        for (auto& k : g_keys)
            if (!k->removed) settle(*k, false);
        settingsm::save();
        util::notify("Addon hotkeys reset (%d)", n);
        ui::refresh();
    });
}
}  // namespace

int menu() {
    if (g_page >= 0) return g_page;
    g_page = ui::create("Addon Hotkeys");
    ui::get(g_page).rebuild = buildPage;
    return g_page;
}

void readSettings(const util::Ini& ini) {
    g_saved.clear();
    for (const auto& kv : ini.kv)
        if (kv.first.compare(0, 13, "addon_hotkey.") == 0) g_saved[kv.first] = kv.second;
    for (auto& k : g_keys) {
        if (k->removed) continue;
        Bind b;
        const auto it = g_saved.find(savedKey(*k));
        k->now = it != g_saved.end() && parseBind(it->second, &b) ? b : k->start;
        k->latched = false;
    }
}
void writeSettings(util::Ini& ini) {
    for (const auto& k : g_keys)  // back to what it starts with: its line goes; one of an addon not loaded now stays
        if (!k->removed && k->now == k->start) {
            const std::string key = savedKey(*k);
            ini.kv.erase(std::remove_if(ini.kv.begin(), ini.kv.end(), [&](const auto& p) { return p.first == key; }), ini.kv.end());
        }
    for (const auto& [k, v] : g_saved) ini.set(k, v);
}

}  // namespace input
