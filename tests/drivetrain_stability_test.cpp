#include "../src/drivetrain_stability.h"
#include "../src/drivetrain_wheelbrake.h"
#include <cassert>
#include <cstdio>
#include <random>
#include <limits>
using namespace drive::stability;
int checks = 0;
#define OK(a) do { ++checks; if(!(a)) { std::fprintf(stderr, "fail %d %s\n",__LINE__,#a);std::abort(); } }while(0)
Sample make(uint32_t t, float heading,float course,float speed,float input) {
    constexpr float rad=.01745329252f;
    return {t,std::cos(heading*rad),std::sin(heading*rad),
            speed*std::cos(course*rad),speed*std::sin(course*rad), input};
}
int main() {
    OK(!config.enabled && !config.monitor && !config.rear && config.limit==18);
    OK(steering(0,true,false)==1 && steering(0,false,true)==-1 && steering(0,true,true)==0);
    OK(steering(-32768,false,false)==1 && steering(32767,false,false)==-1 && steering(1500,false,false)==0);
    int scenarios=0;
    for(int dir:{-1,1}) for(int dt:{4,7,10,16,25,33,50,67,100}) for(float speed:{8.f,16.f,30.f,65.f})
    for(bool preview:{false,true}) for(bool rear:{false,true}) {
        ++scenarios;
        Options q; q.enabled=true;q.monitor=preview;q.rear=rear;
        Controller e;
        uint32_t t=0xffffff10u;
        // Straight then a steady turn with a small constant sideslip.
        for(int ms=0;ms<2200;ms+=dt,t+=dt) {
            float heading=dir*(177.f+std::max(0,ms-500)*.020f);
            e.step(q,make(t,heading,heading-dir*2.7f,speed,ms<500?0:dir*.6f));OK(!e.out.wheel);
        }
        // Growing breakaway. Steering reverses while the nose still rotates away.
        float heading=211.f*dir;
        int commands=0,streak=0;
        for(int ms=0;ms<880;ms+=dt,t+=dt){
            float slip=dir*std::max(ms-120,0)*.05f;
            float path=heading+dir*ms*.012f;
            e.step(q,make(t,path+slip,path,speed,ms<370?dir*.8f:-dir*.8f));
            if(e.out.wheel) {
                commands++;streak+=dt;
                OK(e.out.wheel==(dir>0?2u:1u) && e.out.send==!preview);
                OK(e.out.slip>=1 && e.out.slip<=q.limit && streak<=180);
            } else streak=0;
        }
        OK(commands>0);
        // Straightening back up should not sustain a correction.
        for(int ms=0;ms<=700;ms+=dt,t+=dt) {
            const float p=heading+dir*880*.012f;
            e.step(q,make(t,p+dir*std::max(0.f,38.f-ms*.072f),p,speed,0));
            if(ms>145) OK(!e.out.wheel);
        }
        // Sustained steering but almost no yaw. Optional rear axle only.
        Controller u;
        int rearCount=0;
        for(int ms=0;ms<1600;ms+=dt,t+=dt) {
            const float h=dir*.002f*ms;
            u.step(q,make(t,h,h-dir,speed,dir));
            if(u.out.wheel) {
                ++rearCount;
                OK(ms>=400 && u.out.wheel==(dir>0?4u:8u) && u.out.send==!preview && u.out.slip<=9);
            }
        }
        OK(bool(rearCount)==rear);
        // Quick changes and normal bends crossing +180/-180.
        Controller s;
        for(int ms=0;ms<2500;ms+=dt,t+=dt) {
            const float a=std::sin(.01f*ms)*dir;
            const float h=180.f+8.f*a;
            s.step(q,make(t,h,h+2.f*a,speed,dir*std::cos(ms*.01f)));
            OK(!s.out.wheel);
        }
    }
    Options opt;opt.enabled=true;
    Controller e;
    auto slide=[&]() {
        e={};
        for(int t=0;t<500;t+=10) {
            e.step(opt,make(t,.06f*t,0,20,0));
            if(e.out.send) return uint32_t(t);
        }
        OK(false);return 0u;
    };
    auto t=slide(); e.step(opt,make(t,15,0,20,0));OK(!e.out.wheel);
    t=slide(); e.step(opt,make(t+200,15,0,20,0));OK(!e.out.wheel);
    t=slide(); e.step(opt,make(t+10,15,0,5,0));OK(!e.out.wheel&&e.state==State::Low);
    t=slide(); e.step(opt,make(t+10,15,0,-20,0));OK(!e.out.wheel);
    t=slide(); e.step(opt,make(t+10,15,0,NAN,0));OK(!e.out.wheel);
    t=slide(); e.step(opt,make(t+10,15,0,20,NAN));OK(!e.out.wheel);
    t=slide(); opt.enabled=false; e.step(opt,make(t+10,15,0,20,0));OK(!e.out.wheel&&e.state==State::Off);
    Lamp lamp;
    lamp.tick(100,true,false); OK(!lamp.visible(100));
    lamp.tick(120,true,true); OK(lamp.visible(121)); OK(lamp.visible(539)); OK(!lamp.visible(540));
    lamp.tick(550,true,true); lamp.tick(740,true,true); OK(lamp.start==550 && lamp.visible(1000));
    lamp.tick(760,false,true); OK(!lamp.visible(760));
    drive::wheelbrake::Request req{0x10000,0x20000,14,1,100,18,20.f};
    OK(req.valid(185) && !req.valid(186));req.bits=3;OK(!req.valid(105));req.bits=2;
    req.slip=36;OK(!req.valid(105));req.slip=0;OK(!req.valid(105));
    opt.enabled=true;
    std::mt19937 rnd(66);
    float course=0,heading=0;
    for(int i=0;i<200000;++i) {
        t+=rnd()%40+1;
        course+=float(int(rnd()%200)-100)/100.f;
        heading+=float(int(rnd()%300)-150)/100.f;
        opt.rear=(rnd()%3)==0;opt.monitor=(rnd()%5)==0;
        opt.angle=4+rnd()%13;opt.limit=3+rnd()%33;
        e.step(opt,make(t,heading,course,20,float(int(rnd()%201)-100)/100.f));
        const auto p=e.out;
        OK(!(p.send && opt.monitor) && !(p.wheel&(p.wheel-1u)) && p.slip>=0 && p.slip<=opt.limit);
        if(p.wheel>2)OK(opt.rear);
    }
    std::printf("PASS %d scenario sets and 200000 random updates, %d assertions\n",scenarios,checks);
}
