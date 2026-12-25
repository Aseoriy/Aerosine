// Kerosene - addon API 1.4: live game values. A part of addons.cpp, inside its unnamed namespace. game_values.h has their rows.
static_assert(int(values::On::World) == KEROSENE_VALUE_WORLD && int(values::On::Vehicle) == KEROSENE_VALUE_VEHICLE && int(values::On::Ped) == KEROSENE_VALUE_PED, "game_values.h has the header's kinds");

void sayOnce(Addon& a, const std::string& line) {  // an addon may ask in every frame
    if (a.callSaid.size() >= 64 || contains(a.callSaid, line)) return;
    a.callSaid.push_back(line);
    util::log("addon %s: %s", a.info.id, line.c_str());
}
// KEROSENE_OK, KEROSENE_BAD_ARG: that's no name, or KEROSENE_NOT_FOUND: there's no such value.
int32_t valueOf(Addon& a, const char* call, const char* name, const values::Row** row) {
    size_t n = 0;
    for (; name && name[n]; ++n) {
        const char c = name[n];
        if (n >= sizeof(KeroGameValueV1::name) - 1 || !((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || c == '.')) return KEROSENE_BAD_ARG;
    }
    if (!n) return KEROSENE_BAD_ARG;
    *row = values::byHash(util::joaat(name));
    if (*row) return KEROSENE_OK;
    sayOnce(a, std::string(call) + ": there's no value called \"" + name + "\" (docs/ADDONS.md has the names)");
    return KEROSENE_NOT_FOUND;
}
// A value of the world has no car or ped, the others must have theirs.
int32_t valueEntity(const values::Row& r, const uint64_t e[2], Entity* out) {
    if (given(e) == (r.on == values::On::World)) return KEROSENE_BAD_ARG;
    if (r.on == values::On::World) return KEROSENE_OK;
    *out = entityOf(e);
    if (!game::exists(*out)) return KEROSENE_BAD_HANDLE;
    return (r.on == values::On::Ped ? game::isPed(*out) : isVehicle(*out)) ? KEROSENE_OK : KEROSENE_BAD_ARG;
}
bool readField(const Entity& on, const char* name, double* out) { return vhx::calls().gameFieldGet(on, name, out) && std::isfinite(*out); }
// ViceHook's number as an addon sees it. False: this vehicle has no gears.
bool friendly(const values::Row& r, const Entity& on, double raw, double* out) {
    using values::How;
    double first = 0, reverse = -1, current = 0;
    switch (r.how) {
    case How::Raw: *out = raw * r.factor; break;
    case How::Is: *out = raw != 0; break;
    case How::Picked: *out = raw >= 0; break;
    case How::Siren: *out = (int(raw) & 0x38) != 0; break;
    case How::Snow: *out = raw < 0 ? -1 : raw; break;
    case How::Rider: *out = raw == 1; break;
    case How::MoveSpeed: *out = 1; break;
    case How::NextGear:
        if (raw < 0) {  // it isn't changing
            if (!readField(on, "vehicle.gearbox.current_gear", &current)) return false;
            raw = current;
        }
        [[fallthrough]];
    case How::Gear: case How::TopGear:
        if (!readField(on, "vehicle.gearbox.first_forward_gear", &first) || !readField(on, "vehicle.gearbox.reverse_gear", &reverse)) return false;
        if (r.how == How::TopGear) *out = std::max(0.0, raw - first);
        else *out = reverse >= 0 && raw == reverse ? -1 : std::max(0.0, raw - first + 1);
        break;
    }
    return true;
}

int32_t KEROSENE_CALL api_game_value_get(void* ctx, const char* name, const uint64_t entity[2], double* now, double* own) {
    if (now) *now = 0;
    if (own) *own = 0;
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!now && !own) return KEROSENE_BAD_ARG;
    const values::Row* r = nullptr;
    if (const int32_t bad = valueOf(*a, "game_value_get", name, &r)) return bad;
    Entity on;
    if (const int32_t bad = valueEntity(*r, entity, &on)) return bad;
    double raw = 0, is = 0, was = 0;
    if (!vhx::ready(VF::GameValues) || !readField(on, r->field, &raw) || !friendly(*r, on, raw, &is)) return KEROSENE_ERROR;
    float before = 0;
    const bool changed = undo::own(undo::gameValue(util::joaat(r->name), on), &before);
    if (!changed) was = is;
    else if (!friendly(*r, on, before, &was)) return KEROSENE_ERROR;
    if (changed && r->how == values::How::MoveSpeed && before > 0) is = std::round(raw / before * 10000) / 10000;  // two floats: 1.5 would be 1.4999999
    if (now) *now = is;
    if (own) *own = was;
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL api_game_value_set(void* ctx, const char* name, const uint64_t entity[2], double value) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const values::Row* r = nullptr;
    if (const int32_t bad = valueOf(*a, "game_value_set", name, &r)) return bad;
    if (r->why) return sayOnce(*a, std::string("game_value_set: ") + r->name + " can only be read: " + r->why), KEROSENE_BAD_ARG;
    if (!(value >= r->low && value <= r->high) || (r->whole && value != std::floor(value))) return KEROSENE_BAD_ARG;  // NaN too
    Entity on;
    if (const int32_t bad = valueEntity(*r, entity, &on)) return bad;
    if (!vhx::ready(VF::GameValues)) return KEROSENE_ERROR;
    const undo::Key key = undo::gameValue(util::joaat(r->name), on);
    if (undo::playersOwn(key)) return KEROSENE_BUSY;
    undo::Value v;
    v.f[0] = float(value);
    if (undo::same(a, key, v)) return KEROSENE_OK;
    return change(*a, key, v);
}
int32_t KEROSENE_CALL api_game_value_clear(void* ctx, const char* name, const uint64_t entity[2]) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    const values::Row* r = nullptr;
    Entity on;
    if (name) {
        if (const int32_t bad = valueOf(*a, "game_value_clear", name, &r)) return bad;
        if (r->why) return KEROSENE_BAD_ARG;
    }
    if (given(entity)) {
        on = entityOf(entity);
        if (r) {
            if (const int32_t bad = valueEntity(*r, entity, &on)) return bad;
        } else if (!game::exists(on)) return KEROSENE_BAD_HANDLE;
        else if (!game::isPed(on) && !isVehicle(on)) return KEROSENE_BAD_ARG;
    }
    const undo::Key key = undo::gameValue(r ? util::joaat(r->name) : 0, on);
    if (r && (given(entity) || r->on == values::On::World)) undo::unset(a, key);
    else if (r) undo::unsetEverywhere(a, key);
    else if (given(entity)) undo::unsetAll(a, key);
    else undo::unsetAll(a, undo::Kind::GameValue);
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL api_game_value_info(void* ctx, uint32_t index, KeroGameValueV1* out) {
    if (!byContext(ctx)) return KEROSENE_NOT_ACTIVE;
    if (!out || out->size < sizeof *out) return KEROSENE_BAD_ARG;
    KeroGameValueV1 v{};
    v.size = out->size;
    const bool there = index < uint32_t(values::kCount);
    if (there) {
        const values::Row& r = values::kRows[index];
        v.on = int32_t(r.on), v.can_set = !r.why, v.whole = r.whole, v.low = r.low, v.high = r.high;
        copyText(v.name, sizeof v.name, r.name);
    }
    *out = v;
    return there ? KEROSENE_OK : KEROSENE_NOT_FOUND;
}
void valuesTick(double) {}  // undo::tick holds them
