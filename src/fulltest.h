// Kerosene - the 64-piece test (fulltest.cpp): Settings > Diagnostics > Test: 64 Pieces, or lab.run's "full64". Lab builds
// (build.bat lab) and the simulator only: in a player's build on(), keeps() and holds() are false, and nothing else of it is there.
#pragma once
#include "kerosene.h"

#if defined(KEROSENE_LAB) || !defined(_WIN32)
#define KEROSENE_FULLTEST 1
#endif

namespace fulltest {
#ifdef KEROSENE_FULLTEST
void start();            // any fiber: it begins with the next frame, or says why it can't
void tick(double now);   // UI fiber, every frame
void drawHud();
std::string status();    // "step 9 of 21", "" when none runs
bool on();               // one runs, or what it changed isn't back yet
bool keeps(int w);       // lead w (1 Jason, 0 Lucia) wears the test's pieces: nothing of theirs is written for the save
bool holds();            // the game's saves wait for it
#ifndef _WIN32
void testReload();       // the simulator: this copy of Kerosene forgets the test, as a new one knows nothing of it
bool testResult(int* passed, int* failed, int* skipped);  // the last one's: everything was back
#endif

// wardrobe.cpp's side.
struct Choice { uint32_t item = 0; bool tattoo = false; std::vector<uint32_t> parts; uint32_t slot = 0; };  // parts: the categories it may go in, or (a tattoo) that it isn't worn with; slot: a tattoo's own
std::vector<Choice> choices(const Ped& p);  // worker: tattoos and accessories of the catalog that fit p, the kinds mixed
int wear(const Ped& p, const std::vector<metaped::PieceKey>& keys, std::vector<uint32_t>* missing, std::vector<uint32_t>* noRoom);  // worker: by key
void backOn(const metaped::Worn& piece);    // Wearing Now > an Off row
bool nothingOff(int w);                     // Take Off Everything and Wearing Now keep nothing for lead w: an outfit would forget it
bool ownOutfit(const Ped& p, uint32_t character, uint32_t held, std::string* how);  // worker: the outfits the game keeps for a lead, held too, written from p
void keepState(const Ped& p, bool back);    // what Kerosene remembers of p's pieces: kept, and as it was again
#else
constexpr bool on() { return false; }
constexpr bool keeps(int) { return false; }
constexpr bool holds() { return false; }
#endif
}  // namespace fulltest
#ifdef KEROSENE_FULLTEST
namespace failsafe { bool saveRuns(); }  // the game is writing a save now
// wardrobe.cpp's own entries for the lab and the simulator: what the rows call
namespace wardrobe {
void testPutBack();
void testStoryLook(int index);
}
#endif
