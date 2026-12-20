#include "../src/drivetrain_tuning_logic.h"
#include "../src/drivetrain_lift_routes.h"
#include "../src/drivetrain_flames.h"
#include <cassert>
#include <cstdio>
using namespace drive;
using namespace drive::tuning;
using namespace drive::exhaust;

int main() {
    unsigned cases=0, issued=0, released=0, flashes=0;
    for (const Clip& clip: clips)
    for (int step: {4,10,16,33,50,80,120,165})
    for (int duration: {200,2600,3500})
    for (bool one: {false,true})
    for (int gear: {-1,0,1})
    for (int stop=0;stop<=13;++stop) {
        Tune t;
        Options opts;
        Input in;
        Command cmd;
        Sound voice;
        PlayingLift playing;
        flames::Settings fx;
        flames::Window w;
        fx.style=flames::Backfire;
        t.duration=duration;
        t.gap=205;
        t.minLoad=100;
        t.chance=0;
        t.minRpm=9000;
        t.burble=gear==1;
        opts.rpmMode=1;
        opts.burblePct=100;
        in.current=in.target=gear;
        in.rpm=in.idle;
        in.hand=gear==0;
        in.brake=gear==-1 ? 1.f : 0.f;
        cmd.neutral=cmd.disengage=gear==0;
        unsigned accepted=0, shots=0;
        uint32_t owner=5;
        for (int elapsed=0;elapsed<=4000;elapsed+=step) {
            in.time=1000+elapsed;
            bool blocked=false,regular=false;
            if (elapsed>=step) switch(stop) {
            case 1: in.gas=.05f;break;
            case 2: in.speed=.35f;break;
            case 3: cmd.stall=true;break;
            case 4: blocked=true;break;
            case 5: cmd.stage=true;break;
            case 6: regular=true;break;
            case 7: owner=0;voice.cancel();break;
            case 8: owner=12;voice.cancel();break;
            case 9: in.time+=250;break;
            case 10: t.style=originalStyle;voice.cancel();break;
            case 11: in.rpm=0;break;
            case 12: break; // repeat button
            case 13: break; // no compatible recording
            }
            const bool press=elapsed==0 || (stop==12 && elapsed==step);
            voice.tick(t,in,cmd,gear,false,regular,press&&one,press&&!one,blocked,&opts);
            assert(press==voice.startingLiftPreview());
            const bool keep=voice.keepLift(t,in);
            if (voice.startingLiftPreview()) w={};
            if (playing.ended(owner,in.time,keep && !voice.startingLiftPreview()))
                playing.finish([&](PlayingLift old) {
                    assert(!playing.token && old.token && old.vehicle==5 && old.engine==8);
                    ++released;
                });
            Ms visible=0;
            if (voice.shot) {
                ++shots;
                assert(!playing.token && voice.preview && voice.note.nativeLift && keep);
                assert(owner==5 && voice.singleLift==one);
                if (stop!=13) {
                    ++accepted;
                    playing={++issued,in.time+clip.ms+25,8,owner};
                    voice.acceptedLift(in.time,clip.ms+25);
                    assert(voice.next>=playing.deadline);
                    if (one) assert(voice.end==playing.deadline);
                    visible=std::min<Ms>(clip.ms,voice.end-in.time);
                } else if (one) voice.cancel();
            }
            bool pulse=w.pulse(fx,in.time,owner,keep,visible);
            if (pulse) {
                assert(keep && accepted && playing.token);
                ++flashes;
            }
            if (press) assert(pulse==(stop!=13));
            if (elapsed && stop>0 && stop<12)
                assert(!playing.token && !voice.preview && !voice.shot && !pulse);
            assert(voice.noise==137); // no effect on future road pulses
        }
        assert(!playing.token && !voice.end && !voice.preview);
        assert(stop==13?accepted==0:accepted>0);
        if (one) assert(shots==(stop==12?2u:1u));
        if (!one && stop==0 && duration==3500 && clip.ms<500) assert(shots>=2);
        ++cases;
    }
    assert(issued==released);
    std::printf("PASS: %u idle previews, %u simulated clips, %u releases, %u flashes, no overlaps or leftovers\n",
                cases,issued,released,flashes);
}
