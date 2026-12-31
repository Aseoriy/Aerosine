// Kerosene - Make It My Personal Vehicle: what comes next, by what the game's garage says (personal_vehicle.cpp). No game here:
// tests/personal_vehicle_test.cpp.
#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace personalVehicle {
// Numbers the game gives a registered vehicle, 0: none. equipped: the one its garage has as the lead's; tracked: the one the story follows.
struct State {
    uint32_t serial = 0;            // the vehicle you're in; 0 until the game registers it
    uint32_t equipped = 0, tracked = 0;
    uint32_t trackedBefore = 0;     // before anything was asked of the game
    bool asked = false;             // the game was asked to register it
    bool confirmed = false;         // the player said that it may take another one's place
    uint32_t sinceAskedMs = 0;
};
enum class Step { Wait, Confirm, Register, Done, Already, Another };
constexpr uint32_t kAnotherAfterMs = 1000;  // the game gets that long before another one it follows counts
inline Step next(const State& s) {
    const bool mine = s.serial && s.serial == s.equipped;
    if (mine && s.tracked == s.serial) return s.asked ? Step::Done : Step::Already;
    // The lead's, but not followed: only the game itself can change that (personal_vehicle.cpp).
    if (mine) return s.asked && s.sinceAskedMs >= kAnotherAfterMs && s.tracked && s.tracked != s.trackedBefore ? Step::Another : Step::Wait;
    if (s.asked) return Step::Wait;
    return !s.confirmed && (s.equipped || s.tracked) ? Step::Confirm : Step::Register;
}
// Whether to look again. Once the game was asked, the rounds that could read the garage count: a character switch hides it for several seconds.
constexpr uint32_t kTimeoutMs = 10000;  // to get as far as asking
constexpr uint32_t kAnswers = 20, kGiveUpMs = 30000;
inline bool goesOn(bool asked, uint32_t sinceStartMs, uint32_t sinceAskedMs, uint32_t answers) {
    return asked ? answers < kAnswers && sinceAskedMs < kGiveUpMs : sinceStartMs < kTimeoutMs;
}
// The one before was in the lead's garage and isn't any more.
inline bool lost(uint32_t had, const std::vector<uint32_t>& before, const std::vector<uint32_t>& after) {
    const auto in = [had](const std::vector<uint32_t>& v) { return std::find(v.begin(), v.end(), had) != v.end(); };
    return had && in(before) && !in(after);
}
}  // namespace personalVehicle
