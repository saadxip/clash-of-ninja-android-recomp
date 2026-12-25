#include "disc.h"
#include <iostream>
#include <fstream>
#include <fcntl.h>
#include <unistd.h>
int main(int argc,char** argv){
    if(argc<2||argc>4){std::cerr<<"disc-tool image [output.dol [output.trk]]\n";return 2;}
    try {
        int fd=open(argv[1],O_RDONLY);
        ember::Disc disc(fd);
        std::cout<<disc.id<<" "<<(disc.rvz()?"RVZ":"ISO")<<" "<<disc.ending.size<<"\n";
        if(argc>2){
            auto data=disc.get(disc.dol.off,disc.dol.size);
            std::ofstream file(argv[2],std::ios::binary);
            file.write((char*)data.data(),data.size());file.close();ember::need(file.good());
        }
        if(argc>3)ember::convert(disc,argv[3]);
        close(fd);
    }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
