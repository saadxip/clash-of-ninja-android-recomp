#pragma once
#include <cstdint>
#include "vfs_hook.h"
#include <mutex>
#include <string>
#include <vector>
#include <stdexcept>
namespace ember {
using U = uint32_t;
using L = uint64_t;
using B = uint8_t;
using Bytes = std::vector<B>;
inline U be(const B* p) {return (U(p[0])<<24)|(U(p[1])<<16)|(p[2]<<8)|p[3];}
inline L wide(const B* p){return L(be(p))<<32|be(p+4);}
inline void need(bool ok,const char* why="Invalid disc data"){if(!ok)throw std::runtime_error(why);}
struct File {L off=0,size=0;};
class Disc {
    struct Region {L start,end; U group;};
    int fd;
    L physical=0,logical=0;
    U chunk=0,codec=0;
    Bytes header,groups,cache;
    L cached=~L(0);
    std::vector<Region> regions;
    std::mutex lock;
    void raw(L,B*,size_t);
    Bytes block(L,U,U,bool);
    void rvzInit();
    void load(const Region&,L);
public:
    explicit Disc(int descriptor);
    bool rvz() const {return chunk!=0;}
    std::string id;
    File ending,dol;
    std::vector<DiscFile> stages;
    void prefetch(int bytes);
    void read(L at,void* out,size_t n);
    Bytes get(L at,size_t n) {Bytes data(n);read(at,data.data(),n);return data;}
};
void convertPcm(const char*,const char*,int,int);
void convert(Disc&,const char* path);
}
