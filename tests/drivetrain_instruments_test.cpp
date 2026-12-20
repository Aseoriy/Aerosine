#include "../src/drivetrain_probe.h"
#include "../src/drivetrain_boost.h"
#include <cassert>
#include <cstdio>

int main() {
    using namespace drive::probe;
    Instruments cfg;
    assert(cfg.count() == 0 && !cfg.readsVehicle() && cfg.degrees(25) == 25);
    cfg.scale = 1;
    assert(cfg.degrees(100) == 212 && cfg.degrees(0) == 32);
    assert(std::isnan(range(NAN,-90,350)) && std::isnan(range(900,-90,350)));
    for (unsigned hz : {20,30,60,90,120,240}) {
        Direct raw{25,25.9f,-.8f,12.7f,1.f/hz};
        Readings r;
        r.select(42);
        r.update(raw,0,500,false);
        assert(std::abs(r.oil-31.25f)<.001f && r.voltage==12.7f);
        raw.voltage = 14.f;
        for (unsigned i=1;i<=15*hz;i++) {
            raw.motor = 25.f + 75.f*i/(15*hz);
            r.update(raw,i*1000/hz,i*1000/hz+500,false);
            assert(r.direct.motor==raw.motor);
        }
        assert(std::abs(r.oil-33.72f)<.035f && r.voltage==14.f);
        r.packet.id=42;
        r.packet.fields[Voltage]=13.9f;
        r.packet.fields[OilTemperature]=101.5f;
        r.packet.time=16000;
        r.update(raw,15020,16001,true);
        assert(r.oil==101.5f && r.voltage==13.9f);
        r.update(raw,15020,16101,true);
        assert(r.oil==101.5f);
        r.update(raw,15040,16140,true);
        assert(r.oil>101.5f);
        float previous=r.oil;
        r.update(raw,20040,21140,true);
        assert(r.oil==previous && r.voltage==14.f);
        raw.motor=24;
        raw.voltage=12.7f;
        r.update(raw,20070,21170,true);
        assert(r.oil<previous && r.voltage==12.7f);
        r.packet.time=21181;
        r.packet.fields[OilTemperature]=94.25f;
        r.update(raw,20083,21183,true);
        assert(r.oil==94.25f);
        r.select(17);
        assert(!r.packet.id && !r.clock && std::isnan(r.oil));
        r.update({},20085,21185,true);
        assert(std::isnan(r.oil) && std::isnan(r.voltage));
    }
    Feed feed;
    Packet p;
    feed.poll(7,p);
    p.id=7;p.fields[Voltage]=14;p.time=11;
    feed.publish(p);
    Packet out;
    feed.poll(7,out);
    assert(out.valid(7,11) && !out.valid(7,10) && !out.valid(7,462));
    feed.poll(8,out);
    feed.publish(p);
    feed.poll(8,out);
    assert(!out.id);
    drive::boost::Options opt;
    opt.rise = opt.fall = 0; // compare unsmoothed input curves
    opt.model = 0; // explicitly switch from GTA Signal to Signal + Load below
    drive::boost::Gauge g;
    opt.enabled = true;
    g.update(opt,{1,.9f},1,1);
    assert(g.shown==.9f);
    opt.model=1;
    g.update(opt,{1,0},2,-.8f);
    assert(!g.peak && !g.shown);
    for(int model : {0,1,2}) {
        opt.model=model;
        for(int i=-100;i<=100;++i) {
            float load = i/100.f;
            g.update(opt,{1,0},300+i,load);
            assert(g.shown>=0 && g.shown<=1 && g.raw==0);
            if(i<=0 || model==0) assert(!g.shown);
            if(i==20 && model) assert(g.shown>0 && g.shown<.041f);
            if(i==100) assert(g.shown==(model==2?1.f:model==1?.5f:0.f));
        }
        g.update(opt,{1,.87f},501,.2f);
        if(model!=2) assert(g.shown==.87f);
        g.update(opt,{1,.3f},502,NAN);
        assert(g.shown==.3f);
        g.update(opt,{},503,1);
        assert(!g.source && g.reading && g.signalAt==502);
        assert(g.shown==(model==2?1.f:model==1?.5f:.3f));
    }
    std::puts("PASS: cold start, cameras, pause, cooldown, car switch, boost models and missing channels");
}
