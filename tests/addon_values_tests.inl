// undo_addons_test.cpp: the tests of Live Game Values.
const char* const kValuesPage = "API Test: Live Game Values";
struct Known { const char* name; int32_t on; double now; int32_t canSet, whole; double low, high; };  // the stand-in's numbers, worked out by hand
const Known kKnown[] = {
    {"vehicle.rpm", 1, 3000, 0, 0, 0, 0}, {"vehicle.idle_rpm", 1, 800, 0, 0, 0, 0}, {"vehicle.redline_rpm", 1, 5700, 0, 0, 0, 0}, {"vehicle.gear", 1, 3, 0, 1, 0, 0}, {"vehicle.next_gear", 1, 3, 0, 1, 0, 0},
    {"vehicle.top_gear", 1, 6, 0, 1, 0, 0}, {"vehicle.final_drive", 1, 5.844, 0, 0, 0, 0}, {"vehicle.no_gears", 1, 0, 0, 1, 0, 0}, {"vehicle.siren", 1, 0, 0, 1, 0, 0}, {"vehicle.top_speed_boost", 1, 0, 1, 0, 0, 100},
    {"ped.move_speed", 2, 1, 1, 0, 0.25, 2.5}, {"ped.walk_speed", 2, 1.824, 0, 0, 0, 0}, {"ped.jog_speed", 2, 2.409, 0, 0, 0, 0}, {"ped.run_speed", 2, 5.724, 0, 0, 0, 0}, {"ped.sprint_speed", 2, 7.209, 0, 0, 0, 0},
    {"ped.stays_on_bike", 2, 0, 1, 1, 0, 1}, {"weather.snow", 0, -1, 0, 0, 0, 0}, {"weather.frozen", 0, 0, 1, 1, 0, 1}, {"weather.forced", 0, 0, 0, 1, 0, 0}, {"weather.changing", 0, 1, 0, 1, 0, 0},
    {"weather.from_save", 0, 0, 0, 1, 0, 0}, {"weather.scripted", 0, 0, 0, 1, 0, 0}, {"weather.stays", 0, 0, 0, 1, 0, 0}, {"weather.letting_go", 0, 0, 0, 1, 0, 0}, {"weather.held_until", 0, 0, 0, 1, 0, 0},
    {"weather.day_shift", 0, 2, 0, 1, 0, 0}, {"weather.hour_shift", 0, 6, 0, 0, 0, 0}, {"weather.season", 0, 1, 0, 1, 0, 0}, {"weather.season_part", 0, 1, 0, 1, 0, 0}, {"weather.season_count", 0, 4, 0, 1, 0, 0},
    {"police.heat", 0, 3, 0, 1, 0, 0}, {"police.knows_face", 0, 1, 0, 1, 0, 0}, {"police.knows_clothes", 0, 0, 0, 1, 0, 0}, {"police.knows_car", 0, 1, 0, 1, 0, 0}, {"relationship.level", 0, 40, 0, 1, 0, 0},
    {"relationship.lowest", 0, 20, 0, 1, 0, 0}, {"relationship.highest", 0, 60, 0, 1, 0, 0}, {"relationship.blocked", 0, 0, 0, 1, 0, 0}, {"carry.long_guns", 0, 2, 0, 1, 0, 0}, {"carry.handguns", 0, 2, 0, 1, 0, 0},
    {"carry.special", 0, 1, 0, 1, 0, 0}};
const char *const kSnow = "weather.snow", *const kSpeed = "ped.move_speed", *const kBoost = "vehicle.top_speed_boost", *const kStays = "ped.stays_on_bike", *const kFrozen = "weather.frozen";
struct Got { int32_t r; double now, own; };
Got valueGet(const Api* a, const char* name, const uint64_t* e = nullptr) { Got x{0, 77, 77}; x.r = a->game_value_get(a->context, name, e, &x.now, &x.own); return x; }
int32_t valueSet(const Api* a, const char* name, const uint64_t* e, double v) { return a->game_value_set(a->context, name, e, v); }
int32_t valueClear(const Api* a, const char* name = nullptr, const uint64_t* e = nullptr) { return a->game_value_clear(a->context, name, e); }
bool isValue(const Got& x, double now, double own) { return x.r == KEROSENE_OK && fabs(x.now - now) < 1e-3 && fabs(x.own - own) < 1e-3; }
std::string say(const Got& x) { return util::fmt("%d: %g, own %g", x.r, x.now, x.own); }
int valuesOf(const Api* a) { return undo::count(addons::byContext(a->context), undo::Kind::GameValue); }
double fieldOfMe(const char* field) { return valueNow(game::me(), field); }
bool speedsAre(const Entity& e, double times) {  // all eight
    for (const char* f : values::kBands) if (fabs(valueNow(e, f) - fieldNow(f)->is * times) > 1e-4) return false;
    return true;
}

void testValues() {
    both("game values: the list, and what each reads");
    const Api *a = M::A, *b = P::A;
    const Ref me = refOf(game::me()), mine = refOf(car(0)), other = refOf(car(1));
    const auto on = [&](int32_t kind) { return kind == KEROSENE_VALUE_PED ? me.data() : kind == KEROSENE_VALUE_VEHICLE ? mine.data() : nullptr; };
    KeroGameValueV1 v;
    v.size = sizeof v;
    uint32_t n = 0;
    std::map<std::string, KeroGameValueV1> is;
    for (; a->game_value_info(a->context, n, &v) == KEROSENE_OK; ++n) is[v.name] = v;
    check(n == std::size(kKnown) && is.size() == n && a->game_value_info(a->context, n, &v) == KEROSENE_NOT_FOUND && !*v.name && v.size == sizeof v, "as many as by hand, each once", std::to_string(n));
    for (const Known& k : kKnown) {
        const auto at = is.find(k.name);
        check(at != is.end() && at->second.on == k.on && at->second.can_set == k.canSet && at->second.whole == k.whole && fabs(at->second.low - k.low) < 1e-6 && fabs(at->second.high - k.high) < 1e-6, std::string(k.name) + ": what the list says of it");
        const Got x = valueGet(a, k.name, on(k.on));
        check(isValue(x, k.now, k.now), std::string(k.name) + " reads", say(x));
        if (!k.canSet) check(valueSet(a, k.name, on(k.on), 1) == KEROSENE_BAD_ARG && valueClear(a, k.name, on(k.on)) == KEROSENE_BAD_ARG, std::string(k.name) + " can't be set");
    }
    check(logged("can only be read: ") == 37 && !g_values.sets, "each says why, once, and nothing was written", std::to_string(logged("can only be read: ")));
    for (int i = 0; i < 50; ++i) valueSet(a, "vehicle.rpm", mine.data(), 1), valueGet(a, "Vehicle.Rmp", mine.data());
    check(logged("vehicle.rpm can only be read") == 1 && logged("no value called \"Vehicle.Rmp\"") == 1, "not again");
    check(isValue(valueGet(a, "VEHICLE.RPM", mine.data()), 3000, 3000) && a->game_value_get(a->context, kSnow, nullptr, nullptr, nullptr) == KEROSENE_BAD_ARG, "capitals don't matter; nowhere to put it");
    double d = 0;
    check(a->game_value_get(a->context, kSnow, nullptr, &d, nullptr) == KEROSENE_OK && d == -1 && a->game_value_get(a->context, kSnow, nullptr, nullptr, &d) == KEROSENE_OK, "either may be NULL");

    g_case = "game values: gears";
    const auto gear = [&](double now, double to) { valueNow(car(0), "vehicle.gearbox.current_gear") = now, valueNow(car(0), "vehicle.gearbox.target_gear") = to; };
    gear(0, 1), check(valueGet(a, "vehicle.gear", mine.data()).now == -1 && valueGet(a, "vehicle.next_gear", mine.data()).now == 1, "reverse is -1, and first comes next");
    gear(1, -1), check(valueGet(a, "vehicle.gear", mine.data()).now == 1 && valueGet(a, "vehicle.next_gear", mine.data()).now == 1, "first, and it isn't changing");
    gear(1, 0), check(valueGet(a, "vehicle.next_gear", mine.data()).now == -1, "reverse comes next");
    gear(3, -1);
    valueNow(car(0), "vehicle.siren.state") = 0x48;
    check(valueSet(a, kSnow, nullptr, 0.5) == KEROSENE_BAD_ARG && valueNow({}, "weather.snow_level") == double(-0.01f) && logged("weather.snow can only be read") == 1, "snow is only read: this game shows nothing of it");
    check(valueGet(a, "vehicle.siren", mine.data()).now == 1, "a siren that's on");
    valueNow(car(0), "vehicle.siren.state") = 0x40;
    g_values.cant = {"vehicle.gearbox.gear_count", "vehicle.gearbox.current_gear", "relationship.value"};
    check(valueGet(a, "vehicle.gear", mine.data()).r == KEROSENE_ERROR && valueGet(a, "vehicle.top_gear", mine.data()).r == KEROSENE_ERROR && valueGet(a, "relationship.level").r == KEROSENE_ERROR, "a name that's right, but it isn't there now: KEROSENE_ERROR");
    g_values.cant.clear();

    g_case = "game values: the wrong thing to set it on";
    g.made[5] = KEROSENE_ENTITY_OBJECT;
    const uint64_t zeros[2] = {0, 0}, gone[2] = {9, 0xCA7}, object[2] = {5, 0x3ADE};
    for (const auto& call : {std::function<int32_t(const char*, const uint64_t*)>([&](const char* name, const uint64_t* e) { return valueGet(a, name, e).r; }), std::function<int32_t(const char*, const uint64_t*)>([&](const char* name, const uint64_t* e) { return valueSet(a, name, e, 1); })}) {
        check(call(kBoost, me.data()) == KEROSENE_BAD_ARG && call(kSpeed, mine.data()) == KEROSENE_BAD_ARG && call(kSpeed, object) == KEROSENE_BAD_ARG && call(kFrozen, mine.data()) == KEROSENE_BAD_ARG, "another kind of thing");
        check(call(kBoost, nullptr) == KEROSENE_BAD_ARG && call(kSpeed, zeros) == KEROSENE_BAD_ARG, "nothing at all");
        check(call(kBoost, gone) == KEROSENE_BAD_HANDLE && call(kSpeed, gone) == KEROSENE_BAD_HANDLE, "one that's gone");
        check(call(kFrozen, zeros) == KEROSENE_OK, "zeros are the world too");
    }
    valueClear(a), g.made.clear();
    isBack("after them");

    g_case = "game values: set, held and given back";
    const Ref ref[] = {mine, me};
    const struct { const char* name; const uint64_t* e; double low, high, past[2]; } ends[] = {
        {kBoost, mine.data(), 0, 100, {-0.01, 100.01}}, {kSpeed, me.data(), 0.25, 2.5, {0.24, 2.51}}, {kStays, me.data(), 0, 1, {-1, 2}}, {kFrozen, nullptr, 0, 1, {0.5, 2}}};
    for (const auto& s : ends) {
        const double own = valueGet(a, s.name, s.e).now;
        for (double to : {s.low, s.high}) {
            const Got x = (valueSet(a, s.name, s.e, to), valueGet(b, s.name, s.e));
            check(isValue(x, to, own), std::string(s.name) + ": the end of its range goes in, and the partner reads it and its own", say(x));
        }
        const std::string was = gameNow();
        for (double bad : {s.past[0], s.past[1], double(NAN), double(INFINITY)}) check(valueSet(a, s.name, s.e, bad) == KEROSENE_BAD_ARG && gameNow() == was, std::string(s.name) + ": past it is refused", std::to_string(bad));
        check(valueClear(a, s.name, s.e) == KEROSENE_OK && valueClear(a, s.name, s.e) == KEROSENE_OK, std::string(s.name) + " cleared, twice");
        isBack("after each");
    }
    valueSet(a, kSpeed, me.data(), 2);
    const Got walk = valueGet(a, "ped.walk_speed", me.data()), sprint = valueGet(b, "ped.sprint_speed", me.data());
    check(isValue(walk, 3.648, 1.824) && isValue(sprint, 14.418, 7.209) && speedsAre(game::me(), 2), "twice as fast: each gait, and its own is still known", say(walk) + "; " + say(sprint));
    for (int i = 0; i < 3; ++i) valueSet(a, kSpeed, me.data(), 1.5);
    check(speedsAre(game::me(), 1.5) && valueGet(a, kSpeed, me.data()).now == 1.5, "another speed is of its own ones too, it doesn't add up");
    int sets = g_values.sets, gets = g_values.gets;
    for (int i = 0; i < 100; ++i) valueSet(a, kSpeed, me.data(), 1.5);
    check(g_values.sets == sets && g_values.gets == gets, "the same again asks ViceHook nothing");
    frames(int(10 / 0.02));
    check(g_values.sets == sets && g_values.gets - gets <= 41 * 8, "held for 10 s: looked at four times a second, written no more", std::to_string(g_values.gets - gets));
    for (const char* f : values::kBands) valueNow(game::me(), f) = double(float(fieldNow(f)->is * 0.9));  // in a shop
    frames(15);
    check(speedsAre(game::me(), 1.35) && isValue(valueGet(a, "ped.walk_speed", me.data()), 1.824 * 1.35, 1.824 * 0.9), "the game gives new ones: ours go on those", say(valueGet(a, "ped.walk_speed", me.data())));
    valueClear(a);
    check(speedsAre(game::me(), 0.9), "and the new ones are given back");
    for (const char* f : values::kBands) valueNow(game::me(), f) = double(float(fieldNow(f)->is));
    valueNow(game::me(), "ped.locomotion.high_3") = 16;
    check(valueSet(a, kSpeed, me.data(), 2.5) == KEROSENE_OK && fieldOfMe("ped.locomotion.high_3") <= 20.0001 && valueGet(a, kSpeed, me.data()).now == 1.25, "never faster than 20 m/s, and get says so", std::to_string(fieldOfMe("ped.locomotion.high_3")));
    valueClear(a);
    valueNow(game::me(), "ped.locomotion.high_3") = double(7.209f), valueNow(game::me(), "ped.locomotion.low_1") = 0;
    check(valueSet(a, kSpeed, me.data(), 2) == KEROSENE_ERROR && !valuesOf(a), "speeds that make no sense: left alone");
    valueNow(game::me(), "ped.locomotion.low_1") = double(1.81f);
    g_values.stubborn = true;
    check(valueSet(a, kFrozen, nullptr, 1) == KEROSENE_ERROR && !valuesOf(a) && undo::g_live.empty(), "the game takes none: KEROSENE_ERROR, and nothing is kept");
    g_values.stubborn = false;
    isBack("after all of those");

    g_case = "game values: two addons";
    check(valueSet(a, kFrozen, nullptr, 1) == KEROSENE_OK && valueSet(b, kFrozen, nullptr, 0) == KEROSENE_OK && isValue(valueGet(a, kFrozen), 0, 0) && valueSet(a, kFrozen, nullptr, 1) == KEROSENE_OK && isValue(valueGet(a, kFrozen), 0, 0), "the last one wins, and the same again doesn't take it back");
    check(valueClear(b, kFrozen) == KEROSENE_OK && isValue(valueGet(a, kFrozen), 1, 0), "it goes: the other's is back");
    press(kSettings, "API Test Partner"), check(isValue(valueGet(a, kFrozen), 1, 0), "the partner stops: ours stays");
    valueClear(a);
    isBack("both gone");

    both("game values: clear");
    a = M::A, b = P::A;
    const auto all = [&](const Api* x) { valueSet(x, kFrozen, nullptr, 1), valueSet(x, kBoost, mine.data(), 50), valueSet(x, kBoost, other.data(), 60), valueSet(x, kSpeed, me.data(), 2), valueSet(x, kStays, me.data(), 1); };
    all(a);
    check(valuesOf(a) == 5 && valueClear(a, kBoost, mine.data()) == KEROSENE_OK && valuesOf(a) == 4 && valueNow(car(0), "vehicle.top_speed_modifier") == 0 && valueNow(car(1), "vehicle.top_speed_modifier") == 60, "a name and a car: that one");
    all(a), all(b);
    check(valueClear(a, kBoost) == KEROSENE_OK && valuesOf(a) == 3 && valuesOf(b) == 5, "a name and NULL: everywhere, but only ours");
    all(a);
    check(valueClear(a, nullptr, me.data()) == KEROSENE_OK && valuesOf(a) == 3 && valueClear(a, nullptr, gone) == KEROSENE_BAD_HANDLE, "NULL and a ped: all of ours on it");
    valueClear(b);
    check(valueClear(a) == KEROSENE_OK && !valuesOf(a) && !valuesOf(b) && valueClear(a) == KEROSENE_OK, "NULL and NULL: all of ours");
    isBack("cleared");

    g_case = "game values: each way an addon stops";
    for (int way = 0; way < 4; ++way) {
        both("game values: each way an addon stops");
        a = M::A, all(M::A);
        check(valuesOf(M::A) == 5 && gameNow() != g_start && undo::report(addons::byContext(M::C)) == "5 game values", "all on", undo::report(addons::byContext(M::C)));
        if (way == 0) press(kSettings, "API Test");
        if (way == 1) undo::allAddons();  // Turn Everything Off
        if (way == 2) undo::unload();     // Insert, or an update
        if (way == 3) M::A->unregister_addon(M::C), frames(2);
        isBack(way == 0 ? "switched off" : way == 1 ? "Turn Everything Off" : way == 2 ? "a reload" : "it unregisters");
        check(undo::g_live.empty(), "and nothing is watched any more");
    }

    both("game values: the player's own setting");
    a = M::A;
    const struct { const char* name; const uint64_t* e; int* setting; const char* field; double to; } settings[] = {
        {kBoost, mine.data(), &g_values.topSpeed, "vehicle.top_speed_modifier", 50}, {kSpeed, me.data(), &g_values.speed, "ped.locomotion.high_0", 2}, {kStays, me.data(), &g_values.rider, "ped.knock_off_vehicle", 1},
        {kFrozen, nullptr, &g_values.frozen, "weather.frozen", 1}};
    for (const auto& s : settings) {
        const Entity e = s.e ? addons::entityOf(s.e) : Entity{};
        const double own = valueNow(e, s.field);
        for (int kind : {1, 2}) {
            if (kind == 2 && s.setting == &g_values.speed) continue;  // player::hasSpeed never says so
            const std::string name = std::string(s.name) + (kind == 1 ? ", a setting beside it" : ", a setting that writes it") + ": ";
            *s.setting = kind;
            check(valueSet(a, s.name, s.e, s.to) == KEROSENE_BUSY && !valuesOf(a) && valueNow(e, s.field) == own, name + "KEROSENE_BUSY, and nothing is kept");
            *s.setting = 0;
            check(valueSet(a, s.name, s.e, s.to) == KEROSENE_OK && valueNow(e, s.field) != own, name + "off again: it can be set");
            const double ours = valueNow(e, s.field);
            *s.setting = kind;
            if (kind == 2) valueNow(e, s.field) = 0.75;  // Kerosene's
            frames(15);
            const Got x = valueGet(a, s.name, s.e);
            check(valueNow(e, s.field) == (kind == 2 ? 0.75 : own) && valuesOf(a) == 1 && x.r == KEROSENE_OK && x.now == x.own, name + "on later: ours steps aside", say(x));
            check(valueSet(a, s.name, s.e, s.to) == KEROSENE_BUSY, name + "busy then too");
            *s.setting = 0;
            if (kind == 2) valueNow(e, s.field) = own;
            frames(15);
            check(valueNow(e, s.field) == ours, name + "off: ours is back", std::to_string(valueNow(e, s.field)));
            *s.setting = kind;
            if (kind == 2) valueNow(e, s.field) = 0.75;
            valueClear(a);  // before anything looked
            check(valueNow(e, s.field) == (kind == 2 ? 0.75 : own), name + "cleared while it's on: Kerosene's stays", std::to_string(valueNow(e, s.field)));
            *s.setting = 0, valueNow(e, s.field) = own;
            if (kind == 1) continue;
            valueSet(a, s.name, s.e, s.to), *s.setting = kind;  // it writes just the number that we have there
            valueClear(a);
            check(valueNow(e, s.field) == ours, name + "the same number as ours: still Kerosene's", std::to_string(valueNow(e, s.field)));
            *s.setting = 0, valueNow(e, s.field) = own;
        }
    }
    isBack("after the settings");

    both("game values: a car and a ped that go");
    a = M::A;
    const Made person = spawnPed(a);
    valueSet(a, kSpeed, person.h, 2), valueSet(a, kBoost, other.data(), 50);
    g.made.clear(), g.car[1].there = false;
    sets = g_values.sets;
    frames(60);
    check(!valuesOf(a) && undo::g_live.empty() && g_values.sets == sets && !g_values.bad, "their values go with them, and nothing is written");
    g.car[1].there = true, g_values.now.clear();

    both("game values: a loading screen");
    a = M::A, valueSet(a, kSpeed, me.data(), 2), valueSet(a, kFrozen, nullptr, 1);
    g.loading = true, frames(120), g.loading = false, frames(20);
    check(valuesOf(a) == 2 && speedsAre(game::me(), 2), "still on after it");
    press(kSettings, "API Test");
    isBack("after the loading screen");

    // For a moment nothing can be read (the ped is there): what's to be given back waits, and nobody below loses theirs.
    const auto blind = [](bool on) { g_values.cant.clear(); if (on) for (const FieldNow& f : kFieldsNow) g_values.cant.insert(f.name); };
    const char* const ways[] = {"cleared", "switched off", "Turn Everything Off", "the player's setting", "a loading screen meanwhile"};
    for (int way = 0; way < 5; ++way) {
        both("game values: unreadable for a moment");
        const std::string how = ways[way];
        a = M::A, valueSet(a, kSpeed, me.data(), 2), valueSet(a, kFrozen, nullptr, 1);
        blind(true);
        if (way == 0 || way == 4) valueClear(a);
        if (way == 1) press(kSettings, "API Test");
        if (way == 2) undo::allAddons();
        if (way == 3) g_values.speed = g_values.frozen = 1;
        frames(30);
        if (way == 4) g.loading = true, frames(60), g.loading = false;
        check(speedsAre(game::me(), 2) && valueNow({}, "weather.frozen") == 1, how + ": nothing could be done yet");
        blind(false);
        const Got x = valueGet(P::A, kSpeed, me.data()), y = valueGet(P::A, "ped.walk_speed", me.data()), z = valueGet(P::A, kFrozen);
        check(isValue(x, 2, 1) && isValue(y, 3.648, 1.824) && isValue(z, 1, 0), how + ": its own is still known", say(x) + "; " + say(y) + "; " + say(z));
        frames(20);
        check(speedsAre(game::me(), 1) && valueNow({}, "weather.frozen") == 0, how + ": given back once it can be read");
        if (way == 3) g_values.speed = g_values.frozen = 0, frames(20), check(speedsAre(game::me(), 2) && valueNow({}, "weather.frozen") == 1, how + " off: on again"), valueClear(a);
        isBack(ways[way]);
        check(undo::g_live.empty(), how + ": and nothing is watched any more");
    }
    both("game values: unreadable for a moment, two addons");
    a = M::A, b = P::A;
    valueSet(a, kSpeed, me.data(), 2), valueSet(b, kSpeed, me.data(), 1.5);
    blind(true), valueClear(b);
    check(valuesOf(a) == 1 && !valuesOf(b), "the last one lets go: the one before keeps its place", std::to_string(valuesOf(a)));
    blind(false), frames(20);
    check(speedsAre(game::me(), 2) && isValue(valueGet(a, kSpeed, me.data()), 2, 1), "and is back", say(valueGet(a, kSpeed, me.data())));
    blind(true);
    check(valueSet(b, kSpeed, me.data(), 1.5) == KEROSENE_ERROR && valuesOf(a) == 1 && !valuesOf(b), "a new one is refused then, and the one below stays");
    blind(false), frames(20);
    check(speedsAre(game::me(), 2), "still on");
    blind(true), valueClear(a), blind(false);
    check(valueSet(b, kSpeed, me.data(), 1.5) == KEROSENE_OK && isValue(valueGet(b, kSpeed, me.data()), 1.5, 1), "set again before it was given back: of its own speed", say(valueGet(b, kSpeed, me.data())));
    valueClear(b);
    isBack("two addons");
    {
        const Made one = spawnPed(a);
        valueSet(a, kSpeed, one.h, 2), blind(true), valueClear(a), frames(20);
        check(undo::g_live.size() == 1, "one that waits");
        g.made.clear(), blind(false), sets = g_values.sets, frames(20);
        check(undo::g_live.empty() && g_values.sets == sets, "its ped goes: it's forgotten, and nothing is written");
    }

    both("game values: what the looks cost");
    a = M::A, b = P::A;
    setNumber("Peds Per Addon", 110), setNumber("Max Spawned Entities", 512);
    {
        std::vector<Made> many;
        for (int i = 0; i < 60; ++i) many.push_back(spawnPed(i < 30 ? a : b)), valueSet(i < 30 ? a : b, kSpeed, many[i].h, 2);
        const auto most = [](int n) { int top = 0; for (int i = 0; i < n; ++i) { const int was = g_values.gets; frame(); top = std::max(top, g_values.gets - was); } return top; };
        const int before = g_values.gets, top = most(500), reads = g_values.gets - before;
        check(valuesOf(a) + valuesOf(b) == 60 && top <= 64 && reads >= 60 * 8 * 30 && reads <= 60 * 8 * 41, "60 peds for 10 s: at most 64 reads in a frame, and each three to four times a second", std::to_string(top) + " in a frame, " + std::to_string(reads));
        for (const Made& m : many) valueNow(addons::entityOf(m.h), "ped.locomotion.high_0") = 1.5;
        frames(18);
        int again = 0;
        for (const Made& m : many) again += valueNow(addons::entityOf(m.h), "ped.locomotion.high_0") == 3;
        check(again == 60, "the game's new ones are seen on each", std::to_string(again));
        g.made.clear(), frames(60);
    }

    both("game values: too many");
    a = M::A, b = P::A;
    setNumber("Peds Per Addon", 110), setNumber("Max Spawned Entities", 512);
    std::vector<Made> crowd;
    for (int i = 0; i < 40; ++i) crowd.push_back(spawnPed(a));
    int set = 0;
    for (const Made& m : crowd) set += valueSet(a, kSpeed, m.h, 2) == KEROSENE_OK;
    check(set == 32 && valueSet(a, kFrozen, nullptr, 1) == KEROSENE_LIMIT && valueSet(a, kSpeed, crowd[0].h, 1.5) == KEROSENE_OK && valueSet(b, kFrozen, nullptr, 1) == KEROSENE_OK, "32, and what's on can still change", std::to_string(set));
    valueClear(a, kSpeed, crowd[0].h);
    check(valueSet(a, kFrozen, nullptr, 1) == KEROSENE_OK && valueSet(a, kSpeed, crowd[0].h, 2) == KEROSENE_LIMIT, "one given back makes room for one");
    valueClear(a), valueClear(b), g.made.clear();
    isBack("after too many");

    both("game values: an older ViceHook");
    a = M::A, g_oldViceHook = true;
    check(valueGet(a, kFrozen).r == KEROSENE_ERROR && valueGet(a, kFrozen).now == 0 && valueSet(a, kFrozen, nullptr, 1) == KEROSENE_ERROR && valueClear(a) == KEROSENE_OK && valueClear(a, kFrozen) == KEROSENE_OK, "KEROSENE_ERROR, and clear has nothing to do");
    check(valueGet(a, "weather.snoww").r == KEROSENE_NOT_FOUND && valueSet(a, kFrozen, nullptr, 2) == KEROSENE_BAD_ARG && a->game_value_info(a->context, 0, &v) == KEROSENE_OK, "a typing mistake looks different, and the list is there");
    g_oldViceHook = false;
    isBack("on an old one");

    // A fault in each call that a set, the watch and a stop make
    int faults = 0;
    for (const bool late : {false, true})
        for (int nth = 1; nth < 40; ++nth) {
            both("game values: a fault");
            g.late = late, g.faultIn = nth;
            addons::guarded(addons::byContext(M::C), "a test", [&] { all(M::A), valueSet(M::A, kSpeed, me.data(), 0.5); });
            faults += !g.faultIn;
            g.faultIn = 0, g.late = false;
            frames(30);
            press(kSettings, "API Test"), frames(5);
            isBack("a fault, then a stop");
        }
    check(faults > 40, "enough faults", std::to_string(faults));
    both("game values: one that faults each time");
    valueSet(M::A, kFrozen, nullptr, 1), valueSet(M::A, kStays, me.data(), 1);
    g.always = "game value read";
    frames(int(5 / 0.02));
    check(logged("looking after a game value faulted") == 1, "said once");
    g.always = nullptr, press(kSettings, "API Test");
    isBack("no more faults");

    both("the page, Live Game Values");
    for (int i = 0; i < 3; ++i) spawnPed(P::A);
    check(text(kValuesPage, "The Car Now") == "3000 rpm, gear 3 of 6" && text(kValuesPage, "You Now") == "walking 1.8, sprinting 7.2 m/s" && text(kValuesPage, "The World Now") == "snow: the weather decides, spring, police heat 3", "it reads",
          text(kValuesPage, "The Car Now") + " | " + text(kValuesPage, "You Now") + " | " + text(kValuesPage, "The World Now"));
    const std::string before = gameNow();
    check(has(pressedOn(kValuesPage, "Everyone Near Walks Fast"), "3 people near you") && speedsAre(game::me(), 1) && valuesOf(M::A) == 3, "everyone but you", said());
    check(has(pressedOn(kValuesPage, "Much Higher Top Speed"), "much faster") && valueNow(car(0), "vehicle.top_speed_modifier") == 100, "top speed", said());
    check(has(pressedOn(kValuesPage, "Put It All Back"), "the game's own again") && gameNow() == before, "all back", said());
    g_values.topSpeed = 2;
    check(has(pressedOn(kValuesPage, "Much Higher Top Speed"), "a setting of yours in Kerosene has it"), "busy, in words", said());
    g_values.topSpeed = 0, g.made.clear();
    isBack("the page");
    check(!g_values.bad, "never a set that ViceHook shouldn't get", std::to_string(g_values.bad));
}
