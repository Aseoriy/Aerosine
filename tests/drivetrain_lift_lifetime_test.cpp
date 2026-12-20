#include "../src/drivetrain_tuning_logic.h"
#include "../src/drivetrain_lift_routes.h"
#include <cassert>
#include <cstdio>
using namespace drive;
using namespace drive::tuning;
using namespace drive::exhaust;
int main() {
    int cases=0, issued=0, stopped=0;
    for (const Clip& clip: clips) for (int step: {4,9,16,24,33,50,80,100,160})
    for (int reason=0;reason<=14;++reason) for(int after: {1,105,400,1700,3600}) {
        Input in; Command cmd; Tune t; Options opt; Sound voice; PlayingLift playing;
        in.current=in.target=3; in.speed=in.forward=25; in.gas=.8f; in.rpm=5700;
        t.burble=true; t.style=nativeLiftStyle; t.duration=3500; t.gap=60; t.jitter=75;
        uint32_t owner=66;
        uint64_t first=0,live=0;
        bool blocked=false;
        for(int elapsed=0;elapsed<6500;elapsed+=step){
            in.time=1000+elapsed;
            if(elapsed>=700) in.gas=0;
            bool trigger=first && in.time>=first+after;
            if (trigger) switch(reason) {
            case 0:in.speed=in.forward=0;break;
            case 1:in.gas=.15f;break;
            case 2:in.brake=.50f;break;
            case 3:in.hand=true;break;
            case 4:t.burble=false;break;
            case 5:in.rpm=1000;break;
            case 6:in.clutch=true;break;
            case 7:cmd.stage=true;break;
            case 8:cmd.neutral=cmd.disengage=true;break;
            case 9:blocked=true;break;
            case 10:voice.cancel();t.style=0;break;
            case 11:owner=77;voice.cancel();break;
            case 12:owner=0;voice.cancel();break;
            case 13:cmd.stall=true;break;
            case 14:break; // natural expiry
            }
            voice.tick(t,in,cmd,3,false,false,false,false,blocked,&opt);
            auto stop=[&](PlayingLift old) {
                assert(live && old.token==live && old.vehicle==66 && old.engine==789);
                assert(!playing.token); live=0; ++stopped;
            };
            const bool keep=voice.keepLift(t,in);
            if(playing.ended(owner,in.time,keep)) playing.finish(stop);
            if(voice.shot && voice.note.nativeLift){
                assert(!live && keep && owner==66 && !playing.token);
                if(!first) first=in.time;
                live=++issued;
                playing={live,in.time+clip.ms+25,789,owner};
                voice.acceptedLift(in.time,clip.ms+25);
            }
            if (trigger && reason!=14) assert(!live);
            if (!live) playing.finish(stop); // no duplicate stop on a free slot
        }
        assert(first && !playing.token && !live);
        ++cases;
    }
    assert(issued==stopped);
    std::printf("PASS: %d cases, %d mock voices, %d releases, 0 overlaps, 0 outstanding\n",cases,issued,stopped);
}
