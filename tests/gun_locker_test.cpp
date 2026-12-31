// The guns in a weapon locker (0.15.5, #432, src/gun_locker.h): which one comes out, which goes back for room, what may be
// deleted, and the block of the game's request, read here as the game reads it.
#include "../src/gun_locker.h"

#include <cstdio>

int main() {
    using namespace gunlocker;
    int failed = 0;
    auto check = [&](bool ok, const char* what) {
        printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        failed += !ok;
    };
    const Record owned{{1, 9}, kTheirs, 2}, bare{{2, 9}, kTheirs, 0}, lent{{3, 9}, kOnBody, 1}, trunk{{4, 9}, kTrunk, 5};
    size_t which = 99;
    check(plan({}, false, &which) == Do::Add, "none of it: one goes in");
    check(plan({owned}, false, &which) == Do::Take && which == 0, "theirs in the locker: that one comes out");
    check(plan({owned}, true, &which) == Do::Nothing && plan({lent}, true, &which) == Do::Nothing && plan({}, true, &which) == Do::Nothing, "on the body: nothing to do");
    check(plan({trunk, bare, owned}, false, &which) == Do::Take && which == 2, "two of theirs: the one with parts, before one in a trunk");
    check(plan({lent, trunk}, false, &which) == Do::Take && which == 1, "left in a trunk: that one, not a second one");
    check(plan({lent}, false, &which) == Do::Clear, "only a leftover: that goes first");

    check(putBack({{true, false}, {true, true}}) == 1, "no room: the one in hand goes back into the locker");
    check(putBack({{false, true}, {true, false}}) == 1, "not a lent one in hand: that would be gone");
    check(putBack({{false, true}, {false, false}}) == -1 && putBack({}) == -1, "none of theirs: the game picks");

    check(!mayDelete(owned, {owned}) && !mayDelete(bare, {owned, bare}), "a gun of theirs is never deleted");
    check(mayDelete(bare, {}) && mayDelete(bare, {owned}), "one that this give left behind may go");
    check(mayDelete(lent, {lent}), "one that was never kept may go");
    check(!mayDelete(trunk, {}), "one in a trunk stays");

    check(!missionInventory(int(0xC0000002u)) && !missionInventory(-1) && !missionInventory(0) && !missionInventory(int(0xC0000005u)), "the player's own inventory");
    check(missionInventory(int(0xC0000006u)) && missionInventory(int(0xC0000008u)) && !missionInventory(int(0xC0000009u)), "a mission's");

    Request r;
    std::memset(static_cast<void*>(&r), 0xEE, sizeof r);
    const uint64_t guid[2] = {0x1122334455667788ull, 0x99AABBCCDDEEFF00ull};
    r.fill(int(0xC0000002u), guid, Request::kTakeOut);
    const uint8_t* b = reinterpret_cast<const uint8_t*>(&r);
    uint32_t count = 0, stride = 0, inv = 0, way = 0;
    int32_t with = 0;
    const uint8_t* e = nullptr;
    std::memcpy(&count, b + 0x08, 4), std::memcpy(&stride, b + 0x10, 4), std::memcpy(&e, b + 0 * stride + 0x28, 8);
    std::memcpy(&inv, e + 0x08, 4), std::memcpy(&way, e + 0x1C, 4), std::memcpy(&with, e + 0x24, 4);
    check(count == 1 && stride == 8 && inv == 0xC0000002u && way == 2 && e[0x20] == 0 && with == -1 && !std::memcmp(e + 0x0C, guid, 16), "the request, as the game reads it");
    printf("%s\n", failed ? "gun locker: FAILED" : "gun locker: all passed");
    return failed ? 1 : 0;
}
