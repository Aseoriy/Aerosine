// API Test: Clothes (1.4). api_test_addon.cpp includes this once, inside its own code.
KeroMenu g_clothesPage;
LiveText g_livePerson, g_liveMe;
std::string g_clothesDid = "nothing yet";

std::vector<KeroWornV1> wornBy(const uint64_t* ped) {
    std::vector<KeroWornV1> all(128);
    uint32_t n = 0;
    if (A->ped_worn_list(C, ped, all.data(), uint32_t(all.size()), &n) != KEROSENE_OK) n = 0;
    return all.resize(std::min<size_t>(n, all.size())), all;
}
std::string wornText(const uint64_t* ped) {
    std::string s;
    for (const KeroWornV1& w : wornBy(ped)) s += (s.empty() ? "" : ", ") + (w.slot[0] ? std::string(w.slot) : F("(%08X)", w.category));
    return s.empty() ? "it can't be read now" : s;
}
// The nearest people within 30 m, without you.
std::vector<std::array<uint64_t, 2>> peopleNear() {
    std::vector<std::array<uint64_t, 2>> out;
    uint64_t all[64][2], me[2] = {0, 0};
    uint32_t n = 0;
    KeroWorldOptionsV1 o = {sizeof o};
    o.radius = 30;
    if (!U || U->player(C, me) != KEROSENE_OK || A->world_list(C, KEROSENE_ENTITY_PED, &o, all, 64, &n) != KEROSENE_OK) return out;
    for (uint32_t i = 0; i < std::min<uint32_t>(n, 64); ++i)
        if (all[i][0] != me[0] || all[i][1] != me[1]) out.push_back({all[i][0], all[i][1]});
    return out;
}
const char* const kSwapSlots[] = {"jackets", "coats", "hoodies", "sweatshirts", "shirts", "tshirts", "tanktops", "dress", "pants", "shorts", "skirts"};
const char* const kHeadSlots[] = {"hats", "helmets", "shades", "goggles", "masks"};

// The automatic checks. The clothes themselves take the game a few seconds, so nothing here has time to show.
void testClothes() {
    uint64_t me[2] = {0, 0};
    const bool here = U && U->player(C, me) == KEROSENE_OK;
    if (worksHere("ped_worn", "what people wear") && ok(here, "your own ped is there")) {
        const std::vector<KeroWornV1> mine = wornBy(me);
        uint32_t n = 0;
        bool named = true;
        for (const KeroWornV1& w : mine) named &= w.item && w.category && (!w.slot[0] || joaat(w.slot) == w.category);
        ok(!mine.empty() && named, "what you wear, each piece with its slot", wornText(me));
        KeroWornV1 one[2];
        memset(one, 0x55, sizeof one);
        ok(A->ped_worn_list(C, me, one, 1, &n) == KEROSENE_OK && n == mine.size() && one[1].item == 0x55555555u, "with room for one: it counts them all, and writes one", F("%u", n));
    }
    if (!worksHere("ped_worn_equip", "dressing people")) return;
    if (here) ok(A->ped_worn_remove(C, me, 0, "heads") == KEROSENE_BAD_ARG, "your head stays on");
    ok(A->ped_worn_clear(C, nullptr) == KEROSENE_OK, "putting back nothing is fine");
    const auto people = peopleNear();
    if (people.empty()) return skip("dressing somebody", "nobody within 30 m");
    const uint64_t* p = people[0].data();
    const std::vector<KeroWornV1> on = wornBy(p);
    if (on.empty()) return skip("dressing somebody", "what they wear can't be read");
    for (const KeroWornV1& w : on) {
        const int32_t r = A->ped_worn_remove(C, p, w.item, nullptr);
        if (r != KEROSENE_OK) continue;
        ok(A->ped_worn_remove(C, p, w.item, nullptr) == KEROSENE_OK && U->count(C, UNDOTEST_WORN) == 1, F("%s off, asked twice: one change", w.slot));
        ok(A->ped_worn_clear(C, p) == KEROSENE_OK && U->count(C, UNDOTEST_WORN) == 0, "and taken back at once");
        return ok(wornBy(p).size() == on.size(), "they still wear all of it"), void();
    }
    skip("taking a piece off somebody", "nothing the nearest person wears can come off");
}

void clothesSay(const std::string& what, int32_t r) {
    g_clothesDid = what + (r == KEROSENE_OK ? ": asked for" : ": " + whyNot(r, "ped_worn_equip"));
    A->notify(C, g_clothesDid.c_str());
}
void KEROSENE_CALL clothesSwap(void*) {  // the nearest who can get what somebody else near wears in the same slot
    const auto people = peopleNear();
    std::vector<std::vector<KeroWornV1>> on;
    for (const auto& p : people) on.push_back(wornBy(p.data()));
    for (size_t i = 0; i < people.size(); ++i)
        for (const KeroWornV1& old : on[i])
            for (const char* slot : kSwapSlots)
                for (size_t j = 0; j < people.size() && !strcmp(slot, old.slot); ++j)
                    for (const KeroWornV1& w : on[j]) {
                        if (strcmp(w.slot, slot) || w.item == old.item) continue;
                        const int32_t r = A->ped_worn_equip(C, people[i].data(), w.item);
                        if (r != KEROSENE_NOT_FOUND) return clothesSay(F("Person %d of those near you, new %s", int(i) + 1, slot), r);  // else it's for another body
                    }
    clothesSay("No two people within 30 m can swap", KEROSENE_NOT_FOUND);
}
void KEROSENE_CALL clothesHead(void*) {
    const auto people = peopleNear();
    for (const auto& p : people)
        for (const KeroWornV1& w : wornBy(p.data()))
            for (const char* s : kHeadSlots)
                if (!strcmp(s, w.slot)) return clothesSay(F("Off: %s", w.slot), A->ped_worn_remove(C, p.data(), 0, w.slot));
    clothesSay("Nobody within 30 m has a hat, glasses or a mask on", KEROSENE_NOT_FOUND);
}
void KEROSENE_CALL clothesBack(void*) { clothesSay("Everyone's own clothes", A->ped_worn_clear(C, nullptr)); }
std::string readPerson() {
    const auto people = peopleNear();
    return people.empty() ? "nobody within 30 m" : wornText(people[0].data());
}
std::string readMyClothes() {
    uint64_t me[2] = {0, 0};
    return U && U->player(C, me) == KEROSENE_OK ? wornText(me) : "you're not there now";
}
void buildClothesPage() {
    g_clothesPage = A->menu_create(C, "API Test: Clothes");
    A->add_link(C, g_main, "Clothes", "What people wear: read it, change it, put it back.", g_clothesPage);
    A->add_action(C, g_clothesPage, "Give Somebody Another Top or Pants", "Stand near a few people. After a few seconds the nearest one that it fits wears the same as somebody else here, in place of their own.", clothesSwap, nullptr);
    A->add_action(C, g_clothesPage, "Take Off a Hat, Glasses or Mask", "From the nearest person who has one on. It's gone within a second.", clothesHead, nullptr);
    A->add_action(C, g_clothesPage, "Put It All Back", "Everyone gets their own clothes back within a few seconds, just as they were.", clothesBack, nullptr);
    A->add_info(C, g_clothesPage, "Last Asked", "What the last of these rows did.", [](void*, char* out, uint32_t cap) { putText(out, cap, g_clothesDid); }, nullptr);
    A->add_info(C, g_clothesPage, "The Nearest Person Wears", "Their slots. Watch it change.", [](void*, char* out, uint32_t cap) { putText(out, cap, g_livePerson.get(readPerson)); }, nullptr);
    A->add_info(C, g_clothesPage, "You Wear", "Only read, never changed here. Change clothes in the Wardrobe: this follows.", [](void*, char* out, uint32_t cap) { putText(out, cap, g_liveMe.get(readMyClothes)); }, nullptr);
}
