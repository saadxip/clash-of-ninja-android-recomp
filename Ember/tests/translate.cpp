// Only the emitter is linked. The desktop test does not execute disc bytes.
#include "../app/src/main/cpp/device/compiler.cpp"
#include <cassert>
uint8_t* g_mem;
extern "C" uint32_t vm_translate(uint32_t,int){abort();}
int main(int argc,char** argv){
    assert(argc==2);
    g_mem=(uint8_t*)calloc(1,0x10000);
    DeviceTitle t={"TEST00","",0x80003800,0x80003900,0x80003a00};
    const U start=0x80003100;
    U words[]={
        0x3860002a, // li r3,42
        0x3880fffe, // li r4,-2
        0x7ca32214, // add r5,r3,r4
        0x3cc01234, // lis r6,0x1234
        0x48000008, // b +8
        0x38600000, // skipped
        0x38e50002, // addi r7,r5,2
        0x7ce83b78, // mr r8,r7
        0x7d093a78, // xor r9,r8,r7
        0x4e800020, // blr
    };
    for(unsigned i=0;i<std::size(words);++i)mem_w32(start+4*i,words[i]);
    program.profile=&t;
    program.regions.push_back({start,sizeof(words),std::vector<U>(std::size(words))});
    Compiler gen{program};gen.lower();
    assert(!program.address(start+1)&&!program.address(start-4)&&!program.address(start+sizeof(words)));
    auto f=fopen(argv[1],"wb");assert(f);
    U entry=program.address(start)*4;
    fwrite(&entry,4,1,f);fwrite(gen.v.data(),4,gen.v.size(),f);fclose(f);
    CPU c{};c.ctr=2;
    assert(condition(&c,0x4200fffcu)&&!condition(&c,0x4200fffcu));
    mem_w32(t.save,0x4e800020);assert(!contextRestore(t.save));
    mem_w32(t.save+8,0xb9a30034u);mem_w32(t.save+12,0x4c000064);
    assert(contextRestore(t.save)==t.save+4);
    puts("PASS: branch bounds, CTR and synthetic SDK context detection.");
}
