#include <cassert>
#include <cstdio>
#include "types.h"
#include "punch_rules.h"

int main() {
    using namespace punch;
    const Entity v{7, 0};
    const Sample first{v, 1000, {1, 1, 1}};
    Sample dent{v, 1000, {.988f, 1, 1, true}};
    auto test = [](const Sample* prev, Sample cur, bool nearBody = true, bool shot = false) {
        return landed(prev, cur, true, false, false, nearBody, shot, 5);
    };
    assert(!test(nullptr, dent));
    assert(test(&first, dent));
    assert(!test(&dent, dent));
    assert(!test(&first, dent, true, true));
    assert(!test(&first, dent, false));
    Sample other = dent;
    other.v.player = false;
    assert(!test(&first, other));
    other.v.touch = true;
    assert(!test(&first, other));
    other.v.player = true;
    assert(!test(&first, other, false));
    Sample flagged = first;
    flagged.v.player = true;
    assert(test(&first, flagged));
    assert(!test(&flagged, flagged));
    assert(test(&flagged, dent));
    Sample engine = flagged;
    engine.v.engine = .99f;
    assert(test(&flagged, engine));
    Sample hp = flagged;
    hp.hp--;
    assert(test(&flagged, hp));
    flagged.fired = 4.85;
    assert(!test(&flagged, hp));
    assert(!landed(&first, dent, false, true, true, true, false, 5));
    assert(landed(&first, hp, false, true, true, true, false, 5));
    assert(!landed(&first, hp, false, false, false, false, false, 5));
    // Old player attribution can outlast the shot cooldown. Damage keeps ticking as the player walks up.
    Sample hurt{v, 70, {}};
    hurt.v.player = true;
    Sample bleeding = hurt;
    --bleeding.hp;
    for (float distance : {2.7f, 2.5f, 1.0f, .35f}) {
        assert(!landed(&hurt, bleeding, false, false, false, distance < 3.f, false, 12));
    }
    assert(!landed(&hurt, bleeding, false, false, true, true, false, 12));  // stale target
    assert(!landed(&hurt, bleeding, false, true, false, true, false, 12));  // fighting someone else
    assert(!landed(&first, hp, false, false, false, true, false, 12)); // even fresh non-melee damage
    assert(!landed(&first, hp, false, true, true, true, true, 12));    // recent gunfire
    assert(landed(&first, hp, false, true, false, true, false, 12));   // fresh free-aim swing
    assert(!landed(&hurt, bleeding, false, false, false, true, false, 12, Travel::Bike));
    // A previous wound on a downed or recovering target is not a new hit, even with a lingering melee lock.
    hurt.v.downed = true;
    assert(!landed(&hurt, bleeding, false, true, true, true, false, 12));
    hurt.v.downed = false;
    bleeding.v.downed = true;
    assert(!landed(&hurt, bleeding, false, true, true, true, false, 12));
    assert(!landed(&hurt, bleeding, false, false, false, true, false, 120));
    assert(landed(&first, bleeding, false, true, true, true, false, 12)); // downed by this hit
    assert(!landed(&first, hp, false, true, true, false, false, 12));     // out of reach
    assert(!landed(&hurt, hp, false, true, true, true, false, 12)); // HP rose
    bleeding.v.downed = false;
    assert(landed(&hurt, bleeding, false, true, true, true, false, 12)); // new strike on a standing target
    // Same displacement, different actions. The blocker follows only the held ped through a release.
    Sample held = hp;
    auto pedHit = [&] { return landed(&first, held, false, true, true, true, false, 5); };
    held.pair.observe(1, .80f, 0.f, true, true, true);
    assert(!pedHit());
    held.pair.observe(1.12, .74f, .5f, true, true, false);
    assert(!pedHit());
    held.pair.observe(1.6, .72f, .6f, true, true, false);
    assert(pedHit());
    held.pair.blocked = true;
    assert(test(&first, held));  // independent vehicle path
    held.pair.observe(2, .42f, 6.32f, true, true, false);
    assert(!pedHit());
    held.pair.observe(3, .42f, .7f, true, true, false);
    assert(pedHit());
    held.pair.observe(4, .34f, 0, true, false, false);
    held.pair.observe(4.55, .34f, 0, true, true, false);
    assert(!pedHit());
    held.pair.observe(4.672, .34f, .41f, true, false, false);
    held.pair.observe(4.794, .38f, .84f, true, false, false);
    held.pair.observe(5.161, .71f, 1.32f, true, true, false);
    assert(!pedHit());
    held.pair.observe(5.35, .71f, 1.32f, true, true, false);
    assert(pedHit());
    held.pair.observe(6, .72f, 0, true, true, true);
    held.pair.observe(6.10, 2.2f, 0, false, false, false);
    held.pair.observe(6.30, .73f, .5f, true, true, false);
    assert(pedHit());
    // A slap marks the player as the source but can leave HP unchanged.
    Sample light = first;
    light.v.player = light.lightStrike = true;
    assert(landed(&first, light, false, true, true, true, false, 7));
    assert(!landed(&light, light, false, true, true, true, false, 7));
    assert(!landed(&first, light, false, true, false, true, false, 7));
    assert(!landed(&first, light, false, true, true, true, true, 7));
    light.pair.observe(7, .8f, 1.f, true, true, true);
    assert(!landed(&first, light, false, true, true, true, false, 7));
    // A body collision must never launch the vehicle, even when it marks damage on that frame.
    Sample contact = first;
    contact.v.touch = true;
    assert(!test(&first, contact));
    assert(!test(&contact, contact));
    Sample incidental = contact;
    incidental.v.player = true;
    assert(!test(&first, incidental));
    incidental.hp--;
    incidental.v.body = .98f;
    assert(!test(&first, incidental));
    assert(!test(&contact, dent)); // damage reported one frame after contact ends
    assert(landed(&first, incidental, true, true, true, true, false, 5));
    auto ridingHit = [&](Travel mode, bool hitVehicle, const Sample& hit) {
        return landed(&first, hit, hitVehicle, false, false, true, false, 5, mode);
    };
    assert(ridingHit(Travel::Bike, true, incidental)); // direct kick
    assert(!ridingHit(Travel::Vehicle, true, incidental));
    for (bool touching : {true, false}) {
        Sample crash = dent;
        crash.v.mount = true;
        crash.v.touch = touching;
        for (Travel mode : {Travel::Vehicle, Travel::Bike}) {
            assert(!ridingHit(mode, true, crash)); // a panel dent with the same HP
            crash.hp = 923;
            assert(!ridingHit(mode, true, crash));
            assert(!ridingHit(mode, false, crash));
            assert(!landed(&first, crash, true, true, true, true, false, 5, mode));
        }
    }
    assert(!ridingHit(Travel::Vehicle, true, flagged));
    assert(ridingHit(Travel::Bike, false, hp));
    assert(test(&first, dent));
    int cases = 0;
    for (float halfLength : {1.1f, 2.6f, 6.5f, 11.f}) {
        const Vector3 lo{-1.15f,-halfLength,-.7f}, hi{1.15f,halfLength,1.4f};
        for (int i = 0; i < 360; ++i) {
            const float a = i * 0.01745329252f;
            const float x = std::cos(a), y = std::sin(a);
            const float surface = 1.f / std::max(std::abs(x) / hi.x, std::abs(y) / hi.y);
            const Vector3 pos{x * (surface + 1), y * (surface + 1), .5f};
            assert(test(&first, dent, gap(pos, lo, hi) <= reach));
            ++cases;
        }
        assert(gap({0,halfLength + 2.5f,0}, lo, hi) > reach);
        assert(gap({0,0,5}, lo, hi) > reach);
    }
    std::printf("OK - %d approach angles and sizes, damage sources, stale flags, contact, shots and repeats\n", cases);
}
