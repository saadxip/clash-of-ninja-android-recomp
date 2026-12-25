#include <EGL/egl.h>
#include <cassert>
#include <filesystem>
#include <fstream>
#include <cstdio>
#include "output.h"
#include "gx/render_gl.cpp"
void fatal(const char* fmt,...){
    va_list ap;va_start(ap,fmt);vfprintf(stderr,fmt,ap);va_end(ap);std::abort();
}
bool write_png(const char*,const uint8_t*,int,int){return false;}
uint32_t vi_display_height(){return 480;}
namespace gx {
int ember_filter=0,ember_mip=0;
Batch::~Batch()=default;
std::atomic<bool> g_renderer_writes_back{false};
void copy_writeback_done(uint32_t,std::vector<uint8_t>&&){}
}
int main(){
    using namespace gx;
    EGLDisplay d=eglGetDisplay(EGL_DEFAULT_DISPLAY);
    assert(eglInitialize(d,nullptr,nullptr));
    EGLConfig cfg; EGLint count;
    EGLint attr[]={EGL_RED_SIZE,8,EGL_GREEN_SIZE,8,EGL_BLUE_SIZE,8,EGL_ALPHA_SIZE,8,EGL_SURFACE_TYPE,EGL_PBUFFER_BIT,EGL_RENDERABLE_TYPE,0x40,EGL_NONE};
    assert(eglChooseConfig(d,attr,&cfg,1,&count)&&count);
    EGLint wh[]={EGL_WIDTH,640,EGL_HEIGHT,480,EGL_NONE};
    EGLSurface surface=eglCreatePbufferSurface(d,cfg,wh);
    EGLint ctxattr[]={EGL_CONTEXT_CLIENT_VERSION,3,EGL_NONE};
    EGLContext ctx=eglCreateContext(d,cfg,EGL_NO_CONTEXT,ctxattr);
    assert(eglMakeCurrent(d,surface,surface,ctx));
    assert(gl_load_with([](const char* n){return (void*)eglGetProcAddress(n);})>=30);
    printf("%s\n",glGetString(GL_RENDERER));
    render_set_async_shaders(true);render_init(1);
    ShaderKey windKey{};
    windKey.num_texgens=1;windKey.order[0]=64;windKey.cenv[0]=0xfff8;windKey.aenv[0]=0xffc0;
    auto windSource=gen_pixel_shader(windKey);
    assert(windSource.find("stage_wind(")!=std::string::npos);
    GLuint windProgram=build_program(windKey,windSource,nullptr,0,0);
    assert(windProgram);glDeleteProgram(windProgram);
    ember::Output target;
    assert(target.init(640,480));
    render_set_output_fbo(target.fbo());
    render_set_window_size(target.width(),target.height());
    Batch b;
    Cmd p{};p.type=CmdType::Present;
    auto& c=p.copy;c.to_xfb=true;c.src_w=c.dst_w=640;c.src_h=c.dst_h=480;c.completes_frame=true;
    Cmd clear=p;clear.type=CmdType::EfbCopy;
    clear.copy.clear=clear.copy.clear_color=true;
    clear.copy.clear_rgba=0xffffffff;
    b.cmds={p,clear};
    for(int q=-1;q<=4;q++){
        ember_quality=q;
        glBindFramebuffer(GL_FRAMEBUFFER,g_efb_fbo);
        glDisable(GL_SCISSOR_TEST);glClearColor(0.11,0.28,0.45,1);glClear(GL_COLOR_BUFFER_BIT);
        assert(render_execute(b));
        assert(target.show(640,480,q+1)==ember::Output::Ready);
        uint8_t px[4];glReadPixels(320,240,1,1,GL_RGBA,GL_UNSIGNED_BYTE,px);
        assert(px[0]>=26&&px[0]<=30&&px[2]>110&&px[2]<120);
    }
    for(int mode=0;mode<15;++mode)for(int ratio=0;ratio<4;++ratio){
        assert(target.show(640,480,90,ratio|(mode<<3)|(65<<16),true)==ember::Output::Ready);
        uint8_t px[4];glReadPixels(320,240,1,1,GL_RGBA,GL_UNSIGNED_BYTE,px);
        assert(px[0]>=26&&px[0]<=30&&px[2]>110&&px[2]<120);
        glReadPixels(320,2,1,1,GL_RGBA,GL_UNSIGNED_BYTE,px);
        assert((px[2]==0)==(ratio==1));
    }
    assert(target.customFallback());
    {
        ember::Output pattern;assert(pattern.init(640,480));
        glBindFramebuffer(GL_FRAMEBUFFER,pattern.fbo());
        glDisable(GL_SCISSOR_TEST);
        glClearColor(.25,.25,.25,1);glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);glScissor(319,239,1,1);
        glClearColor(.45,.45,.45,1);glClear(GL_COLOR_BUFFER_BIT);glDisable(GL_SCISSOR_TEST);
        for(int mode:{1,13,14}){
            int last=-1;
            for(int level=1;level<=9;level++){
                assert(pattern.show(640,480,90,(mode<<3)|(level<<24),true)==ember::Output::Ready);
                uint8_t p[4];glReadPixels(319,239,1,1,GL_RGBA,GL_UNSIGNED_BYTE,p);
                if(last!=-1)assert(mode==13?p[0]<last:p[0]>last);
                last=p[0];
            }
        }
        puts("PASS: 9 distinct levels for Balanced, Bilinear Soft and Adaptive Sharpen, verified by pixel readback.");
    }
    auto here=std::filesystem::current_path();
    auto tmp=here/"build/gles/fixture";
    std::filesystem::create_directories(tmp/"Shaders/Lossless");
    std::filesystem::current_path(tmp);
    for(bool valid:{false,true}){
        std::ofstream f("Shaders/Lossless/custom.glsl");
        if(valid) f<<GCN_GLSL_VERSION<<"out vec4 color;void main(){color=vec4(0.0,0.9,0.1,1.0);}";
        else f<<"broken glsl input";
        f.close();
        ember::Output user;assert(user.init(640,480));
        glBindFramebuffer(GL_FRAMEBUFFER,user.fbo());glClearColor(.15,.15,.15,1);glClear(GL_COLOR_BUFFER_BIT);
        assert(user.show(640,480,98,12<<3)==ember::Output::Ready);
        uint8_t px[4];glReadPixels(320,240,1,1,GL_RGBA,GL_UNSIGNED_BYTE,px);
        assert((px[1]>220)==valid);assert(user.customFallback()!=valid);
    }
    std::filesystem::current_path(here);
    puts("PASS: custom fragment shader, missing and malformed GLSL fallback to Bicubic.");
    puts("PASS: GLES scaling, 60 profile/ratio combinations, letterboxing and repeated presentation.");
    p.copy.dst_h=p.copy.src_h=240;p.copy.completes_frame=false;
    b.cmds={p};assert(!render_execute(b));
    p.copy.dest=640*2*240;p.copy.completes_frame=true;
    b.cmds={p};assert(render_execute(b));
    // Reproduce rapid pulses entirely inside a headless EGL pbuffer. An
    // incomplete or suppressed picture must not reach the window buffer.
    for(int rate:{90,120}){
        ember::Output view;assert(view.init(640,480));
        render_set_output_fbo(view.fbo());
        p.copy.dest=0;p.copy.dst_h=p.copy.src_h=480;
        b.cmds={p,clear};
        bool stopped=false;
        for(int i=0;i<rate*2;++i){
            auto v=float(i%2);
            glBindFramebuffer(GL_FRAMEBUFFER,g_efb_fbo);
            glDisable(GL_SCISSOR_TEST);glClearColor(v,v,v,1);glClear(GL_COLOR_BUFFER_BIT);
            assert(render_execute(b));
            auto verdict=view.show(640,480,i*1000LL/rate);
            assert(verdict!=ember::Output::Fault);
            if(verdict==ember::Output::Flash){stopped=true;break;}
            if(i%2)assert(verdict==ember::Output::Hold);
            uint8_t pixel[4];glReadPixels(320,240,1,1,GL_RGBA,GL_UNSIGNED_BYTE,pixel);
            assert(pixel[0]==0&&pixel[1]==0&&pixel[2]==0);
        }
        assert(stopped);
    }
    for(int rate:{30,45,65,90,120}){
        ember::FlashGuard guard;
        int white=0,stop=0;
        for(int i=0;i<rate*2;i++){
            auto v=guard.accept(i%2?255:0,int64_t(i)*1000/rate);
            if(v==ember::FlashGuard::Show&&i%2)white++;
            if(v==ember::FlashGuard::Stop){stop++;break;}
        }
        assert(!white&&stop);
    }
    ember::FlashGuard guard;
    assert(guard.accept(255,1)==ember::FlashGuard::Hold);
    assert(guard.accept(255,160)==ember::FlashGuard::Show);
    puts("PASS: captured before EFB clear, six postprocess paths, split copies, 5 rates, held inversions.");
    // Use the actual generated GX program. Keep BP registers constant while
    // switching fog off and on to exercise cached uniform invalidation.
    {
        GLuint vao,buffer;
        glGenVertexArrays(1,&vao);glBindVertexArray(vao);
        glGenBuffers(1,&buffer);glBindBuffer(GL_ARRAY_BUFFER,buffer);
        const GLfloat triangle[]={-1,-1,-.5f,3,-1,-.5f,-1,3,-.5f};
        glBufferData(GL_ARRAY_BUFFER,sizeof(triangle),triangle,GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0,3,GL_FLOAT,GL_FALSE,0,nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER,0);
        gl_state_invalidate();uniforms_invalidate();
        PixelState state{};
        state.proj[0]=state.proj[2]=state.proj[4]=state.proj[6]=1;
        state.bp[0xf3]=0x3f0000; // alpha always
        state.bp[0xef]=0xffffff;
        state.bp[0xf0]=1;
        state.bp[0xf2]=0xff0000; // red fog, black material
        for(int curve:{2,4,5,6,7})for(int proj:{0,1}){
            state.bp[0xf1]=(curve<<21)|(proj<<20)|0xbf800; // C = -1
            const auto bp=state.bp[0xf1];
            for(bool off:{false,true,true,false}){
                render_set_disable_fog(off);
                apply_state(state,0);
                assert(!g_draw_skip && g_applied.pr && state.bp[0xf1]==bp);
                const auto& pr=*g_applied.pr;
                GLint mode=-1;
                glGetUniformiv(pr.prog,pr.u_fogmode,&mode);
                assert(mode==(off?0:(curve|(proj<<3))));
                const float id[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
                glUniformMatrix4fv(pr.u_proj,1,GL_FALSE,id);
                glUniform4f(pr.u_vp_a,0,1,0,1);
                glUniform4f(pr.u_vp_b,0,1,0,0);
                glUniform4f(pr.u_zproj,1,0,0,1);
                glDisable(GL_SCISSOR_TEST);glDisable(GL_BLEND);
                glDisable(GL_DEPTH_TEST);glDisable(GL_CULL_FACE);
                glViewport(0,0,32,32);glColorMask(1,1,1,1);
                glClearColor(0,1,0,1);glClear(GL_COLOR_BUFFER_BIT);
                glDrawArrays(GL_TRIANGLES,0,3);
                uint8_t sample[4];
                glReadPixels(16,16,1,1,GL_RGBA,GL_UNSIGNED_BYTE,sample);
                assert(glGetError()==GL_NO_ERROR);
                assert(sample[1]<3&&sample[2]<3);
                assert(off?sample[0]<3:sample[0]>248);
            }
        }
        glDeleteBuffers(1,&buffer);glDeleteVertexArrays(1,&vao);
        puts("PASS: live GX fog disable/restore, 5 fog curves x 2 projections, unchanged BP registers and verified output pixels.");
    }
}
