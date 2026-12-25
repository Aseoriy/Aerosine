#include "kerosene.h"
#include "drivetrain_stability.h"
#include "drivetrain_car.h"
#include "drivetrain_asr.h"
#include <charconv>
#include <type_traits>
#include <vector>
namespace drive {
Options settings;
namespace {
Options& s = settings;
const auto path = []() { return util::dataDir() + L"drivetrain.ini"; };
util::Ini config;
// Keep asr_mode authoritative for existing saves, list hotkeys and controllers.
// The toggle mirrors it. Only the most recent active preset needs an extra key.
bool tcsEnabled = false;
int lastTcsMode = asr::Normal;
void transfer(bool writing) {
    auto bind = [&](const char* key, auto& item, int lo, int hi) {
        if (writing)
            config.seti(key, int(item));
        else
            item = static_cast<std::remove_reference_t<decltype(item)>>(std::clamp(config.geti(key, int(item)), lo, hi));
    };
    bind("enabled", s.enabled, 0, 1);
    bind("trans_mode", s.mode, 0, 1);
    bind("auto_fast", s.fast, 0, 1);
    bind("auto_show_gear", s.showGear, 0, 1);
    bind("auto_pedal_reverse", s.pedals, 0, 1);
    bind("auto_hold_gear", s.coast, 0, 1);
    auto& esc = stability::config;
    bind("esc_enabled", esc.enabled, 0, 1);
    bind("esc_monitor", esc.monitor, 0, 1);
    bind("esc_angle", esc.angle, 4, 16);
    bind("esc_limit", esc.limit, 3, 35);
    bind("esc_power", esc.power, 0, 1);
    bind("esc_max_cut", esc.maxCut, 0, 90);
    bind("esc_rear", esc.rear, 0, 1);
    bind("esc_panel", esc.panel, 0, 1);
    bind("esc_lamp", esc.lamp, 0, 1);
    bind("asr_mode", s.asrMode, asr::Off, asr::Custom);
    if (!writing) {
        const int previous = config.geti("asr_last_mode", asr::Normal);
        lastTcsMode = previous >= asr::Sport && previous <= asr::Custom ? previous : asr::Normal;
    }
    tcsEnabled = s.asrMode != asr::Off;
    if (tcsEnabled) lastTcsMode = s.asrMode;
    if (writing) config.seti("asr_last_mode", lastTcsMode);
    bind("asr_slip", s.asrSlip, 3, 50);
    bind("asr_strength", s.asrStrength, 0, 100);
    bind("asr_recovery_ms", s.asrRecovery, 150, 1400);
    bind("asr_launch", s.asrLaunch, 0, 1);
    bind("asr_indicator", s.asrLamp, 0, 2);
    bind("asr_wheel_panel", s.wheelPanel, 0, 1);
    bind("clutch_mode", s.manualClutch, 0, 1);
    bind("shift_throttle_cut", s.cut, 0, 1);
    bind("auto_clutch_armed", s.armed, 0, 1);
    bind("stall_engine", s.stall, 0, 1);
    bind("clutch_creep_mode", s.creep, 0, 3);
    bind("launch_bite", s.bite, 0, 2);
    bind("launch_release", s.launchRelease, 0, 2);
    bind("launch_release_pops", s.releasePops, 0, 5);
    bind("launch_first_shift_pops", s.firstShiftPops, 0, 8);
    bind("start_gear", s.start, 0, 1);
    bind("engine_braking_mode", s.brake, 0, 2);
    bind("rev_limiter", s.limiter, 0, 1);
    bind("launch_control", s.launch, 0, 1);
    bind("launch_turbo_sound", s.launchTurbo, 0, 1);
    bind("rpm_mode", s.rpmMode, 0, 1);
    bind("launch_pct", s.launchPct, 20, 100);
    bind("launch_drop_pct", s.dipPct, 0, 15);
    bind("up_rpm_pct", s.upPct, 0, 100);
    bind("down_rpm_pct", s.downPct, 0, 100);
    bind("burble_rpm_pct", s.burblePct, 1, 100);
    bind("launch_rpm", s.launchRpm, 2000, 6000);
    bind("launch_dip", s.dip, 0, 400);
    bind("launch_pops", s.launchPops, 0, 1);
    bind("launch_pop_ms", s.launchMs, 40, 200);
    bind("up_pops", s.up.on, 0, 1);
    bind("down_pops", s.down.on, 0, 1);
    bind("free_rev_pops", s.freePops, 0, 1);
    bind("clean_lift", s.clean, 0, 1);
    bind("limiter_pops", s.limitPops, 0, 1);
    bind("pop_limiter_ms", s.limitMs, 50, 500);
    bind("roll_coal_mode", s.smoke, 0, 2);
    bind("smoke_intensity", s.density, 0, 300);
    bind("hud", s.hud, 0, 1);
    bind("hud_acceleration_times", s.times, 0, 3);
    bind("hud_launch_light", s.launchLight, 0, 2);
    bind("units", s.units, 0, 1);
    bind("layout", s.layout, 0, 2);
    bind("hud_style", s.hudStyle, 0, 2);
    bind("passenger_mode", s.passenger, 0, 1);
    bind("ctrl_preset", s.preset, 0, 3);
    bind("ctrl_clutch", s.clutch, 0, 2);
    bind("kb_preset", s.keys, 0, 3);
    bind("range_pad", s.rangePad, 0, 3);
    bind("splitter_pad", s.splitPad, 0, 3);
    bind("range_mode_pad", s.modePad, 0, 3);
    bind("range_policy", s.range, 0, 4);
    bind("range_without_clutch", s.rangeFree, 0, 1);
    bind("jake_policy", s.jake, 0, 2);
    bind("jake_strength", s.jakeLevel, 0, 3);
    bind("jake_sound", s.jakeSound, 0, 1);
    bind("up_count", s.up.count, 1, 8);
    bind("up_ms", s.up.interval, 50, 300);
    bind("up_rpm", s.up.minimum, 0, 10000);
    bind("down_count", s.down.count, 1, 8);
    bind("down_ms", s.down.interval, 50, 300);
    bind("down_rpm", s.down.minimum, 0, 10000);
}
auto numberEntry(const char* label, int* target, int lo, int hi) {
    return [=] {
        ui::textInput(util::fmt("%s (%d - %d)", i18n::tr(label).c_str(), lo, hi), std::to_string(*target), [=](const std::string& text) {
            int d = 0;
            auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), d);
            if (error != std::errc{} || end != text.data() + text.size() || d < lo || d > hi) {
                util::notify("Expected %d to %d", lo, hi);
                return;
            }
            *target = d;
            save();
        });
    };
}
void value(ui::Menu& m, const char* label, int* target, int lo, int hi, int step, const char* fmt, const char* description) {
    m.integer(label, target, lo, hi, step, fmt, i18n::tr(description) + i18n::tr(" Left/right adjusts. Select to enter a value."), save);
    m.onEnter(numberEntry(label, target, lo, hi));
}
struct RpmRow {
    int page;
    size_t index;
    const char* label;
    int* fixed;
    int lo, hi, step;
    int* percent;
    int pctLo, pctHi;
};
std::vector<RpmRow> rpmRows;
std::string rpmText(int pct, const int* field) {
    auto label = util::fmt("%d%%", pct);
    const auto* x = menuEngine();
    if (!x || !pct) return label;
    int rpm = rpmAt(x->redline, pct);
    if (field == &s.launchPct) rpm = int(launchTarget(s, *x) + .5f);
    if (field == &s.dipPct) rpm = int(launchDrop(s, *x, launchTarget(s, *x)) + .5f);
    std::string digits = std::to_string(rpm);
    if (digits.size() > 3) {
        const auto lang = i18n::language().substr(0, 2);
        const char* sep = lang == "de" || lang == "es" || lang == "it" || lang == "pt" ? "." :
                          lang == "fr" || lang == "ru" || lang == "pl" ? " " : ",";
        digits.insert(digits.size() - 3, sep);
    }
    return label + " (" + digits + " RPM)";
}
// Bind the slider, text entry and menu integrations to the same units.
// Keep indices, never references into a growing menu.
void syncRpmRows() {
    for (const auto& r : rpmRows) {
        auto& item = ui::get(r.page).items[r.index];
        item.i = s.rpmMode ? r.percent : r.fixed;
        item.imin = s.rpmMode ? r.pctLo : r.lo;
        item.imax = s.rpmMode ? r.pctHi : r.hi;
        item.istep = s.rpmMode ? 1 : r.step;
        item.fmt = s.rpmMode ? "%d%%" : "%d RPM";
        item.enter = numberEntry(r.label, item.i, item.imin, item.imax);
        item.value = {};
        if (s.rpmMode) item.value = [p = r.percent] { return rpmText(*p, p); };
    }
}
} // namespace
std::string rpmPercentText(int percent) { return rpmText(percent, nullptr); }
void rpmControl(int page, const char* label, int* fixed, int lo, int hi, int step,
                int* percent, int pctLo, int pctHi, const char* description) {
    auto& menu = ui::get(page);
    rpmRows.push_back({page, menu.items.size(), label, fixed, lo, hi, step, percent, pctLo, pctHi});
    value(menu, label, fixed, lo, hi, step, "%d RPM", description);
}
void load() {
    config.load(path());
    transfer(false);
    util::log("drivetrain: ready, enabled=%d automatic=%d fast=%d hold=%d launch=%d", s.enabled, s.mode, s.fast, s.coast,
              s.launch);
    util::onPluginUnload(&unloadNow);  // Kerosene 0.14.0: the gearbox back before a reload (drivetrain.cpp)
}
void save() {
    transfer(true);
    tuning::writeDefaults(config);
    config.saveSoon(path(), "# Aerosine - Drivetrain & Sound\n");
}
int buildMenu() {
    rpmRows.clear();
    const int id_main = ui::create("Drivetrain & Sound", "drive_main");
    const int id_automatic = ui::create("Automatic", "drive_automatic");
    const int id_manual = ui::create("Manual & Clutch", "drive_manual");
    const int id_launch = ui::create("Launch Control", "drive_launch");
    const int id_sounds = ui::create("Exhaust & Limiter", "drive_sounds");
    const int id_up = ui::create("Upshift Pops", "drive_up");
    const int id_down = ui::create("Downshift Pops", "drive_down");
    const int id_display = ui::create("Tachometer & HUD", "drive_display");
    const int id_controls = ui::create("Controller & Keyboard", "drive_controls");
    const int id_trucks = ui::create("Range & Engine Brake", "drive_trucks");
    const int id_equipment = ui::create("Vehicle Equipment", "drive_equipment");
    // Keep the original page and row keys for existing hotkeys.
    const int id_asr = ui::create("Traction Control (TCS)", "drive_asr");
    const int id_stability = ui::create("Stability Control (ESC)", "drive_stability");
    const int id_reset = ui::create("Reset Drivetrain & Sound", "drive_reset");
    const auto pages = tuning::createPages();
    auto& traction = ui::get(id_asr);
    traction.remember = false;
    auto& main = ui::get(id_main);
    main.remember = false;
    auto& automatic = ui::get(id_automatic);
    automatic.remember = false;
    auto& manual = ui::get(id_manual);
    manual.remember = false;
    auto& launch = ui::get(id_launch);
    launch.remember = false;
    auto& sounds = ui::get(id_sounds);
    sounds.remember = false;
    auto& up = ui::get(id_up);
    up.remember = false;
    auto& down = ui::get(id_down);
    down.remember = false;
    auto& display = ui::get(id_display);
    display.remember = false;
    auto& controls = ui::get(id_controls);
    controls.remember = false;
    auto& trucks = ui::get(id_trucks);
    trucks.remember = false;
    auto& equipment = ui::get(id_equipment);
    equipment.remember = false;
    main.toggle(
        "Enabled", &s.enabled,
        "Apply your settings to the current vehicle. Switch off to release the controls and return to the original gearbox.",
        save);
    main.list("Transmission", &s.mode, {"Manual", "Automatic"},
              "Change mode without leaving the vehicle. Num / also switches modes.", save);
    main.list("RPM Settings", &s.rpmMode, {"Fixed RPM", "Adaptive RPM"},
              "Adaptive uses a percentage of each engine's redline for launch, shift pops and overrun. "
              "Both modes keep their own values.", [] { syncRpmRows(); save(); });
    main.link("Automatic", id_automatic, "Shift speed, automatic shift points, temporary manual control and reversing.")
        .link("Manual & Clutch", id_manual, "Clutch, shifting and launch bite.")
        .link("Launch Control", id_launch, "Stage with the handbrake. Set RPM, drop and exhaust rhythm.")
        .link("Traction Control (TCS)", id_asr, "Reduce throttle when the driven wheels spin. Available in automatic and manual.").saveAs("Traction Control (ASR)")
        .link("Stability Control (ESC)", id_stability, "Correct slides with short wheel and throttle adjustments.").saveAs("Stability Control (ESP)")
        .link("Exhaust & Limiter", id_sounds, "Shift pops, lift-off sound, limiter and exhaust smoke.")
        .link("Tachometer & HUD", id_display, "Speed, live instruments, performance tests and display settings.")
        .link("Controller & Keyboard", id_controls,
              "Choose buttons and keys for shifting, the clutch, low range and the splitter.")
        .link("Range & Engine Brake", id_trucks, "Truck settings and equipment for your vehicle.");
    sounds.link("Upshift Pops", id_up, "Configure the sound when changing up.")
        .link("Downshift Pops", id_down, "Configure the sound when changing down.")
        .link("Overrun & Burble", pages.burble, "Adjust sound on lift-off and preview it at idle.");
    auto& esc = ui::get(id_stability);
    esc.remember = false;
    auto& assist = stability::config;
    esc.toggle("ESC Enabled", &assist.enabled,
        "Stabilize slides from 25 km/h. Requires four wheels and the driver seat.", stability::change).saveAs("ESP Enabled");
    esc.toggle("Monitor Only", &assist.monitor,
        "Preview corrections without changing wheel speed or throttle.", stability::change);
    esc.info("ESC Status", "Paused in menus, in reverse, in the air or while using the handbrake.",
        [] { return i18n::tr(stability::status()); }).saveAs("ESP Status");
    esc.info("Last Correction", "FL / FR are the front wheels, RL / RR the rear wheels. The percentage is requested slip.",
        [] { return stability::lastAction(); });
    esc.integer("Slide Threshold", &assist.angle, 4, 16, 1, "%d°",
        "Angle between heading and travel direction. Lower values intervene earlier.", stability::change);
    esc.integer("ESC Slip Limit", &assist.limit, 3, 35, 1, "%d%%",
        "Maximum slip requested at one wheel. Higher values correct more sharply.", stability::change).saveAs("ESP Slip Limit");
    esc.toggle("ESC Throttle Assist", &assist.power,
        "Reduce power during oversteer. If TCS is active, the lower throttle request wins.", stability::change).saveAs("ESP Throttle Assist");
    esc.integer("Max Throttle Cut", &assist.maxCut, 0, 90, 5, "%d%%",
        "Maximum reduction at full throttle. Power returns as the car straightens.", stability::change);
    esc.toggle("Understeer Assist", &assist.rear,
        "Gently slow the inside rear wheel if the car barely turns despite strong steering.", stability::change);
    esc.toggle("ESC Indicator", &assist.lamp,
        "Flash amber on the tachometer when ESC limits wheel speed or throttle.", save);
    esc.toggle("ESC Telemetry", &assist.panel,
        "Show steering, yaw rate, slide angle and corrections above the tachometer.", save).saveAs("ESP Telemetry");
    esc.action("Reset to Defaults", "Restore only the settings on this page.", [] {
        stability::config = {};
        stability::change();
    });
    traction.toggle("TCS Enabled", &tcsEnabled,
                    "Switch traction control on or off. Turning it back on restores your last mode and keeps your settings.", [] {
        s.asrMode = tcsEnabled ? lastTcsMode : asr::Off;
        save();
    });
    traction.list("TCS Mode", &s.asrMode, {"Off", "Sport", "Normal", "Custom"},
                  "Normal cuts more power. Sport is gentler and restores power faster. Custom lets you tune both. "
                  "Hold both pedals or the handbrake to bypass TCS.", save).saveAs("ASR Mode");
    traction.info("TCS Status", "Current intervention and wheel signal for the vehicle you drive.",
                  [] { return i18n::tr(tractionStatus()); }).saveAs("ASR Status");
    value(traction, "Slip Threshold", &s.asrSlip, 3, 50, 1, "%d%%",
          "All modes. At 20%, wheels may run 20% faster than the car. A small allowance applies near rest. Press Enter to type a value.");
    value(traction, "Custom Strength", &s.asrStrength, 0, 100, 5, "%d%%",
          "Custom only. Higher values allow a faster and deeper throttle reduction. Zero leaves throttle untouched.");
    value(traction, "Custom Recovery", &s.asrRecovery, 150, 1400, 50, "%d ms",
          "Custom only. Higher values restore power more gently as grip returns.");
    traction.toggle("TCS After Launch", &s.asrLaunch,
                    "Off keeps TCS out of a Launch Control start across all gears. Lift below 85% throttle or brake to restore TCS.", save).saveAs("ASR After Launch");
    traction.list("TCS Indicator", &s.asrLamp, {"Off", "Lamp", "Lamp + Cut"},
                  "Flash amber at the tachometer only while TCS reduces throttle. Cut shows the percentage taken off your input.", save).saveAs("ASR Indicator");
    traction.toggle("Wheel Monitor", &s.wheelPanel,
                    "Show individual wheel speeds above the tachometer. A plus marks a driven wheel. TCS also works with the HUD hidden.", save);
    traction.action("Reset to Defaults", "Restore only the settings on this page.", [] {
        const Options d;
        s.asrMode = d.asrMode;
        lastTcsMode = asr::Normal;
        s.asrSlip = d.asrSlip;
        s.asrStrength = d.asrStrength;
        s.asrRecovery = d.asrRecovery;
        s.asrLamp = d.asrLamp;
        s.asrLaunch = d.asrLaunch;
        s.wheelPanel = d.wheelPanel;
        save();
    }).saveAs("Reset ASR");
    automatic.toggle("Fast Shifts", &s.fast,
                     "Shift quickly under power. In D, space out consecutive upshifts at light throttle. Off keeps normal shift timing.", save);
    automatic.toggle("Show Gear in D", &s.showGear, "Show the actual forward gear instead of the selector letter.", save);
    automatic.toggle("Hold L2 for Reverse", &s.pedals,
                     "Brake to a stop and keep holding L2 to reverse. Hold R2 to return to D. Off uses the selector and R2 in R.",
                     save);
    automatic.toggle("Hold Gear in D", &s.coast,
                     "Hold the current gear when coasting. Release it under braking or near the rev limits.", save);
    manual.toggle("Manual Clutch", &s.manualClutch, "Hold the clutch to change gear. Neutral remains available.", save);
    manual.toggle("Shift Throttle Cut", &s.cut, "Briefly lift the throttle during manual upshifts. Off shifts immediately.",
                  save);
    manual.toggle("Auto Clutch While Armed", &s.armed, "Return the shoulder buttons to the game when the driver is armed.", save);
    manual.toggle("Stall Engine", &s.stall,
                  "A manual car can stall when stopped in gear. Press the clutch or select neutral to restart.", save);
    manual.list("Clutch Creep", &s.creep, {"Off", "Gentle", "Normal", "Strong"},
                "Adjust how the car rolls forward when releasing the brake in first gear.", save);
    manual.list("Clutch Bite", &s.bite, {"Off", "Normal", "Aggressive"},
                "Retain revs when engaging the clutch. Sport and Aggressive launches use their own RPM hold.", save);
    main.list("Start Gear", &s.start, {"Neutral", "First / D"}, "Starting position when entering a stationary car.", save);
    main.list("Engine Braking", &s.brake, {"Off", "Normal", "Strong"},
              "Adjust the way the car slows down when you lift off the throttle.", save);
    main.toggle("Rev Limiter", &s.limiter, "Limit overshoot above redline without cutting the accelerator during wheelspin.", save);
    launch.toggle("Launch Control", &s.launch,
                  "Stop in first gear or D. Hold the handbrake and full throttle. Release the handbrake to launch.", save);
    rpmControl(id_launch, "Launch RPM", &s.launchRpm, 2000, 6000, 250, &s.launchPct, 20, 100,
          "Target speed while staged. The engine limit takes priority.");
    rpmControl(id_launch, "RPM Drop", &s.dip, 0, 400, 25, &s.dipPct, 0, 15,
               "RPM lost per cut. Adaptive uses a percentage of redline. Zero holds steady.");
    launch.list("Launch Release", &s.launchRelease, {"Classic", "Sport", "Aggressive"},
                "Classic uses Clutch Bite. Sport holds revs briefly. Aggressive holds launch RPM longer and may spin the wheels. Ends on lift or shift.", save);
    launch.toggle("Full Turbo Sound", &s.launchTurbo,
                  "Spool the car's own turbo sound while staged. Requires an active turbo. Keeps engine RPM and power unchanged.", save);
    launch.info("Turbo Audio", "Reports the last launch on this vehicle. This is an audio signal, not boost pressure.",
                [] { return std::string(turboState()); });
    launch.toggle("Pops at Launch", &s.launchPops, "Use the vehicle exhaust while staged at the target RPM.", save);
    value(launch, "Launch Interval", &s.launchMs, 40, 200, 5, "%d ms",
          "Shorter intervals make the cuts faster. Game frame rate may limit the actual rate.");
    value(launch, "Release Pops", &s.releasePops, 0, 5, 1, "%d",
          "Extra pops in first gear with Sport or Aggressive and Pops at Launch. Uses Launch Interval. Zero disables them.");
    value(launch, "1st to 2nd Pops", &s.firstShiftPops, 0, 8, 1, "%d",
          "Sport or Aggressive launches only. Requires Upshift Pops. Hold full throttle and shift within four seconds. Zero uses the normal count.");
    launch.info("Last Launch", "Seconds to 50 / 100 km/h from handbrake release. Start at rest and keep full throttle.",
                [] { return std::string(launchResult()); });
    up.toggle("Upshift Pops", &s.up.on, "Play exhaust pops on actual upshifts.", save);
    down.toggle("Downshift Pops", &s.down.on, "Play exhaust pops on actual downshifts.", save);
    sounds.toggle("Neutral Lift-Off", &s.freePops, "Play a pop when lifting off after revving in neutral.", save);
    sounds.toggle("Exhaust Only", &s.clean, "Use the exhaust mix for neutral lift-off. Off keeps the full vehicle event.", save);
    sounds.toggle("Limiter Pops", &s.limitPops, "Play repeated pops while bouncing off the rev limiter.", save);
    value(sounds, "Limiter Interval", &s.limitMs, 50, 500, 5, "%d ms", "Minimum delay between limiter pops.");
    sounds.list("Exhaust Smoke", &s.smoke, {"Off", "Free Rev Only", "Under Load"},
                "Free Rev Only works with the clutch open. Under Load also responds to acceleration. Requires exhaust effects on "
                "the vehicle.",
                save);
    value(sounds, "Smoke Intensity", &s.density, 0, 300, 10, "%d%%", "How much extra smoke to request.");
    display.toggle("Show Tachometer", &s.hud,
                   "Show gear, speed and RPM. The regular speedometer automatically returns when this panel is hidden.", save);
    display.list("Speed Units", &s.units, {"MPH", "KM/H"}, "Units on the drivetrain display.", save);
    display.list("Tachometer Style", &s.hudStyle, {"Classic", "Sport", "Compact"},
                 "Keep the original dial, use a rising shift light strip or fit the essentials into a smaller panel.", save);
    display.list("Display Position", &s.layout, {"Bottom Right", "Bottom Centre", "Top Right"},
                 "Where to draw the drivetrain panel.", save);
    display.link("Live Instruments", pages.instruments, "Temperatures, fuel, boost, engine load, voltage and driving feedback.")
        .link("Performance Tests", pages.timer, "Drag strip, rolling sprint, stopping distance and session results.");
    display.list("Acceleration Times", &s.times, {"Off", "Live", "Last Times", "Best Times"},
                 "0-100 / 0-200 / 100-200 km/h or 0-60 / 0-130 / 60-130 mph. Start from rest or cross the first mark at speed. Live counts up.", save);
    display.action("Reset Times", "Clear current and best acceleration times for this ride. Leaving the car also clears them.", resetTimes);
    display.list("Launch Light", &s.launchLight, {"Off", "Red Glow", "Red Pulse"},
                 "Light up the tachometer at launch RPM. The red light fades as you pull away. Only affects the HUD.", save);
    display.toggle("Passenger Mode", &s.passenger, "Show speed and real shift sounds as a passenger. Never control the driver.",
                   save);
    controls.list("Controller Shifts", &s.preset, {"Off", "R1 / L1", "Up / Down", "Circle / Square"},
                  "Tap to shift up or down. Hold 300 ms for the game action. In automatic, up stops at D. Use keyboard "
                  "shifts for ranges 2 and 1. Phone controls take priority.",
                  save);
    controls.list("Controller Clutch", &s.clutch, {"Off", "L1", "R1"},
                  "Hold this button for the clutch in manual mode. A shift binding takes priority.", save);
    controls.list("Keyboard Shifts", &s.keys, {"Num 9 / 7", "E / Q", "R / F", "Num + / -"},
                  "Shift up and down. Left Shift is the clutch. Num / switches the transmission.", save);
    controls.list("Range Button", &s.rangePad, {"Off", "Left", "Right", "Down"},
                  "Toggle high or low range. Leave the D-pad free for vehicle actions by choosing Off.", save);
    controls.list("Splitter Button", &s.splitPad, {"Off", "Left", "Right", "Down"},
                  "Toggle the half gear marked +. Keep Right free to detach trailers. K works with this setting off.", save);
    controls.list("Range Mode Button", &s.modePad, {"Off", "Left", "Right", "Down"},
                  "Cycle through gearbox types. Keep Right free to detach trailers.", save);
    trucks.list("Range & Splitter", &s.range, {"Off", "Range", "Splitter", "Both", "Per Vehicle"},
                "Low range shortens the final drive. The splitter adds intermediate ratios.", save);
    trucks.toggle("Range Without Clutch", &s.rangeFree, "Permit changing range without pressing the manual clutch.", save);
    trucks.list("Jake Brake", &s.jake, {"Off", "Always", "Per Vehicle"}, "Extra engine braking on lift-off, mainly for trucks.",
                save);
    trucks.list("Jake Strength", &s.jakeLevel, {"Off", "Light", "Medium", "Strong"}, "Amount of additional engine braking.",
                save);
    trucks.toggle("Jake Sound", &s.jakeSound, "Play an exhaust rhythm while the engine brake is working.", save);
    value(up, "Pops per Shift", &s.up.count, 1, 8, 1, "%d", "Number of pops for this direction only.");
    value(up, "Pop Interval", &s.up.interval, 50, 300, 5, "%d ms",
          "Delay between pops in a burst. Set Pops per Shift above one.");
    rpmControl(id_up, "Minimum RPM", &s.up.minimum, 0, 10000, 250, &s.upPct, 0, 100,
          "Use the higher RPM before or after a shift. Zero allows every shift.");
    value(down, "Pops per Shift", &s.down.count, 1, 8, 1, "%d", "Number of pops for this direction only.");
    value(down, "Pop Interval", &s.down.interval, 50, 300, 5, "%d ms",
          "Delay between pops in a burst. Set Pops per Shift above one.");
    rpmControl(id_down, "Minimum RPM", &s.down.minimum, 0, 10000, 250, &s.downPct, 0, 100,
          "Use the higher RPM before or after a shift. Zero allows every shift.");
    tuning::buildMenu(pages,id_automatic,id_manual,config);
    syncRpmRows();
    automatic.action("Restore Stock Automatic", "Use normal shift speed, D, manual reverse selection and normal coasting.", [] {
        s.fast = s.showGear = s.pedals = s.coast = false;
        tuning::resetAutomatic();
        save();
    });
    main.action("Select Neutral", "Disengage the current gear.", [] { requestedNeutral = true; })
        .info("Status", "Active vehicle or reason for being inactive.", [] { return i18n::tr(status()); });
    sounds.info("Emitter", "In-car exhaust audio status.", [] { return i18n::tr(soundState()); });
    manual.action("Restart Engine", "Select neutral and restart a stalled engine.", [] { requestedRestart = true; });
    for (auto* page : {&up, &down, &launch, &sounds})
        page->action("Preview One Pop", "Play one exhaust pop on the current vehicle.", preview);
    trucks
        .link("Vehicle Equipment", id_equipment,
              "Fit upgrades by vehicle and license plate. Local settings only. No cash charge.")
        .action("High / Low Range", "Shift the range on an equipped vehicle.", [] { rangeButton(1); })
        .action("Toggle Splitter", "Select the other half gear.", [] { rangeButton(2); });
    equipment.info("Installed", "Saved locally by model and plate.", [] { return i18n::tr(drive::equipment()); });
    const char* labels[] = {"Restore Stock Gearbox", "Fit Low Range",  "Fit Splitter",
                            "Fit Range & Splitter",  "Fit Jake Brake", "Restore Stock Engine Brake"};
    for (int i = 0; i < 6; ++i)
        equipment.action(labels[i], "Per Vehicle mode uses this choice. No in-game cash is spent.", [i] { fit(i); });
    // A reset is local to the visible page, including both RPM banks.
    // Equipment, telemetry history and other pages have independent lifetimes.
    automatic.action("Reset to Defaults", "Restore only the settings on this page.", [] {
        restoreFields(s, &Options::fast, &Options::showGear, &Options::pedals, &Options::coast);
        tuning::resetAutomatic();
        save();
    });
    manual.action("Reset to Defaults", "Restore only the settings on this page.", [] {
        restoreFields(s, &Options::manualClutch, &Options::cut, &Options::armed, &Options::stall, &Options::creep, &Options::bite);
        tuning::resetManual();
        save();
    });
    launch.action("Reset to Defaults", "Restore only the settings on this page.", [] {
        restoreFields(s, &Options::launch, &Options::launchRpm, &Options::dip, &Options::launchPct, &Options::dipPct,
                      &Options::launchRelease, &Options::launchTurbo, &Options::launchPops, &Options::launchMs,
                      &Options::releasePops, &Options::firstShiftPops);
        save();
    });
    sounds.action("Reset to Defaults", "Restore only the settings on this page.", [] {
        restoreFields(s, &Options::freePops, &Options::clean, &Options::limitPops, &Options::limitMs, &Options::smoke, &Options::density);
        save();
    });
    up.action("Reset to Defaults", "Restore only the settings on this page.", [] {
        restoreFields(s, &Options::up, &Options::upPct);
        save();
    });
    down.action("Reset to Defaults", "Restore only the settings on this page.", [] {
        restoreFields(s, &Options::down, &Options::downPct);
        save();
    });
    display.action("Reset to Defaults", "Restore only the settings on this page.", [] {
        restoreFields(s, &Options::hud, &Options::units, &Options::hudStyle, &Options::layout, &Options::times,
                      &Options::launchLight, &Options::passenger);
        save();
    });
    controls.action("Reset to Defaults", "Restore only the settings on this page.", [] {
        restoreFields(s, &Options::preset, &Options::clutch, &Options::keys, &Options::rangePad, &Options::splitPad,
                      &Options::modePad);
        save();
    });
    trucks.action("Reset to Defaults", "Restore only the settings on this page.", [] {
        restoreFields(s, &Options::range, &Options::rangeFree, &Options::jake, &Options::jakeLevel, &Options::jakeSound);
        save();
    });
    main.link("Reset All to Defaults", id_reset, "Review before resetting all Drivetrain & Sound settings.");
    auto& confirm = ui::get(id_reset);
    confirm.remember = false;
    confirm.action("Cancel", "Keep all settings.", [id_reset] {
        if (ui::currentMenu()==id_reset) ui::pop();
    }).action("Confirm Reset", "Turn Drivetrain off and restore all its settings. Keep vehicle equipment.", [id_reset] {
        if (ui::currentMenu()!=id_reset) return;
        s = {};
        lastTcsMode = asr::Normal;
        tuning::resetAll();
        stability::config = {};
        syncRpmRows();
        stability::change();
        ui::pop();
    });
    return id_main;
}
} // namespace drive
