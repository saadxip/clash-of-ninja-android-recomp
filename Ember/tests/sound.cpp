// Verify that the mod replaces the output rather than layering another song
// over the built-in stream. All inputs here are generated test samples.
#include "audio.cpp"
#include <cassert>
#include <cstdio>
#include <cstring>
static bool active=false,available=false,playing=true;
static int fetches=0;
bool (*ember_arena)()=[](){return active;};
bool (*ember_wind)(uint8_t*)=[](uint8_t* dst){
    if(!available)return false;
    memset(dst,0,4);memset(dst+4,0x21,28);
    ++fetches;return true;
};
bool iso_read(uint64_t,void* dst,uint32_t len){
    memset(dst,0,len);memset((char*)dst+4,0x43,len-4);return true;
}
uint32_t ai_volume_left(){return 255;}
uint32_t ai_volume_right(){return 255;}
bool ai_stream_playing(){return playing;}
uint32_t ai_stream_rate(){return 48000;}
int advanced=0;void ai_stream_advance(uint32_t n){advanced+=n;}
int main(){
    g_dtk.playing=true;g_dtk.len=20000;
    int16_t samples[96];
    auto check=[&](int l,int r){
        audio_render(samples,48);
        for(int i=0;i<48;i++){assert(samples[i*2]==l);assert(samples[i*2+1]==r);}
    };
    check(12288,16384);
    active=true;check(0,0);
    available=true;check(4096,8192);
    playing=false;check(4096,8192);
    active=false;playing=true;check(12288,16384);
    assert(fetches==4);
    for(int pct:{100,50,200,25,0,100}){
        audio_set_pitch(pct);advanced=0;
        check(12288,16384);
        assert(advanced==(pct?48*pct/100:48));
        active=true;fetches=0;advanced=0;check(4096,8192);
        assert(fetches==(advanced+27)/28);
        active=false;check(12288,16384);
    }
    puts("PASS: pitch resampling consumes the requested source frames, including neutral fallback.");
    puts("PASS: only Wind in a marked arena, missing Wind stays silent, original stream restored after exit.");
}
