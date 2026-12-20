// Kerosene - addons: other plugins that add pages and items to the menu (include\kerosene_addon.h, docs\ADDONS.md).
//
// An addon page is an ordinary ui::Menu whose items are rebuilt from the addon's own item list each time the page
// is entered, so a page can change while it is open and no raw pointer into the addon's memory is ever kept.
//
// The addon API is by NaVAWU (github.com/NaVAWU), pull request #30, ported to 0.10.0 on merge: translated labels,
// %% in number formats, the fault and data-reload fixes listed in CHANGELOG.md. API 1.2 (0.12.1), spawning through
// Kerosene, is Kyuhl's pull request #102 (github.com/Kyuhl), ported to 0.12.1 on merge: see spawn() below.
#include "kerosene.h"

extern bool g_unloaded;  // main.cpp: Unload Kerosene was used (nothing new is started after that)

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <deque>
#include <map>
#include <string_view>

extern HMODULE g_module;  // main.cpp: Kerosene.asi, for ViceHook's event bus
#include <memory>
#include <type_traits>
#include <utility>

namespace addons {
// (API 1.3) after the event bus code, near the end of the file
int32_t KEROSENE_CALL api_emit_event(void* ctx, const char* name, const char* json);
int32_t KEROSENE_CALL api_subscribe_named(void* ctx, const char* name, KeroEventFn fn, void* user);
bool validEventName(const char* n, bool pattern);
namespace bus { void announce(uint32_t type, const void* data, size_t size); }
static void emit(uint32_t type, const void* data, size_t size);
namespace {
// Settings kept in settings.ini (the Addon Settings page).
struct Config {
    bool enabled = true;
    int jobCap = 8;                 // pending jobs per addon
    int faultLimit = 3;             // faults inside faultWindow seconds that switch an addon off
    int faultWindow = 30;
    int slowMs = 5;                 // a callback slower than this is logged (0: never)
    int maxItems = 128;             // items shown at once on one page
    int maxPages = 32;              // pages per addon
    int maxSubs = 32;               // event subscriptions per addon
    int notifyMs = 400;             // least time between two notifications of one addon
    int logLines = 40;              // log lines per 10 s per addon
    int maxEvents = 64;             // events waiting for the UI fiber
    int maxData = 2000;             // vehicles, peds and scenarios one addon may add, each
    int maxSpawns = 64;             // (API 1.2) entities one addon's spawn calls may have alive at once
    int maxHuds = 16;               // (API 1.3) HUD widgets per addon
    int maxTextures = 256;          // (API 1.3) pictures per addon (texture_load, texture_create)
    int maxHotkeys = 32;            // (API 1.3) hotkeys per addon (register_hotkey)
    int maxServices = 64;           // (API 1.3) services and interfaces per addon (publish, publish_interface)
    bool saveValues = true;         // remember the values of items an addon asked to be saved
    std::vector<std::string> off;   // ids the user switched off
} g_cfg;

bool contains(const std::vector<std::string>& v, const std::string& s) { return std::find(v.begin(), v.end(), s) != v.end(); }

// Active: running. Disabled: switched off (by the user, or all addons are). Gone: its module was unloaded.
// Rejected: init failed. Faulted: switched off after repeated faults. Replaced: switched off and on again, a newer record took its place.
enum class State { Active, Gone, Rejected, Disabled, Replaced, Faulted, Waiting };  // Waiting (API 1.3): on, but something it needs isn't running
enum class Kind { Action, Toggle, Int, Float, List, Link, Info, Header, Text, Hotkey };

struct AItem {
    Kind kind = Kind::Action;
    std::string label, desc, fmt;
    std::vector<std::string> opts;
    bool b = false;
    int i = 0, imin = 0, imax = 0, istep = 1;
    float f = 0, fmin = 0, fmax = 0, fstep = 0.1f;
    int badge = KEROSENE_BADGE_NONE;
    bool removed = false;
    bool hidden = false;
    KeroMenu target = 0;
    uint32_t hotkey = 0;  // (API 1.3) Hotkey rows: the hotkey it shows and changes
    KeroActionFn onAction = nullptr;
    KeroToggleFn onToggle = nullptr;
    KeroIntFn onInt = nullptr;
    KeroFloatFn onFloat = nullptr;
    KeroTextFn onText = nullptr;
    KeroStringFn onString = nullptr;
    std::string text, prompt;  // Text items: the value and what the prompt asks
    bool saved = false;        // item_set_saved: the value is kept in the addon's values.ini
    std::string saveKey;
    void* user = nullptr;
};

constexpr size_t kMaxSlots = 4096;  // items added to one page since it was last cleared (removed ones keep their slot)

struct AMenu {
    int ui = -1;  // id in ui::
    std::string title;
    std::deque<std::unique_ptr<AItem>> items;     // a slot number is the position + 1
    std::deque<std::unique_ptr<AItem>> graveyard; // cleared items, kept until the end of the frame (the ui may still point at them)
    uint8_t gen = 0;                              // bumped by menu_clear: older handles stop working
    int live = 0;                                 // items not removed (what the Max Items Per Page limit counts)
    bool visible = true;
};

// A KeroItem: page (7 bits), generation (8 bits), slot (17 bits).
KeroItem makeHandle(KeroMenu menu, uint8_t gen, uint32_t slot) { return (menu << 25) | (uint32_t(gen) << 17) | slot; }

struct Subscription {
    int32_t handle;
    uint32_t type;
    KeroEventFn fn;
    void* user;
    std::string pattern;  // (API 1.3) KEROSENE_EVENT_NAMED: a name, "prefix*" or "*"
};

// (API 1.3) One line of an addon's KEROSENE_ADDON_REQUIRES: "io.github.you.multiplayer >= 1.2", "? id", "! id < 2".
enum { kEq, kGe, kGt, kLe, kLt };
struct Cond { int op; std::string ver; };
struct Need {
    char kind = 0;            // 0: it needs it; '?': it starts after it when it's there; '!': it can't run beside it
    std::string id, line;     // line: as written
    std::vector<Cond> conds;  // every one must hold; none: any version
};

struct Addon {
    Addon(const Module& m, const KeroseneAddonInfoV1& i) : mod(m), info(i), on(!contains(g_cfg.off, i.id)) {}
    Module mod;
    KeroseneAddonInfoV1 info;
    KeroseneApiV1 api{};
    State state = State::Active;
    bool on = true;  // the user's switch for this addon
    std::deque<AMenu> menus;  // KeroMenu is the index + 1
    KeroTickFn tick = nullptr;
    void* tickUser = nullptr;
    int pendingJobs = 0;
    std::vector<int> dirty;   // menus to rebuild at the end of the frame
    std::vector<double> faults;  // times of the latest faults
    std::string lastError;
    double lastSlowLog = -1e9;
    std::vector<Subscription> subs;
    int32_t nextSub = 0;
    double notifyAt = -1e9;               // last notification, for the rate limit
    double logWindow = -1e9;              // start of the current 10 s window of log lines
    int logCount = 0, logDropped = 0;
    std::vector<std::string> limitsSaid;  // limits already logged for this addon (once each)
    std::vector<std::string> data[4];     // lines added by add_data / add_location: vehicles, peds, scenarios, locations
    bool feeds = false;                   // it adds to Kerosene's lists (files or add_data): they are reloaded when it comes or goes
    int nextLoc = 1;
    util::Ini values;                     // saved values (values.ini in the addon's data folder)
    bool valuesLoaded = false, valuesDirty = false;
    double valuesAt = -1e9;               // last write
    std::vector<KeroItem> restore;        // items whose saved value is to be handed to the addon on the next tick
    std::vector<Entity> spawned;          // (API 1.2) made by its spawn calls; pruned of what is gone when it's at the limit
    bool drawOutsideSaid = false;         // (API 1.3) a draw_* call outside a widget's draw was logged
    // (API 1.3) dependencies and services
    std::vector<Need> needs;              // its KEROSENE_ADDON_REQUIRES lines
    std::string needsBad;                 // a line that can't be read: it never starts (said in its Waiting row)
    std::string waitWhy;                  // Waiting: why, in plain words
    std::string missing;                  // Waiting for an addon that isn't installed: its id (the Workshop may list it)
    bool waitSaid = false;                // the player was told once why it waits
    bool ran = false;                     // its init was called on this record: a new start takes a fresh one
    bool announced = false;               // its ADDON_STARTED went out: ADDON_STOPPED is told when it stops
    uint32_t startReason = KEROSENE_INIT_FIRST_START;
    uint64_t startSeq = 0;                // the order addons started in: they stop the other way round
    std::string lastReply = "null";       // what its latest call got back (call's *reply points into it)
    std::vector<std::string> callSaid;    // services it called that weren't there, logged once each
};

// An event waiting to be delivered on the UI fiber (spawns and model changes happen on the worker fiber).
struct Pending {
    uint32_t type;
    double time;
    std::vector<uint8_t> data;
    const Addon* except = nullptr;  // (API 1.2) not told: its own spawn call made this entity, and it has the handle
    std::string name, json, sender; // (API 1.3) KEROSENE_EVENT_NAMED
};

// (API 1.2) The addon whose job is running on the worker fiber, while that job's code runs. guarded() clears it around
// every other call into an addon (a tick, a row, an event on the UI fiber while the job waits) and puts it back after,
// so the spawn calls, which wait, work only from inside the calling addon's own job. On Windows the job's fiber is
// checked too, so a script fiber of the addon's own can't call in while its job waits. (Kyuhl's design, #102.)
Addon* g_jobAddon = nullptr;
#ifdef _WIN32
void* g_jobFiber = nullptr;
#endif
std::vector<Pending> g_pending;
bool g_menuWasOpen = false;
bool g_cleanWas = false;
bool g_dataDirty = false;  // an addon came or went: its vehicles, peds and scenarios are reloaded at the end of the frame

std::deque<std::unique_ptr<Addon>> g_addons;
int g_pageId = -1;
bool g_pageDirty = false;  // the Addons page lists something that changed

void fault(Addon& a, const char* what, unsigned code);
void slow(Addon& a, const char* what, double seconds);
// (API 1.3) dependencies and services: below fillApi, and resolve() after the starting and stopping code
void unpublishAll(Addon& a);
void tellStopped(Addon& a, State to);
void stopUsers(const Addon& p, const char* what);
void resolve();
bool g_shutting = false;     // Kerosene is unloading: addons stop in reverse order, nobody is told
bool g_resolveDirty = false; // an addon stopped: what waits may start now (resolve() at the next tick)
double g_childTime = 0;      // seconds the calls into addons nested in the current one took (theirs, not its)

#ifdef _WIN32
unsigned sehCall(void (*fn)(void*), void* arg) {
    unsigned code = 0;
    __try {
        fn(arg);
    } __except (code = GetExceptionCode(), EXCEPTION_EXECUTE_HANDLER) {
        return code ? code : 1;
    }
    return 0;
}
#endif
template <class F> void thunk(void* p) { (*static_cast<F*>(p))(); }

// Every call into an addon goes through here: a fault (access violation, thrown exception...) is caught and counted,
// and a slow call is logged. Returns false after a fault.
template <class F> bool guarded(Addon* a, const char* what, F&& f) {
    using Fn = std::remove_reference_t<F>;
    const double t0 = util::now();
    const double outer = g_childTime;  // (API 1.3) a service call inside is the provider's time, not this addon's
    g_childTime = 0;
    unsigned code = 0;
    Addon* const job = g_jobAddon;  // a job sets it inside f; every other call runs with none
    g_jobAddon = nullptr;
#ifdef _WIN32
    code = sehCall(thunk<Fn>, &f);
#else
    try { f(); } catch (...) { code = 1; }
#endif
    g_jobAddon = job;
    const double spent = util::now() - t0, own = spent - g_childTime;
    g_childTime = outer + spent;
    if (a) {
        if (code) fault(*a, what, code);
        else slow(*a, what, own);
    }
    return code == 0;
}

Addon* byContext(void* ctx) {
    for (auto& a : g_addons)
        if (a.get() == ctx && a->state == State::Active) return a.get();
    return nullptr;
}

std::string clip(const char* s, size_t chars) {
    std::string out;
    for (; s && *s; ++s)
        if (static_cast<unsigned char>(*s) >= 0x20 && *s != 0x7F) out += *s;
    return util::utf8Prefix(out, chars);
}

// A printf format for one number: exactly one conversion from `allowed` (flags, then a width and a precision of at
// most two digits each), with any text and %% around it; otherwise the default. Kept short: it is printed every frame
// (and passed through the translation lookup of util::fmt, whose translations are checked against the English).
std::string safeFmt(const char* f, const char* allowed, const char* def) {
    if (!f) return def;
    const std::string s = f;
    if (s.size() > 32) return def;
    auto digit = [](char c) { return c >= '0' && c <= '9'; };
    int conversions = 0;
    for (size_t i = 0; i < s.size(); ++i) {
        if (static_cast<unsigned char>(s[i]) < 0x20) return def;
        if (s[i] != '%') continue;
        if (i + 1 < s.size() && s[i + 1] == '%') { ++i; continue; }  // a literal percent sign
        size_t q = i + 1;
        while (q < s.size() && strchr("-+ 0#", s[q])) ++q;
        size_t d = q;
        while (q < s.size() && digit(s[q])) ++q;
        if (q - d > 2) return def;
        if (q < s.size() && s[q] == '.') {
            d = ++q;
            while (q < s.size() && digit(s[q])) ++q;
            if (q - d > 2) return def;
        }
        if (q >= s.size() || !strchr(allowed, s[q]) || ++conversions > 1) return def;
        i = q;
    }
    return conversions == 1 ? s : def;
}

bool validId(const char* id) {
    if (!id || !*id) return false;
    for (const char* p = id; *p; ++p)
        if (!isalnum(static_cast<unsigned char>(*p)) && *p != '.' && *p != '_' && *p != '-') return false;
    // The id names a folder: no "..", and no leading or trailing dot.
    return id[0] != '.' && id[strlen(id) - 1] != '.' && !strstr(id, "..");
}

// An addon hit one of the user's limits: said once in the log, so the author can find out why.
void limitReached(Addon& a, const char* what) {
    if (contains(a.limitsSaid, what)) return;
    a.limitsSaid.push_back(what);
    util::log("addon %s: the limit for %s is reached (Settings > Advanced > Addon Settings > Limits)", a.info.id, what);
}

AMenu* menuOf(Addon& a, KeroMenu m) { return m >= 1 && m <= a.menus.size() ? &a.menus[m - 1] : nullptr; }

AItem* itemOf(Addon& a, KeroItem h, int* menuIndex = nullptr) {
    const uint32_t mi = (h >> 25), gen = (h >> 17) & 0xFF, ii = (h & 0x1FFFF);
    if (!mi || !ii || mi > a.menus.size() || gen != a.menus[mi - 1].gen || ii > a.menus[mi - 1].items.size()) return nullptr;
    AItem& it = *a.menus[mi - 1].items[ii - 1];
    if (it.removed) return nullptr;
    if (menuIndex) *menuIndex = int(mi - 1);
    return &it;
}

// ---- saved values ----------------------------------------------------------------------------------------
std::wstring addonDirW(const Addon& a) {
    std::wstring d = util::dataDir() + L"addons\\";
    for (const char* c = a.info.id; *c; ++c) d += wchar_t(*c);  // ids are plain ASCII (validId)
    return d + L"\\";
}

std::string valueText(const AItem& it) {
    switch (it.kind) {
    case Kind::Toggle: return it.b ? "1" : "0";
    case Kind::Int: case Kind::List: return std::to_string(it.i);
    case Kind::Float: return util::fmt("%.6g", double(it.f));
    case Kind::Text: return it.text;
    default: return "";
    }
}

// Sets the item to a saved value (clamped like any value). False if it can't be read.
bool applyValue(AItem& it, const std::string& v) {
    switch (it.kind) {
    case Kind::Toggle: it.b = v == "1"; return true;
    case Kind::Int: it.i = std::min(std::max(int(strtol(v.c_str(), nullptr, 10)), it.imin), it.imax); return true;
    case Kind::List: it.i = std::min(std::max(int(strtol(v.c_str(), nullptr, 10)), 0), int(it.opts.size()) - 1); return true;
    case Kind::Float: {
        const float f = strtof(v.c_str(), nullptr);
        if (!std::isfinite(f)) return false;
        it.f = std::min(std::max(f, it.fmin), it.fmax);
        return true;
    }
    case Kind::Text: it.text = clip(v.c_str(), KEROSENE_MAX_TEXT); return true;
    default: return false;
    }
}

// A saved item changed: remember it (written a moment later, in addons::tick).
void noteChange(Addon& a, const AItem& it) {
    if (!it.saved || !g_cfg.saveValues) return;
    a.values.set(it.saveKey, valueText(it));
    a.valuesDirty = true;
}

void flushValues(Addon& a) {
    if (!a.valuesDirty) return;
    a.valuesDirty = false;
    a.valuesAt = util::now();
    CreateDirectoryW((util::dataDir() + L"addons\\").c_str(), nullptr);
    CreateDirectoryW(addonDirW(a).c_str(), nullptr);
    if (!a.values.save(addonDirW(a) + L"values.ini", "# Aerosine: values this addon asked to keep (page/label = value)\n"))
        util::log("addon %s: could not write values.ini", a.info.id);
}

void markDirty(Addon& a, int menuIndex) {
    if (std::find(a.dirty.begin(), a.dirty.end(), menuIndex) == a.dirty.end()) a.dirty.push_back(menuIndex);
}

// Does the addon's data folder hold lists or themes for Kerosene? (Only then are the lists reloaded when it starts.)
bool hasDataFiles(const Addon& a) {
    static const wchar_t* const kFiles[] = {L"vehicles.txt", L"peds.txt", L"scenarios.txt", L"locations.txt"};
    const std::wstring dir = addonDirW(a);
    for (const wchar_t* f : kFiles)
        if (util::fileExists(dir + f)) return true;
#ifdef _WIN32
    const DWORD at = GetFileAttributesW((dir + L"themes").c_str());
    return at != INVALID_FILE_ATTRIBUTES && (at & FILE_ATTRIBUTE_DIRECTORY);
#else
    return false;
#endif
}

// The addon stops being called; its pages say so the next time they are drawn.
void retire(Addon& a, State to) {
    const bool was = a.state == State::Active;
    flushValues(a);
    a.state = to;
    // Its vehicles, peds, scenarios, places and themes go: a full reload, so only when it had some.
    if (a.feeds || hasDataFiles(a)) g_dataDirty = true;
    a.tick = nullptr;
    a.subs.clear();
    hud::removeAll(&a);    // (API 1.3) its widgets, pictures and fonts
    input::removeAll(&a);  // (API 1.3) its hotkeys, and what it kept from the game
    for (size_t i = 0; i < a.menus.size(); ++i) markDirty(a, int(i));
    g_pageDirty = true;
    // (API 1.3) its services go, everyone hears it stopped, and the addons that need it stop too (each told at once)
    unpublishAll(a);
    if (was && !g_shutting) {
        tellStopped(a, to);
        stopUsers(a, to == State::Faulted ? "was switched off after faults" : to == State::Disabled ? "is switched off"
                     : to == State::Waiting ? "is waiting" : "is gone");
        g_resolveDirty = true;
    }
}

std::string faultText(unsigned code) {
#ifdef _WIN32
    return code == 0xC0000005u ? "access violation" : util::fmt("exception 0x%08X", code);
#else
    return util::fmt("exception %u", code);
#endif
}

void fault(Addon& a, const char* what, unsigned code) {
    const double now = util::now();
    a.faults.erase(std::remove_if(a.faults.begin(), a.faults.end(), [&](double t) { return now - t > g_cfg.faultWindow; }), a.faults.end());
    a.faults.push_back(now);
    a.lastError = util::fmt("%s: %s", what, i18n::tr(faultText(code)).c_str());
    util::log("addon %s faulted in %s (%s), %d in the last %d s", a.info.id, what, faultText(code).c_str(), int(a.faults.size()), g_cfg.faultWindow);
    if (a.state != State::Active || int(a.faults.size()) < g_cfg.faultLimit) return;
    // Off and saved as off, so it stays off until the user switches it back on.
    a.on = false;
    if (!contains(g_cfg.off, a.info.id)) g_cfg.off.push_back(a.info.id);
    retire(a, State::Faulted);
    settingsm::save();
    util::notify("Addon %s switched off after %d faults (Settings > Advanced > Addon Settings)", a.info.name, int(a.faults.size()));
}

void slow(Addon& a, const char* what, double seconds) {
    if (g_cfg.slowMs <= 0 || seconds * 1000.0 < g_cfg.slowMs) return;
    if (!strcmp(what, "job")) return;  // a job runs on the worker and may WAIT: its time is the game's, not a stall (0.12.1)
    const double now = util::now();
    if (now - a.lastSlowLog < 10.0) return;  // not more than a line per 10 s
    a.lastSlowLog = now;
    util::log("addon %s: %s took %.1f ms (limit %d ms)", a.info.id, what, seconds * 1000.0, g_cfg.slowMs);
}

void rebuild(Addon* a, int mi, ui::Menu& m) {
    if (a->state != State::Active) {
        m.info(a->state == State::Disabled ? "This addon is switched off" : a->state == State::Faulted ? "This addon was switched off after repeated faults" : a->state == State::Rejected ? "This addon failed to start" : "This addon is no longer loaded",
               "Switch it on in Settings > Advanced > Addon Settings.");
        return;
    }
    // An item's function runs only while the addon does: a row may still be on screen for the rest of the frame in
    // which the addon was switched off, faulted or found unloaded.
    auto live = [a] { return a->state == State::Active; };
    const auto& items = a->menus[mi].items;
    for (size_t slot = 0; slot < items.size(); ++slot) {
        AItem& it = *items[slot];
        if (it.removed || it.hidden) continue;
        AItem* p = &it;  // owned by a unique_ptr: stays put until the page is cleared (and then until the frame ends)
        switch (it.kind) {
        case Kind::Action:
            m.action(it.label, it.desc, [a, p, live] { if (live()) guarded(a, "action", [&] { if (p->onAction) p->onAction(p->user); }); });
            break;
        case Kind::Toggle:
            m.toggle(it.label, &p->b, it.desc, [a, p, live] {
                if (!live()) return;
                noteChange(*a, *p);
                guarded(a, "toggle", [&] { if (p->onToggle) p->onToggle(p->user, p->b ? 1 : 0); });
            });
            break;
        case Kind::Int:
            m.integer(it.label, &p->i, it.imin, it.imax, it.istep, p->fmt.c_str(), it.desc, [a, p, live] {
                if (!live()) return;
                noteChange(*a, *p);
                guarded(a, "int", [&] { if (p->onInt) p->onInt(p->user, p->i); });
            });
            break;
        case Kind::Float:
            m.real(it.label, &p->f, it.fmin, it.fmax, it.fstep, p->fmt.c_str(), it.desc, [a, p, live] {
                if (!live()) return;
                noteChange(*a, *p);
                guarded(a, "float", [&] { if (p->onFloat) p->onFloat(p->user, p->f); });
            });
            break;
        case Kind::List:
            m.list(it.label, &p->i, it.opts, it.desc, [a, p, live] {
                if (!live()) return;
                noteChange(*a, *p);
                guarded(a, "list", [&] { if (p->onInt) p->onInt(p->user, p->i); });
            });
            break;
        case Kind::Link: {
            AMenu* t = menuOf(*a, it.target);
            if (t && t->visible) m.link(it.label, t->ui, it.desc);
            break;
        }
        case Kind::Text: {
            // By slot number (a deque's elements aren't contiguous, so no pointer arithmetic on them).
            const KeroItem h = makeHandle(KeroMenu(mi + 1), a->menus[mi].gen, uint32_t(slot) + 1);
            m.action(it.label, it.desc, [a, h, live] {
                AItem* q = live() ? itemOf(*a, h) : nullptr;
                if (!q) return;
                ui::textInput(q->prompt.empty() ? q->label : q->prompt, q->text, [a, h](const std::string& v) {
                    AItem* r = a->state == State::Active ? itemOf(*a, h) : nullptr;
                    if (!r) return;
                    r->text = clip(v.c_str(), KEROSENE_MAX_TEXT);
                    noteChange(*a, *r);
                    markDirty(*a, int((h >> 25) - 1));
                    guarded(a, "text", [&] { if (r->onString) r->onString(r->user, r->text.c_str()); });
                });
            }).val([p] { return p->text.empty() ? i18n::tr("(empty)") : p->text; });
            break;
        }
        case Kind::Hotkey: {  // (API 1.3) its key and combo, changed as on Settings > Hotkeys > Addon Hotkeys
            const uint32_t hk = it.hotkey;
            m.action(it.label, it.desc.empty() ? input::hotkeyHelp(hk) : it.desc, [hk, live] { if (live()) input::rebind(hk); })
                .val([hk] { return input::valueText(hk); })
                .right([hk, live] { if (live()) input::toDefault(hk); }, "Addon's Default")
                .noSave();
            break;
        }
        case Kind::Header:  // a heading, or a plain line when the label is empty
            m.info(it.label.empty() ? std::string("--------") : "---- " + it.label + " ----", it.desc, [] { return std::string(); });
            break;
        case Kind::Info:
            m.info(it.label, it.desc, [a, p, live] {
                char buf[KEROSENE_MAX_TEXT + 1] = {};
                if (!p->onText || !live()) return std::string();
                guarded(a, "info", [&] { p->onText(p->user, buf, KEROSENE_MAX_TEXT); });
                buf[KEROSENE_MAX_TEXT] = 0;
                return clip(buf, KEROSENE_MAX_TEXT);
            });
            break;
        }
        if (it.badge == KEROSENE_BADGE_EXP) m.exp();
        else if (it.badge == KEROSENE_BADGE_NA) m.na();
    }
}

KeroItem addItem(void* ctx, KeroMenu menu, Kind kind, const char* label, const char* desc, AItem** out) {
    Addon* a = byContext(ctx);
    AMenu* m = a ? menuOf(*a, menu) : nullptr;
    if (!m || !label || m->items.size() >= kMaxSlots) return 0;  // label may be empty (a separator)
    if (m->live >= g_cfg.maxItems) {
        limitReached(*a, "items per page");
        return 0;
    }
    m->items.push_back(std::make_unique<AItem>());
    ++m->live;
    AItem& it = *m->items.back();
    it.kind = kind;
    it.label = clip(label, KEROSENE_MAX_LABEL);
    it.desc = clip(desc, KEROSENE_MAX_DESCRIPTION);
    *out = &it;
    markDirty(*a, int(menu - 1));
    return makeHandle(menu, m->gen, uint32_t(m->items.size()));
}

// ---- the API table ---------------------------------------------------------------------------------------
int32_t KEROSENE_CALL api_register_tick(void* ctx, KeroTickFn fn, void* user) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    a->tick = fn;
    a->tickUser = user;
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_unregister_addon(void* ctx) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    retire(*a, State::Gone);
    util::log("addon %s: unregistered", a->info.id);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_post_job(void* ctx, const char* label, KeroJobFn fn, void* user) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!fn) return KEROSENE_BAD_ARG;
    // Addons together leave 8 of the worker's 32 places to Kerosene, so a busy addon never makes a spawn say "Busy".
    if (a->pendingJobs >= g_cfg.jobCap || jobs::queued() >= 24) return KEROSENE_QUEUE_FULL;
    ++a->pendingJobs;
    const std::string name = clip(label, 40);
    const bool queued = jobs::post(name.empty() ? a->info.name : name.c_str(), [a, fn, user] {
        --a->pendingJobs;
        if (a->state != State::Active) return;
        guarded(a, "job", [&] {
            g_jobAddon = a;  // the spawn calls are allowed from here on (guarded puts the old value back after)
#ifdef _WIN32
            g_jobFiber = GetCurrentFiber();
#endif
            fn(user);
        });
    });
    if (!queued) --a->pendingJobs;
    return queued ? KEROSENE_OK : KEROSENE_QUEUE_FULL;
}

KeroMenu KEROSENE_CALL api_menu_create(void* ctx, const char* title) {
    Addon* a = byContext(ctx);
    if (!a || !title) return 0;
    if (a->menus.size() >= size_t(g_cfg.maxPages)) {
        limitReached(*a, "pages");
        return 0;
    }
    const int mi = int(a->menus.size());
    a->menus.emplace_back();
    a->menus.back().title = clip(title, KEROSENE_MAX_LABEL);
    a->menus.back().ui = ui::create(a->menus.back().title.c_str());
    ui::get(a->menus.back().ui).rebuild = [a, mi](ui::Menu& m) { rebuild(a, mi, m); };
    ui::get(a->menus.back().ui).remember = false;  // an addon keeps its own values (Save Addon Values)
    return KeroMenu(mi + 1);
}

int32_t KEROSENE_CALL api_menu_set_visible(void* ctx, KeroMenu menu, int32_t visible) {
    Addon* a = byContext(ctx);
    AMenu* m = a ? menuOf(*a, menu) : nullptr;
    if (!m) return KEROSENE_BAD_HANDLE;
    m->visible = visible != 0;
    for (size_t i = 0; i < a->menus.size(); ++i) markDirty(*a, int(i));
    return KEROSENE_OK;
}

KeroItem KEROSENE_CALL api_add_action(void* ctx, KeroMenu menu, const char* label, const char* desc, KeroActionFn fn, void* user) {
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Action, label, desc, &it);
    if (h) { it->onAction = fn; it->user = user; }
    return h;
}

KeroItem KEROSENE_CALL api_add_toggle(void* ctx, KeroMenu menu, const char* label, const char* desc, int32_t initial,
                                      KeroToggleFn fn, void* user) {
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Toggle, label, desc, &it);
    if (h) { it->b = initial != 0; it->onToggle = fn; it->user = user; }
    return h;
}

KeroItem KEROSENE_CALL api_add_int(void* ctx, KeroMenu menu, const char* label, const char* desc, int32_t initial, int32_t mn,
                                   int32_t mx, int32_t step, const char* fmt, KeroIntFn fn, void* user) {
    if (mn > mx) return 0;
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Int, label, desc, &it);
    if (!h) return 0;
    it->imin = mn; it->imax = mx; it->istep = step > 0 ? step : 1;
    it->i = std::min(std::max(initial, mn), mx);
    it->fmt = safeFmt(fmt, "di", "%d");
    it->onInt = fn; it->user = user;
    return h;
}

KeroItem KEROSENE_CALL api_add_float(void* ctx, KeroMenu menu, const char* label, const char* desc, float initial, float mn,
                                     float mx, float step, const char* fmt, KeroFloatFn fn, void* user) {
    if (!(mn <= mx)) return 0;
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Float, label, desc, &it);
    if (!h) return 0;
    it->fmin = mn; it->fmax = mx; it->fstep = step > 0 ? step : 0.1f;
    it->f = std::min(std::max(initial, mn), mx);
    it->fmt = safeFmt(fmt, "fFgGeE", "%.2f");
    it->onFloat = fn; it->user = user;
    return h;
}

KeroItem KEROSENE_CALL api_add_list(void* ctx, KeroMenu menu, const char* label, const char* desc, const char* const* options,
                                    uint32_t count, int32_t initial, KeroIntFn fn, void* user) {
    if (!options || !count || count > uint32_t(KEROSENE_MAX_OPTIONS)) return 0;
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::List, label, desc, &it);
    if (!h) return 0;
    for (uint32_t k = 0; k < count; ++k) it->opts.push_back(clip(options[k], KEROSENE_MAX_OPTION));
    it->i = std::min(std::max(initial, 0), int(count) - 1);
    it->onInt = fn; it->user = user;
    return h;
}

KeroItem KEROSENE_CALL api_add_link(void* ctx, KeroMenu menu, const char* label, const char* desc, KeroMenu target) {
    Addon* a = byContext(ctx);
    if (!a || !menuOf(*a, target)) return 0;
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Link, label, desc, &it);
    if (h) it->target = target;
    return h;
}

KeroItem KEROSENE_CALL api_add_text_input(void* ctx, KeroMenu menu, const char* label, const char* desc, const char* prompt,
                                          const char* initial, KeroStringFn fn, void* user) {
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Text, label, desc, &it);
    if (!h) return 0;
    it->prompt = clip(prompt, KEROSENE_MAX_LABEL);
    it->text = clip(initial, KEROSENE_MAX_TEXT);
    it->onString = fn; it->user = user;
    return h;
}

int32_t KEROSENE_CALL api_item_set_text(void* ctx, KeroItem h, const char* text) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a && text ? itemOf(*a, h, &mi) : nullptr;
    if (!it || it->kind != Kind::Text) return KEROSENE_BAD_HANDLE;
    it->text = clip(text, KEROSENE_MAX_TEXT);
    noteChange(*a, *it);
    markDirty(*a, mi);
    return KEROSENE_OK;
}

// Keep this item's value between sessions (see the header). The saved value, if any, replaces the one it was created with
// and is handed to the addon's callback on the next tick.
int32_t KEROSENE_CALL api_item_set_saved(void* ctx, KeroItem h, int32_t saved) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a ? itemOf(*a, h, &mi) : nullptr;
    if (!it || it->kind == Kind::Action || it->kind == Kind::Link || it->kind == Kind::Info || it->kind == Kind::Header ||
        it->kind == Kind::Hotkey)
        return KEROSENE_BAD_HANDLE;
    if (!saved || !g_cfg.saveValues) {
        it->saved = false;
        return KEROSENE_OK;
    }
    std::string key = a->menus[mi].title + "/" + it->label;
    for (char& c : key)
        if (c == '=' || c == '\n' || c == '\r') c = '_';
    if (key[0] == '#' || key[0] == ';' || key[0] == '[') key[0] = '_';
    it->saved = true;
    it->saveKey = key;
    if (!a->valuesLoaded) {
        a->valuesLoaded = true;
        a->values.load(addonDirW(*a) + L"values.ini");
    }
    for (const auto& kv : a->values.kv) {
        if (kv.first != key) continue;
        const std::string before = valueText(*it);
        if (applyValue(*it, kv.second) && valueText(*it) != before) {
            a->restore.push_back(h);
            markDirty(*a, mi);
        }
        break;
    }
    return KEROSENE_OK;
}

KeroItem KEROSENE_CALL api_add_header(void* ctx, KeroMenu menu, const char* label) {
    AItem* it;
    return addItem(ctx, menu, Kind::Header, label ? label : "", "", &it);
}

KeroItem KEROSENE_CALL api_add_info(void* ctx, KeroMenu menu, const char* label, const char* desc, KeroTextFn fn, void* user) {
    AItem* it;
    const KeroItem h = addItem(ctx, menu, Kind::Info, label, desc, &it);
    if (h) { it->onText = fn; it->user = user; }
    return h;
}

int32_t KEROSENE_CALL api_item_set_label(void* ctx, KeroItem h, const char* label) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a && label ? itemOf(*a, h, &mi) : nullptr;
    if (!it) return KEROSENE_BAD_HANDLE;
    it->label = clip(label, KEROSENE_MAX_LABEL);
    markDirty(*a, mi);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_badge(void* ctx, KeroItem h, int32_t badge) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a ? itemOf(*a, h, &mi) : nullptr;
    if (!it || badge < KEROSENE_BADGE_NONE || badge > KEROSENE_BADGE_NA) return KEROSENE_BAD_HANDLE;
    it->badge = badge;
    markDirty(*a, mi);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_toggle(void* ctx, KeroItem h, int32_t v) {
    Addon* a = byContext(ctx);
    AItem* it = a ? itemOf(*a, h) : nullptr;
    if (!it || it->kind != Kind::Toggle) return KEROSENE_BAD_HANDLE;
    it->b = v != 0;
    noteChange(*a, *it);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_int(void* ctx, KeroItem h, int32_t v) {
    Addon* a = byContext(ctx);
    AItem* it = a ? itemOf(*a, h) : nullptr;
    if (!it || it->kind != Kind::Int) return KEROSENE_BAD_HANDLE;
    it->i = std::min(std::max(v, it->imin), it->imax);
    noteChange(*a, *it);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_float(void* ctx, KeroItem h, float v) {
    Addon* a = byContext(ctx);
    AItem* it = a ? itemOf(*a, h) : nullptr;
    if (!it || it->kind != Kind::Float) return KEROSENE_BAD_HANDLE;
    it->f = std::min(std::max(v, it->fmin), it->fmax);
    noteChange(*a, *it);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_list(void* ctx, KeroItem h, int32_t index) {
    Addon* a = byContext(ctx);
    AItem* it = a ? itemOf(*a, h) : nullptr;
    if (!it || it->kind != Kind::List) return KEROSENE_BAD_HANDLE;
    it->i = std::min(std::max(index, 0), int(it->opts.size()) - 1);
    noteChange(*a, *it);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_remove(void* ctx, KeroItem h) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a ? itemOf(*a, h, &mi) : nullptr;
    if (!it) return KEROSENE_BAD_HANDLE;
    it->removed = true;
    --a->menus[size_t(mi)].live;
    markDirty(*a, mi);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_visible(void* ctx, KeroItem h, int32_t visible) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a ? itemOf(*a, h, &mi) : nullptr;
    if (!it) return KEROSENE_BAD_HANDLE;
    it->hidden = visible == 0;
    markDirty(*a, mi);
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_item_set_description(void* ctx, KeroItem h, const char* text) {
    Addon* a = byContext(ctx);
    int mi;
    AItem* it = a && text ? itemOf(*a, h, &mi) : nullptr;
    if (!it) return KEROSENE_BAD_HANDLE;
    it->desc = clip(text, KEROSENE_MAX_DESCRIPTION);
    markDirty(*a, mi);
    return KEROSENE_OK;
}

// Removes every item of a page at once (the handles of the old items stop working). The items are freed at the end of the frame.
int32_t KEROSENE_CALL api_menu_clear(void* ctx, KeroMenu menu) {
    Addon* a = byContext(ctx);
    AMenu* m = a ? menuOf(*a, menu) : nullptr;
    if (!m) return KEROSENE_BAD_HANDLE;
    for (auto& it : m->items) m->graveyard.push_back(std::move(it));
    m->items.clear();
    m->live = 0;
    ++m->gen;
    markDirty(*a, int(menu - 1));
    return KEROSENE_OK;
}

// <mods>\Kerosene\addons\<id>\ (made if missing), UTF-8, with the closing backslash.
int32_t KEROSENE_CALL api_get_data_dir(void* ctx, char* out, uint32_t capacity) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!out || !capacity) return KEROSENE_BAD_ARG;
    std::wstring dir = util::dataDir() + L"addons\\";
    CreateDirectoryW(dir.c_str(), nullptr);
    for (const char* c = a->info.id; *c; ++c) dir += wchar_t(*c);  // ids are plain ASCII (validId)
    dir += L"\\";
    CreateDirectoryW(dir.c_str(), nullptr);
    const std::string path = util::toUtf8(dir);
    if (path.size() + 1 > capacity) {
        out[0] = 0;
        return KEROSENE_LIMIT;
    }
    memcpy(out, path.c_str(), path.size() + 1);
    return KEROSENE_OK;
}

bool plainText(const char* s, size_t max) {
    if (!s || !*s || strlen(s) > max) return false;
    for (const unsigned char* c = reinterpret_cast<const unsigned char*>(s); *c; ++c)
        if (*c < 32 || *c == '|' || *c == 127) return false;
    return true;
}

int32_t KEROSENE_CALL api_add_data(void* ctx, int32_t kind, const char* category, const char* name, uint64_t key) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (kind < 0 || kind > 2 || !plainText(name, 64) || (category && *category && !plainText(category, 48))) return KEROSENE_BAD_ARG;
    auto& v = a->data[kind];
    if (int(v.size()) >= g_cfg.maxData) {
        limitReached(*a, "vehicles, peds or scenarios added");
        return KEROSENE_LIMIT;
    }
    std::string line;
    if (kind == 2) line = util::fmt("%s|0x%X", name, unsigned(key ? key : util::joaat(name)));
    else line = util::fmt("%s|%s|0x%016llX", category && *category ? category : "Other", name, (unsigned long long)(key ? key : util::modelKey(name)));
    v.push_back(line);
    a->feeds = true;
    g_dataDirty = true;
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_add_location(void* ctx, const char* name, float x, float y, float z, const char* region, const char* district, const char* category) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    auto optional = [](const char* s) { return !s || !*s || plainText(s, 48); };
    if (!plainText(name, 64) || !std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z) || !optional(region) || !optional(district) || !optional(category)) return KEROSENE_BAD_ARG;
    if (int(a->data[3].size()) >= g_cfg.maxData) {
        limitReached(*a, "locations added");
        return KEROSENE_LIMIT;
    }
    a->data[3].push_back(util::fmt("%d|%.2f|%.2f|%.2f|%s|%s|%s||%s|", a->nextLoc++, x, y, z, region ? region : "", district ? district : "", category ? category : "", name));
    a->feeds = true;
    g_dataDirty = true;
    return KEROSENE_OK;
}

uint32_t KEROSENE_CALL api_get_state(void* ctx) {
    if (!byContext(ctx)) return 0;
    return (ui::isOpen() ? KEROSENE_STATE_MENU_OPEN : 0) | (ui::settings.cleanMode ? KEROSENE_STATE_CLEAN_MODE : 0) |
           (ui::captureState() == 1 ? KEROSENE_STATE_HIDDEN_FROM_CAPTURE : 0);
}

void KEROSENE_CALL api_notify(void* ctx, const char* text) {
    Addon* a = byContext(ctx);
    if (!a || !text) return;
    const double now = util::now();
    if (now - a->notifyAt < g_cfg.notifyMs / 1000.0) return;  // a message at most every notifyMs per addon
    a->notifyAt = now;
    util::notify("%s", clip(text, 120).c_str());
}

void KEROSENE_CALL api_log(void* ctx, int32_t level, const char* text) {
    Addon* a = byContext(ctx);
    static const char* const tag[] = {"", " warning", " error"};
    if (!a || !text) return;
    const double now = util::now();
    if (now - a->logWindow >= 10.0) {  // at most logLines lines per 10 s per addon
        if (a->logDropped) util::log("addon %s: %d log lines dropped", a->info.id, a->logDropped);
        a->logWindow = now;
        a->logCount = a->logDropped = 0;
    }
    if (a->logCount >= g_cfg.logLines) { ++a->logDropped; return; }
    ++a->logCount;
    util::log("addon %s%s: %s", a->info.id, tag[std::min(std::max(level, 0), 2)], clip(text, 400).c_str());
}

int32_t KEROSENE_CALL api_subscribe(void* ctx, uint32_t type, KeroEventFn fn, void* user) {
    Addon* a = byContext(ctx);
    if (!a || !fn || type < KEROSENE_EVENT_MENU_OPENED || type > KEROSENE_EVENT_SERVICE_REMOVED) return 0;
    if (a->subs.size() >= size_t(g_cfg.maxSubs)) {
        limitReached(*a, "event subscriptions");
        return 0;
    }
    a->subs.push_back({++a->nextSub, type, fn, user, type == KEROSENE_EVENT_NAMED ? "*" : ""});
    return a->nextSub;
}

int32_t KEROSENE_CALL api_unsubscribe(void* ctx, int32_t handle) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    for (size_t i = 0; i < a->subs.size(); ++i)
        if (a->subs[i].handle == handle) {
            a->subs.erase(a->subs.begin() + long(i));
            return KEROSENE_OK;
        }
    return KEROSENE_BAD_HANDLE;
}

// ---- spawning (API 1.2, Kyuhl's #102) -------------------------------------------------------------------------
// Kerosene's own creation path (game::createVehicle / createPed / createObject, Kerosene's slot first, then ViceHook's
// spawn*), done the way its own spawners do it: model checked and loaded, made, once more after 250 ms if the game
// refused, the model released, then a mission entity facing `heading`. #102 called the create alone: without the model
// requested first, a model not already in memory was left to the create's own wait (the Vehicle Spawner loads first
// for that reason, vehicles.cpp), a refused create wasn't retried, a ped faced its spawn heading only by chance, and the
// model was never released.
bool inOwnJob(const Addon* a) {
    if (!a || g_jobAddon != a) return false;
#ifdef _WIN32
    if (GetCurrentFiber() != g_jobFiber) return false;
#endif
    return true;
}
bool sane(float v, float lim) { return std::isfinite(v) && std::fabs(v) <= lim; }
const char* kindName(int kind) { return kind == KEROSENE_ENTITY_VEHICLE ? "vehicle" : kind == KEROSENE_ENTITY_PED ? "ped" : "object"; }
// What the game says the key is now. Some ped models are only known once they've been requested (peds.cpp checks
// after loading for that reason), so a -1 before loading is not the last word.
int gameKindOf(uint64_t key) {
    if (!key) return -1;
    if (game::modelIsVehicle(key)) return KEROSENE_ENTITY_VEHICLE;
    if (game::modelIsPed(key)) return KEROSENE_ENTITY_PED;
    return game::modelValid(key) ? KEROSENE_ENTITY_OBJECT : -1;
}
// Kerosene's own lists first (a model they list and the game hasn't rejected), then the game.
int modelKindOf(uint64_t key) {
    if (!key) return -1;
    if (const models::Model* m = models::find(models::VEHICLES, key); m && m->state >= 0) return KEROSENE_ENTITY_VEHICLE;
    if (const models::Model* m = models::find(models::PEDS, key); m && m->state >= 0) return KEROSENE_ENTITY_PED;
    return gameKindOf(key);
}
// An addon's spawns still alive (what Max Spawned Entities counts): the gone ones dropped.
int aliveSpawns(Addon& a) {
    a.spawned.erase(std::remove_if(a.spawned.begin(), a.spawned.end(), [](const Entity& e) { return !game::exists(e); }), a.spawned.end());
    return int(a.spawned.size());
}

int32_t spawn(void* ctx, int kind, uint64_t key, float x, float y, float z, float heading, uint64_t out[2]) {
    if (out) out[0] = out[1] = 0;
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!inOwnJob(a)) return KEROSENE_NOT_IN_JOB;
    if (!out || !key || !sane(x, 1e5f) || !sane(y, 1e5f) || !sane(z, 1e5f) || !sane(heading, 1e4f)) return KEROSENE_BAD_ARG;
    const char* what = kindName(kind);
    auto wrongKind = [&](int is) {
        util::log("addon %s: spawn_%s 0x%016llX: %s", a->info.id, what, (unsigned long long)key,
                  is < 0 ? "not a model in this game build" : util::fmt("a %s model, not a %s", kindName(is), what).c_str());
        return KEROSENE_BAD_ARG;
    };
    const int known = modelKindOf(key);
    if (known >= 0 && known != kind) return wrongKind(known);  // another kind for sure: refused before anything loads
    if (int(a->spawned.size()) >= g_cfg.maxSpawns && aliveSpawns(*a) >= g_cfg.maxSpawns) {
        limitReached(*a, "spawned entities");
        return KEROSENE_LIMIT;
    }
    const Vector3 at = game::vec(x, y, z);
    if (!game::loadModel(key, 6000)) util::log("addon %s: spawn_%s 0x%016llX not loaded after 6 s, creating anyway", a->info.id, what, (unsigned long long)key);
    if (const int is = gameKindOf(key); is != kind) {  // what the game says once it's requested
        game::releaseModel(key);
        return wrongKind(is);
    }
    Entity e;
    auto make = [&] {
        Vehicle v;
        Ped p;
        Object o;
        const bool ok = kind == KEROSENE_ENTITY_VEHICLE ? game::createVehicle(key, at, heading, &v)
                        : kind == KEROSENE_ENTITY_PED   ? game::createPed(key, at, heading, &p)
                                                        : game::createObject(key, at, &o);
        e = kind == KEROSENE_ENTITY_VEHICLE ? Entity(v) : kind == KEROSENE_ENTITY_PED ? Entity(p) : Entity(o);
        return ok && game::exists(e);
    };
    bool ok = make();
    if (!ok) {
        WAIT(250);
        game::loadModel(key, 2000);
        ok = make();
    }
    game::releaseModel(key);
    if (!ok) {
        util::log("addon %s: spawn_%s 0x%016llX failed (the game didn't make it)", a->info.id, what, (unsigned long long)key);
        return KEROSENE_ERROR;
    }
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(e, TRUE, TRUE);  // the addon's to keep or delete: the game doesn't despawn it
    if (kind != KEROSENE_ENTITY_VEHICLE) ENTITY::SET_ENTITY_HEADING(e, heading);  // the vehicle create takes it; peds and objects keep theirs
    // The event about it goes to every other addon, not this one (it has the handle; no loop of spawns answering spawns).
    for (Pending& p : g_pending)
        if (p.type == KEROSENE_EVENT_ENTITY_SPAWNED && p.data.size() == sizeof(KeroEntitySpawnedV1)) {
            const KeroEntitySpawnedV1* d = reinterpret_cast<const KeroEntitySpawnedV1*>(p.data.data());
            if (d->entity[0] == e.a && d->entity[1] == e.b) p.except = a;
        }
    a->spawned.push_back(e);  // counted while it exists, even if the addon is switched off meanwhile
    out[0] = e.a;
    out[1] = e.b;
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_spawn_vehicle(void* ctx, uint64_t key, float x, float y, float z, float heading, uint64_t out[2]) {
    return spawn(ctx, KEROSENE_ENTITY_VEHICLE, key, x, y, z, heading, out);
}
int32_t KEROSENE_CALL api_spawn_ped(void* ctx, uint64_t key, float x, float y, float z, float heading, uint64_t out[2]) {
    return spawn(ctx, KEROSENE_ENTITY_PED, key, x, y, z, heading, out);
}
int32_t KEROSENE_CALL api_spawn_object(void* ctx, uint64_t key, float x, float y, float z, float heading, uint64_t out[2]) {
    return spawn(ctx, KEROSENE_ENTITY_OBJECT, key, x, y, z, heading, out);
}

// Only what this addon's spawn calls made: an addon can't delete the player, story peds or Kerosene's own spawns this way.
int32_t KEROSENE_CALL api_delete_spawned(void* ctx, const uint64_t h[2]) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!h || (!h[0] && !h[1])) return KEROSENE_BAD_ARG;
    Entity e;
    e.a = h[0];
    e.b = h[1];
    const auto it = std::find(a->spawned.begin(), a->spawned.end(), e);
    if (it == a->spawned.end()) return KEROSENE_BAD_HANDLE;
    if (!game::exists(e) || game::deleteEntity(e)) {
        a->spawned.erase(std::find(a->spawned.begin(), a->spawned.end(), Entity{h[0], h[1]}));
        return KEROSENE_OK;
    }
    return KEROSENE_ERROR;
}

// The key Kerosene's lists have for the name (a 0xKEY column wins), else the name hashed as the game hashes model names.
uint64_t KEROSENE_CALL api_model_key(void* ctx, const char* name) {
    if (!byContext(ctx) || !name) return 0;
    const std::string n = util::trim(clip(name, 64));
    if (n.empty() || strlen(name) > 64) return 0;
    for (models::Kind k : {models::VEHICLES, models::PEDS})
        for (const models::Model& m : models::list(k))
            if (m.name.size() == n.size() && util::lower(m.name) == util::lower(n)) return m.key;
    return util::modelKey(n);
}

int32_t KEROSENE_CALL api_model_kind(void* ctx, uint64_t key) {
    if (!byContext(ctx)) return -1;
    return modelKindOf(key);
}

int32_t KEROSENE_CALL api_get_player_position(void* ctx, float out[4]) {
    if (!byContext(ctx)) return KEROSENE_NOT_ACTIVE;
    if (!out) return KEROSENE_BAD_ARG;
    const Ped me = game::me();
    if (!game::exists(me)) {
        out[0] = out[1] = out[2] = out[3] = 0.f;
        return KEROSENE_ERROR;
    }
    const Vector3 p = game::coords(me);
    out[0] = p.x;
    out[1] = p.y;
    out[2] = p.z;
    out[3] = game::heading(me);
    return KEROSENE_OK;
}

// ---- the Workshop (API 1.3) -----------------------------------------------------------------------------------------
int32_t KEROSENE_CALL api_get_workshop_info(void* ctx, KeroWorkshopInfoV1* out) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!out || out->size < sizeof(KeroWorkshopInfoV1)) return KEROSENE_BAD_ARG;
    const uint32_t size = out->size;
    memset(out, 0, sizeof(KeroWorkshopInfoV1));
    out->size = size;
    workshop::AddonInfo w;
    if (!workshop::addonInfo(a->mod.file, &w)) return KEROSENE_ERROR;
    out->flags = (w.fromWorkshop ? uint32_t(KEROSENE_WORKSHOP_INSTALLED) : 0u) | (!w.latest.empty() ? uint32_t(KEROSENE_WORKSHOP_LISTED) : 0u) |
                 (w.updateAvailable ? uint32_t(KEROSENE_WORKSHOP_UPDATE_AVAILABLE) : 0u) | (w.updateStaged ? uint32_t(KEROSENE_WORKSHOP_UPDATE_STAGED) : 0u) |
                 (w.revoked ? uint32_t(KEROSENE_WORKSHOP_REVOKED) : 0u);
    snprintf(out->installed_version, sizeof out->installed_version, "%s", w.installed.c_str());
    snprintf(out->latest_version, sizeof out->latest_version, "%s", w.latest.c_str());
    return KEROSENE_OK;
}

int32_t KEROSENE_CALL api_open_workshop_page(void* ctx, const char* id) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const std::string which = id && *id ? clip(id, KEROSENE_MAX_ID) : workshop::itemForFile(a->mod.file);
    if (!workshop::active()) {
        workshop::openMain();  // its first page asks the player to turn it on
        return KEROSENE_NOT_ACTIVE;
    }
    return workshop::openItem(which) ? KEROSENE_OK : KEROSENE_ERROR;
}

// ---- (API 1.3) HUD widgets and drawing: hud.cpp does the work; here, the checks and the guarded draw call ------------
Addon* drawer(void* ctx) {  // the addon whose widget is drawing now, or null (and a line in the log, once)
    Addon* a = byContext(ctx);
    if (!a) return nullptr;
    if (hud::recording(a)) return a;
    if (!a->drawOutsideSaid) {
        a->drawOutsideSaid = true;
        util::log("addon %s: a draw_* call outside a HUD widget's draw function does nothing (draw inside the function "
                  "you gave hud_create)", a->info.id);
    }
    return nullptr;
}
KeroHud KEROSENE_CALL api_hud_create(void* ctx, const KeroHudDescV1* d) {
    Addon* a = byContext(ctx);
    if (!a) return 0;
    if (!d || d->size < offsetof(KeroHudDescV1, user) + sizeof(void*) || !d->draw || !validId(d->id) || strlen(d->id) > KEROSENE_MAX_ID ||
        !d->name || !*d->name) {
        util::log("addon %s: hud_create: a desc with no draw function, a bad id or no name", a->info.id);
        return 0;
    }
    const bool full = d->flags & KEROSENE_HUD_FULLSCREEN;
    if (!full && (!std::isfinite(d->width) || !std::isfinite(d->height) || d->width <= 0 || d->height <= 0 || d->width > 8000 || d->height > 8000)) {
        util::log("addon %s: hud_create %s: width and height must be above 0 (units)", a->info.id, d->id);
        return 0;
    }
    if (hud::count(a) >= g_cfg.maxHuds) {
        limitReached(*a, "Max HUD Widgets");
        return 0;
    }
    hud::Desc hd;
    hd.id = d->id;
    hd.name = clip(d->name, KEROSENE_MAX_LABEL);
    hd.desc = d->description ? clip(d->description, KEROSENE_MAX_DESCRIPTION) : std::string();
    hd.w = full ? 1 : d->width, hd.h = full ? 1 : d->height;
    hd.anchor = d->anchor <= 8 ? int(d->anchor) : 0;
    if (d->anchor > 8) util::log("addon %s: hud_create %s: anchor %u isn't a KEROSENE_ANCHOR_* (it starts at the top left)", a->info.id, d->id, unsigned(d->anchor));
    hd.x = std::isfinite(d->x) ? d->x : 0, hd.y = std::isfinite(d->y) ? d->y : 0;
    hd.scale = std::isfinite(d->scale) && d->scale > 0 ? std::clamp(d->scale, 0.25f, 4.f) : 1.f;
    hd.hz = std::isfinite(d->redraw_hz) ? std::clamp(d->redraw_hz, 0.f, 240.f) : 0.f;
    hd.flags = d->flags;
    const KeroHudDrawFn fn = d->draw;
    void* const user = d->user;
    const KeroHud h = hud::create(a, a->info.id, a->info.name, hd, [a, fn, user](const KeroHudFrameV1& f) {
        if (a->state != State::Active) return false;
        return guarded(a, "hud draw", [&] { fn(user, &f); });
    });
    if (!h) util::log("addon %s: hud_create: it already has a widget %s", a->info.id, d->id);
    else ui::refresh();
    return h;
}
int32_t KEROSENE_CALL api_hud_remove(void* ctx, KeroHud h) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    return hud::remove(a, h) ? KEROSENE_OK : KEROSENE_BAD_HANDLE;
}
int32_t KEROSENE_CALL api_hud_set_visible(void* ctx, KeroHud h, int32_t v) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    return hud::setVisible(a, h, v != 0) ? KEROSENE_OK : KEROSENE_BAD_HANDLE;
}
int32_t KEROSENE_CALL api_hud_set_size(void* ctx, KeroHud h, float w, float ht) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!std::isfinite(w) || !std::isfinite(ht) || w <= 0 || ht <= 0 || w > 8000 || ht > 8000) return KEROSENE_BAD_ARG;
    return hud::setSize(a, h, w, ht) ? KEROSENE_OK : KEROSENE_BAD_HANDLE;
}
int32_t KEROSENE_CALL api_hud_redraw(void* ctx, KeroHud h) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    return hud::redraw(a, h) ? KEROSENE_OK : KEROSENE_BAD_HANDLE;
}
int32_t KEROSENE_CALL api_hud_get_info(void* ctx, KeroHud h, KeroHudInfoV1* out) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!out || out->size < sizeof(KeroHudInfoV1)) return KEROSENE_BAD_ARG;
    const uint32_t size = out->size;
    memset(out, 0, sizeof(KeroHudInfoV1));
    out->size = size;
    return hud::info(a, h, out) ? KEROSENE_OK : KEROSENE_BAD_HANDLE;
}
void KEROSENE_CALL api_draw_rect(void* ctx, float x, float y, float w, float h, uint32_t c) { if (drawer(ctx)) hud::rect(x, y, w, h, c); }
void KEROSENE_CALL api_draw_box(void* ctx, float x, float y, float w, float h, const KeroBoxStyleV1* s) { if (drawer(ctx)) hud::boxStyled(x, y, w, h, s); }
void KEROSENE_CALL api_draw_line(void* ctx, float x0, float y0, float x1, float y1, float w, uint32_t c) { if (drawer(ctx)) hud::line(x0, y0, x1, y1, w, c); }
void KEROSENE_CALL api_draw_lines(void* ctx, const float* xy, uint32_t n, float w, uint32_t c, int32_t closed) { if (drawer(ctx)) hud::lines(xy, n, w, c, closed != 0); }
void KEROSENE_CALL api_draw_poly(void* ctx, const float* xy, uint32_t n, uint32_t c) { if (drawer(ctx)) hud::poly(xy, n, c); }
void KEROSENE_CALL api_draw_circle(void* ctx, float cx, float cy, float r, float w, uint32_t c) { if (drawer(ctx)) hud::circle(cx, cy, r, w, c); }
void KEROSENE_CALL api_draw_arc(void* ctx, float cx, float cy, float r, float w, float a0, float a1, uint32_t c) { if (drawer(ctx)) hud::arc(cx, cy, r, w, a0, a1, c); }
void KEROSENE_CALL api_draw_text(void* ctx, float x, float y, const char* t, float size, uint32_t c, uint32_t flags) { if (drawer(ctx)) hud::textSimple(x, y, t, size, c, flags); }
void KEROSENE_CALL api_draw_text_ex(void* ctx, float x, float y, const char* t, const KeroTextStyleV1* s) { if (drawer(ctx)) hud::textStyled(x, y, t, s); }
float KEROSENE_CALL api_measure_text(void* ctx, const char* t, const KeroTextStyleV1* s, float* outH) {
    if (outH) *outH = 0;
    if (!byContext(ctx)) return 0;
    return hud::measure(t, s, outH);
}
void KEROSENE_CALL api_draw_image(void* ctx, KeroTexture t, float x, float y, float w, float h, float op) { if (drawer(ctx)) hud::image(t, x, y, w, h, op, 0); }
void KEROSENE_CALL api_draw_image_glow(void* ctx, KeroTexture t, float x, float y, float w, float h, uint32_t c) {
    if (drawer(ctx) && (c & 0xFF) && (c & 0xFFFFFF00u)) hud::image(t, x, y, w, h, 1.f, c);
}
void KEROSENE_CALL api_clip_begin(void* ctx, float x, float y, float w, float h, float r) { if (drawer(ctx)) hud::clipBegin(x, y, w, h, r); }
void KEROSENE_CALL api_clip_end(void* ctx) { if (drawer(ctx)) hud::clipEnd(); }
int32_t KEROSENE_CALL api_world_to_screen(void* ctx, const float xyz[3], float out[2]) {
    if (!drawer(ctx)) return KEROSENE_NOT_ACTIVE;
    if (!xyz || !out) return KEROSENE_BAD_ARG;
    return hud::worldToUnits(xyz, out) ? KEROSENE_OK : KEROSENE_ERROR;
}
// A path an addon gave: relative to its data folder; no ".." and no other drive's root needed.
std::wstring addonPath(const Addon& a, const char* p) {
    std::wstring w = util::toWide(p);
    for (wchar_t& c : w)
        if (c == L'/') c = L'\\';
    const bool absolute = w.size() > 2 && (w[1] == L':' || (w[0] == L'\\' && w[1] == L'\\'));
    return absolute ? w : addonDirW(a) + w;
}
KeroTexture KEROSENE_CALL api_texture_load(void* ctx, const char* path) {
    Addon* a = byContext(ctx);
    if (!a || !path || !*path) return 0;
    if (hud::textureCount(a) >= g_cfg.maxTextures) {
        limitReached(*a, "Max Textures");
        return 0;
    }
    const KeroTexture t = hud::textureLoad(a, addonPath(*a, path));
    if (!t) util::log("addon %s: texture_load: no picture at %s", a->info.id, path);
    return t;
}
KeroTexture KEROSENE_CALL api_texture_create(void* ctx, uint32_t w, uint32_t h, const uint32_t* px) {
    Addon* a = byContext(ctx);
    if (!a || !px || !w || !h || w > 4096 || h > 4096) return 0;
    if (hud::textureCount(a) >= g_cfg.maxTextures) {
        limitReached(*a, "Max Textures");
        return 0;
    }
    return hud::textureCreate(a, w, h, px);
}
int32_t KEROSENE_CALL api_texture_update(void* ctx, KeroTexture t, uint32_t w, uint32_t h, const uint32_t* px) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    return hud::textureUpdate(a, t, w, h, px);
}
int32_t KEROSENE_CALL api_texture_size(void* ctx, KeroTexture t, uint32_t out[2]) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    return hud::textureSize(a, t, out);
}
int32_t KEROSENE_CALL api_texture_release(void* ctx, KeroTexture t) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    return hud::textureRelease(a, t);
}
KeroFont KEROSENE_CALL api_font_load(void* ctx, const char* folder) {
    Addon* a = byContext(ctx);
    if (!a || !folder || !*folder) return 0;
    const KeroFont f = hud::fontLoad(a, addonPath(*a, folder));
    if (!f) util::log("addon %s: font_load: no metrics.txt and letters in %s", a->info.id, folder);
    return f;
}

// ---- (API 1.3) hotkeys and input ----------------------------------------------------------------------------------------
KeroHotkey KEROSENE_CALL api_register_hotkey(void* ctx, const KeroHotkeyDescV1* d) {
    Addon* a = byContext(ctx);
    if (!a) return 0;
    if (!d || d->size < offsetof(KeroHotkeyDescV1, user) + sizeof(void*) || !validId(d->id) || strlen(d->id) > KEROSENE_MAX_ID ||
        !d->name || !*d->name) {
        util::log("addon %s: register_hotkey: a desc with a bad id or no name", a->info.id);
        return 0;
    }
    if (input::hotkeyCount(a) >= g_cfg.maxHotkeys) {
        limitReached(*a, "Max Hotkeys");
        return 0;
    }
    input::HotkeyDesc hd;
    hd.id = d->id;
    hd.name = clip(d->name, KEROSENE_MAX_LABEL);
    hd.desc = d->description ? clip(d->description, KEROSENE_MAX_DESCRIPTION) : std::string();
    hd.flags = d->flags;
    hd.key = d->key > 0 && d->key < 256 ? int(d->key) : 0;
    if (hd.key && ui::bindKeyName(hd.key).empty()) {  // a mouse button, a pad button or a key Kerosene can't name
        util::log("addon %s: register_hotkey %s: key 0x%02X can't be a hotkey (it starts with none)", a->info.id, d->id, unsigned(d->key));
        hd.key = 0;
    }
    hd.mods = hd.key ? int(d->mods & 7u) : 0;
    hd.pad = int(d->pad & 0xFFFFu);
    int bits = 0;
    for (int v = hd.pad; v; v &= v - 1) ++bits;
    if (hd.pad && bits != 2) {
        util::log("addon %s: register_hotkey %s: a pad combo is two KEROSENE_PAD_* buttons (it starts with none)", a->info.id, d->id);
        hd.pad = 0;
    }
    const KeroHotkeyFn fn = d->callback;
    void* const user = d->user;
    const KeroHotkey h = input::hotkeyAdd(a, a->info.id, a->info.name, hd, [a, fn, user](uint32_t hk, uint32_t ev) {
        if (fn && a->state == State::Active) guarded(a, "hotkey", [&] { fn(user, hk, ev); });
    });
    if (!h) util::log("addon %s: register_hotkey: it already has a hotkey %s", a->info.id, d->id);
    return h;
}
int32_t KEROSENE_CALL api_hotkey_remove(void* ctx, KeroHotkey h) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    return input::hotkeyRemove(a, h) ? KEROSENE_OK : KEROSENE_BAD_HANDLE;
}
uint32_t KEROSENE_CALL api_hotkey_state(void* ctx, KeroHotkey h) {
    Addon* a = byContext(ctx);
    return a ? input::hotkeyState(a, h) : 0u;
}
int32_t KEROSENE_CALL api_hotkey_set_enabled(void* ctx, KeroHotkey h, int32_t on) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    return input::hotkeySetEnabled(a, h, on != 0) ? KEROSENE_OK : KEROSENE_BAD_HANDLE;
}
void copyText(char* out, size_t cap, const std::string& s) {  // NUL-terminated, cut to cap bytes at a whole character
    if (!cap) return;
    size_t n = std::min(s.size(), cap - 1);
    while (n > 0 && n < s.size() && (uint8_t(s[n]) & 0xC0) == 0x80) --n;
    memcpy(out, s.data(), n);
    out[n] = 0;
}
int32_t KEROSENE_CALL api_hotkey_get_info(void* ctx, KeroHotkey h, KeroHotkeyInfoV1* out) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!out || out->size < sizeof(KeroHotkeyInfoV1)) return KEROSENE_BAD_ARG;
    const uint32_t size = out->size;
    memset(out, 0, sizeof(KeroHotkeyInfoV1));
    out->size = size;
    input::HotkeyNow n;
    if (!input::hotkeyInfo(a, h, &n)) return KEROSENE_BAD_HANDLE;
    out->key = uint32_t(n.key), out->mods = uint32_t(n.mods), out->pad = uint32_t(n.pad);
    out->enabled = n.enabled ? 1 : 0;
    copyText(out->key_text, sizeof out->key_text, n.keyText);
    copyText(out->pad_text, sizeof out->pad_text, n.padText);
    return KEROSENE_OK;
}
KeroItem KEROSENE_CALL api_add_hotkey_row(void* ctx, KeroMenu menu, KeroHotkey hk) {
    Addon* a = byContext(ctx);
    if (!a || !input::hotkeyMine(a, hk)) return 0;
    AItem* it;
    const std::string label = input::hotkeyName(hk);
    const KeroItem h = addItem(ctx, menu, Kind::Hotkey, label.c_str(), "", &it);
    if (h) it->hotkey = hk;
    return h;
}
uint32_t KEROSENE_CALL api_key_state(void* ctx, uint32_t vk) { return byContext(ctx) && vk < 256 ? input::keyState(int(vk)) : 0u; }
uint32_t KEROSENE_CALL api_key_modifiers(void* ctx) { return byContext(ctx) ? uint32_t(input::modifiers()) : 0u; }
uint32_t KEROSENE_CALL api_text_typed(void* ctx, char* out, uint32_t cap) {
    if (out && cap) *out = 0;
    if (!byContext(ctx)) return 0;
    const std::string t = input::typed();
    if (!out || !cap) return uint32_t(t.size());
    size_t n = std::min(t.size(), size_t(cap - 1));
    while (n > 0 && n < t.size() && (uint8_t(t[n]) & 0xC0) == 0x80) --n;  // a whole character
    memcpy(out, t.data(), n);
    out[n] = 0;
    return uint32_t(n);
}
int32_t KEROSENE_CALL api_pad_state(void* ctx, KeroPadStateV1* out) {
    if (!byContext(ctx)) return KEROSENE_NOT_ACTIVE;
    if (!out || out->size < sizeof(KeroPadStateV1)) return KEROSENE_BAD_ARG;
    const uint32_t size = out->size;
    const bool ok = input::pad(out);
    out->size = size;
    return ok ? KEROSENE_OK : KEROSENE_ERROR;
}
int32_t KEROSENE_CALL api_mouse_state(void* ctx, KeroMouseStateV1* out) {
    if (!byContext(ctx)) return KEROSENE_NOT_ACTIVE;
    if (!out || out->size < sizeof(KeroMouseStateV1)) return KEROSENE_BAD_ARG;
    const uint32_t size = out->size;
    const bool ok = input::mouse(out);
    out->size = size;
    return ok ? KEROSENE_OK : KEROSENE_ERROR;
}
int32_t KEROSENE_CALL api_mouse_in_hud(void* ctx, KeroHud hud, float out_xy[2]) {
    Addon* a = byContext(ctx);
    if (!a) return -1;
    KeroMouseStateV1 m{};
    m.size = sizeof m;
    if (!input::mouse(&m)) return -1;
    float x = 0, y = 0;
    const int r = hud::pointIn(a, hud, m.x, m.y, &x, &y);
    if (r < 0) return -1;
    if (out_xy) out_xy[0] = x, out_xy[1] = y;
    return m.inside ? r : 0;
}
uint32_t KEROSENE_CALL api_input_name(void* ctx, uint32_t key, uint32_t mods, uint32_t pad, char* out, uint32_t cap) {
    if (out && cap) *out = 0;
    if (!byContext(ctx)) return 0;
    const std::string s = input::inputName(key < 256 ? int(key) : 0, int(mods & 7u), int(pad & 0xFFFFu));
    if (out && cap) copyText(out, cap, s);
    return uint32_t(s.size());
}
uint32_t KEROSENE_CALL api_input_capture(void* ctx, uint32_t what) {
    Addon* a = byContext(ctx);
    return a ? input::capture(a, what) : 0u;
}
int32_t KEROSENE_CALL api_block_key(void* ctx, uint32_t vk) {
    if (!byContext(ctx)) return KEROSENE_NOT_ACTIVE;
    if (!vk || vk >= 256) return KEROSENE_BAD_ARG;
    return input::blockKey(int(vk)) ? KEROSENE_OK : KEROSENE_ERROR;
}

// ---- (API 1.3) JSON (named events: api_emit_event and api_subscribe_named are after the bus, below) ------------------
// The last JSON json_get parsed, kept: an addon reading several values of one event parses it once.
std::string g_jsonText;
json::Value g_jsonRoot;
bool g_jsonOk = false;
std::string numberText(double d) {
    if (std::floor(d) == d && std::fabs(d) < 9e15) return util::fmt("%lld", static_cast<long long>(d));
    std::string t = util::fmt("%.15g", d);
    if (strtod(t.c_str(), nullptr) != d) t = util::fmt("%.17g", d);
    return t;
}
int32_t KEROSENE_CALL api_json_get(void* ctx, const char* text, const char* path, char* out, uint32_t cap) {
    if (out && cap) *out = 0;
    if (!byContext(ctx) || !text) return KEROSENE_JSON_NONE;
    if (!g_jsonOk || g_jsonText != text) {
        g_jsonText = text;
        g_jsonRoot = json::Value{};
        g_jsonOk = json::parse(g_jsonText, &g_jsonRoot);
    }
    if (!g_jsonOk) return KEROSENE_JSON_NONE;
    const json::Value* v = &g_jsonRoot;
    std::string p = path ? path : "";
    size_t at = 0;
    while (at < p.size()) {
        size_t dot = p.find('.', at);
        if (dot == std::string::npos) dot = p.size();
        const std::string seg = p.substr(at, dot - at);
        at = dot + 1;
        if (seg == "#" && dot == p.size()) {  // a count: of an array's items, an object's members, a string's bytes
            const size_t n = v->type == json::Value::Array ? v->arr.size() : v->type == json::Value::Object ? v->obj.size()
                             : v->type == json::Value::String ? v->str.size() : 0;
            if (out && cap) copyText(out, cap, std::to_string(n));
            return v->type == json::Value::Array || v->type == json::Value::Object || v->type == json::Value::String ? KEROSENE_JSON_NUMBER : KEROSENE_JSON_NONE;
        }
        if (v->type == json::Value::Object) {
            v = v->get(seg.c_str());
        } else if (v->type == json::Value::Array && !seg.empty() && seg.find_first_not_of("0123456789") == std::string::npos && seg.size() < 10) {
            const size_t i = size_t(std::stoul(seg));
            v = i < v->arr.size() ? &v->arr[i] : nullptr;
        } else {
            v = nullptr;
        }
        if (!v) return KEROSENE_JSON_NONE;
    }
    std::string t;
    int32_t kind = KEROSENE_JSON_NULL;
    switch (v->type) {
    case json::Value::Null: t = "null"; kind = KEROSENE_JSON_NULL; break;
    case json::Value::Bool: t = v->b ? "true" : "false"; kind = KEROSENE_JSON_BOOL; break;
    case json::Value::Number: t = numberText(v->num); kind = KEROSENE_JSON_NUMBER; break;
    case json::Value::String: t = v->str; kind = KEROSENE_JSON_STRING; break;
    case json::Value::Array: t = json::write(*v, false); kind = KEROSENE_JSON_ARRAY; break;
    case json::Value::Object: t = json::write(*v, false); kind = KEROSENE_JSON_OBJECT; break;
    }
    if (out && cap) copyText(out, cap, t);
    return kind;
}
uint32_t KEROSENE_CALL api_json_quote(void* ctx, const char* text, char* out, uint32_t cap) {
    if (out && cap) *out = 0;
    if (!byContext(ctx)) return 0;
    const std::string q = json::write(json::Value::string(text ? text : ""), false);
    if (out && cap) copyText(out, cap, q);
    return uint32_t(q.size());
}

// ---- (API 1.3) dependencies and services -----------------------------------------------------------------------------
// An addon names the addons it needs in a static export (KEROSENE_ADDON_REQUIRES), read before its init: Kerosene
// starts those first and holds it Waiting, with the reason, until they run (resolve(), after the starting and stopping
// code). Services are functions an addon publishes under a name and others call by it: the call runs at once, inside
// the caller's call, guarded as the provider's own (a fault there is the provider's), its JSON checked once and handed
// to json_get already read. Interfaces are pointers published the same way, for addons that want no checks at all.
// What goes away is told at once (tellNow), so nobody calls into an addon that stopped; what comes, on the next frame.
std::vector<Addon*> listed();

// Versions part by part, numbers as numbers (1.10 after 1.9, a missing part is 0), then a pre-release (1.2.0-beta)
// before its release, its dotted parts compared as semver does. A leading v and build metadata (+...) don't count.
int cmpNumber(std::string x, std::string y) {
    x.erase(0, std::min(x.find_first_not_of('0'), x.size()));
    y.erase(0, std::min(y.find_first_not_of('0'), y.size()));
    if (x.size() != y.size()) return x.size() < y.size() ? -1 : 1;
    return x < y ? -1 : x > y ? 1 : 0;
}
int vercmp(std::string a, std::string b) {
    auto prep = [](std::string& v, std::string& pre) {
        v = util::trim(v);
        if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v.erase(0, 1);
        if (const size_t p = v.find('+'); p != std::string::npos) v.erase(p);
        if (const size_t p = v.find('-'); p != std::string::npos) pre = v.substr(p + 1), v.erase(p);
    };
    std::string pa, pb;
    prep(a, pa), prep(b, pb);
    const std::vector<std::string> xa = util::split(a, '.'), xb = util::split(b, '.');
    for (size_t i = 0; i < std::max(xa.size(), xb.size()); ++i) {
        const std::string x = i < xa.size() ? xa[i] : "0", y = i < xb.size() ? xb[i] : "0";
        const size_t dx = std::min(x.find_first_not_of("0123456789"), x.size()), dy = std::min(y.find_first_not_of("0123456789"), y.size());
        if (const int c = cmpNumber(x.substr(0, dx), y.substr(0, dy))) return c;
        if (const int c = x.compare(dx, std::string::npos, y, dy, std::string::npos)) return c < 0 ? -1 : 1;  // "2a" after "2"
    }
    if (pa.empty() != pb.empty()) return pa.empty() ? 1 : -1;
    const std::vector<std::string> ia = util::split(pa, '.'), ib = util::split(pb, '.');
    for (size_t i = 0; i < std::min(ia.size(), ib.size()); ++i) {
        const bool na = !ia[i].empty() && ia[i].find_first_not_of("0123456789") == std::string::npos;
        const bool nb = !ib[i].empty() && ib[i].find_first_not_of("0123456789") == std::string::npos;
        if (na != nb) return na ? -1 : 1;  // numbers before words (1.0.0-1 before 1.0.0-alpha)
        if (const int c = na ? cmpNumber(ia[i], ib[i]) : ia[i].compare(ib[i])) return c < 0 ? -1 : 1;
    }
    return ia.size() == ib.size() ? 0 : ia.size() < ib.size() ? -1 : 1;
}

bool fits(const Need& n, const std::string& version) {
    for (const Cond& c : n.conds) {
        const int r = vercmp(version, c.ver);
        if (!(c.op == kEq ? r == 0 : c.op == kGe ? r >= 0 : c.op == kGt ? r > 0 : c.op == kLe ? r <= 0 : r < 0)) return false;
    }
    return true;
}
// "1.2 or later, before 2"
std::string versionsText(const Need& n) {
    std::string t;
    for (const Cond& c : n.conds) {
        const char* f = c.op == kGe ? "%s or later" : c.op == kGt ? "after %s" : c.op == kLe ? "%s or earlier" : c.op == kLt ? "before %s" : "%s";
        t += (t.empty() ? "" : ", ") + util::fmt(f, c.ver.c_str());
    }
    return t;
}
// Kerosene's own version for "kerosene >= x": its tag (-alpha) doesn't count, so 0.13.5-alpha is 0.13.5.
std::string keroseneVersion() {
    std::string v = KEROSENE_VERSION_STRING;
    if (const size_t p = v.find('-'); p != std::string::npos) v.erase(p);
    return v;
}

// One requirement: [? or !] id, then the versions it must match (">= 1.2 < 2", "^1.2", "1.2" alone: 1.2 or later, "*").
bool parseNeed(const std::string& raw, Need* n, std::string* why) {
    *n = Need{};
    const std::string s = util::trim(raw);
    n->line = s;
    auto space = [&](size_t i) { return i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == ','); };
    size_t i = 0;
    if (i < s.size() && (s[i] == '?' || s[i] == '!')) n->kind = s[i++];
    while (space(i)) ++i;
    const size_t st = i;
    while (i < s.size() && (isalnum(static_cast<unsigned char>(s[i])) || s[i] == '.' || s[i] == '_' || s[i] == '-')) ++i;
    n->id = s.substr(st, i - st);
    if (!validId(n->id.c_str())) return *why = "it doesn't start with an addon id", false;
    while (i < s.size()) {
        while (space(i)) ++i;
        if (i >= s.size()) break;
        if (s[i] == '*') { ++i; continue; }  // any version
        int op = kGe;
        bool caret = false;
        if (!s.compare(i, 2, ">=")) op = kGe, i += 2;
        else if (!s.compare(i, 2, "<=")) op = kLe, i += 2;
        else if (!s.compare(i, 2, "==")) op = kEq, i += 2;
        else if (s[i] == '>') op = kGt, ++i;
        else if (s[i] == '<') op = kLt, ++i;
        else if (s[i] == '=') op = kEq, ++i;
        else if (s[i] == '^') caret = true, ++i;
        while (space(i)) ++i;
        const size_t vs = i;
        while (i < s.size() && (isalnum(static_cast<unsigned char>(s[i])) || s[i] == '.' || s[i] == '-' || s[i] == '+')) ++i;
        std::string v = s.substr(vs, i - vs);
        const size_t d = !v.empty() && (v[0] == 'v' || v[0] == 'V') ? 1 : 0;
        if (v.size() <= d || !isdigit(static_cast<unsigned char>(v[d]))) {
            const std::string bad = s.substr(vs, std::max<size_t>(1, i - vs));
            return *why = util::fmt("\"%s\" isn't a version", bad.c_str()), false;
        }
        if (caret) {  // ^1.2: 1.2 or later, before the next one that may break it (2.0; for ^0.3, 0.4)
            const std::vector<std::string> parts = util::split(v.substr(d), '.');
            const long major = atol(parts[0].c_str()), minor = parts.size() > 1 ? atol(parts[1].c_str()) : 0;
            n->conds.push_back({kGe, v});
            n->conds.push_back({kLt, major > 0 ? util::fmt("%ld", major + 1) : util::fmt("0.%ld", minor + 1)});
        } else {
            n->conds.push_back({op, v});
        }
    }
    if (n->conds.size() > 8) return *why = "more than 8 versions", false;
    return true;
}

// Its KEROSENE_ADDON_REQUIRES lines, read from the module (another plugin's memory: guarded) and parsed. A line that
// can't be read stops it from starting: a dependency left out could crash it, so it says why in its Waiting row.
void readNeeds(Addon& a) {
    if (!a.mod.reqs) return;
    std::vector<std::string> lines;
    guarded(nullptr, "requires", [&] {
        for (int r = 0; r < KEROSENE_MAX_REQUIRES; ++r) {
            const char* row = a.mod.reqs[r];
            size_t len = 0;
            while (len < KEROSENE_MAX_REQUIRE && row[len]) ++len;
            if (!len) break;
            lines.emplace_back(row, len);
        }
    });
    for (const std::string& l : lines) {
        Need n;
        std::string why;
        if (!parseNeed(l, &n, &why)) {
            a.needsBad = util::fmt("Its requirement \"%s\" can't be read: %s", clip(l.c_str(), 80).c_str(), why.c_str());
            util::log("addon %s: KEROSENE_ADDON_REQUIRES \"%s\": %s, so it won't start until that's fixed", a.info.id, l.c_str(), why.c_str());
            continue;
        }
        if (n.id == a.info.id) {
            util::log("addon %s: KEROSENE_ADDON_REQUIRES names the addon itself (\"%s\"): left out", a.info.id, l.c_str());
            continue;
        }
        a.needs.push_back(std::move(n));
    }
    if (!a.needs.empty()) {
        std::string all;
        for (const Need& n : a.needs) all += (all.empty() ? "" : "; ") + n.line;
        util::log("addon %s requires: %s", a.info.id, all.c_str());
    }
}

// The running addon with this id, and the record of one that isn't running (waiting, off, faulted, failed).
Addon* runningAddon(const std::string& id) {
    for (auto& a : g_addons)
        if (a->state == State::Active && id == a->info.id) return a.get();
    return nullptr;
}
Addon* idleAddon(const std::string& id) {
    for (auto& a : g_addons)
        if (a->state != State::Active && a->state != State::Gone && a->state != State::Replaced && id == a->info.id) return a.get();
    return nullptr;
}
// The name an addon id was last seen under (one that's gone too), or the id.
std::string nameFor(const std::string& id) {
    for (size_t i = g_addons.size(); i-- > 0;)
        if (id == g_addons[i]->info.id) return g_addons[i]->info.name;
    return id;
}
// "Kerosene Multiplayer 1.2 or later"
std::string needText(const Need& n, const std::string& name) {
    return n.conds.empty() ? name : name + " " + versionsText(n);
}

// ---- services ----
struct Service {
    Addon* owner = nullptr;
    uint32_t kind = KEROSENE_SERVICE_FUNCTION;
    KeroServiceFn fn = nullptr;
    void* user = nullptr;
    const void* table = nullptr;  // an interface
    uint64_t calls = 0;
};
std::map<std::string, Service, std::less<>> g_services;  // by name; looked up without a copy of the name
// A call running now (calls nest: a service may call another). call_reply finds its own here.
struct Frame {
    const KeroCallV1* call;
    const Addon* provider;
    std::string reply;
    json::Value parsed;
    bool replied = false;
};
std::vector<Frame*> g_frames;
constexpr size_t kMaxDepth = 16;
constexpr size_t kMaxCallJson = size_t(1) << 20;
bool g_busCallSaid = false;  // a plugin or Lua mod's first kerosene.call was logged

KeroAddonEventV1 addonEvent(const Addon& a, uint32_t reason) {
    KeroAddonEventV1 d{};
    snprintf(d.id, sizeof d.id, "%s", a.info.id);
    snprintf(d.name, sizeof d.name, "%s", a.info.name);
    snprintf(d.version, sizeof d.version, "%s", a.info.version);
    d.reason = reason;
    return d;
}
KeroServiceEventV1 serviceEvent(const std::string& name, const Addon& owner, uint32_t kind) {
    KeroServiceEventV1 d{};
    snprintf(d.name, sizeof d.name, "%s", name.c_str());
    snprintf(d.provider, sizeof d.provider, "%s", owner.info.id);
    d.kind = kind;
    return d;
}
// Something went away: every other running addon that listens hears it now, before anything else happens (it may
// hold a pointer into it), in the order of the Addons page; and plugins and Lua mods on the bus.
void tellNow(uint32_t type, const void* data, size_t size, const Addon* except) {
    bus::announce(type, data, size);
    const KeroEventV1 ev{sizeof(KeroEventV1), type, util::now(), data, uint32_t(size)};
    for (Addon* a : listed()) {
        if (a == except || a->state != State::Active) continue;
        const std::vector<Subscription> subs = a->subs;  // it may unsubscribe inside
        for (const Subscription& sub : subs)
            if (sub.type == type && a->state == State::Active) guarded(a, "event", [&] { sub.fn(sub.user, &ev); });
    }
}
// Something came: told on the next frame (not inside the call that made it), never to the addon it is about, and only
// if it is still there then (deliver checks).
void tellLater(uint32_t type, const void* data, size_t size, const Addon* except) {
    bus::announce(type, data, size);
    bool wanted = false;
    for (const auto& a : g_addons)
        if (a->state == State::Active && a.get() != except)
            for (const Subscription& sub : a->subs) wanted = wanted || sub.type == type;
    if (!wanted || g_pending.size() >= size_t(g_cfg.maxEvents)) return;
    Pending e{type, util::now(), {}};
    e.data.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    e.except = except;
    g_pending.push_back(std::move(e));
}
uint32_t stopReason(State to) {
    return to == State::Faulted ? KEROSENE_STOPPED_FAULTED : to == State::Waiting ? KEROSENE_STOPPED_WAITING
           : to == State::Gone ? KEROSENE_STOPPED_GONE : KEROSENE_STOPPED_OFF;
}
void tellStopped(Addon& a, State to) {
    if (!a.announced) return;  // never started (its init failed): nobody heard it start either
    a.announced = false;
    const KeroAddonEventV1 d = addonEvent(a, stopReason(to));
    tellNow(KEROSENE_EVENT_ADDON_STOPPED, &d, sizeof d, &a);
}
// After a successful init: its services (published in init), then the addon itself, for the others on the next frame.
void tellStarted(Addon& a) {
    a.announced = true;
    for (const auto& [name, s] : g_services)
        if (s.owner == &a) {
            const KeroServiceEventV1 d = serviceEvent(name, a, s.kind);
            tellLater(KEROSENE_EVENT_SERVICE_ADDED, &d, sizeof d, &a);
        }
    const KeroAddonEventV1 d = addonEvent(a, 0);
    tellLater(KEROSENE_EVENT_ADDON_STARTED, &d, sizeof d, &a);
}
void unpublishAll(Addon& a) {
    std::vector<std::pair<std::string, uint32_t>> gone;
    for (auto it = g_services.begin(); it != g_services.end();)
        if (it->second.owner == &a) gone.emplace_back(it->first, it->second.kind), it = g_services.erase(it);
        else ++it;
    if (!a.announced || g_shutting) return;  // in its init nobody had heard of them yet
    for (const auto& [name, kind] : gone) {
        const KeroServiceEventV1 d = serviceEvent(name, a, kind);
        tellNow(KEROSENE_EVENT_SERVICE_REMOVED, &d, sizeof d, &a);
    }
}

// The running addons that need p (any version), and theirs, stopped latest-started first, so each one's shutdown runs
// while what it needs still works. They wait, and start again on their own when it's back (KEROSENE_INIT_DEPENDENCY).
bool g_quietStops = false;  // the master switch: everything stops, no message for each
void stopUsers(const Addon& p, const char* what) {
    if (g_shutting) return;
    std::vector<Addon*> users;
    std::vector<std::string> ids{p.info.id};
    for (size_t k = 0; k < ids.size(); ++k)
        for (auto& u : g_addons) {
            if (u->state != State::Active || u.get() == &p || std::find(users.begin(), users.end(), u.get()) != users.end()) continue;
            for (const Need& n : u->needs)
                if (!n.kind && n.id == ids[k]) {
                    users.push_back(u.get());
                    ids.push_back(u->info.id);
                    break;
                }
        }
    if (users.empty()) return;
    std::sort(users.begin(), users.end(), [](const Addon* x, const Addon* y) { return x->startSeq > y->startSeq; });
    std::string names;
    for (Addon* u : users) {
        if (u->state != State::Active) continue;
        if (u->mod.shutdown) guarded(u, "shutdown", [&] { u->mod.shutdown(); });
        if (u->state != State::Active) continue;  // its shutdown faulted it off
        u->startReason = KEROSENE_INIT_DEPENDENCY;
        u->waitWhy = util::fmt("Needs %s, which %s", p.info.name, what);
        u->waitSaid = true;  // the message below says it
        retire(*u, State::Waiting);
        util::log("addon %s: stopped, as %s %s; it starts again when that's back", u->info.id, p.info.id, what);
        names += (names.empty() ? "" : ", ") + std::string(u->info.name);
    }
    if (!names.empty() && !g_quietStops) util::notify("Also stopped: %s (needs %s)", names.c_str(), p.info.name);
}

// ---- the calls ----
bool serviceName(const Addon& a, const char* what, const char* name) {
    if (!validEventName(name, false)) {
        util::log("addon %s: %s: \"%s\" isn't a service name (1 to 128 of A-Z a-z 0-9 _ : . -)", a.info.id, what, clip(name ? name : "", 64).c_str());
        return false;
    }
    if (!strncmp(name, "kerosene.", 9)) {
        util::log("addon %s: %s %s: kerosene.* is Aerosine's own", a.info.id, what, name);
        return false;
    }
    return true;
}
int32_t addService(void* ctx, const char* what, const char* name, KeroServiceFn fn, void* user, const void* table, uint32_t kind) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (kind == KEROSENE_SERVICE_FUNCTION ? !fn : !table) return KEROSENE_BAD_ARG;
    if (!serviceName(*a, what, name)) return KEROSENE_BAD_ARG;
    if (const auto it = g_services.find(std::string_view(name)); it != g_services.end()) {
        util::log("addon %s: %s %s: %s has it already", a->info.id, what, name, it->second.owner == a ? "this addon" : it->second.owner->info.id);
        return KEROSENE_DUPLICATE_ID;
    }
    int mine = 0;
    for (const auto& kv : g_services) mine += kv.second.owner == a;
    if (mine >= g_cfg.maxServices) {
        limitReached(*a, "services");
        return KEROSENE_LIMIT;
    }
    Service s;
    s.owner = a, s.kind = kind, s.fn = fn, s.user = user, s.table = table;
    g_services.emplace(name, s);
    if (a->announced) {  // in its init, they're told with the addon itself once it has started
        const KeroServiceEventV1 d = serviceEvent(name, *a, kind);
        tellLater(KEROSENE_EVENT_SERVICE_ADDED, &d, sizeof d, a);
    }
    return KEROSENE_OK;
}

// json_get's one-entry cache (above): a call's arguments and its reply are read once here, and json_get finds them read.
void primeJson(const std::string& text, json::Value&& v) {
    g_jsonText = text;
    g_jsonRoot = std::move(v);
    g_jsonOk = true;
}
std::string stateName(const Addon& a) {
    switch (a.state) {
    case State::Active: return "running";
    case State::Waiting: return "waiting";
    case State::Disabled: return "off";
    case State::Faulted: case State::Rejected: return "failed";
    default: return "gone";
    }
}
// kerosene.version, kerosene.addons and kerosene.services: what's there, for addons, plugins and Lua mods alike.
int32_t builtin(const char* name, std::string* out) {
    using json::Value;
    Value v = Value::object();
    if (!strcmp(name, "kerosene.version")) {
        v.set("kerosene", Value::string(KEROSENE_VERSION_STRING));
        v.set("api", Value::string(util::fmt("%u.%u", KEROSENE_ADDON_ABI_MAJOR, KEROSENE_ADDON_ABI_MINOR)));
        v.set("game_build", Value::number(double(getGameVersion())));
    } else if (!strcmp(name, "kerosene.addons")) {
        Value list = Value::array();
        for (Addon* a : listed()) {
            Value o = Value::object();
            o.set("id", Value::string(a->info.id));
            o.set("name", Value::string(a->info.name));
            o.set("version", Value::string(a->info.version));
            o.set("state", Value::string(stateName(*a)));
            if (a->state == State::Waiting && !a->waitWhy.empty()) o.set("why", Value::string(a->waitWhy));
            Value needs = Value::array();
            for (const Need& n : a->needs) needs.arr.push_back(Value::string(n.line));
            o.set("requires", std::move(needs));
            list.arr.push_back(std::move(o));
        }
        v.set("addons", std::move(list));
    } else if (!strcmp(name, "kerosene.services")) {
        Value list = Value::array();
        for (const auto& [n, s] : g_services) {
            if (s.owner->state != State::Active) continue;
            Value o = Value::object();
            o.set("name", Value::string(n));
            o.set("provider", Value::string(s.owner->info.id));
            o.set("kind", Value::string(s.kind == KEROSENE_SERVICE_INTERFACE ? "interface" : "function"));
            list.arr.push_back(std::move(o));
        }
        v.set("services", std::move(list));
    } else {
        return KEROSENE_NOT_FOUND;
    }
    *out = json::write(v, false);
    return KEROSENE_OK;
}
// A call, from an addon (caller) or from a plugin or Lua mod through the bus (caller null, callerId ""). *out gets the
// reply ("null" when there's none, or on an error).
int32_t doCall(Addon* caller, const char* callerId, const char* name, const char* json, std::string* out) {
    *out = "null";
    const char* who = caller ? caller->info.id : "kerosene.call";
    auto sayOnce = [&](const std::string& key, const std::string& line) {
        if (caller && contains(caller->callSaid, key)) return;
        if (caller) caller->callSaid.push_back(key);
        util::log("addon %s: %s", who, line.c_str());
    };
    if (!validEventName(name, false)) {
        sayOnce("?", util::fmt("call: \"%s\" isn't a service name", clip(name ? name : "", 64).c_str()));
        return KEROSENE_BAD_ARG;
    }
    std::string args = json && *json ? json : "null";
    json::Value parsed;
    std::string why;
    if (args.size() > kMaxCallJson || !json::parse(args, &parsed, &why)) {
        sayOnce(std::string("json ") + name, util::fmt("call %s: the arguments aren't JSON (%s)", name, args.size() > kMaxCallJson ? "more than 1 MiB" : why.c_str()));
        return KEROSENE_BAD_ARG;
    }
    if (!strncmp(name, "kerosene.", 9)) return builtin(name, out);
    const auto it = g_services.find(std::string_view(name));
    if (it == g_services.end() || it->second.owner->state != State::Active) {
        sayOnce(name, util::fmt("call %s: no running addon offers it", name));
        return KEROSENE_NOT_FOUND;
    }
    if (it->second.kind != KEROSENE_SERVICE_FUNCTION) {
        sayOnce(name, util::fmt("call %s: it's an interface (get_interface), not a function", name));
        return KEROSENE_BAD_ARG;
    }
    if (g_frames.size() >= kMaxDepth) {
        sayOnce(std::string("depth ") + name, util::fmt("call %s: more than %d calls inside each other (do two services call each other?)", name, int(kMaxDepth)));
        return KEROSENE_LIMIT;
    }
    Service& s = it->second;
    ++s.calls;
    Addon* const p = s.owner;  // copied: the service may unpublish itself while it runs
    const KeroServiceFn fn = s.fn;
    void* const user = s.user;
    const KeroCallV1 c{sizeof(KeroCallV1), name, args.c_str(), uint32_t(args.size()), callerId};
    primeJson(args, std::move(parsed));
    Frame f{&c, p, {}, {}, false};
    const size_t depth = g_frames.size();
    g_frames.push_back(&f);
    int32_t r = KEROSENE_ERROR;
    const std::string what = std::string("service ") + name;
    const bool ok = guarded(p, what.c_str(), [&] { r = fn(user, &c); });
    g_frames.resize(depth);
    if (!ok) return KEROSENE_ERROR;  // the provider faulted: its fault, counted against it; the caller only hears so
    if (f.replied) {
        *out = std::move(f.reply);
        primeJson(*out, std::move(f.parsed));  // the caller's json_get on the reply finds it read
    }
    return r;
}

// ---- the API's calls ----
int32_t KEROSENE_CALL api_publish(void* ctx, const char* name, KeroServiceFn fn, void* user) {
    return addService(ctx, "publish", name, fn, user, nullptr, KEROSENE_SERVICE_FUNCTION);
}
int32_t KEROSENE_CALL api_publish_interface(void* ctx, const char* name, const void* table) {
    return addService(ctx, "publish_interface", name, nullptr, nullptr, table, KEROSENE_SERVICE_INTERFACE);
}
int32_t KEROSENE_CALL api_unpublish(void* ctx, const char* name) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const auto it = name ? g_services.find(std::string_view(name)) : g_services.end();
    if (it == g_services.end() || it->second.owner != a) return KEROSENE_NOT_FOUND;
    const std::string n = it->first;
    const uint32_t kind = it->second.kind;
    g_services.erase(it);
    if (a->announced) {
        const KeroServiceEventV1 d = serviceEvent(n, *a, kind);
        tellNow(KEROSENE_EVENT_SERVICE_REMOVED, &d, sizeof d, a);
    }
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL api_call(void* ctx, const char* name, const char* json, const char** reply) {
    if (reply) *reply = "null";
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    std::string got;
    const int32_t r = doCall(a, a->info.id, name, json, &got);
    a->lastReply = std::move(got);
    if (reply) *reply = a->lastReply.c_str();
    return r;
}
int32_t KEROSENE_CALL api_call_reply(void* ctx, const KeroCallV1* call, const char* json) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    Frame* f = nullptr;
    for (auto it = g_frames.rbegin(); it != g_frames.rend() && !f; ++it)
        if ((*it)->call == call && (*it)->provider == a) f = *it;
    if (!f) return KEROSENE_BAD_HANDLE;
    std::string j = json && *json ? json : "null";
    json::Value v;
    std::string why;
    if (j.size() > kMaxCallJson || !json::parse(j, &v, &why)) {
        util::log("addon %s: call_reply in %s: not JSON (%s)", a->info.id, call->name, j.size() > kMaxCallJson ? "more than 1 MiB" : why.c_str());
        return KEROSENE_BAD_ARG;
    }
    f->reply = std::move(j);
    f->parsed = std::move(v);
    f->replied = true;
    return KEROSENE_OK;
}
const void* KEROSENE_CALL api_get_interface(void* ctx, const char* name) {
    if (!byContext(ctx) || !name) return nullptr;
    const auto it = g_services.find(std::string_view(name));
    if (it == g_services.end() || it->second.kind != KEROSENE_SERVICE_INTERFACE || it->second.owner->state != State::Active) return nullptr;
    ++it->second.calls;
    return it->second.table;
}
int32_t KEROSENE_CALL api_service_info(void* ctx, const char* name, KeroServiceInfoV1* out) {
    if (!byContext(ctx)) return KEROSENE_NOT_ACTIVE;
    if (!out || out->size < sizeof(KeroServiceInfoV1) || !name) return KEROSENE_BAD_ARG;
    const uint32_t size = out->size;
    memset(out, 0, sizeof(KeroServiceInfoV1));
    out->size = size;
    if (!strcmp(name, "kerosene.version") || !strcmp(name, "kerosene.addons") || !strcmp(name, "kerosene.services")) {
        out->kind = KEROSENE_SERVICE_FUNCTION;
        snprintf(out->provider, sizeof out->provider, "kerosene");
        snprintf(out->version, sizeof out->version, "%s", KEROSENE_VERSION_STRING);
        return KEROSENE_OK;
    }
    const auto it = g_services.find(std::string_view(name));
    if (it == g_services.end() || it->second.owner->state != State::Active) return KEROSENE_NOT_FOUND;
    out->kind = it->second.kind;
    snprintf(out->provider, sizeof out->provider, "%s", it->second.owner->info.id);
    snprintf(out->version, sizeof out->version, "%s", it->second.owner->info.version);
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL api_has_addon(void* ctx, const char* requirement) {
    Addon* a = byContext(ctx);
    Need n;
    std::string why;
    if (!a || !requirement || !parseNeed(requirement, &n, &why) || n.kind == '!') return 0;
    if (n.id == "kerosene") return fits(n, keroseneVersion()) ? 1 : 0;
    const Addon* o = runningAddon(n.id);
    return o && fits(n, o->info.version) ? 1 : 0;
}
int32_t KEROSENE_CALL api_addon_info(void* ctx, const char* id, KeroAddonStatusV1* out) {
    if (!byContext(ctx)) return KEROSENE_NOT_ACTIVE;
    if (!out || out->size < sizeof(KeroAddonStatusV1) || !id) return KEROSENE_BAD_ARG;
    const uint32_t size = out->size;
    memset(out, 0, sizeof(KeroAddonStatusV1));
    out->size = size;
    if (!strcmp(id, "kerosene")) {
        out->state = KEROSENE_ADDON_RUNNING;
        snprintf(out->name, sizeof out->name, "Aerosine");
        snprintf(out->version, sizeof out->version, "%s", KEROSENE_VERSION_STRING);
        return KEROSENE_OK;
    }
    const Addon* o = runningAddon(id);
    if (!o) o = idleAddon(id);
    if (!o) return KEROSENE_NOT_FOUND;
    out->state = o->state == State::Active ? KEROSENE_ADDON_RUNNING : o->state == State::Waiting ? KEROSENE_ADDON_WAITING
                 : o->state == State::Disabled ? KEROSENE_ADDON_OFF : KEROSENE_ADDON_FAILED;
    snprintf(out->name, sizeof out->name, "%s", o->info.name);
    snprintf(out->version, sizeof out->version, "%s", o->info.version);
    return KEROSENE_OK;
}

void fillApi(Addon& a) {
    KeroseneApiV1& t = a.api;
    t = KeroseneApiV1{};
    t.size = sizeof(t);
    t.abi_major = KEROSENE_ADDON_ABI_MAJOR;
    t.abi_minor = KEROSENE_ADDON_ABI_MINOR;
    t.init_reason = KEROSENE_INIT_FIRST_START;
    t.kerosene_major = KEROSENE_VERSION_MAJOR;
    t.kerosene_minor = KEROSENE_VERSION_MINOR;
    t.kerosene_patch = KEROSENE_VERSION_PATCH;
    t.game_build = getGameVersion();
    t.kerosene_version = KEROSENE_VERSION_STRING;
    t.context = &a;
    t.register_tick = api_register_tick;
    t.unregister_addon = api_unregister_addon;
    t.post_job = api_post_job;
    t.menu_create = api_menu_create;
    t.menu_set_visible = api_menu_set_visible;
    t.add_action = api_add_action;
    t.add_toggle = api_add_toggle;
    t.add_int = api_add_int;
    t.add_float = api_add_float;
    t.add_list = api_add_list;
    t.add_link = api_add_link;
    t.add_info = api_add_info;
    t.item_set_label = api_item_set_label;
    t.item_set_badge = api_item_set_badge;
    t.item_set_toggle = api_item_set_toggle;
    t.item_set_int = api_item_set_int;
    t.item_set_float = api_item_set_float;
    t.item_set_list = api_item_set_list;
    t.item_remove = api_item_remove;
    t.notify = api_notify;
    t.log = api_log;
    t.subscribe = api_subscribe;
    t.unsubscribe = api_unsubscribe;
    t.menu_clear = api_menu_clear;
    t.item_set_visible = api_item_set_visible;
    t.item_set_description = api_item_set_description;
    t.get_data_dir = api_get_data_dir;
    t.get_state = api_get_state;
    t.add_data = api_add_data;
    t.add_location = api_add_location;
    t.add_header = api_add_header;
    t.add_text_input = api_add_text_input;
    t.item_set_text = api_item_set_text;
    t.item_set_saved = api_item_set_saved;
    t.spawn_vehicle = api_spawn_vehicle;
    t.spawn_ped = api_spawn_ped;
    t.spawn_object = api_spawn_object;
    t.delete_spawned = api_delete_spawned;
    t.model_key = api_model_key;
    t.model_kind = api_model_kind;
    t.get_player_position = api_get_player_position;
    t.get_workshop_info = api_get_workshop_info;
    t.open_workshop_page = api_open_workshop_page;
    t.hud_create = api_hud_create;
    t.hud_remove = api_hud_remove;
    t.hud_set_visible = api_hud_set_visible;
    t.hud_set_size = api_hud_set_size;
    t.hud_redraw = api_hud_redraw;
    t.hud_get_info = api_hud_get_info;
    t.draw_rect = api_draw_rect;
    t.draw_box = api_draw_box;
    t.draw_line = api_draw_line;
    t.draw_lines = api_draw_lines;
    t.draw_poly = api_draw_poly;
    t.draw_circle = api_draw_circle;
    t.draw_arc = api_draw_arc;
    t.draw_text = api_draw_text;
    t.draw_text_ex = api_draw_text_ex;
    t.measure_text = api_measure_text;
    t.draw_image = api_draw_image;
    t.draw_image_glow = api_draw_image_glow;
    t.clip_begin = api_clip_begin;
    t.clip_end = api_clip_end;
    t.world_to_screen = api_world_to_screen;
    t.texture_load = api_texture_load;
    t.texture_create = api_texture_create;
    t.texture_update = api_texture_update;
    t.texture_size = api_texture_size;
    t.texture_release = api_texture_release;
    t.font_load = api_font_load;
    t.register_hotkey = api_register_hotkey;
    t.hotkey_remove = api_hotkey_remove;
    t.hotkey_state = api_hotkey_state;
    t.hotkey_set_enabled = api_hotkey_set_enabled;
    t.hotkey_get_info = api_hotkey_get_info;
    t.add_hotkey_row = api_add_hotkey_row;
    t.key_state = api_key_state;
    t.key_modifiers = api_key_modifiers;
    t.text_typed = api_text_typed;
    t.pad_state = api_pad_state;
    t.mouse_state = api_mouse_state;
    t.mouse_in_hud = api_mouse_in_hud;
    t.input_name = api_input_name;
    t.input_capture = api_input_capture;
    t.block_key = api_block_key;
    t.emit_event = api_emit_event;
    t.subscribe_named = api_subscribe_named;
    t.json_get = api_json_get;
    t.json_quote = api_json_quote;
    t.publish = api_publish;
    t.unpublish = api_unpublish;
    t.call = api_call;
    t.call_reply = api_call_reply;
    t.publish_interface = api_publish_interface;
    t.get_interface = api_get_interface;
    t.service_info = api_service_info;
    t.has_addon = api_has_addon;
    t.addon_info = api_addon_info;
}

bool lowerLess(const std::string& x, const std::string& y) {
    return std::lexicographical_compare(x.begin(), x.end(), y.begin(), y.end(),
                                        [](char p, char q) { return tolower(static_cast<unsigned char>(p)) < tolower(static_cast<unsigned char>(q)); });
}

// The addons to list: alphabetical, the ones that are not running last.
std::vector<Addon*> listed() {
    std::vector<Addon*> list;
    for (auto& a : g_addons)
        if (a->state != State::Replaced) list.push_back(a.get());
    std::sort(list.begin(), list.end(), [](Addon* x, Addon* y) {
        if ((x->state == State::Active) != (y->state == State::Active)) return x->state == State::Active;
        return lowerLess(x->info.name, y->info.name);
    });
    return list;
}

const char* stateText(const Addon& a) {
    switch (a.state) {
    case State::Active: return "Active";
    case State::Disabled: return "Off";
    case State::Faulted: return "Faulted";
    case State::Rejected: return "Failed";
    case State::Waiting: return "Waiting";
    default: return "Gone";
    }
}

// An addon record whose module could still be loaded (everything but Gone and Replaced).
bool notRunningButKnown(const Addon& a) { return a.state != State::Gone && a.state != State::Replaced; }

// ---- starting and stopping one addon -------------------------------------------------------------------------
uint64_t g_seq = 0;  // (API 1.3) starts so far: an addon's startSeq
bool activate(Addon& a, uint32_t reason) {
    a.state = State::Active;
    a.ran = true;
    a.api.init_reason = reason;
    int32_t r = KEROSENE_ERROR;
    const bool ok = guarded(&a, "init", [&] { r = a.mod.init(&a.api); });
    if (!ok || r != KEROSENE_OK) {
        if (ok) a.lastError = util::fmt("init returned %d", int(r));
        if (a.state == State::Active) retire(a, State::Rejected);
        util::log("addon %s: kerosene_addon_init %s, so it is switched off", a.info.id, ok ? util::fmt("returned %d", int(r)).c_str() : "faulted");
        return false;
    }
    a.startSeq = ++g_seq;
    int services = 0;
    for (const auto& kv : g_services) services += kv.second.owner == &a;
    util::log("addon %s %s (%s): loaded, %d page(s)%s%s", a.info.id, a.info.version, a.mod.file.c_str(), int(a.menus.size()),
              services ? util::fmt(", %d service(s)", services).c_str() : "", reason == KEROSENE_INIT_DEPENDENCY ? ", again now that what it needs is back" : "");
    tellStarted(a);  // (API 1.3) the others hear of it, and its services, on the next frame
    g_pageDirty = true;
    if (!a.feeds && hasDataFiles(a)) a.feeds = true;
    if (a.feeds) g_dataDirty = true;  // its lists are read now; an addon without any doesn't restart the model checks
    return true;
}

void deactivate(Addon& a) {
    stopUsers(a, "is switched off");  // (API 1.3) the addons that need it stop first, while it still works
    if (a.mod.shutdown) guarded(&a, "shutdown", [&] { a.mod.shutdown(); });
    retire(a, State::Disabled);
    util::log("addon %s: switched off", a.info.id);
}

// ---- (API 1.3) what starts when: an addon that should run waits until everything it requires runs ------------------
// want() marks it Waiting; resolve() starts every waiting addon that can start, again and again until none can, so
// what's needed always starts first (and what's optional, when it's there). The rest keep waiting, with the reason.
void want(Addon& a, uint32_t reason) {
    a.state = State::Waiting;
    a.startReason = reason;
    a.waitWhy.clear(), a.missing.clear();
    a.waitSaid = false;
    g_pageDirty = true;
}

// Does `from` need `id`, itself or through what it needs? (A loop of addons that need each other never starts.)
bool reaches(const Addon& from, const std::string& id, int depth) {
    if (depth > 16) return false;
    for (const Need& n : from.needs) {
        if (n.kind) continue;
        if (n.id == id) return true;
        const Addon* k = runningAddon(n.id);
        if (!k) k = idleAddon(n.id);
        if (k && reaches(*k, id, depth + 1)) return true;
    }
    return false;
}

struct Block {
    std::string why;      // "" when it can start now
    std::string missing;  // an addon it needs that isn't installed
};
std::vector<const Addon*> g_visit;  // the addons being looked at, inside each other (optional loops end here)
Block blocker(const Addon& a) {
    if (!a.needsBad.empty()) return {a.needsBad, ""};
    if (std::find(g_visit.begin(), g_visit.end(), &a) != g_visit.end()) return {"Waits for itself", ""};
    g_visit.push_back(&a);
    struct Pop { ~Pop() { g_visit.pop_back(); } } pop;
    for (const Need& n : a.needs) {
        if (n.kind == '!') {
            const Addon* o = runningAddon(n.id);
            if (o && fits(n, o->info.version)) return {util::fmt("Can't run beside %s %s: switch one of them off", o->info.name, o->info.version), ""};
            continue;
        }
        if (n.id == "kerosene") {
            if (!n.kind && !fits(n, keroseneVersion())) return {util::fmt("Needs Aerosine %s (this is %s)", versionsText(n).c_str(), KEROSENE_VERSION_STRING), ""};
            continue;
        }
        if (const Addon* o = runningAddon(n.id)) {
            if (!n.kind && !fits(n, o->info.version)) return {util::fmt("Needs %s (%s is here)", needText(n, o->info.name).c_str(), o->info.version), ""};
            continue;
        }
        const Addon* k = idleAddon(n.id);
        if (k && k->state == State::Waiting) {
            if (!n.kind && reaches(*k, a.info.id, 0)) return {util::fmt("Needs %s, which needs it too: one of them must not", k->info.name), ""};
            if (std::find(g_visit.begin(), g_visit.end(), k) == g_visit.end() && blocker(*k).why.empty())
                return {util::fmt("Starts after %s", k->info.name), ""};  // it starts in this same round: then this one
            if (n.kind) continue;  // optional, and it can't start: without it
            return {util::fmt("Needs %s, which is waiting itself (%s)", k->info.name, clip(k->waitWhy.c_str(), 120).c_str()), ""};
        }
        if (n.kind) continue;  // optional: not there, or off, so without it
        if (!k) return {util::fmt("Needs %s, which isn't installed", needText(n, nameFor(n.id)).c_str()), n.id};
        if (!fits(n, k->info.version)) return {util::fmt("Needs %s (%s is installed, %s)", needText(n, k->info.name).c_str(), k->info.version, i18n::tr(stateText(*k)).c_str()), n.id};
        return {util::fmt("Needs %s, which %s", k->info.name, k->state == State::Disabled ? "is switched off"
                          : k->state == State::Faulted ? "was switched off after faults" : "failed to start"), ""};
    }
    for (const auto& o : g_addons)  // a running addon that says it can't run beside this one
        if (o->state == State::Active && o.get() != &a)
            for (const Need& n : o->needs)
                if (n.kind == '!' && n.id == a.info.id && fits(n, a.info.version))
                    return {util::fmt("%s can't run beside it: switch one of them off", o->info.name), ""};
    return {};
}

// Start a waiting addon: on its own record the first time, on a fresh one after it ran (pages from an earlier run can
// never come back). Its spawns still alive keep counting, and can still be deleted.
void start(Addon& a) {
    Addon* p = &a;
    const uint32_t reason = a.startReason;
    if (a.ran) {
        auto n = std::make_unique<Addon>(a.mod, a.info);
        fillApi(*n);
        n->needs = a.needs, n->needsBad = a.needsBad;
        n->spawned = std::move(a.spawned);
        p = n.get();
        g_addons.push_back(std::move(n));
        a.state = State::Replaced;
    }
    g_pageDirty = true;
    const bool ok = activate(*p, reason);
    if (ok && reason == KEROSENE_INIT_FIRST_START) util::toast("Addon loaded: %s", p->info.name);
    if (ok)
        for (const Need& n : p->needs)
            if (n.kind == '?')
                if (const Addon* o = runningAddon(n.id); o && !fits(n, o->info.version))
                    util::log("addon %s works with %s; %s %s is here, so it may leave that out", p->info.id, needText(n, o->info.name).c_str(), o->info.name, o->info.version);
}

bool g_inScan = false;  // the module scan is finding addons: they start together at its end (dependencies first)
bool g_resolving = false;
void resolve() {
    if (g_resolving || g_unloaded || g_shutting) return;
    g_resolving = true;
    g_resolveDirty = false;
    for (bool again = true; again;) {
        again = false;
        for (size_t i = 0; i < g_addons.size(); ++i) {  // by index: start() may add a fresh record at the end
            Addon& a = *g_addons[i];
            if (a.state != State::Waiting) continue;
            if (!g_cfg.enabled || !a.on) {
                a.state = State::Disabled;
                g_pageDirty = true;
                continue;
            }
            g_visit.clear();
            const Block b = blocker(a);
            if (b.why.empty()) {
                start(a);
                again = true;
            } else if (b.why != a.waitWhy || b.missing != a.missing) {
                a.waitWhy = b.why, a.missing = b.missing;
                g_pageDirty = true;
            }
        }
    }
    for (auto& a : g_addons)  // said once: in the log, and to the player
        if (a->state == State::Waiting && !a->waitSaid) {
            a->waitSaid = true;
            util::log("addon %s %s (%s): waiting. %s", a->info.id, a->info.version, a->mod.file.c_str(), a->waitWhy.c_str());
            util::notify("%s is waiting: %s (Settings > Advanced > Addon Settings)", a->info.name, a->waitWhy.c_str());
        }
    g_resolving = false;
}

void setOn(Addon& a, bool on) {
    a.on = on;
    const auto it = std::find(g_cfg.off.begin(), g_cfg.off.end(), a.info.id);
    if (on && it != g_cfg.off.end()) g_cfg.off.erase(it);
    if (!on && it == g_cfg.off.end()) g_cfg.off.push_back(a.info.id);
    if (!on && a.state == State::Active) deactivate(a);
    else if (!on && a.state == State::Waiting) a.state = State::Disabled, g_pageDirty = true;
    else if (on && (a.state == State::Disabled || a.state == State::Faulted || a.state == State::Rejected) && g_cfg.enabled) want(a, KEROSENE_INIT_REENABLED);
    settingsm::save();
    resolve();
}

void setMaster() {
    if (!g_cfg.enabled) {  // everything stops, the latest started first
        std::vector<Addon*> run;
        for (auto& a : g_addons)
            if (a->state == State::Active) run.push_back(a.get());
        std::sort(run.begin(), run.end(), [](const Addon* x, const Addon* y) { return x->startSeq > y->startSeq; });
        g_quietStops = true;
        for (Addon* a : run)
            if (a->state == State::Active) deactivate(*a);
        g_quietStops = false;
        for (auto& a : g_addons)
            if (a->state == State::Waiting) a->state = State::Disabled;
    } else {
        for (auto& a : g_addons)
            if (a->state == State::Disabled && a->on) want(*a, KEROSENE_INIT_REENABLED);
        resolve();
    }
    settingsm::save();
    g_pageDirty = true;
}

// ---- the pages -----------------------------------------------------------------------------------------------
int g_settingsId = -1, g_limitsId = -1;

// 0.11.0: the Addons page lists the addons' own pages; their settings are in Settings > Advanced > Addon Settings, and
// the main menu shows Addons only while there's an addon (known()), so it fits on one screen for everyone else.
void rebuildPage(ui::Menu& m) {
    const std::vector<Addon*> list = listed();
    if (list.empty()) {
        m.info("No addons loaded", "Plugins that use Aerosine's addon API show up here a minute or two after the "
               "game starts. Rescan Addons looks again.");
        return;
    }
    for (Addon* a : list) {
        if (a->state != State::Active || a->menus.empty() || !a->menus[0].visible) {
            m.info(a->info.name, a->state == State::Active    ? std::string("This addon has no pages to show.")
                                 : a->state == State::Waiting ? util::fmt("This addon is waiting. %s", a->waitWhy.c_str())
                                                              : std::string("This addon is not running: Settings > Advanced > Addon Settings switches it on and says why."))
                .val([a] { return a->state == State::Active ? std::string(a->info.version) : i18n::tr(a->state == State::Disabled ? "off" : a->state == State::Faulted ? "faulted" : a->state == State::Rejected ? "failed" : a->state == State::Waiting ? "waiting" : "gone"); });
            continue;
        }
        m.link(a->info.name, a->menus[0].ui, util::fmt("%s %s (%s)", a->info.name, a->info.version, a->info.id))
            .val([a] { return std::string(a->info.version); });
    }
}

void rebuildLimits(ui::Menu& m) {
    auto save = [] { settingsm::save(); };
    m.integer("Max Pending Jobs", &g_cfg.jobCap, 1, 16, 1, "%d", "Jobs one addon may have waiting for the worker. Above that it is told the queue is full.", save);
    m.integer("Max Items Per Page", &g_cfg.maxItems, 8, 512, 8, "%d", "Items one addon page shows at once. Removed items don't count.", save);
    m.integer("Max Pages Per Addon", &g_cfg.maxPages, 1, 64, 1, "%d", "Pages (menus) one addon may create.", save);
    m.integer("Max Event Subscriptions", &g_cfg.maxSubs, 1, 128, 1, "%d", "Events one addon may subscribe to at once.", save);
    m.integer("Max Queued Events", &g_cfg.maxEvents, 16, 512, 16, "%d", "Events waiting to be delivered on the next frame; more are dropped. Addons' named events may queue four times this (at least 256).", save);
    m.integer("Notification Interval", &g_cfg.notifyMs, 0, 5000, 50, "%d ms", "The least time between two notifications of one addon (0: no limit).", save);
    m.integer("Max Data Entries", &g_cfg.maxData, 100, 10000, 100, "%d", "Vehicles, peds and scenarios one addon may add, each.", save);
    m.integer("Max Spawned Entities", &g_cfg.maxSpawns, 1, 512, 1, "%d", "How many vehicles, peds and objects one "
                                                                         "addon can have spawned at once. Past this, "
                                                                         "its spawns are refused.", save);
    m.integer("Max HUD Widgets", &g_cfg.maxHuds, 1, 64, 1, "%d", "HUD widgets one addon may put on the screen "
              "(Settings > HUD Widgets).", save);
    m.integer("Max Textures", &g_cfg.maxTextures, 16, 4096, 16, "%d", "Pictures one addon may load or make for its "
              "widgets.", save);
    m.integer("Max Hotkeys", &g_cfg.maxHotkeys, 1, 128, 1, "%d", "Hotkeys one addon may add (Settings > Hotkeys > "
              "Addon Hotkeys).", save)
        .markNew("0.13.5");
    m.integer("Max Services", &g_cfg.maxServices, 1, 512, 1, "%d", "Services one addon may publish for other addons to "
              "call (functions and interfaces).", save)
        .markNew("0.13.5");
    m.integer("Log Lines Per 10 s", &g_cfg.logLines, 5, 500, 5, "%d", "How many log lines one addon may write in 10 seconds.", save);
}

// (API 1.3) An addon's rows for its dependencies and services, under its switch in Addon Settings.
void addonRows(ui::Menu& m, Addon* a) {
    if (a->state == State::Waiting) {
        m.info("    Waiting", a->waitWhy.empty() ? std::string("It starts in a moment.") : a->waitWhy, [a] { return a->waitWhy; });
        std::string wsName, wsItem;
        if (!a->missing.empty() && (workshop::lists(a->missing, &wsName, &wsItem) || !workshop::active())) {
            const std::string id = a->missing, item = wsItem.empty() ? a->missing : wsItem;
            m.action(util::fmt("    Get %s", wsName.empty() ? id.c_str() : wsName.c_str()),
                     "Opens its page in the Workshop, to install it. It starts after the next plugin reload, and this addon with it.", [id, item] {
                         if (!workshop::active()) workshop::openMain();  // its first page asks to turn the Workshop on
                         else if (!workshop::openItem(item)) util::notify("%s isn't in the Workshop", id.c_str());
                     });
        }
    }
    if (!a->needs.empty()) {
        std::string list;
        for (const Need& n : a->needs) {
            const Addon* o = n.id == "kerosene" ? nullptr : runningAddon(n.id);
            const Addon* k = o ? o : n.id == "kerosene" ? nullptr : idleAddon(n.id);
            const std::string have = n.id == "kerosene" ? util::fmt("Kerosene %s (Aerosine %s)", KEROSENE_VERSION_STRING, AEROSINE_VERSION_STRING)
                                     : k ? util::fmt("%s %s, %s", k->info.name, k->info.version, i18n::tr(stateText(*k)).c_str()) : std::string("not installed");
            list += util::fmt("%s%s: %s%s", list.empty() ? "" : "\n", n.line.c_str(), have.c_str(),
                              n.kind == '?' ? " (optional)" : n.kind == '!' ? " (can't run beside it)" : "");
        }
        m.info("    Requires", list, [a] { return util::fmt("%d", int(a->needs.size())); });
    }
    int mine = 0;
    std::string names;
    for (const auto& [name, sv] : g_services)
        if (sv.owner == a && ++mine <= 24)
            names += util::fmt("%s%s%s (%llu calls)", names.empty() ? "" : "\n", name.c_str(), sv.kind == KEROSENE_SERVICE_INTERFACE ? ", an interface" : "",
                               static_cast<unsigned long long>(sv.calls));
    if (mine) m.info("    Services", names, [a] {
        int c = 0;
        for (const auto& kv : g_services) c += kv.second.owner == a;
        return util::fmt("%d", c);
    });
}

void rebuildSettings(ui::Menu& m) {
    m.toggle("Addons Enabled", &g_cfg.enabled, "Master switch. Off: every addon is stopped and none is started.", [] { setMaster(); });
    m.toggle("Save Addon Values", &g_cfg.saveValues, "Keep the values an addon saves and give them back next time. "
                                                     "Off: it starts from its own defaults.", [] { settingsm::save(); });
    m.action("Rescan Addons", "Look for new addons now. Aerosine also checks on its own after the game starts, then "
                              "every 2 minutes.", [] {
        const size_t before = g_addons.size();
        instance::rescan();
        util::notify("Rescan done: %d new addon(s)", int(g_addons.size() - before));
    });
    m.link("Limits", g_limitsId, "How much one addon may use: items, pages, jobs, events, messages.");
    m.integer("Fault Limit", &g_cfg.faultLimit, 1, 10, 1, "%d", "Faults (crashes) inside the window that switch an addon off.", [] { settingsm::save(); });
    m.integer("Fault Window", &g_cfg.faultWindow, 5, 120, 5, "%d s", "How many seconds the faults are counted over.", [] { settingsm::save(); });
    m.integer("Slow Callback Warning", &g_cfg.slowMs, 0, 50, 1, "%d ms", "Log an addon call that takes longer than this (0 is off). It is never stopped.", [] { settingsm::save(); });
    for (Addon* a : listed()) {
        m.toggle(a->info.name, &a->on, util::fmt("%s %s (%s)", a->info.version, a->info.id, a->mod.file.c_str()), [a] { setOn(*a, a->on); });
        m.info("    Status", "", [a] { return i18n::tr(stateText(*a)); });
        addonRows(m, a);  // (API 1.3) why it waits, what it requires, the services it offers
        if (!a->lastError.empty()) m.info("    Last error", "The latest fault of this addon.", [a] { return a->lastError; });
    }
}
}  // namespace

int settingsMenu() { return g_settingsId; }
int known() { return int(listed().size()); }

int buildMenu() {
    g_pageId = ui::create("Addons", "addons");
    g_settingsId = ui::create("Addon Settings", "addon_settings");
    g_limitsId = ui::create("Addon Limits", "addon_limits");
    ui::get(g_pageId).remember = false;      // each addon's switch is saved by the addon code (settings.ini)
    ui::get(g_settingsId).remember = false;  // saved in settings.ini by the addon code itself
    ui::get(g_limitsId).remember = false;
    ui::get(g_pageId).rebuild = rebuildPage;
    ui::get(g_settingsId).rebuild = rebuildSettings;
    ui::get(g_limitsId).rebuild = rebuildLimits;
    return g_pageId;
}

void readSettings(const util::Ini& ini) {
    g_cfg.enabled = ini.geti("addons_enabled", 1) != 0;
    g_cfg.jobCap = std::min(16, std::max(1, ini.geti("addon_job_cap", 8)));
    g_cfg.faultLimit = std::min(10, std::max(1, ini.geti("addon_fault_limit", 3)));
    g_cfg.faultWindow = std::min(120, std::max(5, ini.geti("addon_fault_window", 30)));
    g_cfg.slowMs = std::min(50, std::max(0, ini.geti("addon_slow_ms", 5)));
    g_cfg.maxItems = std::min(512, std::max(8, ini.geti("addon_max_items", 128)));
    g_cfg.maxPages = std::min(64, std::max(1, ini.geti("addon_max_pages", 32)));
    g_cfg.maxSubs = std::min(128, std::max(1, ini.geti("addon_max_subscriptions", 32)));
    g_cfg.maxEvents = std::min(512, std::max(16, ini.geti("addon_max_events", 64)));
    g_cfg.notifyMs = std::min(5000, std::max(0, ini.geti("addon_notify_ms", 400)));
    g_cfg.logLines = std::min(500, std::max(5, ini.geti("addon_log_lines", 40)));
    g_cfg.maxData = std::min(10000, std::max(100, ini.geti("addon_max_data", 2000)));
    g_cfg.maxSpawns = std::min(512, std::max(1, ini.geti("addon_max_spawns", 64)));
    g_cfg.maxHuds = std::min(64, std::max(1, ini.geti("addon_max_huds", 16)));
    g_cfg.maxTextures = std::min(4096, std::max(16, ini.geti("addon_max_textures", 256)));
    g_cfg.maxHotkeys = std::min(128, std::max(1, ini.geti("addon_max_hotkeys", 32)));
    g_cfg.maxServices = std::min(512, std::max(1, ini.geti("addon_max_services", 64)));
    g_cfg.saveValues = ini.geti("addon_save_values", 1) != 0;
    g_cfg.off.clear();
    const std::string list = ini.get("addon_disabled", "");
    for (size_t i = 0; i < list.size();) {
        size_t j = list.find(',', i);
        if (j == std::string::npos) j = list.size();
        const std::string id = util::trim(list.substr(i, j - i));
        if (!id.empty()) g_cfg.off.push_back(id);
        i = j + 1;
    }
}

void writeSettings(util::Ini& ini) {
    ini.seti("addons_enabled", g_cfg.enabled);
    ini.seti("addon_job_cap", g_cfg.jobCap);
    ini.seti("addon_fault_limit", g_cfg.faultLimit);
    ini.seti("addon_fault_window", g_cfg.faultWindow);
    ini.seti("addon_slow_ms", g_cfg.slowMs);
    ini.seti("addon_max_items", g_cfg.maxItems);
    ini.seti("addon_max_pages", g_cfg.maxPages);
    ini.seti("addon_max_subscriptions", g_cfg.maxSubs);
    ini.seti("addon_max_events", g_cfg.maxEvents);
    ini.seti("addon_notify_ms", g_cfg.notifyMs);
    ini.seti("addon_log_lines", g_cfg.logLines);
    ini.seti("addon_max_data", g_cfg.maxData);
    ini.seti("addon_max_spawns", g_cfg.maxSpawns);
    ini.seti("addon_max_huds", g_cfg.maxHuds);
    ini.seti("addon_max_textures", g_cfg.maxTextures);
    ini.seti("addon_max_hotkeys", g_cfg.maxHotkeys);
    ini.seti("addon_max_services", g_cfg.maxServices);
    ini.seti("addon_save_values", g_cfg.saveValues ? 1 : 0);
    std::string list;
    for (const std::string& id : g_cfg.off) list += (list.empty() ? "" : ",") + id;
    ini.set("addon_disabled", list);
}

bool load(const Module& mod) {
    if (g_unloaded) return false;  // Unload Kerosene: nothing new starts
    KeroseneAddonInfoV1 info{};
    info.size = sizeof(info);
    int32_t r = KEROSENE_ERROR;
    guarded(nullptr, "info", [&] { r = mod.info ? mod.info(&info) : KEROSENE_ERROR; });
    info.id[KEROSENE_MAX_ID] = 0;
    info.name[KEROSENE_MAX_LABEL] = 0;
    info.version[32] = 0;
    if (r != KEROSENE_OK || !validId(info.id)) {
        util::log("addon %s: rejected (kerosene_addon_info failed or gave no valid id)", mod.file.c_str());
        return false;
    }
    if (!strcmp(info.id, "kerosene")) {  // (API 1.3) "kerosene" in KEROSENE_ADDON_REQUIRES is Kerosene itself
        util::log("addon %s: rejected, the id kerosene is Aerosine's own", mod.file.c_str());
        return false;
    }
    if (info.abi_major != KEROSENE_ADDON_ABI_MAJOR || info.abi_minor > KEROSENE_ADDON_ABI_MINOR) {
        util::log("addon %s: rejected (built for addon API %u.%u, this Aerosine has %u.%u)", info.id, info.abi_major, info.abi_minor,
                  KEROSENE_ADDON_ABI_MAJOR, KEROSENE_ADDON_ABI_MINOR);
        return false;
    }
    // (API 1.3) A manifest that names another addon, or another version: said in the log (the addon still loads).
    if (mod.manifest) {
        if (mod.manifest->magic != KEROSENE_MANIFEST_MAGIC || mod.manifest->size < sizeof(KeroseneAddonManifestV1))
            util::log("addon %s: its kerosene_addon_manifest isn't one (wrong magic or size); ignored", info.id);
        else if (strncmp(mod.manifest->id, info.id, sizeof info.id) != 0)
            util::log("addon %s: its manifest says it is %.64s; kerosene_addon_info wins", info.id, mod.manifest->id);
    }
    for (auto& o : g_addons)
        if (notRunningButKnown(*o) && strcmp(o->info.id, info.id) == 0) {  // a faulted or failed one too: switching it on would run both
            util::log("addon %s (%s): rejected, another loaded addon already uses this id", info.id, mod.file.c_str());
            return false;
        }
    snprintf(info.name, sizeof info.name, "%s", clip(info.name, KEROSENE_MAX_LABEL).empty() ? info.id : clip(info.name, KEROSENE_MAX_LABEL).c_str());
    auto a = std::make_unique<Addon>(mod, info);
    fillApi(*a);
    readNeeds(*a);  // (API 1.3) KEROSENE_ADDON_REQUIRES
    Addon* p = a.get();
    g_addons.push_back(std::move(a));
    g_pageDirty = true;
    if (!g_cfg.enabled || !p->on) {
        p->state = State::Disabled;
        util::log("addon %s %s (%s): found, switched off", p->info.id, p->info.version, mod.file.c_str());
        return true;
    }
    // (API 1.3) It starts once what it needs runs: at once when it needs nothing (or that runs already), or at the end
    // of the module scan, where everything found starts together, dependencies first.
    want(*p, KEROSENE_INIT_FIRST_START);
    if (!g_inScan) resolve();
    return p->state != State::Rejected;
}

void scanBegin() { g_inScan = true; }
void scanEnd() {
    g_inScan = false;
    resolve();
}

// Does any running addon want events of this type? (Most spawns and teleports have no listener: nothing is queued.)
static bool wanted(uint32_t type) {
    for (const auto& a : g_addons)
        if (a->state == State::Active)
            for (const Subscription& s : a->subs)
                if (s.type == type) return true;
    return false;
}

namespace bus { void announce(uint32_t type, const void* data, size_t size); }
static void emit(uint32_t type, const void* data, size_t size) {
    bus::announce(type, data, size);  // (API 1.3) Kerosene's own events, for ViceHook plugins and Lua mods too
    if (!wanted(type)) return;
    if (g_pending.size() >= size_t(g_cfg.maxEvents)) return;  // nobody is listening fast enough: drop rather than grow
    Pending e{type, util::now(), {}};
    if (data) e.data.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + size);
    g_pending.push_back(std::move(e));
}

void entitySpawned(int kind, uint64_t model, const Entity& e) {
    KeroEntitySpawnedV1 d{};
    d.kind = uint32_t(kind);
    d.model = model;
    d.entity[0] = e.a;
    d.entity[1] = e.b;
    emit(KEROSENE_EVENT_ENTITY_SPAWNED, &d, sizeof d);
}

// The lines an addon adds to the vehicle, ped, scenario or location list (kind 0 to 3): its files, then its add_data calls.
std::vector<std::string> dataLines(int kind) {
    static const wchar_t* const files[4] = {L"vehicles.txt", L"peds.txt", L"scenarios.txt", L"locations.txt"};
    std::vector<std::string> out;
    if (kind < 0 || kind > 3) return out;
    for (const auto& a : g_addons) {
        if (a->state != State::Active) continue;
        std::wstring dir = util::dataDir() + L"addons\\";
        for (const char* c = a->info.id; *c; ++c) dir += wchar_t(*c);
        std::vector<std::string> mine = util::readLines(dir + L"\\" + files[kind]);
        for (const std::string& l : a->data[kind]) mine.push_back(l);
        int n = 0;
        for (const std::string& raw : mine) {
            std::string l = util::trim(raw);
            if (l.empty() || l[0] == '#') continue;
            if (++n > g_cfg.maxData) { util::log("addon %s: more than %d lines of %ls, the rest is ignored", a->info.id, g_cfg.maxData, files[kind]); break; }
            if (kind == 2) { out.push_back(l); continue; }
            std::vector<std::string> p = util::split(l, '|');
            if (kind == 3) {  // id | x | y | z | region | district | category | flags | name | area
                if (p.size() < 9 || util::trim(p[0]).empty()) continue;
                p[0] = std::string(a->info.id) + ":" + util::trim(p[0]);
                p[6] = std::string(a->info.name) + ": " + (util::trim(p[6]).empty() ? "Other" : util::trim(p[6]));
                std::string joined;
                for (size_t i = 0; i < p.size(); ++i) joined += (i ? "|" : "") + p[i];
                out.push_back(joined);
                continue;
            }
            std::string cat = p.size() > 1 ? util::trim(p[0]) : "Other", rest = p.size() > 1 ? p[1] : p[0];
            if (p.size() > 2) rest += "|" + p[2];  // the optional 0xKEY; a 4th column (a vehicle setup) is not taken from addons
            if (cat.empty()) cat = "Other";
            out.push_back(std::string(a->info.name) + ": " + cat + "|" + rest);
        }
    }
    return out;
}

std::vector<std::pair<std::string, std::string>> themeSources() {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& a : g_addons)
        if (a->state == State::Active) out.emplace_back(a->info.id, a->info.name);
    return out;
}

void event(uint32_t type) { emit(type, nullptr, 0); }

void teleported(Vector3 at, bool water) {
    KeroTeleportedV1 d{at.x, at.y, at.z, water ? 1u : 0u};
    emit(KEROSENE_EVENT_TELEPORTED, &d, sizeof d);
}

void playerModelChanged(uint64_t from, uint64_t to) {
    KeroModelChangedV1 d{from, to};
    emit(KEROSENE_EVENT_PLAYER_MODEL_CHANGED, &d, sizeof d);
}

// ---- (API 1.3) the game's events, and named events between addons, plugins and Lua mods -------------------------------
// The game's events (spawned, died, vehicles, wanted level, autosaves) come from Kerosene's own watch of the game: a
// few cheap checks a frame, and only while some addon subscribes to one of them. Not from ViceHook's event bus: on
// ViceHook 0.12.0 to 0.14.0 any subscription there makes ViceHook look for the mission state twice a second, which
// searches the game's script heaps (up to 1 GB, 100 to 300 ms on game build 1.0.2.1): the game stutters. So Kerosene
// subscribes to the bus only where it is safe and needed, on ViceHook 0.14.1 and later: mission_started and
// mission_ended by name while an addon wants missions (ViceHook then checks at most 5% of the time), and "*" while an
// addon has a named subscription (plugins' and Lua mods' events in). Sending onto the bus (addons' named events,
// Kerosene's kerosene.*) subscribes nothing and is always fine. An addon's event that comes back from the bus is known
// (g_echo) and not delivered twice. The bus calls Kerosene on the script thread at the start of a tick, the thread
// Kerosene's fibers run on, so its handlers only add to g_pending, which addons::tick delivers.
bool nameMatches(const std::string& pattern, const std::string& name) {
    if (pattern == "*") return true;
    if (!pattern.empty() && pattern.back() == '*') return name.compare(0, pattern.size() - 1, pattern, 0, pattern.size() - 1) == 0;
    return pattern == name;
}
bool validEventName(const char* n, bool pattern) {
    if (!n) return false;
    const size_t len = strlen(n);
    if (!len || len > 128) return false;
    for (size_t i = 0; i < len; ++i) {
        const char c = n[i];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == ':' ||
                        c == '.' || c == '-' || (pattern && c == '*' && i == len - 1);
        if (!ok) return false;
    }
    return true;
}
bool namedWanted(const std::string& name) {
    for (const auto& a : g_addons)
        if (a->state == State::Active)
            for (const Subscription& s : a->subs)
                if (s.type == KEROSENE_EVENT_NAMED && nameMatches(s.pattern, name)) return true;
    return false;
}
int g_namedQueued = 0;  // named events waiting (their own cap: a chatty addon doesn't crowd out the game's events)
int namedCap() { return std::max(256, g_cfg.maxEvents * 4); }
// Queue a named event for the addons that want it (not `except`, its sender). False: too many wait.
bool queueNamed(const std::string& name, const std::string& json, const std::string& sender, const Addon* except) {
    if (!namedWanted(name)) return true;
    if (g_namedQueued >= namedCap()) return false;
    Pending e{KEROSENE_EVENT_NAMED, util::now(), {}};
    e.except = except, e.name = name, e.json = json, e.sender = sender;
    g_pending.push_back(std::move(e));
    ++g_namedQueued;
    return true;
}

namespace bus {
using Handler = void (*)(const char* name, const char* json, void* ctx);
using SubscribeFn = int (*)(HMODULE, const char*, Handler, void*);
using UnsubscribeFn = BOOL (*)(int);
using EmitFn = BOOL (*)(const char*, const char*);
using RunningFn = int (*)();
SubscribeFn g_subscribe = nullptr;
UnsubscribeFn g_unsubscribe = nullptr;
EmitFn g_emit = nullptr;
RunningFn g_autosave = nullptr;  // ViceHook's autosaveRunning (0.9.1 and later): 1 saving, 0 not, -1 can't tell
bool g_resolved = false;
int g_idAll = 0, g_idMission[2] = {0, 0};
int g_idCall = 0;                  // (API 1.3) kerosene.call, while some addon offers a service
std::deque<std::string> g_calls;   // ... their JSON, served on the UI fiber
bool g_saidMission = false, g_saidListen = false;
struct Echo { std::string name, json; double at; };
std::deque<Echo> g_echo;  // addons' events sent onto the bus while Kerosene listens there, until they come back

struct Builtin { const char* name; uint32_t type; };
const Builtin kGame[] = {
    {"player_spawned", KEROSENE_EVENT_PLAYER_SPAWNED}, {"player_died", KEROSENE_EVENT_PLAYER_DIED},
    {"entered_vehicle", KEROSENE_EVENT_VEHICLE_ENTERED}, {"left_vehicle", KEROSENE_EVENT_VEHICLE_EXITED},
    {"wanted_changed", KEROSENE_EVENT_WANTED_CHANGED}, {"mission_started", KEROSENE_EVENT_MISSION_STARTED},
    {"mission_ended", KEROSENE_EVENT_MISSION_ENDED}, {"save_started", KEROSENE_EVENT_SAVE_STARTED},
    {"save_done", KEROSENE_EVENT_SAVE_DONE},
};
// Names an addon can't send: the game's (as ViceHook raises them), ViceMenu's and Kerosene's own.
bool reserved(const std::string& n) {
    for (const Builtin& b : kGame)
        if (n == b.name) return true;
    static const char* const kMenu[] = {"menu_opened", "menu_closed", "mod_loaded", "mods_reloading"};
    for (const char* m : kMenu)
        if (n == m) return true;
    return n.compare(0, 9, "kerosene.") == 0;
}
// ViceHook 0.14.1 and later: a subscription no longer starts the mission check (only one to the two mission names does).
bool safeToListen() { return getHookVersion() >= 0x000E01; }

// ---- Kerosene's watch of the game ----
struct Watch {
    bool have = false;
    Ped ped;
    bool dead = false;
    Entity vehicle;     // the one the player is in (none: on foot)
    bool driver = false;
    int wanted = 0;
    int saving = -1;    // -1: can't tell (yet)
} g_w;
void playerEvent(uint32_t type, const Ped& p) {
    KeroPlayerEventV1 d{};
    d.ped[0] = p.a, d.ped[1] = p.b;
    d.model = game::exists(p) ? game::modelOf(p) : 0;
    emit(type, &d, sizeof d);
}
void vehicleEvent(uint32_t type, const Entity& v, bool driver) {
    KeroVehicleEventV1 d{};
    d.vehicle[0] = v.a, d.vehicle[1] = v.b;
    d.model = game::exists(v) ? game::modelOf(v) : 0;
    d.driver = driver ? 1u : 0u;
    emit(type, &d, sizeof d);
}
void watch(uint64_t want) {
    auto wants = [&](uint32_t t) { return (want >> t) & 1u; };
    const Ped ped = game::me();
    if (!game::exists(ped)) return;  // a loading screen: nothing to tell
    const bool dead = PED::IS_PED_DEAD_OR_DYING(ped, TRUE) != FALSE;
    const Vehicle v = game::vehicle();
    const bool inVehicle = game::exists(v);
    const int wanted = PLAYER::GET_PLAYER_WANTED_LEVEL(ped);  // the ped, as ViceHook's own watch asks it
    int saving = g_autosave ? g_autosave() : -1;
    if (!g_w.have) {  // what is now is the start: nothing to tell yet
        g_w.have = true, g_w.ped = ped, g_w.dead = dead, g_w.vehicle = inVehicle ? v : Entity{};
        g_w.driver = inVehicle && game::driverSeat(), g_w.wanted = wanted, g_w.saving = saving;
        return;
    }
    if ((ped != g_w.ped || (g_w.dead && !dead)) && wants(KEROSENE_EVENT_PLAYER_SPAWNED)) playerEvent(KEROSENE_EVENT_PLAYER_SPAWNED, ped);
    if (dead && !g_w.dead && wants(KEROSENE_EVENT_PLAYER_DIED)) playerEvent(KEROSENE_EVENT_PLAYER_DIED, ped);
    const bool hadVehicle = g_w.vehicle.a || g_w.vehicle.b;
    if (hadVehicle && (!inVehicle || v != g_w.vehicle)) {  // out of it (or straight into another)
        if (wants(KEROSENE_EVENT_VEHICLE_EXITED)) vehicleEvent(KEROSENE_EVENT_VEHICLE_EXITED, g_w.vehicle, g_w.driver);
        g_w.vehicle = Entity{}, g_w.driver = false;
    }
    if (inVehicle && v != g_w.vehicle) {
        g_w.vehicle = v, g_w.driver = game::driverSeat();
        if (wants(KEROSENE_EVENT_VEHICLE_ENTERED)) vehicleEvent(KEROSENE_EVENT_VEHICLE_ENTERED, v, g_w.driver);
    }
    if (wanted != g_w.wanted && wants(KEROSENE_EVENT_WANTED_CHANGED)) {
        KeroWantedEventV1 d{wanted, g_w.wanted};
        emit(KEROSENE_EVENT_WANTED_CHANGED, &d, sizeof d);
    }
    if (saving >= 0 && g_w.saving >= 0 && saving != g_w.saving) {
        const uint32_t t = saving ? KEROSENE_EVENT_SAVE_STARTED : KEROSENE_EVENT_SAVE_DONE;
        if (wants(t)) emit(t, nullptr, 0);
    }
    g_w.ped = ped, g_w.dead = dead, g_w.wanted = wanted;
    if (saving >= 0) g_w.saving = saving;  // one that can't tell keeps the last known state
}

// ---- the bus ----
void onMission(const char* name, const char*, void*) {  // mission_started / mission_ended, subscribed by name
    if (!name) return;
    if (!strcmp(name, "mission_started")) emit(KEROSENE_EVENT_MISSION_STARTED, nullptr, 0);
    else if (!strcmp(name, "mission_ended")) emit(KEROSENE_EVENT_MISSION_ENDED, nullptr, 0);
}
void onAll(const char* name, const char* json, void*) {  // "*": plugins' and Lua mods' events for addons
    if (!name) return;
    for (const Builtin& b : kGame)
        if (!strcmp(name, b.name)) return;  // the game's: Kerosene's watch has them (missions: onMission)
    if (!strncmp(name, "kerosene.", 9)) return;  // Kerosene's own, sent on for plugins and Lua mods
    const std::string n = name, j = json && *json ? json : "null";
    for (auto it = g_echo.begin(); it != g_echo.end(); ++it)
        if (it->name == n && it->json == j) {  // an addon's, back from the bus: its addons had it already
            g_echo.erase(it);
            return;
        }
    queueNamed(n, j, "", nullptr);
}

// (API 1.3) kerosene.call: a plugin or Lua mod calls an addon's service. Kept for serveCalls, on the UI fiber.
void onCall(const char*, const char* json, void*) {
    if (json && g_calls.size() < 64) g_calls.emplace_back(json);
}

void start() {
    if (g_resolved) return;
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    if (!vh) return;
    g_resolved = true;
    g_subscribe = reinterpret_cast<SubscribeFn>(reinterpret_cast<void*>(GetProcAddress(vh, "eventSubscribe")));
    g_unsubscribe = reinterpret_cast<UnsubscribeFn>(reinterpret_cast<void*>(GetProcAddress(vh, "eventUnsubscribe")));
    g_emit = reinterpret_cast<EmitFn>(reinterpret_cast<void*>(GetProcAddress(vh, "eventEmit")));
    g_autosave = reinterpret_cast<RunningFn>(reinterpret_cast<void*>(GetProcAddress(vh, "autosaveRunning")));
    const uint32_t v = getHookVersion();
    util::log("addons: the game's events from Aerosine's own watch%s; ViceHook's event bus: %s", g_autosave ? "" : " (no autosave events: ViceHook can't tell)",
              !g_subscribe ? "not there (ViceHook 0.12.0 and later)"
              : safeToListen() ? "events out, and in (missions, plugins and Lua mods) while an addon asks"
                               : util::fmt("events out only: listening there on ViceHook %u.%u.%u makes the game stutter (fixed in 0.14.1)",
                                           v >> 16, (v >> 8) & 0xFF, v & 0xFF).c_str());
}
void unsub(int& id) {
    if (id > 0 && g_unsubscribe) g_unsubscribe(id);
    id = 0;
}
void stop() {
    unsub(g_idAll), unsub(g_idMission[0]), unsub(g_idMission[1]), unsub(g_idCall);
    g_calls.clear();
    g_echo.clear();
    g_w = Watch();
}
// Each frame on the UI fiber: what the addons subscribe to decides what Kerosene watches and listens to.
void sync() {
    uint64_t want = 0;
    bool named = false;
    for (const auto& a : g_addons)
        if (a->state == State::Active)
            for (const Subscription& s : a->subs) {
                if (s.type < 64) want |= uint64_t(1) << s.type;
                named = named || s.type == KEROSENE_EVENT_NAMED;
            }
    constexpr uint64_t kWatched = (1u << KEROSENE_EVENT_PLAYER_SPAWNED) | (1u << KEROSENE_EVENT_PLAYER_DIED) |
                                  (1u << KEROSENE_EVENT_VEHICLE_ENTERED) | (1u << KEROSENE_EVENT_VEHICLE_EXITED) |
                                  (1u << KEROSENE_EVENT_WANTED_CHANGED) | (1u << KEROSENE_EVENT_SAVE_STARTED) | (1u << KEROSENE_EVENT_SAVE_DONE);
    if (want & kWatched) watch(want);
    else g_w = Watch();  // a later subscriber starts from what is then
    if (!g_subscribe) return;
    const bool safe = safeToListen();
    const bool mission = (want >> KEROSENE_EVENT_MISSION_STARTED & 1u) || (want >> KEROSENE_EVENT_MISSION_ENDED & 1u);
    if (mission && safe && !g_idMission[0]) {
        g_idMission[0] = g_subscribe(g_module, "mission_started", onMission, nullptr);
        g_idMission[1] = g_subscribe(g_module, "mission_ended", onMission, nullptr);
        std::string who;  // the addons that asked: the log names them, as they cost a hitch every few seconds
        for (const auto& a : g_addons)
            if (a->state == State::Active)
                for (const Subscription& sub : a->subs)
                    if ((sub.type == KEROSENE_EVENT_MISSION_STARTED || sub.type == KEROSENE_EVENT_MISSION_ENDED) &&
                        who.find(a->info.id) == std::string::npos)
                        who += (who.empty() ? "" : ", ") + std::string(a->info.id);
        util::log("addons: %s asked for mission events: ViceHook looks for missions by searching the game's scripts, a short "
                  "hitch every few seconds until no addon asks (its log line \"the mission check took\" says how long)", who.c_str());
    } else if ((!mission || !safe) && g_idMission[0]) {
        unsub(g_idMission[0]), unsub(g_idMission[1]);
    }
    if (named && safe && !g_idAll) g_idAll = g_subscribe(g_module, "*", onAll, nullptr);
    else if ((!named || !safe) && g_idAll) unsub(g_idAll), g_echo.clear();
    // (API 1.3) plugins and Lua mods call services through kerosene.call: listened to while some addon offers one
    const bool serving = !g_services.empty();
    if (serving && safe && !g_idCall) g_idCall = g_subscribe(g_module, "kerosene.call", onCall, nullptr);
    else if ((!serving || !safe) && g_idCall) unsub(g_idCall), g_calls.clear();
    if (!safe && mission && !std::exchange(g_saidMission, true))
        util::log("addons: mission events need ViceHook 0.14.1 or later (on this one, asking for them makes the game stutter): none are sent");
    if (!safe && named && !std::exchange(g_saidListen, true))
        util::log("addons: plugins' and Lua mods' events reach addons with ViceHook 0.14.1 or later (listening on this one makes the game "
                  "stutter); addons' own events between them work");
}

// (API 1.3) The calls from plugins and Lua mods: {"service": "multiplayer.players", "args": {...}, "reply": "mymod.players",
// "id": 7}. The service runs as an addon's call would (caller ""), and its answer goes back on the bus under the name
// they gave: {"service", "result" (0 is KEROSENE_OK), "reply" (its JSON), "id" (theirs, as sent)}.
void serveCalls() {
    while (!g_calls.empty()) {
        const std::string text = std::move(g_calls.front());
        g_calls.pop_front();
        json::Value q;
        if (!json::parse(text, &q) || q.type != json::Value::Object) {
            util::log("addons: kerosene.call: not a JSON object ({\"service\": ..., \"args\": ..., \"reply\": ...})");
            continue;
        }
        const std::string svc = q.s("service"), to = q.s("reply");
        const json::Value* args = q.get("args");
        const json::Value* id = q.get("id");
        const std::string argText = args ? json::write(*args, false) : "null";
        if (!std::exchange(g_busCallSaid, true)) util::log("addons: a ViceHook plugin or Lua mod called %s (kerosene.call)", svc.c_str());
        std::string out;
        const int32_t r = doCall(nullptr, "", svc.c_str(), argText.c_str(), &out);
        if (to.empty() || !g_emit) continue;
        if (!validEventName(to.c_str(), false) || reserved(to)) {
            util::log("addons: kerosene.call %s: \"%s\" can't be a reply's name", svc.c_str(), clip(to.c_str(), 64).c_str());
            continue;
        }
        const std::string j = "{\"service\":" + json::write(json::Value::string(svc), false) + ",\"result\":" + std::to_string(r) +
                              ",\"reply\":" + out + ",\"id\":" + (id ? json::write(*id, false) : std::string("null")) + "}";
        g_emit(to.c_str(), j.c_str());
    }
}

// Kerosene's own events onto the bus, as kerosene.<name> with JSON, for ViceHook plugins and Lua mods.
std::string hex64(uint64_t v) { return util::fmt("\"0x%016llX\"", static_cast<unsigned long long>(v)); }
void announce(uint32_t type, const void* data, size_t size) {
    if (!g_emit) return;
    const char* name = nullptr;
    std::string j = "{}";
    switch (type) {
    case KEROSENE_EVENT_MENU_OPENED: name = "kerosene.menu_opened"; break;
    case KEROSENE_EVENT_MENU_CLOSED: name = "kerosene.menu_closed"; break;
    case KEROSENE_EVENT_EFFECTS_OFF: name = "kerosene.effects_off"; break;
    case KEROSENE_EVENT_DATA_RELOADED: name = "kerosene.data_reloaded"; break;
    case KEROSENE_EVENT_TELEPORTED:
        if (size == sizeof(KeroTeleportedV1)) {
            const auto* t = static_cast<const KeroTeleportedV1*>(data);
            name = "kerosene.teleported";
            j = util::fmt("{\"x\":%.3f,\"y\":%.3f,\"z\":%.3f,\"water\":%s}", t->x, t->y, t->z, t->water ? "true" : "false");
        }
        break;
    case KEROSENE_EVENT_PLAYER_MODEL_CHANGED:
        if (size == sizeof(KeroModelChangedV1)) {
            const auto* m = static_cast<const KeroModelChangedV1*>(data);
            name = "kerosene.model_changed";
            j = "{\"old\":" + hex64(m->old_model) + ",\"new\":" + hex64(m->new_model) + "}";
        }
        break;
    case KEROSENE_EVENT_CLEAN_MODE_CHANGED:
        if (size == sizeof(KeroCleanModeV1)) {
            name = "kerosene.clean_mode";
            j = static_cast<const KeroCleanModeV1*>(data)->on ? "{\"on\":true}" : "{\"on\":false}";
        }
        break;
    case KEROSENE_EVENT_ADDON_UPDATE_READY:
        if (size == sizeof(KeroAddonUpdateV1)) {
            const auto* u = static_cast<const KeroAddonUpdateV1*>(data);
            name = "kerosene.addon_update_ready";
            j = "{\"id\":" + json::write(json::Value::string(u->id), false) + ",\"version\":" + json::write(json::Value::string(u->version), false) + "}";
        }
        break;
    case KEROSENE_EVENT_ADDON_STARTED:  // (API 1.3)
    case KEROSENE_EVENT_ADDON_STOPPED:
        if (size == sizeof(KeroAddonEventV1)) {
            const auto* e = static_cast<const KeroAddonEventV1*>(data);
            static const char* const why[] = {"off", "faulted", "waiting", "gone"};
            name = type == KEROSENE_EVENT_ADDON_STARTED ? "kerosene.addon_started" : "kerosene.addon_stopped";
            j = "{\"id\":" + json::write(json::Value::string(e->id), false) + ",\"name\":" + json::write(json::Value::string(e->name), false) +
                ",\"version\":" + json::write(json::Value::string(e->version), false) +
                (type == KEROSENE_EVENT_ADDON_STOPPED ? std::string(",\"reason\":\"") + why[std::min(e->reason, 3u)] + "\"" : std::string()) + "}";
        }
        break;
    case KEROSENE_EVENT_SERVICE_ADDED:
    case KEROSENE_EVENT_SERVICE_REMOVED:
        if (size == sizeof(KeroServiceEventV1)) {
            const auto* e = static_cast<const KeroServiceEventV1*>(data);
            name = type == KEROSENE_EVENT_SERVICE_ADDED ? "kerosene.service_added" : "kerosene.service_removed";
            j = "{\"name\":" + json::write(json::Value::string(e->name), false) + ",\"provider\":" + json::write(json::Value::string(e->provider), false) +
                ",\"kind\":\"" + (e->kind == KEROSENE_SERVICE_INTERFACE ? "interface" : "function") + "\"}";
        }
        break;
    default: break;
    }
    if (name) g_emit(name, j.c_str());
}

// An addon's named event: to the other addons now, onto the bus for plugins and Lua mods.
int32_t send(Addon& a, const char* name, const char* json) {
    if (!validEventName(name, false)) {
        util::log("addon %s: emit_event: \"%s\" isn't an event name (1 to 128 of A-Z a-z 0-9 _ : . -)", a.info.id, clip(name ? name : "", 64).c_str());
        return KEROSENE_BAD_ARG;
    }
    const std::string n = name;
    if (reserved(n)) {
        util::log("addon %s: emit_event: %s is the game's, ViceMenu's or Aerosine's own event", a.info.id, name);
        return KEROSENE_BAD_ARG;
    }
    std::string j = json && *json ? json : "null";
    if (j.size() > 32768) {
        util::log("addon %s: emit_event %s: more than 32 KiB of JSON", a.info.id, name);
        return KEROSENE_BAD_ARG;
    }
    json::Value check;
    std::string why;
    if (!json::parse(j, &check, &why)) {
        util::log("addon %s: emit_event %s: not JSON (%s)", a.info.id, name, why.c_str());
        return KEROSENE_BAD_ARG;
    }
    if (!queueNamed(n, j, a.info.id, &a)) return KEROSENE_QUEUE_FULL;
    if (g_emit && g_emit(n.c_str(), j.c_str()) && g_idAll > 0) {
        const double now = util::now();
        while (!g_echo.empty() && (now - g_echo.front().at > 5.0 || g_echo.size() > 4096)) g_echo.pop_front();  // never came back
        g_echo.push_back({n, j, now});
    }
    return KEROSENE_OK;
}
}  // namespace bus

// (API 1.3) An addon's named events, and its subscriptions to them.
int32_t KEROSENE_CALL api_emit_event(void* ctx, const char* name, const char* json) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    return bus::send(*a, name, json);
}
int32_t KEROSENE_CALL api_subscribe_named(void* ctx, const char* name, KeroEventFn fn, void* user) {
    Addon* a = byContext(ctx);
    if (!a || !fn) return 0;
    if (!validEventName(name, true)) {
        util::log("addon %s: subscribe_named: \"%s\" isn't a name, \"prefix*\" or \"*\"", a->info.id, clip(name ? name : "", 64).c_str());
        return 0;
    }
    if (a->subs.size() >= size_t(g_cfg.maxSubs)) {
        limitReached(*a, "event subscriptions");
        return 0;
    }
    a->subs.push_back({++a->nextSub, uint32_t(KEROSENE_EVENT_NAMED), fn, user, name});
    return a->nextSub;
}


namespace {
// Delivered in the order of the Addons page, each addon only what it subscribed to.
void deliver() {
    if (g_pending.empty()) return;
    std::vector<Pending> events;
    events.swap(g_pending);
    g_namedQueued = 0;
    const std::vector<Addon*> order = listed();  // once per frame, not once per event
    for (const Pending& p : events) {
        // (API 1.3) an addon or service that came last frame is told only if it is still there (it may have gone at once)
        if (p.type == KEROSENE_EVENT_ADDON_STARTED && p.data.size() == sizeof(KeroAddonEventV1) &&
            !runningAddon(reinterpret_cast<const KeroAddonEventV1*>(p.data.data())->id))
            continue;
        if (p.type == KEROSENE_EVENT_SERVICE_ADDED && p.data.size() == sizeof(KeroServiceEventV1)) {
            const auto* d = reinterpret_cast<const KeroServiceEventV1*>(p.data.data());
            const auto it = g_services.find(std::string_view(d->name));
            if (it == g_services.end() || strcmp(it->second.owner->info.id, d->provider) != 0 || it->second.owner->state != State::Active) continue;
        }
        KeroEventV1 ev{sizeof(KeroEventV1), p.type, p.time, p.data.empty() ? nullptr : p.data.data(), uint32_t(p.data.size())};
        KeroNamedEventV1 named{p.name.c_str(), p.json.c_str(), uint32_t(p.json.size()), p.sender.c_str()};
        if (p.type == KEROSENE_EVENT_NAMED) ev.data = &named, ev.data_size = sizeof named;
        for (Addon* a : order) {
            if (a->state != State::Active || a == p.except) continue;
            const std::vector<Subscription> subs = a->subs;  // an addon may unsubscribe from inside its callback
            for (const Subscription& s : subs)
                if (s.type == p.type && a->state == State::Active && (p.type != KEROSENE_EVENT_NAMED || nameMatches(s.pattern, p.name)))
                    guarded(a, "event", [&] { s.fn(s.user, &ev); });
        }
    }
}
}  // namespace

#ifdef _WIN32
// Is the addon's DLL still loaded? (Checked once a second, so a call into freed memory is rare.)
static bool moduleLoaded(const Addon& a) {
    HMODULE h = nullptr;
    return GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<LPCWSTR>(reinterpret_cast<uintptr_t>(a.mod.init)), &h) &&
           reinterpret_cast<uint64_t>(h) == a.mod.base;
}
#endif

void tick(double now, float dt) {
#ifdef _WIN32
    static double nextLoadedCheck = 0;
    if (now >= nextLoadedCheck) {
        nextLoadedCheck = now + 1.0;
        for (auto& a : g_addons)
            if (notRunningButKnown(*a) && !moduleLoaded(*a)) {
                retire(*a, State::Gone);
                util::log("addon %s: its module was unloaded", a->info.id);
            }
    }
#else
    (void)now;
#endif
    if (g_resolveDirty) resolve();  // (API 1.3) an addon stopped: one that couldn't run beside it, say, may start now
    bus::start();  // (API 1.3) ViceHook's event bus, once
    bus::sync();   // (API 1.3) the game's events, and the bus as far as addons ask
    bus::serveCalls();  // (API 1.3) services called by plugins and Lua mods (kerosene.call)
    const bool open = ui::isOpen();
    if (open != g_menuWasOpen) {
        g_menuWasOpen = open;
        emit(open ? KEROSENE_EVENT_MENU_OPENED : KEROSENE_EVENT_MENU_CLOSED, nullptr, 0);
    }
    if (ui::settings.cleanMode != g_cleanWas) {
        g_cleanWas = ui::settings.cleanMode;
        KeroCleanModeV1 d{g_cleanWas ? 1u : 0u};
        emit(KEROSENE_EVENT_CLEAN_MODE_CHANGED, &d, sizeof d);
    }
    deliver();
    for (size_t i = 0; i < g_addons.size(); ++i) {
        Addon& a = *g_addons[i];
        if (a.state == State::Active && !a.restore.empty()) {  // saved values go back to the addon, outside its init
            std::vector<KeroItem> todo;
            todo.swap(a.restore);
            for (KeroItem h : todo) {
                AItem* it = itemOf(a, h);
                if (!it) continue;
                guarded(&a, "restore", [&] {
                    if (it->kind == Kind::Toggle && it->onToggle) it->onToggle(it->user, it->b ? 1 : 0);
                    else if ((it->kind == Kind::Int || it->kind == Kind::List) && it->onInt) it->onInt(it->user, it->i);
                    else if (it->kind == Kind::Float && it->onFloat) it->onFloat(it->user, it->f);
                    else if (it->kind == Kind::Text && it->onString) it->onString(it->user, it->text.c_str());
                });
            }
        }
        if (a.valuesDirty && now - a.valuesAt >= 2.0) flushValues(a);
        if (a.state == State::Active && a.tick) guarded(&a, "tick", [&] { a.tick(a.tickUser, double(dt)); });
        // Menus changed this frame are rebuilt here, never from inside the item that changed them.
        for (int mi : a.dirty)
            if (mi < int(a.menus.size()) && ui::currentMenu() == a.menus[mi].ui) ui::refresh();
        a.dirty.clear();
    }
    if (g_pageDirty && (ui::currentMenu() == g_pageId || ui::currentMenu() == g_settingsId)) ui::refresh();
    g_pageDirty = false;
    if (g_dataDirty) {
        g_dataDirty = false;
        models::load();
        locations::load();
        ui::reloadThemes();
        npc::reloadScenarios();
        ui::refresh();
    }
    // Cleared items go now: the menu that showed them has been rebuilt, and a page further back is rebuilt when it is entered again.
    for (auto& a : g_addons)
        for (AMenu& m : a->menus) m.graveyard.clear();
}

void reap(const std::vector<uint64_t>& present) {
    for (auto& a : g_addons) {
        if (!notRunningButKnown(*a)) continue;
        if (std::find(present.begin(), present.end(), a->mod.base) != present.end()) continue;
        retire(*a, State::Gone);
        util::log("addon %s: its module is gone", a->info.id);
    }
}

// ---- the Workshop (0.13.5) -------------------------------------------------------------------------------------------
std::vector<Loaded> loaded() {
    std::vector<Loaded> out;
    for (auto& a : g_addons)
        if (notRunningButKnown(*a)) out.push_back(Loaded{a->info.id, a->info.name, a->info.version, a->mod.file, a->state == State::Active});
    return out;
}
void switchOff(const std::string& id, const std::string& why) {
    for (size_t i = 0; i < g_addons.size(); ++i) {
        Addon& a = *g_addons[i];
        if (!notRunningButKnown(a) || id != a.info.id) continue;
        setOn(a, false);
        a.lastError = why;
        g_pageDirty = true;
    }
}
void forgetSwitch(const std::string& id) {
    const auto it = std::find(g_cfg.off.begin(), g_cfg.off.end(), id);
    if (it == g_cfg.off.end()) return;
    g_cfg.off.erase(it);
    settingsm::save();
}
void stopForRemoval(const std::string& id) {
    for (size_t i = 0; i < g_addons.size(); ++i) {
        Addon& a = *g_addons[i];
        if (id != a.info.id || a.state != State::Active) continue;
        deactivate(a);
        a.lastError = "removed by the Workshop";
    }
}
void updateReady(const std::string& id, const std::string& version) {
    KeroAddonUpdateV1 d{};
    snprintf(d.id, sizeof d.id, "%s", id.c_str());
    snprintf(d.version, sizeof d.version, "%s", version.c_str());
    emit(KEROSENE_EVENT_ADDON_UPDATE_READY, &d, sizeof d);
}

void shutdown() {
    bus::stop();  // (API 1.3) off ViceHook's event bus
    g_shutting = true;  // (API 1.3) nobody is told, nothing waits or starts
    std::vector<Addon*> run;
    for (auto& a : g_addons)
        if (a->state == State::Active) run.push_back(a.get());
    // (API 1.3) the latest started first: an addon stops before what it needs does
    std::sort(run.begin(), run.end(), [](const Addon* x, const Addon* y) { return x->startSeq > y->startSeq; });
    for (Addon* a : run) {
        if (a->state != State::Active) continue;
        if (a->mod.shutdown) guarded(a, "shutdown", [&] { a->mod.shutdown(); });
        retire(*a, State::Gone);
    }
}

#ifdef _WIN32
void found(HMODULE m, const std::wstring& path) {
    auto init = reinterpret_cast<KeroseneAddonInitFn>(GetProcAddress(m, "kerosene_addon_init"));
    if (!init) return;
    const size_t s = path.find_last_of(L"\\/");
    Module mod;
    mod.file = util::toUtf8(s == std::wstring::npos ? path : path.substr(s + 1));
    mod.info = reinterpret_cast<KeroseneAddonInfoFn>(GetProcAddress(m, "kerosene_addon_info"));
    mod.init = init;
    mod.shutdown = reinterpret_cast<KeroseneAddonShutdownFn>(GetProcAddress(m, "kerosene_addon_shutdown"));
    mod.manifest = reinterpret_cast<const KeroseneAddonManifestV1*>(reinterpret_cast<void*>(GetProcAddress(m, "kerosene_addon_manifest")));
    mod.reqs = reinterpret_cast<const char (*)[KEROSENE_MAX_REQUIRE]>(reinterpret_cast<void*>(GetProcAddress(m, "kerosene_addon_requires")));
    mod.base = reinterpret_cast<uint64_t>(m);
    if (!mod.info) {
        util::log("addon %s: exports kerosene_addon_init but not kerosene_addon_info, so it is ignored", mod.file.c_str());
        return;
    }
    load(mod);
}
#endif
}  // namespace addons
