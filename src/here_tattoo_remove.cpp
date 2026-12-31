// Kerosene - Tattoo Anywhere: taking a tattoo off, putting an owned one on again, and what a purchase leaves behind.
// The barber's menu, which sells the parlour's goods here, has a prompt for taking off only on its nail and make-up pages. That prompt is
// shown on a tattoo you wear, with the game's own word for it (Remove); its button (Y, or whatever the game has on it) takes the tattoo off your
// body. It stays yours: its tile says Owned, and Apply puts it on again.
// A tile says Applied by the mark for worn in your inventory alone. One that's marked but isn't on you can't be applied: the game takes the press
// for done. So the marks are put right as the menu opens and for the tile under the cursor, and what can't be worn together with the new one
// comes off (the game only does that for a bought one). A press that led to nothing is made good (tattoos::wear), and so is one on a tattoo
// that's yours but not on you: the page takes none there.
// A purchase goes on in two steps, and the menu gets the looks of all its tiles ready between them, without the new one: the next tile then took
// that one off you again. So those looks are made again once it's on. Buying one over another the game takes the old one off, deletes it and
// dresses you anew, with trousers on bare legs. So its question what the new one replaces gets "nothing" for an answer, and the old one
// is taken off here: no new look, no trousers, and the old one stays yours. (Trousers that come all the same go again, and are never kept.)
#include "here_tattoo_views.h"
#include "tattoo_rules.h"
#include "tattoos.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <atomic>
#include <functional>
#include <set>
#include <utility>
#include <vector>

namespace nativeWardrobe {
namespace {
constexpr uint64_t kPageHash = 0xBAA9445A745EAA01ull;  // the page of tiles
constexpr uint32_t kPromptShown = 0x29B272, kPromptOn = 0x29B1BB, kPromptText = 0x29B342;  // (the page's UI model, on / a text)
constexpr uint32_t kReload = 0x78567D;                 // (what the page shows, quietly): its tiles again, as after a purchase
constexpr uint64_t kTryOnHash = 0xEA6BA1171ED1D9DDull;  // the part that puts what is under the cursor on the copy
constexpr uint32_t kForgetLooks = 0x74E14F;            // (that part, 0): the looks it got ready for the tiles go, the next ones are made of what is on now
constexpr uint32_t kRemoveText = 0x69E7F78Fu;          // the game's own "Remove"
constexpr uint32_t kRemoveControl = 0xD596CFB0u;       // INPUT_GAME_MENU_EXTRA_OPTION, the prompt's own
constexpr uint32_t kReason = 0xC2BB4AFAu;              // the one the game's shops give when they mark something worn
constexpr uint32_t kAcceptControls[] = {0x43DBF61Fu, 0xC7B5340Au};  // INPUT_GAME_MENU_ACCEPT, INPUT_FRONTEND_ACCEPT
constexpr uint32_t kReplacesRva = 0x3E85850u;          // 0xE7622B4886266059(item, slot out, slots out): what a new tattoo takes the place of
constexpr uint32_t kGrillSlot = 0xB1B19590u, kTeeth = 0x96EDAE5Cu;
enum : uint32_t { kEquipping = 1, kBuying = 4, kAtIt = 7, kMarked = 8 };  // the page's flags
struct Page {
    uintptr_t at = 0, model = 0;
    uint32_t item = 0;             // under the cursor
    uint32_t mark = 0, flags = 0;  // what the last press was for
};
Page pageNow() {
    // the controller's list of pages, the open one, and in it the part that puts what is under the cursor on the copy
    const auto at = read<uintptr_t>(read<uintptr_t>(g_here.ctl + 0x78) + 0x48);
    const auto type = uintptr_t(read<uint64_t>(at) & kObjectTypeMask);
    if (!at || !typeOk(type) || read<uint64_t>(type + 0x10) != kPageHash) return {};
    const auto tryOn = read<uintptr_t>(at + 0x40);
    const uint32_t flags = read<uint32_t>(at + 0xAC);
    return {at, read<uintptr_t>(at + 8), tryOn ? read<uint32_t>(tryOn + 0xAC) : 0, (flags & (kAtIt | kMarked)) ? read<uint32_t>(at + 0xA4) : 0, flags};
}
void clearMark(uint32_t item) {  // the page takes a press on that tile again
    const Page p = pageNow();
    if (!p.at || (p.flags & kAtIt) || p.mark != item) return;
    write64(p.at + 0xA0, read<uint32_t>(p.at + 0xA0));
    write64(p.at + 0xA8, read<uint64_t>(p.at + 0xA8) & ~(uint64_t(kMarked) << 32));
}
bool reload() {
    const Page p = pageNow();
    const auto goods = p.at ? read<uintptr_t>(p.at + 0x48) : 0;
    return goods && callShared(kReload, {goods, 0});
}
bool tilesAgain() {
    const Page p = pageNow();
    const auto tryOn = p.at ? read<uintptr_t>(p.at + 0x40) : 0;
    const auto type = uintptr_t(read<uint64_t>(tryOn) & kObjectTypeMask);
    return tryOn && typeOk(type) && read<uint64_t>(type + 0x10) == kTryOnHash && callShared(kForgetLooks, {tryOn, 0}) && reload();
}

std::vector<metaped::Worn> g_worn;  // on you, as last read
const metaped::Worn* find(const std::vector<metaped::Worn>& w, uint32_t item) {
    const auto it = std::find_if(w.begin(), w.end(), [item](const metaped::Worn& x) { return item && x.item == item; });
    return it == w.end() ? nullptr : &*it;
}
bool wears(const Ped& who, uint32_t item) {
    std::vector<metaped::Worn> w;
    return metaped::worn(who, &w) && find(w, item);
}
// What Remove is offered for. A grill only while there are teeth under it: without them the mouth would stay empty.
bool removable(uint32_t item) {
    const metaped::Worn* x = find(g_worn, item);
    if (!x || !tattoos::bodyArt(x->cat)) return false;
    return x->cat != kGrillSlot || std::any_of(g_worn.begin(), g_worn.end(), [](const metaped::Worn& y) { return y.cat == kTeeth; });
}
// Whom and which menu a job was meant for: by the time it runs you can be the other lead, or the menu closed and another one open.
struct For {
    Ped me = game::me();
    int lead = game::lead();
    uintptr_t session = hereSession();
    bool closed = false;  // for after the menu
    bool still() const {
        if (lead < 0 || game::lead() != lead || !(game::me() == me) || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return false;
        return closed || (session && hereTattoo() && lead == (g_here.jason ? 1 : 0) && hereSession() == session);
    }
};

// What a tattoo being bought replaces, as the game asks it: nothing. (Asked on the script's own thread, between two of our frames.)
void (*g_replaces)(void*) = nullptr;
bool g_answering = false;
std::atomic<uint64_t> g_slots[2] = {};  // the tattoos under the cursor and pressed: item << 32 | slot
std::atomic<uint32_t> g_spared{0};
std::atomic<double> g_acceptAt{-10};    // the last press of Apply
void replacesStub(void* c) {
    const auto* call = static_cast<const nhook::Call*>(c);
    if (call && call->args && call->ret && call->count >= 0 && hereTattoo()) {
        const uint32_t item = uint32_t(call->args[0]);
        uint32_t slot = 0;
        for (const auto& s : g_slots) if (const uint64_t v = s; item && uint32_t(v >> 32) == item) slot = uint32_t(v);
        const Page p = slot && call->args[1] ? pageNow() : Page{};
        if (p.at && ((p.mark == item && (p.flags & kAtIt)) || (p.item == item && util::now() - g_acceptAt < 1.0))) {
            *reinterpret_cast<uint32_t*>(call->args[1]) = slot;
            call->ret[0] = 1;
            g_spared = item;
            return;
        }
    }
    g_replaces(c);
}
void answer(bool on) {
    static bool s_asked = false;  // once a menu
    if (on == s_asked) return;
    s_asked = on;
    if (g_answering) nhook::detach(kReplacesRva);
    g_answering = on && nhook::attach(kReplacesRva, replacesStub, &g_replaces);
    if (on && !g_answering) util::log("%s", "Tattoo Anywhere: the game's question what a tattoo replaces can't be answered: it dresses you anew for each");
}

tattoorules::RemoveKey g_key;
tattoorules::ApplyKey g_apply;
tattoorules::GaveBack g_gaveBack;  // went off with a purchase and were put back
tattoorules::Press g_press;
tattoorules::Watch g_watch;
tattoorules::Tries g_clothesTries, g_markTries;
uintptr_t g_page = 0, g_textOn = 0;  // the page; its model that has the text
uint32_t g_justOff = 0;              // you took it off, and the cursor is still on it
bool g_busy = false;                 // a job of ours is under way
double g_postNext = 0, g_wornNext = 0, g_promptNext = 0, g_markNext = 0, g_markSince = 0, g_clothesSince = 0;
int g_promptFails = 0;
uint32_t g_markItem = 0, g_promptItem = 0;
std::set<uint32_t> g_clothes;  // the menu's clothes that were on you

bool job(double now, std::function<void(const For&)> fn) {
    if (now < g_postNext) return false;
    g_busy = jobs::post("Tattoo Anywhere", [fn = std::move(fn), whom = For()] {
        if (whom.still()) fn(whom);
        else util::log("%s", "Tattoo Anywhere: someone else now, or another menu: nothing done");
        g_busy = false;
        g_markNext = 0;
    });
    if (!g_busy) g_postNext = now + 1.0;  // the queue is full, and the player was told
    return g_busy;
}
std::string listed(const std::vector<uint32_t>& items) {
    std::string s;
    for (const uint32_t i : items) s += util::fmt(" %08X", i);
    return s.empty() ? " none" : s;
}
void mark(const Ped& me, uint32_t item, bool on) {  // worn or not in the inventory; the item stays there
    wardrobe::Contents c;
    if (!wardrobe::load(me, &c, nullptr)) return;
    for (const wardrobe::Owned& o : c.items) {  // (there can be more than one of it: one marked is enough, none is needed for not worn)
        if (o.item != item || o.worn == on) continue;
        wardrobe::equip(c.inv, o.guid, on, kReason);
        if (on) return;
    }
}
void cameOff(const For& whom, const std::vector<uint32_t>& items) {  // for good: nothing brings them back
    for (const uint32_t i : items) {
        tattoos::tookOff(whom.lead, i);
        g_watch.ours(i, false);
    }
}
void wentOn(const For& whom, uint32_t item) {
    g_gaveBack.given.erase(item);
    tattoos::putOnNow(whom.lead, item);
    g_watch.ours(item, true);
}

// The clothes the menu put on you. False: some are still on.
bool clothesOffYou(const For& whom) {
    std::vector<metaped::Worn> w;
    if (!metaped::worn(whom.me, &w)) return false;
    std::vector<uint32_t> extras = wardrobe::shopExtras(w);
    if (extras.empty()) return true;
    wardrobe::shopNoteExtras(extras);
    const std::string which = listed(extras);
    std::string why;
    for (const uint32_t i : extras) metaped::removeItem(whom.me, i, &why);
    for (int i = 0; i < 20 && !extras.empty() && whom.still(); ++i) {
        WAIT(50);
        if (metaped::worn(whom.me, &w) && !w.empty()) extras = wardrobe::shopExtras(w);
    }
    util::log("Tattoo Anywhere: the menu's clothes off you:%s: %s%s", which.c_str(), extras.empty() ? "ok" : "still on: ", extras.empty() ? "" : why.c_str());
    return extras.empty();
}
// Which of them are gone for sure: one read by half is no reason to take anything off for good.
std::set<uint32_t> surelyGone(const For& whom, const std::set<uint32_t>& gone) {
    if (gone.empty()) return gone;
    tattoorules::Missing m;
    for (int i = 0; i < 40 && whom.still(); ++i) {
        WAIT(50);
        std::vector<metaped::Worn> w;
        if (!metaped::worn(whom.me, &w) || w.empty()) { m.same = 0; continue; }
        std::set<uint32_t> missing;
        for (const uint32_t g : gone) if (!find(w, g)) missing.insert(g);
        if (!m.sure(missing, looksBetween())) continue;
        for (const uint32_t g : gone) if (!missing.count(g)) g_watch.ours(g, true);  // it was on you all the time
        return missing;
    }
    util::log("Tattoo Anywhere: what went off you isn't clear, nothing is changed for it:%s", listed({gone.begin(), gone.end()}).c_str());
    return {};
}
// After the game put something on you, or took it off.
void putRight(const For& whom, const std::vector<uint32_t>& fresh, const std::set<uint32_t>& gone) {
    const Ped me = whom.me;
    const auto still = [&whom] { return whom.still(); };
    if (!whom.closed) clothesOffYou(whom);
    std::vector<uint32_t> on, bought;  // bought: yours now, also one that's off you again already
    for (const uint32_t item : fresh) {
        tattoos::State st;
        bool ok = false;
        for (int i = 0; i < 20 && whom.still(); ++i) {  // the inventory can be a moment behind
            ok = tattoos::state(me, item, &st);
            if (ok && st.on && st.owned && st.equipped) break;
            WAIT(50);
        }
        if (!whom.still()) return;
        // With no copy the menu shows its tiles on you: not yours is only tried on.
        const bool shownOnYou = !whom.closed && hereShown(util::now()) == me;
        const auto came = ok ? tattoorules::cameOn(st.on, st.owned, st.equipped, tattoos::isOff(whom.lead, item), shownOnYou) : tattoorules::Came::Leave;
        util::log("Tattoo Anywhere: %08X came onto you: on %d, yours %d, marked worn %d: %s", item, st.on, st.owned, st.equipped,
                  came == tattoorules::Came::Keep ? "it stays" : came == tattoorules::Came::Off ? "you had taken it off: off again" : "left alone");
        if (came == tattoorules::Came::Off) {
            tattoos::remove(me, item, still);
            cameOff(whom, {item});
        }
        if (came == tattoorules::Came::Keep || (ok && st.owned && !st.on)) bought.push_back(item);
        if (came != tattoorules::Came::Keep) continue;
        tattoos::putOnNow(whom.lead, item);
        g_gaveBack.given.erase(item);
        on.push_back(item);
    }
    for (auto it = on.rbegin(); it != on.rend(); ++it) {  // the newest first: it wins over the ones before it
        if (!whom.still()) return;
        if (!tattoos::is(tattoos::slotOf(*it)) || !wears(me, *it)) continue;
        const tattoos::Done d = tattoos::makeRoom(me, *it, still);
        cameOff(whom, d.off);
        if (!d.ok || !d.off.empty())
            util::log("Tattoo Anywhere: made room for %08X: %s%s, came off:%s", *it, d.ok ? "ok" : "NOT all: ", d.ok ? "" : d.why.c_str(), listed(d.off).c_str());
    }
    for (const uint32_t item : surelyGone(whom, gone)) {
        if (!whom.still()) return;
        const uint32_t slot = tattoos::slotOf(item);
        tattoos::State st;
        std::vector<metaped::Worn> w;
        if (!tattoos::bodyArt(slot) || !tattoos::state(me, item, &st) || !metaped::worn(me, &w) || w.empty()) continue;
        // (also by one that's new and off again already: the game deleted this one for it)
        const bool replaced = std::any_of(w.begin(), w.end(), [&](const metaped::Worn& x) { return tattoos::bodyArt(x.cat) && tattoos::clash(item, x.item); }) ||
                              std::any_of(bought.begin(), bought.end(), [&](uint32_t f) { return tattoos::clash(item, f); });
        const bool part = std::any_of(bought.begin(), bought.end(), [&](uint32_t f) { return tattoos::samePart(slot, tattoos::slotOf(f)); });
        if (tattoos::is(slot) && tattoorules::comesBack(st.on, tattoos::isOff(whom.lead, item), replaced) &&
            tattoorules::giveBack(g_gaveBack.tried(item, util::now()), part, gone.size())) {
            g_gaveBack.gave(item, util::now());
            const tattoos::Done d = tattoos::giveBack(me, item, still);
            cameOff(whom, d.off);
            if (d.ok) g_watch.ours(item, true);
            util::log("Tattoo Anywhere: %08X went off you with a purchase, and nothing that replaces it is on: %s%s", item, d.ok ? "on again" : "it stays off: ", d.ok ? "" : d.why.c_str());
        } else if (tattoorules::goesForGood(st.on, replaced, tattoos::is(slot))) {
            tattoos::remove(me, item, still);  // not worn in the inventory either, and nothing brings it back
            cameOff(whom, {item});
            util::log("Tattoo Anywhere: %08X went off you: %s", item, st.owned ? "it stays yours" : "the game replaced it");
        }
    }
    if (whom.closed || !whom.still()) return;
    if (!tilesAgain()) util::log("%s", "Tattoo Anywhere: the tiles stay as they were");
}
void takeOff(const For& whom, uint32_t item) {
    const Ped me = whom.me;
    clearMark(item);  // before it's off: the mark isn't a press that failed
    g_press.done(item);
    const tattoos::Done d = tattoos::remove(me, item, [&whom] { return whom.still(); });
    if (!d.ok) {
        util::log("Tattoo Anywhere: %08X didn't come off you: %s", item, d.why.c_str());
        if (whom.still()) util::notify("%s", i18n::tr("Tattoo Anywhere: it didn't come off. Try again").c_str());
        return;
    }
    cameOff(whom, {item});
    if (!whom.still()) return;
    if (g_grillz && tattoos::slotOf(item) == kGrillSlot) { g_grillz = false; g_teethOff = true; }  // the mouth closes again
    if (pageNow().item == item) g_justOff = item;
    const Ped copy = hereShown(util::now());
    std::string why;
    const bool off = copy == me || !wears(copy, item) || metaped::removeItem(copy, item, &why);
    const bool again = tilesAgain();
    tattoos::State st;
    const bool ok = tattoos::state(me, item, &st);
    util::log("Tattoo Anywhere: %08X is off you, the picture %s%s, yours %d, marked worn %d%s, tiles %s", item, off ? "too" : "NOT: ", off ? "" : why.c_str(), st.owned,
              st.equipped, ok ? "" : " (not read)", again ? "again" : "as they were");
}
void putOn(const For& whom, uint32_t item) {  // its tile was pressed, and it didn't go on
    const Ped me = whom.me;
    tattoos::State st;
    bool ok = tattoos::state(me, item, &st);
    if (ok && st.on && (st.equipped || !(hereShown(util::now()) == me))) return;  // (with no copy of you there it's only tried on)
    const uint32_t slot = tattoos::slotOf(item);
    if (ok && !st.owned && tattoos::bodyArt(slot) && herePrices::on()) {  // the page didn't sell it, and it's free here: yours all the same
        int kept = 0, refused = 0;
        const int r = wallet::addItems(me, &item, 1, &kept, &refused, true);
        for (int i = 0; i < 20 && kept && !st.owned && whom.still(); ++i) { WAIT(50); ok = tattoos::state(me, item, &st); }
        util::log("Tattoo Anywhere: %08X wasn't sold: added to what's yours: transaction %d, %d kept, %d without a slot, yours %d", item, r, kept, refused, st.owned);
        if (!whom.still()) return;
    }
    if (!ok || !st.owned || !tattoos::bodyArt(slot)) {
        clearMark(item);
        return util::log("Tattoo Anywhere: the press on %08X led to nothing: read %d, yours %d, slot %08X", item, ok, st.owned, slot);
    }
    const tattoos::Done d = tattoos::wear(me, item, [&whom] { return whom.still(); });
    cameOff(whom, d.off);
    util::log("Tattoo Anywhere: the press on %08X led to nothing (marked worn %d): %s%s, came off:%s", item, st.equipped, d.ok ? "put on" : "NOT put on: ",
              d.ok ? "" : d.why.c_str(), listed(d.off).c_str());
    if (d.ok) wentOn(whom, item);
    if (!whom.still()) return;
    clothesOffYou(whom);
    if (!d.ok) {
        clearMark(item);
        util::notify("%s", i18n::tr("Tattoo Anywhere: it didn't go on. Try again").c_str());
    }
    tilesAgain();
}
void prompt(const Page& p, bool on) {
    const char* what = "";
    if (on && g_textOn != p.model) {
        const uint64_t text = vh::invoke<uint64_t>(0x2383CE86E9D52467ull, 0, kRemoveText, 0);  // _CREATE_LOCALIZED_TEXT
        if (!text || !callShared(kPromptText, {p.model, text})) what = ": NO text";
        else {
            g_textOn = p.model;
            util::log("Tattoo Anywhere: the prompt's text is %08X", read<uint32_t>(read<uintptr_t>(p.model + 0x98) + 0x28));
        }
    }
    const bool ok = !*what && callShared(kPromptShown, {p.model, on}) && callShared(kPromptOn, {p.model, on});
    if (!ok && !*what) what = ": FAILED";
    if (ok || g_promptFails < 3) util::log("Tattoo Anywhere: Remove %s for %08X%s", on ? "shown" : "hidden", p.item, what);
    if (ok) { g_promptFails = 0; return; }
    g_promptNext = util::now() + (++g_promptFails < 3 ? 1.0 : 5.0);
    if (g_promptFails == 3 && on) util::notify("%s", i18n::tr("Tattoo Anywhere: the Remove button can't be shown here. Take it off in the Wardrobe").c_str());
}

void look(double now) {  // what is on you
    if (now < g_wornNext || game::lead() != (g_here.jason ? 1 : 0)) return;
    g_wornNext = now + 0.05;
    std::vector<metaped::Worn> w;
    if (!metaped::worn(game::me(), &w) || w.empty()) return;
    std::set<uint32_t> art;
    for (const auto& x : w) if (x.item && tattoos::bodyArt(x.cat)) art.insert(x.item);
    g_watch.see(art, now);
    const std::vector<uint32_t> extras = wardrobe::shopExtras(w);
    if (std::any_of(extras.begin(), extras.end(), [](uint32_t i) { return !g_clothes.count(i); })) {
        util::log("Tattoo Anywhere: the menu put clothes on you:%s", listed(extras).c_str());
        g_clothes.insert(extras.begin(), extras.end());
        wardrobe::shopNoteExtras(extras);  // now already: the menu can close before they're off
    }
    if (extras.empty()) g_clothesSince = 0;  // (the tries go on counting: all the tiles are made again after each, and that must not go round for ever)
    else if (g_clothesSince <= 0) g_clothesSince = now;
    g_worn = std::move(w);
}
// The mark of the tile under the cursor, should it be wrong.
void markRight(const Page& p, double now) {
    if (p.item != g_markItem) { g_markItem = p.item; g_markSince = 0; g_markNext = now + 0.15; g_markTries = {}; }
    if (!p.item || now < g_markNext) return;
    g_markNext = now + 0.25;
    tattoos::State st;
    const Ped me = game::me();
    const int m = tattoos::state(me, p.item, &st) && !wearlook::lookOn(me) ? tattoorules::markFor(st.on, st.owned, st.equipped) : 0;
    if (!m || (m > 0 && hereShown(now) == me) ||  // (only tried on)
         !tattoos::bodyArt(tattoos::slotOf(p.item))) {
        g_markSince = 0;
        g_markNext = now + 3.0;  // (it reads your whole wardrobe: not all the time; a change looks again)
        return;
    }
    if (g_markSince <= 0) g_markSince = now;
    if (now - g_markSince < 0.4 || !g_markTries.go(now)) return;
    job(now, [item = p.item, m](const For& whom) {
        tattoos::State s;
        if (!tattoos::state(whom.me, item, &s) || tattoorules::markFor(s.on, s.owned, s.equipped) != m) return;
        mark(whom.me, item, m > 0);
        for (int i = 0; i < 10 && s.equipped != (m > 0); ++i) { WAIT(50); tattoos::state(whom.me, item, &s); }
        if (!whom.still()) return;
        const bool again = reload();
        util::log("Tattoo Anywhere: %08X %s: marked %s: %s, tiles %s", item, m > 0 ? "is on you" : "is yours, but not on you", m > 0 ? "worn" : "not worn",
                  s.equipped == (m > 0) ? "ok" : "it didn't take", again ? "again" : "as they were");
    });
}
}  // namespace

// Before the menu opens (worker fiber): tattoos marked worn that aren't on you get the mark off, or their tiles would say Applied and take no
// press. before: what was on you before the clothes came off.
void tattooMarks(const Ped& me, const std::vector<metaped::Worn>& before) {
    g_gaveBack = {};
    g_watch = {};  // (a job that ended after the last menu may have left something in it)
    tattoos::unsettled = looksBetween;
    for (const auto& x : before) if (x.item && tattoos::bodyArt(x.cat)) g_watch.brought.insert(x.item);
    if (wearlook::lookOn(me)) return util::log("%s", "Tattoo Anywhere: a look is on: the marks for worn stay as they are");
    const double from = util::now();
    wardrobe::Contents c;
    std::vector<metaped::Worn> now;
    std::string why;
    if (!wardrobe::load(me, &c, &why)) return util::log("Tattoo Anywhere: your tattoos can't be read: %s", why.c_str());
    if (before.empty() || !metaped::worn(me, &now) || now.empty()) return util::log("%s", "Tattoo Anywhere: what is on you can't be read");
    int yours = 0, on = 0, stray = 0, off = 0;
    std::vector<uint32_t> which;
    for (const auto& x : now) on += x.item && tattoos::is(x.cat) ? 1 : 0;
    for (const wardrobe::Owned& o : c.items) {
        if (!tattoos::is(tattoos::slotOf(o.item))) continue;
        ++yours;
        if (which.size() < 60) which.push_back(o.item);
        if (!o.worn || find(now, o.item) || find(before, o.item)) continue;
        ++stray;
        if (!(game::me() == me)) break;
        wardrobe::equip(c.inv, o.guid, false, kReason);
        if (++off % 8 == 0) WAIT(0);
    }
    util::log("Tattoo Anywhere: %d tattoos are yours, %d on you; %d were marked worn but not on you, %d marks taken off (%.2f s). Yours:%s", yours, on, stray, off, util::now() - from, listed(which).c_str());
}
void tattooRemoveTick(double now) {
    util::Pad pad;
    const bool control = PAD::IS_CONTROL_PRESSED(0, kRemoveControl), y = util::padState(&pad) && (pad.buttons & 0x8000);
    if (vmUncertain) return;
    look(now);
    const Page p = pageNow();
    const bool between = looksBetween(), atIt = (p.flags & kAtIt) != 0;
    if (p.at != g_page) { g_page = p.at; g_press.start(p.mark); }
    if (p.item != g_justOff) g_justOff = 0;
    const bool mine = p.model && removable(p.item);
    if (g_key.press(control || y, p.item, mine, !ui::isOpen() && !ui::textInputActive(), g_busy || between || atIt, now)) {
        util::log("Tattoo Anywhere: Remove pressed (control %d, pad %d) on %08X", control, y, p.item);
        job(now, [item = p.item](const For& whom) { takeOff(whom, item); });
    }
    const auto worn = [](uint32_t i) { return find(g_worn, i) != nullptr; };
    answer(true);
    static uint32_t s_slotOf[2] = {}, s_slot[2] = {};
    for (int i = 0; i < 2; ++i) {
        const uint32_t item = i ? p.mark : p.item;
        if (!item || item == s_slotOf[i]) continue;
        s_slotOf[i] = item;
        s_slot[i] = tattoos::slotOf(item);
        g_slots[i] = tattoos::is(s_slot[i]) ? uint64_t(item) << 32 | s_slot[i] : 0;
    }
    if (const uint32_t item = g_spared.exchange(0)) util::log("Tattoo Anywhere: %08X is bought: the game was told it replaces nothing, Aerosine makes the room", item);
    // Apply: the page's own, but for what it takes no press on
    bool accept = false;
    for (const uint32_t c : kAcceptControls) accept = accept || PAD::IS_CONTROL_PRESSED(0, c);
    const bool cross = util::padState(&pad) && (pad.buttons & 0x1000), enter = ui::keyDown(VK_RETURN);
    // With no copy the menu tries its tiles on you yourself: then the inventory says whether it's really on (read now and then only)
    static uint32_t s_triedOn = 0;
    static double s_triedNext = 0;
    static bool s_tried = false;
    if (!worn(p.item) || !(hereShown(now) == game::me())) s_tried = false, s_triedOn = 0;
    else if (p.item != s_triedOn || now >= s_triedNext) {
        tattoos::State st;
        s_triedOn = p.item;
        s_triedNext = now + 1.0;
        s_tried = tattoos::state(game::me(), p.item, &st) && st.on && !st.equipped;
    }
    const bool canApply = p.model && p.item && !g_worn.empty() && (!worn(p.item) || s_tried) && tattoos::bodyArt(s_slot[0]), free = !ui::isOpen() && !ui::textInputActive();
    static double s_acceptWas = -10;
    const uint32_t apply = g_apply.press(accept || cross || enter, p.item, canApply, free, p.mark, atIt, g_busy || between || g_press.item || now < g_postNext, now);
    if (g_apply.late) util::log("Tattoo Anywhere: %d presses of Apply waited too long: given up", std::exchange(g_apply.late, 0));
    if (g_apply.at > s_acceptWas) {
        g_acceptAt = s_acceptWas = g_apply.at;
        util::log("Tattoo Anywhere: Apply pressed (control %d, pad %d, key %d) on %08X, slot %08X", accept, cross, enter, p.item, s_slot[0]);
    }
    if (apply) {
        util::log("Tattoo Anywhere: the page took no press on %08X: Aerosine puts it on", apply);
        if (job(now, [apply](const For& whom) { putOn(whom, apply); })) return;
    }
    if (g_busy || !p.model) return;
    static uint32_t s_flags = 0, s_mark = 0;
    if (p.flags != s_flags || p.mark != s_mark) util::log("Tattoo Anywhere: the page: press on %08X, flags %X, on you %d", s_mark = p.mark, s_flags = p.flags, worn(p.mark));
    if (const uint32_t item = g_press.failed(p.mark, (p.flags & kBuying) != 0, (p.flags & (kAtIt & ~kBuying)) != 0, between, worn, now)) {
        if (!job(now, [item](const For& whom) { putOn(whom, item); })) clearMark(item);
        return;
    }
    if (g_press.stuck(p.mark, p.item, worn(p.item))) return clearMark(p.mark);
    if (g_watch.due(atIt, between, now)) {
        if (job(now, [fresh = g_watch.fresh, gone = g_watch.gone](const For& whom) {
            putRight(whom, fresh, gone);
            if (whom.still()) g_watch.done();  // (else it stopped on the way, and tattooRemoveOff starts it again)
        })) g_watch.take();
        return;
    }
    if (g_clothesSince > 0 && g_watch.fresh.empty() && tattoorules::clothesOff(g_clothesSince, between || atIt, now) && g_clothesTries.go(now)) {
        job(now, [last = g_clothesTries.last()](const For& whom) {
            const bool off = clothesOffYou(whom);
            if (off) tilesAgain();
            if (last) util::log("Tattoo Anywhere: the menu's clothes %s: a few seconds' pause", off ? "come back on you each time" : "stay on you for now");
        });
        return;
    }
    const bool shown = (read<uint32_t>(p.model + 0x10) & 0x10) != 0;
    const bool rebuilt = !mine && p.item == g_promptItem && (between || atIt);  // what you wear reads by half for a moment: it stays
    if ((shown != mine || (mine && g_textOn != p.model)) && !rebuilt && now >= g_promptNext) {
        g_promptItem = p.item;
        job(now, [mine](const For&) {
            const Page q = pageNow();
            if (q.model && removable(q.item) == mine) prompt(q, mine);
        });
        return;
    }
    if (!between && !atIt && !g_press.item && g_watch.fresh.empty() && g_watch.gone.empty()) markRight(p, now);
}
bool tattooIsOff(uint32_t item, bool* justOff) {
    *justOff = item && item == g_justOff;
    return tattoos::isOff(g_here.jason ? 1 : 0, item);
}
uint32_t tattooUnderCursor() { return pageNow().item; }
void tattooRemoveOff() {
    answer(false);
    // bought a moment before the menu closed, or while it did: put right all the same, before your clothes are back
    g_wornNext = 0;
    look(util::now());
    g_watch.closed();
    if (!g_watch.fresh.empty() || !g_watch.gone.empty()) {
        For whom;
        whom.lead = g_here.jason ? 1 : 0;  // (you can be the other one already)
        whom.closed = true;
        jobs::post("Tattoo Anywhere", [fresh = g_watch.fresh, gone = g_watch.gone, whom] { if (whom.still()) putRight(whom, fresh, gone); });
    }
    g_key = {};
    g_apply = {};
    g_press = {};
    g_watch = {};
    g_clothesTries = g_markTries = {};
    g_page = g_textOn = 0;
    g_justOff = g_markItem = g_promptItem = 0;
    g_busy = false;
    g_postNext = g_wornNext = g_promptNext = g_markNext = g_markSince = g_clothesSince = 0;
    g_promptFails = 0;
    g_clothes.clear();
    g_worn.clear();
}
}  // namespace nativeWardrobe
#endif
