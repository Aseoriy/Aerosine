// Kerosene - addon API 1.4: what peds wear. A part of addons.cpp, inside its unnamed namespace.
// The work is undo_clothes.inl's: a piece takes the game a few seconds, and nothing here waits for it.
constexpr const char* kManyClothes = "ped_worn_equip or ped_worn_remove: too many new changes (32 at once, then 4 a second)";

// The slot's name, "" when Kerosene has none for it (then metaped gives the number).
std::string slotName(uint32_t slot) {
    const std::string n = metaped::name(slot);
    return n.size() < sizeof(KeroWornV1{}.slot) && util::joaat(n.c_str()) == slot ? n : std::string();
}
int32_t dressed(Addon& a, undo::Dress d) {
    if (d != undo::Dress::Ok && d != undo::Dress::Kerosene) a.newClothes.take(32, 4);  // asking in vain costs as much
    switch (d) {
        case undo::Dress::Ok: return KEROSENE_OK;
        case undo::Dress::None: return KEROSENE_NOT_FOUND;
        case undo::Dress::Body: return KEROSENE_BAD_ARG;
        case undo::Dress::Kerosene: return KEROSENE_BUSY;
        default: return KEROSENE_ERROR;
    }
}
// HAS: it's asked for already. The bucket is only for what's new.
template <class F, class G>
int32_t dress(Addon& a, F&& doIt, G&& has) {
    const bool had = has();
    if (!had && !a.newClothes.take(32, 4, true)) return gameLimit(a, kManyClothes);
    undo::Dress d = undo::Dress::Refused;
    const int32_t r = withShare(a, undo::Pool::Worn, false, [&](undo::Limit* hit) { return (d = doIt(hit)) == undo::Dress::Ok; });
    if (r == KEROSENE_LIMIT) return r;
    if (d == undo::Dress::Ok && !had && has()) a.newClothes.take(32, 4);  // it wasn't the ped's own anyway
    return dressed(a, d);
}

int32_t KEROSENE_CALL api_ped_worn_list(void* ctx, const uint64_t ped[2], KeroWornV1* out, uint32_t capacity, uint32_t* count) {
    if (count) *count = 0;
    if (!byContext(ctx)) return KEROSENE_NOT_ACTIVE;
    if (!given(ped) || (!out && (capacity || !count))) return KEROSENE_BAD_ARG;
    const Entity p = entityOf(ped);
    if (!game::isPed(p)) return KEROSENE_BAD_HANDLE;
    if (!vhx::ready(VF::WornPieces)) return KEROSENE_ERROR;
    VhWornPiece all[128];
    const int n = vhx::calls().pedWorn(p, all, int(std::size(all)));
    if (n < 0) return KEROSENE_ERROR;
    undo::wornSeen(p);
    uint32_t found = 0;
    for (int i = 0; i < std::min(n, int(std::size(all))); ++i) {
        const uint32_t slot = undo::wornSlot(all[i].category);
        bool again = !all[i].item;  // the game's copies of a piece, for far away and for its physics
        for (int j = 0; j < i && !again; ++j) again = all[j].item == all[i].item && undo::wornSlot(all[j].category) == slot;
        if (again) continue;
        if (found < capacity) {
            KeroWornV1& w = out[found] = KeroWornV1{};
            w.item = all[i].item, w.category = slot;
            const std::string name = slotName(slot);
            memcpy(w.slot, name.c_str(), name.size());
        }
        ++found;
    }
    if (count) *count = found;
    return KEROSENE_OK;
}
int32_t KEROSENE_CALL api_ped_worn_equip(void* ctx, const uint64_t ped[2], uint32_t item) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (!given(ped) || !item) return KEROSENE_BAD_ARG;
    const Entity p = entityOf(ped);
    if (!game::isPed(p)) return KEROSENE_BAD_HANDLE;
    if (!vhx::ready(VF::WornEquip) || !metaped::canWear()) return KEROSENE_ERROR;
    if (!isAdult(p)) return KEROSENE_NOT_FOUND;  // never a child's clothes
    return dress(*a, [&](undo::Limit* hit) { return undo::wear(a, p, item, hit); }, [&] { return undo::wearing(a, p, item); });
}
int32_t KEROSENE_CALL api_ped_worn_remove(void* ctx, const uint64_t ped[2], uint32_t item, const char* slot) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    std::string name;
    if (!given(ped) || !item == !slot || (slot && !gameText(slot, sizeof(KeroWornV1{}.slot) - 1, false, &name))) return KEROSENE_BAD_ARG;
    const uint32_t from = slot ? util::joaat(name.c_str()) : 0;
    if (slot && slotName(from).empty()) return KEROSENE_BAD_ARG;
    const Entity p = entityOf(ped);
    if (!game::isPed(p)) return KEROSENE_BAD_HANDLE;
    if (!vhx::ready(VF::WornEquip) || !metaped::canWear()) return KEROSENE_ERROR;
    if (!isAdult(p)) return KEROSENE_NOT_FOUND;  // never a child's clothes
    return dress(*a, [&](undo::Limit* hit) { return undo::takeOff(a, p, item, from, hit); }, [&] { return undo::takenOff(a, p, item, from); });
}
int32_t KEROSENE_CALL api_ped_worn_clear(void* ctx, const uint64_t ped[2]) {
    Addon* a = byContext(ctx);
    if (!a) return KEROSENE_NOT_ACTIVE;
    if (ped && !given(ped)) return KEROSENE_BAD_ARG;
    if (ped && !game::isPed(entityOf(ped))) return KEROSENE_BAD_HANDLE;
    undo::ownWear(a, ped ? entityOf(ped) : Entity{});
    return KEROSENE_OK;
}
void clothesTick(double) {}  // undo::tick does it all
