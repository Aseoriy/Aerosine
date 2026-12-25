// The markers on the game's own map and minimap: the next gate, the one after it, and the ghost.
#pragma once
#include "track.h"

namespace marks {
void show(const Gate& next, const Gate* after);  // after: null when next is the last one
void ghost(P3 where);
void hideGhost();
void hide();
void forget();  // Turn Everything Off has removed them: their numbers mean nothing any more
}  // namespace marks
