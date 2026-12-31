// Kerosene - NPC Clothing: who takes its hooks out when Kerosene is unloaded (npcclothes.cpp). The unload handler does it while the
// menu's own thread is gone already, else that thread on its way out: one of them, always, and never both. Only then can the next copy
// start. The DLL's own end isn't waited for: ViceHook can keep an old copy in memory for good, and that end then never comes.
// 0.15.6 (#637): with two copies in the game the one that only waits leaves too, and may come back when the other one is gone.
#pragma once
#include <atomic>

struct Leaving {
    std::atomic<bool> stop{false};
    bool asked() { unloaded = true; return aside(); }                    // the unload handler; true: take them out now
    bool aside() { stop = true; return ended && !gone.exchange(true); }  // another copy has the game; true: the same
    bool over() { ended = true; return stop && !gone.exchange(true); }   // the thread has put in all it will; true: the same
    bool left() const { return gone; }
    bool back() {  // after aside() and left(), from the one that starts the next thread; false: it's being unloaded
        ended = gone = false;
        stop = false;
        if (unloaded) stop = true;  // asked meanwhile
        return !stop;
    }

private:
    std::atomic<bool> ended{false}, gone{false}, unloaded{false};
};
