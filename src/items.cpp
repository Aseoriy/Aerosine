// Kerosene - Item Spawner (Spawner > Item Spawner, 0.13.0, issue #17): any item the game has, into your inventory, by
// name, category or search, so a missed collectible, card, magazine or story item comes back without unlocking
// everything else.
//
// The list (items_catalog.inc, tools/re/gen_items.py) is the game's own item catalog: 1,627 items of the kinds a story
// character keeps, in 15 categories, the STAKS cards by their subject and the hunting carcasses by animal, with the
// catalog's names and descriptions in each language the game has. research/items/CATALOG.md has the audit.
//
// Giving: the game's own purchase transaction with no price (wallet::addItems: ReSerendipity's #223, as Gamen0ut's #236
// uses it; works in game, 15 Dec: STAKS cards and a business card), to Jason or Lucia, whose inventory is saved with the
// game: what lands stays. The game finds the slot (cards, story items and documents in their pockets). Have: the game's
// own quantity of it (a stack counts as many as it holds). Thanks also to badswine (#131), Maxello1 (#122), realKarasu
// (#98) and AC-Storm-YT (#125), whose transaction work this stands on.
// Collection (EXP): the game's collectable registry (_COLLECTABLE_GET_CATEGORY / _GET_NUM_FOUND / _INCREMENT_NUM_FOUND,
// read in game_scarlett_master.exe 1.0.2.1: a hash table looked up by a 32-bit key, each entry an object with its own
// found count; an unknown key does nothing and answers 0). Kerosene asks it about each item; only an item it knows is
// marked found, once (never counted up twice). Missing Only hides what you have and what the registry has as found.
// UI fiber (menu callbacks, the counts: natives without waits); gives on the worker fiber.
#include "kerosene.h"

#include <cstdlib>
#include <cstring>

namespace items {
namespace {
#include "items_catalog.inc"

constexpr int kCatCount = int(sizeof(kItemCats) / sizeof(kItemCats[0]));
constexpr size_t kItemCount = sizeof(kItems) / sizeof(kItems[0]);
constexpr uint64_t kCollCategory = 0xE5A161098DA2AD0Dull;   // _COLLECTABLE_GET_CATEGORY(item) -> its category, 0 unknown
constexpr uint64_t kCollFound = 0xB2C37E9607C2C225ull;      // _COLLECTABLE_GET_NUM_FOUND(item)
constexpr uint64_t kCollAddFound = 0x0C793668C159D1A9ull;   // _COLLECTABLE_INCREMENT_NUM_FOUND(item, n)
constexpr uint64_t kCountWithItem = 0x0368842118780FA2ull;  // _INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID(inv, item, bool) -> quantity
constexpr double kHaveFresh = 1.5;                          // seconds a count of your inventory is kept
constexpr size_t kSearchMost = 200, kSearchAllMost = 60;

int catIndex(const char* name) {
    for (int i = 0; i < kCatCount; ++i)
        if (!strcmp(kItemCats[i], name)) return i;
    return -1;
}
const int kCatStory = catIndex("Story Items"), kCatHunting = catIndex("Hunting & Wildlife"),
          kCatHidden = catIndex("Hidden & Unused");
bool expCat(int c) { return c == kCatStory || c == kCatHunting || c == kCatHidden; }

// What each category is (its link's description), by its name in items_catalog.inc.
const char* catDesc(int c) {
    static const struct { const char* cat; const char* desc; } kDesc[] = {
        {"STAKS Cards", "Every STAKS trading card (sports stars, comics, celebrities...), by who's on it, in each of "
                        "its colors."},
        {"Treasures & Relics", "Treasures to find: relics, doubloons, meteorites, the pocket watch and the rest."},
        {"Magazines & Comics", "Magazines and comics, issue by issue."},
        {"Books & Movies", "Books to read and the movies."},
        {"Notes, Photos & Letters", "Notes, letters, photos, maps, logbooks and clipboards found around the world."},
        {"Memberships & Passes", "Gym and club memberships, passes, tickets, waivers and cards."},
        {"Valuables & Watches", "Watches, rings, necklaces, chains, phones and data to sell."},
        {"Story Items", "Items missions hand you. Outside their mission they may do nothing or confuse it: save "
                        "first."},
        {"Food & Drink", "Food, drinks and snacks."},
        {"Health & Boosts", "Health kits, adrenaline, smokes and the other boosts."},
        {"Tools & Lures", "Lockpicks, jammers, the Key Cloner, the parachute, fishing lures and the other tools."},
        {"Contraband & Cash", "Drugs, marked bills, bags of cash and gold."},
        {"Hunting & Wildlife", "Hunted animals, Ruined, Good or Pristine, as hunting gives them, to sell."},
        {"Supplies & Salvage", "Paint, fuel, car batteries and other supplies."},
        {"Hidden & Unused", "In the game's files with no name of their own: they may do nothing."},
    };
    for (const auto& d : kDesc)
        if (!strcmp(d.cat, kItemCats[c])) return d.desc;
    return "";
}

std::string catName(int c) { return i18n::name("category", kItemCats[c], kItemCats[c]); }
std::string shownName(const CatItem& it) { return i18n::nameHash("item", it.hash, it.name); }
std::string groupName(int g) { return i18n::name("item_group", kItemGroups[g], kItemGroups[g]); }
const CatItem* findItem(uint32_t h) {
    for (const CatItem& it : kItems)
        if (it.hash == h) return &it;
    return nullptr;
}

bool g_missingOnly = false, g_markFound = true;
int g_amount = 1;
int g_cat = 0, g_group = 0;
int g_main = -1, g_catPage = -1, g_groupPage = -1, g_resultsPage = -1;
std::string g_query;
std::vector<const CatItem*> g_results;

// ---- what you have ------------------------------------------------------------------------------------------------
// How many you have: the game's own quantity (_INVENTORY_GET_INVENTORY_ITEM_COUNT_WITH_ITEMID, the item's quantity
// in the whole inventory: a stack counts as many as it holds), else the records under your character (inv::counts).
std::unordered_map<uint32_t, int> g_have;
double g_haveAt = -1e9;
bool g_haveOk = false;
int g_invId = -1;
int quantity(int invId, uint32_t h) {
    if (invId == -1 || !game::nativeOk(kCountWithItem)) return -1;
    const long long q = vh::invoke<long long>(kCountWithItem, invId, h, FALSE);
    return q < 0 ? 0 : int(std::min<long long>(q, 999999));
}
void refreshHave(bool force = false) {
    const double now = util::now();
    if (!force && now - g_haveAt < kHaveFresh) return;
    g_haveAt = now;
    g_invId = wardrobe::inventoryOf(game::me());
    g_haveOk = inv::counts(game::me(), &g_have);
}
int have(uint32_t h) {
    const int q = g_haveOk ? quantity(g_invId, h) : -1;
    if (q >= 0) return q;
    const auto it = g_have.find(h);
    return it == g_have.end() ? 0 : it->second;
}

// ---- the game's collection ----------------------------------------------------------------------------------------
bool collOk() { return game::nativeOk(kCollCategory) && game::nativeOk(kCollFound) && game::nativeOk(kCollAddFound); }
std::unordered_map<uint32_t, uint32_t> g_collCat;  // item -> its collectable category (0: the registry doesn't know it)
uint32_t collCategory(uint32_t h) {
    const auto it = g_collCat.find(h);
    if (it != g_collCat.end()) return it->second;
    const uint32_t c = collOk() ? vh::invoke<uint32_t>(kCollCategory, h) : 0;
    g_collCat[h] = c;
    return c;
}
int collFound(uint32_t h) { return collCategory(h) ? vh::invoke<int>(kCollFound, h) : 0; }
// Marked found once: never counted up past 1 by Kerosene. True if it counts as found now.
bool markFound(uint32_t h) {
    if (!collCategory(h)) return false;
    if (collFound(h) > 0) return true;
    vh::invoke<void>(kCollAddFound, h, 1);
    const int n = collFound(h);
    util::log("items: %08X marked found in the collection (category %08X): %d", h, collCategory(h), n);
    return n > 0;
}
bool missing(const CatItem& it) { return have(it.hash) == 0 && collFound(it.hash) == 0; }

std::string haveText(uint32_t h) {
    const int n = have(h);
    std::string s = n > 1 ? util::fmt(i18n::tr("Have x%d").c_str(), n) : n ? i18n::tr("Have") : std::string();
    if (collFound(h) > 0) s += (s.empty() ? "" : ", ") + i18n::tr("Found");
    return s;
}

// ---- giving ---------------------------------------------------------------------------------------------------------
// Worker fiber. The game's own purchase transaction, without a price (wallet::addItems, from ReSerendipity's #223 as
// Gamen0ut's #236 uses it for the consumables in the same pockets slot): a transaction, one change per item in the slot
// the game finds for it, one commit. Read in game_scarlett_master.exe 1.0.2.1 (research/items/CATALOG.md):
// VI_GIVE_ITEM_TO_PED_ASYNC only reaches the weapon inventory (its submit, 0x2EE4C60, is the weapon inventory's), so anything else is
// accepted (status 5) and dropped; it stays as the last try (weapon parts, tools). The result is the game's own quantity.
const char* addItemsResult(int r) {
    switch (r) {
        case 0: return "committed";
        case 1: return "inventory not ready";
        case 2: return "no transaction";
        case 3: return "nothing to commit (no slot for it)";
        case 4: return "fault";
        case -1: return "not usable on this build";
        case -2: return "no inventory query";
        case -3: return "not in this build";
        default: return "?";
    }
}
int anywhere(int invId, const uint64_t root[2], uint32_t h, inv::Found* where = nullptr) {
    inv::Found f;
    int n = 0;
    inv::findUnder(invId, root, h, &f, 0, &n);
    if (where) *where = f;
    return n;
}
std::string giveNow(uint32_t h, int amount, bool mark) {
    const Ped p = game::me();
    // -1 is "no inventory"; a story character's id can be any other value, negative ones too (Jason's is 0xC0000003).
    const int invId = wardrobe::inventoryOf(p);
    if (invId == -1) return i18n::tr("Only Jason and Lucia keep items: be one of them (Model Changer > Restore Original Character)");
    const CatItem* it = findItem(h);
    const std::string nm = it ? shownName(*it) : util::fmt("0x%08X", h);
    amount = std::max(1, amount);
    uint64_t root[2] = {};
    const bool haveRoot = inv::rootOf(invId, root);
    // How many there are: the game's quantity, else the records.
    auto howMany = [&]() { const int q = quantity(invId, h); return q >= 0 ? q : haveRoot ? anywhere(invId, root, h) : 0; };
    const int had = howMany();
    const int foundBefore = collFound(h);
    int now = had;
    const char* how = nullptr;
    std::string why;
    bool anyTaken = false;
    auto waitFor = [&]() {
        for (int frame = 0; frame < 45; frame += 5) {
            now = howMany();
            if (now > had) return true;
            for (int w = 0; w < 5; ++w) WAIT(0);
        }
        return false;
    };
    // The purchase transaction: `amount` changes of one each, in one commit.
    std::vector<uint32_t> batch(size_t(std::min(amount, 25)), h);
    int kept = 0, refused = 0;
    const int r = wallet::addItems(p, batch.data(), int(batch.size()), &kept, &refused);
    util::log("items: add %08X x%d through the game's transaction: %s (%d in, %d without a slot)", h, amount,
              addItemsResult(r), kept, refused);
    if (r == 0) {
        anyTaken = true;
        if (waitFor()) how = "transaction";
    } else if (r == -3 && simGive) {  // the simulator: no game to call
        anyTaken = simGive(h, amount, &why);
        if (anyTaken && waitFor()) how = "transaction";
    } else if (r != -3 && r != -1) {
        why = addItemsResult(r);
    }
    if (!how && !(r == -3 && simGive)) {  // the weapon inventory's give: weapon parts and tools land through it
        const uint64_t none[2] = {0, 0};
        const bool taken = vspawn::giveQuantity(p, none, h, amount, 1, &why);
        util::log("items: give %08X x%d (weapon inventory): %s", h, amount, taken ? "taken" : why.c_str());
        anyTaken = anyTaken || taken;
        if (taken && waitFor()) how = "weapon inventory";
    }
    refreshHave(true);
    const int foundAfter = collFound(h);
    inv::Found at;
    if (haveRoot && now > had) anywhere(invId, root, h, &at);
    util::log("items: give %08X x%d: have %d -> %d%s; collection %08X found %d -> %d; under %08X in slot %08X", h, amount, had,
              now, how ? util::fmt(" (landed: %s)", how).c_str() : " (landed nowhere)", collCategory(h), foundBefore, foundAfter,
              at.parentItem, at.slot);
    if (!anyTaken)
        return util::fmt(i18n::tr("The game didn't take %s (%s)").c_str(), nm.c_str(), why.empty() ? "?" : why.c_str());
    std::string msg;
    if (now > had) msg = util::fmt(i18n::tr("%s: in your inventory").c_str(), nm.c_str());
    else if (foundAfter > foundBefore) return util::fmt(i18n::tr("%s: the game counted it as found in its collection (it keeps no item for it)").c_str(), nm.c_str());
    else return util::fmt(i18n::tr("%s: the game took it but it isn't in your inventory (the log says more)").c_str(), nm.c_str());
    if (mark && collCategory(h)) {
        if (markFound(h)) msg += i18n::tr(", and found in the game's collection");
        else msg += i18n::tr(" (the game's collection didn't count it)");
    }
    return msg;
}
void giveJob(uint32_t h, std::string nm) {
    const int amount = g_amount;
    const bool mark = g_markFound;
    jobs::post(util::fmt("Giving %s", nm.c_str()).c_str(), [h, amount, mark] {
        util::notify("%s", giveNow(h, amount, mark).c_str());
        ui::refresh();  // Have, and Missing Only's rows
    });
}

// ---- rows -------------------------------------------------------------------------------------------------------------
std::string rowDesc(const CatItem& it) {
    std::string d = *it.desc ? i18n::nameHash("item_desc", it.hash, it.desc) : std::string();
    const int c = it.cat;
    const char* note = c == kCatStory ? "A mission item: outside its mission it may do nothing or confuse it (save "
                                        "first)."
                     : c == kCatHidden ? "In the game's files with no name of its own: it may do nothing."
                     : c == kCatHunting ? "A hunted animal, as hunting gives it (not checked in game)."
                                        : nullptr;
    if (note) d += (d.empty() ? "" : " ") + i18n::tr(note);
    if (d.empty()) d = i18n::tr("Into your inventory.");
    return d + util::fmt(" (0x%08X)", it.hash);
}
void itemRow(ui::Menu& m, const CatItem& it) {
    const uint32_t h = it.hash;
    const std::string nm = shownName(it);
    m.action(nm, rowDesc(it), [h, nm] { giveJob(h, nm); }).val([h] { return haveText(h); }).thing("item", util::fmt("%08X", h));
    if (expCat(it.cat)) m.exp();
}
// Items of a category in a group (0: none), as listed; Missing Only filtered.
struct Tally { int total = 0, mine = 0, shown = 0; };
Tally tally(int cat) {
    Tally t;
    for (const CatItem& it : kItems) {
        if (it.cat != cat) continue;
        ++t.total;
        const bool miss = missing(it);
        t.mine += !miss;
        t.shown += !g_missingOnly || miss;
    }
    return t;
}

void buildCategory(ui::Menu& m) {
    if (g_cat < 0 || g_cat >= kCatCount) return;
    refreshHave();
    m.title = catName(g_cat);
    int lastGroup = -1;
    for (size_t i = 0; i < kItemCount; ++i) {
        const CatItem& it = kItems[i];
        if (it.cat != g_cat) continue;
        if (!it.group) {
            if (!g_missingOnly || missing(it)) itemRow(m, it);
            continue;
        }
        if (it.group == lastGroup) continue;  // a group's items are next to each other (the list is sorted so)
        lastGroup = it.group;
        const int g = it.group;
        Tally t;
        std::string names;
        int listed = 0;
        for (size_t j = i; j < kItemCount && kItems[j].group == g && kItems[j].cat == g_cat; ++j) {
            const bool miss = missing(kItems[j]);
            ++t.total;
            t.mine += !miss;
            t.shown += !g_missingOnly || miss;
            if (listed < 4) names += (names.empty() ? "" : ", ") + shownName(kItems[j]), ++listed;  // a few, then a count
        }
        if (t.total > listed) names += util::fmt(i18n::tr(" and %d more").c_str(), t.total - listed);
        if (!t.shown) continue;
        if (t.total == 1) { itemRow(m, it); continue; }
        const std::string v = util::fmt("%d / %d", t.mine, t.total);
        m.link(groupName(g), g_groupPage, names, [g] { g_group = g; }).val([v] { return v; });
        if (expCat(g_cat)) m.exp();
    }
    if (m.items.empty()) m.info("Nothing Missing", g_missingOnly ? "You have everything here (Missing Only is on)." : "");
}
void buildGroup(ui::Menu& m) {
    refreshHave();
    m.title = groupName(g_group);
    for (const CatItem& it : kItems)
        if (it.group == g_group && it.cat == g_cat && (!g_missingOnly || missing(it))) itemRow(m, it);
    if (m.items.empty()) m.info("Nothing Missing", "You have every one of these (Missing Only is on).");
}

// Every word in the item's name (in your language or English) or its group's. The names, lowercased, are kept per
// language (built on the first search, again after a language change), so typing doesn't redo 1,627 of them a key.
std::vector<std::string> g_haystack;
std::string g_haystackLang;
bool matches(const CatItem& it, const std::vector<std::string>& words) {
    if (words.empty()) return false;
    if (g_haystack.empty() || g_haystackLang != i18n::language()) {
        g_haystackLang = i18n::language();
        g_haystack.clear();
        g_haystack.reserve(kItemCount);
        for (const CatItem& x : kItems) {
            std::string h = util::lower(shownName(x)) + "\n" + util::lower(x.name);
            if (x.group) h += "\n" + util::lower(groupName(x.group)) + "\n" + util::lower(kItemGroups[x.group]);
            g_haystack.push_back(std::move(h));
        }
    }
    const std::string& h = g_haystack[size_t(&it - kItems)];
    for (const std::string& w : words)
        if (h.find(w) == std::string::npos) return false;
    return true;
}
std::vector<std::string> wordsOf(const std::string& text) {
    std::vector<std::string> w;
    for (const std::string& t : util::split(util::lower(util::trim(text)), ' '))
        if (!t.empty()) w.push_back(t);
    return w;
}
void runSearch() {
    g_results.clear();
    const std::vector<std::string> words = wordsOf(g_query);
    for (const CatItem& it : kItems)
        if (matches(it, words) && g_results.size() < kSearchMost) g_results.push_back(&it);
}
void buildResults(ui::Menu& m) {
    refreshHave();
    m.title = g_query.empty() ? i18n::tr("Search Results") : g_query;
    for (const CatItem* it : g_results)
        if (!g_missingOnly || missing(*it)) itemRow(m, *it);
    if (m.items.empty()) m.info("No results", g_results.empty() ? "Nothing by that name: try part of it (\"gold\", \"issue\", \"doubloon\")."
                                                                 : "You have all of them (Missing Only is on).");
}

void buildMain(ui::Menu& m) {
    refreshHave();
    m.action("Search Items", "Find any item as you type; part of a name is enough (\"doubloon\", \"issue\").", [] {
        ui::textInput(i18n::tr("Item name:"), g_query, [](const std::string& typed) {
            g_query = util::trim(typed);
            if (g_query.empty()) return;
            runSearch();
            ui::push(g_resultsPage);
        });
    }).val([] { return g_query; });
    m.toggle("Missing Only", &g_missingOnly, "Show only what you don't have and the game hasn't counted as found: "
             "what you missed.", [] { ui::refresh(); });
    m.integer("Amount", &g_amount, 1, 20, 1, "%d", "How many of each to give (food, drinks and other things that stack).");
    m.toggle("Mark Found in Collection", &g_markFound, "Also marks what you get as found in the game's collection, "
             "once, as picking it up would. Unlocks nothing else.").exp();
    for (int c = 0; c < kCatCount; ++c) {
        const Tally t = tally(c);
        const std::string v = util::fmt("%d / %d", t.mine, t.total);
        m.link(catName(c), g_catPage, catDesc(c), [c] { g_cat = c; }).val([v] { return v; });
        if (expCat(c)) m.exp();
    }
    m.link("Unique Weapon Variants", weapons::variantsMenu(), "The 130 one-of-a-kind weapons: shop exclusives, story "
           "signatures and ones named for who carries them.");
    m.action("Register What I Have", "Marks everything you carry that the collection hasn't counted yet as found. "
             "Gives and unlocks nothing.", [] {
        refreshHave(true);
        int n = 0, known = 0;
        for (const CatItem& it : kItems) {
            if (!have(it.hash) || !collCategory(it.hash)) continue;
            ++known;
            if (collFound(it.hash) == 0 && markFound(it.hash)) ++n;
        }
        util::log("items: register: %d of %d tracked items you have counted now", n, known);
        if (!collOk()) util::notify("This game build has no collection to register in");
        else if (!known) util::notify("Nothing you have is tracked by the game's collection");
        else util::notify("Registered %d (%d you have are tracked)", n, known);
        ui::refresh();
    }).exp();
    m.info("Items", "Every kind of item Jason and Lucia can keep, from the game's catalog. Have: how many you carry "
           "now.", [] { return util::fmt("%zu", kItemCount); });
    if (!g_haveOk) m.info("Your Inventory", "Can't be read: only Jason and Lucia keep items.", [] { return i18n::tr("none"); });
}
}  // namespace

std::function<bool(uint32_t, int, std::string*)> simGive;
const int& testAmount() { return g_amount; }

int buildMenu() {
    // Favorites (0.13.0): = on an item anywhere puts it on Favorites > Items, given from there as from its category.
    favorites::addKind("item", "Items", "Your favorite items: Enter adds one to your inventory (the Amount set in Item Spawner).",
                       [](ui::Menu& m, const std::string& id) {
        const CatItem* it = findItem(uint32_t(strtoul(id.c_str(), nullptr, 16)));
        if (!it) return false;
        itemRow(m, *it);
        return true;
    });
    g_main = ui::create("Item Spawner", "item_spawner");
    g_catPage = ui::create("Items", "item_category");
    g_groupPage = ui::create("Items", "item_group");
    g_resultsPage = ui::create("Search Results", "item_results");
    ui::get(g_main).rebuild = buildMain;
    ui::get(g_catPage).rebuild = buildCategory;
    ui::get(g_groupPage).rebuild = buildGroup;
    ui::get(g_resultsPage).rebuild = buildResults;
    // Search All (0.13.0): items by name, given as from the Item Spawner; More opens its own search with the text.
    search::addSource("Items", [](ui::Menu& m, const std::string& q) {
        const std::vector<std::string> words = wordsOf(q);
        if (words.empty()) return;
        refreshHave();
        size_t n = 0;
        for (const CatItem& it : kItems) {
            if (!matches(it, words)) continue;
            if (++n > kSearchAllMost) break;
            itemRow(m, it);
        }
    }, [](const std::string& q) {
        g_query = util::trim(q);
        runSearch();
        ui::push(g_resultsPage);
    });
    return g_main;
}

// ---- Spawn by Hash ----------------------------------------------------------------------------------------------------
bool known(uint32_t h) { return findItem(h) != nullptr; }
std::string label(uint32_t h) {
    const CatItem* it = findItem(h);
    return it ? shownName(*it) : std::string();
}
std::string detail(uint32_t h) {
    const CatItem* it = findItem(h);
    if (!it) return std::string();
    return it->group ? catName(it->cat) + ", " + groupName(it->group) : catName(it->cat);
}
// 0.14.2 (#236): how many of an item the ped holds, by the game's own count (-1: not Jason or Lucia, or unreadable).
int heldCount(const Ped& p, uint32_t item) { return quantity(wardrobe::inventoryOf(p), item); }
void giveMe(uint32_t h) {
    const std::string nm = label(h).empty() ? util::fmt("0x%08X", h) : label(h);
    giveJob(h, nm);
}
std::vector<std::pair<uint32_t, std::string>> findItems(const std::string& text, size_t most) {
    std::vector<std::pair<uint32_t, std::string>> out;
    const std::vector<std::string> words = wordsOf(text);
    for (const CatItem& it : kItems) {
        if (out.size() >= most) break;
        if (matches(it, words)) out.emplace_back(it.hash, shownName(it));
    }
    return out;
}

// ---- lab --------------------------------------------------------------------------------------------------------------
// lab items: what the game's collection says about every item (tracked or not, its category, found), and your
// inventory's records against the inventory's own count native, for the log (research/items/CATALOG.md).
std::string scanLab() {
    refreshHave(true);
    int nodes = 0;
    std::unordered_map<uint32_t, int> c;
    inv::counts(game::me(), &c, &nodes);
    const int invId = wardrobe::inventoryOf(game::me());
    std::map<uint32_t, int> cats;
    int tracked = 0, found = 0, mine = 0;
    std::string ex;
    for (const CatItem& it : kItems) {
        const uint32_t cat = collCategory(it.hash);
        const int f = cat ? collFound(it.hash) : 0;
        const int n = have(it.hash);
        const auto rec = g_have.find(it.hash);
        const int records = rec == g_have.end() ? 0 : rec->second;
        if (cat) { ++tracked; ++cats[cat]; }
        found += f > 0;
        if (n) {
            ++mine;
            const int native = quantity(invId, it.hash);
            util::log("items: have %08X %s: quantity %d, records %d, collection %08X found %d", it.hash, it.name, native, records, cat, f);
        } else if (cat && tracked <= 40) {
            util::log("items: tracked %08X %s: category %08X, sub %08X, found %d", it.hash, it.name, cat,
                      vh::invoke<uint32_t>(0x99A897B09FAD4B21ull, it.hash), f);
        }
        if (cat && ex.size() < 300) ex += util::fmt(" %s", it.name);
    }
    std::string catText;
    for (const auto& [k, v] : cats) catText += util::fmt(" %08X:%d", k, v);
    util::log("items: collection natives %s; %d of %zu items tracked (%s), %d found; you have %d; %d records read",
              collOk() ? "present" : "missing", tracked, kItemCount, catText.c_str(), found, mine, nodes);
    return util::fmt("items: %zu in the list; the collection tracks %d (%d found); you have %d (%d records read).%s", kItemCount,
                     tracked, found, mine, nodes, tracked ? (" e.g." + ex).c_str() : "");
}
std::string giveLab(uint32_t h, bool mark) { return giveNow(h, 1, mark); }
}  // namespace items
