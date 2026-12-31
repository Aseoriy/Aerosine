// Mod Shop setups (src/vehshop_setups.h, 0.15.5: #363): how the game takes one apart, and giving a car back what it had when
// one is switched or taken off. A pretend car follows the game's rules: two queues it goes through at its next update, no look
// at what else is queued for a slot, and what a part brought along leaves with it.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\vehshop_setups_test.cpp /Fe:build\vehshop_setups_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/vehshop_setups_test.cpp -o build/vehshop_setups_test
#include "../src/vehshop_setups.h"

#include <cstdio>
#include <cstdlib>
#include <set>
#include <unordered_map>

using namespace setups;

static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (ok) return;
    ++g_failed;
    if (g_failed <= 40) printf("FAILED: %s\n", what);
}

static std::unordered_map<uint32_t, Item> g_items;
static const Item* find(uint32_t h) {
    const auto it = g_items.find(h);
    return it == g_items.end() ? nullptr : &it->second;
}
static void part(uint32_t h, uint32_t slot, std::vector<std::pair<uint32_t, uint32_t>> related = {}) {
    g_items[h] = {slot, false, {}, std::move(related)};
}
static void setup(uint32_t h, uint32_t slot, std::vector<uint32_t> parts) { g_items[h] = {slot, true, std::move(parts), {}}; }
static bool same(const std::vector<Part>& a, const std::vector<Part>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (a[i].slot != b[i].slot || a[i].item != b[i].item) return false;
    return true;
}

// A car as the game keeps one: the fitted list and the two queues.
struct Game {
    std::vector<uint32_t> fitted, adding, leaving;
    static bool in(const std::vector<uint32_t>& v, uint32_t h) { return std::find(v.begin(), v.end(), h) != v.end(); }
    uint32_t fittedIn(uint32_t slot) const {
        for (uint32_t h : fitted) if (find(h)->slot == slot) return h;
        return 0;
    }
    void remove(uint32_t h) {
        if (!in(fitted, h) || in(leaving, h)) return;
        leaving.push_back(h);
        for (const auto& r : find(h)->related)
            if (r.first == kBrings || r.first == kBringsIfFree) remove(r.second);
    }
    void keep(uint32_t h) { leaving.erase(std::remove(leaving.begin(), leaving.end(), h), leaving.end()); }
    void add(uint32_t h, bool takeApart) {
        if (in(fitted, h)) return keep(h);
        if (in(adding, h)) return;
        if (takeApart) {
            for (const Part& p : apart(h, find, read().soon())) add(p.item, false);
            return;
        }
        if (const uint32_t cur = fittedIn(find(h)->slot)) remove(cur);
        adding.push_back(h);
    }
    Car read() const {
        Car c;
        for (uint32_t h : fitted)
            if (!c.fitted.emplace(find(h)->slot, h).second) c.behind.push_back({find(h)->slot, h});
        for (uint32_t h : adding) c.adding.push_back({find(h)->slot, h});
        c.leaving = leaving;
        return c;
    }
    bool update() {  // the game's next update; false: two parts in one slot
        for (uint32_t h : leaving) fitted.erase(std::remove(fitted.begin(), fitted.end(), h), fitted.end());
        fitted.insert(fitted.end(), adding.begin(), adding.end());
        adding.clear();
        leaving.clear();
        std::set<uint32_t> slots;
        for (uint32_t h : fitted) if (!slots.insert(find(h)->slot).second) return false;
        return true;
    }
};

// vehshop.cpp's way (askFor, startSetup, lookSetup), with a pretend car.
struct Shop {
    Game car;
    Layers layers;
    int doubles = 0, looks = 0;
    void apply(const Slots& want) {
        for (int round = 0; round < 3; ++round) {
            const Car c = car.read();
            for (uint32_t second : setups::doubles(want, c)) car.remove(second);
            const Slots todo = steps(want, c);
            if (todo.empty()) return;
            for (const auto& t : todo) {
                if (t.second) car.add(t.second, false);
                else car.remove(at(c.fitted, t.first));
            }
        }
    }
    // The setup on (0: off), as many looks as it takes (two at most in the mod); returns its plan.
    Plan pick(uint32_t slot, uint32_t item) { return run(plan(layers, slot, item, find, car.read().fitted), slot, item); }
    Plan run(const Plan& p, uint32_t slot, uint32_t item) {
        layers = p.layers;
        apply(p.back);
        if (!p.off) car.add(item, true);
        apply(p.want);
        doubles += car.update() ? 0 : 1;
        for (int look = 0; look < 2 && !wrong(p.want, car.read().fitted).empty(); ++look) {
            ++looks;
            apply(p.want);
            doubles += car.update() ? 0 : 1;
        }
        if (!p.off) note(&layers, slot, p.under, car.read().fitted);
        return p;
    }
    Slots on() const { return car.read().fitted; }
};

int main() {
    // ---- how one comes apart: the real Moderate Lift Kit and Full Donk Setup, shortened
    enum : uint32_t { SUSP = 1, TUNE, TIRES, TREAD, WALL, TRACK, PREP, BUILD, BODY, EXTRA, BAR, PAINT };
    part(10, SUSP); part(11, SUSP); part(12, SUSP);
    part(20, TUNE); part(21, TUNE); part(22, TUNE);
    part(30, TREAD); part(31, TREAD); part(32, TREAD);
    part(40, WALL); part(41, WALL); part(42, WALL);
    part(50, TRACK); part(51, TRACK);
    setup(60, TIRES, {31, 41});             // a set of tires
    setup(61, TIRES, {32, 42});
    setup(62, TIRES, {});                   // the plain choice of the slot
    setup(70, PREP, {11, 50, 21, 60});      // a lift kit: suspension, track, engine tune, its tires
    setup(71, PREP, {12, 22, 61});          // a donk setup: no track
    setup(80, BUILD, {70, 90});             // a whole build: the lift kit and a bumper
    part(90, BODY, {{kBrings, 100}});       // a bumper that brings its bracket
    part(91, BODY);
    part(92, BODY, {{kLeavesOut, BAR}});    // a bumper no bull bar goes with
    part(93, BODY, {{kBringsIfFree, 100}});
    part(100, EXTRA); part(101, EXTRA);
    part(110, BAR); part(120, PAINT); part(121, PAINT);

    check(same(apart(70, find, {}), {{WALL, 41}, {TREAD, 31}, {TUNE, 21}, {TRACK, 50}, {SUSP, 11}}),
          "a lift kit's parts, last first");
    check(same(apart(80, find, {}), {{EXTRA, 100}, {BODY, 90}, {WALL, 41}, {TREAD, 31}, {TUNE, 21}, {TRACK, 50}, {SUSP, 11}}),
          "a build: a setup inside a setup, a bracket before its bumper");
    check(same(apart(90, find, {}), {{EXTRA, 100}, {BODY, 90}}), "a part with its companion");
    setup(81, BUILD, {110, 92});
    check(same(apart(81, find, {}), {{BODY, 92}}), "a slot a part leaves out stays out, whatever the order");
    setup(82, BUILD, {92, 110});
    check(same(apart(82, find, {}), {{BODY, 92}}), "the same the other way round");
    setup(83, BUILD, {120, 121});
    check(same(apart(83, find, {}), {{PAINT, 121}}), "two parts for one slot: the last listed goes on");
    setup(84, BUILD, {101, 90});
    check(same(apart(84, find, {}), {{EXTRA, 100}, {BODY, 90}}), "a companion takes its slot before the setup's own part");
    bool depends = false;
    check(same(apart(93, find, {}, &depends), {{EXTRA, 100}, {BODY, 93}}) && depends, "a companion goes in a free slot");
    check(same(apart(93, find, {{EXTRA, 101}}, &depends), {{BODY, 93}}) && depends, "not over another part");
    check(same(apart(93, find, {{EXTRA, 100}}), {{EXTRA, 100}, {BODY, 93}}), "already there: still one of its parts");
    apart(70, find, {}, &depends);
    check(!depends, "a lift kit's parts are the same on every car");
    setup(85, BUILD, {999, 11});
    check(same(apart(85, find, {}), {{SUSP, 11}}), "a part the game has no data for is passed over");
    check(apart(62, find, {}).empty() && !allOn(apart(62, find, {}), {}), "a setup without parts is never on");
    setup(87, BUILD, {88});
    setup(88, BUILD, {87});
    check(apart(87, find, {}).empty(), "setups inside each other end");
    part(130, PAINT, {{kBrings, 131}});
    part(131, WALL, {{kBrings, 130}});
    check(!apart(130, find, {}).empty(), "parts that bring each other end");

    // ---- on, switched, off
    auto own = [] { Shop s; s.car.fitted = {10, 20, 30, 40, 51, 91, 101, 110, 120}; return s; };
    const Slots was = own().on();
    {
        Shop s = own();
        const Plan p = s.pick(PREP, 70);
        check(allOn(p.parts, s.on()) && countOn(p.parts, s.on()) == 5, "the lift kit's five parts are on");
        check(at(s.on(), PREP) == 0, "its own slot stays empty");
        check(s.looks == 0, "in one go");
        const Plan off = s.pick(PREP, 0);
        check(off.off && off.parts.size() == 5 && s.on() == was && s.layers.empty(), "off again: the car as it was");
        check(s.pick(PREP, 0).parts.empty() && s.on() == was, "nothing more to take off");
    }
    {   // switched: the first one's track width goes back, the second one is on top of the car's own parts
        Shop s = own();
        s.pick(PREP, 70);
        const Plan p = s.pick(PREP, 71);
        check(allOn(p.parts, s.on()), "the second setup is on");
        check(at(s.on(), TRACK) == 51 && p.back.size() == 1, "the first one's leftover went back");
        s.pick(PREP, 0);
        check(s.on() == was, "off: the car's own parts, not the first setup's");
    }
    {   // tires picked on top of the lift kit, then the lift kit off: the tires stay, and off they give the car's own back
        Shop s = own();
        s.pick(PREP, 70);
        s.pick(TIRES, 61);
        s.pick(PREP, 0);
        check(at(s.on(), TREAD) == 32 && at(s.on(), SUSP) == 10, "tires on top stay");
        s.pick(TIRES, 0);
        check(s.on() == was, "and off they give the car's own back");
    }
    {   // tires off first: the lift kit's come back; the slot's plain choice does the same as taking them off
        Shop s = own();
        const Plan p = s.pick(PREP, 70);
        s.pick(TIRES, 61);
        const Plan plain = s.pick(TIRES, 62);
        check(plain.off && allOn(p.parts, s.on()), "the plain choice of the slot: the lift kit is whole again");
    }
    {   // a part picked by hand afterwards stays when the setup comes off
        Shop s = own();
        s.pick(PREP, 70);
        s.car.add(12, true); s.car.update();
        s.pick(PREP, 0);
        check(at(s.on(), SUSP) == 12 && at(s.on(), TUNE) == 20, "a part picked since stays");
    }
    {   // a build brings a bracket; off, the car's own extra comes back
        Shop s = own();
        const Plan p = s.pick(BUILD, 80);
        check(allOn(p.parts, s.on()), "the build is on with its bracket");
        s.pick(BUILD, 0);
        check(s.on() == was, "off: bumper and extra as they were");
    }
    {   // the replaced part takes its companion along: noticed, and given back with the rest
        Shop s; s.car.fitted = {90, 100, 10};
        const Slots before = s.on();
        setup(140, BUILD, {91});
        s.pick(BUILD, 140);
        check(at(s.on(), EXTRA) == 0, "the game takes the bracket off with its bumper");
        s.pick(BUILD, 0);
        check(s.on() == before, "both come back");
    }
    {   // a part the setup wants that leaves with the one it replaces: kept
        Shop s; s.car.fitted = {90, 100};
        setup(141, BUILD, {91, 100});
        const Plan p = s.pick(BUILD, 141);
        check(allOn(p.parts, s.on()), "a wanted part doesn't leave with its old bumper");
    }
    {   // a truck bed with its lamp: another build, then a second one, and the lamp doesn't come back without the truck bed
        Shop s; s.car.fitted = {90, 100, 10};
        const Slots before = s.on();
        setup(142, BUILD, {91, 11});
        setup(143, BUILD, {92, 12});
        s.pick(BUILD, 142);
        s.pick(BUILD, 143);
        check(at(s.on(), EXTRA) == 0 && at(s.on(), BODY) == 92, "switched: no lamp without its truck bed");
        s.pick(BUILD, 0);
        check(s.on() == before, "off: both are there again");
        s.pick(BUILD, 142);
        s.car.add(92, true); s.car.update();  // another truck bed by hand
        s.pick(BUILD, 0);
        check(at(s.on(), EXTRA) == 0 && at(s.on(), BODY) == 92 && at(s.on(), SUSP) == 10,
              "nor when the truck bed was changed by hand");
    }
    {   // a part the car had by itself that the first setup lists too: it doesn't leave with the first one
        Shop s; s.car.fitted = {91, 100, 10};
        setup(144, BUILD, {90});       // brings the bracket the car has already
        setup(145, BUILD, {92});
        s.pick(BUILD, 144);
        s.pick(BUILD, 145);
        check(at(s.on(), EXTRA) == 100 && at(s.on(), BODY) == 92, "the car's own bracket stays when the setups change");
    }
    {   // the same setup twice
        Shop s = own();
        s.pick(PREP, 70);
        s.pick(PREP, 70);
        check(s.layers.size() == 1 && allOn(apart(70, find, s.on()), s.on()), "picked twice: on once");
        s.pick(PREP, 0);
        check(s.on() == was, "and off in one go");
    }
    {   // Back to Stock with a setup, tires on top and a part of a slot that was empty
        Shop s = own();
        s.car.fitted.erase(s.car.fitted.begin());  // no suspension part at first
        const Slots first = s.on();
        s.pick(PREP, 70);
        s.pick(TIRES, 61);
        Slots stock = first;
        stock[SUSP] = 0;
        const Plan p = s.run(restore(stock, s.on()), 0, 0);
        check(s.on() == first && s.layers.empty() && countOn(p.parts, s.on()) == int(p.parts.size()),
              "Back to Stock: everything as it was");
    }
    {   // what's queued already isn't asked for twice, and a slot with another part waiting is left for the next look
        Car c;
        c.fitted = {{SUSP, 10}, {TUNE, 20}};
        c.adding = {{SUSP, 11}};
        c.leaving = {10};
        check(at(c.soon(), SUSP) == 11 && at(c.soon(), TUNE) == 20 && !c.idle(), "the car as it soon is");
        check(steps({{SUSP, 11}, {TUNE, 21}}, c) == Slots{{TUNE, 21}}, "only what's missing");
        check(steps({{SUSP, 12}, {TUNE, 0}}, c) == Slots{{TUNE, 0}}, "never two parts for one slot");
    }
    {   // two parts in one slot (two adds within one update): Back to Stock leaves the car's own
        Shop s = own();
        s.car.fitted.insert(s.car.fitted.end(), {11, 32, 31});
        s.run(restore(was, s.on()), 0, 0);
        check(s.car.fitted.size() == was.size() && s.on() == was, "two parts in a slot: the ones behind the car's own come off");
        s = own();
        s.car.fitted.insert(s.car.fitted.begin(), {11, 32});
        s.run(restore(was, s.on()), 0, 0);
        check(s.car.fitted.size() == was.size() && s.on() == was, "or the ones in front of it");
    }

    // ---- random cars and setups: whatever the order, taking everything off gives the car its own parts
    srand(363);
    int cars = 0, doubles = 0, looks = 0, picks = 0, switches = 0, asOne = 0;
    for (int round = 0; round < 3000; ++round) {
        g_items.clear();
        const uint32_t slots = 4 + uint32_t(rand()) % 8;
        std::vector<uint32_t> parts, sets;
        uint32_t next = 100;
        for (uint32_t s = 1; s <= slots; ++s)
            for (int k = 0; k < 3; ++k) part(next, s), parts.push_back(next++);
        for (uint32_t h : parts)  // some bring another slot's part
            if (rand() % 5 == 0) {
                const uint32_t o = parts[size_t(rand()) % parts.size()];
                if (o > h && g_items[o].slot != g_items[h].slot) g_items[h].related.push_back({rand() % 2 ? kBrings : kBringsIfFree, o});
            }
        for (uint32_t k = 0; k < 8; ++k) {
            std::vector<uint32_t> in;
            for (int n = rand() % 6; n-- > 0;) {
                const std::vector<uint32_t>& from = !sets.empty() && rand() % 4 == 0 ? sets : parts;
                in.push_back(from[size_t(rand()) % from.size()]);
            }
            setup(next, 1000 + k % 3, in);
            sets.push_back(next++);
        }
        Shop s;
        for (uint32_t x = 1; x <= slots; ++x)
            if (rand() % 4) s.car.fitted.push_back(parts[(x - 1) * 3 + uint32_t(rand()) % 3]);
        const Slots start = s.on();
        bool good = true;
        for (int step = 0; step < 6; ++step, ++picks) {
            const uint32_t h = sets[size_t(rand()) % sets.size()];
            const Plan p = s.pick(find(h)->slot, h);
            if (!wrong(p.want, s.on()).empty()) good = false;
        }
        check(good, "every setup picked is on, all of it");
        while (!s.layers.empty()) s.pick(s.layers[size_t(rand()) % s.layers.size()].slot, 0);
        check(s.on() == start, "all off in any order: the car's own parts");
        // one after the other in the same slot: the car is as if only the last had been picked
        for (int t = 0; t < 4; ++t) {
            std::vector<uint32_t> same;
            for (uint32_t h : sets) if (find(h)->slot == 1000 + uint32_t(t) % 3) same.push_back(h);
            Shop a, b;
            a.car.fitted = b.car.fitted = s.car.fitted;
            uint32_t last = 0;
            for (int k = 0; k < 3; ++k) a.pick(1000 + uint32_t(t) % 3, last = same[size_t(rand()) % same.size()]);
            b.pick(1000 + uint32_t(t) % 3, last);
            ++switches;
            asOne += a.on() == b.on() ? 1 : 0;
            doubles += a.doubles + b.doubles;
        }
        doubles += s.doubles;
        looks += s.looks;
        ++cars;
    }
    check(doubles == 0, "never two parts in one slot");
    check(asOne == switches, "switched: the car is as if only the last had been picked");
    printf("vehshop_setups_test: %d passed, %d failed (%d random cars, %d picks, %d second looks)\n", g_checks - g_failed, g_failed,
           cars, picks, looks);
    return g_failed ? 1 : 0;
}
