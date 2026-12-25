#include "vfs_hook.h"
#include "patch_manager.h"
#include <iostream>
#include <fstream>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <filesystem>
using namespace ember;
namespace fs=std::filesystem;
#define CHECK(x) do{if(!(x))throw std::runtime_error(#x);}while(false)
int main(int argc,char** args){
    CHECK(argc==3);
    fs::path base=args[1],lib=fs::absolute(args[2]);
    std::vector<DiscFile> index={{"fpack/stg/demo.fpk",8,4},{"fpack/chr/test.fpk",12,4}};
    for(auto name:{"fpack/chr/demo.fpk","fpack/stg/../chr/x.fpk","fpack/stg/x.bin","fpack/stg/n/sub.fpk","/fpack/stg/a.fpk"})
        CHECK(!VfsHook::allowed(name));
    for(int i=0;i<=3;i++){
        VfsHook v(base/std::to_string(i),index);CHECK(v.mod()==i);
        uint8_t block[32]{};CHECK(!v.windBlock(block));
        auto original=[](uint64_t at,void* p,uint32_t n){memcpy(p,"0123456789ABCDEF"+at,n);return true;};
        char buf[16]{};CHECK(v.read(12,buf,4,original)&&!v.windBlock(block));
        CHECK(v.read(6,buf,10,original));CHECK(std::string(buf,10)==(i?"67MOD"+std::to_string(i)+"CDEF":"6789ABCDEF"));
        CHECK(v.read(9,buf,2,original)&&std::string(buf,2)==(i?"OD":"9A"));
        CHECK(v.windBlock(block)==(i>0));CHECK(block[4]==i);
    }
    index.push_back({"fpack/stg/stg04.fpk",4,4});
    for(auto key:{"selected"}){
        VfsHook v(base/key,index);
        bool hit=std::string(key)=="selected";
        auto original=[](uint64_t at,void* p,uint32_t n){memcpy(p,"0123456789ABCDEF"+at,n);return true;};
        char buf[4];uint8_t music[32];
        CHECK(v.covers(8,4)==hit && v.covers(4,4)!=hit && !v.covers(12,4));
        CHECK(v.read(8,buf,4,original)&&std::string(buf,4)==(hit?"MOD1":"89AB"));
        CHECK(v.windBlock(music)==hit);
        CHECK(v.read(4,buf,4,original) && v.windBlock(music)!=hit);
    }
    std::cout<<"PASS: specific stage and audio isolation.\n";
    for(auto dir:{"wrongslot","no-target","absent","offstage","invalidstage","conflict","bad","length","escape","crc"}){
        bool threw=false;try{VfsHook v(base/dir,index);}catch(...){threw=true;}CHECK(threw);
    }
    std::vector<DiscFile> files;
    for(int i=1;i<=4;i++)files.push_back({"fpack/stg/stg0"+std::to_string(i)+".fpk",uint64_t(i*8),4});
    auto raw=[](uint64_t,void* p,uint32_t n){memset(p,'x',n);return true;};
    for(int i=1;i<=3;i++){
        VfsHook v(base/("auto"+std::to_string(i)),files);
        CHECK(v.mod()==i&&v.overrides()==1);
        char buf[64];uint8_t song[32];
        for(int j:{1,2,3,4,i,4}){
            CHECK(v.origin(j*8,4)==(i==j?2:1));
            CHECK(v.read(j*8,buf,4,raw));
            CHECK(std::string(buf,4)==(i==j?"DATA":"xxxx"));
            CHECK(v.windBlock(song)==(i==j));
            if(i==j){CHECK(song[4]==1);CHECK(v.windBlock(song)&&song[4]==2);CHECK(v.windBlock(song)&&song[4]==1);}
        }
        CHECK(v.read(0,buf,64,raw)&&!v.windBlock(song));
        CHECK(!v.covers(32,4)&&v.covers(i*8,4));
    }
    std::cout<<"PASS: exact Stage 1, 2, 3 overlays, untouched Stage 4, Wind routing and loop restart.\n";
    std::vector<DiscFile> numbered={{"fpack/stg/0070000.fpk",8,4},{"fpack/stg/0010000.fpk",12,4}};
    for(bool session:{false,true}){
        VfsHook v(base/"named",numbered,session);CHECK(v.overrides()==int(session));
        char out[8];CHECK(v.read(8,out,8,raw));
        CHECK(std::string(out,8)==(session?"DEMOxxxx":"xxxxxxxx"));
        CHECK(v.read(8,out,4,raw)&&v.sawStage());
        uint8_t local[32]{};
        CHECK(v.windBlock(local)&&local[4]==(session?6:7));
        CHECK(v.read(12,out,4,raw)&&!v.sawStage()&&!v.windBlock(local));
        if(!session)fs::remove(base/"named"/"session.trk");
    }
    std::cout<<"PASS: explicit 0070000.fpk route, session override and unchanged neighboring stage.\n";
    PatchManager manager;std::string error;
    for(int f:{30,45,60,65,90,120}){
        CHECK(manager.reload(base/(std::to_string(f)+".ini"),lib,error));
        auto s=manager.snapshot();CHECK(s.target_fps==f&&s.worker_nice==7&&s.stream_ahead==262144);
        CHECK(s.chr_alpha<.5f&&s.stg_alpha<.5f&&s.chr_resolution==.5f&&s.stg_resolution==.5f);
        FrameTimer timer;int ticks=0;
        for(int i=0;i<f*10;i++)ticks+=timer.advance(s,1./f);
        CHECK(ticks==300);
        CHECK(!manager.reload(base/"bad.ini",lib,error));
        CHECK(manager.snapshot().target_fps==f);
        CHECK(!manager.reload(base/"30.ini",lib/"missing",error));
        CHECK(manager.snapshot().target_fps==f);
        CHECK(manager.reload(base/"off.ini",lib,error));CHECK(manager.snapshot().target_fps==0);
    }
    manager.unload();CHECK(manager.snapshot().stg_alpha==1);
    std::cout<<"PASS: 3 stage mounts, off, boundaries, character isolation, audio gate, malformed packs, mutual exclusion, plugin rollback, 6 clocks.\n";
}
