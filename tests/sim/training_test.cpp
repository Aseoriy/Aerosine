#include "kerosene.h"
#include "training_data.h"
#include <cassert>
#include <cstdio>
#include <cstring>

namespace training {
void setTestArena(void *, size_t, uintptr_t);
size_t testScannedBytes();
}
void simTap(int vk);
void simType(const char *);
extern "C" {  // sim.cpp's character attributes (defined in its C-linkage block)
int simCharAttr(uint32_t id, int which);
void simSetCharAttr(uint32_t id, int which, int v);
int simPedAttr(int which);
}

void trainingTest(int phase, void (*frames)(int)) {
    simTap(ui::hotkey(ui::Hotkey::Menu));
    frames(10);
    // A runtime map, two scoped owners and their separate physique objects.
    struct Fixture {
        uint64_t header[5], entries[3][3], owners[3][16];
        uint32_t prefix[2], records[96];
        uint64_t mealList[3], array[8];  // Jason's event list, for Never Hungry
        uint64_t eventList[3], events[5 + 2];  // Lucia's event list: {.., array, count}, {.., capacity, .., events from +0x28}
    };
    static Fixture f{};
    auto *records = f.records;
    constexpr uintptr_t type = 0x327AC8;
    f.header[0] = type;
    f.header[1] = (uint64_t(3) << 32) | 3;
    f.header[2] = 24;
    auto bind = [&](int slot, int who) {
        f.entries[slot][1] = training::characters[who];
        f.entries[slot][2] = reinterpret_cast<uintptr_t>(f.owners[slot]);
        f.owners[slot][1] = uint64_t(training::characters[who]) << 32;
        f.owners[slot][2] = (uint64_t(who ? 0xb3634b85u : 0x25350e5cu) << 32) | unsigned(who);
        f.owners[slot][10] = reinterpret_cast<uintptr_t>(records + slot * 32) - sizeof(uintptr_t);
    };
    auto restart = [&] { training::setTestArena(&f, sizeof(f), type); };

    for (int who = 0; who < 2; ++who) {
        auto r = records + 32 * who;
        r[0] = training::characters[who];
        r[1] = 5;
        r[2] = 1;
        r[5] = 1;
        r[6] = 17;
        r[7] = 2;
        r[8] = 2;
        r[9] = 31;
        r[10] = 1;
        r[11] = 1;
        r[12] = 64;
        r[13] = 0;
    }
    training::Value v;
    for (int who = 0; who < 2; ++who) {
        std::memset(f.entries, 0, sizeof(f.entries));
        bind(who, who);
        restart();
        assert(training::ready(1, 3) == (1u << who));
        assert(training::read(who, training::Cardio, v) && v.level == 2);
        assert(!training::write(1 - who, training::Focus, {3, 0, 0}));
        assert(training::write(who, training::Focus, {1, 22, 0}));
        assert(records[who * 32 + 12] == 22 && records[who * 32 + 13] == 0);
        auto *r = records + who * 32;
        // A previous trainer build could store Lucia's nonexistent types 17..19.
        // Reapplying her top strength grade repairs them and preserves her weight.
        for (int weight = 0; weight < 4; ++weight) {
            r[2] = weight;
            r[5] = training::highest(who, training::Strength);
            r[1] = r[5] * 4 + weight;
            assert(training::write(who, training::Strength, {int(r[5]), 17, 2}));
            assert(r[1] == (who == 1 ? 16u : 12u + weight));
            assert(r[2] == unsigned(weight) && r[6] == 17 && r[7] == 2);
            assert(training::write(who, training::Strength, {2, 17, 2}));
            assert(r[1] == 8u + weight && r[2] == unsigned(weight));
        }
        r[2] = 1;
        assert(training::write(who, training::Strength, {1, 17, 2}));
        f.entries[who][2] = 0;
        assert(!training::write(who, training::Focus, {3, 0, 0}));
    }
    bind(0, 0);
    bind(1, 1);
    // A second plausible owner pointing to different data disables only its character.
    bind(2, 1);
    std::memcpy(records + 64, records + 32, 56);
    restart();
    assert(training::ready(1, 3) == 1 && !training::read(1, training::Strength, v));
    f.entries[2][1] = 0;
    restart();
    // Update Body Now: the redress event (kind 6) goes on her physique's list once, after what's there; a full list is left.
    assert(training::ready(1, 3) == 3 && training::queueRedress(1) == training::Redress::Failed);  // no list
    const uintptr_t eventList = reinterpret_cast<uintptr_t>(f.eventList);
    std::memcpy(records + 32 + 26, &eventList, sizeof(eventList));  // physique +0x70
    f.eventList[1] = reinterpret_cast<uintptr_t>(f.events);
    f.events[1] = 2;
    f.eventList[2] = 1;
    f.events[5] = uint64_t(3) << 32 | 9;
    assert(training::queueRedress(1) == training::Redress::Queued && training::redressState(1) == 1);
    assert(f.eventList[2] == 2 && f.events[5] == (uint64_t(3) << 32 | 9) && f.events[6] == uint64_t(6) << 32);
    assert(training::queueRedress(1) == training::Redress::Queued && f.eventList[2] == 2);
    f.eventList[2] = 0;  // the game handled them
    assert(training::redressState(1) == 0 && training::redressState(0) == -1);
    f.events[6] = uint64_t(3) << 32;
    f.eventList[2] = 2;
    assert(training::queueRedress(1) == training::Redress::Failed && f.eventList[2] == 2);
    f.eventList[2] = 0;
    restart();
    auto row = [](int page, const char *label) {
        const auto &items = ui::get(page).items;
        for (size_t i = 0; i < items.size(); ++i)
            if (items[i].key == label)
                return int(i);
        return -1;
    };
    auto child = [&](int page, const char *label) {
        int i = row(page, label);
        assert(i >= 0);
        int p = ui::get(page).items[i].target;
        ui::push(p);
        return p;
    };
    const int player = child(0, "Player");
    if (phase == 1) {
        // Jason is active. His meal is overdue and a weight gain is pending.
        const Fixture before = f;
        constexpr uint64_t now = 200000, last = now - 28 * 3600;
        f.owners[0][12] = now;
        f.owners[0][15] = (last << 32) | 10000; // cached meal and sleep times
        const auto list = reinterpret_cast<uintptr_t>(f.mealList);
        std::memcpy(records + 26, &list, sizeof(list));
        f.mealList[0] = 1;
        f.mealList[1] = reinterpret_cast<uintptr_t>(f.array);
        f.mealList[2] = 3;
        f.array[0] = 1;
        f.array[1] = 3;
        f.array[2] = 8;
        f.array[5] = (uint64_t(8) << 32) | 10000;
        f.array[6] = (uint64_t(9) << 32) | last;
        f.array[7] = (uint64_t(2) << 32) | 12345;
        records[3] = 1;
        const float surplus = 16.f, deficit = -10.f;
        std::memcpy(records + 4, &surplus, sizeof(surplus));
        const int health = row(player, "Health & Abilities");
        assert(health >= 0);
        const int page = ui::get(player).items[health].target, i = row(page, "Never Hungry");
        assert(i >= 0);
        bool *enabled = ui::get(page).items[i].b;
        assert(enabled && !*enabled);
        auto unchanged = [&] {
            const Fixture saved = f;
            frames(90);
            assert(std::memcmp(&f, &saved, sizeof(f)) == 0);
        };
        unchanged();
        *enabled = true;
        f.array[7] = f.array[6]; // ambiguous meal
        unchanged();
        f.array[7] = (uint64_t(2) << 32) | 12345;
        f.owners[0][11] = 1; // simulation suspended
        unchanged();
        f.owners[0][11] = 0;
        Fixture expected = f;
        expected.records[3] = expected.records[4] = 0;
        expected.array[6] = (uint64_t(9) << 32) | now;
        frames(90);
        assert(std::memcmp(&f, &expected, sizeof(f)) == 0);
        f.owners[0][15] = (now << 32) | 10000; // the game has consumed the refreshed time
        records[3] = uint32_t(-1);
        std::memcpy(records + 4, &deficit, sizeof(deficit));
        unchanged();
        *enabled = false;
        records[3] = 1;
        unchanged();
        f = before;
        trainingMenu::reset();
        restart();
    }
    const int story = child(player, "Jason & Lucia");
    assert(row(story, "Training Levels") == row(story, "Criminal Profile") + 1 &&
           row(story, "Relationship") == row(story, "Training Levels") + 1);
    const int root = child(story, "Training Levels"), page = child(root, "Lucia");
    frames(90);
    // The full menu is available on the first scan with both timestamps still at zero.
    assert(row(page, "Focus Level") >= 0 && row(page, "Focus Workouts") == -1);
    auto item = [&](const char *label) {
        const int i = row(page, label);
        assert(i >= 0);
        return ui::get(page).items[i];
    };
    auto set = [&](const char *label, int value) {
        auto it = item(label);
        *it.i = value;
        it.fn();
    };
    auto flip = [&](const char *label) {
        auto it = item(label);
        *it.b = !*it.b;
        it.fn();
    };
    auto *lucia = records + 32;
    // Character attributes: max health 30, max stamina 31 (the simulator's ids for Jason and Lucia).
    constexpr uint32_t ids[] = {0x257E5BACu, 0x2FE5AF54u};
    auto attr = [&](int who, int which) { return simCharAttr(ids[who], which); };
    auto value = [&](int p, const char *label) {
        const int i = row(p, label);
        assert(i >= 0 && ui::get(p).items[i].value);
        return ui::get(p).items[i].value();
    };
    // Health & Fitness rows on both pages, whatever the record says.
    assert(row(page, "Max Health") >= 0 && row(page, "Max Stamina") >= 0 && row(page, "Muscle / Weight") >= 0);
    if (phase == 1) {
        assert(item("Strength Level").imax == 5 && item("Focus Level").imax == 4);
        flip("Lock Current Cardio"); // capture 3/4 with 31 points and one unit (not the maximum)
        lucia[8] = 0;
        lucia[9] = 2;
        lucia[10] = 3;
        frames(100);
        assert(lucia[8] == 2 && lucia[9] == 31 && lucia[10] == 1);
        // The game takes a locked level with its reward, the maximum and the stamina under it: the lock gives back both, and
        // again and again leaves nothing behind (#617). She isn't played: the ped, which is Jason's, is left alone.
        simSetCharAttr(ids[1], 31, 95);
        simSetCharAttr(ids[1], 1, 95);
        const int pedMax = simPedAttr(31), pedUnder = simPedAttr(1);
        for (int round = 0; round < 6; ++round) {
            lucia[8] = 1;
            lucia[9] = lucia[10] = 0;
            simSetCharAttr(ids[1], 31, 85);
            simSetCharAttr(ids[1], 1, 85);
            frames(100);
            assert(lucia[8] == 2 && lucia[9] == 31 && attr(1, 31) == 95 && attr(1, 1) == 95);
        }
        assert(simPedAttr(31) == pedMax && simPedAttr(1) == pedUnder);
        // The lock is there before the game's own reward: both land in the end.
        lucia[8] = 1;
        frames(100);
        assert(lucia[8] == 2 && attr(1, 31) == 105 && attr(1, 1) == 105);
        simSetCharAttr(ids[1], 31, 95);
        simSetCharAttr(ids[1], 1, 95);
        const int stamina = attr(1, 31), health = attr(1, 30);
        simSetCharAttr(ids[1], 0, health - 40);
        set("Cardio Level", 2);
        assert(attr(1, 1) == 85 && attr(1, 0) == health - 40);
        assert(lucia[8] == 1 && lucia[9] == 0 && lucia[10] == 0);
        assert(attr(1, 31) == stamina - 10 && attr(1, 30) == health);  // one cardio level down: its reward goes
        set("Cardio Workouts", 2);
        assert(attr(1, 31) == stamina - 10);                           // workouts alone: no reward
        set("Strength Level", 5);
        assert(lucia[5] == 4 && lucia[1] == 16 && lucia[2] == 1 && lucia[6] == 0 && lucia[7] == 0);
        // 2 -> 5: two regular levels (+20); her special fifth adds nothing. Muscle 100 for the special body.
        assert(attr(1, 30) == health + 20 && attr(1, 29) == 100);
        assert(attr(1, 0) == health - 20);  // 40 were missing, 40 still are
        // Weight Tier: shows the record's tier; a new one keeps her special body type 16 and sets weight 14.
        assert(*item("Weight Tier").i == 2 && item("Weight Tier").imax == 4);
        set("Weight Tier", 3);
        assert(lucia[2] == 2 && lucia[1] == 16 && lucia[5] == 4 && attr(1, 14) == 80);
        lucia[2] = 0;  // the game moves it: the row follows
        frames(60);
        assert(*item("Weight Tier").i == 1);
        // Lock Current Weight: holds tier 1 (index 0) when the game moves it, body type kept with it.
        flip("Lock Current Weight");
        lucia[2] = 2;
        frames(100);
        assert(lucia[2] == 0 && lucia[1] == 16 && *item("Weight Tier").i == 1);
        frames(40);  // the readout is read at most twice a second
        assert(value(page, "Max Health") == std::to_string(health + 20));
        assert(value(page, "Max Stamina") == std::to_string(stamina - 10));
        set("Focus Level", 4);
        assert(lucia[11] == 3 && lucia[12] == 0 && lucia[13] == 0);
        auto points = item("Focus Points");
        points.fn();
        assert(ui::textInputActive());
        simTap(VK_BACK);
        simType("bad");
        simTap(VK_RETURN);
        frames(3);
        assert(lucia[12] == 0 && lucia[13] == 0);
        points = item("Focus Points");
        points.fn();
        simTap(VK_BACK);
        simType("87");
        simTap(VK_RETURN);
        frames(3);
        assert(lucia[12] == 87 && lucia[13] == 0);
        flip("Lock Current Focus");
        lucia[11] = 1;
        lucia[12] = 8;
        frames(100);
        assert(lucia[11] == 3 && lucia[12] == 87 && lucia[13] == 0);
        assert(!*item("Lock Current Strength").b && records[5] == 1 && records[8] == 2 && records[11] == 1);
        ui::pop();
        const int jpage = child(root, "Jason");
        auto j = ui::get(jpage).items[row(jpage, "Strength Level")];
        assert(j.imax == 4);
        const int jHealth = attr(0, 30), jStamina = attr(0, 31);
        // His character has 30 health missing and his ped, which has numbers of its own, 50; 80 stamina on the ped only.
        const Ped jPed = game::me();
        simSetCharAttr(ids[0], 0, jHealth - 30);
        simSetCharAttr(ids[0], 1, jStamina);
        ATTRIBUTE::SET_ATTRIBUTE_BASE_RANK(jPed, 30, jHealth);
        ATTRIBUTE::SET_ATTRIBUTE_BASE_RANK(jPed, 0, jHealth - 50);
        ATTRIBUTE::SET_ATTRIBUTE_BASE_RANK(jPed, 31, jStamina);
        ATTRIBUTE::SET_ATTRIBUTE_BASE_RANK(jPed, 1, jStamina - 80);
        *j.i = 3;
        j.fn();
        assert(records[5] == 2 && lucia[5] == 4);
        // Jason is the one being played: his ped gets the same ranks as his character.
        assert(attr(0, 30) == jHealth + 10 && simPedAttr(30) == jHealth + 10 && attr(0, 29) == 80 && simPedAttr(29) == 80);
        auto jRanks = [&](int max, int under, int pedUnder) {
            return attr(0, 30) == max && attr(0, 0) == under && simPedAttr(30) == max && simPedAttr(0) == pedUnder;
        };
        assert(jRanks(jHealth + 10, jHealth - 20, jHealth - 40));  // each keeps what it was missing
        *j.i = 2;
        j.fn();
        assert(records[5] == 1 && jRanks(jHealth, jHealth - 30, jHealth - 50));  // down again: where it began
        // A rank the game doesn't give: the maximum still moves, the rank isn't written.
        simSetCharAttr(ids[0], 0, -1);
        *j.i = 3;
        j.fn();
        assert(records[5] == 2 && jRanks(jHealth + 10, -1, jHealth - 40));
        simSetCharAttr(ids[0], 0, jHealth - 20);
        // Max Out Training: every skill at level 4, progress at zero, both rewards.
        const int jCardio = int(records[8]);
        auto maxOut = ui::get(jpage).items[row(jpage, "Max Out Training")];
        maxOut.fn();
        assert(records[5] == 3 && records[8] == 3 && records[11] == 3);
        assert(records[6] == 0 && records[7] == 0 && records[9] == 0 && records[10] == 0 && records[12] == 0);
        assert(records[1] == 12u + records[2]);  // his top body type at his weight
        assert(attr(0, 30) == jHealth + 20 && attr(0, 31) == jStamina + 10 * (3 - jCardio) && attr(0, 29) == 100);
        assert(jRanks(jHealth + 20, jHealth - 10, jHealth - 30));
        assert(attr(0, 1) == attr(0, 31) && simPedAttr(31) == attr(0, 31) && simPedAttr(1) == attr(0, 31) - 80);
        const int topHealth = attr(0, 30);
        // Jason's weight: the body type follows his strength (4 x 3 + tier), and his live ped gets weight 14 too.
        auto jw = ui::get(jpage).items[row(jpage, "Weight Tier")];
        *jw.i = 4;
        jw.fn();
        assert(records[2] == 3 && records[1] == 15 && records[5] == 3 && attr(0, 14) == 100 && simPedAttr(14) == 100);
        maxOut = ui::get(jpage).items[row(jpage, "Max Out Training")];
        maxOut.fn();  // already at the top: nothing written
        assert(attr(0, 30) == topHealth && records[5] == 3 && jRanks(topHealth, jHealth - 10, jHealth - 30));
        // Lucia's special strength stays when she is maxed out.
        ui::pop();
        child(root, "Lucia");
        frames(5);
        const int lMaxOut = row(page, "Max Out Training");
        assert(lMaxOut >= 0);
        ui::get(page).items[lMaxOut].fn();
        assert(lucia[5] == 4 && lucia[1] == 16 && lucia[8] == 3 && lucia[11] == 3);
        // The level summary beside each name on Training Levels.
        ui::pop();
        frames(5);
        assert(value(root, "Jason") == "4 / 4 / 4" && value(root, "Lucia") == "5 / 4 / 4");
    } else {
        assert(*item("Lock Current Cardio").b && *item("Lock Current Focus").b && !*item("Lock Current Strength").b);
        // The weight lock from session 1 is kept in training.ini and puts her tier 1 back on the fresh record.
        assert(*item("Lock Current Weight").b && lucia[2] == 0 && *item("Weight Tier").i == 1);
        // Max Out in session 1 moved the locked cardio to level 4 with no progress; focus was already at 4 and kept its 87.
        assert(lucia[8] == 3 && lucia[9] == 0 && lucia[10] == 0 && lucia[11] == 3 && lucia[12] == 87);
        flip("Lock Current Cardio");
        lucia[8] = 0;
        frames(100);
        assert(lucia[8] == 0);
        assert(records[8] == 2 && records[11] == 1 && records[13] == 0 && lucia[13] == 0);
        trainingMenu::reset();
        lucia[11] = 2;
        frames(100);
        assert(lucia[11] == 2);
        // No page open and no lock: the search stays idle (0.12.0: it used to rescan the arena every few seconds).
        ui::pop();
        ui::pop();
        frames(5);
        const size_t idle = training::testScannedBytes();
        frames(400);
        assert(training::testScannedBytes() == idle);
        // What was found is forgotten (Turn Everything Off): still no search while nothing needs it...
        trainingMenu::reset();
        frames(400);
        assert(training::testScannedBytes() == idle);
        // ...then a page opens: searched for, found, and the rows are back.
        child(root, "Jason");
        frames(90);
        assert(training::testScannedBytes() > idle && row(ui::currentMenu(), "Strength Level") >= 0);
        // A lead whose page is open but who can't be found: the full search backs off (2, 4, 8, 16, 30 s between passes)
        // instead of running every 2 s all session. 120 s at 60 frames a second: at most 8 passes, not 60.
        ui::pop();
        f.entries[1][1] = 0;
        restart();
        child(root, "Lucia");
        frames(30);
        const size_t from = training::testScannedBytes();
        frames(120 * 60);
        const size_t passes = (training::testScannedBytes() - from) / sizeof(f);
        printf("  training: %zu full searches in 120 s for a lead who isn't there\n", passes);
        assert(passes >= 3 && passes <= 8);
    }
    printf("Training levels session %d passed\n", phase);
}
