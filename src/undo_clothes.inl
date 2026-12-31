// Kerosene - undo for clothes (0.15.0): a part of undo.cpp, inside its unnamed namespace.
//
// A value's key is a ped and a slot (hats, jackets), its value the item worn there, or 0: nothing. Nothing here waits: the
// game loads a piece for a few seconds, so set() and an undo only write down what's wanted, and clothesTick brings each slot
// there step by step, through metaped.cpp. The new piece goes on first and the old one comes off after it, so nobody
// stands there without. What was there before the first addon came is remembered, with the keys that put it back. A piece
// without a key could never come back: then nothing is changed.
//
// The slot of an item is only known once somebody wears it. Until then the item stands in for it in the key (guess), and
// the key becomes the real one as soon as the piece shows.
//
// Jason, Lucia and you as anyone else (lead): what Kerosene does to them comes first. While it does (keroseneDresses), an
// addon's pieces are off, and they come back after it. And nothing that Kerosene keeps of a look may have them: metaped::worn
// gives the look without them (ownClothes), and the save is only written once they're really off (ownClothesBack).
constexpr double kStep = 0.1, kWornLook = 1.0;  // seconds between two looks at a slot: while it changes, and later
constexpr double kPieceLoad = 8.0;   // the game loads a piece this long at most. The Wardrobe waits as long
constexpr double kPieceShows = 1.0;  // and shows it this long after it's put on
constexpr double kPieceAgain = 10.0; // one that didn't work isn't tried again for so long
constexpr int kWornSteps = 8;        // slots looked at in one frame
constexpr int kWornTries = 6;        // to put a ped's own piece back. For Jason and Lucia there's no end
constexpr int kLeadTries = 3;        // but after these their save doesn't wait for it any longer
constexpr size_t kWornKnown = 4096;  // items whose slot and pack are remembered
constexpr const char* kClothesMark = "KEROSENE_CLOTHES";
constexpr size_t kClothesMarkMost = 32000;  // an environment variable takes 32767

struct WornSlot {
    uint64_t a, b;
    uint32_t sub;            // the slot, or the item while its slot is a guess
    bool guess = false, lead = false;
    bool read = false;       // what it wore is remembered: from here on it's changed, and has to go back
    bool restored = false;   // from the Kerosene before the reload
    std::vector<VhWornKey> own;  // that. A guess: everything the ped wore
    std::vector<uint32_t> ours;  // what addons had here, and may still be on
    bool sure = false;       // it's as it should be, with LEFT on (0: nothing)
    uint32_t left = 0;
    int off = 0;             // looks in a row at which somebody else had changed it
    double next = 0;
    // the piece that's being put on
    uint32_t item = 0;
    double from = 0, asked = 0, put = 0;
    int tries = 0, takes = 0;
    std::vector<uint32_t> failed;  // own pieces that didn't come in this round
    uint32_t late = 0;             // a piece that was put on and doesn't show yet: until lateTo it still can
    double lateTo = 0, settles = 0;  // what was taken off is gone by then
    bool lacks = false;      // a lead's own piece didn't come after kLeadTries, and isn't back yet
};
struct BadPiece {
    uint64_t a, b;
    uint32_t item;
    double until;
};
std::vector<WornSlot> g_worn;
std::map<uint32_t, uint32_t> g_slotOf, g_packOf;  // of the items seen on somebody
std::vector<BadPiece> g_badPieces;
double g_ownUntil = 0;    // until then the leads' own clothes are wanted by Kerosene
double g_dressing = 0;    // the player changes clothes in Kerosene: until its jobs are done, and no longer than this
size_t g_wornAt = 0;

bool sameHas(const std::vector<uint32_t>& v, uint32_t x) { return std::find(v.begin(), v.end(), x) != v.end(); }
bool wears(const std::vector<VhWornKey>& v, uint32_t item) {
    return std::any_of(v.begin(), v.end(), [item](const VhWornKey& x) { return x.item == item; });
}
bool pedIs(const WornSlot& s, const Entity& p) { return s.a == p.a && s.b == p.b; }
Key keyOf(const WornSlot& s) { return {Kind::Worn, s.a, s.b, s.sub}; }
WornSlot* slotAt(const Key& k) {
    for (WornSlot& s : g_worn)
        if (s.a == k.a && s.b == k.b && s.sub == k.sub) return &s;
    return nullptr;
}

// The game has copies of a slot (althats, proxyhats) with copies of the same piece in them. For everyone they're one slot, and so
// are hair and its loose strands.
uint32_t slotOfCategory(uint32_t category) {
    const std::string n = metaped::name(category);
    const size_t skip = n.compare(0, 3, "alt") == 0 ? 3 : n.compare(0, 5, "proxy") == 0 ? 5 : 0;
    const uint32_t slot = skip ? util::joaat(n.c_str() + skip) : category;
    static const uint32_t strands = util::joaat("hairstrands"), hair = util::joaat("hair");
    return slot == strands ? hair : slot;
}
void learn(const std::vector<VhWornKey>& on) {
    if (g_slotOf.size() > kWornKnown) g_slotOf.clear(), g_packOf.clear();
    for (const VhWornKey& x : on) {
        if (!x.item) continue;
        g_slotOf.emplace(x.item, slotOfCategory(x.category));
        uint32_t pack = 0;
        if (x.hasKey) memcpy(&pack, x.key + 4, 4), g_packOf[x.item] = pack;
    }
}
// 0: nobody can say before it's on. IN: it's in the Wardrobe's catalog.
uint32_t slotOfItem(uint32_t item, bool* in) {
    const auto seen = g_slotOf.find(item);
    if (seen != g_slotOf.end()) return *in = true, seen->second;
    const std::vector<uint32_t> parts = wardrobe::itemParts(item);
    *in = !parts.empty();
    uint32_t slot = 0;
    for (const uint32_t c : parts) {
        const uint32_t x = slotOfCategory(c);
        if (slot && x != slot) return 0;
        slot = x;
    }
    return slot;
}
// Every piece on the ped. False: it can't be read now.
bool readWorn(const Entity& ped, std::vector<VhWornKey>* on) {
    Ped p;
    p.a = ped.a, p.b = ped.b;
    VhWornKey all[128];
    const int n = vhx::calls().pedWornKeys(p, all, int(std::size(all)));
    if (n <= 0 || n > int(std::size(all))) return false;  // a ped without a single piece is one that's being made
    on->assign(all, all + n);
    learn(*on);
    return true;
}
std::vector<VhWornKey> inSlot(const std::vector<VhWornKey>& on, uint32_t slot) {
    std::vector<VhWornKey> out;
    for (const VhWornKey& x : on)
        if (x.item && slotOfCategory(x.category) == slot) out.push_back(x);
    return out;
}
Ped pedOf(const Key& k) {
    Ped p;
    p.a = k.a, p.b = k.b;
    return p;
}
metaped::PieceKey pieceOf(const uint8_t* key) {
    metaped::PieceKey k;
    memcpy(&k.lo, key, 8), memcpy(&k.hi, key + 8, 4);
    k.gender = key[8] >> 4;
    k.hi = (k.hi & ~0x00FF0000u) | 0x000F0000u;  // near and far away, as the Wardrobe asks for it
    return k;
}
void keyInto(const metaped::PieceKey& k, uint8_t* key) { memcpy(key, &k.lo, 8), memcpy(key + 8, &k.hi, 4); }
// Each of these can be put back.
bool allKeyed(const Ped& p, std::vector<VhWornKey>& own) {
    for (VhWornKey& x : own) {
        if (x.hasKey) continue;
        metaped::PieceKey k;
        if (!wardrobe::buildKey(p, x.item, &k)) return false;
        keyInto(k, x.key), x.hasKey = 1;
    }
    return true;
}
bool isLead(const Ped& p) { return p == game::me() || p == game::basePed() || wardrobe::isStoryCharacter(p); }
// Does this slot's clothing have a body under it?
bool bodyUnder(const std::vector<VhWornKey>& on, uint32_t slot, bool lead) {
    if (lead || !metaped::covers(slot)) return true;
    std::vector<uint32_t> cats;
    for (const VhWornKey& x : on) cats.push_back(x.category);
    return metaped::hasBody(cats);
}
bool keroseneDresses(const Ped& p) {
    const double now = util::now();
    if (now < g_ownUntil) return true;
    if (!jobs::busy()) g_dressing = 0;
    if (now < g_dressing) return true;
    if (game::transformed() || wearlook::applying() || wearlook::lookOn(p) || failsafe::restoring() || wardrobe::keepsOff()) return true;
    const int played = game::lead();
    if (played < 0 ? wardrobe::saveWritePending(0) || wardrobe::saveWritePending(1) : wardrobe::saveWritePending(p == game::me() ? played : 1 - played)) return true;
    return nativeWardrobe::session();  // it can save what they wear
}

void badPiece(const Key& k, uint32_t item, const char* why) {
    const double now = util::now();
    g_badPieces.erase(std::remove_if(g_badPieces.begin(), g_badPieces.end(), [now](const BadPiece& b) { return now >= b.until; }), g_badPieces.end());
    if (g_badPieces.size() < 256) g_badPieces.push_back({k.a, k.b, item, now + kPieceAgain});
    if (item) util::log("undo: piece of clothes %08X isn't put on: %s", item, why);
    else util::log("undo: nothing is taken off: %s", why);
}
bool wasBad(const Ped& p, uint32_t item) {
    return std::any_of(g_badPieces.begin(), g_badPieces.end(), [&](const BadPiece& b) { return b.a == p.a && b.b == p.b && b.item == item && util::now() < b.until; });
}
void dropEntries(const Key& k) {
    g_list.erase(std::remove_if(g_list.begin(), g_list.end(), [&k](const Entry& e) { return e.key == k; }), g_list.end());
}
void dropTop(const Key& k) {
    if (const int i = topOf(k); i >= 0) g_list.erase(g_list.begin() + i);
}

// The row's: only written down. Room first, as everywhere: nothing may fail once the list has it.
bool wornOn(Entry& e) {
    WornSlot* s = slotAt(e.key);
    if (!s) {
        g_worn.push_back({e.key.a, e.key.b, e.key.sub});
        s = &g_worn.back();
        s->guess = e.value.place != 0;
        s->lead = isLead(pedOf(e.key));
    }
    s->next = 0, s->tries = 0;
    return true;
}
void wornOff(const Key& k, int) {
    if (WornSlot* s = slotAt(k)) s->next = 0, s->tries = 0;
}

// One step to have this piece on. OWN: the ped's own, whose kit its model brings: it's asked for first, since a piece that's asked
// for without its kit never loads again.
enum class Step { Waits, Failed };
Step bring(WornSlot& s, uint32_t item, const uint8_t* key, bool own, double now, const char** why) {
    const Ped p = pedOf(keyOf(s));
    const metaped::PieceKey k = pieceOf(key);
    if (s.item != item) s.item = item, s.from = now, s.asked = -1e9, s.put = 0;
    if (s.put > 0) {
        if (now - s.put < kPieceShows) return Step::Waits;
        if (!own) metaped::removeItem(p, item);  // so that it can't come later, when nobody looks after it
        return *why = "the game took it, but it doesn't show", Step::Failed;
    }
    const int loaded = metaped::pieceLoaded(k);
    if (loaded == 1 && metaped::fullForNow(p, item)) return Step::Waits;  // 0.15.5 (#551): a whole look is going on, or a piece coming off
    if (loaded == 1) {
        if (!own && !sameHas(s.ours, item)) s.ours.push_back(item);
        s.put = now;  // before the call: a fault in it can still have put it on
        s.late = item, s.lateTo = now + kPieceShows;
        return metaped::wearPiece(p, k) ? Step::Waits : (*why = "the game refused it", Step::Failed);
    }
    if (loaded < 0 || now - s.from > kPieceLoad) return *why = "the game didn't load it", Step::Failed;
    if (now - s.asked >= 1) {
        s.asked = now;
        if (own) looks::pinKit(game::modelOf(p));
        if (metaped::itemFits(item, k.gender) != 0) metaped::requestPiece(k);
        else if (own) wardrobe::pinPiece(item);  // from somebody else's kit
    }
    return Step::Waits;
}
// Takes these off. The game does it a moment later, so it's asked again only then.
void takeOffPieces(WornSlot& s, const std::vector<uint32_t>& items) {
    ++s.takes, s.settles = util::now() + 2 * kStep, s.item = 0, s.put = 0;
    for (const uint32_t item : items) metaped::removeItem(pedOf(keyOf(s)), item);
}

// The piece shows: now its slot is known. False: this record went into another one.
bool guessed(size_t at) {
    WornSlot& s = g_worn[at];
    const Key was = keyOf(s);
    const uint32_t item = s.sub, slot = g_slotOf[item];
    const Key key{Kind::Worn, s.a, s.b, slot};
    s.own = inSlot(s.own, slot), s.guess = false, s.sub = slot;
    if (!sameHas(s.ours, item)) s.ours.push_back(item);
    const bool keyed = allKeyed(pedOf(key), s.own);
    const char* why = metaped::bodyPart(slot) ? "it's a part of the body" : !metaped::listable(slot) ? "Aerosine doesn't know the slot it goes in" :
                      !keyed ? "what's in its place couldn't be put back" : nullptr;
    if (why) badPiece(key, item, why), dropEntries(was);
    s.own.erase(std::remove_if(s.own.begin(), s.own.end(), [](const VhWornKey& x) { return !x.hasKey; }), s.own.end());
    for (int i = int(g_list.size()); i-- > 0;) {  // the same addon's older one in this slot is replaced
        if (!(g_list[i].key == was)) continue;
        const Owner o = g_list[i].owner;
        g_list[i].key = key, g_list[i].value.place = 0;
        for (int j = i; j-- > 0;)
            if (g_list[j].owner == o && g_list[j].key == key) { g_list.erase(g_list.begin() + j), --i; break; }
    }
    for (size_t i = 0; i < g_worn.size(); ++i) {
        WornSlot& other = g_worn[i];
        if (i == at || !(keyOf(other) == key)) continue;
        if (!other.read) other.own = s.own, other.read = true;
        other.ours.push_back(item), other.sure = false, other.next = 0;
        g_worn.erase(g_worn.begin() + ptrdiff_t(at));
        return false;
    }
    return true;
}

// Brings one slot a step nearer to what's wanted. False: it's done with, and is as it was.
// Nothing of an addon's is on here any more, only an own piece doesn't come.
bool gaveUp(const WornSlot& s) { return s.lacks && s.tries >= kLeadTries; }
// What they wear now is their own, without that piece: it must not come late, onto clothes that the player chose since.
void dropMissing(WornSlot& s) {
    s.read = s.sure = s.lacks = false, s.ours.clear(), s.own.clear(), s.failed.clear(), s.tries = 0, s.item = s.late = 0, s.next = 0;
}
bool stepSlot(size_t at, double now) {
    WornSlot& s = g_worn[at];
    const Key k = keyOf(s);
    const Ped p = pedOf(k);
    if (!game::exists(p)) return s.next = now + kWornLook, !playerThere();
    if (s.restored) s.lead = false;
    s.restored = false, s.lead |= isLead(p);
    const int top = topOf(k);
    const bool aside = s.lead && keroseneDresses(p);
    const bool wanted = top >= 0 && !aside;
    if (s.lead && gaveUp(s) && !wanted) {
        if (wearlook::lookOn(p)) dropMissing(s);  // the look brings their own clothes back itself
        else if (wearlook::applying()) return true;
    }
    if (wanted) s.tries = 0;
    if (!s.read && !wanted) return s.next = now + kStep, top >= 0;
    s.next = now + kStep;
    std::vector<VhWornKey> on;
    if (now < s.settles || !readWorn(p, &on)) return true;
    if (s.late && (wears(on, s.late) || now >= s.lateTo)) s.late = 0;
    const auto refuse = [&](const char* why) {  // the one below it is next, or the ped's own
        badPiece(k, uint32_t(g_list[topOf(k)].value.u), why);
        dropTop(k), s.item = 0;
        return s.read || topOf(k) >= 0;
    };
    if (!s.read) {
        std::vector<VhWornKey> own = s.guess ? on : inSlot(on, s.sub);
        std::vector<VhWornKey> must = own;  // a guess can turn out to be a head
        if (s.guess) must.erase(std::remove_if(must.begin(), must.end(), [](const VhWornKey& x) { return !x.item || !metaped::bodyPart(x.category); }), must.end());
        if (!allKeyed(p, must)) return refuse("what's in its place couldn't be put back");
        if (!s.guess) own = must;
        if (!g_list[top].value.u && !bodyUnder(on, s.sub, s.lead)) return refuse("there's no body under it");
        s.own = own, s.ours.clear(), s.read = true, s.sure = false, s.off = s.takes = 0, s.item = 0, s.put = 0, s.failed.clear();
    }
    if (s.guess) {
        if (wears(on, s.sub)) return guessed(at) ? (g_worn[at].next = 0, true) : true;
        const char* why = "";
        if (wanted) return bring(s, s.sub, reinterpret_cast<const uint8_t*>(g_list[top].value.id.data()), false, now, &why) == Step::Waits || refuse(why) || s.put > 0;
        if (s.put > 0 && now - s.put < kPieceShows) return true;  // it can still show, and then it has to come off
        return s.read = false, s.item = 0, s.put = 0, top >= 0;
    }

    const std::vector<VhWornKey> here = inSlot(on, s.sub);
    const bool strange = std::any_of(here.begin(), here.end(), [&s](const VhWornKey& x) { return !wears(s.own, x.item) && !sameHas(s.ours, x.item); });
    if (strange || (s.sure && (s.left ? !wears(here, s.left) : !here.empty()))) {
        // The game dressed the ped, or Kerosene's menu did: that stays, and nobody's older clothes go over it. Twice, since a look can be read
        // while it's being made.
        if (++s.off < 2) return true;
        std::vector<uint32_t> still;
        for (const uint32_t item : s.ours) if (wears(here, item) && !wears(s.own, item)) still.push_back(item);
        if (!still.empty()) takeOffPieces(s, still);
        dropEntries(k);
        return false;
    }
    s.off = 0;

    const char* why = "";
    bool missing = false;
    const uint32_t item = wanted ? uint32_t(g_list[top].value.u) : 0;
    if (item && !wears(here, item)) {
        s.sure = false;
        if (bring(s, item, reinterpret_cast<const uint8_t*>(g_list[top].value.id.data()), false, now, &why) == Step::Waits) return true;
        return refuse(why);
    }
    for (const VhWornKey& x : s.own) {
        if (wanted || wears(here, x.item)) continue;
        s.sure = false, missing = true;
        if (sameHas(s.failed, x.item)) continue;
        if (bring(s, x.item, x.key, true, now, &why) == Step::Waits) return true;
        s.failed.push_back(x.item);  // it doesn't come now: then the others, and at least the addon's goes
    }
    std::vector<uint32_t> extra;
    for (const VhWornKey& x : here)
        if ((wanted ? x.item != item : !wears(s.own, x.item)) && !sameHas(extra, x.item)) extra.push_back(x.item);
    if (!extra.empty()) {
        s.sure = false;
        if (s.takes >= 8) {
            s.takes = 0;
            if (wanted) return refuse("the game keeps what's in its place");
            if (!s.lead) return util::log("undo: the game keeps piece of clothes %08X on a ped", extra[0]), false;
            s.next = now + 5;
            return true;
        }
        takeOffPieces(s, extra);
        return true;
    }
    s.takes = 0;
    if (missing) {
        if (++s.tries >= kWornTries && !s.lead) return util::log("undo: a ped's own piece of clothes couldn't be put back: %s", why), false;
        if (s.tries == 1) util::log("undo: a piece of clothes isn't back yet: %s. It's tried again", why);
        s.lacks |= s.tries >= kLeadTries;
        s.failed.clear(), s.item = 0, s.next = now + std::min(30.0, double(1 << std::min(s.tries, 5)));
        return true;
    }
    if (s.late && s.late != item) return true;
    s.tries = 0, s.item = 0, s.failed.clear();
    if (!wanted) {  // all of it is the ped's own again
        s.read = s.sure = s.lacks = false, s.ours.clear(), s.own.clear();
        return top >= 0;
    }
    s.sure = true, s.left = item, s.next = now + kWornLook;
    s.ours.clear();
    if (item) s.ours.push_back(item);
    return true;
}
void clothesTick(double now) {
    if (g_worn.empty() || g_down || !vhx::ready(vhx::Feature::WornEquip)) return;
    int steps = kWornSteps;
    for (size_t n = g_worn.size(); n-- > 0 && steps > 0 && !g_worn.empty();) {
        g_wornAt = (g_wornAt + 1) % g_worn.size();
        const size_t at = g_wornAt;
        if (now < g_worn[at].next) continue;
        --steps;
        const size_t before = g_worn.size();
        bool keep = true;
        g_worn[at].next = now + kWornLook;  // if it faults
        look("piece of clothes", [&] { keep = stepSlot(at, now); });
        if (!keep && g_worn.size() == before) g_worn.erase(g_worn.begin() + ptrdiff_t(at));
    }
}

// Is a lead changed by an addon now, on the screen?
bool leadTouched() {
    return std::any_of(g_worn.begin(), g_worn.end(), [](const WornSlot& s) { return s.lead && s.read && !gaveUp(s) && (!s.guess || s.put > 0) && game::exists(entityOf(keyOf(s))); });
}
void hurryLeads() {
    for (WornSlot& s : g_worn) if (s.lead) s.next = 0;
}

// Kerosene is unloading: no frame comes any more. What's in memory goes back now, and the rest is written down for the next Kerosene:
// "a b slot|items of addons|item category key,..;" A piece whose slot isn't known yet stands in for the slot here too. Written
// before anything is read: a lead that can't be read now would keep the addon's piece as their own.
void clothesUnload() {
    std::string text;
    int left = 0;
    for (WornSlot& s : g_worn) {
        if (!s.read || (s.guess && !(s.put > 0))) continue;
        if (s.guess) s.ours.assign(1, s.sub);
        char b[96];
        snprintf(b, sizeof b, "%llX %llX %X|", (unsigned long long)s.a, (unsigned long long)s.b, s.sub);
        std::string one = b;
        for (const uint32_t item : s.ours) snprintf(b, sizeof b, "%X,", item), one += b;
        one += "|";
        for (const VhWornKey& x : s.own) {
            snprintf(b, sizeof b, "%X %X ", x.item, x.category), one += b;
            for (const uint8_t c : x.key) snprintf(b, sizeof b, "%02X", x.hasKey ? c : 0), one += b;
            one += ",";
        }
        if (text.size() + one.size() < kClothesMarkMost) text += one + ";";
        const Ped p = pedOf(keyOf(s));
        safely([&] {
            std::vector<VhWornKey> on;
            if (!game::exists(p) || !readWorn(p, &on)) return;
            if (s.guess) s.own.clear();
            for (const VhWornKey& x : s.own) {
                if (wears(on, x.item)) continue;
                const metaped::PieceKey k = pieceOf(x.key);
                if (metaped::pieceLoaded(k) == 1) metaped::wearPiece(p, k);
                else ++left;
            }
            for (const uint32_t item : s.ours)
                if (wears(on, item) && !wears(s.own, item)) metaped::removeItem(p, item);
        });
    }
    g_worn.clear();
#ifdef _WIN32
    SetEnvironmentVariableA(kClothesMark, text.empty() ? nullptr : text.c_str());
#endif
    if (left) util::log("undo: %d pieces of clothes aren't loaded now: the next Aerosine puts them back on", left);
}
void readClothesMark() {
#ifdef _WIN32
    std::string text(kClothesMarkMost + 1, 0);
    const DWORD n = GetEnvironmentVariableA(kClothesMark, &text[0], DWORD(text.size()));
    SetEnvironmentVariableA(kClothesMark, nullptr);
    if (!n || n >= text.size()) return;
    text.resize(n);
    const char* at = text.c_str();
    while (*at) {
        char* to = nullptr;
        WornSlot s{};
        s.a = strtoull(at, &to, 16), s.b = strtoull(to, &to, 16), s.sub = uint32_t(strtoul(to, &to, 16));
        if (*to != '|') return;
        for (++to; *to && *to != '|'; to += *to == ',') {
            const char* was = to;
            s.ours.push_back(uint32_t(strtoul(to, &to, 16)));
            if (to == was) return;
        }
        if (*to != '|') return;
        for (++to; *to && *to != ';'; to += *to == ',') {
            VhWornKey x{};
            x.item = uint32_t(strtoul(to, &to, 16)), x.category = uint32_t(strtoul(to, &to, 16));
            if (*to != ' ' || strlen(to) < 25) return;
            for (int i = 0; i < 12; ++i) {
                const char two[3] = {to[1 + 2 * i], to[2 + 2 * i], 0};
                x.key[i] = uint8_t(strtoul(two, nullptr, 16));
            }
            to += 25, x.hasKey = std::any_of(x.key, x.key + 12, [](uint8_t c) { return c != 0; });
            s.own.push_back(x);
        }
        if (*to != ';') return;
        s.read = s.restored = s.lead = true;  // a lead until it's looked at: it can be too early here
        if (sameHas(s.ours, s.sub)) s.guess = true, s.item = s.sub, s.put = std::max(util::now(), 0.001);
        g_worn.push_back(s), g_busy = true;
        at = to + 1;
    }
#endif
}
