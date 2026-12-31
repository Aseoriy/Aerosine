# Kerosene addons

> **Addon API 1.4**, in Kerosene 0.15.0 and later, is the current one. New in 1.4:
> [a car's handling](#a-cars-handling-api-14), [plates and siren traffic](#plates-and-siren-traffic-api-14),
> [markers on the game's map](#markers-on-the-games-map-api-14),
> [the game's own messages](#the-games-own-messages-api-14) such as hints and pop-ups,
> [sounds](#sounds-in-the-world-api-14) and [radio stations](#radio-stations-of-your-own-api-14),
> [everything in the world](#everything-in-the-world-and-whose-it-is-api-14), [the picture](#the-picture-over-any-weather-api-14),
> [bodies and bones](#bodies-and-bones-api-14), [clothes](#what-people-wear-api-14),
> [live game values](#live-game-values-api-14), [apps on the in-game phone](#apps-on-the-in-game-phone-api-14),
> [weapons](#weapons-api-14), [screenshots](#screenshots-api-14), [gradients and parts of a picture](#gradients-and-parts-of-a-picture-api-14),
> [three more events](#three-new-events-api-14),
> [the game's folder and a shared tools folder](#finding-folders-api-14), and
> [asking whether something works here](#does-it-work-here-api-14). New in 1.3:
> [the Workshop](#the-workshop-api-13), [drawing on the screen](#drawing-on-the-screen-hud-widgets-api-13),
> [hotkeys and input](#hotkeys-and-input-api-13), [the game's events and named events](#events) between addons,
> ViceHook plugins and Lua mods, and [services and dependencies](#services-and-dependencies-api-13): addons that offer
> functions to others and need each other. [What each version added](#api-versions).

An **addon** adds its own pages and options to Kerosene's menu. It's a separate `.asi` file, made by you or someone
else, that sits next to `Kerosene.asi`; its pages show under **Addons** on the main menu (above Settings, once an addon
is loaded), beside Kerosene's own. Addons work in Kerosene 0.10.0 and later: an addon asks for the oldest API it needs,
and every newer Kerosene runs it. The addon API, its examples
and its test are by [NaVAWU](https://github.com/NaVAWU) ([pull request #30](https://github.com/ACDevkit/Kerosene/pull/30));
spawning vehicles and peds through Kerosene (API 1.2) is by [Kyuhl](https://github.com/Kyuhl)
([pull request #102](https://github.com/ACDevkit/Kerosene/pull/102)).

This page has three parts: [using addons](#using-addons) (installing one, switching it on and off),
[making one](#make-your-first-addon) (a complete first addon in a few minutes, then the common building blocks), and
[how it works](#how-it-works) with the full reference. For Kerosene itself, see the [README](../README.md).

> **Only install addons you trust.** An addon is native code running inside the game, like any other plugin in your mods
> folder. Kerosene catches an addon that crashes and switches it off, but it can't stop an addon that sets out to do harm.

## Using addons

### Install an addon

The easiest way: **Main Menu > Workshop > Addons** installs, updates and removes the addons on
[kerosene.gg/workshop](https://kerosene.gg/workshop/) for you; only releases the Kerosene team checked and that scanned
clean are listed there ([WORKSHOP.md](WORKSHOP.md)). By hand:

1. Copy the addon's `.asi` file into your **mods folder**, next to `Kerosene.asi` and `ViceHook.dll`:
   - VIctory, foxhound and Ocean Drive: `%LOCALAPPDATA%\victory\mods`
   - darner: `%LOCALAPPDATA%\darner\mods`
   - larp (CNF), GIMZZY's build, larp-amd and larp-more-better: the `mods` folder in larp's own folder
   - Nerr: `Nerr-Windows-x64\runtime\mods` (not Nerr's `runtime\mods\Menyoo` folder)
   - Vodka and vodka-rdna: the `mods` folder beside `vodka.exe`
   - SHADDER: `engine\mods` in SHADDER's folder (beside its `worldsmith.dll`)
   - MiniXS: `%LOCALAPPDATA%\larp\mods`
2. Start the game, or press **Insert** in game (ViceHook's reload key, unless you moved it in Kerosene's Settings > Hotkeys >
   Reload Plugins): ViceHook reloads every plugin, the new one included. (ViceHook only
   loads plugins at those two moments, so a file copied in while the game runs waits until then.)
3. Open the menu and go to **Addons**. Each addon is listed by name: select it to open its pages. A corner message
   (*Addon loaded: ...*) also says when one starts.

Some addons need another addon to work (a library, or the addon they add to). The Workshop installs what's needed
along with them; by hand, install that one too: the addon's own page says which, and until it's there the addon waits
(*Addon Settings* says what for). To remove an addon, delete its `.asi`. Whatever it saved is in `mods\Kerosene\addons\<its id>\`: delete that folder too
to forget its settings. Updating Kerosene (with `install.bat` or by hand) leaves your addons and their folders alone.

### Addon Settings

**Settings > Advanced > Addon Settings** has everything about addons. Your choices are saved in `Kerosene\settings.ini`.

| Row | What it does |
|---|---|
| **Addons Enabled** | Master switch. Off: every addon is stopped, and none is started |
| **Save Addon Values** | Lets addons remember their settings between sessions (in their folder under `mods\Kerosene\addons`). Off: every addon starts from its own defaults |
| **Rescan Addons** | Looks for new addons now (Kerosene also looks at start, after 5 and 30 seconds, then every 2 minutes) |
| **Limits** | How much one addon may use: jobs, items, pages, events, notifications, log lines, list entries, spawned entities, HUD widgets, pictures, hotkeys, services. Since 0.15.0 also one addon's share of the vehicles, peds, moved bones, phone tiles, text labels, map markers, changed cars, sounds, radio stations, picture values, marked things, changed bodies, changed clothes, game values, weapon changes and weapons in the wheel |
| **Addon Sound Volume** | (0.15.0) How loud the sounds that addons play in the world and their radio stations are |
| **Shared Limits** | (0.15.0) What all addons share: how much of it is used, and by which addon. The numbers change while you look |
| **Addon Details** | (0.15.0) What each addon is changing right now: what Kerosene would undo, its HUD widgets, and what it spawned. *(1 covered)* means something else changed the same thing later, so that shows instead. Also the last row of *Addons* |
| **Fault Limit**, **Fault Window** | How many crashes, in how many seconds, switch an addon off (3 in 30 s) |
| **Slow Callback Warning** | Writes a line to `ViceHook.log` when an addon takes longer than this (5 ms). Jobs aren't timed: they may wait for the game |
| one row per addon | Switches it on or off. **Status** below it says *Active*, *Off*, *Waiting* (something it needs isn't running), *Faulted* (switched off after crashing), *Failed* (it refused to start) or *Gone* (its file was unloaded). **Waiting** says what it waits for (*Needs Wallet, which is switched off*), and **Get ...** opens the Workshop page of an addon it needs that you don't have. **Requires** lists what it needs and what's here; **Services**, what it offers other addons and how often each was called; **Last error**, what went wrong |

An addon you switch off stays off, even after a restart, until you switch it on again. Switching it on starts it
fresh. Switching off an addon that others need stops those first (you're told which), and switching it on brings
them back too. *Settings > Turn Everything Off* tells addons to switch their effects off too.

An addon's on-screen widgets are placed in **Settings > HUD Widgets**, and its hotkeys are in **Settings > Hotkeys >
Addon Hotkeys**: press a row, then the key you want (Ctrl, Alt or Shift too) or hold one pad button and press another;
Esc leaves it with none, Right puts the addon's own back. A key or pad combo is never shared: Kerosene refuses one that's
already Kerosene's, a Key Binding's or another addon's, and says whose it is.

### If an addon doesn't show up

Open `ViceHook.log` (next to `ViceHook.dll`) and look for lines starting with `addon `.

| You see | Meaning |
|---|---|
| nothing | The file isn't in the same folder as `Kerosene.asi`, the game hasn't been restarted (or **Insert** pressed) since you copied it, it's a 32-bit build, or it isn't a Kerosene addon (it doesn't export `kerosene_addon_info` and `kerosene_addon_init`) |
| `exports kerosene_addon_init but not kerosene_addon_info` | The addon is broken: the second export is missing (in C++ both must be inside `extern "C"`) |
| `rejected` | It was made for an addon API this Kerosene doesn't have, its `id` is empty or invalid, or another loaded addon already uses that id |
| `found, switched off` | You (or the master switch) switched it off: switch it on in *Addon Settings* |
| `kerosene_addon_init returned N, so it is switched off` | It refused to start (or crashed while starting): *Addon Settings* shows it as *Failed* |
| `loaded, N page(s)` | It works; its pages are under **Addons** |
| `faulted in <call> (access violation)` | It crashed in that call; three crashes in 30 seconds switch it off |
| `took ... ms` | One of its calls was slow (the addon keeps running) |
| `the limit for ... is reached` | It asked for more than *Addon Settings > Limits* allows (that call failed; the addon keeps running) |
| `its share of ... is used up`, `no ... left for addons` | (0.15.0) It asked for more vehicles, peds, moved bones, phone tiles, text labels, map markers, changed cars, changed bodies, changed clothes, game values or anything else that's shared than its share, or all addons together have used them up; the line has the numbers. That call failed; the addon keeps running. *Addon Settings > Shared Limits* shows who has them |
| `hotkey ... starts with no key` | Its default key was already taken (by Kerosene, ViceHook, the emulator, a Key Binding or another addon) or can't be a hotkey: give it one in *Settings > Hotkeys > Addon Hotkeys* |
| `requires: ...` | The addons it needs (`KEROSENE_ADDON_REQUIRES`): they start first |
| `waiting. Needs ...` | It waits for another addon: not installed, switched off, too old, or waiting itself. It starts by itself once that's there; *Addon Settings* has a row to get it from the Workshop |
| `stopped, as ... is switched off` | An addon it needs stopped, so it did too; it starts again when that one's back |
| `call ...: no running addon offers it` | It called a service nobody offers (said once): an addon it uses is missing or off |
| `too many new ...: KEROSENE_LIMIT` | (0.15.0) It showed messages, played sounds, added stations or changed clothes too fast (that call failed; the addon keeps running) |
| `vehicle_plate_set was refused` | (0.15.0) It set a plate too late: only the first second after the car is made works |
| `has_feature: this Kerosene has nothing called ...` | (0.15.0) That name has a typing mistake, or it's from a newer Kerosene |
| `asked for mission events` | It listens for story missions: while it does, ViceHook looks for them every few seconds, which can show as a short hitch (the next line, `the mission check took ... ms`, says how long) |

## Try the examples

The Kerosene source has four examples in `examples\`, and a test addon. Each folder has a `build.bat`: double-click it and it builds
the `.asi` next to it. You need the same as for building Kerosene: Visual Studio 2022 or newer (Community is free) or
the Build Tools, with the **Desktop development with C++** workload. Then install the `.asi` as above.

- **Example Addon** (`examples\example-addon`, builds `ExampleAddon.asi`): one of each kind of row, a counter that
  runs every frame, settings that are kept between sessions (change *Speed*, wait a moment, press **Insert**: it's still there),
  an **Events** page that lists what Kerosene tells it (spawn a car or teleport, then look), a car added to the
  Vehicle Spawner (*Example Addon: Examples > buffalo*), a **Spawning** page (Kerosene 0.12.1 and later) that spawns a
  car, a ped and a prop in front of you and deletes them again, its counter on the screen as a HUD widget (Kerosene 0.13.5
  and later: *Settings > HUD Widgets* places it), two hotkeys (**Ctrl+K** or **LB + Y** pauses the counter; *Reset the
  Counter* waits for you to give it a key, in *Settings > Hotkeys > Addon Hotkeys* or on its own page), *Type a Name on
  Screen*, a typing box in the widget that keeps the keyboard from the game until Enter or Esc, and **More > Crash This Addon**, which crashes it on purpose:
  the third crash within 30 seconds switches it off, and *Addon Settings* shows the error and switches it back on.
- **Chaos Addon** (`examples\chaos-addon`, builds `ChaosAddon.asi`): while **Chaos Mod** is on, a random effect hits
  you every 30 seconds (low or zero gravity, slow motion or fast forward, a launch into the air, an explosion ahead,
  midnight or noon, invisibility, a full heal or low health); most last a short while and undo themselves. A bar at
  the top of the screen counts down to the next one. You can pick which effects are in, change the timing, or fire one
  by hand. *Turn Everything Off* stops it. Meant for offline story mode. It's the example of an addon that changes the
  game itself, so it builds against the ViceHook SDK that ships with Kerosene in `sdk\vicehook`.
- **[Street Race](../examples/street-race/README.md)** (`examples\street-race`, builds `StreetRace.asi`; made for Kerosene 0.15.0, and runs with fewer extras from 0.13.5): a whole game, and the example of
  API 1.4. Drive through the gates against the clock and a ghost, for a medal. It uses markers, the game's messages, 3D sound, a radio station, handling, live game
  values, a crowd, a phone app, a photo finish and gradients together, and asks before each new call. **Works in game** (Vodka). Every part is a small file you can copy, its sounds,
  music and icons are made by code, and you can record tracks of your own. Its `README.md` says which file teaches what, and has things to try, from easy to hard.
- **API Test** (`examples\api-test-addon`, builds `APITest.asi`, `APITestPartner.asi` and three small addons for older APIs; Kerosene 0.13.5 and later):
  not an example to copy, but a test of the addon API (1.3, and 1.4 where Kerosene has it) to its limits. Install all five, then *Addons > API Test > Run All
  Automatic Tests*: in a few seconds it checks every call with good and bad arguments, that addons built for API 1.1, 1.2 and 1.3 still work, each limit, JSON, named events
  between the two addons (in order, never twice, a flood counted at the other end) and a widget's drawing, and writes
  every result to `Kerosene\addons\kerosene.apitest\results.txt` (failures are listed on its *Failures* page). Its other
  pages are for what only you can do: *Game Events* ticks off each event as it arrives (die, get into a car, get a
  wanted level...), *Drawing* has widgets with every drawing call, markers in the world and one you click, *Hotkeys and
  Input* shows keys, typing, the pad and the mouse live and keeps them from the game on request, *Named Events* lists
  what other addons, plugins and Lua mods send, and *Stress* draws up to 20,000 shapes a frame, floods events and churns
  hotkeys, widgets and pictures while showing the frame time. Its partner is a small library too, so it tests
  services and dependencies with it (calls, faults, an interface, services coming and going), and its *Services* page
  is for switching the partner off and on. *Undo Test* (Kerosene 0.15.0) changes one of everything in the game, so you can stop the
  addon and see it all go back, *Cars and Markers* tries handling, plates, siren traffic and map markers one at a time, *Game Messages* shows each of the game's own messages, and *Sound, World and Picture*, *Bodies*, *Clothes*, *Live Game Values*, *Phone Apps*, *Weapons* and *Screenshots and Drawing* do the same for those calls. `examples\api-test-addon\README.md` has the checklist.
- **Wallet and Bounties** (`examples\library-addon`, builds `Wallet.asi` and `Bounties.asi`; Kerosene 0.13.5 and
  later): the example of addons building on each other. Wallet is a library: it keeps your cash and offers it to every
  addon as services, an event and an interface, with a header (`wallet.h`) for the addons that use it. Bounties needs
  Wallet (`KEROSENE_ADDON_REQUIRES`): lose the police and it pays you through Wallet, *Buy a Snack* spends. Switch
  Wallet off and Bounties stops with it; take `Wallet.asi` out and Bounties waits and says why.

## Make your first addon

An addon is written in C++ or C (or any language that makes a 64-bit Windows DLL with plain C exports). Do you want to use Lua? See
[Can I use Lua?](#can-i-use-lua) first.

### 1. Write it

You need one file from Kerosene: `include\kerosene_addon.h`. Make a folder with a copy of it and a file `hello.cpp`:

```cpp
#include "kerosene_addon.h"

#include <stdio.h>

static const KeroseneApiV1* g_api;
static int g_count;

static void onPress(void*) {
    char text[64];
    snprintf(text, sizeof text, "Pressed %d time(s)", ++g_count);
    g_api->notify(g_api->context, text);
}

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 0;  // the oldest addon API this needs: 1.0 (so it loads on every Kerosene since 0.10.0)
    snprintf(out->id, sizeof out->id, "example.hello");
    snprintf(out->name, sizeof out->name, "Hello");
    snprintf(out->version, sizeof out->version, "1.0");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;
    g_api = api;
    const KeroMenu page = api->menu_create(api->context, "Hello");
    api->add_action(api->context, page, "Press Me", "Shows a message.", onPress, nullptr);
    return KEROSENE_OK;
}
}
```

That is a whole addon. `kerosene_addon_info` says who it is (the `id` must be yours alone, for example
`io.github.you.hello`), and `kerosene_addon_init` builds its page: the first page an addon makes is its entry under
**Addons**.

### 2. Build it

Open the **x64 Native Tools Command Prompt for VS** (in the Start menu), go to your folder (for example `cd /d C:\hello`) and run:

    cl /nologo /std:c++17 /O2 /EHsc /MT /LD hello.cpp /Fe:Hello.asi /link /NOLOGO

This makes `Hello.asi`, a 64-bit DLL. `/MT` puts the C runtime inside it, so players don't need to install anything.
Easier still: copy `examples\example-addon\build.bat` into your folder and replace `example_addon` and `ExampleAddon`
in it with your own names (`hello`, `Hello`); then double-clicking it builds your addon. The addon links to nothing from
Kerosene or ViceHook: the header is all it needs. Any compiler that makes a 64-bit Windows DLL works, and so does C.

### 3. Run it

Copy `Hello.asi` next to `Kerosene.asi`, start the game (or press **Insert**), and open **Addons > Hello > Press Me**.
While you work on it, change the code, build, and press **Insert** in game to load the new version.

### 4. Add more

Every call takes `api->context` first (`c` below). Rows take a function Kerosene calls when the row is used, and a
`user` pointer it passes back to that function. Kerosene keeps the value of a switch, number or list itself and calls
your function whenever it changes, so your function only has to react.

These rows use calls up to API 1.3, so first change `out->abi_minor = 0;` to `out->abi_minor = 3;` in `kerosene_addon_info`. Your addon then
needs Kerosene 0.13.5 or newer. An older one doesn't start it and says so in its log; without the change it would crash there.

The functions go at the top of your file, below `g_api`:

```cpp
static bool g_glow;
static int g_power = 3, g_mode;
static double g_seconds;

static void onGlow(void*, int32_t on) { g_glow = on != 0; }
static void onPower(void*, int32_t v) { g_power = v; }
static void onMode(void*, int32_t i) { g_mode = i; }
static void showTime(void*, char* out, uint32_t cap) { snprintf(out, cap, "%.0f s", g_seconds); }
static void onTick(void*, double dt) { g_seconds += dt; }        // every frame: quick work only, never WAIT
static void spawnThings(void*) { /* natives and WAIT are fine here */ }
static void onSpawnPress(void*) { g_api->post_job(g_api->context, "Spawning things", spawnThings, nullptr); }
static void onEffectsOff(void*, const KeroEventV1*) { g_glow = false; }
static void onDied(void*, const KeroEventV1*) { g_power = 1; }
static int32_t getPower(void*, const KeroCallV1* call) {          // a service: other addons call it (API 1.3)
    char reply[32];
    snprintf(reply, sizeof reply, "{\"power\":%d}", g_power);
    return g_api->call_reply(g_api->context, call, reply);
}
static void onMultiplayer(void*, const KeroEventV1* e) {          // "multiplayer.joined", "multiplayer.left", ...
    const KeroNamedEventV1* n = static_cast<const KeroNamedEventV1*>(e->data);
    char who[64];
    if (g_api->json_get(g_api->context, n->json, "name", who, sizeof who) == KEROSENE_JSON_STRING)
        g_api->notify(g_api->context, who);
}
```

and the rows go in `kerosene_addon_init`, in place of its `menu_create` and `add_action` lines (keep `g_api = api;` above them and
`return KEROSENE_OK;` below):

```cpp
void* c = api->context;
const KeroMenu page = api->menu_create(c, "My Addon");

// A switch (starts off).
api->add_toggle(c, page, "Glow", "Makes things glow.", 0, onGlow, nullptr);

// A number from 1 to 10 in steps of 1, shown as "3 x", kept between sessions.
const KeroItem power = api->add_int(c, page, "Power", "How strong.", 3, 1, 10, 1, "%d x", onPower, nullptr);
api->item_set_saved(c, power, 1);

// A list of choices.
static const char* const kModes[] = {"Calm", "Wild"};
api->add_list(c, page, "Mode", "Pick one.", kModes, 2, 0, onMode, nullptr);

// A button whose work has to wait for the game (loading a model, spawning): it runs as a job on Kerosene's worker.
api->add_action(c, page, "Spawn Things", "Spawns things.", onSpawnPress, nullptr);

// A second page, linked from the first, with a heading and a row of live text (keep that function fast: it runs
// every frame while the row is on screen).
const KeroMenu more = api->menu_create(c, "More");
api->add_link(c, page, "More", "Everything else.", more);
api->add_header(c, more, "Status");
api->add_info(c, more, "Running For", "How long the addon has run.", showTime, nullptr);

// A function that runs every frame.
api->register_tick(c, onTick, nullptr);

// Be told when the player uses Settings > Turn Everything Off, or when the player dies (API 1.3).
api->subscribe(c, KEROSENE_EVENT_EFFECTS_OFF, onEffectsOff, nullptr);
api->subscribe(c, KEROSENE_EVENT_PLAYER_DIED, onDied, nullptr);

// Talk to other addons (API 1.3): send a named event with JSON, and listen for theirs.
api->emit_event(c, "myaddon.score", "{\"points\":10}");
api->subscribe_named(c, "multiplayer.*", onMultiplayer, nullptr);

// Offer a service to other addons, and call another addon's (API 1.3). An addon you can't do without goes in
// KEROSENE_ADDON_REQUIRES, at file scope: then it's running here already.
api->publish(c, "myaddon.power", getPower, nullptr);
api->call(c, "scores.add", "{\"points\":10}", nullptr);

// Add a car to Kerosene's Vehicle Spawner: it shows under "<your addon's name>: My Cars".
api->add_data(c, KEROSENE_DATA_VEHICLE, "My Cars", "buffalo", 0);
```

To change the game itself, call natives from the ViceHook SDK (`sdk\vicehook\inc\natives.h`, as Chaos Addon does) in
your tick or your jobs. `examples\example-addon\example_addon.cpp` uses nearly every call there is.

**The examples further down** also need these two lines at the top of your file. In them `g_api` is the `api` you kept in your init, and `ctx` is
`api->context`:

```cpp
#include <math.h>
#include <string.h>
```

### Tips for a good addon

- Pick an `id` that is yours alone, such as `io.github.you.name`, and never change it: it names your data folder and
  your saved values, and two addons with the same id can't both load.
- Keep your `.asi`'s file name the same from one version to the next: the [Workshop](WORKSHOP.md) installs your release
  zip as it's laid out (the `.asi` beside Kerosene.asi, data in `Kerosene\addons\<folder>\` or a folder of its own) and
  knows your addon by that file.
- Add `KEROSENE_ADDON_MANIFEST` (API 1.3) with the same id and version as `kerosene_addon_info`.
- Set `abi_minor` to the oldest API your addon can't do without: Kerosene refuses an addon built for a newer one than it
  has. Anything newer you use goes behind `KEROSENE_API_HAS(api, field)`, so the addon still loads on an older Kerosene
  and just leaves that part out (the Example Addon says 1.1 and shows its Spawning page only where `spawn_vehicle` is there).
- Keep your state in your own variables, and show a change you make from code with `item_set_*` (those calls don't
  call your function back).
- Quick work goes in the tick, anything that must `WAIT` in a job. Never `WAIT` in a tick or a row's function.
- Put anything that changes the game behind a switch that starts off, and switch it off on
  `KEROSENE_EVENT_EFFECTS_OFF`.
- Draw on the screen with HUD widgets (API 1.3): Kerosene hides them in clean recording mode and lets the player place
  them. Anything you draw another way should draw nothing while `get_state` says clean recording mode is on.
- Give the player hotkeys with `register_hotkey` (API 1.3) rather than reading a fixed key: they can change it, and
  it can't collide with anything else. A default that's taken leaves your hotkey with no key, so show its current
  name (`hotkey_get_info`) rather than writing "Ctrl+R" into your text.
- Start your named events' names with your addon's name (`"multiplayer.joined"`), write their JSON with `json_quote`,
  and add fields rather than change old ones, so addons built against an older version keep working.
- Subscribe to `KEROSENE_EVENT_MISSION_STARTED` / `_ENDED` only while you need them, and unsubscribe after: while
  anyone listens, ViceHook searches the game's scripts for the mission state every few seconds.
- If your addon can't work without another, say so with `KEROSENE_ADDON_REQUIRES` (API 1.3) rather than checking in
  your init: Kerosene starts that one first, tells the player what's missing (and the Workshop installs it with
  yours), and stops yours first when it stops. Use `has_addon` for one that's only nice to have.
- Making something others build on? Offer it as services (and an interface for speed), ship a header that describes
  them, and never change what a service name means ([Making a library others can count
  on](#making-a-library-others-can-count-on)).
- Write files only in your own data folder (`get_data_dir`), nowhere else in `mods\Kerosene`.
- Labels, descriptions and list options go through Kerosene's translation lookup like its own: with a language other
  than English, text that is exactly one of Kerosene's own strings ("Status", "Speed") shows translated, anything else
  as you wrote it.
- Don't build Kerosene's own source into an addon: a plugin that contains Kerosene's code is taken for a second copy of
  Kerosene and stopped. To make vehicles, peds or props, use the spawn calls (API 1.2) instead of a copy of its spawner.

### Can I use Lua?

Not for an addon itself. `kerosene_addon.h` is for compiled code, so Lua can't add rows to Kerosene's menu or use the calls on this page
directly.

A **Lua mod** is a different thing: a script that ViceHook runs, with its own functions (`vh.notify`, natives, sounds and more). It can work together
with Kerosene and its addons:

| A Lua mod can | With |
|---|---|
| hear what Kerosene and addons do | `vh.on("kerosene.teleported", ...)`: [Kerosene's own events](#vicehook-plugins-and-lua-mods), and any name an addon sends |
| tell addons something | `vh.emit("chat.message", {...})`: every addon that listens for that name gets it |
| use a function an addon offers, and get the answer | [`kerosene.call`](#from-vicehook-plugins-and-lua-mods) |
| ask for Kerosene's version, addons, services and folders | `kerosene.call` with `kerosene.version`, `kerosene.addons`, `kerosene.services` or (0.15.0) `kerosene.paths` |

To try it (Kerosene 0.15.0 or newer):

1. Get [ViceHook's own zip](https://github.com/0x000NULL/vicehook/releases) and unpack it. Its `ViceLua.asi` runs Lua mods, and Kerosene's zips don't have it. Put it in the mods folder, next to `Kerosene.asi`.
2. In the mods folder, make the folder `scripts\hello\` with a file `main.lua` in it (in Notepad, choose *All files* when you save, or it becomes `main.lua.txt`):

   ```lua
   vh.on("hello.version", function(name, v)
     if v.result == 0 then vh.notify("Kerosene " .. v.reply.kerosene .. " answers") end
   end)
   vh.on("kerosene.menu_opened", function()
     vh.emit("kerosene.call", {service = "kerosene.version", reply = "hello.version"})
   end)
   ```

3. Start the game and open Kerosene's menu. The version shows in the corner. If it doesn't, look for `ViceLua` in `ViceHook.log`.

Pages a Lua mod makes with `vh.page` only show in ViceMenu, not in Kerosene. For real rows in Kerosene's menu, make a small C++ addon that offers
the work as services, and call those from Lua.

## How it works

```
ViceHook loads your .asi        (game start, or Insert)
        |
Kerosene finds it               its module scan: plugins in Kerosene's folder that export kerosene_addon_info
        |                       and kerosene_addon_init (at start, after 5 s and 30 s, then every 2 minutes)
        v
kerosene_addon_info             your id, name, version and API version; checked (API, a valid id nobody else uses)
        |
        v
what it needs                   (1.3) KEROSENE_ADDON_REQUIRES: the addons it needs start first; it waits, saying
        |                       why, while one is missing, switched off or too old
        v
kerosene_addon_init(api)        you get the table of functions and build your pages; your first page is listed
        |                       under Addons
        v
running                         Kerosene draws your rows and keeps their values; on a change it calls your
        |                       function. Your tick runs every frame, jobs on the worker, events as they happen
        v
kerosene_addon_shutdown         when it's switched off or on Unload Kerosene (not at a plugin reload); switched on
                                again, init runs again
```

- **Who does what.** Kerosene owns the menu: it draws your pages with its own look and theme, handles keys and the pad,
  and remembers each row's value. Your addon owns its behaviour: Kerosene calls your functions and you do the work.
  Nothing on a page points into your addon's memory, so a page can change while it is open.
- **Where your code runs.** Every function Kerosene calls (`kerosene_addon_info` and `_init`, row functions, the tick,
  events) runs on Kerosene's menu fiber and must return quickly. A job runs on Kerosene's worker fiber, where
  it may `WAIT` for the game. Both are ViceHook script fibers, so natives can be called from either.
- **The guard.** Every call into an addon is guarded. A crash or exception is caught and logged, and the addon keeps
  running; the third one within 30 seconds switches it off and saves it as off, and the player is told. A slow call is
  logged but never stopped.
- **Limits.** Everything an addon can pile up is limited, and the player can change each limit in *Addon Settings >
  Limits*: pending jobs (8; addons together never take the last 8 of the worker's 32 places, which stay Kerosene's),
  rows shown on a page (128), pages (32), event subscriptions (32, named ones included), events waiting for delivery
  (64 of each type since 0.15.0, so a flood of one never costs another; named events 4 times that, at least 256), one notification per 400 ms and 40 log lines
  per 10 s, 2,000 list entries of each kind, 64 spawned entities alive at once, 16 HUD widgets, 256 pictures, 32
  hotkeys and 64 services. Calls into services nest at most 16 deep, with up to 1 MiB of JSON each way, and an addon
  lists at most 32 requirement lines. A call over a limit fails (it returns 0, `KEROSENE_LIMIT`, or `KEROSENE_QUEUE_FULL` for jobs and named
  events) and a line is logged once.
- **Shared limits (0.15.0).** Some things ViceHook or the game has only so many of, for all addons together. Each addon gets a
  share, so that one can't take them all:

  | | Addons are stopped at | One addon | In settings.ini |
  |---|---|---|---|
  | Spawned vehicles | 88, whoever spawned them (the game stops at 98) | 49 | `addon_share_vehicles` (1-88) |
  | Spawned peds | 110, whoever spawned them (the game stops at 120) | 60 | `addon_share_peds` (1-110) |
  | Moved, turned or resized bones | 64 | 32 | `addon_share_bones` (1-64) |
  | Phone tiles | 14 | 4 | `addon_share_tiles` (1-14) |
  | Text labels | 192 (ViceHook has 256) | 64 | `addon_share_labels` (8-192) |
  | Map markers | 128 | 32 | `addon_share_markers` (1-128) |
  | Changed cars (handling, siren traffic) | 32 (ViceHook can hold the weight of no more) | 16 | `addon_share_changed_cars` (1-32) |
  | Sounds playing | 64 | 16 | `addon_share_sounds` (1-64) |
  | Radio stations | 16 | 4 | `addon_share_stations` (1-16) |
  | Picture values | 192 (ViceHook has 256) | 32 | `addon_share_pictures` (1-192) |
  | Things marked as its own, besides what it spawned | 512 | 128 | `addon_share_owned` (8-512) |
  | Peds whose body shape is changed | 128 | 32 | `addon_share_bodies` (1-128) |
  | Changed clothes: a slot on a ped | 128 | 32 | `addon_share_worn` (1-128) |
  | Live game values held | 128 | 32 | `addon_share_values` (1-128) |
  | Changes to how weapons shoot: one number of one weapon | 128 | 32 | `addon_share_weapon_stats` (1-128) |
  | Weapons in the player's wheel | 16 | 4 | `addon_share_wheel_items` (1-16) |

  Past its share, or when all are used, a call returns `KEROSENE_LIMIT` at once: nothing changed, and a spawn's handle is zero. What
  you already have you can always set again. Delete or undo something and there's room again. The player can change the shares
  (*Addon Settings > Limits*), so handle `KEROSENE_LIMIT` rather than count on a number. The game's own messages have no share: all addons together can have 4 pop-ups up, one each, and one
  addon can show 8 new messages of each kind at once and 4 more a second. Screenshots have no share either: 2 of one addon and 6 of all can be on their way at once. A share is the most you may have, not a
  promise: several addons together can still use everything up, and cars and peds from Kerosene's menu and other mods count too. Vehicles and peds count towards Max Spawned Entities too (64 of
  all kinds). A changed car counts once, whatever you change on it, and a car or marker that's gone no longer counts. A ped's
  body counts once too, however many parts of it you change, and so does a bone that you turn, move and resize. Text labels can't be used by addons yet. `spawn_budget` tells how many vehicles, peds and objects you can
  still spawn.
- **Handles.** A page (`KeroMenu`) or row (`KeroItem`) handle is a number that is only valid for your addon, until it
  stops; build everything again in `kerosene_addon_init`. A removed row's handle isn't used again until your addon is
  stopped and started.
- **Going away.** Switching an addon off calls its `kerosene_addon_shutdown` and hides its pages; switching it on
  calls `kerosene_addon_init` again (`api->init_reason` is `KEROSENE_INIT_REENABLED`). If its file is unloaded,
  Kerosene notices within a second. Addons that need it stop first and come back with it (`KEROSENE_INIT_DEPENDENCY`),
  and on *Unload Kerosene* addons stop in the reverse order they started. A plugin reload (Insert, or a Workshop update) unloads
  everything at once: `kerosene_addon_shutdown` isn't called then, so save as you go. Don't call Kerosene from `DllMain`: when you want to stop, call `unregister_addon`.

### What Kerosene undoes

From 0.15.0 Kerosene keeps a list per addon of what it changed in the game through Kerosene. These calls make such
changes, all new in API 1.4:

- a car's handling (`vehicle_handling_set`),
- traffic that stops for a car (`vehicle_siren_traffic`),
- markers on the game's map (`marker_add`, `marker_add_entity`),
- the game's own messages (`game_show`),
- sounds (`sound_play_at`), radio stations and the station the car's radio is on (`radio_station_add`, `radio_station_tune`),
- what you marked as yours (`entity_owner_set`),
- the picture (`picture_value_set`, `picture_preset_set`),
- a ped's body and bones (`ped_body_set`, `ped_bone_turn`, `ped_bone_move`, `ped_bone_scale`),
- what a ped wears (`ped_worn_equip`, `ped_worn_remove`): their own clothes are back within a few seconds,
- live game values (`game_value_set`),
- apps on the phone (`phone_app_add`),
- how a weapon shoots (`weapon_stat_set`),
- weapons in the player's wheel (`wheel_item_add`).

Text labels are on the list too, but no call uses them yet. No call in API 1.3 or
older makes such changes.

- It's all undone when the addon stops, however that happens: switched off (by the player, or by Kerosene after it
  crashed too often: 3 times in 30 seconds unless the player changed it), removed, updated, or every plugin reloaded. After a
  single crash the addon runs on, and its changes stay.
- On *Turn Everything Off* it's undone too, just before `KEROSENE_EVENT_EFFECTS_OFF`, except your marks on what's yours. The addon goes on
  running, but the handles you had for markers, sounds, stations and phone apps are gone (`KEROSENE_BAD_HANDLE`): make new ones when you want them back.
- When two addons change the same thing (the grip of one car, or the objective line, say), the last one wins. When that one stops, the earlier one's
  value comes back, and after the last of them the game's own.
- **Not undone**: vehicles, peds and objects you spawned (they stay), a plate you set (it stays until the car is gone), weapons and
  ammo you gave (`weapon_give`, `weapon_ammo_set`), screenshots, money,
  teleports, and anything your addon does itself
  with natives or ViceHook. Undo those in `kerosene_addon_shutdown` and on `KEROSENE_EVENT_EFFECTS_OFF`. At a
  plugin reload neither comes, so they stay.
- **Limits.** ViceHook can only reset a whole car, and it doesn't know who set what: another plugin's own handling on that same
  car, or its own turn of that same bone, goes too. If the game changes a car's wheels while an addon holds its
  grip, Kerosene puts the car's own grip back on all wheels when the addon stops (still to check in game). If you're not in a car when the last radio tune ends, an earlier addon's tune isn't put back. While a mission has
  its own look on, an addon's picture preset is refused. Adding a radio station, or tuning to one, stops the game for 1 to 1.5
  seconds on ViceHook 0.29.2. ViceHook 0.31.0 fixed that; Kerosene 0.15.0 comes with 0.33.0, 0.15.5 with 0.38.0, 0.15.6 with 0.38.1. Aerosine 1.3.0 comes with 0.39.0.

*Addons > Addon Details* shows the player what your addon is changing now, so they can tell which addon is behind something odd.
What you change without Kerosene isn't there. *Settings > Advanced > Diagnostics > Export Diagnostic Log* has the list too, and ViceHook.log gets a line when
it's undone.

## Reference

The exact signature and limits of every call are in `include\kerosene_addon.h`.

### Exports

| Export | |
|---|---|
| `kerosene_addon_info` | Required. Fill in a unique `id` (letters, digits, `.`, `_` and `-`), a `name`, a `version`, and the API version you were built for |
| `kerosene_addon_init` | Required. Called on the menu fiber with the API table: build your pages here. Return `KEROSENE_OK`, or anything else to refuse to start |
| `kerosene_addon_shutdown` | Optional. Called before the addon is switched off or stopped, and on Unload Kerosene: undo what it changed in the game. Not called at a plugin reload, when Kerosene switches it off for crashing, after `unregister_addon` or when its file is unloaded |
| `kerosene_addon_manifest` | Optional (1.3). Made by `KEROSENE_ADDON_MANIFEST`: the id, name, version and API version, readable without running the addon ([the Workshop](#the-workshop-api-13)) |
| `kerosene_addon_requires` | Optional (1.3). Made by `KEROSENE_ADDON_REQUIRES`: the addons it needs, read before its init and by the Workshop ([services and dependencies](#services-and-dependencies-api-13)) |

### Calls

| Call | |
|---|---|
| `menu_create`, `menu_set_visible` | a page of yours; hide or show one (a hidden first page leaves you without an entry under Addons) |
| `add_action`, `add_toggle`, `add_int`, `add_float`, `add_list`, `add_link`, `add_info` | the rows: a button, a switch, numbers, a list of choices, a link to another of your pages, live text |
| `add_header` | a heading on a page (an empty label gives a separator line) |
| `add_text_input`, `item_set_text` | a row that opens a text prompt; your function gets what the player typed (up to 40 characters) |
| `item_set_label`, `item_set_description`, `item_set_badge` | change a row's text, or mark it EXP or N/A |
| `item_set_toggle`, `item_set_int`, `item_set_float`, `item_set_list` | change a row's value from code (your function isn't called). Past the row's range it stops at the end; NaN is refused with `KEROSENE_BAD_ARG` (0.15.0) |
| `item_set_visible`, `item_remove` | hide or remove a row |
| `menu_clear` | removes every row of a page at once: rebuild a list that changes (nearby peds, say) with it. Old row handles stop working |
| `item_set_saved` | keeps a row's value between sessions (see below) |
| `register_tick` | a function that runs every frame (one per addon; null removes it) |
| `post_job` | runs a function on the worker fiber, where it may `WAIT` |
| `subscribe`, `unsubscribe` | events: Kerosene's and the game's (see below) |
| `emit_event`, `subscribe_named` | (1.3) named events with JSON, between addons and with ViceHook plugins and Lua mods (see below) |
| `json_get`, `json_quote` | (1.3) one value out of JSON by its path (`"players.0.name"`); text quoted for JSON |
| `publish`, `unpublish`, `call`, `call_reply` | (1.3) services: a function of yours other addons call by name, with JSON in and out; calling another's (see below) |
| `publish_interface`, `get_interface` | (1.3) a table of functions offered under a name, for calls without JSON |
| `has_addon`, `addon_info`, `service_info` | (1.3) whether an addon matching a requirement runs; an addon's state and version; whose a service is |
| `get_state` | flags: `KEROSENE_STATE_MENU_OPEN`, `KEROSENE_STATE_CLEAN_MODE`, `KEROSENE_STATE_HIDDEN_FROM_CAPTURE` |
| `get_data_dir` | your own folder, `mods\Kerosene\addons\<id>\`, made if missing: keep your files there |
| `get_game_dir`, `get_tools_dir` | (1.4) the game's root folder (holding `data\ttdb\ui\ttdb_ui.ttpf`), and `mods\Kerosene\tools\` for shared optional external tools (`ffmpeg`, `yt-dlp`) (see below) |
| `has_feature` | (1.4) whether something works on this PC, and the reason for the player when it doesn't (see below) |
| `add_data`, `add_location` | add a vehicle, ped, scenario or location to Kerosene's lists (see below) |
| `notify`, `log` | a corner message; a line in `ViceHook.log`, tagged with your id |
| `spawn_vehicle`, `spawn_ped`, `spawn_object` | (1.2) make a vehicle, ped or prop through Kerosene's own spawner, from inside one of your jobs (see below) |
| `delete_spawned` | (1.2) delete something your spawn calls made, from anywhere |
| `vehicle_handling_get`, `vehicle_handling_set`, `vehicle_handling_reset` | (1.4) one car's weight, grip, brakes, steering and gears: read, change, take your change back (see below) |
| `vehicle_plate_get`, `vehicle_plate_set` | (1.4) a car's license plate: read it; set it, only in the first second after the car is made (see below) |
| `vehicle_siren_traffic` | (1.4) traffic stops for a car as if its siren were on (see below) |
| `marker_add`, `marker_add_entity` | (1.4) a marker on the game's own map and minimap, at a place or on a vehicle or ped (see below) |
| `marker_move`, `marker_look`, `marker_remove` | (1.4) put it somewhere else; its icon, color and size; take it off the map |
| `game_show`, `game_hide` | (1.4) the game's own messages: an objective, hint, subtitle, notice, button prompt or pop-up; take one down (see below) |
| `game_poll`, `game_info` | (1.4) whether it's still up, and which button the player pressed; more about it, and what the objective line says |
| `sound_play_at`, `sound_stop` | (1.4) a sound file of yours, at a place in the world or on a car, ped or object; stop it (see below) |
| `sound_move`, `sound_volume`, `sound_is_playing` | (1.4) while it plays: somewhere else, louder or softer; whether it still does |
| `radio_station_add`, `radio_station_remove` | (1.4) a folder of songs as a station of the car's radio; take it away (see below) |
| `radio_station_tune`, `radio_station_now` | (1.4) put the player's car on a station; the one it's on |
| `world_list` | (1.4) the peds, vehicles, objects or pickups that are loaded, the nearest first (see below) |
| `entity_owner_get`, `entity_owner_set` | (1.4) which mod something belongs to; mark it as yours |
| `spawn_budget` | (1.4) how many more vehicles, peds or objects you can spawn now |
| `picture_value_get`, `picture_value_set`, `picture_value_clear` | (1.4) one number of the picture, such as the exposure, over any weather (see below) |
| `picture_preset_set`, `picture_preset_clear`, `picture_preset_state` | (1.4) one of the game's own looks, faded in; whether it's on |
| `ped_body_get`, `ped_body_set`, `ped_body_clear`, `ped_body_info` | (1.4) the shape of a ped's body, 36 parts by name: read, change, take your change back; list the parts (see below) |
| `ped_bone_turn`, `ped_bone_move`, `ped_bone_scale`, `ped_bone_clear` | (1.4) turn, move or resize one bone of a ped; take your change back (see below) |
| `ped_worn_list` | (1.4) what a ped wears, piece by piece, each with its slot: `"hats"`, `"jackets"` (see below) |
| `ped_worn_equip`, `ped_worn_remove`, `ped_worn_clear` | (1.4) put a piece on a ped; take one off; give the ped its own clothes back |
| `game_value_get`, `game_value_set`, `game_value_clear`, `game_value_info` | (1.4) live values of the game by name, such as engine revs, gears and snow: read, hold, let go; list them (see below) |
| `phone_app_add`, `phone_app_remove` | (1.4) an app on the in-game phone, with its tile, name, screen and buttons; take it away (see below) |
| `phone_app_open`, `phone_app_close`, `phone_app_redraw` | (1.4) open it without its tile; close it; draw it again now |
| `phone_is_open` | (1.4) whether the phone is open, and with an app of yours |
| `weapon_find` | (1.4) a weapon's number by its name, for the other weapon calls (see below) |
| `weapon_give`, `weapon_list` | (1.4) give a ped a weapon, from inside one of your jobs; list the weapons on its body, with their ammo |
| `weapon_ammo_get`, `weapon_ammo_set` | (1.4) the ammo of one weapon: read it, change it |
| `weapon_stat_get`, `weapon_stat_set`, `weapon_stat_clear` | (1.4) how a weapon shoots, for everyone who holds one: read, change, take your change back |
| `wheel_item_add`, `wheel_item_remove` | (1.4) a weapon in the player's wheel while your addon runs, from inside one of your jobs; take it out |
| `screenshot`, `screenshot_state` | (1.4) save the next frame as a PNG; whether the file is there yet (see below) |
| `model_key`, `model_kind` | (1.2) a model name's 64-bit key; whether a key is a vehicle, ped or object model |
| `get_player_position` | (1.2) where the ped you control stands, and its heading |
| `get_workshop_info` | (1.3) what the Workshop knows about your addon: installed by it, listed, an update out or ready, taken off (see below) |
| `open_workshop_page` | (1.3) opens the menu on a Workshop item's page: yours, or another (a theme made for your addon) |
| `hud_create`, `hud_remove` | (1.3) a HUD widget: your drawing on the screen, in a box the player places (see below) |
| `hud_set_visible`, `hud_set_size`, `hud_redraw`, `hud_get_info` | (1.3) your own show and hide, a new box size, draw again now, where the player put it |
| `draw_rect`, `draw_box`, `draw_line`, `draw_lines`, `draw_poly`, `draw_circle`, `draw_arc` | (1.3) shapes, inside a widget's draw function |
| `draw_text`, `draw_text_ex`, `measure_text` | (1.3) text in eight fonts or your own: alignment, wrapping, "...", shadow, outline |
| `draw_image`, `draw_image_glow`, `clip_begin`, `clip_end`, `world_to_screen` | (1.3) pictures, glows, clipping (a round minimap), a world point on the screen |
| `draw_gradient`, `draw_image_part` | (1.4) a rectangle that fades from one color to another; a part of a picture (see below) |
| `texture_load`, `texture_create`, `texture_update`, `texture_size`, `texture_release`, `font_load` | (1.3) pictures from files or from pixels, and fonts of pictures |
| `register_hotkey`, `hotkey_remove` | (1.3) a hotkey: a key (with Ctrl, Alt, Shift) or a pad combo the player can change in Settings > Hotkeys (see below) |
| `hotkey_state`, `hotkey_set_enabled`, `hotkey_get_info`, `add_hotkey_row` | (1.3) poll it instead of a callback, pause it, its key and its name now ("Ctrl+K", "RB + Y"), a row on your page that changes it |
| `key_state`, `key_modifiers`, `text_typed` | (1.3) any key: held, pressed, released, repeating; Ctrl / Alt / Shift; what was typed, in the player's keyboard layout |
| `pad_state`, `mouse_state`, `mouse_in_hud` | (1.3) the pad (buttons, sticks, triggers, which kind), the mouse (pointer, movement, buttons, wheel), the pointer in one of your widgets |
| `input_capture`, `block_key` | (1.3) keep the keyboard, the pad or the mouse from the game while your own screen is open; keep one key from it |
| `input_name` | (1.3) a key, combination, pad combo or pad button as text, for your prompts |
| `unregister_addon` | stop being called, now |

A number's `fmt` is one printf conversion (`%d` or `%i`; for a float `%f`, `%g` or `%e`) with flags, a width and a
precision of up to two digits each, and any text or `%%` around it: `"%d s"`, `"%d%%"`, `"x%.1f"`. Anything else shows
as `%d` / `%.2f`. Text is cut at fixed lengths: ids 64 characters, labels and list options 96, descriptions 512, typed
text 128; a list has at most 128 options. A page takes 4,096 rows between two `menu_clear` calls, removed ones included.

### Changing rows later

Every `add_*` call gives back the row's handle. Keep it, and you can change that row whenever you like:

```cpp
static KeroItem g_speed, g_boost;  // in your init: g_speed = api->add_int(...); g_boost = api->add_toggle(...);

static void easyMode(void*) {  // a button
    void* c = g_api->context;
    g_api->item_set_int(c, g_speed, 1);  // your function for that row isn't called: change your own variable here too
    g_api->item_set_toggle(c, g_boost, 0);
    g_api->item_set_label(c, g_speed, "Speed (easy)");
    g_api->item_set_description(c, g_speed, "Easy mode keeps it low.");
    g_api->item_set_visible(c, g_boost, 0);  // hidden. 1 shows it again
}
```

`item_set_float` and `item_set_list` work the same way (a list takes the number of the choice, from 0). `item_remove` takes a row away for good, and
`menu_set_visible(ctx, menu, 0)` hides a whole page of yours. A row that's gone answers `KEROSENE_BAD_HANDLE`.

### Saved values

Call `item_set_saved(ctx, item, 1)` right after creating a switch, number, list or text row and Kerosene keeps its
value in `values.ini` in your data folder. Next session the saved value replaces the one you created the row with, and
your function is called with it on the next frame (not inside `kerosene_addon_init`). Rows are saved under
"page title/label", so give saved rows labels that are unique on their page and don't rename them. The player can turn
this off with *Addon Settings > Save Addon Values*; then every row starts from your own default.

### Vehicles, peds, scenarios, locations and themes

An addon can add models to the spawner and the model changer, scenarios to the NPC Inspector, places to Locations and
themes to *Settings > Appearance > Theme*, in two ways: files in its data folder (`mods\Kerosene\addons\<id>\`), or
`add_data` and `add_location` calls. The files use the same formats as Kerosene's own:

- `vehicles.txt` and `peds.txt`: `category|model name` or `category|model name|0xKEY`
- `scenarios.txt`: `Label|0xHASH` or `Label|scenario_name`
- `locations.txt`: `id|x|y|z|region|district|category|flags|name|area` (the format of Kerosene's own `locations.txt`).
  Ids are prefixed with your addon id, so they can't clash; `add_location` does the same from code.
- The two calls refuse what these files can't hold with `KEROSENE_BAD_ARG`: a name over 64 bytes, a category, region or
  district over 48, a `|` or a new line in one, a blank name, a line that would start with `#`, or a coordinate past 100,000.
- `themes\*.ini`: theme files as described in `themes\README.txt`, with their images next to them. They appear in
  *Settings > Appearance > Theme* as *`<addon name>: <theme name>`*; up to 50 per addon.

Models and places appear under the category *`<addon name>: <category>`* (*Other* when there is none), so they never
mix with Kerosene's own or replace them. Kerosene checks every added model like its own and hides the ones the game
rejects. A 4th column (a vehicle setup) is ignored in addon files. Everything an addon added goes away when it is
switched off or stops. At most 2,000 of each kind per addon (*Addon Settings > Limits > Max Data Entries*).

### Spawning vehicles, peds and props (API 1.2)

Kerosene 0.12.1 and later make vehicles, peds and props for an addon with its own spawner, the one its Vehicle Spawner,
Ped Spawner and Spawn by Hash use, so an addon doesn't need a copy of it (which Kerosene would stop as a second copy of
itself). Check `KEROSENE_API_HAS(api, spawn_vehicle)` first.

```cpp
static uint64_t g_car[2];  // the entity reference a spawn call hands back

static void spawnCar(void*) {  // a job: the spawn calls wait for the game
    void* c = g_api->context;
    float at[4];  // x, y, z and heading (radians)
    if (g_api->get_player_position(c, at) != KEROSENE_OK) return;
    const float x = at[0] - sinf(at[3]) * 7.f, y = at[1] + cosf(at[3]) * 7.f;  // 7 m ahead
    if (g_api->spawn_vehicle(c, g_api->model_key(c, "buffalo"), x, y, at[2], at[3], g_car) != KEROSENE_OK)
        g_api->notify(c, "Couldn't spawn it");
}
static void onSpawnCar(void*) { g_api->post_job(g_api->context, "Spawning a car", spawnCar, nullptr); }
static void onDeleteCar(void*) { g_api->delete_spawned(g_api->context, g_car); }  // no job needed
```

- **Only from a job.** `spawn_vehicle`, `spawn_ped` and `spawn_object` wait for the game, so they work only from inside a
  job you posted with `post_job`. Called from a tick, a row's function or an event they return `KEROSENE_NOT_IN_JOB` and
  do nothing. Each returns once the entity exists, or with `KEROSENE_ERROR` if the game wouldn't make it.
- **What you pass:** the model's 64-bit key (`model_key("buffalo")` gives it for a name; a name Kerosene's lists don't
  have is hashed the way the game hashes model names), a position in game coordinates and a heading in radians, GTA VI's
  unit: facing heading `h`, ahead is `(-sin h, cos h)`. A ped or prop is placed exactly where you say (find the ground
  yourself if you need to), and faces the heading. A key that isn't a model of that kind is refused with
  `KEROSENE_BAD_ARG` (see the log for why); `model_kind` tells you a key's kind first.
- **What you get:** the game's 16-byte entity reference in `out_handle` (`{a, b}`, the same as in
  `KeroEntitySpawnedV1`), zeroed when the call fails. Pass it to the game's natives if you build with the ViceHook SDK.
- **It's yours:** the entity is a mission entity, so the game doesn't despawn it. Kerosene's World > Clear Area removes
  a vehicle or ped like Kerosene's own spawns (not an object), and `delete_spawned` deletes it (when the game holds on to one it returns `KEROSENE_ERROR`, and since
  0.15.0 Kerosene keeps trying for 2 seconds; from anywhere, no job needed; only entities your own
  spawn calls made). Kerosene doesn't delete them when your addon stops.
- **Limit:** 64 of one addon's spawns alive at once (*Addon Settings > Limits > Max Spawned Entities*); deleted ones stop
  counting. Above it a spawn call returns `KEROSENE_LIMIT`. They keep counting when your addon is switched off and on, and
  since 0.15.0 you can still delete them then. Since 0.15.0 there's also a share for vehicles (49) and peds (60): see *Shared limits*.
- **Events:** other addons get `KEROSENE_EVENT_ENTITY_SPAWNED` for your vehicles and peds; your own addon isn't told (it
  has the handle, and a spawn can't set off another). There is no event for props.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has a car and a crowd, also when they come too late, in [`car.cpp`](../examples/street-race/car.cpp), [`people.cpp`](../examples/street-race/people.cpp).

### A car's handling (API 1.4)

**Works in game** (Vodka). Change how one car drives. Others of its model stay as they are. The car can be one you spawned, or one
an event gave you (`KEROSENE_EVENT_VEHICLE_ENTERED`). Ask `has_feature(ctx, "vehicle_handling", ...)` first, or check
`KEROSENE_API_HAS(api, vehicle_siren_traffic)`. No job is needed: these calls never wait.

| Field (`KEROSENE_HANDLING_` ...) | | You can set | A Banshee has |
|---|---|---|---|
| `MASS` | its weight in kg | 10 to 500000 | 1565 |
| `GRIP` | its tires' grip: lower slides more and stops later | 0.01 to 9 | 1 |
| `GRIP_BALANCE` | how the grip is split front to back | 0 to 1 | 0.5 |
| `BRAKES` | the brakes' strength | 0.01 to 9 | 0.45 |
| `BRAKE_BALANCE` | how the brakes are split front to back (needs ViceHook 0.30.0) | 0 to 1 | 0.58 |
| `HANDBRAKE` | the handbrake's strength | 0.01 to 9 | 0.5 |
| `STEERING` | how far the front wheels turn, in radians | 0.01 to 1.5 | 0.735 |
| `GEAR_COUNT` | how many gears it has, reverse included | no, only read | 7 |
| `GEAR(0)` | reverse | -50 to -0.05 | -3.06 |
| `GEAR(1)` up to the gear count less 1 | the other gears: a higher ratio pulls harder and runs out of revs sooner | 0.05 to 50 | 0.58 in top gear |

Cars differ, so set **a factor of the car's own value**, not a fixed number. `vehicle_handling_get` gives two: `now`, what the car has now,
whoever set it, and `own`, what it had before any addon changed it. Use `own`: a factor of `now` adds up with your own last value and
with other addons'. Give `NULL` for the one you don't need.

```cpp
static uint64_t g_ride[2];  // from spawn_vehicle, or KeroVehicleEventV1's vehicle

static void onWeakBrakes(void*, int32_t on) {  // a switch
    void* c = g_api->context;
    if (!KEROSENE_API_HAS(g_api, vehicle_siren_traffic)) return;  // not there before Kerosene 0.15.0
    if (!on) {
        g_api->vehicle_handling_reset(c, g_ride, KEROSENE_HANDLING_BRAKES);  // takes yours back
        return;
    }
    float own;  // the car's own brakes, so it's the same however often this runs
    if (g_api->vehicle_handling_get(c, g_ride, KEROSENE_HANDLING_BRAKES, nullptr, &own) != KEROSENE_OK) return;
    if (g_api->vehicle_handling_set(c, g_ride, KEROSENE_HANDLING_BRAKES, own * 0.3f) == KEROSENE_LIMIT)
        g_api->notify(c, "Too many changed cars");
}
```

- **Several addons.** When two set the same field of a car, the last one wins. When that one stops or resets it, the other's value
  comes back, and after the last of them the car's own.
- **Taking it back.** `vehicle_handling_reset` takes back a field, or with `KEROSENE_HANDLING_ALL` all the handling you set on that car
  (siren traffic has its own off). Another addon's values stay. Kerosene does it for you when your addon stops.
- **Not the same as Kerosene's own options.** *Engine Power*, *Top Speed Boost*, *Surface Grip* and Grip above 100% in the *Handling Tuner* work another way: they
  come on top of these fields, and `vehicle_handling_get` doesn't show them.
- **The player's Handling Tuner** (0.15.0) sets the same values as you do. On one car the last one to set a value wins, and `vehicle_handling_get` shows it.
- **What it returns.** `KEROSENE_BAD_ARG` for a number out of range or (`vehicle_handling_set`) a gear the car doesn't have (`_get`: `KEROSENE_ERROR`), `KEROSENE_BAD_HANDLE` when the car
  is gone, `KEROSENE_ERROR` when this car or this ViceHook doesn't have the field.
- **Limit:** 16 changed cars for one addon, 32 for all (*Shared limits*). Past it: `KEROSENE_LIMIT`. A car counts once, whatever you
  change on it, siren traffic included.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has race tuning and nitro that go back afterwards, in [`car.cpp`](../examples/street-race/car.cpp).

### Plates and siren traffic (API 1.4)

**A plate can only be set in the first second after a car is made, and only once.** Then the game draws it, and nothing can change it
any more, not even Kerosene. So call `vehicle_plate_set` right after `spawn_vehicle` returns, in the same job, with no `WAIT` in between:

```cpp
static void spawnPatrolCar(void*) {  // a job
    void* c = g_api->context;
    float at[4];
    uint64_t car[2];
    if (!KEROSENE_API_HAS(g_api, vehicle_siren_traffic) || g_api->get_player_position(c, at) != KEROSENE_OK) return;
    const float x = at[0] - sinf(at[3]) * 7.f, y = at[1] + cosf(at[3]) * 7.f;  // 7 m ahead
    if (g_api->spawn_vehicle(c, g_api->model_key(c, "buffalo"), x, y, at[2], at[3], car) != KEROSENE_OK) return;
    if (g_api->vehicle_plate_set(c, car, "ABC  123") != KEROSENE_OK)  // the very next call: no WAIT before it
        g_api->log(c, KEROSENE_LOG_WARNING, "no plate");
    g_api->vehicle_siren_traffic(c, car, 1);                          // this one can come at any time
}
```

Both **work in game** (Vodka).

- **The text** is 1 to 8 of A-Z, 0-9 and space, and not only spaces (a-z becomes A-Z). The game's logo covers the middle: leave the 4th and 5th
  character blank, as in `"ABC  123"`. Anything else is `KEROSENE_BAD_ARG`.
- **Too late**, or the car has a plate already: `KEROSENE_ERROR`, and the plate stays as it was. So the plate of a car that's
  already driving around can't be changed.
- **`KEROSENE_OK` means the game took the text.** To be sure of what's on the car, read it back a second or two later.
- **It stays when your addon stops**, until the car is gone.
- **Cars from someone else.** For a car Kerosene or another addon spawns, `KEROSENE_EVENT_ENTITY_SPAWNED` comes one frame later, which
  should still be in time: set the plate in your event function, not in a job. The first to set it wins, so an addon that sets its own car's plate at once keeps it.
- **Reading.** `vehicle_plate_get` gives the text without the spaces at its end; 9 bytes are enough. `KEROSENE_NOT_FOUND` means no text: the
  car was just made (ask again a second later), or it has no plate.

`vehicle_siren_traffic(ctx, car, 1)` makes drivers ahead treat a car as if its siren were on. **Cars stop for it. They haven't been
seen pulling over neatly to the side**, so don't promise your players a clear road.

- It makes no sound and no light.
- 0 takes yours back. It stays on while another addon wants it, and Kerosene takes yours back when your addon stops.
- If the car's own siren is on when yours goes off, Kerosene waits until that siren is off before it tells the game. Until then
  traffic goes on stopping for the car, as it should for a real siren. The waiting doesn't count in your share. (Still to check in game.)
- It uses the same share as handling: a car with both counts once.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has the plate right after the spawn, in [`car.cpp`](../examples/street-race/car.cpp).

### Markers on the game's map (API 1.4)

**Works in game** (Vodka). Markers on the game's own map and minimap, at a place or on a vehicle or ped. Ask
`has_feature(ctx, "marker", ...)` (and `"marker_look"` for icons and colors) first, or check `KEROSENE_API_HAS(api, marker_remove)`. No job is needed.

```cpp
static KeroMarker g_garage, g_target;

static void onShowMarkers(void*) {
    void* c = g_api->context;
    float at[4];
    if (!KEROSENE_API_HAS(g_api, marker_remove) || g_api->get_player_position(c, at) != KEROSENE_OK) return;
    if (g_garage) g_api->marker_remove(c, g_garage);  // the ones from the last press
    if (g_target) g_api->marker_remove(c, g_target);
    if (g_api->marker_add(c, at[0], at[1], at[2], KEROSENE_MARKER_KIND_ICON, &g_garage) == KEROSENE_OK)
        g_api->marker_look(c, g_garage, KEROSENE_MARKER_ICON_GARAGE, KEROSENE_MARKER_COLOR_GOLD, 0);  // 0: leave the size
    g_api->marker_add_entity(c, g_ride, KEROSENE_MARKER_KIND_DOT, &g_target);  // moves along with the car: g_ride is the one from the handling example
}
```

| Kind | |
|---|---|
| `KEROSENE_MARKER_KIND_PIN` | the green pin |
| `KEROSENE_MARKER_KIND_DOT` | a small blue dot. On the minimap it stays a dot whatever icon you give it |
| `KEROSENE_MARKER_KIND_OBJECTIVE` | the pink dot of a mission's objective |
| `KEROSENE_MARKER_KIND_ICON` | the one to give an icon; a house until then. The big map lists it with the safehouses |

- **Icons** are the game's own; pictures of your own aren't possible yet. The header has ten (`KEROSENE_MARKER_ICON_CAR`, `_BANK`, `_CASH`
  ...). For another, pass the [joaat](#joaat-a-name-as-a-number) of its name in lower case. Names found in the game's files so far: `blip_attention`, `blip_bag`,
  `blip_bicycle`, `blip_boat`, `blip_briefcase`, `blip_cabana`, `blip_car`, `blip_cash`, `blip_clock`, `blip_complete`, `blip_discoverables`,
  `blip_door`, `blip_garage`, `blip_heli`, `blip_helicopter`, `blip_house`, `blip_investigation`, `blip_law`, `blip_lock`, `blip_map`,
  `blip_motorcycle`, `blip_north`, `blip_npc`, `blip_null`, `blip_objective`, `blip_parking`, `blip_penthouse`, `blip_plane`, `blip_player`,
  `blip_plus`, `blip_sonar`, `blip_taxi`, `blip_tote`, `blip_tracker`, `blip_trophy`, `blip_van`, `blip_waypoint`. Most haven't been tried on a
  marker, and the game doesn't say when it has no icon of that name: look at the map.
- **The first icon can't come back.** You can change an icon for another, but not go back to the one the marker was made with: make a
  new marker for that. The map names a marker after its icon.
- **Colors** are the ten `KEROSENE_MARKER_COLOR_*`, and `KEROSENE_MARKER_COLOR_OWN` goes back to the one it was made with.
- **Size** is above 0 up to 10, and 1 is normal. It isn't known to change what you see, so don't count on it.
- **`marker_look` leaves alone what you give 0** for: icon, color or size.
- **When the car or ped is gone**, Kerosene removes its marker within about a second, and the handle answers `KEROSENE_BAD_HANDLE` from
  then on. Something that isn't a vehicle or ped is `KEROSENE_BAD_HANDLE` too.
- **When the game itself drops a marker** (loading a save may do that; not checked in game), it goes from your list within about a second and its handle
  becomes `KEROSENE_BAD_HANDLE` too: make a new one.
- **`marker_move`** puts a marker somewhere else and keeps its look. One that was on a car or ped lets go of it and stays at the new place.
- **Limit:** 32 for one addon, 128 for all (*Shared limits*). Past it: `KEROSENE_LIMIT`. Kerosene removes your markers when your addon stops.

#### joaat: a name as a number

The game knows many things by a number that's made from their name, the joaat. This makes one, always from the name in lower case:

```cpp
static uint32_t joaat(const char* name) {
    uint32_t h = 0;
    for (; *name; ++name) h += (uint8_t)*name, h += h << 10, h ^= h >> 6;
    h += h << 3, h ^= h >> 11;
    return h + (h << 15);
}
// g_garage is the marker from the example above
static void helicopterIcon(void*) { g_api->marker_look(g_api->context, g_garage, joaat("blip_heli"), 0, 0); }
```

*In a whole addon:* [Street Race](../examples/street-race/README.md) has one marker that moves from gate to gate, in [`marks.cpp`](../examples/street-race/marks.cpp).

### The game's own messages (API 1.4)

**Works in game**, also that they go when the plugins reload. Objectives, hints, subtitles, notices, button prompts and pop-ups. The game draws them, so they look like its own.
One line is all you need (`ctx` is `api->context`):

```cpp
api->game_show(ctx, KEROSENE_GAME_HINT, "Press H for help.", NULL);
```

`api->game_hide(ctx, KEROSENE_GAME_HINT, 0)` takes it down early, and Kerosene takes down all of yours when your addon stops. No job is
needed. Before the first one, ask `has_feature(ctx, "game_hint", ...)` (each kind has [its name](#does-it-work-here-api-14)), or check `KEROSENE_API_HAS(api, game_info)`.

**What do you want to show?**

| You want to show | Use | It stays | Options that change it |
|---|---|---|---|
| what to do now | `KEROSENE_GAME_OBJECTIVE` | until you hide it | `seconds` |
| a tip, with a title if you like | `KEROSENE_GAME_HINT` | 4 to 15 seconds, by its length | `title`, `seconds` |
| what somebody says | `KEROSENE_GAME_SUBTITLE` | 4 to 15 seconds, by its length | `seconds` |
| something short that happened | `KEROSENE_GAME_NOTICE` | 4 to 15 seconds, by its length | `look`, `place`, `seconds` |
| "press this button" | `KEROSENE_GAME_PROMPT` | until you hide it | `place` (which button), `seconds`, `action` |
| a question, or a longer text | `KEROSENE_GAME_ALERT` | until the player answers | `title`, `buttons`, `seconds` |

**One example of each.** They work with the `g_api` of [your first addon](#1-write-it): paste one below it. Call the `show` ones from a row, your
tick, an event or a job. The `Tick` ones go in your tick; an addon has only one, so call them from yours if you have it already.

An objective:

```cpp
static void showObjective(void*) {
    KeroGameOptionsV1 o = {sizeof o};
    o.seconds = 120;  // leave this out and it stays until you call game_hide
    g_api->game_show(g_api->context, KEROSENE_GAME_OBJECTIVE, "Get to the airport.", &o);
}
```

A hint with a title:

```cpp
static void showHint(void*) {
    KeroGameOptionsV1 o = {sizeof o};
    o.title = "Street Race";
    o.seconds = 10;
    g_api->game_show(g_api->context, KEROSENE_GAME_HINT, "Stay on the road to keep your speed.", &o);
}
```

A subtitle:

```cpp
static void showSubtitle(void*) {
    KeroGameOptionsV1 o = {sizeof o};
    o.seconds = 5;
    g_api->game_show(g_api->context, KEROSENE_GAME_SUBTITLE, "Drive faster, they're right behind us!", &o);
}
```

A notice as a toast, or as a tip when the game doesn't take the toast:

```cpp
static void showNotice(void*) {
    KeroGameOptionsV1 o = {sizeof o};
    o.look = KEROSENE_GAME_LOOK_TOAST;
    if (g_api->game_show(g_api->context, KEROSENE_GAME_NOTICE, "Race saved.", &o) == KEROSENE_ERROR)
        g_api->game_show(g_api->context, KEROSENE_GAME_NOTICE, "Race saved.", NULL);  // no options: a tip
}
```

A button prompt near a door, gone when the player walks away:

```cpp
static void doorTick(void*, double) {
    float at[4] = {};
    g_api->get_player_position(g_api->context, at);
    const float dx = at[0] - 100.f, dy = at[1] - 200.f;  // your door is at 100, 200
    if (dx * dx + dy * dy < 4.f) g_api->game_show(g_api->context, KEROSENE_GAME_PROMPT, "Open the door", NULL);  // 2 m
    else g_api->game_hide(g_api->context, KEROSENE_GAME_PROMPT, KEROSENE_GAME_BUTTON_A);
    if (g_api->game_poll(g_api->context, KEROSENE_GAME_PROMPT, KEROSENE_GAME_BUTTON_A) > 0) g_api->notify(g_api->context, "Open!");
}
```

A choice, made of two prompts:

```cpp
static void showChoice(void*) {
    KeroGameOptionsV1 o = {sizeof o};
    o.place = KEROSENE_GAME_BUTTON_X;
    g_api->game_show(g_api->context, KEROSENE_GAME_PROMPT, "Take the money", &o);
    o.place = KEROSENE_GAME_BUTTON_Y;
    g_api->game_show(g_api->context, KEROSENE_GAME_PROMPT, "Leave it", &o);
}
static void choiceTick(void*, double) {
    const int32_t button = g_api->game_poll(g_api->context, KEROSENE_GAME_PROMPT, 0);  // 0: any of yours
    if (button <= 0) return;                                                           // none is up, or no press yet
    g_api->game_hide(g_api->context, KEROSENE_GAME_PROMPT, 0);
    g_api->notify(g_api->context, button == KEROSENE_GAME_BUTTON_X ? "You took it." : "You left it.");
}
```

A pop-up with a question:

```cpp
static void showQuestion(void*) {
    KeroGameOptionsV1 o = {sizeof o};
    o.title = "Street Race";
    o.buttons = "Yes\nNo";  // up to 4, one on each line
    g_api->game_show(g_api->context, KEROSENE_GAME_ALERT, "Show the times on the screen?", &o);
}
static void questionTick(void*, double) {
    const int32_t answer = g_api->game_poll(g_api->context, KEROSENE_GAME_ALERT, 0);  // -1: none is up, 0: no answer yet
    if (answer == 1) g_api->notify(g_api->context, "Yes");
    if (answer == 2) g_api->notify(g_api->context, "No");
}
```

**All the options.** Start with `KeroGameOptionsV1 o = {sizeof o};` and set only what you need. An option that isn't for that kind is ignored.

| Option | For | What it does | If you leave it out |
|---|---|---|---|
| `seconds` | all | how long it stays: 1 to 3600, but a hint or a notice up to 60 and a subtitle up to 30 | see the first table |
| `title` | hint, pop-up | the title | a hint has none, a pop-up has your addon's name |
| `buttons` | pop-up | 1 to 4 buttons, one on each line: `"Yes\nNo"` | one that says Back |
| `place` | prompt, notice | a prompt's button: `KEROSENE_GAME_BUTTON_A`, `_B`, `_X` or `_Y`. A notice's place: 1 to 3 | A; a free place, else your oldest notice's |
| `look` | notice | `KEROSENE_GAME_LOOK_TIP` or `KEROSENE_GAME_LOOK_TOAST` | a tip |
| `action` | prompt | **experimental**: another control of the game, as the [joaat](#joaat-a-name-as-a-number) of its name in lower case | the button's own |

**The rules**

- **The same again does nothing** while it's up, and doesn't start its time again. So you can call `game_show` in every frame for an
  objective or a prompt. Call it once for the others: they'd come back when their time is over, or when the player has answered.
- **Other words replace yours**, also in a pop-up that's open. Only a notice without a `place` goes beside your others, up to 3. So
  a notice that counts needs a fixed one (`o.place = 1`). Change a text at most 4 times a second.
- **How many:** one of each kind, but 4 prompts (one for each button) and 3 notices.
- **One objective line and four buttons for all addons.** The last one shown is what the player sees. When it goes, the one before is back.
- **Never over the game's own objective.** A first one gets `KEROSENE_ERROR` then. If the game's comes later, yours is back a few seconds
  after it goes, with the newest words you gave it.
- **After `KEROSENE_ERROR`** the game isn't asked again for a second, then longer each time, up to 10. You can go on calling. That
  goes for this kind, look and button only: a refused toast can be shown as a tip at once.
- **`KEROSENE_LIMIT`:** more than 8 new messages of one kind at once (then 4 a second), or all addons together have 4 pop-ups up. Try again later.
- **Nothing is cut.** A text that's empty, too long or not UTF-8 is `KEROSENE_BAD_ARG`. The most is 255 bytes, 511 for a subtitle and
  4095 for a pop-up (its title 127, each button 63). `\n` starts a new line in a pop-up's text; other control characters aren't allowed.
- **Pop-ups:** one opened by a row closes Kerosene's menu, so the player can answer. One opened anywhere else leaves the menu as it is.
  `game_poll` gives the answer once, and then the pop-up is gone. An answer waits for you for about 10 seconds. If the game itself drops a
  pop-up (a loading screen may do that), `game_poll` can stay 0 and it keeps its place: give it `seconds`, or hide it.
- **Prompts** stay up after a press. A press is only seen in its own frame, so ask in your tick. While Kerosene's menu is open, and just
  after, the answer is 0. On a keyboard the game uses its own key: E for A.
- **`game_info`** tells you more: `up` (you have one), `covered` (another addon's is shown instead), `seconds_left`, and `line`: what the
  objective line says now, the game's own too. `in_game` is 1 when the game says it has your message, 0 when it doesn't (yet, or any more), and -1 when it
  can't be asked, as with a subtitle. Set the struct's size first, or you get `KEROSENE_BAD_ARG`:

```cpp
static void showLine(void*, char* out, uint32_t cap) {  // for add_info
    KeroGameInfoV1 i = {sizeof i};
    if (g_api->game_info(g_api->context, KEROSENE_GAME_OBJECTIVE, 0, &i) == KEROSENE_OK) snprintf(out, cap, "%s", i.line);
}
```

**Good to know: what the game doesn't allow**

- **`KEROSENE_OK` means the game took it, not that it's on the screen.** The pause menu, a cutscene, a loading screen or the HUD switched off
  can hide it. Maybe the game's subtitle setting too; that isn't checked.
- **The game sometimes refuses a toast.** A tip is the safe one.
- **The game decides the size, color, font and spot.** To choose those yourself, use a [HUD widget](#drawing-on-the-screen-hud-widgets-api-13).
- **There are no calls for** big titles such as "Mission Passed", prompts you hold down, or colors and icons in a text. Leave `~` out of your
  texts: it starts a code of the game's own.
- **A prompt's button can also do its usual thing in the game.**
- **Put nothing on a pop-up's first button that can't be undone.** The game was seen to press it by itself.
- **`action` may do nothing.** Only the four buttons were ever accepted in a test.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has tasks, hints, news and two buttons, in [`messages.cpp`](../examples/street-race/messages.cpp).

### Sounds in the world (API 1.4)

**Works in game** at a place and on a car; on a ped or object is still to be checked. A sound file of yours, played at a place in the world or on a car, ped or object. Nearer is louder, but it has
no left or right. Ask `has_feature(ctx, "sound", ...)` first (the answer is unknown: only playing one tells), or check
`KEROSENE_API_HAS(api, sound_is_playing)`. No job is needed.

One line is enough. The file is in [your own folder](#calls) (`get_data_dir`), here `mods\Kerosene\addons\<id>\horn.wav`:

```cpp
api->sound_play_at(ctx, "horn.wav", x, y, z, NULL, NULL);
```

A siren that goes round and round on a car, until you stop it:

```cpp
static KeroSound g_siren;

static void sirenOn(const uint64_t car[2]) {
    KeroSoundOptionsV1 o = {sizeof o};
    o.entity[0] = car[0], o.entity[1] = car[1];  // it moves along with the car
    o.range = 80;                                // can't be heard from 80 m on
    o.loop = 1;
    if (g_api->sound_play_at(g_api->context, "sounds/siren.mp3", 0, 0, 0, &o, &g_siren) != KEROSENE_OK)
        g_api->notify(g_api->context, "No siren: see ViceHook.log");
}
static void sirenOff() { g_api->sound_stop(g_api->context, g_siren); }
```

| Option | Leave it at 0 and | Or |
|---|---|---|
| `volume` | it's at full volume | up to 1 |
| `range` | it can be heard up to 40 m away | 1 to 1000 m, or `KEROSENE_SOUND_EVERYWHERE`: the same everywhere, as for a menu. Not together with an `entity` (`KEROSENE_BAD_ARG`) |
| `loop` | it plays once | 1: again and again, until `sound_stop` |
| `entity` | it stays at x, y, z | a vehicle, ped or object: it moves along, and stops within about a second once that one is gone |

- **Files:** WAV, MP3, FLAC, WMA, M4A and AAC, up to about 12 minutes. A minute takes about 10 MB of memory while it plays. A file outside
  your own folder is `KEROSENE_BAD_ARG`, also through `..` or a link to another folder. One that isn't there is `KEROSENE_NOT_FOUND`.
- **While it plays:** `sound_move` puts it somewhere else, `sound_volume` makes it louder or softer (0 is silent, 1 is full), `sound_is_playing` tells whether
  it's still going. `sound_move` lets go of the car or ped it was on. One that's heard everywhere can't be moved: `KEROSENE_ERROR`.
- **When it's over,** its handle is gone within about a second. `sound_stop` then says `KEROSENE_BAD_HANDLE`: that's no problem.
- **What went wrong?** `KEROSENE_BAD_HANDLE` from `sound_play_at`: that car, ped or object is gone. `KEROSENE_ERROR`: this PC can't play it
  (`ViceHook.log` says why).
- **The player's volume:** the game's own volume settings don't change it. The player has **Addon Sound Volume** in Addon Settings.
- **In the pause menu it plays on**, as loud as it was when the menu was opened.
- **The very first sound** after the game starts holds the game up for a moment: Windows' sound has to start.
- **Limits:** 16 at once for one addon, 64 for all (*Shared limits*), and 16 new ones at once, then 8 a second. Past that: `KEROSENE_LIMIT`.
  Kerosene stops yours when your addon stops.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has loops that move with a car, made by code, in [`sounds.cpp`](../examples/street-race/sounds.cpp), [`synth.cpp`](../examples/street-race/synth.cpp).

### Radio stations of your own (API 1.4)

**Works in game**, also picked on the radio wheel. A folder of songs becomes a
station of the car's radio, next to the game's own. Ask `has_feature(ctx, "radio_station", ...)` first, or check
`KEROSENE_API_HAS(api, radio_station_remove)`. No job is needed.

```cpp
static KeroStation g_station;

static void addStation(void*) {
    void* c = g_api->context;
    // the songs are in mods\Kerosene\addons\<id>\radio
    const int32_t r = g_api->radio_station_add(c, "night", "Night Drive FM", "radio", 0, &g_station);
    if (r == KEROSENE_NOT_FOUND) g_api->notify(c, "Put some songs in the radio folder first");
}
static void playStation(void*) { g_api->radio_station_tune(g_api->context, g_station); }  // the player's car
```

- **The id** (`"night"`) is yours alone, one for each of your stations: 1 to 32 of `a` to `z`, `0` to `9`, `_` and `-`. No capitals, no spaces. **The name** is what
  the player sees, 1 to 63 bytes. Anything else is `KEROSENE_BAD_ARG`.
- **The songs** (WAV, MP3, FLAC, WMA, M4A, AAC, up to about 12 minutes each) play by file name, one after the other, and start with the first each time the player picks the
  station. Name them `01 ...`, `02 ...` for an order. Folders in it aren't looked in. The folder is in your own folder, as for sounds.
- **New songs in the folder?** Remove the station and add it again. Another name, folder or icon for the same id makes the station anew by itself.
- **Memory:** only the song that plays is in memory, about 10 MB for each minute of it.
- **A file that can't be played** is left out, with a line in `ViceHook.log`, until the station is made anew.
- **The player's volume:** **Addon Sound Volume** in Addon Settings. The game's own volume settings don't change it.
- **The icon** is one of the game's own pictures, by its 64-bit number (its `name64`). 0 is the icon of the game's Symphony FM. The header has a few numbers, the
  `KEROSENE_PHONE_ICON_*`; there's no list of the others yet, and your own picture can't be one.
- **`radio_station_tune`** puts the radio of the player's car on a station, yours or one of the game's. Call it once, not in every frame, or the player
  can't pick another. 0 gives the car its own station back. `KEROSENE_ERROR`: the player isn't in a car with a radio. It doesn't
  switch the radio on.
- **`radio_station_now`** is the station the car's radio is on, also while it's off; 0 when there's none.
- **`radio_station_remove`** takes yours away.
- **What `radio_station_add` can say:** `KEROSENE_NOT_FOUND`: there's no such folder, or no song in it. `KEROSENE_ERROR`: the game's radio isn't there yet, while
  the game loads (try again later), or the game has no room for one more station. Call it once, not in every frame: it looks at the folder each time.
- **Limits:** 4 stations for one addon, 16 for all (*Shared limits*), and 4 new ones at once, then one every 10 seconds. Kerosene removes yours when
  your addon stops.
- **With VISE** (its own ViceHook.dll) a station takes the place of one of the game's own on the wheel, WKTT first, and your icon isn't shown: `radio_station_add` still
  says `KEROSENE_OK`. Once removed, it stays on the wheel, silent, until the game is restarted. The same id and name get that place again, another folder or icon too;
  another name takes one more of the game's, and so does an Insert reload. So keep a station's name.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has a station with a song made by code, in [`sounds.cpp`](../examples/street-race/sounds.cpp).

### Everything in the world, and whose it is (API 1.4)

**Works in game** (Vodka) in the automatic test. The peds, vehicles, objects and pickups the game has loaded, whoever made them; which mod owns one; and how many more you may
spawn. Ask `has_feature` for `"world_list"`, `"entity_owner"` and `"spawn_budget"`, or check `KEROSENE_API_HAS(api, spawn_budget)`. No job is needed.

```cpp
static void nearestCars(void*) {
    void* c = g_api->context;
    uint64_t cars[32][2];
    uint32_t n = 0;
    KeroWorldOptionsV1 o = {sizeof o};
    o.radius = 50;  // metres around the player. Leave it at 0 for all of them
    if (g_api->world_list(c, KEROSENE_ENTITY_VEHICLE, &o, cars, 32, &n) != KEROSENE_OK) return;
    if (n > 32) n = 32;  // there can be more than you have room for
    for (uint32_t i = 0; i < n; ++i) {
        char who[65];
        if (g_api->entity_owner_get(c, cars[i], who, sizeof who) == KEROSENE_OK) g_api->log(c, KEROSENE_LOG_INFO, who);
    }
}
```

- **`world_list`** gives the nearest first. The player's own ped and car are among them. In the options, `at` is another place than the
  player's, and `owner` only gives what that mod owns: `"kerosene"`, or an addon's id. Only want to know how many? Give NULL and 0 for the list.
  `KEROSENE_ERROR`: it can't be read now, or there's no player yet (a loading screen) and you gave no `at`.
- **It's fast.** All addons and Kerosene share one look at the world, done again every quarter of a second (less often on a slow PC). So you may ask
  in every frame, and something that was just made can be missing for that long. Objects and pickups are looked at every few seconds only.
- **Not everything is in it:** only what the game gave a script handle. What mods made has one; some traffic and most of the world's own objects
  don't.
- **Not everything can be seen:** the game has peds ready for a mission that it doesn't show. Pickups have no owner, and only work with the game's
  own pickup calls.
- **`entity_owner_get`** says whose something is: your id for what you spawned, `"kerosene"` for what the player made with Kerosene's menu, or the
  name another mod wrote. 65 bytes are always enough. `KEROSENE_NOT_FOUND`: nobody's, as all of the game's own.
- **`entity_owner_set`** marks one as yours, so other mods can see you need it. That's a sign, not a lock: they can still change or delete it. One
  that's another mod's is `KEROSENE_ERROR`. You may mark 128 (512 for all addons); what you spawned is yours already and doesn't count.
  Kerosene takes your marks off when your addon stops, but not on *Turn Everything Off*.

```cpp
static void markCar(const uint64_t car[2], bool mine) {
    if (g_api->entity_owner_set(g_api->context, car, mine ? 1 : 0) == KEROSENE_ERROR)  // 1: mark it. 0: take your mark off
        g_api->notify(g_api->context, "Another mod has that one");
}
```

Before you spawn a crowd, ask how many you still can:

```cpp
static int roomForPeds() {
    KeroSpawnBudgetV1 b = {sizeof b};
    return g_api->spawn_budget(g_api->context, KEROSENE_ENTITY_PED, &b) == KEROSENE_OK ? b.left : 0;
}
```

*In a whole addon:* [Street Race](../examples/street-race/README.md) has near misses, in [`car.cpp`](../examples/street-race/car.cpp).

### The picture, over any weather (API 1.4)

**Works in game** (the exposure, and night vision as a look). Change how the picture looks
while the weather and the time of day go on. Ask `has_feature(ctx, "picture_value", ...)` and `"picture_preset"` first, or check
`KEROSENE_API_HAS(api, picture_value_clear)`. No job is needed.

**One number of the picture.** Read what it is now, change that, and set it:

```cpp
static void brighter(void*) {
    void* c = g_api->context;
    float v;
    if (g_api->picture_value_get(c, KEROSENE_PICTURE_EXPOSURE, &v) == KEROSENE_OK)
        g_api->picture_value_set(c, KEROSENE_PICTURE_EXPOSURE, v + 1);  // one stop: that should be twice as bright
}
static void normalAgain(void*) { g_api->picture_value_clear(g_api->context, NULL); }  // NULL: all of yours
```

- **Names:** `KEROSENE_PICTURE_EXPOSURE` (how bright it all is) and `KEROSENE_PICTURE_SUNLIGHT` (how strong the sun or the moon is). Any other name
  of the game's time cycle can be tried the same way; one this game hasn't got is `KEROSENE_NOT_FOUND`. API Test tries a list of GTA V's names and
  writes to its `results.txt` which of them your game has.
- **It's held there** whatever the weather does, until you clear it. For a slow change, set it in every frame.
- **Read before you set.** After that, reading gives your own number back. A number that's far off can turn the screen black or white. The most is 1,000,000 up or down.
- **Limit:** 32 names for one addon, 192 for all (*Shared limits*).

**A whole look.** The game's own looks, by name. It fades in over the seconds you give:

```cpp
api->picture_preset_set(ctx, "EquipmentNightVision", 1.0f, 2.0f);  // full strength, over 2 seconds
```

- **Strength** is 0 to 1 and the seconds are 0 to 60; outside that it's `KEROSENE_BAD_ARG`. Setting the same one again does nothing.
- **`picture_preset_clear(ctx)`** takes yours off.
- **There's one for everybody.** The last one set is on, and the one before is back when it goes. Kerosene's own rain and snow use it too, so they can't
  be seen under yours.
- **`KEROSENE_OK` means the game was asked.** `picture_preset_state` tells what came of it a few frames later: `KEROSENE_PRESET_ON`, `_WAITING`,
  `_COVERED` (another addon's, or Kerosene's rain or snow, is over it), or `_NONE` when the game hasn't got one of that name.
  Setting that name again is `KEROSENE_NOT_FOUND` for the next 10 seconds.
- **A mission with a look of its own comes first:** then the answer is `KEROSENE_ERROR`.

Kerosene takes all of it back when your addon stops.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has a flash of light at GO, in [`screen.cpp`](../examples/street-race/screen.cpp).

### Bodies and bones (API 1.4)

**Works in game** (Vodka): big heads on everyone nearby, a crowd with raised arms (Street Race), and a big belly on the player, with Body Shape's own slider winning. The rest is still to be checked.

Make a ped fat, thin or strong, and turn, move or resize single bones: a big head, a raised arm, giant hands. It works on
any ped, the player's own too. Ask `has_feature` for `"ped_body"`, `"ped_bone_turn"` and `"ped_bone_move"` first, or check
`KEROSENE_API_HAS(api, ped_worn_clear)`. No job is needed.

This gives the ped nearest to you a big head, and takes it back:

```cpp
static uint64_t g_big[2];  // who has it

static void headBack(void*) { g_api->ped_bone_clear(g_api->context, g_big, "head"); }  // is that ped gone? Then nothing happens
static void bigHead(void*) {
    void* c = g_api->context;
    uint64_t peds[32][2];
    uint32_t n = 0;
    KeroWorldOptionsV1 o = {sizeof o};
    o.radius = 30;  // meters
    if (g_api->world_list(c, KEROSENE_ENTITY_PED, &o, peds, 32, &n) != KEROSENE_OK) return;
    if (n > 32) n = 32;  // there can be more than you have room for
    headBack(nullptr);
    for (uint32_t i = 1; i < n; ++i) {  // the nearest first. From 1: number 0 is the player's own ped
        if (g_api->ped_bone_scale(c, peds[i], "head", 2, 2, 2) != KEROSENE_OK) continue;  // a child, say: try the next one
        g_big[0] = peds[i][0], g_big[1] = peds[i][1];
        return;
    }
}
```

**The shape of a body.** You change one part at a time, by its name:

```cpp
api->ped_body_set(ctx, ped, "belly_fat", 1.0f);  // a big belly
api->ped_body_clear(ctx, ped, NULL);             // NULL: all you changed on this ped's body
```

The parts are the sliders of Kerosene's own Body Shape:

| | From -1 to 1.5 | From -0.5 to 1.5 |
|---|---|---|
| Chest | `chest_fat`, `breast_size`, `breast_height`, `breast_spacing`, `breast_round`, `cleavage`, `chest_height` | `chest_muscle` |
| Belly | `belly_fat`, `love_handles` | `belly_muscle`, `belly_round`, `love_handles_muscle` |
| Hips and butt | `hip_fat`, `hip_height`, `butt_fat` | `hip_muscle`, `hip_width`, `butt_muscle`, `butt_size` |
| Legs | `thigh_fat`, `calf_fat` | `thigh_muscle`, `calf_muscle` |
| Arms and shoulders | `shoulder_fat`, `upper_arm_fat`, `forearm_fat` | `shoulder_muscle`, `upper_arm_muscle`, `biceps`, `triceps`, `forearm_muscle` |
| Back and neck | `back_fat`, `neck_fat` | `back_muscle`, `neck_muscle` |

- **What the number means:** 0 is an average body and 1 is a lot. The game's own people are mostly between 0 and 0.6. Below 0 is less than average.
  Outside the range: `KEROSENE_BAD_ARG`.
- **Read it:** `ped_body_get(ctx, ped, part, &now, &own)`. `now` is what the ped has now, `own` what it has without any addon's change. Give `NULL` for
  the one you don't need. A child's body can be read too.
- **List them in your menu:** call `ped_body_info(ctx, index, &info)` with index 0, 1, 2 and so on, until it says `KEROSENE_NOT_FOUND`. It gives the name
  and the range. Keep the name, not the index. Set the struct's size first, or you get `KEROSENE_BAD_ARG`:

```cpp
static void listParts(void*) {  // writes all 36 into ViceHook.log
    void* c = g_api->context;
    KeroBodyPartV1 p = {sizeof p};
    for (uint32_t i = 0; g_api->ped_body_info(c, i, &p) == KEROSENE_OK; ++i) {
        char line[128];
        snprintf(line, sizeof line, "%s: %.1f to %.1f", p.name, p.low, p.high);
        g_api->log(c, KEROSENE_LOG_INFO, line);
    }
}
```

- **Not every ped has every part.** Then the answer is `KEROSENE_NOT_FOUND`. You also get that from `ped_body_set` for a child, and for a ped whose body
  Kerosene doesn't know, such as an animal.
- **A part that the game's animation keeps setting back** is left to the game after a few seconds, with a line in `ViceHook.log`.
- **For experts:** any other text is tried as the game's own name for a body control, or as its number, such as `"0x1234ABCD"`. The range is then
  -10 to 10. The number of a part from the table is that part, with that part's range.

**One bone.** The change goes on top of the ped's animation and stays until you clear it. What hangs on the bone goes along: a turned upper arm takes the
hand with it.

| Call | What x, y and z are |
|---|---|
| `ped_bone_turn` | degrees. An elbow bends with z |
| `ped_bone_move` | meters, -1 to 1 |
| `ped_bone_scale` | the size, 0.1 to 4. 1 is as it is |

- **Names:** `head`, `neck`, `chest`, `belly`, `hips` and `jaw`. With `left_` or `right_` in front: `shoulder`, `upper_arm`, `forearm`, `hand`, `thigh`,
  `calf`, `foot`, `toes` and `eye`, so `"left_hand"`. The game's own names (`"SKEL_HEAD"`) and numbers (`"0x5226"`) work too.
- **The directions are the bone's own,** and not the same for each bone. Try them out with a small number first.
- **The three are separate:** a new move keeps your turn and your size of that bone. `ped_bone_clear` gives back all three.
- **`KEROSENE_NOT_FOUND`:** the ped hasn't got that bone, or it's a child. **`KEROSENE_ERROR`:** other mods use all the places for bones, or the game is busy
  with its animations. Try again after a few seconds: for 3 seconds the same call gets the same answer. `ped_body_set` does the same when that
  body can't be changed now.

For bodies and bones:

- **All of yours on one ped:** clear with `NULL` for the part or the bone.
- **The player's own Body Shape wins.** While the player uses that same part or bone there, the answer is `KEROSENE_BUSY`. If they start later, yours
  waits, and it's back when they stop.
- **Two addons:** the last one wins, and the one before is back when that goes.
- **The same again does nothing,** so you may set it in every frame, for a slow change too. Capitals in names don't matter.
- **A child's body can't be changed.**
- **Limits:** 32 peds' bodies for one addon and 128 for all, however many parts of each. 32 bones for one addon and 64 for all mods together
  (*Shared limits*). Past that: `KEROSENE_LIMIT`.

Kerosene takes all of it back when your addon stops.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has a crowd that waves its arms, in [`people.cpp`](../examples/street-race/people.cpp).

### What people wear (API 1.4)

**Works in game** (Vodka): people nearby in somebody else's top or pants. Taking pieces off, and their own clothes coming back, are still to be checked.

Read what any ped wears, Jason and Lucia too, and change it. Ask `has_feature` for `"ped_worn"` to read and
`"ped_worn_equip"` to change, or check `KEROSENE_API_HAS(api, ped_worn_clear)`. No job is needed, and nothing waits.

This gives one person another person's hat:

```cpp
static void sameHat(const uint64_t from[2], const uint64_t to[2]) {
    void* c = g_api->context;
    KeroWornV1 worn[64];  // enough for anyone
    uint32_t n = 0;
    if (g_api->ped_worn_list(c, from, worn, 64, &n) != KEROSENE_OK) return;
    for (uint32_t i = 0; i < n && i < 64; ++i)
        if (!strcmp(worn[i].slot, "hats")) g_api->ped_worn_equip(c, to, worn[i].item);
}
static void noHat(const uint64_t ped[2]) { g_api->ped_worn_remove(g_api->context, ped, 0, "hats"); }  // or an item, and NULL
static void ownClothes(void*) { g_api->ped_worn_clear(g_api->context, NULL); }                        // NULL: everyone you changed
```

- **It takes a moment.** `KEROSENE_OK` means it was asked for. The game loads the piece first, and it shows within a few seconds. Look with
  `ped_worn_list`. A piece that doesn't load is dropped, with a line in `ViceHook.log`. The same call again does nothing, so you may call it in every frame.
- **A piece that didn't load** gives `KEROSENE_ERROR` for 10 seconds. Try again after that.
- **Taking off:** give `ped_worn_remove` an item or a slot, not both: 0 or `NULL` for the other one. Both, neither, or a slot Kerosene doesn't know is
  `KEROSENE_BAD_ARG`.
- **One piece for each slot.** A new piece takes the place of what's in the same slot. The other slots stay: take a hoodie off yourself before you
  put a jacket on.
- **Where do items come from?** From `ped_worn_list` on somebody who wears one. A piece is made for a body: a man's shirt on a woman is
  `KEROSENE_NOT_FOUND`. For the player, Jason and Lucia it must be a piece of Kerosene's Wardrobe, or one that Kerosene has seen on somebody.
- **A child's clothes can only be read.** `ped_worn_equip` and `ped_worn_remove` answer `KEROSENE_NOT_FOUND`. You get the same for a ped whose body
  Kerosene doesn't know, such as an animal.
- **The body stays.** A head, skin or eyes can't be changed (`KEROSENE_BAD_ARG`). Clothes with no body under them stay on, and so does a piece that
  couldn't be put back afterwards (`KEROSENE_ERROR`).
- **The player's own choice wins.** `KEROSENE_BUSY`: Kerosene is dressing the player, or keeps a look on them (Wear Their Look, another model, Stay
  Undressed), or the game's own wardrobe is open. What you had on them comes off meanwhile, and is back afterwards. When the player changes clothes in the Wardrobe, yours are gone
  for good: call again only if the player asks for it.
- **The save.** Kerosene doesn't write your changes on Jason and Lucia into the save. They should come off while the game's own wardrobe is open, but how that goes in a safehouse isn't
  known yet.
- **When the game dresses somebody anew,** your change in that slot is over. Call again if you still want it.
- **Two addons, one slot:** the last one wins, and the one before is back when that goes.
- **Limits:** 32 changes at once for one addon and 128 for all (*Shared limits*). Each slot you change on a ped is one. And 32 new ones at a time, then 4 a
  second. Past that: `KEROSENE_LIMIT`.

Everyone gets their own clothes back when your addon stops, within a few seconds. When all plugins are reloaded, a piece that the game hasn't got in memory
comes back once Kerosene runs again.

Some slots:

| Slot | What |
|---|---|
| `hats`, `helmets`, `masks`, `shades`, `goggles`, `headphones` | on the head |
| `hair` | hair, with its loose strands |
| `shirts`, `tshirts`, `tanktops`, `sweatshirts`, `hoodies`, `jackets`, `coats`, `vests`, `dress` | the upper body, some over others |
| `pants`, `shorts`, `skirts` | the legs |
| `shoes`, `boots`, `socks` | the feet |
| `gloves`, `watches`, `rings`, `necklaces`, `backpacks` | everything else |

`slot` is `""` for one that Kerosene has no name for. It can be read, but not changed.

### Live game values (API 1.4)

**Works in game** (Vodka): people nearby walking twice as fast, and normally again afterwards. The rest is still to be checked.

Read numbers inside the running game by name: a car's engine revs and gear, how fast a ped walks, the season. Four of
them can be changed too. Ask `has_feature(ctx, "game_value", ...)` first, or check `KEROSENE_API_HAS(api, game_value_info)`. No job is needed: these
calls never wait.

```cpp
static uint64_t g_ride[2];  // from spawn_vehicle, or KeroVehicleEventV1's vehicle. Leave this line out if you have it from another example

static void readRevs(void*, char* out, uint32_t cap) {  // for add_info
    double rpm = 0, gear = 0;
    if (g_api->game_value_get(g_api->context, "vehicle.rpm", g_ride, &rpm, NULL) != KEROSENE_OK) snprintf(out, cap, "no engine to read");
    else if (g_api->game_value_get(g_api->context, "vehicle.gear", g_ride, &gear, NULL) != KEROSENE_OK) snprintf(out, cap, "%.0f rpm, no gears", rpm);
    else snprintf(out, cap, "%.0f rpm, gear %.0f", rpm, gear);
}
static void everyoneFast(void*, int32_t on) {  // a switch
    void* c = g_api->context;
    uint64_t peds[32][2];
    uint32_t n = 0;
    g_api->game_value_clear(c, "ped.move_speed", NULL);  // NULL: every ped you set it on
    KeroWorldOptionsV1 o = {sizeof o};
    o.radius = 30;  // meters
    if (!on || g_api->world_list(c, KEROSENE_ENTITY_PED, &o, peds, 32, &n) != KEROSENE_OK) return;
    if (n > 32) n = 32;  // there can be more than you have room for
    for (uint32_t i = 0; i < n; ++i) g_api->game_value_set(c, "ped.move_speed", peds[i], 2);  // twice as fast, the player too
}
```

**You can set these four.** A number outside the range is refused.

| Name | | You can set |
|---|---|---|
| `vehicle.top_speed_boost` | how much more top speed a car may have, in percent. 0 is the game's own | 0 to 100 |
| `ped.move_speed` | how fast a ped moves on foot, times its own speed: walking, jogging, running and sprinting together. Never above 20 m/s | 0.25 to 2.5 |
| `ped.stays_on_bike` | 1: a crash doesn't throw the ped off a motorcycle | 0 or 1 |
| `weather.frozen` | 1: the weather stays as it is | 0 or 1 |

**You can only read these.** The game works them out again itself, keeps them in the player's save, shows nothing of them (snow), or nobody knows yet what another number would do.

| Name | |
|---|---|
| `vehicle.rpm`, `vehicle.idle_rpm`, `vehicle.redline_rpm` | the engine's revs a minute: now, standing still, and the most |
| `vehicle.gear`, `vehicle.next_gear`, `vehicle.top_gear` | the gear it's in, the one it's changing to (the same one when it isn't), and its highest. 1 is first, -1 is reverse |
| `vehicle.final_drive` | the last ratio, after the gears. Change the gears with `vehicle_handling_set` |
| `vehicle.no_gears` | 1: it has a gearbox without steps |
| `vehicle.siren` | 1: its siren is on |
| `ped.walk_speed`, `ped.jog_speed`, `ped.run_speed`, `ped.sprint_speed` | how fast each one is now, in m/s. Lower in a shop. Set `ped.move_speed` to change them |
| `weather.changing`, `weather.forced`, `weather.scripted`, `weather.from_save` | 1 when there is one, else 0: a weather it's changing to, one that was forced, a mission's, one from the save |
| `weather.stays` | 1: the weather stays after it has changed |
| `weather.letting_go` | 1: a held weather is being let go |
| `weather.held_until` | until when it's held, in the game's own count. 0: it isn't |
| `weather.day_shift`, `weather.hour_shift` | how many days and hours the forecast is moved |
| `weather.snow` | how much snow lies on things, 0 to 1. -1: the weather decides. This build of the game shows no snow, so it can't be set |
| `weather.season`, `weather.season_part`, `weather.season_count` | 0 winter, 1 spring, 2 summer, 3 fall; 0 the early part of it, 1 the late part; how many seasons there are |
| `police.heat` | how badly the police want the player, 0 to 6 |
| `police.knows_face`, `police.knows_clothes`, `police.knows_car` | 1: the police know it |
| `relationship.level`, `relationship.lowest`, `relationship.highest`, `relationship.blocked` | Jason and Lucia's relationship: now, the least and the most it can be, and 1 when it can't change |
| `carry.long_guns`, `carry.handguns`, `carry.special` | how many of each the character can carry |

- **Whose is it?** Names with `vehicle.` need a vehicle and names with `ped.` need a ped. All the others are the world's: give `NULL`.
- **`now` and `own`.** `now` is what it is now, whoever set it. `own` is what it would be without any addon. Give `NULL` for the one you don't need.
- **How often?** You may read in every frame. For the `police.` ones once a second is enough: they take longer to look up.
- **It's held.** Kerosene keeps the value you set until you clear it, also when the game writes its own again (it looks four times a second). Set it
  once; the same again does nothing.
- **Clear:** a name and a car or ped is that one. A name and `NULL` is that name everywhere. `NULL` and a car or ped is all of yours on it.
  `NULL, NULL` is all of yours.
- **The last addon wins.** When it lets go, the value of the addon before it is back, and after that the game's own.
- **The player comes first.** With their own Top Speed Boost, Run Speed, Sprint Indoors, No Vehicle Ejection or weather on, you get `KEROSENE_BUSY` and
  nothing is kept. When they turn one on later, yours waits, and is back when it's off.
- **What there is:** `game_value_info` lists it all, from index 0 until `KEROSENE_NOT_FOUND`. The order can change between versions: keep the name, not the
  index. Set the struct's size first, or you get `KEROSENE_BAD_ARG`:

```cpp
static void listValues(void*) {  // writes the four you can set into ViceHook.log
    KeroGameValueV1 v = {sizeof v};
    for (uint32_t i = 0; g_api->game_value_info(g_api->context, i, &v) == KEROSENE_OK; ++i)
        if (v.can_set) g_api->log(g_api->context, KEROSENE_LOG_INFO, v.name);
}
```

- **What went wrong?** `KEROSENE_NOT_FOUND`: no such name (a typing mistake?). `KEROSENE_ERROR`: the name is right, but there's nothing to read now: this game
  or ViceHook can't, or that vehicle has no gears. `KEROSENE_BAD_ARG`: a number out of its range, the wrong kind of thing, or one that can only be read
  (`ViceHook.log` says why). `KEROSENE_BAD_HANDLE`: that car or ped is gone.
- **Limit:** 32 at once for one addon, 128 for all (*Shared limits*). Each name on each car or ped counts as one. Past it: `KEROSENE_LIMIT`.
- **The save.** Whether the game keeps `weather.frozen` in the player's save isn't known yet. Clear it when you don't need it.

Kerosene gives all of it back when your addon stops. A value goes with its car or ped, too.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has the revs and the gear for a dial, in [`car.cpp`](../examples/street-race/car.cpp).

### Apps on the in-game phone (API 1.4)

**Works in game** (Vodka): the tile, its name, the app's screen and its buttons. The rest is still to be checked.

Your addon gets a tile on the phone's home screen. When the player opens it, you draw the phone's screen with the
same `draw_*` calls [as for a HUD widget](#drawing-on-the-screen-hud-widgets-api-13), and get the buttons. Ask `has_feature(ctx, "phone_app", ...)` first,
or check `KEROSENE_API_HAS(api, phone_is_open)`. No job is needed.

This is a whole addon: a list that scrolls, with a page behind each row.

```cpp
#include "kerosene_addon.h"

#include <stdio.h>

static const KeroseneApiV1* g_api;
static KeroPhoneApp g_app;
static const char* const kNotes[] = {"Groceries", "Call the garage", "Boat on Friday", "Rent", "Gym", "Birthday", "Fishing", "New tires", "Dentist", "Keys"};
static const int kCount = sizeof kNotes / sizeof *kNotes;
static const int kSeen = 7;  // rows that fit on the screen
static int g_row, g_top;     // the row that's picked, and the first one on the screen
static bool g_reading;       // the page behind the row is open

static void draw(void*, const KeroHudFrameV1* f) {
    void* c = g_api->context;
    g_api->draw_rect(c, 0, 0, f->width, f->height, 0x101820FF);  // the screen is black until you draw on it
    g_api->draw_text(c, 32, 60, g_reading ? kNotes[g_row] : "Notes", 48, 0xFFFFFFFF, 0);
    if (g_reading) {
        g_api->draw_text(c, 32, 180, "Press back for the list.", 30, 0xB0C0D0FF, 0);
        return;
    }
    for (int i = 0; i < kSeen && g_top + i < kCount; ++i) {
        const float y = 170 + 100.0f * i;
        if (g_top + i == g_row) g_api->draw_rect(c, 16, y, f->width - 32, 90, 0x2F6FDBFF);
        g_api->draw_text(c, 40, y + 27, kNotes[g_top + i], 36, 0xFFFFFFFF, 0);
    }
}

static int32_t onEvent(void*, const KeroPhoneEventV1* e) {
    switch (e->event) {
    case KEROSENE_PHONE_OPENED:
        g_row = g_top = 0, g_reading = false;
        break;
    case KEROSENE_PHONE_UP:
        if (!g_reading && g_row > 0) --g_row;
        break;
    case KEROSENE_PHONE_DOWN:
        if (!g_reading && g_row < kCount - 1) ++g_row;
        break;
    case KEROSENE_PHONE_SELECT:
        g_reading = true;
        break;
    case KEROSENE_PHONE_BACK:
        if (!g_reading) return 0;  // from the list: close the app
        g_reading = false;
        return 1;                  // from a note: stay open, on the list
    }
    if (g_row < g_top) g_top = g_row;  // scroll, so the picked row is on the screen
    if (g_row >= g_top + kSeen) g_top = g_row - kSeen + 1;
    return 0;
}

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 0;  // an older Kerosene starts it too, so it can tell the player what's missing
    snprintf(out->id, sizeof out->id, "example.notes");
    snprintf(out->name, sizeof out->name, "Notes");
    snprintf(out->version, sizeof out->version, "1.0");
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR) return KEROSENE_UNSUPPORTED_ABI;
    g_api = api;
    char why[256] = "Notes needs Kerosene 0.15.0 or newer.";
    if (!KEROSENE_API_HAS(api, phone_is_open) || !api->has_feature(api->context, "phone_app", why, sizeof why)) {
        api->notify(api->context, why);
        return KEROSENE_OK;
    }
    KeroPhoneAppDescV1 d = {sizeof d};
    d.id = "notes";
    d.name = "Notes";
    d.icon = KEROSENE_PHONE_ICON_NEWS;
    d.redraw_hz = 2;  // it's drawn again after each button anyway
    d.draw = draw;
    d.event = onEvent;
    if (api->phone_app_add(api->context, &d, &g_app) != KEROSENE_OK) api->log(api->context, KEROSENE_LOG_WARNING, "no phone app");
    return KEROSENE_OK;
}
}
```

What your event function is told (`e->event`):

| Event | When | What to return |
|---|---|---|
| `KEROSENE_PHONE_OPENED` | it's on the screen: the player chose its tile, or you called `phone_app_open` | 0 |
| `KEROSENE_PHONE_CLOSED` | it isn't any more: the player went back or put the phone away, you called `phone_app_close`, or another app came | 0 |
| `KEROSENE_PHONE_UP`, `_DOWN`, `_LEFT`, `_RIGHT` | the d-pad or the arrow keys. Held, they come again: after 0.4 seconds, then 10 a second | 0 |
| `KEROSENE_PHONE_SELECT` | A, or Enter | 0 |
| `KEROSENE_PHONE_BACK` | B, or Backspace | 1 to stay open (you went back a page of your own), 0 to close. Held for a second it closes the app, whatever you return |

More events can come later: return 0 for one you don't know.

| Icon | |
|---|---|
| `KEROSENE_PHONE_ICON_PLAIN` | a plain gray tile; 0 is this one too |
| `KEROSENE_PHONE_ICON_CAMERA`, `_GALLERY`, `_NEWS`, `_WEATHER` | the game's own icons |
| any other number | another of the game's own pictures, by its 64-bit number (its `name64`). There's no list of them yet, and your own picture can't be an icon |

- **The screen** is 512 wide and 1024 high (`KEROSENE_PHONE_WIDTH`, `KEROSENE_PHONE_HEIGHT`), whatever the player's screen is. Pictures, clips, boxes and all
  fonts are drawn as in a widget. `frame->hud` is 0, `frame->scale` is 1, and `world_to_screen` answers `KEROSENE_ERROR`.
- **How often it draws:** `redraw_hz`, as for a widget; 0 is every frame. Kerosene also draws again after each event, so a list needs only
  1 or 2 a second. `phone_app_redraw` asks for one more, when something changed by itself.
- **The name** shows under the icon while the player is on your tile. The game has no names there: Kerosene draws it. Keep it short: a long one is cut off with "...".
- **A new tile** shows the next time the phone is opened, so add your app when your addon starts. The same id again (capitals don't count) changes its name, icon
  and functions, and gives the same handle.
- **One app at a time**, of all addons. If the player opens another one, yours is told `KEROSENE_PHONE_CLOSED`.
- **`KEROSENE_ERROR` from `phone_app_add`:** apps can't open on this PC now. `has_feature` with `"phone_app"` says why.
- **`phone_app_open`** opens it without the player choosing the tile. `KEROSENE_ERROR`: the phone is closed, or another addon's app is on it. You can't
  open the phone itself.
- **`phone_is_open`** is `KEROSENE_PHONE_IS_CLOSED`, `KEROSENE_PHONE_IS_OPEN`, or `KEROSENE_PHONE_IS_YOURS` when one of your apps is on the screen. It can
  stay open for a second after the player has put the phone away.
- **While Kerosene's menu is open** the buttons are the menu's, and your app gets none.
- **`phone_app_remove`** takes it away, also while it's open. After that none of its functions is called, not for `KEROSENE_PHONE_CLOSED` either. On a phone
  that's open the tile can stay until it's closed; choosing it does nothing.
- **After *Turn Everything Off*** the app is gone, and its handle is `KEROSENE_BAD_HANDLE`. Add it again when you want it back.
- **Limits:** 4 apps for one addon, 14 for all (*Shared limits*). Past that: `KEROSENE_LIMIT`. Kerosene takes yours away when your addon stops.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has an app with three pages, in [`phone.cpp`](../examples/street-race/phone.cpp).

### Weapons (API 1.4)

**Works in game** (Vodka): giving a pistol, lending one and taking it back, ammo and the spread. The rest is still to be checked.

Give weapons, read and set their ammo, change how a weapon shoots, and put one in the player's weapon wheel while your addon runs. Ask
`has_feature` for `"weapon_give"`, `"weapon_ammo"`, `"weapon_stat"` or `"wheel_item"`, or check `KEROSENE_API_HAS(api, wheel_item_remove)`.
`weapon_give` and `wheel_item_add` wait some frames, so call them in a job (`post_job`). The others never wait.

```cpp
static uint32_t g_gun;  // in your init: g_gun = api->weapon_find(api->context, "Duke 1922");

static void giveGun(void*) {  // a job
    void* c = g_api->context;
    const int32_t r = g_api->weapon_give(c, NULL, g_gun, KEROSENE_WEAPON_IN_HAND);  // NULL: the player
    if (r == KEROSENE_LIMIT) g_api->notify(c, "No room for one more handgun");
    else if (r == KEROSENE_OK) g_api->weapon_ammo_set(c, NULL, g_gun, 9999, 9999);  // a full magazine, and all the ammo it can have
}
static void onGive(void*) { g_api->post_job(g_api->context, "Give a gun", giveGun, NULL); }  // a button

static void onSteady(void*, int32_t on) {  // a switch
    void* c = g_api->context;
    float own = 0;
    if (!on) g_api->weapon_stat_clear(c, g_gun, KEROSENE_WEAPON_SPREAD);
    else if (g_api->weapon_stat_get(c, g_gun, KEROSENE_WEAPON_SPREAD, NULL, &own) == KEROSENE_OK)
        g_api->weapon_stat_set(c, g_gun, KEROSENE_WEAPON_SPREAD, own * 0.5f);  // half its own, for EVERYONE who has this gun
}
```

- **Which weapon?** `weapon_find` takes the name that Kerosene's *Give Weapon* page shows, in English or the player's language, or the game's own
  (`"WEAPONSPEC_PISTOL_SERVICE_DEFAULT"`). Capitals don't matter. A part of a name is enough when only one weapon has it. 0: none, or more than one.
- **Whose?** `ped` is a ped, or `NULL` for the player.

**Give one.** `weapon_give` gives it with full ammo.

| Flag | |
|---|---|
| `KEROSENE_WEAPON_IN_HAND` | puts it in the ped's hands too |
| `KEROSENE_WEAPON_REPLACE` | when there's no room for one more of its kind, the game takes one away for it, for good |

- **Room.** A ped carries 2 long guns, 2 handguns, 1 melee weapon and a throwable. No room, and no `KEROSENE_WEAPON_REPLACE`: `KEROSENE_LIMIT`.
- **It stays.** Kerosene doesn't take it back when your addon stops, and it's saved with the game. For one that goes again, use `wheel_item_add`.
- `KEROSENE_OK` too when the ped had it on its body already. `KEROSENE_BUSY`: they own it, but it's in their weapon locker, and the game doesn't give a second one.
- One that `wheel_item_add` lent the player becomes theirs when you give it, and stays.

**Ammo.** `weapon_list` fills an array of `KeroWeaponV1`, and `weapon_ammo_get` one of them. `count` can be more than you have room for.

| Field | |
|---|---|
| `weapon` | the number the other weapon calls take |
| `in_hand` | 1: the ped holds it now |
| `magazine` | how many rounds its magazine holds |
| `rounds` | how many are in it now |
| `total` | those and the spare ones together. The game shows `rounds` / `total - rounds` |
| `name` | in the player's language; `""` when Kerosene has no name for it |

- **`weapon_ammo_set(ctx, ped, weapon, rounds, total)`**: `rounds` go in the magazine (more than it holds: it's full), and `total` is those and the spare ones
  together, up to 100,000. `KEROSENE_AMMO_KEEP` leaves one as it is, but `total` goes up when you set more `rounds` than that.
- **The game has a most** for each gun: 100 for a pistol. Ask for more, and you get that most.
- **Weapon 0** is the one in the ped's hands, for `weapon_ammo_get` and `weapon_ammo_set`.
- **Only what's out on the body** is listed. A weapon that's put away isn't, and its ammo is `KEROSENE_NOT_FOUND`. You get the same for empty hands.
- **It stays** as you set it, also when your addon stops. A throwable with 0 left is gone. The player's own Infinite Ammo fills it up again.

**How it shoots.** `weapon_stat_set` changes a number of that sort of weapon. **It's for everyone who holds one, not only the player**: the police too.

| Stat | |
|---|---|
| `KEROSENE_WEAPON_SPREAD` | how far the bullets scatter. 0: they go where you aim |
| `KEROSENE_WEAPON_BLOOM` | how wide the aim circle can get while you shoot |
| `KEROSENE_WEAPON_BLOOM_TIME` | how long it stays wide |
| `KEROSENE_WEAPON_RECOVERY` | how fast it gets small again |

- **The numbers** go from 0 to 100 and are the game's own. Every weapon has others, so read a weapon's own with `weapon_stat_get` and multiply it.
- **`now` and `own`:** `now` is what it is now, and `own` is what it is without any addon. Give `NULL` for the one you don't need, not for both.
- **From the next shot.** The same number again does nothing.
- **Take it back** with `weapon_stat_clear`. Weapon 0: every weapon you changed. Stat 0: every stat.
- **It goes back when your addon stops.** The last addon that sets one wins, and the one before is back when that goes.
- **The player comes first.** While their own No Spread or a Gunplay slider is on, you get `KEROSENE_BUSY` for the spread, the bloom and the recovery of every weapon. What you had set comes back after it.

**In the weapon wheel.** `wheel_item_add` lends the player a weapon for as long as your addon runs:

```cpp
static void lendGun(void*) {  // a job. g_gun is the one from the example above
    if (g_api->wheel_item_add(g_api->context, g_gun) == KEROSENE_BUSY) g_api->notify(g_api->context, "You own that one already");
}
static void KEROSENE_CALL onWheel(void*, const KeroEventV1* e) {
    const KeroWheelItemEventV1* w = (const KeroWheelItemEventV1*)e->data;
    if (w->weapon == g_gun) g_api->notify(g_api->context, "Be careful with that");  // it can be another addon's too, so compare
}
// in kerosene_addon_init:
g_api->subscribe(g_api->context, KEROSENE_EVENT_WHEEL_ITEM_CHOSEN, onWheel, NULL);
```

- **It's in their hands** at first. When the game takes it away, after a death or a load, Kerosene gives it again.
- **One the player has already** stays theirs: `KEROSENE_OK`, and nobody takes it out later.
- **`KEROSENE_BUSY`:** they own it, but it's in their weapon locker. The game doesn't give a second one, so nothing was done. Try another weapon: a player who has had many guns owns most of them.
- **It needs a free place.** With two other handguns on them, a pistol doesn't go in: `KEROSENE_ERROR`. Nothing of the player's is taken for it.
- **Jason and Lucia** each keep what's their own. When the player switches, the other one is lent your weapon too, unless they have one or have no free place for it.
- **It can become theirs:** when you or another addon give it with `weapon_give`, or the player takes it on Kerosene's own pages. Then it stays.
- **Take it out** with `wheel_item_remove`: it's gone a moment later. Weapon 0: all of yours. `KEROSENE_BAD_HANDLE`: that isn't one of yours.
- **It's saved with the game** while it's lent, like any weapon. Kerosene remembers which ones were lent, and takes them back the next time when no addon asks for them again.

**What went wrong?** `KEROSENE_NOT_FOUND`: the game has no such weapon, no numbers for how it shoots, or the ped hasn't got it on its body. `KEROSENE_BAD_HANDLE`: that ped is
gone, or it isn't a ped. `KEROSENE_NOT_IN_JOB`: `weapon_give` or `wheel_item_add` outside a job. `KEROSENE_BAD_ARG`: weapon 0 or bare hands where it needs a
weapon, or a number out of its range. `KEROSENE_ERROR`: the game refused it (`ViceHook.log` says why), there's no player now, or the ammo changed in the same moment: try again.

**Limits:** 32 changes to how weapons shoot for one addon and 128 for all, and 4 weapons in the wheel for one and 16 for all (*Shared limits*). One number of one
weapon is one change. Past it: `KEROSENE_LIMIT`.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has a pistol without bullets, in [`people.cpp`](../examples/street-race/people.cpp).

### Screenshots (API 1.4)

**Works in game** (Vodka) without the menu. With the menu in the picture is still to be checked.

Save what's on the screen as a PNG file. Ask `has_feature(ctx, "screenshot", ...)` first, or check `KEROSENE_API_HAS(api, screenshot_state)`. No job is
needed: neither call waits.

```cpp
static int32_t g_shot;  // 0: none on its way

static void onShot(void*) {  // a button
    if (!g_shot && g_api->screenshot(g_api->context, NULL, 0, &g_shot) != KEROSENE_OK) g_api->notify(g_api->context, "No screenshot now");
}
static void tick(void*, double) {
    if (!g_shot) return;
    char path[1024];
    const int32_t is = g_api->screenshot_state(g_api->context, g_shot, path, sizeof path);
    if (is == KEROSENE_SHOT_WAITING) return;
    if (is == KEROSENE_SHOT_SAVED) g_api->log(g_api->context, KEROSENE_LOG_INFO, path);
    g_api->notify(g_api->context, is == KEROSENE_SHOT_SAVED ? "Screenshot saved" : "The screenshot failed");
    g_shot = 0;
}
```

- **It takes the next frame,** and the file is written after that. `KEROSENE_OK` only means it was asked for.
- **`path`** is a file in your data folder (`"shots/one.png"`), and a folder in there is made for you. Or a whole path (`"D:\\Pictures\\one.png"`): that folder must
  be there. It ends in `.png`, and a file of that name is replaced. `NULL`: `screenshots/` in your data folder, with the date and time as its name.
- **`overlay`** 0: only the game. 1: with Kerosene's menu, the addons' widgets and other mods' drawing, but only when the player's `ViceHook.ini` has `in_frame=1`
  under `[overlay]`. It's off at first: then they are in a window over the game, and the file has only the game.
- **Your own drawing** isn't in it with `overlay` 0, so you needn't hide your widgets.

| `screenshot_state` answers | |
|---|---|
| `KEROSENE_SHOT_WAITING` (0) | not yet |
| `KEROSENE_SHOT_SAVED` (1) | the file is complete |
| `KEROSENE_SHOT_FAILED` (-1) | it wasn't written, or that's no screenshot of yours |

- It also writes where the file goes into its `path`. That may be `NULL`.
- Kerosene remembers your last 16. An older one answers `KEROSENE_SHOT_FAILED`, even when its file is there.
- **`KEROSENE_LIMIT`:** 2 of yours, or 6 of all addons, are still being saved. Wait for one. The player can't change these numbers.
- **`KEROSENE_BAD_ARG`:** a path that can't be, such as one with `..` in it, or no `out`. **`KEROSENE_ERROR`:** the folder can't be made, or ViceHook refused
  (`ViceHook.log` says why).

The files stay when your addon stops.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has a photo finish, in [`screen.cpp`](../examples/street-race/screen.cpp).

### Gradients and parts of a picture (API 1.4)

**Works in game** (Vodka), in Street Race's display.

Two more `draw_*` calls, for [a widget](#drawing-on-the-screen-hud-widgets-api-13) or [an app on the phone](#apps-on-the-in-game-phone-api-14). Like the others they
only draw inside your draw function. Ask `has_feature` for `"draw_gradient"` and `"draw_image_part"`, or check `KEROSENE_API_HAS(api, draw_image_part)`.

```cpp
static KeroTexture g_icons;  // icons.png: icons of 64 x 64 pixels in a row

static void draw(void*, const KeroHudFrameV1* f) {
    void* c = g_api->context;
    g_api->draw_gradient(c, 0, 0, f->width, f->height, 0x2A2140FF, 0x7A3AB8FF, 0, 16, 0);  // top to bottom, round corners, filled
    g_api->draw_image_part(c, g_icons, 2 * 64, 0, 64, 64, 20, 20, 32, 0, 1);               // the third icon, 32 units wide
}
// in kerosene_addon_init, with icons.png in your own folder (get_data_dir):
// g_icons = api->texture_load(api->context, "icons.png");
```

- **`draw_gradient(x, y, w, h, from, to, across, radius, line)`** fades from `from` to `to`, top to bottom, or left to right with `across` 1. `radius` rounds the
  corners, in units. `line` above 0 draws only the outline, that wide. Either color may be see-through (`0x2A214000`). For a panel with a border and a shadow
  use `draw_box`.
- **`draw_image_part(texture, sx, sy, sw, sh, x, y, w, h, opacity)`** draws the rectangle `sx`, `sy`, `sw`, `sh` of a picture into `x`, `y`, `w`, `h`. The first four are
  the picture's own pixels, from its top left; the others are units. So one picture can hold all your icons.
- **`h` 0** keeps the part's shape, and so does `w` 0. Both 0: one unit for each pixel.
- **Outside the picture** nothing is drawn. A part that's only half in it draws that half, in its place.
- **A TIFF** draws nothing here, as Kerosene can't read its size. Use a PNG.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has panels, a dial and icons from one picture, in [`hud_draw.cpp`](../examples/street-race/hud_draw.cpp), [`icons.cpp`](../examples/street-race/icons.cpp).

### Finding folders (API 1.4)

By [Yannam-Builds](https://github.com/Yannam-Builds) ([pull request #381](https://github.com/ACDevkit/Kerosene/pull/381)).

- `get_game_dir` gives the game's root folder, whatever the game runs on. Kerosene looks for it on another thread, so the
  first call usually returns `KEROSENE_NOT_FOUND`: ask again from your tick until it's there, not only once in your init.
  After that it answers at once. A player can name the folder with `game_folder=` in `settings.ini`.
- `get_tools_dir` gives `mods\Kerosene\tools\`, a place all addons share for programs the player installed, such as
  `ffmpeg`. Kerosene makes the folder but puts nothing in it: check that the file you want is there.

```cpp
if (KEROSENE_API_HAS(api, get_tools_dir)) {  // not there before Kerosene 0.15.0
    char game[1024], tools[1024];
    if (api->get_game_dir(ctx, game, sizeof game) == KEROSENE_OK) { /* "D:\\Games\\GTA VI\\" */ }
    if (api->get_tools_dir(ctx, tools, sizeof tools) == KEROSENE_OK) { /* "...\\mods\\Kerosene\\tools\\" */ }
}
```

ViceHook plugins and Lua mods get the same from the `kerosene.paths` service: `mods_dir`, `data_dir`, `tools_dir` and
`game_dir` (`""` until it's found). In Lua:

```lua
vh.on("mymod.paths", function(name, v) if v.result == 0 then vh.notify(v.reply.tools_dir) end end)
vh.emit("kerosene.call", {service = "kerosene.paths", reply = "mymod.paths"})
```

### Does it work here? (API 1.4)

Some calls need a newer Kerosene, a newer ViceHook, or something this version of the game doesn't have. Ask first, and
tell the player instead of failing.

**The first thirty-five names in the table below, up to `ped_dressed`, are in 0.15.0, so they can say yes (`game_alert` and `sound`: unknown).** The other seven are
planned: their calls aren't in `kerosene_addon.h` yet, so their answer is no, and they may still change.

```cpp
void* ctx = api->context;
char why[256] = "This needs Kerosene 0.15.0 or newer.";
if (KEROSENE_API_HAS(api, has_feature) && api->has_feature(ctx, "vehicle_handling", why, sizeof why)) {
    // yes or unknown: the vehicle_handling_* calls are there, so use them
} else {
    api->notify(ctx, why);  // "Needs ViceHook 0.22.0 or newer. You have 0.20.0: ..."
}
```

| Answer | | Means |
|---|---|---|
| 0 | `KEROSENE_FEATURE_NO` | Don't call it. This Kerosene doesn't have it, or ViceHook can't do it here |
| 1 | `KEROSENE_FEATURE_YES` | It's there, and ViceHook says it works in this game |
| 2 | `KEROSENE_FEATURE_UNKNOWN` | It's there and safe to use, but only trying tells whether it works (`game_alert`, `sound`, `catalog`, `thumbnail`, `texture_replace`) |

- **The name** is one from the first column below, exactly as written: `"marker"`, not `"marker_add"`. A misspelled name
  also answers no and tells the player to get a newer Kerosene, so look in `ViceHook.log` for `has_feature: this Kerosene has
  nothing called` while you test. Calls from API 1.3 and older have no name here: check those with `KEROSENE_API_HAS`.
- **Yes or unknown** means every call of that name is there, so you needn't check each with `KEROSENE_API_HAS`. (For an
  event: this Kerosene sends it.) Treat unknown like yes: make the call and look at what it returns. Yes isn't a promise
  either: a call can still fail (no car there, a limit reached).
- **`why`** is one sentence in the player's language, up to about 200 bytes; for unknown it says so too, and for yes it's `""`.
  `notify` shows its first 120 characters, one message at a time, and the text of a live row 127 bytes. The description
  of a row has room for all of it, and for several features. Give `NULL` and 0 when you don't want it.
- The answer stays the same while your addon runs, so asking once in your init is enough. Only `phone_app` can change. After a no, Kerosene looks
  again a minute later, three times in all. And a yes becomes a no if the phone's screen stops taking pictures: phone apps then stay closed until Kerosene starts again.
- Leave `abi_minor` at 3 or less, or an older Kerosene doesn't start your addon at
  all, and it can't tell the player anything.
- **The short examples on this page leave the question out,** so they stay short. The easiest way is to ask once, in your init:

```cpp
static bool g_has14;  // at the top of your file

// in kerosene_addon_init:
g_has14 = KEROSENE_API_HAS(api, draw_image_part);  // the last call of API 1.4: when it's there, all of them are
```

  Only add the rows that use 1.4 calls when `g_has14` is true: calling one that isn't there crashes your addon. When the call is there but ViceHook can't do
  it, it returns `KEROSENE_ERROR` and nothing breaks.


| Name | For | Calls (from `money` on: planned) |
|---|---|---|
| `vehicle_handling` | Weight, grip, brakes, steering and gears of one car | `vehicle_handling_get`, `vehicle_handling_set`, `vehicle_handling_reset` |
| `vehicle_plate` | License plates | `vehicle_plate_get`, `vehicle_plate_set` |
| `vehicle_siren_traffic` | Traffic that reacts to a siren | `vehicle_siren_traffic` |
| `marker` | Markers on the game's map | `marker_add`, `marker_add_entity`, `marker_move`, `marker_remove` |
| `marker_look` | A marker's icon, color and size | `marker_look` |
| `game_objective` | The game's objective text | `game_show`, `game_hide`, `game_poll`, `game_info` |
| `game_hint` | The game's hints | `game_show`, `game_hide`, `game_poll`, `game_info` |
| `game_subtitle` | The game's subtitles | `game_show`, `game_hide`, `game_poll`, `game_info` |
| `game_notice` | The game's notices | `game_show`, `game_hide`, `game_poll`, `game_info` |
| `game_prompt` | The game's button prompts | `game_show`, `game_hide`, `game_poll`, `game_info` |
| `game_alert` | The game's pop-ups | `game_show`, `game_hide`, `game_poll`, `game_info` |
| `sound` | Sounds that come from a place in the world | `sound_play_at`, `sound_move`, `sound_volume`, `sound_stop`, `sound_is_playing` |
| `radio_station` | Radio stations of your own | `radio_station_add`, `radio_station_tune`, `radio_station_now`, `radio_station_remove` |
| `world_list` | The peds, vehicles, objects and pickups that are loaded | `world_list` |
| `entity_owner` | Which addon owns what | `entity_owner_set`, `entity_owner_get` |
| `spawn_budget` | How much can still be spawned | `spawn_budget` |
| `picture_preset` | Picture presets | `picture_preset_set`, `picture_preset_clear`, `picture_preset_state` |
| `picture_value` | Exposure, light and colour | `picture_value_get`, `picture_value_set`, `picture_value_clear` |
| `ped_body` | The shape of a ped's body | `ped_body_get`, `ped_body_set`, `ped_body_clear`, `ped_body_info` |
| `ped_bone_turn` | Turning bones | `ped_bone_turn`, `ped_bone_clear` |
| `ped_bone_move` | Moving and resizing bones | `ped_bone_move`, `ped_bone_scale`, `ped_bone_clear` |
| `ped_worn` | What a ped wears | `ped_worn_list` |
| `ped_worn_equip` | Dressing and undressing a ped | `ped_worn_equip`, `ped_worn_remove`, `ped_worn_clear` |
| `game_value` | Live game values, such as gears and engine revs | `game_value_get`, `game_value_set`, `game_value_clear`, `game_value_info` |
| `phone_app` | An app on the phone's home screen | `phone_app_add`, `phone_app_remove`, `phone_app_open`, `phone_app_close`, `phone_app_redraw`, `phone_is_open` |
| `weapon_give` | Giving weapons | `weapon_find`, `weapon_give` |
| `weapon_ammo` | The weapons on a ped, and their ammo | `weapon_list`, `weapon_ammo_get`, `weapon_ammo_set` |
| `weapon_stat` | How a weapon shoots, such as its spread | `weapon_stat_get`, `weapon_stat_set`, `weapon_stat_clear` |
| `wheel_item` | Weapons in the player's weapon wheel | `wheel_item_add`, `wheel_item_remove` |
| `screenshot` | Saving a screenshot | `screenshot`, `screenshot_state` |
| `draw_gradient` | Drawing a gradient | `draw_gradient` |
| `draw_image_part` | Drawing a part of a picture | `draw_image_part` |
| `wheel_item_chosen` | Event: a weapon of `wheel_item_add` taken in hand | `KEROSENE_EVENT_WHEEL_ITEM_CHOSEN` |
| `phone_select` | Event: something chosen on the phone | `KEROSENE_EVENT_PHONE_SELECT` |
| `ped_dressed` | Event: the game dressed a ped | `KEROSENE_EVENT_PED_DRESSED` |
| `money` | Story cash | `money_get`, `money_add` |
| `item_give` | Giving items | `item_give` |
| `item_count` | Counting items | `item_count` |
| `shop_item` | What shops sell | `shop_item_add`, `shop_item_remove` |
| `catalog` | The game's lists of vehicles, weapons and more | `catalog_get` |
| `thumbnail` | Pictures for those lists | `thumbnail_get` |
| `texture_replace` | Swapping textures | `texture_replace`, `texture_restore` |

*In a whole addon:* [Street Race](../examples/street-race/README.md) has every part asked for once, and a page that shows the answers, in [`kero.cpp`](../examples/street-race/kero.cpp).

### The Workshop (API 1.3)

Kerosene 0.13.5 and later install addons from the [Workshop](WORKSHOP.md). Three things help an addon that's on it.

**The manifest.** One line at file scope, with the same id and version `kerosene_addon_info` gives:

```cpp
KEROSENE_ADDON_MANIFEST("io.github.you.hello", "Hello", "1.0.0", 0);  // the last value: the oldest API minor version it needs
```

It exports `kerosene_addon_manifest`, a constant tools read from the `.asi` without running it
(`node tools/workshop/kws.mjs inspect MyAddon.asi` shows it, with the addon's exports and imports). Kerosene compares it
with `kerosene_addon_info` when the addon loads and writes a line in `ViceHook.log` if the ids differ. An addon without a
manifest still loads everywhere, and still goes on the Workshop.

**Knowing about updates.** `get_workshop_info` fills a `KeroWorkshopInfoV1` (set its `size` first):

```cpp
if (KEROSENE_API_HAS(api, get_workshop_info)) {
    KeroWorkshopInfoV1 w = {sizeof w};
    if (api->get_workshop_info(api->context, &w) == KEROSENE_OK && (w.flags & KEROSENE_WORKSHOP_UPDATE_AVAILABLE))
        api->notify(api->context, "A new version is on the Workshop");
}
```

| Flag | |
|---|---|
| `KEROSENE_WORKSHOP_INSTALLED` | the Workshop installed this addon (`installed_version` says which) |
| `KEROSENE_WORKSHOP_LISTED` | the Workshop lists it (`latest_version` is the newest there) |
| `KEROSENE_WORKSHOP_UPDATE_AVAILABLE` | a newer version is on the Workshop |
| `KEROSENE_WORKSHOP_UPDATE_STAGED` | a newer version is in place and starts at the next plugin reload |
| `KEROSENE_WORKSHOP_REVOKED` | the version installed was taken off the Workshop (Kerosene switches it off) |

`KEROSENE_ERROR` means the Workshop has never heard of the addon (not listed, not installed by it). The call downloads
nothing: it answers from what the Workshop already has. `KEROSENE_EVENT_ADDON_UPDATE_READY` tells you when a new
version was put in place.

The Workshop knows your addon by its `.asi`'s file name: the item whose files include it.

**A link to its page.** `open_workshop_page(ctx, nullptr)` opens your addon's Workshop page (pictures, versions, Remove);
another id opens that item, for a theme made for your addon or an addon yours works with. If the player hasn't turned
the Workshop on, the menu opens on its first page, which asks, and the call returns `KEROSENE_NOT_ACTIVE`.

`examples\example-addon` has all three (*More > Workshop*). Don't download or install anything yourself: the Workshop
checks every file against a signed list, and an addon that fetches code is one the team won't mark checked.

### Drawing on the screen: HUD widgets (API 1.3)

Kerosene 0.13.5 and later let an addon draw on the screen: a speedometer, a minimap, a timer, markers over the world, a
whole HUD of its own. Each thing you draw is a **widget**: a box of yours that the player can show or hide, move, resize
and fade in **Settings > HUD Widgets**, and that Kerosene hides in clean recording mode (unless the player keeps it).

```cpp
KeroHud g_speedo = 0;

void drawSpeedo(void*, const KeroHudFrameV1* f) {
    void* c = api->context;
    KeroBoxStyleV1 panel = {sizeof panel};
    panel.fill = 0x14101CE6, panel.radius = 16, panel.border = 0xFFFFFF30, panel.border_width = 2;
    api->draw_box(c, 0, 0, f->width, f->height, &panel);           // a rounded panel the size of the widget
    api->draw_arc(c, 70, 74, 54, 8, -130, 130, 0xFFFFFF30);        // the dial: 8 units wide, -130 to 130 degrees
    api->draw_arc(c, 70, 74, 54, 8, -130, -130 + 260 * speed / 200, 0x4FC3FFFF);
    api->draw_text(c, f->width - 20, 70, "88", 56, 0xFFFFFFFF,
                   KEROSENE_TEXT_RIGHT | KEROSENE_TEXT_MIDDLE | KEROSENE_TEXT_SHADOW);
}

// in kerosene_addon_init:
if (KEROSENE_API_HAS(api, hud_create)) {
    KeroHudDescV1 d = {sizeof d};
    d.id = "speedo";                  // yours alone; the player's layout is saved under it
    d.name = "Speedometer";           // shown in Settings > HUD Widgets
    d.width = 280, d.height = 140;    // units
    d.anchor = KEROSENE_ANCHOR_BOTTOM_RIGHT, d.x = -40, d.y = -40;
    d.redraw_hz = 30;                 // draw 30 times a second; Kerosene shows the last drawing between
    d.draw = drawSpeedo;
    g_speedo = api->hud_create(api->context, &d);
}
// in your tick: only in a vehicle
api->hud_set_visible(api->context, g_speedo, inVehicle);
```

**Units.** You draw in units: one unit is one pixel of a 1080-pixel-tall window at 100% size, with the origin at the
box's top left, x to the right and y down. Kerosene scales and places the drawing, so a widget looks the same at 720p,
1440p and 4K, wherever the player puts it and at any size they pick. `KeroHudFrameV1` tells your draw function the box's
size (`width`, `height`), how many window pixels a unit is now (`scale`, for one-pixel lines), the time and the time
since the last draw. Colours are `0xRRGGBBAA` everywhere.

**When draw is called.** `redraw_hz` says how often: 0 every frame, 30 for something that moves, 10 for numbers, 2 for
text that rarely changes. Between two draws Kerosene keeps showing your last drawing, and ViceHook repaints the screen
only when the drawing changes, so a lower rate costs less. `KEROSENE_HUD_ON_DEMAND` draws only when you call
`hud_redraw` (a picture that changes when something happens). Kerosene also draws again whenever the player changes the
widget's size. While the player has the widget's settings open, the frame has `KEROSENE_FRAME_EDITING`: draw what it
looks like even if there's nothing to show (a speedometer on foot), and the widget is shown and framed so it can be
placed. The `draw_*` calls only draw inside your draw function (anywhere else they do nothing, and `ViceHook.log` says so
once). A draw that crashes counts as a fault of your addon, like any other call.

**Where it is.** `anchor` (`KEROSENE_ANCHOR_TOP_LEFT` ... `KEROSENE_ANCHOR_BOTTOM_RIGHT`, nine points) is the corner,
edge or middle the widget keeps to; `x` and `y` move it from there in units, + right and down. That's only where it
starts: the player can change all of it, and the size (25% to 400%) and opacity, per widget, and the size of all of them
together. `hud_get_info` says where it is now and whether it shows. `KEROSENE_HUD_FULLSCREEN` makes a widget the whole
window (never moved or resized): for markers over the world, with `world_to_screen`, which turns a game position into a
point in your box. `KEROSENE_HUD_HIDE_IN_MENU` hides it while the menu is open, `KEROSENE_HUD_OFF_BY_DEFAULT` leaves it
off until the player turns it on. `hud_set_visible` is your own switch (both yours and the player's must be on).

| Call | Draws |
|---|---|
| `draw_rect(x, y, w, h, color)` | a filled rectangle, on whole pixels |
| `draw_box(x, y, w, h, &style)` | a panel: `fill`, a gradient to `fill_to` (top to bottom, or `horizontal`), rounded corners (`radius`), a `border`, a soft `shadow` |
| `draw_line(x0, y0, x1, y1, width, color)` | a smooth line, flat ends (width 0: the thinnest) |
| `draw_lines(xy, count, width, color, closed)` | a line through many points, with round joins (a graph, a route) |
| `draw_poly(xy, count, color)` | a filled shape of 3 to 64 points (an arrow, a marker) |
| `draw_circle(cx, cy, radius, width, color)` | a disc (width 0) or a ring |
| `draw_arc(cx, cy, radius, width, start, end, color)` | part of a ring, degrees clockwise from 12 o'clock (a gauge); width 0: a pie slice |
| `draw_text(x, y, text, size, color, flags)` | text in the menu's font; `flags`: `KEROSENE_TEXT_LEFT` / `CENTER` / `RIGHT`, `TOP` / `MIDDLE` / `BASELINE` / `BOTTOM`, `SHADOW`, `OUTLINE` |
| `draw_text_ex(x, y, text, &style)` | the same with a `KeroTextStyleV1`: a font, `WRAP` within `max_width` (and `max_lines`), `ELLIPSIS`, line height, shadow or outline colour and size, letter spacing |
| `draw_image(texture, x, y, w, h, opacity)` | a picture; w or h 0 keeps its shape, both 0 its own size |
| `draw_image_glow(texture, x, y, w, h, color)` | a picture's light added to what's under it (a glow), tinted |
| `draw_gradient(x, y, w, h, from, to, across, radius, line)` | (1.4) a rectangle that fades from one color to another ([more](#gradients-and-parts-of-a-picture-api-14)) |
| `draw_image_part(texture, sx, sy, sw, sh, x, y, w, h, opacity)` | (1.4) a part of a picture: one picture can hold all your icons |
| `clip_begin(x, y, w, h, radius)`, `clip_end()` | what's drawn between shows only inside the box (rounded; a circle when w = h = 2 radius); the edge is soft |

`measure_text(text, &style, &height)` gives a text's width and height in units, anywhere, for layouts that fit their
text. `KEROSENE_TEXT_STYLE(size, color)` makes a style with everything else at its default.

**Fonts.** `KEROSENE_FONT_DEFAULT` (Segoe UI Semibold, the menu's), `IMPACT`, `CONDENSED` (Bahnschrift Bold Condensed:
numbers), `SEMICONDENSED`, `LIGHT`, `SERIF` (Georgia): Windows' own, any language. `KEROSENE_FONT_PRICEDOWN` and
`PRICEDOWN_GOLD`: the game's own Pricedown (Latin letters with their accents, and Cyrillic, drawn in their own colours). ViceHook
0.32.0 or later takes it from the player's game files. Until it has, and when it can't, the text is in the default font. `font_load(folder)` loads a font
of your own made of pictures: a folder (in your data folder) with `metrics.txt` and one PNG per character, in the format
`tools\make_font_glyphs.py` makes from a font file (`font cap pad height baseline`, `c code advance width`,
`k a b adjust`; glyphs `065.png` or `w_065.png`).

**Pictures.** `texture_load(path)` takes a PNG, JPEG, BMP, GIF or TIFF (a relative path is in your data folder); it's
decoded the first time it's drawn. `texture_create(width, height, pixels)` makes one from pixels (`0xRRGGBBAA`, row after
row from the top, up to 4096 a side) and `texture_update` gives it new ones: a minimap you draw yourself, a chart.
`uint32_t size[2]; texture_size(ctx, picture, size);` gives its width and height, and `texture_release` lets go of one you don't need any more. `hud_set_size` gives a
widget another box, and `hud_remove` takes it away. Your
widgets, pictures and fonts go when your addon stops. Limits (Addon Settings > Limits): 16 widgets and 256 pictures per
addon, and 8,192 things drawn per widget per draw.

`examples\example-addon` puts its counter on the screen this way (*Show on Screen*), with a ring that fills each minute.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has five widgets, one of them over the whole screen, in [`screen.cpp`](../examples/street-race/screen.cpp), [`hud_draw.cpp`](../examples/street-race/hud_draw.cpp).

### Hotkeys and input (API 1.3)

Kerosene 0.13.5 and later give an addon hotkeys of its own, and the player's keyboard, pad and mouse.

**Hotkeys.** `register_hotkey` gives your addon a key (with Ctrl, Alt or Shift if you like), a pad combo (two buttons
pressed together, as RB + d-pad left opens Kerosene's menu), or both. You pick the defaults; the
player sees it under **Settings > Hotkeys > Addon Hotkeys** and can change it, clear it, or put yours back, and their
choice is kept in `settings.ini`. Since 0.15.0 they can also pick one pad button alone, so `hotkey_get_info`'s `pad` may
have one bit set; your default is still two. Kerosene never lets two things share a key or a combo: a default that's already
Kerosene's, ViceHook's or the emulator's, a Key Binding's or another addon's leaves your hotkey with none (the log says
whose it was), and the player picks another. The same goes for a default that can't be a hotkey (a mouse button, a key
Kerosene has no name for, a pad combo that isn't exactly two buttons): the hotkey is made without it, and the log says
why. `register_hotkey` returns 0 only for a bad id or name, an id you already used, or past Max Hotkeys.

```cpp
KeroHotkey g_radar = 0;

void onHotkey(void*, KeroHotkey h, uint32_t event) {
    if (h == g_radar && event == KEROSENE_HOTKEY_DOWN) radarOn = !radarOn;
}

// in kerosene_addon_init:
if (KEROSENE_API_HAS(api, register_hotkey)) {
    KeroHotkeyDescV1 k = {sizeof k};
    k.id = "radar";                                  // yours alone; the player's key is kept under it
    k.name = "Toggle Radar";                         // its row in Settings > Hotkeys > Addon Hotkeys
    k.description = "Shows or hides the radar.";
    k.key = 'R', k.mods = KEROSENE_MOD_CTRL;         // Ctrl+R (a virtual-key code: 'A'..'Z', '0'..'9', 0x75 for F6)
    k.pad = KEROSENE_PAD_LB | KEROSENE_PAD_Y;        // hold LB, press Y
    k.callback = onHotkey;
    g_radar = api->register_hotkey(api->context, &k);
    api->add_hotkey_row(api->context, page, g_radar);  // the same row on your own page, if you like
}
```

The callback runs on the UI fiber when the key or combo is pressed (`KEROSENE_HOTKEY_DOWN`). With
`KEROSENE_HOTKEY_RELEASE` it's told when it's let go (`UP`), with `KEROSENE_HOTKEY_REPEAT` it runs again while held, as a
held key types (`REPEATED`): a hold-to-boost, a hold-to-zoom. No callback? Read `hotkey_state` in your tick instead:
`KEROSENE_INPUT_DOWN`, `PRESSED`, `RELEASED`, `REPEATED`, by the same rules. `hotkey_remove` takes a hotkey away.

| Flag | |
|---|---|
| `KEROSENE_HOTKEY_IN_MENU` | also while Kerosene's menu is open (by default a hotkey waits for the menu to close: the menu has the keys) |
| `KEROSENE_HOTKEY_KEEP_FROM_GAME` | its key doesn't reach the game (a combination: while its modifiers are held) |
| `KEROSENE_HOTKEY_ON_FOOT`, `KEROSENE_HOTKEY_IN_VEHICLE` | only on foot, only in a vehicle |
| `KEROSENE_HOTKEY_RELEASE`, `KEROSENE_HOTKEY_REPEAT` | told when it's let go; runs again while held |
| `KEROSENE_HOTKEY_OFF_BY_DEFAULT` | no key until the player gives it one (Right on its row puts your defaults on it) |

A hotkey with no modifiers still runs with Shift held (you can sprint and press it), unless Shift with that key is
something else's. Hotkeys wait while the player types in a text box or picks a key, and in Spooner Mode (it has the
keyboard). `hotkey_set_enabled(0)` pauses one (it keeps its key); `hotkey_get_info` says what the player has it on now and
its names (`key_text` "Ctrl+R", `pad_text` "LB + Y", or "L1 + Triangle" on a PlayStation pad), for a prompt such as
"Ctrl+R: radar". Up to 32 hotkeys per addon (Addon Settings > Limits).

**Reading input.** Any time on the UI fiber, this frame's state:

| Call | Gives |
|---|---|
| `key_state(vk)` | `KEROSENE_INPUT_DOWN` (held), `PRESSED` (went down this frame), `RELEASED` (came up), `REPEATED` (a held key's typing repeat). `VK_LBUTTON`, `VK_RBUTTON`, `VK_MBUTTON`: the mouse's buttons |
| `key_modifiers()` | `KEROSENE_MOD_CTRL`, `ALT`, `SHIFT` held now |
| `text_typed(out, capacity)` | the characters typed since the last frame, UTF-8, in the player's keyboard layout (Shift, AltGr); read Backspace, Enter and the arrows with `key_state` |
| `pad_state(&pad)` | `connected`, `kind` (Xbox, PlayStation, Nintendo: which labels to show), `in_use` (the last press was on the pad: show pad prompts), `buttons` / `pressed` / `released` (`KEROSENE_PAD_*`, LT and RT included), both sticks (-1..1, up positive, with a dead zone), both triggers (0..1) |
| `mouse_state(&mouse)` | `inside`, the pointer `x`, `y` (0..1 of the window), `dx`, `dy` (pixels moved since the last frame), `buttons` / `pressed` / `released`, `wheel` (notches this frame) |
| `mouse_in_hud(hud, xy)` | 1 when the pointer is over one of your widgets, with where in it (units): buttons you click |
| `input_name(key, mods, pad, out, capacity)` | "Ctrl+F6", "RB + Y", "Cross", "F6 / RB + Y" |

No key reads as held or pressed while Kerosene's own text box is open (the keys are its; the pad and the mouse still read). With Kerosene's menu open,
its keys move the menu too: check `KEROSENE_STATE_MENU_OPEN` (`get_state`) to leave them alone then. Under larp, Vodka
and SHADDER the game holds the mouse pointer still in the middle of the window for looking around (their cursor lock,
F6, lets it go): x and y stay put, the buttons and the wheel still work.

**Your own screen.** While a screen of yours is open (a phone, a radial menu, a text box in a widget), keep the input
it uses from the game: call `input_capture` every tick while it's open, and simply stop when it closes (it lapses by
itself a moment later, so a crash or a forgotten call never leaves the game without its controls).

```cpp
void onTick(void*, double) {
    if (!phoneOpen) return;
    api->input_capture(api->context, KEROSENE_CAPTURE_KEYBOARD | KEROSENE_CAPTURE_PAD_NAV);
    char typed[32];
    if (api->text_typed(api->context, typed, sizeof typed)) appendToMessage(typed);
    if (api->key_state(api->context, 0x0D) & KEROSENE_INPUT_PRESSED) sendMessage();      // Enter
    if (api->key_state(api->context, 0x1B) & KEROSENE_INPUT_PRESSED) phoneOpen = false;  // Esc
}
```

| `input_capture` flag | Keeps from the game |
|---|---|
| `KEROSENE_CAPTURE_KEYBOARD` | every key. Key Bindings and other addons' hotkeys wait; your own hotkeys and Kerosene's still work, so the menu always opens |
| `KEROSENE_CAPTURE_PAD` | every pad button, both sticks and the triggers: the camera stays still |
| `KEROSENE_CAPTURE_PAD_NAV` | only the d-pad, A and B: the player can still look around and drive |
| `KEROSENE_CAPTURE_MOUSE` | clicks and the wheel over the game's window (ViceHook 0.12.0 and later) |

It returns the flags that took (with Kerosene's pad filter off, `PAD` comes back as `PAD_NAV`). `block_key(vk)` keeps a
single key from the game for this frame (call it every tick too), the rest still reach it.

`examples\example-addon` has two hotkeys (*Pause the Counter*, Ctrl+K or LB + Y, and *Reset the Counter*, off until the
player gives it a key) with their rows on its page, shows the pause key in its widget, and *Type a Name on Screen* opens a
typing box in the widget that keeps the keyboard until Enter or Esc.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has two hotkeys, in [`menu.cpp`](../examples/street-race/menu.cpp).

### Events

An addon can be told when something happens, instead of checking every frame. `subscribe(ctx, type, fn, user)`
returns a handle (0 on failure), `unsubscribe(ctx, handle)` drops it. Your function gets a `KeroEventV1`: its `type`,
the `time` in seconds, and `data` / `data_size` (cast `data` to the struct the table names).

| Event | Data |
|---|---|
| `KEROSENE_EVENT_MENU_OPENED`, `_MENU_CLOSED` | none |
| `KEROSENE_EVENT_ENTITY_SPAWNED` | `KeroEntitySpawnedV1`: kind (ped or vehicle), model key, entity reference. Only for peds and vehicles Kerosene creates, other addons' spawn calls included (not your own; not the ped made for the player's own body on a model change: that is `PLAYER_MODEL_CHANGED`; never for props) |
| `KEROSENE_EVENT_PLAYER_MODEL_CHANGED` | `KeroModelChangedV1`: old and new model key: Kerosene changed the player's model (the model changer and other rows that do), or put the old one back |
| `KEROSENE_EVENT_EFFECTS_OFF` | none: *Turn Everything Off* was used, or Kerosene's settings were reset; switch off what your addon applies |
| `KEROSENE_EVENT_DATA_RELOADED` | none: *Reload Data Files* finished |
| `KEROSENE_EVENT_TELEPORTED` | `KeroTeleportedV1`: where the player was put (x, y, z) and whether it is water |
| `KEROSENE_EVENT_CLEAN_MODE_CHANGED` | `KeroCleanModeV1`: clean recording mode switched on or off |
| `KEROSENE_EVENT_ADDON_UPDATE_READY` | (1.3) `KeroAddonUpdateV1`: the Workshop put a new version of an addon in place (its `id` and `version`: check it's yours); it starts at the next plugin reload, so save what you need |
| `KEROSENE_EVENT_PLAYER_SPAWNED`, `_PLAYER_DIED` | (1.3) `KeroPlayerEventV1`: the player's ped (`ped`, an entity reference like a spawn's) and its model key. Spawned is a new player ped (the game starting, a model change, switching character) or the player alive again after dying |
| `KEROSENE_EVENT_VEHICLE_ENTERED`, `_VEHICLE_EXITED` | (1.3) `KeroVehicleEventV1`, once the player sits in it (since 0.15.0; before, it could come at the door): the vehicle (`vehicle`), its model key, and `driver` (1 in the driver's seat). Exited names the vehicle just left |
| `KEROSENE_EVENT_WANTED_CHANGED` | (1.3) `KeroWantedEventV1`: the new star count `level` (0 when it's gone) and the one it `was` |
| `KEROSENE_EVENT_MISSION_STARTED`, `_MISSION_ENDED` | (1.3) none. Only on game build 1.0.2.1 with ViceHook 0.14.1 or later, and they cost something: see below |
| `KEROSENE_EVENT_SAVE_STARTED`, `_SAVE_DONE` | (1.3) none: the game's autosave in free roam began, or finished. Manual saves and mission saves aren't seen |
| `KEROSENE_EVENT_NAMED` | (1.3) `KeroNamedEventV1`: a named event (below). Subscribing to this type is the same as `subscribe_named(ctx, "*", ...)` |
| `KEROSENE_EVENT_ADDON_STARTED`, `_ADDON_STOPPED` | (1.3) `KeroAddonEventV1`: another addon started (its services are there), or stopped, with why ([services and dependencies](#addons-and-services-coming-and-going)) |
| `KEROSENE_EVENT_SERVICE_ADDED`, `_SERVICE_REMOVED` | (1.3) `KeroServiceEventV1`: another addon's service can be called now, or can't any more |
| `KEROSENE_EVENT_WHEEL_ITEM_CHOSEN` | (1.4) `KeroWheelItemEventV1`: the player took a weapon of `wheel_item_add` in hand. Every addon that listens hears it, also about another addon's: compare `weapon` |
| `KEROSENE_EVENT_PHONE_SELECT` | (1.4) `KeroPhoneSelectEventV1`: the player chose something on the in-game phone (see below) |
| `KEROSENE_EVENT_PED_DRESSED` | (1.4) `KeroPedDressedEventV1`: the game dressed a ped (`ped`, and its model key), one event for each (see below) |

Events are only news: an addon can't cancel or change what happened. They arrive on the menu fiber after the action
that caused them, in the order of the Addons page (an addon or service going away is told at once). The data is valid during the call only, so copy what you need; an
entity may stop existing later. A crash in an event function counts like any other.

Kerosene watches the game itself for the player, vehicle, wanted and save events: a few quick checks a frame, only
while some addon subscribes to one of them, on any ViceHook. They arrive at the next frame after the moment itself.
Saves need ViceHook's `autosaveRunning` (0.9.1 and later).

**Story missions cost something.** Only ViceHook knows when a mission starts or ends, and it finds out by searching the
game's script memory (up to 1 GB, a tenth to a third of a second on a long session). ViceHook 0.14.1 and later do this
only while someone subscribes to `mission_started` or `mission_ended`, at most 5% of the time: a short hitch every few
seconds. So subscribe to `KEROSENE_EVENT_MISSION_STARTED` / `_ENDED` only while your addon needs them, and unsubscribe
after. On ViceHook 0.14.0 and older, any subscription on ViceHook's bus made it search twice a second, which made the
game stutter, so there Kerosene never asks: mission events never arrive (the log says so once).

#### Three new events (API 1.4)

**Still to be checked in the game.** ViceHook tells Kerosene about these three, so ask `has_feature` first: `"wheel_item_chosen"`, `"phone_select"`, `"ped_dressed"`.

```cpp
static void KEROSENE_CALL onPhone(void*, const KeroEventV1* e) {
    const KeroPhoneSelectEventV1* p = (const KeroPhoneSelectEventV1*)e->data;
    if (p->home && p->app == KEROSENE_PHONE_APP_CAMERA) g_api->notify(g_api->context, "Smile!");
}
static uint64_t g_model;  // the one you want, from model_key
static void KEROSENE_CALL onDressed(void*, const KeroEventV1* e) {
    const KeroPedDressedEventV1* d = (const KeroPedDressedEventV1*)e->data;
    if (d->model == g_model) g_api->ped_worn_remove(g_api->context, d->ped, 0, "hats");  // these never wear a hat
}
// in kerosene_addon_init:
char why[256];
if (KEROSENE_API_HAS(g_api, has_feature)) {  // not there before Kerosene 0.15.0
    if (g_api->has_feature(g_api->context, "phone_select", why, sizeof why)) g_api->subscribe(g_api->context, KEROSENE_EVENT_PHONE_SELECT, onPhone, NULL);
    if (g_api->has_feature(g_api->context, "ped_dressed", why, sizeof why)) g_api->subscribe(g_api->context, KEROSENE_EVENT_PED_DRESSED, onDressed, NULL);
}
```

- **`KEROSENE_EVENT_WHEEL_ITEM_CHOSEN`:** [Weapons](#weapons-api-14) has an example.
- **`KEROSENE_EVENT_PHONE_SELECT`:** `home` 1: the player chose a tile on the home screen, so its app opens. 0: they chose something inside an app. `app` is the tile that
  last had focus on the home screen. `item` is the game's own number of what was chosen. Nobody knows what it means, so it's only good to compare.
  The game's own apps are `KEROSENE_PHONE_APP_MESSAGES`, `_CONTACTS`, `_CAMERA`, `_FITNESS`, `_GALLERY`, `_SOCIAL`, `_NEWS`, `_WEATHER` and `_SETTINGS` (game
  build 1.0.2.1). Any other number is another app's, such as an addon's. Don't mix this up with `KEROSENE_PHONE_SELECT`: that's a button in [an app of your
  own](#apps-on-the-in-game-phone-api-14).
- **`KEROSENE_EVENT_PED_DRESSED`:** when the game makes a ped, streams one in, or its scripts change what one wears. There are many while you drive through the
  city, so return quickly. More than 64 in one frame are lost (*Max Queued Events*). It doesn't come for clothes that Kerosene or an addon puts on, nor
  for what the game does to that ped in the 3 seconds after. So you may call `ped_worn_equip` in it.

#### Named events: talking to other addons

`emit_event(ctx, name, json)` sends an event of your own, with any JSON you like, to every addon listening for that
name. `subscribe_named(ctx, pattern, fn, user)` listens: the exact name (`"multiplayer.joined"`), everything starting
with something (`"multiplayer.*"`), or every name (`"*"`). It returns a handle for `unsubscribe`, and counts against the
same limit as `subscribe`.

```c
// The sender: a multiplayer addon telling everyone who joined.
char name[96], json[160];
api->json_quote(api->context, playerName, name, sizeof name);  // "Jo \"Jay\"" -> valid JSON whatever the name holds
snprintf(json, sizeof json, "{\"name\":%s,\"slot\":%d}", name, slot);
api->emit_event(api->context, "multiplayer.joined", json);

// Anyone else: a scoreboard, a chat window, a welcome sound.
void KEROSENE_CALL onJoined(void* user, const KeroEventV1* e) {
    const KeroNamedEventV1* n = (const KeroNamedEventV1*)e->data;
    char who[64];
    if (api->json_get(api->context, n->json, "name", who, sizeof who) == KEROSENE_JSON_STRING)
        api->notify(api->context, who);  // n->sender is "multiplayer" (the sender's addon id)
}
api->subscribe_named(api->context, "multiplayer.joined", onJoined, NULL);
```

`KeroNamedEventV1` has the `name`, the `json` text (`json_length` bytes, and a 0 after it), and the `sender`: the
addon id that sent it, or `""` when it came from a ViceHook plugin or a Lua mod. A sender never gets its own event back.

- **Names** are 1 to 128 characters of letters, digits and `_ : . -`. Start yours with your addon's id or a short name
  of your own (`"multiplayer.joined"`, `"chaos.effect_started"`) so two addons don't pick the same one.
  `emit_event` refuses the game's names (`player_died` and the rest), ViceMenu's (`menu_opened`, `menu_closed`,
  `mod_loaded`, `mods_reloading`) and anything starting `kerosene.`.
- **JSON** must be valid (Kerosene checks it, and logs why when it isn't) and at most 32 KiB. NULL or `""` sends `null`.
  Agree on its shape with the addons that listen, and add fields rather than changing old ones.
- **When**: never inside the `emit_event` call. The other addons get it at the next frame, on the menu fiber, in the
  order of the Addons page, so `emit_event` is safe from anywhere, a job on the worker fiber included.
- **Limits**: up to `addon_max_events` x 4 named events (at least 256) wait for the next frame, apart from Kerosene's
  own; past that `emit_event` returns `KEROSENE_QUEUE_FULL` until the next frame. Every other type of event
  has room of its own (`addon_max_events`), so named events never cost anyone the game's (before 0.15.0 they could).
  Send one event with an array rather than hundreds a frame.
- `emit_event` returns `KEROSENE_OK`, `KEROSENE_BAD_ARG` (the name or the JSON), `KEROSENE_QUEUE_FULL`, or
  `KEROSENE_NOT_ACTIVE` while your addon is stopped.

#### ViceHook plugins and Lua mods

Named events also go out on ViceHook's event bus, so an addon's `emit_event("chat.message", ...)` reaches a Lua mod's
`vh.on("chat.message", function(name, value) ... end)`. The other way, a Lua mod's `vh.emit("chat.message", {...})` reaches every addon
listening (with `sender` `""`), needs ViceHook 0.14.1 or later: Kerosene listens for these events only while an addon has a
named subscription (it always listens for `kerosene.call`), and for nothing on 0.14.0, where listening made the game stutter. ViceMenu's `menu_opened`,
`menu_closed`, `mod_loaded` and `mods_reloading` come in as named events too. Events between addons never need the
bus, on any ViceHook.

Kerosene's own events go out on the bus as well, for plugins and mods that aren't addons. Addons use the typed events
for these, so they aren't handed to addons a second time as named ones.

| Name | JSON |
|---|---|
| `kerosene.menu_opened`, `kerosene.menu_closed` | `{}` |
| `kerosene.effects_off` | `{}`: *Turn Everything Off* was used |
| `kerosene.data_reloaded` | `{}` |
| `kerosene.teleported` | `{"x":..,"y":..,"z":..,"water":false}` |
| `kerosene.model_changed` | `{"old":"0x..","new":"0x.."}`: the model keys, as text (a 64-bit number doesn't fit in JSON's) |
| `kerosene.clean_mode` | `{"on":true}` |
| `kerosene.addon_update_ready` | `{"id":"..","version":".."}` |
| `kerosene.addon_started`, `kerosene.addon_stopped` | `{"id":"..","name":"..","version":".."}`; stopped adds `"reason":"off"` (or `faulted`, `waiting`, `gone`) |
| `kerosene.service_added`, `kerosene.service_removed` | `{"name":"..","provider":"..","kind":"function"}` (or `interface`) |

A plugin or Lua mod can also call an addon's service by sending `kerosene.call` (see [From ViceHook plugins and Lua
mods](#from-vicehook-plugins-and-lua-mods)).

#### Reading and writing JSON

Two calls save you a JSON library:

- `json_get(ctx, json, path, out, capacity)` puts one value into `out` and returns its kind: `KEROSENE_JSON_STRING`,
  `_NUMBER`, `_BOOL`, `_NULL`, `_ARRAY`, `_OBJECT`, or `KEROSENE_JSON_NONE` (-1) when it isn't there or the text isn't
  JSON (`out` is then empty). The path is keys and array positions joined by dots: `"name"`, `"players.0.name"`,
  `"pos.x"`; `""` is the whole thing (so a key with a dot in its name can't be reached). End it with `#` for a count:
  `"players.#"` is how many players, `"pos.#"` how many keys, `"name.#"` how many bytes a string has. JSON nested
  more than 64 levels deep isn't read (`KEROSENE_JSON_NONE`). A string comes out without its quotes, a number as text (`atof` / `atoi` it), a bool as `true` or
  `false`, an array or object as compact JSON (read it again with `json_get`). Reading many values from the same text
  in a row is fast: Kerosene keeps the last text it read.
- `json_quote(ctx, text, out, capacity)` writes `text` as a JSON string, quotes and escapes included, for building
  JSON with `snprintf`. It returns the length the whole result needs.

Both cut what they write to fit `capacity` at a whole character (and always end it with a 0).

### Services and dependencies (API 1.3)

Addons can build on each other. A **library** addon offers what it does to every other addon; an addon that **needs**
another says so, and Kerosene does the rest: it starts them in order, says what's missing, installs it from the
Workshop along with it, and stops and restarts them together. Frameworks, a shared wallet or inventory, a multiplayer
core with add-ons of its own, add-ons for add-ons: `examples\library-addon` (Wallet and Bounties) shows all of it in
two small files.

#### Needing another addon

Say what you need once, at file scope, beside `KEROSENE_ADDON_MANIFEST`:

```c
KEROSENE_ADDON_REQUIRES("io.github.you.multiplayer >= 1.2", "? io.github.you.voice", "! io.github.someone.oldchat");
```

One string each: the addon's id, then the versions it must match.

| Line | Means |
|---|---|
| `"io.x.lib"` | You need it, any version |
| `"io.x.lib >= 1.2"` | You need 1.2 or later. Also `> 1.2`, `<= 2.0`, `< 2` and `= 1.4.1` (or `==`); several at once: `">= 1.2 < 2"` (a comma between them is fine), up to 8 in a line (`^` counts as two). `*` is any version |
| `"io.x.lib 1.2"` | A version on its own: 1.2 or later |
| `"io.x.lib ^1.2"` | 1.2 or later, before 2.0 (the next version that may break it); `^0.3` is any 0.3.x |
| `"? io.x.lib"` | Optional: if it's installed you start after it, if not you start without it |
| `"! io.x.lib"` | You can't run beside it (with versions: only beside those versions) |
| `"kerosene >= 0.13.5"` | Kerosene itself (its `-alpha` tag doesn't count) |

Versions compare part by part, as numbers: 1.10 comes after 1.9, and 1.2 is 1.2.0. A pre-release comes before its
release (1.2.0-beta before 1.2.0), and a leading `v` or build metadata (`+...`) doesn't count. You can have up to 32
lines of up to 127 characters.

What Kerosene does with it:

- **Order.** Everything the module scan finds starts together at its end, what's needed first, whatever order the
  files were found in. An optional one that's installed starts before you too. So in your `kerosene_addon_init`, what
  you require is already running, with its services published: you can call them there.
- **Waiting.** While something you need isn't installed, is switched off, failed, is too old or is waiting itself,
  you don't start: you wait. *Addon Settings* shows *Waiting* with the reason in a row of its own (*Needs Kerosene
  Multiplayer 1.2 or later (1.0 is here)*), the log says it too, and the player is told once. You start the moment
  you can: when they switch it on, install it (a rescan or a reload finds it), or switch off the addon you can't run
  beside.
- **Getting it.** If the Workshop lists the addon that's missing, the waiting addon's rows include *Get ...*, which
  opens its page. Installing an addon from the Workshop installs what it needs too, and what that needs: each one the
  Workshop lists and the player doesn't have.
- **Stopping together.** When something you need stops, you stop too and then wait. If the player switched it off or removed it,
  you stop first, so your `kerosene_addon_shutdown` runs while it still works. If it crashed too often or its file is gone, its services
  are already gone then. When it's back you start again by yourself
  (`init_reason` is `KEROSENE_INIT_DEPENDENCY`), and the player is told what else stopped. An optional one stopping
  doesn't stop you: you hear about it (`KEROSENE_EVENT_ADDON_STOPPED`).
- **The end.** On *Unload Kerosene*, addons stop in the reverse order they started: you stop before what you need. A plugin reload
  unloads them all at once, without `kerosene_addon_shutdown`.
- **Loops.** Two addons that need each other never start; their rows say so.
- **A line that can't be read** stops the addon from starting (a dependency left out could crash it), and its row says
  which line. `kws inspect` and `kws pack` read your lines the same way, and refuse one Kerosene couldn't read.

#### Offering services

A service is a function of yours that other addons call by name, with JSON in and JSON out:

```c
static int32_t KEROSENE_CALL addScore(void* user, const KeroCallV1* call) {
    char points[16];
    if (api->json_get(api->context, call->json, "points", points, sizeof points) != KEROSENE_JSON_NUMBER)
        return KEROSENE_BAD_ARG;                            // called wrongly: the caller gets this code
    g_score += atoi(points);
    char reply[48];
    snprintf(reply, sizeof reply, "{\"score\":%d}", g_score);
    return api->call_reply(api->context, call, reply);      // the JSON that goes back to the caller
}

api->publish(api->context, "scores.add", addScore, NULL);   // in kerosene_addon_init
```

- **Names** follow the rules for named events: 1 to 128 letters, digits and `_ : . -`. Start yours with your addon's
  name. One name, one service: publishing a name that's taken (by anyone, you included) returns `KEROSENE_DUPLICATE_ID`,
  and `kerosene.*` is Kerosene's. `unpublish` takes one of yours away; all of them go when you stop.
- **The call** (`KeroCallV1`) has the service's `name`, its arguments (`json`, already checked to be valid JSON,
  `"null"` when there are none; Kerosene has already parsed them, so `json_get` reads them at once), and the `caller`'s
  addon id (`""` from a ViceHook plugin or Lua mod).
- **The answer.** Return `KEROSENE_OK`, a Kerosene code (`KEROSENE_BAD_ARG` for wrong arguments), or a code of your own
  from 100 up (Wallet's `WALLET_NOT_ENOUGH`). `call_reply` sends JSON back with any of them: valid JSON up to 1 MiB, and
  only inside that call (outside it: `KEROSENE_BAD_HANDLE`). If you call it twice, the last one counts.
- **It runs at once**, inside the caller's call, on whichever fiber they called from: return quickly and never `WAIT`.
  For slow work, post a job and send a named event when it's done. A fault in your service is yours: it counts against
  your addon, and the caller only gets `KEROSENE_ERROR`. The time it takes counts as yours too, not the caller's.
- **Publish in `kerosene_addon_init`**: the addons that need you start after it returns, and can call you from theirs.
- *Addon Settings* lists each addon's services under it, with how often each one was called.

#### Calling a service

```c
const char* reply = NULL;
int32_t r = api->call(api->context, "scores.add", "{\"points\":10}", &reply);
if (r == KEROSENE_OK) {
    char score[16];
    api->json_get(api->context, reply, "score", score, sizeof score);
}
```

`call` runs the service at once and returns its result:

| Result | Means |
|---|---|
| `KEROSENE_OK`, or the service's own code | It ran. `*reply` is its JSON (`"null"` if it sent none) |
| `KEROSENE_NOT_FOUND` | No running addon offers it (the log says so once, not on every call) |
| `KEROSENE_BAD_ARG` | The name or the JSON isn't right (more than 1 MiB too), or the name is an interface |
| `KEROSENE_ERROR` | The service faulted (its addon is blamed, not you) |
| `KEROSENE_LIMIT` | 16 calls were already running inside each other (two services calling each other in a loop) |

`*reply` stays valid until you call again or your function returns: copy what you want to keep. `reply` may be NULL.
You can call from anywhere on the game's thread, a job included, and a service may call others (yours too) while it
runs. A call costs about a microsecond: fine to make many times a frame. For thousands a frame, use an interface.

#### Interfaces: no JSON, no checks

When you need the speed of a plain function call, publish a table of functions:

```c
// In your header, for the addons that use you:
typedef struct WalletApiV1 {
    uint32_t size;                                   // first, and only ever add to the end: users check it
    int64_t(KEROSENE_CALL* balance)(void);
} WalletApiV1;

// In your addon:
static const WalletApiV1 kApi = {sizeof(WalletApiV1), balance};
api->publish_interface(api->context, "wallet.api", &kApi);

// In an addon that requires yours:
const WalletApiV1* w = (const WalletApiV1*)api->get_interface(api->context, "wallet.api");
if (w && w->size >= sizeof(WalletApiV1)) cash = w->balance();
```

`get_interface` returns the pointer, or NULL when there's nothing of that name, the name is a function, or its addon
isn't running. Calls through the pointer go straight into the other addon: Kerosene doesn't check or guard them, and a
fault in one counts as yours. Keep the pointer only while you **require** its addon (you stop before it does). For an
optional one, drop it when `KEROSENE_EVENT_ADDON_STOPPED` or `_SERVICE_REMOVED` names it (they come at once), or get it
again each time (it takes about 25 nanoseconds). The table must stay valid for as long as your addon runs.

#### Finding out what's there

- `has_addon(ctx, "io.x.voice >= 2")` is 1 when a running addon matches a requirement line, and 0 otherwise. That's the
  way to use an optional dependency: `if (api->has_addon(c, "io.x.voice >= 2")) ...`. `"kerosene >= 0.13.5"` works too.
- `addon_info(ctx, id, &status)` gives an addon's `state` (`KEROSENE_ADDON_RUNNING`, `_WAITING`, `_OFF` or `_FAILED`),
  `name` and `version`, or returns `KEROSENE_NOT_FOUND` when it isn't installed. `"kerosene"` is Kerosene itself.
- `service_info(ctx, name, &info)` tells whose a service is (`provider`, and its `version`) and what `kind` it is.
- Kerosene's own services, called like any other: `kerosene.version` (`{"kerosene":"0.15.0-alpha","api":"1.4",
  "game_build":...}`), `kerosene.addons` (every addon: `id`, `name`, `version`, `state`, `why` it waits, and its
  `requires` lines), `kerosene.services` (every service: `name`, `provider` and `kind`) and (1.4) `kerosene.paths`
  ([folders](#finding-folders-api-14)).

#### Addons and services coming and going

| Event | When |
|---|---|
| `KEROSENE_EVENT_ADDON_STARTED` | another addon started (its init is done, so its services are there): on the next frame |
| `KEROSENE_EVENT_ADDON_STOPPED` | another addon stopped, with why (`KEROSENE_STOPPED_OFF`, `_FAULTED`, `_WAITING`, `_GONE`): at once |
| `KEROSENE_EVENT_SERVICE_ADDED` | another addon published a service: on the next frame |
| `KEROSENE_EVENT_SERVICE_REMOVED` | ... and it's gone: at once |

What goes away is told at once, before Kerosene does anything else, so you never use something that's gone. What
comes is told on the next frame (never inside the call that made it), and only if it's still there by then. You're
never told about yourself.

#### From ViceHook plugins and Lua mods

A plugin or Lua mod calls a service by sending `kerosene.call` on ViceHook's event bus. The answer comes back as an
event with the name it gave:

```lua
vh.on("mymod.score", function(name, v)   -- v.service, v.result (0 is OK), v.reply.score, v.id
  vh.notify("Score: " .. v.reply.score)
end)
vh.emit("kerosene.call", {service = "scores.add", args = {points = 10}, reply = "mymod.score", id = 7})
```

`result` is the call's code (0 is `KEROSENE_OK`), `reply` is the service's JSON, and `id` is whatever you sent. The
service sees the caller `""`. This needs ViceHook 0.14.1 or later. Kerosene's own services (`kerosene.version`, `kerosene.addons`,
`kerosene.services` and `kerosene.paths`) always answer; before 0.15.0 they only did while some addon offered a service. At most 64 calls
can wait for the next frame: more than that are lost, without an answer. Plugins and mods also hear `kerosene.addon_started`,
`kerosene.addon_stopped`, `kerosene.service_added` and `kerosene.service_removed` ([ViceHook plugins and Lua
mods](#vicehook-plugins-and-lua-mods)).

#### Your first library, step by step

`examples\library-addon` is a finished one (Wallet, and Bounties, which needs it). To make your own:

1. **Pick what it offers, and its names.** One id for the addon (`io.github.you.wallet`), and a short prefix for
   everything it publishes (`wallet.`): `wallet.balance`, `wallet.give`, `wallet.take`, the event `wallet.changed`,
   the interface `wallet.api`. Write down what JSON each service takes and what it answers.
2. **Write its header** (`wallet.h`): the id, those names, the JSON in a comment, your own codes (from 100:
   `WALLET_NOT_ENOUGH = 100`), and the interface's struct if you have one. Other addons include it; it's also the
   documentation you'll be held to.
3. **Publish in `kerosene_addon_init`**, after checking the API has what you need:
   `if (!KEROSENE_API_HAS(api, publish)) return KEROSENE_UNSUPPORTED_ABI;`, then one `publish` per service. Check
   every argument in each one, and answer with `call_reply`.
4. **Write an addon that uses it.** At file scope, `KEROSENE_ADDON_REQUIRES("kerosene >= 0.13.5",
   "io.github.you.wallet >= 1.2")`; in its init, call the library straight away (it's running), keep its interface if
   you use one, and subscribe to its event.
5. **Build both and install both.** In *Addon Settings*: the library's **Services** row counts what it offers, the
   other addon's **Requires** row lists the library as running. In `ViceHook.log`: the other addon's `requires: ...` line, then the
   library's `loaded, ... service(s)` before the other one's `loaded`.
6. **Try what players will do.** Switch the library off: the other addon stops first and says *Needs Wallet, which is
   switched off*; switch it on: both come back. Take the library's `.asi` out and reload: the other addon waits and
   says it isn't installed. Call your services wrongly on purpose (no arguments, wrong types, huge numbers).
7. **Share both.** List the library on the Workshop under its own id: an addon that needs it then installs it too.

#### Patterns for bigger creations

**A framework others plug into.** The core offers a service to register with; each add-on registers a service of its
own, and the core calls it back. A radio with stations, a phone with apps, a mission system with missions, a HUD with
panels: the core never needs to know its add-ons in advance.

```c
// The core ("radio"): add-ons register stations; the core calls each station's own service for its next song.
static int32_t KEROSENE_CALL addStation(void* user, const KeroCallV1* call) {
    char name[64], service[129];
    if (api->json_get(api->context, call->json, "name", name, sizeof name) != KEROSENE_JSON_STRING ||
        api->json_get(api->context, call->json, "service", service, sizeof service) != KEROSENE_JSON_STRING)
        return KEROSENE_BAD_ARG;
    addStationRow(name, service, call->caller);   // keep the caller's id: drop its stations when it stops
    return KEROSENE_OK;
}
api->publish(api->context, "radio.add_station", addStation, NULL);

// ... later, when the player tunes in:
const char* song = NULL;
if (api->call(api->context, station->service, "{}", &song) == KEROSENE_NOT_FOUND) removeStation(station);  // its addon left

// An add-on, with KEROSENE_ADDON_REQUIRES("io.github.you.radio >= 1.0"), so the core is there in its init:
static int32_t KEROSENE_CALL nextSong(void* user, const KeroCallV1* call) {
    return api->call_reply(api->context, call, "{\"title\":\"Vice Nights\",\"file\":\"songs\\\\vice.mp3\"}");
}
api->publish(api->context, "jazzfm.next_song", nextSong, NULL);
api->call(api->context, "radio.add_station", "{\"name\":\"Jazz FM\",\"service\":\"jazzfm.next_song\"}", NULL);
```

The core subscribes to `KEROSENE_EVENT_ADDON_STOPPED` and drops the stations of the addon it names (it kept
`call->caller`), so a station never outlives its addon. Add-ons can add pages of their own beside the core's, or give
it data (a station's song list in their own folder) through the JSON.

**Slow work, with an answer later.** A service must return quickly, so for anything that waits (loading, spawning,
searching the world) it posts a job and answers with a ticket; the job sends a named event when it's done.

```c
static int g_nextTicket = 1;
static void KEROSENE_CALL scanJob(void* user) {           // on the worker fiber: it may WAIT
    const int ticket = (int)(intptr_t)user;
    int found = scanTheStreet();                           // waits for the game as long as it needs
    char done[64];
    snprintf(done, sizeof done, "{\"ticket\":%d,\"found\":%d}", ticket, found);
    api->emit_event(api->context, "scanner.done", done);              // fine from a job
}
static int32_t KEROSENE_CALL startScan(void* user, const KeroCallV1* call) {
    const int ticket = g_nextTicket++;
    if (api->post_job(api->context, "Street scan", scanJob, (void*)(intptr_t)ticket) != KEROSENE_OK) return KEROSENE_QUEUE_FULL;
    char reply[32];
    snprintf(reply, sizeof reply, "{\"ticket\":%d}", ticket);
    return api->call_reply(api->context, call, reply);
}
// The caller: call "scanner.start", keep the ticket, subscribe_named("scanner.done") and match it.
```

**Shared state.** One addon owns something (cash, an inventory, a reputation, a save slot) and is the only one that
changes it: services to change it, a named event when it changed, and an interface or a cheap service to read it.
Everyone sees the same value, and nobody's files fight over it. Wallet is this.

**Better together, fine alone.** An optional dependency (`"? io.x.voice"`) starts first when it's installed; use it
only when it's there, and notice when it comes or goes:

```c
KEROSENE_ADDON_REQUIRES("kerosene >= 0.13.5", "? io.github.someone.voice");

static int g_voice;
static void KEROSENE_CALL onAddon(void* user, const KeroEventV1* e) {
    const KeroAddonEventV1* a = (const KeroAddonEventV1*)e->data;
    if (!strcmp(a->id, "io.github.someone.voice")) g_voice = api->has_addon(api->context, "io.github.someone.voice >= 2");
}
// in kerosene_addon_init:
g_voice = api->has_addon(api->context, "io.github.someone.voice >= 2");
api->subscribe(api->context, KEROSENE_EVENT_ADDON_STARTED, onAddon, NULL);   // installed later, or switched on
api->subscribe(api->context, KEROSENE_EVENT_ADDON_STOPPED, onAddon, NULL);   // switched off (has_addon is 0 by then)
// using it:
if (g_voice) api->call(api->context, "voice.say", "{\"text\":\"Welcome back\"}", NULL);
```

**A Lua front end.** A Lua mod can be the face of an addon: it draws or reacts in Lua and calls the addon's services
through `kerosene.call` (ViceHook 0.14.1 or later). The addon keeps the state and the native work; the Lua side stays
small and easy for others to change.

**Replacing an old addon.** If yours supersedes another, say so: `"! io.github.someone.oldchat"` keeps the two from
running at once, and the player is told to switch one off. With versions, only the versions you clash with:
`"! io.github.someone.oldchat < 2"`.

**Many add-ons, one game.** A multiplayer core can publish `multiplayer.players`, `multiplayer.send` and the events
`multiplayer.joined` / `.left`; a scoreboard, a chat window, voice and a minimap of other players are then separate
addons that each require it, and players pick the ones they want from the Workshop, which installs the core with
whichever they pick first.

#### When something goes wrong

| What you see | Why | What to do |
|---|---|---|
| Your addon waits: *Needs io.x.lib, which isn't installed*, but it is | The id in your requirement line isn't that addon's id (an id, not a file name or display name) | `kerosene.addons`, `kws inspect` or the log's `loaded` line shows its real id |
| *Its requirement "..." can't be read* | A typo in a line (`>= banana`, no id first) | Fix the line; `kws inspect` checks it the same way |
| *Needs X, which needs it too* | Two addons require each other | Make one of the lines optional (`?`), or move what both need into a third library |
| *Can't run beside X* | A `!` line, yours or the other addon's | Working as meant: the player switches one off |
| `call` returns `KEROSENE_NOT_FOUND` in your init | You didn't require that addon (it may start after you), or it publishes after its init | Require it, or call later (on `KEROSENE_EVENT_ADDON_STARTED`) |
| `publish` returns `KEROSENE_DUPLICATE_ID` | Another addon has that name (the log says which) | Start your names with your own prefix |
| `call_reply` returns `KEROSENE_BAD_HANDLE` | It was called outside your service, or with a `call` pointer kept from an earlier call | Reply inside the service; for slow work, use the ticket pattern above |
| `call` returns `KEROSENE_LIMIT` | Services calling each other in a loop (16 deep) | Break the loop: one of them shouldn't call back |
| A reply you kept changed or broke | `*reply` is only valid until your next call | Copy it (or the values you need) before calling again |
| The game crashes in your code after a library was switched off | You kept its interface pointer without requiring it | Require it, or drop the pointer on `KEROSENE_EVENT_ADDON_STOPPED` / `_SERVICE_REMOVED` |
| `took ... ms` lines naming `service ...` | That service is slow (it's timed as its own addon's) | Move the slow part into a job (ticket pattern) |
| A Lua mod's `kerosene.call` gets no answer | ViceHook older than 0.14.1, the service's addon isn't running (`result` is then `KEROSENE_NOT_FOUND`), or the `reply` name can't be used (the log says why) | Update ViceHook; check `kerosene.services`; pick a plain reply name of your own |
| An addon you need was updated and now yours waits (*Needs X 1.2 or later (2.0 is here)*... or the reverse) | Your line's versions don't include the one installed | Widen the line (`>= 1.2`), or update yours for the new version |

Everything Kerosene knows is one call away while you work: `kerosene.addons` (every addon, its state, why it waits,
its lines) and `kerosene.services` (every service and whose it is), from your addon or from a Lua mod.

#### Making a library others can count on

- Ship a header with your `.asi`, as Wallet's `wallet.h` does: your id, each service's name, the JSON it takes and
  gives back, your own codes, and your interface's struct.
- Never change what a service name means. Add fields to its JSON rather than change old ones, add new services for new
  things, and add to the end of your interface's struct (users check `size`). Then `"io.x.lib >= 1.2"` keeps working
  for every 1.x.
- Raise your version when you add something, so others can ask for it (`>= 1.3`), and the major version only when you
  break something (anyone asking for `^1.2` won't start against a 2.0 that could break them).
- Check every argument: anyone can call you. Return `KEROSENE_BAD_ARG` for wrong ones, and your own codes for the rest.
- Keep services quick. Anything that has to wait goes in a job, with a named event when it's done.
- List your library on the Workshop under its own id (its manifest's): addons that need it then get it installed
  along with them.
- Before each release: build against the newest `kerosene_addon.h`; try it with the addons that use it, and with an
  older one of theirs; switch it off and on while they run; run it once without the things it needs (an optional
  dependency missing, Kerosene's Workshop off); and read `ViceHook.log` for `took`, refusals and faults.

*In a whole addon:* [Street Race](../examples/street-race/README.md) has a race that other addons can start, in [`share.cpp`](../examples/street-race/share.cpp).

### Return codes

| Value | Name | Means |
|---|---|---|
| 0 | `KEROSENE_OK` | It worked |
| 1 | `KEROSENE_ERROR` | Something failed: `ViceHook.log` says what |
| 2 | `KEROSENE_BAD_ARG` | A null or out-of-range argument (a model of the wrong kind, a name or JSON `emit_event` or `call` won't take, a struct whose `size` isn't set); (1.4) a message that's too long or not UTF-8, a game value that can only be read, a part of the body where a piece of clothing is asked for, or a path that can't be a screenshot's |
| 3 | `KEROSENE_BAD_HANDLE` | That page, row, widget, picture, hotkey or entity isn't yours, or is gone (`call_reply`: not inside that call); (1.4) that vehicle or ped is gone, or is something else |
| 4 | `KEROSENE_QUEUE_FULL` | Too many of your jobs, or too many named events, wait: try again next frame |
| 5 | `KEROSENE_UNSUPPORTED_ABI` | Return it from `kerosene_addon_init` when the API is one you weren't built for |
| 6 | `KEROSENE_DUPLICATE_ID` | (1.3) A service of that name is published already. (An addon whose id another loaded addon has isn't started at all: the log says so) |
| 7 | `KEROSENE_LIMIT` | A limit was reached (Addon Settings > Limits), a buffer was too small (`get_data_dir`), or 16 service calls ran inside each other; (1.4) what all addons share is used up (Shared Limits), too many new messages, sounds, stations or changes of clothes came at once (`game_show`, `sound_play_at`, `radio_station_add`, `ped_worn_equip`, `ped_worn_remove`), too many of your screenshots are still being saved, the ped has no room for that weapon (`weapon_give`), or a buffer was too small (`get_game_dir`, `get_tools_dir`, `vehicle_plate_get`, `entity_owner_get`) |
| 8 | `KEROSENE_NOT_ACTIVE` | Your addon is off, faulted or going away (`open_workshop_page`: the Workshop is off) |
| 9 | `KEROSENE_NOT_IN_JOB` | (1.2) A spawn call made outside one of your jobs; (1.4) `weapon_give` or `wheel_item_add` too |
| 10 | `KEROSENE_NOT_FOUND` | (1.3) No running addon offers that service, or no such addon is installed; (1.4) the game's folder isn't known yet (`get_game_dir`), the car has no plate text (`vehicle_plate_get`), your sound file or folder of songs isn't there, nobody owns that (`entity_owner_get`), this game has no such picture name, the ped hasn't got that body part, bone or piece of clothing (always when you change a child), there's no game value of that name, an index is past the end (`ped_body_info`, `game_value_info`), or the ped or the game has no such weapon |
| 11 | `KEROSENE_BUSY` | (1.4) The player's own setting in Kerosene has it now, and that one wins: nothing of yours was changed. `weapon_give`, `wheel_item_add`: the ped owns that weapon, but it's in their weapon locker |
| 100+ | (yours) | (1.3) A service's own answer: anything from 100 up is the service's to mean (its header says what) |

### Types, flags and constants

Everything else `kerosene_addon.h` defines, grouped. The header itself has a comment on every one.

#### Handles

Numbers Kerosene gives you for the things you make. 0 means none (or the call failed). They are only valid for your addon, until it stops.

| Type | Is |
|---|---|
| `KeroMenu` | a page (`menu_create`) |
| `KeroItem` | a row (`add_*`); a removed row's handle is never reused |
| (1.3) `KeroHud` | a HUD widget (`hud_create`) |
| (1.3) `KeroTexture` | a picture (`texture_load`, `texture_create`) |
| (1.3) `KeroFont` | a font: a `KEROSENE_FONT_*` or one `font_load` gave |
| (1.3) `KeroHotkey` | a hotkey (`register_hotkey`) |
| (1.4) `KeroMarker` | a marker on the game's map (`marker_add`, `marker_add_entity`) |
| (1.4) `KeroSound` | a sound that plays (`sound_play_at`) |
| (1.4) `KeroStation` | a station of the car's radio, yours (`radio_station_add`) or the game's |
| (1.4) `KeroPhoneApp` | an app of yours on the in-game phone (`phone_app_add`) |

#### Your functions

The functions you hand Kerosene. Every one gets your `user` pointer back first. All run on the menu fiber and must return quickly, except a job, which runs on the worker fiber and may `WAIT`. In C, declare them `KEROSENE_CALL` (on 64-bit Windows a plain function is the same).

| Type | Called | With |
|---|---|---|
| `KeroActionFn` | a button is pressed (`add_action`) | `(user)` |
| `KeroToggleFn` | a switch changes (`add_toggle`) | `(user, value)`: 0 or 1 |
| `KeroIntFn` | a whole number or a list changes (`add_int`, `add_list`) | `(user, value)`: the number, or the list's index |
| `KeroFloatFn` | a decimal number changes (`add_float`) | `(user, value)` |
| `KeroStringFn` | text is typed and confirmed (`add_text_input`) | `(user, text)`: UTF-8; the player can type up to 40 characters |
| `KeroTextFn` | a live row is drawn (`add_info`) | `(user, out, capacity)`: write its text into `out`, UTF-8, ending in a 0 |
| `KeroTickFn` | every frame (`register_tick`) | `(user, dt_seconds)`: seconds since the last frame |
| `KeroJobFn` | on the worker fiber (`post_job`) | `(user)`: may `WAIT` |
| `KeroEventFn` | an event arrives (`subscribe`, `subscribe_named`) | `(user, event)`: a `KeroEventV1` |
| (1.3) `KeroHudDrawFn` | a widget draws (`hud_create`); (1.4) an app on the phone draws (`phone_app_add`) | `(user, frame)`: a `KeroHudFrameV1` |
| (1.3) `KeroHotkeyFn` | a hotkey is pressed (`register_hotkey`) | `(user, hotkey, event)`: `KEROSENE_HOTKEY_DOWN`, `_UP` (with `RELEASE`) or `_REPEATED` (with `REPEAT`) |
| (1.3) `KeroServiceFn` | another addon calls your service (`publish`) | `(user, call)`: a `KeroCallV1`; return `KEROSENE_OK`, an error, or a code of your own of 100 or more |
| (1.4) `KeroPhoneEventFn` | your app on the phone opens, closes or gets a button (`phone_app_add`) | `(user, event)`: a `KeroPhoneEventV1`; return 1 for `KEROSENE_PHONE_BACK` to stay open, else 0 |

#### What Kerosene tells you

Fields of the API table (`KeroseneApiV1`) besides its calls, and of your `KeroseneAddonInfoV1`.

| Field | Means |
|---|---|
| `api->size` | how big this Kerosene's table is: `KEROSENE_API_HAS(api, call)` checks it for you |
| `api->abi_major`, `abi_minor` | the addon API this Kerosene has (1.4 in 0.15.0) |
| `KEROSENE_ADDON_ABI_MAJOR`, `KEROSENE_ADDON_ABI_MINOR` | the API your copy of `kerosene_addon.h` describes |
| `api->init_reason` | `KEROSENE_INIT_FIRST_START`; `KEROSENE_INIT_REENABLED` when the player switched your addon (or all addons) back on. `KEROSENE_INIT_KEROSENE_RELOAD` and `KEROSENE_INIT_OWNERSHIP_CHANGE` are reserved: not sent yet; (1.3) `KEROSENE_INIT_DEPENDENCY` when an addon you require stopped and is back |
| `api->kerosene_version` | Kerosene's version as text, such as `"0.14.1-alpha"` |
| `api->kerosene_major`, `kerosene_minor`, `kerosene_patch` | the same as numbers |
| `api->game_build` | the game's build number |
| `api->context` | pass it first to every call |
| `KeroseneAddonInfoV1`: `abi_major`, `abi_minor` | the API you were built for: `abi_minor` is the oldest you need |
| `KeroseneAddonInfoV1`: `id`, `name`, `version` | yours (up to 64, 96 and 32 characters) |
| `KeroseneAddonInfoV1`: `size`, `flags` | leave both as they are: Kerosene sets `size`, and `flags` stays 0 |

#### Macros

Shortcuts the header gives you.

| Macro | Does |
|---|---|
| `KEROSENE_EXPORT`, `KEROSENE_CALL` | before and in the functions your .asi exports (`KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(...)`): makes them visible to Kerosene, and called the way it expects |
| `KEROSENE_API_HAS(api, call)` | true when this Kerosene has that call: use it before anything newer than the `abi_minor` you ask for |
| (1.3) `KEROSENE_ADDON_MANIFEST(id, name, version, abi_minor)` | once, at file scope: who your addon is, for tools that read the .asi without running it |
| (1.3) `KEROSENE_ADDON_REQUIRES(...)` | once, at file scope: the addons you need |
| (1.3) `KEROSENE_TEXT_STYLE(size, color)` | a `KeroTextStyleV1` with everything else at its default |
| (1.4) `KEROSENE_HANDLING_GEAR(n)` | the handling field of gear n |
| (1.3) `KEROSENE_MANIFEST_LINKAGE` | used by the two `KEROSENE_ADDON_` macros: you don't need it |

#### Text and count limits

Longer text is cut. The page, row and subscription counts are the defaults of limits the player can change in Addon Settings > Limits.

| Constant | Value |
|---|---|
| `KEROSENE_MAX_ID` | 64 characters (your id, a widget's or hotkey's id) |
| `KEROSENE_MAX_LABEL` | 96 (labels, names) |
| `KEROSENE_MAX_DESCRIPTION` | 512 |
| `KEROSENE_MAX_OPTION`, `KEROSENE_MAX_OPTIONS` | 96 per list option, 128 options per list |
| `KEROSENE_MAX_TEXT` | 128: the text `add_text_input` and `item_set_text` give a row. The player can type up to 40 |
| `KEROSENE_MAX_MENUS`, `KEROSENE_MAX_ITEMS_PER_MENU` | 32 pages, 128 rows shown per page |
| `KEROSENE_MAX_SUBSCRIPTIONS` | 32 event subscriptions |
| (1.3) `KEROSENE_MAX_REQUIRE`, `KEROSENE_MAX_REQUIRES` | 128 bytes a requirement line (127 characters), 32 lines |

#### Small sets

| Constants | For |
|---|---|
| `KEROSENE_BADGE_NONE`, `KEROSENE_BADGE_EXP`, `KEROSENE_BADGE_NA` | `item_set_badge`: no badge (0), EXP (1), N/A (2) |
| `KEROSENE_LOG_INFO`, `KEROSENE_LOG_WARNING`, `KEROSENE_LOG_ERROR` | `log`: 0, 1, 2 |
| `KEROSENE_DATA_VEHICLE`, `KEROSENE_DATA_PED`, `KEROSENE_DATA_SCENARIO` | `add_data`: 0, 1, 2 |
| `KEROSENE_ENTITY_PED`, `KEROSENE_ENTITY_VEHICLE`, `KEROSENE_ENTITY_OBJECT` | 0, 1, 2: `model_kind` (or -1: no such model), `KeroEntitySpawnedV1.kind` (never an object) |
| `KEROSENE_STATE_MENU_OPEN`, `KEROSENE_STATE_CLEAN_MODE`, `KEROSENE_STATE_HIDDEN_FROM_CAPTURE` | `get_state`, added together: the menu is open (1); clean recording mode is on (2: draw nothing of your own); Kerosene is hidden from screen capture (4) |
| (1.4) `KEROSENE_FEATURE_NO`, `KEROSENE_FEATURE_YES`, `KEROSENE_FEATURE_UNKNOWN` | `has_feature`: don't call it (0); it works here (1); it's there, but only trying tells (2) |

#### The manifest: KeroseneAddonManifestV1

What `KEROSENE_ADDON_MANIFEST` puts in your .asi. You never fill it in yourself. Its id and version must be the same as in `kerosene_addon_info`.

| Field | Means |
|---|---|
| `magic` | `KEROSENE_MANIFEST_MAGIC`: how a tool knows it's one |
| `size` | `sizeof(KeroseneAddonManifestV1)` |
| `abi_major`, `abi_minor` | the addon API: the major version of your header, and the oldest minor version you need (the macro's last argument) |
| `id`, `name`, `version` | yours: up to 64, 96 and 32 characters |

#### Event types

What you give `subscribe`, and find in the event's `type`. The structs are in the next table.

| Constant | Value | Comes when | Data |
|---|---|---|---|
| `KEROSENE_EVENT_MENU_OPENED` | 1 | Kerosene's menu opened | none |
| `KEROSENE_EVENT_MENU_CLOSED` | 2 | it closed | none |
| `KEROSENE_EVENT_ENTITY_SPAWNED` | 3 | Kerosene or another addon made a ped or a vehicle | `KeroEntitySpawnedV1` |
| `KEROSENE_EVENT_PLAYER_MODEL_CHANGED` | 4 | Kerosene changed the player's model, or put the old one back | `KeroModelChangedV1` |
| `KEROSENE_EVENT_EFFECTS_OFF` | 5 | the player used *Turn Everything Off* or reset Kerosene's settings: switch off what you apply | none |
| `KEROSENE_EVENT_DATA_RELOADED` | 6 | *Reload Data Files* finished | none |
| `KEROSENE_EVENT_TELEPORTED` | 7 | Kerosene moved the player to a place | `KeroTeleportedV1` |
| `KEROSENE_EVENT_CLEAN_MODE_CHANGED` | 8 | clean recording mode went on or off | `KeroCleanModeV1` |
| (1.3) `KEROSENE_EVENT_ADDON_UPDATE_READY` | 9 | the Workshop put a new version of an addon in place | `KeroAddonUpdateV1` |
| (1.3) `KEROSENE_EVENT_PLAYER_SPAWNED` | 10 | the player has a new ped, or is alive again | `KeroPlayerEventV1` |
| (1.3) `KEROSENE_EVENT_PLAYER_DIED` | 11 | the player died | `KeroPlayerEventV1` |
| (1.3) `KEROSENE_EVENT_VEHICLE_ENTERED` | 12 | the player got into a vehicle | `KeroVehicleEventV1` |
| (1.3) `KEROSENE_EVENT_VEHICLE_EXITED` | 13 | the player left one | `KeroVehicleEventV1` |
| (1.3) `KEROSENE_EVENT_WANTED_CHANGED` | 14 | the wanted stars changed | `KeroWantedEventV1` |
| (1.3) `KEROSENE_EVENT_MISSION_STARTED` | 15 | a story mission began (game build 1.0.2.1 and ViceHook 0.14.1 or later) | none |
| (1.3) `KEROSENE_EVENT_MISSION_ENDED` | 16 | it ended, passed or not (the same) | none |
| (1.3) `KEROSENE_EVENT_SAVE_STARTED` | 17 | the free-roam autosave began | none |
| (1.3) `KEROSENE_EVENT_SAVE_DONE` | 18 | it finished | none |
| (1.3) `KEROSENE_EVENT_NAMED` | 19 | a named event arrived | `KeroNamedEventV1` |
| (1.3) `KEROSENE_EVENT_ADDON_STARTED` | 20 | another addon started | `KeroAddonEventV1` |
| (1.3) `KEROSENE_EVENT_ADDON_STOPPED` | 21 | another addon stopped | `KeroAddonEventV1` |
| (1.3) `KEROSENE_EVENT_SERVICE_ADDED` | 22 | another addon's service can be called now | `KeroServiceEventV1` |
| (1.3) `KEROSENE_EVENT_SERVICE_REMOVED` | 23 | another addon's service is gone | `KeroServiceEventV1` |
| (1.4) `KEROSENE_EVENT_WHEEL_ITEM_CHOSEN` | 24 | the player took a weapon of `wheel_item_add` in hand | `KeroWheelItemEventV1` |
| (1.4) `KEROSENE_EVENT_PHONE_SELECT` | 25 | the player chose something on the in-game phone | `KeroPhoneSelectEventV1` |
| (1.4) `KEROSENE_EVENT_PED_DRESSED` | 26 | the game dressed a ped (often: return quickly) | `KeroPedDressedEventV1` |

#### Events and their data

Your event function gets a `KeroEventV1`: `type` (a `KEROSENE_EVENT_*`), `time` (seconds, Kerosene's clock), and `data` / `data_size`: cast `data` to the struct below. It is valid only during the call.

| Struct | Fields |
|---|---|
| `KeroEntitySpawnedV1` | `kind` (`KEROSENE_ENTITY_PED` or `_VEHICLE`), `model` (its key), `entity[2]` (the game's 16-byte reference) |
| `KeroModelChangedV1` | `old_model`, `new_model` |
| `KeroTeleportedV1` | `x`, `y`, `z`, `water` (1 on a water surface) |
| `KeroCleanModeV1` | `on` (1: clean recording mode is on) |
| (1.3) `KeroAddonUpdateV1` | `id`, `version`: whose update is in place (check it's yours) |
| (1.3) `KeroPlayerEventV1` | `ped[2]`, `model` |
| (1.3) `KeroVehicleEventV1` | `vehicle[2]` (left: it may be gone already), `model` (0 if not known), `driver` (1 in, or leaving, the driver's seat) |
| (1.3) `KeroWantedEventV1` | `level` (stars now, 0 to 6), `was` |
| (1.3) `KeroNamedEventV1` | `name`, `json` (`json_length` bytes, then a 0), `sender` (an addon id, or `""` from a ViceHook plugin or Lua mod) |
| (1.3) `KeroAddonEventV1` | `ADDON_STARTED`, `_STOPPED`: `id`, `name`, `version`, `reason` (stopped: a `KEROSENE_STOPPED_*`) |
| (1.3) `KeroServiceEventV1` | `SERVICE_ADDED`, `_REMOVED`: `name`, `provider` (its addon id), `kind` (a `KEROSENE_SERVICE_*`) |
| (1.4) `KeroWheelItemEventV1` | `weapon` |
| (1.4) `KeroPhoneSelectEventV1` | `app` (the tile that last had focus on the home screen: a `KEROSENE_PHONE_APP_*`, another one's number, or 0 when there was none yet), `home` (1: that tile was chosen. 0: something inside an app was), `item` (the game's own number of what was chosen: only good to compare) |
| (1.4) `KeroPedDressedEventV1` | `ped[2]`, `model` (its key) |
| (1.4) `KEROSENE_PHONE_APP_MESSAGES`, `_CONTACTS`, `_CAMERA`, `_FITNESS`, `_GALLERY`, `_SOCIAL`, `_NEWS`, `_WEATHER`, `_SETTINGS` | for `KeroPhoneSelectEventV1`'s `app`: the game's own apps |

#### JSON kinds

`json_get` returns one of these.

| Constant | Value | out holds |
|---|---|---|
| `KEROSENE_JSON_NONE` | -1 | nothing: no such path, or the text isn't JSON |
| `KEROSENE_JSON_NULL` | 0 | `null` |
| `KEROSENE_JSON_BOOL` | 1 | `true` or `false` |
| `KEROSENE_JSON_NUMBER` | 2 | the number as text (`12`, `0.5`), or a count from a path ending in `#` |
| `KEROSENE_JSON_STRING` | 3 | the string, unescaped, without its quotes |
| `KEROSENE_JSON_ARRAY` | 4 | the array as compact JSON |
| `KEROSENE_JSON_OBJECT` | 5 | the object as compact JSON |

#### Widgets: KeroHudDescV1

What you give `hud_create`. Set `size` to `sizeof` it first.

| Field | Means |
|---|---|
| `id` | yours alone among your widgets (letters, digits, `.` `_` `-`, up to 64): the player's layout is saved under it, so don't change it |
| `name`, `description` | its row in Settings > HUD Widgets (`description` may be NULL) |
| `width`, `height` | the box, in units, up to 8000 (ignored with `KEROSENE_HUD_FULLSCREEN`) |
| `anchor`, `x`, `y` | where it starts: a `KEROSENE_ANCHOR_*`, then moved by `x`, `y` units (+ right, + down) |
| `scale` | its size at first: 0 or 1 is 100% (the player can pick 25% to 400%) |
| `redraw_hz` | draws a second, up to 240: 0 every frame, 30 smooth, 10 for numbers (ignored with `ON_DEMAND`) |
| `flags` | `KEROSENE_HUD_*`, below |
| `draw`, `user` | your `KeroHudDrawFn`, and what it gets back |

#### Widgets: flags and anchors

| Constant | Means |
|---|---|
| `KEROSENE_HUD_FULLSCREEN` | the whole window, never moved or resized: for markers over the world |
| `KEROSENE_HUD_OFF_BY_DEFAULT` | hidden until the player turns it on |
| `KEROSENE_HUD_HIDE_IN_MENU` | hidden while Kerosene's menu is open (the player can change it) |
| `KEROSENE_HUD_ON_DEMAND` | drawn only after `hud_redraw` (and when the player resizes it) |
| `KEROSENE_ANCHOR_TOP_LEFT`, `_TOP`, `_TOP_RIGHT` | 0, 1, 2 |
| `KEROSENE_ANCHOR_LEFT`, `_CENTER`, `_RIGHT` | 3, 4, 5 |
| `KEROSENE_ANCHOR_BOTTOM_LEFT`, `_BOTTOM`, `_BOTTOM_RIGHT` | 6, 7, 8 (any other value starts at the top left, and is logged) |

#### Widgets: KeroHudFrameV1 and KeroHudInfoV1

Your draw function gets a frame; `hud_get_info` fills an info (set its `size` first).

| Field | Means |
|---|---|
| frame `hud` | which widget |
| frame `flags` | `KEROSENE_FRAME_EDITING` (the player has its settings open: draw it even with nothing to show), `KEROSENE_FRAME_MENU_OPEN`, `KEROSENE_FRAME_RECORDING` (clean recording mode, and the player chose to keep this widget) |
| frame `width`, `height` | your box in units (a full-screen widget: the window, 1080 tall) |
| frame `scale` | window pixels per unit now, the player's size included (for one-pixel lines) |
| frame `window_width`, `window_height` | the game window, pixels |
| frame `time`, `dt` | Kerosene's clock, and seconds since this widget last drew |
| info `enabled`, `on_screen` | the player's switch is on; it was drawn on the last frame |
| info `x`, `y`, `width`, `height` | where it is, in fractions of the window (0 to 1) |
| info `scale`, `opacity` | the player's size (1 is 100%) and opacity (0 to 1) |

#### Text: KeroTextStyleV1, flags and fonts

`KEROSENE_TEXT_STYLE(size, color)` makes a style with everything else at its default.

| Name | Means |
|---|---|
| `font` | a `KEROSENE_FONT_*` or one `font_load` gave |
| `font_size`, `color` | units (24 is a menu row's text), `0xRRGGBBAA` |
| `flags` | one horizontal and one vertical alignment, then any effects (below) |
| `max_width`, `max_lines` | for `WRAP` and `ELLIPSIS`: the width in units (0: no limit); at most this many lines, the last cut with "..." (0: no limit) |
| `line_height` | line to line, times `font_size` (0: 1.25 with `WRAP`, else the font's own) |
| `effect_color`, `effect_size` | the shadow's or outline's colour (0: black, a little more see-through than the text) and offset or width in units (0: `font_size` / 14, and at least one window pixel) |
| `letter_spacing` | units between letters (Pricedown and `font_load` fonts) |
| `KEROSENE_TEXT_LEFT`, `_CENTER`, `_RIGHT` | x is the text's left edge, middle or right edge |
| `KEROSENE_TEXT_TOP`, `_MIDDLE`, `_BASELINE`, `_BOTTOM` | y is the top of the line, the middle of the capitals (centre text in a box), the line letters sit on, or the bottom of the last line |
| `KEROSENE_TEXT_SHADOW`, `_OUTLINE` | a shadow (the text once more, down and to the right); an outline all round (reads on anything) |
| `KEROSENE_TEXT_WRAP`, `_ELLIPSIS` | broken into lines within `max_width`; cut to fit with "..." (`draw_text_ex` and `measure_text`) |
| `KEROSENE_FONT_DEFAULT` | Segoe UI Semibold, the menu's (any language) |
| `KEROSENE_FONT_IMPACT`, `_CONDENSED`, `_SEMICONDENSED`, `_LIGHT`, `_SERIF` | Impact; Bahnschrift Bold Condensed (numbers, speedometers), SemiBold SemiCondensed, Light; Georgia |
| `KEROSENE_FONT_PRICEDOWN`, `_PRICEDOWN_GOLD` | the game's own Pricedown, white or gold (Latin letters with accents, and Cyrillic, drawn in their own colours: alpha still fades them); the default font when it can't be had |

#### Panels: KeroBoxStyleV1

For `draw_box`. Every field but `size` may be 0: nothing of that part.

| Field | Means |
|---|---|
| `fill`, `fill_to`, `horizontal` | the inside; a gradient to `fill_to` if its alpha isn't 00, top to bottom (or left to right with `horizontal`) |
| `radius` | rounded corners, units |
| `border`, `border_width` | the border's colour, and width in units (0 with a border: 1) |
| `shadow`, `shadow_size` | a soft shadow under the box, and how far it spreads in units (0 with a shadow: 8) |
| `shadow_x`, `shadow_y` | the shadow's offset, units |

#### Hotkeys: KeroHotkeyDescV1, KeroHotkeyInfoV1 and flags

Set `size` to `sizeof` the struct first.

| Name | Means |
|---|---|
| desc `id` | yours alone among your hotkeys: the player's choice is kept under it |
| desc `name`, `description` | its row in Settings > Hotkeys > Addon Hotkeys (`description` may be NULL) |
| desc `key`, `mods` | the default key, a virtual-key code (0: none), with `KEROSENE_MOD_CTRL`, `KEROSENE_MOD_ALT`, `KEROSENE_MOD_SHIFT` held (0: the key alone) |
| desc `pad` | the default pad combo: two `KEROSENE_PAD_*` (0: none) |
| desc `flags` | `KEROSENE_HOTKEY_*`, below |
| desc `callback`, `user` | your `KeroHotkeyFn` (may be NULL: then read `hotkey_state`) |
| `KEROSENE_HOTKEY_IN_MENU` | also while Kerosene's menu is open |
| `KEROSENE_HOTKEY_KEEP_FROM_GAME` | its key doesn't reach the game (a combination: while its modifiers are held) |
| `KEROSENE_HOTKEY_ON_FOOT`, `_IN_VEHICLE` | only on foot, only in a vehicle (neither: both) |
| `KEROSENE_HOTKEY_RELEASE`, `_REPEAT` | your callback is also told `KEROSENE_HOTKEY_UP`; it runs again while held (`KEROSENE_HOTKEY_REPEATED`) |
| `KEROSENE_HOTKEY_OFF_BY_DEFAULT` | no key and no combo until the player picks one (Right on its row puts yours on it) |
| `KEROSENE_HOTKEY_DOWN`, `_UP`, `_REPEATED` | what your callback is told |
| info `key`, `mods`, `pad` | what the player has it on now (0: none) |
| info `enabled` | your own switch (`hotkey_set_enabled`) |
| info `key_text`, `pad_text` | their names to show: "Ctrl+F6", "RB + Left" (in the labels of the pad in use: "R1 + Left"); "" for none |

#### Input: state bits, pad and mouse

`key_state` and `hotkey_state` return the `KEROSENE_INPUT_*` bits; `pad_state` fills a `KeroPadStateV1` ("pad" below) and `mouse_state` a `KeroMouseStateV1` ("mouse"): set its `size` first.

| Name | Means |
|---|---|
| `KEROSENE_INPUT_DOWN` | held |
| `KEROSENE_INPUT_PRESSED`, `_RELEASED` | went down, came up, this frame (both: pressed and let go within one frame) |
| `KEROSENE_INPUT_REPEATED` | a held key's typing repeat |
| `KEROSENE_PAD_UP`, `_DOWN`, `_LEFT`, `_RIGHT` | the d-pad |
| `KEROSENE_PAD_A`, `_B`, `_X`, `_Y` | the face buttons (Cross, Circle, Square, Triangle on PlayStation) |
| `KEROSENE_PAD_LB`, `_RB`, `_LT`, `_RT` | bumpers, and triggers pulled past half way |
| `KEROSENE_PAD_START`, `_BACK`, `_L3`, `_R3` | Start, Back (View), the sticks pressed in |
| `KEROSENE_PAD_KIND_NONE`, `_XBOX`, `_PLAYSTATION`, `_NINTENDO` | which labels to show |
| pad `connected`, `kind`, `in_use` | a pad is read (the game is in front, or in plain view behind another program); its kind; the player's last press was on it (show pad prompts) |
| pad `buttons`, `pressed`, `released` | `KEROSENE_PAD_*` held, went down this frame, came up |
| pad `left_x`, `left_y`, `right_x`, `right_y` | the sticks, -1 to 1, right and up positive, small movements (the dead zone) read as 0 |
| pad `left_trigger`, `right_trigger` | 0 to 1 |
| `KEROSENE_MOUSE_LEFT`, `_RIGHT`, `_MIDDLE` | mouse buttons |
| mouse `inside` | the game's window is in front and the pointer is over it |
| mouse `x`, `y` | the pointer, 0 to 1 of the window (outside: past those) |
| mouse `dx`, `dy` | how far it moved since the last frame, window pixels |
| mouse `buttons`, `pressed`, `released`, `wheel` | `KEROSENE_MOUSE_*` held, went down, came up; wheel notches this frame (+ away from you) |
| `KEROSENE_CAPTURE_KEYBOARD` | `input_capture`: every key (Key Bindings and other addons' hotkeys wait; yours and Kerosene's work) |
| `KEROSENE_CAPTURE_PAD`, `_PAD_NAV` | every pad button, both sticks and the triggers; or only the d-pad, A and B |
| `KEROSENE_CAPTURE_MOUSE` | clicks and the wheel over the game's window (needs ViceHook 0.12.0) |

#### Services and dependencies

What one addon offers another, and what it needs. Set a struct's `size` to `sizeof` it first.

| Name | Means |
|---|---|
| `KEROSENE_ADDON_REQUIRES(...)` | the addons you need: one string each (`"io.x.lib >= 1.2"`, `"? id"` optional, `"! id"` can't run beside it), at file scope |
| `KeroCallV1` | what your service gets: `size`, `name` (the service called), `json` (its arguments, `json_length` bytes), `caller` (an addon id, or `""` from a ViceHook plugin or Lua mod) |
| `KeroServiceInfoV1` | `service_info` fills it: `kind`, `provider` (its addon id), `version` (that addon's) |
| `KEROSENE_SERVICE_FUNCTION`, `KEROSENE_SERVICE_INTERFACE` | what a service is: called with `call`, or a pointer from `get_interface` |
| `KeroAddonStatusV1` | `addon_info` fills it: `state`, `name`, `version` |
| `KEROSENE_ADDON_RUNNING`, `KEROSENE_ADDON_WAITING`, `KEROSENE_ADDON_OFF`, `KEROSENE_ADDON_FAILED` | an addon's state: running; on, but waiting for what it needs; switched off; faulted, or its init failed |
| `KEROSENE_STOPPED_OFF`, `KEROSENE_STOPPED_FAULTED`, `KEROSENE_STOPPED_WAITING`, `KEROSENE_STOPPED_GONE` | why an addon stopped (`KeroAddonEventV1.reason`): switched off (or removed); too many faults; something it needs stopped (it comes back with it); its .asi was unloaded, or it called `unregister_addon` |
| `KEROSENE_INIT_DEPENDENCY` | `init_reason`: started again because an addon you require is back |

#### The Workshop: KeroWorkshopInfoV1

`get_workshop_info` fills it (set its `size` first).

| Name | Means |
|---|---|
| `flags` | `KEROSENE_WORKSHOP_*`, below |
| `installed_version` | what the Workshop installed ("" if it didn't) |
| `latest_version` | the newest on the Workshop ("" if it isn't listed, or the list hasn't loaded) |
| `KEROSENE_WORKSHOP_INSTALLED` | the Workshop installed this addon (not copied in by hand) |
| `KEROSENE_WORKSHOP_LISTED` | the Workshop lists it |
| `KEROSENE_WORKSHOP_UPDATE_AVAILABLE` | a newer version is on the Workshop |
| `KEROSENE_WORKSHOP_UPDATE_STAGED` | a newer version is in place: it starts at the next plugin reload |
| `KEROSENE_WORKSHOP_REVOKED` | the installed version was taken off the Workshop (Kerosene switches it off) |

#### Vehicles: handling fields

What `vehicle_handling_get`, `vehicle_handling_set` and `vehicle_handling_reset` work on. A number outside the range is `KEROSENE_BAD_ARG`.

| Constant | Means | Range |
|---|---|---|
| `KEROSENE_HANDLING_ALL` | only for `vehicle_handling_reset`: all the handling you set on that car |  |
| `KEROSENE_HANDLING_MASS` | its weight in kg. A sports car has about 1500 | 10 to 500000 |
| `KEROSENE_HANDLING_GRIP` | its tires' grip: lower slides more and stops later. Usually about 1 | 0.01 to 9 |
| `KEROSENE_HANDLING_GRIP_BALANCE` | how the grip is split front to back. Usually about 0.5 | 0 to 1 |
| `KEROSENE_HANDLING_BRAKES` | the brakes' strength. Usually about 0.5 | 0.01 to 9 |
| `KEROSENE_HANDLING_BRAKE_BALANCE` | how the brakes are split front to back (needs ViceHook 0.30.0) | 0 to 1 |
| `KEROSENE_HANDLING_HANDBRAKE` | the handbrake's strength. Usually about 0.5 | 0.01 to 9 |
| `KEROSENE_HANDLING_STEERING` | how far the front wheels turn, in radians. Usually about 0.7 | 0.01 to 1.5 |
| `KEROSENE_HANDLING_GEAR_COUNT` | how many gears it has, reverse included | can only be read |
| `KEROSENE_HANDLING_GEAR(n)` | the ratio of gear n: 0 is reverse, 1 the first gear, up to the gear count less 1. Higher pulls harder and runs out of revs sooner (`KEROSENE_HANDLING_GEAR_RATIO` is the first of them) | reverse -50 to -0.05, the others 0.05 to 50 |

#### Map markers: kinds, colors and icons

For `marker_add` and `marker_add_entity` (the kind) and `marker_look` (icon and color).

| Constant | Means |
|---|---|
| `KEROSENE_MARKER_KIND_PIN` | kind: the green pin |
| `KEROSENE_MARKER_KIND_DOT` | kind: a small blue dot. On the minimap it stays a dot whatever icon you give it |
| `KEROSENE_MARKER_KIND_OBJECTIVE` | kind: the pink dot of a mission's objective |
| `KEROSENE_MARKER_KIND_ICON` | kind: the one to give an icon; a house until then. The big map lists it with the safehouses |
| `KEROSENE_MARKER_COLOR_KEEP`, `KEROSENE_MARKER_COLOR_OWN` | color: as it is now (0); back to the one it was made with |
| `KEROSENE_MARKER_COLOR_RED`, `_GREEN`, `_LIGHT_BLUE`, `_YELLOW`, `_GOLD`, `_ORANGE`, `_PURPLE`, `_PINK`, `_WHITE`, `_GREY` | color: the game's own |
| `KEROSENE_MARKER_ICON_KEEP` | icon: as it is now (0) |
| `KEROSENE_MARKER_ICON_ATTENTION`, `_BANK`, `_BOAT`, `_CAR`, `_CASH`, `_GARAGE`, `_HOUSE`, `_LOCK`, `_PLANE`, `_TAXI` | icon: some of the game's own. Another one is the joaat of its name in lower case |

#### The game's own messages: kinds, KeroGameOptionsV1 and KeroGameInfoV1

For `game_show`, `game_hide`, `game_poll` and `game_info`. Set a struct's `size` to `sizeof` it first. In the options 0 and NULL are the usual way, and one that isn't for that kind is ignored. Texts are UTF-8 and never cut: a longer one is `KEROSENE_BAD_ARG`.

| Name | Means |
|---|---|
| `KEROSENE_GAME_ALL` | only for `game_hide`: everything of yours |
| `KEROSENE_GAME_OBJECTIVE` | kind: the line at the bottom that says what to do |
| `KEROSENE_GAME_HINT` | kind: the box in the corner, with or without a title |
| `KEROSENE_GAME_SUBTITLE` | kind: a line of speech |
| `KEROSENE_GAME_NOTICE` | kind: a short line, like the game's tips |
| `KEROSENE_GAME_PROMPT` | kind: a button and what it does, which the player can press |
| `KEROSENE_GAME_ALERT` | kind: a pop-up in the middle of the screen with 1 to 4 buttons |
| `KEROSENE_GAME_BUTTON_A`, `_B`, `_X`, `_Y` | which prompt, by its button on a pad: 1 to 4 (options `place`, and the place of `game_hide`, `game_poll` and `game_info`) |
| `KEROSENE_GAME_LOOK_TIP`, `_TOAST` | a notice's look: like the game's tips; a small pop-up line, which the game doesn't always take |
| `KEROSENE_GAME_TEXT_MAX` | 255 bytes: an objective, hint, notice or prompt, and a hint's title |
| `KEROSENE_GAME_SUBTITLE_MAX` | 511 bytes |
| `KEROSENE_GAME_ALERT_MAX`, `_ALERT_TITLE_MAX`, `_ALERT_BUTTON_MAX` | a pop-up's text 4095 bytes, its title 127, each button 63 |
| options `seconds` | how long it stays: 1 to 3600, a hint or a notice up to 60, a subtitle up to 30 (0: an objective, a prompt and a pop-up until you hide them, the others 4 to 15 s, by their length) |
| options `title` | a hint's (NULL: none) or a pop-up's (NULL: your addon's name) |
| options `buttons` | a pop-up's, 1 to 4 lines: `"Yes\nNo"` (NULL: one that says Back) |
| options `place` | a prompt's button (0: A), or a notice's place, 1 to 3 (0: a free one, else your oldest one's) |
| options `look` | a notice's: `KEROSENE_GAME_LOOK_*` |
| options `action` | **experimental**, a prompt's: another control of the game, as the joaat of its name in lower case (0: the button's own). Only the four buttons are known to work |
| info `up`, `covered` | 1: you have one there; another addon's is shown instead, and yours is back when that one goes |
| info `in_game` | 1: the game says it has it. 0: it doesn't (yet, or any more). -1: it can't be asked (a subtitle) |
| info `seconds_left` | 0: until you hide it, or you have none |
| info `line` | for the objective: what the line says now, the game's own too. "" for the others |

#### Sounds, the world and the picture

Set a struct's `size` to `sizeof` it first: `KeroSoundOptionsV1 o = {sizeof o};`. In options, 0 and NULL are the usual way.

| Name | Means |
|---|---|
| `KeroSoundOptionsV1` | for `sound_play_at`: `volume` (0: full), `range` in metres (0: 40), `loop`, `entity` (zeros: none) |
| `KEROSENE_SOUND_EVERYWHERE` | a `range`: the same everywhere |
| `KEROSENE_STATION_SYMPHONY` | the game's Symphony FM, for `radio_station_tune`. Any station of the game's is the joaat of its name in lower case |
| `KeroWorldOptionsV1` | for `world_list`: `radius` in metres (0: all), `at` (NULL: the player), `owner` (NULL: any) |
| `KeroSpawnBudgetV1` | from `spawn_budget`: `left` (how many more you can spawn now), `yours`, `share` (the most you may have), `all` (everyone's), `most` (where addons are stopped; 0: nowhere) |
| `KEROSENE_ENTITY_PICKUP` | a kind for `world_list` only |
| `KEROSENE_PICTURE_EXPOSURE`, `KEROSENE_PICTURE_SUNLIGHT` | names for `picture_value_get`, `_set` and `_clear` |
| `KEROSENE_PRESET_NONE`, `_WAITING`, `_ON`, `_COVERED` | what `picture_preset_state` answers: 0 to 3 |

#### Bodies and clothes: KeroBodyPartV1 and KeroWornV1

`ped_body_info` fills the first (set its `size` first), and `ped_worn_list` an array of the second, which has no `size`.

| Name | Means |
|---|---|
| `KeroBodyPartV1`: `name` | the part, for the other `ped_body_` calls: `"belly_fat"` |
| `KeroBodyPartV1`: `low`, `high` | the lowest and the highest number `ped_body_set` takes for it |
| `KeroWornV1`: `item` | the piece, for `ped_worn_equip` and `ped_worn_remove` |
| `KeroWornV1`: `slot` | where it is worn, for `ped_worn_remove`: `"hats"`. "" when Kerosene has no name for it: then it can only be read |
| `KeroWornV1`: `category` | the same slot as a number: the joaat of its name |

#### Live game values: KeroGameValueV1

`game_value_info` fills it (set its `size` first).

| Name | Means |
|---|---|
| `name` | the value, for the other `game_value_` calls: `"vehicle.rpm"` |
| `on` | whose it is, a `KEROSENE_VALUE_*` |
| `KEROSENE_VALUE_WORLD`, `_VEHICLE`, `_PED` | 0: the world's, so give NULL for the entity. 1: give a vehicle. 2: give a ped |
| `can_set` | 1: it can be set. 0: it can only be read |
| `whole` | 1: always a whole number, and `game_value_set` takes no other |
| `low`, `high` | the lowest and the highest number `game_value_set` takes. Both 0 when it can only be read |

#### Apps on the phone: KeroPhoneAppDescV1 and KeroPhoneEventV1

`phone_app_add` takes the first (set its `size` first). Your event function gets the second.

| Name | Means |
|---|---|
| desc `id` | yours alone among your apps: 1 to 32 letters, digits, `.` `_` `-` |
| desc `name` | shown under the icon while the player is on your tile, up to 63 bytes |
| desc `icon` | a `KEROSENE_PHONE_ICON_*`, or the name64 of another of the game's UI pictures (0: the plain one) |
| desc `redraw_hz` | draws a second while it's open: 0 is every frame |
| desc `draw`, `event`, `user` | your `KeroHudDrawFn`, your `KeroPhoneEventFn` (may be NULL), and what both get back |
| desc `flags` | 0 |
| `KEROSENE_PHONE_ICON_PLAIN` | icon: a plain gray tile |
| `KEROSENE_PHONE_ICON_CAMERA`, `_GALLERY`, `_NEWS`, `_WEATHER` | icon: the game's own |
| `KEROSENE_PHONE_WIDTH`, `KEROSENE_PHONE_HEIGHT` | the size of the phone's screen in units: 512 and 1024 |
| event `app` | which of your apps |
| event `event` | what happened: one of the next three rows |
| `KEROSENE_PHONE_OPENED`, `KEROSENE_PHONE_CLOSED` | 1, 2: it's on the phone's screen now; it isn't any more |
| `KEROSENE_PHONE_UP`, `_DOWN`, `_LEFT`, `_RIGHT` | 3 to 6: the d-pad or the arrow keys |
| `KEROSENE_PHONE_SELECT`, `KEROSENE_PHONE_BACK` | 7: A, or Enter. 8: B, or Backspace |
| `KEROSENE_PHONE_IS_CLOSED`, `KEROSENE_PHONE_IS_OPEN`, `KEROSENE_PHONE_IS_YOURS` | what `phone_is_open` answers: 0, 1, or 2 when one of your apps is on the screen |

#### Weapons: KeroWeaponV1

`weapon_ammo_get` fills one, and `weapon_list` an array of them. It has no `size`.

| Name | Means |
|---|---|
| `weapon` | its number, for the other weapon calls |
| `in_hand` | 1: the ped holds it now |
| `magazine`, `rounds`, `total` | how many its magazine holds, how many are in it now, and those and the spare ones together |
| `name[64]` | its name in the player's language. "" when Kerosene has none |
| `KEROSENE_WEAPON_IN_HAND`, `KEROSENE_WEAPON_REPLACE` | flags of `weapon_give`, 1 and 2: into the ped's hands; and with no room the game takes one of its kind away for it, for good |
| `KEROSENE_AMMO_KEEP` | -1, for `weapon_ammo_set`: leave this number as it is |
| `KEROSENE_WEAPON_SPREAD` | stat 1: how far the bullets scatter. 0: they go where you aim |
| `KEROSENE_WEAPON_BLOOM`, `KEROSENE_WEAPON_BLOOM_TIME` | stats 2 and 3: how wide the aim circle can get while you shoot, and how long it stays wide |
| `KEROSENE_WEAPON_RECOVERY` | stat 4: how fast it gets small again |

#### Screenshots

What `screenshot_state` answers.

| Name | Value | Means |
|---|---|---|
| `KEROSENE_SHOT_WAITING` | 0 | it is being saved |
| `KEROSENE_SHOT_SAVED` | 1 | the file is complete |
| `KEROSENE_SHOT_FAILED` | -1 | it wasn't written, or that's no screenshot of yours (only your last 16 are remembered) |

### Settings in settings.ini

Everything in *Addon Settings* is saved in `Kerosene\settings.ini`: `addons_enabled`, `addon_save_values`,
`addon_fault_limit` (1-10), `addon_fault_window` (5-120 s), `addon_slow_ms` (0-50, 0 is off), `addon_job_cap`,
`addon_max_items`, `addon_max_pages`, `addon_max_subscriptions`, `addon_max_events`, `addon_notify_ms`,
`addon_log_lines`, `addon_max_data`, `addon_max_spawns` (1-512), `addon_max_huds` (1-64), `addon_max_textures`
(16-4096), `addon_max_hotkeys` (1-128), `addon_max_services` (1-512), the sixteen `addon_share_` ones (0.15.0: *Shared limits* above has them), `addon_sound_volume` (0-100, 0.15.0), and `addon_disabled=id,id` (the addons you switched off). Values outside the
allowed range are brought back into it when the file is read. Settings > HUD Widgets keeps `hud_enabled`, `hud_scale`
and a `hud_widget.<addon>.<widget>` line per widget the player moved; Settings > Hotkeys > Addon Hotkeys keeps an
`addon_hotkey.<addon>.<hotkey>=Ctrl+R|LB+Y` line per hotkey the player changed (`none` for nothing). Lines of an addon
that isn't installed now stay, for when it's back.

### API versions

The current addon API is **1.4** (`KEROSENE_ADDON_ABI_MAJOR` 1, `KEROSENE_ADDON_ABI_MINOR` 4 in `kerosene_addon.h`).
An addon built for an older API works on every newer Kerosene. Set `abi_minor` to the oldest version you need, and put
anything newer behind `KEROSENE_API_HAS(api, field)`; Kerosene refuses an addon that needs a newer API than it has.

| API | Kerosene | Added |
|---|---|---|
| 1.0 | 0.10.0 | Pages and rows (buttons, switches, numbers, lists, links, live text), changing rows from code, a tick, jobs on the worker fiber, notifications and the log |
| 1.1 | 0.10.0 | Events (`subscribe`), `menu_clear` for lists that change, headings, text prompts, saved values (`item_set_saved`), your data folder, `get_state`, adding vehicles, peds, scenarios and locations to Kerosene's lists |
| 1.2 | 0.12.1 | Spawning vehicles, peds and props through Kerosene's spawner (`spawn_*`, `delete_spawned`), `model_key`, `model_kind`, `get_player_position` (Kyuhl, #102) |
| 1.3 | 0.13.5 | The Workshop (`KEROSENE_ADDON_MANIFEST`, `get_workshop_info`, `open_workshop_page`, `KEROSENE_EVENT_ADDON_UPDATE_READY`). Drawing on the screen: HUD widgets the player places, shapes, panels, text in eight fonts or your own, pictures from files or pixels, clipping, world-to-screen (`hud_*`, `draw_*`, `texture_*`, `font_load`). Hotkeys the player rebinds, reading keys, typed text, the pad and the mouse, and keeping input from the game (`register_hotkey`, `hotkey_*`, `key_state`, `text_typed`, `pad_state`, `mouse_state`, `mouse_in_hud`, `input_capture`, `block_key`). The game's events (player spawned or died, vehicle entered or left, wanted level, missions, saves) and named events with JSON between addons, ViceHook plugins and Lua mods (`emit_event`, `subscribe_named`, `json_get`, `json_quote`, `KEROSENE_EVENT_NAMED`). Services and dependencies: addons that need others, started in order and held back with the reason (`KEROSENE_ADDON_REQUIRES`), functions one addon offers and others call (`publish`, `call`, `call_reply`, `publish_interface`, `get_interface`), finding addons and services (`has_addon`, `addon_info`, `service_info`, `kerosene.addons`), and addons and services coming and going (`KEROSENE_EVENT_ADDON_STARTED`, `_STOPPED`, `_SERVICE_ADDED`, `_REMOVED`) |
| 1.4 | 0.15.0 | Shared path helpers (`get_game_dir`, `get_tools_dir`, and the built-in `kerosene.paths` service) so addons can locate the game folder and optional shared tools in `mods\Kerosene\tools\` across all runners without scanning or bundling binaries (Yannam-Builds, #381). `has_feature`: whether something works on this PC, and why not. One car's handling, plate and siren traffic (`vehicle_handling_get`, `_set`, `_reset`, `vehicle_plate_get`, `_set`, `vehicle_siren_traffic`). Markers on the game's own map (`marker_add`, `marker_add_entity`, `marker_move`, `marker_look`, `marker_remove`). The game's own messages: objective, hint, subtitle, notice, button prompt and pop-up (`game_show`, `game_hide`, `game_poll`, `game_info`). Sounds in the world (`sound_play_at`, `sound_move`, `sound_volume`, `sound_stop`, `sound_is_playing`), radio stations from a folder of songs (`radio_station_add`, `_tune`, `_now`, `_remove`), everything that's loaded and whose it is (`world_list`, `entity_owner_set`, `entity_owner_get`, `spawn_budget`), and the picture (`picture_preset_set`, `_clear`, `_state`, `picture_value_get`, `_set`, `_clear`). Any ped's body, bones and clothes (`ped_body_get`, `_set`, `_clear`, `_info`, `ped_bone_turn`, `_move`, `_scale`, `_clear`, `ped_worn_list`, `_equip`, `_remove`, `_clear`), live values of the game by name (`game_value_get`, `_set`, `_clear`, `_info`), and apps on the in-game phone (`phone_app_add`, `_remove`, `_open`, `_close`, `_redraw`, `phone_is_open`). Weapons: giving them, their ammo, how they shoot and the player's weapon wheel (`weapon_find`, `_give`, `_list`, `_ammo_get`, `_ammo_set`, `_stat_get`, `_stat_set`, `_stat_clear`, `wheel_item_add`, `_remove`), screenshots (`screenshot`, `screenshot_state`), gradients and parts of a picture (`draw_gradient`, `draw_image_part`), and three events (`KEROSENE_EVENT_WHEEL_ITEM_CHOSEN`, `_PHONE_SELECT`, `_PED_DRESSED`). `KEROSENE_BUSY`: the player's own setting wins. Kerosene undoes all of these when the addon stops, but not a plate, given weapons and ammo, or screenshots |

