// undo_addons_test.cpp: the stand-in ViceHook for Bodies and Looks. Every ped has body controls, and bones of its own.
struct BodyGame {
    std::map<uint64_t, std::map<uint32_t, float>> stock, now;  // by Entity.a: what the game gave each ped, and what is on it
    std::map<std::pair<uint64_t, int>, std::array<float, 3>> turned;  // bones of made peds. The player's are in g.turned and g.moved
    std::map<std::pair<uint64_t, int>, std::array<float, 6>> moved;
    std::set<uint32_t> animated;   // controls that the game sets back in every frame
    std::set<uint64_t> noBody;     // peds without controls
    std::set<uint32_t> stuck;      // controls that ViceHook can't set
    int reads = 0, sets = 0, lines = 0;  // lines: ViceHook's log
    // Kerosene's own Body Shape, as bodyshape.cpp does it: by each part's control for more
    std::map<uint32_t, float> slider, base, written;
    std::set<int> bones;
    bool child = false;
} g_bodyGame;
const bodyshape::Control* controlOf(uint32_t id) {
    for (const bodyshape::Control& c : bodyshape::kControls) if (c.more == id || (c.less && c.less == id)) return &c;
    return nullptr;
}
std::map<uint32_t, float>* bodyOf(const Entity& e) {
    if ((!isMe(e) && !(isMade(e) && g.made[e.a] == KEROSENE_ENTITY_PED)) || g_bodyGame.noBody.count(e.a + e.b)) return nullptr;
    std::map<uint32_t, float>& now = g_bodyGame.now[e.a + e.b];
    if (now.empty()) {
        float v = isMe(e) ? 0.05f : 0.1f;
        for (const bodyshape::Control& c : bodyshape::kControls) {
            if (isMe(e) && !strncmp(c.key, "breast", 6)) continue;  // a man
            now[c.more] = v += 0.01f;
            if (c.less) now[c.less] = 0;
        }
        now[util::joaat("ankle_size")] = 0.3f;  // one of the game's that Kerosene has no name for
        g_bodyGame.stock[e.a + e.b] = now;
    }
    return &now;
}
int fBody(Ped p, VhBodyControl* out, int cap) {
    mayFault("body");
    ++g_bodyGame.reads;
    const auto* all = bodyOf(p);
    if (!all) return ++g_bodyGame.lines, -1;
    int n = 0;
    for (const auto& c : *all) { if (n < cap) out[n] = {c.first, c.second}; ++n; }
    return n;
}
BOOL fBodySet(Ped p, uint32_t id, float value) {
    mayFault("body set");
    ++g_bodyGame.sets;
    auto* all = bodyOf(p);
    if (!all || !all->count(id) || !(fabsf(value) <= 10)) return ++g.bad, FALSE;
    if (g_bodyGame.stuck.count(id)) return ++g_bodyGame.lines, FALSE;
    (*all)[id] = value;
    return did("body set");
}
bool roomForBone(uint64_t a, int tag) {
    std::set<std::pair<uint64_t, int>> used;
    for (const auto& b : g.turned) used.insert({0, b.first});
    for (const auto& b : g.moved) used.insert({0, b.first});
    for (const auto& b : g_bodyGame.turned) used.insert(b.first);
    for (const auto& b : g_bodyGame.moved) used.insert(b.first);
    return used.count({a, tag}) || used.size() < 64;
}
bool madePed(const Entity& e) { return isMade(e) && g.made[e.a] == KEROSENE_ENTITY_PED; }
BOOL fBoneTurn(Ped p, int tag, float x, float y, float z) {
    if (isMe(p)) return roomForBone(0, tag) ? fTurnSet(p, tag, x, y, z) : FALSE;
    mayFault("bone turn");
    if (!madePed(p) || !boneThere(tag) || !roomForBone(p.a, tag)) return ++g_bodyGame.lines, FALSE;
    g_bodyGame.turned[{p.a, tag}] = {x, y, z};
    return did("bone turn");
}
BOOL fBoneMove(Ped p, int tag, float x, float y, float z, float sx, float sy, float sz) {
    for (float m : {x, y, z}) g.bad += !(fabsf(m) <= 1);
    for (float s : {sx, sy, sz}) g.bad += !(s >= 0.1f && s <= 4);
    if (isMe(p)) return roomForBone(0, tag) ? fMoveSet(p, tag, x, y, z, sx, sy, sz) : FALSE;
    mayFault("bone move");
    if (!madePed(p) || !boneThere(tag) || !roomForBone(p.a, tag)) return ++g_bodyGame.lines, FALSE;
    g_bodyGame.moved[{p.a, tag}] = {x, y, z, sx, sy, sz};
    return did("bone move");
}
void fBoneTurnClear(Ped p, int tag) {
    if (p.b == 0xBED) return fTurnClear(p, tag);
    mayFault("bone turn clear");
    g.bad += !tag, g_bodyGame.turned.erase({p.a, tag}), did("bone turn clear");
}
void fBoneMoveClear(Ped p, int tag) {
    if (p.b == 0xBED) return fMoveClear(p, tag);
    mayFault("bone move clear");
    g.bad += !tag, g_bodyGame.moved.erase({p.a, tag}), did("bone move clear");
}
void standInBodies(vhx::Calls& c) {
    c.pedBody = fBody, c.pedBodySet = fBodySet;
    c.pedBoneRotationSet = fBoneTurn, c.pedBoneRotationClear = fBoneTurnClear, c.pedBoneTransformSet = fBoneMove, c.pedBoneTransformClear = fBoneMoveClear;
}
namespace wearlook { char bodyOf(uint64_t) { return g_bodyGame.child ? 'k' : 'm'; } bool leftAlone(const Ped&) { return false; } }
namespace metaped { bool handsOff(const Ped&, std::string*) { return g_bodyGame.child; } }
namespace models { const BuiltInPed* builtInPed(uint64_t) { static const BuiltInPed one{"cs_somebody", false}; return &one; } }
namespace bodyshape {
bool holdsControl(Ped ped, uint32_t id) {
    const Control* c = controlOf(id);
    return isMe(ped) && c && (g_bodyGame.slider.count(c->more) || g_bodyGame.written.count(c->more) || g_bodyGame.written.count(c->less));
}
bool holdsBone(Ped ped, int tag) { return isMe(ped) && g_bodyGame.bones.count(tag); }
}  // namespace bodyshape
void bodiesFrame() {  // the game, then Body Shape: before Kerosene's undo, as in main.cpp
    for (auto& ped : g_bodyGame.now) for (uint32_t id : g_bodyGame.animated) if (ped.second.count(id)) ped.second[id] = g_bodyGame.stock[ped.first][id];
    Ped me;
    me.a = 1, me.b = 0xBED;
    if ((g_bodyGame.slider.empty() && g_bodyGame.written.empty()) || !isMe(me)) return;
    auto& now = *bodyOf(me);
    for (const auto& c : now)  // readBase: once each, and saved
        if (controlOf(c.first) && !g_bodyGame.base.count(c.first)) {
            float own = c.second;
            undo::bodyOwn(me, c.first, &own);
            g_bodyGame.base[c.first] = own;
        }
    std::map<uint32_t, float> want;
    for (const auto& s : g_bodyGame.slider) {
        const bodyshape::Control& c = *controlOf(s.first);
        want[c.more] = g_bodyGame.base[c.more] + (c.less ? std::max(s.second, 0.f) : s.second);
        if (c.less) want[c.less] = g_bodyGame.base[c.less] + std::max(-s.second, 0.f);
    }
    for (auto it = g_bodyGame.written.begin(); it != g_bodyGame.written.end();) {
        if (want.count(it->first)) { ++it; continue; }
        now[it->first] = g_bodyGame.base[it->first], it = g_bodyGame.written.erase(it);
    }
    for (const auto& w : want) now[w.first] = g_bodyGame.written[w.first] = w.second;
}
std::string bodiesNow() {  // what isn't as the game made it
    std::string s;
    for (const auto& ped : g_bodyGame.now) for (const auto& c : ped.second) if (c.second != g_bodyGame.stock[ped.first][c.first]) s += util::fmt("body %d: %08X %g. ", int(ped.first), c.first, c.second);
    for (const auto& b : g_bodyGame.turned) s += util::fmt("ped %d turned %X. ", int(b.first.first), b.first.second);
    for (const auto& b : g_bodyGame.moved) s += util::fmt("ped %d moved %X. ", int(b.first.first), b.first.second);
    return s;
}
