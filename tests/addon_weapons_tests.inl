// undo_addons_test.cpp: the tests of Weapons, Screenshots, Better drawing and the three new events.
int32_t statSet(const Api* a, uint32_t w, int32_t s, float v) { return a->weapon_stat_set(a->context, w, s, v); }
Got statGet(const Api* a, uint32_t w, int32_t s) { float n = 77, o = 77; const int32_t r = a->weapon_stat_get(a->context, w, s, &n, &o); return {r, n, o}; }
int32_t wheelAdd(const Api* a, uint32_t w) { int32_t r = -99; inJobOf(a, 0, [&] { r = a->wheel_item_add(a->context, w); }); return r; }
int32_t gunGive(const Api* a, const uint64_t* p, uint32_t w, uint32_t f) { int32_t r = -99; inJobOf(a, 0, [&] { r = a->weapon_give(a->context, p, w, f); }); return r; }
int kindOf(const Api* a, undo::Kind k) { return undo::count(addons::byContext(a->context), k); }
bool mineHas(uint32_t w) { return gunsOf(game::me()).count(w) != 0; }

void testWeaponCalls() {
    both("weapons: find, give, list, ammo");
    const Api* a = M::A;
    void* c = M::C;
    Ped person;
    game::make(KEROSENE_ENTITY_PED, &person);
    const Ref him = refOf(person), gone = {9, 0x3ADE}, wheels = refOf(car(0));
    check(a->weapon_find(c, "duke 1922") == kDuke && a->weapon_find(c, "  Klose K17 ") == kKlose && !a->weapon_find(c, "nothing") && !a->weapon_find(c, "") && !a->weapon_find(c, nullptr) && !a->weapon_find(nullptr, "Duke 1922"), "by its name");
    check(a->weapon_give(c, nullptr, kDuke, 0) == KEROSENE_NOT_IN_JOB && !g_guns.gives, "only in a job");
    check(gunGive(a, nullptr, kDuke, 0) == KEROSENE_OK && mineHas(kDuke) && weapons::inHand(game::me()) == kNoGun, "given, not in hand");
    check(gunGive(a, nullptr, kKlose, 0) == KEROSENE_LIMIT && mineHas(kDuke), "no room: nothing is taken for it");
    check(gunGive(a, nullptr, kKlose, KEROSENE_WEAPON_REPLACE | KEROSENE_WEAPON_IN_HAND) == KEROSENE_OK && !mineHas(kDuke) && weapons::inHand(game::me()) == kKlose, "replaced, and in hand");
    check(gunGive(a, him.data(), kBat, 0) == KEROSENE_OK && gunsOf(person).count(kBat), "to another ped");
    check(gunGive(a, gone.data(), kBat, 0) == KEROSENE_BAD_HANDLE && gunGive(a, wheels.data(), kBat, 0) == KEROSENE_BAD_HANDLE && gunGive(a, nullptr, 0x123, 0) == KEROSENE_NOT_FOUND &&
          gunGive(a, nullptr, kNoGun, 0) == KEROSENE_BAD_ARG && gunGive(a, nullptr, 0, 0) == KEROSENE_BAD_ARG && gunGive(a, nullptr, kDuke, 4) == KEROSENE_BAD_ARG, "refused: gone, a car, no weapon, bare hands, nothing, a flag nobody knows");
    gunPut(person, kDuke, false);
    check(gunGive(a, him.data(), kDuke, 0) == KEROSENE_BUSY && !gunsOf(person)[kDuke].on, "it's put away"), gunsOf(person).erase(kDuke);
    g_guns.refuses = true;
    check(gunGive(a, him.data(), kDuke, 0) == KEROSENE_ERROR, "the game refuses it");
    g_guns.refuses = false;

    KeroWeaponV1 w[4];
    uint32_t n = 77;
    gunPut(game::me(), kNoGun), gunPut(game::me(), kBat), gunPut(game::me(), kDuke, false);
    check(a->weapon_list(c, nullptr, w, 4, &n) == KEROSENE_OK && n == 2, "two on the body: bare hands and one put away aren't listed", std::to_string(n));
    const KeroWeaponV1& k = w[0].weapon == kKlose ? w[0] : w[1];
    check(k.weapon == kKlose && k.in_hand == 1 && k.magazine == 8 && k.rounds == 8 && k.total == 40 && !strcmp(k.name, "Klose K17") && !(w[0].in_hand && w[1].in_hand), "all of it", k.name);
    w[1].weapon = 5;
    check(a->weapon_list(c, nullptr, w, 1, &n) == KEROSENE_OK && n == 2 && w[1].weapon == 5 && a->weapon_list(c, nullptr, nullptr, 0, &n) == KEROSENE_OK && n == 2, "a short list, and only the number");
    check(a->weapon_list(c, nullptr, nullptr, 1, &n) == KEROSENE_BAD_ARG && !n && a->weapon_list(c, nullptr, nullptr, 0, nullptr) == KEROSENE_BAD_ARG && a->weapon_list(c, gone.data(), w, 4, &n) == KEROSENE_BAD_HANDLE, "refused");
    for (uint32_t i = 1; i < 40; ++i) gunPut(person, 0x1000 + i);
    std::vector<KeroWeaponV1> many(64);
    check(a->weapon_list(c, him.data(), many.data(), 64, &n) == KEROSENE_OK && n == 40 && many[39].weapon, "forty of them", std::to_string(n));

    const auto get = [&](uint32_t x) { a->weapon_ammo_get(c, nullptr, x, w); return util::fmt("%d of %d, %d", w->rounds, w->magazine, w->total); };
    const auto set = [&](uint32_t x, int r, int t) { return a->weapon_ammo_set(c, nullptr, x, r, t); };
    check(get(0) == "8 of 8, 40" && w->weapon == kKlose, "0: the one in hand", get(0));
    check(set(kKlose, 3, KEROSENE_AMMO_KEEP) == KEROSENE_OK && get(kKlose) == "3 of 8, 40" && set(0, KEROSENE_AMMO_KEEP, 100) == KEROSENE_OK && get(0) == "3 of 8, 100", "one, then the other", get(0));
    check(set(0, 9999, 9999) == KEROSENE_OK && get(0) == "8 of 8, 9999" && g_guns.kept[kKlose] == 9999, "more than it holds: full, and the game is told", get(0));
    gunsOf(game::me())[kKlose].hidden = true, g_guns.kept.clear();
    check(get(0) == "8 of 8, 9999" && w->in_hand && set(0, 2, 60) == KEROSENE_OK && get(kKlose) == "2 of 8, 60" && g_guns.kept.empty(), "ViceHook doesn't see it: Kerosene does", get(0));
    const auto times = [&] {  // how often the list has it
        n = 0, a->weapon_list(c, nullptr, many.data(), 64, &n);
        return std::count_if(many.begin(), many.begin() + n, [](const KeroWeaponV1& x) { return x.weapon == kKlose; });
    };
    check(times() == 1, "and it's listed, once");
    g_guns.refuses = true, check(set(0, 1, 61) == KEROSENE_ERROR, "not now"), g_guns.refuses = false, gunsOf(game::me())[kKlose].hidden = false;
    check(times() == 1 && set(0, 9999, 9999) == KEROSENE_OK, "seen by both: once");
    g_guns.most = 100, g_guns.kept.clear();
    check(set(0, 9999, 500) == KEROSENE_OK && get(0) == "8 of 8, 100" && set(0, 2, KEROSENE_AMMO_KEEP) == KEROSENE_OK && get(0) == "2 of 8, 100", "never more than the game keeps", get(0));
    check(set(0, KEROSENE_AMMO_KEEP, 40) == KEROSENE_OK && g_guns.kept.empty() && set(0, 9999, 9999) == KEROSENE_OK && get(0) == "8 of 8, 100" && g_guns.kept[kKlose] == 100, "all it can have, in one go", get(0));
    g_guns.most = 0, set(0, 9999, 9999);
    check(set(0, KEROSENE_AMMO_KEEP, 5) == KEROSENE_OK && get(0) == "5 of 8, 5", "fewer in all than in the magazine", get(0));
    check(set(0, 7, KEROSENE_AMMO_KEEP) == KEROSENE_OK && get(0) == "7 of 8, 7", "more in it than there are: some more", get(0));
    check(set(0, 0, 0) == KEROSENE_OK && get(0) == "0 of 8, 0", "none", get(0));
    gunsOf(game::me())[kKlose].rounds = 9, gunsOf(game::me())[kKlose].total = 20;  // one in the barrel
    check(set(0, 9, 30) == KEROSENE_OK && get(0) == "9 of 8, 30", "one more in the barrel stays", get(0));
    const int sets = g_guns.sets;
    check(set(0, KEROSENE_AMMO_KEEP, KEROSENE_AMMO_KEEP) == KEROSENE_OK && set(0, 9, 30) == KEROSENE_OK && g_guns.sets == sets, "nothing to change: nothing is written");
    for (const auto& b : {std::pair<int, int>{-2, 1}, {1, -2}, {100001, 1}, {1, 100001}, {INT32_MIN, 0}, {0, INT32_MAX}}) check(set(0, b.first, b.second) == KEROSENE_BAD_ARG, "a number that can't be");
    check(set(kDuke, 1, 1) == KEROSENE_NOT_FOUND && a->weapon_ammo_get(c, nullptr, kDuke, w) == KEROSENE_NOT_FOUND && !w->weapon && a->weapon_ammo_get(c, him.data(), 0, w) == KEROSENE_NOT_FOUND, "put away, or empty hands");
    g_guns.refuses = true, check(set(0, 1, 1) == KEROSENE_ERROR, "it changed in the same moment"), g_guns.refuses = false;
    g_guns.unread = true, check(set(0, 1, 1) == KEROSENE_ERROR && a->weapon_list(c, nullptr, w, 4, &n) == KEROSENE_ERROR && !n, "can't be read"), g_guns.unread = false;
    g.loading = true;
    check(a->weapon_list(c, nullptr, w, 4, &n) == KEROSENE_ERROR && gunGive(a, nullptr, kDuke, 0) == KEROSENE_ERROR && wheelAdd(a, kDuke) == KEROSENE_ERROR, "no player on a loading screen");
    g.loading = false;
    press(kSettings, "API Test"), frames(5);
    check(mineHas(kKlose) && gunsOf(person).count(kBat) && !g_guns.bad, "the addon stops: what it gave stays", std::to_string(g_guns.bad));
}

void testWeaponStats() {
    both("weapons: how they shoot");
    const Api *a = M::A, *b = P::A;
    const float own = stockStat(kDuke, "accuracy_spread");
    check(isValue(statGet(a, kDuke, KEROSENE_WEAPON_SPREAD), own, own), "read");
    check(statSet(a, kDuke, KEROSENE_WEAPON_SPREAD, 0) == KEROSENE_OK && isValue(statGet(b, kDuke, KEROSENE_WEAPON_SPREAD), 0, own) && kindOf(a, undo::Kind::WeaponStat) == 1, "set, and its own is known to all");
    const int sets = g_guns.sets;
    for (int i = 0; i < 100; ++i) statSet(a, kDuke, KEROSENE_WEAPON_SPREAD, 0), frame();
    check(g_guns.sets == sets, "the same each frame costs nothing");
    check(statSet(b, kDuke, KEROSENE_WEAPON_SPREAD, 5) == KEROSENE_OK && isValue(statGet(a, kDuke, KEROSENE_WEAPON_SPREAD), 5, own), "the last wins");
    check(b->weapon_stat_clear(b->context, kDuke, KEROSENE_WEAPON_SPREAD) == KEROSENE_OK && isValue(statGet(a, kDuke, KEROSENE_WEAPON_SPREAD), 0, own), "and the one before is back");
    static const char* const names[] = {"accuracy_spread", "recoil_accuracy_max", "recoil_error_time", "recoil_recovery_rate"};
    for (int s = 1; s <= 4; ++s) check(statSet(a, kKlose, s, 10 + float(s)) == KEROSENE_OK && statOf(kKlose, names[s - 1]) == 10 + float(s), std::string("the right one: ") + names[s - 1]);
    check(a->weapon_stat_clear(a->context, 0, KEROSENE_WEAPON_SPREAD) == KEROSENE_OK && kindOf(a, undo::Kind::WeaponStat) == 3 && statOf(kDuke, names[0]) == own, "one stat of every weapon");
    statSet(a, kDuke, 2, 1);
    check(a->weapon_stat_clear(a->context, kKlose, 0) == KEROSENE_OK && kindOf(a, undo::Kind::WeaponStat) == 1 && statOf(kDuke, names[1]) == 1, "every stat of one weapon");
    check(a->weapon_stat_clear(a->context, 0, 0) == KEROSENE_OK && a->weapon_stat_clear(a->context, 0, 0) == KEROSENE_OK && gunsNow().empty(), "all, twice", gunsNow());
    for (float v : {-0.01f, 100.01f, std::nanf(""), HUGE_VALF}) check(statSet(a, kDuke, 1, v) == KEROSENE_BAD_ARG, "a value that can't be");
    float x = 0;
    check(statSet(a, kDuke, 0, 1) == KEROSENE_BAD_ARG && statSet(a, kDuke, 5, 1) == KEROSENE_BAD_ARG && statSet(a, 0, 1, 1) == KEROSENE_BAD_ARG && a->weapon_stat_clear(a->context, 0, 5) == KEROSENE_BAD_ARG &&
          a->weapon_stat_get(a->context, kDuke, 1, nullptr, nullptr) == KEROSENE_BAD_ARG && a->weapon_stat_get(a->context, kDuke, 1, nullptr, &x) == KEROSENE_OK && x == own, "refused; either may be NULL");
    check(statSet(a, kBat, 1, 1) == KEROSENE_NOT_FOUND && statGet(a, kBat, 1).r == KEROSENE_NOT_FOUND && statSet(a, 0x123, 1, 1) == KEROSENE_NOT_FOUND && !kindOf(a, undo::Kind::WeaponStat), "a bat has none");
    setNumber("Weapon Changes Per Addon", 2);
    check(statSet(a, kDuke, 1, 1) == KEROSENE_OK && statSet(a, kDuke, 2, 1) == KEROSENE_OK && statSet(a, kDuke, 3, 1) == KEROSENE_LIMIT && statSet(a, kDuke, 2, 3) == KEROSENE_OK && statSet(b, kDuke, 3, 1) == KEROSENE_OK, "each its share");
    check(has(text(kShared, "Weapon Changes"), "3 of 128"), "on Shared Limits", text(kShared, "Weapon Changes"));
    press(kSettings, "API Test"), press(kSettings, "API Test Partner"), frames(5);
    check(gunsNow().empty(), "stopped", gunsNow());
    isBack();
}

// The player's own No Spread and Gunplay sliders write the same numbers
void testTuned() {
    both("weapons: No Spread and an addon");
    const Api *a = M::A;
    const float own = stockStat(kDuke, "accuracy_spread");
    const auto is = [] { return statOf(kDuke, "accuracy_spread"); };
    statSet(a, kDuke, 1, 30), statSet(a, kDuke, 3, 7);
    gunTune(kDuke, true);
    check(is() == 0 && statOf(kDuke, "recoil_error_time") == 7, "the player's wins; the bloom's time isn't theirs");
    check(statSet(a, kDuke, 1, 5) == KEROSENE_BUSY && statSet(a, kKlose, 4, 5) == KEROSENE_BUSY && statSet(a, kDuke, 3, 8) == KEROSENE_OK && is() == 0, "KEROSENE_BUSY meanwhile");
    check(statGet(a, kDuke, 1).own == own && statGet(a, kDuke, 2).own == stockStat(kDuke, "recoil_accuracy_max"), "the game's own is known all the same");
    gunTune(kDuke, false);
    check(is() == 30, "off: the addon's is back", std::to_string(is()));
    gunTune(kDuke, true), a->weapon_stat_clear(a->context, 0, 0), gunTune(kDuke, false);
    check(is() == own && gunsNow().empty(), "cleared meanwhile: the game's own", gunsNow());
    gunTune(kDuke, true), gunTune(kDuke, false);
    statSet(a, kDuke, 1, 30), gunTune(kDuke, true), press(kSettings, "API Test"), gunTune(kDuke, false);
    check(is() == own && gunsNow().empty(), "stopped meanwhile", gunsNow());
    isBack();
}
void testWheelItems() {
    const Api *a = nullptr, *b = nullptr;
    const auto run = [&](const char* name) { both(name), a = M::A, b = P::A; };
    run("weapons: the wheel");
    const auto remove = [](const Api* x, uint32_t w) { return x->wheel_item_remove(x->context, w); };
    const auto lent = [] { return gunsLent() + int(g_guns.listed.size()); };
    check(a->wheel_item_add(a->context, kDuke) == KEROSENE_NOT_IN_JOB && !g_guns.gives, "only in a job");
    check(wheelAdd(a, kDuke) == KEROSENE_OK && mineHas(kDuke) && wheelAdd(a, kDuke) == KEROSENE_OK && g_guns.gives == 1 && kindOf(a, undo::Kind::WheelItem) == 1, "in, once");
    check(wheelAdd(b, kDuke) == KEROSENE_OK && remove(a, kDuke) == KEROSENE_OK && (frames(5), mineHas(kDuke)), "another one has it too: it stays");
    check(remove(a, kDuke) == KEROSENE_BAD_HANDLE && remove(b, kDuke) == KEROSENE_OK && mineHas(kDuke), "nothing waits in the call");
    frames(3);
    check(!mineHas(kDuke) && !lent(), "and a moment later it's out");
    check(wheelAdd(a, 0) == KEROSENE_BAD_ARG && wheelAdd(a, kNoGun) == KEROSENE_BAD_ARG && wheelAdd(a, 0x123) == KEROSENE_NOT_FOUND && remove(a, 0x123) == KEROSENE_BAD_HANDLE && remove(a, 0) == KEROSENE_OK && !kindOf(a, undo::Kind::WheelItem), "refused");
    check(wheelAdd(a, kModGun) == KEROSENE_OK && remove(a, 0) == KEROSENE_OK && (frames(5), !mineHas(kModGun)), "another mod's own weapon");
    g_guns.refuses = true;
    check(wheelAdd(a, kDuke) == KEROSENE_ERROR && !kindOf(a, undo::Kind::WheelItem), "the game refuses it: no place is taken");
    g_guns.refuses = false, frames(5);

    gunPut(game::me(), kBat);
    check(wheelAdd(a, kBat) == KEROSENE_OK && remove(a, kBat) == KEROSENE_OK && (frames(5), mineHas(kBat)), "one of the player's own stays theirs");
    gunPut(game::me(), kKlose, false);
    check(wheelAdd(a, kKlose) == KEROSENE_BUSY && (frames(5), mineHas(kKlose)) && !kindOf(a, undo::Kind::WheelItem), "one the player put away: left alone");
    g_guns.full = true;
    check(wheelAdd(a, kDuke) == KEROSENE_ERROR && !mineHas(kDuke) && !kindOf(a, undo::Kind::WheelItem) && !g_guns.bad, "no free place: nothing is left in their locker");
    g_guns.full = false, frames(5);
    check(wheelAdd(a, kDuke) == KEROSENE_OK, "in");
    gunsOf(game::me())[kDuke].on = false;
    check(wheelAdd(b, kDuke) == KEROSENE_OK && kindOf(b, undo::Kind::WheelItem) == 1, "one of an addon's that's put away isn't the player's");
    remove(b, 0), remove(a, 0), frames(5);
    check(!mineHas(kDuke) && mineHas(kKlose) && mineHas(kBat), "a lent one that's put away goes too, the player's stay");

    // Out and in again before the job runs
    wheelAdd(a, kDuke), remove(a, kDuke);
    check(wheelAdd(a, kDuke) == KEROSENE_OK && (frames(5), mineHas(kDuke)), "wanted again: it stays");
    remove(a, kDuke), frames(5);
    // The addon is switched off while the give waits
    int32_t r = -99;
    g_guns.whileGiving = [] { press(kSettings, "API Test"); };
    inJobOf(a, 0, [&] { r = a->wheel_item_add(a->context, kDuke); });
    check(r == KEROSENE_NOT_ACTIVE, "stopped while it waited", std::to_string(r));
    frames(5);
    check(!mineHas(kDuke) && !lent(), "and the weapon goes again");
    // While the player is gone
    g_case = "weapons: the wheel, on a loading screen";
    wheelAdd(b, kDuke), g.loading = true, press(kSettings, "API Test Partner"), frames(50);
    check(mineHas(kDuke), "nobody to take it from");
    g.loading = false, frames(5);
    check(!mineHas(kDuke) && !lent() && mineHas(kBat) && !g_guns.bad, "taken out when the player is back", std::to_string(g_guns.bad));
    isBack();

    // Jason and Lucia each have weapons of their own. The game's Kerosene gives; another mod's ViceHook does, and that takes from whoever the player is
    const auto be = [](int lead, int n = 100) { closet::w.lead = lead, frames(n); };
    const auto mark = [] { for (auto& w : gunsOf(game::me())) w.second.lent = true; };  // given again by Kerosene: the test can't tell
    for (const uint32_t w : {kDuke, kModGun}) {
        run(w == kDuke ? "weapons: the wheel, and Lucia" : "weapons: the wheel, and Lucia, another mod's");
        be(0, 1), gunPut(game::me(), w), be(1);
        check(wheelAdd(a, w) == KEROSENE_OK && g_guns.listed.count(w) == (w == kModGun), "lent to Jason"), be(0), gunScript();
        remove(a, 0), frames(100);
        check(mineHas(w) && !g_guns.bad, "Lucia's own stays hers"), gunsOf(game::me()).erase(w), be(1);
        check(!mineHas(w) && !lent(), "and Jason's goes when the player is Jason again", gunsNow());
        check(wheelAdd(a, w) == KEROSENE_OK, "again"), be(0, 400), gunScript();
        if (w == kDuke) mark();
        frames(5), check(mineHas(w), "Lucia is lent one too");
        remove(a, 0), frames(5), check(!mineHas(w) && gunsLent() == 1, "hers goes"), be(1);
        check(!lent() && !g_guns.bad, "and his, when it's his turn", gunsNow());
        isBack();
    }
    run("weapons: the wheel, and Lucia's own bat");
    be(0), gunPut(game::me(), kBat), check(wheelAdd(a, kBat) == KEROSENE_OK, "Lucia's own bat"), be(1), gunScript(), remove(a, 0), frames(5);
    check(!mineHas(kBat) && !lent(), "the one Jason was lent goes"), be(0), check(mineHas(kBat) && !g_guns.bad, "hers doesn't"), be(1);
    isBack();

    run("weapons: a wheel that ViceHook doesn't see");
    g_guns.blind = true;
    check(wheelAdd(a, kDuke) == KEROSENE_OK && mineHas(kDuke) && g_guns.gives == 1 && g_guns.listed.empty(), "it's there all the same");
    gunsOf(game::me()).erase(kDuke), frames(100), check(!mineHas(kDuke), "lost: not at once"), frames(200), mark();
    check(mineHas(kDuke) && g_guns.gives == 2, "but given again", std::to_string(g_guns.gives));
    be(0, 400), mark(), check(mineHas(kDuke), "Lucia gets one too"), be(1);
    remove(a, 0), frames(5), check(!mineHas(kDuke), "his goes"), be(0), check(!mineHas(kDuke) && !lent() && !g_guns.bad, "and hers"), be(1);
    gunPut(game::me(), kBat), check(wheelAdd(a, kBat) == KEROSENE_OK && remove(a, 0) == KEROSENE_OK && (frames(100), mineHas(kBat)) && !g_guns.bad, "the player's own stays theirs");
    isBack();

    run("weapons: a lent one becomes the player's");
    check(wheelAdd(a, kDuke) == KEROSENE_OK && gunGive(a, nullptr, kDuke, 0) == KEROSENE_OK, "lent, then given for good");
    gunsOf(game::me())[kDuke].lent = false;
    remove(a, 0), frames(100), check(mineHas(kDuke) && !g_guns.bad, "it stays");
    check(wheelAdd(b, kDuke) == KEROSENE_OK && remove(b, 0) == KEROSENE_OK && (frames(100), mineHas(kDuke)) && !g_guns.bad, "also after another one had it in the wheel");
    gunsOf(game::me()).erase(kDuke), frames(100), gunScript();
    check(!mineHas(kDuke) && !lent(), "sold: nobody gives it again", gunsNow());
    gunPut(game::me(), kDuke), check(wheelAdd(a, kDuke) == KEROSENE_OK, "their own"), gunsOf(game::me()).erase(kDuke), frames(400), mark(), frames(5);
    remove(a, 0), frames(5), check(!mineHas(kDuke) && !lent() && !g_guns.bad, "lost, and lent again: that one goes", gunsNow());
    isBack();

    run("weapons: the wheel, after a load");
    const auto load = [](bool same) {
        g.loading = true, frames(5);
        if (!same) gunsOf(game::me()).erase(kDuke), gunPut(game::me(), kDuke);
        g.loading = false, frames(5);
    };
    wheelAdd(a, kDuke), frames(100), load(true), remove(a, 0), frames(5);
    check(!mineHas(kDuke) && !lent(), "the same one is still the lent one", gunsNow());
    wheelAdd(a, kDuke), frames(100), load(false), remove(a, 0), frames(100);
    check(mineHas(kDuke) && !g_guns.bad, "a save with one of their own: it stays");
    gunsOf(game::me()).erase(kDuke), frames(100);
    check(!lent(), "and ViceHook's list is empty when it can be", gunsNow());
    isBack();

    run("weapons: the wheel, never the player's own");
    const auto stop = [&] { remove(a, 0), frames(100); };
    be(1), check(wheelAdd(a, kDuke) == KEROSENE_OK, "lent to Jason"), be(0, 1), gunPut(game::me(), kKlose), frames(600);
    check(!mineHas(kDuke) && g_guns.gives == 1, "Lucia has no room for it", std::to_string(g_guns.gives));
    gunsOf(game::me()).erase(kKlose), gunPut(game::me(), kDuke), stop();
    check(mineHas(kDuke) && !g_guns.bad, "then she buys one: it's hers"), be(1);
    check(!mineHas(kDuke) && !lent(), "Jason's goes", gunsNow());
    gunPut(game::me(), kDuke), check(wheelAdd(a, kDuke) == KEROSENE_OK, "Jason's own");
    const Gun his = gunsOf(game::me())[kDuke];
    g_guns.refuses = true, gunsOf(game::me()).erase(kDuke), frames(600), g_guns.refuses = false, gunsOf(game::me())[kDuke] = his, stop();
    check(mineHas(kDuke) && !g_guns.bad, "a mission takes it and hands it back: still his");
    gunsOf(game::me()).erase(kDuke), check(wheelAdd(a, kDuke) == KEROSENE_OK, "lent");
    const Gun ours = gunsOf(game::me())[kDuke];
    g_guns.refuses = true, gunsOf(game::me()).erase(kDuke), frames(600), gunsOf(game::me())[kDuke] = ours, stop(), g_guns.refuses = false;
    check(!mineHas(kDuke) && !lent() && undo::g_lentGuns.empty(), "the lent one handed back: it goes", gunsNow());
    isBack();

    run("weapons: the wheel, no room and a gun the game keeps");
    check(wheelAdd(a, kDuke) == KEROSENE_OK, "lent"), gunsOf(game::me()).erase(kDuke), g_guns.full = true, frames(60 * 20);
    check(g_guns.gives == 2 && !mineHas(kDuke), "no room later: tried once, nothing left behind", std::to_string(g_guns.gives));
    g_guns.full = false, frames(60 * 25), mark(), check(mineHas(kDuke) && g_guns.gives == 3, "there's room again: it's back", std::to_string(g_guns.gives));
    g_guns.keeps = 1, remove(a, 0), frames(60 * 20);
    check(mineHas(kDuke) && g_guns.keeps == 2, "the game keeps it: asked once", std::to_string(g_guns.keeps));
    g_guns.keeps = 0, frames(60 * 15), check(!mineHas(kDuke) && !lent() && undo::g_wheel.empty(), "and again later: gone", gunsNow());
    isBack();

    // Kerosene starts again: what it knew is only in the file
    run("weapons: the wheel, after a restart");
    const auto restart = [] { undo::g_wheel.clear(), undo::g_lentGuns.clear(), undo::g_wheelJob = false, undo::g_lentNext = 0, undo::start(); };
    check(wheelAdd(a, kDuke) == KEROSENE_OK && util::g_lentFile.find("63701876") != std::string::npos, "lent, and written down", util::g_lentFile);
    remove(a, 0), restart(), frames(400);
    check(!mineHas(kDuke) && !lent() && util::g_lentFile.find("63701876") == std::string::npos && undo::g_lentGuns.empty(), "nobody wants it: taken back", gunsNow());
    check(wheelAdd(a, kDuke) == KEROSENE_OK, "lent"), restart(), undo::g_list.erase(std::remove_if(undo::g_list.begin(), undo::g_list.end(), [](const undo::Entry& e) { return e.key.kind == undo::Kind::WheelItem; }), undo::g_list.end());
    check(wheelAdd(a, kDuke) == KEROSENE_OK && g_guns.gives == 2, "asked for again: it's the same one"), stop();
    check(!mineHas(kDuke) && !lent() && !g_guns.bad, "and it goes", gunsNow());
    check(wheelAdd(a, kDuke) == KEROSENE_OK && gunGive(a, nullptr, kDuke, 0) == KEROSENE_OK, "lent, then given for good"), gunsOf(game::me())[kDuke].lent = false, remove(a, 0), restart(), frames(400);
    check(mineHas(kDuke) && !g_guns.bad, "theirs, after a restart too"), gunsOf(game::me()).erase(kDuke);
    gunPut(game::me(), kDuke), util::g_lentFile = "; x\n63701876 1 FFFF\nrubbish\n63701876\n", restart(), frames(400);
    check(mineHas(kDuke) && !g_guns.bad && undo::g_lentGuns.size() == 1, "another one with the same name is left alone", std::to_string(undo::g_lentGuns.size()));
    gunPut(game::me(), kKlose, false);
    check(gunGive(a, nullptr, kKlose, KEROSENE_WEAPON_REPLACE) == KEROSENE_BUSY && mineHas(kKlose) && mineHas(kDuke), "one in their locker is never replaced");
    undo::g_lentGuns.clear();
    for (uint64_t i = 1; i <= 100; ++i) { const uint64_t id[2] = {1, 1000 + i}; undo::lentAdd(kBat, id); if (i == 3) { const uint64_t k[2] = {1, 7}; undo::lentAdd(kKlose, k); } }
    check(undo::g_lentGuns.size() == 7 && undo::g_lentGuns[0].weapon == kKlose && undo::g_lentGuns.back().guid[1] == 1100, "one dropped over and over doesn't push out another", std::to_string(undo::g_lentGuns.size()));
    undo::g_lentGuns.clear();
    isBack();

    run("weapons: the wheel, a call that faults");
    g.always = "gun z", wheelAdd(a, kModGun), g.always = nullptr, frames(100);
    gunsOf(game::me()).clear(), gunPut(game::me(), kModGun), remove(a, 0), press(kSettings, "API Test"), frames(100);
    check(mineHas(kModGun) && !g_guns.bad, "nothing was lent: the player's own isn't taken", gunsNow());
    isBack();

    both("weapons: the wheel's share");
    setNumber("Wheel Weapons Per Addon", 1);
    check(wheelAdd(M::A, kDuke) == KEROSENE_OK && wheelAdd(M::A, kBat) == KEROSENE_LIMIT && !mineHas(kBat) && wheelAdd(P::A, kBat) == KEROSENE_OK, "one each, and past it nothing is given");
    addons::effectsOff(), frames(5);
    check(!mineHas(kDuke) && !mineHas(kKlose), "Turn Everything Off");
    isBack();
}

std::string g_shotPath;
int g_shots = 0, g_shotOverlay = -1;
std::map<int, int> g_shotIs;
int fShot(const char* path, BOOL overlay) { mayFault("shot"); return g_shotPath = path, g_shotOverlay = overlay, g_guns.refuses ? 0 : (g_shotIs[++g_shots] = 0, g_shots); }
int fShotIs(int id) { mayFault("shot state"); return g_shotIs.count(id) ? g_shotIs[id] : -1; }
void testShots() {
    both("screenshots");
    g_shotIs.clear();
    const Api* a = M::A;
    const auto shot = [](const Api* x, const char* p, int32_t* id, int32_t over = 0) { return x->screenshot(x->context, p, over, id); };
    const auto done = [](int r = 1) { for (auto& s : g_shotIs) if (!s.second) s.second = r; };
    char path[600] = "x";
    int32_t id = 0, two = 0, x = 9;
    check(shot(a, "Bilder/\xC3\xA4/one.png", &id, 1) == KEROSENE_OK && id > 0 && g_shotOverlay == 1 && has(g_shotPath, "\\addons\\kerosene.apitest\\Bilder\\\xC3\xA4\\one.png"), "in its own folder", g_shotPath);
    check(std::filesystem::is_directory(folderOf(a) + L"Bilder\\\x00E4"), "which is made");
    check(a->screenshot_state(a->context, id, path, sizeof path) == KEROSENE_SHOT_WAITING && path == g_shotPath, "waits, and says where", path);
    check(shot(a, nullptr, &two) == KEROSENE_OK && two != id && !g_shotOverlay && has(g_shotPath, "\\screenshots\\2") && has(g_shotPath, ".png"), "by the date", g_shotPath);
    check(shot(a, nullptr, &x) == KEROSENE_LIMIT && !x && shot(P::A, "a.png", &x) == KEROSENE_OK, "two each");
    done();
    check(a->screenshot_state(a->context, id, nullptr, 0) == KEROSENE_SHOT_SAVED && P::A->screenshot_state(P::A->context, id, path, sizeof path) == KEROSENE_SHOT_FAILED && !*path && a->screenshot_state(a->context, 12345, path, 1) == KEROSENE_SHOT_FAILED, "saved; not another addon's");
    g_shotIs.clear();
    check(a->screenshot_state(a->context, id, nullptr, 0) == KEROSENE_SHOT_SAVED, "ViceHook forgets, Kerosene doesn't");
    std::set<std::string> names;
    for (int i = 0; i < 5; ++i) check(shot(a, nullptr, &x) == KEROSENE_OK, "one more"), names.insert(g_shotPath), done(-1);
    check(names.size() == 5 && a->screenshot_state(a->context, x, nullptr, 0) == KEROSENE_SHOT_FAILED, "five in a second: five names; one that failed");
    for (int i = 0; i < 16; ++i) shot(a, "same.png", &x), done();
    check(a->screenshot_state(a->context, x, nullptr, 0) == KEROSENE_SHOT_SAVED && a->screenshot_state(a->context, id, nullptr, 0) == KEROSENE_SHOT_FAILED, "the last 16");
    const std::string whole = util::toUtf8(g_dir) + "whole.png";
    check(shot(a, whole.c_str(), &x) == KEROSENE_OK && g_shotPath == whole, "a whole path", g_shotPath), done();
    for (const char* bad : {"", "x", ".png", "a/.png", "x.jpg", "../x.png", "a/../x.png", "a/./x.png", "/x.png", "a//x.png", "a /x.png", "C:x.png", "a?.png", "a\n.png", "C:/../x.png", "\xFF.png", "NUL.png", "con.png", "aux/x.png", "a/COM1.tar.png", "lpt9 .png"}) x = 9, check(shot(a, bad, &x) == KEROSENE_BAD_ARG && !x, std::string("no path: ") + bad);
    check(a->screenshot(a->context, nullptr, 0, nullptr) == KEROSENE_BAD_ARG, "nowhere for its number");
    fclose(_wfopen((folderOf(a) + L"afile").c_str(), L"wb"));
    check(shot(a, "afile/x.png", &x) == KEROSENE_ERROR, "a file where the folder should be");
    g_guns.refuses = true, check(shot(a, "b.png", &x) == KEROSENE_ERROR && !x, "refused"), g_guns.refuses = false;
}

struct Drawn { std::string what; float v[12]; int n; };
std::vector<Drawn> g_new;  // drawGradient, drawImagePart
void fGradient(float x, float y, float w, float h, uint32_t from, uint32_t to, int dir, float radius, float line) { g_new.push_back({util::fmt("gradient %08X %08X %d", from, to, dir), {x, y, w, h, radius, line}, 6}); }
void fImagePart(int t, float sx, float sy, float sw, float sh, float x, float y, float w, float h, float op) { g_new.push_back({util::fmt("part of %d", t), {sx, sy, sw, sh, x, y, w, h, op}, 9}); }
std::function<void()> g_drawing;
void testNewDrawing() {
    both("gradients and parts of images");
    const Api* a = M::A;
    void* c = M::C;
    std::vector<uint32_t> px(64 * 32, ~0u);
    const KeroTexture t = a->texture_create(c, 64, 32, px.data());
    KeroHudDescV1 d;
    memset(&d, 0, sizeof d);
    d.size = sizeof d, d.id = "new", d.name = "New", d.width = 1920, d.height = 1080, d.anchor = KEROSENE_ANCHOR_TOP_LEFT;
    d.draw = [](void*, const KeroHudFrameV1*) { g_drawing(); };
    KeroHud w = 0;
    g_drawing = [] {};
    const auto draws = [&](std::function<void()> f) { g_drawing = std::move(f), g_new.clear(), frames(2); return g_new.size(); };
    check((w = a->hud_create(c, &d)) != 0, "a widget");
    check(draws([&] { a->draw_gradient(c, 10, 20, 200, 100, 0xFF0000FF, 0x0000FF80, 1, 9999, 4); }), "a gradient");
    if (!g_new.empty()) check(has(g_new[0].what, "gradient FF0000FF 0000FF80 1") && fabs(g_new[0].v[2] / g_new[0].v[3] * 1920 / 1080 - 2) < 0.05f && fabs(g_new[0].v[4] - g_new[0].v[3] / 2) < 0.002f && g_new[0].v[5] > 0, "its colors, way, shape, corners and line", g_new[0].what);
    check(draws([&] { a->draw_image_part(c, t, 16, 8, 16, 8, 100, 100, 32, 0, 1); }), "a part");
    if (!g_new.empty()) { const float* v = g_new[0].v; check(v[0] == 16 && v[1] == 8 && v[2] == 16 && v[3] == 8 && fabs(v[6] * 1920 - 2 * v[7] * 1080) < 1.5f && v[8] == 1, "h 0 keeps its shape", util::fmt("%g %g", v[6], v[7])); }
    check(draws([&] { a->draw_image_part(c, t, 48, 0, 32, 32, 0, 0, 200, 200, 1); }), "half outside");
    if (!g_new.empty()) { const float* v = g_new[0].v; check(v[0] == 48 && v[2] == 16 && v[3] == 32 && fabs(v[6] * 1920 * 2 - v[7] * 1080) < 1.5f, "only the half that's in it"); }
    check(!draws([&] {
        for (float bad : {std::nanf(""), HUGE_VALF}) a->draw_gradient(c, bad, 0, 9, 9, ~0u, ~0u, 0, 0, 0), a->draw_gradient(c, 0, 0, 9, 9, ~0u, ~0u, 0, bad, 0), a->draw_image_part(c, t, bad, 0, 9, 9, 0, 0, 9, 9, 1), a->draw_image_part(c, t, 0, 0, 9, 9, 0, 0, 9, 9, bad);
        a->draw_gradient(c, 0, 0, 0, 9, ~0u, ~0u, 0, 0, 0), a->draw_gradient(c, 0, 0, 9, 9, 0xFFFFFF00, 0xFFFFFF00, 0, 0, 0);
        a->draw_image_part(c, t, 64, 0, 9, 9, 0, 0, 9, 9, 1), a->draw_image_part(c, t, 0, 0, 0, 9, 0, 0, 9, 9, 1), a->draw_image_part(c, 0, 0, 0, 9, 9, 0, 0, 9, 9, 1), a->draw_image_part(c, t + 50, 0, 0, 9, 9, 0, 0, 9, 9, 1);
    }), "nothing for bad numbers, no size, no color, outside, or no picture");
    g_new.clear(), a->draw_gradient(c, 0, 0, 9, 9, ~0u, ~0u, 0, 0, 0), a->draw_image_part(c, t, 0, 0, 9, 9, 0, 0, 9, 9, 1);
    check(g_new.empty(), "and nothing outside a draw function");
    a->hud_remove(c, w);
}

struct Sub { std::string name; addons::bus::Handler fn; };
std::map<int, Sub> g_subs;
std::vector<Ped> g_dressedNow;
int g_dressedAsked = 0, g_phoneLooks = 0;
int fDressed(Ped* out, int cap) { ++g_dressedAsked; for (size_t i = 0; i < g_dressedNow.size() && int(i) < cap; ++i) out[i] = g_dressedNow[i]; return int(g_dressedNow.size()); }
uint32_t fFocused() { return ++g_phoneLooks, 0; }
void raise(const char* name, const char* json) { const auto now = g_subs; for (const auto& s : now) if (s.second.name == name) s.second.fn(name, json, nullptr); }
std::vector<std::string> g_told;
void KEROSENE_CALL told(void*, const KeroEventV1* e) {
    const auto* d = e->data;
    if (e->type == KEROSENE_EVENT_WHEEL_ITEM_CHOSEN && e->data_size == sizeof(KeroWheelItemEventV1)) g_told.push_back(util::fmt("wheel %08X", static_cast<const KeroWheelItemEventV1*>(d)->weapon));
    else if (e->type == KEROSENE_EVENT_PHONE_SELECT && e->data_size == sizeof(KeroPhoneSelectEventV1)) { const auto* p = static_cast<const KeroPhoneSelectEventV1*>(d); g_told.push_back(util::fmt("phone %08X %d %08X", p->app, p->home, p->item)); }
    else if (e->type == KEROSENE_EVENT_PED_DRESSED && e->data_size == sizeof(KeroPedDressedEventV1)) g_told.push_back(util::fmt("dressed %d", int(static_cast<const KeroPedDressedEventV1*>(d)->ped[0])));
    else g_told.push_back("wrong");
}
std::string toldNow() { std::string s; for (const std::string& t : g_told) s += (s.empty() ? "" : ", ") + t; g_told.clear(); return s; }
void testNewEvents() {
    fresh("the three new events");
    static int next = 0;
    addons::bus::g_subscribe = [](HMODULE, const char* n, addons::bus::Handler fn, void*) { return g_subs[++next] = {n, fn}, next; };
    addons::bus::g_unsubscribe = [](int id) -> BOOL { return g_subs.erase(id) != 0; };
    addons::scanBegin(), loadPartner(), addons::scanEnd(), frames(3);
    const Api* b = P::A;
    const auto listens = [](const char* n) { int k = 0; for (const auto& s : g_subs) k += s.second.name == n; return k; };
    const int asked = g_dressedAsked, looks = g_phoneLooks;
    frames(200);
    check(!listens("wheel_item_chosen") && !listens("phone_select") && g_dressedAsked == asked && g_phoneLooks == looks, "nobody asked: nothing is listened to");
    int32_t ids[3];
    for (uint32_t i = 0; i < 3; ++i) ids[i] = b->subscribe(b->context, KEROSENE_EVENT_WHEEL_ITEM_CHOSEN + i, told, nullptr);
    check(ids[0] > 0 && ids[1] > 0 && ids[2] > 0 && !b->subscribe(b->context, 27, told, nullptr), "subscribed");
    frames(200);
    check(listens("wheel_item_chosen") == 1 && listens("phone_select") == 1 && g_phoneLooks - looks >= 3 && g_phoneLooks - looks <= 6 && g_dressedAsked - asked >= 199, "listened to; the phone is asked about once a second", std::to_string(g_phoneLooks - looks));

    raise("wheel_item_chosen", util::fmt("{\"key\":%u}", kDuke).c_str()), frames(2);
    check(toldNow().empty(), "a weapon of another plugin's isn't told");
    wheelAdd(b, kDuke), raise("wheel_item_chosen", util::fmt("{\"key\":%u}", kDuke).c_str()), frames(2);
    std::string s = toldNow();
    check(s == "wheel 63701876", "an addon's is", s);
    // One that ViceHook hasn't got in its list: Kerosene looks at the hand itself
    g_guns.blind = true, b->wheel_item_remove(b->context, 0), frames(5), wheelAdd(b, kKlose), frames(3), g_guns.hand[{1, 0xBED}] = kNoGun, frames(200);
    check(toldNow().empty(), "it's put away");
    g_guns.hand[{1, 0xBED}] = kKlose, frames(5), s = toldNow(), check(s == "wheel 5875B5DC", "taken in hand", s);
    g_guns.blind = false;
    raise("phone_select", "{\"focused\":3164234498,\"item\":7,\"home\":true}"), raise("phone_select", "{\"focused\":5,\"item\":0,\"home\":false}"), frames(2);
    s = toldNow();
    check(s == "phone BC9A6302 1 00000007, phone 00000005 0 00000000", "the phone", s);
    for (const char* n : {"wheel_item_chosen", "phone_select"}) raise(n, nullptr), raise(n, ""), raise(n, "{");
    frames(2);
    check(toldNow().empty(), "a text that isn't JSON");
    Ped one, two;
    game::make(KEROSENE_ENTITY_PED, &one), game::make(KEROSENE_ENTITY_PED, &two);
    Ped none;
    none.a = 5, none.b = 0x999;
    g_dressedNow = {one, none, two}, g_dressedLately = {two.a}, frame(), g_dressedNow.clear(), frames(2);
    s = toldNow();
    check(s == util::fmt("dressed %d", int(one.a)), "one the game dressed; not one that's gone, nor one Kerosene dressed", s);
    g_dressedLately.clear(), g_dressedNow.assign(300, one), frame(), g_dressedNow.clear(), frames(3);
    check(!g_told.empty() && g_told.size() <= 256, "more than there's room for", std::to_string(g_told.size())), g_told.clear();
    g_say[vhx::Feature::PedsDressed] = g_say[vhx::Feature::PhoneChoices] = g_say[vhx::Feature::WheelItems] = vhx::State::OldViceHook;
    const int before = g_dressedAsked;
    frames(100);
    check(g_dressedAsked == before && !listens("phone_select") && !listens("wheel_item_chosen"), "a ViceHook without them isn't asked");
    g_say.clear(), frames(3);
    b->unsubscribe(b->context, ids[0]), b->unsubscribe(b->context, ids[1]), frames(3);
    check(!listens("wheel_item_chosen") && !listens("phone_select"), "nobody listens any more");
    press(kSettings, "API Test Partner"), frames(5);
    addons::bus::stop(), addons::bus::g_subscribe = nullptr, addons::bus::g_unsubscribe = nullptr, g_subs.clear();
}

void testWeaponFaults() {  // each of ViceHook's calls crashes, one after the other
    int faults = 0;
    for (const char* what : {"gun Q", "gun W", "gun z", "shot", "shot state"}) {
        both("weapons: a call that crashes");
        const Api* a = M::A;
        wheelAdd(a, kDuke), statSet(a, kDuke, 1, 3), frames(3);
        g.always = what;
        const auto t = [](void*) { int32_t id; g_inJob(); M::A->screenshot(M::C, "x.png", 0, &id), M::A->screenshot_state(M::C, 1, nullptr, 0); };
        g_inJob = [a] { static float to = 0; KeroWeaponV1 w; statSet(a, kDuke, 2, to = to > 90 ? 0 : to + 1), statGet(a, kDuke, 3), a->weapon_ammo_get(a->context, nullptr, kDuke, &w), a->wheel_item_add(a->context, kKlose); };
        for (int i = 0; i < 3; ++i) a->post_job(a->context, "crash", t, nullptr);
        frames(5);
        const int here = logged("faulted in job (access violation)");
        faults += here;
        check(here == 3 && !addons::byContext(a->context), std::string("three times, and the addon is stopped: ") + what, std::to_string(here));
        g.always = nullptr;
        frames(200);
    }
    check(faults == 15, "each of them", std::to_string(faults));
}

void testWeaponsOld() {
    both("weapons, screenshots: an older ViceHook has none of them");
    const Api* a = M::A;
    void* c = M::C;
    g_oldViceHook = true;
    KeroWeaponV1 w;
    uint32_t n = 5;
    int32_t id = 5;
    check(gunGive(a, nullptr, kDuke, 0) == KEROSENE_ERROR && a->weapon_list(c, nullptr, &w, 1, &n) == KEROSENE_ERROR && !n && a->weapon_ammo_set(c, nullptr, 0, 1, 1) == KEROSENE_ERROR, "weapons and ammo");
    check(statSet(a, kDuke, 1, 1) == KEROSENE_ERROR && statGet(a, kDuke, 1).r == KEROSENE_ERROR && a->weapon_stat_clear(c, 0, 0) == KEROSENE_OK && wheelAdd(a, kDuke) == KEROSENE_ERROR && a->wheel_item_remove(c, 0) == KEROSENE_OK, "numbers and the wheel");
    check(a->screenshot(c, "x.png", 0, &id) == KEROSENE_ERROR && !id, "screenshots");
    g_oldViceHook = false;
    isBack();
}

void testWeapons() {
    testWeaponCalls();
    testWeaponStats();
    testTuned();
    testWheelItems();
    testShots();
    testNewDrawing();
    testNewEvents();
    testWeaponFaults();
    testWeaponsOld();
}
