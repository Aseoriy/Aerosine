// Kerosene - what the game tells the mod shop about the car while the "Extras" tab is there. Our parts have no article to be sold as, and
// the shop fits what an article stands for in the game's tables, so for the shop each is a motorcycle's part no car menu offers (its
// article, our name): the game's answers about the car say that one, and "fit" and "take off" go to the real part. No game data changes.
#include "modshop_extras.h"

#include <algorithm>
#include <cstring>
#include <iterator>
#include <set>
#include <string>

#ifdef _MSC_VER
namespace modshopExtras {
namespace {
constexpr uint32_t kLabelName = 0x1E32A1BB, kLabelNameToo = 0x73186832;
constexpr uint32_t kSlotsRva = 0x4A845C0, kFitRva = 0x4A7E390, kRemoveRva = 0x4A8CF40, kInSlotRva = 0x4A82780, kSlotOfRva = 0x4A86C40;
constexpr uint32_t kOnCarRva = 0x4A83780, kOnCarTooRva = 0x4A844F0, kOnCarSlotRva = 0x4A84490;
using Ctx = nhook::Call;
void (*g_slots)(void*) = nullptr;
void (*g_fit)(void*) = nullptr;
void (*g_remove)(void*) = nullptr;
void (*g_inSlot)(void*) = nullptr;
void (*g_slotOf)(void*) = nullptr;
void (*g_onCar)(void*) = nullptr;
void (*g_onCarToo)(void*) = nullptr;
void (*g_onCarSlot)(void*) = nullptr;
std::vector<uint32_t> g_fits;  // parts the menu wants on
// A list a native made for a script: its length at +8, room +0xC, entry size +0x10, the entries from +0x28.
uint8_t* listOf(uint64_t out) {
    uint64_t l = 0;
    uint32_t n = 0, size = 0;
    if (!get(out, l) || !get(l + 8, n) || !get(l + 0x10, size) || size != 4 || n > 4096) return nullptr;
    return reinterpret_cast<uint8_t*>(l);
}
uint32_t& countOf(uint8_t* l) { return *reinterpret_cast<uint32_t*>(l + 8); }
uint32_t* entries(uint8_t* l) { return reinterpret_cast<uint32_t*>(l + 0x28); }

bool hasOf(const std::vector<uint32_t>& list, uint32_t item) { return std::find(list.begin(), list.end(), item) != list.end(); }
constexpr uint32_t kOwnSlots[] = {kFullSlot, kTyreSlot, kBodySlot, kSteerSlot};  // the ones the car doesn't name by itself
bool ownSlot(uint32_t slot) { return std::find(std::begin(kOwnSlots), std::end(kOwnSlots), slot) != std::end(kOwnSlots); }
// The car's slots: ours take the place of slots the menu has no page for.
void slotsStub(void* p) {
    auto* c = static_cast<Ctx*>(p);
    const bool mine = g_on && c->count >= 0 && ours(c->args);
    const uint64_t out = c->args[2];
    g_slots(p);
    uint8_t* l = mine ? listOf(out) : nullptr;
    if (!l) return;
    uint32_t* e = entries(l);
    const uint32_t n = countOf(l);
    int put = 0;
    for (const uint32_t slot : kOwnSlots) {
        if (std::find(e, e + n, slot) != e + n) continue;
        for (uint32_t i = 0; i < n; ++i)
            if (!hasPage(e[i]) && !ownSlot(e[i])) {
                e[i] = slot;
                ++put;
                break;
            }
    }
}
// The last question for a slot's parts, to ask for a longer list with (its trades, as a script array: up to 32 of them).
struct Trades { uint8_t bytes[0x28 + 32 * 4]; };
Trades g_trades{};
void (*g_partsGame)(void*) = nullptr;
constexpr uint32_t kDonors[] = {0x9BBFB64C, 0x5FBD8E4D, 0x45080836, 0x1966440B, 0x1B060A0C, 0x39D5E253};  // slots with many parts
// The game's answer for a slot with many parts, overwritten with LIST: no list of ours can be handed out. False: none had the room, and
// what OUT held is gone.
bool longList(void (*game)(void*), Ctx* c, uint64_t out, const std::vector<uint32_t>& list, size_t from) {
    const uint64_t asked = c->args[2];
    for (size_t i = from; i < std::size(kDonors); ++i) {
        c->args[2] = kDonors[i];
        game(c);
        c->args[2] = asked;
        uint8_t* l = listOf(out);
        if (!l || countOf(l) < list.size()) continue;
        memcpy(entries(l), list.data(), list.size() * 4);
        countOf(l) = uint32_t(list.size());
        return true;
    }
    return false;
}
// What's on the car, as the shop knows it.
void named(uint64_t out) {
    uint8_t* l = listOf(out);
    if (!l) return;
    for (uint32_t i = 0; i < countOf(l); ++i)
        if (const Part* part = partOf(entries(l)[i])) entries(l)[i] = part->stand;
}
// The menu ticks what is on the car by this list. A full upgrade and the stock steering are no parts of the game's: they are added, in a
// longer list.
bool ownToo(uint64_t out) {  // false: the answer is gone
    uint8_t* l = listOf(out);
    if (!l || !g_partsGame) return true;
    std::vector<uint32_t> list(entries(l), entries(l) + countOf(l));
    const size_t was = list.size();
    if (const uint32_t full = goalStand(); full && !hasOf(list, full)) list.push_back(full);
    if (std::none_of(std::begin(kParts), std::end(kParts), [&list](const Part& x) { return x.slot == kSteerSlot && hasOf(list, x.stand); }))
        list.push_back(partOf(kSteerStock)->stand);
    if (list.size() == was) return true;
    uint64_t args[8] = {g_car.a, g_car.b, 0, reinterpret_cast<uint64_t>(g_trades.bytes), out}, ret[4] = {};
    Ctx c{args, ret, 0};
    return longList(g_partsGame, &c, out, list, 1);  // (the first is the shortest)
}
void onCar(void* p, void (*game)(void*), int at) {
    auto* c = static_cast<Ctx*>(p);
    const uint64_t out = g_on && c->count >= 0 && ours(c->args) ? c->args[at] : 0;
    game(p);
    if (!out) return;
    named(out);
    if (at != 2 || ownToo(out)) return;
    game(p);
    named(out);
}
void onCarStub(void* p) { onCar(p, g_onCar, 2); }
void onCarTooStub(void* p) { onCar(p, g_onCarToo, 2); }
void onCarSlotStub(void* p) { onCar(p, g_onCarSlot, 3); }
void inSlotStub(void* p) {
    auto* c = static_cast<Ctx*>(p);
    const bool mine = g_on && c->count >= 0 && ours(c->args);
    const bool full = mine && uint32_t(c->args[2]) == kFullSlot;
    g_inSlot(p);
    if (full) *reinterpret_cast<uint32_t*>(c->ret) = goalStand();
    else if (const Part* part = mine ? partOf(uint32_t(c->ret[0])) : nullptr) c->ret[0] = part->stand;
    else if (mine && uint32_t(c->args[2]) == kSteerSlot) *reinterpret_cast<uint32_t*>(c->ret) = partOf(kSteerStock)->stand;
}
void slotOfStub(void* p) {
    auto* c = static_cast<Ctx*>(p);
    const Part* part = g_on && c->count >= 0 ? partOf(uint32_t(c->args[0])) : nullptr;
    g_slotOf(p);
    if (part) *reinterpret_cast<uint32_t*>(c->ret) = part->slot;
}
// On and off go to the real part.
void swapped(void* p, void (*game)(void*), bool fit) {
    auto* c = static_cast<Ctx*>(p);
    const uint64_t asked = c->count >= 0 ? c->args[2] : 0;
    const Part* part = c->count >= 0 && g_on && ours(c->args) ? partOf(uint32_t(asked)) : nullptr;
    if (g_on) shopChanges(fit && !part);
    if (const int goal = goalOf(part)) {
        goalAsked(goal, fit);
        if (c->ret) c->ret[0] = 1;  // neither call has a result
        return;
    }
    const bool stock = part && part->item == kSteerStock;  // put on by tick() alone
    if (part) c->args[2] = (asked & ~0xFFFFFFFFull) | part->item;
    if (!stock) game(p);
    if (!part) return;
    c->args[2] = asked;
    g_fits.erase(std::remove(g_fits.begin(), g_fits.end(), part->item), g_fits.end());
    if (fit) g_fits.push_back(part->item);
}
void fitStub(void* p) { swapped(p, g_fit, true); }
void removeStub(void* p) { swapped(p, g_remove, false); }
struct Hook { uint32_t rva; void (*stub)(void*); void (**game)(void*); };
const Hook kHooks[] = {{kSlotsRva, slotsStub, &g_slots}, {kFitRva, fitStub, &g_fit}, {kRemoveRva, removeStub, &g_remove}, {kInSlotRva, inSlotStub, &g_inSlot},
                       {kSlotOfRva, slotOfStub, &g_slotOf}, {kOnCarRva, onCarStub, &g_onCar}, {kOnCarTooRva, onCarTooStub, &g_onCarToo}, {kOnCarSlotRva, onCarSlotStub, &g_onCarSlot}};
}  // namespace

bool answersOn() {
    g_fits.clear();
    int n = 0;
    for (const Hook& h : kHooks) n += nhook::attach(h.rva, h.stub, h.game);
    if (n == int(std::size(kHooks))) return true;
    util::log("extras: only %d of %d answers", n, int(std::size(kHooks)));
    answersOff();
    return false;
}
void answersOff() {
    g_partsGame = nullptr;
    for (const Hook& h : kHooks) nhook::detach(h.rva);
}
std::vector<uint32_t> takeFits() {
    std::vector<uint32_t> out;
    out.swap(g_fits);
    return out;
}

// Mod Shop Anywhere's own hook on "the parts for a slot" asks here first. True: answered. `game` runs the game's handler.
bool partsFor(void* p, void (*game)(void*)) {
    auto* c = static_cast<Ctx*>(p);
    if (!g_on || !ours(c->args)) return false;
    if (Trades t{}; get(uintptr_t(c->args[3]), t) && *reinterpret_cast<uint32_t*>(t.bytes + 8) <= 32) {
        g_trades = t;
        g_partsGame = game;
    }
    const uint32_t slot = uint32_t(c->args[2]);
    if (slot != kGlassSlot && !ownSlot(slot)) return false;
    std::vector<uint32_t> list;
    const uint64_t out = c->args[4];
    if (slot == kGlassSlot) {
        game(p);
        if (uint8_t* l = listOf(out)) {
            named(out);
            list.assign(entries(l), entries(l) + countOf(l));
        }
    }
    for (const Part& part : kParts)
        if (part.slot == slot && !hasOf(list, part.stand)) list.push_back(part.stand);
    if (!longList(game, c, out, list, 0)) game(p);
    return true;
}
// The game asks for the texts of an article (wardrobe.cpp has the hook): out + 16 holds a list of {text, label}.
bool texts(void* p, void (*game)(void*)) {
    if (!g_on) return false;
    auto* c = static_cast<Ctx*>(p);
    const uint32_t article = uint32_t(c->args[0]);
    const uint64_t out = c->args[1];
    game(p);
    const auto part = std::find_if(std::begin(kParts), std::end(kParts), [&](const Part& x) { return x.article == article; });
    if (part != std::end(kParts)) {
        uint64_t l = 0;
        uint32_t n = 0, size = 0;
        if (get(out + 16, l) && get(l + 8, n) && get(l + 16, size) && n <= 16 && size >= 8 && size <= 64)
            for (uint32_t i = 0; i < n; ++i) {
                uint32_t e[2] = {};
                const uintptr_t at = l + 0x28 + uint64_t(i) * size;
                if (get(at, e) && (e[1] == kLabelName || e[1] == kLabelNameToo)) put(at, part->name);
            }
    }
    return true;
}
}  // namespace modshopExtras
#else
namespace modshopExtras {
bool partsFor(void*, void (*)(void*)) { return false; }
bool texts(void*, void (*)(void*)) { return false; }
}  // namespace modshopExtras
#endif
