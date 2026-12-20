#include "../src/drivetrain_tuning_logic.h"
#include "../src/drivetrain_lift_routes.h"
#include <cassert>
#include <cstdio>
using namespace drive;
using namespace drive::tuning;

struct TestCar {
    Tune t;
    Options o;
    Sound v;
    Input x;
    Command y;
    int step = 10, gear = 3;
    bool shift = false, regular = false, blocked = false;
    TestCar() {
        t.style = nativeLiftStyle;
        t.burble = t.coastBurble = true;
        o.rpmMode = 1;
        o.burblePct = 65;
        x.speed = x.forward = 28;
        x.redline = 8000;
        x.current = x.target = gear;
        x.rpm = 6000;
        x.gas = .8f;
    }
    void frame(bool one = false, bool sequence = false) {
        x.time += step;
        v.tick(t, x, y, gear, shift, regular, one, sequence, blocked, &o);
        if (rumbleStyle(t.style)) {
            if (v.shot) {
                assert(v.note.nativeLift && v.note.db <= 0.f);
                assert(v.note.intensity >= .01f && v.note.intensity <= 1.f);
            }
        } else if (v.shot) assert(!v.note.nativeLift);
    }
    void lift() {
        for (int i=0; i<550; i+=step) {frame(); assert(!v.shot);}
        x.gas = 0;
        frame();
        assert(!v.shot);
    }
};

int main() {
    int cases = 0;
    unsigned long long events = 0;
    for (int dt : {4,8,12,16,22,33,50,80,100,120,165}) for (int gap : {60,105,205,400})
    for (int jitter : {0,45,75}) for (int duration : {200,1250,2500,3500})
    for (float line : {4500.f,8000.f,14500.f}) for (int mode : {0,1}) for (int offset : {-1,0,1}) {
        TestCar a;
        a.step = dt; a.t.gap = gap; a.t.jitter = jitter; a.t.duration = duration;
        a.x.redline = line; a.o.rpmMode = mode; a.t.minRpm = 3100;
        a.x.rpm = float(overrunMinimum(a.o,a.t,a.x) + offset);
        a.lift();
        const auto start = a.x.time;
        Ms last = start;
        float volume = 1;
        int n = 0;
        while (a.x.time < start+duration+400) {
            a.frame();
            if (!a.v.shot) continue;
            assert(offset>=0 && a.x.time-start < Ms(duration));
            assert(a.x.time-last >= 65 && a.v.note.intensity<=volume);
            last = a.x.time;
            volume = a.v.note.intensity;
            ++n; ++events;
        }
        if (offset<0) assert(n==0);
        else if (n==0) {
            std::printf("No request with duration=%d, frame=%d, interval=%d\n",duration,dt,gap);
            return 1;
        }
        assert(!a.v.end);
        ++cases;
    }
    for (int what = 0; what < 19; ++what) {
        TestCar a;
        a.lift();
        for (int i = 0; i<11; ++i) a.frame();
        assert(a.v.end && a.v.next > a.x.time);
        switch (what) {
        case 0: a.x.gas=.05f; break;
        case 1: a.x.brake=.25f; break;
        case 2: a.x.rpm=5000.f; break;
        case 3: a.gear=2; break;
        case 4: a.shift=true; break;
        case 5: a.regular=true; break;
        case 6: a.blocked=true; break;
        case 7: a.y.stage=true; break;
        case 8: a.y.launched=true; break;
        case 9: a.y.assisting=true; break;
        case 10: a.x.time+=400; break;
        case 11: a.gear=-1; break;
        case 12: a.x.clutch=true; break;
        case 13: a.x.hand=true; break;
        case 14: a.x.side=32; break;
        case 15: a.y.stall=true; break;
        case 16: a.t.burble=false; break;
        case 17: a.y.disengage=true; break;
        case 18: a.x.speed=0; break;
        }
        for (int i=0;i<80;i++){a.frame();assert(!a.v.shot && !a.v.end);}
    }
    assert(Tune{}.style==nativeLiftStyle);
    assert(storedStyle(originalStyle)==0 && storedStyle(nativeLiftStyle)==6);
    for (int saved=0;saved<=6;++saved)
        assert(menuStyle(saved)==(saved==0?originalStyle:nativeLiftStyle));
    for (int style:{originalStyle,nativeLiftStyle}) {
        TestCar a;
        a.t.style=style;
        a.x.speed=a.x.forward=a.x.gas=0;
        a.x.rpm=a.x.idle;
        a.frame(true);
        assert(a.v.shot);
        assert(a.v.startingLiftPreview()==rumbleStyle(style));
        if (rumbleStyle(style)) assert(a.v.singleLift && a.v.keepLift(a.t,a.x));
        else assert(a.v.note.intensity==1 && a.v.note.db==0);
        a.frame(false,true);
        assert(a.v.preview && a.v.end && !a.v.singleLift);
        assert(a.v.startingLiftPreview()==rumbleStyle(style));
        for(int i=0;i<45;i++) a.frame();
        a.x.speed=3; a.frame(); assert(!a.v.end && !a.v.shot);
    }
    int drops=0;
    for(int style:{originalStyle,nativeLiftStyle})
    for(int dt: {5,16,33,55,80}) for(int reason=0;reason<=14;++reason) {
        TestCar a;
        a.step=dt; a.t.style=style; a.x.gas=0; a.x.rpm=4000;
        a.frame(); a.frame();
        a.gear=2; a.x.target=2;
        a.frame(); assert(!a.v.shot);
        a.x.current=2;
        switch(reason){
            case 1: a.t.coastBurble=false; break;
            case 2: a.t.burble=false; break;
            case 3: a.x.gas=.12f; break;
            case 4: a.x.brake=.35f; break;
            case 5: a.x.clutch=true; break;
            case 6: a.x.current=3; break;
            case 7: a.gear=a.x.current=a.x.target=4;break;
            case 8: a.x.forward=-10;break;
            case 9: a.blocked=true;break;
            case 10: a.x.time+=500;break;
            case 11: a.y.neutral=true;break;
            case 12: a.y.stage=true;break;
            case 13: a.regular=true;break;
            case 14: a.x.hand=true;break;
        }
        a.frame();
        assert(!a.v.shot);
        a.x.rpm=5900;
        int starts=0, fired=0;
        for(int i=0;i<800;i+=dt){
            const auto prior=a.v.begin;
            a.frame();
            starts+=a.v.begin!=prior;
            fired+=a.v.shot;
        }
        const bool ok=rumbleStyle(style) && reason==0;
        assert(starts==int(ok) && (fired>0)==ok);
        ++drops;
    }
    for(unsigned i=0;i<exhaust::count;++i) {
        const auto& r=exhaust::liftRoutes[i];
        const auto* matched=exhaust::match(exhaust::voiceId(r.source),1u<<i);
        assert(matched==&exhaust::routes[i]);
        assert(!exhaust::match(exhaust::voiceId(r.source),~(1u<<i)));
        for(unsigned c=0;c<r.count;++c){
            const auto& clip=exhaust::clips[r.first+c];
            assert(clip.id!=matched->pair && clip.hash!=matched->pairHash && clip.ms>0 && clip.ms<=3500);
        }
    }
    assert(!Note{}.nativeLift);
    std::printf("PASS: %d lifts, %llu requests, 19 cancellation tests, 2 preview profiles, %d downshift cases and %u routes\n",
                cases,events,drops,exhaust::count);
}
