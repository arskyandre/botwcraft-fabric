// From the Cemu bridge (../botw-live-bridge/live_target.h) but for the bounds of the delay.
#pragma once
// Minecraft's 20 Hz physics ticks interpolated on this game's clock. Ported
// from SkyCraft's Skyrim plugin (skse/src/Game.cpp): a short history of
// ticks, their stamps corrected to the tick rhythm, sampled slightly in the
// past so that the next tick has arrived before it is needed. Interpolation
// only, never extrapolation, so nothing overshoots when the velocity changes.
// Before, the single newest tick was interpolated over the 50 ms after its
// stamp; it reached the bridge a median 52 ms after that stamp (route-42), so
// three writes in four sat on the tick's end position and the body moved in
// 20 Hz steps.
// SkyCraft bounds the delay to 4..30 ms (a game at 60 frames a second or more); the Cemu bridge, at 30, to 4..80.
// Here up to 45, so that 30 frames a second still work.
// Owned by the selected controller update (one game thread).
namespace tickClock {
struct Tick {botwcraft::proto::McState s;int64_t at=0;int slots=1;};
constexpr double kMinDelayMs=4,kMaxDelayMs=45,kHitchMs=60;
static std::deque<Tick> history;static int outliers=0;static double delayMs=10;
static std::array<double,40> due{};static size_t dueNext=0;static bool dueInit=false;static int64_t lastFrame=0;
static std::atomic<uint64_t> frames{0},lateFrames{0},ticksSeen{0};
static void reset(){history.clear();outliers=0;delayMs=10;dueInit=false;dueNext=0;lastFrame=0;}
// Feeds the latest state and samples the feet (MC space) and eye height at
// now - delay. `used` is the tick sampled; `ticks` is the position within it
// (above 1 with no later tick: the player stands on its end this frame).
static bool sample(const botwcraft::proto::McState& mc,int64_t now,int64_t frequency,double feet[3],double& eye,botwcraft::proto::McState& used,double& ticks){
    if(!mc.tickQpc||!(mc.tickMs>0)||frequency<=0)return false;
    const double perMs=double(frequency)/1000;const int64_t period=std::max<int64_t>(1,std::llround(double(mc.tickMs)*perMs));
    if(history.empty()||history.back().s.tickQpc!=mc.tickQpc){
        if(!history.empty()&&mc.tickQpc<history.back().s.tickQpc)reset(); // Minecraft restarted
        Tick tick{mc,mc.tickQpc,1};
        if(!history.empty()){
            auto& last=history.back();
            const int64_t n=std::llround(double(mc.tickQpc-last.at)/double(period)),err=mc.tickQpc-(last.at+n*period);
            if(n==0&&last.slots>=2){
                // Two ticks in one Minecraft frame and both seen: the first carries the second's stamp.
                last.at-=period;last.slots-=1;tick.at=last.at+period;
            }else if(n>=1&&n<=10&&std::abs(err)<period*3/10){
                tick.at=last.at+n*period+err/16;tick.slots=int(n);outliers=0; // the rhythm is exact; the stamps are noisy
            }else if(n<=10&&++outliers<3){
                tick.slots=int(std::max<int64_t>(n,1));tick.at=last.at+tick.slots*period; // one odd stamp: keep the rhythm
            }else outliers=0; // rhythm lost (a pause, a new tick rate): start from this stamp
        }
        // Was it already due on the previous frame? Then that frame had to wait for it.
        if(lastFrame){
            if(!dueInit){due.fill(delayMs-1);dueInit=true;}
            const double dueMs=double(lastFrame-tick.at)/perMs;
            if(dueMs<kHitchMs)due[dueNext++%due.size()]=dueMs;
        }
        history.push_back(tick);if(history.size()>8)history.pop_front();++ticksSeen;
    }
    // The delay follows how late ticks have been over the last 2 s: it grows
    // 2 % slower than real time and shrinks 0.2 % faster.
    const double frameMs=lastFrame?double(now-lastFrame)/perMs:0;lastFrame=now;
    if(dueInit){
        const double target=std::clamp(*std::max_element(due.begin(),due.end())+1,kMinDelayMs,kMaxDelayMs),dt=std::min(frameMs,100.)/1000;
        delayMs=target>delayMs?std::min(target,delayMs+20*dt):std::max(target,delayMs-2*dt);
    }
    const int64_t at=now-std::llround(delayMs*perMs);
    size_t i=0;for(size_t k=history.size();k-->0;)if(history[k].at<=at){i=k;break;}
    const Tick& tick=history[i];const Tick* next=i+1<history.size()?&history[i+1]:nullptr;
    ticks=double(at-tick.at)/double(period);const double t=std::clamp(ticks,0.,1.);const auto& s=tick.s;
    feet[0]=s.prevX+(s.curX-s.prevX)*t;feet[1]=s.prevY+(s.curY-s.prevY)*t;feet[2]=s.prevZ+(s.curZ-s.prevZ)*t;
    eye=s.tickEyeO+(s.tickEye-s.tickEyeO)*t;
    if(ticks>1&&next){
        // Past this tick's end and the next one known starts later: Minecraft ran a tick that was
        // never seen. Carry on from this tick's end to the next one's start.
        const auto& n=next->s;const double gap=double(next->at-(tick.at+period));
        const double u=gap>0?std::clamp(double(at-(tick.at+period))/gap,0.,1.):1;
        feet[0]=s.curX+(n.prevX-s.curX)*u;feet[1]=s.curY+(n.prevY-s.curY)*u;feet[2]=s.curZ+(n.prevZ-s.curZ)*u;
        eye=s.tickEye+(n.tickEyeO-s.tickEye)*u;
    }else if(ticks>1)++lateFrames;
    used=s;++frames;return true;
}
}
