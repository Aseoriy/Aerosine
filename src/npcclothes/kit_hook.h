// Kerosene - NPC Clothing: the game's clothing definition lookup (compiled with C++23 for SafetyHook).
#pragma once
#include <cstdint>

namespace kitHook {
struct Entry { uint32_t item; uint8_t sides; const void* definition; };
// The definitions the lookup falls back to when the game has none for an item. Sorted by item; the array and what it points at stay
// for good. False: the lookup couldn't be hooked.
bool install(uintptr_t gameBase, const Entry* entries, int count, const uint32_t* pieces, int pieceCount);
// Texts of our own: the game's text lookup answers these keys (none of them its own) with them, German when the game speaks it, else
// English. Sorted by key; the array and the texts stay for good.
struct Text { uint32_t key; const char* en; const char* de; };
bool addTexts(uintptr_t gameBase, const Text* texts, int count);
// The same for a few names of our own menus, with or without the ones above. False: the text lookup isn't hooked, the game would show the key.
bool addMenuTexts(uintptr_t gameBase, const Text* texts, int count);
const char* textState();  // what the text lookup's hook went on, or why there's none, for the log
void remove();
bool forSale();  // the game's unlock list answers for them too
uint32_t answered();  // how many lookups were answered from here
}  // namespace kitHook
