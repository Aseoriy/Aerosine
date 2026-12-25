// Everyone Ignores You: whose reactions are blocked and who is calmed (0.15.0, #409, src/ignore_you.h).
#include "../src/ignore_you.h"

#include <cstdio>

int main() {
    using namespace ignoreyou;
    int failed = 0;
    auto check = [&](bool ok, const char* what) {
        printf("%s %s\n", ok ? "ok  " : "FAIL", what);
        failed += !ok;
    };
    check(block(true, false, false), "#409: Everyone Ignores You on: passers-by's reactions are blocked");
    check(!block(false, false, false), "off: nothing is blocked");
    check(!block(true, true, false), "Ghost Observer turned it on: people still react to each other");
    check(!block(true, false, true), "Peds Flee From You on too: they still run");
    check(!block(false, true, false), "off during Ghost Observer: nothing is blocked");

    Ped passer; passer.street = true;
    check(calm(passer, true, true) == Calm::No, "someone walking by is left alone");
    passer.fleeing = true;
    check(calm(passer, true, true) == Calm::Flight, "#409: a passer-by running away is calmed");
    check(calm(passer, true, false) == Calm::No, "in Ghost Observer they may run");
    check(calm(passer, false, false) == Calm::No, "Police Ignore You alone: a passer-by may run");
    passer.fighting = true;
    check(calm(passer, true, true) == Calm::Fight, "#207: one fighting you is stopped");
    check(calm(passer, true, false) == Calm::Fight, "#207: in Ghost Observer too");
    check(calm(passer, false, false) == Calm::No, "Police Ignore You alone: only the police are stopped");

    Ped cop; cop.cop = cop.fighting = true;
    check(calm(cop, false, false) == Calm::Fight, "Police Ignore You: police fighting you are stopped");
    check(calm(cop, true, true) == Calm::Fight, "Everyone Ignores You: police too");

    Ped mission; mission.fleeing = true;
    check(calm(mission, true, true) == Calm::No, "a mission's character running away isn't touched");
    mission.fighting = true;
    check(calm(mission, true, true) == Calm::Fight, "one fighting you is stopped, as before");

    Ped guard; guard.guard = guard.street = guard.fighting = guard.fleeing = true;
    check(calm(guard, true, true) == Calm::No, "your bodyguards are never touched");
    printf("%s\n", failed ? "FAILED" : "all passed");
    return failed ? 1 : 0;
}
