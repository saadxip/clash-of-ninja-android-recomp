#include "pacing.h"
#include <cassert>
#include <cstdio>
using namespace std::chrono;
int main(){
    using T=steady_clock::time_point;
    ember::PresentationClock c;
    for(int cap:{60,90,120,60}){
        int swaps=0,guest=0;
        bool pending=false;
        for(int i=0;i<3600;i++){
            auto now=T{}+nanoseconds(1000000000LL*i/360);
            if(i==0)c.select(cap,now);
            if(i%6==0){pending=true;guest++;}
            if(c.ready(pending,now)){
                c.presented(pending,now);swaps++;pending=false;
                assert(!c.ready(true,now));
            }
        }
        assert(swaps==cap*10&&guest==600);
        printf("PASS: 10 seconds, %d presentations, %d guest ticks\n",swaps,guest);
        assert(!c.ready(false,T{}+seconds(15)));
        c.presented(true,T{}+seconds(15));
        assert(c.deadline()>T{}+seconds(15));
    }
}
