# Auto Drive: how the game's own driver works (1.0.2.1, stamp 1794606036; RVAs)

Read in the code and the 745 game scripts on 2026-12-29, not tried in game unless it says so. Flag names are GTA V's.

## The task

- The cruise task (type 0x1CE) keeps its flags at +0x140 and its cruise speed at +0x1D4. The cruise speed is only a cap: the bend limit (0x82B930) lowers it.
  `SET_DRIVE_TASK_CRUISE_SPEED` and `SET_DRIVE_TASK_DRIVING_STYLE` change the running task. `SET_DRIVE_TASK_MAX_CRUISE_SPEED` does nothing in this build.
- `SET_DRIVE_TASK_DRIVING_STYLE` replaces all flags: 0x4000000 (the player's GPS route, 0x49FFE15) has to be in it again.
- Bend limit per route point: handling speed for the curve x vehicle +0xCD8 x a driver value x a random value drawn every 20 s between two curves at
  the driver's aggressiveness (0x82BFE0). Braking for it is scaled by +0xCD0. Driver ability isn't used.
- `_0x1B9C1D158B720C17` (vehicle, float braking, float throttle, float corner), handler 0x4A8ED60 -> 0x4AA2DC0, writes +0xCD0, +0xCD4, +0xCD8. The game's own code
  writes 0.8 to braking and corner for careful driving (0x883519, 0x49C2366).
- More than about 10 m off its line the route is searched again (0x85EEC0). Above 10 m/s the new one has to go on in the car's direction (0x126AAC5): the lap round the block.

## Flags in the avoidance code (0x30EFB60, 0x30EFDF0)

| Bit | What it does |
|---|---|
| 0x1, 0x2 | brake for vehicles, for people. Without them it never does |
| 0x4, 0x10, 0x20 | steer round vehicles, people, objects |
| 0x8 | skips slowing down for its own swerves (0x51ABE7) |
| 0x80 | red lights |
| 0x100 | turns the checks of the road's edges off (0x30F026B, 0x30F0287) |
| 0x1 + 0x2 + 0x80 without 0x100 and 0x8000 | stops for things and never steers round them (Calm) |

## What the game gives its drivers

- The companion who drives you calls `_0xB79C24D385DE0363` (vehicle, mode, destination, speed, flags): 0x4199003 at 35 m/s, "speed up" 0x44180017 at 80 m/s
  after the engine's edit (it always adds 1, 2 and GPS). Fast and Aggressive are 0x180016 + 0x20 since 0.15.5.
- In game (2026-12-29, Vodka Continued): with 1 in it, 90 km/h set and nothing limiting, it drove 50 to 60 behind the traffic and waited at lights behind
  others. So 1 is out, and Kerosene slows down for vehicles itself (driverules::traffic). The route below was read from about 10 s after the start, 0 to 2 m off all
  the way, and the bends were taken without a miss or a hit.
- Commonest in the scripts: 0x104083, 0x104087, 0x100014, 0x104017. 0x40000 is in none, 0x100000 in 575 of 815.

## The waypoint's GPS route

`src/builds/b1794606036.h` (chendaleiQ's #181; manager, slot, count and points found again here): image + 0x7BC7E88 -> manager, +0x30 -> the first slot; the count at +0x10,
points of 16 bytes at +0xA0. `GET_GPS_BLIP_ROUTE_LENGTH` and `_FOUND` read the second slot, not the waypoint's. `_0x8831E3130CC3E2F3`(0) should give the metres left.
