// Mod Shop tires (0.15.5, #363): which slots hold pieces of a tire, which tires are made for which kind of vehicle, and which
// tires to repair after parts changed. Logic only, no game: for vehshop.cpp and tests/vehshop_tires_test.cpp.
//
// Read from the item data and the code of build 1.0.2.1:
//   - a set of tires is a setup of up to nine parts that belong together: the tire itself, its tread, sidewall and grip, and three
//     sizes. A piece of another set by itself doesn't match the rest;
//   - a wheel keeps its own state when parts change: burst, tire gone, and "runs on its brake disc" (set while the wheel isn't
//     there). Putting parts back changes none of it, so the wheel went on scraping the road and making sparks. The game's tire
//     repair (SET_VEHICLE_TYRE_FIXED) clears all three and sets the wheel's size again.
#pragma once
#include <cstdint>

namespace tires {

constexpr uint32_t kSets = 0x90C4FF07u, kSetsRear = 0x113E14BBu;  // joaat("tyre_presets"), joaat("tyre_presets_rear")
constexpr uint32_t kModel = 0x85BE39BEu;                          // joaat("tyres"): the tire itself
constexpr int kCount = 20;                                        // the tire numbers the game's tire natives know (0 to 19)

// Never offered on a page: each of these alone leaves a car without wheels, without tires, or with ones that don't fit.
inline bool neverOffered(uint32_t slot) {
    switch (slot) {
        case 0x975AC445u:  // wheels: a wheel's position part ("Wheel 38")
        case 0xBCBDA116u:  // tyre_remove: hides tires
        case kModel:
        case 0xCDAD26D9u:  // tyres_rear
        case 0xFD903EB7u:  // a set's three sizes
        case 0x142F3ECCu:
        case 0x9FF02482u: return true;
        default: return false;
    }
}
// Offered only as far as the game lists parts for the vehicle, never from the whole game's list: most go with one tire only.
inline bool pieceOfSet(uint32_t slot) {
    switch (slot) {
        case 0x17937B6Au:  // tyres_wall
        case 0x892F1B11u:  // tyres_tread
        case 0xE8CB93EDu:  // tyres_wall_rear
        case 0xFB87B9B9u: return true;  // tyres_tread_rear
        default: return false;
    }
}
// Slots of a wheel that aren't in the Mod Shop's Wheels & Tires group (vehicle_parts.txt doesn't name them).
inline bool wheelPart(uint32_t slot) {
    switch (slot) {
        case 0x5FBD8E4Du:  // rims
        case 0xCD3C05E8u:  // rims_rear
        case 0xBB36E0EEu:  // rims_front
        case 0xF55A8915u:  // whole wheels of some models
        case kSets:
        case kSetsRear: return true;
        default: return neverOffered(slot) || pieceOfSet(slot);
    }
}

// What a tire is made for. A car's tires go on any car, truck or buggy; the others only show on their own kind.
enum class Kind { Unknown, Road, Bicycle, Motorbike, Aircraft };
inline Kind kindOf(uint32_t model) {
    switch (model) {
        case 0: return Kind::Unknown;
        case 0x13AA41EDu: case 0x6D37131Eu: case 0xE75EF7AFu: case 0x35864086u: case 0xB3445731u: return Kind::Bicycle;
        case 0x33BC8B03u: case 0x63F59C43u: case 0x9FDFDD32u: case 0xD2D6D515u: return Kind::Motorbike;
        case 0xCB364A52u: case 0x8CC24139u: return Kind::Aircraft;
        default: return Kind::Road;
    }
}
// tyre_drift_002: it shares a size with 37 of the game's 588 rims only (every other tire here: with 525 or more), so on nearly
// every car there's nothing to show.
constexpr uint32_t kFewRims = 0x4046E992u;
// A set whose tire is `model` on a vehicle that came with `own` (0: not known, then every one but the one above).
inline bool suits(uint32_t model, uint32_t own) {
    if (model == kFewRims) return own == model;
    const Kind a = kindOf(model), b = kindOf(own);
    return a == Kind::Unknown || b == Kind::Unknown || a == b;
}

// The tires to repair once new parts are on: all of them after a change to the wheels (new tires are whole), else only the
// ones that burst with the change. Bits by tire number.
inline uint32_t toRepair(bool wheelsChanged, uint32_t burstBefore, uint32_t burstNow) {
    return wheelsChanged ? (1u << kCount) - 1 : burstNow & ~burstBefore;
}

}  // namespace tires
