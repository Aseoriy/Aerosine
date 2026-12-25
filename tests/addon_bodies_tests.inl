// undo_addons_test.cpp: the tests of Bodies and Looks.
Ref meRef() { return refOf(game::me()); }
int32_t shape(const Api* a, const Ref& p, const char* part, float v) { return a->ped_body_set(a->context, p.data(), part, v); }
int32_t unshape(const Api* a, const Ref& p, const char* part = nullptr) { return a->ped_body_clear(a->context, p.data(), part); }
int32_t readShape(const Api* a, const Ref& p, const char* part, float* now, float* own) { return a->ped_body_get(a->context, p.data(), part, now, own); }
int32_t turn(const Api* a, const Ref& p, const char* bone, float x, float y, float z) { return a->ped_bone_turn(a->context, p.data(), bone, x, y, z); }
int32_t shift(const Api* a, const Ref& p, const char* bone, float x, float y, float z) { return a->ped_bone_move(a->context, p.data(), bone, x, y, z); }
int32_t resize(const Api* a, const Ref& p, const char* bone, float x, float y, float z) { return a->ped_bone_scale(a->context, p.data(), bone, x, y, z); }
int32_t unbone(const Api* a, const Ref& p, const char* bone = nullptr) { return a->ped_bone_clear(a->context, p.data(), bone); }
const bodyshape::Control& partCalled(const char* key) {
    for (const bodyshape::Control& c : bodyshape::kControls) if (!strcmp(c.key, key)) return c;
    return bodyshape::kControls[0];
}
float onBody(const Ref& p, uint32_t id) { Entity e; e.a = p[0], e.b = p[1]; const auto* all = bodyOf(e); return all && all->count(id) ? all->at(id) : -99; }
float stockOn(const Ref& p, uint32_t id) { return g_bodyGame.stock[p[0] + p[1]][id]; }
Ref newPed(const Api* a = M::A) { return refOf(spawnPed(a)); }
constexpr int kHeadTag = 0x5226, kLeftHand = bodyshape::boneTag("SKEL_L_HAND");

void testBodyParts() {
    both("the shape of a body");
    const Api *a = M::A, *b = P::A;
    const Ref ped = newPed();
    int n = 0, wrong = 0;
    KeroBodyPartV1 p{sizeof p};
    for (; a->ped_body_info(M::C, uint32_t(n), &p) == KEROSENE_OK; ++n) {
        const bodyshape::Control& c = bodyshape::kControls[n];
        float now = 9, own = 9;
        wrong += strcmp(p.name, c.key) || p.high != 1.5f || p.low != (c.less ? -1.f : -0.5f) || readShape(a, ped, p.name, &now, &own) != KEROSENE_OK || now != own || now != onBody(ped, c.more);
        for (const float v : {p.low, 0.f, 0.25f, p.high}) {
            const bool less = c.less && v < 0;
            wrong += shape(a, ped, p.name, v) != KEROSENE_OK || onBody(ped, c.more) != (less ? 0 : v) || (c.less && onBody(ped, c.less) != (less ? -v : 0));
            wrong += readShape(b, ped, p.name, &now, &own) != KEROSENE_OK || now != v || own != stockOn(ped, c.more);
        }
        const std::string was = bodiesNow();
        for (const float v : {std::nextafter(p.low, -9.f), std::nextafter(p.high, 9.f), nanf("")}) wrong += shape(a, ped, p.name, v) != KEROSENE_BAD_ARG;
        wrong += bodiesNow() != was || unshape(a, ped, p.name) != KEROSENE_OK || !bodiesNow().empty();
    }
    check(n == 36 && !wrong && a->ped_body_info(M::C, uint32_t(n), &p) == KEROSENE_NOT_FOUND && !*p.name && !g.bad, "all 36 parts: listed, read, set to both ends, refused past them, given back", std::to_string(wrong));

    const uint32_t more = partCalled("belly_fat").more, less = partCalled("belly_fat").less;
    float now = 0, own = 0;
    check(shape(a, ped, "Belly_Fat", 1) == KEROSENE_OK && shape(b, ped, "belly_fat", -0.5f) == KEROSENE_OK && onBody(ped, more) == 0 && onBody(ped, less) == 0.5f, "the last one wins; capitals don't matter");
    const int sets = g_bodyGame.sets, reads = g_bodyGame.reads;
    for (int i = 0; i < 100; ++i) check(shape(a, ped, "belly_fat", 1) == KEROSENE_OK, "the same again");
    check(g_bodyGame.sets == sets && g_bodyGame.reads == reads && onBody(ped, less) == 0.5f, "costs nothing, and doesn't take it back");
    check(readShape(a, ped, "belly_fat", nullptr, &own) == KEROSENE_OK && own == stockOn(ped, more) && readShape(a, ped, "belly_fat", &now, nullptr) == KEROSENE_OK && now == -0.5f && readShape(a, ped, "belly_fat", nullptr, nullptr) == KEROSENE_BAD_ARG, "either number may be NULL, not both");
    check(unshape(b, ped, "belly_fat") == KEROSENE_OK && onBody(ped, more) == 1 && onBody(ped, less) == 0 && unshape(b, ped, "belly_fat") == KEROSENE_OK && unshape(b, ped) == KEROSENE_OK, "cleared: the other's is back. Clearing nothing is fine");
    shape(a, ped, "biceps", 1.5f), shape(a, meRef(), "biceps", 1);
    check(unshape(a, ped) == KEROSENE_OK && onBody(ped, more) == stockOn(ped, more) && onBody(meRef(), partCalled("biceps").more) == 1 && unshape(a, meRef()) == KEROSENE_OK && bodiesNow().empty(), "NULL: all of one ped's, and only its");

    g_case = "parts by the game's own names";
    const uint32_t ankle = util::joaat("ankle_size");
    check(shape(a, ped, "Ankle_Size", 9) == KEROSENE_OK && onBody(ped, ankle) == 9 && readShape(a, ped, util::fmt("0x%08X", ankle).c_str(), &now, &own) == KEROSENE_OK && now == 9 && own == 0.3f, "a control that Kerosene has no name for, and its number");
    shape(b, ped, util::fmt("0x%x", ankle).c_str(), -2);
    check(onBody(ped, ankle) == -2 && unshape(b, ped) == KEROSENE_OK && onBody(ped, ankle) == 9, "both are the same one");
    check(shape(a, ped, "belly_fat", 1) == KEROSENE_OK && shape(b, ped, util::fmt("0x%08X", less).c_str(), 0.75f) == KEROSENE_OK && onBody(ped, less) == 0.75f && onBody(ped, more) == 0 && readShape(b, ped, "belly_fat", &now, nullptr) == KEROSENE_OK && now == -0.75f &&
          readShape(b, ped, util::fmt("0x%08X", less).c_str(), &now, nullptr) == KEROSENE_OK && now == 0.75f && undo::count(&*addons::g_addons[0], undo::Kind::BodyPart) + undo::count(&*addons::g_addons[1], undo::Kind::BodyPart) == 3, "a part's control for less is that part, the other way round");
    unshape(b, ped);
    check(onBody(ped, more) == 1 && onBody(ped, less) == 0, "so the other's is back");
    unshape(a, ped);

    g_case = "a body without it";
    const int lines = g_bodyGame.lines;
    for (int i = 0; i < 20; ++i) check(shape(a, meRef(), "breast_size", 1) == KEROSENE_NOT_FOUND && readShape(a, meRef(), "breast_size", &now, &own) == KEROSENE_NOT_FOUND && !now && !own && unshape(a, meRef(), "breast_size") == KEROSENE_NOT_FOUND && shape(a, ped, "no_such_part", 1) == KEROSENE_NOT_FOUND, "a part it hasn't got");
    const Ref bare = newPed();
    g_bodyGame.noBody.insert(bare[0] + bare[1]);
    for (int i = 0; i < 20; ++i) check(shape(a, bare, "biceps", 1) == KEROSENE_NOT_FOUND, "a ped without any");
    check(g_bodyGame.lines == lines + 1 && !g.bad, "ViceHook was asked in vain once", std::to_string(g_bodyGame.lines - lines));
    later(11), g_bodyGame.noBody.clear();
    check(shape(a, bare, "biceps", 1) == KEROSENE_OK, "asked again after a while");
    unshape(a, bare);
    g_bodyGame.stuck = {less};
    const int before = g_bodyGame.lines;
    for (int i = 0; i < 20; ++i) check(shape(a, ped, "belly_fat", -1) == KEROSENE_ERROR && bodiesNow().empty(), "refused at its second control: nothing has changed");
    check(g_bodyGame.lines == before + 2, "and ViceHook isn't asked in every frame: one line for the change, one for taking it back", std::to_string(g_bodyGame.lines - before));
    g_bodyGame.stuck.clear();
    g_bodyGame.child = true;
    check(shape(a, ped, "biceps", 1) == KEROSENE_NOT_FOUND && shape(a, ped, "0xC0FD5915", 1) == KEROSENE_NOT_FOUND && turn(a, ped, "head", 1, 1, 1) == KEROSENE_NOT_FOUND && resize(a, ped, "head", 2, 2, 2) == KEROSENE_NOT_FOUND && shift(a, ped, "head", 1, 0, 0) == KEROSENE_NOT_FOUND && bodiesNow().empty(), "never a child's body");
    g_bodyGame.child = false;
    check(shape(a, refOf(car(0)), "biceps", 1) == KEROSENE_BAD_HANDLE && unshape(a, {777, 0x3ADE}) == KEROSENE_BAD_HANDLE && turn(a, refOf(car(0)), "head", 1, 1, 1) == KEROSENE_BAD_HANDLE && unbone(a, {777, 0x3ADE}) == KEROSENE_BAD_HANDLE, "a car, and a ped that isn't there");
    isBack();
}

void testBodyLimits() {
    both("how many bodies");
    const Api *a = M::A, *b = P::A;
    setNumber("Peds Per Addon", 60);
    std::vector<Ref> peds;
    for (int i = 0; i < 40; ++i) peds.push_back(newPed());
    int good = 0, limit = 0;
    for (const Ref& p : peds) for (const char* part : {"biceps", "belly_fat", "butt_size"}) {
        const int32_t r = shape(a, p, part, 1);
        good += r == KEROSENE_OK, limit += r == KEROSENE_LIMIT;
    }
    check(good == 96 && limit == 24, "32 peds, however many parts each", util::fmt("%d, %d", good, limit));
    check(shape(b, peds[39], "biceps", 1) == KEROSENE_OK && shape(a, peds[0], "calf_fat", 1) == KEROSENE_OK, "the partner has its own share, and one that's changed can be changed more");
    Entity gone;
    gone.a = peds[3][0], gone.b = peds[3][1], game::deleteEntity(gone);
    g_bodyGame.now.erase(gone.a + gone.b), later(1);
    check(shape(a, peds[39], "biceps", 0.5f) == KEROSENE_OK && shape(a, peds[3], "biceps", 1) == KEROSENE_BAD_HANDLE, "one that's gone makes room within a second");
    setNumber("Changed Bodies Per Addon", 5);
    check(shape(a, peds[38], "biceps", 1) == KEROSENE_LIMIT, "the player can change it");
    good = 0;
    for (const Ref& p : peds) good += resize(a, p, "head", 2, 2, 2) == KEROSENE_OK;
    check(good == 32 && resize(a, peds[38], "head", 2, 2, 2) == KEROSENE_LIMIT && turn(a, peds[0], "head", 0, 0, 9) == KEROSENE_OK && turn(a, peds[0], "neck", 0, 0, 9) == KEROSENE_LIMIT, "32 bones; one that's changed can be turned as well", std::to_string(good));
    check(has(undo::report(addons::byContext(M::C)), "32 changed bodies") && has(undo::report(addons::byContext(M::C)), "32 moved bones"), "the report counts bodies", undo::report(addons::byContext(M::C)));
    press(kSettings, "API Test"), press(kSettings, "API Test Partner");
    frames(3);
    isBack();
}

void testBones() {
    both("bones");
    const Api *a = M::A, *b = P::A;
    const Ref ped = newPed(), me = meRef();
    const auto movedOn = [&](int tag) { return g_bodyGame.moved.count({ped[0], tag}) ? g_bodyGame.moved[{ped[0], tag}] : std::array<float, 6>{}; };
    using Six = std::array<float, 6>;
    check(resize(a, ped, "head", 2, 3, 4) == KEROSENE_OK && movedOn(kHeadTag) == Six{0, 0, 0, 2, 3, 4} && shift(a, ped, "SKEL_Head", 0.5f, -1, 1) == KEROSENE_OK && movedOn(kHeadTag) == Six{0.5f, -1, 1, 2, 3, 4} &&
          resize(a, ped, "0x5226", 0.1f, 1, 1) == KEROSENE_OK && movedOn(kHeadTag) == Six{0.5f, -1, 1, 0.1f, 1, 1}, "a move keeps the scale, and a scale the move; by any of its names");
    check(shift(b, ped, "head", 0.25f, 0, 0) == KEROSENE_OK && movedOn(kHeadTag) == Six{0.25f, 0, 0, 1, 1, 1}, "another addon starts from the bone as it is");
    check(shift(a, ped, "head", 0.5f, -1, 1) == KEROSENE_OK && movedOn(kHeadTag)[0] == 0.25f, "the same again doesn't take it back");
    check(unbone(b, ped, "head") == KEROSENE_OK && movedOn(kHeadTag) == Six{0.5f, -1, 1, 0.1f, 1, 1}, "and then the first one's is back");
    check(turn(a, ped, "head", 10, 20, -720) == KEROSENE_OK && g_bodyGame.turned.size() == 1 && unbone(a, ped, "head") == KEROSENE_OK && bodiesNow().empty(), "cleared: turn, move and scale");
    turn(a, ped, "head", 1, 2, 3), shift(a, ped, "left_hand", 1, 0, 0), turn(a, me, "head", 1, 2, 3), turn(b, ped, "neck", 1, 2, 3);
    check(unbone(a, ped) == KEROSENE_OK && g_bodyGame.moved.empty() && g_bodyGame.turned.size() == 1 && g.turned.size() == 1 && unbone(a, me) == KEROSENE_OK && unbone(b, ped) == KEROSENE_OK && unbone(b, ped) == KEROSENE_OK && bodiesNow().empty(), "NULL: all of ours on that ped");

    struct Named { const char *name, *game; };
    int wrong = 0;
    for (const Named& n : {Named{"head", "SKEL_HEAD"}, {"neck", "SKEL_NECK1"}, {"chest", "SKEL_SPINE4"}, {"belly", "SKEL_SPINE1"}, {"hips", "SKEL_PELVIS"}, {"jaw", "FB_JAW"}, {"left_shoulder", "SKEL_L_CLAVICLE"}, {"right_upper_arm", "SKEL_R_UPPERARM"},
                           {"left_forearm", "SKEL_L_FOREARM"}, {"Right_Hand", "SKEL_R_HAND"}, {"left_thigh", "SKEL_L_THIGH"}, {"right_calf", "SKEL_R_CALF"}, {"left_foot", "SKEL_L_FOOT"}, {"right_toes", "SKEL_R_TOE0"}, {"left_eye", "FB_L_EYEBALL"}}) {
        wrong += turn(a, ped, n.name, 0, 0, 5) != KEROSENE_OK || !g_bodyGame.turned.count({ped[0], bodyshape::boneTag(n.game)}) || g_bodyGame.turned.size() != 1 || unbone(a, ped, n.game) != KEROSENE_OK || !g_bodyGame.turned.empty();
    }
    check(!wrong, "the simple names are the right bones", std::to_string(wrong));
    const int lines = g_bodyGame.lines;
    for (const char* n : {"hand", "left_head", "left_", "tail", "0x1234", "SKEL_L_NOSE"}) check(turn(a, ped, n, 1, 1, 1) == KEROSENE_NOT_FOUND && unbone(a, ped, n) == KEROSENE_NOT_FOUND, std::string("no such bone: ") + n);
    check(g_bodyGame.lines == lines && bodiesNow().empty(), "and ViceHook wasn't asked for one");
    for (int i = 0; i < 40; ++i) g_bodyGame.moved[{9999, i + 1}] = {}, g_bodyGame.turned[{9998, i + 1}] = {};  // another mod's
    for (int i = 0; i < 20; ++i) check(turn(a, ped, "head", 1, 1, 1) == KEROSENE_ERROR, "another mod has them all");
    check(g_bodyGame.lines == lines + 1, "asked once in 3 seconds", std::to_string(g_bodyGame.lines - lines));
    g_bodyGame.moved.clear(), g_bodyGame.turned.clear(), later(4);
    check(turn(a, ped, "head", 1, 1, 1) == KEROSENE_OK && unbone(a, ped) == KEROSENE_OK, "then there's room");
    isBack();

    g_case = "a ped that goes";
    shape(a, ped, "biceps", 1), turn(a, ped, "head", 1, 1, 1), resize(a, ped, "head", 2, 2, 2);
    Entity gone;
    gone.a = ped[0], gone.b = ped[1], game::deleteEntity(gone);
    g_bodyGame.now.erase(ped[0] + ped[1]);
    later(2);
    check(undo::g_list.empty() && undo::g_parts.empty() && g_bodyGame.turned.empty() && g_bodyGame.moved.empty(), "is forgotten, and its bones have made room");
    isBack();
}

void testBodyShapeWins() {
    both("Body Shape wins");
    const Api *a = M::A, *b = P::A;
    const Ref me = meRef();
    const bodyshape::Control& fat = partCalled("belly_fat");
    const uint32_t biceps = partCalled("biceps").more;
    auto& shapeNow = g_bodyGame;
    const float stock = onBody(me, fat.more);
    float now = 0, own = 0;
    shape(a, me, "belly_fat", -1), shape(a, me, "biceps", 1), frames(60);
    shapeNow.slider[fat.more] = 0.5f, frame();  // the player moves Belly Fat: the first change ever, so Body Shape reads its base
    int wrong = 0;
    for (const auto& s : shapeNow.stock[me[0] + me[1]]) wrong += controlOf(s.first) && shapeNow.base[s.first] != s.second;
    check(!wrong && shapeNow.base.size() > 40, "what it saves as the character's own is the game's, not an addon's", std::to_string(wrong));
    frames(120);
    check(onBody(me, fat.more) == stock + 0.5f && onBody(me, fat.less) == 0 && onBody(me, biceps) == 1, "the player's belly shows, and the addon's biceps");
    check(shape(a, me, "belly_fat", 1) == KEROSENE_BUSY && shape(a, me, "belly_fat", -1) == KEROSENE_BUSY && shape(b, me, util::fmt("0x%08X", fat.less).c_str(), 1) == KEROSENE_BUSY && onBody(me, fat.more) == stock + 0.5f, "KEROSENE_BUSY, by each of its names, and nothing changes");
    check(readShape(a, me, "belly_fat", &now, &own) == KEROSENE_OK && now == stock + 0.5f && own == now, "read: what the player set isn't an addon's change", util::fmt("%g %g", now, own));
    shapeNow.slider.clear(), frame();
    check(onBody(me, fat.more) == stock, "the slider is back at 0: the character's own first");
    frames(60);
    check(onBody(me, fat.more) == 0 && onBody(me, fat.less) == 1, "then the addon's, by itself");
    check(readShape(a, me, "belly_fat", &now, &own) == KEROSENE_OK && now == -1 && own == stock, "over the right own value", util::fmt("%g %g", now, own));
    shapeNow.slider[fat.more] = 0.5f, frames(60);
    check(unshape(a, me, "belly_fat") == KEROSENE_OK && onBody(me, fat.more) == stock + 0.5f, "cleared while it waits: the player's stays");
    shapeNow.slider.clear(), frames(60);
    check(onBody(me, fat.more) == stock && onBody(me, fat.less) == 0 && unshape(a, me) == KEROSENE_OK, "and nothing comes back");
    isBack();

    g_case = "Body Shape's bones win";
    shapeNow.bones = {kHeadTag};
    check(turn(a, me, "head", 1, 1, 1) == KEROSENE_BUSY && resize(a, me, "head", 2, 2, 2) == KEROSENE_BUSY && shift(a, me, "head", 0, 0, 0) == KEROSENE_BUSY && turn(a, me, "left_hand", 1, 1, 1) == KEROSENE_OK && resize(a, newPed(), "head", 2, 2, 2) == KEROSENE_OK, "only that bone, and only the player's");
    shapeNow.bones.clear();
    turn(a, me, "head", 1, 1, 1), resize(a, me, "head", 2, 2, 2), turn(b, me, "head", 7, 7, 7);
    shapeNow.bones = {kHeadTag}, frames(60);
    check(!g.turned.count(kHeadTag) && !g.moved.count(kHeadTag) && g.turned.count(kLeftHand), "used later: ours steps aside");
    unbone(b, me);
    check(!g.turned.count(kHeadTag), "and what was below waits too");
    shapeNow.bones.clear(), frames(60);
    check(g.turned[kHeadTag][0] == 1 && g.moved[kHeadTag][3] == 2, "back when it's free");
    shapeNow.bones = {kHeadTag}, frames(60);
    press(kSettings, "API Test");
    isBack("stopped while it waits");
    check(undo::g_boneWaits.empty() && undo::g_parts.empty(), "nothing is left waiting");
    shapeNow.bones.clear(), frames(60);
    isBack("later");
}

void testBodyLetGo() {
    both("a part that the game's animation drives");
    const Ref ped = newPed();
    const uint32_t id = partCalled("chest_height").more;
    shape(M::A, ped, "chest_height", 1), shape(M::A, ped, "biceps", 1);
    g_bodyGame.animated = {id};
    const int sets = g_bodyGame.sets;
    frames(3000);
    check(logged("keeps setting body control") == 1 && g_bodyGame.sets - sets < 12 && onBody(ped, id) == stockOn(ped, id) && onBody(ped, partCalled("biceps").more) == 1, "put back a few times, then left to the game, with one line", std::to_string(g_bodyGame.sets - sets));
    for (int i = 0; i < 50; ++i) shape(M::A, ped, "chest_height", 1), frame();
    check(g_bodyGame.sets - sets < 12, "the same again doesn't start it anew");
    const int before = g_bodyGame.reads;
    frames(500);
    check(g_bodyGame.reads - before <= 11, "one look a second for a whole body", std::to_string(g_bodyGame.reads - before));
    press(kSettings, "API Test");
    isBack();
}

// The same on every ped and on the player, for each way an addon can end.
void bodiesOn() {
    const Ref me = meRef();
    std::vector<Ref> all = {me};
    for (const auto& m : g.made) if (m.second == KEROSENE_ENTITY_PED) all.push_back({m.first, 0x3ADE});
    for (const Ref& p : all) {
        check(shape(M::A, p, "belly_fat", -1) == KEROSENE_OK && shape(M::A, p, "biceps", 1.5f) == KEROSENE_OK && shape(M::A, p, "ankle_size", 2) == KEROSENE_OK, "a body shaped");
        check(turn(M::A, p, "right_hand", 0, 0, 90) == KEROSENE_OK && resize(M::A, p, "right_hand", 2, 2, 2) == KEROSENE_OK && shift(M::A, p, "neck", 0.1f, 0, 0) == KEROSENE_OK, "its bones changed");
    }
    check(!bodiesNow().empty() && gameNow() != g_start, "it's in the game");
}
void testBodyWays() {
    for (const Way& w : kWays) {
        both((std::string("bodies: ") + w.name).c_str());
        const Ref theirs = newPed(P::A);  // the partner's ped, so it stays
        bodiesOn();
        const bool crash = has(w.name, "crash");
        shape(P::A, theirs, "belly_fat", 0.7f), frames(3);
        if (crash) M::g_crash = true, frames(3);  // Crash Me is only for Undo Test's own
        else w.stop();
        if (!w.both) check(onBody(theirs, partCalled("belly_fat").more) == 0.7f && unshape(P::A, theirs) == KEROSENE_OK, "the partner's is still there");
        isBack("at once");
        if (w.again) frames(120), isBack("later");
    }
}
// Whichever call into ViceHook faults, before or after it has worked: once the addon is off all of it is back.
void testBodyFaults() {
    int tried = 0;
    const int before = g_fail;
    std::set<std::string> where;
    for (const bool late : {false, true}) for (const bool stopping : {false, true})
        for (int n = 1, reached = 1; reached && n < 60; ++n) {
            both("bodies: a fault");
            const Ref p = newPed(P::A);
            const auto change = [&](const Api* a) {
                shape(a, p, "belly_fat", 1), shape(a, p, "belly_fat", -1), shape(a, p, "biceps", 1);
                turn(a, p, "head", 1, 1, 1), resize(a, p, "head", 2, 2, 2), unbone(a, p, "head"), shift(a, p, "head", 0, 1, 0), unshape(a, p, "biceps");
            };
            static std::function<void()> job;
            job = [&] { change(M::A); };
            if (stopping) change(M::A);
            g.late = late, g.faultIn = n;
            if (stopping) press(kSettings, "API Test");
            else M::A->post_job(M::C, "bodies", [](void*) { job(); }, nullptr), frame();
            reached = !g.faultIn;
            if (reached) where.insert(g.faultedIn), ++tried;
            g.faultIn = 0;
            frames(60);
            if (!stopping) press(kSettings, "API Test");
            isBack(g.faultedIn);
            check(undo::g_parts.empty(), "nothing is remembered");
            if (g_fail > before) return;
        }
    check(tried > 30 && where.size() == 6, "a fault in each call", util::fmt("%d in %d calls", tried, int(where.size())));
}
void testBodiesOld() {
    both("bodies: an older ViceHook");
    const Api* a = M::A;
    const Ref me = meRef();
    float v = 1;
    g_oldViceHook = true;
    check(shape(a, me, "biceps", 1) == KEROSENE_ERROR && readShape(a, me, "biceps", &v, nullptr) == KEROSENE_ERROR && !v && unshape(a, me, "biceps") == KEROSENE_ERROR && unshape(a, me) == KEROSENE_OK, "bodies");
    check(turn(a, me, "head", 1, 1, 1) == KEROSENE_ERROR && shift(a, me, "head", 1, 1, 1) == KEROSENE_ERROR && resize(a, me, "head", 1, 1, 1) == KEROSENE_ERROR && unbone(a, me, "head") == KEROSENE_ERROR && unbone(a, me) == KEROSENE_OK, "bones");
    check(shape(a, me, "biceps", 2) == KEROSENE_BAD_ARG && shape(a, refOf(car(0)), "biceps", 1) == KEROSENE_BAD_HANDLE, "the arguments and the ped are looked at first");
    KeroBodyPartV1 p{sizeof p};
    check(a->ped_body_info(M::C, 0, &p) == KEROSENE_OK, "the list is there all the same");
    g_oldViceHook = false, g_say[vhx::Feature::BoneTurn] = vhx::State::OldViceHook;
    check(turn(a, me, "head", 1, 1, 1) == KEROSENE_ERROR && resize(a, me, "head", 2, 2, 2) == KEROSENE_OK && unbone(a, me, "head") == KEROSENE_OK && unbone(a, me, "neck") == KEROSENE_OK, "only turning is missing: the others work");
    g_say.clear();
    isBack();
}
void testBodiesPage() {
    const char* const page = "API Test: Bodies";
    both("the Bodies page");
    press(page, "Big Heads on Everyone");
    check(logged("nobody within 30 m") == 1, "nobody there");
    const Ref ped = newPed(P::A), other = newPed(P::A);
    forgetWorld(), frames(30);
    press(page, "Big Heads on Everyone");
    check(g_bodyGame.moved.size() == 2 && g.moved.empty(), "big heads on both, not on the player");
    frames(30), press(page, "Turn an Arm"), frames(30), press(page, "Make One Fat"), frames(30);
    check(g_bodyGame.turned.size() == 2 && (onBody(ped, partCalled("belly_fat").more) == 1.5f || onBody(other, partCalled("belly_fat").more) == 1.5f), "an arm, and one that's fat");
    press(page, "Make One Thin"), frames(30), press(page, "A Big Belly for Me"), frames(30);
    check(onBody(meRef(), partCalled("belly_fat").more) == 1 && has(text(page, "My Belly Fat"), "1.00, your own 0.") && has(text(page, "On Now"), "2 turned and 2 resized"), "and the player's belly", text(page, "My Belly Fat") + " | " + text(page, "On Now"));
    press(page, "Put It All Back");
    isBack();
    press(page, "A Big Belly for Me"), press(kSettings, "API Test");
    isBack("switched off");
}
void testBodies() {
    testBodyParts();
    testBodyLimits();
    testBones();
    testBodyShapeWins();
    testBodyLetGo();
    testBodyWays();
    testBodyFaults();
    testBodiesOld();
    testBodiesPage();
}
