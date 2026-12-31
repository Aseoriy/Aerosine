// Kerosene - a whole look on a ped, counted (0.15.5, #551; look_room.h says why). metaped.cpp has both.
#pragma once
#include "kerosene.h"

#include <map>

namespace metaped {
// dress (kerosene.h), and in *left what there was no room for in the build: for the caller to put on by hand once the look is on.
// spare: the items that may be left out, the first one first (none: from the end of the list).
// styles (#546): how items of the list are worn, by item, as the game's own wardrobe hands them over; the rest go on their usual way.
using Styles = std::map<uint32_t, uint32_t>;
bool dress(const Ped& p, const std::vector<uint32_t>& items, std::string* why, std::vector<uint32_t>* left, const std::vector<uint32_t>& spare = {}, const Styles& styles = {});
// A look of a model's own is on its way onto p, who wore `was` (looks.cpp). How many pieces it has isn't known before it's on, so until
// then there's no room for another one (full).
void lookComing(const Ped& p, const std::vector<Component>& was);
bool fullForNow(const Ped& p, uint32_t item = 0);  // full, but something has just gone on or come off: asked again in a moment it may not be
}  // namespace metaped
