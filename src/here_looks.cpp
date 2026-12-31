// Kerosene - Tattoo Anywhere: buying a tattoo over another one. The game does that in two steps: it takes the old one off, then puts on a
// look made of two copies, your clothes and the tile's own copy of your body with the new tattoo. In between the menu builds its tiles
// again and releases their copies, the one the second step is waiting for among them: what went on was the clothes alone, without a head,
// a body, hair or tattoos, and that was what the game wrote into your record too.
// So for a moment after your look was written into the record (the end of the first step) a released copy is kept, and goes a few
// seconds later. One replacement leaves about 24 of them, so a few in a row fill the room there is: then the oldest ones go early, never
// one the second step may still need (a full list once let the new ones go instead: no head and no body again after the third in 6 seconds).
// Game build 1.0.2.1 only (nhook checks the handlers' first bytes).
#include "here.h"

#if defined(_WIN32) && defined(_MSC_VER)
#include <algorithm>
#include <array>
#include <atomic>
#include <mutex>
#include <vector>

namespace nativeWardrobe {
namespace {
constexpr uint32_t kReleaseRva = 0x3E8EE50u;   // _RELEASE_OUTFIT_COLLECTION(collection)
constexpr uint32_t kToRecordRva = 0x3E83650u;  // _COPY_OUTFIT_COLLECTION_TO_PERSCHAR_OUTFIT(character, collection, which)
constexpr uint64_t kReleaseNative = 0x8D7FC24751107432ull;
constexpr uint64_t kOpenMs = 1500, kKeepMs = 6000;  // and at least kOpenFrames: a long hitch is one frame. The second step used its copy 0.6 s after the first one's end
constexpr uint32_t kOpenFrames = 60;
constexpr size_t kMost = 72;                        // kept at once: about three replacements
// The game has 192 places for collections (about 70 taken in the open world, a menu's tiles about 14 more) and hands out none when they're full.
constexpr uint32_t kPlacesRva = 0x78A34D4u, kFirstRva = 0x78A34D8u;  // how many, and the first of them (0x80 each: +7A taken, +7E still going)
constexpr uint32_t kPlaces = 192;
constexpr int kRoom = 32;  // left free for the menu's next tiles
using nhook::Call;
struct Kept { int handle; uint64_t since; };
void (*g_release)(void*) = nullptr;
void (*g_toRecord)(void*) = nullptr;
std::mutex g_lock;  // the game's scripts run on several threads
std::vector<Kept> g_kept;
std::atomic<uint64_t> g_until{0};
std::atomic<uint32_t> g_frame{0}, g_frameUntil{0};
bool between(uint64_t now) { return now < g_until || int32_t(g_frameUntil - g_frame) > 0; }  // the two steps of a replacement
std::atomic<int> g_early{0};  // the oldest ones released before their time since the last line
bool g_on = false;
thread_local bool t_ours = false;  // a kept copy that goes now: through the hook too, but not kept again

// How many places the game has left; kPlaces if that can't be told.
int placesLeft() {
    const auto image = reinterpret_cast<uintptr_t>(getGameBase());
    if (!image || read<uint32_t>(image + kPlacesRva) != kPlaces) return int(kPlaces);
    using Table = std::array<std::array<uint8_t, 0x80>, kPlaces>;
    static Table s_table;  // (under g_lock)
    if (!ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(image + kFirstRva), &s_table, sizeof s_table, nullptr)) return int(kPlaces);
    int left = 0;
    for (const auto& place : s_table) left += !place[0x7A] && !place[0x7E] ? 1 : 0;
    return left;
}
void letGo(const Call& like, int handle) {
    uint64_t arg = uint32_t(handle);
    Call one = like;
    one.args = &arg;
    g_release(&one);
}
void toRecordStub(void* c) {
    g_toRecord(c);
    g_until = GetTickCount64() + kOpenMs;
    g_frameUntil = g_frame + kOpenFrames;
}
void releaseStub(void* c) {
    const auto* call = static_cast<const Call*>(c);
    const uint64_t now = GetTickCount64();
    if (!t_ours && between(now) && call && call->args && call->count == 1) {
        const int handle = int(uint32_t(call->args[0]));
        std::vector<int> early;
        std::unique_lock<std::mutex> l(g_lock);
        const bool again = std::any_of(g_kept.begin(), g_kept.end(), [handle](const Kept& k) { return k.handle == handle; });
        if (again) return;
        if (handle != -1) {
            const int left = placesLeft();
            while (!g_kept.empty() && now - g_kept.front().since > kOpenMs && (g_kept.size() >= kMost || left + int(early.size()) < kRoom)) {
                early.push_back(g_kept.front().handle);
                g_kept.erase(g_kept.begin());
            }
            g_kept.push_back({handle, now});
            l.unlock();
            for (const int h : early) letGo(*call, h);
            g_early += int(early.size());
            return;
        }
    }
    g_release(c);
}
void unhook() {
    nhook::detach(kReleaseRva);
    nhook::detach(kToRecordRva);
}
void releaseAll(const std::vector<int>& handles) {
    t_ours = true;
    for (const int h : handles) vh::invoke<void>(kReleaseNative, h);
    t_ours = false;
}
}  // namespace
bool looksBetween() { return g_on && between(GetTickCount64()); }
bool looksReady() {
    if (!g_on) g_on = nhook::attach(kReleaseRva, releaseStub, &g_release) && nhook::attach(kToRecordRva, toRecordStub, &g_toRecord);
    if (!g_on) unhook();
    return g_on;
}
void looksUnload() {  // the game has 192 places for them all: none stays taken for a copy of Kerosene that's gone
    if (!g_on) return;
    std::vector<int> all;
    {
        std::lock_guard<std::mutex> l(g_lock);
        for (const Kept& k : g_kept) all.push_back(k.handle);
        g_kept.clear();
        g_until = 0;
        g_frameUntil = g_frame.load();
    }
    releaseAll(all);
    unhook();
    g_on = false;
}

// Every frame: `session` while Tattoo Anywhere runs. The hooks stay until the last kept copy is released.
void looksTick(bool session) {
    if (session && !g_on && !looksReady()) {  // (a menu a reload left open: hereStart opens none without)
        static bool s_said = false;
        if (!s_said) {
            s_said = true;
            util::log("%s", "Tattoo Anywhere: the copies of your look can't be kept now: don't put a tattoo over another one");
            util::notify("%s", i18n::tr("Tattoo Anywhere: don't put a tattoo over another one now. Close the menu and open it again first").c_str());
        }
    }
    if (!g_on) return;
    ++g_frame;
    const uint64_t now = GetTickCount64();
    std::vector<int> due;
    bool empty;
    {
        std::lock_guard<std::mutex> l(g_lock);
        for (auto it = g_kept.begin(); it != g_kept.end();)
            if (now - it->since > kKeepMs && !between(now)) { due.push_back(it->handle); it = g_kept.erase(it); }
            else ++it;
        empty = g_kept.empty();
    }
    if (empty || !due.empty())
        if (const int early = g_early.exchange(0)) util::log("Tattoo Anywhere: %d copies of your look released early: several tattoos in a row", early);
    if (!due.empty()) {
        // (g_until stays: the next purchase may be between its two steps right now)
        releaseAll(due);
        util::log("Tattoo Anywhere: %zu copies of your look released", due.size());
    }
    if (!session && empty && !between(now)) {
        unhook();
        g_on = false;
    }
}
}  // namespace nativeWardrobe
#endif
