// Kerosene - the wallet: read and change story-mode cash through the game's own inventory code.
//
// Why this and not a native: GTA VI has no MONEY:: natives, SET_PED_MONEY writes a separate 16-bit carried-cash
// field, and scanning memory for the wallet froze the game (research\cash\NOTES.md). The balance is an int64 on
// the player's cash inventory item. Two open projects found how to reach that item without scanning: ask the game
// itself, by walking the player's inventory with the game's own functions, then write the one number.
//   KillianG/gta6-mod-sdk, src/game/wallet.cpp (MIT)   - the walk, the item checks, the HUD update call
//   letilav0/VISE, plugins/vise-menu/src/scarlett_runtime.cpp (MIT) - the same item and RVAs, and the bucket hashes
// Both are for this exact build (PE timestamp 0x6AF783D4 = 1794606036, Xbox Series 1.0.2.1), and so is this file.
//
// What keeps it from hurting anything:
//  - nothing is called unless the image has this build's timestamp, AND the first bytes of every game
//    function used match what the two projects recorded (0.15.5: the item lookup isn't called any more, item_lookup.h);
//  - every call into the game and every raw read is under SEH, and a fault switches the feature off for the session;
//  - the item is checked before anything is written (its definition's type hash is the cash item, the balance is
//    plausible), and the write is read back;
//  - nothing here runs until you press a menu row (or a lab command). No hooks, no scanning, no timer.
// The cash on the HUD redraws on the next real purchase; the game's own bookkeeping (the four balance getters)
// is re-read after a write and the HUD's "wallet updated" message is posted, as the game's own handler does.
#include "kerosene.h"
#include "item_lookup.h"

#include <algorithm>
#include <cstddef>
#include <cstring>

namespace wallet {

const char* text(Result r) {
    switch (r) {
        case Result::Ok: return "ok";
        case Result::Unsupported: return "not available on this game build";
        case Result::NoPlayer: return "no player character right now";
        case Result::NotReady: return "the inventory isn't ready yet";
        case Result::NoCashItem: return "no cash item in your wallet (it's empty at $0): use Add Cash first, it works from $0";
        case Result::Invalid: return "that amount can't be applied (it has to leave at least $1)";
        case Result::AtLimit: return "already full (the wallet holds at most $20,000)";
        case Result::Faulted: return "the game code faulted; cash editing is off until you restart";
        case Result::NoOwnWallet: return "this character has no wallet of its own";
        case Result::Refused: return "the game didn't take the payment";
        case Result::Unconfirmed: return "the game took the payment, but the balance didn't go up in time";
        case Result::AccountFull: return "the account is full for now (the game's limit for it grows with the story)";
        case Result::Emptied: return "your inventory reads empty: load your last save";  // 0.15.5 (#454), as failsafe::inventoryGone says it
        case Result::WouldLower: return "BuckMe only goes up from here: the game takes money out of it when you spend or transfer it";
    }
    return "?";
}

#if defined(_WIN32) && defined(_MSC_VER)
namespace {
constexpr uint32_t kMoneyItem = 0x7C407083u;      // joaat("currency_cash"): the item's type
constexpr uint32_t kBucketHash[3] = {0x96F2DE61u, 0x545AA73Au, 0xA1768710u};  // wallet, bank, stash (VISE's PATHSET_PLAYER_CURRENCY[_BANK|_STASH])
constexpr uint64_t kQtyOff = 0x18, kDefOff = 0x38, kDefHashOff = 0x08;  // item: int64 quantity, -> definition, whose +8 is the type
constexpr uint64_t kInfoRva = 0x0AB56E38;         // the local player's physical entity; +0x9C is its ped handle
constexpr uint64_t kPedHandleOff = 0x9C;
constexpr uint64_t kEntityFromHandleRva = 0x050AB0D0;  // entity* (uint32 handle)
constexpr uint64_t kBankRva = 0x00B7C910, kStashRva = 0x00B7C990, kCashRva = 0x00B7C9E0, kTotalRva = 0x00B7CA30;  // int64 ()
constexpr uint64_t kReadyRva = 0x00129270;        // uint32 (uint32 ped[+0x0C], uint64 ped[+0x10]): the inventory is usable
constexpr uint64_t kCurrencyDefRva = 0x03338D40;  // void* (uint32 currency hash)
constexpr uint64_t kForEachRva = 0x02EB7360;      // void (ped, currency definition, callback*)
constexpr uint64_t kCopy16Rva = 0x008D04C0, kNoopRva = 0x00004380;  // the game's in-place callback copy / destroy
constexpr uint64_t kHudRva = 0x00B7CA60;          // void (int64 total, cash, stash, bank): the HUD's "wallet updated"
constexpr int64_t kMaxCash = 2000000000LL;        // clear of any 32-bit arithmetic on the HUD side

struct Sig { uint32_t rva; uint8_t b[12]; };
const Sig kSigs[] = {
    {uint32_t(kHudRva), {0x48, 0x83, 0xEC, 0x48, 0x48, 0x8D, 0x44, 0x24, 0x40, 0x4C, 0x8D, 0x5C}},
    {uint32_t(kBankRva), {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x1D, 0xA5, 0xFD, 0x09, 0x48}},
    {uint32_t(kStashRva), {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x9D, 0xA4, 0xFD, 0x09, 0x48}},
    {uint32_t(kCashRva), {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0x4D, 0xA4, 0xFD, 0x09, 0x48}},
    {uint32_t(kTotalRva), {0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0xFD, 0xA3, 0xFD, 0x09, 0x48}},
    {uint32_t(kReadyRva), {0x48, 0x89, 0xD0, 0x48, 0x85, 0xD2, 0x74, 0x0A, 0x89, 0xCA, 0x48, 0x89}},
    {uint32_t(kCurrencyDefRva), {0x56, 0x48, 0x8B, 0x05, 0x58, 0xE8, 0x87, 0x07, 0x48, 0x85, 0xC0, 0x74}},
    {uint32_t(kForEachRva), {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xF8, 0x00, 0x00, 0x00}},
    {uint32_t(kCopy16Rva), {0x48, 0x85, 0xC9, 0x74, 0x08, 0xC5, 0xF8, 0x10, 0x02, 0xC5, 0xF8, 0x11}},
    {uint32_t(kNoopRva), {0xC3, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}},
    {uint32_t(kEntityFromHandleRva), {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0}},
    {0x00051993, {0x48, 0x8B, 0x05, 0x9E, 0x54, 0xB0, 0x0A, 0x48, 0x85, 0xC0, 0x74, 0x4A}},  // mov rax,[kInfoRva]
};

// ---- Paying a character (0.10.1): its own inventory, credited by the game's own transaction call. The method (pay an
// inventory through its transaction query; the game creates the cash item when there is none) is worldsmith's (worldsmithh
// and the worldsmith contributors, GPL-3.0-or-later), and woxa99 (pull request #20) found these addresses in 1.0.2.1; the
// code is Kerosene's own. Checked separately from the wallet above: off on its own if any of these bytes differ.
constexpr uint64_t kPedEntityRva = 0x0526E340;      // entity* (const 16-byte ped reference*)
constexpr uint64_t kInventoryCashRva = 0x00B7CA10;  // int64 (inventory*): the cash it holds, 0 without a cash item
constexpr uint64_t kPayRva = 0x011FC930;            // void (query*, uint32* transaction, uint32 item, int64 amount, uint32 reason, const uint8* flags)
constexpr uint64_t kNoTransactionRva = 0x0AB3CD80;  // uint32: the transaction id the game uses for "none"
constexpr uint64_t kQueryOff = 0x198;               // inventory -> its transaction query
constexpr uint32_t kPayReason = 0xBC9403C8u;        // the reason the game files a cash credit under
const Sig kPaySigs[] = {
    {uint32_t(kPedEntityRva), {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F, 0x1C, 0xFB, 0x48, 0x85}},
    {uint32_t(kInventoryCashRva), {0x48, 0x85, 0xC9, 0x74, 0x10, 0xBA, 0x83, 0x70, 0x40, 0x7C, 0x41, 0xB8}},
    {uint32_t(kPayRva), {0x4D, 0x85, 0xC9, 0x0F, 0x8F, 0xA7, 0x7E, 0xCC, 0x01, 0x8B, 0x05, 0x41}},
    {0x011FC939, {0x8B, 0x05, 0x41, 0x04, 0x94, 0x09, 0x89, 0x02, 0xC3, 0xCC, 0xCC, 0xCC}},  // mov eax,[kNoTransactionRva]
};
using PedEntityFn = uint64_t(__fastcall*)(const Ped* ref);
using InventoryCashFn = int64_t(__fastcall*)(uint64_t inventory);
using PayFn = void(__fastcall*)(uint64_t query, uint32_t* transaction, uint32_t item, int64_t amount, uint32_t reason, const uint8_t* flags);

// ---- BuckMe: the same transaction with the bank's slots (0.12.0, issue #53). kPayRva always fills the wallet's, so these are
// the steps it takes itself (0x02EC47E0), with the bank's currency definition given to the slot search, so the game books the
// money as a deposit: it can be spent, withdrawn and moved to family savings. Writing the account's number instead (what Add
// BuckMe did up to 0.11.1) only changes what the game shows: while that and the real balance differ, the game refuses every
// bank transaction until a reload (Kerosene-VN's notes, 2026-12-09), and since the account limit rose with the story the
// number didn't even show (#53). From realKarasu's pull request #98, with the call details of Storm's #125 (the new
// transaction's fourth argument, a zeroed change buffer, the slot list checked). Checked separately, like the block above.
constexpr uint64_t kNewTransactionRva = 0x02EC2410;  // tx* (query*, uint32 reason, uint8 flags)
constexpr uint64_t kFindSlotsRva = 0x008F8C70;       // uint8 (query*, uint32 item, int64 amount, SlotList*, definition*, null): each slot and what fits in it
constexpr uint64_t kMakeChangeRva = 0x02EBA520;      // void (out change, uint32 item, int64 amount, slot*, uint32 slot id, uint8, uint32 reason, const uint8 id[16], uint64, uint8)
constexpr uint64_t kAddChangeRva = 0x015A4F20;       // void (tx*, change*, uint8 flags)
constexpr uint64_t kFreeChangeRva = 0x00BFE920;      // void (change*)
constexpr uint64_t kCommitRva = 0x00DAABA0;          // void (query*, uint32* transaction, tx**): the game owns the tx from here
constexpr uint64_t kFreeRva = 0x04D9C130;            // void (void*)
constexpr uint64_t kNoItemIdRva = 0x0ABB6900;        // 16 bytes: the instance id the game uses for "a new one"
constexpr uint64_t kTxChangesOff = 0x16C;            // tx -> uint32 how many changes it holds
const Sig kBankPaySigs[] = {
    {uint32_t(kNewTransactionRva), {0x48, 0x83, 0xEC, 0x28, 0x89, 0xD0, 0x48, 0x8D, 0x54, 0x24, 0x27, 0x44}},
    {uint32_t(kFindSlotsRva), {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81}},
    {uint32_t(kMakeChangeRva), {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x48}},
    {uint32_t(kAddChangeRva), {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x18, 0x02, 0x00, 0x00}},
    {uint32_t(kFreeChangeRva), {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48}},
    {uint32_t(kCommitRva), {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xD6, 0x49, 0x8B}},
    {uint32_t(kFreeRva), {0xE9, 0x1B, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}},
    {0x02EC48AE, {0xC5, 0xF8, 0x28, 0x05, 0x4A, 0x20, 0xCF, 0x07, 0x48, 0x8D, 0x4C, 0x24}},  // vmovaps xmm0,[kNoItemIdRva]
};
constexpr uint32_t kSlotSize = 0x38;
// The list the slot search fills: it starts on its own four slots and moves to the game's heap when there are more.
struct alignas(16) SlotList {
    uint32_t capacity, count;
    uint8_t* data;
    uint8_t own[4 * kSlotSize];
};
static_assert(offsetof(SlotList, data) == 0x08 && offsetof(SlotList, own) == 0x10, "slot list layout");
using NewTransactionFn = uint64_t(__fastcall*)(uint64_t query, uint32_t reason, uint8_t flags, uint32_t zero);  // #125: r9 is passed (0)
using FindSlotsFn = uint8_t(__fastcall*)(uint64_t query, uint32_t item, int64_t amount, SlotList* out, void* definition, void* snapshot);
using MakeChangeFn = void(__fastcall*)(void* change, uint32_t item, int64_t amount, const uint8_t* slot, uint32_t slotId, uint8_t, uint32_t reason,
                                       const uint8_t* id, uint64_t, uint8_t);
using AddChangeFn = void(__fastcall*)(uint64_t tx, void* change, uint8_t flags);
using FreeChangeFn = void(__fastcall*)(void* change);
using CommitFn = void(__fastcall*)(uint64_t query, uint32_t* transaction, uint64_t* tx);
using FreeFn = void(__fastcall*)(void* p);
using DeleteTransactionFn = void(__fastcall*)(uint64_t tx, uint32_t freeIt);

// A character's own inventory, as the game files it.
struct Purse {
    uint64_t inventory = 0, storage = 0, query = 0;
    uint32_t id = 0;
    bool same(const Purse& o) const { return inventory == o.inventory || (query && query == o.query) || (id == o.id && storage == o.storage); }
};

using BalanceFn = int64_t(__fastcall*)();
using ReadyFn = uint32_t(__fastcall*)(uint32_t id, uint64_t storage);
using CurrencyDefFn = void*(__fastcall*)(uint32_t hash);
using ForEachFn = void(__fastcall*)(uint64_t owner, void* definition, void* callback);
using HudFn = void(__fastcall*)(int64_t total, int64_t cash, int64_t stash, int64_t bank);
using EntityFn = uint64_t(__fastcall*)(uint32_t handle);

// The game's in-place callback object: a 0x50-byte buffer whose payload starts at the first 16-byte boundary,
// then invoke / copy / destroy pointers. invoke(payload, element, variant) returns nonzero to keep going.
struct alignas(16) Callback {
    void* payload[10];
    void* invoke;
    void* copy;
    void* destroy;
};
static_assert(offsetof(Callback, invoke) == 0x50, "callback layout");
static_assert(offsetof(Callback, destroy) == 0x60, "callback layout");

struct Scan {
    uint32_t count;
    uint64_t items[8];
};

uint64_t g_base = 0;
int g_state = 0;  // 0 not checked, 1 usable, -1 not usable
bool g_faulted = false;
std::string g_why;

bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
    return true;
}
bool writable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)))
            return false;
    return true;
}
bool peek(uint64_t p, void* out, size_t n) {
    if (!readable(p, n)) return false;
    memcpy(out, reinterpret_cast<const void*>(p), n);
    return true;
}

// Is this the build the addresses are for, and does every function start with the bytes recorded for it?
bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t pe = 0, stamp = 0;
    if (!g_base || !peek(g_base + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !peek(g_base + pe + 8, &stamp, 4)) {
        g_why = "the game image can't be read";
        return false;
    }
    if (stamp != KEROSENE_GAME_BUILD) {
        g_why = util::fmt("needs game build 1.0.2.1 (this one is %08X)", stamp);
        return false;
    }
    for (const Sig& s : kSigs) {
        uint8_t now[12] = {};
        if (!peek(g_base + s.rva, now, 12) || memcmp(now, s.b, 12) != 0) {
            g_why = util::fmt("the game's code at %08X isn't the expected one", s.rva);
            util::log("wallet: locked: the bytes at RVA %08X don't match", s.rva);
            return false;
        }
    }
    // 0.15.5: not the lookup's first bytes, which are another mod's hook after a ViceHook reload with WardrobeStudio (Paradox101's
    // #579: Cash & Bank was locked then), but its code further on that reads the items.
    for (const item_lookup::Code& c : item_lookup::kReads) {
        uint8_t now[12] = {};
        if (!peek(g_base + c.rva, now, 12) || memcmp(now, c.b, 12) != 0) {
            g_why = util::fmt("the game's code at %08X isn't the expected one", c.rva);
            util::log("wallet: locked: the bytes at RVA %08X don't match", c.rva);
            return false;
        }
    }
    g_state = 1;
    util::log("wallet: bound (image %llX)", static_cast<unsigned long long>(g_base));
    return true;
}

// ---- guarded calls into the game. No C++ objects live in these functions (SEH rules). ---------------------
bool guardedBalance(uint64_t rva, int64_t* out) {
    __try {
        *out = reinterpret_cast<BalanceFn>(g_base + rva)();
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool guardedHud(int64_t total, int64_t cash, int64_t stash, int64_t bank) {
    __try {
        reinterpret_cast<HudFn>(g_base + kHudRva)(total, cash, stash, bank);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

bool guardedPed(uint64_t* out) {
    *out = 0;
    __try {
        const uint64_t info = *reinterpret_cast<const uint64_t*>(g_base + kInfoRva);
        if (!info) return false;
        const uint32_t handle = *reinterpret_cast<const uint32_t*>(info + kPedHandleOff);
        if (!handle) return false;
        *out = reinterpret_cast<EntityFn>(g_base + kEntityFromHandleRva)(handle);
        return *out != 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *out = 0;
        return false;
    }
}

uint32_t __fastcall collectItem(void* payload, uint64_t element, uint32_t variant) {
    Scan* scan = *static_cast<Scan**>(payload);
    const uint64_t list = *reinterpret_cast<const uint64_t*>(element + 0x08);
    const uint16_t count = *reinterpret_cast<const uint16_t*>(element + 0x10);
    const uint64_t item = item_lookup::find(list, count, kMoneyItem, variant);
    if (item && scan->count < 8) scan->items[scan->count++] = item;
    return 1;
}

// 0 ok, 1 inventory not ready, 2 currency unknown, 3 fault.
int guardedCollect(uint64_t ped, uint32_t bucketHash, Scan* scan) {
    __try {
        const uint32_t id = *reinterpret_cast<const uint32_t*>(ped + 0x0C);
        const uint64_t storage = *reinterpret_cast<const uint64_t*>(ped + 0x10);
        if (!reinterpret_cast<ReadyFn>(g_base + kReadyRva)(id, storage)) return 1;
        void* def = reinterpret_cast<CurrencyDefFn>(g_base + kCurrencyDefRva)(bucketHash);
        if (!def) return 2;
        Callback cb{};
        cb.payload[0] = scan;
        cb.invoke = reinterpret_cast<void*>(&collectItem);
        cb.copy = reinterpret_cast<void*>(g_base + kCopy16Rva);
        cb.destroy = reinterpret_cast<void*>(g_base + kNoopRva);
        reinterpret_cast<ForEachFn>(g_base + kForEachRva)(ped, def, &cb);
        return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 3;
    }
}

bool guardedWrite64(uint64_t address, int64_t value) {
    __try {
        *reinterpret_cast<volatile int64_t*>(address) = value;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// The inventory of any ped, from its reference: the game's entity for it, that entity's handle, the inventory filed under it.
bool guardedPurse(const Ped& who, Purse* out) {
    *out = Purse{};
    alignas(16) const Ped ref = who;
    __try {
        const uint64_t entity = reinterpret_cast<PedEntityFn>(g_base + kPedEntityRva)(&ref);
        if (!entity) return true;  // no entity: no purse (not a fault)
        const uint32_t handle = *reinterpret_cast<const uint32_t*>(entity + kPedHandleOff);
        if (!handle) return true;
        const uint64_t inv = reinterpret_cast<EntityFn>(g_base + kEntityFromHandleRva)(handle);
        if (!inv) return true;
        out->inventory = inv;
        out->id = *reinterpret_cast<const uint32_t*>(inv + 0x0C);
        out->storage = *reinterpret_cast<const uint64_t*>(inv + 0x10);
        out->query = *reinterpret_cast<const uint64_t*>(inv + kQueryOff);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        *out = Purse{};
        return false;
    }
}
bool guardedInventoryCash(uint64_t inventory, int64_t* out) {
    __try {
        *out = reinterpret_cast<InventoryCashFn>(g_base + kInventoryCashRva)(inventory);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// 0 taken, 1 inventory not ready, 2 refused (no transaction made), 3 fault.
int guardedPay(const Purse& p, int64_t amount) {
    __try {
        if (!reinterpret_cast<ReadyFn>(g_base + kReadyRva)(p.id, p.storage)) return 1;
        const uint32_t none = *reinterpret_cast<const uint32_t*>(g_base + kNoTransactionRva);
        uint32_t transaction = none;
        const uint8_t flags = 0;
        reinterpret_cast<PayFn>(g_base + kPayRva)(p.query, &transaction, kMoneyItem, amount, kPayReason, &flags);
        return transaction != none ? 0 : 2;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 3;
    }
}

// The same for BuckMe. *fits: how much of `amount` the account has room for (that's what is paid in). 4 = full.
int guardedBankPay(const Purse& p, int64_t amount, int64_t* fits) {
    *fits = 0;
    __try {
        if (!reinterpret_cast<ReadyFn>(g_base + kReadyRva)(p.id, p.storage)) return 1;
        void* def = reinterpret_cast<CurrencyDefFn>(g_base + kCurrencyDefRva)(kBucketHash[int(Bucket::Bank)]);
        if (!def) return 2;
        const uint32_t none = *reinterpret_cast<const uint32_t*>(g_base + kNoTransactionRva);
        uint32_t transaction = none;
        uint64_t tx = reinterpret_cast<NewTransactionFn>(g_base + kNewTransactionRva)(p.query, kPayReason, 0, 0);
        if (!tx) return 2;
        SlotList slots;
        slots.capacity = 4;
        slots.count = 0;
        slots.data = slots.own;
        const bool found = reinterpret_cast<FindSlotsFn>(g_base + kFindSlotsRva)(p.query, kMoneyItem, amount, &slots, def, nullptr) != 0;
        for (uint32_t k = 0; found && slots.data && k < slots.count && k < 64; ++k) {
            const uint8_t* slot = slots.data + k * kSlotSize;
            const uint32_t slotId = *reinterpret_cast<const uint32_t*>(slot + 0x30);
            const int64_t part = *reinterpret_cast<const int64_t*>(slot + 0x20);
            if (!slotId || !*reinterpret_cast<const uint64_t*>(slot) || !*reinterpret_cast<const uint64_t*>(slot + 8) || part <= 0) continue;
            alignas(16) uint8_t change[0x200] = {};  // the change record the game fills; zeroed first, as #125 does
            alignas(16) uint8_t id[16];
            memcpy(id, reinterpret_cast<const void*>(g_base + kNoItemIdRva), 16);
            reinterpret_cast<MakeChangeFn>(g_base + kMakeChangeRva)(change, kMoneyItem, part, slot, slotId, 0, kPayReason, id, 0, 1);
            reinterpret_cast<AddChangeFn>(g_base + kAddChangeRva)(tx, change, 0);
            reinterpret_cast<FreeChangeFn>(g_base + kFreeChangeRva)(change);
            *fits += part;
        }
        if (*reinterpret_cast<const uint32_t*>(tx + kTxChangesOff))
            reinterpret_cast<CommitFn>(g_base + kCommitRva)(p.query, &transaction, &tx);
        else
            (*reinterpret_cast<DeleteTransactionFn**>(tx))[3](tx, 1);
        if (slots.data && slots.data != slots.own) reinterpret_cast<FreeFn>(g_base + kFreeRva)(slots.data);
        if (transaction != none) return 0;
        return found && slots.count && !*fits ? 4 : 2;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 3;
    }
}

Result faulted(const char* where) {
    g_faulted = true;
    util::log("wallet: %s faulted; cash editing is off for this session", where);
    return Result::Faulted;
}

// Add `v` to a bucket (absolute = false) or make it exactly `v` (absolute = true). `before` / `after` are what the game's own getter
// reports (cash for the wallet, bank for BuckMe, whose total counts every bank stack); the wallet is held to kWalletCap, bank to kBuckMeCap.
Result apply(Bucket bucket, bool absolute, int64_t v, int64_t* beforeOut, int64_t* afterOut) {
    if (failsafe::inventoryGone()) return Result::Emptied;  // 0.15.5 (#454)
    if (g_faulted) return Result::Faulted;
    if (!check()) return Result::Unsupported;
    if (v < 1) return Result::Invalid;  // never ask for 0: the game may delete an emptied item, and then there is nothing left to change
    const bool isWallet = bucket == Bucket::Wallet;
    const int64_t limit = isWallet ? kWalletCap : kBuckMeCap;
    if (v > limit && absolute) v = limit;

    uint64_t ped = 0;
    if (!guardedPed(&ped)) return Result::NoPlayer;
    Scan scan{};
    const int walked = guardedCollect(ped, kBucketHash[int(bucket)], &scan);
    if (walked == 3) return faulted("the inventory walk");
    if (walked != 0) return Result::NotReady;
    if (scan.count == 0) return Result::NoCashItem;

    // Every stack must be what we think it is before a byte is written.
    int64_t q[8] = {};
    for (uint32_t k = 0; k < scan.count; ++k) {
        uint64_t def = 0;
        uint32_t type = 0;
        if (!peek(scan.items[k] + kDefOff, &def, 8) || !def || !peek(def + kDefHashOff, &type, 4) || type != kMoneyItem ||
            !peek(scan.items[k] + kQtyOff, &q[k], 8) || q[k] < 0 || q[k] > 1000000000000LL) {
            util::log("wallet: blocked: a cash item failed its checks (type %08X)", type);
            return Result::Invalid;
        }
    }
    int64_t qty = q[0], sum = 0;
    for (uint32_t k = 0; k < scan.count; ++k) sum += q[k];
    // What the bucket holds now, as the game counts it: the game's own getter for the wallet and for bank (it sums every stack,
    // and for bank also counts a little the stacks don't hold), so "set" ends with the game showing exactly the amount.
    int64_t now = qty, extra = 0;
    if (isWallet && !guardedBalance(kCashRva, &now)) return faulted("the balance getter");
    if (!isWallet && bucket == Bucket::Bank) {
        if (!guardedBalance(kBankRva, &now)) return faulted("the balance getter");
        extra = now - sum;  // not in any stack; left alone
    }
    if (beforeOut) *beforeOut = now;

    if (!absolute && now >= limit) return Result::AtLimit;
    int64_t target = absolute ? v : now + v;
    if (target > limit) target = limit;
    // Change the first stack by the difference. Bank (BuckMe plus any savings stack): when "set" is below what the other stacks
    // hold, they are lowered too (each keeps at least 1) so the total the game shows is the amount.
    int64_t nq[8] = {};
    for (uint32_t k = 0; k < scan.count; ++k) nq[k] = q[k];
    int64_t delta = target - now;
    if (delta >= 0 || isWallet) {
        nq[0] = qty + delta;
        if (nq[0] < 1) return Result::Invalid;  // would empty the stack (the game may delete it) or take away more than it holds
    } else {
        int64_t cut = -delta;
        for (int k = int(scan.count) - 1; k >= 0 && cut > 0; --k) {
            const int64_t take = std::min(nq[k] - 1, cut);
            if (take > 0) { nq[k] -= take; cut -= take; }
        }
        if (cut > 0) return Result::Invalid;
    }
    for (uint32_t k = 0; k < scan.count; ++k) {
        if (nq[k] == q[k]) continue;
        if (!writable(scan.items[k] + kQtyOff, 8) || !guardedWrite64(scan.items[k] + kQtyOff, nq[k])) return faulted("the balance write");
    }
    const int64_t newQty = nq[0];

    int64_t after = newQty, cash = -1, bank = 0, stash = 0, total = 0;
    bool hud = false;
    if (guardedBalance(kCashRva, &cash) && guardedBalance(kBankRva, &bank) && guardedBalance(kStashRva, &stash) &&
        guardedBalance(kTotalRva, &total)) {
        if (isWallet) after = cash;
        else if (bucket == Bucket::Bank) after = bank;
        // The "wallet updated" message is only posted for the wallet. After a bank change the screens showed about double the
        // balance (2026-12-05) while the game's getters read it right; the message is the suspect, so the bank is left to the game.
        if (isWallet) hud = guardedHud(total, cash, stash, bank);
    }
    if (afterOut) *afterOut = after;
    std::string stacks;  // every stack of this container, first one is the one changed (BuckMe is the first Bank stack)
    for (uint32_t i = 0; i < scan.count; ++i) {
        int64_t sq = -1;
        peek(scan.items[i] + kQtyOff, &sq, 8);
        stacks += (i ? "," : "") + std::to_string(sq);
    }
    util::log("wallet: %s %s %lld: %u item(s) [%s], stack %lld -> %lld; game cash %lld bank %lld stash %lld total %lld; HUD message %s",
              isWallet ? "wallet" : (bucket == Bucket::Bank ? "bank" : "stash"), absolute ? "set" : "add", static_cast<long long>(v), scan.count,
              stacks.c_str(), static_cast<long long>(qty), static_cast<long long>(newQty), static_cast<long long>(cash), static_cast<long long>(bank),
              static_cast<long long>(stash), static_cast<long long>(total), hud ? "posted" : "not posted");
    if ((isWallet || bucket == Bucket::Bank) && after != target) util::log("wallet: the game reports %lld, not the %lld that was written", static_cast<long long>(after), static_cast<long long>(target));
    return Result::Ok;
}
}  // namespace

bool supported(std::string* why) {
    if (g_faulted) {
        if (why) *why = "switched off after a fault";
        return false;
    }
    const bool ok = check();
    if (!ok && why) *why = g_why;
    return ok;
}

Result read(int64_t* cash) {
    if (g_faulted) return Result::Faulted;
    if (!check()) return Result::Unsupported;
    int64_t v = 0;
    uint64_t ped = 0;
    if (!guardedPed(&ped)) return Result::NoPlayer;
    if (!guardedBalance(kCashRva, &v)) return faulted("the balance getter");
    if (cash) *cash = v;
    return Result::Ok;
}

Result readBucket(Bucket bucket, int64_t* quantity, int* stacks) {
    if (g_faulted) return Result::Faulted;
    if (!check()) return Result::Unsupported;
    uint64_t ped = 0;
    if (!guardedPed(&ped)) return Result::NoPlayer;
    Scan scan{};
    const int walked = guardedCollect(ped, kBucketHash[int(bucket)], &scan);
    if (walked == 3) return faulted("the inventory walk");
    if (walked != 0) return Result::NotReady;
    if (stacks) *stacks = static_cast<int>(scan.count);
    if (scan.count == 0) return Result::NoCashItem;
    uint64_t def = 0;
    uint32_t type = 0;
    int64_t qty = 0;
    if (!peek(scan.items[0] + kDefOff, &def, 8) || !def || !peek(def + kDefHashOff, &type, 4) || type != kMoneyItem ||
        !peek(scan.items[0] + kQtyOff, &qty, 8) || qty < 0)
        return Result::Invalid;
    if (quantity) *quantity = qty;
    return Result::Ok;
}

Result balances(int64_t out[4]) {
    if (g_faulted) return Result::Faulted;
    if (!check()) return Result::Unsupported;
    static const uint64_t kRvas[4] = {kCashRva, kBankRva, kStashRva, kTotalRva};
    for (int i = 0; i < 4; ++i) {
        out[i] = 0;
        if (!guardedBalance(kRvas[i], &out[i])) return faulted("the balance getter");
    }
    return Result::Ok;
}

Result add(int64_t amount, int64_t* before, int64_t* after, Bucket bucket) { return apply(bucket, false, amount, before, after); }
Result set(int64_t value, int64_t* before, int64_t* after, Bucket bucket) { return apply(bucket, true, value, before, after); }

namespace {
int g_payState = 0;  // 0 not checked, 1 usable, -1 not usable
// The purse of the ped you control, when it's a wallet of its own: an NPC or model you play as that resolves to no inventory, or
// to your hidden story character's, has none (paying it would pay someone else, or nobody).
Result ownPurse(const Ped& who, Purse* out) {
    if (!game::exists(who) || who != game::me()) return Result::NoPlayer;
    if (!guardedPurse(who, out)) return faulted("finding the character's inventory");
    if (!out->inventory || !readable(out->query, 8)) return Result::NoOwnWallet;
    const Ped story = game::basePed();
    if (story != who && game::exists(story)) {
        Purse theirs;
        if (!guardedPurse(story, &theirs)) return faulted("finding the story character's inventory");
        if (theirs.inventory && out->same(theirs)) return Result::NoOwnWallet;
    }
    return Result::Ok;
}
}  // namespace

bool creditSupported(std::string* why) {
    if (!supported(why)) return false;
    if (!g_payState) {
        g_payState = 1;
        for (const Sig& s : kPaySigs) {
            uint8_t now[12] = {};
            if (!peek(g_base + s.rva, now, 12) || memcmp(now, s.b, 12) != 0) {
                util::log("wallet: paying a character and adding items are off: the bytes at RVA %08X don't match", s.rva);
                g_payState = -1;
                break;
            }
        }
    }
    if (g_payState < 0 && why) *why = "the game's payment code isn't the expected one";
    return g_payState > 0;
}

Result cashOf(const Ped& who, int64_t* cash) {
    if (g_faulted) return Result::Faulted;
    if (!creditSupported()) return Result::Unsupported;
    Purse p;
    const Result r = ownPurse(who, &p);
    if (r != Result::Ok) return r;
    int64_t v = 0;
    if (!guardedInventoryCash(p.inventory, &v)) return faulted("the character's cash getter");
    if (v < 0 || v > kMaxCash) return Result::Invalid;
    if (cash) *cash = v;
    return Result::Ok;
}

Result credit(const Ped& who, int64_t amount, int64_t* beforeOut, int64_t* afterOut) {
    if (failsafe::inventoryGone()) return Result::Emptied;  // 0.15.5 (#454)
    if (g_faulted) return Result::Faulted;
    if (!creditSupported()) return Result::Unsupported;
    if (amount < 1) return Result::Invalid;
    Purse p;
    Result r = ownPurse(who, &p);
    if (r != Result::Ok) return r;
    int64_t before = 0;
    if (!guardedInventoryCash(p.inventory, &before)) return faulted("the character's cash getter");
    if (before < 0 || before > kMaxCash) return Result::Invalid;
    if (beforeOut) *beforeOut = before;
    if (afterOut) *afterOut = before;
    if (before >= kWalletCap) return Result::AtLimit;
    const int64_t pay = std::min(amount, kWalletCap - before);
    const int paid = guardedPay(p, pay);
    if (paid == 3) return faulted("the payment call");
    if (paid == 1) return Result::NotReady;
    if (paid == 2) return Result::Refused;
    // The game books it on its own time: wait up to 1.5 s for this same inventory's cash to go up.
    for (int i = 0; i < 15; ++i) {
        WAIT(100);
        Purse now;
        int64_t v = 0;
        if (game::me() != who || !guardedPurse(who, &now) || now.inventory != p.inventory) return Result::Unconfirmed;
        if (!guardedInventoryCash(now.inventory, &v)) return faulted("the character's cash getter");
        if (v > before && v <= kMaxCash) {
            if (afterOut) *afterOut = v;
            // Your story character: the HUD's "wallet updated" message, as after a change through the wallet above.
            int64_t cash = 0, bank = 0, stash = 0, total = 0;
            const bool story = who == game::basePed();
            const bool hud = story && guardedBalance(kCashRva, &cash) && guardedBalance(kBankRva, &bank) &&
                             guardedBalance(kStashRva, &stash) && guardedBalance(kTotalRva, &total) && guardedHud(total, cash, stash, bank);
            util::log("wallet: paid %lld to %s: %lld -> %lld after %d ms; HUD message %s", static_cast<long long>(pay),
                      story ? "your story character" : "the character you control", static_cast<long long>(before), static_cast<long long>(v),
                      (i + 1) * 100, hud ? "posted" : "not posted");
            return Result::Ok;
        }
    }
    util::log("wallet: paid %lld, but the cash stayed at %lld", static_cast<long long>(pay), static_cast<long long>(before));
    return Result::Unconfirmed;
}

bool bankCreditSupported(std::string* why) {
    if (!creditSupported(why)) return false;
    static int s_state = 0;  // 0 not checked, 1 usable, -1 not usable
    if (!s_state) {
        s_state = 1;
        for (const Sig& s : kBankPaySigs) {
            uint8_t now[12] = {};
            if (!peek(g_base + s.rva, now, 12) || memcmp(now, s.b, 12) != 0) {
                util::log("wallet: paying into BuckMe and adding items are off: the bytes at RVA %08X don't match", s.rva);
                s_state = -1;
                break;
            }
        }
    }
    if (s_state < 0 && why) *why = "the game's payment code isn't the expected one";
    return s_state > 0;
}

namespace {
// Your story character's inventory: the one the game's own bank getter reads.
Result storyPurse(Purse* out) {
    if (g_faulted) return Result::Faulted;
    if (!bankCreditSupported()) return Result::Unsupported;
    if (game::transformed()) return Result::NoOwnWallet;
    uint64_t inv = 0;
    if (!guardedPed(&inv)) return Result::NoPlayer;
    out->inventory = inv;
    if (!peek(inv + 0x0C, &out->id, 4) || !peek(inv + 0x10, &out->storage, 8) || !peek(inv + kQueryOff, &out->query, 8) || !readable(out->query, 8))
        return Result::NotReady;
    return Result::Ok;
}
}  // namespace

Result creditBank(int64_t amount, int64_t* beforeOut, int64_t* afterOut) {
    if (failsafe::inventoryGone()) return Result::Emptied;  // 0.15.5 (#454)
    if (amount < 1) return Result::Invalid;
    Purse p;
    const Result r = storyPurse(&p);
    if (r != Result::Ok) return r;
    int64_t before = 0, fits = 0;
    if (!guardedBalance(kBankRva, &before)) return faulted("the balance getter");
    if (beforeOut) *beforeOut = before;
    if (afterOut) *afterOut = before;
    if (before >= kBuckMeCap) return Result::AtLimit;
    const int64_t pay = std::min(amount, kBuckMeCap - before);  // never past Kerosene's own cap; the game's account limit applies too
    const int paid = guardedBankPay(p, pay, &fits);
    util::log("wallet: BuckMe %lld: paying in %lld, the account takes %lld: %s", static_cast<long long>(before), static_cast<long long>(pay),
              static_cast<long long>(fits), paid == 0 ? "taken" : paid == 1 ? "not ready" : paid == 2 ? "refused" : paid == 3 ? "fault" : "full");
    if (paid == 3) return faulted("the BuckMe payment");
    if (paid == 1) return Result::NotReady;
    if (paid == 2) return Result::Refused;
    if (paid == 4) return Result::AccountFull;
    for (int i = 0; i < 30; ++i) {  // booked on the game's own time, as in credit() (up to 3 s: the bank can be slower than the wallet)
        WAIT(100);
        int64_t v = 0;
        if (!guardedBalance(kBankRva, &v)) return faulted("the balance getter");
        if (v > before) {
            if (afterOut) *afterOut = v;
            util::log("wallet: BuckMe %lld -> %lld after %d ms", static_cast<long long>(before), static_cast<long long>(v), (i + 1) * 100);
            return Result::Ok;
        }
    }
    util::log("wallet: BuckMe stayed at %lld", static_cast<long long>(before));
    return Result::Unconfirmed;
}

// Set BuckMe (0.12.0): up to `target` by paying the difference in, the same deposit as Add BuckMe. Never down: the game
// takes money out of the account only through a spend or a transfer, and writing the number by hand (#98's way down, to $1
// before paying the rest in) is what makes the game refuse bank transactions until a reload. An account an older Kerosene
// filled by hand is put right by loading the save again, so nothing here needs to repair it.
Result topUpBank(int64_t target, int64_t* beforeOut, int64_t* afterOut) {
    if (failsafe::inventoryGone()) return Result::Emptied;  // 0.15.5 (#454)
    Purse p;
    const Result r = storyPurse(&p);
    if (r != Result::Ok) return r;
    int64_t before = 0;
    if (!guardedBalance(kBankRva, &before)) return faulted("the balance getter");
    if (beforeOut) *beforeOut = before;
    if (afterOut) *afterOut = before;
    if (target < 1) return Result::Invalid;
    target = std::min(target, kBuckMeCap);
    if (target == before) return Result::Ok;
    if (target < before) return Result::WouldLower;
    return creditBank(target - before, nullptr, afterOut);
}

// ---- Items through the game's own transaction builder ----------------------------------------------------------------
// From ReSerendipity's pull request #223 (Add All to Wardrobe), as Gamen0ut's #236 (Fill Consumables) carries it,
// unchanged; 0.13.0's Item Spawner gives through it too. Whichever lands first, the other drops its copy.
// A shop purchase is a transaction: research/cash/NOTES.md traced one debiting the wallet and adding a worn wardrobe
// piece through the transaction natives. 0.12.0 already builds a transaction for BuckMe (guardedBankPay); this is that
// builder with the items as its changes and no cash change, so pieces come in the way the game books a purchase instead
// of through VI_GIVE_ITEM_TO_PED_ASYNC, which the game answers "status 5" and then drops (100 pieces over 50 tops and 35
// categories, 2026-12-15: none kept, the inventory tree unchanged). One transaction holds the whole batch, committed
// once: 25 pieces in one commit, so a bad batch costs 25, not 6,000.
// 0 committed, 1 inventory not ready, 2 no transaction, 3 nothing to commit, 4 fault; -1/-2 not usable / no query.
// Owned clothing is one pool (CClothingItem), made before a save loads. The game's code at 0x2EBB1D4 takes an entry from it:
// base + 0x7ED55E0 -> +0x0C how many it has, +0x10 how many are taken (lock inc there, lock dec at 0x2EBCE00).
bool clothingRoom(int* used, int* most) {
    constexpr uint64_t kPool = 0x7ED55E0, kLoads = 0x2EBB1D4, kCounts = 0x2EBB20D;
    static const uint8_t loads[7] = {0x48, 0x8B, 0x0D, 0x05, 0xA4, 0x01, 0x05};
    static const uint8_t counts[12] = {0xF0, 0x4C, 0x0F, 0xB1, 0x59, 0x20, 0x75, 0xD4, 0xF0, 0xFF, 0x41, 0x10};
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!base || getGameVersion() != KEROSENE_GAME_BUILD) return false;
    uint8_t now[12] = {};
    if (!peek(base + kLoads, now, sizeof loads) || memcmp(now, loads, sizeof loads) != 0 ||
        !peek(base + kCounts, now, sizeof counts) || memcmp(now, counts, sizeof counts) != 0) return false;
    uint64_t pool = 0;
    if (!peek(base + kPool, &pool, 8) || !pool || !peek(pool + 0x0C, most, 4) || !peek(pool + 0x10, used, 4)) return false;
    return *most > 0 && *most < 0x20000 && *used >= 0 && *used <= *most;
}
int addItems(const Ped& who, const uint32_t* items, int count, int* kept, int* refused, bool quiet) {
    if (failsafe::inventoryGone()) return 1;  // 0.15.5 (#454): not ready
    if (kept) *kept = 0;
    if (refused) *refused = 0;
    if (g_faulted) return -1;
    if (!bankCreditSupported()) return -1;  // the bytes of the transaction routines it calls
    Purse p;
    if (!guardedPurse(who, &p) || !p.query) return -2;
    __try {
        if (!reinterpret_cast<ReadyFn>(g_base + kReadyRva)(p.id, p.storage)) return 1;
        const uint32_t none = *reinterpret_cast<const uint32_t*>(g_base + kNoTransactionRva);
        uint32_t transaction = none;
        // The reason decides whether the game shows "+ item" for each piece (shared script 0x6D9B77 lists the ones it shows, kPayReason
        // is one); quiet books under one it doesn't list (Clothes Anywhere: 2,400 lines ran for minutes).
        const uint32_t reason = quiet ? 0xE4DF46D5u : kPayReason;
        uint64_t tx = reinterpret_cast<NewTransactionFn>(g_base + kNewTransactionRva)(p.query, reason, 0, 0);
        if (!tx) return 2;
        int added = 0, missed = 0;
        for (int i = 0; i < count; ++i) {
            const uint32_t item = items[i];
            SlotList slots;
            slots.capacity = 4;
            slots.count = 0;
            slots.data = slots.own;
            const bool found =
                reinterpret_cast<FindSlotsFn>(g_base + kFindSlotsRva)(p.query, item, 1, &slots, nullptr, nullptr) != 0;
            alignas(16) uint8_t slotCopy[kSlotSize] = {};
            uint32_t slotId = 0;
            for (uint32_t k = 0; found && slots.data && k < slots.count && k < 8; ++k) {
                const uint8_t* slot = slots.data + k * kSlotSize;
                const uint32_t id = *reinterpret_cast<const uint32_t*>(slot + 0x30);
                if (!id || !*reinterpret_cast<const uint64_t*>(slot) || !*reinterpret_cast<const uint64_t*>(slot + 8))
                    continue;
                memcpy(slotCopy, slot, kSlotSize);
                slotId = id;
                break;
            }
            if (slots.data && slots.data != slots.own) reinterpret_cast<FreeFn>(g_base + kFreeRva)(slots.data);
            if (!slotId) {
                ++missed;
                continue;
            }
            alignas(16) uint8_t change[0x200] = {};
            alignas(16) uint8_t id[16];
            memcpy(id, reinterpret_cast<const void*>(g_base + kNoItemIdRva), 16);
            reinterpret_cast<MakeChangeFn>(g_base + kMakeChangeRva)(change, item, 1, slotCopy, slotId, 0, reason, id,
                                                                   0, 1);
            reinterpret_cast<AddChangeFn>(g_base + kAddChangeRva)(tx, change, 0);
            reinterpret_cast<FreeChangeFn>(g_base + kFreeChangeRva)(change);
            ++added;
        }
        if (*reinterpret_cast<const uint32_t*>(tx + kTxChangesOff))
            reinterpret_cast<CommitFn>(g_base + kCommitRva)(p.query, &transaction, &tx);
        else
            (*reinterpret_cast<DeleteTransactionFn**>(tx))[3](tx, 1);
        if (kept) *kept = added;
        if (refused) *refused = missed;
        return transaction != none ? 0 : 3;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 4;
    }
}

// A GUID as the inventory records hold it and as the slot search writes its owners: the same four 32-bit words, each
// 64-bit half with its two words the other way round (in game, 16 Dec: the Duke 1922 asked for as 0000000080000000
// E7577BA440D8AFD4 was offered as 8000000000000000 40D8AFD4E7577BA4).
static uint64_t swapWords(uint64_t v) { return (v << 32) | (v >> 32); }
int addItemTo(const Ped& who, uint32_t item, const uint64_t parent[2], uint32_t slotType, int* offered) {
    if (failsafe::inventoryGone()) return 1;  // 0.15.5 (#454)
    if (offered) *offered = 0;
    if (g_faulted) return -1;
    if (!bankCreditSupported()) return -1;
    Purse p;
    if (!guardedPurse(who, &p) || !p.query) return -2;
    __try {
        if (!reinterpret_cast<ReadyFn>(g_base + kReadyRva)(p.id, p.storage)) return 1;
        const uint32_t none = *reinterpret_cast<const uint32_t*>(g_base + kNoTransactionRva);
        uint32_t transaction = none;
        SlotList slots;
        slots.capacity = 4;
        slots.count = 0;
        slots.data = slots.own;
        const bool found = reinterpret_cast<FindSlotsFn>(g_base + kFindSlotsRva)(p.query, item, 1, &slots, nullptr, nullptr) != 0;
        // Each slot entry: +0x00 the owner's GUID (16 bytes, the callback at 0x02EB8120 copies it there), +0x20 how many
        // fit, +0x30 the slot's type.
        // Only the owner asked for (its GUID with the words of each half swapped, as the search writes it): a part
        // booked into another owner's slot of the same type (the gun's own, or the unfitted standard base part's) is
        // kept but never seen on the gun (in game, 16 Dec).
        const uint64_t want[2] = {swapWords(parent[0]), swapWords(parent[1])};
        alignas(16) uint8_t slotCopy[kSlotSize] = {};
        uint32_t slotId = 0;
        int64_t slotFits = 0;
        int seen = 0;
        for (uint32_t k = 0; found && slots.data && k < slots.count && k < 256; ++k) {
            const uint8_t* slot = slots.data + k * kSlotSize;
            uint64_t owner[2];
            memcpy(owner, slot, 16);
            const uint32_t id = *reinterpret_cast<const uint32_t*>(slot + 0x30);
            const int64_t fits = *reinterpret_cast<const int64_t*>(slot + 0x20);
            ++seen;
            const bool mine = (owner[0] == want[0] && owner[1] == want[1]) || (owner[0] == parent[0] && owner[1] == parent[1]);
            util::log("wallet: slot %u for %08X: owner %016llX%016llX type %08X fits %lld%s", k, item, (unsigned long long)owner[0],
                      (unsigned long long)owner[1], id, (long long)fits, mine ? " (the one asked for)" : "");
            if (!id || (slotType && id != slotType)) continue;
            if (slotId || !mine) continue;
            memcpy(slotCopy, slot, kSlotSize);
            slotId = id;
            slotFits = fits;
        }
        if (slots.data && slots.data != slots.own) reinterpret_cast<FreeFn>(g_base + kFreeRva)(slots.data);
        if (offered) *offered = seen;
        if (!slotId) {
            util::log("wallet: %08X: %016llX%016llX has no slot %08X for it", item, (unsigned long long)want[0],
                      (unsigned long long)want[1], slotType);
            return 5;
        }
        // Its slot is full (a part already in it): a purchase can't book a second one there; the add request can (6).
        if (slotFits <= 0) return 6;
        uint64_t tx = reinterpret_cast<NewTransactionFn>(g_base + kNewTransactionRva)(p.query, kPayReason, 0, 0);
        if (!tx) return 2;
        alignas(16) uint8_t change[0x200] = {};
        alignas(16) uint8_t id[16];
        memcpy(id, reinterpret_cast<const void*>(g_base + kNoItemIdRva), 16);
        reinterpret_cast<MakeChangeFn>(g_base + kMakeChangeRva)(change, item, 1, slotCopy, slotId, 0, kPayReason, id, 0, 1);
        reinterpret_cast<AddChangeFn>(g_base + kAddChangeRva)(tx, change, 0);
        reinterpret_cast<FreeChangeFn>(g_base + kFreeChangeRva)(change);
        if (*reinterpret_cast<const uint32_t*>(tx + kTxChangesOff))
            reinterpret_cast<CommitFn>(g_base + kCommitRva)(p.query, &transaction, &tx);
        else
            (*reinterpret_cast<DeleteTransactionFn**>(tx))[3](tx, 1);
        return transaction != none ? 0 : 3;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 4;
    }
}

int slotOwners(const Ped& who, uint32_t item, uint32_t slotType, SlotOwner* out, int max) {
    if (g_faulted || !bankCreditSupported()) return -1;
    Purse p;
    if (!guardedPurse(who, &p) || !p.query) return -1;
    int n = 0;
    __try {
        if (!reinterpret_cast<ReadyFn>(g_base + kReadyRva)(p.id, p.storage)) return -1;
        SlotList slots;
        slots.capacity = 4;
        slots.count = 0;
        slots.data = slots.own;
        const bool found = reinterpret_cast<FindSlotsFn>(g_base + kFindSlotsRva)(p.query, item, 1, &slots, nullptr, nullptr) != 0;
        for (uint32_t k = 0; found && slots.data && k < slots.count && k < 256 && n < max; ++k) {
            const uint8_t* slot = slots.data + k * kSlotSize;
            const uint32_t id = *reinterpret_cast<const uint32_t*>(slot + 0x30);
            if (!id || (slotType && id != slotType)) continue;
            uint64_t owner[2];
            memcpy(owner, slot, 16);
            out[n].guid[0] = swapWords(owner[0]);
            out[n].guid[1] = swapWords(owner[1]);
            out[n].slot = id;
            out[n].fits = *reinterpret_cast<const int64_t*>(slot + 0x20);
            ++n;
        }
        if (slots.data && slots.data != slots.own) reinterpret_cast<FreeFn>(g_base + kFreeRva)(slots.data);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}

// ---- addItemAt (0.13.0): Maxello1's add request (pull request #122, examples/stash-bag-addon), carried with credit ----
// The build's add-item request takes a parent GUID and a slot; the engine builds and submits its own inventory
// transaction (its usual item and destination checks). Every RVA is checked against the game's bytes first; the
// inventory's mutex is held around it, as the engine does. Used where the slot search offers no slot of the gun's own.
namespace {
struct AddRequestFields {
    uint32_t reason = 0xE4DF46D5u;  // joaat("default")
    uint32_t reserved[6] = {};
    uint32_t item = 0;
    int32_t quantity = 0;
    uint32_t parent[4] = {};
    uint32_t slot = 0;
    uint32_t flags = 0;
    uint32_t options = 0;
    uintptr_t additionalData = 0;  // at 0x40: options ends at 0x40, already 8-aligned (no padding before it)
};
static_assert(offsetof(AddRequestFields, quantity) == 0x20 && offsetof(AddRequestFields, parent) == 0x24 &&
              offsetof(AddRequestFields, slot) == 0x34 && offsetof(AddRequestFields, additionalData) == 0x40, "the add request's layout");
constexpr uint64_t kAddManager = 0x0A922BD8, kAddMutex = 0x0AAD44E0, kAddLock = 0x00004B40, kAddUnlock = 0x04D9DAB0;
constexpr uint64_t kAddFind = 0x00B44D50, kAddConstruct = 0x05A76220, kAddFill = 0x03EA46A0, kAddValidate = 0x03EA4B70;
constexpr uint64_t kAddThread = 0x055DB994, kAddSubmit = 0x0583D700, kAddSubmitImpl = 0x01B111B0, kAddDestroy = 0x00BFE920;
const Sig kAddSigs[] = {
    {uint32_t(kAddFind), {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8D, 0xB1, 0x00, 0x78}},
    {uint32_t(kAddConstruct), {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC}},
    {uint32_t(kAddFill), {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x50, 0x8B, 0x01, 0x48, 0x8D, 0x5C}},
    {uint32_t(kAddValidate), {0x48, 0x83, 0xEC, 0x28, 0x89, 0xCA, 0xB1, 0x01, 0xE8, 0xA3, 0x13, 0x01}},
    {uint32_t(kAddThread), {0x45, 0x33, 0xC0, 0x33, 0xC9, 0x41, 0x8D, 0x50, 0x02, 0xE9, 0x52, 0x1B}},
    {uint32_t(kAddSubmit), {0xE9, 0xAB, 0x3A, 0x2D, 0xFC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}},
    {uint32_t(kAddSubmitImpl), {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x18, 0x02, 0x00, 0x00}},
    {uint32_t(kAddDestroy), {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48}},
    {uint32_t(kAddLock), {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28}},
    {uint32_t(kAddUnlock), {0x48, 0x8B, 0x01, 0xFF, 0x49, 0x10, 0x75, 0x2A, 0x49, 0xB8, 0x00, 0x00}},
    {0x04AA146A, {0x48, 0x8B, 0x0D, 0x67, 0x17, 0xE8, 0x05, 0xE8, 0xDA, 0x38, 0x0A, 0xFC}},  // mov rcx,[kAddManager]; call kAddFind
    {0x03C04879, {0x48, 0x8D, 0x0D, 0x60, 0xFC, 0xEC, 0x06, 0x48, 0x83, 0xC4, 0x30, 0x5E}},  // lea rcx,[kAddMutex]
    {0x011FC939, {0x8B, 0x05, 0x41, 0x04, 0x94, 0x09, 0x89, 0x02, 0xC3, 0xCC, 0xCC, 0xCC}},  // mov eax,[kNoTransactionRva]
};
int g_addChecked = 0;  // 0 not yet, 1 matches, -1 doesn't
bool addSigsOk() {
    if (g_addChecked) return g_addChecked > 0;
    g_addChecked = -1;
    if (!g_base || getGameVersion() != KEROSENE_GAME_BUILD) return false;
    for (const Sig& s : kAddSigs) {
        uint8_t now[12] = {};
        const bool lock = s.rva == kAddLock || s.rva == kAddUnlock;
        if (peek(g_base + s.rva, now, 12) && lock && (now[0] == 0xE9 || (now[0] == 0xFF && now[1] == 0x25))) continue;  // the layer's own, faster lock
        if (!peek(g_base + s.rva, now, 12) || memcmp(now, s.b, 12) != 0) {
            util::log("wallet: addItemAt off: the bytes at RVA %08X don't match", s.rva);
            return false;
        }
    }
    g_addChecked = 1;
    return true;
}
int guardedAddAt(int invId, uint32_t item, const uint64_t parent[2], uint32_t slot, int quantity) {
    __try {
        void* const mutex = reinterpret_cast<void*>(g_base + kAddMutex);
        reinterpret_cast<void (*)(void*)>(g_base + kAddLock)(mutex);
        int r = 1;
        __try {
            void* const manager = *reinterpret_cast<void* const*>(g_base + kAddManager);
            void* const inventory = manager ? reinterpret_cast<void* (*)(void*, int)>(g_base + kAddFind)(manager, invId) : nullptr;
            if (!inventory) {
                r = -1;
            } else {
                AddRequestFields f;
                memcpy(f.parent, parent, 16);
                f.item = item;
                f.quantity = quantity;
                f.slot = slot;
                if (reinterpret_cast<bool (*)(uint32_t)>(g_base + kAddValidate)(f.reason)) {
                    alignas(16) uint8_t request[0x200] = {};
                    reinterpret_cast<void (*)(void*)>(g_base + kAddConstruct)(request);
                    reinterpret_cast<void (*)(const AddRequestFields*, void*)>(g_base + kAddFill)(&f, request);
                    reinterpret_cast<void (*)()>(g_base + kAddThread)();  // the layer's title thread context (idempotent)
                    const uint32_t none = *reinterpret_cast<const uint32_t*>(g_base + kNoTransactionRva);
                    uint32_t id = none;
                    reinterpret_cast<void (*)(void*, uint32_t*, const void*, bool)>(g_base + kAddSubmit)(inventory, &id, request, false);
                    reinterpret_cast<void (*)(void*)>(g_base + kAddDestroy)(request);
                    r = id == none ? 1 : 0;
                }
            }
        } __finally {
            reinterpret_cast<void (*)(void*)>(g_base + kAddUnlock)(mutex);
        }
        return r;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 4;
    }
}
}  // namespace
int addItemAt(const Ped& who, uint32_t item, const uint64_t parent[2], uint32_t slot, int quantity) {
    if (failsafe::inventoryGone()) return 1;  // 0.15.5 (#454)
    if (g_faulted || !check() || !addSigsOk()) return -1;
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(who);
    if (inv == 0 || inv == -1) return -1;
    const int r = guardedAddAt(inv, item, parent, slot, quantity);
    util::log("wallet: addItemAt %08X x%d into slot %08X under %016llX%016llX: %s", item, quantity, slot,
              (unsigned long long)parent[0], (unsigned long long)parent[1], r == 0 ? "queued" : r == 1 ? "refused" : r == 4 ? "fault" : "unavailable");
    return r;
}

// ---- removeItemAt: a record out by its GUID ----
// game+114A4C0(inventory, uint32* change id, GUID*, amount, reason): looks the record up and commits the change, as the
// game's own swap does (game+1794D60, with this reason). The GUID is the engine's: game+10FF7B0 makes one of a script's.
namespace {
constexpr uint64_t kTakeOut = 0x0114A4C0, kGuidOf = 0x010FF7B0;
constexpr uint32_t kTakeReason = 0x518E5C1Cu;
const Sig kTakeSigs[] = {
    {uint32_t(kTakeOut), {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x58, 0x48, 0x89, 0xCF}},
    {uint32_t(kGuidOf), {0x44, 0x8B, 0x01, 0x48, 0x89, 0xD0, 0x8B, 0x51, 0x04, 0x44, 0x8B, 0x49}},
};
bool takeSigsOk() {
    static int s_ok = 0;
    if (s_ok) return s_ok > 0;
    s_ok = -1;
    if (!addSigsOk()) return false;
    for (const Sig& s : kTakeSigs) {
        uint8_t now[12] = {};
        if (!peek(g_base + s.rva, now, 12) || memcmp(now, s.b, 12) != 0) {
            util::log("wallet: removeItemAt off: the bytes at RVA %08X don't match", s.rva);
            return false;
        }
    }
    s_ok = 1;
    return true;
}
int guardedTakeOut(int invId, const uint64_t guid[2]) {
    __try {
        void* const mutex = reinterpret_cast<void*>(g_base + kAddMutex);
        reinterpret_cast<void (*)(void*)>(g_base + kAddLock)(mutex);
        int r = -1;
        __try {
            void* const manager = *reinterpret_cast<void* const*>(g_base + kAddManager);
            void* const inventory = manager ? reinterpret_cast<void* (*)(void*, int)>(g_base + kAddFind)(manager, invId) : nullptr;
            if (inventory) {
                alignas(16) uint64_t of[2] = {guid[0], guid[1]}, engine[2] = {};
                reinterpret_cast<void (*)(const void*, void*)>(g_base + kGuidOf)(of, engine);
                reinterpret_cast<void (*)()>(g_base + kAddThread)();
                const uint32_t none = *reinterpret_cast<const uint32_t*>(g_base + kNoTransactionRva);
                uint32_t id = none;
                reinterpret_cast<void (*)(void*, uint32_t*, const void*, int64_t, uint32_t)>(g_base + kTakeOut)(inventory, &id, engine, 1, kTakeReason);
                r = id == none ? 1 : 0;
            }
        } __finally {
            reinterpret_cast<void (*)(void*)>(g_base + kAddUnlock)(mutex);
        }
        return r;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return 4;
    }
}
}  // namespace
int removeItemAt(const Ped& who, uint32_t item, const uint64_t guid[2]) {
    if (g_faulted || !check() || !takeSigsOk()) return -1;
    const int inv = INVENTORY::_INVENTORY_GET_INVENTORY_ID_FROM_PED(who);
    if (inv == 0 || inv == -1) return -1;
    const int r = guardedTakeOut(inv, guid);
    util::log("wallet: removeItemAt %08X %016llX%016llX: %s", item, (unsigned long long)guid[0], (unsigned long long)guid[1],
              r == 0 ? "queued" : r == 1 ? "refused" : r == 4 ? "fault" : "unavailable");
    return r;
}

#else  // the simulator, and builds that aren't MSVC: nothing to call
bool supported(std::string* why) {
    if (why) *why = "needs the MSVC build on Windows";
    return false;
}
Result readBucket(Bucket, int64_t*, int*) { return Result::Unsupported; }
Result balances(int64_t*) { return Result::Unsupported; }
Result read(int64_t*) { return Result::Unsupported; }
Result add(int64_t, int64_t*, int64_t*, Bucket) { return Result::Unsupported; }
Result set(int64_t, int64_t*, int64_t*, Bucket) { return Result::Unsupported; }
bool creditSupported(std::string* why) { return supported(why); }
Result cashOf(const Ped&, int64_t*) { return Result::Unsupported; }
Result credit(const Ped&, int64_t, int64_t*, int64_t*) { return Result::Unsupported; }
bool bankCreditSupported(std::string* why) { return supported(why); }
Result creditBank(int64_t, int64_t*, int64_t*) { return Result::Unsupported; }
Result topUpBank(int64_t, int64_t*, int64_t*) { return Result::Unsupported; }
int simClothes = 200, simClothesMost = 5700;  // owned by both leads together, and the game's room
bool clothingRoom(int* used, int* most) { *used = simClothes, *most = simClothesMost; return simClothesMost > 0; }
std::function<int(const uint32_t* items, int count, int* kept)> simAddItems;  // the transaction, when a test stands in for it
int addItems(const Ped&, const uint32_t* items, int count, int* kept, int*, bool) { return simAddItems ? simAddItems(items, count, kept) : -3; }
int addItemTo(const Ped&, uint32_t, const uint64_t*, uint32_t, int* offered) { if (offered) *offered = 0; return failsafe::inventoryGone() ? 1 : -3; }
int addItemAt(const Ped&, uint32_t, const uint64_t*, uint32_t, int) { return -3; }
int removeItemAt(const Ped&, uint32_t, const uint64_t*) { return -3; }
int slotOwners(const Ped&, uint32_t, uint32_t, SlotOwner*, int) { return -1; }
#endif

}  // namespace wallet
