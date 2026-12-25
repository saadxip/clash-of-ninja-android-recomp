"""Cross-check device lowering against the supplied desktop C translator.
No game input. Test host C++ with deterministic register and memory data."""
from pathlib import Path
import random,subprocess,sys,tempfile,runpy
root=Path(__file__).resolve().parents[1]
src=root/'app/src/main/cpp/device/compiler.cpp'
rt=root/'third_party/gcn-recomp/runtime'
def main():
    env=runpy.run_path(str(root/'tools/emit_kernels.py'))
    ppc=env['ppc'];lookup=env['lookup']
    rng=random.Random(27)
    header='''
#include "compiler.cpp"
#include <cassert>
#include <cstdio>
uint8_t memory[262144],g_gp_buf[64],*g_mem=memory;
U g_gp_len;
volatile uint64_t g_vcount=0,g_vlimit=1000000;
extern "C" {
uint32_t vm_translate(uint32_t,int){abort();}
uint32_t mmio_read32(uint32_t){abort();}uint16_t mmio_read16(uint32_t){abort();}uint8_t mmio_read8(uint32_t){abort();}
void mmio_write32(uint32_t,uint32_t){abort();}void mmio_write16(uint32_t,uint16_t){abort();}void mmio_write8(uint32_t,uint8_t){abort();}
void gp_flush_line(){abort();}
uint32_t hle_mfspr(CPU* c,U s){return c->spr[s];}
void hle_mtspr(CPU* c,U s,U v){c->spr[s]=v;}
void hle_set_fpscr(CPU* c,U s){c->fpscr=s;c->fprf_pending=0;}
void hle_mtmsr(CPU* c,U s){c->msr=s;}
void hle_mtsr(CPU* c,U s,U i){c->spr[s]=i;}
U hle_mfsr(CPU* c,U s){return s*321;}
void hle_tlbie(CPU*,U){}
void irq_poll(CPU*){abort();}
void hle_dcbi(CPU*,U){} void hle_dcbz(CPU*,U){} void hle_dcbz_l(CPU*,U){}
void hle_lswi(CPU* c,U s,int d,int n){c->r[d]=s+n;}
void hle_stswi(CPU* c,U s,int d,int n){c->r[d]=s+n;}
void psq_load_quantised(CPU*,U,int,int,int){abort();}
void psq_store_quantised(CPU*,U,int,int,int){abort();}
}
static void test(U word,Action reference,int expected){
    CPU a{},b{};
    for(int i=0;i<32;i++){a.r[i]=54011+73*i;a.f[i].d=i*2.15+.8;a.ps1[i]=.65-1.7*i;}
    a.lr=123;a.ctr=987;a.xer_ca=1;a.fpscr=0x311c42a;
    for(int i=0;i<8;i++)a.cr[i]=(i*7+5)&15;
    b=a;
    unsigned char copy[sizeof memory];
    memset(memory,0x42,sizeof memory);reference(&a,word);memcpy(copy,memory,sizeof memory);
    memset(memory,0x42,sizeof memory);int op=selectAction(word);
    if(op<0||op!=expected){printf("selector %08x %d vs %d\\n",word,op,expected);exit(1);}
    actions[op](&b,word);
    if(memcmp(&a,&b,sizeof a)||memcmp(memory,copy,sizeof memory)){
        printf("mismatch %08x helper %d\\n",word,op);exit(1);
    }
}
int main(){
'''
    n=0
    for (op,xo,rc),act in lookup.items():
        d=rng.randrange(32);a=rng.randrange(1,32);b=rng.randrange(32)
        word=(op<<26)|(d<<21)|(a<<16)|(b<<11)|rc
        if op in (4,19,31,59,63):
            word|=xo<<1
            if op in (4,59,63) and xo<32 and xo>=(18 if op==63 else 10):word|=rng.randrange(32)<<6
            if op==4 and xo in (6,7,38,39):word|=rng.randrange(16)<<7
        else:word|=rng.randrange(1024)<<1
        s=ppc.translate(0,word)
        header+='test(0x%08xu,[](CPU* c,U){%s},%d);\n'%(word,s,act);n+=1
    header+='puts("PASS: %d CPU / memory comparisons with gcn-recomp.");}'%n
    with tempfile.TemporaryDirectory() as td:
        out=Path(td)/'check'
        subprocess.run(['g++','-std=c++20','-O0','-fwrapv','-ffp-contract=off','-ffunction-sections','-fdata-sections','-Wl,--gc-sections','-Wno-volatile','-I'+str(src.parent),'-I'+str(rt),'-x','c++','-','-o',out],input=header,text=True,check=True)
        subprocess.run([out],check=True)
if __name__=='__main__':main()
