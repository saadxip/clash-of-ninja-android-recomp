// Translate all executable sections once, before starting the guest threads.
// Only the four pinned DOLs are admitted by the host. A64 branches are resolved
// to instruction boundaries in our code buffer, never into the disc's bytes.
#include "runtime.h"
#include <sys/mman.h>
#include <vector>
#include <cstring>
#include <algorithm>
#include <stdexcept>
#include <cstddef>
#include "title.h"
extern "C" void hle_OSSaveContext(CPU*);
extern "C" void hle_OSLoadContext(CPU*);
extern "C" void hle_OSPanic(CPU*);
extern "C" void orig_OSSaveContext(CPU*);
const RecompFunc g_recomp_funcs[]={{}};
const uint32_t g_recomp_func_count=0, g_recomp_code_base=0x80000000u,g_recomp_code_end=0x81800000u;
const RecompModule g_recomp_modules[]={{}};
const uint32_t g_recomp_module_count=0;
const RecompRel g_recomp_rels[]={{}};
const uint32_t g_recomp_rel_count=0;
const char* ember_disc_id="------";
namespace {
using U=uint32_t;
using Action=void(*)(CPU*,U);
U readSpr(CPU* c,U s){
    if(s==1)return GET_XER();
    if(s==8)return c->lr;
    if(s==9)return c->ctr;
    if(s>=912&&s<920)return c->gqr[s-912];
    return hle_mfspr(c,s);
}
void writeSpr(CPU* c,U s,U v){
    if(s==1){SET_XER(v);}
    else if(s==8)c->lr=v;
    else if(s==9)c->ctr=v;
    else if(s>=912&&s<920)c->gqr[s-912]=v;
    else hle_mtspr(c,s,v);
}
U rotateMask(U b,U e){U a=~0u>>b,z=~0u<<(31-e);return b<=e?a&z:a|z;}
#define FIELDS const U rd=word>>21&31,ra=word>>16&31,rb=word>>11&31,fc=word>>6&31,base=ra?c->r[ra]:0; const int disp=int16_t(word),offset12=int32_t(word<<20)>>20
#include "kernels.inc"
#undef FIELDS

U condition(CPU* c,U i){
    U bo=i>>21&31,bi=i>>16&31;
    if(!(bo&4))--c->ctr;
    return ((bo&4)||((c->ctr==0)==bool(bo&2))) && ((bo&16)||(CRB(bi)==((bo>>3)&1)));
}
void poll(CPU* c){IRQ_CHECK();}
void onInvalid(CPU* c,U pc){unimpl(c,pc,LD32(pc));}
void onTrap(CPU* c,U pc){hle_trap(c,pc,LD32(pc));}
using Fn=void(*)();
struct Region {
    U start, size;
    std::vector<U> offsets;
};
struct Program {
    const DeviceTitle* profile=nullptr;
    std::vector<Region> regions;
    U* text=nullptr;
    std::vector<Fn> fns;
    U address(U pc)const{
        if(pc&3)return 0;
        for(auto& r:regions)if(pc-r.start<r.size)return r.offsets[(pc-r.start)/4];
        return 0;
    }
    U* entry(U pc)const{
        U i=address(pc);
        if(!i||!text)fatal("Branch outside the translated DOL at %08x",pc);
        return text+i;
    }
    void call(CPU* c,U pc)const{
        using Entry=void (*)(CPU*,const Fn*,const U*);
        reinterpret_cast<Entry>(text)(c,fns.data(),entry(pc));
    }
} program;
U* ctrTarget(CPU* c){return program.entry(c->ctr&~3u);}
void regCall(CPU* c,U pc,U ctr){
    U target=ctr?c->ctr:c->lr;
    c->lr=pc+4;call_indirect(c,target&~3u);
}
enum Service {Check,Idle,Predicate,Call,JumpCtr,CallReg,GetBuf,SaveJmp,Save,Load,Panic,Rfi,Trap,Bad,FirstAction};
void initHelpers(Program& p){
    p.fns={(Fn)poll,(Fn)idle_hint,(Fn)condition,(Fn)call_indirect,(Fn)ctrTarget,(Fn)regCall,
           (Fn)hle_context_jmpbuf,(Fn)_setjmp,(Fn)hle_OSSaveContext,(Fn)hle_OSLoadContext,
           (Fn)hle_OSPanic,(Fn)hle_rfi,(Fn)onTrap,(Fn)onInvalid};
    for(auto f:actions)p.fns.push_back((Fn)f);
}
struct Compiler {
    Program& p;
    std::vector<U> v;
    struct Ref {U from,to;};
    std::vector<Ref> branches;
    U finish=0, loadContext=0;
    U next() const {return U(v.size());}
    void ins(U i){v.push_back(i);}
    void imm(U r,U value){
        ins(0x52800000u|((value&65535)<<5)|r); // movz wR, lo
        if(value>>16)ins(0x72a00000u|((value>>16)<<5)|r);
    }
    void load(U r,U index){ins(0xb9400000u|(index<<10)|(19<<5)|r);}
    void store(U r,U index){ins(0xb9000000u|(index<<10)|(19<<5)|r);}
    void invoke(U n,bool cpu=true){
        if(cpu)ins(0xaa1303e0);                   // mov x0, x19
        ins(0xf9400290u|(n<<10));                // ldr x16, [x20, #8*n]
        ins(0xd63f0200);                         // blr x16
    }
    void back(){ins(0x14000000u|((finish-next())&0x03ffffff));}
    void prologue(){
        // AAPCS64. x19 = CPU*, x20 = table of precompiled helper functions.
        ins(0xd503245f); // bti c (hint on earlier CPUs)
        ins(0xa9be7bfd);ins(0x910003fd);ins(0xa90153f3);
        ins(0xaa0003f3);ins(0xaa0103f4);ins(0xd61f0040);
        finish=next();
        ins(0xa94153f3);ins(0xa8c27bfd);ins(0xd65f03c0);
    }
    void saveCall(){
        // setjmp must run in the translated caller's live stack frame.
        invoke(GetBuf);invoke(SaveJmp,false);
        U skip=next();ins(0);invoke(Save);
        v[skip]=0x35000000u|((next()-skip)<<5);
    }
    void emit(U pc,U i){
        U op=i>>26,xo=(i>>1)&1023,d=i>>21&31,a=i>>16&31,b=i>>11&31;
        if(pc==loadContext){invoke(Load);back();return;}
        if(pc==p.profile->panic){invoke(Panic);back();return;}
        if(i==0x60000000u||op==17){ins(0xd503201f);return;}
        if(op==14||op==15){
            imm(9,op==14?U(int16_t(i)):(i<<16));
            if(a){load(10,a);ins(0x0b0a0129);} // add w9,w9,w10
            store(9,d);return;
        }
        if(op==31 && (xo==266||xo==444||xo==316||xo==28) && !(i&1)){
            load(9,xo==266?a:d);load(10,b);
            U base=xo==266?0x0b000000:xo==444?0x2a000000:xo==316?0x4a000000:0x0a000000;
            ins(base|0xa0129);store(9,xo==266?d:a);return;
        }
        if(op==19&&xo==50){imm(1,pc);invoke(Rfi);back();return;}
        if(op==3||(op==31&&xo==4)){imm(1,pc);invoke(Trap);return;}
        if(op==18||op==16||(op==19&&(xo==16||xo==528))){
            bool link=i&1;
            if(link&&op!=19){
                imm(9,pc+4);store(9,offsetof(CPU,lr)/4);
            }
            U skip=0;
            if(op!=18&&(d&20)!=20){imm(1,i);invoke(Predicate);skip=next();ins(0);}
            if(op==19){
                if(link){imm(1,pc);imm(2,xo==528);invoke(CallReg);}
                else if(xo==16)back();
                else {invoke(JumpCtr);ins(0xd61f0000);} // validated BR x0
            }else{
                U delta=op==16?U(int16_t(i&0xfffc)):U(int32_t((i&0x03fffffc)<<6)>>6);
                U target=(i&2)?delta:pc+delta;
                if(link){
                    if(target==p.profile->save)saveCall();
                    else if(target!=pc+4){imm(1,target);invoke(Call);}
                }else{
                    if(target<=pc)invoke(pc==p.profile->idle?Idle:Check);
                    branches.push_back({next(),target});ins(0);
                }
            }
            if(skip)v[skip]=0x34000000u|((next()-skip)<<5); // cbz w0, fallthrough
            return;
        }
        int index=selectAction(i);
        if(index<0){imm(1,pc);invoke(Bad);back();return;}
        imm(1,i);invoke(FirstAction+index);
    }
    void lower(){
        prologue();
        for(auto& r:p.regions){
            for(U k=0;k<r.size;k+=4){
                r.offsets[k/4]=next();
                emit(r.start+k,mem_r32(r.start+k));
                if(next()>(1u<<24))throw std::runtime_error("DOL translation too large");
            }
            back();
        }
        for(auto [from,to]:branches){
            U dest=p.address(to);
            if(!dest){
                // May be unreachable alignment data in an executable section.
                dest=next();imm(1,to);invoke(Call);back();
                if(next()>=(1u<<25))throw std::runtime_error("Branch out of range");
            }
            v[from]=0x14000000u|((dest-from)&0x03ffffff);
        }
    }
    void commit(){
        size_t size=v.size()*sizeof(U);
        void* mapping=mmap(nullptr,size,PROT_READ|PROT_WRITE,MAP_PRIVATE|MAP_ANONYMOUS,-1,0);
        if(mapping==MAP_FAILED)throw std::runtime_error("Unable to allocate code cache");
        memcpy(mapping,v.data(),size);
        auto begin=static_cast<char*>(mapping);
        __builtin___clear_cache(begin,begin+size);
        if(mprotect(mapping,size,PROT_READ|PROT_EXEC)){
            munmap(mapping,size);throw std::runtime_error("Device denied native compilation");
        }
        p.text=static_cast<U*>(mapping);
    }
};
U be32(const uint8_t* p){return (U(p[0])<<24)|(U(p[1])<<16)|(p[2]<<8)|p[3];}
U contextRestore(U save){
    // Only accept a restore next to the pinned SDK save routine when its
    // nonvolatile-register loads and terminating rfi are present.
    U first=0,restore=0;
    for(U a=save;a<save+0x240;a+=4){
        U word=mem_r32(a);
        if(!first){if(word==0x4e800020)first=a+4;continue;}
        if(!restore && (word>>26)==46 && ((word>>16)&31)==3 &&
           ((word&65535)==52||(word&65535)==20))restore=a;
        if(word==0x4c000064 && restore)return first;
    }
    return 0;
}
}
bool device_has(U addr){return program.address(addr)!=0;}
void device_call(CPU* c,U addr){program.call(c,addr);}
extern "C" void orig_OSSaveContext(CPU* c){program.call(c,program.profile->save);}
void compileDisc(const uint8_t* header,const DeviceTitle* profile,U entry){
    program.profile=profile;
    initHelpers(program);
    for(int n=0;n<7;n++){
        U a=be32(header+0x48+4*n),size=be32(header+0x90+4*n);
        if(!size)continue;
        if((a&3)||(size&3)||a<0x80000000||size>0x800000||a>0x81800000-size)
            throw std::runtime_error("Invalid executable section");
        program.regions.push_back({a,size,std::vector<U>(size/4)});
    }
    Compiler gen{program};
    gen.loadContext=contextRestore(profile->save);
    if(!gen.loadContext)throw std::runtime_error("Unrecognized OS context routine");
    gen.lower();
    if(!device_has(entry)||!device_has(profile->save)||!device_has(gen.loadContext))
        throw std::runtime_error("Missing entry point");
    gen.commit();
}
