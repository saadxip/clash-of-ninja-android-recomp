#include "disc.h"
#include <array>
#include <cmath>
#include <fstream>
#include <algorithm>
namespace ember {
namespace {
struct Ima {
    int sample=0,index=0;
    int step(int nibble){
        static constexpr int delta[]={-1,-1,-1,-1,2,4,6,8};
        static constexpr int table[]={7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,
            34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,
            209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,
            1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,
            4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,
            13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
        int s=table[index],d=(s>>3)+((nibble&4)?s:0)+((nibble&2)?s>>1:0)+((nibble&1)?s>>2:0);
        index=std::clamp(index+delta[nibble&7],0,88);
        return sample=std::clamp(sample+((nibble&8)?-d:d),-32768,32767);
    }
};
// Fit a predictor and quantizer per channel per 28-sample DTK block.
struct History {
    int x=0,y=0;
    int predict(int filter)const{
        static constexpr int a[]={0,60,115,98},b[]={0,0,-52,-55};
        return std::clamp((a[filter]*x+b[filter]*y+32)>>6,-2097152,2097151);
    }
    int encode(const int* samples,B* buf,int side){
        L best=~L(0); History result; int header=0;
        for(int f=0;f<=3;f++){
            int peak=1,prev=x>>6,prev2=y>>6;
            for(int i=0;i<28;i++){
                int v=samples[i];
                peak=std::max(peak,std::abs(v-(History{prev*64,prev2*64}.predict(f)>>6)));
                prev2=prev;prev=v;
            }
            int q=0;while(q<12 && (4096>>(q+1))*7>=peak)++q;
            for(int shift=std::max(0,q-1);shift<=std::min(12,q+1);shift++){
                History h=*this; B tmp[28]; L err=0; int unit=4096>>shift;
                for(int i=0;i<28;i++){
                    int base=h.predict(f),d=samples[i]*64-base;
                    int bit=std::clamp((d+(d>=0?32:-32)*unit)/(64*unit),-8,7);
                    tmp[i]=bit&15;
                    h.y=h.x;h.x=base+bit*(64*unit);
                    int64_t diff=samples[i]-std::clamp(h.x>>6,-32768,32767);
                    err+=diff*diff;
                }
                if(err<best){
                    best=err;result=h;header=f*16+shift;
                    for(int i=0;i<28;i++)buf[i]=(buf[i]&(side?15:240))|(tmp[i]<<(4*side));
                }
            }
        }
        *this=result;return header;
    }
};
struct Track {
    std::ofstream out;
    History history[2];
    int samples[2][28]{},used=0,rate,phase=48000,lastL=0,lastR=0;
    L count=0;
    Track(const char* path,int hz):out(path,std::ios::binary),rate(hz){need(out.good(),"Track write failed");}
    void push(int l,int r){
        samples[0][used]=l;samples[1][used]=r;
        need(++count<=48000*1200,"Track over 20 minutes");
        if(++used==28){
            B bytes[32]{};
            for(int c=0;c<2;c++)bytes[c]=bytes[c+2]=history[c].encode(samples[c],bytes+4,c);
            out.write((char*)bytes,32);need(out.good(),"No space for track");used=0;
        }
    }
    void pcm(int l,int r){
        while(phase<=48000){
            push(lastL+int(int64_t(l-lastL)*phase/48000),lastR+int(int64_t(r-lastR)*phase/48000));
            phase+=rate;
        }
        phase-=48000;lastL=l;lastR=r;
    }
};
}
void convertPcm(const char* source,const char* dest,int channels,int rate){
    need((channels==1||channels==2)&&rate>=8000&&rate<=96000);
    std::ifstream in(source,std::ios::binary|std::ios::ate);
    auto size=in.tellg();
    need(size>0&&size<=256LL*1024*1024&&size%(channels*2)==0);
    in.seekg(0);Track track(dest,rate);
    std::array<B,32768> block{};
    while(in){
        in.read((char*)block.data(),block.size());
        auto bytes=in.gcount();need(bytes%(channels*2)==0);
        for(int i=0;i<bytes;i+=channels*2){
            int l=int16_t(block[i]|(block[i+1]<<8));
            int r=channels==1?l:int16_t(block[i+2]|(block[i+3]<<8));
            track.pcm(l,r);
        }
    }
    need(in.eof()&&track.count>0);
    while(track.used)track.push(0,0);
    track.out.close();need(track.out.good());
}
void convert(Disc& disc,const char* path){
    auto [start,size]=disc.ending;
    need(size>=68,"ending.h4m not found");
    L pos=start,end=start+size;
    auto take=[&](size_t n){need(n<=end-pos,"Truncated HVQM4");pos+=n;return disc.get(pos-n,n);};
    auto h=take(68);std::string magic((char*)h.data(),9);
    need((magic=="HVQM4 1.3"||magic=="HVQM4 1.5")&&be(&h[16])==68,"Unsupported HVQM4 header");
    U rate=be(&h[64]),blocks=be(&h[24]);
    need(h[60]==2&&h[61]==16&&!(h[62]&127)&&rate>=8000&&rate<=96000,"Need stereo HVQM4 IMA");
    need(blocks&&blocks<100000 && be(&h[20])<=end-pos,"Bad movie length");
    Track trk(path,rate);Ima channel[2];U frames=0;
    for(U i=0;i<blocks;i++){
        auto b=take(20);L limit=pos+be(&b[4]);need(limit<=end);
        while(pos<limit){
            need(limit-pos>=8);
            auto f=take(8);U length=be(&f[4]),mode=be(f.data())&65535;
            need(length<=limit-pos);
            if(f[0]||f[1]){pos+=length;continue;} // skip video, no frame decode
            need(length>=4&&length<=4*1024*1024&&mode>=1&&mode<=3,"Unknown HVQM4 audio");
            auto a=take(length);U samples=be(a.data())>>((h[62]&128)?1:0);
            U stride=mode==1?2:mode==3?3:0,limitBytes=4+(length-4)/(1+h[63]);
            need(samples && 4+2*stride+L(samples)-(stride?1:0)<=limitBytes,"Truncated IMA");
            if(stride){
                for(int c=0;c<2;c++){
                    const B* p=&a[4+(1-c)*stride];
                    int v=int16_t(p[0]*256+p[1]),index=stride==2?p[1]&127:p[2];
                    need(index<=88,"Invalid IMA index");
                    channel[c]={stride==2?v&~127:v,index};
                }
                trk.pcm(channel[0].sample,channel[1].sample);--samples;
            }
            for(U j=0;j<samples;j++){
                B n=a[4+stride*2+j];trk.pcm(channel[0].step(n&15),channel[1].step(n>>4));
            }
            ++frames;
        }
    }
    need(trk.count&&frames==be(&h[32]),"Incomplete audio track");
    while(trk.used)trk.push(0,0);
    trk.out.close();need(trk.out.good(),"TRK write error");
}
}
