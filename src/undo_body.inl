// Kerosene - undo for bodies (0.15.0): a part of undo.cpp, inside its unnamed namespace. The parts of a ped's body, and what the
// player set in Body Shape, which wins: an addon's part or bone waits while that uses it, and is back afterwards.

// A part that's changed here. It can be two controls of the game, one for more and one for less. ViceHook only sets them, so what
// the game had is remembered here.
struct Part {
    uint64_t a, b;
    uint32_t id[2];                // more, less (0: it has only the one)
    float own[2], last[2], next[2];  // the game's, what was set last, and what is being set now
    bool waits;                    // Body Shape has it: nothing of ours is on it, and OWN isn't known
    bool left = false;             // the game sets it back again and again (its animation drives it): left to the game
    int lost = 0;                  // times that it was gone,
    double since = 0;              // from then on
    double again = 0;              // it couldn't be given back: not tried until then,
    int tries = 0;                 // so often now
};
std::vector<Part> g_parts;
std::vector<Key> g_boneWaits;
std::vector<VhBodyControl> g_controls;  // of the ped that was read last
struct NoBody { uint64_t a, b; double until; };
std::vector<NoBody> g_noBody;      // peds without controls: ViceHook logs a line each time it's asked
constexpr double kNoBody = 10;
constexpr int kLost = 5;           // so often in so many seconds, and it's left to the game
constexpr double kLostIn = 15;
constexpr const char* kBodiesMark = "KEROSENE_BODIES";  // the parts that an unload couldn't give back, for the next Kerosene
constexpr size_t kBodiesMarkMost = 32000;  // an environment variable takes 32767

// Into g_controls. A ped that couldn't be read in the last MEMORY seconds isn't asked again.
bool readBody(const Ped& ped, double memory = kNoBody) {
    g_controls.clear();
    const double now = util::now();
    g_noBody.erase(std::remove_if(g_noBody.begin(), g_noBody.end(), [now](const NoBody& n) { return now >= n.until; }), g_noBody.end());
    if (std::any_of(g_noBody.begin(), g_noBody.end(), [&](const NoBody& n) { return n.a == ped.a && n.b == ped.b && n.until - kNoBody + memory > now; })) return false;
    static VhBodyControl all[512];  // a ped has about 200
    const int n = vhx::calls().pedBody(ped, all, int(std::size(all)));
    if (n > 0) return g_controls.assign(all, all + std::min(n, int(std::size(all)))), true;
    g_noBody.push_back({ped.a, ped.b, now + kNoBody});
    return false;
}
bool controlNow(uint32_t id, float* out) {
    for (const VhBodyControl& c : g_controls)
        if (c.id == id && std::isfinite(c.value)) return *out = c.value, true;
    return false;
}
bool alike(float x, float y) { return std::fabs(x - y) <= 1e-3f; }  // ViceHook's own is finer
bool isOurs(const Part& p, int i, float now) { return !p.waits && (alike(now, p.last[i]) || alike(now, p.next[i])); }

Part* partOf(const Key& k) {
    const auto at = std::find_if(g_parts.begin(), g_parts.end(), [&k](const Part& p) { return p.a == k.a && p.b == k.b && p.id[0] == k.sub; });
    return at == g_parts.end() ? nullptr : &*at;
}
// The game's own value back on the ped. Only over our own: the game, another mod or Body Shape can have set another one since. False: it
// can't be read or set now. Then the part must be kept: bodyOwn has to know our value, or Body Shape saves it as the character's own.
bool giveBack(Part& p) {
    if (p.waits) return true;
    const Ped ped = entityOf({Kind::BodyPart, p.a, p.b, p.id[0]});
    const bool there = game::exists(ped);
    if (!there && playerThere()) return true;  // gone. In a loading screen it may only not be there yet
    bool done = there && readBody(ped, 1);
    for (int i = 0; done && i < 2; ++i) {
        float now = 0;
        if (!p.id[i] || !controlNow(p.id[i], &now) || !isOurs(p, i, now) || now == p.own[i]) continue;
        p.last[i] = now, p.next[i] = p.own[i];
        done = vhx::calls().pedBodySet(ped, p.id[i], p.own[i]) != FALSE;
    }
    if (done) return true;
    if (std::none_of(g_parts.begin(), g_parts.end(), [&p](const Part& x) { return x.a == p.a && x.b == p.b && x.tries; }))
        util::log("undo: a ped's own body can't be put back now: it's tried again");
    p.tries = std::min(p.tries + 1, 6), p.again = util::now() + kNoBody * p.tries;
    return false;
}
// Body Shape has that part of theirs now, or it's a lead in the look of someone who is left alone (0.15.5, #494): an addon's
// value waits, and their own is back meanwhile.
bool partHeld(const Ped& ped, uint32_t id) { return bodyshape::holdsControl(ped, id) || wearlook::leftAlone(ped); }
bool boneTaken(const Key& k) { return bodyshape::holdsBone(entityOf(k), int(k.sub)) || wearlook::leftAlone(entityOf(k)); }
bool bodyPartOn(Entry& e) {
    const Ped ped = entityOf(e.key);
    Part* p = partOf(e.key);
    const bool first = !p;
    if (first) {
        room(g_parts);
        g_parts.push_back({e.key.a, e.key.b, {e.key.sub, uint32_t(e.value.u)}, {}, {}, {}, true});
        p = &g_parts.back();
    }
    if (partHeld(ped, p->id[0])) {
        if (util::now() >= p->again && giveBack(*p)) p->waits = true;  // Body Shape may not have read the character's own yet
        return true;
    }
    bool ours = false;  // something of ours is still on it
    const auto refused = [&] {
        if (first && !ours) g_parts.pop_back();
        return false;
    };
    float was[2] = {};
    if (!readBody(ped)) return refused();
    for (int i = 0; i < 2; ++i)
        if (p->id[i] && !controlNow(p->id[i], &was[i])) return refused();
    for (int i = 0; i < 2; ++i)
        p->own[i] = isOurs(*p, i, was[i]) ? p->own[i] : was[i], p->last[i] = p->next[i] = was[i];
    p->waits = p->left = false, p->again = 0, p->tries = 0;
    const float v = e.value.f[0];
    const float want[2] = {p->id[1] ? std::max(v, 0.f) : v, std::max(-v, 0.f)};
    for (int i = 0; i < 2; ++i) {
        if (!p->id[i]) continue;
        p->next[i] = want[i];
        if (was[i] == want[i] || vhx::calls().pedBodySet(ped, p->id[i], want[i])) {
            p->last[i] = want[i];
            continue;
        }
        for (int k = i; k >= 0; --k)  // both or none
            if (p->id[k] && p->next[k] != was[k]) {
                p->last[k] = want[k], p->next[k] = was[k];
                if (vhx::calls().pedBodySet(ped, p->id[k], was[k])) p->last[k] = was[k];
                else ours = true;
            }
        return refused();
    }
    return true;
}
void bodyPartOff(const Key& k, int) {
    Part* p = partOf(k);
    if (p && giveBack(*p)) forget(g_parts, p);
}
// Those that nobody wants any more, but that couldn't be given back.
void partsLeft(double now) {
    for (size_t i = g_parts.size(); i-- > 0;) {
        const Key k{Kind::BodyPart, g_parts[i].a, g_parts[i].b, g_parts[i].id[0]};
        if (topOf(k) >= 0 || now < g_parts[i].again || !vhx::ready(vhx::Feature::Bodies)) continue;
        g_parts[i].again = now + kNoBody;  // if it faults
        look("changed body", [&k] { bodyPartOff(k, 0); });
    }
}
// Kerosene is unloading: the last try, and the rest is written down for the next Kerosene. The player's own first: that one is saved.
void bodiesUnload() {
    partsLeft(1e300);
    std::string text;
    Ped me;
    look("player", [&me] { me = game::me(); });
    for (const bool mine : {true, false})
        for (const Part& p : g_parts) {
            if (p.waits || (p.a == me.a && p.b == me.b) != mine) continue;
            uint32_t v[6];
            memcpy(v, p.own, 8), memcpy(v + 2, p.last, 8), memcpy(v + 4, p.next, 8);
            char b[128];
            const int n = snprintf(b, sizeof b, "%llX %llX %X %X %X %X %X %X %X %X;", (unsigned long long)p.a, (unsigned long long)p.b, p.id[0], p.id[1], v[0], v[1], v[2], v[3], v[4], v[5]);
            if (text.size() + size_t(n) < kBodiesMarkMost) text += b;
        }
    g_parts.clear();
#ifdef _WIN32
    SetEnvironmentVariableA(kBodiesMark, text.empty() ? nullptr : text.c_str());
#endif
}
void readBodiesMark() {
#ifdef _WIN32
    std::string text(kBodiesMarkMost + 1, 0);
    const DWORD n = GetEnvironmentVariableA(kBodiesMark, &text[0], DWORD(text.size()));
    SetEnvironmentVariableA(kBodiesMark, nullptr);
    if (!n || n >= text.size()) return;
    for (const char* at = text.c_str(); *at;) {
        unsigned long long a = 0, b = 0;
        uint32_t id[2], v[6];
        if (sscanf(at, "%llX %llX %X %X %X %X %X %X %X %X", &a, &b, &id[0], &id[1], &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) != 10 || !id[0]) return;
        Part p{a, b, {id[0], id[1]}, {}, {}, {}, false};
        memcpy(p.own, v, 8), memcpy(p.last, v + 2, 8), memcpy(p.next, v + 4, 8);
        if (std::isfinite(p.own[0]) && std::isfinite(p.own[1])) g_parts.push_back(p), g_busy = true;
        at = strchr(at, ';');
        if (!at++) return;
    }
#endif
}

// Once a second. Bones: ViceHook keeps them on, also when the game makes the ped's skeleton anew. A part of a body: the game can
// set its own back.
void partsAgain(double now) {
    uint64_t a = 0, b = 0;  // the ped that g_controls is of: one after the other, its parts are mostly set together
    bool read = false;
    for (Part& p : g_parts) {
        const Key k{Kind::BodyPart, p.a, p.b, p.id[0]};
        if (topOf(k) < 0) continue;  // partsLeft
        const Ped ped = entityOf(k);
        const bool held = partHeld(ped, p.id[0]);
        if (held != p.waits) {
            later(k);
            continue;
        }
        if (held || p.left) continue;
        if (p.a != a || p.b != b) a = p.a, b = p.b, read = game::exists(ped) && readBody(ped);
        bool gone = false;
        for (int i = 0; read && i < 2; ++i) {
            float is = 0;
            gone = gone || (p.id[i] && controlNow(p.id[i], &is) && (!alike(is, p.last[i]) || p.last[i] != p.next[i]));
        }
        if (!gone) continue;
        if (now - p.since > kLostIn) p.lost = 0, p.since = now;
        if (++p.lost <= kLost) {
            later(k);
            continue;
        }
        p.left = true;
        util::log("undo: the game keeps setting body control %08X back: left to the game", p.id[0]);
    }
}

bool boneWaits(const Key& k) { return std::any_of(g_boneWaits.begin(), g_boneWaits.end(), [&k](const Key& w) { return w == k; }); }
void boneWait(const Key& k, bool on) {
    if (on == boneWaits(k)) return;
    if (on) g_boneWaits.push_back(k);
    else g_boneWaits.erase(std::remove_if(g_boneWaits.begin(), g_boneWaits.end(), [&k](const Key& w) { return w == k; }), g_boneWaits.end());
}
// Before a bone is changed. True: Body Shape uses it, so the change waits.
bool boneHeld(const Key& k, void (*off)(const Key&, int)) {
    const bool held = boneTaken(k);
    if (held && !boneWaits(k)) off(k, 0);
    boneWait(k, held);
    return held;
}
void bonesAgain() {
    for (const Entry& e : g_list)
        if ((e.key.kind == Kind::BoneTurn || e.key.kind == Kind::BoneMove) &&
            boneTaken(e.key) != boneWaits(e.key)) later(e.key);
}
void run();
void bodiesAgain(double now) {
    const bool bones = std::any_of(g_list.begin(), g_list.end(), [](const Entry& e) { return e.key.kind == Kind::BoneTurn || e.key.kind == Kind::BoneMove; });
    if ((g_parts.empty() && !bones) || !playerThere()) return;
    if (!g_parts.empty()) partsLeft(now), look("body", [now] { partsAgain(now); });
    if (bones) look("bone", bonesAgain);
    run();
}
