// Kerosene - tattoos (0.15.5, #446): the real tattoos.cpp against a stand-in body and wardrobe. A removed one is off both and stays the
// player's, one put on takes the place of those that aren't worn with it only, and nothing is lost when a step doesn't work.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /D_CRT_SECURE_NO_WARNINGS /Isrc /Iinclude /Isdk\vicehook\inc tests\tattoos_test.cpp
#define NOMINMAX
#define VICEHOOK_BUILDING  // the native calls are made here, not imported
#define KEROSENE_TATTOOS_TEST
#include "../src/tattoos.cpp"

#include <cstdarg>
#include <cstdio>
#include <set>

namespace {
int g_pass = 0, g_fail = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

// The stand-in game: what's on the body, what the wardrobe holds, and what goes wrong.
constexpr uint32_t kBack = 0x101, kArm = 0x102, kArm2 = 0x103, kShirt = 0x200, kGrill = 0x300;
std::map<uint32_t, uint32_t> g_slot = {{kBack, util::joaat("tattoobackfull")}, {0x104, util::joaat("tattoobackupr")}, {kArm, util::joaat("tattooarmlwrlt")},
                                       {kArm2, util::joaat("tattooarmlwrlt")}, {kShirt, 0x9999}, {kGrill, 0xB1B19590}};
std::vector<uint32_t> g_on;
std::vector<wardrobe::Owned> g_own;
std::vector<std::pair<uint32_t, uint32_t>> g_never;  // the game takes the one off when it puts the other on, both ways
int g_wears = 0;
uint32_t g_buys = 0;  // bought in the same moment as the next one goes on
std::set<uint32_t> g_stuck, g_wont;  // the game keeps it on / doesn't put it on
bool g_blind = false, g_noWardrobe = false, g_noEquip = false, g_fullBody = false, g_look = false;
int g_lead = 0, g_equips = 0;
double g_time = 1;
std::vector<std::pair<int, uint32_t>> g_netOff, g_wardOff, g_wardOn, g_wayOff, g_lookOff;
uint64_t g_native = 0, g_args[8], g_ret[2];
int g_argc = 0;
Ped me() { Ped p; p.a = 7; return p; }
bool on(uint32_t i) { return std::count(g_on.begin(), g_on.end(), i) == 1; }
int records(uint32_t i, bool worn) { return int(std::count_if(g_own.begin(), g_own.end(), [&](const wardrobe::Owned& o) { return o.item == i && o.worn == worn; })); }
bool listed(const std::vector<uint32_t>& v, uint32_t i) { return std::find(v.begin(), v.end(), i) != v.end(); }
bool told(const std::vector<std::pair<int, uint32_t>>& v, uint32_t i) { return std::find(v.begin(), v.end(), std::make_pair(g_lead, i)) != v.end(); }
void start(std::vector<uint32_t> body, std::vector<std::pair<uint32_t, bool>> own) {
    tattoos::forget(0), tattoos::forget(1);
    g_on = std::move(body), g_own.clear();
    for (const auto& [i, worn] : own) { wardrobe::Owned o; o.item = i, o.worn = worn, o.guid[0] = g_own.size() + 1; g_own.push_back(o); }
    g_stuck.clear(), g_wont.clear(), g_blind = g_noWardrobe = g_noEquip = g_fullBody = g_look = false, g_lead = 0, g_equips = 0;
    g_netOff.clear(), g_wardOff.clear(), g_wardOn.clear(), g_wayOff.clear(), g_lookOff.clear();
    g_time += 10;
}
const auto kYes = [] { return true; };
}  // namespace

void nativeInit(uint64_t id) { g_native = id, g_argc = 0; }
void nativePush64(uint64_t v) { g_args[g_argc++ & 7] = v; }
uint64_t* nativeCall() {
    g_ret[0] = g_ret[1] = 0;
    if (g_native == 0xDD880D8F2B9452E2ull && g_slot.count(uint32_t(g_args[0]))) g_ret[0] = g_slot[uint32_t(g_args[0])];
    return g_ret;
}
void scriptWait(DWORD ms) { g_time += ms / 1000.0; }
uint32_t getGameVersion() { return 0; }
void* getGameBase() { return nullptr; }
uint32_t util::joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) h += uint8_t(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s), h += h << 10, h ^= h >> 6;
    return h += h << 3, h ^= h >> 11, h + (h << 15);
}
std::string util::fmt(const char* f, ...) {
    char b[1024];
    va_list a;
    va_start(a, f);
    vsnprintf(b, sizeof b, f, a);
    va_end(a);
    return b;
}
void util::log(const char*, ...) {}
double util::now() { return g_time; }
void* util::keptMemory(const wchar_t*, size_t size) { static std::vector<uint64_t> m(size / 8 + 1); return m.data(); }
std::string i18n::tr(std::string_view s) { return std::string(s); }
bool game::exists(const Entity& e) { return e.a != 0; }
int game::leadOf(const Ped&) { return g_lead; }
bool metaped::worn(const Ped&, std::vector<Worn>* out, std::string*) {
    out->clear();
    if (g_blind) return false;
    for (const uint32_t i : g_on) { Worn w; w.item = i, w.cat = g_slot[i], w.key.lo = i, w.keyAt = 0; out->push_back(w); }
    return true;
}
bool metaped::removeItem(const Ped&, uint32_t item, std::string*) { if (!g_stuck.count(item)) g_on.erase(std::remove(g_on.begin(), g_on.end(), item), g_on.end()); return true; }
bool metaped::handsOff(const Ped&, std::string*) { return false; }
int metaped::pieceLoaded(const PieceKey&) { return 1; }
bool metaped::requestPiece(const PieceKey&, std::string*) { return true; }
bool metaped::full(const Ped&, uint32_t) { return g_fullBody; }
bool metaped::waitRoom(const Ped&, uint32_t) { return !g_fullBody; }
bool metaped::wearPiece(const Ped&, const PieceKey& k) {
    const uint32_t i = uint32_t(k.lo);
    ++g_wears;
    if (g_wont.count(i)) return true;
    for (const auto& [a, b] : g_never)
        if (a == i || b == i) g_on.erase(std::remove(g_on.begin(), g_on.end(), a == i ? b : a), g_on.end());
    g_on.push_back(i);
    if (const uint32_t b = std::exchange(g_buys, 0)) g_on.push_back(b), g_on.erase(std::remove(g_on.begin(), g_on.end(), kBack), g_on.end());
    return true;
}
bool wardrobe::load(const Ped&, Contents* out, std::string* why, int) {
    *out = Contents{};
    out->items = g_own;
    if (g_noWardrobe && why) *why = "no wardrobe";
    return !g_noWardrobe;
}
int wardrobe::equip(int, const uint64_t guid[2], bool worn, uint32_t) { ++g_equips; if (!g_noEquip) g_own[size_t(guid[0] - 1)].worn = worn; return 1; }
bool wardrobe::buildKey(const Ped&, uint32_t item, metaped::PieceKey* k, uint32_t) { k->lo = item; return true; }
bool wardrobe::tattooItem(uint32_t) { return false; }
void wardrobe::tattooOff(int lead, uint32_t i) { g_wardOff.push_back({lead, i}); }
void wardrobe::tattooOn(const Ped&, int lead, uint32_t i, bool) { g_wardOn.push_back({lead, i}); }
void wearlook::pieceOn(const Ped&, const metaped::Worn&) {}
void wearlook::pieceOff(const Ped&, uint32_t i) { g_lookOff.push_back({g_lead, i}); }
bool wearlook::lookOn(const Ped&) { return g_look; }
void wearlook::tattooOff(const Ped&, uint32_t i, bool) { g_wayOff.push_back({g_lead, i}); }
void failsafe::artOff(int lead, uint32_t i) { g_netOff.push_back({lead, i}); }
void failsafe::artOn(int, uint32_t) {}

int main() {
    using namespace tattoos;
    // the game's table here: the whole back with the upper back, both ways
    simConflicts = [](uint32_t cat, std::vector<uint32_t>* out) {
        if (cat == util::joaat("tattoobackfull")) out->push_back(util::joaat("tattoobackupr"));
        if (cat == util::joaat("tattoobackupr")) out->push_back(util::joaat("tattoobackfull"));
        return true;
    };
    CHECK(is(g_slot[kBack]) && is(0x18C93ACD) && is(0x60B531C3) && !is(g_slot[kGrill]) && bodyArt(g_slot[kGrill]) && !bodyArt(g_slot[kShirt]) && !is(0), "what a tattoo is");
    CHECK(placeText(util::joaat("tattooarmlwrltout")) == "Forearm, left" && placeText(util::joaat("tattoohandfingersrt")) == "Fingers, right" &&
          placeText(util::joaat("tattoolegsleevertlt")) == "Leg, both sides" && placeText(util::joaat("tattoobackfull")) == "Back" &&
          placeText(util::joaat("tattoofacebrowlt")) == "Face, left" && placeText(util::joaat("tattootorsofrt")) == "Chest and Stomach" &&
          placeText(util::joaat("tattooarmuprbrt")) == "Upper Arm" && placeText(0x18C93ACD) == "Both Legs" && placeText(0x60B531C3) == "Body", "where it sits, in words");

    State s;
    start({kBack, kShirt}, {{kBack, true}, {kArm, true}});
    CHECK(state(me(), kBack, &s) && s.on && s.owned && s.equipped, "state: on, owned and marked worn");
    CHECK(state(me(), kArm, &s) && !s.on && s.owned && s.equipped, "state: a stray, marked worn and not on");
    g_blind = true;
    CHECK(!state(me(), kBack, &s) && !remove(me(), kBack, kYes).ok && on(kBack) && records(kBack, true) == 1, "a body that can't be read: nothing is changed");

    start({kBack, kArm, kShirt}, {{kBack, true}, {kBack, true}, {kArm, true}, {kShirt, true}});
    Done d = remove(me(), kBack, kYes);
    CHECK(d.ok && !on(kBack) && records(kBack, false) == 2, "removed: off the body, every record not worn, and still the player's");
    CHECK(on(kArm) && on(kShirt) && records(kArm, true) == 1 && records(kShirt, true) == 1, "and nothing else with it");
    CHECK(isOff(0, kBack) && !isOff(1, kBack) && told(g_netOff, kBack) && told(g_wardOff, kBack) && told(g_wayOff, kBack), "whoever puts a look back is told, for this lead only");
    CHECK(state(me(), kBack, &s) && !s.on && s.owned && !s.equipped, "its tile doesn't read applied any more");
    d = wear(me(), kBack, kYes);
    CHECK(d.ok && d.off.empty() && on(kBack) && records(kBack, true) >= 1 && !isOff(0, kBack) && listed(onNow(0), kBack), "and it goes on again");

    start({kArm, kShirt}, {});
    CHECK(remove(me(), kArm, kYes).ok && !on(kArm) && g_own.empty(), "one that isn't in the wardrobe comes off too");
    start({kShirt}, {{kShirt, true}});
    CHECK(!remove(me(), kShirt, kYes).ok && on(kShirt) && records(kShirt, true) == 1, "clothes are never taken off as a tattoo");
    start({kArm, kShirt}, {{kArm, true}});
    g_stuck.insert(kArm);
    CHECK(!remove(me(), kArm, kYes).ok && records(kArm, true) == 1 && !isOff(0, kArm) && g_wardOff.empty(), "it doesn't come off: the wardrobe and the lists stay as they were");
    start({kArm, kShirt}, {{kArm, true}});
    CHECK(!remove(me(), kArm, [] { return false; }).ok && on(kArm) && !g_equips, "someone else now: nothing is changed");
    g_lead = -1;
    CHECK(!remove(me(), kArm, kYes).ok && on(kArm), "not Jason or Lucia: nothing is changed");
    start({kArm, kShirt}, {{kArm, true}});
    g_noWardrobe = true;
    CHECK(!remove(me(), kArm, kYes).ok && on(kArm), "a wardrobe that can't be read: nothing is changed");
    start({kArm, kShirt}, {{kArm, true}});
    g_noEquip = true;
    d = remove(me(), kArm, kYes);
    CHECK(d.ok && !d.why.empty() && isOff(0, kArm), "off the body but still marked worn: said so");

    // one in place of another
    start({0x104, kArm, kGrill, kShirt}, {{0x104, true}, {kArm, true}, {kBack, false}, {kShirt, true}});
    d = wear(me(), kBack, kYes);
    CHECK(d.ok && on(kBack) && !on(0x104) && listed(d.off, 0x104) && d.off.size() == 1, "the whole back takes the upper back's place");
    CHECK(records(0x104, false) == 1 && records(kBack, true) == 1 && isOff(0, 0x104), "in the wardrobe too, and the other stays the player's");
    CHECK(on(kArm) && on(kGrill) && on(kShirt) && records(kArm, true) == 1 && records(kShirt, true) == 1, "what can be worn with it stays on");
    start({kArm, kShirt}, {{kArm, true}, {kArm2, false}});
    CHECK(wear(me(), kArm2, kYes).ok && on(kArm2) && !on(kArm) && records(kArm, false) == 1, "the same slot: one in place of the other");
    start({kArm, kShirt}, {{kArm, true}, {kArm2, false}});
    g_wont.insert(kArm2);
    d = wear(me(), kArm2, kYes);
    CHECK(!d.ok && on(kArm) && !on(kArm2) && records(kArm, true) == 1 && !isOff(0, kArm), "the new one doesn't go on: the old one is back, as it was");
    start({kArm, kShirt}, {{kArm, true}});
    CHECK(!wear(me(), kShirt, kYes).ok && on(kArm) && !g_equips && onNow(0).empty(), "clothes don't go on as a tattoo");
    start({kArm, kShirt}, {{kArm, true}});
    g_fullBody = true;
    CHECK(!wear(me(), kBack, kYes).ok && on(kArm) && !on(kBack), "no room for another piece: nothing is changed");

    // the game's own press did the work
    start({0x104, kBack, kArm}, {{0x104, true}, {kBack, true}, {kArm, true}, {kArm2, true}});
    d = makeRoom(me(), kBack, kYes);
    CHECK(d.ok && !on(0x104) && on(kBack) && on(kArm) && records(0x104, false) == 1, "after a purchase: what can't stay beside it comes off");
    CHECK(records(kArm2, true) == 1, "one marked worn elsewhere isn't its business");
    d = makeRoom(me(), kArm, kYes);
    CHECK(d.ok && records(kArm2, false) == 1 && listed(d.off, kArm2), "one only marked worn in its slot is unmarked: its tile read applied");
    start({kArm, kShirt}, {{kBack, true}});
    CHECK(!makeRoom(me(), kBack, kYes).ok && on(kArm) && onNow(0).empty(), "it isn't on: nothing is changed");
    start({kBack, 0x104}, {{kBack, true}, {0x104, true}});
    simConflicts = [](uint32_t, std::vector<uint32_t>*) { return false; };
    CHECK(makeRoom(me(), kBack, kYes).ok && on(0x104), "the game's table can't be read: only its own slot counts");

    // 2026-12-29, in game: a shoulder's and an upper arm's tattoo, which the game's table doesn't name with each other, but never wears together.
    // Each was put back when the other took it off, every 2 s until the menu closed.
    const uint32_t kShoulder = 0x33B35372, kUpper = 0x71E06A98, kWrist = 0xB107985E;
    g_slot[kShoulder] = util::joaat("tattooarmshoulderlt"), g_slot[kUpper] = util::joaat("tattooarmuprltout"), g_slot[kWrist] = util::joaat("tattoowristltinn");
    CHECK(g_slot[kShoulder] == 0x822A4D8C && g_slot[kUpper] == 0xB9339A05 && g_slot[kWrist] == 0xFC7D53D9, "the slots of that report");
    simConflicts = [](uint32_t, std::vector<uint32_t>*) { return true; };
    g_never = {{kShoulder, kUpper}};
    start({kShoulder, kWrist, kShirt}, {{kShoulder, true}, {kWrist, true}});
    CHECK(!clash(kShoulder, kUpper) && !clash(kShoulder, kWrist), "the table says nothing about them");
    g_wears = 0;
    d = giveBack(me(), kUpper, kYes);
    CHECK(!d.ok && listed(d.off, kUpper) && on(kShoulder) && !on(kUpper) && on(kWrist) && g_wears == 2, "put back, it takes the bought one off: the bought one is on again and stays");
    CHECK(records(kShoulder, true) == 1 && isOff(0, kUpper) && !isOff(0, kShoulder) && clash(kUpper, kShoulder), "marked worn, the other off for good, and the two are known from then on");
    start({kUpper, kWrist, kShirt}, {{kUpper, true}, {kWrist, true}, {kShoulder, false}});
    d = wear(me(), kShoulder, kYes);
    CHECK(d.ok && d.off.size() == 1 && listed(d.off, kUpper) && on(kShoulder) && !on(kUpper) && on(kWrist) && records(kUpper, false) == 1 && records(kUpper, true) == 0, "so the next time one takes the other's place at once, and only its");
    const uint32_t kNew = 0x105, kOld = 0x106;
    g_slot[kNew] = util::joaat("tattooribslt"), g_slot[kOld] = util::joaat("tattoohiplt");
    g_never = {{kNew, kOld}};
    start({kOld, kWrist, kShirt}, {{kOld, true}, {kWrist, true}, {kNew, false}});
    d = wear(me(), kNew, kYes);
    CHECK(d.ok && listed(d.off, kOld) && d.off.size() == 1 && on(kNew) && on(kWrist) && records(kOld, true) == 0 && isOff(0, kOld) && told(g_wardOff, kOld), "an owned one the game takes another one off for: replaced, not left marked worn");
    // the menu closes between the two halves of putting one back: the newer one isn't lost
    const uint32_t kNew2 = 0x10A, kOld2 = 0x10B;
    g_slot[kNew2] = util::joaat("tattooribslt"), g_slot[kOld2] = util::joaat("tattoohiplt");
    g_never = {{kNew2, kOld2}};
    start({kNew2, kShirt}, {{kNew2, true}});
    d = giveBack(me(), kOld2, [&] { return !on(kOld2); });
    CHECK(on(kNew2) && !on(kOld2) && !d.ok && listed(d.off, kOld2) && !listed(d.off, kNew2) && records(kNew2, true) == 1, "the menu closes in between: the newer one is still on");
    g_never.clear();
    // a purchase in the same moment: what the game took off for that isn't held against this one
    g_buys = 0x109;
    g_slot[0x109] = util::joaat("tattoobackfull");
    start({kBack, kShirt}, {{kBack, true}, {kWrist, false}});
    d = wear(me(), kWrist, kYes);
    CHECK(d.ok && d.off.empty() && on(kWrist) && on(0x109) && !on(kBack) && !clash(kWrist, kBack), "something bought meanwhile: nothing is learned from it");
    static int s_half = 0;  // the body read by half for a while
    s_half = 6;
    unsettled = [] { return s_half-- > 0; };
    start({kArm, kShirt}, {{kArm, true}, {kWrist, false}});
    d = wear(me(), kWrist, kYes);
    CHECK(d.ok && on(kWrist) && on(kArm) && d.off.empty() && s_half <= 0, "waits until what's on can be read whole");
    unsettled = nullptr;
    start({kWrist, kShirt}, {{kWrist, true}});
    d = giveBack(me(), kArm, kYes);
    CHECK(d.ok && on(kArm) && on(kWrist), "one the game lost is simply back");
    simAsked = [&](uint32_t i) { return i == 0x107 ? std::vector<uint32_t>{0x2E3FF261u} : std::vector<uint32_t>{}; };
    g_slot[0x107] = util::joaat("tattooarmshoulderlt"), g_slot[0x108] = util::joaat("tattooarmuprltout");
    simConflicts = [](uint32_t cat, std::vector<uint32_t>* out) { if (cat == 0x2E3FF261u) out->push_back(0xB9339A05u); return true; };
    CHECK(clash(0x107, 0x108) && clash(0x108, 0x107) && !clash(0x107, kWrist), "a shoulder's that counts as a sleeve isn't worn with the upper arm's");
    simAsked = nullptr;
    CHECK(samePart(g_slot[kShoulder], g_slot[kUpper]) && !samePart(g_slot[kShoulder], util::joaat("tattooarmuprrtout")) && !samePart(g_slot[kShoulder], g_slot[kBack]) &&
          samePart(g_slot[kBack], util::joaat("tattoobackupr")), "the same part of the body");

    // a look from Wear Their Look on: a change to the look, and what the lead has under it stays as it is
    start({kArm, kShirt}, {{0x104, true}, {kArm, true}, {kBack, false}});
    simConflicts = [](uint32_t cat, std::vector<uint32_t>* out) { if (cat == util::joaat("tattoobackfull")) out->push_back(util::joaat("tattoobackupr")); return true; };
    g_look = true;
    d = wear(me(), kBack, kYes);
    CHECK(d.ok && on(kBack) && records(0x104, true) == 1 && records(kBack, false) == 1 && !told(g_wayOff, 0x104) && !told(g_wardOff, 0x104),
          "a tattoo on the look they wear: their own under it stays theirs, and worn");
    start({0x104, kShirt}, {{0x104, true}, {kBack, false}});
    g_look = true;
    CHECK(wear(me(), kBack, kYes).ok && !on(0x104) && told(g_lookOff, 0x104) && !told(g_wayOff, 0x104) && !told(g_wardOff, 0x104) && records(0x104, true) == 1,
          "the look's own that made room is off the look only");
    g_look = false;

    // the list
    forget(0);
    for (uint32_t i = 1; i <= 200; ++i) tookOff(0, i);
    CHECK(isOff(0, 200) && isOff(0, 73) && !isOff(0, 72), "the list holds the last 128");
    putOnNow(0, 200);
    CHECK(!isOff(0, 200) && listed(onNow(0), 200), "put on again: off the one list, on the other");
    forget(0);
    CHECK(!isOff(0, 199) && onNow(0).empty(), "settled");
    std::printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
