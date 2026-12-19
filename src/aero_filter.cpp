// Aerosine - Content Filter (2026-12-19): what happens to intimate cutscenes. Ported from the Aseoriy Content Filter
// (crates/aseoriy-mods/src/scenes.rs, settings.rs, menu.rs); its outfit covers are aero_filter_kits.cpp, on this page.
//
// Which scenes
//   Aerosine\flagged_scenes.txt (shipped in data\) lists the flagged scene names, `category<TAB>name` a line: intimacy and
//   nudity (always flagged while the filter is on), strip_club (Strip Club Scenes), ambient (Scenes in Passing: never
//   blacked out) and suggestive (Suggestive Scenes, off by default). A name stands for its 32-bit hash (joaat, lower case)
//   and for the forms scripts give scenes in a folder (a@b@c: a@b@c@c, a@b@c@b_c, a@b@c@c_p1.._p3); a cutscene's clip
//   dictionary (cin@x_p1_t03) also stands for the cutscene (x). Without the file, scenes aren't filtered (ViceHook.log
//   says so) and the rest of the page (the covers) still works.
//   Every scene a game script makes (CREATE_ANIM_SCENE, seen through aero_scenes.cpp) is matched by its name hash, and by
//   the hash of its name when the script passed it as text. A match is tagged with its category, and aero_scenes looks
//   at it every frame: the frame IsRunning says it runs, it "plays" (a script started it), and the filter acts.
//
// What each mode does with a flagged scene that plays
//   Play         nothing.
//   Skip Button  the Skip Flagged Scene hotkey (F6, else F4, F12 or End when the emulator or Aerosine has it; Settings >
//                Hotkeys > Addon Hotkeys) asks the game
//                to skip it (AnimScene.TriggerSkip).
//   Auto Skip    the skip is asked for as it starts, and again twice a second for 5 s (a scene may not take it at once).
//   Speed Up     it plays at its scripts' own rate times Speed-Up Rate (a scene its script holds stays held).
//   Remove       as Auto Skip, and the screen is black (with a line saying why) from the frame it starts until it has
//                stopped running for a second (90 s at most). Scenes in passing are only skipped, never blacked out.
//   A scene that still runs 1 s after a skip (the scene doesn't allow one) plays at x16 instead, so it still ends by
//   itself (not a scene in passing: the world would look sped up). One still running 6 s after the skip at x16 is a
//   loop: it's ended with Abort(0,0,0); a script that plays the same scene again within 3 s of that is left at its own
//   rate for 2 minutes (no rounds of x16 and Abort). A scene that ended at x16 without finishing or being skipped (it
//   exited early) isn't sped up when its script starts it again; the skip key ends such a scene with Abort.
//
// The black cover is a full-screen HUD widget ("Content Filter Cover", Settings > HUD Widgets), drawn under the menu so the
// menu still works over it. On a frame the widget isn't on the screen (just put up, HUD widgets switched off, its Show
// off, clean recording mode) the cover is drawn straight to the overlay instead, over everything.
//
// Not ported from the Rust filter: scene-natives.txt (native calls and pad presses tried without a build: Aerosine finds
// the scene methods itself), the trainer's scene commands, and its test switches (ASEORIY_*).
// UI fiber only.
#include "kerosene.h"
#include "aero_filter.h"
#include "aero_scenes.h"

#include <cmath>
#include <unordered_map>

namespace aerofilter {
namespace {

// ---- settings ---------------------------------------------------------------------------------------------------------

enum Mode { kPlay, kSkipButton, kAutoSkip, kSpeedUp, kRemove, kModeCount };
const char* const kModeKeys[kModeCount] = {"play", "skip_button", "auto_skip", "speed_up", "remove"};
const char* const kModeNames[kModeCount] = {"Play", "Skip Button", "Auto Skip", "Speed Up", "Remove"};
constexpr float kSpeeds[] = {2.f, 4.f, 8.f, 16.f};
const char* const kSpeedNames[] = {"2x", "4x", "8x", "16x"};
constexpr int kSpeedCount = int(sizeof(kSpeeds) / sizeof(kSpeeds[0]));

// The defaults are the Rust filter's (settings.rs).
bool g_enabled = true;
int g_mode = kSkipButton;
int g_speed = 1;  // 4x
bool g_stripClub = true;
bool g_passing = true;
bool g_suggestive = false;

util::Ini g_ini;
int g_page = -1;
std::vector<std::function<void(ui::Menu&)>> g_hooks;

std::wstring iniPath() { return util::dataDir() + L"content-filter.ini"; }

void loadSettings() {
    g_ini.load(iniPath());
    g_enabled = g_ini.geti("enabled", 1) != 0;
    g_stripClub = g_ini.geti("scenes_strip_club", 1) != 0;
    g_passing = g_ini.geti("scenes_passing", 1) != 0;
    g_suggestive = g_ini.geti("scenes_suggestive", 0) != 0;
    const std::string mode = util::lower(util::trim(g_ini.get("scene_mode", kModeKeys[kSkipButton])));
    for (int i = 0; i < kModeCount; ++i)
        if (mode == kModeKeys[i]) g_mode = i;
    const float speed = g_ini.getf("scene_speed", 4.f);
    for (int i = 0; i < kSpeedCount; ++i)
        if (std::fabs(kSpeeds[i] - speed) < 0.01f) g_speed = i;
}

void saveSettings() {
    g_ini.seti("enabled", g_enabled ? 1 : 0);
    g_ini.set("scene_mode", kModeKeys[g_mode >= 0 && g_mode < kModeCount ? g_mode : kSkipButton]);
    g_ini.set("scene_speed", util::fmt("%g", double(kSpeeds[g_speed >= 0 && g_speed < kSpeedCount ? g_speed : 1])));
    g_ini.seti("scenes_strip_club", g_stripClub ? 1 : 0);
    g_ini.seti("scenes_passing", g_passing ? 1 : 0);
    g_ini.seti("scenes_suggestive", g_suggestive ? 1 : 0);
    g_ini.saveSoon(iniPath(), "# Aerosine content filter (World > Content Filter writes this).\n");
}

Mode mode() { return g_mode >= 0 && g_mode < kModeCount ? Mode(g_mode) : kSkipButton; }
float speedUp() { return kSpeeds[g_speed >= 0 && g_speed < kSpeedCount ? g_speed : 1]; }

// ---- the flagged names ------------------------------------------------------------------------------------------------

enum Kind { kNone, kCore, kStripClub, kPassing, kSuggestive };  // a scene's tag in aero_scenes
const char* const kKindNames[] = {"-", "intimacy", "strip club", "in passing", "suggestive"};

std::unordered_map<uint32_t, int> g_flagged;  // name hash -> Kind
int g_names = 0;                              // names listed (before their forms)
bool g_listOk = false;
std::string g_listWhy;

uint32_t joaatLower(const std::string& s) { return util::joaat(s.c_str()); }  // util::joaat lowers A-Z

// The names a listed name stands for (scenes.rs: variants).
std::vector<std::string> variants(const std::string& name) {
    std::vector<std::string> v{name};
    if (name.compare(0, 4, "cin@") == 0) {
        // the cutscene's name ends before its _p<n> part or _t<n> take
        const std::string rest = name.substr(4);
        for (size_t i = 0; i + 2 < rest.size(); ++i) {
            if (rest[i] != '_') continue;
            const char c = rest[i + 1], d = rest[i + 2];
            if ((c == 'p' || c == 't' || c == 'P' || c == 'T') && d >= '0' && d <= '9') {
                v.push_back(rest.substr(0, i));
                break;
            }
        }
    } else if (name.find('@') != std::string::npos) {
        const std::vector<std::string> parts = util::split(name, '@');
        const std::string& last = parts.back();
        v.push_back(name + "@" + last);
        if (parts.size() > 2) v.push_back(name + "@" + parts[parts.size() - 2] + "_" + last);
        for (int k = 1; k <= 3; ++k) v.push_back(name + "@" + last + "_p" + std::to_string(k));
    }
    return v;
}

void loadList() {
    g_flagged.clear();
    g_names = 0;
    const std::wstring path = util::dataDir() + L"flagged_scenes.txt";
    if (!util::fileExists(path)) {
        g_listOk = false;
        g_listWhy = "flagged_scenes.txt isn't in the Aerosine folder";
        util::log("content filter: %s: cutscenes aren't filtered (reinstall Aerosine's data folder)", g_listWhy.c_str());
        return;
    }
    for (const std::string& raw : util::readLines(path)) {
        const std::string line = util::trim(raw);
        if (line.empty() || line[0] == '#') continue;
        // `category<TAB>name`, or a bare name
        std::string category, name = line;
        const size_t gap = line.find_first_of(" \t");
        if (gap != std::string::npos) {
            category = line.substr(0, gap);
            name = util::trim(line.substr(gap + 1));
        }
        if (name.empty()) continue;
        const int kind = category == "strip_club" ? kStripClub
                         : category == "ambient"  ? kPassing
                         : category == "suggestive" ? kSuggestive
                                                    : kCore;
        ++g_names;
        for (const std::string& v : variants(name)) g_flagged.emplace(joaatLower(v), kind);  // the first listing wins
    }
    g_listOk = g_names > 0;
    g_listWhy = g_listOk ? "" : "flagged_scenes.txt lists no scenes";
    util::log("content filter: %d flagged scene names (%d hashes with their forms)%s", g_names, int(g_flagged.size()),
              g_listOk ? "" : ": cutscenes aren't filtered");
}

int classify(uint32_t hash, const std::string& name) {
    auto it = g_flagged.find(hash);
    if (it == g_flagged.end() && !name.empty()) it = g_flagged.find(joaatLower(name));
    return it == g_flagged.end() ? kNone : it->second;
}

bool wanted(int kind) {
    switch (kind) {
        case kCore: return true;
        case kStripClub: return g_stripClub;
        case kPassing: return g_passing;
        case kSuggestive: return g_suggestive;
        default: return false;
    }
}

// ---- the skip key (Skip Flagged Scene, an addon-style hotkey: Settings > Hotkeys > Addon Hotkeys) -----------------------------------------------------------------------------------------------------

char g_owner;  // what Aerosine's own hotkey and HUD widget are registered under (input.cpp, hud.cpp)
uint32_t g_hotkey = 0;
bool g_keyHit = false;

// ---- what the filter did to each flagged scene ------------------------------------------------------------------------

constexpr float kSkipSpeed = 16.f;     // a scene that won't skip plays this fast instead
constexpr double kAskFor = 5.0;        // Auto Skip / Remove: the skip is asked for this long after the start...
constexpr double kAskEvery = 0.5;      // ... this often
constexpr double kBoostAfter = 1.0;    // still running this long after the skip: x16
constexpr double kLoopAfter = 6.0;     // still running this long after the skip at x16: a loop, ended
constexpr double kRepeatWindow = 3.0;  // a scene its script plays again this soon after the filter's Abort...
constexpr double kRepeatFor = 120.0;   // ... is left at its own rate this long
constexpr double kCoverMax = 90.0;     // the black cover stays up at most this long

struct State {
    int handled = 0;          // starts acted on
    double startedAt = 0;
    double skipAt = -1;       // when the filter first asked to skip it, this start
    double lastAsk = 0;
    double lastCheck = 0;
    float boost = 0.f;        // a speed kept on it outside Speed Up: 0 none, x16 (won't skip), 1 its own rate
    float speedSet = 0.f;     // the speed the filter last put on it (aeroscenes::setSpeed)
    bool wasRunning = false;
    bool early = false;       // ended at x16 without finishing or skipping: not sped up when started again
};
std::unordered_map<uint64_t, State> g_states;  // by aeroscenes' scene id

struct Aborted { uint32_t hash; double at, repeatsUntil; };
std::vector<Aborted> g_aborted;

void aborted(uint32_t hash, double now) {
    for (auto it = g_aborted.begin(); it != g_aborted.end();)
        it = it->hash == hash && it->repeatsUntil <= now ? g_aborted.erase(it) : it + 1;
    for (const Aborted& a : g_aborted)
        if (a.hash == hash) return;
    g_aborted.push_back(Aborted{hash, now, 0});
    if (g_aborted.size() > 64) g_aborted.erase(g_aborted.begin());
}

// Whether a scene of name hash `hash`, starting now, is one its script plays again after the filter's Abort: 1 the first
// time that's seen, 0 again while it's left alone, -1 not.
int repeats(uint32_t hash, double now) {
    if (!hash) return -1;
    for (Aborted& a : g_aborted) {
        if (a.hash != hash) continue;
        if (a.repeatsUntil > now) return 0;
        if (a.repeatsUntil == 0 && now - a.at <= kRepeatWindow) {
            a.repeatsUntil = now + kRepeatFor;
            return 1;
        }
        return -1;
    }
    return -1;
}

void sceneLine(const char* what, const aeroscenes::Tagged& t) {
    aeroscenes::log(util::fmt("content filter: %s: %s (%s)", what, t.name.c_str(), kKindNames[t.tag >= 0 && t.tag <= 4 ? t.tag : 0]));
}

void setSpeed(uint64_t id, State& st, float speed) {
    if (speed == st.speedSet) return;
    aeroscenes::setSpeed(id, speed);
    st.speedSet = speed;
}

void releaseAll() {
    for (auto& kv : g_states) setSpeed(kv.first, kv.second, 0.f);
}

// ---- the black cover --------------------------------------------------------------------------------------------------

uint32_t g_hud = 0;
uint64_t g_coverId = 0;      // the scene it's up for (0: down)
double g_coverSince = 0, g_coverCheck = 0;
int g_coverMisses = 0;

const char* kCoverText = "A cutscene is removed by the content filter";

void cover(uint64_t id, const std::string& name, double now) {
    const bool was = g_coverId != 0;
    g_coverId = id;
    g_coverSince = now;
    g_coverMisses = 0;
    if (g_hud) {
        hud::setVisible(&g_owner, g_hud, true);
        hud::redraw(&g_owner, g_hud);
    }
    if (!was) util::log("content filter: the screen is black for %s", name.c_str());
}

void uncover(const char* why) {
    if (!g_coverId) return;
    g_coverId = 0;
    if (g_hud) hud::setVisible(&g_owner, g_hud, false);
    util::log("content filter: the screen is back (%s)", why);
    aeroscenes::log(util::fmt("content filter: cover taken away (%s)", why));
}

bool drawCoverWidget(const KeroHudFrameV1& fr) {
    if (!g_coverId) return true;
    hud::rect(0.f, 0.f, fr.width, fr.height, 0x000000FFu);
    hud::textSimple(fr.width * 0.5f, fr.height * 0.5f, i18n::tr(kCoverText).c_str(), 26.f, 0xFFFFFFB0u,
                    KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
    return true;
}

// Straight to the overlay, over everything (the menu too), when the widget isn't on the screen this frame.
void drawCoverDirect() {
    if (!g_coverId) return;
    if (g_hud) {
        KeroHudInfoV1 in{};
        in.size = sizeof(in);
        if (hud::info(&g_owner, g_hud, &in) && in.on_screen) return;
    }
    ui::rect(0.f, 0.f, 1.f, 1.f, 0x000000FFu);
    ui::text(i18n::tr(kCoverText), 0.5f, 0.5f, ui::PY(26.f), 0xFFFFFFB0u, 1);
}

// ---- the tick ---------------------------------------------------------------------------------------------------------

bool g_lastOn = true;
int g_lastMode = -1;
bool g_saidNotReady = false;

void modeChanged() {
    const bool on = g_enabled;
    const int m = g_mode;
    if (g_lastMode < 0 || (on == g_lastOn && m == g_lastMode)) {
        g_lastOn = on;
        g_lastMode = m;
        return;
    }
    g_lastOn = on;
    g_lastMode = m;
    // A scene at x16 isn't sped up again in the new mode (it was tried): its own rate, and the new mode starts from there.
    for (auto& kv : g_states)
        if (kv.second.boost == kSkipSpeed) kv.second.boost = 1.f;
    util::log("content filter: %s, intimate cutscenes: %s", on ? "on" : "off", kModeNames[mode()]);
    aeroscenes::log(util::fmt("content filter: %s, mode %s", on ? "on" : "off", kModeKeys[mode()]));
}

void act(const aeroscenes::Tagged& t, State& st, Mode m, bool key, double now, uint64_t* coverFor, std::string* coverName) {
    const bool ambient = t.tag == kPassing;
    if (!wanted(t.tag)) {
        setSpeed(t.id, st, 0.f);
        st.wasRunning = t.running;
        return;
    }
    bool starts = false;
    if (t.running && t.starts > st.handled) {  // it started (or its script started it again)
        st.handled = t.starts;
        st.startedAt = now;
        st.skipAt = -1;
        st.lastAsk = now;
        st.lastCheck = now;
        st.boost = 0.f;
        starts = true;
        sceneLine(t.starts > 1 ? "plays again" : "plays", t);
        if (st.early) {
            st.boost = 1.f;
            sceneLine("x16 ended it early before: its own rate this time", t);
        }
        const int rep = repeats(t.hash, now);
        if (rep >= 0) {
            st.boost = 1.f;
            sceneLine(rep ? "its script played it again right after the filter's Abort: left at its own rate"
                          : "its script plays it again after an Abort: left at its own rate",
                      t);
        }
        if (m == kRemove && !ambient) {
            *coverFor = t.id;
            *coverName = t.name;
        }
    }
    if (!t.running) {
        if (st.wasRunning) {
            // ended at x16 without finishing or taking the skip: it exited early, and its script may start it again
            if (st.boost == kSkipSpeed && aeroscenes::ask(t.id, "IsFinished") == 0 && aeroscenes::ask(t.id, "WasSkipped") == 0) {
                st.early = true;
                sceneLine("stopped: ended early at x16, not sped up if started again", t);
            } else {
                sceneLine("stopped", t);
            }
            setSpeed(t.id, st, 0.f);
        }
        st.wasRunning = false;
        return;
    }
    st.wasRunning = true;

    bool skip = false;
    if (m == kAutoSkip || m == kRemove) skip = now - st.startedAt < kAskFor && (starts || now - st.lastAsk >= kAskEvery);
    else if (m == kSkipButton) skip = key;
    if (skip) {
        st.lastAsk = now;
        if (st.skipAt < 0) st.skipAt = now;
        const int can = aeroscenes::ask(t.id, "CanSkip");
        const bool asked = aeroscenes::triggerSkip(t.id);
        aeroscenes::log(util::fmt("content filter: %s: TriggerSkip on %s %s (CanSkip said %d)", m == kSkipButton ? "skip key" : "skip",
                                  t.name.c_str(), asked ? "asked" : "not available", can));
        if (starts || key) util::log("content filter: skipping %s", t.name.c_str());
        // A scene left at its own rate (x16 ended it early before, or its script plays it again after an Abort) isn't
        // sped up, so the key ends it at once.
        if (m == kSkipButton && st.boost == 1.f && aeroscenes::hasMethod("Abort") && aeroscenes::abort(t.id))
            sceneLine("left at its own rate: the skip key ended it with Abort(0,0,0)", t);
    }

    setSpeed(t.id, st, m == kSpeedUp ? speedUp() : st.boost);

    // Twice a second once it has run half a second: still running long after the skip?
    if (now - st.startedAt < 0.5 || now - st.lastCheck < 0.5) return;
    st.lastCheck = now;
    const double sinceSkip = st.skipAt < 0 ? -1 : now - st.skipAt;
    if (st.boost == kSkipSpeed && sinceSkip >= kLoopAfter) {
        // a loop: ended with its own Abort, else its own rate back; not sped up again
        st.boost = 1.f;
        if (aeroscenes::hasMethod("Abort") && aeroscenes::abort(t.id)) {
            aborted(t.hash, now);
            sceneLine("still runs 6 s after the skip at x16: a loop, ended with Abort(0,0,0)", t);
        } else {
            sceneLine("still runs 6 s after the skip at x16: a loop, back to its own rate", t);
        }
        setSpeed(t.id, st, 1.f);
    } else if (st.boost == 0.f && !ambient && sinceSkip >= kBoostAfter && m != kSpeedUp && aeroscenes::hasMethod("SetRate")) {
        st.boost = kSkipSpeed;
        sceneLine(util::fmt("still runs 1 s after the skip (WasSkipped %d): played at x16 instead",
                            aeroscenes::ask(t.id, "WasSkipped")).c_str(), t);
        setSpeed(t.id, st, kSkipSpeed);
    }
}

std::string statusText() {
    if (!g_listOk) return i18n::tr("No scene list");
    if (!aeroscenes::ready()) return aeroscenes::status();
    return util::fmt("%s (%d %s)", i18n::tr("Ready").c_str(), g_names, i18n::tr("scenes").c_str());
}

}  // namespace

int buildMenu() {
    loadSettings();
    loadList();
    aeroscenes::setClassifier([](uint32_t hash, const std::string& name) { return g_listOk ? classify(hash, name) : 0; });

    input::HotkeyDesc k;
    k.id = "content_filter_skip";
    k.name = "Skip Flagged Scene";
    k.desc = "Content Filter, Intimate Cutscenes set to Skip Button: skips the flagged cutscene playing now.";
    // F6 as in the Rust filter, unless this emulator or one of Aerosine's own hotkeys has it (Vodka keeps F5-F10, darner's
    // menu key is F6, larp and MiniXS use F6): then the first free one of F4, F12, End. input.cpp still checks Key
    // Bindings and addons' keys; a key it turns down leaves the hotkey with none (Settings > Hotkeys > Addon Hotkeys).
    for (int vk : {VK_F6, VK_F4, VK_F12, VK_END}) {
        std::string who;
        if (!ui::reservedKey(vk, &who) && !ui::hotkeyUsesKey(vk)) {
            k.key = vk;
            break;
        }
    }
    g_hotkey = input::hotkeyAdd(&g_owner, "aerosine", "Aerosine", k, [](uint32_t, uint32_t ev) {
        if (ev == KEROSENE_HOTKEY_DOWN) g_keyHit = true;
    });

    hud::Desc d;
    d.id = "content_filter_cover";
    d.name = "Content Filter Cover";
    d.desc = "The black screen the content filter puts over a removed cutscene. Off here, it's drawn over the menu too.";
    d.w = 1920.f;
    d.h = 1080.f;
    d.flags = KEROSENE_HUD_FULLSCREEN | KEROSENE_HUD_ON_DEMAND;
    g_hud = hud::create(&g_owner, "aerosine", "Aerosine", d, drawCoverWidget);
    if (g_hud) hud::setVisible(&g_owner, g_hud, false);

    const std::vector<std::string> modes(std::begin(kModeNames), std::end(kModeNames));
    const std::vector<std::string> speeds(std::begin(kSpeedNames), std::end(kSpeedNames));
    g_page = ui::create("Content Filter", "content_filter");
    ui::Menu& m = ui::get(g_page);
    m.remember = false;  // saved by this file (content-filter.ini), from the first frame
    m.toggle("Content Filter", &g_enabled, "On: the settings below apply. Off: the game as it ships.", [] {
        saveSettings();
        if (!g_enabled) {
            uncover("the filter is off");
            releaseAll();
        }
    });
    for (auto& hook : g_hooks) hook(m);
    m.list("Intimate Cutscenes", &g_mode, modes,
           "The bed, shower and other intimate scenes. Play: as the game has them. Skip Button: the Skip Flagged Scene "
           "hotkey skips the scene. Auto Skip: skipped as it starts. Speed Up: plays faster. Remove: never shown (black "
           "until the story goes on).",
           [] {
               saveSettings();
               if (mode() != kRemove) uncover("the filter doesn't remove cutscenes now");
           })
        .list("Speed-Up Rate", &g_speed, speeds, "How much faster a scene plays with Speed Up.", [] { saveSettings(); })
        .toggle("Strip Club Scenes", &g_stripClub,
                "Private and VIP dances and tipping on stage count as intimate cutscenes (the setting above). Off: they "
                "play.",
                [] { saveSettings(); })
        .toggle("Scenes in Passing", &g_passing,
                "Stage shows and other scenes you walk past are ended or sped up as above. The screen is never blacked out "
                "for them.",
                [] { saveSettings(); })
        .toggle("Suggestive Scenes", &g_suggestive,
                "Dancing, twerking and the sex robot event count as intimate cutscenes too. Off by default.",
                [] { saveSettings(); })
        .info("Skip Key",
              "The key that skips a flagged scene with Skip Button. Change it in Settings > Hotkeys > Addon Hotkeys.",
              [] { return g_hotkey ? input::valueText(g_hotkey) : i18n::tr("None"); })
        .info("Status",
              "Whether the filter can act: the list of flagged scenes (Aerosine\\flagged_scenes.txt) and the game's scene "
              "code (World > Scenes > Status). ViceHook.log says more.",
              [] { return statusText(); });
    util::log("content filter: %s, intimate cutscenes: %s, x%g, strip club %d, in passing %d, suggestive %d",
              g_enabled ? "on" : "off", kModeNames[mode()], double(speedUp()), int(g_stripClub), int(g_passing),
              int(g_suggestive));
    g_lastOn = g_enabled;
    g_lastMode = g_mode;
    return g_page;
}

void tick(double now) {
    const bool key = g_keyHit;
    g_keyHit = false;
    modeChanged();
    const Mode m = mode();
    const bool on = g_enabled && g_listOk;
    if (!on || m != kRemove) uncover("the filter doesn't remove cutscenes now");
    if (!on || m == kPlay || !aeroscenes::ready()) {
        releaseAll();
        if (on && m != kPlay && !g_saidNotReady && !aeroscenes::why().empty()) {
            g_saidNotReady = true;
            util::log("content filter: cutscenes can't be filtered: %s", aeroscenes::why().c_str());
        }
        drawCoverDirect();
        return;
    }

    const std::vector<aeroscenes::Tagged> list = aeroscenes::tagged();
    // scenes aeroscenes let go of: forgotten here too
    for (auto it = g_states.begin(); it != g_states.end();) {
        bool live = false;
        for (const auto& t : list) live = live || t.id == it->first;
        it = live ? std::next(it) : g_states.erase(it);
    }
    uint64_t coverFor = 0;
    std::string coverName;
    bool coveredRuns = false;
    for (const auto& t : list) {
        act(t, g_states[t.id], m, key, now, &coverFor, &coverName);
        if (t.id == g_coverId) coveredRuns = t.running;
    }
    if (coverFor) {
        cover(coverFor, coverName, now);
        coveredRuns = true;
    }
    // The cover comes down when its scene has stopped running for four looks in a row (about a second: a script that
    // plays its scene again starts the new one within that, and the cover moves to it without a gap), or at 90 s.
    if (g_coverId) {
        const double up = now - g_coverSince;
        if (up > kCoverMax) {
            uncover("90 s");
        } else if (up > 0.5 && now - g_coverCheck >= 0.25) {
            g_coverCheck = now;
            g_coverMisses = coveredRuns ? 0 : g_coverMisses + 1;
            if (g_coverMisses >= 4) uncover("the scene stopped running");
        }
    }
    drawCoverDirect();
}

void reset() {
    uncover("reset");
    releaseAll();
    g_states.clear();
    g_keyHit = false;
}

void addRowsHook(std::function<void(ui::Menu&)> fn) {
    if (!fn) return;
    if (g_page >= 0) fn(ui::get(g_page));
    else g_hooks.push_back(std::move(fn));
}

bool enabled() { return g_enabled; }
bool cutscenePlaying() { return aeroscenes::anyPlaying(kPassing); }
int page() { return g_page; }
util::Ini& settings() { return g_ini; }
void save() { g_ini.saveSoon(iniPath(), "# Aerosine content filter (World > Content Filter writes this).\n"); }

}  // namespace aerofilter
