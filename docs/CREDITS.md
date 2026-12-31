# Credits

Everyone who sent Kerosene code, research, translations and reports. The third-party code and data Kerosene uses, with
their licences, are in the [README](../README.md#credits) and `release\THIRD-PARTY.txt`. The changelog says which release
each one is in.

- Code and pull requests: [D-E-N-U](https://github.com/D-E-N-U) (#229 in 0.15.5, what the driver's settings do in Auto Drive; #446 in 0.15.5, the game's own shop menus where you stand: Barber, Nails, Tattoo, Clothes and Mod Shop Anywhere, the room for 30,000
  pieces of clothing and the passers-by's clothes; #159, Wardrobe: Preview and Keep In Save: the game's
  outfit calls that keep a look for the save, and the copy of everything a ped wears that Wear Their Look's clothes use;
  #229, Auto Drive along the GPS route: the driving flag the game's own auto drive uses, and the flags tried in game that 0.15.5's Fast and Aggressive rest on; #350, Lucia's chapter 2 hair
  in Hairstyles, booked through the purchase transaction so it stays after a load; #262 in 0.14.5, Mod Shop > Vehicle
  Armour: the game's armour slots and parts read from vehicle_metadata.rpf, and the Mod Shop's "Engine Tune" parts
  named by their slots),
  [mokkamokacaffe](https://github.com/mokkamokacaffe) (#372 in 0.14.5, names for saved outfits, kept beside each slot in
  outfits.ini, with the simulator run that checks them; #373 and #374 in 0.15.0, Heal Bodyguards and Always Shoeless),
  [Yannam-Builds](https://github.com/Yannam-Builds) (#381 in 0.15.0, the first calls of addon API 1.4: the game's folder and
  the shared tools folder, an addon's addon.json in the Workshop, and Export Diagnostic Log),
  [Bungeetaco](https://github.com/Bungeetaco) (#394 in 0.15.0, the police heat through ViceHook's own fields, with the memory
  search only as a backup, and the simulator run that checks both),
  [maqrashi](https://github.com/maqrashi) (#488 in 0.15.5, how the game takes a set of tires or a race prep apart, and putting each
  on, switching it and taking it off whole; #486 and #492 in 0.15.5, the sound hooks' memory freed only once the game's threads are
  out of it, and no part calls on a vehicle that can't hold parts, both found by reading the code and measured or simulated;
  in 0.15.5 also #490, saved vehicles back with every part, #494, children always keep their clothes, #495, Add All for one kind of clothing,
  #523, Match PC Clock, Faster Clock and Random Weather, and #536, Pause Mission Timers;
  #476, the simulator's repairs those checks were run with),
  [A6uh](https://github.com/A6uh) (#533 and #548 in 0.15.5: the B that closes the menu, and pad combos kept from the game on native layers; #591, the Linux build that didn't link),
  [molotovah](https://github.com/molotovah) (#625 in 0.15.5, Suspect Classic's own F11 and End, and hotkeys on Spooner Mode's keys, played on Suspect),
  [DineshSolanki](https://github.com/DineshSolanki) (#575 in 0.15.5, Customize Weapons finding the gun you hold),
  [timorjay](https://github.com/timorjay) (#577 in 0.15.5, hiding the startup notification, in Chinese too),
  [sadlynotbased](https://github.com/sadlynotbased) (#444 in 0.15.5, the saved character looks read from memory that was already freed),
  [Infiexe](https://github.com/Infiexe) (#551 in 0.15.5: the crash after about a thousand pieces of clothing, with where the game keeps them and how to let them go, the crash on
  a 65th piece on one person, found in game, and Put Clothes Back leaving some off),
  [UnexpectedRobot](https://github.com/UnexpectedRobot) (#558 in 0.15.5: the menu's key presses kept from the game's window in native builds, the cause and the
  way to do it; written anew, for the keyboard only), with [DarthPotato](https://github.com/DarthPotato)'s finding on Anachronic that VISE needs those presses,
  [vulcan-raven](https://github.com/vulcan-raven) (#646 in 0.15.6, Mod Shop Anywhere on Tequila 1.0: where the game keeps its short-lived script objects, with the test, played on Tequila),
  [Ruslik31](https://github.com/Ruslik31) (#614 and #616 in 0.15.6, the crash with KERO Radio on VISE: the station added again and again, with the logs, the fix and its test),
  [3150214587](https://github.com/3150214587) (#610 in 0.15.6, Search All and the Turkish İ, I, ı and i, with the test),
  [chendaleiQ](https://github.com/chendaleiQ) (#181, Auto Drive along the GPS route: reading the route, which 0.15.5 slows down for bends with; the recovery when the route doesn't
  take the car closer, and the drive loop's checks after backing out and on a style change),
  [xuanwoa](https://github.com/xuanwoa) (#15, the translation system and Chinese),
  [ReSerendipity](https://github.com/ReSerendipity) (#189, the Chinese for everything 0.12.0 added; #223, the game's
  purchase transaction for adding items, which the Item Spawner gives through, and Add All to Wardrobe in 0.14.2; #561 in 0.15.5,
  the last 125 Chinese texts), [juzi730](https://github.com/juzi730) (#602 in 0.15.5, the Chinese names of 3,637 people and places),
  [reikys](https://github.com/reikys) (#540 in 0.15.5, 1,051 Korean texts),
  [badswine](https://github.com/badswine) (#131, the game's transaction takes any item), [Maxello1](https://github.com/Maxello1)
  (#122, the add request that fits a part into a slot that holds one already),
  [kipavy](https://github.com/kipavy) (#221, the picture card beside the menu: where it sits and its frame),
  [afkarxyz](https://github.com/afkarxyz) (#151, pictures for every vehicle, and in 0.14.2 for animals, weapons, items and
  props, with the tables that find them),
  [arnaudaprahamian](https://github.com/arnaudaprahamian) (#371, the vehicle pictures from the game's own store, not a
  pack's patch layer; #341 in 0.14.5, `pad_input=0`: the controller left to the game, the menu to the keyboard),
  [An0th3r](https://github.com/An0th3r) (#141, Polish),
  [selebate](https://github.com/selebate) (#29, Aim Assist; #328 in 0.15.0, Never Hungry),
  [Coalmeow](https://github.com/Coalmeow) (#402 in 0.15.0, the Chinese translation filled in, and texts put together at run time
  going through the translations),
  [herabel](https://github.com/herabel) (#42, the Linux installer and its Wine prefix search),
  [saucecode](https://github.com/saucecode) (#118, building Kerosene on Linux),
  [wangziyi12939](https://github.com/wangziyi12939) (#15, CJK wrapping), [NaVAWU](https://github.com/NaVAWU) (#30, addons),
  [woxa99](https://github.com/woxa99) (#20, Vodka, Play as Nearest NPC, Saved Character Looks, Add Cash from $0),
  [Gamen0ut](https://github.com/Gamen0ut) (#54-#59, #62, #67, #70-#72, #109, #121: fuel and keys, Criminal Profile, Focus,
  Relationship, Wanted Level, locks, Remember Options, Heat, Super Jump, Police Siren, Grip, Vehicle Jump, Key Bindings;
  #114: Heat during a chase; #133: the game's part lists behind the Mod Shop; #121: Ctrl+V pastes; #174: the Sandbox; #138: Super Jump's Explosive Landing; #120: Remove All Ammo through the ammo records; #242: No Spread and No Recoil, their translations and the recoil research;
  #236: the purchase transaction filling the pockets slot, the proof the Item Spawner needed, and Fill and Infinite
  Consumables in 0.14.2; #200 and #202: a menu
  search and text boxes that keep deleting while Backspace is held, the same ideas as Search All's and the text boxes'),
  [Maksim1235678901](https://github.com/Maksim1235678901) (#256, Auto Repair on the game's 0-to-1 vehicle health: no more repairs of a
  healthy car twice a second; #293, Spooner's left-click drag with Vodka's cursor; #294, Spooner physics waking
  after a drag or unfreeze; #205, bookmarks' delete confirmation and names starting with #; #315 in 0.15.0, the Theme
  Studio's Delete This Theme),
  [Paladin173](https://github.com/Paladin173) (#334, notifications sized correctly on ultrawide screens),
  [Holacarlely](https://github.com/Holacarlely) (#336, Freeze Time In Menu, and the Wear Their Clothes texts in English and Chinese;
  #337, 96 missing texts in English and Chinese), [MarcoDo](https://github.com/MarcoDo) (#204, Italian),
  [bscyn](https://github.com/bscyn) (#360, Korean), [bugycugy](https://github.com/bugycugy) (#352, the rest of Turkish; #541 in 0.15.5, 1,023 texts more), [fraustiz](https://github.com/fraustiz) (#370, the 1,755 French texts that had none),
  [LexingtonCV2-hub](https://github.com/LexingtonCV2-hub) (#309, the 0.13.x Chinese report),
  [Solilord](https://github.com/Solilord) (#206, Wardrobe Anywhere: the game's own wardrobe through the story script's controller;
  made to work away from safehouses after D-E-N-U's report),
  [Daniel210191](https://github.com/Daniel210191) (#134, Training Levels; #302 in 0.15.0, Surface Grip; #296, Sprint Indoors: the game's own outdoor
  movement and speed in rooms and walk-only areas; #211, Drivetrain & Sound: the manual gearbox and
  clutch, the quicker automatic, launch control, traction and stability control, exhaust pops, burble, flames and turbo
  spool from the car's own sounds, the tachometer with its gauges and performance timers, and its 22 tests; #318,
  Indestructible keeping bumpers and other parts attached; #320, Engine Power on the game's scale and boosts taken off
  the car you leave; #292, Traffic Density None keeping ScooterBros deliveries;
  #321, traffic coming back after Traffic Density None; #257, ScooterBros' vehicle pictures: the app's highlighted car
  read from memory and its card on the phone),
  [artinMirzay](https://github.com/artinMirzay) (#228, the selected_arrow theme colour; #290, No Restricted Areas: weapons, shooting and fighting anyone,
  throwing and car theft where the game won't let you, each on its own switch, and muting the peds it lets you hurt),
  [atatotata](https://github.com/atatotata) (#90, Bodyguards: following after a fight, the aimed orders with aim assist,
  Ped ESP auto-attack, pursuit, Formation Spacing, When You Go Inside, Climb & Vault and the weapon loadouts),
  [TRYINGTHINGSYO](https://github.com/TRYINGTHINGSYO) (#161, No Vehicle Ejection) and [menger288](https://github.com/menger288)
  (#107, the same idea first),
  [realKarasu](https://github.com/realKarasu) (#98, BuckMe paid in through the game's own transaction) and
  [AC-Storm-YT](https://github.com/AC-Storm-YT) (#125, the same transaction's call details; reported in #53 by
  [fulltunn101](https://github.com/fulltunn101), with Dantasstic's report and Nihtmaere's Kerosene-VN notes),
  [MaximiliumM](https://github.com/MaximiliumM) (#83, Wearing Now's Off rows and Put Clothes Back after Take Off
  Everything; #84, Locations on the street beside a building instead of its roof, and the walk-in hotels' doors from
  the game's map data),
  [codeApe-7](https://github.com/codeApe-7) (#259 in 0.14.2, Chinese for 0.13.0; #160, max health and stamina and the reward per training level; #227, Super Punch on contact,
  grapples left to the game and vehicle hits from any side; #355, Super Punch only on a real melee hit),
  [fraustiz](https://github.com/fraustiz) (#128, Full Upgrade and the part lists' method; #419 in 0.15.5, Make It My Personal Vehicle, and in 0.15.6 the car that disappeared, with the call behind it),
  [PhialsBasement](https://github.com/PhialsBasement) (#348, Lock Wanted Level holding the chase: the police pursuit's
  evasion and the pursuit id, read from the game's executable),
  [SixEyedVixen](https://github.com/SixEyedVixen) (#68, health regeneration and armour; in 0.15.0 #399, Clean Up, #401,
  Always Clean, #410, Turn Everything Off staying off right after a start, and #400, Auto-Skip When You Fail and Skip
  Cutscenes),
  [0x000NULL](https://github.com/0x000NULL) (#532 in 0.15.0, the whole menu on launchers with a native 1.0.2.1 game;
  ViceHook, which Kerosene runs on, and in its 0.32.0 the game's own Pricedown read without vicerpf, for the page titles),
  [nathanielpj90-ctrl](https://github.com/nathanielpj90-ctrl) (#116, #117: the Wear Their Look stutter's diagnosis and first fix,
  and the nail job that kept Restore from finishing), [GoodSmarts](https://github.com/GoodSmarts) (#124, no guard after a
  look of your own model), [Syarx](https://github.com/Syarx) (#66, fewer system calls per wardrobe read and Wardrobe > Body
  Layers; #100, the muscle and weight attributes and their setter behind Training Levels; #85, Clear Wanted Level ending
  the chase and the heat; #289, why a saved outfit's Extra Pieces failed after a restart: the request before the kit;
  in 0.15.0 #283, one controller button as a hotkey, #311, Weight Tier and Update Body Now, #313, Clothes Only outfits,
  and #226, Open Nearest Vault),
  [DeVerino-DVR](https://github.com/DeVerino-DVR) (#47: why the menu blacked out the game, and the fix),
  [akarakalp](https://github.com/akarakalp) (#199 and #164 in 0.14.2: Turkish for 0.12.0 and its wording review;
  #94, #92, #51, #111, #112: Auto Drive, hotkeys, Turkish, Density None,
  deleting a vehicle; in 0.15.0 #165, the body presets, #171, the noclip speed keys, and #166, the idea behind KERO Radio; in 0.15.5 #420,
  Aggressive no longer waiting behind stopped cars, and #421, Body Shape's values written again after a load), [urattems](https://github.com/urattems)
  (#80, French), Guilherme (#73, Brazilian Portuguese), [lixiangwuxian](https://github.com/lixiangwuxian) (#35,
  Criminal Profile), [Kyuhl](https://github.com/Kyuhl) (#48, Reveal Map; #106, the Spooner and the object create behind it and Spawn by Hash; #102, spawning for addons), [Marek-Codex](https://github.com/Marek-Codex)
  (#49, #23: larp keys, Vehicle Mods), [lemonteaau](https://github.com/lemonteaau) (#16, No Ragdoll; #103, Favorites' All Switches On / Off),
  [dschmidt10](https://github.com/dschmidt10) (#26, Character Looks), [nvianin](https://github.com/nvianin) (#1, wardrobe
  for any ped), [arcalone](https://github.com/arcalone) (#13, Take Off Everything).
- Reports and ideas: [king-linxi](https://github.com/king-linxi) (#17, the Item Spawner, collectibles and unique weapon
  variants; on Discord 3060ti), [Lenny4250gh](https://github.com/Lenny4250gh) (#147, a search bar: Search All),
  [wy2503240700-source](https://github.com/wy2503240700-source) (#195, No Spread and GTA V-style gunplay) and
  [sshihabb007](https://github.com/sshihabb007) (#214, No Recoil), HassanHitman88 (Discord: weapon attachments and
  upgrades, Customize Weapons), [HACKDATESECK](https://github.com/HACKDATESECK) (#182, #183) and
  [manyuedefuyun](https://github.com/manyuedefuyun) (#185): vehicle pictures,
  [EgoHeroic](https://github.com/EgoHeroic) (#168, strength, stamina and focus levels; #364, clothes gone after a load, with
  [crimzind](https://github.com/crimzind)),
  [To0wnn](https://github.com/To0wnn) (#38, Gamescope: UseTakeFocus and the overlay's last picture),
  [justAnameIG](https://github.com/justAnameIG) (#207, Everyone Ignores You) and [TimxSan](https://github.com/TimxSan)
  (#186, Auto Repair in a parked car), [RichieWeed420](https://github.com/RichieWeed420) (#245), [ruoyuhan93-wq](https://github.com/ruoyuhan93-wq) and
  [weishen1121](https://github.com/weishen1121) (#266): Auto Repair making everyone in the car twitch (and Turn Everything
  Off leaving it on), [manyuedefuyun](https://github.com/manyuedefuyun) (#275, a car still indestructible after it was switched off),
  [GuitarFreak027](https://github.com/GuitarFreak027) (#272, Force Field leaving the car you just got out of alone),
  [Paradox101](https://github.com/Paradox101) (#338, ghost records in Lucia's weapon locker, and removing them by GUID; #579 in 0.15.5,
  why Cash & Bank locked next to WardrobeStudio),
  [XIYBHK](https://github.com/XIYBHK) (#332, keyboard and pad kept from the game after typing: the simulator test and a diagnostic build
  that found it),
  [esurfing-BYG](https://github.com/esurfing-BYG) (#432, how a given gun stays in the weapon locker, tried in game),
  [xiaochen2025y-cyber](https://github.com/xiaochen2025y-cyber) (#454 in 0.15.5, the emptied inventory after a checkpoint retry, with the log that led to it, and that it also happens without a retry),
  [Kaidan-29](https://github.com/Kaidan-29) (#317, saved outfits' Extra Pieces after a restart, with logs; #546, outfits that forgot tucked in and rolled up),
  [gabbeaudin017](https://github.com/gabbeaudin017) (#215, Infinite Consumables), [Runixzan](https://github.com/Runixzan)
  (#359, Kerosene not loading under the Americas Launcher), [tanzilrafin6-crypto](https://github.com/tanzilrafin6-crypto)
  (#286, the same on Vodka, no ViceHook.log), [ChanLizzz](https://github.com/ChanLizzz) and
  [Deptrai154](https://github.com/Deptrai154) (#306, NPC clothes coming out dark, with a log and picture),
  [yace0](https://github.com/yace0) (#265, the Vodka launcher's greyed-out switch),
  [xrnrvn](https://github.com/xrnrvn) and [SanderH89](https://github.com/SanderH89) (#335, the menu missing quick
  presses: the log with the scripts' frames a second, and the last version that felt right),
  [Reversitory](https://github.com/Reversitory) (#386 in 0.14.5, an Xbox pad pressing A twice and skipping rows when
  the frame rate drops, with the log lines of the 0 to 16 ms taps that gave it away),
  [MOMON128](https://github.com/MOMON128) (#384 in 0.14.5, Auto Repair doing nothing with Indestructible on: the log
  with both options on and Instant Repair pressed by hand),
  [GirthquakeGamingxo](https://github.com/GirthquakeGamingxo) (#319, naming saved outfits),
  [jonaaa20](https://github.com/jonaaa20) (#240, the hidden armour parts under Advanced, with their IDs, the durability
  they add and videos of armoured cars under fire, which #262 grew from),
  [Vektor010](https://github.com/Vektor010) (#368, Clear Wanted Level's heat search freezing the menu, with the log
  that timed it, then that the faster search found nothing, fixed in 0.15.0; #363, the Mod Shop's Random Look taking wheels off and Back to Stock not putting them back, with two
  logs and pictures, taken further in 0.15.5), [zw19881023-ops](https://github.com/zw19881023-ops) (#345, a loadout freezing the game for 2 s,
  timed with perf_log; #308, the vehicle pictures read from a pack's patch layer),
  [TheCuteMargaret](https://github.com/TheCuteMargaret) (#327, Lucia's chapter 2 hair),
  [CashKhonshu](https://github.com/CashKhonshu) and [ai-joe-git](https://github.com/ai-joe-git) (#22, the menu on
  Wayland), [progsunc](https://github.com/progsunc) (#87, niri),
  [realmanX1](https://github.com/realmanX1) (#299, healing the bodyguards),
  [lschievenin](https://github.com/lschievenin) (#305, the screenshot button),
  [Hadrix420](https://github.com/Hadrix420) (#235, weight in Training Levels),
  [Al-Rashed](https://github.com/Al-Rashed) (#387, opening vaults),
  [Zenitharr-git](https://github.com/Zenitharr-git) (#270, #271, #458, #459: which part of the Police Siren is the plate, and taking the siren off, in 0.15.0),
  [seaways0hdude](https://github.com/seaways0hdude) (#194, a barefoot switch apart from Stay Undressed),
  [York2016](https://github.com/York2016) ([ViceHook issue 102](https://github.com/0x000NULL/vicehook/issues/102), the parts that said "needs game build 1.0.2.1" on a native launcher, with the log), [KlTlK](https://github.com/KlTlK) (#538, the same for NPC clothes),
  [3DCreeper](https://github.com/3DCreeper) (#274, hunger that stays satisfied),
  [kongshan1109](https://github.com/kongshan1109) (#413, saved weapons losing their attachments, and #412, the saved police car's
  paint, both with logs), [esurfing-BYG](https://github.com/esurfing-BYG) (#432, Lucia's guns read from the wrong locker, and in 0.15.5 the way a gun goes into the locker so a save keeps it, tried in game),
  [H8DCarnifeX](https://github.com/H8DCarnifeX) (#411, stuck on the Hotkeys page, with the picture that showed why; #570 in 0.15.5, that LARP More Better 0.9 moved larp.exe out of bin),
  [w3239258069](https://github.com/w3239258069) (#570, LARP More Better 0.9 not installing) and [Lydrel](https://github.com/Lydrel) (#594, it stopping at
  the start, with both logs' lines and the address), in 0.15.5,
  [funnotbun](https://github.com/funnotbun) (#564 in 0.15.5, the freeze with VI Emotes, traced to how the two mods' input hooks call each other),
  [Sakurayyyooo](https://github.com/Sakurayyyooo) (#574) and [Zhaniiik](https://github.com/Zhaniiik) (#576, both the arrow keys in Tequila's native version, 0.15.5),
  [Dantasstic](https://github.com/Dantasstic) (#549), [kleokaye-del](https://github.com/kleokaye-del) (#585) and [uxot66](https://github.com/uxot66) (#438), the stutters, in 0.15.5,
  [EgoHeroic](https://github.com/EgoHeroic) (#415) and [frenchysealy-wq](https://github.com/frenchysealy-wq) (#452): body changes and straight legs on a taller body gone after a load, in 0.15.5,
  [Eldrax2](https://github.com/Eldrax2) (#279), [raja685](https://github.com/raja685) (#582) and [Haurukyun](https://github.com/Haurukyun) (#450): a car of your own as the personal vehicle, in 0.15.5,
  [Eldrax2](https://github.com/Eldrax2) (#351, Auto Drive waiting behind cars; #466, pausing mission timers, which [Al-Rashed](https://github.com/Al-Rashed) asked for in #387 too),
  [Runixzan](https://github.com/Runixzan) (#572, Auto Drive driving into the car in front) and [ezioeen1900](https://github.com/ezioeen1900) (what the log of #351 shows), in 0.15.5,
  [willbasic](https://github.com/willbasic) (#250, adding clothes by kind), [t0et0e](https://github.com/t0et0e) (#569, the game's time following the PC's),
  [Screamir](https://github.com/Screamir) (#573, hiding the ready message) and [RoseYerka](https://github.com/RoseYerka) (#566, the drivetrain's shift buttons on darner), in 0.15.5,
  [IAmZT90](https://github.com/IAmZT90) (#475, Coroq), [Randomx6hype](https://github.com/Randomx6hype) (#568) and [SHambles1](https://github.com/SHambles1) (#588): clancy-larp, in 0.15.5,
  [abdelrahmanfv-dotcom](https://github.com/abdelrahmanfv-dotcom) (#471, tattoos all marked as worn) and [yk730166-create](https://github.com/yk730166-create) (#624, the arrow keys in Vodka Continued 1.1.4), in 0.15.5,
  [IAmZT90](https://github.com/IAmZT90) (#644, the weather that changed back, with a log and a video), [jonaaa20](https://github.com/jonaaa20) (#638, Mod Shop Anywhere on Tequila 1.0, with a log) and
  [tw1st31337](https://github.com/tw1st31337) (#637, the same on Coroq, whose log showed two copies of Kerosene), [RadicalInquisitor](https://github.com/RadicalInquisitor) (#617, health and stamina worn out by the training locks, with the cause
  and what 39 saves show) and [bugycugy](https://github.com/bugycugy) (#542, Turkish letters in Search All), in 0.15.6,
  [mokkamokacaffe](https://github.com/mokkamokacaffe) and BIGWORM (testing #548 on Tequila's native version with a DualSense),
  [p0nx77](https://github.com/p0nx77) (#409, Everyone Ignores You when you shoot),
  [Dedwait](https://github.com/Dedwait) (#408, the installer calling the Vodka zip darner's),
  [TheShadowAge](https://github.com/TheShadowAge) (#406, Andy's Jacket the wardrobe wouldn't take), [LynxFTG](https://github.com/LynxFTG) (#407, hair colours
  that didn't show on other models, with a full log), [maxim2007m](https://github.com/maxim2007m) (#155, the same on an NPC),
  [qq1317552601](https://github.com/qq1317552601) (#423, a saved outfit's hair colour),
  [nuubcake11](https://github.com/nuubcake11) (#395, removed rims that didn't come back),
  [Leyovertheskies](https://github.com/Leyovertheskies) (#385, a crash after the loading screen, with the crash report),
  [Aveum5635](https://github.com/Aveum5635) (#404) and [nowonderwhyy](https://github.com/nowonderwhyy) (#353): boosted planes that
  couldn't slow down, and the two settings behind it,
  [ayoubelachiqi](https://github.com/ayoubelachiqi) (#162, only about 16 people found around you),
  [korpsicle](https://github.com/korpsicle) (#398, how the game makes a police car from its preset),
  [Randomx6hype](https://github.com/Randomx6hype) (#126, the Sandbox's toys and Explosive Landing; #225, the
  police heat that never cleared on Vodka, fixed in 0.15.0),
  [BrianFinch-1](https://github.com/BrianFinch-1) (#75), [Shametal](https://github.com/Shametal) (#25),
  [IAmZT90](https://github.com/IAmZT90) (#76), [xiaomingwa](https://github.com/xiaomingwa) (#89),
  [kleokaye-del](https://github.com/kleokaye-del) (#40), [0x4D6174](https://github.com/0x4D6174) and
  [joe85](https://github.com/joe85) (#41), [gtxyy](https://github.com/gtxyy) (#77, #78), [ryleymcc](https://github.com/ryleymcc)
  (#52), [lol9h](https://github.com/lol9h) (#47), [SgtBlade](https://github.com/SgtBlade) and
  [BlueRigby](https://github.com/BlueRigby) (#61), [PizzaTimeLOL](https://github.com/PizzaTimeLOL) (#135),
  [fentmonster](https://github.com/fentmonster) (#108), TreehunterAPP (Discord), TheAngryPenguin (the NPC gear, masks and
  costumes in the Wardrobe, and masks lost from outfits), [drako3333](https://github.com/drako3333) (#149) and
  [j4n3dyn4m1t3](https://github.com/j4n3dyn4m1t3) (discussion #140): invisible Jason and Lucia after Wear Their Look,
  [tomycrosound](https://github.com/tomycrosound) (#101, Reset Kerosene), a
  Fluxer community user (the Reload Plugins key), [Eisbrecher17](https://github.com/Eisbrecher17) (also #146: the
  Mod Shop's Rims page holding the wheel slot, and a reworked Mod Shop that found the rim styles),
  [olegend965](https://github.com/olegend965) and [BryanHf2](https://github.com/BryanHf2) (#119),
  [Gage97022751](https://github.com/Gage97022751) (#123), [kellne](https://github.com/kellne) (#86, vehicle tuning and
  versions), [Maksim1235678901](https://github.com/Maksim1235678901) (#130, Auto Repair and turrets; #172, the Hotkeys NEW dot),
  [Paladin173](https://github.com/Paladin173) (#258, with [mokkamokacaffe](https://github.com/mokkamokacaffe) and
  [jcnnik](https://github.com/jcnnik)): pad buttons in the game's pause menu,
  [Eldrax2](https://github.com/Eldrax2) (#255, the lag spikes with Fix Game Weather),
  [Rypie109](https://github.com/Rypie109) (#177, stuck as Lucia after Become Jason),
  [HACKDATESECK](https://github.com/HACKDATESECK) (#187, Jason > Lucia > Mandy in the early game),
  [t0et0e](https://github.com/t0et0e) (#251, with [GuitarFreak027](https://github.com/GuitarFreak027) and
  [thumpnail](https://github.com/thumpnail)), [rxsvid](https://github.com/rxsvid) (#252, who found the key Windows
  read as held) and [moyun157](https://github.com/moyun157) (#260, with [xrnrvn](https://github.com/xrnrvn)): stuck keys,
  [PizzaTimeLOL](https://github.com/PizzaTimeLOL) (#219) and [xFireFox27](https://github.com/xFireFox27) (#238): changing a
  look from Wear Their Look, [P1nkz](https://github.com/P1nkz) (#3, the menu scrolling by itself).
- Research (no code taken unless noted): [DarthPotato](https://github.com/DarthPotato) (#340: the story's temperament event
  weights, the 32-photo limit and street names; research/temperament, research/photos, research/streets); [Modmee Character Editor](https://github.com/Modmee/modmee-character-editor)
  (GPL-3.0-or-later, used with permission; KLVS and Z-ROX's research) for Body Shape; SixNG by holdmysocks (body-control
  names); the [Protagonist Swap Mod](https://github.com/Sweet-Victory/protagonist-swap-mod) by Sweet-Victory;
  VISE by
  letilav0 and [KillianG/gta6-mod-sdk](https://github.com/KillianG/gta6-mod-sdk) (MIT); [OpenVault](https://github.com/S3RAPH-1M/OpenVault)
  by S3RAPH-1M (CC BY-NC-ND 4.0: the vault doors and how the game opens them, behind Open Nearest Vault); [VIper](https://github.com/viper-community/viper), and viper-community's [VIper Manual Transmission](https://github.com/viper-mods/mod-manual-transmission) (GPL-3.0-or-later; bobinson's request, tuning and playtesting) behind Drivetrain & Sound's gearbox, clutch and exhaust (#211);
  [DurtyFree's GTA VI data dumps](https://github.com/DurtyFree/gta-vi-data-dumps) (also the check that all 327 vehicles are listed,
  the ped categories, and the field names that opened up the game's weapon data for Game Builds and About This Weapon);
  [palmline](https://github.com/Raxu14/palmline) by Raxu14 (GPL-3.0-or-later: when Skip Cutscenes waits and gives up);
  worldsmith by worldsmithh (also the inputs behind Auto-Skip When You Fail and Skip Cutscenes, the method behind Training Levels' Update Body Now, and the idea of switching
  each layer of the body off and on and its list of the pubic hair items, behind Wardrobe > Body Layers, via #66);
  for Fix Game Weather, [lowbit's ps5-gta6-weather](https://github.com/lowbit/ps5-gta6-weather) (GPL-3.0), VI-Patch by
  ZiZc3, TaPiOn- and idarius (the story points of each season), [larp-weather-fix](https://github.com/sov87/larp-weather-fix)
  by sov87 / maxdoorman (GPL-3.0-or-later) and larp's own weather fix;
  for No Restricted Areas (#290), [bbc-mods](https://github.com/fxceless/bbc-mods) by fxceless (GPL-3.0, its Classic
  Mode's findings);
  [first-person-native](https://github.com/ChuangHoward902/first-person-native) (MIT); [openrage](https://github.com/ragetools/openrage)
  (MIT); [oakboat/gta6master](https://github.com/oakboat/gta6master) (MIT); and the emulators' own sources (LarpCity,
  larp-amd, MiniXS, Vodka, larp-dilih, foxhound, kilo-nvidia, darner, Ocean Drive).

Each finding was checked against the game exe, and Kerosene's code is its own unless a line above says otherwise.
