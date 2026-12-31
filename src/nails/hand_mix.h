// Kerosene - several clips at once on one figure, each held at its own place with its own share: what the nail salon does with the
// customer's left hand (hand_mix.cpp).
#pragma once
#include <cstdint>

namespace handMix {
constexpr int kClips = 4;  // the resting pose, then the turning clips: middle, high, low
struct Part { float place, share; };
bool install(uintptr_t gameBase);  // false: not on this build
void remove();
// A clip is recognised by the odd place it is held at: played once at learnAt(i), then known. The figure to be moved holds clip 0 at kHost.
constexpr float kHost = 0.85173f;
constexpr float learnAt(int clip) { return 0.41037f + 0.01f * float(clip); }
bool knows(int clip);
void forget();                          // the clips may be gone from memory: learn them anew
void set(const Part (&parts)[kClips]);  // shares add up to 1
void off();                             // clip 0 alone, as played
unsigned shown();                       // frames mixed so far
}  // namespace handMix
