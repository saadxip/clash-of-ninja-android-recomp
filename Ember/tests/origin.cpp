// Verify same-address, same-hash origin and level transitions against the
// production GX decoder. This fixture never loads a game.
#include "runtime.h"
#include "gx/render.h"
#include "gx/texture.h"
#include <cassert>
#include <cstdio>
uint8_t buffer[16384]{};
uint8_t* g_mem=buffer;
uint64_t epoch=0;
uint8_t origin=0;
uint64_t ember_stage_epoch(){return epoch;}
uint8_t ember_stage_texture(uint32_t addr,uint32_t bytes,uint32_t,uint32_t,uint32_t){assert(!addr&&bytes==16384);return origin;}
int main(){
    gx::TexParams p{0,gx::TF_I8,128,128,1,0,0};
    std::vector<std::shared_ptr<gx::TexData>> uploaded;
    auto lookup=[&](int flags){
        ++epoch;origin=flags;
        auto t=gx::texture_lookup(p,uploaded);
        assert(t.id==uploaded.back()->id);
        assert(uploaded.back()->from_stage==bool(flags));
        assert(uploaded.back()->target_stage==((flags&3)==2));
        return t.id;
    };
    auto fighter=lookup(0);
    assert(lookup(0)==fighter);
    auto floor=lookup(2);
    assert(floor!=fighter);
    auto low=lookup(2|4);assert(low!=floor&&lookup(2|4)==low);
    auto other=lookup(1|4);assert(other!=low);
    assert(lookup(0)!=other);
    auto previous=uploaded.back()->id;
    buffer[0]=1;assert(lookup(0)!=previous);
    auto stage=lookup(2|(1<<5));assert(uploaded.back()->model_role==1);
    p.flat=true;auto caption=gx::texture_lookup(p,uploaded);
    assert(caption.id!=stage&&!uploaded.back()->from_stage&&!uploaded.back()->model_role);
    p.flat=false;assert(lookup(2|(2<<5))!=caption.id);buffer[0]=0;lookup(0);
    assert(uploaded[0]->hash==uploaded.back()->hash);
    epoch=0;auto base=lookup(0);
    epoch=32;assert(lookup(0)==base);
    auto regular=lookup(1);
    epoch=1024+32;assert(lookup(1)==regular);
    for(int bit=0;bit<5;bit++){
        epoch=32ull<<bit;
        if(!bit)epoch=0;
        auto next=lookup(1);assert(next!=regular);regular=next;
    }
    puts("PASS: cached textures are separated on same-frame arena, quality and character transitions.");
}
