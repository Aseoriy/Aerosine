# Wardrobe and ped outfits: what is known (2026-12-05, game 1.0.2.1)

Working today (src/wardrobe.cpp): the story characters' clothes are inventory items under character 0x4F31C2D3 >
wardrobe 0x350BCC77 (slot 0x3DABBFA7); _INVENTORY_EQUIP_ITEM_WITH_GUID wears an owned item, VI_GIVE_ITEM_TO_PED_ASYNC adds one.
Known gap: the on-screen look doesn't always update after a wear (README, known limitations).
Not available: clothing components on other peds (no component/variation natives in the 6,829-native list); outfit
variants of a ped model work (Peds menu).

Leads from other projects (not tried in game unless noted):
- letilav0/VISE (`docs/re-deep/player-swap-and-mods-1.0.2.1.md`, `discovered-unnamed-natives`): story-character outfit natives
  _SET_PERSCHAR_OUTFIT 0x12E2F421D207632D (character hash, outfit hash) and its getter 0x8213FCAC2369AA2B. Kerosene's lab
  command `pout CHAR [OUTFIT]` already calls both, so the probe is `pout 0x<character hash>` to read, then with an outfit hash.
  Others listed there: _COPY_PED_OUTFIT_TO_COLLECTION, _INSERT_OUTFIT_COLLECTION_ITEM, _REQUEST_OUTFIT_FROM_MODEL.
- Travers' closed-source trainers claim to wear any clothing item by name (colour variants, full outfits, situational outfits), so
  it is possible; how isn't public.
- Save editors only cover money, ammo and stats on PS5 saves.
Next step if picked up: after a wear, call the outfit-refresh natives above on the character to see whether the look updates.

## 2026-12-07: Take Off Everything (GitHub issue #13, arcalone) and the MetaPed path
Why the inventory way failed (arcalone's in-game test): clearing the worn flags and respawning the character
(rebuildStoryCharacter) dresses it from its outfit again; the same items were back about a second after the rebuild,
with the story outfit override at zero throughout. Two more bugs: the body items (Female 0xF31883A7, Male 0x28B9713F)
are in the catalog under "Other", so they were sent for removal (and could be taken off by putting on another "Other"
piece, and showed under Wearing Now); and the counter counted requests, not results.

The fix works on the live ped, through the game's own MetaPed code (arcalone's approach; their patch wasn't
downloadable from the issue, so this was rebuilt from the issue's description and checked against
game_scarlett_master.exe 1.0.2.1 with capstone):
- 0x027AB720 `void (CPed*, const {u32* cats; u32 count; u32 pad}*, removedOut* | null, u8 flags)`: reads the ped's
  ECS handle at +0x9C, gets its MetaPed object (0x00FE83B0), calls 0x03998880, which removes every component in those
  categories (0x027A9AA0: walks the list, matches definition +0x54), optionally copies the removed 0x14-byte records
  out, queues the look's rebuild (0x02798B60) and stores the flags at +0x3CD. flags 0 = the ped's default (byte +0x2A
  of 0x04E59150's component); 0x1D is what arcalone tested in game. Callers: _0x115D54F1C14FDA93 (via 0x027C62F0, with
  a fixed list of 6 categories from 0x01D8E300) and three internal ones.
- Component list of the MetaPed object: count +0x160, blocks of 3 at +0x168 + (i/3)*8, entry (i%3)*0x28, entry +0 the
  definition, definition +0x54 its category (0x027A9AA0 and 0x03998B20, which looks for `heads` this way).
- CPed* from the entity reference: 0x0526E340 (the resolver the ped natives use; type check 0x94821659).
- Category names: settings.zmt (tools/re/cat) has the category table (member 6ebbb1f6, 241 entries, joaat names).
  Matching hashes against the public names list, clothing words and the game's `alt` / `proxy` prefixes named 211 of
  them: metaped_categories.txt. The body is two layers, `basetops` and `basebottoms` (arcalone's "both base-body
  categories"); `heads`, `eyes`, `teeth`, `eyelashes`, `hair`, `hairstrands`, `beard`, `fingernails`, `fullbody` are
  the rest of the person. Underwear: `undies`, `bras`, `lingerie`; `swimsuit`.
- src/metaped.cpp: removes the clothing categories (tops, jackets, pants, shoes, socks, gloves, armour...) and the
  accessories (hats, glasses, masks, jewellery, bags, holsters...), each with its alt / proxy variants, only when the
  ped has both body layers (otherwise accessories only); never the body, head, hair or underwear; reads the list back
  at 0.3, 1, 2.5 and 4 s and removes again once anything that came back. Unknown categories are never touched.
- Not done: putting removed pieces back on a borrowed model (the removed records can be copied out, and 0x039989B0 /
  0x03998A60 add components, but nothing is tested); a story character is dressed again by respawning it.

### In-game check
1. As Lucia (and Jason): Wardrobe > Take Off Everything. Expect "Lucia: N pieces off" and in ViceHook.log
   `wardrobe: take off everything on Lucia: ran; body layers there; asked N [...], off N, back 0`. On screen: underwear,
   hair and face as before. Wait 10 s and walk around: nothing comes back.
2. lab `mped` before and after lists the categories by name; `mped strip` does the same as the menu with full detail.
3. Put Clothes Back: dressed again from the wardrobe.
3b. Stay Undressed (reported 2026-12-07: walking into the safe house dressed the character again): turn it on outside, walk into the safe house and out again; nothing should stay on for more than about half a second, ViceHook.log shows `wardrobe: stay undressed: N back [categories], taken off`. Put Clothes Back or putting anything on switches it off.
4. Become a model in Peds (cs_chester, an a_m_ ambient ped): Take Off Everything. A model whose clothes hold its skin
   says "accessories only" and keeps its clothes.

## In-game result 2026-12-07: Jason has no body layers listed
First test as Jason (Take Off Everything, build 1.0.2.1): "Jason has no body under its clothes: only accessories come
off, and it wears none". His live look lists neither `basetops` nor `basebottoms`, so the rule "clothing only comes off
a ped with both body layers" (written from arcalone's Lucia and Chester tests) kept his shirt and trousers on. A story
character's body comes from the wardrobe (the Male/Female body item), so `metaped::strip(p, bodyKnown)` now strips
Jason and Lucia regardless (`StripResult::bodyAssumed`); any other model still needs both layers. ViceHook.log now has
`wardrobe: take off everything on Jason had [every category]` before the result line, and the lab command
`mped strip body` runs the story-character rule on whoever you control. To check: Take Off Everything as Jason; his shirt,
trousers and shoes should come off in about a second and stay off; Put Clothes Back should dress him again.

## Live dressing (0.9.2, 2026-12-07): no more respawn for a wardrobe change
Report: putting a piece on or taking one off moved the player into the chapter 2 safe house and changed nothing. Every
change ran `game::rebuildStoryCharacter` (despawn + `_FORCE_SPAWN_PERSCHAR`), and the game spawns a story character where
it keeps them.

What the 1.0.2.1 executable has for dressing a ped from an item (static analysis, `~/scratch/re` on the analysis VM):
- The wardrobe item hash 0x350BCC77 is stored by a static initializer (0x02EB0990) into a key table; its readers
  include 0x0384FA70, which works out a character's root item (per-gender keys 0x0D0E13AA / 0x041D76C2), its inventory
  (0x01AD8D40) and then calls **0x02772770**.
- 0x02772770 `(u16 inventory, CPed*, const {u32 item, u32 style}* or null, u64, u64, u8 flags)`: looks the item up in the
  item database (0x00065FB0; bundles through 0x03E479A0, each entry {item, style}), walks what it holds (0x02776D40,
  recursive) and builds the ped's look from it (0x02777BB0 per piece, 0x05EBBD30 at the end). Style 0 is the item's
  default (0x02776D40 falls back to the item's +0x18).
- Script entry: **`_0x445E49C55E96BD9E` (int inventory, u64 {item, style}, Ped, int flags) -> BOOL**, handler 0x03E84630
  -> 0x03EB3960: resolves the ped (0x0526E340) and calls 0x02772770(inventory, ped, &{item, style}, 0, 0, flags). Flags
  with bit 7 clear add 0x80 (pass 0). `_0xE8D8030504D180D3` (inv, ref, ped, any, any, int) is the longer form (0x03EB39E0).
- MetaPed itself (0x03998xxx, reached through 0x027AB6xx wrappers) only has removals: 0x027A96D0 (by a tag),
  0x027A9940 (one category), 0x027A9AA0 (a list of categories: Take Off Everything). Pieces are added by the look
  build above, not by MetaPed calls.

What Kerosene does now (wardrobe.cpp `finishLook` / `dressLive`): worn flags as before, clear the story outfit, take the
clothing categories off (metaped, as Take Off Everything, waiting until they're gone), then the dress call for every
worn piece but the body, and wait up to 3 s for the look to settle (components compared by category and definition).
Success: clothing is back when any worn piece is clothing. Otherwise the old respawn, once, with a message; three
failures in a row and the session goes straight to the respawn. The character's own perschar ped is dressed (never
`storyPed()`'s fallback), and a character not in the world only gets the wardrobe change.

In-game check:
1. As Jason, outside the safe house: Wardrobe > Clothing > Hats > any hat. Expect the hat in about a second, no move,
   and in ViceHook.log `wardrobe: dress Jason: N pieces sent, N accepted, clothing A -> B, ok`.
2. Wearing Now > the hat: it comes off, nothing else changes.
3. A different T-shirt: swapped in place. Outfits > Wear Outfit 1 (after saving one): changed in place.
4. If anything respawns you instead, the log line says `FAILED` and why. Then run lab `wdress <item hex>` on a piece
   (the dress call alone, no strip): `lab: wdress ITEM inv N -> 0/1; look A -> B components, CHANGED/unchanged`.

### Correction, same day: the dress call doesn't dress; the re-dress routine does
In game, `wardrobe: dress Jason: 5 pieces sent, 5 accepted, clothing 3 -> 0, FAILED`: the game took
`_0x445E49C55E96BD9E` and nothing changed, so the fallback respawn ran (undressed, then respawned dressed). Reason:
0x02772770 only fills a look inventory. The script API around it is: `_0xF3C87E2F9F2FF6B1()` makes a look inventory
(0x01AD8D40, type 6), `_0x445E49C55E96BD9E` fills it, `_0x7CB2C44217AD78A0(inv, ptr, callback)` builds it
(0x027993D0), `_0xCB938A84ADA7AA53(ped, inv, ptr, callback)` puts it on the ped (0x027782F0 -> 0x019E4E60, needs the
build finished: look inventory +0x7C/+0x7D), `_0x8D7FC24751107432(inv)` frees it. The build and apply calls take a
script callback (0x01C17700 looks it up in the calling script's program; a plugin has none and a null one faults), so
they can't be used from a plugin.
What's used instead: **0x01CF4740 (CPed*, null)**, which RESURRECT_PED runs (0x02963850): look inventory type 2,
tied to the ped (0x01AD8A60), filled from the ped's own inventory and wardrobe (0x02772770 with no item), built with
the game's own completion callbacks that put it on the ped. Kerosene calls it directly (signature
`41 57 41 56 56 57 55 53 48 81 EC C8 02 00 00 48 89 CF 48 85 D2`, guarded), waits for the look to settle, and if the
piece you changed didn't change, strips (metaped) and re-dresses once more; then the respawn. Log line:
`wardrobe: re-dress Jason: clothing A -> B, changed|unchanged[ (second try, clothes off first)], ok|FAILED`.
Lab `wdress` runs the re-dress alone on you; `wdress sync` the whole change. Note: each failed `_0x445E` call may
have added the piece to the character's main inventory (it fills the inventory it is given); `owned()` now prefers
the worn copy when a wardrobe holds one twice.

### Second correction, same day: 0x01CF4740 only puts headphones back
In game: `wardrobe: re-dress Lucia: clothing 3 -> 0, changed (second try, clothes off first), FAILED`. 0x01CF4740
collects the look inventory's *headphones* items (0x01AD8AB0 with category 0xBCC9A791, joaat "headphones") and its
callbacks apply only those (0x038500B0 does the same for helmets, 0x119F1244). Not a general re-dress.
What 0.9.2 does now: taking a piece off = worn flag off + MetaPed removal of that piece's categories (learned from the
look diff when it went on through the menu, `wardrobe_parts.ini`; else the wardrobe category's list in wardrobe.cpp
`kParts`). Putting a piece on = the respawn (game::rebuildStoryCharacter), which now hides the new ped, moves it to you,
waits for IS_PED_READY_TO_RENDER and only then changes the player ped (the camera followed control to the safe house
before). The stand-in that holds control is hidden. Log lines: `wardrobe: took ITEM off in place [...]`,
`wardrobe: ITEM brings [...]`, `wardrobe: take off ITEM: none of [...] is on the character` (then the respawn).

### What works (third pass, same day)
In game: taking a piece off in place worked (`took 7ED8F429 off in place [hoodies]`). The respawn for putting one on
did not: moving the new ped before control left Lucia in the safe house, in a default outfit. And the "learned"
categories from that respawn's diff were a whole outfit (`8A534493 brings [bracelets tanktops piercings shorts shoes]`),
which is why taking one thing off could take everything off: learning is gone, `wardrobe_parts.ini` is no longer read
(it can be deleted), and the respawn is back to control-then-move (only other builds and Restore Story Outfit use it).
Putting on now replays 0x0384FA70's own sequence without its archetype outfit (metaped.cpp `guardedDress`):
`0x01AD8D40(&inv, &created, 2)`, `0x01AD8A60(ped, inv)`, `0x02772770(inv, ped, null, 0, 0, 0)` (fill from the ped's
inventory and wardrobe), `0x027993D0(inv, 1, &built, &failed)` with 0x0384FA70's delegates: built = { {pedHandle, inv,
flag 0, ref 0}, 0x0384FD20 (puts the look on with 0x027782F0, frees the inventory), 0x02FA9450 (copies 0x14 bytes),
0x00004380 (ret) }, failed = { {inv}, 0x02799220 (frees it), 0x013B41F0, 0x00004380 }. pedHandle from the ped pool at
*0x0ABB6918 (base, element size +8, flags +0x28): (flags[idx] & 0xFFFE0000) | idx. Log: `wardrobe: dress NAME in place:
...`; a failure names the step (`no look inventory`, `the look inventory wasn't tied to the ped`, `the game didn't
start the build`) or says the dressing changed nothing.
In game (16:25): the sequence works and nobody moves, but filled with no item (0x02772770 with null) the game dresses
the character in its own record of the look, not the wardrobe's worn flags: each new top came back as the old tank
top. Now the look inventory is filled with every worn wardrobe piece (the new one included), one 0x02772770 call per
{item, style 0}, then built once, so the result is the wardrobe whether the build adds to the look or replaces it.
In game (16:31): tops, hoodies and pants go on in place with the worn list. Two leftovers, fixed: bike shorts weren't in
the categories their wardrobe category lists ("none of the pieces that came off was on the character") and hair /
hair colour "came off" without changing. A piece not found by category now comes off by taking the clothes off and
dressing the character in the wardrobe without it; hair and body pieces say the game keeps them (put another on).
In game (16:33): dresses, Shirts, bras and bikini pieces "went on" with `0 off`: only a worn piece from the same menu
category was taken off, so the tank top and pants stayed worn over them. A new piece now replaces every worn piece
sharing a place on the body (wardrobe.cpp `placesOf`: top, legs, outer, vest, bra, feet, socks, head; a bra replaces
the top, a top doesn't replace the bra).
Underwear (16:46, asked for): Take Off Everything and Stay Undressed now take `undies`, `bras`, `lingerie` and `swimsuit`
(with alt / proxy) off too, as clothing (only on a ped with a body under it, or Jason / Lucia). The body layers stay.

## 0.10.0 (2026-12-08): clothing on any ped (GitHub issue #1, nvianin's path)

nvianin (issue #1) described a CMetaPed load-and-equip path they tested under larp on 1.0.2.1, for NPCs and spawned
peds. Checked against game_scarlett_master.exe 1.0.2.1 (capstone, `tools/re/wardrobe` scripts) before any code:

- **0x02F800E0 is the game's own StreamAndEquipItem** `(CPed*, u32 item, u32 pack, void* extra or null)`, and it is
  nvianin's path step for step: gender = 0x04EAD9E0(model info +0x264) ^ 1, i.e. the field is neither 0 nor
  0xF6A70676; **0x01A67930** BuildItemKey(key, item, gender, pack) (writes item +0, pack +4 (0 -> default 0x44E21C90),
  (gender << 4) | 1 at +8, 0x00 0x03 at +9 / +10, 0xFF at +11; an unknown item zeroes the key); then **key[10] = 0x0F**
  (every LOD: nvianin's "LOD / stream mask" is the game's own line at 0x02F80124). If 0x019E4DD0 (IsMetaPedAssetResident)
  says it's loaded, DirectEquipItem **0x019E4E60** `(CPed*, key*, u8 mode 1, u64 0, Delegate*, Delegate*)` with empty
  delegates; otherwise **0x007A0E80** RequestMetaPedAsset `(key* out, const key*, u32 0, const float pos[4],
  Delegate*, Delegate*)` with delegates whose completion equips later. 0x007A0E80 copies the two delegates as 32-byte
  blocks (args 5 and 6) and passes pos on: 16-byte aligned (nvianin: vmovaps at 0x00B46DFC). out = the key if taken,
  else the game's invalid key.
- nvianin's GetMetaPedComp **0x050A16E0** is a copy of 0x00FE83B0 (the MetaPed lookup Kerosene already uses: same
  globals at 0x0ABBEECC). The ped pool at 0x0ABB6918 is the one 0.9.2's dressing reads.
- Two script commands sit on top of the same routines, and need no script callback:
  - **`_0x33E80177B03DA5B6` (Ped, key bytes 0-7, key bytes 8-11, BOOL) -> BOOL** (impl 0x03EB8F90, 5 argument cells):
    resolves the ped from its reference (0x0526E340), checks the key (0x00369730), calls 0x019E4E60 with mode 2 - flag
    (TRUE: 1, as 0x02F800E0) and empty delegates, then records the piece in the ped's look record (0x012E8B80).
  - **`_0xD91AA37E72B91618` (Ped, item)** (impl 0x03E99E20): finds the item for the ped's type (0x00065FB0) and calls
    RemoveMetaPedItem **0x019E50C0** (ecs handle, item, 0); a bundle goes through 0x027AB790.
  - `_0xAAB1DA038E5C18C0` (Ped, item, style, callback, int) builds the key and requests it, but takes a script callback
    (0x05DC2E70): not usable from a plugin.
- 0x019E4E60 -> 0x02778520 refuses a ped without a draw proxy (+0x28), needs the piece loaded (0x02778940) and queues
  the change as a job holding the ped's pool handle (the game's own lifetime handling).

What Kerosene does (metaped.cpp `pieceKey` / `requestPiece` / `pieceLoaded` / `wearPiece` / `removePiece`, wardrobe.cpp
`wearOnPed`): the key as 0x02F800E0 builds it; if not loaded, 0x007A0E80 with empty delegates (0x02F800E0's own
fire-and-forget form), asked again every second and polled every frame for up to 6 s; the categories the piece
replaces taken off with 0x027AB720 (clothing only on a ped with both body layers or a story character, accessories and
hair always; the wardrobe category's `kParts`); then `_0x33E80177B03DA5B6`. Nothing is left waiting inside the game:
StreamAndEquipItem's async completion (and so the teardown crash nvianin hit at 0x04FAF65F when an AI ped streamed
out) isn't used, and the script command finds the ped again at the moment of the call or does nothing. Pieces Kerosene
put on are remembered per ped and come off with `_0xD91AA37E72B91618`. Guards: build stamp, the first
bytes of 0x01A67930, 0x019E4DD0 and 0x007A0E80, both natives present, every call under SEH (a fault switches it off).

Log lines: `wardrobe: NAME on PED: key LO HI gender G, loaded in S s (N requests), took off [cats], look A -> B
components, changed|UNCHANGED`; failures name the step (`no key`, `request refused`, `not loaded after 6.0 s`, `the
game refused it`).

In-game check:
1. NPC Inspector: select a nearby ambient ped, Clothing > Hats & Caps > any cap. Expect the cap within about a second
   and the log line ending `changed`. Then a T-shirt: the ped's top is replaced.
2. Put On by Kerosene > the cap: it comes off (`took ... off ...: changed`).
3. Peds > spawn a ped, select it (Select Aimed Ped or the scan), dress it; then become a model in Peds and use
   Wardrobe > Clothing For This Model.
4. Take Off Everything on the selected ped: as for you (accessories only on a model with no body under its clothes).
5. Unknowns to watch: whether the catalog (Jason's and Lucia's pieces) fits ambient bodies (UNCHANGED lines say no),
   and which gender value is male (the key's +8 byte is logged).

## 0.10.0, second pass: one wardrobe for any ped, and the full catalog

**The catalog is complete.** Reports said the Wardrobe "only lists owned items". The game's item catalog
(`pack/story000/story000.rpf/data/itemdatabase/catalog_sp.rpf/catalog_sp.zmt`, 27,114 items) has two clothing
classes, named by joaat: `clothing` (0xC2286F01, 4,859 items) and `cosmetic` (0xB9B40A57, 1,452): the 6,311 items in
`wardrobe_catalog.inc`. The other classes are `vehiclemod` (14,401), `weapon_mod` (1,555), `document`,
`collectible`, `consumable`, `vehicle`, `weapon`, `Property`, `Ammo` and a few unnamed ones; only `clothing`,
`cosmetic` and an unnamed 63-item class (0x89AAD2B0, body presets, no clothing types) carry the gender tags. The
other catalogs in that folder are shop, price, awards, unlocks and rank tables. The cause was the Wardrobe's own
switch: Wardrobe Items Only started on (`g_ownedOnly = true`). It starts off now. (vicerpf's recursive `ls` of the
20 GB story000.rpf stops with a bus error on a mounted drive; listing it without `-r` and `cat` of the one path work.)

**What a ped wears, by item** (game_scarlett_master.exe 1.0.2.1):
- RemoveMetaPedItem **0x019E50C0** `(u32 ecs handle, u32 item, u32 hide proxy)`: MetaPed object (0x00FE83B0), default
  flags (0x04E59150 +0x2A), then 0x039989B0 (meta, item, flags, hide), which walks the component list at meta +0xC8
  (count +0x98, blocks +0xA0: the same list as +0x160 / +0x168 from the MetaPed object) with 0x027A9BC0 and matches
  **definition +0x50 == item**; the removed record is the 0x14 bytes at the pointer in **entry +8**. Then the look's
  rebuild (0x02798B60) and, with hide set, HideProxyDrawable 0x039985D0. The script command `_0xD91AA37E72B91618`
  ends here too, but only for items in the item database for the ped's type, so an NPC's own pieces need the direct call.
- So every component gives its item (+0x50), category (+0x54) and, in its record, its 12-byte key. Kerosene takes a key
  from the record only when the item at its start matches and byte 11 is 0xFF (it scans the first 0x20 bytes).
  Byte 8 is (gender << 4) | 1 (0x01A67930), byte 9 gets 0x04 from 0x007A0E70, byte 10 is the LOD mask.
- 0x0384FA70 (dress from the archetype outfit) needs a persistent character: there's no "dress this NPC in its default
  outfit" call, so Put Clothes Back restores the look Kerosene saved before its first change.

**What Kerosene does** (wardrobe.cpp "One wardrobe for any ped", metaped.cpp `worn` / `removeItem` / `bodyGender`):
Wardrobe while you're a model (`game::basePed() != me`), NPC Inspector > Clothing and Peds > Spawner > Clothing open
the same rows on the ped's live look: Wearing Now (pieces grouped by item, body and face left out), Clothing and Hair &
Body (the key, loaded, what it covers off, put on), Take Off Everything, Stay Undressed (NPCs: every 0.4 s while on),
Put Clothes Back (removes what wasn't in the saved look, loads the missing pieces together and puts them on), Outfits
(`outfits.ini` `model.NAME_N` = keys `LO:HI`), Dress Like Me / Dress Me Like This Ped (a key made for the other body is
built again for this one, same item and pack; pieces with no version are reported). The ped's gender is read once per
ped, category counts once per gender, and per-ped state (keyed by handle, checked against the model) is dropped every
2 s when the ped is gone.

Lab: `mped items` logs every piece on you: item, category, definition, the key from its record (or NONE) and where in
the record it was found. In-game check: as a model from Peds, `mped items`; every catalog piece should show a key at
record +0 (else Put Clothes Back falls back to the catalog's key for the piece).

### In game (09:50-09:57): unowned pieces for Lucia, hair colours on an NPC
- Lucia, unowned pieces: `give item ...: frame 0 status 5`, `wardrobe: give ... -> 1`, then the piece never appears in
  the wardrobe ("the game wouldn't add"). Now: the piece goes on her live look (wearOnPed on the story ped), the wardrobe
  pieces it replaces are unworn in the wardrobe, and the item is remembered for the session (no second 2 s give).
- G F M Fap 02, "hair colours" (they were Facial Hair & Brow Color items: catalog type 0x46495AE7, a single component of
  type 0x104DDB0A, the tint type that 0x027C65E0 (native `_0x18BF4B8DCC2DA693`) treats apart): each one added a component
  (22 -> 23 -> 24 ...) and none replaced the last. Now, after a piece goes on, the other pieces in the categories it went
  into are removed by item (covering clothing only over a body), and the log line says `went into [...] replaced [...]`.
  The ped's own hair isn't a catalog hairstyle; a colour on it is reported (put a Hairstyles piece on first).
- Six colours had no key for her body ("the game has no such piece for this body"): cosmetics carry no gender tag, so
  the lists now ask the key builder (0x01A67930, no ped needed) once per body type which pieces have a version
  (`wardrobe: N of 6311 catalog pieces have a version for body G`). Body 0 = female in game.

## Story models' bodies, and Wearing Now (0.10.0, 2026-12-08)

cs_mandy (in game under larp): Take Off Everything said "no body under its clothes" and only took her accessories,
and Wearing Now listed her skin parts (taking one off left a hole). Her look has neither basetops nor basebottoms; its
categories are mostly in no category table. Hashing candidate names found: bodyuppers 3817131D and bodylowers 44925BFD
(her body layers), skintone 2B7F9BC8, brows 7C50AD43, browscolor BC5D1108, lashes 83A664E7, lashescolor BB5A1E47,
haircolor 83BC550A, makeuplipstick 9F7CE58F, makeupeyeshadow 8CBFFD53, makeupeyeliner 424F80A0, eyecaps F87BA513,
fingernails B7F3ECA1. Still unnamed in her look: E52A2D00 6DD0C267 B9CB66E9 127BFC6A 767601EE E740422F 7BEA1930
90DCC65A 7FEA21F5 1BF7ABF8 3D021A99 5CD3731A 0FB7213C B3024C9F. metaped.cpp now counts bodyuppers + bodylowers as a
body, treats the rest as body parts, and Wearing Now only lists clothing, accessory, hair and beard categories, catalog
pieces and pieces Kerosene put on. Her own pieces have no key in their records ("34 pieces, 0 with their own key"), so
Put Clothes Back puts her back into her own look (matched against the pieces of looks Kerosene has put on) instead.

## Outfits for any ped (0.10.0, 2026-12-08)

No ped outfit was ever kept: outfitKey was `model.` + the shown name in lower case ("model.cs mandy_1"), and
saveOutfits drops keys with a space (a guard from the 0.4.0 header bug), so the value was lost when the file was
written. The simulator's test ped wasn't in the lists (its key was "0x..."), which hid it. Keys are now the model's own
name; the old key is read as a fallback. Wearing an outfit is now a difference against piecesOn (listable categories,
catalog and Kerosene's pieces), with hair and, on a ped with no body, covering clothes only removed once replaced. A
story model's pieces have no key in their records, so an outfit stores its character look (learned from the pieces
each look Kerosene put on) plus the keyed extras and the look pieces that were off. Jason / Lucia outfits store
`live:ID` for the pieces on the live look only.

Later the same day: outfits are ten slots for any model (`slot.N = model|outfit`), shown on every Outfits page; one of
another model makes you that model (game::setPlayerModel) or swaps the NPC for a new ped of it where it stood, then
dresses it. Per-model entries from earlier builds move into free slots when an Outfits page opens.

## 0.11.0 (2026-12-11): the catalog audited piece by piece, and what lies outside it

Reports (user, #76, #89): Jason's "Bras & Bikini Tops" held his long-sleeve tops; Net Sleeveless (untagged) showed for
Jason; ~200 pieces showed as "Item XXXXXXXX". What the game's own data says (decoded with tools/re, details in
AUDIT-0.11.0-categories.md and tools/re/wardrobe_audit/):
- **Text.** The base game's English text (data.rpf/8410e9bb60b98d7e.rpf) misses the story pack's: its own English
  archive is story000.rpf/4c1f373f979f756c.rpf (1,227 tables, 253,786 strings; the 13 sibling archives are the other
  languages, Simplified Chinese 0405099303746447). With it 125 of 194 unnamed pieces have names; 69 have no label at all.
  Wardrobe pieces only carry labels 00DCA6E6 / 1E32A1BB (name; for tattoos 00DCA6E6 is the stage, 1E32A1BB the design)
  and 73186832 (colour / variant).
- **Shops** (catalog_shop_sp): 27 shop types, 453 store menus, in Jason / Lucia pairs (clothing, barber vs salon, two
  tattoo parlours, Lucia's nail salon). No tagged piece is sold to the other character, so "sold only to X" decides
  the 1,405 untagged pieces. Section names are text keys ("Base Layers", "Swim Shorts", "Long Nails").
- **Awards / unlocks / prices / ranks**: rank 1's award E3A29974 unlocks the starting set (25,015 items); award
  370622CB locks 304 pieces that 001414A1 unlocks again (a story milestone). catalog_unlocks_sp is only an index.
- **Other classes**: 89AAD2B0 is `phone_mod` (44 named phone cases in slot 851847C4, not body presets as noted above);
  A9BB2DF5 `container` (15 bags whose model is a MetaPed item); the rest are weapon finishes, loot, food, tools, tokens.
- **Outside the catalog**: kit_settings' item table (6620474a/b3378752) lists 1,232 MetaPed items (1,289 item/pack
  keys) that aren't catalog items, and its story outfit sets (3709d052) 99 more (45 clothing, 54 base-look parts). They
  load by key (item, pack, (gender << 4) | 1, 0, LOD 0x0F, 0xFF), which Kerosene builds itself (wardrobe.cpp extraKey):
  the game's key builder only knows catalog items. NPC outfits proper live in `.#kit` files in
  packs/base/data/character_kits_streamed.rpf (not extracted yet), cutscene-only pieces in packs/base/models/metapeds_cutscene_*.rpf.
In game to check: an Extra Pieces kit hat on Jason (`wardrobe: ... key ... changed`), a phone case (`phone case ... equip -> 1`).

## The game's text in every language (0.11.0, for the locale files)

Text archives (vicerpf `convert` -> one JSON per table, keys are joaat label hashes). Base game in `data.rpf`, story
pack in `pack/story000/story000.rpf` (open it with `--exe game_scarlett_master.exe`, two folders up):

| Language | data.rpf | story000.rpf |
|---|---|---|
| English | 8410e9bb60b98d7e | 4c1f373f979f756c |
| Simplified Chinese | 41ae4b784153eee6 | 0405099303746447 |
| Traditional Chinese | 0e8470e5b16f8949 | 05a2dcbe4c0a0b53 |
| French | e545f7a2abc3d827 | bb0a680f74cbc517 |
| German | fca18b796e4f082d | d1b5e9e495077cef |
| Italian | 171e842fc8904b0a | 8fefaa5512dd40a1 |
| Spanish (Spain) | cc84237a2f2ac362 | 1dfdafd547a8b675 |
| Spanish (Latin America) | 0c8f5ad65275e37d | 39cfba6b4cf5028e |
| Brazilian Portuguese | 661a07b6b851a2b6 | 4e7045bf72e7a731 |
| Polish | 7d7a577c510459de | eaa7edd666888de9 |
| Russian | 8a9c24ad5a127dc9 | ec97d654b1df3e44 |
| Japanese | b02ce5b0b8c589ea | d297daa4fe93e1f8 |
| Korean | b2e07982db85140e | 5141cd1de39048d8 |

Wardrobe names per language: `gen_wardrobe2.py ... --zh <that language's merged text JSON>` with the `（…）` separator
and the 短甲/长甲 nail words swapped for the language's (the output's `zh` field is then that language). It reproduces
the shipped English and Chinese names exactly (6,311 of 6,311). Vehicle names: the label is joaat(model name). Weapon
names: the weapon table `8756a159d58e61f7.json` in the text archive (the same English name elsewhere in the text can
be another sense: "Driver" the chauffeur, not the golf club).

## 0.12.0: Extra Pieces groups, and where the NPC-only gear is (2026-12-13)

Request (TheAngryPenguin): all tactical / military / police gear, furry suits, the Senator and novelty masks. What the
decoded tables hold (tools/re/wardrobe_audit/scripts/psin2.py; member names are joaat hashes):
- **kitped_definitions.zmt** (root 890aca98, a0dab8b2: 2,716 entries) is per ped model (6098a50e = model hash, e.g.
  s_m_x_bv_tacticallight_00) a list of its outfits: fee182a6 the outfit name (outfit_03, outfit_05, guardia01,
  dealer1...: 6,275 names), fc7eaa76 a hash per outfit (33,621, none an item), 3cba3fe6 a weight, 548de055 a flag,
  7b250976 always empty. **No piece ids**: the pieces of each outfit are in the model's `.#kit` file
  (`s_m_x_ha_kurtsbarber_00.#kit` in the name list) in packs/base/data/character_kits_streamed.rpf, not extracted.
- **metapeds.zmt** (dd77771e, 5a24736f: 2,714 entries, 96 members) is the ped archetype settings (capsule, scale,
  default outfit name f76512db / 24f58fe0 matching kitped's names): no pieces.
- **outfittagcatalogue.zmt**: per ped (f73afaa1, 2,454 keys = kitped's models) an offset / count into a 130,173-byte
  tag list (b411fa7e): outfit tags, no pieces.
- **kit_settings.zmt**: the item table (6620474a/b3378752, 2,501 rows, 2,118 MetaPed items: the 1,289 kit extras) is
  shop-display and merch pieces (caps, glasses, shoes, mannequin poses `standard_poses@mannequin`); fd32457e / 04321f38
  are tag rules per body and category (male masks gas / respirator, helmets swat...), no item ids.
- Item ids are opaque: none of 6,311 catalog ids or 2,118 kit items is joaat / FNV-1 / FNV-1a of any of 1.4 million
  forms of the 187,789 drawable names (prefixes item_ / clothing_ / metaped_..., upper / lower case): only chance hits.
  So a drawable such as `costumeanimal_mr1_004` can't be put on until a table gives its item id.

What the name list does show (metaped_drawables.py -> wardrobe_audit/metaped_drawables.json, 813 families, 1,504 men's
and 1,547 women's pieces): Novelty Mask 32 / 14 (men / women), Tactical & Military 39 / 33 (SWAT torso, arm and leg
armor, armor loadout, military torso armor, tactical helmets, vests, holsters, goggles, gloves, pants, shirts, boots),
Police & Security 27 / 18 (police torso armor, duty belts, waist and shoulder holsters, badges, patches, duty shirts and
pants), Costumes 18 / 5 (animal costume mr1 000 / 004 / 005 and fr1 000, bondage suit, costume tail, novelty boots,
gloves, hats, shades, belt gear) and Uniforms & Workwear 30 / 23.

0.12.0 in the Wardrobe: Extra Pieces opens with groups across categories (gen_wardrobe2.py kThemes / kThemeItems,
rules in piece_names.py): Novelty Masks (Senator, Creepy Man / Woman, Old Person, Caricature, Bigness, Luchador, Hockey
and the kit mask of the Creepy Woman group), Tactical & Military Gear (body armor, tactical / military / army / combat
pieces, kneepad cargos, ski masks, respirators, the kit Army Caps), Uniforms & Workwear (hazmat suit, surgical mask,
flight helmet, work boots, utility pants) and Costumes (the Peewees onesie). The pieces stay in their categories. Kit
pieces are named after their kit group's catalog style ("Hat 17 (like Army Cap)", kit_styles.py: 63 of 144 groups).
Police & Security Gear and kind 4 (NPC kit pieces, named from their drawable: "Animal Costume 5", "Police Duty Belt 1")
fill from wardrobe_audit/npc_kit_items.json once the `.#kit` archive is decoded. Until then the page says to dress
like such an NPC (Dress Me Like This Ped, Character Looks).

## 0.12.0: the ped kit files decoded, NPC kit pieces in the Wardrobe (2026-12-13)

The 2,715 `.#kit` files of packs/base/data/character_kits_streamed.rpf (one per ped model; file name = name64 of the
lower-case model name, MurmurHash3 x64 128 seed 0 low 64 bits; player_story000_00 / _01 are plain) are decoded by
tools/re/wardrobe_audit/scripts/npc_kits.py, which writes wardrobe_audit/npc_kit_items.json for gen_wardrobe2.py (kind 4).

**Format.** A paged resource, `PRD0` (0DRP on disk) version 0x7a; once decoded, virtual 0x50000000 = file offset 0. It is a
PSO-like reflected document: header 0x20 root block number, 0x28 struct table, 0x30 enum table, 0x38 block table, 0x48
counts (u16 structs, enums, blocks). Struct entries are 32 bytes (name hash, signature, flags, u64 member table, u32 size,
u16 member count), members 16 bytes (name hash, offset, u8 type, u8 sub, u16 element member, u32 extra), blocks 16 bytes
(struct hash, size, address). Types: 0x05 struct, 0x07 pointer, 0x11 bool, 0x14 s32, 0x15 u32, 0x21 float, 0x4a u32
hash, 0x4f u64 hash, 0x50 inline array, 0x5c array {u32 count, u32 capacity, u64 ref}, 0x60 / 0x65 enums, 0x71 map
{u64, u64 ref, u16 count, u16 capacity}. References in the data are `(offset << 20) | block number`, not addresses
(0x50800008 is block 8 + 0x508, not a pointer). Every kit decodes with the same 19 struct types.

**Records.** Root 8dcb4cf5: 05269a03 (2 lists of piece definitions f795e8ba) and 9bcf5f90 (2 lists of outfits a9d57751).
- definition (88 bytes): 65121749 item id, 080eec39 parent item id, ebacf18c records, b53667be MetaPed category (the
  settings.zmt table: helmets 119f1244, shirts 1b3e549c...), 12f85293 tags (map tag group -> values: e60617ae -> white).
- record 37e52277 (184 bytes): 3eaddcd7 **pack** (44e21c90 = joaat("base"), or a style: the same values as the kit
  table's packs, c90f7944, 6fa34840...), 46d26d93 tint (ARGB), e7cb9e1b asset 147fdab5 {41acf8eb drawable = name64 of
  e.g. `costumeanimal_mr1_004_regular_ws00_full`, ead733fc / d689b17f / 9d1000d8 u64 hashes, b70a22c1 texture map}.
  The "4 dwords after the pack" seen in raw scans are the low / high halves of the drawable and the next u64.
- outfit (80 bytes): 65121749 name, fb5bb20d pieces {65121749 item, 3eaddcd7 pack}, 3cba3fe6 weight.
A child definition without records takes its parent's (tag variants: the catalog's own items are mostly children, 294 of
the 430 catalog items the kits define, and 577 of the kit table's extras). Item ids are global: 52,681 ids, each with the
same records in every kit that defines it. So a piece is (item, pack), the game's own key: an outfit's (item, pack) is what
the game puts on an NPC, and Kerosene wears an extra by item + pack (wardrobe.cpp extraKey), no other key needed.

**In game (Vodka, 2026-12-13, ViceHook.log).** NPC kit pieces do load and show on Jason (Novelty Shoes 1 by 7C92E429 /
3D26F8C9, Animal Costume 6 by its family's top item 8F6CE9D7), but three kinds of key failed:
- an item with **no record of its own** (Bondage Suit C98F25B5 / Base, a tag variant whose parent 2A0432A6 holds the
  record) is never loaded by key: "not loaded after 6.1 s (6 requests)". A key must name the item that holds the record.
- a **family's top item** no NPC outfit puts on (SWAT Torso Armor 2 by 31BA4B84 / DCED3F1E, Military Belt Gear 3 by
  E3EDF7CE / FA6FCBE5) loads, the wear command returns TRUE, and nothing changes ("look 47 -> 47 components, UNCHANGED").
  The outfits put on its descendants (5599FB5B, 54C397B0: their own records), which carry the tags.
- the costume's **head** is a separate novelty mask (the outfits that put the costume on put a masksnovelty piece with
  it), so it can't show while another mask is on.
Also: every key the game builds and keeps in a record has byte 9 = 0x04 (FF0F0401 for the catalog's); extraKey now sets
it too, so a saved key matches the one the game keeps.

So since then (npc_kits.py `owner` / `look`): a key is (record holder, pack); a holder whose record has no drawable is a
**tint variant** (the colours NPC outfits put on, e.g. the animal costume's AE55C064, tint FF191919) and a look of its
own, its drawable its nearest ancestor's; the primary key of a look is the one the most outfits reach, then the most
specific holder; the look's other holders are kKitAlts, tried in turn in game when a key loads nothing or shows nothing
(the one that shows is remembered for the session, `g_kitWorked`). Kit table and story pieces whose item holds no record
(577) are put on by the holder first (kit_record_holders.json).

**Why most still didn't load: kit registration** (second Vodka test, 2026-12-13, and the 1.0.2.1 executable; image base
0x140000000, addresses are RVAs):
- RequestMetaPedAsset 0x007A0E80 -> 0x007A0F00 -> 0x00B46A10 makes an entry in the MetaPed asset map without checking
  the item, so a request is always "taken". The resident check 0x019E4DD0 -> 0x02797CC0 wants (entry +0x39 & 0xF) == 0xF.
- Per entry, 0x02795A70 looks the item up in the item database (global 0x0AB566C0, lookup 0x00065FB0(gender, item)). Found:
  its drawables load. Not found: key +4 is taken as a kit name and streamed from the kit store (0x098D49E0); a piece key's
  +4 is its pack (44E21C90 "base"), never a kit name, so the entry goes to state 7 (failed) for good and Kerosene's
  request every second keeps that failed entry alive.
- Kits fill the item database when they register (0x02794AF0 queues, 0x027A35B0 inserts the kit's records with
  0x03E4A090, a refcount per item) and empty it when the last entry holding them goes (0x027A38F0 / 0x03E49A70). Only look
  keys (type 4, +4 = the model's kit hash, model info +0x21C) and the request that streamed the kit hold a kit. Ped
  creation (0x0075F310 -> 0x0075E940 -> 0x02794750) and DefaultLook 0x05B56080 build them; REQUEST_MODEL doesn't load a
  kit, and no native loads one by name.
- One kit is always registered: the global kit packs/base/data/character_kits_streamed.zmt (packs.rpf
  f06b207fe115dd02.zmt, 11.4 MB, CHARACTER_KITS in common.rpf/changesets/ccs_core_metaped_nonrpf.meta; 19,828 item
  definitions). It defines 6,095 of the 6,311 catalog items (the game's own count in the log), 1,116 of the kit table's
  1,289 extras, all 99 story-only pieces, and 3,389 of the 10,001 NPC kit pieces. All six keys that loaded in game are in
  it with a record for their pack; none of the six that never loaded is.
- So (wardrobe.cpp loadAll / ensureKit, looks::pinKit): before a key outside the catalog is asked for, the game's key
  builder (BuildItemKey 0x01A67930, metaped::itemFits) says whether the item is known for that body; if not, look 0 of a
  ped model whose kit defines it (kKitPins, kit_pins.json: kit files are named by the model's key) is asked for every
  second until it is (8 s per model), and only then the piece. A key the game can't know is never asked for. Pinned kits
  are asked for again every 3 s (24 kept). The full trace: KIT_LOADING_RE.md; the data side: KIT_LOADING_DATA.md.
- "Taken, nothing drawn": DirectEquipItem 0x019E4E60 -> 0x02778520 only queues the job, so TRUE means queued. Every one of
  the 3,013 records with the asset pair 13B3A5B916AC7F30 / 8DC90D4805245ED9 belongs to a family's top item (no parent);
  children never have it: those tops point at placeholder assets. Avoid them (kKitAlts) as before.

**What is listed.** Every (item, pack) the kits define or their outfits use (74,780), resolved to its holder and drawable
(5,829 of 5,837 drawables named from the name list), minus: 11,776 base-look parts (heads, eyes, hair, brows, nails, body,
gore, legacy peds, hidden polys, animals), 13,543 tint records with no drawable up their family, 57 child-body pieces,
1,399 keys whose holder is already a catalog / Extra Pieces item, 6,405 keys that load the same look as one of those,
2,995 keys with no record, and the tint variants no NPC outfit puts on. One row per look (drawable + pack + tint), the key
most outfits use: **10,001 NPC kit pieces** (5,887 men's, 4,114 women's), named after the drawable family ("SWAT Torso Armor 1", "style N" when one
piece comes in several looks, "big body" / "old body" for mb1 / fb1 / mo1 / fo1 pieces), in their Wardrobe category
(the name's noun first, then the MetaPed category) and group (the family: piece_names.theme_of_family; gear worn mostly
by SWAT / tactical / police / security models joins those groups). Looks share an item with another look of the
same piece (one item, several packs): the menus list each, Spawn by Hash (item hashes) finds the item once.
Not in any kit: `costumeanimal_fr1_000` (the women's animal costume is in the name list, but no kit defines an item for it,
so it has no item id); no radio drawable exists.

## 2026-12-15: Add All to Wardrobe — the give native drops unowned pieces, a transaction change is kept

Asked for: one row that puts every catalog piece a story character doesn't own into the wardrobe. What the game answers:

- **The give native drops unowned pieces.** `VI_GIVE_ITEM_TO_PED_ASYNC` (`vspawn::giveItem`) came back status 5, the
  async task's own "done", for every piece: 50 tops first, then 50 pieces spread over 35 categories (hair, makeup, nails,
  tattoos, jewellery, shoes, armour...), 0 kept, the wardrobe at 138 throughout. A dump of the whole inventory the
  wardrobe hangs from (root, 15 children, both characters' wardrobes, 138 and 83 entries) was byte-identical before and
  after each give: no node, no entry, not even in a sibling. KNOWN-LIMITS' "a piece the game won't add" is this, and it
  isn't the wardrobe's filter.
- **A transaction change is kept.** The builder 0.12.0 pays BuckMe in with (`guardedBankPay`: `NewTransaction`,
  `FindSlots`, `MakeChange`, `AddChange`, `Commit`, from #98/#125) takes items as its changes:
  `FindSlots(query, item, 1, &slots, nullptr, nullptr)` returns the wardrobe slot (`slot + 0x30` = 0x3DABBFA7), and
  `MakeChange(change, item, 1, slot, slotId, 0, kPayReason, idFromNoItemId, 0, 1)` on a fresh transaction, committed,
  adds the piece. One piece in game (2026-12-15): `owned after: yes`, wardrobe 138 -> 139. A 3,149-piece run, 25 pieces
  to a transaction, 126 commits: 140 -> 3,110, every commit `result 0`. The definition argument being null is fine
  (0x03338D40 looks up currency definitions; `FindSlots` works without one).
- The 179 difference between 3,149 changes and +2,970 (2026-12-16): **hairstyles and hair colours, which the wardrobe
  has no slot for.** Asked for again (Lucia, wardrobe 3110): 179 pieces, 8 transactions (7 x 25 + 4), every one
  `result 0`, 179 kept, 0 without a slot, the wardrobe stayed 3110 -> 3110 (`Kerosene\addall.txt`). A diagnostic build
  logging each piece a committed batch left out (`Kerosene\addall-miss.txt`) showed all 179 are catalog category 31
  (Hairstyles, 101) or 32 (Hair Color, 78), and `FindSlots` offers each of them exactly one slot: `0x68146FBF` for a
  hairstyle, `0xC428C925` for a hair colour, owner `0000000080000000D47183CF9FDD66F8` (the character's own head slots).
  `wallet::addItems` takes the first slot offered, books the change there, and the commit is accepted; the wardrobe lists
  nothing new because hair is not a wardrobe item (the game offers every hairstyle and colour at the barber without
  owning one). The row's first filter (only slots of type `kWardrobeSlot` 0x3DABBFA7) was wrong: that slot is the
  wardrobe container's own slot on the character item, not the type of the clothing slots (2026-12-16, as Jason: 30
  slot types by category, e.g. tops `025DD593`; every unowned piece skipped).
- **The slot the wardrobe offers room in decides, not its type** (2026-12-16, Jason, wardrobe 83). A diagnostic build
  logging `wallet::slotOwners(ped, item, 0, ...)` per unowned piece (`Kerosene\addall-diag.txt`: slot, owner == wardrobe
  GUID, `fits`) showed every offered slot is owned by the wardrobe container (`0000000080000000D47183D99FDD66F8`),
  clothing ones with `fits = 1`; 295 of 2,995 unowned pieces come back with `fits = 0`: hairstyle slot `68146FBF` 130,
  hair colour `C428C925` 78, `104DDB0A` 44 and `1EEEB258` 42 (facial hair / brow slots) and `DA736954` 1. The row now
  keeps a piece only if the slot search offers a slot owned by `g_c.wardrobe` with `fits > 0`, and skips (and reports)
  the rest. In game as Jason: 2,700 pieces, 295 skipped, 108 transactions of 25, every one `result 0` and 25 kept,
  wardrobe 83 -> 2,783 (`Kerosene\addall.txt`, `addall-plan.txt`). No change to `wallet::addItems` itself: the generic
  call still books whatever slot the game offers.
- **Pace** (2026-12-16, as Jason): 250 ms between commits with a wardrobe read-back after each crashed the game twice in
  a row (once after 30 commits, once after 15; unhandled breakpoint 0x80000003 in the game's own thread,
  `larp-image+0x375702F`, same registers both times; 90 s idle did not). 600 ms between commits, the read-back every 4
  commits and a progress notice every 10 ran all 108 commits through (about 70 s). The crash's cause is not known; the
  slower pace is what shipped.

What ships (0.14.2, ReSerendipity's #223; `wallet::addItems` already since 0.13.0): `addAllToWardrobe` (wardrobe.cpp),
menu Wardrobe > Add All to Wardrobe (EXP). The simulator has no transaction code, so the row reports it unavailable there.

## 2026-12-28: requests are kept, and the game stops when it has no room for one (Infiexe's #551, read again in 1.0.2.1)

Infiexe, in game twice, after about 850 and 1,150 different pieces in one session: the int3 at 0x00B46F7C in the request
(0x007A0E80 -> 0x007A0F00 -> 0x00B46A10). RVAs:

- An asset map entry (0x480 bytes) comes from a store of 1,300 (pointer at 0x078A94E8: +0x08 item size, +0x0C how many fit, +0x10 in use; made
  at 0x0591FE90, 0x016CBE00). With none free the request stops the game, whoever asks.
- A request always adds a hold to the entry, also when there is one already, in the list for the highest LOD of key[10] (0x00B47650: +0x424 for
  0x08; +0x404 for 0x01). 0x00C3C670 `(const key*)` takes one off the same list (0x00CFB960, 0x00CFB850), and does nothing when there's none. The
  game does it itself after dressing a ped (0x00CFB250: request, resident check, equip, release). A worn piece has a hold of its own.
- A look's entry (key type 4) is filed under (its id in the model's look table 0x02772640, the kit's hash), which doesn't change when the kit
  registers, so its request is taken back the same way. Taking the last one back lets the kit go, and the pieces only it defines with it.
- src/piece_asks.h: pieces are let go 20 s after the last request, looks only below 500 free places and when no ped wears them.

### 64 pieces on one ped (#551)

Infiexe, in game twice (2026-12-25, Jason in one piece of every category): a crash when a 65th piece went on. In 1.0.2.1's code:

- 0x027A7840 makes the component list (count +0x98 / +0x160 from the MetaPed object) from the ped's records. It keeps a count of the pieces with
  something to draw and compares it with 0x40 (0x027A7D87, 0x027A7F33): from there it drops a piece of a category flagged for it (0x03E494B0, byte
  +0x21 of the category's entry) or marks the new one left out. So a 65th piece wouldn't have shown either.
- The list itself has room for 0x81. Where the crash comes from past 64 wasn't found; that it does is from the game only.
- DirectEquipItem only queues the job, so the count is behind by some frames: metaped.cpp counts what it has put on until it shows (3 s at most).
- A whole look goes on the same way, some frames later, and takes the place of everything that's on (mode 2). So pieces put on right after it count
  with the look that is coming, not with the old one (look_room.h).
- The dressing (0x02772770) takes out what the piece it adds can't be worn with, so of two for one place the later one stays. How many are left is
  only known from the filled look inventory: 0x01143140 `(inventory)` gives its list. metaped::dress counts there before the look goes on.
- Not known: whether every tattoo counts for the 64. The lab builds' Test: 64 Pieces (fulltest.cpp) logs how many of each it had on.

## 2026-12-28: how a piece is worn, and the room for owned clothing (Kaidan-29's #546, maqrashi's #495)

- **The pack in a piece's key is its wearing style.** 0x01A67930 writes it at +4 (0 -> 0x44E21C90, "base") and makes no key when neither the item
  nor its parent item has a record for it in its style list (0x03E47940: 0xB8 bytes a record, +0x0C how many, +0x10 the array). The values are the
  joaat of plain names. Found by hashing words against tools/re/wardrobe_audit/npc_kit_items.json: 3F016923 tucked, D3D1DBA2 untucked, 0B200C62
  hightucked, 03AFCF04 rolled_mid, ECC6017D open_rolled, 0CA9532A no_belt, CCDDAC6E mid_waist, 8B3F6913 tied_waist, 9C783318 open, 69D3EE70 closed,
  785508B7 half_open, B3FF2432 opencollar, 779DD32B cuff_alt, A03CDD16 hoodup, 9ED83011 hooddown, EBFD59B5 raised (glasses), 32CEDAF3 backward,
  83E8716F under_pants (boots). Many others have no name yet.
- The dressing (0x02772770) takes {item, style}, and Kerosene gives it style 0: every build wears a piece its usual way. A saved outfit's 1:1 list has
  the whole key, so the style was in the file all along; `wardrobe::restyle` puts those pieces on again with it.
- **Jason and Lucia are different** (2026-12-29, in game: a hoodie saved with its hood up came back with it down). Their own pieces' records hold no key
  Kerosene takes (byte 11 isn't 0xFF: +0x08 is something else there), so their outfits had no style in them. The record still starts {item, style}: the
  copy below reads both there, and so does the list the game's own Wear Style row works from (`_0x21657BA953693A3B`, 0x03EB21E0, with
  0x019F1710 giving the record). `_0x8A7A172421D89484` (type, item) lists an item's styles (0x03E46030). metaped::worn reads the style from there
  for every piece, and metaped::dress hands it to the build. An item's style that 0x03E47940 doesn't know is left out of the build by 0x01D8E120.
- **Make-up in place of brows and lashes** (2026-12-29, ViceHook.log, Lucia after Barber Anywhere): her own look has brows 7C50AD43, lashes 83A664E7,
  browscolor BC5D1108 and lashescolor BB5A1E47; made up she has makeupfacefull D45CC3CE, makeupbrows 0242A48F, makeuplashes 637BC818 and A9B16C2E (name not
  found) instead. Two sets, never both, unless Kerosene puts one on by hand and leaves the other: an outfit has to take the other off.
- The copy of a ped into a look inventory (`_0x01905CE10F8F2159`, 0x01AD8E10: metaped::rebuild, and what Keep Changes in Save writes) reads item and style
  from each piece's record (+0x00, +0x04) and hands both to 0x02776420: a whole build of what they wear keeps the style, unlike the dressing above.
- **Owned clothing is one pool for both leads** (CClothingItem, pointer at 0x07ED55E0, made at 0x05D18EE0): +0x0C how many fit (5,700), +0x10 in use
  (0x02EBB215 lock inc, 0x02EBCE00 lock dec). With none free 0x02EBB1E9 makes nothing and the piece is gone without a word. Add All in game
  (2026-12-16) came to 3,110 for Lucia and 2,783 for Jason: 5,893 together.

## 2026-12-28: a checkpoint's snapshot, and saves that wait during a mission (xiaochen2025y-cyber's #454)

Jason and Lucia without guns, items, cash and BuckMe after a checkpoint retry, with a look of Wear Their Look on. Read in
1.0.2.1's code (not tried in game). RVAs:

- `_QUEUE_SAVEGAME_OPERATION` 0x03E8EB30 -> 0x03E9A200 takes 0 and 1 only -> 0x028BB810: clears the "good" byte (0x078B2678 + op) and starts
  the job at 0x078B26C0 (0) or 0x078B26E0 (1). Its worker 0x0289F070 fills a buffer in memory and sets the byte. No file.
- `_0xAF10CDDE830690ED` 0x03E92500 -> 0x0289EAA0 reads that byte: is there a snapshot to go back to?
- `_0x067CE418333A1B8A` (op, flags) 0x03E8EAD0 -> 0x028BB900 -> 0x0289EA30 goes back to it (it needs the byte). The list of blocks (0x028A13E0)
  always has both inventory blocks: 0x028A8230 (load 0x0288C3F0) and 0x028A8420 (load 0x02887580). Each load first empties every inventory
  (0x02EDE390 on the manager at 0x0A922BD8, 0x01C80410 per entry), then fills them from the buffer.
- ViceHook's holdGameSaves holds operations 0 and 1 together with the autosave. A held one is answered as queued and not made, and the good
  byte of the last one stays. Kerosene held them for as long as a look was on, the whole mission. So a retry went back to a
  snapshot from before, or found none. Not proven: that this is what emptied the inventory in the report.
- 0.15.5: nothing but being a model holds them during a mission or activity (failsafe.cpp). A look stays on meanwhile (wearlook.cpp).
  The autosave alone still waits there for a lead without a head or body, or an inventory that reads empty: a snapshot asked for
  meanwhile is let go in the same tick (dropHeldSaves takes the autosave out first).

## 2026-12-28: the body control setter (#415, #452)

0x04F95310 `(store, id, value)`: returns at once, writing nothing, unless the byte at store+0xE8 is 1. With store+0xE9 at 1 the value goes straight
into the values (+0x68); else it's kept in a map (+0xA8, its lock at +0xB8). It never compares with the value that's there. Not found: what
empties that map, and whether the body is shaped again only when a value changes (why a slider moved and put back helps after a load).

## 2026-12-29: taking pieces off, and the last build that wins

Outfit 1 (no clothes) after outfit 3: a hoodie, shoes or nails stayed on in some presses (session log, 26 passes, all explained by this). 1.0.2.1, RVAs:

- Taking a piece off that others are fitted to (hoodies, trousers, shorts, tank tops, make-up lashes and brows) starts a build of the whole look in the
  background: 0x02798B60 -> 0x027992C0, from what is on at that moment minus the pieces of that one call. Shoes, nails, face make-up and own brows are only
  marked and are gone shortly after.
- Several such calls in one frame are builds side by side, each still holding the others' pieces. The one that lands last wins and brings them back.
- metaped::remove with all categories in one call makes one build without any of them. wardrobe.cpp's takeOffAll does that, waits until they're gone, and only
  then tries what's left one by one. The simulator does the same now (metaped::simRefit): the old code fails three of its six new checks.
