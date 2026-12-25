// Kerosene - the parts of a body that can be shaped, by name (0.15.0): Body Shape's sliders (bodyshape.cpp), and the parts that
// addons shape on any ped (addon_bodies.inl). And a bone's number, from its name.
#pragma once
#include <cstdint>

namespace bodyshape {
enum Group { G_CHEST, G_BELLY, G_HIPS, G_LEGS, G_ARMS, G_BACK, G_COUNT };

// kind 0: a shape control; 1: fat (Body Fat moves it with the rest); 2: muscle (Body Muscle moves it with the rest).
// more / less: the game's control ids for values above and below the character's own (less 0: one input only).
struct Control { const char* key; const char* label; int group; uint32_t more, less; int kind; };
inline constexpr Control kControls[] = {
    {"chest_fat", "Chest Fat", G_CHEST, 0xFBC18785u, 0x47164EB7u, 1},
    {"chest_muscle", "Chest Muscle", G_CHEST, 0xF8CA1901u, 0, 2},
    {"breast_size", "Breast Size", G_CHEST, 0x377B0101u, 0x48F90678u, 0},
    {"breast_height", "Breast Height", G_CHEST, 0xF9BC636Eu, 0x12B6DD5Fu, 0},
    {"breast_spacing", "Breast Spacing", G_CHEST, 0xB3E7142Fu, 0x36C800C8u, 0},
    {"breast_round", "Breast Roundness", G_CHEST, 0x8A7D0C78u, 0xB2EFCB7Fu, 0},
    {"cleavage", "Cleavage", G_CHEST, 0xF9DC7B4Cu, 0xC7717EDFu, 0},
    {"chest_height", "Chest Height", G_CHEST, 0xA064C82Bu, 0x9B89A2B0u, 0},
    {"belly_fat", "Belly Fat", G_BELLY, 0xEFC858C0u, 0x74A5940Eu, 1},
    {"belly_muscle", "Belly Muscle", G_BELLY, 0x860A629Au, 0, 2},
    {"belly_round", "Belly Roundness", G_BELLY, 0xA1AEDE2Au, 0, 0},
    {"love_handles", "Love Handles", G_BELLY, 0xB0C81E7Fu, 0x9FFEC641u, 1},
    {"love_handles_muscle", "Love Handles Muscle", G_BELLY, 0x3F088CD7u, 0, 2},
    {"hip_fat", "Hip Fat", G_HIPS, 0x0978BF99u, 0x596B89F1u, 1},
    {"hip_muscle", "Hip Muscle", G_HIPS, 0xFC1AAED3u, 0, 2},
    {"hip_width", "Hip Width", G_HIPS, 0x6C83D62Bu, 0, 0},
    {"hip_height", "Hip Height", G_HIPS, 0xA64A2B22u, 0xEE16A69Cu, 0},
    {"butt_fat", "Butt Fat", G_HIPS, 0xB65F7951u, 0x1D70BFC2u, 1},
    {"butt_muscle", "Butt Muscle", G_HIPS, 0x2267FEEBu, 0, 2},
    {"butt_size", "Butt Size", G_HIPS, 0x5A502AE2u, 0, 0},
    {"thigh_fat", "Thigh Fat", G_LEGS, 0x525A6395u, 0x7636CA63u, 1},
    {"thigh_muscle", "Thigh Muscle", G_LEGS, 0x9E37DC2Eu, 0, 2},
    {"calf_fat", "Calf Fat", G_LEGS, 0x4C92B04Au, 0xB3925C52u, 1},
    {"calf_muscle", "Calf Muscle", G_LEGS, 0x798AA11Fu, 0, 2},
    {"shoulder_fat", "Shoulder Fat", G_ARMS, 0x6D8264CAu, 0xFB039566u, 1},
    {"shoulder_muscle", "Shoulder Muscle", G_ARMS, 0xAB82DA7Bu, 0, 2},
    {"upper_arm_fat", "Upper Arm Fat", G_ARMS, 0xC8A41369u, 0x5A7029E5u, 1},
    {"upper_arm_muscle", "Upper Arm Muscle", G_ARMS, 0x37657A6Bu, 0, 2},
    {"biceps", "Biceps", G_ARMS, 0xC0FD5915u, 0, 2},
    {"triceps", "Triceps", G_ARMS, 0xA981E727u, 0, 2},
    {"forearm_fat", "Forearm Fat", G_ARMS, 0x7E5F130Bu, 0x49C5AC98u, 1},
    {"forearm_muscle", "Forearm Muscle", G_ARMS, 0x33C4E1EAu, 0, 2},
    {"back_fat", "Back Fat", G_BACK, 0x722B3991u, 0xE79422CFu, 1},
    {"back_muscle", "Back Muscle", G_BACK, 0x083E8443u, 0, 2},
    {"neck_fat", "Neck Fat", G_BACK, 0x334633C1u, 0xEFC4DBFFu, 1},
    {"neck_muscle", "Neck Muscle", G_BACK, 0x97D111CFu, 0, 2},
};
inline constexpr int NC = int(sizeof kControls / sizeof kControls[0]);
inline constexpr float kCtlMin = -0.5f, kCtlMax = 1.5f;    // a control's value is kept inside this

// The game's tag of a bone: the ElfHash of its upper-case name % 0xFE8F + 0x170. Never 0, which ViceHook takes as every bone.
constexpr int boneTag(const char* name) {
    uint32_t h = 0;
    for (; *name; ++name) {
        h = (h << 4) + uint8_t(*name >= 'a' && *name <= 'z' ? *name - 32 : *name);
        const uint32_t top = h & 0xF0000000u;
        h = (h ^ (top >> 24)) & ~top;
    }
    return int(h % 0xFE8Fu) + 0x170;
}
static_assert(boneTag("SKEL_HEAD") == 0x5226 && boneTag("skel_r_forearm") == 0xD3AB && boneTag("SKEL_PELVIS") == 0xDB88 && boneTag("SKEL_SPINE_ROOT") == 0x2D31,
              "as in the game");
}  // namespace bodyshape
