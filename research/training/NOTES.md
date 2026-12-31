# Training Levels (game 1.0.2.1)

Player > Jason & Lucia > Training Levels (`src/training_data.cpp`, `src/training_menu.cpp`). Credits:

- EgoHeroic, issue #168: asked for strength, stamina and focus level modifiers that stay fixed.
- Daniel210191, pull request #134: the record, its writer, levels, workouts, points and locks.
- codeApe-7, pull request #160: max health (30), max stamina (31), the reward items and +10 per level, the owner and
  event-list checks, and the 1.0.2.1 Game Modes / Shared field map (its notes, below in short).
- Syarx, pull request #100 (Fitness, not merged): muscle (29) and weight (14), the character keys (joaat("jason") /
  joaat("lucia")) and the setter 0xC9441974E6FA0BD7, found for Kerosene; the reader and the stat numbers after
  worldsmith by worldsmithh (GPL-3.0-or-later, research only; core/src/body.rs).
- The Game Modes and Shared script listings on leonidapedia.wiki, which #160 checked its field map against.

## The record (#134)

`ScriptCharacterPhysique` in the Xbox 1.0.2.1 story VM, the record the phone's Fitness app shows. The game image holds
the VM arena (base at image + 0xABCE178, size at image + 0xABCE1B0, at most 64 MiB) and the map type (image +
0xABC4750). A character map links each lead's key to a scoped owner (key at +0x0C, index at +0x10, scope at +0x14:
0x25350E5C Jason, 0xB3634B85 Lucia) and the owner to its physique (+0x50). After the physique's 8-byte header:

| Offset | Field |
|---|---|
| +0x00 | character hash (0x072B3FF4 Jason, 0xD058819F Lucia) |
| +0x04 | body type: 4 x strength + weight (0..15); Lucia's special strength is type 16 at any weight |
| +0x08 | weight tier 0..3 |
| +0x0C | pending weight step (-1, 0 or +1) |
| +0x10 | calorie balance (float, -50 to 125) |
| +0x14 | strength {level, points, completed workouts} |
| +0x20 | cardio {level, points, completed workouts} |
| +0x2C | focus {level, points} |

Levels count from 0 (the app shows 1). Strength and cardio go to 3 (4 in the app); Lucia's strength has a fifth,
special level, index 4, with one body (muscle 100, weight 40 in the profile). Workouts are 0..3: three completed
workouts promote. Every write compares the bytes it replaces; a level change also sets the CurrentLevel statistic and,
for strength, the muscle attribute. Checked in game: Lucia's strength and body after a save and reload.

## Character attributes and rewards (#160, #100)

The unnamed natives 0x0CDE8ACB5D22736D (character hash -> character id), 0x5BEA2E0B99571F5A (get a base rank) and
0xC9441974E6FA0BD7 (set one) sit beside GET_ATTRIBUTE_RANK / SET_ATTRIBUTE_BASE_RANK in the executable and take the
same attribute numbers, for a character instead of a ped:

| Attribute | |
|---|---|
| 0, 1 | health, stamina (the game keeps the deficit when a maximum moves) |
| 14 | weight (40 / 60 / 80 / 100 for the four tiers) |
| 29 | muscle: Jason 40 / 60 / 80 / 100, Lucia 40 / 60 / 80 / 90, and 100 at her special level |
| 30 | max health |
| 31 | max stamina |

The story profile (story000.rpf entry 715) lists an award item per level: a regular strength gain / loss is
901F1EC7 / E327A79D, cardio D7EDE5EB / EF46A57B. Shared 3DCECF moves the maximum by the item's value, +10 or -10, on
attribute 30 (strength) or 31 (cardio). A level written straight into the record skips that settlement, so Kerosene
applies the difference itself: +10 per regular level gained, -10 per level lost, nothing for Lucia's special level,
on the character and, for the lead you play, on the live ped. Shared 3DCECF also moves the rank under the maximum
(attribute 0 or 1): it reads deficit = maximum - rank, moves the maximum, reads it again and writes rank = new maximum -
deficit. Up to 0.15.5 Kerosene moved the maximum alone, so each time a lock put back a level the game took, the rank stayed
10 lower for good (95 / 95, the game 85 / 85, the lock 95 / 85; #617). Since 0.15.6 it follows the game's rule
(`src/training_rewards.h`), the live ped with its own deficit, never the character's. A save that already lost some isn't
put right by itself. Checked in game (0.15.6, Vodka Continued, Lucia's stamina by hand): the rank followed the maximum in all seven
steps. Seen there: a maximum of 99 set to 109 read back as 100, while 100 set to 110 read back as 110; why isn't known. Not yet checked in game (0.12.0): whether the ped's maximum health follows rank 30 at once or at the
next spawn.

## Never Hungry (#274)

[Game Modes](https://leonidapedia.wiki/code/programs/gamemodes) checks elapsed simulation time in `1F9369` and
`22454C`. Event 9 records the last meal. Hunger starts after 100,800 seconds (28 game hours) and affects recovery.
Event 8 tracks sleep separately. The food handlers `2BA9A4` and `2D7EC5` also change the calorie balance. Event 2
settles weight changes (`255C96` / `263EC7` and `0BB5BD` / `1256D7`).

Player > Health & Abilities > Never Hungry uses the active lead's simulation time (owner +0x60). The event list
at physique +0x70 must have exactly one meal with a timestamp matching the owner's cached value (+0x7C).
After 12 game hours the option refreshes that entry, leaving headroom for time skips. The game updates the
hunger status itself. A suspended simulation (+0x58) or an unverified record skips the entire update.

Only a positive balance and a pending +1 are cleared. Deficits, pending losses, current weight, sleep and food
effects are left alone. A gain already applied before a poll stays applied. Switching off stops further writes.

## The visible body without a reload (after worldsmith by worldsmithh, core/src/body.rs)

The game builds the body when it dresses the character. physique +0x70 points to a list {+0x08 array, +0x10 count}, the
array holds {+0x08 capacity, 8-byte events {value, kind} from +0x28}. Event kind 6 is "dress again" (waking up uses it);
the owner's +0x58 is not zero while the game holds the body (a mission), and then the event waits. Update Body Now queues
the event and starts a switch to yourself in place (0x0D8AD85198086247; 64 bytes: from, to, model, 0, heading, indoors, 0),
stopped at stage 7 (state 0xCED1E23992A1AA21, stop 0xF96536DD12A0B022). ViceHook.log says `body update handled` when the
event left the list. Checked in game (2026-12-21).

## Search cost

The search runs for an open Training Levels page, a lock or Never Hungry. It covers up to 64 MiB of the arena, 1 MiB
a step, at most every 30 ms, then two seconds between full passes when nothing was found. Once found, it's re-checked
through the map every 0.75 s, or every 0.25 s when Never Hungry has an active character.

## Simulator

`tests/sim/training_test.cpp` builds a fake arena (map, owners, records, an ambiguous second owner) and runs two
sessions on one Kerosene folder (`KEROSENE_SIM_TRAINING=1`, then `=2`): levels, workouts, points, locks kept across a
restart, Lucia's special body, the rewards on the character and the ped, Max Out Training, and an idle search.
The first session also checks Never Hungry with a duplicate meal, a paused simulation, a surplus and a deficit.
It compares the whole fixture to catch changes to unrelated fields.
