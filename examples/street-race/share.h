// The race and other mods: events they can hear, functions they can call, and prize money from another addon.
//
//   Events:    streetrace.started {"track":"Beach Loop","gates":11}     streetrace.gate {"gate":3,"seconds":41.20}
//              streetrace.finished {"track":"Beach Loop","seconds":108.42,"medal":"gold","record":true}     streetrace.stopped {}
//   Services:  streetrace.start {"track":"Beach Loop"} (or a number, from 1)    streetrace.stop {}    streetrace.status {}
#pragma once
namespace share {
void start();
void tick();
void started(const char* track, int gates);
void gate(int number, double seconds);
void finished(const char* track, double seconds, int medal, bool record);
void stopped();
int prize(int dollars);  // what was paid: 0 without the Wallet addon
}  // namespace share
