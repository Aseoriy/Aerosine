// Kerosene - the game's ped kit files (packs.rpf), read from the player's own copy of the game.
// The passers-by's clothes, hair and tattoos are defined in 2,700 kit files, one or more for each ped model. Kerosene ships none of that:
// it carries a list (src\npcclothes\list.bin: numbers, and names and colours of its own) and takes the definitions the list asks for out of
// the player's own packs.rpf at each start (npcclothes.cpp puts them into the game's tables).
//
// How an RPF9 archive is built (header, table of contents, ciphers, chunks) is from vicerpf's docs/FORMAT.md and core/src/rpf.rs by Ethan
// Aldrich (https://github.com/0x000NULL/vicerpf, MIT; release/THIRD-PARTY.txt). No key is in here: the game's own AES functions do the work,
// with the keys in the running game.
//
// The list: unpacked size (u32), then a zlib stream of: pieces, definitions, kit files, names, bytes of text (u32 each); the pieces (28 bytes
// each, as npcclothes.cpp describes them); the kit files' names (u64) and how many definitions each gives (u16); the definitions' items (u32), in that
// order; their bodies (u8); the names' index (12 bytes each) and texts. Each table is stored byte by byte: all first bytes, all second ones...
#include "kitfiles.h"

#ifdef _MSC_VER  // not in the simulator: only npcclothes.cpp needs it
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <thread>
#include <unordered_map>

#include "ttpf.h"

namespace kitFiles {
namespace {
// Game build 1.0.2.1 (npcclothes.cpp checks it).
constexpr uintptr_t kDecrypt = 0x5642C50, kEncrypt = 0x56437C0;  // one AES-256 block: (from, to, round keys)
constexpr uintptr_t kKeys = 0x66E5900;                           // {u64 id << 32 | kind << 24, key, u64 length}
constexpr int kKeyCount = 24;
constexpr uintptr_t kTocIv = 0x62FD470;
constexpr uint32_t kTocKey = 0x10000001, kForDecrypt = 0x4E3B9B8E, kForEncrypt = 0x2718CE5D;
constexpr uint64_t kKitArchive = 0xF06B207FE115DD02;  // in packs.rpf: the ped kit files

using Bytes = std::vector<uint8_t>;
using BlockFn = void (*)(const uint8_t*, uint8_t*, const uint8_t*);
constexpr uint8_t kBlockStart[] = {0x48, 0x89, 0x5C, 0x24, 0x08, 0x48, 0x89, 0x6C, 0x24, 0x10};  // how both functions begin

struct Error { std::string text; };
[[noreturn]] void fail(const char* text) { throw Error{text}; }

template <typename T> T get(const Bytes& b, uint64_t at) {
    if (at > b.size() || b.size() - at < sizeof(T)) fail("a table points outside its file");
    T v;
    memcpy(&v, b.data() + at, sizeof v);
    return v;
}
void put(Bytes& b, size_t at, uint64_t v) {
    if (at > b.size() || b.size() - at < 8) fail("a value outside its object");
    memcpy(b.data() + at, &v, 8);
}
constexpr uint64_t up(uint64_t v, uint64_t to) { return (v + to - 1) / to * to; }

const uint8_t* roundKeys(uintptr_t image, uint32_t id, uint32_t use) {
    for (int i = 0; i < kKeyCount; ++i) {
        uint64_t k[3];
        memcpy(k, reinterpret_cast<const void*>(image + kKeys + 24 * i), sizeof k);
        if (k[0] != (uint64_t(id) << 32 | 2u << 24) || k[2] != 4340) continue;
        const auto* key = reinterpret_cast<const uint8_t*>(k[1]);
        uint32_t magic;
        memcpy(&magic, key, 4);
        if (magic == use) return key + 4;
    }
    fail("the game doesn't have the archive's key");
}
void cbc(uintptr_t image, uint32_t key, const uint8_t* iv, Bytes& b, uint64_t from, uint64_t to) {
    if (from > to || to > b.size() || (to - from) % 16) fail("the archive's table of contents isn't as expected");
    const uint8_t* keys = roundKeys(image, key, kForDecrypt);
    uint8_t last[16], in[16], out[16];
    memcpy(last, iv, 16);
    for (uint64_t at = from; at < to; at += 16) {
        memcpy(in, &b[at], 16);
        reinterpret_cast<BlockFn>(image + kDecrypt)(in, out, keys);
        for (int i = 0; i < 16; ++i) b[at + i] = uint8_t(out[i] ^ last[i]);
        memcpy(last, in, 16);
    }
}
struct Cipher { uint32_t key = 0; uint8_t iv[16]; uint64_t head, on, off, tail; };
void ctr(uintptr_t image, const Cipher& c, uint8_t* d, uint64_t n) {
    const uint8_t* keys = roundKeys(image, c.key, kForEncrypt);
    const auto span = [&](uint64_t from, uint64_t to) {
        uint8_t count[16], mask[16];
        for (uint64_t at = from; at < to;) {
            uint64_t add = at / 16;  // the first value, a big-endian number, and the block's
            memcpy(count, c.iv, 16);
            for (int i = 15; i >= 0 && add; --i) {
                add += count[i];
                count[i] = uint8_t(add);
                add >>= 8;
            }
            reinterpret_cast<BlockFn>(image + kEncrypt)(count, mask, keys);
            for (const uint64_t end = std::min(to, (at / 16 + 1) * 16); at < end; ++at) d[at] ^= mask[at % 16];
        }
    };
    const uint64_t head = std::min(c.head, n), end = std::max(n > c.tail ? n - c.tail : 0, head);
    span(0, head);
    for (uint64_t at = head; c.on && at < end; at += c.on + c.off) span(at, std::min(at + c.on, end));
    span(end, n);
}

struct File {
    HANDLE h = INVALID_HANDLE_VALUE;
    ~File() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }
    Bytes read(uint64_t at, uint64_t n) const {
        if (n > (256u << 20)) fail("an entry of the archive is too large");
        Bytes b(static_cast<size_t>(n));
        OVERLAPPED o{};
        o.Offset = DWORD(at);
        o.OffsetHigh = DWORD(at >> 32);
        DWORD got = 0;
        if (!ReadFile(h, b.data(), DWORD(n), &got, &o) || got != n) fail("the archive couldn't be read");
        return b;
    }
};
class Archive {
public:
    Archive(const File& file, uint64_t base, uintptr_t image) : file_(file), base_(base), image_(image) {
        toc_ = file.read(base, 0x40);
        if (memcmp(toc_.data(), "9FPR", 4) || get<uint16_t>(toc_, 0x18) != 0x7A00) fail("not an archive of this game version");
        toc_ = file.read(base, get<uint32_t>(toc_, 4));
        const uint64_t dirs = get<uint16_t>(toc_, 0x1A), end = get<uint32_t>(toc_, 8), data = 0x40 + up(dirs * 8, 16), size = get<uint32_t>(toc_, 0x1C);
        width_ = get<uint8_t>(toc_, 0x2C);
        if (get<uint8_t>(toc_, 0x2E) != 9 || !(get<uint8_t>(toc_, 0x2D) & 1) || (width_ != 1 && width_ != 2 && width_ != 4)) fail("the archive's table of contents isn't as expected");
        const uint64_t mid = data + size - get<uint32_t>(toc_, 0x30);
        cbc(image, kTocKey, reinterpret_cast<const uint8_t*>(image + kTocIv), toc_, 0x40, mid);
        for (uint64_t i = 0; i < dirs; ++i) {
            if (get<uint16_t>(toc_, 0x40 + i * 8) != 1) continue;  // the key of the rest
            const uint64_t at = data + get<uint32_t>(toc_, 0x44 + i * 8);
            uint8_t iv[16];
            for (int k = 0; k < 16; ++k) iv[k] = get<uint8_t>(toc_, at + 6 + k);
            const uint32_t key = get<uint32_t>(toc_, at);
            cbc(image, key, iv, toc_, mid, end);
            cbc(image, key, iv, toc_, end, toc_.size());
            break;
        }
        const uint64_t columns = get<uint16_t>(toc_, 0x20), trailer = get<uint16_t>(toc_, 0x22);
        count_ = get<uint32_t>(toc_, 0x24);
        if (trailer > columns) fail("the archive's table of contents isn't as expected");
        main_ = columns - trailer;
        const uint64_t at = up(data + size, 16);
        rows_ = up(at + columns * 24, width_);
        values_ = up(rows_ + main_ * count_ * width_, 8);
        for (uint64_t i = 0; i < main_; ++i)  // the trailer's columns aren't needed
            columns_[get<uint64_t>(toc_, at + i * 24)] = {i, get<uint32_t>(toc_, at + i * 24 + 12), get<uint16_t>(toc_, at + i * 24 + 16)};
        for (uint32_t i = 0; i < count_; ++i)
            if (const uint64_t v = value(i, 0x73BCB72DCE74F11F)) names_.emplace(get<uint64_t>(toc_, v), i);
    }
    // Where an archive inside this one begins.
    uint64_t nested(uint64_t name) const {
        for (auto [i, end] = names_.equal_range(name); i != end; ++i) {
            const Place p = place(i->second);
            if (p.type == 0) return base_ + p.offset;
        }
        fail("packs.rpf doesn't have the kit files");
    }
    Bytes read(uint64_t name) const {
        const auto i = names_.find(name);
        if (i == names_.end()) fail("a kit file is missing");
        const Place p = place(i->second);
        Bytes b = file_.read(base_ + p.offset, p.stored);
        struct Chunk { uint64_t stored, pad, size; int codec; };
        std::vector<Chunk> chunks;
        uint64_t all = 0, size = 0;
        if (const uint64_t v = value(i->second, 0xE0C12D7A5D4884C5)) {
            const uint64_t table = v + get<uint32_t>(toc_, v);
            const int n = get<uint16_t>(toc_, v + 4), form = get<uint8_t>(toc_, v + 7);
            for (int k = 0; k < n; ++k) {
                const uint64_t d = get<uint64_t>(toc_, table + 8 * k);
                Chunk c{};
                if (form == 2) c = {(d >> 28 & 0xFFFFFF0), d >> 58 & 15, (d & 0xFFFFFF) << 4, int(d >> 62)};
                else if (form == 3) c = {0x10000 - (d >> 16 & 0xFFFF) + (d >> 16 & 15), d >> 16 & 15, 0x10000 - (d & 0xFFFF), int(d >> 60 & 3)};
                else if (form == 4) c = {(d >> 24 & 0xFFFFFF0), d >> 52 & 15, d & 0xFFFFFFF, int(d >> 56 & 3)};
                else fail("a kit file is packed in a way this doesn't know");
                all += c.stored;
                size += c.size;
                chunks.push_back(c);
            }
        }
        if (all > b.size() || size > (256u << 20)) fail("a kit file's chunks aren't as expected");
        uint64_t at = chunks.empty() ? 0 : b.size() - all;
        if (const uint64_t v = value(i->second, 0x286030A358A789FB)) {
            Cipher c;
            c.key = get<uint32_t>(toc_, v);
            for (int k = 0; k < 16; ++k) c.iv[k] = get<uint8_t>(toc_, v + 6 + k);
            c.head = get<uint64_t>(toc_, v + 24);
            c.on = get<uint64_t>(toc_, v + 32);
            c.off = get<uint64_t>(toc_, v + 40);
            c.tail = get<uint64_t>(toc_, v + 48);
            ctr(image_, c, b.data() + at, b.size() - at);
        }
        if (chunks.empty()) return b;
        Bytes out(static_cast<size_t>(size));
        size = 0;
        for (const Chunk& c : chunks) {
            const uint64_t n = c.stored - c.pad;  // stored: with the padding
            if (c.codec == 0 && n >= c.size) memcpy(out.data() + size, b.data() + at, size_t(c.size));
            else if (c.codec != 3 || !ttpf::inflate(b.data() + at, size_t(n), out.data() + size, size_t(c.size))) fail("a kit file couldn't be unpacked");
            at += c.stored;
            size += c.size;
        }
        return out;
    }

private:
    struct Column { uint64_t index, offset, stride; };
    struct Place { uint64_t offset, stored; int type; };
    uint64_t value(uint32_t entry, uint64_t column) const {  // where it is in toc_, 0: it has none
        const auto c = columns_.find(column);
        if (c == columns_.end()) return 0;
        const uint64_t at = rows_ + (entry * main_ + c->second.index) * width_;
        const uint64_t none = (1ull << (8 * width_)) - 1, i = width_ == 1 ? get<uint8_t>(toc_, at) : width_ == 2 ? get<uint16_t>(toc_, at) : get<uint32_t>(toc_, at);
        return i == none ? 0 : values_ + c->second.offset + i * c->second.stride;
    }
    Place place(uint32_t entry) const {
        constexpr uint64_t k40 = (1ull << 40) - 1;
        if (const uint64_t v = value(entry, 0xBA180AFB232D1B4B)) return {uint64_t(get<uint32_t>(toc_, v + 12)) << 4, uint64_t(get<uint32_t>(toc_, v + 8)) << 4, get<uint8_t>(toc_, v + 16)};
        if (const uint64_t v = value(entry, 0x33F70DFAF2C50989)) return {(get<uint64_t>(toc_, v) & k40) << 4, (get<uint64_t>(toc_, v + 8) & k40) << 4, get<uint8_t>(toc_, v + 5)};
        if (const uint64_t v = value(entry, 0x4EAA16DD829995BC)) return {uint64_t(get<uint32_t>(toc_, v + 4)) << 4, uint64_t(get<uint32_t>(toc_, v)) << 4, get<uint8_t>(toc_, v + 14)};
        fail("an entry of the archive has no place");
    }
    const File& file_;
    uint64_t base_;
    uintptr_t image_;
    Bytes toc_;
    uint64_t width_ = 0, main_ = 0, rows_ = 0, values_ = 0;
    uint32_t count_ = 0;
    std::unordered_map<uint64_t, Column> columns_;
    std::multimap<uint64_t, uint32_t> names_;
};

// One kit file: tables of its structures (by hash: size, members) and its blocks (which structure, bytes, where); a pointer is a block's
// number and an offset into it (format: research/wardrobe/NOTES.md). A definition is copied out with everything it points at, the pointers
// as offsets into the blob.
constexpr uint32_t kDefinition = 0xF795E8BA, kDefinitionSize = 88;
// structures the game casts through a vtable: their number (from 1) goes where it belongs (npcclothes.cpp has the vtables)
constexpr uint32_t kTyped[] = {0x2513F6BA, 0x31266ED5, 0x3D780B74, 0x2BD0EE02, 0x4423F0A2, 0xA3032342, 0x4FD63332};
struct Part {  // what one kit file gives
    Bytes blob;
    std::vector<uint32_t> pointers, typed, at;  // offsets in the blob; at: the definitions, in the list's order
};
class Kit {
public:
    explicit Kit(Bytes b) : b_(std::move(b)) {
        const uint64_t structs = offset(0x28), blocks = offset(0x38);
        for (int i = 0, n = get<uint16_t>(b_, 0x48); i < n; ++i) {
            const uint64_t e = structs + 32 * i;
            Struct s{get<uint32_t>(b_, e + 24), {}};
            const uint64_t members = offset(e + 16);
            for (int k = 0, m = get<uint16_t>(b_, e + 30); k < m; ++k) {
                const uint64_t q = members + 16 * k;
                s.members.push_back({get<uint32_t>(b_, q), get<uint32_t>(b_, q + 4), get<uint32_t>(b_, q + 12), get<uint8_t>(b_, q + 8)});
            }
            structs_.emplace(get<uint32_t>(b_, e), std::move(s));
        }
        for (int i = 0, n = get<uint16_t>(b_, 0x4C); i < n; ++i)
            blocks_.push_back({get<uint32_t>(b_, blocks + 16 * i), get<uint32_t>(b_, blocks + 16 * i + 4), offset(blocks + 16 * i + 8)});
    }
    Part take(const uint32_t* items, int count) const {
        std::unordered_map<uint32_t, uint64_t> where;
        for (const Block& b : blocks_)
            for (uint64_t at = b.at; b.type == kDefinition && at < b.at + b.size; at += kDefinitionSize) where.emplace(get<uint32_t>(b_, at), at);
        Part p;
        for (int i = 0; i < count; ++i) {
            const auto from = where.find(items[i]);
            if (from == where.end()) fail("a kit file doesn't have a definition the list asks for");
            p.at.push_back(copy(p, from->second, kDefinitionSize));
            fix(p, kDefinition, from->second, p.at.back(), 0);
        }
        return p;
    }

private:
    struct Member { uint32_t name, offset, type; uint8_t kind; };
    struct Struct { uint32_t size; std::vector<Member> members; };
    struct Block { uint32_t type, size; uint64_t at; };
    uint64_t offset(uint64_t at) const { return get<uint64_t>(b_, at) - 0x50000000; }
    uint32_t copy(Part& p, uint64_t from, uint64_t n) const {
        if (from > b_.size() || n > b_.size() - from) fail("a kit file points outside itself");
        const size_t at = size_t(up(p.blob.size(), 16));
        p.blob.resize(at + size_t(n));
        memcpy(p.blob.data() + at, b_.data() + from, size_t(n));
        return uint32_t(at);
    }
    static uint32_t plain(uint32_t type) {  // the size of a value that's no structure
        return type == 0x4A || type == 0x14 || type == 0x15 || type == 0x21 ? 4 : type == 0x4F ? 8 : type == 0x11 ? 1 : 0;
    }
    void fix(Part& p, uint32_t type, uint64_t from, uint32_t to, int depth) const {
        const auto s = structs_.find(type);
        if (s == structs_.end()) return;
        if (depth > 32) fail("a kit file's objects never end");
        for (const Member& m : s->second.members) {
            if (m.name == 0x100) continue;
            const uint64_t src = from + m.offset;
            const uint32_t dst = to + m.offset;
            if (m.kind == 5) fix(p, m.type, src, dst, depth + 1);
            if (m.kind != 0x5C && m.kind != 0x71 && m.kind != 7) continue;
            const int at = m.kind == 7 ? 0 : 8;  // the pointer; its count before or after it
            const uint32_t n = m.kind == 0x5C ? get<uint32_t>(b_, src) : m.kind == 0x71 ? get<uint16_t>(b_, src + 16) : 1;
            const uint64_t pointer = get<uint64_t>(b_, src + at), block = pointer & 0xFFFFF;
            put(p.blob, dst + at, 0);
            if (!pointer || !n) continue;
            if (!block || block > blocks_.size()) fail("a kit file points outside itself");
            const Block& b = blocks_[size_t(block - 1)];
            const uint64_t there = b.at + (pointer >> 20);
            const auto what = structs_.find(b.type);
            const uint32_t value = plain(b.type), each = value ? value : what == structs_.end() ? 0 : what->second.size;
            if (!each) {
                if (m.kind == 0x5C) put(p.blob, dst, 0);
                continue;
            }
            const uint32_t own = copy(p, there, uint64_t(each) * n);
            put(p.blob, dst + at, own);
            p.pointers.push_back(dst + at);
            if (value) continue;
            const auto* t = std::find(std::begin(kTyped), std::end(kTyped), b.type);
            for (uint32_t i = 0; i < n; ++i) {
                if (t != std::end(kTyped)) {
                    put(p.blob, own + i * each, uint64_t(t - kTyped + 1));
                    p.typed.push_back(own + i * each);
                }
                fix(p, b.type, there + uint64_t(i) * each, own + i * each, depth + 1);
            }
        }
    }
    Bytes b_;
    std::unordered_map<uint32_t, Struct> structs_;
    std::vector<Block> blocks_;
};

// The list's tables, one after the other.
struct Reader {
    const Bytes& b;
    uint64_t at = 0;
    template <typename T> std::vector<T> table(uint64_t n, size_t size = sizeof(T)) {  // n rows of size bytes
        if (n > b.size() || at + n * size > b.size()) fail("Aerosine's list is damaged");
        std::vector<T> v(size_t(n * size / sizeof(T)));
        auto* to = reinterpret_cast<uint8_t*>(v.data());
        for (size_t k = 0; k < size; ++k)
            for (uint64_t i = 0; i < n; ++i) to[i * size + k] = b[at++];
        return v;
    }
};
template <typename T> void add(Bytes& b, const std::vector<T>& v) {
    const auto* p = reinterpret_cast<const uint8_t*>(v.data());
    b.insert(b.end(), p, p + v.size() * sizeof(T));
}

Bytes build(const std::wstring& game, uintptr_t image, const uint8_t* list, size_t size, const std::atomic<bool>& stop) {
    for (const uintptr_t f : {kDecrypt, kEncrypt})
        if (memcmp(reinterpret_cast<const void*>(image + f), kBlockStart, sizeof kBlockStart)) fail("the game's code isn't as expected");
    uint32_t unpacked = 0;
    if (size > 4) memcpy(&unpacked, list, 4);
    Bytes raw(unpacked < (16u << 20) ? unpacked : 0);
    if (raw.empty() || !ttpf::inflate(list + 4, size - 4, raw.data(), raw.size())) fail("Aerosine's list is damaged");
    Reader r{raw, 20};
    const uint32_t n = get<uint32_t>(raw, 0), defs = get<uint32_t>(raw, 4), kits = get<uint32_t>(raw, 8), names = get<uint32_t>(raw, 12), text = get<uint32_t>(raw, 16);
    const auto pieces = r.table<uint32_t>(n, 28);
    const auto kit = r.table<uint64_t>(kits);
    const auto gives = r.table<uint16_t>(kits);
    const auto item = r.table<uint32_t>(defs);
    const auto bodies = r.table<uint8_t>(defs);
    const auto index = r.table<uint32_t>(names, 12);
    const auto texts = r.table<uint8_t>(1, text);
    std::vector<uint32_t> first(kits + 1);
    for (uint32_t i = 0; i < kits; ++i) first[i + 1] = first[i] + gives[i];
    if (first[kits] != defs) fail("Aerosine's list is damaged");

    File file;
    file.h = CreateFileW((game + L"\\packs.rpf").c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (file.h == INVALID_HANDLE_VALUE) fail("packs.rpf isn't in the game's folder, or can't be opened");
    const Archive kitArchive(file, Archive(file, 0, image).nested(kKitArchive), image);
    std::vector<Part> parts(kits);
    std::atomic<uint32_t> next{0};
    std::atomic<bool> bad{false};
    std::string whys[4];
    const auto work = [&](std::string* why) {
        try {
            for (uint32_t i; !stop && !bad && (i = next++) < kits;) parts[i] = Kit(kitArchive.read(kit[i])).take(&item[first[i]], gives[i]);
        } catch (const Error& e) {
            *why = e.text;
            bad = true;
        } catch (const std::exception& e) {  // no memory
            *why = e.what();
            bad = true;
        }
    };
    {
        std::vector<std::thread> threads;
        for (int i = 1; i < 4; ++i) threads.emplace_back(work, &whys[i]);
        work(&whys[0]);
        for (std::thread& t : threads) t.join();
    }
    for (const std::string& why : whys)
        if (!why.empty()) throw Error{why};
    if (stop) fail("Aerosine was unloaded");

    Bytes blob;
    std::vector<uint32_t> pointers, typed;
    std::vector<std::array<uint32_t, 3>> found;
    for (uint32_t i = 0; i < kits; ++i) {
        const uint32_t base = uint32_t(up(blob.size(), 16));
        Part& p = parts[i];
        for (const uint32_t at : p.pointers) put(p.blob, at, get<uint64_t>(p.blob, at) + base), pointers.push_back(base + at);
        for (const uint32_t at : p.typed) typed.push_back(base + at);
        for (uint32_t k = 0; k < gives[i]; ++k) found.push_back({item[first[i] + k], base + p.at[k], bodies[first[i] + k]});
        blob.resize(base);
        add(blob, p.blob);
        p = {};
    }
    std::sort(found.begin(), found.end());
    Bytes out{'N', 'P', 'C', 'C'};
    add(out, std::vector<uint32_t>{4, n, defs, uint32_t(pointers.size()), uint32_t(blob.size()), uint32_t(typed.size()), names});
    add(out, pieces);
    add(out, found);
    add(out, pointers);
    add(out, typed);
    add(out, blob);
    add(out, std::vector<uint32_t>{text});
    add(out, index);
    add(out, texts);
    return out;
}
}  // namespace

bool make(const std::wstring& game, uintptr_t image, const uint8_t* list, size_t size, const std::atomic<bool>& stop,
          std::vector<uint8_t>* out, std::string* why) {
    try {
        *out = build(game, image, list, size, stop);
        return true;
    } catch (const Error& e) {
        *why = e.text;
    } catch (const std::exception& e) {
        *why = e.what();
    }
    return false;
}
}  // namespace kitFiles
#endif
