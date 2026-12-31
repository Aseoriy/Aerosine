// Kerosene - the Here menus (Barber, Nails, Tattoo, Clothes, Mod Shop): the game's own shop menus where you stand, what their files share.
//   here_script.cpp      the game's script machine: its objects, a call on the story's thread, numbers in its code changed for a while
//   here_shop.cpp        a barber's, nail salon's or tattoo parlour's session from the start to the end
//   here_figure.cpp      the menu's copy of you: finding it, clips and a face for it
//   here_camera.cpp      the camera
//   here_room.cpp        the place: walls, the floor, up from a seat
//   here_nails.cpp       her hands
//   here_tattoo.cpp      the parlour's goods, what is on the copy; here_tattoo_views.cpp: where on the body that is
//   here_tattoo_remove.cpp a tattoo off again, an owned one on again, what a purchase leaves (tattoo_rules.h decides, tattoos.cpp does it)
//   here_looks.cpp       buying a tattoo over another one
//   here_prices.cpp      what they sell is free
//   barber/sync_hook.cpp you stay where you are when a menu closes
//   here_modshop.cpp     the mod shop's menu on your vehicle (here_modshop.h, modshop_extras.h list its files)
//   here_clothes.cpp     Clothes Anywhere: the wardrobe's lists and camera
//   native_wardrobe.cpp  Wardrobe Anywhere, which Clothes Anywhere opens too
#pragma once
#include "kerosene.h"
#include "load_pace.h"

#include <initializer_list>
#include <string>
#include <vector>

#if defined(_WIN32) && defined(_MSC_VER)
namespace nativeWardrobe {
// ---- here_script.cpp. Verified against Xbox Series 1.0.2.1 / build 1794606036; these offsets are build-specific, not public SDK entry points.
constexpr uint32_t kBuild = 1794606036;
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
constexpr uint64_t kObjectTypeMask = 0x00FFFFFFFFFFFFFFull;
template <typename T> T read(uintptr_t address) {
    T value{};
    if (address && !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(address), &value, sizeof(value), nullptr)) return {};
    return value;
}
bool write64(uintptr_t at, uint64_t v);
struct ScriptContext { uintptr_t thread = 0, shared = 0, root = 0; };
ScriptContext currentStoryScript();  // shared 0: no story now
uintptr_t importProgram(uintptr_t root, uint32_t name);
uintptr_t allocation(uintptr_t ptr);
bool typeOk(uintptr_t record);
uintptr_t typeRecord(uintptr_t program, uint32_t index, uint64_t hash);
uintptr_t findOfType(uintptr_t image, ScriptContext script, uint32_t index, uint64_t hash, unsigned* count,
                     std::vector<uintptr_t>* all = nullptr, uintptr_t program = 0, bool* whole = nullptr);  // whole: everything could be read
inline bool isOfType(uintptr_t object, uintptr_t type) { return type && (read<uint64_t>(object) & kObjectTypeMask) == type; }
struct FunctionRef { uint32_t offset, padding; uintptr_t program; };
inline bool vmUncertain = false;  // a call didn't come back as it should: none any more until the game is restarted
bool scriptCallReady();           // this build, and its script call where it should be
bool callOnStoryScript(ScriptContext context, FunctionRef* function, uint32_t count, const uint64_t* arguments, uint32_t returns, uint64_t* result);
bool callShared(uint32_t offset, std::initializer_list<uint64_t> arguments, uint32_t returns = 0, uint64_t* result = nullptr);  // with a look at the story first
// Numbers in the shared program's code: ours for a while, then the game's own again (also before Kerosene unloads). All of them or none.
struct CodeValue { uint32_t at, theirs, ours; bool byte; };
struct CodeSet {
    const char* what;
    std::vector<CodeValue> values;
    uintptr_t code = 0;  // the program's code while they are ours
    bool on(uintptr_t shared);
    bool change(size_t i, uint32_t now);  // while they are ours: another number
    void off();
private:
    bool put(const CodeValue& v, uint32_t was, uint32_t now) const;
};
// ---- here_loading.cpp. Loading as fast as the frames allow (load_pace.h)
void paceStart(CodeSet& set, const char* what, const loadPace::Limits& limits, bool slots);  // before its on()
void paceTick(double now, bool shown, bool quiet);  // every frame; quiet: no menu is open or opens
// ---- here_shop.cpp
constexpr uint32_t kBarberIndex = 0x2B93;  // the barber's controller, which runs all three shops here
constexpr uint64_t kBarberHash = 0x621F871517D46182ull;
constexpr uint64_t kNails = 1, kBarber = 8, kTattoo = 0x100;  // the service (+0x178): the salon's, the barber's; ours: the barber's with the parlour's goods
enum : uint32_t { kReady = 8, kVisible = 0x10, kLeaving = 0x20 };  // a session's flags (+0x80); 4 loading, 0x40 its figure comes
struct HereSession {
    uintptr_t ctl;      // the controller, 0: no menu open
    uint64_t kind;      // the service, also of the next start
    bool jason;
    Vector3 pos;        // where you stood
    float heading;
    double since;       // the first frame, below 0: not yet
    bool seen, shown;   // the session came up; its show step was run
    bool ended;         // the early end was run
    bool aborted;       // it never got ready and was ended
    bool left;          // you left the menu, it didn't just end
};
inline HereSession g_here{0, kBarber, false, {}, 0.f, -1, false, false, false, false, false};
inline bool hereNails() { return g_here.kind == kNails; }
inline bool hereTattoo() { return g_here.kind == kTattoo; }
inline uintptr_t hereSession() { return g_here.ctl ? read<uintptr_t>(g_here.ctl + 0x108) : 0; }
inline uint32_t hereFlags() { const auto s = hereSession(); return s ? read<uint32_t>(s + 0x80) : 0; }
void hereAbort();
bool menuOpen();    // one of the Here menus is open or about to
void hereCamEnd();  // the way back of the last menu's camera ends now: another menu opens
const char* shopName();
// ---- here_figure.cpp. The menu shows a copy of you and hides you
inline Ped g_double{};
inline bool g_meShown = false;  // you are shown yourself, between you and the menu's copy
Ped hereShown(double now);      // the copy, you when there is none
bool clipReady(uint32_t dict);
void clipPlay(Ped p, uint32_t dict, uint32_t clip, float phase, float rate, float blend, bool upper);
void clipsOff();                 // the session is over: nothing posed any more
void hereFace(double now);
void hereFill(double now, bool leaving, uint32_t flags);
void hereNobody(double now);
// ---- here_camera.cpp
struct CamAt { Vector3 p; float pitch, yaw, fov; bool ok; };
struct CamView { float yaw, pitch, dist, fov; };  // where the camera of a menu stands; yaw as you turned it
inline CamView g_view{0.f, -4.f, 1.3f, 40.f};
bool camRad();                          // the game's angles are radians here
CamAt seenCam();                        // what is on the screen
float roomFov(float fov, float want, float dist);
Vector3 calmly(Vector3 from, Vector3 to, float near_, float dt);  // a step on the way: slow within near_ (metres), quick from afar
void camStart();                        // a menu is about to open
void camTick(double now);               // every frame while it is open
void camGoes(double now);               // the way back to the game's camera begins
bool camLeaving();
bool camLeave(double now);              // every frame then; true: there
bool camAway();                         // a camera of the shop's is still far off
void camTakeBack();
bool viewTaken();  // Detached Freecam or Spooner Mode has the view
void camOff();
// ---- here_room.cpp
bool wallBetween(Vector3 from, Vector3 to, int what, Ped but, Vector3* at);  // what: 1 the world, 2 vehicles, 16 objects, -1 all
float floorUnder(Vector3 at, Ped but);  // how far down it is, up to 2 m; below 0: none
float floorBelow(Ped me);               // from the middle of your body: 1.03 m standing (both leads)
void turnToRoom(Ped me, float reach);
float roomBefore(Ped me, float heading, float reach, bool low = false);
// The game's own lock on its shops (here_lock.cpp)
enum class Lock { Free, Pastime, Held };
Lock lockOf(ScriptContext script, uintptr_t ctl);   // who keeps this controller from starting
bool lockPass(ScriptContext script, uintptr_t ctl);  // its next start is taken all the same
void lockTick();
void lockBack();
void openTick(double now);  // the wardrobe waits for the lock (native_wardrobe.cpp)
bool standFirst(Ped me, void (*then)());  // true: you sat, `then` runs once you stand
void standTick(double now);
// ---- here_nails.cpp
void nailPose(double now);
void nailPoseOff();
bool nailsLoad();
CamView nailView();                                              // where its camera stands
constexpr float kNailFocus = 0.05f;                              // the nails are this far before the camera's target
void nailLens(int cam);
Vector3 nailTarget(Ped who, double now, float dt, float* yaw);
// ---- here_tattoo.cpp
extern CodeSet g_parlour, g_makeup;
inline bool g_grillz = false;      // a grill is the last thing put on the copy
inline bool g_teethOff = false;    // the bared teeth would stay for seconds: the barber's face takes over, once
constexpr uint32_t kTattooLucia = 0x3C360116u, kTattooJason = 0x5552F91Cu;
uint32_t hairUpFor(uint32_t own);  // here_tattoo_views.cpp
uint32_t hairTied(uint32_t own);   // the pack your own hairstyle is tied back in, 0: it has none
void tattooTick(double now);
void tattooPose(double now);
void tattooOff();
void tattooViewAnew();
Vector3 tattooTarget(Ped who, double now, float dt, float* yaw, float* dist);
// ---- here_tattoo_remove.cpp
void tattooMarks(const Ped& me, const std::vector<metaped::Worn>& before);  // worker fiber, before the menu opens: no tile says Applied for one that isn't on you
void tattooRemoveTick(double now);  // every frame: a tattoo you wear can be taken off, an owned one goes on, the menu's clothes come off you
bool tattooIsOff(uint32_t item, bool* justOff);  // you took it off, or another one took its place; justOff: with the cursor still on it
uint32_t tattooUnderCursor();
void tattooRemoveOff();
// ---- here_looks.cpp
bool looksReady();             // the game's calls for it go through ours. False: not on this build, or another mod has them
void looksUnload();            // Kerosene is unloaded: what is kept goes
bool looksBetween();           // the game is between the two steps of putting a new look on you
void looksTick(bool session);  // replacing a tattoo: the copies of your look the game needs for it stay long enough
// ---- here_modshop.cpp
void modShopTick(double now);
bool modShopOpen();
bool modShopShown();   // it has loaded, too
// ---- here_clothes.cpp
constexpr double kWardrobeLoad = 60;  // seconds
void clothesOpened(uintptr_t controller);
bool wardrobeOn(uintptr_t controller);  // a session is on
void wardSpot(Ped me);                  // before it opens: you turn to where its camera has room
void wardrobeLoadOn(uintptr_t shared, double more, const char* what = "Clothes Anywhere");  // the lists load quickly, for so long
void wardrobeLoadOff();
bool wardrobeShown();
bool wardrobeThere();  // its lists are on the screen
void loadLimitTick(double now);
void wardCam(double now);
// ---- native_wardrobe.cpp
bool wardrobeRuns(ScriptContext script);  // also one that isn't ours: the safe house's, or one a reload left open. Slow
}  // namespace nativeWardrobe
#endif
