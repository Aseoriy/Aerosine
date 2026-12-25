// API Test: Weapons, Screenshots and Better Drawing (1.4). api_test_addon.cpp includes this once, inside its own code.
KeroMenu g_weaponsPage, g_shotsPage;
LiveText g_liveGun;
constexpr uint32_t kTestGun = 0x63701876;  // the Duke 1922, a pistol
uint32_t g_wideGun;                        // whose spread this page changed
int32_t g_shot;                            // the last one we asked for
KeroHud g_newDrawing;

bool weaponsPageHasOn() {
    return KEROSENE_API_HAS(A, draw_image_part) && !undoTestOn() && U && U->count(C, UNDOTEST_WEAPON_STAT) + U->count(C, UNDOTEST_WHEEL_ITEM) > 0;
}
std::string weaponName(uint32_t w) {
    KeroWeaponV1 has[24];
    uint32_t n = 0;
    if (KEROSENE_API_HAS(A, draw_image_part) && A->weapon_list(C, nullptr, has, 24, &n) == KEROSENE_OK)
        for (uint32_t i = 0; i < n && i < 24; ++i) if (has[i].weapon == w && *has[i].name) return has[i].name;
    return F("weapon %08X", w);
}

// ---- the automatic checks: what's changed is given back in the same frame. Giving a weapon can't be: the page does that
void testWeapons() {
    if (worksHere("weapon_give", "weapons")) {
        uint32_t gun = A->weapon_find(C, "duke 1922");
        ok(gun == kTestGun && !A->weapon_find(C, "apitest no such weapon"), "weapon_find: the Duke 1922, and 0 for a name nobody has", F("%08X", gun));
        ok(A->weapon_give(C, nullptr, kTestGun, 0) == KEROSENE_NOT_IN_JOB && A->wheel_item_add(C, kTestGun) == KEROSENE_NOT_IN_JOB, "weapon_give and wheel_item_add outside a job: KEROSENE_NOT_IN_JOB");
    }
    if (worksHere("weapon_ammo", "ammo")) {
        KeroWeaponV1 has[24], one;
        uint32_t n = 0;
        const int32_t r = A->weapon_list(C, nullptr, has, 24, &n);
        std::string all;
        bool good = r == KEROSENE_OK;
        for (uint32_t i = 0; i < n && i < 24; ++i) {
            all += F("%s%s %d/%d", all.empty() ? "" : ", ", *has[i].name ? has[i].name : F("%08X", has[i].weapon).c_str(), has[i].rounds, has[i].total - has[i].rounds);
            good &= has[i].weapon && has[i].rounds >= 0 && has[i].total >= has[i].rounds;
            good &= A->weapon_ammo_get(C, nullptr, has[i].weapon, &one) == KEROSENE_OK && one.total == has[i].total;
            good &= A->weapon_ammo_set(C, nullptr, has[i].weapon, KEROSENE_AMMO_KEEP, KEROSENE_AMMO_KEEP) == KEROSENE_OK;
        }
        ok(good, "your weapons are listed, each with its ammo", F("%d, %d", r, int(n)));
        note("your weapons", all.empty() ? "none on you" : all);
        ok(A->weapon_ammo_get(C, nullptr, 0x0A51F00D, &one) == KEROSENE_NOT_FOUND && !one.weapon, "one you don't have: KEROSENE_NOT_FOUND");
    }
    const bool stats = worksHere("weapon_stat", "how a weapon shoots");
    if (stats && A->weapon_stat_set(C, kTestGun, KEROSENE_WEAPON_SPREAD, 1) == KEROSENE_BUSY) {
        note("how a weapon shoots", "not checked: your own No Spread or a Gunplay slider is on, and that one wins");
    } else if (stats) {
        A->weapon_stat_clear(C, kTestGun, KEROSENE_WEAPON_SPREAD);
        const int had = U->count(C, UNDOTEST_WEAPON_STAT);
        std::string own;
        bool good = true;
        for (int32_t s = KEROSENE_WEAPON_SPREAD; s <= KEROSENE_WEAPON_RECOVERY; ++s) {
            float before = 0, now = 0, was = 0, after = -1;
            good &= A->weapon_stat_get(C, kTestGun, s, &before, nullptr) == KEROSENE_OK && std::isfinite(before);
            const float to = before > 50 ? before / 2 : before + 1;
            good &= A->weapon_stat_set(C, kTestGun, s, to) == KEROSENE_OK && A->weapon_stat_get(C, kTestGun, s, &now, &was) == KEROSENE_OK && fabs(now - to) < 0.001f && was == before;
            good &= U->count(C, UNDOTEST_WEAPON_STAT) == had + 1 && A->weapon_stat_clear(C, kTestGun, s) == KEROSENE_OK && A->weapon_stat_get(C, kTestGun, s, &after, nullptr) == KEROSENE_OK && after == before;
            own += F("%s%g", s == KEROSENE_WEAPON_SPREAD ? "" : ", ", before);
        }
        ok(good && U->count(C, UNDOTEST_WEAPON_STAT) == had, "each number of a pistol: read, changed, its own still known, and given back", own);
        note("the Duke 1922: spread, bloom, bloom time, recovery", own);
    }
    if (worksHere("wheel_item", "the weapon wheel")) ok(A->wheel_item_remove(C, 0x0A51F00D) == KEROSENE_BAD_HANDLE, "a wheel weapon that isn't ours: KEROSENE_BAD_HANDLE");
}
void testShots() {  // no file is made here: the page does that
    if (!worksHere("screenshot", "screenshots")) return;
    int32_t id = 5;
    ok(A->screenshot(C, "../outside.png", 0, &id) == KEROSENE_BAD_ARG && id == 0 && A->screenshot(C, "one.jpg", 0, &id) == KEROSENE_BAD_ARG && A->screenshot_state(C, 123456, nullptr, 0) == KEROSENE_SHOT_FAILED,
       "a screenshot outside our folder, one that isn't a PNG, and one that isn't ours: refused");
}

// ---- the pages
void KEROSENE_CALL giveGun(void*) {
    if (A->post_job(C, "Give a pistol", [](void*) {
            const int32_t r = A->weapon_give(C, nullptr, kTestGun, KEROSENE_WEAPON_IN_HAND);
            say(r == KEROSENE_OK ? "a Duke 1922 is in your hands. It's yours now" : r == KEROSENE_LIMIT ? "you have two handguns already: put one away in a car's trunk or drop it" : r == KEROSENE_BUSY ? "you own one already, but it's put away: nothing was done" : "no pistol: " + whyNot(r, "weapon_give"));
        }, nullptr) != KEROSENE_OK) say("the job queue is full: try again");
}
void KEROSENE_CALL fullAmmo(void*) {
    const int32_t r = A->weapon_ammo_set(C, nullptr, 0, 100000, 100000);  // more than any gun has: Kerosene stops at the most the game keeps
    KeroWeaponV1 w;
    if (r == KEROSENE_OK && A->weapon_ammo_get(C, nullptr, 0, &w) == KEROSENE_OK) return say(F("your gun has %d rounds now, the most the game lets it have", w.total));
    say(r == KEROSENE_NOT_FOUND ? "take a gun in your hands first" : "no ammo: " + whyNot(r, "weapon_ammo"));
}
void KEROSENE_CALL wideSpread(void*) {
    if (limitsBusy()) return;
    KeroWeaponV1 w;
    int32_t r = A->weapon_ammo_get(C, nullptr, 0, &w);
    if (r != KEROSENE_OK) return say(r == KEROSENE_NOT_FOUND ? "take a gun in your hands first" : "it can't be read: " + whyNot(r, "weapon_ammo"));
    float own = 0;
    r = A->weapon_stat_get(C, w.weapon, KEROSENE_WEAPON_SPREAD, nullptr, &own);
    if (r == KEROSENE_OK) r = A->weapon_stat_set(C, w.weapon, KEROSENE_WEAPON_SPREAD, (std::min)(100.f, (std::max)(1.f, own * 15)));
    say(r == KEROSENE_OK ? F("the %s scatters its bullets now, for everyone who has one. Its own number is %g", w.name, own) : r == KEROSENE_BUSY ? "your own No Spread or a Gunplay slider is on, and that one wins: turn it off first" : "no change: " + whyNot(r, "weapon_stat"));
}
// The first weapon that the player doesn't own: a handgun, else a long gun, else a knife. A handgun and a long gun each need a free place.
void KEROSENE_CALL wheelGun(void*) {
    if (limitsBusy()) return;
    if (A->post_job(C, "A weapon in the wheel", [](void*) {
            const char* const hand[] = {"Girardi ES9", "Klose K17", "Duke 1922", "Wortham WCR1", "Schlamm DRX", "Girardi ES18", "Klose K17 MCD", "Scorpio Nipper .38", "Fairview Kalinga .50",
                                        "Duke Mustang .357", "Hawk & Little .38", "Scorpio Akulus", "Hawk & Little Morgan"},
                      * const big[] = {"Wortham W-10", "Vom Feuer VF5", "Schlamm DW-9", "Duke 556", "Kozlov KZ-59", "Vom Feuer VF-G1", "Wortham W-14", "Girardi AZ1200", "Kozlov KVGA-12",
                                       "Shrewsbury Drifter", "Shrewsbury SM-69", "Goodwin LMG 6"},
                      * const knives[] = {"Machete", "Cleaver", "Diving Knife", "Fillet Knife", "Switchblade"};
            const struct { const char* const* names; size_t n; } kinds[] = {{hand, sizeof hand / sizeof *hand}, {big, sizeof big / sizeof *big}, {knives, sizeof knives / sizeof *knives}};
            bool full = false;  // one kind had no free place
            for (const auto& kind : kinds)
                for (size_t i = 0; i < kind.n; ++i) {
                    const uint32_t w = A->weapon_find(C, kind.names[i]);
                    KeroWeaponV1 mine;
                    if (!w || A->weapon_ammo_get(C, nullptr, w, &mine) == KEROSENE_OK) continue;
                    const int32_t r = A->wheel_item_add(C, w);
                    if (r == KEROSENE_OK) {
                        const char* why = &kind == kinds ? "" : full ? ". You had no free place for another gun" : ". You own every pistol already, and your own are never touched";
                        return say(F("the %s is lent to you, in your hands%s", kind.names[i], why));
                    }
                    if (r == KEROSENE_ERROR) { full = true; break; }  // on to the next kind
                    if (r != KEROSENE_BUSY) return say("not in the wheel: " + whyNot(r, "wheel_item"));
                }
            say(full ? "nothing lent: you carry two handguns, two long guns and a knife. Put one away first" : "nothing lent: you own every weapon this test knows, and your own are never touched");
        }, nullptr) != KEROSENE_OK) say("the job queue is full: try again");
}
void KEROSENE_CALL weaponsBack(void*) {
    if (limitsBusy()) return;
    A->weapon_stat_clear(C, 0, 0), A->wheel_item_remove(C, 0);
    say(weaponsPageHasOn() ? "not all of it: see ViceHook.log" : "the spread is the gun's own again, and the lent weapon goes");
}
std::string readGun() {
    KeroWeaponV1 w;
    const int32_t r = A->weapon_ammo_get(C, nullptr, 0, &w);
    if (r != KEROSENE_OK) return r == KEROSENE_NOT_FOUND ? "no gun in your hands" : "can't be read";
    return F("%s, %d / %d", *w.name ? w.name : "a weapon", w.rounds, w.total - w.rounds);
}

void KEROSENE_CALL takeShot(void* overlay) {
    const int32_t r = A->screenshot(C, nullptr, overlay != nullptr, &g_shot);
    if (r != KEROSENE_OK) say(r == KEROSENE_LIMIT ? "two are still being saved: wait a moment" : "no screenshot: " + whyNot(r, "screenshot"));
}
std::string readShot() {
    char path[600] = "";
    if (!g_shot) return "none yet";
    const int32_t is = A->screenshot_state(C, g_shot, path, sizeof path);
    const std::string p = path;
    return (is == KEROSENE_SHOT_SAVED ? "saved: " : is == KEROSENE_SHOT_WAITING ? "being saved: " : "failed: ") + p.substr(p.find_last_of('\\') + 1);
}
void KEROSENE_CALL drawNew(void*, const KeroHudFrameV1* f) {
    A->draw_gradient(C, 0, 0, f->width, f->height, 0x201040F0, 0x0A1428F0, 0, 18, 0);        // the panel, top to bottom
    A->draw_gradient(C, 0, 0, f->width, f->height, 0xFF5FA2FF, 0x40C8FFFF, 1, 18, 4);        // its outline, left to right
    A->draw_text(C, 24, 18, "A panel that fades, with a pink to blue outline", 20, 0xFFFFFFFF, 0);
    A->draw_gradient(C, 24, 60, 200, 40, 0xFF0000FF, 0x0000FFFF, 1, 0, 0);
    A->draw_gradient(C, 24, 112, 200, 40, 0xFFFFFFFF, 0xFFFFFF00, 1, 20, 0);
    A->draw_text(C, 236, 70, "red to blue", 18, 0xFFFFFFFF, 0);
    A->draw_text(C, 236, 122, "white to nothing, round ends", 18, 0xFFFFFFFF, 0);
    if (!g_bmp) return;
    A->draw_image(C, g_bmp, 24, 176, 128, 64, 1);
    A->draw_text(C, 24, 246, "the whole picture", 16, 0xFFFFFFFF, 0);
    for (int i = 0; i < 4; ++i) A->draw_image_part(C, g_bmp, float(i) * 16, 0, 16, 32, 190 + float(i) * 48, 176, 32, 0, 1);  // 64 x 32, in four
    A->draw_text(C, 190, 246, "the same in four parts, side by side", 16, 0xFFFFFFFF, 0);
}
void buildWeaponsPages() {
    if (!KEROSENE_API_HAS(A, draw_image_part)) return;
    g_shot = 0;
    g_weaponsPage = A->menu_create(C, "API Test: Weapons");
    A->add_link(C, g_main, "Weapons", "Give one, its ammo, how it shoots, and the weapon wheel.", g_weaponsPage);
    A->add_action(C, g_weaponsPage, "Put It All Back", "How guns shoot is the game's own again, and the pistol this page lent you goes. Give Me a Pistol makes it yours, then it stays.", weaponsBack, nullptr);
    A->add_info(C, g_weaponsPage, "In Your Hands", "Your gun, its magazine and the spare rounds. The same numbers are in the game's corner.", [](void*, char* out, uint32_t cap) { putText(out, cap, g_liveGun.get(readGun)); }, nullptr);
    A->add_action(C, g_weaponsPage, "Lend Me a Weapon", "One you don't own: a pistol, else a bigger gun, else a knife. It's yours until Put It All Back or this addon stops. It needs a free place for it. Your own weapons are never touched.", wheelGun, nullptr);
    A->add_action(C, g_weaponsPage, "Full Ammo", "For the gun in your hands: a full magazine, and the most rounds the game lets it have (100 for a pistol). It stays when you switch guns.", fullAmmo, nullptr);
    A->add_action(C, g_weaponsPage, "Scatter My Gun's Bullets", "For the gun in your hands. Shoot a wall before and after: the holes are far apart now. Everyone who has such a gun shoots like that.", wideSpread, nullptr);
    A->add_action(C, g_weaponsPage, "Give Me a Pistol", "A Duke 1922 in your hands, for good: it's saved with your game.", giveGun, nullptr);

    g_shotsPage = A->menu_create(C, "API Test: Screenshots and Drawing");
    A->add_link(C, g_main, "Screenshots and Drawing", "Pictures of the game as files, fading colors, and parts of a picture.", g_shotsPage);
    A->add_action(C, g_shotsPage, "Take a Screenshot", "The game alone: this menu must not be in it.", takeShot, nullptr);
    A->add_action(C, g_shotsPage, "Take One with the Menu", "The same, with this menu in it, but only when ViceHook.ini has in_frame=1 under [overlay]. Without that it's the game alone.", takeShot, &g_shotsPage);
    A->add_info(C, g_shotsPage, "The Last One", "Its file is in Kerosene's data folder, in addons, kerosene.apitest, screenshots.", [](void*, char* out, uint32_t cap) { putText(out, cap, readShot()); }, nullptr);
    KeroHudDescV1 d = hudDesc("newdrawing", drawNew);
    d.name = "API Test: Better Drawing", d.width = 520, d.height = 280, d.anchor = KEROSENE_ANCHOR_RIGHT, d.x = -40, d.redraw_hz = 10;
    g_newDrawing = A->hud_create(C, &d);
    A->hud_set_visible(C, g_newDrawing, 0);
    A->add_toggle(C, g_shotsPage, "Show Better Drawing", "A panel at the right. It says what each thing should be.", 0, [](void*, int32_t v) { A->hud_set_visible(C, g_newDrawing, v); }, nullptr);
}
