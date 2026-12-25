// Kerosene - Everyone Ignores You: who is left alone, who is calmed. No game here: tests/ignore_you_test.cpp.
//
// 0.15.0 (#409): the game's "ignore the player" switch only sets a flag on you, and shots still set people off. Before
// anyone reacts to anything the game asks whether their reactions are blocked, or whether passers-by's are this frame: that second
// one is held now, with no shocking events either. Whoever got through (or was already running) is calmed twice a second.
#pragma once

namespace ignoreyou {
// Whether passers-by's reactions are blocked. Ghost Observer switches Everyone Ignores You on by itself, to watch people:
// they keep reacting to each other, unless you had the option on already. Peds Flee From You asks for the opposite.
inline bool block(bool everyone, bool ghostTurnedItOn, bool fleeFromYou) { return everyone && !ghostTurnedItOn && !fleeFromYou; }

struct Ped {
    bool guard = false;     // your bodyguard
    bool cop = false;
    bool street = false;    // a passer-by: not a mission's or a scene's character
    bool fighting = false;  // in combat with you
    bool fleeing = false;   // from anything
};
enum class Calm { No, Fight, Flight };
// blocked: block() above. Otherwise only fights with you are stopped, only the police's for Police Ignore You alone.
inline Calm calm(const Ped& q, bool everyone, bool blocked) {
    if (q.guard || (!everyone && !q.cop)) return Calm::No;
    if (q.fighting) return Calm::Fight;
    return blocked && q.street && q.fleeing ? Calm::Flight : Calm::No;  // a mission may need its own to run
}
}  // namespace ignoreyou
