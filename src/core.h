// Kerosene - core: the parts of Kerosene that don't touch the game hook (strings, files, logging, the slow-work
// fiber, the model lists, the menu engine), plus the public API of features moved onto the engine.
//
// A feature that includes only "core.h" and "engine.h" cannot call the hook's natives: that is the point.
// See src/ENGINE.md.
//
// Translations (0.10.0): the i18n interface and the language setting, by xuanwoa (github.com/xuanwoa, pull request
// #15).
#pragma once

#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <string_view>
#include <string>
#include <utility>
#include <vector>

#include "engine.h"
#include "version.h"

// Xbox pad keys as ViceHook reports them (winuser.h guards these behind _WIN32_WINNT >= 0x0604).
#ifndef VK_GAMEPAD_A
#define VK_GAMEPAD_A 0xC3
#define VK_GAMEPAD_B 0xC4
#define VK_GAMEPAD_X 0xC5
#define VK_GAMEPAD_Y 0xC6
#define VK_GAMEPAD_RIGHT_SHOULDER 0xC7
#define VK_GAMEPAD_LEFT_SHOULDER 0xC8
#define VK_GAMEPAD_LEFT_TRIGGER 0xC9
#define VK_GAMEPAD_RIGHT_TRIGGER 0xCA
#define VK_GAMEPAD_DPAD_UP 0xCB
#define VK_GAMEPAD_DPAD_DOWN 0xCC
#define VK_GAMEPAD_DPAD_LEFT 0xCD
#define VK_GAMEPAD_DPAD_RIGHT 0xCE
#define VK_GAMEPAD_MENU 0xCF
#define VK_GAMEPAD_VIEW 0xD0
#define VK_GAMEPAD_LEFT_THUMBSTICK_BUTTON 0xD1
#define VK_GAMEPAD_RIGHT_THUMBSTICK_BUTTON 0xD2
#define VK_GAMEPAD_RIGHT_THUMBSTICK_LEFT 0xDE
#endif

// ============================================================================================
//  util
// ============================================================================================
namespace util {
std::string fmt(const char* f, ...);
void notify(const char* f, ...);  // corner notification (skipped in clean recording mode) + one log line
void toast(const char* f, ...);   // corner notification only: for when the same event already has its own log line
bool isWarning(const char* english);  // 0.13.1: a warning or error notice, by its English wording (Couldn't, can't, ...)
void log(const char* f, ...);     // ViceHook.log, prefixed "[Kerosene]"
std::string upper(std::string s);
std::string lower(std::string s);
std::string trim(const std::string& s);
size_t utf8Len(const std::string& s);
std::string utf8Prefix(const std::string& s, size_t chars);
std::vector<std::string> split(const std::string& s, char sep);
uint32_t joaat(const char* s);                // the game's 32-bit name hash (weather, weapons, groups)
uint64_t modelKey(const std::string& name);   // the game's 64-bit model key: MurmurHash3_x64_128 lo64
std::string toUtf8(const std::wstring& w);
std::wstring toWide(const std::string& s);
bool fileExists(const std::wstring& p);
std::wstring moduleDir();                      // folder of Kerosene.asi (the mods folder)
std::wstring dataDir();                        // <mods>\Kerosene\  (created on first use)
std::vector<std::string> readLines(const std::wstring& path);
bool writeFile(const std::wstring& path, const std::string& text);
// The same, by a short-lived thread (0.11.1): the game's frame doesn't wait for the disk (or antivirus). Until it is
// on disk, readLines and fileExists already see the new text, and a writeFile of the same file replaces it.
void writeFileSoon(const std::wstring& path, const std::string& text);
// Reset Kerosene (0.12.0, #101): writes to these files are dropped for `seconds` (a text still waiting for the disk too,
// and one being written is finished first), so a module saving its options meanwhile can't put back a file that was just
// moved aside. Other files are written as usual.
void holdFiles(const std::vector<std::wstring>& paths, double seconds);
double now();                                  // seconds, high resolution
const std::string& gameSessionId();            // this run of the game (start time and process id): the same across hot reloads
// Every pad, merged, in XINPUT_GAMEPAD's layout: buttons (XINPUT_GAMEPAD_* bits), triggers 0..255, sticks with up
// positive. From ViceHook's getPadState when it has one (XInput pads, and under larp the pads larp reads through
// SDL, PlayStation pads included), else from XInput. False without a pad.
struct Pad { WORD buttons; BYTE leftTrigger, rightTrigger; SHORT lx, ly, rx, ry; };
bool padState(Pad* out);
// 0.14.5 (#341): padState, for what follows the pad as the game gets it rather than taking it for Kerosene (Auto
// Drive's takeover, an animal's own walk, Brake Power, the drivetrain's pedals and steering). With settings.ini
// pad_input=0, where padState reads nothing, this still reads ViceHook's getPadState or XInput (not the HID reader).
bool padFollow(Pad* out);
// 0.14.0: HANDLER runs on the script thread just before a ViceHook reload (Insert, Reset Kerosene, an update) unloads
// Kerosene: natives work there, nothing may wait (ViceHook 0.10.0's unloadHandlerRegister). False: this ViceHook has
// none (the module's DLL_PROCESS_DETACH is then all there is). Several may be registered; they run in that order.
bool onPluginUnload(void (*handler)());
// SIZE bytes that outlive this copy of Kerosene: the next one after a reload gets the same ones by the same NAME (zeros the first
// time). For what a reload would otherwise leave half done in the game. nullptr: not available.
void* keptMemory(const wchar_t* name, size_t size);
int padFamily();  // the face-button style of the pad pressed last: 0 Xbox (A/B), 1 PlayStation (cross/circle), 2 Nintendo

// key=value file with [no sections]; keeps unknown keys when saving.
struct Ini {
    std::vector<std::pair<std::string, std::string>> kv;
    bool load(const std::wstring& path);
    bool save(const std::wstring& path, const char* header) const;
    void saveSoon(const std::wstring& path, const char* header) const;  // by writeFileSoon
    std::string get(const std::string& k, const std::string& def = "") const;
    float getf(const std::string& k, float def) const;
    int geti(const std::string& k, int def) const;
    void set(const std::string& k, const std::string& v);
    void setf(const std::string& k, float v);
    void seti(const std::string& k, int v);
};
}  // namespace util

// perf_log=1's timings (main.cpp): a part of a step timed on its own (name: a string literal), among the frame's steps.
namespace perflog {
bool on();
void add(const char* name, double ms);
}  // namespace perflog

// Linux: Wine, Proton and Gamescope (wine.cpp, 0.12.1). Nothing in it does anything on Windows.
namespace wine {
bool detected();                    // running under Wine or Proton (ntdll's wine_get_version)
bool gamescope();                   // ... inside Gamescope (Steam Deck's game mode, a gamescope session)
void startup();                     // once, after "ready": the Linux log line, Gamescope's UseTakeFocus, the Wayland tip
void frame(double now, bool drew);  // every frame: under Gamescope, the overlay's last picture cleared (#38)
void noteToast();                   // a notification was shown (util::notify, util::toast)
std::string scripts(std::string s); // under Wine: update.bat and install.bat named update.sh and install.sh
}  // namespace wine

// Controllers Kerosene reads itself, and keeping the menu's buttons from the game (pads.cpp).
namespace pads {
// PlayStation (DualShock 4, DualSense, Edge) and Switch Pro pads read from HID by Kerosene's own reader thread (USB or
// Bluetooth, read only), merged into *io (buttons OR-ed, triggers max, the stick pushed furthest). family: set to the
// style of a pad with a button down (1 PlayStation, 2 Nintendo). False without such a pad.
bool readHid(util::Pad* io, int* family);
// settings.ini pad_input (on unless it says 0). Off: the pads are the game's altogether. util::padState reads nothing
// (so no pad opens or moves the menu, fires a combo or flies a camera), ViceHook's pad buttons are dropped in the
// keyboard handler, and every keep below is a no-op: the game gets every button, stick and trigger, always.
bool enabled();
int connectedFamily();  // 1 a PlayStation pad is connected, else 2 a Switch Pro, else 0
void padSeen();         // some pad was read (the GameInput filter waits for one)
void keepFromGame();    // this frame: the game's GameInput reading leaves out the d-pad, A and B (lapses after 0.4 s)
// 0.12.0, this frame (Spooner Mode, the Detached Freecam, Ghost Observer, Noclip): the game gets no pad buttons, no
// triggers and no left stick, and with rightStick no right stick either, so a frozen character doesn't walk on the spot;
// Kerosene still reads them all (util::padState). Lapses 0.4 s after the last frame it's asked for.
void keepCameraPad(bool rightStick);
void keepTriggers();  // the triggers alone kept from the game, 0.2 s past the last call
bool cameraPadKept();   // keepCameraPad reaches the game's pad reading (its stub is in): else the game still turns its camera
// 0.13.0, the pad combo guard (ui.cpp, every frame): the game's pad reading leaves out `hide` (XInput bits) until the
// next call, and gets `pass` for passMs from now (a button that turned out not to be a combo, handed on). False where
// the GameInput filter isn't in (then the game reads the buttons as before). 0.13.1 (#258): it lapses by itself 250 ms
// after the last call, so the game's pause menu (which stops Kerosene's frames) gets every button.
// `used`: the buttons down as a combo right now. Where the game's pad objects are filtered (native layers), those presses
// are never handed on, on the pad that has them, until they're let go.
bool guardPad(uint32_t hide, uint32_t pass, uint32_t passMs, uint32_t used = 0);
// 0.13.1 (#258): the buttons the layer hands the game right now, before Kerosene's filter (XInput bits): a pad's, and
// the stand-in pad larp and its forks build from the keyboard. False: the layer has no pad reading to ask.
bool layerButtons(uint32_t* xinput);
// Kerosene's one way to keep input from the game, every frame it's needed (it lapses 0.4 s after the last): ViceHook's
// blockGameInput flags (VH_BLOCK_KEYBOARD every key, VH_BLOCK_PAD_NAV the pad's d-pad, A and B) plus kBlockMenuKeys:
// only the keys the open menu uses (arrows, numpad 0 2 4 5 6 8, Enter, Backspace, -, / and =, the menu key), so WASD still walks
// and drives (0.10.2, from the VISE port). Every way the layer and the game read the keyboard is filtered (pads.cpp);
// without a keyboard filter in this layer kBlockMenuKeys keeps the whole keyboard, as before.
// With VH_BLOCK_KEYBOARD too (a hotkey being set): every key, also where only presses are kept (keepsPresses).
constexpr uint32_t kBlockMenuKeys = 0x100;
void block(uint32_t what);
// This frame: the game doesn't get this one key (Key Bindings' Keep From Game, 0.11.0; lapses 0.4 s after the last
// call). Only where the layer has a keyboard filter (the one kBlockMenuKeys uses): false where it hasn't, and nothing
// is kept.
bool blockKey(int vk);
// 0.15.5 (#574): a native build also shows the game the key presses its window hears of, so the open menu's are kept from
// the window as well (ui.cpp's guardProc, menu_press.h). keepsPresses: in this layer (script thread). pressWanted: this
// key's, now (any thread; lapses 0.4 s after the last frame that asked).
bool keepsPresses();
bool pressWanted(int vk);
void tick();            // script thread, every frame: the reader's log lines, the GameInput filter
void shutdown();        // DllMain detach
}  // namespace pads

// ============================================================================================
//  i18n
// ============================================================================================
// Locale files live under Kerosene\locales. English is the complete fallback locale; a selected
// locale may override any fixed UI string or dynamic display name without changing game IDs.
namespace i18n {
bool load();
bool setLanguage(const std::string& language);
const std::string& language();
std::vector<std::string> languages();             // the Language list: each language's own name
int languageIndex(std::string_view code);         // its place in languages(); 0 (English) for an unknown code
const char* languageCode(int index);              // "en-US", "zh-CN", "fr-FR"... (English for a bad index)
std::string tr(std::string_view source);
std::string heading(std::string_view source);     // tr(), in capitals the selected language's way (a page title)
const char* plural(long long n);                  // "s" for an English plural of n, "" in other languages
std::string name(const char* domain, std::string_view id, std::string_view fallback);
std::string nameHash(const char* domain, uint32_t id, std::string_view fallback);
}  // namespace i18n

// ============================================================================================
//  jobs: slow work runs on a second script fiber, so the menu keeps drawing while a spawn waits
// ============================================================================================
namespace jobs {
bool post(const char* label, std::function<void()> fn);  // false: the queue is full (the user was told)
bool busy();
size_t queued();  // jobs waiting (not the one running)
const char* current();
bool here();  // is this the worker fiber, in a job? Only there may something wait
void workerMain();  // script entry of the worker fiber
}  // namespace jobs

// ============================================================================================
//  models: data\vehicles.txt and data\peds.txt
// ============================================================================================
namespace models {
struct Model {
    std::string name;
    std::string category;
    uint64_t key = 0;
    int8_t state = 0;  // 0 unchecked, 1 the game accepts it, -1 rejected
    std::string setup;  // vehicles: 4th column, the version to apply (vpresets::encode: preset=, items=, kind=)
    std::string title;  // vehicles: the game's English name (4th column "title=", 0.11.1), shown when no translation has one
};
struct Category {
    std::string name;
    std::vector<int> items;  // indexes into list()
};
enum Kind { VEHICLES, PEDS };
void load();
std::vector<Model>& list(Kind k);
std::vector<Category>& categories(Kind k);
void validateSome(int budget);   // a few model checks per frame until done
int checked(Kind k);
int accepted(Kind k);
bool validationDone();
const Model* find(Kind k, uint64_t key);
// 0.15.5: a ped model in Kerosene's own copy of the list, whatever peds.txt or an addon says. Null: not in it.
struct BuiltInPed { std::string name; bool animal = false; };
const BuiltInPed* builtInPed(uint64_t key);
std::string prettyName(const std::string& name);  // "sandking_4dr" -> "Sandking 4dr"
// A vehicle's name on screen (0.11.1): the language's name for it, else the game's English name (title=), else prettyName.
std::string vehicleName(const Model& m);
std::string vehicleName(uint64_t key);  // the model with this key, or "" when it isn't in the list
}  // namespace models

// ============================================================================================
//  ui
// ============================================================================================
namespace ui {
enum class Type : uint8_t { Action, Toggle, Int, Float, List, Link, Info };
enum class Badge : uint8_t { None, Exp, NA };

// A row of the menu by where it is (0.13.0: Favorites, Search All): the rows to press from the Main Menu to reach its
// page (each a link's key, its English label), that page's name (pageName) and the row's own key (Item::key). A page
// reached some other way (an action that opens it) has no chain: chainKnown is false and it's found by its name.
struct RowRef {
    std::vector<std::string> chain;
    std::string page, key;
    bool chainKnown = true;
    bool operator==(const RowRef& o) const { return chainKnown == o.chainKnown && chain == o.chain && page == o.page && key == o.key; }
};

// 0.13.0: what a row stands for, when it's one thing of a list (a vehicle, a weapon, an item, a place...): its kind and an
// id its module can find it by again. = on such a row puts the thing itself on Favorites, wherever the row is (a
// category, Search All's results), and Favorites makes its row again with the module's own code.
struct Thing {
    std::string kind;  // "vehicle", "ped", "weapon", "weapon_variant", "item", "place", "animation"
    std::string id;    // the module's own id for it (a model key, a hash, a location's id)
};

struct Item {
    Type type = Type::Action;
    std::string label, desc;
    std::function<void()> fn;  // Action: on select. Toggle/Int/Float/List: after a change. Link: before entering.
    bool* b = nullptr;
    int* i = nullptr;
    float* f = nullptr;
    int imin = 0, imax = 0, istep = 1;
    float fmin = 0, fmax = 0, fstep = 0.1f;
    const char* fmt = nullptr;
    std::vector<std::string> opts;
    int target = -1;
    Badge badge = Badge::None;
    std::function<std::string()> value;  // optional right-hand text (Action/Info/Link)
    std::function<void()> onRight;       // optional second action, on one press of Right (woxa99, #20): Saved NPCs
    std::string rightHint;               // what it does, for the footer ("Save Here")
    bool wrap = true;                    // List: past the last option back to the first (noWrap(): stops at the ends)
    std::function<void()> enter;         // Int/List: on select (Enter / A), as opposed to fn after each change (Gamen0ut, #55)
    std::string key;                     // the row's name in settings.ini (Remember Options): its English label (saveAs())
    bool remember = true;                // Remember Options keeps this row's value between sessions (noSave(): it doesn't)
    bool quiet = false;                  // Remember Options sets the value back without running fn (quietRestore())
    bool rawOpts = false;                // a List's options are shown as written, not translated (keyNames(): key names)
    const char* newIn = nullptr;         // NEW tag (markNew()): shown while Kerosene is this version, until you've seen it
    const char* rememberAs = nullptr;    // Remember Options keeps it under this page's name (rememberUnder(): a row moved off it)
    // 0.13.0: a copy of a row that lives on another page (Favorites, Search All): where the original is. Favoriting it,
    // binding it to a key or opening it (a link) goes by the original.
    std::shared_ptr<const RowRef> ref;
    std::shared_ptr<const Thing> thing;  // 0.13.0: the thing this row stands for (Menu::thing), if any
    int hotkeyRow = -1;                  // 0.15.0 (#411): the Hotkey this row picks a key for (setsHotkey()), or -1
    std::function<uint32_t()> swatch;    // 0.13.5: a colour drawn as a small chip before its value (the Theme Studio)
    std::string offWhy;                  // 0.15.0: why the row can't be used (offIf()), shown with its N/A badge; "" when it can
    bool adjustable() const { return type == Type::Toggle || type == Type::Int || type == Type::Float || type == Type::List; }
};

enum class Hotkey : uint8_t;  // below
struct Menu {
    std::string title;
    std::string image;      // Pricedown title image name (Kerosene\titles\<image>.png), optional
    int tex = -2;
    std::vector<Item> items;
    std::function<void(Menu&)> rebuild;  // dynamic menus: run on enter and on ui::refresh()
    std::string filter;                  // search text for long lists
    bool remember = true;                // false: no row of this page is remembered (pages that save their own values)
    const char* newIn = nullptr;         // the page itself is new in this version: its links show NEW until it's opened
    std::string rememberAs;              // Remember Options keeps its rows under this page's name (a page split out of
                                         // another, 0.11.0's reorganized menu: the values saved before still come back)
    // 0.13.0. search: the page's search text, drawn as a search field in the bar under its title (Search All).
    // reorder: Shift+Up / Shift+Down on row `from` asks to move it one place (to `to`); true if it moved (Favorites).
    // copies: its rows are copies of rows of other pages (Item::ref): never searched, favorited or remembered as its own.
    const std::string* search = nullptr;
    std::function<bool(int from, int to)> reorder;
    bool copies = false;
    bool noSearch = false;  // 0.13.1: Search All doesn't index this page's rows (About: credits and versions, not options)

    Menu& action(std::string label, std::string desc, std::function<void()> fn);
    Menu& toggle(std::string label, bool* v, std::string desc, std::function<void()> onChange = {});
    Menu& integer(std::string label, int* v, int mn, int mx, int step, const char* fmt, std::string desc,
                  std::function<void()> onChange = {});
    Menu& real(std::string label, float* v, float mn, float mx, float step, const char* fmt, std::string desc,
               std::function<void()> onChange = {});
    Menu& list(std::string label, int* idx, std::vector<std::string> opts, std::string desc,
               std::function<void()> onChange = {});
    Menu& link(std::string label, int target, std::string desc, std::function<void()> before = {});
    Menu& info(std::string label, std::string desc, std::function<std::string()> value = {});
    Menu& exp();                       // marks the last item experimental (EXP badge)
    Menu& na();                        // marks the last item unavailable (N/A badge, does nothing)
    Menu& soon();                      // planned, not in this version: the last item is grayed out, tagged COMING SOON (0.15.0)
    Menu& offIf(std::string why);      // a reason: the last item is N/A and the player reads why; "": nothing changes (0.15.0)
    Menu& val(std::function<std::string()> v);  // right-hand text for the last item
    Menu& right(std::function<void()> fn, std::string hint = "Action");  // a second action for the last item, on Right
    Menu& noWrap();                              // the last item (a list) stops at its first and last option
    Menu& onEnter(std::function<void()> fn);     // the last item (a list): run fn on select, not on each change
    Menu& noSave();                              // the last item isn't remembered between sessions (Remember Options)
    Menu& quietRestore();                        // the last item comes back without its change code running (Remember Options)
    Menu& keyNames();                            // the last List's options are key names: shown as on the key ("None" translated)
    Menu& saveAs(std::string key);               // the last item's name in settings.ini, when its label is built or translated
    Menu& setsHotkey(Hotkey h);                  // the last item picks that hotkey's key: Key Bindings can't bind it (#411)
    Menu& markNew(const char* version);          // the last item is new in `version` ("0.11.0"): a NEW tag until it's seen
    Menu& rememberUnder(const char* page);       // the last item is remembered under that page's name (it moved off it)
    Menu& thing(const char* kind, std::string id);  // 0.13.0: the last item stands for this thing (favorites::addKind)
    Menu& swatch(std::function<uint32_t()> colour);  // 0.13.5: a chip of this colour before the last item's value
};

int create(const char* title, const char* image = nullptr);
Menu& get(int id);
void push(int id);
void pop();
void open();
void close();
bool isOpen();
void refresh();  // re-run the current menu's rebuild()
int menuCount();          // every page created so far (ids 0 .. menuCount() - 1)
// NEW tags (0.11.0): what you've seen, kept in settings.ini as "<version>:<ids>" (a new version starts with none seen).
std::string seenNewList();
void setSeenNewList(const std::string& list);
void markAllNewSeen();
int unseenNewCount();     // rows and pages of this version not seen yet (pages built so far)
void rebuildMenu(int id); // run a dynamic page's rebuild() now, so its rows exist (remember.cpp restores into them)
int currentMenu();
// A text box (a name, a search). 0.13.0: a caret you move (Left / Right, Ctrl for a word, Home / End), Delete,
// Ctrl+Backspace / Ctrl+Delete for a word, Ctrl+A / C / X / V, and a held key repeats as in any text box. Characters
// come from your keyboard layout (ViceHook's keyToText: Shift, AltGr), else the plain US keys. While it's open no key
// reaches the game, Kerosene's hotkeys and bindings, or another mod reading the game window's key messages, and keys
// held when it closes (the Enter or Esc that closed it) stay kept until they're let go.
void textInput(const std::string& prompt, const std::string& initial, std::function<void(const std::string&)> done);
bool textInputActive();
// 0.13.0: a text box typed into in place (Search All): the page stays in view and works while you type. onChange
// after every change; Up / Down (and the d-pad) still move through the page; Enter (A) ends the typing and then runs
// onEnter; Esc (B), or Backspace with nothing left to delete, ends it and runs onEnd. The page shows the text in its
// search field (Menu::search).
void textInputLive(const std::string& initial, std::function<void(const std::string&)> onChange, std::function<void()> onEnter,
                   std::function<void()> onEnd);
bool textInputLiveActive();
void textInputStop();             // ends any text box without running its callbacks
// Menu helpers (0.13.0, Favorites and Search All).
int selected();                   // the selected row of the current page, -1 if none
// 0.13.0: a picture card beside the menu for the selected row when it stands for a thing (Item::thing) of a kind
// with a card: the module's code fills it each frame it's drawn (true: show it). tex -1: no picture (note says why);
// loading true: the picture is on its way (the card keeps its last one a moment, no flicker). From kipavy's side card
// (pull request #221).
// iconAspect (0.14.2, afkarxyz's #151): above 0, tex is the game's inventory art (transparent; width / height), fitted on
// the card's backdrop instead of filling it (weapons, items, props).
struct Card { int tex = -1; float aspect = 2.f; bool loading = false; std::string title, note; std::vector<std::string> tags; float iconAspect = 0.f; };  // title "": the row's name
void cardFor(const char* kind, std::function<bool(const std::string& id, Card* out)> fill);
// 0.14.2 (Daniel210191's #257): the same card for the ScooterBros phone app, on the left, level with the minimap, while
// the menu is closed (vpreview::drawPhone). Draws nothing while the menu shows or in clean recording mode.
void drawPhoneCard(const Card& c);
void select(int index);           // selects that row of the current page (scrolled into view)
bool currentRef(RowRef* out);     // where the selected row is (a copy: where its original is); false if nothing is selected
bool currentPageRef(RowRef* out); // the page shown, as the link that opens it; false on the Main Menu or when not known
// The page and row of a reference. Doesn't run anything: dynamic pages on the way are built, links are followed by
// their target. *live: the row is there to use as it is, here (no link on the way sets something up first, as a
// category does); a row behind such a link is found only when its page holds it now (false then). -1: not found.
int findRef(const RowRef& r, int* index, bool* live, bool* setup = nullptr);  // setup: such a link is on the way
// Goes to a row as you would through the menu, from the Main Menu: each link pressed in turn (what it sets up runs),
// the row selected; the menu opens if it's closed. run: then does what Enter does on it. False: not found (the menu
// stays where it got to).
bool goToRef(const RowRef& r, bool run);
bool runItem(Item& it);           // what Enter does on a row of the current page (a copy included)
bool hotkeyUsesKey(int vk);       // a hotkey has this key (the menu's own keys give way to it)
void shutdownInput();             // DllMain's detach: the game window's key messages stop coming to this DLL

// Input as ViceHook reports it to plugins (keeps working while the game's input is blocked).
void onKeyboard(DWORD key, WORD repeats, BYTE scan, BOOL ext, BOOL alt, BOOL wasDown, BOOL isUp);
bool keyDown(int vk);
bool keyPressed(int vk);  // went down this frame
// 0.13.5 (addon API 1.3, input.cpp): the pad as pollPad read it this frame (false: none, or the game isn't in front),
// its buttons as the menu sees them (LT / RT bits too) this frame and last, whether the last press was on a pad, and
// the text key presses typed (in the player's layout) since takeTyped last ran, collected while collectTyped(true).
bool padReading(util::Pad* out);
int padBitsNow();
int padBitsPrev();
bool usingPad();
void collectTyped(bool on);
std::string takeTyped();
// Modifiers (Key Bindings' combinations, 0.11.0): held when a key was last pressed, held now, held with the key a
// capture got.
constexpr int kModCtrl = 1, kModAlt = 2, kModShift = 4;
int keyMods(int vk);
int modsNow();
int capturedMods();
std::string modsName(int mods);  // "Ctrl+Alt+"; "" for none

void tick(double now, float dt);  // input, navigation, menu drawing
bool hidden();                    // clean recording mode: draw nothing
// Hide From Capture: ask Windows to leave ViceHook's overlay window (the menu, HUDs and visuals) out of screen
// capture (OBS display capture, screenshots, screen sharing) while you still see it. Windows 10 2004 or later.
// Re-applied every 2 s, as ViceHook can recreate the window.
void hideFromCapture(bool on);
int captureState();               // 1: hidden from capture, 0: off (or no overlay yet), -1: Windows refused (logged)

// Drawing helpers for HUD elements (fade-free, pixel-snapped).
float PX(float px);
float PY(float py);
float winAspect();  // width / height
// 0.13.5: where the menu is and how wide (a theme's menu_x, menu_y, menu_width and menu_scale, else the player's)
float menuX();
float menuY();
float menuWidth();
std::vector<std::string> testSounds();  // the simulator: the theme sounds played since the last call (sound_nav...)
void rect(float x, float y, float w, float h, uint32_t rgba);
bool takeDrew();  // whether rect or text drew anything since the last call (wine::frame)
void noteDrew();  // 0.13.5: something else drew this frame (HUD widgets), for wine::frame
void text(const std::string& s, float x, float cy, float size, uint32_t rgba, int align);
uint32_t accent();
uint32_t accent2();
// 0.12.0: panels drawn like the menu, in the theme in effect (the Spooner's object browser).
struct PanelLook {
    uint32_t titleBar, crumbBar, panel, stripe, descBg, footerBg, track, text, textSel, textDim, textMuted, sel, shadow;
    float titleH, crumbH, rowH, padX, footerRowH, textTitle, textRow, textDesc, textSmall, textFooter;
};
const PanelLook& panelLook();
float textWidth(const std::string& s, float size);                 // as wide as the overlay's font draws it
float textEm(const std::string& s);                                 // 0.13.5: its width in ems of the overlay's font (Segoe UI Semibold)
// 0.13.1: Kerosene's own notifications, drawn in the menu's look (util::notify / util::toast hand them here): wrapped to
// fit, a few at a time, longer ones shown longer. warn: a warning or error, shown only with Settings > Appearance >
// Warning & Error Notifications on.
void notice(const std::string& text, bool warn);
std::vector<std::string> testToasts();  // the simulator: the notifications that would be on screen now
void testWarnings(bool on);             // the simulator: Warning & Error Notifications on or off (and none on screen)
std::string fitText(const std::string& s, float maxW, float size);  // cut with "..." to fit
void panelHGrad(float x, float y, float w, float h, uint32_t l, uint32_t r);
void panelVGrad(float x, float y, float w, float h, uint32_t top, uint32_t bot);

struct Settings {
    float x = 0.030f, y = 0.070f, width = 0.250f;
    int accent = 5;             // Christmas (Limited), the holiday default
    bool showLogo = true;
    bool snow = false;          // Christmas (and themes with snow=1): falling snow in the banner (0.11.1: off by default)
    bool themeAnimations = true;  // 0.13.5: a theme's particles and animated pictures (GIFs) move (off: they stand still)
    float textNudge = 0.0f;
    bool experimental = true;   // allow features built on unverified natives
    bool cleanMode = false;     // clean recording: hide all Kerosene drawing and notifications
    bool showHints = true;      // footer key hints
    bool startupNotification = true;  // 0.15.5 (#573): the ready message at the start
    bool warnings = false;      // 0.13.1: warning and error notifications on screen (off: in ViceHook.log only)
    bool pictures = true;       // picture previews beside the menu (0.13.0: the vehicles' own pictures)
    bool scooterPreview = true; // 0.14.2 (#257): the card in the ScooterBros phone app, apart from the menu's
    bool pricedown = true;      // page titles in Pricedown (Kerosene\pricedown letter images)
    std::string language = "en-US";  // locale file selected for the next plugin reload
    bool newTags = true;        // NEW tags on what's new in this version (0.11.0)
    bool menuSounds = true;     // 0.13.5: a theme's sounds (sound_nav...); Kerosene's own themes have none
    int menuSoundVolume = 80;   // ... their volume, %
    int versionState = 0;       // the update check's answer (updates.cpp, not saved): 0 unknown, 1 up to date, 2 outdated
    int keys[24] = {};             // hotkeys by ui::Hotkey; 0: automatic (see hotkey()). Room to spare: Hotkey::Count is checked against it
    int pads[24] = {};             // their pad combos (two buttons, padCombo()); 0: none (the menu's: automatic)
    int padWindow = 150;           // 0.13.0, ms: a combo's two buttons go down within this of each other; until then (or a
                                   // combo) the game doesn't get them (pad_combo_window; 0: as before, no guard)
    int loneTold = 0;              // 0.15.5: one-button hotkeys the player knows the game loses (bits; pad_alone_told)
};
extern Settings settings;

// Hotkeys, set in Settings > Hotkeys or settings.ini (menu_key, clean_key, ghost_key, noclip_key, first_person_key: a key
// name such as F6, or auto). Automatic: F7 / F8 / F9 / F11 / F5, but F6 / F10 / F9 / F11 / F5 under darner, which uses F1-F3,
// F7 and F8 itself, and F5 / F8 / F4 / F11 / F12 under larp, which uses F6, F7, F9 and F10 (GIMZZY's build F2 too). A key
// the emulator uses can't be a hotkey; an automatic key that one you picked has moves to a spare one.
// Vodka uses F5-F10 (and is told apart from larp by vodka.exe, or vodka-launcher.exe beside an older larp.exe), so
// its automatic keys are F4 / F3 / F2 / F11 / F12.
// MiniXS (MiniXS.exe, a fork of larp with its mods in %LOCALAPPDATA%\larp\mods) runs as larp, with larp's keys; it
// also uses F1 (its menu, with F10) and F3 (its performance panel), so those can't be hotkeys there either.
// Waypoint, UndoTeleport, AutoDrive: 0.11.0 (akarakalp's #92, #94), no automatic key. VehicleJump: 0.11.0 (Gamen0ut's
// #72), no automatic key either (#72's F3 under larp is larp's clean recording key since 0.10.2). RestoreCharacter:
// 0.11.0 (issue #41), Model Changer > Restore Original Character, no automatic key.
// ReloadPlugins (0.11.0): ViceHook's plugin reload. Its key is ViceHook's own (Insert unless changed; kept in ViceHook.ini
// beside ViceHook.dll, which a ViceHook from 0.11.0 on lets Kerosene change: OptiScaler's overlay is on Insert too), its
// pad combo Kerosene's (settings.ini reload_plugins_pad).
// Search and Favorites (0.13.0): open the menu on Search All (typing) and on Favorites; no automatic key.
enum class Hotkey : uint8_t { Menu, CleanMode, Ghost, Noclip, FirstPerson, Waypoint, UndoTeleport, AutoDrive, VehicleJump,
                              RestoreCharacter, Spooner, ReloadPlugins, Search, Favorites, FavoriteRow,
                              NoclipFaster, NoclipSlower, Screenshot, GetAway, Count };  // GetAway: Aerosine 1.2.0
// NoclipFaster / NoclipSlower (0.15.0): . and , unless changed, only while flying (noclip::ownsKey): the rest of the time the
// keys are the game's, a key binding's or an addon's. When another hotkey has the key they have none (Num + / - still work).
inline bool noclipSpeedKey(Hotkey h) { return h == Hotkey::NoclipFaster || h == Hotkey::NoclipSlower; }
// FavoriteRow (0.13.0): the menu's own key for adding the selected row to Favorites (= until you pick another; with
// Shift, the page you're on), only while the menu is open; a pad combo can be set for it too.
int hotkey(Hotkey h);                       // the key in effect
int autoHotkey(Hotkey h);                   // the automatic key on this emulator
const char* hotkeyLabel(Hotkey h);          // "Open / Close Menu"
const char* hotkeyIniKey(Hotkey h);         // "menu_key"
std::string keyName(int vk);                // "F6", "Page Up"; "" for a key that can't be a hotkey
int keyFromName(const std::string& name);   // keyName's inverse (case ignored; also 0x75); 0 if unknown
bool reservedKey(int vk, std::string* who); // used by the emulator or ViceHook: who says by what; can't be a hotkey
// ViceHook's own keys (0.11.0, ViceHook 0.3.3's getHookKey / setHookKey; VH_KEY_CONSOLE 0, VH_KEY_RELOAD 1): the key in
// effect (` and Insert with an older ViceHook, which can't change them), 0 for none.
int vhKey(int which);
bool vhKeysChangeable();                    // this ViceHook.dll can change them (and reload on request)
bool vhSetKey(int which, int vk);           // false: this ViceHook can't, or refused it
bool vhReload();                            // ViceHook reloads every plugin after this frame (Kerosene too); false: can't
bool vhReloadable();                        // this ViceHook.dll can reload plugins on request (Reset Kerosene)
enum class Layer : uint8_t { Victory, Darner, Larp, Vodka, Shadder, Coroq, DarlingLucia, Suspect, Leila };  // Shadder: 0.13.1; the last two: 0.15.0
Layer layer();                              // the layer the game runs in, by its program's name
bool underShadderNative();                  // SHADDER Native: its game runs in engine\native\tequila.exe (0.15.5)
bool onDarnersEngine();                     // darner, or a launcher whose native engine is built on it (0.15.5)
bool underDarner();                         // the game runs in darner (not VIctory)
bool underMiniXS();                         // the game runs in MiniXS (layer() is Larp then)
const char* layerName();                    // "VIctory", "darner", "larp (CNF)", "MiniXS (larp)", "Vodka", "SHADDER (larp)"
// The next key pressed goes to `done` (0: Esc, cancelled), not to the menu. Runs on the UI fiber. Two pad buttons held
// together go to it too, as kPadCaptured | their bits (B alone, pressed and let go, cancels).
void captureKey(std::function<void(int)> done);
bool capturingKey();
// A key capture's answer (0.11.0): Esc gives kCaptureClear (no key: a hotkey goes back to automatic, or to none where it
// has no automatic key); Backspace, - or B alone gives 0 (cancelled, nothing changes). Esc never reaches the game (no
// pause menu): every key is kept from it while a key is being picked, and Esc until it's let go.
constexpr int kCaptureClear = 0x20000;
// Key Bindings (keybinds.cpp, 0.11.0, from Gamen0ut's #109). captureAnyKey: as captureKey, but any key bindKeyName names
// (every hotkey key, Space, Tab, Insert, W A S D, numpad 1 3 7 too), with the modifiers held (capturedMods()).
// pickRow: the next Enter / A on a row (a link goes into its page as usual) gives its page and index to `done` instead
// of running it; closing the menu cancels. runRow: runs a row from outside the menu as the menu would (action, switch,
// list: its next option, number: its next step, link: the menu opens on its page); false for a row that can't be run.
void captureAnyKey(std::function<void(int)> done);
std::string bindKeyName(int vk);              // "E", "Space", "F6"; "" for a key a binding can't use
int bindKeyFromName(const std::string& name); // bindKeyName's inverse (also 0x45); 0 if unknown
void pickRow(std::function<void(int, int)> done);
bool pickingRow();
void cancelPick();
bool runnable(const Item& it);
bool runRow(int menu, int index);
std::string pageName(int id);                 // a page's name for settings.ini: its image name, else its title
// Pad combos (0.11.0): a hotkey on a pad is two buttons held together (one held, the other pressed), as the menu's
// RB + d-pad left: every single button already does something in the game. Buttons are XInput's bits, from every pad
// Kerosene reads (util::padState: XInput, the layer's SDL through ViceHook, and PlayStation / Switch pads from HID),
// plus LT 0x0400 and RT 0x0800 (unused by XInput).
constexpr int kPadCaptured = 0x10000;
constexpr int kPadLT = 0x0400, kPadRT = 0x0800;
int padCombo(Hotkey h);                       // the combo in effect: the one you picked; the menu's is RB + d-pad left until then; 0 none
std::string padComboName(int combo, bool forIni = false);
std::string padButtonName(int bit);           // 0.12.0: one button (XInput bit, kPadLT / kPadRT) in the labels of the pad in use  // "RB + Left" in the labels of the pad in use; "RB+Left" for settings.ini
int padComboFromName(const std::string& s);  // padComboName's inverse (settings.ini names); 0 unless it can be a hotkey (one button or two)
bool reservedPad(int combo, std::string* who);  // a combo another mod uses (ViceMenu: RB + d-pad right)
bool padComboHeld(int combo);                 // both buttons down now
bool padComboPressed(int combo);              // ... and the second went down this frame (not while typing or picking a key)
bool hotkeyPressed(Hotkey h);                 // its key or its pad combo went down this frame (not while typing or picking a key)
// 0.15.0 (#283): a pad hotkey can also be one button alone (not A, B or Menu): padCombosClash says whether two combos can't both
// be hotkeys (the same, or one a single button the other uses).
bool padCombosClash(int a, int b);
// 0.15.5: one button alone as a hotkey never reaches the game, so its picker asks first. askLoneButton: true: it has just said
// what the game loses and wants the button pressed again (capture once more). False: two buttons, or the second press.
bool askLoneButton(int combo);
std::string captureText();                    // a row's value while its key is picked
// Themes: the built-in ones (kAccentNames, by settings.accent 0..kAccentCount-1), then every
// Kerosene\themes\*.ini file, in name order. settings.accent indexes this combined list.
std::vector<std::string> themeNames();
int themeCount();
std::string themeFile(int idx);           // "" for a built-in theme
int themeByFile(const std::string& file); // -1 if that file isn't there
// 0.13.5, for the Theme Studio (studio.cpp). A theme by its index (settings.accent): its file, name and folder.
struct ThemeRef {
    std::string file, name;    // file "": a built-in theme
    std::wstring dir, path;    // its folder and its .ini
    bool builtIn = false;
    bool folder = false;       // a theme in a folder of its own (themes\<folder>\theme.ini)
};
ThemeRef themeRef(int idx);
bool themeKeys(int idx, util::Ini* out);     // its keys as Kerosene reads them: what it imports, $variables filled in
std::wstring themesFolder();                 // <mods>\Kerosene\themes\ (with the backslash)
// The Studio's keys for that theme file, applied instead of the file's (nullptr: the file's again). themeApplyNow
// builds the look again from them; themeWrote: the Studio saved the file (the live reload needn't read it again).
void themeOverride(const std::string& file, const util::Ini* keys);
void themeApplyNow();
void themeWrote();
std::string themeValue(const std::string& key);  // what the theme in effect draws for a key, as a value for it
std::string themeKeyId(const std::string& key);  // keys that set the same thing share one (panel and panel_color)
bool themeKeyIsLegacy(const std::string& key);   // a key from before 0.13.5 (its colours can't be none or accent)
bool themeColor(const std::string& value, uint32_t* out);  // a colour as a theme reads it (accent, none, #RRGGBB...)
int themePartCount();
const char* themePartName(int part);
bool themePlaySound(const std::wstring& path);   // false: this ViceHook can't play sounds, or no such file
int reloadThemes();                       // re-scan themes\ (also done whenever the menu opens); returns how many
extern const char* const kAccentNames[];
extern const int kAccentCount;
extern const int kChristmasAccent;
}  // namespace ui

// ============================================================================================
//  Favorites and Search All (0.13.0): on the menu engine only
// ============================================================================================
// Favorites (favorites.cpp): up to kMax rows or pages of the menu, kept in settings.ini (favorite.N), on a page of
// their own at the top of the Main Menu. A switch, number or list works right there; an action runs; a page opens.
namespace favorites {
constexpr int kMax = 50;               // rows and pages (0.13.0: 15 at first)
constexpr int kThingMax = 200;         // things of each kind (vehicles, weapons...)
int buildMenu();                       // the Favorites page (Main Menu links it)
int count();
int thingTotal();                      // things of every kind
// A kind of thing rows can stand for (ui::Thing): its page title, its description, and the module's own code that makes
// the row for an id again (false: not found). Modules register theirs when they build their menus.
void addKind(const char* kind, const char* title, const char* desc, std::function<bool(ui::Menu&, const std::string&)> row);
bool has(const ui::RowRef& r);
bool marked(int menu, const ui::Item& it);  // the menu marks a row that's a favorite
void toggleSelected();                 // = on a row: adds it (a link: its page), or takes it off
void toggleCurrentPage();              // Shift+= : the page you're on, added or taken off
bool pageIsFavorite();                 // the page shown is on Favorites (its title shows the mark)
void open();                           // the menu on Favorites (its hotkey)
void tick(double now);                 // UI fiber: its hotkey
}  // namespace favorites
// Search All (search.cpp): every row and page of the menu by name, and things by name (vehicles, peds, animations,
// places) from the modules that offer them, typed into in place.
namespace search {
int buildMenu();
// A module's things by name: rows (made as its own pages make them) for the text; `full` opens its own search page with
// the text (the results' "More" row). Each is a choice of Look In.
void addSource(const char* name, std::function<void(ui::Menu&, const std::string&)> rows,
               std::function<void(const std::string&)> full = {}, bool inEverything = true);
void open(bool typing);                // the menu on Search All; typing: the text box is live (/, its hotkey)
void openIn(const char* source);       // 0.13.0: Search All with Look In on one kind (Weapons...), typing, a fresh query
void beginTyping();                    // the text box live (the Main Menu's link, just before it opens the page)
bool onPage();                         // Search All is the page shown
void tick(double now);                 // UI fiber: its hotkey
void invalidate();                     // the menu changed (a reload of the data files): index it again
}  // namespace search

// ============================================================================================
//  features on the engine (no hook types in their API)
// ============================================================================================
namespace bodyguards {
int buildMenu();
void tick(double now);
bool isBodyguard(const engine::Handle& e);
void spawnSquad(int n);
void dismissAll();
void logState();
void logEsp();           // lab bg esp: ESP ped flags and side/group, to explain auto-attack skips
void labTrace(bool on);  // lab bg trace on|off: what each guard does in a fight, in ViceHook.log
void labInside();        // lab bg inside: one interior probe dump (natives/roof/verdict/hysteresis)
void labStation(int mode = -1, int count = -1);  // lab bg station [wait|patrol|off] [N]; -1: dump only
void labArm();                                   // lab bg arm: selected set and what each guard actually has
void labRearm();                                 // lab bg rearm: queue a re-arm of every guard
void labPath();                                  // lab bg path: climb/vault state and raw shape-test cells
void labClimb(const std::string& mode, int drop);  // lab bg climb on|off|drop N
  // lab: each guard's group, relationship, distance, combat state
}  // namespace bodyguards
namespace peds {
std::string nameOf(uint64_t key);  // model name if it's in the lists, else "0x..."
}  // namespace peds
// Weapons > Aim Assist (aimassist.cpp, 0.12.1, from selebate's pull request #29): shots go to the person nearest the
// crosshair inside a circle around it (silent aim), with target filters and a line-of-sight check.
namespace aimassist {
int buildMenu();   // linked from Weapons
void tick(double now);
void draw();
void off();        // Turn Everything Off, Unload, Reset Kerosene: Mode back to Off
void testSet(int mode, int part, int filter, int fov, int maxDist, int damage, bool los);  // the simulator
uint64_t testLocked();   // the locked ped's reference (first half), 0 for none
int testInFlight();
}  // namespace aimassist
// Whether these hook-side features have the camera or the player now (their whole API is in kerosene.h).
namespace freecam { bool active(); }
namespace noclip { bool active(); }
namespace spooner { bool active(); }
// Speedometer: the speed of the vehicle you're in, on screen (speedometer.cpp).
namespace speedometer {
void load();       // settings.ini: speedo_on, speedo_units, speedo_pos
int buildMenu();   // linked from Vehicle
void tick(double now);
void draw();
bool enabled();
}  // namespace speedometer
// Visuals: ped and vehicle ESP, waypoint marker, crosshair, radar, info panel (visuals.cpp).
namespace visuals {
// Bodyguards reads the ESP's existing ped snapshot through these plain types (no link header, no hook code).
constexpr int kPedCatGang = 1;  // GANG in visuals.cpp's PedCat enum
struct PedFlags { engine::Handle h; float d; bool hostile, shooting, dead, inVeh; int cat; };
void forPeds(std::function<void(const PedFlags&)> cb);  // nearest first, within vis_ped_dist, at most 64
bool pedEspOn();                                       // vis_ped is enabled
int pedEspRange();                                     // vis_ped_dist
void load();       // settings.ini: vis_*
int buildMenu();
void tick(double now);
void draw();
void reset();      // Turn Everything Off / Unload: every visual off, Hide From Capture off
void dumpMinimap();  // lab mmdump: what Game Minimap Blips sees (every police ped, and the counts) to ViceHook.log
}  // namespace visuals
