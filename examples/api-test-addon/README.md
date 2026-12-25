# API Test

Addons that put Kerosene's addon API (1.3, and 1.4 where Kerosene has it) through everything it has, to its limits. Kerosene 0.13.5 or later.
It's a test, not an example to copy: it calls things wrongly on purpose. `examples\example-addon` is the example.

- **APITest.asi** (*Addons > API Test*): the tests, a checklist of what only you can do, and stress tests.
- **APITestPartner.asi** (*Addons > API Test Partner*): a second addon that answers API Test's named events, so events
  between two addons are tested for real. It also asks for the same hotkey as API Test: only one of them may get it.
  And it's a small library: it offers services (add, echo, one that fails on purpose, one that crashes on purpose, one
  that calls back into API Test, one that publishes another) and an interface, which API Test calls. API Test lists it
  as an optional dependency (`? kerosene.apitest.partner >= 1.0`), so the partner starts first.
- **APITestOld1.asi**, **APITestOld2.asi** and **APITestOld3.asi**: one small addon, built with the headers Kerosene had for API 1.1,
  1.2 and 1.3 (`old_api`). Each makes every call of its time when it starts, and API Test checks that they still work.
  Each adds a page of its own to *Addons* that does nothing: *API Test 1.1*, *1.2* and *1.3*.

To take them out again, remove the `.asi` files. What they wrote stays in `Kerosene\addons\kerosene.apitest...`: those folders can go too.

## Build and install

Double-click `build.bat` (Visual Studio 2022 or newer, or its Build Tools, with *Desktop development with C++*). It
builds the five `.asi` files next to it. Copy all five next to `Kerosene.asi` in the game's mods folder and start the game (or
press **Insert**).

## 1. The automatic run (a few seconds)

*Addons > API Test > Run All Automatic Tests*. It gives every call of the API bad input (no text, no
buffer, a handle that's gone, a number that isn't one, a context that isn't yours; one line per call, `bad_calls.h`), looks whether the three
old addons still work, and checks good arguments, each limit (event
subscriptions, HUD widgets, pictures, hotkeys, the named-event queue), JSON reading and writing, named events with the
partner (a ping, a burst of 50 that must come back in order, a flood the partner counts), services and dependencies
(finding addons and versions, Kerosene's own services, publishing and its limit, calls with good and bad arguments up
to 1 MiB, a call loop stopped at 16, interfaces, the partner's services and interface, a fault in one of them blamed on
the partner, a service that comes and goes), drawing with every call, badly too, inside a widget, and undo (Kerosene
0.15.0: too many bones, phone tiles and text labels asked for and refused with KEROSENE_LIMIT, while the partner still gets its own;
a marker, a sound, a bone, the car's weight, the brightness, a picture preset and a radio station set, read back
where they can be, the last addon to set one wins, the earlier value back after it, and nothing left at the end), and cars and
map markers (Kerosene 0.15.0: every handling field read, set, refused when it's out of range and put back, siren traffic on and
off, a plate that can't be changed any more, markers of each kind, icon and color, and markers until KEROSENE_LIMIT; all of it is
put back in the same frame, so you don't see it), and the game's own messages (Kerosene 0.15.0: an objective, a hint, a subtitle, a
notice, a button prompt and a pop-up, each shown, shown again, changed, asked about and hidden; four prompts at once, a fourth
notice in the oldest one's place, the partner's objective over ours and ours back after it, and nine new ones of a kind in one frame, of which
the ninth is KEROSENE_LIMIT while another kind is still taken. Some of them flash by, and none is left on the screen. An objective is
skipped while the game shows one of its own, and a toast when the game refuses it). Bodies, clothes,
phone apps, live game values, weapons and screenshots have pages of their own to try by hand (below). Sit in a car for all of it, or some is skipped. *Result* shows the count, *Failures* lists what failed, and every check is in:

    <mods folder>\Kerosene\addons\kerosene.apitest\results.txt

Run it with the menu open; widgets must be showing (*Settings > HUD Widgets > Show HUD Widgets* on, clean recording
mode off), or the drawing checks are skipped.

## 2. By hand

Each page shows what it has seen. When you're done, *Save Results Now* adds all of it to results.txt.

**Game Events**: each row says "not yet" until it arrives, then what came with it.

- [ ] Die, then respawn.
- [ ] Get into a vehicle as the driver, get out; then as a passenger. *Get Out of It* must name the same vehicle.
- [ ] Get a wanted level, let it grow, lose it.
- [ ] Wait for a free-roam autosave (started and done).
- [ ] Turn on *Listen for Story Missions*, then start and end a story mission (game build 1.0.2.1 and ViceHook 0.14.1
      or later; while it's on, expect a short hitch every few seconds: that's ViceHook looking for missions).
- [ ] Open and close the menu, teleport, spawn a car, change model, Turn Everything Off, Reload Data Files, clean
      recording mode on and off.

**Drawing**: switch each widget on (and place them in *Settings > HUD Widgets*).

- [ ] *Gallery*: eight fonts, shapes, a spinning star, gauges, a wave, a moving picture from pixels, a BMP (two sizes),
      a glow, a round clip, wrapped text cut with "...", shadow and outline, accented letters. Nothing looks broken.
- [ ] Open the Gallery in *Settings > HUD Widgets*: it says EDITING; move, resize and fade it.
- [ ] *Make the Gallery Smaller / Bigger* resizes it.
- [ ] *World Markers*: diamonds on you and 10 m north, 10 m east, 5 m ahead; they stay on those spots as you turn.
- [ ] *Click Me*: it lights up under the mouse and counts clicks (under larp, Vodka and SHADDER, F6 frees the mouse).
- [ ] *On Demand* (turn it on in Settings > HUD Widgets): its count goes up by one per *Change the On-Demand Widget*.
- [ ] Clean recording mode hides every widget.

**Hotkeys and Input**

- [ ] *Test Hotkey* (Ctrl+Shift+T, LB + X): press, hold, let go: down, repeated and up counts. Turn *Test Hotkey
      Enabled* off: nothing counts. (If the partner got Ctrl+Shift+T first, give this one a key.)
- [ ] *In a Vehicle* (Ctrl+Shift+J) only in a vehicle; *On Foot* (Ctrl+Shift+K) only on foot.
- [ ] *Off by Default* has no key until you give it one; *Polled* (Ctrl+Shift+P); *In the Menu Too* (Ctrl+Shift+M)
      works with the menu open.
- [ ] Rebind one in *Settings > Hotkeys > Addon Hotkeys*; try to give it Kerosene's menu key: refused, with whose it is.
- [ ] *Last Key*, *Held*, *Typed* (in your keyboard layout: try accents), *Pad*, *Mouse* follow what you do.
- [ ] *Keep the Keyboard* / *Pad* / *D-Pad, A and B* / *Mouse* / *Everything* (close the menu): the game doesn't get
      them for 10 s, Esc ends it early. *Block W Only*: you can't walk forward, every other key works.

**Named Events**

- [ ] *Ping the Partner*: answered in a frame or two.
- [ ] With ViceHook 0.14.1 or later: reload a ViceMenu Lua mod, and `mod_loaded` shows in the list (from "a plugin
      or Lua mod"). On 0.14.0 nothing comes in from Lua mods: Kerosene doesn't listen there, as that made the game stutter.
- [ ] *Send a Named Event*: `chat.message={"text":"hi"}` is OK; `player_died={}` and `chat.message={bad` aren't.

**Stress** (with the *Stress Widget* on): watch *Frame Time*.

- [ ] *Shapes Each Frame* 20,000 and *Texts Each Frame* 2,000.
- [ ] *Live Picture Size* 1024 (with the Gallery on).
- [ ] *Flood Named Events*, *Churn Hotkeys*, *Churn Widgets*, *Churn Pictures*: *Churned* never fails.
- [ ] Then run the automatic tests again: still nothing failed.

**Workshop**: *What the Workshop Knows*; *Open Heavy Weight's Page* jumps to it (with the Workshop on).

**Services**

- [ ] *Services Offered* and *Addons* count what's there; *Partner* says running.
- [ ] *Call the Partner: 2 + 40* answers 42.
- [ ] *Partner: Publish or Take Away a Service*, twice: *A Service Added*, then *A Service Removed*, tick off.
- [ ] Switch *API Test Partner* off in *Settings > Advanced > Addon Settings*: *Another Addon Stopped* (switched off)
      and *A Service Removed* tick off at once, and API Test keeps running (the partner is optional). Its *Services*
      row there lists API Test's services and how often each was called.
- [ ] Switch it back on: *Another Addon Started* and *A Service Added*.
- [ ] Run the automatic tests again with the partner off: the partner's checks are skipped, nothing fails.
- [ ] Remove `APITest.asi` only, reload (Insert): nothing changes for the partner. Put it back, remove the partner,
      reload: API Test starts without it.

**Cars and Markers** (Kerosene 0.15.0): real handling, plates, traffic that stops for a siren, and markers on the game's map. Free
roam, a car you don't mind, and no changes from *Undo Test* on (each page refuses while the other's are on). "The car" is the
one you're in, or the nearest.

- [ ] In a car: *Addons > API Test > Cars and Markers > Weak Brakes, Little Steering*, and drive: it stops late and turns little.
      *Put the Car Back*: *Weight and Grip*, *Brakes and Steering* and *First Gear* show the numbers from before, and it drives
      as before.
- [ ] The same with *Heavy, Little Grip* (slow to get going, slides) and *Low Gears* (gains speed slower). Pressing one twice changes no
      more than once.
- [ ] With one of them on, get in another car of the same model: it drives as always.
- [ ] *Traffic Stops for This Car* on, and drive up behind traffic: the cars ahead stop. Off: they don't any more. It makes no sound or light.
- [ ] The same in a police car or an ambulance with its own siren on. After switching it off, traffic still reacts to the car's own
      siren, and the siren never cuts out. Then switch the real siren off: traffic drives normally again.
- [ ] *New Car with a Plate*: a car 8 m ahead with the plate API 001. Two seconds later *Its Plate* says "API  001: right". (A plate can only
      be set in the first second after a car is made, and only once. Just before it reads the plate, the page tries "TOO LATE",
      which must be refused.)
- [ ] *Put Four Markers Around Me*, then look at the minimap and the big map: north a green pin, east a blue dot, south a pink dot,
      west a gold bank. *Move Them*: all four 60 m further out.
- [ ] In a car, *Put One on the Car*: an orange car icon. Drive: it moves along.
- [ ] *Next Look*, six times: the bank and the car icon become a red garage, a light blue plane, green cash, a yellow taxi and a purple lock,
      then size 2.
- [ ] *New Car with a Plate*. On foot, go and stand next to it, *Put One on the Car*, then *Delete That Car*: its marker
      goes within about a second, and *Markers* counts one less. (Delete that car before you press Insert: a reload leaves it
      standing.)
- [ ] *Remove the Markers*: none is left on either map.
- [ ] Put some markers and changes on, then switch **API Test** off in *Settings > Advanced > Addon Settings*: no marker is left, the
      car drives as before, traffic doesn't stop for it, and the car with the plate is gone. Switch it on again: the page starts clean.

Not known yet: whether a marker's size shows (ViceHook takes it, but the game read back 1.00), and what the icons besides the car look like on
the map. Cars stop for the siren, but they haven't been seen pulling over neatly.

**Game Messages** (Kerosene 0.15.0): messages that the game draws itself. No car needed. Three checks:

- [ ] *Addons > API Test > Game Messages > Show Them All*. The menu closes. Press *Start*, watch the ten numbered messages, press the button
      when 9 and 10 ask for it (you have 20 seconds each), and answer the last pop-up. *Result* then says "good", or "good, no toast": the
      game doesn't always take a toast. The three notices of 8 may come one after the other. To stop early, open the menu and press *Take Them Down*.
- [ ] *Put Them All Up*: an objective, a hint, a subtitle, a notice and a button prompt. Close the menu to look: the notice may come after
      the hint, which stays 15 seconds. Then *Take Them Down*: all of them go, and *Left* says "none: good".
- [ ] *Put Them All Up*, then press **Insert**: none of them is left on the screen.

*Result* says "NO: " and what was refused or missing when it's bad, and "not finished: " or "not started: " and why when it can't tell. Select the
row to read the rest: what the game took, what it says it has (confirmed: a subtitle can't be asked about, so 9 at most; "not confirmed"
alone isn't bad) and which buttons arrived. results.txt has it too. The last pop-up's first button is *Ask again*, because the game
sometimes presses the first one by itself. Opening the menu in between only makes it wait. While messages are on, the other pages and
the automatic run don't start, and the other way round.

**Undo Test** (Kerosene 0.15.0): Kerosene puts back what an addon changed when that addon stops. Do this in free roam, not in
a mission, with a car you don't mind, with Rain, Snow and Body Shape off, and with nothing on from *Cars and Markers* or *Game Messages*.

- [ ] Get in a car with a radio and stop. *Addons > API Test > Undo Test > Change One of Everything*. Close the menu and look:
      a green pin on the map where you are and a blue dot on the car; a soft tone around you; *Undo Test FM* on the
      radio (the same tone); a big head; a bent left forearm; a car that is slow to get going, slides, brakes badly
      and steers little, and that traffic stops for; a dark, greenish picture. *Couldn't Change* should say "nothing: all of it worked".
- [ ] *Settings > Advanced > Addon Settings*: switch **API Test** off. All of it should be normal at once: look at the map,
      your head and arm, the picture, listen, drive the car, and drive up behind traffic: it doesn't stop for you.
- [ ] Switch it on again, get in a car and wait five seconds. *Undo Test > Is the Game Back?* says "yes, 9 of 9 back". (It reads the car's weight,
      grip, brakes, steering and first gear, the brightness, the look, the radio and the tone. The map, the traffic, your head and
      your arm only you can see.)
- [ ] *Change One of Everything*, then *Partner Changes the Same Things*: a small head, the arm the other way, a light car
      with a lot of grip, strong brakes and more steering, a bright picture, *Undo Test Partner FM*. *Stop the Partner's Changes*: the big head, the
      heavy car and the dark picture are back. *Undo It Myself*: all normal, and *Is the Game Back?* says yes.
      (*Undo It Myself* leaves the partner's changes on: a small head and a higher tone are the partner's. Stop those first.)
- [ ] The same two changes, then switch **API Test** off, not the partner: the partner's stay. Switch **API Test Partner** off
      too: all normal. Switch both on again.
- [ ] *Change One of Everything*, then *Settings > Turn Everything Off*: all normal, and both addons still run.
- [ ] *Change One of Everything*, then *Crash Me*: Kerosene says it switched API Test off, and all is normal. It stays off, after a
      restart too: **switch it on again** in *Settings > Advanced > Addon Settings*, then *Is the Game Back?* says yes.
- [ ] *Change One of Everything*, then press **Insert** (every plugin reloads, as after an addon's update): all normal. *Is the Game
      Back?* can't tell this time: the addon was loaded anew.

ViceHook.log has a line for each stop: `addon kerosene.apitest: undone: 2 markers, 1 sound, handling on 1 car, ...` It names siren
traffic too.

**The pages to try by hand** (Kerosene 0.15.0). *Put It All Back* (*Take It All Away* on the sound page) undoes what a page changed. The
screenshots page has none: switch *Show Better Drawing* off there.

- [ ] *Sound, World and Picture*: *Play a Tone Here*, then walk away: it gets quieter, and is gone 30 m on. *Put a Tone on the Car*: it moves
      with the car.
- [ ] *Bodies*, near a few people: *Big Heads on Everyone*, *Turn an Arm*, *Make One Fat*, *Make One Thin*. Then *A Big Belly for Me*, and move
      Belly Fat in Player > Wardrobe > Body Shape: your slider wins.
- [ ] *Clothes*, near a few people: *Give Somebody Another Top or Pants*, *Take Off a Hat, Glasses or Mask*. After *Put It All Back* they wear
      their own again within a few seconds.
- [ ] *Phone Apps*: *Add a Test App*, close the menu, open the phone and choose the new tile. *Open It Now* works while the phone is open. After
      *Put It All Back* the tile is gone the next time you open the phone.
- [ ] *Live Game Values*: drive and watch *The Car Now*. *Everyone Near Walks Fast* on a busy sidewalk, *Much Higher Top Speed* on a long road.
- [ ] *Weapons*: *Lend Me a Weapon*, *Full Ammo*, *Scatter My Gun's Bullets* (shoot a wall before and after). *Put It All Back* takes the lent
      weapon away. **Give Me a Pistol is for good:** it's saved with your game.
- [ ] *Screenshots and Drawing*: *Take a Screenshot*: the menu isn't in it. *Take One with the Menu* needs `in_frame=1` under `[overlay]` in
      `ViceHook.ini`. *Show Better Drawing* says what each thing should look like.

**What Works Here** (Kerosene 0.15.0): every name `has_feature` knows, and its answer on this PC.

- [ ] *Addons > API Test > What Works Here*: with ViceHook 0.31.0, *Has Feature Says* is "33 yes, 7 no, 2 unknown". Unknown: game_alert and
      sound. No: money, item_give, item_count, shop_item, catalog, thumbnail and texture_replace, because their calls aren't in Kerosene yet.
      *ViceHook Says* is "37 yes, 0 no, 5 unknown". Unknown: game_alert, sound, catalog, thumbnail and texture_replace.
- [ ] The same page in another language: the reasons after "unknown:" and "no:" are translated once there are any.
- [ ] To see a real no: close the game, keep a copy of `mods\ViceHook.dll`, and put an older one in (0.27.0 is in Kerosene 0.14.1's zip).
      *ViceHook Says* is then "28 yes, 10 no, 4 unknown", and *game_alert* says which ViceHook it needs. Put the new one back.

**Limits Test** (Kerosene 0.15.0): ViceHook and the game have room for only so many bones, phone tiles, text labels, cars and peds, so
each addon gets a share. This page asks for more. On foot, in free roam, with an empty road or lot in front of you.

- [ ] *Addons > API Test > Limits Test > Ask for Too Much*. *Bones*, *Phone Tiles* and *Text Labels* each say good. (*Bones* can say
      skipped, when your body has fewer bones than the share: set *Bones Per Addon* to 10, *Give It All Back*, and ask again.)
- [ ] *Settings > Advanced > Addon Settings > Shared Limits* shows the same numbers, with API Test's name under them.
- [ ] Open the phone: four more camera tiles on the home screen. They do nothing.
- [ ] *Does the Partner Get Some?* says yes.
- [ ] *Settings > Advanced > Addon Settings > Limits*: set *Vehicles Per Addon* to 3. *Limits Test > Spawn Cars Until Refused*: three cars, and
      *Cars* says good. The game doesn't hang. Set *Vehicles Per Addon* back to 49.
- [ ] *Give It All Back*: the cars are gone, and the tiles too the next time you open the phone.
- [ ] *Ask for Too Much*, then switch **API Test** off: Shared Limits shows none of its bones, tiles and labels.

ViceHook.log has a line for each: `addon kerosene.apitest: its share of phone tiles is used up (4 of 4; everyone has 4 of 14): KEROSENE_LIMIT...`

Send results.txt with any report (*Save Results Now* first: it has what *Is the Game Back?* found).
