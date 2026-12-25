#include "speed_clock.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>
int main(){
    ember::SpeedClock c;
    int64_t guest=3'600'000'000'000LL,wall=guest;
    for(int pct:{100,200,25,125,0,100,0,50,95,100}){
        double scale=pct*.01;
        assert(c.delta(guest,wall,scale)==0);
        for(int i=0;i<6000;++i){
            guest+=pct?100000LL*pct:30000000;
            wall+=10000000;
            auto debt=c.delta(guest,wall,scale);
            assert(debt>=-1&&debt<=1);
        }
        if(pct){
            wall+=1'500'000'000;
            auto debt=c.delta(guest,wall,scale);
            assert(debt<-1'499'999'998);
            c.forgive(debt);
            assert(c.delta(guest,wall,scale)==0);
            assert(c.delta(guest,wall-1000000,scale)==1000000);
        }
    }
    puts("PASS: speed changes after 1h, unlimited, return to 100%, stalled clock rebase, no timer jumps.");
}
