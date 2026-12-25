# First Person: the game's own first-person view (2026-12-06, game 1.0.2.1)

GTA VI has a full first-person view built in (head hiding, first-person aim, controls) but no setting for it; the
game only uses it in a few moments (inspecting, some aiming, the phone). Kerosene's Player > First Person
(`src/firstperson.cpp`, tested in game on 1.0.2.1) asks the game's own camera code for it. Credit: ChuangHoward902/first-person-native (MIT)
found the fields and the call; everything below was checked against `game_scarlett_master.exe` (PE timestamp
1794606036, image size 0x0B06D000) with capstone.

## The camera component

- Class with vtable at RVA **0x65B7D70** (9 slots, slot 5 = RVA 0x42240E0, the per-frame update). 0x100 bytes,
  made by a generic factory (RVA 0x5C18D80, constructor 0x5C18DB0, factory table entry at RVA 0x6645D60), so no
  global points at it. The constructor sets +0x98..+0xB4 from the constant at RVA 0x617ADA0: `0, 0, 0, -1, -1, 1, 1, 1`.
- Fields (dword):
  - `+0x98` current view mode: **0 third person, 2 first person** (`cmp dword [rsi+98h], 2` at RVA 0xAA0131)
  - `+0x9C` previous mode
  - `+0xA4` one-shot override, -1 none (reset to -1 every update)
  - `+0xA8` requested mode, **-1 none** by default
- `RVA 0xAA02C0`: effective request = override if it isn't -1, else the request.

## The switch (RVA 0xAA00F0)

Called once per camera frame from the update, at **RVA 0x4224457** (`mov rcx, rsi; call 0xAA00F0`), rcx = the
component. When the effective request differs from the current mode it starts the game's own switch (flag +0xD6),
and on a later frame writes +0x98 (and +0x9C). A request of **-1 never switches back**: with the current mode at 2
and the request -1 the view stays in first person. So Kerosene's Off asks for 0, waits until +0x98 is no longer 2
(at most 2 s), then puts -1 back.

Other bytes it reads (meaning not confirmed): +0xD3, +0xD4, +0xD6 (switch pending), +0xD7, +0xDE, +0xDF, +0xE8.
`fp` in the lab logs them, to learn which ones block first person (vehicles, cutscenes).

## Finding the component without a global

Kerosene points the call at RVA 0x4224457 (its 4-byte target) at a 21-byte stub in a page it allocates within
+-2 GB of the game: `mov [rip+39h], rcx; jmp [rip]; dq 0xAA00F0`. On the next camera frame the stub has the
component; the original target goes back right away. While First Person is on this repeats for one frame every
3 s, so a new character, death or loaded save is noticed. The stub page is never freed (a game thread could be
inside it). Before anything is changed: build stamp, the 11 bytes around the call (an existing
patch from another first-person mod is detected and left alone), the switch's first 22 bytes, its `+0x98 == 2`
compare, and vtable slot 5.

## Why not a native

IS_FIRST_PERSON_CAMERA_ACTIVE (0xE391F2AC5DB3E2CB, handler RVA 0x3CD41A0) reads ped flags through the player
(RVA 0x5073C10 -> global 0x99FECE8, +0x910 component container), not this component, and there's no setter.
`IS_FIRST_PERSON_AIM_CAM_ACTIVE` (handler 0x3CD4150) is read-only too.

## Not done / not known

- **Vehicles:** optional (First Person In Vehicles, off by default).
- **FOV:** first-person-native widens it by hooking the FOV store at RVA 0x53AFAC5; Kerosene doesn't yet.
- Cutscenes and mission cameras: the game's own cameras take over; the request stays and applies afterwards.

## Lab

`fp` logs the state, the component and its fields; `fp on`, `fp off`, `fp catch` (catch the component now).
