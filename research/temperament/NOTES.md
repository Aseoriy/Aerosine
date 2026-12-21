<!-- From lixiangwuxian's pull request #35 (0.10.1). -->
# Criminal Profile / Temperament research (2026-12-09, game 1.0.2.1)

Goal: View, modify, and lock Jason's and Lucia's Criminal Profile stage (Professional, Hardened, Violent, Psycho, Irredeemable; issue #18).

## How the game stores it
- Internal name: `Temperament` (`joaat("temperament") = 0xB3D8D3F0`, persistent script thread `ptTemperament`, UI sprites `blip_emoji_temperament_*`).
- Managed by a C++ singleton (`*(base + 0x0A94B7A8)` on build `0x6AF783D4` / `1794606036`), NOT in `CStatsDataMgr` and NOT in `CPedAttribute`.
- Per-protagonist entries live in a Swiss-table (`mgr + 0x148` group count, `mgr + 0x150` groups, stride `0x170` per slot) keyed by:
  - Jason: `joaat("jason") = 0x257E5BAC` (`charHash = joaat("player_jason") = 0x072B3FF4`)
  - Lucia: `joaat("lucia") = 0x2FE5AF54` (`charHash = joaat("player_lucia") = 0xD058819F`)
- Key fields on each `CTemperament` object (slot + `0x08`):
  - `+0x144` (`float`): current score, clamped to `[-100.0, +10.0]` (`cfg + 0x20`, `cfg + 0x24`).
  - `+0x148` (`int32`): lock/state flag; `3` = permanently locked Irredeemable (`0` = normal).
- `ScoreToTier` (RVA `0x051CCC70`) maps the float score to tier indices using `cfg + 0x28/+0x30`:
  - `score > -11.0f` (`-10.9` .. `+10.0`): tier `7` (Professional)
  - `-41.0f < score <= -11.0f`: tier `5` (Hardened)
  - `-71.0f < score <= -41.0f`: tier `4` (Violent)
  - `score <= -71.0f` (`-100.0` .. `-71.0`): tier `2` (Psycho)
  - `state == 3`: Irredeemable (overrides normal tier progression until cleared)

## Script natives (all present in `sdk/vicehook/inc/natives.h` under `PLAYER`)
Because the game exposes direct script natives for every getter and setter, Kerosene does not need hardcoded memory offsets or direct writes:

| Hash | Impl RVA (1.0.2.1) | Signature | Behavior |
|---|---|---|---|
| `0xDBC5FD94E329B1B7` | `0x04516290` | `float (int charKey)` | Reads `*(float*)(obj + 0x144)` |
| `0x4FA3A918D3A62600` | `0x0450FB70` | `void (Hash charKey, float value)` | Writes `*(float*)(obj + 0x144)` |
| `0x6FD083FFCF8D1155` | `0x045162C0` | `int (Hash charKey)` | Calls `ScoreToTier(*(float*)(obj + 0x144))` |
| `0x8E7E5529D775CC9F` | `0x045162F0` | `int (int charKey)` | Reads `*(int32_t*)(obj + 0x148)` |
| `0xB99BA0E3611EFFBB` | `0x0450FBE0` | `void (int charKey, int state)` | Writes `*(int32_t*)(obj + 0x148)` |

## In-game verification (2026-12-09, larp, build 1794606036)
- Initial reads matched the in-game pause menu:
  - Jason (`0x257E5BAC`): `0xDBC5FD94E329B1B7 -> 0xC2C80000 (-100.0f)`, `0x6FD083FFCF8D1155 -> 2 (Psycho)`, `0x8E7E5529D775CC9F -> 0`.
  - Lucia (`0x2FE5AF54`): `0xDBC5FD94E329B1B7 -> 0xC1C80000 (-25.0f)`, `0x6FD083FFCF8D1155 -> 5 (Hardened)`, `0x8E7E5529D775CC9F -> 0`.
- Calling `0x4FA3A918D3A62600(0x257E5BAC, +10.0f)`:
  - Immediately returned `0x41200000 (+10.0f)` and tier `7 (Professional)`, remained stable across subsequent ticks, and updated the pause menu Criminal Profile display to Professional immediately.

## Events and their weights (2026-12-19, game 1.0.2.1)

Goal: know which actions change the criminal profile and by how much, to exempt some of them in a mod (knocking out
a civilian who is calling the cops; hitting bikers). Builds on the sections above (score at `+0x144`, tiers) and on
criminal/NOTES.md (the "transition" native). Static analysis of the files and the code, traced with the help of
OpenAI's Codex and checked again against the game; **not tested in game yet**. More notes:
https://github.com/DarthPotato/gta6-mod-research

### The event table [archive]
- The weights are in the *story* tuning file
  `pack/story000/story000.rpf/levels/americas/script_data.rpf/temperamenttuning.zmt` (60,960 bytes), not in
  `data.rpf/data/tune/temperamenttuning.zmt` (7,040 bytes, 16 records keyed by story-flow ids from `flow_core.zmt`).
- At `+0xFB0` a `DEFAULT` record (`0xE4DF46D5`, ints 64 and 563), then a 64-bucket map from `+0x1250`, stride
  `0x1D0`: 16 control bytes (`0x80` bit = empty slot), then 16 records of 28 bytes:
  `{u32 event, f32 weight, i32 a, i32 b, u32 ticker label, u32 flags, u32}`. All 563 events decode this way.
- Weights run from -10 to +10: 178 negative, 269 positive, the rest 0. Examples:

| event | offset | weight | a, b | ticker | flags | seen as |
|---|---|---|---|---|---|---|
| `0xCE04A112` | `+0x168C` | +1.0 | 0, 0 | `0x69E37F77` "Non-Lethal" | `0x61` | |
| `0x7F73652E` | `+0x24D4` | -0.5 | 0, 0 | | `0x80004` | a knockout branch [code] |
| `0x295CE3AE` | `+0x1F9C` | -2.0 | 0, 0 | | `0x404` | another knockout branch [code] |
| `0x6B619C0B` | `+0x7850` | -2.0 | 0, 0 | | `0x80404` | rider branch [code] |
| `0x974E9ADD` | `+0x72A8` | -1.0 | 0, 0 | | `0x80404` | rider branch [code] |
| `0x18947A2C` | `+0x70F4` | -2.0 | 0, 0 | | `0x404` | rider branch [code] |
| `0xA03E7082` | `+0x4E30` | 0 | 1, 0 | | 0 | criminal/NOTES.md's "up" action |
| `0x5BF31C91` | `+0x79CC` | 0 | 0, 1 | | 0 | its "down" action |
| `0x6D9937B9` | `+0x6790` | 0 | 0, 1 | | `0x4` | its "down" action from tier 4 |

  So the "transition" actions are weight-0 events whose `a` / `b` step the tier up / down, which fits one tier per
  call there. [guess: what `a` and `b` mean exactly]

### How an event reaches the score [code]
- Native `0x708516B9C4A33070 (int character, int event, Entity victim)`: the 16-byte third argument is the victim
  (criminal/NOTES.md passes a zero vector). Scripts call it 146 times in `gamemodes.story000`.
- Handler `0x1444FC1C0` (RVA `0x44FC1C0`) -> `0x14451CE00` (`56 57 48 83 EC 28 4C 89 C6 89 D7 89 54 24 24`;
  ECX character key, EDX event, R8 the victim) -> `0x1428493D0`: per-victim repeat counters, then the event's record
  (falling back to `DEFAULT`), the weight adjusted by flags, tier and character, added to the score at `+0x144`
  (`0x142848A55: vaddss xmm7,xmm6,[rdi+144h]`), clamped and stored (`0x142848C04`).
- `0x14451CE00` gets character, event and victim together: a hook there can drop chosen events for chosen victims.
  [guess: no side effects of skipping it found yet]

### Bikers [code]
- `gamemodes.story000` `0x2DA4F9`..`0x2DA5BC`: the script gets the victim's vehicle (`GET_VEHICLE_PED_IS_USING`) and
  its model, compares it with `eboost` (name64 `0x8EA8FC103C513F9A`) and `mobilityscooter` (`0x3CBD42C50F146E14`),
  and submits rider events through `native_44fc1c0` (the native above). Bicycles, motorcycles and e-scooters: being
  traced.

### Knockouts [code]
- The script tests `WAS_PED_KNOCKED_OUT` and submits `0x7F73652E` or `0x295CE3AE`, among others in melee handling,
  depending on the victim's class (civilian, gang, law, criminal; fleeing, cowering). Which branch a knocked-out
  witness who is calling the police takes: being traced.
