#include "../src/drivetrain_stability.h"
#include <cassert>
#include <cstdio>
using namespace drive::stability;
int main() {
    Options opts;opts.enabled=true;
    Controller e;e.tracking=true;e.state=State::Over;e.age=300;
    using drive::Command;
    using drive::Input;
    int trials=0;
    for(int dir:{-1,1})for (int step:{4,8,16,24,33,50})for(int level:{0,25,55,75,90})
    for(int prior:{0,1,2})for (bool native:{false,true}){
        opts.maxCut=level;e.out={dir<0?1u:2u,17,true};
        Input x{};x.gas=1.f;x.current=2;x.target=2;x.time=1000;
        e.drift=dir*24.f;e.growth=dir*14.f;
        Power p;
        for(int elapsed=0;elapsed<400;elapsed+=step) {
            x.time+=step;
            Command y;y.nativeDrive=native;
            if(prior)y.throttle(prior==1?.04f:.7f);
            float cap=y.overrideGas?y.gas:x.gas;
            p.tick(opts,e,true,x,.8f,y);
            assert(p.cut<=level*.01f+.0001f);
            assert(!y.overrideGas || (y.gas>=0 && y.gas<=cap));
            assert(!y.escLimit || (y.tractionMs>=20 && y.tractionMs<=55));
            if(elapsed>200) {
                float expected=std::min(cap,1.f-level*.01f);
                assert(std::abs(expected-(y.overrideGas?y.gas:x.gas))<.001f);
            }
            if (prior==1) assert(!y.escLimit && y.gas==.04f);
        }
        e.out={};e.drift=e.growth=0;e.state=State::Ready;
        for(int elapsed=0;elapsed<510;elapsed+=step) {
            x.time+=step;
            float old=p.cut;
            Command y;
            p.tick(opts,e,true,x,.9f,y);
            assert(p.cut<=old);
        }
        assert(!p.cut);
        e.state=State::Over;
        // Straight-line wheelspin alone cannot arm ESP.
        for(int i=0;i<80;i++) {
            x.time+=step;Command y;p.tick(opts,e,true,x,1.f,y);
            assert(!y.escLimit && !y.overrideGas);
        }
        ++trials;
    }
    opts.maxCut=75;
    for(int k=0;k<15;++k){
        opts.enabled=opts.power=true;opts.monitor=false;
        e.out={1,17,true};e.drift=-26;e.growth=-38;
        Power p;
        drive::Input x{};x.time=5500;x.gas=1;
        drive::Command y;
        p.tick(opts,e,true,x,.6f,y);
        assert(y.escLimit && y.gas<1);
        y={}; x.time+=16;
        switch(k){
            case 0:x.hand=true;break;case 1:x.gas=0;break;case 2:x.current=-1;break;
            case 3:opts.enabled=false;break;case 4:opts.monitor=true;break;
            case 5:opts.power=false;break;case 6:x.clutch=true;break;
            case 7:y.assisting=true;break;case 8:y.stage=true;break;
            case 9:x.brake=.5f;break;case 10:x.neutral=true;break;
            case 11:x.gas=NAN;break;case 12:y.disengage=true;break;
            case 13:x.target=-1;break;
        }
        p.tick(opts,e,k!=14,x,.8f,y);
        assert(!y.escLimit && !y.overrideGas && p.cut==0);
    }
    assert(std::abs(rollingSpeed(25,20)-20.f)<.001f && rollingSpeed(25,-3)==0.f);
    printf("PASS %d ESC power trajectories, authority with TCS, no straight-line cut, 15 interruption cases\n",trials);
}
