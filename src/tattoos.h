// Kerosene - tattoos (0.15.5): what one is, where it sits, which can't be worn together, and putting one on or taking it off for good.
// Used by Tattoo Anywhere (here_tattoo*.cpp), the Wardrobe's Remove Tattoos page and what puts a lead's clothes back.
#pragma once
#include "kerosene.h"

#include <functional>
#include <string>
#include <vector>

namespace tattoos {
bool is(uint32_t cat);                // a tattoo's slot
bool bodyArt(uint32_t cat);           // or a piercing's or the grillz'
std::string place(uint32_t cat);      // the slot's name without "tattoo" ("backfull"), "": not known
std::string placeText(uint32_t cat);  // the same in the menu's language: "Upper Arm, left"
uint32_t slotOf(uint32_t item);       // the slot an item goes to, 0: not known
bool conflicts(uint32_t cat, std::vector<uint32_t>* slots);  // the slots the game doesn't wear together with cat, cat itself too; false: not known

bool clash(uint32_t item, uint32_t other);  // the game doesn't wear these two together: its table, or it was seen taking one off for the other
bool samePart(uint32_t cat, uint32_t other);  // both on the back, the left arm, ...

struct State { bool on = false, owned = false, equipped = false; };  // on the body; in the inventory; marked worn there
bool state(const Ped& p, uint32_t item, State* out);  // false: couldn't be read

// What the player took off or put on since the shop menu opened: what puts things back afterwards asks it. Kept until their clothes are back.
void tookOff(int lead, uint32_t item);
void putOnNow(int lead, uint32_t item);
bool isOff(int lead, uint32_t item);
std::vector<uint32_t> onNow(int lead);
void forget(int lead);

// In the middle of a new look what's on a body can be read by half: true then. Set by who knows (here_tattoo_remove.cpp), or empty.
extern bool (*unsettled)();

// Worker fiber. still: asked before each step, false stops. The item stays the player's in both: only worn or not worn.
struct Done { bool ok = false; std::vector<uint32_t> off; std::string why; };
Done remove(const Ped& p, uint32_t item, const std::function<bool()>& still);
Done wear(const Ped& p, uint32_t item, const std::function<bool()>& still);  // off: the ones that made room for it
// One that went off with a purchase, on again. The game takes another one off for it: that one, the newer, wins, and item is off for good.
Done giveBack(const Ped& p, uint32_t item, const std::function<bool()>& still);
// After the game itself put item on: what can't be worn together with it comes off, as with a bought one.
Done makeRoom(const Ped& p, uint32_t item, const std::function<bool()>& still);
}  // namespace tattoos

namespace wardrobe {
// Tattoo Anywhere has you undressed: what of w covers you and wasn't on as the menu opened (the menu's own pants). Empty: nothing, or not known.
std::vector<uint32_t> shopExtras(const std::vector<metaped::Worn>& w);
void shopNoteExtras(const std::vector<uint32_t>& items);  // on you, put there by the menu: never kept
}
