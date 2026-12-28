// Kerosene - Heat (Player > Wanted Level > Heat): Clear Heat, Clear Identification, and the icon switches.
//
// 0.11.0, from Gamen0ut's pull request #62 (the research and the record layout are his: research/heat/NOTES.md).
//
// After the stars are gone, GTA VI's police keep searching where the crime happened: the red "heat" stars under the
// minimap, which step down (3, 2, 1) until the game says "Heat cleared", and the profiling icons under them: what the
// police know about you (clothing, appearance, vehicle, weapon). No native ends it: the natives the scripts use for
// crimes and incidents didn't touch it, and none of them is called when the game clears it (traced in game). The heat
// lives in police records in the game's memory (16-byte aligned):
//
//   record +0x00   1, then a small count (1 / 1 in most heats, 2 / 1 in a heat set from 6 stars)
//   record +0x10   appearance: hair, face, hat, glasses (item hashes, to +0x2F)
//   record +0x30   clothing: shirt, trousers (to +0x3B); +0x3C the weapon group: erasing it didn't take the weapon icon
//                  away (a live check: a weapon in your hands in the area)
//   record +0x70   the vehicle model the police saw, and a hash after it (empty on foot)
//   record +0xC0   a count, then a second one up to it: 6 / 1 and 6 / 5 while the stars are still on, 6 / 6,
//                  7 / 7, 9 / 9 once only the heat is left (#113)
//   record +0xD0   the heat tier, one of six hashes (1 DCE6E966 ... 6 9326A70C, the criminal-status tiers worldsmith by
//                  worldsmithh lists), and 0x6B1418B5 after it
//
// Checked in game on 1.0.2.1 (larp, 2026-12-10, #62): the tier set to 0 in every record -> "Heat cleared" at once; each
// part of the description set to 0 -> its icon goes while the heat goes on, and comes back when the values are written
// back (clothing, appearance, vehicle). Setting the tier one up or down didn't move the red stars on the HUD (left out).
//
// The records have no fixed address, so the first option looks for them (heat_scan.h): writable private memory below
// 8 GB (where every record seen was). The records found are kept while they still hold a heat tier, so the switches
// after the first one act at once, with no search. A record is only taken when the head, the count, the tier and its
// tag match; it is checked again before every write, and each write is a compare-and-swap of the value read (under
// SEH), so memory the game has since reused is never written. Game build 1.0.2.1 only.
//
// 0.14.2 (#368, Vektor010's log): the search took 47-87 s for 5.1-5.5 GB, 4 ms a frame on the jobs fiber, and every
// spawn, loadout and wardrobe change waited behind it ("Still working on the last request"). Now:
//   - it runs on a thread of its own (below normal priority, no natives, it only reads), and nothing queues behind it.
//     It hands the records it finds to the UI fiber (tick, every frame), which checks them again and does every write,
//     as before, on the script thread.
//   - it reads only the memory in the game's working set (heatscan::Pages::Resident): the police records are memory the
//     game uses. The rest (paged out, or never touched: reading those makes Windows give them RAM, which grew the game
//     by gigabytes) is left out; the log says how much.
//   - the regions the last records were in are searched first, so the next heat's records turn up at once.
//   - a request while a search runs joins it (one more search after it) instead of "still looking".
// Clear Wanted Level (player.cpp) asks for the heat with clearAsync and goes on: it doesn't wait for the search either.
//
// ViceHook 0.29.0 has the heat as game fields (police.heat_tier, police.known_look.appearance / .clothing / .vehicle:
// its heatfields.cpp walks the game's own table, no memory scan). When they're there they are used instead of the
// search, and the search below stays as the fallback for an older ViceHook, another game build, or a field call that
// fails (fieldPass). The fields need the script thread (they call the game's lookups): every caller here is on the UI
// fiber, which is a script fiber. heat_tier takes 0 only (the game's own clear), a look takes 0 (hidden, kept) or 1.
#include "kerosene.h"
#include "heat_scan.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace heat {
namespace {
using heatscan::isRecord;
using heatscan::kTierOff;
using heatscan::peek;
using heatscan::swap32;
using heatscan::tierOf;
constexpr size_t kFaceFrom = 0x10, kFaceTo = 0x30;      // hair, face, hat, glasses: the appearance icon
constexpr size_t kOutfitFrom = 0x30, kOutfitTo = 0x3C;  // shirt, trousers: the clothing icon
constexpr size_t kCarFrom = 0x70, kCarTo = 0x78;        // the vehicle model the police saw, and a hash after it
constexpr int kMaxRecords = 32;
constexpr size_t kMaxHot = 8;                           // regions remembered to search first
constexpr double kRetry = 1.5;                          // Clear Wanted: none found as the stars went, looked for again

int level(uintptr_t r) {
    uint32_t t = 0;
    return isRecord(r, &t) ? tierOf(t) : 0;
}

// ---- the search thread ---------------------------------------------------------------------------------------------
// Order: what one search goes through. Out: what it found, under g_mx (the thread adds, the UI fiber takes).
struct Order {
    int gen = 0;
    std::vector<heatscan::Range> hot;   // searched first
#if defined(_WIN32) && defined(_MSC_VER)
    HMODULE self = nullptr;             // the thread's own reference to Kerosene (FreeLibraryAndExitThread)
#endif
};
struct Out {
    int gen = 0;
    std::vector<uintptr_t> found;       // records not taken by the UI fiber yet
    bool done = false;
    heatscan::Stats mem;
    double secs = 0;
    int records = 0;
    bool viaFields = false;             // answered by fieldPass, not a search
};
std::mutex g_mx;
Out g_out;
std::atomic<bool> g_stop{false};        // Kerosene unloading: a search ends at its next chunk

// A plugin reload's new copy runs the game now: this one's search stops (its thread holds this copy loaded).
bool stopping() {
    if (!g_stop && instance::otherCopyOwns()) g_stop = true;
    return g_stop;
}

void searchMain(const Order& o) {
    const double t0 = util::now();
    uintptr_t seen[kMaxRecords];
    int n = 0;
    auto on = [&](uintptr_t r, uint32_t) {
        for (int i = 0; i < n; ++i) if (seen[i] == r) return true;
        seen[n++] = r;
        {
            std::lock_guard<std::mutex> lk(g_mx);
            if (g_out.gen == o.gen) g_out.found.push_back(r);
        }
        return n < kMaxRecords;
    };
    heatscan::Stats mem;
    bool go = !stopping();
    for (const heatscan::Range& h : o.hot)  // where the last records were
        if (go) go = heatscan::search(h.from, h.to, heatscan::Pages::Resident, nullptr, 0, g_stop, mem, on) && !stopping();
    if (go) heatscan::search(heatscan::kScanFrom, heatscan::kScanTo, heatscan::Pages::Resident, o.hot.data(), o.hot.size(), g_stop, mem, on);
    std::lock_guard<std::mutex> lk(g_mx);
    if (g_out.gen != o.gen) return;
    g_out.mem = mem;
    g_out.secs = util::now() - t0;
    g_out.records = n;
    g_out.done = true;
}

#if defined(_WIN32) && defined(_MSC_VER)
DWORD WINAPI threadMain(LPVOID p) {
    Order* o = static_cast<Order*>(p);
    const HMODULE self = o->self;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);  // the game's threads first
    searchMain(*o);
    delete o;
    FreeLibraryAndExitThread(self, 0);
    return 0;
}
// False: no thread (the search is over, with nothing).
bool launch(Order* o) {
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&threadMain), &o->self)) {
        delete o;
        return false;
    }
    HANDLE t = CreateThread(nullptr, 256 * 1024, threadMain, o, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (!t) {
        FreeLibrary(o->self);
        delete o;
        return false;
    }
    CloseHandle(t);
    return true;
}
#else
bool launch(Order* o) {  // the simulator: the search runs at once, and the UI fiber takes its answer next frame
    searchMain(*o);
    delete o;
    return true;
}
#endif

void unloadNow() { g_stop = true; }  // ViceHook's unload handler: a search under way ends (its thread holds Kerosene)

// ---- the records found last, kept while they're still records with a heat tier ------------------------------------
// A part of the description hidden (an icon switched off) is saved per record, and written back when it's switched on.
struct Part {
    size_t from, to;
    uint32_t saved[8];
    bool hidden;
};
struct Rec {
    uintptr_t at;
    Part face{kFaceFrom, kFaceTo, {}, false}, outfit{kOutfitFrom, kOutfitTo, {}, false}, car{kCarFrom, kCarTo, {}, false};
};
std::vector<Rec> g_recs;
std::vector<heatscan::Range> g_hot;     // the regions records were found in, the latest first
bool g_outfitIcon = true, g_faceIcon = true, g_carIcon = true;
double g_nextCheck = 0;

// The requests (UI fiber only).
bool g_searching = false;               // a search is out
int g_gen = 0;
bool g_again = false;                   // a request came while it ran: one more search after it
bool g_clearing = false;                // every record seen is cleared, until the requests are answered
int g_cleared = 0, g_top = 0;           // what the clearing did so far: records, highest heat level
int g_retries = 0;                      // searches left when none is found (Clear Wanted as the stars go)
double g_retryAt = 0;                   // when the next of them starts (0: none waiting)
bool g_iconsReq = false;                // the switches, applied when the search ends
bool g_fieldHeat = false;               // the last fieldPass found a heat (its records are ViceHook's: g_recs stays empty)
int g_fieldLeft = 0;                    // the tier the fields read when a clear went on to the search (0: it didn't)
bool g_heatUnseen = false;              // a field heat whose end no read has seen yet: a field call failed since (tick asks again)
std::vector<std::function<void(int, int, bool)>> g_waiting;  // clearAsync's callers

bool busy() { return g_searching || g_retryAt > 0 || g_clearing; }

// Drops the records that are gone or cleared. When the heat has ended (records known, none left) and it isn't the
// player's own switch being applied, the icons are the game's again: every switch back on, for the next heat.
void forgetGone(bool heatEnded = true) {
    if (g_recs.empty()) return;
    g_recs.erase(std::remove_if(g_recs.begin(), g_recs.end(), [](const Rec& r) { return level(r.at) == 0; }), g_recs.end());
    if (g_recs.empty() && heatEnded) g_outfitIcon = g_faceIcon = g_carIcon = true;
}

void hide(uintptr_t r, Part& p) {
    if (p.hidden) return;
    uint32_t cur[8] = {};
    const size_t n = (p.to - p.from) / 4;
    if (!peek(r + p.from, cur, n * 4)) return;
    for (size_t k = 0; k < n; ++k) p.saved[k] = cur[k] && swap32(r + p.from + 4 * k, cur[k], 0) ? cur[k] : 0;
    p.hidden = true;
}

void show(uintptr_t r, Part& p) {
    if (!p.hidden) return;
    for (size_t k = 0; k < (p.to - p.from) / 4; ++k)
        if (p.saved[k]) swap32(r + p.from + 4 * k, 0, p.saved[k]);  // only where it's still erased
    p.hidden = false;
}

// Makes every known record match the switches. Each record is checked again first: one whose heat ended is dropped,
// never written (the game may have reused its memory).
void applyIcons() {
    forgetGone(false);
    for (Rec& r : g_recs) {
        if (!isRecord(r.at)) continue;
        if (g_faceIcon) show(r.at, r.face); else hide(r.at, r.face);
        if (g_outfitIcon) show(r.at, r.outfit); else hide(r.at, r.outfit);
        if (g_carIcon) show(r.at, r.car); else hide(r.at, r.car);
    }
}

const char* onOff(bool on) { return on ? "on" : "off"; }
void notifyIcons() {
    const int n = g_recs.empty() ? 1 : int(g_recs.size());  // the fields give no count of records: one heat
    util::notify(n == 1 ? "Clothing icon %s, appearance icon %s, vehicle icon %s (%d police record)"
                        : "Clothing icon %s, appearance icon %s, vehicle icon %s (%d police records)",
                 i18n::tr(onOff(g_outfitIcon)).c_str(), i18n::tr(onOff(g_faceIcon)).c_str(), i18n::tr(onOff(g_carIcon)).c_str(), n);
}

bool supported() {
    if (getGameVersion() == KEROSENE_GAME_BUILD) return true;
    util::notify("Heat: needs game build 1.0.2.1");
    return false;
}

// A record's heat level to 0 (checked again first; a compare-and-swap of the tier read).
void clear(uintptr_t r) {
    uint32_t tier = 0;
    if (isRecord(r, &tier) && swap32(r + kTierOff, tier, 0)) {
        ++g_cleared;
        g_top = std::max(g_top, tierOf(tier));
    }
}

void rememberRegion(uintptr_t r) {
    heatscan::Range rg{};
    if (!heatscan::regionOf(r, &rg)) return;
    g_hot.erase(std::remove_if(g_hot.begin(), g_hot.end(), [&](const heatscan::Range& h) { return h.from < rg.to && rg.from < h.to; }),
                g_hot.end());
    g_hot.insert(g_hot.begin(), rg);
    if (g_hot.size() > kMaxHot) g_hot.resize(kMaxHot);
}

// A record the search found: checked again, kept, and cleared if a clear is asked for.
void take(uintptr_t r) {
    if (!isRecord(r)) return;
    if (g_recs.size() < size_t(kMaxRecords) && std::none_of(g_recs.begin(), g_recs.end(), [r](const Rec& k) { return k.at == r; })) {
        g_recs.push_back(Rec{r});
        rememberRegion(r);
    }
    if (g_clearing) clear(r);  // kept or not
}

// ---- ViceHook 0.29.0's game fields: the heat without a memory search ------------------------------------------------
constexpr const char* kTierField = "police.heat_tier";
constexpr const char* kLookField[3] = {"police.known_look.appearance", "police.known_look.clothing", "police.known_look.vehicle"};

// Looked up with GetProcAddress, as the other calls newer than this SDK's oldest ViceHook are (input.cpp, hud.cpp):
// a ViceHook without them leaves the pointers null and every request goes to the memory search.
struct FieldFns {
    int (*info)(const char*, char*, int) = nullptr;
    BOOL (*get)(Entity, const char*, double*) = nullptr;
    BOOL (*set)(Entity, const char*, double) = nullptr;
};
const FieldFns& fieldFns() {
    static const FieldFns f = [] {
        FieldFns r;
        if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll")) {
            r.info = reinterpret_cast<decltype(r.info)>(reinterpret_cast<void*>(GetProcAddress(vh, "gameFieldInfo")));
            r.get = reinterpret_cast<decltype(r.get)>(reinterpret_cast<void*>(GetProcAddress(vh, "gameFieldGet")));
            r.set = reinterpret_cast<decltype(r.set)>(reinterpret_cast<void*>(GetProcAddress(vh, "gameFieldSet")));
        }
        if (!r.info || !r.get || !r.set) r = FieldFns{};
        return r;
    }();
    return f;
}
bool fieldGet(const char* name, double* v) { return fieldFns().get && fieldFns().get(Entity{}, name, v); }
bool fieldSet(const char* name, double v) { return fieldFns().set && fieldFns().set(Entity{}, name, v); }

// "" when the fields can be used; else why not (gameFieldInfo: -1 an older ViceHook, 0 this game build's code differs).
std::string fieldsWhy() {
    if (!fieldFns().info) return "this ViceHook has no game fields";
    char what[200] = "";
    return fieldFns().info(kTierField, what, sizeof what) == 1 ? std::string() : std::string(what[0] ? what : "gameFieldInfo gave nothing");
}

// The switches to the game: a look off is hidden (ViceHook keeps it), on is given back. False when a call fails: the
// writes before it stand, so the switches are then read back from the game and show what it has.
bool applyLooks() {
    bool* const sw[3] = {&g_faceIcon, &g_outfitIcon, &g_carIcon};
    for (int i = 0; i < 3; ++i)
        if (!fieldSet(kLookField[i], *sw[i] ? 1.0 : 0.0)) {
            util::log("heat: game field %s = %d failed", kLookField[i], *sw[i] ? 1 : 0);
            for (int j = 0; j < 3; ++j) {
                double v = 0;
                if (fieldGet(kLookField[j], &v)) *sw[j] = v != 0;
            }
            return false;
        }
    return true;
}

// One request through the fields, standing in for one search: the clear (tier 0, the game's own) when one is asked for,
// the heat noted for the switches; the answer is queued like a search's, so pump and finish go on as before. False:
// the fields can't be used or a call failed, and this request goes to the memory search (the log line says which path).
bool fieldPass() {
    const bool had = g_fieldHeat || g_heatUnseen;  // a field heat seen before: if it has ended since, the switches go back as tick does it
    g_fieldHeat = false;
    g_fieldLeft = 0;
    g_heatUnseen = had;  // kept through every "return false" below (the search can't see this heat end); dropped when the pass answers
    const std::string why = fieldsWhy();
    if (!why.empty()) {
        util::log("heat: path = memory search (ViceHook game fields not usable: %s)", why.c_str());
        return false;
    }
    double tier = 0;
    if (!fieldGet(kTierField, &tier)) {
        util::log("heat: path = memory search (gameFieldGet %s failed)", kTierField);
        return false;
    }
    if (had && tier == 0) g_outfitIcon = g_faceIcon = g_carIcon = true;  // ended before tick's once-a-second check saw it
    bool cleared = false;
    if (g_clearing && tier > 0) {
        if (!fieldSet(kTierField, 0.0)) {
            util::log("heat: path = memory search (gameFieldSet %s = 0 failed)", kTierField);
            g_fieldLeft = int(tier);
            return false;
        }
        double left = 0;  // the set clears the player's record only: read back, so a clear that changed nothing isn't reported as one
        if (!fieldGet(kTierField, &left) || left > 0) {
            util::log("heat: path = memory search (game fields: tier %d after the game's own clear, was %d)", int(left), int(tier));
            g_fieldLeft = int(left > 0 ? left : tier);
            return false;
        }
        cleared = true;
        ++g_cleared;
        g_top = std::max(g_top, int(tier));
        g_outfitIcon = g_faceIcon = g_carIcon = true;  // the heat is over: the icons are the game's again, as forgetGone does
    }
    g_fieldHeat = tier > 0 && !cleared;
    util::log("heat: path = ViceHook game fields: heat tier %d%s", int(tier), cleared ? " -> 0 (cleared by the game's own clear)" : g_clearing ? " (no heat to clear)" : "");
    std::lock_guard<std::mutex> lk(g_mx);
    g_out = Out{};
    g_out.gen = ++g_gen;
    g_out.done = g_out.viaFields = true;
    g_heatUnseen = false;
    g_searching = true;  // pump answers it next frame
    return true;
}

void startSearch() {
    if (g_stop) return;
    if (fieldPass()) return;
    static const bool s_unloadHandler = util::onPluginUnload(&unloadNow);
    (void)s_unloadHandler;
    auto* o = new Order;
    o->hot = g_hot;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        g_out = Out{};
        g_out.gen = o->gen = ++g_gen;
    }
    g_searching = true;
    if (!launch(o)) {
        util::log("heat: the search thread didn't start");
        std::lock_guard<std::mutex> lk(g_mx);
        g_out.done = true;
    }
}

// Every request answered: the clear's callers, then the switches.
void finish() {
    if (g_clearing) {
        forgetGone();
        util::log("heat: %d record(s) cleared (highest heat level %d)", g_cleared, g_top);
        double tier = 0;  // the game may take a moment to end the heat after the search's writes, so this is said in the log only
        if (g_cleared > 0 && !g_fieldHeat && fieldsWhy().empty() && fieldGet(kTierField, &tier) && tier > 0)
            util::log("heat: the search cleared its records and police.heat_tier still reads %d", int(tier));
        auto waiting = std::move(g_waiting);
        g_waiting.clear();
        const int cleared = g_cleared, top = g_top;
        g_clearing = false;
        g_cleared = g_top = 0;
        g_retries = 0;
        for (auto& f : waiting) f(cleared, top, true);
    }
    if (g_iconsReq) {
        g_iconsReq = false;
        forgetGone(false);
        const bool fields = g_fieldHeat || g_heatUnseen;  // a field heat, seen by this pass or by an earlier one: ViceHook has its hidden looks
        if (g_recs.empty() && !fields) {
            g_outfitIcon = g_faceIcon = g_carIcon = true;
            util::notify("No heat: the icons only show while the police are searching");
        } else {
            const bool refused = fields && !applyLooks();  // the switches are the game's own after a refusal
            if (!g_recs.empty()) applyIcons();
            if (refused) util::notify("Heat: the game refused an icon change (see ViceHook.log)");
            else notifyIcons();
        }
    }
}

// UI fiber, every frame: the records the search found so far, and what follows when it ends.
void pump(double now) {
    if (!g_searching) {
        if (g_retryAt > 0 && now >= g_retryAt) {
            g_retryAt = 0;
            startSearch();
        }
        return;
    }
    std::vector<uintptr_t> got;
    Out end;
    bool done = false;
    {
        std::lock_guard<std::mutex> lk(g_mx);
        got.swap(g_out.found);
        done = g_out.done;
        if (done) end = g_out;
    }
    for (uintptr_t r : got) take(r);
    if (!done) return;
    g_searching = false;
    if (!end.viaFields)
        util::log("heat: path = memory search: searched %llu MB in memory in %.2f s (%llu MB not in memory left out): %d candidate(s), %d police record(s)",
                  (unsigned long long)(end.mem.searched >> 20), end.secs, (unsigned long long)(end.mem.left >> 20), end.mem.candidates,
                  end.records);
    if (g_stop) return;
    if (g_again) {  // a request came during it: its records may be where this one had already been
        g_again = false;
        startSearch();
        return;
    }
    if (g_clearing && g_cleared == 0 && g_retries > 0) {  // none yet: the heat may start a moment after the stars go
        --g_retries;
        g_retryAt = now + kRetry;
        const auto waiting = g_waiting;  // a copy: a caller may ask again from its callback
        for (auto& f : waiting) f(0, 0, false);
        return;
    }
    finish();
}

// The switches to the records: at once when they're known, otherwise after a search.
void icons() {
    if (!supported()) { g_outfitIcon = g_faceIcon = g_carIcon = true; return; }
    if (busy()) { g_iconsReq = true; return; }  // applied when the search ends, as the switches are then
    forgetGone(false);
    // Not while a field heat is on: ViceHook may have a look it hid, which the records here can't give back.
    if (!g_recs.empty() && !g_fieldHeat && !g_heatUnseen) {
        applyIcons();
        notifyIcons();
        return;
    }
    g_iconsReq = true;
    startSearch();
}
}  // namespace

// Every record's heat level to 0: the known ones at once (the game ends the heat as soon as they're 0), then any others
// a search finds. done(cleared, top, final) on the UI fiber: final once every search is over; before that (final false)
// when a search found none and another follows (retries: Clear Wanted, whose heat may start as the stars go). cleared -1:
// not game build 1.0.2.1 (done is called at once). Clear Wanted Level (0.12.1, from Syarx's #85) asks for it after the
// stars; Clear Heat too.
void clearAsync(std::function<void(int, int, bool)> done, int retries) {
    if (getGameVersion() != KEROSENE_GAME_BUILD) {
        if (done) done(-1, 0, true);
        return;
    }
    g_clearing = true;
    g_retries = std::max(g_retries, retries);
    for (const Rec& r : g_recs) clear(r.at);
    if (done) g_waiting.push_back(std::move(done));
    if (g_searching) {
        g_again = true;
    } else {
        g_retryAt = 0;
        startSearch();
    }
}

void clearHeat() {
    if (!supported()) return;
    clearAsync([](int cleared, int top, bool final) {
        if (!final) return;
        double tier = 0;  // the game's own clear didn't end it and the search took over: say what the game reads now, not "cleared"
        if (g_fieldLeft > 0 && fieldGet(kTierField, &tier) && tier > 0) return util::notify("Heat: the game still reports heat level %d after the clear (see ViceHook.log)", int(tier));
        if (cleared > 0) util::notify(cleared == 1 ? "Heat cleared (%d police record, heat level %d)" : "Heat cleared (%d police records, heat level %d)", cleared, top);
        else util::notify("No heat to clear");
    }, 0);
}

void clearIdentification() {
    g_outfitIcon = g_faceIcon = g_carIcon = false;
    icons();
}

std::string levelText() {
    if (busy()) return "...";
    double tier = 0;
    if (fieldsWhy().empty() && fieldGet(kTierField, &tier)) return tier > 0 ? util::fmt("%d", int(tier)) : std::string("-");
    int h = 0;
    for (const Rec& r : g_recs) h = std::max(h, level(r.at));
    return h ? util::fmt("%d", h) : std::string("-");
}

bool* outfitIcon() { return &g_outfitIcon; }
bool* faceIcon() { return &g_faceIcon; }
bool* carIcon() { return &g_carIcon; }
void iconsChanged() { icons(); }

bool hideKnown(bool face, bool outfit, bool car) {
    double tier = 0;
    if (getGameVersion() != KEROSENE_GAME_BUILD || !fieldsWhy().empty() || !fieldGet(kTierField, &tier) || tier <= 0) return false;
    if (face) g_faceIcon = false;
    if (outfit) g_outfitIcon = false;
    if (car) g_carIcon = false;
    g_fieldHeat = true;  // tick gives the switches back when this heat ends
    return applyLooks();
}

void tick(double now) {  // UI fiber: the search's answers every frame; once a second, drops the records the game has ended
    pump(now);
    if ((g_fieldHeat || g_heatUnseen) && now >= g_nextCheck && !busy()) {  // the fields' heat ended by itself: the icons are the game's again (forgetGone's job below)
        double tier = 0;
        if (fieldGet(kTierField, &tier) && tier == 0) {
            g_fieldHeat = g_heatUnseen = false;
            g_outfitIcon = g_faceIcon = g_carIcon = true;
            if (!g_recs.empty()) applyIcons();  // records the search kept get the switches back too
        }
        if (g_recs.empty()) { g_nextCheck = now + 1.0; return; }  // else the search's records get their check below
    }
    if (now < g_nextCheck || busy() || g_recs.empty()) return;
    g_nextCheck = now + 1.0;
    forgetGone();
}

#if !(defined(_WIN32) && defined(_MSC_VER))
void setTestMemory(const void* p, size_t n) {  // simulator only: the memory the search goes through
    heatscan::testMemory().clear();
    if (p && n) heatscan::testMemory().push_back({reinterpret_cast<uintptr_t>(p), reinterpret_cast<uintptr_t>(p) + n});
}
#endif

}  // namespace heat
