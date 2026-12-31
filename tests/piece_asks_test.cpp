// The clothing pieces and looks Kerosene asks the game for are given back (src/piece_asks.h, #551).
// The game here is the store as it is in 1.0.2.1: 1,300 places, one per piece or look; a request adds one hold on it,
// taking it back removes one, a ped holds what it wears, and a request with no place free stops the game.
// MSVC: cl /nologo /std:c++17 /EHsc /W4 /WX tests\piece_asks_test.cpp /Fe:build\piece_asks_test.exe
// g++:  g++ -std=c++17 -Wall -Wextra -Werror tests/piece_asks_test.cpp -o build/piece_asks_test
#include "../src/piece_asks.h"
#include <cstdio>
#include <map>
#include <set>
#include <utility>

static int g_pass = 0, g_fail = 0;
static void check(bool ok, const char* what) {
    ok ? ++g_pass : ++g_fail;
    if (!ok) std::printf("FAILED: %s\n", what);
}

using Id = std::pair<uint64_t, uint32_t>;
struct Game {
    int fit = 1300, own = 200;  // own: the game's own peds'
    std::map<Id, int> holds;
    std::set<Id> worn;
    bool crashed = false;
    int tooMany = 0;  // taken back more often than asked for
    int used() const {
        int n = own + int(holds.size());
        for (const Id& w : worn) n += !holds.count(w);
        return n;
    }
    int room() const { return fit - used(); }
    bool in(const Id& i) const { return holds.count(i) || worn.count(i); }
    void request(const Id& i) {
        if (!in(i) && room() <= 0) { crashed = true; return; }
        ++holds[i];
    }
    void release(const Id& i) {
        const auto it = holds.find(i);
        if (it == holds.end()) { ++tooMany; return; }
        if (!--it->second) holds.erase(it);
    }
};
static asks::Key piece(uint32_t n) { return {0x44E21C9000000000ull | n, 0xFF0F0401u}; }
static asks::Key look(uint32_t n) { return {0x1111111100000000ull | n, 0xFF030404u}; }
static Id id(const asks::Key& k) { return {k.lo, k.hi}; }

struct Rig {
    Game game;
    asks::Ledger ledger;
    bool giveBack = true;  // false: up to 0.15.0
    bool guard = true;
    double now = 0;
    int refused = 0;
    bool ask(const asks::Key& k) {
        if (guard && game.room() < asks::kRoomLeft && !ledger.holds(k) && !game.in(id(k))) { ++refused; return false; }
        game.request(id(k));
        ledger.asked(k, now);
        return true;
    }
    int tick() {
        if (!giveBack) return 0;
        return ledger.tick(now, [&](const asks::Key& k) { game.release(id(k)); return true; }, [&] { return game.room(); },
                           [&](const asks::Key& k) { return game.worn.count(id(k)) != 0; });
    }
    void run(double seconds) { for (double t = 0; t < seconds; t += 0.5) now += 0.5, tick(); }
};

int main() {
    {   // 3,000 different pieces, one every 2 seconds, each asked for twice and worn until the next one
        for (int fixed = 0; fixed < 2; ++fixed) {
            Rig r;
            r.giveBack = r.guard = fixed != 0;
            int most = 0, on = 0;
            for (uint32_t i = 1; i <= 3000 && !r.game.crashed; ++i, ++on) {
                r.ask(piece(i)), r.ask(piece(i));
                r.game.worn = {id(piece(i))};
                r.run(2);
                if (r.game.used() > most) most = r.game.used();
            }
            if (!fixed) check(r.game.crashed && on > 1000 && on < 1200, "up to 0.15.0: the game stops after about 1,100 pieces");
            else {
                check(!r.game.crashed && on == 3000 && !r.refused && most < 230, "3,000 pieces: none refused, and only the last few are held");
                r.run(30);
                check(r.game.holds.empty() && r.game.worn.size() == 1 && !r.game.tooMany && !r.ledger.size(), "every request given back exactly as often as it was made; what's worn stays");
            }
        }
    }
    {   // held long enough to load and go on, counted from the last request
        Rig r;
        r.ask(piece(1));
        r.run(15);
        r.ask(piece(1));
        r.run(19);
        check(r.game.holds[id(piece(1))] == 2, "a piece asked for again is held on from then");
        r.run(2);
        check(!r.game.in(id(piece(1))), "and given back 20 s after the last request");
    }
    {   // the guard: pieces faster than they can be given back, in a crowded place
        Rig r;
        r.game.own = 700;
        for (uint32_t i = 1; i <= 2000; ++i) r.ask(piece(i));
        check(!r.game.crashed && r.refused > 0 && r.game.room() == asks::kRoomLeft - 1, "2,000 at once: refused while the game is nearly full, no crash");
        check(r.ask(piece(1)), "one it holds already can still be asked for");
        r.run(21);
        check(r.ask(piece(5000)), "and there's room again 20 s later");
    }
    {   // whole looks (Wear Their Look, Character Looks)
        for (int fixed = 0; fixed < 2; ++fixed) {
            Rig r;
            r.giveBack = r.guard = fixed != 0;
            int on = 0;
            for (uint32_t i = 1; i <= 2500 && !r.game.crashed; ++i, ++on) {
                r.ask(look(i));
                r.game.worn = {id(look(1)), id(look(i))};  // someone keeps the first one on
                r.run(3);
            }
            if (!fixed) check(r.game.crashed, "up to 0.15.0: looks fill the game up too");
            else check(!r.game.crashed && on == 2500 && !r.refused && r.game.holds.count(id(look(1))) && r.game.room() >= asks::kRoomTight - 10,
                       "2,500 looks: the ones nobody wears are let go in time, a worn one never is");
        }
    }
    {   // with plenty of room a look stays: the pieces of its kit need it
        Rig r;
        r.ask(look(1)), r.ask(look(1));
        r.run(600);
        check(r.game.holds[id(look(1))] == 1, "a look stays held while there's room, by one request");
    }
    {   // a pinned kit: asked for every 3 s for hours, also with the game nearly full
        Rig r;
        r.game.own = 1100;
        r.ask(look(1));
        bool kept = true;
        for (int i = 0; i < 2400; ++i) r.ask(look(1)), r.run(3), kept = kept && r.game.in(id(look(1)));
        check(kept && r.game.holds[id(look(1))] <= asks::kLookRepeats, "a pinned kit is never let go, and its requests don't pile up");
        r.run(30);
        check(!r.game.in(id(look(1))) && !r.game.tooMany, "it goes once it isn't pinned any more and room is tight");
    }
    {   // room that can't be read: pieces are given back all the same, looks stay
        asks::Ledger l;
        int back = 0, unknown = -1;
        l.asked(piece(1), 0), l.asked(look(1), 0);
        const int gone = l.tick(100, [&](const asks::Key&) { return ++back > 0; }, [&] { return unknown; }, [](const asks::Key&) { return false; });
        check(!gone && back == 1 && l.size() == 1, "room unknown: pieces go back, looks stay");
    }
    std::printf("piece asks: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
