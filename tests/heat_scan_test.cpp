// Kerosene - Heat's search (src/heat_scan.h) against real memory, on Windows (MSVC), without the game (#368).
//
//   cl /nologo /std:c++17 /O2 /EHsc /I..\src heat_scan_test.cpp && heat_scan_test.exe
//
// Police records are planted in memory this process uses (resident), with look-alikes that aren't records, beside a
// gigabyte committed and never touched (as much of the game's memory is). Checked: the resident pass finds the records,
// not the look-alikes, and leaves the untouched gigabyte alone (the process doesn't grow); the regions searched first
// and the rest skip each other; pages trimmed out of the working set are found by the pass over the rest; the stop
// flag ends a search; and how fast it goes.
#include "heat_scan.h"

#include <chrono>
#include <cstdio>
#include <vector>

static int g_fail = 0;
#define CHECK(c, ...) do { if (c) { printf("  ok   "); } else { printf("  FAIL "); ++g_fail; } printf(__VA_ARGS__); printf("\n"); } while (0)

static uint32_t& at(uint8_t* r, size_t off) { return *reinterpret_cast<uint32_t*>(r + off); }
static void plant(uint8_t* r, uint32_t tier) {
    memset(r, 0, 0xE0);
    at(r, 0x00) = 1; at(r, 0x04) = 1;
    at(r, 0x10) = 0xAE3D0233; at(r, 0x30) = 0x2A7DE5DD;
    at(r, 0xC0) = 6; at(r, 0xC4) = 6;
    at(r, 0xD0) = tier; at(r, 0xD4) = heatscan::kTierTag;
}
static size_t workingSet() {
    PROCESS_MEMORY_COUNTERS pmc{};
    GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc);
    return pmc.WorkingSetSize;
}
static double secs(std::chrono::steady_clock::time_point t0) {
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}
struct Found {
    std::vector<uintptr_t> r;
    bool has(const void* p) const { for (uintptr_t x : r) if (x == uintptr_t(p)) return true; return false; }
};

int main() {
    constexpr size_t kMB = 1 << 20, kHotSize = 512 * kMB, kColdSize = 1024 * kMB;
    // Resident: allocated and written, like the game's live heap. Below 8 GB, where the search looks.
    auto alloc = [](size_t n) {
        for (uintptr_t hint = 0x100000000ull; hint < 0x1F0000000ull; hint += 0x10000000ull)
            if (void* p = VirtualAlloc(reinterpret_cast<void*>(hint), n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE)) return static_cast<uint8_t*>(p);
        return static_cast<uint8_t*>(VirtualAlloc(nullptr, n, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
    };
    uint8_t* hot = alloc(kHotSize);
    uint8_t* other = alloc(64 * kMB);
    uint8_t* cold = alloc(kColdSize);  // committed, never touched
    if (!hot || !other || !cold) { printf("VirtualAlloc failed\n"); return 2; }
    printf("memory: hot %p (%zu MB), other %p, cold %p (%zu MB, never touched)\n", hot, kHotSize / kMB, other, cold, kColdSize / kMB);
    memset(hot, 0x11, kHotSize);
    memset(other, 0x22, 64 * kMB);

    uint8_t* a = hot + 300 * kMB + 0x40;      // a record, tier 3
    uint8_t* b = other + 10 * kMB + 0x80;     // a record, tier 5, in another region
    uint8_t* d1 = hot + 100 * kMB;            // look-alike: wrong head
    uint8_t* d2 = hot + 200 * kMB;            // look-alike: second count above the first
    plant(a, heatscan::kTiers[2]);
    plant(b, heatscan::kTiers[4]);
    plant(d1, heatscan::kTiers[2]); at(d1, 0x04) = 7;
    plant(d2, heatscan::kTiers[2]); at(d2, 0xC4) = 7;
    if (!(uintptr_t(a) < heatscan::kScanTo && uintptr_t(b) < heatscan::kScanTo)) printf("note: memory above 8 GB, the search won't reach it\n");

    std::atomic<bool> stop{false};
    auto collect = [](Found& f) { return [&f](uintptr_t r, uint32_t) { f.r.push_back(r); return true; }; };

    printf("== the resident pass over the whole process (as in the game)\n");
    {
        Found f;
        heatscan::Stats st;
        const size_t ws0 = workingSet();
        const auto t0 = std::chrono::steady_clock::now();
        heatscan::search(heatscan::kScanFrom, heatscan::kScanTo, heatscan::Pages::Resident, nullptr, 0, stop, st, collect(f));
        const double s = secs(t0);
        const size_t ws1 = workingSet();
        printf("  searched %llu MB in %.3f s (%.1f GB/s), %llu MB not in memory left out, %d candidate(s), %zu record(s)\n",
               (unsigned long long)(st.searched / kMB), s, st.searched / s / 1e9, (unsigned long long)(st.left / kMB), st.candidates, f.r.size());
        CHECK(f.has(a) && f.has(b), "both records found");
        CHECK(!f.has(d1) && !f.has(d2), "the look-alikes aren't taken");
        CHECK(f.r.size() == 2, "nothing else taken as a record (%zu)", f.r.size());
        CHECK(st.left >= kColdSize, "the untouched gigabyte is left out (%llu MB)", (unsigned long long)(st.left / kMB));
        CHECK(ws1 < ws0 + 64 * kMB, "the process didn't grow reading it (working set %zu -> %zu MB)", ws0 / kMB, ws1 / kMB);
        CHECK(s < 5.0, "well under the 47-87 s of #368 (%.2f s for %llu MB)", s, (unsigned long long)(st.searched / kMB));
    }

    printf("== the region of the last records first, then the rest without it\n");
    {
        heatscan::Range hr{};
        CHECK(heatscan::regionOf(uintptr_t(a), &hr) && hr.from <= uintptr_t(a) && uintptr_t(a) < hr.to, "the region holding record a");
        Found first, rest;
        heatscan::Stats s1, s2;
        const auto t0 = std::chrono::steady_clock::now();
        heatscan::search(hr.from, hr.to, heatscan::Pages::Resident, nullptr, 0, stop, s1, collect(first));
        const double t = secs(t0);
        heatscan::search(heatscan::kScanFrom, heatscan::kScanTo, heatscan::Pages::Resident, &hr, 1, stop, s2, collect(rest));
        printf("  first: %llu MB in %.3f s; the rest: %llu MB\n", (unsigned long long)(s1.searched / kMB), t, (unsigned long long)(s2.searched / kMB));
        CHECK(first.r.size() == 1 && first.has(a), "record a, from its region alone");
        CHECK(rest.has(b) && !rest.has(a), "the rest finds b and doesn't go through a's region again");
    }

    printf("== pages out of the working set: found by the pass over the rest\n");
    {
        SetProcessWorkingSetSize(GetCurrentProcess(), SIZE_T(-1), SIZE_T(-1));  // every page out (to the standby list)
        Found res, deep;
        heatscan::Stats s1, s2;
        heatscan::search(uintptr_t(hot), uintptr_t(hot) + kHotSize, heatscan::Pages::Resident, nullptr, 0, stop, s1, collect(res));
        const auto t0 = std::chrono::steady_clock::now();
        heatscan::search(uintptr_t(hot), uintptr_t(hot) + kHotSize, heatscan::Pages::NotResident, nullptr, 0, stop, s2, collect(deep));
        printf("  resident pass: %llu MB read, %llu MB left out; the rest: %llu MB in %.3f s\n", (unsigned long long)(s1.searched / kMB),
               (unsigned long long)(s1.left / kMB), (unsigned long long)(s2.searched / kMB), secs(t0));
        CHECK(!res.has(a), "trimmed: the resident pass leaves record a's page out");
        CHECK(deep.has(a) && !deep.has(d1), "the pass over the rest finds it");
        CHECK(s1.searched + s2.searched >= kHotSize - kMB && s1.searched + s2.searched <= kHotSize + kMB,
              "between them every page once (%llu MB)", (unsigned long long)((s1.searched + s2.searched) / kMB));
    }

    printf("== the stop flag (Kerosene unloading)\n");
    {
        Found f;
        heatscan::Stats st;
        stop = true;
        const auto t0 = std::chrono::steady_clock::now();
        const bool went = heatscan::search(heatscan::kScanFrom, heatscan::kScanTo, heatscan::Pages::All, nullptr, 0, stop, st, collect(f));
        CHECK(!went && secs(t0) < 0.1 && st.searched == 0, "stops at once");
        stop = false;
    }

    printf("== the cap: onRecord false ends the search\n");
    {
        int n = 0;
        heatscan::Stats st;
        const bool went = heatscan::search(heatscan::kScanFrom, heatscan::kScanTo, heatscan::Pages::Resident, nullptr, 0, stop, st,
                                           [&](uintptr_t, uint32_t) { return ++n < 1; });
        CHECK(!went && n == 1, "one record, then it stops");
    }

    printf("== a write only where the tier is still the one read\n");
    {
        uint32_t tier = 0;
        CHECK(heatscan::isRecord(uintptr_t(a), &tier) && heatscan::tierOf(tier) == 3, "record a: heat level 3");
        CHECK(!heatscan::swap32(uintptr_t(a) + heatscan::kTierOff, heatscan::kTiers[0], 0), "a stale value isn't written over");
        CHECK(heatscan::swap32(uintptr_t(a) + heatscan::kTierOff, tier, 0) && !heatscan::isRecord(uintptr_t(a)), "cleared: no longer a record");
    }

    printf("== the old way, for comparison: every committed page read\n");
    {
        Found f;
        heatscan::Stats st;
        const size_t ws0 = workingSet();
        const auto t0 = std::chrono::steady_clock::now();
        heatscan::search(heatscan::kScanFrom, heatscan::kScanTo, heatscan::Pages::All, nullptr, 0, stop, st, collect(f));
        printf("  read %llu MB in %.3f s; working set %zu -> %zu MB (the untouched gigabyte given RAM)\n",
               (unsigned long long)(st.searched / kMB), secs(t0), ws0 / kMB, workingSet() / kMB);
    }

    printf("\n%s (%d failed)\n", g_fail ? "FAILED" : "all passed", g_fail);
    return g_fail ? 1 : 0;
}
