// The source of kNatCode in src/pads.cpp (the native pads). It is compiled by itself, position independent, and its bytes
// are kept in pads.cpp; tests\pads\pads_test.cpp runs those bytes.
//   clang-cl /nologo /c /O1 /GS- /Gy /Oi- native_stub.c     then the bytes of the function (no relocations allowed)
// The bytes there are from Visual Studio 2022's own clang-cl, 19.1.5.
// It stands in the pad objects' table in the place of their update, runs on the game's input thread and must outlive
// Kerosene.asi (a thread can still be in it when that's unloaded), so it calls nothing but what its data block points at.
// 0x1122334455667788 is where that block's address goes.
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;

// What is known of one pad object's buttons (GameInput's bits; the times by the game's button number).
typedef struct {
    u8* pad;       // +0   whose: null, free
    u64 at;        // +8   its last update with a pad there; 0: none, or the pad went
    u32 was;       // +16  down at that update, before the filter
    u32 given;     // +20  of those, the presses the game has got
    u32 passed;    // +24  and of those, the ones the combo guard handed on: the game's until they're let go
    u32 owed;      // +28  let go, and the game never got the press: it can still be handed on
    u32 late;      // +32  such presses, being handed on now
    u32 used;      // +36  down as part of a combo: never the game's, until they're let go
    u64 from[16];  // +40  when each was pressed
    u64 letGo[16]; // +168 when each was let go
    u64 over[16];  // +296 when the one being handed on is over
} Pad;

typedef struct {
    // As StubData, which the rest of pads.cpp writes.
    void (*orig)(u8* pad);  // the update that was in the table
    volatile u64 until;
    u64 (*now)(void);
    volatile u32 keep;
    u32 magic;
    volatile u64 injUntil;
    volatile float injLT, injRT;
    volatile u64 zeroUntil, zeroRUntil;
    volatile u32 gkeep, orBits;
    volatile u64 orUntil, gUntil;
    volatile u64 zeroTUntil;
    // The native pads' own.
    volatile u64 seenAt;    // +96  when a pad object with a pad was last updated
    u8* volatile active;    // +104 the pad object any button was last down on
    volatile u32 seen;      // +112 its buttons, before the filter (GameInput's bits)
    u32 bits[16];           // +116 the game's button numbers as GameInput's bits
    volatile u32 combo;     // +180 the buttons down as a combo right now, as Kerosene has it (while gUntil)
    Pad pads[4];            // +184 the game has four
} Nat;

// The pad object, as the update leaves it.
#define THERE(p) (*(volatile u8*)((p) + 0x45C))
#define BUTTONS(p) (*(volatile u32*)((p) + 0x30))         // a bit for each button number
#define PRESSED(p) (*(volatile u32*)((p) + 0x4A8))        // what the buttons are made from
#define VALUE(p, n) (((volatile u32*)((p) + 0x48))[n])    // floats: 0 and 1 the triggers, then a button's number
#define STICK(p, n) (((volatile u32*)((p) + 0x38))[n])    // floats: left x y, right x y

// The GameInput stub's rules, but what the combo guard hands on is never made up here: orBits only lets through a press this
// pad object really had and the game didn't get, once, on that pad object. (Kerosene reads the pads by itself too, and all
// of them as one, so it can't say whose a press was.) Not one from longer ago than this, nor from before the pad went.
#define kOwedMs 300
#define kTapMs 60  // a tap handed on is as long as it was, and this at least
#define PAIR(b) ((b) & ((b) - 1))  // more than one button

// A button Kerosene doesn't know, or one that isn't changed: as the layer has it.
void natUpdate(u8* pad) {
    Nat* volatile at = (Nat*)0x1122334455667788ull;  // volatile: one copy of the address in the code
    Nat* d = at;
    Pad* p = d->pads;
    u64 now;
    u32 was, is, raw = 0, keep = ~0u, guard = ~0u, add = 0, asked, combo = 0, ended, on, n;
    d->orig(pad);
    for (n = 0; n < 3 && p->pad != pad && p->pad; ++n) ++p;
    if (THERE(pad) != 1) {
        if (p->pad == pad) p->at = 0;
        return;
    }
    now = d->now();
    if (p->pad != pad || now - p->at > kOwedMs) p->pad = pad, p->was = p->given = p->passed = p->owed = p->late = p->used = 0;
    p->at = now;
    was = is = BUTTONS(pad);
    for (n = 2; n < 16; ++n)
        if (was >> n & 1) raw |= d->bits[n];
    if (raw || !d->active) d->active = pad;
    if (d->active == pad) d->seen = raw, d->seenAt = now;
    if (now < d->until) keep = d->keep;
    if (now < d->gUntil) {
        guard = d->gkeep;
        combo = (raw | p->was) & d->combo;
        if (now < d->orUntil) add = d->orBits;
    }
    // Only one of the combo's buttons here, and another pad object has them together: this one is a press of its own.
    for (n = 0; n < 4 && !PAIR(combo); ++n) {
        const Pad* o = &d->pads[n];
        if (o != p && now - o->at <= kOwedMs && PAIR(o->was & d->combo)) combo = 0;
    }
    p->used |= combo;
    p->passed &= ~combo;  // whoever let it through: that can be the copy of Kerosene before this one
    asked = add;  // a tap that is being handed on goes on to its end, also when the button is pressed again for a combo
    add &= ~p->used;
    ended = 0;
    for (n = 2; n < 16; ++n) {
        const u32 bit = d->bits[n];
        if (raw & ~p->was & bit) {  // pressed
            p->from[n] = now;
            p->given &= ~bit, p->passed &= ~bit, p->owed &= ~bit;
        }
        if (p->late & bit && (now >= p->over[n] || !(asked & bit))) p->late &= ~bit, ended |= bit;
        if (p->was & ~raw & bit) {  // let go
            p->letGo[n] = now;
            if (!((p->given | p->used) & bit)) p->owed |= bit;
            else if (add & bit && now < p->from[n] + kTapMs) p->late |= bit, p->over[n] = p->from[n] + kTapMs;
            p->given &= ~bit, p->passed &= ~bit;
        }
        if (p->owed & bit) {
            u64 tap = p->letGo[n] - p->from[n];
            if (now - p->letGo[n] > kOwedMs) p->owed &= ~bit;
            else if (add & ~p->late & ~ended & bit) {
                if (tap < kTapMs) tap = kTapMs;
                p->owed &= ~bit, p->late |= bit, p->over[n] = now + tap;
            }
        }
    }
    p->was = raw;
    p->used &= raw;
    add &= ~p->late & ~ended;  // the end of one press is seen before the next one comes
    p->passed |= raw & add;
    p->given |= raw & ((keep & guard) | p->passed);
    on = (raw & ((keep & (guard | p->passed)) | add)) | p->late;
    for (n = 2; n < 16; ++n) {
        const u32 bit = d->bits[n], one = 1u << n;
        if (!bit || !(on & bit) == !(was & one)) continue;
        is ^= one;
        VALUE(pad, n) = on & bit ? 0x3F800000u : 0;
    }
    if (is != was) PRESSED(pad) = BUTTONS(pad) = is;
    if (now < d->zeroUntil) VALUE(pad, 0) = VALUE(pad, 1) = STICK(pad, 0) = STICK(pad, 1) = 0;
    if (now < d->zeroRUntil) STICK(pad, 2) = STICK(pad, 3) = 0;
    if (now < d->zeroTUntil) VALUE(pad, 0) = VALUE(pad, 1) = 0;
}
