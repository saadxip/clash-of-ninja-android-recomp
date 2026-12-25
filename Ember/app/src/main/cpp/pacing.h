#pragma once
#include <chrono>
#include <algorithm>
namespace ember {
// This clock only owns the EGL deadline. Guest timing and audio never consume it.
class PresentationClock {
    using Clock=std::chrono::steady_clock;
    using Time=Clock::time_point;
    using Duration=Clock::duration;
    Time next{},lastAccepted{};
    Duration interval{};
    int hz=0;
    bool accepted=false;
public:
    void select(int rate,Time now){
        rate=std::clamp(rate,1,120);
        if(hz==rate)return;
        hz=rate;next=now;
        interval=std::chrono::duration_cast<Duration>(std::chrono::duration<double>(1./hz));
    }
    // At 120 Hz drain immediately on the last millisecond, then sleep to the
    // actual presentation boundary rather than spinning or submitting early.
    int waitMs(Time now)const{
        if(hz>=110&&accepted&&next>now&&next-now<=std::chrono::milliseconds(1))return 0;
        return hz>=80?1:2;
    }
    Time deadline()const{return next;}
    bool ready(bool fresh,Time now)const{
        if(now<next||!hz)return false;
        return fresh||(accepted&&hz>60&&now-lastAccepted<=std::chrono::milliseconds(40));
    }
    void presented(bool fresh,Time now){
        if(fresh){accepted=true;lastAccepted=now;}
        next+=interval;
        if(next<=now)next=now+interval; // skip missed slots, never burst
    }
};
}
