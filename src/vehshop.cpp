// Kerosene - Mod Shop and Wheels & Tires (0.11.1): every slot the vehicle you're in has, every part the game lists for
// it, the parts its other kits carry, and every part in the game for a slot.
//
// The base is Gamen0ut's pull request #133 (issue #128 by fraustiz; see release/THIRD-PARTY.txt): the game lists a
// car's slots (vmods::slotList) and the parts each slot accepts (vmods::slotParts). #133 used ten slots with numbered
// parts and fitted "the last listed" as the best everywhere, body parts included. Here:
//   - every slot the car has, grouped as a mod shop groups them (Performance, Body, Wheels & Tires, Paint & Wraps,
//     Lights, Windows & Interior, Police & Emergency, Plates, Advanced), named from the game files: a slot's hash is
//     joaat of its name in _common/modtypes, a part's name is the catalog's English name (data\vehicle_parts.txt,
//     tools/re/gen_vehicle_data.py);
//   - Full Upgrade changes performance only (engine, brakes, gearbox, suspension, intake, engine parts), and picks the
//     highest "Stage" / "Level" by name, the last listed only when the names don't say; the looks stay;
//   - Back to Stock puts back every slot Kerosene changed on that car (the last six cars are remembered);
//   - Parts for This Vehicle: the parts its other kits' presets carry (police bars, service liveries...: about 333 a model,
//     data\vehicle_model_parts.txt), and Every Part in the Game for that slot (the game's mod item catalog). Those aren't
//     in the car's kit, so the fit native refuses them: they go on with the game's own add routine (no kit check,
//     vmods::addPart). A part made for another model may not show on this one.
// Fitting is the mod shop's way: what's in the slot off, the new part on (fit native 0xF8D9720AB9633C40), checked in its
// slot 0.4 s later; a part the native didn't take is tried once more with the game's add. Everything on the UI fiber,
// except fits made by a job (Saved Vehicles), which only queue their checks.
//
// 0.14.2 (#363 Vektor010, #146 Eisbrecher17; the ideas and the slots from Eisbrecher17's reworked vehshop.cpp on #146):
//   - parts go on and off through ViceHook's part calls (addVehiclePart / removeVehiclePart, ViceHook 0.9.0 and newer):
//     the add replaces the part in its slot, takes the parts the fit native refuses and shows them. The game's add
//     (vmods::addPart), the retry for a refused part, put it on beside what was there and out of the slot read's
//     sight, so a refused part fitted again and again piled up: two tire sets front and rear, a lift kit on a lift kit
//     (#363's logs: Random Look pressed six times in two seconds, its fits and checks overlapping). Without those
//     calls, the way before 0.14.2, except that Random Look no longer retries with the game's add;
//   - Back to Stock puts back the car's whole part list as it was before Kerosene's first change (getVehicleParts):
//     everything added since comes off, the factory parts go back on. A slot-by-slot put-back missed the parts no slot
//     read shows (a forced tire read 00000000, so "Stock: 15 of 15" left the wheels off);
//   - the game's "wheels" slot (975AC445) is where a wheel's position part sits ("Wheel 38"), not the rims: picking from
//     it at random took the wheels off. Rims are the game's "rims" slot (5FBD8E4D), 475 named styles, now its own page
//     (every car, the ones that fit the model: vehicleModFits);
//   - Random Look leaves the wheels slot alone, takes its rims from the rim styles and only parts that fit the model,
//     and Random Look and Full Upgrade wait while the last one's parts are still being checked;
//   - part names without the game's text markup ("00~case_lower~s~case_end~ Classic Six Rims" -> "00s Classic Six Rims").
//
// 0.15.5 (#363), setups (vehshop_setups.h): much of what the game lists isn't a part but a setup: every set of tires, Race
// Prep, Pro Builds, Factory Paint. The game takes one apart and fits its parts, each in its own slot, so the setup's own slot
// stays empty. The check looked for it there ("didn't show in its slot" with every part of it on), no page said which one was
// on, the next one left the last one's other parts on, Remove found nothing, and Back to Stock put back only the slots
// Kerosene had asked for. Now its parts are looked for where they go, one that's missing is asked for again by itself, a setup
// replaces the earlier one of its slot whole, Remove gives the car back what it had under it, Back to Stock sets every slot
// that changed, Random Look never picks two parts for one slot, and Full Upgrade leaves a setup's stance alone.
// 0.15.5 (#363), tires (vehshop_tires.h): a set of tires goes on whole. Its loose pieces, the part that hides tires and a wheel's
// position part ("Wheel 38") have no page any more, and Every Part in the Game leaves out the tires of other kinds of vehicles.
// Once the parts of a change to the wheels are on, the game's own tire repair runs (repairWheels): a wheel keeps "burst", "tire
// gone" and "runs on its brake disc" through a change of parts, Back to Stock's too, and went on scraping the road.
#include "kerosene.h"
#include "search_text.h"
#include "vehshop_setups.h"
#include "vehshop_stock.h"
#include "vehshop_tires.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <unordered_map>

namespace vshop {
namespace {
constexpr uint64_t kGetSlot = 0x5F92584040AFFA8Bull;
constexpr uint64_t kFit = 0xF8D9720AB9633C40ull;
constexpr uint64_t kRemove = 0xBAF45734DD937C4Eull;
constexpr uint64_t kItemSlot = 0xAC7E989CA0303B7Aull;  // (item) -> the slot it goes in

// ---- data\vehicle_parts.txt -------------------------------------------------------------------------------------
struct SlotInfo { uint32_t hash = 0; std::string group, name; };
std::vector<SlotInfo> g_slots;                       // in the Mod Shop's order
std::unordered_map<uint32_t, size_t> g_slotIndex;    // hash -> g_slots
std::unordered_map<uint32_t, std::string> g_parts;   // item hash -> English name
std::map<std::string, std::vector<Kit>> g_kits;      // model -> its kits, its own first
bool g_loaded = false;
bool g_missing = false;  // data\vehicle_parts.txt isn't there (Kerosene.asi copied without its data folder)

const char* const kGroups[] = {"Performance", "Body", "Wheels & Tires", "Paint & Wraps", "Lights", "Windows & Interior",
                               "Police & Emergency", "Plates", "Advanced"};
constexpr int kGroupCount = int(sizeof(kGroups) / sizeof(kGroups[0]));
constexpr int kWheels = 2, kAdvanced = 8;
constexpr uint32_t kWheelsSlot = 0x975AC445u;  // joaat("wheels"): a wheel's position part ("Wheel 38"), not its rims
constexpr uint32_t kRimsSlot = 0x5FBD8E4Du;    // joaat("rims"): the rim styles
constexpr uint32_t kStylingSlot = 0x11AF89BAu;  // Styling: setups that change the whole car (0.15.5)
constexpr uint32_t kTrackerSlot = 0x8C570222u;  // joaat("tracker"): trackers.cpp takes it off
constexpr uint32_t kRimStyles[] = {
#include "rim_styles.inc"
};

void load() {
    if (g_loaded) return;
    g_loaded = true;
    const std::wstring path = util::dataDir() + L"vehicle_parts.txt";
    const std::vector<std::string> lines = util::readLines(path);
    for (const std::string& l : lines) {
        if (l.size() < 3 || l[1] != '|') continue;
        const std::vector<std::string> p = util::split(l, '|');
        if (l[0] == 'P' && p.size() >= 3) {
            g_parts[uint32_t(strtoul(p[1].c_str(), nullptr, 16))] = vshop_stock::plainName(p[2]);
        } else if (l[0] == 'S' && p.size() >= 4) {
            SlotInfo s;
            s.hash = uint32_t(strtoul(p[1].c_str(), nullptr, 16));
            s.group = p[2];
            s.name = p[3];
            if (!g_slotIndex.count(s.hash)) {
                g_slotIndex[s.hash] = g_slots.size();
                g_slots.push_back(s);
            }
        } else if (l[0] == 'K' && p.size() >= 4) {
            Kit k;
            k.kit = uint32_t(strtoul(p[2].c_str(), nullptr, 16));
            k.name = p[3];
            if (p.size() >= 5)
                for (const std::string& h : util::split(p[4], ','))
                    if (const uint32_t v = uint32_t(strtoul(util::trim(h).c_str(), nullptr, 16))) k.presets.push_back(v);
            g_kits[p[1]].push_back(k);
        }
    }
    // 0.14.2 (#146): vehicle_parts.txt calls the wheels slot "Rims" and has no rims slot; the two named apart, the rims
    // just before the wheels in Wheels & Tires.
    const bool noFile = g_slots.empty();
    if (const auto it = g_slotIndex.find(kWheelsSlot); it != g_slotIndex.end()) g_slots[it->second].name = "Wheels";
    if (!noFile && !g_slotIndex.count(kRimsSlot)) {
        size_t at = g_slots.size();
        if (const auto it = g_slotIndex.find(kWheelsSlot); it != g_slotIndex.end()) at = it->second;
        g_slots.insert(g_slots.begin() + long(at), SlotInfo{kRimsSlot, "Wheels & Tires", "Rims"});
        g_slotIndex.clear();
        for (size_t i = 0; i < g_slots.size(); ++i) g_slotIndex[g_slots[i].hash] = i;
    }
    util::log("mod shop: %s: %zu slots, %zu part names, %zu models' kits", util::toUtf8(path).c_str(), g_slots.size(),
              g_parts.size(), g_kits.size());
    if (noFile) {
        g_missing = true;
        util::notify("Aerosine\\vehicle_parts.txt is missing: copy Aerosine's whole data folder, not only Aerosine.asi "
                     "(the Mod Shop can't name or group anything without it)");
    }
}

int groupOf(uint32_t slot) {
    load();
    const auto it = g_slotIndex.find(slot);
    if (it == g_slotIndex.end()) return kAdvanced;
    for (int g = 0; g < kGroupCount; ++g)
        if (g_slots[it->second].group == kGroups[g]) return g;
    return kAdvanced;
}

// ---- reading and fitting ------------------------------------------------------------------------------------------
bool natives() { return game::nativeOk(kGetSlot) && game::nativeOk(kFit) && game::nativeOk(kRemove); }
void nativeFit(const Vehicle& v, uint32_t item) { vh::invoke<void>(kFit, v, uint64_t(item), uint64_t(0)); }
void nativeRemove(const Vehicle& v, uint32_t item) { vh::invoke<void>(kRemove, v, uint64_t(item)); }

// 0.14.2: ViceHook's part calls (main.h, "Vehicle parts"), looked up so an older ViceHook still runs the natives' way.
struct PartApi {
    int (*get)(Vehicle, uint32_t*, int) = nullptr;
    BOOL (*add)(Vehicle, uint32_t) = nullptr;
    BOOL (*remove)(Vehicle, uint32_t) = nullptr;
    int (*fits)(Vehicle, uint32_t) = nullptr;  // vehicleModFits: 1 suits the model, 0 only other models', -1 can't tell
    bool looked = false;
};
PartApi& api() {
    static PartApi a;
    if (!a.looked) {
        a.looked = true;
        if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
            a.get = reinterpret_cast<int (*)(Vehicle, uint32_t*, int)>(reinterpret_cast<void*>(GetProcAddress(vh, "getVehicleParts")));
            a.add = reinterpret_cast<BOOL (*)(Vehicle, uint32_t)>(reinterpret_cast<void*>(GetProcAddress(vh, "addVehiclePart")));
            a.remove = reinterpret_cast<BOOL (*)(Vehicle, uint32_t)>(reinterpret_cast<void*>(GetProcAddress(vh, "removeVehiclePart")));
            a.fits = reinterpret_cast<int (*)(Vehicle, uint32_t)>(reinterpret_cast<void*>(GetProcAddress(vh, "vehicleModFits")));
        }
        util::log("mod shop: ViceHook's part calls %s", a.get && a.add && a.remove ? "found" : "missing: the natives' way");
    }
    return a;
}
bool apiParts() { const PartApi& a = api(); return a.get && a.add && a.remove; }
// The car's whole part list (factory parts, the shops', the ones added since). False: can't be read.
bool allParts(const Vehicle& v, std::vector<uint32_t>* out) {
    out->clear();
    if (!api().get || !game::exists(v)) return false;
    std::vector<uint32_t> buf(512);
    int n = api().get(v, buf.data(), int(buf.size()));
    if (n > int(buf.size())) {
        buf.resize(size_t(n));
        n = api().get(v, buf.data(), int(buf.size()));
    }
    if (n < 0 || n > int(buf.size())) return false;
    out->assign(buf.begin(), buf.begin() + n);
    return true;
}
// The same, read at most every 0.25 s (pages, slot reads and checks ask often); a fit reads it again.
struct NowParts { Vehicle v; double at = 0; bool ok = false; std::vector<uint32_t> ids; };
NowParts g_nowParts;
const NowParts& nowParts(const Vehicle& v) {
    const double t = util::now();
    if (g_nowParts.v != v || t >= g_nowParts.at) {
        g_nowParts.v = v;
        g_nowParts.at = t + 0.25;
        g_nowParts.ok = allParts(v, &g_nowParts.ids);
    }
    return g_nowParts;
}
void forgetNowParts() { g_nowParts.at = 0; }
bool onCar(const Vehicle& v, uint32_t item) {
    const NowParts& n = nowParts(v);
    return n.ok && std::find(n.ids.begin(), n.ids.end(), item) != n.ids.end();
}
// The slot a part goes in, by the game's slot native, kept (a part's slot never changes).
uint32_t partSlot(uint32_t id) {
    static std::unordered_map<uint32_t, uint32_t> s_slot;
    const auto it = s_slot.find(id);
    if (it != s_slot.end()) return it->second;
    const uint32_t s = slotOf(id);
    if (s_slot.size() < 50000) s_slot[id] = s;
    return s;
}
// The part the car's whole list has in SLOT (0: none). A part the fit native refuses, put on by ViceHook's add,
// reads 00000000 in its slot and is still on this list (a forced tire, a lift kit, a factory bumper).
uint32_t listedOnCar(const Vehicle& v, uint32_t slot) {
    const NowParts& n = nowParts(v);
    if (!n.ok) return 0;
    for (uint32_t id : n.ids)
        if (id != slot && partSlot(id) == slot) return id;
    return 0;
}
// Whether a part suits the car's model (-1 can't tell: kept).
bool fitsModel(const Vehicle& v, uint32_t item) { return !api().fits || api().fits(v, item) != 0; }

// The car's mod component, found once a second at most: finding it reads memory with VirtualQuery, about 3 ms a call under
// larp (research/vehicles/NOTES.md), and a group page reads every slot of the car.
struct InfoCache { Vehicle v; vmods::Info in; bool ok = false; double at = 0; };
InfoCache g_info;
const vmods::Info* infoOf(const Vehicle& v) {
    const double now = util::now();
    if (g_info.v != v || now >= g_info.at) {
        g_info.v = v;
        g_info.at = now + 1.0;
        g_info.ok = game::exists(v) && vmods::inspect(Entity(v), &g_info.in) && g_info.in.ecs;
    }
    return g_info.ok ? &g_info.in : nullptr;
}

bool gameAdd(const Vehicle& v, uint32_t item) {
    const vmods::Info* info = infoOf(v);
    if (!info || !info->compC1E) return false;
    const vmods::Info& in = *info;
    uint64_t def = 0;
    if (!vmods::findItems(&item, 1, &def) || !def) return false;
    return vmods::addPart(in, def);
}
const vmods::CatalogItem* itemInfo(uint32_t item);  // below
bool gameAddAlone(const Vehicle& v, uint32_t item) {  // 0.15.5: without what the part brings along
    const vmods::Info* in = infoOf(v);
    const vmods::CatalogItem* c = itemInfo(item);
    return in && in->compC1E && c && vmods::addAlone(*in, c->def);
}
void takeOff(const Vehicle& v, uint32_t item) {  // ViceHook's call also takes a setup's part off; the native refuses those
    if (!apiParts() || !api().remove(v, item)) nativeRemove(v, item);
}

// The parts Kerosene changed on a car, as they were before (Back to Stock). The last six cars.
// 0.14.2: and the car's whole part list before the first change (parts; ViceHook's getVehicleParts), which Back to
// Stock puts back as it was.
// touched: every slot Kerosene changed on it (Back to Stock leaves the others, a paint from another page say, alone).
// layers: the setups Kerosene put on, with what each changed (0.15.5).
struct Stock {
    Vehicle v;
    std::map<uint32_t, uint32_t> items;
    std::vector<uint32_t> parts;
    bool snapped = false;
    std::set<uint32_t> touched;
    setups::Layers layers;
};
std::vector<Stock> g_stock;
Stock* stockOf(const Vehicle& v, bool make) {
    for (Stock& s : g_stock)
        if (s.v == v) return &s;
    if (!make) return nullptr;
    if (g_stock.size() >= 6) g_stock.erase(g_stock.begin());
    g_stock.push_back(Stock{});
    g_stock.back().v = v;
    return &g_stock.back();
}
void snapStock(const Vehicle& v) {
    Stock* s = stockOf(v, true);
    if (s->snapped) return;
    s->snapped = true;
    if (allParts(v, &s->parts)) util::log("mod shop: %zu parts on the car before the first change, kept for Back to Stock", s->parts.size());
}
void rememberStock(const Vehicle& v, uint32_t slot, int64_t cur) {
    snapStock(v);
    Stock* s = stockOf(v, true);
    s->touched.insert(slot);
    if (cur < 0) return;  // unknown: nothing to put back
    if (!s->items.count(slot)) s->items[slot] = uint32_t(cur);
}

// Fits waiting for their check, and batches (Full Upgrade, a saved vehicle) that say how many took when all are checked.
struct Pending { Vehicle v; uint32_t slot = 0, item = 0; double at = 0; bool added = false; int batch = 0; };
struct Batch { int id = 0; std::string what; int total = 0, done = 0, took = 0; bool noForce = false; };
std::vector<Pending> g_pending;
std::vector<Batch> g_batches;
int g_nextBatch = 1, g_openBatch = 0;
// The open batch never forces a part the fit native refused on with the game's add (Random Look, without ViceHook's
// part calls: that add puts the part on beside the one there, so presses piled parts up).
void openBatchNoForce() {
    for (Batch& b : g_batches)
        if (b.id == g_openBatch) b.noForce = true;
}
// A batch of the car's still being checked (a second Random Look or Full Upgrade waits for it).
bool busyWith(const Vehicle& v) {
    for (const Pending& p : g_pending)
        if (p.v == v && p.batch) return true;
    return false;
}
bool stillChanging(const Vehicle& v);  // below: a part or a setup of the car's isn't checked yet
bool batchNoForce(int id) {
    for (const Batch& b : g_batches)
        if (b.id == id) return b.noForce;
    return false;
}
bool g_saidRefused = false;
// Back to Stock's check, a moment after: what's still off or still on, in the log and on screen.
struct StockCheck { Vehicle v; double at = 0; vshop_stock::Plan want; };
std::vector<StockCheck> g_stockChecks;

void finish(int batch, bool took) {
    if (!batch) return;
    for (size_t i = 0; i < g_batches.size(); ++i) {
        Batch& b = g_batches[i];
        if (b.id != batch) continue;
        ++b.done;
        b.took += took ? 1 : 0;
        if (b.done >= b.total) {
            if (!b.what.empty()) {  // one without a name says nothing (Saved Vehicles counts by itself: maqrashi's #490)
                util::log("mod shop: %s: %d of %d parts in their slots", b.what.c_str(), b.took, b.total);
                util::notify(i18n::tr("%s: %d of %d parts on").c_str(), b.what.c_str(), b.took, b.total);
            }
            g_batches.erase(g_batches.begin() + long(i));
        }
        return;
    }
}

// ---- the wheels after a change (0.15.5, #363) -------------------------------------------------------------------------
// A change of parts leaves a wheel's own state as it was (vehshop_tires.h). Once nothing is going on or coming off any more, the
// tires are repaired; and once more a moment later, for a tire whose model came in late. all: the wheels changed (new tires are
// whole); otherwise only a tire that burst with the change, so one that was shot stays shot.
constexpr uint64_t kTyreFixed = 0xE96DF8FD94B93678ull, kTyreBurst = 0x0522993D57192214ull, kTyreMissing = 0xF6EEA69D3C3FC26Aull;
struct WheelCheck { Vehicle v; double at = 0; bool all = false; uint32_t burst = 0; int looks = 0; };
std::vector<WheelCheck> g_wheelChecks;
bool ofWheel(uint32_t slot) { return tires::wheelPart(slot) || groupOf(slot) == kWheels; }
uint32_t burstTires(const Vehicle& v) {
    uint32_t out = 0;
    if (game::nativeOk(kTyreBurst))
        for (int t = 0; t < tires::kCount; ++t)
            if (VEHICLE::IS_VEHICLE_TYRE_BURST(v, t, FALSE)) out |= 1u << t;
    return out;
}
void partsChange(const Vehicle& v, bool wheels) {  // before the change
    for (WheelCheck& c : g_wheelChecks) {
        if (c.v != v) continue;
        c.all = c.all || wheels;
        c.at = util::now() + 0.6;
        c.looks = 0;
        return;
    }
    g_wheelChecks.push_back({v, util::now() + 0.6, wheels, burstTires(v), 0});
}
std::string wheelText(const Vehicle& v) {
    return util::fmt("burst %05X, a tire missing: %s", unsigned(burstTires(v)),
                     !game::nativeOk(kTyreMissing) ? "?" : vh::invoke<BOOL>(kTyreMissing, v) ? "yes" : "no");
}
void repairWheels(double now) {
    for (size_t i = 0; i < g_wheelChecks.size();) {
        WheelCheck& c = g_wheelChecks[i];
        if (now < c.at) { ++i; continue; }
        if (!game::exists(c.v) || !game::nativeOk(kTyreFixed)) {
            g_wheelChecks.erase(g_wheelChecks.begin() + long(i));
            continue;
        }
        if (stillChanging(c.v)) {
            c.at = now + 0.1;
            ++i;
            continue;
        }
        const uint32_t fix = tires::toRepair(c.all, c.burst, burstTires(c.v));
        if (fix) {
            const std::string before = wheelText(c.v);
            for (int t = 0; t < tires::kCount; ++t)
                if (fix >> t & 1u) VEHICLE::SET_VEHICLE_TYRE_FIXED(c.v, t);
            util::log("mod shop: wheels: tire %08X, rims %08X: %s | repaired: %s", unsigned(std::max<int64_t>(0, readSlot(c.v, tires::kModel))),
                      unsigned(std::max<int64_t>(0, readSlot(c.v, kRimsSlot))), before.c_str(), wheelText(c.v).c_str());
        }
        if (++c.looks < 2) {
            c.at = now + 1.5;
            ++i;
        } else {
            g_wheelChecks.erase(g_wheelChecks.begin() + long(i));
        }
    }
}

// ---- the car's slots and parts ------------------------------------------------------------------------------------
// Read for the car you're in when a page opens (the game's own lists, vmods); empty off build 1.0.2.1.
struct Car {
    Vehicle v;
    uint64_t model = 0;
    bool readable = false;
    std::vector<uint32_t> slots;
    std::map<uint32_t, std::vector<uint32_t>> parts;
};
Car g_car;
void freshCatalog();  // below
const Car& car(bool fresh) {
    freshCatalog();
    const Vehicle v = game::vehicle();
    if (!fresh && v == g_car.v && game::exists(v)) return g_car;
    g_car = Car{};
    g_car.v = v;
    if (!game::exists(v)) return g_car;
    g_car.model = game::modelOf(v);
    const vmods::Info* in = infoOf(v);
    if (!in || !vmods::slotList(*in, &g_car.slots)) return g_car;
    g_car.readable = true;
    for (uint32_t s : g_car.slots) vmods::slotParts(*in, s, &g_car.parts[s]);
    // What the game listed, once per car (ViceHook.log): every slot, how many parts, and the part in it.
    static Vehicle s_logged;
    if (s_logged != v) {
        s_logged = v;
        size_t withParts = 0, total = 0;
        std::string line;
        for (uint32_t s : g_car.slots) {
            const size_t n = g_car.parts[s].size();
            withParts += n ? 1 : 0;
            total += n;
            line += util::fmt(" %s=%zu", slotName(s).c_str(), n);
        }
        util::log("mod shop: %s: %zu slots, %zu with parts listed, %zu parts:%s", models::vehicleName(g_car.model).c_str(),
                  g_car.slots.size(), withParts, total, line.c_str());
    }
    return g_car;
}
// Outside the functions that return it: as a static in one, the compiler makes one of two versions of the code by chance.
const std::vector<uint32_t> kNoParts;
const std::vector<uint32_t>& listed(uint32_t slot) {
    const auto it = g_car.parts.find(slot);
    return it == g_car.parts.end() ? kNoParts : it->second;
}
bool hasSlot(uint32_t slot) { return std::find(g_car.slots.begin(), g_car.slots.end(), slot) != g_car.slots.end(); }

// Parts for This Vehicle: its model's parts across all its kits (data\vehicle_model_parts.txt), by the slot the game
// says each goes in. Read for one model at a time.
uint64_t g_mpModel = 0;
std::map<uint32_t, std::vector<uint32_t>> g_modelParts;
const std::vector<uint32_t>& modelParts(uint32_t slot) {
    if (g_mpModel != g_car.model) {
        g_mpModel = g_car.model;
        g_modelParts.clear();
        const models::Model* m = models::find(models::VEHICLES, g_car.model);
        if (m && game::nativeOk(kItemSlot)) {
            const std::string prefix = util::lower(m->name) + "|";
            for (const std::string& l : util::readLines(util::dataDir() + L"vehicle_model_parts.txt")) {
                if (l.compare(0, prefix.size(), prefix) != 0) continue;
                int n = 0;
                for (const std::string& h : util::split(l.substr(prefix.size()), ',')) {
                    const uint32_t item = uint32_t(strtoul(h.c_str(), nullptr, 16));
                    if (!item) continue;
                    const uint32_t s = vh::invoke<uint32_t>(kItemSlot, uint64_t(item));
                    if (s && s != item) g_modelParts[s].push_back(item), ++n;
                }
                util::log("mod shop: %s: %d parts of its kits in %zu slots", m->name.c_str(), n, g_modelParts.size());
                break;
            }
        }
    }
    const auto it = g_modelParts.find(slot);
    return it == g_modelParts.end() ? kNoParts : it->second;
}

// Every Part in the Game: the catalog by slot. The slot each item's meta names is used when the game's own slot native
// agrees with it on a sample; otherwise the native is asked for every item, a thousand a frame (vshop::tick).
std::vector<vmods::CatalogItem> g_catalog;
std::unordered_map<uint32_t, std::vector<uint32_t>> g_bySlot;
int g_catalogState = 0;  // 0 not read, 1 reading by native, 2 ready, -1 unreadable
size_t g_classifyAt = 0;
// 0.15.5: the catalog's items by their hash and by their definition, what the data says about the ones asked for, and the parts of
// setups that have the same ones on every car (partsOf). Read again when the game has moved its item data (g_catalogWhere).
uint64_t g_catalogWhere = 0;
std::unordered_map<uint32_t, uint32_t> g_itemAt;
std::unordered_map<uint64_t, uint32_t> g_defAt;
std::unordered_map<uint32_t, setups::Item> g_itemData;
std::unordered_map<uint32_t, std::vector<setups::Part>> g_partsOf;
void readCatalog() {
    if (g_catalogState) return;
    g_catalogWhere = vmods::catalogAt();
    if (!vmods::catalog(&g_catalog) || g_catalog.empty()) {
        g_catalogState = -1;
        return;
    }
    for (size_t i = 0; i < g_catalog.size(); ++i) {
        g_itemAt.emplace(g_catalog[i].hash, uint32_t(i));
        g_defAt.emplace(g_catalog[i].def, uint32_t(i));
    }
    int sample = 0, agree = 0;
    if (game::nativeOk(kItemSlot))
        for (size_t i = 0; i < g_catalog.size() && sample < 64; i += std::max<size_t>(1, g_catalog.size() / 64)) {
            if (!g_catalog[i].slot) continue;
            ++sample;
            agree += vh::invoke<uint32_t>(kItemSlot, uint64_t(g_catalog[i].hash)) == g_catalog[i].slot ? 1 : 0;
        }
    const bool trustMeta = sample >= 8 && agree * 10 >= sample * 9;
    util::log("mod shop: catalog %zu mod items; the meta's slot agrees with the game's on %d of %d: %s", g_catalog.size(), agree,
              sample, trustMeta ? "used as it is" : "every item asked instead");
    if (trustMeta || !game::nativeOk(kItemSlot)) {
        for (const vmods::CatalogItem& c : g_catalog)
            if (c.slot) g_bySlot[c.slot].push_back(c.hash);
        g_catalogState = 2;
    } else {
        g_catalogState = 1;
        g_classifyAt = 0;
    }
}
void dropCatalog();
void freshCatalog() {  // when a page is made and before a setup's parts go on
    if (!g_catalogState || g_catalogWhere == vmods::catalogAt()) return;
    util::log("mod shop: the game's item data has moved: read again");
    dropCatalog();
}
void dropCatalog() {
    g_catalogState = 0;
    g_catalog.clear();
    g_bySlot.clear();
    g_itemAt.clear();
    g_defAt.clear();
    g_itemData.clear();
    g_partsOf.clear();
}
const vmods::CatalogItem* itemInfo(uint32_t item) {  // null: not in the catalog, or the catalog can't be read (yet)
    readCatalog();
    if (g_catalogState != 2) return nullptr;
    const auto it = g_itemAt.find(item);
    return it == g_itemAt.end() ? nullptr : &g_catalog[it->second];
}
bool isSetup(uint32_t item) {
    const vmods::CatalogItem* c = itemInfo(item);
    return c && c->setup;
}
// What the game's data says about an item (vehshop_setups.h), read once each. Null: it isn't in the catalog.
const setups::Item* itemData(uint32_t item) {
    const auto it = g_itemData.find(item);
    if (it != g_itemData.end()) return &it->second;
    const vmods::CatalogItem* c = itemInfo(item);
    if (!c) return nullptr;
    setups::Item d;
    d.slot = c->slot;
    d.setup = c->setup;
    if (!vmods::itemData(c->def, item, &d.parts, &d.related))
        util::log("mod shop: %s (%08X): the game's data on it can't be read", partName(item).c_str(), item);
    return &(g_itemData[item] = d);
}
// A car as the game has it now: its parts by slot (the first of a slot counts, as in the game's own slot read), and what waits
// to go on and to come off. False: the car or the catalog can't be read, or its parts aren't the catalog's.
bool readCar(const Vehicle& v, setups::Car* out) {
    *out = setups::Car{};
    readCatalog();
    const vmods::Info* in = g_catalogState == 2 ? infoOf(v) : nullptr;
    vmods::Fitting f;
    if (!in || !vmods::fitting(*in, &f)) return false;
    auto item = [](uint64_t def) -> const vmods::CatalogItem* {
        const auto it = g_defAt.find(def);
        return it == g_defAt.end() ? nullptr : &g_catalog[it->second];
    };
    size_t known = 0;
    for (uint64_t d : f.fitted)
        if (const vmods::CatalogItem* c = item(d)) {
            ++known;
            if (c->slot && !out->fitted.emplace(c->slot, c->hash).second) out->behind.push_back({c->slot, c->hash});
        }
    if (known * 10 < f.fitted.size() * 9) return false;
    for (uint64_t d : f.adding)
        if (const vmods::CatalogItem* c = item(d)) out->adding.push_back({c->slot, c->hash});
    for (uint64_t d : f.leaving)
        if (const vmods::CatalogItem* c = item(d)) out->leaving.push_back(c->hash);
    return true;
}

// ---- names --------------------------------------------------------------------------------------------------------
// A colour in words, from the RGB the game gives a paint: hue, and dark / light / pale, or a grey by its lightness.
std::string colourWords(int r, int g, int b) {
    const float R = r / 255.f, G = g / 255.f, B = b / 255.f;
    const float mx = std::max(R, std::max(G, B)), mn = std::min(R, std::min(G, B)), l = (mx + mn) / 2.f, d = mx - mn;
    const float s = d < 1e-4f ? 0.f : d / (1.f - std::fabs(2.f * l - 1.f));
    if (s < 0.12f || d < 0.06f) {
        if (l < 0.08f) return i18n::tr("Black");
        if (l > 0.92f) return i18n::tr("White");
        if (l < 0.3f) return i18n::tr("Dark Grey");
        if (l > 0.62f) return i18n::tr("Silver");
        return i18n::tr("Grey");
    }
    float h = 0.f;
    if (mx == R) h = std::fmod((G - B) / d, 6.f);
    else if (mx == G) h = (B - R) / d + 2.f;
    else h = (R - G) / d + 4.f;
    h *= 60.f;
    if (h < 0.f) h += 360.f;
    static const struct { float to; const char* name; } kHues[] = {
        {12, "Red"}, {40, "Orange"}, {52, "Gold"}, {68, "Yellow"}, {90, "Lime"}, {150, "Green"}, {175, "Teal"}, {195, "Cyan"},
        {215, "Sky Blue"}, {245, "Blue"}, {270, "Indigo"}, {290, "Purple"}, {320, "Magenta"}, {345, "Pink"}, {361, "Red"}};
    const char* hue = "Red";
    for (const auto& k : kHues) if (h < k.to) { hue = k.name; break; }
    // The whole name is one text ("Dark Red", "Muted Light Blue"), so each language words it its own way (the order of
    // the words, agreement) and "Light" here never shares a translation with the weather's "Light".
    std::string name = hue;
    if (name == "Orange" && l < 0.35f) name = "Brown";
    else if (name == "Red" && l > 0.7f) name = "Pink";
    else if (l < 0.35f) name = "Dark " + name;
    else if (l > 0.75f) name = "Pale " + name;
    else if (l > 0.6f) name = "Light " + name;
    if (s < 0.3f && l >= 0.35f && l <= 0.75f) name = "Muted " + name;
    return i18n::tr(name);
}

// The colour the game gives an item, asked once (-1: none: it isn't a colour).
std::unordered_map<uint32_t, int32_t> g_colours;
int32_t colourOf(uint32_t item) {
    const auto it = g_colours.find(item);
    if (it != g_colours.end()) return it->second;
    uint8_t r = 0, g = 0, b = 0;
    const int32_t c = vmods::itemColour(item, &r, &g, &b) ? int32_t((r << 16) | (g << 8) | b) : -1;
    g_colours[item] = c;
    return c;
}

bool named(uint32_t item) {
    load();
    return g_parts.count(item) > 0;
}

// What a part is called on a page: the game's name (a paint with its colour: "Jade #2E8B57"); a colour the game has no
// name for by its colour ("Dark Red #8B1E1E"); a part of the model's own with no name in the game's files by its slot and
// place ("Spoiler 3 (factory)", *unnamed counts them on the page; without it "Factory part").
std::string label(uint32_t slot, uint32_t item, int* unnamed) {
    if (!item) return i18n::tr("None");
    const int32_t c = colourOf(item);
    const std::string hex = c >= 0 ? util::fmt(" #%06X", unsigned(c)) : std::string();
    if (named(item)) return partName(item) + hex;
    if (c >= 0) return colourWords((c >> 16) & 0xFF, (c >> 8) & 0xFF, c & 0xFF) + hex;
    if (!unnamed) return i18n::tr("Factory part");
    return util::fmt(i18n::tr("%s %d (factory)").c_str(), slotName(slot).c_str(), ++*unnamed);
}
std::string itemName(uint32_t item) { return label(0, item, nullptr); }

// What a page shows: the car you're in, its name.
std::string carName() {
    const std::string n = models::vehicleName(g_car.model);
    return n.empty() ? util::fmt("0x%016llX", (unsigned long long)g_car.model) : n;
}

// The item in the open slot page's slot, read at most every 0.3 s (each read walks the game's mod component).
uint32_t g_slot = 0;  // the slot page's slot
struct Cur { Vehicle v; uint32_t slot = 0; int64_t item = -1; double at = 0; };
Cur g_cur;
int64_t current(uint32_t slot) {
    const double now = util::now();
    const Vehicle v = game::vehicle();
    if (g_cur.v != v || g_cur.slot != slot || now >= g_cur.at) g_cur = {v, slot, game::exists(v) ? readSlot(v, slot) : -1, now + 0.3};
    return g_cur.item;
}

// ---- the setups on the car you're in (0.15.5) --------------------------------------------------------------------------
// Every slot of that car at once, read at most every 0.3 s; stamp: another number once anything on it has changed.
struct Whole { Vehicle v; double at = 0; bool ok = false; uint32_t stamp = 1; setups::Slots on; };
Whole g_whole;
const setups::Slots* wholeCar() {  // null: it can't be read (another game build)
    const double now = util::now();
    const Vehicle v = game::vehicle();
    if (g_whole.v != v || now >= g_whole.at) {
        setups::Car c;
        g_whole.ok = game::exists(v) && readCar(v, &c);
        if (g_whole.v != v || c.fitted != g_whole.on) ++g_whole.stamp;
        g_whole.v = v;
        g_whole.at = now + 0.3;
        g_whole.on.swap(c.fitted);
    }
    return g_whole.ok ? &g_whole.on : nullptr;
}
void readAgain() {  // something went on or came off: the pages read the car again
    forgetNowParts();
    g_cur.at = 0;
    g_whole.at = 0;
    ++g_whole.stamp;
}
// The parts the game puts on for a setup; one that only comes along if its slot is free: on this car now.
const setups::Slots kNoSlots;
std::vector<setups::Part> partsOf(uint32_t item) {
    const auto it = g_partsOf.find(item);
    if (it != g_partsOf.end()) return it->second;
    const setups::Slots* on = wholeCar();
    bool depends = false;
    std::vector<setups::Part> parts = setups::apart(item, itemData, on ? *on : kNoSlots, &depends);
    if (!depends && g_catalogState == 2) g_partsOf[item] = parts;
    return parts;
}
const setups::Layer* layerOn(const Vehicle& v, uint32_t slot) {  // the setup Kerosene put on there, null: none
    const Stock* s = stockOf(v, false);
    return s ? setups::layerOf(s->layers, slot) : nullptr;
}
bool setupSlot(uint32_t slot) {  // the car's list for it has setups
    const std::vector<uint32_t>& parts = listed(slot);
    return std::any_of(parts.begin(), parts.end(), isSetup);
}
// The setup that's on in a slot, 0 none: the one Kerosene put on while it's whole, else the largest of the listed ones with
// every part on (the car came with it, or it's part of a bigger one).
uint32_t setupOn(uint32_t slot) {
    const setups::Slots* car = wholeCar();
    if (!car || g_car.v != g_whole.v) return 0;
    static std::unordered_map<uint32_t, std::pair<uint32_t, uint32_t>> s_on;  // slot -> the car's stamp, the answer then
    const auto it = s_on.find(slot);
    if (it != s_on.end() && it->second.first == g_whole.stamp) return it->second.second;
    uint32_t on = 0;
    size_t most = 0;
    const setups::Layer* l = layerOn(g_whole.v, slot);
    if (l && setups::allOn(partsOf(l->item), *car)) on = l->item;
    else
        for (uint32_t item : listed(slot)) {
            if (!isSetup(item)) continue;
            const std::vector<setups::Part> parts = partsOf(item);
            if (parts.size() > most && setups::allOn(parts, *car)) on = item, most = parts.size();
        }
    s_on[slot] = {g_whole.stamp, on};
    return on;
}
// A setup's mark on its row: Fitted, or how many parts of the one Kerosene put on are still there ("12 of 13").
std::string setupMark(uint32_t slot, uint32_t item) {
    if (setupOn(slot) == item) return i18n::tr("Fitted");
    const setups::Layer* l = layerOn(game::vehicle(), slot);
    const setups::Slots* car = wholeCar();
    if (!car || !l || l->item != item) return std::string();
    const std::vector<setups::Part> parts = partsOf(item);
    const int n = setups::countOn(parts, *car);
    return n ? util::fmt(i18n::tr("%d of %d").c_str(), n, int(parts.size())) : std::string();
}
// What a slot's link shows: the part in it, or the setup that's on.
std::string slotText(uint32_t slot) {
    const int64_t cur = readSlot(g_car.v, slot);
    if (cur > 0) return itemName(uint32_t(cur));
    if (const uint32_t on = setupOn(slot)) return itemName(on);
    return cur == 0 && !setupSlot(slot) ? i18n::tr("None") : std::string();
}
// A setup holds the part in a slot: one Kerosene put on, or one the car came with.
bool setupHolds(const Vehicle& v, uint32_t slot) {
    const setups::Slots* car = wholeCar();
    if (!car || !setups::at(*car, slot)) return false;
    if (const Stock* s = stockOf(v, false))
        for (const setups::Layer& l : s->layers) {
            const auto it = l.changed.find(slot);
            if (it != l.changed.end() && it->second.now == setups::at(*car, slot)) return true;
        }
    for (uint32_t k : g_car.slots)
        if (const uint32_t on = setupOn(k))
            for (const setups::Part& p : partsOf(on))
                if (p.slot == slot) return true;
    return false;
}

// ---- setups going on and coming off (0.15.5) ---------------------------------------------------------------------------
// From tick(), one at a time a car: what the slot's earlier setup changed goes back, the game takes the new one apart as in a
// mod shop, and what it leaves out is asked for part by part. 0.4 s later the parts are looked for where they go; what's
// missing is asked for again (twice at most), and what else changed (a bumper takes its bracket along) is part of it.
struct Setup {
    Vehicle v;
    uint32_t slot = 0, item = 0;  // item 0: the slot's setup comes off
    setups::Slots to;             // slot 0: every one of these slots as it says, all setups off (Back to Stock)
    bool saved = false;           // slot 0 for a saved vehicle: nothing is said, and what Remove knows of a setup stays
    std::string name;
    bool anyPart = false, started = false;
    std::vector<uint32_t> later;  // slots a part was picked for by itself since: they're that part's
    int batch = 0, looks = 0;
    double at = 0, until = 0;     // when it's next, and how long it waits for the game to go through its queues
    setups::Plan plan;
};
std::vector<Setup> g_setups;
bool stillChanging(const Vehicle& v) {
    return std::any_of(g_pending.begin(), g_pending.end(), [&v](const Pending& p) { return p.v == v; }) ||
           std::any_of(g_setups.begin(), g_setups.end(), [&v](const Setup& j) { return j.v == v; });
}

bool leaveOut(setups::Plan* p, uint32_t slot) {
    p->want.erase(slot);
    p->back.erase(slot);
    const auto it = std::find_if(p->parts.begin(), p->parts.end(), [slot](const setups::Part& x) { return x.slot == slot; });
    if (it == p->parts.end()) return false;
    p->parts.erase(it);
    return true;
}
void dropChecks(const Vehicle& v, uint32_t slot) {  // something else goes in the slot: the check of an earlier part is over
    for (size_t i = 0; i < g_pending.size();) {
        if (g_pending[i].v != v || g_pending[i].slot != slot) { ++i; continue; }
        const int batch = g_pending[i].batch;
        g_pending.erase(g_pending.begin() + long(i));
        finish(batch, true);
    }
}
// Every slot an item sets on a car: its own, those of its parts and of what they bring along, and those it leaves empty.
std::vector<uint32_t> slotsOf(const Vehicle& v, uint32_t slot, uint32_t item) {
    setups::Walk w;
    setups::walk(item, itemData, [&v](uint32_t s) { return uint32_t(std::max<int64_t>(0, readSlot(v, s))); }, 0, &w);
    std::vector<uint32_t> out = w.leftOut;
    out.push_back(slot);
    for (const setups::Part& p : w.parts) out.push_back(p.slot);
    return out;
}
// A part goes on, or comes off, by itself: Back to Stock knows what was in every slot it or the part before it sets, and a
// setup that's still going on leaves them alone.
void pickedAlone(const Vehicle& v, uint32_t slot, uint32_t item, int64_t cur) {
    rememberStock(v, slot, cur);
    std::vector<uint32_t> slots = slotsOf(v, slot, item);
    if (cur > 0)
        for (uint32_t s : slotsOf(v, slot, uint32_t(cur))) slots.push_back(s);
    for (uint32_t s : slots) {
        if (s != slot) rememberStock(v, s, readSlot(v, s));
        for (Setup& j : g_setups)
            if (j.v == v) j.later.push_back(s), leaveOut(&j.plan, s);
    }
}

void askSetup(const Vehicle& v, uint32_t slot, uint32_t item, bool anyPart, const std::string& name, const setups::Slots& to = {}) {
    for (size_t i = 0; i < g_setups.size();) {  // one of the same slot that hasn't started yet: the last pick counts
        const Setup& o = g_setups[i];
        if (o.v != v || o.started || (slot && o.slot != slot)) { ++i; continue; }
        const int batch = o.batch;
        g_setups.erase(g_setups.begin() + long(i));
        finish(batch, true);
    }
    Setup j;
    j.v = v;
    j.slot = slot;
    j.item = item;
    j.to = to;
    j.name = name;
    j.anyPart = anyPart;
    j.batch = g_openBatch;
    g_setups.push_back(j);
    for (Batch& b : g_batches) if (b.id == g_openBatch) ++b.total;
}

// Asks the game for what's missing, each part alone; what's in a slot that should be empty comes off. What leaves takes along
// what it brought, so it's looked at again right after, three times at most.
void askFor(const Vehicle& v, const setups::Slots& want) {
    for (int round = 0; round < 3; ++round) {
        setups::Car c;
        if (want.empty() || !readCar(v, &c)) return;
        for (uint32_t second : setups::doubles(want, c)) takeOff(v, second);
        const setups::Slots next = setups::steps(want, c);
        if (next.empty()) return;
        for (const auto& s : next) {
            if (s.second) gameAddAlone(v, s.second);
            else takeOff(v, setups::at(c.fitted, s.first));
        }
    }
}
void noteRest(const Setup& j, Stock* s, const setups::Slots& on) {
    setups::Slots under = j.plan.under;
    for (uint32_t l : j.later) setups::set(&under, l, setups::at(on, l));
    for (const auto& w : setups::note(&s->layers, j.slot, under, on)) rememberStock(j.v, w.first, w.second);
}

bool startSetup(Setup& j, double now) {  // false: it's over
    setups::Car c;
    if (!readCar(j.v, &c)) {
        util::log("mod shop: %s: the car's parts can't be read: not changed", j.name.c_str());
        finish(j.batch, false);
        return false;
    }
    if (j.until <= 0) j.until = now + 0.6;
    if (!c.idle() && now < j.until) {  // the game has yet to go through what was asked before
        j.at = now + 0.03;
        return true;
    }
    const setups::Slots on = c.soon();
    Stock* s = stockOf(j.v, true);
    const bool earlier = setups::layerOf(s->layers, j.slot) != nullptr;
    setups::Plan& p = j.plan;
    p = j.slot ? setups::plan(s->layers, j.slot, j.item, itemData, on) : setups::restore(j.to, on);
    if (j.saved && !j.to.count(kTrackerSlot)) p.want.erase(kTrackerSlot);  // No Trackers takes it off meanwhile
    // 0.15.0's rule (#395): Rims and Wheels are never left empty, the car would stay without wheels. What's on stays.
    for (uint32_t w : {kRimsSlot, kWheelsSlot})
        if (p.want.count(w) && !p.want[w] && setups::at(on, w)) p.back.erase(w), p.want[w] = setups::at(on, w);
    bool all = true;  // no part was picked since for one of its slots
    for (uint32_t l : j.later) all = !leaveOut(&p, l) && all;
    const bool same = setups::wrong(p.want, on).empty() && setups::doubles(p.want, c).empty();
    if ((!same || earlier || !j.slot) && !j.saved) s->layers = p.layers;
    if (same) {
        if (!p.off && earlier) noteRest(j, s, on);
        util::log("mod shop: %s (%08X): nothing to change", j.name.c_str(), j.item);
        if (j.saved) return false;
        if (!j.slot && p.parts.empty()) util::notify("Already on its own parts");
        else if (!j.slot) util::notify(i18n::tr("Back to Stock: %d of %d parts back as they were").c_str(), 0, int(p.parts.size()));
        finish(j.batch, true);
        return false;
    }
    for (const setups::Part& x : p.parts) rememberStock(j.v, x.slot, setups::at(on, x.slot)), dropChecks(j.v, x.slot);
    for (const auto& b : p.back) rememberStock(j.v, b.first, setups::at(on, b.first)), dropChecks(j.v, b.first);
    bool wheels = !j.slot && !j.saved;  // Back to Stock: always
    for (const setups::Part& x : p.parts) wheels = wheels || ofWheel(x.slot);
    for (const auto& b : p.back) wheels = wheels || ofWheel(b.first);
    partsChange(j.v, wheels);
    askFor(j.v, p.back);
    if (!p.off && all && !(apiParts() && api().add(j.v, j.item)) && !(j.anyPart && gameAdd(j.v, j.item))) nativeFit(j.v, j.item);
    askFor(j.v, p.want);
    util::log("mod shop: %s (%08X): %zu parts%s, %zu put back first", j.name.c_str(), j.item, p.parts.size(),
              p.off ? " go back" : "", p.off ? size_t(0) : p.back.size());
    j.started = true;
    j.at = now + 0.4;
    j.until = now + 1.5;
    return true;
}

bool lookSetup(Setup& j, double now) {  // false: it's over
    setups::Car c;
    const bool read = readCar(j.v, &c);
    if (read && !c.idle() && now < j.until) {
        j.at = now + 0.03;
        return true;
    }
    const setups::Plan& p = j.plan;
    if (read && j.looks < 2 && !(setups::wrong(p.want, c.fitted).empty() && setups::doubles(p.want, c).empty())) {
        ++j.looks;
        askFor(j.v, p.want);
        j.at = now + 0.4;
        j.until = now + 1.5;
        return true;
    }
    const int all = int(p.parts.size()), on = read ? setups::countOn(p.parts, c.fitted) : 0;
    Stock* s = stockOf(j.v, true);
    if (read && !p.off) {
        noteRest(j, s, c.fitted);
        if (!on) setups::takeOff(&s->layers, j.slot, c.fitted);  // nothing of it went on
    }
    util::log("mod shop: %s: %d of %d parts %s after %d look%s", j.name.c_str(), on, all, p.off ? "are back" : "on", j.looks + 1,
              j.looks ? "s" : "");
    if (read)
        for (const setups::Part& x : p.parts)
            if (setups::at(c.fitted, x.slot) != x.item)
                util::log("mod shop: %s: %s holds %08X, not %08X", j.name.c_str(), slotName(x.slot).c_str(), setups::at(c.fitted, x.slot),
                          x.item);
    if (j.saved) return false;
    if (!j.slot) util::notify(i18n::tr("Back to Stock: %d of %d parts back as they were").c_str(), on, all);
    else if (!j.batch && !p.off && on && on < all) util::notify(i18n::tr("%s: %d of %d parts on").c_str(), j.name.c_str(), on, all);
    else if (!j.batch && !p.off && !on)
        util::notify("The game didn't take %s on this vehicle (some parts and vehicles can't be changed)", j.name.c_str());
    finish(j.batch, on == all);
    return false;
}

void setupsTick(double now) {
    if (g_setups.empty()) return;
    freshCatalog();
    for (size_t i = 0; i < g_setups.size();) {
        Setup& j = g_setups[i];
        bool waits = now < j.at;
        for (size_t k = 0; k < i && !j.started; ++k) waits = waits || g_setups[k].v == j.v;  // the one before it first
        if (waits) { ++i; continue; }
        g_info.at = 0;  // the car's component found again: it can have moved
        bool more = false;
        if (game::exists(j.v)) more = j.started ? lookSetup(j, now) : startSetup(j, now);
        else finish(j.batch, false);
        readAgain();
        if (more) { ++i; continue; }
        g_setups.erase(g_setups.begin() + long(i));
    }
}

// ---- Full Upgrade, Back to Stock, Random Look --------------------------------------------------------------------------
// Performance slots Full Upgrade fills: not nitrous (a button to fire), weight, drivetrain, pro builds (whole looks) or race
// prep (0.15.5: how the car stands, with its tires).
bool upgradeSlot(uint32_t slot) {
    static const uint32_t skip[] = {util::joaat("boost"), util::joaat("weight"), util::joaat("drive"),
                                    util::joaat("probuild_presets"), util::joaat("race_prep")};
    for (uint32_t s : skip) if (s == slot) return false;
    return groupOf(slot) == 0;
}
// The best of a slot's parts: the highest "Stage N" / "Level N" / "N" in its name (*ranked), else the last the game lists.
uint32_t best(const std::vector<uint32_t>& parts, bool* ranked) {
    uint32_t pick = parts.empty() ? 0 : parts.back();
    int top = -1;
    for (uint32_t p : parts) {
        const std::string n = util::lower(partName(p));
        int rank = -1;
        for (const char* w : {"stage ", "level ", "tier "}) {
            const size_t at = n.find(w);
            if (at != std::string::npos) rank = atoi(n.c_str() + at + strlen(w));
        }
        if (rank > top) top = rank, pick = p;
    }
    *ranked = top >= 0;
    return pick;
}

Vehicle needCar() {
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) { util::notify("Get in a vehicle first"); return Vehicle{}; }
    if (!natives()) { util::notify("This game build doesn't have the mod item natives"); return Vehicle{}; }
    return v;
}

// A held key or quick presses: the next Random Look or Full Upgrade waits until the last one's parts are checked.
bool stillFitting(const Vehicle& v) {
    const bool setup = std::any_of(g_setups.begin(), g_setups.end(), [&v](const Setup& j) { return j.v == v && j.batch; });
    if (!busyWith(v) && !setup) return false;
    util::notify("Still putting the last parts on: a moment");
    return true;
}

void fullUpgrade() {
    const Vehicle v = needCar();
    if (!v.valid() || stillFitting(v)) return;
    const Car& c = car(true);
    if (!c.readable) return util::notify("The parts list can't be read on this game build (1.0.2.1 only)");
    beginBatch(i18n::tr("Full Upgrade"));
    int n = 0, already = 0;
    for (uint32_t s : c.slots) {
        if (!upgradeSlot(s) || listed(s).empty()) continue;
        bool ranked = false;
        const uint32_t item = best(listed(s), &ranked);
        if (!ranked && setupHolds(v, s)) {  // 0.15.5: the names say no level and a setup set this slot: its suspension stays
            util::log("mod shop: Full Upgrade: %s (%08X): left as the setup on this car has it", slotName(s).c_str(), s);
            ++already;
            continue;
        }
        if (!item) continue;
        util::log("mod shop: Full Upgrade: %s (%08X): %s (%08X) of %zu", slotName(s).c_str(), s, partName(item).c_str(), item, listed(s).size());
        if (readSlot(v, s) == int64_t(item)) { ++already; continue; }
        fit(v, s, item, false);
        ++n;
    }
    endBatch();
    if (!n) util::notify(already ? i18n::tr("Already fully upgraded (%d slots)").c_str() : i18n::tr("The game lists no upgrade parts for this vehicle").c_str(), already);
}

// Mod Shop Anywhere's full upgrades: the parts that rate best together (vperf::allround, from the measured effect of every
// part). A vehicle that can't be rated, or one that isn't a car or truck, gets the highest stages the game lists.
constexpr uint32_t kSlotGrip = 0x40665BB5, kSlotHandling = 0xFB1F80FF, kSlotAero = 0xF6A0EA1C, kSlotEngine = 0x1324C9DA, kSlotTransmission = 0x03BC4FB4,
                   kSlotAirFilter = 0x235E97C9, kSlotManifold = 0x845694EE;
// The highest "Stage N" / "Level N" / "Tier N" of a slot's parts, 0 when none has one: the order the game lists them in says nothing,
// so that slot is left as it is.
uint32_t bestStage(const std::vector<uint32_t>& parts) {
    bool ranked = false;
    const uint32_t item = best(parts, &ranked);
    return ranked ? item : 0;
}

// What goes in each slot. False: the parts list can't be read.
bool upgradeParts(const Vehicle& v, bool rated, vperf::Goal goal, std::map<uint32_t, uint32_t>* out) {
    const Car& c = car(true);
    if (!c.readable) return false;
    const bool measured = rated && vehicles::drivetrainSupported(c.model);
    std::map<uint32_t, uint32_t>& put = *out;
    std::set<uint32_t> chosen;  // the slots the figures decide
    if (measured) {
        const bool engine = !listed(kSlotEngine).empty();
        std::vector<vperf::Choice> choices;
        for (uint32_t s : vperf::slots()) {
            const bool any = s == kSlotGrip || s == kSlotHandling || s == kSlotAero;  // nothing to see, and they fit every car
            const bool air = s == kSlotAirFilter || s == kSlotManifold;               // the same, for a car with an engine
            if (!any && !air && !upgradeSlot(s)) continue;                            // spoilers and windows are looks
            std::vector<uint32_t> from;
            if (!any)
                for (uint32_t item : listed(s))
                    if (vperf::measured(item) && !isSetup(item)) from.push_back(item);
            if (any || (air && engine && from.empty())) from = vperf::partsOf(s);
            if (from.empty()) continue;
            choices.push_back({s, uint32_t(std::max<int64_t>(0, readSlot(v, s))), from});
        }
        put = vperf::allround(choices, goal);
        for (const vperf::Choice& ch : choices) chosen.insert(ch.slot);
        // The figures know each part alone. A tuned engine runs out of gears in the lower transmissions: with one the highest is the
        // best for all (a Buffalo with everything else the same: 912 / 711 instead of 907 / 665).
        if (const auto e = put.find(kSlotEngine); (e != put.end() ? int64_t(e->second) : readSlot(v, kSlotEngine)) > 0)
            if (const uint32_t item = bestStage(listed(kSlotTransmission)); item && !isSetup(item)) put[kSlotTransmission] = item;
    }
    for (uint32_t s : c.slots) {
        if (!upgradeSlot(s) || listed(s).empty() || chosen.count(s)) continue;
        if (s == kSlotHandling) continue;              // no stages: without the figures the one it has stays
        if (const uint32_t item = bestStage(listed(s)); item && !isSetup(item)) put[s] = item;
    }
    return true;
}

void backToStock() {
    const Vehicle v = needCar();
    if (!v.valid() || stillFitting(v)) return;
    Stock* s = stockOf(v, false);
    if (!s || (s->items.empty() && s->parts.empty())) return util::notify("Aerosine hasn't changed this vehicle's parts");
    partsChange(v, true);  // 0.15.5: its wheels too when every part is back already
    // 0.15.5: every slot as it was, each part by itself and looked at again, setups off. One put back the shop's way brings what
    // came with it along, and one that leaves takes along what the car had. And 0.15.0's rule (vehshop_stock.h): a part the game
    // took off by itself goes back too, when nothing is in its place. Not a tracker: No Trackers and Remove Tracker take those.
    setups::Car c;
    if (readCar(v, &c)) {
        const setups::Slots on = c.soon();
        for (uint32_t id : s->parts) {
            const vmods::CatalogItem* p = itemInfo(id);
            if (!p || !p->slot || p->slot == kTrackerSlot || setups::at(on, p->slot)) continue;
            if (!s->items.emplace(p->slot, id).second) continue;  // a slot Kerosene changed: known already
            util::log("mod shop: Back to Stock: the game had taken off %s (%08X), slot %08X", partName(id).c_str(), id, p->slot);
        }
        return askSetup(v, 0, 0, false, i18n::tr("Back to Stock"), s->items);
    }
    // 0.14.2 (#363): the car's whole part list back as it was before Kerosene's first change, in the slots Kerosene
    // changed: what was added since off (the parts no slot read shows too), the factory parts on.
    std::vector<uint32_t> now;
    if (s->snapped && !s->parts.empty() && apiParts() && allParts(v, &now)) {
        const vshop_stock::Plan p = vshop_stock::plan(now, s->parts, partSlot, s->touched);
        int changed = 0;
        for (uint32_t id : p.off) changed += api().remove(v, id) ? 1 : 0;
        for (uint32_t id : p.on) changed += api().add(v, id) ? 1 : 0;
        util::log("mod shop: Back to Stock: %zu parts off, %zu back on (%zu slots changed, %zu parts saved)", p.off.size(),
                  p.on.size(), s->touched.size(), s->parts.size());
        for (uint32_t id : p.off) util::log("mod shop: Back to Stock: off %s (%08X)", partName(id).c_str(), id);
        for (uint32_t id : p.on) util::log("mod shop: Back to Stock: on %s (%08X)", partName(id).c_str(), id);
        for (uint32_t id : p.dropped)  // 0.15.0 (#363)
            util::log("mod shop: Back to Stock: the game had taken off %s (%08X), slot %08X", partName(id).c_str(), id, partSlot(id));
        forgetNowParts();
        if (g_cur.v == v) g_cur.at = 0;
        if (!changed && p.off.empty() && p.on.empty()) return util::notify("Already on its own parts");
        g_stockChecks.push_back({v, util::now() + 0.5, p});
        return;
    }
    // Without ViceHook's part calls (or no list read): slot by slot, the way before 0.14.2.
    const std::map<uint32_t, uint32_t> items = s->items;
    beginBatch(i18n::tr("Back to Stock"));
    int n = 0;
    for (const auto& kv : items)
        if (readSlot(v, kv.first) != int64_t(kv.second)) { fit(v, kv.first, kv.second, true); ++n; }
    endBatch();
    if (!n) util::notify("Already on its own parts");
}

// The rim styles that suit the car (vehicleModFits), the car's own listed rims too.
std::vector<uint32_t> rimChoices(const Vehicle& v) {
    std::vector<uint32_t> out;
    std::set<uint32_t> seen;
    for (uint32_t id : listed(kRimsSlot))
        if (seen.insert(id).second && fitsModel(v, id)) out.push_back(id);
    for (uint32_t id : kRimStyles)
        if (seen.insert(id).second && fitsModel(v, id)) out.push_back(id);
    return out;
}

// A random part in every slot of the looks (body, rims, tires, livery, lights): the performance and the sizes stay.
// 0.14.2 (#363): not the wheels slot (975AC445: the wheel's position part; a random one there took the wheels off),
// the rims from the rim styles; only parts that suit the model, no bash or bull bars for a bumper; and it waits while
// the last look is still being checked.
// 0.15.5 (#363): never two parts for one slot, which the game puts on both (a set of tires brings its own lettering, a bumper
// its bracket): the tires first, then only what leaves their slots alone. Styling's setups are whole looks: not one of them.
void randomLook() {
    const Vehicle v = needCar();
    if (!v.valid() || stillFitting(v)) return;
    const Car& c = car(true);
    if (!c.readable) return util::notify("The parts list can't be read on this game build (1.0.2.1 only)");
    static const uint32_t looks[] = {util::joaat("tyre_presets"), util::joaat("livery"), util::joaat("livery_layer_2"),
                                     util::joaat("tyres_sidewall_sticker")};
    static bool s_seeded = false;
    if (!s_seeded) { s_seeded = true; srand(unsigned(GetTickCount())); }
    const bool viaHook = apiParts();
    beginBatch(i18n::tr("Random Look"));
    if (!viaHook) openBatchNoForce();
    std::set<uint32_t> taken;  // the slots the picks so far set
    auto clash = [&](uint32_t s, uint32_t item) {
        const std::vector<uint32_t> slots = slotsOf(v, s, item);
        return std::any_of(slots.begin(), slots.end(), [&](uint32_t x) { return taken.count(x) > 0; });
    };
    auto put = [&](uint32_t s, uint32_t item, bool anyPart) {
        for (uint32_t x : slotsOf(v, s, item)) taken.insert(x);
        fit(v, s, item, anyPart);
    };
    std::vector<uint32_t> slots = c.slots;
    std::stable_partition(slots.begin(), slots.end(), setupSlot);
    for (uint32_t s : slots) {
        if (s == kWheelsSlot || s == kRimsSlot || s == kStylingSlot) continue;
        const int g = groupOf(s);
        bool pick = g == 1 || g == 4;
        for (uint32_t l : looks) pick = pick || l == s;
        if (!pick) continue;
        std::vector<uint32_t> choices;
        for (uint32_t item : listed(s)) {
            if (!item || !fitsModel(v, item)) continue;
            const std::string n = util::lower(partName(item));
            if (n.find("bash bar") != std::string::npos || n.find("bull bar") != std::string::npos) continue;
            if (!clash(s, item)) choices.push_back(item);
        }
        if (choices.size() < 2) continue;
        put(s, choices[size_t(rand()) % choices.size()], false);
    }
    // Rims: only through ViceHook's add, which replaces the rim (the game's add would put a second set on).
    if (viaHook) {
        const std::vector<uint32_t> rims = rimChoices(v);
        if (!rims.empty() && !taken.count(kRimsSlot)) put(kRimsSlot, rims[size_t(rand()) % rims.size()], true);
    }
    endBatch();
}

// ---- Armour ------------------------------------------------------------------------------------------------------------
// The game's own bulletproof parts (#240), from vehicle_metadata.rpf of build 1.0.2.1. Two of their slots have no name of
// their own in _common/modtypes, so they were numbers under Advanced: body_armour (76694229) and tyre_armour (C496B855);
// the glass is a part in the Windows slot (its feature is joaat("feature_bulletproof_glass")). A part's protection is in
// its features: damage zones (veh_body_metal, veh_chassis, veh_engine for the body armour; veh_wheel_tyre for the tyres)
// and damage factors. Of body_armour's five parts, part 4 (06F8B9A9: factors 0 to 0.2) is the strongest; 1 to 3 range
// from 0.8 down to 0.1, and part 5 (46564C08, on no vehicle) leaves out the engine and body zones. The body armour also
// covers the engine. Vehicles that come with them: the Emancipator Stallion (glass, tyres, body 2), Bourbon Windsor,
// Black Moth Patriot, Beast Chino, Devil's Rope Gauntlet (glass only), Tsunami Zorrusso (tyres only) and more. Fitted
// like any part through the game's own add routine (anyPart), so they go on any car; Back to Stock takes them off.
constexpr uint32_t kSlotBodyArmour = 0x76694229, kSlotTyreArmour = 0xC496B855, kSlotWindows = 0xBF7DCC43;
constexpr uint32_t kBodyArmour[5] = {0xCDFB47AB, 0xDB37E224, 0xF9951EE2, 0x06F8B9A9, 0x46564C08};
constexpr uint32_t kBulletproofTyres = 0x814A5969, kBulletproofGlass = 0xB8F23806;

// The fuel tank is no damage zone of any part (the zones the parts list: body materials, chassis, engine, interior,
// rotor, rubber, wheel hub, tyres); the game keeps it apart, as its petrol tank health. Two natives switch its damage
// and its fires off on one vehicle, for as long as that vehicle exists (not kept in the save like a part).
constexpr uint64_t kTankDamage = 0x5DFFE3EBA86A0418ull, kTankFires = 0xE64FB50048F67954ull;
bool protectTank(const Vehicle& v, bool on) {
    if (!game::nativeOk(kTankDamage) || !game::nativeOk(kTankFires)) return false;
    VEHICLE::SET_DISABLE_VEHICLE_PETROL_TANK_DAMAGE(v, on ? TRUE : FALSE);
    VEHICLE::SET_DISABLE_VEHICLE_PETROL_TANK_FIRES(v, on ? TRUE : FALSE);
    if (on) VEHICLE::SET_VEHICLE_PETROL_TANK_HEALTH(v, 1000.f);
    util::log("mod shop: fuel tank protection %s", on ? "on" : "off");
    return true;
}

void fitArmour(const char* what, std::initializer_list<std::pair<uint32_t, uint32_t>> parts) {
    const Vehicle v = needCar();
    if (!v.valid()) return;
    beginBatch(i18n::tr(what));
    for (const auto& [slot, item] : parts) {
        util::log("mod shop: %s: slot %08X item %08X", what, slot, item);
        fit(v, slot, item, true);
    }
    endBatch();
}

// Every Part in the Game for a slot (0.15.5: the sets of tires of the vehicle's own kind; *other gets how many were left out).
std::vector<uint32_t> gameParts(const Vehicle& v, uint32_t slot, size_t* other) {
    *other = 0;
    const auto it = g_bySlot.find(slot);
    if (it == g_bySlot.end()) return {};
    if (slot != tires::kSets && slot != tires::kSetsRear) return it->second;
    uint32_t own = 0;  // the tire it came with
    if (const Stock* s = stockOf(v, false))
        if (const auto i = s->items.find(tires::kModel); i != s->items.end()) own = i->second;
    if (!own) own = uint32_t(std::max<int64_t>(0, readSlot(v, tires::kModel)));
    std::vector<uint32_t> out;
    for (uint32_t item : it->second) {
        uint32_t model = 0;
        for (const setups::Part& p : partsOf(item))
            if (p.slot == tires::kModel || (!model && p.slot == 0xCDAD26D9u)) model = p.item;  // tyres, tyres_rear
        if (tires::suits(model, own)) out.push_back(item);
        else ++*other;
    }
    return out;
}

// ---- pages -----------------------------------------------------------------------------------------------------------
int g_root = -1, g_groupPage = -1, g_slotPage = -1, g_moreParts = -1, g_everyPart = -1, g_wheels = -1, g_armour = -1;
int g_group = 0;
bool g_everything = false;  // Show Every Slot: slots this car doesn't list too, and Every Part in the Game
bool g_bulletproof = false;

std::string countText(size_t n) { return n ? util::fmt("%zu", n) : std::string(); }

int g_unnamedOnPage = 0;  // the unnamed parts numbered on the page being built
void partRow(ui::Menu& m, uint32_t slot, uint32_t item, bool anyPart, const char* desc) {
    m.action(label(slot, item, &g_unnamedOnPage), desc, [slot, item, anyPart] {
         const Vehicle v = needCar();
         if (v.valid()) fit(v, slot, item, anyPart);
     })
        .val([slot, item, setup = isSetup(item)] {
            return setup ? setupMark(slot, item) : current(slot) == int64_t(item) ? i18n::tr("Fitted") : std::string();
        });
}

void buildSlot(ui::Menu& m) {
    load();
    g_unnamedOnPage = 0;
    const Car& c = car(false);
    m.title = slotName(g_slot);
    if (!game::exists(c.v)) { m.info("Get in a vehicle", "The parts listed are the ones the vehicle you're in accepts."); return; }
    const std::vector<uint32_t>& parts = listed(g_slot);
    // 0.15.0 (#395 nuubcake11): no Remove on Rims and Wheels (nor a Stock row that is one): a car whose wheels were taken
    // off there stayed without them, and the same wheel put back in its slot didn't bring them back.
    const bool wheelSlot = g_slot == kWheelsSlot || g_slot == kRimsSlot;
    if (Stock* s = stockOf(c.v, false))
        if (s->items.count(g_slot)) {
            const uint32_t own = s->items[g_slot];
            if (own || !wheelSlot) m.action(util::fmt(i18n::tr("Stock: %s").c_str(), itemName(own).c_str()), "What this vehicle had in this slot before "
                     "Aerosine changed it.", [own] {
                const Vehicle v = needCar();
                if (v.valid()) fit(v, g_slot, own, true);
            });
        }
    const bool ofSetups = setupSlot(g_slot);  // 0.15.5: such a slot is always empty, whatever is on
    if (!wheelSlot) m.action("Remove", "Takes the part in this slot off. Some slots (body, rims) need a part, so the game may put "
             "one back.", [ofSetups] {
         const Vehicle v = needCar();
         if (!v.valid()) return;
         if (ofSetups && !layerOn(v, g_slot)) return util::notify("Aerosine hasn't put one of these on this vehicle");
         fit(v, g_slot, 0, false);
     })
        .val([ofSetups] { return !ofSetups && current(g_slot) == 0 ? i18n::tr("Empty") : std::string(); });
    // Named parts first (in the game's order), then colours, then the model's own parts with no name in the game's files.
    std::vector<uint32_t> order = parts;
    std::stable_sort(order.begin(), order.end(), [](uint32_t a, uint32_t b) {
        auto rank = [](uint32_t i) { return named(i) ? 0 : colourOf(i) >= 0 ? 1 : 2; };
        return rank(a) < rank(b);
    });
    if (g_slot == kRimsSlot) {  // 0.14.2 (#146): the game's rim styles that suit this vehicle, by name
        std::vector<std::pair<std::string, uint32_t>> rows;
        for (uint32_t item : rimChoices(c.v)) rows.emplace_back(itemName(item), item);
        std::sort(rows.begin(), rows.end());
        if (rows.empty()) m.info("No rims listed", "The game names no rim style for this vehicle.");
        for (const auto& row : rows) partRow(m, g_slot, row.second, true, "A rim style from the game's rim list. On at once.");
        return;
    }
    for (uint32_t item : order) partRow(m, g_slot, item, false, "A part the game lists for this vehicle. On at once, as in a mod shop.");
    size_t more = 0;
    for (uint32_t item : modelParts(g_slot)) more += std::find(parts.begin(), parts.end(), item) == parts.end() ? 1 : 0;
    if (parts.empty()) {
        // Nothing the shop sells here: this model's other versions' parts right on the page, else the game's whole list for
        // the slot, so the page is never empty (both go on with the game's add routine).
        for (uint32_t item : modelParts(g_slot))
            partRow(m, g_slot, item, true, "A part of one of this model's other versions. Put on with the game's own add routine.");
        if (!more) {
            readCatalog();
            size_t other = 0;
            const std::vector<uint32_t> all = g_catalogState == 2 && !tires::pieceOfSet(g_slot) ? gameParts(c.v, g_slot, &other) : kNoParts;
            if (!all.empty()) {
                std::vector<std::pair<std::string, uint32_t>> rows;
                for (uint32_t item : all) rows.emplace_back(itemName(item), item);
                std::sort(rows.begin(), rows.end());
                for (size_t i = 0; i < rows.size() && i < 300; ++i)
                    partRow(m, g_slot, rows[i].second, true, "A part from the game's catalog. Put on with the game's own add routine.");
                if (rows.size() > 300) m.info("More", "Every Part in the Game below has them all, with a search.",
                                              [n = rows.size() - 300] { return util::fmt("+%zu", n); });
            } else {
                m.info("No parts listed", c.readable ? "The game lists no part for this slot on this vehicle." :
                       "The parts list is read from the game: build 1.0.2.1 only.");
            }
        }
        more = 0;  // shown above already
    }
    if (more)
        m.link("Parts for This Vehicle", g_moreParts, "Parts made for this model that its shop doesn't sell: from "
               "its police, taxi and special versions (light bars, bumpers, liveries...).")
            .val([more] { return countText(more); })
            .exp();
    if (tires::pieceOfSet(g_slot)) return;  // 0.15.5: another tire's tread or sidewall doesn't fit this one
    m.link("Every Part in the Game", g_everyPart, "Every part the game has for this slot, from every vehicle. Parts "
           "made for other models may not show or may sit wrong. Search to narrow it.",
           [] { ui::get(g_everyPart).filter.clear(); })
        .exp();
}

void buildMoreParts(ui::Menu& m) {
    g_unnamedOnPage = 0;
    const Car& c = car(false);
    m.title = slotName(g_slot);
    if (!game::exists(c.v)) { m.info("Get in a vehicle", ""); return; }
    const std::vector<uint32_t>& parts = listed(g_slot);
    for (uint32_t item : modelParts(g_slot))
        if (std::find(parts.begin(), parts.end(), item) == parts.end())
            partRow(m, g_slot, item, true, "A part of one of this model's other versions. Put on with the game's own add routine.");
}

void buildEveryPart(ui::Menu& m) {
    g_unnamedOnPage = 0;
    const Car& c = car(false);
    m.title = slotName(g_slot);
    m.action("Search...", "Type part of a name (\"carbon\", \"stage\", \"drift\").", [] {
         ui::textInput(i18n::tr("Search parts:"), ui::get(g_everyPart).filter, [](const std::string& s) {
             ui::get(g_everyPart).filter = util::trim(s);
             ui::refresh();
         });
     })
        .val([] { return ui::get(g_everyPart).filter.empty() ? i18n::tr("(type)") : "\"" + ui::get(g_everyPart).filter + "\""; });
    if (!game::exists(c.v)) { m.info("Get in a vehicle", ""); return; }
    readCatalog();
    if (g_catalogState < 0) { m.info("Catalog", "The game's mod item catalog is read from memory: build 1.0.2.1 only.", [] { return i18n::tr("unavailable"); }); return; }
    if (g_catalogState == 1) {
        m.info("Reading the game's catalog...", "Once, a moment the first time.",
               [] { return util::fmt("%zu%%", g_catalog.empty() ? size_t(0) : g_classifyAt * 100 / g_catalog.size()); });
        return;
    }
    size_t other = 0;
    const std::vector<uint32_t> all = gameParts(c.v, g_slot, &other);
    if (all.empty()) { m.info("No parts", "The game's catalog has no part for this slot."); return; }
    const std::string f = searchtext::fold(m.filter);
    std::vector<std::pair<std::string, uint32_t>> rows;
    for (uint32_t item : all) {
        const std::string n = itemName(item);
        if (!f.empty() && searchtext::fold(n).find(f) == std::string::npos) continue;
        rows.emplace_back(n, item);
    }
    std::sort(rows.begin(), rows.end());
    constexpr size_t kMax = 800;
    m.info("Parts", "In this slot, in the whole game (named ones first by name).", [n = rows.size()] { return util::fmt("%zu", n); });
    if (other)
        m.info("Left out", "Tires for other kinds of vehicles (bicycles, motorbikes, aircraft, cars) or for a few special rims only. "
               "They wouldn't show on this one.",
               [other] { return util::fmt("%zu", other); });
    for (size_t i = 0; i < rows.size() && i < kMax; ++i)
        partRow(m, g_slot, rows[i].second, true, "A part from the game's catalog. Put on with the game's own add routine.");
    if (rows.size() > kMax) m.info("More", "Search to narrow the list.", [n = rows.size() - kMax] { return util::fmt("+%zu", n); });
}

// A group's slots: the car's own, or every slot of the group with Show Every Slot.
std::vector<uint32_t> groupSlots(int g) {
    std::vector<uint32_t> out;
    load();
    for (const SlotInfo& s : g_slots) {
        if (tires::neverOffered(s.hash) || (tires::pieceOfSet(s.hash) && listed(s.hash).empty())) continue;  // 0.15.5
        if (groupOf(s.hash) == g && (hasSlot(s.hash) || g_everything)) out.push_back(s.hash);
    }
    for (uint32_t s : g_car.slots)  // a slot the game lists that vehicle_parts.txt doesn't know: Advanced
        if (!g_slotIndex.count(s) && g == kAdvanced && !tires::neverOffered(s) && !tires::pieceOfSet(s)) out.push_back(s);
    // 0.14.2 (#146): Rims on every vehicle (the styles are the game's, not the car's list), at the top.
    if (g == kWheels) {
        out.erase(std::remove(out.begin(), out.end(), kRimsSlot), out.end());
        out.insert(out.begin(), kRimsSlot);
    }
    return out;
}

void slotLinks(ui::Menu& m, std::vector<uint32_t> slots) {
    // Slots with parts the game lists first (in the Mod Shop's order), the rest after them.
    auto first = [](uint32_t s) { return s == kRimsSlot || !listed(s).empty(); };
    std::stable_sort(slots.begin(), slots.end(), [first](uint32_t a, uint32_t b) { return first(a) && !first(b); });
    for (uint32_t s : slots) {
        const size_t n = listed(s).size();
        std::string desc = s == kRimsSlot ? i18n::tr("The game's rim styles that suit this vehicle.")
                           : hasSlot(s) ? util::fmt(i18n::tr("%zu parts listed for this vehicle.").c_str(), n)
                                        : i18n::tr("This vehicle doesn't list this slot: parts may go on without "
                                                   "showing.");
        m.link(slotName(s), g_slotPage, desc, [s] { g_slot = s; })
            .val([text = slotText(s)] { return text; });
        if (!hasSlot(s) && s != kRimsSlot) m.exp();
    }
}

void buildGroup(ui::Menu& m) {
    const Car& c = car(true);
    m.title = kGroups[g_group];
    if (!game::exists(c.v)) { m.info("Get in a vehicle", "The Mod Shop shows the vehicle you're in."); return; }
    const std::vector<uint32_t> slots = groupSlots(g_group);
    if (slots.empty()) m.info("Nothing here", "This vehicle has no slot of this kind (Show Every Slot lists the ones it doesn't have).");
    slotLinks(m, slots);
}

void buildWheels(ui::Menu& m) {
    const Car& c = car(true);
    if (!game::exists(c.v)) { m.info("Get in a vehicle", "Rims, tires, sizes, camber and stance of the vehicle you're in."); return; }
    m.info(carName(), c.readable ? "The vehicle you're in." : "The parts list is read from the game: build 1.0.2.1 only.");
    slotLinks(m, groupSlots(kWheels));
    m.toggle("Bulletproof Tires", &g_bulletproof, "Your vehicle's tires can't burst (any vehicle you get into while "
             "this is on).", [] {
         const Vehicle v = game::vehicle();
         if (!g_bulletproof && game::exists(v)) VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(v, TRUE);
     })
        .action("Fix Tires", "Repairs every tire.", [] {
            const Vehicle v = game::vehicle();
            if (!game::exists(v)) return util::notify("Get in a vehicle first");
            for (int t = 0; t < tires::kCount; ++t) VEHICLE::SET_VEHICLE_TYRE_FIXED(v, t);
            util::notify("Tires fixed");
        })
        .toggle("Show Every Slot", &g_everything, "Also the wheel and tire slots this vehicle doesn't list, and "
                "Every Part in the Game. These skip the shop's check, so some may not show.", [] { ui::refresh(); })
        .exp();
}

void buildArmour(ui::Menu& m) {
    if (!game::exists(game::vehicle())) {
        m.info("Get in a vehicle", "Armour goes on the vehicle you're in.");
        return;
    }
    m.action("Full Armour", "Bulletproof glass, tyre armour, the strongest body armour (it also covers the engine) and "
             "a protected fuel tank, on this vehicle.", [] {
        fitArmour("Full Armour", {{kSlotWindows, kBulletproofGlass}, {kSlotTyreArmour, kBulletproofTyres},
                                  {kSlotBodyArmour, kBodyArmour[3]}});
        const Vehicle v = game::vehicle();
        if (game::exists(v)) protectTank(v, true);
    }).exp();
    m.action("Bulletproof Glass", "The windows part with the game's bulletproof glass.",
             [] { fitArmour("Bulletproof Glass", {{kSlotWindows, kBulletproofGlass}}); }).exp();
    // 0.14.5 (#262): Tyre Armour, not Bulletproof Tires, which is Wheels & Tires' switch (0.11.1): that one keeps the
    // tyres of whatever you drive from bursting while it's on; this is a part that stays on this car (D-E-N-U's answer).
    m.action("Tyre Armour", "The game's tyre armour part, kept on this vehicle (Back to Stock takes it off). For tyres that "
             "can't burst on every vehicle you drive: Wheels & Tires > Bulletproof Tires.",
             [] { fitArmour("Tyre Armour", {{kSlotTyreArmour, kBulletproofTyres}}); }).exp();
    m.action("Body Armour", "The game's strongest body armour (part 4 of 5, damage factors 0 to 0.2). It also covers the chassis and the engine.",
             [] { fitArmour("Body Armour", {{kSlotBodyArmour, kBodyArmour[3]}}); }).exp();
    m.action("Protected Fuel Tank", "The fuel tank takes no damage and catches no fire (the game's own switches). "
             "Holds while this vehicle exists: set it again after a load or for a new car.", [] {
        const Vehicle v = needCar();
        if (!v.valid()) return;
        util::notify(protectTank(v, true) ? i18n::tr("Fuel tank protected").c_str() : i18n::tr("This game build doesn't have the fuel tank natives").c_str());
    }).exp();
    m.action("Remove Armour", "Takes the body armour and tyre armour off and the fuel tank protection away. Back to Stock (Mod "
             "Shop) also puts the windows back.", [] {
        fitArmour("Remove Armour", {{kSlotBodyArmour, 0}, {kSlotTyreArmour, 0}});
        const Vehicle v = game::vehicle();
        if (!game::exists(v)) return;
        protectTank(v, false);
        // 0.14.5 (#262, CodeRabbit's review): without ViceHook's part calls (a ViceHook older than 0.14.2's), an armour
        // part the game added may read 00000000 in its slot, and fit() then takes "off" as done. Each armour part comes
        // off by its item too: the remove native is a no-op for a part that isn't on the car.
        if (!apiParts() && !vpresets::unmoddable(v)) {
            for (uint32_t part : kBodyArmour) nativeRemove(v, part);
            nativeRemove(v, kBulletproofTyres);
        }
    }).exp();
}

void buildRoot(ui::Menu& m) {
    load();
    const Car& c = car(true);
    if (!game::exists(c.v)) {
        m.info("Get in a vehicle", "The Mod Shop changes the vehicle you're in: get in one to see its slots and "
               "parts.");
        return;
    }
    if (g_missing)
        m.info("vehicle_parts.txt is missing", "Copy Aerosine's whole data folder into mods\\Aerosine (not only "
               "Aerosine.asi). Without it the Mod Shop can't name or group parts.");
    m.info(carName(), c.readable ? util::fmt(i18n::tr("%zu slots read from the game.").c_str(), c.slots.size())
                                 : i18n::tr("The parts list is read from the game: build 1.0.2.1 only."));
    m.action("Full Upgrade", "The best engine, brakes, gearbox, suspension and intake the game lists for this "
             "vehicle. Its looks stay the same.", [] { fullUpgrade(); })
        .action("Back to Stock", "Puts back every part Aerosine changed on this vehicle (the last six vehicles you changed).",
                [] { backToStock(); })
        .action("Random Look", "A random part in every body, rim, tire, livery and light slot. Press again for "
                "another; Back to Stock undoes it.", [] { randomLook(); })
        .link("Vehicle Armour", g_armour, "The game's own bulletproof parts: glass, tyres and body armour (it also covers the "
              "engine), on any vehicle.")
        .markNew("0.14.5");  // D-E-N-U's #262 (#240): beside Random Look and Back to Stock, which also act on the whole car
    for (int g = 0; g < kGroupCount; ++g) {
        size_t n = 0;
        bool any = false;
        for (uint32_t s : c.slots) any = any || groupOf(s) == g, n += groupOf(s) == g && !tires::neverOffered(s) ? 1 : 0;
        if (!any && !g_everything) continue;
        if (g == kWheels) {
            m.link(kGroups[g], g_wheels, "Rims, tires, wheel size, width, camber, ride height, tire grip, brakes and "
                   "more; Bulletproof Tires.")
                .val([n] { return countText(n); });
            continue;
        }
        m.link(kGroups[g], g_groupPage, util::fmt(i18n::tr("%zu slots on this vehicle.").c_str(), n), [g] { g_group = g; })
            .val([n] { return countText(n); });
    }
    m.toggle("Show Every Slot", &g_everything, "Also the slots this vehicle doesn't list, so any part can go on any "
             "car. These skip the shop's check, so some may not show.", [] { ui::refresh(); })
        .exp();
}
}  // namespace

// ---- shared ---------------------------------------------------------------------------------------------------------
std::string slotName(uint32_t slot) {
    load();
    const auto it = g_slotIndex.find(slot);
    return it == g_slotIndex.end() ? util::fmt(i18n::tr("Slot %08X").c_str(), slot) : i18n::tr(g_slots[it->second].name);
}

std::string partName(uint32_t item) {
    load();
    const auto it = g_parts.find(item);
    return it == g_parts.end() ? util::fmt(i18n::tr("Part %08X").c_str(), item) : it->second;
}

// Spawn by Hash (0.12.0): a part by its item hash. The slot is the game's own answer (kItemSlot), so any part works,
// named or not; 0 when the game says it's no mod part (or the native is missing off build 1.0.2.1).
uint32_t slotOf(uint32_t item) {
    if (!item || !game::nativeOk(kItemSlot)) return 0;
    return vh::invoke<uint32_t>(kItemSlot, uint64_t(item));
}
bool named(uint32_t item) {
    load();
    return g_parts.count(item) > 0;
}
int fitByHash(uint32_t item) {
    const uint32_t slot = slotOf(item);
    if (!slot) return 0;
    const Vehicle v = game::vehicle();
    if (!game::exists(v)) return -1;
    fit(v, slot, item, true);  // the game's own add first: a part this car's kit doesn't list goes on too
    return 1;
}
std::vector<std::pair<uint32_t, std::string>> findParts(const std::string& text, size_t most) {
    load();
    std::vector<std::pair<uint32_t, std::string>> out;
    const std::vector<std::string> words = searchtext::terms(searchtext::fold(util::trim(text)));
    if (words.empty()) return out;
    for (const auto& [item, name] : g_parts) {
        const std::string l = searchtext::fold(name);
        bool all = true;
        for (const std::string& w : words) if (l.find(w) == std::string::npos) { all = false; break; }
        if (all) out.emplace_back(item, name);
    }
    std::sort(out.begin(), out.end(), [](const auto& a, const auto& b) { return a.second < b.second; });
    if (out.size() > most) out.resize(most);
    return out;
}

const std::vector<Kit> kNoKits;
const std::vector<Kit>& kitsOf(const std::string& model) {
    load();
    const auto it = g_kits.find(util::lower(model));
    return it == g_kits.end() ? kNoKits : it->second;
}

std::vector<uint32_t> knownSlots() {
    load();
    std::vector<uint32_t> out;
    for (const SlotInfo& s : g_slots) out.push_back(s.hash);
    return out;
}

// 0.14.2 (#363): an empty or unknown read is checked against the car's whole part list (ViceHook's getVehicleParts):
// a part the fit native refuses reads 00000000 in its slot and is still on the car.
int64_t readSlot(const Vehicle& v, uint32_t slot) {
    uint32_t item = 0;
    int64_t got = -1;
    if (const vmods::Info* in = infoOf(v))
        if (vmods::slot(*in, slot, &item)) got = item;
    if (got < 0 && game::nativeOk(kGetSlot)) {
        const uint32_t r = vh::invoke<uint32_t>(kGetSlot, v, uint64_t(slot));
        got = r == slot ? -1 : int64_t(r);
    }
    if (got <= 0 && apiParts())
        if (const uint32_t listedPart = listedOnCar(v, slot)) return listedPart;
    return got;
}

#ifndef _MSC_VER
void forgetCatalog() { dropCatalog(); }  // the simulator adds items to its catalog
#endif
size_t partsSignature(const Vehicle& v) {
    size_t h = 1469598103u;
    for (uint32_t id : nowParts(v).ids) h = (h ^ id) * 1099511628211ull;
    return h;
}

void forgetCar() {
    g_info = InfoCache{};
    forgetNowParts();
}

void beginBatch(const std::string& what) { g_batches.push_back({g_openBatch = g_nextBatch++, what, 0, 0, 0}); }
void endBatch() {
    for (size_t i = 0; i < g_batches.size(); ++i)
        if (g_batches[i].id == g_openBatch && g_batches[i].total == 0) g_batches.erase(g_batches.begin() + long(i));
    g_openBatch = 0;
}

int putBack(const Vehicle& v, const std::vector<std::pair<uint32_t, uint32_t>>& slots, const std::string& name) {
    if (!game::exists(v) || vpresets::unmoddable(v)) return 0;
    freshCatalog();
    g_info.at = 0;  // a car that was just made: its component looked up now
    setups::Car c;
    if (!readCar(v, &c)) return g_catalogState == 1 ? -1 : 0;
    setups::Slots to;
    for (const auto& s : slots)
        if (!s.second || !isSetup(s.second)) to[s.first] = s.second;  // a setup is never in a slot itself, its parts are
    askSetup(v, 0, 0, false, name, to);
    g_setups.back().saved = true;
    return 1;
}
bool changing(const Vehicle& v) { return stillChanging(v); }

void fit(const Vehicle& v, uint32_t slot, uint32_t item, bool anyPart) {
    if (!game::exists(v)) return;
    setups::Car c;
    if (item && isSetup(item) && readCar(v, &c)) return askSetup(v, slot, item, anyPart, itemName(item));  // 0.15.5
    const int64_t cur = readSlot(v, slot);
    if (!item && cur <= 0)
        if (const setups::Layer* l = layerOn(v, slot)) return askSetup(v, slot, 0, false, itemName(l->item));
    if (cur == int64_t(item)) return;
    pickedAlone(v, slot, item, cur);
    partsChange(v, ofWheel(slot));  // 0.15.5
    bool added = false;
    const char* how = "removed";
    if (vpresets::unmoddable(v)) {
        how = "this vehicle can't hold parts: not fitted";  // 0.15.5 (#492): the natives below would fault on it
    } else if (apiParts()) {
        // 0.14.2 (#363): ViceHook's add replaces the part in its slot and takes the ones the fit native refuses, so
        // nothing is taken off first (a part that didn't go on left the slot empty) and nothing piles up.
        if (item) {
            added = api().add(v, item) != FALSE;
            how = added ? "ViceHook's add" : "fit native";
            if (!added) nativeFit(v, item);
        } else if (cur > 0 && !api().remove(v, uint32_t(cur))) {
            nativeRemove(v, uint32_t(cur));
        }
        forgetNowParts();
    } else {
        if (cur > 0) nativeRemove(v, uint32_t(cur));
        if (item) {
            if (anyPart) added = gameAdd(v, item);
            if (!added) nativeFit(v, item);
            how = added ? "the game's add" : "fit native";
        }
    }
    util::log("mod shop: %s %s: %08llX -> %08X (%s)", slotName(slot).c_str(), item ? partName(item).c_str() : "off",
              (unsigned long long)(cur < 0 ? 0 : cur), item, how);
    // A newer part for the same slot replaces the one still waiting for its check (quick presses on a slot page).
    for (size_t i = 0; i < g_pending.size();) {
        if (g_pending[i].v == v && g_pending[i].slot == slot && !g_pending[i].batch) g_pending.erase(g_pending.begin() + long(i));
        else ++i;
    }
    g_pending.push_back({v, slot, item, util::now() + 0.4, added || !item, g_openBatch});
    for (Batch& b : g_batches) if (b.id == g_openBatch) ++b.total;
    readAgain();  // the page too
}

std::map<uint32_t, uint32_t> stockParts(const Vehicle& v, bool upgrades) {
    std::map<uint32_t, uint32_t> out;
    if (const Stock* s = stockOf(v, false))
        for (const auto& [slot, item] : s->items) if (!upgrades || upgradeSlot(slot)) out[slot] = item;
    return out;
}
// Mod Shop Anywhere's Extras tab: the parts of a full upgrade for each goal, and parts put on without a word (a preview).
bool upgradePlan(const Vehicle& v, int goal, std::map<uint32_t, uint32_t>* out) {
    out->clear();
    return upgradeParts(v, vperf::ready(v), vperf::Goal(goal), out);
}
int putParts(const Vehicle& v, const std::map<uint32_t, uint32_t>& parts, std::vector<uint32_t>* refused) {
    int n = 0;
    if (!apiParts() || !game::exists(v) || vpresets::unmoddable(v)) return -1;  // (#492: no part calls on one that can't hold any)
    for (const auto& [slot, item] : parts) {
        const int64_t cur = readSlot(v, slot);
        if (cur < 0 || cur == int64_t(item)) continue;
        if (item && isSetup(item)) {  // a set of parts goes on through askSetup alone (0.15.5): not one of these
            refused->push_back(slot);
            continue;
        }
        pickedAlone(v, slot, item, cur);
        partsChange(v, ofWheel(slot));  // the wheels are looked at afterwards, as after any other change (#363)
        if (item ? api().add(v, item) : api().remove(v, uint32_t(cur))) ++n;
        else refused->push_back(slot);
    }
    forgetNowParts();
    return n;
}

int buildMenu() {
    if (g_root >= 0) return g_root;
    g_root = ui::create("Mod Shop", "vehicle_shop");
    g_groupPage = ui::create("Mod Shop", "vehicle_shop");
    g_slotPage = ui::create("Slot", "vehicle_shop");
    g_moreParts = ui::create("Parts for This Vehicle", "vehicle_shop");
    g_everyPart = ui::create("Every Part in the Game", "vehicle_shop");
    g_wheels = ui::create("Wheels & Tires", "vehicle_wheels");
    // 0.14.5 (#262): "Vehicle Armour", not "Armour", which other languages translate as the body armour a player wears
    g_armour = ui::create("Vehicle Armour", "vehicle_shop");
    ui::get(g_armour).rebuild = buildArmour;
    for (int id : {g_root, g_groupPage, g_slotPage, g_moreParts, g_everyPart}) ui::get(id).remember = false;
    ui::get(g_wheels).rememberAs = "vehicle_shop";
    ui::get(g_root).rebuild = buildRoot;
    ui::get(g_groupPage).rebuild = buildGroup;
    ui::get(g_slotPage).rebuild = buildSlot;
    ui::get(g_moreParts).rebuild = buildMoreParts;
    ui::get(g_everyPart).rebuild = buildEveryPart;
    ui::get(g_wheels).rebuild = buildWheels;
    return g_root;
}

int wheelsMenu() {
    buildMenu();
    return g_wheels;
}

void tick(double now) {
    if (g_catalogState == 1) {  // the catalog by the game's slot native, a thousand a frame
        for (int k = 0; k < 1000 && g_classifyAt < g_catalog.size(); ++k, ++g_classifyAt) {
            const uint32_t h = g_catalog[g_classifyAt].hash;
            const uint32_t s = vh::invoke<uint32_t>(kItemSlot, uint64_t(h));
            if (s && s != h) g_bySlot[s].push_back(h);
            g_catalog[g_classifyAt].slot = s == h ? 0 : s;  // 0.15.5: setups go by it
        }
        if (g_classifyAt >= g_catalog.size()) {
            g_catalogState = 2;
            util::log("mod shop: catalog read by the slot native: %zu slots", g_bySlot.size());
            if (ui::isOpen() && ui::currentMenu() == g_everyPart) ui::refresh();
        }
    }
    bool reread = false;  // the car's part list read again once a frame for the checks due (it changed since)
    for (size_t i = 0; i < g_pending.size();) {
        Pending& p = g_pending[i];
        if (now < p.at) { ++i; continue; }
        if (!reread) { reread = true; forgetNowParts(); }
        if (!game::exists(p.v)) {
            finish(p.batch, false);
            g_pending.erase(g_pending.begin() + long(i));
            continue;
        }
        const int64_t got = readSlot(p.v, p.slot);
        const bool took = p.item ? got == int64_t(p.item) || onCar(p.v, p.item) : got <= 0;
        // The native refused it: the game's add, once. Not with ViceHook's part calls (their add already ran), nor in
        // Random Look (that add puts the part on beside the one there: quick presses piled tires and lift kits up).
        if (!took && p.item && !p.added && !apiParts() && !batchNoForce(p.batch) && gameAdd(p.v, p.item)) {
            util::log("mod shop: %s: %08X wasn't taken by the fit native (the slot holds %08llX): the game's add instead",
                      slotName(p.slot).c_str(), p.item, (unsigned long long)got);
            p.added = true;
            p.at = now + 0.4;
            ++i;
            continue;
        }
        if (!took) {
            util::log("mod shop: %s: %s (%08X) didn't show in its slot (it holds %08llX)", slotName(p.slot).c_str(),
                      partName(p.item).c_str(), p.item, (unsigned long long)got);
            if (!p.batch && !g_saidRefused) {
                g_saidRefused = true;  // once a session: the log has every one
                util::notify("The game didn't take %s on this vehicle (some parts and vehicles can't be changed)", partName(p.item).c_str());
            }
        }
        finish(p.batch, took);
        g_pending.erase(g_pending.begin() + long(i));
        if (ui::isOpen()) g_cur.at = 0;
    }
    setupsTick(now);
    repairWheels(now);
    for (size_t i = 0; i < g_stockChecks.size();) {
        const StockCheck c = g_stockChecks[i];
        if (now < c.at) { ++i; continue; }
        g_stockChecks.erase(g_stockChecks.begin() + long(i));
        forgetNowParts();
        const NowParts& n = nowParts(c.v);
        if (!n.ok) continue;
        auto has = [&n](uint32_t id) { return std::find(n.ids.begin(), n.ids.end(), id) != n.ids.end(); };
        int stillOn = 0, stillOff = 0;
        for (uint32_t id : c.want.off)
            if (has(id)) { ++stillOn; util::log("mod shop: Back to Stock: %s (%08X) is still on", partName(id).c_str(), id); }
        for (uint32_t id : c.want.on)
            if (!has(id)) { ++stillOff; util::log("mod shop: Back to Stock: %s (%08X) didn't go back on", partName(id).c_str(), id); }
        const int total = int(c.want.off.size() + c.want.on.size());
        util::log("mod shop: Back to Stock: %d of %d changes in place", total - stillOn - stillOff, total);
        util::notify(i18n::tr("Back to Stock: %d of %d parts back as they were").c_str(), total - stillOn - stillOff, total);
        if (ui::isOpen()) g_cur.at = 0;
    }
    // Bulletproof Tires, on whatever you drive (twice a second).
    static double s_next = 0;
    if (g_bulletproof && now >= s_next) {
        s_next = now + 0.5;
        const Vehicle v = game::vehicle();
        if (game::exists(v)) VEHICLE::SET_VEHICLE_TYRES_CAN_BURST(v, FALSE);
    }
}

}  // namespace vshop
