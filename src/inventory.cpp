// Kerosene - a story character's inventory, walked (0.13.0): the records the game keeps for Jason and Lucia, read with
// its inventory natives. Shared by the weapons page (unique variants, the Metal Detector's check) and the Item Spawner.
//
// The layout (read in game 15 Dec with `lab tree`, research/weapons/CATALOG.md and research/items/CATALOG.md): a root
// (48C58E62) > one character node (item 4F31C2D3) per story character, in its own slot (D07C7F8D, DEA71BFA) > what
// they carry: the weapon locker (7A2BBA25) and its weapons, tools (C4DE1C03), ammo (B0117842), and their pockets
// (DFB35A06: STAKS cards, consumables, story items, documents they picked up). Memberships and passes sit at the root
// (B0B67F6B), shared; the wardrobe (350BCC77) holds clothing; vehicles and their stashes have branches of their own.
// Records as wardrobe.cpp reads them: +0x00 GUID, +0x10 item, +0x14 parent GUID, +0x24 slot, +0x28 worn / fitted,
// +0x38 child count. Natives only, no waits: any fiber.
#include "kerosene.h"

#include <cstring>

namespace inv {
namespace {
constexpr uint64_t kGuidFromItem = 0xE7A37576779202C1ull;  // INVENTORY_GET_GUID_FROM_ITEMID(inv, parent*, item, slot, out*)
constexpr uint64_t kGetItem = 0x3B546F7668FF1710ull;       // INVENTORY_GET_INVENTORY_ITEM(inv, guid*, out*, BOOL)
constexpr uint64_t kGetChild = 0xD4C7C4BB3265B7A0ull;      // _INVENTORY_GET_INVENTORY_ITEM_CHILD(inv, guid*, index, out*)
constexpr uint32_t kCharacterItem = 0x4F31C2D3u;
}  // namespace

bool recOf(int inv, const uint64_t guid[2], PartRec* r) {
    alignas(16) uint64_t g[4] = {guid[0], guid[1], 0, 0};
    *r = PartRec{};
    return vh::invoke<BOOL>(kGetItem, inv, g, r->b, FALSE) != FALSE;
}
bool childOf(int inv, const uint64_t guid[2], uint32_t i, PartRec* r) {
    alignas(16) uint64_t g[4] = {guid[0], guid[1], 0, 0};
    *r = PartRec{};
    return vh::invoke<BOOL>(kGetChild, inv, g, int(i), r->b) != FALSE;
}
// The root, climbed to from an item every story inventory has: the wardrobe (0x350BCC77 in 0x3DABBFA7, wardrobe.cpp's
// start, found in game), else the wallet (0x7C407083 in 0xF8248DC6: not found on the 15 Dec test).
bool rootOf(int inv, uint64_t root[2]) {
    alignas(16) uint64_t zero[4] = {}, g[4] = {};
    if (!vh::invoke<BOOL>(kGuidFromItem, inv, zero, 0x350BCC77u, 0x3DABBFA7u, g) &&
        !vh::invoke<BOOL>(kGuidFromItem, inv, zero, 0x7C407083u, 0xF8248DC6u, g)) {
        util::log("inventory %d: neither the wardrobe nor the wallet found", inv);
        return false;
    }
    PartRec r;
    for (int up = 0; up < 16 && recOf(inv, g, &r); ++up) {
        if (!(r.u32(0x14) | r.u32(0x18) | r.u32(0x1C) | r.u32(0x20))) break;
        memcpy(g, r.b + 0x14, 16);
    }
    root[0] = g[0], root[1] = g[1];
    return true;
}
// The character node of the ped you are: the one whose slot wardrobe::load reports (Jason and Lucia each have one).
//
// 0.14.2 (#345): wardrobe::load reads every piece in both characters' wardrobes (thousands of records, more with every
// piece unlocked) only to say which character node is yours, and every weapon-part read asked again: a loadout's parts
// ran 2 s without a WAIT. The node found is kept for this inventory and persistent character, and checked with one read
// before it's used (still a character node, in the same slot); anything else, a load or a switch, finds it again.
namespace {
struct NodeCache {
    int inv = 0;
    int who = -1;  // the lead whose node it is (game::leadOf)
    uint32_t slot = 0;
    uint64_t g[2] = {};
    bool ok = false;
};
NodeCache g_node;
}  // namespace
// 0.15.5 (#432): which node it is comes from the body in its wardrobe (Male / Female). When neither says it's this lead's,
// the first one was taken for it: the other lead's weapon locker, if theirs came first. Now the other lead's node is never
// answered, and *sure says whether it's known: what's written into a locker needs that.
bool characterNode(const Ped& p, int inv, uint64_t out[2], bool* sure) {
    if (sure) *sure = false;
    // 0.15.0 (#413): kept per lead. It was kept by a native that answers 0 for either lead in most of the game, so a
    // switch from Jason to Lucia in one inventory kept Jason's node.
    const int who = game::leadOf(p);
    if (who >= 0 && g_node.ok && g_node.inv == inv && g_node.who == who) {
        PartRec r;
        if (recOf(inv, g_node.g, &r) && r.item() == kCharacterItem && r.slot() == g_node.slot) {
            out[0] = g_node.g[0], out[1] = g_node.g[1];
            if (sure) *sure = true;
            return true;
        }
        g_node.ok = false;
    }
    uint64_t root[2];
    if (!rootOf(inv, root)) return false;
    wardrobe::Contents c;
    std::string why;
    const bool known = wardrobe::load(p, &c, &why);
    PartRec r;
    if (!recOf(inv, root, &r)) return false;
    std::vector<PartRec> nodes;
    for (uint32_t i = 0; i < r.kids(); ++i) {
        PartRec k;
        if (childOf(inv, root, i, &k) && k.item() == kCharacterItem) nodes.push_back(k);
    }
    const PartRec* pick = nullptr;
    const auto inSlot = [&](uint32_t slot) -> const PartRec* {
        for (const PartRec& k : nodes)
            if (k.slot() == slot) return &k;
        return nullptr;
    };
    bool certain = false;
    if (who < 0 || (known && c.male == who)) {
        if (known) pick = inSlot(c.characterSlot);
        certain = who >= 0 && pick;
    } else {
        // Not by their own body: by the other lead's, when there are two.
        wardrobe::Contents o;
        const PartRec* other = nullptr;
        if (known && c.male == 1 - who) other = inSlot(c.characterSlot);
        else if (known && wardrobe::load(p, &o, &why, 1 - who) && o.male == 1 - who) other = inSlot(o.characterSlot);
        if (other) {
            if (nodes.size() == 2) pick = other == &nodes[0] ? &nodes[1] : &nodes[0], certain = true;
            if (!pick) {
                util::log("inventory %d: only the other lead's things found, not yours", inv);
                return false;
            }
        } else {
            certain = nodes.size() == 1;
        }
    }
    if (!pick && !nodes.empty()) pick = &nodes[0];
    if (!pick) return false;
    memcpy(out, pick->b, 16);
    if (certain) g_node = NodeCache{inv, who, pick->slot(), {out[0], out[1]}, true};  // only a sure answer is kept
    if (sure) *sure = certain;
    return true;
}
// Depth first under `from` for `item`; `slot` 0 any slot. *count: how many there are.
bool findUnder(int inv, const uint64_t from[2], uint32_t item, Found* out, uint32_t slot, int* count) {
    struct Node { uint64_t g[2]; uint32_t item; int depth; };
    PartRec fr;
    if (!recOf(inv, from, &fr)) return false;
    std::vector<Node> stack{{{from[0], from[1]}, fr.item(), 0}};
    int visited = 0, n = 0;
    while (!stack.empty() && visited < 30000) {
        const Node nd = stack.back();
        stack.pop_back();
        PartRec cur;
        if (!recOf(inv, nd.g, &cur)) continue;
        for (uint32_t i = 0; i < cur.kids(); ++i) {
            PartRec c;
            if (!childOf(inv, nd.g, i, &c)) continue;
            ++visited;
            if (c.item() == item && (!slot || c.slot() == slot)) {
                if (n++ == 0) {
                    memcpy(out->guid, c.b, 16);
                    out->slot = c.slot();
                    out->parentItem = nd.item;
                    out->worn = c.b[0x28] != 0;
                }
                if (!count) return true;
            }
            if (c.kids() && nd.depth < 8) {
                Node k;
                memcpy(k.g, c.b, 16);
                k.item = c.item();
                k.depth = nd.depth + 1;
                stack.push_back(k);
            }
        }
    }
    if (count) *count = n;
    return n > 0;
}
// An item of the ped you are, anywhere under their character node.
bool findMine(const Ped& p, int inv, uint32_t item, Found* out) {
    uint64_t ch[2];
    return characterNode(p, inv, ch) && findUnder(inv, ch, item, out);
}


// 0.13.0, the Item Spawner: how many of each item the ped you are has. Everything under their character node (what they
// carry, their pockets, their weapons and parts), and the inventory's top level (memberships and passes, shared by
// both), but not the other character's things, the wardrobe or the vehicles' branches (thousands of records: the
// cash of every stash). One pass; the caller keeps the answer for a moment.
bool counts(const Ped& p, std::unordered_map<uint32_t, int>* out, int* nodes) {
    out->clear();
    if (nodes) *nodes = 0;
    const int inv = wardrobe::inventoryOf(p);
    if (inv == -1) return false;  // -1: no inventory (an id can be negative: Jason's was)
    uint64_t root[2], ch[2];
    if (!rootOf(inv, root) || !characterNode(p, inv, ch)) return false;
    PartRec r;
    if (!recOf(inv, root, &r)) return false;
    int n = 0;
    for (uint32_t i = 0; i < r.kids(); ++i) {  // the top level: one deep
        PartRec k;
        if (!childOf(inv, root, i, &k)) continue;
        ++n;
        if (k.item() != kCharacterItem) ++(*out)[k.item()];
    }
    struct Node { uint64_t g[2]; int depth; };
    std::vector<Node> stack{{{ch[0], ch[1]}, 0}};
    while (!stack.empty() && n < 30000) {
        const Node nd = stack.back();
        stack.pop_back();
        PartRec cur;
        if (!recOf(inv, nd.g, &cur)) continue;
        for (uint32_t i = 0; i < cur.kids(); ++i) {
            PartRec c;
            if (!childOf(inv, nd.g, i, &c)) continue;
            ++n;
            ++(*out)[c.item()];
            if (c.kids() && nd.depth < 8) {
                Node k;
                memcpy(k.g, c.b, 16);
                k.depth = nd.depth + 1;
                stack.push_back(k);
            }
        }
    }
    if (nodes) *nodes = n;
    return true;
}

}  // namespace inv
