#include "kerosene.h"
#include "drivetrain_wheelbrake.h"
#include "drivetrain_stability.h"
#include "drivetrain_car.h"
#include "drivetrain_hud.h"
#include "drivetrain_asr.h"
#include "drivetrain_visibility.h"
#include "drivetrain_tuning.h"
#include <array>
#include <cstdio>
namespace vehicles {
bool drivetrainSupported(uint64_t);
}
namespace drive {
bool requestedNeutral = false, requestedRestart = false;
namespace {
Options& cfg = settings;
// Updated by the game tick only. Drawing the menu never queries the game.
Input previewInput;
bool previewAvailable = false;
struct Live {
    wheeldata::Display wheels;
    stability::Lamp escLamp;
    stability::Controller esc;
    stability::Power escPower;
    wheelbrake::Request pendingEsc{};
    float escForward = 0.f;
    bool escClipped = false;
    stability::Output lastEsc;
    bool escAck = false;
    float steer = 0;
    Ms escTime = 0;
    asr::Controller traction;
    bool physicalGas = false;
    Car car;
    Box box;
    LaunchTimer timer;
    Acceleration acceleration;
    LaunchLight light;
    HudVisibility visibility;
    Rhythm rhythm;
    Exhaust exhaust;
    Button up, down, extras[3];
    PadPriority struggle, phone;
    Input input;
    Command out;
    bool driver = false, have = false, low = false, split = false, jake = false, canShift = false;
    int gear = 0, equipment = 0, fit = 0, factory = 0, jakeUpgrade = 0, request = 0;
    int preset = -1;
    Ms previewUntil = 0;
    uint64_t model = 0;
    std::string id, parts;
};
Live live;
util::Ini garage;
bool garageLoaded = false;
const char* reason = "Enter a road vehicle";
const auto garageFile = []() { return util::dataDir() + L"drivetrain_vehicles.ini"; };
// Read equipment from the Kerosene catalogue. Per-plate overrides take priority.
int factory(uint64_t key) {
    const auto* model = models::find(models::VEHICLES, key);
    if (!model) return 0;
    const auto& name = model->name;
    if (name == "phantom3") return 3;
    if (name == "biff" || name == "guardiantx2" || name == "hauler" || name == "packer" || name == "rubble") return 2;
    return name == "patriot3" || model->category == "SUVs & Pickups" || model->category == "Off-Road" ? 1 : 0;
}
void parts() {
    auto& l = live;
    if (!garageLoaded) {
        garage.load(garageFile());
        garageLoaded = true;
    }
    l.fit = std::clamp(garage.geti(l.id + "_range", l.factory), 0, 3);
    l.jakeUpgrade = garage.geti(l.id + "_brake", (l.factory & 2) ? 1 : 0) != 0;
    const char* names[] = {"Stock", "Low Range", "Splitter", "Range + Splitter"};
    l.parts = i18n::tr(names[l.fit]);
    if (l.jakeUpgrade) l.parts += i18n::tr(" / Jake");
}
void clear(const char* why) {
    wheelbrake::channel.cancel();
    tuning::leave();
    wheeldata::poll(0,0,0,live.wheels.sample);
    if (live.car.box) {
        release(live.car);
        live = Live{};
    }
    pads::drivingMask(0);
    requestedNeutral = requestedRestart = false;
    live.previewUntil = 0;
    reason = why;
    soundTick(0);
    effects(Car{}, -1.f, -1.f);
}
void controls(Live& l, Input& in, bool blocked) {
    util::Pad pad{};
    // 0.14.5 (#341, its CodeRabbit review): with settings.ini pad_input=0 the triggers and the stick still count (the
    // pedals, steering, the traction control's physical throttle), the buttons don't (no pad shift, clutch or extras).
    const bool present = util::padFollow(&pad);
    if (!pads::enabled()) pad.buttons = 0;
    const unsigned buttons = pad.buttons;
    if (stability::config.enabled) l.steer = stability::steering(present ? pad.lx : 0,ui::keyDown('A'),ui::keyDown('D'));
    if (cfg.preset != l.preset) {
        l.up = {};
        l.down = {};
        l.up.ignore = l.down.ignore = true;
        l.preset = cfg.preset;
    }
    const int keys[][2] = {{VK_NUMPAD9, VK_NUMPAD7}, {'E', 'Q'}, {'R', 'F'}, {VK_ADD, VK_SUBTRACT}};
    // A key you gave one of Kerosene's hotkeys (Settings > Hotkeys) stays the hotkey's: it doesn't shift or toggle too.
    auto key = [](int vk) { return ui::keyPressed(vk) && !ui::hotkeyUsesKey(vk); };
    if (!blocked) {
        if (key(VK_DIVIDE)) {
            cfg.mode = 1 - cfg.mode;
            save();
        }
        if (key(keys[cfg.keys][0]) || (!cfg.keys && key(VK_PRIOR))) in.shift = 1;
        if (key(keys[cfg.keys][1]) || (!cfg.keys && key(VK_NEXT))) in.shift = -1;
        if (key('N')) in.neutral = true;
        // The truck keys only once Range & Splitter is set (it starts Off): before, a stray Y changed that saved
        // setting, and L or K said "Fit the equipment first", in every car.
        if (cfg.range) {
            if (key('L')) l.request = 1;
            if (key('K')) l.request = 2;
            if (key('Y')) l.request = 3;
        }
    }
    const Ped player = game::me();
    in.armed = cfg.armed && (WEAPON::IS_PED_ARMED(player, 4) != 0 || (buttons & 0x100 && cfg.clutch != 1 && cfg.preset != 1));
    // Let the game consume the player's own struggle input. Check before
    // Button::update so a press started before the prompt cannot shift on
    // release. Keep polling the buttons even while the mask is suspended.
    const bool bound = cfg.preset || (!cfg.mode && cfg.clutch) || cfg.modePad ||
                       (cfg.rangePad && (l.equipment & 1)) || (cfg.splitPad && (l.equipment & 2));
    const bool monitor = present && bound && player.valid();
    const bool jacked = monitor && PED::IS_PED_BEING_JACKED(player);
    const bool grappled = monitor && !jacked && PED::GET_PED_IS_BEING_GRAPPLED(player);
    const bool hasJacker = monitor && !jacked && !grappled && game::exists(PED::GET_PEDS_JACKER(player));
    const bool struggle = l.struggle.update(in.time, jacked || grappled || hasJacker);
    // Let phone navigation (including the release after closing the phone)
    // reach the game. Keep steering and both pedals live throughout.
    const bool phone = l.phone.update(in.time, monitor && PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(player, FALSE));
    const bool usePad = !blocked && present && !struggle && !phone;
    const unsigned upBits[] = {0, 0x200, 1, 0x2000}, downBits[] = {0, 0x100, 2, 0x4000};
    const unsigned gameUp[] = {0, 0x800, 0x40, 8}, gameDown[] = {0, 0x400, 0x80, 16};
    const auto p = cfg.preset;
    const bool shifting = usePad && p && !(p == 1 && in.armed);
    bool mu = false, md = false;
    const int role = shiftRole(cfg.mode != 0, l.box.selector, tuning::active() && tuning::tune.paddles, in.speed);
    const bool plus = l.up.update((buttons & upBits[p]) != 0, in.time, shifting, mu, role);
    const bool minus = l.down.update((buttons & downBits[p]) != 0, in.time, shifting, md, role);
    unsigned hide = (mu ? gameUp[p] : 0) | (md ? gameDown[p] : 0);
    const bool clutchAllowed = !cfg.mode && !(cfg.armed && in.armed) && !blocked;
    if (clutchAllowed) in.clutch = ui::keyDown(VK_LSHIFT) || ui::keyDown(VK_SHIFT);
    if (usePad && clutchAllowed && cfg.clutch && p != 1) {
        hide |= cfg.clutch == 1 ? 0x400 : 0x800;
        in.clutch |= (buttons & (cfg.clutch == 1 ? 0x100 : 0x200)) != 0;
    }
    int aux[3] = {cfg.rangePad, cfg.splitPad, cfg.modePad};
    const unsigned rawDirs[] = {0, 4, 8, 2}, gameDirs[] = {0, 0x100, 0x200, 0x80};
    unsigned used = p == 2 ? 3 : 0;
    int action = 0;
    for (int i = 2; i >= 0; --i) {
        const unsigned bit = rawDirs[aux[i]];
        const bool available = usePad && bit && !(used & bit) && (i == 2 || (l.equipment & (i + 1)));
        bool masked = false;
        if (l.extras[i].update((buttons & bit) != 0, in.time, available, masked)) action = i + 1;
        if (available) used |= bit;
        if (masked) hide |= gameDirs[aux[i]];
    }
    l.canShift = pads::drivingMask(hide);
    if (l.canShift) {
        if (plus != minus) {
            in.shift = plus ? 1 : -1;
            in.padShift = true;
        }
        if (action) l.request = action;
    }
    in.hand =
        (buttons & 0x1000) != 0 || ui::keyDown(VK_SPACE) || PAD::GET_CONTROL_NORMAL(0, util::joaat("INPUT_VEH_HANDBRAKE")) > .5f;
    in.gas = pad.rightTrigger / 255.f;
    in.brake = pad.leftTrigger / 255.f;
    // A very light physical input can be rounded to zero by the fallback.
    // Only release the coast hold. Never write artificial throttle.
    in.acceleratorHeld = pad.rightTrigger >= 6;
    // Do not feed a timed pedal override back as fresh physical throttle.
    l.physicalGas = pad.rightTrigger >= 13 || (!blocked && ui::keyDown('W'));
    if (!blocked && in.gas < .05f && in.brake < .05f) {
        in.gas = ui::keyDown('W') ? 1.f : PAD::GET_CONTROL_UNBOUND_NORMAL(0, util::joaat("INPUT_VEH_ACCELERATE"));
        in.brake = ui::keyDown('S') ? 1.f : PAD::GET_CONTROL_UNBOUND_NORMAL(0, util::joaat("INPUT_VEH_BRAKE"));
    }
    if (!std::isfinite(in.gas)) in.gas = 0;
    if (!std::isfinite(in.brake)) in.brake = 0;
    in.gas = std::clamp(in.gas, 0.f, 1.f);
    in.brake = std::clamp(in.brake, 0.f, 1.f);
    in.neutral |= requestedNeutral || requestedRestart;
    requestedNeutral = requestedRestart = false;
    if (l.request == 3) {
        cfg.range = (cfg.range + 1) % 5;
        save();
    }
    if (l.request > 0 && l.request < 3) {
        if (!(l.equipment & l.request))
            util::toast("Fit the equipment first");
        else if (!cfg.rangeFree && cfg.manualClutch && !cfg.mode && !in.clutch)
            util::toast("Hold the clutch first");
        else if (l.request == 1)
            l.low = !l.low;
        else
            l.split = !l.split;
    }
    l.request = 0;
}
} // namespace
const char* tractionStatus() {
    if (!cfg.enabled || cfg.asrMode == asr::Off) return "Off";
    if (!live.have || !live.driver) return "Driver only";
    if (live.car.telemetryOnly()) return "Unsupported transmission";
    if (!live.wheels.listener) return "Waiting for sensor";
    const auto& t = live.traction;
    if (t.state == asr::State::Waiting || !t.reading.driven) return "Waiting for wheels";
    if (cfg.asrMode == asr::Custom && !cfg.asrStrength) return "Zero strength";
    if (t.launchBypass) return "Launch bypass";
    if (t.active()) return "Reducing throttle";
    if (t.reading.aggregate) return "Ready (axle average)";
    if (t.reading.driven == live.wheels.sample.count) return "Ready (all wheels)";
    if (live.wheels.sample.count == 4 && t.reading.driven == 2) {
        const auto& w = live.wheels.sample.wheels;
        if (w[0].used && w[1].used) return "Ready (front)";
        if (w[2].used && w[3].used) return "Ready (rear)";
    }
    return "Ready";
}
const Input* menuEngine() {
    return previewAvailable ? &previewInput : nullptr;
}
const char* status() {
    return !settings.enabled ? "Off" : reason;
}
void resetTimes() {
    live.acceleration = {};
    util::toast("Acceleration times cleared");
}
const char* launchResult() {
    const auto& t = live.timer;
    if (!t.start) return "No standing launch";
    if (!t.to50) return t.running ? "Timing..." : "Interrupted";
    static char result[64];
    if (t.to100)
        std::snprintf(result, sizeof result, "%.2f s / %.2f s", t.to50, t.to100);
    else
        std::snprintf(result, sizeof result, "%.2f s / --", t.to50);
    return result;
}
void preview() {
    if (!live.have)
        util::toast("Enable the drivetrain in a supported vehicle first");
    else
        live.previewUntil = Ms(util::now() * 1000.0) + 1600;
}
const char* equipment() {
    return live.have ? live.parts.c_str() : "Enter a car";
}
void fit(int kind) {
    if (!live.driver || !live.have) return util::toast("Enter the driver's seat first");
    if (kind == 0 || kind == 5) {
        auto key = live.id + (kind == 0 ? "_range" : "_brake");
        auto& v = garage.kv;
        v.erase(std::remove_if(v.begin(), v.end(), [&](const auto& pair) { return pair.first == key; }), v.end());
    } else if (kind == 4)
        garage.seti(live.id + "_brake", 1);
    else if (kind >= 1 && kind <= 3)
        garage.seti(live.id + "_range", kind);
    garage.saveSoon(garageFile(), "# Vehicle equipment by model and plate\n");
    parts();
    util::toast("%s", equipment());
}
void rangeButton(int function) {
    if (live.driver) live.request = function;
}
namespace stability {
void change() {
    live.esc = {};
    live.escPower = {};
    live.pendingEsc = {};
    live.escClipped = false;
    live.lastEsc = {};
    live.escAck = false;
    live.escTime = 0;
    live.escLamp = {};
    wheelbrake::channel.cancel();
    save();
}
const char* status() {
    if (!config.enabled) return "Off";
    if (!cfg.enabled) return "Enable Drivetrain";
    if (!live.have || !live.driver || live.car.telemetryOnly()) return "Driver only";
    if (live.wheels.live && live.wheels.sample.count!=4) return "Four wheels required";
    if (!config.monitor && wheelbrake::channel.failed) return "Brake unavailable";
    if (live.esc.state==State::Ready && config.monitor) return "Monitoring";
    return label(live.esc.state);
}
std::string lastAction() {
    const auto& p = live.lastEsc;
    if (!p.wheel) return i18n::tr("None");
    const char* state = !p.send ? "Preview" : live.escClipped ? "Capped" : live.escAck ? "At limit" : "Requested";
    return i18n::tr(state) + " " + name(p.wheel) + util::fmt(" %d%%",p.slip);
}
static void update(const tuning::Motion& motion, const Input& in, uint64_t now, bool blocked, Command& cmd) {
    auto& l=live;
    auto& box=wheelbrake::channel;
    auto& e=l.esc;
    l.pendingEsc={};
    l.escForward=0.f;
    if (!config.enabled) { e.reset(State::Off); l.escPower={}; box.cancel(); return; }
    const auto& d=l.wheels;
    const auto& car=l.car;
    const auto& s=d.sample;
    const bool fresh=d.live && d.listener && s.count==4 && s.fresh(car.ecs,now) && now-s.time<=115;
    auto suspend=[&](State reason) { box.cancel(); e.reset(reason); l.escPower={}; l.escLamp={}; };
    if (box.failed && !config.monitor) return suspend(State::Fault);
    if (!fresh) return suspend(State::Waiting);
    for (int i=0;i<4;i++)
        if (!(std::abs(d.wheelSpeed[i])<300.f)) return suspend(State::Waiting);
    if (blocked || !l.driver || !motion.valid || l.gear<=0 || in.current<=0 || in.clutch || in.hand ||
        in.brake>.65f || (in.gas>.15f && in.brake>.15f) || l.struggle.active || l.phone.active ||
        !(in.speed>=0.f && in.speed<150.f)) return suspend(State::Paused);
    bool capped=false;
    if (e.out.send && l.lastEsc.wheel==e.out.wheel && box.acknowledged(e.out.wheel,now)) {
        l.escAck=true;
        capped=box.clipped.load()==e.out.wheel;
        l.escClipped |= capped;
    }
    const unsigned prior=e.out.wheel;
    e.step(config,{uint32_t(MISC::GET_GAME_TIMER()),motion.fx,motion.fy,motion.vx,motion.vy,l.steer});
    const float fwd=motion.vx*motion.fx+motion.vy*motion.fy;
    l.escForward=rollingSpeed(in.speed,fwd);
    const auto driven=asr::read(s,in.speed);
    const float spin=driven.driven ? driven.spin/std::max(in.speed,6.f) : 0.f;
    l.escPower.tick(config,e,l.physicalGas,in,spin,cmd);
    l.escLamp.tick(in.time,config.lamp && !config.monitor,capped || l.escPower.applied>.005f);
    const auto p=e.out;
    if (p.wheel) {
        if (p.wheel!=prior) l.escClipped=l.escAck=false;
        l.lastEsc=p;
        l.escTime=in.time;
    }
    if (!p.send) return box.cancel();
    // The request expires even if the script misses the next update.
    const float ref=p.wheel<=2 ? l.escForward : in.speed;
    l.pendingEsc={car.box,car.engine,car.ecs,p.wheel,now,p.slip,ref};
}
static void commit() {
    if (live.pendingEsc.bits) wheelbrake::channel.submit(live.pendingEsc);
    live.pendingEsc={};
}
} // namespace stability
void off() {
    previewAvailable = false;
    cfg.enabled = false;
    clear("Off");
    save();
}
// Kerosene 0.14.0: just before a ViceHook reload unloads Kerosene (the script thread; natives work, nothing waits).
// The car gets its own gearbox, pedals and pad buttons back now, before the next copy loads and mounts it; the
// handoff record (adopt / keepsRecord) is then empty. detach() below stays for a ViceHook without unload handlers.
void unloadNow() {
    clear("Off");
}
void detach() {
    // Unloaded while driving (ViceHook's plugin reload, an update): the gearbox goes back to its own values, unless the
    // next copy already took this copy's record of them (adopt, drivetrain_car.cpp) and puts them back itself. Memory
    // writes only, each checked against the car's own components first; no natives.
    if (keepsRecord(live.car)) release(live.car);
    shutdownSound();
}
// Kerosene's menu, or a shop menu opened where you are, has the pad and the keys. 0.15.5: Mod Shop Anywhere's is used from the
// driver's seat, and the shift buttons (RB / LB, the d-pad, A / X) were kept from it and changed gears instead.
bool menuHasControls() {
    return ui::isOpen() || ui::textInputActive() || nativeWardrobe::menuOpen();
}
void tick(double seconds) {
    previewAvailable = false;
    const bool preview = ui::isOpen();
    if (!cfg.enabled) {
        wheelbrake::channel.cancel();
        if (live.have || live.car.box || requestedNeutral || requestedRestart) clear("Off");
        if (!preview) return;
    }
    if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || noclip::active() || teleport::busy() ||
        spooner::active()) {
        if (cfg.enabled) clear("Controls suspended");
        return;
    }
    const auto v = game::vehicle();
    if (!v.valid() || !game::exists(v)) {
        if (cfg.enabled) clear("Enter a road vehicle");
        return;
    }
    const bool driver = game::driverSeat() && !vautodrive::active();
    // Read-only preview when driving controls are off or the player is a passenger.
    if (!cfg.enabled || (!driver && !cfg.passenger)) {
        if (cfg.enabled) clear("Waiting for the driver");
        if (preview && vehicles::drivetrainSupported(game::modelOf(v))) {
            Car readOnly;
            const char* ignored = nullptr;
            previewInput = {};
            previewAvailable = inspectCar(v, readOnly, previewInput, ignored);
        }
        return;
    }
    auto model = game::modelOf(v);
    if (!vehicles::drivetrainSupported(model)) return clear("Not a road vehicle");
    auto& l = live;
    Car sample;
    Input in;
    in.time = Ms(seconds * 1000.0);
    in.speed = std::abs(ENTITY::GET_ENTITY_SPEED(v));
    if (!std::isfinite(in.speed) || in.speed > 700) return clear("No speed sample");
    if (!inspectCar(v, sample, in, reason)) return clear(reason);
    if (preview) {
        previewInput = in;
        previewAvailable = true;
    }
    if (l.car.ecs != sample.ecs || l.car.control != sample.control || l.car.box != sample.box || l.car.engine != sample.engine ||
        l.driver != driver || l.model != model) {
        if (l.car.box) {
            clear("Changing seats");
            return;
        }
        l.driver = driver;
        l.model = model;
        l.car = sample;
        if (adopt(l.car)) util::log("drivetrain: took over the gearbox another copy of Aerosine was driving (hot reload)");
        l.id = util::fmt("%016llx_%016llx", (unsigned long long)model, (unsigned long long)sample.plate);
        tuning::mount(l.id, model, driver, sample, in.top);
        l.factory = factory(model);
        parts();
        l.box.start(cfg, in);

    }
    l.have = true;
    const bool tractionOn = cfg.asrMode != asr::Off;
    Ms wheelNow = in.time;
    if ((tractionOn || stability::config.enabled || (cfg.hud && cfg.wheelPanel)) && l.driver && !sample.telemetryOnly()) {
        auto& d = l.wheels;
        d.listener = wheeldata::poll(sample.box, sample.engine, sample.ecs, d.sample);
#if defined(_WIN32) && defined(_MSC_VER)
        wheelNow = GetTickCount64();
#endif
        d.update(sample.ecs, wheelNow);
    } else {
        wheeldata::poll(0,0,0,l.wheels.sample);
        l.wheels = wheeldata::Display{};
        l.traction = {};
    }
    l.equipment = cfg.range == 4 ? l.fit : cfg.range;
    if (!(l.equipment & 1)) l.low = false;
    if (!(l.equipment & 2)) l.split = false;
    const bool blocked = menuHasControls();
    Command command;
    int previous = l.gear;
    l.gear = in.current;
    l.jake = false;
    const bool controlling = driver && !sample.telemetryOnly();
    if (controlling) controls(l, in, blocked);
    in.customRatio = l.low || l.split;
    const bool tuned = controlling && tuning::active();
    auto& session = tuning::s;
    if (tuned && session.mode!=cfg.mode) {
        session.quiet();
        session.mode=cfg.mode;
    }
    tuning::Motion motionSample;
    const bool timingHud = cfg.hud && cfg.times;
    const bool parking = cfg.pedals && in.speed > .45f && in.speed <= 1.2f && pedalIntent(in);
    const bool motion = controlling && (tractionOn || l.box.release.ready || l.box.release.active || l.timer.running || l.rhythm.firstShiftUntil ||
        (cfg.mode && (parking || (!in.customRatio && in.gas > .15f && in.brake < .05f))));
    float forward = 0, side = 0;
    const bool stabilityOn = controlling && stability::config.enabled;
    if (motion || timingHud || tuned || stabilityOn) {
        const Vector3 vel = vh::invoke<Vector3>(0x95BE623A0D24F67Eull, v, FALSE);
        const Vector3 fwd = ENTITY::GET_ENTITY_FORWARD_VECTOR(v);
        const float norm2 = fwd.x*fwd.x + fwd.y*fwd.y;
        const float ground2 = vel.x*vel.x + vel.y*vel.y;
        if (norm2 > .01f && norm2 < 1.1f && ground2 <= (in.speed + 1.f)*(in.speed + 1.f)) {
            const float inv = 1.f / std::sqrt(norm2);
            forward = (vel.x*fwd.x + vel.y*fwd.y) * inv;
            side = (vel.x*fwd.y - vel.y*fwd.x) * inv;
            motionSample = {vel.x, vel.y, fwd.x*inv, fwd.y*inv, true};
        }
    }
    if (!stabilityOn) {
        wheelbrake::channel.cancel();
        l.escLamp = {};
        l.esc = {};
        l.escPower = {};
    }
    if (controlling) {
        if (motion || tuned) {
            in.forward = forward;
            in.side = side;
        }
        command = tuned ? session.box.tick(l.box,cfg,tuning::tune,in,sample.ratios,
                                          blocked||l.struggle.active||l.phone.active||!motionSample.valid)
                       : l.box.tick(cfg,in);
        l.gear = l.box.gear;
        const int level = cfg.jakeLevel;
        l.jake = level && (cfg.jake == 1 || (cfg.jake == 2 && l.jakeUpgrade)) && !command.disengage && l.gear > 0 &&
                 in.speed > 3.f && in.rpm > in.idle + 300.f && in.gas < .05f && !in.hand;
        if (l.jake) command.braking(std::max({command.brake, in.brake, .055f * level}));
        if (tractionOn) {
            const bool available = l.wheels.listener && motionSample.valid && l.physicalGas &&
                !l.struggle.active && !ui::textInputActive() && !ENTITY::IS_ENTITY_IN_AIR(v);
            l.traction.tick(cfg, in, l.gear, command, l.wheels.sample, sample.ecs, wheelNow, available);
        } else l.traction = {};
        float factor = (l.low ? 2.25f : 1.f) * (l.split ? sample.factor : 1.f);
        if (stabilityOn) {
            const bool suspend = blocked || command.stage || command.launched || command.assisting || command.neutral ||
                command.stall || !CAM::IS_GAMEPLAY_CAM_RENDERING() || ENTITY::IS_ENTITY_IN_AIR(v);
            stability::update(motionSample,in,wheelNow,suspend,command);
        }
        if (!apply(l.car, command, factor)) return clear("Vehicle released after validation failed");
        if (stabilityOn) stability::commit();
        l.timer.sample(in, command, l.gear);
        reason = command.stall                           ? "Stalled - select neutral"
                 : command.stage                         ? "Launch ready"
                 : !l.canShift && cfg.preset && !blocked ? "Keyboard only - no pad filter"
                                                         : "Active";
    } else {
        pads::drivingMask(0);
        reason = !driver ? "Passenger" : sample.cvt ? "CVT - telemetry only" : "Single speed - telemetry only";
        if (sample.telemetryOnly()) l.gear = std::max(1, l.gear);
    }
    if (timingHud) {
        Input road = in;
        road.forward = forward;
        road.side = side;
        l.acceleration.sample(road, command, l.gear, uint32_t(MISC::GET_GAME_TIMER()));
    } else if (l.acceleration.last) {
        l.acceleration.interrupt();
    }
    l.light.sample(cfg.hud ? cfg.launchLight : 0, in, command, l.gear);

    l.input = in;
    l.out = command;
    const bool free = controlling && command.disengage && !command.stall && command.rev >= 0;
    const float smoke = controlling ? l.exhaust.sample(cfg, in, free) : -1.f;
    const bool previewing = l.previewUntil != 0;
    const bool scheduled = l.rhythm.shouldPop(cfg, in, l.gear, command, l.jake);
    if (tuned) tuning::run(in,command,l.gear,previous!=l.gear,scheduled||previewing||l.jake,
                         l.struggle.active,motionSample,uint32_t(MISC::GET_GAME_TIMER()));
    const auto& voice=session.voice;
    tuning::sampleFuel(v, in.time);
    tuning::sampleInstruments(v, sample, in, command);
    if (controlling)
        effects(l.car, free ? in.gas : -1.f, smoke, neutralPitch(in, command));
    else
        effects(Car{}, -1.f, -1.f);
    const bool audio =
        controlling || cfg.up.on || cfg.down.on || cfg.freePops || cfg.limitPops || cfg.launchPops || cfg.jakeSound || previewing;
    const bool turbo = controlling && command.stage && cfg.launchTurbo;
    const bool keepLift = tuned && voice.keepLift(tuning::tune, in);
    // Release our previous preview token before a repeated Play press.
    soundTick((audio && !sample.telemetryOnly()) || session.listening ? l.car.ecs : 0, turbo,
              keepLift && !voice.startingLiftPreview());
    const Ms acceptedLift = tuned && voice.shot && !scheduled && !previewing ? tuning::event(l.car) : 0;
    if (tuned) tuning::liftFlames(v, l.car.ecs, keepLift, acceptedLift);
    if (previewing) {
        if (sample.telemetryOnly()) {
            l.previewUntil = 0;
            util::toast("No exhaust preview for this vehicle");
            return;
        }
        if (!emitterReady() && in.time < l.previewUntil) return;
        l.previewUntil = 0;
    }
    if ((scheduled || previewing) && !sample.telemetryOnly()) {
        bool ok = sound(l.car, previewing || l.gear != 0 || cfg.clean || command.stage);
        if (previewing && !ok) util::toast("Exhaust preview unavailable - %s", soundState());

    }
}
namespace {
uint32_t mixInk(uint32_t from, uint32_t to, float weight) {
    uint32_t color = 0;
    for (int bit = 0; bit <= 24; bit += 8) {
        const int a = (from >> bit) & 255;
        const int b = (to >> bit) & 255;
        color |= uint32_t(a + (b - a) * weight + .5f) << bit;
    }
    return color;
}
void drawTimes(const Live& l, float x, float y, float w, float light) {
    constexpr const char* labels[2][3] = {{"0-60", "0-130", "60-130"}, {"0-100", "0-200", "100-200"}};
    const auto& group = l.acceleration.units[cfg.units];
    const Ms now = l.input.time;
    const float cell = w / 3.f;
    const float low = cfg.units ? 100.f / 3.6f : 60.f * .44704f;
    const float high = cfg.units ? 200.f / 3.6f : 130.f * .44704f;
    const uint32_t active = light > 0 ? 0xffe6e1ff : ui::accent();
    ui::rect(x + w * .05f, y, w * .90f, .0009f, 0xc3d0ea36);
    for (int i = 0; i < 3; ++i) {
        const auto& value = group.times[i];
        const float cx = x + cell * (i + .5f);
        const bool running = cfg.times == 1 && value.running();
        const bool fresh = value.finished && now - value.finished < 1700 &&
                           (cfg.times != 3 || value.last == value.best);
        const float seconds = value.seconds(now, cfg.times);
        const uint32_t ink = running ? active : fresh && !light ? 0x7aeeb4ff : seconds > 0 ? 0xffffffff : 0x9ca5b9ff;
        if (i) ui::rect(x + cell * i, y + .006f, w * .0032f, .026f, 0xc3d0ea42);
        ui::text(labels[cfg.units][i], cx, y + .0095f, .012f, light ? 0xffe8e4ff : 0xc4cee2ff, 1);
        ui::text(running || seconds > 0 ? util::fmt("%.2f s", seconds) : "--.--", cx, y + .025f, .0165f, ink, 1);
        if (running) {
            const float a = i == 2 ? low : 0.f, b = i == 0 ? low : high;
            const float progress = std::clamp((l.input.speed - a) / (b - a), 0.f, 1.f);
            if (progress > .001f) ui::rect(cx - .39f * cell, y + .035f, .78f * cell * progress, .0015f, active);
        }
    }
}
// An amber slip telltale shares the tachometer's outer edge without
// resizing the panel. Keep its silhouette legible through the dim phase.
void drawSlipIcon(float left, float top, float unit, uint32_t ink) {
    auto block = [&](float u, float v, float a, float b) {
        ui::rect(left+unit*u,top+.001f*v,unit*a,.001f*b,ink);
    };
    // Small car silhouette with two slipping tyre tracks.
    block(11,7,12,2); block(9,9,3,4); block(22,9,3,4);
    block(7,13,20,5); block(9,18,4,2); block(21,18,4,2);
    for (int i=0; i<7; ++i) {
        const float dx = i<3 ? float(i) : 5.f-i;
        block(10+dx,21.f+float(i),3,1.2f); block(22+dx,21.f+float(i),3,1.2f);
    }
}
void drawESC(const Live& l, float x, float y, float h, float aspect) {
    const auto& cfg = stability::config;
    if (!cfg.enabled || cfg.monitor || !cfg.lamp || !l.escLamp.visible(l.input.time)) return;
    const bool lit = (l.input.time-l.escLamp.start)%310 < 186;
    const uint32_t ink = lit ? 0xffb02eff : 0xba7628ff;
    const float unit = .001f / aspect;
    const float top = y > .045f ? y-.034f : y+h;
    ui::rect(x,top,unit*80,.034f,0x15120bf8);
    ui::rect(x,top,unit*80,.0016f,ink);
    drawSlipIcon(x,top,unit,ink);
    ui::text("ESC",x+unit*34,top+.0175f,.016f,ink,0);
}
void drawTCS(const Live& l, float x, float y, float w, float h, float aspect) {
    const auto& t = l.traction;
    if (!cfg.asrLamp || !t.active() || l.input.time < t.blink) return;
    const bool lit = (l.input.time - t.blink) % 310 < 186;
    const uint32_t ink = lit ? 0xffb02eff : 0xba7628ff;
    const float unit = .001f / aspect;
    const bool showCut = cfg.asrLamp == 2;
    const float width = unit*(showCut ? 128.f : 80.f);
    const float top = y > .045f ? y-.034f : y+h;
    const float left = x + w - width;
    ui::rect(left,top,width,.034f,0x15120bf8);
    ui::rect(left,top,width,.0016f,ink);
    drawSlipIcon(left,top,unit,ink);
    ui::text("TCS",left+unit*34,top+.0175f,.016f,ink,0);
    if (showCut) cluster::fit(util::fmt("-%d%%",int(t.cut*100.f+.5f)),left+width-unit*7,top+.0175f,
                              .0145f,0xffddb0ff,2,unit*43);
}
void drawWheelMonitor(const Live& l, float x, float y, float w, float h, float aspect) {
    const auto& d = l.wheels;
    const auto& s = d.sample;
    const float k = cfg.units ? 3.6f : 2.2369363f;
    const bool liveNow = d.live && d.listener;
    const int count = liveNow ? std::clamp(s.count,4,8) : 4;
    const uint32_t paper = 0xf0f6ffff, dim = 0xa5b7caff, teal = 0x66e4ceff, orange = 0xffb566ff;
    const float width = std::min(.363f / aspect, .425f);
    const float left = cfg.layout == 1 ? .5f - .5f * width : std::max(.008f,x + w - width);
    const float room = std::max(y - .052f, .948f - (y+h));
    const float row = std::min(.022f,room / (count + 9.6f));
    if (row < .013f) return;
    const float height = row * (count + 9.6f);
    const auto& assist = stability::config;
    const float gap = ((cfg.asrLamp && cfg.asrMode) || (assist.enabled && assist.lamp)) ? .040f : .006f;
    const float top = y > height + gap + .008f ? y - height - gap : y + h + gap;
    ui::rect(left,top,width,height,0x080f1bee);
    ui::rect(left,top,width,.0017f, liveNow ? teal : orange);
    auto text = [&](float u, float v, const std::string& msg, uint32_t ink, int align, float size=.64f, float roomX=.45f) {
        cluster::fit(msg, left+width*u, top+row*v, row*size, ink, align, width*roomX);
    };
    auto num = [](float val, const char* fmt="%.1f") {
        return std::isfinite(val) ? util::fmt(fmt,val) : std::string("--");
    };
    auto raw = [&](float val, const char* fmt="%.1f") { return num(liveNow ? val : wheeldata::na,fmt); };
    const bool extra = liveNow && d.diff > 1.5f && l.input.gas > .05f;
    using i18n::tr;
    const bool esc = assist.enabled && assist.panel;
    const auto& ctrl = l.esc;
    const bool recent = esc && l.escTime && l.input.time>=l.escTime && l.input.time-l.escTime < 1200;
    const unsigned highlight = esc ? ctrl.out.wheel : 0;
    text(.035f,.77f,esc ? (assist.monitor ? "ESC / "+tr("Preview") : "ESC") : tr("Wheels"),
         highlight ? orange : paper,0,.7f,.36f);
    text(.965f,.77f,tr(esc ? stability::status() : liveNow ? tractionStatus() : d.listener ? "Waiting for wheels" : "No signal"),
         liveNow ? teal : orange,2,.64f,.55f);
    auto cell = [&](int i, const std::string& title, float v, uint32_t ink) {
        const float u = (float(i)+.5f)/3.f;
        text(u,1.9f,title,dim,1,.57f,.30f);
        text(u,3.f,num(v),ink,1,.92f,.30f);
    };
    const char* units = cfg.units ? "km/h" : "mph";
    cell(0,tr("Vehicle")+" "+units,l.input.speed*k,paper);
    if (esc) {
        cell(1,tr("Yaw rate")+" °/s",ctrl.tracking ? ctrl.yaw : wheeldata::na,teal);
        cell(2,tr("Slide angle")+" °",ctrl.tracking ? ctrl.drift : wheeldata::na,highlight ? orange : paper);
        text(.035f,4.14f,tr("Steering")+util::fmt(" %+.0f%%",l.steer*100.f),dim,0,.64f,.39f);
        text(.965f,4.14f,recent ? stability::lastAction() : tr("Last Correction")+" --",recent ? orange : dim,2,.64f,.52f);
    } else {
        cell(1,tr("Drivetrain"),liveNow ? d.driveSpeed*k : wheeldata::na,teal);
        cell(2,tr("Difference"),liveNow ? d.diff*k : wheeldata::na,extra ? orange : paper);
        text(.035f,4.14f,tr("Peak (2 s)")+"  "+raw(d.high*k),orange,0);
        text(.965f,4.14f,tr("Wheel slip")+"  "+raw(d.slip,"%.0f")+" %",extra ? orange : dim,2);
    }
    ui::rect(left+.03f*width,top+row*4.8f,.94f*width,.0008f,0x374458ff);
    text(.035f,5.43f,tr("Wheel"),dim,0,.56f,.13f);
    text(.337f,5.43f,units,dim,2,.56f,.16f);
    text(.543f,5.43f,"rad/s",dim,2,.56f,.19f);
    text(.728f,5.43f,esc ? tr("Slip")+" %" : tr("Radius"),dim,2,.56f,.17f);
    text(.964f,5.43f,esc ? tr(assist.monitor ? "Preview" : "Target") : tr("Slip")+" %",dim,2,.56f,.215f);
    for (int i=0;i<count;++i) {
        const auto& wheel = s.wheels[i];
        const float v = 6.45f + i;
        const bool active = liveNow && wheel.used;
        const bool ahead = liveNow && std::abs(d.wheelSpeed[i])-std::abs(s.along)>1.5f;
        const bool selected = (highlight & (1u << i)) != 0;
        const auto ink = selected ? orange : active ? teal : paper;
        if (selected) ui::rect(left+.018f*width,top+row*(v-.46f),width*.964f,row*.92f,0xe765212b);
        text(.035f,v,util::fmt("%d%s",i+1,active ? " +" : ""),ink,0);
        text(.337f,v,raw(d.wheelSpeed[i]*k), ahead ? orange : ink,2);
        text(.543f,v,raw(wheel.omega),paper,2);
        if (esc) {
            const float ref = i<2 && l.escForward>0.f ? l.escForward : l.input.speed;
            text(.728f,v,raw(wheelbrake::measuredSlip(ref,d.wheelSpeed[i])),selected ? orange : dim,2);
            text(.964f,v,selected ? util::fmt("%d%%",ctrl.out.slip) : "-",selected ? orange : dim,2);
        } else {
            text(.728f,v,raw(wheel.radius,"%.3f"),dim,2);
            text(.964f,v,raw(wheelbrake::measuredSlip(l.input.speed,d.wheelSpeed[i])),dim,2);
        }
    }
    const float bt = count + 6.f;
    ui::rect(left+.03f*width,top+row*(bt-.03f),.94f*width,.0008f,0x374458ff);
    text(.035f,bt+.66f,esc ? tr("+ left / - right") : tr("Ground speed")+"  "+raw(s.along*k),dim,0);
    text(.965f,bt+.66f,tr("Fastest wheel")+"  "+raw(d.rawMax*k),teal,2);
    const auto& t = l.traction;
    const bool ready = liveNow && t.reading.driven;
    text(.035f,bt+1.66f,tr("TCS difference")+"  "+num(ready ? t.reading.spin*k : wheeldata::na),teal,0);
    text(.965f,bt+1.66f,tr("Tolerance")+"  "+num(ready ? asr::allowance(t.setup,t.reading.road)*k : wheeldata::na),paper,2);
    if (esc && assist.power) {
        const float delta = l.escPower.applied;
        text(.035f,bt+2.86f,"ESC "+tr("Throttle")+util::fmt(" -%.0f%%",delta*100.f),delta>.005f ? orange : dim,0,.62f,.39f);
    } else text(.035f,bt+2.86f,tr("+ driven wheel"),dim,0,.56f,.39f);
    text(.965f,bt+2.86f,tr("Throttle")+util::fmt(" %.0f%%   ",l.input.gas*100.f)+
         tr("Brake")+util::fmt(" %.0f%%",l.input.brake*100.f),dim,2,.56f,.52f);
}
} // namespace
bool draw() {
    auto& l = live;
    if (!cfg.enabled || !cfg.hud || !l.have || ui::hidden() || (!l.driver && !cfg.passenger)) {
        panel::idle();
        return false;
    }
    // Keep the live panel visible while browsing Kerosene or editing a setting.
    // Game pause and map input still take priority over the trainer.
    const bool map = ui::keyDown(VK_ESCAPE) || ui::keyDown(VK_GAMEPAD_MENU) ||
                     PAD::IS_CONTROL_PRESSED(0, util::joaat("INPUT_FRONTEND_PAUSE")) ||
                     PAD::IS_CONTROL_PRESSED(0, util::joaat("INPUT_MAP"));
    const bool gameplay = CAM::IS_GAMEPLAY_CAM_RENDERING() && !CAM::IS_SCREEN_FADING_OUT() && !CAM::IS_SCREEN_FADING_IN();
    if (!l.visibility.visible(l.input.time, uint32_t(MISC::GET_GAME_TIMER()), map, gameplay)) {
        panel::idle();
        return true; // Still owns the slot. Don't draw the other speedometer here.
    }
    const float a = ui::winAspect();
    if (!std::isfinite(a) || a < .25f) {
        panel::idle();
        return true;
    }
    const float baseH = cluster::height(cfg.hudStyle);
    const float normalH = baseH + (cfg.times ? .038f : 0.f);
    const float w = .252f / a, h = normalH+tuning::height();
    const float x = cfg.layout == 1 ? .5f - w * .5f : 1 - w - .033f / a;
    const float y = cfg.layout == 2 ? .051f : .93f - h;
    const float rpm = l.out.rev >= 0 ? l.out.rev : l.input.rpm;
    const float f = std::clamp(rpm / std::max(l.input.redline, 1.f), 0.f, 1.f);
    const float light = l.light.intensity(cfg.launchLight, l.input.time);
    const uint32_t accent = light ? 0xfff0eaff : l.out.stall ? 0xff594aff : l.out.stage ? 0xffbd4bff : ui::accent();
    std::string gear;
    if (l.car.telemetryOnly())
        gear = "D";
    else if (l.driver && cfg.mode && (!cfg.showGear || l.box.selector < Drive))
        gear = letter(l.box.selector);
    else if (l.gear <= 0)
        gear = l.gear < 0 ? "R" : "N";
    else
        gear = util::fmt("%s%d%s", l.low ? "L" : "", l.gear, l.split ? "+" : "");
    const int speed = int(l.input.speed * (cfg.units ? 3.6f : 2.236936f) + .5f);
    const uint32_t edge = light ? mixInk(0x932e35da, 0xff6952ff, light) : accent;
    ui::rect(x, y, w, h, light ? mixInk(0x080a11dc, 0xa20d21f7, light) : 0x080a11dc);
    ui::rect(x, y, w, .002f, edge);
    if (light) {
        const float line = .00135f / a;
        ui::rect(x, y, line, h, edge);
        ui::rect(x + w - line, y, line, h, edge);
        ui::rect(x, y + h - .00135f, w, .00135f, edge);
    }
    const char* mode = !l.driver     ? "PASS"
             : l.out.stall ? "STALL"
             : light && l.out.stage ? "READY"
             : l.out.stage || light ? "LAUNCH"
             : l.jake      ? "JAKE"
             : cfg.mode && l.box.selector == Second ? "MAX 2"
             : cfg.mode && l.box.selector == First  ? "MAX 1"
             : cfg.mode    ? "AUTO"
                           : "MANUAL";
    const uint32_t shiftInk = light ? mixInk(0xff463dff, 0xffefdbff, light) : 0;
    cluster::header(x, y, w, cfg.hudStyle, gear, mode, speed, cfg.units ? "km/h" : "mph", rpm, f, accent, shiftInk);
    if (cfg.times) drawTimes(l, x, y + baseH - .002f, w, light);
    if (tuning::active() && tuning::tune.lamp && !l.out.disengage && l.gear>0 && l.gear<l.input.top &&
        l.input.rpm>=.01f*tuning::tune.flashPct*l.input.redline)
        ui::rect(x,y,w,.0045f,0xff4846ff);
    if (h>normalH) tuning::draw(x,y+normalH,w);
    if (l.driver && !l.car.telemetryOnly()) {
        if (cfg.wheelPanel ||
            (stability::config.enabled && stability::config.panel)) drawWheelMonitor(l,x,y,w,h,a);
        drawESC(l,x,y,h,a);
        if (cfg.asrMode) drawTCS(l,x,y,w,h,a);
    }
    panel::publish(x, y, w, h);
    return true;
}
} // namespace drive
