// Kerosene - Noclip: fly your character, or the vehicle you're in, through walls, ground and everything else.
//
// Unlike the detached freecam this really moves you: the gameplay camera keeps following, your character (and
// vehicle) turn see-through, and when you switch it off you're released right where you are.
// Each frame the flown entity is frozen, has no collision, faces the camera and is placed at a position we keep
// ourselves (so the game can't pull it back). If something else moves it (a teleport, a bookmark), noclip
// carries on from there. You stay invincible until you land after switching it off, so a high exit can't kill you.
#include "camera_motion.h"
#include "kerosene.h"

#include <cmath>

namespace noclip {
namespace {
bool g_want = false;          // the toggle / hotkey
bool g_on = false;            // the effect is applied to g_ent
Entity g_ent;                 // what we fly: the vehicle you're using, or you
Ped g_ped;                    // you, when g_ent is a vehicle (made see-through too)
Vector3 g_pos, g_last;        // where we want it / where we last put it
float g_speed = 1.0f;         // times 10 m/s
int g_transp = 60;            // percent
bool g_loaded = false;
cammotion::Rig g_rig;         // 0.15.0: even steps, soft starts and stops (camera_motion.h)
double g_nextAlpha = 0;
bool g_logged = false;
// After switching off: keep the last flown entities invincible until they land (or 8 s pass).
Entity g_landEnt;
Ped g_landPed;
double g_landUntil = 0;
double g_saveAt = 0;          // a key changed the speed: saved once it settles
const wchar_t* kStateFile = L"state.ini";

// Two hotkeys (. and , unless changed) and Num + / Num - change the speed while flying: 0.1x steps up to 1x, then 0.5x
// steps up to 10x; held, it repeats. (The mouse wheel can't be used: under larp the layer reads the mouse itself and hands
// the game a pad, so neither a mouse hook, WM_INPUT nor the layer's GameInput mouse reading sees the wheel, tested
// 2026-12-13.) Noclip keeps the keyboard from the game, and while it's on these keys aren't shortcuts (ownsKey: Kerosene's
// hotkeys, Key Bindings and addon hotkeys all ask it). With the menu open they're the menu's (Num + is Add / Remove
// Favorite there).
double g_stepNext = 0;      // held: the next repeat
int g_stepKey = 0;          // the key held for it
int g_stepPad = 0;          // or the pad combo
struct SpeedKey { int vk, dir; };
SpeedKey g_owns[4] = {};    // the speed keys that are Noclip's this frame (beginFrame)

void stepSpeed(int dir, double now) {
    const float was = g_speed;
    if (dir > 0) g_speed += g_speed < 0.999f ? 0.1f : 0.5f;
    else g_speed -= g_speed > 1.001f ? 0.5f : 0.1f;
    g_speed = std::max(0.1f, std::min(10.f, std::round(g_speed * 20.f) / 20.f));
    if (g_speed != was) g_saveAt = now + 1.0;  // held at a limit it isn't a change: the save doesn't wait for the key
}

void speedKeys(double now) {
    if (ui::textInputActive() || ui::capturingKey() || ui::isOpen()) return;
    const auto press = [&](int dir, int vk, int pad) {
        stepSpeed(dir, now);
        g_stepKey = vk, g_stepPad = pad;
        g_stepNext = now + 0.4;
    };
    const auto held = [&](int dir) {
        if (now < g_stepNext) return;
        stepSpeed(dir, now);
        g_stepNext = now + 0.1;
    };
    for (const SpeedKey& k : g_owns) {
        if (!k.vk) continue;
        if (ui::keyPressed(k.vk)) press(k.dir, k.vk, 0);
        else if (g_stepKey == k.vk && ui::keyDown(k.vk)) held(k.dir);
    }
    if (!input::keyboardCaptured())  // an addon's screen: its own keys and buttons
        for (const ui::Hotkey h : {ui::Hotkey::NoclipFaster, ui::Hotkey::NoclipSlower}) {
            const int pad = ui::padCombo(h), dir = h == ui::Hotkey::NoclipFaster ? 1 : -1;
            if (!pad) continue;
            if (ui::padComboPressed(pad)) press(dir, 0, pad);
            else if (g_stepPad == pad && ui::padComboHeld(pad)) held(dir);
        }
    if (g_stepKey && (!ui::keyDown(g_stepKey) || !ownsKey(g_stepKey))) g_stepKey = 0;
    if (g_stepPad && !ui::padComboHeld(g_stepPad)) g_stepPad = 0;
}

void loadPrefs() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    g_speed = std::max(0.1f, std::min(10.f, ini.getf("noclip_speed", g_speed)));
    g_transp = std::max(0, std::min(100, ini.geti("noclip_transparency", g_transp)));
}
bool savePrefs(bool soon = false) {
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    ini.setf("noclip_speed", g_speed);
    ini.seti("noclip_transparency", g_transp);
    if (!soon) return ini.save(util::dataDir() + L"settings.ini", nullptr);
    ini.saveSoon(util::dataDir() + L"settings.ini", nullptr);
    return true;
}
// The speed the keys set is written once it settles, or at once when the flight ends before that.
void saveSpeed() {
    if (!g_saveAt) return;
    g_saveAt = savePrefs() ? 0 : util::now() + 5.0;  // settings.ini can't be written now: again later
}
// ViceHook's unload handler, before a reload: a speed that hasn't settled is handed to the writer thread (no waiting here).
void unloadNow() {
    if (!g_saveAt) return;
    g_saveAt = 0;
    savePrefs(true);
}
void saveState(bool on) {
    util::Ini ini;
    ini.load(util::dataDir() + kStateFile);
    ini.seti("noclip_active", on ? 1 : 0);
    ini.save(util::dataDir() + kStateFile, "# Aerosine runtime state (used to recover after a hot reload)\n");
}

float toRad(float v) { return game::rotIsDegrees() ? v * 0.01745329252f : v; }

void setAlpha(const Entity& e) {
    if (!game::exists(e)) return;
    if (g_transp <= 0) ENTITY::RESET_ENTITY_ALPHA(e);
    else ENTITY::SET_ENTITY_ALPHA(e, int(255.f * (1.f - float(g_transp) / 100.f) + 0.5f), FALSE);
}

// Undo everything noclip did to one entity. `ped`: it's your character.
void release(const Entity& e, bool ped) {
    if (!game::exists(e)) return;
    ENTITY::RESET_ENTITY_ALPHA(e);
    ENTITY::SET_ENTITY_COLLISION(e, TRUE, TRUE, FALSE);
    if (!ped || !player::state().freeze) ENTITY::FREEZE_ENTITY_POSITION(e, FALSE);
    ENTITY::SET_ENTITY_VELOCITY(e, game::vec(0, 0, 0));
}

void grab(const Entity& e, const Ped& pedInside) {
    g_ent = e;
    g_ped = pedInside;
    g_pos = g_last = game::coords(e);
    ENTITY::SET_ENTITY_COLLISION(e, FALSE, FALSE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(e, TRUE);
    ENTITY::SET_ENTITY_INVINCIBLE(e, TRUE);
    setAlpha(e);
    if (pedInside.valid()) {
        ENTITY::SET_ENTITY_INVINCIBLE(pedInside, TRUE);
        setAlpha(pedInside);
    }
    g_nextAlpha = util::now() + 0.5;
}

// Let go of the current entity; it keeps invincibility until it lands.
void letGo() {
    bool vehicle = g_ped.valid();
    release(g_ent, !vehicle);
    if (vehicle) ENTITY::RESET_ENTITY_ALPHA(g_ped);
    g_landEnt = g_ent;
    g_landPed = g_ped;
    g_landUntil = util::now() + 8.0;
    g_ent = Entity{};
    g_ped = Ped{};
}

void start() {
    Ped me = game::me();
    if (!me.valid()) return;
    loadPrefs();
    Vehicle v = game::vehicle();
    if (v.valid()) grab(v, me);
    else grab(me, Ped{});
    g_rig = {};
    g_on = true;
    saveState(true);
}

void stop() {
    if (!g_on) return;
    camfeel::report("noclip", g_rig, "the game's own camera");
    letGo();
    g_on = false;
    g_stepKey = g_stepPad = 0;
    saveSpeed();
    saveState(false);
}

void endLanding(double now) {
    if (!g_landUntil) return;
    bool airborne = game::exists(g_landEnt) && ENTITY::IS_ENTITY_IN_AIR(g_landEnt);
    if (airborne && now < g_landUntil) return;
    // Back to normal damage. God Mode / Indestructible put theirs back on their next half-second tick.
    if (game::exists(g_landEnt) && !(g_landEnt == game::me() && player::state().god)) ENTITY::SET_ENTITY_INVINCIBLE(g_landEnt, FALSE);
    if (game::exists(g_landPed) && !player::state().god) ENTITY::SET_ENTITY_INVINCIBLE(g_landPed, FALSE);
    g_landEnt = Entity{};
    g_landPed = Ped{};
    g_landUntil = 0;
}

void fly(double now, float dt) {
    // Something else moved it (a teleport, a bookmark, a script): carry on from there.
    Vector3 at = game::coords(g_ent);
    if (game::dist(at, g_last) > 3.0f) g_pos = at;

    Vector3 gr = CAM::GET_GAMEPLAY_CAM_ROT(2);
    const float yaw = toRad(gr.z), pitch = toRad(gr.x);
    float fwd = 0, side = 0, up = 0;
    // The menu doesn't use these keys or the sticks, so you can fly with it open (not while typing in it).
    if (!ui::textInputActive()) {
        fwd += (ui::keyDown('W') ? 1.f : 0.f) - (ui::keyDown('S') ? 1.f : 0.f);
        side += (ui::keyDown('D') ? 1.f : 0.f) - (ui::keyDown('A') ? 1.f : 0.f);
        up += ((ui::keyDown(VK_SPACE) || ui::keyDown('E')) ? 1.f : 0.f) - ((ui::keyDown(VK_CONTROL) || ui::keyDown('Q')) ? 1.f : 0.f);
    }
    util::Pad pad;
    if (util::padState(&pad)) {
        float px, py;
        cammotion::stick(float(pad.lx) / 32767.f, float(pad.ly) / 32767.f, 0.16f, &px, &py);
        fwd += py;
        side += px;
        up += float(pad.rightTrigger) / 255.f - float(pad.leftTrigger) / 255.f;
    }
    fwd = std::max(-1.f, std::min(1.f, fwd));
    side = std::max(-1.f, std::min(1.f, side));
    up = std::max(-1.f, std::min(1.f, up));
    const float mult = (ui::keyDown(VK_SHIFT) ? 4.f : 1.f) * (ui::keyDown(VK_MENU) ? 0.25f : 1.f);
    const float v = 10.f * g_speed * mult, tau = cammotion::flyTau(camfeel::smoothing());
    dt = g_rig.step(dt);
    // Forward follows where the camera looks (pitch included), strafing stays level.
    const Vector3 f = game::vec(-std::sin(yaw) * std::cos(pitch), std::cos(yaw) * std::cos(pitch), std::sin(pitch));
    const Vector3 r = game::vec(std::cos(yaw), std::sin(yaw), 0.f);
    g_pos.x += g_rig.x.step((f.x * fwd + r.x * side) * v, dt, tau);
    g_pos.y += g_rig.y.step((f.y * fwd + r.y * side) * v, dt, tau);
    g_pos.z += g_rig.z.step((f.z * fwd + up) * v, dt, tau);

    ENTITY::FREEZE_ENTITY_POSITION(g_ent, TRUE);
    ENTITY::SET_ENTITY_COLLISION(g_ent, FALSE, FALSE, FALSE);
    // SET_ENTITY_COORDS, as the freecam's no-clip fallback (tested in game); _NO_OFFSET didn't move you.
    game::teleport(g_ent, g_pos);
    ENTITY::SET_ENTITY_HEADING(g_ent, yaw);
    g_last = game::coords(g_ent);  // where the game says it is now, so a pivot offset isn't taken for a teleport
    if (!g_logged && (fwd != 0 || side != 0 || up != 0)) {  // once per session: does moving work?
        g_logged = true;
        util::log("noclip: moving: wanted %.1f %.1f %.1f, now at %.1f %.1f %.1f (was %.1f %.1f %.1f)", g_pos.x, g_pos.y,
                  g_pos.z, g_last.x, g_last.y, g_last.z, at.x, at.y, at.z);
    }
    if (now >= g_nextAlpha) {  // game scripts can reset these; cheap to put back twice a second
        g_nextAlpha = now + 0.5;
        setAlpha(g_ent);
        ENTITY::SET_ENTITY_INVINCIBLE(g_ent, TRUE);
        if (g_ped.valid()) {
            setAlpha(g_ped);
            ENTITY::SET_ENTITY_INVINCIBLE(g_ped, TRUE);
        }
    }
}
}  // namespace

bool active() { return g_on; }
// Whose the speed keys are is settled here for the whole frame: Noclip starting, the menu or an addon letting go of the
// keyboard in the middle of it doesn't give one press to a shortcut and to the speed.
void beginFrame() {
    // An addon that keeps the keyboard gets its own hotkeys on them, as it was promised (ADDONS.md).
    const bool mine = g_on && !ui::isOpen() && !input::keyboardCaptured();
    for (SpeedKey& k : g_owns) k = {};
    if (!mine) return;
    // Not the keys that end Noclip or open the menu, if you put those on Num + / Num -: they must work while flying. The two
    // hotkeys come first: with Num - picked for Faster, it only makes you faster.
    const int noclip = ui::hotkey(ui::Hotkey::Noclip), menu = ui::hotkey(ui::Hotkey::Menu);
    int n = 0;
    for (const SpeedKey& k : {SpeedKey{ui::hotkey(ui::Hotkey::NoclipFaster), 1}, SpeedKey{ui::hotkey(ui::Hotkey::NoclipSlower), -1},
                              SpeedKey{VK_ADD, 1}, SpeedKey{VK_SUBTRACT, -1}})
        if (k.vk && k.vk != noclip && k.vk != menu && !ownsKey(k.vk)) g_owns[n++] = k;
}
bool ownsKey(int vk) {
    for (const SpeedKey& k : g_owns)
        if (vk && k.vk == vk) return true;
    return false;
}

void setActive(bool on) {
    if (on && freecam::active()) {
        g_want = false;
        return util::notify("Turn the freecam off first");
    }
    g_want = on;
}

void off() {
    g_want = false;
    stop();
}

void toggleRow(ui::Menu& m) {
    loadPrefs();
    m.toggle("Noclip", &g_want,
             "Fly through anything, on foot or in a vehicle. WASD moves where you look, Space / Ctrl up and down, "
             "Shift fast. Turn it off to drop where you are.",
             [] { setActive(g_want); })
        .noSave()  // never switched on by itself at a game start (Remember Options)
        .real("Noclip Speed", &g_speed, 0.1f, 10.0f, 0.1f, "%.1fx", "Base speed 10 m/s times this. Shift x4, Alt x0.25. Two hotkeys below, or Num + / Num -, change it while flying.", [] { savePrefs(); })
        .integer("Noclip Transparency", &g_transp, 0, 100, 10, "%d%%", "How see-through you and your vehicle are while flying. 0: solid.", [] {
            savePrefs();
            if (g_on) g_nextAlpha = 0;
        });
    settingsm::hotkeyRow(m, ui::Hotkey::Noclip, "Noclip Hotkey");
    settingsm::hotkeyRow(m, ui::Hotkey::NoclipFaster, "Noclip Faster Hotkey");
    m.markNew("0.15.0");
    settingsm::hotkeyRow(m, ui::Hotkey::NoclipSlower, "Noclip Slower Hotkey");
    m.markNew("0.15.0");
}

void tick(double now, float dt) {
    static const bool s_unloadHandler = util::onPluginUnload(&unloadNow);
    (void)s_unloadHandler;
    if (ui::hotkeyPressed(ui::Hotkey::Noclip)) {
        setActive(!g_want);
        if (!freecam::active()) util::notify(g_want ? "Noclip on" : "Noclip off");
    }
    if (g_want && freecam::active()) {  // the freecam (or Ghost Observer) took over
        g_want = false;
        util::notify("Noclip off: the freecam is on");
    }
    endLanding(now);
    if (now >= g_saveAt) saveSpeed();
    if (g_want && !g_on) start();
    if (!g_want && g_on) stop();
    if (!g_on) return;

    Ped me = game::me();
    if (!me.valid()) return;
    if (ENTITY::IS_ENTITY_DEAD(me)) return off();
    // You got into or out of a vehicle (spawned inside one, switched character): fly the new one.
    Vehicle v = game::vehicle();
    Entity want = v.valid() ? v : me;
    if (want != g_ent || !game::exists(g_ent)) {
        letGo();
        if (v.valid()) grab(v, me);
        else grab(me, Ped{});
    }
    speedKeys(now);
    pads::block(VH_BLOCK_KEYBOARD | (ui::isOpen() ? VH_BLOCK_PAD_NAV : 0));  // WASD must not walk or drive
    pads::keepCameraPad(false);  // 0.12.0: nor the left stick and triggers; the right stick still turns the game's camera
    fly(now, dt);
}

void drawHud() {
    if (!g_on || ui::hidden() || ui::isOpen()) return;
    std::string keys;  // "[.] faster  [,] slower", or the numpad's when they have none
    if (const int vk = ui::hotkey(ui::Hotkey::NoclipFaster)) keys = "[" + ui::keyName(vk) + "] faster  ";
    if (const int vk = ui::hotkey(ui::Hotkey::NoclipSlower)) keys += "[" + ui::keyName(vk) + "] slower  ";
    if (keys.empty()) keys = "Num +/- speed  ";
    std::string s = util::fmt("NOCLIP   speed %.1fx   |   WASD move  Space/Ctrl up/down  %sShift fast  Alt slow  %s exit",
                              g_speed, keys.c_str(), ui::keyName(ui::hotkey(ui::Hotkey::Noclip)).c_str());
    float w = float(util::utf8Len(s)) * 0.0125f * 0.56f / ui::winAspect() + ui::PX(24);
    ui::rect(0.5f - w * 0.5f, 0.955f, w, ui::PY(24), 0x0A0713B0);
    ui::rect(0.5f - w * 0.5f, 0.955f, w, ui::PY(2), ui::accent());
    ui::text(s, 0.5f, 0.955f + ui::PY(13), 0.0125f, 0xE9E4F5FF, 1);
}

void recoverAfterReload() {
    util::Ini ini;
    if (!ini.load(util::dataDir() + kStateFile) || ini.geti("noclip_active", 0) == 0) return;
    // Unloaded (hot reload or crash) while flying: give back collision, movement and full opacity.
    Ped me = game::me();
    Vehicle v = game::vehicle();
    if (v.valid()) {
        release(v, false);
        ENTITY::SET_ENTITY_INVINCIBLE(v, FALSE);
    }
    if (me.valid()) {
        release(me, true);
        if (!player::state().god) ENTITY::SET_ENTITY_INVINCIBLE(me, FALSE);
    }
    saveState(false);
    util::log("recovered after an unload during noclip");
}
}  // namespace noclip
