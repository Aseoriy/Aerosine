# Aerosine changelog

Aerosine is a fork of [Kerosene](https://github.com/ACDevkit/Kerosene) (MIT) by ACDevkit and the Kerosene contributors.
Aerosine has its own versions from 1.0.0-alpha; the entries from 0.15.6-alpha down are Kerosene's own, kept as they were
(Kerosene was called Vice VI up to 0.4.2-alpha; entries before 0.5.0 use the old names).

Versions follow MAJOR.MINOR.PATCH with a tag while in development (`-alpha`, `-beta`). The version lives in
`src/version.h`; bump it and add an entry here for every build you hand out.

## 1.3.0-alpha (2026-12-31)

**Kerosene 0.15.6: the game's own barber, tattoo, clothes and mod shop menus where you stand, guns that stay after a save,
nine more launchers, and ViceHook 0.39.0. Everything Aerosine adds is still there.**

### Added

- **Everything new in Kerosene 0.15.5 and 0.15.6** (their entries are below): Barber, Nails, Tattoo, Clothes and Mod Shop
  Anywhere, Remove Tattoos, Make It My Personal Vehicle, Pause Mission Timers, Match PC Clock, Faster Clock, Random
  Weather, Add All for one kind of clothing, and Show Startup Notification.
- **More launchers in `install.bat` and `update.bat`**: Coroq, Suspect, Leila, clancy-larp, Mandy, vcrr, Kestrel Next and
  ReVIve, and larp-more-better 0.9 installs again. Vodka Continued and Tequila are known by name.

### Changed

- **ViceHook 0.39.0 in both zips** (1.2.1 had 0.33.0).
- **Request My Car** stays beside Kerosene's new **Make It My Personal Vehicle**: the new row makes the car you drive the
  game's own personal vehicle, and Request My Car brings that one to you, or any other car on your list.

### Fixed

- **Content Filter, outfit covers** work together with Kerosene's new Passers-by's Clothes (Wardrobe > Anywhere Options).
  Both use the same function of the game. The covers wait until those clothes are in, so none you own get lost.
- **`install.bat`**: a launcher's `.exe` dragged onto it, or given as the path, works again on newer Windows 11 (build
  26300). It was taken for a folder there, and nothing was installed.
- **Addons' map markers** with ViceHook 0.39.0: one that's moved off its vehicle or person still belongs to its addon, and
  goes when the addon stops.

### Known limits

- Tested outside the game only: nothing of this version has been tried in game yet.
- **Nerr 7, SHADDER 12 and SHADDER Native** still don't work with Aerosine: their launchers only keep Kerosene, by its file
  name. `install.bat` says so and changes nothing there.
- Kerosene's online Workshop and its installer app aren't part of Aerosine.
- Save before you try the Anywhere menus.

## 1.2.1-alpha (2026-12-28)

**Hotfix: the Content Filter now works on cutscenes, and its outfit covers work next to ExtendedShops.**

### Fixed

- **Content Filter, cutscenes**: they weren't filtered in any version of Aerosine so far ("the game's anim scene setup
  wasn't found"). The search for the game's scene code now finds it. World > Scenes (skip, speed) uses the same
  search.
- **Content Filter, outfit covers**: they were off when another mod had hooked the same game function first, as
  ExtendedShops does. Both now work together.

### Known limits

- Checked against the game's files and with tests, not yet in a cutscene in game.

## 1.2.0-alpha (2026-12-28)

**Get Away Clean, a live page of what the police know, Auto-Forget, Profiles, Save Backups and a second hunt you can miss.**

### Added

- **Get Away Clean** (Player > Police, with a hotkey you can set): clears your stars, the search after them, your crime
  record, and what the police know about you and the other lead.
- **What the Police Know**: whether they know your outfit, appearance and vehicle, what they know about the other lead,
  whether an officer has a clear line to you, and how far you are from where they saw you last.
- **Auto-Forget** (EXP): change clothes, hat, glasses or hair, or get into another vehicle out of police sight, and they
  forget the old one. What you keep on, they still know.
- **Profiles** (Settings): keep every option under a name and switch between whole sets, up to 20.
- **Save Backups** (Settings): ViceHook's copies of your saves. Make one now, or put one back at the next start; the saves
  it replaces are kept. Needs ViceHook 0.32.0.
- **Start Peewees' Billboard Hunt** (EXP): Find Peewees Billboards, when you missed @Peewees' Snapmatic post.

### Changed

- **Missed Story Content**: a page in World for the two hunts, saying whether your save still waits for each.

### Known limits

- Started in game on Vodka Continued, but the new rows haven't each been tried there yet. The billboard hunt was found in
  the game's story files: save before you start it.
- **Save Backups on Vodka Continued**: ViceHook doesn't find its save folder by itself. Name the folder in
  `mods\ViceHook.ini`, as `folder=` under `[saves]`.
- The new texts are English only for now.

## 1.1.1-alpha (2026-12-27)

**Cops Forget works on LMB 0.9, with new rows for your appearance and for who you were with.**

### Added

- **Your Appearance in Cops Forget**: the police forget your hair, face, hat and glasses, and still know your clothes.
- **Who You Were With in Cops Forget**: the police forget the other lead, Jason or Lucia: their look and their vehicle.

### Fixed

- **Cops Forget and the outfit covers on LMB 0.9**: both said they need game build 1.0.2.1 although it is that build. LMB
  0.9 plays the game from its own, bigger `larp.exe`, and the size no longer has to match.
- **Your Outfit clears the clothes**: it cleared the hair, face, hat and glasses before, and Who You Are the clothes.

### Changed

- **Your Appearance replaces Who You Are**.
- **Cops Forget works during a heat too**: the icon under the minimap that goes with the row is hidden.

### Known limits

- Not played in game yet.

## 1.1.0-alpha (2026-12-25)

**Aerosine on Kerosene 0.15.0-alpha: your own songs on the car radio, a Handling Tuner, a better Police Siren, your own
license plate, a screenshot button and a police heat that clears again, with ViceHook 0.33.0.**

### Added

- **Kerosene 0.15.0**: everything in the Kerosene entry below, unless a line here says otherwise.
- **KERO Radio**: songs you put in `mods\Aerosine\radio` play as a station on the car radio.
- **Handling Tuner and Surface Grip**: Vehicle > Performance, kept for each model.
- **My License Plate, Take Screenshot and Remove Police Siren**.
- **Body Presets, Weight Tier, Clothes Only outfits and Always Shoeless**.
- **Never Hungry, Heal Bodyguards, Clean Up, Skip Cutscenes and Open Nearest Vault**.
- **More launchers in the installer**: DarlingLucia, VIctory Bogdy, Vodka Continued and Tequila.

### Fixed

- **Clear Heat, Clear Wanted Level and Clear Identification work again**.
- **Saved guns keep every attachment**, boosted planes slow down, and Everyone Ignores You holds when you shoot.

### Changed

- **ViceHook 0.33.0**: it also keeps the last 10 copies of your saves.
- **Grip moved into the Handling Tuner**: set it again there.

### Known limits

- Nerr 7 and SHADDER 12 don't work with Aerosine yet: their launchers only keep Kerosene, by its file name. The
  installer says so and changes nothing there.
- Aerosine.asi isn't signed, and there is no installer app: those are Kerosene's own.

## 1.0.2-alpha (2026-12-21)

**Aerosine on Kerosene 0.14.5-alpha: the game's own armour on any vehicle, names for saved outfits, a keyboard-only
menu, and fixes for controllers, Auto Repair and the Wardrobe, with ViceHook 0.29.2.**

### Added

- **Start 1010's Mural Hunt** (World, EXP): starts Find 1010's Murals when you missed the Snapmatic post.
- **Vehicle Armour** (Mod Shop, EXP): the game's bulletproof glass, tyres and body armour on any vehicle.
- **Rename saved outfits**: Wardrobe > Outfits > Rename an Outfit...
- **Keyboard-only menu**: `pad_input=0` in `settings.ini` leaves the controller to the game.

### Fixed

- **A controller press no longer counts twice**, and the d-pad no longer runs to the bottom of a list.
- **Auto Repair works with Indestructible on**, and keeps the car clean.
- **Wardrobe fixes**: mesh tops in saved outfits, armour pieces worn together, Facial Hair, and hair on a look.

### Changed

- **ViceHook 0.29.2**: a mod's own `version.dll` beside the game loads again.

## 1.0.1-alpha (2026-12-21)

**Aerosine on Kerosene 0.14.2-alpha: Korean and Italian, pictures of animals, weapons, items and props, clothes kept
after a load, every quick press caught and a Mod Shop that keeps the wheels on, with ViceHook 0.28.1.**

### Added

- **Kerosene 0.14.1 and 0.14.2**: everything in the two Kerosene entries below, Aerosine's own pages kept as they were.
- **Korean and Italian**: Settings > Language, with the rest of the menu filled in for every language.
- **Pictures of animals, weapons, items and props**, and the car you highlight in ScooterBros.

### Changed

- **ViceHook 0.28.1**: the release zips carry the ViceHook.dll this build needs.
- **Aerosine's name in the new texts**: Picture Previews, Add All to Wardrobe and Back to Stock say Aerosine.

## 1.0.0-alpha (2026-12-20)

**The first Aerosine release: Kerosene 0.14.0-alpha with Saltline's features, a Content Filter and its own updates.**

### Added

- **Police page**: Stealth, Clean Record and Cops Forget.
- **Request My Car**: brings the game's personal vehicle, or a car from your list (Add the Car I'm In, my_cars.ini).
- **Scenes page**, plus Blackout, Seat Belt, Never Dirty, Kill Player, To Objective, Forward 5 m and Copy My Position.
- **Content Filter page**: intimate cutscene modes and filters for suggestive scenes.
- **Clear Road (EXP)**: traffic ahead is held in its lane while you drive fast.
- **Play Time Export**: the game's TIME PLAYED stat written to Aerosine\playtime.json every 30 s, read only.

### Changed

- **Aerosine's own name, folder and version**: Aerosine.asi, the Aerosine folder, version 1.0.0-alpha.
- **Updates from Aerosine's releases**: the menu's update check and update.bat use github.com/Aseoriy/Aerosine.
- **Release zips named Aerosine**: Aerosine-<version>-larp.zip, -victory-darner.zip and -SHA256SUMS.txt.
- **Kerosene's licence and credit kept**: licenses\Kerosene-LICENSE.txt beside Aerosine's own.
- **install.bat moves a Kerosene.asi out**: in the same mods folder both would open on F4 and run twice.

## 0.15.6-alpha (2026-12-30)

**Mod Shop Anywhere opens on Tequila 1.0, and with a second Kerosene in the game, without the big FPS drop. The weather you pick stays on launchers
with a weather fix of their own, training locks no longer wear out your health and stamina, and searches find every Turkish letter.**

<!-- highlights: Mod Shop Anywhere opens on Tequila 1.0 (vulcan-raven, #646, #638), with a second Kerosene in the game (#637), and without the big FPS drop | The weather you pick no longer changes back (#644) | Training locks no longer wear out your health and stamina (#617) | KERO Radio should no longer crash the game with VISE (Ruslik31, #616) | Make It My Personal Vehicle no longer makes the car disappear (fraustiz, #419) | Searches find every Turkish i, and accented capitals (3150214587, #610) | install.bat no longer sets off a false virus alarm -->

Thanks to [IAmZT90](https://github.com/IAmZT90) for the report with a log and a video, and to [kellne](https://github.com/kellne), who saw the weather change back too. Thanks to [vulcan-raven](https://github.com/vulcan-raven) for
the Mod Shop Anywhere fix on Tequila 1.0 ([#646](https://github.com/ACDevkit/Kerosene/pull/646)), and to [jonaaa20](https://github.com/jonaaa20) and [tw1st31337](https://github.com/tw1st31337) for their reports with logs.
Thanks as well to [Ruslik31](https://github.com/Ruslik31) ([#616](https://github.com/ACDevkit/Kerosene/pull/616)), [3150214587](https://github.com/3150214587) ([#610](https://github.com/ACDevkit/Kerosene/pull/610)) and [fraustiz](https://github.com/fraustiz) ([#419](https://github.com/ACDevkit/Kerosene/pull/419)) for their fixes, and to [RadicalInquisitor](https://github.com/RadicalInquisitor) and
[bugycugy](https://github.com/bugycugy) for their reports.

What says **works in game** was checked there. Everything else passed the tests outside the game only.

### Fixed

- **Mod Shop Anywhere opens on Tequila 1.0** ([#638](https://github.com/ACDevkit/Kerosene/issues/638), [#646](https://github.com/ACDevkit/Kerosene/pull/646) by [vulcan-raven](https://github.com/vulcan-raven)): it said "doesn't work here", because it waited for the shop at a place in memory only
  Vodka Continued has. Now it asks the game where that is, so other launchers with the same trouble should open it too. The figures on the right follow the parts there as well.
  **Works in game** (Tequila 1.0.0 Classic, played by vulcan-raven; Tequila 0.8.1 and Vodka Continued).
- **No more "Kerosene was just reloaded" at every try** ([#637](https://github.com/ACDevkit/Kerosene/issues/637), reported by [tw1st31337](https://github.com/tw1st31337) on Coroq): with two copies of Kerosene in the game, the one that only waits kept the
  Anywhere menus of the other one shut for good. That was Mod Shop, Barber, Nails, Tattoo and Clothes Anywhere. **Works in game** (Vodka Continued, with a second copy put in on purpose).
- **Mod Shop Anywhere no longer drops your FPS to 3 to 10 while it opens**: 0.15.5 had the game build 20 times as much of the shop in each frame. Now the loading follows your
  frame rate. The shop takes about 2 seconds, with "Opening the mod shop..." on the screen at once. On the same PC the longest frame was 327 ms, and is 58 to 114 ms now.
  **Works in game** (Vodka Continued, Tequila 0.8.1).
- **Barber, Nails, Tattoo and Clothes Anywhere load at your frame rate too**, and all five say so when you press the row again while the menu is still opening.
- **The weather you pick no longer changes back** ([#644](https://github.com/ACDevkit/Kerosene/issues/644)): many launchers let go of a weather they take for one a script left behind, 15 seconds after a mission,
  30 seconds after a save, or else after 2 minutes. A weather from Time & Weather looked just like that. Now their count starts anew every few seconds,
  for a weather you pick, Snow and Random Weather, with and without Keep This Weather. Coroq, Vodka, Vodka Continued, Tequila, LARP More Better, SHADDER
  and Nerr have such a fix. **Works in game** (Vodka Continued: the fog stayed after the game saved).
- **Keep This Weather puts a changed weather back at once** ([#644](https://github.com/ACDevkit/Kerosene/issues/644)): it took up to half a second, and the other weather flashed up.
- **Training locks no longer wear out your health and stamina** ([#617](https://github.com/ACDevkit/Kerosene/issues/617), found by [RadicalInquisitor](https://github.com/RadicalInquisitor)): each time the game took a locked Strength or Cardio level and the lock
  put it back, the health or stamina under the maximum stayed 10 lower for good, down to blurred sight and staggering. Now both numbers move together, as the game does it. Changing
  a level by hand and Max Out Training left the same gap, and don't any more. **Works in game** (Vodka Continued, levels changed by hand; a lock at work only in the simulator).
- **KERO Radio should no longer crash the game with VISE** ([#614](https://github.com/ACDevkit/Kerosene/issues/614), [#616](https://github.com/ACDevkit/Kerosene/pull/616) by [Ruslik31](https://github.com/Ruslik31)): VISE refuses the station's picture, and Kerosene added the station anew every
  10 seconds. Each time it took the place of one more of the game's own stations. Now it's added once and stays, without its picture. The same for stations of addons.
  Not tried with VISE yet; without VISE, KERO Radio **works in game** as before.
- **Make It My Personal Vehicle no longer makes the car disappear** ([#419](https://github.com/ACDevkit/Kerosene/pull/419) by [fraustiz](https://github.com/fraustiz)): when the game was slow to follow the new car, Kerosene called a second function
  of the game, and the car was gone until a save was loaded. Now it only waits, and says what went wrong if it did. **Works in game** (Vodka Continued; the game followed at once there, so the wait itself is only tested outside it).
- **Searches find every Turkish i, and accented capitals** ([#542](https://github.com/ACDevkit/Kerosene/issues/542), reported by [bugycugy](https://github.com/bugycugy); [#610](https://github.com/ACDevkit/Kerosene/pull/610) by [3150214587](https://github.com/3150214587)): İ, I, ı and i are the same letter to Search All,
  and É finds é. That goes for the menu's rows, and for vehicles, people, weapons, items, clothes, animations, the Workshop and the search boxes in their pages too. **Works in game** (Search All, in English, with Turkish letters typed).
- **`install.bat` no longer sets off a false virus alarm**: an antivirus took it for a hidden script, only because of how many of its variables had names in
  capitals. They have other names now, and it does just what it did before. On December 30, VirusTotal found nothing in `install.bat` or `update.bat` (0 of 62).

### Changed

- **ViceHook 0.38.1 in both zips** (0.15.5 had 0.38.0), with [one crash fix](https://github.com/0x000NULL/vicehook/releases/tag/v0.38.1): the game could close when you loaded a save after something a mod
  tried to spawn had failed. `install.bat` and `update.bat` put it in for you.

### Known limits

- **Barber, Nails and Tattoo Anywhere can still hitch once as they open**: 0.07 to 0.1 seconds on Vodka Continued, up to 0.3 seconds with the barber on Tequila.
- **Tire Sidewall is still missing in Every Part in the Game**, the other half of [#638](https://github.com/ACDevkit/Kerosene/issues/638).
- **Mod Shop Anywhere without any message** ([#637](https://github.com/ACDevkit/Kerosene/issues/637), [kellne](https://github.com/kellne)): no cause found yet. A ViceHook.log from it would help.
- **A save that already lost health or stamina to a training lock isn't repaired by itself** ([#617](https://github.com/ACDevkit/Kerosene/issues/617)): Kerosene can't tell it from a character who is just worn out.
- **With VISE a radio station stays on the wheel, silent, once it's off**, until the game is restarted, and each Insert reload takes the place of one more of the game's stations.
- **Places on the map are found by their English names only**, in every language.
- **A mission can still change a weather you picked** while Keep This Weather is off. Switch it on to keep yours.

### Developer notes

- **Short-term heap** (`src/script_heap.h`, [#646](https://github.com/ACDevkit/Kerosene/pull/646)): the controller is settled once it is outside the 2 MiB from `game+0xABCE178`. `tests/script_heap_test.cpp` has addresses from real logs.
- **Two copies** (`npcClothes::aside`, `back`, called by `instance::waitForTurn`): the copy that waits gives the named event away, and takes it again when the game is its own.
  `tests/unload_test.cpp`. ViceHook.log now has the full paths of both copies.
- **Load pace** (`src/load_pace.h`, `src/here_loading.cpp`): the points the shop scripts may use in a frame go up while three frames together stay within a tenth (or 3 ms) of the usual
  frame, and down otherwise. ViceHook.log has a line for each opening (`loaded in ...`). `tests/load_pace_test.cpp` runs it on a model made from frames measured in game.
- **The flow manager is remembered** for a story session (`vccEnlist`): finding it read the whole script heap at each opening, some 40 ms in one frame.
- **Weather hold** (`src/weather_hold.h`, `holdTick` in `weather.cpp`, #644): the game's frozen flag flips for 0.1 s every 4 s while the forced weather is Kerosene's. Not while the
  activity flag is set (the launchers don't count then), and not while an addon has the flag. ViceHook.log says `weather: holding ...`, and `was taken away` with
  what the game has instead. `tests/weather_hold_test.cpp` runs it against a model of the launchers' fix.
- **Training rewards** (`src/training_rewards.h`, #617): the game's own reward (Shared `3DCECF`) keeps the difference between attribute 30 or 31 and 0 or 1; so does `syncRewards` now,
  for the character and for the ped you play. `tests/training_rewards_test.cpp`, and the simulator's training session.
- **Stations with VISE** (`undo.cpp`, `vhx::viseBridge`, #614, #616): VISE is known by an export of its own ViceHook.dll. A station Kerosene plays isn't removed there; it goes silent,
  and is used again under the same name. `tests/undo_test.cpp` has a model of it.
- **Personal vehicle** (#419): `0x3A1A82` isn't called any more, only `0x3B079C`. The wait ends after 20 answers or 30 seconds.
- **Search text** (`src/search_text.h`, #610): `searchtext::fold` is for both sides of a search only. Model names, keys and paths stay on `util::lower`.

### Pull requests in this release

- [#646](https://github.com/ACDevkit/Kerosene/pull/646), [vulcan-raven](https://github.com/vulcan-raven), "Mod Shop Anywhere: ask the game where its short-term heap is (#638)". Thank you!
- [#616](https://github.com/ACDevkit/Kerosene/pull/616), [Ruslik31](https://github.com/Ruslik31), "Prevent repeated KERO Radio registration after VISE rejects a station icon". Thank you!
- [#610](https://github.com/ACDevkit/Kerosene/pull/610), [3150214587](https://github.com/3150214587), "Fix Search All matching for Turkish dotted and dotless I". Thank you!
- [#419](https://github.com/ACDevkit/Kerosene/pull/419), [fraustiz](https://github.com/fraustiz), the last commit, "Personal Vehicle: only wait for the tracking, never finish it". Thank you!

## 0.15.5-alpha (2026-12-30)

**The game's own barber, nail salon, tattoo parlour, clothes shop and mod shop open right where you stand, guns Kerosene gives you stay after a
save, and LARP More Better 0.9, Vodka Continued and Tequila work. New launchers: Coroq, Suspect, Leila, SHADDER Native, clancy-larp, Mandy and more.**

<!-- highlights: Barber, Nails, Tattoo, Clothes and Mod Shop Anywhere: the game's own shop menus where you stand (D-E-N-U, #446) | Guns Kerosene gives you are still yours after a save, with their parts (#432) | Playing a mission in someone else's look no longer keeps its checkpoints from being made, a likely cause of the emptied inventory (#454) | Make It My Personal Vehicle (fraustiz, #419) | Pause Mission Timers, Match PC Clock, Faster Clock and Random Weather (maqrashi, #536, #523) | Outfits remember a hood up, tucked in and rolled up (#546), and Add All works for one kind of clothing (maqrashi, #495) | Saved Vehicles come back with every part (maqrashi, #490) | LARP More Better 0.9 installs and updates again, on Windows and Linux (#570) | An old ViceHook loader that can stop LARP More Better 0.9 at the start is taken out (#594) | The right hotkeys on LARP More Better 0.9: First Person is on End | Vodka Continued confirmed in game, and it installs on Linux too, as does Tequila | Tequila confirmed in game, its normal and its native version: Kerosene goes in the right folder for its native version too, and has hotkeys Tequila doesn't use | Nine more launchers in install.bat and update.bat: Coroq (#475), Suspect, Leila, SHADDER Native, clancy-larp (#568, #588), Mandy, vcrr, Kestrel Next and ReVIve | The menu's arrow keys no longer open the phone in Tequila's native version (#574, #576), nor in other native versions (#624) | update.bat looks again with the newest installer when it finds nothing | ViceHook 0.38.0, and less work each frame, which may help with stutters (#549, #585, #438) | Mod Shop: tires go on as whole sets, and the wheels are repaired after a change, so they no longer keep scraping the road (#363) | The freeze about 10 seconds after the start with VI Emotes installed (#564) | The crash after about a thousand different pieces of clothing in one session, and the one on a 65th piece on one person (Infiexe, #551) | Two possible crashes, and vehicles that can't hold parts (maqrashi, sadlynotbased, #486, #444, #492) -->

LARP More Better 0.9 moved `larp.exe` out of its `bin` folder, and Kerosene's installers only looked there. Thanks to
[w3239258069](https://github.com/w3239258069), [H8DCarnifeX](https://github.com/H8DCarnifeX), who found that out, and [Lydrel](https://github.com/Lydrel) for their reports,
and to [D-E-N-U](https://github.com/D-E-N-U), [maqrashi](https://github.com/maqrashi), [A6uh](https://github.com/A6uh), [akarakalp](https://github.com/akarakalp), [fraustiz](https://github.com/fraustiz), [sadlynotbased](https://github.com/sadlynotbased), [UnexpectedRobot](https://github.com/UnexpectedRobot),
[molotovah](https://github.com/molotovah), [Infiexe](https://github.com/Infiexe), [DineshSolanki](https://github.com/DineshSolanki), [Paradox101](https://github.com/Paradox101), [timorjay](https://github.com/timorjay) and the translators for their work ([docs/CREDITS.md](docs/CREDITS.md)).

What says **works in game** was checked there. Everything else passed the tests outside the game only.

### Added

- **Barber, Nails, Tattoo, Clothes and Mod Shop Anywhere** (EXP, D-E-N-U's #446): the game's own shop menus right where you stand, free of charge,
  as Jason or Lucia (Nails: Lucia only). Wardrobe > Anywhere, and Vehicle > Mod Shop Anywhere for the car you sit in. An earlier version could leave Lucia without a head or body
  after a second tattoo; its cause is taken out. Should it ever happen all the same, Kerosene puts the look right within about a second, and
  the game's saves wait until then. Your clothes come back on after Tattoo Anywhere. Tattoos, the barber, clothes and the mod shop **work in game**
  (Vodka Continued). Nails isn't checked in game yet.
- **Tattoos come off again**: on a tattoo you wear, Tattoo Anywhere shows Remove (Y or Triangle on a controller), and Wardrobe > Remove Tattoos lists
  the ones on you by name and place, with Remove All Tattoos. They stay yours. Apply puts any tattoo you own back on, Signature ones too, and what
  can't be worn with it comes off and stays yours, also after Add All to Wardrobe marked every tattoo as worn (#471). Putting owned ones back on **works in game**.
- **Anywhere Options** (Wardrobe, #446): Room for More Clothes gives the game room for 30,000 pieces instead of 5,700, and Passers-by's Clothes adds
  what only passers-by wear. Both are off at first and work from the next start of the game.
- **Make It My Personal Vehicle** (EXP, Vehicle, fraustiz's #419; #279, #450, #582): the car, truck or motorcycle you're driving becomes Jason's or Lucia's own,
  registered by the game itself. If they have one already, you're asked first. **Works in game**, also after a load.
- **Pause Mission Timers** (EXP, Mission, maqrashi's #536; #466, #387): the countdowns of missions, races and challenges stand still while it's on.
  It goes off by itself when the game says the mission is over, after 10 minutes where the game doesn't say there is one (story missions so far),
  and after 30 minutes in any case. Not checked in game yet.
- **Match PC Clock, Faster Clock and Random Weather** (EXP, World > Time & Weather, maqrashi's #523; #569): the game's time follows your PC's, or runs up to
  20 game minutes a second. Random Weather brings another everyday weather every few minutes (New Weather Every: 1 to 30). Missions, sleeping and
  scenes that set the time go first. Match PC Clock, Faster Clock and Freeze Clock work **in game**; Random Weather isn't checked yet.
- **Add All for one kind of clothing** (maqrashi's #495; #250): open a kind of clothing and choose Add All Here to My Wardrobe. Add All to Wardrobe has a page of its
  own with Yes, Stop, and how many pieces you own.
- **Show Startup Notification** (Settings > Appearance, timorjay's #577; #573): off hides the ready message. Warnings still show.
- **0.15.0's texts in Chinese, Korean and Turkish**: 125 Chinese menu texts (ReSerendipity's #561) and the names of 3,637 people and places
  (juzi730's #602), 1,051 Korean texts (reikys's #540) and 1,023 Turkish ones (bugycugy's #541).
  What 0.15.5 adds still shows in English.
- **Nine more launchers in `install.bat` and `update.bat`**, from either zip (SHADDER Native: the larp one). Kerosene's hotkeys keep clear of each one's own.
  Coroq 1.6.1, both Suspect engines, Leila 2.4.1 and SHADDER Native are checked in game. The others aren't yet:
  - **Coroq** (1.6.1, #475), menu on F7. Kerosene goes in a folder of its own and is switched on in Coroq's settings; ViceHook starts it, with no extra file.
  - **Suspect** (3.2.0), menu on F6 with Suspect Native and F4 with Suspect Classic. One copy works for both, and Suspect's updates leave it alone.
    F11 and End are Suspect Classic's own (screenshots, and keyboard and mouse off), so Noclip is Home and First Person F12 there (found by molotovah, #625).
    Those two keys aren't checked in game yet.
  - **Leila** (2.4.1), menu on F3.
  - **SHADDER Native** (2026-12-29), menu on F4, known by its own name in Settings > Hotkeys. It replaces the Kerosene 0.15.0 that comes with it.
  - **clancy-larp** (#568, #588), **vcrr**, **Kestrel Next** and **ReVIve**, menu on F4 (F6 in clancy-larp's native version), and **Mandy**, menu on F2.
- **Launchers we don't know by name**: give `install.bat` from the larp zip the launcher's folder. It checks that the program can load Kerosene and installs
  it, or says why not and changes nothing.
- **VIctory Bogdy V3.2 Deluxe**: Ghost Observer is on Pause there, away from its screenshot on End. Not checked in game.

### Fixed

- **Guns Kerosene gives you are still yours after a save, with their parts** (#432): a gun for Jason or Lucia goes into their own weapon locker and is
  taken out of it. esurfing-BYG found that way and tried it in game. One you own but aren't carrying comes out with its parts instead of a second plain
  one. Give Weapons, Variants, Customize Weapons and every loadout do this. Every gun you give yourself stays in your locker. A pistol
  with parts was still there after a save and a load **in game**.
- **A gun in your weapon locker could be deleted when a give failed**: Kerosene could take a gun you had put away for a leftover and remove it,
  parts and all. Found while working on #432.
- **Customize Weapons said Not Yours Yet about a gun you hold** (DineshSolanki's #575): the search went through your whole wardrobe first and gave up
  before it came to your guns.
- **Guns, items, cash and BuckMe gone in a mission with a look on** (#454), mostly after a checkpoint retry: with a look from Wear Their Look on, a mission's checkpoints weren't
  made, so a retry went back to an older one. They're made now, and you can still play missions as whoever you like: a look stays on, and you can change it during one.
  If your things ever read as gone all at once, Kerosene tells you to load your last save, gives nothing into the empty inventory,
  and has the autosave wait up to 10 minutes. A mission in a look works **in game**, with the same guns and cash. That this is what happened in the report isn't confirmed.
- **Body Shape and Stand Straight When Taller stay after a load** (#415, #452, from akarakalp's #421): what you set is written again by itself after a load, a
  character switch or a change of clothes. Both stay after a save and a load **in game**.
- **Hair flickering while you move, with Body Shape's size above 100%**: Stand Straight When Taller gave the hair and clothes the last frame's height and the body
  this one's, up to 3 mm apart in every frame while moving. They get the same now. Neck Muscle, which the game keeps setting back, is left to the game sooner, and new
  hair or make-up doesn't have the whole body written again. **Works in game**.
- **Revert to Yourself brings back tattoos, make-up, nails and skin detail**: it only put back clothes, hair, head and body, and called that "exactly as they were". They go
  back on as a saved outfit puts them on, and the look's own come off. A tattoo you removed while in the look stays off. **Works in game**.
- **The wrong hair colour after Revert to Yourself**, and after an outfit without a hair colour: the colour was taken off after the character was built, so it stayed
  in the hair. Jason and Lucia are built once more without it now. Not checked in game yet.
- **Outfits forgot how clothes are worn** (#546): a hood up, a cap backwards, tucked in and rolled up come back with an outfit. Jason's and Lucia's
  outfits need saving once more for it. A hood up **works in game**; the others aren't checked there yet.
  Picking glasses or a hat no longer untucks your shirt.
- **Make-up, nails and brows of the last outfit stayed on**: an outfit saved without them now takes them off, and the same goes for lashes and hair
  colour. After a switch Lucia could wear her own brows and the make-up's brows at once. **Works in game**.
- **A hoodie, shoes or nails of the last outfit sometimes stayed on**: Kerosene took clothes off one by one, and the game then builds the whole look
  again for each of them at the same time: the last one to finish brought the others back. They come off together now. **Works in game**.
- **Saved Vehicles came back with a part missing** (maqrashi's #490): a part that came off could take another one along, and nobody looked again. Tire
  sets and other setups still come off as a whole, and the message counts what is really on. **Works in game**.
- **Putting on one tattoo marked all the others as not worn**: in the Wardrobe, only those that can't be worn together with the new one go now. One you took
  off stays off after a save, a repair and Put Clothes Back. Not checked in game yet.
- **Children always keep their clothes** (maqrashi's #494): no option, outfit, look, hotkey or addon changes the clothes or body of a child, or of
  anyone whose age the game's data doesn't tell. Not checked in game yet.
- **Add All could lose clothes** (#495): the game has room for 5,700 owned pieces, Jason's and Lucia's together, and drops the rest without a word. Everything
  for both comes to about 5,900. Add All stops before that now.
- **Cash & Bank locked after ViceHook reloaded its mods with WardrobeStudio installed** (Paradox101's #579): Kerosene reads the item list itself, so another mod's hook doesn't
  matter. Body Shape no longer goes N/A the same way next to Heavy Weight. Not checked in game yet.
- **The B that closes the menu reached the game** (A6uh's #533) when B is also part of a pad combo.
- **Pad combos in native versions** (A6uh's #548; #566, #574, #576): in Tequila's native version and others like it, the menu's buttons and your pad combos
  are kept from the game too. A controller in Tequila worked before this change; with it, it isn't checked in game yet.
- **A hotkey on Delete ran while Spooner Mode deleted something**: Delete only deletes in Spooner Mode now. The launchers new in 0.15.5 have none of Kerosene's keys on
  Page Up or Page Down either, which Spooner Mode uses too (molotovah's #625). Not checked in game yet.
- **One pad button as a hotkey**: picking a single button, such as X, now says what you lose in the game and asks you to press it again. One you set
  before is mentioned once and stays.
- **Auto Drive waiting behind stopped cars, or driving into them** (akarakalp's #420; #351, #572): Aggressive and Fast slow down late for a car ahead and go past
  it, and brake for people. Behind one that stands Aggressive waits about a second and Fast two, then they go round it.
  Aggressive **works in game**; Fast isn't checked there yet.
- **Auto Drive taking turns too wide, missing them and driving over the pavement** (with chendaleiQ's #181): it looks along the GPS route and slows down
  in time for each bend (**works in game**). When it leaves the route it goes slowly until it's back, instead of a lap round the block. Aggressive no longer
  leaves the road to avoid something, with what D-E-N-U found out in game about the driver's settings (#229). After a crash it backs out sooner and goes on slowly for a moment. What it does after a crash isn't checked in game yet.
- **LARP More Better 0.9 installs and updates again** (#570): `install.bat`, `update.bat` and the Linux scripts find it, also before its
  Native Setup has run or with a `larp.exe` copied into `bin`. **Works in game** (0.9.1).
- **An old loader that can stop LARP More Better 0.9 at the start is taken out** (#594): with ViceHook's `xinput1_4.dll` beside `larp.exe`
  the start can end in "misdirected extra detour" and 0x80004005. `install.bat` moves it to `Kerosene-backup`. Not confirmed yet by the
  person who reported it.
- **The right hotkeys on LARP More Better 0.9**: Kerosene took it for plain larp, so First Person was on F12, next to its own Ctrl+F12. It's
  on End now, as on 0.8, unless you picked a key yourself.
- **`update.bat` looks again before it says it can't find Kerosene**: when nothing is found, the newest release's installer looks too. That
  helps when an emulator moves its files after a Kerosene release. `update.sh` does the same.
- **Tequila** (0.8.1). **Works in game**, in its normal and its native version (Windows):
  - its native version runs from the `native` folder. Dragging that folder, or the `tequila.exe` in it, onto `install.bat` put Kerosene
    there, where the normal version never looks. It goes beside the main `tequila.exe` now, which both versions read. A copy that ended up in
    `native` is moved to `Kerosene-backup`, and its settings come along, unless there are some beside the main `tequila.exe` already.
  - Kerosene's hotkeys no longer share keys with Tequila's own menu, DLSS 5 switch, alerts and screenshots: the menu stays on F4 and Ghost
    Observer on F2, Clean Recording is Scroll Lock, Noclip Home, First Person End and Spooner Mode Pause.
  - the folder its launcher plays from is found, wherever it is.
- **The menu's arrow keys also opening the phone in Tequila's native version** (#574, #576, from UnexpectedRobot's #558): that version shows
  the game every key press its window hears of, and Kerosene only hid the keys being held. With the menu open its own keys are now kept from
  the window too, as are the key you pick for a hotkey and Keep From Game's; WASD still walks and drives. The same goes for other launchers that run
  the game's own program with ViceHook, such as Vodka Continued 1.1.4's native version (#624, still to be confirmed there). **Works in game** (Tequila 0.8.1). A controller worked in its native version too, before the change to
  pad combos above.
- **The crash after about a thousand different pieces of clothing** (from Infiexe's #551): the game keeps every piece Kerosene asks for loaded
  until Kerosene lets go of it, which it never did, and it has room for 1,300. Pieces are let go 20 seconds after they were last needed; what
  someone wears stays on. Whole looks (Wear Their Look, Character Looks) are let go when room gets tight and nobody wears them. If the game is
  still nearly full, Kerosene loads nothing new and says so. Infiexe's fix works in their game. In ours, changing
  clothes works as before (Tequila 0.8.1); that many pieces in one session is tested outside the game only.
- **The crash when a 65th piece of clothing goes on one person** (from Infiexe's #551): the game holds 64 at once, body and head included (Jason and
  Lucia have about 30 of their own). Kerosene puts no more on and says so; nothing you wear comes off for it. At 64 a piece still takes
  another's place, and a saved outfit still goes on whole over another one. Below 64 nothing changes. Infiexe hit the crash in game twice.
  Changing clothes works in our game (Tequila 0.8.1); the limit itself is tested outside the game only.
- **Put Clothes Back leaving some of an NPC's clothes off** (from Infiexe's #551): a piece that had just come off could be gone from memory
  before it went back on. Kerosene holds it until it's on, wherever it puts clothes on.
- **GIMZZY's V6 build is found by itself**: its new setup puts it in a folder of its own, and `install.bat` reads where.
- **Dragging Vodka's, Vodka Continued's or Tequila's launcher onto `update.bat`** works, as it did with `install.bat`.
- **Vodka Continued and Tequila install on Linux**: `install.sh` and `update.sh` only knew `vodka.exe`, so they didn't find them.
- **Less work each frame** (#549, #585, #438), after reports of stutters. In a car with the menu open, or with Drivetrain & Sound on, one
  check of the car took about 3 ms of every frame, and the NPC Inspector looked at everyone around you once a second, also with the menu
  closed. Measured in game before the change (Vodka Continued). That it ends the stutters you reported isn't confirmed.
- **Tires that vanish or scrape the road** (#363): after a change in Mod Shop > Wheels & Tires, some tires were invisible, and the wheels could
  go on scraping and making sparks, even after Back to Stock. The wheels are now repaired once the new parts are on, and by Back to Stock and
  Fix Tires. **Works in game** (Vodka Continued, a Comet S2).
- **Sets of tires, Race Prep and Pro Builds go on and come off whole** (#363, maqrashi's #488): the menu shows which one is on, the next one
  replaces it, Remove takes it off, and Back to Stock puts back every part it changed. Random Look no longer puts two parts in one slot.
- **The freeze with VI Emotes** (#564): about 10 seconds after the start, Kerosene and VI Emotes could end up calling each other without end, and
  the game froze and closed. Kerosene now hooks the keyboard and pad once and leaves the other mod's hook alone. Reproduced and fixed in a
  test outside the game. The menu, keyboard and driving **work in game** with the change; with VI Emotes itself it isn't confirmed yet.
- **A possible crash with Drivetrain & Sound** (#486, maqrashi): when you left the car, switched it off or reloaded Kerosene, a game thread
  still inside one of its sound hooks could run into memory that was already freed. That memory is now freed a moment later. Driving, getting
  out and back in **works in game** with it on.
- **Vehicles that can't hold parts** (#492, maqrashi): the Mod Shop, Vehicle Armour, Paint, Nitrous, Remove Tracker and presets no longer make
  a game call that fails on them, and the Mod Shop, Paint and Nitrous say once that the game didn't take the part. With a ViceHook older than 0.14.0 that call froze the game.
- **Saved Character Looks** (#444, sadlynotbased): reading the saved list used memory that was already freed, which could crash or lose a look.
  **Works in game**: starred looks are still there after a restart.
- **Stray copies in LARP More Better are cleaned up**: a `ViceHook.dll` or `Kerosene.asi` in its main folder or in `bin` goes to `Kerosene-backup`.

### Changed

- **Wheels & Tires shows only what works by itself** (#363, #146): "Wheels" ("Wheel 38"), Tire Removal and a tire's own model and sizes are gone, as each one
  alone takes the wheels or tires off or doesn't fit. Tread and sidewall only show where the game has some for that vehicle. Every Part in the Game leaves out tires for other kinds of vehicles.
- **The description box fits its text**: a short description gets a small box, and a row without one gets none. With a theme that has a picture behind
  the menu it keeps one height, so the picture stays still.
- **ViceHook 0.38.0** in both zips (0.15.0 had 0.33.0). Every call Kerosene makes to the game takes less time in it: ViceHook measured
  that outside the game only. Some of you saw stutters with 0.15.0 (#549, #585), and this may help; it isn't confirmed. When a call to the
  game crashes, `ViceHook.log` now names the mod that made it. **Works in game** (Vodka Continued).
- **The Linux scripts know LARP More Better by name**, 0.8 and 0.9, and leave the loader out, as `install.bat` does.
- **Vodka Continued checked against 1.1.3 and 1.1.4**: it loads mods the way Vodka does, and `install.bat` and `update.bat` work with its real files, also
  when it's unpacked over a Vodka folder. **Works in game** (Windows). The menu opens in 1.1.4's native version too, which Kerosene now knows as Vodka
  Continued: it runs the game in a `larp.exe`, and was taken for larp.
- **`install.bat` says what stops when it replaces VISE's loader**: VISE's mods, and Quit Game in the pause menu.

### Known limits

- **Save your game before you try the Anywhere menus or Make It My Personal Vehicle**: both are new and use the game's own shop and garage scripts.
- **Clothes Anywhere gives for good**: what you put on, what you already wear, and one piece for each empty shelf.
- **Keep Room for More Clothes and Passers-by's Clothes on once you use them**: a game started without them, or without Kerosene, drops those
  clothes, and your next save is without them.
- **Don't save from the pause menu while Tattoo Anywhere is open**: you're undressed then, and the save can keep that until the next one. The
  same can happen if the game switches you to the other character while it's open. Your clothes stay yours.
- **Wear Their Look in missions**: when the game dresses Jason or Lucia itself (a cutscene, a retry), the look is gone for a few seconds. If a mission keeps
  doing that, the look pauses after five times in a minute: Wear Again puts it back on.
- **Guns a save keeps**: guns and melee weapons, for Jason and Lucia as themselves. Throwables, tools, weapons lent by an addon, and missions with an
  inventory of their own are as before. A gun an older Kerosene gave you isn't kept: drop it and give it again.
- **A few grown-ups can't have their clothes changed**, because the game's data doesn't tell their age: some story characters, the shop
  mannequins, and ped models added by mods.
- **Pause Mission Timers** makes everything else a mission times wait too. If a mission doesn't go on, switch it off.
- **Match PC Clock** makes a game day last 24 hours, so what waits for the next day in the game waits that long.
- **Auto Drive** can still hit something when there's no room, above all at high speed. It slows down for bends only on the way to a waypoint: saved
  locations, places and Cruise Around have no GPS route to look along, and Off-Road drives straight at it.
- **Remove Tattoos** (the Wardrobe's page) can't be used during missions and activities, and lists tattoos only. Restore Character and saved outfits bring back the tattoos that were on
  when they were saved.
- **Outfits with more pieces than fit**: at most 64 go on one person, so some accessories stay off, and Kerosene says how many.
- **With VISE instead of ViceHook** the menu's arrow keys can still reach the game in launchers that run the game's own program, such as
  Anachronic: VISE hears its keys from the same window messages, so keeping them would take them from the menu too.
- **Vodka Continued 1.1.3's native renderer** doesn't load mods. Update to 1.1.4, where it does, or use the normal (Legacy) one.
- **Quit Game in Vodka Continued's pause menu** needs VISE, which uses the same `xinput1_4.dll` as Kerosene. Only one of them can be there.
- **Kerosene copied by hand into LARP More Better 0.9**: `update.bat` from 0.15.0 or older says "Couldn't find Kerosene on this PC" there. Run
  `install.bat` from this zip once. After that, `update.bat` works.
- **The Kerosene Installer app** needs version 2.0.0 or newer for LARP More Better 0.9 and for the launchers new in 0.15.5.
- **"Mod Kerosene did not load (Windows error 126)"** in LARP More Better's log is harmless: ViceHook loads Kerosene right after.

### Developer notes

- **Anywhere menus** (`src/here_*.cpp`, `modshop_*`, `npcclothes*`, `barber/`, `nails/`, #446): two-step tattoo purchases lost the copy of the look the second step needs;
  `here_looks.cpp` keeps those copies. Added to the pull request: hooks go in only on build 1.0.2.1 and where the code looks as expected, those in
  `nhook.cpp` come out without touching another mod's, `look_guard.h` and `shopTick` in `failsafe.cpp` as the safety net, menus that end with a mission, a load or a lead switch, prices put back one by
  one, and the bigger pool and the passers-by's pieces as options (`clothing_options.h`).
- **Tattoos** (`src/tattoos.h`, `src/tattoo_rules.h`, `src/here_tattoo_remove.cpp`, #446): a tile's state is the inventory record's worn mark alone, so a marked tattoo that isn't on
  the body took no press. Remove and replace take the tattoo off the body and clear that mark; the record is never deleted. The page takes
  no press on an owned tattoo that isn't worn, so Kerosene watches Apply itself there. What a purchase replaces (native 0xE7622B4886266059) is answered with
  nothing: the game deleted the old tattoo and dressed the player anew, with trousers. Two tattoos the game never wears together are told from its table, the slot
  an item counts as (D4A5BD74), or by seeing it happen once. The prompt's text is the game's own (0x69E7F78F); `kit_hook.cpp` goes in over ViceHook's hook on the text lookup.
- **64 pieces** (`src/look_room.h`, #551): whole looks are counted before the game builds them. `build.bat lab` has Settings > Diagnostics > Test: 64 Pieces, which checks it in game.
- **The weapon locker** (`src/gun_locker.h`, `src/weapons.cpp`, #432): a record booked in slot 7A78C04D stays; the game's own give uses 1D2757A5, on the body only.
  Native 0xFC28595CA0088AF6 takes one record out by its GUID.
- **Checkpoints** (`src/failsafe.cpp`, #454): `_QUEUE_SAVEGAME_OPERATION` 0 and 1 are snapshots in memory, which `holdGameSaves` holds together with the
  autosave. Going back to one empties every inventory first. In a mission only the autosave waits now, except while you're a model (Become Them). See `research/wardrobe/NOTES.md`.
- **Body Shape** (`src/body_hold.h`, #421): the game's setter does nothing until its store is ready, and Kerosene counted those tries as the game fighting back.
- **Hair with Body Shape** (`src/hair_lift.h`, `src/body_hold.h`): the game copies a frame for the hair before it poses the body from it. The body is posed with the lift
  those copies were given, and the one worked out from its pose is the next pass's. Lab builds log what could move the hair every 5 s ("hair [lab]").
- **Revert** (`detailsBack` in `src/wearlook.cpp`): the outfits' 1:1 pass (`wardrobe::wearExactly`) for everything `diffBefore` calls "other". A hair colour shows only in a
  whole build, which `buildColour` left out for the leads after that pass.
- **Wearing style** (`metaped::styleOf`, #546): it's the second four bytes of a piece's key. Jason's and Lucia's own pieces have no key, only item and style at
  the start of the game's record: read there, kept in their outfits, and handed to the game's build (`metaped::dress`). `wardrobe::restyle` does the rest by hand.
- **Face pieces** (`metaped::facePiece`): `exactly` left every body part and every kind of piece it has no name for on. With `face` set (saved outfits only)
  nails, make-up, brows, lashes, hair colours and pieces of an unknown kind the outfit doesn't have come off, but only with the outfit's own head and body on.
- **Children** (`mayChange` in `src/metaped.cpp`, #494): asked in the lowest functions that change a ped, so menus, hotkeys, loops, undo and addons all go through it.
  Undress Everyone Around from the pull request isn't in.
- **Native pad filter** (`kNatCode` in `src/pads.cpp`, `tests/pads/native_stub.c`, #548): in the pad objects' table, after the layer's update (+0x7A4150). It is
  compiled from that file with Visual Studio's clang-cl; the pad tests run the same bytes.
- **Mission clock** (`src/mtimers.cpp`, `src/script_clock.h`, #536) hooks the two natives scripts read the time with. If Kerosene has no turn for 10 s, the clock goes on by itself.
- **PC clock** (`src/pc_clock.h`, #523): the pace of the game's own clock (_SET_MILLISECONDS_PER_GAME_MINUTE) instead of setting the time ten times a second.
  The game keeps the milliseconds it has counted when the pace changes, so the minute is started anew before a faster one.
- **Item lookup** (`src/item_lookup.h`, #579): Kerosene walks the item list itself. `src/foreign_hook.h` accepts another mod's five-byte jump in two places: the body setter and the text lookup
  (`kit_hook.cpp`).
- **How 0.9 is told apart**: `larp_runtime.dll` beside `larp-launcher.exe` (`:is_lmb9` in `install.bat`, `is_lmb9` in `install.sh`, and
  `underLarpMoreBetter` in `src/ui.cpp`). Before Native Setup its `release-manifest.json` does it.
- **The start error** (#594): it checks its own hooks in the game before it loads `mods`, but loads an `xinput1_4.dll` beside `larp.exe`
  earlier. ViceHook hooks PLAYER_PED_ID, one of the functions it checks. Read in 0.9.1's `larp_runtime.dll`, not reproduced.
- **Second look** (`:find_newest` in `update.bat`, `find_newest` in `update.sh`): not with `/check`, which downloads nothing.
- **`vmods::inspect` reads the vehicle's ID directly** (`guardedEcs` in `src/vehmods.cpp`), not through `peek`: its `VirtualQuery` was the 3 ms.
  `npc::tick` scans only with the menu open or a ped selected.
- **Hooks come out in two steps** (`takeOut` in `src/drivetrain/vehicle_audio.cpp`, #486): all disabled, 250 ms, then freed, the way Surface Grip's do.
  Stress test outside the game: 8 of 8 runs crashed before, none after.
- **Scraping wheels** (`repairWheels` in `src/vehshop.cpp`, #363): a wheel keeps "burst", "tire gone" and "runs on its brake disc" when parts
  change. SET_VEHICLE_TYRE_FIXED clears all three, for tires 0 to 19. Read in 1.0.2.1's code. After other parts only a tire that burst with
  the change is repaired. Each repair logs "mod shop: wheels:" with the tire, the rims, and whether a tire is burst or missing.
- **Which tires go on what** (`src/vehshop_tires.h`): a set is up to nine parts. `tyre_drift_002` shares a size with 37 of 588 rims, every
  other tire with 525 or more, so it's left out unless the car came with it.
- **Input hooks** (`HookBook` in `src/pads.cpp`, #564): the imports with a stub are remembered in memory named after the process, so a hot
  reload knows them too. One that another mod hooked since is left; one put back to Windows' own function gets its stub again. If the other mod
  drops Kerosene's hook, the menu's keys can reach the game too. `tests/pads` has another mod that does what the report describes.
- **Coroq, Suspect, Leila and SHADDER Native** (`Layer` in `src/core.h`, `kAuto...` and `reservedKey` in `src/ui.cpp`; `:install_coroq`, `:suspect_home`,
  `:install_leila` and `:is_shadder` in `install.bat`): told by the program's name. Suspect Native is built on darner, so its pad reader is treated as darner's
  (`onDarnersEngine`). Coroq: exit code 5 is a game's own list that starts another ViceHook.dll. `launchers_test.py` has all of them.
- **Suspect Classic's and Spooner Mode's keys** (`kAutoSuspect` and `reservedKey` in `src/ui.cpp`, `spooner::ownsKey`, #625): a saved F11 or End goes back to automatic there, and Ctrl+F12
  is Suspect's bug bundle. SHADDER Native has Clean Recording on Delete and Spooner Mode on Scroll Lock, as ViceHook's reload has Pause in that folder.
- **`make` on Linux** (#591): the Makefile left out Drivetrain & Sound's hooks since 0.14.0, so it didn't link. It builds everything in `src`'s folders and SafetyHook now. Not built on a Linux PC since.
- **clancy-larp, Mandy, vcrr, Kestrel Next and ReVIve** are rows of one table in `install.bat` (`:own_row`): a word, a name, a folder in `%LOCALAPPDATA%`,
  the programs and the menu key. A launcher that loads mods the same way needs a row there and its keys in `src/ui.cpp`.
- **Engines built on darner** (`onDarnersEngine` in `src/ui.cpp`): Suspect Native, clancy-larp's and Mandy's native versions and Bogdy V3.2 Deluxe read pads as darner does.
- **Tequila's keys** (`kAutoTequila` and `reservedKey` in `src/ui.cpp`): F1, F3, F5 to F12, [ and ] are its own, read in 0.8.1's source for both versions.
- **Kept key presses** (`src/menu_press.h`, `guardProc` in `src/ui.cpp`, `pads::keepsPresses`, #574): Tequila's native version counts `WM_KEYDOWN`
  (`tequila-input/src/keys.rs`), so hiding a held key isn't enough. Only where the game is the process's own program, and not with
  `vise_core.dll` loaded (DarthPotato's finding on #558). A press, its repeats and its release go the same way; Alt combinations are the
  window's. `menu_key_messages=0` in `settings.ini` turns it off. From #558, without its 145 disabled control actions and its pairing of double presses.
- **Requests for clothes are counted and taken back** (`src/piece_asks.h`, `askedTick`, `releasePiece` and `roomFor` in `src/metaped.cpp`, #551): a request
  always adds one hold (0x00B46A10), 0x00C3C670 takes one off, and with no place free the game stops at 0x00B46F7C. Read again in 1.0.2.1's code.
  Nothing new is asked for with fewer than 128 places free. Added to the pull request: whole looks (key type 4) are let go below 500 free
  places, a kit in use can still be asked for when the game is full, and `wearPiece` holds a piece for every caller. The new
  clothes in #551 aren't in.
- **No 65th piece on a ped** (`full` and `waitRoom` in `src/metaped.cpp`, #551): the game's rebuild of a look (0x027A7840) works with 64 pieces and
  starts leaving some out there. Added to the pull request: pieces put on count before they show, so an outfit's pieces can't run past 64 in
  a few frames; at 64 the piece that's replaced comes off first and goes back on if the new one doesn't (`placeOf`, `putBack` in `src/wardrobe.cpp`); an outfit's
  pieces with no room yet are tried again in its next pass. An addon's pieces go on through it too.
- **`vpresets::unmoddable`** (#492) asks the game's list of fitted parts, which looks for the mod component. The fit, remove and preset natives
  don't (read in 1.0.2.1's code). Added to the pull request: the preset native.
- **Auto Drive** (`src/autodrive_rules.h`, `govern` in `src/autodrive.cpp`, #181, #420, #351, #572): four times a second it looks along the GPS route for bends and at who is
  ahead, and sets the task's speed. Without the flag "stop behind vehicles" the game's driver doesn't queue, so Kerosene brakes for the car ahead itself. The native
  0x1B9C1D158B720C17 sets how hard the driver brakes and how fast it takes corners. The log's lines start with "autodrive:". See `research/autodrive/NOTES.md`.
- **Outfits come off in one go** (`takeOffAll` in `src/wardrobe.cpp`): each piece taken off alone starts a build of the whole look, and the last one to finish wins.
- **Looks in missions** (`undress` in `src/wearlook.cpp`, `inventoryTick` in `src/failsafe.cpp`, #454): nothing is written to the outfits the game keeps and nobody is
  built afresh during one. Revert and Restore take the look off in place, and finish after the mission.
- **Make It My Personal Vehicle** (`src/personal_vehicle.cpp`, `src/personal_vehicle_rules.h`, #419) calls the story's own functions for it and writes no garage value itself.
- **Setups and Saved Vehicles** (`src/vehshop_setups.h`, #488; `fitSlots` and `wrongSlots` in `src/vehsaved.cpp`, #490): the game takes a setup apart, so its own slot stays empty.
  A saved vehicle's slots are read again and fitted until they match.
- **Add All** (`src/wardrobe.cpp`, #495) stops 100 pieces before the 5,700 both characters share.
- **Vodka Continued's native version** (`underVodkaContinued` in `src/ui.cpp`) is told by `vodka-continued.exe` beside `mods`, as the game runs in a `larp.exe` there.
- **Tests**: `tests/piece_asks_test.cpp` runs 3,000 pieces and 2,500 looks against a store of 1,300, and stops at about 1,100 pieces without the
  fix; the simulator fills a ped to 64 pieces and past, one at a time, in batches and by outfits; `tests/installer/launchers_test.py` and `run-tests.sh` have LARP More Better 0.9, Vodka Continued, Tequila
  with its native folder, and the second look.

### Pull requests in this release

- [#446](https://github.com/ACDevkit/Kerosene/pull/446), [D-E-N-U](https://github.com/D-E-N-U), "The game's own shop menus where you stand: Barber, Nails, Tattoo, Clothes and Mod Shop Anywhere". Thank you!
- [#419](https://github.com/ACDevkit/Kerosene/pull/419), [fraustiz](https://github.com/fraustiz), "Vehicle: Make It My Personal Vehicle for Jason and Lucia (EXP)". Thank you!
- [#490](https://github.com/ACDevkit/Kerosene/pull/490), [maqrashi](https://github.com/maqrashi), "Saved Vehicles: a saved vehicle could come back with a part missing". Thank you!
- [#494](https://github.com/ACDevkit/Kerosene/pull/494), [maqrashi](https://github.com/maqrashi), "Wardrobe: child characters keep their clothes, and Undress Everyone Around". Only the first part is in. Thank you!
- [#495](https://github.com/ACDevkit/Kerosene/pull/495), [maqrashi](https://github.com/maqrashi), "Wardrobe: Add All for one kind of clothing too, on a page with Yes and Stop". Thank you!
- [#523](https://github.com/ACDevkit/Kerosene/pull/523), [maqrashi](https://github.com/maqrashi), "Time & Weather: Match PC Clock, Faster Clock and Random Weather". Thank you!
- [#536](https://github.com/ACDevkit/Kerosene/pull/536), [maqrashi](https://github.com/maqrashi), "Mission: Pause Mission Timers". Thank you!
- [#533](https://github.com/ACDevkit/Kerosene/pull/533), [A6uh](https://github.com/A6uh), "Fix B reaching the game after it closes the menu, when B is in a pad combo". Thank you!
- [#548](https://github.com/ACDevkit/Kerosene/pull/548), [A6uh](https://github.com/A6uh), "Keep pad combos from the game on native layers". Thank you! And to [mokkamokacaffe](https://github.com/mokkamokacaffe) and BIGWORM for testing it on Tequila's native version.
- [#420](https://github.com/ACDevkit/Kerosene/pull/420), [akarakalp](https://github.com/akarakalp), "Auto Drive: Aggressive no longer waits behind stopped cars (#351)". Thank you!
- [#181](https://github.com/ACDevkit/Kerosene/pull/181), [chendaleiQ](https://github.com/chendaleiQ), "Follow the GPS route in Auto Drive and recover from sustained wrong-way driving". Its way of reading the route is in; the driving is written anew. Thank you!
- [#229](https://github.com/ACDevkit/Kerosene/pull/229), [D-E-N-U](https://github.com/D-E-N-U), "Auto Drive: follow the GPS route to the waypoint". Closed earlier; its tests of the driver's settings in game are used now. Thank you!
- [#421](https://github.com/ACDevkit/Kerosene/pull/421), [akarakalp](https://github.com/akarakalp), "Body Shape: write the values again after a load or a change of look (#415)". Taken over in part. Thank you!
- [#575](https://github.com/ACDevkit/Kerosene/pull/575), [DineshSolanki](https://github.com/DineshSolanki), "Fix Customize Weapons showing Not Yours Yet for carried weapons". Thank you!
- [#579](https://github.com/ACDevkit/Kerosene/pull/579), [Paradox101](https://github.com/Paradox101), "Cash & Bank: keep working after a reload when another mod hooks the item lookup". The cause is theirs; solved another way. Thank you!
- [#577](https://github.com/ACDevkit/Kerosene/pull/577), [timorjay](https://github.com/timorjay), "Settings: let players hide the startup notification". Thank you!
- [#561](https://github.com/ACDevkit/Kerosene/pull/561), [ReSerendipity](https://github.com/ReSerendipity), "i18n(zh-CN): translate the remaining 125 texts of 0.15.0-alpha". Thank you!
- [#602](https://github.com/ACDevkit/Kerosene/pull/602), [juzi730](https://github.com/juzi730), "Complete zh-CN locale for v0.15.0 (3,779 missing entries translated)". The names of people and places are in. Thank you!
- [#540](https://github.com/ACDevkit/Kerosene/pull/540), [reikys](https://github.com/reikys), "Fill 1,051 missing Korean UI strings for 0.15.0". Thank you!
- [#541](https://github.com/ACDevkit/Kerosene/pull/541), [bugycugy](https://github.com/bugycugy), "l10n: Turkish translation of the 1,023 texts added in 0.15.0". Thank you!
- [#488](https://github.com/ACDevkit/Kerosene/pull/488), [maqrashi](https://github.com/maqrashi), "Mod Shop: sets of tires and other setups are recognised, switched and taken off whole". Thank you!
- [#486](https://github.com/ACDevkit/Kerosene/pull/486), [maqrashi](https://github.com/maqrashi), "Drivetrain & Sound: fix a possible crash when the sound hooks are taken out". Thank you!
- [#492](https://github.com/ACDevkit/Kerosene/pull/492), [maqrashi](https://github.com/maqrashi), "Vehicle: no frozen game when a part goes on a vehicle that can't hold parts". Thank you!
- [#444](https://github.com/ACDevkit/Kerosene/pull/444), [sadlynotbased](https://github.com/sadlynotbased), "peds: keep the saved-look key's strings alive while parsing". Thank you!
- [#551](https://github.com/ACDevkit/Kerosene/pull/551), [Infiexe](https://github.com/Infiexe), "Wardrobe: the missing clothes, styles and colors from the game files, one row per piece". Only its fixes for the two crashes and for Put Clothes Back are in; the new clothes are still open. Thank you!
- [#558](https://github.com/ACDevkit/Kerosene/pull/558), [UnexpectedRobot](https://github.com/UnexpectedRobot), "fix(input): keep the menu's presses from the game in native builds". The part for the keyboard is in, written anew. Thank you! And to [DarthPotato](https://github.com/DarthPotato) for testing it on Anachronic, and [Sakurayyyooo](https://github.com/Sakurayyyooo) on Tequila.
- [#625](https://github.com/ACDevkit/Kerosene/pull/625), [molotovah](https://github.com/molotovah), "Suspect: hotkeys that stay off its own keys". Suspect's keys were already in; that F11 and End are Suspect Classic's own, and that Spooner Mode's keys can clash with hotkeys, is from it. Thank you!
- [#591](https://github.com/ACDevkit/Kerosene/pull/591), [A6uh](https://github.com/A6uh), "Makefile: fix the Linux build, broken since 0.14.0". The same fault, repaired separately with the new menus. Thank you!

Issues, and who opened them:

- [#432](https://github.com/ACDevkit/Kerosene/issues/432), [esurfing-BYG](https://github.com/esurfing-BYG): a gun from Give Weapons gone after a reload, with the way to keep it, tried in game. Done that way, and works in our game too.
- [#454](https://github.com/ACDevkit/Kerosene/issues/454), [xiaochen2025y-cyber](https://github.com/xiaochen2025y-cyber): the inventory and BuckMe empty after a checkpoint retry with a look on, with a careful log, and later without a retry too. A likely cause is fixed; still to be confirmed.
- [#415](https://github.com/ACDevkit/Kerosene/issues/415), [EgoHeroic](https://github.com/EgoHeroic); [#452](https://github.com/ACDevkit/Kerosene/issues/452), [frenchysealy-wq](https://github.com/frenchysealy-wq): body changes and straight legs on a taller body gone after a load. A body preset stays in our game; the rest is still to be confirmed.
- [#546](https://github.com/ACDevkit/Kerosene/issues/546), [Kaidan-29](https://github.com/Kaidan-29): outfits that forgot tucked in and rolled up. Jason's and Lucia's own clothes too since 29 December; a hood up works in game, the rest is still to be confirmed.
- [#250](https://github.com/ACDevkit/Kerosene/issues/250), [willbasic](https://github.com/willbasic): adding clothes by kind, and a question before it. Added; taking them out again isn't.
- [#279](https://github.com/ACDevkit/Kerosene/issues/279), [Eldrax2](https://github.com/Eldrax2); [#582](https://github.com/ACDevkit/Kerosene/issues/582), [raja685](https://github.com/raja685); [#450](https://github.com/ACDevkit/Kerosene/issues/450), [Haurukyun](https://github.com/Haurukyun): a car of your own as the personal vehicle. Added (EXP), and works in our game; the list of vehicles asked for in #450 isn't.
- [#466](https://github.com/ACDevkit/Kerosene/issues/466), [Eldrax2](https://github.com/Eldrax2); [#387](https://github.com/ACDevkit/Kerosene/issues/387), [Al-Rashed](https://github.com/Al-Rashed): pausing mission timers. Added (EXP).
- [#569](https://github.com/ACDevkit/Kerosene/issues/569), [t0et0e](https://github.com/t0et0e): the game's time following the PC's. Added (EXP).
- [#351](https://github.com/ACDevkit/Kerosene/issues/351), [Eldrax2](https://github.com/Eldrax2); [#572](https://github.com/ACDevkit/Kerosene/issues/572), [Runixzan](https://github.com/Runixzan): Auto Drive waiting behind cars on Aggressive and driving into them on Fast. Aggressive works in our game; Fast is still to be confirmed. Thank you also to [ezioeen1900](https://github.com/ezioeen1900) for what the log showed.
- [#573](https://github.com/ACDevkit/Kerosene/issues/573), [Screamir](https://github.com/Screamir): hiding the ready message. Added.
- [#566](https://github.com/ACDevkit/Kerosene/issues/566), [RoseYerka](https://github.com/RoseYerka): the drivetrain's shift buttons on darner. Its native version keeps them from the game now; still to be confirmed.
- [#570](https://github.com/ACDevkit/Kerosene/issues/570), [w3239258069](https://github.com/w3239258069): LARP More Better 0.9.1 couldn't be installed to. Fixed.
- [#363](https://github.com/ACDevkit/Kerosene/issues/363), [Vektor010](https://github.com/Vektor010): wheels and tires going wrong in the Mod Shop, and Back to Stock not undoing it. Fixed, and works in our game; still to be confirmed on the vehicles in the report.
- [#146](https://github.com/ACDevkit/Kerosene/issues/146), [Eisbrecher17](https://github.com/Eisbrecher17): "Wheel 38" taking the wheels off. It has no page any more.
- [#549](https://github.com/ACDevkit/Kerosene/issues/549), [Dantasstic](https://github.com/Dantasstic); [#585](https://github.com/ACDevkit/Kerosene/issues/585), [kleokaye-del](https://github.com/kleokaye-del); [#438](https://github.com/ACDevkit/Kerosene/issues/438), [uxot66](https://github.com/uxot66): stutters. Kerosene does less each frame; still to be confirmed.
- [#564](https://github.com/ACDevkit/Kerosene/issues/564), [funnotbun](https://github.com/funnotbun): the freeze with VI Emotes, with the cause found. Fixed; still to be confirmed with VI Emotes.
- [#574](https://github.com/ACDevkit/Kerosene/issues/574), [Sakurayyyooo](https://github.com/Sakurayyyooo); [#576](https://github.com/ACDevkit/Kerosene/issues/576), [Zhaniiik](https://github.com/Zhaniiik): the menu's arrow keys also opening the phone in Tequila. Fixed, and works in our game, in both versions.
- [#594](https://github.com/ACDevkit/Kerosene/issues/594), [Lydrel](https://github.com/Lydrel): LARP More Better 0.9.1 stopping at the start. A likely cause is fixed; still to be confirmed.
- [#475](https://github.com/ACDevkit/Kerosene/issues/475), [IAmZT90](https://github.com/IAmZT90): Kerosene on Coroq. Added, and works in our game.
- [#568](https://github.com/ACDevkit/Kerosene/issues/568), [Randomx6hype](https://github.com/Randomx6hype); [#588](https://github.com/ACDevkit/Kerosene/issues/588), [SHambles1](https://github.com/SHambles1): Kerosene on clancy-larp. `install.bat` finds it; still to be tried in game.
- [#471](https://github.com/ACDevkit/Kerosene/issues/471), [abdelrahmanfv-dotcom](https://github.com/abdelrahmanfv-dotcom): tattoos and nails that can't be put on after Add All to Wardrobe marked them all as worn. The tattoos can, in Tattoo Anywhere; nails aren't checked yet.
- [#624](https://github.com/ACDevkit/Kerosene/issues/624), [yk730166-create](https://github.com/yk730166-create): the menu's arrow keys also opening the phone in Vodka Continued 1.1.4. The same cause as [#574](https://github.com/ACDevkit/Kerosene/issues/574); still to be confirmed.

## 0.15.0-alpha (2026-12-25)

**KERO Radio with your own songs, a Handling Tuner, a better Police Siren, your own license plate, a screenshot button, police heat that
clears again, more launchers, and addon API 1.4.**

<!-- highlights: KERO Radio: your own songs as a station on the car radio (the idea: akarakalp, #166) | Handling Tuner: weight, grip, brakes, steering and gears for each car, with a Drift setup. Surface Grip (Daniel210191, #302) | Police Siren: your plate stays, you can take it off again, and traffic stops for you (Zenitharr-git, #270, #271, #458, #459) | Your own license plate on every car you spawn, and Take Screenshot with a hotkey (lschievenin, #305) | Clear Heat, Clear Wanted Level and Clear Identification work again, at once (Bungeetaco, #394; #225, #368) | More launchers: DarlingLucia, Nerr 7, SHADDER 12, VIctory Bogdy, Vodka Continued, Tequila, and ones with a native 1.0.2.1 game such as LarpSandwich (0x000NULL, #532; #538) | Twelve body presets (akarakalp, #165), Weight Tier and Clothes Only outfits (Syarx, #311, #313), Always Shoeless (mokkamokacaffe, #374) | Never Hungry (selebate, #328), Heal Bodyguards (mokkamokacaffe, #373), Clean Up and Always Clean (SixEyedVixen, #399, #401) | Skip Cutscenes and Auto-Skip When You Fail (SixEyedVixen, #400), Open Nearest Vault (Syarx, #226) | One-button controller hotkeys (Syarx, #283), noclip speed keys (akarakalp, #171), and smoother cameras | Fixed: saved guns keep every attachment (#413), boosted planes slow down (#404, #353), hair colours show on other models (#407, #155) | Fixed: Everyone Ignores You when you shoot (#409), wheels that went missing (#395), stuck on the Hotkeys page (#411), only 16 people found (#162) | Export Diagnostic Log (Yannam-Builds, #381), Delete This Theme (Maksim1235678901, #315), 924 more Chinese texts (Coalmeow, #402) -->
<!-- addon highlights: Change how one car drives, set its plate, and make traffic stop for it | Markers on the game's map, and the game's own hints, objectives and pop-ups | Sounds in the world, radio stations, and the picture's light | Bodies, clothes, weapons and live game values | Apps on the in-game phone, and screenshots | What an addon changed goes back when it stops, and Addon Details shows it | Street Race, a whole example addon to learn from -->

Twenty-one pull requests from twelve people are in it, and the idea for KERO Radio came from one more. They're all listed at the end with who made them,
and so is every issue. Thanks also to everyone whose reports and logs found the bugs fixed here ([docs/CREDITS.md](docs/CREDITS.md)).

What's below **works in game** (Vodka), unless a line says otherwise. "Not checked" means not tried in the game yet.

### Added

- **KERO Radio** (the idea: akarakalp, #166): Vehicle > KERO Radio puts the songs you drop in `mods\Kerosene\radio` on a station of the
  car's radio, with its own icon, volume and shuffle.
- **Handling Tuner**: Vehicle > Performance changes weight, grip, brakes, steering, handbrake and gears, kept for each model. Stock, Drift,
  Grip and Heavy are ready-made. Not for boats, aircraft or trains.
- **Surface Grip** (Daniel210191, #302): asphalt, dirt track or grass grip on every surface.
- **Remove Police Siren** (Zenitharr-git, #271, #458): takes the siren off again. A horn it had replaced comes back.
- **My License Plate**: up to 8 letters and numbers of yours on every vehicle you spawn, from Saved Vehicles too.
- **Take Screenshot** (lschievenin, #305): Visuals > Recording & Capture saves the picture without the menu, with a hotkey if you want one.
  Its key in Photo Mode: not checked.
- **More launchers in `install.bat` and `update.bat`**: DarlingLucia (menu on F9), Nerr 7 (F11), and VIctory Bogdy, Vodka Continued and
  Tequila (F4; these three not checked). It puts the files in the right place and switches Kerosene on there.
- **The Kerosene Installer app, and a signed Kerosene.asi**: option A in both files opens the app's [download
  page](https://github.com/ACDevkit/Kerosene-Installer/releases/latest). The signature's publisher is Ethan Aldrich, who makes ViceHook.
- **Body Presets, Weight Tier and Update Body Now** (akarakalp, #165; Syarx, #311; #235): twelve ready-made bodies, a weight from 1 to 4
  that can be locked, and both show without a reload.
- **Clothes Only outfits and Always Shoeless** (Syarx, #313; mokkamokacaffe, #374; #194): saved outfits that leave hair, makeup and body
  alone, and no shoes with the rest of the outfit on.
- **Never Hungry, and Heal Bodyguards** (selebate, #328; #274; mokkamokacaffe, #373; #299): Jason and Lucia stay fed, and every hurt guard
  gets full health back.
- **Clean Up and Always Clean** (SixEyedVixen, #399, #401): blood and water off you (Heal does it too now), and no dirt on your vehicle.
- **Skip Cutscenes and Auto-Skip When You Fail** (SixEyedVixen, #400): two switches on the Mission page. Auto-Skip: not checked.
- **Open Nearest Vault** (Syarx, #226; #387): the World page opens the nearest bank vault door within 10 m.
- **One-button controller hotkeys, and noclip speed keys** (Syarx, #283; akarakalp, #171): X, Y, LB, RB, LS, RS, View or the d-pad alone can
  be a hotkey; `.` is faster and `,` slower while you fly, or Num + and Num -.
- **Delete This Theme** (Maksim1235678901, #315): the Theme Studio deletes a theme you made, after a second press.
- **Chinese filled in** (Coalmeow, #402): 924 more texts, 11 corrected, and more texts that can be translated.
- **Export Diagnostic Log** (Yannam-Builds, #381): Settings > Advanced > Diagnostics saves one text file for bug reports. It names folders
  on your PC, so look through it before you share it.
- **Rows that say why they're off**: on an older ViceHook, a row shows N/A with the version it needs. Diagnostics > ViceHook Features lists
  them all.

### Fixed

- **The police heat clears again** (Bungeetaco, #394; #225, #368): Clear Heat, Clear Wanted Level and Clear Identification work at once.
- **"Needs game build 1.0.2.1" on the right game build** (0x000NULL, #532; #538; York2016, [ViceHook issue
  102](https://github.com/0x000NULL/vicehook/issues/102)): cash, items, clothes, looks and car parts were off on launchers with a native
  game, such as LarpSandwich and CoinTosser. Not checked on one of them.
- **Saved loadouts and weapons keep their attachments** (#413; #432): with three or more customized guns the last ones lost theirs, and
  Lucia's could come from Jason's locker. Save a loadout that was cut once more. Parts also show on a gun that wore a unique look.
- **Boosted planes slow down and land** (#404, #353): the brake takes Engine Power and Top Speed Boost off until you press the throttle
  again.
- **Everyone Ignores You holds when you shoot** (#409): passers-by don't react, and anyone already running calms down.
- **Everyone around you, not just 16** (#162): ESP, NPC Inspector, Aim Assist, the World page and more find everyone who's loaded.
- **Hair colour shows on other models** (#407, #155, #423) and in Wear Their Look. A saved outfit's hair colour (#423): not checked.
- **Wardrobe pieces stay and come back** (#406, #407): a jacket you pick stays on instead of the hoodie it replaced. Award clothes such as
  Andy's Biker Jacket can be added, and Restore Original Character brings bike shorts back: these two not checked.
- **Rims and Wheels have no Remove any more** (#395, #363): it could leave a car without wheels. Back to Stock puts back parts the game took
  off.
- **No more getting stuck on the Hotkeys page** (#411): Back always leads to the Main Menu. A key on Open / Close Menu opens the menu now:
  not checked.
- **Turn Everything Off stays off right after a start** (SixEyedVixen, #410), and Experimental Options no longer erases what was remembered
  for EXP rows.
- **Smooth cameras in Spooner Mode, the Detached Freecam and Noclip**, with Mouse Speed, Stick Speed and Camera Smoothing. Spooner's clicks
  can't get lost on Vodka any more. The freecam and Noclip: not checked.
- **A crash when another overlay hooks the game's window** (#385), most likely the crash after the loading screen. Not checked in game.
- **SHADDER 12, the newest darner and larp-more-better 0.8.1**: SHADDER's launcher no longer deletes Kerosene, darner's d-pad moves only the
  menu, and larp-more-better is recognised. Keys that clashed moved: Noclip (End) and Reload Plugins (Pause) on SHADDER; Clean Recording
  (F8), Ghost Observer (Home) and Spooner Mode (End) on darner. Most of those keys weren't checked.
- **The installer says when a file is missing** (#408), instead of calling the larp / Vodka zip darner's.
- **The menu's sounds no longer stay in memory** after they've played. Not checked in game.

### Changed

- **Police Siren keeps your license plate, and traffic stops for you** (Zenitharr-git, #270, #459). The traffic: not checked.
- **Grip is part of the Handling Tuner now**, in percent and for each model. What you had set isn't taken along: set it again there.
- **Coming Soon in the Wardrobe and Vehicle pages** (D-E-N-U, #446): Clothes, Barber, Nails, Tattoo and Mod Shop Anywhere are grayed out,
  for a later version. Wardrobe Anywhere is on top now, with Kerosene's own pages under Classic Wardrobe.
- **ViceHook 0.33.0** in both zips (0.14.5 had 0.29.2). It keeps the last 10 copies of your saves in `%LOCALAPPDATA%\ViceHook\save-backups`;
  `backup=0` under `[saves]` in `ViceHook.ini` turns that off.
- **Page titles use the Pricedown font from your own game**, with accents and Russian letters too. ViceHook reads it, thanks to 0x000NULL.
- **New weapon descriptions**: 73 weapons have a short line in Kerosene's own words, in all 11 languages. The Item Spawner's rows no longer
  show the game's descriptions.
- **No Spread and the Gunplay sliders say that enemies with the same gun get them too.**

### Addon API 1.4

For addon makers. Addons made for API 1.0 to 1.3 keep working. Every call, and what hasn't been tried in game: the [addons
guide](https://kerosene.gg/docs/addons/), or [docs/ADDONS.md](docs/ADDONS.md).

- **Cars**: one car's weight, grip, brakes, steering and gears (`vehicle_handling_*`), a new car's plate (`vehicle_plate_*`), and traffic
  that stops for it (`vehicle_siren_traffic`).
- **Map and messages**: markers on the game's own map (`marker_*`), and the game's objectives, hints, subtitles, notices, button prompts and
  pop-ups, with the button the player pressed (`game_show`, `game_poll`).
- **Sound and radio**: sounds at a place or on something that moves (`sound_*`), and a folder of songs as a radio station
  (`radio_station_*`). The player sets Addon Sound Volume.
- **World and picture**: everything that's loaded and which mod it belongs to (`world_list`, `entity_owner_*`, `spawn_budget`), and
  exposure, sunlight and the game's looks over any weather (`picture_*`).
- **Bodies and clothes**: anyone fat, thin or strong, single bones, and what people wear (`ped_body_*`, `ped_bone_*`, `ped_worn_*`). The
  player's own settings win, and children can't be changed.
- **Weapons and live game values**: give weapons, ammo, how a weapon shoots and one in the wheel (`weapon_*`, `wheel_item_*`), and 41
  numbers of the running game, four of which can be changed (`game_value_*`).
- **Phone, screenshots and drawing**: apps on the in-game phone (`phone_app_*`), PNGs of the screen (`screenshot`), `draw_gradient` and
  `draw_image_part`.
- **Three new events, and `has_feature`**: the wheel, the phone and a ped the game dressed (events not checked), and whether a group of
  calls works on this PC, with the reason.
- **Folders and `addon.json`** (Yannam-Builds, #381): `get_game_dir`, `get_tools_dir` and `kerosene.paths`. An `addon.json` can say what an
  addon needs changed outside the game.
- **It goes back when the addon stops**: switched off, removed, updated, crashed too often, or with Turn Everything Off. Plates, given
  weapons and ammo stay.
- **Addon Details and Shared Limits**: players see what each addon is changing right now, and one addon can't use up the cars, peds, markers
  and sounds that all share. Not every share was tried in game.
- **Street Race and API Test**: `examples\street-race` is a whole race in small files with comments for beginners, and API Test tries all
  171 calls with bad input.
- **Fixed for addons**: odd values can't break a row or a list, spawned cars and peds are never made twice, busy moments no longer lose
  events, and Lua mods always get an answer. Mostly checked by tests.

### Known limits

The ones you're most likely to meet. All of them: [docs/KNOWN-LIMITS.md](docs/KNOWN-LIMITS.md).

- **No menu after a crash?** ViceHook leaves a plugin out of the next start when its own code crashed the game, Kerosene too. To turn it back on,
  open ViceHook's console (the key left of 1) and type `mods on Kerosene.asi`.
- **Nerr 7**: 0.14.5's `update.bat` can say FAILED at the end although Kerosene was installed. Run `update.bat` once more to check.
- **SHADDER 12 without ray tracing** most likely doesn't load Kerosene: that mode has another mods folder.
- **DarlingLucia from its portable zip**: ViceHook doesn't copy your saves there. Back them up yourself.
- **Saved police cars** (#412): the paint doesn't come back, and can't be set on that car.
- **A car that already lost its wheels** (#363, #395): Back to Stock may not bring them back. Spawn the car again.
- **Clear Identification** (#394): the clothing icon can stay while your character is in underwear.
- **Skip Cutscenes** (#400): some can't be skipped; it gives up after 10 seconds.
- **Always Shoeless** (#374): change clothes while it's on, and your save keeps the outfit without shoes until you put some on.
- **A plate** can only be set in the first second after a car is made, so a car that's already there keeps its own.
- **New texts**: Chinese has all but 82. The other languages show about 1,000 in English.

### Developer notes

- **No image size check** (#532): the build stamp and the bytes at each address decide. The log names every address that differs.
- **Undo list** (`src/undo.h`, `src/undo.cpp`): to ViceHook all addons are one plugin, so Kerosene keeps what each one changed. The last one wins, and
  the earlier value comes back when it stops. The Handling Tuner and KERO Radio go through it too.
- **Addon calls**: `src/addon_*.inl` (parts of `addons.cpp`), with their way back in `src/undo_*.inl`. Shares are `undo::Pool` and `kShare`; past one,
  a call returns `KEROSENE_LIMIT` at once.
- **ViceHook's newer calls** (`src/vhx.h`, `src/vhx_calls.inc`): 120 calls in 46 features, looked up once and never imported, so Kerosene.asi loads
  on every ViceHook since 0.3.1.
- **Built with ViceHook 0.33.0's SDK**: 45 new calls since 0.29.2, none gone.
- **Titles** (`src/gamefont.cpp`): `gameAtlasSdf` and `drawImagePartSdf`. `data/pricedown` is gone.
- **Heat** (#394, `src/heat.cpp`): through ViceHook's `gameField` calls; the memory search only runs when those can't.
- **Cameras** (`src/camera_motion.h`, `src/camera_feel.cpp`, `src/mouse_turn.h`): one core for the Spooner, the Detached Freecam and Noclip.
- **Window procedures** (#385, `src/window_chain.h`): a message that goes round between Kerosene and an overlay is handed to the game.
- **Saved loadouts** (#413): `util::fmt` cut lines at 1,024 bytes; it takes any length now. `src/saved_lines.h` reads the lines older versions cut.
- **Hair colour** (#407): a colour goes through the look's own build. `hair_colour_build=0` in `settings.ini` turns that off.
- **Planes** (`src/plane_boost.h`), **Everyone Ignores You** (`src/ignore_you.h`), **the menu's pages** (`src/menu_stack.h`) and **wardrobe rules**
  (`src/wardrobe_rules.h`) each have a test of their own in `tests/`.
- **On top of the pull requests**: theme files still in use go at the next start (#315), Surface Grip's hook goes off before its code is freed (#302),
  Always Clean also works on foot (#401), and Lock Current Weight switches itself off when another mod keeps changing it (#311).
- **Workshop** (#381): `.lsix` and `.bc1` files are allowed, and an optional `addon.json` says what an addon needs changed outside the game. Kerosene
  writes that to `Kerosene\workshop\pending-actions.json` and never changes game files itself.
- **Signing**: `release.bat`'s own zips are for testing. The release script gets `Kerosene.asi` built and signed on GitHub, and nothing unsigned can be
  published (`docs/DEVELOPING.md`).
- **Raw game tables and texts are out of the repo**: `npc_kit_items.json`, `flags.json` and the game's item and weapon descriptions.
- **Tests**: `tests/old_vicehook` loads the built .asi with stand-ins for twelve ViceHook versions, 0.3.1 to 0.33.0; `tools/check_vicehook_calls.py`
  checks the call lists. API Test in game (Vodka): 733 passed, 0 failed, 1 skipped, with the first 135 calls.

### Pull requests in this release

- [#532](https://github.com/ACDevkit/Kerosene/pull/532), [0x000NULL](https://github.com/0x000NULL), "Dropped the exact image size check": every part of the menu on launchers with a native 1.0.2.1 game (ViceHook issue 102). Thank you!
- [#381](https://github.com/ACDevkit/Kerosene/pull/381), [Yannam-Builds](https://github.com/Yannam-Builds), "Addon API 1.4 (paths), Diagnostic Log Exporter, and Workshop addon.json launcher contract": addon API 1.4's folders, `addon.json`, `.lsix` and `.bc1` files, and Export Diagnostic Log. Thank you!
- [#394](https://github.com/ACDevkit/Kerosene/pull/394), [Bungeetaco](https://github.com/Bungeetaco), "Heat: clear through the ViceHook 0.29.0 heat fields, memory search as the fallback": the heat cleared through ViceHook (#225, #368). Thank you!
- [#410](https://github.com/ACDevkit/Kerosene/pull/410), [SixEyedVixen](https://github.com/SixEyedVixen), "Turn Everything Off stays off when pressed before Remember Options restores": Turn Everything Off stays off right after a start. Thank you!
- [#401](https://github.com/ACDevkit/Kerosene/pull/401), [SixEyedVixen](https://github.com/SixEyedVixen), "Vehicle > Protection & Repair: Always Clean": Always Clean. Thank you!
- [#399](https://github.com/ACDevkit/Kerosene/pull/399), [SixEyedVixen](https://github.com/SixEyedVixen), "Player: Heal also cleans you up, and a Clean Up row": Clean Up, and Heal cleans you up too. Thank you!
- [#373](https://github.com/ACDevkit/Kerosene/pull/373), [mokkamokacaffe](https://github.com/mokkamokacaffe), "Bodyguards: Heal injured squad members on demand": Heal Bodyguards (#299). Thank you!
- [#283](https://github.com/ACDevkit/Kerosene/pull/283), [Syarx](https://github.com/Syarx), "Pad hotkeys: one button alone can be a hotkey": one controller button as a hotkey. Thank you!
- [#315](https://github.com/ACDevkit/Kerosene/pull/315), [Maksim1235678901](https://github.com/Maksim1235678901), "Theme Studio: permanently delete local themes with confirmation": Delete This Theme. Thank you!
- [#328](https://github.com/ACDevkit/Kerosene/pull/328), [selebate](https://github.com/selebate), "Add Never Hungry to Player > Health & Abilities": Never Hungry (#274). Thank you!
- [#165](https://github.com/ACDevkit/Kerosene/pull/165), [akarakalp](https://github.com/akarakalp), "Body Shape: add twelve presets and mark the active one": twelve body presets. Thank you!
- [#311](https://github.com/ACDevkit/Kerosene/pull/311), [Syarx](https://github.com/Syarx), "Training Levels: Weight Tier, Lock Current Weight and Update Body Now (no reload needed)": Weight Tier, Lock Current Weight and Update Body Now. Thank you!
- [#302](https://github.com/ACDevkit/Kerosene/pull/302), [Daniel210191](https://github.com/Daniel210191), "Add Surface Grip to use asphalt, dirt track or grass grip everywhere": Surface Grip. Thank you!
- [#226](https://github.com/ACDevkit/Kerosene/pull/226), [Syarx](https://github.com/Syarx), "World > Open Nearest Vault: the nearest bank vault door within 10 m swings open": Open Nearest Vault. Thank you!
- [#400](https://github.com/ACDevkit/Kerosene/pull/400), [SixEyedVixen](https://github.com/SixEyedVixen), "Mission: Auto-Skip When You Fail and Skip Cutscenes": Auto-Skip When You Fail and Skip Cutscenes. Thank you!
- [#313](https://github.com/ACDevkit/Kerosene/pull/313), [Syarx](https://github.com/Syarx), "Saved outfits: Clothes Only, outfits with clothing and accessories only": Clothes Only outfits. Thank you!
- [#374](https://github.com/ACDevkit/Kerosene/pull/374), [mokkamokacaffe](https://github.com/mokkamokacaffe), "Wardrobe: Add Always Shoeless": Always Shoeless (#194). Thank you!
- [#171](https://github.com/ACDevkit/Kerosene/pull/171), [akarakalp](https://github.com/akarakalp), "Noclip: Num + / Num - change the speed while flying": the noclip speed keys. Thank you!
- [#402](https://github.com/ACDevkit/Kerosene/pull/402), [Coalmeow](https://github.com/Coalmeow), "zh-CN: complete missing translations and fix runtime i18n lookups": the Chinese translation filled in, and more texts that can be translated. Thank you!
- [#458](https://github.com/ACDevkit/Kerosene/pull/458), [Zenitharr-git](https://github.com/Zenitharr-git), "Remove Police Siren: the siren, its sound and its lights off with the game's own remove call (#70 follow-up)": Remove Police Siren (#271), with the game call it found. Thank you!
- [#459](https://github.com/ACDevkit/Kerosene/pull/459), [Zenitharr-git](https://github.com/Zenitharr-git), "Remove Police Siren: the car's plate stays; Police Siren no longer puts Plate 6 on (#70 follow-up)": the car keeps its own plate (#270). Thank you!

One more gave the idea. Kerosene has its own version, so its code isn't in it:

- [#166](https://github.com/ACDevkit/Kerosene/pull/166), [akarakalp](https://github.com/akarakalp), "Radio: play local music or control Spotify and browser playback": the idea behind KERO Radio. Spotify and browser playback aren't in it. Thank you!

One is planned for a later version, and only its grayed-out rows are in:

- [#446](https://github.com/ACDevkit/Kerosene/pull/446), [D-E-N-U](https://github.com/D-E-N-U), "The game's own shop menus where you stand: Barber, Nails, Tattoo, Clothes and Mod Shop Here": they say Coming Soon. Thank you!

Issues, and who opened them:

- [#155](https://github.com/ACDevkit/Kerosene/issues/155), [maxim2007m](https://github.com/maxim2007m): hair colour on an NPC. Fixed.
- [#162](https://github.com/ACDevkit/Kerosene/issues/162), [ayoubelachiqi](https://github.com/ayoubelachiqi): only about 16 people found around you. Fixed.
- [#194](https://github.com/ACDevkit/Kerosene/issues/194), [seaways0hdude](https://github.com/seaways0hdude): Always Shoeless. Added (#374).
- [#225](https://github.com/ACDevkit/Kerosene/issues/225), [Randomx6hype](https://github.com/Randomx6hype): the police heat that never cleared on Vodka. Fixed (#394).
- [#235](https://github.com/ACDevkit/Kerosene/issues/235), [Hadrix420](https://github.com/Hadrix420): weight in Training Levels. Added: Weight Tier (#311).
- [#270](https://github.com/ACDevkit/Kerosene/issues/270), [Zenitharr-git](https://github.com/Zenitharr-git): Police Siren keeps your plate. Added.
- [#271](https://github.com/ACDevkit/Kerosene/issues/271), [Zenitharr-git](https://github.com/Zenitharr-git): Remove Police Siren. Added.
- [#274](https://github.com/ACDevkit/Kerosene/issues/274), [3DCreeper](https://github.com/3DCreeper): hunger that stays satisfied. Added: Never Hungry (#328).
- [#299](https://github.com/ACDevkit/Kerosene/issues/299), [realmanX1](https://github.com/realmanX1): healing the bodyguards. Added (#373); the rest of the issue isn't.
- [#305](https://github.com/ACDevkit/Kerosene/issues/305), [lschievenin](https://github.com/lschievenin): a screenshot button. Added; its key in Photo Mode is still to be checked.
- [#353](https://github.com/ACDevkit/Kerosene/issues/353), [nowonderwhyy](https://github.com/nowonderwhyy): planes that didn't slow down. Fixed.
- [#363](https://github.com/ACDevkit/Kerosene/issues/363), [Vektor010](https://github.com/Vektor010): wheels gone after the Mod Shop's Random Look. Partly: a car that already lost them may have to be spawned again.
- [#368](https://github.com/ACDevkit/Kerosene/issues/368), [Vektor010](https://github.com/Vektor010): the police heat that didn't clear. Fixed (#394); its freeze was fixed in 0.14.2.
- [#385](https://github.com/ACDevkit/Kerosene/issues/385), [Leyovertheskies](https://github.com/Leyovertheskies): a crash after the loading screen. A likely cause is fixed; still to be checked in game.
- [#387](https://github.com/ACDevkit/Kerosene/issues/387), [Al-Rashed](https://github.com/Al-Rashed): a list of wishes. Opening vaults is in (#226); the rest isn't.
- [#395](https://github.com/ACDevkit/Kerosene/issues/395), [nuubcake11](https://github.com/nuubcake11): rims that didn't come back. Fixed.
- [#404](https://github.com/ACDevkit/Kerosene/issues/404), [Aveum5635](https://github.com/Aveum5635): boosted planes that couldn't brake. Fixed.
- [#406](https://github.com/ACDevkit/Kerosene/issues/406), [TheShadowAge](https://github.com/TheShadowAge): Andy's Jacket in the wardrobe. Changed; still to be checked in game.
- [#407](https://github.com/ACDevkit/Kerosene/issues/407), [LynxFTG](https://github.com/LynxFTG): hair colour on other models. Fixed.
- [#408](https://github.com/ACDevkit/Kerosene/issues/408), [Dedwait](https://github.com/Dedwait): the installer calling the Vodka zip darner's. Its message is fixed.
- [#409](https://github.com/ACDevkit/Kerosene/issues/409), [p0nx77](https://github.com/p0nx77): Everyone Ignores You when you shoot. Fixed.
- [#411](https://github.com/ACDevkit/Kerosene/issues/411), [H8DCarnifeX](https://github.com/H8DCarnifeX): stuck on the Hotkeys page. Fixed.
- [#412](https://github.com/ACDevkit/Kerosene/issues/412), [kongshan1109](https://github.com/kongshan1109): a saved police car's paint. Not fixed yet.
- [#413](https://github.com/ACDevkit/Kerosene/issues/413), [kongshan1109](https://github.com/kongshan1109): saved guns losing their attachments. Fixed.
- [#423](https://github.com/ACDevkit/Kerosene/issues/423), [qq1317552601](https://github.com/qq1317552601): a saved outfit's hair colour. Changed; still to be checked in game.
- [#432](https://github.com/ACDevkit/Kerosene/issues/432), [esurfing-BYG](https://github.com/esurfing-BYG): Lucia's guns read from the wrong locker. That part is fixed; the rest is open.
- [#538](https://github.com/ACDevkit/Kerosene/issues/538), [KlTlK](https://github.com/KlTlK): NPC clothes that asked for game version 1.0.2.1 on LarpSandwich. Fixed (#532); still to be checked there.

## 0.14.5-alpha (2026-12-21)

**The game's own armour on any vehicle, names for your saved outfits, a keyboard-only menu, and fixes for controllers,
Auto Repair and the Wardrobe.**

<!-- highlights: Mod Shop > Vehicle Armour: the game's bulletproof glass, tyres and body armour on any vehicle (D-E-N-U, #262; #240) | Rename saved outfits (mokkamokacaffe, #372; #319) | pad_input=0: the controller is the game's, the menu the keyboard's (arnaudaprahamian, #341) | A controller press no longer counts twice, and the d-pad no longer runs to the bottom of a list (#386) | Auto Repair works with Indestructible on, and keeps the car clean (#384) | A saved outfit brings back a mesh top (#364) | Arm, leg and torso armour stay on together | Hair on a Wear Their Look look stays when you wash your face | Facial Hair goes on | ViceHook 0.29.2: a mod's version.dll loads again (#391) -->

Three pull requests from three people are in this release, from [D-E-N-U](https://github.com/D-E-N-U), [mokkamokacaffe](https://github.com/mokkamokacaffe) and [arnaudaprahamian](https://github.com/arnaudaprahamian). Thanks
also to everyone whose reports and logs found the bugs fixed here ([docs/CREDITS.md](docs/CREDITS.md)).

Issues fixed: [#386](https://github.com/ACDevkit/Kerosene/issues/386), [#384](https://github.com/ACDevkit/Kerosene/issues/384), [#364](https://github.com/ACDevkit/Kerosene/issues/364) (its saved-outfit part; the rest was fixed in 0.14.2), [#240](https://github.com/ACDevkit/Kerosene/issues/240) and [#319](https://github.com/ACDevkit/Kerosene/issues/319).

### Added

- **Mod Shop > Vehicle Armour** (D-E-N-U, #262; #240; EXP): the bulletproof parts the game's armoured cars come with, on
  any vehicle. Full Armour, or Bulletproof Glass, Tyre Armour, Body Armour and Protected Fuel Tank one at a time; Remove
  Armour takes it off. The parts stay on the car when you get out. **Works in game** (Vodka).
- **Rename saved outfits** (mokkamokacaffe, #372; #319): Wardrobe > Outfits > Rename an Outfit... turns "Wear Outfit 1"
  into "1. Night Ride", for Jason, Lucia and every other model. Saving over an outfit keeps its name, a blank name brings
  the number back, and Favorites and Key Bindings on it keep working. **Works in game** (Vodka).
- **`pad_input=0`: the controller for the game, the keyboard for the menu** (arnaudaprahamian, #341): with this line in
  `settings.ini`, no pad button opens or moves the menu or fires a hotkey, and nothing on the pad is kept from the game.
  Auto Drive still stops when you steer or press a trigger. Restart the game after changing it. **Works in game** (Vodka).

### Fixed

- **A controller press no longer counts twice** (#386): the quick-press catch added in 0.14.2 (#335) took a button's
  bounce for a second press, so A went two menus deep or a row was skipped. Quick taps still get through; `tap_rescue=0` in
  `settings.ini` turns the catch off. **Works in game** (Vodka, DS4Windows).
- **Scrolling with the d-pad no longer runs to the bottom of a list** (#386): a thumb rolling sideways while you hold Up
  or Down is ignored until you let go. Left and Right on their own still jump a page. **Works in game** (Vodka,
  DS4Windows).
- **Auto Repair works with Indestructible on, and keeps the car clean** (#384): the car still dented, but its health never
  dropped, so nothing was repaired. A hard hit is now repaired once the car is still. **Works in game** (Vodka).
- **A saved outfit brings back a mesh top** (#364): the Mesh Long Sleeve Top was missing when the outfit went back on.
  **Works in game** (Vodka).
- **Arm, leg and torso armour stay on together**: since 0.14.1 each Body Armor piece took the others off. A piece now
  replaces only one on the same part of the body. **Works in game** (Vodka).
- **Hair and outfits on a Wear Their Look look stay when you wash your face**: the look's own hair and beard came back,
  because the game's copy of the character never got your changes. **Works in game** (Vodka).
- **Facial Hair goes on**: beards, mustaches and stubble the character didn't own said "the game has no such piece for
  this body" (Wardrobe > Hair & Body > Facial Hair). A new one takes all of the last one off.
  **Works in game** (Vodka).
- **Mod Shop parts named "Engine Tune N"** (D-E-N-U, #262): 45 of them were suspension, brake, engine or armour parts, and
  now say so.

### Changed

- **ViceHook 0.29.2 in the zips** (was 0.28.1), ViceHook's official release, now code-signed: a mod's own `version.dll`
  beside the game loads again. ViceHook had kept it from loading since 0.21.0, which broke MFG Unlocker's 3x and 4x
  frame generation ([#391](https://github.com/ACDevkit/Kerosene/issues/391)). Not yet tested in game with one.

### Known limits

- **Auto Repair with Indestructible** (#384): only hard hits are seen. Bullet holes and light scrapes wait for the next
  one, or Instant Repair.
- **Vehicle Armour** (#262): Protected Fuel Tank isn't saved with the car, so set it again after a load. Remove Armour
  leaves the bulletproof glass on: Back to Stock takes it off.
- **`pad_input=0`** (#341): Freecam, Noclip, the Spooner and flying animals are keyboard and mouse only, and the stick
  still moves your character meanwhile. A pad your emulator doesn't read itself needs DS4Windows or Steam Input.

### Developer notes

- **Pad taps** (`tap_rescue.h`, `ui.cpp`): `taps::Debounce` (2 samples down; 2 samples and 12 ms up). Each pad press has a
  number, and one ViceHook already showed the menu is never added again, so no clocks are compared.
- **D-pad** (`dpad_axis.h`, `navPad`): the axis pressed first holds until it's let go; every pad route, not the keyboard.
- **Auto Repair** (`hit_watch.h`, `vehicles.cpp`): a hit is a loss of 30 m/s per second from 3 m/s or more, repaired once,
  0.75 s later. The SDK has no dent or dirt getter; dirt is set to 0 every 2 s.
- **Saved outfits** (`exactly`): a catalog piece filed under a body category (basetops) goes on by its key instead of
  waiting for the game's build. What still differs is logged by name: `saved, not on:` / `on, not saved:`.
- **Body Armor** (`wear_parts.h`, `wearOnPed`): 0.14.1's one-at-a-time rule goes by body part there (`armortorso`,
  `armorarm`, `armorleg`, alt and proxy slots included).
- **Changes on a look** (`saveChangesTick`): written to the outfits the game keeps when those are Kerosene's
  (`wearlook::recordHolds`), so the lead's own head and body still come back with the look off. Keep Changes in Save off
  stops it.
- **Facial Hair** (`beardFor`, `beardOn`): a catalog beard is the barber's item, with no key of its own. A hidden ped of
  the character's model is dressed in it, and the pieces the game gives it (beard, mustache, chin, chops, stubble) go on
  by their keys, all or none. `build.bat lab`'s `beards` command checks every one.
- **From #262**: renamed Vehicle Armour and Tyre Armour ("Armour" and "Bulletproof Tires" were taken), a fallback for
  Remove Armour without ViceHook's part calls, all ten languages, and the part names moved into `gen_vehicle_data.py`.
- **From #372**: named rows keep their numbered keys, Rename rows are keyed by owner and slot, a name left on an empty
  slot is dropped, and all ten languages.
- **From #341**: `util::padFollow` still reads the pad for Auto Drive's takeover, animals, Brake Power and the drivetrain's
  pedals and steering; pad emulation is off with it. `keyboard_driving` still reads the layer's pad.
- **Tests**: `dpad_axis_test` (14 checks), `hit_watch_test` (42) and `wear_parts_test` (16) are new, `tap_rescue_test` has
  99; all pass with MSVC `/W4 /WX`, as do the 86 pad checks with the pad test's own build. The Linux simulator hasn't been
  run on this version.
- **`docs/menu.json`**: Rename an Outfit added by hand, as the exporter would write it (it needs the Linux simulator).

### Pull requests in this release

- [#262](https://github.com/ACDevkit/Kerosene/pull/262), [D-E-N-U](https://github.com/D-E-N-U): Mod Shop > Vehicle Armour, and the "Engine Tune N" parts named (#240). Thank you!
- [#372](https://github.com/ACDevkit/Kerosene/pull/372), [mokkamokacaffe](https://github.com/mokkamokacaffe): Rename saved outfits (#319). Thank you!
- [#341](https://github.com/ACDevkit/Kerosene/pull/341), [arnaudaprahamian](https://github.com/arnaudaprahamian): `pad_input=0`, the keyboard-only menu. Thank you!

## 0.14.2-alpha (2026-12-21)

**Korean and the whole menu in every language, pictures beside the menu, clothes that stay after a load, and a menu
that catches every press.**

<!-- highlights: Korean, and every menu text in all eleven languages (bscyn, fraustiz, bugycugy, akarakalp, codeApe-7) | Pictures of animals, weapons, items and props beside the menu (afkarxyz, #151) | ScooterBros shows the vehicle you highlight (Daniel210191, #257) | Clothes you put on stay after loading a save: Keep Changes in Save (#364, EgoHeroic, crimzind) | The menu no longer misses quick presses (#335, xrnrvn, SanderH89) | Mod Shop: Random Look keeps the wheels on and Back to Stock undoes it (#363, Vektor010) | Mod Shop: Rims lists the game's rim styles (#146, Eisbrecher17) | Fill Consumables and Infinite Consumables (Gamen0ut, #236) | Add All to Wardrobe (ReSerendipity, #223) | Lucia's chapter 2 hair in Hairstyles (D-E-N-U, #350) | Clear Wanted Level and Clear Heat no longer freeze the menu for up to a minute (#368, Vektor010) | Loadouts no longer freeze the game for 2 seconds (#345, zw19881023-ops) | Lock Wanted Level holds the chase (PhialsBasement, #348) | Super Punch no longer throws someone you just walk up to (codeApe-7, #355) | Vehicle pictures show where they stayed empty (arnaudaprahamian, #371) | ViceHook 0.28.1 in both zips, its official release | The installers warn about the Americas Launcher, which Kerosene doesn't load from (#359, Runixzan; #286, tanzilrafin6-crypto) -->

Fourteen pull requests from twelve people are in this release: Korean from [bscyn](https://github.com/bscyn), French
from [fraustiz](https://github.com/fraustiz), Turkish from [bugycugy](https://github.com/bugycugy) and
[akarakalp](https://github.com/akarakalp), Chinese and Super Punch's fix from [codeApe-7](https://github.com/codeApe-7),
ScooterBros' pictures from [Daniel210191](https://github.com/Daniel210191), pictures of animals, weapons, items and
props from [afkarxyz](https://github.com/afkarxyz), Fill and Infinite Consumables from
[Gamen0ut](https://github.com/Gamen0ut), Add All to Wardrobe from [ReSerendipity](https://github.com/ReSerendipity),
Lucia's chapter 2 hair from [D-E-N-U](https://github.com/D-E-N-U), Lock Wanted Level from
[PhialsBasement](https://github.com/PhialsBasement) and the vehicle pictures' fix from
[arnaudaprahamian](https://github.com/arnaudaprahamian). Thanks also to everyone whose reports and logs found the bugs
fixed here (named with each fix), above all [Vektor010](https://github.com/Vektor010),
[zw19881023-ops](https://github.com/zw19881023-ops), [xrnrvn](https://github.com/xrnrvn) and
[SanderH89](https://github.com/SanderH89). Thank you all (the list is at the end).

Issues fixed: [#364](https://github.com/ACDevkit/Kerosene/issues/364) (its saves part),
[#368](https://github.com/ACDevkit/Kerosene/issues/368), [#345](https://github.com/ACDevkit/Kerosene/issues/345),
[#308](https://github.com/ACDevkit/Kerosene/issues/308), [#327](https://github.com/ACDevkit/Kerosene/issues/327),
[#363](https://github.com/ACDevkit/Kerosene/issues/363), [#146](https://github.com/ACDevkit/Kerosene/issues/146),
[#335](https://github.com/ACDevkit/Kerosene/issues/335), [#215](https://github.com/ACDevkit/Kerosene/issues/215) and
[#359](https://github.com/ACDevkit/Kerosene/issues/359) (the installers say so).

### Added

- **Korean** (bscyn, #360; Settings > Language > 한국어): every menu text and category, and the game's own Korean names
  for items, weapons and wardrobe pieces. Shown in game on the pull request.
- **Every menu text in every language**: French (fraustiz, #370: 1,755 texts), Turkish (bugycugy, #352: 5,588 texts
  and names; akarakalp, #199 and #164: 0.12.0's texts and a wording review), Chinese (codeApe-7,
  #259: 1,083 texts and names; #309 by LexingtonCV2-hub asked for the same rows). The about 13,900 texts still in
  English in the ten languages were translated by Claude (AI) with each file's own terms, and are marked so in each
  file: corrections welcome ([docs/TRANSLATING.md](docs/TRANSLATING.md)). Italian and Korean also get the game's own
  names for items, weapons and wardrobe pieces (4,564 and 6,216). People's and places' names stay in English.
- **Pictures of animals, weapons, items and props** (afkarxyz, #151; Settings > Appearance > Picture Previews): the
  vehicles' card for 269 animals (Model Changer, Ped Spawner), 113 weapons and the 130 unique variants by their gun
  (Give Weapons), 40 items (Item Spawner) and 12 Spooner props, from the game's own picture file. The inventory icons
  are fitted, not stretched; a row the game has no picture for shows no card. **Works in game**.
- **ScooterBros shows the vehicle you highlight** (Daniel210191, #257; Settings > Appearance > ScooterBros Preview, on
  by default): the car's picture on the left of the phone app while you browse and on its request screen. **Works in
  game**.
- **Rims lists the game's rim styles** (Eisbrecher17, #146; Vehicle > Wheels & Tires > Rims): the 475 named rims that
  suit your car. The old Rims page was the wheel's own slot ("Wheel 38"), now called Wheels. **Works in game**.
- **Fill Consumables and Infinite Consumables** (Gamen0ut, #236; asked for in #215 by gabbeaudin017; Player > Health &
  Abilities): Zombix, Adrenaline, cigarettes, cigars and vapes topped up to the most you can carry, or put back as
  you use them (up to the most you've had since switching it on). Jason or Lucia only. **Works in game**.
- **Add All to Wardrobe** (ReSerendipity, #223; Wardrobe, EXP): every catalog piece the character doesn't own goes
  into their wardrobe, 25 at a time, in about a minute (`Kerosene\addall.txt`). It can't be undone, so it asks for a
  second press. **Works in game**.
- **Lucia's chapter 2 hair in Hairstyles** (D-E-N-U, #350; asked for in #327 by TheCuteMargaret): the hairstyle the
  game takes away after chapter 2. **Works in game**.

### Fixed

- **Clothes you put on with Kerosene stay after loading a save** (#364, EgoHeroic, crimzind; Wardrobe > Keep Changes
  in Save, on by default): each change is written into the outfit the game keeps for the save a few seconds after
  your last one. Not during a mission. **Works in game**.
- **The menu no longer misses quick presses** (#335, xrnrvn, SanderH89): on PCs where the game's scripts run 12 to 40
  times a second, a quick tap could fall between two of ViceHook's key reads ("press twice"). Every press of the
  menu's keys now gets through, keyboard and Xbox pads. **Works in game**.
- **The Mod Shop's Random Look keeps the wheels on, and Back to Stock undoes it** (#363, Vektor010): Random Look no
  longer picks the wheel's own part, parts no longer pile up (two tire sets, a lift kit on a lift kit) when you press
  quickly, and Back to Stock puts the car's whole factory part list back. **Works in game**.
- **Clear Wanted Level and Clear Heat no longer freeze the menu for up to a minute** (#368, Vektor010), and the game
  no longer grows by gigabytes while Kerosene looks for the heat. **Works in game**.
- **Loadouts no longer freeze the game for 2 seconds** (#345, zw19881023-ops). **Works in game**.
- **Lock Wanted Level holds the chase** (PhialsBasement, #348): the police can't be lost and the stars can't climb
  while it's on; it used to restart the chase every time the stars moved. **Works in game**.
- **Super Punch no longer throws someone you just walk up to** (codeApe-7, #355): it needs a real punch or kick now.
  **Works in game**.
- **Vehicle pictures show on installs where every card stayed empty** (arnaudaprahamian, #371; reported in #308 by
  zw19881023-ops): Kerosene could open a pack's small patch layer of the picture file instead of the game's own.
  **Works in game** (the author's).

### Changed

- **ViceHook 0.28.1 in the zips** (was 0.27.0), ViceHook's official release: its fixes for a crash right after it
  loads on Vodka and larp under Wine (0.27.1, ViceHook's #87), for other mods' hooks failing next to it (#93), a black
  screen at save load under Wine on macOS (#89) and the installer next to VISE. Releases now stop if a newer ViceHook
  is out, so every zip ships the newest.
- **The installers warn about the Americas Launcher** (#359, Runixzan; #286, tanzilrafin6-crypto): Kerosene doesn't
  load when the game is started from it; use Vodka's own launcher. INSTALL-larp.txt also says how to switch Kerosene
  off under Vodka, whose Mods page can't (#265, yace0).
- **Clear Wanted Level says the stars are gone at once**, and "Heat cleared" when the heat is found a moment later;
  a second press while the stars are still held does nothing (#368).
- **Lock Wanted Level on no stars keeps them at 0**, and Clear Wanted Level releases the lock so the clear sticks
  (#348).
- **Hairstyles the wardrobe won't take go straight onto the live look**, with no flicker, and pressing a piece again
  while it's going on does nothing (#350).
- **Mod Shop part names read as the game shows them** ("00s Classic Six Rims"), and the Inflatable Flamingo has its
  picture (#151; 279 of 327 vehicles).
- **The picture options sit together** in Settings > Appearance: Picture Previews, then ScooterBros Preview (#257).

### Known limits

- **#364's other two reports are still open**: Favorites not putting a clothing piece on until its category has been
  opened once, and a saved outfit coming back without a mesh top (crimzind). Neither has a log yet.
- **Some NPC clothes come out dark grey** (#306, ChanLizzz, Deptrai154): an NPC piece's colour is in tags Kerosene
  doesn't put on yet. Needs research in game.
- **Pictures for the Mod Shop's parts, the wardrobe and paint aren't in yet** (#151), nor in the Spooner's free-camera
  browser.
- **Add All to Wardrobe keeps Kerosene's other jobs waiting for about a minute** (#223), and what it adds stays in the
  save.
- **The menu still moves once per frame of the game's scripts** (#335): on a slow PC a press can take up to about 70 ms
  to show. The layer's SDL pads and PlayStation pads read over HID are still read once a frame.
- **Back to Stock knows a car from Kerosene's first change to it this session** (#363).
- **A change made during a mission isn't kept in the save**, and the look can blink once a few seconds after a change
  (#364).
- **ScooterBros' card needs game build 1.0.2.1**, and shows the model's picture, not your car's own paint and parts.

### Developer notes

- **Translations**: each pull request three-way merged against its merge base (about 900 keys English no longer has
  skipped); the Claude pass ran one job per language with that file's short labels as its glossary, and every line was
  checked (placeholders, key, no new identifiers) before it went in. HUD labels much longer than the English, Polish's
  compass, the key list "R / F" and the lone "s" stay English. Italian and Korean game names come from GTA VI
  1.0.2.1's text tables through the `tools/re` generators, added key by key.
- **Pictures** (`vpreview.cpp`, `picture_keys.h` from #151 as it is): the cache keeps vehicles by name and the new kinds
  by texture key, so the vehicle and ScooterBros paths are unchanged; the store is looked for again in the worker loop.
  #151's store finder is superseded by #371; its other icon tables are still to come. `tests/picture_keys_test.cpp`
  decodes all 434 pictures from the game's store.
- **Menu input** (`ui.cpp`, `tap_rescue.h`, #335): the game window's key messages (through the text-box guard of #202
  and #332) and an XInput reading every 4 ms
  (`XInputGetStateEx`, which ViceHook's hook doesn't filter) catch taps between two of ViceHook's once-a-frame reads; a
  press ViceHook did give is never added twice (`tests/tap_rescue_test.cpp`).
- **Mod Shop** (`vehshop.cpp`, `vehshop_stock.h`, `rim_styles.inc`, #363, #146): parts go on and off through ViceHook's
  `addVehiclePart` / `removeVehiclePart`, which swap the part in its slot; Back to Stock puts back the part list kept at
  the first change (`tests/vehshop_stock_test.cpp`). Eisbrecher17's reworked vehshop.cpp on #146 gave the rim slot
  and list.
- **Heat** (`heat.cpp`, `heat_scan.h`, #368): the search runs on a thread of its own, reads only memory the game uses
  and looks first where the last heat was; Clear Wanted Level's star hold is a UI-fiber state machine, no job.
- **Loadouts** (#345): the gun is read once per loadout, and which character you are is remembered.
- **Keep Changes in Save** (`wardrobe.cpp`, `failsafe.cpp`, #364): `keepInSave` (#159's calls) a few seconds after the
  last change,
  watched and written again when the game re-dresses the character, with the game's saves held until it's done;
  every step in `Kerosene\keep_changes.log`.
- **Ported by hand with changes**: #348 (Clear Wanted Level releases the lock), #350 (live hair, no rebuild), #257 (My
  Vehicles' local renders, which ran `node.exe` and `openrage-cli.exe`, left out), #236 (the game's item count, Jason
  or Lucia only, no endless retry) and #223 (a yield while it sorts, no other gender's or cut pieces). #355 (on #227's
  Super Punch) and
  #371 went in as they are.
- **Installers**: a path in `\AmericasLauncher\` is warned about before installing.
- **Malware Guard** (`.github/workflows/malware-guard.yml`): fake "paste this into PowerShell" fixes are removed and
  suspicious file-host links hidden as spam, on issues, pull requests and comments from non-collaborators.
- **Tests**: every new standalone test passes with MSVC `/W4 /WX`; all but `heat_scan_test` (it needs Windows'
  memory calls) are in `tests/sim/run_sim.sh`. The Linux simulator wasn't run.

### Pull requests in this release

- [#360](https://github.com/ACDevkit/Kerosene/pull/360), [bscyn](https://github.com/bscyn): Korean. Thank you!
- [#370](https://github.com/ACDevkit/Kerosene/pull/370), [fraustiz](https://github.com/fraustiz): the French texts
  that had none. Thank you!
- [#352](https://github.com/ACDevkit/Kerosene/pull/352), [bugycugy](https://github.com/bugycugy): the rest of Turkish.
  Thank you!
- [#199](https://github.com/ACDevkit/Kerosene/pull/199) and [#164](https://github.com/ACDevkit/Kerosene/pull/164),
  [akarakalp](https://github.com/akarakalp): Turkish for 0.12.0, and its wording review. Thank you!
- [#259](https://github.com/ACDevkit/Kerosene/pull/259), [codeApe-7](https://github.com/codeApe-7): Chinese for
  0.13.0. Thank you!
- [#151](https://github.com/ACDevkit/Kerosene/pull/151), [afkarxyz](https://github.com/afkarxyz): pictures of
  animals, weapons, items and props, and the Inflatable Flamingo's (the Mod Shop and wardrobe icons to follow). Thank
  you!
- [#257](https://github.com/ACDevkit/Kerosene/pull/257), [Daniel210191](https://github.com/Daniel210191): ScooterBros'
  vehicle pictures. Thank you!
- [#236](https://github.com/ACDevkit/Kerosene/pull/236), [Gamen0ut](https://github.com/Gamen0ut): Fill Consumables and
  Infinite Consumables (#215). Thank you!
- [#223](https://github.com/ACDevkit/Kerosene/pull/223), [ReSerendipity](https://github.com/ReSerendipity): Add All to
  Wardrobe. Thank you!
- [#350](https://github.com/ACDevkit/Kerosene/pull/350), [D-E-N-U](https://github.com/D-E-N-U): Lucia's chapter 2
  hair in Hairstyles (#327). Thank you!
- [#348](https://github.com/ACDevkit/Kerosene/pull/348), [PhialsBasement](https://github.com/PhialsBasement): Lock
  Wanted Level holds the chase instead of clearing and raising it. Thank you!
- [#355](https://github.com/ACDevkit/Kerosene/pull/355), [codeApe-7](https://github.com/codeApe-7): Super Punch only
  on a real melee hit. Thank you!
- [#371](https://github.com/ACDevkit/Kerosene/pull/371), [arnaudaprahamian](https://github.com/arnaudaprahamian):
  Vehicle pictures from the game's own store, not a pack's patch layer. Thank you!

## 0.14.1-alpha (2026-12-20)

**Wardrobe Anywhere, Freeze Time In Menu and Italian; Auto Repair no longer makes the car twitch; Indestructible that
really turns off; a Spooner that works on Vodka, drops what you let go of and shows its keys in a short guide; and a
round of fixes for traffic, typing, weapons and saved outfits.**

<!-- highlights: Wardrobe Anywhere: the game's own wardrobe wherever you are (Solilord, #206) | Freeze Time In Menu (Holacarlely, #336) | Italian (MarcoDo, #204) | Auto Repair no longer makes everyone in the car twitch (Maksim1235678901, #256) | Indestructible keeps bumpers on (Daniel210191, #318) and really turns off (#275) | Engine Power's Stock is stock again (Daniel210191, #320) | Traffic Density None keeps your ScooterBros delivery and gives traffic back afterwards (Daniel210191, #292, #321) | Spooner: the mouse works on Vodka and what you let go of falls (Maksim1235678901, #293, #294) | Spooner's keys in a short guide, and Hide HUD | Typing in a text box can't lock your controls (#332) | Weapons give on Lucia again (#338) | Saved outfits with Extra Pieces come back after a restart (#317) -->

Fifteen pull requests from eight people are in this release: Wardrobe Anywhere from
[Solilord](https://github.com/Solilord), Auto Repair, bookmarks and the Spooner fixes from
[Maksim1235678901](https://github.com/Maksim1235678901), Indestructible, Engine Power and the traffic fixes from
[Daniel210191](https://github.com/Daniel210191), Freeze Time In Menu and the missing texts from
[Holacarlely](https://github.com/Holacarlely), Italian from [MarcoDo](https://github.com/MarcoDo), notifications on
ultrawide screens from [Paladin173](https://github.com/Paladin173), a theme colour from
[artinMirzay](https://github.com/artinMirzay) and research notes from [DarthPotato](https://github.com/DarthPotato).
Thanks also to everyone who reported the bugs fixed here (named with each fix). Thank you all (the list is at the end).

### Added

- **Wardrobe Anywhere** (Solilord, #206; Wardrobe, EXP): the game's own wardrobe, outfits and trunk storage included,
  wherever you are as Jason or Lucia in free roam. **Works in game** (both characters, away from a safehouse).
- **Freeze Time In Menu** (Holacarlely, #336; World > Time & Weather): slow the game down to almost a stop (0.01x to
  1.0x) while the menu is open; your Game Speed comes back when it closes.
- **Italian** (MarcoDo, #204; Settings > Language > Italiano). What isn't translated yet shows in English.
- **Spooner: Hide HUD** (H): hides everything Spooner Mode draws for a clean view or a screenshot; H brings it back.
  **Spooner > Controls Panel** turns the key guide off for good.
- **Themes can colour the selected row's arrow** (artinMirzay, #228): `selected_arrow`, also in Theme Studio.
- **96 more texts in English and Chinese** (Holacarlely, #337), and Wear Their Clothes in Chinese (#336).

### Fixed

- **Auto Repair no longer makes everyone in the car twitch** (Maksim1235678901, #256; reported in #245 by
  RichieWeed420 and #266 by ruoyuhan93-wq and weishen1121): it repaired healthy cars twice a second, which also made
  the phone flicker. Now only real damage is repaired. **Works in game**.
- **Indestructible keeps bumpers and other parts on** (Daniel210191, #318). **Works in game**.
- **Indestructible really turns off** (#275, manyuedefuyun): switched off on foot or after changing cars, the car stayed
  indestructible for good, so "destroy the vehicle" missions couldn't be finished. **Works in game**.
- **Engine Power's Stock is stock again** (Daniel210191, #320): x1 left the car at 2x, and each step was too strong. A
  boost now also comes off the car you leave.
- **Traffic Density None keeps your ScooterBros delivery** (Daniel210191, #292): a car you ordered no longer vanishes
  as you walk up to it. **Works in game**.
- **Traffic comes back after Traffic Density None** (Daniel210191, #321): the roads stayed empty until a restart.
- **Spooner: left-click select and drag work on Vodka** (Maksim1235678901, #293). **Works in game**.
- **Spooner: what you let go of falls and lands** (Maksim1235678901, #294): a car, ped or prop freed in the air hung
  there; props spawned unfrozen fall too, freed objects land instead of dropping through the map, and anything you
  placed can be picked even without a collision shape. **Works in game**.
- **Force Field leaves the car you just got out of alone** (#272, GuitarFreak027), and so do the other Sandbox toys.
  **Works in game**.
- **Typing in a text box can't lock your keyboard and pad** (#332, XIYBHK): after Search the game could stay without
  input until a restart. **Works in game**.
- **Weapons that wouldn't give on Lucia give again** (#338, Paradox101): leftover records in her weapon locker made the
  game refuse Sticky Bombs, Molotovs and Flashbangs. If your loadouts said "The game didn't take" (#297), try again.
  **Works in game**.
- **Saved outfits with Extra Pieces come back after a restart** (#317, Kaidan-29; the same cause found by Syarx in
  #289), keep each piece's style, and swap pieces instead of piling them up. **Works in game**.
- **Bookmarks: Delete asks again on each one, and names starting with # load** (Maksim1235678901, #205).
- **Notifications are the right size on ultrawide screens** (Paladin173, #334). **Works in game** (an ultrawide).

### Changed

- **ViceHook 0.27.0 in the zips** (was 0.20.0): ViceHook's newest release, with ViceHook's own fix for a crash at
  start under Vodka that 0.25.0 to 0.27.0 have. It no longer stays off beside a mod that detours game natives, such as
  bbc-mods (asked about in #247), reads the game's peds and objects again under Vodka 0.8.1, and fixes a crash when
  switching the car radio after a radio mod.
- **Spooner Mode's keys in a short guide**: the long line across the bottom is gone; a small card in your theme shows
  only what you can do now, and the top left says which key opens the object browser.
- **Turn Everything Off, Reset and Unload Kerosene switch vehicle options off too** (#266): Indestructible, Auto
  Repair, Engine Power and Top Speed Boost.
- **Indestructible protects one car at a time**: the one you're in, kept while you step out.

### Known limits

- **An APC's turret added by a preset doesn't respond** (#263): a separate bug, still open.
- **Spooner can't pick up pieces built into the map**: they aren't separate objects to the game. One that won't fall
  is named.
- Some NPC pieces show nothing on Jason or Lucia whatever is done (Swimming Underwear 2 style 4 on Jason).

### Developer notes

- **Vehicles** (`vehicles.cpp`): `damaged()` compares health on the getters' 0-to-1 scale (#256); `protect` and
  `g_guarded` keep the one car Indestructible protects, given back by `unguard` (toggle, tick, `vehicles::reset`,
  ViceHook's unload handler); #320's `PerformanceOverrides` joined `vehicles::reset()`.
- **Spooner** (`spooner.cpp`): #294's release (`restoreAfterGrab`, `setSpoonerFrozen`, `checkRelease`); objects are
  made with the create call's dynamic flag (`vspawn::object`'s cell 6, where GTA V's CREATE_OBJECT has "dynamic"),
  given collision and load-collision on release; `rayBox` picks what the game's line misses; the key guide
  (`guideRows`, `drawPanel`, `keyChip`) and `aHide` / `spooner_show_panel`.
- **Input** (`ui.cpp`, #332): the linger after a text box keeps only keyboard keys and ends after 2 s.
- **Weapons** (`weapons.cpp`, #338): `clearGhosts` removes a weapon-locker record that isn't on you, by its GUID, after
  a failed give.
- **Traffic** (`world.cpp`): `keepForClear` spares population type 8 in the Density None sweep (#292);
  `suppressTraffic` gives the ambient vehicle range back once, also after a hot reload (`state.ini`, #321).
- **Wardrobe Anywhere** (`native_wardrobe.cpp`, #206): MSVC-only, with a stub for the Linux simulator; 1.0.2.1 only.
- **Notifications** (`toast_layout.h`, #334): widths scaled against 16:9 on wider screens; the Spooner guide too.
- **ViceHook 0.27.0**: upstream's v0.27.0 merged into `ACDevkit/vicehook` `larp-support` (76e7c93), with one commit
  of upstream's `main` picked on top, 8459188 (upstream #87): from 0.25.0 the natives scan kept the first image file it
  mapped, under Vodka `vodka.exe`, and read the game's offsets in it, a crash at start (tested here with 0.26.0). Drop
  the pick at the next upstream release. `sdk\vicehook` refreshed by `update_vicehook.cmd source` (58 new exports
  since 0.20.0, none removed or changed). Its `radio.cpp` lacks `<intrin.h>` for MSVC 14.38, so
  `update_vicehook.ps1` builds ViceHook with `/FIintrin.h` (MSVC's `CL` variable), leaving ViceHook's source as
  upstream's.
- **Locales**: #337 and #336 kept side by side; two log-only entries dropped; Italian added to `kLanguages`.
- Checked: `build.bat` with no warnings after each change, `tools/validate_locales.py`, and the changed code compiled
  on its own with MSVC where the simulator couldn't run (no Linux toolchain here). Research notes from DarthPotato
  (#340) are in `research/temperament`, `research/photos` and `research/streets`.

### Pull requests in this release

- [#206](https://github.com/ACDevkit/Kerosene/pull/206), [Solilord](https://github.com/Solilord): Wardrobe Anywhere.
  Thank you!
- [#256](https://github.com/ACDevkit/Kerosene/pull/256), [Maksim1235678901](https://github.com/Maksim1235678901): Auto
  Repair on the game's health scale. Thank you!
- [#293](https://github.com/ACDevkit/Kerosene/pull/293), [Maksim1235678901](https://github.com/Maksim1235678901):
  Spooner's left-click drag on Vodka. Thank you!
- [#294](https://github.com/ACDevkit/Kerosene/pull/294), [Maksim1235678901](https://github.com/Maksim1235678901):
  Spooner physics after a drag or unfreeze. Thank you!
- [#205](https://github.com/ACDevkit/Kerosene/pull/205), [Maksim1235678901](https://github.com/Maksim1235678901):
  Bookmarks' delete and names starting with #. Thank you!
- [#318](https://github.com/ACDevkit/Kerosene/pull/318), [Daniel210191](https://github.com/Daniel210191): Indestructible
  keeps parts on. Thank you!
- [#320](https://github.com/ACDevkit/Kerosene/pull/320), [Daniel210191](https://github.com/Daniel210191): Engine Power
  and Top Speed Boost. Thank you!
- [#292](https://github.com/ACDevkit/Kerosene/pull/292), [Daniel210191](https://github.com/Daniel210191): ScooterBros
  deliveries with Density None. Thank you!
- [#321](https://github.com/ACDevkit/Kerosene/pull/321), [Daniel210191](https://github.com/Daniel210191): Traffic after
  Density None. Thank you!
- [#336](https://github.com/ACDevkit/Kerosene/pull/336), [Holacarlely](https://github.com/Holacarlely): Freeze Time In
  Menu. Thank you!
- [#337](https://github.com/ACDevkit/Kerosene/pull/337), [Holacarlely](https://github.com/Holacarlely): 96 missing
  texts. Thank you!
- [#204](https://github.com/ACDevkit/Kerosene/pull/204), [MarcoDo](https://github.com/MarcoDo): Italian. Thank you!
- [#334](https://github.com/ACDevkit/Kerosene/pull/334), [Paladin173](https://github.com/Paladin173): Notifications on
  ultrawide screens. Thank you!
- [#228](https://github.com/ACDevkit/Kerosene/pull/228), [artinMirzay](https://github.com/artinMirzay): The
  `selected_arrow` theme colour. Thank you!
- [#340](https://github.com/ACDevkit/Kerosene/pull/340), [DarthPotato](https://github.com/DarthPotato): Research notes.
  Thank you!
- [#289](https://github.com/ACDevkit/Kerosene/pull/289), [Syarx](https://github.com/Syarx): Saved outfits' Extra
  Pieces after a restart (not merged: 0.14.1 fixes the same cause its own way). Thank you!

## 0.14.0-alpha (2026-12-19)

**Drivetrain & Sound, No Restricted Areas and Sprint Indoors; Wear Their Look that holds after the prison chapter;
Bodyguards that carry the loadout you pick and follow you after a fight; Auto Drive along the GPS route; Locations on
the street, not the roof; Super Punch on contact; Put Clothes Back that puts every piece back.**

<!-- highlights: Drivetrain & Sound: a manual gearbox, launch control, TCS and ESC, exhaust pops and a tachometer (Daniel210191, #211) | No Restricted Areas: weapons, fighting anyone and car theft where the game won't let you (artinMirzay, #290) | Sprint Indoors: run and sprint in shops, rooms and walk-only areas (Daniel210191, #296) | Wear Their Look holds after the prison chapter, and Revert brings Jason and Lucia back as themselves | Bodyguards carry the loadout you pick, follow you after a fight and go after your enemies (atatotata, #90) | Auto Drive follows the GPS route to the waypoint (D-E-N-U #229, chendaleiQ #181) | Locations land on the street beside a building, walk-in hotels at their door (MaximiliumM, #84) | Super Punch throws on contact and leaves grapples to the game (codeApe-7, #227) | Put Clothes Back puts back every piece, and Wearing Now keeps what you take off (MaximiliumM, #83) | Aim Assist works with the menu open | Theme pictures stay still while you scroll -->

Nine pull requests from seven people are in this release: Drivetrain & Sound and Sprint Indoors from
[Daniel210191](https://github.com/Daniel210191), No Restricted Areas from [artinMirzay](https://github.com/artinMirzay),
the bodyguards' update from [atatotata](https://github.com/atatotata), Super Punch's rework from
[codeApe-7](https://github.com/codeApe-7), Auto Drive's GPS route from [D-E-N-U](https://github.com/D-E-N-U) and
[chendaleiQ](https://github.com/chendaleiQ), and the Locations and Wardrobe fixes from
[MaximiliumM](https://github.com/MaximiliumM). Thank you all (the list is at the end).

### Added

- **Drivetrain & Sound** (Daniel210191, #211; Vehicle > Drivetrain & Sound, everything starts off):
  - **Gearbox**: a quicker automatic (fast shifts, hold gear, your own shift points) or a manual with an automatic or
    manual clutch, stalling, neutral revs, throttle cut and over-rev guard; low range and a splitter for trucks, an
    engine brake, motorcycles too.
  - **Launch control** (Classic, Sport, Aggressive), **traction control** (TCS) and **stability control** (ESC, with a
    Monitor Only mode).
  - **Exhaust**: pops, lift-off burble, flames and smoke from the car's own sounds and effects.
  - **Tachometer** (Classic, Sport, Compact) with the gauges you pick, 0-100 / 0-200 times, eighth- and quarter-mile
    runs and braking distance. Shift on the pad (R1 / L1, d-pad, Circle / Square) or keyboard presets. The
    [driving guide](docs/DRIVETRAIN.md) has every control.
  - **Works in game** (Vodka, DualSense): the automatic, TCS and the tachometer; Daniel210191 drove the rest.
- **No Restricted Areas** (artinMirzay, #290; World > Restricted Areas, EXP, off by default): around a story house, its
  rooms and stairs, for you only, each on its own switch: **Use Weapons**, **Attack Anyone** (a tenant or story
  character you hurt is muted), **Spare Story Characters** (on: the other lead and your group keep their protection)
  and **Steal Cars**. **Works in game** (Vodka and larp-more-better: all 47 of the game's checks lifted).
- **Sprint Indoors** (Daniel210191, #296; Player > Movement, off by default): walk, run and sprint in shops, rooms and
  walk-only areas at your outdoor speed. **Works in game** (a hotel's pool deck at about 7 m/s instead of 2).
- **Wearing Now keeps what you take off** (MaximiliumM, #83): a piece you take off stays on its row as Off, to put
  back from there, also after Take Off Everything and a restart (`outfits.ini`).
- **Bodyguards: targets, pursuit, stations and climbing** (atatotata, #90; Spawner > Bodyguards, regrouped with the
  rows you use most first): Formation Spacing; Auto-attack Ped ESP Hostiles; Pursue Hostiles and Pursue Gang Peds (EXP);
  When You Go Inside: wait at the door or patrol (EXP); Climb & Vault when stuck (EXP); and two new Weapons choices,
  Melee and Own Weapons.

### Fixed

- **Wear Their Look holds after the prison chapter**: from there on the game redresses Jason or Lucia from their
  saved outfits a moment after a look goes on, so their own face and body flickered back and Wear Their Look paused
  (reported on Discord, LarpCity and Vodka, chapters 1 and 2). The look is now written as the outfits the game keeps
  for them once all of it shows, and put on again if the game's refill came first. The first time a look is used in a
  session it takes 2 to 4 seconds. **Works in game** (Vodka, an early-chapter save: five looks on Lucia, one on Jason).
- **Revert and Restore Original Character bring their own face and body back**: with a look written as their outfits,
  rebuilding Jason or Lucia gave them the look's head and body again. Their own is now written back first, the same
  way, and the failsafe does it too and takes no restore point while a look is still held. **Works in game** (Revert
  from a look on Lucia and from a model).
- **Locations: the street beside a building, not its roof** (MaximiliumM, #84): towers included, and on the road beside
  it in a vehicle. A waypoint or coordinates on a roof still mean the roof. Checked in game on twenty buildings.
- **Walk-in hotels land at their door** (MaximiliumM, #84): seven of them, facing the door (in a vehicle, on the road
  by it).
- **Auto Drive follows the GPS route to the waypoint** (D-E-N-U, #229; chendaleiQ, #181), turns included, the way the
  game's own auto drive does. With no route, or driving off near the end, it falls back to the road by the waypoint.
- **Off-Road no longer rams the same wall until it gives up**: stuck twice, or 45 s without getting closer, it goes by
  road for the rest of the trip.
- **Auto Drive Speed while driving doesn't restart the drive**: the new speed goes to the running drive.
- **Put Clothes Back puts back everything Take Off Everything took off** (MaximiliumM, #83): story outfit clothes and
  pieces outside the catalog included (Lucia got 2 of 9 back before), after a restart too. **Works in game**.
- **Bodyguards carry the loadout you pick**: the game's loadouts give an NPC nothing, so every guard kept its own guns.
  Each loadout is now real weapons (Basic, Gunslinger, Heavy, Stealth), re-armed if the game takes them.
- **Bodyguards follow you again the moment a fight is over** (atatotata, #90): an Attack Aimed Target order is dropped
  once the target is far off or out of sight.
- **Attack Aimed Target and Recruit Aimed Ped work with aim assist** (atatotata, #90): lock-on counts, not only free aim.
- **Melee bodyguards close in and fight**: they walked behind their target and never hit it.
- **Super Punch throws on contact** (codeApe-7, #227): on the frame the hit lands, not half a second later. Slaps and a
  vehicle's every side count; grabs, takedowns, crashes and brushing past a car don't. **Works in game**.
- **Aim Assist works with the menu open**: shots fired with the menu open were left alone.
- **Theme pictures stay still while you scroll**: the description box keeps one height on each page, so a theme's
  picture behind the menu no longer jumps.

### Changed

- **ViceHook 0.20.0 in the zips** (was 0.15.0): ViceHook's newest release. Its log is written on a thread of its own,
  so heavy logging no longer holds up the game; a plugin that hangs or faults is named in ViceHook.log; and it no
  longer stays off at times under larp-more-better.
- **Back Up Your Shots with aim assist**: bodyguards join the fight of the ped you hit with lock-on aiming too.

### Known limits

- **Wear Their Look in a mission**: the look isn't written as the outfits the game keeps during a mission, so after the
  prison chapter it can still flicker back there; it holds again once the mission ends.

### Developer notes

- **Wear Their Look after the prison chapter** (`wearlook.cpp`, `failsafe.cpp`): the lab build's 0.1 s sampler showed
  the game refilling the lead's head, body and hair from the stored outfits 0.1 to 0.3 s after any landing, with what
  it read before the write. `ownLook` reads the look's own pieces once a session (a hidden ped of its model);
  `holdInRecord` waits until its head and all but two pieces are on for three reads, writes them with
  `wardrobe::keepInSave`, watches a second and goes again (up to 3 rounds). `<lead>_record` in `wear_look.ini` marks a
  look held there; `ownRecordBack` writes the lead's own model look 0 (head and body pieces only) the same way, up to
  4 rounds, before every rebuild, and `failsafe` calls it (`recordBack`) and refuses a restore point meanwhile
  (`recordHolds`). The watcher keeps the pieces learned for each look this session (`g_learned`), so a re-pick is still
  watched by its head. Build with `/DKEROSENE_NO_LOOK_RECORD` to leave the writing out. Lab builds also log the
  sampler, the record against what landed, and every put-back. The simulator checks the re-pick (0.13.5's watcher
  fails it); it can't play the game's refill, so the rest is checked in game.
- **No Restricted Areas (#290)**: `src/restricted.cpp` (35 detoured routines and 12 IsFriendly call sites, each one's
  bytes checked against 1.0.2.1 first, other threads held while the jumps go in), ported as written; the hooks now also
  come out in ViceHook's unload handler, or a hot reload found the old copy's jumps and gave up. Its sprint isn't in
  (#296 does it).
- **Sprint Indoors (#296)**: `src/indoor_sprint.inl` and `src/indoor_gait.inl`, as written. `util::onPluginUnload`, the
  shared unload handler, comes from it; No Restricted Areas and Drivetrain & Sound use it too. Simulator:
  `KEROSENE_SIM_INDOOR=1`, 28 checks.
- **Drivetrain & Sound (#211)**: 17 commits (+12,526 lines, 22 tests, `docs/DRIVETRAIN.md`), ported from 0.13.0:
  - the menu's closing d-pad / A / B press no longer reaches the game through the drivetrain's pad mask
    (`tests/pads/pads_test.cpp`);
  - a hot reload while driving keeps the gearbox's stock values (`Local\Kerosene.Drivetrain.<pid>`, `adopt` /
    `keepsRecord`), so the car isn't left stuck in one gear;
  - GCC 13 builds the tests and the simulator; SafetyHook and Zydis are compiled once into `build\safetyhook-0.7.0`;
  - its keys give way to Kerosene's hotkeys, and L, K and Y work only once Range & Splitter is on;
  - the PR's 22 tests pass, the simulator 929/0. VIper Manual Transmission (GPL-3.0-or-later) is credited as research:
    what's shared is the game's own data, the code is Daniel210191's.
- **Bodyguards (#90)**: 15 commits, reworked: the loadouts are catalog weapons given with `weapons::giveTo` after
  `weapons::clearGuns` (`_GIVE_WEAPON_COLLECTION_TO_PED` gives an NPC nothing on 1.0.2.1); arming runs on the worker
  fiber; `game::aimedPed(how, cone)` beside an unchanged `game::aimedEntity()`; auto-attack foes are plain foes, not
  orders; natives not checked in game sit in `KEROSENE_TRY` / `KEROSENE_EXCEPT`; rows keep their Remember Options names.
- **Super Punch (#227)**: the hit rules are `src/punch_rules.h` with their own test (run by `run_sim.sh`). Changed in
  the port: a street ped is `game::streetEntity` (`IS_ENTITY_A_MISSION_ENTITY` is true for every ambient ped in GTA VI,
  so none was ever knocked down), the knockdown's health is given back on whichever frame it drops, and vehicles come
  from a 24 m scan 5 times a second.
- **Wardrobe (#83)**: rebuilt on today's Wardrobe (17 conflicts with 0.10.1). Take Off Everything keeps
  `storySaveList()` as `<lead>_undressed`, and Put Clothes Back wears it through the saved-outfit path (`wearOutfit`);
  the Off rows are `<lead>_wearing_off`. The single combined row is left out.
- **Auto Drive (#229, #181)**: #229's way (`TASK_VEHICLE_DRIVE_WANDER` with flag `0x4000000` follows the GPS route) plus
  #181's recovery (`lostGps`: 45 s without getting 25 m closer, or driving off near the end); #181's route reader isn't
  taken. Speed changes use `SET_DRIVE_TASK_CRUISE_SPEED`. Simulator: `KEROSENE_SIM_DRIVE=1`, 36 checks.
- **Locations (#84)**: `streetBeside` asks for the nearest road node first (a street-level place stays put), asks
  `GET_SAFE_COORD_FOR_PED` again for up to 1.5 s while the navigation data streams in, and for towers asks at the road's
  height; vehicles get the road node. `locations_surveyed.txt` and `tools/gen_surveyed.py` as in #84. Simulator:
  `KEROSENE_SIM_TP=1`, 47 checks.
- **ViceHook 0.20.0**: upstream's v0.20.0 merged into `ACDevkit/vicehook` `larp-support` (9e98fa5, tagged
  `kerosene-vicehook-0.20.0` by the release script), which was v0.15.0 plus KEROSENE.md and nothing else; every other
  branch of ours is upstream already. `sdk\vicehook`: only `main.h` changed (50 new exports, none removed or changed),
  and every source compiles against it. `release_0.14.0_vicehook.cmd` moves the fork, builds the DLLs and puts them in
  `build\`.
- `ui.cpp`: the page's text size and description height are worked out once per page, not every frame.
  `docs/menu.json` regenerated: 679 pages. Every session of `run_sim.sh` passes.

### Pull requests in this release

- [#211](https://github.com/ACDevkit/Kerosene/pull/211), [Daniel210191](https://github.com/Daniel210191): Drivetrain &
  Sound. Thank you!
- [#296](https://github.com/ACDevkit/Kerosene/pull/296), [Daniel210191](https://github.com/Daniel210191): Sprint
  Indoors. Thank you!
- [#290](https://github.com/ACDevkit/Kerosene/pull/290), [artinMirzay](https://github.com/artinMirzay): No Restricted
  Areas. Thank you!
- [#90](https://github.com/ACDevkit/Kerosene/pull/90), [atatotata](https://github.com/atatotata): Bodyguards: follow
  fixes, loadouts, ESP auto-attack, pursuit, stations and climbing. Thank you!
- [#227](https://github.com/ACDevkit/Kerosene/pull/227), [codeApe-7](https://github.com/codeApe-7): Super Punch on
  contact. Thank you!
- [#229](https://github.com/ACDevkit/Kerosene/pull/229), [D-E-N-U](https://github.com/D-E-N-U): Auto Drive along the
  GPS route. Thank you!
- [#181](https://github.com/ACDevkit/Kerosene/pull/181), [chendaleiQ](https://github.com/chendaleiQ): Auto Drive's GPS
  route and its recovery (the recovery is in). Thank you!
- [#84](https://github.com/ACDevkit/Kerosene/pull/84), [MaximiliumM](https://github.com/MaximiliumM): Locations on the
  street, hotels at their door. Thank you!
- [#83](https://github.com/ACDevkit/Kerosene/pull/83), [MaximiliumM](https://github.com/MaximiliumM): Wearing Now's Off
  rows and Put Clothes Back. Thank you!

## 0.13.5-alpha (2026-12-18)

**The Workshop in the menu, Theme Studio to make your own theme, and addons that draw on the screen.**

<!-- highlights: The Workshop (Main Menu > Workshop): install, update and remove themes and addons from kerosene.gg | Theme Studio (Settings > Appearance): make your own theme in the menu and share it | Themes can style every part of the menu: shapes, pictures, GIFs, fonts, sounds and particles | Addons can draw on the screen, with hotkeys you change | For addon makers: addon API 1.3 -->

**The Workshop** (Main Menu > Workshop) is [kerosene.gg/workshop](https://kerosene.gg/workshop/) in the game: try a
theme on, then install, update or remove any theme or addon with one press. Only checked releases are listed, every file
is checked before it's used, and nothing goes online until you turn the Workshop on.

**Themes** can now style every part of the menu: corners, gradients, glows, pictures and GIFs, fonts, sounds and
particles. Make your own in Settings > Appearance > Theme Studio, or on the website's
[theme playground](https://kerosene.gg/docs/themes/#maker). Every key is in the
[themes guide](https://kerosene.gg/docs/themes/). Older themes look as they did.

**Addons** can draw on the screen (speedometers, minimaps, whole HUDs) as widgets you move, resize or hide in Settings >
HUD Widgets, and you change their keys in Settings > Hotkeys > Addon Hotkeys. Making one: the
[addons guide](https://kerosene.gg/docs/addons/) (addon API 1.3).

### Added

- **The Workshop (Main Menu > Workshop)**: Themes and Addons with Sort By (Popular, Newest, Recently Updated, Name), Tag
  and Search; each item's page with its picture beside the menu (the 0.13.0 card), what it is, its version and what's
  new, its size, its checks (Scanned, Reviewed, Open source) and its kerosene.gg page; Install, Update, Reinstall,
  Remove and Remove With Its Settings (Remove asks twice); Featured items on the Workshop's page; Installed and Updates
  (Update All); Check for New Items. Search All finds Workshop items, and `=` puts one on Favorites. docs/WORKSHOP.md.
- **Preview a theme**: Preview wears a theme while its page is open, without installing anything; leaving the page puts
  your theme back. An installed theme shows in Settings > Appearance > Theme as *Workshop: name*, and Use This
  Theme wears it.
- **Addons from the Workshop**: installed where their release zip puts them, as you would by hand (`HeavyWeight.asi`
  beside Kerosene.asi, `Kerosene\addons\heavy-weight\`, `Multi\settings.ini`; documents, source and licences stay
  out), started by Reload Plugins Now (or ViceHook's reload key). The first addon install reminds you addons are code. An
  addon you put in by hand is recognised by its file and shows under Installed; Let the Workshop Manage It takes it
  over. An addon made for the other Kerosene download (larp, or VIctory / darner) says so on its page.
- **Your settings are kept**: an addon's settings file you changed stays through its updates and through Remove
  (Remove With Its Settings takes it, and the addon's own folders).
- **Updates at the start**: a few seconds in, one small request (a 304 when nothing changed). Theme updates install
  themselves (Workshop Settings > Auto-Update Themes); addon updates wait on Updates unless Auto-Update Addons is on.
  Each item has its own Auto-Update switch.
- **Taken off the Workshop**: a version the Workshop revokes is switched off (an addon) or flagged (a theme) at the next
  check, with the reason, and its page recommends removing it.
- **Settings > Advanced > Workshop**: Workshop (off: no network at all), Check at Start, Auto-Update Themes, Auto-Update
  Addons, Show Addons, Picture Cache, Clear Cache, and what this build trusts. settings.ini: `workshop_*`.
- **The Workshop installs what an addon needs**: an addon's page lists what it requires and whether it's here
  (*Needs*), and *Install* (or *Update*) installs each required addon the Workshop lists and you don't have, and what
  those need. The game's list carries each addon's own id and requirement lines, read from its .asi.
- **Workshop themes carry their files**: pictures (`.png`, `.jpg`, `.gif`), font files (`.ttf`, `.otf`) and sounds
  (`.wav`, `.mp3`), each read through before a theme is listed. `kws inspect <theme.zip>` checks a theme's zip the
  way the Workshop will.
- **HUD widgets (Settings > HUD Widgets)**: everything addons draw on the screen, one widget per thing. Each has Show,
  Anchor (nine points of the screen), Horizontal and Vertical, Size (25% to 400%), Opacity, Hide While the Menu Is Open,
  Keep in Clean Recording Mode and Reset; while its page is open it's shown with a frame, even when its addon has nothing
  to show, so you can place it. Show HUD Widgets hides them all, Size of All scales them all. Kept in settings.ini
  (`hud_enabled`, `hud_scale`, `hud_widget.<addon>.<widget>`).
- **Addon hotkeys (Settings > Hotkeys > Addon Hotkeys)**: every hotkey addons add, under a heading per addon. Press a
  row, then a key (Ctrl, Alt or Shift too) or hold one pad button and press another; Esc leaves it with none, Right puts
  the addon's own back, Reset Addon Hotkeys puts them all back. Kept in settings.ini (`addon_hotkey.<addon>.<hotkey>`,
  only once you change one; an addon that isn't installed keeps its lines). A key or pad combo is never shared: an
  addon's default that's Kerosene's, ViceHook's or the emulator's, a Key Binding's or another addon's starts with none
  (the log says whose it is), and a key you pick that's taken is refused with whose it is.
- **Theme Studio (Settings > Appearance > Theme Studio)**: make and change your own theme in the menu.
  - **Starting**: Edit This Theme copies the theme you're wearing (a built-in one, a file, a Workshop or addon theme)
    into `themes\My <name>\`, with its pictures, fonts and sounds, and puts the copy on; the original never changes.
    New From Blank starts from Kerosene's own look; Duplicate Theme copies the one you're editing. Themes made in the
    Studio are listed on its first page, and wearing one opens it in the Studio as it is (no new copy).
  - **Pages**: Quick Look (Accent, Accent 2, Auto Colors, Selected Row Style, Rounded Corners, Font, Menu Size, Snow),
    Colors, Header & Title, Rows & Selection, Switches, Sliders & Lists, Text & Fonts, Pictures, Sounds, Size &
    Position, Frame & Effects, and Every Part (one page per part with every property it has: fill and gradients,
    picture, corners and which ones, border, glow, text, font, position, sizes, gap, opacity, and Reset). Every row's
    description names its key.
  - **The Color page**: Hue, Saturation, Brightness and Opacity sliders, Type a Color Code (#RRGGBB, #RRGGBBAA or R, G,
    B), Use Accent and Use Accent 2 (which follow the accent), None, Copy Color and Paste Color, Put It Back, and your
    last 8 colours. Colour rows show a small chip of their colour.
  - **Auto Colors**: the backgrounds, bars and text from your accent, in four styles (Dark, Deep Black, Tinted, Glass).
  - **Pictures and sounds**: lists of the files in the theme's folder (Open Theme Folder opens it in Windows); a
    picture's fit and opacity rows show once one is picked; Enter on a sound plays it.
  - **Live and safe**: every change shows on the next frame and the file is written a second after the last one (at
    once when the menu closes), with only the keys the theme sets, grouped like the pages. Undo and Redo (also Ctrl+Z
    and Ctrl+Y on any Studio page) go back up to 50 changes, a held slider counting as one; Reset This Page, Reset
    <part> and Revert All Changes go back to how the theme was when you opened it. A change made to the file by hand
    meanwhile is read back in.
  - **Export as Workshop Theme**: `Kerosene\exports\<name>-1.0.0.zip`, laid out like a mods folder
    (`Kerosene\themes\<name>\theme.ini` and the pictures, fonts and sounds its keys name), so it uploads as it is on
    kerosene.gg/workshop and installs by unzipping into a mods folder. Each export of a theme is the next version
    (1.0.1...); it sets `requires_kerosene = 0.13.5` when the theme uses this Kerosene's keys, and says when something
    is over the Workshop's limits. Open Exports Folder opens it.
  - **Particles page**: the particles, where, how many, speed, size, colour, direction, a picture of yours, and the
    animation's steps a second.
- **Theme Studio, Text & Fonts**: Header Font, Text Font and Small Text Font beside Font, and a Style row under each
  (Regular, Light, Medium, Semibold, Bold, Black, Italic, Light Italic, Bold Italic) once a font is picked.
- **Themes: every part of the menu styled**: every part (menu, banner, logo, title, crumb, panel, row, row_alt, select,
  indicator, disabled, scrollbar, thumb, desc, footer, search) takes the same properties as `<part>_<property>`:
  `_color`, `_top`/`_bottom` and `_left`/`_right` gradients, `_alpha`, `_image` with `_image_fit` (stretch, contain,
  cover, tile, left, right, center) and `_image_opacity`, `_radius` (one corner or four, 999 for a pill), `_border_*`,
  `_shadow_*` (size, colour, x and y: glows and drop shadows), `_text`, `_text_shadow`, `_text_size`, `_case`,
  `_height`, `_width`, `_padding_x`/`_padding_y` and `_visible`. `corner_radius` rounds the menu and every part that
  stands on its own; `menu_radius` rounds the menu, and every bar, stripe, line and picture in it, and the picture card
  beside it, follows its corners. `menu_color` / `menu_image` put one fill or picture behind the whole menu. Today's
  keys keep working and mean what they did (where two keys set the same thing, the new one wins), and a theme without
  the new keys draws exactly as before. data/themes/README.txt and kerosene.gg/docs/themes list them all, with recipes.
- **Themes: every control**: `select_style` (gradient_fade, solid, pill, outline, underline, glow, image) and
  `indicator_side` (left, right, both, none); headings (`heading_*`) and N/A rows (`disabled_*`); the arrows
  (`arrow_*`); switches (`toggle_*`, `toggle_on_*`, `toggle_off_*`: size, width, pills, each state's colour, ON / OFF
  hidden); sliders (`slider_*`, `slider_fill_*` with gradients, a knob with `slider_knob_*`); list boxes (`list_*`);
  badges (`badge_*`: pills, colour, text, size); notifications (`notify_*`); and `_margin` (rows as cards with gaps),
  `_size`, `_scale` (`title_scale = 1.3`), `_align` and `_text_offset` for every part.
- **Themes: fonts**: `font` for all text and `<part>_font` for one part: Segoe UI, Impact, three Bahnschrifts,
  Georgia (ViceHook 0.11.0 and later), Pricedown for the title, or a font file in the theme's folder or any font
  installed in Windows by name (ViceHook 0.15.0 or later). Text is measured in its own font, so it still fits.
  Groups: `font_headers` (banner text, titles, the path bar, headings; Pricedown there means the title only),
  `font_body` (rows, values, lists, switches, sliders, search) and `font_small` (description, key hints, tags,
  notifications); a part's own `_font` wins, then its group's, then `font`. A weight and italic after a comma
  (`row_font = georgia, bold`, `title_font = Title.ttf, black, italic`: thin to black, or 100 to 900) need
  ViceHook 0.15.0 or later (older ones draw the font as it comes); a word that isn't one is named in ViceHook.log.
- **Themes: where the menu is**: `menu_x`, `menu_y` and `menu_width` (a fraction of the screen, or pixels as on a
  1080p screen) and `menu_scale` win over Settings > Appearance's position and width while the theme is on;
  `selection_speed` and `open_fade` set how fast the highlight slides and the menu fades.
- **Themes in folders, import and variables**: `themes\<name>\theme.ini` with its pictures, fonts and sounds beside it;
  `import = <theme>` starts from another theme (its pictures found in its own folder, up to 4 deep); `$name = value`
  variables used anywhere in the theme. Saving the theme or one it imports applies it within a second.
- **Theme sounds**: `sound_nav`, `sound_select`, `sound_back`, `sound_toggle`, `sound_open`, `sound_close` and
  `sound_error` (WAV or MP3 in the theme's folder, ViceHook 0.14.0 and later) at `sound_volume`, with Settings >
  Appearance > Menu Sounds (on) and Menu Sounds Volume (80%). Kerosene's own themes have none.
- **Particles in themes**: `particles` = `snow`, `rain`, `sparks`, `bubbles`, `stars`, `confetti` or `image`
  (`particle_image`, a picture of the theme's), in the banner, over the whole menu or over the screen behind the menu
  (`particle_area`), with `particle_count` (up to 300), `particle_speed`, `particle_size`, `particle_color` and
  `particle_direction`. Every particle's place comes from the time alone, on the theme's clock (`animation_fps`, 20
  steps a second unless it says), so the overlay repaints at most that often for them. Theme Animations (below) turns
  them off.
- **Settings > Appearance > Theme Animations** (on): a theme's particles and animated GIFs; off, none of them move.
  Snow stays the Christmas snow alone (off by default, as since 0.11.1). settings.ini: `theme_animations`.
- **Themes: pictures on every part**: `<part>_image` (and its fit and opacity) works on every part now, the switches, sliders
  and their knobs, lists, tags, the scrollbar and its thumb, headings and N/A rows included, and the Studio's Every
  Part pages have a Picture row for each. Switches take three: `toggle_image` over every track (the knob on top), and
  `toggle_on_image` / `toggle_off_image` for the whole switch in that state (no knob drawn over it). **`backdrop`**, a new part: the whole screen behind the open menu
  (`backdrop_color = #00000080` dims the game; `backdrop_image` a picture or GIF over it). Nothing unless a theme asks.
  In the Studio: Pictures > Behind the Menu and Behind the Menu Color, and Every Part > Behind the Menu.
- **Animated GIFs in themes**: any picture key can be a GIF, and it plays (ViceHook 0.15.0 or later: ViceHook's
  `getImageInfo` and `drawImageFrame`). Left alone, ViceHook plays it at its own pace; with `animation_fps`, it steps on
  the theme's clock. Older ViceHooks show its first frame.
- **Neon Glass, a second example theme**: in Kerosene\themes, rounded and glassy, made with the new keys.
- **Theme playground on [kerosene.gg/docs/themes](https://kerosene.gg/docs/themes/)**: make a theme on the page (colours,
  shapes, fonts and their styles, a picture or GIF, particles, the backdrop) and download it, as a zip with its files
  when it has any; or drop a theme's folder, Workshop zip or files on *Open your theme* and see it drawn with its own
  pictures, GIFs, font files, particles and sounds, with every line Kerosene would skip listed beside it. The themes
  docs cover every key, font groups and styles, pictures on every part, GIFs and the backdrop.
- **Addon API 1.3: drawing**: `hud_create` (a widget: a size in units, an anchor, how often to draw, a draw function),
  `hud_remove`, `hud_set_visible`, `hud_set_size`, `hud_redraw`, `hud_get_info`; inside the draw function `draw_rect`,
  `draw_box` (fill, gradient, rounded corners, border, soft shadow), `draw_line`, `draw_lines` (round joins),
  `draw_poly`, `draw_circle`, `draw_arc` (gauges, pie slices), `draw_text` / `draw_text_ex` (eight fonts, alignment,
  wrapping, "...", shadow, outline), `measure_text`, `draw_image`, `draw_image_glow`, `clip_begin` / `clip_end` (round
  minimaps), `world_to_screen`; and `texture_load`, `texture_create` / `texture_update` (pictures from pixels),
  `texture_size`, `texture_release`, `font_load` (a font of pictures, Pricedown's format). Units are pixels of a 1080p
  window at 100%, so a widget looks the same at any resolution. Kerosene records each draw and shows it every frame,
  placed where the player put it: a widget drawn 10 times a second costs a tenth of one drawn every frame, and moving
  one never needs its addon. A draw that crashes counts as the addon's fault; its widgets, pictures and fonts go when it
  stops. Addon Settings > Limits: Max HUD Widgets (16), Max Textures (256). The Example Addon shows its counter on the
  screen. docs/ADDONS.md.
- **Addon API 1.3: hotkeys and input**: `register_hotkey` (a default key with Ctrl / Alt / Shift and a default pad
  combo; a callback on press, and on release and repeat if asked, or `hotkey_state` to poll; only with the menu closed
  unless `IN_MENU`, on foot or in a vehicle if asked, kept from the game if asked, off until the player picks a key if
  asked), `hotkey_remove`, `hotkey_set_enabled`, `hotkey_get_info` (the key and combo now, and their names: "Ctrl+K",
  "RB + Y", "R1 + Triangle" on a PlayStation pad), `add_hotkey_row` (the same row on the addon's own page); `key_state`
  (held, pressed, released, repeating; the mouse buttons too), `key_modifiers`, `text_typed` (what was typed, in the
  player's keyboard layout), `pad_state` (buttons with their presses and releases, sticks with a dead zone, triggers,
  Xbox / PlayStation / Nintendo, in use), `mouse_state` (pointer, movement in pixels, buttons, wheel notches),
  `mouse_in_hud` (the pointer in one of the addon's widgets: clickable widgets), `input_name`; `input_capture` (keeps
  the keyboard, the whole pad, the pad's d-pad, A and B, or the mouse from the game while called every tick, and lets go
  by itself a moment after) and `block_key`. While an addon has the keyboard, Key Bindings and other addons' hotkeys
  wait; its own and Kerosene's still work. Addon Settings > Limits: Max Hotkeys (32). The Example Addon has two
  hotkeys with rows on its page, shows its pause key in its widget (the pad's name when you play on one), and a typing
  box in its widget. docs/ADDONS.md has a section on it and a table of what each API version added.
- **Addon API 1.3: the game's events**: `KEROSENE_EVENT_PLAYER_SPAWNED` and `_PLAYER_DIED` (the player's ped and
  model), `_VEHICLE_ENTERED` and `_VEHICLE_EXITED` (the vehicle, its model, and whether in the driver's seat; exited
  names the car just left), `_WANTED_CHANGED` (stars now and before) and `_SAVE_STARTED` / `_SAVE_DONE` (the free-roam
  autosave), from Kerosene's own watch of the game, only while an addon subscribes, on any ViceHook; and
  `_MISSION_STARTED` / `_MISSION_ENDED` (game build 1.0.2.1, ViceHook 0.14.1 or later; ViceHook searches the game's
  scripts for them, a short hitch every few seconds, so an addon subscribes only while it needs them). The Example
  Addon's Events page lists them as they happen.
- **Addon API 1.3: named events**: `emit_event(name, json)` sends an event of the addon's own with any JSON (up to 32
  KiB, checked) to every other addon listening, at the next frame; `subscribe_named` listens to a name, a prefix
  (`"multiplayer.*"`) or everything, and `KEROSENE_EVENT_NAMED` brings the name, the JSON and the sending addon's id. An
  addon never gets its own back. They go out on ViceHook's event bus too, and with ViceHook 0.14.1 or later what ViceHook
  plugins and Lua mods send there comes in (with no sender), ViceMenu's `menu_opened` and `mod_loaded` included; the game's names, ViceMenu's and
  `kerosene.*` can't be sent. A chatty addon has its own queue (Max Queued Events x 4, at least 256) and gets
  `KEROSENE_QUEUE_FULL` past it, so it never crowds out the game's events. `json_get` (one value by its path,
  `"players.0.name"`, or a count with `#`) and `json_quote` (text made safe for JSON) save addons a JSON library. The
  Example Addon has Send a Hello Event and shows every named event with its sender. docs/ADDONS.md.
- **Addon API 1.3: Kerosene's events on ViceHook's bus**: `kerosene.menu_opened`, `menu_closed`, `effects_off`, `data_reloaded`,
  `teleported` (where, and whether water), `model_changed` (old and new), `clean_mode` and `addon_update_ready`, with
  JSON, for ViceHook plugins and Lua mods that aren't addons.
- **Addon API 1.3: services and dependencies**: `KEROSENE_ADDON_REQUIRES("io.x.lib >= 1.2", "? optional", "! rival")`
  exports the addons one needs (versions compared part by part, `^1.2`, pre-releases, `kerosene >= 0.13.5`), read
  before its init and by the Workshop. What a module scan finds starts together, dependencies first; an addon waits
  (the new *Waiting* state) while one is missing, switched off, failed, too old, a rival or waiting itself, with the
  reason in its own row, the log and one notification, and starts the moment it can. When one stops, the addons that
  need it stop first (their shutdown runs while it still works) and restart with it (`KEROSENE_INIT_DEPENDENCY`), and
  at the end addons stop in the reverse order they started. Services: `publish` / `call` / `call_reply` (JSON in and
  out, checked once and handed to `json_get` already read, codes of the service's own from 100, calls inside calls up
  to 16 deep, from jobs too; a fault is the provider's, never the caller's), `publish_interface` / `get_interface` for
  plain function calls, `has_addon`, `addon_info`, `service_info`, the built-in `kerosene.addons`, `kerosene.services`
  and `kerosene.version`, and `KEROSENE_EVENT_ADDON_STARTED` / `_STOPPED` / `_SERVICE_ADDED` / `_SERVICE_REMOVED`
  (what goes is told at once, what comes on the next frame). Addon Settings shows each addon's *Waiting*, *Get ...*,
  *Requires* and *Services* rows, and Limits has *Max Services* (64). docs/ADDONS.md.
- **Addon API 1.3: plugins and Lua mods call addons' services**: `kerosene.call` on ViceHook's event bus (`{"service", "args",
  "reply", "id"}`) runs a service and sends the answer back under the name given; Kerosene listens for it only while an
  addon offers one (ViceHook 0.14.1 or later). `kerosene.addon_started`, `addon_stopped`, `service_added` and
  `service_removed` go out on the bus too.
- **Addon API 1.3: the Workshop**: `KEROSENE_ADDON_MANIFEST` (an addon's id, name, version and API version, readable from the .asi
  without running it; Kerosene checks it against kerosene_addon_info), `get_workshop_info`
  (installed by the Workshop, listed, an update out or ready, taken off), `open_workshop_page` (an item's page in the
  menu), and `KEROSENE_EVENT_ADDON_UPDATE_READY`. The Example Addon shows them (More > Workshop); both examples have a
  manifest. docs/ADDONS.md.
- **Addon examples: Wallet and Bounties (examples\library-addon)**: the example of addons building on each other. Wallet is a library
  (your cash, as three services, an event and an interface, with `wallet.h` for the addons that use it); Bounties needs
  it and pays you when you lose the police.
- **Addon examples: API Test (examples\api-test-addon)**: two addons, `APITest.asi` and `APITestPartner.asi`, that test addon API 1.3
  to its limits. *Run All Automatic Tests* checks every call with good and bad arguments, each limit, JSON, named events
  between the two addons (a burst kept in order, a flood counted at the other end, the same hotkey asked for by both),
  services and dependencies (the partner is a small library API Test lists as optional: its services, an interface, a
  fault in one blamed on it, a service that comes and goes) and drawing with every call, badly too, inside a widget, and
  writes `Kerosene\addons\kerosene.apitest\results.txt` (455 checks). Its other pages are the in-game checklist: game events ticked off as they arrive, widgets with every
  drawing call, world markers and a clickable one, every kind of hotkey, live keys, typing, pad and mouse, keeping
  input from the game, the named events heard, and stress tests (20,000 shapes a frame, a 1024 x 1024 live picture,
  event floods, churning hotkeys, widgets and pictures) with the frame time, and a Services page. Its README.md has the
  checklist.

### Changed

- **ViceHook 0.15.0 in the zips**: ViceHook's latest release, with what themes' fonts and GIFs need.
- **Accent Color is now Theme**: Settings > Appearance's first row says what it picks, with Theme Studio under it. Key
  Bindings and Favorites made for Accent Color still find it.
- **A theme's mistakes are in ViceHook.log**: the keys it doesn't know, the values it can't read, and keys a later
  update draws, once per saved version of the file. Pictures in a theme can be JPEG, GIF or BMP too (the Workshop takes
  PNG), and the picture opacities take percentages (`banner_image_opacity = 50%`).
- **Vehicle Pictures and addons' pictures from pixels with every ViceHook**: where ViceHook can't take pixels from
  memory, each picture is written as a PNG into `Kerosene\cache\pictures` (emptied at each start) and loaded from there; new pixels go to its other file.
- **The update check's network code moved to src/net.cpp**, shared with the Workshop: the same one HTTPS GET through
  WinHTTP, now with a size limit on the answer (1 MB) instead of reading 64 KB and stopping.
- **Addon API: the update-ready event can be subscribed to**: an addon can subscribe to `KEROSENE_EVENT_ADDON_UPDATE_READY` (before, a type above
  `KEROSENE_EVENT_CLEAN_MODE_CHANGED` was refused).
- **Settings > Hotkeys and Key Bindings know addons' keys**: picking a key or pad combo an addon's hotkey has is refused,
  with the addon and hotkey named; the menu's pad-combo guard holds addons' combos back from the game too; Key Bindings
  wait while an addon's own screen has the keyboard.

### Fixed

- **A theme's frame and glow show**: `border_width` and `glow_size` were held to 0.3 like the sizes that are fractions
  of the screen, so Midnight Gold's 2 pixel frame and 10 pixel glow (and any theme's) were barely there. They're
  pixels now, 0 to 64 and 0 to 200.

### Known limits

- Themes: `_image_tint` is read but not drawn yet (ViceHook can't tint a picture). A
  rounded corner needs ViceHook 0.11.0 or later (an older one draws it square); a picture cut to a rounded box, or to
  its box (cover, tile), has an edge about 4 pixels soft (ViceHook's mask is a grid). Font files and fonts by name
  need ViceHook 0.15.0 or later, sounds 0.14.0; where ViceHook can't measure a font, Kerosene estimates its widths
  a little wide. Animated GIFs need ViceHook 0.15.0 or later too. Checked in game (17 Dec): the style
  engine, the controls and select styles, a folder theme importing Neon Glass with variables, Bahnschrift, rows as
  cards, the menu's place, live edits and every sound.
- Theme Studio: checked in game (18 Dec), and so are GIFs (a banner, switches) and fonts (a font file for the
  headings, weights and italic) (18 Dec). Its export, particles, the backdrop, pictures on every other part and
  Workshop themes with fonts and sounds: checked in the simulator, kws and the website's tests. Pricedown stays the title's letter
  pictures (no weights or italic). The Studio writes its theme's file again as you
  change it, so comments you add by hand there aren't kept (its keys are). Fonts by name need ViceHook 0.15.0 or
  later.
- Checked in game (17 Dec): API Test's automatic run passes (every call of addon API 1.3: widgets, drawing, pictures,
  hotkeys, input, events, services); the game's events and named events; and services and dependencies with Wallet
  and Bounties (start order, a bounty paid and a snack bought through Wallet's services, both stopped and back with
  Wallet's switch, Bounties waiting with the reason when Wallet.asi is out). The Workshop installing an addon with the
  library it needs is checked in the simulator, until a library is listed.
- Mission events need game build 1.0.2.1 and cost a short hitch every few seconds while an addon listens (ViceHook
  searches the game's scripts for them). With a ViceHook older than 0.14.1 (not the one in the zips) there are none,
  and plugins' and Lua mods' events don't reach addons. Save events are only the free-roam autosave: that's what ViceHook
  can see.
- Under larp, Vodka and SHADDER the game holds the mouse pointer in the middle of the window for looking around: an
  addon reads the mouse's buttons and wheel, but not where it points, until their cursor lock (F6) lets it go.

### Developer notes

- **tools/workshop/kws.mjs** (Node 18+, nothing to install): keygen (the signing key, its public half into
  src/workshop_keys.inc), server-key (the one-line value for the website's secret), inspect (an .asi's exports, imports,
  manifest and requirement lines), and a self-contained Workshop the simulator's tests publish from. `tools/workshop/test.mjs` is its
  self-test.
- **Simulator, HUD widgets**: a run of its own (KEROSENE_SIM_HUD=1, tests/sim/hud_test.cpp): an addon's speedometer, round minimap,
  world marker and wrapped notes; redraw rates and on-demand drawing, the addon's own switch, the menu, clean recording
  mode, every Settings > HUD Widgets row and its settings.ini line, pictures from pixels and files, a draw that crashes.
  ViceHook's newer overlay calls are the simulator's, written into the frame's drawing for render.py.
- **Simulator, addon hotkeys and input**: a run of its own (KEROSENE_SIM_INPUT=1, tests/sim/input_test.cpp): two
  addons' hotkeys by key, combination and pad combo; held, repeated and released; polled; paused; in the menu; defaults
  that clash; rebinding from Settings > Hotkeys > Addon Hotkeys and from the addon's own page, refusals and Right;
  settings.ini; key_state, typed text, pad and mouse, mouse_in_hud; input_capture and block_key, and the other addon's
  hotkey waiting meanwhile. tests/sim/run_sim.sh runs the HUD and input runs too.
- **Simulator, events**: a run of its own (KEROSENE_SIM_EVENTS=1, tests/sim/events_test.cpp) with a stand-in for
  ViceHook's event bus: on ViceHook 0.14.0 Kerosene subscribes to nothing there, even with addons listening to
  everything; on 0.14.1 only to what they ask for, and lets go when they stop; every game event and its data, named events between two addons (sender, patterns, never back to
  the sender, never twice when the bus hands them back), from a Lua mod, Kerosene's events onto the bus, refused names
  and JSON, the queue's cap, unsubscribing, an addon going away, and json_get / json_quote. tests/sim/run_sim.sh runs it.
- **Simulator, services and dependencies**: a run of its own (KEROSENE_SIM_SERVICES=1, tests/sim/services_test.cpp):
  start order in a module scan whatever the order found, every reason to wait, Addon Settings' rows, calls (replies,
  own codes, faults, nesting, the depth limit, from a job, in a dependency's init and shutdown), interfaces, the
  lookups and built-ins, the four events and when they come, a library switched off and on, a rival, a dependency
  installed later, a module gone, `kerosene.call` from a Lua mod, and the shutdown order; then examples\library-addon,
  built from its own sources, run the same way. The Workshop runs install an addon that needs a library.
- **Simulator, the API Test addon**: KEROSENE_SIM_APITEST=1 (tests/sim/apitest_test.cpp) builds examples\api-test-addon
  into the simulator as it is, both addons: every one of its checks must pass, before and after its stress tests at
  their biggest, and its by-hand pages are driven too. The simulator now knows when the player sits in the driver's
  seat of the car it gave them.
- **Simulator**: the Workshop runs (KEROSENE_SIM_WORKSHOP=1 and 2) against a test kerosene.gg
  (tests/sim/workshop_fixture.mjs): consent, browse, preview, a tampered file, installs, taking over a hand-installed
  addon, API 1.3, settings kept through an update and Remove, Update All, a replayed and a forged catalog, a
  revocation, removal, offline, and a second session. With KEROSENE_WEBSITE set, a third run installs the real addons
  from the list the website makes from its own listings. The simulator's FindFirstFileW finds files now, so theme files
  are listed there too.
- `update_vicehook.cmd` (`update_vicehook.ps1`) fetches ViceHook's official release into `build\` and refreshes
  `sdk\vicehook` (headers, `ViceHook.def`, and `VERSION`, which says which release it is); `source` builds it from your
  own checkout instead. `release.bat` refuses a ViceHook.dll or loader without ViceHook's version info.
- The website makes the game's list (its `src/lib/workshop/game.ts`, served at `/workshop/v1/`): it needs the signing
  key as the secret `WORKSHOP_SIGNING_KEY` (`node tools/workshop/kws.mjs server-key` prints it). Its Workshop admin
  shows what's in the game under Settings > In the game, and `/workshop/v1/status.json` says why a listing isn't.
  docs/WORKSHOP.md has the rules a release must follow to be listed.
- `tools/export_menu.sh` builds the simulator with `workshop_test.cpp`, `hud_test.cpp`, `input_test.cpp`,
  `events_test.cpp`, `apitest_test.cpp` and `services_test.cpp` too (it wouldn't link without them).
- `tools/addon_api_ref.py` holds the addon API's return codes, types, flags and constants once, and writes both their
  part of ADDONS.md and the website's `src/data/addonApiRef.ts`, so the two can't drift apart.
- A HUD widget's anchor that isn't a `KEROSENE_ANCHOR_*` is logged (it still starts at the top left). ADDONS.md and the
  header now say what `register_hotkey` does with a default it can't use (made without it, logged), that `#` on a string
  counts its bytes, and that JSON deeper than 64 levels isn't read.
- `addons.cpp` watches the game itself for the player, vehicle, wanted and save events (PLAYER_PED_ID,
  IS_PED_DEAD_OR_DYING, GET_VEHICLE_PED_IS_USING, GET_PLAYER_WANTED_LEVEL and ViceHook's autosaveRunning, once a frame,
  only while an addon subscribes to one). It must not subscribe on ViceHook's bus for them: on ViceHook 0.12.0 to
  0.14.0 any subscription there makes ViceHook look for the mission state twice a second by searching the script heaps
  (100 to 300 ms on 1.0.2.1), and the game stutters (seen in game on 2026-12-17, when Kerosene subscribed "*" at
  start). On ViceHook 0.14.1 and later (getHookVersion) it subscribes `mission_started` / `mission_ended` by name only
  while an addon wants missions, and `"*"` only while an addon has a named subscription, and unsubscribes when they
  stop. Addons' own events it sends on the bus while listening are remembered for 5 s, so the copy the bus hands back
  isn't delivered twice. Sending never subscribes.
- Services and dependencies (`addons.cpp`): load() marks an addon Waiting, and `resolve()` starts every waiting one
  whose requirements run, again and again until none can (at the end of the module scan: `addons::scanBegin`/`scanEnd`
  around instance.cpp's scan); an addon that ran before starts on a fresh record. `retire` unpublishes its services,
  tells the others at once, and stops the addons that require it (latest started first). `guarded` now counts the time
  of calls into other addons inside a call as theirs. The website reads each addon .asi's manifest id and
  `kerosene_addon_requires` (`asiFacts` in game.ts; its pack rules are 3, so every zip is read again) into the game's
  list as `addon_id` and `requires`; kws does the same, and refuses a requirement line Kerosene couldn't read.
  `Makefile.sim` and `run_sim.sh` build examples\library-addon as shared libraries for the services run
  (KEROSENE_SIM_EXAMPLES).
- `src/pixtex.cpp` (new): pictures from pixels from memory or through PNG files; simulator
  `KEROSENE_SIM_HUD=2` checks the file path (and reads its PNGs back).
- The style engine (`src/ui.cpp`): `Style g_styles[]`, one per `Part`, built by `buildStyles()` at the end of
  `applyTheme()` (today's keys first, mapped to what drawMenu drew, then the file's `<part>_<property>` keys through
  `splitKey`/`styleKey`/`styleResolve`, then `corner_radius`; heights and text sizes go back into `th::` for the rest
  of Kerosene). drawMenu draws every part through `drawBox` (`drawShadow`, `drawFill`, `drawPicture`, `drawBorder`) and
  `label`; a square box with a colour, gradient or stretched picture is the same `rect`/`vgrad`/`hgrad`/`drawImage`
  calls as before. Rounded shapes are polygons in window pixels (`RBox`, `outline`, `clipToBox`, at most 56 points),
  drawn with ViceHook's drawPoly; while the menu's column is drawn, `rect()` cuts anything reaching into a rounded
  corner to the menu's outline (`g_clip`). Pictures that need cutting go through a cached mask grid (`maskGrid`, the
  last 8, 512 x 512). The menu's layout is worked out before drawing, so the glow and the corners know this frame's
  height (the glow used last frame's).
- The Theme Studio (`src/studio.cpp`): its pages are dynamic menus whose rows write theme keys through `set()`, which
  keeps the spelling the theme already uses (`ui::themeKeyId`: `panel` and `panel_color` are one key) and writes
  today's colour keys as colours (they know neither `none` nor `accent`). The keys go to the theme engine with
  `ui::themeOverride()`, so `applyTheme()` builds the look from them instead of the file (the live reload leaves that
  file to the Studio, which watches it itself); `ui::themeValue()` gives what the theme in effect draws for any key
  (before text, size and menu scales, as the file would say it), so every row starts at what's on screen. Undo keeps
  whole key lists (50); a Studio page is built again when a change comes from elsewhere (Undo, Auto Colors, a reset:
  `g_gen`). The menu framework gained
  `Menu::swatch()` (a colour chip before a row's value) and words for a number row's value (`val()` on an integer or
  real row: Square, Pill, Auto, At Once).
- Particles (`ui.cpp`, `particles::draw`) are drawn in the banner, after the menu's last part (over the menu, inside its
  rounded outline) or before the menu's frame (the screen). Theme pictures go through `themeImage`, which asks
  ViceHook's `getImageInfo` once per texture and draws a GIF with `drawImageFrame` on `animHz()` when the theme sets
  `animation_fps` or Theme Animations is off (`settings.themeAnimations`); the snow's 20 Hz clock is `animHz()` now (20 unless the theme says). A
  Workshop theme's files: `themeFileOk` (`workshop.cpp`), `tools/workshop/themefiles.mjs` (kws, with a zip reader for
  `kws inspect`) and the website's `theme-files.ts` (its pack rules are 4, so every zip is read again); `neon-glass` is
  never in the game's list, like `midnight-gold`. The Studio's export writes a stored zip itself (`makeZip`, CRC-32,
  no compression library).
- `KEROSENE_SIM_THEME=1` draws every built-in theme, Midnight Gold, Neon Glass and test themes on six pages each and
  checks the new keys and the Theme Studio (133 checks: particles of each area, Snow and Theme Animations apart, the animation clock, GIF frames with
  and without `animation_fps` and with animations off, the Studio's export and its next version; and before, 114: the Studio's copy, live edits, the Color page, Undo and Redo
  by key, the file a second later and the same drawing read back from it, pictures, sounds, a part's gradient and
  Reset, Revert All, a hand edit, Duplicate and New From Blank; and before it 61: the controls, select styles, both indicator sides, a folder theme that imports
  another with variables, fonts, alignment and the menu's place, and every sound); `tools/theme_compare.py` compares two runs' drawings call by call (the built-in themes
  and Midnight Gold are the same as before the style engine, but for Midnight Gold's frame and glow, now their real
  size), and `tools/theme_render.py` draws a run's frames as PNGs with polygons and masks.
- Steps 2 to 4 of the Themes Revamp (`src/ui.cpp`): `select_style` presets and `indicator_side` are applied to the styles
  before the file's own keys (so `select_*` changes a preset); `drawValue` and `badge` draw switches, sliders, lists,
  arrows and tags from their styles (with no keys, the same calls as before); `TextScope` gives a part's font and
  text offset to `text()` (drawTextFont) and to `estW`/`fit`/`wrap` (getTextWidthFont, kept per text, or Segoe UI's
  advances times the font's width); `loadThemeFile` merges what a theme imports and `expandVariables` its `$names`;
  `watchTheme` watches every file a theme read; `menuX`/`menuY`/`menuWidth` (in core.h, also used by the Spooner
  panel and the notifications) give the menu's place; `playSfx` plays a theme's sounds through ViceHook's
  `audioPlay`/`audioStop`. A Workshop theme's file is `theme.ini` where it has one (`firstIni`).
- `tools/theme_keys.py` reads the parts, properties and keys from src/ui.cpp into `data/themes/keys.json`, which
  `tools/workshop/kws.mjs` checks theme uploads against (a theme with the new keys gets `min_kerosene` 0.13.5), and
  into the website's copy for its theme checker; `--check` says when either is out of date.
- `src/input.cpp` is new (addons' hotkeys and input); `ui` gives it the pad reading, the pad-in-use flag and typed text
  (collected on the keyboard handler's thread with ViceHook's keyToText, only while an addon asks for it).

## 0.13.1-alpha (2026-12-17)

**Jason and Lucia stay themselves across restarts, Wear Their Look holds and can be changed, and spawning works at every point of the story.**

<!-- highlights: Jason and Lucia no longer load faceless or invisible after a restart, and a broken load repairs itself | Wear Their Look keeps Lucia in the look's face and body, also when you switch looks | Change a look in the Wardrobe, with the weapon wheel or in the game's wardrobe, clothes included (#219, #238) | Wear Their Clothes: a ped's outfit on you, no model change | Wearing Now shows everything you have on, and keeps up | Become Jason or Lucia is the real character swap (#177, #187) | Restore Original Character brings back every piece | Vehicles, animals and model changes work in every chapter | Controllers work in the game's pause menu, map and photo mode again (#258, #251) | Fix Game Weather no longer lags (#255) | Notifications in the menu's look, warnings off by default | Confirmed support for vodka-rdna, larp-more-better and SHADDER | No stray animals or people after a slow spawn -->

A save made in another look no longer loads a faceless or invisible lead: the game's saves wait while your character
isn't themselves (and while you're a model, which a switch turns off), a restored look is kept for the save, and a load
that comes out broken repairs itself. Restore Original Character puts back every piece, and Become Jason or Lucia is
the real character swap.

Wear Their Look keeps Lucia in the look's face and body, also when you switch from one look to another, and a look can
be changed: in the Wardrobe, with the weapon wheel or in the game's own wardrobe, clothes included, with nothing of the
body going invisible. New: Wear Their Clothes puts the selected ped's outfit on you, and Wearing Now lists everything
you wear.

Confirmed support for vodka-rdna, larp-more-better and SHADDER: they most likely ran Kerosene already, and now the
installer and updater know each by name, their keys are checked against Kerosene's, and the menu says which one you're
on.

Also: no more stray animals and people after a slow spawn, notifications match the menu (warnings off by default),
features checked in game left EXP, vehicles, animals and model changes work in parts of the story where the game's
script couldn't create them, controllers and keyboards work in the game's own menus again, Fix Game Weather doesn't
lag, Take Off Everything stays off, Vehicle Pictures need no setting, and Search All no longer lands on About.

### Added

- **Confirmed support: vodka-rdna (VGLALALA's AMD fork of Vodka)**: it most likely ran Kerosene already (the same
  vodka.exe, launcher and keys as Vodka); now it's confirmed and named. Kerosene runs under it as under Vodka (menu on
  F4; F5 to F10 and [ ] are left to it, Alt+Enter isn't used). install.bat and install.sh find it (from its launcher's
  settings, `app.vglalala.vodka-rdna`, too), name it vodka-rdna (from its README), and remember it apart from Vodka;
  update.bat and update.sh find it the same way. Settings > Hotkeys > Emulator says "vodka-rdna (Vodka)". Checked
  against vodka-rdna 1.4.1.
- **Confirmed support: SHADDER (shadder6/SHADDER, a fork of larp)**: confirmed and named now. Its engine
  (`engine\shadder-v10-engine.exe`) loads every DLL in `engine\mods` itself, so install.bat puts Kerosene there with
  no loader (and takes out a larp loader left beside the engine, which would start ViceHook twice). install.bat finds
  it (its folder with Shadder.exe, or running), takes its folder, Shadder.exe, the engine folder or the engine dragged
  in, and remembers it; update.bat finds and updates it. Under SHADDER the menu is F4, clean recording F3, Ghost
  Observer F2, Noclip Home (F11 is SHADDER's borderless full screen), First Person F12, Spooner Mode F1; F5 to F11 and
  [ ] are SHADDER's own and can't be hotkeys. Settings > Hotkeys > Emulator says "SHADDER (larp)". Checked against
  SHADDER v10.0's engine and HOW-TO-PLAY.txt.
- **Confirmed support: larp-more-better**: confirmed and named now. It has larp's layout (bin\larp.exe,
  bin\larp-znver5.exe on AMD Zen 5, larp-launcher.exe) and a plugin loader of its own that loads `mods\` (and skips
  ViceHook's loader in bin), so install.bat puts Kerosene in `mods\` with no loader and moves out a loader an earlier
  larp-style install put in bin. install.bat and update.bat find it like larp and name it larp-more-better (from its
  BUILD.txt or README.md). Its keys are larp's plus Shift+F9, Shift+F10 and Ctrl+F12 (a bug bundle), so under it First
  Person is End, and Ctrl+F12 never counts as F12 for a hotkey. Settings > Hotkeys > Emulator says "larp-more-better
  (larp)". Checked against larp-more-better v0.6.3's larp.exe.
- **worldsmith shares the menu's pad combo**: worldsmith (worldsmithh's trainer, which SHADDER ships switched on) opens on
  RB + d-pad left too. With worldsmith.dll loaded and Kerosene's combo still the automatic one, Kerosene says so once
  (settings.ini `worldsmith_note`), with how to switch worldsmith off under SHADDER or give Kerosene another combo.
- **ViceHook 0.13.0** in both zips (upstream's release, plus `createTextureFromPixels` / `setTexturePixels`; 0.10.1 in
  0.13.0): plugins written for VISE or ScriptHook VI load too, crash reports, and the loader is upstream's own now.
- **Hold Saves While a Model (Restore Character (Failsafe), on by default)**: while you're a model, an animal or an NPC
  the game's autosaves wait until you're Jason or Lucia again, because a save made as someone else loads you in it
  (the faceless or invisible lead after a restart). Switched off, the game saves as usual, and Repair Automatically
  still puts a broken character right after the load. The notice when a save waits names the switch.
- **Change a look from Wear Their Look in the Wardrobe, and keep it (#219)**: a mask, glasses, a hat, jewellery, a
  bag or a hairstyle goes on over the look, and an accessory of the look (a chain, earrings) comes off it. The changes
  are kept with the look in wear_look.ini and go back on whenever the look does: after a restart, a load, the game
  dressing you again, or a repair. Jason's and Lucia's own wardrobe isn't touched. Clothes change too (tops,
  hoodies, trousers, shoes): the game hides the body under clothes only when it builds a look, so after each change
  the look is built again as a whole from everything worn (the game's own builder), checked piece by piece, and if
  the build can't hold a change the look goes back as it was with your accessories kept, and a reason (in game,
  hoodies added piece by piece over Sexyy Red's look had left parts of her body invisible). Take Off Everything
  takes only a look's accessories off. Put Clothes Back drops your changes and puts the look on as the game makes it; another look
  starts clean. Before, the Wardrobe refused anything while a look was on. Asked for in #219 by PizzaTimeLOL, and the
  Kerosene half of #238 by xFireFox27.
- **Wear Their Clothes (NPC Inspector > Clothing)**: puts everything the selected ped has on (clothes, accessories, hair
  and beards) on the character you control, whoever that is. You stay you: no model change, no respawn, and a look from
  Wear Their Look stays on (Sexyy Red on Lucia keeps her body; their clothes go over it, are kept with the look, and the
  look is built again once at the end so no part goes invisible). Their pieces go on one by one, each built for your
  body and taking the place of what it covers, then what they don't have comes off; hair is only replaced. A piece the
  game has no version of for your body is named in ViceHook.log and counted in the message. Put Clothes Back returns
  your own clothes. (The first build of this, in game, took the look off and ran the saved-outfit path, which needs
  catalog pieces, so a ped's own kit pieces left Lucia bare.)

### Changed

- **Notifications match the menu, and warnings are off by default**: Kerosene draws its own notifications now, in
  the menu's look (its description background, font and accent colour, a thin bar at the side, amber for a warning),
  instead of the loader's fixed one-line box. Up to four show at once at the bottom left, moved beside the menu when
  they would cover it; each fades in and out, a longer one stays longer (up to 10 s), the clock waits while the game
  is in the background, and a message repeated is counted (x3) instead of stacking. Messages that say something
  didn't work or can't be done are off unless **Settings > Appearance > Warning & Error Notifications** is on.
  ViceHook.log keeps every message either way.
- **Features checked in game are no longer EXP**: Take Off Everything, Character Looks (and Next Look), Saved
  Character Looks, Body Layers, Extra Pieces, Clothing for NPCs and spawned peds (NPC Inspector, Ped Spawner), Cash
  and Cash Amount, Remove All Ammo (Gamen0ut, #120), Unique Variants and Explosive Landing (Gamen0ut, #138). They show
  without Experimental Options. Still EXP until seen in game: BuckMe deposits, Stay Undressed, Dress Like Me / Dress
  Me Like This Ped, Body Shape, Copy Flags, Animal Controls, the densities, Peds Flee, No Random Police, Gravity,
  Nitrous, Fix Game Weather, the minimap blips and the rest marked EXP in the menu.

### Fixed

- **No more animals and people nobody asked for**: a spawn the game was slow to make (a fast PC gave it 300 frames,
  about 2 s at 144 FPS; or no room for one more ped with about 120 spawned) was given up on while the game kept making
  it, then asked for again through ViceHook's spawn and once more by the spawner's retry. When room came back, every
  one of them landed, uncounted and never deleted (in a report, the Florida Bobcats after Delete All Spawned). Now a
  create is waited for 12 s whatever the frame rate, one still being made is never asked for again, and if it lands
  later what it made is removed at once. The Ped Spawner says when the game may have no room for more people. Saved
  NPCs' hidden helper ped, used to learn a model's looks, is made under you as Wear Their Look's is, never beside you
  for a frame.
- **The menu's banner doesn't go striped and see-through**: Kerosene sized its drawing by whichever window of the
  game was in front, so with ViceHook's console or a dialog in front its colour bands no longer met on whole pixels
  and the game showed through between them, until the game was in front again. It now uses the game's own window, as
  ViceHook does, and the bands overlap by a pixel so no seam can show.
- **Long notifications aren't cut off**: a notification was one line in a fixed box, so a long one ran off the
  screen and out of its background. Text now wraps (up to four lines) inside a box sized to it.
- **Wear Their Look keeps Lucia in the look's face and body**: a report (0.11.1 and 0.12.1, Lucia, every NPC look, chapters
  1 and 2) had her own face and body flicker back while the NPC's clothes stayed, and Wear Their Look then went quiet.
  The watcher knew a look by where the game kept each of its pieces, and the game reuses those places: in game Sexyy
  Red's head and Cs Mandy's were at the same address, so after the game dressed Lucia again her own face could sit
  where the look's had been and still count as the look, or a new look had nothing of its own to watch ("0 head/body/
  hair pieces kept watch on"). Now it knows a look by what its pieces are (their item hashes), the look counts as on
  only with its own head, and the log says which pieces went and what took their place when the game takes it off.
  Switching from one look to another while the first is on no longer takes the outgoing look's pieces for the new one's.
- **The weapon wheel and the game's wardrobe work on a Wear Their Look look (#238)**: a mask, glasses or hat picked
  on the weapon wheel, or clothes from the game's own wardrobe, made the game dress the lead in their own outfit, and the
  look went back on without them (before 0.13.1 the lead simply turned back into Jason or Lucia). Now, each time the
  game has dressed the lead, what they wear is compared with its last dressing: a piece that's new was picked, and goes
  on over the look as a change to it (kept in wear_look.ini, built into the look as a whole when it's clothing); "none"
  on the wheel takes yours off again. A piece the look left on is never taken for a picked one, nor anything during a
  mission or when the game puts a whole outfit on (more than six pieces at once). Checked in game (a mask from the
  wheel on Lucia in Sexyy Red's look). Reported by xFireFox27, with PizzaTimeLOL (#219).
- **Vehicles, animals and model changes work at every point of the story**: in a report from chapter 3, every vehicle
  spawn and every change into a chimpanzee failed ("this script program has no vehicle task type"), ViceHook's own
  spawnVehicle too. The game's create calls take a type of the script they're called from, and ViceHook runs plugins
  in the one script calling PLAYER_PED_ID each frame, which there imports none of the create types. Now, when that
  script has no such type, a script program it imports (or the shared runtime nearly all of them import) is lent for
  that one call (the program field of the script's current frame) and set back at once, on the same thread: vehicles,
  peds, props and item gives go through. Checked in game with `spawn_borrow=1` in settings.ini (which lends on every
  create): a car, an animal and its weapon made through a lent program.
  Settings > Advanced > Diagnostics has a Spawning row (yes / lent / NO for vehicles, peds and objects), and the model
  counts there reach the number listed (a model listed twice counted once, so 327 / 327 / 362 looked unfinished).
- **Restore Original Character puts every piece back, and the body stays hidden under them**: in game, Jason came back
  from a look without his T-shirt and with his body showing through his trousers. His own T-shirt went back on, the
  game put the one of the outfit it keeps for him in its place, that one came off, and his own was never tried again.
  Now a piece that went on and was replaced is put back again, and when the way back puts pieces on or takes them off
  one by one, the character is built again as a whole from what they wear (the game decides what the body hides only
  then), with anything that build drops put back on. Checked in game.
- **Become Jason or Lucia in the Model Changer is the character swap (#177, #187)**: as Lucia, Story Characters >
  Become Jason made a copy of Jason's model (Become Them) or put his look on Lucia (Wear Their Look). The game, the
  story and the menu still took you for Lucia, Restore could only bring Lucia back, and Swap Character refused while
  you were the copy. Now Become Jason / Become Lucia, and a lead's own body in Choose a Model, swap you into that
  lead where you stand, whatever the Mode: from a model or an NPC back to your story character first, and a look of
  the other lead taken off. Swap Character works from a model too, and the swap tries a fresh switch once if the game
  doesn't hand control over at first. Someone already stuck as a copy gets out with Become Jason or Swap Character. The
  same first step broke Jason > Lucia > Mandy before character switching unlocks (#187): Lucia is now Lucia herself,
  so Mandy's look goes on her. Reported by Rypie109 (#177) and HACKDATESECK (#187).
- **Search All doesn't land you on About's rows**: searching the menu also searched Settings > About (credits, libraries,
  version), so a word like "search" or "look" could bring up a credit line. About isn't searched now; its own link still
  is. About itself lists only what powers Kerosene (ViceHook, the NativeDB, the name lists, the libraries and the research
  it learned from); contributors and issue reporters are credited in the changelog and `docs/CREDITS.md`.
- **RB, d-pad Left and their keys work in the game's pause menu, map and photo mode (#258)**: the game's pad filter
  lets go by itself 250 ms after Kerosene's last frame, as its other filters always did. Whatever your combo is (LB + B
  kept B, so you couldn't go back in the pause menu; RB couldn't switch the photo mode's tabs), its buttons reach the
  game's menus. Thanks to Paladin173 (#258, with mokkamokacaffe and jcnnik).
- **Two-button game actions aren't held back by a combo's button (#251)**: a combo's button pressed together with a
  button it makes no combo with (LB + RB, L3 + R3, a trigger) is the game's own press, so the game gets it at once,
  not up to the Pad Combo Window late. With the fix above, this covers #251 (Xbox Elite pad on Vodka: Focus, the
  map's waypoints, then the game's menus); reported by t0et0e, with GuitarFreak027 and thumpnail; not yet confirmed.
- **The keyboard's stand-in pad isn't swallowed by the combo guard**: larp and its forks turn keys into pad buttons;
  such a button (or one from a pad Kerosene can't read) is handed to the game while held, and a quick press as a
  tap. Only a pad Kerosene reads makes a combo.
- **A key Windows reads as held doesn't run the menu away (#260, #252)**: Windows can lose a key's release (Shift with
  a numpad key and NumLock on, #260), and then every program reads that key as held until it's pressed again. The
  menu scrolled or switched a row every frame by itself, even after a restart. Now a menu key already held when the
  menu opens isn't the menu's until it's let go, and one that has repeated for 8 seconds (a text box's too) stops
  until it's let go. A notification names the key ("Num 6 reads as held...: press Num 6 and let go once"). rxsvid
  found the cause of #252 that way: numpad 6 read as held by Windows itself. #260 by moyun157, with xrnrvn; the
  same symptom as #3 by P1nkz (the menu scrolling down as if Down were held).
- **Wearing Now is complete and keeps up (Wardrobe, NPC Inspector > Clothing)**: it lists everything the character has
  on, not only what the wardrobe holds: Kerosene's pieces, their own, a Wear Their Look look's, ones a mission or the
  game put on, and pieces the game builds into the body, which are shown but can't be taken off. It names who it is
  (Jason, Lucia or the ped), counts the pieces and the body parts, and rebuilds itself within a second when anything is
  put on or taken off, from anywhere, or the ped changes. Its count in the Wardrobe and Clothing pages is live too.
- **Fix Game Weather doesn't cause lag spikes (#255)**: with it on, Kerosene read the game's story table about 250 times
  twice a second (a memory check on every page of it), which costs milliseconds each time under Wine and showed as
  lag spikes while moving or driving on Vodka. Now it checks only the entries it looks at, trusts a page it has just
  seen for 2 seconds, reads the story at most every 5 seconds, and does its pass once a second. A season that keeps
  being put back (a save, another mod) is set at most 8 times in 10 minutes, since each set reloads the weather. A
  pass that takes over 3 ms is logged in ViceHook.log ("weather fix: a pass took ..."). When Timed Weather Ends
  Properly can't put its three bytes in (the code isn't 1.0.2.1's), it's tried once, not on every pass, which also
  logged each time. Reported in #255 by Eldrax2.
- **Jason and Lucia don't load without a head or body after a restart**: the game writes the outfit it holds for each
  lead into the save, and a look of another model loads before that model's files are in. So a save made in Wear Their
  Look or as an NPC's model came back faceless, headless, or invisible once a mask went on. Now the game's autosave
  waits while you're not Jason or Lucia, or while a lead has no head or body, and a Wear Their Look outfit is kept out
  of the save while it's written (it's back on a few seconds later). The same family as #149 (drako3333) and
  discussion #140 (j4n3dyn4m1t3). The calls that write a look into the outfits the game keeps for the save are from
  D-E-N-U's pull request #159.
- **A broken character is repaired by itself (Repair Automatically)**: when the lead you play has had no head or body
  for 8 seconds outside a mission, Kerosene restores them from the restore point, puts your Wear Their Look look back
  on, and says so. At most twice in 10 minutes; after that it stops and points to Restore Character. A suit (an animal
  costume, coveralls) counts as a body. Player > Model Changer > Restore Character (Failsafe) > Repair Automatically,
  on by default.
- **Restore Character lasts past the next restart**: Restore and the way back from a look fixed only the character on
  screen, and the outfits the game keeps for the save still held the broken look, so it came back at every start
  (Lucia faceless again after Restore). Now the restored look is written into those outfits too: the next save keeps it.
- **Body Layers and Wear Their Look don't fight over the character**: with both on, each put back what the other took
  off, every few seconds. Body Layers now leaves the character alone while a look of Wear Their Look is on, and a
  layer can't be taken off a look: the game filled the empty place from the lead's own record and their own face came
  back on the look (in game, Lucia's face on Sexyy Red's look after a load). If a change to a look ever lets that
  happen, the look goes on again with nothing taken off it.
- **Lucia in her own body counts as Lucia again**: once Change Model had put you in a lead's own body ("Lucia (Player
  Model)"), Kerosene listed that body as a model you became. From then on it never learned it as hers (a ViceHook.log
  line every 2 seconds) and could take her for someone else, which would also hold the game's saves. Jason's and
  Lucia's own bodies are never on that list now.
- **Take Off Everything works when the game keeps putting Lucia's clothes back**: on some saves the game put her
  top, trousers and necklace straight back ("3 put back by the game"), and Stay Undressed fought it until it gave up.
  Those pieces come from the outfit the game keeps for her. Now, when pieces come back, the outfit the game holds for
  her is cleared (Restore Story Outfit still brings it back), they come off again, and what she wears is written as
  the outfit the game keeps, so there's nothing left to fill them from. Stay Undressed does the same the third time,
  and so does Restore Original Character's way back. Put Clothes Back writes her dressed look back. Jason too.
- **Vehicle Pictures find the game's files under every layer, with no setting**: most layers don't run the game
  from its own folder, so the card told many players to set game_folder= in settings.ini. Kerosene now asks the
  running game: the files it has open and the ones mapped into it name its folder, whatever the layer (Vodka, larp
  and its forks, darner, VIctory...). Not found yet (the game hadn't opened its files): looked for again 30 seconds
  later. game_folder= still wins when set, and ViceHook.log says how the folder was found.

### Known limits

- **Which notifications count as warnings is read from their wording**: a message that says something couldn't,
  can't or didn't happen is a warning. A rare one worded otherwise can show with warnings off, or hide with them on;
  ViceHook.log keeps them all.
- **Some listed models aren't in this game build**: 45 of the 2540 listed peds and a few listed vehicles can't be
  spawned or become anywhere (the same for everyone). Lending a program for a create is checked in game by forcing it
  (`spawn_borrow=1`), not yet on a save that needs it.
- **The low FPS in #177 isn't reproduced**: the 1 FPS on Lucia's options and the FPS staying low after model changes
  didn't show in the simulator (Kerosene's work per frame is the same before and after five model changes and a
  restore, with nothing left in the world). The swap above takes away the state it came from. If it still happens,
  `perf_log=1` in settings.ini writes each part of Kerosene's time per frame to ViceHook.log.
- **Kerosene can't release a key Windows reads as held**: the game and other programs still read it as held (Shift
  stuck in the game, #260). Pressing that key and letting go frees it everywhere.
- **Undressed this way is what a save keeps**: when the game kept putting a lead's clothes back, Take Off Everything
  writes them undressed as the outfit it keeps, so a save made then loads them undressed. Put Clothes Back before
  saving. Not yet checked in game.
- **A save you make yourself in the pause menu isn't held**: made as another model, it can still load wrong. Repair
  Automatically fixes it a few seconds after the load. Holding the game's saves needs ViceHook 0.9.1 or newer; with an
  older one, only the repair works.

### Pull requests in this release

- [#159](https://github.com/ACDevkit/Kerosene/pull/159), [D-E-N-U](https://github.com/D-E-N-U): Wardrobe: Preview and
  Keep In Save. Not merged as it stands; its outfit calls (the one that copies everything a ped wears, and the ones that
  write a look into the outfits the game keeps for the save) are what `wardrobe::keepInSave` and the whole-look rebuild
  for clothes on a look use, written into Kerosene's own code.
- Fixes with no pull request, from issues: #258 (Paladin173, with mokkamokacaffe and jcnnik), #251 (t0et0e, with
  GuitarFreak027 and thumpnail), #252 (rxsvid), #260 (moyun157, with xrnrvn), #3 (P1nkz), #219 (PizzaTimeLOL), #238
  (xFireFox27), #255 (Eldrax2), #149 / discussion #140 (drako3333, j4n3dyn4m1t3), #177 (Rypie109) and #187
  (HACKDATESECK).

### Developer notes

- `pads.cpp`: the GameInput stub (`kStub`) checks `StubData::gUntil` (+80) before `gkeep` and `orBits`; `guardPad`
  renews it every call (`kGuardLapseMs`, 250 ms) and sets 0 when nothing is kept. The near `je done` (`0F 84`) makes
  room for it; the imm64 fields moved to 11, 39 and 53 (`kStubImm`; the older stubs keep `kStubOldImm`). 0.13.0's stub
  is `kStubV3`, told apart and replaced after a hot reload (its guard released first). Source: GNU as, intel syntax,
  in the comment above `kStub`; byte-for-byte checked, and run for real by `tests/pads/stub_exec_test.c` (12 checks:
  the guard's lapse with Kerosene's frames stopped; 0.13.0's stub fails 3 of them).
- `pads::layerButtons`: what the layer hands the game before the stub (its own `GetGamepadState`), as XInput bits;
  `ui.cpp` `layerOnly` hands on a guarded button only the layer has, counted from a press that starts that way (not a
  pad press the layer saw a frame first, not a combo let go on the pad before the layer).
- `ui.cpp` stuck keys: `g_keyStale` marks a key the menu leaves alone until its release (`onKeyboard`, or `g_down`
  false): the menu's keys held when it opens (`kMenuNavKeys`, pad buttons included), and a button's keyboard keys
  once it has repeated for `kRepeatMost` (8 s; a text box's repeat too). `stuckKeyName` names the menu's own keys for
  the notification, 3 s (`kStaleSay`) after.
- Simulator: KEROSENE_SIM_PADKEYS=1 has 82 checks (the keyboard's stand-in pad, a game's two-button press, Down held
  9 s, Num 2 held from before the menu opens).
- `failsafe.cpp` Repair Automatically (`autoTick`): a cheap `metaped::look` signature every 2 s, the full health read
  only when it changes; repairs after `kAutoAfter` (8 s) broken, at most `kAutoMost` (2) per `kAutoWindow` (600 s),
  never in a mission (`weatherfix::missionNow`); `repair_auto=` in restore_point.ini. `measure()` marks a costume
  piece (0x596DBAB8: animal suits, coveralls) as `Health::suit`, a body for `bodyOk`, but not a layer a restore point
  taken in it asks for (Jason's live look lists no body layers).
- `failsafe.cpp` save guard (`saveGuardTick`): ViceHook's `holdGameSaves` / `autosaveRunning`, found with
  `GetProcAddress` (looked up again every 5 s), renewed with `kHoldMs` (1.5 s) while there's a reason: another model,
  a lead broken or being restored, a lead not yet checked after a change (at most 20 s), or a Wear Their Look look on.
  For the last, a waiting save goes ahead with the leads' held outfit (`_SET_PERSCHAR_OUTFIT`) set to 0; it's put back
  3 s later, once `autosaveRunning` is false. A save waiting a minute for another reason is said once.
- `wardrobe::keepInSave`: writes a lead's look into the outfits the game keeps for the save, with the mirror natives
  of D-E-N-U's pull request #159 (Wardrobe: Preview and Keep In Save; `191BF9A5317725A0`, `F3C87E2F9F2FF6B1`, `C4A66B60B1AB2291`, `FE3B247C095DE5E5`,
  `8D7FC24751107432`, `01905CE10F8F2159`); SEH-guarded, off for the session after a fault. Called after Restore, the
  auto repair and Wear Their Look's way back.
- Wear Their Look changes (`wearlook.cpp` `Custom`, `<lead>_add` / `<lead>_off`): recorded by `wardrobe::wearOnPed` /
  `takeOffPed` / Take Off Everything through `wearlook::pieceOn` / `pieceOff` while the lead's look is on (never while
  `apply` puts it on); `apply` puts them back after `looks::wearFrom` with `wardrobe::dressOverLook` (never Body Layers'
  kept-off layers), then drops from what the watcher checks the look's head / body / hair pieces that went with them (2
  at most, never a head: more, and the look goes on again with nothing taken off it, logged "went with your changes").
  `setPiece` on a lead in a look dresses the look live
  instead of the wardrobe; `putBack` there is `wearlook::resetLook`. Simulator: the Wear Their Look section checks a
  piece on, put back with the look, off again, a look piece kept off, Put Clothes Back and a new session.
- Clothes on a look (`wearlook::bake`, `bakeInner`, `metaped::rebuild`): a change to a look's covering clothes
  (`wearOnPed`, `takeOffPed`, and `apply` for the saved ones) has the look built again as a whole: a collection from
  `_REQUEST_OUTFIT_COLLECTION` (F3C87E2F9F2FF6B1), the ped copied into it with 01905CE10F8F2159 (everything it wears:
  pull request #159's mirror), tied to the ped and built by the routines `metaped::dress` uses, the game's own completion
  putting it on. Checked after: every item that was on is on and a
  head is; `g_expect` is read again by category (a build makes new definitions). If not, `dropClothes` and the look goes
  on as the game makes it, with a notification. Take Off Everything removes the listable, non-covering, non-hair
  categories only; Stay Undressed switches off. Not yet checked in game.
- `wardrobe.cpp` `keepOffForGood` (Take Off Everything when `StripResult::returned` isn't empty, and Stay Undressed on
  the third return in a minute): `clearHeldOutfit`, `metaped::remove` of what came back and `keepInSave` in the same
  frame, then checked at 0.5 and 2 s; `g_keptBare` makes Put Clothes Back call `keepInSave` on the dressed lead.
  `wearlook.cpp` `exact()`: the same pieces back on the next pass calls `keepInSave` right after the removal. From the
  logs of "Can't remove Lucia's clothes" (0.13.0 and 0.11.1): the pieces that came back were the ones her story record
  builds her in. Simulator: pants the game keeps putting back on Jason, off for good, and Put Clothes Back.
- `vpreview.cpp` `findStore`: settings.ini game_folder=, then this process's handles (NtQueryInformationProcess class
  51, ProcessHandleSnapshotInformation; under Wine, which lacks it, handle values 4 to 0x20000), disk files only
  (GetFileType) through GetFinalPathNameByHandleW, then mapped regions (VirtualQuery, GetMappedFileNameW, device paths
  turned into drive letters with QueryDosDevice), then 0.13.0's places. Each file gives the folder above its `\data\`
  (else its own, climbed 4 levels by `storeUnder`); not found is looked for again after 30 s (`kLookAgain`).
- `game.cpp` `ownBody`: `player_story000_00` / `_01` (0x6B13B6B43F959856 / 0xFBF1DAE41545B75D) are Lucia's and Jason's:
  `storyModelMatch` answers 1 for them and `noteStoryModel` learns them even when `became_models` lists them; the
  "model you became" line is logged once per body.
- `wardrobe.cpp` `layersTick` returns while `wearlook::active()`; `wearlook::onMask` / `resume` put the looks back on
  after an auto repair.
- Simulator: the default run's failsafe section has the auto repair (timing, a suit, the limit, the look back on),
  the kept outfits, and the save guard (held, the held outfit 0 while the save is written and back after, held while
  broken, released after the repair).

## 0.13.0-alpha (2026-12-16)

**Customize Weapons, Vehicle Pictures, Search All, Favorites, every weapon in the game, an Item Spawner, text boxes that type like text boxes, and the game's own weather unstuck.**

Search All, at the top of the Main Menu (or / on any page), finds anything in the menu as you type: every option and
page by name, and vehicles, peds, weapons, places and animations, and you use what it finds right there. Favorites
keeps your own shortlist of up to 50 options and pages at the top of the Main Menu, and lists of your favorite vehicles,
peds, weapons, items, places and animations: = on any row adds it. And every
text box of the menu now types like any other: a held Backspace keeps deleting, there's a caret to move, and while you
type no key reaches the game, Kerosene's hotkeys or another mod (MFG Unlocker opened on Backspace). And Fix Game
Weather (World > Time & Weather) works around the launch build's stuck weather: the season follows your story out of
winter, and weather a mission left behind goes back to the weather cycle. Give Weapons now has every weapon the game
defines, read from its own item catalog: the ones no list had, the story versions, the hidden ones, and all 130 unique
variants (The Silver 1922, Nightmare KZ-59, Raul's 1922, FIB SM-69...), by category or by maker. And the new Item
Spawner gives you any of 1,627 items the game has, from its own catalog: every STAKS card, treasure, magazine, book,
note, membership, valuable and story item, so whatever you missed comes back without unlocking anything else (Missing
Only shows just what you don't have). **Customize Weapons** fits every part, finish, color and camo the game has on your
guns, the game's way (seen on the gun at once), with what each does to Handling, Accuracy and Range, the 639 builds
the game itself gives its guns, and each weapon's facts, and **Search Weapons** finds any gun as you type; **Saved
Weapons** and **Saved Loadouts** now keep up to 200 each, 1:1 like Saved Vehicles (the weapons and every part and
finish on them); Gamen0ut's **No Spread** and **No Recoil** come with it, with spread and bloom sliders from his
research. On a controller, the menu's combo (RB + Left) no longer reaches the game first, so opening the menu doesn't
put you in cover. And **Vehicle Pictures** shows each vehicle's own picture from the game beside the menu
as you scroll, read from your game's files: nothing downloaded or saved.

<!-- highlights: Customize Weapons: every part, finish, color and camo the game has, on 85 guns, seen on the gun at once (#195) | Game Builds: the 639 setups the game itself gives its guns, one press each | Saved Weapons and Saved Loadouts: 200 each, kept 1:1 with every part and finish | No Spread and No Recoil (Gamen0ut, #242), with spread and bloom sliders | Every weapon in the game: 130 from its own item catalog, 17 never listed before, by category or maker (#17) | Unique Variants: all 130 one-of-a-kind weapons, from The Silver 1922 to Raul's 1922 and the Cursed Knife (EXP) | Search Weapons: any gun as you type, in Give Weapons and Customize Weapons | Item Spawner: 1,627 items, every STAKS card, treasure, magazine and story item, and Missing Only for what you missed (#17) | Search All: the whole menu as you type, plus vehicles, peds, weapons, places and animations (/ on any page) | Favorites: 50 options and pages, plus your favorite vehicles, peds, weapons, items, places and animations (= on any row) | Vehicle Pictures: each vehicle's own picture from the game beside the menu, nothing downloaded | Fix Game Weather: the season follows your story out of winter, and weather a mission left behind lets go (EXP) | On a controller, RB + Left opens the menu without taking cover | Text boxes: hold Backspace to keep deleting, a caret, Ctrl+Backspace for a word, and typing reaches nothing else (not the game, a hotkey or MFG Unlocker) | Hotkeys for Search All and Favorites, and shorter, clearer descriptions across the menu | ViceHook 0.10.1 in both zips -->

### Added

- **Search All: the whole menu by name, as you type** (Main Menu, first row; / on any page; a hotkey of its own in
  Settings > Hotkeys, no automatic key; asked for by [Lenny4250gh](https://github.com/Lenny4250gh) in
  [#147](https://github.com/ACDevkit/Kerosene/issues/147), and [Gamen0ut](https://github.com/Gamen0ut)'s pull request
  [#200](https://github.com/ACDevkit/Kerosene/pull/200) had the same idea). The results follow every letter you type, and Up / Down (the d-pad) move
  through them without stopping: Enter uses the selected one, Esc stops typing and keeps the results to work with the
  menu's own keys. It finds every row and page of the menu by its name (in your language or in English), the pages on
  the way to it and, from three letters, words in its description; several words find rows with all of them ("instant
  repair", "police ignore"). A row found works right there, as on its own page: a switch flips, a number or a list steps
  with Left / Right, an action runs, and a page opens above the results (Back comes back to them). Right on an action,
  a page or a text row goes to it in the menu instead: its page, the row selected. It also finds **vehicles, peds,
  weapons, places and animations by name** (spawn, give, teleport, play right from the results), up to 15 of each with
  a row that opens that kind's own search for the rest, and **Look In** narrows it to the menu's options or one kind.
  The last 8 searches are listed when the box is empty (kept in settings.ini). = on a result adds it to Favorites. A row
  behind a link that sets something up first (a vehicle category, a saved outfit) is found by that link; clothing
  pieces aren't searched (Wardrobe > Search has them). Checked in the simulator (the menu indexed in about 10 ms: 1,338
  rows on 143 pages), not yet in game.
- **Favorites: up to 50 options and pages of your own, and lists of your favorite things** (Main Menu, second row,
  with how many you have; a hotkey of its own). **Things**: = on a vehicle, a ped or animal, a weapon, a unique variant,
  an item, a place or an animation, wherever its row is (its category, a search, Search All's results), puts the thing
  itself on Favorites, in a list of its kind (Vehicles, Peds, Weapons, Unique Variants, Items, Places, Animations,
  Weapon Setups), up to 200 of each. Each list's rows are made by that kind's own page, so Enter spawns the vehicle (Right:
  its versions), gives the weapon, adds the item, teleports to the place, plays the animation, spawns the ped beside you
  (Right becomes it); = there takes one off, Shift+Up / Shift+Down move it, Remove All empties a list. Kept in
  settings.ini as favthing.N, by the thing's own id (a model key, an item hash, a place's id), so they survive a
  language switch and a reorganized menu. **All Switches On / All Switches Off** turn every favorite switch on or off
  at once, each through its own page's code (the idea of [lemonteaau](https://github.com/lemonteaau)'s pull request
  [#103](https://github.com/ACDevkit/Kerosene/pull/103)). Favorites hold options and **pages**, any page at any depth (Player > Movement, a vehicle category, Settings >
  Hotkeys). Press **=** on any row of any page to add it, or on the row that opens a page to add the page; on any page,
  **Shift+=** adds the page you're on (its title then shows the favorite's mark). = (or Shift+=) again takes it off.
  Favorites > Add Favorite... does the same by going to a row and pressing Enter (Right on a page's row), for a
  controller. On Favorites each one works as on its own page: a switch flips, a number or a list steps, an action runs,
  a page opens (Back returns to Favorites); Right goes to it in the menu. A row behind a category or a saved item (a
  vehicle in Super, say) is reached as you would reach it, so Enter there spawns it. **Organize Favorites** moves them
  (or Shift+Up / Shift+Down on either page), gives one a name of your own, or takes one or all off, and says what each
  is (a page, a switch, a number, a list, an action). A small diamond in the accent colour marks a favorite on its own
  page, a favorite page by its title, and favorites in Search All's results. Kept in settings.ini by where each one
  is (the links from the Main Menu and its English name), so a language switch or a reorganized page doesn't lose it; one
  that isn't in the menu any more stays listed, dimmed, until you take it off. Checked in the simulator (two sessions:
  things from Search All and categories, spawned from their list, All Switches, 50 kept), not yet in game.
- **Text boxes edit like any other**: a caret you move with Left / Right (Ctrl: a word at a time), Home and End;
  Delete; **Ctrl+Backspace** and Ctrl+Delete take a whole word; Ctrl+A selects everything (what you type next replaces
  it), Ctrl+C copies and Ctrl+X cuts the text, Ctrl+V pastes at the caret; a long name scrolls to keep the caret in
  view. Characters come from your keyboard layout (Shift and AltGr symbols, accented letters) through ViceHook's
  keyToText; with an older ViceHook.dll, the US keys as before. Every text box of the menu has them: names, Spawn by
  Hash, every search. Checked in the simulator.
- **Search All and Favorites hotkeys** (Settings > Hotkeys): open the menu on Search All, typing, or on Favorites; the
  same key again closes it. No automatic key; a pad combo too.
- **Every weapon in the game** (Weapons > Give Weapons, issue #17). The list now comes from the game's own item catalog,
  which defines 130 weapons besides Unarmed; 0.12 read the game's weapon text table instead, so it showed 113 and
  missed every weapon that table doesn't name. New: a second H-AT launcher (a story version, a weapon type of its own),
  a second Binoculars, two more Shovels, a throwable with no name and twelve unnamed items of Unarmed's type. Each row
  shows the game's class ("Service Pistol") and says the gun's class, caliber, firing mode and maker and the game's own
  description, in your language where the game has it. 17 categories: Pistols, Revolvers, SMGs, Assault Rifles,
  Rifles, Shotguns, Sniper Rifles, Machine Guns, Launchers, **Special Guns** (flare gun, stun gun, speargun),
  Throwables, **Knives & Blades**, **Bats, Clubs & Tools**, **Sports & Toys** (the five golf clubs by their own names:
  Driver, Iron, Wedge, Putter, Mini Putter), **Gadgets** (binoculars, camera, flashlight, metal detector, gas can,
  fishing rod), **Story & NPC Versions** (EXP) and **Hidden & Unused** (EXP: no name and no shop in the game's files;
  they may do little in your hands). **By Manufacturer**: the 22 makers, each with its guns and their unique variants.
  Search All finds every one by name. Checked in the simulator (39 checks) and in game. The **Metal Detector** is shown
  grayed out (EXP): the game gives it, but won't put it in your hands from a menu, by either of its ways (only its own
  metal detecting does). Any other weapon that won't go in your hands now says so instead of a plain "given".
- **Unique Variants** (EXP; Weapons > Give Weapons): all 130 one-of-a-kind weapons the game has, by the weapon they're
  built on (51 of them): the 28 shop exclusives (The Silver 1922 at Big Shots, Nightmare KZ-59 at Rodgers Ranch, Star
  Spangled 556 at Phil's Ammu-Nation...), the two story signatures (Caminos Signature K17, Duval Signature ES9) and 100
  named for the people, gangs and agencies that carry them (Raul's 1922, Brian's 1922, Marabunta Grande KZ-59, FIB
  SM-69, IAA SMS-01, CPD Moreland 850, Francisco's LMG 6, Cursed Knife, Bae-Luxe's Bat...). Each is the weapon with a
  named part in its base slot. Kerosene gives the weapon, then books the part into the gun's own slot with the game's
  add request and fits it, as Customize Weapons fits a part; every step is in ViceHook.log. The weapons and the part go
  in (in game, 16 Dec); the gun keeps showing its standard look.
- **Item Spawner** (Spawner > Item Spawner, issue [#17](https://github.com/ACDevkit/Kerosene/issues/17) by
  [king-linxi](https://github.com/king-linxi); on Discord 3060ti): any item the game has, into Jason's or Lucia's inventory, so a
  collectible, card, magazine or story item you missed comes back without resetting the story or unlocking anything
  else. 1,627 items from the game's own item catalog, with its names and descriptions in your language, in 15
  categories: **STAKS Cards** (all 513, by who's on them: sports stars, comics, celebrities, each in its colors),
  **Treasures & Relics** (relics, doubloons, meteorites, the Ornate Pocket Watch), **Magazines & Comics**, **Books &
  Movies**, **Notes, Photos & Letters**, **Memberships & Passes**, **Valuables & Watches** (Novak and Crowex watches,
  rings, chains, data), **Story Items** (EXP: Lucia's Chain, the Bracelet for Lucia, the Old Band T-Shirt for Jason...),
  **Food & Drink**, **Health & Boosts**, **Tools & Lures** (lockpick, jammers, Key Cloner, parachute, lures),
  **Contraband & Cash**, **Hunting & Wildlife** (EXP: 211 animals, Ruined, Good or Pristine), **Supplies & Salvage**
  and **Hidden & Unused** (EXP: no name of their own). Each category shows how many you have of all it holds, each row
  whether you have it; **Missing Only** hides what you have, so what's left is what you missed. **Search Items** by
  name, an **Amount** for things that stack, and a link to the 130 **Unique Weapon Variants**. After each give Kerosene
  checks your inventory and says whether it landed. The game's collection (EXP): what you're given is also counted as
  found there when the game tracks it (**Mark Found in Collection**, once, never counted up twice), and **Register What
  I Have** does it for everything you already own; nothing else is unlocked. Only Jason and Lucia keep items. Search
  All and Spawn by Hash (a new Type, **Inventory Item**: by hash or name) find them too. **Works in game** (Vodka,
  1.0.2.1, 15 Dec): STAKS cards and a business card went straight into Jason's pockets, each row showing Have; checked
  in the simulator (40 checks). Giving works through the game's own purchase transaction, booked with no price: thank you to
  [ReSerendipity](https://github.com/ReSerendipity), whose pull request #223 (Add All to Wardrobe) found it and wrote the
  add-items call Kerosene uses, to [Gamen0ut](https://github.com/Gamen0ut), whose #236 (Fill Consumables) showed it filling
  the same pockets slot, to [badswine](https://github.com/badswine) (#131: the game's transaction takes any item, not just
  cash), to [Maxello1](https://github.com/Maxello1) (#122: loot through the inventory transaction), and to
  [realKarasu](https://github.com/realKarasu) (#98) and [AC-Storm-YT](https://github.com/AC-Storm-YT) (#125), whose
  BuckMe transaction it's all built on. None of those pull requests is merged here; their way of adding items is.
- **Customize Weapons** (Weapons > Customize Weapons; asked for by HassanHitman88 on Discord, with Gamen0ut's notes in
  [#195](https://github.com/ACDevkit/Kerosene/issues/195)): every part, finish, color
  and camo the game has for a weapon, on the weapons Jason and Lucia own, fitted the way the game fits them. 85 weapons,
  read from the game's own item catalog with its names in your language: each slot of a gun as a list (Magazine, Muzzle,
  Optic, Light / Laser, Barrel, Stock, Grip, Foregrip, Trigger, Iron Sights, Frame, Slide, Handguard, Magwell...), Left /
  Right to choose and Enter to fit it, with what each part does to **Handling, Accuracy and Range** (the shop's own
  numbers) and the gun's **Part Stats** with everything fitted. A part that needs another (the Duke 1922's lights need
  its Tactical frame) gets it fitted first. **Finishes**, region by region (Primary Frame, Secondary Parts, Details,
  Polymer and Wood Furniture, Camo & Pattern): every color (192 a region), coating, plating, wood stain, camo and
  pattern the game has, and each weapon's own finishes. **Setups**: Stock Setup, Best Handling, Best Accuracy, Best Range
  and Random Setup. **Game Builds**: the setups the game itself gives each gun (its gangs', cops' and other people's
  guns and the ones lying around the world): 639 on 63 weapons, read from the game's weapon data, named by their parts,
  Enter fits one whole. **About This Weapon**: class, maker, caliber, firing mode, magazine, most ammo, damage per hit,
  range and the shop's four bars, from the game's own weapon data. The 994 colors the game leaves unnamed are told apart
  by their real color ("Color 12: Crimson"). The gun's **Unique Variants** are linked from its page. Weapon in Hand and the guns you carry come first;
  Every Weapon lists all 85, and one you don't own can be given from its page. **Works in game** (Vodka, 1.0.2.1, 16 Dec:
  muzzles, magazines and finishes changed on the Vom Feuer VF-G1, seen on the gun at once). How: the game's own slot
  search names the part of the gun that holds each slot (a gun's own slot can hold several parts, each with slots of
  its own), the part is booked there with the game's inventory transaction (ReSerendipity's #223), or with the game's
  add request where the slot already holds a part (Maxello1's #122), and fitted; the gun is then put away and drawn
  again so it shows. It goes on every copy of the gun you carry (each Give Weapon adds a copy, and the one in your hands
  can be any of them). A finish goes into an empty finish slot; one already set stays as it is. Research:
  research/weapons/MODS.md.
- **Saved Weapons** (Customize Weapons > Saved Weapons, and Save This Weapon on any gun's page): up to 200 weapons
  kept 1:1, like Saved Vehicles and outfits: the weapon, its base part (standard or a unique variant) and every part and
  finish slot. Enter puts one back exactly, giving the weapon first if you don't have it; Right opens its page (Put It
  On, Overwrite, Customize It, Rename, Delete) and shows what's on it slot by slot; = puts it on Favorites. 10 slots to
  start, Add More Slots up to 200, Save Weapon in Hand As... over any slot. Kept in Kerosene\weapons_saved.ini; the
  Saved Setups of earlier 0.13.0 builds come over by themselves.
- **Saved Loadouts, 1:1** (Weapons > Loadouts): up to 200, each keeping every weapon you carry with its parts, finishes
  and unique variant, and the one in your hands. Equipping puts all of it back exactly; Save Current Loadout... and
  Save Current As... (into a slot you pick), a page per loadout (Equip, Overwrite With What I Carry, Edit in Builder,
  Rename, Delete), and the Builder saves back into its slot, keeping the parts of the weapons that stay. Kept in
  Kerosene\loadouts_saved.ini; loadouts.txt comes over by itself. When a part can't go in through the purchase
  transaction, Kerosene now asks the game's own add request, the way [Maxello1](https://github.com/Maxello1)'s pull
  request #122 found it (rechecked against 1.0.2.1 and signature-checked before use).
- **Search Weapons** (top of Give Weapons and of Customize Weapons): Search All opened on weapons only, typing at once:
  every weapon and unique variant to give, or every weapon that takes parts, each opening its Customize Weapons page.
- **No Spread and No Recoil** (Weapons > Bullets & Gun Modes, and Customize Weapons; by
  [Gamen0ut](https://github.com/Gamen0ut), pull request [#242](https://github.com/ACDevkit/Kerosene/pull/242); asked for by
  [wy2503240700-source](https://github.com/wy2503240700-source) in [#195](https://github.com/ACDevkit/Kerosene/issues/195)
  and [sshihabb007](https://github.com/sshihabb007) in [#214](https://github.com/ACDevkit/Kerosene/issues/214)): your bullets go where the crosshair points and its circle stays small while you fire; your aim doesn't climb.
  For whatever weapon you hold, written to the game's own weapon data and put back when turned off or when Kerosene
  unloads. Tested in game by Gamen0ut (Duke 556). New with them, from the fields his research mapped: **Spread**,
  **Bloom While Firing**, **Bloom per Shot** and **Bloom Recovery** as a share of the game's own value (0-300%,
  recovery to 500%), and Reset Gunplay. Gamen0ut's translations of both names (eight languages) and his research
  notes on the weapon stats block and the recoil patterns (research/weapons/NOTES.md) come with them.
- **Vehicle Pictures** (Settings > Appearance > Picture Previews, and on the Vehicle Spawner; on by default; asked for by
  [HACKDATESECK](https://github.com/HACKDATESECK) in [#182](https://github.com/ACDevkit/Kerosene/issues/182) and #183
  and [manyuedefuyun](https://github.com/manyuedefuyun) in [#185](https://github.com/ACDevkit/Kerosene/issues/185)): the selected vehicle's own picture from the game, beside the
  menu wherever its row is (a category, Search Vehicles, Search All, Favorites > Vehicles): the picture edge to edge,
  its name big along the bottom in Pricedown, its category and spawn code as small tags, the theme's accent lines, and
  each new one rising into place. The pictures are the game's studio shots from its Progress menu (278 of the 327 vehicles have one; trailers,
  trains and a few others don't, and the card says so). Nothing is shipped, downloaded or saved: Kerosene reads the one
  picture asked for from the game's own texture store as you scroll (data\ttdb\ui\ttdb_ui.ttpf, about 100 KB),
  decodes it in memory on a thread of its own (a few milliseconds, the game's frame untouched) and keeps the last 24.
  Needs this release's ViceHook.dll (it draws pictures from memory). The game's folder is found however the game runs
  (under Vodka, from its launcher's settings); settings.ini's game_folder= sets it by hand. The card is
  [kipavy](https://github.com/kipavy)'s, from pull request [#221](https://github.com/ACDevkit/Kerosene/pull/221) (a
  picture beside the Vehicle Spawner), and the idea of pictures for every vehicle [afkarxyz](https://github.com/afkarxyz)'s
  #151; the store's format from [bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs) (Ahmet Dedeler, MIT / Apache-2.0).
  All 278 pictures decode bit for bit as bcpack-rs does them (4 ms a picture, 11 for the 82 BCPack ones). **Works in
  game** (Vodka, 16 Dec).
- **Fix Game Weather** (EXP; World > Time & Weather > Fix Game Weather; off until you turn it on). Not Kerosene's
  weather rows, which already worked: the game's own weather on 1.0.2.1 is stuck, which Rockstar fixed in 1.0.2.2
  ("weather not changing for extended periods of time"). Read in the game's code: the season never moves (every save
  stays in early winter, the driest part of the year: nothing but a loaded save changes it), a weather a mission sets
  for a while stays for good (SET_WEATHER_TYPE always asks its timed change to stay, whatever the script asked) and
  stops the weather cycle until a script lets go, which most never do, and some hold times land a day or more ahead.
  With it on, in free roam only: **the season follows your story** forward (the five story points that start late
  winter, spring, late spring, summer and autumn), or **Season** sets one of the eight yourself and keeps it, saves
  included; **Let Go of Stuck Weather** hands a weather a mission or script forced and left behind back to the weather
  cycle, the game's own way (20 s after a mission, 30 s after a loading screen, 3 minutes otherwise, counting only while
  the clock runs); **Timed Weather Ends Properly** fixes the game's three bytes so a timed change stays only when the
  script asked (put back when it's off); holds more than a day ahead are cleared. Never during a mission, an activity
  or a scripted weather change, and never the weather you set in Time & Weather. **Let Go of Stuck Weather Now**, and
  rows for what's going on: Status, Season Now, Story Season, Weather Lock, Fixed This Session. 1.0.2.1 only: every
  address it uses is checked in the running game first (it says why if it can't run). Researched in the game's code
  with the published work of lowbit (ps5-gta6-weather), VI-Patch (ZiZc3, TaPiOn-, idarius), sov87 / maxdoorman
  (larp-weather-fix) and the larp authors. Checked in the simulator on a stand-in game image (30 checks), not yet in
  game: send ViceHook.log with research/weather/weatherfix_lab.run.txt if the weather still sticks.

### Fixed

- **Pad combos no longer reach the game first** (Settings > Hotkeys > Pad Combo Window): pressing RB + Left to open the
  menu used to put Jason into cover, because the game got RB the moment it went down. Now the buttons of every pad combo
  (the menu's, the hotkeys', Key Bindings') are kept from the game's pad reading as they go down. If the other button
  follows within 150 ms it's the combo and the game never sees either; if not, the button is the game's and reaches it
  at most 150 ms late (a tap still a tap, a hold still a hold). And a combo is now two buttons pressed together: RB
  held for the game and Left pressed later no longer opens the menu, so changing the radio in a car doesn't open it by
  accident ([#216](https://github.com/ACDevkit/Kerosene/issues/216), [#217](https://github.com/ACDevkit/Kerosene/issues/217),
  [manyuedefuyun](https://github.com/manyuedefuyun)). 0 ms turns this off (as before). Through the
  GameInput filter, so every pad and every layer that reads pads through it. **Works in game** (Vodka, DualSense, 16
  Dec: R1 + Left opens the menu with no cover).
- **Holding Backspace in a text box deletes on and on**, as in any text box (as [Gamen0ut](https://github.com/Gamen0ut)'s
  pull request [#202](https://github.com/ACDevkit/Kerosene/pull/202) does too): one character at once, then about 30 a
  second after 0.4 s (Delete, the arrows and a held letter repeat too). ViceHook passes a key to Kerosene once when it
  goes down and once when it comes up, never Windows' repeats, so a held key did nothing more: deleting a name meant
  pressing Backspace once per letter. Checked in the simulator.
- **Typing in a text box no longer reaches anything but the box.** The game already got no key, but another mod in the
  game that reads the game window's own key messages still did: under builds with MFG Unlocker, Backspace in a name
  opened it (the - key as Back was the way around it). While a box is open the key messages and the keyboard's raw input
  of the game window are now kept from everything behind Kerosene as well, and the keys held when it closes (the Enter
  or Esc that closed it, a held Backspace) stay kept until they're let go: the Esc that cancels a name no longer opens
  the game's pause menu, and the Backspace that cleared a search doesn't go back a page. Kerosene's hotkeys and Key
  Bindings already waited while you type. ViceHook's own console (`) and Reload Plugins (Insert) keys are ViceHook's and
  still work. Checked in the simulator (the forwarder in front of the game window's procedure isn't in the simulator),
  not yet in game.

### Changed

- **Shorter descriptions across the menu.** About 370 of the longest row descriptions were rewritten to say what the
  row does in a line or two (most under 130 characters), and a few that no longer matched the menu were corrected: a
  pad combo's buttons don't reach the game since the combo fix, and Key Bindings say so. A part slot's description
  lists each part's changes as H(andling) / A(ccuracy) / R(ange), an item group names four items and counts the rest,
  and a place's position note is one short sentence. Every language keeps its translation of the longer text until
  it's translated again.
- **ViceHook 0.10.1** (both zips): Kerosene's ViceHook is now upstream ViceHook 0.10.1 (where Kerosene's overlay, pad
  and version-info work went as pull requests #51 to #54), plus the loader for larp, Nerr and VODKA and
  `createTextureFromPixels` / `setTexturePixels`, which Vehicle Pictures draws with. From upstream it brings the menu
  above a borderless full-screen game under Wine's X11 driver (Linux: X11, XWayland, Gamescope; XandarNull's #60) and
  everything of 0.10.0. ViceHook.dll's Properties say 0.10.1 (0.3.5 before).
- **The Main Menu starts with Search All and Favorites**, above Player.
- **Settings, in the order you reach for them**: Appearance, Hotkeys, Key Bindings, Language, Remember Options, Experimental
  Options, then Turn Everything Off, Reset Kerosene, Advanced and About. Appearance starts with the theme, then where the
  menu sits and how wide, then what it shows: Picture Previews (new), the banner, Pricedown headings, snow, key hints and
  **NEW Tags** (moved here from Settings, with Mark All as Seen).
- **Give Weapons' categories are the game's own** (from its catalog, not the weapon groups): Heavy & Launchers is
  Launchers, Melee is Knives & Blades and Bats, Clubs & Tools, Tools & Other is Sports & Toys and Gadgets. Golf clubs
  are named by kind, not numbered. data/weapons.txt is the whole catalog, readable, without the calibers, makers and
  firing modes the text table had mixed in; the locale files lose their name keys for those.
- **Spawn by Hash knows inventory items**: a new Type, Inventory Item, and Auto finds the Item Spawner's 1,627 by hash
  or name (Add to Inventory gives one as the Item Spawner does).
- **/ and = are the menu's keys while it's open** (/ Search All, = add or take off a favorite; Num / and Num + too), kept
  from the game like the menu's other keys. A hotkey you've put on one of them still wins.
- **Every hotkey where you use it, and = can be changed**: Settings > Hotkeys has a new one, **Add / Remove Favorite**
  (= until you pick another key, and it takes a pad combo too, so a controller can add favorites from any page; with
  Shift it's the page you're on), and lists them in the order they're used (the menu, Search All, Favorites, Add /
  Remove Favorite, Noclip, First Person, Spooner Mode, Ghost Observer, Clean Recording, the teleports, Auto Drive,
  Vehicle Jump, Restore, ViceHook's reload), each row saying what it does. Each feature's own page now has its hotkey
  row too (Enter picks the key or pad combo, Right clears it): Favorites (Favorites, Add / Remove Favorite and Search
  All), Spooner, Noclip, First Person, Creator & Freecam (Ghost Observer, Clean Recording) and Teleport (Waypoint, Undo
  Teleport), as Auto Drive, Vehicle Jump and Restore Original Character already had.

### Pull requests in this release

None of these is merged as it stands; what each one gave 0.13.0, and how. Each one (but #98, whose commit came with
0.12.0) has a commit of its own just before the release commit, holding its lines of 0.13.0, with its author as
co-author (the release commit adds the rest); Settings > About credits them all:

- **Code carried into Kerosene** (adapted, with credit in the code):
  - [#223](https://github.com/ACDevkit/Kerosene/pull/223), [ReSerendipity](https://github.com/ReSerendipity): the
    add-items call through the game's purchase transaction (`wallet::addItems`, unchanged), behind the Item Spawner and
    every weapon part.
  - [#242](https://github.com/ACDevkit/Kerosene/pull/242), [Gamen0ut](https://github.com/Gamen0ut): No Spread and No
    Recoil (the code, its translations into eight languages and its research notes).
  - [#122](https://github.com/ACDevkit/Kerosene/pull/122), [Maxello1](https://github.com/Maxello1): the game's add
    request with its parent and slot named (`wallet::addItemAt`), which fits a part into a slot that holds one already.
  - [#221](https://github.com/ACDevkit/Kerosene/pull/221), [kipavy](https://github.com/kipavy): the picture card
    beside the menu, where it sits and its frame (the glow, accent bar and border); the card shows the game's own
    picture, where #221 loads a folder of pictures and spawns a turning preview car.
  - Built on the transaction builder carried in 0.12.0 from [#98](https://github.com/ACDevkit/Kerosene/pull/98)
    ([realKarasu](https://github.com/realKarasu)) and [#125](https://github.com/ACDevkit/Kerosene/pull/125)
    ([AC-Storm-YT](https://github.com/AC-Storm-YT)); #125's reading of how many a slot takes is what tells a full slot
    from a free one.
- **Ideas and findings, done in Kerosene's own code**:
  - [#200](https://github.com/ACDevkit/Kerosene/pull/200) and [#202](https://github.com/ACDevkit/Kerosene/pull/202),
    Gamen0ut: a menu search, and text boxes that keep deleting while Backspace is held (Search All and the text boxes
    do the same).
  - [#236](https://github.com/ACDevkit/Kerosene/pull/236), Gamen0ut: the purchase transaction filling the pockets slot,
    the proof the Item Spawner needed.
  - [#131](https://github.com/ACDevkit/Kerosene/pull/131), [badswine](https://github.com/badswine): the game's
    transaction takes any item, not just cash.
  - [#103](https://github.com/ACDevkit/Kerosene/pull/103), [lemonteaau](https://github.com/lemonteaau): Favorites' All
    Switches On / Off.
  - [#151](https://github.com/ACDevkit/Kerosene/pull/151), [afkarxyz](https://github.com/afkarxyz): a picture for
    every vehicle (Kerosene reads the game's own instead of shipping any).

### Developer notes

- `items.cpp`'s give (0.13.0): the game's own purchase transaction without a price, `wallet::addItems` from
  ReSerendipity's pull request #223 (Add All to Wardrobe), as Gamen0ut's #236 (Fill Consumables) uses it for the same
  pockets slot; carried unchanged in `wallet.cpp` (whichever of them lands first, the other drops its copy).
  VI_GIVE_ITEM_TO_PED_ASYNC only reaches the weapon inventory (its submit, 0x2EE4C60, is the weapon inventory's) and stays as the last
  try. research/items/CATALOG.md has the natives read on the way.
- `spawn.cpp`: `vspawn::giveQuantity` (0.13.0): VI_GIVE_ITEM_TO_PED_ASYNC's block as the game reads it (0x192DA80): +0x18
  is a quantity mode (1: exactly +0x1C), not a count; the old "count | -1 << 32" asked for -1 of an item. Used by the
  Item Spawner and the unique weapon parts; weapons and clothing keep their tested give. research/items/CATALOG.md.
- `items.cpp` (0.13.0, #17): the Item Spawner. `tools/re/gen_items.py` writes `src/items_catalog.inc` (kItemCats,
  kItemGroups: the card subjects and animals, kItems: hash, category, flags, group, name, description), `data/items.txt`
  and the `name.item.*`, `name.item_desc.*`, `name.item_group.*` keys of every locale from the game's text tables, from
  the same catalog_sp.zmt inputs as gen_weapons.py. Gives with `vspawn::giveItem`; what you have is `inv::counts`, one
  walk of your character node and the inventory's top level. The collection: `_COLLECTABLE_GET_CATEGORY`,
  `_GET_NUM_FOUND`, `_INCREMENT_NUM_FOUND` (read in the executable: research/items/CATALOG.md). Lab: `items` (what the
  collection tracks, the records you have against `_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID`), `igive HASH
  [mark]`. Simulator: KEROSENE_SIM_ITEMS=1 (`items::simGive` stands in for the game's give task).
- `inventory.cpp` (0.13.0): the inventory walk (recOf, childOf, rootOf, characterNode, findUnder, findMine) moved out of
  weapons.cpp into `namespace inv`, shared by the weapons page and the Item Spawner; `inv::counts` is new.
- `hashspawn.cpp`: a ninth Type, Inventory Item (kItem), appended so Recent's saved numbers keep their meaning.
- `weapons.cpp`: the catalog. `tools/re/gen_weapons.py` writes `src/weapons_catalog.inc` (kCatalog: hash, category,
  name, model, class, maker, caliber, firing mode, description; kVariants: mod, gun, slot, name, shop, description) and
  `data/weapons.txt` from catalog_sp.zmt (items.json from cat.py, cat_sp.json from dec.py) and the text tables, and the
  `name.weapon.*`, `name.weapon_desc.*`, `name.weapon_label.*` keys of every locale from each language's own text
  (the old non-weapon keys go). `src/weapons_default.inc` is gone. research/weapons/CATALOG.md has the audit (the 17,
  the categories, the unique variants and their slots, DurtyFree's 112 weapon types as a cross-check). Unique variants
  (`giveVariant`): the gun, then the part with VI_GIVE_ITEM_TO_PED_ASYNC (to the character, then to the gun: the block's
  GUID, `vspawn::giveItemRawTo`), found anywhere in the character's inventory
  tree (from the wallet up to the root, then down, as the wardrobe reads it) and put on with
  `_INVENTORY_EQUIP_ITEM_WITH_GUID` in the gun's slot; the log says where the game filed it. `_ADD_INVENTORY_ITEM_TO_PED`
  (0xCB938A84ADA7AA53) faulted in game on the first test and the game hung: not used.
  Lab: `wcat`, `wvar MOD`. Simulator: `KEROSENE_SIM_WEAPONS=1` (the catalog with one hidden item refused, a part
  found under another item and put on, a part that never arrives).
- `weaponmods.cpp` (new): Customize Weapons. `readGun` takes the gun's copies (`gunCopies`: every Give Weapon adds one)
  and walks each one's tree three levels down, keeping each part's parent and the slot of the gun it hangs from
  (`Part::rootSlot`); `inUse` counts what hangs from the gun's own slot. `fit` asks `wallet::slotOwners` which part of
  the gun holds the slot, books the part there with `wallet::addItemTo` (6 when the slot is full: then
  `wallet::addItemAt`), equips it with `_INVENTORY_EQUIP_ITEM_WITH_GUID` and takes the old one off; a set finish slot
  is said at once ("finishset"). `onEveryCarriedCopy` runs a fitting on every copy in the locker's gun slots
  (`7A78C04D`, `B0D77466`, `1D2757A5`); `redraw` puts the gun away and draws it again once a fitting ends. Kits
  (`WEAPON:BASE:slot=part,...`) are what Saved Weapons (`weapons_saved.ini`) and Saved Loadouts (`loadouts_saved.ini`)
  keep; the first builds' `wsetup.N` and `loadouts.txt` come over once. Gunplay scales the stats block's +0x24 / +0x50 /
  +0x58 / +0x5C from the game's values, kept and put back as No Spread's. Catalogs: `src/weapon_mods_catalog.inc`
  (`tools/re/gen_weapon_mods.py`) and `src/weapon_info_catalog.inc` (`tools/re/gen_weapon_info.py`: facts, Game Builds,
  color tones; research/weapons/DATA.md). Lab: `wtree`, `wpart PART [SLOT]`. Simulator: `KEROSENE_SIM_WMODS=1` (53
  checks: fitting, needs, finishes, setups, Game Builds, About, saved weapons and loadouts, Search Weapons).
- `wallet.cpp`: `addItemTo` matches the slot search's owners against the parent with each 64-bit half's words swapped
  (the search writes GUIDs that way), never another owner, and returns 6 for a full slot; `slotOwners` lists the owners
  offered for an item (in the records' layout) with how many each takes; `addItemAt` is Maxello1's #122 add request
  (the request layout checked by a static_assert, ten code signatures checked before the first use, the inventory's
  mutex held round it).
- `pads.cpp`: the GameInput stub (v3) also ANDs every reading's buttons with `gkeep` and ORs in `orBits` until `orUntil`;
  `guardPad` sets them, `giBits` turns XInput bits into GameInput's. A 0.12.x stub found after a hot reload is replaced
  as 0.11's was. `tests/pads/stub_exec_test.c` runs the stub's bytes on x64 (gcc, ms_abi). `ui.cpp`'s `padGuard`
  decides per button (pending, passed on, combo) every frame; `comboPressed` wants the second button within
  `pad_combo_window` (settings.ini, ms, 0 off) of the first. Simulator: `KEROSENE_SIM_PADKEYS=1` (59 checks).
- `search.cpp`: `search::openIn(source)` opens Search All on one kind, typing; a source added with `inEverything` false
  (Customize Weapons) is reached only through Look In.
- `build.bat` keeps the compiler's output in `build\cl.log`.

- `weatherfix.cpp` (new): Fix Game Weather. 19 addresses of 1.0.2.1's weather state, each checked against the
  instruction that uses it (`kRefs`) after the PE timestamp; the season through native 0xA1AFF1EBFAAD1345 with the
  names read from the game's season tables; the story's season from the game's condition set (linear probing, as
  0xFCE80); the 3-byte patch at 0x3E95141 checked with the code round it and put back on DllMain detach.
  `weather::owned()` tells it Kerosene's own weather is in force. Lab: `wfix`, `wfixgo`. Notes:
  research/weather/FIX-NOTES.md. Simulator: `KEROSENE_SIM_WFIX=1` maps a stand-in image (weatherfix::testUseImage).
- `weather.cpp`: Snow on the Ground, in lab builds only (`build.bat lab`: KEROSENE_LAB; or KEROSENE_SNOW_GROUND)
  until it's seen working in game. The fallen snow renderer at image+0x92E32C8 (research/weather/SNOW-NOTES.md): its
  coverage type (+0x220) set to 2, its three constant buffers (+0x2A0) pointed at winter's, its CFallenSnowData items
  (+0x230) changed, the per-frame temperature skipped (+0x810, +0x808), the coverage texture slot (image+0x9165038,
  empty: the 1x1 black default image+0xA958670 drawn) given the engine's 1x1 white (image+0x9DD6F30); all put back on
  Off and on DllMain detach, thirteen code signatures checked first. Checked in game on 15 Dec (Vodka, darner): every
  value set as meant, and still nothing lies on the ground. Its rows (Snow on the Ground, White Christmas, Snow Cover
  Settings), Snow's Whiteout and ground snow under Snow and Snow Day are left out of a release build, which has Snow as
  0.12.1 had it. Lab: `wfallen`, `wfset`, `wground`. Simulator: eight stand-in items (`weather::testFallen`), built
  with -DKEROSENE_SNOW_GROUND; a plain build checks the release's Time & Weather.
- `ui.cpp`: the text box keeps a caret (a byte offset on a UTF-8 boundary) and a select-all flag; `textInputFrame` takes
  each key pressed this frame, then repeats the last repeatable one while `g_down` holds it (0.42 s, then every
  0.033 s, at most three a frame). Characters from ViceHook's `keyToText` (GetProcAddress), else `charFor` (more US
  punctuation now). `kTextMax` is 40 characters, not bytes; the clipboard keeps any printable text (UTF-8). A live text
  box (`ui::textInputLive`, Search All) types into the page's search field (`Menu::search`, drawn in the breadcrumb bar
  with a caret) while Up / Down (not Num 8 / 2) and Page Up / Down move the page; it ends with the page. `endTyping`
  records what's held: every key stays kept from the game (`VH_BLOCK_KEYBOARD`) until those are let go, and the
  menu's buttons held then (`g_btnSwallow`) don't press or repeat until let go.
- `ui.cpp`, the typing guard: a forwarder in front of the focused game window's procedure (the Spooner's technique:
  code in memory of its own, never freed, found again through a window property after a reload, `fn` cleared in
  DllMain's detach via `ui::shutdownInput`). While typing it keeps WM_KEYDOWN / WM_SYSKEYDOWN (not Alt+F4), the
  character messages and keyboard WM_INPUT (handed to DefWindowProc, which frees it) from the window's procedure, and
  afterwards the repeats and releases of those keys only; a release of a key pressed before the typing passes. Flags
  of keys let go without a release message (focus lost) are cleared from `g_down`.
- `ui.cpp`: `RowRef` names a row by the link keys from the Main Menu to its page, the page's name and the row's key.
  Each nav `Frame` keeps its chain (`chainFor`: the page shown, and its link to the new one; a copy of a link goes by its
  original's). `findRef` follows a chain without running anything (dynamic pages built at most once a frame, never
  from inside their own rebuild) and says whether the row can be used where it is (no link on the way sets something
  up); `goToRef` rebuilds the nav from the Main Menu pressing each link, so what they set up runs as it would. A copy
  of a row (`Item::ref`) on another page works through its own pointers and callbacks; Key Bindings' pick, favoriting
  and Search All go by the original. `Menu::copies` pages are never searched, favorited or remembered; `Menu::reorder`
  is Shift+Up / Down.
- `search.cpp`: the index is a breadth-first walk from the Main Menu through every link, building dynamic pages as
  opening them does; a dynamic page behind a link that sets something up (a category) isn't opened, its link is
  indexed. Made when you arrive on Search All if the last one is over 30 s old, never while you stay; typing only
  scores the index (name, word start, English name, the path, then the description) and builds the rows shown (60 at
  most, each looked up with `findRef`). `search::addSource` lets a module offer things by name, built by its own row
  code: vehicles (Search Vehicles' rows), peds (Ped Spawner's search, spawning), weapons (Give Weapon), locations and
  animations.
- `favorites.cpp`: `favorite.N=<page>|<row>|<chain known>|<your name>|<name when added>|<link>...` in settings.ini; the
  marks are a set of page and row names, so drawing them costs a lookup per row shown.
- `ui::currentPageRef`: the page shown as the link that opens it (its chain without the last key, the parent's name, that
  key), found by following the links' targets (nothing runs or is built): Shift+= and the title's mark.
- Simulator: `KEROSENE_SIM_QUICK=1` then `=2` (93 checks: the text boxes, Search All, Favorites, the hotkeys, two
  sessions); `=3` draws pictures. The NEW tags run checks 0.13.0's tags; the Snow and Reset checks allow for the NEW row
  at the top of the Main Menu. The Grip and Vehicle Jump runs check their NEW tags only in 0.11.x, the series they
  belong to (those checks failed since 0.12.0). The whole simulator passes.

## 0.12.1-alpha (2026-12-14)

**Silent aim, Linux install, the menu in Polish, Body Layers and Explosive Landing.**

Weapons > Aim Assist puts your shots on the person nearest your crosshair (silent aim, from selebate's #29); Linux gets
its own installer and updater in the same two zips (from herabel's #42), with the Gamescope and Wayland fixes from #38,
#22 and #87; Kerosene speaks Polish (from An0th3r's #141); Wardrobe > Body Layers takes any layer of Jason's or Lucia's
body off and keeps it off (from Syarx's #66); and Super Jump lands with an explosion (from Gamen0ut's #138). Also:
saved outfits bring back the gloves, masks and other pieces you put on with Wear by Hash, Clear Wanted Level ends the
chase and the heat in one press (from Syarx's #85), Remove All Ammo works (from Gamen0ut's #120), No Vehicle Ejection
keeps you on a bike in a crash (from TRYINGTHINGSYO's #161), addons can spawn vehicles, peds and props through Kerosene
(addon API 1.2, from Kyuhl's #102), the Chinese menu covers everything 0.12.0 added (from ReSerendipity's #189), and
Everyone Ignores You and Auto Repair in a parked car are fixed (#207, #186).

<!-- highlights: Weapons > Aim Assist: silent aim inside a circle round the crosshair (#29) | Linux: bash install.sh and bash update.sh, in the same two zips (#42) | Gamescope and Wayland: the menu gets your keys, closes cleanly, and says what to do when Wayland hides it (#38, #22, #87) | Polski: the menu in Polish, with the game's own Polish names (#141) | Wardrobe > Body Layers takes any layer of Jason's or Lucia's body off, and keeps it off (#66) | Super Jump: Explosive Landing, bigger the higher you jump (#138) | Saved outfits keep the gloves, masks and other pieces you put on with Wear by Hash | Clear Wanted Level ends the chase and the heat in one press (#85) | Remove All Ammo empties your guns, and Refill fills them again (#115, #120) | No Vehicle Ejection: stay on a motorcycle or bicycle in a crash (#161) | Addons can spawn vehicles, peds and props through Kerosene (#102) | Everyone Ignores You: people no longer spot you and start a fight (#207) | Auto Repair no longer makes your hand and phone jump in a parked car (#186) | Animal costumes go on and come off as a set, with their heads | Everything 0.12.0 added, in Simplified Chinese (#189) -->

### Added

- **Weapons > Aim Assist: silent aim** (off by default; from [selebate](https://github.com/selebate)'s
  [#29](https://github.com/ACDevkit/Kerosene/pull/29)). Your shots go to the person nearest your crosshair inside a
  circle round it, wherever the gun points: **Silent Aim (Bullet)** fires a bullet of the weapon in your hands into
  them, **Silent Aim (Direct Hit)** takes the damage you set straight from them. Aim at the head (double damage) or the
  chest; **Target Filter** locks only people fighting you, also police, SWAT, soldiers, guards, gangs and criminals, or
  anyone, and never you, your bodyguards, anyone in your vehicle or animals; **FOV Radius**, **Max Distance**,
  **Damage**, a **Line-of-Sight Check**, the circle and a lock box with a dotted line on screen, and the **Locked
  Target** row. With keyboard and mouse or a pad, on every layer. Nothing happens without a gun in your hands, with the
  menu open, or in the freecam, Noclip or Spooner Mode. Remember Options keeps it; Turn Everything Off switches it off.
  **Works in game** (2026-12-14): selebate tested #29 on LarpCity, and the 0.12.1 version was tested in game before
  the release; the simulator checks the rest.
- **Linux: install.sh and update.sh, in the same two zips** (from [herabel](https://github.com/herabel)'s
  [#42](https://github.com/ACDevkit/Kerosene/pull/42)). Kerosene has always run under Wine and Proton (the same
  Kerosene.asi and ViceHook.dll), but installing meant finding your layer's folder inside a Wine prefix by hand. Both
  zips now have `install.sh` and `update.sh` beside `install.bat` and `update.bat`. `bash install.sh` does everything
  install.bat does, for every layer (VIctory, foxhound, Ocean Drive, darner with its DARNER_MODS line, larp and its Linux
  builds, Nerr, Vodka, MiniXS, bandaid), with the same [1] find and [2] paste, backups, second-copy clean-up and SDL3
  rule, and finds the layers' folders in every Wine prefix: Steam's compatdata in every library (Flatpak and Snap Steam
  too), Lutris, Heroic, Bottles, umu, `~/.wine` and the prefix of a game that's running. `bash update.sh` updates every
  copy from the newest release, checked against its SHA-256 list as update.bat does, and is in the Kerosene folder of
  every install. No root and no separate Linux download: still two zips. INSTALL.txt has a Linux section. herabel
  tested #42's script on LarpCity's Linux build; the new scripts are checked by 229 tests on Linux, not yet on a
  player's Linux install.
- **Polski** (Settings > Language; from [An0th3r](https://github.com/An0th3r)'s
  [#141](https://github.com/ACDevkit/Kerosene/pull/141)): the whole menu in Polish, the ninth language. Clothing,
  weapons, vehicles, places and animals have the game's own Polish names (6,263 clothing pieces), the animations and
  the other animals are translated, and the police "heat" is the game's Rozpoznawalność. Checked in the simulator,
  not yet read in game.
- **Wardrobe > Body Layers** (EXP; from [Syarx](https://github.com/Syarx)'s
  [#66](https://github.com/ACDevkit/Kerosene/pull/66), the idea from worldsmith by worldsmithh). One row for every layer
  of Jason's or Lucia's body that isn't clothing: pubic and body hair, brows, lashes, skin details, colouring. Select one
  to take it off and again to put it back; **Put All Back** brings them all back. A layer taken off stays off: when the
  game puts it back (a change of clothes, an interior, a respawn) it's taken off again within half a second, also after
  you restart the game (kept in `Kerosene\body_layers.ini`), and a saved outfit doesn't put it back on. If the game
  keeps fighting it (30 times in a minute) it's left on and you're told. Layers the game has no name for show their
  number. Reset Kerosene's Reset Settings to Defaults puts them all back with the other settings. Syarx tested it in
  game; checked again in the simulator after the changes below.
- **Super Jump: Explosive Landing** (Player > Movement, EXP; from [Gamen0ut](https://github.com/Gamen0ut)'s
  [#138](https://github.com/ACDevkit/Kerosene/pull/138), asked for by [Randomx6hype](https://github.com/Randomx6hype) in
  [#126](https://github.com/ACDevkit/Kerosene/issues/126)). A super jump lands with an explosion at your feet, bigger
  the higher the Jump Height is set: one blast at 2 m, and from 8 m a ring of smaller ones around it (3 at 8 m, up to 8
  at 50 m, about 2.5 to 7.5 m out), with a camera shake that grows with it. The jump's landing protection is still on,
  so you're unhurt and stay on your feet; what's around you takes the blast. Gamen0ut tested it in game; checked again
  in the simulator after the changes below.
- **No Vehicle Ejection** (Player > Health & Abilities, under No Ragdoll; from
  [TRYINGTHINGSYO](https://github.com/TRYINGTHINGSYO)'s [#161](https://github.com/ACDevkit/Kerosene/pull/161), first
  proposed by [menger288](https://github.com/menger288) in [#107](https://github.com/ACDevkit/Kerosene/pull/107)). A
  crash no longer throws you off a motorcycle or bicycle, as rider or passenger, even where No Ragdoll didn't help (being
  knocked off isn't a ragdoll). You still get off normally, and cars are left as they are. Off by default; Remember Options
  keeps it. Both authors tested it in game.
- **Addon API 1.2: addons can spawn vehicles, peds and props** (from [Kyuhl](https://github.com/Kyuhl)'s
  [#102](https://github.com/ACDevkit/Kerosene/pull/102)). An addon used to need its own copy of Kerosene's spawner to
  make anything, and Kerosene stops a plugin with its code in it as a second copy of itself. Now `spawn_vehicle`,
  `spawn_ped` and `spawn_object` make them the way Kerosene's own spawners do, from inside one of the addon's jobs;
  `delete_spawned` deletes them again, `model_key` gives a model name's key, `model_kind` says what a key is, and
  `get_player_position` says where you stand, so an addon needs nothing but Kerosene's header to place things around
  you. At most 64 of one addon's spawns alive at once (*Addon Settings > Limits > Max Spawned Entities*). Addons built
  for API 1.0 and 1.1 keep working. The Example Addon has a new **Spawning** page. See docs/ADDONS.md, *Spawning
  vehicles, peds and props*. Checked in the simulator, not yet in game.

### Fixed

- **Everyone Ignores You let people spot you and fight** ([#207](https://github.com/ACDevkit/Kerosene/issues/207),
  reported by [justAnameIG](https://github.com/justAnameIG) on LarpCity). Kerosene handed the game's ignore switch your
  character, where the game most likely wants the player's number, as it does for the wanted level: both are sent now,
  for Police Ignore You too. And anyone already fighting you when it's on, or who starts anyway, is made to stop (twice
  a second, not your bodyguards; only police for Police Ignore You). Checked in the simulator, not yet in game.
- **Auto Repair made the phone and hand jump twice a second in a parked car**
  ([#186](https://github.com/ACDevkit/Kerosene/issues/186), measured by [TimxSan](https://github.com/TimxSan)). A car
  resting against a step or kerb keeps losing a sliver of body health where it touches, so it was repaired again every
  half second, and each repair resets the car. A scrape like that on a car standing still now waits until it moves;
  real damage is still fixed at once. Checked in the simulator, not yet in game.
- **Gamescope: the menu got none of your keys, and stayed on screen after closing** ([#38](https://github.com/ACDevkit/Kerosene/issues/38),
  found and worked out by [To0wnn](https://github.com/To0wnn)). Under Gamescope (the Steam Deck's game mode, a gamescope
  session) Wine keeps the keyboard from the game unless its UseTakeFocus setting is off: Kerosene turns it off the first
  time it starts there (only when it isn't set at all) and asks you to restart the game once. And Gamescope kept showing
  the menu's last picture after it closed, or a notification after it went: Kerosene now lets it show the empty overlay
  first. Nothing changes on Windows. Checked in the simulator, not yet on a Steam Deck.
- **Saved outfits keep pieces from Wear by Hash.** A piece put on by its hash that isn't in the Wardrobe's catalog or
  Extra Pieces (blue gloves `0x8C8642BF` and a black balaclava `0xC0DE3D00`, from a report on 0.12.0) was saved with
  the outfit, but wearing the outfit left it off and said "except 2 pieces the game wouldn't change". The outfit's one
  build of the look can only list catalog pieces, so it took them off, nothing put them back, and the 1:1 pass after it
  had no key for them (the game keeps none in their record, and Kerosene only built keys for its own lists). They now
  go back on once the build has landed, loaded while it lands and put on together, and the 1:1 pass builds a key for
  any piece the game knows. Outfits saved with 0.12.0 work as they are; there's no need to save them again.
- **Animal costumes go on and come off as a set, with their heads** (Extra Pieces > Costumes). The black suit's head
  (Animal Costume 1 style 2) didn't show over a balaclava or a hat, and switching to another costume left the old head
  on. Now a suit's head takes the place of any mask, balaclava, hat or helmet; another costume takes the old head off,
  or swaps it for its own; taking the suit off takes its head with it and puts back what the set replaced; and a suit
  picked again while its head is missing puts the head back. Animal Costume 1 style 1, 5 style 1 and 6 style 2 have no
  head in the game: switching to one of them takes the old head off.
- **Restore Story Outfit could put gloves or a haircut on.** When the game refused a piece Kerosene asked it to give,
  it could leave that piece as the character's story outfit, and Kerosene kept it as the outfit to restore. Pieces
  Kerosene gives are never kept as the story outfit now, and one kept that way before is forgotten instead of put on.
- **Remove All Ammo did nothing** (Weapons > Ammo; [#115](https://github.com/ACDevkit/Kerosene/issues/115), fixed in
  [Gamen0ut](https://github.com/Gamen0ut)'s [#120](https://github.com/ACDevkit/Kerosene/pull/120)). No ammo native
  lowers the ammo on 1.0.2.1, and the one that should empty a magazine crashes the game. It now writes the game's own
  ammo records: every gun you carry goes to 0 / 0, magazine included. Throwables are left alone (at 0 the game takes
  them away), and Infinite Ammo and No Reload are switched off. The first use of a session looks for your weapons for a
  few seconds (it says so); later ones are instant. Refill All Ammo, Infinite Ammo and giving a weapon fill an emptied
  gun again, which the game's own refill couldn't. Game build 1.0.2.1 only. Gamen0ut tested it in game; checked again
  in the simulator after the changes below.
- **The NEW dot on Settings > Hotkeys** (from [Maksim1235678901](https://github.com/Maksim1235678901)'s
  [#172](https://github.com/ACDevkit/Kerosene/pull/172)). It came back at every start after you had seen every new
  hotkey (0.11.x), and in 0.12 it didn't show for the new Spooner Mode hotkey at all. It now follows the page's rows and
  what you've seen of them, like every other page.
- **An animation search only found the English names.** In Chinese, and the other languages whose animation names
  are translated, typing a word in that language found nothing (Polish from #141 too). It now finds the name and
  group as the menu shows them, and the English still works.
- **Spooner > Controls named some keys as words in other languages.** The key names went through the translation, so in
  Chinese the Down arrow key read 倒地 ("knocked down") and Delete 删除 (the verb), and in French Down read "À terre",
  while Up and Left stayed English. Keys now read as they're written on the keyboard in every language ("None" is still
  translated).
- **Picking a by-hash piece in the Wardrobe could report it on when it wasn't.** When the piece went on in one build
  of the whole look, it was left out of that build without a word and the notification still named it. It now goes on
  after the build, and "didn't go on. Try again" when it won't.

### Changed

- **Linux on Wayland: a tip, once, when the menu may not show** ([#22](https://github.com/ACDevkit/Kerosene/issues/22),
  [CashKhonshu](https://github.com/CashKhonshu) and [ai-joe-git](https://github.com/ai-joe-git);
  [#87](https://github.com/ACDevkit/Kerosene/issues/87), [progsunc](https://github.com/progsunc)). On a Wayland desktop
  without Proton's Wayland driver the menu can come out black, invisible or flickering: the first time, a notification
  says to play borderless (Alt+Enter) or start the game with `PROTON_ENABLE_WAYLAND=1`. Under Wine, ViceHook.log gets a
  `Linux:` line (Wine's version, X11 or Wayland, the desktop, Gamescope) for bug reports, and the update notification
  names update.sh. The menu is still a window over the game, so a few setups can't show it yet: that waits for VISE.
- **Clear Wanted Level ends the chase and the heat in one press** (Player > Wanted Level; from
  [Syarx](https://github.com/Syarx)'s [#85](https://github.com/ACDevkit/Kerosene/pull/85)). In a chase the police kept
  the crime and came back, and the red heat stars stayed after the wanted stars were gone. Now the stars are held at 0
  for a second so the police drop the crime, then the heat is cleared as the Heat page does it, and one notification
  says what was cleared. If the police come back anyway it says so instead of claiming success. Clearing the heat needs
  game build 1.0.2.1. Checked in the simulator, not yet in game.
- **Simplified Chinese covers everything 0.12.0 added** (from [ReSerendipity](https://github.com/ReSerendipity)'s
  [#189](https://github.com/ACDevkit/Kerosene/pull/189)): the Spooner, the Sandbox, Training Levels, Spawn by Hash,
  Restore Character, Reset Kerosene and the rest, 406 texts and category names that showed in English. Also in Chinese
  now: Spooner > Controls (its rows, descriptions and section headers had no translatable text), the Spooner's Spawn
  rows and group and category names, and Ped Spawner's categories (their names were translated, but the menu never
  asked for them). Spooner > Controls' camera rows are now **Fly Forward**, **Fly Back**, **Fly Left**, **Fly Right**,
  **Fly Up** and **Fly Down** (your keys for them are kept). The other six languages don't have 0.12.0's texts yet.

### Developer notes

- `player.cpp` (#207): `setIgnore` sends SET_EVERYONE_IGNORE_PLAYER and SET_POLICE_IGNORE_PLAYER with your ped (as
  before) and with `game::player()` (GTA V's argument; the NativeDB lists an entity, but GET_PLAYER_WANTED_LEVEL, listed
  the same way, works only with the index); the wrong form names nobody. `stopFights` (every 0.5 s while either is on):
  peds within 120 m in combat with you, not bodyguards (COP group only for Police Ignore You), get `_REMOVE_TARGET` and
  CLEAR_PED_TASKS, as Riot Mode's stop does; logged once a session. Simulator: 4 checks at the end of the Aim Assist run
  (the index form on and off, a ped fighting you stops); the native-argument check accepts the index form for these two.
- `vehicles.cpp`, `damaged()` (#186): a car whose worst of engine, body and tank health is 975 or more, with no tyre
  burst, isn't repaired while its speed is 1 m/s or less. Simulator: 3 more checks in the shop run (a scrape on a
  standing car waits, the same scrape on a moving car is fixed, 960 on a standing car is fixed).
- `aimassist.cpp` (#29): selebate's design (the modes, filters, aim points, circle, lock indicator, the line-of-sight
  test on the three nearest the crosshair, the bullet mode's landing check), reworked on merge. It's a feature on the
  engine (core.h + engine.h, no hook code); the engine gained `world::storyCharacter`, `world::probe`,
  `screen::gameplayCameraPosition`, `entity::setHealthBy`, `entity::push` and `weapon::held` / `isGun` / `fireBullet`
  (the natives #29 used, the probe as the gun modes have it). Its options are kept by Remember Options (#29 wrote nine
  `aim_*` keys to settings.ini through settings.cpp). Cost: who's nearest the crosshair is worked out 15 times a second
  and on the frame you fire, the lock follows its target in between, and only the people inside the circle get the
  further checks; the 4-a-second scan keeps what it knew of each ped and reaches past your own list through 4 others'
  (#29 read every ped's list and every candidate every frame). With 34 people around that's about 50 natives a frame
  in the simulator. The bullet mode checks a shot 0.15 s after it, up to 16 in flight (#29 checked the next frame, so
  a hit not landed yet got the fallback too, and a second shot dropped the first's check); a made-up shot lowers what
  the shots still in flight at that target expect. The line-of-sight test ignores your vehicle while you're in one,
  takes a hit on the target's vehicle as seeing it, and doesn't block every lock if the game gives no answer. Police
  & Gangs is the ped list's categories (#29 named categories the list doesn't have, so only Gangs matched). Nothing
  runs without a gun (melee, throwables and tools aren't guns), and nothing is drawn then. Not taken: Force Native
  Lock-On (SET_PLAYER_TARGETING_MODE changes the game's own setting with no way back, and its arguments aren't
  confirmed). `weapons::probeLine` isn't needed: the gun modes keep their probe. The log has one line for the first
  shot, one every 5 s at most for a made-up shot, one every 10 s for a shot with nobody locked (#29 logged every shot).
  Texts in all nine languages (#29 had English and Chinese; its Chinese is kept where the English is).
- `game.cpp`, `nearbyPeds`: the sort reads each ped's position once (it read two per comparison, about 300 positions
  for 34 peds each time; every feature that scans peds pays less).
- Simulator: an Aim Assist run (`KEROSENE_SIM_AIM=1`, 29 checks, then `=2` for Remember Options): a real projection
  from the gameplay camera, the line-of-sight probe answered (a ped behind a wall), IS_ENTITY_DEAD from the health
  model and bullets that hurt or don't. Off by default; Hostile Only, All Living Peds and Police & Gangs by category;
  the circle; Max Distance; walls; a direct head shot (200, your doing, pushed); a bullet that lands and one that
  doesn't (made up 0.15 s later, not sooner), three in flight; the menu open; no gun; the cost with 34 people around.
- `release/install.sh` (#42): a port of install.bat, not of #42's script. #42 moved the whole `mods/Kerosene` folder to
  the backup (settings, bookmarks and outfits with it), took any `.asi` with "Kerosene" in it for a second copy (an addon
  too), replaced other `.dll` files by name, installed into every VIctory prefix it found without asking, looked for larp
  in MiniXS's folder and had no Nerr, Vodka, MiniXS, bandaid, darner settings, SDL3, `version.txt` or installs list.
  Kept from it: prefix discovery, the `-y` option, `cmp` checks and the `WINEDLLOVERRIDES="xinput1_4=n,b"` tip. The
  same rules as install.bat for second copies (by content), backups (the newest 3), the loader, SDL3 (pads counted from
  `/proc/bus/input/devices`; Steam's virtual pads, 28de, read as Xbox pads), darner's settings (line endings kept) and
  `--list` / `--which` for update.sh; MiniXS's mods folder is `AppData/Local/larp/mods` in its prefix. Wine paths
  (`C:\`, `Z:\`) go through the prefix's `dosdevices`; running layers are found from `/proc/*/cmdline` and their
  prefix from `/proc/*/environ`. Installs are remembered in `~/.local/share/Kerosene` (XDG_DATA_HOME).
- `release/update.sh`: update.bat's flow (GitHub, then git.kerosene.gg; the highest non-draft release with both zips and
  the SHA-256 list; size and SHA-256 checked; the zip's Kerosene.asi version must be the release's; the new zip's
  install.sh run for each older copy, then checked byte for byte; exit codes 0, 1, 2). It replaces itself safely: the
  whole run is one function called on the last line, which bash has read before anything changes.
- `tests/installer/run-tests.sh`: 229 checks (VIctory and darner in Proton prefixes, darner's settings and moved home,
  Wine paths, larp, Nerr, Vodka, bandaid, larp from source, MiniXS, SDL3, `--list` / `--which`, update.sh against a
  fake release feed: SHA-256 mismatch, a wrong version inside the zip, newer and same versions, the game running,
  cancel) plus ASCII, LF and shellcheck on both scripts. `KEROSENE_PREFIX_SEARCH`, `KEROSENE_LARP_SEARCH`,
  `KEROSENE_TEST_RUNNING`, `KEROSENE_TEST_OTHER_PADS` and `KEROSENE_UPDATE_FEED` keep it inside its own folder.
- `release.bat`: install.sh and update.sh go into both zips (and `Kerosene/update.sh`, `Kerosene/updater/install.sh`),
  get the version like the .bat files, and must be LF and ASCII (checked before and after). `.gitattributes`: `*.sh`,
  `Makefile` and `*.mk` are LF.
- `wine.cpp`: Wine from ntdll's `wine_get_version` (and `wine_get_host_version`), Gamescope from
  `GAMESCOPE_WAYLAND_DISPLAY` or `XDG_CURRENT_DESKTOP=gamescope`, Proton's Wayland driver from `winewayland.drv` or
  `PROTON_ENABLE_WAYLAND=1`. UseTakeFocus=N is written to `HKCU\Software\Wine\X11 Driver` only when the value is
  missing. Under Gamescope, `wine::frame` draws a 1-pixel rect with an alpha of 1 for 0.4 s after the last frame
  `ui::rect` or `ui::text` drew (`ui::takeDrew`) and for 5.3 s after Kerosene's last notification (ViceHook's 4.5 s and
  0.4 s fade), so ViceHook doesn't hide its window while Gamescope still shows the last picture (To0wnn's finding in
  #38; the same in ViceHook's overlay would cover every plugin). The Wayland tip is remembered as `linux_wayland_tip=1`
  in settings.ini. `wine::scripts` names update.sh and install.sh in the update and SDL3 notifications under Wine.
  The two new texts are in all nine languages. #38's other idea, larp's Z-ROX `menu_open` flag, isn't needed: Kerosene
  has kept the game's GameInput from the pad while the menu is open since 0.10.2.
- Simulator: a Wine run (`KEROSENE_SIM_WINE_RUN`, 45 checks over Windows, Gamescope with UseTakeFocus unset and set,
  Wayland across two starts, and Proton's Wayland driver): the shim's ntdll answers `wine_get_version` when
  `KEROSENE_SIM_WINE` is set, and it keeps a registry in memory.
- `Makefile` (#118, from [saucecode](https://github.com/saucecode)): builds Kerosene.asi on Linux with clang-cl and
  lld-link and Microsoft's runtime and SDK from xwin. Reworked from #118 to build what build.bat builds: build.bat's
  switches (`/EHsc`, the static runtime `/MT` instead of #118's MSVCRT and vcruntime DLLs, `/utf-8`, `/W3`, `/Brepro`,
  and no `UNICODE`, which #118 defined and build.bat doesn't), the version resource (llvm-rc), `make LAB=1`, its own
  `build-linux/` (#118 used `build/`, and its `make clean` deleted build.bat's ViceHook.dll, loader and release files
  with it), xwin's layout found by itself (#118 had SDK 10.0.26100 written in), header dependencies, and `make check`
  (no lab, the version marker). Checked with clang 18 and xwin 0.7.0 (`--manifest-version 16`: Visual Studio 2019's
  runtime and SDK 10.0.22621, as xwin can't read Visual Studio 2022's list this month): it builds 0.12.1 and the lab
  build without errors, with build.bat's imports and no runtime DLL, the version info, no exports, and the same bytes
  on every build. Not yet run in game.
- `wardrobe.cpp`, Body Layers (#66): Syarx's code, with these changes. The half-second check (`layersTick`) reads the
  look (`metaped::look`, a few pointer reads) and reads every piece only when the look has changed since the layers
  were last found off; #66 read every piece twice a second, the cost 0.11.1 took out of Wear Their Look's guard (#116).
  A saved outfit's 1:1 list leaves out kept-off layers (`applyList`, and `exactly()` for Outfits and Saved NPCs), so it
  no longer puts one on for the check to take off again, or rebuilds a look that only differs by it. Put All Back is one
  job that loads every key together (`wearKeys`), and a layer the game won't put back stays in the list. The page link
  is under Hair & Body, marked EXP and new; `body_layers.ini` is in Reset Kerosene's settings files. Layer rows: pieces
  outside the listed categories and the body's build parts (`metaped::buildPart`), named from worldsmith's 8 pubic hair
  items, the catalog, or the category and item. Credits: README and THIRD-PARTY.txt (worldsmith, the idea and the pubic
  hair list; no code taken). Texts in all eight languages (#66 had English and Chinese; its Chinese is used as is).
- Simulator: 9 Body Layers checks in the main run (listed without clothing, off and kept in `body_layers.ini`, read
  back as at the next start, taken off again when the game puts it back, no piece read while the look is unchanged,
  an outfit saved with it on leaves it off, Put All Back). Without the look gate the read check fails (13 reads in 5 s);
  without the outfit change the outfit check fails.
- `settings.cpp`, `ui.cpp` (#172): the Hotkeys page is built once when Settings is built, not on every opening, so its
  link's NEW dot comes from its rows and the saved seen state; the page-level `newInside` stamp that stood in for its rows
  while it wasn't built is gone (its only user). Maksim1235678901's change as he made it; in 0.12 it also fixes the dot
  missing for the 0.12.0 Spooner Mode row (the stamp said 0.11.0). Simulator: the NEW-tags run checks the dot before the
  page is ever opened, gone once the row is seen, and still gone after a restart without opening it (`ui::testPageDot`).
- `player.cpp`, No Vehicle Ejection (#161, #107): TRYINGTHINGSYO's code as he wrote it: SET_PED_CAN_BE_KNOCKED_OFF_VEHICLE
  1 every frame while you ride a bike (IS_PED_ON_ANY_BIKE, else the vehicle's model in Kerosene's list), 0 given back once
  on getting off, a character switch, switching it off or Turn Everything Off; the row N/A off build 1.0.2.1 or without the
  native. Changed on merge: whether a vehicle is a bike by the list is worked out once per vehicle (#161 searched the
  list every frame while you sat in a car), from any listing of the model. His simulator sessions are kept
  (`KEROSENE_SIM_EJECTION=1`, then `=2`, in run_sim.sh), with a Turn Everything Off check added; the simulator answers
  IS_PED_ON_ANY_BIKE and puts the player in any seat (`g_simRiderSeat`). The NEW-tags run now expects 0.12.1's NEW on
  Health & Abilities. #107 (menger288's Don't Fall Off) is the same native: closed in favour of #161, credited.
- `ammo.cpp` (#120, #115): Gamen0ut's method and layout (research/ammo/NOTES.md): the weapon pool found by a search of
  writable private and mapped memory for its class, walked by its stride (0x11D0), the player's weapons by
  `[owner-0x70] == [image+0xAB56E38]`, each ammo record (magazine size -0xC, magazine -4, total +0) written by
  compare-and-swap under SEH, the object's 16-bit copy of the total kept in step. Changed on merge: the search takes
  either class seen in the pool and goes on past a find whose pool has none of your weapons (#120 stopped at the first
  object of the pistol's class); the pool is walked again on every use (a weapon picked up since is in it) and searched
  for again when it's gone or holds none of yours (once a minute at most); Refill All Ammo, Infinite Ammo and a full-ammo
  give write only the records Remove emptied and never search (#120 searched for seconds on every session's first
  Refill, though the natives refill a gun shot empty, and left Infinite Ammo unable to fill an emptied gun); IS_WEAPON_VALID
  and not GROUP_THROWN before any write; an odd record logged once; the first search says it's looking. The old
  "Empties every weapon." text is gone from every locale; the new ones are in all eight languages.
- Simulator: an ammo run (`KEROSENE_SIM_AMMO=1`, 22 checks) with the pool and records in test memory (`ammo::setTestMemory`):
  a stray NPC pistol found first, your rifle (the other class), pistol and SMG emptied, a grenade, an NPC's pistol and an
  odd record untouched, Refill before any Remove (no search), a second Remove (no search), Refill and Infinite Ammo
  filling only what Remove emptied, a weapon picked up since, the pool moved by a load. The sim answers GET_MAX_AMMO,
  GET_WEAPONTYPE_GROUP and GET_CURRENT_PED_WEAPON for it.
- `player.cpp`, Explosive Landing (#138): Gamen0ut's `landingBlast` (sizes, ring, shake, `ADD_EXPLOSION` type 0, the
  1.5 m least fall, the log line), with two changes. The main blast goes off at your feet (the ped's origin is about a
  metre over them): #138 put it on the first surface the game finds from 1 km up whenever that was above your feet's
  height minus 3 m, so under a roof, a bridge or a tree it went off on top of it. A ring blast takes the ground under
  its spot only near your feet's height. And the blast is once per landing by a flag (`Jump::blasted`), not by the
  landing time still being 0, which a frame with no time passed would have repeated.
- Simulator: the Super Jump run (`KEROSENE_SIM_JUMP=1`) has 12 more checks for Explosive Landing: off, 10 m (the blast
  at your feet and a ring of 4), protection through it, no second blast on a bounce, none for a hop, under a roof, 30 m
  (size 3.5, a ring of 6 at 5.1 m), off again. #138's placement fails the roof check. The run's ground can be set
  (`g_simGround`).
- `addons.cpp`, API 1.2 (#102): Kyuhl's calls and design (appended to the table, `KEROSENE_NOT_IN_JOB` = 9, the job
  marker that `guarded()` clears around every other call into an addon, the fiber check on Windows, the per-addon limit,
  no event back to the addon that spawned), with these changes. Each spawn now goes the way the Vehicle Spawner, Ped
  Spawner and Spooner go: the kind checked (Kerosene's lists, then the game; a ped the game only knows once requested is
  checked again after loading), the model loaded, made, retried once after 250 ms, released; a ped or prop turned to the
  heading after it's made. #102 called the create alone, so a model not yet in memory relied on the create's own wait,
  a refused create wasn't retried, a ped's heading wasn't set and the model was never released. Added: `spawn_object`
  (Kerosene has had an object create since 0.12.0, #106), `delete_spawned` (only the calling addon's own spawns, from any
  fiber), `model_key` (Kerosene's lists first, so a model with a 0x key column gets that key), `model_kind`,
  `get_player_position`, and `KEROSENE_ENTITY_OBJECT` (never in an event). The spawn event is marked for the caller
  after it's queued (instead of a global set during the create, which another create on the worker could have taken),
  an addon switched off and on keeps counting its live spawns, and jobs are no longer reported as slow callbacks
  (they may `WAIT`, so every waiting job was logged). Settings: `addon_max_spawns` (1 to 512, 64).
- Examples: Example Addon's Spawning page (a car, a ped, a prop, and deleting them); both examples check
  `abi_major` instead of the whole table's size, so built with this header they still load on an older Kerosene.
- Simulator: 29 checks for API 1.2 in the addon test (Kyuhl's, plus model_key / model_kind / get_player_position,
  objects, a ped the game knows only once requested, a wrong kind refused before loading, headings, delete_spawned and
  whose spawns it takes, the limit across a restart). Without the 0.12.1 changes 7 of them fail. The simulator's ViceHook
  `spawnPed` makes a requested lazy ped, as `IS_MODEL_A_PED` already answered for it.
- `player.cpp` (#85): Clear Wanted Level is a job. `dropStars` holds the cap at 0 with the wanted level disabled and
  cleared every frame for 1 s (Never Wanted's hold, which got a chase to 0 in game where a bare clear only came down to
  5), puts the cap back, watches 1.5 s and holds once more if the level returns; Turn Everything Off and Unload put the
  cap back and stop it (`stopClearWanted`). Then `heat::clearNow` (Clear Heat's record clear, now callable from a job),
  searched once more 1.5 s later if a chase left no heat yet. #85 used worldsmith's clear sequence (incident, law
  records, the five kinds of heat, criminal status, police reports); #62's notes found that sequence changes nothing on
  1.0.2.1 and that the game calls none of it when a heat ends, so it isn't used and worldsmith isn't credited for it.
  The old description key is gone from every locale; the new texts are in all eight languages.
- `wardrobe.cpp`, costume sets: `dressCostume` (when a piece goes into the MetaPed costume category, or is picked again
  while on) takes off every costume head but its own, clears the head's place (masks, wraps, hats, helmets: `kHeadPlace`)
  keeping what was there in `PedState::underCostume`, forgets the head's never-loaded memo (its kit came in with the
  suit), puts the head on and tries once more after 0.5 s; a costume with no head puts back what the old head
  replaced. `costumeOff` (Wearing Now's take-off, Jason and Lucia or any ped) takes the head off with the suit and puts
  `underCostume` back where nothing else has that category now. The game's outfits pair heads by look, not item: the
  black suit's NPC outfits wear its head as 82545BDC, a child of 45C56B41 with no record (the dist kits, checked).
- `wardrobe.cpp`, story outfits: `g_given` holds every item Kerosene gives; `clearStoryOutfit` never keeps one as
  `<lead>_story`, and `restoreStoryOutfit` forgets a kept hash that is such a piece, a catalog piece outside Outfits &
  Uniforms, or a piece in one of the character's saved outfits (`storyOutfitHash`). In game the getter answered the
  last refused give (1DB87671 after the Buzz Cut, 8C8642BF after the gloves).
- Simulator: the main run has 8 more checks: costume sets (over a balaclava and a cap, a swap, a costume with no head,
  the head missing, taken off, a wrap put on since) and a piece kept as the story outfit. 0.12.0's code fails 7 of
  them.
- Simulator: the Heat run (`KEROSENE_SIM_HEAT=1`) simulates the wanted level (a chase that keeps the crime until the cap
  has been 0 for half a second) and adds 12 checks: a 4-star chase with heat, stars only, nothing, heat only, 6 stars,
  police that never let go, and Turn Everything Off mid-hold. 0.12.0's Clear Wanted Level fails 9 of them.
- `wardrobe.cpp`: `builtKey` falls back to the game's key builder (`metaped::pieceKey`) for items in neither the
  catalog nor Extra Pieces, as `wearOnPed` already did; `exactly()` never builds a key for a head or body part
  (`metaped::buildPart`). `composeStory` puts live pieces outside the catalog on by hand after the build (it used to
  drop them from its list and still record them as Kerosene's), asks for their files right after the dress call, and,
  for a whole outfit (`outfit`: `applyList`), puts them on together with `wearKeys`. `applyList` leaves a non-catalog
  piece whose 1:1 token has a key to `exactly()` (an Extra Pieces kit piece's pack is only in that key), records the
  outfit's live pieces that are on after the 1:1 pass as Kerosene's, and with a 1:1 list reports what `exactly()` left
  different instead of the larger of that and the build's misses.
- Simulator: a 0.12.1 block in the story wardrobe test (gloves and a balaclava by hash, keyless, refused by the
  wardrobe): setup, Save Current As, the outfit with and without a 1:1 list, saving again, and a piece the game keeps
  taking off. 0.12.0's code fails 7 of its 9 checks; with the rest of 0.12.1, all 837 checks of the main run pass.
- `pl-PL.ini` (#141): An0th3r's translation of 0.11.1 (3,192 texts, 220 category names), merged into 0.12.1. On
  merge: its 15 keys whose English has changed since are dropped and their texts translated again; the 812 texts
  0.12.0 and 0.12.1 added are translated, so every text Kerosene has is in Polish but units and format-only texts
  (as #141 left them); 642 of its texts had machine-translation slips and are rewritten (blips as "plamy" and "brody",
  "(no matches)" as matchsticks, "on" as a date, guards told to fall in behind themselves, the Bounce rows' springs as
  springtime...); heat is the game's own Rozpoznawalność (#141 had Obława, a manhunt), with the Heat page's texts
  rewritten to match. Names from the game's own Polish text (`data.rpf/7d7a577c510459de`,
  `story000.rpf/eaa7edd666888de9`): weapons, vehicles, places, animals and categories where another language's game
  name confirms the same text entry (a category only for places and plain words: the game's own "Sit" is the command
  "Usiądź"); clothing rebuilt from the catalog's own text keys like the other languages (`make_catalog_inputs.py`,
  `gen_wardrobe2.py --zh` with ` (...)` and Krótkie / Długie), a run that reproduces all 6,311 English names and every
  name the first method found. The 1,424 animation names (578 phrases, the scenario kinds, the sexes) and 118 animals
  are translated. #141's README and TRANSLATING.md lines are in the 0.12.1 docs; its TRANSLATING.md line that any
  locale file is a language is corrected (only the codes in `kLanguages` are offered).
  - `i18n.cpp`: Polski in `kLanguages`, after Deutsch as #141 had it (a remembered option is kept by its text, and
    Settings isn't remembered, so nobody's language moves); headings capitalised with Windows' pl-PL casing.
  - `animations.cpp`: a search matches the shown (translated) name and group too (`matches`). Simulator: in Polish
    "taniec" finds the 76 dances, "dance" still does, and in English "taniec" finds nothing (`anims::testSearchCount`).
    840 checks in the main run.
  - Credits: Settings > About > Translation (all nine languages), README, TRANSLATING.md, KNOWN-LIMITS.md,
    INSTALL.txt and INSTALL-larp.txt. The release script's `$Langs` needs pl-PL for 0.12.1 (release_0.12.0.ps1 lists
    the eight it packaged).
- `zh-CN.ini` (#189): ReSerendipity's 388 texts and 18 `name.category` names, as written, with one changed:
  `C56298D0AF146FFA` says 额外服饰 like the Extra Pieces page title it links to (#189 had 额外部件). Checked on merge: no
  key en-US.ini doesn't have, no duplicates, every placeholder, escape and trailing space as in the English; with it no
  English text lacks Chinese. Then the whole menu was dumped in zh-CN in the simulator and the English left read page by
  page; what was left came from code that never translated, fixed here:
  - `spooner.cpp`: Spooner > Controls' rows, descriptions and section headers (`kBinds`) have English keys now (37 new
    texts in en-US.ini and zh-CN.ini, in #189's words: 翻滚 for roll, 解除附着 for detach); Spawn Last Again's
    description is one format text; group and category links show `i18n::tr` / `name.category` names (`catName`, an
    animal path part by part) and keep the English for Remember Options with `saveAs`. The camera rows were
    Forward/Back/Left/Right/Up/Down: one English text is one key, and "Down" already meant a downed bodyguard (倒地),
    so they say "Fly ..." now; `spooner_key_*` in settings.ini go by their ini names, which haven't changed.
  - `peds.cpp`: Ped Spawner's category links use `i18n::name("category", ...)` (#189's 18 names were never read),
    `saveAs` the English name.
  - `ui.cpp`, `core.h`: `Menu::keyNames()` marks a List whose options are key names (`Item::rawOpts`): `valueText`
    shows them as written ("None" translated). Used by Spooner > Controls. Simulator: the main run switches to zh-CN on
    that page and reads Look Down's and Delete's keys (`ui::testRowValue`); without `keyNames()` they read 倒地 and 删除.
    839 checks in the main run.
  - Credits: Settings > About > Translation (all eight languages), README, TRANSLATING.md. KNOWN-LIMITS.md: the other
    six languages lack 0.12.0's texts (about 450 to 540 each).

## 0.12.0-alpha (2026-12-13)

**Jason and Lucia train from the menu, the Spooner places objects, vehicles and peds from a free camera, a Sandbox
page brings 24 toys, anything the game has spawns, goes on or is fitted by its hash, and the Wardrobe gets every piece
the game's NPCs wear: strength, cardio and focus with max health and stamina; Spooner Mode on its own key, with an
object browser in the camera, rotating and full controller support, and no more walking on the spot in it, the freecam
or Noclip; Tornado, Black Hole, Vehicle Gun, Super Punch, Ground Slam and 19 more; Spawn by Hash for vehicles, peds,
objects, clothing, parts and weapons; police, SWAT and military gear, novelty masks and animal costumes; masks the game put on stay on and
save with your outfits; a restore point that brings back an invisible Jason or Lucia when nothing else does; Swap
Character, and a way back when Match Body swapped you; BuckMe money you can spend; and Reset Kerosene, every setting
and both characters back as they were.**

<!-- highlights: Training Levels: strength, cardio, focus, max health and stamina | The Spooner: place objects, vehicles and peds from a free camera | The Spooner on a controller, with rotating and an object browser | The Sandbox: Tornado, Black Hole, Vehicle Gun and 21 more toys | Spawn by Hash: anything the game has, by its hash or name | Every piece NPCs wear, in the Wardrobe | Restore Character (Failsafe) and Reset Kerosene | Swap Character, and no more getting stuck as the other lead | BuckMe money you can spend (#53) | No more walking on the spot in the Spooner, the freecam and Noclip -->

### Added

- **Training Levels** (Player > Jason & Lucia > Training Levels, game 1.0.2.1). For each lead: Strength, Cardio and
  Focus Level (1 to 4 as the Fitness app shows them, Lucia's strength to her special 5), Strength and Cardio Workouts
  (0 to 3 toward the next level), the points of each, and Lock Current Strength / Cardio / Focus, kept in
  `training.ini` across sessions. A level changed here sets the game's record, its statistic and, for strength, the
  body type and muscle; save and reload once to see the new body. From Daniel210191's #134; asked for by
  EgoHeroic (#168); works in game (2026-12-13).
- **Health & Fitness.** Max Health, Max Stamina and Muscle / Weight for either lead, and your
  health for the one you play. A strength or cardio level set from the menu gives or takes the +10 max health or
  stamina the game's own workouts give. Max health and stamina and the reward per level from codeApe-7's #160; the
  muscle and weight attributes and the setter Kerosene writes them with from Syarx's #100 (after worldsmith by
  worldsmithh).
- **Max Out Training.** Strength, cardio and focus at level 4 in one press, progress at zero; Lucia's special strength
  stays. On #134 by Daniel210191 and #160 by codeApe-7.
- **Levels at a glance.** Training Levels shows each lead's strength / cardio / focus levels beside their name (#134).
- **Spawn by Hash** (Spawner > Spawn by Hash; Wardrobe > Clothing > Wear by Hash). Type or paste a hash or a name:
  `0x8AB4E6C3`, `8AB4E6C3`, a 16-digit model key, a decimal hash, or `banshee`, `a_c_alligator_01`, "aviator". Type
  Auto asks the game what it is (or force Vehicle, Ped / Character, Object / Prop, Clothing & Accessory, Vehicle Part,
  Weapon, Vehicle Preset); Found names it before anything happens, or says why not ("the game has no model with this
  key", "that's a vehicle, not a ped"). Then only what that kind can do: spawn a vehicle (the Spawner's rules), spawn or
  become a ped (Model Changer's Wear Their Look or Become Them), spawn an object on the ground in front of you (Freeze,
  Delete Last / All), wear a piece or take it off, or put it on the NPC Inspector's ped, fit a part to your vehicle in
  the slot the game names, give a weapon, apply a preset. A name that matches several things lists them all (clothing,
  weapons, parts, vehicles, peds); Recent keeps the last 20 between sessions (`spawn_by_hash.ini`). Works in game
  (2026-12-13). A model key the
  game doesn't answer for straight away is asked again with the model loaded (as the Ped Spawner loads before it
  asks), so a model that isn't streamed in yet is still found; the answer is kept for the session.
- **Objects.** Props spawn from the menu (Spawn by Hash, the Spooner, the Sandbox's Money Gun): the game's object
  create, through Kerosene's own script slot as vehicles and peds are, with ViceHook's `spawnObject` as the fallback;
  the create Kyuhl wrote for his Spooner (#106), after ViceHook's spawning notes.
- **Spooner** (main menu, by [Kyuhl](https://github.com/Kyuhl), pull request #106; first released as his
  [Spooner addon](https://github.com/Kyuhl/spooner-kerosene)). Place objects, vehicles and peds from a free camera, in
  the spirit of Menyoo's Object Spooner. **Spooner Mode** has its own hotkey (Settings > Hotkeys: F6, F12 under darner,
  Home under larp, End under Nerr, F9 under MiniXS, F1 under Vodka): a free camera with a crosshair and a box around
  what's under it; left click selects an object, vehicle or ped (a map prop, traffic, or one you spawned), holding drags
  it with the camera, the wheel pushes it nearer or farther (or flies faster), and Shift / Alt / Ctrl with the wheel
  turn it. Keys for place on ground, freeze, level, copy, spawn again, attach and delete; every key can be changed on
  Spooner > Controls. **Spawn:** objects from the new `objects.txt`, and every vehicle and ped in Kerosene's lists, at
  the crosshair, settled on the ground. `objects.txt` is **not every object in the game**: GTA VI's lists of model names
  are obfuscated, so it holds about 4,800 names read from the running game, each checked with `IS_MODEL_VALID`; Spawn by
  Model Name takes any other name or key. **Selected:** exact position and rotation, frozen, collision, visible,
  opacity, duplicate, delete. **Attach to Vehicle:** Solid (the default: the Spooner moves it with the vehicle every
  frame, so other vehicles hit it) or the game's own attach (smooth, but other vehicles pass through). On merge: Spooner
  Mode is never brought back at the start by Remember Options, Turn Everything Off, Unload and Reset Kerosene leave it,
  Key Bindings stand aside while it's on (G, F, C, V and T are its keys), its settings are written off the game's
  frame, and the mouse works under Vodka as under larp.
- **Spooner on a controller.** Every pad Kerosene reads: the left stick flies, the right stick looks (finer near the
  middle, faster the wider the view), LT / RT fly down and up, the left stick's click switches fast on and off; A selects
  (hold it to drag), B deselects; LB / RB turn the selection by the Turn Step, d-pad up / down push a dragged thing
  nearer or farther (else change the speed); X places on the ground, Start freezes, the right stick's click levels,
  d-pad left copies, d-pad right attaches, View deletes (press it twice), Y opens the object browser. The bar at the
  bottom shows the pad's buttons, in its own labels (Cross, Circle on a PlayStation pad), once you use it. The camera
  eases in and out of moving, on the keyboard too.
- **Rotating in the Spooner.** Hold LB with the right stick to turn the selection round (left / right) and tip it (up /
  down), hold RB with it to roll it and push a dragged thing farther or nearer, up to 120 degrees a second and finer near
  the stick's middle; a tap of LB / RB is one Turn Step. On the keyboard, Shift / Alt / Ctrl with the wheel (or Page Up /
  Page Down) turn, tip and roll it. The selection's label shows how it stands (pitch / roll / yaw) while you turn it.
- **The Spooner's object browser.** Tab (pad: Y) in Spooner Mode opens a panel where the menu sits, in the menu's
  theme, without leaving the camera: **Recent** (the last 24 you spawned, kept between sessions), **Objects**,
  **Vehicles** and **Peds** by category with their counts, and **Placed** (what the Spooner spawned or took over, with
  how far away it is). Type to search the tab (every word, in any order: "cone road" finds the road cones); Enter / A
  spawns at the crosshair, marked "Spawns here", and the browser stays open for the next one; on Placed, Enter / A
  selects it and turns the camera to it, Delete / X deletes it. The sticks still fly and look while it's open; arrows,
  d-pad, the wheel, Page Up / Down and Home / End move in it, Left / Right or LB / RB change tabs, Backspace / B go back,
  Esc / Tab / Y close it. Only the rows in view are drawn, and they point into the lists instead of copying them, so it
  costs next to nothing with all 4,760 objects.
- **Sandbox** (main menu after the Spooner, by Gamen0ut, pull request #174; asked for by Randomx6hype in #126). 24
  toys for the world around you, each with its own settings page: **Tornado** (forms 40 m ahead; what it reaches spins,
  rises and is thrown out at the top; it wanders, follows you or stays put, drawn with the game's own dust and smoke),
  **Black Hole** (opens where you look and pulls everything in; what reaches the core is deleted or piles up there;
  Collapse closes it with a blast), **Vehicle Gun** (every shot also fires a vehicle of the chosen class the way you
  aim; Launch Vehicle fires one without a gun), **Super Punch** and **Ground Slam**, **Telekinesis** (grab what you look
  at and throw it), **Shockwave**, **Force Field** and **Gravity Inverter**, **Car Rain**, **Ped Rain** and **Meteor
  Shower**, the **Freeze, Gravity, Ragdoll and Money Guns**, **Earthquake** and **Low-Gravity Cars**, and **Ejector
  Seat**, **Dash**, **Fire Trail**, **Ignition Touch**, **Chain Explosions** and **Zombie Mode**. Your vehicle and your
  bodyguards are never caught, and a story mission's peds and vehicles are never deleted. Shockwave, Ejector Seat and
  the rest can go on a key with Key Bindings. On merge: the toys that act on the world by themselves aren't kept by
  Remember Options (none starts at the next load), Turn Everything Off, Unload and Reset Kerosene stop them all, and
  what the Sandbox made is cleaned up after a hot reload only in the same run of the game. Tested in game by Gamen0ut
  (2026-12-12 to 2026-12-14, Vodka).
- **NPC gear in the Wardrobe** (Wardrobe > Clothing > Extra Pieces, EXP). The 10,001 pieces only the game's NPCs wear
  (5,887 men's, 4,114 women's), read from the game's 2,715 ped kit files, in the colours NPCs wear them: police and SWAT
  armor, duty belts and holsters, tactical helmets, military and coast guard uniforms, security and work wear, the
  animal costumes (furry suits) and their heads, named after what they are ("SWAT Torso Armor 1 (style 3)", "Police
  Duty Belt 1", "Animal Costume 5 (style 1)"), each in its category and wearable on Jason, Lucia, any model and the NPC
  Inspector's ped. Each goes on by the key the game itself uses for NPCs; when one loads or shows nothing, the piece's
  other keys for the same look are tried and the one that shows is kept for the session. Asked for by TheAngryPenguin.
  Shoes and the animal costume checked in game (Vodka); the rest in the simulator.
- **Extra Pieces groups.** Extra Pieces opens with groups that gather pieces from every category (they stay in their
  own lists too): **Tactical & Military Gear** (453: body armor, tactical, army and combat pieces, ski masks,
  respirators), **Police & Security Gear** (159), **Novelty Masks** (79: the Senator Mask, Creepy, Old Person,
  Caricature, Bigness, Luchador and Hockey masks), **Costumes** (64: the animal suits and the masks that are their heads,
  the onesie, the bondage suit) and **Uniforms & Workwear** (144: hazmat suit, surgical mask, flight helmet, work wear). Spawn by Hash and Wear by Hash
  find them by name, or by a group's name ("tactical military", "novelty masks"). Asked for by TheAngryPenguin.
- **Peds in 27 categories** (Model Changer, Ped Spawner, Spawn by Hash). 2,540 peds: 2,236 people and 304 animals, sorted
  by their names and the game's own ped data (personality, relationship group, loadout) instead of 809 in Mission &
  Other (now 222). New lists: **Celebrities & Cameos** (Kodak Black `cs_tal_kb`, Sexyy Red `cs_tal_sr`, four cameos,
  Jimmy De Santa), SWAT & Tactical, Military & Coast Guard, Security & Guards, Fire & Medical, Criminals & Prisoners,
  Arcade Games, Beach & Water, Sports & Fitness, Nightlife & Entertainment, Shops & Retail, Food & Drink, Tattoo &
  Salons, Trades & Labor, Drivers & Transport, Story Missions, Random Events, Exploration & Secrets and Mannequins;
  mission peds the game calls gang members or cops join Gangs and Police & Law. 11 models that weren't listed:
  player_story000_01 (Jason), cs_bret_vogel, cs_isabella, cs_jose_bermudez, cs_mister_mangrove, cs_party_exassist,
  cs_yasmani_cabrera, ag_beuz_f_00, ag_beuz_m_00, ex_dtchdt_m_01, m_clb_tower_m_01. ESP groups follow (security, SWAT,
  military and coast guard count as police). From DurtyFree's gta-vi-data-dumps (the game's ped data) and the Vice
  Viewer VI name list.
- **Ctrl+V pastes into every text box**: Spawn by Hash, Spawn by Model Name, the searches, names, coordinates. The
  clipboard's first line, up to the box's 40 characters (a longer paste is cut, and a notification says so); other
  Ctrl+letters no longer type a letter. From Gamen0ut's #121.

- **Reset Kerosene** (Settings > Reset Kerosene, issue #101 by tomycrosound). **Reset Settings to Defaults** puts every
  option back to how Kerosene comes: the switches, numbers and lists, Remembered Options, hotkeys and pad combos, Key
  Bindings, the menu's position, size, colours, theme and language, NEW tags, Experimental Options, the Training Levels
  locks and Body Shape. Effects are switched off first (Body Shape's own body back), ViceHook's Reload Plugins key goes
  back to Insert, the files that hold them (settings.ini, training.ini, bodyshape.ini) are moved into
  `Kerosene\backup\reset-<date>-<time>\`, and Kerosene reloads, so every option starts from the default it has built in;
  until then nothing can write the old files back. With a ViceHook that can't reload plugins it finishes at the next game
  start. **Reset Characters to Original** puts Jason and Lucia back as they were before Kerosene: Stay Undressed, Body
  Shape and the training locks off, out of any model or character's look, each from their first good restore point.
  **Reset Everything** does both. Each asks for a second press. Saved outfits, Saved NPCs, saved vehicles, places,
  loadouts, Saved Character Looks, Spawn by Hash's Recent and the restore points stay; the game's own progress is never
  set back.
- **Restore Character (Failsafe)** (Player > Model Changer, and the Wardrobe). Kerosene keeps a restore point for Jason
  and Lucia by itself: once a session when they're settled in your control, and again right before the first change
  you make (a Wardrobe piece, Take Off Everything, an outfit, Wear Their Look, a model change, Character Looks, Body
  Shape) if the look changed since. Every piece 1:1 with its key (a keyless piece gets the key the Wardrobe builds for
  it), their wardrobe's worn pieces and their model, only from a whole look: a head and a body, never invisible, in a
  character's look, as a model or mid-rebuild. Each lead keeps the latest point and the first good one, which later
  sessions never replace, so a session that starts on a damaged save still has the good look. Kept in
  `restore_point.ini` (a few KB, written in the background only when it changed), one log line per point, nothing on
  screen, and no reads once the session's point is taken. Restore Jason / Restore Lucia (from the latest or the first
  good point) works when the character is invisible and nothing else restores them: Stay Undressed and Wear Their Look
  stand down, you're put back in the lead in their own body, their wardrobe goes back as it was, the game builds them
  once from their story record, a head and body it leaves out go back on by their keys (else with their own model's
  look 0, the #149 workaround), then every saved piece 1:1; the result is checked and kept as their clean look, and
  you're told to save the game so the fix replaces the damaged look in your save. Restore Both Characters does both
  leads (and Reset Kerosene's characters part, #101); Save Current As Restore Point keeps what you wear now. From the
  reports of an invisible Jason in #149 by drako3333 and an invisible Lucia in discussion #140 by j4n3dyn4m1t3.
- **Swap Character** (Player > Jason & Lucia). Swaps you to the other lead where you stand, the way the game's own
  character swap does (on foot, in free roam, when the story lets you switch); the one you leave stays beside you as
  your partner, and the row shows who you'd swap to. Before it, the only swap was Match Body's, and Bring Other
  Protagonist, which only moves the other lead to you, was often pressed for it. A save keeps whoever you play when you
  save, and the notice says so. From the reports of players stuck as Lucia on the Kerosene Discord.

### Fixed

- **No more walking on the spot in Spooner Mode, the Detached Freecam, Ghost Observer and Noclip** (in game, Vodka).
  The left stick, the triggers and the pad's buttons still reached the game while your character was frozen, so they
  walked (or drove) on the spot, and in Spooner Mode with the menu open WASD did too. Now the game gets none of the pad
  in these modes (Kerosene's filter on the game's own pad reading leaves out the triggers and the left stick as well as
  the buttons), nor the keyboard. In the freecam and Spooner Mode the right stick turns the camera itself (where the
  game's pad reading can't be reached it still turns the game's camera, which they follow); in Noclip the game's camera
  keeps the right stick. The freecam's right stick is curved like the Spooner's.

- **BuckMe money you can spend** (Player > Cash & Bank, issue #53 by fulltunn101; pull requests #98 by realKarasu and
  #125 by Størm). Add BuckMe wrote the number into the account's item: the balance showed, but the game refused purchases,
  the ATM and transfers to family savings until a reload, and once the account's limit had risen with the story ($500,000
  in Dantasstic's game) the number didn't show at all. Add BuckMe now pays in through the game's own transaction, as a
  deposit (the steps of the game's cash credit, with the bank's currency definition, so the game itself spreads the money
  over the account's slots), up to the account's own limit: "That's all BuckMe holds for now" says when it's reached, and
  "the account is full for now" when nothing more fits. **Set BuckMe** is back: it raises the balance to the amount by
  paying in the difference, and never lowers it (the game takes money out only through a spend or a transfer).
  **Lock BuckMe** pays back what you spend the same way, as a job, waiting 10 s after a refill that didn't take so nothing
  is paid twice. Your story character's account only (not a model's). Where the game's code isn't the expected one, the
  rows are N/A instead of writing the number. Merged from #98 (the transaction, the account limit, Lock BuckMe) with #125's
  call details (the new transaction's fourth argument passed as 0, the change record zeroed, the slot list checked);
  left out: #98's Set BuckMe, which wrote the account down to $1 by hand before paying in (a hand-written balance is what
  blocks the bank), and #125's fallback, which wrote extra money into the last bank stack (the savings account, per
  `research/cash/NOTES.md`). Kerosene-VN's notes (Nihtmaere) on hand-written balances helped. Not checked in game yet.
- **Match Body no longer leaves you stuck as the other character.** Wearing a woman's look as Jason (or a man's as
  Lucia) with Match Body on swaps you to the lead whose body fits it, a real story swap. Nothing remembered it: Revert to
  Yourself took the look off but left you the other lead, Restore Original Character said "You're already your own
  character" (Lucia is one), and a save made then loaded you as Lucia with no button that swapped back. Now Kerosene
  remembers the swap (in `state.ini`, across game runs) and undoes it: **Revert to Yourself** and **Restore Original
  Character** take the look off and swap you back, Reset Kerosene's characters part ends on the lead you started as,
  and the swap's notice says how to undo it. It's forgotten as soon as you're that lead again some other way (the
  story's own switch, Swap Character, a reloaded save), so a swap the story makes is never undone. A swap that can't
  happen now (in a vehicle, a mission) says why and is kept for the next press. A save made after a swap in an earlier
  build has nothing remembered: Restore Original Character then names who you are and points to Swap Character.
  Reported by players on the Kerosene Discord.

- **A look without a head or body is never kept as the character** (#149 by drako3333, discussion #140 by
  j4n3dyn4m1t3). After Wear Their Look, the way-back guard could store an invisible lead (only eyes, teeth and clothes)
  as their clean look in `wear_look.ini`, and the way back then reported them "back exactly as they were" and put that
  look back. Now the guard only keeps a lead with a head and a body, the way back repairs one without (by key, else
  their own look 0) instead of keeping it, Original Outfit is never remembered from a worn look, a model or a broken
  lead, and Restore Original Character on a headless or bodyless lead runs the repair instead of saying "You're already
  your own character".
- **No search in the background.** #134 searched the game's memory (up to 64 MiB) every few seconds even with no
  Training page open and no lock; now it searches only while one is open or a lock is on.
- **Locale-safe notifications.** Training's messages (#134) are translated once, not twice.
- **Masks and the game's own pieces stay on, and save with your outfits** (TheAngryPenguin's report). A mask the game put
  on (bought in its shop, from a mission) or an NPC piece was gone after any change made in the Wardrobe, after Put
  Clothes Back, and after wearing a saved outfit, and Save Current As didn't keep it: the game rebuilds the look from
  the wardrobe, and those pieces aren't in it or have no key in their record. Now they're put back by their key (or one
  built for them) unless the new piece takes their place; outfits save every piece worn, whoever put it on, and wear
  it back 1:1; Put Clothes Back after Take Off Everything brings back the game's pieces and the ones put on with
  Kerosene too; Original Outfit is remembered 1:1. Opening and browsing the Wardrobe's pages takes nothing off (all 18
  checked in the simulator).
- **NPC gear that didn't go on** (in game, Vodka). Some Extra Pieces never loaded (the Bondage Suit: "didn't load. Try
  again") and some were taken by the game but showed nothing (SWAT Torso Armor, Military Belt Gear: "nothing changed on
  screen"): their keys named an item that holds no record of its own, or a family's top item no NPC wears. Every NPC
  kit piece now goes on by the item that holds its record, the one NPC outfits reach first, and 577 kit table and story
  pieces with the same fault by their record's holder. Keys carry the byte the game sets in its own (0x04), so a saved
  piece matches what the game keeps.
- **NPC gear that took 6 seconds and then didn't load.** The game only knows an NPC piece while the kit of a ped model
  that wears it is registered; asking for the piece never brings that kit in. Its global kit is always in (the catalog
  and about a third of the NPC pieces load at once). For the rest the Wardrobe now asks for the look of a ped model whose
  kit defines the piece first, the way a ped of that model does, and keeps that kit registered while the piece is kept;
  a piece the game can't know is never asked for, so nothing waits 6 s for nothing, and a piece whose kit didn't come
  in says so.
- **Extra Pieces slow to answer and taking pieces off** (in game, Vodka). A pick that didn't load held up the Wardrobe
  for 6 s per item it could go on by, and every click on it queued another wait. Now all of a piece's items are asked
  for together and waited for 6 s in all (only pieces the game knows: see above); a piece that didn't load fails at once when picked again this session and
  says the game didn't load it earlier; a second click on a piece still loading is the same pick, and picking another
  piece stops the wait for the first. A piece picked while it was already on was taken off as "nothing changed"; now it
  stays on and the notification says it's already worn. Each pick gives one notification. The Extra Pieces pages work
  out their lists once instead of going through all 11,379 pieces on every open, long pages have a search, and the page
  in view isn't rebuilt after each piece goes on.
- **Animal costumes without their heads.** The game's animal suit has no head of its own: the NPC outfits that wear one
  put a novelty mask on with it. Animal Costume 1 (styles 2 and 3), 5 (style 2) and 6 (style 1) now go on with their
  head, in place of any mask you had on ("with its head"), and the heads are listed as "Animal Costume N Head" in
  Costumes and Novelty Masks. The game gives the other three no head.
- **Six animals that don't exist** (the a_c_* models from an old name list, such as a_c_alligator_01) are gone from the
  lists; the game's own are the cr*_ models (DurtyFree's ped data). An animal in Wear Their Look no longer counts as a
  man's body.
- **Wardrobe memory and lag over a long session.** A kit registered for an NPC piece stayed in the game's memory for the
  rest of the session (up to 24, each asked for every 3 s); now it's let go once none of its pieces has been worn for
  2 minutes, and registered again when one is picked. Put Clothes Back puts back a piece the game had put on with no key
  in its record (a kit piece) instead of counting it as one that didn't load. The Peds page and Saved NPCs read
  saved_npcs.ini once instead of once per slot (with the Peds page open, up to 200 reads a second). Dressing Jason or
  Lucia no longer writes to freed memory when the game despawns them during the change. Training Levels' search for a
  lead it can't find (a lock for a lead who isn't loaded) waits longer between passes, 2 s up to 30 s, instead of
  reading 64 MiB of game memory every 2 s for the rest of the session.
- **install.bat and update.bat work with a ^ in a folder's name.** A larp, Vodka or mods folder pasted, dragged in or
  found with a ^ in its path (`C:\Games^1\larp`), or a zip extracted into one, reached the installer's checks with each
  ^ doubled, so it said the folder wasn't larp's or couldn't copy there; update.bat had the same trouble handing such a
  folder to install.bat. Now every path arrives exactly as it is. A path pasted with spaces before it works too, and
  install.bat waits for foxhound and Ocean Drive to close (they load from VIctory's mods folder) as it does for VIctory.

### Changed

- **Release builds leave out the developer lab.** The lab (`lab.run` commands for testing in a running game) shipped in
  every build: a part that takes commands from a file, captures the screen and presses keys is what antivirus engines
  flag a DLL as remote-control malware for (the 0.11.1 report on VirusTotal), and every player's game looked for
  `lab.run` every 3 seconds. Now only a developer build has it (`build.bat lab`, or `build_lab.cmd`), and `release.bat`
  refuses a `Kerosene.asi` that still has it. Nothing in the menu changes. A `lab.run` left in your Kerosene folder is
  ignored, and ViceHook.log says so once.
- **Every file in the zips now says who made it and which version it is.** `Kerosene.asi`, `ViceHook.dll` and the larp
  loader (`xinput1_4.dll`) had no publisher, product name or version, which antivirus engines count against an unknown
  DLL. Now Properties > Details shows each one's name, version, makers, MIT license and source link, and Kerosene's
  matches the version in its menu. The loader names ViceHook, not Microsoft (ViceHook 0.3.5, in both zips).
- **install.bat no longer asks PowerShell to bypass its execution policy.** The flag did nothing there (the policy
  covers script files, never the short commands the installer runs), but it is one of the phrases antivirus engines
  flag a .bat file for. The installer works exactly as before.

### Developer notes

- The menu for the website: `docs/menu.json` is the whole menu as the code builds it (every page from the main menu,
  each row's English label, description, kind, value, EXP / N/A and NEW of this release series), written by the
  simulator (`KEROSENE_SIM_DUMP=json`, `menuExportJson` in `tests/sim/dump_test.cpp`) through `tools/export_menu.sh`.
  The website's menu replica and its "What's in it" are built from it; run the script before a release when the menu
  changed.
- Restore failsafe: `src/failsafe.cpp` (`failsafe::tick`, `beforeChange`, `health`, `restoreNow`); hooks are one line
  each in `wardrobe.cpp` (the change entry points, `rememberOriginal`, `buildKey` / `wearExactly` wrappers),
  `wearlook.cpp` (`start`, the guard's clean state, `restoreLead`'s result; `lookLeft`, `standDown`, `adopt`),
  `game.cpp` (`setPlayerModel`, `playAsNpc`), `bodyshape.cpp` (`touch`) and `peds.cpp`. Simulator: the restore failsafe
  block after the Wear Their Look tests.
- The lab: `src/lab.cpp` compiles only with `KEROSENE_LAB` (Windows); without it `lab::tick` is a one-time check for a
  leftover `lab.run`. `build.bat lab` passes `/DKEROSENE_LAB` (the argument only: an environment variable can't slip it
  into a release, since `release.bat` hands its environment to `build.bat`); `build_lab.cmd` runs that. `release.bat`
  step 1b fails if `build\Kerosene.asi` holds the import names `SendInput`, `PrintWindow` or `StretchBlt` (only
  `lab.cpp` uses them). The release `Kerosene.asi` no longer imports `SendInput`, `PrintWindow`, `StretchBlt`, `GetDC`
  or `CreateCompatibleBitmap`.
- Version info: `src/Kerosene.rc` (a `VERSIONINFO` made from `src/version.h`, so a version bump needs nothing else;
  `version.h` skips its `#pragma once` under `RC_INVOKED`). `build.bat` compiles it with `rc.exe` (Windows SDK, on the
  path in a VS developer prompt) into `build\Kerosene.res` and links it in; with no `rc.exe` it builds without and warns.
  ViceHook 0.3.5 (`larp-support`): `src/version.h` is its version (`kHookVersion` in `core.cpp`, now 0x000305, and the
  `VICEHOOK_VERSION_STRING` its `build_and_publish_vicehook.cmd` prints), and `src/version.rc` / `loader/xinput1_4.rc`
  are in CMake's sources for `ViceHook` and `ViceHookLoader`. `release.bat` step 2b fails unless `Kerosene.asi`'s
  ProductName is Kerosene and its FileVersion and ProductVersion are `KEROSENE_VERSION_STRING`, and both ViceHook DLLs
  have ProductName ViceHook (Windows' own reader, as Properties shows it).
- install.bat and update.bat (0.12.0): a path reaches a CALL as `"%%NAME%%"`, never `"%NAME%"` (CALL doubles every
  `^` in its text and expands `%%NAME%%` after that); a FOR variable or `%1` goes into a variable first (`set
  "KS_F=%%~fF" & call :x "%%KS_F%%"`; no variable named after a FOR letter on that line). update.bat starts install.bat
  without CALL: its command line is in variables, run with delayed expansion as `cmd /d /c ""!KS_I!" ... "!KS_ARG!""`,
  and `/list` lines reach `:add_copy` in `KS_1`..`KS_5`. No `-ExecutionPolicy` anywhere in the zips' scripts:
  `release.bat` refuses one, and `tests\installer` checks it (U16). Tests C1 to C4: a ^ in a named, searched, zip and
  updated folder (`:runq` starts install.bat the way update.bat does).
- NEW tags: 0.12.0 is a new release series, so the 0.11.x tags no longer show; the Spooner and Sandbox pages are new
  (`Menu::newIn`, NEW on their home rows until opened), and Training Levels, Swap Character, Restore Character
  (Failsafe), Reset Kerosene, Spawn by Hash and the Spooner Mode hotkey are new rows. `KEROSENE_SIM_NEW` checks the
  0.12.0 tags across two sessions.
- BuckMe: `wallet::bankCreditSupported`, `creditBank`, `topUpBank` and `guardedBankPay` in `wallet.cpp` (seven
  signature-checked RVAs, SEH-guarded, the same as #98 and #125); Add / Set / Lock BuckMe in `player.cpp` (`buckChange`,
  `moneyLockTick`). Lab: `wallet bank pay N` and `wallet bank topup N`. `wallet::add` / `set` on the Bank bucket stay for
  the lab only.
- Lead swap: `game::swappedFrom` / `noteSwap` / `homeLead` / `swapBack` in `game.cpp` (`swapped_from` in `state.ini`,
  dropped by `transformTick` once you're that lead again); `wearlook::start` notes Match Body's swap, `revert` and
  `swapBackSaying` undo it, `peds::restoreOriginal` calls it after the look is off, `failsafe::restoreBothNow` ends on
  `homeLead()`. Swap Character is `player.cpp` (`swapCharacter`, `testSwap`). Simulator: in the Match Body block.
- `tests/sim`: the character attribute natives (0x0CDE8ACB5D22736D, 0x5BEA2E0B99571F5A, 0xC9441974E6FA0BD7) and the
  ped's attribute ranks are simulated; `training_test.cpp` checks the rewards, Max Out Training and an idle search.
  #160's promotion requests need a ViceHook export no release has (`requestStoryWorkout`), so only its attribute map
  and research were taken; #100's Fitness page (muscle, weight, body type, Apply Body Now) isn't merged, only its
  setter and character keys are used. `research/training/NOTES.md`, `release/THIRD-PARTY.txt`.
- Wardrobe: `tools/re/wardrobe_audit/scripts/npc_kits.py` decodes the ped kit files (`character_kits_streamed.rpf`,
  `.#kit`, a PSO-like resource: piece definitions with item id, parent, MetaPed category and records of pack, tint and
  drawable, and the outfits as item and pack) into `npc_kit_items.json`; `tools/re/gen_wardrobe2.py` writes them to
  `src/wardrobe_catalog.inc` as kind 4 with `kThemes` / `kThemeItems` for the groups (catalog rows, ids and string
  numbers unchanged). `wardrobe.cpp`: `builtKey`, `keepWorn` (and Put Clothes Back), keyless pieces saved as keys,
  `extra()` indexed. `research/wardrobe/NOTES.md`. Simulator: the groups, kit pieces on by their keys, every page
  opened with a keyless mask on, Put Clothes Back before and after Take Off Everything.
- Peds: `tools/gen_ped_categories.py` rebuilds `data/peds.txt` and `src/models_default.inc` from the model names and
  DurtyFree's gta-vi-data-dumps `peds.json`, naming 2,164 of its unnamed records from the Vice Viewer VI name list;
  `src/ped_bodies.inc` regenerated. `KEROSENE_SIM_KITS` points the simulator at another ped name list.
- NPC kit loading (research/wardrobe/NOTES.md, KIT_LOADING_RE.md, KIT_LOADING_DATA.md): the game resolves a MetaPed item
  only through its item database, filled by registered kits (the global character_kits_streamed.zmt always; a ped
  model's kit while a look of it is asked for). `npc_kits.py` writes kit_pins.json (kKitPins), kit_record_holders.json
  and the costume heads (kKitWith); `wardrobe.cpp` ensureKit / keepPin / pinTick / pinsInUse, `looks::pinKit`.
  Simulator: `metaped::simUnregistered`, `looks::simPin`.
- Reset Kerosene: `src/reset.cpp` (`resetkero::buildMenu`), `util::holdFiles` (writes to a moved-aside file dropped until
  the reload), `ui::vhReloadable`, `bodyshape::resetAll`, `failsafe::restoreBothNow` / `havePoint`. Simulator: the main run
  (no reload export: finishes at the next start) and the keybinds run (the reload asked for).
- Credits: TheAngryPenguin (the NPC gear, masks and costumes, and the mask report); drako3333 (#149) and j4n3dyn4m1t3
  (discussion #140), the invisible Jason and Lucia behind Restore Character (Failsafe); tomycrosound (#101), Reset
  Kerosene; DurtyFree's gta-vi-data-dumps and the Vice Viewer VI name list (the ped categories). Daniel210191 (#134), codeApe-7 (#160), Syarx (#100); research: worldsmith by worldsmithh, and the Game
  Modes and Shared script listings on leonidapedia.wiki that #160 checked its field map against. Asked for by EgoHeroic
  (#168). Gamen0ut (#121, Ctrl+V; #174, the Sandbox, asked for by Randomx6hype in #126). realKarasu (#98) and Størm (AC-Storm-YT, #125), BuckMe through the game's own
  transaction; fulltunn101 (#53) and Dantasstic, the BuckMe reports; Nihtmaere (Kerosene-VN), the notes on
  hand-written balances. Players on the Kerosene Discord, stuck as Lucia after Match Body (Swap Character). Kyuhl (#106): the Spooner,
  and the object create written first for it (`vspawn::object`, `game::createObject`, shared by Spawn by Hash, the
  Spooner and the Sandbox).
- Spooner: `src/spooner.cpp` (from #106; `spooner::tick` after `freecam::tick`, `drawHud`, `off`, `recoverAfterReload`,
  `shutdown`), `data/objects.txt`, `ui::Hotkey::Spooner` (`spooner_key`, inserted before Reload Plugins with an
  automatic key on every layer), `game::rotUnitsKnown`. Its pages set `Menu::remember = false`; its own settings are
  `spooner_*` keys in settings.ini, and `spooner_active` in state.ini (the hot-reload recovery freecam and Noclip use).
  Simulator: the Spooner block (F6 on and off, flying, the page, its settings, the Hotkeys row, the object browser by
  keyboard) and the pad run (`KEROSENE_SIM_PAD=1`, now in `run_sim.sh`: flying, looking, the dead zone, the browser,
  rotating). The object browser: `Browser`, `browserRebuild`, `browserInput`, `drawBrowser` in `spooner.cpp`, drawn with
  `ui::panelLook()` / `panelHGrad` / `fitText` / `textWidth` (the theme in effect) and `ui::padButtonName`; Recent is
  `spooner_recent` in settings.ini.
- Pads: `pads::keepCameraPad(rightStick)` / `cameraPadKept()`. The GameInput `GetGamepadState` stub (v2, 147 bytes, its
  nasm source in `pads.cpp`) zeroes the triggers and left stick while `zeroUntil` (+48) and the right stick while
  `zeroRUntil` (+56) is ahead; an older copy's stub after a hot reload is told apart (`kStubV1`) and replaced by one that
  calls what it called. The emulated Xbox pad leaves them out too.
- Sandbox: `src/sandbox.cpp` (from #174; `sandbox::tick` after `world::tick`, `reset` in Turn Everything Off, Unload
  and Reset Kerosene, `recoverAfterReload`), `research/sandbox/NOTES.md` (what each toy is built on, the particle
  effects). `sandbox_state.ini` lists what it made, with the game's process id, for the cleanup after a hot reload.
  Simulator: the Sandbox block (the page, Meteor Shower on and off, Remember Options, the reload cleanup).
- Spawn by Hash (`src/hashspawn.cpp`) goes through each kind's existing path: `vehicles::spawnKey`, `peds::spawnKey` /
  `becomeKey`, `wardrobe::wearItem` / `takeOffItem`, `vshop::fitByHash` (the slot from the game's item-slot native
  0xAC7E989CA0303B7A), `weapons::giveMe`, `vpresets::applyKeepingBody`; objects through the new `vspawn::object` and
  `game::createObject` (task type 0x5A67CA801EB43EC7, VI_CREATE_OBJECT_ASYNC, ViceHook's `docs/SPAWNING.md`).
  `tests/sim/hashspawn_test.cpp` (`KEROSENE_SIM_HASH=1`, then `=2`): parsing, every kind, the page's actions, objects,
  Recent across a restart, and every native's cell count (the Mod Shop's four-cell fit excepted, as in game).

## 0.11.1-alpha (2026-12-12)

**Smooth again with Kerosene loaded: no more stutter after Wear Their Look, no more hitches on a steady beat, and one menu
where Lossless Scaling showed two or the screen went black.** Once
Wear Their Look had been used, Kerosene kept watching Jason and Lucia every session, even with the look off, and on some
games it rebuilt them over and over: a stutter on a fixed rhythm, and for some players 2 FPS that stayed after a restart
until Kerosene was unloaded. Deleting `wear_look.ini` was the workaround; it isn't needed any more, and the file can
stay. Everyone also loses a few small hitches that came every second or two, and the menu no longer blacks out the
game or shows twice with Lossless Scaling (ViceHook 0.3.4, in both zips).

Thanks to [nathanielpj90-ctrl](https://github.com/nathanielpj90-ctrl) ([#116](https://github.com/ACDevkit/Kerosene/issues/116)
and [#117](https://github.com/ACDevkit/Kerosene/pull/117): the diagnosis, measured under Vodka, the first fix, and the nail
job that kept Restore from ever finishing), [GoodSmarts](https://github.com/GoodSmarts)
([#124](https://github.com/ACDevkit/Kerosene/pull/124): the guard rebuilding a lead after a look of their own model;
co-author), [Syarx](https://github.com/Syarx) (the same lighter wardrobe reads, in
[#66](https://github.com/ACDevkit/Kerosene/pull/66)), [Eisbrecher17](https://github.com/Eisbrecher17), [olegend965](https://github.com/olegend965) and
[BryanHf2](https://github.com/BryanHf2) ([#119](https://github.com/ACDevkit/Kerosene/issues/119): the stutter on a fixed
rhythm, and that deleting `wear_look.ini` stopped it), [Gage97022751](https://github.com/Gage97022751)
([#123](https://github.com/ACDevkit/Kerosene/issues/123): 2 FPS after changing models) and the players who reported it on
Discord. Three fixes from pull requests come with it: [Gamen0ut](https://github.com/Gamen0ut)'s
[#114](https://github.com/ACDevkit/Kerosene/pull/114) (Heat during a chase, his own [#113](https://github.com/ACDevkit/Kerosene/issues/113)),
and [akarakalp](https://github.com/akarakalp)'s [#111](https://github.com/ACDevkit/Kerosene/pull/111) (Density None,
reported by [ryleymcc](https://github.com/ryleymcc) in [#52](https://github.com/ACDevkit/Kerosene/issues/52)) and
[#112](https://github.com/ACDevkit/Kerosene/pull/112) (deleting a vehicle). For the menu's window:
[DeVerino-DVR](https://github.com/DeVerino-DVR) found why it blacked out the game, with the fix, and [lol9h](https://github.com/lol9h) reported it
([#47](https://github.com/ACDevkit/Kerosene/issues/47)); [SgtBlade](https://github.com/SgtBlade) and [BlueRigby](https://github.com/BlueRigby) reported the double menu with Lossless Scaling
([#61](https://github.com/ACDevkit/Kerosene/issues/61)), and [PizzaTimeLOL](https://github.com/PizzaTimeLOL) the stutter again ([#135](https://github.com/ACDevkit/Kerosene/issues/135)).
[fentmonster](https://github.com/fentmonster) reported a DualSense's adaptive triggers going away with Kerosene ([#108](https://github.com/ACDevkit/Kerosene/issues/108)).


**And the Vehicle section overhauled: a Mod Shop with every slot and every part of the car you're in, Wheels & Tires,
Saved Vehicles (1:1, up to 200), Brake Power, and every version of every vehicle.** All 327 models were already in
the Spawner (two independent sources agree: the game's model table and DurtyFree's GTA VI dump); what players missed
were the versions (police, taxi, lifeguard, special kits) and the parts. Thanks to [Gamen0ut](https://github.com/Gamen0ut)
([#133](https://github.com/ACDevkit/Kerosene/pull/133): the game's own slot and part lists the Mod Shop is built on,
checked in game; co-author), [fraustiz](https://github.com/fraustiz) ([#128](https://github.com/ACDevkit/Kerosene/issues/128):
the request and the method), [kellne](https://github.com/kellne) ([#86](https://github.com/ACDevkit/Kerosene/issues/86):
tuning, colours and the missing versions) and [Maksim1235678901](https://github.com/Maksim1235678901)
([#130](https://github.com/ACDevkit/Kerosene/issues/130): Auto Repair turning turrets back).

Fixed
- **Stutter and low FPS once Wear Their Look had been used (#116, #119, #123, #135).** The guard that keeps a look you took
  off from coming back read every piece on Jason or Lucia twice a second and walked the whole wardrobe inventory of both
  every 5 s, for as long as a look had ever been worn. A piece it couldn't win against (one their own save holds, a
  tattoo or make-up the look shares) sent it into rebuilding them again and again, a stall each time. Now it reads what
  they wear once a second and does nothing more while that doesn't change, and only asks the wardrobe when a piece of the
  look is really on them. It never fights tattoos, make-up or skin detail (no rebuild changes them), and a piece the game
  puts straight back after three fixes is left alone for good (kept in `wear_look.ini`, cleared by your own Restore or
  the next look). When the game keeps putting the look back anyway, the guard now stays paused until you press Restore
  (it used to start over at every game start). Restore Original Character still takes everything off.
- **Restore Original Character finishes with a nail job on (#116, #117).** A nail job put on with Kerosene (never at a
  salon, so not in Jason's or Lucia's story record) is gone after every rebuild, and Kerosene counted that as "the head
  or body differs": Restore rebuilt them again and again and never finished, and the guard went on rebuilding them,
  every session (15 FPS). Now nails, eyes, teeth, lashes and colouring go back on piece by piece like clothes, one that
  can't is left as the game built it, and only the head and body need a rebuild: one build, and done.
- **No rebuild loop after one of Jason's or Lucia's own looks (#124).** Wearing a look of their own model and taking it
  off left the guard watching their own head and body as "the look's": it rebuilt them every few seconds, on every
  save, until it paused. That look has nothing of another model's to take off, so the guard now steps aside (another
  model's look turns it on again). From GoodSmarts's pull request #124.
- **The game went black or white with the menu open, or froze (#47).** ViceHook's menu window was owned by the game's
  window from another thread, which ties the two threads' input together: while the menu repainted, Windows took the
  game for "not responding" and greyed it out, so only the menu could be seen. ViceHook 0.3.4 makes the window without
  an owner (DeVerino-DVR's fix, tested by him under Vodka), and puts it back on top only when another window covers it,
  not every half second.
- **The menu showed twice with Lossless Scaling or Magpie (#61).** They capture the screen around the game and show it
  again, scaled (and with frame generation), and their capture took the menu too: one copy in the scaled picture, the
  real one over the game's smaller window. While one of them shows the game, ViceHook 0.3.4 keeps the menu out of their
  capture and draws it over the scaled picture, at the size you see the game. Kerosene's own Hide From Capture no longer
  undoes that when it's off.
- **DualSense adaptive triggers and light bar work again under larp's forks (#108).** Since 0.10.2
  the installer put SDL 3 (`SDL3.dll`) into larp's `bin` folder whenever there was none, because plain larp read
  PlayStation and Switch pads only through it. LarpCity and larp's other forks since read DualSense and DualShock 4 pads themselves, and
  only without `SDL3.dll`: that reader is what sends the adaptive triggers, the light bar, the R2 notch and the PS5
  rumble. With `SDL3.dll` there, SDL read the pads and none of that reached the pad. Now `install.bat` (and so
  `update.bat`) looks in the layer's program for that reader: with it, `SDL3.dll` goes in only for a pad connected that
  neither the layer nor Kerosene reads (an 8BitDo in D-input mode, a generic pad; a Switch Pro pad is shown to the game
  as an Xbox pad by Kerosene), and Kerosene's own copy from an earlier install is taken out (to the Kerosene-backup
  folder) under the same rule. A layer's own `SDL3.dll` is never touched, and an empty `SDL3.keep` beside it keeps
  whatever is there. Plain larp gets it as before. In game, Kerosene says it once (and in ViceHook.log) if its own
  earlier copy is still there and keeps a PlayStation pad's adaptive triggers off.
- **Small hitches every second or two for everyone (#119).** Remember Options walked every row of every page once a
  second (now every 3 s; what you change in the menu is still saved at once), and `settings.ini` was written twice per
change on the game's frame (8-11 ms with antivirus; now once, by a background thread). The Hide From Capture check listed every
  window on your desktop every 2 s even with it off (now only while it's on), and the open menu did the same every frame
  (now once). The controller reader opened every keyboard, mouse and headset every 2 s and asked XInput about empty
  slots (now only new devices, and XInput only when one is plugged in or out). A developer file was looked for twice a
  second (now every 3 s). ViceHook asked every empty XInput slot again in one frame every 2 s (about 4 ms for a player
  with no Xbox pad); now each is asked half a second apart. The Speedometer, the Info Panel and the NPC marker changed
  every frame, so the menu's window repainted every frame while they were on; now 10 times a second, and the ESP's fade
  by distance in 16 steps. Settings' NEW count and Interiors' count were worked out every frame their rows showed (now
once a second). Wear Their Look's guard, watching Jason or Lucia after a look came off, read what they wore once a
second at 4-10 ms, nearly all of it Windows answering where the game's memory can be read; those answers are now kept
from one read to the next.
- **Heat works while the wanted stars are still on (#113, #114).** Clear Identification and the icon switches said "No
  heat", and Clear Heat found nothing, until the stars were gone. The police records were there, but their second count
  only reaches the first once the chase ends (6 / 1 or 6 / 5 during it), and Kerosene wanted them equal. A record is now
  taken with a second count from 1 up to the first. Checked in game by Gamen0ut, from his pull request #114.
- **Traffic and Pedestrian Density None now empty the streets (#52, #111).** The game's density settings only last the
  frame they're set in, and Kerosene runs on about a third of the game's frames, so the game went on making traffic and
  people on the others ("maybe a little less"). None now also switches the game's random trains and boats off (back on
  when you leave None, Turn Everything Off or unload Kerosene), shrinks the range new cars are made in, and every second
  removes the traffic or people that still appear within 100 m: never you, your cars, your bodyguards, story characters,
  anything Kerosene spawned, or (Pedestrian Density alone) the people driving the traffic. From akarakalp's pull request
  #111; reported by ryleymcc.
- **Delete Current Vehicle and Delete Last Spawned keep trying (#112).** The game won't delete a vehicle someone still
  sits in, and getting you out doesn't always land in the same frame, so it sometimes said "Couldn't delete". Everyone
  is taken out first (you're put beside it if you're still in), and the delete is tried for up to a second; the log says
  which try it took, or what held it. From akarakalp's pull request #112.
- **Reading what someone wears is far lighter.** It took several hundred system calls each time (Wear Their Look, the
  Wardrobe, outfits), up to 280 ms on the game's script thread; now it takes a handful (as Syarx found in #66).

- **Paint colours are named right in every language.** The Mod Shop named a colour from two words ("Dark" and "Red"),
  so other languages got them in English order ("Foncé Rouge", "Oscuro Rojo") and the weather's "Light" ("Leicht Rot",
  "Слабый Синий"). Each colour name is now one text ("Dark Red", "Muted Light Blue"), translated as a whole.
- **Messages that came in English now follow your language.** Why something couldn't be done ("Get out of the vehicle
  first", the wallet's and the wardrobe's reasons), hotkey conflicts, row values (On/Off, EXP, units, First Person and
  Freecam states, the compass), the speedometer's unit, ESP labels, weapon names on the weapon pages, and Jason's and
  Lucia's names in notifications: about 200 texts and 110 places in the code that showed English in every language.
- **Saved Vehicles says how many parts it saved.** The notification after saving gave the number of slots.
- **Auto Repair no longer resets turrets (#130).** It repaired the car twice a second whether it was damaged or not,
  and each repair turned a rotated turret back to the front and undid what a preset had fitted. Now it repairs a car
  only when its engine, body or tank is below full, or a tyre has burst.
- **Vehicles have their real names in English.** Other languages showed "Alvino V1", "Streamer 216-C" and "Elegy (1990)",
  English showed "Alvinov1", "216Cstreamer" and "Elegy". Every row now carries the game's own English name (its text,
  else its catalog name), and the Spawner's search finds both.
Added
- **`perf_log=1` in `settings.ini` times Kerosene's every step.** The slowest ones go to ViceHook.log every 10 s
  ("perf:" lines): send them with a performance report. With ViceHook 0.3.4 it times ViceHook's share too: keys and
  pads, the plugins' scripts, and the menu window's repaints (how many, how long, how much of the window).

- **Vehicle > Mod Shop.** Every slot the vehicle you're in has, grouped as a mod shop groups them (Performance, Body,
  Wheels & Tires, Paint & Wraps, Lights, Windows & Interior, Police & Emergency, Plates, Advanced), each part by the
  game's own English name, on at once and ticked when fitted. **Full Upgrade** fits the best engine, brakes, gearbox,
  suspension, intake and engine parts (the highest stage or level by name) and leaves the looks alone; **Random Look**
  puts a random part in every body, rim, tire, livery and light slot; **Back to Stock** puts back every part Kerosene
  changed (the last six vehicles). On every slot page, **Parts for This Vehicle** lists the parts of its other versions
  its kit doesn't sell (police bars, service liveries...) and **Every Part in the Game** every part the game has for
  that slot, with a search; those go on with the game's own add routine, which skips the shop's kit check. **Show
  Every Slot** (EXP) also lists the slots a vehicle doesn't have. Build 1.0.2.1 only.
- **Vehicle > Wheels & Tires.** Rims, tires (81 named sets: drift, drag, lowrider, off-road, mud, rally, race...),
  wheel and rim size (front and rear, in inches), width, camber, track width, rim offset, wheel spacing, ride height,
  tire grip, sidewall, tread and lettering, brake discs and calipers; **Bulletproof Tires** and **Fix Tires**.
- **Vehicle > Saved Vehicles.** Saves the vehicle you're in exactly as it is: model, kit (a police car stays a police
  car), every slot's part (paint, wrap, rims, tires, sizes, body kit, engine parts, tints, lights, an empty slot as
  empty) and every part fitted. Spawn it back any time, or **Put On This Vehicle** (Right) for a car of the same model.
  10 slots, **Add More Slots** gives 10 more up to 200; Save Current As, Rename and Delete. `Kerosene\vehicles_saved.ini`.
- **Vehicle > Performance > Brake Power**: Stock, 2x, 3x, 5x, 10x or Instant, while you brake (left trigger or S)
  rolling forward; reversing is left alone; not on boats, aircraft or trailers.
- **Every version of every vehicle.** Right on any vehicle in the Spawner opens its **Versions**: each of its kits by
  the game's name (Police Lowline, Stanier G2 Taxi...) and every preset of each (3,344 in the game, on 304 models).
  Nine kit versions the game sells that had no row are added: Police Garda, Police Como, Police Rhode, Lifeguard Verus,
  Police Verus, and second kits of the Ambulance, Bus, Packer and Scorcher.
Changed
- **The menu window repaints only what changed (ViceHook 0.3.4).** Every change (the highlight moving a row, a value,
  a notification fading, the Speedometer or the ESP) used to paint and hand Windows the whole window again, 3.7 million
  pixels at 1440p; now only the part that changed, often a few percent of it. Text is drawn from layouts kept between
  repaints instead of being laid out again each time.
- **Snow is off by default.** It repainted the whole menu window 20 times a second while the menu was open. It's off
  once for everyone (also if `settings.ini` had it on); Settings > Appearance > Snow switches it back on.
- **NEW tags cover the whole 0.11 series.** What 0.11.0 added keeps its tag in 0.11.1 until you've seen it (coming
  from 0.10 too), what you've already seen stays seen, and 0.11.1's own new rows get a tag of their own ("New in
  0.11.1."), even after Mark All as Seen in 0.11.0.

- **About** credits the Vehicles Overhaul (Gamen0ut, fraustiz, kellne, Maksim1235678901, DurtyFree's data dumps), in all
  eight languages.
- **Every language checked for 0.11.1.** All of 0.11.1's new text was reviewed in Simplified Chinese, French, German,
  Latin American Spanish, Brazilian Portuguese, Russian and Turkish against the game's own words in each (its mod shop's
  "Spoiler", "Livery", "Rims", "Tint"...), the menu's names quoted exactly in the descriptions, and the gaps filled:
  vehicle names from the game's text in each language, place names the game translates, and the four new kit
  versions. A language's own name in Settings > Language is never translated, so anyone can find theirs. Four place
  names had typos in English too (Pavo Canal, Health, Self & Happiness, Mariana's Cafeteria, Vice Beach).
- **The Vehicle page** opens on Instant Repair, Flip Upright, Mod Shop, Wheels & Tires and Saved Vehicles; Vehicle
  Modifications keeps the paint, presets, tracker, siren and nitrous. #133's ten-slot Parts page and its Full Upgrade
  row became the Mod Shop.
Developer notes
- The simulator has new Wear Their Look checks: a minute with nothing happening costs no wardrobe walk and no rebuild,
  a tattoo of the look's is never fought, a piece the game puts straight back is fixed three times and then left alone
  (also in the next session), a relapse a minute and a half later is fixed every time, and a head that comes back is
  never left alone (the guard pauses instead, also in the next session). A nail job on Jason: Restore puts it back
  and finishes in one build, or leaves the record's nails when it can't go back on, and the minute after is quiet.
  After one of Jason's own looks the guard steps aside. Density None (a walker, a driver in traffic, a story ped, someone
  150 m away, the trains), a Heat record at 6 / 1, and Delete Current Vehicle with a game that lets you out late or never
  (`KEROSENE_SIM_DELETE=1`), Snow off by default, and the Info Panel at 10 changes a second. The new checks fail on
  0.11.0. 670 checks pass, and every other run.
- [#117](https://github.com/ACDevkit/Kerosene/pull/117) skipped the guard once Restore had run. That also stopped it from
  catching a save made in the look, so the guard was made cheap instead. Its second commit found the nail job; here every
  body part a build doesn't decide is handled the same way (`metaped::buildPart`: head and body only), and its "guard off
  for good" became a pause kept until Restore.
- `install.bat`'s `:sdl3_into`: "PlayStation pad connected" in the layer's program (`findstr` on the `.exe` files where it
  loads `SDL3.dll`, as `pads.cpp` reads it in game) means larp's reader; `:other_pads` asks Windows once per run for the
  working HID gamepads and joysticks (`HID_DEVICE_UP:0001_U:0004`/`0005`, so in any language) that aren't Xbox (045E),
  Sony (054C) or a Switch Pro pad (057E 2009); `KEROSENE_TEST_OTHER_PADS` stands in for it in `tests\installer` (S7 to
  S13). In game, `pads::sdlNoteTick` speaks only of Kerosene's own earlier copy (its size and FNV-1a 64, `ourSdl`) and writes `sdl3_note=1` to `settings.ini` after its one notification.
- ViceHook 0.3.4 (`vicehook-darner`): the overlay window without an owner; raised only when another window covers it
  (`coveredAbove`); `findScaler` looks once a second, while something is drawn, for a topmost window of
  `LosslessScaling.exe` or `Magpie.exe` over at least half the game's picture, keeps the overlay out of capture
  (`WDA_EXCLUDEFROMCAPTURE`) and covers the scaled picture with the game's shape kept; empty XInput slots retried half a
  second apart. Repaints: `dirty::changed` (`src/overlay_dirty.h`) finds the part that changed between the last list
  painted and the new one (item by item, or the shared head and tail when items came or went), snapped to a 32 px grid;
  the DC render target is bound to that part alone and `UpdateLayeredWindowIndirect` gets it as the dirty rectangle
  (the whole window on a show, move, resize or failure, or past 60% of it). Text through cached `IDWriteTextLayout`s,
  boxed by their overhang metrics. Timings: `ViceHook.ini` `[debug] perf_log=1`, or `setPerfLog(TRUE)` (Kerosene's
  `perf_log=1` calls it). Kerosene: `util::writeFileSoon` / `Ini::saveSoon` (a short-lived writer thread holding its
  own reference to Kerosene.asi; `readLines` and `fileExists` see text not yet written; a `writeFile` of the same file
  supersedes it), used by `settingsm::save` and Remember Options; `perflog::add` times parts of a step (Wear Their
  Look's two checks). Tests: `dirtytest` (180,000 random changes against whole repaints) and `overlaytest`'s
  part-window check (15 changes, pixel for pixel). `settings.ini`'s Snow is now `snow2`.
- Commits: each contributor's pull request is a commit of its own before the release commit, holding only that pull
  request's lines that are in 0.11.1, as it wrote them, with its author as co-author: #111, #112 (akarakalp), #114,
  #133 (Gamen0ut), #124 (GoodSmarts); ViceHook's owner-less overlay likewise, with DeVerino-DVR (#47). The release
  commit is Ashton's alone. #117's lines aren't in 0.11.1 (the fix took another route), so it has no commit.
- #111 and #112 were written against 0.10.2 and brought onto 0.11.1 by hand. Changes from #111: one sweep for traffic and
  people together, never the game's own `CLEAR_AREA`, the drivers of traffic kept when only people are swept, and the
  trains switched back on by Turn Everything Off and Unload Kerosene. From #112: a vehicle already gone when the job
  starts isn't counted as a failure, and the vehicle's name is the translated one.
- `wear_look.ini` gains `<lead>_settled` and `<lead>_paused`; `settings.ini` gains `perf_log`. `wardrobe::wornItems` says whether the
  wardrobe could be read.
- Vehicles overhaul: `tools/re/gen_vehicle_data.py` writes `data/vehicle_parts.txt` (196 slots named from
  `_common/modtypes.zmt`, a slot's hash being joaat of its name; 13,101 part names: the story catalog's 14,401
  `vehiclemod` items, whose field +40 is the hash the fit natives take, and the wheel and tyre tables' steps; every model's
  kits from its `vehicleinfo.zmt` kit records, each tied to a catalog `vehicle` product, and each kit's presets),
  `data/vehicle_model_parts.txt` (each model's parts across all its kits' presets, 109,016) and the `title=` names and kit
  versions in `vehicles.txt` (`models::Model::title`, `models::vehicleName`). `src/vehshop.cpp` (namespace `vshop`):
  #133's `vmods::slotList` / `slotParts` for every slot, `vmods::catalog` (the whole mod item catalog with each item's
  meta slot, checked on a sample against the slot native 0xAC7E989CA0303B7A, else classified by the native a thousand a
  frame), fits checked 0.4 s later and retried once with `vmods::addPart`, batches counted together, the car's mod
  component looked up once a second (its VirtualQuery costs ~3 ms under larp). `src/vehsaved.cpp` (namespace `vsaved`):
  `vehicles::spawnWith` runs the restore on the worker after the Spawner's own steps; a saved vehicle always spawns as a
  version, so No Trackers never swaps in a tracker-free preset. Changes from #133: every slot, not ten; Full Upgrade
  only on performance slots, and by "Stage" / "Level" in the part's name before "the last listed"; Back to Stock for
  every slot changed, on the last six cars; named parts. The simulator's `KEROSENE_SIM_SHOP=1` (39 checks: the Mod Shop
  with a fake mod component, Full Upgrade picking Stage 4 when Stage 3 is listed last, Back to Stock, a part the kit
  doesn't list, Saved Vehicles saved, put on and spawned with every part, Add More Slots, Brake Power at 5x and Instant,
  rolling back untouched, Auto Repair, the game's names and the Versions page); every other run passes. `test_build.cmd` copies `vehicle_parts.txt` and `vehicle_model_parts.txt` on an update too (without
  them the first in-game test showed empty Mod Shop pages); the Mod Shop now says when the file is missing, logs what the game
  lists for each car (`mod shop: <car>: N slots, M with parts listed`), shows a slot's other-version or catalog parts right on
  its page when the shop sells nothing there, and lists the slots with parts first.
- Part names (0.11.1, after the first in-game test showed many "Part 1A2B3C4D"): `gen_vehicle_data.py` now reads each
  kit's own item list (the kit record's +32 count, +40 pool reference: 25,934 items over all models, what the game's slot
  lists offer) and names 23,298 parts: the catalog's English names (11,461, the only names the game itself has), file names
  made readable ("Damaged Front Bumper 3"), and a shared table's kind and place ("Rim Colorway 12", "Livery 37"). In game, a
  part the game gives a colour (the paint RGB native) shows it: a named paint with its hex ("Jade #2E8B57"), an unnamed one
  in words ("Dark Red #8B1E1E"). 15,872 parts are a model's own with no name anywhere in the game's files: they show as
  "Spoiler 3 (factory)", after the named ones.

## 0.11.0-alpha (2026-12-11)

**Become anyone and keep the story, outfits that come back 1:1, any menu row on a key, Auto Drive, Super Jump, Heat,
and the menu in eight languages.** Wear Their Look keeps you Jason or Lucia in anyone's look, so missions, the phone
and shops keep working, and Restore Original Character always brings you back exactly as you were. Saved outfits come
back piece for piece in about a second, and every one of the Wardrobe's 6,311 pieces is named and in the right list. Key
Bindings put any row of the menu on a key, a combination or two pad buttons, every hotkey works on a controller, and
your options are remembered between sessions. Also new: Heat, health regeneration and armour, Super Jump, Auto Drive,
Grip, Vehicle Jump, a Police Siren, an update check, a reorganized menu, a Christmas banner, and French, German, Latin
American Spanish, Brazilian Portuguese, Russian and Turkish.

Thanks to [Gamen0ut](https://github.com/Gamen0ut) ([#59](https://github.com/ACDevkit/Kerosene/pull/59), [#62](https://github.com/ACDevkit/Kerosene/pull/62), [#67](https://github.com/ACDevkit/Kerosene/pull/67), [#70](https://github.com/ACDevkit/Kerosene/pull/70), [#71](https://github.com/ACDevkit/Kerosene/pull/71), [#72](https://github.com/ACDevkit/Kerosene/pull/72), [#109](https://github.com/ACDevkit/Kerosene/pull/109): Remember Options, Heat,
Super Jump, the Police Siren, Grip, Vehicle Jump and Key Bindings, with the research behind them), [SixEyedVixen](https://github.com/SixEyedVixen)
([#68](https://github.com/ACDevkit/Kerosene/pull/68): health regeneration and armour), [akarakalp](https://github.com/akarakalp) ([#94](https://github.com/ACDevkit/Kerosene/pull/94), [#92](https://github.com/ACDevkit/Kerosene/pull/92), [#51](https://github.com/ACDevkit/Kerosene/pull/51): Auto Drive, the new hotkeys,
Turkish), [urattems](https://github.com/urattems) ([#80](https://github.com/ACDevkit/Kerosene/pull/80): French) and Guilherme ([#73](https://github.com/ACDevkit/Kerosene/pull/73): Brazilian Portuguese); to [BrianFinch-1](https://github.com/BrianFinch-1)
([#75](https://github.com/ACDevkit/Kerosene/issues/75)), [Shametal](https://github.com/Shametal) ([#25](https://github.com/ACDevkit/Kerosene/issues/25)), [IAmZT90](https://github.com/IAmZT90) ([#76](https://github.com/ACDevkit/Kerosene/issues/76)), [xiaomingwa](https://github.com/xiaomingwa) ([#89](https://github.com/ACDevkit/Kerosene/issues/89)), [kleokaye-del](https://github.com/kleokaye-del)
([#40](https://github.com/ACDevkit/Kerosene/issues/40)), [0x4D6174](https://github.com/0x4D6174) and [joe85](https://github.com/joe85) ([#41](https://github.com/ACDevkit/Kerosene/issues/41)) for the wardrobe and Model Changer reports; to [gtxyy](https://github.com/gtxyy)
([#77](https://github.com/ACDevkit/Kerosene/issues/77), [#78](https://github.com/ACDevkit/Kerosene/issues/78)) for asking for Remember Options and the waypoint hotkey; to TreehunterAPP (Discord) for the
LarpCity controller report; and to a user in the Fluxer community for the Reload Plugins key.

Fixed
- **The Chinese menu was missing texts and places, and some names were half English.** 223 menu texts, 456 places,
  69 wardrobe pieces and the new pages had no Chinese; they do now. Every place name is the game's own Chinese where it
  has one (罪恶海滩, not "罪恶 海滩"), the animation names read as Chinese instead of word by word, the weapon names are
  the game's own (橄榄球 for the football, 开球杆 for the driver), and 255 older texts were corrected (Lucia is 露西娅 as
  in the game, Heat 关注度, Criminal Profile 犯罪侧写).
- **Some rows and notifications stayed in English in every language.** "Search in ...", "Spawn ..." / "Become ..." on
  Story Characters, the busy line of a running job ("Changing model to ...", "Wearing ..."), "Not available: ..." with
  its reason, the loadout descriptions, the blip styles and icons, "(auto)" after a hotkey and "PEAK" on the
  speedometer were put together from English pieces; they're translated now. A count's plural "s" ("3 pieces") no
  longer shows up in other languages ("3 个部件s").
- **The installer takes the file you start the game with.** Dragged onto its window after [2], or dropped onto
  `install.bat` itself: a launcher (Vodka's, larp-dilih's `larp-launcher.exe`, `Nerr Launcher.exe`), `larp.exe`
  (in `bin` too), `vodka.exe`, `MiniXS.exe`, `series-x.cmd` or `play.cmd` (the larp zip), or `darner.exe`,
  `OceanDrive.exe`, `victory.exe` (the other zip). Up to 0.10.2 the larp zip took only folders there, and `larp.exe`
  or a launcher dragged in was turned down. [2] is now "I'll show you where my game is", and the first screen and the
  "couldn't find it" screen say that an emulator that is running (its launcher or the game) is found by itself;
  Nerr's launcher now is too. Installer tests P9-P14; U16 no longer takes the curl user agent "Kerosene-updater" for a temp copy of update.bat.
- **A controller the layer reads itself is never also shown to it as an Xbox pad.** Under LarpCity (reported on
  v1.3.1-amd-rc.4 by TreehunterAPP on Discord) 0.10.2 could show a DualSense LarpCity reads itself to it as an Xbox pad as well: it decided from 45
  frames of presses the game didn't get, and LarpCity hands the game an idle pad while it prewarms or its F10 menu is
  open. LarpCity then read Kerosene's copy instead of its own (it reads PlayStation pads only while no XInput pad is
  there) and its mouse camera went to the right stick, on some launches and not others, until `pad_emulation=0`. Now
  Kerosene reads at start which pads the layer reads itself, from its program: with `SDL3.dll` loaded every kind, with
  larp's PlayStation reader (LarpCity, larp-amd, MiniXS, Vodka 0.5, larp-dilih, darner, VIctory-NVIDIA's forks) or
  foxhound's (Ocean Drive too, if it kept foxhound 0.8.2's) DualShock 4 and DualSense, with darner's generic reader
  Switch Pro pads (each layer's source read on 2026-12-11; LarpCity's `larp.exe` and darner's `darner.exe` checked),
  unless the layer's own switch turns its reader off, in the environment or in darner's `darner-settings.txt`. It also learns it in play: the game getting
  a pad's presses from the layer, or a d-pad, A or B press with the menu open (ViceHook keeps those from XInput and SDL
  pads then, so only a layer reading the pad itself hands them on; this also stops an emulated pad the layer reads
  twice, as larp-dilih would). Otherwise a pad is emulated only after 3 separate presses over 2 seconds that never
  reach the game, with the game in front. No emulated pad beside a pad the layer reads itself (a Switch Pro next to a
  DualSense under larp's forks), and `pad_emulation=2` emulates even where the layer's program has a reader (one
  switched off in a settings file). VIctory, Ocean Drive and larp or GIMZZY's build without `SDL3.dll` emulate as
  before. Tests: `tests\pads\run-pads-test.cmd`.
- **Restore Original Character works after a restart, a reloaded save or a hot reload.** Kerosene remembered the story
  character you left only for the game run it was made in, so a save made as a model, a restart or a reloaded save left
  you in the model with "You're already your own character" or "Couldn't switch back", and no way home. Now state.ini
  keeps who you left across game runs (only the ped reference is tied to its run), learns each lead's real body while
  you play them, and Restore goes, in order: the hidden story ped of this run; Jason or Lucia from the game's own
  persistent record (revived if down, spawned if parked, despawned and spawned again if the game won't hand them out);
  a lead the game now builds in the model's body is rebuilt from that record; and if your own lead still won't come, the
  other one, with a notification. A ped Kerosene kept hidden is checked to still be yours before it's used (a reloaded
  save can give its reference to someone else), a story character is never deleted on the way, the model you keep is
  still yours until you press Restore, and while you're away "story on hold", Phone Guard and the death check all see
  it. A refusal says why and the next press tries again; ViceHook.log has every step (`restore: ...`). State files from
  earlier builds count: a stuck character from before this build comes back too.
- **Restore Original Character takes a worn look off: nothing of it left, nothing added.** With Model Changer's Mode
  on Wear Their Look (the default) you stay Jason or Lucia in another character's look, and Keep It On puts it back
  after every load, so after a restart you looked like that ped while the game (rightly) said you were your own
  character: Restore answered "You're already your own character" and the Wardrobe's Restore Story Outfit "No story
  outfit was replaced yet". Taking the look off once wasn't enough either: the game keeps an outfit of its own for each
  lead, and one it put together while they wore the look holds the look, so it dressed them in it again a second later
  (Lucia "flashed" and was the ped again; the Protagonist Swap Mod documents the same: a save made as another character
  keeps that look as the lead's outfit). And a lead's own "look 0" isn't them either: it's a default with its own hair
  and clothes. Now Restore works piece by piece, by item:
  - **What they wore before the look**, every piece with its own key, is taken the moment their first look goes on.
    Restore clears the outfit the game holds for them (kept for Restore Story Outfit), has the game build them afresh
    from their story record, dresses them from their wardrobe, then makes them wear exactly that again: every piece that
    wasn't on them then comes off (clothes, accessories, hair), every piece that was goes back on by its own key, and if
    the head or body differs they're built afresh again (up to three rounds). Then they're watched 6 s: anything the game
    puts back on is taken off again. The log lists every piece before, after and in between.
  - **The look's own pieces, exactly**, are read once off a hidden ped of the look's model (as Saved NPCs learns looks),
    and the body every ped of the lead's model has off a hidden ped of it; a piece they wore before the look, their
    wardrobe's or their body's is never taken for the look's.
  - **A way-back guard** looks at a lead who has worn a look twice a second while they wear none: a piece of the look back
    on them (a load of a save made in it, a safe house, a respawn) comes off within a second, and a head or body of the
    look's brings a fresh build, after which they're put back exactly as last seen without it. It keeps no guess: until
    the look's pieces are read exactly it does nothing. A game that won't let go (more than 4 times in a minute) makes it
    stop and say so.
  - One press also brings you back from a model first. As yourself, Restore says so and changes nothing. Revert to
    Yourself in Wear Their Look goes the same way, its description and Restore Original Character's now say so, and
    Restore Story Outfit, pressed while you wear a look or a model, says where the way back is.
  - A loading screen right after a restart could make Kerosene forget you were away from your story character; it waits
    for the game to settle now. Restore never moves control off a ped it can't tell isn't yours, and a switch the game
    refuses is reported and tried again on the next press, not escalated.
  Checked in game (2026-12-11, under Vodka), and in the simulator (tests/sim, "The way back": a look kept across a
  restart, the flash, a record that holds the look and adds a piece, the guard across sessions, a game that won't let
  go): 614 checks pass.
- **Saved outfits come back 1:1, for Jason, Lucia and any ped, in 15 slots and more.** An outfit of Jason's or
  Lucia's was only what their wardrobe said they wore and the pieces Kerosene put on, so one saved while they wore a
  look from Wear Their Look, or with pieces the game put on itself, came back as something else ("2 off, clothing 2 ->
  0"); a saved outfit of any other ped knew its look and its keyed pieces but nothing of the rest. Now every outfit
  also keeps **every piece** worn when it was saved (body, head, hair, hair colour, makeup, tattoos, clothes,
  accessories), each with its own key, and putting it on ends with a 1:1 pass: a piece that wasn't on then comes off by
  item, a piece that was goes back on by its key (a piece the game won't put on is tried once), up to three passes, then it's checked and said ("exactly as saved", or
  which pieces the game wouldn't change, in ViceHook.log). A piece of a category Kerosene doesn't know is never taken
  off (it can be part of the body), and hair only comes off once the saved hair is on in its place. A story outfit saved
  in Wear Their Look keeps the look (`wear:`) and puts it back on; a look you wear now comes off first, the way
  Restore Original Character takes it off. **Slots:** 15 for Jason, 15 for Lucia and 15 for any model (5 before for the
  story characters, 10 for any model), **Add More Slots** at the bottom of each list adds 5 (up to 200), and Saved NPCs
  start at 20 with 10 more a press. Jason's and Lucia's Outfits page lists their saved outfits (all slots are on Save
  Current As...) and gets **Delete an Outfit...**. Outfits saved by earlier builds still work (without the 1:1 pass); the
  1:1 list is ignored by builds before 0.11.0. Body Shape isn't part of an outfit (it's kept per character). Checked in
  the simulator (a necklace and watch put on since come off, a live-look shirt goes back on, a story outfit saved in a
  look brings the look back, the slot counts), not yet in game.
- **Putting on an outfit is quick and stays where you are: no more jump into a pond.** Jason or Lucia built afresh
  from their story record (to take off a look from Wear Their Look, or the old respawn) appear where the game keeps them,
  a small pond for one, and the camera went there with them before they were moved back; the move wasn't checked, and
  the game can put them back at its spot a moment later. Now a script camera holds the view where you are, the new ped is
  moved to your spot while still hidden, before control goes to it, and again after, then checked until it stays (and
  for 3 more seconds); ViceHook.log says how far away the game spawned them and whether the view hold took. Changing
  into an outfit while you wore a look took about 15 seconds: the look came off the long way (what you wore before it
  put back, up to three builds, a 6-second watch) only for the outfit to go on over it. Now an outfit saved in the look
  you wear goes on with no fresh build (under a second in the simulator), and one without a look takes it off with one
  build and no watch. Outfit presses don't pile up: pick several in a row and only the last goes on next, and
  "Changing into ..." shows at once. Checked in the simulator, not yet in game.
- **An outfit goes on in one build, in about a second; pants never show the body through them.** Most pieces
  are ones the game won't add to Jason's or Lucia's wardrobe; they were glued on after the wardrobe's build, one at a
  time (a second each, a 2.5 s wait before and a watch after), so changing outfits took 5 to 20 seconds (a hair colour
  "gone again" after a hair change: three tries of 6 s). Glued onto a body built without them, pants could also show
  the body through them (the game hides the body under the clothes when it builds a look, not when a piece is added to
  one). Now the whole outfit is one build of the game's own dressing: its dressing builds from a list of its own, not
  from the wardrobe, so every piece goes in it (the wardrobe's, the ones it won't hold, hair, colours, makeup; for an
  outfit saved 1:1, exactly what was on then). A piece put on from the Wardrobe goes on the same way: what's on now, less
  what it replaces, plus it (undressed, pants are just the pants), except over a mission or cutscene look, which a
  build can't make again. A piece the build leaves out goes on by hand once it has landed, and is checked. The same
  outfit again is "already in" with no build. A piece the game wouldn't add to the wardrobe isn't asked for again when
  an outfit goes on (2 s each). Checked in the simulator (636 checks), not yet in game.
- **Restore Story Outfit takes a worn look off for good; Restore is one build, a few seconds.** Pressed while
  Jason wore a look from Wear Their Look, Restore Story Outfit put the story outfit on and Keep It On put the look straight
  back a second later (in game: three presses, the look back each time), so the character seemed stuck in it. Now the look
  comes off first and stays off. Restore Original Character took 14 seconds with three builds: pieces of the body
  (tattoos, makeup, skin detail) were put back one by one by key, which never takes (4 s of loads), and the game then
  gave the new ped the outfit it had composed for the look. Now those come with the build and the game's dressing, the
  outfit the game holds is cleared and Jason or Lucia dressed in place again (up to three times, nothing seen) before any
  second build, and the watch after is 1.5 s (6 before). The outfit the game made for the look is never kept as the
  story outfit any more (it was, the first time it was cleared, so Restore Story Outfit could put the look back on).
  Restore pressed again while one runs waits for it ("Restoring your character..."), instead of queueing more; it waits
  out a fade or load before it looks, turns Stay Undressed off (it dresses you as you were), and does nothing while the
  character is dead. A build that fails half way (the game won't hand the character back) no longer leaves you as an
  invisible, frozen stand-in that Restore calls "your own character": the stand-in is shown, put on your spot, and
  Restore brings the character back, after a restart too. Pieces of an outfit you put on are never taken off later as a
  look's, the hidden ped that reads a look's pieces is deleted only once its build has landed, a rebuild no longer heals
  you fully, and an outfit with nothing kept off the wardrobe waits 1 s for the game's dressing instead of 2.5. Checked
  in the simulator (633 checks), not yet in game.
- **Saved outfits with pieces kept off the wardrobe came back only partly** ([#75](https://github.com/ACDevkit/Kerosene/issues/75) by [BrianFinch-1](https://github.com/BrianFinch-1),
  with [#25](https://github.com/ACDevkit/Kerosene/issues/25) by [Shametal](https://github.com/Shametal)).
  An outfit slot holds the wardrobe's pieces and `live:` pieces (the ones the game won't add to Jason's or Lucia's
  wardrobe, worn on the live look). Changing into it built the look from the wardrobe, and that build, which only knows
  the wardrobe's pieces and lands a moment later, dropped the live ones; whether they were put back depended on reading
  the look before or after it landed, so one press gave 2, 1 or 0 of them, and the notification said it worked every
  time. Now the live pieces are put on only after the build has landed and the look holds still, are watched for 1.5 s
  after, go on again if a late build takes them (up to three times), and a piece that still won't stay is named in the
  notification ("... is on except ..."). The log line counts what's really on (`live look: 2 of 2 on`). An outfit that's
  already showing isn't built again, so pressing it twice changes nothing. A single wardrobe change (another T-shirt)
  no longer drops the live pieces it doesn't replace either.
- **Jason's clothing lists showed Lucia's clothes, and the other way round** ([#76](https://github.com/ACDevkit/Kerosene/issues/76) by [IAmZT90](https://github.com/IAmZT90),
  [#89](https://github.com/ACDevkit/Kerosene/issues/89) by [xiaomingwa](https://github.com/xiaomingwa)). Since 0.10.0 the lists asked the game's key builder which
  pieces have a version for the body, and it builds a key for the other body's pieces too, so with Both Genders off
  the lists held the wrong pieces, and picking one dressed Jason in Lucia's version. The catalog's own gender tag (every
  piece of clothing and most accessories carry one; checked by name: every dress, skirt and bikini is women's, every
  beard men's) decides again; the key builder only decides for untagged pieces (hair and brow colours, makeup,
  tattoos). With Both Genders on each piece says **(Men's)** or **(Women's)** after its name, on Jason's and Lucia's
  pages and on any ped's (NPC Inspector, a model). A piece of the other gender that's being worn is always listed, so it
  can be taken off. When neither story ped is the one you are, the Wardrobe asks your ped which character it is before
  falling back to the one the session started with.

- **The Wardrobe's catalog, checked piece by piece: named, gendered and in the right list.** All 6,311
  clothing and cosmetic pieces were gone through against the game's own data (the item catalog, its shops, awards and
  unlocks, and its English and Chinese text):
  - **Names.** 194 pieces showed as "Item 5EB9..." because their names are in the story pack's text, not the base
    game's: 125 are named now, and the 69 the game has no name for at all are numbered per kind ("Tattoo 3 (no name in
    the game)"). Tattoos listed by stage ("Outline", "Shaded" 100 times over) now lead with the design ("Rose
    (Shaded)"), nails say Long or Short, "90~case_lower~s" markup is gone, and pieces that looked identical in a list
    are numbered (the one a shop sells keeps the plain name): no two rows of a list read the same any more.
  - **Genders.** The 1,405 pieces with no gender tag are decided by the game's own shops (Jason's and Lucia's shops never
    share a tagged piece): Net Sleeveless and every makeup and nail piece are Lucia's, chest hair and facial hair colour
    Jason's, and tattoos and piercings follow the parlour that sells them (each design exists once per body). Hair
    colours sold to both stay for both.
  - **Category names for each character.** The game files Jason's long-sleeve base layers under the same item type as
    bikini tops: his page calls it **Base Layer Tops**, Lucia's **Bras, Bikini Tops & Sports Bras**. Every category has
    a name for each, in the game's own words where it has them (Footwear, Headwear, Eyewear, Gilets, Grillz, Swim
    Briefs, Watches & Wristwear...). 38 pieces moved to a better list (leggings the game files as pants or bikini
    bottoms are under Leggings, polo sweatshirts under Sweatshirts, the turtleneck bodysuits under Bodysuits); each still
    takes off and replaces what its game type does.
  - **How the game hands each piece out**, in its description: locked until an award (684), given by an award (484),
    sold in no shop (319), part of a story outfit (80), never unlocked (117, probably cut).
  - **Chinese names from the game itself.** zh-CN's item names are now the game's own Simplified Chinese text for 6,242
    pieces (the machine-made ones, some with the tattoo stage first, are replaced).

- **Playing as someone else broke the story: Wear Their Look keeps it working.** A model you become is a new ped, so
  the story can't find Jason or Lucia ([#41](https://github.com/ACDevkit/Kerosene/issues/41) by [0x4D6174](https://github.com/0x4D6174) and [joe85](https://github.com/joe85)): no missions, no phone, no shops, the wrong wallet. Player > Model Changer
  now has a **Mode**, and the default is **Wear Their Look**: picking someone in Choose a Model, Story Characters or
  Saved Character Looks keeps you Jason or Lucia and puts that character's look (their face, hair, body and outfit,
  through the game's own whole-look dressing) on your story character. To the game nothing changed, so missions,
  cutscenes, the phone, shops, the character swap, your partner, the bandana and accessory menu, your real cash and
  BuckMe and saving all work, with your own voice and moves. Model Changer > **Wear Their Look** shows whose look you
  wear and has **Next / Previous Outfit**, **Keep It On** (on: when the game dresses Jason or Lucia again itself, in a
  cutscene, a safe house, a respawn or a load, the look goes back on within seconds; five times in a minute and it
  pauses with a notice, as a mission keeps its outfit on you), **Wear Again** and **Revert to Yourself**. Each of Jason
  and Lucia keeps their own (`wear_look.ini`). **Match Body** (on) puts a woman's look on Lucia and a man's on Jason:
  if you're the other one, Kerosene swaps you into them first, a plain body swap with no switch scene, camera flight or
  fade: they take your exact spot and heading and the one you left steps aside (through the same switch core the game's
  own character swap ends in; on foot), so a look sits on the body it was made for instead of stretching. A lead the
  game has parked out of the world is brought in for it, the way Story Characters > Spawn does. Each model's body comes from
  the game's own ped data (2,208 people: man, woman, XXL, bodybuilder, child); a child's or a much bigger body's look
  still says it can look off. If the switch can't happen, nothing changes and the notice says why. The Wardrobe's clothes are paused while you wear a look, with a notice
  saying why. **Become Them**, the old way, is the other choice of the Mode, and animals and models with no look of
  their own are always become, with a notice. The way the Protagonist Swap Mod (Sweet-Victory) does it, reimplemented
  without any hook in the game's code. Checked in the simulator, not yet in game.

- **As another character you couldn't fight.** The Model Changer (and Play as Nearest NPC, Copy Nearest NPC, Saved
  NPCs) moves control into a ped the game built for that model, and nothing that makes Jason or Lucia a fighter went
  with it. The main thing is the **brawling style**: the punches, kicks and grapples a ped knows, which the game takes
  from the model when it builds the ped (an ambient model's is the AI's `bs_ai`); another mod built a lead from a
  character's model and saw the same "no punches or kicks" (the Protagonist Swap Mod). Now, as control moves, the ped
  you become gets your brawling style, your attributes (health, stamina, melee stamina, strength, grit, their maximums
  and regeneration), the player's health settings, your side (relationship group: lock-on on most people offered to
  talk instead of fighting, and the ped's own kind stayed friends), your interaction personality, at least your health
  and the weapons you carry, with empty hands ready to punch; and four ped flags that stop a player fighting are cleared
  if the game made the ped with them (DisableMelee, DisableGrappleByPlayer, BlockWeaponSwitching, DisablePlayerLockon).
  Player > Model Changer > While You're a Model > **Fight Like Your Character**, on. An NPC you played as gets all of
  its own back when you leave it. Each change logs what it set and what still differs from your story character
  (`as player:` in ViceHook.log), **Check** compares the two at any time, and **Copy Flags** (EXP, off) also copies
  every remaining ped flag and combat setting. Research from other projects: VISE (letilav0, the 1.0.2.1 flag numbers
  and the brawling-style natives), the Protagonist Swap Mod (Sweet-Victory), VIper's Ped Shared Assets (the attribute
  list) and DurtyFree's data dumps. Checked in the simulator, not yet in game.

Added
- **Extra Pieces: 1,378 more wearables, 44 phone cases among them** (Wardrobe > Clothing, and every ped's Clothing page; EXP). The pieces the game has outside its
  clothing catalog: 1,289 from its kit tables (NPC and shop-display hats, glasses, shoes, bags, helmets, watches), the
  45 pieces of Jason's and Lucia's story outfit sets that aren't in the catalog, and **44 phone cases** (Jason's and
  Lucia's, on their phone). The game has no names for the kit and story pieces, so they're numbered per kind; each goes
  on the live look by its own key, can be saved in an outfit and comes back with it. Not yet checked in game: some kit
  pieces are shop displays (single-shoe packs) and may not show.
- **Character Looks for Jason and Lucia: their mission and cutscene outfits** (Wardrobe; [#40](https://github.com/ACDevkit/Kerosene/issues/40) by [kleokaye-del](https://github.com/kleokaye-del)). The
  mission and cutscene outfits the game keeps as looks of Jason's and Lucia's own models, until now only reachable by
  becoming a copy of them in Model Changer (which stops the story), are on their own Wardrobe page and change the real
  Jason or Lucia where they stand. Save Current As keeps the look in the outfit (`look:N`, with any piece worn over it),
  and changing into that outfit puts the look back; any wardrobe change, Put Clothes Back or a mission dresses them from
  the wardrobe again. Pieces that exist only inside one scene and aren't in the game's clothing catalog still can't be
  listed.
- **Remember Options: your settings come back every time you play** (Settings, `src/remember.cpp`; on by default; from [Gamen0ut](https://github.com/Gamen0ut)'s pull request [#59](https://github.com/ACDevkit/Kerosene/pull/59), asked for in
  [#77](https://github.com/ACDevkit/Kerosene/issues/77) by [gtxyy](https://github.com/gtxyy)). While it's on, every switch, number and list
  you set in the menu is kept in `settings.ini` and comes back at the next game start, once you've been in control for
  5 s, with its own change code run as if you'd set it in the menu: God Mode, Infinite Ammo, Run Speed, No Ragdoll, the
  ESP and its colours, the overlay radar, the info panel, densities, gravity, weather, the spawner and bodyguard choices,
  the vehicle options, locks... It works for every page, today's and future ones, with no code of their own. Only what
  differs from a row's default is stored, so a row you never touched follows the defaults of later versions, and one
  set back to its default leaves the file. A change is written within half a second; a value changed outside the menu
  (a hotkey, another feature) is found within a second. When options come back, the notification says how many and
  where to change it ("Restored 12 options from last time (Settings > Remember Options)"), and the log lists each
  one. Switched off, nothing comes back, and it stays off (`remember_options=0`).
  - Never remembered: Noclip, Freecam, Ghost Observer, Freeze Player, Freeze Traffic & Peds, Riot Mode, Keep Area Clear
    (it keeps deleting the people and cars around you), Stay Undressed, Clean Recording Mode, the clock (time of day,
    Freeze Clock) and game speed: none of them should switch on by itself at a start. Nor the
    game's own progress: Criminal Profile and Score and the Relationship value are read from your game, never set
    back (their Lock rows are remembered).
  - Remembered without running on their own: the paint colours (Vehicle Modifications > Paint) come back without repainting the car you start
    in, and the Weather pick comes back without changing the weather (Keep This Weather, if it was on, puts it on again).
  - Pages that keep their own values are left alone: Settings, Addons and Body Shape.
  - An EXP option comes back only with Experimental Options on; its remembered value is kept until then.
- **Heat page: end the police search after a chase, or wipe what they know** (Player > Wanted Level > Heat, `src/heat.cpp`; from [Gamen0ut](https://github.com/Gamen0ut)'s pull request [#62](https://github.com/ACDevkit/Kerosene/pull/62)). After the stars are gone the police keep searching (the
  red stars under the minimap, stepping down until the game says "Heat cleared") and show what they know about you (the
  profiling icons). No native ends it, and none is called when the game clears it (traced in game). It lives in police
  records in memory: what the police saw (appearance at +0x10, clothing at +0x30, the vehicle model at +0x70) and a heat
  tier at +0xD0, one of the six criminal-status hashes (as worldsmith by worldsmithh lists them).
  - **Clear Heat** sets the tier to 0 in every record: the game says "Heat cleared" at once.
  - **Clothing Icon**, **Appearance Icon**, **Vehicle Icon**: off erases that part of what the police saw (kept), and
    its icon goes while the search goes on; on writes it back and the icon returns. For the current heat: a new heat
    starts with every icon on. **Clear Identification** switches all three off.
  - **Heat Level** shows the heat level in the records found (also beside Heat on the Wanted Level page).
  - Not possible from the records: the weapon icon is a live check (a weapon in your hands in the area), and setting the
    tier one up or down didn't move the red stars on the HUD. The CCTV, cloud CCTV and couple icons weren't seen yet.
  - The records have no fixed address: the first option looks for them on the worker fiber, in writable memory below
    8 GB, about 4 ms of each frame (a few seconds); they're kept while they hold a heat, so the switches after it act at
    once. A record is only taken when its head, count, tier and tag match, it's checked again before every write, and
    each write is a compare-and-swap of the value read (under SEH). Game build 1.0.2.1 only.
  - **Checked in game** by Gamen0ut (#62, 2026-12-10, larp): Clear Heat gave "Heat cleared" (2 records, heat level 3);
    the clothing, appearance and vehicle icons went off and came back with their switches (2 and 4 records, on foot and
    in a car). Notes: `research/heat/NOTES.md`.
- **Fast Health Regeneration: health refills by itself, empty to full in 13 s** (Player > Health & Abilities; from [SixEyedVixen](https://github.com/SixEyedVixen)'s pull request [#68](https://github.com/ACDevkit/Kerosene/pull/68)). Your health refills by itself: 1.5 s after the last hit (as the game's own
  regeneration waits), then 4% of your max health every half second, empty to full in about 13 s; never while you're
  down. Kerosene tops it up itself, with the natives Heal already uses. Remembered by Remember Options. Not yet checked
  in game.
- **Armour Vest: full armour in one press, whoever you play as** (Player > Health & Abilities; from [SixEyedVixen](https://github.com/SixEyedVixen)'s pull request [#68](https://github.com/ACDevkit/Kerosene/pull/68)). Gives you armour and fills it, whoever you are: the player's
  armour profile first (as worldsmith by worldsmithh sets it); if that gives none, a Body Armor vest (Jason or Lucia
  through their wardrobe, a model you became on its look); once the game gives armour, it's filled (already armoured: a
  refill). The armour is vital 1, which has a max only once the ped has armour. Each step logs the six vitals
  (`armour:` lines in ViceHook.log). **Armour** on the Player page shows it ("none" without). Heal & Restore Vitals fills
  it too. **Checked in game** (2026-12-10, Vodka, as Jason): the vest gave 150 / 150 armour; the profile alone gave
  none.
- **Super Jump: jump up to 50 m and keep your run** (Player > Movement; from [Gamen0ut](https://github.com/Gamen0ut)'s pull request [#67](https://github.com/ACDevkit/Kerosene/pull/67)). Your jumps go up to Jump Height (2 to 50 m) and you keep your run; **Jump Forward (45°)**
  leaves at 45 degrees the way you're heading, landing about four times the height away. You can't be hurt or knocked
  down from the take-off until a second after landing, and you land on your feet; a wall in the way stops the push along
  the ground. The game has no super-jump native: Kerosene shapes the game's own jump (the take-off speed, then a push
  each frame against the game's extra gravity and braking), tuned by Gamen0ut from per-frame readings in game. Up to
  about 20 m you get close to the height; higher, the game cuts the climb near the top (50 m reaches about 38 m).
  Remembered by Remember Options. The tuning is #67's, measured in game (2026-12-10, larp).
- **Auto Drive: your car drives you to the waypoint or any of 1,400+ places** (Vehicle > Auto Drive; from [akarakalp](https://github.com/akarakalp)'s pull request [#94](https://github.com/ACDevkit/Kerosene/pull/94)). Your vehicle drives itself: **Drive to Waypoint** (it follows the
  waypoint if you move it), **Drive to Saved Location**, **Drive to a Place** (the 1,400+ named places, nearest first, or
  searched), or **Cruise Around** with no destination. **Auto Drive Speed** (30-200 km/h) and **Driving Style** (Calm,
  Fast, Aggressive, Off-Road) change at once, also while driving, and are kept in settings.ini. It's the game's own
  driver AI (TASK_VEHICLE_DRIVE_TO_COORD): a car goes to the road nearest the target, slows down on the last stretch and
  stops when you arrive (also when the game clears the waypoint as you reach it); waiting in a queue or at a light isn't
  being stuck, and stuck with nothing behind it backs up and tries again. A driving key (W, A, S, D, Space, the arrows)
  or a pad's left stick or trigger takes the wheel back; so do the Stop row and its hotkey. Turn Everything Off and
  Unload stop it. Cars **work in game** (checked by akarakalp); boats, helicopters (they land) and planes (handed back
  in the air) use the game's pilot tasks with GTA V's arguments: not yet checked in game.
- **Hotkeys for Teleport to Waypoint, Undo Last Teleport and Auto Drive** (Settings > Hotkeys; Auto Drive's also on
  its page; from [akarakalp](https://github.com/akarakalp)'s pull request [#92](https://github.com/ACDevkit/Kerosene/pull/92), asked for in [#78](https://github.com/ACDevkit/Kerosene/issues/78) by [gtxyy](https://github.com/gtxyy)). None has an automatic key: a stray press would move you, so they're off until you pick one. Hotkeys can
  now also be a letter (not W, A, S or D), a digit, Num 9, Num . or ; ' , . / [ ] = (Vodka keeps [ and ] for its aim
  sensitivity); a letter or digit also reaches the game. A letter menu key doesn't open the menu while you type a name.
- **Hotkeys on a controller: any hotkey as a two-button pad combo** (Settings > Hotkeys, and the hotkey rows of Auto Drive and Vehicle Jump). Every
  hotkey can have a pad combo as well as a key: on its row, hold one pad button and press another (B alone cancels).
  Two buttons, as the menu's own RB + d-pad left, because every single button already does something in the game. Xbox,
  PlayStation and Switch pads under every emulator, with each shown in your pad's labels (RB + Y, R1 + Triangle,
  R + X). The menu's combo can be changed too (Reset Hotkeys puts back RB + d-pad left), and the footer shows it. A combo
  with the d-pad, A or B runs with the menu closed, so it never moves the menu as well; the buttons of a combo you just
  picked don't reach the menu. Two hotkeys can't share a combo, and RB + d-pad right is ViceMenu's. Right on a hotkey's
  row clears its key and combo. Kept in settings.ini (`noclip_pad=LB+Down`, `menu_pad=auto`).
- **Key Bindings: put any menu row on a key, a combo like Alt+E, or the pad** (Settings > Key Bindings; from [Gamen0ut](https://github.com/Gamen0ut)'s pull request
  [#109](https://github.com/ACDevkit/Kerosene/pull/109)). Any key, a combination such as **Alt+E**, or two pad buttons
  held together run **any row of the menu** with the menu closed. Add Binding, go to the row on any page (the footer says
  "Enter: Bind This Row"; on a link, Right binds the page itself), press Enter, then the key or the two buttons. From then
  on it does what Enter does there: an action runs (Speed Boost), a switch flips with a notification ("God Mode: on"), a
  list steps to its next option, a number steps up (back to its lowest past its highest), a link opens the menu on its
  page, and a row that asks for a name or a key opens the menu on it. A combination runs only with exactly its Ctrl, Alt
  and Shift held, so E and Alt+E can be two bindings; E alone still runs with Shift held to sprint (unless Shift+E has its
  own). Each binding has a key and a pad combo (Esc clears either), a Modifier row, When (Always, On Foot, In a Vehicle),
  **Keep From Game** (on by default: the game doesn't get the key while the binding can run, through the per-key filter
  that lets WASD through with the menu open; pad buttons reach the game, as the hotkeys' do), Try It and Delete Binding.
  Keys the emulator, ViceHook or a hotkey use, and another binding's with the same modifiers, are refused, and so are W,
  A, S and D alone; a hotkey can't take a binding's key or combo either. Nothing runs while the menu is open, a name is
  typed or a key is picked. Up to 30, kept in settings.ini as `keybind.N=<key>|<pad>|<when>|<keep>|<page>|<row>|<title>`:
  a row is named by its page and English label, so a language switch doesn't lose a binding and any page works, addon
  pages too. Checked in the simulator; #109's own keys (E and Alt+E for Speed Boost, T for Teleport to Waypoint) were
  checked in game by Gamen0ut under Vodka.
- **Reload Plugins on a key you choose, or none (OptiScaler is on Insert too)** (Settings > Hotkeys; asked for by a user in the Fluxer community). ViceHook reloads every plugin
  on **Insert**, and OptiScaler's overlay is on Insert too, so in a larp build with OptiScaler one press opened the overlay
  and reloaded the plugins. Its row moves ViceHook's reload to another key, or (Esc) to none at all; Right puts back
  Insert (unless a hotkey or a binding has it now). It can have a pad combo too. The key is ViceHook's own, kept in
  `ViceHook.ini` beside `ViceHook.dll` (`[keys] reload_key=Insert`, `console_key=`` ` ``), so it holds from the first frame
  of the next start, with or without Kerosene; the console's `reload` still works. Once the reload has another key,
  Insert can be a hotkey or a binding. Needs the ViceHook.dll in this release (0.3.3: `getHookKey`, `setHookKey`,
  `requestPluginReload`); with an older one the row says so and Insert stays.
- **Esc clears a hotkey's key, without opening the pause menu.** Picking a hotkey's key, Esc now means "no key" (the menu's goes back to its automatic
  key: the menu always has one), saved as `noclip_key=none`; Backspace, - or B alone cancel. Esc is the game's pause
  menu, so it's kept from the game while you pick a key and until you let it go.
- **The controller works the menu with another program in front** (Discord on your other monitor). While nothing of
  that program lies over the game, the menu stays shown and the pad opens and works it, pad combos included; the
  keyboard still needs the game in front, so what you type in the other program never moves the menu. Kerosene's
  menu is drawn in a window of ViceHook's own, which hid it whenever another program was in front (Universal
  MFG-Unlocker, which Vodka ships, draws inside the game's frames, so it stayed in view; it too takes its keys only
  with the game in front). Needs the ViceHook.dll in this release (its `gameInView`); an older one keeps the old way.
- **- works as Back, for MFG Unlocker builds that take Backspace** (as on Backspace and Num 0). Builds with MFG Unlocker use Backspace for their own key, so the
  menu can be worked without it. While the menu is open - is kept from the game, like its other keys; in a name or a
  search it types a dash, and it can't be a hotkey.
- **Grip: a downforce that holds your car to the road, 1x-5x** (Vehicle > Performance, 1x-5x; from [Gamen0ut](https://github.com/Gamen0ut)'s pull request [#71](https://github.com/ACDevkit/Kerosene/pull/71)). Holds the vehicle you drive to the road: a downforce like heavier gravity,
  growing with speed (full from about 72 km/h) as a car's aero does, so a standing car doesn't sink. More grip in
  corners and less rolling over; 3x works well, 5x is a lot. No grip, downforce or per-vehicle gravity native exists in
  this build, so it's a push along the car's own down axis (into the road on slopes and banked turns too), relative to
  its mass, so it feels the same on a bike and a truck. Nothing in the air (jumps fall as usual), in water or tipped past
  about 70 degrees, only for the driver, never in Noclip, and not on boats, aircraft or trains and trailers. It goes by
  the game's own clock, so nothing builds up in the pause menu and slow motion doesn't make it stronger. Tuned in game by
  Gamen0ut (#71, 2026-12-10); Kerosene's version **works in game** (2026-12-10).
- **Vehicle Jump: your car hops 1-10 m on a key** (Vehicle > Vehicle Jump, and a hotkey; from [Gamen0ut](https://github.com/Gamen0ut)'s pull request [#72](https://github.com/ACDevkit/Kerosene/pull/72)). The vehicle you drive hops straight up, keeping its speed, to
  **Vehicle Jump Height** (1-10 m, 3 m by default): the same height on a bike or a truck. From the ground, for the
  driver, once a second; not in water, in Noclip, or on boats, aircraft or trailers. **Vehicle Jump Key** picks its key
  (also in Settings > Hotkeys); it has no automatic key, as Gamen0ut's F3 (#72) under larp is larp's clean recording key
  now, so binding it is what switches it on. The game doesn't take all of a kick from a car on its springs (Gamen0ut's, #72
  reading: 3 m/s gave 2.0), so for a quarter second Kerosene reads the climb and adds what's missing, at most half a
  kick more; the log says how high each jump went (`vjump:`). **Works in game** (2026-12-10), its key too.
- **Police Siren on any car or motorbike, switched with the horn** (Vehicle > Vehicle Modifications; game build 1.0.2.1; from [Gamen0ut](https://github.com/Gamen0ut)'s pull request [#70](https://github.com/ACDevkit/Kerosene/pull/70)). Gives the vehicle you're in a police
  siren, lights and sound: the horn turns it on and off, as in a police car, and its look doesn't change. It works on
  cars and motorbikes, and stays on that vehicle. No native sets a siren in this build: a police car's siren comes with
  four parts every police preset shares, and Kerosene puts those on with the game's own add routine. Found and checked
  in game by Gamen0ut (#70, 2026-12-10: a sedan, an off-road car and a motorbike); Kerosene's version **works in
  game** (2026-12-11), so it isn't EXP.
- **A Christmas banner: string lights, holly, icicles and falling snow.** Snow falls in two layers (soft flakes far off, crystal flakes near,
  turning as they fall), a swag of string lights hangs from holly on each side of the logo, twinkling, chasing and
  breathing in turn, bokeh lights and stars glow behind it, icicles hang from the snow on the top edge and a
  candy-cane stripe runs along the bottom. All drawn for Kerosene
  (`tools/gen_xmas_sprites.py`, nothing downloaded; 23 small pictures in `Kerosene\xmas`), kept inside the banner and
  clear of the logo and its text. It costs what the old snow did: everything moves on the same 20 Hz clock (at most 20
  repaints a second while the menu is open, checked in the simulator), and **Snow** off stops all of it (the lights
  stay lit): the menu is still again. Without the `xmas` folder it falls back to the old snow.
- **Update check: the banner's version turns red when an update is out** (Settings > Advanced > Check for Updates, on by default). A few seconds after the game starts,
  Kerosene asks git.kerosene.gg for the latest release (GitHub if it doesn't answer): up to date, the version in the
  banner turns green; an update is out, it turns red and a notification says which version and where to get it
  ("Kerosene v0.12.0-alpha is out (you have v0.11.0-alpha): kerosene.gg/download, or update.bat in the Kerosene
  folder"). A test build newer than the latest release counts as up to date. Offline, or no answer: the version keeps
  its usual colour and nothing is said. **Latest Release** shows the answer and checks again when pressed. Only the
  release's version number is read: nothing is downloaded, written or sent, and the game never waits for it.
- **Six more languages: French, German, Spanish, Portuguese, Russian and Turkish** (Settings > Language). French
  (fr-FR), German (de-DE), Latin American Spanish (es-MX), Brazilian Portuguese (pt-BR), Russian (ru-RU) and Turkish
  (tr-TR), each listed in its own language. Every menu text, description and notification, the categories, animals,
  animations and places are translated, in each language's own register (French "vous", German "du", Russian "вы"...)
  and with the game's own terms for its systems (wanted level, heat, waypoint, safehouse). The 6,311 wardrobe pieces,
  the vehicles and the weapons carry the names the game itself gives them in French, German, Latin American Spanish,
  Brazilian Portuguese and Russian (and Chinese), read from its text tables; Russian follows the game's spellings of
  places and people (Вайс-Сити, Джейсон). GTA VI has no Turkish, so Turkish is translated throughout. French, Brazilian
  Portuguese and Turkish start from the community translations of [#80](https://github.com/ACDevkit/Kerosene/pull/80)
  by [urattems](https://github.com/urattems), [#73](https://github.com/ACDevkit/Kerosene/pull/73) by Guilherme and
  [#51](https://github.com/ACDevkit/Kerosene/pull/51) by [akarakalp](https://github.com/akarakalp). Page titles are in
  capitals the way each language writes them (É, Cyrillic, Turkish İ), and the EXP and N/A tags fit longer words.
- **NEW tags on everything new in this version.** What's new in this version has a small NEW tag after its name, in your theme's accent, until you've
  seen it: rest on it for a moment, or use it. A new page has it on the row that opens it, not on every row inside; the
  pages above get only a small dot, so the way to anything new is marked without crowding the menu. The description of
  a new row starts "New in 0.11.0." Seen tags are kept in settings.ini, and each version's tags go by themselves at the
  next update. Settings: **NEW Tags** (on by default) and **Mark All as Seen** (with how many are left). Themes can
  set their colour (`badge_new`). 0.11.0's: Fast Health Regeneration, Armour Vest, Armour, Super Jump, Jump Height,
  Jump Forward, Grip, the Vehicle Jump rows, the Heat and Auto Drive pages, Remember Options, NEW Tags, the five new
  hotkeys, Model Changer's While You're a Model, Phone Guard and Restore Character Key, and the Wardrobe's Character
  Looks for Jason and Lucia.
- **Forget Remembered Options: back to the defaults in one press** (Settings): clears every remembered option from `settings.ini`; the row shows how
  many there are. What's on stays on until you close the game; only what you change after it is remembered.
- **Phone Guard (no Contacts crash as a model) and a Restore Original Character hotkey** ([#41](https://github.com/ACDevkit/Kerosene/issues/41) by [0x4D6174](https://github.com/0x4D6174) and [joe85](https://github.com/joe85)). While
  you're a model (or an NPC you play as) the real Jason or Lucia is hidden, and the story looks for them: the character
  swap, your partner, talking, missions, barbershops and clothing shops don't work until Restore Original Character,
  and opening Contacts on the phone crashed the game. Kerosene can't change their model in place, so: **Phone Guard**
  (Player > Model Changer, on by default) puts you back in your story character as soon as the phone comes up, with a
  notification saying why; the first model change of a session says what doesn't work, and so does the Model Changer's
  **While You're a Model** row; **Restore Character Key** (also in Settings > Hotkeys, no key until you pick one) brings
  you back on a key. To restyle Jason or Lucia, stay them and use the Wardrobe: it changes them in place. Checked in the
  simulator, not yet in game.

Changed
- **The menu, reorganized: every page fits on one screen.** The main menu went from 18 rows to 11, in the order they're
  reached for: Player, Weapons, Vehicle, Teleport, Spawner, World, NPC Inspector, Visuals, Creator & Freecam, Mission and
  Settings (Addons shows above Settings only while an addon is loaded). Each feature is in one place now, and pages of
  up to 32 rows are split by what they're for. Everything you set before is kept: remembered options, saved locations,
  hotkeys and the rest keep their names in settings.ini. Where things went:
  - **Player:** God Mode and Heal & Restore Vitals on top, then Wanted Level (Never Wanted and Police Ignore You are on
    it now, with the stars and Heat), **Health & Abilities** (Fast Health Regeneration, Armour Vest, No Ragdoll,
    stamina, Focus, Invisible, Everyone Ignores You), **Movement** (Noclip, Run Speed, Super Jump, Freeze Player),
    Wardrobe, **Model Changer** (the Peds page: become a model, a story character or the person you face, Saved NPCs
    and looks; its model list is **Choose a Model**), Animations, First Person, Cash & Bank and **Jason & Lucia**
    (Criminal Profile, Relationship, Bring Other Protagonist).
  - **Vehicle** (was Vehicle Options): Instant Repair and Flip Upright on top, then Auto Drive, **Vehicle
    Modifications** (what a mod shop changes: Paint, the presets, Remove Tracker, Police Siren, nitrous), **Performance** (Engine
    Power, Top Speed Boost, Grip, Max Performance, Speed Boost, Stop), Vehicle Jump, **Protection & Repair**
    (Indestructible, Auto Repair, Fix Tyres), **Fuel & Keys** (Refuel, Infinite Fuel, Unlock (No Key)), Speedometer and
    Delete Current Vehicle.
  - **Teleport** (was Teleport & Bookmarks, and Locations on the main menu): Teleport to Waypoint, Undo Last Teleport,
    Locations, **Saved Locations** (save, then go back, rename or overwrite), Go to Coordinates and Current Position.
    Creator & Freecam no longer has its own Saved Locations link.
  - **Spawner:** Vehicle Spawner, Ped Spawner (was inside Peds) and Bodyguards.
  - **World:** Time & Weather (was on the main menu), **Clear Area** (Clear Area with its radius, what it clears, Keep
    Area Clear and Spare Story Missions), Freeze Traffic & Peds, Riot Mode, **Traffic & Peds** (the densities, Peds
    Flee From You, No Random Police), Gravity and Reveal Map.
  - **NPC Inspector:** picking a ped on its page (scan, next, previous, aimed, marker, who's selected), then
    **Actions** (freeze, clone, delete, bring, go to, play as, weapons, outfits), **Tasks** (Lock Tasks, flee, attack,
    hands up, cower, wander, scenarios) and Clothing; Actions and Tasks show who's selected too.
  - **Creator & Freecam** has Clean Recording Mode now (from Menu Settings).
  - **Settings** (was Menu Settings): Language, Hotkeys, Remember Options, NEW tags, Experimental Options and Turn
    Everything Off on its page; the menu's look on **Appearance** (position, width, colours and themes, banner, snow,
    hints, heading font, nudge, Reset UI); **Advanced** for what's rarely needed (Addon Settings, which was on the Addons
    page, Diagnostics, Reload Data Files, Unload Kerosene); About. Reset UI keeps your hotkeys' pad combos and NEW Tags.
  - Every path the menu names in a description or notification is the new one ("Settings > Hotkeys", "Model Changer >
    Restore Original Character", "Teleport > Saved Locations"...), in English and Simplified Chinese.

- **Every description in full.** The box under the menu grows to fit the whole description instead of cutting it with
  "..." after three lines (125 rows were cut); if it would run past the bottom of the screen the text gets a little
  smaller, never cut. Text is now measured with each letter's own width in the overlay's font (Segoe UI Semibold),
  so lines are filled properly: the old single average wrapped prose about a fifth early. The ten longest descriptions
  (Remember Options, Take Off Everything, No Trackers, the hotkey rows...) were rewritten shorter, keeping what they say.
- **NEW tags in the right place.** The NEW tag and the dot after a row's name sat on its last letter after wide names
  ("Movement") and far after narrow ones ("Health & Abilities"): they now sit just after the name, measured as above.
- **kerosene.gg is easier to see.** In the banner's bottom corners it sat right on the banner's lines; it and the version
  now sit a little higher and further in, kerosene.gg in white with a lighter accent ".gg", a soft shadow and a slightly
  stronger glow, at the same size.

Developer notes
- Translations: the languages are one table, `kLanguages` in `src/i18n.cpp` (code and native name); `i18n::heading()`
  upper-cases a title with Windows' casing for the locale; `i18n::plural(n)` is the English plural "s" and "" in other
  languages; `tools/validate_locales.py` checks every `.ini` in `data/locales`. `en-US.ini` gained 331 keys the menu
  looks up at runtime (found by logging every `i18n::tr()` / `i18n::name()` call in the simulator while it walks the
  whole menu): the animals, story characters, blip styles, loadout kinds and the formats of composed texts. The game's
  text in its 13 languages, and how the wardrobe, vehicle and weapon names are read from it, is in
  `research/wardrobe/NOTES.md` and `docs/TRANSLATING.md`.
- The reorganization keeps every remembered row's key: a page split out of another keeps its rows under the old page's
  name (`Menu::rememberAs`, e.g. Player's Movement under `player`), and a row moved to another page under its old one
  (`Menu::rememberUnder()`, Police Ignore You on Wanted Level under `player`). The simulator lists every key before and
  after (`KEROSENE_SIM_DUMP=keys`): the same 218, less Player's copy of Never Wanted (the same switch is kept under Wanted
  Level). Remember Options restores a page row by row by those keys, building a page that makes its rows when opened
  only if something is kept under its name. `KEROSENE_SIM_DUMP=1` prints the whole menu tree, `=shots` draws the main
  pages for tests/sim/render.py. New: `addons::settingsMenu()`, `addons::known()`, `peds::spawnerMenu()`,
  `remember::eachKey()`, `player::buildMenu(wardrobe, modelChanger, animations)`, `world::buildWorld(timeAndWeather)`,
  `vcustom::buildMenu(afterPaint)`; the main menu is built by a `rebuild`, so Addons shows once an addon loads.
- Police Siren, changes from Gamen0ut's [#70](https://github.com/ACDevkit/Kerosene/pull/70): the four item definitions come from the game's mod item catalog first
  (`vmods::findItems`, the catalog the paint list reads: an instant lookup instead of #70's 300 MB search), trusted
  only when the catalog's entry for one of the car's own parts is the very definition the car holds; otherwise #70's
  search runs as it was (near the car's own definitions, then their block, 8 MB a frame on the worker fiber, once a
  session). The `siren:` log line says which way it went. The car and its parts are read again after a search (it waits
  frames, and the car could be gone by then; #70 added parts through the component it read before). `vmods::parts`
  itself now reads with #70's guarded copies instead of a VirtualQuery per pointer (about 3 ms each under larp), so the
  bodyless police presets' part restore is faster too, and siren.cpp uses it instead of its own copy. A refused part
  says how many of the four went on. siren.cpp builds in the simulator (its MSVC-only code is kept apart, as in
  vehmods.cpp); the simulator checks the row (NEW) and that it says why without the game. Checked in game in this form
  (2026-12-11).
- Text widths: `estW` adds up each character's advance (ui.cpp `kAdvance`, ASCII, in em) instead of 0.56 em a
  character. The advances are Selawik's (Microsoft's open font made to Segoe UI's metrics), two thirds of the way from
  Regular to Bold for Semibold, and match the game's own rendering: every label of the Player page in a screenshot
  measured 24.7-25.4 px per em, within 1.5%. CJK counts 1 em; other characters 0.57. `fit` cuts by the same widths.
- The description box: `wrap` with no line limit, then 100%, 93%, 87% or 80% of the text size, the first that fits
  above the footer and the screen's bottom (all of it shown at 80% if none does); wrapped once per text, width and room.
- The holiday banner: `xmas::` in ui.cpp, sizes from the banner's height (so they scale with the resolution), every
  picture moved in to stay inside the banner (the overlay doesn't clip), drawn under the logo (bokeh, stars,
  far snow) and over it (lights, near snow, the icicles and the candy cane). About 75 pictures and 55 small rectangles
  (the light wire). Simulator: the banner draws its pictures, changes at most 40 times in 2 s, and not at all with Snow
  off; `KEROSENE_SIM_DUMP=shots` draws it at four moments for tests/sim/render.py.
- Update check (`src/updates.cpp`): a background thread (below normal priority, 64 KB stack) asks, in turn,
  `git.kerosene.gg/api/v1/repos/ACDevKit/Kerosene/releases/latest` (Forgejo), `api.github.com/repos/ACDevkit/Kerosene/
  releases/latest` and, for when GitHub's API is rate-limited, where `github.com/ACDevkit/Kerosene/releases/latest`
  redirects; the first tag that parses as a version wins (`latest` excludes drafts and pre-releases on both). Windows'
  own WinHTTP (`#pragma comment(lib, "winhttp.lib")`), the system's proxy settings, HTTPS only, redirects not followed,
  4 s to connect and 6 s for an answer, 64 KB read at most, a User-Agent naming Kerosene and its version. It holds a
  reference to Kerosene's module and ends with FreeLibraryAndExitThread, so a ViceHook reload can't unload the code
  under it; the answer goes through an atomic to `updates::tick` (UI fiber), which notifies once and sets
  `ui::settings.versionState` for the banner. Versions compare by semantic versioning (0.10.10 after 0.10.9, a
  pre-release before its release, alpha < beta < rc). `update_check=0` in settings.ini switches it off. Simulator
  (`KEROSENE_SIM_UPDATE`, `KEROSENE_SIM_LATEST`): a newer release (red, told once), the same (green, quiet), an older
  one (a test build: green), no answer and a non-version answer (usual colour, quiet), off (no check); 46 checks.
- Rows are named in `settings.ini` as `remember.<page>.<row>=<value>`: the page by its title image id (or its English
  title when it has none), the row by its English label; a repeated name gets `#2`. A list keeps its option's text
  beside its index (`1|On the Road`), so a list that grows or is reordered (scenarios.txt, the weather types) still
  comes back on the same option. `remember_options=1` switches it on.
- New in `ui`: `Menu::remember` (a page opts out), `Menu::noSave()` (a row opts out), `Menu::quietRestore()` (restored
  without running its change code), `Menu::saveAs()` (a row's name when its label is built or translated),
  `ui::menuCount()`, `ui::rebuildMenu()`. A new page needs none of them unless it saves its own values or has a row that
  shouldn't come back by itself.
- Remember Options, changes from Gamen0ut's [#59](https://github.com/ACDevkit/Kerosene/pull/59): rows are found by polling as well as the menu's change hook (a hotkey's change was lost); pages are
  named by their image id (eight titles are used twice: "Category", "Clothing", "Locations"... shared one name); lists
  are matched by their option's text; a row's change code that rebuilds its page no longer leaves the restore walking
  freed rows; a row you change in the first seconds isn't overwritten by the restore; static pages made after the start
  (Vehicle Mods) get their defaults; game state (profile, score, relationship), Freeze Traffic, Riot Mode, Stay
  Undressed, Keep Area Clear and Freeze Clock were added to the rows never remembered; on by default (#59: off);
  switching it on starts from what's on now, and Forget no longer re-stores what's on a second later.
- Heat, changes from Gamen0ut's [#62](https://github.com/ACDevkit/Kerosene/pull/62): the search runs where the memory lies (it copied 32 MB a frame), every 8 bytes (records are
  16-byte aligned) and with a time budget per frame; a known record is checked again before each write (when a heat
  ended, switching an icon back on could write into memory the game had reused); a switch flipped during a search is
  applied when it ends (it was dropped with "already looking"); the switches act at once on known records (each one
  started a search); Clear Heat clears the known records at once, then looks for more; the page is left out of
  Remember Options (its switches would start a search at every game start); it builds in the simulator (no SEH there).
- From SixEyedVixen's [#68](https://github.com/ACDevkit/Kerosene/pull/68), only Fast Health Regeneration and the Armour Vest. Changes from it: the health recharge multipliers (set to
  8x every half second) are left out, since the player one did nothing in game and the per-ped one is an unchecked
  third-party name; the armour is read from its vital, as #68's "Armour" notification used 0x6FC6758E4241EB7C, which
  the NativeDB names GET_PED_TO_PLAYER_WEAPON_DAMAGE_MODIFIER; the profile is tried on its own first, and the vest goes
  on whoever you are (#68: Jason or Lucia only, after a 15 s wait otherwise); Jason or Lucia is the Wardrobe's own test,
  by the character's name (a first 0.11.0 build asked the player ped's inventory, which isn't the ped the Wardrobe
  dresses, and told Jason "no wardrobe"); a switch of character ends a pending vest request; regeneration lives in Player's State, so Turn Everything
  Off and Unload switch it off with the rest. Left out of #68: its wanted and heat clear (worldsmith's natives, which
  #62 found do nothing on 1.0.2.1; the Heat page clears the heat), its remembered options (Remember Options does that),
  Nitrous (Vehicle Modifications' Unlimited Nitrous, the same native), Set and Lock Criminal Status (a law standing that reads
  0 in game, per #62's notes, and a name too close to Criminal Profile), and Weapons Anywhere, Always Clean, Make It
  Filthy, Auto-Skip When You Fail, Remove Cash and Remove BuckMe (not checked in game; to look at on their own).
- Super Jump, changes from Gamen0ut's [#67](https://github.com/ACDevkit/Kerosene/pull/67) (its tuning untouched): a jump ends at once when Noclip, Freeze Player, a vehicle, a
  teleport or death takes over mid-air (it went on pushing); a jump right after a landing, inside its protected second,
  is a super jump too (#67 kept the old jump going, so it was a plain one), and only once the game has stopped calling
  the last one a jump, so one long jump can't take off twice; after the touchdown nothing pushes again (a bounce resumed
  the flight's push, whose climb term pulls hard down by then); while no jump is on, one native a frame instead of three.
- Auto Drive, changes from akarakalp's [#94](https://github.com/ACDevkit/Kerosene/pull/94): arriving where the game clears the waypoint (as GTA does when you reach it) is an
  arrival, not "the waypoint was removed" with the car left rolling at speed; a pad takes the wheel back too (the left
  stick or either trigger; only the keyboard did); Turn Everything Off and Unload stop it (the game's drive task
  outlived Kerosene); saving speed and style keeps settings.ini's header and hotkey help; Drive to Saved Location and
  Drive to a Place show live distances; the place search sorts only the nearest it shows. The hotkey groundwork is
  akarakalp's (#92): `settingsm::rebindHotkey` / `hotkeyValue` for any page, hotkeys with no automatic key, `Settings::keys` with
  room to spare (checked by static_assert against `ui::Hotkey::Count`).
- Key Bindings, changes from Gamen0ut's [#109](https://github.com/ACDevkit/Kerosene/pull/109): a pad combo for every
  binding (Pad Combo row) and for the picking (A on a row); every kind of row (numbers step and wrap, links open their
  page, Right on a link picks it); a row that asks for a name or a key opens the menu on it, instead of waiting unseen;
  E alone still runs with Shift held; Esc clears the Key or Pad Combo row; W, A, S and D alone are refused; a hotkey
  can't take a binding's key or combo (#109 only checked the other way); pages that build their rows when opened are
  built before a bound row is looked up, and a row is found by the page's id name, then its title; settings.ini's line
  has the pad combo and the page title (#109's five-field lines are still read); a binding whose key something else has
  taken since gives it up at load, with a notification. #109's `Item::key`, `menuCount()` and `rebuildMenu()` were in
  already (Remember Options). `ui::pickRow` / `runRow` / `captureAnyKey` / `bindKeyName` / `keyMods` / `modsName` and
  `pads::blockKey` are #109's.
- Picking a key: Esc is `ui::kCaptureClear` (no key) instead of cancelling; Backspace, - and Num 0 cancel. Every key is
  kept from the game while a key is picked and while the Esc that ended it is held (half a second after, too).
- ViceHook 0.3.3 (in this release's zip): `ViceHook.ini` `[keys] console_key` and `reload_key` (a key name, `0x2D`, or
  `none`), and the exports `getHookKey`, `setHookKey` and `requestPluginReload`; the keys' presses still never reach
  plugins. Kerosene looks them up with `GetProcAddress`, so an older ViceHook.dll keeps ` and Insert.
- NEW tags: `Menu::markNew("0.11.0")` on a row, `Menu::newIn = "0.11.0"` on a new page (its links get the tag until it's
  opened, its own rows none), `Menu::newInside` on a page that builds its rows only when opened and has new ones (the dot
  on its links before then). A tag shows only while `KEROSENE_VERSION_STRING` is that version. Seen rows and pages are
  `new_seen=<version>:<ids>` in settings.ini (fnv-1a of the page's image id or title and the row's English label);
  another version's list is ignored. The dots are worked out for every page at once, again when something is seen (or
  every 2 s, for pages that rebuild).
- Simulator: `KEROSENE_SIM_NEW=1`, then `=2`: what's drawn (pills on the Player page, none on the home page, the Heat
  link), the description, resting on a row, opening a new page, NEW Tags off, settings.ini, the next session, Mark All
  as Seen (a page never opened included). 20 checks. `=3` takes pictures for tests/sim/render.py.
- Simulator: `KEROSENE_SIM_DRIVE=1` (the driver's seat, the waypoint, the car's speed and a pad trigger added to the fake
  game): on foot, the drive task and its speed, a speed change while driving, the last stretch, the game clearing the
  waypoint on arrival, the waypoint removed far away, W and a pad trigger taking the wheel, Cruise Around, Turn
  Everything Off, the Auto Drive and Teleport to Waypoint hotkeys bound to letters and used, settings.ini's keys and
  header. 24 checks. The layer runs (larp, Nerr, MiniXS, Vodka, darner, and their migrations) pass with the new hotkeys.
- Simulator: `KEROSENE_SIM_JUMP=1` (IS_PED_JUMPING added to the fake game): the take-off speed (sqrt(2 g h)) and Jump
  Forward's 45 degrees, the push in flight, protection on and off, the high landing on its feet, a bounce, a second jump
  right after a landing, Noclip mid-air, off. 20 checks.
- Simulator: `KEROSENE_SIM_HEALTH=1` keeps health and the six vitals per ped: regeneration (the wait after a hit, the
  steps, full, never the dead, off), the Armour Vest (the profile alone, a refill, the vest on a character who isn't Jason
  or Lucia, nothing giving armour, the vitals logged). 22 checks.
- Simulator: `KEROSENE_SIM_HEAT=1` plants police records (and look-alikes) in memory and works the Heat page: Clear
  Identification, each switch (at once, no new search), a record whose heat ended (never written again), Clear Heat, no
  heat. 24 checks.
- Simulator: `KEROSENE_SIM_KEYBINDS=1`, then `=2` (ViceHook's getHookKey / setHookKey / requestPluginReload and the
  keyboard filter's per-key block added to the fake game): G for God Mode, Alt+G for Run Speed (its wrap at 5x), E with
  Shift held, Keep From Game, the menu open, refused keys (a hotkey's, ViceHook's Insert, W alone, Esc on a new binding),
  LB + Y for Super Jump and the menu's RB + Left refused, a link (the menu opens on Teleport), a row with a prompt, a
  binding's page (Esc for no key, When, Try It, Delete Binding), a hotkey refused a binding's key and combo, Reload
  Plugins moved to Home, then F11 (Noclip's automatic key moves), then none, its pad combo reloading, Right with Insert
  taken, settings.ini; the next session reads it all back. 69 checks. `KEROSENE_SIM_PADKEYS=1`: - and Backspace cancel a
  key being picked, Esc gives none (`noclip_key=none`), Right puts back automatic. The whole simulator passes (main run
  636 checks, every other run as before).
- Simulator: `KEROSENE_SIM_REMEMBER=1`, `=2`, `=3` run three sessions on one Kerosene folder (`run_sim.sh` runs them):
  on by default, what's written, what comes back and when, a list found by its text, a value changed outside the menu,
  Forget, switched off and still off after a restart. 36 checks.

## 0.10.2-alpha (2026-12-10)

**Vehicle Mods, every controller, WASD with the menu open and update.bat.** Every controller works in the menu and the game with nothing to install, W and S keep driving under larp (the menu left larp's F5), darner loads Kerosene again, and the installer asks one simple question. Also new: MiniXS and bandaid.

Thanks to [Marek-Codex](https://github.com/Marek-Codex) ([#49](https://github.com/ACDevkit/Kerosene/pull/49), co-author:
the larp F5 / F8 clash behind [#43](https://github.com/ACDevkit/Kerosene/issues/43) and
[#39](https://github.com/ACDevkit/Kerosene/issues/39); [#23](https://github.com/ACDevkit/Kerosene/pull/23), co-author:
live custom paint and nitrous), and to chithung666, linivx2 and Gamen0ut for the reports and
the workaround.

Fixed
- **A pad that works in the game but not in the menu.** Kerosene now reads DualShock 4, DualSense, DualSense Edge and
  Switch Pro pads itself (HID, USB or Bluetooth, read only), so they work the menu under every layer.
- **The d-pad moving the game while the menu is open.** The game's own pad input (GameInput) no longer gets the d-pad,
  A and B while the menu is open, whatever reads the pad. `pad_game_filter=0` turns it off.
- **Kerosene not loading under darner v2026.12.08.01 and newer (#60).** That darner loads mods only with
  `DARNER_MODS=1` in its `darner-settings.txt`. `install.bat` adds it (and takes out `DARNER_NO_MODS`), keeping your
  other settings and saving the old file; it follows darner's home (`%LOCALAPPDATA%\darner`, the folder picked in
  darner's F1 menu, or `DARNER_HOME`) wherever darner.exe is. Confirmed by the reporter.
- **W and S stopping driving after opening the menu under larp (#43, #39).** larp's builds since 2026-12-06 (LarpCity,
  MiniXS, Vodka, bandaid) use F5 to force on-foot mode and F8 for the vehicle camera's auto-center, and Kerosene's menu
  was on F5: every opening flipped force on-foot, so after an odd number W and S stopped driving while A and D steered.
  Under larp the keys are now F4 menu, F3 clean recording, F1 Ghost Observer, F11 noclip, F12 First Person, and F5 and
  F8 are larp's; a saved F5 or F8 goes back to automatic with a notification. Nerr keeps F1 to F4 (its panels), so it
  gets keys of its own (F5 menu, F8 clean recording, Home Ghost Observer), and MiniXS too (F4 menu, F2 clean, Home
  Ghost Observer, End First Person: it also uses F1, F3, F10 and F12). From PR #49 by Marek-Codex (co-author).
- **settings.ini losing the Visuals settings.** Its header stuck to the first setting on every save; fixed, and files
  already written that way are read back correctly.

Added
- **Vehicle Mods** (in Vehicle Options), the start of vehicle modification. Custom paint in any colour,
  primary and secondary, live as you change it (Live Paint on), or with Apply Paint; 13 presets, Secondary Same As
  Primary and Restore Original Paint. The colour is matched to the nearest of the game's own paints (about 4,000, read
  from its mod-item catalog) and fitted the way the mod shop does, so it stays on the car. Nitrous fits or takes off the
  basic nitrous part; **Unlimited Nitrous** (EXP) fits it if needed and keeps the tank full, and Refill Nitrous fills it
  once; turning Unlimited off or changing car takes back what Kerosene fitted. A car that can't be modded says so. From
  PR #23 by Marek-Codex (co-author); paint catalog offsets and nitrous natives from letilav0/VISE (MIT). To confirm in
  game; engine, brakes and gearbox parts stay N/A.
- **No DS4Windows or Steam Input needed in the game.** Under VIctory, foxhound, Ocean Drive and darner, a pad the layer
  can't read is shown to it as an Xbox pad, inside the game, only then, and never next to a real Xbox pad, DS4Windows
  or Steam Input. `pad_emulation=0` turns it off.
- **SDL3.dll for larp builds without one.** The larp zip carries the official SDL 3.4.22 and `install.bat` adds it only
  where there's none, so plain larp reads PlayStation and Switch pads. A layer's own is never replaced.
- **Button labels that follow the pad:** cross / circle / R1 on PlayStation, B / A / R on Nintendo (8BitDo in Switch
  mode too).
- **WASD with the menu open.** Only the menu's own keys (arrows, numpad, Enter, Backspace, the menu key) are kept from
  the game, on every layer; typing, setting a hotkey, freecam and noclip still keep every key. `menu_keys_only=0` brings
  back the old whole-keyboard block.
- **W and S drive on every layer.** In the driver's seat, where a layer leaves W / S as the stick, Kerosene adds the
  throttle and brake; a layer that gets it right is unchanged. A backstop to the F5 fix above (larp's force on-foot left
  on, a seat the layer misreads). `keyboard_driving=0` turns it off.
- **update.bat, the updater.** In the zip and in the Kerosene folder of every install: double-click it (game closed)
  and it finds every copy of Kerosene on the PC (as install.bat finds the layers, plus every folder install.bat
  installed into, noted in `%LOCALAPPDATA%\Kerosene\installs.txt`), shows each one's version and asks first. Older
  copies get the newest release from GitHub (git.kerosene.gg, its mirror, when GitHub doesn't answer; pre-releases
  count): only the zip they need is downloaded, checked against the release's SHA-256 list, and that release's own
  install.bat puts it in, so every layer's files go where the new version puts them and the old ones go to
  Kerosene-backup. Never anywhere new unless you paste a folder (`update.bat "<folder>"`), never a downgrade, nothing
  when all is current; `/check` only shows what it would do. It works from 0.10.2 on: install 0.10.2 by hand once.
- **A simpler installer.** Double-clicked, `install.bat` asks: [1] Find my game for me, or [2] I'll paste the folder
  (the one you start the game from; it works out where mods go and tells you if you need the other zip). Every "found
  it" question also offers P to paste another folder. `install.bat "<folder>"` does the same.
- **MiniXS** (`MiniXS.exe`, a fork of larp): menu on F4, installed into `%LOCALAPPDATA%\larp\mods` with no loader
  (`install.bat minixs` from either zip).
- **bandaid** (dasidk/bandaid, a larp fork run from source): menu on F4, installed beside `target\release\bandaid.exe`
  as for Vodka; larp built from source the same way. Supported from its README, not tried in game yet.

Changed
- **A mirror at git.kerosene.gg.** [git.kerosene.gg/ACDevKit/Kerosene](https://git.kerosene.gg/ACDevKit/Kerosene)
  mirrors [GitHub](https://github.com/ACDevkit/Kerosene), which stays Kerosene's home (code, releases, issues); each
  release's files are on both, and kerosene.gg's download links and update.bat use whichever is up.
- **Up-to-date menu descriptions.** The main menu's descriptions list what each menu has now, and Menu Settings > About
  credits larp's hotkeys and Vehicle Mods (Marek-Codex) and SDL 3. Vehicle Mods is in Vehicle Options, so the main menu keeps its 18 entries.

Known limits
- The in-game Xbox-pad emulation passed every test outside the game but hasn't been seen in a game yet on VIctory,
  foxhound or Ocean Drive; bandaid hasn't been tried in game. KNOWN-LIMITS says what to send if either doesn't work.
- A darner update that resets its settings can take `DARNER_MODS=1` out again: run `install.bat` again (or
  `update.bat`).
- Some antivirus programs distrust a batch file that downloads: `update.bat` is plain text (open it in Notepad), only
  downloads from GitHub or git.kerosene.gg over HTTPS, and installs nothing it can't check against the release's
  SHA-256 list. If one blocks it, install the new zip with `install.bat` as before.
- Vehicle Mods hasn't been tried in game yet. Paint lands on the nearest of the game's own paints, so a colour can be a
  shade off; a vehicle that can't be modded ignores it (the menu says so). Unlimited Nitrous and Refill Nitrous are EXP:
  their natives come from VISE's static research.

Developer notes
- New `src/pads.cpp`: the HID reader (its own thread and module reference, ends 3 s after the last read), and nine x64
  stubs in memory of their own, never freed, that let go by themselves 0.4 s after Kerosene stops and are shared after
  a hot reload: GameInput's GetGamepadState (menu buttons, and the W / S triggers), GetKeyCount and GetKeyState; XInput's
  GetState, GetCapabilities and SetState (the emulation); GetAsyncKeyState / GetKeyState, GetKeyboardState and
  GetRawInputData (menu keys). All checked with Windows' calling convention. `pads::block` is now the one way to keep
  input from the game; `game::driverSeat()` drives the W / S check.
- Tests: `tests\pads\run-pads-test.cmd` (filters, reader, emulation, keyboard driving; `live` shows your pads), the
  simulator's `KEROSENE_SIM_PAD=1` and `KEROSENE_SIM_LAYER=larp / larp-migrate / minixs / minixs-migrate / nerr /
  nerr-migrate` (each layer's keys, and saved keys that are the layer's own going back to automatic), and installer cases for MiniXS (M1-M7), SDL 3
  (S1-S6), darner (D1-D10), a pasted / named folder (P1-P8) and bandaid (B1-B7).
- `tools\get_sdl3.cmd` fetches the pinned SDL release (SHA-256 checked) for `release.bat` and `test_build.cmd`; no DLL
  goes into the repository. `test_build.cmd` also covers MiniXS, bandaid and darner's `DARNER_MODS`.
- New `src/vehcustom.cpp` (the Vehicle Mods page) and, in `src/vehmods.cpp`, `vmods::paints()` / `nearestPaint()`: the
  game's paint items read once from its mod-item catalog inside SEH (1.0.2.1 only, at most 3 tries). Notes in
  `research/paint/NOTES.md`.
- `install.bat /list` and `/which "<folder>"` (for update.bat; they change nothing) print one line per copy:
  `KEROSENE-INSTALL|layer|zip|what to pass to install.bat|mods folder|version`. The version comes from the
  `KEROSENE-VERSION:<version>:` string Kerosene.asi now carries (main.cpp), or for older builds from its
  `v<version>` string. The installer writes `Kerosene\version.txt` and notes each mods folder in `installs.txt`.
- `release.bat` puts `update.bat` in both zips and in `mods\Kerosene` (with `mods\Kerosene\updater\install.bat`),
  and writes `dist\Kerosene-<version>-SHA256SUMS.txt`, which must be attached to the release with the zips
  (`tools\publish_release.ps1 -Assets`): update.bat skips a release without it. Tests: installer cases I1-I4 and
  update.bat cases U1-U15 in `tests\installer\run-tests.cmd` (a local release feed stands in for the servers:
  `KEROSENE_UPDATE_FEED`).
- Logs: `pads:` and `keyboard:` lines say how input reaches the menu and the game; `vehicle mods:` lines say what was
  painted or fitted, and `vmods:` the paint catalog count per slot.

## 0.10.1-alpha (2026-12-09)

**Nerr and Vodka, play as or copy any NPC, Saved NPCs, Infinite Fuel and Focus, Criminal Profile, Relationship, six
stars and a working Reveal Map.** The larp zip works on Nerr and on Vodka, skuza's
fork of larp, and `install.bat` finds both. You can take over a person in the street or become a copy of anyone, keep
twenty people with their outfits and star any model's looks, keep your tank and your Focus full, set and lock Jason's
and Lucia's criminal profile and relationship, go to six stars and lock your wanted level, cash and BuckMe, and clear
the map's fog. Add Cash now works from $0. Everything new was checked in game on 1.0.2.1.

Thanks to [woxa99](https://github.com/woxa99) ([#20](https://github.com/ACDevkit/Kerosene/pull/20): Vodka, the NPC
features, Unlimited Focus), [Gamen0ut](https://github.com/Gamen0ut) ([#54](https://github.com/ACDevkit/Kerosene/pull/54)-[#58](https://github.com/ACDevkit/Kerosene/pull/58):
fuel and no key, Irredeemable, Refill Focus, Relationship, six stars and the locks),
[lixiangwuxian](https://github.com/lixiangwuxian) ([#35](https://github.com/ACDevkit/Kerosene/pull/35): Criminal Profile)
and [Kyuhl](https://github.com/Kyuhl) ([#48](https://github.com/ACDevkit/Kerosene/pull/48): Reveal Map). Also fixed: a
freeze, then a crash, under Nerr when a Bluetooth controller disconnected.

Added
- **Nerr support.** The larp zip works on Nerr (Nerr-Windows-x64, 4.0 r5): Nerr keeps larp's layout in its `runtime`
  folder. `install.bat` finds Nerr by itself (searching, the running game, or the Nerr folder dragged onto it, also
  its `runtime` or `runtime\bin` folder) and installs into `runtime`; Kerosene copied by hand into Nerr's own folder,
  where nothing loads it, is moved to the backup. It leaves Nerr's `runtime\mods\Menyoo` alone and warns when Nerr's
  own "Load local DLL and ASI mods" is on. Tested in game: menu, noclip, wardrobe, model change, vehicle spawning.
  `tests\installer\run-tests.cmd` has Nerr cases (N1-N9). The install guide in the larp zip (`INSTALL.txt`) has a NERR
  section (where the files go, Nerr's keys, how to uninstall), and the README, ADDONS and KNOWN-LIMITS cover Nerr.
- **Vodka support** (the Vodka port by woxa99, pull request #20). Kerosene tells Vodka apart by its program,
  `vodka.exe` (or `larp.exe` with `vodka-launcher.exe` beside it, as in Vodka's releases before the rename), and keeps
  off Vodka's own keys: F5 (force on foot), F6 (cursor lock), F7 (first person), F8 (vehicle camera auto-center), F9
  (performance HUD) and F10 (settings menu). The automatic keys there are **F4** for the menu, F3 clean recording, F2
  Ghost Observer, F11 Noclip and F12 First Person. A key saved earlier that Vodka uses goes back to automatic with a
  notification. Before this, Kerosene took Vodka for VIctory and put the menu on F7, Vodka's first-person key, and
  First Person on F5, its on-foot toggle. Menu Settings > Hotkeys names the layer, and First Person says Vodka has its
  own. **The larp zip and its installer:** Vodka has no `bin` folder: it loads `xinput1_4.dll` from beside
  `vodka.exe`. `install.bat` finds Vodka (from the Vodka launcher's settings, a running Vodka, the folder used last
  time or the same search as larp's, all in one pass), puts the zip's `bin\xinput1_4.dll` beside `vodka.exe` and the
  `mods` folder next to it, asks before replacing another mod's `xinput1_4.dll`, saves what it replaces in
  `Kerosene-backup`, and warns when a `mods\ViceHook.dll` one folder up would load instead. When it finds more than
  one of larp, Nerr and Vodka it lists them by name and asks. It never changes Vodka's own files, and Vodka's updater
  leaves Kerosene's alone. `tests\installer\run-tests.cmd` has Vodka cases (K1-K16). The larp zip's `INSTALL.txt` has
  a VODKA section, and the README, the VIctory/darner guide and the addon guide cover Vodka.
  `release/vicehook-vodka-loader.patch`, from the same pull request, is an optional change to ViceHook's loader: it
  already finds `mods\` beside `vodka.exe`, and with the patch it never takes one from the folder above under Vodka.
- **Play as Nearest NPC** (Peds; from woxa99's pull request #20, through the same control switch as the Model Changer). Take over the person
  you face within 10 m (else the nearest) who is on foot and play as them, in their own clothes; **Restore Original Character** brings you
  back, and they stay in the world. Not story characters (taking Lucia while you're Jason would hand the story a ped
  it doesn't expect), the cast of a story scene (only the street's own people: taking the prison prologue's
  inmates crashed the game), your bodyguards, animals (Peds > Animals) or anyone in a vehicle. Your story character is kept
  hidden as for a model change, and comes back by itself if the NPC dies; you can go from one NPC to the next, or to
  any model in the Model Changer. **NPC Inspector > Play As Selected Ped** does the same for the ped you selected.
  Not while you're in a vehicle, during a character switch or with the screen faded out.
  Beyond the pull request: the NPC you leave goes back to the world as it was. God Mode, Invisible and Freeze, which
  the Player page keeps putting on the ped you control, are taken off it again (before, a ped you played as with God
  Mode on stayed invincible), and the game may stream it out again. The pull request's mission and cutscene checks
  are left out: they asked three unnamed natives by guess, and a wrong guess would refuse the switch in free roam (the
  Model Changer has no such check either). The NPC is moved onto the spot you stood on, not 1.5 m beside it (which
  could be inside a wall), unless you were an NPC yourself, who stays there.
- **Copy Nearest NPC** (Peds). Become a copy of the person you face, their model in the clothes they wear, the way
  Saved NPCs' Become Them does; they stay where they are. It works on anyone, the people of a story scene too, who
  can't be taken over. Restore Original Character brings you back.
- **Saved NPCs** (Peds; woxa99's idea from pull request #20). Twenty slots, kept between game sessions in
  `Kerosene\saved_npcs.ini`. **Save Person You're Facing** (within 10 m, else the nearest) and **Save NPC Inspector's
  Ped** at the top save them with their model and exact outfit into the first free slot. Each saved person opens their
  own page: **Spawn Them** (3 m in front of you, dressed as they were), **Become Them** (Restore Original Character
  brings you back), **Replace With** the person you face or the inspector's ped, and **Delete**; Right on them spawns
  them at once. Several can stand around together (Despawn Previous is the Ped Spawner's). The outfit is saved and put
  back by the Wardrobe's outfit code (every piece by its key, as Wardrobe > Outfits does), not the pull request's:
  that kept one outfit hash per NPC, read through an unnamed native, and asked the game's outfit task for it again, so
  an NPC in a mix of pieces (which has no such hash) came back in its model's default clothes. Clothes with no key of
  their own (a model with looks, such as the prison's guards and inmates, `m_int_prolo_f_00` with 72) only come back
  as the look they belong to, and the game doesn't say which look a ped wears. So the first save of such a model
  learns the pieces of each of its looks whose files are in, on a hidden ped under you (a few seconds, once: they're
  kept in `Kerosene\look_items.ini`), and every save picks the look holding the ped's pieces, or the closest one, and
  keeps `look:N`; the slot shows it ("M Int Prolo F 00, look 12"). Looks are never tried on a ped you can see or on
  you, and a second press of Right while a save runs is ignored. A slot saved before this (as the model alone) says to
  save it again.
- **Saved Character Looks** (Peds, EXP; from woxa99's pull request #20). Press **Right** on a look in **Character Looks**
  (any Clothing page, or the Wardrobe while you're a model) to star it; up to 150 starred looks are kept between game
  sessions in `Kerosene\saved_character_looks.ini` (model and look number). In **Peds > Saved Character
  Looks** each one opens its own page: **Spawn in This Look** (3 m in front of you), **Become This Look** or **Remove
  Star**; Right on it spawns it at once. A starred look shows **Starred** on its row.
- **Select Nearest Ped** on the ped Clothing page (Peds > Ped Spawner > Clothing, NPC Inspector > Clothing; from
  woxa99's pull request #20): the page dresses the person you face within 10 m instead, else the nearest within 40 m,
  who becomes the NPC Inspector's ped too.
- **Infinite Fuel, Refuel and No Key Needed** (Vehicle Spawner and Vehicle Options; Gamen0ut, pull request #54; all four checked in game on
  1.0.2.1). A spawned modern car asked for "Clone Key" and wouldn't start until the story gives the Key Cloner (chapter
  3): **Vehicle Spawner > No Key Needed** (on by default) unlocks every car you spawn and clears its immobilizer, as it
  appears and again 1 s and 4 s later, and **Vehicle Options > Unlock (No Key)** does it for the car you're in (lock
  state 1, then 0xE0EF4FFB6A7C23C7 / 0xEF7185CF3B34C7C6 with FALSE, as oakboat/gta6master and VISE do). **Refuel**
  fills the tank (its row shows the fuel left) and **Infinite Fuel** keeps the tank of the car you're in full, on the
  petrol natives from VISE's analysis of 1.0.2.1; the car you leave burns fuel again. Kerosene sets the tank's minimum
  when you change cars and checks it every few seconds, instead of every half second.
- **Unlimited Focus** and **Refill Focus** (Player, beside Unlimited Stamina; Unlimited Focus from woxa99's pull request
  #20, Refill Focus from Gamen0ut's pull request #56). The Focus meter, the bar behind slow motion while you aim, is the
  player's special ability (slot 0). Unlimited Focus tops it up four times a second through the game's own charge
  native, so slow motion lasts as long as you aim; Refill Focus fills it now, and its row shows the meter (13 is full at
  Focus level 1). For whoever you control, while their Focus is on: a character the story hasn't given Focus yet is left
  alone. Through the named special-ability natives #56 checked in game (the bar stayed full through 45 s of Focus), not
  #20's unnamed setter; nothing in the game is patched.
- **Criminal Profile** (Player; lixiangwuxian, pull request #35, and Gamen0ut, pull request #55). Jason's and Lucia's
  profile, Professional, Hardened, Violent, Psycho or Irredeemable: pick one and press Enter and the character has it at
  once (the pause menu and the check-in screen follow), set the exact **Score** behind it (-100 to +10), or **Lock** it,
  so the game's changes as you play are undone within a second. The profile is the game's "temperament" score, set
  through the game's own setter (#35's research; #55 moved it a step at a time through the crime-event native, which
  isn't needed); Irredeemable is a separate condition, set and taken away at once (#55, checked in game, kept through a
  save / reload). Both pull requests' locks are one here, checking once a second and stepping in only when the game moves it.
- **Relationship** (Player; Gamen0ut, pull request #57, checked in game on 1.0.2.1). Jason and Lucia's relationship, 0
  to 100: the value and the range the story allows right now, **Set Relationship** to any value (even outside that
  range, with the matching grade) and **Lock Relationship**. The game refuses a value outside the range, so, as
  oakboat/gta6master does, the range is widened for the call and put back at once, with every field checked first
  (game build 1.0.2.1 only). Kerosene's version builds for the simulator too (#57's game-memory code was Windows-only).
- **Six stars and Lock Wanted Level** (Player > Wanted Level, a new page; Gamen0ut, pull request #58, checked in game). The wanted rows
  get a page of their own (Never Wanted stays on the Player page too, and the Wanted Level row shows your stars): Clear
  Wanted Level, Stars **0 to 6**, Set Wanted Level and **Lock Wanted Level** (set back within a second; Never Wanted
  wins). A raise to 6 used to stop at 5: the wanted score is capped one point under the 6-star threshold, and the game
  lifts that cap itself (SET_MAX_WANTED_LEVEL(6) and _SET_MAX_WANTED_LEVEL_2(20000), traced in game) when it gives the
  6th star, so level 6 does the same; any lower level puts the 5-star cap back. #58's separate 6 Stars switch is the
  6 on the Stars row here (Lock keeps it).
- **Lock Cash and Lock BuckMe** (Player > Cash & Bank; Gamen0ut, pull request #58, checked in game). Lock Cash keeps
  your story character's wallet at its locked amount (spending and earning are undone within 2 s; spent to $0, it's
  paid back in the new Add Cash way); Lock BuckMe tops the balance back up when it drops. Add / Set change the amounts
  they keep.
- **Reveal Map works at last** (World; Kyuhl, pull request #48). The fog reveal native does nothing for a fog-map hash it doesn't
  know, which is why every name tried did nothing: read from the running game, there is one fog map, 0x36548962. Reveal
  Map clears the fog from the whole pause map (about 420,000 points, a few milliseconds of calls a frame instead of #48's
  fixed 500, so it's quicker without a stutter). It can't be undone (the cleared fog is saved, and the game can only fog
  the whole map again), so it asks for a second press.

Fixed
- **A freeze, then a crash, when a Bluetooth controller dropped under Nerr** (ViceHook, `larp-support` commit
  a204bbb). ViceHook read the layer's SDL gamepads by calling SDL from the game's script thread; while Nerr's input
  thread held SDL's lock for a dropped DualSense, the game waited on it until its watchdog ended it. ViceHook now keeps
  what the layer itself reads through SDL_GetGamepadButton and SDL_GetGamepadAxis and never calls SDL. Pads still reach
  Kerosene the same way under every larp. ViceHook still reports 0.3.2.
- **The Wardrobe mixed up peds** (since 0.10.0). It kept what it knows of each ped (the look it put on, the clothes to
  put back, Stay Undressed) under the first half of the ped's handle, which in this build is the same for every ped
  of a session, so each ped it touched wiped the last one's. It now keys by the whole handle (Animal Controls too).
- **The larp install guide listed the wrong hotkeys** for Ghost Observer and First Person: under larp they are F4 and
  F12 (since 0.9.1), not F6 and F5.

Changed
- **Add Cash works from $0, and for the character you control** (Player > Cash & Bank, EXP, build 1.0.2.1). It pays
  the character's own inventory through the game's own transaction, as when the story pays you, so the game creates the
  cash item for an empty wallet (before, you needed at least $1 first), and an NPC or model you play as that has a
  wallet of its own gets the cash. The **Cash** row shows the cash of the character you control ($0 for an empty wallet,
  "no wallet" for an NPC without one), and Add Cash only reports success once the balance has gone up. Set Cash still
  sets your story character's wallet. The method is worldsmith's (worldsmithh and its contributors, GPL-3.0-or-later,
  used as research, no code taken); the 1.0.2.1 addresses were found by woxa99 (pull request #20); the code is
  Kerosene's own and checks every function's bytes first, like the rest of the wallet.
- **Translations:** every new 0.10.1 text is in Simplified Chinese too (205 texts, with 23 from 0.10.0 that had none),
  and in `data/locales/en-US.ini`, the translators' list. Criminal Profile shows Jason's and Lucia's names translated. The
  new Chinese was written for this release, following xuanwoa's terms; a review by a native speaker is welcome.
- **Set Wanted Level** says the level you asked for: the game applies it a moment later, so reading it at once said
  0 (Gamen0ut, #58). Turning Never Wanted off puts the cap back at 5 even after a 6-star chase.
- **Long program paths:** the layer is read from the program's full path even when it's longer than 260 characters.
- **`state.ini` knows which run of the game wrote it.** It keeps your hidden story character across a hot reload; now a
  reference left by an earlier run, which could name another ped now, is never taken for yours (woxa99, #20).
- **Menu rows that rebuild their own page:** an action or option that does it (most saves and deletes, Show Rejected Models) no longer runs from
  the row it replaces (woxa99, #20, for actions).
- **Restore Original Character** while you already are your story character clears what it remembered, and your story
  character's persistent record is now found through `_GET_PERSCHAR_INDEX_FROM_PED_INDEX` first (woxa99, #20).
- **Menu rows can have a second action on Right** (woxa99, #20); the footer names it ("Right: Save Here"). Saved NPCs,
  Saved Character Looks and Character Looks use it.

## 0.10.0-alpha (2026-12-08)

**Addons: other plugins can now add their own pages to Kerosene's menu.** Copy an addon's `.asi` next to `Kerosene.asi`
and its pages show under **Addons** on the main menu, drawn by Kerosene like its own; making one takes one C header and
two functions ([docs/ADDONS.md](docs/ADDONS.md), [kerosene.gg/addons](https://kerosene.gg/addons/)). The addon API is by
[NaVAWU](https://github.com/NaVAWU). Also new: Body Shape for Jason and Lucia, a wardrobe for any ped, Character Looks,
310 animals you can play as, Simplified Chinese, and the menu in full screen again.

Added
- **Addons: your own pages in the menu** ([pull request #30](https://github.com/ACDevkit/Kerosene/pull/30), by
  [NaVAWU](https://github.com/NaVAWU)). An addon is a separate `.asi` that sits next to `Kerosene.asi`; its pages show
  under **Addons** on the main menu, drawn by Kerosene like its own. Install one by copying it into the mods folder and
  restarting the game (or pressing Insert). **Addons > Addon Settings** switches each addon on or off (saved), shows
  its status and last error, rescans, and sets the fault guard and the **Limits** (jobs, rows, pages, events,
  notifications, log lines, list entries). Every call into an addon is guarded: a crash is caught and logged, and an
  addon that crashes three times in 30 seconds is switched off until you switch it on again. Addons are native code in
  the game process: only install ones you trust.
  For addon makers: one plain C header (`include/kerosene_addon.h`, API 1.1) and two exported functions. An addon can
  add buttons, switches, numbers, lists, links, live text, headings and text prompts, keep values between sessions,
  add vehicles, peds, scenarios, locations and themes to Kerosene's lists (from files in
  `mods\Kerosene\addons\<id>\` or from code), run a function every frame or as a job that may wait, and be told
  when the menu opens or closes, Kerosene spawns a ped or vehicle, the player's model changes, the player teleports,
  Turn Everything Off or Reload Data Files is used, or clean mode changes. [docs/ADDONS.md](docs/ADDONS.md) has
  installing, a first addon in a few minutes, how it works and the reference. Two examples build with a double-click:
  `examples\example-addon` (one of each row, saved values, events, a car for the spawner, a button that crashes it to
  try the guard) and `examples\chaos-addon` (a random effect every 30 seconds). Reworked on merge for 0.10.0: addon
  text is translated like Kerosene's own (Chinese Addons pages, and the NPC Inspector's scenario list finds addon
  scenarios under Chinese too); number formats may have `%%`; a text prompt more than 64 rows down a page answered as
  the wrong row; the ped made for your own body on a model change isn't reported as a spawn; an addon without lists of
  its own no longer reloads every list (restarting the model checks) when it starts or stops; events nobody listens to
  aren't queued; addons never take the last 8 of the worker's 32 job places; a second copy of a crashed addon is
  refused; nothing new starts after Unload Kerosene. 153 simulator checks.
- **Wardrobe > Body Shape: Jason's and Lucia's body, size, face, clothes fit and bounce** (EXP, game build 1.0.2.1
  only). From the [Modmee Character Editor](https://github.com/Modmee/modmee-character-editor) by
  [Modmee](https://github.com/Modmee), used with its author's permission and written again as Kerosene's own code inside
  the menu; Modmee is built on the research of KLVS and Z-ROX, and the body controls' names come from SixNG by
  holdmysocks (OpenVI by TheoBIET). What's there:
  - **Body Fat** and **Body Muscle** move every body part at once; six pages (Chest, Belly & Waist, Hips & Butt, Legs,
    Arms & Shoulders, Back & Neck) fine-tune 36 of the game's own body controls: fat and muscle per part, breast size,
    height, spacing and roundness, cleavage, hip width and height, butt size, love handles, biceps, triceps and more.
    Each slider runs left (less) or right (more) from the character's own body.
  - **Body Size**, 100% (the character's own) up to 125%. Never smaller than their own. **Stand Straight When Taller**
    (on) lifts the hips and straightens the legs, so a bigger body doesn't walk on bent knees.
  - **Face Shape**: 30 sliders for the head, jaw and chin, cheeks, eyes (iris and pupil too), ears, teeth and neck,
    with Random Face and Reset Face. Head and eye growth are capped.
  - **Clothes Fit**: clothes further from the body or closer at the chest, waist, hips, legs and shoulders, the bust of
    a bra or top, shoulder width and arm length.
  - **Bounce**: breast and butt bounce on a spring that follows the body, with softness and settling. Off by default.
  - **Random Body**, **Reset Body** and **Reset Everything**.
  Jason and Lucia each keep their own settings, saved in `Kerosene\bodyshape.ini` and put back every time you play
  them; a model you became in Peds is never changed (adults only, and a model's body isn't the character's). Unload
  Kerosene puts the character's own body back. Face, fit, bounce and standing use a hook on the game's skeleton-posing
  routine that a game thread never falls into freed memory from, even after an Insert reload; every game read, write
  and call is guarded, and a fault switches only that part off. Not to be used together with the Modmee Character
  Editor itself (both hook the same routine: Kerosene leaves it alone and says so). 19 simulator checks.
- **Simplified Chinese** ([pull request #15](https://github.com/ACDevkit/Kerosene/pull/15), by [xuanwoa](https://github.com/xuanwoa), with
  [wangziyi12939](https://github.com/wangziyi12939)'s zh-CN work on that pull request): Menu Settings >
  Language (saved as `language=zh-CN` in settings.ini; reload Kerosene to apply). Menus, descriptions,
  notifications, ESP and overlay labels, and names of vehicles, peds, weapons, locations, animations and wardrobe
  items. Anything without a translation stays in English. Titles that aren't Latin letters are drawn in the normal
  font (Pricedown has Latin letters only); wide characters are measured as two and Chinese text wraps between
  characters. Translations live in `Kerosene\locales` (`docs/TRANSLATING.md`, `tools/validate_locales.py`); one whose
  `%d` / `%s` don't match the English is skipped at load, so a bad entry can't crash the game.
- **One wardrobe for any ped: NPCs, spawned peds and models you became** ([issue #1](https://github.com/ACDevkit/Kerosene/issues/1),
  path by [nvianin](https://github.com/nvianin), EXP, build 1.0.2.1). Jason and Lucia keep their wardrobe as it was.
  Every other ped gets the same page, on its live look: **NPC Inspector > Clothing** (it was N/A) for the selected ped,
  **Peds > Spawner > Clothing** for the ped you spawned last (a spawned ped also becomes the inspector's selection),
  and **Wardrobe** itself when you became a model in Peds (it follows you through model changes). On it:
  - **Wearing Now** lists every piece of clothing on the ped, its own clothes included (named from the catalog, or
    "jackets piece 0x..."), never its body; select one to take just that piece off.
  - **Clothing** and **Hair & Body**: the catalog pieces that have a version for that body (asked of the game's key
    builder once per body type, since most colours carry no gender tag). The game loads it, what it covers comes off
    first (clothing only over a body; accessories and hair always), it goes on in place, and whatever else is then in the
    same place comes off: a new hair or brow colour replaces the old one instead of piling up behind it. Colours only
    show on the catalog's hairstyles; on a ped's own hair Kerosene says to put one on first.
  - **Take Off Everything** and **Stay Undressed** (for the selected NPC too).
  - **Put Clothes Back**: the look from before Kerosene's first change to that ped, put back exactly (the game's own
    pieces too, from their keys).
  - **Outfits**: five per model, saved as the pieces' keys; wearing one loads all its pieces together.
  - **Dress Like Me** / **Dress Me Like This Ped**: copy a look between you and the selected ped; a piece with no version
    for the other body is left out and reported.
  How: every worn piece's definition holds its item at +0x50 and the game's record of it its 12-byte key; the key for a
  body (0x01A67930, every LOD), the loader (0x007A0E80, no callback, polled with 0x019E4DD0), the game's script command
  `_0x33E80177B03DA5B6` to put a piece on, and RemoveMetaPedItem (0x019E50C0) to take one off. The game's async
  StreamAndEquipItem (0x02F800E0) isn't used: its completion holds on to the ped, the crash nvianin hit. Pages ask the ped's
  gender once (not once per catalog item), per-ped state is dropped when the ped is gone, nothing runs per frame unless
  Stay Undressed is on. Every routine checked against 1.0.2.1 and signature-guarded. 31 simulator checks.
- **Character Looks: any ped in one of its model's own looks** ([pull request #26](https://github.com/ACDevkit/Kerosene/pull/26),
  by [dschmidt10](https://github.com/dschmidt10), EXP, build 1.0.2.1). A model such as cs_mandy has a list of whole
  outfits in the game's outfit data (`outfit:<model>#look=N`); the game gives a ped one at random and never picks some
  of them (Mandy's look 1). **Wardrobe > Character Looks** (when you're a model from Peds), **NPC Inspector > Clothing >
  Character Looks** and **Peds > Spawner > Clothing > Character Looks** list the ped's model's looks (Look 0, Look 1...)
  and put the chosen one on where the ped stands, through the game's own dressing; **Next Look** steps through them.
  The model changer says how many looks a model has when you become one with more than one. Put Clothes Back undoes a
  look; a look switches Stay Undressed off. When the game dresses the ped again itself (a cutscene, a respawn, a model
  change) it picks its own look. Lab: `looks [$ped]`, `wearlook N [$ped]`.
  How (the call order from the Protagonist Swap Mod, [Sweet-Victory](https://github.com/Sweet-Victory/protagonist-swap-mod),
  each routine read again in the 1.0.2.1 executable): the model's record and number from the game's own lookup
  (0x000BF810), each look's 12-byte key (0x05B56080; past the last look the game gives its invalid key), the look's
  files asked for, then DirectEquipItem (0x019E4E60) in its whole-look mode with the stamp of the look's outfit record
  (0x02778940, +0x3D8). Reworked on merge: any ped, not only you through the game's player pointer (the ped found from
  its reference like every MetaPed call); the game's model lookup called instead of copied; a model's looks read once;
  first bytes of all six routines checked, every call guarded, a fault switches it off for the session; it runs as a
  job, so the menu never waits. With the PR's in-game finding of 2026-12-08: waits in seconds, not frames (the first
  time a look is used its files come from disk, slower than 30 frames at a high frame rate): dressed as soon as the
  files are in (polled with 0x019E4DD0), else tried after 0.75 s and every 0.25 s for up to 10 s.
  **The look's files are asked for with RequestMetaPedAsset (0x007A0E80), the wardrobe's request for one piece, not the
  PR's LoadLook (0x05BAFA20).** Checked in game under larp: LoadLook faulted on every look whose files weren't already
  in (only the look Mandy wore and the one a spawned Mandy wore went on; asking again 10 times never helped). It takes
  the model-streaming lock (0x074FC280 through 0x000FD6E0), which keeps its per-thread state in TLS slot 0 (+0x1438,
  +0x1440); on a plugin's script thread slot 0 isn't the game's block (14 under larp, 33 under VIctory), so it faults,
  or writes into another module's TLS where it doesn't. A look's key is a MetaPed asset key like a piece's, and the
  resident check and the outfit record already find it through that request's asset table (0x00B47170). Asked again
  every second while the files aren't in, given up after 3 asks the game turns away. **Checked in game** under larp:
  all nine of Mandy's looks go on, each in about half a second.
  30 simulator checks for character looks and story models (307 in all): the simulator runs the same waiting and
  asking loop against a stand-in for the game.
- **Animals: 310 of them, by class and habitat.** Peds > Ped Spawner > Animals and the model changer's Animals page
  now open on Mammals (124), Birds (82), Reptiles (32), Fish (54), Amphibians (7) and Crustaceans & Insects (11), then
  Land (150), Water (86) and Sky (74), and All Animals A to Z; search finds them by name. The list was 94 models under
  one Animals heading, most shown by their model names; it is now every animal model in the game's name list (the
  `cra_` / `crb_` / `crc_` / `crf_` / `cri_` / `crm_` / `crr_` and `a_c_` models), each with an English and a Chinese
  name (Boxer (Male), Bald Eagle, Bull Shark...). A numbered family with a gap gets the missing numbers too; as with
  every ped, a model the running game rejects is hidden. `tools/gen_animals.py` writes the list. A peds.txt from an
  older install (one Animals heading) gets the built-in 310 in place of its animals, so an update that keeps the old
  data folder still shows them (logged); `test_build.cmd` now copies peds.txt too.
- **Animal Controls** (Peds > Ped Spawner > Animals > Animal Controls; on by default, `animal_controls` in
  settings.ini). When you become an animal: **R / pad B attacks** the ped in front of you: within reach it bites where
  it stands, a few metres away it pounces at the ped and bites when it lands (a dog 45 damage, a bear or alligator 90,
  a small animal 10, and the ped is knocked back), with nobody near it snaps at the air. The game's own attack task
  only plays the bite and is ended after 0.7 s, or as soon as the animal starts chasing, so it never runs off.
  **Space / pad A jumps** (an animal with no jump of its own hops); **E / pad X calls** (a dog barks, others growl,
  hiss or snort at the nearest ped, or cry out with nobody around; the call ends after about a second). **Nothing
  moves the animal but you:** its own reactions are blocked, and if it moves on the ground with no key or stick held,
  its tasks are cleared at once. **Birds fly**: Space takes off, then they fly where the camera looks (W / left stick forward,
  Space and Ctrl or the triggers climb and dive, Shift faster), X / pad B lands. Becoming an animal puts its animal
  weapon in its paws when the game has one (bear, cougar, alligator, horse, shark, snake, or the generic one), shows
  the controls, and says when a water animal is on land. Nothing fires while the menu is open. The page also lists
  what you are and each control as a button. 21 simulator checks.

Fixed
- **Outfits weren't saved, didn't come back as they were, and only showed for the model you were.** Outfits for any
  ped were filed under the model's name as the menu shows it, in lower case ("model.cs mandy_1"), and the routine that
  writes `outfits.ini` drops any key with a space (left from cleaning an 0.4.0 file): every ped in the lists has one,
  so **no outfit was ever kept**. The shown name also changed with the language. And they were kept per model, so the
  Outfits page only showed the ones of the model you were. Now there are **ten outfit slots for any model**
  (`slot.N = cs_mandy|...` in `outfits.ini`), shown on every Outfits page (the Wardrobe as a model, NPC Inspector >
  Clothing, Peds > Spawner > Clothing): **wearing one of another model applies the whole thing**: you become that
  model in that outfit, and an NPC is swapped for a ped of that model where it stands (the inspector selects the new
  one; Jason, Lucia and bodyguards are never swapped). Save Current As... saves into any slot, Delete an Outfit...
  empties one. Jason's and Lucia's Wardrobe > Outfits list the slots too, by model name right under their own five
  outfits ("Cs Mandy: Outfit 1": you become that model; saving their own is under Save Current As...), and the Wardrobe as
  a model lists your story character's own outfits (back to them in it). An outfit filed per model by an earlier
  0.10.0 build moves into a free slot the first time an Outfits page opens. Wearing one was a strip and a redress, so it wasn't 1:1: hair piled up (an
  outfit's hairstyle went on next to the one worn), a ped with no body under its clothes kept its clothes under the
  outfit's, and every piece was taken off and loaded again. Now it's a difference: what the outfit doesn't have comes
  off, what it has and the ped lacks goes on, the rest stays (covering clothes on a ped with no body under them, and
  hair, only come off where a piece of the outfit takes their place; a hairstyle is never just taken off, as the ped's
  own hair may not come back). A story model's own clothes have no key, so its outfit is saved as **its look plus what
  was put on it and taken off it** (`look:N`, the pieces' keys, `-ITEM`): Vicki in look 1 with a hat comes back as look
  1 with the hat. One whose look Kerosene hasn't seen yet isn't saved (it says to put the look on in Character Looks
  first) instead of saving an outfit that can't come back. A piece that can't be saved at all is kept if the ped still
  wears it. Dress Like Me and Dress Me Like This Ped use the same (with the look when both are the same model).
  **Jason's and Lucia's outfits** lost every piece worn on the live look (one the game wouldn't add to the wardrobe):
  they're saved now (`live:ITEM`) and put back on the live look; a piece the wardrobe no longer holds is added again,
  or worn on the live look, instead of being skipped. 14 simulator checks (321 in all).
- **Story models like Mandy didn't undress, and Wearing Now listed their body** (found with Character Looks, in game
  under larp). Take Off Everything and Stay Undressed only took Mandy's accessories off ("no body under its clothes"):
  her body isn't the basetops / basebottoms layers of Jason, Lucia and the ambient peds but **bodyuppers /
  bodylowers** (3817131D / 44925BFD; with skintone, brows, lashes, their colours, haircolor and three makeup layers:
  names found by hashing candidates, they're in no category table). Those now count as the body: her clothes come
  off, the body stays. Wearing Now listed her body parts, so selecting one left a hole where it was: Wearing Now (and
  Put Clothes Back, Outfits, Dress Like Me) now only take clothing, accessories, hair and beards, catalog pieces and
  pieces Kerosene put on, never a piece in a category Kerosene can't name. Put Clothes Back on a story model: the game
  keeps no key for its own pieces (Mandy's 34: none), so they can't go back one by one; every look Kerosene puts on is
  remembered by its pieces, and when the look the ped wore before Kerosene's first change is one of them, Put Clothes
  Back puts that look on. When it isn't known yet, nothing is taken off and it says to pick the look in Character Looks.
- **As an animal you could only walk and run.** The game gives a player animal its movement and nothing else, so
  attack, jump and call did nothing. Animal Controls (above) add them; every attack, call and correction is logged
  (`animal:` lines in ViceHook.log).
- **The Wardrobe only listed owned items, and unowned ones wouldn't go on.** Its Wardrobe Items Only switch started on,
  so each category showed what the character owned; it now starts off. And for most unowned pieces the game reports the
  give done but never adds the piece ("the game wouldn't add ..."): Jason and Lucia now wear such a piece anyway, on
  their live look the way any ped does (it shows as Wearing, and in Wearing Now, where it comes off again). It isn't in
  the wardrobe, so a wardrobe change, a safe house or a respawn dresses them without it.
  Checked against the game: catalog_sp holds 4,859 clothing and 1,452 cosmetic items, the 6,311 the Wardrobe lists; its
  other item classes are vehicle and weapon mods, documents, collectibles and consumables.
- **Run Speed barely did anything: now up to 5x.** The push behind it was capped at 1.5, so even the top of the
  1.5x slider only took a sprint from 7 to about 8.4 m/s. Run Speed now goes 1x-5x (steps of 0.25) and a controller
  finds the push that holds the speed you pick: 2x sprints at about 14 m/s, 5x at about 35 m/s, walking and running
  scale the same way. It pushes the way you actually move (strafing while aiming too), only on foot and on the ground,
  and not while you're blocked by a wall or a car. There's no push in the air, and a push that slips through on the
  frame you leave the ground is taken back, so a jump keeps your run speed but can't fling you.
- **The menu didn't show in full screen** ([issue #14](https://github.com/ACDevkit/Kerosene/issues/14), reported by
  many on larp, LarpCity and larp-amd; Alt+Enter didn't help). The cause was in ViceHook, which draws the menu, the
  console and the notifications in its own see-through window over the game: it picked the game's window once, about
  9 s after start (the biggest window of the game), and hid the overlay whenever that exact window wasn't the one in
  front, so in larp's full screen it could stay hidden for good. The 0.9.2 note blamed exclusive full screen: larp's
  full screen is a borderless window, so that wasn't it. The ViceHook in both zips (larp-support build, still reports
  0.3.2) now covers whichever of the game's windows is in front, decided every time; works in physical pixels
  (per-monitor DPI), so it lines up on a second monitor or another scaling; stays above the game; and makes its window
  again if drawing fails. ViceHook.log says where it went and, when a menu is drawn but can't be seen, why
  (`overlay: ready`, `overlay: covering window ...`, `overlay: a menu is drawn but not shown: ...`). An empty
  `overlay-legacy-dpi.txt` beside ViceHook.dll turns the DPI change off. **Checked in game** by two players in full screen
  (LarpCity 1.2.5 rc1 at 2560x1440, larp-amd at 1920x1200). Kerosene's own full-screen log line now points at this.
- **Police Stockade and Police Tempesta spawned as wheels and lights only** (reported 2026-12-07). In GTA VI the body
  is a part too (the plain Stockade's D4F4F125, the Tempesta's 5CB36189), and applying a preset takes off every part
  it doesn't list (the game's routine 0x03815BE0). Their police presets (Stockade 0x526BC3A0 and 0x6459677B on kit
  0x9E5792E8, Tempesta 0x691E2C3B on kit 0xBADBDC96) don't list it, and their kits don't even have it, so the shell
  went. Now the body is put back right after the preset, with the game's own add-part routine (0x03D1E560: no kit
  check, unlike the fit native; first bytes checked, guarded, 1.0.2.1 only; `vmods::addPart`). Only the parts the
  plain kit has and the police kit lacks go back (from each kit's item list in vehicleinfo.zmt): putting back
  everything the preset took off brought the plain livery back too. Next / Previous Preset does the same on those
  kits, and lab `vkeep HASH` applies a preset that way. Applying a preset again, a later SET_VEHICLE_FIXED,
  REQUEST_VEHICLE_HIGH_DETAIL_MODEL or SET_ENTITY_VISIBLE, the preset on the frame the car exists, and the fit native
  changed nothing (in game, 2026-12-07; `research/vehicles/NOTES.md`). **Checked in game**: both spawn with a body.
- **They weren't police cars anyway**: the game files give the Stockade's police preset only a roof light bar and
  the shared police items, and the Tempesta's only black paint and rims; in game the first is the Gruppe Sechs van
  and the second a plain black Tempesta (no lights, no siren). So they're renamed and moved: **Gruppe Sechs
  Stockade** (Emergency & Military) and **Tempesta (Black)** (Super, next to Tempesta (Wrapped)). Police & Service
  has 20 versions.
- **The tracker fix could put a plain Stockade on that preset.** Its tracker-free fallback listed the harpoon preset
  0x6459677B (same kit); it now never picks one of these presets for a plain car (`vpresets::bodyless`).
- The 0.9.2 attempt at the missing body (making the car visible after the kit change, after a 10-frame wait) is gone:
  it changed nothing, and versions spawn that much faster. Simulator: 2 new checks (207).
- **No Ragdoll didn't hold against explosions** ([pull request #16](https://github.com/ACDevkit/Kerosene/pull/16), by [lemonteaau](https://github.com/lemonteaau)): with God Mode and
  No Ragdoll on, tank shells and RPGs at six stars still knocked you down, then the slow get-up. No Ragdoll is now
  held every frame (it was every 500 ms), and besides `SET_PED_CAN_RAGDOLL` it blocks the player's bumps
  (`SET_PED_CAN_RAGDOLL_FROM_PLAYER_IMPACT`) and every cause the ragdoll blocking flags name, `0x3EFFF` (all but
  dead peds; bodyguards already use the same native). Switching it off undoes all three. With falling blocked, the
  game's high-fall task never ended (it ends in a ragdoll) and you stayed flailing on the ground, so a landing from
  3.5 m or more, or a stop in the air on a ledge, now stands you up at once (`CLEAR_PED_TASKS_IMMEDIATELY`).
  **Checked in game** by lemonteaau under larp: 30 min of six-star fighting, 40 bursts of explosions within 20 m,
  never a ragdoll or a get-up; 30 m and 45 m drops. Added on merge: never during a teleport or across a jump of more
  than 15 m in a frame (a teleport, not a fall), and a character switch gives the ped left behind its ragdoll back.
  While it's on, missions can't knock you down either, and a mission's scripted drop is stood up too (1.0.2.1 has no
  cutscene native to tell). Simulator: 11 new checks (218); the whole suite and every teleport also pass with No
  Ragdoll on from the start.

Changed
- **Menu Settings > About credits the contributors:** nvianin (the wardrobe for any ped, issue #1), dschmidt10
  (Character Looks, pull request #26), lemonteaau (No Ragdoll, pull request #16), arcalone (Take Off Everything,
  issue #13) and NaVAWU (Addons, pull request #30), beside xuanwoa's translation; and Modmee, KLVS and Z-ROX, and
  SixNG by holdmysocks for Body Shape.
- **A tidier Player page.** Rows now run in the order players reach for them: God Mode, Heal & Restore Vitals, Never Wanted and
  the wanted level rows, then Noclip, Unlimited Stamina, No Ragdoll and Run Speed, then Invisible, Police Ignore You,
  Everyone Ignores You, Freeze Player, First Person and Bring Other Protagonist. The eight cash and bank rows (Cash, Cash
  Amount, Add / Set Cash, BuckMe, BuckMe Amount, Add / Set BuckMe) moved to their own page, Player > Cash & Bank. Nothing
  was removed or renamed, and your saved settings are unchanged.
- **Peds no longer has its own Wardrobe row.** "Wardrobe (Jason & Lucia)" on the Peds page opened the same Wardrobe as
  the main menu, which now covers any ped you control (Jason, Lucia or a model you became), so the second way in is
  gone. Peds > Spawner > Clothing dresses the ped you spawned.
- **Main menu: Addons** sits between Mission and Menu Settings (see Added).
- `tests/sim/run_sim.sh` copies the data folder's subfolders (locales, pricedown, themes) again; without them it
  stopped before the first check.

## 0.9.2-alpha (2026-12-07)

Fixed
- **Spawned cars came with a tracker** (requested by many). Cause: in GTA VI a tracker is a vehicle part, like a rim or
  a lightbar, and it comes with the car's factory preset. 584 of the game's 3,344 presets fit one (integrated_tracker
  344, advanced_tracker 179, military_tracker 61), on 103 of its 327 models: every Sports car, 5 of the 7 Supers, most
  expensive SUVs and sedans, the military vehicles, and 31 of the 45 Police & Service presets. A spawn gets one of its model's presets
  (the game picks), and Police & Service rows apply a police preset, so most spawns you'd pick were tracked. Read from the
  game files (`research/vehicles/tracker_presets.py` writes `src/tracker_presets.inc`). Fix (`src/trackers.cpp`):
  every vehicle Kerosene spawns is watched for its first seconds:
  - the tracker slot is read with the game's own part reader (and the car's mod items), and the tracker is taken off
    with the game's own remove-part native, the way the game's scripts do (0xBAF45734DD937C4E, each tracker item and
    the slot name `tracker`);
  - checked again: if it's still on (or this build can't read the slot and the car's kit has tracked presets), a
    plain spawn is put on one of its model's tracker-free presets (its own kit's first, so it looks closest; paint and
    trim can differ) and the remove call runs again. 87 of the 103 tracked models have a tracker-free preset; the 16
    that don't (Astron, Cavalcade, Dubsta, Hermes, Spritz, Gresley XT, Ripley, the military ones, Riot, Ambulance,
    Fire Truck, Dibnah) rely on the remove call;
  - police and captured versions keep their preset (that's the version you asked for): remove call only, and if the
    game won't take it off you're told ("Couldn't remove the tracker from Police Lowline");
  - looked at again 1.5 s and 5 s later; if the game put it back, it's taken off again (4 times at most).
  Nothing waits: one step per frame at most, on the UI fiber. Next / Previous Preset (Vehicle Options) does the same when
  the preset you pick has a tracker (your pick stays). ViceHook.log has a `trackers:` line per car.
  New rows: **Vehicle Spawner > No Trackers** (on by default) and **Vehicle Options > Remove Tracker** (any car you're
  in, a stolen one too; its value says what's in the tracker slot: None, Fitted, or ? when the build can't read it).
  Simulator: 15 new checks (the remove call works; the game ignores it; a police version; No Trackers off; Remove
  Tracker). **Checked in game** (2026-12-07): spawned cars come without a tracker. The in-game check is in
  `research/vehicles/NOTES.md`; ViceHook.log's `trackers:` lines say which way each car went (taken off, or a
  tracker-free preset).
- **Wardrobe: putting a piece on or taking one off moved you into the safe house and changed nothing** (reported
  2026-12-07). Every change respawned the story character so the game would build the new clothes; the game puts a
  respawned story character where it keeps them (from chapter 2 on, the safe house), and the respawn could come back
  in a default outfit. Nothing is respawned now:
  - The wardrobe's worn flags change as before (the game dresses the character from them later too).
  - **What comes off** (a piece taken off, or the piece a new one replaces) is taken off the live character through the
    game's MetaPed removal, like Take Off Everything: just the categories its wardrobe category uses (Hoodies: hoodies
    and sweatshirts; Shoes: shoes and boots; Bags: backpacks, handbags, duffle bags, straps and slings...).
  - **What goes on** is put on by the game's own dressing, in place: Kerosene runs the sequence the game uses to dress a
    ped (0x0384FA70 in 1.0.2.1): a look inventory tied to the ped, filled with every piece the wardrobe says is worn
    (the new one included), built, and put on by the game's own completion code. Given no pieces, the game dresses the
    character in its own record of the look instead, which brought the old top straight back (in game, 2026-12-07). Every routine's first bytes are checked and the calls are
    guarded, as for Take Off Everything.
  - **A new piece replaces whatever covers the same part of the body**, not only a piece from its own menu category: a
    dress or jumpsuit replaces the top and the pants, a hoodie or shirt the T-shirt, pants the shorts or skirt, a hat
    the helmet, and a bra or bikini top replaces the top so it shows. Layers stay (a jacket or vest over a top, a top
    over a bra, socks in shoes). Before, a dress, a shirt from Shirts or a bra went on under the top and pants that
    stayed worn, so only T-shirts and tops seemed to change.
  - A piece that isn't found on the character by its wardrobe category (Lucia's bike shorts were in another one) comes
    off another way, whether it was taken off or replaced: the clothes come off and the game dresses the character in
    the wardrobe without it. Hair, hair colour, makeup, tattoos and nails can't be taken off on screen (the game keeps
    them): taking one off is refused with that reason before the wardrobe changes; put another on instead.
  The same path serves Clothing, Hair & Body, Wearing Now, saved outfits, the original outfit and **Put Clothes Back**.
  If the game's dressing shows nothing, the change stays in the wardrobe and you're told why; nothing respawns (only
  Restore Story Outfit, and other game builds, still fall back to the respawn). A change for Lucia while she's not in
  the world is saved and worn when she next appears; with Stay Undressed on, changes are saved and the character stays
  undressed. A piece held twice in a wardrobe counts by the copy being worn. Three other ways were tried in game the
  same day and dropped: the script call `_0x445E49C55E96BD9E` (only fills a look inventory), the revive re-dress
  0x01CF4740 (only puts headphones back), and the respawn with the move before control (the game kept the character in
  the safe house). ViceHook.log: `wardrobe: took off in place [...]` and `wardrobe: dress NAME in place: N on, N off,
  clothing A -> B, changed, ok`. **Checked in game** (2026-12-07, Lucia): tops, hoodies and pants go on, pieces come off,
  nobody moves. Simulator: hat off, T-shirt swapped, hat back on, T-shirt off, a piece in an unexpected category off,
  coveralls replacing the pants and pants replacing the coveralls, a hairstyle refused, a dressing that shows nothing
  (told, no respawn),
  Jason out of the world; no respawn in any.
- **Wardrobe > Take Off Everything did nothing** ([issue #13](https://github.com/ACDevkit/Kerosene/issues/13), found and
  diagnosed by arcalone). Cause: it cleared the wardrobe's worn flags and then respawned the character, and the respawn
  dressed it from its outfit again: the clothes were back about a second later. It also sent the body item (Female /
  Male, which the catalog lists under "Other") for removal, and counted every request as removed before reading
  anything back. Fix (`src/metaped.cpp`, arcalone's approach rebuilt from the issue and checked against the 1.0.2.1
  executable): the clothes come off the live ped through the game's own MetaPed removal routine (0x027AB720, the one
  its own scripts use), on whoever you control: Jason, Lucia or a model you became in Peds.
  - What comes off: every clothing category the ped has (tops, jackets, pants, shoes, socks, gloves, armour...),
    underwear and swimwear, and every accessory (hats, glasses, masks, jewellery, bags, holsters...), each with its
    alt / proxy versions. What stays: the two body layers (`basetops`, `basebottoms`), head, hair, eyes, teeth, nails,
    and any category Kerosene doesn't know. The categories are the game's own: 211 of its 241 named from its
    settings data (`research/wardrobe/metaped_categories.txt`).
  - A model without both body layers (some wear their skin in their clothes) only loses its accessories, and says so.
  - Checked at 0.3, 1, 2.5 and 4 s: anything the game puts back is removed once more; the notification counts what's
    actually off ("Lucia: 6 pieces off"), and ViceHook.log lists each category.
  - **Stay Undressed** (new toggle, Wardrobe, EXP): the game dresses the character again when it rebuilds the look
    (walking into a safe house or another interior, a respawn, some cutscenes), so one Take Off Everything doesn't
    last. With this on, Kerosene looks at whoever you control twice a second and takes off whatever has come back, within
    half a second, without touching the wardrobe. Turning it on also takes everything off now. It switches itself off
    when you put something on, change outfit, press Put Clothes Back, or the game puts clothes back more than 100 times
    in a minute. Session only, never saved.
  - The wardrobe isn't changed, so **Put Clothes Back** (new, Wardrobe) dresses Jason or Lucia again in place from
    their wardrobe (see the wardrobe fix above); so do a wardrobe change, a mission or a cutscene. Build 1.0.2.1 only: the routines' bytes are checked first,
    every call is guarded, and a fault switches it off for the session. Lab `mped [strip]` lists the categories.
  The other wardrobe actions no longer touch the body item either: putting on an "Other" piece took the body off,
  Wearing Now listed it (and counted it), and changing into a saved outfit could take it off. The Clothing and Hair &
  Body pages also open faster (one pass over the 6,311-item catalog and an index of what's owned, instead of a scan of
  the wardrobe per item). Simulator: the categories sent for removal for Lucia (underwear included), a model without
  body layers, and nothing to remove.
- **The pad didn't open the menu for some players, mostly in full screen** (reported on larp, gamingwithhomie's
  1.2.0 among them). Cause: Kerosene got menu keys and pad buttons only through ViceHook's key handler, and ViceHook
  passes them on only while the window it took for the game's is in front. When that check fails (it can in full
  screen), the pad got nothing. Fix: Kerosene now also reads the pad itself every frame (ViceHook's getPadState,
  which includes the PlayStation pads larp reads through SDL 3, or XInput), only while the game is in front. RB +
  d-pad left opens the menu and the d-pad, A and B work it whichever route the buttons come by, and a press both
  routes see counts once (the menu never opens and shuts on one press). Checked in game on larp 1.2.4 (windowed and
  Alt+Enter full screen).
- **Menu invisible in full screen** (reported). Cause: ViceHook draws the menu in its own see-through window laid
  over the game, not into the game's picture; exclusive full screen hides such windows, and ViceHook shows it only
  while the window it took for the game's is in front. Borderless / windowed full screen works (checked on larp 1.2.4
  with Alt+Enter). The drawing is ViceHook's, so what Kerosene adds is a check: when the menu is open, the game is in
  front and ViceHook's window still isn't showing after 2 s, ViceHook.log gets one line saying which window was in
  front, whether it fills the screen and which window ViceHook drew over. For players: use borderless / windowed
  full screen (Alt+Enter on larp) and leave Windows' full-screen optimizations on for larp.exe.
- **PlayStation pads under larp**: larp reads them only when `SDL3.dll` is in its bin folder; larp's package doesn't
  include it. Now in the README and the install notes (without it: DS4Windows or Steam Input).
- **Teleports to nature places put you under the map** (Locations, mostly Nature & Landmarks). The old landing held you
  800 m up and asked the game for the ground every 50 ms. The game streams collision around where *you* are, and from
  800 m up the ground is out of its range: cities came in after 3-5 s of hovering, the hills, rivers and coast of the
  countryside never did, and after 5 s you were dropped at z 5 ("no ground found (water?), placed near sea level"),
  under every hill, and fell through the world in a loop. Every teleport now goes through one landing (`teleport.cpp`):
  - you (or your car) are frozen and held low over the spot, 40 m first, then other heights in turn, while the ground's
    collision streams in under you; usually about half a second instead of 3-5 s in the sky;
  - you're put on the highest solid surface there once its answer has settled (a hilltop's detail can still be loading),
    with no fall speed; a car is set down by its own model height;
  - rivers, canals, bays and the sea: you land on the water's surface, not on the bed;
  - if the ground never loads (a place off the map), you're put back where you started, never left falling;
  - for 2.5 s after landing you're watched: sinking through the ground (collision not solid yet) puts you back on top,
    held until it is, twice at most, then back to where you started.
  Teleport to Waypoint, bookmarks, Go to Coordinates and Undo Last Teleport use it too. Exact spots (bookmarks, fixed
  locations, coordinates with a height, Undo) go straight there, held until the collision has loaded.
- **A captured police car came back as the plain car** (reported). In GTA VI a police car isn't a model of its own:
  it's the plain model with one of the game's police presets applied, which moves it onto the police mod kit and fits
  the lightbar, sirens, push bar, police rims and livery (a stolen police Lowline: kit 0x5542604E, the plain one
  0xA547B790; checked in game). Add Current Vehicle to List saved only the model. Now it also saves the car's presets
  and parts, under a name you type ("Police Lowline"); spawned again, the preset that gives those parts is applied.
  Captured vehicles go to their own `vehicles_captured.txt`, so an update's `vehicles.txt` can replace the old one
  (`test_build.cmd` moves Captured lines out of an old `vehicles.txt` first).
- A second teleport pressed while one is running is refused ("Still teleporting") instead of queued behind it.

Added
- **Wardrobe: pieces change where you stand** (see Fixed): Clothing, Hair & Body, Wearing Now, Outfits and Put Clothes
  Back no longer respawn the character. A new piece replaces whatever covers the same part of the body.
- **Wardrobe > Stay Undressed** (EXP): keeps the character undressed when the game dresses them again (a safe house, an
  interior, a respawn); session only, off as soon as you dress. **Wardrobe > Put Clothes Back**: Jason or Lucia dressed
  again in place from the wardrobe after Take Off Everything.
- **Vehicle Spawner > No Trackers** (on by default) and **Vehicle Options > Remove Tracker** (see Fixed).
- Lab `mped [strip]`: the MetaPed component categories of the ped you control, by name, and what Take Off Everything
  does on it.
- **install.bat in both zips: one-click install and update.** Extract the zip and double-click it. It finds the right
  folder by itself: `%LOCALAPPDATA%\victory\mods` (VIctory, foxhound, Ocean Drive) and/or `%LOCALAPPDATA%\darner\mods`
  (asks which when both are there); for larp, GIMZZY's build and larp-amd, the folder with `bin\larp.exe`: the one the zip
  was extracted into, the running larp, the one used last time, or a search of Desktop, Downloads, Documents and the top
  three folder levels of each drive (asks when it finds more than one, or lets you drag the folder in). Then it:
  - leaves exactly one Kerosene and one ViceHook: any other `.asi` with Kerosene's code in it (an older Kerosene.asi
    kept under another name, `ViceVI.asi`, a repackaged copy), any other `.dll` with ViceHook's, a `mods\mods` copy,
    and Kerosene files dropped where larp never loads them (`bin\`, larp's folder) are moved out;
  - saves everything it replaces or moves in `Kerosene-backup\<date>` next to the mods folder (the last 3 are kept),
    and keeps your settings, bookmarks and outfits;
  - asks before replacing a `bin\xinput1_4.dll` that isn't ViceHook's loader (another mod's);
  - won't run while the game does, checks every copied file against the zip, and needs no admin rights or internet.
  It's a plain batch file you can read in Notepad, and the manual steps in INSTALL.txt still work.
- **Police & Service versions** (Vehicle Spawner): 22 versions, read from the game files. Police: APC, Bison 1800, Blast,
  Brigade, Buffalo, Buffalo Classic, Buzzard (helicopter), Coquette, Gauntlet, Granger, Landstalker, Lowline,
  Lurepredator (boat), Montagne, Riot, Stanier, Stockade and Tempesta; Coast Guard Granger 3600LX; Military Patriot;
  Taxi Minivan and Stanier. Each is the model with one of its own police (taxi...) presets applied; spawn it again
  for the next one (they differ by department and livery: a police Lowline has six). Each preset's part list is read
  exactly from the model's vehicleinfo (the preset's range in the file's part pool), and a version is listed only when
  its parts are police parts (siren roof bar, police rims, cargo partition, the police-only parts every checked police
  preset shares) or taxi parts. Tested in game row by row: the first pass guessed which parts belonged to which
  preset and gave plain cars for half the rows; those rows are fixed, and the Aleutian, Bison 900, Burrito, Sovereign
  107, Scorcher, Verus, Vivanite, Allander and Shifter rows are gone (the game files have no police, taxi or news
  preset for them: the Shifter's "news" look was a plain zoo-branded van).
- **Wrapped Coquette and Tempesta** (Super): **Coquette (Wrapped)** and **Tempesta (Wrapped)**, the two wrapped looks the first Police Coquette and Police
  Tempesta rows gave, kept as their own rows.
- **Weather: every weather type of the game** (Time & Weather): the main list has the 33 weathers you see in the
  world (High Pressure, Clear, Sunny, Scattered Clouds through Haze, Mist, Fog and Sea Fog, Drizzle, Showers, Rain and
  Heavy Rain, Thunder, Thunderstorm, Tropical Storm, Hurricane, Sandstorm), and **More Weather Types** has the
  rest: classic, winter, spring, summer, autumn and mission weathers (all 165 the game can set, read from its
  weather.xml; Hail is left out: the game maps it to a weather it never loads).
  New: **Wind** (Calm to Gale), **Lightning Strike** and **Current Weather** (what the game shows now).
- **Snow and Snow Day** (Time & Weather, EXP): Flurries to Blizzard, and **Snow Day**. GTA VI has no falling snow of its own: every
  falling drop comes from the weather's rain module, and the only other look those drops have is hail. So Snow is the
  game's hail effect (white flakes falling) on a drizzle, rain or heavy-rain sky, plus the game's snow level, which no
  weather or native sets (Kerosene writes it, only on 1.0.2.1 and after checking the game code that reads it): snow on
  cars and specks on the grass. Thick snow on the roads isn't in this build's data. Off goes back to the weather
  before. Experimental: we'll keep working on it.
- **Vehicle Options > Next / Previous Preset**: the game's presets for the car you're in, in turn: paint and trim on a
  plain car (a Lowline has 4), department and livery on a police car.

Changed
- **Weather applies at once and stays** (reported: it didn't really change). Kerosene asked the game to jump to the
  weather's place in its current weather cycle, the way ViceMenu does; most weathers aren't in that cycle, so the game
  ignored them, and the rest drifted off again as the cycle went on. Now the weather is forced the game's own
  persistent way: clouds, light, rain and wind switch the moment you pick it, and the weather cycle waits until you
  pick Back to Normal Weather. **Keep This Weather** also stops the game's weather updates and puts your weather back
  within half a second if a mission or script changes it. Back to Normal Weather now really hands the weather back
  (before, a weather outside the game's cycle could stay), along with rain, wind and snow.
- **Rain** (EXP) uses the game's own rain modules (None, Drizzle, Light Rain, Rain, Heavy Rain) on top of any weather.
  The old Rain list set a value nothing in GTA VI draws from (tested: full rain drew nothing), and its Off kept that
  value at zero until the game restarted. Rain and Snow take turns: one replaces the other. Under larp the drops
  themselves don't draw yet, even in the game's own Heavy Rain (a rendering gap in the PC layer, not the weather):
  the sky, wind, thunder and rain sound do.
- **Vehicle Spawner: the game's own categories.** All 327 vehicle models of GTA VI (every model the game defines:
  checked against the game files, none missing) are now sorted the way the game sorts them, by the archive each one's
  body sits in. The 94 that were under "Unreleased & Uncategorised" are in their real categories (Super, Coupes &
  Sedans, Boats, Planes...), and the guesses are gone.
- **Go to Coordinates** takes just `X Y` too: you land on the ground there (`X Y Z` is still that exact spot).

Developers
- `release\install.bat` is the installer (one file for both zips: it sees `bin\xinput1_4.dll` beside it in the larp
  zip); `release.bat` puts it in both and writes the version into it. Options for scripts: `victory`, `darner`, `both`
  or a larp folder, `/y` (no questions) and `/nopause`. `tests\installer\run-tests.cmd` runs it against fake emulator
  and larp folders in `%TEMP%` (fresh installs, updates with second copies, both emulators, larp found by searching,
  the zip extracted into larp or into the mods folder, another mod's xinput1_4.dll, paths with spaces, brackets, `&`
  and `!`, backups pruned) and writes `last-run.log`.
- `research/vehicles`: `extract_vehicle_data.cmd` and `extract_vehicle_metadata.cmd` read the vehicle definitions
  out of your game files (vicerpf, read only); NOTES.md has the presets, kits and how police versions were found.
  `src/vehpresets.cpp`: the preset natives (letilav0/VISE's reading of 1.0.2.1; the list, apply and parts natives
  checked in game). Lab: `vpresets [T]`, `vpreset HASH [T]`, `vitems [T]` and `vcreate myveh`. Dead ends, recorded so
  nobody repeats them: the creation block's +0x08 with a kit hash never finishes creating (the task is left pending),
  its +0x1C picks nothing, SET_VEHICLE_MOD_KIT on a made car is ignored, and parts outside the car's kit don't fit.
  `vehicleinfo.zmt`: a preset's parts are the qwords at +0x20 / +0x30 of its 0x90-byte entry, `(offset << 20) | n`,
  byte offsets into the part-hash pool (the pointer stored after the file's `0x4A` table entry); the span is exactly
  the preset's part count. `research/vehicles/classify_presets.py` lists every model's presets by kit and kind.
- `research/weather`: NOTES.md (how SET_WEATHER_TYPE's arguments work, read from the game's handler; rain and wind
  overrides), `extract_weather.cmd` (weather.xml and the weather timecycles from your game files) and
  `make_weather_types.py` (writes `src/weather_types.inc`). `src/weather.cpp` replaces the weather code in world.cpp.
  Lab: `weather NAME`, `wstate [TAG]`, `wnormal`, `wsnow LEVEL`, `wlevel X`, `wrain X`, `wdump`, `tcmod NAME [SECONDS]`,
  `tcclear`, `date D M Y`; the weather and snow test files in research/weather.
- `lab.run`: `tpg X Y [Z]` (the menu's landing), `loc ID|NAME` (a Locations teleport) and `tpcheck [CATEGORY] [FIRST]
  [COUNT]`, which teleports to every place of a category (`tpcheck nature`: the 140 Nature & Landmarks places), stands
  1.5 s at each and logs `tpcheck:` lines (landed / water / no ground / sank, time) and a summary in ViceHook.log.
- `tests/sim`: `KEROSENE_SIM_TP=1` runs the teleports against simulated terrain (hills to 212 m, a river, the sea, a
  place off the map) and pessimistic collision streaming (only around the player, only near the ground's height): every
  one of the 1,416 places lands and holds. The main run's bookmark and waypoint checks run again (the bookmark row
  moved in 0.8.0).

## 0.9.1-alpha (2026-12-06)

Fixed
- **Everything happened twice: two cars per spawn, a doubled start-up, every notification twice** (issues #8 and #9,
  reported under larp). ViceHook.log showed two complete copies of Kerosene's code in the game, each acting on the
  same key: the start-up twice in one frame, and two spawns interleaving, each searching for the game's TLS slot
  (one copy does that once). Two copies of the plugin can get in through a second `.asi` built from Kerosene (renamed
  or repackaged), ViceHook loaded twice, or a copy left behind by a hot reload. Now only one copy of Kerosene runs a
  game: copies elect one through shared memory named after the game's process, any other 0.9.1+ copy waits and does
  nothing, and a copy older than 0.9.1 (or a build made from one) in the mods folder has its scripts stopped, with a
  notification naming its file so you can remove it. ViceHook loaded twice is reported the same way. Each of
  Kerosene's two scripts also runs only once per copy, even if the host starts it twice.
  Menu Settings > Diagnostics > **One Copy Check** shows the state.
- **Spawned cars exploding, jumping, sinking or vanishing** (#8): with you sitting in your last car, the next one was
  made 5 m ahead of *you*, only ~2.5 m from that car's front, so the two overlapped and blew up. (An early 0.9.1 test
  build made the new car in the old one's place; getting you out took the game more than a frame, so the old car was
  still there and the new one was pushed up and through the ground.) Now every spot is found right before the
  vehicle is made, clear of the footprints (the game's model dimensions) of everything there at that moment, your own
  car and traffic included; nothing is made where it would overlap, and nothing is made on ground above you (a slope,
  a roof over a tunnel). Its height comes from the model's own size and the ground there. A vehicle that still sinks
  through the ground in its first second is put back.
- **Despawn Previous is a hard limit** (on by default): one spawned vehicle at a time. Spawned vehicles you aren't in
  are deleted *before* the next one is made. The one you're in is never deleted from under you: it's held still (so it
  can't roll into the new one), the new one appears just ahead of it, you're moved in with your speed kept, and the
  old one is deleted that same moment. Clicking a second car while the first is still coming makes one car.
- **Bodyguards shooting you** (#10). Five ways it happened, all closed:
  - *Police models can't be bodyguards.* Tested in game: a SWAT guard won't fight police (the game drops the order,
    and it wanders with its gun out), and when police come for you it goes after you, whatever group, law flags or
    combat profile it's given. Police status comes with the model in this game, as in GTA V and RDR2. So Kerosene no
    longer hires or recruits a police model: the **SWAT (Armored)** and **SWAT (Light)** presets are gone, and a ped
    the game makes as police (or a cop you try to recruit) is turned away with a notification. Every guard also has
    its law flags cleared and its home group set to yours, so the game can't move it back to COP or SECURITY, and the
    arrest and execute combat settings are off (research/bodyguards/POLICE.md).
  - *Hitting a guard set the squad on you.* A punch, a stray shot or your car counted as an attack, and the guard and
    every guard beside it fought back. Nothing on your side can hurt a guard now (you included), so there's nothing
    to answer, and squad crossfire no longer hurts guards either.
  - *Two copies of Kerosene* (above) meant two squads, each a stranger to the other: once anyone fired, they shot it
    out around you. Beyond the one-copy fix, nobody in your ped group is ever a foe now, and nobody in your
    relationship group (your story partner, say) becomes one for shooting at someone else.
  - *Standing in their line of fire.* Guards stand still to shoot, from slots behind you, so with an attacker in front
    of you they fired through you. They now hold fire while a friend is in the way (the game's swept-sphere friendly
    check), and a guard with you within 0.9 m of its shot, or that just hit you, steps 2.2 m aside and fights on.
  - *A recruited attacker* stayed on the squad's foe list (forever after an Attack order), so the squad kept shooting
    your new guard. Recruiting someone now takes them off the list.
  If the game still turns a guard on you (it's after you and firing, or firing your way with no foe in front of it,
  or fighting or hurting you), it's taken off you within half a second: its fight dropped, it forgets you and who
  hurt it. One that turns 3 times in 30 s is sent away ("... kept turning on you: sent away").
- **The menu key toggled larp's first-person view** (#5). Under larp Kerosene's automatic menu key was F7, which larp
  4.3 and later (larp-amd included) also uses for its own first-person view: every press opened the menu and switched
  the camera, larp saved the view so the next launch started in first person, and Kerosene's First Person couldn't
  turn it back off while larp held it. larp's keys were read from its source: F6 lets the mouse go (mouse and
  keyboard mode), F7 first person, F9 its panel, F10 its settings (GIMZZY's build also F2). The automatic keys under
  larp are now **F5** menu, F8 clean recording, **F4** Ghost Observer, F11 noclip and **F12** First Person, and larp's
  keys can't be picked as hotkeys any more (the 0.8.1 notes said F9 / F10 couldn't, but they could, with a warning).
  A saved hotkey that is one of larp's goes back to automatic once, with a notification naming the new key; an
  automatic key that you gave to another hotkey moves to a free one, so two hotkeys never share a key. Stuck in first
  person from before: press F7 once, or switch it off in larp's F10 menu (`release/INSTALL-larp.txt`).
- **Duplicate log lines**: the start-up wrote two lines (`loaded` and `ready`), First Person wrote its warnings twice,
  and a custom theme logged `theme: ... applied` every time the menu opened. One line each now.

Added
- **Vehicle Spawner > Placement**: *Beside You* (the nearest clear spot ahead of you, then beside and behind you, side by
  side like a car park, all facing your way) or *On the Road* (EXP: lined up nose to tail on the nearest road, facing
  the traffic, from the game's own road nodes; falls back to Beside You).
- **Vehicle Spawner > Spawn Limit** (Despawn Previous off; 20 by default): spawning one more removes the oldest, never
  the one you're in. **Delete All Spawned** removes every vehicle the spawner made.
- Lab command `vplace [MODEL]`: the model's size, the nearest road node and the spot a spawn would take, without
  making anything (to check GET_MODEL_DIMENSIONS and GET_CLOSEST_VEHICLE_NODE_WITH_HEADING in game).

Developer notes
- New `src/instance.cpp` (the one-copy election). `jobs::post` returns false when the queue is full; `util::toast`
  shows a notification without a log line (for events that already have their own line).
- The simulator now starts the plugin twice at boot, and checks one start-up, the hard limit (the car you sat in
  held still, then removed), two quick clicks, a vehicle that sinks being put back, seven vehicles kept without any
  overlap, and, over the whole run, that no log line or notification appears twice in one frame.
- Bodyguards: lab `bg trace on` logs each guard's fight every 2 s (`bg fight:` our target, the game's target from
  `GET_CURRENT_TARGET_FOR_PED`, firing, in that fight, can see it); each hire logs the ped's group before and after.
  New engine calls `ped::currentTarget`, `ped::forgetTarget` (`_REMOVE_TARGET`), `ped::facing`, `ped::canSee`,
  `ped::homeSide`. Bodyguards: new engine calls `ped::stripLaw` (`_SET_PED_LAW_BEHAVIOUR`, guide name in VI; RDR2 documents its int as
  the CLawBehavior flag bits), `ped::setHomeSide` (`SET_PED_RELATIONSHIP_GROUP_DEFAULT_HASH`) and
  `entity::shieldFrom` (`SET_ENTITY_CAN_BE_DAMAGED_BY_RELATIONSHIP_GROUP`), applied by `makeOurs` on hire, recruit,
  reload, every 2 s and on every turn. Three combat settings added from the game's own enum (`CanArrest` 13, `CanExecuteTarget` 22,
  `UseSweptSphereFriendlyBlockingDetection` 113; tools/re/combat). A guard turning on you is logged as
  `bodyguards: NAME turned on you (fighting you, hurt you, target, side, yours): put back on your side`, and `bg state`
  shows each guard's turns and step-asides. The simulator now fakes combat, damage and relationship groups and checks
  issue #10: law flags cleared and home group set on hire, put right again after the game resets them, a hit on a guard answered by nobody, a turned guard taken off you, one odd reading ignored, a repeat turner sent away, your partner never a
  foe, a guard with you in its line stepping aside, a stray round not counted as turning.
- The simulator can run as larp (`KEROSENE_SIM_LAYER=larp`, or `larp-migrate` with an old `settings.ini`): the
  start line names F5 (or F4 when F5 is your First Person), F7 doesn't open the menu, and a saved F7 is moved off.
- Each spawn logs where it was made, whether the ground there was found, what was removed and whether you got in:
  `spawn "NAME": made at (x, y, z) heading h, ground found at z, N earlier removed, you're in it`.

## 0.9.0-alpha (2026-12-06)

Added
- **First Person** (Player, F5): the game's own built-in first-person view, optionally in vehicles. A fifth hotkey.
- **Add Cash / Set Cash** (up to the game's $20,000 wallet limit) and **Add BuckMe** (bank, up to $999,999,999), EXP.
  The game's own cash display catches up after your next purchase; you need at least $1 in your wallet.
- **Game Minimap Blips** (Visuals > Radar, EXP): the peds and vehicles around you as the game's own blips, nine kinds
  (people, police, hostile, bodyguards, dead, vehicles, police / hostile vehicles, wrecks), each with its own look.
- **Loadouts** (Weapons): presets, your own saved loadouts and a builder for the 2 long guns, 2 handguns, melee and
  throwable you carry, swapped without dropping anything.
- **Verified support for larp-amd and Ocean Drive**, with the existing downloads: larp-amd takes the larp zip, Ocean
  Drive the VIctory zip (it loads mods from `%LOCALAPPDATA%\victory\mods`). Under Ocean Drive, PlayStation pads need
  DS4Windows or Steam Input.

Fixed
- **Clear Area works** (World): it did nothing before. It now removes the peds and vehicles around you itself (also
  what you spawned), keeping you, your bodyguards, your passengers and your current and last vehicle. New: **Clear
  What**, **Keep Area Clear**, and **Spare Story Missions** (EXP) so it can't break a mission.
- **World**: Freeze and Riot reach the whole radius and leave your bodyguards alone; Turn Everything Off also resets
  densities, Peds Flee, No Random Police and Gravity. Those four are now marked EXP (not yet checked in game).
- **Weapons**: no more melee weapons thrown out in a loop, and picking a weapon no longer drops the one it replaces.

Changed
- A smoother menu: far fewer full-screen repaints (steady snow, no pulsing glow, lighter gradients).
  **Menu Settings > Snow** turns the snow off.
- `LICENSE` names ACDevkit and the Kerosene contributors; the README credits every third-party source.

Removed
- **Give All Weapons** and **Give All <category>** (replaced by Loadouts), and the Christmas lights around the menu
  (the Christmas theme keeps its banner, snow and candy cane).

Known limits
- Set BuckMe is greyed out (the bank screens showed double); vehicle paint and parts stay N/A.
- Clear Area's Spare Story Missions check and the game's own `CLEAR_AREA` flags aren't confirmed in game yet.

How each feature works, with the research behind it: `research\*\NOTES.md`.

## 0.8.1-alpha (2026-12-05)

Added
- **Runs under larp (listed as CNF on leaderboards).** larp is another Windows layer for the Xbox Series files. It
  maps the game the same way VIctory does (as `larp-image-*`), but it has no mods folder, so it gets its own
  download: **`Kerosene-0.8.1-alpha-larp.zip`**, the same build laid out like larp's folder, with a small loader,
  `bin\xinput1_4.dll`. `larp.exe` loads that DLL at start, and Windows takes the copy in larp's `bin` folder first;
  it passes every controller call on to Windows' own `xinput1_4.dll` unchanged and loads `ViceHook.dll` from
  `mods` in larp's folder. Install: copy the zip's `bin` and `mods` folders into larp's folder (its `INSTALL.txt`).
  The other download is now named for who it's for, `Kerosene-0.8.1-alpha-victory-darner.zip` (VIctory, foxhound,
  darner; contents as before). Tested in game: the menu,
  controller, noclip, Ghost Observer, the freecam, spawning and driving work.
- **Also works on GIMZZY's larp build** (a fork of larp with its own fixes, mouse-and-keyboard play and a `play.cmd`
  menu), with the same larp zip and nothing changed: it still runs `bin\larp.exe`, imports `xinput1_4.dll` and maps
  the game as `larp-image-*`. Tested after release: menu, controller and keyboard. Copy only the zip's `bin` and
  `mods`; another larp's `bin` copied over it replaces GIMZZY's own `larp.exe` and scripts.
- **Automatic hotkeys for larp.** Kerosene knows larp by its program's name. larp uses F9 (its performance panel)
  and F10 (its settings menu), so there the automatic keys are F7 menu, F8 clean recording, **F6** Ghost Observer and
  F11 noclip, and F9 / F10 can't be picked as hotkeys. Menu Settings > Hotkeys > Emulator says "larp (CNF)".

Fixed
- **PlayStation and other pads that the game sees but XInput doesn't now work in the menu, noclip and the
  freecam.** Under larp a DualSense drove the game but not Kerosene: larp reads controllers through SDL 3, and
  ViceHook and Kerosene only read XInput. ViceHook now also reads the layer's SDL 3 gamepads, merges them with any
  XInput pads (cross is A, circle B), keeps the d-pad, A and B from the game while the menu is open, and gives
  plugins the merged pad (`getPadState`). Noclip and the freecam read sticks and triggers through it, falling back
  to XInput under an older ViceHook, and now read all four XInput slots instead of only the first connected one.
  Under VIctory and darner nothing changes for Xbox pads, DS4Windows or Steam Input.

Changed
- **ViceHook.dll in the zip is built from the `larp-support` branch** of
  [ACDevkit/vicehook](https://github.com/ACDevkit/vicehook/tree/larp-support): upstream 0.3.2 (which merged the
  darner support and finds the game by its PDB name), plus larp support, the SDL 3 pads and two precautions: its
  overlay now draws in software instead of on the GPU (a hardware target read every repaint back from the GPU, 33 MB
  a frame at 4K while a menu or the ESP is drawn), and it forgets SDL's gamepads once SDL shuts down on exit. It
  reports 0.3.2 (the version is the upstream author's to set). Same exports as before plus `getPadState`, so older
  plugins load unchanged.
- **`release.bat` makes both zips** from one build, each with its own install guide (`release\INSTALL.txt`,
  `release\INSTALL-larp.txt`). No `.sha256` files any more: it prints each zip's SHA-256, and GitHub lists it beside
  every release file.
- **Known larp issue (not Kerosene):** larp can stop with "GPU device removed" (exit 0x887A0005) after a while.
  Its log shows its own GPU work failing, with nothing from ViceHook or Kerosene at that moment. The fix is the
  NVIDIA driver setting 0x001abc0f (GIMZZY's `play.cmd` offers to set it; for plain larp, the CNF announcement has the
  NVIDIA Profile Inspector steps); if larp's F9 panel shows video memory full, lower `stream_budget` in its
  `options.ini`. Details in `research\larp\NOTES.md`.

## 0.8.0-alpha (2026-12-05)

Added
- **Visuals: ESP, waypoint marker, crosshair, radar and info panel.** Main menu > Visuals. You choose what is drawn,
  never everything at once:
  - **Ped ESP:** pick the types (police & law, gangs, civilians & workers, animals, story characters, other peds,
    your bodyguards), only hostile, include dead, include peds in vehicles, a max distance (10-500 m) and a max count
    (the nearest 1-64). Per element: full or corner box, type and distance on one label, model name, health bar,
    dotted tracer, head dot. Hostile peds (fighting you) switch to their own colour, and off-screen ones show as a
    marker at the screen edge pointing toward them. Any ped the game says isn't human counts as an animal, so
    pigeons and other birds missing from `peds.txt` follow the Animals switch.
  - **Finding what's around you:** the game keeps only about 16 peds in your own nearby list, so the scan spreads
    through the nearby lists of the live, human peds it finds (6 a scan, in turn), keeping everything that still
    exists and is in range. The count and distance settings are what limit the ESP, up to what the game has loaded
    (a few hundred metres). Visuals wait until you've been in control for 10 seconds after loading, respawning or
    switching character before they scan or draw.
  - **Vehicle ESP:** cars, bikes, aircraft, boats, emergency, trailers & trains, each on or off; max distance and
    count; box (sized by the kind of vehicle and turned with it), name, distance, health bar, tracer.
  - **Waypoint Marker:** your map waypoint in the world with its distance, and an edge marker when it's off screen.
  - **Crosshair:** dot, cross, cross + dot, T-shape or square; size, thickness, gap, outline, colour; Only When
    Aiming (EXP).
  - **Radar:** a square radar in any corner, three sizes, 50-400 m range, turning with the camera or north up,
    showing peds and vehicles (with the ESP filters and colours) and the waypoint.
  - **Info Panel:** coordinates, heading with compass, speed (mph or km/h), game time, FPS, wanted level (EXP),
    nearby counts; stacks with the radar when they share a corner.
  - **Colours & Style:** a colour per ped type, hostile, vehicles, waypoint, crosshair and radar (theme accent plus
    ten colours); text size, line thickness, opacity, outlines, fade with distance, tracer origin.
  - **Recording & Capture:** **Hide From Capture (EXP)** asks Windows to leave ViceHook's overlay window out of
    screen capture: you see the menu and visuals, while display capture, screen recordings, screenshots and screen
    sharing don't (Windows 10 2004 or later; the row shows Hidden / Refused / Waiting). OBS Game Capture never
    records Kerosene anyway, since ViceHook draws in its own window on top of the game. Visuals hide in Clean
    Recording Mode like everything else, unless Show In Clean Mode is on.
  Every setting is kept in `settings.ini` (`vis_*`). Turn Everything Off and Unload switch the visuals and Hide From
  Capture off. Built on the engine layer (`src/visuals.cpp`, the third feature on it) from calls already proven in
  game (screen projection, the nearby ped and vehicle scan, health, combat state, the waypoint and the rendered
  camera). The engine gained `world::nearbyVehicles`, `world::pedsNear`, `world::vehiclesNear`,
  `world::waypoint`, `world::clock`, `world::playerAiming`,
  `entity::maxHealth`, `ped::isHuman` and a `screen` part (`project`, `cameraPosition`, `cameraYaw`).
- **Speedometer.** Vehicle Options > Speedometer: your vehicle's speed on screen while you drive, in mph, km/h or
  m/s, bottom right, bottom centre or top right, with the peak speed in the current vehicle (Reset Peak Speed starts
  it again, for testing top speed changes). It shows the game's own speed, lightly smoothed. Speed Check sets it
  beside the speed measured from how far the vehicle moved, and ViceHook.log gets one averaged comparison per vehicle
  ("speedometer check"). If the game's speed ever reads 0 while you're moving, it switches to the measured speed.
  Hidden in clean recording mode. Built on the engine layer (`src/speedometer.cpp`), the second feature after
  Bodyguards.
- **Noclip.** Player > Noclip (hotkey F11, changeable in Menu Settings > Hotkeys): fly through walls, ground and
  everything else, FiveM-style. Unlike the freecam it really moves you: the camera follows as normal, you turn
  see-through, and switching it off releases you right where you are. In a vehicle the vehicle comes with you and
  turns see-through too. WASD moves where the camera looks, Space/E up, Ctrl/Q down, Shift fast, Alt slow; pad left
  stick and triggers. Noclip Speed and Noclip Transparency are remembered in `settings.ini`. You stay invincible until
  you land after switching it off, so a high exit can't kill you. Teleports and bookmarks work while flying. Turning
  the freecam or Ghost Observer on switches noclip off, and a hot reload during noclip gives back collision and
  movement (`src/noclip.cpp`).
- **Locations: teleport to 1,414 named places.** Main menu > Locations (also on Teleport & Bookmarks): search by
  name, street or area; Nearest to You (the 40 closest, with distances); Recent; By Region (Vice City and Vice Beach
  by district, every town, the counties, the keys and islands); By Category (hotels, food & drink, shops, gas
  stations, transport, emergency & government, entertainment, nature & landmarks, homes, industrial, services);
  and Interiors (192 buildings with an interior). You're dropped onto the ground once it has loaded, like the
  waypoint teleport, and Undo Last Teleport takes you back. Positions come from the GTA VI Landmarks Data
  (CC BY 4.0, gtadb.org and contributors) and are community-placed, so they're approximate: if you land off, go to
  the right spot and use **Fix Last Location**. That saves the exact spot with its height (`locations_fixes.txt`)
  and recalibrates every other place (one fix shifts the whole map, two or more far apart also correct scale and
  rotation). Places the mappers mark as unconfirmed, closed or demolished say so. `locations.txt` is plain text:
  add your own places in the same format. 36 names from the list have no map position yet and aren't included.
- **Custom themes, the start of Kerosene's UGC.** Drop a `.ini` file in `Kerosene\themes` and it shows up in Menu
  Settings > Accent Color under the built-in themes; it's found as soon as you open the menu (or Reload Themes). One
  file controls every colour of the menu (banner, bars, panel, rows, text, toggles, badges, selection), its sizes
  (banner, bars, rows, text, rows visible), PNG images (logo, banner, background, selected row, description,
  footer), a frame and glow around the whole menu, and on/off switches (snow, lights, candy cane, stripes, site and
  version text, page-title images). Start from a built-in theme with `base =`, set only what you want to change.
  Saving the file applies it in game within a second. Custom themes are remembered by file name. `themes\README.txt`
  lists every key; `themes\midnight_gold.ini` is a working example.
- **Cash display (read only, EXP).** Player > Cash shows your story character's wallet, the cash on the HUD, read
  from the game's inventory twice a second ("n/a" while it can't be read). Read only: nothing a plugin can call
  writes the wallet (see Unlimited cash below). Needs Experimental Options on.
- **A Noclip hotkey.** Menu Settings > Hotkeys now lists four hotkeys (Menu, Clean Recording Mode, Ghost Observer, Noclip). The new one
  defaults to F11 under both VIctory and darner (`noclip_key` in `settings.ini`); Turn Everything Off and Unload
  also switch noclip off. Reload Themes sits under Accent Color.
- Lab (developers only): `native ID veh` pushes your vehicle as the first argument, like `me` does for your ped.
- Lab (developers only), for the cash research: `tree ITEM [SLOT] [OUT]` writes to a named file, `wallet` reads the
  story wallet (its GUID and balance, the same reader as Player > Cash), and `money [N]` reads or sets the ped's
  carried-cash field. `tools\re\invdiff.py` compares two `tree` snapshots (what was added, removed or changed).
- Lab (developers only), for the map research: `fow HASH [R] [STEP]` sends fog reveals over a square around you on
  one fog map, `fowreset HASH` resets that map (see Reveal Map below).

Removed
- **The lab's memory-scan commands are gone.** `walletfind`, `walletfind2`, `walletset`, `walletset2` and `statscan`
  froze or crashed the game every time. Their code is kept, not built, in `research\cash\lab_memscan_archive.cpp.txt`
  so the approach and offsets aren't lost.

Fixed
- **Black screen and crashes on load with visuals on.** `GET_CLOSEST_VEHICLE` faults (0xC0000005) while the world
  is still loading, and the game stayed on a black screen after the loading screen. The nearby ped and vehicle scans
  fell back to the `GET_CLOSEST_*` calls whenever the game's own list was empty (as it is during loading), and the
  first visuals build also probed with them. Now nothing calls them unless the game's list can't be read at all
  (this also covers World's Freeze Traffic and the NPC Inspector), and visuals wait 10 seconds after loading.
- **The simulator builds again** (`tests/sim/run_sim.sh`): the Pricedown title loader opened its file with an
  MSVC-only wide-path stream (now `util::readLines`, same behaviour in game), and the shim was missing `MoveFileW`.
  13 of its 82 checks fail (bookmarks, waypoint, Mission, Menu Settings navigation); they fail the same way without
  this release's new rows and are still to be looked at.
- **Noclip now moves from the menu toggle too.** Movement was only read while the menu was closed, so switching noclip
  on in Player and then flying with the menu still open did nothing; the F11 hotkey worked. Input is now read
  whenever you aren't typing into a text box. Movement itself now goes through the game's normal set-position call,
  which is what lets you actually move (the earlier no-offset call left you stuck, just see-through).

Changed
- **ViceHook.dll in the zip is the current `darner-support` build** (commit `d5786dc` of
  [ACDevkit/vicehook](https://github.com/ACDevkit/vicehook), the branch behind upstream pull request #3). After the
  upstream review it keeps programs with more than 64 imports when it looks for the game's TLS slot, and it reports
  version 0.3.0 again (the 0.3.1 bump was dropped), so the docs and the website say 0.3.0 now. Same 22 exports;
  nothing in Kerosene changes.
- **Top Speed Boost and Max Performance are confirmed in game** and no longer experimental: the EXP badge is gone,
  and turning Experimental Options off no longer stops Top Speed Boost being applied when you get into a vehicle.
  Checked with the new speedometer's peak speed.
- **Custom paint, liveries and part upgrades stay N/A, now with the reason.** Traced and tested in game
  (the mod shop under VIctory and darner): the game has no GTA V-style colour setter. Paint and parts are
  item-database items that the shop's own script fits, and a slot / fit / remove call from a plugin runs without a
  fault but does nothing outside the shop; the paint call takes a data block whose contents aren't known. Wardrobe
  clothing has the same limit (the game applies it through the closet / shop sequence). The Vehicle Options rows
  say this. They're blocked until the shop's script can be driven or those natives get names and signatures.
- **Unlimited cash stays N/A, with what was found.** The balance is easy to read and impossible to set from a plugin.
  The story wallet is inventory item `7C407083` (slot `F8248DC6`) in the active character's tree; its quantity is
  the cash (2,959 on screen = 2,959 in the item), and `INVENTORY_GET_INVENTORY_ITEM` reads it. The ped's own money
  field (`SET_PED_MONEY`) is a separate 16-bit carried-cash value that never reaches the wallet (999999 reads back
  as 16959). Shop purchases debit the wallet and add the item through the game's own transaction natives
  (opaque handles and data blocks), not through any named inventory write, so there is no call to copy. The stat
  natives (`STAT_ID_*`) don't take a plain name hash: the probe faulted and froze the game, so `statscan` was removed.
  Searching the game's memory for the record found only the probe's own stack copy, and the wider search froze
  and then crashed the game, so that route is dropped. A register-robbery trace found the loot amounts (the game passes 450, 300, 110 and 15 to one native, which add up to the
  875 you were paid), but replaying those calls from a plugin paid nothing extra, and a second trace found no call that
  carries the payout.
  Details in `research\cash\NOTES.md`. The read-only balance is in this build (Player > Cash).
- **Reveal Map is N/A, with what was tried.** World > Reveal Map says why. In GTA VI the fog-of-war reveal native
  (`SET_MINIMAP_FOW_REVEAL_COORDINATE`) takes a fog-map hash as well as the point, and none tried (0, `world`,
  `leonida`, `MAP_WORLD`, in several fogged places) cleared any of the pause map's fog. A 30-second count of every
  native the game's scripts call in free roam found no fog native at all, so the game clears the fog itself and its
  scripts can't tell us the hash. Details and next steps in `research\map\NOTES.md`.
- **Ped relationships and wanted tuning were looked at and aren't in 0.8.** Their natives are in the table but none
  is verified in GTA VI, and the same free-roam count showed the game's scripts never call them, while they call the
  law-incident natives (`IS_LAW_INCIDENT_ACTIVE`, `IS_INCIDENT_VALID`, `_GET_CRIME_DISPATCH_TYPE_FOR_PLAYER`) dozens
  of times a second. Nothing was built; the first tests to run are in `research\relationships\NOTES.md`.

## 0.7.0-alpha (2026-12-04)

The first public alpha. Plays exactly like 0.6.8, which was checked in game under VIctory and darner.

Added
- **One zip to install.** `Kerosene-0.7.0-alpha.zip` from GitHub Releases: copy what's in its `mods` folder into
  your emulator's mods folder. It includes ViceHook 0.3.1 (darner support), so there's nothing else to get.
  `INSTALL.txt` in the zip walks through it for VIctory, foxhound and darner.
- **One-click build.** The ViceHook SDK now ships in `sdk\vicehook`, and `build.bat` finds Visual Studio by
  itself (2022 or newer, or the Build Tools): double-click it and you get `build\Kerosene.asi`. `release.bat`
  builds and packs the release zip.

Changed
- README: install for every emulator, building, and what's known not to work yet.
- Lab (developers only): `tree ITEM [SLOT]`, and `put` takes an equip reason, for the wardrobe research.
  The menu's own wardrobe calls are unchanged.
- The data scripts in `tools\re` take their input and output paths instead of fixed ones.

## 0.6.8-alpha (2026-12-03)

Added
- **Runs on darner too.** Kerosene works under darner as well as VIctory/foxhound, through ViceHook 0.3.1
  (built from `vicehook-main`): it now finds the game under darner and finds the game's script slot itself
  instead of assuming VIctory's. Install for darner: copy `install\darner-mods` into `%LOCALAPPDATA%\darner\mods`.
- **kerosene.gg** in the menu header, bottom left: two-tone with a soft glow, on every theme.
- **Hotkeys you can change.** Menu Settings > Hotkeys: press a row, then the new key (Esc cancels). Also in
  `settings.ini` as `menu_key`, `clean_key` and `ghost_key` (a key name, or `auto`). Automatic keys are F7 / F8 / F9
  under VIctory and F6 / F10 / F9 under darner, whose own F7 and F8 flush video memory (a stutter). Two hotkeys
  can't share a key, and a key darner uses is flagged when you pick it. The footer, the start message and the
  freecam bar show the keys in use.

Removed
- The "Holiday Edition" label in the header. The Christmas theme keeps its snow, lights and colours.

## 0.6.7-alpha (2026-12-03)

Changed
- **Ready for game and hook updates.** Kerosene now has an engine layer between its features and ViceHook.
  Features ask for things in plain terms (fight this ped, follow me), and one file turns that into ViceHook calls.
  Numbers that belong to one game build (combat settings, health rules) live in a per-build table that is picked
  when the game starts. A game update means a new table; a new hook means rewriting one file. Bodyguards is the
  first feature on it, and plays exactly as in 0.6.6. The rest move over one at a time (`src/ENGINE.md`).
- **The game build in `bg state`:** it shows the build and whether Kerosene has a table for it.

## 0.6.6-alpha (2026-12-03)

Fixed
- **Bodyguards running from a fight.** The cause was found in the game's own data: the security outfits use the game's
  "guard" combat profile, which gives up and flees once it's outnumbered and has a 30% chance to run as the last one
  standing. The settings meant to turn that off were GTA V's numbers, which point at unrelated settings in this game.
  The squad now gets this game's real ones: never flee, always fight, no cover, no charging or chasing, no backing
  away, no flinching from hits. They stand by you and shoot back, whatever arrives.
- **No more freezing or popping.** The 0.6.5 hold (pinning them in place every frame) and the mid-fight pull-back
  are gone. If you move off during a fight, a guard runs back to its spot beside you and starts shooting again.
  Keep Up still brings a guard back after you teleport, but only once the shooting is over.

## 0.6.5-alpha (2026-12-03)

Fixed
- **Bodyguards bolting when more cops arrive.** The combat task runs once it decides the squad is outnumbered, and putting them back on a timer turned that into a loop. During a fight they are now held in place every frame and keep shooting. They are not pulled back again until the fight is over.

## 0.6.4-alpha (2026-12-03)

Fixed
- **Bodyguards running off and popping back.** Under fire they were yanked to the slot every couple of seconds, which looked like they were respawning. They now stay and shoot. Invincible guards no longer flinch or ragdoll from the rounds. The squad splits across everyone shooting you, including people farther out, and does not chase them down the street.

## 0.6.3-alpha (2026-12-03)

Changed
- **Bodyguards stay in formation.** They follow their slot and get put back beside you if they pass 8 m. They shoot anyone on you, but they don't chase, take cover, or flank off down the street. A direct Attack order can take them out to 25 m.

Fixed
- **Twitching in place during a big fight.** Under heavy fire the game leaves them flagged as fleeing, and the squad was clearing and re-giving their task several times a second. They now keep one task until it actually stops.

## 0.6.2-alpha (2026-12-03)

Added
- **Ped Spawner**, the first item on the Peds page. Every ped in the list, in the same categories as the model changer (story characters, police, gangs, animals, and the rest), plus search and spawn-by-name. The ped appears on the ground in front of you and stays until you delete it. Despawn Previous, Delete Last Spawned and Delete All Spawned clean up the ones this spawner made.

Changed
- **Ped & Clothing is now Peds.** Clothing lives in Wardrobe. This page is the spawner, the model changer and the story characters.

## 0.6.1-alpha (2026-12-03)

Changed
- **Bodyguards stay with you.** They follow in formation until someone shoots or fights you or them. Then the whole squad takes every attacker, and they fall back in when it's over. They no longer run from gunfire, and a downed ped no longer keeps them locked in the fight.

## 0.6.0-alpha (2026-12-03)

Added
- **Bodyguards** (main menu, after NPC Inspector). Hire up to 7 guards from 10 types (Private Security, SWAT, Elite Coast Guard, Penthouse Security, Bouncers, Guardia, Hitman, and others), pick their weapons and toughness (Normal, Tough, Tank, Invincible), spawn a squad or one at a time, or recruit the ped you aimed at.
  - They walk in formation behind you, defend you from anyone fighting you (spread across the attackers rather than all on one), and back up your shots.
  - They ride in your vehicle (truck beds and outside seats included) and get out when you do.
  - Guards left far behind (a teleport, a long sprint) catch up once you're on the ground.
  - They survive a plugin reload.
  - Orders: Attack Aimed Target, Follow Me, Hold Position (experimental), Bring Guards to Me, Dismiss All. Each guard's health and distance shows on the page.
  - The game sometimes takes away the player's group (seen after a police chase); guards then follow you on their own until it's back.
- **Undo Last Teleport** (Teleport, right under Teleport to Waypoint). Puts you back where you stood before your last teleport, held in place until the ground loads. It remembers 10 teleports: waypoint, bookmarks, map spots, the teleport gun, Go to Ped and Move Player to Camera. The row shows how far back that is.

Changed
- **Aimed-ped actions remember your aim.** The menu takes over the controls while it's open, so Select Aimed Ped, Recruit Aimed Ped and Attack Aimed Target use the last ped you aimed at in the past 20 seconds.

## 0.5.1-alpha (2026-12-03)

Removed
- **Ped & Clothing > Clothing & Hair.** It only cycled numbered ped models and didn't change clothes. Jason and Lucia's clothing, hair and cosmetics stay in Wardrobe. Swapping another ped's outfit variant stays on NPC Inspector > Next / Previous Outfit.

## 0.5.0-alpha (2026-12-02)

Changed
- **Renamed to Kerosene.** The plugin is now `Kerosene.asi`, its data folder `mods\Kerosene\`, log lines start with `[Kerosene]`, and the menu, notifications, docs and website say Kerosene. On its first load Kerosene renames an existing `mods\ViceVI\` folder to `mods\Kerosene\`, so settings, bookmarks and outfits carry over; delete the old `ViceVI.asi` so the two don't both load.
- **New banner.** The menu header shows the Kerosene wordmark (`Kerosene\banner.png`); its proportions are read from the file. The drawn fallback says KEROSENE. The website uses the new banner and the Kerosene "K" as its icon. Source art is in `art\`.

## 0.4.2-alpha (2026-12-02)

Added
- **Christmas (Limited) theme**, the default for the holidays: candy red and pine green accents, a red-to-pine banner with falling snow and a snow cap, a gold "HOLIDAY EDITION" tag, a candy-cane stripe on the title bar, and a string of C9-style bulbs around the whole menu: glass bulbs on green sockets pointing outward, a twisted cord drooping between them, a soft glow per bulb, and a few bulbs fading out and back on their own timers. The light sprites ship in `ViceVI\xmas\` (made by `tools\make_xmas_sprites.py`); without them the menu just skips the lights. Existing installs switch to it once; picking another theme in Menu Settings > Accent Color sticks. All earlier themes are unchanged.

- **Pricedown headings.** Page titles (and the holiday tag) in the GTA Pricedown font with a black outline and drop shadow. ViceHook's overlay only draws Segoe UI, so the letters are images in `ViceVI\pricedown\` (made by `tools\make_pricedown_glyphs.py` from an installed Pricedown); rows stay in Segoe UI for readability. Menu Settings > Pricedown Headings turns it off.

Known issues
- **Wardrobe changes don't show.** The 0.4.1 rebuild doesn't apply the inventory: the respawn restores the character's saved look and puts them at their current spawn point (a teleport). The game applies clothing through its closet and shop animation sequence, which a plugin can't drive yet.

## 0.4.1-alpha (2026-12-02)

Fixed
- **Wardrobe equip and remove.** Choosing a piece only flipped the inventory "worn" flag, so the character's look never changed, and anything not already owned was refused. Putting a piece on now adds it when the game accepts the item, takes the previous piece in that category off, clears a mission outfit that was covering the wardrobe (the prison jumpsuit and similar; the first one is kept), and respawns that story character in place so the clothes are actually built. Taking a piece off, Take Off Everything, and saved outfits use the same rebuild. Restore Story Outfit puts the mission outfit back.

## 0.4.0-alpha (2026-12-02)

Added
- **Weapons menu.** Every weapon in the game by its in-game name (113 real weapons out of 289 entries in the
  game's weapon text table), sorted into Pistols, Revolvers, SMGs, Assault Rifles, Rifles, Machine Guns,
  Shotguns, Sniper Rifles, Heavy & Launchers, Throwables, Melee and Tools & Other. You can give one weapon, a whole
  category or everything. Weapons go into the story character's real inventory through
  VI_GIVE_ITEM_TO_PED_ASYNC, with full ammo, and the one you pick is equipped. Checked in the game: Klose K17,
  Kozlov KZ-59 and Arras Bullhead added to Jason.
  Ammo: Refill All, Infinite Ammo (keeps the weapon in your hands full), No Reload, Remove All Ammo.
  Bullets & Gun Modes: Explosive rounds (explosion type 0-80, size, sound), Incendiary, Teleport Gun, Delete
  Gun, Force Gun and One-Hit Kills. Effects land where the crosshair ray hits (checked: an explosion at the aim
  point). Explosive and incendiary rounds don't go off within 3 m of you.
  Also: Drop Current Weapon, and a readout of the weapon in your hands.
- **Wardrobe (Jason & Lucia).** Clothing, hair and cosmetics through the game's own wardrobe. Story characters
  keep their clothes as inventory items: character, then wardrobe (item 0x350BCC77), then each owned item in its
  category slot, with a "worn" flag. Vice VI reads that tree, so it knows exactly what the character is wearing
  (Wearing Now, with real names such as "Hinterland Logo T-Shirt (Faded Black)", "Shaggy Side Fringe" and
  "Ankle Cushion Logger Boots (Tan Suede)"). You can switch between owned items in 43 categories: 32 clothing
  categories (tops, shirts, hoodies, jackets, pants, shorts, skirts, dresses, shoes, socks, hats, helmets, masks,
  glasses, headphones, necklaces, watches, bracelets, rings, gloves, bags, body armor, outfits & uniforms...) and
  11 hair & body ones (hairstyles, hair colour, facial hair, brow colour, eyebrows, makeup, nails, tattoos,
  piercings, grills, chest hair). Taking items off works too. Outfits: save up to 5 per character, change back,
  or return to the original outfit (recorded the first time you open the Wardrobe). The full catalog (6,311
  items, with names and colours from the game's item database and English text tables) can be browsed with the
  "Wardrobe Items Only" toggle off. Search works in every category.
  Checked in the game at the inventory level: putting on and taking off change the worn flags (a top swaps the
  previous top out). **Not confirmed on screen yet:** in a test with Lucia in her prison jumpsuit, putting on
  owned outfit items set the worn flags but her look didn't change, so the game may apply wardrobe changes only
  at certain points (a character switch, a reload) or a story outfit may override them. Items the character
  doesn't own yet can't be added in this build: the item-giving native only knows weapons and tools, so those
  items stay listed but marked.
- **Animations.** 1,424 scenario animations from the game's scenario data, labelled from the clip dictionaries
  they play and grouped: Stand, Sit, Lean, Lying Down, Dance, Smoke & Drink, Phone & Camera, Workout, Work &
  Chores, Jason, Lucia, Buddies, Kneel & Squat, Cower, Props & Items, Vehicles, Swim and Animals. Play them on
  you, the nearest ped or everyone nearby, in place or anchored at your position, with or without the intro.
  Also Stop, Replay Last, Random and Search. Checked in the game: your ped plays the scenario
  (IS_PED_USING_ANY_SCENARIO true).

Changed
- Ped & Clothing > Clothing & Hair: the four "N/A" component sliders are gone; it now points to the Wardrobe for
  Jason and Lucia (other peds keep outfit variants).

Research notes
- Item catalog: pack/story000/story000.rpf/data/itemdatabase/catalog_sp.rpf/catalog_sp.zmt (PSIN). 27,114 items;
  clothing category 0xC2286F01, cosmetics 0xB9B40A57. Display names come from the localisation map (label types
  0x00DCA6E6 name, 0x73186832 colour/variant, 0x1E32A1BB short name) into text tables 464d680849abc702 and
  afc6c2d1dc907fec. Gender tags: 0xBA83522E men's, 0x207EC4AF women's.
- Inventory natives (checked): _INVENTORY_GET_INVENTORY_ID_FROM_PED, INVENTORY_GET_GUID_FROM_ITEMID (a null parent
  searches below the root), INVENTORY_GET_INVENTORY_ITEM (record: +0 GUID, +0x10 item, +0x14 parent GUID, +0x24
  slot, +0x28 worn, +0x38 child count), _INVENTORY_GET_INVENTORY_ITEM_CHILD, _INVENTORY_EQUIP_ITEM_WITH_GUID
  (asynchronous: returns a request id, and the worn flags update a few frames later). GUIDs are 16 bytes.
- VI_GIVE_ITEM_TO_PED_ASYNC finishes immediately for clothing: the item lookup at game+0x81790 only covers
  weapon and tool items.
- Scenario data: data/scenario/info/*.zmt (name hash at +8 of struct 0x4D378A77) and conditionalanims/*.zmt; clip
  dictionary names resolve from the public name list. PLAY_ENTITY_SCRIPTED_ANIM takes a reflection-driven script
  object (fields looked up by name hash), so single clips can't be played yet.

## 0.3.1-alpha (2026-12-02)

Checked in the running game with screenshots of the game window (developer lab, below).

Fixed
- **Model changer: "Jason goes invisible and nothing spawns".** Peds made by the game's async create come out
  invisible (IS_ENTITY_VISIBLE false until a script shows them). The changer moved your control and the camera
  into an invisible ped and hid Jason, so it looked like you vanished. Every ped Vice VI creates is now shown
  (model changer, NPC spawns, clones, outfit swaps), and the changer re-shows the new ped for 2 s in case the game
  hides it again. Seen on screen: Chester, a cop, Cs Mandy and others visible and walkable, phone camera working.
- **Model changer is now GTA V-style end to end:** the new ped is created just above you and put exactly where
  you were (same heading, same vehicle seat if you were driving or riding), at full health. Choosing your own
  story character's model just restores it. Your hidden story character follows you (25 m below, frozen, no
  collision) so the story system never parks it and Restore is instant; if the game drops it anyway, Restore
  gets it back from its persistent-character record (Jason 0x072B3FF4 / Lucia 0xD058819F, saved in state.ini).
  If the borrowed ped dies you're switched back to your story character after 2.5 s instead of soft-locking the
  death flow.
- **Run Speed did nothing.** SET_PED_MOVE_RATE_OVERRIDE drops any value above 1.15 (handler at game+0x4BE35C0),
  and the slider sent 1.1-3.0. On-foot speed in GTA VI comes from the animation: SET_ENTITY_VELOCITY is
  overwritten the next frame and warping the ped every frame stops it. Run Speed now sets the rate up to 1.15 and
  adds a small, speed-limited forward push while you walk, run or sprint on the ground. Measured: sprint peak
  6.8-7.1 m/s -> 8.0-8.4 m/s at 1.5x. The slider is 1.00-1.50x (older saved values are clamped).

Research notes
- SET_PLAYER_MODEL (0x895CEAF912BFC7FF) takes the full 64-bit model key in cell 1 and only queues a request
  (16-entry ring at game+0x6D31698); nothing applies it in free roam.
- 0xA0A1CFBB9A79C349 is the async story-character switch (persistent-character hash, task token), not a model change.
- CHANGE_PLAYER_PED (0x0AB768C90340657C) also switches to Lucia (VI_GET_SECONDARY_PLAYER_PED) with the camera; the
  story system then parks the inactive protagonist at (4000, 4000, 2500).

Added
- Developer lab (src/lab.cpp): write commands to `mods\ViceVI\lab.run` (state, shot, create, become, restore,
  run, tp...) and they run in the game; results in ViceHook.log, screenshots in `ViceVI\lab\`. Inert unless that
  file changes. In-game self test also checks that created peds and the new player ped are visible and that the
  camera follows.

## 0.3.0-alpha (2026-12-02)

Everything below was checked in the running game (in-game self test: 24 of 25 PASS; the miss is the
camera facing away during one projection check).

Fixed
- **Vehicle and ped spawning** ("no vehicle task type in this script program"). ViceHook finds the
  calling script program through the game's TLS slot 16; on this VIctory build the game's slot is 33, so
  ViceHook saw no program at all. Vice VI now finds the slot itself (the block whose script context and vtable
  lie in the game image and whose program has type ranges) and runs ViceHook's own creation sequence through
  it (src/spawn.cpp). ViceHook's spawn* stays as the fallback.
- **Model changer.** SET_PLAYER_MODEL is inert in this build. The native next to it in the code layout is
  CHANGE_PLAYER_PED (0x0AB768C90340657C): Vice VI creates a ped with the chosen model where you stand and
  moves your control into it. Your story character is hidden and kept, never deleted; "Restore Original
  Character" brings it back where you are. Its reference is saved in state.ini across reloads.
- **NPC scan.** GET_PED_NEARBY_PEDS / _VEHICLES write a pointer to the game's own array (references from
  qword 5, count at qword 2); the scan now reads it (was: ring sampling, at most 9 peds).
- **Clone and outfit swap** work (they used the broken ViceHook spawn).
- **Outfit cycling for character families:** it also walks the family (a_m_m_aa_bigshot_*) when there are no numbered siblings.

Changed
- EXP badges removed from what the game confirmed: vehicle delete / despawn previous, NPC scan, delete,
  flee, attack, hands up, outfits, freeze traffic & peds, riot, model changer.
- In-game self test: put an empty `selftest.run` in mods\\ViceVI; results go to ViceHook.log.

## 0.2.1-alpha (2026-12-02)

Fixed
- **Vehicle spawning loads the model first:** the model is now requested and loaded (up to 5 s) before spawnVehicle, as ViceHook's own
  spawn test does; the SDK call doesn't stream the model itself. Spawns 5 m ahead (never inside the player),
  retries once, and logs every step ("spawn ..." and ViceHook's "spawnVehicle: ..." lines in ViceHook.log).
- **A failed model check no longer blocks a spawn:** IS_MODEL_A_VEHICLE failing doesn't stop the attempt when the model is otherwise valid.
- **NPC clone and outfit swap load the ped model** before spawnPed.

Added
- Spawn by Model Name keeps exactly what you typed and accepts 64-bit keys (0x...).
- Vehicle Spawner > Add Current Vehicle to List: saves the exact key of the vehicle you're in to vehicles.txt.

## 0.2.0-alpha (2026-12-02)

First feature build, renamed from CustomMenu to **Vice VI** (`ViceVI.asi`, data in `mods\ViceVI\`).

Fixed
- **Input stopped working once the menu opened (0.1.0).** ViceHook's `blockGameInput` makes `GetAsyncKeyState`
  report nothing for every caller except ViceHook, plugins included. All input now comes through ViceHook's
  keyboard handler, which keeps working while the game's input is blocked.
- Text was drawn ~1.5 px low: centring now uses Segoe UI's real metrics (ViceHook's overlay font).
- Pad open/close moved to **RB + d-pad left** (ViceMenu already uses RB + d-pad right).

Added
- Vehicle spawner: all 327 vehicle models in 16 categories, spawn inside, despawn previous, search, spawn by
  model name. Keys are computed from model names (MurmurHash3, matches all 327 keys of the game's table).
- Vehicle options: instant repair, auto repair, indestructible, engine power x1-x50, top speed boost (EXP),
  max performance (EXP), boost / stop / flip, delete. RGB paint and part upgrades listed as N/A (no natives).
- Ped & Clothing: model changer over 2,319 ped names (each checked in game, rejected ones hidden), story
  characters (spawn / become), outfit-variant switching. Component sliders listed as N/A (no natives).
- NPC Inspector: scan, next / previous / aimed selection, on-screen 3D marker, freeze, clone, delete, bring,
  weapon sets, flee, attack, hands up, cower, jump, wander, stand still, scenarios, outfit swap.
- World: freeze traffic & peds, riot mode, clear area, densities, peds flee, no police, gravity.
- Time & Weather: slow-motion presets + fine speed, time-of-day scrubber, 11 weathers, keep weather, rain.
- Creator & Freecam: Ghost Observer (F9), detached freecam (script camera checked in game, no-clip
  fallback), flight speed, FOV, move player to camera.
- Bookmarks: named X/Y/Z spots in `bookmarks.txt`, rename, overwrite, delete, waypoint, go to coordinates.
- Mission: force mission fail (two presses).
- **Clean recording mode and more:** clean recording mode (F8), experimental-feature lock, persistent settings, diagnostics page, version in
  the header, background job fiber (menu keeps drawing while a spawn waits).
- `tools/extract_models.py`: rebuild the model lists with exact categories from your own .rpf files.
- `tests/sim`: runs the plugin source against a simulated game (72 checks).

## 0.1.0 (2026-12-02)

CustomMenu: UI framework only (themed menu, submenus, scrolling, four control types, placeholder sections).
