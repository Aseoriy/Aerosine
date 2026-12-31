# Known limits (alpha)

These need a native function GTA VI 1.0.2.1 doesn't have, or one nobody has found yet. The rows are in the menu,
marked **N/A**, and say what to use instead.

- Vehicle paint, liveries, parts and nitrous (they work: Vehicle > Vehicle Modifications since 0.10.2, Mod Shop since 0.11.1). They fit the game's own mod items with the four-cell fit (vehicle, item, false). The limits that remain: paint is matched to the
  nearest of the game's own paints (about 4,000 in 1.0.2.1), so an exact RGB value can land a shade off. A vehicle with
  no mod component (some can't be modded) can't hold parts: Kerosene leaves it alone and the menu says so (0.15.5, #492). Vehicle Armour (0.14.5, #262): Protected
  Fuel Tank is a switch on the car, not a part, so it isn't kept in the save (set it again after a load or on a new
  car), and Remove Armour leaves the bulletproof glass, the car's windows part (Back to Stock puts it back). Mod Shop (0.11.1, build 1.0.2.1 only):
  Full Upgrade picks the highest "Stage" / "Level" by name, else the last part listed, which may not be the strongest
  in a slot with many parts. Back to Stock (0.14.2) knows a car from Kerosene's first change to it in the session:
  parts put on before that count as its own. Parts for This Vehicle, Every Part in the Game and Show Every Slot use the game's add
  routine without the shop's kit check: a part made for another model may not show, or sit in the wrong place. Wheel
  and tire steps other than wheel size and rim offset are numbered (Width 1, 2...) in the game's order: their values
  aren't decoded yet. Part names are the game's English ones in every language; the game names only the 11,461 parts its shops sell. A colour without a name shows by its colour and hex, and a model's own part with no name anywhere in the game's files (about 15,900) as its slot and place, "Spoiler 3 (factory)". Saved Vehicles can't save the dirt
  (no getter in this build) beyond a dirt slot, or a plate's text (My License Plate, if you set one, goes on it instead). Unlimited Nitrous is EXP: its natives come from VISE's static research, not yet
  checked in game here.
- Police Siren (#126): traffic stops for it since 0.15.0, but cars haven't been seen pulling over neatly to the side.
- Anywhere menus (0.15.5, EXP, #446, build 1.0.2.1 only): new, so save your game first. Clothes Anywhere gives you what you put on, what you already
  wear, and one piece for each empty shelf, for good. With Room for More Clothes or Passers-by's Clothes on, keep them on: a game started without
  them, or without Kerosene, drops those clothes, and your next save is without them. Don't save from the pause menu while Tattoo Anywhere is
  open: you're undressed then, and the save can keep that until the next one; the same if the game switches you to the other lead meanwhile. Clothes taken off
  for it come back when you play that character again. If a mission or a switch interrupts a menu, the game may move you to its shop as it ends.
- Taking tattoos off (0.15.5): they stay in your inventory, only not worn. Wardrobe > Remove Tattoos lists tattoos only and isn't there in missions. Restore Character,
  Original Outfit and saved 1:1 outfits bring back the tattoos that were on when they were saved. A tattoo put on over a look of Wear Their Look belongs to that
  look. Should the shop menu put pants on you all the same, they come off a moment later. On a game build other than 1.0.2.1 a new tattoo replaces only the one in the same slot.
- With a version of a hairstyle the Wardrobe doesn't list (the game picks one for some styles, such as Lucia's bun), a change of clothes can drop a tattoo that is neither in
  the wardrobe nor put on with Kerosene, one from another mod for example (seen in the simulator, 0.15.5).
- 64 pieces (0.15.5, #551): an outfit with more goes on without some accessories, and Kerosene says how many. Close to the limit the last ones go on by hand, which takes a few
  seconds longer.
- Make It My Personal Vehicle (0.15.5, EXP, #419): cars, trucks and motorcycles only. It's still yours after a save and a load (works in game,
  2026-12-29). Save first all the same: what the game does with the one before isn't known.
  The game sometimes registers the vehicle but its story doesn't follow it: Kerosene only waits, up to 30 s, and then says to load your save.
- Guns a save keeps (0.15.5, #432), build 1.0.2.1 only: guns and melee weapons, for Jason and Lucia as themselves. Throwables, tools and weapons
  lent by an addon are given as before, and so is everything during a mission that uses an inventory of its own. A gun that's only on your body (lent by the
  story, picked up, or given by an older Kerosene) isn't kept by a save, and the menu says so: drop it and give it again. Every gun you give yourself stays in
  your locker. With no room, one of your guns goes back into the locker.
- Saved Vehicles (0.15.5, #490): a saved vehicle can take a few seconds until every part is on, and you're put in it after that. One that was
  saved without its wheels keeps the ones it has. With No Trackers on, a saved tracker isn't put back.
- Wear Their Look in missions (0.15.5, #454): the look stays on, and you can put one on. When the mission dresses Jason or Lucia itself, it's back after a few
  seconds; after five times in a minute it pauses (Wear Again). Revert during a mission puts the clothes back piece by piece, so until the mission is over a bit of
  the body can show through, and tattoos can be missing.
  While you're a model (Become Them) in a mission, the game's checkpoints still wait: go back to Jason or Lucia first.
- The inventory reads empty (0.15.5, #454): after starting a new game in the same session, Kerosene can say your things are gone. It stops once you pick something up.
- Children's clothes (0.15.5, #494): a few grown-ups can't be changed either, because the game's data doesn't tell their age: cs_zach, cs_rolo_cristobal,
  cs_raina_koleva and a few others, the shop mannequins, and ped models added by mods.
- Add All to Wardrobe (0.15.5, #495): everything for both Jason and Lucia is about 5,900 pieces, more than the game's 5,700. Add All stops 100 pieces before
  the limit. Kerosene can't take pieces out of the wardrobe again.
- How clothes are worn (0.15.5, #546): putting on another top, trousers or shoes sets the other clothes back to their usual way of wearing (a hood, a cap and
  glasses stay as they are). Wear the saved outfit again to get it back. An outfit of Jason or Lucia saved before 0.15.5 doesn't have it: save it again.
- Pause Mission Timers (0.15.5, EXP, #536): everything else a mission times waits too, so if a mission doesn't go on, switch it off. In story missions it goes
  off by itself after 10 minutes. Countdowns that count in another way aren't stopped. Unloading or reloading Kerosene makes a paused countdown jump on.
- Match PC Clock (0.15.5, EXP, #523): a game day takes 24 hours, so whatever waits for the next day in the game waits that long too, and the game's own weather
  should change more slowly. When a mission or a scene sets the time, it waits until half a minute after.
- Auto Drive (0.15.5) can still hit something when there is no room to go round it, above all at high speed. It slows down for bends only to a waypoint,
  whose GPS route it can read (1.0.2.1 only; the log says "the GPS route couldn't be read" otherwise). Saved locations, places, Cruise Around and the Off-Road style
  rely on the game's own driver for bends.
- Body Shape next to another mod's hook (0.15.5, #579): it works when that mod hooks the game's body setter with ViceHook's usual hook. With another
  kind of hook it's N/A after a reload, until the next start.
- Spawning many peds (0.13.1): the game has room for only so many people and animals at once. With about 120 spawned,
  a new one may not be made: Kerosene waits 12 s, then says the game may have no room (Ped Spawner > Delete All Spawned
  frees it). It never asks for that one again, and if the game makes it later anyway, it's removed at once (ViceHook.log:
  "was made after all: removed"), so nothing you didn't ask for appears. Before 0.13.1 such a spawn could land later,
  two or three times, as people and animals nobody spawned. Vehicles and Spawn by Hash objects work the same way.
- Wardrobe for NPCs, spawned peds and models you became (0.10.0, EXP, build 1.0.2.1 only): NPC Inspector > Clothing, Spawner >
  Ped Spawner > Clothing and the Wardrobe while you're a model work on the ped's live look through the game's own loader.
  The catalog is Jason's and Lucia's: a piece made for another body may not show (the notification says so). The game
  can dress an ambient ped again when it reloads it (peds you spawned keep their clothes). Put Clothes Back only knows
  the look from before Kerosene's first change in this session; a piece whose key the game's record doesn't hold, and
  that isn't in the catalog, can't be put back. Outfits are per model name. Hair and brow colours only show on the
  catalog's hairstyles (most peds' own hair isn't one): put a hairstyle on first.
- Reset Kerosene (0.12.0, Settings): Reset Settings to Defaults reloads Kerosene through ViceHook's plugin reload (the
  same as Reload Plugins); with an older ViceHook.dll that can't, the defaults come at the next game start, and nothing is
  saved to settings.ini until then. Your old settings are in `Kerosene\backup\reset-<date>-<time>\`: copy them back with
  the game closed to undo. Reset Characters to Original uses the restore points (Restore Character (Failsafe)): Jason and
  Lucia go back to the first whole look Kerosene saw of them, which is their look from before Kerosene only if Kerosene
  0.12.0 saw them before you changed them; with no restore point yet they aren't changed (you're told). The game's own
  progress (cash, training levels, story) is never reset.
- NPC pieces' colours (#306, 0.14.2): some NPC pieces come out in one flat dark grey (a white medical coat, scrubs,
  gloves on a spawned NPC). Their colour is in tags on the game's child versions of the item, and Kerosene puts on the
  parent the game can load by key, which carries none. No colour can be picked yet.
- Room for clothes (0.15.5, #551, build 1.0.2.1 only): the game holds 1,300 pieces and looks at once, those of everyone around you included. When
  it's nearly full, Kerosene loads nothing new and says "the game has no room for more clothes right now". Pieces make room again after 20
  seconds. A look nobody wears can then have to load again when you pick it.
- 64 pieces on one person (0.15.5, #551): the game holds that many at once, the parts of the body included (Jason and Lucia have about 30 of
  their own), and crashed on the next one. Kerosene puts no more on and says so: take something off first. A piece that takes another's place
  still goes on.
- Add All to Wardrobe (0.14.2, EXP, #223): about 3,000 pieces through the game's own transaction, 25 to a commit,
  600 ms apart (about a minute, while Kerosene's other jobs wait); what it adds stays in the save. Hairstyles, hair
  colours, facial hair and brow colours are left out: the game offers them only slots with no room (`fits = 0`), where
  a booked change never shows in the wardrobe. The simulator has no transaction code: the row says so there.
- NPC gear in Extra Pieces (0.12.0, EXP): the pieces come from the NPCs' kits and are made for their bodies. One marked
  "big body" is cut for a larger model and may not show, or show oddly, on Jason or Lucia; the game decides. A piece
  that still shows nothing after its other keys are tried says so ("nothing changed on screen"). Some show nothing on
  Jason or Lucia whatever is done, their kits loaded (Swimming Underwear 2 style 4 on Jason, 0.14.1). Most NPC pieces need
  the kit of a ped model that wears them: the first one from a kit takes a few seconds while the game reads that kit, and
  Kerosene keeps the last 24 kits registered; a piece whose kit doesn't come in within about 8 s says so. An animal costume's
  head is a separate mask ("Animal Costume N Head", in Costumes): the four suits the game's outfits give a head put it
  on with them, and since 0.12.1 the suit and its head are a set: the head takes the place of any mask, balaclava, hat or
  helmet (kept, and put back when the suit comes off, where nothing else has taken that place), another costume takes the
  old head off or swaps it, and a costume picked again puts a missing head back. Animal Costume 1 (style 1), 5 (style 1)
  and 6 (style 2) have no head in the game; the game's NPCs also wear gloves and shoes with some suits, which Kerosene
  leaves to you. Costume sets are checked in the simulator, not yet in game. The women's
  animal costume is in no kit, so it has no item id and isn't listed (the men's is). There are no radios in any kit. An
  item that comes in several packs is listed once per pack, with the same name and a style number. The
  game's own pieces (a shop or mission mask) are kept over a Wardrobe change, Put Clothes Back and saved outfits by
  their key or one built for them; one the game has no key for on that body can't be put back (the log names it).
- **Body Layers** (Wardrobe, 0.12.1, EXP, from Syarx's #66): Jason and Lucia only. Layers the game has no name for show
  their item number, so finding the one you want can take a few tries. A layer is kept off by taking it off again when
  the game puts it back, so it can show for up to half a second after a change of clothes, an interior or a respawn; if
  the game puts layers back more than 30 times in a minute they're left on (and you're told). A layer taken off without
  a key the game can rebuild can't be put back on its own: select it again (Kerosene stops keeping it off), then Put
  Clothes Back or a respawn brings it back. Kept-off layers
  are per body model, so they come back if the character's body model changes (Match Body, a mod).
- Character Looks (0.10.0, EXP, build 1.0.2.1 only): a look goes on once. When the game dresses the ped again itself (a
  cutscene, a respawn, a model change, an ambient ped reloaded) it picks a look of its own: choose it again. Only models
  with looks in the game's outfit data have any (the page says when one has none). Checked in game on you (all nine of
  cs_mandy's looks under larp); on NPCs it is the same call on another ped. A story model's own clothes have no key the
  game keeps: Put Clothes Back can only put such a ped back into the look it wore once Kerosene has seen that look (put
  it on once); until then it says to pick the look in Character Looks. Wearing Now leaves out pieces in categories
  Kerosene can't name (they may be the body), so an NPC piece in such a category isn't listed.
- Armour Vest (0.11.0): checked in game as Jason (the vest gave 150 / 150 armour; the armour profile alone gave none).
  On a model you became the vest goes on its look: whether that gives armour isn't checked yet. If it ends with "No
  armour", ViceHook.log has every vital before and after each step (`armour:` lines): please send it.
- No Restricted Areas (0.14.0, artinMirzay's #290; EXP, World > Restricted Areas): 1.0.2.1 only. Tried in game around a story house, its rooms and
  stairs (larp-more-better, and on Vodka on 2026-12-18: 47 of 47 checks in place); shops and other venues not yet (a venue's own script may still take your gun away). While Use
  Weapons is on, every limit of the player's area-lock words is lifted, not only the combat ones; while Attack Anyone is on, peds can be hurt by anyone, not only by you (their immunity checks don't say who the attacker is). A ped you
  aim at or shoot loses its protections for good (the game may set them again later), even after the option is off.
  Spare Story Characters spares the other lead and your group, not every mission ally. Throwing can start slowly in a
  room, and a tenant can take more shots than a passer-by (150 health, and some hits do little near the end). Another
  mod that hooks the same routines (bbc-mods' Free Combat) changes their first bytes: those checks are skipped and
  ViceHook.log names them.
  A tenant or story character you hurt or kill is muted (its lines were written for a friendly scene): the line it is
  saying is cut, and so is any line it starts while muted; street peds aren't. Each cut comes up to a tenth of a second
  late, so the start of a line can still be heard. Whether this also silences a hurt ped's pain sounds isn't known yet.
  Fighting them: the IsFriendly call that gives melee its target is also asked a few times a second outside melee,
  and what else it decides isn't known. Tried with fists, grapples and a knife on two tenants. Locking on still gives
  the game's social options (taunt, defuse) rather than a fight: attack without locking on, as with any ped that
  isn't hostile. With Spare Story Characters off, Jason or Lucia (whoever you aren't) can be shot and hit by a thrown
  knife (the game takes relationship points for it), and punched and fought too, except while with you through the
  game's meet-up: then the game never makes the other lead your melee target while alive, even once hurt (not his
  flags, nor the friendly, group or lead checks, nor his protection; tried in the lab). Tried with Jason. Once hurt he
  is muted like a tenant until the option goes off (or Attack Anyone does).
  Its parts' switches (Use Weapons, Attack Anyone, Steal Cars) are split by what each check was seen
  doing in the lab: each one alone isn't tried in game yet. With Use Weapons off and Attack Anyone on, guns may stay
  put away in the rooms (only the melee inputs are kept from the game's disables); with Attack Anyone off, a street ped in the neighbourhood may stay
  out of reach of your gun as well.
- Sprint Indoors (0.14.0, Daniel210191's #296; Player > Movement): game build 1.0.2.1 only, and a ViceHook with unload
  handlers (0.10.0 or newer; with an older one the row is N/A, so a reload can't leave it on). The game's own robbery
  movement is left alone, and scripted actions can still slow you. The speed curve is only changed for the usual
  human rig: an animal or another rig you became keeps the game's indoor speed.
- Drivetrain & Sound (0.14.0, #211): game build 1.0.2.1 only (its gearbox fields, audio and wheel data, each checked
  before use; on another build it says so and stays off). Another gearbox mod (VIper Manual Transmission) and this one
  can't run together: it says so. CVTs and single-speed vehicles get the tachometer only. Exhaust sounds, smoke, TCS,
  ESC and the wheel monitor need its game callbacks: a Linux `make` with Visual Studio 2019's headers (or `AUDIO=0`)
  builds without them. The shortest gap between pops is a frame; the clutch, engine brake and smoke are approximations.
  The shift, clutch and range buttons are kept from the game through Kerosene's GameInput filter: with
  `pad_game_filter=0` the drivetrain shifts from the keyboard only (it says "Keyboard only").
- Auto Drive (0.11.0): the game's driver AI drives, so it drives like the game's traffic (Calm waits at lights; a road it
  can't route to ends with "the car isn't moving"). A car goes to the road nearest the target; to the waypoint, since
  0.14.0 (#229), along the GPS route, with the game's GPS driving flag (`0x4000000`, found on 1.0.2.1). With no route,
  or past its end, it goes to the road by the waypoint after up to 45 s of driving without getting closer (90 s where the GPS route is read). Saved
  locations and named places have no GPS route: they're driven to the old way. Off-Road drives straight at the target:
  in the city it runs into things, more so at high speed; stuck twice or 45 s without getting closer, it goes by road for
  the rest of the way. Cars are checked in game;
  boats, helicopters (they land at the end) and planes (handed back to you in the air) use the game's pilot tasks with
  GTA V's arguments and aren't checked yet. The driving styles are GTA V's driving-style flags: if one misbehaves, the log
  line (`autodrive:`) names it.
- Another program in front (0.11.0): the controller works the menu only while nothing of that program lies over the
  game; drag it to the other monitor (or minimize it). The keyboard needs the game in front. Both need the ViceHook.dll
  from the 0.11.0 download (an older one hides the menu whenever another program is in front).
- Menu speed on a slow PC (0.14.2, #335): the menu moves once per frame of the game's scripts (ViceHook.log's "script
  ticks" lines; 12 to 60 a second), so at 14 a second a press can take up to about 70 ms to show. A quick press that
  falls between two frames is caught (the game window's key messages; Xbox pads read every 4 ms), but the layer's
  SDL 3 pads and the PlayStation pads Kerosene reads itself are still read once a frame.
- Hotkeys on a controller (0.11.0): a combo with the d-pad, A or B (the buttons that work the menu) runs only with the menu
  closed; RB + d-pad right can't be picked (ViceMenu's key); - can't be a hotkey (it's Back). Checked in the simulator,
  not yet in game.
- Remember Options (0.11.0): never brings back what shouldn't switch on by itself at a start (Noclip, Freecam, Ghost
  Observer, Freeze Player, Freeze Traffic & Peds, Riot Mode, Keep Area Clear, Stay Undressed, the clock and game speed,
  Clean Recording Mode), nor your game's own progress (Criminal Profile, Relationship) or the Heat switches. Options come
  back once you've been in control for 5 s. The 0.11.0 menu reorganization keeps every remembered option's key.
- Update check (0.11.0): it needs the internet once a start; offline, behind a firewall that blocks Kerosene, or with
  both servers down, the version just keeps its usual colour (ViceHook.log's `updates:` line says what happened). It
  reads the latest *release*, so a release that's only a draft or a pre-release on the servers isn't offered.
- Grip above 100% (0.11.0, works in game; in the Handling Tuner since 0.15.0): there's no grip, downforce or per-vehicle gravity native in this build, so Grip pushes the vehicle
  into the road each frame it's on the ground (an impulse relative to its mass, along its own down axis). It's left out
  in the air, in water, tipped past about 70 degrees, for a passenger and in Noclip, and on boats, aircraft and trains /
  trailers (by category, plus the aircraft filed under Emergency & Military); a vehicle not in vehicles.txt gets it
  unless the game says it's a boat. `grip:` lines in ViceHook.log say which vehicles it held and which it left alone.
- Vehicle Jump (0.11.0, works in game): there's no vehicle-jump native, so it's a kick straight up. A car on its springs doesn't take
  all of it (#72 read 2.0 m/s from a kick of 3), so Kerosene reads the climb for a quarter second and adds what's
  missing, at most half a kick more: a vehicle that takes much less than half (if any does) jumps lower than asked.
  Each jump's `vjump:` line in ViceHook.log says how high it went: please send it if a jump is off.
- Police Siren (0.11.0, works in game, build 1.0.2.1 only): there's no siren native in this build, so it's three siren parts of the
  police presets, put on with the game's add routine. The first time in a session the parts are looked up (from the
  item catalog at once, or by a memory search of about 2 s); ViceHook.log's `siren:` lines say which way it went and
  how it ended: please send them if it doesn't work.
- Police Siren flashes the vehicle's own lights. It adds no light bar: that's another part, and only police models have one.
- Remove Police Siren (0.15.0, #271): the siren has to be off first. It puts back the parts that the siren replaced in this session; on a car that got its siren
  earlier, only the siren goes. One from an older Kerosene also has the police plate, and keeps it.
- KERO Radio (0.15.0): songs over about 12 minutes are left out and folders in the folder aren't looked in. Where the game's picture file can't be
  found or swapped, it has Symphony FM's icon on the wheel (ViceHook.log's `kero radio:` line says why). The game's volume settings
  don't change it.
- No Vehicle Ejection (0.12.1, #161, build 1.0.2.1): motorcycles and bicycles only (a bike the game doesn't call one
  and Kerosene's list doesn't have, such as an addon model, isn't held); going through a car's windscreen is another
  mechanism, not covered.
- Give Weapons (0.13.0, #17): the list is the game's item catalog of 1.0.2.1 (130 weapons); a weapon a later build adds
  isn't listed until the catalog is read again (tools/re/gen_weapons.py), though Spawn by Hash gives it. Hidden & Unused
  (EXP) are items with no name, no shop and no description: the game accepts them as weapons, but they may do little
  or nothing in your hands. The Story & NPC Versions (EXP) are what missions and NPCs carry. Names and
  classes are the game's in every language it has; Turkish has no game text. The line about each weapon is Kerosene's own
  (0.15.0), written from the weapon's stats, in every language. Engraved, a weapon part that fits no gun, is left out. The Metal Detector is grayed
  out: the game gives it but won't put it in your hands from a menu (SET_CURRENT_PED_WEAPON and the same by its
  inventory GUID both leave you unarmed, checked in game); only its own metal detecting does.
- Item Spawner (0.13.0, #17): works in game (STAKS cards and a document, 15 Dec); other kinds not each checked yet. Only
  Jason and Lucia keep items (as anyone else it says so). Items are booked through the game's purchase transaction (no
  price): a kind the game finds no slot for is refused, and the log says so ("no slot for it").
  Have is the game's own quantity of the item. Where an item lands is the game's choice; a give that lands nowhere is
  tried two other ways and then reported (the log says where it went). Story Items (EXP) are the items missions hand you: outside their mission one may do nothing or confuse that
  mission, so save first. Hunting & Wildlife and Hidden & Unused are EXP (carcasses and nameless items may do nothing).
  The game's collection (Mark Found in Collection, Register What I Have, EXP): the STAKS cards aren't tracked there by
  their item hash (checked in game), so for them it does nothing; an item it doesn't track is simply given, and one it
  does is counted found once, never more (research/items/CATALOG.md: `lab items` tells). The list is the catalog of 1.0.2.1; Spawn by Hash's Inventory Item takes any other hash.
- Unique Variants (0.13.0, out of EXP in 0.13.1): the gun and the variant's part go in (in game, 16 Dec), and the gun keeps showing its
  standard look: a gun's own slot holds one base part, and the standard one stays the one shown. ViceHook.log's
  `weapons: variant` line says what happened (research/weapons/MODS.md).
- Customize Weapons (0.13.0, works in game): only Jason and Lucia keep parts. A part goes on every copy of the gun you
  carry (each Give Weapon adds a copy; the one in your hands can be any of them), and a copy kept elsewhere (a stash)
  keeps what it had. A finish goes into an empty finish slot; one already set stays as it is (the game takes no second
  finish there). Parts and finishes are the game's own inventory items; whether they stay after a save and reload isn't checked.
  A gun with a unique variant on takes its standard base part back when a part goes on (a variant's base part has
  no part slots; also when only the variant is fitted since 0.15.0, #413). ViceHook.log's `wmods:` lines say where each part went.
- Remove All Ammo (0.12.1, #120, build 1.0.2.1 only): no ammo native lowers the ammo, so it writes the game's ammo
  records, found by a search the first time in a session (a few seconds, when other jobs wait), and again after a load
  moves them. Throwables are left alone (at 0 the game takes them away). A weapon it emptied is filled again by Refill
  All Ammo, Infinite Ammo or giving it again (the game's own refill can't).
- Aim Assist (0.12.1, #29): the head and chest are fixed heights above the ped's middle (the game's bone positions
  aren't confirmed yet), so a crouching, lying or seated person can be missed high in Bullet mode (Direct Hit takes its
  damage anyway). The lock follows a target between its 15 looks a second, so the person nearest the crosshair can
  change a moment late. Bullet mode fires a bullet from just in front of the target, so with the Line-of-Sight Check
  off it reaches people behind walls. A bullet that doesn't hurt is made up for 0.15 s later; a target the game won't
  let you hurt (a story character in a scene) can't be killed this way either. Shots go where the lock is even when a
  closer person stands in the line of fire. The circle and box are drawn by the overlay, so they show in recordings
  unless Visuals > Recording & Capture > Hide From Capture is on.
- Super Jump (0.11.0): there's no super-jump native, so Kerosene shapes the game's own jump, and the game fights it near
  the top: up to about 20 m you get close to Jump Height, above that less (50 m reaches about 38 m). A wall in the way
  stops the push along the ground. Explosive Landing (0.12.1, #138) needs a fall of 1.5 m or more (not a hop onto a
  ledge); its blasts hurt everyone around you, bodyguards included, and set nearby cars alight (one that blows up after
  the landing's protected second can still hurt you).
- Heat (0.11.0, build 1.0.2.1 only; Player > Wanted Level > Heat): since 0.15.0 (#394, for #225 and #368) Clear Heat, Clear
  Wanted Level and the clothing, appearance and vehicle icons go through ViceHook's own police fields (ViceHook 0.29 or
  newer; the zips have 0.38.1), with no memory search. With an older ViceHook, or when a field call fails, Kerosene looks
  for the police records in the game's memory, as before: writable memory below 8 GB that the game is using, on a thread of
  its own, so the menu never waits for it (0.14.2, #368). That search can find nothing (seen on Vodka). ViceHook.log's
  `heat: path = ...` line says which way ran and why. After Clear Identification the clothing icon can stay while your
  character is in underwear. The Vehicle Icon and the switches one at a time haven't been checked in game through ViceHook
  yet, nor any of it as Lucia. The weapon icon isn't stored: the
  game checks it live (a weapon in your hands in the area), so it can't be cleared. The heat level can only be ended:
  writing a higher or lower tier changed the record but not the red stars. The CCTV, cloud CCTV and couple icons haven't
  been seen in game yet. See [research/heat/NOTES.md](../research/heat/NOTES.md).
- Body Shape (0.10.0, EXP, build 1.0.2.1 only): Jason and Lucia only, never a model you became (those keep the game's
  body). Not yet checked in game. A body control the game keeps setting itself (one an animation drives) is left to the
  game: the slider stops holding it until you move it again. Size goes from the character's own up to 125%, never
  smaller. Face, fit, bounce and standing need the game's skeleton-posing routine untouched: with another mod that
  hooks it (the Modmee Character Editor itself), they stay off and the page says why; body sliders and size still work.
  After a fault in a game call that part is off until the game restarts (ViceHook.log says which).
- Outfits (0.10.0): a story model's own clothes have no key, so its outfit is saved as its look plus the pieces put on
  or taken off; until Kerosene has seen that look (put it on once in Character Looks) the outfit isn't saved. A piece
  with no key that isn't in the catalog can't be put back on a ped that no longer wears it (it's kept when it's on),
  unless the game's own key builder knows it for that body (0.12.1: Wear by Hash pieces, in an outfit's 1:1 list).
  Outfits saved by an earlier 0.10.0 build were never written (they were dropped when the file was saved). Wearing an
  outfit of another model on an NPC swaps the NPC for a new ped of that model (its tasks and ties to a mission don't
  carry over); Jason, Lucia and bodyguards aren't swapped. 0.11.0: every outfit also keeps every piece worn when it was
  saved and ends with a 1:1 pass; a piece with no key of its own (some of a story model's own) only comes back with its
  look, a piece of a category Kerosene doesn't know is never taken off (it can be part of the body, as cs_mandy's skin
  parts were), and hair only comes off once the saved hair is on, so those can still differ: the notice says how many,
  ViceHook.log which. Body Shape isn't part of an outfit.
- Jason and Lucia: a piece the game won't add to their wardrobe (most unowned ones) is worn on the live look only, so a
  safe house, a respawn, a mission or Put Clothes Back takes it off again (they dress from the wardrobe). Since 0.14.2
  (#364) Keep Changes in Save writes each change into the outfit the game keeps for the save a few seconds after the
  last one, so a load brings it back; not during a mission. Writing it makes the game dress them again, so the look can
  blink once (what came off goes straight back on). Since 0.11.0 a
  saved outfit, and a piece put on from the Wardrobe, goes on in one build of the game's own dressing with every piece in
  it (what's on now, less what the new piece replaces; over a mission or cutscene look a piece still goes on over it);
  a piece the build leaves out goes on by hand once the build has landed and is checked twice
  ([#75](https://github.com/ACDevkit/Kerosene/issues/75) by BrianFinch-1). 0.12.1: a piece outside the catalog (Wear by
  Hash) is never in that build: it goes on by its key after the build has landed, so an outfit with one takes a few
  seconds instead of about one. A piece the game keeps removing is named in
  the notification ("... except N pieces ..."): select the outfit again. ViceHook.log says how many pieces each build
  took ("in one build: N pieces, N taken by the build"). Checked in the simulator, with a late build too, not yet in
  game.
- Wardrobe lists ([#76](https://github.com/ACDevkit/Kerosene/issues/76) by IAmZT90, [#89](https://github.com/ACDevkit/Kerosene/issues/89) by xiaomingwa, 0.11.0): a piece is listed for Jason or Lucia by the catalog's gender tag, or for an
  untagged piece by the shop that sells it (the 0.11.0 audit); the few sold nowhere and untagged (54 tattoos, hair
  colours, brow gels) show for both. With Both Genders on, the other character's pieces may not fit or show.
  69 pieces have no name anywhere in the game's files: they're numbered per kind ("Tattoo 3 (no name in the game)").
- Extra Pieces (0.11.0, EXP): the game's pieces outside its catalog (kit table, story outfit sets) have no names and
  are numbered; some kit pieces are shop displays (a single shoe, an open or closed variant) and may not show on a
  body. A saved outfit keeps such a piece by item only, so one that comes in several packs comes back in its first.
  Phone cases go through the character's inventory, like an unowned wardrobe piece: one the game won't add says so.
  Not yet checked in game. NPC-only outfits and cutscene-only pieces aren't listed: their files (the game's `.#kit`
  archive and the cutscene MetaPed archives) aren't decoded yet; Character Looks and Dress Me Like This Ped reach many.
- Character Looks for Jason and Lucia (#40, 0.11.0): a look is the whole outfit of their own model, put on the real
  character; the game dresses them from the wardrobe again at its next change (a mission, a cutscene, a safe house), so
  choose it again or save it in an outfit. An outfit that exists only inside one scene, in neither the game's catalog
  nor the model's looks, can't be listed.
- Animal Controls (0.10.0, EXP): the attack is Kerosene's own pounce and hit; the game's attack task only plays the
  bite clip, and some species may have none (the hit still lands). Calls use the game's bark and warn tasks, so a
  species without one is silent. A bird the game won't fly can be flown with Player > Noclip. Some species may have no attack or sound of their own (fish, insects).
  A water animal can't get along on land: become it in the water. Every animal model in the name list is listed; one
  the running game rejects is hidden, so the count in game can be lower than 304.
- Key Bindings (0.11.0): a binding runs with the menu closed only, one row a frame. Rows that pick a hotkey can't be bound
  (0.15.0, #411), and Reset Hotkeys doesn't clear bindings: delete them in Settings > Key Bindings. Keep From Game needs the layer's
  per-key keyboard filter (the one that lets WASD through with the menu open); without it the game gets the key too, and
  pad buttons reach the game too, as the hotkeys' do (Pad Combo Window holds a combo's buttons back until it's clear whether it's a combo). A row is found by its page and English label: a row whose label
  changes with what it shows (a saved slot's name) can't be found once it changes, and the binding says so. Checked in
  the simulator; in game only #109's own keys so far.
- The menu is ViceHook's own window over the game (GTA VI has no drawing natives), not part of the game's picture:
  screenshots and recordings show it unless Visuals > Recording & Capture > Hide From Capture is on. Lossless Scaling and Magpie are handled
  since ViceHook 0.3.4 (the menu is kept out of their capture and drawn over their picture: #61); another scaler or
  frame-generation tool that captures the screen can still show it twice (its WGC capture, which takes the game's
  window alone, avoids that). On Linux, a separate window over the game isn't always shown: under Wayland through
  XWayland it can be black, invisible or flicker, so play borderless (Alt+Enter) or start with `PROTON_ENABLE_WAYLAND=1`
  (#22, #87; Kerosene says so once, 0.12.1). On niri neither helped in #87. Under Gamescope Wine keeps the keyboard from
  the game unless `UseTakeFocus=N` is set in the prefix's `HKCU\Software\Wine\X11 Driver`: since 0.12.1 Kerosene sets
  it when it isn't set (restart once), and clears the overlay's last picture that Gamescope kept showing after the menu
  closed (#38). Another plugin's drawing can still be left on screen there until ViceHook does the same. Drawing the
  menu inside the game's picture comes with the move to VISE.
- Reload Plugins (0.11.0): its key is ViceHook's, changed only with the ViceHook.dll of Kerosene 0.11.0 (ViceHook 0.3.3);
  another ViceHook.dll keeps Insert. Each mods folder's ViceHook has its own `ViceHook.ini`.
- Addons (0.10.0): ViceHook loads plugins only when the game starts or on its reload key (Insert unless moved), so a new addon copied in
  while the game runs shows up after that (Rescan Addons only finds plugins ViceHook has already loaded). An addon is
  native code in the game: Kerosene catches its crashes and exceptions and switches it off after three in 30 seconds,
  but an addon that overwrites the game's memory or never returns can still take the game down. Only install addons
  you trust. Addon spawning (API 1.2, 0.12.1, Kyuhl's #102) works from an addon's own jobs only, up to 64 spawns alive per
  addon, and since 0.15.0 at most its share of what the game lets all mods have (49 of 98 vehicles, 60 of 120 peds; Addon Settings >
  Limits). A share is a most, not a promise: a few greedy addons together can still use everything up; what an addon spawned stays when it stops (Clear Area removes it). Vehicles work in game (0.15.0, Vodka), refused past the share too; the share of peds hasn't been tried there.
- The Workshop (0.13.5): an addon installed or updated from it starts at ViceHook's next plugin reload (Reload Plugins
  Now, or the reload key), like one copied in by hand; an addon that's running keeps its old file loaded until then
  (Windows won't let a loaded DLL be deleted, so the old one is renamed aside and goes at the next start). A release
  is listed only once the team has marked it checked and every file in it scanned clean, so new versions can take a
  little while to show. An addon made for the other Kerosene download (larp, or VIctory / darner) is listed with a
  warning, not hidden.
- HUD widgets (0.13.5, addon API 1.3): drawn with ViceHook's overlay, which can't turn, crop or recolour a picture (a
  glow can tint one), so a turning arrow is a shape, not a picture, and a font of pictures keeps its own colours. A
  clip's edge is soft (ViceHook's mask is a grid over the window, about 4 pixels a cell at 1080p) and a glow isn't
  clipped. Windows' fonts other than the menu's are measured closely, not exactly, by measure_text. On a ViceHook older
  than 0.11.0, lines, shapes, clipping and glows are left out (logged once).
- ScooterBros' vehicle pictures (0.14.2, #257): game build 1.0.2.1 only (the app is read from the game's memory). The
  card shows the game's picture of the model, as the Vehicle Spawner does, not your car's own paint and parts.
- Pictures from pixels (Vehicle Pictures, addons' texture_create): where ViceHook can't take a picture's pixels from
  memory (no createTextureFromPixels), each one is written as a PNG into
  Kerosene\cache\pictures (emptied at each start) and loaded from there: a picture that changes many times a
  second (a live minimap) costs a file write and a decode each time.
- Addon hotkeys and input (0.13.5, addon API 1.3): under larp, Vodka and SHADDER the game holds the mouse pointer in the
  middle of the window for looking around, so an addon reads its buttons and wheel but not where it points until their
  cursor lock (F6) lets it go; Kerosene draws no pointer of its own. Keeping the mouse from the game, and the mouse
  wheel, need the ViceHook in Kerosene's zips (0.12.0 or later). Keeping one key from the game (block_key, Keep From
  Game) needs Kerosene's per-key filter, which some layers don't allow; then ViceHook's own blockGameKey is used.
- Addon events (0.13.5, addon API 1.3): Kerosene watches the game for them, so they arrive at the next frame after the
  moment. Save started and done are only the free-roam autosave (not manual or mission saves): that's what ViceHook can
  see. Mission started and ended need game build 1.0.2.1 and ViceHook 0.14.1 or later, and ViceHook searches the game's
  scripts for them while an addon listens (a short hitch every few seconds). Events from Lua mods and other ViceHook
  plugins reach addons only with ViceHook 0.14.1 or later: on 0.14.0 any listening on ViceHook's event bus made the
  game stutter, so Kerosene doesn't. Events can't be cancelled or changed.
- Addon folders (0.15.0, addon API 1.4, #381): the first `get_game_dir` starts looking for the game's folder and answers
  `KEROSENE_NOT_FOUND` until it's found, a few seconds later: ask again. An `addon.json`'s steps are only written down
  (`Kerosene\workshop\pending-actions.json`): no Kerosene Setup does them yet.
- has_feature (0.15.0, addon API 1.4): a yes is ViceHook's word, and for many calls ViceHook only knows that it has them, not that this
  game version lets them work: the call can still fail. For sound, the game's pop-ups and what needs vicerpf (game lists, their pictures, textures) the answer
  is unknown, never yes. A radio station can be a yes on a PC where Windows' sound doesn't start: the station is then silent. The answer is no until the 1.4 calls it's about are in Kerosene: so far those for vehicles, map markers, the game's own messages, sound, radio stations, the world, the picture, bodies, clothes, game values, phone apps, weapons, screenshots, drawing and the three new events are.
- Plates from addons (0.15.0, addon API 1.4): a plate can only be set in the first second after a car is made, and only once. Then the game draws it
  and nothing can change it any more, so the plate of a car that's already there can't be changed, and it isn't put back when the addon
  stops. An OK only means the game took the text: the addon can read the plate a second or two later to be sure.
- Traffic that stops for a siren (0.15.0, addon API 1.4, `vehicle_siren_traffic`): cars stop for it, but they haven't been seen pulling over neatly to
  the side. It makes no sound and no light. Taking it off a car whose own siren is on would make
  traffic ignore that siren, so Kerosene waits until the car's own siren is off. That wait isn't checked in game yet.
- A car's handling from addons (0.15.0, addon API 1.4): at most 32 cars at once for all addons together (16 for one), siren traffic included, as ViceHook can hold
  the weight of no more. Kerosene's own Engine Power, Top Speed Boost, Grip above 100% and Surface Grip come on top. When the Handling Tuner and an addon change the same thing on a car, the last one wins. Changed gears together with
  Drivetrain & Sound haven't been tried. How the brakes are split front to back needs ViceHook 0.30.0 or later (the zips have 0.38.1).
- Map markers from addons (0.15.0, addon API 1.4): the game's own icons only, and it doesn't say when it has none of a name. Once a marker's icon
  is changed, its first one can't come back: the addon has to make a new marker. A size can be set, but it isn't known to change what you see.
  How many markers the game itself has room for isn't known; all addons together stop at 128.
  Loading a save may make the game drop them; then the addon has to make them again. That isn't checked in game yet.
- The game's own messages from addons (0.15.0, addon API 1.4, `game_show`): all six kinds show in game, and presses arrive; that they go when the addon stops isn't checked in game yet. A pop-up's page
  is dark only on a game version where Kerosene finds the game's page function; else it's white under white text, and ViceHook.log says so. An OK means the game took the message, not that it's on
  the screen: the pause menu, a cutscene, a loading screen or the HUD switched off can hide it. The game sometimes refuses a toast; a tip is the safe one. The game
  decides the size, color, font and spot. An objective is refused while the game shows its own.
  One addon can show 8 new messages of each kind at once and 4 more a second, and all addons together have 4 pop-ups. A prompt's button can also do its usual
  thing in the game, and the game was seen to press a pop-up's first button by itself. A prompt on another control than A, B, X or Y (`action`) is an experiment. A pop-up that the game itself drops can keep its place until its time is over or the addon hides it.
- Sounds from addons (0.15.0, addon API 1.4, `sound_play_at`): the game's volume settings don't change them, only Addon Sound Volume does. In the pause
  menu they play on, as loud as they were when it was opened: ViceHook can't change them then. They get
  louder and softer with the distance, but have no left or right. Checked in game at a place and on a car, not yet on a person or object.
- Radio stations from addons (0.15.0, addon API 1.4): a station starts with its first song each time you pick it, and songs added later only count
  once the addon adds the station anew. Songs longer than about 12 minutes are left out. Only Addon Sound Volume changes how loud they are, not the game's
  volume settings. Kerosene plays the songs itself, because ViceHook 0.31.0 stops them after a moment. Checked in game, also
  picking it on the radio wheel.
- Radio stations with VISE (KERO Radio and addons' stations, #614): VISE's own ViceHook.dll puts a station in the place of one of the game's own on the
  radio wheel, WKTT first, and can't take it off again. So one that's switched off stays on the wheel, silent, until the game is restarted;
  on again, it gets the same place. Each Insert reload takes one more place, and so does another name for a station. It has no picture of its own there:
  VISE only takes pictures that were loaded through it. Not checked in game yet.
- Seeing the whole world (0.15.0): the list of what's loaded is up to a quarter of a second old, and doesn't have the peds the game keeps ready for a mission.
  ViceHook only gives what has a script handle: some traffic and most of the world's own objects don't. So ESP, Aim Assist and the World page still look through the
  game's short lists of the people around you too. Objects and pickups are looked at every few seconds only.
  An addon's mark on a car or ped is a sign for other mods, not a lock.
- The picture from addons (0.15.0, addon API 1.4): one look at a time for everybody, and Kerosene's own rain and snow use that too, so an addon's look hides them.
  A mission's own look comes first. Which names a value can have isn't listed anywhere: API Test tries GTA V's and writes down the ones that work.
- Bodies and bones from addons (0.15.0, addon API 1.4, `ped_body_*`, `ped_bone_*`): not for children, and the shape of a body only for people whose body Kerosene knows, so
  not for animals. A part that the game's animation keeps setting back is left to the game after a few seconds. All mods together can change 64 bones. The first turned bone after the game starts can hold it up for about a tenth of a second.
- Clothes from addons (0.15.0, addon API 1.4, `ped_worn_*`): a piece shows after a few seconds, as the game loads it first. A child's clothes can only be read. A piece
  is made for one kind of body, and one that couldn't be put back afterwards can't be changed. An addon's clothes on Jason and Lucia should come off while the game's own wardrobe is open, but how that goes in a safehouse isn't known yet.
- Live game values for addons (0.15.0, addon API 1.4, `game_value_*`): 37 of the 41 can only be read. The game works some out again in every frame (engine revs, the
  gear), keeps some in your save (the season, the relationship, how many guns you can carry), couldn't get some back (the police's heat), and for
  the rest nobody knows yet what another number would do. The game takes a number for snow, but shows nothing of it (Vodka, 24 Dec 2026).
  Whether the game saves an addon's frozen weather isn't known yet.
- Phone apps from addons (0.15.0, addon API 1.4, `phone_app_*`): an app's name only shows while its tile has focus, as the game has no names there. A new tile shows the
  next time the phone is opened. An addon can't open the phone itself, and can't give its app an icon of its own: only the game's pictures.
- Weapons from addons (0.15.0, addon API 1.4, `weapon_*`, `wheel_item_*`): giving, lending, taking back and the spread work in game (24 Dec 2026). A gun never gets more ammo
  than the game's own most for it (100 for a pistol). Whether a number below what the ped has stays after the gun is put away isn't known. Only weapons that are out on the body are listed, and only their ammo can be read
  or set: one that's put away isn't seen. How a weapon shoots can only be changed for everyone who holds that sort of weapon, the police too. Given
  weapons and ammo stay when the addon stops. A lent weapon is saved with the game. Kerosene writes down which ones were lent
  (`lent_weapons.txt`) and takes them back after a restart; that isn't checked in game yet, and without Kerosene they stay. One that the player owns and has in their weapon locker can't be lent, and
  `weapon_give` can't take it out: the game doesn't give a second one (tried in game). A lent gun
  that the player also buys or picks up in the game itself still goes when the addon stops: Kerosene can't see that. A weapon that isn't the game's but another
  mod's goes through ViceHook, which has one wheel list for all plugins and Lua mods: when a Lua mod lends the same one, it goes for both when the addon stops.
- Screenshots from addons (0.15.0, addon API 1.4, `screenshot`): they work in game (24 Dec 2026). The menu and the widgets are only in one when `ViceHook.ini` has `in_frame=1`
  under `[overlay]`. The first one after the game starts can hold it up for about a third of a second. PNG only, 2 at a time for one addon and 6 for all.
- Gradients and parts of a picture (0.15.0, addon API 1.4, `draw_gradient`, `draw_image_part`): they work in game (24 Dec 2026). A part of a TIFF can't be drawn, as Kerosene can't read its size.
- The three new events for addons (0.15.0, addon API 1.4): not checked in game yet. The one for a ped the game dressed doesn't come for clothes that Kerosene or an addon puts on, nor for
  what the game does to that ped in the 3 seconds after. More than 64 in one frame are lost. What the number of a thing chosen inside a phone app means isn't known.
- Addon Details (0.15.0): it can't show what an addon does to the game without Kerosene, what Kerosene's own menu changes, or what an addon
  spawned before a plugin reload.
- No menu after a crash (0.15.0): ViceHook 0.32.0 and later leave a plugin out of the next start when its own code crashed the game, stopped its script, or
  failed three times. Kerosene counts as one. A message says so; `mods on Kerosene.asi` in ViceHook's console (the key left of 1) turns it back on.
- Titles in Pricedown (0.15.0), and the two Pricedown fonts of addons: ViceHook 0.32.0 or later reads the letters from your own game (older ones need vicerpf).
  Until they're there, when the game's files can't be read, and for letters Pricedown doesn't have (Chinese, Japanese, Korean), the text is in the menu's font.
  Read from the real game files; not yet checked in game.
- The crash after the loading screen (0.15.0, #385): the crash report fits the cause that was fixed, another overlay hooking the game's
  window again, but doesn't name that program, so it isn't certain. Fixed in a test program, not checked in game yet.
- Award clothes and hair colour (0.15.0): adding an award piece you don't own yet (#406) and a saved outfit's hair colour (#423) haven't been
  checked in game.
- One-button hotkeys on a controller (0.15.0, #283): not A, B, Menu, LT or RT, and not RB, Left or Right while the menu's
  combo or ViceMenu's uses them. The game never gets that button while it's a hotkey (with Pad Combo Window at 0 it does).
- Delete This Theme (0.15.0, #315): no undo, and nothing goes to the Recycle Bin. The theme's pictures
  can still be in use and then stay until the next start (listed in `kerosene-deleted.txt` in the folder); if `theme.ini` itself is in use,
  nothing is deleted and Kerosene says so.
- Always Clean (0.15.0, #401): only the vehicle you're in, or the last one you were in. Rust and scratches aren't dirt.
- Never Hungry (0.15.0, #328, build 1.0.2.1 only): Jason and Lucia only. It refreshes the game's own record of the last meal
  every 12 game hours and clears extra calories; weight the game had already added stays. It waits during a character switch
  or a fade.
- Always Shoeless (0.15.0, #374): off at every start, and not over a look from Wear Their Look. If you change clothes while it's
  on, Keep Changes in Save keeps the outfit without shoes; shoes from the Wardrobe or Put Clothes Back bring them back.
- Skip Cutscenes (0.15.0, #400): some cutscenes can't be skipped, and it stops pressing after 10 seconds. It works
  only while the game says a cutscene is playing, so people talking during a mission play on.
- Open Nearest Vault (0.15.0, #226, build 1.0.2.1 only): two kinds of vault door so far, within 10 m, one press at a time; the
  game may shut the door again.
- Weight Tier and Update Body Now (0.15.0, #311): game build 1.0.2.1 only. Update Body Now only works for the character you're playing, on foot and outside missions.
- Handling Tuner (0.15.0): road vehicles only, in the driver's seat. It's in percent of what the car had when you got in: parts you fit afterwards count
  from the next time it's switched off and on. Gears together with Drivetrain & Sound haven't been tried. Handling needs ViceHook 0.29.2 or later (the zips have 0.38.1).
- My License Plate (0.15.0): only on a vehicle that Kerosene spawns, as the game draws a plate within a second of making the vehicle and never again. Some have no plate, and a saved
  police car gets a police number, the one painted on it (seen on a Buffalo).
  The plate's logo covers characters 4 and 5.
- Take Screenshot (0.15.0, #305): only where ViceHook can see the game's frames; if it can't, ViceHook.log says why. In Photo Mode it takes a key, not a pad combo, and
  the message comes once you're back in the game.
- Surface Grip (0.15.0, #302, build 1.0.2.1 only): the road vehicle you drive only. Tyres and weather still count.
- Saved Vehicles, police cars (0.15.0, #412): one saved from the street comes back without its paint, and a paint can't be set
  on it. A black one can look right: without paint a car is black. Its police version is kept only when Kerosene knows it.
  The game seems to build that paint only when it makes the car (not proven in game).
- Engine Power and Top Speed Boost in a plane (0.15.0, #404, #353): off from the brake until you press the throttle. Letting go
  of the throttle alone keeps them on. Not for planes missing from vehicles.txt, or helicopters.
- Everyone Ignores You (0.15.0, #409): passers-by don't react to anything else either while it's on. A mission's characters can
  still react; those who fight you are stopped twice a second. Peds Flee From You wins over it.
- Hair colour on other models and in Wear Their Look (0.15.0, #407): only on the Wardrobe's own hairstyles, not on a model's own hair. The look is
  built again after each colour, about a second. `hair_colour_build=0` in `settings.ini` turns that off.
- Rims and Wheels (0.15.0, #395, #363): no Remove row. A car that already lost its wheels may not get them back from Back to
  Stock: spawn it again.
- Tires (0.15.5, #363): only whole sets. The tire, its tread, sidewall and sizes by themselves have no page, except a tread or sidewall the
  game lists for the vehicle. A change to the wheels repairs every tire, one that was shot too. Every Part in the Game leaves out tires for
  other kinds of vehicles and one drift tire that fits few rims; that they wouldn't show is read from the game's files, not tried on each vehicle.
- Saved Loadouts (0.15.0, #413): 0.13.0 to 0.14.5 cut a loadout with three or more customized guns. What was cut was never in
  the file: save it again. The loadout after it comes back, unless that older version saved the file again since.
- Noclip speed keys (0.15.0, #171): . and , (Settings > Hotkeys > Noclip Faster / Noclip Slower), and Num + and Num -. While you
  fly with the menu closed, other shortcuts on them wait. If you give . or , to another hotkey, that one has it.
- Body Shape and Lock Current Weight with an addon that sets the body itself (Heavy Weight): the addon wins. Body Shape says so
  and changes only the size; the lock switches itself off.
- Turn Everything Off (0.15.0, #410): pressed before your character is there, the remembered options still come back.
- Rows that need a newer ViceHook (0.15.0): `update.bat` doesn't replace an old ViceHook.dll while Kerosene itself is the newest;
  `install.bat` from the newest zip does. ViceHook Features going "ready" means ViceHook has the calls and doesn't say no, not
  that each one was tried.
- Export Diagnostic Log (0.15.0, #381): it names folders on your PC, your Windows user name among them, and adds a
  `vise.log` it finds beside the game even when that's from an older setup.
- Addon services and dependencies (0.13.5, addon API 1.3): an addon can only require other addons (and Kerosene), not a
  ViceHook plugin or Lua mod that isn't one. A dependency copied in while the game runs is found at the next reload or
  rescan, like any addon. The Workshop installs the newest listed version of a dependency, so an addon that asks for an
  older range (`< 2`) waits and says so. Calls through an interface (`get_interface`) go straight into the other addon,
  unguarded: a fault there counts against the caller. Plugins and Lua mods can call services (`kerosene.call`) only
  with ViceHook 0.14.1 or later, and get the answer at the next frame as an event, not in their call. A Lua mod can't add rows to
  Kerosene's menu or use the addon API's calls, and Kerosene's zips don't have ViceHook's `ViceLua.asi`, which runs Lua mods.
- Themes (0.13.5): `_image_tint` is read but not drawn yet (ViceHook can't tint a picture). A rounded corner needs
  ViceHook 0.11.0 or later (an older one draws it square); a picture cut to a rounded box, or to its box (cover, tile),
  has an edge about 4 pixels soft (ViceHook's mask is a grid). Sounds need ViceHook 0.14.0 or later; font files, fonts
  by name and animated GIFs need ViceHook 0.15.0 or later, and where ViceHook can't measure a
  font, Kerosene estimates its widths a little wide. Checked in game: the style engine, the controls and select styles,
  a folder theme importing Neon Glass with variables, rows as cards, the menu's place, live edits and every sound.
- Theme Studio (0.13.5): checked in game, with GIFs (a banner, switches) and fonts (a font file for the headings,
  weights and italic). Its export, particles, the backdrop, pictures on every other part and Workshop themes with fonts
  and sounds are checked in the simulator, kws and the website's tests, not yet in game. Pricedown is
  the title's only (no weights or italic). The Studio writes its theme's file again as you change it, so comments you
  add by hand there aren't kept (its keys are).
- Playing a single animation clip (1,424 scenario animations work).
- Aborting a mission or skipping a checkpoint directly (Force Mission Fail runs the game's own fail screen).
- Hiding the game's own HUD (Clean Recording Mode hides everything Kerosene draws).
- Wardrobe: since 0.9.2 pieces come off and go on in place (build 1.0.2.1; other builds still respawn the character,
  which can move you to the story character's safe house). A hairstyle, hair colour, tattoo, makeup or nails can't be
  taken off on screen (the game keeps them): the menu says so; put another on instead. Take Off Everything (0.9.2, EXP)
  works on the live character instead, through the game's MetaPed code (build 1.0.2.1 only): everything but the body comes off, and a
  model with no body under its clothes only loses its accessories. Nothing puts a borrowed model's clothes back yet
  (pick it again in Model Changer); Put Clothes Back dresses Jason or Lucia in their wardrobe outfit in place (since
  0.14.0, #83: in everything Take Off Everything took off, when it was used; a piece the game won't put back keeps that
  set for another press). A wardrobe piece put on over a story outfit's clothes still builds the look from the wardrobe,
  and those clothes give way to it. Wearing Now's Off rows wait while a look from Wear Their Look is on. Take Off
  Everything is one pass: a safe house, an interior or a respawn dresses the character again. Stay Undressed (0.9.2,
  EXP) checks twice a second and takes the clothes off again; it is session only and switches itself off when you dress.
  0.13.1: when the game keeps putting a lead's clothes back (it fills them from the outfit it keeps for them), Take Off
  Everything and Stay Undressed clear the outfit it holds and write what they wear as the outfit it keeps, so they stay
  off; a save made then has them undressed until Put Clothes Back. Checked in the simulator, not yet in game.
- Cash is EXP and for game build 1.0.2.1 only: Player > Cash & Bank > Add Cash / Set Cash change the wallet through the game's own
  inventory code (not a native), so they switch themselves off on any other build. The game's own cash display shows
  the new amount the next time it shows cash (a shop or a purchase); the wallet holds at most $20,000 (the game's own limit, above it the shops reject purchases), and Set
  Cash needs at least $1 in your wallet first (the game removes an empty cash item): Add Cash (0.10.1) works from $0, as
  it pays through the game's own transaction, and pays the character you control (an NPC without a wallet of its own
  can't take cash). BuckMe (0.12.0, #53): Add BuckMe and Set BuckMe pay into your story character's BuckMe account through the
  game's own transaction, as a deposit, so the money can be spent, withdrawn and moved to family savings. The account's own
  limit applies (it grows with the story; "That's all BuckMe holds for now" says when it's reached), and $999,999,999 at most.
  Set BuckMe only raises the balance: the game takes money out only through a spend or a transfer. Up to 0.11.1 Add BuckMe
  wrote the number: it showed, but the game refused bank transactions until a reload, and above the account's limit it
  didn't show at all; loading the save again puts such an account right. Paying in only works as Jason or Lucia (not as a
  model) and on game build 1.0.2.1; elsewhere the rows are N/A rather than writing the number. See `research\cash\NOTES.md`.
- larp only: larp itself can stop with "GPU device removed" after a while (its own GPU work fails). The fix is
  the NVIDIA driver setting 0x001abc0f (GIMZZY's play.cmd offers to set it; for plain larp the CNF announcement has the NVIDIA Profile Inspector steps). See `research\larp\NOTES.md`.
- BBC mods and Kerosene's larp zip start through the same file, `bin\xinput1_4.dll`, so only the one installed last
  loads (#247). `install.bat` asks before it replaces the file and keeps the old one in `Kerosene-backup`. The
  community's way to run both, described in #247, isn't part of Kerosene and hasn't been checked for it.
- Nerr (0.10.1): Kerosene runs there as under larp (it is larp's program, `runtime\bin\larp.exe`). Since 0.10.2 it has
  keys of its own (menu F5, clean recording F8, Ghost Observer Home), since Nerr keeps F1 to F4, F6, F7, F9 and F10; Nerr's larp
  showed no force on-foot key (checked 2026-12-10). If a later Nerr adds one on F5, move the menu in Settings >
  Hotkeys. Nerr's own "Load local DLL and ASI mods" setting must stay off:
  Kerosene starts through its loader (`runtime\bin\xinput1_4.dll`), and Nerr's could load it a second time. With
  Menyoo on, Menyoo keeps F7. Tested in game on Nerr 4.0 r5 (menu, noclip, wardrobe, model change, vehicle spawning).
- Nerr 7 (0.15.0): Kerosene goes in `runtime\kerosene`, with `trainer = kerosene` in `runtime\options.ini`, and needs no loader.
  Nerr writes Kerosene's keys at every Play: menu F11, Ghost Observer Page Up, Noclip End, First Person F12, Clean Recording
  Page Down, Spooner Mode Delete. A key you pick stays only if Nerr doesn't use it. Nerr's "Reset all settings" switches
  Kerosene off again: turn it on in Nerr's Mods page. Works in game (7.0).
- Coroq (0.15.5): it has no mods folder. `ViceHook.dll` in `%LOCALAPPDATA%\Coroq\kerosene`, listed under `scriptHooks` in Coroq's
  settings, is a script hook of its own since ViceHook 0.33.2 and loads Kerosene beside it. `install.bat` writes that line. If Coroq
  already starts a ViceHook.dll, Kerosene goes beside that one, as only one can run. "Play once without mods" leaves it out for one start. Coroq's
  "remove data" clears the settings: run install.bat again. Menu F7. Works in game (1.6.1).
- Suspect (0.15.5, read in 3.2.0's source, both engines played on 2026-12-29): both its engines load the `mods` folder of its data folder themselves, so there is no loader.
  `install.bat` finds that folder as Suspect does (`SUSPECT_HOME`, `home.txt`, `%LOCALAPPDATA%\Suspect`, or `VIctorySuspect` from before
  3.0.0). A `home.txt` naming a folder that is gone, or with letters the console can't pass on, stops it with a message. Suspect Native keeps F1 to F4,
  F7 and F9 to F12, Suspect Classic F3, F5 to F11, End (keyboard and mouse off), Ctrl+F12, [ and ].
- Leila (0.15.5, read in 2.4.1's source, played on 2026-12-29): it loads mods from `engines\mods` in its folder, the running engine's own `mods` and
  `%LOCALAPPDATA%\Leila\mods`, in that order, and a file name only once. Kerosene goes in the last one; a copy in an earlier one is updated
  where it is. With every mod switched off in Leila's launcher none loads. It keeps F1, F4 to F9, [ and ].
- SHADDER Native (0.15.5, the release of 2026-12-29, played the same day; its game runs in `engine\native\tequila.exe`): Kerosene goes in `engine\mods` and `engine\mods-optional`, as on
  SHADDER 12, with `shadder-native.ini` as its settings. It comes with Kerosene 0.15.0; `install.bat` replaces that. F1 is its own trainer.
- clancy-larp, Mandy, vcrr, Kestrel Next and ReVIve (0.15.5, read in their source on 2026-12-29, not played yet): each loads mods from the folder above its
  program, from beside it and from `%LOCALAPPDATA%` (`clancy`, `leonida`, `vcrr`, `kestrel-next`, `VictoryX`), a file name only once. Kerosene goes in the
  last one. A copy in one of the others wins; `install.bat` updates it when it knows the launcher's folder.
  clancy-larp's native version is built on darner and has darner's keys. Mandy's own trainer (F4) is off unless you switch it on.
- Any other launcher (0.15.5): `install.bat` from the larp zip takes a folder it's given when the program in it has both `xinput1_4.dll` and `xgameruntime`
  in it. That tells whether our loader can start there, not that every feature works: Kerosene has no keys of its own for it: the
  menu is on F7, or on F4 when its program's name starts with larp, and other hotkeys may clash. The message at the start names the menu key.
- PengVIn: it runs on Linux only and loads mods made for it, not Windows ones, so Kerosene's zips don't work there. Its community builds a
  Kerosene of its own, which isn't made or tested by us.
- DarlingLucia (0.15.0): Kerosene goes in its Mods folder (`Data\Mods` in the portable zip, `%LOCALAPPDATA%\DarlingLucia\Mods`
  when installed), and `allowNativeMods` must be on in its settings: install.bat switches it on. Menu F9. Works in game (2.5.1,
  portable).
- Portable DarlingLucia: ViceHook doesn't find its saves, so it makes no copies of them (0.15.0).
- Vodka Continued (0.15.5, checked against 1.1.3 and 1.1.4): its mods load as Vodka's do, `xinput1_4.dll` beside `vodka-continued.exe` and `mods`. Its
  native version, the default since 1.1.4, loads them too, and the menu works in it (2026-12-29); in 1.1.3 it loaded none. Its Quit Game in the pause menu brings VISE,
  whose loader has the same name as ViceHook's, so only one of the two can be there. Works in game (Windows, 2026-12-28).
- Tequila (0.15.5, 0.8.1): its normal and its native version work in game (Windows, 2026-12-28). Both its versions load `xinput1_4.dll` beside the main
  `tequila.exe` and the `mods` folder there. It keeps F1, F3, F5 to F12 and [ ]. In its native version (Play > Experimental: Native PC renderer)
  the menu's arrow keys also reached the game (#574, #576), as it counts the presses its window is told of; Kerosene keeps those too now.
  ViceHook doesn't know Tequila's saves, so it copies none.
- VIctory Bogdy (0.15.0): from its source, not played. Bogdy Menu and Kerosene shouldn't both
  be on: set Bogdy's menu to Off in its launcher.
  V3.2 Deluxe (read 2026-12-29) is built on darner and loads the same `mods` folder; Kerosene's Ghost Observer is on Pause there, as End takes its
  screenshot.
- SHADDER 12's No-RT mode reads `engine\nort\mods`, not `engine\mods`, so Kerosene most likely doesn't load in it (0.15.0).
- Controllers (0.10.2): Kerosene reads Xbox pads (through ViceHook's XInput), PlayStation pads (DualShock 4, DualSense,
  DualSense Edge) and Switch Pro pads (8BitDo in Switch mode too) for the menu itself, USB or Bluetooth. Other
  DirectInput pads (a generic USB pad, an 8BitDo in D-input mode) reach the menu only through a layer that reads them
  with `SDL3.dll` (larp and its forks). A pad hidden by HidHide reaches it only as the Xbox pad DS4Windows makes of it.
- bandaid (0.10.2) is supported from its README, not tried in game: the loader beside `target\release\bandaid.exe`
  assumes bandaid loads `xinput1_4.dll` from its own folder as larp and Vodka do, and ViceHook finds the game in it as
  in larp. If the menu doesn't open there, send `target\release\mods\ViceHook.log` (or say there's no
  `ViceHookLoader.log` in that mods folder: then bandaid didn't load the loader). A `cargo clean` deletes Kerosene.
- darner loads mods from `%LOCALAPPDATA%\darner\mods`, whatever DARNER FOLDER or `DARNER_HOME` is set (read in v2026.12.24.04).
  Before that it looks beside darner.exe and in the folder above it, and a file name is loaded once: an older Kerosene there
  wins. `install.bat` moves one out when you give it darner.exe's folder. Only v2026.12.08.01 needs `DARNER_MODS=1` in
  `darner-settings.txt` (issue #60); `install.bat` still writes it, and other versions ignore it. That version and older ones
  read the picked folder's own `mods`: update darner if you use one. `DARNER_NO_MODS=1` keeps every mod off.
- Keyboard with the menu open (0.10.2): only the menu's keys are kept from the game, through the layer's own keyboard
  imports (GetAsyncKeyState, GetKeyState, GetKeyboardState, GetRawInputData in its .exe, the DLLs beside it and the game
  image) and the game's GameInput keyboard reading. A layer that reads the keyboard some other way could still see the
  arrows and Enter while you work the menu; if none of its keyboard imports is found at all, the menu keeps the whole
  keyboard from the game, as before (Kerosene's log says which: `keyboard:` lines). `menu_keys_only=0` keeps it whole anyway.
- Native builds (0.15.5, #574): where the game is the launcher's own program (Tequila's native version, Anachronic), it is also shown every key press
  its window hears of, so the open menu's are kept from the window too (`menu_key_messages=0`: not). Not with VISE, which hears its keys from the same
  messages; there, the arrows can still reach the game. Nor with Alt held, nor in Noclip, Freecam and Spooner Mode with the menu closed: a tap of a
  key there can still reach the game.
- A key Windows reads as held (0.13.1, #260, #252): when Windows loses a key's release (Shift with a numpad key and
  NumLock on), every program reads it as held. The menu leaves such a key alone and says which one, but can't release
  it: the game still reads it as held (Shift stuck) until you press that key and let go.
- W and S in a vehicle (0.10.2): where the layer leaves them out, Kerosene adds full throttle or brake through the
  game's GameInput pad reading; it has no half throttle, and a layer that has no stand-in pad at all (the game reading
  the keyboard itself) gets nothing added. A layer that made W the left stick still also pushes the stick, so in an
  aircraft W pitches the nose as well as adding throttle (the layer's mapping, not Kerosene's).
- Controllers in the game (0.10.2): a pad the layer doesn't read is shown to it as an Xbox pad (XInput slot 1), so its
  in-game prompts are Xbox ones, and rumble and the light bar aren't passed on to the pad yet (the game's rumble is
  accepted and dropped). Since 0.11.0 a kind of pad the layer reads itself is never emulated: Kerosene reads that from
  the layer's program at start (`SDL3.dll` loaded: every kind; larp's PlayStation reader, "PlayStation pad connected",
  in LarpCity, larp-amd, MiniXS, Vodka, larp-dilih, darner and VIctory-NVIDIA's forks, or foxhound's, which Ocean
  Drive took in with foxhound 0.8.2: DualShock 4 and DualSense; darner's generic reader: Switch Pro; unless
  `LARP_DUALSENSE`, `DARNER_DUALSENSE`, `VICTORY_DUALSENSE`, `VICTORY_HID_PADS`, `DARNER_GENERIC_PADS` or
  `VICTORY_GENERIC_PADS` is `0` in the environment or, for darner's, in `darner-settings.txt`) and from play (the game getting a pad's presses from the layer, or a d-pad, A or B press with the menu
  open, which only a layer reading the pad itself can hand on). Otherwise it decides from what the layer's GameInput
  hands the game while you press buttons with the menu closed and the game in front: 3 separate presses over 2 seconds
  that never reach the game. Up to 0.10.2, 45 frames sufficed, so LarpCity holding its input back (prewarming, its F10
  menu) could get a DualSense it reads emulated too; it then read Kerosene's copy instead of its own and its mouse
  camera went to the right stick. A reader switched off somewhere else (darner's settings in a DARNER FOLDER picked
  in its F1 menu) isn't seen: `pad_emulation=2` emulates anyway, `pad_emulation=0` never. Ocean Drive's source and
  darner's couldn't be read here (both hosts out of reach); darner's program and its README were checked, and Ocean
  Drive, like VIctory, never holds the game's input back, so what the game gets decides rightly there. It needs the layer to read pads through XInput imports (VIctory, Ocean
  Drive, larp without `SDL3.dll`) and the game's GameInput to be found. Not tried in game yet: the Switch Pro pad under
  a layer with its own PlayStation reader (emulated while no pad the layer reads is connected).
- darner 2026.12.24 and newer (its native engine) no longer use the game's GameInput (0.15.0). With the menu open Kerosene keeps
  the d-pad, A and B from the game by filtering darner's own copy of a PlayStation pad's reports; Xbox pads go
  through ViceHook. A Switch Pro pad is only covered when it's connected after the game started. What else needs the GameInput filter doesn't work there with a PlayStation or Switch Pro pad: Freecam,
  Noclip and the Spooner can't keep the sticks and triggers from the game, and a hotkey combo's buttons also reach it. With a DualShock 4
  and a DualSense both on USB at once, neither is filtered. 0.15.5 (#548) filters the game's own pad objects on layers that replace its pad update, combos included: where
  ViceHook.log says "this layer hands the game its pads itself", what this says of the GameInput filter no longer holds. Checked without the game (`tests/pads`), not yet in game.
- `pad_input=0` (0.14.5, #341): the controller is the game's and the menu the keyboard's. No Xbox pad emulation then
  (a pad the layer doesn't read itself needs DS4Windows or Steam Input); Freecam, Noclip, the Spooner and a flying
  animal fly from the keyboard and mouse only, while the game gets the pad (the character can move with the stick);
  addons asking for the pad get the keyboard only. Read once at start, `settings.ini` only.
  `SDL3.dll` goes only where it's needed (0.11.1, #108): into a larp that has none and no PlayStation reader of its own,
  or for a pad connected that neither the layer nor Kerosene reads (an 8BitDo in D-input mode, a generic pad: looked
  for when `install.bat` or `update.bat` runs, so plug such a pad in before, or add `SDL3.dll` and an empty `SDL3.keep`
  by hand). Where larp reads PlayStation pads itself, `SDL3.dll` turns that reader off, and with it a DualSense's
  adaptive triggers, light bar and PS5 rumble; Kerosene's own copy is taken out there, a layer's own is never touched.
- MiniXS (0.10.2): Kerosene's menu is on F4 there (clean recording F2, Ghost Observer Home, First Person End): MiniXS
  keeps F1 and F10 (its menu), F3 (its panel), F5 (force on-foot), F6, F7, F8 and F12 (read in its source). Its mods
  folder is `%LOCALAPPDATA%\larp\mods`. Works in game (0.10.2).
- Vodka (0.10.1): Kerosene keeps off Vodka's F5 to F10, so the menu is on F4 there (Ghost Observer F2, clean recording
  F3, First Person F12). Vodka has no `bin` folder: the loader must be beside `vodka.exe`, and one copied into a `bin`
  folder there does nothing. Vodka's own first person (F7) and Kerosene's are the same view: use one of the two. Works
  in game under Vodka (2026-12-09; the port is woxa99's, pull request #20).
- vodka-rdna, larp-more-better and SHADDER (0.13.1): confirmed support. They most likely ran Kerosene before; now
  install.bat and update.bat know each by name and Settings > Hotkeys > Emulator says which one you're on. vodka-rdna
  is Vodka for AMD cards (the same files and keys; checked against 1.4.1). larp-more-better (checked against v0.6.3, v0.8.1 and v0.9.1)
  loads Kerosene from its own `mods` folder with no loader; it keeps larp's keys plus Shift+F9, Shift+F10 and
  Ctrl+F12, so First Person is End there. SHADDER (checked against v10.0) loads Kerosene from `engine\mods` with no
  loader; SHADDER 12's launcher sets that folder up at every Play, so install.bat also replaces its own Kerosene in
  `engine\mods-optional` and sets its Mod Menu to Kerosene (0.15.0). It keeps F5 to F11, Insert and [ ], so Noclip is End and Spooner Mode F1, and its worldsmith trainer shares the
  RB + d-pad left combo (Kerosene says so once). install.sh and update.sh on Linux don't name SHADDER
  yet: it is installed by hand as INSTALL-larp.txt says.
- larp-more-better 0.9 has `larp.exe` in its own folder, not in `bin` (0.15.5, #570). ViceHook's loader (`xinput1_4.dll`)
  must not be beside it: larp-more-better loads that file before it checks its own hooks in the game, ViceHook hooks one
  of the same functions (PLAYER_PED_ID), and the game would stop with "misdirected extra detour" and 0x80004005 (#594; read
  in 0.9.1's `larp_runtime.dll`). From `mods` ViceHook starts after that check. The installers take that loader out. Not confirmed yet by the person who reported it.
- larp-more-better 0.9 writes "mod failed to load mod_name=Kerosene ... error=126" at every start. It's harmless: it tries Kerosene before
  ViceHook is there, and ViceHook loads it right after.
- Kerosene 0.15.0 or older copied by hand into larp-more-better 0.9: that copy's own `update.bat` says "Couldn't find Kerosene on this PC", as
  its installer doesn't know 0.9. Run `install.bat` from the newest zip once; from 0.15.5 on, `update.bat` works there.
- Model Changer: the story needs the real Jason or Lucia (issue #41). This build can't change their model in place
  (SET_PLAYER_MODEL only queues a request nothing applies in free roam), so a model is a new ped your control moves
  into, and the real character is kept hidden until Restore Original Character. Everything of the story that looks for
  them fails while you're a model or an NPC you play as: the character swap, holding hands, talking and the other
  interactions with your partner (also once they've got in and out of a car), talking to people, starting missions, and
  barbershops and clothing shops (they show the hidden character beside you, and nothing changes on you). Opening
  Contacts on the phone crashes the game. **Phone Guard** (Model Changer, on by default) asks the game four times a second
  whether the ped you control has the phone out (IS_PED_RUNNING_MOBILE_PHONE_TASK) and, when it comes up, puts you back
  in your story character at once, by Restore Original Character's own path, with a notification saying why: once per
  opening (a restore the game refuses isn't tried again until the phone has been put away). Switched off, Contacts
  can crash the game again. Checked in the simulator, not yet in game: whether the restore always comes before a quick
  tap on Contacts, and that changing ped with the phone out is clean (the phone native's second argument has no name in
  the NativeDB; Kerosene passes false). The first time in a session you become someone, a notification lists what
  doesn't work. What to do: Restore Original Character before a mission, a shop, your partner or the phone (it can be on
  a key: Model Changer > Restore Character Key, or Settings > Hotkeys; none until you pick one). To change how Jason or
  Lucia look, stay them and use the Wardrobe (Clothing, Hair & Body, Character Looks, Outfits, Body Shape): it changes the real character
  in place, so the story keeps working.
- Restore Original Character (0.11.0): it works after a restart, a reloaded save or a hot reload (state.ini keeps who
  you left across game runs), from a model, an NPC or a worn look. From a model: the hidden story ped of this run, else
  Jason or Lucia from the game's persistent record (revived, spawned, or despawned and spawned again), else the lead the
  game put in the model's body rebuilt from that record, else the other lead with a notice. Not checked in game: a save
  made while you're a model (Become Them) and loaded after a restart; whether the record then always builds the lead in
  their own body (the log says "still not theirs" if not). From a worn look (checked in game, 2026-12-11, under Vodka):
  what they wore before the look is put back piece by piece (see Wear Their Look below), which builds them afresh from
  their record for a moment: a hidden stand-in holds the camera, with no fade. A switch the game refuses (a phone, a
  scene, a mission start) is said and tried again on the next press. Restore never moves control off a ped it can't
  tell isn't yours.
- Restore Character (Failsafe) (0.12.0, Model Changer and Wardrobe; #149, discussion #140, #101): checked in the
  simulator, not yet in game. A restore point is only taken from a whole look: a head, and a body layer (basetops /
  basebottoms, bodyuppers / bodylowers, fullbody) or, on a body whose layers the game doesn't list, at least four other
  body parts (the first point) or half as many as the lead's point has. A lead who has never been seen whole since
  0.12.0 has no point (their Original Outfit is used when it's whole); Restore then repairs only the head and body, with
  their own model's look 0 (its hair and clothes). The head and body go back by their keys only when the game's record
  of them held a key at capture (else look 0). Restore builds the lead once from the game's story record: a save that
  baked a broken look in builds it again, which is why the repair follows the build and why you're told to save
  afterwards; until you save, every load brings the damaged look back. Restore Lucia while you're Jason (or the other
  way) uses the game's character swap, which the story refuses at times (said). Body Shape values aren't part of the
  point (Body Shape keeps its own). Restore Both Characters ends on the lead you started on.
  0.13.1: a restored look is written into the outfits the game keeps for the save, so the next save keeps it, and
  **Repair Automatically** restores a lead with no head or body by itself (8 s, outside missions, twice in 10 minutes at
  most). The game's autosaves wait while you're another model or a lead is broken; a save you make yourself in the
  pause menu isn't held, so one made as another model can still load wrong (the repair then fixes it after the load).
  Holding saves needs ViceHook 0.9.1 or newer. A costume suit counts as a body; a lead whose head is gone under a
  suit is still repaired.
- Wear Their Look (0.11.0, Model Changer's default Mode): you stay Jason or Lucia in another character's look, so the
  story works; checked in game (2026-12-11, under Vodka), Match Body's switch included. The game dresses its leads again itself (cutscenes, safe houses, respawns,
  loads, shops): the look comes back within a few seconds (Keep It On), so you can see your own look for a moment, and a
  mission that keeps its outfit on you pauses it after five tries in a minute (Wear Again). 0.14.0: after the prison chapter the game
  redresses the lead from their saved outfits a moment after every look, so the look is written as those outfits (it
  takes 2 to 4 seconds the first time a look is used in a session); not during a mission, where it can still flicker
  back until the mission ends. Revert writes their own face and body back the same way. A clothing shop or a
  barbershop changes the real character, and the look goes back on top. The look is built for its own model's
  skeleton, so **Match Body** (on by default) switches you to Lucia for a woman's look and to Jason for a man's, through
  the game's character-swap core (`_CHANGE_PLAYER_TO_PED` into the other lead, as VISE's protagonist switcher does;
  not yet checked in game from Kerosene). It only switches on foot, out of a loading screen; otherwise nothing is worn
  and the notice says why (Match Body off wears it as you are, stretched). The unnamed native scripthook-vi calls
  `_IS_OTHER_PROTAGONIST_AVAILABLE` said no in game with Jason unlocked in free roam, so it's only logged, and the game's
  ready check (`_IS_PROTAGONIST_PED_READY_FOR_SWITCH`) is waited on for 2 s and then the swap goes ahead, as in VISE. A
  lead the game has parked out of the world is spawned from their persistent character for the swap (as Story
  Characters > Spawn does), with a notice: in a part of the story that belongs to the other lead (a chapter you play as
  one of them, or before the other is unlocked), swap back before a mission or saving, since a save made as the
  "wrong" lead there is untested. It's a body swap where you stand (the other lead is put on your spot and heading, the one you left a
  step aside; a lead parked far away is fetched), with no switch scene or fade. Mid-mission, switching can upset a mission that
  expects one lead: switch in free roam. 0.12.0: the swap Match Body makes is remembered (`state.ini`, across game runs),
  and Revert to Yourself or Restore Original Character swaps you back; it's forgotten once you're that lead again some
  other way, so the story's own switches are never undone. A save keeps whoever you play when you save. Player > Jason &
  Lucia > Swap Character swaps by hand (the same swap, so the same limits: on foot, outside a vehicle, when the story
  lets you). A save made after a Match Body swap in 0.11.1 or earlier has nothing remembered: use Swap Character.
  0.13.1 (#177, #187): Become Jason / Become Lucia and a lead's own model in Choose a Model are this swap too (before,
  they made a copy of the lead's model that the game still took for the other lead), with the same limits. The low FPS
  reported in #177 wasn't reproduced; `perf_log=1` in settings.ini times each part of Kerosene in ViceHook.log.
  Bodies come from DurtyFree's 1.0.2.1 ped data; a model not in it goes by its
  name (`_f_` / `_m_`), else it isn't switched for. A child's, an XXL or a bodybuilder's look still doesn't fit either
  lead's size, and Jason and Lucia are a bit taller (1.027) or shorter (0.942) than most models (1.0).
  Your voice, walk and moves stay yours. Since 0.13.1 the Wardrobe's pieces go on over a worn look and stay with it (below); a
  saved outfit or a Character Look takes the look off first (an outfit with Clothes Only on, 0.15.0, goes on over it). Animals and models with no look of their
  own can't be worn: they're become, with the old limits. The look is watched by its head, body and hair pieces only. 0.13.1: by what they are (their item hashes), not where the game keeps
  them, and only with the look's own head on; when the game takes a look off, ViceHook.log names what went and what took its place.
  The game's own accessory menu (the bandana) works on the real character's clothes: if the game redresses them for it,
  the worn look goes back on and the change shows after Revert to Yourself.
  **The way back** (Restore Original Character, Revert to Yourself): the game keeps an outfit of its own for each lead,
  and one it put together while they wore a look holds the look (a save made in it keeps it too), so taking the look off
  once isn't enough. Kerosene takes what they wear the moment their first look goes on (`wear_look.ini`, `<lead>_before`,
  every piece with its key), reads the look's own pieces once off a hidden ped of its model, clears the outfit the game
  holds for them (kept for Restore Story Outfit), builds them afresh from their story record, dresses them from their
  wardrobe and then puts back exactly the pieces they wore before: extra ones off by item, missing ones on by their key,
  a fresh build again when the head or body differs, watched for 6 s. 0.13.1: a piece that went back on and was replaced by
  the game is put back again, and when pieces were put on or taken off one by one the character is built again as a
  whole (what the body hides under clothes is decided only then), checked in game. A guard then takes a piece of the look off within
  a couple of seconds if the game puts it back (pieces they wore before, their wardrobe's and their body's are never
  touched). Since 0.11.1 it costs one read a second (nothing more while their outfit doesn't change), never fights
  tattoos, make-up or skin detail, leaves alone for good a piece the game puts straight back after three fixes
  (`<lead>_settled`; a head or body only when no fix held at all; cleared by your own Restore, Revert or the next look),
  and pauses with a notice after 4 fixes in five minutes, kept until your own Restore. Only the head and body need a
  fresh build: nails, eyes, teeth, lashes and colouring go back on piece by piece, and one with no key (a nail job put on
  with Kerosene isn't in the story record) is left as the build made it, logged. After a look of the lead's own model
  (Jason in one of Jason's looks) the guard steps aside: its pieces are their own (0.11.1, #124). A piece with no key of its own on this body (some of a story model's
  own) can't be put back by itself (logged). Looks worn before this build have no "before": the first Restore builds the
  lead afresh from their record and wardrobe instead. Every step and piece is in ViceHook.log (`way back:`).
  0.13.1: the Wardrobe changes a look while it's on: accessories and hair on over it, its accessories off, and clothes
  (tops, hoodies, trousers, shoes), after which the game builds the look again as a whole so the body is hidden under
  what's worn now (not yet checked in game; if the build can't hold a change the look goes back as it was, with a
  notification, accessories and hair kept). The
  changes go back on each time the look does, a few seconds after it, so after a load or a safe house the look can show
  without them for a moment. A piece made for another body can clip on the look. Another look, or Put Clothes Back,
  starts the look clean. While a save is written with a look on, the outfit the game holds for the lead is left out
  of it, so a save loaded without Kerosene has them as themselves.
- Fighting as another ped (0.11.0): the ped you become gets your brawling style, attributes, the player's health
  settings, side, interaction personality, health and carried weapons, and loses four flags that block a player
  fighting (Fight Like Your Character). Not yet checked in game: whether that's everything the game needs for melee,
  lock-on and grapples on every model. If a model still can't do something, Model Changer > While You're a Model > Check
  logs what differs from your story character (`as player check` in ViceHook.log), and Copy Flags (EXP) copies the rest.
  The story itself (missions, the character swap, shops, your partner) still needs the real Jason or Lucia (#41). An
  animal keeps its own moves (Animal Controls) and carries no weapons.
- Play as Nearest NPC (0.10.1) works through the Model Changer's control switch, so it shares its limits: it doesn't
  check for a mission or a cutscene (the guesses for those in the pull request were left out). It only takes the
  street's own people (population types 1-5) and peds you spawned: taking the prison prologue's inmates (type 8)
  crashed the game, so in a story scene it finds nobody to take, and Copy Nearest NPC becomes a copy of them instead. It won't take story characters, your bodyguards, animals or anyone in a vehicle,
  and won't start while you're in a vehicle. Saved NPCs save what a ped wears through the Wardrobe; for a model with
  looks (the prison's m_int_prolo_f_00 has 72) the first save learns the model's loaded looks on a hidden ped (a few
  seconds, once, kept in look_items.ini) and picks the look holding the ped's clothes, or the closest one; a ped
  dressed in pieces from several looks comes back in that closest look.
- Undo of what addons change (0.15.0): spawned cars and people, plates, money and teleports stay. ViceHook resets a whole car, so another
  plugin's own handling on that car goes too. If the game changes a car's wheels while an addon holds its grip, Kerosene puts the
  car's own grip back on all wheels when the addon stops; still to check in game. Removing an addon's radio station while you listen to it can leave the radio silent: pick another one.
  Adding a radio station, or tuning the radio to one, stops the game for 1 to 1.5 seconds each time (measured with ViceHook
  0.29.2). The time goes in ViceHook's search of the game's stations, which asks Windows about the memory before each read.
  ViceHook 0.31.0 made those reads fast (the zips have 0.38.1): the freeze is gone there (timed in game, Vodka).
  Removing a station isn't slow. ViceHook.log names any change that takes over 50 ms: "undo: setting a radio station held the
  game up for 1466 ms".
- World: Clear Area clears with Kerosene's own deletion and works; its **Spare Story Missions** check (by the game's
  population type) and the game's own `CLEAR_AREA` flags aren't confirmed in game yet. Traffic Density None works in
  game (0.15.0, Vodka); its other values, Pedestrian Density, Peds Flee, No Random Police and Gravity are EXP (never checked in game). Density changes how many *new* cars and
  people appear; Clear Area removes what's already there. None (0.11.1, #111) also switches the game's random trains and
  boats off and removes the traffic or people that still appear within 100 m every second, so you can
  still see cars farther off.
- Teleports onto water (rivers, canals, the sea) ask the game for the water height (GET_WATER_HEIGHT_NO_WAVES), not
  checked in game yet. Without an answer you land on the river bed (and swim up), or at sea level where the ground is
  below it. A building's place lands on the street beside it (0.14.0, #84) where the game's ped navigation gives a
  spot within 40 m and at least 3 m lower (GET_SAFE_COORD_FOR_PED, GTA V's flags), asked at the nearest road's height for
  a tower; with none, on that road (a vehicle always takes the road). With no road within 60 m and no spot, the roof
  as before. Inside an interior needs a fixed spot (Fix Last Location);
  7 walk-in hotels land at their door.
- Reveal Map (World, 0.10.1) can't be undone: the cleared fog is kept in your save, and the game can only fog the whole
  map again (places you explored yourself too), so the row asks for a second press. See `research\map\NOTES.md`.
- Relationship (Player, 0.10.1) can only be set on game build 1.0.2.1 (it widens the range the story allows in the
  game's memory for the call); elsewhere the page shows the value. Criminal Profile's Irredeemable is the game's
  "permanent" state; Kerosene takes it away again, and it was tested on a throwaway save, so try it on one first.
- Training Levels (Player > Jason & Lucia, 0.12.0) works on game build 1.0.2.1 only: it finds the Fitness app's record
  in the story's memory, a second or two after a Training page opens (elsewhere the page says the data isn't ready, and
  a saved lock can still be switched off). The visible body follows a strength or weight change with
  Update Body Now (the character you play, on foot, outside missions) or a save and reload. A level
  set here skips the game's own workout, so Kerosene gives the +10 max health or stamina that workout would; Lucia's
  special fifth strength level gives none. Up to 0.15.5 the health or stamina under that maximum stayed behind: a locked level the
  game took and the lock put back left it 10 lower each time (#617). Fixed in 0.15.6, but a save that already lost some isn't
  repaired by itself. Locks belong to Jason and Lucia, not to a save: a locked level is put back
  in any save you load until you switch the lock off (or use Turn Everything Off).
- Lock Cash keeps your story character's wallet, not an NPC's you play as. Lock BuckMe only tops the balance back up, paying
  in what was spent through the game's transaction (0.12.0), up to the account's limit, and only while you're Jason or Lucia. 6 stars needs Never Wanted off. Clear Wanted Level (0.12.1, #85) holds the stars at
  0 for a second in a chase so the police drop the crime, twice at most; if they come back anyway it says so (Never Wanted
  ends it). Its heat clear is the Heat page's, game build 1.0.2.1 only. Checked in game on 0.15.0 (Vodka).
- Full screen: ViceHook draws the menu in its own see-through window over the game. Up to 0.9.2 it picked the game's
  window once at start, and the menu could stay hidden in larp's full screen; the ViceHook shipped with 0.10.0 covers
  whichever game window is in front, on any monitor and scaling (checked in full screen on LarpCity 1.2.5 rc1 at
  2560x1440 and larp-amd at 1920x1200). A truly exclusive full screen would still hide it; larp's full screen is a borderless window. Kerosene
  reads the pad directly as well (0.9.2), and ViceHook.log's `overlay:` lines explain a hidden menu.
- Weather (0.9.2): set the game's own persistent way (read from its code) and checked in game. Mission weathers
  are made for one mission's scene and can look odd elsewhere. Snow (EXP): GTA VI draws no falling snow of its own,
  so Snow is its hail effect on a rainy sky plus its snow level (snow on cars, specks on grass); the roads don't
  turn white (see Snow on the ground, below). The snow level is one value in the game's memory, written only on 1.0.2.1 after a check. On Vodka no snow showed at all (24 Dec 2026). Falling rain
  doesn't draw under the PC layer we test on (larp):
  the game's own Heavy Rain and Thunderstorm weathers darken the sky and bring wind, thunder and rain sound, but no
  drops, with or without Kerosene. Kerosene sets everything the game uses for rain (the weather and its rain module);
  the drops are the GPU particle pass, which is the layer's to fix. Rain (EXP) uses the script timecycle slot, so a
  mission that sets its own timecycle look takes turns with it.
- Snow on the ground: not in the release. The game has a renderer for snow lying on roads, roofs and trees, unused
  in this build; Kerosene can switch it on (its xmas coverage, winter's full cover, the temperature skipped, a white
  coverage texture), and in game every value is set as meant, but nothing lies on the ground (Vodka and darner, 15 Dec
  2026). Until that's solved it's only in lab builds (`build.bat lab`); research/weather/SNOW-NOTES.md has what's
  known.
- Bodyguards: police outfits can't be bodyguards. In this game a police model won't fight police and goes after you
  when the police come for you, whatever Kerosene sets (its group, law flags, combat profile), so the SWAT types are gone
  and a cop can't be recruited (0.9.1). See `research\bodyguards\POLICE.md`.
- Bodyguards' When You Go Inside and Climb & Vault (0.14.0, EXP) are built on natives not yet checked in game: the
  interior natives behind "you're inside", and the climb, vault and shape-test natives. A wrong or missing answer
  outdoors leaves the squad following you. Going inside by teleport gives no door, so the squad stays where it was.
  Climbing is a fallback for a stuck guard only: it tries for a few seconds, then gives up and follows again.
- Bodyguards' Pursue Hostiles and Pursue Gang Peds (0.14.0, experimental): on 1.0.2.1 the game often says a guard that
  is firing isn't in combat, so a chase that reached its target can end "no combat" after 6 s; the target losing health
  counts as combat too, but not every fight shows. They need Visuals > Ped ESP on (with its Gangs category for gang
  members), and see only what it sees (64 peds, its filters). All Gang starts fights with peaceful gang members and can
  raise your wanted level.
- An APC's turret added by Next / Previous Preset doesn't respond ([#263](https://github.com/ACDevkit/Kerosene/issues/263),
  still open): the look changes, but a turret a preset adds to an existing APC stays still.
  Auto Repair no longer turns a turret back to the front (0.14.1, #256).
- Auto Repair with Indestructible on (0.14.5, [#384](https://github.com/ACDevkit/Kerosene/issues/384)): the car's
  health stays full, and 1.0.2.1 has no native found yet that reads dents or dirt, so Auto Repair repairs it after a
  hit it sees by the speed lost (about 3 g or more, from 11 km/h), once the car is still, and keeps it clean every 2 s.
  Bullet holes, or a scrape that barely slows the car, wait for the next hit or Instant Repair; the repair resets the
  car once, as Instant Repair does (an APC's turret turns back to the front).
- No Trackers (0.9.2, checked in game): a tracker is a part from the car's factory preset. Kerosene takes it off with
  the game's own remove-part native. If a build ignores that call from a plugin, a plain spawn is put on a tracker-free preset (its paint and trim can differ from what the game picked), but a police
  version keeps its police preset and so its tracker (you're told), and so do the 16 models whose every preset has one
  (Astron, Cavalcade, Dubsta, Hermes, Spritz, Gresley XT, Ripley, Riot, the military ones, Ambulance, Fire Truck, Dibnah).
- Spawn by Hash (Spawner, 0.12.0): models (vehicles, peds, objects) are 16-digit keys and items (clothing, parts,
  weapons, presets) 8-digit hashes; an 8-digit "model hash" from a GTA V tool doesn't exist in GTA VI (type the model's
  name instead). Objects are new in 0.12.0 (the game's object create, as Kyuhl's Spooner #106 and ViceHook do it): a key the game
  accepts but can't place says it didn't load. A clothing piece goes on only a body it
  has a version for (the game decides); a preset applies only to its own model's kits; a part made for another model may
  not show. Only what this page spawned is deleted by its Delete rows. The text box takes 40 characters. A key the game
  doesn't know at once is loaded and asked again (a second or two, "Asking the game"). Names from older GTA VI name
  lists that 1.0.2.1 doesn't have (such as a_c_alligator_01: the game's own are crr_alligator_american_m_00 and the rest
  of the cr*_ names) say the game has no such model; 0.12.0 took the six a_c_* animals out of the ped list.
- Spooner (0.12.0, Kyuhl's #106): `objects.txt` is not every object in the game. GTA VI's lists of model names are
  obfuscated, so it holds about 4,800 names read from the running game while flying and teleporting across the map;
  Spawn by Model Name takes any other name or 64-bit key. The mouse wheel reaches Kerosene only through a forwarder in
  front of the game window's procedure (it's put in when Spooner Mode starts and taken out when Kerosene unloads);
  under larp and Vodka the first click after Alt+Tab goes to the layer, which takes the mouse back, and isn't a Spooner
  click. On Vodka the cursor's steps turn the camera (0.15.0), so Windows' pointer speed and acceleration count too. Until Kerosene has learned the game's rotation units, the Spooner guesses them from the numbers it reads. A thing
  attached Solid is moved with the vehicle every frame, so at high speed it can trail by a frame; the game's own attach
  (Solid off) is smooth but other vehicles pass through it. The object browser's search needs the keyboard (on a pad,
  browse by category); its letters type in the search, so WASD don't fly while it's open (the sticks do). The pad's
  buttons in Spooner Mode are fixed (the keys can be changed). Keeping the pad from the game in the camera modes goes
  through Kerosene's filter on the game's own pad reading (GameInput): where that can't be put in (settings.ini
  pad_game_filter=0, or a layer whose reading Kerosene doesn't reach) the left stick still reaches the game and the
  right stick turns the game's camera, which the freecam and Spooner Mode follow.
- Sandbox (0.12.0, Gamen0ut's #174): toys that spawn things (Car / Ped Rain, Vehicle Gun) keep only as many as
  their settings say and delete the oldest; the game's vehicle budget still caps how many can exist. Black Hole
  deletes only what isn't a story mission's (those pile up at the core). After a hot reload what the Sandbox made is
  deleted; after a game restart or crash it's left to the game (its handles mean nothing in another run). The toys
  that act on the world by themselves start off each session (Remember Options doesn't keep them).
- Super Punch (0.14.0, codeApe-7's #227) is off while you're in a car (a crash marks you and the car you hit as the
  damage's source, the same as a punch); on a bike a kick counts. A vehicle counts only when the game says you damaged
  it. A story mission's or a scene's ped isn't knocked down by a task: it's pushed off its feet first, so its throw can
  start a moment later than a street ped's. Since 0.14.2 (#355) a throw needs a real melee hit: a punch within half a
  second of a shot doesn't throw, nor does a punch on someone you'd already hurt who is down or getting up, unless that
  punch is a new hit.
- Vehicle Spawner > Placement > On the Road is EXP: the game's road nodes (GET_CLOSEST_VEHICLE_NODE_WITH_HEADING) aren't
  checked in game yet; Beside You is the default. `lab vplace` shows what a spawn would do.
- larp only: larp has its own first-person view (F7, and its F10 menu). While it's on, Kerosene's First Person can't
  turn it off: use one of the two.
- Ped relationship groups (who likes or hates you) and wanted-level tuning: not in the menu yet. Their natives
  aren't verified in GTA VI and the game's own scripts don't call them. See `research\relationships\NOTES.md`.
- Translations (0.11.0): French, German, Latin American Spanish, Brazilian Portuguese, Russian and Turkish are new,
  loaded and checked in the simulator but not yet read in game; a label much longer than the English can be cut with
  "..." on a narrow menu. One English text is one key, so a word used for two things ("Heavy", a weapon class and a
  rain strength; "Down", a key and a downed bodyguard) gets one translation that fits one of them better. The game's
  Russian has no vehicle names, so Russian shows them in English, as the game does.
- Translations (0.14.2): every language has every menu text. What the contributors hadn't translated was translated by
  Claude (AI) and is marked so in each file: corrections welcome (docs/TRANSLATING.md). Polish (#141) hasn't been read
  in game yet. A text added since shows in English until it's translated: in 0.15.5 that's about 200 in Chinese, Korean and Turkish and about 1,250 in the others.
- Search All (0.13.0) searches every row and page of the menu, and vehicles, peds, weapons, places and animations by
  name. A page behind a link that sets something up first (a vehicle category, a wardrobe category, a saved outfit or
  vehicle) isn't opened to search it: its link is found, and the things in it are found through their own kind (a
  vehicle by name) or not at all (clothing pieces: Wardrobe > Search has them, Spawn by Hash for any piece). Several
  words must all match; a word inside a description counts from three letters. The menu is indexed when you arrive on
  Search All, at most every 30 s (about 10 ms in the simulator), so a row that appeared since is found the next time.
  A controller can use Search All's results but can't type: the text comes from the keyboard.
- Favorites (0.13.0) holds 50 options and pages, and 200 things of each kind (vehicles, weapons...). A favorite on a page behind such a link (a vehicle in Super) can't work on the Favorites
  page itself: Enter there goes to it, as you would, and uses it. A row whose name changes with its value (a slot named
  after what's saved in it) is kept by its name when you added it: once the name changes it's listed as not found.
  Reset Kerosene's Reset Settings to Defaults takes Favorites and the last searches with the other settings (the old
  settings.ini is in the backup), as it does Key Bindings.
- Text boxes (0.13.0): while you type, keys reach nothing but the box, including other mods that read the game window's
  key messages or raw input (MFG Unlocker). ViceHook's own keys still work (` its console, Insert Reload Plugins unless
  you moved it), and a program with a system-wide keyboard hook (outside the game) still sees keys. Characters come from
  your keyboard layout through ViceHook's keyToText; dead keys (^ then e) don't combine, and an input method (Chinese,
  Japanese) can't type into the box. 40 characters at most.
- Wear Their Clothes (0.13.1, EXP, NPC Inspector > Clothing): each piece is built for your body by the game's key builder,
  so a piece made for the other gender, or one the game has no version of for you, is left off and counted in the message
  (ViceHook.log names it). The ped's own head, skin and make-up are never copied. The pieces are live pieces, like Extra
  Pieces: Put Clothes Back returns your own clothes, and the game dressing you again (a safe house) drops them unless a
  look from Wear Their Look holds them (then they are kept with the look). Not yet checked in game.
- Wearing Now (0.13.1): pieces the game builds into the body show as Not removable and can't be taken off; the head, eyes,
  teeth, skin and body layers are counted, never listed.
- Fix Game Weather's lag (0.13.1, #255): fixed in code, not yet seen in game. If it still lags, ViceHook.log has
  "weather fix: a pass took X ms" for any pass over 3 ms.
- Fix Game Weather (0.13.0, EXP): 1.0.2.1 only (later builds have Rockstar's own fix; it says so and stays off), and
  only in free roam: a mission's weather stays the mission's. It moves the season forward with the story, never back
  (pick a season to go back), through five story points: the story's later parts may have more. A weather a script
  forced in free roam is let go after 3 minutes even if the script meant it to stay (a free-roam story scene with its
  own weather); Let Go of Stuck Weather off keeps every such weather. Some of the launch build's smaller weather bugs
  aren't fixed (a weather at the turn of a season's first day can be the wrong one; CLEAR_WEATHER_TYPE_PERSIST during a
  timed change; _RESET_WEATHER_OVERRIDES does nothing): those need hooks in the game's code. A season you pick is
  saved with your game. If your layer has a weather fix of its own turned on (larpcity's, Vodka's Dynamic Weather Fix),
  use one or the other. Not yet checked in game: research/weather/weatherfix_lab.run.txt logs what it sees.
  0.13.1: the autosaves wait while you're a model only with Hold Saves While a Model on (the default); off, a save
  made as a model loads you in it, and Repair Automatically puts a broken lead right after the load.
  0.13.1 (#238): a mask, glasses or hat from the weapon wheel, or clothes from the game's wardrobe, are found by
  comparing what the game dressed the lead in with its last dressing, and kept with the look. Not during a mission, nor
  when the game puts on more than six pieces at once (a whole outfit); hair from a barber isn't carried over (the
  look's hair is how it's known). Checked in game with a mask from the wheel.

- Spawning in some parts of the story (0.13.1): the game's create calls take a task type of the script they're called
  from. When the script ViceHook runs Kerosene in has none (seen in chapter 3: every vehicle and animal failed), a script
  program it imports is lent for the one call (Settings > Advanced > Diagnostics > Spawning says yes / lent / NO). Checked
  in game by forcing it (`spawn_borrow=1` in settings.ini lends on every create), not yet on a save that needs it.
