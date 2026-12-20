#include "../src/drivetrain_wheelbrake.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <limits>
#include <array>
using namespace drive::wheelbrake;
// Fake 1.0.2.1 scratch buffers. Invoke the same checked intervention as the
// ASI. This tests selection and lifecycle, not GTA's tyre friction model.
template<int n> struct alignas(16) Obj {
    unsigned char bytes[n]{};
    uintptr_t addr() { return reinterpret_cast<uintptr_t>(this); }
    template<class T> void put(int index,T v) {assert(index+sizeof(T)<=n);memcpy(bytes+index,&v,sizeof(T));}
};
struct Fixture {
    Obj<64> context;
    Obj<0x340> fixed;
    Obj<0x1400> body;
    Obj<0x12a0> info[4];
    Obj<0x100> wheels[4];
    Request req{0x10000,0x20000,14,1,100,18,20.f};
    Fixture(){
        context.put(8,fixed.addr());context.put(16,body.addr());
        body.put(0x2a8,req.box); body.put(0x2a0,req.motor);
        fixed.put(0x64,4);fixed.put(0x48,1/60.f);
        for(int i=0;i<4;i++){
            fixed.put(0x2e8+8*i,info[i].addr());body.put(0x1270+8*i,wheels[i].addr());
            info[i].put(0x1188,wheels[i].addr());info[i].put(0x1290,.34f);
            wheels[i].put(0,1.3f);wheels[i].put(12,1.5f);wheels[i].put(16,-.1f);
            wheels[i].put(20,65.f+i);
        }
    }
    bool run(uint64_t now=110) {return intervene(context.addr(),req,now);}
};
int main(){
    int combos=0;
    for(unsigned mask=0;mask<=16;++mask)
    for(float speed:{0.f,1.f,100.f,500.f,-1.f,-110.f})
    for(int slip:{0,1,18,35,36,100}) for(float drive:{-1.f,0.f,1.5f}){
        Fixture f; f.req.bits=mask; f.req.slip=slip;
        for(auto& wheel:f.wheels){wheel.put(20,speed);wheel.put(12,drive);}
        Fixture expected=f;
        const bool valid=mask && mask<16 && !(mask & (mask-1)) && slip>=1 && slip<=35;
        const float cap=20.f*((100-slip)*.01f)/.34f;
        const float omega=std::clamp(speed,-cap,cap);
        const float impulse=std::clamp(drive,-cap-omega,cap-omega);
        if(valid) for(int j=0;j<4;j++) if((1u<<j)&mask) {
            expected.wheels[j].put(20,omega);
            expected.wheels[j].put(12,impulse);
        }
        bool clipped=true;
        assert(intervene(f.context.addr(),f.req,110,&clipped)==valid);
        assert(clipped==(valid && (speed!=omega || drive!=impulse)));
        assert(!memcmp(f.wheels,expected.wheels,sizeof(f.wheels)));
        assert(!memcmp(&f.body,&expected.body,sizeof(f.body)));
        assert(!memcmp(&f.fixed,&expected.fixed,sizeof(f.fixed)));
        assert(!memcmp(f.info,expected.info,sizeof(f.info)));
        ++combos;
    }
    Fixture f;
    assert(!f.run(99) && !f.run(186) && f.run(185));
    for(float v:{-3.f,0.f,5.99f,150.f,std::numeric_limits<float>::quiet_NaN()}) {
        f.req.speed=v; assert(!f.run());
    }
    f.req.speed=20.f;
    f.fixed.put(0x64,2); assert(!f.run());
    f.fixed.put(0x64,4); f.req.motor++; assert(!f.run()); f.req.motor--;
    f.req.box++; assert(!f.run()); f.req.box--;
    f.info[2].put(0x1188,f.wheels[1].addr()); assert(!f.run());
    Mailbox channel;
    channel.submit(f.req); Request got;
    assert(channel.take(got) && got.bits==1);
    channel.cancel(); assert(!channel.take(got));
    f.req.bits=3; channel.submit(f.req); assert(!channel.take(got));
    printf("ESC wheel corrections: %d combinations + expiry, identity, wheel count, cancellation passed\n",combos);
}
