// Kerosene - undo for weapons (0.15.0): a part of undo.cpp, inside its unnamed namespace.
//
// How a weapon shoots: numbers of the weapon's sort, so for everyone who holds one. ViceHook keeps the game's own from its first
// change and gives it back; Kerosene keeps it too (Entry::own), to tell an addon.
//
// The player's own No Spread and Gunplay sliders write three of the four themselves, for the guns they hold. While one of those is
// on, no addon's is in the game: each would keep the other's as the game's own.
//
// Weapons in the player's wheel: giving one and taking one out both wait for the game, so neither can happen in here. The addon's
// call gives it, in its own job, after its place is taken. Taking one out goes to a job as well. Jobs run one after the other, so
// a give and a take never cross, and a take first looks if somebody wants it again.
// The game's own weapons Kerosene gives, and gives again. Only another mod's sort of item is ViceHook's.
// ViceHook has one list for everybody: it gives a weapon to whoever the player is, and only knows that it gave it once. Jason and
// Lucia each have weapons of their own. So here's written down for whom it's lent and for whom it's theirs. In doubt it's theirs.
// One that Kerosene gave is saved with the game, as every weapon is. Each has a GUID of its own, so those are kept in a file: after
// a restart, or when the game hands one back, a lent gun is known as one. The player's own never has a GUID from that list.
const char* statName(uint32_t sub) {
    static const char* const names[] = {"accuracy_spread", "recoil_accuracy_max", "recoil_error_time", "recoil_recovery_rate"};
    return sub >= 1 && sub <= std::size(names) ? names[sub - 1] : nullptr;
}
bool g_tuned = false;  // the player's own setting is on
bool tunes(const Key& k) { return g_tuned && k.kind == Kind::WeaponStat && k.sub != 3; }  // it has no slider for the bloom's time
bool statOn(Entry& e) { return tunes(e.key) || vhx::calls().weaponStatSet(uint32_t(e.key.a), statName(e.key.sub), e.value.f[0]) != FALSE; }
void statOff(const Key& k, int) { vhx::calls().weaponStatClear(uint32_t(k.a), statName(k.sub)); }
bool readStat(const Key& k, float* out) { return vhx::calls().weaponStatGet(uint32_t(k.a), statName(k.sub), out) && std::isfinite(*out); }

enum class Whose : uint8_t { Unknown, Lent, Theirs };
struct Wheel {
    uint32_t weapon = 0;
    bool adding = false;  // the addon's call waits for the game now
    bool listed = false;  // ViceHook has it in its list, and gives it again when it's gone
    bool gave = false;    // ViceHook gave it to one of them, so it would take anybody's
    bool games = false;   // the game's own sort, so Kerosene's to give and to take
    double missing = 0;   // since when the lead you are hasn't got it
    double given = 0, retry = 0, takeAt = 0;  // when it was last given, and when it may be given or taken again, after the game refused
    struct {
        Whose is = Whose::Unknown;
        uint64_t guid[2] = {};  // the lent one
        int looks = 0;          // for its guid
        bool again = false;     // there was a loading screen: is it still the lent one?
    } of[3];  // neither, Lucia, Jason
};
constexpr double kWheelEvery = 0.5, kWheelMissing = 2.5;  // ViceHook gives a weapon again when it's been gone for 3 seconds
std::vector<Wheel> g_wheel;
bool g_wheelJob = false;   // one is on its way that takes them out
bool g_wheelAway = false;  // there was no player
int g_wheelLead = -2;
Entity g_wheelPed;
double g_wheelNext = 0, g_lentNext = 0;
constexpr double kRefused = 30;  // the game had no room for it, or kept it: not again for so long

struct LentGun { uint32_t weapon = 0; uint64_t guid[2] = {}; };
constexpr size_t kLentMost = 64, kLentOfOne = 6;  // of one weapon: a machete is dropped when it's put away, and given again each time (in game, 24 Dec 2026)
std::vector<LentGun> g_lentGuns;  // the newest last
std::wstring lentFile() { return util::dataDir() + L"lent_weapons.txt"; }
void lentSave() {
    std::string text = "; Weapons that addons lent you, so Aerosine can take them back after a restart. Weapon, then its number in the game.\n";
    for (const LentGun& g : g_lentGuns) text += util::fmt("%08X %016llX %016llX\n", g.weapon, (unsigned long long)g.guid[0], (unsigned long long)g.guid[1]);
    util::writeFile(lentFile(), text);
}
void lentRead() {
    g_lentGuns.clear();
    for (const std::string& line : util::readLines(lentFile())) {
        unsigned w = 0;
        unsigned long long a = 0, b = 0;
        if (g_lentGuns.size() < kLentMost && sscanf_s(line.c_str(), "%x %llx %llx", &w, &a, &b) == 3 && w && (a || b)) g_lentGuns.push_back({w, {a, b}});
    }
}
int lentAt(uint32_t w, const uint64_t guid[2]) {
    for (size_t i = 0; i < g_lentGuns.size(); ++i)
        if (g_lentGuns[i].weapon == w && g_lentGuns[i].guid[0] == guid[0] && g_lentGuns[i].guid[1] == guid[1]) return int(i);
    return -1;
}
void lentAdd(uint32_t w, const uint64_t guid[2]) {
    if ((!guid[0] && !guid[1]) || lentAt(w, guid) >= 0) return;
    const auto same = [w](const LentGun& g) { return g.weapon == w; };
    if (size_t(std::count_if(g_lentGuns.begin(), g_lentGuns.end(), same)) >= kLentOfOne) g_lentGuns.erase(std::find_if(g_lentGuns.begin(), g_lentGuns.end(), same));
    if (g_lentGuns.size() >= kLentMost) g_lentGuns.erase(g_lentGuns.begin());
    g_lentGuns.push_back({w, {guid[0], guid[1]}});
    lentSave();
}
void lentDrop(uint32_t w, const uint64_t guid[2]) {
    if (const int i = lentAt(w, guid); i >= 0) g_lentGuns.erase(g_lentGuns.begin() + i), lentSave();
}
// Is the one that the lead you are has now a lent one? GUID gets its own.
bool lentNow(uint32_t w, uint64_t guid[2]) {
    return std::any_of(g_lentGuns.begin(), g_lentGuns.end(), [w](const LentGun& g) { return g.weapon == w; }) && weapons::guidOf(game::me(), w, guid) && lentAt(w, guid) >= 0;
}

Wheel* wheelAt(uint32_t w) {
    const auto at = std::find_if(g_wheel.begin(), g_wheel.end(), [w](const Wheel& x) { return x.weapon == w; });
    return at == g_wheel.end() ? nullptr : &*at;
}
bool wheelOn(Entry&) { return true; }                // the call has put it there, or does that next
void wheelOff(const Key&, int) { g_wheelNext = 0; }  // wheelTick sees that nobody wants it
bool wanted(const Wheel& w) { return topOf(wheelItem(w.weapon)) >= 0; }

// Whose is the one that the lead you are has now?
void wheelLook(Wheel& w, double now) {
    auto& me = w.of[game::lead() + 1];
    if (w.adding) return;
    const bool has = weapons::owned(game::me(), w.weapon), back = has && w.missing;
    if (has) w.missing = 0;
    else if (!w.missing) w.missing = now;
    if (w.games) {
        // Lent is only what Kerosene gave. Gone for a while, it can be anybody's when it's there again.
        const bool look = has && (me.is == Whose::Unknown || back || me.again);
        me.again = false;
        if (!has && now - w.missing >= kWheelMissing) me.is = Whose::Unknown;
        if (look && (me.is != Whose::Lent || me.guid[0] || me.guid[1])) {
            uint64_t is[2] = {};
            me.is = lentNow(w.weapon, is) ? Whose::Lent : Whose::Theirs;
            if (me.is == Whose::Lent) me.guid[0] = is[0], me.guid[1] = is[1];
        }
        if (has && me.is == Whose::Lent && !me.guid[0] && !me.guid[1] && me.looks < 5 && (++me.looks, weapons::guidOf(game::me(), w.weapon, me.guid))) lentAdd(w.weapon, me.guid);
        return;
    }
    if (me.again) {
        me.again = false;
        uint64_t is[2] = {};
        if (has && me.is == Whose::Lent && !(weapons::guidOf(game::me(), w.weapon, is) && is[0] == me.guid[0] && is[1] == me.guid[1])) me.is = Whose::Theirs;
    }
    if (!w.listed && !wanted(w)) return;
    if (me.is == Whose::Unknown) me.is = has ? Whose::Theirs : Whose::Lent, w.gave |= !has && w.listed;  // it's given to them in a moment
    if (me.is == Whose::Theirs && !has && now - w.missing >= kWheelMissing) me.is = Whose::Lent, w.gave |= w.listed;  // they lost it: the same
    if (me.is != Whose::Lent) return;
    if (!has) me.guid[0] = me.guid[1] = 0, me.looks = 0;
    else if (!me.guid[0] && !me.guid[1] && me.looks < 5) ++me.looks, weapons::guidOf(game::me(), w.weapon, me.guid);
}
// Can it go now? Not while the lead you are has one of their own that ViceHook would take: then it waits for the other one, or
// until this one hasn't got it any more.
bool wheelCanGo(const Wheel& w, double now) {
    if (wanted(w) || now < w.takeAt) return false;
    const Whose is = w.of[game::lead() + 1].is;
    if (is == Whose::Lent) return true;
    return w.listed && !(is == Whose::Theirs && w.gave && weapons::owned(game::me(), w.weapon));
}
bool wheelNeeds(const Wheel& w, double now) { return wanted(w) && !w.adding && !w.listed && w.missing && now - w.missing >= 3 && now >= w.retry; }
void wheelLent(Wheel& w) {
    auto& me = w.of[game::lead() + 1];
    me = {}, me.is = Whose::Lent, w.missing = 0, w.given = util::now();
    if (weapons::guidOf(game::me(), w.weapon, me.guid) && w.games) lentAdd(w.weapon, me.guid);
}
void wheelGiveAgain() {  // in a job
    std::vector<uint32_t> all;
    for (Wheel& w : g_wheel) if (wheelNeeds(w, util::now())) w.retry = util::now() + kRefused, all.push_back(w.weapon);
    for (const uint32_t id : all) look("weapon in the wheel", [id] {
        const Ped me = game::me();
        if (!game::exists(me) || weapons::owned(me, id)) return;
        if (weapons::giveFor(me, id, false, false) != weapons::Given::Yes) return void(weapons::takeAway(me, id));  // it can be left in their locker
        Wheel* w = wheelAt(id);  // it waited
        if (w && game::me() == me) w->retry = 0, wheelLent(*w);
    });
}
void wheelDone() {
    g_wheel.erase(std::remove_if(g_wheel.begin(), g_wheel.end(), [](const Wheel& w) {
        return !w.adding && !w.listed && !wanted(w) && std::none_of(std::begin(w.of), std::end(w.of), [](const auto& o) { return o.is == Whose::Lent; });
    }), g_wheel.end());
}
// Only in a job: no other one runs, so a call that still adds has faulted. ViceHook can have another mod's in its list or not.
void wheelFaulted() {
    for (Wheel& w : g_wheel) if (w.adding) w.adding = false, w.listed = !w.games;
}
void wheelTakeOut() {  // in a job
    std::vector<uint32_t> all;
    wheelFaulted();
    for (const Wheel& w : g_wheel) all.push_back(w.weapon);
    for (const uint32_t id : all) look("weapon in the wheel", [id] {
        Wheel* w = wheelAt(id);
        if (!w || !game::exists(game::me()) || !wheelCanGo(*w, util::now())) return;
        const int who = game::lead() + 1;
        const bool lent = w->of[who].is == Whose::Lent, listed = w->listed;
        const uint64_t guid[2] = {w->of[who].guid[0], w->of[who].guid[1]};
        w->listed = w->gave = false;
        const Ped me = game::me();
        if (listed) vhx::calls().wheelItemRemove(id);
        // One that's put away isn't in the wheel's slots, and ViceHook leaves it then. It isn't theirs, so it goes too.
        const bool gone = !lent || (game::me() == me && weapons::takeAway(me, id, guid[0] || guid[1] ? guid : nullptr));
        if (gone && lent) lentDrop(id, guid);
        w = wheelAt(id);  // it waited
        if (!w) return;
        if (gone) w->of[who] = {};
        else if (game::lead() + 1 == who) w->takeAt = util::now() + kRefused;
    });
    wheelDone();
}
// One in the file that nobody looks after: lent before a restart, or the game handed it back later. It goes, when no addon wants it.
void lentLook(double now) {
    if (g_lentGuns.empty() || now < g_lentNext) return;
    g_lentNext = now + 5;
    look("weapon that was lent", [] {
        for (size_t i = 0; i < g_lentGuns.size(); ++i) {
            const uint32_t w = g_lentGuns[i].weapon;
            uint64_t guid[2] = {};
            if (wheelAt(w) || !lentNow(w, guid)) continue;
            room(g_wheel), g_wheel.emplace_back();
            Wheel& x = g_wheel.back();
            x.weapon = w, x.games = true;
            auto& me = x.of[game::lead() + 1];
            me.is = Whose::Lent, me.guid[0] = guid[0], me.guid[1] = guid[1];
        }
    });
}
void wheelTick(double now) {
    if (g_wheel.empty() && g_lentGuns.empty()) return;
    if (!playerThere()) return void(g_wheelAway = true);
    lentLook(now);
    if (g_wheel.empty()) return;
    if (g_wheelAway) {
        g_wheelAway = false, g_wheelLead = -2;
        for (Wheel& w : g_wheel) for (auto& o : w.of) o.again = true;
    }
    const int lead = game::lead();
    const Entity me = game::me();
    if (lead != g_wheelLead || (lead < 0 && !(me == g_wheelPed))) {
        g_wheelLead = lead, g_wheelPed = me, g_wheelNext = 0;
        for (Wheel& w : g_wheel) {
            w.missing = w.retry = w.takeAt = 0;
            if (lead < 0) w.of[0] = {};  // another body than the last one
        }
    }
    if (now < g_wheelNext) return;
    g_wheelNext = now + kWheelEvery;
    bool go = false, give = false;
    look("weapon in the wheel", [&] {
        for (Wheel& w : g_wheel) wheelLook(w, now), go |= wheelCanGo(w, now) && !w.adding, give |= wheelNeeds(w, now);
        // Nobody wants it and its call is still at it: only a job can tell if that one is over.
        for (const Wheel& w : g_wheel) go |= w.adding && !wanted(w);
    });
    wheelDone();
    if (go && !g_wheelJob) g_wheelJob = jobs::post("Taking a weapon out of the wheel", [] { wheelTakeOut(), g_wheelJob = false; });
    if (give && !g_wheelJob) g_wheelJob = jobs::post("Putting a weapon back in the wheel", [] { wheelGiveAgain(), g_wheelJob = false; });
}
