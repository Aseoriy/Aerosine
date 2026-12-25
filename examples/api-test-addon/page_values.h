// API Test: Live Game Values (1.4). api_test_addon.cpp includes this once, inside its own code.
KeroMenu g_valuesPage;
LiveText g_liveCar, g_liveSelf, g_livePlace;

bool valuesPageHasOn() { return KEROSENE_API_HAS(A, game_value_info) && !undoTestOn() && U && U->count(C, UNDOTEST_GAME_VALUE) > 0; }
bool readNow(const char* name, const uint64_t* e, double* now, double* own = nullptr) { return A->game_value_get(C, name, e, now, own) == KEROSENE_OK; }

// ---- the automatic checks: each value is changed and given back in the same frame, so there's nothing to see
void testValueHeld(const char* name, const uint64_t* e, double to) {
    double before = 0, now = 0, own = 0, after = 0;
    if (!readNow(name, e, &before)) return skip(name, "it can't be read now");
    const int had = U->count(C, UNDOTEST_GAME_VALUE);
    const int32_t r = A->game_value_set(C, name, e, to);
    if (r == KEROSENE_BUSY) return skip(name, "your own setting in Kerosene has it: KEROSENE_BUSY");
    const bool read = readNow(name, e, &now, &own), again = A->game_value_set(C, name, e, to) == KEROSENE_OK;
    const int count = U->count(C, UNDOTEST_GAME_VALUE) - had;
    ok(r == KEROSENE_OK && read && again && fabs(now - to) < 0.001 && own == before && count == 1, F("%s: set, read back, and its own is still known", name), F("%d: %g, its own %g, it was %g", r, now, own, before));
    const int32_t clear = A->game_value_clear(C, name, e), twice = A->game_value_clear(C, name, e);
    ok(clear == KEROSENE_OK && twice == KEROSENE_OK && readNow(name, e, &after) && after == before && U->count(C, UNDOTEST_GAME_VALUE) == had, F("%s: given back", name), F("%g, was %g", after, before));
}
void testValues() {
    if (!KEROSENE_API_HAS(A, game_value_info) || !worksHere("game_value", "live game values")) return;
    uint64_t me[2] = {};
    U->player(C, me);
    const uint64_t* car = g_auto.p.car;
    const bool hasCar = car[0] || car[1];
    std::vector<std::string> names;
    std::string wrong, read, unread;
    KeroGameValueV1 v = {sizeof v};
    int settable = 0;
    int32_t r = KEROSENE_OK;
    for (uint32_t i = 0; i < 1000 && (r = A->game_value_info(C, i, &v)) == KEROSENE_OK; ++i) {
        const std::string name = v.name;
        const uint64_t* e = v.on == KEROSENE_VALUE_PED ? me : v.on == KEROSENE_VALUE_VEHICLE ? car : nullptr;
        if (name.empty() || v.on < KEROSENE_VALUE_WORLD || v.on > KEROSENE_VALUE_PED || (v.can_set ? !(v.low < v.high) : v.low != 0 || v.high != 0) || std::find(names.begin(), names.end(), name) != names.end()) wrong += " " + name;
        names.push_back(name), settable += v.can_set != 0;
        double now = 0, own = 0;
        if (v.on == KEROSENE_VALUE_VEHICLE && !hasCar) continue;
        if (readNow(v.name, e, &now, &own) && std::isfinite(now) && std::isfinite(own)) read += F("%s%s %g", read.empty() ? "" : ", ", v.name, now);
        else unread += (unread.empty() ? "" : ", ") + name;
        if (v.whole && now != floor(now)) wrong += " " + name + " (not whole)";
    }
    ok(r == KEROSENE_NOT_FOUND && names.size() > 5 && settable > 0 && wrong.empty(), "the list of values: each has a name of its own and a range, then KEROSENE_NOT_FOUND", F("%d values, %d can be set, answer %d.", int(names.size()), settable, r) + wrong);
    note("values that can be read now", read.empty() ? "none" : read);
    note("and that can't", unread.empty() ? "none" : unread);
    double now = 5;
    ok(A->game_value_get(C, "vehicle.rmp", hasCar ? car : me, &now, nullptr) == KEROSENE_NOT_FOUND && now == 0 && A->game_value_set(C, "weather.snoww", nullptr, 0) == KEROSENE_NOT_FOUND, "a typing mistake in the name: KEROSENE_NOT_FOUND");
    ok(A->game_value_set(C, "police.heat", nullptr, 0) == KEROSENE_BAD_ARG && A->game_value_clear(C, "police.heat", nullptr) == KEROSENE_BAD_ARG, "one that can only be read: KEROSENE_BAD_ARG");
    ok(A->game_value_set(C, "weather.frozen", nullptr, 0.5) == KEROSENE_BAD_ARG && A->game_value_set(C, "ped.move_speed", me, 2.6) == KEROSENE_BAD_ARG && A->game_value_set(C, "weather.frozen", me, 0) == KEROSENE_BAD_ARG &&
       A->game_value_set(C, "ped.move_speed", nullptr, 1) == KEROSENE_BAD_ARG && A->game_value_set(C, "vehicle.top_speed_boost", me, 1) == KEROSENE_BAD_ARG, "half of a whole number, too high, or the wrong thing to set it on: KEROSENE_BAD_ARG");
    testValueHeld("ped.move_speed", me, 1.5), testValueHeld("ped.stays_on_bike", me, 1), testValueHeld("weather.frozen", nullptr, 1);
    if (hasCar) testValueHeld("vehicle.top_speed_boost", car, 50);
    else skip("vehicle.top_speed_boost", "no car within 40 m");
}

// ---- its page
void KEROSENE_CALL valuesBack(void*) {
    if (limitsBusy()) return;
    say(A->game_value_clear(C, nullptr, nullptr) == KEROSENE_OK && !valuesPageHasOn() ? "all of it is the game's own again" : "not all of it: see ViceHook.log");
}
std::string valueNot(int32_t r) { return r == KEROSENE_BUSY ? "a setting of yours in Kerosene has it: switch that off first" : whyNot(r, "game_value"); }
void KEROSENE_CALL valuesTopSpeed(void*) {
    std::array<uint64_t, 2> car = {};
    if (limitsBusy() || !theCar(&car)) return;
    const int32_t r = A->game_value_set(C, "vehicle.top_speed_boost", car.data(), 100);
    say(r == KEROSENE_OK ? "that car can go much faster now" : "no boost: " + valueNot(r));
}
void KEROSENE_CALL valuesWalk(void*) {
    if (limitsBusy()) return;
    static uint64_t e[256][2];
    uint64_t me[2] = {};
    uint32_t n = 0;
    int fast = 0;
    int32_t bad = KEROSENE_OK;
    KeroWorldOptionsV1 o = {sizeof o};
    o.radius = 40;
    U->player(C, me);
    A->game_value_clear(C, "ped.move_speed", nullptr);  // those from the last press may be far away
    int32_t r = A->world_list(C, KEROSENE_ENTITY_PED, &o, e, 256, &n);
    if (r != KEROSENE_OK) return say("the people can't be listed: " + whyNot(r, "world_list"));
    for (uint32_t i = 0; i < std::min<uint32_t>(n, 256) && r != KEROSENE_LIMIT; ++i) {
        if (e[i][0] == me[0] && e[i][1] == me[1]) continue;
        r = A->game_value_set(C, "ped.move_speed", e[i], 2);
        if (r == KEROSENE_OK) ++fast;
        else if (r != KEROSENE_LIMIT) bad = r;
    }
    say(fast ? F("%d people near you move twice as fast", fast) : bad != KEROSENE_OK ? "nobody: " + valueNot(bad) : std::string("nobody is near you"));
}
std::string readCarValues() {
    std::array<uint64_t, 2> car = {};
    int32_t inside = 0;
    double rpm = 0, gear = 0, top = 0;
    if (!U || U->car(C, car.data(), &inside) != KEROSENE_OK) return "no car nearby";
    if (!readNow("vehicle.rpm", car.data(), &rpm)) return "no engine to read";
    if (!readNow("vehicle.gear", car.data(), &gear) || !readNow("vehicle.top_gear", car.data(), &top)) return F("%.0f rpm, no gears", rpm);
    return F("%.0f rpm, ", rpm) + (gear < 0 ? "reverse" : F("gear %.0f of %.0f", gear, top));
}
std::string readOwnSpeeds() {
    uint64_t me[2] = {};
    double walk = 0, sprint = 0;
    if (U) U->player(C, me);
    return readNow("ped.walk_speed", me, &walk) && readNow("ped.sprint_speed", me, &sprint) ? F("walking %.1f, sprinting %.1f m/s", walk, sprint) : std::string("can't be read");
}
std::string readPlaceValues() {
    static const char* const seasons[] = {"winter", "spring", "summer", "fall"};
    double snow = 0, season = 0, heat = 0;
    const bool a = readNow("weather.snow", nullptr, &snow), b = readNow("weather.season", nullptr, &season), c = readNow("police.heat", nullptr, &heat);
    return (a ? snow < 0 ? std::string("snow: the weather decides") : F("snow %.2f", snow) : std::string("snow ?")) + ", " + (b ? seasons[int(season) & 3] : "season ?") + ", " + (c ? F("police heat %.0f", heat) : std::string("police heat ?"));
}
void buildValuesPage() {
    if (!KEROSENE_API_HAS(A, game_value_info)) return;
    g_valuesPage = A->menu_create(C, "API Test: Live Game Values");
    A->add_link(C, g_main, "Live Game Values", "Numbers inside the running game: engine revs, gears, how fast people walk, snow.", g_valuesPage);
    A->add_action(C, g_valuesPage, "Put It All Back", "Everything this page changed is the game's own again.", valuesBack, nullptr);
    A->add_header(C, g_valuesPage, "Read");
    A->add_info(C, g_valuesPage, "The Car Now", "The car you're in, or the nearest. Drive: the revs go up and down with the engine, and the gear is the one it's in.",
                [](void*, char* out, uint32_t cap) { putText(out, cap, g_liveCar.get(readCarValues)); }, nullptr);
    A->add_info(C, g_valuesPage, "You Now", "How fast you walk and sprint. It's lower in a shop.", [](void*, char* out, uint32_t cap) { putText(out, cap, g_liveSelf.get(readOwnSpeeds)); }, nullptr);
    A->add_info(C, g_valuesPage, "The World Now", "The snow that's set, the season, and how badly the police want you, 0 to 6.", [](void*, char* out, uint32_t cap) { putText(out, cap, g_livePlace.get(readPlaceValues)); }, nullptr);
    A->add_header(C, g_valuesPage, "Change");
    A->add_action(C, g_valuesPage, "Everyone Near Walks Fast", "Stand on a busy sidewalk. The people within 40 m walk and run twice as fast; you don't. Put It All Back: they're slow again.", valuesWalk, nullptr);
    A->add_action(C, g_valuesPage, "Much Higher Top Speed", "The car you're in, or the nearest. On a long straight road it should get faster than it ever does by itself.", valuesTopSpeed, nullptr);
}
