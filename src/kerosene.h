// Kerosene - shared declarations for modules that still use the hook directly (core.h + the hook + game).
//
// Layout
//   util.cpp       strings, hashing (joaat, 64-bit model keys), paths, ini files, logging, notifications
//   game.cpp       the game: player, entities, 64-bit model natives, deletion, nearby scan, projection
//   jobs.cpp       a second script fiber that runs slow work (spawning, model loads) off the UI fiber
//   models.cpp     vehicle / ped model lists (data\vehicles.txt, data\peds.txt), validated in game
//   ui.cpp         theme, drawing, menu engine, input, text entry
//   player.cpp     Player
//   vehicles.cpp   Vehicle spawner + Vehicle options
//   metaped.cpp    The live look of a ped (MetaPed): clothes off the ped you control (issue #13)
//   looks.cpp      Character looks: a ped in one of its own model's looks (pull request #26)
//   trackers.cpp   No trackers on spawned vehicles (0.9.2): the tracker part taken off, or a tracker-free preset
//   peds.cpp       Peds: spawner, model changer, story characters (clothing is wardrobe.cpp)
//   npc.cpp        NPC inspector (director mode)
//   mtimers.cpp    Pause Mission Timers (build 1.0.2.1)
//   world.cpp      World, Time & Weather, Mission
//   freecam.cpp    Detached freecam, Ghost observer
//   noclip.cpp     Noclip (on foot and in vehicles)
//   firstperson.cpp First Person: the game's own first-person view (build 1.0.2.1)
//   weapons.cpp    Weapons: loadouts (presets, your own, a builder), give one, ammo, gun modes
//   carry.cpp      Weapon carry classes and limits (build 1.0.2.1)
//   bookmarks.cpp  Coordinate bookmarks, waypoint, undo last teleport
//   locations.cpp  1,400+ named places to teleport to (locations.txt)
//   bodyguards.cpp Bodyguards (on the engine: core.h + engine.h, no hook code)
//   speedometer.cpp Speedometer (on the engine)
//   visuals.cpp    Visuals: ESP, waypoint marker, crosshair, radar, info panel (on the engine)
//   aimassist.cpp  Weapons > Aim Assist: silent aim inside a circle round the crosshair (on the engine; #29)
//   engine_vicehook.cpp  engine.h on ViceHook; builds/ holds per-build numbers (see ENGINE.md)
//   favorites.cpp  Favorites: your own rows and pages of the menu (0.13.0; on the menu engine only)
//   search.cpp     Search All: the whole menu and things by name, as you type (0.13.0; on the menu engine only)
//   weatherfix.cpp Fix Game Weather: the game's own weather on 1.0.2.1 unstuck (0.13.0)
//   workshop.cpp   The Workshop (0.13.5): themes and addons from kerosene.gg (net.cpp, wcrypto.cpp, json.cpp; workshop.h)
//   hud.cpp        HUD widgets (0.13.5): what addons draw on the screen (addon API 1.3), placed in Settings > HUD Widgets
//   pixtex.cpp     pictures from pixels on any ViceHook (0.13.5): from memory, or through PNG files createTexture loads
//   gamefont.cpp   the game's own Pricedown for titles, through ViceHook (0.15.0)
//   input.cpp      addons' hotkeys and input (0.13.5, addon API 1.3): Settings > Hotkeys > Addon Hotkeys, keys, pad, mouse
//   settings.cpp   Menu settings, diagnostics, about
//   main.cpp       DllMain, the two script fibers, the frame loop
#pragma once

#include "core.h"
#include <cstring>
#include <set>
#include <unordered_map>
#include "natives.h"  // ViceHook SDK: includes main.h, types.h, nativecaller.h
#include "../include/kerosene_addon.h"

// Between the hook's types and the engine's: the same bytes, so a straight copy.
static_assert(sizeof(engine::Handle) == sizeof(Entity), "engine::Handle mirrors the hook's entity reference");
inline engine::Handle toHandle(const Entity& e) { return engine::Handle{e.a, e.b}; }
inline Entity toEntity(const engine::Handle& h) {
    Entity e;
    e.a = h.a;
    e.b = h.b;
    return e;
}
inline engine::Vec3 toVec3(const Vector3& v) { return engine::Vec3{v.x, v.y, v.z}; }
inline Vector3 toVector3(const engine::Vec3& v) {
    Vector3 r;
    r.x = v.x;
    r.y = v.y;
    r.z = v.z;
    return r;
}

// ============================================================================================
//  game
// ============================================================================================
namespace game {
Ped me();
int player();
Vehicle vehicle();         // the vehicle the player is using, or none
bool driverSeat();         // sitting in the driver's seat of a vehicle now (not getting in or out)
Entity mover();            // the vehicle when driving, else the player
bool exists(const Entity& e);
bool isPed(const Entity& e);
Vector3 coords(const Entity& e);
float heading(const Entity& e);               // radians in GTA VI
Vector3 offset(const Entity& e, float x, float y, float z);
void teleport(const Entity& e, Vector3 p);
float dist(Vector3 a, Vector3 b);
Vector3 vec(float x, float y, float z);

uint64_t modelOf(const Entity& e);            // full 64-bit key (the SDK wrapper drops the high half)
bool modelIsPed(uint64_t key);
bool modelIsVehicle(uint64_t key);
bool modelIsBoat(uint64_t key);
bool modelValid(uint64_t key);
bool loadModel(uint64_t key, int timeoutMs);  // waits: worker fiber only
void releaseModel(uint64_t key);
bool setPlayerModel(uint64_t key);            // waits: worker fiber only (creates the ped, takes control)
bool restoreOriginal(std::string* why = nullptr);  // waits: back to your story character, from any state (a restart, a reloaded save)
bool restorable();                            // there's a way back to try: you're a model or an NPC, or Kerosene can't tell
bool playAsNpc(const Ped& ped);               // waits: worker fiber only (control into an NPC already in the world)
bool playingAsNpc();                          // you're playing as such an NPC (it's left in the world afterwards)
const char* npcSwitchBlocked();               // why you can't switch into an NPC now; nullptr when you can
int lead();                                   // 1 you're Jason, 0 Lucia, -1 neither (a model, an NPC)
Ped leadPedNow(int lead);                     // that lead's ped in the world now (1 Jason, 0 Lucia); check exists()
int leadOf(const Ped& p);                     // the same for any ped: the lead whose ped it is, -1 neither
bool switchLead(bool toJason, std::string* why = nullptr);  // the character swap: control into the other lead (worker fiber)
int leadOfModel(uint64_t key);                // 1 Jason's own body, 0 Lucia's, -1 neither (0.13.1, #177: "Become Jason" is a swap)
// The lead Kerosene swapped you away from by itself (0.12.0): Match Body puts a woman's look on Lucia and a man's on Jason,
// so wearing one can swap you, and a save made then loads you as the other lead. Kept in state.ini across game runs, and
// dropped as soon as you're that lead again by any way (the story's own switch, a swap, a reloaded save).
int swappedFrom();                            // 1 Jason, 0 Lucia, -1 Kerosene didn't swap you (or you're back)
void noteSwap(int from);                      // Kerosene just swapped you from lead `from` on its own (Match Body)
int homeLead();                               // the lead you'd be without that swap: swappedFrom(), else lead()
int swapBack(std::string* why = nullptr);     // worker fiber: undo that swap. 1 done, 0 nothing to undo, -1 couldn't (why)
const char* npcRefused(const Ped& ped);       // why this ped can't be played as; nullptr when it can
inline constexpr const char* kNpcInScene = "That ped is part of a story scene: Model Changer > Copy Nearest NPC copies them";  // npcRefused's answer for them
// Despawn and spawn a story character again so the ped is built from the wardrobe.
// If you are that character, control, position and seat come back to the new ped.
// Waits: worker fiber only.
bool rebuildStoryCharacter(uint32_t charHash);
bool transformed();                           // you're controlling another ped (a model change, or an NPC you took over)
Ped basePed();                                // your story character, even while you're another ped
uint32_t originalCharacter();                 // its persistent-character hash when known (0 if not)
void transformTick(double now);               // UI fiber, every frame: visibility, hidden original, death

bool deleteEntity(Entity& e);                 // mission entity + DELETE_*; true if it is gone
bool spawnedByKerosene(const Entity& e);      // made by createPed / createVehicle this session (World's Clear Area clears these)
bool streetEntity(const Entity& e);           // the street's own (population types 1-5) or Kerosene's: not a mission's or a scene's
bool createVehicle(uint64_t key, Vector3 pos, float heading, Vehicle* out);  // worker fiber only (waits)
bool createPed(uint64_t key, Vector3 pos, float heading, Ped* out);          // worker fiber only (waits)
bool createHelperPed(uint64_t key, Vector3 pos, float heading, Ped* out);    // the same, addons not told (a ped Kerosene uses and deletes)
bool createObject(uint64_t key, Vector3 pos, Object* out, bool dynamic = false);  // worker fiber only (waits); 0.12.0, Spawn by Hash; dynamic: 0.14.1, vspawn::object
bool groundZ(Vector3 at, float* z);
// What the last aimedPed() probe saw. `how` is the winner: 0 none, 1 free-aim, 2 lock-on, 3 cone.
struct AimInfo {
    BOOL free = FALSE;
    Entity freePed;
    BOOL lock = FALSE;
    Entity lockPed;
    BOOL cone = FALSE;
    Entity conePed;
    Entity nearestPed;
    float nearestDist = 60.f;                  // metres from the camera; cone range until a nearest ped is seen
    float nearestAngle = 0.f;                  // degrees from the camera's forward direction
    Entity ped;                                // the first valid ped in the chain
    int how = 0;
};
Entity aimedEntity();                          // what the player is free-aiming at (any entity)
Entity aimedPed(int* how, bool cone);          // a ped: free aim, then lock-on, then (cone) a narrow cone; #90
const AimInfo& lastAim();                      // diagnostics from the last aimedPed() probe
void trackAim(double now);                     // every frame: remembers the last live ped you aimed at
Ped recentAimedPed(double maxAge);             // the ped you're aiming at, or aimed at within maxAge seconds
std::vector<Ped> nearbyPeds(float radius, int max);
std::vector<Vehicle> nearbyVehicles(float radius, int max);
std::vector<Ped> pedsNear(const Ped& who, int max);           // that ped's own nearby list (not you, no players)
std::vector<Vehicle> vehiclesNear(const Ped& who, int max);   // the vehicles in that ped's nearby list (not yours)

// Camera maths. Rotation units of the camera natives are found out in game (see game.cpp).
bool worldToScreen(Vector3 w, float* sx, float* sy);
bool rotIsDegrees();                           // best current knowledge
bool rotUnitsKnown();                          // learnRotationUnits has decided (until then rotIsDegrees guesses degrees)
void learnRotationUnits();                     // call each frame while the gameplay camera renders
Vector3 rotToDir(Vector3 rot);                 // forward vector of a camera rotation (order 2)

bool nativeOk(uint64_t id);                    // nativeExists, cached
void giveWeaponSet(const Ped& p, int index);   // the game's cheat loadouts (synchronous)
extern const char* const kWeaponSetNames[];
extern const int kWeaponSetCount;
}  // namespace game

// ============================================================================================
//  feature modules: each builds its menu and runs per-frame work
// ============================================================================================
// Story-mode training levels, per-character locks, and menu. Runs on the UI fiber.
namespace trainingMenu {
int buildMenu();
void tick(double now);
void reset(bool saveFile = true);  // false: the locks off here only (Reset Kerosene backs up training.ini as it was)
}
// Criminal Profile (criminal.cpp, 0.10.1, lixiangwuxian #35 and Gamen0ut #55): Jason's and Lucia's profile and score, with
// a lock. UI fiber (criminal::tick from the main loop).
namespace criminal {
bool supported();
std::string current(int who);   // 0 Jason, 1 Lucia: "Professional (0)", "" when unsupported
void tick(double now);
int buildMenu();
}  // namespace criminal
// Relationship (relationship.cpp, 0.10.1, Gamen0ut #57): Jason and Lucia's relationship, 0 to 100, with a lock. UI fiber.
namespace relation {
bool supported();       // can be set (game build 1.0.2.1, MSVC build)
float current();        // the game's value, -1 when it can't be read
std::string status();   // "69 (the story allows 22 to 69)"
void tick(double now);
int buildMenu();
}  // namespace relation
namespace player {
struct State {
    bool god = false, invisible = false, freeze = false, policeIgnore = false, everyoneIgnore = false;
    bool neverWanted = false, noRagdoll = false, stamina = false, focus = false;  // focus: Unlimited Focus (0.10.1)
    bool noVehicleEjection = false;  // never knocked off a motorcycle or bicycle (0.12.1, #161)
    bool neverHungry = false;
    bool regen = false;  // Fast Health Regeneration (0.11.0)
    bool infiniteConsumables = false;  // Zombix, Adrenaline, cigarettes, cigars and vapes put back after each use (0.14.2, #236)
    bool superJump = false, jumpForward = false;  // Super Jump, and at 45 degrees the way you're heading (0.11.0)
    float jumpHeight = 5.0f;                      // metres a super jump reaches
    bool explosiveLanding = false;                // a super jump lands with a blast, bigger the higher it's set (0.12.1, #138)
    float runSpeed = 1.0f;
    bool indoorSprint = false;
    int wanted = 0;
};
void initIndoorSprint(HMODULE module);
void runBoost(const Ped& p, float mult, float dt);  // Run Speed, every frame (dt: seconds since the last call)
State& state();
bool isRidingBike(const Ped& p);  // includes bikes recognized by model when the native misses a seat
void applyOffs(const State& before);  // switch off, once, what was on in `before` but is off now
bool walletRecord(uint64_t guid[2], uint32_t* qty);  // story wallet (read only): its GUID and the cash it holds
int buildMenu(int wardrobeM, int modelChangerM, int animsM);  // the Player page; the other three are built first and linked from it
void tick(double now);
void reset();
// 0.15.0, for the values addons set (undo_values.inl): is a setting of the player's own on for this ped? 0 no, 1 yes, 2 yes, and
// it has written the game's number itself.
int hasSpeed(const Ped& p);  // Run Speed, Sprint Indoors
int hasRider(const Ped& p);  // No Vehicle Ejection
// 0.13.1 (#177): into lead `want` (1 Jason, 0 Lucia) for real: from a model or an NPC back to your story character first,
// then the character swap. Worker fiber. 1 swapped (or brought back into them), 0 you're them already, -1 couldn't (why).
int swapTo(int want, std::string* why = nullptr);
void clearWanted();  // Clear Wanted Level: the stars, then the heat (UI fiber; it says how it went)
void swapNotify(int want, int result, const std::string& why);  // what that swap says: done, already, or why not
}  // namespace player
// Story-mode cash through the game's own inventory code (wallet.cpp). Build 1.0.2.1 only: every call is
// signature-checked and guarded, and a fault switches it off for the session.
namespace wallet {
enum class Result { Ok, Unsupported, NoPlayer, NotReady, NoCashItem, Invalid, AtLimit, Faulted, NoOwnWallet, Refused, Unconfirmed, AccountFull, WouldLower, Emptied };
enum class Bucket { Wallet, Bank, Stash };  // the game's three money containers; BuckMe is one of Bank / Stash (research\cash\NOTES.md)
constexpr int64_t kBuckMeCap = 999999999;  // the most Kerosene puts in BuckMe (VISE's cap); the game's own account limit, which grows with the story, applies first
constexpr int64_t kWalletCap = 20000;       // pocket cash is capped by the game at $20,000 per character; above it, shops reject purchases
const char* text(Result r);
bool supported(std::string* why = nullptr);
Result readBucket(Bucket bucket, int64_t* quantity, int* stacks = nullptr);  // the first stack's quantity (BuckMe = the first Bank stack) and how many stacks there are
Result balances(int64_t out[4]);  // the game's own getters: cash, bank, stash, total (for diagnosis)
Result read(int64_t* cash);                                              // the game's own cash getter
// Wallet: capped at kWalletCap (a larger amount is cut to it). Bank: the game's whole bank balance, up to kBuckMeCap; Set lowers other bank
// stacks (savings) if needed. Stash: the item's own quantity. These write the number: for BuckMe that only changes what the game shows, and
// the game refuses bank transactions until a reload, so the menu pays BuckMe in with creditBank / topUpBank instead (lab only here).
Result add(int64_t amount, int64_t* before = nullptr, int64_t* after = nullptr, Bucket bucket = Bucket::Wallet);  // amount > 0
Result set(int64_t value, int64_t* before = nullptr, int64_t* after = nullptr, Bucket bucket = Bucket::Wallet);   // value >= 1 (an emptied item may be removed)
// The cash of the character you control, in its own inventory (0.10.1): the game pays it in, as when the story pays you, so it
// works from $0 and for an NPC or model you're playing as that has a wallet of its own. Up to kWalletCap.
bool creditSupported(std::string* why = nullptr);
Result cashOf(const Ped& who, int64_t* cash);                                          // who: the ped you control
Result credit(const Ped& who, int64_t amount, int64_t* before = nullptr, int64_t* after = nullptr);  // worker fiber (waits for the game)
// BuckMe, paid in by the game's own transaction, as a deposit (0.12.0, issue #53; realKarasu's #98 with Storm's #125), so it can be
// spent, withdrawn and moved to family savings. Your story character's account (never a model's); the game's account limit, which
// grows with the story, applies (AccountFull, or less than asked). before / after: the game's bank balance. Worker fiber.
bool bankCreditSupported(std::string* why = nullptr);
Result creditBank(int64_t amount, int64_t* before = nullptr, int64_t* after = nullptr);
Result topUpBank(int64_t target, int64_t* before = nullptr, int64_t* after = nullptr);  // up to target, never down (WouldLower)
// A batch of items through the game's own transaction builder, the way a shop books a purchase (Wardrobe > Add All to
// Wardrobe; wallet.cpp addItems). 0 committed, 1 not ready, 2 no transaction, 3 nothing to commit, 4 fault.
int addItems(const Ped& who, const uint32_t* items, int count, int* kept, int* refused, bool quiet = false);
// 0.15.5: how many pieces of clothing are owned, both leads' together, and how many the game has room for (5,700 as it comes).
// It drops what goes over that without a word. False: can't be read on this build.
bool clothingRoom(int* used, int* most);
// 0.13.0 (weapon customization): one item into a slot of one owned item, through the same transaction: of the slots the
// game's own slot search offers for it, the one whose owner is `parent` (a gun's GUID) and, when given, of type `slot`.
// Each slot offered is logged ("wallet: slot"). 0 committed; 5 no such slot offered (*offered: how many were); the rest
// as addItems (-3 the simulator, -1 the build check or a fault, -2 no inventory, 1 not ready, 2 no transaction, 3 not
// committed, 4 a fault inside).
int addItemTo(const Ped& who, uint32_t item, const uint64_t parent[2], uint32_t slot, int* offered = nullptr);
// The game's add-item request with the parent and slot named (Maxello1's pull request #122, the Stash Bag example): the
// engine builds and submits its own transaction, with its own item and destination checks, under the inventory lock.
// 0 queued; 1 refused; -1 not this build / unavailable; -3 the simulator; 4 a fault inside.
int addItemAt(const Ped& who, uint32_t item, const uint64_t parent[2], uint32_t slot, int quantity = 1);
// One record of theirs, by its GUID, out of the inventory the way the game itself drops a replaced tattoo. 0: queued.
int removeItemAt(const Ped& who, uint32_t item, const uint64_t guid[2]);
// 0.13.0: the owners the game's slot search offers for `item` in slots of type `slot` (0: any), as the inventory records
// write their GUIDs, and how many more each takes. How many were written (up to max); -1 not usable here.
struct SlotOwner { uint64_t guid[2]; uint32_t slot; int64_t fits; };
int slotOwners(const Ped& who, uint32_t item, uint32_t slot, SlotOwner* out, int max);
}  // namespace wallet
// Vehicle mod parts read through the game's own code (vehmods.cpp): research for the lab command `vmod`.
namespace vmods {
struct Info { uint64_t entity = 0, vehicle = 0; uint32_t ecs = 0; uint64_t comp = 0, compC1E = 0; };
uint32_t vehicleEcs(const Entity& veh);                         // fresh vehicle ID only, zero if unavailable
bool inspect(const Entity& veh, Info* out);                       // false off build 1.0.2.1
bool slot(const Info& info, uint32_t slotHash, uint32_t* out);    // the item fitted in a slot (0: none); false without a mod component
uint32_t kit(const Info& info);                                   // its mod kit (fittedModKitHash), 0 if unknown
uint32_t preset(const Info& info);                                // the preset the game put on it last, 0 none or unknown
struct Part { uint64_t def = 0; uint32_t hash = 0; };             // a fitted item: the game's item def and its hash
bool parts(const Info& info, std::vector<Part>* out);             // the parts fitted now (false: can't be read)
bool addPart(const Info& info, uint64_t def);                     // the game's own add, no kit check (1.0.2.1 only)
bool addAlone(const Info& info, uint64_t def);                    // 0.15.5: that part alone, without what it brings along
// 0.15.5, for the Mod Shop's setups (vehshop_setups.h): a car's parts as the game works on them, as item definitions: on the
// car, waiting to go on and waiting to come off (it goes through both queues at its next update).
struct Fitting { std::vector<uint64_t> fitted, adding, leaving; };
bool fitting(const Info& info, Fitting* out);
// 0.15.5: what an item's data says about it: a setup's parts, and a part's relations as (kind, item or slot).
using Related = std::vector<std::pair<uint32_t, uint32_t>>;
bool itemData(uint64_t def, uint32_t hash, std::vector<uint32_t>* parts, Related* related);
// The slots a car has, and the parts it accepts in one (issue #128): the game's own lists (1.0.2.1 only; false: unreadable).
bool slotList(const Info& info, std::vector<uint32_t>* out);
bool slotParts(const Info& info, uint32_t slotHash, std::vector<uint32_t>* out);
// Every mod item of the game's catalog (0.11.1, the Mod Shop's Every Part in the Game): its hash, its definition and the
// slot its meta names (0 when it has none). Read once, under SEH; false: unreadable (off build 1.0.2.1).
// setup (0.15.5): the game takes it apart and fits its parts (vehshop_setups.h).
struct CatalogItem { uint32_t hash = 0, slot = 0; uint64_t def = 0; bool setup = false; };
bool catalog(std::vector<CatalogItem>* out);
uint64_t catalogAt();  // 0.15.5: changes when the game has moved its item data, and with it every definition (0: unreadable)
// The simulator's stand-in for a car's mod component (tests/sim; not in the game build): off until a test turns it on.
void simReset(bool on, uint32_t kit);
void simSlot(uint32_t slot, const std::vector<uint32_t>& parts);  // the parts the game lists for a slot
bool simListed(uint32_t item);                                     // a part some slot lists (the fit native takes it)
void simCatalogItem(uint32_t hash, uint32_t slot);
void simHooks(void (*add)(uint64_t car, uint32_t item), std::vector<uint32_t> (*fitted)(uint64_t car));
void simItemData(uint32_t hash, bool setup, const std::vector<uint32_t>& parts, const Related& related);
void simQueues(void (*addAlone)(uint64_t car, uint32_t item),
               void (*queues)(uint64_t car, std::vector<uint32_t>* adding, std::vector<uint32_t>* leaving));
// The item definitions with these hashes, from the game's mod item catalog (0 where none; false: unreadable).
bool findItems(const uint32_t* hashes, int n, uint64_t* out);
// The game's paint items (0.10.2, PR #23 by Marek-Codex): every mod item of the item database that is a paint, with
// the slot it goes in and its colour, read once from the game (1.0.2.1 only; empty elsewhere or if it can't be read).
struct PaintItem { uint32_t item = 0, slot = 0; uint8_t r = 0, g = 0, b = 0; };
const std::vector<PaintItem>& paints();
const PaintItem* nearestPaint(uint32_t slotHash, int r, int g, int b);  // the closest colour for that slot, or null
// The colour the game gives an item (its paint RGB native, 0xCC9674C536710C5C): false when it has none (not a colour).
bool itemColour(uint32_t item, uint8_t* r, uint8_t* g, uint8_t* b);
}  // namespace vmods
// Vehicle Mods (vehcustom.cpp, 0.10.2): live custom paint and nitrous through the game's own mod items.
namespace vcustom {
int buildMenu(const std::function<void(ui::Menu&)>& afterPaint = {});  // Vehicle Modifications; afterPaint adds rows after Paint
void tick(double now);
}  // namespace vcustom
// Mod Shop and Wheels & Tires (vehshop.cpp, 0.11.1, from Gamen0ut's #133): every slot of the vehicle you're in, every part
// the game lists for it, its other kits' parts and every part in the game; names from data\vehicle_parts.txt.
// The Extras tab of Mod Shop Anywhere (modshop_extras.h lists its files)
namespace modshopExtras {
bool partsFor(void* ctx, void (*game)(void*));
bool texts(void* ctx, void (*game)(void*));
void open(const Vehicle& car);
void close();
void tick();
}  // namespace modshopExtras
namespace vshop {
int buildMenu();   // Vehicle > Mod Shop
int wheelsMenu();  // Vehicle > Wheels & Tires
void tick(double now);
std::string slotName(uint32_t slot);
std::string partName(uint32_t item);
struct Kit { uint32_t kit = 0; std::string name; std::vector<uint32_t> presets; };
const std::vector<Kit>& kitsOf(const std::string& model);  // a model's mod kits (its own first) and their presets
std::vector<uint32_t> knownSlots();                        // every slot vehicle_parts.txt names
int64_t readSlot(const Vehicle& v, uint32_t slot);         // the item in a slot (0 empty, -1 unknown)
// The mod shop's fit: what's in the slot off, the item on (0: just off), checked 0.4 s later; anyPart: the game's add
// routine first (no kit check), as a part the car's kit doesn't list needs. Fits between beginBatch and endBatch are
// counted together ("Full Upgrade: 9 of 9 parts on").
void fit(const Vehicle& v, uint32_t slot, uint32_t item, bool anyPart);
bool upgradePlan(const Vehicle& v, int goal, std::map<uint32_t, uint32_t>* out);  // a full upgrade's parts by slot, for a vperf::Goal
std::map<uint32_t, uint32_t> stockParts(const Vehicle& v, bool upgrades);  // what the slots Kerosene changed held before; upgrades: only a full upgrade's slots
size_t partsSignature(const Vehicle& v);  // changes whenever a part goes on or off
// Parts on (0: the slot emptied), without a word; how many. `refused`: the slots that didn't take theirs.
int putParts(const Vehicle& v, const std::map<uint32_t, uint32_t>& parts, std::vector<uint32_t>* refused);
void beginBatch(const std::string& what);  // "": they're checked, and nothing is said (0.15.5)
void endBatch();
// Saved Vehicles (0.15.5): every one of these slots as it was saved (0: empty), as Back to Stock does it: each part by itself,
// and looked at again. Nothing is said. 1: asked for, and `changing` until it's done. 0: this car's parts can't be read
// that way (another game build), nothing was asked for. -1: the game's part list is still being read, try again next frame.
int putBack(const Vehicle& v, const std::vector<std::pair<uint32_t, uint32_t>>& slots, const std::string& name);
bool changing(const Vehicle& v);  // a part or a setup of its is still going on, or isn't checked yet
void forgetCar();  // read the car's mod component again (after a preset changed its kit)
// Spawn by Hash (0.12.0): a part by its item hash.
uint32_t slotOf(uint32_t item);  // the slot the game puts it in (0: not a mod part, or unknown off build 1.0.2.1)
bool named(uint32_t item);       // vehicle_parts.txt names it
int fitByHash(uint32_t item);    // onto the vehicle you're in: 1 fitted (checked 0.4 s later), 0 not a part, -1 not in a vehicle
std::vector<std::pair<uint32_t, std::string>> findParts(const std::string& text, size_t most);  // by name: every word
}  // namespace vshop
// The game's own rating of the car you're in, and the parts that rate best together (vehperf.cpp).
namespace vperf {
struct Rating {
    float overall = 0, speed = 0, handling = 0, acceleration = 0, brakes = 0;  // the game's scale, about 0 to 1000
    float durability = 0;                                                      // the same for both, 0 to 1000 as the others
    float top = 0, corner = 0, zeroTo = 0, brake = 0, quarter = 0, quarterSpeed = 0, grip = 0;  // m/s and seconds
};
struct Ratings { Rating road, dirt; };  // on asphalt and off it
// The car as it is now: called every frame until true, the first time with FRESH (one car at a time, script fiber).
bool rate(const Vehicle& v, bool fresh, Rating* out, bool dirt = false);
bool rate(const Vehicle& v, bool fresh, Ratings* out);  // one after the other
bool same(const Rating& a, const Rating& b);
void tick(double now);
void want();                   // a rating of the car you're in, for the next half second
bool ready(const Vehicle& v);  // it's there, for the parts the car has now
// The slots and parts with a measured effect, and which of FROM to put in each slot (IN: the part there now) for the best rating.
struct Choice { uint32_t slot = 0, in = 0; std::vector<uint32_t> from; };
const std::vector<uint32_t>& slots();
bool measured(uint32_t item);
std::vector<uint32_t> partsOf(uint32_t slot);
enum class Goal { Both, Road, Dirt };  // rate best on asphalt and off it together, or on one of them
std::map<uint32_t, uint32_t> allround(const std::vector<Choice>& choices, Goal goal);
}  // namespace vperf
// Saved Vehicles (vehsaved.cpp, 0.11.1): the vehicle you're in, 1:1 (model, kit, every slot's part, every part fitted),
// in Kerosene\vehicles_saved.ini; 10 slots, 10 more at a time up to 200.
namespace vsaved {
int buildMenu();
std::string usedText();  // "3 / 10"
}  // namespace vsaved
// Vehicle presets (vehpresets.cpp, 0.9.2): a police / taxi / news car is the plain model with one of the game's
// police (taxi, news) presets applied, which puts it on that kit with its parts and livery.
namespace vpresets {
struct Setup {
    std::string name;                 // what the menu calls it ("Police Lowline")
    uint32_t preset = 0;              // the preset to apply
    std::vector<uint32_t> presets;    // or the next of these each spawn (a model's police presets, or a captured car's kit)
    std::vector<uint32_t> items;      // a captured car's parts: the one of `presets` that gives these is used
    bool empty() const { return !preset && presets.empty(); }
};
bool supported();
std::vector<uint32_t> possible(const Vehicle& v);   // the presets of the car's current kit
std::vector<uint32_t> items(const Vehicle& v);      // the parts fitted now
bool unmoddable(const Vehicle& v);                  // it can't hold parts: the fit, remove and preset natives would fault on it
bool apply(const Vehicle& v, uint32_t preset);
bool bodyless(uint32_t preset);                     // a police preset whose part list leaves the body out (0.10.0)
// apply(), and for a bodyless preset put back the parts it took off (the body): worker fiber (waits a few frames)
bool applyKeepingBody(const Vehicle& v, uint32_t preset);
uint32_t kitOf(const Vehicle& v);                   // its mod kit (logs), 0 if unknown
uint32_t matchParts(const Vehicle& v, const std::vector<uint32_t>& candidates, const std::vector<uint32_t>& parts);  // applies each in turn
std::string encode(const Setup& s);                 // vehicles.txt's 4th column
Setup decode(const std::string& text);
}  // namespace vpresets
// No trackers on spawned vehicles (trackers.cpp, 0.9.2): a tracker is a part from the car's factory preset. Every
// vehicle Kerosene makes is watched: the tracker is taken off with the game's own remove-part native and checked; a
// plain spawn that keeps it is put on one of its model's tracker-free presets. Non-blocking: UI fiber (vehicles::tick).
// Remove All Ammo / Refill All Ammo through the game's ammo records (ammo.cpp, 0.12.1, from Gamen0ut's #120 for #115):
// every gun the player carries to 0 / 0. Build 1.0.2.1 only; the first use searches for the weapon pool (worker fiber,
// a few seconds), later ones walk the pool found. The natives can't fill an emptied record again, so Refill All Ammo,
// Infinite Ammo and a give with full ammo fill the emptied ones through their records (refillAll / topUp: no search).
namespace ammo {
void removeAll();                          // UI fiber: a job that empties every gun you carry, and says how many
int refillAll();                           // the guns Remove All Ammo emptied, to full; how many. Any fiber
void topUp(const Ped& p, uint32_t weapon);  // that one, if Remove All Ammo emptied it and p is you. Any fiber
struct Held { uint32_t weapon; int magazine, rounds, total; };
std::vector<Held> held(const Ped& p);       // 0.15.0: the weapons on p's body, with those that ViceHook's pedAmmo misses. Build 1.0.2.1; else none
bool setHeld(const Ped& p, uint32_t weapon, int rounds, int total);
}  // namespace ammo
// Heat (heat.cpp, 0.11.0, from Gamen0ut's #62): the police search after a chase, in the police records in memory. The
// first option looks for the records on the worker fiber (a few seconds); the ones found are kept while they hold a
// heat, so the icon switches after it act at once. Game build 1.0.2.1 only. UI fiber.
namespace heat {
void clearHeat();            // the red stars: every record's heat level to 0 ("Heat cleared")
// UI fiber (0.14.2, #368): the same without waiting: done(cleared, top, final) when the search (a thread) ends. Not final:
// none found yet, and another search follows (retries of them, kRetry apart). cleared -1: not 1.0.2.1 (done at once).
void clearAsync(std::function<void(int cleared, int top, bool final)> done, int retries);
void clearIdentification();  // the clothing, appearance and vehicle icons off
std::string levelText();     // the highest heat level in the records found ("-" none, "..." while looking)
bool* outfitIcon();          // the icon switches: off erases that part of the description (saved), on writes it back
bool* faceIcon();
bool* carIcon();
void iconsChanged();
// Cops Forget: the same switches off, silently. False: no heat now, or this ViceHook has no police fields (no search is made).
bool hideKnown(bool face, bool outfit, bool car);
void tick(double now);
#if !(defined(_WIN32) && defined(_MSC_VER))
void setTestMemory(const void* p, size_t n);  // simulator only: the memory the search goes through
#endif
}  // namespace heat
namespace vtrackers {
struct Look { bool known = false, fromItems = false; uint32_t item = 0; };  // known: the slot could be read (or a tracker was seen); item: 0 none
Look look(const Vehicle& v);
// fixedVersion: a police / captured version (its preset is kept: only the remove call). loud: notify how it went.
void watch(const Vehicle& v, bool fixedVersion, const std::string& label = std::string(), bool loud = false);
void tick(double now);
bool& enabled();                          // Vehicle Spawner > No Trackers (on by default)
std::string status(const Vehicle& v);     // "None", "Fitted", "?" (can't be read), "" (no vehicle)
bool presetHasTracker(uint32_t preset);
}  // namespace vtrackers
// No Key Needed (nokey.cpp, 0.10.1, Gamen0ut #54): spawned cars start without the Key Cloner (lock state 1, immobilizer
// bits cleared). UI fiber only (vehicles::tick, menu actions).
namespace vnokey {
bool supported();
bool unlock(const Vehicle& v);      // the car you're in, now (Vehicle > Fuel & Keys > Unlock (No Key))
void watch(const Vehicle& v);       // a new spawn: unlocked on the next tick, again 1 s and 4 s later
void tick(double now);
bool& enabled();                    // Vehicle Spawner > No Key Needed (on by default)
}  // namespace vnokey
// Fuel (fuel.cpp, 0.10.1, Gamen0ut #54): Refuel and Infinite Fuel for the vehicle you're in. UI fiber only.
namespace vfuel {
bool supported();
bool read(const Vehicle& v, float* capacity, float* level);
std::string status(const Vehicle& v);  // "73%", "?" (can't read), "" (no vehicle)
bool refuel(const Vehicle& v);
bool& infinite();                      // Vehicle > Fuel & Keys > Infinite Fuel
void tick(double now);
}  // namespace vfuel
// Police Siren (siren.cpp, 0.11.0, from Gamen0ut's #70; Vehicle > Vehicle Modifications): the four parts every police
// car's siren comes with, put on any car or motorbike with the game's own add routine; the horn then runs it, as in a
// police car. Build 1.0.2.1 only.
namespace siren {
bool supported();
void add(const Vehicle& v);     // posts a worker job: finds the parts once a session, adds the missing ones, tells you
void remove(const Vehicle& v);  // the same: takes them off, and puts back what they had replaced
void tick(double now, const Vehicle& v);  // traffic stops for the car you drive while its siren is on
void trafficOff();  // and for the car you're in not again before its siren has been off
}  // namespace siren
// KERO Radio (keroradio.cpp, 0.15.0): the songs in mods\Kerosene\radio as a station of the car's radio.
namespace keroradio {
int buildMenu();
void read(const util::Ini& ini);
void write(util::Ini& ini);
void tick(double now);
void off();        // Unload Kerosene
void switchOff();  // Turn Everything Off, Reset Kerosene: its switch too
}  // namespace keroradio
// Auto Drive (autodrive.cpp, 0.11.0, from akarakalp's #94): the vehicle you drive takes you to the waypoint, a saved
// location or a named place, or cruises around (Vehicle > Auto Drive).
namespace vautodrive {
int buildMenu();
void start();  // to the waypoint
void stop();
void reset();  // Turn Everything Off, Unload: stopped, quietly
void toggle();
bool active();
void tick(double now);  // UI fiber, every frame: the hotkey, and stops it on arrival or when you take over
}  // namespace vautodrive
namespace vehicles {
void letGo(const Vehicle& v);  // 0.15.5: the spawner forgets this one: it's never deleted to make room again
int buildSpawner();
int buildOptions();
void tick(double now);
void reset();  // Turn Everything Off, Reset Kerosene, Unload Kerosene (0.14.1): Indestructible, Auto Repair, Engine Power and Top Speed Boost off, the car given back
std::string placementProbe(const std::string& model);  // lab vplace: model dimensions, the nearest road node, the spot a spawn would take
// Spawns a model as the Spawner does (its rules: Despawn Previous, Spawn Inside, No Trackers...), its version (setup:
// vehicles.txt's 4th column) on, then `then` on the new vehicle, on the worker fiber (Saved Vehicles, 0.11.1).
void spawnWith(uint64_t key, const std::string& label, const std::string& setup, std::function<void(const Vehicle&)> then);
int hasTopSpeed(const Vehicle& v);    // 0.15.0: Top Speed Boost, as player::hasSpeed
const std::string& plate();             // My License Plate (0.15.0): "" for none
bool setPlate(const std::string& typed);  // false: not 1 to 8 letters, numbers and spaces
uint32_t presetOf(const Vehicle& v);  // the preset Kerosene put on a vehicle (0: none it knows of)
bool drivetrainSupported(uint64_t model);  // a road vehicle: no boat, aircraft or trailer
void spawnKey(uint64_t key, const std::string& label);  // Spawn by Hash (0.12.0): as the Spawner spawns (its rules)
float baseHeight(const Entity& v);  // its origin's height above its wheels' base (the model's own size; 1 m when unknown)
void bodyBounds(const Vehicle& v, Vector3& lo, Vector3& hi);  // cached model-space box, typical car on failure
}  // namespace vehicles
// Handling Tuner (tuner.cpp, 0.15.0): how the car you drive handles, kept per model. UI fiber.
namespace vtuner {
int buildMenu();
void tick(double now, const Vehicle& v, bool road);  // road: a vehicle that drives on the ground
float grip(const Vehicle& v);  // above 1: the downforce it wants (vehicles.cpp)
std::string status();          // "Drift", "" for stock
void off();                    // for now; save() keeps it so
void save();
}  // namespace vtuner
// Take Screenshot (shots.cpp, 0.15.0, #305). UI fiber.
namespace shots { void rows(ui::Menu& m); void tick(double now); void stop(); }
namespace peds {
int buildMenu();      // Player > Model Changer (0.11.0; the Peds page before)
int spawnerMenu();    // Spawner > Ped Spawner (after buildMenu)
void tick(double now);  // UI fiber: the Restore Original Character hotkey, Phone Guard and the model notice (#41)
void spawnNamed(const std::string& nameOrKey);  // the Ped Spawner path: model name or 0x key
void spawnKey(uint64_t key, const std::string& label);   // Spawn by Hash (0.12.0): in front of you, as the Ped Spawner does
void becomeKey(uint64_t key, const std::string& label);  // Spawn by Hash: Model Changer's way (Wear Their Look or Become Them)
// The same ped in another outfit: the model whose name differs only in its trailing number
// (a_m_m_beach_00 -> a_m_m_beach_01). dir +1 / -1. Only models the game accepts are returned.
bool outfitVariant(uint64_t key, int dir, uint64_t* out, std::string* outName);
std::string nameOf(uint64_t key);  // model name if it's in the lists, else "0x..."
void playAs(const Ped& ped);       // Play as this NPC (a job): says why not, or who you are now
bool isLookSaved(uint64_t model, int index);     // Saved Character Looks (0.10.1, woxa99's pull request #20)
void toggleSavedLook(uint64_t model, int index); // star or unstar look `index` of a model (saved_character_looks.ini)
Ped clothingCandidate();                         // Select Nearest Ped: the person you face within 10 m, else the nearest within 40 m
}  // namespace peds
// The ped you become fights like your story character (asplayer.cpp, 0.11.0): its side, interaction personality, health
// and weapons go with control, and come back to an NPC you borrowed when control leaves it.
namespace asplayer {
struct Snapshot {
    bool valid = false;
    Ped from;
    uint32_t group = 0, home = 0, personality = 0, brawl = 0;
    int maxHealth = 0, health = 0;
    int ranks[16] = {};  // ePedAttribute ranks (asplayer.cpp kRanks)
    std::vector<uint32_t> weapons;
};
Snapshot capture(const Ped& you);                                        // before control moves
void apply(const Ped& np, const Snapshot& s, bool borrowed, bool animal);  // worker fiber, after
void keepOwn(const Ped& p);                                              // an NPC about to be borrowed: what is its own
void release(const Ped& p);                                              // control left a borrowed NPC
std::string compare();                                                   // the check: you now against the story character
bool* enabled();                                                         // Fight Like Your Character (Model Changer)
bool* copyFlags();                                                       // Copy Flags (EXP)
}  // namespace asplayer
namespace metaped { struct Worn; struct PieceKey; }  // below (the restore failsafe's declarations name them first)
// Wear Their Look (wearlook.cpp, 0.11.0): Jason or Lucia in another character's look, staying themselves to the game
// (missions, phone, shops, money); kept on by a watcher that puts it back when the game dresses them again.
namespace wearlook {
int* mode();                                          // Model Changer's choice: 0 Wear Their Look, 1 Become Them
bool* keep();                                         // Keep It On (the watcher)
void saveSettings();
bool active();                                        // the character you are wears a look now
std::string status();                                 // "Jason as Cal", "Lucia as herself"...
uint64_t model();                                     // the model whose look your story character wears (0 none)
int look();
bool* match();                                        // Match Body: a woman's look on Lucia, a man's on Jason (switching first)
char bodyOf(uint64_t model);                          // the model's body: m, f, M / F (XXL), b (bodybuilder), k, i (child); 0 unknown
char bodyData(const std::string& name, int* scale);   // 0.15.5: only what the game's data says of that model (its size x 1000 too), never a guess; 0 nothing
bool leftAlone(const Ped& p);                         // 0.15.5: p is a lead showing the look of someone whose clothes are never changed
bool ownLookFirst(const Ped& p);                      // 0.15.5, worker fiber: such a lead, that look switched off: their own model's look first
int start(uint64_t model, int index, std::string* why);   // worker fiber; 1 worn, 0 can't be worn (why: become it instead),
                                                          // -1 refused and said why (the switch to the right lead failed)
void nextLook(int dir);
void revert();
bool swapBackSaying();                                // worker: back into the lead Match Body swapped you from (0.12.0); false: the game refused now
bool anyOn();                                         // a look is saved on for Jason or Lucia (it comes back after a load)
bool anyWorn();                                       // Jason or Lucia has worn a look (the way-back guard watches them)
void hold(bool on);                                   // Tattoo Anywhere has your clothes off: neither the watcher nor the guard acts meanwhile
void chose(const Ped& p);                                    // worker: an outfit went on p: its pieces are never the look's to take off
int takeOff(std::string* who = nullptr, bool forOutfit = false);  // worker fiber: Restore Original Character's part: 0 nothing to do,
                                                                // 1 done, -1 failed; forOutfit: only the look off (an outfit goes on next)
void again();
void tick(double now);
void testReset();
// The restore failsafe's side (failsafe.cpp, 0.12.0).
int lookLeft(const Ped& p);                           // 1: a look (or a piece of the last one) is on p, 0 none, -1 not Jason or Lucia
void standDown();                                     // both leads' looks off and the guard's pause and counts cleared (a restore runs)
int onMask();                                         // 0.13.1: the leads with a look saved on: bit 0 Lucia, bit 1 Jason
void resume(int mask);                                // 0.13.1: those looks on again after a repair (the watcher puts them back)
void adopt(int w, const std::vector<metaped::Worn>& pieces);  // lead w (1 Jason, 0 Lucia) is this now: their clean state (_before, _self)
// 0.13.1: the Wardrobe changes a look (worker fiber): kept with it and put back on whenever it goes on again.
void pieceOn(const Ped& p, const metaped::Worn& piece);       // a piece put on p over their look (item: the one picked; key: as it went on)
void pieceOff(const Ped& p, uint32_t item);                   // a piece taken off p (one put on over the look, or the look's own)
void tattooOff(const Ped& p, uint32_t item, bool wasOn);      // 0.15.5: a tattoo off lead p for good: off the look when one is on (wasOn), and out of what the way back puts back
bool customized();                                            // the lead you are wears a look you changed
bool lookOn(const Ped& p);                                    // lead p wears a look (0.13.1)
void recordBack(int w);                                       // 0.14.0: lead w's own head and body written back into what the game keeps for them (worker fiber)
bool recordHolds(const Ped& p);                               // 0.14.0: what the game keeps for lead p still holds a look
bool bake(const Ped& p, bool colour = false);                    // worker fiber: a change to the look's clothes was made: the look built again as a whole (false: it didn't hold, the look is back as it was)
bool applying();                                              // the look is being put on now
bool dressAgain(const Ped& p);                                // worker fiber: the look with your changes on again as a whole (Tattoo Anywhere took its clothes off)
void resetLook();                                             // your changes dropped, the look on again as the game makes it (a job)
}  // namespace wearlook
// Playing as an animal (animals.cpp, 0.10.0): attack, jump, call and bird flight for an animal you became (Model Changer or the Ped Spawner).
namespace animals {
void tick(double now);
bool controlling();               // the ped you control is an animal
bool on();                        // Animal Controls switched on
void attack();
void jump();
void sound();
void takeOff();                   // birds: take off, or land when in the air
void becameAnimal(const Ped& me); // worker fiber, after a model change: its animal weapon, a word about water
void rows(ui::Menu& m);           // the Animal Controls rows
}  // namespace animals
namespace npc       { int buildMenu(); void tick(double now); void drawHud(); void reset(); void select(const Ped& p); Ped selected(); void reloadScenarios(); }  // select / selected: the inspector's ped; reloadScenarios: addons came or went
// Weather (weather.cpp, 0.9.2): forced now and persistent; Keep also stops the game's weather update.
namespace weather   { void addItems(int menu); void apply(int i); bool applyName(const std::string& name); void logState(const char* tag); void snowLab(float v); void snowLevelLab(float v); void dumpTypes();
                      void backToNormal(); void reset(); void tick(double now);
                      void unloadNow();  // before a plugin reload: Random Weather's back to the game's own (0.15.5)
                      void settle();     // 0.15.6: no more ticks for now: the game's frozen flag as Keep This Weather has it
                      bool owned();  // 0.13.0: Kerosene's own weather (a pick, Keep or Snow) is in force
                      int hasFrozen();  // 0.15.0, as player::hasSpeed: any weather of Kerosene's
                      void fallenLab(); void fallenSetLab(const std::string& which, const std::string& field, float v);
                      void groundLab(int g); void shutdown();
                      void testFallen(void* items); void testSnowImage(void* image); int testGroundState(); float testSnowLevelNow(); }
// Fix Game Weather (weatherfix.cpp, 0.13.0, EXP): the game's own weather on 1.0.2.1, unstuck (season from the story,
// weather left behind let go, timed weather ending properly). World > Time & Weather > Fix Game Weather.
namespace weatherfix { void addItems(int timeMenu); void tick(double now); bool on(); void logState(); void letGoNow(); void shutdown();
                       void testUseImage(void* base); void holdSeason(int rank);
                       int missionNow();    // 0.13.1: 1 a mission or activity runs, 0 none, -1 can't tell (not 1.0.2.1)
                       int activityNow();   // 0.15.6: the activity flag alone, the one launchers' weather fixes look at; -1 can't tell
                       bool missionOn(); }  // 0.15.5: a mission alone: a shop menu may count as an activity itself
// No Restricted Areas (World > Restricted Areas, EXP): the neighbourhood's limits on you lifted (src/restricted.cpp)
namespace restricted { void addItems(int worldMenu); void tick(double now); void off(); void shutdown(bool processExit); }
// Open Nearest Vault (vault.cpp, World): the nearest bank vault door within 10 m swings open (1.0.2.1 only).
namespace vault     { void openNearest(); }
namespace world     { int buildWorld(int timeM); int buildTime(); int buildMission(); void tick(double now); void reset(); void labArea(float r, uint32_t flags); bool pedsFlee();
                       void clockOff(); }  // 0.15.5: Match PC Clock and Faster Clock, the game's own pace back
// Pause Mission Timers (mtimers.cpp, 0.15.5): the clock the game's scripts are told stands still. Build 1.0.2.1 only.
namespace mtimers {
void addItems(int missionMenu);
void tick(double now);
void off(bool atOnce = false);  // the scripts' clock goes on and catches up later; at once: it jumps on now (Unload Kerosene)
}  // namespace mtimers
namespace freecam {
int buildMenu();
void tick(double now, float dt);
void drawHud();
bool active();
void setActive(bool on);
void ghost(bool on);
bool ghostOn();
bool ghostTurnedIgnoreOn();  // Everyone Ignores You is on only because Ghost Observer is (0.15.0, #409)
bool position(Vector3* out);  // camera position while active
void recoverAfterReload();
}  // namespace freecam
// Spooner (spooner.cpp, 0.12.0, by Kyuhl, pull request #106; first released as the Spooner addon): Menyoo-style placing
// of objects, vehicles and peds from a free camera.
// How Kerosene's cameras feel (camera_feel.cpp, 0.15.0): one set for Spooner Mode, the Detached Freecam and Noclip.
namespace cammotion { struct Rig; }
namespace camfeel {
float mouse();      // Mouse Speed, 1 = normal
float stick();      // Stick Speed
float smoothing();  // Camera Smoothing, 0 to 1
void rows(ui::Menu& m);
void report(const char* who, const cammotion::Rig& r, const char* mouse);  // the numbers of one flight, for the log
}  // namespace camfeel
namespace spooner {
int buildMenu();
void tick(double now, float dt);  // after freecam::tick
void drawHud();
bool active();
void off();                       // leave Spooner Mode now
void recoverAfterReload();
void shutdown();                  // DllMain detach: the game window's messages stop coming to us (no natives)
bool browserShown();              // 0.12.0: the object browser is open (Spooner Mode on, the menu closed)
bool hudHidden();                 // 0.14.1: Hide HUD is on (nothing Spooner Mode draws)
bool ownsKey(int vk);             // 0.15.5: Spooner Mode is on and deletes with this key, so no hotkey runs on it
// 0.15.0: the mouse for Kerosene's cameras, in radians: take both from yaw and pitch. Each frame, with ON false when it ends.
// STICKSKEPT: the game doesn't get the pad's sticks. GAMETURNED: how far the game's camera turned since the last frame, in
// radians. True: it's the mouse's own counts, so what the game's camera did isn't to be added.
bool mouseTurn(bool on, bool sticksKept, float gameTurned, float fov, float* yaw, float* pitch);
const char* mouseSource();        // for the log
}  // namespace spooner
// Noclip: fly you (or the vehicle you're in) through everything; really moves you (noclip.cpp).
namespace noclip {
void toggleRow(ui::Menu& m);  // Noclip, Noclip Speed, Noclip Transparency rows (Player menu)
void tick(double now, float dt);
void drawHud();
bool active();
void beginFrame();            // after input::beginFrame: whose the speed keys are, the same for the whole frame
bool ownsKey(int vk);         // a speed key (. , Num + Num -) while flying with the menu closed: no shortcut runs
void setActive(bool on);
void off();                   // switch off at once
void recoverAfterReload();
}  // namespace noclip
// First Person: the game's own first-person view (firstperson.cpp). Build 1.0.2.1 only, checked and guarded.
namespace firstperson {
bool supported(std::string* why = nullptr);
bool on();
void set(bool want);
int mode();                     // the game's current view: 0 third person, 2 first person, -1 unknown
std::string status();
void rows(ui::Menu& m);         // First Person, First Person In Vehicles, First Person View (Player menu)
void tick(double now);
void off();                     // switch off and put the game's camera back
void shutdown();                // DllMain detach: put the game back, nothing else
void lab(const std::string& sub);
}  // namespace firstperson
// Named places in Leonida from locations.txt: search, region, category, nearest; teleport, fix and calibrate (locations.cpp).
namespace locations {
void load();
int buildMenu();
int menuId();
bool teleportTo(const std::string& idOrName);  // the menu's teleport, by id (L1234) or exact name (lab, simulator)
std::vector<std::string> ids(const std::string& category);  // every id, or those of one category (lab tpcheck)
// lab tpcheck: teleport to each place of a category (part of its name, "" for all; or one id), stand 1.5 s, and log
// whether you landed and stayed on top. Worker fiber only. Returns the summary line.
std::string check(const std::string& category, int first, int count);
// Places whose name or area contains `query` (all when empty), nearest `from` first, at most `max` (Auto Drive).
struct Place { std::string name; Vector3 pos; };
std::vector<Place> find(const std::string& query, const Vector3& from, size_t max);
}  // namespace locations
namespace bookmarks {
int buildMenu();
void load();
void rememberSpot();  // call right before a teleport of the player: Undo Last Teleport comes back here
void undo();          // Undo Last Teleport
void forgetLastSpot();  // the teleport didn't happen after all (you were put back): drop its undo entry
std::vector<locations::Place> list();  // your saved spots, in order (Auto Drive)
void tickHotkeys();   // UI fiber, every frame: the Teleport to Waypoint and Undo Last Teleport hotkeys
}  // namespace bookmarks
// Teleports that land you safely (teleport.cpp): you're held still while the spot's collision streams in, put on the
// ground (or the water surface), and watched for a moment in case you sink through. Everything that crosses the map
// goes through here: Locations, Teleport to Waypoint, bookmarks, Go to Coordinates, Undo Last Teleport.
namespace teleport {
enum class Mode {
    Ground,  // find the ground under to.x, to.y (to.z, when above 1, is a hint of the height there)
    Exact,   // go to exactly `to` (a spot you stood on): held there until its collision has loaded
};
struct Request {
    Vector3 to{};
    Mode mode = Mode::Ground;
    std::string label;          // "Teleported to <label>"
    bool heading = false;       // face headingRad on arrival
    float headingRad = 0.f;
    bool remember = true;       // Undo Last Teleport comes back to where you were
    bool quiet = false;         // no "Teleported to" notification (the log line is still written)
    bool onSurface = false;     // Exact: to.z is a floor (a hotel's door, #84): the mover's own height above it is added
    bool street = false;        // Ground: a roof gives way to the street beside the building (a Locations place's pin, #84)
    bool streetBelow = false;   // street: a walkable roof (the safe spot is on it) is asked again from below; not on hills
};
struct Result {
    bool ok = false;     // landed (false: nothing solid there, you were put back where you started)
    bool water = false;  // on a water surface
    float ground = 0.f;  // the ground stood on (Exact: the spot's height; a roof that gave way: the street)
    float z = 0.f;       // where the entity was put
    int ms = 0;          // how long finding the ground took
};
bool go(const Request& r);  // posts the job; false (and says why) when it can't start
Result land(Request r);     // the job itself: worker fiber only (waits). lab tpcheck uses it directly
bool busy();
void tick(double now);      // UI fiber, every frame: the watch after a landing
}  // namespace teleport
// Hook-side callers (game.cpp, peds.cpp) pass the hook's entity type.
namespace bodyguards {
inline bool isBodyguard(const Entity& e) { return isBodyguard(toHandle(e)); }
}  // namespace bodyguards
namespace settingsm {
int buildMenu();
void load();
void save();
void rebindHotkey(ui::Hotkey h);        // press the new key for h (Esc: no key; Backspace cancels), as in Settings > Hotkeys
std::string hotkeyValue(ui::Hotkey h);  // "End", "F4 (auto) / RB+Left", "- / LB+Down", "-" (none)
void clearHotkey(ui::Hotkey h);         // its key back to automatic, no pad combo (Right on a hotkey row)
// 0.13.0: a feature's own hotkey row on its page ("Noclip Hotkey"): Enter picks the key or pad combo, Right clears it,
// its value the key in effect; the same hotkey as on Settings > Hotkeys.
void hotkeyRow(ui::Menu& m, ui::Hotkey h, const char* label);
// A key or pad combo a hotkey has, or ViceHook's reload or console key: who names it. For Key Bindings.
bool hotkeyUses(int vk, std::string* who);
bool hotkeyUsesPad(int combo, std::string* who);
}  // namespace settingsm
// ============================================================================================
//  Theme Studio (studio.cpp, 0.13.5): Settings > Appearance > Theme Studio. Your own copy of a theme, changed live from
//  the menu and kept in its own folder (themes\<name>\theme.ini), every key the themes have, Undo and Redo.
// ============================================================================================
namespace studio {
int buildMenu();          // its pages (Settings builds them); the Theme Studio page's id
void tick(double now);    // UI fiber, every frame (ui::tick): saving a second after the last change, Ctrl+Z / Ctrl+Y
void flush();             // writes a change still waiting (Unload Kerosene)
}  // namespace studio
// Key Bindings (keybinds.cpp, 0.11.0; Gamen0ut's #109): any key, a combination such as Alt+E, or two pad buttons run a
// menu row with the menu closed. UI fiber.
namespace keybinds {
void load();
int buildMenu();          // Settings > Key Bindings
void tick(double now);    // after ui::tick: this frame's keys and pad
// A binding has this key (with these modifiers; -1: with any) or this pad combo: who names it ("Alt+E runs God Mode").
// For the hotkeys and ViceHook's reload key, which can't share a key with a binding.
bool keyUsed(int vk, int mods, std::string* who);
bool padUsed(int combo, std::string* who);
int padCombos(int* out, int max);  // 0.13.0: the bindings' pad combos (for the combo guard, ui.cpp)
}  // namespace keybinds
// Remember Options (remember.cpp, 0.11.0, from Gamen0ut's #59): the menu's values kept in settings.ini and restored at the
// next start. UI fiber.
// The update check (updates.cpp, 0.11.0): the latest release's tag from git.kerosene.gg, else GitHub, once a start on
// a background thread; the banner's version turns green (up to date) or red (an update is out, with a notification).
namespace updates {
enum class State { Unknown, UpToDate, Outdated };
bool& enabled();              // Settings > Advanced > Check for Updates (update_check)
void tick(double now);        // UI fiber: starts the check a few seconds in, reads its answer
void checkNow();              // check again (the row's action)
State state();
std::string latestText();     // "v0.12.0-alpha", or "" before an answer
std::string status();         // the row's value: "v0.10.2-alpha (up to date)", "checking...", "couldn't check"
bool newer(const std::string& a, const std::string& b);  // version a after b (tests)
bool valid(const std::string& tag);
}  // namespace updates
namespace remember {
bool& enabled();          // Settings > Remember Options
void setEnabled(bool on);
void load();              // settings.ini, before the menus are built
bool hadGrip();           // once: Grip was on before 0.15.0, when it had a row of its own
void snapshotDefaults();  // after the menus are built: every static row's value is its default
void changed();           // a row changed in the menu (ui.cpp): write soon
void eachKey(const std::function<void(const std::string&)>& fn);  // every saveable row's key (built pages): for checks
void pageBuilt(int id);   // a dynamic page built its rows (ui.cpp): the first build gives their defaults
void forget();            // Settings > Forget Remembered Options
void beforeOff();         // before Turn Everything Off / Reset Kerosene: options still waiting to come back do so now
int count();              // remembered options in settings.ini
// Aerosine's Profiles: every option not at its default (key -> value), and all of them set to such a list (what isn't in it
// to its default; each runs its change code). apply: how many changed, -1 while the options of last time wait to come back.
std::map<std::string, std::string> snapshot();
int apply(const std::map<std::string, std::string>& want);
bool ready();
void tick(double now);
}  // namespace remember
// Sandbox (sandbox.cpp, 0.12.0, by Gamen0ut, pull request #174; asked for in issue #126): Shockwave, Force Field, Gravity
// Inverter, Vehicle Gun, Car / Ped Rain, Meteor Shower, Ejector Seat, Tornado, Black Hole, Telekinesis, Fire Trail, Freeze /
// Gravity Gun, Chain Explosions, Zombie Mode, Super Punch, Dash, Ignition Touch, Ragdoll Gun, Money Gun, Earthquake,
// Low-Gravity Cars, Ground Slam. UI fiber.
namespace sandbox { int buildMenu(); void tick(double now); void reset(); void recoverAfterReload(); }
namespace selftest  { void tick(double now); }
namespace lab       { void tick(double now); }
namespace anims     { int buildMenu(); }  // scenario animations (animations.cpp)
namespace weapons  {
int buildMenu();
std::vector<uint32_t> carriedList(const Ped& p);  // the weapons on p's body (what its wheel shows)
bool giveTo(const Ped& p, uint32_t weapon);        // worker fiber: one weapon onto p's body (no swap, nothing thrown)
bool giveKept(const Ped& p, uint32_t weapon);      // the same for the player: a gun goes into their weapon locker too, so a save keeps it (0.15.5)
enum class Given { Yes, No, NoRoom, Away, Gone };       // Away: p owns it, but not on the body. Gone: p is
Given giveFor(const Ped& p, uint32_t weapon, bool replace, bool hand);  // worker fiber: an addon's give
uint32_t inHand(const Ped& p);                      // what p holds (Unarmed for bare hands, 0 for no ped)
bool owned(const Ped& p, uint32_t weapon);         // p has it: on the body or put away
bool takeAway(const Ped& p, uint32_t weapon, const uint64_t* guid = nullptr);  // worker fiber: out of p's inventory, the one with that GUID (none: any). True: it's gone
int mostAmmo(const Ped& p, uint32_t weapon);  // the most the game lets p have for it, the magazine too; 0: it doesn't say
void keepAmmo(const Ped& p, uint32_t weapon, int total);  // what the game fills the gun with when it makes it again (a car, a switch)
bool onPed(const Ped& p, uint32_t weapon);         // on p's body
bool guidOf(const Ped& p, uint32_t weapon, uint64_t out[2]);  // which one it is, in p's inventory
bool heldGuid(const Ped& p, uint64_t out[2]);      // which one is in p's hands, as the inventory's records write it (0.15.5)
uint32_t byName(const std::string& text);           // 0: none, or a part of a name that more than one has
bool longGun(uint32_t weapon);                     // carried as a long gun (rifle, shotgun, SMG...), not a handgun
bool equip(const Ped& p, uint32_t weapon);         // worker fiber: into p's hands, waiting until it's there (false: it isn't)
bool clearGuns(const Ped& p);                      // worker fiber: every gun on p's body taken off (no drops); false: some stayed
void tick(double now);
std::string inventory(const Ped& p);
void testImpact(int mode);
std::string giveWithFit(uint32_t weapon, int mode);  // lab wfit: one give with an explicit landing mode (0 keep, 1 swap, 2 store)
std::string loadoutState();                         // lab loadout: what you carry, by kind and carry class
std::string catalogLab();                           // lab wcat: every catalog weapon, accepted or not, group, carry class (0.13.0)
std::string variantLab(uint32_t mod);               // lab wvar MOD: one unique variant, the gun then its part (0.13.0)
std::string carryState(const std::string& arg);     // lab carry [on|off]
// Spawn by Hash (0.12.0): any weapon by its hash.
bool valid(uint32_t weapon);                        // IS_WEAPON_VALID (never Unarmed)
uint32_t variantPictureBase(uint32_t mod);          // a unique variant's gun (its picture; 0 unknown; 0.14.2, #151)
std::string label(uint32_t weapon);                 // its name, "" when Kerosene's list doesn't have it
void giveMe(uint32_t weapon);                       // into your hands, as the Weapons page gives (posts the job)
std::vector<std::pair<uint32_t, std::string>> findWeapons(const std::string& text, size_t most);  // by name: every word
int variantsMenu();                                 // Give Weapons > Unique Variants (the Item Spawner links to it, 0.13.0)
bool isVariant(uint32_t gun, uint32_t part);        // a unique variant of this gun (its base part)
int variantsOf(uint32_t gun, int* count);           // one gun's unique variants page, set to that gun (*count: how many)
}
// Item Spawner (items.cpp, 0.13.0, issue #17): every item of the kinds a story character keeps, from the game's item
// catalog, into your inventory; what you have, Missing Only, and the game's collection (EXP).
namespace items {
int buildMenu();
bool known(uint32_t item);                          // in the Item Spawner's list
std::string label(uint32_t item);                   // its name, "" when the list doesn't have it
std::string detail(uint32_t item);                  // its category (and card subject or animal)
void giveMe(uint32_t item);                         // into your inventory, as the Item Spawner gives (posts the job)
int heldCount(const Ped& p, uint32_t item);         // how many p holds (-1: not Jason or Lucia, or can't be read; 0.14.2)
std::vector<std::pair<uint32_t, std::string>> findItems(const std::string& text, size_t most);  // by name: every word
std::string scanLab();                              // lab items: the collection's answer for every item, your records
std::string giveLab(uint32_t item, bool mark);      // lab igive HASH [mark]: worker fiber
extern std::function<bool(uint32_t item, int count, std::string* why)> simGive;  // the simulator's give (no game task there)
const int& testAmount();                            // the simulator: the Amount row's value
}
constexpr uint32_t kMostOwned = 32768;  // pieces of one wardrobe looked through at most; the game holds more than 8,192 now
// A story character's inventory, walked (inventory.cpp, 0.13.0): the weapons page and the Item Spawner.
namespace inv {
struct PartRec {
    alignas(16) uint8_t b[128] = {};
    uint32_t u32(int o) const { uint32_t v; memcpy(&v, b + o, 4); return v; }
    uint32_t item() const { return u32(0x10); }
    uint32_t slot() const { return u32(0x24); }
    uint32_t kids() const { return std::min<uint32_t>(u32(0x38), kMostOwned); }
};
struct Found { uint64_t guid[2] = {}; uint32_t slot = 0, parentItem = 0; bool worn = false; };
bool recOf(int inv, const uint64_t guid[2], PartRec* r);                 // INVENTORY_GET_INVENTORY_ITEM
bool childOf(int inv, const uint64_t guid[2], uint32_t i, PartRec* r);   // its i-th child
bool rootOf(int inv, uint64_t root[2]);                                  // climbed to from the wardrobe (or the wallet)
bool characterNode(const Ped& p, int inv, uint64_t out[2], bool* sure = nullptr);  // the ped you are's own node (Jason, Lucia); *sure: known, not guessed
bool findUnder(int inv, const uint64_t from[2], uint32_t item, Found* out, uint32_t slot = 0, int* count = nullptr);
bool findMine(const Ped& p, int inv, uint32_t item, Found* out);         // anywhere under your character node
// How many of each item you have: under your character node, and the inventory's top level (memberships). False: not
// a story character, or the inventory can't be read. *nodes: records read.
bool counts(const Ped& p, std::unordered_map<uint32_t, int>* out, int* nodes = nullptr);
}  // namespace inv
// Vehicle pictures (vpreview.cpp, 0.13.0): the game's own picture of the selected vehicle, in a card beside the menu.
namespace vpreview {
void init();        // registers the picture cards: vehicles, and (0.14.2, #151) animals, weapons, items, props
bool* enabled();    // Vehicle Spawner > Vehicle Pictures
void shutdown();    // DllMain detach: its thread stops (no natives)
std::wstring gameFolderNow();  // the game folder at once (looks for it itself, no closing backslash), "" when nothing leads to it; not on a game thread
void drawPhone(double now);  // 0.14.2 (#257): the ScooterBros card, every frame on the UI fiber (game build 1.0.2.1)
std::wstring gameFolder();   // (0.15.0, #381) the game's root folder (with closing backslash), or "" when not found yet; never waits
bool lookForPictures();      // (0.15.0) the game's picture file is open (ttpf.h); else it's looked for on its own thread; never waits
bool gameFolderLooking();    // it's being looked for now, on its own thread
}
// Weapon customization (weaponmods.cpp, 0.13.0): the parts on a gun Jason or Lucia owns, and parts fitted the game's way.
namespace wmods {
struct Part { uint32_t item = 0, slot = 0, owner = 0, rootSlot = 0; bool fitted = false; int depth = 0; uint64_t guid[2] = {}, parent[2] = {}; };
struct Gun { int inv = -1; uint32_t weapon = 0, slot = 0; uint64_t guid[2] = {}; std::vector<Part> parts; int copies = 0, copy = 0; std::string copyText; };
bool readGun(const Ped& p, uint32_t weapon, Gun* g, std::string* why = nullptr);  // why: "inventory" / "gun"
const Part* partIn(const Gun& g, uint32_t slot);                                   // what a slot holds (fitted first)
const Part* basePart(const Gun& g);                                                // its base part (parts hang under it)
std::string fit(const Ped& p, uint32_t weapon, uint32_t part, uint32_t slot, std::string* how = nullptr);  // worker fiber
void whole(const Ped& p, uint32_t weapon);   // worker fiber: a gun just given that has no base part can't be seen: it gets its standard one
void wholeNew(const Ped& p, uint32_t weapon);  // the same for one just put in the locker, and the parts it comes with when it has none (0.15.5)
void redraw(const Ped& p, uint32_t weapon);  // worker fiber: the gun, if in your hands, put away and drawn again (its new parts shown)
std::string takeOff(const Ped& p, uint32_t weapon, const uint64_t guid[2]);       // worker fiber
std::string treeLab();
std::string fitLab(uint32_t part, uint32_t slot);
int buildMenu();                     // Weapons > Customize Weapons
void tick(double now);               // No Spread / No Recoil (Gamen0ut's #242)
void shutdown();                     // DllMain detach: the game's spread and recoil values back (no natives)
bool* noSpread();
bool* noRecoil();
bool own(uint32_t weapon, int stat, float* out);  // the game's own of a KEROSENE_WEAPON_* that these settings changed. False: not changed
int* tunePct(int which);             // Gunplay: 0 Spread, 1 Bloom, 2 Bloom per Shot, 3 Recovery (percent of the game's)
void gunplayRows(ui::Menu& m);       // the Gunplay rows (Bullets & Gun Modes and Customize Weapons)
bool customizable(uint32_t weapon);  // it has parts or finishes in the catalog
// A weapon's setup 1:1 (0.13.0, Saved Loadouts and Saved Weapons): its base part (the standard one, or a unique variant's)
// and every part and finish slot of the catalog with what it holds (0: empty).
struct Kit { uint32_t weapon = 0, base = 0; std::vector<std::pair<uint32_t, uint32_t>> slots; };
bool readKit(const Ped& p, uint32_t weapon, Kit* out);           // false: not owned / not a story character
int applyKit(const Ped& p, const Kit& k, int* failed = nullptr);  // worker fiber: slots changed; *failed: not taken
std::string kitText(const Kit& k);                               // "3 parts, 2 finishes" for a row
std::string encodeKit(const Kit& k);                             // "WEAPON:BASE:slot=part,..." (hex)
bool decodeKit(const std::string& s, Kit* out);
extern std::function<bool(uint32_t part, const uint64_t parent[2], uint32_t slot)> simFit;  // the simulator's transaction
}  // namespace wmods
// Weapon carry limits and classes (carry.cpp): the game's 2 long guns / 2 handguns / 1 melee. Raising the limits is lab research only.
namespace carry {
constexpr int kMost = 50;  // the game's own ceiling for long guns and handguns
struct Limits { int inventory = 0, longGuns = 0, handguns = 0, third = 0; };
bool supported(std::string* why = nullptr);
bool read(const Ped& p, Limits* out);        // false: not build 1.0.2.1, not a character inventory, or no player
int weaponClass(uint32_t weapon);            // the game's carry class: 3 long gun, 2 handgun, 1 one-of-a-kind (melee), 0 not limited; -1 unknown
bool raise(const Ped& p, int to = kMost);    // only ever raises; true when all three are at least `to`
bool restore(const Ped& p);                  // back to 2 / 2 / 1 with plain writes (nothing carried is taken away)
}  // developer command file (lab.cpp)
// Clothing, hair and cosmetics of the story characters, through their inventory (wardrobe.cpp).
namespace npcClothes {  // the clothes only passers-by wear, as items the leads can own
struct Piece {
    uint32_t item, twin;  // twin: the wardrobe piece it's most like
    int lead;             // 1 Jason, 2 Lucia
    uint32_t nameText, colourText, colour, tile;  // text keys (0: the twin's), ABGR, a piece with the same tile (0: a plain one)
    bool style = false;   // hair, tattoos...: sold by the barber, the parlour or the nail salon, not worn from the wardrobe
};
void start();     // DLL attach (its thread; the pieces themselves only with Passers-by's Clothes on)
void shutdown();  // DLL detach
void stop();      // its thread ends (before a reload, so the next copy has the game to itself)
bool alone();     // no copy from before a reload is left
void aside();     // 0.15.6: another copy of Kerosene has the game: this one gives it the turn (#637)
void back();      // and this one has the game after all
bool ready();     // they're in the game's item tables
bool failed();    // they couldn't be read or put in: owned ones are missing until the next start
const std::vector<Piece>& pieces();  // empty until ready
bool forSale();  // the shops may sell them (the game's unlock list answers for them)
bool has(uint32_t item);
const Piece* find(uint32_t item);  // nullptr: not one of them
uint32_t answered();
}  // namespace npcClothes
namespace clothingRoom {  // the game's pool of owned clothing, large enough for every piece
constexpr uint32_t kSize = 30000;
void raise();     // DLL attach: only with Room for More Clothes on
void shutdown();  // DLL detach
uint32_t size();  // the pool as the game made it; 0: not there yet
int left(int owned);  // 0.15.5: how many more pieces fit (owned: both leads' together, below 0: not known, then none)
// 0.15.5: Wardrobe > Anywhere Options (clothing_options.h), read at DLL attach, for the next start of the game when changed.
bool moreRoom();
bool passersBy();
void setMoreRoom(bool on);
void setPassersBy(bool on);
void ownedSeen(int n);    // that many are owned now
int ownedMost();
bool mayHaveLost();       // there's less room than was owned before
}  // namespace clothingRoom
namespace wardrobe {
std::string pieceName(uint32_t item);  // a catalog piece's English name, whatever the menu's language, "" when it isn't one
bool uiTexts();  // the game's question for an article's texts goes through ours
int stockStore(uint32_t store, bool male);  // the passers-by's styles onto a shop menu's shelves (once; the game's memory only); how many
void clothesHere();    // worker fiber: everything into the wardrobe, then the game's own wardrobe screen
bool shopUnderwear();  // worker fiber (Tattoo Anywhere): the game's Underwear outfit on you, what you wore kept
bool shopHairUp(uint32_t (*pick)(uint32_t own), uint32_t (*tie)(uint32_t own));  // worker fiber: your hair tied back for the menu (tie: its pack, 0: none), else another hairstyle (pick: 0 keeps yours), back in shopDressed
void shopOwe();              // shopDressed couldn't be queued: shopOwed is true from now on
bool shopOwed(double now);  // your clothes couldn't be put back yet: shopDressed again
bool tattooItem(uint32_t item);  // 0.15.5: a tattoo of the wardrobe's list
void tattooOff(int lead, uint32_t item);  // 0.15.5 (tattoos.cpp): it came off for good: Put Clothes Back leaves it off, and the look is written for the save
void tattooOn(const Ped& p, int lead, uint32_t item, bool owned);  // and one that went on. owned: the wardrobe has it (else it's kept as a live piece)
void shopDressed();    // worker fiber: your clothes back, new tattoos, piercings and grills kept
bool shopAway();       // 0.15.5: a Here menu has the lead you are undressed, or their clothes are still to come back
std::vector<metaped::Worn> keyedPieces(const Ped& p, bool quiet = false);  // every piece on p, those of its own with a key in their own pack
void shopMenuIs(uint64_t ctl);   // the menu your clothes wait for, for the next copy of Kerosene should a reload come between
bool shopLeft(uint64_t* ctl);    // true: the copy before this one left you without your clothes (shopDressed puts them back)
struct Owned { uint32_t item = 0, slot = 0; bool worn = false; uint64_t guid[2] = {}; };
struct Contents { int inv = -1; uint32_t characterSlot = 0; int male = -1; uint64_t wardrobe[2] = {}; std::vector<Owned> items; };
int inventoryOf(const Ped& p);                                        // -1: not a story character
// worker fiber: the character you are (Jason / Lucia) dressed from their wardrobe, in place (Wear Their Look > Revert).
// keepStory false: an outfit the game holds for them (a mission outfit, or one it composed while they wore someone's look)
// is cleared first (kept for Restore Story Outfit), so the game's next dressing is the wardrobe too.
bool dressFromWardrobe(bool keepStory = true);
void readSettings(const util::Ini& ini);  // 0.15.0 (#407): settings.ini hair_colour_build (1)
bool wardrobeClothing(uint32_t item);      // 0.15.0: a piece of the Wardrobe's clothing, whatever category the game files it under
bool colourNeedsBuild(uint32_t item);      // 0.15.0 (#407): a hair or brow colour: it shows once the look is built again whole
std::vector<uint32_t> wornItems(bool* ok = nullptr);  // what the wardrobe of the lead you are says they wear (items); *ok: it could be read
uint32_t heldOutfit();              // the outfit the game holds for the lead you are now (0 none)
void clearHeldOutfit();             // the outfit the game holds for the lead you are cleared (kept for Restore Story Outfit)
// 0.13.1: what p shows now kept as the outfits the game holds for story character `character` (Jason 0x072B3FF4, Lucia
// 0xD058819F), which it dresses them from after a load (#159's Keep In Save). Worker fiber; false: not kept (said in why).
bool keepInSave(const Ped& p, uint32_t character, std::string* why = nullptr);
bool keepsOff();               // 0.15.0: Stay Undressed or Always Shoeless is on
bool bodyItem(uint32_t item);  // 0.15.0: the body itself (Male, Female)
void pinPiece(uint32_t item);  // 0.15.0: asks for the NPC kits that define it, and keeps them in. Doesn't wait
std::vector<uint32_t> itemParts(uint32_t item);  // 0.15.0: the categories a catalog piece may go in. None: it isn't in the catalog
// 0.15.5 (#546): the pieces of `saved` on p that are worn another way (tucked, rolled...), worn as saved. Worker fiber. How many;
// *left gets those the game wouldn't change.
int restyle(const Ped& p, const std::string& who, const std::vector<metaped::Worn>& saved, std::vector<metaped::Worn>* left = nullptr);
bool saveWritePending(int w);  // 0.14.2 (#364): a change to lead w (1 Jason, 0 Lucia) waits to be written for the save
std::string beardsLab();       // 0.14.5, lab beards: every Facial Hair item checked on the lead's body (worker fiber)
void writeForSave();           // 0.14.2 (#364): the failsafe, a save waiting: the noted change written first (a job)
void keepLog(const char* fmt, ...);  // 0.14.2 (#364): ViceHook.log and Kerosene\\keep_changes.log (kept across restarts)
int dressOverLook(const Ped& p, const std::vector<metaped::Worn>& add, const std::vector<uint32_t>& off);  // worker: 0.13.1, changes to a look on again
uint32_t heldOutfitOf(uint32_t character);                   // _GET_PERSCHAR_OUTFIT: the outfit the game holds for them (0 none)
void setHeldOutfitOf(uint32_t character, uint32_t outfit);   // _SET_PERSCHAR_OUTFIT
void alwaysShoelessOff();               // Turn Everything Off
void stayUndressedOff(const char* why);  // Stay Undressed off (Restore dresses them as they were)
void recordHeld(bool on);           // off while a look comes off: the outfit the game holds then isn't kept as a story outfit
bool load(const Ped& p, Contents* out, std::string* why, int who = -1); // what a story character owns and wears (who: 1 Jason, 0 Lucia)
int equip(int inv, const uint64_t guid[2], bool on, uint32_t reason = 0);                  // put on / take off an owned item
int buildMenu();
void tick(double now);
void testWear(uint32_t id);  // lab: the menu's wear path
// Spawn by Hash (0.12.0): any piece by its item hash.
int itemKind(uint32_t id);                    // 1 catalog piece, 2 Extra Pieces, 0 unknown to Kerosene (the game may still have it)
std::string itemLabel(uint32_t id);           // its name, "" when Kerosene doesn't know it
std::string itemGroup(uint32_t id);           // its category ("Eyewear"), "" when unknown
void wearItem(const Ped& p, uint32_t id);     // Jason / Lucia you control: their wardrobe; anyone else: their live look (posts the job)
void takeOffItem(const Ped& p, uint32_t id);  // the same, off
std::vector<std::pair<uint32_t, std::string>> findItems(const std::string& text, size_t most);  // by name: every word
bool isStoryCharacter(const Ped& p);      // p is Jason or Lucia (the Wardrobe's own test)
void wearOn(const Ped& p, uint32_t id);   // one catalog piece onto any ped's live look (posts the job)
void testRemove(uint32_t id);  // the menu's take-off path (simulator)
// Clothing for any ped (0.10.0, GitHub issue #1): the Ped Clothing page, and whose clothes it changes.
int pedClothingMenu();
void pedClothingFor(const Ped& p, const std::string& who);  // who: shown name ("" = the model's name)
// The live pages' jobs on a given ped (lab, simulator): each posts a job, like the rows.
void testPedWear(const Ped& p, uint32_t id);
void testPedTakeOff(const Ped& p, uint32_t id);
void testPedStrip(const Ped& p);
void testWearTheirs(const Ped& p);
void testPedRestore(const Ped& p);
void testPedKeep(const Ped& p, bool on);
bool testPedSaveOutfit(const Ped& p, int slot);
std::string testPedOutfitValue(const Ped& p, int slot);  // outfit slot `slot` as saved in outfits.ini ("" none)
void testSelfWearOutfit(int slot);                        // Wear Outfit on you, from the Wardrobe as a model
void testPedWearOutfit(const Ped& p, int slot);
void testDressLikeMe(const Ped& p);
int testPedState(const Ped& p, int what);  // 0 saved pieces (-1 none), 1 pieces Kerosene put on, 2 peds with state
void testPedLook(const Ped& p, int index);  // Character Looks: look `index` of its model on the ped (posts the job)
// Saved NPCs (Peds, 0.10.1): people saved with their model and exact outfit, the Outfits way, in Kerosene\saved_npcs.ini.
constexpr int kSavedNpcs = 20;                             // slots at first; Add More Slots adds 10 (0.11.0)
int savedNpcSlots();                                       // how many slots there are now (saved_npcs.ini count)
void addSavedNpcSlots();                                   // 10 more, up to 200
bool saveNpc(const Ped& p, int slot, std::string* what);  // worker fiber (waits); slot 1..savedNpcSlots(); what: who and what was saved, or why not
uint64_t savedNpcModel(int slot);                          // 0: the slot is empty
std::string savedNpcSummary(int slot);                     // "Name: 12 pieces", "" when empty
std::string savedNpcLabel(int slot);                       // "Name, look 12" for the row's value, "" when empty
void dressSavedNpc(const Ped& p, int slot);                // worker fiber: p (of the slot's model) in the saved outfit
void becomeSavedNpc(int slot);                             // worker fiber: you become the slot's model, in its outfit
bool clearSavedNpc(int slot);                              // empties the slot (false: saved_npcs.ini couldn't be written)
void wearCharacterLook(const Ped& p, int index);  // worker fiber: look `index` of p's model on p (Character Looks)
void becomeInLook(uint64_t model, int index);     // worker fiber: you become `model`, in its look `index`
void becomeCopyOf(const Ped p);                            // worker fiber: you become a copy of p (its model and outfit); p stays
int testPedLastLook(const Ped& p);          // the look Kerosene last put on it (-1 none since)
std::string testStoryOutfit();                         // what Save Current As Outfit saves for Jason / Lucia
void testClothesOnly(bool on);                          // Clothes Only switched (simulator), kept in outfits.ini as the row does
bool testClothesOnlyRead();                             // Clothes Only read again from outfits.ini, as at the next start
void clothesOnlyRow(ui::Menu& m);                       // the Clothes Only row (Saved NPCs): one switch for every outfit list
void testApplyStoryList(const std::string& list);      // Wear Outfit with that list (posts the job)
void testRestoreStoryOutfit();                         // Restore Story Outfit (posts the job)
// The restore failsafe's side (failsafe.cpp, 0.12.0).
bool buildKey(const Ped& p, uint32_t item, metaped::PieceKey* k, uint32_t style = 0);  // a key for a piece whose record holds none (the Wardrobe's key builder)
bool wearExactly(const Ped& p, const std::vector<metaped::Worn>& want, const std::string& who, std::vector<metaped::Worn>* left, bool face = false);  // worker: 1:1; face: make-up, nails, brows it doesn't have come off too
}
// The live look of any ped through the game's MetaPed code (metaped.cpp, 0.9.2, issue #13): its component categories,
// and clothes off the ped you control. Build 1.0.2.1 only: signature-checked, every call guarded, off after a fault.
namespace metaped {
bool outfitItems(int handle, std::vector<uint32_t>* out);  // the items of an outfit handle
struct StripResult {
    bool ok = false;                  // the removal ran (or there was nothing to remove)
    bool base = false;                // the ped has both body layers (basetops, basebottoms): clothing can come off
    bool baseKept = true;             // and they're still there afterwards
    bool bodyAssumed = false;         // no body layers listed, but the caller knows the body is there (a story character)
    std::vector<uint32_t> seen;       // every category the ped had before (for the log)
    std::vector<uint32_t> requested;  // the categories sent for removal
    std::vector<uint32_t> removed;    // gone at the last look (about 4 s later)
    std::vector<uint32_t> returned;   // back again at the last look
    std::vector<uint32_t> leftOn;     // clothing left on a ped with no body under it
    std::string why;                  // when !ok
};
struct Component { uint32_t cat = 0; uint64_t def = 0; };  // a category, and which piece fills it (its definition)
bool supported(std::string* why = nullptr);
bool read(const Ped& p, std::vector<uint32_t>* categories, std::string* why = nullptr);  // the ped's component categories now
bool look(const Ped& p, std::vector<Component>* components, std::string* why = nullptr);  // and which piece is in each
bool differs(const std::vector<Component>& a, const std::vector<Component>& b);          // a piece came, went or changed
std::vector<uint32_t> cats(const std::vector<Component>& components);
int clothing(const std::vector<uint32_t>& categories);  // clothing and accessory categories in it (what Take Off Everything takes)
bool canDress(std::string* why = nullptr);
// The game dresses p in these items, in place, as one look (none: in its own record of its look); asynchronous.
bool dress(const Ped& p, const std::vector<uint32_t>& items, std::string* why = nullptr);
// 0.13.1: the look p wears now built again as a whole, so the game hides the body under the clothes it wears now; asynchronous.
bool rebuild(const Ped& p, std::string* why = nullptr);
bool remove(const Ped& p, const std::vector<uint32_t>& categories, std::string* why = nullptr);
StripResult plan(const std::vector<uint32_t>& categories, bool bodyKnown = false);  // what would come off (requested, base, leftOn): no game calls
StripResult strip(const Ped& p, bool bodyKnown = false);              // worker fiber (waits ~4 s): every clothing category off, then checked
// One piece onto any ped (0.10.0, GitHub issue #1): the game's 12-byte item key for that ped's body, loaded, then put on.
struct PieceKey { uint64_t lo = 0; uint32_t hi = 0; int gender = -1; };
bool canWear(std::string* why = nullptr);
// 0.15.5 (#494 maqrashi): children always keep their clothes and their body as they are, and so does everyone whose age the
// game's data doesn't tell. Every call here that changes a ped asks for itself; so must anything else that changes one.
constexpr const char* kHandsOff = "This isn't available for this character.";
bool mayChange(uint64_t model);                                      // the game's data lists the model as a grown-up, or it's an animal
bool handsOff(const Ped& p, std::string* why = nullptr);             // p's clothes and body are never changed (why: kHandsOff)
// pack 0: the item's default pack (0x44E21C90); another pack keeps a piece from the game's own packs.
bool pieceKey(const Ped& p, uint32_t item, PieceKey* out, std::string* why = nullptr, uint32_t pack = 0);  // false: no such piece for this body
// Every piece on the ped: its item and category, and its key when the game's record of it holds a valid one (keyAt >= 0).
// style (0.15.5, #546): how it's worn (tucked, rolled, a hood up...), as the game's record of it says, also where that holds no key:
// none of Jason's and Lucia's own pieces has one. 0: not read.
struct Worn { uint32_t item = 0, cat = 0; uint64_t def = 0; PieceKey key; int keyAt = -1; uint32_t style = 0; };
constexpr uint32_t kUsualStyle = 0x44E21C90u;  // "base"
inline uint32_t styleOf(const Worn& x) { return x.style ? x.style : x.keyAt >= 0 ? uint32_t(x.key.lo >> 32) : 0; }
std::string wornToken(const Worn& x);                       // item:category[:key lo:key hi:gender], or item:category:style without a key
bool wornFrom(const std::string& token, Worn* out);         // and read back; false: not one
bool worn(const Ped& p, std::vector<Worn>* out, std::string* why = nullptr);
// The raw bytes behind every piece (lab `mped raw`, 0.12.1): the component's entry (0x28 bytes), the record the entry points to
// (0x60 bytes) and the piece's definition (0x60 bytes). For pieces whose record holds no key `worn` can read.
struct RawPiece { uint32_t item = 0, cat = 0; uint64_t def = 0, rec = 0; uint8_t entry[0x28] = {}; uint8_t record[0x60] = {}; uint8_t definition[0x60] = {}; bool haveRecord = false, haveDef = false; };
bool rawPieces(const Ped& p, std::vector<RawPiece>* out, std::string* why = nullptr);
bool removeItem(const Ped& p, uint32_t item, std::string* why = nullptr);  // one piece off by its item (RemoveMetaPedItem), any ped
bool dressedLately(const Entity& ped);  // Kerosene changed what it wears in the last 3 seconds
int bodyGender(const Ped& p);              // the gender value the game builds this body's item keys with (-1 unknown)
uint64_t pedObject(const Ped& p);          // the ped's object (CPed*) from its reference; 0 when unknown (Body Shape)
bool buildPart(uint32_t category);         // of the body parts, the ones only a fresh build changes: head, body layers, full body (0.11.1)
bool facePiece(uint32_t category);         // nails, brows, lashes, hair and brow colours, make-up: on a face, not of it, so an outfit can go without (0.15.5)
bool bodyPart(uint32_t category);          // body layers, head, eyes, teeth, lashes, nails, a story model's skin tone and make-up: never listed or taken off
bool hair(uint32_t category);              // hair and beards (a ped's own hair may have no key: only replaced, never just taken off)
bool listable(uint32_t category);          // clothing, accessories, hair and beards: a piece in it can be listed and taken off without baring the body
bool covers(uint32_t category);            // clothing that covers the body (only taken off a ped with a body under it)
int itemFits(uint32_t item, int gender);   // 1: the item has a version for that body (the game's key builder), 0 no, -1 unknown
int pieceLoaded(const PieceKey& k);                                  // 1 loaded, 0 not yet, -1 unavailable
bool requestPiece(const PieceKey& k, std::string* why = nullptr);    // ask the game to load it (nothing waits in the game)
bool wearPiece(const Ped& p, const PieceKey& k);                     // a loaded piece on, through the game's script command
// 0.15.5 (#551): the game holds 1,300 pieces and looks in all, and keeps each one until the request for it is taken back.
constexpr const char* kNoRoom = "the game has no room for more clothes right now";
double noRoomAt();                                                   // when a request was last refused because the game is nearly full (-1 never)
void lookPut(const Ped& p, const PieceKey& k);                       // p has been dressed in this whole look: it's held while they wear it
void askedTick(double now);                                          // UI fiber, every frame: takes back the requests that aren't needed any more
// 0.15.5 (#551, Infiexe): the game holds 64 pieces on one ped, body and head included, and crashed on the 65th.
constexpr int kMostPieces = 64;
constexpr const char* kFull = "%s wears as many pieces as the game can hold: take something off first";
bool full(const Ped& p, uint32_t item = 0);                          // no room on p for one more (never for an item that's on already)
bool waitRoom(const Ped& p, uint32_t item = 0);                      // worker fiber: the same, once what has just gone on or come off shows. True: there's room
double fullAt();                                                     // when a piece was last refused because its ped is full (-1 never)
void removePiece(const Ped& p, uint32_t item);                       // an item off, through the game's script command
bool hasBody(const std::vector<uint32_t>& categories);               // both body layers (basetops + basebottoms, or a story model's bodyuppers + bodylowers)
std::string name(uint32_t category);          // "tshirts", or the hash
std::string list(const std::vector<uint32_t>& categories);
}  // namespace metaped
// Restore Character (Failsafe) (failsafe.cpp, 0.12.0; #149, discussion #140, #101): a restore point per lead, taken when
// a session starts and before its first change, only from a whole look (a head and a body), kept in restore_point.ini;
// and a restore from it that works when the character is invisible and nothing else brings them back.
// Reset Kerosene (reset.cpp, 0.12.0, issue #101 by tomycrosound): Settings > Reset Kerosene: every setting back to its
// default (the settings files moved to Kerosene\backup, Kerosene reloaded) and Jason and Lucia back as they were.
namespace resetkero {
int buildMenu();
void testArmReset();  // the simulator: forget a first press and a running reset
}  // namespace resetkero
namespace nativeWardrobe {
bool session();   // 0.15.0: the game's own wardrobe is open
bool canOpen();   // 0.15.5: it can be opened now (else the player was told why)
bool hereBusy();  // 0.15.5: Barber, Nails or Tattoo Anywhere is open, or about to
bool menuOpen();  // 0.15.5: any of the Anywhere menus is, Mod Shop and Clothes too
Ped menuCopy();   // the copy of you it shows; Ped{}: none
}
namespace failsafe {
void tick(double now);                    // UI fiber, every frame: a look every few seconds until each lead's point is taken, then nothing
void beforeChange(const char* what);      // any fiber: a change to the lead you play is about to happen (the first one is kept before)
int health(const Ped& p, int w);          // lead w (1 Jason, 0 Lucia) on p: 1 head and body there, 0 missing, -1 can't tell now
bool broken();                            // the lead you play has no head or no body
void repair(int w, const Ped& p);         // worker: the head and body back on (by key, else their own look 0), bounded
bool restoreNow(int w, bool golden);      // worker: the whole restore here, in the current job (w -1: the lead you play)
void restore(int w, bool golden);         // posts the restore (one at a time)
void restoreBoth();
bool havePoint(int w);                    // a restore point is kept for lead w (1 Jason, 0 Lucia)
int restoreBothNow(bool golden);          // worker: both leads back (golden: their first good points first), ending on the one you play (or Match Body swapped you from); how many
bool* repairAuto();                       // 0.13.1: Repair Automatically (a lead found without a head or body is restored, no button)
bool restoring();                         // 0.15.0: a restore runs, or is about to
void shopOpens();                         // worker, 0.15.5: a shop menu opens where you stand: how you look is kept, and put right should you fall apart in it
void artOff(int w, uint32_t item);        // 0.15.5: lead w's tattoo was taken off (tattoos.cpp): neither the net under the shop menus nor Repair Automatically brings it back
void artOn(int w, uint32_t item);         // and put on again
bool shopMend();                          // worker: put right now. False: you still have no head or body
bool shopWhole();                         // the lead you play has a head and a body, and most of what they had
bool savesHeld();                         // 0.13.1: the game's saves wait now (a lead isn't themselves)
bool inventoryGone(std::string* why = nullptr);  // 0.15.5 (#454): the leads' inventory reads empty and held things before: write nothing to it
#if !(defined(_WIN32) && defined(_MSC_VER))
extern std::function<int64_t()> simMoney;        // the simulator: cash and BuckMe together
#endif
void testAuto(bool on);                   // the simulator: Repair Automatically on or off for a test
void testHoldModel(bool on);              // the simulator: Hold Saves While a Model on or off (0.13.1)
void saveCurrent();                       // Save Current As Restore Point
int buildMenu();                          // the page (made once; Model Changer and the Wardrobe link to it)
void testReset();                         // the simulator: a new session
}  // namespace failsafe
// Body Shape (bodyshape.cpp, 0.10.0, Wardrobe > Body Shape): Jason's and Lucia's body sliders, size, face shape, clothes
// fit and bounce. From the Modmee Character Editor by Modmee (with its author's permission), built on the research of
// KLVS and Z-ROX; the body controls' names from SixNG by holdmysocks. Build 1.0.2.1 only, every call guarded.
namespace bodyshape {
int buildMenu();                       // the Body Shape page (linked from the Wardrobe)
bool supported(std::string* why = nullptr);
void tick(double now);                 // UI fiber, every frame: holds what is set (nothing when nothing is)
void off();                            // Unload Kerosene: the character's own body back, settings saved
void resetAll();                       // Reset Kerosene: both characters' own body, size, face, fit and bounce (saved)
void shutdown(bool processExit);       // DllMain detach: our pose callbacks off (no game calls; waits unless the game is exiting)
void simSet(bool on, int who);         // the simulator only: the menu acts as if the game were there (who 0 Jason, 1 Lucia)
}  // namespace bodyshape
// Character looks (looks.cpp, 0.10.0, pull request #26 by dschmidt10): any ped in one of its own model's looks
// (outfit:<model>#look=N), including looks the game never picks at random (cs_mandy's look 1). Build 1.0.2.1 only:
// signature-checked, every call guarded, off after a fault.
namespace looks {
enum class Result { Done, Unsupported, NoPed, NoLooks, NoSuchLook, NotLoaded, Refused, Faulted };
const char* text(Result r);
bool supported(std::string* why = nullptr);
// The ids of the looks of p's model, in the game's order (look 0 first); read once per model. Empty: none of its own.
bool list(const Ped& p, std::vector<uint32_t>* ids, std::string* why = nullptr);
int count(const Ped& p, std::string* why = nullptr);                // how many; -1 when they can't be read
Result wear(const Ped& p, int index, std::string* why = nullptr);  // worker fiber: waits (up to ~8 s) until it's on
Result wearToRead(const Ped& p, int index, std::string* why = nullptr);  // 0.15.5: the same on Kerosene's own hidden ped, made to read a look off
// Wear Their Look (0.11.0): look `index` of another model's (donor) put on p, who stays the same ped (Jason or Lucia).
Result wearFrom(const Ped& p, uint64_t donor, int index, std::string* why = nullptr);  // worker fiber
int countOf(const Ped& p, uint64_t donor, std::string* why = nullptr);                // the donor's looks; -1 unreadable
// The looks of p's model whose files are in now (worn by a ped near you, or put on lately): the ones worth trying first.
bool loaded(const Ped& p, std::vector<int>* indices, std::string* why = nullptr);
// Kit pins (0.12.0): ask for look 0 of ped model `model`, which registers that model's kit with the game (as a ped of it
// does), so the clothing items the kit defines can be loaded by key (RE: 0x02795A70 / 0x027A35B0). 1 asked, 0 the model
// has no look or isn't in the game's model list, -1 unavailable. Asked again every few seconds to keep the kit registered.
int pinKit(uint64_t model, std::string* why = nullptr);
#if !(defined(_WIN32) && defined(_MSC_VER))
extern std::set<uint64_t> simPinned;               // simulator: models asked for (the test registers their items)
extern std::function<void(uint64_t)> simPin;
#endif
}  // namespace looks
// One Kerosene per game (instance.cpp): copies of Kerosene in the same game elect one that runs; the others wait.
// Addons (addons.cpp, 0.10.0, pull request #30 by NaVAWU): other plugins that add pages to the menu through
// include\kerosene_addon.h.
namespace addons {
struct Module {
    KeroseneAddonInfoFn info;
    KeroseneAddonInitFn init;
    KeroseneAddonShutdownFn shutdown;  // may be null
    uint64_t base;                     // module base address: one addon per module
    std::string file;
    const KeroseneAddonManifestV1* manifest = nullptr;  // (API 1.3) its static manifest, if it exports one
    const char (*reqs)[KEROSENE_MAX_REQUIRE] = nullptr;  // (API 1.3) its KEROSENE_ADDON_REQUIRES lines, if it exports them
};
int buildMenu();                         // the Addons page
int settingsMenu();                      // Settings > Advanced > Addon Settings (after buildMenu)
int known();                             // addons Kerosene knows of (loaded, or switched off): the main menu lists Addons then
bool load(const Module& m);              // UI fiber: info, then init; false if the addon was rejected
void tick(double now, float dt);         // UI fiber, every frame: the addons' tick functions
void reap(const std::vector<uint64_t>& present);  // addons whose module is no longer loaded are switched off
void scanBegin();                        // (API 1.3) the module scan starts: addons it finds start together at its end
void scanEnd();                          // ... it ended: they start, what they require first (dependencies)
#ifdef _WIN32
void found(HMODULE m, const std::wstring& path);  // the module scan: loads m if it exports kerosene_addon_init
#endif
void shutdown();                         // Kerosene is unloading: call every addon's shutdown
void entitySpawned(int kind, uint64_t model, const Entity& e);  // a ped (KEROSENE_ENTITY_PED) or vehicle Kerosene created; any fiber
void playerModelChanged(uint64_t from, uint64_t to);          // any fiber
std::vector<std::string> dataLines(int kind);                  // lines of active addons: 0 vehicles, 1 peds, 2 scenarios, 3 locations
std::vector<std::pair<std::string, std::string>> themeSources();  // active addons: {id, name}
void event(uint32_t type);                                       // an event without data (KEROSENE_EVENT_*); any fiber
void effectsOff();                                               // UI fiber: what addons changed undone (undo.h), then KEROSENE_EVENT_EFFECTS_OFF (0.15.0)
void teleported(Vector3 at, bool water);                         // any fiber
void readSettings(const util::Ini& ini);   // settings.ini: addons_enabled, addon_job_cap, addon_disabled
void writeSettings(util::Ini& ini);
// The Workshop (0.13.5): the addons Kerosene knows (running, switched off or failed; not one whose file is gone).
struct Loaded {
    std::string id, name, version, file;
    bool running = false;
};
std::vector<Loaded> loaded();
void switchOff(const std::string& id, const std::string& why);  // a version taken off the Workshop: off, and saved as off
void forgetSwitch(const std::string& id);                       // a fresh Workshop install starts switched on
void stopForRemoval(const std::string& id);                     // its shutdown runs and it stops (not saved as off)
void updateReady(const std::string& id, const std::string& version);  // KEROSENE_EVENT_ADDON_UPDATE_READY
std::string diagnosticSummary();                                      // plain-text addon list for diagnostic log export
}  // namespace addons
namespace instance {
bool waitForTurn();          // UI fiber, before anything else: returns once this copy runs the game (WAITs meanwhile)
bool heartbeat(double now);  // UI fiber, every frame: false when another copy took the game over (then wait again)
bool owner();                // this copy runs the game
bool otherCopyOwns();        // any thread: another copy runs the game now (a hot reload's new copy)
void rescan();               // UI fiber: look for new plugins now
void release();              // DllMain detach: give the game back
std::string status();        // Diagnostics
}  // namespace instance
// Entity creation: Kerosene's own path (finds the game's TLS slot itself), then ViceHook's spawn* as fallback.
// Spawn by Hash (hashspawn.cpp, 0.12.0, Spawner > Spawn by Hash): anything the game has by its hash or name: vehicles,
// peds (spawn or become), objects, clothing (wear), vehicle parts (fit), weapons (give), vehicle presets (apply).
namespace hashspawn {
enum { kAuto = 0, kVehicle, kPed, kObject, kClothing, kPart, kWeapon, kPreset, kItem };  // kItem: 0.13.0
int buildMenu();          // the page (created once; other pages link to it)
void preset(int kind);    // a link's Type ("Wear by Hash": kClothing)
// The simulator.
std::string testParse(const std::string& s);  // "0x8AB4E6C3", "0x...16", "name:banshee", "bad", "empty"
void testSet(const std::string& text, int kind);
int testFoundKind();
std::string testFoundLabel();
std::string testFoundWhy();
size_t testResults();
size_t testRecent();
size_t testObjects();
}  // namespace hashspawn
namespace vspawn {
bool vehicle(uint64_t key, Vector3 pos, float heading, Vehicle* out, std::string* why);
bool ped(uint64_t key, Vector3 pos, float heading, Ped* out, std::string* why);
// dynamic (0.14.1): the create's cell 6, GTA V's CREATE_OBJECT "dynamic": off, the game makes a fixed prop with no physics
bool object(uint64_t key, Vector3 pos, Object* out, std::string* why, bool dynamic = false);  // 0.12.0: a prop (Spawn by Hash)
bool giveItem(const Ped& p, uint32_t item, int count, std::string* why);
bool giveItemRaw(const Ped& p, uint32_t item, uint64_t c3, uint64_t c4, uint64_t c5, std::string* why);              // waits: worker fiber only
bool giveItemRawTo(const Ped& p, const uint64_t parent[2], uint32_t item, uint64_t c3, uint64_t c4, uint64_t c5, std::string* why);  // the same, the block's GUID set
// 0.13.0: `quantity` of an item (mode 1: exactly that many); landing 0 add, 1 swap, 2 store; parent {0,0}: the ped.
bool giveQuantity(const Ped& p, const uint64_t parent[2], uint32_t item, int quantity, uint64_t landing, std::string* why);
int slot();
std::string status();  // Diagnostics (0.13.1): vehicles yes / lent / NO, peds ..., objects ...
// 0.13.1: the last vehicle / ped / object create was given up on while the game still had it (it may land later:
// don't ask again), how many such are waiting, and the per-frame watch that removes what they make when they land.
bool lastTimedOut();
size_t pendingLate();
void tickLate(double now);
}
// ============================================================================================
//  HUD widgets (hud.cpp, 0.13.5): what addons draw on the screen (addon API 1.3), each in a box the player places in
//  Settings > HUD Widgets. owner is the addon's record (addons.cpp); every call is on the UI fiber.
// ============================================================================================
namespace hud {
using Handle = uint32_t;
struct Desc {
    std::string id, name, desc;
    float w = 100, h = 100;   // units: 1 = a pixel of a 1080-pixel-tall window at 100%
    int anchor = 0;           // KEROSENE_ANCHOR_*
    float x = 0, y = 0;       // offset from the anchor, units
    float scale = 1, hz = 0;  // first size; draws a second (0: every frame)
    uint32_t flags = 0;       // KEROSENE_HUD_*
};
// Calls the addon's draw function for one frame; false if it faulted (its drawing is dropped).
using DrawFn = std::function<bool(const KeroHudFrameV1&)>;
Handle create(void* owner, const std::string& ownerId, const std::string& ownerName, const Desc& d, DrawFn draw);  // 0: the id is taken
bool remove(void* owner, Handle h);
void removeAll(void* owner);          // the addon stopped: its widgets, pictures and fonts go
int count(void* owner);
bool setVisible(void* owner, Handle h, bool visible);
bool setSize(void* owner, Handle h, float w, float hgt);
bool redraw(void* owner, Handle h);
bool info(void* owner, Handle h, KeroHudInfoV1* out);
// Drawing, in units: only while one of owner's widgets draws (recording(owner)); elsewhere they do nothing.
bool recording(void* owner);
void rect(float x, float y, float w, float h, uint32_t color);
void boxStyled(float x, float y, float w, float h, const KeroBoxStyleV1* style);
void line(float x0, float y0, float x1, float y1, float width, uint32_t color);
void lines(const float* xy, uint32_t n, float width, uint32_t color, bool closed);
void poly(const float* xy, uint32_t n, uint32_t color);
void circle(float cx, float cy, float r, float width, uint32_t color);
void arc(float cx, float cy, float r, float width, float startDeg, float endDeg, uint32_t color);
void textSimple(float x, float y, const char* utf8, float size, uint32_t color, uint32_t flags);
void textStyled(float x, float y, const char* utf8, const KeroTextStyleV1* style);
float measure(const char* utf8, const KeroTextStyleV1* style, float* outHeight);  // anywhere
void image(uint32_t tex, float x, float y, float w, float h, float opacity, uint32_t glow);  // glow 0: a plain picture
void imagePart(uint32_t tex, const float src[4], float x, float y, float w, float h, float opacity);  // SRC: x y w h, its pixels
void gradient(float x, float y, float w, float h, uint32_t from, uint32_t to, bool across, float radius, float line);
void clipBegin(float x, float y, float w, float h, float radius);
void clipEnd();
bool worldToUnits(const float xyz[3], float out[2]);
// Pictures and fonts (handles from 1; fonts from 256), owned by the addon that made them.
uint32_t textureLoad(void* owner, const std::wstring& path);
uint32_t textureCreate(void* owner, uint32_t w, uint32_t h, const uint32_t* rgba);
int textureUpdate(void* owner, uint32_t tex, uint32_t w, uint32_t h, const uint32_t* rgba);
int textureSize(void* owner, uint32_t tex, uint32_t out[2]);
int textureRelease(void* owner, uint32_t tex);
int textureCount(void* owner);
uint32_t fontLoad(void* owner, const std::wstring& dir);
void draw(double now);               // every frame, before the menu: each widget drawn (when due) and shown
int buildMenu();                     // Settings > HUD Widgets
int menu();
void readSettings(const util::Ini& ini);  // hud_enabled, hud_scale, hud_widget.<addon>.<widget>
void writeSettings(util::Ini& ini);
std::vector<std::string> testDrawn();  // the simulator: "<addon>/<widget>" of each widget on screen
int pointIn(void* owner, Handle h, float fx, float fy, float* ux, float* uy);  // 1 in it, 0 not, -1 not shown, -2 not owner's
// (API 1.4) The in-game phone's screen, 512 x 1024: one drawing, an app's or the pill with its name (addon_phone.inl).
bool phoneDraw(void* owner, const std::string& ownerId, const std::string& id, float hz, const DrawFn& draw, double now);  // when it's due. False: it faulted or was removed
void phonePill(const std::string& name);
void phoneRedraw();                    // due with the next phoneDraw
void phoneReplay(bool black);          // between ViceHook's layerBegin and layerEnd
void phoneForget();                    // the app is gone or closed
}  // namespace hud

// pixtex.cpp (0.13.5): a picture from pixels in memory (premultiplied BGRA, 0xAARRGGBB) on any ViceHook: its
// createTextureFromPixels where it has one, else a PNG file in Kerosene\cache\pictures loaded with createTexture.
// update may hand back another id (the picture's other file): use the one it returns. -1 on failure.
namespace pixtex {
bool fromMemory();  // ViceHook takes the pixels itself
int create(const uint32_t* bgra, int w, int h);
int update(int id, const uint32_t* bgra, int w, int h);
}  // namespace pixtex

// gamefont.cpp (0.15.0): the game's own Pricedown, which ViceHook draws from the player's game files. Kerosene ships no
// letters: draw the text in another font while can() is false. The UI fiber only.
namespace gamefont {
bool ready();                      // the first call starts it; false while it's being made and when it can't be had
bool can(const std::string& s);    // ready, and the font has every letter of s
float width(const std::string& s, float track = 0.f);  // in cap heights; track: extra space between letters, the same
// x: the left edge, base: the baseline, cap: the capitals' height, all in the window's pixels; rgba: 0xRRGGBBAA
void draw(const std::string& s, float x, float base, float cap, float track, uint32_t rgba, float winW, float winH);
}  // namespace gamefont

// input.cpp (0.13.5, addon API 1.3): addons' hotkeys (register_hotkey), listed and rebound in Settings > Hotkeys >
// Addon Hotkeys and kept in settings.ini (addon_hotkey.<addon>.<id>), and the input addons read and keep from the game.
namespace input {
struct HotkeyDesc {
    std::string id, name, desc;
    int key = 0, mods = 0, pad = 0;
    uint32_t flags = 0;
};
using HotkeyFn = std::function<void(uint32_t hotkey, uint32_t event)>;  // KEROSENE_HOTKEY_DOWN / UP / REPEATED
uint32_t hotkeyAdd(void* owner, const std::string& ownerId, const std::string& ownerName, const HotkeyDesc& d, HotkeyFn fn);
bool hotkeyRemove(void* owner, uint32_t h);
void removeAll(void* owner);         // its hotkeys, and any input it was keeping from the game
int hotkeyCount(void* owner);
bool hotkeyMine(void* owner, uint32_t h);
uint32_t hotkeyState(void* owner, uint32_t h);  // KEROSENE_INPUT_* this frame
bool hotkeySetEnabled(void* owner, uint32_t h, bool on);
struct HotkeyNow { int key = 0, mods = 0, pad = 0; bool enabled = true; std::string keyText, padText; };
bool hotkeyInfo(void* owner, uint32_t h, HotkeyNow* out);
std::string hotkeyName(uint32_t h);  // its label ("" when gone)
std::string hotkeyHelp(uint32_t h);  // its row's help line
void rebind(uint32_t h);             // press a key (or two pad buttons) for it: its rows in Settings and on the addon's page
std::string valueText(uint32_t h);   // its row's value: "Ctrl+F6 / RB+Left", "-"
void toDefault(uint32_t h);          // Right on its row: the addon's own key and combo
// Kerosene's own hotkeys and Key Bindings ask these before taking a key or a pad combo (mods -1: with any modifiers).
bool keyUsed(int vk, int mods, std::string* who);
bool padUsed(int combo, std::string* who);
int padCombos(int* out, int max);
// Reading input (this frame) and keeping it from the game.
uint32_t keyState(int vk);
int modifiers();
std::string typed();                 // starts collecting on the first call
bool pad(KeroPadStateV1* out);
bool mouse(KeroMouseStateV1* out);
uint32_t capture(void* owner, uint32_t what);  // KEROSENE_CAPTURE_*: those that took
bool blockKey(int vk);
void beginFrame();                   // first in every frame: whether an addon keeps the keyboard is the same for all of it
bool keyboardCaptured();             // an addon keeps the keyboard this frame (Key Bindings pause)
std::string inputName(int key, int mods, int pad);
void tick(double now);               // after the menu: this frame's input, then the hotkeys that were pressed
int menu();                          // Settings > Hotkeys > Addon Hotkeys
void readSettings(const util::Ini& ini);
void writeSettings(util::Ini& ini);
}  // namespace input

namespace nhook     { struct Call { uint64_t* args; uint64_t* ret; int32_t count; };  // what a hooked native gets
                      void shutdown();
                      bool attach(uint32_t rva, void (*stub)(void*), void (**original)(void*)); void detach(uint32_t rva); }  // nhook.cpp
namespace herePrices { void free(bool bothCash = false); void restore(); bool on(); }  // here_prices.cpp: what the Here menus sell costs nothing while one runs

#include "workshop.h"  // the Workshop (0.13.5): wcrypto, json, net and workshop
