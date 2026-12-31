// Kerosene - how the game rates a car (its speed, handling, acceleration and brakes, on asphalt and off it), and which parts rate best
// together: for the full upgrades of Mod Shop Anywhere's Extras tab (modshop_upgrade.cpp).
//
// The game's mod shops ask for the rating with a native that answers later; the routine behind it (build 1.0.2.1) drives the car on paper
// with the parts it has on: top speed, cornering, the quarter mile and braking, each then put on a scale of about 0 to 1000. Kerosene
// fills in its own request and calls it once each time the car's parts change, under SEH, both routines' first bytes checked.
//
// The game can't rate a part that isn't on the car, so the choice is made with estimates: perf_parts.inc has what each part does to those
// four figures, measured with the same routine on several cars.
#include "kerosene.h"
#include "allround.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include <algorithm>
#include <cmath>
#include <cstring>

namespace vperf {
namespace {
// Off-road the game brakes from 40 mph. A car on road tires may never get there and has no braking time then (the game
// says inf): this many seconds stand for that, no point of braking left.
constexpr float kNever = 120.f, kBrakeFrom = 17.9f, kBrakeDirt = 1.87f;  // the last: what most cars take off-road
struct Effect { uint32_t item, slot; float at13[8], perSecond[8], durability; };  // ln(ratio) of top, corner, quarter, brake on asphalt, then off it
const Effect kEffects[] = {
#include "perf_parts.inc"
    {0, 0, {}, {}, 0}};
const Effect* effectOf(uint32_t item) {
    static std::unordered_map<uint32_t, const Effect*> s_by;
    if (s_by.empty())
        for (const Effect& e : kEffects) s_by[e.item] = &e;
    const auto it = s_by.find(item);
    return item && it != s_by.end() ? it->second : nullptr;
}
#ifdef _WIN32
constexpr uint64_t kInitRva = 0x0582FD40;  // (request, vehicle, 0 road / 1 off-road, byte, byte): fills the request in
constexpr uint64_t kRunRva = 0x00D95960;   // (request) -> done; false: more to do, call again next frame
const uint8_t kInitSig[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x41, 0xBA, 0xFF, 0xFF, 0x01, 0x00};
const uint8_t kRunSig[] = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53,
                           0x48, 0x81, 0xEC, 0xB8, 0x02, 0x00, 0x00, 0xC5};
using InitFn = void*(__fastcall*)(void*, uint64_t, uint32_t, uint8_t, char);
using RunFn = bool(__fastcall*)(void*);
int g_ok = 0;  // 0 unchecked, 1 usable, -1 not (another build, or a fault: never again this session)
bool usable() {
    if (g_ok) return g_ok > 0;
    g_ok = -1;
    if (getGameVersion() != KEROSENE_GAME_BUILD) return false;
    const uint8_t* base = reinterpret_cast<const uint8_t*>(getGameBase());
    __try {
        if (base && !memcmp(base + kInitRva, kInitSig, sizeof kInitSig) && !memcmp(base + kRunRva, kRunSig, sizeof kRunSig)) g_ok = 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
    }
    if (g_ok < 0) util::log("performance: the game's rating routine isn't where 1.0.2.1 has it: no rated full upgrade");
    return g_ok > 0;
}
// The request, kept from frame to frame: the game works on it a bit each frame, as its own list of them does.
alignas(32) uint32_t g_request[0x40];  // the game's is 0x8C bytes
// 1 rated, 0 not yet, -1 can't. No C++ objects in here (__try can't unwind them).
int run(uint64_t vehicle, bool fresh, Rating* out, bool dirt) {
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    __try {
        if (fresh) {
            memset(g_request, 0, sizeof g_request);
            reinterpret_cast<InitFn>(base + kInitRva)(g_request, vehicle, dirt ? 1 : 0, 0, 0);
        }
        if (!reinterpret_cast<RunFn>(base + kRunRva)(g_request)) return 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_ok = -1;
        util::log("performance: the game's rating routine faulted: off for this session");
        return -1;
    }
    memcpy(&out->overall, g_request + 2, 5 * sizeof(float));
    memcpy(&out->durability, g_request + 7, sizeof(float));
    out->durability *= 1000.f;  // the game holds it as 0 to 1
    memcpy(&out->top, g_request + 8, 7 * sizeof(float));
    if (!(out->brake < kNever)) out->brake = kNever;
    return 1;
}
#endif

// The game's scales, on asphalt and off it, from the four figures.
float sane(float v) { return std::isfinite(v) ? v : 0.f; }
float speedOf(float top, bool dirt) {
    return dirt ? 1285.f / (std::pow(1.077f, 43.f - top) + 1.f) - 47.f : 1280.f / (std::pow(1.05f, 56.f - top) + 1.f) - 67.f;
}
float handlingOf(float corner, bool dirt) {
    return dirt ? 1620.f / (std::pow(1.069f, 26.f - corner) + 1.f) - 234.f : 1600.f / (std::pow(1.047f, 57.f - corner) + 1.f) - 100.f;
}
float accelerationOf(float quarter, bool dirt) {
    return dirt ? 1350.f / (std::pow(0.82f, 15.f - quarter) + 1.f) : 1450.f / (std::pow(0.82f, 12.f - quarter) + 1.f);
}

Ratings g_now;
bool g_have = false, g_failed = false;
Vehicle g_car;
double g_wanted = -10, g_next = 0;
Ratings g_last;
int g_tries = 0;     // results so far for the parts g_parts (-1: the one more look)
double g_again = 0;           // when to look once more (0: not)
size_t g_parts = 0;
size_t g_sig = 0, g_running = 0;  // the parts the figures are of, and those the request at work was made with (0: none)
int g_frames = 0;
}  // namespace

bool rate(const Vehicle& v, bool fresh, Rating* out, bool dirt) {
#ifdef _WIN32
    vmods::Info in;
    if (!usable() || !game::exists(v) || !vmods::inspect(Entity(v), &in) || !in.vehicle) return false;
    return run(in.vehicle, fresh, out, dirt) == 1 && std::isfinite(out->overall) && out->overall > 0.f && out->top > 0.f;
#else
    (void)v; (void)fresh; (void)out; (void)dirt;
    return false;
#endif
}
bool rate(const Vehicle& v, bool fresh, Ratings* out) {
    static bool s_dirt = false, s_new = true;  // which of the two is at work, and whether it's still to be asked for
    static Rating s_road;
    if (fresh) s_dirt = false, s_new = true;
    const bool first = s_new;
    s_new = false;
    Rating r;
    if (!rate(v, first, &r, s_dirt)) return false;
    s_new = true;
    if (!s_dirt) {
        s_road = r;
        s_dirt = true;
        return false;
    }
    s_dirt = false;
    out->road = s_road;
    out->dirt = r;
    return true;
}
bool same(const Rating& a, const Rating& b) {
    return std::fabs(a.top - b.top) < 0.001f && std::fabs(a.corner - b.corner) < 0.001f && std::fabs(a.quarter - b.quarter) < 0.001f &&
           std::fabs(a.brake - b.brake) < 0.001f && std::fabs(a.durability - b.durability) < 0.01f;
}

// The figures moved by these ln(ratio)s, and the scales with them.
static Rating moved(const Rating& now, const float ln[4], bool dirt) {
    Rating r = now;
    r.top = now.top * std::exp(ln[0]);
    r.corner = now.corner * std::exp(ln[1]);
    r.quarter = now.quarter * std::exp(ln[2]);
    r.brake = dirt && r.top < kBrakeFrom ? kNever : (now.brake < kNever ? now.brake : kBrakeDirt) * std::exp(ln[3]);
    // by how much the scale moves: a car the game corrects by hand keeps its correction
    r.speed = std::max(10.f, now.speed + sane(speedOf(r.top, dirt) - speedOf(now.top, dirt)));
    r.handling = std::max(10.f, now.handling + sane(handlingOf(r.corner, dirt) - handlingOf(now.corner, dirt)));
    r.acceleration = std::max(10.f, now.acceleration + sane(accelerationOf(r.quarter, dirt) - accelerationOf(now.quarter, dirt)));
    r.brakes = std::max(10.f, now.brakes * sane(now.brake / std::max(0.01f, r.brake)));
    r.overall = now.overall + 0.21f * (r.speed - now.speed) + 0.38f * (r.handling - now.handling) +
                0.40f * (r.acceleration - now.acceleration) + 0.01f * (r.brakes - now.brakes);
    return r;
}

const std::vector<uint32_t>& slots() {
    static std::vector<uint32_t> s_slots;
    if (s_slots.empty())
        for (const Effect& e : kEffects)
            if (e.item && std::find(s_slots.begin(), s_slots.end(), e.slot) == s_slots.end()) s_slots.push_back(e.slot);
    return s_slots;
}
bool measured(uint32_t item) { return effectOf(item) != nullptr; }
std::vector<uint32_t> partsOf(uint32_t slot) {
    std::vector<uint32_t> out;
    for (const Effect& e : kEffects)
        if (e.item && e.slot == slot && measured(e.item)) out.push_back(e.item);
    return out;
}
void want() { g_wanted = util::now(); }
bool ready(const Vehicle& v) { return g_have && !g_failed && g_car == v && g_sig == (vshop::partsSignature(v) | 1); }

std::map<uint32_t, uint32_t> allround(const std::vector<Choice>& choices, Goal goal) {
    std::map<uint32_t, uint32_t> out;
    if (!g_have) return out;
    // The grip is the all-round one for each goal: the few that rate a little higher on one surface lose nearly everything on the other,
    // and by less than the estimate can be off (a Jugular on asphalt: 783 instead of 862).
    constexpr uint32_t kGrip = 0x40665BB5;
    uint32_t grip = 0;
    if (goal != Goal::Both) {
        const auto both = allround(choices, Goal::Both);
        if (const auto at = both.find(kGrip); at != both.end()) grip = at->second;
    }
    const float t = std::clamp(g_now.road.quarter, 9.f, 20.f) - 13.f;
    auto effect = [t](uint32_t item) {
        ::allround::Effect x{};
        if (const Effect* e = effectOf(item))
            for (size_t i = 0; i < x.size(); ++i) x[i] = e->at13[i] + e->perSecond[i] * t;
        return x;
    };
    auto hard = [](uint32_t item) { const Effect* e = effectOf(item); return e ? e->durability : 0.f; };
    std::vector<::allround::Slot> slots;
    for (const Choice& c : choices) {
        // armour does nothing to the driving: the toughest, never a weaker one
        uint32_t tough = c.in;
        for (uint32_t item : c.from)
            if (hard(item) > hard(tough)) tough = item;
        if (hard(tough) > 0.f) {
            if (tough != c.in) out[c.slot] = tough;
            continue;
        }
        const ::allround::Effect in = effect(c.in);
        ::allround::Slot s;
        s.slot = c.slot;
        const bool fixed = grip && c.slot == kGrip;
        if (!fixed) s.options.push_back({c.in, {}});
        for (uint32_t item : c.from) {
            if (fixed && item != grip) continue;
            ::allround::Effect x = effect(item);
            for (size_t i = 0; i < x.size(); ++i) x[i] -= in[i];
            if (item != c.in || fixed) s.options.push_back({item, x});
        }
        slots.push_back(std::move(s));
    }
    const Ratings now = g_now;
    auto then = [&now](const ::allround::Effect& x) { return Ratings{moved(now.road, x.data(), false), moved(now.dirt, x.data() + 4, true)}; };
    const std::vector<size_t> at = ::allround::pick(slots, [&then, goal](const ::allround::Effect& x) {
        const Ratings r = then(x);
        // for one of them, the other only decides between equals
        const double road = goal == Goal::Dirt ? 0.02 : 1.0, dirt = goal == Goal::Road ? 0.02 : 1.0;
        return road * double(r.road.overall) + dirt * double(r.dirt.overall);
    });
    ::allround::Effect sum{};
    for (size_t s = 0; s < slots.size(); ++s) {
        const ::allround::Option& o = slots[s].options[at[s]];
        for (size_t i = 0; i < sum.size(); ++i) sum[i] += o.effect[i];
        if (o.item) out[slots[s].slot] = o.item;
    }
    const Ratings r = then(sum);
    util::log("performance: best %s parts in %zu slots: rating %.0f to about %.0f on asphalt, %.0f to about %.0f off it",
              goal == Goal::Road ? "road" : goal == Goal::Dirt ? "off-road" : "all-round", slots.size(),
              now.road.overall, r.road.overall, now.dirt.overall, r.dirt.overall);
    return out;
}

// Every frame, script fiber. The car is only rated while somebody wants it: when it changes or its parts do.
// Right after a part went on the game still rates half of the old car, so two results in a row have to agree, and it's
// looked at once more a second later.
void tick(double now) {
    if (now - g_wanted > 0.5 || now < g_next) return;
    const Vehicle v = game::vehicle();
    if (v != g_car) {
        g_car = v;
        g_have = g_failed = false;
        g_sig = g_running = g_parts = 0;
    }
    if (g_failed || !game::exists(v)) return;
    const size_t sig = vshop::partsSignature(v) | 1;
    if (g_have && sig == g_sig) {
        if (!g_again || now < g_again) {
            g_next = now + 0.1;
            return;
        }
        g_again = 0;
        g_sig = 0;
        g_tries = -1;  // no further look after this one
    }
    if (sig != g_parts) {
        g_parts = sig;
        g_tries = 0;
        g_running = 0;
    }
    const bool fresh = sig != g_running;
    if (fresh) g_running = sig, g_frames = 0;
    Ratings r;
    if (rate(v, fresh, &r)) {
        g_running = 0;
        const bool look = g_tries < 0;
        const bool again = same(r.road, g_last.road) && same(r.dirt, g_last.dirt);
        const bool done = look ? again : (g_tries > 0 && again) || g_tries >= 8;
        g_last = r;
        g_tries = look ? 1 : g_tries + 1;
        if (!done && g_have) {
            g_next = now + 0.1;
            return;
        }
        g_now = r;
        g_have = true;
        if (done) {
            g_sig = sig;
            g_again = look ? 0 : now + 1.0;
        }
    } else {
#ifdef _WIN32
        if (g_ok < 0) g_failed = true;
#endif
        if (++g_frames > 600) g_running = 0, g_next = now + 2.0;  // the car isn't ready: asked again later
    }
}
}  // namespace vperf
