// Kerosene - Tattoo Anywhere: where a tattoo or a piercing sits, for its camera (here_tattoo_views.cpp).
#pragma once
#include "here.h"

#if defined(_WIN32) && defined(_MSC_VER)
namespace nativeWardrobe {
struct TatView { int from = 0, to = 0; float at = 0.5f; float az = 0.f, pitch = -6.f, dist = 1.f; };  // a point between two bones; az: round you, 0 front, 90 your left
constexpr int kBHead = 21030, kBNeck = 14283, kBPelvis = 56200;
constexpr TatView kTatWhole = {kBPelvis, kBNeck, 0.6f, 0.f, -4.f, 1.9f};  // nothing chosen yet
struct TatPose { uint32_t dict, clip; };
std::string tatPlace(uint32_t slot);       // the slot's name without "tattoo", empty: no tattoo's, or not known
bool tatUnnamed(uint32_t slot);            // a tattoo's, but its name isn't known
TatView tatView(const std::string& place);
TatPose tatPose(const std::string& place);  // clip 0: none needed
TatView pierceView(const std::string& name);
}  // namespace nativeWardrobe
#endif
