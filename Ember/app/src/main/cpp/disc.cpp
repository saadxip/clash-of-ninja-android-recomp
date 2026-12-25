#include "disc.h"
#include <algorithm>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <cstring>
#include <zstd.h>

namespace ember {
void Disc::prefetch(int bytes){
    if(bytes>0)posix_fadvise(fd,0,std::min<L>(physical,bytes),POSIX_FADV_WILLNEED);
}
void Disc::raw(L off,B* out,size_t n) {
    need(off<=physical && n<=physical-off,"Truncated input");
    while(n){
        auto count=pread(fd,out,n,off);
        if(count<0 && errno==EINTR)continue;
        need(count>0,"Local seekable file required");
        off+=count; out+=count; n-=count;
    }
}
Bytes Disc::block(L off,U size,U expected,bool compressed){
    need(size<=32u<<20 && expected<=32u<<20,"Oversized RVZ block");
    Bytes src(size);raw(off,src.data(),size);
    if(!compressed || codec==0){need(size==expected,"Bad RVZ length");return src;}
    Bytes dst(expected);
    need(ZSTD_decompress(dst.data(),dst.size(),src.data(),size)==expected,"Bad Zstandard data");
    return dst;
}
void Disc::rvzInit(){
    B f[72];raw(0,f,sizeof(f));
    need(be(f+12)>=0xd5 && be(f+12)<=4096 && wide(f+44)==physical,"Bad RVZ header");
    logical=wide(f+36); need(logical>=0x2440&&logical<=0x100000000ULL);
    Bytes d(be(f+12));raw(72,d.data(),d.size());
    need(be(d.data())==1 && be(&d[144])==0,"GameCube RVZ only");
    codec=be(&d[4]);chunk=be(&d[12]);
    need(codec==0||codec==5,"RVZ: use Zstandard or None");
    need(chunk>=32768 && chunk<=16*1024*1024 && chunk%32768==0,"RVZ block range: 32 KiB to 16 MiB");
    header.assign(d.begin()+16,d.begin()+144);
    U nr=be(&d[180]),ng=be(&d[196]);need(nr>0&&nr<=4096&&ng>0&&ng<=262144);
    auto regionsData=block(wide(&d[184]),be(&d[192]),nr*24,true);
    groups=block(wide(&d[200]),be(&d[208]),ng*12,true);
    for(U i=0;i<nr;++i){
        const B* r=regionsData.data()+i*24;
        L off=wide(r),len=wide(r+8),start=off&~L(32767);
        U first=be(r+16),count=be(r+20);
        need(off<=logical&&len<=logical-off&&first<=ng&&count<=ng-first);
        need((off+len-start+chunk-1)/chunk==count);
        regions.push_back({start,off+len,first});
    }
}
// RVZ lagged Fibonacci padding. The second shift is 18 by specification.
static void padding(const B* seed,B* out,U skip,U n){
    U a[521];for(int i=0;i<17;i++)a[i]=be(seed+4*i);
    for(int i=17;i<521;i++)a[i]=(a[i-17]<<23)^(a[i-16]>>9)^a[i-1];
    auto advance=[&]{for(int i=0;i<521;i++)a[i]^=a[(i+489)%521];};
    for(int i=0;i<4;i++)advance();
    constexpr int shift[]={24,18,8,0};
    for(U i=0;i<skip+n;i++){
        if(i&&i%2084==0)advance();
        if(i>=skip)*out++=B(a[(i/4)%521]>>shift[i%4]);
    }
}
void Disc::load(const Region& r,L base){
    if(cached==base)return;
    auto g=groups.data()+12*(r.group+(base-r.start)/chunk);
    U flags=be(g+4), size=flags&0x7fffffff,packed=be(g+8);
    U total=std::min<L>(chunk,r.end-base);
    Bytes next;
    if(!size)next.resize(total);
    else{
        auto src=block(L(be(g))*4,size,packed?packed:total,flags>>31);
        if(!packed)next.swap(src);
        else{
            next.resize(total);U i=0,o=0;
            while(i<packed){
                need(packed-i>=4);
                U word=be(&src[i]),n=word&0x7fffffff;i+=4;
                need(n>0 && n<=total-o);
                if(word>>31){
                    need(packed-i>=68); padding(&src[i],&next[o],(base+o)&32767,n);i+=68;
                }else{need(n<=packed-i);memcpy(&next[o],&src[i],n);i+=n;}
                o+=n;
            }
            need(o==total);
        }
    }
    cache.swap(next);cached=base;
}
void Disc::read(L off,void* dst,size_t n){
    std::lock_guard guard(lock);
    need(off<=logical && n<=logical-off,"Read outside disc");
    B* out=(B*)dst;
    if(!chunk){raw(off,out,n);return;}
    while(n){
        size_t len;
        if(off<128){len=std::min<size_t>(128-off,n);memcpy(out,&header[off],len);}
        else{
            auto r=std::find_if(regions.begin(),regions.end(),[&](auto& t){return t.start<=off&&off<t.end;});
            need(r!=regions.end(),"Unmapped RVZ sector");
            L base=off-(off-r->start)%chunk;
            load(*r,base);size_t index=off-base;
            need(index<cache.size());len=std::min(n,cache.size()-index);
            memcpy(out,&cache[index],len);
        }
        out+=len;off+=len;n-=len;
    }
}
Disc::Disc(int descriptor):fd(descriptor){
    struct stat st{};need(!fstat(fd,&st)&&st.st_size>=0x100,"Local seekable file required");
    physical=logical=st.st_size;
    B sig[4];raw(0,sig,4);
    if(be(sig)==0x52565a01)rvzInit();
    auto h=get(0,0x440);
    need(be(&h[28])==0xc2339f3d,"Invalid GameCube magic");
    id.assign((char*)h.data(),6);
    need(id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")==std::string::npos);
    dol.off=be(&h[0x420]);need(dol.off>=0x2440);
    auto dh=get(dol.off,256);
    for(int i=0;i<18;i++){
        U bytes=be(&dh[0x90+4*i]);
        if(bytes)dol.size=std::max(dol.size,L(be(&dh[i*4]))+bytes);
    }
    need(dol.size>256&&dol.size<=24*1024*1024&&dol.size<=logical-dol.off,"Invalid DOL size");
    U size=be(&h[0x428]),maxSize=be(&h[0x42c]);
    need(size>=12 && size<=maxSize && maxSize<=8*1024*1024,"Invalid FST size");
    auto fst=get(be(&h[0x424]),size);
    U count=be(&fst[8]);need(fst[0]==1&&count&&count<=size/12,"Invalid FST root");
    struct Dir {U end;std::string path;};
    std::vector<Dir> dirs{{count,""}};
    for(U i=1;i<count;i++){
        while(dirs.size()>1&&dirs.back().end<=i)dirs.pop_back();
        auto e=&fst[i*12];
        need(e[0]<=1);
        U name=(be(e)&0xffffff)+12*count;
        need(name<size);
        auto str=(const char*)&fst[name];auto n=strnlen(str,std::min<U>(size-name,256));
        need(n>0&&n<std::min<U>(size-name,256));
        std::string leaf(str,n);need(leaf!="."&&leaf!=".."&&leaf.find_first_of("/\\")==std::string::npos);
        std::string path=dirs.back().path+leaf;
        need(path.size()<=1024&&dirs.size()<=64);
        if(e[0]){
            auto until=be(e+8);need(until>i&&until<=dirs.back().end);
            dirs.push_back({until,path+"/"});continue;
        }
        File entry{be(e+4),be(e+8)};
        need(entry.off+entry.size<=logical,"Truncated FST entry");
        if(path=="movie/ending.h4m")ending=entry;
        if(VfsHook::allowed(path))stages.push_back({path,entry.off,entry.size});
    }
}
}
