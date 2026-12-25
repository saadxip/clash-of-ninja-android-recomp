#include "vfs_hook.h"
#include "picojson.h"
#include <array>
#include <algorithm>
#include <fstream>
#include <set>
#include <cstring>

namespace ember {
namespace {
using Path=std::filesystem::path;
using Json=picojson::value;
using Obj=picojson::object;
using List=picojson::array;
const std::array<std::string,3> packages={"Stage_Day_Grid.pak","Stage_Night_Grid.pak","Stage_GC_YellowSky.pak"};
void require(bool ok,const char* why="Invalid mod archive"){if(!ok)throw std::runtime_error(why);}
std::string bytes(std::istream& s,size_t n){
    std::string data(n,'\0');require(bool(s.read(data.data(),n)));return data;
}
Json parse(const std::string& s){
    Json j;
    std::string err;
    auto tail=picojson::parse(j,s.begin(),s.end(),&err);
    require(err.empty()&&j.is<Obj>()&&std::all_of(tail,s.end(),[](unsigned char c){return std::isspace(c);}),"Invalid mod.json");
    return j;
}
uint32_t little(const std::string& data,int at,int n=4){
    uint32_t x=0;
    for(int i=n-1;i>=0;i--)x=(x<<8)|uint8_t(data[at+i]);
    return x;
}
uint32_t checksum(std::istream& f,uint32_t n){
    static auto table=[]{
        std::array<uint32_t,256> t{};
        for(uint32_t i=0;i<256;i++){uint32_t x=i;for(int j=0;j<8;j++)x=(x>>1)^((x&1)?0xedb88320U:0);t[i]=x;}
        return t;
    }();
    uint32_t crc=~0u;
    while(n){
        auto k=std::min(n,65536u);
        for(uint8_t b:bytes(f,k))crc=table[(crc^b)&255]^(crc>>8);
        n-=k;
    }
    return ~crc;
}
}
// Accept only exact numbered names, including zero padding. Opaque filenames
// need an explicit manual slot assignment. Never infer IDs from directory order.
static int slotOf(const std::string& path){
    auto stem=path.substr(10,path.size()-14);
    std::transform(stem.begin(),stem.end(),stem.begin(),[](unsigned char c){return std::tolower(c);});
    auto pos=stem.find_first_of("0123456789");
    if(pos==std::string::npos)return 0;
    auto head=stem.substr(0,pos);
    if(!head.empty()&&(head.back()=='-'||head.back()=='_'))head.pop_back();
    if(!head.empty()&&head!="stage"&&head!="stg"&&head!="st"&&head!="s"&&head!="arena")return -1;
    auto digits=stem.substr(pos);
    // Disc naming convention NNN0000.fpk, separate from short stage IDs.
    if(digits.size()==7&&digits.substr(3)=="0000")digits.resize(3);
    auto at=digits.find_first_not_of('0');
    if(at==std::string::npos||at+1!=digits.size()||digits[at]<'1'||digits[at]>'8')return -1;
    return digits[at]-'0';
}
bool VfsHook::allowed(const std::string& name){
    if(name.size()<=14||name.size()>240||name.compare(0,10,"fpack/stg/")||name.compare(name.size()-4,4,".fpk"))return false;
    for(size_t i=10;i<name.size()-4;i++){
        char c=name[i];if(!(c=='-'||c=='_'||(c>='0'&&c<='9')||(c>='A'&&c<='Z')||(c>='a'&&c<='z')))return false;
    }
    return true;
}
VfsHook::VfsHook(const Path& dir,const std::vector<DiscFile>& files,bool discovered){
    auto file=dir/"mod.json";auto n=std::filesystem::file_size(file);
    require(n<=16384,"Oversized mod.json");std::ifstream in(file,std::ios::binary);
    auto config=parse(bytes(in,n));
    require(config.get("exclusive")==Json(true)&&config.get("version")==Json(1.0)&&config.get("mods").is<List>(),"Bad mod schema");
    auto& list=config.get("mods").get<List>();require(list.size()==3);
    for(int i=0;i<3;i++){
        auto& item=list[i];require(item.is<Obj>()&&item.get("pak")==Json(packages[i])&&item.get("enabled").is<bool>());
        if(item.get("enabled").get<bool>()){
            require(!selected,"Only one stage mod may be enabled");selected=i+1;
        }
    }
    for(auto& f:files)if(allowed(f.path)&&f.size)stages.push_back(f);
    if(!selected)return;
    if(config.contains("stage")){
        require(config.get("stage").is<std::string>(),"Bad stage selection");
        target=config.get("stage").get<std::string>();
        require(target.empty()||allowed(target),"Invalid stage path");
    }
    const bool assigned=config.contains("stageSlot");
    if(assigned)require(config.get("stageSlot")==Json(double(selected)),"Wrong stage slot");
    const DiscFile* match=nullptr;
    for(const auto& f:stages){
        int slot=slotOf(f.path);
        if(target.empty()?slot!=selected:f.path!=target)continue;
        require(slot==selected||(assigned&&(slot==0|| (slot>0&&config.get("discSlot")==Json(double(slot))))),"Stage number does not match this mod");
        require(!match,"Ambiguous stage file");
        match=&f;
    }
    require(match,"Link this stage to its own FPK first");
    target=match->path;targetBase=match->offset;targetSize=match->size;
    require(targetSize<=UINT64_MAX-targetBase,"Invalid stage extent");
    for(const auto& f:files)if(f.path!=target&&f.size){
        require(f.size<=UINT64_MAX-f.offset,"Invalid file extent");
        require(f.offset>=targetBase+targetSize||targetBase>=f.offset+f.size,"Stage shares another file's extent");
    }
    auto name=packages[selected-1];pack=dir/(discovered?"session.pak":name);
    std::ifstream zip(pack,std::ios::binary);require(bool(zip),"Missing .pak");
    auto size=std::filesystem::file_size(pack);require(size>=22&&size<=(1ULL<<31));
    // A restricted, stored ZIP32 profile. Read central directory and cross-check
    // every local header. Nothing in the archive is extracted to the filesystem.
    zip.seekg(size-22);auto tail=bytes(zip,22);
    require(little(tail,0)==0x06054b50&&little(tail,4)==0&&little(tail,20,2)==0);
    uint32_t count=little(tail,10,2);uint64_t central=little(tail,16);
    require(count>0&&count<=2048&&count==little(tail,8,2)&&central+little(tail,12)==size-22);
    zip.seekg(central);std::set<std::string> used;
    for(uint32_t i=0;i<count;i++){
        auto h=bytes(zip,46);
        require(little(h,0)==0x02014b50&&little(h,8,2)==0&&little(h,10,2)==0,"Use ZIP_STORED without encryption");
        uint32_t len=little(h,24),namesize=little(h,28,2),local=little(h,42);
        require(len==little(h,20)&&namesize<=240&&len>0);
        auto key=bytes(zip,namesize);
        require(used.insert(key).second&&(key=="mod.json"||allowed(key)),"Stage paths only");
        zip.seekg(little(h,30,2)+little(h,32,2),std::ios::cur);
        auto next=zip.tellg();zip.seekg(local);auto l=bytes(zip,30);
        require(little(l,0)==0x04034b50&&little(l,6)==0&&little(l,18)==len&&little(l,22)==len&&little(l,26,2)==namesize&&bytes(zip,namesize)==key);
        zip.seekg(little(l,28,2),std::ios::cur);
        uint64_t pos=zip.tellg();require(pos<=central&&len<=central-pos);
        require(checksum(zip,len)==little(h,16),"Bad .pak CRC");
        if(key=="mod.json"){
            require(len<=16384);zip.seekg(pos);auto meta=parse(bytes(zip,len));
            require(meta.get("id")==Json(name.substr(0,name.size()-4))&&meta.get("target")==Json(std::string("fpack/stg/*.fpk"))
              &&meta.get("music")==Json(std::string("Wind.trk"))&&meta.get("source")==Json(std::string("movie/ending.h4m"))
              &&meta.get("keep_collision")==Json(true),"Unexpected mod metadata");
        }else{
            auto it=std::find_if(stages.begin(),stages.end(),[&](const auto& f){return f.path==key;});
            require(it!=stages.end()&&it->size==len,"Stage replacement must match original path and size");
            if(target==key)replacements.push_back({it->offset,it->offset+it->size,pos});
        }
        zip.seekg(next);
    }
    require(used.count("mod.json")&&uint64_t(zip.tellg())==size-22);
    // Never overwrite or truncate the per-disc cache when a local override is present.
    auto track=dir/"Wind.trk";
    if(std::filesystem::exists(dir/"session.trk"))track=dir/"session.trk";
    if(std::filesystem::exists(track)){
        auto len=std::filesystem::file_size(track);
        require(len>0&&len%32==0&&len<=72*1024*1024,"Invalid Wind.trk");
        music.resize(len);std::ifstream audio(track,std::ios::binary);
        require(bool(audio.read((char*)music.data(),len)));
        for(size_t i=0;i<len;i+=32)require(music[i]==music[i+2]&&music[i+1]==music[i+3]&&music[i]<64&&music[i+1]<64,"Bad DTK block");
    }
}
bool VfsHook::covers(uint64_t off,uint32_t n)const{
    return selected&&n&&off>=targetBase&&n<=targetSize&&off-targetBase<=targetSize-n;
}
uint8_t VfsHook::origin(uint64_t off,uint32_t n)const{
    if(!n)return 0;
    if(covers(off,n))return 2;
    for(const auto& s:stages){
        if(off>=s.offset&&n<=s.size&&off-s.offset<=s.size-n)return 1;
        if(off<s.offset+s.size&&s.offset<off+n)return 3;
    }
    return 0;
}
bool VfsHook::read(uint64_t off,void* dst,uint32_t n,const Reader& original){
    if(off+n<off||!original(off,dst,n))return false;
    bool hit=false,other=false;
    if(selected&&n)for(const auto& s:stages)if(s.offset<off+n&&off<s.offset+s.size){
        if(s.path==target)hit=true;
        else if(s.path!="fpack/stg/cmn0000.fpk")other=true;
    }
    for(const auto& r:replacements){
        auto begin=std::max(off,r.begin),end=std::min(off+n,r.end);
        if(begin>=end)continue;
        std::ifstream f(pack,std::ios::binary);
        f.seekg(r.source+begin-r.begin);
        if(!f.read((char*)dst+(begin-off),end-begin))return false;
    }
    if(hit||other){
        // A broad preload across multiple arenas is not a positive identification.
        if(other){stageSeen.store(false);restart.store(true);}
        else stageSeen.store(true);
    }
    return true;
}
bool VfsHook::windBlock(uint8_t* out){
    if(!stageSeen.load()||music.empty())return false;
    if(restart.exchange(false))cursor=0;
    memcpy(out,&music[cursor],32);cursor+=32;if(cursor==music.size())cursor=0;
    return true;
}
}
