// Kerosene - Heat: the search for the police records (heat.cpp), in a header so tests/heat_scan_test.cpp runs it against
// real memory without the game.
//
// 0.14.2 (#368): the search runs on a thread of its own (heat.cpp), not 4 ms a frame on the jobs fiber, where 5 GB took
// 47-87 s and every spawn, loadout and wardrobe change queued behind it. And it only reads memory that is in the game's
// working set (QueryWorkingSetEx, Pages::Resident): a heat record is memory the game uses (it counts the heat down), so
// it's there. The other pages (never touched, or paged out) aren't read: reading a page that was never touched makes
// Windows give it RAM, so a search over all of them grew the game by gigabytes, slowly. Pages::NotResident reads only
// those; the game doesn't use it (tests/heat_scan_test.cpp does, to check the two kinds split the memory between them).
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

#if defined(_WIN32) && defined(_MSC_VER)
#include <windows.h>
#include <psapi.h>
#pragma comment(lib, "psapi.lib")
#endif

namespace heatscan {

// The record (research/heat/NOTES.md, #62): +0x00 a small count then 1, +0xC0 a count and a second one up to it,
// +0xD0 the heat tier (one of six hashes) and its tag after it.
constexpr uint32_t kTiers[6] = {0xDCE6E966u, 0xB846A9F9u, 0x79899614u, 0x622EEB4Eu, 0x5D81EFFBu, 0x9326A70Cu};
constexpr uint32_t kTierTag = 0x6B1418B5u;
constexpr size_t kPairOff = 0xC0, kTierOff = 0xD0, kRecordSize = 0xD8;
#if defined(_WIN32) && defined(_MSC_VER)
constexpr uintptr_t kScanFrom = 0x10000, kScanTo = 0x200000000ull;  // below 8 GB: where every record seen was
#else
constexpr uintptr_t kScanFrom = 0x10000, kScanTo = ~uintptr_t(0);    // simulator: its test memory, wherever it is
#endif
constexpr size_t kPage = 0x1000;
constexpr size_t kChunk = 0x10000;        // searched in one guarded call
constexpr size_t kBatchPages = 1024;      // pages asked about in one QueryWorkingSetEx (4 MB)
constexpr int kMaxHits = 64;

inline bool isTier(uint32_t v) {
    for (uint32_t t : kTiers) if (t == v) return true;
    return false;
}
inline int tierOf(uint32_t v) {
    for (int i = 0; i < 6; ++i) if (kTiers[i] == v) return i + 1;
    return 0;
}
// The record's own fields, from a copy of its first kRecordSize bytes.
inline bool looksLikeRecord(const uint8_t* b, uint32_t* tier) {
    uint32_t head[2], pair[2], t = 0, tag = 0;
    memcpy(head, b, 8);
    memcpy(pair, b + kPairOff, 8);
    memcpy(&t, b + kTierOff, 4);
    memcpy(&tag, b + kTierOff + 4, 4);
    if (head[1] != 1 || head[0] == 0 || head[0] > 255 || pair[1] == 0 || pair[1] > pair[0] || pair[0] > 255 ||
        tag != kTierTag || !isTier(t))
        return false;
    if (tier) *tier = t;
    return true;
}

struct Range {
    uintptr_t from, to;
};
enum class Pages { Resident, NotResident, All };
struct Stats {
    uint64_t searched = 0;  // bytes read
    uint64_t left = 0;      // bytes of searchable memory this pass left out (resident or not, the other kind)
    int candidates = 0;     // a tier followed by its tag
};

// ---- memory access: guarded in the game (no C++ objects in these functions: SEH rules), plain in the simulator ------
#if defined(_WIN32) && defined(_MSC_VER)
inline bool peek(uintptr_t src, void* dst, size_t n) {
    __try {
        memcpy(dst, reinterpret_cast<const void*>(src), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
inline bool swap32(uintptr_t at, uint32_t want, uint32_t put) {  // writes put only if at still holds want (atomic)
    __try {
        return uint32_t(InterlockedCompareExchange(reinterpret_cast<volatile LONG*>(at), LONG(put), LONG(want))) == want;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
// Offsets (8-byte steps) in [p, p + len) where a heat tier is followed by its tag; -1 if the memory faulted.
inline int scanChunk(uintptr_t p, size_t len, uint32_t* hits, int maxHits) {
    int n = 0;
    __try {
        const uint32_t* d = reinterpret_cast<const uint32_t*>(p);
        for (size_t i = 0; i + 1 < len / 4 && n < maxHits; i += 2)
            if (d[i + 1] == kTierTag && isTier(d[i])) hits[n++] = uint32_t(i * 4);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}
// Writable private memory, committed, no guard page (a thread's stack guard is never touched), and cached: the GPU's
// upload heaps are write-combined or uncached, hold no records, and read many times slower.
inline bool searchable(const MEMORY_BASIC_INFORMATION& mi) {
    return mi.State == MEM_COMMIT && mi.Type == MEM_PRIVATE && (mi.Protect & (PAGE_READWRITE | PAGE_EXECUTE_READWRITE)) &&
           !(mi.Protect & (PAGE_GUARD | PAGE_NOACCESS | PAGE_WRITECOMBINE | PAGE_NOCACHE));
}
#else
inline std::vector<Range>& testMemory() {  // simulator only: the memory the search goes through (all of it resident)
    static std::vector<Range> m;
    return m;
}
inline bool peek(uintptr_t src, void* dst, size_t n) {
    memcpy(dst, reinterpret_cast<const void*>(src), n);
    return true;
}
inline bool swap32(uintptr_t at, uint32_t want, uint32_t put) {
    return __sync_bool_compare_and_swap(reinterpret_cast<volatile uint32_t*>(at), want, put);
}
inline int scanChunk(uintptr_t p, size_t len, uint32_t* hits, int maxHits) {
    int n = 0;
    const uint32_t* d = reinterpret_cast<const uint32_t*>(p);
    for (size_t i = 0; i + 1 < len / 4 && n < maxHits; i += 2)
        if (d[i + 1] == kTierTag && isTier(d[i])) hits[n++] = uint32_t(i * 4);
    return n;
}
#endif

inline bool isRecord(uintptr_t r, uint32_t* tier = nullptr) {
    uint8_t b[kRecordSize];
    return r >= kScanFrom && peek(r, b, sizeof b) && looksLikeRecord(b, tier);
}

namespace detail {
// [p, p + len): every record in it to onRecord (false: stop). False when the search should stop.
template <class OnRecord>
bool span(uintptr_t p, size_t len, const std::atomic<bool>& stop, Stats& st, OnRecord& onRecord) {
    uint32_t hits[kMaxHits];
    for (uintptr_t q = p, end = p + len; q < end; q += kChunk) {
        if (stop.load(std::memory_order_relaxed)) return false;
        const size_t n = size_t(end - q < kChunk ? end - q : kChunk);
        const int h = scanChunk(q, n, hits, kMaxHits);
        st.searched += n;
        for (int k = 0; k < h; ++k) {
            ++st.candidates;
            if (q + hits[k] < kTierOff) continue;
            const uintptr_t r = q + hits[k] - kTierOff;
            uint32_t tier = 0;
            if (isRecord(r, &tier) && !onRecord(r, tier)) return false;
        }
    }
    return true;
}
inline bool skipped(uintptr_t p, const Range* skip, size_t nskip, uintptr_t* to) {
    for (size_t i = 0; i < nskip; ++i)
        if (p >= skip[i].from && p < skip[i].to) { *to = skip[i].to; return true; }
    return false;
}
}  // namespace detail

// Every record in [from, to) to onRecord(address, tier), which returns false to stop. Only the pages of the kind asked
// for are read, and none inside skip (the ranges a search before this one went through). False: stopped.
template <class OnRecord>
bool search(uintptr_t from, uintptr_t to, Pages which, const Range* skip, size_t nskip, const std::atomic<bool>& stop,
            Stats& st, OnRecord onRecord) {
#if defined(_WIN32) && defined(_MSC_VER)
    static_assert(sizeof(PSAPI_WORKING_SET_EX_INFORMATION) <= 32, "batch on the stack");
    PSAPI_WORKING_SET_EX_INFORMATION ws[kBatchPages];
    const HANDLE self = GetCurrentProcess();
    uintptr_t at = from & ~uintptr_t(kPage - 1);
    while (at < to) {
        if (stop.load(std::memory_order_relaxed)) return false;
        MEMORY_BASIC_INFORMATION mi{};
        if (!VirtualQuery(reinterpret_cast<const void*>(at), &mi, sizeof mi)) break;
        const uintptr_t end = reinterpret_cast<uintptr_t>(mi.BaseAddress) + mi.RegionSize;
        if (end <= at) break;
        if (searchable(mi)) {
            const uintptr_t stopAt = end < to ? end : to;
            for (uintptr_t p = at; p < stopAt;) {
                uintptr_t past = 0;
                if (detail::skipped(p, skip, nskip, &past)) { p = past; continue; }
                uintptr_t lim = p + kBatchPages * kPage < stopAt ? p + kBatchPages * kPage : stopAt;
                for (size_t i = 0; i < nskip; ++i)
                    if (skip[i].from > p && skip[i].from < lim) lim = skip[i].from;
                const size_t pages = size_t((lim - p + kPage - 1) / kPage);
                if (which == Pages::All) {
                    if (!detail::span(p, size_t(lim - p), stop, st, onRecord)) return false;
                    p = lim;
                    continue;
                }
                for (size_t i = 0; i < pages; ++i) {
                    ws[i].VirtualAddress = reinterpret_cast<void*>(p + i * kPage);
                    ws[i].VirtualAttributes.Flags = 0;
                }
                // No answer: the resident pass reads the batch (as before 0.14.2), the other one leaves it.
                const bool known = QueryWorkingSetEx(self, ws, DWORD(pages * sizeof ws[0])) != 0;
                for (size_t i = 0; i < pages;) {
                    const bool in = known ? ws[i].VirtualAttributes.Valid != 0 : true;
                    const bool want = which == Pages::Resident ? in : (known && !in);
                    size_t j = i + 1;
                    while (j < pages && (known ? ws[j].VirtualAttributes.Valid != 0 : true) == in) ++j;
                    const uintptr_t a = p + i * kPage, b = (p + j * kPage < lim ? p + j * kPage : lim);
                    if (want) {
                        if (!detail::span(a, size_t(b - a), stop, st, onRecord)) return false;
                    } else {
                        st.left += b - a;
                    }
                    i = j;
                }
                p = lim;
            }
        }
        at = end;
    }
    return true;
#else
    if (which == Pages::NotResident) return true;  // the simulator's memory is all resident
    for (const Range& m : testMemory()) {
        uintptr_t p = m.from > from ? m.from : from;
        const uintptr_t stopAt = m.to < to ? m.to : to;
        while (p < stopAt) {
            uintptr_t past = 0;
            if (detail::skipped(p, skip, nskip, &past)) { p = past; continue; }
            uintptr_t lim = stopAt;
            for (size_t i = 0; i < nskip; ++i)
                if (skip[i].from > p && skip[i].from < lim) lim = skip[i].from;
            if (!detail::span(p, size_t(lim - p), stop, st, onRecord)) return false;
            p = lim;
        }
    }
    return true;
#endif
}

// The region holding a record found (for the next search to go through first): [base, base + size).
inline bool regionOf(uintptr_t r, Range* out) {
#if defined(_WIN32) && defined(_MSC_VER)
    MEMORY_BASIC_INFORMATION mi{};
    if (!VirtualQuery(reinterpret_cast<const void*>(r), &mi, sizeof mi)) return false;
    out->from = reinterpret_cast<uintptr_t>(mi.BaseAddress);
    out->to = out->from + mi.RegionSize;
    return out->to > out->from;
#else
    for (const Range& m : testMemory())
        if (r >= m.from && r < m.to) { *out = m; return true; }
    return false;
#endif
}

}  // namespace heatscan
