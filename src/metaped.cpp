// Kerosene - clothes off the ped you control, through the game's own MetaPed code (0.9.2, GitHub issue #13).
//
// Why the wardrobe's Take Off Everything did nothing: it cleared the inventory's worn flags and then respawned the
// character (rebuildStoryCharacter), and the respawn dressed it again from its outfit: the clothes were back about a
// second later (arcalone's test, issue #13). It also sent the body item (Female 0xF31883A7 / Male 0x28B9713F, which
// the catalog lists under "Other") for removal and counted every request as removed before reading anything back.
//
// What this does instead (arcalone's approach in issue #13, rebuilt here and checked against the 1.0.2.1 executable):
// a ped's look is a list of MetaPed components, each in a category (hats, tshirts, basetops...). The game's own
// removal routine takes a list of categories off the live ped, on the script thread:
//   0x027AB720  void (CPed*, const {u32* categories; u32 count; u32 pad}*, removedOut* or null, u8 flags)
//               reads the ped's ECS handle (+0x9C), finds its MetaPed object (0x00FE83B0), removes every component
//               in those categories (0x03998880 -> 0x027A9AA0) and queues the ped's rebuild. The game itself calls it
//               from _0x115D54F1C14FDA93 (with its own 6 categories) and three other places. flags 0x1D as tested in
//               game in issue #13 (0 takes the ped's default).
//   0x0526E340  CPed* from the 16-byte entity reference (the resolver the ped natives use: type check 0x94821659)
//   0x00FE83B0  MetaPed object from the ECS handle; its component list (read by 0x027A9AA0 and 0x03998B20):
//               count +0x160, blocks of 3 entries at +0x168 + (i / 3) * 8, entry (i % 3) * 0x28, entry +0 the
//               component's definition, definition +0x54 its category hash.
// Category hashes are joaat of their names; the names come from the game's settings.zmt category table (241
// categories, 211 named by matching hashes; research\wardrobe\NOTES.md). The body is two layers, basetops and
// basebottoms (a story model's bodyuppers and bodylowers, 0.10.0): never removed, and a ped without both (some models
// wear their skin in their clothes) only loses its accessories. Underwear and swimwear come off too; hair, face, eyes, teeth, nails and every category not listed here stay.
// Same build only (PE timestamp), every routine's first bytes checked, every call and read under SEH.
//
// 0.10.0: one piece onto any ped (NPCs, peds you spawned or became; GitHub issue #1). nvianin's path from issue #1
// (github.com/nvianin, tested by them under larp),
// checked against the 1.0.2.1 executable, where the game's own StreamAndEquipItem (0x02F800E0) does the same steps:
//   0x01A67930  BuildItemKey(u8 key[12], u32 item, u32 gender, u32 pack): pack 0 is the item's default pack
//               (0x44E21C90). gender: the model's +0x264 field is neither 0 nor 0xF6A70676 (0x04EAD9E0, xor 1, as
//               0x02F800E0 works it out). Then key[10] = 0x0F, every LOD, as 0x02F800E0 sets it.
//   0x019E4DD0  IsMetaPedAssetResident(const key*) -> bool
//   0x007A0E80  RequestMetaPedAsset(key* out, const key*, u32 0, const float pos[4] (16-byte aligned), Delegate*,
//               Delegate*), both delegates empty: 0x02F800E0's own fire-and-forget request. out is the key when the
//               game took the request, its invalid key when not.
//   then the game's script command _0x33E80177B03DA5B6 (Ped, key bytes 0-7, key bytes 8-11, TRUE): it finds the ped
//   again from its reference, checks the key (0x00369730), puts the loaded piece on with DirectEquipItem (0x019E4E60,
//   mode 1, empty delegates, as 0x02F800E0 once the piece is loaded) and records it in the ped's look.
//   _0xD91AA37E72B91618 (Ped, item) is the script command that takes an item off (0x019E50C0, by the item's hash).
// Not used: 0x02F800E0 itself. When the piece isn't loaded yet it queues its own completion, which holds on to the
// ped; nvianin hit a crash (0x04FAF65F) when that ped was streamed out first. Here nothing is left waiting inside
// the game: Kerosene waits, then equips through the script command, which finds the ped again or does nothing.
//
// What a ped wears, piece by piece (0.10.0): each component's definition holds its item hash at +0x50 (category +0x54);
// the game's own RemoveMetaPedItem (0x019E50C0 (ecs handle, item, 0) -> 0x039989B0 -> 0x027A9BC0) finds pieces by it.
// Next to the definition (entry +8) is the record the game copies out when a piece is removed, which holds the
// piece's 12-byte key; Kerosene only takes a key from it after checking it (the piece's item at +0, 0xFF at +11), so
// an outfit can be saved and put back exactly, NPC pieces from the game's own packs included. Key byte 8 is
// (gender << 4) | 1 (0x01A67930), byte 9 gets 0x04 from 0x007A0E70, byte 10 the LOD mask.
#include "kerosene.h"
#include "undo.h"
#include "piece_asks.h"
#include "look_dress.h"
#include "look_room.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>

namespace metaped {

bool roomFor(const PieceKey& k, std::string* why);  // 0.15.5 (#551): below, with the requests counted and taken back
void noteAsked(const PieceKey& k);
// ViceHook says when a ped is dressed, also when it's Kerosene that does it (0.15.0). It leaves its own out for 3 s, and so do we.
namespace {
struct Ours { uint64_t a, b; double until; };
std::vector<Ours> g_ours;
void note(const Ped& p) {
    const double now = util::now();
    g_ours.erase(std::remove_if(g_ours.begin(), g_ours.end(), [&](const Ours& o) { return o.until < now || (o.a == p.a && o.b == p.b); }), g_ours.end());
    g_ours.push_back({p.a, p.b, now + 3});
}
}  // namespace
bool dressedLately(const Entity& p) {
    return std::any_of(g_ours.begin(), g_ours.end(), [&, now = util::now()](const Ours& o) { return o.a == p.a && o.b == p.b && o.until >= now; });
}
// 0.15.5 (#551): a whole look p is dressed in goes on some frames later. Until then its pieces are counted here (full).
namespace {
struct Coming {
    Ped ped;
    size_t pieces;  // 0: not known, `was` is what they wore before it
    double at;
    std::vector<Component> was, last;
    double shownAt;  // since when it hasn't changed any more (-1: it doesn't show yet)
};
std::vector<Coming> g_looksComing;
constexpr double kShowsWithin = 3.0;  // a piece or a look that doesn't show by then didn't go on
constexpr double kLookHolds = 0.4, kLookSame = 2.0;  // a look of a model's own shows whole then; one that changes nothing is what they wore already
bool lookIsComing(const Coming& c, const Ped& p, double now) { return c.ped == p && now >= c.at && now - c.at <= kShowsWithin; }
// What of these items goes in one build on p, and how many pieces it will wear then. held: what the game kept of the items. What's on
// p that isn't clothing, an accessory or hair (the head, the body, tattoos, make-up) comes on top: a build may leave some of it out.
lookroom::Fit fitLook(const Ped& p, const std::vector<uint32_t>& items, const std::vector<uint32_t>& held, const std::vector<uint32_t>& spare,
                       size_t* pieces) {
    std::vector<Worn> on;
    worn(p, &on, nullptr);
    const size_t own = size_t(std::count_if(on.begin(), on.end(), [&held](const Worn& x) {
        return !listable(x.cat) && !hair(x.cat) && std::find(held.begin(), held.end(), x.item) == held.end(); }));
    const lookroom::Fit f = lookroom::fit(items, held, own, size_t(kMostPieces), spare);
    *pieces = items.empty() ? on.size() : held.size() - std::min(f.left.size(), held.size()) + own;  // no items: the ped's own old look
    return f;
}
// The build filled with items, then without what there's no room for, until it fits: the game copies some of what's on the ped into it
// (0x01AD8E10), so leaving a piece out of the list doesn't always make it shorter. fill(list, &held): 1 filled, afresh each time.
int fillToFit(const Ped& p, const std::vector<uint32_t>& items, const std::vector<uint32_t>& spare, std::vector<uint32_t>* left, size_t* pieces,
              const std::function<int(const std::vector<uint32_t>&, std::vector<uint32_t>*)>& fill) {
    std::vector<uint32_t> list = items, held, out;
    int r = fill(list, &held);
    for (int go = 0; r == 1 && go < 8; ++go) {
        const lookroom::Fit f = fitLook(p, list, held, spare, pieces);
        if (f.left.empty()) break;
        list = f.build;
        out.insert(out.end(), f.left.begin(), f.left.end());
        r = fill(list, &held);
    }
    if (!out.empty())
        util::log("metaped: a look of %zu pieces, with what stays on more than the %d the game can hold on one ped: %zu left out of the build, %zu in it", items.size(),
                  kMostPieces, out.size(), *pieces);
    if (left) *left = out;
    return r;
}
}  // namespace
namespace {
void lookComing(const Ped& p, size_t pieces, const std::vector<Component>& was) {
    const double now = util::now();
    g_looksComing.erase(std::remove_if(g_looksComing.begin(), g_looksComing.end(), [&](const Coming& c) {
        return c.ped == p || !lookIsComing(c, c.ped, now); }), g_looksComing.end());
    g_looksComing.push_back({p, pieces, now, was, {}, -1});
}
// The pieces to count for the look on its way onto p, who wears `on` now (0: none is).
size_t comingPieces(const Ped& p, const std::vector<Component>& on, double now) {
    for (Coming& c : g_looksComing) {
        if (!lookIsComing(c, p, now)) continue;
        if (c.pieces) return c.pieces;
        if (differs(c.was, on) && (c.shownAt < 0 || differs(c.last, on))) c.shownAt = now, c.last = on;
        if (now - (c.shownAt < 0 ? c.at : c.shownAt) < (c.shownAt < 0 ? kLookSame : kLookHolds)) return size_t(kMostPieces);
        c.at = -1e9;  // it's on: what's on now is what counts
    }
    return 0;
}
}  // namespace
void lookComing(const Ped& p, const std::vector<Component>& was) { lookComing(p, 0, was); }
namespace {
struct Named { uint32_t hash; const char* name; };
// The game's script commands for one piece (0.10.0): _0x33E80177B03DA5B6 (Ped, key lo, key hi, BOOL) -> BOOL puts a loaded
// piece on; _0xD91AA37E72B91618 (Ped, item) takes an item off.
constexpr uint64_t kWearNative = 0x33E80177B03DA5B6ull, kTakeOffNative = 0xD91AA37E72B91618ull;
// Clothing that covers the body: only taken off a ped that has both base layers under it.
const Named kCovering[] = {
    // underwear and swimwear (0.9.2: off too, as before; the two body layers stay)
    {0x768BC00Au, "undies"}, {0x3E3E663Eu, "altundies"}, {0xC78A7E1Bu, "proxyundies"}, {0xA997270Cu, "bras"}, {0x05028601u, "altbras"}, {0xF8B760F6u, "proxybras"}, {0xB26E035Du, "lingerie"}, {0x156C4292u, "altlingerie"}, {0x8BE5B104u, "proxylingerie"}, {0x1FA32872u, "swimsuit"}, {0x12E116B2u, "altswimsuit"}, {0xDBF778A1u, "proxyswimsuit"},
    {0x1B3E549Cu, "shirts"}, {0xD0C4E8D3u, "altshirts"}, {0xC4F25EB5u, "proxyshirts"}, {0xB7174333u, "tshirts"},
    {0x2530336Du, "alttshirts"}, {0x1D36A415u, "proxytshirts"}, {0x3F50F104u, "tanktops"},
    {0xCDC8E407u, "alttanktops"}, {0xC18815D6u, "proxytanktops"}, {0x690FFEE0u, "sweatshirts"},
    {0x2CAA4535u, "altsweatshirts"}, {0x332E92D8u, "proxysweatshirts"}, {0x70D4BE6Au, "hoodies"},
    {0x0818A780u, "althoodies"}, {0x7C3C43E7u, "proxyhoodies"}, {0xB82D0DBAu, "jackets"}, {0xAD664D61u, "altjackets"},
    {0x53D302D9u, "proxyjackets"}, {0xE06D30CEu, "coats"}, {0xECE2D351u, "altcoats"}, {0x9DEBFCC2u, "proxycoats"},
    {0x485EE834u, "vests"}, {0x52B16A2Eu, "altvests"}, {0x995B4F19u, "proxyvests"}, {0xAC641C9Au, "gilets"},
    {0x69BE105Fu, "altgilets"}, {0x58FED40Cu, "proxygilets"}, {0xE067789Fu, "dress"}, {0xF6DA9DB6u, "altdress"},
    {0x98647411u, "proxydress"}, {0x596DBAB8u, "costume"}, {0xF6D4976Du, "cycling"}, {0x1D4C528Au, "pants"},
    {0xC9A23663u, "altpants"}, {0xAED56539u, "proxypants"}, {0x917311A8u, "shorts"}, {0x49C12CE0u, "altshorts"},
    {0xF5D208E9u, "proxyshorts"}, {0xA0E3AB7Fu, "skirts"}, {0xDAB87ACEu, "altskirts"}, {0xFC364CF7u, "proxyskirts"},
    {0xD7C6BADDu, "shoes"}, {0xC694E875u, "altshoes"}, {0xF861E7CAu, "proxyshoes"}, {0x777EC6EFu, "boots"},
    {0x2393DFC8u, "altboots"}, {0xABDEF141u, "proxyboots"}, {0x7B420F92u, "socks"}, {0x0F8C1911u, "altsocks"},
    {0x6034E61Eu, "proxysocks"}, {0xEABE0032u, "gloves"}, {0xBF41715Du, "altgloves"}, {0x8947A41Cu, "proxygloves"},
    {0xF8BB65BEu, "armortorso"}, {0xD61925EEu, "altarmortorso"}, {0x67C09EC8u, "proxyarmortorso"},
    {0x23858DCEu, "armorarm"}, {0xDF42DDF8u, "altarmorarm"}, {0x12805080u, "proxyarmorarm"},
    {0x8E88BCDEu, "armorleg"}, {0xF31023B4u, "altarmorleg"}, {0xD8814344u, "proxyarmorleg"},
};
// Accessories: on and over the clothes (hats, glasses, jewellery, bags, holsters...); safe on any ped.
const Named kAccessories[] = {
    {0x9925C067u, "hats"}, {0x1D79B81Cu, "althats"}, {0xF9C3EB12u, "proxyhats"}, {0x119F1244u, "helmets"},
    {0xFC12C26Eu, "althelmets"}, {0x6AA98185u, "proxyhelmets"}, {0x7505EF42u, "masks"}, {0xAD29236Eu, "altmasks"},
    {0xD06BD5B2u, "proxymasks"}, {0xD49A5421u, "shades"}, {0xBE054C73u, "altshades"}, {0x1C1DD8CEu, "proxyshades"},
    {0x7A4CDFC3u, "goggles"}, {0xBD36AE49u, "altgoggles"}, {0x3599A872u, "proxygoggles"}, {0xBCC9A791u, "headphones"},
    {0xC721C2ABu, "altheadphones"}, {0x29972BF5u, "proxyheadphones"}, {0xCDD4AEB5u, "haircaps"},
    {0x1B59D99Eu, "althaircaps"}, {0x589AD0AEu, "proxyhaircaps"}, {0x83258230u, "hairaccessories"},
    {0x515C25F5u, "althairaccessories"}, {0xD252B18Fu, "proxyhairaccessories"}, {0xB8F8D0AEu, "bandanas"},
    {0x2406AF37u, "altbandanas"}, {0x5519B61Au, "proxybandanas"}, {0x5FC29285u, "neckwear"},
    {0xFE75E818u, "altneckwear"}, {0xE55253E8u, "proxyneckwear"}, {0x284F1925u, "necklaces"},
    {0xC9789984u, "altnecklaces"}, {0x357638EAu, "proxynecklaces"}, {0x7939AA29u, "rings"}, {0x804BC50Du, "altrings"},
    {0x7B434C9Au, "proxyrings"}, {0xE42FA6F7u, "bracelets"}, {0x7FE84E9Eu, "watches"}, {0xFA35111Fu, "altwatches"},
    {0x5B72184Au, "proxywatches"}, {0x1B2AE76Cu, "piercings"}, {0x0F334493u, "altpiercings"},
    {0x4835F342u, "proxypiercings"}, {0x3F7F3587u, "badges"}, {0x35BC0933u, "altbadges"},
    {0x3ABFC3EEu, "proxybadges"}, {0xF833735Au, "pins"}, {0xF463F569u, "altpins"}, {0x3620668Eu, "proxypins"},
    {0x5374A87Eu, "patches"}, {0x98C1C4CEu, "altpatches"}, {0xAE0CADF3u, "proxypatches"},
    {0x2BBA24D3u, "beltbuckles"}, {0x71C2EC23u, "altbeltbuckles"}, {0x041E206Du, "proxybeltbuckles"},
    {0x877A2CF7u, "suspenders"}, {0x81332D8Cu, "altsuspenders"}, {0x507C807Du, "proxysuspenders"},
    {0x76F0E272u, "aprons"}, {0x35C97FE3u, "altaprons"}, {0x1D59E7C9u, "proxyaprons"},
    {0x9BD332FBu, "holstersshoulder"}, {0x2BEF17A5u, "altholstersshoulder"}, {0x3EFBF17Au, "proxyholstersshoulder"},
    {0xE193801Eu, "holstersleg"}, {0xF6C29CF8u, "altholstersleg"}, {0x423D8367u, "proxyholstersleg"},
    {0xECA1A362u, "holstersarm"}, {0x95C392B3u, "altholstersarm"}, {0x813B3D06u, "proxyholstersarm"},
    {0xA0D27180u, "backpacks"}, {0x874E227Fu, "altbackpacks"}, {0x1C25FCFFu, "proxybackpacks"},
    {0x8D150D40u, "handbags"}, {0xB699A081u, "althandbags"}, {0x5FA93914u, "proxyhandbags"},
    {0xB57E3AA1u, "dufflebags"}, {0x9B20585Au, "altdufflebags"}, {0x6A3525F3u, "proxydufflebags"},
    {0xBC87A0F7u, "slings"}, {0xF8F6EA7Du, "altslings"}, {0xB6AA477Fu, "proxyslings"}, {0x36F78B53u, "bagstraps"},
    {0x198C9A6Eu, "altbagstraps"}, {0xBB96160Du, "proxybagstraps"}, {0x1ED4D745u, "parachutes"},
    {0x75060BEDu, "altparachutes"}, {0x9899D996u, "proxyparachutes"}, {0xA478703Eu, "lights"},
    {0x6D7004FEu, "altlights"}, {0x3E433B5Fu, "proxylights"}, {0xEF9F3DC2u, "wings"}, {0x46B0D46Fu, "altwings"},
    {0x25EDE02Au, "proxywings"}, {0xBF718B3Au, "wraps"}, {0xD2F55047u, "altwraps"}, {0x398A31B5u, "proxywraps"},
};
// The body: two layers under the clothes. Jason, Lucia and the ambient peds have basetops / basebottoms; the story and
// cutscene models (cs_mandy...) have bodyuppers / bodylowers instead (0.10.0: in game, 2026-12-08, Take Off Everything
// left Mandy dressed as "no body under its clothes"; her categories are in no category table, the names were found by
// hashing candidates).
constexpr uint32_t kBaseTops = 0x34596CE1u, kBaseBottoms = 0x4E347DC1u;        // joaat("basetops"), joaat("basebottoms")
constexpr uint32_t kBodyUppers = 0x3817131Du, kBodyLowers = 0x44925BFDu;       // joaat("bodyuppers"), joaat("bodylowers")
// The person: never listed in Wearing Now, never taken off, never counted as clothes. Taking one off a ped leaves a hole
// where that part of the body was (in game, 2026-12-08: Mandy's skin parts were listed and came off).
const Named kBody[] = {
    {kBaseTops, "basetops"}, {kBaseBottoms, "basebottoms"}, {0xB094E700u, "altbasetops"}, {0x6EDE472Eu, "altbasebottoms"},
    {0x05DCC7A8u, "proxybasetops"}, {0x121D2B2Bu, "proxybasebottoms"},
    {kBodyUppers, "bodyuppers"}, {kBodyLowers, "bodylowers"}, {0xCFDFF07Du, "altbodyuppers"}, {0x4B894C48u, "altbodylowers"},
    {0x71D870ADu, "proxybodyuppers"}, {0xA684DF51u, "proxybodylowers"},
    {0xAC82AD6Bu, "fullbody"}, {0x20AAFA4Du, "altfullbody"}, {0x5E03C64Bu, "proxyfullbody"},
    {0x378AD10Cu, "heads"}, {0xC43CD230u, "altheads"}, {0x61326BC9u, "proxyheads"},
    {0xEA24B45Eu, "eyes"}, {0x87BBF6B1u, "alteyes"}, {0x53A7715Fu, "proxyeyes"},
    {0x96EDAE5Cu, "teeth"}, {0x5CA211D2u, "altteeth"}, {0xC348277Eu, "proxyteeth"},
    {0xDE72533Bu, "eyelashes"}, {0x9FA9B61Du, "alteyelashes"}, {0xDD786BF7u, "proxyeyelashes"},
    {0xF87BA513u, "eyecaps"}, {0xEE602204u, "alteyecaps"}, {0x123AA1ABu, "proxyeyecaps"},
    {0xB7F3ECA1u, "fingernails"}, {0xC97C0C01u, "altfingernails"}, {0x2F8556CDu, "proxyfingernails"},
    {0x38B84C7Du, "hairstrands"}, {0xCDECC238u, "althairstrands"}, {0x3C31D8BFu, "proxyhairstrands"},
    // a story model's own colouring and make-up (cs_mandy): part of the person, not pieces to take off
    {0x2B7F9BC8u, "skintone"}, {0x7C50AD43u, "brows"}, {0xBC5D1108u, "browscolor"}, {0x83A664E7u, "lashes"},
    {0xBB5A1E47u, "lashescolor"}, {0x83BC550Au, "haircolor"}, {0x9F7CE58Fu, "makeuplipstick"}, {0x8CBFFD53u, "makeupeyeshadow"},
    {0x424F80A0u, "makeupeyeliner"},
};
// 0.15.5, in game (2026-12-29): what a barber's make-up puts on Lucia in place of her own brows and lashes. No body parts: a
// face is whole without them. (A9B16C2E goes with them; its name isn't known.)
const Named kMakeup[] = {
    {0xD45CC3CEu, "makeupfacefull"}, {0x0242A48Fu, "makeupbrows"}, {0x637BC818u, "makeuplashes"},
};
// Hair and beards: listed in Wearing Now (a catalog hairstyle replaces them), never taken off by Take Off Everything.
const Named kHair[] = {
    {0x864B03AEu, "hair"}, {0x7C3689DCu, "althair"}, {0xDCEE8C18u, "proxyhair"},
    {0x44D2709Fu, "beard"}, {0xB84DB493u, "altbeard"}, {0x85DC8364u, "proxybeard"},
};

const Named* find(const Named* b, const Named* e, uint32_t h) {
    for (const Named* p = b; p != e; ++p) if (p->hash == h) return p;
    return nullptr;
}
bool covering(uint32_t h) { return find(std::begin(kCovering), std::end(kCovering), h) != nullptr; }
bool accessory(uint32_t h) { return find(std::begin(kAccessories), std::end(kAccessories), h) != nullptr; }
bool has(const std::vector<uint32_t>& v, uint32_t h) { return std::find(v.begin(), v.end(), h) != v.end(); }
}  // namespace

// 0.15.5 (#494 maqrashi): whatever page, hotkey, outfit, undo or addon puts a piece on someone or takes one off, it ends in
// dress, rebuild, remove, removeItem, wearPiece or removePiece below, or in looks.cpp: they all ask here first. A model is a
// grown-up only when the game's ped data (ped_bodies.inc) gives it a grown-up's body. A child's or a baby's body, a model
// the data doesn't have, and a body made much smaller than any other grown-up's (0.89 and 0.92 of the usual size, two story
// characters: the data doesn't say how old they are; Lucia is 0.94) are all left alone.
constexpr int kSmallestGrownUp = 930;
bool mayChange(uint64_t model) {
    const models::BuiltInPed* m = models::builtInPed(model);
    if (!m || m->animal) return m != nullptr;
    int scale = 0;
    const char body = wearlook::bodyData(m->name, &scale);
    return body && strchr("mfMFb", body) && scale >= kSmallestGrownUp;
}
bool handsOff(const Ped& p, std::string* why) {
    if (!game::exists(p) || (mayChange(game::modelOf(p)) && !wearlook::leftAlone(p))) return false;
    if (why) *why = kHandsOff;
    return true;
}

std::string name(uint32_t h) {
    if (const Named* n = find(std::begin(kCovering), std::end(kCovering), h)) return n->name;
    if (const Named* n = find(std::begin(kAccessories), std::end(kAccessories), h)) return n->name;
    if (const Named* n = find(std::begin(kBody), std::end(kBody), h)) return n->name;
    if (const Named* n = find(std::begin(kMakeup), std::end(kMakeup), h)) return n->name;
    if (const Named* n = find(std::begin(kHair), std::end(kHair), h)) return n->name;
    return util::fmt("%08X", h);
}

#if defined(_WIN32) && defined(_MSC_VER)
namespace {
constexpr uint64_t kResolveRva = 0x0526E340, kMetaRva = 0x00FE83B0, kRemoveRva = 0x027AB720;
// Dressing a ped from its inventory, the way the game does it at 0x0384FA70 (it dresses peds there; the wardrobe is
// read by 0x02772770):
//   0x01AD8D40 (u32* inv out, u8* created out, u8 type 2)       a look inventory
//   0x01AD8A60 (CPed*, u32 inv) -> bool                         tied to the ped
//   0x02772770 (u32 inv, CPed*, const u32 ref[2] or null, 0, 0, 0)  filled; no item: from the ped's own inventory
//                                                                and its wardrobe (what is worn)
//   0x027993D0 (u32 inv, u8 1, Delegate* built, Delegate* failed)  built asynchronously; when built the game's own
//                                                                0x0384FD20 puts it on the ped (0x027782F0) and frees it
// A Delegate is { ctx, invoke(ctx), copy(dst, src), destroy }: the game copies ctx with copy, so the stack is fine.
// 0x0384FA70's: built = { {u32 pedHandle, u32 inv, u8 flag, u32 ref[2]}, 0x0384FD20, 0x02FA9450, 0x00004380 },
// failed = { {u32 inv}, 0x02799220 (frees the inventory), 0x013B41F0, 0x00004380 }. pedHandle is the ped's slot in
// the ped pool (*0x0ABB6918: base, element size, flags at +0x28), as 0x0384FA70 works it out.
constexpr uint64_t kNewInvRva = 0x01AD8D40, kAttachRva = 0x01AD8A60, kFillRva = 0x02772770, kBuildRva = 0x027993D0,
                   kBuiltRva = 0x0384FD20, kCopy20Rva = 0x02FA9450, kFailedRva = 0x02799220, kCopy4Rva = 0x013B41F0,
                   kNopRva = 0x00004380, kPedPoolRva = 0x0ABB6918;
const uint8_t kNewInvSig[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE};
const uint8_t kAttachSig[] = {0x41, 0xB0, 0x02, 0xE9, 0xA8, 0x03, 0x00, 0x00};
const uint8_t kFillSig[] = {0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xA8};
const uint8_t kBuildSig[] = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00, 0x89, 0xCE};
const uint8_t kBuiltSig[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x78, 0x44, 0x8B, 0x01, 0x49, 0x81, 0xF8, 0xFF, 0xFF, 0x01, 0x00,
                             0x0F, 0x84, 0xDA, 0x00, 0x00, 0x00, 0x48, 0x8B, 0x15, 0xDB, 0x6B, 0x36, 0x07};
const uint8_t kCopy20Sig[] = {0x48, 0x85, 0xC9, 0x74, 0x0E, 0x8B, 0x02, 0x89, 0x01};
const uint8_t kFailedSig[] = {0x8B, 0x09, 0xE9, 0x99, 0x92, 0xFD, 0xFF};
const uint8_t kCopy4Sig[] = {0x48, 0x85, 0xC9, 0x74, 0x04, 0x8B, 0x02, 0x89, 0x01, 0xC3};
const uint8_t kNopSig[] = {0xC3, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC};
// The first bytes of each routine in 1.0.2.1 (a moved or patched routine is never called).
const uint8_t kResolveSig[] = {0x56, 0x48, 0x83, 0xEC, 0x20, 0xE8, 0x86, 0x8F, 0x1C, 0xFB, 0x48, 0x85};
// One piece onto any ped (0.10.0): see the top of the file.
constexpr uint64_t kKeyRva = 0x01A67930, kResidentRva = 0x019E4DD0, kRequestRva = 0x007A0E80;
// 0.15.5 (#551): ReleaseMetaPedAsset(const key*) takes back one request for that key, and the store of what is loaded: a
// pointer to {items, u32 item size, u32 how many fit (1,300), i32 in use} (research/wardrobe/NOTES.md, "requests are kept").
constexpr uint64_t kReleaseRva = 0x00C3C670, kStoreRva = 0x078A94E8;
constexpr uint32_t kModelInfoOff = 0x20, kGenderOff = 0x264, kGenderOther = 0xF6A70676u;
constexpr uint64_t kRemoveItemRva = 0x019E50C0;  // RemoveMetaPedItem(u32 ecs handle, u32 item, u32 hide proxy 0)
const uint8_t kRemoveItemSig[] = {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0xC3, 0x89, 0xD6, 0x89, 0xCD, 0xE8};
constexpr uint64_t kOutfitRva = 0x01143140;  // an outfit handle's record: +4 count, +8 {item, variant}[] (0x279EBA5C6B88DD2F reads it so)
const uint8_t kOutfitSig[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x8D, 0x3D, 0x6B, 0x29, 0x75, 0x06, 0x89, 0xCE};
constexpr uint32_t kItemOff = 0x50, kRecordOff = 0x08, kRecordScan = 0x20;
const uint8_t kKeySig[] = {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0xC0, 0x44, 0x89, 0xC5,
                           0x89, 0x11, 0x44, 0x89, 0x49, 0x04, 0x66, 0xC7, 0x41, 0x09};
const uint8_t kResidentSig[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE, 0x48, 0x8D, 0x7C, 0x24, 0x20,
                                0x48, 0x89, 0xF9, 0x48, 0x89, 0xF2, 0xE8};
const uint8_t kReleaseSig[] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x83, 0x39, 0x00, 0x0F, 0x84, 0x4B, 0x01, 0x00, 0x00,
                               0x48, 0x89, 0xCE, 0x48, 0x8D, 0x4C, 0x24, 0x28, 0x48, 0x89, 0xF2};
const uint8_t kRequestSig[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x78, 0x4C, 0x89, 0xC8, 0x4C, 0x8B, 0x8C, 0x24, 0xB8, 0x00,
                               0x00, 0x00, 0x48, 0x89, 0xCF, 0x48, 0x8B, 0x8C, 0x24, 0xB0, 0x00, 0x00, 0x00};
const uint8_t kMetaSig[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00};
const uint8_t kRemoveSig[] = {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x85, 0xC9,
                              0x74, 0x48, 0x83, 0x7A, 0x08, 0x00, 0x48, 0x89, 0xD7, 0x74, 0x3F, 0x8B, 0xA9, 0x9C, 0x00, 0x00, 0x00};
constexpr uint32_t kEcsOff = 0x9C, kCountOff = 0x160, kBlocksOff = 0x168, kEntrySize = 0x28, kCatOff = 0x54;
constexpr uint32_t kMaxComponents = 512;
constexpr uint8_t kFlags = 0x1D;

struct Slice { const uint32_t* categories; uint32_t count; uint32_t reserved; };
static_assert(sizeof(Slice) == 16, "MetaPed category slice layout");
using ResolveFn = uint64_t(__fastcall*)(const void*);
using MetaFn = uint64_t(__fastcall*)(uint32_t);
using RemoveFn = void(__fastcall*)(uint64_t, const Slice*, void*, uint8_t);
struct Delegate { const void* ctx; uint64_t invoke, copy, destroy; };
static_assert(sizeof(Delegate) == 32, "the game copies a delegate as 32 bytes");
#pragma pack(push, 4)
struct BuiltCtx { uint32_t pedHandle, inv; uint8_t flag, pad[3]; uint32_t ref[2]; };
#pragma pack(pop)
static_assert(sizeof(BuiltCtx) == 0x14, "0x0384FA70's context: 0x02FA9450 copies 0x14 bytes");
using NewInvFn = uint64_t(__fastcall*)(uint32_t*, uint8_t*, uint8_t);
using AttachFn = uint8_t(__fastcall*)(uint64_t, uint32_t);
using FillFn = uint64_t(__fastcall*)(uint32_t, uint64_t, const uint32_t*, uint64_t, uint64_t, uint32_t);
using BuildFn = uint8_t(__fastcall*)(uint32_t, uint8_t, const Delegate*, const Delegate*);
using KeyFn = uint8_t*(__fastcall*)(uint8_t*, uint32_t, uint32_t, uint32_t);
using ResidentFn = uint8_t(__fastcall*)(const uint8_t*);
using ReleaseFn = void(__fastcall*)(const uint8_t*);
using RequestFn = void*(__fastcall*)(uint8_t*, const uint8_t*, uint32_t, const float*, const Delegate*, const Delegate*);
using RemoveItemFn = void(__fastcall*)(uint32_t, uint32_t, uint32_t);

uint64_t g_base = 0;
int g_state = 0;        // 0 unchecked, 1 ready, -1 not this build
bool g_faulted = false; // a fault switches it off for the session
std::string g_why;

bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
    return true;
}
// The regions one read has already found readable (0.11.1). readable() is a VirtualQuery system call per page, and a read
// of a lead's pieces asked it four times a piece: several hundred calls, twice a second while Wear Their Look's guard ran.
// VirtualQuery answers for a whole region of pages with the same state, so one answer covers every later address in it.
// A plain struct, so the guarded routines below can hold one.
//
// Kept from one read to the next (0.11.1, perf_log): each VirtualQuery of the game's large heaps took long enough that
// the dozens a read still made cost 4-10 ms, once a second while Wear Their Look's guard watched a lead. The game's
// pieces live in the same few heap regions read after read, so they're asked about once. Memory that changes after
// that is still safe: the reads are guarded, a fault (or a page found unreadable) forgets every region known, and the
// next read asks again. What VirtualQuery is there to keep away (a guard page, as on a thread's stack) isn't in a heap.
struct Regions {
    uint64_t lo[48], hi[48];
    int n;
};
bool readableIn(Regions& r, uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000) {
        bool known = false;
        for (int i = 0; i < r.n && !known; ++i) known = q >= r.lo[i] && q < r.hi[i];
        if (known) continue;
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT ||
            (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
        const uint64_t lo = reinterpret_cast<uint64_t>(mi.BaseAddress), hi = lo + mi.RegionSize;
        const int slot = r.n < 48 ? r.n++ : int((q >> 12) % 48);  // full: one of them makes room
        r.lo[slot] = lo;
        r.hi[slot] = hi;
    }
    return true;
}
bool same(uint64_t rva, const uint8_t* sig, size_t n) { return readable(g_base + rva, n) && memcmp(reinterpret_cast<const void*>(g_base + rva), sig, n) == 0; }
// 0.12.1: says which routine's first bytes differ and what is there, so a log from a layer that patches the image
// (Vodka 4.3, issue report) shows where the signature moved instead of only "failed".
bool sameLogged(const char* name, uint64_t rva, const uint8_t* sig, size_t n) {
    if (same(rva, sig, n)) return true;
    char want[64] = {}, got[64] = {};
    for (size_t i = 0; i < n && i < 16; ++i) snprintf(want + i * 3, 4, "%02X ", sig[i]);
    if (readable(g_base + rva, n))
        for (size_t i = 0; i < n && i < 16; ++i) snprintf(got + i * 3, 4, "%02X ", reinterpret_cast<const uint8_t*>(g_base + rva)[i]);
    else snprintf(got, sizeof got, "unreadable");
    util::log("metaped: %s at game+0x%llX: expected %s, found %s", name, (unsigned long long)rva, want, got);
    return false;
}

// 0.12.1: a layer may detour a routine's entry (Vodka 4.3 does for 0x027AB720: E9 rel32 and five NOPs over its first
// 10 bytes, ViceHook.log of the Vodka report). The game's own callers go through that detour too, and calling it from
// here does the same; the rest of the routine is still the build's, so it's checked from `prefix` on.
bool sameOrDetoured(const char* name, uint64_t rva, const uint8_t* sig, size_t n, size_t prefix) {
    if (same(rva, sig, n)) return true;
    if (prefix >= 5 && prefix < n && readable(g_base + rva, n)) {
        const uint8_t* p = reinterpret_cast<const uint8_t*>(g_base + rva);
        bool nops = true;
        for (size_t i = 5; i < prefix; ++i) nops = nops && p[i] == 0x90;
        if (p[0] == 0xE9 && nops && memcmp(p + prefix, sig + prefix, n - prefix) == 0) {
            util::log("metaped: %s at game+0x%llX is detoured by the layer (jmp + nops over its first %u bytes); the rest matches, accepted",
                      name, (unsigned long long)rva, (unsigned)prefix);
            return true;
        }
    }
    return sameLogged(name, rva, sig, n);
}

bool check() {
    if (g_faulted) { g_why = "switched off after a fault this session (ViceHook.log)"; return false; }
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t pe = 0, stamp = 0;
    if (!g_base || !readable(g_base, 0x400)) { g_why = "game image not found"; return false; }
    memcpy(&pe, reinterpret_cast<const void*>(g_base + 0x3C), 4);
    if (pe < 0x40 || pe > 0x1000 || !readable(g_base + pe, 0x60)) { g_why = "game image unreadable"; return false; }
    memcpy(&stamp, reinterpret_cast<const void*>(g_base + pe + 8), 4);
    if (stamp != KEROSENE_GAME_BUILD) { g_why = "needs game build 1.0.2.1"; return false; }
    const bool okResolve = sameLogged("resolve", kResolveRva, kResolveSig, sizeof kResolveSig);
    const bool okMeta = sameLogged("meta", kMetaRva, kMetaSig, sizeof kMetaSig);
    const bool okRemove = sameOrDetoured("remove", kRemoveRva, kRemoveSig, sizeof kRemoveSig, 10);
    if (!okResolve || !okMeta || !okRemove) {
        g_why = "the game's MetaPed routines aren't where 1.0.2.1 has them";
        util::log("metaped: signature check failed, switched off");
        return false;
    }
    g_state = 1;
    return true;
}

uint64_t guardedResolve(uint64_t a, uint64_t b) {
    alignas(16) uint64_t ref[2] = {a, b};
    __try {
        return reinterpret_cast<ResolveFn>(g_base + kResolveRva)(ref);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return 0;
    }
}
uint64_t guardedMeta(uint32_t ecs) {
    __try {
        return reinterpret_cast<MetaFn>(g_base + kMetaRva)(ecs);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return 0;
    }
}
// 1 filled, 0 the game said no (why in *step), -1 a fault.
// refs: count {item, style} pairs, all put in one look inventory (count 0: the ped's own record of its look).
int guardedFill(uint64_t ped, const uint32_t* refs, uint32_t count, uint32_t* pedHandle, uint32_t* look, int* step) {
    __try {
        *step = 0;  // the ped's pool handle
        const uint64_t pool = *reinterpret_cast<const uint64_t*>(g_base + kPedPoolRva);
        if (!pool) return 0;
        const uint64_t base = *reinterpret_cast<const uint64_t*>(pool);
        const uint32_t size = *reinterpret_cast<const uint32_t*>(pool + 8);
        const uint64_t flags = *reinterpret_cast<const uint64_t*>(pool + 0x28);
        if (!base || !size || !flags || ped < base) return 0;
        const uint32_t idx = uint32_t((ped - base) / size) & 0x1FFFF;
        const uint32_t handle = (*reinterpret_cast<const uint32_t*>(flags + uint64_t(idx) * 4) & 0xFFFE0000u) | idx;
        *step = 1;  // a look inventory
        uint32_t inv = 0xFFFFFFFFu;
        uint8_t created = 0;
        reinterpret_cast<NewInvFn>(g_base + kNewInvRva)(&inv, &created, 2);
        if ((inv & 0xFFFF) == 0xFFFF) return 0;
        *step = 2;  // tied to the ped
        if (!reinterpret_cast<AttachFn>(g_base + kAttachRva)(ped, inv)) return 0;
        *step = 3;  // filled
        if (!count) reinterpret_cast<FillFn>(g_base + kFillRva)(inv, ped, nullptr, 0, 0, 0);
        for (uint32_t i = 0; i < count; ++i) reinterpret_cast<FillFn>(g_base + kFillRva)(inv, ped, refs + 2 * i, 0, 0, 0);
        *pedHandle = handle;
        *look = inv;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}
// 0.15.5 (#551): a filled look inventory given back unbuilt, through the game's own routine for a build that failed.
bool guardedDrop(uint32_t inv) {
    __try {
        reinterpret_cast<void(__fastcall*)(const uint32_t*)>(g_base + kFailedRva)(&inv);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return false;
    }
}
// 1 started, 0 the game said no, -1 a fault.
int guardedBuildLook(uint32_t handle, uint32_t inv, int* step) {
    __try {
        *step = 4;  // built, then put on by the game's own completion
        BuiltCtx built{handle, inv, 0, {0, 0}, {0u, 0u}};
        const uint32_t failedCtx = inv;
        const Delegate onBuilt{&built, g_base + kBuiltRva, g_base + kCopy20Rva, g_base + kNopRva};
        const Delegate onFailed{&failedCtx, g_base + kFailedRva, g_base + kCopy4Rva, g_base + kNopRva};
        if (!reinterpret_cast<BuildFn>(g_base + kBuildRva)(inv, 1, &onBuilt, &onFailed)) return 0;
        *step = 5;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}
// 0.13.1: the look the ped wears now, built again as a whole (rebuild). The game hides the parts of the body that clothes
// cover when it builds a look, not when one piece is added to it or taken off; so after a change to a look the body was
// built for the old clothes. The steps are the game's own mirror (pull request #159, checked in game: the outfit it copies
// is the whole look the ped wears, another character's pieces included) and the game's outfit-collection steps
// a collection from _REQUEST_OUTFIT_COLLECTION, the ped copied
// into it (0x01905CE10F8F2159, everything it wears), tied to the ped and built by the same routines as `dress`; the game's
// own completion puts it on the ped and frees the collection. 1 started, 0 the game said no (step), -1 a fault.
int guardedRebuild(uint64_t ped, const Ped* pedRef, int* step) {
    __try {
        *step = 0;
        const uint64_t pool = *reinterpret_cast<const uint64_t*>(g_base + kPedPoolRva);
        if (!pool) return 0;
        const uint64_t base = *reinterpret_cast<const uint64_t*>(pool);
        const uint32_t size = *reinterpret_cast<const uint32_t*>(pool + 8);
        const uint64_t flags = *reinterpret_cast<const uint64_t*>(pool + 0x28);
        if (!base || !size || !flags || ped < base) return 0;
        const uint32_t idx = uint32_t((ped - base) / size) & 0x1FFFF;
        const uint32_t handle = (*reinterpret_cast<const uint32_t*>(flags + uint64_t(idx) * 4) & 0xFFFE0000u) | idx;
        *step = 1;  // a collection
        const uint32_t inv = uint32_t(vh::invoke<int>(0xF3C87E2F9F2FF6B1ull));
        if ((inv & 0xFFFF) == 0xFFFF || !inv) return 0;
        *step = 2;  // the ped copied into it
        if (!vh::invoke<BOOL>(0x01905CE10F8F2159ull, *pedRef, int(inv))) {
            vh::invoke<void>(0x8D7FC24751107432ull, int(inv));
            return 0;
        }
        *step = 3;  // tied to the ped
        if (!reinterpret_cast<AttachFn>(g_base + kAttachRva)(ped, inv)) {
            vh::invoke<void>(0x8D7FC24751107432ull, int(inv));
            return 0;
        }
        *step = 4;  // built, then put on by the game's own completion
        BuiltCtx built{handle, inv, 0, {0, 0}, {0u, 0u}};
        const uint32_t failedCtx = inv;
        const Delegate onBuilt{&built, g_base + kBuiltRva, g_base + kCopy20Rva, g_base + kNopRva};
        const Delegate onFailed{&failedCtx, g_base + kFailedRva, g_base + kCopy4Rva, g_base + kNopRva};
        if (!reinterpret_cast<BuildFn>(g_base + kBuildRva)(inv, 1, &onBuilt, &onFailed)) return 0;
        *step = 5;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}
int guardedOutfit(uint32_t handle, uint32_t* out, uint32_t max) {
    __try {
        const uint64_t rec = reinterpret_cast<uint64_t(__fastcall*)(uint32_t)>(g_base + kOutfitRva)(handle);
        if (!rec) return 0;
        const uint32_t n = *reinterpret_cast<const uint32_t*>(rec + 4);
        const uint32_t* list = *reinterpret_cast<const uint32_t* const*>(rec + 8);
        if (!list || n > max) return 0;
        for (uint32_t i = 0; i < n; ++i) out[i] = list[2 * i];
        return int(n);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
bool guardedRemove(uint64_t ped, const Slice* s) {
    __try {
        reinterpret_cast<RemoveFn>(g_base + kRemoveRva)(ped, s, nullptr, kFlags);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return false;
    }
}
Regions g_known{};  // the regions the reads below found readable, until one fails
int forget() {
    g_known.n = 0;
    return -1;
}
// The component categories, into out (at most kMaxComponents), and each component's definition into defs when given
// (a different piece in the same category has a different definition). -1 on a fault.
int guardedList(uint64_t meta, uint32_t* out, uint64_t* defs) {
    Regions& seen = g_known;
    __try {
        if (!readableIn(seen, meta + kCountOff, 8)) return forget();
        const uint32_t count = *reinterpret_cast<const uint32_t*>(meta + kCountOff);
        if (count > kMaxComponents) return forget();
        for (uint32_t i = 0; i < count; ++i) {
            const uint64_t blockAt = meta + kBlocksOff + uint64_t(i / 3) * 8;
            if (!readableIn(seen, blockAt, 8)) return forget();
            const uint64_t block = *reinterpret_cast<const uint64_t*>(blockAt);
            const uint64_t entry = block + uint64_t(i % 3) * kEntrySize;
            if (!readableIn(seen, entry, 8)) return forget();
            const uint64_t def = *reinterpret_cast<const uint64_t*>(entry);
            if (!readableIn(seen, def + kCatOff, 4)) return forget();
            out[i] = *reinterpret_cast<const uint32_t*>(def + kCatOff);
            if (defs) defs[i] = def;
        }
        return int(count);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return forget();
    }
}

// Every component: category, item, definition, and the piece's key when its record holds a valid one. -1 on a fault.
int guardedWorn(uint64_t meta, Worn* out, uint32_t max) {
    Regions& seen = g_known;
    __try {
        if (!readableIn(seen, meta + kCountOff, 8)) return forget();
        const uint32_t count = *reinterpret_cast<const uint32_t*>(meta + kCountOff);
        if (count > kMaxComponents || count > max) return forget();
        for (uint32_t i = 0; i < count; ++i) {
            const uint64_t blockAt = meta + kBlocksOff + uint64_t(i / 3) * 8;
            if (!readableIn(seen, blockAt, 8)) return forget();
            const uint64_t entry = *reinterpret_cast<const uint64_t*>(blockAt) + uint64_t(i % 3) * kEntrySize;
            if (!readableIn(seen, entry, 16)) return forget();
            const uint64_t def = *reinterpret_cast<const uint64_t*>(entry);
            if (!readableIn(seen, def + kItemOff, 8)) return forget();
            Worn& w = out[i];
            w = Worn{};
            w.def = def;
            w.item = *reinterpret_cast<const uint32_t*>(def + kItemOff);
            w.cat = *reinterpret_cast<const uint32_t*>(def + kCatOff);
            const uint64_t rec = *reinterpret_cast<const uint64_t*>(entry + kRecordOff);
            if (!w.item || !readableIn(seen, rec, 8)) continue;
            // {item, style} starts every record, one with no key too: the game's own copy of a look (0x01AD8E10) reads them there
            if (*reinterpret_cast<const uint32_t*>(rec) == w.item) w.style = *reinterpret_cast<const uint32_t*>(rec + 4);
            if (!readableIn(seen, rec, kRecordScan + 12)) continue;
            for (uint32_t o = 0; o <= kRecordScan; o += 4) {  // the key, checked: its item, and the 0xFF that ends every key
                const uint8_t* k = reinterpret_cast<const uint8_t*>(rec + o);
                uint32_t item = 0;
                memcpy(&item, k, 4);
                if (item != w.item || k[11] != 0xFF) continue;
                memcpy(&w.key.lo, k, 8);
                memcpy(&w.key.hi, k + 8, 4);
                w.key.gender = k[8] >> 4;
                w.keyAt = int(o);
                w.style = uint32_t(w.key.lo >> 32);
                break;
            }
        }
        return int(count);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return forget();
    }
}
// The lab's raw dump (0.12.1): every component's entry, record and definition bytes. -1 on a fault.
int guardedRaw(uint64_t meta, RawPiece* out, uint32_t max) {
    Regions& seen = g_known;
    __try {
        if (!readableIn(seen, meta + kCountOff, 8)) return forget();
        const uint32_t count = *reinterpret_cast<const uint32_t*>(meta + kCountOff);
        if (count > kMaxComponents || count > max) return forget();
        for (uint32_t i = 0; i < count; ++i) {
            const uint64_t blockAt = meta + kBlocksOff + uint64_t(i / 3) * 8;
            if (!readableIn(seen, blockAt, 8)) return forget();
            const uint64_t entry = *reinterpret_cast<const uint64_t*>(blockAt) + uint64_t(i % 3) * kEntrySize;
            if (!readableIn(seen, entry, kEntrySize)) return forget();
            RawPiece& r = out[i];
            r = RawPiece{};
            memcpy(r.entry, reinterpret_cast<const void*>(entry), sizeof r.entry);
            r.def = *reinterpret_cast<const uint64_t*>(entry);
            r.rec = *reinterpret_cast<const uint64_t*>(entry + kRecordOff);
            if (readableIn(seen, r.def, sizeof r.definition)) {
                memcpy(r.definition, reinterpret_cast<const void*>(r.def), sizeof r.definition);
                r.item = *reinterpret_cast<const uint32_t*>(r.def + kItemOff);
                r.cat = *reinterpret_cast<const uint32_t*>(r.def + kCatOff);
                r.haveDef = true;
            }
            if (readableIn(seen, r.rec, sizeof r.record)) {
                memcpy(r.record, reinterpret_cast<const void*>(r.rec), sizeof r.record);
                r.haveRecord = true;
            }
        }
        return int(count);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return forget();
    }
}
bool guardedRemoveItem(uint32_t ecs, uint32_t item) {
    __try {
        reinterpret_cast<RemoveItemFn>(g_base + kRemoveItemRva)(ecs, item, 0);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return false;
    }
}

// The key builder alone (no ped): 1 ran, -1 a fault. An item with no version for that gender comes back zeroed.
int guardedBuild(uint32_t item, uint32_t gender, uint8_t* key) {
    __try {
        reinterpret_cast<KeyFn>(g_base + kKeyRva)(key, item, gender, 0);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}
// The gender value the game builds this ped's item keys with (as 0x02F800E0 works it out): 1 read, 0 no field, -1 fault.
int guardedGender(uint64_t ped, uint32_t* gender) {
    __try {
        if (!readable(ped + kModelInfoOff, 8)) return 0;
        const uint64_t mi = *reinterpret_cast<const uint64_t*>(ped + kModelInfoOff);
        if (!readable(mi + kGenderOff, 4)) return 0;
        const uint32_t h = *reinterpret_cast<const uint32_t*>(mi + kGenderOff);
        *gender = h != 0 && h != kGenderOther ? 1u : 0u;
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}
// The game's item key for this ped's body: 1 built, 0 the model has no gender field, -1 a fault.
int guardedKey(uint64_t ped, uint32_t item, uint32_t pack, uint8_t* key, uint32_t* gender) {
    __try {
        if (!readable(ped + kModelInfoOff, 8)) return 0;
        const uint64_t mi = *reinterpret_cast<const uint64_t*>(ped + kModelInfoOff);
        if (!readable(mi + kGenderOff, 4)) return 0;
        const uint32_t h = *reinterpret_cast<const uint32_t*>(mi + kGenderOff);
        *gender = h != 0 && h != kGenderOther ? 1u : 0u;
        reinterpret_cast<KeyFn>(g_base + kKeyRva)(key, item, *gender, pack);
        key[10] = 0x0F;  // every LOD (0x02F800E0 does the same)
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}
int guardedResident(const uint8_t* key) {
    __try {
        return reinterpret_cast<ResidentFn>(g_base + kResidentRva)(key) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}
// 1 the game took the request, 0 it didn't (its invalid key came back), -1 a fault.
int guardedRequest(const uint8_t* key) {
    alignas(16) uint8_t out[16] = {};
    alignas(16) float pos[4] = {};  // the game reads it with an aligned load (nvianin: vmovaps at 0x00B46DFC)
    alignas(16) Delegate none[2] = {};
    __try {
        reinterpret_cast<RequestFn>(g_base + kRequestRva)(out, key, 0, pos, &none[0], &none[1]);
        return memcmp(out, key, 12) == 0 ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return -1;
    }
}

// 0.15.5 (#551): one request for this key taken back. False: a fault.
bool guardedRelease(const uint8_t* key) {
    __try {
        reinterpret_cast<ReleaseFn>(g_base + kReleaseRva)(key);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// How many more pieces and looks the game can hold, -1 when that can't be read.
int guardedRoom() {
    __try {
        const uint64_t store = *reinterpret_cast<const uint64_t*>(g_base + kStoreRva);
        if (!readable(store, 0x18)) return -1;
        const int fit = *reinterpret_cast<const int*>(store + 0x0C), used = *reinterpret_cast<const int*>(store + 0x10);
        return fit > 0 && fit < 0x20000 && used >= 0 && used <= fit ? fit - used : -1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}

// The ped's object and its MetaPed object, looked up again every time (a ped can be rebuilt or deleted).
bool objects(const Ped& p, uint64_t* ped, uint64_t* meta, std::string* why) {
    *ped = *meta = 0;
    if (!check()) { if (why) *why = g_why; return false; }
    if (!game::exists(p)) { if (why) *why = "no ped"; return false; }
    *ped = guardedResolve(p.a, p.b);
    uint32_t ecs = 0;
    if (*ped && readable(*ped + kEcsOff, 4)) memcpy(&ecs, reinterpret_cast<const void*>(*ped + kEcsOff), 4);
    if (ecs) *meta = guardedMeta(ecs);
    if (!*ped || !*meta) { if (why) *why = g_faulted ? "fault reading the ped (switched off)" : "this ped has no MetaPed look"; return false; }
    return true;
}
}  // namespace

bool supported(std::string* why) {
    const bool ok = check();
    if (!ok && why) *why = g_why;
    return ok;
}

// The ped's object (CPed*) from its reference, through the same checked, guarded resolver (Body Shape uses it).
uint64_t pedObject(const Ped& p) {
    if (!check() || !game::exists(p)) return 0;
    return guardedResolve(p.a, p.b);
}

bool read(const Ped& p, std::vector<uint32_t>* out, std::string* why) {
    out->clear();
    uint64_t ped = 0, meta = 0;
    if (!objects(p, &ped, &meta, why)) return false;
    uint32_t buf[kMaxComponents];
    const int n = guardedList(meta, buf, nullptr);
    if (n < 0) { if (why) *why = "its component list is unreadable"; return false; }
    out->assign(buf, buf + n);
    return true;
}

// An instruction that reads the ped pool: its address, the slot mask and the flags at +0x28, as guardedDress uses them.
constexpr uint64_t kPedPoolUseRva = 0x00077C55;
const uint8_t kPedPoolUseSig[] = {0x4C, 0x8B, 0x05, 0xBC, 0xEC, 0xB3, 0x0A, 0x44, 0x89, 0xCA,
                                  0x81, 0xE2, 0xFF, 0xFF, 0x01, 0x00, 0x4D, 0x8B, 0x50, 0x28};

// Each of them, so the log names every one that differs.
struct Routine { const char* name; uint64_t rva; const uint8_t* sig; size_t n; };
bool allSame(std::initializer_list<Routine> list) {
    bool ok = true;
    for (const Routine& r : list) ok = sameLogged(r.name, r.rva, r.sig, r.n) && ok;
    return ok;
}

bool canDress(std::string* why) {
    if (!check()) { if (why) *why = g_why; return false; }
    static int ok = 0;  // the routines' first bytes, checked once
    if (!ok)
        ok = allSame({{"new inventory", kNewInvRva, kNewInvSig, sizeof kNewInvSig}, {"attach", kAttachRva, kAttachSig, sizeof kAttachSig},
                      {"fill", kFillRva, kFillSig, sizeof kFillSig}, {"build", kBuildRva, kBuildSig, sizeof kBuildSig},
                      {"built", kBuiltRva, kBuiltSig, sizeof kBuiltSig}, {"copy 20", kCopy20Rva, kCopy20Sig, sizeof kCopy20Sig},
                      {"failed", kFailedRva, kFailedSig, sizeof kFailedSig}, {"copy 4", kCopy4Rva, kCopy4Sig, sizeof kCopy4Sig},
                      {"nop", kNopRva, kNopSig, sizeof kNopSig}, {"ped pool use", kPedPoolUseRva, kPedPoolUseSig, sizeof kPedPoolUseSig}}) &&
                     readable(g_base + kPedPoolRva, 8)
                 ? 1 : -1;
    if (ok < 0) {
        if (why) *why = "the game's dressing routines aren't where 1.0.2.1 has them";
        return false;
    }
    return true;
}

bool dress(const Ped& p, const std::vector<uint32_t>& items, std::string* why, std::vector<uint32_t>* left, const std::vector<uint32_t>& spare, const Styles& styles) {
    if (left) left->clear();
    if (!canDress(why) || handsOff(p, why)) return false;
    note(p);
    uint64_t ped = 0, meta = 0;
    if (!objects(p, &ped, &meta, why)) return false;
    int step = 0;
    uint32_t handle = 0, inv = 0;
    bool filled = false;
    size_t pieces = 0;
    // 0.15.5 (#551): never more than the game can hold. What another item in the list takes the place of is out of it by now.
    int r = fillToFit(p, items, spare, left, &pieces, [&](const std::vector<uint32_t>& list, std::vector<uint32_t>* held) {
        if (filled && !guardedDrop(inv)) return -1;
        std::vector<uint32_t> refs;  // {item, style; 0: the item's own}
        int styled = 0;
        for (uint32_t it : list) {
            const auto s = styles.find(it);
            refs.insert(refs.end(), {it, s == styles.end() ? 0u : s->second});
            styled += refs.back() != 0;
        }
        for (int go = 0;; ++go) {
            const int ok = guardedFill(ped, refs.data(), uint32_t(list.size()), &handle, &inv, &step);
            filled = ok == 1;
            if (!filled) return ok;
            if (list.empty() || !outfitItems(int(inv), held)) { *held = list; return ok; }
            // 0.15.5 (#546): the game leaves a piece out that it knows no such style of. Its usual way, then
            int out = 0;
            for (size_t i = 0; styled && !go && i < refs.size(); i += 2)
                if (refs[i + 1] && std::find(held->begin(), held->end(), refs[i]) == held->end()) refs[i + 1] = 0, ++out;
            if (!out) return ok;
            util::log("metaped: dress: %d piece%s of the list not taken the way asked for: asked for the usual way", out, out == 1 ? "" : "s");
            filled = false;
            if (!guardedDrop(inv)) return -1;
        }
    });
    if (r == 1) r = guardedBuildLook(handle, inv, &step);
    static const char* const kStep[] = {"no ped slot", "no look inventory", "the look inventory wasn't tied to the ped",
                                        "fill", "the game didn't start the build", "started"};
    if (r < 0) {
        if (why) *why = std::string("the game's dressing faulted at ") + kStep[step] + " (switched off for this session)";
        util::log("metaped: dress faulted at step %d; switched off", step);
        return false;
    }
    if (r == 0) {
        if (why) *why = kStep[step];
        return false;
    }
    lookComing(p, pieces, {});
    return true;
}

// The items an outfit handle holds (0x0E21C2761D0FB0EB gives one for a lead's kept outfit). Script thread.
bool outfitItems(int handle, std::vector<uint32_t>* out) {
    out->clear();
    if (!check() || (uint32_t(handle) & 0xFFFF) == 0xFFFF || !same(kOutfitRva, kOutfitSig, sizeof kOutfitSig)) return false;
    uint32_t items[128];
    const int n = guardedOutfit(uint32_t(handle), items, 128);
    if (n > 0) out->assign(items, items + n);
    return n > 0;
}

// 0.13.1: p's look built again as a whole from what it wears now (see guardedRebuild); asynchronous.
bool rebuild(const Ped& p, std::string* why) {
    if (!canDress(why) || handsOff(p, why)) return false;
    uint64_t ped = 0, meta = 0;
    if (!objects(p, &ped, &meta, why)) return false;
    int step = 0;
    const int r = guardedRebuild(ped, &p, &step);
    static const char* const kStep[] = {"no ped slot", "no collection", "the game wouldn't copy the ped", "the collection wasn't tied to the ped",
                                        "the game didn't start the build", "started"};
    if (r < 0) {
        if (why) *why = std::string("the game's rebuild faulted at ") + kStep[step] + " (switched off for this session)";
        util::log("metaped: rebuild faulted at step %d; switched off", step);
        return false;
    }
    if (r == 0) {
        if (why) *why = kStep[step];
        util::log("metaped: rebuild: %s", kStep[step]);
        return false;
    }
    std::vector<Component> on;
    if (look(p, &on, nullptr)) lookComing(p, on.size(), {});  // 0.15.5 (#551): as many as now
    return true;
}

bool look(const Ped& p, std::vector<Component>* out, std::string* why) {
    out->clear();
    uint64_t ped = 0, meta = 0;
    if (!objects(p, &ped, &meta, why)) return false;
    std::vector<uint32_t> cats(kMaxComponents);  // on the heap: the fibers' stacks are small
    std::vector<uint64_t> defs(kMaxComponents);
    const int n = guardedList(meta, cats.data(), defs.data());
    if (n < 0) { if (why) *why = "its component list is unreadable"; return false; }
    for (int i = 0; i < n; ++i) out->push_back({cats[i], defs[i]});
    return true;
}

bool remove(const Ped& p, const std::vector<uint32_t>& categories, std::string* why) {
    if (categories.empty()) return true;
    if (handsOff(p, why)) return false;
    note(p);
    uint64_t ped = 0, meta = 0;
    if (!objects(p, &ped, &meta, why)) return false;
    const Slice s{categories.data(), uint32_t(categories.size()), 0};
    if (!guardedRemove(ped, &s)) {
        if (why) *why = "the game's removal faulted (switched off for this session)";
        util::log("metaped: removal faulted on %u categories; switched off", s.count);
        return false;
    }
    return true;
}

bool canWear(std::string* why) {
    if (!check()) { if (why) *why = g_why; return false; }
    static int ok = 0;
    if (!ok)
        ok = allSame({{"item key", kKeyRva, kKeySig, sizeof kKeySig}, {"resident", kResidentRva, kResidentSig, sizeof kResidentSig},
                      {"request", kRequestRva, kRequestSig, sizeof kRequestSig}, {"remove item", kRemoveItemRva, kRemoveItemSig, sizeof kRemoveItemSig}}) &&
                     game::nativeOk(kWearNative) && game::nativeOk(kTakeOffNative)
                 ? 1 : -1;
    if (ok < 0) {
        if (why) *why = "the game's clothing loader isn't where 1.0.2.1 has it";
        return false;
    }
    return true;
}

bool pieceKey(const Ped& p, uint32_t item, PieceKey* out, std::string* why, uint32_t pack) {
    *out = PieceKey{};
    if (!canWear(why)) return false;
    uint64_t ped = 0, meta = 0;
    if (!objects(p, &ped, &meta, why)) return false;
    alignas(16) uint8_t key[16] = {};
    uint32_t gender = 0;
    const int r = guardedKey(ped, item, pack, key, &gender);
    if (r < 0) { if (why) *why = "the game's item key faulted (switched off for this session)"; util::log("metaped: item key faulted; switched off"); return false; }
    uint32_t got = 0;
    memcpy(&got, key, 4);
    if (r == 0 || got != item) { if (why) *why = "the game has no such piece for this body"; return false; }
    memcpy(&out->lo, key, 8);
    memcpy(&out->hi, key + 8, 4);
    out->gender = int(gender);
    return true;
}

int pieceLoaded(const PieceKey& k) {
    if (!canWear(nullptr) || !k.lo) return -1;
    alignas(16) uint8_t key[16] = {};
    memcpy(key, &k.lo, 8);
    memcpy(key + 8, &k.hi, 4);
    return guardedResident(key);
}

bool releasePiece(const PieceKey& k) {
    static int ok = 0;  // -1: not where 1.0.2.1 has it, or it faulted: nothing is taken back any more this session
    if (ok < 0 || !canWear(nullptr)) return false;
    if (!ok) ok = sameLogged("release", kReleaseRva, kReleaseSig, sizeof kReleaseSig) ? 1 : -1;
    if (ok < 0) return false;
    alignas(16) uint8_t key[16] = {};
    memcpy(key, &k.lo, 8);
    memcpy(key + 8, &k.hi, 4);
    if (guardedRelease(key)) return true;
    util::log("metaped: taking a request back faulted; switched off");
    ok = -1;
    return false;
}
int room() { return canWear(nullptr) ? guardedRoom() : -1; }

bool requestPiece(const PieceKey& k, std::string* why) {
    if (!canWear(why)) return false;
    if (!roomFor(k, why)) return false;
    alignas(16) uint8_t key[16] = {};
    memcpy(key, &k.lo, 8);
    memcpy(key + 8, &k.hi, 4);
    const int r = guardedRequest(key);
    if (r < 0) { if (why) *why = "the game's loader faulted (switched off for this session)"; util::log("metaped: request faulted; switched off"); return false; }
    if (!r && why) *why = "the game wouldn't load it";
    if (r == 1) noteAsked(k);
    return r == 1;
}

bool worn(const Ped& p, std::vector<Worn>* out, std::string* why) {
    out->clear();
    uint64_t ped = 0, meta = 0;
    if (!objects(p, &ped, &meta, why)) return false;
    std::vector<Worn> buf(kMaxComponents);  // on the heap: the fibers' stacks are small
    const int n = guardedWorn(meta, buf.data(), kMaxComponents);
    if (n < 0) { if (why) *why = "its component list is unreadable"; return false; }
    out->assign(buf.begin(), buf.begin() + n);
    undo::ownClothes(p, out);  // 0.15.0: a lead's own look, whatever an addon has put on them: Kerosene keeps what it reads here
    return true;
}

bool rawPieces(const Ped& p, std::vector<RawPiece>* out, std::string* why) {
    out->clear();
    uint64_t ped = 0, meta = 0;
    if (!objects(p, &ped, &meta, why)) return false;
    std::vector<RawPiece> buf(kMaxComponents);  // on the heap: the fibers' stacks are small
    const int n = guardedRaw(meta, buf.data(), kMaxComponents);
    if (n < 0) { if (why) *why = "its component list is unreadable"; return false; }
    out->assign(buf.begin(), buf.begin() + n);
    return true;
}

int itemFits(uint32_t item, int gender) {
    if (!canWear(nullptr) || gender < 0 || gender > 1) return -1;
    alignas(16) uint8_t key[16] = {};
    const int r = guardedBuild(item, uint32_t(gender), key);
    if (r < 0) return -1;
    uint32_t got = 0;
    memcpy(&got, key, 4);
    return got == item ? 1 : 0;
}

int bodyGender(const Ped& p) {
    if (!canWear(nullptr)) return -1;
    uint64_t ped = 0, meta = 0;
    if (!objects(p, &ped, &meta, nullptr)) return -1;
    uint32_t gender = 0;
    return guardedGender(ped, &gender) == 1 ? int(gender) : -1;
}

bool removeItem(const Ped& p, uint32_t item, std::string* why) {
    if (!canWear(why) || handsOff(p, why)) return false;
    note(p);
    uint64_t ped = 0, meta = 0;
    if (!objects(p, &ped, &meta, why)) return false;
    uint32_t ecs = 0;
    memcpy(&ecs, reinterpret_cast<const void*>(ped + kEcsOff), 4);
    if (!guardedRemoveItem(ecs, item)) {
        if (why) *why = "the game's piece removal faulted (switched off for this session)";
        util::log("metaped: remove item %08X faulted; switched off", item);
        return false;
    }
    return true;
}

#else  // the simulator, and builds that aren't MSVC: the game's code isn't there
// The simulator can stand in for a ped's look (tests only: nothing sets simLook outside tests/sim/sim.cpp).
bool simOn = false;
std::vector<uint32_t> simLook;
int simRemoves = 0;
bool supported(std::string* why) { if (simOn) return true; if (why) *why = "needs game build 1.0.2.1"; return false; }
uint64_t pedObject(const Ped&) { return 0; }
std::vector<uint64_t> simDefs;  // per simLook entry; 0 = the category hash stands in for the definition
// 0.15.5: pieces whose removal makes the game build the whole look again from what is on but that call's pieces (a hoodie, in game).
// It lands 0.3 s later over whatever happened meanwhile; any other piece is only marked, and gone at the next frame. Empty: at once.
std::set<uint32_t> simRefit;
struct SimBuild { double at; std::vector<uint32_t> look; std::vector<uint64_t> defs; };
std::vector<SimBuild> simBuilds;
std::set<uint32_t> simMarked;
double simMarkedAt = 0;
static void simDrop(std::vector<uint32_t>* look, std::vector<uint64_t>* defs, const std::set<uint32_t>& items) {
    for (size_t i = defs->size(); i-- > 0;)
        if (items.count(uint32_t((*defs)[i]))) { defs->erase(defs->begin() + i); if (i < look->size()) look->erase(look->begin() + i); }
}
static void simLand() {
    const double now = util::now();
    if (!simMarked.empty() && now > simMarkedAt) simDrop(&simLook, &simDefs, simMarked), simMarked.clear();
    for (size_t i = 0; i < simBuilds.size();)
        if (now >= simBuilds[i].at) simLook = simBuilds[i].look, simDefs = simBuilds[i].defs, simBuilds.erase(simBuilds.begin() + i);
        else ++i;
}
static void simTakeOff(const std::set<uint32_t>& items) {
    if (std::none_of(items.begin(), items.end(), [](uint32_t i) { return simRefit.count(i) != 0; })) {
        simMarked.insert(items.begin(), items.end());
        simMarkedAt = util::now();
        return;
    }
    SimBuild b{util::now() + 0.3, simLook, simDefs};
    simDrop(&b.look, &b.defs, items);
    simBuilds.push_back(b);
}
bool read(const Ped&, std::vector<uint32_t>* out, std::string* why) {
    out->clear();
    if (!simOn) { if (why) *why = "needs game build 1.0.2.1"; return false; }
    simLand();
    *out = simLook;
    return true;
}
std::function<void(const std::vector<uint32_t>&)> simDress;  // what the game's dressing does in the simulator (tests set it)
bool canDress(std::string* why) { return supported(why); }
std::function<void(std::vector<uint32_t>*)> simFill;  // what the game takes out of the list by itself, or adds from what's on the ped (a test sets it)
extern std::map<uint32_t, uint32_t> simPack; extern bool simStyles; extern std::set<uint32_t> simNoStyle;
bool dress(const Ped& p, const std::vector<uint32_t>& items, std::string* why, std::vector<uint32_t>* left, const std::vector<uint32_t>& spare, const Styles& styles) {
    if (left) left->clear();
    if (!supported(why) || handsOff(p, why)) return false;
    size_t pieces = 0;
    std::vector<uint32_t> build;
    fillToFit(p, items, spare, left, &pieces, [&](const std::vector<uint32_t>& list, std::vector<uint32_t>* held) {
        build = *held = list;
        if (simFill) simFill(held);
        return 1;
    });
    lookComing(p, pieces, {});
    if (simDress) simDress(build);
    for (const auto& [item, style] : styles)
        if (simStyles && !simNoStyle.count(style) && std::find(build.begin(), build.end(), item) != build.end()) simPack[item] = style;
    return true;
}
int simRebuilds = 0;
std::vector<uint32_t> simOutfit;  // the items of the outfit a lead keeps (a test sets it)
bool outfitItems(int, std::vector<uint32_t>* out) { *out = simOutfit; return !out->empty(); }
std::function<bool(const Ped&)> simRebuild;  // what the game's rebuild does in the simulator (a test can refuse or change the look)
bool rebuild(const Ped& p, std::string* why) {
    if (!supported(why) || handsOff(p, why)) return false;
    ++simRebuilds;
    if (simRebuild && !simRebuild(p)) { if (why) *why = "the game didn't start the build"; return false; }
    lookComing(p, simLook.size(), {});
    return true;
}
// A ped other than the one simLook stands for (a hidden ped Kerosene makes to read a look): its look, when a test gives one.
std::function<bool(const Ped&, std::vector<Component>*)> simLookOf;
bool look(const Ped& p, std::vector<Component>* out, std::string* why) {
    std::vector<uint32_t> cats;
    out->clear();
    if (simOn && simLookOf && simLookOf(p, out)) return true;
    if (!read(p, &cats, why)) return false;
    for (size_t i = 0; i < cats.size(); ++i) out->push_back({cats[i], i < simDefs.size() && simDefs[i] ? simDefs[i] : cats[i]});
    return true;
}
bool remove(const Ped& p, const std::vector<uint32_t>& cats, std::string* why) {
    if (!simOn) { if (why) *why = "needs game build 1.0.2.1"; return false; }
    if (handsOff(p, why)) return false;
    ++simRemoves;
    if (!simRefit.empty()) {
        std::set<uint32_t> items;
        for (size_t i = 0; i < simLook.size() && i < simDefs.size(); ++i)
            if (std::find(cats.begin(), cats.end(), simLook[i]) != cats.end()) items.insert(uint32_t(simDefs[i]));
        if (!items.empty()) simTakeOff(items);
        return true;
    }
    for (uint32_t c : cats)
        for (size_t i = simLook.size(); i-- > 0;)
            if (simLook[i] == c) {
                simLook.erase(simLook.begin() + i);
                if (i < simDefs.size()) simDefs.erase(simDefs.begin() + i);
            }
    return true;
}
// One piece onto any ped, in the simulator: a key is the item; a piece loads simLoadRequests requests after the first.
int simLoadRequests = 2;
std::map<uint32_t, int> simRequests;
std::set<uint32_t> simNoKey;  // items the game has no key for on this body
std::set<uint32_t> simKeyless;  // items whose record holds no key (a story model's own pieces)
std::map<uint32_t, uint32_t> simPack;  // how each item is worn (the pack it went on in), as the game's record of it says
bool simStyles = true;                 // the game's build wears pieces the way it's asked to (false: always their usual way)
std::set<uint32_t> simNoStyle;         // styles the build doesn't know
std::set<uint32_t> simNoLoad;   // items the game takes requests for but never loads (0.12.0: NPC kit keys in game)
bool worn(const Ped& p, std::vector<Worn>* out, std::string* why) {
    out->clear();
    std::vector<Component> v;
    if (!look(p, &v, why)) return false;
    for (const Component& c : v) {
        Worn w;
        w.cat = c.cat;
        w.def = c.def;
        w.item = c.def != c.cat ? uint32_t(c.def) : 0;  // simDefs holds the item; 0 stands for a body part
        const uint64_t pack = simPack.count(w.item) ? simPack[w.item] : kUsualStyle;
        if (w.item) w.style = uint32_t(pack);  // in the record with or without a key
        if (w.item && !simKeyless.count(w.item)) { w.key.lo = w.item | (pack << 32); w.key.hi = 0xFF0F0011u; w.key.gender = 1; w.keyAt = 0; }
        out->push_back(w);
    }
    undo::ownClothes(p, out);  // 0.15.0
    return true;
}
bool rawPieces(const Ped&, std::vector<RawPiece>* out, std::string* why) { out->clear(); if (why) *why = "needs game build 1.0.2.1"; return false; }
int simGender = 1;
int bodyGender(const Ped&) { return simOn ? simGender : -1; }
std::set<uint32_t> simUnregistered;  // items no registered kit defines (0.12.0): no key, never loaded, until the test registers them
int itemFits(uint32_t item, int gender) { return !simOn || gender < 0 ? -1 : simNoKey.count(item) || simUnregistered.count(item) ? 0 : 1; }
bool removeItem(const Ped& p, uint32_t item, std::string* why) {
    if (!supported(why) || handsOff(p, why)) return false;
    if (!simRefit.empty()) { simTakeOff({item}); return true; }
    for (size_t i = simDefs.size(); i-- > 0;)
        if (simDefs[i] == item) { simDefs.erase(simDefs.begin() + i); if (i < simLook.size()) simLook.erase(simLook.begin() + i); }
    return true;
}
bool canWear(std::string* why) { return supported(why); }
std::set<uint32_t> simDefaultPackOnly;  // pieces outside the catalog: the key builder has none for them in the default pack
bool pieceKey(const Ped&, uint32_t item, PieceKey* out, std::string* why, uint32_t pack) {
    *out = PieceKey{};
    if (!supported(why)) return false;
    if (!item || simNoKey.count(item) || (pack && pack != 0x44E21C90u && simNoKey.count(pack)) ||
        ((!pack || pack == 0x44E21C90u) && simDefaultPackOnly.count(item))) { if (why) *why = "the game has no such piece for this body"; return false; }
    out->lo = item | (uint64_t(pack) << 32);
    out->hi = 0xFF0F0001u;
    out->gender = 1;
    return true;
}
// 0.14.1 (#317): keys asked for while no registered kit defined their item. In game the entry fails for good (state 7)
// and each later request keeps it failed, so the piece never loads, even once its kit is registered. Tests clear it.
std::set<uint32_t> simSpoiled;
int pieceLoaded(const PieceKey& k) {
    if (simNoLoad.count(uint32_t(k.lo))) return 0;
    if (simUnregistered.count(uint32_t(k.lo))) return 0;  // as in game: the request is taken, the entry fails (state 7)
    if (simSpoiled.count(uint32_t(k.lo))) return 0;
    auto it = simRequests.find(uint32_t(k.lo));
    return it != simRequests.end() && it->second >= simLoadRequests ? 1 : 0;
}
std::map<uint32_t, int> simHeld;  // 0.15.5: the requests the game still holds, per piece or look
int simRoom = -1;                 // how many more the game can hold (-1: not read)
int room() { return simRoom; }
bool releasePiece(const PieceKey& k) { --simHeld[uint32_t(k.lo)]; return true; }
bool requestPiece(const PieceKey& k, std::string* why) {
    if (!supported(why)) return false;
    if (!roomFor(k, why)) return false;
    ++simRequests[uint32_t(k.lo)];
    ++simHeld[uint32_t(k.lo)];
    noteAsked(k);
    if (simUnregistered.count(uint32_t(k.lo))) simSpoiled.insert(uint32_t(k.lo));
    return true;
}
#endif

// 0.15.5 (#551): what was asked for is counted and taken back (piece_asks.h).
namespace {
asks::Ledger g_asks;
double g_noRoomAt = -1;
int g_takenBack = 0;  // requests, this session
struct LookOn { Ped ped; asks::Key key; };
std::vector<LookOn> g_looksOn;  // the look each ped was last dressed in by Kerosene
asks::Key keyOf(const PieceKey& k) { return {k.lo, k.hi}; }
}  // namespace
double noRoomAt() { return g_noRoomAt; }
void noteAsked(const PieceKey& k) { g_asks.asked(keyOf(k), util::now()); }
// What's in, or asked for already, takes no more room. Anything new isn't asked for once the game is nearly full.
bool roomFor(const PieceKey& k, std::string* why) {
    const int free = room();
    if (free < 0 || free >= asks::kRoomLeft || g_asks.holds(keyOf(k)) || pieceLoaded(k) == 1) return true;
    const double now = util::now();
    static double said = -60;
    if (now - said > 10 || now < said) said = now, util::log("metaped: the game has room for only %d more pieces and looks: nothing new is asked for", free);
    g_noRoomAt = now;
    if (why) *why = kNoRoom;
    return false;
}
void lookPut(const Ped& p, const PieceKey& k) {
    for (LookOn& l : g_looksOn)
        if (l.ped == p) return void(l.key = keyOf(k));
    g_looksOn.push_back({p, keyOf(k)});
}
void askedTick(double now) {
    static double next = 0;
    if (!g_asks.size() || (now < next && next - now < 1.0)) return;
    next = now + 0.5;
    const int gone = g_asks.tick(
        now, [](const asks::Key& k) { PieceKey x; x.lo = k.lo, x.hi = k.hi; return releasePiece(x) && ++g_takenBack; }, [] { return room(); },
        [](const asks::Key& k) {
            g_looksOn.erase(std::remove_if(g_looksOn.begin(), g_looksOn.end(), [](const LookOn& l) { return !game::exists(l.ped); }), g_looksOn.end());
            return std::any_of(g_looksOn.begin(), g_looksOn.end(), [&k](const LookOn& l) { return l.key == k; });
        });
    static double said = 0;
    static int saidOf = 0;
    if (g_takenBack != saidOf && (now - said >= 30 || now < said))
        said = now, saidOf = g_takenBack, util::log("metaped: %d requests for pieces taken back so far, %zu pieces and looks held, the game has room for %d more", g_takenBack, g_asks.size(), room());
    if (gone) util::log("metaped: the game is filling up (room for %d more pieces and looks): a look nobody wears was let go", room());
}

// 0.15.5 (#551, Infiexe, in game twice: Jason in a piece of every category): the game crashes when a 65th piece goes on
// a ped. Its own rebuild of the look (0x027A7840) works with 64 and starts leaving pieces out there, so nothing that
// would have shown is refused. A piece shows in the look some frames after it's put on: until then it's counted here, or
// an outfit's pieces, put on one a frame, would run past 64 unseen.
namespace {
struct GoingOn { Ped ped; uint32_t item; double at; };
std::vector<GoingOn> g_goingOn;
double g_fullAt = -1;
bool wearsItem(const std::vector<Worn>& on, uint32_t item) {
    return std::any_of(on.begin(), on.end(), [item](const Worn& x) { return x.item == item; });
}
}  // namespace
double fullAt() { return g_fullAt; }
bool full(const Ped& p, uint32_t item) {
    std::vector<Component> look1;
    std::vector<Worn> on;
    if (!look(p, &look1, nullptr)) return false;  // can't be read: as before
    worn(p, &on, nullptr);
    const double now = util::now();
    g_goingOn.erase(std::remove_if(g_goingOn.begin(), g_goingOn.end(), [&](const GoingOn& g) {
        return now - g.at > kShowsWithin || now < g.at || (g.ped == p && wearsItem(on, g.item)); }), g_goingOn.end());
    const auto coming = std::count_if(g_goingOn.begin(), g_goingOn.end(), [&p](const GoingOn& g) { return g.ped == p; });
    const size_t pieces = std::max(look1.size(), comingPieces(p, look1, now));  // a whole look on its way: whichever has more
    return pieces + size_t(coming) >= size_t(kMostPieces) && !(item && wearsItem(on, item));
}
bool dress(const Ped& p, const std::vector<uint32_t>& items, std::string* why) { return dress(p, items, why, nullptr, {}); }
// A worn piece in a file (outfits.ini, restore_point.ini, wear_look.ini). Without a key, how it's worn alone (0.15.5, #546): builds
// before that read such a piece as they always have, by its first two.
std::string wornToken(const Worn& x) {
    std::string s = util::fmt("%08X:%08X", x.item, x.cat);
    if (x.keyAt >= 0) return s + util::fmt(":%016llX:%08X:%d", (unsigned long long)x.key.lo, x.key.hi, x.key.gender);
    return x.style ? s + util::fmt(":%08X", x.style) : s;
}
bool wornFrom(const std::string& token, Worn* out) {
    *out = Worn{};
    const std::vector<std::string> f = util::split(token, ':');
    if (f.size() < 2) return false;
    out->item = uint32_t(strtoul(f[0].c_str(), nullptr, 16));
    out->cat = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
    if (f.size() >= 5) {
        out->key.lo = strtoull(f[2].c_str(), nullptr, 16);
        out->key.hi = uint32_t(strtoul(f[3].c_str(), nullptr, 16));
        out->key.gender = atoi(f[4].c_str());
        out->keyAt = out->key.lo ? 0 : -1;
        out->style = uint32_t(out->key.lo >> 32);
    } else if (f.size() == 3) {
        out->style = uint32_t(strtoul(f[2].c_str(), nullptr, 16));
    }
    return out->item != 0;
}
bool fullForNow(const Ped& p, uint32_t item) {
    return full(p, item) && (dressedLately(p) || std::any_of(g_looksComing.begin(), g_looksComing.end(), [&p, now = util::now()](const Coming& c) { return lookIsComing(c, p, now); }));
}
bool waitRoom(const Ped& p, uint32_t item) {
    // nothing changed lately: what's on now is all there is, so there's nothing to wait for
    for (const double t0 = util::now(); full(p, item); WAIT(50))
        if (util::now() - t0 > kShowsWithin + 0.2 || !game::exists(p) || !fullForNow(p, item)) return g_fullAt = util::now(), false;
    return true;
}

bool wearPiece(const Ped& p, const PieceKey& k) {
    if (!k.lo || !game::exists(p) || handsOff(p)) return false;
    const uint32_t item = uint32_t(k.lo);
    if (full(p, item)) {
        g_fullAt = util::now();
        util::log("metaped: %016llX not put on: %d pieces are on already, all the game can hold on one ped", (unsigned long long)k.lo, kMostPieces);
        return false;
    }
    if (full(p)) return true;  // it's on already: not put on beside itself
    note(p);
    // 0.15.5 (#551): held until it's on. A piece that has just come off is still in for a moment with no request holding
    // it, and was gone again before it went back on: Put Clothes Back left some of an NPC's clothes off.
    if (pieceLoaded(k) == 1) requestPiece(k, nullptr);
    if (vh::invoke<BOOL>(kWearNative, p, k.lo, k.hi, TRUE) == FALSE) return false;
    if (std::none_of(g_goingOn.begin(), g_goingOn.end(), [&](const GoingOn& g) { return g.ped == p && g.item == item; }))
        g_goingOn.push_back({p, item, util::now()});
    return true;
}
void removePiece(const Ped& p, uint32_t item) {
    if (item && game::exists(p) && !handsOff(p)) note(p), vh::invoke<void>(kTakeOffNative, p, item);
}
bool covers(uint32_t c) { return covering(c); }
bool bodyPart(uint32_t c) { return find(std::begin(kBody), std::end(kBody), c) != nullptr; }
bool facePiece(uint32_t c) {
    static const uint32_t worn[] = {
        0xB7F3ECA1u, 0xC97C0C01u, 0x2F8556CDu,                            // fingernails (alt, proxy)
        0x7C50AD43u, 0xBC5D1108u, 0x83A664E7u, 0xBB5A1E47u, 0x83BC550Au,  // brows, lashes, their colours, the hair's colour
        0x9F7CE58Fu, 0x8CBFFD53u, 0x424F80A0u,                            // lipstick, eyeshadow, eyeliner
    };
    return std::find(std::begin(worn), std::end(worn), c) != std::end(worn) || find(std::begin(kMakeup), std::end(kMakeup), c) != nullptr;
}
// The body parts only a fresh build changes (the head and the body itself). The rest of kBody (eyes, teeth, lashes,
// nails, colouring, make-up) are put on piece by piece like anything else: a nail job applied with Kerosene is one,
// and a build never gives it back (it's not in the story record) (#116, 0.11.1).
bool buildPart(uint32_t c) {
    static const uint32_t built[] = {
        kBaseTops, kBaseBottoms, 0xB094E700u, 0x6EDE472Eu, 0x05DCC7A8u, 0x121D2B2Bu,                  // basetops, basebottoms (alt, proxy)
        kBodyUppers, kBodyLowers, 0xCFDFF07Du, 0x4B894C48u, 0x71D870ADu, 0xA684DF51u,               // bodyuppers, bodylowers (alt, proxy)
        0xAC82AD6Bu, 0x20AAFA4Du, 0x5E03C64Bu,                                                      // fullbody (alt, proxy)
        0x378AD10Cu, 0xC43CD230u, 0x61326BC9u,                                                      // heads (alt, proxy)
    };
    return std::find(std::begin(built), std::end(built), c) != std::end(built);
}
bool hair(uint32_t c) { return find(std::begin(kHair), std::end(kHair), c) != nullptr; }
bool listable(uint32_t c) { return covering(c) || accessory(c) || find(std::begin(kHair), std::end(kHair), c) != nullptr; }
bool hasBody(const std::vector<uint32_t>& categories) {
    return (has(categories, kBaseTops) && has(categories, kBaseBottoms)) || (has(categories, kBodyUppers) && has(categories, kBodyLowers));
}

// What comes off a ped wearing these categories: every accessory, and the clothing too when both body layers are there.
// bodyKnown: the caller knows the body is there although the list shows no body layers. Jason's live look has neither
// basetops nor basebottoms (in game, 2026-12-07: Take Off Everything did nothing on him), and a story character's body
// comes from its wardrobe, so Jason and Lucia are stripped regardless. Any other ped needs both layers.
StripResult plan(const std::vector<uint32_t>& before, bool bodyKnown) {
    StripResult r;
    r.seen = before;
    r.base = hasBody(before);
    r.bodyAssumed = !r.base && bodyKnown;
    const bool strip = r.base || bodyKnown;
    for (uint32_t c : before) {
        const bool take = accessory(c) || (strip && covering(c));
        if (take && !has(r.requested, c)) r.requested.push_back(c);
        if (!strip && covering(c) && !has(r.leftOn, c)) r.leftOn.push_back(c);  // no body under it
    }
    return r;
}

// Worker fiber (waits): take off every clothing category the ped has, check it a few times, report.
StripResult strip(const Ped& p, bool bodyKnown) {
    std::vector<uint32_t> before;
    std::string why;
    if (!read(p, &before, &why)) {
        StripResult f;
        f.why = why;
        return f;
    }
    StripResult r = plan(before, bodyKnown);
    if (r.requested.empty()) {
        r.ok = true;
        return r;
    }
    if (!remove(p, r.requested, &r.why)) return r;
    // Read back. The game rebuilds the ped's look over the next frames; anything that returns gets one more call.
    std::vector<uint32_t> now;
    bool again = false;
    for (int sample = 0; sample < 4; ++sample) {
        WAIT(sample == 0 ? 300 : sample == 1 ? 700 : 1500);
        if (!game::exists(p)) { r.why = "the ped is gone"; return r; }
        if (!read(p, &now, &r.why)) return r;
        std::vector<uint32_t> back;
        for (uint32_t c : r.requested) if (has(now, c)) back.push_back(c);
        if (!back.empty() && !again && sample < 3) {
            util::log("metaped: %zu categories back after %d samples, removing them again", back.size(), sample + 1);
            remove(p, back, nullptr);
            again = true;
        }
    }
    for (uint32_t c : r.requested) (has(now, c) ? r.returned : r.removed).push_back(c);
    r.baseKept = !r.base || hasBody(now);
    if (r.bodyAssumed) util::log("metaped: stripped without body layers listed; now %zu components: %s", now.size(), list(now).c_str());
    r.ok = true;
    return r;
}

int clothing(const std::vector<uint32_t>& cats) { return int(plan(cats, true).requested.size()); }

bool differs(const std::vector<Component>& a, const std::vector<Component>& b) {
    auto key = [](std::vector<Component> v) {
        std::vector<std::pair<uint32_t, uint64_t>> k;
        for (const Component& c : v) k.emplace_back(c.cat, c.def);
        std::sort(k.begin(), k.end());
        return k;
    };
    return key(a) != key(b);
}

std::vector<uint32_t> cats(const std::vector<Component>& v) {
    std::vector<uint32_t> out;
    for (const Component& c : v) out.push_back(c.cat);
    return out;
}

std::string list(const std::vector<uint32_t>& v) {
    std::string s;
    for (uint32_t c : v) s += (s.empty() ? "" : " ") + name(c);
    return s;
}

}  // namespace metaped
