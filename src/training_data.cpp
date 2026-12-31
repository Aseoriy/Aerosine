// Kerosene - Training Levels, the game side (Daniel210191, pull request #134): Jason's and Lucia's
// ScriptCharacterPhysique in the Xbox 1.0.2.1 story VM, the record the phone's Fitness app shows.
//
// Strength and cardio are {level, points, completed workouts}, focus {level, points}; levels count from 0 (the app
// shows 1). The record is found through the story VM's character map (key -> scoped owner -> physique), never kept
// across a change of arena, and every write compares the bytes it replaces first. Lucia's strength index 4 is her one
// special body (type 16 at any weight). Checked in game: Lucia's strength and body after a save and reload.
// Rewards and attribute readouts (0.12.0): max health 30 and max stamina 31 with the +10 per level, from codeApe-7's
// PR #160; the live body update (queueRedress) after worldsmith by worldsmithh (core/src/body.rs); muscle 29, weight 14, the character keys and the setter 0xC9441974E6FA0BD7, from Syarx's PR #100 (after
// worldsmith by worldsmithh, research only). research/training/NOTES.md, release/THIRD-PARTY.txt.
#include "kerosene.h"
#include "training_data.h"
#include "training_rewards.h"
#include <algorithm>
#include <cstddef>
#include <cstring>

namespace training {
namespace {
struct Record {
    uint32_t character;
    int body, weight, weightPoints;
    float weightChange;
    Value strength, cardio;
    int focusLevel, focusPoints, updateStamp;
};
static_assert(sizeof(Value) == 12 && offsetof(Record, strength) == 20 && offsetof(Record, cardio) == 32);
// On Xbox game build 1.0.2.1 the mapped game image owns the story VM arena. Its character
// map links each key to a scoped character object and that object's physique.
// A saved copy of the physique alone cannot satisfy this chain.
struct Arena {
    uintptr_t base, size, mapType;
    bool contains(uintptr_t p, size_t n) const { return p >= base && n <= size && p - base <= size - n; }
};
struct MapHeader {
    uintptr_t type;
    uint32_t count, capacity;
    uintptr_t stride, flags, descriptor;
};
struct Entry {
    uint64_t bucket, key;
    uintptr_t owner;
};
struct Owner {
    uint8_t prefix[12];
    uint32_t character, index, scope;
    uint8_t otherFields[56];
    uintptr_t physique;
};
static_assert(sizeof(MapHeader) == 40 && sizeof(Entry) == 24 && offsetof(Owner, physique) == 0x50);
constexpr unsigned scopes[] = {0x25350e5cu, 0xb3634b85u};
struct Binding {
    uintptr_t map = 0;
    unsigned slot = 0;
};
Arena arena{};
Binding bound[2]{}, found[2]{};
bool ambiguous[2]{};
uintptr_t scanOffset = 0;
int missedPasses = 0;  // full searches in a row that didn't find a lead that's wanted: the pause between them grows
double retryAt = 0;
#ifdef _WIN32
bool copyBytes(uintptr_t p, void *dest, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void *>(p), dest, n, &got) && got == n;
}
Arena currentArena() {
    const uintptr_t image = reinterpret_cast<uintptr_t>(getGameBase());
    uintptr_t base = 0, size = 0;
    if (!image || !copyBytes(image + 0xabce178, &base, sizeof(base)) || !copyBytes(image + 0xabce1b0, &size, sizeof(size)) || !base ||
        size < 4096 || size > 64 * 1024 * 1024 || base > UINTPTR_MAX - size)
        return {};
    // A runtime can suballocate the game heap or split it across multiple mappings.
    // Validate the entire guest-owned range before scanning or writing to it.
    const uintptr_t end = base + size;
    for (uintptr_t cursor = base; cursor < end;) {
        MEMORY_BASIC_INFORMATION region{};
        if (!VirtualQuery(reinterpret_cast<const void *>(cursor), &region, sizeof(region)) || region.State != MEM_COMMIT ||
            (region.Type != MEM_PRIVATE && region.Type != MEM_MAPPED) ||
            (region.Protect != PAGE_READWRITE && region.Protect != PAGE_WRITECOPY))
            return {};
        const uintptr_t next = uintptr_t(region.BaseAddress) + region.RegionSize;
        if (next <= cursor)
            return {};
        cursor = next;
    }
    return {base, size, image + 0xabc4750};
}
#else
Arena testArena{};
size_t testScanned = 0;  // bytes the search has read (the simulator checks it stays idle)
Arena currentArena() { return testArena; }
bool copyBytes(uintptr_t p, void *dest, size_t n) {
    if (!testArena.contains(p, n))
        return false;
    std::memcpy(dest, reinterpret_cast<const void *>(p), n);
    return true;
}
#endif
template <class T> bool loadAt(uintptr_t p, T &out) { return arena.contains(p, sizeof(out)) && copyBytes(p, &out, sizeof(out)); }
bool headerAt(uintptr_t p, MapHeader &h) {
    return loadAt(p, h) && h.type == arena.mapType && h.stride == sizeof(Entry) && h.count && h.count <= h.capacity &&
           h.capacity <= 256 && arena.contains(p, sizeof(h) + h.capacity * sizeof(Entry));
}
bool resolve(Binding b, int who, Record &r, uintptr_t &field, uintptr_t *ownerOut = nullptr) {
    MapHeader h;
    Entry e;
    Owner owner;
    if (!b.map || !headerAt(b.map, h) || b.slot >= h.capacity || !loadAt(b.map + sizeof(h) + b.slot * sizeof(e), e) ||
        e.key != characters[who] || !loadAt(e.owner, owner) || owner.character != characters[who] || owner.index != unsigned(who) ||
        owner.scope != scopes[who] || !arena.contains(owner.physique, sizeof(uintptr_t) + sizeof(Record)))
        return false;
    field = owner.physique + sizeof(uintptr_t);
    if (ownerOut) *ownerOut = e.owner;
    return loadAt(field, r) && r.character == characters[who] && allowed(who, Strength, r.strength) &&
           allowed(who, Cardio, r.cardio) && r.weight >= 0 && r.weight <= 3 && r.body >= 0 &&
           r.body <= 4 * highest(who, Strength) + 3 && r.focusLevel >= 0 && r.focusLevel <= 3 && r.focusPoints >= 0;
}
void inspectMap(uintptr_t p) {
    MapHeader h;
    if (!headerAt(p, h))
        return;
    Entry entries[256];
    if (!copyBytes(p + sizeof(h), entries, h.capacity * sizeof(Entry)))
        return;
    for (unsigned i = 0; i < h.capacity; ++i) {
        const int who = entries[i].key == characters[0] ? 0 : entries[i].key == characters[1] ? 1 : -1;
        if (who < 0)
            continue;
        Binding candidate{p, i};
        Record r;
        uintptr_t address, previous;
        if (!resolve(candidate, who, r, address))
            continue;
        if (found[who].map && (!resolve(found[who], who, r, previous) || previous != address))
            ambiguous[who] = true;
        found[who] = candidate;
    }
}
void syncStat(int who, Skill skill, int level) {
    unsigned id[4] = {0x29bf0dee,
                      skill == Strength ? 0xba36579au
                      : skill == Cardio ? 0x151fa137u
                                        : 0xe391e9e5u,
                      who == 0 ? 0x25350e5cu : 0xb3634b85u, ~0u};
    const Any key = reinterpret_cast<Any>(id);
    alignas(16) int64_t old = -1;
    if (STATS::STAT_ID_IS_VALID(key) && STATS::STAT_ID_GET_INT(key, reinterpret_cast<Any>(&old)) && int(old) != level)
        STATS::STAT_ID_SET_INT(key, level);
}
// Character attributes: a lead's id (0x0CDE8ACB5D22736D), then get / set an attribute's base rank on it. The two
// unnamed natives sit beside GET_ATTRIBUTE_RANK / SET_ATTRIBUTE_BASE_RANK in the 1.0.2.1 executable and take the same
// attribute numbers, for a character rather than a ped, so they work for the lead you aren't playing too.
constexpr uint64_t kCharId = 0x0cde8acb5d22736dull, kAttrGet = 0x5bea2e0b99571f5aull, kAttrSet = 0xc9441974e6fa0bd7ull;
constexpr int kAttrHealth = 0, kAttrStamina = 1;  // the ranks under the two maximums
constexpr int kAttrWeight = 14, kAttrMuscle = 29, kAttrMaxHealth = 30, kAttrMaxStamina = 31;
constexpr int kAttrMax = 1000;  // a rank above this is not a rank: nothing is written from it
int characterId(int who) {
    if (who < 0 || who > 1 || !game::nativeOk(kCharId) || !game::nativeOk(kAttrGet) || !game::nativeOk(kAttrSet))
        return -1;
    const int id = vh::invoke<int>(kCharId, characters[who]);
    return id < 0 ? -1 : id;
}
int attribute(int id, int which) { return vh::invoke<int>(kAttrGet, id, which); }
bool sane(int rank) { return rank >= 0 && rank <= kAttrMax; }
bool playing(int who) {
    return uint32_t(PLAYER::VI_GET_PLAYER_CHARACTER_HASH(PLAYER::GET_PLAYER_INDEX())) == characters[who];
}
// Writes a character attribute and, for the lead you're playing, the same rank on the live ped (the ped reads its
// character's ranks only when it is built).
void setAttribute(int who, int id, int which, int rank) {
    if (attribute(id, which) != rank)
        vh::invoke<void>(kAttrSet, id, which, rank);
    if (playing(who)) {
        const auto ped = PLAYER::PLAYER_PED_ID();
        if (ped.valid() && ATTRIBUTE::GET_ATTRIBUTE_RANK(ped, which) != rank)
            ATTRIBUTE::SET_ATTRIBUTE_BASE_RANK(ped, which, rank);
    }
}
void syncAppearance(int who, int level) {
    constexpr int muscleLook[] = {40, 60, 80, 90, 100};  // Lucia's: 40 60 80 90, and 100 at her special index 4
    const int id = characterId(who);
    if (id < 0 || level < 0 || level > highest(who, Strength))
        return;
    const int old = attribute(id, kAttrMuscle);
    const int target = who == 0 && level == kTopRegular ? 100 : muscleLook[level];  // Jason's: 40 60 80 100
    if (old < 0 || old > 100)
        return;
    setAttribute(who, id, kAttrMuscle, target);
}
// A level set here skips the game's settlement, and with it the reward item it would hand out (or take back): +10 to
// max health per regular strength level, +10 to max stamina per cardio level. Lucia's special strength index adds nothing.
// The game's own reward (3DCECF) moves the health or stamina rank under the maximum too, so what was missing stays
// missing. The same here: with the maximum alone, each level a lock put back left that rank 10 lower for good (#617).
void syncRewards(int who, Skill skill, int from, int to) {
    if (skill == Focus)
        return;
    const int steps = std::min(to, kTopRegular) - std::min(from, kTopRegular);
    const int id = steps ? characterId(who) : -1;
    if (id < 0)
        return;
    const int which = skill == Strength ? kAttrMaxHealth : kAttrMaxStamina;
    const int under = skill == Strength ? kAttrHealth : kAttrStamina;
    const int old = attribute(id, which);
    if (old < 1 || !sane(old))
        return;
    const int target = std::min(kAttrMax, std::max(1, old + steps * kRewardPerLevel));
    // Everything is read before anything is written. The ped you play has numbers of its own: its rank under the maximum
    // can be how it is right now, so it moves by its own and is never copied from the character.
    const int oldBase = attribute(id, under);
    const auto ped = playing(who) ? PLAYER::PLAYER_PED_ID() : Ped{};
    const int pedMax = ped.valid() ? ATTRIBUTE::GET_ATTRIBUTE_RANK(ped, which) : -1;
    const int pedBase = ped.valid() ? ATTRIBUTE::GET_ATTRIBUTE_RANK(ped, under) : -1;
    setAttribute(who, id, which, target);
    // -1: a number that can't be used, and the rank stays as it is.
    auto moved = [](int max, int base, int newMax) {
        return sane(max) && sane(base) && sane(newMax) ? movedBase(max, base, newMax) : -1;
    };
    const int base = moved(old, oldBase, attribute(id, which));
    if (base >= 0 && base != oldBase)
        vh::invoke<void>(kAttrSet, id, under, base);
    if (ped.valid()) {
        const int own = moved(pedMax, pedBase, ATTRIBUTE::GET_ATTRIBUTE_RANK(ped, which));
        if (own >= 0 && own != pedBase)
            ATTRIBUTE::SET_ATTRIBUTE_BASE_RANK(ped, under, own);
    }
    util::log("training: %s %s reward %d -> %d (%+d levels), base %d -> %d", who ? "Lucia" : "Jason",
              skill == Strength ? "max health" : "max stamina", old, target, steps, oldBase, base >= 0 ? base : oldBase);
}
bool replaceBytes(uintptr_t field, const void *before, const void *after, size_t size) {
#if defined(_WIN32)
    unsigned char current[16];
    SIZE_T n = 0;
    auto *dest = reinterpret_cast<void *>(field);
    return size <= sizeof(current) && ReadProcessMemory(GetCurrentProcess(), dest, current, size, &n) && n == size &&
           !std::memcmp(before, current, size) && WriteProcessMemory(GetCurrentProcess(), dest, after, size, &n) && n == size;
#else
    if (!testArena.contains(field, size) || std::memcmp(reinterpret_cast<void *>(field), before, size))
        return false;
    std::memcpy(reinterpret_cast<void *>(field), after, size);
    return true;
#endif
}
} // namespace

// Never Hungry, Xbox 1.0.2.1. See research/training/NOTES.md.
// This follows the actor's own simulation clock. No wall-clock arithmetic or
// guessed stats, no direct HP changes and no writes to the HUD or sleep state.
namespace {
constexpr int kMealEvent = 9;
constexpr int kHungerSeconds = 28 * 3600;
constexpr int kMealRefresh = 12 * 3600;
static_assert(kMealRefresh < kHungerSeconds);
static_assert(offsetof(Record, weightPoints) == 0x0c && offsetof(Record, weightChange) == 0x10);

struct MealEvent { int32_t time, kind; };
struct EventList { uintptr_t type, array; uint32_t size; };
struct EventArray {
    uintptr_t type;
    uint32_t capacity, unused, stride;
    uint8_t rest[20];
};
static_assert(sizeof(MealEvent) == 8 && sizeof(EventArray) == 0x28 &&
              offsetof(EventArray, stride) == 0x10 && offsetof(EventList, size) == 0x10);

struct MealView {
    uintptr_t owner = 0, record = 0, slot = 0;
    int32_t clock = 0, meal = 0, pending = 0;
    float balance = 0;
};
enum class MealState { Off, Waiting, Locating, Hold, Recheck, Ready };
struct MealTrace {
    MealState state = MealState::Off;
    int lead = -1;
    unsigned meals = 0, calories = 0, gains = 0;
    double lastReport = -100;
};
MealTrace mealTrace;

void noteMeal(MealState state, int who, double now) {
    // A switch/load may invalidate the record briefly. Report status changes,
    // but do not spam the log while the game is busy or an arena is ambiguous.
    if (state == mealTrace.state && who == mealTrace.lead) return;
    if (state != MealState::Off && state != MealState::Ready && now >= mealTrace.lastReport &&
        now - mealTrace.lastReport < 3.0) return;
    const char *labels[] = {"off", "waiting-for-story-lead", "locating", "simulation-paused",
                            "waiting-for-valid-record", "active"};
    util::log("never-hungry: %s lead=%s meals=%u surplus=%u pending=%u", labels[int(state)],
              who == 0 ? "Jason" : who == 1 ? "Lucia" : "-", mealTrace.meals, mealTrace.calories, mealTrace.gains);
    mealTrace.state = state;
    mealTrace.lead = who;
    mealTrace.lastReport = now;
}

bool activeLead(int who) {
    if (who < 0 || who > 1 || getGameVersion() != KEROSENE_GAME_BUILD ||
        STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || CAM::IS_SCREEN_FADED_OUT()) return false;
    const Ped p = game::me();
    return p.valid() && game::exists(p) && !PED::IS_PED_DEAD_OR_DYING(p, TRUE) &&
           game::lead() == 1 - who && playing(who);
}

// Validate every link. A new session, duplicate key, stale owner, partial list,
// invalid clock or unrecognized physique must never be "repaired" by guessing.
MealState mealView(int who, MealView &v) {
    Record r{};
    if (!resolve(bound[who], who, r, v.record, &v.owner)) return MealState::Recheck;
    uint32_t hold = 0;
    if (!loadAt(v.owner + 0x58, hold)) return MealState::Recheck;
    if (hold != 0) return MealState::Hold;
    if (!loadAt(v.owner + 0x60, v.clock) || v.clock <= 0 ||
        !loadAt(v.owner + 0x7c, v.meal) || v.meal <= 0 ||
        !(r.weightChange >= -50.f && r.weightChange <= 125.f) ||
        r.weightPoints < -1 || r.weightPoints > 1) return MealState::Recheck;
    v.pending = r.weightPoints;
    v.balance = r.weightChange;

    uintptr_t listPtr = 0;
    EventList list{};
    EventArray array{};
    if (!loadAt(v.record - sizeof(uintptr_t) + 0x70, listPtr) ||
        !loadAt(listPtr, list) || !list.type || !list.size ||
        !loadAt(list.array, array) || !array.type || array.stride != sizeof(MealEvent) ||
        array.capacity > 64 || list.size > array.capacity ||
        !arena.contains(list.array, sizeof(array) + array.capacity * sizeof(MealEvent)))
        return MealState::Recheck;
    const uintptr_t first = list.array + sizeof(array);
    MealEvent entries[64];
    if (!copyBytes(first, entries, list.size * sizeof(MealEvent))) return MealState::Recheck;
    for (uint32_t i = 0; i < list.size; ++i) {
        const auto &e = entries[i];
        if (e.kind != kMealEvent) continue;
        if (v.slot || e.time != v.meal) return MealState::Recheck;
        v.slot = first + sizeof(MealEvent) * i;
    }
    return v.slot ? MealState::Ready : MealState::Recheck;
}

// Write only to an existing entry owned by the currently controlled lead.
// A normal meal updates this same time. Game Modes will recompute the status
// bits and the recovery multiplier itself on the next simulation update.
MealState settleMeal(int who, double now) {
    if (!activeLead(who)) return MealState::Waiting;
    MealView original{};
    auto state = mealView(who, original);
    if (state != MealState::Ready) return state;
    const int64_t age = int64_t(original.clock) - original.meal;
    const bool renew = age >= kMealRefresh;
    const bool surplus = original.balance > 0.f;
    const bool pendingGain = original.pending == 1;
    if (!renew && !surplus && !pendingGain) return MealState::Ready;

    // Re-resolve the full chain before changing anything. A new meal or
    // reallocation during the read is picked up at the next poll instead.
    const Arena live = currentArena();
    MealView check{};
    if (!arena.base || live.base != arena.base || live.size != arena.size || live.mapType != arena.mapType ||
        !activeLead(who) || mealView(who, check) != MealState::Ready || check.owner != original.owner ||
        check.record != original.record || check.slot != original.slot || check.meal != original.meal ||
        check.clock != original.clock || check.pending != original.pending || check.balance != original.balance)
        return MealState::Recheck;

    // Event 2 and the food effects are left to the game. Zero is the neutral
    // balance used by Game Modes. Leave deficits and pending losses alone.
    const int32_t neutralStep = 0;
    const float neutralBalance = 0.f;
    if (surplus) {
        if (!replaceBytes(check.record + offsetof(Record, weightChange), &check.balance, &neutralBalance,
                          sizeof(neutralBalance))) return MealState::Recheck;
        ++mealTrace.calories;
    }
    if (pendingGain) {
        if (!replaceBytes(check.record + offsetof(Record, weightPoints), &check.pending, &neutralStep,
                          sizeof(neutralStep))) return MealState::Recheck;
        ++mealTrace.gains;
    }
    if (renew) {
        MealEvent row{};
        if (!loadAt(check.slot, row) || row.kind != kMealEvent || row.time != check.meal ||
            !replaceBytes(check.slot, &row.time, &check.clock, sizeof(row.time))) return MealState::Recheck;
        ++mealTrace.meals;
    }
    if (renew || (surplus && mealTrace.calories == 1) || (pendingGain && mealTrace.gains == 1) ||
        now - mealTrace.lastReport >= 60.0) {
        util::log("never-hungry: %s meal_age=%llds refreshed=%d balance=%.2f positive_step=%d totals=%u/%u/%u",
                  who ? "Lucia" : "Jason", static_cast<long long>(age), int(renew), double(check.balance), int(pendingGain),
                  mealTrace.meals, mealTrace.calories, mealTrace.gains);
        mealTrace.lastReport = now;
    }
    return MealState::Ready;
}
} // namespace

void maintainNutrition(double now, int who, unsigned mask) {
    if (!player::state().neverHungry) {
        noteMeal(MealState::Off, -1, now);
        mealTrace = {};
        return;
    }
    if (who < 0 || who > 1) { noteMeal(MealState::Waiting, -1, now); return; }
    if (!(mask & (1u << who))) { noteMeal(MealState::Locating, who, now); return; }
    noteMeal(settleMeal(who, now), who, now);
}

void forgetLocation() {
    arena = {};
    bound[0] = bound[1] = found[0] = found[1] = {};
    ambiguous[0] = ambiguous[1] = false;
    scanOffset = 0;
    retryAt = 0;
    missedPasses = 0;
}
unsigned ready(double now, unsigned wanted) {
    if (getGameVersion() != KEROSENE_GAME_BUILD || !game::me().valid() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() ||
        CAM::IS_SCREEN_FADED_OUT()) {
        forgetLocation();
        return 0;
    }
    const Arena live = currentArena();
    if (live.base != arena.base || live.size != arena.size || live.mapType != arena.mapType) {
        forgetLocation();
        arena = live;
    }
    if (!arena.base)
        return 0;
    unsigned mask = 0;
    Record r;
    uintptr_t addr;
    for (int who = 0; who < 2; ++who) {
        if (resolve(bound[who], who, r, addr))
            mask |= 1u << who;
        else
            bound[who] = {};
    }
    if ((!scanOffset && !(wanted & ~mask)) || now < retryAt)
        return mask;
    // Search only the current arena, with a bounded amount of work per frame.
    static uintptr_t chunk[0x10000 / sizeof(uintptr_t)];
    for (int batch = 0; batch < 16 && scanOffset < arena.size; ++batch) {
        const size_t bytes = std::min<size_t>(sizeof(chunk), arena.size - scanOffset);
        const uintptr_t start = arena.base + scanOffset;
        if (!copyBytes(start, chunk, bytes)) {
            forgetLocation();
            return 0;
        }
#ifndef _WIN32
        testScanned += bytes;
#endif
        for (size_t i = 0; i < bytes / sizeof(uintptr_t); ++i)
            if (chunk[i] == arena.mapType)
                inspectMap(start + i * sizeof(uintptr_t));
        scanOffset += bytes;
    }
    if (scanOffset < arena.size)
        return mask;
    mask = 0;
    for (int who = 0; who < 2; ++who) {
        bound[who] = ambiguous[who] ? Binding{} : found[who];
        if (resolve(bound[who], who, r, addr))
            mask |= 1u << who;
        found[who] = {};
        ambiguous[who] = false;
    }
    scanOffset = 0;
    // A lead that's wanted and not found (not in this arena yet, or a lock for one who isn't loaded): 2 s before the next
    // full search, then 4, 8, 16, 30 s, so a lead who never turns up doesn't cost a 64 MiB search every 2 s all session.
    missedPasses = (wanted & ~mask) ? std::min(missedPasses + 1, 5) : 0;
    retryAt = now + std::min(30.0, 2.0 * double(1 << std::max(0, missedPasses - 1)));
    return mask;
}
Value skillValue(const Record &r, Skill skill) {
    return skill == Strength ? r.strength : skill == Cardio ? r.cardio : Value{r.focusLevel, r.focusPoints, 0};
}
bool read(int who, Skill skill, Value &result) {
    Record r;
    uintptr_t address;
    if (who < 0 || who > 1 || !resolve(bound[who], who, r, address))
        return false;
    result = skillValue(r, skill);
    return true;
}
bool write(int who, Skill skill, Value desired) {
    Record r;
    uintptr_t base;
    const auto live = currentArena();
    if (!arena.base || live.base != arena.base || live.size != arena.size || live.mapType != arena.mapType || who < 0 || who > 1 ||
        !allowed(who, skill, desired) || !resolve(bound[who], who, r, base))
        return false;
    const auto old = skillValue(r, skill);
    const size_t bytes = skill == Focus ? 2 * sizeof(int) : sizeof(Value);
    const uintptr_t field = base + (skill == Strength ? offsetof(Record, strength)
                                    : skill == Cardio ? offsetof(Record, cardio)
                                                      : offsetof(Record, focusLevel));
    if (!(old == desired) && !replaceBytes(field, &old, &desired, bytes))
        return false;
    if (skill == Strength) {
        // Types 0..15 cover four strength and four weight grades. Lucia's
        // fifth strength grade has just one presentation, type 16, at any weight.
        const int shape = std::min(16, 4 * desired.level + r.weight);
        if (shape != r.body && !replaceBytes(base + offsetof(Record, body), &r.body, &shape, sizeof(shape))) {
            if (!(old == desired))
                replaceBytes(field, &desired, &old, bytes);
            return false;
        }
    }
    if (old.level != desired.level) {
        syncStat(who, skill, desired.level);
        if (skill == Strength)
            syncAppearance(who, desired.level);
        syncRewards(who, skill, old.level, desired.level);
    }
    Value verify;
    return read(who, skill, verify) && verify == desired;
}
bool readWeight(int who, int &tier) {
    Record r;
    uintptr_t address;
    if (who < 0 || who > 1 || !resolve(bound[who], who, r, address))
        return false;
    tier = r.weight;
    return true;
}
// Weight tier: the body type and the tier are one compare-and-replace over the record's two neighbouring fields, so
// the game never sees one without the other. Weight points and the pending change are the game's own and stay. The
// weight attribute goes with them: nothing is written unless the character's attribute can be read (a weight, 0..100),
// and it's true only when the tier and the attribute both read back. Run again with the tier already there, it puts
// just the attribute right.
bool writeWeight(int who, int tier) {
    Record r;
    uintptr_t base;
    const auto live = currentArena();
    if (!arena.base || live.base != arena.base || live.size != arena.size || live.mapType != arena.mapType || who < 0 || who > 1 ||
        tier < 0 || tier > kTopWeight || !resolve(bound[who], who, r, base))
        return false;
    const int id = characterId(who);
    const int old = id >= 0 ? attribute(id, kAttrWeight) : -1;
    static bool said[2]{};  // a lock tries again every tick: once in the log is enough
    if (old < 0 || old > 100) {
        if (!said[who])
            util::log("training: %s's weight attribute can't be read (%d): weight tier left at %d", who ? "Lucia" : "Jason", old,
                      r.weight + 1);
        said[who] = true;
        return false;
    }
    said[who] = false;
    static_assert(offsetof(Record, weight) == offsetof(Record, body) + sizeof(int));
    const int before[2] = {r.body, r.weight};
    const int after[2] = {std::min(16, 4 * r.strength.level + tier), tier};
    if ((before[0] != after[0] || before[1] != after[1]) &&
        !replaceBytes(base + offsetof(Record, body), before, after, sizeof(before)))
        return false;
    setAttribute(who, id, kAttrWeight, 40 + 20 * tier);
    int verify = -1;
    return readWeight(who, verify) && verify == tier && attribute(id, kAttrWeight) == 40 + 20 * tier;
}
namespace {
// The physique's event list (after worldsmith by worldsmithh, core/src/body.rs): physique +0x70 -> list {+0x08 array,
// +0x10 count}, array {+0x08 capacity, events of 8 bytes from +0x28: {value, kind}}. Kind 6 dresses the body again.
constexpr uint32_t kRedress = 6;
struct Event {
    uint32_t value, kind;
};
struct Events {
    uintptr_t list = 0, items = 0;
    uint32_t count = 0, capacity = 0;
    int redress = -1;  // where the event already is
    uintptr_t item(uint32_t i) const { return items + i * sizeof(Event); }
};
uintptr_t queuedOn[2]{}, queuedArena = 0;  // the physiques an event was put on, kept past forgetLocation()
bool eventsAt(uintptr_t physique, Events &e) {
    uintptr_t array = 0;
    if (!loadAt(physique + 0x70, e.list) || !loadAt(e.list + 0x08, array) || !loadAt(e.list + 0x10, e.count) ||
        !loadAt(array + 0x08, e.capacity) || !e.capacity || e.capacity > 64 || e.count > e.capacity ||
        !arena.contains(array + 0x28, e.capacity * sizeof(Event)))
        return false;
    e.items = array + 0x28;
    for (uint32_t i = 0; i < e.count; ++i) {
        Event ev;
        if (!loadAt(e.item(i), ev))
            return false;
        if (ev.kind == kRedress)
            e.redress = int(i);
    }
    return true;
}
} // namespace
Redress queueRedress(int who) {
    Record r;
    uintptr_t base;
    Entry entry;
    uint32_t held = 0;
    Events e;
    const auto live = currentArena();
    if (!arena.base || live.base != arena.base || live.size != arena.size || live.mapType != arena.mapType || who < 0 || who > 1 ||
        !resolve(bound[who], who, r, base) || !loadAt(bound[who].map + sizeof(MapHeader) + bound[who].slot * sizeof(Entry), entry) ||
        !loadAt(entry.owner + sizeof(Owner), held) || !eventsAt(base - sizeof(uintptr_t), e))
        return Redress::Failed;
    const Event wanted{0, kRedress};
    Event old;
    const uint32_t at = e.redress >= 0 ? uint32_t(e.redress) : e.count;
    if (at >= e.capacity || !loadAt(e.item(at), old) || !replaceBytes(e.item(at), &old, &wanted, sizeof(wanted)))
        return Redress::Failed;
    const uint32_t count = e.count + 1;  // counted only once the event itself is in place
    if (e.redress < 0 && !replaceBytes(e.list + 0x10, &e.count, &count, sizeof(count)))
        return Redress::Failed;
    queuedOn[who] = base - sizeof(uintptr_t);
    queuedArena = arena.base;
    util::log("training: %s's body update queued (%u of %u events, held %u)", who ? "Lucia" : "Jason",
              e.redress < 0 ? count : e.count, e.capacity, held);
    return held ? Redress::Held : Redress::Queued;
}
int redressState(int who) {
    const Arena live = currentArena();
    if (who < 0 || who > 1 || !queuedOn[who] || !live.base || live.base != queuedArena)
        return -1;
    arena = live;  // forgotten during the switch; the same one is back
    uint32_t character = 0;
    Events e;
    if (!loadAt(queuedOn[who] + sizeof(uintptr_t), character) || character != characters[who] || !eventsAt(queuedOn[who], e))
        return -1;
    return e.redress >= 0 ? 1 : 0;
}
bool fitness(int who, Fitness &out) {
    out = {};
    const int id = characterId(who);
    if (id < 0)
        return false;
    auto get = [id](int which) {
        const int v = attribute(id, which);
        return sane(v) ? v : -1;
    };
    out = {get(kAttrMaxHealth), get(kAttrMaxStamina), get(kAttrMuscle), get(kAttrWeight)};
    return out.maxHealth >= 0 || out.maxStamina >= 0 || out.muscle >= 0 || out.weight >= 0;
}
#ifndef _WIN32
size_t testScannedBytes() { return testScanned; }
void setTestArena(void *data, size_t length, uintptr_t mapType) {
    forgetLocation();
    testArena = {reinterpret_cast<uintptr_t>(data), length, mapType};
}
#endif
} // namespace training
