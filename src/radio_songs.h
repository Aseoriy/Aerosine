// Kerosene - plays the songs of KERO Radio and of the radio stations that addons add (0.15.0). The station itself is ViceHook's (radioStationAdd), and
// ViceHook could play its songs too. But ViceHook (0.31.0) stops one that's picked on the radio wheel within 0.05 s: it takes a value
// that the game only sets while it switches (the radio's byte 0x3D8) for "the radio is on". Seen in game 2026-12-24: on a station of the
// game's own that plays, 0x3D8 is 0 and 0x3D7 is 1; 0x3D7 is 0 once the radio is off. ViceHook also keeps each song in memory after it has played, and tries
// files that aren't songs again without end.
//
// The script's fiber only, but remove (also while ViceHook unloads Kerosene). Nothing here waits.
#pragma once
#include <cstdint>
#include <string>

namespace songs {
bool can();                                              // can it be done here? Else ViceHook has to play them
void add(uint32_t station, const std::wstring& folder);  // reads which songs are there. The same station again: anew
void reread(uint32_t station, const std::wstring& folder);  // the songs there now. The one that plays goes on, if it's still there
void own(uint32_t station, float level, bool shuffle);     // for this one station: its own loudness instead of everybody's, and its order
int count(uint32_t station);
uint64_t look(const std::wstring& folder);                 // another number when a song in it is another. 0: none
void remove(uint32_t station);                           // one that plays stops
bool any();
void tick(double now);                                   // each frame
void loudness(float level);                              // 0 to 1
bool isSong(const wchar_t* file);                        // by its extension, the ones ViceHook plays
}  // namespace songs
