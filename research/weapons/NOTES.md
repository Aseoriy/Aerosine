# Weapons: Give All, the carry limits and Loadouts (2026-12-05, game 1.0.2.1)

Problem: Give All Weapons (0.8.x) kept equipping melee weapons and throwing the old ones out, one after another, and
took a long time to finish. This is why, from the game's code (offline disassembly of game_scarlett_master.exe, PE timestamp
1794606036), and what 0.9.0 does about it.

## The carry limits
A character's weapon inventory (CInventory + 0x190) holds three carry limits, filled from a constant table at
RVA 0x0616ED20 = (0, 2, 2, 2, 2, 1, 1, 50) plus a 50 written by RVA 0x0CDFDB0:

| offset | what | default | most |
| --- | --- | --- | --- |
| +0x234 | long guns (carry class 3) | 2 (+0x23C) | 50 (+0x24C) |
| +0x238 | handguns (carry class 2) | 2 (+0x240) | 50 (+0x250) |
| +0x244 | the third kind (carry class 1) | 1 (+0x248) | none |

- Room check, RVA 0x1614B50: reads the weapon's carry class (`[[item+0x28]+0x10]+0x30`), counts what is carried of
  that class (RVA 0x0D52A40) and compares with the limit above (`sub edi,[rsi+0x234 / 0x238 / 0x244]`). Class 1 is
  only counted for items the check at RVA 0x1138050 accepts. Only protagonist / mission inventories are limited
  (RVA 0x4FD5EE0).
- Long-gun setter RVA 0x1AAC8D0 (native INVENTORY::_SET_LONGARM_CARRY_LIMIT 0x8534B36C6846E0EF, body RVA 0x4AA1460:
  inventory lookup RVA 0x0B44D50 on the manager at RVA 0x0A922BD8, then the setter on +0x190). Handgun setter RVA
  0x1AACA00 (no native). Both clamp to the "most" field and, when the new limit is lower than what is carried,
  remove the extra weapons (RVA 0x2EC0D10, reason 0x8F86DE4F). No setter exists for the third kind.
- The game's community docs describe the same: 2 handguns, 2 long guns, 1 melee.

## The give
VI_GIVE_ITEM_TO_PED_ASYNC (0xF6B90B9A3B4F8493, body RVA 0x192CE10, request built at RVA 0x192DA80):
the native's 48-byte block after the ped is {guid 16 bytes, item, count mode / count, reason, landing}.
- landing low half (RVA 0x192DE36): 0 -> request +0x28 = {equip 1, selector 1}; 1 -> {1, 2}; 2 -> request +0x81 = 1
  (skip the room check) with no selector (the submit RVA 0x2EE4C60 then uses 2 * !skip = 0).
  The game's own default selector, when none is given, is 2: the pickup behaviour.
- landing high half -> request +0x7C, what to do when the room check fails (RVA 0x2EE4C2C -> 0x5D192E0):
  0 refuse, 1 drop the weapon in that place as a world pickup (RVA 0x5BB2730), 2 remove it (RVA 0x2EC0C50).
- Kerosene 0.8.x gave with landing 1 (selector 2, the pickup behaviour). letilav0/VISE submits the same request
  with selector 1 and reports no drops ("slots full?" at worst); KillianG/gta6-cheat-menu (loadout path) reports a
  weapon past the limit "goes to your inventory without being equipped".
- So the melee trail: each new melee took the one place melee has, and the game dropped the old one, like picking
  one up in the world. With ~30 melee weapons that is ~30 drops. Each give also waited up to a second after the
  game had already answered, so the list took minutes.

## First try (0.9.0 test build 1, tested in game 2026-12-05): did NOT work
- Raised the three limits to 50 and gave every weapon with landing 0. Result: still exactly 2 assault rifles and
  2 pistols carried, and the melee loop got no better ("equipping and throwing them all out on loops").
- So the numbers are not what decides what you carry: the weapons sit on fixed places on the body (the ped weapon
  component's 18-entry attach map at +0x1410 +0x88; VISE lists 18 attach points, waistband = 13), 2 + 2 + 1.
- The melee loop is the equip animation ("take the new one, throw the old one") queued once per give: gives come
  every few frames, the animation takes about a second, and the old weapon still counts as owned until it plays,
  so a check right after the give never sees it go.

## Second try (test build 2, tested in game 2026-12-05): Give All with landing 2 (store)
- The melee loop stopped (nothing equipped, nothing thrown). But the wheel still showed 2 rifles and 2 pistols and
  couldn't scroll: the wheel is the body's 2 + 2 + 1 places, nothing else. "Give all" can't fit, so it was dropped.

## What 0.9.0 ships: Loadouts (src/weapons.cpp), tested in game 2026-12-06: works
- Removal: WEAPON::_REMOVE_PED_WEAPONS_OF_TYPE (0xEA2BB98924C11E6C, body RVA 0x4AA5F00 -> 0x2EE6AD0) walks the ped's
  weapon items and, for the FIRST one whose carry class matches and that has a body object (item +0x38, so only
  weapons on the body), calls RVA 0x2EC0D10 with reason 0x8F86DE4F -> 0x1794D60 -> the remove transaction
  (0x114A4C0, the same one _REMOVE_WEAPON_FROM_PED_BY_GUID submits). Removed, not dropped, not stored.
  _REMOVE_ALL_PED_WEAPONS_OF_CATEGORY (0xB6BD7F776A5B4AEC -> 0x2EE6D30) does the same for every item of the class,
  stored ones too, so it isn't used.
- Carry class per weapon: the lookup at RVA 0x0081790 (item definition by hash, a read-only table search) and
  [[def + 0x28] + 0x10] + 0x30, exactly what the room check reads (carry.cpp weaponClass, sig-checked, SEH).
- Kinds: group Melee -> melee, Throwables -> throwable, else class 3 long gun, 2 handgun, 1 melee place; unknown
  class falls back on the group (Pistols / Revolvers handgun, Tools & Other not placed, the rest long gun).
- Carried = WEAPON::IS_PED_CARRYING_WEAPON (body RVA 0x4AA7F90 -> carried-set lookup 0x1AEEA60).
- Equip a loadout, per kind it names (long guns, handguns, melee): if anything you carry of that kind isn't in it,
  remove by class until none is left (each removal waits up to 45 frames for something to go; a removal that takes
  another kind gives it straight back and stops); then give each weapon with landing 0 (equip where there's room);
  if it still isn't carried after 30 frames, landing 1 with no-room mode 2 (Fit::SwapRemove: the game replaces one
  and removes it, RVA 0x5D193E1 -> 0x2EC0C50). Throwables: given with landing 0 (no removal). Full ammo; first long
  gun (else handgun) in hand.
- Single weapon from Give Weapons: landing 0, then SwapRemove. Never the drop.
- carry.cpp raise / restore stay for the lab only.

## Checked in game (2026-12-06)
- Presets, saved loadouts and the builder equip as listed; nothing lands on the ground, no throw animations; the
  wheel shows the loadout.

## Still open (research)
- `loadout` (lab): each carried weapon's kind and carry class, e.g. which class melee weapons have (1 expected).
- `carry` (lab): the three limits. `carry on|off`.
- `wfit HASH 0|1|2|3`: one give with each landing (1 = the pickup swap, dropping when full; 3 = swap removing).

Credit: letilav0/VISE (MIT) docs/re-deep/inventory-weapons-combat-1.0.2.1 for the limit fields and the request
layout; KillianG/gta6-cheat-menu (MIT) for the in-game behaviour past the limit. Rechecked here against the binary.

# Recoil and spread (#214, #195): research started 2026-12-16

No native touches the player's own recoil or spread (`_SET_PLAYER_LOCAL_ACCURACY_FLOOR_MODIFIER` and
`_SET_ACCURACY_AGAINST_LOCAL_PLAYER_MODIFIER` look like AI accuracy against you). The field names aren't in the exe as
text; they're joaat hashes of the GTA V CWeaponInfo names, used as immediates in the stat getters:

| field (GTA V name) | hash | getter RVA | default read from |
| --- | --- | --- | --- |
| AccuracySpread | C580A49F | 0xC919F0 | stats + 0x24 |
| RecoilAccuracyMax | 648541A7 | 0xB1D720 | stats + 0x50 |
| RecoilErrorTime | FE789124 | 0xC918B0 | stats + 0x54 |
| RecoilRecoveryRate | F2E05687 | 0xC91820 | stats + 0x58 |

- stats = `[[[w + 0x28] + 0x28] + 0x68]` with w the getter's `this`. Each getter then asks RVA 0x5334830 with the
  field hash (key built by 0x5FD8F0, type tag 0xE4DF46D58451F94F) for an override (attachments / modifiers) and uses
  it when there is one, so a weapon with a modifier may ignore the base value.
- AccuracySpread getter: modes 3 / 4 of the owner's weapon state (RVA 0xC91AB0) take their spread from 0x2515780 /
  0x2515810 instead. The caller 0xC91940 returns spread * (1 - accuracy) (accuracy squared unless a global flag is set).
- Also seen: AccuracyModifier (663A23B4) at RVA 0xB1C8D3, RunAndGunAccuracyModifier (76038829), BatchSpread
  (FE4F6A6A), RecoilAccuracyToAllowHeadShotAI / Player. Not hit: RecoilShakeAmplitude, TimeBetweenShots, the
  camera-shake names (the visual kick may live elsewhere).
- Lab: `wstat [HASH]` dumps both candidates for the stats block ([[def+0x28]+0x68] and [[[def+0x28]+0x28]+0x68],
  def = lookup rva 0x0081790); `wpokef ADDR FLOAT` writes one value.

## Tested in game (2026-12-16, Vodka, Jason, assault rifle 298D4E30, no attachments)
- stats block = `[[def + 0x28] + 0x68]` (the s1 candidate; one more hop down is garbage). The rifle's values: +0x24
  AccuracySpread 2.5, +0x4C 0.15, +0x50 RecoilAccuracyMax 1, +0x54 RecoilErrorTime 0, +0x58 RecoilRecoveryRate 1,
  +0x5C 0.175. Plain floats, writable; the write holds (read back) and takes effect on the next shot.
- AccuracySpread 2.5 -> 0: "the bullets land way tighter". The HUD circle still opened up while firing.
- RecoilAccuracyMax 1 -> 0 on top: "circle stays small" (the bloom capped at none).
- The block is per weapon type, so it changes the weapon for everyone who uses it, until the game restarts (or it's
  written back). Camera kick: not checked yet.
- +0x5C grows the bloom per shot; +0x68 must stay (at 0 the circle sits at its widest the moment you aim).

## The climb (No Recoil), found 2026-12-16
Not fake mouse input: the look input (camera node +0xA70) and the raw stick stay at 0 while the pitch climbs.
- Camera side: the aim update RVA 0x420A0E0 adds a per-frame pitch delta (angle node +0x1F0, heading +0x50) and the
  result is copied back into the base every frame (0x420A189, 0x6777C7, 0x2A6930, 0x4208D90), so each kick stays.
  +0x1F0 is filled by a generic port (0x2A6690, don't patch) from a contributor written by the camera's weapon-follow
  node (vtable g+65BAB10, RVA 0x17B2A50): (vector now - vector last frame) * 0.9638889 (global constant at 0x6159B38).
- The vector is [state + 0x30]. The path, as the camera takes it (0x17B2C40): the ped's entity id at CPed + 0x9C
  (type bits 0x3E0000 = 0x60000) through RVA 0x4F3A1D0 to its pool object; that + 0x1410 through RVA 0x50975B0(this, 0)
  to the owner; [owner + 0xBB0] is a holder of the held weapon's recoil states, an array at +0x10 with the count at
  +0x28 (the rifle: 3 states, patterns 0x40 bytes apart; the camera's is the second). CPed + 0x1410 itself is empty:
  passing it gives no owner. state: +0x00 recoil pattern, +0x08 clamp box, +0x10 / +0x20 / +0x30 three vec4 stages (the camera follows +0x30),
  +0x40 shots fired. All zero at rest.
- RVA 0x504F7B0 eases +0x10 -> +0x20 -> +0x30 (curves in the pattern at +0x10 / +0x18). RVA 0x4EA990 (once per shot)
  sets the target +0x20 = clamp(kick) + +0x30: the kick is drawn by 0x4EABB0 from the pattern entry for the current
  shot count (0x4EAB10), scaled by a constant (x) and a tunable (joaat 0x1C6D3AF6, y) read by 0x4EAB50.
- Pattern: entries at [+0x30] (count word [+0x38]), 0x18 bytes each {int first shot, list of boxes, word count}.
  Boxes (vtable g+63E5680) hold min at +0x10 and max at +0x20 (vec4). Rifle 298D4E30: one box, x -1..1, y 0..2; clamp
  box (also g+63E5680, [pattern + 8]) 0/-10..10/20.
- Zeroing the box's min and max (+0x10..+0x2C): "seems good", no climb (in game, rifle, 2026-12-16). Patterns live
  in a table keyed by hash (seen from 0x12E60CC60); the weapon definition doesn't point at them directly, so Kerosene
  reaches the held one through the ped's recoil state.
- In Kerosene (Weapons > Bullets & Gun Modes, 2026-12-16): No Recoil walks every state in the holder and zeroes every
  g+63E5680 box of each pattern; "works perfectly fine", on while firing stops the climb, off brings it back. No
  Spread zeroes +0x24 and +0x50 of the held weapon's stats; on and off both checked on the Duke 556. Both keep the
  values they replace and put them back when turned off and when Kerosene unloads (DllMain): without the unload step
  a reload with No Spread on left the Duke at 0 / 0 with nothing kept to restore it.

This section is Gamen0ut's research from pull request #242 (2026-12-16), carried as he wrote it. 0.13.0 also
scales +0x54 / +0x58 / +0x5C (Gunplay: Bloom While Firing, Bloom per Shot, Bloom Recovery) from the same block.

## The weapon locker, and guns a save keeps (0.15.5, #432), read in 1.0.2.1's code, 2026-12-28
Not tried in game by us yet. esurfing-BYG found the way (one record in the locker, then that one taken out) and tried it in game.
- A gun is a record under the locker (item 7A2BBA25) of the lead's own character node. Its slot says what becomes of it:
  - 7A78C04D: the locker's own slot (list A at RVA 0x2EBD1A0, asked by 0x4E2EE0). The record stays whether the gun is carried or not.
  - 1D2757A5 and 2AE8F328: on the body only (list B at 0x2EBE080). The record goes when the gun leaves the body. The game's give
    puts its guns in 1D2757A5, so a save doesn't keep them.
  - B0D77466: a vehicle's trunk (0x2EE5710).
  Whether a gun is on the body isn't in the record: IS_PED_CARRYING_WEAPON says it.
- Taking one out or putting it away: native 0xFC28595CA0088AF6(ped, vehicle, block), handler 0x44C2650, body 0x44EF440 (its only
  caller). The block: +0x08 how many, +0x10 how far apart, +0x28 pointers to the entries. An entry: +0x08 inventory id, +0x0C the record's GUID
  (16 bytes as they are in the record), +0x1C way (1 put away, 2 take out), +0x20 by hand (with a vehicle only), +0x24 the entry it's swapped with (-1
  none). With vehicle 0 it's read during the call and nothing of the block is kept. It doesn't look for room. One that isn't in
  the locker's own slot is moved to 1D2757A5 first.
- 0xC498B5E24B6DE1D7(ped, out) is the GUID of the gun in hand, written by the same routine as the records' (0x1079700).
- _REMOVE_WEAPON_FROM_PED_BY_GUID (0x6E7EEB7AAE3C48EA) deletes any record, one in the locker's own slot with its parts too. 0.14.1 to 0.15.0 called it
  after a give that didn't work, and took a gun that was put away for a leftover (gun_locker.h: mayDelete).
- _REMOVE_PED_WEAPONS_OF_TYPE (0xEA2BB98924C11E6C) puts one of theirs back into the locker, and removes one that's on the body only.
- The third carry class (melee): the room check (0x1614B50) counts only what 0x1138050 accepts (0xD52A40 with r8b 0), but _REMOVE_PED_WEAPONS_OF_TYPE takes
  the first of that class, whatever it is. So Kerosene never counts a throwable there, and with one carried it removes by the record.
- Missions have inventories of their own: ids 0xC0000006 to 0xC0000008 (0x13F4AB0). The player's is another one (0xC0000002 seen).
- Not known: whether the game puts a new record's own parts on it (Kerosene looks, and fits the stock ones when there are none), and
  whether the request works everywhere (in a vehicle, say).
