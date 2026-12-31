// Kerosene - what the game was asked to load and hasn't been told to let go of (clothing pieces and whole looks), 0.15.5.
//
// The game keeps a piece or a look loaded for as long as one request for it hasn't been taken back, worn or not, and it
// has room for 1,300 of them, its own peds' included. With none free, the next request stops the game. Kerosene never
// took one back, so about a thousand different pieces in one session crashed it (found and fixed by Infiexe, #551;
// research/wardrobe/NOTES.md, "requests are kept"). Every request adds one, also for something that's in already, so they
// are counted here and taken back as often as they were made:
//   a piece   kKeep seconds after the last request for it. What a ped wears the game holds by itself.
//   a look    holds the NPC kit its pieces are defined in, so one request is kept for as long as there's plenty of room.
//             When it gets tight, the looks no ped wears are let go, the one asked for longest ago first.
// No game calls in here, so tests/piece_asks_test.cpp runs it against a store of its own.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace asks {

constexpr double kKeep = 20.0;      // seconds after the last request: longer than any wait for a piece to load and go on
constexpr int kRoomLeft = 128;      // free places left for the game itself: with fewer, nothing new is asked for
constexpr int kRoomTight = 500;     // fewer free places than this: looks no ped wears are let go
constexpr int kLookRepeats = 8;     // a look asked for again and again (a pinned kit, every 3 s): back to one request at this many

struct Key {
    uint64_t lo = 0;
    uint32_t hi = 0;
    bool operator==(const Key& o) const { return lo == o.lo && hi == o.hi; }
    bool piece() const { return (hi & 0xF) == 1; }  // the key's type: 1 a piece, 4 a whole look
};

class Ledger {
public:
    void asked(const Key& k, double now) {
        for (Ask& a : asks_)
            if (a.key == k) { ++a.n; a.last = now; return; }
        asks_.push_back({k, 1, now});
    }
    bool holds(const Key& k) const {
        for (const Ask& a : asks_) if (a.key == k) return true;
        return false;
    }
    size_t size() const { return asks_.size(); }

    // release(key) takes one request back. room() is how many free places the game has (-1: can't be read), only asked
    // when there's a look that could go. worn(key): a look a ped has on. How many looks were let go: one at most, so the
    // game has made the room before the next one is decided on.
    template <class Release, class Room, class Worn>
    int tick(double now, Release release, Room room, Worn worn) {
        size_t oldest = asks_.size();
        for (size_t i = 0; i < asks_.size();) {
            const Ask a = asks_[i];
            const bool old = now - a.last >= kKeep;
            if (a.key.piece() && old) {
                asks_.erase(asks_.begin() + std::ptrdiff_t(i));
                for (int n = 0; n < a.n && release(a.key); ++n) {}
                continue;
            }
            if (!a.key.piece()) {
                if (a.n >= kLookRepeats || (old && a.n > 1)) {
                    asks_[i].n = 1;
                    for (int n = 1; n < a.n && release(a.key); ++n) {}
                }
                if (old && (oldest >= asks_.size() || a.last < asks_[oldest].last) && !worn(a.key)) oldest = i;
            }
            ++i;
        }
        if (oldest >= asks_.size()) return 0;
        const int free = room();
        if (free < 0 || free >= kRoomTight) return 0;
        const Ask a = asks_[oldest];
        asks_.erase(asks_.begin() + std::ptrdiff_t(oldest));
        for (int n = 0; n < a.n && release(a.key); ++n) {}
        return 1;
    }

private:
    struct Ask { Key key; int n; double last; };
    std::vector<Ask> asks_;
};

}  // namespace asks
