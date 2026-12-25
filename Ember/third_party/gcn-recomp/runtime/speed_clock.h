#pragma once
#include <cstdint>
namespace ember {
// Owned exclusively by the thread calling clock_pace. Never change guest
// timestamps or move scheduled interrupts when the player adjusts the cap.
struct SpeedClock {
    double rate=-1, virtualOrigin=0;
    int64_t realOrigin=0;
    int64_t delta(double guestNs, int64_t wallNs, double speed) {
        if(speed!=rate){
            rate=speed;
            virtualOrigin=guestNs;
            realOrigin=wallNs;
        }
        if(rate<=0)return 0;
        return int64_t((guestNs-virtualOrigin)/rate)-(wallNs-realOrigin);
    }
    void forgive(int64_t deltaNs){realOrigin-=deltaNs;}
};
}
