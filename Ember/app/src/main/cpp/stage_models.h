#pragma once
#include "disc.h"
#include <algorithm>
#include <atomic>
#include <array>
#include <cstring>
#include <span>
#include <map>
#include <string>
#include <cctype>

namespace ember {
// Reference for container fields and stage model names: GNTool and
// Naruto-GNT-Modding. No game bytes are included in the application.
class StageModels {
    using View=std::span<const B>;
    struct Image {U descriptor, pixels, length; B role;};
    std::array<Bytes,3> model;
    std::map<L,std::vector<Image>> images;
    static constexpr U MaxModel=12*1024*1024;
    static L key(U fmt,U w,U h){return (L(fmt)<<32)|(w<<16)|h;}
    static U extent(U f,U w,U h){
        if(w<16||h<16||w>1024||h>1024)return 0;
        U x=4,y=4,size=32;
        switch(f){
            case 0:case 8:case 14:x=8;y=8;break;
            case 1:case 2:case 9:x=8;break;
            case 3:case 4:case 5:case 10:break;
            case 6:size=64;break;
            default:return 0;
        }
        return ((w+x-1)/x)*((h+y-1)/y)*size;
    }
    static U word(View s,U off){
        need(off<=s.size()&&s.size()-off>=4,"Invalid stage offset");
        return be(s.data()+off);
    }
    // Eighting PRS uses MSB-first control bits, 8-bit short and 13-bit
    // long backreferences. Overlap is intentional. The output size is exact.
    static Bytes expand(View in,U size){
        need(size>=32&&size<=MaxModel&&!in.empty());
        if(in.size()==size)return Bytes(in.begin(),in.end());
        Bytes out;out.reserve(size);
        size_t cursor=0;unsigned mask=0,flags=0;
        auto next=[&]()->U{need(cursor<in.size(),"Truncated PRS");return in[cursor++];};
        auto bit=[&]()->U{
            if(!mask){flags=next();mask=128;}
            bool v=flags&mask;mask>>=1;return v;
        };
        while(out.size()<size){
            if(bit()){out.push_back(next());continue;}
            U distance,n;
            if(bit()){
                U pair=next()<<8;pair|=next();distance=8192-(pair>>3);
                n=(pair&7)?(pair&7)+2:next()+1;
            }else{
                U high=bit();n=2+2*high+bit();distance=256-next();
            }
            need(distance<=out.size()&&n<=size-out.size(),"Invalid PRS run");
            while(n--)out.push_back(out[out.size()-distance]);
        }
        return out;
    }
    void index(B role){
        View s=model[role];
        U length=word(s,0),body=word(s,4),n=word(s,8);
        need(length<=s.size()&&length>=32&&body<=length-32&&n<131072&&n<=(length-32-body)/4);
        U accepted=0;
        for(U i=0;i<n;i++){
            U ref=word(s,32+body+4*i);
            if(ref>body||body-ref<24||(ref&3))continue;
            U a=32+ref,ptr=word(s,a),dims=word(s,a+4),fmt=word(s,a+8);
            U w=dims>>16,h=dims&65535,bytes=extent(fmt,w,h);
            if(!bytes||ptr>=body||bytes>body-ptr||word(s,a+12)>1||(ptr&3))continue;
            if(ptr<ref+24&&ref<ptr+bytes)continue;
            need(++accepted<=512,"Too many stage images");
            images[key(fmt,w,h)].push_back({a,ptr+32,bytes,role});
        }
    }
    static B entryRole(std::string name,int slot){
        for(auto& c:name)c=c=='\\'?'/':(char)std::tolower((unsigned char)c);
        if(name.starts_with("files/"))name.erase(0,6);
        auto slash=name.find_last_of('/');
        if(slash!=std::string::npos){
            auto dir=name.substr(0,slash);
            auto id=std::to_string(1000+slot).substr(1);
            if(dir!="stg/"+id&&dir!="tg/"+id&&dir!="g/"+id&&dir!=id)return 0;
            name.erase(0,slash+1);
        }
        if(name=="0100.dat")return 1;
        if(name=="0000.dat")return 2;
        return 0; // no collision or fighter data
    }
    bool parse(View s,int slot,U stride){
        U count=word(s,4),declared=word(s,12);
        need(slot>=1&&slot<=999&&count&&count<=2048&&16+count*stride<=s.size());
        if(declared)need(declared<=s.size()&&declared>=16+count*stride);
        for(U i=0;i<count;i++){
            U at=16+i*stride,field=at+stride-12;
            const char* name=(const char*)s.data()+at;
            B role=entryRole(std::string(name,strnlen(name,stride-16)),slot);
            if(!role)continue;
            U off=word(s,field),size=word(s,field+4),expanded=word(s,field+8);
            need(off>=16+count*stride&&off<s.size()&&size<=s.size()-off);
            need(model[role].empty(),"Duplicate stage model");
            model[role]=expand(s.subspan(off,size),expanded);
            index(role);
        }
        return !images.empty();
    }
public:
    bool load(View data,int slot){
        for(U stride:{32u,48u}){
            StageModels tmp;
            try{if(tmp.parse(data,slot,stride)){*this=std::move(tmp);return true;}}
            catch(const std::exception&){}
        }
        *this={};return false;
    }
    int available()const{
        int mask=0;
        for(auto& group:images)for(auto& im:group.second)mask|=im.role;
        return mask;
    }
    // HSD may have replaced a file-relative pointer with its guest address.
    // Check both the actual texels and the descriptor at its model-relative
    // position. Identical pixels in some other allocation are insufficient.
    B identify(const B* ram,U size,U addr,U fmt,U w,U h)const{
        if(!ram||addr>=size||w>1024||h>1024)return 0;
        auto it=images.find(key(fmt,w,h));if(it==images.end())return 0;
        B role=0;
        for(auto& im:it->second){
            if(im.length>size-addr||addr<im.pixels)continue;
            const auto& dat=model[im.role];U start=addr-im.pixels;
            if(dat.size()>size-start)continue;
            auto d=ram+start+im.descriptor;
            if(memcmp(d+4,dat.data()+im.descriptor+4,12))continue;
            U pointer=be(d);
            bool relocated=pointer==(0x80000000|addr)||pointer==(0xc0000000|addr);
            if(!relocated&&(pointer!=im.pixels-32||memcmp(ram+start,dat.data(),16)))continue;
            if(memcmp(ram+addr,dat.data()+im.pixels,im.length))continue;
            if(role&&im.role!=role)return 0;
            role=im.role;
        }
        return role;
    }
};

// Keep at most one ordinary arena index for compressed, relocated data.
// Observation is cheap even with all cuts off. Only lookups with an enabled
// cut read the archive. DiscFile references belong to the immutable disc FST.
class CurrentStageIndex {
    std::atomic<const DiscFile*> observed{nullptr};
    const DiscFile* cached=nullptr;
    StageModels index;
    std::mutex lock;
public:
    static unsigned slot(const std::string& path){
        if(!path.starts_with("fpack/stg/")||!path.ends_with(".fpk")||path.size()<15)return 0;
        std::string stem=path.substr(10,path.size()-14);
        auto number=stem.find_first_of("0123456789");
        if(number==std::string::npos)return 0;
        auto name=stem.substr(0,number);
        if(!name.empty()&&(name.back()=='_'||name.back()=='-'))name.pop_back();
        if(!name.empty()&&name!="st"&&name!="stg"&&name!="stage"&&name!="s"&&name!="arena")return 0;
        auto digits=stem.substr(number);
        if(digits.size()==7&&digits.ends_with("0000"))digits.resize(3);
        if(digits.size()>3)return 0;
        unsigned id=0;
        for(char c:digits){
            if(c<'0'||c>'9')return 0;
            id=id*10+(c-'0');
        }
        return id;
    }
    void observe(const std::vector<DiscFile>& files,L address,U length){
        if(!length)return;
        for(const auto& f:files){
            if(address<f.offset||address-f.offset>=f.size||f.path=="fpack/stg/cmn0000.fpk")continue;
            observed.store(&f);
            return;
        }
    }
    template<class Reader>
    bool matches(Reader&& read,const B* ram,U size,U addr,U fmt,U w,U h){
        const auto* file=observed.load();
        if(!file||w<16||h<16)return false;
        std::lock_guard guard(lock);
        if(file!=cached){
            cached=file;index={};
            const auto id=slot(file->path);
            if(id&&file->size<=32*1024*1024){
                try{index.load(read(file->offset,file->size),int(id));}
                catch(const std::exception&){index={};}
            }
        }
        return index.identify(ram,size,addr,fmt,w,h)!=0;
    }
};

inline int loadStageModels(Disc& disc,const VfsHook& mount,StageModels& out){
    if(!mount.mod()||mount.overrides())return 0;
    for(const auto& f:disc.stages)if(f.path==mount.stagePath()&&f.size<=32*1024*1024){
        try{
            // This private inspection must not activate the stage or its music.
            auto data=disc.get(f.offset,f.size);
            auto stem=f.path.substr(10,f.path.size()-14);
            int slot=mount.mod();
            if(stem.size()==7&&stem.substr(3)=="0000")stem.resize(3);
            auto at=stem.find_last_of("12345678");
            if(at!=std::string::npos)slot=stem[at]-'0';
            if(out.load(data,slot))return out.available();
        }catch(const std::exception&){}
        break;
    }
    return 0;
}
}
