# Drivetrain & Sound

From [Daniel210191](https://github.com/Daniel210191)'s [pull request #211](https://github.com/ACDevkit/Kerosene/pull/211) (Kerosene 0.14.0).
Works in game on Vodka with a DualSense (2026-12-18): the automatic with Fast Shifts and Hold Gear in D, traction
control and the tachometer.

Open **Vehicle → Drivetrain & Sound** and switch **Enabled** on in a road vehicle. It starts off.
The controller bindings, tachometer, launch control, ESC, TCS, exhaust effects and extra gauges are opt-in.
**Reset All to Defaults** asks for confirmation, disables the drivetrain and keeps vehicle equipment.
Individual page resets leave settings on other pages intact.

For an automatic car with quick shifts, choose **Automatic**, then turn on **Fast Shifts** and **Show Gear in D**.
Leave **Hold Gear in D** on to avoid gear changes while coasting. Use **Hold L2 for Reverse** if you prefer
to brake to a stop and continue into reverse. Turn the feature off to return the gearbox to the game.

## Controls

| Input | Action |
| --- | --- |
| Numpad / | Switch between automatic and manual |
| Numpad 9 / 7 or Page Up / Page Down | Shift up or down with the default keyboard preset |
| N | Select neutral |
| Shift | Hold the clutch in manual mode |
| L / K / Y | Toggle low range, toggle the splitter, cycle the range policy (once **Range & Splitter** isn't Off) |
| Handbrake and full throttle in first or D | Stage a launch at a standstill when Launch Control is enabled |
| Left / right on a numeric setting | Adjust by one step |
| Select on a numeric setting | Enter a value directly |

**Controller & Keyboard** offers keyboard and pad presets. Controller shifts start off. With **Circle / Square**,
tap Circle to shift up or Square to shift down. Hold the button for at least 300 ms to pass it through to the game.
The gear change occurs on release for a tap. Release times near the boundary depend on the input sampling rate.
The existing menu and camera input filters take priority. If the pad filter is unavailable, use the keyboard.

While you use the in-game phone, the game handles the driving buttons. Closing a message with Circle
leaves the selector in D. Pad upshifts stop at D. Use the keyboard to select the 2 or 1 range deliberately.

When someone tries to pull you out of the driver's seat, use the button shown by the game as usual.
Kerosene releases the driving buttons and cancels any pending shift tap. A 300 ms grace period keeps
short gaps in the struggle from triggering a shift. Release the button before shifting again.

**Range Button**, **Splitter Button** and **Range Mode Button** default to **Off**. This leaves D-pad Right
available to detach a trailer. Existing bindings are preserved. If a truck shows a **+** beside the gear,
the splitter is engaged. Press K to switch it off, then clear any binding on Right in **Controller & Keyboard**.
You can still use L, K and Y with the pad bindings off. A key that is one of Kerosene's hotkeys stays the hotkey's.

## Traction control (TCS)

Open **Traction Control (TCS)** and turn on **TCS Enabled**. The first activation selects **Normal**.
Switching TCS off and back on restores your last active mode. The **TCS Mode** list also works on its own.
It compares the driven wheels with vehicle speed and briefly reduces throttle when they spin too fast.
It leaves the brakes alone. The driver can still steer, shift and lift off while it intervenes.

- **Slip Threshold** applies to all active modes. Choose 3 to 50% with the arrows or type a value.
  At the default 20%, a car moving at 100 km/h allows roughly 120 km/h at the driven wheels.
  A small allowance near standstill keeps the calculation stable. The controller also accounts for
  different wheel speeds through turns and ignores brief, small spikes.
- **Normal** uses 85% strength and 550 ms recovery. **Sport** uses 60% and 350 ms.
  **Custom** lets you set strength from 0 to 100% and recovery from 150 to 1,400 ms.
  Strength limits how quickly and how far TCS can reduce throttle. Recovery controls how gently power returns.
- **TCS After Launch** starts on. Turn it off to let the wheels spin after a Launch Control start.
  The exemption lasts through upshifts while you hold at least 85% throttle. Lifting below that,
  braking, using the handbrake or leaving a forward gear ends it. Normal starts still use TCS.
- **TCS Indicator** flashes amber beside the tachometer during a cut. **Lamp + Cut** also shows how much
  of your throttle input was removed. **Wheel Monitor** shows the individual wheel speeds and marks
  driven wheels with a plus. TCS works even with the tachometer hidden.

Try two straight starts with the same car and full throttle, first with TCS off and then with Normal.
Leave the brake and handbrake released. Using both pedals deliberately bypasses TCS for burnouts.
Missing, stale or invalid wheel readings also leave the throttle alone.

## Stability control (ESC)

Open **Stability Control (ESC)** and switch on **ESC Enabled**. For a first look, turn on **Monitor Only**
and **ESC Telemetry**. With the tachometer visible, the panel shows steering, yaw rate, slide angle and
the wheel ESC would slow. Monitor Only leaves both the wheels and throttle alone. TCS has its own switch.

ESC compares steering input, the direction the car faces, its motion and how quickly it turns.
If the rear steps out to the right in a left turn, ESC can briefly slow the right front wheel.
It limits the selected wheel's rotation and drive input, leaving the brake pedal alone.
Optional **Understeer Assist** can slow the inside rear wheel when the car turns too little.
ESC requires a forward gear, four valid wheel readings and at least 25 km/h. It pauses in menus,
in the air or while the handbrake is in use.

- **Slide Threshold** sets how far the car can point away from its path before a correction, initially 7°.
- **ESC Slip Limit** sets the largest requested speed reduction relative to rolling speed, initially 18%.
  A higher setting allows stronger corrections. The percentage shown for the selected wheel is the target.
- **ESC Throttle Assist** eases off the power during oversteer. **Max Throttle Cut** limits that reduction.
  When TCS also intervenes, the lower throttle request wins. The two cuts do not add together.
- **ESC Indicator** flashes amber during an intervention. **ESC Telemetry** and **Wheel Monitor** start off.
  Wheel Monitor shows each wheel's speed and radius. ESC Telemetry replaces the radius with slip data.

## Motorcycles and RPM settings

Supported multi-speed motorcycles can use the tachometer, Fast Shifts and manual shifting.
A gearbox without a reverse slot can use its first slot for first gear.

**RPM Settings** starts on **Fixed RPM**. **Adaptive RPM** uses a percentage of the current
engine's redline for the launch target, launch drop, upshift and downshift pops and overrun.
The menu shows the corresponding RPM beside the percentage when engine data is available.
Each mode keeps its settings when you switch vehicles or return to the other mode.

## What to try

- In **Automatic**, compare normal and fast shifts under throttle. Coasting in D holds the gear by default,
  with exceptions near idle and the limiter. Braking or applying throttle releases the hold.
  At high throttle in D, **Fast Shifts** advances one gear at a time. After an upshift it waits 140 ms
  before accepting another change so the engine speed can settle. A lift or braking clears this guard.
  With Fast Shifts, try lifting from full to light throttle before the first upshift. The gearbox
  checks that second can pull at the new speed and spaces out further changes under light throttle.
  If you slide sideways or backwards under power in D, the game temporarily controls the gears
  until the car straightens out. Low range and the splitter keep their own ratios.
- Turn on **Temporary Manual in D** under **Automatic** to select a gear with a tap above 22 km/h.
  **Return to D** sets the hold time after the last tap. Approaching either RPM limit ends the hold early.
  For regular manual driving, **Manual & Clutch** offers **Manual Downshift Guard**. It rejects downshifts
  if the lower gear would over-rev the engine or the required ratios are unavailable.
- Set **Full Throttle Upshift** in **Automatic** to a percentage of redline. Try 85% on a straight road.
  The gearbox waits until the next gear can sustain idle and holds the new gear under power. Zero restores
  the usual shift points. Temporary manual control and the custom shift point both default to off.
- With **Hold L2 for Reverse** on, keep L2 held as you slow down in D. Hold R2 to return from R.
  For ordinary direction changes, release the handbrake and the opposite trigger first. At parking speed,
  a short hold also works if the car creeps through the stop. N and P stay selected until you shift.
- With **Hold L2 for Reverse** on, squeeze both triggers at least 75% with the handbrake released for a
  forward burnout. Either trigger can go first. If the car is backing up, it brakes before selecting first gear.
- Select **N** while rolling and press the accelerator. The tachometer, engine sound and exhaust
  follow the free revs. The car can coast and brake without the revs driving the wheels.
- **Rev Limiter** caps RPM above redline without cutting the throttle when the wheels spin.
- Enable **Manual Clutch** for clutch-dependent shifts and optional stalling. Select neutral to restart.
  **Shift Throttle Cut** adds a short interruption when changing up. Disable it for immediate shifts.
- In **Launch Control**, set the RPM target, drop and interval. Hold the handbrake and full throttle, then release
  the handbrake to launch. With **Hold L2 for Reverse** on, you can also start in R. Release L2 and hold
  the handbrake and R2. The car brakes to a stop and stages in first. The target respects the engine's redline.
- **Launch Release** defaults to **Classic**, which uses **Clutch Bite**. **Sport** and **Aggressive** briefly
  hold engine speed after you release the handbrake. Aggressive holds it longer and may cause wheelspin.
  Lifting off, braking or shifting ends the assist. **Last Launch** shows the time to 50 and 100 km/h from
  a standing launch. Keep the accelerator down and use the same road when comparing settings.
- **Sport** and **Aggressive** support two additional settings, both zero by default. **Release Pops** requests
  up to five extra pops with **Pops at Launch** enabled. **1st to 2nd Pops** overrides the usual burst on the
  first upshift within four seconds at sustained throttle. Enable **Upshift Pops** and select 1–8, or choose
  zero to keep the usual count.
- **Full Turbo Sound** lets you hear the car’s own turbo spool up while you hold a launch. It defaults
  to on and works independently of **Pops at Launch**. The game still controls the sound curve and
  smoothing. Releasing the handbrake or lifting off returns control to the game. **Turbo Audio** shows
  whether the turbo sound was active. This option leaves the launch RPM, boost pressure and power unchanged.
- In **Exhaust & Limiter**, upshifts and downshifts each have their own enable switch, burst size, interval
  and minimum RPM. Use **Preview One Pop** in a supported vehicle. Actual sound, spatial mix and visible effects
  depend on the vehicle. The game controls the final mix. The trainer checks the requested engine sound
  against 19 supported families and selects the corresponding exhaust layers for that request only.
- Open **Overrun & Burble** in **Exhaust & Limiter**. Enable **Burble on Lift** and release the accelerator
  in gear above the minimum RPM after holding enough throttle. **Native Lift** is preselected and uses the
  car's own lift-off rumble. Choose **Original** for sharper pops. Set the thresholds, event chance, length,
  interval, variation and taper. **Burble on Downshift** can start a new sequence while coasting.
  Launch and shift pops take priority. Try **Play One** or **Play Sequence** while parked with the engine
  running and the accelerator released. Previews ignore the road RPM, throttle and chance thresholds.
- **Native Lift Flames** starts at **Off**. Choose **Quickshift** or **Backfire**, then adjust the size,
  rear offset and repeat interval. **Test Flames** previews the visual effect without requesting extra pops.
  Exhaust outlet placement and sound availability vary by car.
- In **Tachometer & HUD**, choose mph or km/h and one of three positions. The regular speedometer is hidden only
  while the drivetrain panel owns the display. The panel stays visible in Kerosene and hides on the game map
  and pause screen. A long interruption to game frames can briefly hide it as well.
  Passenger mode follows the driver’s gear changes without applying pedals or gear commands.
- **Acceleration Times** offers Live, Last Times and Best Times for 0–100, 0–200 and 100–200 km/h or
  0–60, 0–130 and 60–130 mph. Start from rest or cross the lower speed for a rolling run. **Reset Times**
  clears results for this ride. Leaving the car also clears them. **Launch Light** adds a red glow or pulse
  when launch RPM is reached. Both display options default to **Off**.
- Under **Tachometer & HUD**, **Live Instruments** offers a shift light, pedal bars, G forces, slide angle
  and duration, adjacent-gear RPM estimates and shift feedback. Enable only the readouts you want.
- **Performance Tests** includes eighth-mile and quarter-mile times and trap speeds, a rolling sprint with
  adjustable thresholds, a live comparison with your best run and a sprint graph. For **Braking Distance**,
  brake from above 100 km/h or 60 mph to a stop. Keep holding L2 to check that rolling into reverse preserves
  the result. Open **Session Results** to compare **Last Stop** with **Best Stop**.
- In **Range & Engine Brake**, choose the equipment policy, fit equipment locally or return a vehicle to its defaults.
  **Jake Sound** is off by default. It controls the exhaust effect independently of the braking strength.
  The list uses Kerosene model names and categories. Vehicle overrides are stored by model and plate.
  Two vehicles without readable plates can share the same entry. No purchase is made in the game.

## Tachometer and gauges

Select **Tachometer Style** under **Tachometer & HUD**. Classic keeps the original layout. Sport adds a
rising strip of RPM lights and small bars under the readings. Compact leaves more room for the road.
Each style works in all three display positions. Open **Live Instruments** to enable individual gauges or
use **Show All Gauges**. **Hide All Gauges** keeps your units, timers and driving aids.

- **Engine & Climate** shows engine, oil and outside temperatures, engine load, voltage and RPM as a
  percentage of redline. The temperature display supports Celsius and Fahrenheit. Set the two warning
  thresholds in Celsius. Between cockpit updates the oil reading follows the dashboard formula using
  live engine temperature and simulation time. It can change when a fresh cockpit reading arrives.
- **Fuel Gauge** shows the percentage, amount and capacity in game units, or both. The warning starts
  at 15% by default. A vehicle without a readable tank skips the gauge.
- **Boost Gauge** estimates boost from the turbo sound, positive engine load or both. **Signal + Load**
  uses the higher of the calibrated sound level and the squared positive load multiplied by **Load Assist**.
  At 50% assist, 30% load and a silent turbo, the default 1.20 bar scale reads about 0.05 bar.
  **Reset Gauge** restores this mode, 150 ms rise, 75 ms release and 1,500 ms peak hold. It keeps the
  gauge's on/off setting. Changing the display does not affect engine power or sound.

**Turbo Equipment** uses the stock audio profiles of 35 models on build 1.0.2.1 and checks the fitted
induction slot four times per second. A turbo upgrade enables the gauge. A supercharger hides it.
Custom audio packs and unrecognised models may produce different results. A missing sound sample does
not move the panel. After 250 ms without a sample, **GTA Signal** shows dashes and the two load modes
can continue using live load. For a quick check, compare a stock Blista with one fitted with a turbo,
then switch to an Elegy and accelerate gently.

## Compatibility and persistence

- Story mode on the supported 1.0.2.1 build. The transmission, audio, and effects paths validate their game layouts.
  CVTs and single-slot gearboxes only provide telemetry. A missing vehicle emitter prevents custom pops.
  TCS, ESC and wheel telemetry require the full build. Builds with `AUDIO=0` omit the wheel and audio callbacks.
  TCS only controls the player's vehicle from the driver's seat while driving forward.
- Use only one gearbox mod at a time: with another one's hook on the gearbox, the drivetrain says so and stays off.
- A hot reload while driving (ViceHook's plugin reload, an update) keeps the car right: the stock gear limits and final
  drive the old copy held back are kept where the new copy finds them, and it puts them back when you get out or switch
  it off; when no new copy takes over, the old one puts them back as it unloads (`drivetrain_car.cpp`, `adopt`).
- Settings live in `drivetrain.ini` and equipment in `drivetrain_vehicles.ini` in the Kerosene data folder.
  Both are included in Reset Kerosene. The standard speedometer setting stays independent.
- Visual smoke under load is an estimate based on throttle and engine speed. Its intensity ramps up and fades
  with elapsed time. It does not change torque. Free-rev smoke follows the accelerator.
- The script loop schedules shifts, launches and pops. Short intervals are limited by the frame rate.
  Braking and clutch behaviour are gameplay approximations.

## Credits and testing

[VIper Manual Transmission](https://github.com/viper-mods/mod-manual-transmission/tree/95351f92de6c72fbef35319b8b13ee540210e335)
by viper-community (GPL-3.0-or-later) provided the reference for manual shifting, the clutch, the automatic selector,
truck features and gear display. Its research helped locate the vehicle, pedal and audio data.
VIper credits bobinson for the original request, tuning and playtesting.

Kerosene uses its own script loop, menu, pad handling, vehicle catalogue and HUD. The launch sequence, coasting rules,
pedal reverse option, per-direction exhaust controls, passenger display and vehicle-emitter selection were developed
during this work, including in an earlier local prototype. The trainer requires no VIper installation.
See [third-party notices](../release/THIRD-PARTY.txt) for the audio library and accompanying licences.

Run `g++ -std=c++17 -O2 tests/drivetrain_test.cpp -o /tmp/drive-test && /tmp/drive-test` for the portable rules.
The same command works with `tests/launch_release_test.cpp`, `tests/drivetrain_hud_test.cpp` and
`tests/drivetrain_routes_test.cpp` for launches, timing, visibility, fast shifts and exhaust selection.
`drivetrain_asr_test.cpp` covers the slip threshold, launches, shifts, bypasses and loss of wheel data.
`wheel_probe_test.cpp` checks the wheel readings and concurrent updates. Compile it with `-pthread`.
`drivetrain_transitions_test.cpp` and `drivetrain_rpm_test.cpp` cover shifting and engine-specific RPM targets.
The simulator also runs `drivetrain_tuning_test.cpp`, `drivetrain_stop_test.cpp` and `drivetrain_power_test.cpp`
for overrun, telemetry, stopping distance, launch priority and automatic shift points.
`drivetrain_boost_test.cpp`, `drivetrain_fuel_test.cpp` and `drivetrain_instruments_test.cpp` cover gauge
defaults, signal loss, equipment changes, fuel readings and camera transitions. The simulator checks menu
navigation, persistence and a restart after a confirmed reset. The stability, wheel brake and ESC throttle
tests check wheel selection, stale data and pedal priority. The lift and manual tests cover exhaust routing,
clip cleanup, flame placement and sustained power in manual gears. In-game verification is still
needed for pedal feel, vehicle-specific sounds and exhaust effects, actual hardware inputs and hot reloads.
`tests/pads/pads_test.cpp` (Windows: `tests\pads\run-pads-test.cmd`) checks the shift buttons kept from the game
beside the menu and the camera modes.
