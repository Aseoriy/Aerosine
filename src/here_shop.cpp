// Kerosene - Barber Anywhere, Nails Anywhere, Tattoo Anywhere: the game's own shop menus where you stand, free of charge. The barber's controller (shared
// type 0x2B93) runs all three; it is started the way the game starts a visit: slot 2 (0x8C1E2A, makes the shop record and the session),
// prepare (0x697C01), start (0x8C1CD9, 14 cells with the player's place). On the way out the game would put you at the chair its shop record
// names; barberSync replaces that target with your own place and the exit animation is cleared, so you stay where you are.
#include "here.h"
#include "aero_filter_kits.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include "barber/sync_hook.h"
#include <array>
#include <cstring>

namespace nativeWardrobe {
namespace {
int g_try = 0;              // a menu that ends before you could use it, or never gets ready, is opened once more by itself
double g_again = 0;         // when
double g_lockSince = 0;     // waiting for the game to let go of its shops (a load, a mission): since when
double g_camUntil = 0;      // after a session: our camera stays on until the game's is back near you, till then at the latest
}  // namespace
const char* shopName() { return hereNails() ? "Nails Anywhere" : hereTattoo() ? "Tattoo Anywhere" : "Barber Anywhere"; }
namespace {
void say(const char* what) { util::notify("%s: %s", i18n::tr(shopName()).c_str(), i18n::tr(what).c_str()); }
uint64_t playerEntity(uintptr_t image) {
    const Ped me = game::me();
    constexpr uint8_t kFirst[16] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x56, 0x71, 0x0E, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x1E, 0x48};
    using Bytes = std::array<uint8_t, 16>;
    if (const Bytes now = read<Bytes>(image + 0x350170); memcmp(now.data(), kFirst, sizeof kFirst) != 0) return 0;  // then you're put back at the end instead
    using Resolve = uint64_t (*)(const void*);  // the game's fwGuid -> fwEntity* (1.0.2.1)
    return reinterpret_cast<Resolve>(image + 0x350170)(&me);
}
// The open menu, for the next copy of Kerosene: after a reload it had the game's camera at your back and no pose.
struct HereNote { uint32_t size; int jason; float heading; uint64_t ctl, kind; Vector3 pos; };
HereNote* hereNote() {
    static HereNote* const n = static_cast<HereNote*>(util::keptMemory(L"shophere", sizeof(HereNote)));
    return n;
}
void hereNoteWrite() {
    if (HereNote* n = hereNote()) *n = {g_here.ctl ? uint32_t(sizeof(HereNote)) : 0u, g_here.jason ? 1 : 0, g_here.heading, g_here.ctl, g_here.kind, g_here.pos};
}
bool sessionLives(uintptr_t ctl) {
    const auto s = read<uintptr_t>(ctl + 0x108);
    return s && read<uint32_t>(s + 0x80) != 0;
}
void goodsOn(uintptr_t shared) {
    if (g_here.kind == kBarber) g_makeup.on(shared);
}
void goodsOff() {  // what holds only while a menu is open
    g_makeup.off();
    g_parlour.off();
    wardrobeLoadOff();
    herePrices::restore();
}
void hereUnload() {  // Kerosene unloaded (Insert) with a menu open: the menu goes on, the next copy takes it over
    clipsOff();
    camOff();
    looksUnload();
    // Not left to DllMain: ViceHook can keep an old copy in memory without telling it, and these would stay as they are for good.
    barberSync::remove();
    herePrices::restore();
    nhook::shutdown();
}
// You aren't the one the menu serves any more: the other lead, dead, or in a mission.
const char* notYours() {
    const Ped me = game::me();
    return game::lead() != (g_here.jason ? 1 : 0)            ? "you're someone else now"
           : !game::exists(me) || ENTITY::IS_ENTITY_DEAD(me) ? "you're down"
           : STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()       ? "a character switch"
           : weatherfix::missionOn()                         ? "a mission started"
                                                             : nullptr;
}
}  // namespace

// End a session that never got ready: it stays at flags 4 and blocks every later start. With the session's real end (89FC5C, as the early end):
// the controller's abort (8C26EC) left every later session without menu entries.
void hereAbort() {
    g_here.aborted = jobs::post("Here", [] {  // (the queue can be full: again next frame)
        const auto s = hereSession();
        if (s) util::log("%s: ended before it could be used (%d)", shopName(), callShared(0x89FC5C, {s}, 1) ? 1 : 0);
    });
}
namespace {
// Tattoo Anywhere was open when Kerosene was reloaded: your clothes back once you've left the menu.
void clothesLeft(double now) {
    static int s_step = 0;  // 0 not looked yet, 1 waiting for the menu, 2 only clothes that couldn't be put back yet
    static uint64_t s_ctl = 0;
    if (s_step == 0) {
        s_step = wardrobe::shopLeft(&s_ctl) ? 1 : 2;
        if (s_step == 1) util::log("%s", "Tattoo Anywhere: a reload came before your clothes were back");
        return;
    }
    if (s_step == 2 && !wardrobe::shopOwed(now)) return;  // nearly always: looking for the story's script asks Windows over a hundred times
    if (menuOpen() || !currentStoryScript().shared) return;
    if (s_step == 1 && s_ctl && sessionLives(uintptr_t(s_ctl))) return;
    if (jobs::post("Tattoo Anywhere", [] { wardrobe::shopDressed(); })) s_step = 2;
}

bool hereTakeOver(double now) {  // the menu a reload left open is this copy's from now on. False: not yet
    const HereNote* n = hereNote();
    if (!n || n->size != sizeof(HereNote)) return true;
    const auto script = currentStoryScript();
    if (!script.shared || !npcClothes::alone()) return false;
    const HereNote was = *n;
    const auto ctl = uintptr_t(was.ctl);
    if (!isOfType(ctl, typeRecord(script.shared, kBarberIndex, kBarberHash)) || !sessionLives(ctl)) {  // over meanwhile
        hereNoteWrite();
        return true;
    }
    g_here = {ctl, was.kind, was.jason != 0, was.pos, was.heading, now, true, false, false, false, false};
    g_here.shown = (hereFlags() & kVisible) != 0;
    camStart();
    if (hereTattoo()) g_parlour.on(script.shared);
    else goodsOn(script.shared);
    wardrobeLoadOn(script.shared, 2.0, shopName());
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    if (barberSync::install(image)) barberSync::arm(playerEntity(image));
    herePrices::free();
    util::log("%s: goes on after the reload (flags %X)", shopName(), hereFlags());
    return true;
}
void hereStart();
void hereAgain(double now) {
    if (g_again <= 0 || now < g_again || g_here.ctl) return;
    const double at = g_again;
    g_again = 0;  // (the start may set the next one)
    if (!jobs::post("Here", [] { hereStart(); })) g_again = at;
}
// After a session the game's camera flies back from the shop's chair (up to 10 s): ours stays until none of the shop's cameras is far off
// any more. The gameplay camera's own coordinate is near you all the while, no use as a test.
void hereCamBack(double now) {
    static double s_quiet = 0;
    if (g_camUntil <= 0) return;
    if (viewTaken()) {  // Freecam came on during the way back: nothing left to hand over
        camOff();
        g_camUntil = s_quiet = 0;
        return;
    }
    const bool back = camLeave(now);
    if (camAway()) s_quiet = 0;
    else if (s_quiet == 0) s_quiet = now;
    if (now <= g_camUntil && !(back && s_quiet > 0 && now - s_quiet > 0.1 && now > g_camUntil - 14.5)) return;
    util::log("Here: camera handed back %.1f s after the session", now - (g_camUntil - 15.0));
    camOff();
    g_camUntil = s_quiet = 0;
}
// What the game does for its own customers and not for us: the show step, and the end without the wait for its switch effect
void hereSteps(double now, uint32_t flags) {
    if ((flags & kVisible) != 0) g_here.shown = true;
    if (!g_here.shown && (flags & kReady) != 0) {  // ready, but its show step never came (Lucia)
        g_here.shown = jobs::post("Here", [] {
            const bool ok = callShared(0x17C225, {hereSession()}, 1);
            camTakeBack();  // the show step turns the session's camera at the shop's chair on: ours again at once
            util::log("Here: show step %s", ok ? "run" : "FAILED");
        });
    } else if (!g_here.shown && now - g_here.since > 6.0 && !g_here.aborted) hereAbort();
    // Leaving, the game waits 4 to 5 s before it ends the session and gives control back: the real end (89FC5C) now. Not while flag 2 is
    // still set (it crashed with 2F, never with 2D). Our camera stays on until the session is over, else the shop's shows.
    if (!g_here.ended && (flags & kLeaving) != 0 && (flags & 2) == 0) {
        g_here.ended = jobs::post("Here", [] { if (const auto s = hereSession()) util::log("Here: early end %s", callShared(0x89FC5C, {s}) ? "run" : "FAILED"); });
    }
}
// The game took you away with the menu still open. Its own session is left to the game, only what is ours goes: the camera, the poses, the
// prices, and your clothes come back as soon as they're yours to change (wardrobe::shopDressed).
void hereLost(const char* why) {
    util::log("%s: %s: the menu is the game's now", shopName(), why);
    barberSync::disarm();  // the game may be about to move you
    camOff();
    g_camUntil = 0;
    if (const Ped me = game::me(); g_meShown && game::exists(me)) ENTITY::SET_ENTITY_VISIBLE(me, TRUE);
    g_meShown = false;
    goodsOff();
    if (hereTattoo()) tattooOff();
    nailPoseOff();
    clipsOff();
    g_here.ctl = 0;
    g_again = 0;
    hereNoteWrite();
}
void hereOver(double now) {  // the session is gone: everything as before it
    camGoes(now);
    g_camUntil = now + 15.0;
    const Ped me = game::me();
    if (g_meShown || !ENTITY::IS_ENTITY_VISIBLE(me)) ENTITY::SET_ENTITY_VISIBLE(me, TRUE);
    g_meShown = false;
    barberSync::disarm();
    const Vector3 at = game::coords(me);
    const bool away = game::dist(at, g_here.pos) > 3.f;  // only if the hook couldn't keep you here
    if (away) {
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, g_here.pos, FALSE, FALSE, FALSE, -1.0f);  // no offset: it is the ped's own coordinate
        ENTITY::SET_ENTITY_HEADING(me, g_here.heading);
    }
    util::log("%s: session over %s", shopName(), away ? "away from the start: put back" : "where it began");
    goodsOff();
    if (hereTattoo()) tattooOff();
    nailPoseOff();
    clipsOff();
    g_here.ctl = 0;
    hereNoteWrite();
    if (g_here.left || (!g_here.aborted && now - g_here.since > 6.0)) return;
    util::log("%s: the menu ended by itself (try %d, never ready %d)", shopName(), g_try, g_here.aborted ? 1 : 0);
    if (g_try == 1) g_again = now + 1.5;
    else say("the menu didn't come up. Try again in a moment");
}
}  // namespace

void hereTick(double now) {  // every frame (wardrobe::tick)
    static const bool s_unload[] = {util::onPluginUnload([] { aerofilterkits::reset(); npcClothes::stop(); }),  // the outfit covers sit in front of its hook; its thread ends at once, so this copy is gone before the next needs the hooks
                                    util::onPluginUnload(&hereUnload)};
    (void)s_unload;
    static bool s_taken = false;
    if (!s_taken) s_taken = hereTakeOver(now);
    hereAgain(now);
    clothesLeft(now);
    modShopTick(now);
    loadLimitTick(now);
    paceTick(now, modShopOpen() ? modShopShown() : g_here.ctl ? (hereFlags() & kVisible) != 0 : wardrobeThere(), !menuOpen());
    standTick(now);
    wardCam(now);
    hereCamBack(now);
    if (barberSync::takeReplaced()) {  // the exit was kept here: no exit animation either
        TASK::CLEAR_PED_TASKS_IMMEDIATELY(game::me(), FALSE, FALSE);
        util::log("%s", "Here: the exit stays where you stand");
    }
    looksTick(g_here.ctl && hereTattoo());
    lockTick();
    openTick(now);
    if (!g_here.ctl) {
        if (herePrices::on() && !modShopOpen() && !jobs::busy()) herePrices::restore();  // whatever ended the menu
        return;
    }
    if (g_here.since < 0) g_here.since = now;
    static double s_takenAt = 0;  // for a moment only it can be a glitch
    const char* const taken = notYours();
    if (!taken) s_takenAt = 0;
    else if (s_takenAt == 0) s_takenAt = now;
    if (taken && now - s_takenAt > 0.5) {
        s_takenAt = 0;
        return hereLost(taken);
    }
    // Another save was loaded: the controller went with its story
    static double s_type = 0;
    if (now - s_type > 0.5) {
        s_type = now;
        const auto shared = currentStoryScript().shared;
        if (shared && !isOfType(g_here.ctl, typeRecord(shared, kBarberIndex, kBarberHash))) return hereLost("the story was loaded anew");
    }
    // Ended before it was ready, the session stays on the controller: the camera stood still and every later start found a menu open
    static double s_dead = 0;
    // (it may even stay alive when the call to end it failed: given up after 5 s, else you'd stay in underwear and the prices at 0)
    static double s_abort = 0;
    if (!g_here.aborted) s_abort = 0;
    else if (s_abort == 0) s_abort = now;
    if (!g_here.aborted || (sessionLives(g_here.ctl) && now - s_abort < 5.0)) s_dead = 0;
    else if (s_dead == 0) s_dead = now;
    const bool on = hereSession() != 0 && !(s_dead > 0 && now - s_dead > 1.0);
    const uint32_t flags = on ? hereFlags() : 0;
    static uint32_t s_flags = ~0u;
    if (flags != s_flags) util::log("%s: %.2f s session flags %X", shopName(), now - g_here.since, s_flags = flags);
    if (!on) {
        if (g_here.seen || now - g_here.since > 10) hereOver(now);
        return;
    }
    if ((flags & kLeaving) != 0) g_here.left = true;
    if (g_here.seen) {
        if ((flags & kLeaving) != 0) camGoes(now);
        if (!camLeaving()) {  // not on you, once the copy is gone
            hereNobody(now);
            if (hereNails()) nailPose(now);
            else hereFace(now);
            if (hereTattoo()) { tattooTick(now); tattooPose(now); }
        }
        wardrobeLoadOn(0, 2.0);  // the lists load quickly as long as the menu is open
        if (camLeaving() || g_meShown || now - g_here.since < 3.0) hereFill(now, camLeaving(), flags);
        if (camLeaving()) camLeave(now);
        else camTick(now);
    }
    g_here.seen = true;
    hereSteps(now, flags);
}

bool hereBusy() { return g_here.ctl || g_again > 0; }
Ped menuCopy() { return g_here.ctl && !(g_double == Ped{}) && !(g_double == game::me()) && ENTITY::DOES_ENTITY_EXIST(g_double) ? g_double : Ped{}; }
bool menuOpen() { return g_here.ctl || g_again > 0 || modShopOpen() || wardrobeShown(); }
void hereCamEnd() {
    if (g_camUntil <= 0) return;
    camOff();
    g_camUntil = 0;
}
void hereOpen(uint64_t kind) {  // from the menu's rows: the kind only changes when nothing is open, the running menu goes by it
    if (g_again > 0 || (g_here.ctl && !g_here.shown)) return say("still opening, one moment");
    if (menuOpen()) return util::notify("%s", "A menu is already open");
    g_here.kind = kind;
    g_try = 0;
    g_lockSince = 0;
    hereStart();
}
namespace {
void hereStart() {
    const auto me = game::me();
    const int lead = game::lead();  // 1 Jason, 0 Lucia
    const bool jason = lead == 1;
    if (vmUncertain) return say("restart the game before retrying");
    if (!scriptCallReady()) return say("this game build isn't supported");
    if (!game::exists(me) || game::exists(game::vehicle())) return say("on foot, please");
    if (lead != 0 && lead != 1) return say("as Jason or Lucia, please");
    if (jason && hereNails()) return say("the nail salon only serves Lucia");  // the game has no manicure for Jason
    if (!npcClothes::alone()) return say("one moment, Aerosine was just reloaded. Try again in a few seconds");  // its hooks are still in
    const auto script = currentStoryScript();
    if (!script.shared) return say("the story isn't ready");
    if (ENTITY::IS_ENTITY_DEAD(me)) return;
    if (standFirst(me, hereStart)) return;
    // on the phone the session never gets ready, and putting the phone away by clearing tasks didn't help
    if (PED::IS_PED_RUNNING_MOBILE_PHONE_TASK(me, FALSE)) return say("put the phone away first");
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    unsigned count = 0;
    const auto ctl = findOfType(image, script, kBarberIndex, kBarberHash, &count);
    if (!ctl || count != 1) {
        util::log("%s: %u barber controller(s)", shopName(), count);
        return say("not available here right now (near a barber's, try a few steps away)");
    }
    if (sessionLives(ctl) || g_here.ctl || modShopOpen() || wardrobeRuns(script)) return say("a shop menu is already open");
    const Lock lock = lockOf(script, ctl);
    if (lock == Lock::Held) {
        const double now = util::now();
        if (g_lockSince == 0) util::log("%s: the game keeps its shops closed: waiting", shopName()), say("one moment, the game is still busy ..."), g_lockSince = now;
        if (now - g_lockSince < 10.0) { g_again = now + 0.5; return; }
        g_lockSince = 0;
        return say("the game keeps its shops closed right now (a mission or a scene). Try again after it");
    }
    g_lockSince = 0;
    if (weatherfix::missionNow() == 1) return say("not in a mission or activity");
    if (hereTattoo() && !looksReady()) return say("another mod has changed the same part of the game. Not opened: a tattoo over another one could break your look");
    failsafe::shopOpens();
    if (!failsafe::shopWhole()) return say("your character has no head or body. First: Model Changer > Restore Character");
    if (++g_try > 1) TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);  // whatever kept the first one from opening
    say("opening the menu ...");
    hereCamEnd();
    g_here.jason = jason;
    g_double = Ped{};
    camStart();
    turnToRoom(me, 1.8f);
    const uint32_t store = hereTattoo() ? (jason ? kTattooJason : kTattooLucia) : hereNails() ? 0x817A7937u : jason ? 0x50D3744Eu : 0x1546FB62u;
    if (const int n = wardrobe::stockStore(store, jason)) util::log("%s: %d styles of passers-by on the shelves", shopName(), n);
    if (hereTattoo()) {
        std::vector<metaped::Worn> before;
        metaped::worn(me, &before);
        if (!wardrobe::shopUnderwear()) util::log("%s", "Tattoo Anywhere: stays dressed");
        wardrobe::shopHairUp(&hairUpFor, &hairTied);
        tattooMarks(me, before);
        if (!g_parlour.on(script.shared)) return wardrobe::shopDressed(), say("this game build isn't supported");
    }
    if (!barberSync::install(image)) util::log("%s", "Here: the exit hook could not be placed (you'll be put back instead)");
    goodsOn(script.shared);
    if (hereNails()) nailsLoad();
    wardrobeLoadOn(script.shared, 62.0, shopName());  // its lists too: a few pieces a frame otherwise
    const uint64_t kind = hereTattoo() ? kBarber : g_here.kind;
    write64(ctl + 0x170, 0);
    write64(ctl + 0x178, kind);
    // The place value the safe-house mirror passes
    std::vector<uintptr_t> places;
    unsigned n = 0;
    findOfType(image, script, 0x65B6, 0xE3584E8272D80787ull, &n, &places);
    const uint32_t place = n == 1 ? read<uint32_t>(places[0] + 0x6E8) : 0x3F5B84Fu;
    const Vector3 pos = game::coords(me);
    const auto pair = [](float lo, float hi) { uint64_t v; const float f[2] = {lo, hi}; memcpy(&v, f, 8); return v; };
    uint32_t camBits;
    const float camHi = 0.8575f;
    memcpy(&camBits, &camHi, 4);
    if (lock == Lock::Pastime) util::log("%s: past the lock of a pastime: %d", shopName(), lockPass(script, ctl) ? 1 : 0);
    const bool ok = callShared(0x8C1E2A, {ctl}) && callShared(0x697C01, {ctl, place, 0, 0}, 1) &&
                    callShared(0x8C1CD9, {ctl, 0, kind, 0xC016C8B4u, 0, pair(pos.x, pos.y), pair(pos.x, pos.z), 0, 0, jason ? kJason : kLucia,
                                          uint64_t(camBits) << 32 | 0xB10, 0x7D6326AA6D4C87F4ull, 0, read<uintptr_t>(ctl + 0xE8)}, 1);  // +0xE8: the shop record
    if (!ok) return lockBack(), goodsOff(), wardrobe::shopDressed(), say("the script call failed; restart the game");
    g_meShown = false;
    if (hereTattoo()) wardrobe::shopMenuIs(ctl);
    g_here = {ctl, g_here.kind, jason, pos, game::heading(me), -1, false, false, false, false, false};
    hereNoteWrite();
    barberSync::arm(playerEntity(image));
    herePrices::free();  // the session's styles cost nothing (the item database's prices at 0, put back at its end)
    util::log("%s: started at %.2f %.2f %.2f (controller %llX)", shopName(), pos.x, pos.y, pos.z, static_cast<unsigned long long>(ctl));
}
}  // namespace
}  // namespace nativeWardrobe
#endif  // (the simulator's: native_wardrobe.cpp)
