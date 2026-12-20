// Deterministic exercise of the exact throttle controller. No game process required.
#include "../src/drivetrain_asr.h"
#include <cassert>
#include <cstdio>
using namespace drive;
static int checks;
#define CHECK(x) do { ++checks; if (!(x)) {std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); std::abort();} } while(0)
struct Rig {
    Options o;
    Input x;
    asr::Controller ctl;
    wheeldata::Sample s;
    Command out;
    Ms time=1000;
    uint32_t id=5;
    bool allowed=true;
    int gear=1;
    Rig(int mode=asr::Normal) {
        o.enabled=true;o.asrMode=mode;x.gas=1; s.entity=5;
        set(0,18);
    }
    void set(float body,float driven,int count=4,int mask=12) {
        s.count=count;s.driven=0;
        x.forward=x.speed=body;s.along=body;
        s.radius=.32f;s.driveOmega=driven/s.radius;
        for(int i=0;i<count;++i) {
            auto& w=s.wheels[i];w.used=(mask>>i)&1;s.driven+=w.used;
            w.radius=s.radius;w.omega=(w.used?driven:body)/w.radius;
        }
    }
    void step(int dt=16,Command in={},bool fresh=true) {
        time+=dt;x.time=time;
        if(fresh)s.time=time;
        out=in;ctl.tick(o,x,gear,out,s,id,time,allowed);
        CHECK(out.overrideBrake==in.overrideBrake&&in.brake==out.brake&&in.force==out.force);
        if(ctl.active()){
            CHECK(out.overrideGas&&out.tractionMs>=20&&out.tractionMs<=55);
            CHECK(out.gas>=0&&out.gas<x.gas&&out.gas<=1&&std::isfinite(out.gas));
        }else CHECK(out.overrideGas==in.overrideGas&&out.tractionMs==0&&out.gas==in.gas);
    }
    void idle(int n=25){for(int i=0;i<n;++i){step();CHECK(!ctl.active());}}
    void spin(int n=20){for(int i=0;i<n;++i)step();CHECK(ctl.active());}
};
int main(){
    Options base;CHECK(!base.asrMode&&base.asrLamp==2&&!base.wheelPanel);
    { Rig a(0); a.idle(); a.o.asrMode=asr::Normal;a.o.enabled=false;a.idle(); }
    for(int k:{0,1})for(int count:{2,4,6,8,12})for(int axle:{0,1,2}) {
        int mask=count==2?2:(axle==0?3:axle==1?(3<<(count-2)):(1<<count)-1);
        Rig a;a.o.mode=k;a.set(0,65/3.6f,count,mask);a.spin();
        a.set(6,6,count,mask);for(int i=0;i<100;++i)a.step();
        CHECK(a.ctl.cut==0);a.idle();
        a.set(14,24,count,mask);a.spin();
        a.x.gas=.12f;a.step();CHECK(!a.ctl.active());
    }
    {Rig a;a.set(9,9);a.s.wheels[0].omega=80; a.idle(); // non-driven
     a.s.wheels[3].omega=90;a.spin();} // one-wheel spin
    {Rig a;a.set(12,12,4,15);a.s.wheels[0].omega=a.s.wheels[1].omega=90;a.spin();}
    {Rig a;a.set(9,9);a.s.driveOmega=150;a.idle();} // aggregate alone
    for(int side:{-1,1})for(float v:{3.f,10.f,18.f,28.f,60.f}){
        Rig a;a.set(v,v);float turn=std::min(v*.21f,2.4f);
        a.s.wheels[2].omega=(v+turn*side)/.32f;a.s.wheels[3].omega=(v-turn*side)/.32f;
        a.idle();
    }
    for(int mode:{1,2,3}){
        Rig a(mode);CHECK(a.o.asrSlip==20 && asr::tune(a.o).slip==20);
        a.set(234/3.6f,258/3.6f);a.idle(240);
        for(int i=0;i<4;i++){a.s.wheels[i].radius=65.f/193.f;a.s.wheels[i].omega=i<2?193:214;}
        a.idle(240);a.x.gas=0;a.set(65,65);a.idle();a.x.gas=1;
        a.set(65,87);a.spin();
        a.set(65,258/3.6f);for(int i=0;i<300;++i)a.step();CHECK(!a.ctl.active());
    }
    {Rig a,b(1);a.set(20,29);b.set(20,29);a.spin();b.spin();CHECK(a.ctl.cut>b.ctl.cut);}
    for(int mode:{1,2,3})for(float speed:{11.f,20.f,40.f,65.f,80.f}){
        Rig a(mode);a.set(speed,1.199f*speed);a.idle(60);a.set(speed,1.20f*speed);a.idle(80);
        a.set(speed,1.205f*speed);a.spin(60);
        a.o.asrSlip=21;a.idle();a.o.asrSlip=10;a.spin();
        a.o.asrSlip=50;a.idle();a.set(speed,1.54f*speed);a.spin();
    }
    {Rig a(3),b(3);a.o.asrStrength=35;b.o.asrStrength=100;a.spin();b.spin();CHECK(a.ctl.cut<b.ctl.cut);
     b.o.asrStrength=0;b.idle();}
    {Rig a(3),b(3);a.o.asrSlip=4;b.o.asrSlip=40;a.set(15,18);b.set(15,18);a.spin();b.idle();}
    {Rig a(3),b(3);a.o.asrRecovery=150;b.o.asrRecovery=1400;a.spin();b.spin();
     a.set(13,13);b.set(13,13);for(int i=0;i<30;++i){a.step();b.step();}CHECK(!a.ctl.active()&&b.ctl.active());}
    for(int i=0;i<29;++i){
        Rig a;a.spin();Command cmd;
        switch(i){
            case 0:a.gear=-1;break; case 1:a.gear=0;break;case 2:a.x.current=0;break;
            case 3:a.x.neutral=true;break;case 4:a.x.hand=true;break;case 5:a.x.clutch=true;break;
            case 6:a.x.brake=.8f;break;case 7:a.x.gas=0;break;case 8:a.x.gas=wheeldata::na;break;
            case 9:a.allowed=false;break;case 10:a.x.side=8;break;case 11:a.x.forward=-3;break;
            case 12:a.s.entity=9;break;case 13:a.s.count=16;break;case 14:a.s.driven=0;break;
            case 15:a.s.wheels[2].radius=0;break;case 16:a.s.wheels[3].omega=wheeldata::na;break;
            case 17:cmd.stage=true;break;case 18:cmd.neutral=true;break;case 19:cmd.stall=true;break;
            case 20:cmd.disengage=true;break;case 21:cmd.nativeDrive=true;break;
            case 22:cmd.throttle(0);break;case 23:cmd.throttle(.02f);break;case 24:a.o.asrMode=0;break;
            case 25:a.x.speed=wheeldata::na;break;case 26:a.id=0;break;
            case 27:a.x.side=wheeldata::na;break;case 28:a.o.enabled=false;break;
        }
        a.step(16,cmd);CHECK(!a.ctl.active()&&a.ctl.cut==0);
    }
    {Rig a;a.o.launch=true;Command c;c.launched=true;c.assisting=true;c.rev=5000;
     a.step(16,c);CHECK(a.ctl.active()&&a.out.rev<0);
     a.o.asrLaunch=false;a.step(16,c);a.idle(80);a.gear=2;a.x.current=2;a.idle(200);
     a.x.gas=.85f;a.idle();a.x.gas=.84f;a.step();CHECK(a.ctl.active());a.x.gas=1;a.spin();}
    // A real launch stays exempt past 2.5 seconds, across shifts and sensor gaps.
    // Once the pedal sequence ends it must not resume just because gas comes back.
    for(int exit=0;exit<13;++exit){
        Rig a;a.o.launch=true;a.o.asrLaunch=false;Command c;c.launched=true;
        a.step(16,c);a.idle(250);CHECK(a.ctl.launchBypass);
        a.gear=2;a.x.current=0;a.step();a.x.current=2;a.idle(5);
        a.step(220,{},false);a.idle(10);
        Command open;open.disengage=true;open.throttle(0);a.x.clutch=true;
        a.step(16,open);a.x.clutch=false;a.gear=a.x.current=3;a.idle();
        a.o.asrSlip=15;a.idle(10);CHECK(a.ctl.launchBypass);
        Command cancel;
        switch(exit){
          case 0:a.x.gas=0;break;case 1:a.x.brake=.1f;break;case 2:a.x.hand=true;break;
          case 3:a.gear=-1;break;case 4:a.gear=0;break;case 5:a.x.neutral=true;break;
          case 6:cancel.stall=true;break;case 7:a.o.asrLaunch=true;break;case 8:a.o.launch=false;break;
          case 9:a.id=a.s.entity=19;break;case 10:a.o.asrMode=0;break;
          case 11:a.x.gas=wheeldata::na;break;case 12:a.o.enabled=false;break;
        }
        a.step(16,cancel);CHECK(!a.ctl.launchBypass);a.x.gas=1;a.x.brake=0;a.x.hand=a.x.neutral=false;
        a.gear=3;a.o.asrLaunch=false;a.o.launch=a.o.enabled=true;a.o.asrMode=2;a.spin();
    }
    {Rig a;a.o.launch=true;a.o.asrLaunch=false;a.x.hand=true;a.idle(3);a.x.hand=false;a.spin();}
    {Rig a;a.spin();float at=a.ctl.cut;a.step(16,{},false);CHECK(a.ctl.cut==at);
     a.step(96,{},false);CHECK(!a.ctl.active());a.spin();a.id=a.s.entity=22;a.set(4,4);a.idle();}
    {Rig a;a.spin();a.s.time-=2;a.step(16,{},false);CHECK(!a.ctl.active());}
    {Rig a;a.set(12,14);a.step();CHECK(!a.ctl.active());a.set(12,12);a.idle();}
    {Rig a;for(auto& w:a.s.wheels)w.used=false;a.spin();CHECK(a.ctl.reading.aggregate);a.set(8,8);
     for(auto& w:a.s.wheels){w.used=false;}a.s.driveOmega=100;a.idle();}
    std::printf("ASR passed %d checks\n",checks);
}