// Mod Shop tires (src/vehshop_tires.h, 0.15.5: #363).
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\vehshop_tires_test.cpp /Fe:build\vehshop_tires_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/vehshop_tires_test.cpp -o build/vehshop_tires_test
#include "../src/vehshop_tires.h"

#include <cstdio>
#include <initializer_list>

static int g_fail = 0, g_pass = 0;
#define CHECK(c, what) do { if (c) ++g_pass; else { ++g_fail; std::printf("FAIL: %s\n", what); } } while (0)

static uint32_t joaat(const char* s) {
    uint32_t h = 0;
    for (; *s; ++s) { h += uint8_t(*s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11;
    return h + (h << 15);
}

int main() {
    using tires::Kind;
    // The hashes are the game's names.
    CHECK(joaat("tyre_presets") == tires::kSets && joaat("tyre_presets_rear") == tires::kSetsRear && joaat("tyres") == tires::kModel, "slot names");
    for (const char* s : {"wheels", "tyre_remove", "tyres", "tyres_rear"}) CHECK(tires::neverOffered(joaat(s)), s);
    for (const char* s : {"tyres_wall", "tyres_tread", "tyres_wall_rear", "tyres_tread_rear"}) CHECK(tires::pieceOfSet(joaat(s)) && !tires::neverOffered(joaat(s)), s);
    for (const char* s : {"tyre_presets", "tyre_presets_rear", "rims", "tyres_performance", "wheel_size", "bumper_f"})
        CHECK(!tires::neverOffered(joaat(s)) && !tires::pieceOfSet(joaat(s)), s);
    for (const char* s : {"wheels", "tyres", "tyres_tread_rear", "rims", "rims_rear", "rims_front", "tyre_presets", "tyre_presets_rear"})
        CHECK(tires::wheelPart(joaat(s)), s);
    CHECK(!tires::wheelPart(joaat("bumper_f")) && !tires::wheelPart(joaat("engine")), "a bumper and an engine are no part of a wheel");

    for (const char* s : {"tyre_bicycle_bmx_001", "tyre_bicycle_fat_001", "tyre_bicycle_hybrid_001", "tyre_bicycle_mountain_001", "tyre_bicycle_road_001"})
        CHECK(tires::kindOf(joaat(s)) == Kind::Bicycle, s);
    for (const char* s : {"tyre_motorbike_001", "tyre_motorbike_american_001", "tyre_motorbike_offroad_001", "tyre_motorbike_vintage_001"})
        CHECK(tires::kindOf(joaat(s)) == Kind::Motorbike, s);
    CHECK(tires::kindOf(joaat("tyre_aircraft_001")) == Kind::Aircraft, "aircraft");
    for (const char* s : {"tyre_car_001", "tyre_race_001", "tyre_drift_001", "tyre_quad_offroad_005", "tyre_monster_002", "tyre_truck_001", "tyre_tractor_001"})
        CHECK(tires::kindOf(joaat(s)) == Kind::Road, s);

    const uint32_t car = joaat("tyre_lowpro_001"), race = joaat("tyre_race_001"), bmx = joaat("tyre_bicycle_bmx_001"), moto = joaat("tyre_motorbike_001");
    CHECK(tires::suits(race, car) && tires::suits(joaat("tyre_monster_001"), car), "a car takes a car's and a monster truck's tires");
    CHECK(!tires::suits(bmx, car) && !tires::suits(moto, car) && !tires::suits(joaat("tyre_aircraft_001"), car), "not a bicycle's, a motorbike's or an aircraft's");
    CHECK(tires::suits(moto, moto) && !tires::suits(car, moto) && !tires::suits(bmx, moto), "a motorbike takes a motorbike's");
    CHECK(joaat("tyre_drift_002") == tires::kFewRims && !tires::suits(tires::kFewRims, car) && !tires::suits(tires::kFewRims, 0) &&
          tires::suits(tires::kFewRims, tires::kFewRims) && tires::suits(joaat("tyre_drift_001"), car), "the drift tire for a few rims only: where it came with the car");
    CHECK(tires::suits(bmx, 0) && tires::suits(0, car), "not known: offered");

    CHECK(tires::toRepair(true, 0, 0) == 0xFFFFFu && tires::toRepair(true, 0x3, 0x3) == 0xFFFFFu, "new tires: all of them");
    CHECK(tires::toRepair(false, 0x1, 0x5) == 0x4u, "another part: only the one that burst with it");
    CHECK(tires::toRepair(false, 0x1, 0x1) == 0 && tires::toRepair(false, 0, 0) == 0, "a tire that was shot stays shot");

    std::printf("vehshop_tires_test: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
