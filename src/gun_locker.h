// Kerosene - the guns in Jason's and Lucia's weapon lockers (0.15.5, #432): what to do when a gun is asked for, and the
// request that takes one out. No game calls in here, so tests/gun_locker_test.cpp runs it as it is.
//
// Where a gun sits under the locker (item 7A2BBA25) says whether it's kept, read in the game's code (1.0.2.1,
// research/weapons/NOTES.md):
//   7A78C04D  theirs: the record stays there whether they carry it or not, and a save keeps it with its parts.
//   1D2757A5  on the body only (2AE8F328 is treated the same): given, picked up or lent by the story. Put away, it's gone.
//   B0D77466  left in a vehicle's trunk.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace gunlocker {
constexpr uint32_t kTheirs = 0x7A78C04Du, kOnBody = 0x1D2757A5u, kOnBody2 = 0x2AE8F328u, kTrunk = 0xB0D77466u;

struct Record {
    uint64_t guid[2] = {};
    uint32_t slot = 0;
    uint32_t parts = 0;  // records right under it
};

enum class Do {
    Nothing,  // on their body already
    Take,     // it's in the locker (or a trunk): that one out
    Add,      // they don't have it: into the locker, then out
    Clear,    // only a leftover that isn't on the body: that goes first, then as Add
};
// *which: the record to take. The one in the locker before one in a trunk, and of several the one with the most parts.
inline Do plan(const std::vector<Record>& have, bool carried, size_t* which) {
    if (carried) return Do::Nothing;
    size_t best = have.size();
    for (uint32_t slot : {kTheirs, kTrunk}) {
        for (size_t i = 0; i < have.size(); ++i)
            if (have[i].slot == slot && (best == have.size() || have[i].parts > have[best].parts)) best = i;
        if (best != have.size()) {
            if (which) *which = best;
            return Do::Take;
        }
    }
    return have.empty() ? Do::Add : Do::Clear;
}

// Which gun goes back into the locker when there's no room for another of its kind: the one in their hands if it's
// theirs, else another of theirs. -1: none of those carried is (then the game picks, as it did before).
struct Carried {
    bool theirs = false, inHand = false;
};
inline int putBack(const std::vector<Carried>& kind) {
    int any = -1;
    for (size_t i = 0; i < kind.size(); ++i) {
        if (!kind[i].theirs) continue;
        if (kind[i].inHand) return int(i);
        if (any < 0) any = int(i);
    }
    return any;
}

// _REMOVE_WEAPON_FROM_PED_BY_GUID deletes any record, a gun of theirs with all its parts too. So only what was never
// kept, or what wasn't there before this give (`before`: the records from then).
inline bool mayDelete(const Record& r, const std::vector<Record>& before) {
    if (r.slot == kOnBody || r.slot == kOnBody2) return true;
    if (r.slot != kTheirs) return false;
    for (const Record& b : before)
        if (b.guid[0] == r.guid[0] && b.guid[1] == r.guid[1]) return false;
    return true;
}

// A mission's own inventory (the game's check at RVA 0x13F4AB0): nothing in it is kept.
inline bool missionInventory(int inv) { return uint32_t(inv) - 0xC0000006u < 3u; }

// The block of native 0xFC28595CA0088AF6(ped, vehicle, block), what the locker and trunk screens send (body at RVA
// 0x44EF440): how many, how far apart, then where each one is. One entry here: the inventory, the record's GUID as the
// inventory natives write it, which way, and which other entry it's swapped with (none).
struct Request {
    static constexpr uint32_t kPutAway = 1, kTakeOut = 2;
    struct Entry {
        uint32_t none[2];
        int32_t inventory;   // +0x08
        uint32_t guid[4];    // +0x0C
        uint32_t way;        // +0x1C
        uint32_t byHand;     // +0x20: only with a vehicle
        int32_t swapWith;    // +0x24
        uint32_t rest[6];
    };
    uint64_t none0;
    uint32_t count, pad0;    // +0x08
    uint32_t stride, pad1;   // +0x10
    uint64_t none1[2];
    const Entry* first;      // +0x28
    uint64_t none2[2];
    Entry entry;

    void fill(int inv, const uint64_t guid[2], uint32_t way) {
        std::memset(static_cast<void*>(this), 0, sizeof *this);
        count = 1;
        stride = sizeof(uint64_t);
        first = &entry;
        entry.inventory = inv;
        std::memcpy(entry.guid, guid, sizeof entry.guid);
        entry.way = way;
        entry.swapWith = -1;
    }
};
static_assert(offsetof(Request, count) == 0x08 && offsetof(Request, stride) == 0x10 && offsetof(Request, first) == 0x28, "the request's block");
static_assert(offsetof(Request::Entry, inventory) == 0x08 && offsetof(Request::Entry, guid) == 0x0C && offsetof(Request::Entry, way) == 0x1C &&
              offsetof(Request::Entry, byHand) == 0x20 && offsetof(Request::Entry, swapWith) == 0x24, "an entry of it");
}  // namespace gunlocker
