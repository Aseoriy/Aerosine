// Kerosene - TTPF picture reader: one texture of GTA VI's loose RDS5 texture stores (data\ttdb\ui\ttdb_ui.ttpf, the
// UI pictures such as GRID_SML_L_VEH_<MODEL>, the vehicle pictures), decoded in memory to BGRA pixels.
//
// open() reads the store's header, chunk table and ETPF texture index once (~335 KB for ttdb_ui.ttpf) and keeps the
// file open for reading (shared). decode() reads only the chunk(s) of one texture (~100 KB, one read), unpacks them
// (stored, zlib, or BCPack BC7), detiles the Gfx10 layout and decodes level 0 (BC7 or BC1) to pixels. Nothing is
// written to disk. A corrupt or unexpected store fails with a reason, it never reads out of bounds.
//
// The BCPack BC7 entropy decoder, the Gfx10 tiling and the BC7/BC1 block decoding are a C++ port of bcpack-rs by
// Ahmet Dedeler (https://github.com/Ahmet-Dedeler/bcpack-rs, MIT OR Apache-2.0); the rANS model tables come from
// Microsoft's silicon-rans (MIT). Notices in ttpf.cpp.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ttpf {

// Pixels as 0xAARRGGBB, i.e. B, G, R, A in memory, row-major, width * height entries. Straight (not premultiplied)
// alpha; the vehicle pictures are opaque.
struct Picture {
    int width = 0, height = 0;
    std::vector<uint32_t> bgra;
};

// Opens the store and reads its index. Call once (later calls return true while it is open). Thread-safe.
bool open(const std::wstring& path, std::string* why);
bool isOpen();

// A texture's key: the low 64 bits of MurmurHash3_x64_128 (seed 0) of the lower-case name (ASCII lower-casing).
uint64_t name64(const std::string& name);

// True if the open store has a texture with this key.
bool has(uint64_t key);

// Level 0 of one texture, decoded, optionally box-filtered down by an integer factor (1 = full size, 2 = half each
// way, ...). Thread-safe: may run on a worker thread while other threads call has() or decode().
bool decode(uint64_t key, Picture* out, int downscale, std::string* why);

// A zlib stream's first size bytes (kitfiles.cpp). False: damaged, or shorter than that.
bool inflate(const uint8_t* from, size_t n, uint8_t* to, size_t size);

// One piece of the store's file that a texture is in, and what the game holds once it has read it (tiled, not packed).
struct Piece {
    uint64_t offset = 0;               // in the file
    uint32_t stored = 0, padding = 0;  // its bytes there, with the padding at its end
    std::vector<uint8_t> bytes;
};
// The pieces of texture KEY with another picture in it, for ViceHook's textureSwapAdd: BLOCKS has the BC1 blocks (8 bytes each) of
// all its levels, the biggest first, row by row. The texture must be a BC1 one of WIDTH x HEIGHT with LEVELS levels. What shares a
// piece with it stays as it is. The file is only read. Thread-safe.
bool repaint(uint64_t key, int width, int height, int levels, const uint64_t* blocks, std::vector<Piece>* out, std::string* why);

}  // namespace ttpf
