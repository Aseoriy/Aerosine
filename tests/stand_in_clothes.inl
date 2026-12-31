// undo_test.cpp and undo_addons_test.cpp: the stand-in ViceHook, game and Kerosene for clothes. Pieces load a while after they're
// asked for, and what's put on or taken off shows a moment later, as in the game.
namespace closet {
constexpr uint32_t kHat = 0x101, kCap = 0x102, kBeret = 0x103, kJacket = 0x201, kCoat = 0x202, kPants = 0x301, kHair = 0x401, kWig = 0x402, kHead = 0x501, kOtherHead = 0x502, kTop = 0x601, kLegs = 0x602,
                   kStrange = 0x701, kUnseen = 0x104, kNoBody = 0x105, kNeverLoads = 0x106, kNeverShows = 0x107, kKeyless = 0x108, kUnseenHead = 0x503;
struct Slot { const char* name; bool covers, body, list; };
const Slot kSlots[] = {{"hats", false, false, true}, {"althats", false, false, true}, {"jackets", true, false, true}, {"pants", true, false, true}, {"hair", false, false, true}, {"hairstrands", false, false, true},
                       {"heads", false, true, false}, {"basetops", false, true, false}, {"basebottoms", false, true, false}, {"proxyholstersshoulder", false, false, true}};
const Slot* slotOf(uint32_t category) {
    for (const Slot& s : kSlots) if (util::joaat(s.name) == category) return &s;
    return nullptr;
}
uint32_t in(uint32_t item) {
    static const char* const kOf[] = {"", "hats", "jackets", "pants", "hair", "heads", "basetops", "nobody knows"};
    return util::joaat(item == kLegs ? "basebottoms" : kOf[item >> 8]);
}
struct Piece { uint32_t item, category; };
struct Soon { double at; uint64_t a, b; uint32_t item; bool on; };
struct World {
    std::map<std::pair<uint64_t, uint64_t>, std::vector<Piece>> peds;
    std::vector<Soon> soon;
    std::map<uint32_t, double> asked;  // since when it loads
    std::set<uint32_t> never;          // these stop loading
    std::set<std::pair<uint64_t, uint64_t>> leads;
    bool can = true, transformed = false, look = false, applying = false, restoring = false, bare = false, writes = false, busy = false, job = false, replaces = false, unread = false, dressing = false;
    double load = 0.5, shows = 0.03;
    int reads = 0, puts = 0, takes = 0, bad = 0;
    size_t most = 1000;                // how many pieces fit on one ped (64 in the game)
    int faultIn = 0;  // that many calls from now
    int lead = 0, writesFor = 0;       // the lead that's played, and the one whose save waits
    bool open = false;                 // the game's own wardrobe
    std::set<uint32_t> kitless;        // known only with a kit that isn't the ped's
};
World w;
void fault() { if (w.faultIn && !--w.faultIn) RaiseException(0xE0000001, 0, 0, nullptr); }
std::vector<Piece>& on(const Entity& e) {
    auto& p = w.peds[{e.a, e.b}];
    if (p.empty()) for (uint32_t i : {kHat, kJacket, kPants, kHair, kHead, kTop, kLegs}) p.push_back({i, in(i)});
    return p;
}
void off(const Entity& e, uint32_t item) {
    auto& p = on(e);
    p.erase(std::remove_if(p.begin(), p.end(), [item](const Piece& x) { return x.item == item; }), p.end());
}
void give(const Entity& e, uint32_t item) {  // the game or somebody else dresses the ped
    auto& p = on(e);
    p.erase(std::remove_if(p.begin(), p.end(), [item](const Piece& x) { return x.category == in(item); }), p.end());
    p.push_back({item, in(item)});
}
void settle() {
    for (size_t i = 0; i < w.soon.size();) {
        if (w.soon[i].at > util::now()) { ++i; continue; }
        const Soon s = w.soon[i];
        w.soon.erase(w.soon.begin() + ptrdiff_t(i));
        Entity e;
        e.a = s.a, e.b = s.b;
        if (!s.on) off(e, s.item);
        else if (w.replaces) give(e, s.item);
        else off(e, s.item), on(e).push_back({s.item, in(s.item)});
    }
}
// What it wears, sorted: "101 201 301"
std::string wears(const Entity& e) {
    settle();
    std::set<uint32_t> items;
    for (const Piece& p : on(e)) items.insert(p.item);
    std::string s;
    char b[16];
    for (uint32_t i : items) snprintf(b, sizeof b, s.empty() ? "%X" : " %X", i), s += b;
    return s;
}
const char* const kOwnClothes = "101 201 301 401 501 601 602";
bool has(const Entity& e, uint32_t item) {
    settle();
    for (const Piece& p : on(e)) if (p.item == item) return true;
    return false;
}
int fWorn(Ped p, VhWornPiece* out, int cap) {
    fault();
    if (!game::exists(p) || w.unread) return -1;
    settle(), ++w.reads;
    const auto& all = on(p);
    int n = 0;
    for (const Piece& x : all) { if (n < cap) out[n].item = x.item, out[n].category = x.category; ++n; }
    if (has(p, kHat)) { if (n < cap) out[n].item = kHat, out[n].category = util::joaat("althats"); ++n; }  // the game's own copy of it
    return n;
}
int fWornKeys(Ped p, VhWornKey* out, int cap) {
    fault();
    if (!game::exists(p) || w.unread) return -1;
    settle(), ++w.reads;
    int n = 0;
    for (const Piece& x : on(p)) {
        if (n < cap) {
            out[n] = VhWornKey{}, out[n].item = x.item, out[n].category = x.category;
            if (x.item != kKeyless && x.item != kPants) {  // the pants' key has to be built
                const uint32_t pack = 0x44E21C90, rest = 0xFF0F0011;
                memcpy(out[n].key, &x.item, 4), memcpy(out[n].key + 4, &pack, 4), memcpy(out[n].key + 8, &rest, 4), out[n].hasKey = 1;
            }
        }
        ++n;
    }
    return n;
}
}  // namespace closet
void standInClothes(vhx::Calls& c) { c.pedWorn = closet::fWorn, c.pedWornKeys = closet::fWornKeys; }

namespace metaped {
bool fullForNow(const Ped&, uint32_t) { return closet::w.dressing; }
bool canWear(std::string* why) { if (!closet::w.can && why) *why = "needs game build 1.0.2.1"; return closet::w.can; }
std::string name(uint32_t c) {
    if (const closet::Slot* s = closet::slotOf(c)) return s->name;
    char b[16];
    return snprintf(b, sizeof b, "%08X", c), b;
}
bool covers(uint32_t c) { const closet::Slot* s = closet::slotOf(c); return s && s->covers; }
bool bodyPart(uint32_t c) { const closet::Slot* s = closet::slotOf(c); return s && s->body; }
bool listable(uint32_t c) { const closet::Slot* s = closet::slotOf(c); return s && s->list; }
bool hasBody(const std::vector<uint32_t>& c) { return std::count(c.begin(), c.end(), util::joaat("basetops")) && std::count(c.begin(), c.end(), util::joaat("basebottoms")); }
int itemFits(uint32_t item, int) { return item != closet::kNoBody && !closet::w.kitless.count(item); }
bool pieceKey(const Ped&, uint32_t item, PieceKey* k, std::string*, uint32_t pack) {
    if (item == closet::kNoBody || item == closet::kKeyless) return false;
    k->lo = item | uint64_t(pack ? pack : 0x44E21C90) << 32, k->hi = 0xFF0F0011, k->gender = 1;
    return true;
}
bool requestPiece(const PieceKey& k, std::string*) { closet::fault(), closet::w.bad += int(closet::w.kitless.count(uint32_t(k.lo))); closet::w.asked.emplace(uint32_t(k.lo), util::now()); return true; }
int pieceLoaded(const PieceKey& k) {
    const auto at = closet::w.asked.find(uint32_t(k.lo));
    if (!uint32_t(k.lo)) ++closet::w.bad;
    return at != closet::w.asked.end() && uint32_t(k.lo) != closet::kNeverLoads && !closet::w.never.count(at->first) && util::now() - at->second >= closet::w.load;
}
bool wearPiece(const Ped& p, const PieceKey& k) {
    closet::fault();
    ++closet::w.puts;
    if (!game::exists(p)) return ++closet::w.bad, false;
    if (pieceLoaded(k) != 1) ++closet::w.bad;
    closet::settle();
    if (closet::on(p).size() >= closet::w.most) return false;
    if (uint32_t(k.lo) != closet::kNeverShows) closet::w.soon.push_back({util::now() + closet::w.shows, p.a, p.b, uint32_t(k.lo), true});
    return true;
}
bool removeItem(const Ped& p, uint32_t item, std::string*) {
    closet::fault();
    ++closet::w.takes;
    if (!game::exists(p)) return ++closet::w.bad, false;
    closet::w.soon.push_back({util::now() + closet::w.shows, p.a, p.b, item, false});
    return true;
}
}  // namespace metaped
namespace wardrobe {
bool buildKey(const Ped& p, uint32_t item, metaped::PieceKey* k, uint32_t style) { return metaped::pieceKey(p, item, k, nullptr, style); }
bool isStoryCharacter(const Ped& p) { return closet::w.leads.count({p.a, p.b}) != 0; }
bool keepsOff() { return closet::w.bare; }
bool saveWritePending(int who) { return who == closet::w.writesFor && closet::w.writes; }
void pinPiece(uint32_t item) { closet::w.kitless.erase(item); }
bool bodyItem(uint32_t item) { return item == 0x999; }
std::vector<uint32_t> itemParts(uint32_t item) { return item == closet::kCap || item == closet::kCoat ? std::vector<uint32_t>{closet::in(item)} : std::vector<uint32_t>{}; }  // the catalog
}  // namespace wardrobe
namespace wearlook { bool applying() { return closet::w.applying; } bool lookOn(const Ped&) { return closet::w.look; } }
namespace failsafe { bool restoring() { return closet::w.restoring; } }
namespace looks { int pinKit(uint64_t, std::string*) { return 1; } }
namespace nativeWardrobe { bool session() { return closet::w.open; } }
namespace game { int lead() { return closet::w.lead; } bool transformed() { return closet::w.transformed; } Ped basePed() { return me(); } }
namespace jobs { bool busy() { return closet::w.busy; } bool here() { return closet::w.job; } }
