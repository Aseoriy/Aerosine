// Kerosene - another picture in a texture of the game's picture file (ttpf.h's repaint): on a small file made here.
//
//   cl /std:c++17 /EHsc /MT /utf-8 /W4 tests\ttpf_repaint_test.cpp
#include "../src/ttpf.cpp"

#include <filesystem>
#include <fstream>

static int g_checks = 0, g_failed = 0;
static void check(bool ok, const char* what) {
    ++g_checks;
    if (!ok) ++g_failed, printf("FAILED: %s\n", what);
}
static void put32(std::vector<uint8_t>& f, size_t at, uint32_t v) { memcpy(&f[at], &v, 4); }

int main() {
    using namespace ttpf;
    constexpr uint64_t kKey = 77;
    constexpr size_t kPage = 4096, kPages = 14;  // one of a neighbour, the texture's ten, three more of neighbours
    std::vector<uint8_t> held(kPages * kPage);
    for (size_t i = 0; i < held.size(); ++i) held[i] = uint8_t(i * 7 + i / 251);
    // Three pieces, not packed: pages 0-3, 4-11, 12-13, and the last entry is the end.
    const size_t starts[] = {0, 4, 12, 14};
    std::vector<uint8_t> file(0x100 + held.size() + 0x100);
    memcpy(file.data(), "RDS5", 4), put32(file, 4, 4), put32(file, 16, uint32_t((0x100 + held.size()) >> 8));
    for (size_t i = 0; i < 4; ++i) {
        put32(file, 0x18 + 8 * i, uint32_t((0x100 + starts[i] * kPage) >> 8) | uint32_t(starts[i] & 3) << 30);
        put32(file, 0x1C + 8 * i, uint32_t(starts[i] >> 2));
    }
    memcpy(&file[0x100], held.data(), held.size());
    const size_t etpf = 0x100 + held.size();
    memcpy(&file[etpf], "ETPF", 4), put32(file, etpf + 8, 1);
    put32(file, etpf + 16, 0x103fc0ff), put32(file, etpf + 20, 0x02200239), put32(file, etpf + 24, 1);  // 256 x 256, BC1, two levels, at page 1
    memcpy(&file[etpf + 32], &kKey, 8);

    const auto path = std::filesystem::temp_directory_path() / ("kero_repaint_" + std::to_string(GetCurrentProcessId()) + ".ttpf");
    const auto use = [&](const std::vector<uint8_t>& f) {
        if (isOpen()) fileClose(), g_open = false;
        std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(f.data()), std::streamsize(f.size()));
        std::string why;
        const bool ok = open(path.wstring(), &why);
        if (!ok) printf("%s\n", why.c_str());
        return ok;
    };
    check(use(file), "the file opens");

    // A color of its own for each 4 x 4 block
    const auto color = [](size_t x, size_t y, bool small) { return uint16_t((x & 31) << 11 | (y & 63) << 5 | (small ? 31 : (x >> 5) * 8 + (y >> 4))); };
    std::vector<uint64_t> blocks;
    for (size_t y = 0; y < 64; ++y) for (size_t x = 0; x < 64; ++x) blocks.push_back(color(x, y, false));
    for (size_t y = 0; y < 32; ++y) for (size_t x = 0; x < 32; ++x) blocks.push_back(color(x, y, true));
    std::vector<Piece> pieces;
    std::string why;
    check(!repaint(78, 256, 256, 2, blocks.data(), &pieces, &why) && pieces.empty(), "a texture that isn't there");
    check(!repaint(kKey, 256, 256, 1, blocks.data(), &pieces, &why) && !repaint(kKey, 128, 128, 2, blocks.data(), &pieces, &why) && pieces.empty(), "one of another size");
    check(repaint(kKey, 256, 256, 2, blocks.data(), &pieces, &why) && pieces.size() == 2, "the two pieces it's in");
    if (pieces.size() == 2) {
        check(pieces[0].offset == 0x100 && pieces[0].stored == 4 * kPage && pieces[0].bytes.size() == 4 * kPage && pieces[1].offset == 0x100 + 4 * kPage && pieces[1].bytes.size() == 8 * kPage, "where they are");
        check(!memcmp(pieces[0].bytes.data(), held.data(), kPage) && !memcmp(pieces[1].bytes.data() + 7 * kPage, &held[11 * kPage], kPage), "the neighbours' bytes stay");
        auto now = file;
        for (const Piece& p : pieces) memcpy(&now[size_t(p.offset)], p.bytes.data(), p.bytes.size());
        check(use(now), "the file with it opens");
        Picture pic;
        bool same = decode(kKey, &pic, 1, &why) && pic.width == 256;
        for (size_t y = 0; same && y < 256; ++y)
            for (size_t x = 0; same && x < 256; ++x) {
                uint32_t want[16];
                const uint64_t b = blocks[y / 4 * 64 + x / 4];
                bc1Block(reinterpret_cast<const uint8_t*>(&b), want);
                same = pic.bgra[y * 256 + x] == want[0];
            }
        check(same, "read back as the game's pictures are: ours");
        // The small level, told apart by its own colors: each of its blocks is there once
        std::vector<uint8_t> tiled(&now[0x100 + kPage], &now[0x100 + 3 * kPage]);
        std::vector<uint64_t> found(1024), wanted(blocks.begin() + 4096, blocks.end());
        memcpy(found.data(), tiled.data(), tiled.size());
        std::sort(found.begin(), found.end()), std::sort(wanted.begin(), wanted.end());
        check(found == wanted, "the small level too");
    }
    fileClose();
    std::filesystem::remove(path);
    printf("ttpf_repaint_test: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed != 0;
}
