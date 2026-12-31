# Aerosine v1.3.0-alpha

<p align="center">A free, open-source story-mode mod menu for <b>GTA VI</b>, built on <a href="https://github.com/ACDevkit/Kerosene">Kerosene</a> and the <b>ViceHook</b> SDK, with more on top.</p>

<p align="center">
  <b><a href="https://github.com/Aseoriy/Aerosine/releases/latest">Download the latest release</a></b> · <a href="CHANGELOG.md">Changelog</a> · Based on <a href="https://github.com/ACDevkit/Kerosene">Kerosene</a> 0.15.6-alpha
</p>

Aerosine is a fork of Kerosene. Everything Kerosene does, Aerosine does too. Aerosine adds its own pages and
features on top, and gets updates from its own releases. It is not made by or affiliated with the Kerosene team, so
please don't send Aerosine problems to them: open an [issue here](https://github.com/Aseoriy/Aerosine/issues) instead.

## What Aerosine adds

- **Request My Car:** pick any of your cars from a list, and it's brought to a road near you and marked on the map.
  The game's personal vehicle is added by itself; **Add the Car I'm In** adds any other (kept in `my_cars.ini`).
- **Police page** (Player > Police): **Stealth**, **Clean Record** (a thorough Never Wanted), **Cops Forget**, **Get Away Clean**, **What the Police Know** and **Auto-Forget**.
- **Clear Road** (EXP): while you drive fast, traffic ahead keeps to its lane instead of swerving or pulling out in
  front of you.
- **Content Filter page:** what happens to intimate cutscenes (play, a skip key, auto skip, speed up or remove),
  filters for strip club, in-passing and suggestive scenes, and outfit covers that swap revealing clothing for modest
  pieces.
- **Scenes page** (World > Scenes): skip the cutscene playing now, set how fast cutscenes play, and see a log of the
  scenes the game plays.
- **Small extras:** Blackout, Seat Belt, Never Dirty, Kill Player, To Objective, Forward 5 m and Copy My Position.
- **Missed Story Content** (World): starts Find 1010's Murals (the '95 Grotti Cheetah) or Find Peewees Billboards after you missed the Snapmatic post.
- **Profiles** (Settings): whole sets of options kept by name, switched at once.
- **Save Backups** (Settings): make a copy of your saves, or put one back at the next start (ViceHook 0.32.0 or newer).
- **Play Time Export:** the game's own TIME PLAYED stat is written to `Aerosine\playtime.json` every 30 seconds (read
  only, nothing in your save changes), so launchers such as Sail can show your real play time.

## Which download

Aerosine runs on GTA VI 1.0.2.1, the Xbox Series build. Pick the zip for your emulator from the
[releases page](https://github.com/Aseoriy/Aerosine/releases/latest):

| Your build | You download |
|---|---|
| **VIctory**, **foxhound**, **Ocean Drive**, **darner** | `Aerosine-<version>-victory-darner.zip` |
| **larp** (CNF) and its forks: GIMZZY's build, **larp-amd**, **larp-more-better**, **Nerr** (up to 6), **MiniXS**, LarpCity, **bandaid**; also **Vodka**, **Vodka Continued**, **Tequila**, **vodka-rdna** and **SHADDER** (up to 11) | `Aerosine-<version>-larp.zip` |
| **DarlingLucia**, **VIctory Bogdy**, **Coroq**, **Suspect**, **Leila**, **clancy-larp**, **Mandy**, **vcrr**, **Kestrel Next**, **ReVIve** | Either one |

**Nerr 7, SHADDER 12 and SHADDER Native don't work with Aerosine yet:** their launchers only keep Kerosene, by its file name.

Not sure? Download either one and run `install.bat`: it finds your game and tells you if it's the wrong zip. Each
release also has a `SHA256SUMS.txt` to check your download against.

## Install

1. Download the zip for your build (the table above).
2. Extract it and double-click **`install.bat`**: **[1]** finds your game, or **[2]** drag in your emulator's .exe
   (`victory.exe`, `darner.exe`, `larp.exe`, `vodka.exe`, `Shadder.exe`...). It backs up what it replaces and needs no
   admin rights.
3. Start the game and press the menu key:

| Emulator | Menu key |
|---|---|
| VIctory, foxhound, Ocean Drive, Coroq | **F7** |
| darner | **F6** |
| larp, GIMZZY's build, larp-amd, larp-more-better, LarpCity, MiniXS, bandaid, Vodka, Vodka Continued, Tequila, vodka-rdna, SHADDER | **F4** |
| Nerr | **F5** |
| DarlingLucia | **F9** |
| Suspect | **F6** with Suspect Native, **F4** with Suspect Classic |
| Leila | **F3** |
| clancy-larp, vcrr, Kestrel Next, ReVIve | **F4** (clancy-larp's native version: **F6**) |
| Mandy | **F2** |
| Any, on a pad | **RB + d-pad left** (R1 + left) |

**Use Aerosine or Kerosene, not both.** They open on the same key, so with both in one mods folder the menu would
run twice. The installer moves a `Kerosene.asi` it finds there out of the way. Your Kerosene settings aren't carried
over: Aerosine keeps its own in the `Aerosine` folder.

**Updating:** Aerosine checks for a new release when the game starts (Settings > Advanced > Check for Updates). Or
close the game and run **`update.bat`** (in the zip and in your `Aerosine` folder): it keeps your settings and saves.
**Linux (Wine, Proton, Steam Deck):** the same zips; run **`bash install.sh`** and later **`bash update.sh`**.

Installing by hand and troubleshooting: [release/INSTALL.txt](release/INSTALL.txt) (larp and its forks:
[release/INSTALL-larp.txt](release/INSTALL-larp.txt)), also in each zip.

## Everything from Kerosene

Aerosine 1.3.0-alpha includes all of Kerosene 0.15.6-alpha, including:

- **New since Kerosene 0.15.0:** the game's own Barber, Nails, Tattoo, Clothes and Mod Shop menus where you stand (EXP),
  Make It My Personal Vehicle, Pause Mission Timers, Match PC Clock, Faster Clock, Random Weather, Remove Tattoos, guns
  that stay after a save, and nine more launchers. Every change: the [changelog](CHANGELOG.md).
- **Player:** God Mode, Run Speed up to 5x, Sprint Indoors, Super Jump, Unlimited Focus, wanted level, Criminal
  Profile, Training Levels, Swap Character, Noclip, First Person, cash and BuckMe.
- **Model Changer:** become any of 2,540 peds (animals included), Wear Their Look, Play as / Copy Nearest NPC, Saved
  NPCs, Restore Character.
- **Wardrobe:** the game's whole 6,311-piece catalog plus 10,001 NPC pieces, 1:1 outfits, Take Off Everything, Body
  Layers, Body Shape.
- **Weapons:** every weapon and part, Customize Weapons, Saved Weapons, No Spread and No Recoil, Aim Assist, Loadouts.
- **Vehicles:** all 327 models with pictures, a full Mod Shop with the game's rim styles, Saved Vehicles, Auto Drive along the GPS route, and
  Drivetrain & Sound (manual gearbox, launch control, TCS and ESC, exhaust pops, a tachometer).
- **Spawner, Teleport** (1,414 named places), **World** (weather, No Restricted Areas, Clear Area, Reveal Map),
  **director tools**, the **Spooner** and the **Sandbox**'s 24 toys.
- **Menu:** Search All, Favorites, Remember Options, hotkeys on keyboard or pad, 11 languages, custom themes and addons.

The full list with each feature's status: [docs/FEATURES.md](docs/FEATURES.md). **Badges:** no badge = checked in the
game; **EXP** = not yet confirmed in game (Settings > Experimental Options locks them).

Kerosene's online Workshop (themes and addons from kerosene.gg) is not part of Aerosine. Themes you put in
`Aerosine\themes\` and addon `.asi` files next to `Aerosine.asi` still work: see the
[themes guide](https://kerosene.gg/docs/themes/) and [docs/ADDONS.md](docs/ADDONS.md). Only install addons you trust.

## Controls

| | Keyboard | Pad (Xbox / PlayStation) |
|---|---|---|
| Open / close | F7 / F6 / F4 / F5 (see Install)* | RB + d-pad left (R1 + left)* |
| Move / change value | Arrows (or Num 8 2 4 6) | d-pad |
| Select / Back | Enter (Num 5) / Backspace or - (Num 0) | A / B (cross / circle) |
| Search All / Favorites | / on any page / = on any row | Main Menu > Search All / Favorites |
| Noclip, freecam | WASD, Space/E up, Ctrl/Q down, Shift fast, Alt slow | sticks, triggers |

\* Change them in **Settings > Hotkeys**. Xbox, PlayStation and Switch Pro pads work over USB or Bluetooth with
nothing to install.

## Known limits (alpha)

Playing a single animation clip and skipping a mission have no native in 1.0.2.1 yet. While you play as another model
the story can't find Jason or Lucia (use Wear Their Look instead). Cash is for build 1.0.2.1 only. The full list:
[docs/KNOWN-LIMITS.md](docs/KNOWN-LIMITS.md).

## Building from source

Install Visual Studio 2022+ (or the Build Tools) with **Desktop development with C++** and double-click `build.bat`: it
writes `build\Aerosine.asi` (the ViceHook SDK ships in `sdk\vicehook`). `release.bat` makes the two zips and their
SHA-256 list in `dist\`; run it from cmd or PowerShell, not Git Bash. The first build downloads the pinned SafetyHook
0.7.0 source that Drivetrain & Sound uses (hash-checked). More: [docs/DEVELOPING.md](docs/DEVELOPING.md).

## Credits

- **[Kerosene](https://github.com/ACDevkit/Kerosene)** by ACDevkit and the Kerosene contributors (MIT): most of
  Aerosine is their code and data. Everyone who made Kerosene what it is: [docs/CREDITS.md](docs/CREDITS.md). Thank you.
- [ViceHook](https://github.com/0x000NULL/vicehook) (MIT): the script hook Aerosine runs on (the zips carry it).
  ScriptHook VI's GTA VI NativeDB (CC BY 4.0): native names. ViceViewerVI / OpenVI-CE name list (MIT): model names.
  [bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs) by Ahmet Dedeler (MIT OR Apache-2.0) with Microsoft's
  [silicon-rans](https://github.com/microsoft/silicon-rans) (MIT): vehicle pictures.
  [GTA VI Landmarks Data](https://map.gtadb.org) (CC BY 4.0) by gtadb.org and contributors: the positions in
  `locations.txt`. [SafetyHook](https://github.com/cursey/safetyhook) by cursey (BSL-1.0), with
  [Zydis](https://github.com/zyantific/zydis) and [Zycore](https://github.com/zyantific/zycore-c) (MIT): Drivetrain &
  Sound's game callbacks. [VIper Manual Transmission](https://github.com/viper-mods/mod-manual-transmission) by
  viper-community (GPL-3.0-or-later): research Drivetrain & Sound builds on (none of its code is included).

`release\THIRD-PARTY.txt` has the details and licences. Not affiliated with Rockstar Games, Take-Two or the Kerosene
team. Story mode only; Aerosine never touches online play. This repository contains no game files.

## Licence

Aerosine is MIT-licensed (`LICENSE`). It keeps Kerosene's copyright, (c) 2026 ACDevkit and the Kerosene contributors,
alongside Aerosine's own; Kerosene's licence is also in `release\Kerosene-LICENSE.txt` and in every zip. Third-party
parts keep their own licences, and the NativeDB and the landmarks data need attribution under CC BY 4.0.
