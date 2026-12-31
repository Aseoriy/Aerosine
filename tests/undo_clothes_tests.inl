// undo_test.cpp: clothes (src/undo_clothes.inl) by themselves, then a long random run against a model.
using undo::Dress;
using closet::w;
static void newCloset() {
    using namespace undo;
    g_worn.clear(), g_slotOf.clear(), g_packOf.clear(), g_badPieces.clear(), g_ownUntil = g_dressing = 0, g_wornAt = 0;
}
static bool is(const Entity& e, const char* what, const std::string& items) {
    const std::string now = closet::wears(e);
    check(now == items, what, now + ", not " + items);
    return now == items;
}
static void wait(double seconds) { frames(int(seconds / 0.016) + 1); }
// What Kerosene reads of a lead to keep it: metaped::worn's list
static std::string kept(const Ped& p) {
    std::vector<metaped::Worn> all;
    closet::settle();
    for (const closet::Piece& x : closet::on(p)) { metaped::Worn y; y.item = x.item, y.cat = x.category, all.push_back(y); }
    undo::ownClothes(p, &all);
    std::set<uint32_t> items;
    for (const metaped::Worn& x : all) items.insert(x.item);
    std::string s;
    for (uint32_t i : items) s += (s.empty() ? "" : " ") + vfmt2("%.0f", double(i >> 8)) + "0" + vfmt2("%.0f", double(i & 15));
    return s;
}
static uint32_t slotNamed(const char* n) { return util::joaat(n); }
static bool allGone() { wait(1.2); return undo::g_worn.empty() && undo::g_list.empty() && !undo::g_busy; }

static void testWear() {
    using namespace closet;
    fresh();
    const Ped p = ped(1);
    check(undo::wear(A, p, kCap) == Dress::Ok && w.puts == 0, "asked for: nothing is waited for");
    is(p, "not yet", kOwnClothes);
    wait(1.5);
    is(p, "the cap is on instead of the hat", "102 201 301 401 501 601 602");
    const int calls = w.reads + w.puts + w.takes;
    for (int i = 0; i < 50; ++i) check(undo::wear(A, p, kCap) == Dress::Ok, "the same again");
    check(calls == w.reads + w.puts + w.takes && undo::count(A, Kind::Worn) == 1, "which does nothing");
    check(undo::wear(A, p, kCoat) == Dress::Ok && undo::takeOff(A, p, 0, slotNamed("pants")) == Dress::Ok, "a coat, and the pants off");
    wait(2);
    is(p, "all three", "102 202 401 501 601 602");
    check(undo::takeOff(A, p, kPants, 0) == Dress::Ok && undo::takeOff(A, p, 0, slotNamed("pants")) == Dress::Ok && undo::count(A, Kind::Worn) == 3, "off already: the same again");
    undo::ownWear(A, ped(2));
    check(undo::count(A, Kind::Worn) == 3, "another ped's: none");
    undo::stop(A, "a");
    check(g_logs.back().find("undone") != std::string::npos, "it's said");
    wait(2);
    is(p, "stopped: its own clothes", kOwnClothes);
    check(allGone() && !w.bad && !g.bad, "and nothing is left to do");
    const int reads = w.reads;
    wait(3);
    check(w.reads == reads, "nor looked at");

    // Put back the piece it came with, and one's own piece
    fresh();
    undo::takeOff(A, p, 0, slotNamed("hats")), wait(1);
    is(p, "no hat", "201 301 401 501 601 602");
    check(undo::wear(A, p, kHat) == Dress::Ok && undo::count(A, Kind::Worn) == 1, "its own hat, by the addon");
    wait(1.5);
    is(p, "back on", kOwnClothes);
    check(undo::wear(B, p, kJacket) == Dress::Ok && undo::count(B, Kind::Worn) == 0, "what it wears itself: nothing to do or undo");
    undo::ownWear(A, Ped{}), wait(1);
    is(p, "cleared", kOwnClothes);
    check(allGone(), "nothing left");
}
static void testWearRefused() {
    using namespace closet;
    fresh();
    const Ped p = ped(1);
    check(undo::wear(A, p, kNoBody) == Dress::None && undo::takeOff(A, p, kCap, 0) == Dress::None, "no such piece for this body, or not worn");
    check(undo::wear(A, p, 0x999) == Dress::Body && undo::wear(A, p, kHead) == Dress::Body && undo::takeOff(A, p, kHead, 0) == Dress::Body && undo::takeOff(A, p, 0, slotNamed("basetops")) == Dress::Body, "the body and the head stay");
    check(undo::wear(A, p, 0) == Dress::Refused && undo::takeOff(A, p, 0, 0) == Dress::Refused && undo::takeOff(A, p, kHat, slotNamed("hats")) == Dress::Refused, "one of the two");
    on(ped(2)).push_back({kStrange, in(kStrange)}), undo::wornSeen(ped(2));
    check(undo::wear(A, p, kStrange) == Dress::Fixed && undo::takeOff(A, ped(2), kStrange, 0) == Dress::Fixed, "a slot nobody knows");
    off(ped(2), kHat), on(ped(2)).push_back({kKeyless, in(kKeyless)});
    check(undo::takeOff(A, ped(2), 0, slotNamed("hats")) == Dress::Fixed && undo::wear(A, ped(2), kCap) == Dress::Fixed, "what couldn't be put back stays");
    off(ped(3), kTop);
    check(undo::takeOff(A, ped(3), kJacket, 0) == Dress::Fixed && undo::wear(A, ped(3), kCoat) == Dress::Ok && undo::takeOff(A, ped(3), kHat, 0) == Dress::Ok, "no body under the jacket: only another one");
    undo::stop(A, "a"), wait(2);

    fresh();
    check(undo::wear(A, p, kNeverLoads) == Dress::Ok, "one that never loads");
    wait(7);
    is(p, "the hat stays on meanwhile", kOwnClothes);
    wait(2);
    check(allGone() && logged("isn't put on: the game didn't load it") == 1 && undo::wear(A, p, kNeverLoads) == Dress::Refused, "dropped, and refused for a while");
    wait(10);
    check(undo::wear(A, p, kNeverLoads) == Dress::Ok, "not for ever");
    undo::stop(A, "a"), wait(1);

    fresh();
    undo::wear(A, p, kNeverShows), wait(4);
    is(p, "one that never shows", kOwnClothes);
    check(allGone() && logged("doesn't show") == 1, "dropped");

    fresh();
    g_off.insert(int(vhx::Feature::WornEquip));
    check(undo::wear(A, p, kCap) == Dress::Refused && undo::takeOff(A, p, kHat, 0) == Dress::Refused && !w.reads, "an old ViceHook");
    g_off.clear(), w.can = false;
    check(undo::wear(A, p, kCap) == Dress::Refused && undo::takeOff(A, p, kHat, 0) == Dress::Refused, "another version of the game");

    fresh();
    undo::Limit hit = undo::Limit::None;
    undo::setShare(undo::Pool::Worn, 2);
    undo::wear(A, p, kCap), undo::wear(A, p, kCoat);
    check(undo::wear(A, p, kWig, &hit) == Dress::Refused && hit == undo::Limit::Share && undo::wear(A, p, kBeret, &hit) != Dress::Ok, "its share");
    undo::stop(A, "a"), wait(2);
    is(p, "and back", kOwnClothes);
}
// 0.15.5 (#551): the game holds 64 pieces on one ped, and metaped::wearPiece refuses the next one
static void testWearFull() {
    using namespace closet;
    fresh();
    const Ped p = ped(1);
    w.most = 7;
    undo::wear(A, p, kCap), wait(2);
    is(p, "a full ped: the cap doesn't go on, and nothing comes off for it", kOwnClothes);
    check(undo::count(A, Kind::Worn) == 0, "and it isn't kept waiting");
    fresh();
    w.most = 7, w.dressing = true;  // a whole look is going on: how full they'll be isn't known yet
    undo::wear(A, p, kCap), wait(2);
    is(p, "a look going on: the cap waits", kOwnClothes);
    check(undo::count(A, Kind::Worn) == 1 && !w.puts, "and isn't refused");
    w.most = 8, w.dressing = false, wait(1.5);
    is(p, "and goes on after it", "102 201 301 401 501 601 602");
    fresh();
    w.most = 8;
    check(undo::wear(A, p, kCap) == Dress::Ok, "room for one more"), wait(1.5);
    is(p, "the cap goes on", "102 201 301 401 501 601 602");
    w.most = 7;  // full with the cap on
    undo::stop(A, "a"), wait(5);
    is(p, "stopped: the cap makes room for its own hat", kOwnClothes);
    check(allGone() && !w.bad && !g.bad, "and nothing is left to do");
}
static void testWearTwo() {
    using namespace closet;
    fresh();
    const Ped p = ped(1);
    undo::wear(A, p, kCap), wait(1.5), undo::wornSeen(p);
    undo::wear(B, p, kBeret), wait(1.5);
    is(p, "the last one wins", "103 201 301 401 501 601 602");
    check(undo::wear(A, p, kCap) == Dress::Ok && undo::onTop(B, undo::worn(p, slotNamed("hats"))), "the one below asks again: no fight");
    undo::stop(B, "b"), wait(1.5);
    is(p, "it goes: the one before", "102 201 301 401 501 601 602");
    undo::takeOff(C, p, 0, slotNamed("althats")), wait(1);
    is(p, "a third takes it off, by its copy's name", "201 301 401 501 601 602");
    undo::stop(A, "a"), wait(1);
    is(p, "one below goes: nothing happens", "201 301 401 501 601 602");
    undo::stop(C, "c"), wait(1.5);
    is(p, "all gone", kOwnClothes);
    check(allGone() && !w.bad, "nothing left");
}
static void testWearUnseen() {
    using namespace closet;
    fresh();
    const Ped p = ped(1);
    undo::wear(A, p, kCap), wait(1.5);
    check(undo::wear(A, p, kUnseen) == Dress::Ok && undo::count(A, Kind::Worn) == 2, "a piece nobody has seen: its slot isn't known yet");
    wait(2);
    is(p, "it took the cap's place", "104 201 301 401 501 601 602");
    check(undo::count(A, Kind::Worn) == 1 && undo::g_worn.size() == 1, "and there's one change now");
    undo::stop(A, "a"), wait(1.5);
    is(p, "back", kOwnClothes);
    check(allGone(), "nothing left");

    fresh();
    w.replaces = true;  // the game takes the old one off by itself
    check(undo::wear(A, p, kUnseenHead) == Dress::Ok, "it turns out to be a head");
    wait(3);
    is(p, "then the ped gets its own back", kOwnClothes);
    check(allGone() && logged("a part of the body") == 1, "and that's said", undo::report(A));
    check(undo::wear(A, p, kUnseenHead) == Dress::Body, "now it's known");

    fresh();
    check(undo::wear(A, game::me(), kUnseenHead) == Dress::None && undo::wear(A, game::me(), kUnseen) == Dress::None && undo::wear(A, game::me(), kCap) == Dress::Ok, "on the player only what's known");

    // Stopped at every moment on the way
    for (const uint32_t item : {kCap, kUnseen, kUnseenHead}) for (const bool replaces : {false, true}) for (int n = 0; n < 60; n += 3) {
        fresh();
        w.replaces = replaces;
        undo::wear(A, p, item), frames(n), undo::stop(A, "a"), wait(4);
        if (closet::wears(p) != kOwnClothes || !allGone() || w.bad) { check(false, "stopped after " + std::to_string(n) + " frames", closet::wears(p)); break; }
    }
    check(true, "stopped on the way");
}
static void testRedressed() {
    using namespace closet;
    fresh();
    const Ped p = ped(1);
    undo::wear(A, p, kCap), undo::wear(A, p, kCoat), wait(2);
    give(p, kBeret), wait(3);
    is(p, "the game gives it another hat: that stays", "103 202 301 401 501 601 602");
    check(undo::count(A, Kind::Worn) == 1, "and the change there is over");
    undo::stop(A, "a"), wait(2);
    is(p, "the rest goes back", "103 201 301 401 501 601 602");
    g.ped[1] = false;
    fresh();
    undo::wear(A, p, kCap), wait(1.5), g.ped[1] = false, wait(3);
    check(allGone() && !w.bad, "a ped that's gone is forgotten");
    g.ped[1] = true;

    fresh();
    undo::wear(A, p, kCap), wait(1.5);
    w.asked.clear(), w.never.insert(kHat), undo::stop(A, "a"), wait(10);
    is(p, "its own hat doesn't load: the cap goes all the same", "201 301 401 501 601 602");
    w.never.clear(), wait(40);
    is(p, "and the hat comes later", kOwnClothes);
    check(allGone(), "nothing left");
}
static void testLead() {
    using namespace closet;
    fresh();
    const Ped me = game::me();
    const auto capOn = [&](const char* what) { return is(me, what, "102 201 301 401 501 601 602"); };
    undo::wear(A, me, kCap);
    bool clean = true;
    for (int i = 0; i < 100; ++i) frame(), clean &= kept(me) == kOwnClothes;
    capOn("on the player");
    check(clean, "what Kerosene keeps of the look never has the cap, and always the hat");
    for (bool* sets : {&w.transformed, &w.look, &w.applying, &w.restoring, &w.bare, &w.writes, &w.open}) {
        *sets = true;
        check(undo::wear(A, me, kCoat) == Dress::Kerosene && undo::takeOff(A, me, kHat, 0) == Dress::Kerosene, "Kerosene's own comes first");
        for (int i = 0; i < 120; ++i) frame(), clean &= kept(me) == kOwnClothes;
        is(me, "and the cap is off meanwhile", kOwnClothes);
        check(undo::count(A, Kind::Worn) == 1 && undo::ownLook(), "but not forgotten");
        *sets = false, wait(2);
        capOn("then it's back");
    }
    check(clean, "clean all the way");
    check(undo::wear(A, ped(1), kCap) == Dress::Ok, "somebody else can be dressed any time");

    // The save: a job waits until it's off
    w.job = true;
    check(undo::ownClothesBack(), "before a save");
    is(me, "the player's own clothes are on", kOwnClothes);
    check(undo::wear(A, me, kCoat) == Dress::Kerosene, "and stay on for a moment");
    w.job = false, wait(2);
    is(me, "still", kOwnClothes);
    wait(3);
    capOn("then the cap comes back");
    w.asked.clear(), w.never.insert(kHat), w.job = true;
    check(!undo::ownClothesBack() && kept(me) == kOwnClothes, "their own hat doesn't come: then nothing may be saved");
    w.never.clear(), w.job = false, wait(45);
    capOn("it goes on");

    // The other lead's save is no reason
    w.leads.insert({ped(2).a, ped(2).b}), w.writes = true, w.writesFor = 1;
    check(undo::wear(A, me, kCap) == Dress::Ok && undo::wear(A, ped(2), kCap) == Dress::Kerosene, "Jason's save waits: Lucia can be dressed");
    w.lead = 1;
    check(undo::wear(A, me, kCap) == Dress::Kerosene && undo::wear(A, ped(2), kCap) == Dress::Ok, "and the other way round");
    w.lead = -1;
    check(undo::wear(A, me, kCap) == Dress::Kerosene, "nobody knows who: it waits");
    w.writes = false, w.lead = w.writesFor = 0, w.leads.clear(), undo::ownWear(A, ped(2)), wait(4);
    capOn("still");

    // The Wardrobe: for good
    w.busy = true, undo::playerDresses();
    check(undo::count(A, Kind::Worn) == 1 && g_posts.size() == 1, "the player changes clothes: the cap goes for good (the other ped's stays), and a job waits for that");
    check(undo::wear(A, me, kCap) == Dress::Kerosene, "nothing new meanwhile");
    w.job = true, g_posts[0](), w.job = false;
    is(me, "their own", kOwnClothes);
    closet::give(me, kCoat), w.busy = false, wait(6);
    is(me, "with the coat they picked", "101 202 301 401 501 601 602");
    check(undo::wear(A, me, kCap) == Dress::Ok, "afterwards an addon may again");
    wait(2), undo::stop(A, "a"), wait(2);
    is(me, "and what goes back is the look with that coat", "101 202 301 401 501 601 602");
    check(allGone() && !w.bad, "nothing left");
}
// An own piece that never loads again must not keep the player's save away for ever.
static void testLeadLacks() {
    using namespace closet;
    fresh();
    const Ped me = game::me();
    undo::wear(A, me, kCap), wait(2);
    w.asked.clear(), w.never.insert(kHat), w.job = true;
    check(!undo::ownClothesBack() && !undo::ownMissing(), "the hat could still come");
    w.job = false, undo::ownWear(A, me), wait(60);
    is(me, "it doesn't", "201 301 401 501 601 602");
    w.job = true;
    const double t = util::now();
    check(undo::ownClothesBack() && util::now() == t, "after some tries nothing waits for it");
    w.job = false;
    check(undo::ownMissing() && kept(me) == kOwnClothes, "but it isn't forgotten: what Kerosene keeps has it");
    wait(3.5), undo::wear(A, me, kCap), wait(5);
    is(me, "an addon again", "102 201 301 401 501 601 602");
    check(!undo::ownLook() && undo::ownMissing() && kept(me) == kOwnClothes, "its cap is never saved");
    w.transformed = true, frames(2);
    check(!undo::ownLook(), "nor while it comes off");
    wait(60), w.transformed = false;
    bool said = true;
    for (int i = 0; i < 200; ++i) {
        frame();
        if (has(me, kCap)) said &= !undo::ownLook();
    }
    check(said && has(me, kCap), "nor when it comes back by itself");
    undo::stop(A, "a"), wait(60);
    w.never.clear(), wait(35);
    is(me, "the hat loads again: it's back", kOwnClothes);
    for (const int how : {0, 1}) {  // an outfit without a hat from the Wardrobe, or a look of Wear Their Look
        fresh();
        undo::wear(A, me, kCap), wait(2);
        w.asked.clear(), w.never.insert(kHat), undo::stop(A, "a"), wait(60);
        if (how) w.look = true;
        else undo::playerDresses();
        wait(5);
        const std::string now = closet::wears(me);
        w.never.clear(), wait(60);
        check(closet::wears(me) == now && !has(me, kHat) && kept(me) == now, "the player chose clothes without the hat since: it stays off", closet::wears(me));
        check(!undo::ownMissing() && allGone(), "and it's forgotten");
        w.look = false;
    }
    fresh(), undo::wear(A, me, kCap), undo::stop(A, "a"), wait(5);
    check(!undo::ownMissing() && allGone() && !w.bad, "and nothing is left");

    fresh();
    undo::wear(A, me, kCap), wait(2);
    w.asked.clear(), w.never.insert(kHat), undo::stop(A, "a"), wait(60);
    give(me, kBeret);
    check(kept(me) == closet::wears(me), "the game gives them another hat meanwhile: that's theirs", kept(me));
    wait(35);
    check(!undo::ownMissing() && allGone(), "and the old one isn't wanted any more");

    fresh();
    undo::wear(A, me, kCap), wait(2);
    w.asked.clear(), w.kitless.insert(kHat), undo::stop(A, "a"), wait(4);
    is(me, "a hat from somebody else's kit: the kit is asked for first", kOwnClothes);
    check(allGone() && !w.bad, "nothing left");
}
// The leads can't be read, or it faults, just when Kerosene unloads
static void testWearReloadUnread() {
    using namespace closet;
    for (const uint32_t item : {kCap, kUnseen})  // a lead never wears one whose slot nobody knows
        for (const double after : {0.65, 2.})
            for (const bool faults : {false, true}) {
                const Ped p = item == kCap ? game::me() : ped(1);
                const std::string how = std::string(item == kCap ? "a cap" : "a piece nobody has seen") + (after < 1 ? " that's just put on" : "") + (faults ? ", a fault: " : ", can't be read: ");
                fresh(), undo::start();
                w.shows = 0.2;
                undo::wear(A, p, item), wait(after);
                check(w.puts == 1, how + "it's put on");
                if (faults) w.faultIn = 1; else w.unread = true;
                g_unloadHandler(), w.unread = false, w.faultIn = 0, g_time += 1;
                newKerosene(), undo::start();
                if (item == kCap) check(kept(p) == kOwnClothes, how + "what the next Kerosene keeps has nothing of the addon's", kept(p));
                wait(6);
                is(p, (how + "their own clothes are back").c_str(), kOwnClothes);
                check(allGone() && !w.bad, "nothing left");
            }
}
static void testWearReload() {
    using namespace closet;
    const Ped p = ped(1), me = game::me();
    for (const bool loaded : {true, false}) {
        fresh();
        undo::start();
        undo::wear(A, p, kCap), undo::takeOff(A, me, 0, slotNamed("hats")), undo::wear(A, me, kCoat), wait(2);
        if (loaded) w.asked[kHat] = w.asked[kJacket] = 0;
        g_unloadHandler();
        g_time += 1;
        is(p, loaded ? "unloaded: back at once" : "not in memory: at least the addon's is off", loaded ? kOwnClothes : "201 301 401 501 601 602");
        is(me, "the player", loaded ? kOwnClothes : "301 401 501 601 602");
        newKerosene(), undo::start(), wait(4);
        is(p, "the next Kerosene", kOwnClothes), is(me, "and the player", kOwnClothes);
        check(allGone() && !marked("KEROSENE_CLOTHES") && !w.bad, "nothing left");
    }
    for (const char* text : {"", "x", "1 2", "1 2 3|", "1 2 3|5,|", "1 2 3|5|6 7 00;", "1 2 3|,;", "1 2 3|5,|6 7 0102;", ";;;", "1 2 3||6 7 000000000000000000000000"}) {
        fresh();
        SetEnvironmentVariableA("KEROSENE_CLOTHES", text), undo::start(), wait(0.5);
        check(undo::g_worn.empty() && !marked("KEROSENE_CLOTHES"), std::string("a mark that makes no sense: ") + text);
    }
}
static void testWearFaults() {
    using namespace closet;
    bool right = true;
    for (int n = 1; n < 25 && right; ++n) {
        fresh();
        const Ped p = ped(1);
        w.faultIn = n;
        const bool fine = survives([&] { undo::wear(A, p, kCap); });
        if (fine) survives([&] { wait(1.5); });
        undo::stop(A, "a"), w.faultIn = 0, wait(6);
        right = closet::wears(p) == kOwnClothes && allGone();
        check(right, "a fault in call " + std::to_string(n), closet::wears(p));
    }
}

// Four addons, four peds and the player, everything in any order. The game must come to what the model says.
static void clothesRun(int steps, bool replaces, double shows) {
    using namespace closet;
    fresh();
    w.replaces = replaces;  // the game takes what's in the slot off by itself
    w.shows = shows;
    struct Layer { int who; uint32_t item; };
    const char* const kSlotNames[] = {"hats", "jackets", "pants", "hair"};
    const uint32_t kItems[] = {kCap, kBeret, kUnseen, kCoat, kWig, kHat, kJacket};
    std::map<std::pair<int, int>, std::vector<Layer>> model;
    std::map<std::pair<int, int>, uint32_t> own;
    static char cells[4000];
    int next = 0, wrong = 0, checked = 0, done[6] = {};
    Owner owner[4];
    for (Owner& o : owner) o = &cells[next++];
    const auto pedAt = [](int i) { return i == 4 ? game::me() : ped(i); };
    const auto slotOfItem = [](uint32_t item) { return int(item >> 8) - 1; };
    for (int p = 0; p < 5; ++p) own[{p, 0}] = kHat, own[{p, 1}] = kJacket, own[{p, 2}] = kPants, own[{p, 3}] = kHair;
    undo::setShare(undo::Pool::Worn, 128);
    // All are seen on somebody first
    for (uint32_t i : kItems) on(ped(0)).push_back({i, in(i)});
    undo::wornSeen(ped(0)), w.peds.clear();
    const auto expected = [&](int p, int s) {
        const auto& l = model[{p, s}];
        return l.empty() || (p == 4 && w.transformed) ? own[{p, s}] : l.back().item;
    };
    const auto cleanLead = [&] {
        std::set<uint32_t> want = {kHead, kTop, kLegs};
        for (int s = 0; s < 4; ++s) want.insert(own[{4, s}]);
        std::string text;
        char b[8];
        for (uint32_t i : want) snprintf(b, sizeof b, text.empty() ? "%X" : " %X", i), text += b;
        return kept(game::me()) == text;
    };
    for (int step = 0; step < steps && !wrong; ++step) {
        const int who = int(rnd(4)), p = int(rnd(5)), what = int(rnd(100));
        const bool busy = p == 4 && w.transformed;
        std::string did;
        if (what < 30) {
            const uint32_t item = kItems[rnd(uint32_t(std::size(kItems)))];
            const int s = slotOfItem(item);
            auto& l = model[{p, s}];
            did = "wear";
            // On its own piece with nothing changed there: nothing to do
            const Dress d = undo::wear(owner[who], pedAt(p), item);
            if (busy) { if (d != Dress::Kerosene) ++wrong; }
            else if (d != Dress::Ok) ++wrong;
            else if (undo::entryOf(owner[who], undo::worn(pedAt(p), slotNamed(kSlotNames[s]))) >= 0) {
                const auto at = std::find_if(l.begin(), l.end(), [who](const Layer& x) { return x.who == who; });
                if (at != l.end() && at->item == item) { /* the same again: its place stays */ }
                else { if (at != l.end()) l.erase(at); l.push_back({who, item}); }
            } else if (item != own[{p, s}]) ++wrong;
            ++done[0];
        } else if (what < 45) {
            const int s = int(rnd(3));
            auto& l = model[{p, s}];
            did = "take off";
            const Dress d = undo::takeOff(owner[who], pedAt(p), 0, slotNamed(kSlotNames[s]));
            if (busy ? d != Dress::Kerosene : d != Dress::Ok && d != Dress::None) ++wrong;
            if (d == Dress::Ok) {
                const auto at = std::find_if(l.begin(), l.end(), [who](const Layer& x) { return x.who == who; });
                if (at == l.end() || at->item) { if (at != l.end()) l.erase(at); l.push_back({who, 0}); }
            }
            ++done[1];
        } else if (what < 52) {
            did = "stop";
            undo::stop(owner[who], "random");
            for (auto& l : model) l.second.erase(std::remove_if(l.second.begin(), l.second.end(), [who](const Layer& x) { return x.who == who; }), l.second.end());
            if (next < int(sizeof cells)) owner[who] = &cells[next++];
            ++done[2];
        } else if (what < 55) {
            did = "clear";
            undo::ownWear(owner[who], pedAt(p));
            for (int s = 0; s < 4; ++s) { auto& l = model[{p, s}]; l.erase(std::remove_if(l.begin(), l.end(), [who](const Layer& x) { return x.who == who; }), l.end()); }
        } else if (what < 58) {
            did = "Kerosene's look", w.transformed = !w.transformed, ++done[3];
        } else if (what < 59) {
            did = "the player dresses";
            undo::playerDresses();
            for (int s = 0; s < 4; ++s) model[{4, s}].clear();
            for (int i = 0; i < 70; ++i) frame();
            ++done[4];
        } else {
            did = "time";
            for (int i = int(rnd(what < 75 ? 60 : 8)); i-- > 0;) { frame(); if (!cleanLead()) { ++wrong; break; } }
        }
        if (!cleanLead()) ++wrong, did += ": an addon's clothes in what's kept";
        if (step % 25 == 0 && !wrong) {  // everything comes to rest
            wait(9), ++checked;
            for (int i = 0; i < 5; ++i) for (int s = 0; s < 4; ++s) {
                const uint32_t want = expected(i, s);
                std::vector<uint32_t> is;
                for (const Piece& x : on(pedAt(i))) if (slotOfItem(x.item) == s) is.push_back(x.item);
                if (want ? is.size() != 1 || is[0] != want : !is.empty()) ++wrong, did += util::fmt(": ped %d %s: %d pieces, %X, not %X", i, kSlotNames[s], int(is.size()), is.empty() ? 0 : is[0], want);
            }
        }
        if (wrong) {
            printf("      step %d, %s\n", step, did.c_str());
            for (const undo::WornSlot& s : undo::g_worn) printf("      ped %d slot %s: read %d sure %d left %X item %X late %X tries %d, wanted by %d\n", int(s.a), metaped::name(s.sub).c_str(), s.read, s.sure, s.left, s.item, s.late, s.tries, undo::topOf(undo::keyOf(s)));
            for (size_t i = g_logs.size() > 8 ? g_logs.size() - 8 : 0; i < g_logs.size(); ++i) printf("      %s\n", g_logs[i].c_str());
        }
    }
    check(!wrong && !w.bad && !g.bad, "clothes, the random run: " + std::to_string(steps) + " steps");
    for (Owner o : owner) undo::stop(o, "end");
    w.transformed = false, wait(10);
    for (int i = 0; i < 5; ++i) is(pedAt(i), "at the end", kOwnClothes);
    check(allGone(), "and nothing is left");
    printf("clothes: %d put on, %d taken off, %d stops, %d looks of Kerosene's own, %d times the Wardrobe, compared %d times\n", done[0], done[1], done[2], done[3], done[4], checked);
}
static void testClothes() {
    testWear(), testWearRefused(), testWearFull(), testWearTwo(), testWearUnseen(), testRedressed(), testLead(), testLeadLacks(), testWearReload(), testWearReloadUnread(), testWearFaults();
    for (int i = 0; i < 4; ++i) clothesRun(15000, i & 1, i < 2 ? 0.03 : 0.15);
}
