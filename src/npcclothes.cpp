// Kerosene - NPC Clothing: the clothes only passers-by wear, as items Jason and Lucia can own.
// The game knows them as clothing, but its item tables don't list them, so nothing can own or show them. At each start Kerosene reads their
// definitions from the player's own game files (kitfiles.cpp, under a second): nothing of the game is shipped, nothing is written.
// Right after the start, before a save loads, each piece gets a copy of its twin's table entries under its own key.
// What it gets, one block of memory:
//   header: 'NPCC', 4, pieces, definitions, pointers, blob size, typed objects, names (u32 each)
//   pieces: item, twin, lead (1 Jason, 2 Lucia) | bodies << 8, the text keys of its name and its colour (0: the twin's), its true colour
//   (ABGR, as the tiles hold it), a shop piece whose tile shows the same cloth (0: a plain tile in that colour);  definitions (sorted): item, offset in the blob, bodies
//   pointers: offsets in the blob of 8-byte offsets into it;  typed objects: offsets in the blob, each starts with its type (1..7)
//   the blob: definitions as the game holds them in memory
//   the names no text of the game has: bytes of text (u32), then sorted by key: key, offsets of the English and the German text; the texts
#include "kerosene.h"

#ifdef _MSC_VER
#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <atomic>
#include <cstring>
#include <map>
#include <set>

#include "kitfiles.h"
#include "ttpf.h"
#include "npcclothes/kit_hook.h"
#include "npcclothes/leaving.h"

namespace npcClothes {
namespace {
constexpr int kBuild = 1794606036;
struct Table { const char* name; uintptr_t object; uint32_t array; uint32_t entry; bool needed; };
constexpr Table kTables[] = {{"items", 0xABB9AA8, 0x18, 64, true}, {"extras", 0xABB9AA8, 0x30, 40, false}, {"definitions", 0xABB75A0, 0x58, 0x68, true}};

// The vtables of the values a definition can carry (tint, material...: _0x2513F6BA, _0x31266ED5, _0x3D780B74, _0x2BD0EE02, _0x4423F0A2,
// _0xA3032342, _0x4FD63332). The game casts them through it: a 0 there is a crash.
constexpr uint32_t kTypes[] = {0x655B780, 0x655B7A0, 0x655B740, 0x655B820, 0x655B840, 0x655B7E0, 0x655B800};

std::vector<Piece> g_pieces;
std::vector<Piece> g_sorted;  // by item
std::atomic<int> g_state{0};     // 0 not yet, 1 in the game's tables, -1 off
Leaving g_leaving;
std::atomic<bool>& g_stop = g_leaving.stop;

template <typename T> bool peek(uintptr_t at, T& v) {
    return at && ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(at), &v, sizeof v, nullptr);
}
// The pieces and their definitions, made from the game's files. Empty: they couldn't be read.
std::vector<uint8_t> contents(HMODULE self) {
    std::vector<uint8_t> made;
    const HRSRC res = FindResourceW(self, L"NPCLIST", MAKEINTRESOURCEW(10));  // RT_RCDATA
    const HGLOBAL mem = res ? LoadResource(self, res) : nullptr;
    const auto* list = mem ? static_cast<const uint8_t*>(LockResource(mem)) : nullptr;
    std::string why = "this build has no list of them (rc.exe was missing)";
    // again for a while: the game may not have its files open yet, or something else holds packs.rpf for a moment
    for (const DWORD t0 = GetTickCount(); list && !g_stop && GetTickCount() - t0 < 60000; Sleep(500)) {
        const std::wstring game = vpreview::gameFolderNow();
        const DWORD t1 = GetTickCount();
        if (game.empty()) why = "the game's folder wasn't found (settings.ini game_folder= can name it)";
        else if (kitFiles::make(game, reinterpret_cast<uintptr_t>(getGameBase()), list, SizeofResource(self, res), g_stop, &made, &why)) {
            util::log("npcclothes: read from the game's files in %u ms", GetTickCount() - t1);
            return made;
        }
    }
    if (!g_stop) util::log("npcclothes: they couldn't be read: %s", why.c_str());
    return {};
}
bool load(const std::vector<uint8_t>& file) {
    const uint8_t* d = file.data();
    uint32_t h[8];
    memcpy(h, d, sizeof h);
    const uint64_t names = 32 + 28ull * h[2] + 12ull * h[3] + 4ull * h[4] + 4ull * h[6] + h[5];  // where they begin
    uint32_t textSize = 0;
    memcpy(&textSize, d + names, 4);
    const auto* pieces = reinterpret_cast<const uint32_t*>(d + 32);
    const auto* defs = pieces + 7 * h[2];
    const auto* rel = defs + 3 * h[3];
    const auto* typed = rel + h[4];
    // the blob on its own, 16-aligned, for good: the game reads it as long as it runs
    auto* blob = static_cast<uint8_t*>(VirtualAlloc(nullptr, h[5] + 16, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    auto* entries = static_cast<kitHook::Entry*>(VirtualAlloc(nullptr, (h[3] + 1) * sizeof(kitHook::Entry), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    bool ok = blob && entries;
    if (ok) memcpy(blob, typed + h[6], h[5]);
    for (uint32_t i = 0; ok && i < h[4]; ++i) {
        uint64_t to = 0;
        if (!(ok = uint64_t(rel[i]) + 8 <= h[5])) break;
        memcpy(&to, blob + rel[i], 8);
        if (!(ok = to < h[5])) break;
        to += reinterpret_cast<uint64_t>(blob);
        memcpy(blob + rel[i], &to, 8);
    }
    for (uint32_t i = 0; ok && i < h[6]; ++i) {
        uint64_t type = 0;
        if (!(ok = uint64_t(typed[i]) + 8 <= h[5])) break;
        memcpy(&type, blob + typed[i], 8);
        if (!(ok = type >= 1 && type <= std::size(kTypes))) break;
        type = reinterpret_cast<uint64_t>(getGameBase()) + kTypes[type - 1];
        memcpy(blob + typed[i], &type, 8);
    }
    for (uint32_t i = 0; ok && i < h[3]; ++i) {
        ok = uint64_t(defs[3 * i + 1]) + 88 <= h[5] && (!i || defs[3 * i] > defs[3 * i - 3]);
        entries[i] = {defs[3 * i], uint8_t(defs[3 * i + 2]), blob + defs[3 * i + 1]};
    }
    for (uint32_t i = 0; ok && i < h[2]; ++i) {
        const uint32_t* p = pieces + 7 * i;
        g_pieces.push_back({p[0], p[1], int(p[2] & 0xFF), p[3], p[4], p[5], p[6], (p[2] & 0x10000) != 0});
    }
    static std::vector<uint32_t> ids;  // the hooks read it as long as they're in
    ids.clear();
    for (const Piece& p : g_pieces) ids.push_back(p.item);
    std::sort(ids.begin(), ids.end());
    ok = ok && kitHook::install(reinterpret_cast<uintptr_t>(getGameBase()), entries, int(h[3]), ids.data(), int(ids.size()));
    if (ok && h[7] && textSize) {  // without them a piece would show its key: the game's own texts for the twin then
        auto* text = static_cast<char*>(VirtualAlloc(nullptr, size_t(textSize) + 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));  // for good
        auto* list = static_cast<kitHook::Text*>(VirtualAlloc(nullptr, h[7] * sizeof(kitHook::Text), MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
        bool fine = text && list;
        if (fine) memcpy(text, d + names + 4 + 12ull * h[7], textSize);
        std::set<uint32_t> keys;
        for (uint32_t i = 0; fine && i < h[7]; ++i) {
            uint32_t n[3];
            memcpy(n, d + names + 4 + 12ull * i, 12);
            fine = n[1] < textSize && n[2] < textSize && (!i || n[0] > list[i - 1].key);
            if (!fine) break;
            list[i] = {n[0], text + n[1], text + n[2]};
            keys.insert(n[0]);
        }
        fine = fine && kitHook::addTexts(reinterpret_cast<uintptr_t>(getGameBase()), list, int(h[7]));
        util::log("npcclothes: %u names of their own%s (the text lookup: %s)", h[7], fine ? "" : " couldn't be put in", kitHook::textState());
        if (!fine)
            for (Piece& p : g_pieces) {
                if (keys.count(p.nameText)) p.nameText = 0;
                if (keys.count(p.colourText)) p.colourText = 0;
            }
    }
    if (!ok) g_pieces.clear();
    return ok;
}
// One table with the pieces' entries in it (the twin's, under the piece's key), then its length. -1: it couldn't be done.
int extend(const Table& t, uintptr_t object) {
    uintptr_t data = 0;
    uint16_t n = 0;
    if (!peek(object + t.array, data) || !peek(object + t.array + 8, n) || !n) return -1;
    std::vector<uint8_t> old(size_t(n) * t.entry);
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(data), old.data(), old.size(), nullptr)) return -1;
    std::map<uint32_t, std::pair<const uint8_t*, uint32_t>> all;  // key: the entry, the key to put in it (0: as it is)
    uint32_t last = 0;
    for (size_t i = 0; i < n; ++i) {
        uint32_t key = 0;
        memcpy(&key, old.data() + i * t.entry, 4);
        if (i && key <= last) return -1;  // not the sorted table expected
        last = key;
        all.emplace_hint(all.end(), key, std::make_pair(old.data() + i * t.entry, 0u));
    }
    int put = 0, twinless = 0;
    std::vector<std::pair<uint32_t, const uint8_t*>> add;
    std::set<uint32_t> styles;
    for (const Piece& p : g_pieces) {
        if (p.style) styles.insert(p.item);
        const auto twin = all.find(p.twin);
        if (twin == all.end()) ++twinless;
        else if (!all.count(p.item)) add.push_back({p.item, twin->second.first});
    }
    for (const auto& [key, e] : add) put += all.emplace(key, std::make_pair(e, key)).second;
    if (all.size() > 0xFFF0) return util::log("npcclothes: %s: %zu entries are too many", t.name, all.size()), -1;
    if (!put) return 0;
    auto* own = static_cast<uint8_t*>(VirtualAlloc(nullptr, all.size() * t.entry, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));  // for good
    if (!own) return -1;
    uint8_t* at = own;
    for (const auto& [key, e] : all) {
        memcpy(at, e.first, t.entry);
        if (e.second) {
            uint32_t twin = 0;
            memcpy(&twin, e.first, 4);
            for (uint32_t o = 0; o + 4 <= t.entry; o += 4)
                if (!memcmp(at + o, &twin, 4)) memcpy(at + o, &key, 4);
            if (t.entry == 0x68 && styles.count(key)) {
                memset(at + 0x38, 0, 16);  // the packs the twin comes with ("exclusive")
                // earrings are kept in the wardrobe like clothes (C2286F01), and the tattoo parlour calls one it doesn't know sold out:
                // the kind every other piercing has, put on for good like a tattoo
                constexpr uint32_t kKept = 0xC2286F01u, kPutOn = 0xB9B40A57u;
                if (!memcmp(at + 0x18, &kKept, 4)) memcpy(at + 0x18, &kPutOn, 4);
            }
        }
        at += t.entry;
    }
    const uint16_t count = uint16_t(all.size());
    // the longer array first, then its length: a search in between misses at worst
    if (!WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(object + t.array), &own, 8, nullptr) ||
        !WriteProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(object + t.array + 8), &count, 2, nullptr)) return -1;
    util::log("npcclothes: %s: %u entries, %d added, %d without a twin", t.name, n, put, twinless);
    return put;
}
// The colour tiles of the shops and the wardrobe (data/dynamic_art/shop_swatches): a hash table by item. {u32 groups (a power of two), u32
// count, groups*}; a group is 16 control bytes (0x80 free, else the key's low 7 bits), then 16 entries of 40 bytes, the key first. The key
// itself is the hash: its group is (key >> 7) & (groups - 1), then the next ones until one has a free place. A bigger copy with the
// twins' tiles under the new keys takes its place; the game only reads it.
constexpr uintptr_t kSwatches = 0x8D479F8;
constexpr size_t kGroup = 16 + 16 * 40;
struct alignas(16) SwatchMap { uint32_t groups, count; uint64_t at; };
bool swatchPut(uint8_t* t, uint32_t groups, const uint8_t* entry) {
    uint32_t key;
    memcpy(&key, entry, 4);
    for (uint32_t i = 0, g = (key >> 7) & (groups - 1); i < groups; ++i, g = (g + 1) & (groups - 1))
        for (int k = 0; k < 16; ++k) {
            uint8_t* p = t + g * kGroup;
            if (!(p[k] & 0x80)) continue;
            p[k] = uint8_t(key & 0x7F);
            memcpy(p + 16 + k * 40, entry, 40);
            return true;
        }
    return false;
}
// The pictures of the tattoos (src\npcclothes\pics.bin): which of the game's own pictures a tile shows and what colours it gets. Unpacked
// size (u32), then a zlib stream: the number of them, then six u32 each, byte by byte in planes: item, picture (two), ink, second and third ink
// (all 0: the picture has colours of its own).
struct Pic { uint32_t item, tex[2], ink[3]; };
std::vector<Pic> pictures(HMODULE self) {
    const HRSRC res = FindResourceW(self, L"NPCPICS", MAKEINTRESOURCEW(10));
    const HGLOBAL mem = res ? LoadResource(self, res) : nullptr;
    const auto* at = mem ? static_cast<const uint8_t*>(LockResource(mem)) : nullptr;
    const size_t size = at ? SizeofResource(self, res) : 0;
    uint32_t whole = 0, n = 0;
    if (size < 8) return {};
    memcpy(&whole, at, 4);
    std::vector<uint8_t> raw(whole >= 4 && whole < (1u << 24) ? whole : 0);
    if (raw.empty() || !ttpf::inflate(at + 4, size - 4, raw.data(), raw.size())) return {};
    memcpy(&n, raw.data(), 4);
    if (raw.size() != 4 + uint64_t(n) * sizeof(Pic)) return {};
    std::vector<Pic> all(n);
    for (size_t k = 0; k < sizeof(Pic); ++k)
        for (uint32_t i = 0; i < n; ++i) reinterpret_cast<uint8_t*>(&all[i])[k] = raw[4 + k * n + i];
    return all;
}
// A tile's pattern object (88 bytes) and the tile of a shop's tattoo: the picture on the paper all of them have.
constexpr size_t kPattern = 88;
constexpr uint32_t kPaper = 0xDCA6C2D1u;
void patternPut(uint8_t* o, const Pic& p) {
    const uint32_t flags = p.ink[0] ? 0x940u : 0x9C0u;  // 0x80: colours of its own, 0x800: zoomed
    const float wide = 1.0f, high = 0.9f, zoom = 1.1f;
    memcpy(o + 0x20, p.tex, 8);
    memcpy(o + 0x38, p.ink, 12);
    memcpy(o + 0x44, &flags, 4);
    memcpy(o + 0x4C, &wide, 4);
    memcpy(o + 0x50, &high, 4);
    memcpy(o + 0x54, &zoom, 4);
}
int swatches(uintptr_t image, HMODULE self) {
    uintptr_t root = 0;
    SwatchMap m{};
    if (!peek(image + kSwatches, root) || (root & 15) || !peek(root, m) || !m.at || m.groups < 16 || m.groups > 0x4000 || (m.groups & (m.groups - 1)) || m.count > m.groups * 16) return -1;
    std::vector<uint8_t> old(m.groups * kGroup);
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(m.at), old.data(), old.size(), nullptr)) return -1;
    std::vector<std::pair<uint32_t, const uint8_t*>> have;
    for (uint32_t g = 0; g < m.groups; ++g)
        for (int k = 0; k < 16; ++k) {
            const uint8_t* p = &old[g * kGroup];
            uint32_t key;
            memcpy(&key, p + 16 + k * 40, 4);
            if (p[k] & 0x80) continue;
            if (p[k] != (key & 0x7F)) return -1;  // not the table this knows
            have.push_back({key, p + 16 + k * 40});
        }
    if (have.size() != m.count) return -1;
    std::sort(have.begin(), have.end());
    SwatchMap to{m.groups, m.count, 0};
    while (to.groups * 11 < m.count + g_pieces.size()) to.groups *= 2;
    auto* t = static_cast<uint8_t*>(VirtualAlloc(nullptr, to.groups * kGroup, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
    if (!t) return -1;
    for (uint32_t g = 0; g < to.groups; ++g) memset(t + g * kGroup, 0x80, 16);
    for (const auto& e : have) swatchPut(t, to.groups, e.second);
    const auto find = [&](uint32_t key) {
        const auto at = std::lower_bound(have.begin(), have.end(), key, [](const auto& a, uint32_t b) { return a.first < b; });
        return at != have.end() && at->first == key ? at->second : nullptr;
    };
    int added = 0;
    const std::vector<Pic> pics = pictures(self);  // by item
    auto* patterns = pics.empty() ? nullptr : static_cast<uint8_t*>(VirtualAlloc(nullptr, pics.size() * kPattern, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));  // for good
    size_t drawn = 0;
    for (const Piece& p : g_pieces) {
        if (find(p.item)) continue;
        const auto pic = std::lower_bound(pics.begin(), pics.end(), p.item, [](const Pic& a, uint32_t b) { return a.item < b; });
        const bool shown = patterns && pic != pics.end() && pic->item == p.item;
        const uint8_t* like = p.tile ? find(p.tile) : nullptr;
        const uint8_t* twin = like || p.colour ? nullptr : find(p.twin);
        uint8_t entry[40] = {};  // no pattern object: the tile is its colour, nothing else
        if (like || twin) memcpy(entry, like ? like : twin, 40);
        else if (p.colour) memcpy(entry + 8, &p.colour, 4);
        else if (!shown) continue;
        if (like && p.style && p.colour) memcpy(entry + 8, &p.colour, 4);  // the shop's strand of hair or nail, in the piece's colour
        if (shown) {
            uint8_t* o = patterns + size_t(pic - pics.begin()) * kPattern;
            const uint64_t to = reinterpret_cast<uint64_t>(o);
            const uint32_t last = 0x08000000u;
            patternPut(o, *pic);
            memset(entry, 0, sizeof entry);
            memcpy(entry + 8, &kPaper, 4);
            memcpy(entry + 24, &to, 8);
            memcpy(entry + 36, &last, 4);
            ++drawn;
        }
        memcpy(entry, &p.item, 4);
        if (swatchPut(t, to.groups, entry)) ++added;
    }
    to.count += uint32_t(added);
    to.at = reinterpret_cast<uint64_t>(t);
    int64_t was[2], now[2];
    memcpy(was, &m, 16);
    memcpy(now, &to, 16);
    if (!_InterlockedCompareExchange128(reinterpret_cast<volatile int64_t*>(root), now[1], now[0], was)) return -1;  // changed meanwhile
    util::log("npcclothes: %zu tattoo tiles have a picture", drawn);
    return added;
}
// After a reload the copy before this one takes its hooks out only when it's unloaded, up to seconds later, and would take ours out
// with them: this one waits for that, however long it takes. The event is there as long as a copy has hooks in.
std::atomic<HANDLE> g_here{nullptr};
std::atomic<bool> g_unchecked{false};  // Windows made no event: no way to tell, so no waiting for others
void takeOut() {  // the next copy starts at once
    kitHook::remove();
    if (const HANDLE h = g_here.exchange(nullptr)) CloseHandle(h);
}
void waitForLast() {
    wchar_t name[48];
    swprintf_s(name, L"Kerosene.npcclothes.%lu", GetCurrentProcessId());
    const DWORD t0 = GetTickCount();
    bool told = false;
    while (!g_stop) {  // whoever makes it has the turn; one that is there already is another copy's
        const HANDLE mine = CreateEventW(nullptr, TRUE, FALSE, name);
        const DWORD error = GetLastError();
        if (!mine) {
            util::log("npcclothes: no event (Windows error %lu): going on without a look for other copies", (unsigned long)error);
            g_unchecked = true;
            break;
        }
        if (error != ERROR_ALREADY_EXISTS) {
            g_here = mine;
            break;
        }
        CloseHandle(mine);
        if (!told && GetTickCount() - t0 > 20000) {
            told = true;
            util::log("npcclothes: another copy of Aerosine still has the turn after 20 s: waiting on");
        }
        Sleep(20);
    }
    if (GetTickCount() - t0 > 100) util::log("npcclothes: waited %u ms for the copy before this one", GetTickCount() - t0);
}
std::atomic<bool> g_aside{false}, g_again{false};  // this copy stood aside; its next thread comes after that
DWORD WINAPI worker(void* self) {
    if (g_again.exchange(false)) {
        while (!g_leaving.left()) Sleep(5);  // the thread before this one is still on its way out
        if (!g_leaving.back()) FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);
        g_pieces.clear();
    }
    waitForLast();
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    if (!clothingRoom::passersBy()) {  // off: nothing of it goes into the game. (The turn is taken all the same: the other Here menus go by it)
        util::log("%s", "npcclothes: off (Wardrobe > Anywhere Options)");
        if (g_leaving.over()) takeOut();
        FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);
    }
    int state = -1;
    const std::vector<uint8_t> file = contents(static_cast<HMODULE>(self));
    const DWORD t0 = GetTickCount();
    if (!g_stop && !file.empty()) {
        uint32_t was = 0, since = GetTickCount();
        while (!g_stop) {  // the tables come with the world: that can be long after the start, when the title screen is left open
            Sleep(GetTickCount() - t0 < 300000 ? 5 : 50);
            uintptr_t a = 0, b = 0;
            uint16_t na = 0, nx = 0, nb = 0;
            peek(image + kTables[0].object, a);
            peek(image + kTables[2].object, b);
            if (!a || !b || !peek(a + 0x20, na) || !peek(a + 0x38, nx) || !peek(b + 0x60, nb) || na < 1000 || nb < 1000) continue;
            const uint32_t now = uint32_t(na) * 65599u + uint32_t(nx) * 257u + nb;
            if (now != was) {
                was = now;
                since = GetTickCount();
            }
            if (GetTickCount() - since < 150) continue;
            const uint32_t seen = GetTickCount() - t0;
            // only now: the layer writes pages of the game's code back while it starts, hooks put in before that could be gone
            if (!load(file)) break;
            g_sorted = g_pieces;
            std::sort(g_sorted.begin(), g_sorted.end(), [](const Piece& a, const Piece& b) { return a.item < b.item; });
            state = 1;
            for (const Table& t : kTables)
                if (extend(t, t.object == kTables[0].object ? a : b) < 0 && t.needed) state = -1;
            util::log("npcclothes: %zu pieces %s, %u ms after the start", g_pieces.size(), state == 1 ? "are in" : "couldn't be put in", seen);
            break;
        }
    }
    g_state = state;
    for (int i = 0; state == 1 && !g_stop; ++i) {  // the tiles' table comes with other data
        const int n = swatches(image, static_cast<HMODULE>(self));
        if (n >= 0 || i == 600) {
            util::log("npcclothes: %d colour tiles", n);
            break;
        }
        Sleep(100);
    }
    if (g_leaving.over()) takeOut();
    FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);
}
}  // namespace

void start() {
    if (getGameVersion() != kBuild) return;
    HMODULE self = nullptr;  // the thread holds the DLL while it runs
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&start), &self)) return;
    if (HANDLE h = CreateThread(nullptr, 0, worker, self, 0, nullptr)) CloseHandle(h);
    else FreeLibrary(self);
}
void stop() { if (g_leaving.asked()) takeOut(); }
// Two copies in one game (instance.cpp, #637): the one that only waits doesn't keep the turn, or the Anywhere menus of the one that runs would
// wait for it forever ("Kerosene was just reloaded").
void aside() {
    if (g_leaving.stop) return;
    g_aside = true;
    if (g_leaving.aside()) takeOut();
}
void back() {  // this copy has the game now
    if (!g_aside.exchange(false)) return;
    g_state = 0;
    g_again = true;
    start();
}
bool alone() { return g_here != nullptr || g_unchecked; }
void shutdown() {
    g_stop = true;
    takeOut();
}
bool ready() { return g_state == 1; }
bool failed() { return g_state == -1 && !g_stop; }
const std::vector<Piece>& pieces() {
    static const std::vector<Piece> none;
    return ready() ? g_pieces : none;
}
const Piece* find(uint32_t item) {
    if (!ready()) return nullptr;
    const auto at = std::lower_bound(g_sorted.begin(), g_sorted.end(), item, [](const Piece& a, uint32_t b) { return a.item < b; });
    return at != g_sorted.end() && at->item == item ? &*at : nullptr;
}
bool forSale() { return ready() && kitHook::forSale(); }
bool has(uint32_t item) { return find(item) != nullptr; }
uint32_t answered() { return kitHook::answered(); }
}  // namespace npcClothes
#else
namespace npcClothes {  // the simulator: none
void start() {}
void shutdown() {}
void stop() {}
bool alone() { return true; }
void aside() {}
void back() {}
bool ready() { return false; }
bool failed() { return false; }
bool forSale() { return false; }
bool has(uint32_t) { return false; }
const Piece* find(uint32_t) { return nullptr; }
uint32_t answered() { return 0; }
const std::vector<Piece>& pieces() {
    static const std::vector<Piece> none;
    return none;
}
}  // namespace npcClothes
#endif
