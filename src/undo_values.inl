// Kerosene - undo for live game values (0.15.0): a part of undo.cpp, inside its unnamed namespace. game_values.h has their rows.
//
// The game can write a value again by itself (a ped's speeds in a shop, the weather after a load). So what's in the game is looked
// at four times a second: is it not what was put there, then the game has a new own value. That one is kept to give back, and
// the addon's goes on again.
// The player's own setting in Kerosene wins: while it's on, the addon's steps aside.
// A car or ped that's there can be unreadable for a moment. Then nothing is forgotten: it's tried again at the next look.
constexpr double kHoldEvery = 0.25;
constexpr int kHoldReads = 64;  // at most, in one frame: with many values each one's turn comes a little later
struct Live {
    Key key;
    float own[8] = {}, put[8] = {};  // the game's, and what's there now. One number, or a ped's eight speeds
    float was[8] = {};               // what was there before the last write
    bool aside = true;               // nothing of ours is in the game: its own is read again first
    bool unsure = false;             // a fault came in a write: it can be `was` or `put`
    bool waits = false;              // nobody wants it any more, but it couldn't be given back yet
    double next = 0;                 // the next look
};
std::vector<Live> g_live;
size_t g_liveAt = 0;  // whose turn it is

int numbers(const values::Row& r) { return r.how == values::How::MoveSpeed ? 8 : 1; }
const char* fieldOf(const values::Row& r, int i) { return r.how == values::How::MoveSpeed ? values::kBands[i] : r.field; }
bool readLive(const values::Row& r, const Entity& on, float* out) {
    for (int i = 0; i < numbers(r); ++i) {
        double d = 0;
        if (!vhx::calls().gameFieldGet(on, fieldOf(r, i), &d) || !std::isfinite(d)) return false;
        out[i] = float(d);
    }
    return true;
}
// Does Kerosene have it for the player now? Free: no. Set: yes, and the game's own must be there for it. Wrote: yes, and what's
// in the game is Kerosene's, so it's left alone.
enum class Mine { Free, Set, Wrote };
Mine mine(const values::Row& r, const Entity& on) {
    const auto is = [](int n) { return n == 2 ? Mine::Wrote : n ? Mine::Set : Mine::Free; };
    switch (r.how) {
        case values::How::MoveSpeed: return is(player::hasSpeed(on));
        case values::How::Rider: return is(player::hasRider(on));
        case values::How::Is: return is(weather::hasFrozen());  // the only one of these that can be set
        default: return is(vehicles::hasTopSpeed(on));
    }
}
// The numbers for VALUE. False: a ped with speeds that make no sense (the same check as Sprint Indoors has).
bool wanted(const values::Row& r, const Live& l, float value, float* out) {
    if (r.how != values::How::MoveSpeed) return out[0] = value, true;
    const float *low = l.own, *high = l.own + 4;
    for (int i = 0; i < 4; ++i)
        if (!(low[i] > 0 && low[i] <= high[i] && high[i] <= 20) || (i && (low[i] < low[i - 1] || high[i] < high[i - 1]))) return false;
    const float times = std::min(value, 20 / high[3]);
    for (int i = 0; i < 8; ++i) out[i] = l.own[i] * times;
    return true;
}
bool ours(const Live& l, const float* is, int i) { return is[i] == l.put[i] || (l.unsure && is[i] == l.was[i]); }
// False: it's there, but it can't be read or written now.
bool giveBack(const values::Row& r, const Live& l) {
    const Entity on = entityOf(l.key);
    float is[8];
    if (l.aside || (on.valid() && !game::exists(on))) return true;
    if (!readLive(r, on, is)) return false;
    bool all = true;
    for (int i = 0; i < numbers(r); ++i)
        if (ours(l, is, i) && is[i] != l.own[i] && !vhx::calls().gameFieldSet(on, fieldOf(r, i), l.own[i])) all = false;
    return all;
}
bool putLive(const values::Row& r, Live& l, float value) {
    const Entity on = entityOf(l.key);
    if (const Mine m = mine(r, on); m != Mine::Free) {
        if (m == Mine::Wrote || giveBack(r, l)) l.aside = true;
        return true;
    }
    const int n = numbers(r);
    float is[8], want[8];
    if (!readLive(r, on, is)) return false;
    for (int i = 0; i < n; ++i)
        if (l.aside || !ours(l, is, i)) l.own[i] = is[i];
    if (!wanted(r, l, value, want)) return false;
    std::copy(is, is + n, l.was);
    std::copy(want, want + n, l.put);
    l.aside = false, l.unsure = true;
    for (int i = 0; i < n; ++i)
        if (is[i] != want[i] && !vhx::calls().gameFieldSet(on, fieldOf(r, i), want[i])) return false;
    l.unsure = false;
    return true;
}
Live* liveOf(const Key& k) {
    const auto at = std::find_if(g_live.begin(), g_live.end(), [&k](const Live& l) { return l.key == k; });
    return at == g_live.end() ? nullptr : &*at;
}
bool gameValueOn(Entry& e) {
    const values::Row* r = values::byHash(e.key.sub);
    if (!r) return false;
    Live* l = liveOf(e.key);
    if (!l) room(g_live), g_live.emplace_back(), l = &g_live.back(), l->key = e.key;
    return putLive(*r, *l, e.value.f[0]);
}
void gameValueOff(const Key& k, int) {
    Live* l = liveOf(k);
    if (!l) return;
    const values::Row* r = values::byHash(k.sub);
    if (r && mine(*r, entityOf(k)) != Mine::Wrote && !giveBack(*r, *l)) l->waits = true;
    else forget(g_live, static_cast<const Live*>(l));
}
// Refused only because it can't be read now: holdValues puts it on later.
bool gameValueWaits(const Key& k) {
    const values::Row* r = values::byHash(k.sub);
    float is[8];
    return r && liveOf(k) && !readLive(*r, entityOf(k), is);
}
bool gameValueThere(Entry& e) { return !(e.key.a || e.key.b) || game::exists(entityOf(e.key)); }
void holdValues(double now) {
    int reads = 0;
    for (size_t n = g_live.size(); n-- > 0; ++g_liveAt) {
        if (g_liveAt >= g_live.size()) g_liveAt = 0;
        Live& l = g_live[g_liveAt];
        if (now < l.next) continue;
        const int top = topOf(l.key);
        const values::Row* r = values::byHash(l.key.sub);
        if (!r || (top < 0 && !l.waits)) {  // giving it back faulted each time
            forget(g_live, static_cast<const Live*>(&l)), --g_liveAt;
            continue;
        }
        if ((reads += numbers(*r)) > kHoldReads) break;
        l.next = now + kHoldEvery;
        if (top >= 0) {
            look("game value", [&] {
                if (gameValueThere(g_list[top])) putLive(*r, l, g_list[top].value.f[0]);
            });
            continue;
        }
        bool there = true;
        look("game value", [&] { there = !entityOf(l.key).valid() || game::exists(entityOf(l.key)); });
        if (there || playerThere()) l.waits = false, later(l.key);  // in a loading screen it may only not be there yet
    }
    run();
}
// The game's own number while somebody's is in its place. A ped's one speed is changed by its ped.move_speed.
bool gameValueOwn(const Key& k, float* out) {
    const values::Row* r = values::byHash(k.sub);
    if (!r) return false;
    int at = 0;
    const Live* l = liveOf(k);
    for (int i = 0; i < 8; ++i)
        if (!strcmp(r->field, values::kBands[i])) at = i, l = liveOf(gameValue(util::joaat("ped.move_speed"), entityOf(k)));
    if (!l || l->aside) return false;
    return *out = l->own[at], true;
}
