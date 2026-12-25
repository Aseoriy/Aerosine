// Kerosene - addon API 1.4: bodies and bones. A part of addons.cpp, inside its unnamed namespace. undo_body.inl puts them on, and
// lets Body Shape, the player's own, go first.

// What an addon can call a bone besides the game's own name. LEFT and RIGHT: "left_hand" is SKEL_L_HAND.
struct BoneName { const char *name, *game; bool sides; };
constexpr BoneName kBones[] = {
    {"head", "SKEL_HEAD", false}, {"neck", "SKEL_NECK1", false}, {"chest", "SKEL_SPINE4", false}, {"belly", "SKEL_SPINE1", false},
    {"hips", "SKEL_PELVIS", false}, {"jaw", "FB_JAW", false},
    {"shoulder", "SKEL_?_CLAVICLE", true}, {"upper_arm", "SKEL_?_UPPERARM", true}, {"forearm", "SKEL_?_FOREARM", true}, {"hand", "SKEL_?_HAND", true},
    {"thigh", "SKEL_?_THIGH", true}, {"calf", "SKEL_?_CALF", true}, {"foot", "SKEL_?_FOOT", true}, {"toes", "SKEL_?_TOE0", true}, {"eye", "FB_?_EYEBALL", true},
};
struct BodyPart {
    uint32_t more = 0, less = 0;  // the game's controls. Less 0: there's only the one
    float low = -10, high = 10;   // what ViceHook takes
    float sign = 1;               // -1: asked for by its control for less
};

// A name of 1 to 63 letters, numbers and _ - . in lower case. Or "0x" and up to 8 digits, which goes to NUMBER.
bool bodyName(const char* text, std::string* name, uint32_t* number) {
    *number = 0;
    if (!text || !gameText(text, 63, false, name)) return false;
    for (char& c : *name) {
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.')) return false;
    }
    if (name->compare(0, 2, "0x") != 0) return true;
    if (name->size() < 3 || name->size() > 10 || name->find_first_not_of("0123456789abcdef", 2) != std::string::npos) return false;
    return (*number = uint32_t(strtoul(name->c_str() + 2, nullptr, 16))) != 0;
}
BodyPart partAt(const bodyshape::Control& c) { return {c.more, c.less, c.less ? -1.f : bodyshape::kCtlMin, bodyshape::kCtlMax}; }
bool bodyPart(const char* text, BodyPart* out) {
    std::string name;
    uint32_t id = 0;
    if (!bodyName(text, &name, &id)) return false;
    for (const bodyshape::Control& c : bodyshape::kControls)
        if (name == c.key) return *out = partAt(c), true;
    if (!id) id = util::joaat(name.c_str());
    *out = {id};
    // One of a part's own controls is that part, in its own words: else two addons could hold one control under two keys
    for (const bodyshape::Control& c : bodyshape::kControls)
        if (id == c.more || (c.less && id == c.less)) {
            *out = partAt(c);
            if (id != c.more) *out = {c.more, c.less, -out->high, -out->low, -1};
        }
    return id != 0;
}
bool boneTagOf(const char* text, int* tag) {
    std::string name;
    uint32_t number = 0;
    if (!bodyName(text, &name, &number)) return false;
    if (number) return number <= 0xFFFF && (*tag = int(number)) != 0;
    const char side = name.compare(0, 5, "left_") == 0 ? 'L' : name.compare(0, 6, "right_") == 0 ? 'R' : 0;
    const std::string rest = side ? name.substr(side == 'L' ? 5 : 6) : name;
    for (const BoneName& b : kBones)
        if (b.sides == (side != 0) && rest == b.name) {
            name = b.game;
            if (side) name[name.find('?')] = side;
        }
    *tag = bodyshape::boneTag(name.c_str());
    return true;
}
// Never a child's body or clothes: Body Shape is for adults only as well.
bool isChild(const Ped& ped) {
    const char body = wearlook::bodyOf(game::modelOf(ped));
    return body == 'k' || body == 'i';
}
// For body parts and clothes, where one that Kerosene can't tell isn't taken for an adult either.
bool isAdult(const Ped& ped) {
    const char body = wearlook::bodyOf(game::modelOf(ped));
    return body && strchr("mfMFb", body);
}
// What was refused moments ago isn't asked for again: ViceHook logs a line each time, and an addon may ask in every frame.
bool refusedNow(const undo::Key& k, const undo::Value& v, bool add) {
    struct Refused { undo::Key key; float f[6]; double until; };
    static std::vector<Refused> all;
    const double now = util::now();
    all.erase(std::remove_if(all.begin(), all.end(), [now](const Refused& r) { return now >= r.until; }), all.end());
    if (add) {
        if (all.size() >= 256) all.erase(all.begin());
        all.push_back({k, {v.f[0], v.f[1], v.f[2], v.f[3], v.f[4], v.f[5]}, now + 3});
    }
    return std::any_of(all.begin(), all.end(), [&](const Refused& r) {
        return r.key.kind == k.kind && r.key.a == k.a && r.key.b == k.b && r.key.sub == k.sub && std::equal(std::begin(v.f), std::end(v.f), r.f);
    });
}
int32_t changeBody(Addon& a, const undo::Key& k, const undo::Value& v) {
    if (refusedNow(k, v, false)) return KEROSENE_ERROR;
    const int32_t r = change(a, k, v);
    if (r == KEROSENE_ERROR) refusedNow(k, v, true);
    return r;
}

// What each control of PART is on PED now. KEROSENE_NOT_FOUND: it hasn't got the part. One without the control for less has the other.
int32_t readPart(const Ped& ped, BodyPart* part, float now[2]) {
    now[0] = now[1] = 0;
    const std::vector<VhBodyControl>* all = undo::bodyNow(ped);
    bool more = false, less = false;
    for (size_t i = 0; all && i < all->size(); ++i) {
        const VhBodyControl& c = (*all)[i];
        if (!std::isfinite(c.value)) continue;
        if (c.id == part->more) now[0] = c.value, more = true;
        if (part->less && c.id == part->less) now[1] = c.value, less = true;
    }
    if (!less) part->less = 0;
    return more ? KEROSENE_OK : KEROSENE_NOT_FOUND;
}

int32_t KEROSENE_CALL api_ped_body_get(void* ctx, const uint64_t ped[2], const char* part, float* now, float* own) {
    if (now) *now = 0;
    if (own) *own = 0;
    if (!byContext(ctx)) return KEROSENE_NOT_ACTIVE;
    BodyPart p;
    if ((!now && !own) || !given(ped) || !bodyPart(part, &p)) return KEROSENE_BAD_ARG;
    const Ped who = entityOf(ped);
    if (!game::isPed(who)) return KEROSENE_BAD_HANDLE;
    if (!vhx::ready(VF::Bodies)) return KEROSENE_ERROR;
    float is[2];
    if (const int32_t bad = readPart(who, &p, is)) return bad;
    if (now) *now = p.sign * (is[0] - is[1]);
    undo::bodyOwn(who, p.more, &is[0]);
    if (p.less) undo::bodyOwn(who, p.less, &is[1]);
    if (own) *own = p.sign * (is[0] - is[1]);
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL api_ped_body_set(void* ctx, const uint64_t ped[2], const char* part, float value) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    BodyPart p;
    if (!given(ped) || !bodyPart(part, &p) || !(value >= p.low && value <= p.high)) return KEROSENE_BAD_ARG;  // NaN too
    const Ped who = entityOf(ped);
    if (!game::isPed(who)) return KEROSENE_BAD_HANDLE;
    if (!vhx::ready(VF::Bodies)) return KEROSENE_ERROR;
    if (bodyshape::holdsControl(who, p.more)) return KEROSENE_BUSY;
    const undo::Key key = undo::bodyPart(who, p.more);
    undo::Value v, is;
    v.f[0] = p.sign * value;
    if (undo::valueOf(a, key, &is) && is.f[0] == v.f[0]) return KEROSENE_OK;
    if (!isAdult(who)) return KEROSENE_NOT_FOUND;
    float now[2];
    if (const int32_t bad = readPart(who, &p, now)) return bad;
    v.u = p.less;
    return changeBody(*a, key, v);
}
int32_t KEROSENE_CALL api_ped_body_clear(void* ctx, const uint64_t ped[2], const char* part) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    BodyPart p;
    if (!given(ped) || (part && !bodyPart(part, &p))) return KEROSENE_BAD_ARG;
    const Ped who = entityOf(ped);
    if (!game::isPed(who)) return KEROSENE_BAD_HANDLE;
    const undo::Key key = undo::bodyPart(who, p.more);
    if (!part) return undo::unsetAll(a, key), KEROSENE_OK;
    if (undo::unset(a, key)) return KEROSENE_OK;
    float now[2];
    return vhx::ready(VF::Bodies) ? readPart(who, &p, now) : KEROSENE_ERROR;
}
int32_t KEROSENE_CALL api_ped_body_info(void* ctx, uint32_t index, KeroBodyPartV1* out) {
    if (!byContext(ctx)) return KEROSENE_NOT_ACTIVE;
    if (!out || out->size < sizeof *out) return KEROSENE_BAD_ARG;
    KeroBodyPartV1 r{};
    r.size = out->size;
    const bool there = index < uint32_t(bodyshape::NC);
    if (there) {
        const BodyPart p = partAt(bodyshape::kControls[index]);
        r.low = p.low, r.high = p.high;
        snprintf(r.name, sizeof r.name, "%s", bodyshape::kControls[index].key);
    }
    *out = r;
    return there ? KEROSENE_OK : KEROSENE_NOT_FOUND;
}

constexpr uint64_t kBoneIndex = 0x41A551CEC0BD72F7ull;  // GET_PED_BONE_INDEX: -1 for a bone it hasn't got
bool hasBone(const Ped& ped, int tag) { return !game::nativeOk(kBoneIndex) || PED::GET_PED_BONE_INDEX(ped, tag) >= 0; }

// One bone of one ped. AT: where X, Y, Z go in the undo's value: 0, or 3 for the scale. Move and scale are one change to ViceHook, so
// each keeps what this addon has set of the other.
int32_t changeBone(void* ctx, const uint64_t ped[2], const char* bone, float x, float y, float z, float low, float high, undo::Kind kind, int at) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    int tag = 0;
    if (!given(ped) || !boneTagOf(bone, &tag)) return KEROSENE_BAD_ARG;
    for (const float f : {x, y, z})
        if (!(f >= low && f <= high)) return KEROSENE_BAD_ARG;  // NaN too
    const Ped who = entityOf(ped);
    if (!game::isPed(who)) return KEROSENE_BAD_HANDLE;
    const bool turn = kind == undo::Kind::BoneTurn;
    if (!vhx::ready(turn ? VF::BoneTurn : VF::BoneMove)) return KEROSENE_ERROR;
    if (bodyshape::holdsBone(who, tag)) return KEROSENE_BUSY;
    const undo::Key key = turn ? undo::boneTurn(who, tag) : undo::boneMove(who, tag);
    undo::Value v;
    if (!turn) v.f[3] = v.f[4] = v.f[5] = 1;
    const bool had = undo::valueOf(a, key, &v);
    v.f[at] = x, v.f[at + 1] = y, v.f[at + 2] = z;
    if (had && undo::same(a, key, v)) return KEROSENE_OK;
    if (isChild(who) || !hasBone(who, tag)) return KEROSENE_NOT_FOUND;
    return changeBody(*a, key, v);
}
int32_t KEROSENE_CALL api_ped_bone_turn(void* ctx, const uint64_t ped[2], const char* bone, float x, float y, float z) {
    return changeBone(ctx, ped, bone, x, y, z, -1e6f, 1e6f, undo::Kind::BoneTurn, 0);
}
int32_t KEROSENE_CALL api_ped_bone_move(void* ctx, const uint64_t ped[2], const char* bone, float x, float y, float z) {
    return changeBone(ctx, ped, bone, x, y, z, -1, 1, undo::Kind::BoneMove, 0);
}
int32_t KEROSENE_CALL api_ped_bone_scale(void* ctx, const uint64_t ped[2], const char* bone, float x, float y, float z) {
    return changeBone(ctx, ped, bone, x, y, z, 0.1f, 4, undo::Kind::BoneMove, 3);
}
int32_t KEROSENE_CALL api_ped_bone_clear(void* ctx, const uint64_t ped[2], const char* bone) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    int tag = 0;
    if (!given(ped) || (bone && !boneTagOf(bone, &tag))) return KEROSENE_BAD_ARG;
    const Ped who = entityOf(ped);
    if (!game::isPed(who)) return KEROSENE_BAD_HANDLE;
    const undo::Key turn = undo::boneTurn(who, tag), move = undo::boneMove(who, tag);
    if (!bone) return undo::unsetAll(a, turn), undo::unsetAll(a, move), KEROSENE_OK;
    const bool turned = undo::unset(a, turn), moved = undo::unset(a, move);
    if (turned || moved) return KEROSENE_OK;
    if (!vhx::ready(VF::BoneTurn) && !vhx::ready(VF::BoneMove)) return KEROSENE_ERROR;
    return hasBone(who, tag) ? KEROSENE_OK : KEROSENE_NOT_FOUND;
}
