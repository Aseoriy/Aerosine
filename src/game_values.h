// Kerosene - the game's live values that addons can use by name (0.15.0, addon API 1.4): one row each. addon_values.inl reads
// them and says what may be set, undo_values.inl sets them and puts the game's own back.
//
// ViceHook writes what it's given, unchecked. So a row can be set only where two things are known: which numbers the game takes,
// and that the game's own can be written back. The others say why not, for the log. Nothing says if the game keeps weather.frozen in the
// player's save.
// The names are for good: an addon asks by name. A row's place isn't.
#pragma once
#include "core.h"

#include <iterator>

namespace values {
enum class On { World, Vehicle, Ped };
// How ViceHook's number becomes the one an addon sees. Raw: times the factor.
enum class How {
    Raw,
    Is,         // 0 or 1: it isn't 0
    Picked,     // 0 or 1: a weather's number, or -1 for none
    Siren,      // 0 or 1: a state in bits
    Snow,       // -1 for any number below 0: the weather decides
    Rider,      // 0 or 1: 1 of the 5 ways a ped can sit on a motorcycle
    Gear, NextGear, TopGear,  // counted from the first forward gear, 1. Reverse is -1
    MoveSpeed,  // times the ped's own: all eight speeds of its gaits
};
struct Row {
    const char* name;
    On on;
    const char* field;  // ViceHook's
    How how = How::Raw;
    float factor = 1;
    bool whole = false;
    float low = 0, high = 0;  // what may be set
    const char* why = nullptr;  // it can only be read, because... Null: it can be set
};
constexpr float kRpm = 9.5492966f;  // radians a second to turns a minute
constexpr const char* kRewrites = "the game works it out again in every frame";
constexpr const char* kUntried = "nobody knows yet what the game does with another one";
constexpr const char* kStays = "it couldn't be given back";
constexpr const char* kSaved = "the game keeps it in the player's save";
constexpr const char* kNoSnow = "this build of the game shows nothing of it";  // tried on Vodka, 24 Dec 2026, Kerosene's own Snow too
constexpr const char* kMoveSpeed = "set ped.move_speed: it changes all of a ped's speeds together";
constexpr Row kRows[] = {
    {"vehicle.rpm", On::Vehicle, "vehicle.engine.speed", How::Raw, kRpm, false, 0, 0, kRewrites},
    {"vehicle.idle_rpm", On::Vehicle, "vehicle.engine.idle_speed", How::Raw, kRpm, false, 0, 0, kUntried},
    {"vehicle.redline_rpm", On::Vehicle, "vehicle.engine.redline_speed", How::Raw, kRpm, false, 0, 0, kUntried},
    {"vehicle.gear", On::Vehicle, "vehicle.gearbox.current_gear", How::Gear, 1, true, 0, 0, kRewrites},
    {"vehicle.next_gear", On::Vehicle, "vehicle.gearbox.target_gear", How::NextGear, 1, true, 0, 0, kRewrites},
    {"vehicle.top_gear", On::Vehicle, "vehicle.gearbox.gear_count", How::TopGear, 1, true, 0, 0, kUntried},
    {"vehicle.final_drive", On::Vehicle, "vehicle.gearbox.final_drive", How::Raw, 1, false, 0, 0, "Aerosine's own gearbox uses it. Set the gears with vehicle_handling_set"},
    {"vehicle.no_gears", On::Vehicle, "vehicle.gearbox.cvt", How::Is, 1, true, 0, 0, kUntried},
    {"vehicle.siren", On::Vehicle, "vehicle.siren.state", How::Siren, 1, true, 0, 0, "the game has a call for it: SET_VEHICLE_SIREN"},
    {"vehicle.top_speed_boost", On::Vehicle, "vehicle.top_speed_modifier", How::Raw, 1, false, 0, 100},
    {"ped.move_speed", On::Ped, "ped.locomotion.high_3", How::MoveSpeed, 1, false, 0.25f, 2.5f},
    {"ped.walk_speed", On::Ped, "ped.locomotion.high_0", How::Raw, 1, false, 0, 0, kMoveSpeed},
    {"ped.jog_speed", On::Ped, "ped.locomotion.high_1", How::Raw, 1, false, 0, 0, kMoveSpeed},
    {"ped.run_speed", On::Ped, "ped.locomotion.high_2", How::Raw, 1, false, 0, 0, kMoveSpeed},
    {"ped.sprint_speed", On::Ped, "ped.locomotion.high_3", How::Raw, 1, false, 0, 0, kMoveSpeed},
    {"ped.stays_on_bike", On::Ped, "ped.knock_off_vehicle", How::Rider, 1, true, 0, 1},
    {"weather.snow", On::World, "weather.snow_level", How::Snow, 1, false, 0, 0, kNoSnow},
    {"weather.frozen", On::World, "weather.frozen", How::Is, 1, true, 0, 1},
    {"weather.forced", On::World, "weather.forced_type", How::Picked, 1, true, 0, 0, kUntried},
    {"weather.changing", On::World, "weather.change_type", How::Picked, 1, true, 0, 0, kUntried},
    {"weather.from_save", On::World, "weather.override_type", How::Picked, 1, true, 0, 0, kSaved},
    {"weather.scripted", On::World, "weather.scripted_type", How::Picked, 1, true, 0, 0, kUntried},
    {"weather.stays", On::World, "weather.stay_after_change", How::Is, 1, true, 0, 0, kUntried},
    {"weather.letting_go", On::World, "weather.releasing", How::Is, 1, true, 0, 0, kUntried},
    {"weather.held_until", On::World, "weather.hold_until", How::Raw, 1, true, 0, 0, kUntried},
    {"weather.day_shift", On::World, "weather.day_offset", How::Raw, 1, true, 0, 0, kUntried},
    {"weather.hour_shift", On::World, "weather.time_offset", How::Raw, 24, false, 0, 0, kUntried},
    {"weather.season", On::World, "weather.season", How::Raw, 1, true, 0, 0, kSaved},
    {"weather.season_part", On::World, "weather.season_part", How::Raw, 1, true, 0, 0, kSaved},
    {"weather.season_count", On::World, "weather.season_count", How::Raw, 1, true, 0, 0, kUntried},
    {"police.heat", On::World, "police.heat_tier", How::Raw, 1, true, 0, 0, kStays},
    {"police.knows_face", On::World, "police.known_look.appearance", How::Is, 1, true, 0, 0, kStays},
    {"police.knows_clothes", On::World, "police.known_look.clothing", How::Is, 1, true, 0, 0, kStays},
    {"police.knows_car", On::World, "police.known_look.vehicle", How::Is, 1, true, 0, 0, kStays},
    {"relationship.level", On::World, "relationship.value", How::Raw, 1, true, 0, 0, kSaved},
    {"relationship.lowest", On::World, "relationship.range_low", How::Raw, 1, true, 0, 0, kSaved},
    {"relationship.highest", On::World, "relationship.range_high", How::Raw, 1, true, 0, 0, kSaved},
    {"relationship.blocked", On::World, "relationship.blocked", How::Is, 1, true, 0, 0, kSaved},
    {"carry.long_guns", On::World, "inventory.weapon_carry_limit.long", How::Raw, 1, true, 0, 0, kSaved},
    {"carry.handguns", On::World, "inventory.weapon_carry_limit.short", How::Raw, 1, true, 0, 0, kSaved},
    {"carry.special", On::World, "inventory.weapon_carry_limit.third", How::Raw, 1, true, 0, 0, kSaved},
};
constexpr int kCount = int(std::size(kRows));
constexpr const char* kBands[8] = {"ped.locomotion.low_0", "ped.locomotion.low_1", "ped.locomotion.low_2", "ped.locomotion.low_3",
                                   "ped.locomotion.high_0", "ped.locomotion.high_1", "ped.locomotion.high_2", "ped.locomotion.high_3"};

inline uint32_t hashOf(int i) {  // joaat takes capitals as small letters
    static const auto all = [] {
        struct { uint32_t h[kCount]; } a;
        for (int n = 0; n < kCount; ++n) a.h[n] = util::joaat(kRows[n].name);
        return a;
    }();
    return all.h[i];
}
inline const Row* byHash(uint32_t hash) {
    for (int i = 0; i < kCount; ++i)
        if (hashOf(i) == hash) return &kRows[i];
    return nullptr;
}
}  // namespace values
