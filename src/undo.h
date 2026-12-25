// Kerosene - what addons change in the game, and the way back (0.15.0). To ViceHook every addon is one plugin, Kerosene, so it
// can't clean up after one of them. Every change an addon makes through Kerosene is made here, with the addon as its owner:
// when it stops, crashes or is updated, or the player picks Turn Everything Off, the game is as it was.
//
// Two sorts of change:
//   Things one owner made (a marker, a sound). Undo removes them.
//   Values anyone can set (a car's grip, a bone, the picture). Each has a stack, one entry per owner, the latest set on top.
//   Only the top is in the game. When it goes the one below comes back, and after the last one the game's own.
//
// To add a kind: a line in Kind (before Count) and a row in undo.cpp's table, in the same place: its name for the log, its
// label for the player (Addon Details; it goes in data/locales too), its words for the report, the ViceHook feature it needs, put it on, take it off, is it still there, and two flags: does
// ViceHook hold something for it when it's gone by itself (then it's taken off too), and can a refused "put it on" have
// taken the old value off (then that is put on again). A value also needs its key's function here and a line in undo.cpp's
// sane(): which keys and numbers ViceHook would take wrongly. Then call set() with its key.
//
// Some kinds use up places that ViceHook has only so many of for everyone (Pool). An addon gets a share of them, so one can't
// take them all. Only a new place is counted against it: what it has already it can always set again, and what comes back
// after an undo is never refused.
//
// Threads: the UI fiber or the worker fiber (they switch only at WAIT, so there is no lock). Nothing here waits, and nothing
// that's put in the table may. Text is copied: an addon's DLL can be gone when its changes are undone.
#pragma once
#include "main.h"

#include <cstdint>
#include <string>
#include <vector>

namespace metaped { struct Worn; }
namespace undo {
using Owner = const void*;  // the Addon, or kKerosene. Null is refused.
extern const Owner kKerosene;

enum class Kind : uint8_t {
    Marker, Sound,                              // things: made by marker(), markerOn() and sound()
    Handling, BoneTurn, BoneMove, PictureValue, // values: set() and unset()
    PicturePreset, RadioTune, Station,
    PhoneTile, TextLabel,
    SirenTraffic,                               // a car that traffic stops for
    // The game's own messages, made by show(). An objective and a control's prompt are values: there's one place for everyone.
    // The others are things, and go by themselves when their time is over
    Objective, Prompt,
    Hint, Subtitle, Notice, Alert,
    Owned,                                      // a car, ped or object that says whose it is (ViceHook's entityOwnerSet). One owner only
    BodyPart, Worn,                             // a ped's body control, a piece of its clothes (undo_body.inl)
    GameValue,                                  // a live value of the game by its name (undo_values.inl)
    WeaponStat, WheelItem,                      // how a sort of weapon shoots, a weapon in the player's wheel (undo_weapons.inl)
    Count
};

// The places ViceHook has a fixed number of. A bone's turn and its move are one place, and so are two addons' on one bone.
// Markers: each is one. ChangedCars: a car counts once, whatever is changed on it (its handling fields, its siren traffic).
// Bodies: a ped counts once, however many parts of it are changed.
// Sounds: each is one, while it plays. Pictures: exposure and so on, one for each name.
enum class Pool : uint8_t { Bones, Tiles, Labels, Markers, ChangedCars, Sounds, Stations, Pictures, Owned, Bodies, Worn, Values, WeaponStats, WheelItems, Count };
Pool poolOf(Kind k);              // Count: it uses none
int most(Pool p);                 // for all addons together: 64 bones, 14 tiles, 192 of the 256 labels (the rest are ViceHook's own),
                                  // 128 markers, 32 cars (ViceHook holds the weight of no more), 64 sounds, 16 stations, 192 of
                                  // ViceHook's 256 picture values, 512 owned, 128 bodies, 128 pieces of clothes, 128 game values, 128 weapon
                                  // numbers, 16 weapons in the wheel
void setShare(Pool p, int each);  // the most one addon may have, 1 to most(p), which it is until it's set. What's on stays
int used(Owner o, Pool p);        // this owner's places; null: everyone's
enum class Limit : uint8_t { None, Share, Everyone };  // why set() or marker() refused: its own share, or everyone's places, are used up

struct Key {
    Kind kind = Kind::Count;
    uint64_t a = 0, b = 0;  // the car or ped (Entity's a, b); or in a: the picture value's joaat, the station's hash, the tile's
                            // id, the label's hash
    uint32_t sub = 0;       // the handling field, or the bone's tag (never 0: ViceHook takes 0 as every bone)
};
Key handling(Vehicle car, uint32_t field);
Key boneTurn(Ped ped, int tag);
Key boneMove(Ped ped, int tag);
Key pictureValue(uint32_t joaat);
Key picturePreset();
Key radioTune();
Key station(const char* id);  // its hash is joaat(lower-case id), as ViceHook makes it
Key phoneTile(uint32_t id);   // the joaat of a name of the addon's own
Key textLabel(uint32_t hash);
Key sirenTraffic(Vehicle car);
Key owned(Entity e);
Key bodyPart(Ped ped, uint32_t control);     // the joaat of the control's name. The one for more, when it has two
Key worn(Ped ped, uint32_t category);
Key gameValue(uint32_t name, Entity on);     // the joaat of Kerosene's name for it. ON: {} for the world's
Key weaponStat(uint32_t weapon, uint32_t stat);  // STAT: 1 to 4, the header's KEROSENE_WEAPON_*
Key wheelItem(uint32_t weapon);
Key objective();
Key prompt(uint32_t action);  // the control's hash

struct Value {
    float f[6] = {};     // handling, picture value: f[0]. Turn: x, y, z degrees. Move: x, y, z metres, then the scales (1: as it is).
                         // Preset: f[0] strength, f[1] the seconds it fades in over. Body part: f[0], below 0 is less
    uint64_t u = 0;      // preset: its joaat. Tune: the station. Station: its icon (0: the game's Symphony FM's). Tile: its icon.
                         // Body part: its control for less (0: none; always the same for one key)
    std::string id, name;  // station. Label: name is its text, up to 511 bytes. Owned: id is whose, 1 to 64 bytes
    std::wstring path;     // station: its folder. Siren traffic has no value: set is on, unset is off
    // A message (only show() makes these): name is its text, id its title, f[0] its seconds
    std::string buttons;
    int place = 0;         // 1 or more
    double until = 0;      // when its time is over. 0: it stays
};

// UI fiber, once, after vhx::start(): the reload handler, and a radio tune an earlier copy left behind.
void start();

// Things. The id, or 0 (ViceHook refused, or this owner was stopped, or HIT says which limit was the reason).
int marker(Owner o, Vector3 at, uint32_t style, Limit* hit = nullptr);
int markerOn(Owner o, Entity on, uint32_t style, Limit* hit = nullptr);  // taken off within about a second once ON is gone
bool moveMarker(Owner o, int id, Vector3 at);  // lets go of the entity it was on. False: not this owner's, or refused
// Range 0: the same everywhere. ON: it comes from that car, ped or object, moves along with it (AT isn't used), and stops within
// about a second once that is gone. One that's over goes by itself within a second.
int sound(Owner o, const wchar_t* path, Vector3 at, float range, float volume, bool loop, Limit* hit = nullptr, Entity on = {});
bool moveSound(Owner o, int id, Vector3 at);        // lets go of what it was on. False: not this owner's, or one that's everywhere
bool soundVolume(Owner o, int id, float volume);
bool soundPlaying(Owner o, int id);                 // or still loading
void loudness(float level);                         // of everybody's sounds and radio stations, 0 to 1, on top of their own volume
bool owns(Owner o, Kind thing, int id);    // ask before moving, renaming or fading one
bool remove(Owner o, Kind thing, int id);  // false: not this owner's

// Values. False: refused, and neither the game nor any list changed. Two exceptions. A preset: the game says only a few
// frames later that it has none of that name; then the entry goes and the one below comes back. A tune: ViceHook lets go of
// the old station before it can refuse the new one, so the old one is tuned again, and if that's refused too (you've left
// the car), its entry goes as well, with a log line. HIT says if a limit was the reason; ViceHook wasn't asked then.
bool set(Owner o, const Key& k, const Value& v, Limit* hit = nullptr);
bool unset(Owner o, const Key& k);  // this owner's own entry. False: it had none
void tuneOver(Owner o);             // the player picked another station since: its radioTune() entry goes, and the radio isn't touched
bool unsetAll(Owner o, Kind kind);
bool unsetAll(Owner o, const Key& k);  // the same for every sub of K's kind and entity: all handling fields of one car, in one go
bool unsetEverywhere(Owner o, const Key& k);  // the same for K's kind and sub on every car or ped
bool own(const Key& k, float* out);  // a car's handling field, how a weapon shoots, or a game value, as it was before anybody set it here (a game value:
                                     // as the game has it since). False: nobody's is in the game now
bool top(const Key& k, float* out);  // f[0] of what is set last. False: nobody has set it
bool statNow(const Key& k, float* out);  // how a weapon shoots now. False: the game has no such number for it
bool inWheel(uint32_t weapon);       // an addon wants it there
bool wheelLent(uint32_t weapon);     // the one that the lead you are has is lent, not theirs
// Around the give, in the addon's job. HAD: they had it already. OK: it's there now. LISTED: ViceHook has it in its list.
void wheelStart(uint32_t weapon);
void wheelEnd(uint32_t weapon, bool had, bool ok, bool listed);
bool wheelAlone(uint32_t weapon);    // ViceHook hasn't got it in its list, so it doesn't tell when it's taken in hand. 0: is there one?
void nowTheirs(uint32_t weapon);     // the player got it for good (weapons.cpp), and has it now: it isn't taken out later
void playerTunes(bool on);           // No Spread or a Gunplay slider: addons' spread, bloom and recovery step aside while it's on
bool playersOwn(const Key& k);       // a game value or weapon number that the player's own setting in Kerosene has now: an addon's isn't in the game then
// *VALUE is what a ped's body control has now. When that is what was set here, it becomes what the game had before.
bool bodyOwn(Ped ped, uint32_t control, float* value);
const std::vector<VhBodyControl>* bodyNow(Ped ped);  // its controls, until the next call. Null: it has none (looked at again after 10 s)
bool valueOf(Owner o, const Key& k, Value* out);     // what this owner has set. False: nothing
bool onTop(Owner o, const Key& k);  // is this owner's the one in the game now?
bool same(Owner o, const Key& k, const Value& v);  // has this owner set just this already? Also when somebody else's is on top
bool noPreset(uint32_t hash);       // the game turned out not to have it, in the last 10 s: a preset is only known some frames after
// Waiting: the game takes a few frames, or a mission has a preset of its own on. Covered: somebody else's is on top.
enum class Preset : uint8_t { None, Waiting, On, Covered };
Preset preset(Owner o);

// Clothes (undo_clothes.inl). These two check everything and then only write down what's wanted: tick() brings it there, as the
// game loads the pieces, and what's undone goes the same way. Shows within a few seconds, or is dropped, with a log line.
enum class Dress : uint8_t {
    Ok,
    None,      // the game has no such piece for this body; or it isn't worn
    Body,      // a part of the body
    Fixed,     // it couldn't be put back afterwards, or Kerosene doesn't know the slot
    Kerosene,  // Kerosene dresses the player now, or keeps a look on
    Refused
};
Dress wear(Owner o, Ped p, uint32_t item, Limit* hit = nullptr);                     // in place of what's in its slot
Dress takeOff(Owner o, Ped p, uint32_t item, uint32_t slot, Limit* hit = nullptr);   // an item, or 0 and what's in a slot
void ownWear(Owner o, Ped p);  // all its changes on this ped go back, on no ped (zeros): on everyone
// Has it asked for just this already? Cheap, for an addon that asks in every frame.
bool wearing(Owner o, Ped p, uint32_t item);
bool takenOff(Owner o, Ped p, uint32_t item, uint32_t slot);
uint32_t wornSlot(uint32_t category);         // hats for althats and proxyhats too
void wornSeen(Ped p);                         // somebody lists what this ped wears: its items' slots and packs are remembered
// For what Kerosene itself does to Jason, Lucia and the player. Any fiber:
void ownClothes(const Ped& p, std::vector<metaped::Worn>* worn);  // what p wears, made what p would wear without addons (leads only)
void playerDresses();       // the player changes clothes in Kerosene: addons' pieces go for good. Call it before the job is posted
bool ownLook();             // no addon's piece is on a lead now
bool ownMissing();          // but an own piece of a lead's didn't come back yet, after some tries. It's still tried
// Worker fiber: waits until that's so (a moment, or up to SECONDS). They come back when Kerosene is done. False: one is still on, so
// the look must not be saved.
bool ownClothesBack(double seconds = 10);

// The game's own messages. The caller has checked them: the texts' bytes, the place, the seconds. Everything is filled in: no
// defaults here.
constexpr int kPrompts = 4, kNotices = 3;  // places of one owner. The other kinds have one, 1
constexpr int kAlerts = 4;                 // pop-ups for all owners: ViceHook has 8 for all plugins
struct Message {
    Kind kind = Kind::Count;
    int place = 1;               // a notice's may be 0: a free one, or the oldest one's
    std::string text, title, buttons;
    float seconds = 0;           // 0: until it's hidden (objective, prompt, pop-up)
    uint32_t look = 0;           // a notice's: VH_NOTICE_*
    uint32_t action = 0;         // a prompt's: the control's hash
};
bool says(Owner o, const Message& m);  // has it just this on already? Then there's nothing to do. Asks the game nothing
// Instead of what it has in that place. False: refused, and nothing changed. An objective or prompt that somebody else's
// covers, or the game's own objective, only gets the new words, and stays covered.
bool show(Owner o, const Message& m, Limit* hit = nullptr);
void hide(Owner o, Kind k, int place);  // place 0: all of that kind
int poll(Owner o, Kind k, int place);   // -1: none there, 0: it's up, 1 to 4: pressed. Place 0: any. A pop-up
                                        // is gone then; its answer waits 10 seconds for this, also when its time is over
struct Info {
    bool up = false, covered = false;
    int inGame = 0;   // does the game say it has it? -1: it can't be asked
    float left = 0;   // seconds. 0: until it's hidden
};
Info info(Owner o, Kind k, int place);  // place 0: the first it has

void clear(Owner o);                   // everything of this owner's undone; it may go on
void stop(Owner o, const char* who);   // the same for good, with one log line: anything it sets later is refused
void allAddons();                      // everyone's but Kerosene's own; they may go on

void tick(double now);  // each frame: one check while there's nothing to look after
int count(Owner o, Kind k);
std::string report(Owner o);  // English: "2 markers, handling on 1 car". "" for nothing

// What's on now, for the player (Addon Details): an owner's kinds one after the other, in Kind's order. A car counts once,
// whatever is changed on it. covered: how many of them don't show at all, because somebody set the same later.
struct Change {
    Owner owner;
    Kind kind;
    int count, covered;
};
std::vector<Change> changes();
const char* label(Kind k);  // "Map markers": English, i18n::tr it
}  // namespace undo
