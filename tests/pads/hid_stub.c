// The source of kHidRead and kHidDone in src/pads.cpp (darner's own pad reader, 0.15.0). Each function is compiled by
// itself, position independent, and its bytes are kept in pads.cpp; tests\pads\pads_test.cpp runs those bytes.
//   cl /nologo /c /O1 /GS- /Gy /Oi- hid_stub.c     then the bytes of the two functions (no relocations allowed)
// They run on the layer's threads and must outlive Kerosene.asi (a hot reload), so they call nothing but what their data
// block points at. 0x1122334455667788 is where that block's address goes.
typedef unsigned char u8;
typedef unsigned int u32;
typedef unsigned long long u64;
unsigned long __readgsdword(unsigned long);
long long _InterlockedCompareExchange64(long long volatile*, long long, long long);
#pragma intrinsic(__readgsdword, _InterlockedCompareExchange64)

typedef struct { volatile u32 len; volatile u8 on, id, i1, and1, or1, i2, and2, or2; } Rule;    // 12 bytes
typedef struct { volatile long long ov; u8* volatile buf; volatile u32 len, unused; } Pend;     // a read under way
typedef struct {
    u64 (*now)(void);        // +0  GetTickCount64
    volatile u64 until;      // +8  the menu is open: cut while below this
    u32 magic;               // +16
    volatile u32 cut;        // +20 reports cut so far
    Rule rule[16];           // +24
    Pend pend[8];            // +216
} Shared;
typedef struct { void* orig; Shared* s; u32 magic, kind; } Slot;

typedef int (*ReadFn)(void* h, u8* buf, u32 len, u32* got, void* ov);
typedef int (*DoneFn)(void* h, void* ov, u32* got, u32 wait, int alertable);

static __forceinline void cutReport(Shared* s, u8* b, u32 len, u32 n) {
    int i;
    if (n < 3 || s->now() >= s->until) return;
    for (i = 0; i < 16; ++i) {
        Rule* r = &s->rule[i];
        if (!r->on || r->len != len || r->id != b[0] || r->i1 >= n || r->i2 >= n) continue;
        b[r->i1] = (u8)((b[r->i1] & r->and1) | r->or1);
        b[r->i2] = (u8)((b[r->i2] & r->and2) | r->or2);
        ++s->cut;
        return;
    }
}

// ReadFile: remembers where a pad's report will land (reads that finish later), or cuts it at once (reads that wait).
int hidRead(void* h, u8* buf, u32 len, u32* got, void* ov) {
    Slot* volatile at = (Slot*)0x1122334455667788ull;  // volatile: one copy of the address in the code
    Slot* d = at;
    Shared* s = d->s;
    int i, pad = 0, ok;
    for (i = 0; i < 16; ++i) if (s->rule[i].on && s->rule[i].len == len) pad = 1;
    if (ov) {
        for (i = 0; i < 8; ++i) if (s->pend[i].ov == (long long)ov) s->pend[i].ov = 0;  // an older read's
        if (pad)
            for (i = 0; i < 8; ++i)
                if (!_InterlockedCompareExchange64(&s->pend[i].ov, (long long)ov, 0)) { s->pend[i].buf = buf, s->pend[i].len = len; break; }
    }
    ok = ((ReadFn)d->orig)(h, buf, len, got, ov);
    if (ok && pad && !ov && got) cutReport(s, buf, len, *got);
    return ok;
}

// GetOverlappedResult and GetOverlappedResultEx: the read is done, its report is cut before the layer looks at it.
int hidDone(void* h, void* ov, u32* got, u32 wait, int alertable) {
    Slot* volatile at = (Slot*)0x1122334455667788ull;  // volatile: one copy of the address in the code
    Slot* d = at;
    Shared* s = d->s;
    int ok = ((DoneFn)d->orig)(h, ov, got, wait, alertable), i;
    if (!ov) return ok;
    for (i = 0; i < 8; ++i) {
        u8* b;
        u32 len;
        if (s->pend[i].ov != (long long)ov) continue;
        b = s->pend[i].buf, len = s->pend[i].len;
        if (!ok) {
            const u32 e = __readgsdword(0x68);                  // GetLastError
            if (e == 258 || e == 996 || e == 192) return ok;    // not done yet (timeout, incomplete, an APC)
            s->pend[i].ov = 0;
            return ok;
        }
        s->pend[i].ov = 0;
        if (got) cutReport(s, b, len, *got);
        return ok;
    }
    return ok;
}
