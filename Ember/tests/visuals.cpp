// Exercise the production GX material callback with synthetic texture uploads.
// Run from a private test directory. No disc, driver or Android runtime needed.
#include "stages.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <set>
gx::Batch::~Batch() = default; // No GPU batch recycling in this standalone test.
bool write_png(const char*,const uint8_t*,int,int){return false;}
int main(int argc,char** argv){
    assert(argc==2);
    std::ofstream f("materials.txt");
    for(int i=1;i<=6;++i)f<<i<<" "<<i<<"\n";
    f.close();
    Host h{};
    h.g[32]=h.g[33]=2;
    h.patches.chr_alpha=h.patches.stg_alpha=0.5f;
    h.patches.chr_resolution=h.patches.stg_resolution=0.5f;
    constexpr uint32_t original=0xff484848;
    std::set<uint32_t> skyColors;
    for(int mode=0;mode<=3;++mode){
        h.mod=mode;
        std::vector<uint8_t> pixels;
        if(mode){
            std::ifstream s(std::string(argv[1])+"/stage"+std::to_string(mode)+".rgb565",std::ios::binary);
            auto be=[&](){uint32_t n=0;for(int b=0;b<4;++b)n=n*256+s.get();return n;};
            h.skyWidth=be(); h.skyHeight=be();
            assert(h.skyWidth==2980 && h.skyHeight==840);
            pixels.resize(h.skyWidth*h.skyHeight*2);
            s.read(reinterpret_cast<char*>(pixels.data()),pixels.size());assert(s);
            h.sky=pixels.data();
        }
        gx::Batch b;
        for(int i=1;i<=8;++i){
            auto t=std::make_shared<gx::TexData>();
            t->width=t->height=32;t->model_role=i<=6?i:0;t->hash=i==8?1:i;t->from_stage=i!=8&&i!=3;t->target_stage=t->from_stage;
            t->levels.emplace_back(1024,original);
            b.new_textures.push_back(t);
        }
        auto raw=b.new_textures;
        modify(b,h);
        auto sample=[&](int n,int x=0,int y=0){return b.new_textures.at(n-1)->levels.at(0).at(y*32+x);};
        for(const auto& t:raw)assert(t->levels[0][0]==original);
        assert(sample(7)==original && sample(8)==original);
        for(int role:{3,4}){
            assert(b.new_textures.at(role-1)->width==16);
            assert((sample(role)>>24)==127);
        }
        if(!mode){assert(sample(1)==original && sample(2)==original);continue;}
        skyColors.insert(sample(2,8,8));
        if(mode==3)assert(sample(1)!=original && sample(5)!=original);
        if(mode==3){
            assert((sample(5,10,3)>>24)==0 && (sample(5,10,31)>>24)==255);
            assert(b.new_textures.at(1)->wind_sky);
        }
        else assert(sample(1)==0xff000000 && sample(1,3,3)==(mode==1?0xffcdcdcdu:0xffac9383u));
        assert((sample(6)>>24)==0);
    }
    assert(skyColors.size()==3);
    for(int detail:{0,1,2}){
        gx::Batch b;Host host{};host.scene=detail;host.mod=2;
        for(int index:{0,1,2}){
            auto t=std::make_shared<gx::TexData>();
            t->model_role=1;t->id=101+index;t->hash=1;t->from_stage=index!=0;t->target_stage=index==2;
            t->width=t->height=128;t->levels.emplace_back(128*128,original);
            b.new_textures.push_back(t);
        }
        auto fighter=b.new_textures[0];
        modify(b,host);
        assert(b.new_textures[0]==fighter && fighter->width==128 && fighter->levels[0][0]==original);
        assert(b.new_textures[1]->width==(128u>>detail));
        assert(b.new_textures[1]->levels[0][0]==original);
        assert(b.new_textures[2]->width==(128u>>detail));
        assert(b.new_textures[2]->levels[0][0]!=original);
    }
    puts("PASS: Low and Ultra Low target stage data, preserve a fighter with an identical hash and isolate selected grid.");
    for(int role:{3,4}){
        gx::Batch batch;
        Host host{};
        host.patches.chr_alpha=host.patches.stg_alpha=0;
        host.patches.chr_resolution=host.patches.stg_resolution=.5f;
        auto t=std::make_shared<gx::TexData>();t->model_role=role;t->id=role;t->hash=role;
        t->width=t->height=4;t->levels.emplace_back(16,original);t->from_stage=role==4;
        batch.new_textures.push_back(t);
        for(int n=0;n<3;n++){
            gx::Cmd c{};c.type=gx::CmdType::Draw;c.state=n;c.count=6;
            gx::PixelState st{};st.bp[0x28]=n==1?0:64;st.tex_id[0]=role;st.tex_is_efb[0]=n==2;
            batch.cmds.push_back(c);batch.states.push_back(st);
        }
        modify(batch,host);
        assert(!batch.cmds[0].count && batch.cmds[1].count==6 && batch.cmds[2].count==6);
        host.patches.chr_alpha=host.patches.stg_alpha=1;
        batch.cmds[0].count=6;
        host.scene=0;modify(batch,host);assert(batch.cmds[0].count==6);
        batch.new_textures.clear();
        host.scene=4;modify(batch,host);assert(batch.cmds[0].count==0);
        batch.cmds[0].count=6;host.scene=0;modify(batch,host);assert(batch.cmds[0].count==6);
        batch.dead_textures.push_back(role);batch.cmds[0].count=6;
        modify(batch,host);assert(batch.cmds[0].count==6);
    }
    for(int bit=0;bit<12;bit++){
        Host h{};h.scene=32<<bit;h.patches.stg_alpha=1;h.patches.stg_resolution=1;
        if(bit==3)h.filter=[](uint32_t* pixels,int,int){pixels[0]=42;return true;};
        if(bit==4){h.g[27]=1;h.g[21]=1;}
        gx::Batch b;
        for(int n:{0,1}){
            auto t=std::make_shared<gx::TexData>();
            t->id=4000+n;t->hash=777;t->from_stage=n==1;t->model_role=n==1&&bit==11?4:0;
            t->width=t->height=256;t->levels.emplace_back(65536,original);t->levels.emplace_back(16384,original);
            b.new_textures.push_back(t);
        }
        for(int n=0;n<4;n++){
            gx::PixelState st{};gx::Cmd c{};c.type=gx::CmdType::Draw;c.state=n;c.count=bit==6?12:6;
            st.bp[0x28]=64;st.tex_id[0]=n==1?4000:4001;st.proj[6]=n==2;
            if(bit==5)st.bp[0x41]=1|(1<<5);
            if(bit==6||bit==7)st.bp[0x41]=1|(4<<8)|(5<<5);
            if(bit==8)c.prim=1;
            if(n==3||bit==10){st.bp[0]=1<<10;st.bp[0x28]|=65<<12;st.tex_is_efb[1]=n!=3;st.tex_id[1]=4000;}
            b.cmds.push_back(c);b.states.push_back(st);
        }
        modify(b,h);
        auto f=b.new_textures[0],t=b.new_textures[1];
        assert(f->width==256&&f->levels.size()==2);
        assert(t->width==(bit<2?128u:256u));
        if(bit==2)assert(t->levels.size()==1);
        if(bit==3||bit==4)assert(t->levels[0][0]==original&&f->levels[0][0]!=original);
        if(bit>=5&&bit!=9)assert(!b.cmds[0].count);
        for(int n:{1,2,3})assert(b.cmds[n].count);
        b.new_textures.clear();b.cmds[0].count=6;h.scene=0;modify(b,h);
        assert(b.cmds[0].count==6);
    }
    puts("PASS: stage cuts test ordinary stage, same-hash fighter, HUD, mixed passes and reset. Vertical geometry in materials.cpp.");
    std::cout<<"PASS: three sky maps, floor grids, grass, clutter, shadow reduction and unaffected textures.\n";
}
