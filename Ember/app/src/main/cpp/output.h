#pragma once
#include "gx/gl.h"
#include "scaling.h"
#include <algorithm>
#include <cstdint>
#include <cmath>
namespace ember {
// Hold a sudden, nearly full-screen luminance inversion until it persists.
// No additional swaps on a held frame. The compositor keeps the last image.
class FlashGuard {
    int shown=0, previous=0;
    int64_t candidate=-1, since=-1, lastEdge=-1;
public:
    enum Result { Show, Hold, Stop };
    Result accept(int luma,int64_t ms){
        bool edge=std::abs(previous-luma)>=136;
        previous=luma;
        if(edge){
            if(lastEdge<0||ms-lastEdge>320)since=ms;
            else if(ms-since>=1100)return Stop;
            lastEdge=ms;
        }
        if(std::abs(luma-shown)>=136){
            if(candidate<0||edge)candidate=ms;
            if(ms-candidate<145)return Hold;
        }
        candidate=-1;shown=luma;
        return Show;
    }
};
// The scanout texture is separate from the GX EFB and survives an EFB clear.
// An EGL back buffer has undefined contents after a swap and is never re-used.
inline float aspect(int flags,int w,int h){
    switch(flags&3){
        case 1:return 16.f/9;
        case 2:return 4.f/3;
        case 3:return float(w)/std::max(1,h);
        default:return flags&4?float(w)/std::max(1,h):4.f/3;
    }
}
class Output {
    Scaler scaler;
    GLuint image=0,scan=0,probe=0,tiny=0;
    int w=0,h=0;
    FlashGuard guard;
    static bool target(GLuint& tex,GLuint& fbo,int w,int h){
        glGenTextures(1,&tex);glBindTexture(GL_TEXTURE_2D,tex);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glGenFramebuffers(1,&fbo);glBindFramebuffer(GL_FRAMEBUFFER,fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,tex,0);
        return glCheckFramebufferStatus(GL_FRAMEBUFFER)==GL_FRAMEBUFFER_COMPLETE;
    }
public:
    bool customFallback()const{return scaler.fallback();}
    unsigned fbo()const{return scan;}
    int width()const{return w;}
    int height()const{return h;}
    bool init(int screenW,int screenH){
        int unit=std::min({screenW/4,screenH/3,540});
        if(unit<=0)return false;
        w=4*unit;h=3*unit;
        glActiveTexture(GL_TEXTURE0);
        if(!target(image,scan,w,h)||!target(tiny,probe,16,12))return false;
        glBindFramebuffer(GL_FRAMEBUFFER,0);glBindTexture(GL_TEXTURE_2D,0);
        return true;
    }
    enum Result { Ready, Hold, Flash, Fault };
    Result show(int screenW,int screenH,int64_t ms,int flags=0,bool repeat=false){
        if(screenW<4||screenH<3)return Fault;
        glDisable(GL_SCISSOR_TEST);glColorMask(1,1,1,1);
        if(!repeat){
        glBindFramebuffer(GL_READ_FRAMEBUFFER,scan);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER,probe);
        glBlitFramebuffer(0,0,w,h,0,0,16,12,GL_COLOR_BUFFER_BIT,GL_LINEAR);
        glBindFramebuffer(GL_READ_FRAMEBUFFER,probe);
        uint8_t sample[16*12*4]{};
        glReadPixels(0,0,16,12,GL_RGBA,GL_UNSIGNED_BYTE,sample);
        if(glGetError()!=GL_NO_ERROR)return Fault;
        int sum=0;
        for(unsigned i=0;i<sizeof(sample);i+=4)sum+=54*sample[i]+183*sample[i+1]+19*sample[i+2];
        auto verdict=guard.accept(sum/(256*16*12),ms);
        if(verdict!=FlashGuard::Show){
            glBindFramebuffer(GL_FRAMEBUFFER,0);
            return verdict==FlashGuard::Stop?Flash:Hold;
        }
        }
        auto ratio=aspect(flags,screenW,screenH);
        int bw=std::min(screenW,int(std::lround(screenH*ratio)));
        int bh=std::min(screenH,int(std::lround(screenW/ratio)));
        int filter=(flags>>3)&15;
        if(filter==8){
            int factor=std::min(bw/w,bh/h);
            if(factor>0){bw=w*factor;bh=h*factor;}
        }
        const int x=(screenW-bw)/2,y=(screenH-bh)/2;
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
        if(!scaler.draw(image,filter,(flags>>16)&255,x,y,bw,bh,(flags>>24)&15)){
            glBindFramebuffer(GL_READ_FRAMEBUFFER,scan);
            glBlitFramebuffer(0,0,w,h,x,y,x+bw,y+bh,GL_COLOR_BUFFER_BIT,filter==8?GL_NEAREST:GL_LINEAR);
        }
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        return glGetError()==GL_NO_ERROR?Ready:Fault;
    }
};
}
