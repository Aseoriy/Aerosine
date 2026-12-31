# Developing Kerosene

How Kerosene is built and where its data comes from. For install and use, see the [README](../README.md).

## Data files (`mods\Kerosene\`)

| File | |
|---|---|
| `vehicles.txt`, `peds.txt` | `category|model name` (optional `|0xKEY`). `peds.txt` and `src/models_default.inc` are written by `tools/gen_ped_categories.py --dump peds.json --names names.txt.gz --write` (0.12.0: DurtyFree's gta-vi-data-dumps and the Vice Viewer VI name list; 27 categories). Missing files fall back to a built-in copy. A vehicle's optional 4th column is a version: `name=Police Lowline;presets=0x25A217E7,...` (the game's presets, the next one each spawn; `research/vehicles/NOTES.md`), or `title=` (0.11.1): the game's English name of a plain row, not a version |
| `vehicle_parts.txt` | the Mod Shop's names (0.11.1, `tools/re/gen_vehicle_data.py`): `S|slot hash|group|name` (196 slots), `P|item hash|name` (13,101 parts), `K|model|kit|name|presets` (every kit of every model, its own first, and their presets) |
| `vehicle_model_parts.txt` | `model|item,item,...`: each model's parts across all its kits' presets (Mod Shop > Parts for This Vehicle) |
| `clothing_options.ini` | Wardrobe > Anywhere Options, read as the game starts, before any save loads: `more_room` and `passers_by` (1: on), `owned_most` (the most pieces both leads were seen to own: less room than that is warned about) |
| `vehicle_upgrades.txt` | the full upgrades bought in Mod Shop Anywhere, the newest first (200 at most): `model\|goal\|before\|parts\|parts\|parts`, each list `slot:item,...` (hex). What a car had before one is only known from here after a restart of the game |
| `vehicles_saved.ini` | Saved Vehicles (0.11.1): `count=N` (10 to 200), `slot.N=name|model|key|kit|preset|dirt|slot:part,...|part,...` (hex) |
| `vehicle_tunes.ini` | the Handling Tuner (0.15.0): `on=0/1` (Use My Handling), `car.<model key, 16 hex digits>=<name>\|weight,grip,brakes,steering,handbrake,gears` (percent) |
| `radio\` | your songs for KERO Radio (0.15.0): MP3, WAV, FLAC, M4A, WMA, AAC |
| `screenshots\` | Take Screenshot's pictures (0.15.0): `YYYY-MM-DD HH-MM-SS.png` |
| `lent_weapons.txt` | weapons that addons lent the player (0.15.0), so Kerosene can take them back after a restart: `<weapon> <guid> <guid>` (hex) |
| `weapons_saved.ini`, `loadouts_saved.ini` | Saved Weapons and Saved Loadouts (0.13.0), with every part and finish |
| `drivetrain.ini`, `drivetrain_vehicles.ini` | Drivetrain & Sound's settings, for all vehicles and for each one ([DRIVETRAIN.md](DRIVETRAIN.md)) |
| `exports\` | themes exported with Export as Workshop Theme |
| `vehicles_captured.txt` | vehicles added with Add Current Vehicle to List: `Captured|model|0xKEY|preset=0x...;items=0x...,...;kind=police` (0.9.2; older ones may still be at the end of `vehicles.txt`) |
| `bookmarks.txt` | `name|x|y|z|heading` |
| `spawn_by_hash.ini` | Spawner > Spawn by Hash's Recent (0.12.0): `recent.N=<type>|0x<hash>|<name>`, newest first, 20 at most (type: 1 vehicle, 2 ped, 3 object, 4 clothing, 5 part, 6 weapon, 7 preset, 8 inventory item (0.13.0)) |
| `training.ini` | Training Levels' locks (0.12.0): `jason.` / `lucia.` + `strength.` / `cardio.` / `focus.` + `level`, `points`, `sessions` (levels from 0), only for a skill that's locked; `jason.weight.tier` / `lucia.weight.tier` (0..3) for a locked weight |
| `items.txt` | the Item Spawner's list (0.13.0, `tools/re/gen_items.py`), for reading: `0xHASH|name|category|group` (1,627 items of the game's item catalog); the menu uses `src/items_catalog.inc` |
| `objects.txt` | the Spooner's object names (0.12.0, Kyuhl's #106): `category|model name`, about 4,800 read from the running game (not every object: the game's name lists are obfuscated) |
| `sandbox_state.ini` | what the Sandbox made (0.12.0, Gamen0ut's #174): `pid`, `count`, `e<N>=<handle>:<handle>` (hex), `fxcount`, `fx<N>`; deleted after a hot reload in the same run of the game (same `pid`), else cleared |
| `loadouts.txt` | your loadouts: `name|weapon hash,weapon hash,...` (hex), written by Weapons > Loadouts |
| `scenarios.txt` | `Label|0xHASH` for NPC scenarios |
| `settings.ini` | menu position, colours, hotkeys (`menu_key`, `clean_key`, `ghost_key`, `noclip_key`, `first_person_key`, `spooner_key`; the Spooner's own `spooner_*` settings; `camera_mouse_speed`, `camera_stick_speed` and `camera_smoothing` (0.15.0) for its camera, the Detached Freecam's and Noclip's), First Person in vehicles (`first_person_vehicles`), Christmas snow on / off (`snow2`: Snow, off by default since 0.11.1, when it was `snow`), noclip speed and transparency, the selected theme (`theme_file`), speedometer (`speedo_*`), Visuals (`vis_*`), experimental lock, the freecam camera hash once found, and the pads (0.10.2): `pad_game_filter=0` (the game's GameInput isn't filtered while the menu is open) , `pad_emulation=0` (a pad the layer doesn't read isn't shown to it as an Xbox pad; `=2`, 0.11.0: shown even when the layer's program has its own reader for that kind) and `menu_keys_only=0` (the open menu keeps the whole keyboard from the game, not only its own keys), `keyboard_driving=0` (W and S aren't added as the throttle and brake in the driver's seat), `pad_input=0` (0.14.5, arnaudaprahamian's #341: the pads are the game's: no pad button opens or moves the menu, fires a hotkey or pad combo, shifts the drivetrain or flies Freecam, Noclip or the Spooner, no button, stick or trigger is kept from the game, addons get no pad capture, there's no HID reader, no pad tap thread and no Xbox pad emulation; the menu and every hotkey are keyboard only. What follows the pad as the game gets it still reads it, through ViceHook or XInput: Auto Drive lets go when you steer or press a trigger, an animal you walk on the stick is left to you, Brake Power and the drivetrain's pedals, steering and traction control follow the triggers and stick), `tap_rescue=0` (#386; since 0.15.0 also nothing in front of the game's window until a text box is used, #385: no quick taps are added to what ViceHook shows the menu, keyboard or pad, and the pad tap thread isn't started; as before 0.14.2), and Remember Options (0.11.0): `remember_options=0` switches it off (on when missing), and each remembered row is `remember.<page>.<row>=<value>` (the page's title image id or English title, the row's English label; a list as `index\|option text`), Key Bindings (0.11.0, Gamen0ut's #109): `keybind.N=<[Ctrl+][Alt+][Shift+]key or none>\|<pad combo or none>\|<when: 0 always, 1 on foot, 2 in a vehicle>\|<keep from game 0/1>\|<page id name>\|<row's English label>\|<page's English title>` (#109's `key\|when\|keep\|title\|row` is read too), hotkeys set to no key as `none` (0.11.0, Esc on the row; never `menu_key`), `perf_log=1` (0.11.1: every per-frame step timed, the slowest written to ViceHook.log every 10 s as `perf:` lines, and ViceHook 0.3.4's own timings switched on through `setPerfLog`), `sdl3_note=1` (0.11.1, #108: the one notification that `SDL3.dll` in the layer's folder keeps a PlayStation pad's adaptive triggers off was shown), and `reload_plugins_pad` (Reload Plugins' pad combo; its key is ViceHook's, in `ViceHook.ini` beside `ViceHook.dll`: `[keys] reload_key=Insert`, `console_key=`, a key name, `0x2D` or `none`); 0.13.5: the Workshop's `workshop_*`, HUD widgets' `hud_enabled`, `hud_scale` and `hud_widget.<addon>.<widget>=on,anchor,x,y,scale,opacity,menu,clean` (only widgets the player moved), addons' hotkeys `addon_hotkey.<addon>.<hotkey>=<[Ctrl+][Alt+][Shift+]key or none>\|<pad combo or none>` (only ones the player changed), and Addon Settings' `addon_max_huds`, `addon_max_textures`, `addon_max_hotkeys`; 0.15.0: `hair_colour_build` (1; 0: a hair colour on another model isn't followed by a whole build, #407); more of 0.15.0: `vehicle_plate` (My License Plate), `kero_radio` (1), `kero_radio_shuffle` (0), `kero_radio_volume` (100), `noclip_faster_key`, `noclip_slower_key` and `screenshot_key` (each also with a pad combo), `addon_sound_volume` (100), and an addon's shares (Addon Settings > Limits), `addon_share_` and: `bones` 32, `tiles` 4, `labels` 64, `markers` 32, `changed_cars` 16, `sounds` 16, `stations` 4, `pictures` 32, `owned` 128, `bodies` 32, `worn` 32, `values` 32, `weapon_stats` 32, `wheel_items` 4, `vehicles` 49, `peds` 60 |
| `banner.png` | header logo; `titles\<menu>.png` (1024x128, transparent) adds per-menu title art. The titles' letters are the game's own Pricedown, drawn by ViceHook (`src/gamefont.cpp`, 0.15.0) |
| `outfits.ini` | saved Wardrobe outfits: `jason_N` / `lucia_N` = worn item ids (hex) and `live:ID` for live-look pieces (0.14.1: `live:ID:PACK` for a piece outside the catalog, its style); `slot.N` = `<model name>|<outfit>`, shared outfits of any model: `look:N` (its character look), `LO:HI` piece keys, `-ID` look pieces not worn, `?ID` pieces that can't be saved (0.10.0; `model.<model name>_N` entries from earlier 0.10.0 builds move into free slots); 0.11.0: after either kind, `=item:category[:key lo:key hi:gender]` for every piece worn when it was saved (put back 1:1), `wear:<model>:<look>` on a story outfit saved in Wear Their Look. Optional labels such as `jason_1.name` and `slot.2.name` survive an overwrite and clear when the outfit is deleted. `count.slots` / `count.jason` / `count.lucia`: how many slots each list has (15 at first, Add More Slots adds 5); 0.14.0 (#83): `jason_undressed` / `lucia_undressed` = what they wore at Take Off Everything, as a story outfit (Put Clothes Back wears it, then it's removed), and `jason_wearing_off` / `lucia_wearing_off` = the `=item:category[:key]` pieces taken off in Wearing Now (its Off rows); 0.15.0 (#313): `option.clothes_only` (the Clothes Only switch), and `only:clothes` in an outfit saved with it on |
| `bodyshape.ini` | Body Shape (0.10.0): `jason.` / `lucia.` + `body.<control>`, `size`, `face.<slider>`, `fit.<slider>`, `bounce.<slider>` (percent, or cm for fit), `stand=0` when Stand Straight When Taller is off, and each character's own values (`base.<control id>`, `own_size`), read once; only what differs from the start is written |
| `locations.txt` | the 1,414 named places of Locations (region, district, category, flags); add your own lines |
| `locations_fixes.txt` | exact spots saved with Locations > Fix Last Location (they also calibrate the rest) |
| `locations_surveyed.txt` | (0.14.0, #84) `id \| x \| y \| z \| heading`: a walk-in hotel's street door from the game's map data, z the floor, heading in degrees facing the door; written by `tools/gen_surveyed.py` from a survey JSON; a fix for the same place wins, and they don't calibrate the map |
| `themes\*.ini` | custom themes (colours, sizes, PNG images, frame, effects); see `themes\README.txt` |
| `locales\*.ini` | translations (0.10.0, by xuanwoa): `zh-CN.ini` is Simplified Chinese, `en-US.ini` the English key list translators work from; see [TRANSLATING.md](TRANSLATING.md) |
| `look_items.ini` | the pieces of each look of a model, learned by Saved NPCs (0.10.1): `<model key hex>.<look> = item,item,...`; delete it to learn them again |
| `saved_character_looks.ini` | Model Changer > Saved Character Looks (0.10.1, from woxa99's pull request #20): `<model key, 16 hex digits>.<look> = 1`, one line per starred look, 150 at most |
| `saved_npcs.ini` | Model Changer > Saved NPCs (0.10.1): `npc.N` = `<model name>|<outfit>`, the outfit written as in `outfits.ini`'s `slot.N` (empty after the bar: the model's own look), N 1 to 20; since 0.11.0 the outfit also has its 1:1 list (`=` entries), and `count` is how many slots there are (20 at first, Add More Slots adds 10) |
| `state.ini` | runtime state used after a hot reload: the freecam camera, noclip and your bodyguards; your hidden story character while you're another ped (`original_ped`, `original_borrowed` when it's an NPC you took over, and `original_session`, the run of the game the ped reference was written in, 0.10.1); since 0.11.0 who you left across game runs (`away`, `original_char`), the bodies Jason and Lucia were seen in (`story_model.<character>`) and the models Kerosene put you in (`became_models`), so Restore Original Character works after a restart; `swapped_from` (0.12.0): the lead Match Body swapped you away from (1 Jason, 0 Lucia), undone by Revert to Yourself or Restore Original Character and dropped once you're that lead again |
| `wear_look.ini` | Wear Their Look (0.11.0): per lead (`jason_` / `lucia_`) the look worn (`_model`, `_look`, `_on`), `keep`, `match`, `mode`; the way back: `_guard` (has worn a look), `_donor` / `_donor_model` / `_donor_look` (the look's own pieces, read off a hidden ped), `_base` (body pieces every ped of the lead's model has), `_before` (every piece worn when the first look went on, `item:category[:key lo:key hi:gender]`), `_restored`, `_self` (as last seen without the look), `_chosen` (pieces from outfits worn since, never the look's) and, since 0.11.1, `_settled` (pieces of the look the game put straight back after three fixes: the guard leaves them alone; cleared by your own Restore, Revert or the next look) and `_paused` (the guard paused after more than 4 fixes in 5 minutes, until your own Restore, Revert or the next look) |
| `body_layers.ini` | Wardrobe > Body Layers (0.12.1, from Syarx's #66): the layers of Jason's and Lucia's body taken off, kept off between sessions: `<model key hex>.<item hex> = <category> <key lo> <key hi> <key gender> <keyed>`; delete it to have them all back (Reset Kerosene moves it aside with the other settings) |

### Exact categories from your game files

Needs Python 3 and [vicerpf](https://github.com/0x000NULL/vicerpf):

```
python tools\extract_models.py "D:\path\to\your GTA VI folder" --out "%LOCALAPPDATA%\victory\mods\Kerosene"
```

Then *Settings > Advanced > Reload Data Files* (or restart).

## How it's organised

`src/version.h` (version), `core.h` (the hook-free core: `util` / `jobs` / `models` / `ui`), `engine.h` (what
features need from the game, in Kerosene's own types), `engine_vicehook.cpp` (the only place engine calls become
ViceHook natives), `builds/` (numbers that belong to one game build, picked at runtime), `kerosene.h` (core + the
hook, for files not yet moved), one file per feature area, `i18n.cpp` (translations: `i18n::tr` for menu text, `i18n::name` for data names;
0.10.0, by xuanwoa), `addons.cpp` (the addon API of `include/kerosene_addon.h`: other plugins' pages under Addons,
`docs/ADDONS.md`; 0.10.0, by NaVAWU; since 0.13.5 also the game's events (Kerosene's own watch) and the bridge to
ViceHook's event bus: out always (addons' named events, `kerosene.*`), in only on ViceHook 0.14.1+ and only what addons
ask for (missions by name, "*" for named), plus `kerosene.call`, always since 0.15.0; simulator `KEROSENE_SIM_EVENTS=1`, tests/sim/events_test.cpp; services
and dependencies, `KEROSENE_ADDON_REQUIRES` resolved into a start order (`resolve()`, at the end of each module scan),
the Waiting state, services, interfaces and `kerosene.call`; simulator `KEROSENE_SIM_SERVICES=1`,
tests/sim/services_test.cpp, with `KEROSENE_SIM_EXAMPLES` set to a folder holding `examples\library-addon` built as
`libwallet.so` and `libbounties.so` (`run_sim.sh` and `Makefile.sim` build them); and `examples\api-test-addon`, every
1.3 call to its limits, run in the simulator by `KEROSENE_SIM_APITEST=1`), `bodyshape.cpp` (Wardrobe > Body Shape: body controls, size and a
hook on the game's skeleton posing for face, fit, bounce and standing; 0.10.0, from the Modmee Character Editor, KLVS
and Z-ROX), `tuner.cpp` (0.15.0: the Handling Tuner; `handling_tune.h`), `shots.cpp` (0.15.0: Take Screenshot),
`keroradio.cpp` with `radio_songs.cpp` (0.15.0: KERO Radio, and the songs of every station), `entities.cpp` (0.15.0: the one list of everything
that's loaded, and whose it is), `vault.cpp` (0.15.0: Open Nearest Vault), `camera_feel.cpp` with `camera_motion.h` and `mouse_turn.h` (0.15.0: one camera core for
the Spooner, the Detached Freecam and Noclip), `game_values.h` and `body_parts.h` (0.15.0: the names an addon can use), the `addon_*.inl` parts of `addons.cpp` and the
`undo_*.inl` parts of `undo.cpp` (0.15.0). Rules that need no game are in small headers of their own (`menu_stack.h`, `window_chain.h`, `click_claim.h`, `row_step.h`, `piece_asks.h`,
`saved_lines.h`, `gun_base.h`, `ignore_you.h`, `plane_boost.h`, `wardrobe_rules.h`, `theme_delete.h`, `script_heap.h`, `load_pace.h`, `training_rewards.h`, `search_text.h`), each with a test in `tests/` that says at its top what it checks.
Then `keybinds.cpp` (Settings > Key Bindings: any key, combination or pad combo runs a menu row with the menu
closed, through `ui::pickRow` / `ui::runRow`; 0.11.0, from Gamen0ut's #109), `favorites.cpp` and `search.cpp` (0.13.0:
Favorites and Search All, on the menu engine alone: rows named by `ui::RowRef`, found with `ui::findRef`, reached with
`ui::goToRef`; a module offers its things by name to Search All with `search::addSource`, made by its own row code),
`weapons.cpp` (0.13.0: the weapon catalog from `src/weapons_catalog.inc`, which `tools/re/gen_weapons.py` writes from the
game's item catalog with the locale keys; `research/weapons/CATALOG.md`; simulator `KEROSENE_SIM_WEAPONS=1`),
`items.cpp` (0.13.0: the Item Spawner, from `src/items_catalog.inc`, which `tools/re/gen_items.py` writes from the game's
item catalog with the locale keys; `research/items/CATALOG.md`; simulator `KEROSENE_SIM_ITEMS=1`, `items::simGive` stands in
for the game's give), `inventory.cpp` (0.13.0: a story character's inventory walked, `namespace inv`, shared by the weapons
page and the Item Spawner),
`weatherfix.cpp` (0.13.0: Fix Game Weather, the game's own stuck weather on 1.0.2.1: every address it uses checked
against the instruction that uses it; `research/weather/FIX-NOTES.md`; simulator `KEROSENE_SIM_WFIX=1` on a stand-in image),
`workshop.cpp` (0.13.5: the Workshop, themes and addons from kerosene.gg: the signed catalog, installs, updates, removal,
previews and its pages, on `net.cpp` (one HTTPS GET through WinHTTP, shared with `updates.cpp`), `wcrypto.cpp` (SHA-256 and
Ed25519 verification) and `json.cpp`; `src/workshop.h`; the list itself is made by the website from its listings
(`src/lib/workshop/game.ts` there), signed with the key `tools/workshop/kws.mjs keygen` made; `docs/WORKSHOP.md`;
simulator `KEROSENE_SIM_WORKSHOP=1` and `=2` against a test kerosene.gg that `tests/sim/workshop_fixture.mjs` makes,
and `=3` against the website's own list (`KEROSENE_WEBSITE`), `KEROSENE_SIM_NET_ROOT` standing in for the web),
`hud.cpp` (0.13.5: HUD widgets, what addons draw on the screen through addon API 1.3: each widget's drawing recorded
in units and shown every frame where the player put it, Settings > HUD Widgets; simulator `KEROSENE_SIM_HUD=1`,
tests/sim/hud_test.cpp), `pixtex.cpp` (0.13.5: pictures from pixels on any ViceHook: from memory where it has createTextureFromPixels, else through PNG files in Kerosene\cache\pictures that createTexture loads; simulator `KEROSENE_SIM_HUD=2`), `input.cpp` (0.13.5: addons' hotkeys, listed and rebound in Settings > Hotkeys > Addon
Hotkeys and kept in settings.ini, conflict-checked against Kerosene's hotkeys and Key Bindings both ways; the keys,
typed text, pad and mouse addons read, and what they keep from the game, through pads.cpp; simulator
`KEROSENE_SIM_INPUT=1`, tests/sim/input_test.cpp),
`vhx.cpp` (0.15.0: ViceHook's newer calls, listed by feature in `vhx_calls.inc`, looked up once at the start and never
imported, so an older ViceHook still loads Kerosene; getHookFeature is asked once: ViceHook has searched the game before it
loads Kerosene. It isn't asked about sound calls, as that alone starts Windows' sound. A new call is one line in `vhx_calls.inc` and is called as `vhx::calls().name(...)` once
`vhx::ready(...)`; its rows get `.offIf(vhx::why(...))`, which makes them N/A with the reason. Rows behind
a link need their own. `python tools/check_vicehook_calls.py` checks the list and what the built
Kerosene.asi imports; `tests\old_vicehook\run-tests.cmd` loads that .asi with stand-ins for ViceHook 0.3.1 to 0.38.0;
`tests/vhx_test.cpp` and `tests/remember_off_test.cpp` have their commands at the top. Run all four before a release.
`vhx::sure()` says whether a ready feature is more than "nobody said no": it's what turns has_feature's yes into unknown. **A new addon
call** goes at the end of `KeroseneApiV1` and in a row of `kParts` in `addons.cpp` (has_feature's names): the row answers by itself once all its
calls are in the table. The planned calls are in the rows already, so only a renamed one needs a change (also in docs/ADDONS.md and API Test's `kFeatures`), and the counts in API Test's README. Set it in `fillApi`, and put it in the table of calls in docs/ADDONS.md: the check tool finds one that's missing. **Give the call a line at the end of `kCalls` in `examples/api-test-addon/bad_calls.h`** with the bad input
it must refuse: without one neither API Test nor `tests/undo_addons_test.cpp` compiles. Add its place to `tests/addon_abi_test.cpp` too. When an API version is released, freeze its header in
`examples/api-test-addon/old_api` (`tools/check_vicehook_calls.py` compares them all with today's) and add its calls to `old_addon.cpp`. Once released, a name never
gets more calls: a new call gets a new name. The check tool finds a call without a name and a row with only some of its calls),
`undo.cpp` (0.15.0: what addons change in the game, and the way back; `src/undo.h` is its contract. Every such change is made through
it with the addon as the owner, never with ViceHook's call directly, so it's undone when the addon stops (`retire()` in `addons.cpp`)
and on Turn Everything Off (`addons::effectsOff()`). **To add a kind:** a line in `undo::Kind` before `Count`; a row in
`undo.cpp`'s table with its name, its label for the player (Addon Details shows it by itself; put the text in `data/locales` too), the report's words, the ViceHook feature it needs, how to put it on, how to take it off, whether
it's still there and two flags (`undo.h` explains them); for a value, a function that makes its key and a line in `sane()`. Then the addon call only checks its arguments and calls `change()` in `addons.cpp`, which
turns a used-up share into `KEROSENE_LIMIT` and a log line. The game's own messages are made with `undo::show` instead, and `undo::kAlerts` is their only shared limit. ViceHook opens a pop-up without a background (white under white text), so `openPage` in `undo.cpp` puts a hook on the game's page function and fills in the game's default for scripts, `kScriptPage`. After a game update, look for "pop-ups keep a white background" in ViceHook.log: `kPageOpen` is the pattern to renew. **Shared limits (0.15.0):** a kind that uses up one of ViceHook's fixed places, or that Kerosene itself limits (markers, changed cars), names its
`undo::Pool` in its table row, and `undo::set`, `undo::marker` and `undo::markerOn` refuse a new place past the addon's share or everyone's. Spawned cars and peds are counted in `addons.cpp`
(`g_spawned`, by addon id). The numbers are the `kShare` table in `addons.cpp` and `kMost` in `undo.cpp`; the settings, the log and the Shared Limits page come from them. Nothing in the table may wait; a change that takes over 50 ms gets a line in ViceHook.log. API Test tries it through a private table, `examples/api-test-addon/undo_test.h`, at the end of
`addons.cpp`'s services: its kinds must match (a `static_assert` says so). Handling, siren traffic, markers and messages have their real calls, so it can't change those any more, and it goes when all the 1.4 calls exist; `tests/undo_test.cpp` is
`undo.cpp` alone, `tests/undo_addons_test.cpp` the test addons on the real `addons.cpp`, stopped in every way, and all of *Run All Automatic Tests*; `tests/street_race_test.cpp` drives whole races with `examples/street-race` on a stand-in Kerosene),
the game's own menus where you stand (Barber, Nails, Tattoo, Clothes and Mod Shop Anywhere): `here.h` lists its files. The shop's
script controller is started through the script VM, on the story script's thread, with a camera of Kerosene's own
(`here_script.cpp`, `here_shop.cpp`, `here_camera.cpp`, `here_loading.cpp`), `here_prices.cpp` (the prices, 0 while such a menu is open),
`modshop_extras.h` (the mod shop's Extras tab and its files; its full upgrades are chosen by `vehperf.cpp`, the game's own rating of
the car, and `allround.h` with `perf_parts.inc`, each part's measured effect; tests/allround_test.cpp, tests/modshop_upgrade_test.cpp), `nhook.cpp` (a stub over one of the game's native handlers),
`barber/sync_hook.cpp` (you stay where you are when the menu ends), `nails/hand_mix.cpp` (her hand follows the stick),
`look_guard.h` with `failsafe.cpp` (a look that fell apart in one of these menus is put right, and the saves wait), `clothing_options.h`
(two switches, off at first, for what follows), `clothing_room.cpp` (room for 30,000 owned pieces), `npcclothes.cpp` and `kitfiles.cpp` (the passers-by's clothes:
`src/npcclothes/list.bin` says which, in numbers and names of Kerosene's own, and `pics.bin` which of the game's pictures a
tattoo's tile shows (its number and ink colours, no picture); their definitions are read from the player's
packs.rpf at each start and put into the game's item tables),
`main.cpp` (entry, two script fibers). Features on the
engine can't call natives at all; `src/ENGINE.md` explains moving a feature, adding a build or swapping the hook,
and `python tools/check_layers.py` shows how far the move has got. Slow work (spawning, model loading, ground
probing) runs on a second fiber so the menu never freezes. `tests/sim` runs the whole plugin against a
simulated game and checks every native call's cell count against the NativeDB (`tests/sim/run_sim.sh`); with
`KEROSENE_SIM_DUMP=json` it writes the whole menu as the code builds it to `docs/menu.json` (`tools/export_menu.sh`, which runs
`tools/fix_menu_export.py` last: it puts the rows right that only work on Windows or need a real ViceHook;
the website's menu replica and "What's in it" are built from that file, so run it before a release when the menu
changed). The addon API's return codes, types, flags and constants are written once, in `tools/addon_api_ref.py`
(0.13.5): `python tools/addon_api_ref.py md` prints that part of `docs/ADDONS.md`, and `ts` the website's
`src/data/addonApiRef.ts` (Docs › Addons), so add a new constant there and paste both. It also
plays the game's side of the issues it guards: a second start of the plugin (#9), a sinking spawn and parked cars (#8),
combat, damage and relationship groups for the bodyguards (#10), fake addons for the addon API (`addons_test.cpp`, spawning through Kerosene since 0.12.1) and the Body Shape menu with a simulated Jason and Lucia
(`bodyshape_test.cpp`), and the way back from Wear Their Look (0.11.0: a look kept across a restart, the game dressing
Jason in it again, a record that holds the look and adds a piece; `g_simRebuild` builds Jason afresh on a despawn and
spawn, `metaped::simLookOf` gives the hidden peds their own looks; 0.11.1: what the guard costs in an idle minute, a piece the game puts straight back, the pause kept across a restart, a nail job that no build gives back, and a look of the lead's own model; 0.12.0: Match Body's swap remembered and undone by Revert to Yourself and Restore Original Character, and Swap Character). It needs `/tmp/veh_names.txt` and `/tmp/kits.txt`
(the model names of `data/vehicles.txt` and `data/peds.txt`, one per line; `KEROSENE_SIM_KITS=path` reads the ped names from another file, 0.12.0). `KEROSENE_SIM_LAYER=larp` (or `larp-migrate`, with an
old `settings.ini`) runs it as larp, for the hotkeys (#5); `minixs` / `minixs-migrate` as MiniXS (0.10.2), and
`KEROSENE_SIM_PAD=1` a pad that works the menu through `getPadState` alone. `KEROSENE_SIM_KEYBINDS=1`, then `=2`, runs Key
Bindings and Reload Plugins against a fake ViceHook that has `getHookKey` / `setHookKey` / `requestPluginReload`
(`simVhExports()` in the shim hands any export in by name). The main run (0.12.0) also covers the NPC kit pieces: `metaped::simUnregistered` holds items no registered kit defines
(never loaded, as in game) and `looks::simPin` is what asking for a model's look registers; the "== restore failsafe" block
takes restore points and restores an invisible Jason; 0.12.1: the story wardrobe block wears gloves and a balaclava by
hash (outside the catalog and Extra Pieces, keyless, refused by the wardrobe), saves them in an outfit and wears it back,
with and without the 1:1 list; "== reset kerosene" checks Reset Kerosene (the files moved aside and
not written back), and the keybinds run its plugin reload. "== spooner" turns Spooner Mode on and off on its key, flies it, and checks its page, a setting, the
Hotkeys row, that the pad is kept from the game, and the object browser by keyboard (search, spawn, Recent, Placed,
Delete); the pad run (`KEROSENE_SIM_PAD=1`, in run_sim.sh) flies, looks, opens the browser and spawns from it, and rotates
the selection with LB / RB and the right stick (the sticks are `g_simPadLX` and the rest; `SET_ENTITY_ROTATION` is
simulated); "== sandbox" opens the Sandbox, runs Meteor Shower and stops it with Turn Everything Off, checks what Remember
Options keeps, and the cleanup after a hot reload (only with this run's process id). The Wardrobe's NPC data is rebuilt by
`tools/re/wardrobe_audit/scripts/npc_kits.py` (npc_kit_items.json, kit_pins.json, kit_record_holders.json, from the decoded
ped kit files) and then `tools/re/gen_wardrobe2.py` (README in tools/re). `KEROSENE_SIM_HASH=1`, then `=2` (0.12.0), runs Spawn by Hash: parsing, every kind, the page's actions,
objects through ViceHook's `spawnObject` and Recent across a restart; `KEROSENE_SIM_TRAINING=1`, then `=2`, Training Levels
against a fake story arena. `KEROSENE_SIM_AMMO=1` (0.12.1, #120) runs Remove All Ammo against a weapon pool and ammo
records laid out in test memory as the game has them (`ammo::setTestMemory`). `KEROSENE_SIM_DELETE=1` runs Delete Current Vehicle against a
game that lets you out of the car late, or never (0.11.1, #112). Controllers (`src/pads.cpp`) are tested
without the game on Windows by `tests\pads\run-pads-test.cmd` (`live` shows what Kerosene reads from your pads);
`tools\get_sdl3.cmd` puts the pinned SDL 3 in `build\sdl3\` for the larp zip. `KEROSENE_SIM_TP=1` runs the teleports (`teleport.cpp`) against simulated
terrain (hills, a river, the sea, a place off the map, 0.14.0: buildings with roofs, a road beside them, navigation
data that streams in late) and collision that only streams in around the player: every place in `locations.txt` has to
land and hold. In game, `tpcheck nature` in `lab.run` does the same for real and logs
each place to ViceHook.log.

`Menu::markNew("0.11.1")` tags a row or page NEW. A tag shows for its whole release series up to this build (0.11.0's and 0.11.1's rows in 0.11.1, never 0.10.x's or a later one's), until it's seen; what's seen is kept in `settings.ini` (`new_seen=`, by series, so it carries over from one 0.11.x to the next), and Mark All as Seen covers each version on its own. `perf_log=1` in `settings.ini` times every per-frame step (`PERF(name, call)` in `main.cpp`) and logs the slowest every 10 s as `perf:` lines in ViceHook.log (0.11.1).

The installer and updater (`release\install.bat`, `release\update.bat`) have their own tests: run
`tests\installer\run-tests.cmd` after any change to them (everything happens in `%TEMP%`, never in your game
folders). Two rules keep them working on every PC: a path goes to a CALL as `"%%NAME%%"`, never `"%NAME%"` (CALL
doubles every `^` in its text, so a folder like `C:\Games^1` would break; a FOR variable or `%1` goes into a variable
first), and PowerShell is called with `-NoProfile -NonInteractive -Command` only, never `-ExecutionPolicy Bypass`
(`release.bat` refuses it: antivirus engines flag it, and it does nothing for `-Command`).

## Vehicle audio dependency (Drivetrain & Sound, #211)

The Windows build links [SafetyHook 0.7.0](https://github.com/cursey/safetyhook/releases/tag/v0.7.0)
and its bundled Zydis and Zycore into the ASI. Only the audio translation unit and SafetyHook use the latest
MSVC language mode. The rest of the trainer still builds as C++17.

For an offline build, put [the pinned source zip](https://github.com/cursey/safetyhook/releases/download/v0.7.0/safetyhook-amalgamated-zydis.zip)
in `build\safetyhook-amalgamated-zydis.zip` before running `build.bat`. Otherwise the build
downloads it once. `tools\get_safetyhook.cmd` verifies the archive's SHA-256 before unpacking it into
`build\safetyhook-0.7.0`; a mismatched file stops the build. SafetyHook and Zydis are compiled once into that folder and
kept, so a rebuild only compiles `src\drivetrain\vehicle_audio.cpp` with them (a new pin is a new folder). The simulator uses stand-ins for vehicle data and audio.

The Makefile builds the same audio module when the Microsoft C++ headers include `<expected>` (C++23).
Use Python 3 and recent Visual Studio 2022 headers for full audio. The Makefile accepts the same local
archive or a path supplied with `SH_ZIP=...` and verifies it against the Windows pin. With VS 2019 headers
or `make AUDIO=0`, it prints a notice and builds the driving controls and HUD without the vehicle
audio and wheel callbacks. Custom exhaust sounds, smoke, TCS, ESC and wheel telemetry require the full
build. The normal game sound remains available. Checked on 2026-12-18: xwin 0.10.0 downloads Visual Studio 2022's
headers (MSVC 14.4x, SDK 10.0.26100) without `--manifest-version 16`, and clang 18 builds the full Kerosene.asi with
them given `make EXTRA_CXXFLAGS=-D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH` (those headers ask for clang 19).

See [Drivetrain & Sound](DRIVETRAIN.md) for vehicle support, settings and a test procedure.

## Research notes (what this build relies on)

- Model keys are the low 64 bits of MurmurHash3_x64_128 (seed 0) of the lower-case model name: checked against
  all 327 keys of the game's vehicle model table (ScriptHook VI's list, read from game memory) and the
  player's `0x6B13B6B43F959856` (`player_story000_00`).
- `natives.h` types model parameters as 32-bit; Kerosene calls every model native with the full 64-bit key.
- Entities are 16-byte references; headings are radians; camera rotation units are learned in game.
- While a plugin blocks game input, `GetAsyncKeyState` returns nothing to plugins too; use the keyboard handler.
- Probe before building: `trace count 10` in `ViceConsole.run` counts every native the game's scripts call for
  10 s (cheap, safe). If the game never calls a native, test it with one `lab.run` line before writing a feature
  on it. Most native names are carried over from GTA V and only `verified-*` entries in the NativeDB are proven.
- The lab (`src/lab.cpp`, `mods\Kerosene\lab.run`) is in developer builds only (0.12.0): `build.bat lab` or a
  double-click on `build_lab.cmd` defines `KEROSENE_LAB` and builds it in; a plain `build.bat` and `release.bat` leave it
  out, and a build without it logs once that a `lab.run` it finds is ignored. The lab's screen capture (`GetDC`,
  `StretchBlt`, `PrintWindow`), key presses (`SendInput`) and commands read from a file are what antivirus engines flag
  a DLL as remote-control malware for, so `release.bat` refuses a `Kerosene.asi` that imports `SendInput`, `PrintWindow`
  or `StretchBlt`. Never share a lab build. Use `lab::` code only from `lab.cpp` (main.cpp's `lab::tick` call stays: in
  a build without the lab it's the one-time check above).
- Wear Their Look (0.14.0): a lab build also logs every look's head, body and hair every 0.1 s for 12 s after it lands
  (`wear look [lab]` lines), what its record holds against what landed, and every put-back: send that log when a look
  won't hold. `/DKEROSENE_NO_LOOK_RECORD` builds without writing looks into the outfits the game keeps (0.13.5's
  behaviour).
- Version info (0.12.0): `src/Kerosene.rc` gives `Kerosene.asi` a publisher, product, version, license and source link
  (Properties > Details), all from `src/version.h`: bump the version there and nothing else. `build.bat` compiles it
  with the Windows SDK's `rc.exe` and links `build\Kerosene.res` in (without `rc.exe` it still builds, with a warning,
  and `release.bat` then refuses it). ViceHook's official releases carry the same for `ViceHook.dll` and the loader.
  A DLL that names nobody is one of the things antivirus engines count against it. Keep the strings plain ASCII.
  Explorer's Properties > Details shows version info only for extensions it has a property handler for (`.dll`,
  `.exe`...), never for `.asi`, so a `Kerosene.asi` that has it still shows a bare Details tab. To see it, rename a
  copy to `.dll`, or run `(Get-Item Kerosene.asi).VersionInfo | Format-List` in PowerShell. `release.bat` checks it
  the second way (0.13.1: the description, publisher, copyright and file name too, not only the product and version).
  To have Explorer show it for `.asi` on your own PC, double-click `tools/show_asi_version_info.reg` (admin; it points
  `.asi` at Windows' own version reader, as Microsoft documents for other extensions). It's never shipped or run by the installer.
- ViceHook (0.14.2): Kerosene builds against and ships ViceHook's official release, as it is
  ([0x000NULL/vicehook](https://github.com/0x000NULL/vicehook/releases)). Up to 0.14.1 the zips shipped a build of
  `ACDevkit/vicehook` `larp-support` (upstream's release tag merged and, for 0.14.1, upstream's startup crash fix
  picked); that fix is in the official releases since 0.27.1, and the fork has nothing of its own in the code, so
  it's no longer built or tagged. `release.bat` runs `tools/check_vicehook_latest.ps1` before zipping: it stops when
  GitHub has a newer release than `build\ViceHook.dll`, or when the DLL, its loader and `sdk\vicehook\VERSION`
  disagree (offline it only says so; `KEROSENE_VICEHOOK_PIN=1` ships an older one on purpose). `update_vicehook.cmd`
  takes the newest (or `tag vX.Y.Z`): ViceHook.dll and the loader into `build\` (where `test_build.cmd` and
  `release.bat` take them from, the old ones in `build\backup`), each zip checked against the release's SHA-256 and
  ViceHook.dll against its `vicehook-bundle.json`; the SDK's headers, LICENSE and NOTICE.md into `sdk\vicehook`, with
  `ViceHook.def` (every export `main.h` declares, which build.bat and the Makefile turn into ViceHook.lib) and `VERSION`
  (which release). `update_vicehook.cmd source` takes a build of your own ViceHook checkout instead (`..\vicehook-darner`),
  for trying a change before it's a pull request. What Kerosene needs from ViceHook goes upstream as a pull request;
  until it's in, Kerosene looks the export up with GetProcAddress and works without it (pixtex.cpp is the example).
- Building on Linux (0.12.1, from saucecode's #118): `make` builds the same `Kerosene.asi` build.bat does, into
  `build-linux/` (never `build/`, which holds build.bat's output, ViceHook.dll and the loader for release.bat), with
  clang-cl, lld-link and llvm-rc (LLVM 17 or newer: `apt install clang lld llvm`) and Microsoft's C++ runtime and
  Windows SDK, which [xwin](https://github.com/Jake-Shadle/xwin) downloads (`xwin --accept-license --arch x86_64
  --manifest-version 16 splat --output ~/.xwin`; doing so accepts Microsoft's license terms; `XWIN=<folder>` if it's
  elsewhere). `--manifest-version 16` takes Visual Studio 2019's runtime and SDK 10.0.22621: in December 2026 xwin 0.6.5
  and 0.7.0 stop on Visual Studio 2022's list ("unable to find x86_64 headers for Win11SDK_10.0.26100"). The switches are
  build.bat's (`/std:c++17 /O2 /EHsc /MT /utf-8 /W3 /Brepro`, no UNICODE), with the version resource; `make LAB=1` is
  `build.bat lab`; `make check` runs release.bat's checks on the result (no lab, the version marker); `make clean`
  deletes `build-linux/` only. The release zips are still made by `release.bat` on Windows.
- Linux players (0.12.1): `release/install.sh` and `release/update.sh` are the Linux side of install.bat and
  update.bat, in the same zips. Keep the two pairs doing the same things: a change to one installer goes into the
  other, with its tests (`tests/installer/run-tests.cmd` and `tests/installer/run-tests.sh`; the second runs on any
  Linux with bash, python3 and sha256sum, and uses shellcheck when it's there). Both .sh files stay plain ASCII with LF
  line endings (`.gitattributes`; release.bat refuses them otherwise). In game, `src/wine.cpp` is everything that
  differs under Wine and Proton; it does nothing on Windows. `KEROSENE_SIM_WINE_RUN` in the simulator covers it.
- Research folders: `research\larp` (running ViceHook and Kerosene under larp / CNF), `research\cash` (wallet), `research\map` (fog of war: the game's one fog map behind Reveal Map, 0.10.1; `BLIPS.md` and `blip_styles.txt` are the game's blip styles and icons behind Game Minimap Blips, decoded by `tools\re\blips\blip_styles.py`),
  `research\wardrobe` (the game's MetaPed look, its 241 categories, Take Off Everything and how a piece is put on and taken off in place), `research\camera` (the game's first-person view: the camera component, its fields and how Kerosene finds it), `research\weapons` (how a give lands, the carry limits and classes, and how Loadouts swap without drops; CATALOG.md: every weapon and unique variant; MODS.md: parts, finishes and how a part is fitted in game; DATA.md: stats, the game's builds, finish colours and slot names; NOTES.md: the stats block and recoil, from Gamen0ut's #242), `research\wardrobe` (outfit natives, what works and the leads), `research\paint` (vehicle paint and parts, N/A), `research\relationships` (ped attitudes and wanted tuning, untested), `research\visuals` (how the overlay draws
  and captures, what ESP is built on, what's next).
  0.10.1 adds `research\criminal` and `research\temperament` (Criminal Profile: the condition behind Irredeemable, and the
  score with its bands and setter), `research\relationship` (Jason and Lucia's relationship and its range),
  `research\wanted` (the 6th star's score cap) and, in `research\vehicles`, the Key Cloner and fuel.

## Signing (0.15.0)

Every program in the release zips is signed, except SDL's own:

| File | Signed by |
|---|---|
| `Kerosene.asi` | our signing workflow, on [kerosene-signing](https://github.com/0x000NULL/kerosene-signing) |
| `ViceHook.dll`, `xinput1_4.dll` | ViceHook's official release, already signed |
| `SDL3.dll` | nobody: SDL doesn't sign it. It's let through only if it's exactly the release named in `tools/get_sdl3.cmd` (SHA-256) |

No key is on this PC. The workflow builds one commit of this repo itself, signs the result in Azure and hands it back, the same way the
Kerosene Installer is signed. It takes a commit only if that's on `main`, or is the head of the branch `signing`.

- **Releasing**: nothing extra to run. `release_<version>.cmd` puts the release commit on the branch `signing`, waits for the signed files,
  makes the zips again with them, checks that nothing else in the zips changed, and only then pushes `main` and the tag. The branch is
  removed again. If signing fails, nothing is released and `main` on GitHub stays as it was: run the
  script again. If the source has to change first, it offers to take its commit and tag off your PC (your files stay as they are).
- **Trying the signed build first**: `release_<version>_signed_test.cmd` makes signed zips in `dist\` without a commit, a tag or a release.
  The source is public on the branch `signing` while it runs. The release then says whether it ships the very same program.
- **By hand**: `tools/get_signed.ps1 -Commit <40 characters> -Version <version>` fetches the signed files into `dist\signed`;
  `release.bat` with `KEROSENE_SIGNED=dist\signed` makes the zips from them instead of building. Without it the zips are for testing.
- **The check**: `tools/check_signed.ps1` looks at every program in the zips. Both publish scripts run it and refuse an unsigned one.

GitHub's `Kerosene.asi` and the one from your own `build.bat` are never the same byte for byte, even from the same source: the compiler
puts the folder's path into some internal names. Two GitHub builds of one commit are the same.

## Writing the changelog

The website (kerosene.gg/changelog) shows each release collapsed: the bold sentence it starts with, then one line per
bullet under **Added** (or Fixed / Changed when nothing was added), taken from each bullet's bold lead. So, in
`CHANGELOG.md`:

- Start the release with a **bold headline** sentence, then a short paragraph.
- One bullet per feature or fix, starting with a **bold lead** that makes sense on its own ("**Snow and Snow Day**",
  not "**Snow**"), at most 90 characters; the details follow it. Several bullets about the same feature become one.
- Sections are plain lines: `Added`, `Fixed`, `Changed`, `Removed`, `Known issues`, `Known limits`, `Not done`,
  `Research notes`, `Developer notes`. Developer and research notes are folded away and need no bold leads.
- To pick the summary lines yourself, put `<!-- highlights: One | Two | Three -->` in the release's intro.

`python tools/check_changelog.py` checks the newest release against these rules (`--all` for every release); the release
command runs it and stops on a problem.

## Writing the release notes

`dist\RELEASE-<version>.md` is what GitHub and Forgejo show as the release (the release script publishes it, and
`release_<version>_notes.cmd` replaces it on a published release). It's for players, not developers, so it's shorter
and plainer than the changelog. From 0.14.0 on, every release follows this structure (`dist\RELEASE-0.14.0.md` is the
example):

1. **One opening paragraph, no heading**: the two or three things players care about most, in plain words, and a
   bold phrase for the biggest fix or feature. Mention the pull request count when there are contributors.
2. **`## Highlights`**: the three or four biggest changes, each a `###` heading with one emoji (🚗 🔫 🎭 🛡️ ✨ 🎨 🧰),
   then its menu path in italics and its credit on one line (`*Vehicle > Drivetrain & Sound* · by [name](profile)
   ([#N](pull request))`), then 2 to 4 short bullets or a two-sentence paragraph. Mark EXP features in the heading.
3. **`## Also new`**: the smaller additions, one bullet each: **bold lead**, (*menu path*), one line, credit.
4. **`## Fixed`**: one bullet each, the **bold lead** saying what works now ("**Locations put you on the street, not
   the roof**"), not what was broken. Credit at the end.
5. **`## Changed`**: one bullet each, including the ViceHook version in the zips and what it brings players.
6. **`## Download`**: the table of launchers and zips, then three bullets (Updating, New install, Linux) and the
   SHA-256 line, as in 0.14.0.
7. **A rule (`---`) and the thank-you**: contributors by name in bold, anyone who helped test, and the link to
   CHANGELOG.md for every detail.
8. **The community line, last**: `🌐 **Website:** [kerosene.gg](https://kerosene.gg) · 💬 **Discord:**
   [discord.gg/sDN7XhsYy7](https://discord.gg/sDN7XhsYy7) · 🪶 **Fluxer:** [fluxer.gg/FzUNNmdM](https://fluxer.gg/FzUNNmdM)`.

Rules: write for players (what they can do now, where it is in the menu), not how it was built; one idea per bullet,
at most two lines; credit every contributor next to their change; no internal names (functions, files, commits); no
AI credits (the release script refuses notes that name one). Keep the Discord announcement to the same order: Added,
Fixed, Changed, the update line and the links.
