# Street Race: a whole game in one addon

Drive through the gates, against the clock and a ghost, for a medal. It's the big example for **addon API 1.4** (Kerosene 0.15.0): markers on
the map, the game's own messages, 3D sound, handling, nitro, a crowd, a photo finish, a radio station and an app on the phone, all working
together. Every part is a small file of its own, so you can take the one you need.

There are no sounds, pictures or music to download: the addon makes them itself, with code you can read.

## Your first race, in five steps

1. **Build it.** Keep this folder inside the Kerosene source: it needs `include\kerosene_addon.h`, two folders up. Double-click `build.bat`. It makes `StreetRace.asi`. You need Visual Studio 2022 or newer (Community is free), or its
   Build Tools, with *Desktop development with C++*.
2. **Install it.** Copy `StreetRace.asi` into your mods folder, next to `Kerosene.asi`.
3. **Start the game**, or press **Insert** if it's running. The first time, it makes its sounds. That takes a few seconds.
4. **Go to the start.** Open Kerosene's menu: *Addons > Street Race > Start Race*. Then *Teleport > Locations > By Category > Street Race: Starts*, and
   choose *Beach Loop: Start*. You can also drive there: it's on your map.
5. **Race.** Close the menu. Get in the car that waits for you, stand still on the line and wait for *3, 2, 1, GO*. Drive through every gate. Beat the
   bronze time, and you've won a medal.

**Keys:** **N**, or **LB + X** on a pad, is nitro. Gates and near misses fill it. You can change it on the addon's page.

There are three tracks: **Beach Loop** (2.4 km), **Causeway Sprint** (3.5 km) and **Interstate Run** (8 km). Finish one, and next time you race
the ghost of your own best run.

## Make your own track

1. Get in a car and choose *Record a Track > Start Recording*.
2. Drive your route. Gates are placed as you go. The nitro key places an extra one.
3. At the end choose *Finish and Save*. It's on the *Tracks* page now.

A track is a small text file in `mods\Kerosene\addons\io.github.you.streetrace\tracks`. Send it to a friend, who puts it in the same folder.

## What to read, and in which order

Read `street_race.cpp` first, then `race.cpp`. After that, only what you need.

| File | What it teaches | Calls |
|---|---|---|
| `street_race.cpp` | how an addon starts, runs and stops | `kerosene_addon_init`, `register_tick`, `subscribe` |
| `kero.cpp` | **ask before you use a new call**, and tell the player why something doesn't work | `has_feature`, `KEROSENE_API_HAS` |
| `race.cpp` | the rules, as a few states, and one place that puts everything back | none, only `get_state` |
| `track.cpp` | gates you can't miss at 300 km/h, ghosts, safe text files | none: copy it into anything |
| `marks.cpp` | one marker that moves from gate to gate | `marker_add`, `marker_move`, `marker_look` |
| `messages.cpp` | the game's own text, and buttons to press | `game_show`, `game_poll`, `game_info` |
| `sounds.cpp` | sounds at a place, loops that move, a radio station | `sound_play_at`, `sound_move`, `radio_station_add` |
| `car.cpp` | spawning in a job, a plate, handling, revs, passing cars closely | `spawn_vehicle`, `vehicle_handling_set`, `game_value_get`, `world_list` |
| `people.cpp` | a crowd, arms that move, a pistol | `spawn_ped`, `spawn_budget`, `ped_bone_turn`, `weapon_give` |
| `screen.cpp` | widgets, a photo, a flash | `hud_create`, `screenshot`, `picture_value_set` |
| `hud_draw.cpp` | how the screen looks. It knows nothing about the race | `draw_gradient`, `draw_poly`, `world_to_screen` |
| `phone.cpp` | an app on the in-game phone | `phone_app_add` |
| `menu.cpp` | pages, saved switches, hotkeys | `add_toggle`, `item_set_saved`, `register_hotkey` |
| `share.cpp` | other addons and Lua mods can start a race and hear how it went | `publish`, `emit_event`, `call` |
| `recorder.cpp` | making a track by driving | `get_player_position`, through the tick |
| `synth.cpp`, `icons.cpp` | every sound, the song and the icons, made by code | none: copy them into anything |

## One race, through the files

1. *Start Race* in `menu.cpp` calls `race::start`. The state is now **ToStart**, and `marks.cpp` puts the start on the map.
2. You come near: `people.cpp` and `car.cpp` spawn the crowd and your car, each in a **job**, because making them takes many frames.
3. You stand on the line: **Countdown**. The starter's arm goes up (`people.cpp`), and `sounds.cpp` beeps.
4. GO: **Racing**. In every tick `race.cpp` looks at the way you moved since the last one. Did it go through the gate? Then it's the next gate's turn.
5. The last gate: **Finished**. `screen.cpp` takes the photo and shows the results, and `share.cpp` tells other addons.
6. Whatever ends the race, it ends in `race::stop`. That puts back everything the race changed.

## Change it yourself

From easy to hard. After each one: build, copy, **Insert**.

1. **Other colours.** The list at the top of `hud_draw.cpp`. The small icons have theirs in `icons.cpp`.
2. **Easier medals.** The numbers in the last lines of `tracks_built_in.cpp`. Silver is also how fast your first ghost drives.
3. **More nitro.** The rules at the top of `race.cpp`.
4. **Another car, another plate.** `kModel` and `kPlate` at the top of `car.cpp`.
5. **Your own song.** Put an MP3 in `sounds\radio` in the addon's folder (see above), and reload. Name it `00 My Song.mp3` and it plays first.
6. **A drift score.** Compare where the car looks with the way from `g_last` to `me` (`turnTo` does it). Then set `v.pop`, `v.pop_points` and `v.pop_age = 0`.
7. **Laps.** The hard one. Let `g_gate` start again at 0 and count the laps. A ghost then has a split for each gate of each lap: `loadGhost` must expect that many.
8. **A leaderboard addon.** A second addon that hears `streetrace.finished` with `subscribe_named` (see `share.h`) and keeps the times.

## Before you make your own addon from it

- Change the id in `street_race.cpp` (`io.github.you.streetrace`). Nobody else may have the same one.
- **Ask first.** Each 1.4 call is behind `can(...)`, or `KEROSENE_API_HAS` in `hud_draw.cpp`. Because of that this addon also runs on Kerosene 0.13.5, with fewer extras.
- **Put everything back in one place.** Kerosene takes back markers, sounds and handling when your addon stops, but not the cars and people you spawned.
- **After Turn Everything Off your numbers for markers and sounds mean nothing.** `onEvent` in `street_race.cpp` shows what to do.
- **Spawn only in a job**, and expect the world to have changed when it's done.

## When something doesn't work

- *Addons > Street Race > What Works Here* lists every part, and says why one doesn't work on your PC.
- `ViceHook.log` has the addon's own lines: search for `io.github.you.streetrace`.
- No sounds? Delete `sounds\made_1.txt` in the addon's folder and reload: they're made again.
- "Unresolved external" when you build: a function is declared in a `.h`, but no `.cpp` has it.

All the calls are explained in `docs\ADDONS.md` and on [kerosene.gg/docs/addons](https://kerosene.gg/docs/addons/). The addon has a test that drives whole races without
the game: `tests\street_race_test.cpp`. It expects the plate and the nitro as they are here, so it complains when you change those.
