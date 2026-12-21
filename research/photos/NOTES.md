# The 32-photo limit (2026-12-19, game 1.0.2.1)

Goal: let each character keep more than 32 photos. More notes: https://github.com/DarthPotato/gta6-mod-research

## How photos are kept [code]
- Every saved photo is an 8-byte entry `{u32 id, u32 owner, ...}` in one list of **128** shared by both characters
  (`0x1478CCE70`, count at `0x1478CDB80`; cleared by a 0x400-byte memset at `0x1428BE6D0`, filled from a 128-entry
  block at `0x142885C30`).
- On disk [run]: one file per photo in the layer's `storage` folder, `GA411_<id>` / `GA412_<id>` (318,580 bytes) plus
  `GA811_` / `GA812_` copies (213,724 bytes).
- `_GET_CURRENT_NUMBER_OF_LOCAL_PHOTOS` (`0x84E2FFF3873A9475`, handler `0x143C092F0`) counts the current
  character's entries (`0x1428C0B10` -> `0x1428BDE10`).

## The three checks [code]
| | where | what | bytes to find (the limit byte in brackets) |
|---|---|---|---|
| 1 | `0x1428C0AE6`, in the function handing out a new photo (`0x1428C0AB0`) | `cmp eax,1Fh / ja`: more than 31, no new photo | `31 c9 31 f6 e8 ?? ?? ?? ?? 89 c1 e8 ?? ?? ?? ?? 83 f8 [1f] 77 ??` |
| 2 | `0x1428BD983`, in the free-slot search (`0x1428BD910`) | after `cmp eax,80h / je` (list full): exactly 32 for this character, no slot | `3d 80 00 00 00 74 ?? 31 d2 4c 8d 05 ?? ?? ?? ?? 45 31 c9 45 31 d2 41 39 4c d0 04 41 0f 94 c2 48 ff c2 45 01 d1 48 39 d0 75 ?? 41 83 f9 [20] 75 ??` |
| 3 | `0x143C0BA05`, handler `0x143C0B9E0` of the unnamed native `0x199A58B6202B1C44` | the maximum scripts compare with: `mov qword ptr [rax],20h` | `48 8b 46 08 48 89 f9 48 c7 00 [20] 00 00 00 48 83 c4 28 5f 5e e9` |

- Check 3's users: `gamemodes` (and `gamemodes.story000`, `shared`, `saharadelivery`, `visitcow`) compare the count
  with it and show "Maximum photo storage capacity reached. The next photo taken will overwrite your last photo"
  (label `0xD71871FC`). [code]
- [run] With checks 1 and 2 raised to 64 in memory, the game saved photos past 32 (one character went from 19 to 35),
  but the scripts still said the storage was full. Check 3 raised too: being tested.
- 64 each keeps both characters inside the 128-entry list; the list-full check stays.
- The gallery's storage bar reads `UiGallery._storageCurrentValue`, `_storageTotal` and `_storageFull`
  (`data.rpf/data/ui/ui_content.rpf/phone/app_gallery/controls/gallery_app_storage_bar.zmt`). [archive]

## How check 3 was found
In vicerpf's script listings a native call reads `native native_<handler RVA>`, and text labels are pushed as
`push.i32 <signed decimal>`. Grepping the listings for the "storage full" label's decimal value found the script, and
the two natives it calls just before (the count and the maximum).
