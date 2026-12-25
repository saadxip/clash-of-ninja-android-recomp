#include "stages.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <cstring>

namespace {
using U=uint32_t;
using Tag=unsigned long long;
U rgba(int r,int g,int b,int a=255){
    return std::clamp(r,0,255)|(std::clamp(g,0,255)<<8)|(std::clamp(b,0,255)<<16)|(U(a)<<24);
}
U pixel(U p,float x,float y,int role,const Host& cfg){
    auto g=cfg.g;int r=p&255,b=(p>>16)&255,v=(p>>8)&255,a=p>>24;
    if(role==3)a=int(a*cfg.patches.chr_alpha);
    if(role==4)a=int(a*cfg.patches.stg_alpha);
    if(role==6&&cfg.mod)a=0;
    if(cfg.mod && (role==1||role==2||role==5)){
        bool night=cfg.mod==2;
        int seed=(int(997*x)*47+int(991*y)*131)%101;
        if(role==1&&cfg.mod!=3){
            int n=2+g[28]*2;
            bool line=fmodf(x*n,1)<0.012f*(1+g[29]) || fmodf(y*n,1)<0.012f*(1+g[29]);
            int white=205+g[30]*12;
            r=v=b=line?g[31]*12:white;
            if(night&&!line){r=r*64/100;v=v*72/100;b=b*84/100;}
        }else if(role==2){
            int sun=15*g[32];
            r=(night?10:90+sun)+y*(night?20:92);
            v=(night?13:147+sun)+y*(night?10:49);
            b=(night?32:208)+g[33]*9;
            if(night&&seed<g[34]&&int(x*997)%9==0)r=v=b=231;
            if(cfg.mod==3){
                r=248;v=190+int(y*48);b=90+int(y*26);
                if((x-.73f)*(x-.73f)+(y-.32f)*(y-.32f)<.008f){v=255;b=201;}
            }
            if(cfg.sky){
                U ix=std::min(cfg.skyWidth-1,U(x*cfg.skyWidth)),iy=std::min(cfg.skyHeight-1,U(y*cfg.skyHeight));
                auto s=cfg.sky+2*(iy*cfg.skyWidth+ix);
                U rgb=s[0]|(s[1]<<8);
                r=(rgb>>11)*255/31+10*(g[32]-2);
                v=((rgb>>5)&63)*255/63+10*(g[32]-2);
                b=(rgb&31)*255/31+10*(g[33]-2);
                if(night&&seed<g[34]&&int(x*997)%9==0)r=v=b=231;
            }
            if(cfg.mod==3 && std::abs(sinf(y*(17+g[35]*6)+sinf(x*6.28f)))<.018f*(1+g[36])){
                r=255;v=197+g[37]*12;b=78;
            }
        }else if(cfg.mod==3&&(role==1||role==5)){
            // Keep only the bottom of mapped grass cards. Ground cover is a
            // short stipple pattern in the floor texture, with no extra mesh.
            if(role==5){
                a=int(a*std::clamp((y-.76f)*20.f,0.f,1.f));
            }
            r=86+12*g[38]+seed/4;v=117+10*g[39]+seed/3;b=36+seed/5;
            if((seed%11)<g[40])v+=13;
            float sy=y*19, sx=x*31;
            int clump=(int(sx)*37+int(sy)*13)%17;
            float u=sx-int(sx),v0=sy-int(sy);
            if(role==1&&clump<3+g[40]&&v0>.36f&&v0<.81f&&
               (std::abs(u+.32f*v0-.69f)<.06f||std::abs(u-.1f*v0-.28f)<.042f)){
                r=158+10*g[38];v=165+8*g[39];b=63;
            }
        }
        if(night&&role!=2&&role!=1){r/=3;v/=3;b/=2;}
    }
    // Static grading is applied at upload, never per output frame.
    if(!g[27]||(g[27]==2&&!role))return rgba(r,v,b,a);
    float l=(r*54+v*183+b*19)/256.f;
    auto grade=[&](float c,int ch){
        c=l+(c-l)*(g[12]*.5f);
        c=(c-128)*(.6f+.2f*g[11])+128+18*(g[10]-2);
        c+=12*(g[13+ch]-2)+(1-ch)*9*(g[16]-2);
        if(g[17]!=2)c=255*powf(std::clamp(c/255.f,0.f,1.f),1.4f-.2f*g[17]);
        if(g[18])c=floorf(c/(1<<g[18]))*(1<<g[18]);
        c+=(g[19]-2)*std::max(0.f,1.f-l/128)*18+(g[20]-2)*std::max(0.f,l/128-1)*18;
        if(g[21])c=255-c;
        if(g[22])c=(c-128)*(1+.08f*g[22])+128;
        c+=g[23]*((int(x*7919+y*1531)%7)-3);
        if(g[24])c=c*(1-.15f*g[24])+.15f*g[24]*l*(1.25f-.23f*ch);
        if(g[25])c=std::max(c,float(g[25]*6));
        if(g[26])c=std::min(c,255.f-g[26]*7);
        return int(c);
    };
    return rgba(grade(r,0),grade(v,1),grade(b,2),a);
}
}
// Rebase native mip chains, or generate a box-filtered level for non-mipmapped
// textures. The GX coordinate scale still comes from the original BP register.
static void reduceStage(gx::TexData& t,int steps){
    while(steps-->0&&t.width>=32&&t.height>=32){
        U w=t.width/2,h=t.height/2;
        if(t.levels.size()>1&&t.levels[1].size()==size_t(w)*h)t.levels.erase(t.levels.begin());
        else{
            std::vector<U> out(size_t(w)*h);
            auto& pixels=t.levels.front();
            for(U y=0;y<h;y++)for(U x=0;x<w;x++){
                auto src=&pixels[size_t(2*y)*t.width+2*x];
                U col=0;
                for(int shift=0;shift<32;shift+=8){
                    U sum=((src[0]>>shift)&255)+((src[1]>>shift)&255)
                         +((src[t.width]>>shift)&255)+((src[t.width+1]>>shift)&255);
                    col|=((sum+2)/4)<<shift;
                }
                out[y*w+x]=col;
            }
            t.levels.resize(1);t.levels[0]=std::move(out);
        }
        t.width=w;t.height=h;
    }
}
// Limit untagged shadow removal to small, planar, perspective-only,
 // translucent black triangle groups. A recognized floor must also be drawn.
static bool foot(const gx::Batch& b,const gx::Cmd& c,const gx::PixelState& st){
    auto bm=st.bp[0x41],z=st.bp[0x40];
    if(st.proj[6]!=0||c.prim||!(z&1)||(z&16)||!(bm&1)||(bm&2))return false;
    int src=(bm>>8)&7,dst=(bm>>5)&7;
    if(src!=4||dst!=5||c.vcount<4||c.vcount>96||c.vfirst>b.verts.size()||c.vcount>b.verts.size()-c.vfirst)return false;
    float low[3]={1e30f,1e30f,1e30f},high[3]={-1e30f,-1e30f,-1e30f};
    int alpha=0;
    for(U j=0;j<c.vcount;j++){
        const auto& v=b.verts[c.vfirst+j];auto col=v.col[0];
        if(col[0]>52||col[1]>52||col[2]>52||col[3]>206)return false;
        alpha=std::max(alpha,int(col[3]));
        for(int i=0;i<3;i++){
            if(!std::isfinite(v.pos[i]))return false;
            low[i]=std::min(low[i],v.pos[i]);high[i]=std::max(high[i],v.pos[i]);
        }
    }
    float x=high[0]-low[0],y=high[1]-low[1],d=high[2]-low[2];
    return alpha>12&&high[2]<0&&x>0&&x<-.65f*high[2]&&d>.12f*x&&d<3*x&&y<.55f*x;
}
// Classify a complete 0100.dat draw, never individual triangles of a mixed
// mesh. Vertices have already been transformed into view space. Column 1 of
// the GX position matrix gives the stage up direction in that same space.
enum class Plane { Unknown, Ground, Upright };
static Plane stagePlane(const gx::Batch& b,const gx::Cmd& c){
    if(c.prim||!c.count||c.count%3||c.count>6144||c.mtx>=b.mtxs.size()/12||
       c.first>b.indices.size()||c.count>b.indices.size()-c.first||
       c.vfirst>b.verts.size()||c.vcount>b.verts.size()-c.vfirst)return Plane::Unknown;
    const auto* m=b.mtxs.data()+size_t(c.mtx)*12;
    float up2=m[1]*m[1]+m[5]*m[5]+m[9]*m[9];
    // Leave rotated props, cutscene cameras and malformed transforms alone.
    if(!std::isfinite(up2)||up2<1e-10f||m[5]*m[5]<.64f*up2)return Plane::Unknown;
    Plane result=Plane::Unknown;
    for(U k=0;k<c.count;k+=3){
        const U* i=b.indices.data()+c.first+k;
        for(int n=0;n<3;++n)if(i[n]<c.vfirst||i[n]-c.vfirst>=c.vcount)return Plane::Unknown;
        const auto *p=b.verts[i[0]].pos,*q=b.verts[i[1]].pos,*r=b.verts[i[2]].pos;
        float ax=q[0]-p[0],ay=q[1]-p[1],az=q[2]-p[2];
        float bx=r[0]-p[0],by=r[1]-p[1],bz=r[2]-p[2];
        float x=ay*bz-az*by,y=az*bx-ax*bz,z=ax*by-ay*bx;
        float norm2=(x*x+y*y+z*z)*up2, dot=x*m[1]+y*m[5]+z*m[9];
        if(!std::isfinite(norm2)||!std::isfinite(dot))return Plane::Unknown;
        if(norm2<1e-14f)continue;
        Plane face=dot*dot<.015f*norm2?Plane::Upright:
            dot*dot>.94f*norm2?Plane::Ground:Plane::Unknown;
        if(face==Plane::Unknown||(result!=Plane::Unknown&&result!=face))return Plane::Unknown;
        result=face;
    }
    return result;
}
bool modify(gx::Batch& batch,const Host& cfg){
    static std::set<U> hidden,shadows,ground,background,targets,stageIds,stageShadows;
    // Bit order matches the 12 switches in Performance.kt. No file writes.
    const U cuts=(U(cfg.scene)>>5)&4095;
    const bool light=(cfg.scene&4)!=0;
    const bool arena=cfg.mod&&(!cfg.arena||cfg.arena());
    auto erase=[](U id){hidden.erase(id);shadows.erase(id);ground.erase(id);background.erase(id);targets.erase(id);stageIds.erase(id);stageShadows.erase(id);};
    for(auto id:batch.dead_textures)erase(id);
    for(auto& src:batch.new_textures){
        auto& t=*src;
        if(!t.hash||t.levels.empty()||t.levels.front().size()<size_t(t.width)*t.height)continue;
        const bool selected=arena&&t.target_stage&&t.from_stage;
        int role=t.model_role;
        if(!selected&&role!=3&&role!=4)role=0;
        erase(t.id);
        const bool stage=t.from_stage&&role!=3;
        if(stage&&t.id){
            stageIds.insert(t.id);
            if(role==4)stageShadows.insert(t.id);
        }
        const U local=stage?cuts:0;
        if(selected&&t.id&&(cfg.replacement||role==1||role==2)){
            targets.insert(t.id);
            if(role==1)ground.insert(t.id);
            if(role==2)background.insert(t.id);
        }
        if((cfg.scene&16)&&selected){
            if(!(local&31))continue;
            role=0;
        }
        if(t.id&&(role==3||role==4))shadows.insert(t.id);
        int detail=(t.from_stage&&role!=3&&role!=4)?(cfg.scene&3):0;
        if(role!=4){
            if(local&1)++detail;
            if((local&2)&&std::max(t.width,t.height)>=256)++detail;
        }
        if((role==3&&cfg.patches.chr_alpha==0)||(role==4&&cfg.patches.stg_alpha==0)){
            if(t.id)hidden.insert(t.id);
        }
        bool shadow=(role==3&&cfg.patches.chr_resolution<1)||(role==4&&cfg.patches.stg_resolution<1);
        bool grade=!(local&16)&&(cfg.g[27]==1||(cfg.g[27]==2&&role));
        // Only process mid-size diffuse textures. No per-frame readback of game data.
        const bool gpu=!(local&8)&&(!t.from_stage||(!light&&!detail))&&cfg.filter&&cfg.quality>=0&&t.width>=64&&t.height>=64&&t.width<=1024&&t.height<=1024&&!shadow;
        if(!gpu&&!grade&&!shadow&&!detail&&!(selected&&role)&&!(local&4))continue;
        auto edited=std::make_shared<gx::TexData>(t);
        Host layer=cfg;
        if(!grade)layer.g[27]=0;
        if(!selected)layer.mod=0;
        edited->wind_sky=selected&&cfg.mod==3&&role==2&&!light;
        if(selected&&role==1&&cfg.mod<=2&&!grade&&!light&&!detail){
            edited->grid_style=8192|(cfg.mod==2?4096:0)|cfg.g[28]|(cfg.g[29]<<3)|(cfg.g[30]<<6)|(cfg.g[31]<<9);
        }
        U w=t.width,h=t.height;
        if(grade||shadow||(selected&&role))for(auto& level:edited->levels){
            if(level.size()<size_t(w)*h)break;
            for(U y=0;y<h;y++)for(U x=0;x<w;x++){
                U& p=level[y*w+x];

                p=pixel(p,float(x)/w,float(y)/h,role,layer);
            }
            w=std::max(1u,w/2);h=std::max(1u,h/2);
        }
        if(shadow&&edited->levels.size()==1&&t.width>1&&t.height>1){
            std::vector<U> small;
            for(U y=0;y<t.height/2;y++)for(U x=0;x<t.width/2;x++)small.push_back(edited->levels[0][2*y*t.width+2*x]);
            edited->levels.push_back(std::move(small));
        }
        if(shadow&&edited->levels.size()>1){
            edited->width=std::max(1u,t.width/2);edited->height=std::max(1u,t.height/2);
            edited->levels.erase(edited->levels.begin());
        }
        if(detail)reduceStage(*edited,detail);
        if(local&4)edited->levels.resize(1);
        if(gpu)cfg.filter(edited->levels.front().data(),edited->width,edited->height);
        src=edited;
    }
    bool seen=false, floor=false;
    const bool clean=arena&&!(cfg.scene&16)&&!cfg.replacement;
    bool plane=false, sky=false;
    std::vector<gx::Cmd*> facades,verticals;
    bool taggedFloor=false;
    for(auto& cmd:batch.cmds){
        if(cmd.type!=gx::CmdType::Draw||!cmd.count||cmd.state>=batch.states.size())continue;
        const auto& st=batch.states[cmd.state];
        int count=((st.bp[0]>>10)&15)+1;
        bool tagged=false,mixed=false,efb=false,shadow=false,knownFloor=false;
        bool groundOnly=clean && st.proj[6]==0,usesGround=false;
        for(int i=0;i<count;i++){
            auto order=st.bp[0x28+i/2]>>(12*(i&1));
            int m=order&7;
            if(!(order&64))continue;
            if(st.tex_is_efb[m]){groundOnly=false;efb=true;continue;}
            U id=st.tex_id[m];
            if(cuts){
                if(stageIds.count(id))tagged=true;else mixed=true;
                shadow|=stageShadows.count(id)!=0;
                knownFloor|=ground.count(id)!=0;
            }
            if(hidden.count(id)||(light&&shadows.count(id))){cmd.count=0;break;}
            if(!arena||st.proj[6]!=0||!targets.count(id)){groundOnly=false;continue;}
            seen=true;
            if(ground.count(id)){usesGround=true;floor=true;if(cfg.event)cfg.event(FloorSeen);}
            else groundOnly=false;
            if(background.count(id)){sky=true;if(cfg.event)cfg.event(BackgroundSeen);}
        }
        // Require a perspective draw with positively identified stage data.
        // Never discard a mixed pass (fighter, UI or unknown sampler).
        if(cmd.count&&tagged&&!mixed&&st.proj[6]==0&&(cuts&0xfe0)){
            U bm=st.bp[0x41];
            bool blended=(bm&1)&&!(bm&2);
            bool alpha=blended&&((bm>>8)&7)==4&&((bm>>5)&7)==5;
            bool additive=blended&&((bm>>5)&7)==1;
            bool translucent=alpha&&!(st.bp[0x40]&16);
            bool hide=((cuts&32)&&additive)||((cuts&64)&&translucent&&cmd.count>6)
                     ||((cuts&128)&&translucent&&cmd.count<=6&&!cmd.prim)
                     ||((cuts&256)&&cmd.prim)||((cuts&1024)&&efb);
            bool shade=(cuts&2048)&&(shadow||foot(batch,cmd,st));
            if(shade)cmd.count=0;
            else if((!knownFloor&&hide)||(cuts&512)){
                auto planeType=stagePlane(batch,cmd);
                if(planeType==Plane::Ground)taggedFloor=true;
                else if(!knownFloor&&hide)cmd.count=0;
                else if(planeType==Plane::Upright)verticals.push_back(&cmd);
            }
        }
        if(groundOnly&&usesGround&&cmd.count){
            auto kind=stagePlane(batch,cmd);
            if(kind==Plane::Ground)plane=true;
            if(kind==Plane::Upright)facades.push_back(&cmd);
        }
    }
    if(taggedFloor)for(auto* cmd:verticals)cmd->count=0;
    if(plane&&sky)for(auto* cmd:facades)cmd->count=0;
    if(floor&&((cfg.scene&12)||cfg.patches.chr_alpha==0)){
        for(auto& c:batch.cmds){
            if(c.type!=gx::CmdType::Draw||!c.count||c.state>=batch.states.size())continue;
            const auto& st=batch.states[c.state];
            if(!foot(batch,c,st))continue;
            bool excluded=false;
            for(U i=0;i<=((st.bp[0]>>10)&15);++i){
                auto order=st.bp[0x28+i/2]>>(12*(i&1));
                if((order&64)&&(st.tex_is_efb[order&7]||targets.count(st.tex_id[order&7])))excluded=true;
            }
            if(!excluded){c.count=0;if(cfg.event)cfg.event(FootShadowRemoved);}
        }
    }
    return seen;
}
