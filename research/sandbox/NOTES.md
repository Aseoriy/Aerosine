# Sandbox: what it's built on (issue #126)

The Sandbox page (`src/sandbox.cpp`) answers Randomx6hype's suggestions in ACDevkit/Kerosene#126 (Super Punch, more
sandbox fun, a tornado, a black hole) and adds more of the same kind. Built and tested on GTA VI 1.0.2.1 under Vodka,
2026-12-12 and 13. The measurements below came from lab commands in a local research build (not in this repository).

Most features share one core: a scan of the peds and vehicles around a point (`GET_PED_NEARBY_PEDS` /
`_VEHICLES` through `game::nearbyPeds` / `nearbyVehicles`), then `APPLY_FORCE_TO_ENTITY` type 1 scaled by the entity's
mass (`push()`), so the same strength moves a bike and a bus the same way. Your bodyguards, your vehicle and you are
always left out. Everything Sandbox makes (launched and rained vehicles and peds, cash, particle effects) is listed in
`sandbox_state.ini` and deleted after a hot reload, so a reload never leaves orphans.

## Calibration

- One frame's push of K (mass-scaled) changes the speed by K m/s. So gravity off plus 9.8 x share x dt down each frame
  gives that share of gravity (Low-Gravity Cars: at 25 %, 6 m in 2.75 s; 9.2 m in 3 s at the default).

## Per feature

- **Super Punch** (0.14.0, codeApe-7's #227): a standing ped's hit reaction can override the first velocity write.
  For a living, unseated bystander the punch requests the same brief knockdown used below, preserving post-hit health
  if the task changes it to 10. The throw begins on contact and holds velocity for 0.2 s. No knockdown task is started
  on another player or a mission's or scene's ped: that is the population type (outside 1-5, not Kerosene's), because
  `IS_ENTITY_A_MISSION_ENTITY` is true for every ambient ped in GTA VI. Such a ped is kicked off its feet by force,
  then thrown, as before 0.14.0. The port works in game (2026-12-18). A grab, tackle or takedown should stay with the game's animation.
  The first player damage flag on a close, targeted light strike can precede an HP change or arrive without one.
  Vehicle strikes require damage attributed to the player. Check reach against the model-space box, including
  the front and rear. While touching a vehicle on foot, require a melee signal to exclude incidental bumps.
  A crash can set damage attribution for both the driver and their vehicle, even when the driver's ped never
  touches the other car. Skip detection inside cars. On bikes, accept rider strikes and reject bike damage.
- **Ragdoll Gun**: pushes alone never tip a standing ped that wasn't hit (shoved 12 m, `IS_PED_RAGDOLL` stayed 0,
  even after `CLEAR_RAGDOLL_BLOCKING_FLAGS`). `TASK_KNOCKED_OUT(ped, 0, FALSE)` makes it a ragdoll on the next frame
  (its two arguments changed nothing) and drops its health to 10, so the gun gives the health back.
  `CLEAR_PED_TASKS` ends the knockout: the ped stands up about 1.7 s later. Then Super Punch's throw (8 m at 6 m/s).
- **Earthquake**: `SHAKE_GAMEPLAY_CAM(joaat(name), amp)`: of 12 names tried, only `JOLT_SHAKE` moved the camera (2.8
  degrees in 20 frames at amp 2, read with `GET_FINAL_RENDERED_CAM_ROT`). LARGE / MEDIUM / SMALL /
  GRENADE_EXPLOSION_SHAKE, ROAD_VIBRATION, HAND, VIBRATE, DRUNK, SKY_DIVING: under 0.1 degrees. So the quake repeats
  short jolts. `IS_GAMEPLAY_CAM_SHAKING` is always 0, even during an explosion's own shake. Cars hop 0.6-0.9 m.
  Camera shake can't be measured while the game is covered or minimized (every shake reads 0).
- **Ground Slam**: a velocity set on a ped in the air barely holds (at "40 m/s" a 15 m drop took 1.5 s, a plain fall).
  So you're moved down each frame (`SET_ENTITY_COORDS_NO_OFFSET`), never below a metre over the floor: 15 m in
  0.24 s, no fall damage. The floor probe looks 300 m down. A plain jump lifts you about half a metre (your position is
  1.03 m above the floor standing), so "in the air" is 0.5 m of air, or `IS_ENTITY_IN_AIR` / `IS_PED_FALLING`; a press
  during the take-off (`IS_PED_JUMPING`) waits up to 1 s to leave the ground. `TASK_JUMP` doesn't make the player jump.
- **Dash**: a line-of-sight probe ahead (map, vehicles, props) stops you 0.6 m before a wall; a probe down at the new
  spot finds its floor (`GET_GROUND_Z` probes from 1000 m, so it finds roofs). In a vehicle it keeps the speed
  (`SET_VEHICLE_FORWARD_SPEED`).
- **Ignition Touch**: `START_ENTITY_FIRE(ped, 0, 0, 0)` sets a ped on fire (`IS_ENTITY_ON_FIRE` 1, about 20 health a
  second); the three extra arguments changed nothing. Its flames are hard to see, so the torch effect
  (`ent_amb_fire_torch`) is put on the ped too, for a few seconds.
- **Money Gun**: cash props (Cash Roll, Cash Clip, Cash Envelope, Marked Bills) made with `VI_CREATE_OBJECT_ASYNC`,
  the same call as ViceHook's `spawnObject` (`vspawn::object`, identical to the Spooner's in #106), with ViceHook's
  `spawnObject` as the fallback.
- **Fire Trail**: `START_SCRIPT_FIRE` behind you, with a bonfire effect on each so it's full size at once.
- **Vehicle Gun**: `IS_PED_SHOOTING` each frame fires a vehicle along the camera's aim. A few vehicles are made in
  advance and hidden under you (the Magazine), so a shot fires one at once; the velocity is held for 0.3 s.
- **Dance Party** (not done): 1.0.2.1 has no `TASK_PLAY_ANIM`, and no dance scenario name was found in memory.

## Particle effects (Tornado, Black Hole, Ignition Touch, Fire Trail)

The start natives are missing from the SDK; they were found unnamed in `_UNNAMED`. All take the effect name as a
32-bit joaat hash, after `GRAPHICS::USE_PARTICLE_FX_ASSET(assetHash)`. The last int was 0 in every test, and the four
BOOLs (presumably the axis flips, as in V) all FALSE.

| id | shape | what it is (tested) |
|----|-------|---------------------|
| 0x98DF1D7AC33CD18C | (Hash fx, Vector3 pos, Vector3 rot, float scale, BOOL x4, int) -> int | START_PARTICLE_FX_LOOPED_AT_COORD: a handle (0 for a one-shot effect) |
| 0xAEF262DAD70A4BA1 | same | START_PARTICLE_FX_NON_LOOPED_AT_COORD: returns 0 |
| 0x5841BD5608DDAE5F | (Hash fx, Entity e, Vector3 offset, Vector3 rot, float scale, BOOL x4, int) -> int | START_PARTICLE_FX_LOOPED_ON_ENTITY: a handle |
| 0xECCBF9DEA3198DF7 | same | non-looped on entity (returns 0) |
| 0x4F8D9BFB6F7973B3 | (Hash fx, Entity e, int bone, Vector3 offset, Vector3 rot, float scale, BOOL x4, int) -> int | looped on an entity bone: a handle |
| 0x57CE79C1E5D77DA6 | same | non-looped on an entity bone (returns 0) |

None of the six faulted. The SDK natives that go with them work as named: STOP_PARTICLE_FX_LOOPED,
REMOVE_PARTICLE_FX, DOES_PARTICLE_FX_LOOPED_EXIST, SET_PARTICLE_FX_LOOPED_OFFSETS / _SCALE.

- Assets: `REQUEST_NAMED_PTFX_ASSET` takes a joaat hash. `core` (0xC27BFEA1) is always loaded. GTA V asset names
  (core_snow, scr_rcbarry2, des_fire, ...) don't load on VI.
- Effect names: the game files are encrypted and the exe has none, but loaded effect rules keep their names as plain
  strings in memory (a full memory scan for `exp_`, `ent_`, `ptfx_` found 631, 2807 and 300).
- `SET_PARTICLE_FX_LOOPED_OFFSETS` moves an effect started at a point; moved every frame it leaves a trail of its
  particles: that's how the tornado's spiral arms are drawn. A smoke emitter that stays still barely shows.
- `SET_PARTICLE_FX_LOOPED_COLOUR` doesn't tint the engine smokes; size is the only lever.
- The game seems to cap one effect's particles: 40 emitters of one smoke broke every trail into blobs, 12-20 drew long
  trails.
- `veh_engine_smoke_plane` is the darkest smoke; heli and prop-plane smokes come out pale.
- `DRAW_LIGHT_WITH_RANGE`, every frame: intensity 12 is invisible, about 100 dim, 250 good for the black hole's core,
  1000 floods the area.
- Start in `core` (looped): veh_engine_smoke_plane / _plane_jet / _plane_jet_fighter / _heli / _plane_prop,
  veh_engine_fire_wrecked_plume, veh_exhaust_industrial_stack, veh_air_downwash_dirt, ent_amb_wind_dust_lrg,
  ent_amb_smoke_factory_generic, ent_amb_electric_sparks_lrg, ent_amb_electric_crackle,
  ent_anm_electric_sparks_burst_loop, ent_amb_fire_flare, ent_amb_fire_sparkler, ent_amb_scrape_sparks_loop,
  ent_amb_fire_bonfire, ent_amb_fire_torch; one-shot: exp_air_grenade.
- Don't start: ent_brk_electric_sparking_loop, ent_amb_smoke_factory_stack_haze_lrg, and the one-shots
  ent_brk_electric_spark, ent_sht_electric_sparks, exp_air_flashbang.

## Ideas not done

- Ejector Seat parachute: `TASK_PARACHUTE` is in the SDK; the parachute item has to be found first.
- Bouncy Cars: needs reliable collision detection per vehicle.
- Vehicle Rockets: `SHOOT_SINGLE_BULLET_BETWEEN_COORDS` (untested) needs a rocket weapon hash.
- Tiny / Giant Peds: no ped scale native in the SDK.
