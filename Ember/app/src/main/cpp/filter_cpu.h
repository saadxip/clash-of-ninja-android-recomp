#pragma once
#include <algorithm>
#include <cstdint>
#include <vector>

namespace ember {
// Equivalent of detail.comp for devices where Vulkan compute is unavailable.
// Read the original neighborhood, preserve every alpha value, and only write
// after a full scan. Called once per eligible GX upload, never per draw.
inline bool detailCpu(uint32_t* rgba, int w, int h, int tier) {
    if (!rgba || w < 1 || h < 1 || w > 1024 || h > 1024 || tier < 0 || tier > 4)
        return false;
    const int gains[] = {-15, -6, 8, 16, 25};
    const int gain = gains[tier];
    thread_local std::vector<uint32_t> scratch;
    scratch.resize(size_t(w)*h);
    for (int y=0; y<h; ++y) {
        auto mid = rgba+y*w;
        auto up = rgba+std::max(y-1,0)*w;
        auto down = rgba+std::min(y+1,h-1)*w;
        for (int x=0; x<w; ++x) {
            int left=std::max(x-1,0), right=std::min(x+1,w-1);
            uint32_t result=mid[x]&0xff000000u;
            for (int shift=0; shift<24; shift+=8) {
                auto c=[shift](uint32_t v){return int((v>>shift)&255);};
                int center=c(mid[x]);
                int axis=c(mid[left])+c(mid[right])+c(up[x])+c(down[x]);
                int sum=tier==4 ? 3*axis+c(up[left])+c(up[right])+c(down[left])+c(down[right]) : 4*axis;
                int value=std::clamp(center*1600+gain*(16*center-sum),0,255*1600);
                result|=uint32_t((value+800)/1600)<<shift;
            }
            scratch[y*w+x]=result;
        }
    }
    std::copy_n(scratch.data(),size_t(w)*h,rgba);
    return true;
}
}
