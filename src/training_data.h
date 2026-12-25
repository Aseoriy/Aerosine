#pragma once
#include <cstdint>

namespace training {
enum Skill { Strength, Cardio, Focus };
struct Value {
    int level = 0; // The game counts from zero.
    int points = 0;
    int sessions = 0;
    bool operator==(const Value &v) const { return level == v.level && points == v.points && sessions == v.sessions; }
};
constexpr uint32_t characters[] = {0x072b3ff4u, 0xd058819fu}; // Jason, Lucia
inline int highest(int who, Skill skill) { return who == 1 && skill == Strength ? 4 : 3; }
inline bool allowed(int who, Skill skill, Value v) {
    return v.level >= 0 && v.level <= highest(who, skill) && v.points >= 0 && v.sessions >= 0 &&
           v.sessions <= (skill == Focus ? 0 : 3);
}
// The highest regular level (index): Lucia's strength index 4 is her one special body, never a reward step.
constexpr int kTopRegular = 3;
// One regular strength or cardio level is one reward item: +10 to the character's maximum health or stamina
// (Game Modes / Shared 1.0.2.1, research/training/NOTES.md).
constexpr int kRewardPerLevel = 10;
// The character attributes the Fitness app's rewards land on (character attribute natives, either lead, in play or not).
struct Fitness {
    int maxHealth = -1, maxStamina = -1, muscle = -1, weight = -1;  // -1: not known
};
unsigned ready(double now, unsigned wanted);
bool read(int who, Skill skill, Value &result);
bool write(int who, Skill skill, Value desired);
// The weight grade in the same record, 0..3 (1..4 in the menu, lightest to heaviest). Writing it sets the body type to
// go with the strength level (Lucia's special strength keeps type 16) and the weight attribute (14) to 40 / 60 / 80 / 100.
constexpr int kTopWeight = 3;
bool readWeight(int who, int &tier);
bool writeWeight(int who, int tier);
// The visible body, without a reload. queueRedress puts the game's own "dress again" event (the one waking up uses) on the
// character's physique; the game handles it at the next character switch. redressState: what became of it.
enum class Redress { Failed, Queued, Held };  // Held: queued, but the game keeps the character's body for now
Redress queueRedress(int who);
int redressState(int who);  // 1 still waiting, 0 handled, -1 not known (the story's memory moved)
bool fitness(int who, Fitness &out);  // false when the game gives no character attributes for `who`
// Called on the menu fiber using the same verified story bindings as the training locks.
void maintainNutrition(double now, int who, unsigned mask);
void forgetLocation();
} // namespace training
