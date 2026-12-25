#include "stage_models.h"
#include "stages.h"
#include <cassert>
#include <iostream>
using namespace ember;
gx::Batch::~Batch()=default;
void put(Bytes& d,U i,U n){for(int j=3;j>=0;--j){d[i+j]=n;n>>=8;}}
Bytes model(B pattern){
    Bytes d(32+32+256+4);
    put(d,0,d.size());put(d,4,288);put(d,8,1);put(d,32,32);
    put(d,36,(16<<16)|16);put(d,40,1);
    std::fill(d.begin()+64,d.begin()+320,pattern);
    return d;
}
Bytes archive(U stride,bool prs){
    Bytes d(16+stride*2);put(d,4,2);
    for(int i=0;i<2;i++){
        auto a=model(10+i);
        U base=16+stride*i,start=d.size(),at=base+stride-12;
        const char* name=i?"tg/007/0000.dat":"stg/007/0100.dat";
        memcpy(d.data()+base,name,strlen(name));
        if(prs){
            // 64 literals and one repeated pixel byte, a 255-byte overlapping
            // long copy (distance one) then 4 literal bytes of relocations.
            for(U j=0;j<64;j+=8){
                d.push_back(255);d.insert(d.end(),a.begin()+j,a.begin()+j+8);
            }
            d.insert(d.end(),{0xbe,a[64],255,248,254,0,0,0,0});
        }else d.insert(d.end(),a.begin(),a.end());
        put(d,at,start);put(d,at+4,d.size()-start);put(d,at+8,a.size());
    }
    put(d,12,d.size());return d;
}
int main(){
    for(int stride:{32,48})for(bool prs:{false,true}){
        StageModels models;auto data=archive(stride,prs);
        assert(!models.load(data,2));assert(models.load(data,7)&&models.available()==3);
        Bytes ram(2048);
        for(int i=0;i<2;i++){
            auto dat=model(10+i);
            U start=512+i*512,addr=start+64;
            memcpy(ram.data()+start,dat.data(),dat.size());
            auto role=[&](){return models.identify(ram.data(),ram.size(),addr,1,16,16);};
            assert(role()==1+i);
            put(ram,start+32,0x80000000|addr);assert(role()==1+i);
            ram[addr+4]^=1;assert(!role());ram[addr+4]^=1;
            put(ram,start+32,1234);assert(!role());
        }
        data.resize(data.size()-1);
        assert(!models.load(data,7)&&models.available()==0);
    }
    std::cout<<"PASS: two FPK header lengths, PRS, raw, relocated DAT, wrong slot and malformed data.\n";
    {
        CurrentStageIndex current;
        std::vector<DiscFile> files={{"fpack/stg/0070000.fpk",10000,2048},{"fpack/stg/0080000.fpk",13000,2048}};
        int reads=0;Bytes ram(2048);
        auto dat=model(10);memcpy(ram.data()+512,dat.data(),dat.size());put(ram,544,0x80000000|576);
        auto matches=[&](){return current.matches([&](L,L){++reads;return archive(32,true);},ram.data(),ram.size(),576,1,16,16);};
        assert(!matches()&&!reads);
        current.observe(files,10032,64);assert(matches()&&matches()&&reads==1);
        ram[577]^=1;assert(!matches());ram[577]^=1;
        current.observe(files,13032,64);assert(!matches()&&reads==2);
        assert(!current.slot("fpack/chr/0070000.fpk")&&!current.slot("fpack/stg/cmn0000.fpk"));
        assert(current.slot("fpack/stg/0210000.fpk")==21);
        puts("PASS: compressed ordinary stage recognition, one read, rejects altered data and a different stage.");
    }
    Host h{};h.mod=1;h.scene=8;h.patches.chr_alpha=1;
    static int removed=0;
    h.event=[](StageEvent e){removed+=e==FootShadowRemoved;};
    gx::Batch b;
    auto t=std::make_shared<gx::TexData>();
    t->width=t->height=16;t->id=457;t->hash=5;t->from_stage=t->target_stage=true;
    t->model_role=1;t->levels.emplace_back(256,0xffffffff);b.new_textures.push_back(t);
    for(int n=0;n<6;n++){
        gx::PixelState st{};gx::Cmd c{};c.type=gx::CmdType::Draw;
        c.state=n;c.count=6;c.vfirst=4*n;c.vcount=4;
        if(!n){st.bp[0x28]=64;st.tex_id[0]=457;}
        else{
            st.bp[0x40]=n==2?17:1;st.bp[0x41]=1|(4<<8)|(5<<5);
            if(n==3)st.proj[6]=1;
            if(n==4){st.bp[0x28]=64;st.tex_is_efb[0]=true;}
        }
        b.cmds.push_back(c);b.states.push_back(st);
        for(int i=0;i<4;++i){
            auto& v=b.verts.emplace_back();
            v.pos[0]=(i&1)*2;v.pos[1]=0;v.pos[2]=(i>>1)-8;
            for(auto& ch:v.col[0])ch=n==5?222:0;
            v.col[0][3]=130;
        }
    }
    assert(modify(b,h));assert(removed==1&&!b.cmds[1].count);
    for(int n:{0,2,3,4,5})assert(b.cmds[n].count);
    b.new_textures.clear();b.cmds[1].count=6;h.scene=0;
    assert(modify(b,h)&&b.cmds[1].count);
    h.scene=8;h.mod=0;assert(!modify(b,h)&&b.cmds[1].count);
    puts("PASS: shadow removal scoped to selected arena, excludes opaque, HUD, EFB and lit draws, restores when off.");
    for(int mode=1;mode<=3;++mode){
        Host scene{};scene.mod=mode;scene.patches.chr_alpha=1;
        gx::Batch batch;
        for(int role:{1,2}){
            auto tex=std::make_shared<gx::TexData>();
            tex->model_role=role;tex->id=tex->hash=800+role;
            tex->width=tex->height=16;tex->from_stage=tex->target_stage=true;
            tex->levels.emplace_back(256,0xffffffff);batch.new_textures.push_back(tex);
        }
        batch.mtxs={1,0,0,0,0,1,0,0,0,0,1,0};
        // Ground, facade, backdrop, untagged fighter, HUD, EFB, mixed mesh.
        for(U n=0;n<7;++n){
            gx::PixelState st{};st.bp[0x28]=64;
            st.tex_id[0]=n==2?802:n==3?999:801;st.tex_is_efb[0]=n==5;st.proj[6]=n==4;
            gx::Cmd c{};c.type=gx::CmdType::Draw;c.state=n;c.first=batch.indices.size();
            c.count=c.vcount=n==6?6:3;c.vfirst=batch.verts.size();
            for(U i=0;i<c.count;++i){
                batch.indices.push_back(batch.verts.size());
                auto& v=batch.verts.emplace_back();
                bool flat=n==0||i>=3;
                v.pos[0]=i%3==1;v.pos[1]=!flat&&i%3==2;v.pos[2]=-5+(flat&&i%3==2);
            }
            batch.states.push_back(st);batch.cmds.push_back(c);
        }
        assert(modify(batch,scene));
        for(U n=0;n<7;++n)assert(batch.cmds[n].count==(n==1?0u:n==6?6u:3u));
        batch.new_textures.clear();
        auto visible=[&](){batch.cmds[1].count=3;modify(batch,scene);assert(batch.cmds[1].count==3);};
        scene.scene=16;visible();scene.scene=0;
        scene.mod=0;visible();scene.mod=mode;
        batch.cmds[0].count=0;visible();batch.cmds[0].count=3;
        batch.cmds[2].count=0;visible();batch.cmds[2].count=3;
        scene.mod=0;scene.scene=1<<14;batch.cmds[1].count=3;
        modify(batch,scene);
        assert(batch.cmds[0].count&&batch.cmds[1].count==0&&batch.cmds[3].count&&batch.cmds[4].count&&batch.cmds[6].count);
        scene.mod=mode;scene.scene=0;
        batch.indices[3]=50000;visible();
    }
    puts("PASS: all three arenas cull identified upright facades only with separate ground and sky, preserving mixed geometry, HUD, fighters and vanilla.");
}
