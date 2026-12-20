#include "../src/drivetrain_boost.h"
#include <cassert>
#include <limits>
#include <cstdio>
using namespace drive::boost;
static void nearValue(float a,float b) { assert(std::fabs(a-b)<.0002f); }
int main() {
    Options c;
    Gauge g;
    auto real = [](float x) {return verified(11,10,10,1,1,x);};
    assert(!c.enabled && c.model == 1 && c.assist == 50 && c.units == 0);
    assert(c.rise == 150 && c.fall == 75 && c.hold == 1500);
    nearValue(c.bar(), 1.20f);
    nearValue(c.value(c.target(0.f,.3f)), .054f);
    Options defaults = c;
    defaults.enabled = true;
    for (int hz : {20,30,60,90,120,165,240}) {
        Gauge smooth;
        smooth.update(defaults,real(0),0,0);
        for (int i=1;1000*i/hz<150;++i) smooth.update(defaults,real(1),1000*i/hz,1);
        smooth.update(defaults,real(1),150,1);
        nearValue(smooth.shown,.90f);
        for (int i=1;1000*i/hz<75;++i) smooth.update(defaults,real(0),150+1000*i/hz,0);
        smooth.update(defaults,real(0),225,0);
        nearValue(smooth.shown,.09f);
    }
    // Test the unsmoothed signal path independently of the display defaults.
    c.rise = c.fall = 0;
    c.model = 0;
    auto wrong = verified(11,10,20,1,1,1);
    auto otherType = verified(11,10,10,1,2,1);
    assert(!wrong.source && !otherType.source && !verified(0,10,10,1,1,1).source);
    assert(!real(std::numeric_limits<float>::quiet_NaN()).source && !real(-1).source &&
           !real(std::numeric_limits<float>::infinity()).source);
    g.update(c,real(1),0);
    assert(!g.source);
    c.enabled = true;
    g.update(c,real(0),100);
    assert(g.source && g.shown==0);
    for(int i=0;i<=100;++i){
        g.update(c,real(i*.01f),110+i);
        nearValue(g.shown,i*.01f);
        nearValue(c.value(g.shown),i*.012f);
    }
    nearValue(c.value(g.shown),1.2f);
    c.units=1;nearValue(c.value(g.shown),17.40453f);
    c.units=2;nearValue(c.value(g.shown),120.f);
    c.units=3;nearValue(c.value(g.shown),100.f);
    g.update(c,real(.25f),211);nearValue(g.peak,1);nearValue(g.shown,.25f);
    g.update(c,real(.25f),212);g.resetPeak();nearValue(g.peak,.25f);
    g.update(c,real(1),213);g.update(c,otherType,214);assert(!g.source && g.signalAt==213 && g.peak==1);
    g.update(c,real(1),215);g.update(c,wrong,216);assert(!g.source && g.signalAt==215 && g.peak==1);
    g.update(c,real(1),217);g.update(c,{},218);assert(!g.source && g.signalAt==217 && g.shown==1);
    g.update(c,real(1),219);g.update(c,{13,.1f},220);nearValue(g.peak,.1f);
    g.update(c,real(1),221);g.update(c,real(.2f),700);nearValue(g.peak,.2f);
    g.update(c,real(.1f),100);nearValue(g.peak,.1f);
    c.floor=10;c.full=80;
    g.update(c,real(.1f),101);nearValue(g.peak,0);
    g.update(c,real(.45f),102);nearValue(g.shown,.5f);
    g.update(c,real(.95f),103);nearValue(g.shown,1);
    c.floor=0;c.full=100;c.hold=1500;
    for(int hz:{20,30,60,90,120,165,240}){
        g={};c.rise=0;c.fall=0;
        g.update(c,real(.8f),0);
        for(int i=1;i<2*hz;++i) {
            unsigned t=1000*i/hz;
            g.update(c,real(.1f),t);
            nearValue(g.peak,t<1500?.8f:.1f);
        }
        g={};c.rise=1000;c.fall=1000;
        g.update(c,real(0),0);
        for(int i=1;i<=hz;++i)g.update(c,real(1),1000*i/hz);
        nearValue(g.shown,.9f);
        for(int i=1;i<=hz;++i)g.update(c,real(0),1000+1000*i/hz);
        nearValue(g.shown,.09f);
    }
    assert(factoryTurbo("elegy") && factoryTurbo("thrax") && !factoryTurbo("blista2") && !factoryTurbo("neon"));
    for (auto item : {0xe80a248au,0xd8008477u,0x03b0dbd7u}) {
        Fitment f;
        assert(!f.fitted());
        f.sample(0,true,0);
        assert(!f.due(249) && f.due(250));
        f.sample(250,true,item);
        assert(!f.fitted());
        f.sample(500,true,item);
        assert(f.fitted());
        f.sample(750,false,0);
        f.sample(1000,true,0);
        assert(f.fitted());
        f.sample(1250,true,item);
        assert(f.fitted());
        f.sample(1500,true,0);
        f.sample(1750,true,0);
        assert(!f.fitted());
        f={};
        f.sample(10,true,item);
        assert(f.fitted());
    }
    for (auto item : {0x003bb86cu,0x12fcddeeu,0xa543027cu}) {
        Fitment f;
        f.factory = true;
        f.sample(1,true,item);
        assert(!f.fitted());
    }
    for (int model : {0,1,2}) {
        Options test;
        test.rise=test.fall=0;
        test.enabled=true;
        test.model=model;
        Gauge t;
        t.update(test,{},0,.3f);
        assert(t.reading == (model != 0));
        t.update(test,real(0),100,.3f);
        assert(t.reading && t.source);
        nearValue(t.shown,model==0?0.f:model==1?.045f:.09f);
        t.update(test,real(.7f),110,.3f);
        for(int ms=111;ms<=1500;ms++) {
            t.update(test,{},ms,.3f);
            assert(!t.source && t.signalAt==110);
            if(ms<=360) {
                assert(t.reading);
                nearValue(t.shown,model==2?.09f:.7f);
            } else {
                assert(t.reading == (model != 0));
                nearValue(t.shown,model==0?0.f:model==1?.045f:.09f);
            }
        }
        t.update(test,real(.08f),1501,-.8f);
        assert(t.reading && t.source);
        nearValue(t.shown,model==2?0.f:.08f);
        test.enabled=false;
        t.update(test,real(1),1502,1);
        assert(!t.reading && !t.received && !t.peak && !t.source);
    }
    int checks=0;
    for (int lo=0;lo<=25;lo++)
        for(int hi=50;hi<=200;++hi){
            c.floor=lo;c.full=hi;
            float prior=0.f;
            for(int i=0;i<=250;++i){
                float x=c.fraction(.01f*i);
                assert(x>=prior && x<=1.f);
                prior=x;++checks;
            }
        }
    printf("Boost signal PASS: %d calibration checks, identity, zero, peak, smoothing, unit conversion and 7 tick rates.\n", checks);
}
