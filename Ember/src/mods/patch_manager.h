#pragma once
#include "patch_api.h"
#include <filesystem>
#include <array>
#include <mutex>
#include <string>
namespace ember {
class PatchManager {
    std::array<void*,4> handles{};
    mutable std::mutex lock;
    PatchState active{1,0,0,0,1,1,1,1,1};
public:
    PatchManager()=default;
    PatchManager(const PatchManager&)=delete;
    ~PatchManager();
    // The library directory is trusted by the host, never taken from patches.ini.
    bool reload(const std::filesystem::path& ini,const std::filesystem::path& libraryDir,std::string& error);
    PatchState snapshot() const;
    void unload();
};
// Game-specific 30 Hz hooks consume these ticks, never speed up the guest clock.
struct FrameTimer {
    double accumulator=0;
    int advance(const PatchState& s,double elapsedSeconds){
        if(elapsedSeconds<=0)return 0;
        double frames=elapsedSeconds*(s.target_fps?s.target_fps:30);
        accumulator+=frames*double(s.dt_scale);
        int steps=int(accumulator+0.00001);
        accumulator-=steps;return steps;
    }
};
}
