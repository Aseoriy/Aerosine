// Electronic stability control. All corrections are short-lived.
// Positive yaw is left. Positive drift means the car points left of its path.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include "drivetrain_logic.h"
namespace drive::stability {
struct Options {
    bool enabled=false, monitor=false, rear=false, panel=false, lamp=true;
    int angle=7, limit=18;
    bool power=true;
    int maxCut=75;
};
inline Options config;
void change();
const char* status();
std::string lastAction();
enum class State { Off, Waiting, Low, Paused, Ready, Over, Under, Recover, Fault };
inline const char* label(State state) {
    switch (state) {
    case State::Waiting: return "Waiting for wheels";
    case State::Low: return "Below 25 km/h";
    case State::Paused: return "Suspended";
    case State::Ready: return "Ready";
    case State::Over: return "Oversteer";
    case State::Under: return "Understeer";
    case State::Recover: return "Recovering";
    case State::Fault: return "Brake unavailable";
    default: return "Off";
    }
}
inline const char* name(unsigned mask) {
    return mask==1 ? "FL" : mask==2 ? "FR" : mask==4 ? "RL" : mask==8 ? "RR" : "--";
}
inline float steering(int stick, bool left, bool right) {
    if (left || right) return float(int(left)-int(right));
    const float v = std::clamp(-float(stick)/32767.f,-1.f,1.f);
    return std::copysign(std::max(0.f,std::abs(v)-.13f)/.87f,v);
}
// Stretch short corrections so even one physics step is visible. A dry
// run, or a request that never reached the wheel, must not light the lamp.
struct Lamp {
    uint64_t start=0, last=0;
    bool visible(uint64_t now) const { return last && now>=last && now-last<420; }
    void tick(uint64_t now, bool enabled, bool correcting) {
        if (!enabled || !now || now<last) { *this={}; return; }
        if (!correcting) return;
        if (!visible(now)) start=now;
        last=now;
    }
};
struct Sample {
    uint32_t clock=0;
    float fx=0, fy=0, vx=0, vy=0, steer=0;
};
struct Output {
    unsigned wheel=0;
    int slip=0;
    bool send=false;
};
struct Controller {
    State state=State::Off;
    Output out{};
    float yaw=0, drift=0, growth=0, steer=0, desired=0;
    float lastX=0,lastY=0,lastAngle=0;
    uint32_t last=0;
    int age=0, held=0, pulse=0, rest=0, rearWait=0, steeringMs=0;
    unsigned candidate=0;
    int heldDirection=0;
    bool tracking=false;
    void reset(State s) { *this={}; state=s; }
    void stop(int pause) {
        if (out.wheel) { rest=pause; rearWait=550; }
        pulse=held=0;
        candidate=0;
        out={};
    }
    void step(const Options& cfg, const Sample& v) {
        if (!cfg.enabled) return reset(State::Off);
        const float n=v.fx*v.fx+v.fy*v.fy;
        const float v2=v.vx*v.vx+v.vy*v.vy;
        if (!(n>.97f && n<1.03f && v2>=0 && v2<22500 && std::abs(v.steer)<=1.f))
            return reset(State::Paused);
        const float speed=std::sqrt(v2);
        if (speed < 25.f/3.6f) return reset(State::Low);
        const float fwd=v.vx*v.fx+v.vy*v.fy;
        if (fwd<.35f*speed) return reset(State::Paused);
        const float rad=57.29577951f;
        const float angle=std::atan2(v.vx*v.fy-v.vy*v.fx,fwd)*rad;
        const uint32_t delta=v.clock-last;
        if (!tracking || delta>150) {
            reset(State::Ready); tracking=true;
            last=v.clock; lastX=v.fx; lastY=v.fy; lastAngle=drift=angle; steer=v.steer;
            return;
        }
        // Never renew a demand on a frozen game clock.
        if (!delta) { stop(90); state=State::Paused; return; }
        const int dt=int(delta);
        const float turn=std::atan2(lastX*v.fy-lastY*v.fx,lastX*v.fx+lastY*v.fy)*rad*1000.f/dt;
        const float rate=(angle-lastAngle)*1000.f/dt;
        if (std::abs(turn)>390.f || std::abs(rate)>450.f) return reset(State::Paused);
        lastX=v.fx; lastY=v.fy; lastAngle=angle; last=v.clock;
        const float k=1.f-std::exp(-float(dt)/45.f);
        yaw+=k*(turn-yaw); growth+=k*(rate-growth); drift+=k*(angle-drift);
        steer+=k*(v.steer-steer);
        age=std::min(2000,age+dt);
        rearWait=std::max(0,rearWait-dt); rest=std::max(0,rest-dt);
        // Intent estimate from stick/keys, not a road-wheel angle.
        desired=steer*std::clamp(650.f/speed,9.f,58.f);
        const int dir=steer>.72f ? 1 : steer<-.72f ? -1 : 0;
        steeringMs=dir && dir==heldDirection ? std::min(2000,steeringMs+dt) : 0;
        heldDirection=dir;
        state=State::Ready;
        const bool rapid=std::abs(drift)>cfg.angle+2.f && drift*growth>0.f && std::abs(growth)>35.f;
        // The shorter warm-up is for starting a pulse. Always recompute
        // a running pulse if growth eases during the first 135 ms.
        if (!out.wheel && (age<(rapid ? 65 : 135) || rest)) {
            if (rest) state=State::Recover;
            return;
        }
        const float threshold=float(std::clamp(cfg.angle,4,16));
        const int limit=std::clamp(cfg.limit,3,35);
        const int sign=drift>=0.f ? 1 : -1;
        const float away=growth*sign, spin=yaw*sign, excess=(yaw-desired)*sign;
        const float error=std::abs(drift);
        const unsigned front=sign>0 ? 2u : 1u;
        const bool ongoing=out.wheel==front;
        const bool drifting=error >= threshold*(ongoing?.68f:1.f) && spin>3.f &&
            away>(ongoing?-6.f:-1.f) && (excess>5.f || away>9.f || error>threshold+5.f);
        // Rear intervention is opt-in. Avoid using it as steering help on
        // every bend, during a reversal or immediately after a front pulse.
        const bool pushing=cfg.rear && dir && dir*v.steer>.65f && steeringMs>=400 && !rearWait &&
            error<3.8f && std::abs(growth)<9.f && yaw*dir>.8f &&
            yaw*dir<std::abs(desired)*(out.wheel>=4?.66f:.48f);
        const unsigned next=drifting ? front : pushing ? (dir>0 ? 4u : 8u) : 0u;
        if (out.wheel && (out.wheel!=next || pulse+dt>180)) {
            stop(rapid && drifting && out.wheel==front ? 45 : 90); state=State::Recover; return;
        }
        if (!next) { stop(90); return; }
        if (candidate!=next) { candidate=next; held=0; }
        held=std::min(500,held+dt);
        if (!out.wheel && held<(drifting?(rapid?16:35):60)) return;
        const float severity=drifting
            ? std::clamp(.24f+(error-threshold)*.06f+std::max(0.f,away)*.011f,.15f,1.f)
            : std::clamp(.5f-std::abs(yaw/desired)*.55f,.15f,.45f);
        const int target=std::clamp(int(std::lround(limit*severity)),2,limit);
        pulse+=dt;
        const int ramp=std::max(2,int(std::lround(pulse*(rapid?.29f:.18f))));
        out={next,std::min(target,ramp),!cfg.monitor};
        state=drifting ? State::Over : State::Under;
    }
};
// Resolve the reference from the forward component of travel. During a
// slide the speedometer includes lateral velocity that does not roll tyres.
inline float rollingSpeed(float speed, float forward) {
    if (!(speed >= 6.f && speed < 150.f && forward > 0.f && std::isfinite(forward))) return 0.f;
    return std::clamp(forward,6.f,speed);
}

// Powered oversteer only. Rate-limit a ceiling on driver demand, not a
// multiplier on TCS output. Braking and pedal release always take priority.
struct Power {
    float cut=0.f, applied=0.f;
    uint64_t previous=0;
    int grace=0;
    void tick(const Options& cfg, const Controller& e, bool physical,
              const Input& x, float drivenSpin, Command& cmd) {
        if (!cfg.enabled || cfg.monitor || !cfg.power || !physical || !e.tracking ||
            e.state==State::Paused || e.state==State::Under || !x.time ||
            !(x.gas>=.20f && x.gas<=1.f) || !(x.brake>=0.f && x.brake<.10f) ||
            x.hand || x.clutch || x.neutral || x.current<=0 || x.target<0 ||
            cmd.neutral || cmd.disengage || cmd.stage || cmd.launched || cmd.assisting || cmd.stall ||
            (cmd.overrideGas && !(cmd.gas>0.f && cmd.gas<=1.f))) {
            *this={}; return;
        }
        if (x.time<previous || x.time-previous>130) *this={};
        const int dt = previous ? int(std::min<uint64_t>(x.time-previous,50)) : 16;
        previous=x.time;
        applied=0.f;
        const float angle=std::abs(e.drift);
        const float growth=e.drift>=0.f ? e.growth : -e.growth;
        const float threshold=float(std::clamp(cfg.angle,4,16));
        const float spin=std::isfinite(drivenSpin) ? std::clamp((drivenSpin-.18f)/.65f,0.f,1.f) : 0.f;
        // Don't cancel the cut in the short gap between wheel pulses.
        const bool front=e.out.send && (e.out.wheel==1 || e.out.wheel==2);
        if(front) grace=180;
        else grace=std::max(0,grace-dt);
        const bool poweredSlide=angle>threshold+4.f && growth>=-4.f && spin>.1f && e.age>=80;
        const bool ongoing=angle>=threshold*.65f && growth>-14.f && (grace>0 || poweredSlide);
        const float maxCut=.01f*std::clamp(cfg.maxCut,0,90);
        const float severity=std::clamp(.24f+.045f*(angle-threshold)+.005f*std::max(0.f,growth)+.42f*spin,0.f,1.f);
        const float goal=ongoing ? maxCut*severity : 0.f;
        cut+=std::clamp(goal-cut,-.0024f*dt,.0085f*dt);
        cut=std::clamp(cut,0.f,maxCut);
        if (cut<.005f) {cut=0; return;}
        const float ceiling=1.f-cut;
        const float requested=cmd.overrideGas ? std::min(cmd.gas,x.gas) : x.gas;
        if (requested<=ceiling+.001f) return;
        cmd.throttle(ceiling);
        cmd.escLimit=true;
        cmd.tractionMs=std::clamp(dt+dt/2+5,20,55);
        applied=x.gas-ceiling;
    }
};
} // namespace drive::stability
