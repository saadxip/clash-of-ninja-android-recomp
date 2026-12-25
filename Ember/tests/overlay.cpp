#include "disc.h"
#include "vfs_hook.h"
#include <fcntl.h>
#include <unistd.h>
#include <iostream>
#include <fstream>
#include <cstring>
int main(int argc,char** argv){
    using namespace ember;
    need(argc==3);
    int fd=open(argv[1],O_RDONLY);
    Disc d(fd);
    need(d.stages.size()==1&&d.stages.front().path=="fpack/stg/demo.fpk");
    VfsHook v(argv[2],d.stages);
    need(v.mod()==1&&v.overrides()==1);
    B block[32]{};
    need(!v.windBlock(block));
    char data[10]{};
    auto reader=[&](L pos,void* dst,U len){d.read(pos,dst,len);return true;};
    need(v.read(0x17ffc,data,10,reader));
    need(!memcmp(data,"ABMOD1CHAR",10),"incorrect overlay");
    need(v.windBlock(block));
    std::ifstream f(std::filesystem::path(argv[2])/"Wind.trk",std::ios::binary);
    char expected[32];f.read(expected,32);
    need(f.good()&&!memcmp(block,expected,32));
    d.read(0x17ffc,data,10);need(!memcmp(data,"ABORIGCHAR",10),"original changed");
    std::cout<<"PASS: stage mod across logical sectors, untouched character file, audio redirect.\n";
    close(fd);
}
