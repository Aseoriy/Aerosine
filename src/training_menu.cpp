// Kerosene - Training Levels (Player > Jason & Lucia > Training Levels; Daniel210191, pull request #134, asked for by
// EgoHeroic in issue #168): Jason's and
// Lucia's strength, cardio and focus, each with its level, points and (strength, cardio) completed workouts, and a lock
// per character and skill. Menu fields are views of the game's record; a lock stores an exact level / points /
// workouts snapshot in training.ini and puts it back when the game moves it.
// Health & Fitness (0.12.0): max health and max stamina (codeApe-7's PR #160), muscle and weight (Syarx's PR #100),
// the live health of the lead you're playing, and Max Out Training. Weight Tier: the record's weight grade, read from
// the game like the levels, with the body type and weight attribute that go with it, and its own lock
// (`<lead>.weight.tier` in training.ini) that puts the tier back when the game moves it.
// Update Body Now shows a new strength or weight without a reload: the game's own redress event, then a character switch
// to the same character on the same spot, which makes the game handle it (after worldsmith by worldsmithh, body.rs).
// The record is searched for only while one of these pages is open or a lock is on (the search reads the story VM's
// arena, up to 64 MiB, in 1 MiB steps). UI fiber (trainingMenu::tick from the main loop, menu callbacks).
#include "kerosene.h"
#include "training_data.h"
#include <charconv>

namespace trainingMenu {
namespace {
struct Setting {
    bool locked = false;
    training::Value target{};
    int level = 1, sessions = 0;
};
Setting settings[2][3];
constexpr training::Skill skills[] = {training::Strength, training::Cardio, training::Focus};
constexpr const char *levelLabels[] = {"Strength Level", "Cardio Level", "Focus Level"};
constexpr const char *pointLabels[] = {"Strength Points", "Cardio Points", "Focus Points"};
constexpr const char *lockLabels[] = {"Lock Current Strength", "Lock Current Cardio", "Lock Current Focus"};
constexpr const char *names[] = {"Jason", "Lucia"};
int root = -1, pages[] = {-1, -1};
unsigned located = 0;
int weightTiers[2] = {1, 1};  // the Weight Tier rows (1..4), taken from the game whenever a page is built or shown
struct WeightLock {
    bool locked = false;
    int target = 0;  // the tier kept, 0..3
    bool owed = false;  // the last write didn't finish (the tier can be in with its attribute still to do): tried again
    int fights = 0;     // put back this many times within 3 s of each other: another mod sets it too
    double putAt = -100;
} weightLocks[2];
bool loaded = false;
double nextCheck = 0;
constexpr double kReadoutEvery = 0.5;  // the Health & Fitness rows read the game at most this often
struct Readout {
    double at = -1;
    training::Fitness fitness;
    int health = -1, maxHealth = -1;  // the live ped's, for the lead you're playing
} readouts[2];

std::wstring path() { return util::dataDir() + L"training.ini"; }
std::string prefix(int who, training::Skill skill) {
    return std::string(who ? "lucia." : "jason.") + (skill == training::Strength ? "strength."
                                                     : skill == training::Cardio ? "cardio."
                                                                                 : "focus.");
}
void save() {
    util::Ini ini;
    for (int who = 0; who < 2; ++who)
        for (auto skill : skills) {
            const auto &s = settings[who][skill];
            if (!s.locked)
                continue;
            const auto k = prefix(who, skill);
            ini.seti(k + "level", s.target.level);
            ini.seti(k + "points", s.target.points);
            ini.seti(k + "sessions", s.target.sessions);
        }
    for (int who = 0; who < 2; ++who)
        if (weightLocks[who].locked)
            ini.seti(std::string(who ? "lucia" : "jason") + ".weight.tier", weightLocks[who].target);
    if (!ini.save(path(), "# Aerosine training locks\n"))
        util::notify("Training locks could not be saved.");
}
bool wholeNumber(const std::string &text, int &value) {
    auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() && value >= 0;
}
void load() {
    if (loaded)
        return;
    loaded = true;
    util::Ini ini;
    if (!ini.load(path()))
        return;
    for (int who = 0; who < 2; ++who)
        for (auto skill : skills) {
            const auto k = prefix(who, skill);
            training::Value value;
            if (wholeNumber(ini.get(k + "level"), value.level) && wholeNumber(ini.get(k + "points"), value.points) &&
                wholeNumber(ini.get(k + "sessions"), value.sessions) && training::allowed(who, skill, value)) {
                settings[who][skill].locked = true;
                settings[who][skill].target = value;
            }
        }
    for (int who = 0; who < 2; ++who) {
        int tier = -1;
        if (wholeNumber(ini.get(std::string(who ? "lucia" : "jason") + ".weight.tier"), tier) && tier <= training::kTopWeight)
            weightLocks[who].locked = true, weightLocks[who].target = tier;
    }
}
bool onPage() {
    if (!ui::isOpen())
        return false;
    const int id = ui::currentMenu();
    return id == root || id == pages[0] || id == pages[1];
}
bool anyLocked() {
    for (const auto &character : settings)
        for (const auto &setting : character)
            if (setting.locked)
                return true;
    for (const auto &lock : weightLocks)
        if (lock.locked)
            return true;
    return false;
}
void unavailable() {
    util::notify("Training data is not ready.");
    ui::refresh();
}
void change(int who, training::Skill skill, bool levelChanged) {
    auto &s = settings[who][skill];
    training::Value v;
    if (!training::read(who, skill, v))
        return unavailable();
    if (levelChanged && v.level != s.level - 1)
        v = {s.level - 1, 0, 0};
    else if (!levelChanged)
        v.sessions = s.sessions;
    if (!training::write(who, skill, v))
        return unavailable();
    if (s.locked) {
        s.target = v;
        save();
    }
    readouts[who].at = -1;
    ui::refresh();
}
void changeWeight(int who) {
    int tier = -1;
    if (!training::readWeight(who, tier))
        return unavailable();
    if (!training::writeWeight(who, weightTiers[who] - 1)) {  // on the same tier it puts just the attribute right
        weightLocks[who].owed = weightLocks[who].locked;
        return unavailable();
    }
    weightLocks[who].owed = false;
    if (weightLocks[who].locked) {
        weightLocks[who].target = weightTiers[who] - 1;  // a lock holds the tier set here
        save();
    }
    readouts[who].at = -1;
    ui::refresh();
}
void toggleWeight(int who) {
    auto &lock = weightLocks[who];
    if (lock.locked && !training::readWeight(who, lock.target)) {
        lock.locked = false;
        return unavailable();
    }
    save();
    ui::refresh();
}
void toggle(int who, training::Skill skill) {
    auto &s = settings[who][skill];
    if (s.locked && !training::read(who, skill, s.target)) {
        s.locked = false;
        return unavailable();
    }
    save();
    ui::refresh();
}
void editPoints(int who, training::Skill skill) {
    training::Value initial;
    if (!training::read(who, skill, initial))
        return unavailable();
    ui::textInput(i18n::tr(pointLabels[skill]), std::to_string(initial.points), [who, skill, initial](const std::string &raw) {
        const std::string text = util::trim(raw);
        int points = 0;
        if (!wholeNumber(text, points))
            return util::notify("Enter a non-negative whole number.");
        training::Value v;
        if (!training::read(who, skill, v) || v.level != initial.level)
            return unavailable();
        v.points = points;
        if (!training::write(who, skill, v))
            return unavailable();
        auto &s = settings[who][skill];
        if (s.locked) {
            s.target = v;
            save();
        }
        ui::refresh();
    });
}
// Who the player is now, in this file's numbering (0 Jason, 1 Lucia), -1 neither (a model, an NPC).
int playingAs() {
    const int lead = game::lead();  // 1 Jason, 0 Lucia, -1 neither: another model or an NPC is never a lead's ped
    return lead == 1 ? 0 : lead == 0 ? 1 : -1;
}
const Readout &readout(int who) {
    Readout &r = readouts[who];
    const double now = util::now();
    if (r.at >= 0 && now - r.at < kReadoutEvery)
        return r;
    r = Readout{};
    r.at = now;
    training::fitness(who, r.fitness);
    if (playingAs() == who) {
        const Ped p = game::me();
        if (p.valid() && game::exists(p)) {
            r.health = ENTITY::GET_ENTITY_HEALTH(p);
            r.maxHealth = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
        }
    }
    return r;
}
std::string number(int v) { return v >= 0 ? std::to_string(v) : std::string("-"); }
std::string levels(int who) {
    training::Value str, card, focus;
    if (!(located & (1u << who)) || !training::read(who, training::Strength, str) ||
        !training::read(who, training::Cardio, card) || !training::read(who, training::Focus, focus))
        return std::string();
    return util::fmt("%d / %d / %d", str.level + 1, card.level + 1, focus.level + 1);
}
void healthRows(ui::Menu &m, int who) {
    m.info("Max Health", "Your character's max health. Each strength level adds 10, like the game's workouts.",
           [who] { return number(readout(who).fitness.maxHealth); })
        .info("Max Stamina", "The character's maximum stamina. Each cardio level adds 10, as the game's own workouts do.",
              [who] { return number(readout(who).fitness.maxStamina); })
        .info("Muscle / Weight", "The body the game shows for this character's strength and weight (0 to 100).", [who] {
            const auto &f = readout(who).fitness;
            return number(f.muscle) + " / " + number(f.weight);
        });
    if (playingAs() == who)
        m.info("Health", "Your health right now, and the most it can be.", [who] {
            const auto &r = readout(who);
            return r.health >= 0 && r.maxHealth > 0 ? util::fmt("%d / %d", r.health, r.maxHealth) : std::string("-");
        });
}
// Max Out Training: every skill at its highest regular level (4 in the Fitness app), its progress at zero. A level
// already above that (Lucia's special strength) stays.
void maxOut(int who) {
    int changed = 0;
    bool failed = false;
    for (auto skill : skills) {
        training::Value v;
        if (!training::read(who, skill, v)) {
            failed = true;
            break;
        }
        if (v.level >= training::kTopRegular)
            continue;
        v = {training::kTopRegular, 0, 0};
        if (!training::write(who, skill, v)) {
            failed = true;
            break;
        }
        ++changed;
        auto &s = settings[who][skill];
        if (s.locked)
            s.target = v;  // a lock holds what Max Out set
    }
    if (changed && anyLocked())
        save();
    readouts[who].at = -1;
    if (failed)
        return unavailable();
    util::notify(changed ? "%s: strength, cardio and focus at level 4" : "%s: training is already at the top",
                 i18n::tr(names[who]).c_str());
    ui::refresh();
}
// ---- Update Body Now
constexpr uint64_t kTeleportSwitch = 0x0D8AD85198086247ull, kSwitchState = 0xCED1E23992A1AA21ull,
                   kStopSwitch = 0xF96536DD12A0B022ull;
const char *bodyBlocked(int who) {
    if (const char *why = game::npcSwitchBlocked())
        return why;
    if (playingAs() != who || game::basePed() != game::me())
        return "Play as this character first";
    if (weatherfix::missionNow() == 1)
        return "Finish the mission or activity first";
    if (weatherfix::missionNow() != 0)  // can't tell: not risked
        return "The body can't be updated here: save and reload that save instead";
    for (uint64_t n : {kTeleportSwitch, kSwitchState, kStopSwitch})
        if (!game::nativeOk(n))
            return "The body can't be updated here: save and reload that save instead";
    return nullptr;
}
// Worker fiber: a character switch to yourself where you stand. False when the game didn't start one.
bool switchInPlace() {
    const Ped me = game::me();
    const Vector3 at = game::coords(me);
    struct alignas(16) Switch {
        Vector3 from, to;
        uint64_t model, unused;
        uint32_t heading, indoors;
        uint64_t end;
    } s{};
    static_assert(sizeof(Switch) == 64);
    s.from = s.to = game::vec(at.x, at.y, at.z);
    s.model = game::modelOf(me);
    s.heading = 0x40E90FDBu;  // 2 pi: no heading of its own
    s.indoors = INTERIOR::IS_COLLISION_MARKED_OUTSIDE(s.from) ? 0 : 1;
    vh::invoke<void>(kTeleportSwitch, reinterpret_cast<uint64_t>(&s));
    if (!STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS())
        return false;
    const double t0 = util::now();
    int stage = -1;
    while (STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) {
        stage = vh::invoke<int>(kSwitchState);
        if (stage == 7 || util::now() - t0 >= 30.0) {  // 7: the new view is up; the rest is only the camera's way back
            vh::invoke<void>(kStopSwitch);
            break;
        }
        WAIT(50);
    }
    util::log("training: body switch ended at stage %d after %.1f s", stage, util::now() - t0);
    return true;
}
void updateBody(int who) {
    if (const char *why = bodyBlocked(who))
        return util::notify(why);
    jobs::post("Updating the body", [who] {
        if (const char *why = bodyBlocked(who))
            return util::notify(why);
        const auto queued = training::queueRedress(who);
        if (queued == training::Redress::Failed)
            return unavailable();
        if (queued == training::Redress::Held || !switchInPlace())
            return util::notify("The body changes the next time you sleep or load a save");
        int state = 1;
        for (int i = 0; i < 20 && state == 1; ++i) {
            WAIT(100);
            state = training::redressState(who);
        }
        util::log("training: body update %s", state == 0 ? "handled" : state == 1 ? "still waiting" : "not known");
        util::notify(state == 0 ? "Body updated" : "The body changes the next time you sleep or load a save");
        readouts[who].at = -1;
        ui::refresh();
    });
}
void addSkill(ui::Menu &m, int who, training::Skill skill, training::Value current) {
    auto &s = settings[who][skill];
    s.level = current.level + 1;
    s.sessions = current.sessions;
    m.integer(levelLabels[skill], &s.level, 1, training::highest(who, skill) + 1, 1, "%d",
              "Set the training level. Changing level starts its workout progress at zero.", [=] { change(who, skill, true); });
    if (skill != training::Focus)
        m.integer(skill == training::Strength ? "Strength Workouts" : "Cardio Workouts", &s.sessions, 0, 3, 1, "%d",
                  "Completed workouts within this level. Adjust these without changing level.", [=] { change(who, skill, false); });
    m.action(pointLabels[skill], "Points earned in this level. Enter a whole number. The game decides when you level up.",
             [=] { editPoints(who, skill); })
        .val([=] {
            training::Value v;
            return training::read(who, skill, v) ? std::to_string(v.points) : std::string();
        })
        .toggle(lockLabels[skill], &s.locked,
                "Keep the current level and progress between sessions. Changing a value here updates what's kept.",
                [=] { toggle(who, skill); });
}
} // namespace

int buildMenu() {
    load();
    root = ui::create("Training Levels", "training_levels");
    for (int who = 0; who < 2; ++who) {
        pages[who] = ui::create(names[who], who ? "training_lucia" : "training_jason");
        auto &page = ui::get(pages[who]);
        page.remember = false;
        page.rebuild = [who](ui::Menu &m) {
            training::Value str, card, focus;
            if ((located & (1u << who)) && training::read(who, training::Strength, str) &&
                training::read(who, training::Cardio, card) && training::read(who, training::Focus, focus)) {
                addSkill(m, who, training::Strength, str);
                addSkill(m, who, training::Cardio, card);
                addSkill(m, who, training::Focus, focus);
                int tier = -1;
                if (training::readWeight(who, tier)) {
                    weightTiers[who] = tier + 1;
                    m.integer("Weight Tier", &weightTiers[who], 1, training::kTopWeight + 1, 1, "%d",
                              "This character's weight, 1 (lightest) to 4 (heaviest), as the game has it. The body type "
                              "and weight value follow.", [who] { changeWeight(who); })
                        .markNew("0.15.0")
                        .toggle("Lock Current Weight", &weightLocks[who].locked,
                                "Keep this weight tier between sessions. Changing the tier here updates what's kept.",
                                [who] { toggleWeight(who); })
                        .markNew("0.15.0");
                }
                m.action("Max Out Training", "Strength, cardio and focus to level 4, the highest workouts give. Max "
                         "health and stamina rise with them.", [who] { maxOut(who); });
            } else {
                m.info("Training data is not ready.", getGameVersion() != KEROSENE_GAME_BUILD
                                                          ? "Training levels require GTA VI game build 1.0.2.1."
                                                          : "Training controls appear when the game loads this character's data.");
                // A stored lock must always be possible to turn off, including on an unsupported build.
                for (auto skill : skills) {
                    auto &s = settings[who][skill];
                    if (s.locked)
                        m.toggle(lockLabels[skill], &s.locked, "Turn off this saved lock.", [=] { toggle(who, skill); });
                }
                if (weightLocks[who].locked)
                    m.toggle("Lock Current Weight", &weightLocks[who].locked, "Turn off this saved lock.",
                             [who] { toggleWeight(who); });
            }
            healthRows(m, who);
            if (playingAs() == who)
                m.action("Update Body Now", "Shows your new strength or weight on your body, no reload needed. The camera "
                         "makes a short character switch where you stand.", [who] { updateBody(who); }).markNew("0.15.0");
            else
                m.info("Updating body appearance",
                       "Play as this character and use Update Body Now, or save once and reload that same save.");
        };
    }
    ui::get(root).remember = false;
    ui::get(root)
        .link("Jason", pages[0], "Set this character's strength, cardio and focus, or hold the values they have now.")
        .val([] { return levels(0); })
        .link("Lucia", pages[1], "Set this character's strength, cardio and focus, or hold the values they have now.")
        .val([] { return levels(1); });
    return root;
}
void tick(double now) {
    if (!loaded || now < nextCheck)
        return;
    // A character switch with a page open: the live Health row follows whoever you are now.
    static int s_playing = -2;
    const int playingNow = onPage() ? playingAs() : -2;
    if (playingNow != s_playing) {
        if (playingNow != -2 && s_playing != -2)
            ui::refresh();
        s_playing = playingNow;
    }
    unsigned wanted = 0;
    for (int who = 0; who < 2; ++who) {
        if (onPage() && (ui::currentMenu() == root || ui::currentMenu() == pages[who]))
            wanted |= 1u << who;
        for (auto skill : skills)
            if (settings[who][skill].locked)
                wanted |= 1u << who;
        if (weightLocks[who].locked)
            wanted |= 1u << who;
    }
    // Never Hungry shares the incremental search. With it off the usual idle path does no extra lookups.
    const bool nutrition = player::state().neverHungry;
    int target = -1;
    if (nutrition && getGameVersion() == KEROSENE_GAME_BUILD && game::me().valid() &&
        !STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() && !CAM::IS_SCREEN_FADED_OUT())
        target = playingAs();
    if (target >= 0) wanted |= 1u << target;
    if (!wanted) {
        training::maintainNutrition(now, -1, 0);
        // Nothing to show or hold: no search (it reads up to 64 MiB of the game). What was found is checked again,
        // cheaply, the next time a page opens or a lock goes on.
        nextCheck = now + 0.1;
        return;
    }
    const unsigned wasReady = located;
    located = training::ready(now, wanted);
    nextCheck = now + ((wanted & ~located) ? 0.03 : (target >= 0 ? 0.25 : 0.75));
    training::maintainNutrition(now, target, located);
    if (wasReady != located)
        util::log("training: available characters: Jason=%d Lucia=%d", int(located & 1u), int((located >> 1) & 1u));
    if (wasReady != located && onPage())
        ui::refresh();
    if (!located)
        return;
    for (int who = 0; who < 2; ++who) {
        auto &lock = weightLocks[who];
        const bool showing = onPage() && ui::currentMenu() == pages[who];
        int tier = -1;
        if ((!lock.locked && !showing) || !training::readWeight(who, tier))
            continue;
        if (lock.locked && (tier != lock.target || lock.owed)) {  // the game moved a locked tier: put back
            if (tier != lock.target) {
                lock.fights = now - lock.putAt < 3.0 ? lock.fights + 1 : 1;
                lock.putAt = now;
                if (lock.fights >= 4) {
                    // The game changes it once in hours. An addon that keeps the weight too (Heavy Weight) counted every
                    // put-back as more fat, once a second (Ashton's log, 2026-12-22).
                    lock.locked = lock.owed = false;
                    lock.fights = 0;
                    save();
                    util::log("training: %s's weight is changed again each time it's put back: Lock Current Weight off", names[who]);
                    util::notify("Another mod keeps changing %s's weight: Lock Current Weight is off", i18n::tr(names[who]).c_str());
                    if (onPage())
                        ui::refresh();
                    continue;
                }
            }
            lock.owed = !training::writeWeight(who, lock.target);
            if (!lock.owed)
                tier = lock.target;
        }
        if (showing)
            weightTiers[who] = tier + 1;  // the game's own weight, as the levels below follow theirs
    }
    for (int who = 0; who < 2; ++who)
        for (auto skill : skills) {
            auto &s = settings[who][skill];
            const bool showing = onPage() && ui::currentMenu() == pages[who];
            if (!s.locked && !showing)
                continue;
            training::Value v;
            if (!training::read(who, skill, v))
                continue;
            if (s.locked && !(v == s.target) && training::write(who, skill, s.target))
                v = s.target;
            if (showing) {
                s.level = v.level + 1;
                s.sessions = v.sessions;
            }
        }
}
void reset(bool saveFile) {
    const bool hadLocks = saveFile && anyLocked();
    for (auto &character : settings)
        for (auto &setting : character)
            setting.locked = false;
    for (auto &lock : weightLocks)
        lock.locked = lock.owed = false;
    if (hadLocks)
        save();
    located = 0;
    nextCheck = 0;
    training::forgetLocation();
}
} // namespace trainingMenu
