#include <compute.cpp>
#include <cassert>
#include "filter_cpu.h"
#include <cstdlib>
#include <cstdio>
int main(int argc,char** argv){
    assert(argc==2);
    auto get=entry(dlopen(argv[1],RTLD_NOW|RTLD_LOCAL));assert(get);
    assert(filter.open(get,0));
    uint32_t pixels[13*13]{};
    int previous=-1;
    for(int quality=0;quality<5;quality++){
        memset(pixels,0,sizeof(pixels));pixels[84]=0x7f808080;
        assert(filter.run(pixels,13,13,quality));
        assert((pixels[84]>>24)==127);
        int c=pixels[84]&255;assert(c>previous);previous=c;
        printf("%d %08x\n",quality,pixels[84]);
    }
    assert(pixels[84]==0x7fa0a0a0);
    for (int quality=0;quality<5;quality++) {
        uint32_t cpu[13*13]{};
        for(int k=0;k<169;k++)cpu[k]=pixels[k]=unsigned(k)*0x14bcd129u;
        assert(filter.run(pixels,13,13,quality));
        assert(ember::detailCpu(cpu,13,13,quality));
        for(int k=0;k<169;k++){
            for(int s=0;s<24;s+=8)assert(abs(int((cpu[k]>>s)&255)-int((pixels[k]>>s)&255))<=1);
            assert((cpu[k]>>24)==(pixels[k]>>24));
        }
    }
    assert(!ember::detailCpu(pixels,1025,1,1));
    puts("PASS: Vulkan and CPU fallback agree across five tiers and all four edges within one RGB step; alpha exact.");
    assert(!filter.run(pixels,0,13,0)&&!filter.run(pixels,1025,1,0)&&!filter.run(pixels,13,13,5));
}
