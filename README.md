# Kerosene v0.14.0-alpha

<p align="center">
  <img src="https://github.com/user-attachments/assets/eb4a60bf-39e7-4843-a749-6da4acd803c0" alt="Kerosene.gg" width="55%">
</p>

<p align="center">
  <img src="https://github.com/user-attachments/assets/aadce566-5bf6-4934-87b0-90f92bcfca14" alt="Kerosene 0.13.0 menu: Main Menu, Search All, Favorites, Give Weapons and Item Spawner" width="100%">
</p>

<p align="center">
  <a href="https://www.youtube.com/watch?v=_8GTZNQ_laI"><b>▶ Watch the Kerosene 0.9.0 showcase</b></a>
</p>

<p align="center">A free, open-source story-mode menu for <b>GTA VI</b>, built on the <b>ViceHook</b> SDK.</p>

<p align="center">
  <b><a href="https://kerosene.gg/download/">Download the latest release</a></b> · <a href="https://kerosene.gg">kerosene.gg</a> · <b>Source:</b> <a href="https://github.com/ACDevkit/Kerosene">GitHub</a> (mirror: <a href="https://git.kerosene.gg/ACDevKit/Kerosene">git.kerosene.gg/ACDevKit/Kerosene</a>)
</p>

<p align="center">
  <b>Community:</b> <a href="https://discord.gg/sDN7XhsYy7">Discord</a> · <a href="https://fluxer.gg/FzUNNmdM">Fluxer</a> · <a href="https://www.youtube.com/@GetKerosene">YouTube</a> · <a href="https://x.com/KEROSENEGG">X</a>
</p>

Which download: Kerosene runs on GTA VI 1.0.2.1, the Xbox Series build. Find your emulator below.

| Your build | You download |
|---|---|
| **VIctory**, **foxhound**, **Ocean Drive**, **darner** | [`Kerosene-<version>-victory-darner.zip`](https://kerosene.gg/download/victory-darner) |
| **larp** (CNF) and its forks: GIMZZY's build, **larp-amd**, **larp-more-better**, **Nerr**, **MiniXS**, LarpCity, **bandaid**; also **Vodka**, **vodka-rdna** and **SHADDER** | `Kerosene-<version>-larp.zip` from [kerosene.gg/download](https://kerosene.gg/download/) |

Not sure? Download either one and run `install.bat`: it finds your game and tells you if it's the wrong zip.

## New in 0.14.0

- **Drivetrain & Sound** (Vehicle > Drivetrain & Sound, [#211](https://github.com/ACDevkit/Kerosene/pull/211) by
  [Daniel210191](https://github.com/Daniel210191)): a manual gearbox or a quicker automatic, launch control, traction
  and stability control, exhaust pops and flames, and a tachometer. All off until you turn it on; the
  [driving guide](docs/DRIVETRAIN.md) has the controls.
- **No Restricted Areas** (World > Restricted Areas, EXP, [#290](https://github.com/ACDevkit/Kerosene/pull/290) by
  [artinMirzay](https://github.com/artinMirzay)): weapons, fighting anyone and car theft around story houses, each on
  its own switch.
- **Sprint Indoors** (Player > Movement, [#296](https://github.com/ACDevkit/Kerosene/pull/296) by
  [Daniel210191](https://github.com/Daniel210191)): run and sprint in shops, rooms and walk-only areas.
- **Wear Their Look holds after the prison chapter**: no more flickering back to Jason's or Lucia's own face and body,
  and Revert brings them back as themselves.
- **Bodyguards** ([#90](https://github.com/ACDevkit/Kerosene/pull/90) by [atatotata](https://github.com/atatotata)):
  they carry the loadout you pick, follow you again after a fight, work with aim assist, and can go after hostiles,
  wait at the door while you're inside and climb when stuck.
- **Auto Drive follows the GPS route** ([#229](https://github.com/ACDevkit/Kerosene/pull/229) by
  [D-E-N-U](https://github.com/D-E-N-U), [#181](https://github.com/ACDevkit/Kerosene/pull/181) by
  [chendaleiQ](https://github.com/chendaleiQ)).
- **Locations land on the street, not the roof**, and walk-in hotels at their door
  ([#84](https://github.com/ACDevkit/Kerosene/pull/84) by [MaximiliumM](https://github.com/MaximiliumM)).
- **Super Punch throws on contact** ([#227](https://github.com/ACDevkit/Kerosene/pull/227) by
  [codeApe-7](https://github.com/codeApe-7)).
- **Put Clothes Back puts back every piece**, and Wearing Now keeps what you take off to put back
  ([#83](https://github.com/ACDevkit/Kerosene/pull/83) by [MaximiliumM](https://github.com/MaximiliumM)).
- **Aim Assist works with the menu open**, and **theme pictures stay still** while you scroll.

## New in 0.13.5

- **The Workshop (Main Menu > Workshop):** [kerosene.gg/workshop](https://kerosene.gg/workshop/) in the game. Try a
  theme on, then install, update or remove any theme or addon with one press. Only checked releases are listed, and
  nothing goes online until you turn it on.
- **Theme Studio (Settings > Appearance > Theme Studio):** make your own theme in the menu, see every change at once,
  and export it to share.
- **Themes style every part of the menu:** corners, gradients, glows, pictures and GIFs, fonts, sounds and particles.
  Every key, and a playground to try them: the [themes guide](https://kerosene.gg/docs/themes/).
- **Addons draw on the screen** (speedometers, minimaps, HUDs) in widgets you move or hide in Settings > HUD Widgets,
  with hotkeys you change in Settings > Hotkeys > Addon Hotkeys. Making one: the
  [addons guide](https://kerosene.gg/docs/addons/).

Older releases, and every change with credits: the [changelog](CHANGELOG.md).

## Install

1. Download the zip for your build (the table at the top) from [kerosene.gg/download](https://kerosene.gg/download/).
2. Extract it and double-click **`install.bat`**: **[1]** finds your game, or **[2]** drag in your emulator's .exe
   (`victory.exe`, `darner.exe`, `larp.exe`, `vodka.exe`, `Shadder.exe`...). It backs up what it replaces and needs no
   admin rights.
3. Start the game and press the menu key:

| Emulator | Menu key |
|---|---|
| VIctory, foxhound, Ocean Drive | **F7** |
| darner | **F6** |
| larp, GIMZZY's build, larp-amd, larp-more-better, LarpCity, MiniXS, bandaid, Vodka, vodka-rdna, SHADDER | **F4** |
| Nerr | **F5** |
| Any, on a pad | **RB + d-pad left** (R1 + left) |

**Updating:** close the game and run **`update.bat`** (in the zip and in your `Kerosene` folder). It keeps your settings
and saves. **Linux (Wine, Proton, Steam Deck):** the same zips; run **`bash install.sh`** and later **`bash update.sh`**.

Installing by hand, which .exe to drag in, Linux details and troubleshooting: the
[docs](https://kerosene.gg/docs/#install), or [release/INSTALL.txt](release/INSTALL.txt) (larp and its forks:
[release/INSTALL-larp.txt](release/INSTALL-larp.txt)), also in each zip. Keep only **one** copy of Kerosene in the mods
folder.

## Features

- **Player:** God Mode, health regeneration, armour, No Ragdoll, No Vehicle Ejection, Run Speed up to 5x, Sprint Indoors, Super Jump (and Explosive Landing), Unlimited Focus,
  invisibility, wanted level (6 stars, lock), Heat, Criminal Profile, Training Levels and Relationship, Swap Character,
  Noclip, First Person, cash and BuckMe (with locks)
- **Model Changer:** become any of 2,540 peds in 27 categories (304 animals, with controls to attack, jump, call and fly), Wear Their
  Look, Play as / Copy Nearest NPC, Saved NPCs, Saved Character Looks, Restore Character (Failsafe)
- **Wardrobe:** the game's whole 6,311-piece catalog for Jason, Lucia and any ped, plus 10,001 NPC pieces (police,
  SWAT and military gear, novelty masks, animal costumes), outfits 1:1 that keep everything worn, Character Looks, Take
  Off Everything, Body Layers, Body Shape (EXP)
- **Weapons:** every weapon in the game (130, from its own item catalog, by category or maker, with the 130 unique variants), Customize Weapons (every part, finish, color and camo, with stats, setups and the game's own builds), Saved Weapons (200, 1:1), No Spread and No Recoil with spread and bloom sliders, infinite ammo, Remove All Ammo, Aim Assist (silent aim), explosive / incendiary rounds, one-hit kills, Loadouts (200 saved, 1:1)
- **Vehicles:** all 327 models by their real names with each one's own picture from the game, every version and preset (police, taxi, lifeguard, special kits),
  a Mod Shop with every slot and part, Wheels & Tires, Saved Vehicles (1:1, up to 200), Brake Power, repair and
  performance, custom paint, nitrous, Police Siren, Auto Drive, Grip, Vehicle Jump, fuel and keys, no trackers;
  Drivetrain & Sound: manual gearbox and clutch, launch control, TCS and ESC, exhaust pops and burble, a tachometer
- **Spawner:** vehicles, peds and bodyguards that follow you and fight for you; Spawn by Hash: any vehicle, ped, object,
  clothing piece, vehicle part, weapon, preset or inventory item by its hash or name (Ctrl+V pastes); Item Spawner: 1,627
  items (every STAKS card, treasure, magazine, book, membership, valuable and story item) into your inventory, Missing Only
- **Teleport:** waypoint, undo, saved spots, 1,414 named places, coordinates; always lands on the ground
- **World:** time and every weather type, falling snow (EXP), Fix Game Weather (the game's stuck weather on 1.0.2.1), No Restricted Areas (EXP: weapons, shooting or fighting anyone, throwing and car theft where the game won't let you, each on its own switch), Clear Area, Reveal Map, traffic and ped density, riots, gravity
- **Director tools:** freecam, Ghost Observer, Clean Recording Mode, slow motion, speedometer, ESP and minimap blips,
  1,424 animations, NPC Inspector
- **Spooner:** place, drag, rotate, freeze and attach objects, vehicles and peds from a free camera (Spooner Mode has
  its own hotkey), an object browser in the camera with search, about 4,800 object names plus every vehicle and ped;
  every key can be changed, and it all works on a controller
- **Sandbox:** 24 toys: Tornado, Black Hole, Vehicle Gun, Super Punch, Ground Slam, Telekinesis, Shockwave, Force Field,
  Gravity Inverter, Car / Ped Rain, Meteor Shower, Earthquake, Low-Gravity Cars, Freeze / Gravity / Ragdoll / Money
  Guns, Ejector Seat, Dash, Fire Trail, Ignition Touch, Chain Explosions, Zombie Mode
- **Training Levels (game 1.0.2.1):** each character's strength, cardio and focus level, points and workouts, locks
  that hold between sessions, Max Out Training, and max health and stamina (+10 per level, as the game's workouts
  give). Save and reload after a strength change to see the new body.
- **Menu:** Search All (the whole menu, vehicles, peds, weapons, places and animations by name, as you type), Favorites
  (50 options and pages of your own, and lists of your favorite vehicles, peds, weapons, items, places and animations), Remember Options, Key Bindings, hotkeys on keyboard or pad, 9 languages,
  custom themes, addons, the Workshop (themes and addons from kerosene.gg, installed and updated in the menu), Reset
  Kerosene (settings and characters back to how they were)

Every feature, with its status, is in [docs/FEATURES.md](docs/FEATURES.md) and on [kerosene.gg](https://kerosene.gg/#status).

**Badges:** no badge = checked in the game; **EXP** = built on natives not yet confirmed in game (Settings >
Experimental Options locks them); **N/A** = no native for it in 1.0.2.1 yet (the row names the alternative).
*Settings > Advanced > Diagnostics* checks the natives live.

## Languages

English, 简体中文, Français, Deutsch, Polski, Español (Latinoamérica), Português (Brasil), Русский and Türkçe:
**Settings > Language**, then reload the plugins. Clothing, vehicle, weapon and item names are the game's own in each
language; anything not translated yet (0.13.0's, 0.13.1's and 0.13.5's new rows, for now) shows in English. To translate:
[docs/TRANSLATING.md](docs/TRANSLATING.md).

## Controls

| | Keyboard | Pad (Xbox / PlayStation) |
|---|---|---|
| Open / close | F7 / F6 / F4 / F5 (see Install)* | RB + d-pad left (R1 + left)* |
| Move / change value | Arrows (or Num 8 2 4 6) | d-pad |
| Select / Back | Enter (Num 5) / Backspace or - (Num 0) | A / B (cross / circle) |
| Search All / Favorites | / on any page / = on any row (Shift+= the page) | Main Menu > Search All / Favorites > Add Favorite |
| Noclip, freecam | WASD, Space/E up, Ctrl/Q down, Shift fast, Alt slow | sticks, triggers |
| Hotkeys and Key Bindings | keys you pick* | two buttons you pick* |

\* Change them in **Settings > Hotkeys** (your addons' own: **Settings > Hotkeys > Addon Hotkeys**). The automatic keys avoid each emulator's own; the full list, and the
Spooner's controls, are in the [docs](https://kerosene.gg/docs/#hotkeys). Xbox, PlayStation and Switch Pro pads work
over USB or Bluetooth with nothing to install, and WASD still drives while the menu is open.

## Workshop, themes and addons

- **Workshop:** Main Menu > Workshop installs and updates themes and addons from
  [kerosene.gg/workshop](https://kerosene.gg/workshop/). Every file is checked against a list kerosene.gg signs, and
  your changes to an addon's settings are kept through updates. Putting something on it:
  [docs/WORKSHOP.md](docs/WORKSHOP.md).
- **Themes:** pick one in Settings > Appearance > Theme, make one in the Theme Studio, or write a `.ini` by hand:
  the [themes guide](https://kerosene.gg/docs/themes/) (also `Kerosene\themes\README.txt`).
- **Addons:** other plugins that add pages, spawn things, draw on the screen and have hotkeys. Drop the addon's `.asi`
  next to `Kerosene.asi`, or install it from the Workshop, and only install addons you trust. Making one takes a single
  C header and two functions: the [addons guide](https://kerosene.gg/docs/addons/), [docs/ADDONS.md](docs/ADDONS.md)
  and `examples\` (addon API by [NaVAWU](https://github.com/NaVAWU), #30; spawning by [Kyuhl](https://github.com/Kyuhl), #102).

## Known limits (alpha)

Playing a single animation clip and skipping a mission have no native in 1.0.2.1 yet. While you play as another model
the story can't find Jason or Lucia (use Wear Their Look instead). Cash is for build 1.0.2.1 only. The full list, with
reasons: [docs/KNOWN-LIMITS.md](docs/KNOWN-LIMITS.md).

## Building from source

Install Visual Studio 2022+ (or the Build Tools) with **Desktop development with C++** and double-click `build.bat`: it
writes `build\Kerosene.asi` (the ViceHook SDK ships in `sdk\vicehook`). `release.bat` makes the two zips and their
SHA-256 list in `dist\`. On Linux or macOS, `make` builds the same `Kerosene.asi` with clang-cl and
[xwin](https://github.com/Jake-Shadle/xwin) (saucecode's #118). The first build downloads the pinned SafetyHook 0.7.0
source zip that Drivetrain & Sound's game callbacks use (hash-checked; put it in `build\` to build offline). Details,
the code layout and the research notes: [docs/DEVELOPING.md](docs/DEVELOPING.md).

## Credits

- [ViceHook](https://github.com/0x000NULL/vicehook) (MIT): the script hook Kerosene runs on (the zips carry it).
  ScriptHook VI's GTA VI NativeDB
  (CC BY 4.0): native names. ViceViewerVI / OpenVI-CE name list (MIT): model names. vicerpf: the data scripts' archive
  tool. [bcpack-rs](https://github.com/Ahmet-Dedeler/bcpack-rs) by Ahmet Dedeler (MIT OR Apache-2.0): Vehicle
  Pictures' reader of the game's texture store (`src/ttpf.cpp` is a C++ port), with Microsoft's
  [silicon-rans](https://github.com/microsoft/silicon-rans) (MIT) rANS tables. [GTA VI Landmarks Data](https://map.gtadb.org) (CC BY 4.0) by gtadb.org and contributors: the positions in
  `locations.txt` (reformatted, regions and categories added). [SafetyHook](https://github.com/cursey/safetyhook) by
  cursey (BSL-1.0), with [Zydis](https://github.com/zyantific/zydis) and [Zycore](https://github.com/zyantific/zycore-c)
  (MIT): Drivetrain & Sound's game callbacks. [VIper Manual Transmission](https://github.com/viper-mods/mod-manual-transmission)
  by viper-community (GPL-3.0-or-later): the research Drivetrain & Sound's gearbox, clutch, truck equipment and exhaust
  build on (no code of it is in Kerosene); it credits bobinson for the request, tuning and playtesting.
- Everyone who sent code, research, translations and reports, and the research Kerosene builds on:
  **[docs/CREDITS.md](docs/CREDITS.md)**. Thank you.

`release\THIRD-PARTY.txt` has the details and licences. Not affiliated with Rockstar Games or Take-Two. Story mode
only; Kerosene never touches online play. This repository contains no game files: the scripts in `tools/` read your own
copy.

## Licence

Kerosene is MIT-licensed (`LICENSE`), copyright (c) 2026 ACDevkit and the Kerosene contributors. The official source is
[github.com/ACDevkit/Kerosene](https://github.com/ACDevkit/Kerosene) (mirrored at [git.kerosene.gg/ACDevKit/Kerosene](https://git.kerosene.gg/ACDevKit/Kerosene)) and the official site is [kerosene.gg](https://kerosene.gg).
Forks and rebuilds are welcome under the MIT terms: keep the copyright and permission notice in `LICENSE`, and keep the
third-party credits above and in `release\THIRD-PARTY.txt`, which carry their own terms (the NativeDB and the landmarks
data need attribution under CC BY 4.0). Third-party parts keep their own licences.
