// Kerosene - Handling Tuner (0.15.0, Vehicle > Performance > Handling Tuner): how the car you drive handles, kept per model.
//
// Each slider is a percentage of what the car has by itself, so one setup works on a truck and a sports car. ViceHook sets
// them on this one car (vehicleHandlingSet): the others of its model stay as they are. They go through the undo list
// (undo.h) like an addon's, as ViceHook can only reset a whole car, and both can be on the same one.
//
// Grip is the row that was on Performance (0.11.0). Below 100% it's the tires' own. Above it's the downforce of before
// (vehicles.cpp, downforce): more grip on the tires themselves tips a car over, and pressing it down doesn't.
//
// One car at a time: it stays on when you get out, and goes off when you drive another. UI fiber.
#include "kerosene.h"
#include "handling_tune.h"
#include "undo.h"
#include "vhx.h"

#include <algorithm>
#include <map>

namespace vtuner {
namespace {
using tune::Tune;
constexpr const char* kHeader =
    "# Aerosine's Handling Tuner (Vehicle > Performance > Handling Tuner), one line per vehicle model:\n"
    "# car.<model key>=<name>|weight,grip,brakes,steering,handbrake,gears  in percent, 100 is stock. on=0: Use My Handling is off\n";
struct Kept { std::string name; Tune tune; };
std::map<uint64_t, Kept> g_kept;
bool g_loaded = false, g_on = true;
Tune g_now;            // what the page shows: the car's
int g_setup = 0, g_setupWas = 0;
Vehicle g_car;         // the last one you drove
uint64_t g_model = 0;
bool g_driving = false;  // and you're in it now
int g_tries = 0;         // left, when some of it didn't take
double g_retry = 0, g_look = 0;

std::wstring path() { return util::dataDir() + L"vehicle_tunes.ini"; }
void load() {
    if (g_loaded) return;
    g_loaded = true;
    util::Ini ini;
    ini.load(path());
    g_on = ini.geti("on", 1) != 0;
    for (const auto& kv : ini.kv) {
        if (kv.first.compare(0, 4, "car.")) continue;
        const uint64_t key = strtoull(kv.first.c_str() + 4, nullptr, 16);
        const size_t bar = kv.second.rfind('|');
        if (!key || bar == std::string::npos) continue;
        const Tune t = tune::read(kv.second.substr(bar + 1));
        if (!t.stock()) g_kept[key] = {kv.second.substr(0, bar), t};
    }
}
void write() {
    load();
    util::Ini ini;
    ini.seti("on", g_on);
    for (const auto& k : g_kept) ini.set(util::fmt("car.%016llX", (unsigned long long)k.first), k.second.name + "|" + tune::write(k.second.tune));
    ini.saveSoon(path(), kHeader);
}
std::string nameOf(uint64_t key) {
    const models::Model* m = models::find(models::VEHICLES, key);
    return m ? models::vehicleName(*m) : util::fmt("0x%016llX", (unsigned long long)key);
}

bool ready() { return vhx::ready(vhx::Feature::Handling); }
void takeOff() {
    if (g_car.valid()) undo::unsetAll(undo::kKerosene, undo::handling(g_car, VH_HANDLING_MASS));  // it goes by the car
}
bool field(uint32_t hash, int percent, float low, float high) {
    const undo::Key k = undo::handling(g_car, hash);
    if (percent == 100) return undo::unset(undo::kKerosene, k), true;
    float own = 0;
    if (!undo::own(k, &own) && !(vhx::calls().vehicleHandlingGet(g_car, hash, &own) && std::isfinite(own))) return false;
    undo::Value v;
    v.f[0] = tune::value(own, percent, low, high);
    return undo::same(undo::kKerosene, k, v) || undo::set(undo::kKerosene, k, v);
}
int apply() {  // how many didn't take
    if (!g_on || g_now.stock()) return takeOff(), 0;
    int no = 0;
    const int* p = g_now.v;
    no += !field(VH_HANDLING_MASS, p[tune::Weight], 10.f, 500000.f);
    no += !field(VH_HANDLING_GRIP, std::min(100, p[tune::Grip]), 0.01f, 9.f);
    no += !field(VH_HANDLING_BRAKE_FORCE, p[tune::Brakes], 0.01f, 9.f);
    no += !field(VH_HANDLING_STEERING_LOCK, p[tune::Steering], 0.01f, 1.5f);
    no += !field(VH_HANDLING_HANDBRAKE_FORCE, p[tune::Handbrake], 0.01f, 9.f);
    float gears = 0;
    if (vhx::calls().vehicleHandlingGet(g_car, VH_HANDLING_GEAR_COUNT, &gears) && gears > 1.f)
        for (int g = 1; g < std::min(16, int(gears)); ++g) no += !field(VH_HANDLING_GEAR_RATIO(g), p[tune::Gears], 0.05f, 50.f);  // 0 is reverse
    else no += p[tune::Gears] != 100;
    return no;
}
void put(const char* why) {
    if (!ready() || !game::exists(g_car)) return;
    const int no = apply();
    g_tries = no && !g_tries ? 6 : g_tries;
    g_retry = util::now() + 0.5;
    if (why) util::log("handling tuner: %s (%s): %s%s, %d refused", nameOf(g_model).c_str(), why, tune::write(g_now).c_str(), g_on ? "" : ", off", no);
}
void sync() { g_setup = g_setupWas = tune::setupOf(g_now); }

void changed(const char* why = nullptr) {
    if (!g_driving) {
        const auto k = g_kept.find(g_model);
        g_now = k == g_kept.end() ? Tune{} : k->second.tune;
        sync();
        return util::notify("Get in the driver's seat of a road vehicle first");
    }
    if (!g_now.stock()) g_on = true;  // whoever moves a slider wants to feel it
    sync();
    if (g_now.stock()) g_kept.erase(g_model);
    else g_kept[g_model] = {nameOf(g_model), g_now};
    write();
    g_tries = 0;
    put(why);
}
}  // namespace

float grip(const Vehicle& v) { return g_on && g_driving && v == g_car ? std::max(1.f, float(g_now.v[tune::Grip]) / 100.f) : 1.f; }

void save() { write(); }

void off() {  // Turn Everything Off, Reset Kerosene, Unload Kerosene. What you set stays kept
    load();
    g_on = false;
    g_tries = 0;
    takeOff();
}

void tick(double now, const Vehicle& v, bool road) {
    if (now >= g_look || v != g_car) {
        g_look = now + 0.2;
        load();
        g_driving = v.valid() && road && VEHICLE::GET_PED_IN_VEHICLE_SEAT(v, -1) == game::me();
        if (g_driving && v != g_car) {
            takeOff();
            g_car = v;
            g_model = game::modelOf(v);
            const auto k = g_kept.find(g_model);
            g_now = k == g_kept.end() ? Tune{} : k->second.tune;
            sync();
            g_tries = 0;
            if (!g_now.stock()) put("got in");
            if (remember::hadGrip()) util::notify("Grip is in Vehicle > Performance > Handling Tuner now, set for each vehicle");
        }
    }
    if (g_tries && now >= g_retry) {
        if (!game::exists(g_car)) g_tries = 0;
        else if (--g_tries, !apply()) g_tries = 0;
        else if (!g_tries) put("some of it doesn't take on this car"), g_tries = 0;
        g_retry = now + 0.5;
    }
}

std::string status() { return g_driving && g_on && !g_now.stock() ? i18n::tr(g_setup == tune::kCustom ? "Custom" : tune::kSetups[g_setup].name) : std::string(); }

int buildMenu() {
    const int id = ui::create("Handling Tuner");
    const std::string why = vhx::why(vhx::Feature::Handling);
    std::vector<std::string> setups;
    for (const tune::Setup& s : tune::kSetups) setups.emplace_back(s.name);
    setups.emplace_back("Custom");
    ui::Menu& m = ui::get(id);
    m.info("Vehicle", "The model these sliders are for. What you set is kept for every one of it that you drive; cars that others drive stay as they are.",
           [] { return g_driving ? nameOf(g_model) : i18n::tr("Get in a vehicle"); })
        .list("Setup", &g_setup, setups, "Ready-made: Drift slides, Grip sticks to the road, Heavy is a truck. Stock is the car as it comes. Move a slider to make your own.", [] {
            g_now = tune::kSetups[tune::pickSetup(g_setupWas, g_setup)].tune;
            changed("setup");
        })
        .noSave().markNew("0.15.0").offIf(why);
    const auto slider = [&](const char* label, int part, const char* desc) -> ui::Menu& {
        const tune::Range r = tune::kRange[part];
        return m.integer(label, &g_now.v[part], part == tune::Grip && !ready() ? 100 : r.low, r.high, r.step, "%d%%", desc, [] { changed(); }).noSave().markNew("0.15.0");
    };
    slider("Weight", tune::Weight, "Heavier pulls away slower and pushes other cars aside. 100% is stock.").offIf(why);
    slider("Grip", tune::Grip, "Less makes the car slide. More presses it onto the road, growing with speed, with less rolling over; 300% works well.");
    slider("Brakes", tune::Brakes, "How hard the brakes bite. Brake Power on the Performance page comes on top.").offIf(why);
    slider("Steering", tune::Steering, "How far the front wheels turn.").offIf(why);
    slider("Handbrake", tune::Handbrake, "How hard the handbrake locks the wheels.").offIf(why);
    slider("Gears", tune::Gears, "Higher pulls harder and runs out of revs sooner. Lower is slower off the line.").offIf(why);
    m.action("Reset This Vehicle", "Every slider back to 100%: the normal car again.", [] {
        g_now = Tune{};
        changed("reset");
        if (g_driving) util::notify("Handling back to stock");
    }).markNew("0.15.0");
    m.toggle("Use My Handling", &g_on, "Off: every vehicle drives as it comes, and what you set stays saved.", [] { write(); g_tries = 0; put("switched"); }).noSave().markNew("0.15.0");
    return id;
}
}  // namespace vtuner
