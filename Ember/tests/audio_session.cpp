#include "disc.h"
#include <cstdio>
#include <fstream>
#include <cassert>
#include <filesystem>
using namespace ember;
int main(){
    for(int channels:{1,2})for(int rate:{16000,44100,48000}){
        std::ofstream pcm("track.pcm",std::ios::binary);
        for(int i=0;i<rate/10;i++)for(int j=0;j<channels;j++){
            int s=((i%128)-64)*300;
            pcm.put(s&255);pcm.put((s>>8)&255);
        }
        pcm.close();
        convertPcm("track.pcm","temp.trk",channels,rate);
        assert(std::filesystem::file_size("temp.trk")==((4800+27)/28)*32);
        std::ifstream f("temp.trk",std::ios::binary);unsigned char b[32];int n=0;
        while(f.read((char*)b,32)){
            assert(b[0]==b[2]&&b[1]==b[3]&&b[0]<64&&b[1]<64);n++;
        }
        assert(n==172);
    }
    bool failed=false;
    try{convertPcm("track.pcm","bad.trk",3,44100);}catch(...){failed=true;}
    assert(failed);
    puts("PASS: mono and stereo fallback PCM to DTK at 16, 44.1 and 48 kHz, malformed input rejected.");
}
