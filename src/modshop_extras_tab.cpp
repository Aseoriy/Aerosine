// Kerosene - the "Extras" tab in the game's shop catalog. The mod shop's menu is a tree of that catalog (one node a tab, below it the
// categories, below those the slots of the car); while our menu runs it has one tab more. Its nodes are copies of the game's with other
// keys, in memory of our own; the game's list of tabs is its own again when the menu closes.
#include "modshop_extras.h"

#include <cstring>
#include <initializer_list>
#include <set>

#ifdef _MSC_VER
namespace modshopExtras {
namespace {
constexpr uintptr_t kShopCatalog = 0xABB8E50;
constexpr uint32_t kCarMenu = 0x497F3BBE, kModifications = 0x3CCEB8F5;  // the menu and its node with the tabs
// Nodes of the car menu the new ones are copied from; the keys of the new ones are texts of the game (its language).
constexpr uint32_t kLikeTab = 0x784F9A50, kLikeCategory = 0xEB774D14, kLikeWindows = 0x40710D59;
constexpr uint32_t kArmourKey = 0xE9AE283E;  // "Armor"
constexpr uint32_t kGroup = 0xB9FDE434;      // the kind of node that holds categories below a tab's entry
constexpr uint32_t kGlassKey = 0x06FFDFCD, kTyreKey = 0x6818EF40, kBodyKey = 0xFDD36F4C;  // Glass, Tires, Chassis ("Bodywork" is the one name the game adds no "None" to)
std::set<uint32_t> g_tree;  // every key of the car menu
// The menu may still hold one of these after its tab is gone, or after a reload: their memory is never given back.
struct Nodes { alignas(16) uint8_t node[12][0x40]; uintptr_t kids[12][16]; };
Nodes* const g_own = new Nodes{};
uintptr_t g_root = 0, g_rootKids = 0;
uint16_t g_rootCount = 0;

uintptr_t findNode(uintptr_t node, uint32_t key, int depth = 0) {
    uint32_t k = 0;
    uintptr_t kids = 0;
    uint16_t n = 0;
    if (depth > 8 || !get(node, k)) return 0;
    if (!key) g_tree.insert(k);
    if (key && k == key) return node;
    if (!get(node + 0x18, kids) || !get(node + 0x20, n) || n > 512) return 0;
    for (int i = 0; i < n; ++i) {
        uintptr_t kid = 0;
        if (!get(kids + 8ull * i, kid)) return 0;
        if (const auto at = findNode(kid, key, depth + 1)) return at;
    }
    return 0;
}
uintptr_t findKind(uintptr_t node, uint32_t kind, int depth = 0) {
    uint32_t k[2] = {};
    uintptr_t kids = 0;
    uint16_t n = 0;
    if (depth > 3 || !get(node, k)) return 0;
    if (depth > 1 && k[1] == kind) return node;
    if (!get(node + 0x18, kids) || !get(node + 0x20, n) || n > 512) return 0;
    for (int i = 0; i < n; ++i) {
        uintptr_t kid = 0;
        if (!get(kids + 8ull * i, kid)) return 0;
        if (const auto at = findKind(kid, kind, depth + 1)) return at;
    }
    return 0;
}
uintptr_t carRoot() {
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    uintptr_t cat = 0, menus = 0, nodes = 0, node = 0;
    uint16_t n = 0, count = 0;
    if (!get(image + kShopCatalog, cat) || !get(cat + 0x10, menus) || !get(cat + 0x18, n) || n > 256) return 0;
    for (int i = 0; i < n; ++i) {
        uint32_t id = 0;
        if (!get(menus + 0x28ull * i, id) || id != kCarMenu) continue;
        if (!get(menus + 0x28ull * i + 8, nodes) || !get(menus + 0x28ull * i + 0x10, count) || count > 16) return 0;
        for (int k = 0; k < count; ++k) {
            uint32_t key = 0;
            if (get(nodes + 8ull * k, node) && get(node, key) && key == kModifications) return node;
        }
        return 0;
    }
    return 0;
}
// A copy of a node with another key and (unless none are given) other nodes below it.
uintptr_t copyNode(int at, uintptr_t like, uint32_t key, std::initializer_list<uintptr_t> kids) {
    uint8_t* n = g_own->node[at];
    if (!like || !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(like), n, 0x38, nullptr)) return 0;
    memcpy(n, &key, 4);
    if (kids.size()) {
        int i = 0;
        for (const uintptr_t k : kids) { if (!k) return 0; g_own->kids[at][i++] = k; }
        const uintptr_t list = reinterpret_cast<uintptr_t>(g_own->kids[at]);
        const uint16_t c[2] = {uint16_t(i), uint16_t(i)};
        memcpy(n + 0x18, &list, 8);
        memcpy(n + 0x20, c, 4);
    }
    return reinterpret_cast<uintptr_t>(n);
}
}  // namespace

bool addTab() {
    g_root = carRoot();
    g_tree.clear();
    if (!g_root || !get(g_root + 0x18, g_rootKids) || !get(g_root + 0x20, g_rootCount) || g_rootCount < 1 || g_rootCount > 14) return g_root = 0, false;
    findNode(g_root, 0);
    const uintptr_t category = findNode(g_root, kLikeCategory);
    uintptr_t kids = 0, slot = 0;
    if (!category || !get(category + 0x18, kids) || !get(kids, slot)) return g_root = 0, false;
    const auto glass = copyNode(1, findNode(g_root, kLikeWindows), kGlassKey, {});
    const auto tyres = copyNode(2, category, kTyreKey, {copyNode(3, slot, kTyreSlot, {})});
    const auto body = copyNode(4, category, kBodyKey, {copyNode(5, slot, kBodySlot, {})});
    const auto armour = copyNode(6, findKind(g_root, kGroup), kArmourKey, {body, glass, tyres});
    const auto full = copyNode(8, category, kFull, {copyNode(9, slot, kFullSlot, {})});
    const auto steer = copyNode(10, category, kSteering, {copyNode(11, slot, kSteerSlot, {})});
    const auto tab = copyNode(0, findNode(g_root, kLikeTab), kExtras, {full, armour, steer});
    if (!tab) return g_root = 0, false;
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(g_rootKids), g_own->kids[7], g_rootCount * size_t(8), nullptr)) return g_root = 0, false;
    g_own->kids[7][g_rootCount] = tab;
    const uint16_t n[2] = {uint16_t(g_rootCount + 1), uint16_t(g_rootCount + 1)};
    if (put(g_root + 0x18, reinterpret_cast<uintptr_t>(g_own->kids[7])) && put(g_root + 0x20, n)) return true;
    takeTab();
    return false;
}
void takeTab() {
    if (!g_root) return;
    const uint16_t n[2] = {g_rootCount, g_rootCount};  // the shorter list first, then where it is
    put(g_root + 0x20, n);
    put(g_root + 0x18, g_rootKids);
    g_root = 0;
}
bool hasPage(uint32_t slot) { return g_tree.count(slot) != 0; }
}  // namespace modshopExtras
#endif
