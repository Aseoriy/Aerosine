#include "../src/drivetrain_tuning_logic.h"
#include <cstdio>
#include <cassert>
using namespace drive;
int main(){
    for(int mode=0;mode<=1;++mode) {
        Options c; c.mode=mode; c.enabled=true; c.cut=false; c.fast=true; c.creep=0;
        Box b; tuning::SelectorControl box; tuning::Ratios rs{}; tuning::Tune t{};
        Input x; x.gas=1; x.speed=x.forward=27; x.current=x.target=3; x.rpm=4800; x.redline=8000;
        x.acceleratorHeld=true;
        b.start(c,x);
        int syncs=0,opens=0,overridePedal=0,rev=0;
        for(int i=1;i<=600;++i) {
            x.time=i*16;
            auto y=box.tick(b,c,t,x,rs,false);
            syncs+=y.force!=0;
            opens+=y.disengage;
            overridePedal+=y.overrideGas;
            rev+=(y.rev>=0);
        }
        printf("%s: force %d, open %d, pedal overrides %d, rpm override %d / 600\n",mode?"D":"M",syncs,opens,overridePedal,rev);
        assert(!syncs && !opens && !overridePedal && !rev);
    }
    int cases=0;
    for (int top=2;top<=16;++top) for(int gear=1;gear<=top;++gear)
    for (int direction : {-1,1}) for(bool cut : {false,true}) {
        int next=gear+direction;
        if(next<1 || next>top) continue;
        Options c;c.enabled=true;c.mode=0;c.cut=cut;
        Box b;Input x;x.current=x.target=gear;x.top=top;x.speed=x.forward=27;x.rpm=4000;
        x.gas=1;x.time=1000;b.start(c,x);
        auto stable=b.tick(c,x);
        assert(stable.lo==gear && stable.hi==gear && !stable.force && stable.ownRange);
        x.time+=100;x.shift=direction;
        auto shift=b.tick(c,x);
        assert(shift.force==next && shift.lo==next && shift.hi==next);
        assert(shift.disengage==(cut && direction>0));
        x.time+=100;x.shift=0;x.current=next;
        auto held=b.tick(c,x);
        assert(!held.force && held.ownRange && !held.disengage && !held.overrideGas);
        x.time+=100;x.current=gear;
        assert(b.tick(c,x).force==next);
        x.time+=100;x.neutral=true;
        assert(b.tick(c,x).neutral);
        ++cases;
    }
    printf("Manual forward shift and hold transitions passed: %d\n",cases);
}
