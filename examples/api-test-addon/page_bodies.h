// API Test: Bodies and Looks (1.4). api_test_addon.cpp includes this once, inside its own code.
bool allPeds(int32_t r[], std::initializer_list<int32_t> is) { return std::equal(is.begin(), is.end(), r); }  // the answers, one after the other

// ---- the automatic checks: on the player's own ped, and all of it is back in the same frame
void testBodyParts(const uint64_t* me) {
    std::string has, hasnt, wrong;
    std::string part;  // one this ped has
    int parts = 0;
    KeroBodyPartV1 p = {sizeof p};
    int32_t r = 0;
    for (; parts < 500 && (r = A->ped_body_info(C, uint32_t(parts), &p)) == KEROSENE_OK; ++parts) {
        float now = 0, own = 0;
        const int32_t got = A->ped_body_get(C, me, p.name, &now, &own);
        if (got == KEROSENE_OK) has += F("%s%s %.2f", has.empty() ? "" : ", ", p.name, now);
        else hasnt += F("%s%s", hasnt.empty() ? "" : ", ", p.name);
        if ((got != KEROSENE_OK && got != KEROSENE_NOT_FOUND) || !std::isfinite(now) || !std::isfinite(own) || !(p.low < 0 && p.high > 0) || !*p.name) wrong += F(" %s (%d)", p.name, got);
        if (part.empty() && got == KEROSENE_OK && now == own) part = p.name;
    }
    ok(parts > 20 && r == KEROSENE_NOT_FOUND && wrong.empty(), "every part of a body is listed, and read", F("%d parts%s", parts, wrong.c_str()));
    note("parts of your body", has.empty() ? "none" : has);
    note("and what it hasn't got", hasnt.empty() ? "none" : hasnt);
    if (part.empty()) return skip("a part of the body changed", "your ped has none of them");
    float was = 0, now = 0, own = 0, back = 0;
    A->ped_body_get(C, me, part.c_str(), &was, nullptr);
    const float to = was < 0.5f ? 0.9f : 0.1f;
    r = A->ped_body_set(C, me, part.c_str(), to);
    if (r == KEROSENE_BUSY) return skip("a part of the body changed", "you've set " + part + " in Body Shape, which wins");
    const int32_t read = A->ped_body_get(C, me, part.c_str(), &now, &own), again = A->ped_body_set(C, me, part.c_str(), to);
    ok(r == KEROSENE_OK && read == KEROSENE_OK && again == KEROSENE_OK && fabs(now - to) < 0.01 && fabs(own - was) < 0.01, "a part changed, read back, and the same again", r == KEROSENE_OK ? F("%s %.2f, was %.2f, own %.2f", part.c_str(), now, was, own) : whyNot(r, "ped_body"));
    r = A->ped_body_clear(C, me, part.c_str()), A->ped_body_get(C, me, part.c_str(), &back, nullptr);
    ok(r == KEROSENE_OK && fabs(back - was) < 0.01 && U->count(C, UNDOTEST_BODY_PART) == 0, "and given back", F("%d, %.2f", r, back));
    ok(A->ped_body_set(C, me, "apitest_no_such_part", 1) == KEROSENE_NOT_FOUND && A->ped_body_clear(C, me, nullptr) == KEROSENE_OK, "a part nobody has: KEROSENE_NOT_FOUND. Clearing all of none is fine");
}
void testBones(const uint64_t* me) {
    if (worksHere("ped_bone_turn", "a bone turned")) {
        int32_t r[] = {A->ped_bone_turn(C, me, "left_hand", 0, 0, 10), A->ped_bone_turn(C, me, "SKEL_L_HAND", 0, 0, 10), U->count(C, UNDOTEST_BONE_TURN), A->ped_bone_clear(C, me, "left_hand"), U->count(C, UNDOTEST_BONE_TURN)};
        if (r[0] == KEROSENE_BUSY) skip("a bone turned", "Body Shape uses your hand");
        else ok(allPeds(r, {0, 0, 1, 0, 0}), "a hand turned, by both of its names, and given back", F("%s; %d, %d on; %d, %d on", whyNot(r[0], "ped_bone_turn").c_str(), r[1], r[2], r[3], r[4]));
    }
    if (!worksHere("ped_bone_move", "a bone moved and resized")) return;
    int32_t r[] = {A->ped_bone_scale(C, me, "head", 1.1f, 1.1f, 1.1f), A->ped_bone_move(C, me, "head", 0.01f, 0, 0), U->count(C, UNDOTEST_BONE_MOVE), A->ped_bone_clear(C, me, nullptr), U->count(C, UNDOTEST_BONE_MOVE)};
    if (r[0] == KEROSENE_BUSY) skip("a bone moved and resized", "Body Shape uses your head");
    else ok(allPeds(r, {0, 0, 1, 0, 0}), "the head resized and moved, as one change, and given back", F("%s; %d, %d on; %d, %d on", whyNot(r[0], "ped_bone_move").c_str(), r[1], r[2], r[3], r[4]));
    std::string has, hasnt;
    for (const char* n : {"head", "neck", "chest", "belly", "hips", "jaw", "left_shoulder", "left_upper_arm", "left_forearm", "left_hand", "left_thigh", "left_calf", "left_foot", "left_toes", "left_eye",
                          "right_shoulder", "right_upper_arm", "right_forearm", "right_hand", "right_thigh", "right_calf", "right_foot", "right_toes", "right_eye"}) {
        const int32_t is = A->ped_bone_clear(C, me, n);  // it changes nothing, and says if the ped has it
        (is == KEROSENE_OK ? has : hasnt) += std::string(" ") + n;
    }
    ok(hasnt.empty(), "you have every bone that has a simple name", hasnt.empty() ? "" : "not:" + hasnt);
    ok(A->ped_bone_turn(C, me, "apitest_no_such_bone", 1, 1, 1) == KEROSENE_NOT_FOUND, "a bone nobody has: KEROSENE_NOT_FOUND");
}

// ---- the page
KeroMenu g_bodiesPage = 0;
std::vector<std::array<uint64_t, 2>> g_shaped;  // the peds this page changed
LiveText g_liveBody, g_liveShaped;
void shaped(const uint64_t* p) {
    const std::array<uint64_t, 2> e = {p[0], p[1]};
    if (std::find(g_shaped.begin(), g_shaped.end(), e) == g_shaped.end()) g_shaped.push_back(e);
}
void bodiesBack() {
    for (const auto& p : g_shaped) A->ped_body_clear(C, p.data(), nullptr), A->ped_bone_clear(C, p.data(), nullptr);
    g_shaped.clear(), g_liveBody.at = g_liveShaped.at = -1;
}
void testBodies() {
    bodiesBack();  // what the page has on
    uint64_t me[2] = {};
    if (U->player(C, me) != KEROSENE_OK) return skip("bodies and bones", "you're not in the game yet");
    if (worksHere("ped_body", "the shape of a body")) testBodyParts(me);
    testBones(me);
}
// The peds within RADIUS, the nearest first, without the player.
std::vector<std::array<uint64_t, 2>> pedsNear(float radius) {
    static uint64_t e[256][2];
    uint64_t me[2] = {};
    uint32_t n = 0;
    KeroWorldOptionsV1 o = {sizeof o};
    o.radius = radius;
    std::vector<std::array<uint64_t, 2>> out;
    U->player(C, me);
    if (A->world_list(C, KEROSENE_ENTITY_PED, &o, e, 256, &n) != KEROSENE_OK) return out;
    for (uint32_t i = 0; i < std::min<uint32_t>(n, 256); ++i)
        if (e[i][0] != me[0] || e[i][1] != me[1]) out.push_back({e[i][0], e[i][1]});
    return out;
}
void KEROSENE_CALL bigHeads(void*) {
    if (worldBlocked()) return;
    int done = 0;
    std::string refused;
    const auto near30 = pedsNear(30);
    for (const auto& p : near30) {
        const int32_t r = A->ped_bone_scale(C, p.data(), "head", 2, 2, 2);
        if (r == KEROSENE_OK) shaped(p.data()), ++done;
        else if (r != KEROSENE_NOT_FOUND && refused.empty()) refused = ". Then: " + whyNot(r, "ped_bone_move");
    }
    say(near30.empty() ? "nobody within 30 m" : F("%d of %d heads are big now", done, int(near30.size())) + refused);
}
// The nearest one that takes it: a child or an animal doesn't.
void onNearest(const char* what, const char* feature, int32_t (*change)(const uint64_t*)) {
    if (worldBlocked()) return;
    int32_t r = KEROSENE_NOT_FOUND;
    for (const auto& p : pedsNear(30)) {
        r = change(p.data());
        if (r == KEROSENE_OK) return shaped(p.data()), say(what);
        if (r != KEROSENE_NOT_FOUND) break;
    }
    say(r == KEROSENE_NOT_FOUND ? "nobody within 30 m can do that" : whyNot(r, feature));
}
void KEROSENE_CALL raiseArm(void*) {
    onNearest("the nearest ped's right arm is turned", "ped_bone_turn", [](const uint64_t* p) {
        const int32_t r = A->ped_bone_turn(C, p, "right_upper_arm", 0, 0, 80);
        return r == KEROSENE_OK ? A->ped_bone_turn(C, p, "right_forearm", 0, 0, 60) : r;
    });
}
int32_t allFat(const uint64_t* p, float value) {  // every part with fat in its name, and the belly
    int32_t first = KEROSENE_NOT_FOUND;
    KeroBodyPartV1 part = {sizeof part};
    for (uint32_t i = 0; A->ped_body_info(C, i, &part) == KEROSENE_OK; ++i) {
        if (!strstr(part.name, "fat") && strcmp(part.name, "belly_round")) continue;
        const int32_t r = A->ped_body_set(C, p, part.name, value < part.low ? part.low : value);
        if (r != KEROSENE_NOT_FOUND && (first == KEROSENE_NOT_FOUND || r == KEROSENE_OK)) first = r;
    }
    return first;
}
void KEROSENE_CALL fatPed(void*) { onNearest("the nearest ped is fat now", "ped_body", [](const uint64_t* p) { return allFat(p, 1.5f); }); }
void KEROSENE_CALL thinPed(void*) { onNearest("the nearest ped is thin now", "ped_body", [](const uint64_t* p) { return allFat(p, -1); }); }
void KEROSENE_CALL myBelly(void*) {
    if (worldBlocked()) return;
    uint64_t me[2] = {};
    U->player(C, me);
    const int32_t r = A->ped_body_set(C, me, "belly_fat", 1);
    if (r == KEROSENE_OK) shaped(me);
    say(r == KEROSENE_OK ? "your belly is big. Now move Belly Fat in Wardrobe > Body Shape: that must win" : r == KEROSENE_BUSY ? "KEROSENE_BUSY: Belly Fat is set in Body Shape, and wins" : whyNot(r, "ped_body"));
}
void KEROSENE_CALL allBack(void*) { bodiesBack(), say("all bodies are as they were"); }
std::string readBelly() {
    uint64_t me[2] = {};
    float now = 0, own = 0;
    U->player(C, me);
    const int32_t r = A->ped_body_get(C, me, "belly_fat", &now, &own);
    return r == KEROSENE_OK ? F("%.2f, your own %.2f", now, own) : whyNot(r, "ped_body");
}
std::string readShaped() {
    return F("%d body parts, %d turned and %d resized bones", U->count(C, UNDOTEST_BODY_PART), U->count(C, UNDOTEST_BONE_TURN), U->count(C, UNDOTEST_BONE_MOVE));
}
void buildBodiesPage() {
    g_shaped.clear(), g_liveBody.at = g_liveShaped.at = -1;
    g_bodiesPage = A->menu_create(C, "API Test: Bodies");
    A->add_link(C, g_main, "Bodies", "Big heads, a raised arm, fat and thin peds, and your own belly against Body Shape.", g_bodiesPage);
    A->add_action(C, g_bodiesPage, "Put It All Back", "Everything this page changed, on every ped.", allBack, nullptr);
    A->add_header(C, g_bodiesPage, "Peds near you");
    A->add_action(C, g_bodiesPage, "Big Heads on Everyone", "Everyone within 30 m, up to your share of bones. Their heads should be twice as big. Do hats and hair go along?", bigHeads, nullptr);
    A->add_action(C, g_bodiesPage, "Turn an Arm", "The nearest ped's right arm: the upper arm by 80 degrees and the elbow by 60, on top of what the ped does.", raiseArm, nullptr);
    A->add_action(C, g_bodiesPage, "Make One Fat", "The nearest ped: all its fat to the most there is.", fatPed, nullptr);
    A->add_action(C, g_bodiesPage, "Make One Thin", "The nearest ped: all its fat to the least there is.", thinPed, nullptr);
    A->add_header(C, g_bodiesPage, "You, and Body Shape");
    A->add_action(C, g_bodiesPage, "A Big Belly for Me", "Your own Belly Fat to 1. Set Belly Fat in Wardrobe > Body Shape afterwards: Body Shape wins, and when you put it back to 0 the big belly is back.", myBelly, nullptr);
    A->add_info(C, g_bodiesPage, "My Belly Fat", "What it is now, and what it is without any addon.", [](void*, char* out, uint32_t cap) { putText(out, cap, g_liveBody.get(readBelly)); }, nullptr);
    A->add_info(C, g_bodiesPage, "On Now", "What this addon has changed on all peds.", [](void*, char* out, uint32_t cap) { putText(out, cap, g_liveShaped.get(readShaped)); }, nullptr);
}
