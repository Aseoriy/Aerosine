// The simulator's Noclip run (KEROSENE_SIM_NOCLIP=1): Num + / Num - change the speed while flying. The steps, the limits,
// holding, the save, and who else may use the two keys meanwhile.
#include "kerosene.h"
#include "workshop_harness.h"

#include <cmath>
#include <cstdio>

void noclipTest(WsHarness& h) {
#define CHK(cond, ...) h.check(cond, util::fmt(__VA_ARGS__))
    printf("== Noclip: Num + / Num - change the speed\n");
    h.pad(0, 0, 0, 0, 0);
    h.attach();
    auto frames = [&](int n) { h.frames(n); };
    auto tap = [&](int vk) { h.tap(vk); };
    auto hold = [&](int vk, double secs) { h.key(vk, true); h.frames(int(secs * 60)); h.key(vk, false); h.frames(1); };
    auto saved = [] { util::Ini ini; ini.load(util::dataDir() + L"settings.ini"); return ini.getf("noclip_speed", -1.f); };
    auto near = [](float a, float b) { return std::fabs(a - b) < 0.001f; };
    ui::settings.keys[int(ui::Hotkey::CleanMode)] = VK_ADD;
    ui::settings.keys[int(ui::Hotkey::Ghost)] = VK_SUBTRACT;
    ui::settings.pads[int(ui::Hotkey::CleanMode)] = 0x0100 | 0x8000;  // LB + Y
    tap(VK_ADD); frames(2);
    CHK(ui::settings.cleanMode, "not flying: Num + is Clean Recording Mode's");
    tap(VK_ADD); frames(2);
    CHK(!ui::settings.cleanMode, "and switches it off again");
    noclip::setActive(true); frames(5);
    tap(VK_ADD); frames(80);
    CHK(near(saved(), 1.5f) && !ui::settings.cleanMode, "flying: Num + goes 1x to 1.5x, saved, no Clean Recording Mode (%.2f)", saved());
    tap(VK_SUBTRACT); tap(VK_SUBTRACT); frames(80);
    CHK(near(saved(), 0.9f) && !freecam::active(), "Num - twice: 1x, then 0.9x, no Ghost Observer (%.2f)", saved());
    tap(VK_ADD); frames(20);
    CHK(near(saved(), 0.9f), "not written before it settles");
    frames(70);
    CHK(near(saved(), 1.f), "written about a second later (%.2f)", saved());
    hold(VK_ADD, 5.0); frames(80);
    CHK(near(saved(), 10.f), "held, it repeats and stops at 10x (%.2f)", saved());
    tap(VK_SUBTRACT); frames(80);
    h.key(VK_ADD, true); frames(150);
    CHK(near(saved(), 10.f), "still held at 10x: saved without waiting for the key (%.2f)", saved());
    h.key(VK_ADD, false); frames(1);
    hold(VK_SUBTRACT, 6.0); frames(80);
    CHK(near(saved(), 0.1f), "and down to 0.1x (%.2f)", saved());
    for (int b : {0x0100, 0x8100, 0x0100, 0}) { h.pad(b, 0, 0, 0, 0); frames(3); }
    CHK(ui::settings.cleanMode, "the pad combo of the same hotkey still works while flying");
    ui::settings.cleanMode = false;
    ui::open(); frames(5);
    tap(VK_ADD); frames(80);
    CHK(near(saved(), 0.1f), "menu open: Num + is the menu's, the speed stays");
    ui::close(); frames(5);
    tap(VK_ADD); noclip::setActive(false); frames(3);
    CHK(near(saved(), 0.2f), "leaving Noclip saves a change that hadn't settled (%.2f)", saved());
    tap(VK_SUBTRACT); frames(3);
    CHK(freecam::ghostOn() && near(saved(), 0.2f), "Noclip off: Num - is Ghost Observer's again");
    freecam::ghost(false); frames(5);
    // An addon keeps the keyboard, then stops asking for it: whenever the press comes, it does one thing, not two.
    noclip::setActive(true); frames(80);
    int once = 0, hotkey = 0;
    static int owner = 0;
    for (int wait = 0; wait < 5; ++wait) {
        const float before = saved();
        ui::settings.cleanMode = false;
        input::capture(&owner, KEROSENE_CAPTURE_KEYBOARD);
        frames(wait);
        tap(VK_ADD); frames(80);
        const bool speed = !near(saved(), before);
        once += speed != ui::settings.cleanMode;
        hotkey += ui::settings.cleanMode;
    }
    CHK(once == 5 && hotkey > 0 && hotkey < 5, "an addon lets go of the keyboard: Num + is one key's work in every frame (%d of 5, %d the hotkey's)", once, hotkey);
    ui::settings.cleanMode = false;
    // The addon's own hotkey on Num + ends the addon: that press is the addon's, the next one the speed's.
    const float kept = saved();
    int ran = 0;
    input::HotkeyDesc d;
    d.id = "bye", d.name = "Bye", d.key = VK_ADD;
    ui::settings.keys[int(ui::Hotkey::CleanMode)] = 0;
    input::hotkeyAdd(&owner, "simnoclip", "Sim Noclip", d, [&ran](uint32_t, uint32_t ev) {
        ran += ev == KEROSENE_HOTKEY_DOWN;
        input::removeAll(&owner);
    });
    input::capture(&owner, KEROSENE_CAPTURE_KEYBOARD);
    tap(VK_ADD); frames(80);
    CHK(ran == 1 && near(saved(), kept), "an addon's hotkey on Num + ends the addon: the speed stays (%d run, %.2f, was %.2f)", ran, saved(), kept);
    tap(VK_ADD); frames(80);
    CHK(ran == 1 && saved() > kept + 0.05f, "the next press is the speed's (%.2f)", saved());
    noclip::setActive(false); frames(5);
    // Num + and Noclip's own key in one frame: Clean Recording Mode's press doesn't change the speed as well.
    ui::settings.keys[int(ui::Hotkey::CleanMode)] = VK_ADD;
    const int noclipKey = ui::settings.keys[int(ui::Hotkey::Noclip)];
    ui::settings.keys[int(ui::Hotkey::Noclip)] = 'J';
    const float still = saved();
    h.key(VK_ADD, true); h.key('J', true); frames(3);
    h.key(VK_ADD, false); h.key('J', false); frames(80);
    CHK(noclip::active() && ui::settings.cleanMode && near(saved(), still), "Num + as Noclip starts: only its shortcut runs (%.2f, was %.2f)", saved(), still);
    ui::settings.keys[int(ui::Hotkey::Noclip)] = noclipKey;
    ui::settings.cleanMode = false;
    noclip::setActive(false); frames(5);
    const float slow = saved();
    // The menu's own key on Num +: it opens and closes the menu while flying, and the speed stays.
    const int menuKey = ui::settings.keys[int(ui::Hotkey::Menu)];
    ui::settings.keys[int(ui::Hotkey::CleanMode)] = 0;
    ui::settings.keys[int(ui::Hotkey::Menu)] = VK_ADD;
    noclip::setActive(true); frames(5);
    tap(VK_ADD); frames(3);
    const bool opened = ui::isOpen();
    tap(VK_ADD); frames(80);
    CHK(opened && !ui::isOpen() && near(saved(), slow), "the menu's key on Num + opens and closes it while flying, the speed stays (%.2f)", saved());
    ui::settings.keys[int(ui::Hotkey::Menu)] = menuKey;
    noclip::setActive(false); frames(5);
    // The two hotkeys: . and , unless changed, only while flying; picked keys, and Num - picked for Faster.
    const int fast = int(ui::Hotkey::NoclipFaster);
    CHK(ui::hotkey(ui::Hotkey::NoclipFaster) == VK_OEM_PERIOD && ui::hotkey(ui::Hotkey::NoclipSlower) == VK_OEM_COMMA, "the speed hotkeys are . and ,");
    CHK(!settingsm::hotkeyUses(VK_OEM_PERIOD, nullptr) && !ui::hotkeyUsesKey(VK_OEM_PERIOD), "not flying: . isn't taken");
    noclip::setActive(true); frames(80);
    const float at = saved();
    tap(VK_OEM_PERIOD); frames(80);
    CHK(saved() > at + 0.05f && ui::hotkeyUsesKey(VK_OEM_PERIOD), ". is faster (%.2f, was %.2f)", saved(), at);
    tap(VK_OEM_COMMA); frames(80);
    CHK(near(saved(), at), ", is slower (%.2f)", saved());
    ui::settings.keys[fast] = 'J';
    tap('J'); frames(80);
    CHK(saved() > at + 0.05f, "a picked key works (%.2f)", saved());
    tap(VK_OEM_PERIOD); frames(80);
    const float before = saved();
    ui::settings.keys[fast] = VK_SUBTRACT;
    tap(VK_SUBTRACT); frames(80);
    CHK(saved() > before + 0.05f, "Num - picked for Faster only makes you faster (%.2f, was %.2f)", saved(), before);
    ui::settings.keys[fast] = 0;
    ui::settings.keys[int(ui::Hotkey::CleanMode)] = VK_OEM_PERIOD;
    CHK(ui::hotkey(ui::Hotkey::NoclipFaster) == 0, "another hotkey on .: Noclip Faster has no key");
    ui::settings.keys[int(ui::Hotkey::CleanMode)] = 0;
    noclip::setActive(false); frames(5);
#undef CHK
}
