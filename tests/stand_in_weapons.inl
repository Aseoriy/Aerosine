// undo_test.cpp, undo_addons_test.cpp: the game's weapons and ViceHook's calls for them.
// Each test says what a call may do: gunCall and gunDone (faults), gunJob (is this a job?) and gunPed (is it a ped that's there?).
constexpr uint32_t kDuke = 0x63701876, kKlose = 0x5875B5DC, kBat = 0xA856495A, kNoGun = 0x5595784F, kModGun = 0x0D0D0D0D;  // the last is another mod's
struct Gun { bool on; int magazine, rounds, total; bool lent = false; uint64_t guid = 0; bool hidden = false; };  // on: on the body, not put away. hidden: ViceHook doesn't see its ammo
struct GunGame {
    std::map<std::pair<uint64_t, uint64_t>, std::map<uint32_t, Gun>> of;
    std::map<std::pair<uint64_t, uint64_t>, uint32_t> hand;
    std::map<std::pair<uint32_t, std::string>, float> changed;  // of the weapon numbers. The game's own: stockStat
    std::map<uint32_t, bool> listed;  // in ViceHook's list for the wheel. True: it gave it once, to whom it doesn't know
    std::map<uint32_t, int> kept;  // what the game would fill it with
    uint64_t guid = 0;
    int sets = 0, gives = 0, bad = 0;
    int most = 0;        // the most ammo the game keeps. 0: it doesn't say
    int keeps = 0;       // not 0: the game keeps what should go, and how often it was asked + 1
    bool full = false;   // no free place: what's given lands in the locker
    bool blind = false;  // ViceHook doesn't see this player's wheel: it gives, and says no
    bool unread = false, refuses = false;  // pedAmmo can't tell, a give or an ammo change is refused
    std::function<void()> whileGiving;     // what happens while wheelItemAdd waits
} g_guns;
bool gunIs(uint32_t w) { return w == kDuke || w == kKlose || w == kBat; }
// Lucia has weapons of her own.
std::map<uint32_t, Gun>& gunsOf(const Entity& e) { const Entity me = gunMe(); return g_guns.of[{e.a, e.b + (e.a == me.a && e.b == me.b && game::lead() == 0 ? 1 << 20 : 0)}]; }
void gunPut(const Entity& e, uint32_t w, bool on = true, bool lent = false) { gunsOf(e)[w] = {on, 8, 8, 40, lent, ++g_guns.guid}; }
void gunDrop(uint32_t w) { auto& mine = gunsOf(gunMe()); g_guns.bad += mine.count(w) && !mine[w].lent, mine.erase(w); }  // the player's own is never taken
int gunsLent() { int n = 0; for (const auto& who : g_guns.of) for (const auto& w : who.second) n += w.second.lent; return n; }
void gunScript() {  // ViceHook's own script, 3 seconds after a weapon in its list is gone
    for (auto& w : g_guns.listed) if (!gunsOf(gunMe()).count(w.first)) gunPut(gunMe(), w.first, true, true), w.second = true;
}
float stockStat(uint32_t w, const std::string& s) { return (w == kDuke ? 2.f : 1.5f) + 0.25f * float(s.size() % 5); }
bool statIs(uint32_t w, const char* s) {
    if (s) for (const char* n : {"accuracy_spread", "recoil_accuracy_max", "recoil_error_time", "recoil_recovery_rate"}) if (!strcmp(n, s)) return w == kDuke || w == kKlose;  // a bat has none
    return ++g_guns.bad, false;
}
float statOf(uint32_t w, const char* s) { const auto at = g_guns.changed.find({w, s}); return at == g_guns.changed.end() ? stockStat(w, s) : at->second; }
BOOL fStatGet(uint32_t w, const char* s, float* v) {
    gunCall('Q');
    const bool is = statIs(w, s);
    if (is) *v = statOf(w, s);
    return gunDone(), is;
}
BOOL fStatSet(uint32_t w, const char* s, float v) {
    gunCall('W');
    if (!(v >= 0 && v <= 100)) return ++g_guns.bad, FALSE;
    const bool is = statIs(w, s);
    if (is) ++g_guns.sets, g_guns.changed[{w, s}] = v;
    return gunDone(), is;
}
BOOL fStatClear(uint32_t w, const char* s) {
    gunCall('W');
    if (!w || !s) return ++g_guns.bad, FALSE;  // everybody's
    const bool was = g_guns.changed.erase({w, s}) != 0;
    return gunDone(), was;
}
int fAmmo(Ped p, VhAmmo* out, int cap) {
    gunCall('z');
    if (!gunPed(p) || g_guns.unread) return -1;
    int n = 0;
    for (const auto& w : gunsOf(p)) if (w.second.on && !w.second.hidden) { if (n < cap) out[n] = {w.first, w.second.magazine, w.second.rounds, w.second.total}; ++n; }
    return gunDone(), n;
}
BOOL fAmmoSet(Ped p, uint32_t w, int rounds, int total) {
    gunCall('z');
    if (!gunPed(p) || !gunsOf(p).count(w) || !gunsOf(p)[w].on || gunsOf(p)[w].hidden) return ++g_guns.bad, FALSE;
    Gun& x = gunsOf(p)[w];
    if (rounds < 0 || rounds > total || total > 100000 || rounds > std::max(x.magazine, x.rounds)) return ++g_guns.bad, FALSE;
    if (g_guns.refuses) return FALSE;
    x.rounds = rounds, x.total = total, ++g_guns.sets;
    return gunDone(), TRUE;
}
BOOL fWheelHas(uint32_t w) { gunCall('z'); const bool is = !g_guns.blind && gunsOf(gunMe()).count(w) && gunsOf(gunMe())[w].on; return gunDone(), is; }
BOOL fWheelAdd(uint32_t w) {
    gunCall('z');
    g_guns.bad += !gunJob();  // it waits
    auto& mine = gunsOf(gunMe());
    if (g_guns.blind && mine.count(w)) return ++g_guns.bad, FALSE;  // a second one
    if (mine.count(w)) {
        g_guns.bad += !mine[w].on && !mine[w].lent && !g_guns.listed.count(w);  // the player's own that's put away can't be told apart later
        g_guns.listed[w] |= !mine[w].on, mine[w].on = true;
        return TRUE;
    }
    if (const auto then = std::move(g_guns.whileGiving)) g_guns.whileGiving = nullptr, then();
    if (g_guns.refuses || (!gunIs(w) && w != kModGun)) return FALSE;
    gunPut(gunMe(), w, true, true), g_guns.hand[{gunMe().a, gunMe().b}] = w, ++g_guns.gives;
    if (g_guns.full) return gunsOf(gunMe())[w].on = false, gunDone(), FALSE;
    if (g_guns.blind) return gunDone(), FALSE;
    g_guns.listed[w] = true;
    return gunDone(), TRUE;
}
BOOL fWheelRemove(uint32_t w) {
    gunCall('z');
    g_guns.bad += !gunJob();
    auto& mine = gunsOf(gunMe());
    const auto at = g_guns.listed.find(w);
    if (at == g_guns.listed.end()) return FALSE;
    if (at->second && mine.count(w) && mine[w].on) gunDrop(w);  // one that's put away it leaves
    g_guns.listed.erase(w);
    return gunDone(), TRUE;
}
void standInWeapons(vhx::Calls& c) {
    c.weaponStatGet = fStatGet, c.weaponStatSet = fStatSet, c.weaponStatClear = fStatClear, c.pedAmmo = fAmmo, c.pedAmmoSet = fAmmoSet;
    c.wheelItemHas = fWheelHas, c.wheelItemAdd = fWheelAdd, c.wheelItemRemove = fWheelRemove;
}
namespace ammo {  // it sees them all
std::vector<Held> held(const Ped& p) {
    std::vector<Held> all;
    for (const auto& w : gunsOf(p)) if (w.second.on) all.push_back({w.first, w.second.magazine, w.second.rounds, w.second.total});
    return all;
}
bool setHeld(const Ped& p, uint32_t w, int rounds, int total) {
    Gun& x = gunsOf(p)[w];
    g_guns.bad += !x.hidden || rounds < 0 || rounds > total || total > 100000 || rounds > std::max(x.magazine, x.rounds);  // ViceHook's own way first
    return !g_guns.refuses && (x.rounds = rounds, x.total = total, ++g_guns.sets, true);
}
}  // namespace ammo
namespace weapons {  // the part of weapons.cpp that addons and the undo use
bool valid(uint32_t w) { return gunIs(w); }
std::string label(uint32_t w) { return w == kDuke ? "Duke 1922" : w == kKlose ? "Klose K17" : w == kBat ? "Aluminum Bat" : ""; }
uint32_t inHand(const Ped& p) { const auto at = g_guns.hand.find({p.a, p.b}); return at == g_guns.hand.end() || !gunsOf(p).count(at->second) ? kNoGun : at->second; }
bool owned(const Ped& p, uint32_t w) { return gunsOf(p).count(w) != 0; }
bool onPed(const Ped& p, uint32_t w) { return owned(p, w) && gunsOf(p)[w].on; }
int mostAmmo(const Ped&, uint32_t) { return g_guns.most; }
void keepAmmo(const Ped&, uint32_t w, int total) { g_guns.kept[w] = total; }
bool takeAway(const Ped& p, uint32_t w, const uint64_t* guid) {
    g_guns.bad += !gunJob();
    if (!owned(p, w)) return true;
    if (g_guns.keeps) return ++g_guns.keeps, false;
    if (!guid || gunsOf(p)[w].guid == guid[1]) gunDrop(w);
    return true;
}
bool guidOf(const Ped& p, uint32_t w, uint64_t out[2]) { return owned(p, w) && (out[0] = 1, out[1] = gunsOf(p)[w].guid, true); }
uint32_t byName(const std::string& s) { for (uint32_t w : {kDuke, kKlose, kBat}) if (!_stricmp(label(w).c_str(), s.c_str())) return w; return 0; }
Given giveFor(const Ped& p, uint32_t w, bool replace, bool hand) {
    g_guns.bad += !gunJob();
    if (const auto then = std::move(g_guns.whileGiving)) g_guns.whileGiving = nullptr, then();
    auto& has = gunsOf(p);
    if (g_guns.refuses) return Given::No;
    if (!gunPed(p)) return Given::Gone;
    if (has.count(w) && !has[w].on) return Given::Away;
    if (gunMe().a == p.a && gunMe().b == p.b) undo::nowTheirs(w);
    if (!has.count(w) && w != kBat && has.count(w == kDuke ? kKlose : kDuke) && has[w == kDuke ? kKlose : kDuke].on) {  // room for one handgun here
        if (!replace) return Given::NoRoom;
        has.erase(w == kDuke ? kKlose : kDuke);
    }
    if (!has.count(w)) {  // for an addon's wheel_item_add: a lent one
        const undo::Wheel* x = undo::wheelAt(w);
        gunPut(p, w, !g_guns.full, (x && x->adding) || g_guns.full), ++g_guns.gives;
        if (g_guns.full) return Given::NoRoom;
    }
    if (hand) g_guns.hand[{p.a, p.b}] = w;
    return Given::Yes;
}
}  // namespace weapons
// The player's own No Spread and sliders (weaponmods.cpp), for the gun they hold.
std::map<std::pair<uint32_t, std::string>, float> g_tunedOwn;
namespace wmods {
bool own(uint32_t w, int stat, float* out) {
    static const char* const names[] = {"accuracy_spread", "recoil_accuracy_max", "", "recoil_recovery_rate"};
    const auto at = g_tunedOwn.find({w, names[stat - 1]});
    return at != g_tunedOwn.end() && (*out = at->second, true);
}
}
void gunTune(uint32_t w, bool on) {  // as wmods::tick
    if (on) undo::playerTunes(true);
    for (const char* n : {"accuracy_spread", "recoil_accuracy_max", "recoil_recovery_rate"}) {
        if (on) g_tunedOwn[{w, n}] = statOf(w, n), g_guns.changed[{w, n}] = 0;
        else g_guns.changed[{w, n}] = g_tunedOwn[{w, n}];
    }
    if (!on) g_tunedOwn.clear(), undo::playerTunes(false);
}
std::string gunsNow() {  // what isn't as it was
    std::string s;
    for (const auto& c : g_guns.changed) if (c.second != stockStat(c.first.first, c.first.second)) s += util::fmt(" %s of %08X is %g", c.first.second.c_str(), c.first.first, c.second);
    for (const auto& w : g_guns.listed) s += util::fmt(" %08X is in ViceHook's list", w.first);
    if (gunsLent()) s += " a lent weapon is still there";
    return s;
}
