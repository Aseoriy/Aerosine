// Kerosene - the game's ped kit files (packs.rpf), read from the player's own copy of the game (kitfiles.cpp).
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace kitFiles {
// The passers-by's pieces and their definitions, in one block (npcclothes.cpp says how it's laid out): list is src\npcclothes\list.bin (which pieces, and which definitions out of
// which kit file), game the game's folder, image where the game's executable is in memory (its keys and its AES are used from there),
// False with a reason: nothing was made. Reads only; under a second from an SSD, on a thread of its own.
bool make(const std::wstring& game, uintptr_t image, const uint8_t* list, size_t size, const std::atomic<bool>& stop,
          std::vector<uint8_t>* out, std::string* why);
}  // namespace kitFiles
