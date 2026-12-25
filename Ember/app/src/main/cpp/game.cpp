#include "api.h"
#include "device/title.h"
#include "runtime.h"
#include "input_script.h"
#include "gx/render_gl.h"
#include "gx/gl.h"
#include "hw/pad.h"
#include "stages.h"
#include "output.h"
#include "pacing.h"
#include <EGL/egl.h>
#include <dlfcn.h>
#include <chrono>
#include <thread>
#include <unistd.h>
#include <algorithm>

bool (*ember_read)(uint64_t,void*,uint32_t)=nullptr;
namespace gx {int ember_filter,ember_mip;extern int ember_quality;}
bool (*ember_wind)(uint8_t*)=nullptr;
bool (*ember_arena)()=nullptr;
extern std::atomic<uint64_t> ember_vi_us;
static Host* session=nullptr;
// One tag per GameCube cache line. Recheck edge lines on padded DVD reads.
static std::atomic<uint8_t> stagePages[RAM_SIZE/32]{};
static std::atomic<uint64_t> epoch{};
void ember_dma(uint64_t offset,uint32_t dest,uint32_t amount){
    if(!session||!amount||dest>=RAM_SIZE||amount>RAM_SIZE-dest)return;
    auto kind=session->origin(offset,amount);
    uint32_t end=dest+amount;
    for(uint32_t i=dest/32;i*32<end;i++){
        uint8_t value=0;
        if(dest<=i*32&&end>=(i+1)*32){
            value=kind;
            if(kind==3){value=session->origin(offset+i*32-dest,32);if(value==3)value=0;}
        }
        stagePages[i].store(value,std::memory_order_relaxed);
    }
    ++epoch;
}
static std::atomic<bool> liveStage{};
uint64_t ember_stage_epoch(){
    return (epoch.load()<<17)|uint64_t(session?session->settings()&0x1fff7:0);
}
uint8_t ember_stage_texture(uint32_t addr,uint32_t length,uint32_t fmt,uint32_t w,uint32_t height){
    if(!session||addr>=RAM_SIZE||!length||length>RAM_SIZE-addr)return 0;
    uint8_t type=stagePages[addr/32].load(std::memory_order_relaxed),role=0;
    if(type)for(uint32_t i=addr/32+1;i*32<addr+length;i++)
        if(stagePages[i].load(std::memory_order_relaxed)!=type){type=0;break;}
    const bool selected=session->mod&&session->arena();
    if(type==2&&!selected)type=1;
    if((selected||(!type&&(session->settings()>>5)))&&type!=1&&session->identify){
        role=session->identify(phys_ptr(0),RAM_SIZE,addr,fmt,w,height);
        if(role==4){type=1;role=0;}
        else if(role&&selected)type=2;
        else role=0;
    }
    if(!type)return 0;
    return uint8_t(type | ((session->settings()&7)<<2) | (role<<5) | (session->settings()&16?128:0));
}
uint32_t boot_load(const char*);
bool audio_open();
void audio_set_pitch(int percent);
void audio_mute_music(bool);
using Clock=std::chrono::steady_clock;
namespace {
struct EGLApi {
    void* handle=nullptr;
    void* gl=nullptr;
    EGLDisplay display=EGL_NO_DISPLAY;
    EGLSurface surface=EGL_NO_SURFACE;
    decltype(&eglGetProcAddress) proc=nullptr;
    decltype(&eglSwapBuffers) swap=nullptr;
    bool open(Host& host,bool angle){
        handle=dlopen(angle?"libEGL_angle.so":"libEGL.so",RTLD_NOW|RTLD_LOCAL);
        gl=dlopen(angle?"libGLESv2_angle.so":"libGLESv3.so",RTLD_NOW|RTLD_LOCAL);
        if(!handle||!gl)return false;
#define EGL_FUNC(F) auto F=(decltype(&::F))dlsym(handle,#F); if(!F)return false
        EGL_FUNC(eglGetProcAddress);EGL_FUNC(eglSwapBuffers);EGL_FUNC(eglGetDisplay);
        EGL_FUNC(eglInitialize);EGL_FUNC(eglChooseConfig);EGL_FUNC(eglCreateContext);
        EGL_FUNC(eglCreateWindowSurface);EGL_FUNC(eglMakeCurrent);EGL_FUNC(eglSwapInterval);
        proc=eglGetProcAddress; swap=eglSwapBuffers;
        if(angle){
            using GetDisplay=EGLDisplay(*)(EGLenum,void*,const EGLint*);
            auto get=(GetDisplay)proc("eglGetPlatformDisplayEXT");
            const EGLint vk[]={0x3203,0x3450,EGL_NONE}; // ANGLE type = Vulkan
            if(!get)return false;
            display=get(0x3202,EGL_DEFAULT_DISPLAY,vk);
        }else display=eglGetDisplay(EGL_DEFAULT_DISPLAY);
        if(!display||!eglInitialize(display,nullptr,nullptr))return false;
        const EGLint a[]={EGL_SURFACE_TYPE,EGL_WINDOW_BIT,EGL_RENDERABLE_TYPE,0x40,
            EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_SAMPLE_BUFFERS,0,EGL_NONE};
        EGLConfig config;EGLint count;
        if(!eglChooseConfig(display,a,&config,1,&count)||!count)return false;
        EGL_FUNC(eglGetConfigAttrib);
        EGLint fmt=0, samples=0;
        if(!eglGetConfigAttrib(display,config,EGL_NATIVE_VISUAL_ID,&fmt)||
           !eglGetConfigAttrib(display,config,EGL_SAMPLE_BUFFERS,&samples)||samples)return false;
        if(fmt&&ANativeWindow_setBuffersGeometry(host.window,0,0,fmt))return false;
        EGLint ctx[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
        auto c=eglCreateContext(display,config,EGL_NO_CONTEXT,ctx);
        if(!c)return false;
        surface=eglCreateWindowSurface(display,config,host.window,nullptr);
        if(!surface||!eglMakeCurrent(display,surface,surface,c))return false;
        eglSwapInterval(display,host.g[8]?1:0);return true;
    }
} egl;
void* resolve(const char* name){
    void* f=dlsym(egl.gl,name);return f?f:(void*)egl.proc(name);
}
void poll(Host& h){
    for(int i=0;i<4;i++){
        uint64_t v=h.input(i);
        PadState p;p.connected=i==0||v!=0;p.buttons=v;
        p.stick_x=v>>16;p.stick_y=v>>24;p.cstick_x=v>>32;p.cstick_y=v>>40;
        p.trig_l=v>>48;p.trig_r=v>>56;pad_set_state(i,p);
    }
}
}
extern "C" __attribute__((visibility("default"))) const char* ember_game(Host* host){
    if(!host)return EXPECT_DOL;
    auto& h=*host;
#ifdef EMBER_DEVICE
    auto profile=profileFor(h.discId);
    if(!profile||!h.dol)return "Disc has no translation profile";
    ember_disc_id=profile->id;
#endif
    if(!egl.open(h,h.g[3]==1))return "EGL failed. Select system GLES.";
    if(gl_load_with(resolve)<GCN_GL_VERSION_MIN)return "OpenGL ES 3 required";
    session=&h;ember_wind=h.wind;ember_arena=[](){return liveStage.load()&&session->arena();};
    int nice=h.patches.worker_nice;
    if(nice||h.g[2])setenv("GCN_WORKER_NICE",nice?std::to_string(nice).c_str():"6",1);
    ember_read=h.read; g_save_dir=".";
    mem_init();timing_init();input_script_init();
    int applied=-1;
    auto applySpeed=[&](int tuning){
        const int requested=tuning&511;
        if(applied==requested)return;
        applied=requested;
        const int percent=requested&255;
        clock_set_scale(percent*.01);
        // Unlimited has no fixed audio rate. Keep natural pitch in that mode.
        audio_set_pitch((requested&256)&&percent?percent:100);
    };
    applySpeed(h.tuning());
    gx::ember_filter=h.g[4];gx::ember_mip=h.g[5];
    if(h.g[6])gx::render_set_shader_cache("shader-cache-06.bin");
    gx::render_set_async_shaders(h.g[7]!=0);
    constexpr float scales[]={1,1,1.5,2,2.5,3,4};
    int index=h.g[0]?h.g[0]:((h.g[1]==4||h.patches.worker_nice)?1:3);
    gx::render_init(scales[index]);
    gx::ember_quality=h.quality;
    ember::Output output;
    if(!output.init(ANativeWindow_getWidth(h.window),ANativeWindow_getHeight(h.window)))return "DISPLAY";
    gx::render_set_window_size(output.width(),output.height());
    gx::render_set_output_fbo(output.fbo());
    // Shader binary fallback can leave an error queued even after a good source link.
    for(int i=0;i<8&&glGetError()!=GL_NO_ERROR;i++){}
    audio_mute_music(false);
    audio_open();
    poll(h);
    auto entry=boot_load("local.iso");
#ifdef EMBER_DEVICE
    try{compileDisc(h.dol,profile,entry);}
    catch(const std::exception& ex){static std::string failure; failure=ex.what();return failure.c_str();}
#endif
    threads_start_boot(entry);
    auto last=Clock::now();
    ember::FrameTimer timer;
    int ticks=0;double total=0;
    ember::PresentationClock pacing;
    bool pending=false,seenArena=false;
    auto retry=last;
    auto frameStart=last;
    while(true){
        poll(h);
        const int tuning=h.tuning();
        applySpeed(tuning);
        int flags=h.display()|(((tuning>>9)&15)<<24);
        int cap=std::clamp((flags>>8)&255,1,120);
        const auto polling=Clock::now();
        pacing.select(cap,polling);
        int wait=pacing.waitMs(polling);
        auto batch=gx::take_batch(wait);
        if(!batch&&!wait)std::this_thread::sleep_until(pacing.deadline());
        if(batch){
            h.scene=h.settings();
            seenArena=modify(*batch,h)||seenArena;
            if(flags&4){
                auto ratio=ember::aspect(flags,ANativeWindow_getWidth(h.window),ANativeWindow_getHeight(h.window));
                for(auto& st:batch->states)if(st.proj[6]==0&&ratio>0)st.proj[0]*=(4.f/3)/ratio;
            }
            gx::render_set_disable_fog((flags&DisableFogFlag)!=0);
            if(gx::render_execute(*batch)){
                liveStage=seenArena&&h.arena();
                h.visible(liveStage.load());seenArena=false;
                pending=true;
                auto t=Clock::now();
                total+=std::chrono::duration<double,std::milli>(t-frameStart).count();
                frameStart=t;++ticks;
            }
        }
        auto now=Clock::now();
        if(now-frameStart>std::chrono::seconds(45))return "NO_FRAMES";
        // Only present a previously accepted scanout again for high-refresh panels.
        // Never synthesize input, VI interrupts, audio blocks or simulation ticks.
        if(now<retry||!pacing.ready(pending,now))continue;
        auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
        auto verdict=output.show(ANativeWindow_getWidth(h.window),ANativeWindow_getHeight(h.window),ms,flags,!pending);
        h.shaderFallback(((flags>>3)&15)==12&&output.customFallback());
        if(verdict==ember::Output::Flash)return "FLASH";
        if(verdict==ember::Output::Fault)return "DISPLAY";
        if(verdict==ember::Output::Hold){
            retry=now+std::chrono::milliseconds(150);continue;
        }
        pacing.presented(pending,now);
        pending=false;
        if(!egl.swap(egl.display,egl.surface))return "Surface closed";
        h.shown(ember_vi_us.load(std::memory_order_relaxed));
        now=Clock::now();
        double elapsed=std::chrono::duration<double>(now-last).count();
        // Only the presentation hook uses 30 Hz units. Never scale the VI twice.
        const int hooks=timer.advance(h.patches,elapsed);
        last=now;
        if(hooks>0)gx::render_report_frame("Android",elapsed*1000/hooks);
        if(ticks>=120){
            double mean=total/ticks;
            int next=std::clamp(index+(mean>23?-1:mean<17.3?1:0),1,(h.g[1]==4||h.patches.worker_nice)?3:6);
            if(!h.g[0]&&next!=index){index=next;gx::render_set_internal_scale(scales[index]);}
            ticks=0;total=0;
        }
    }
}
