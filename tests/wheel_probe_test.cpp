#include "../src/drivetrain_wheelread.h"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <thread>
#include <array>
#include <atomic>
using namespace drive::wheeldata;
struct Reg {float f32[4]{};};
struct Frame {
    uintptr_t rsi=0,rdi=0,rbx=0,r14=0,rbp=0;
    Reg xmm0,xmm11,xmm12,xmm13,xmm14,xmm15;
};
struct alignas(16) Block {
    unsigned char mem[0x1400]{};
    uintptr_t p(){return reinterpret_cast<uintptr_t>(mem);}
    template<class T> void put(unsigned offset,T val){assert(offset+sizeof(val)<=sizeof(mem));std::memcpy(mem+offset,&val,sizeof val);}
};
void check(float a,float b){assert(std::abs(a-b)<.002f);}
void example(int count,float ratio,float road,float spin,float radius) {
    Block fixed,body,gear,motor,unit,config[12],info[12],wheels[12],aux[12];
    Frame v;
    v.rdi=gear.p();v.rbx=motor.p();v.rsi=unit.p();v.r14=body.p();
    fixed.put(0x64,count);unit.put(8,fixed.p());unit.put(16,body.p());
    body.put(0x2a8,gear.p());body.put(0x2a0,motor.p());
    body.put(0x200,1.f);body.put(0x230,road);
    v.rbp=count/2;v.xmm0.f32[0]=ratio;v.xmm14.f32[0]=radius*v.rbp;
    v.xmm12.f32[0]=(road+spin)/radius*ratio;
    for(int i=0;i<count;i++){
        fixed.put(0x2e8+i*8,info[i].p());body.put(0x1270+i*8,wheels[i].p());body.put(0x1110+i*8,aux[i].p());
        info[i].put(0x1188,config[i].p());info[i].put(0x1198,uint8_t(16));info[i].put(0x1290,radius);
        bool driven=i>=count/2;
        config[i].put(8,driven?1.f:0.f);
        wheels[i].put(0x14,(road+(driven?spin:0.f))/radius);
        wheels[i].put(8,1.f);aux[i].put(0x84,7.25f);
    }
    const auto copy=v;
    Sample s;
    assert(collect(v,s));
    assert(!std::memcmp(&copy,&v,sizeof v));
    s.time=1234;
    Feed f;Display d;
    f.poll(v.rdi,v.rbx,7,d.sample);
    f.publish(v.rdi,v.rbx+32,s);f.publish(v.rdi+8,v.rbx,s);
    f.poll(v.rdi,v.rbx,7,d.sample);assert(!d.update(7,1234));
    f.publish(v.rdi,v.rbx,s);f.poll(v.rdi,v.rbx,7,d.sample);
    assert(d.update(7,1245));check(d.diff,spin);check(d.rawMax,road+spin);
    if(road<2.f)assert(!std::isfinite(d.slip));
    else check(d.slip,spin*100.f/road);
    for(int i=0;i<count;i++){
        assert(s.wheels[i].used==(i>=count/2));
        check(d.wheelSpeed[i],road+(i>=count/2?spin:0.f));
        check(s.wheels[i].aux,7.25f);
    }
    d.sample.driveOmega=road/radius;d.sample.time=3199;
    assert(d.update(7,3200));check(d.high,spin);
    d.sample.time=3250;assert(d.update(7,3250));check(d.high,0);
    assert(!d.update(7,3501)&&!std::isfinite(d.high));
    f.poll(v.rdi,v.rbx,8,d.sample);assert(!d.update(8,1234));
    f.poll(0,0,0,d.sample);assert(!d.update(8,1234));
    fixed.put(0x64,13);assert(!collect(v,s)); fixed.put(0x64,count);v.r14=0;assert(!collect(v,s));
}
int main(){
 int n=0;
 for(int wheels:{2,4,6,8,10,12})for(float ratio:{.35f,1.f,12.f,-3.f})
 for(float v:{0.f,.1f,1.f,2.f,8.f,27.f,55.f})for(float spin:{0.f,1.f,10.f,30.f})
 for(float radius:{.22f,.33f,.6f}){example(wheels,ratio,v,spin,radius);n++;}
 Feed feed;
 // The reader keeps going while either writer runs, so the check doesn't depend on how the threads are scheduled
 // (with 2 cores the writers could finish before the reader's fixed count asked for their car).
 std::atomic<int> running{2};
 auto send=[&](unsigned id){
    for(int i=0;i<420000;i++){
       Sample p;p.count=4;p.time=i+1;p.driven=id;
       for(int j=0;j<4;j++)p.wheels[j].omega=float(i+1);
       feed.publish(10*id,id,p);
       if((i&1023)==0)std::this_thread::yield();
    }
    running--;
 };
 std::thread a(send,1),b(send,2);
 int ok=0;
 for(int i=0;running.load()>0||i<800000;i++){
   unsigned id=1+(i/400)%2;
   Sample r;
   feed.poll(10*id,id,id,r);
   if(!r.entity)continue;
   assert(r.entity==id && r.driven==int(id) && r.time==r.wheels[3].omega);ok++;
 }
 a.join();b.join();assert(ok>0);
 printf("PASS %d wheel data combinations; %d consistent concurrent samples; peak timeout, cross-car filtering and invalid samples\n",n,ok);
}