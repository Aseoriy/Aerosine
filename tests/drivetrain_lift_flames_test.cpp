#include "../src/drivetrain_flames.h"
#include "../src/drivetrain_lift_routes.h"
#include <cassert>
#include <cstdio>
#include <limits>
using namespace drive;
using namespace drive::flames;

static int checkBatches() {
    Settings cfg;
    cfg.style = Backfire;
    assert(std::abs(cfg.back()-.08f)<.0001f);
    cfg.clearance=-1;
    assert(cfg.back()==0.f);
    cfg.clearance=100;
    assert(cfg.back()==.5f);
    cfg.clearance=8;
    int total=0;
    int order[] = {1,2,3,4};
    do {
        Outlets quad;
        for (int id:order) quad.add(id, (id-2.5f)*.3f,-2.f,.02f);
        Batch batch;
        batch.start(quad,cfg,20,7,true,0);
        for (Ms now:{20,36}) {
            assert(batch.pending());
            assert(batch.take(cfg,now,7,false,true)==2);
            assert(!batch.take(cfg,now,7,false,true));
        }
        assert(!batch.pending());
        const int paired[]={1,4,2,3};
        for(int i=0;i<4;++i)
            assert(batch.points.ports[i].bone==paired[i]);
        ++total;
    } while(std::next_permutation(order,order+4));
    for (int n=1;n<=16;++n) {
        Outlets sockets;
        for(int i=0;i<n;++i) sockets.add(i+1,i*.15f-1.f,-2.f,.1f);
        for (int style:{Quickshift,Backfire})
        for (int step:{4,16,33,50})
        for (bool test:{false,true}) {
            cfg.style=style;
            Batch batch;
            batch.start(sockets,cfg,100,5,test,1000);
            bool seen[17]{};
            int sent=0;
            for (Ms now=100;now<500 && batch.pending();now+=step) {
                const int got=batch.take(cfg,now,5,!test,test);
                assert(got==std::min(n-sent,2));
                for(int i=batch.cursor-got;i<batch.cursor;++i) {
                    int bone=batch.points.ports[i].bone;
                    assert(bone>0 && bone<=n && !seen[bone]);
                    seen[bone]=true;
                    ++sent;
                }
            }
            assert(!batch.pending() && sent==n);
            ++total;
        }
    }
    Outlets tmp;
    tmp.add(7, .8f,-2.f,0.f); tmp.add(9,-.8f,-2.f,0.f);
    tmp.add(8, .6f,-2.f,0.f); tmp.add(10,-.6f,-2.f,0.f);
    for (int i=0;i<9;++i) {
        cfg.style=Backfire;
        Batch batch;
        batch.start(tmp,cfg,100,5,i==1,150);
        assert(batch.take(cfg,100,5,true,true)==2);
        if(i==2) cfg.style=Quickshift;
        if(i==4) cfg.style=Off;
        assert(!batch.take(cfg,i==5?99:i==6?500:i==7?150:120,i==0?6:i==3?0:5,i!=8,i!=1));
        assert(!batch.pending());
        ++total;
    }
    return total;
}

int main() {
    const int groups=checkBatches();
    std::printf("PASS: %d outlet sequences, permutations and early stops\n",groups);
    Settings s;
    Window w;
    assert(!s.enabled() && !w.pulse(s, 1000, 3, true, 1000));
    s.size=-1;
    assert(s.scale()==.25f);
    s.size=500;
    assert(s.scale()==2.f);
    s.style=Quickshift;
    assert(!w.pulse(s,10,3,true,0));  // no audio accepted
    assert(!w.pulse(s,11,0,true,700));
    assert(!w.pulse(s,12,3,false,700));
    assert(w.pulse(s,13,3,true,700));
    assert(!w.pulse(s,2000,3,true,0)); // frame gap
    assert(w.pulse(s,2010,3,true,700));
    assert(!w.pulse(s,1,3,true,0)); // clock reset
    int rows=0, flashes=0;
    for (const auto& clip: exhaust::clips)
    for (int step: {4,10,16,24,33,50,80,120,165})
    for (int interval: {100,135,320,500,1200})
    for (int mode: {Quickshift,Backfire})
    for (bool repeat: {true,false})
    for (int reason=0;reason<=5;++reason) {
        Settings cfg;cfg.style=mode;cfg.repeat=repeat;cfg.interval=interval;
        Window fx;
        Ms latest=0;
        int fired=0;
        const Ms cutAt=clip.ms/2;
        for(Ms age=0; age<clip.ms+600;age+=step) {
            unsigned owner=9;
            bool keep=true;
            if(age>=cutAt) {
                if(reason==1) keep=false;
                if(reason==2) owner=10;
                if(reason==3) cfg.style=Off;
                if(reason==4) cfg.style=mode==Quickshift?Backfire:Quickshift;
                if(reason==5) owner=0;
            }
            if(!fx.pulse(cfg,1000+age,owner,keep,age?0:clip.ms))continue;
            assert(age<clip.ms && (!reason||age<cutAt));
            if(fired)assert(repeat && age-latest>=unsigned(interval));
            latest=age;
            ++fired;
        }
        assert(fired>=1 && (repeat || fired==1));
        if(!reason && repeat && clip.ms>unsigned(interval+step)) assert(fired>1);
        ++rows; flashes+=fired;
    }
    Outlets t;
    t.add(-1,0,2,0); t.add(0,0,2,0); t.add(5,0,0,0);
    t.add(3,0,std::numeric_limits<float>::quiet_NaN(),0);t.add(3,0,500,0);
    assert(!t.count);
    t.add(9,-.6f,-2.f,.1f);t.add(10,.6f,-2.f,.1f);
    t.add(11,-.60f,-2.01f,.1f);t.add(10,.8f,-2.f,.1f);
    assert(t.count==2);
    for(int i=1;i<30;++i)t.add(i+11,.1f*i,1.f,0.f);
    assert(t.count==16);
    std::printf("PASS: %d visual sequences, %d pulses; driver, deadline, style and outlet checks passed\n",rows,flashes);
}
