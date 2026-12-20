#include "../src/drivetrain_fuel.h"
#include <cassert>
#include <limits>
#include <cstdio>
int main() {
    drive::fuel::Tank t;
    drive::fuel::Options c;
    assert(!c.enabled && !t.valid() && t.due(0));
    t.update(0,true,50.f,25.4f);
    assert(t.valid() && t.percent()==51 && !t.low(c));
    assert(!t.due(249) && t.due(250));
    t.update(250,true,50.f,0.f);
    assert(t.valid() && t.percent()==0 && t.low(c) && t.due(0));
    t.update(500,true,50.f,50.f);
    assert(t.percent()==100 && !t.low(c));
    t.update(750,false,50.f,50.f);
    assert(!t.valid() && !t.low(c));
    const auto nan=std::numeric_limits<float>::quiet_NaN();
    for(float a : {-1.f,nan,std::numeric_limits<float>::infinity(),150.f}){
        t.update(25,true,50,a);
        assert(!t.valid());
    }
    for(float a : {-1.f,0.f,nan,std::numeric_limits<float>::infinity()}){
        t.update(25,true,a,10.f);
        assert(!t.valid());
    }
    int checks=0;
    for(int pct=0;pct<=100;++pct)for(int warning=0;warning<=50;++warning){
        t.update(10,true,50.f,.5f*pct);
        c.warning=warning;
        assert(t.percent()==pct && t.low(c)==(warning>0 && pct<=warning));
        ++checks;
    }
    printf("Fuel PASS: %d level and warning cases, empty, full, absent, invalid, refuel and clock reset.\n", checks);
}
