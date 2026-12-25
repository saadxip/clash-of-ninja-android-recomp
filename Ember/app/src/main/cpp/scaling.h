#pragma once
#include "gx/gl.h"
#include <string>
#include <fstream>
namespace ember {
// Portable ES postprocessing profiles. No external vendor binaries.
class Scaler {
    GLuint program=0,vao=0;
    GLint mode=-1,gain=-1,level=-1;
    bool failed=false,triedCustom=false;
    GLuint customProgram=0;
    GLint customGain=-1,customLevel=-1;
    bool build(const char* user=nullptr){
        static const char* vertex=GCN_GLSL_VERSION R"(
out vec2 uv;
void main(){
    vec2 p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
    uv=p;gl_Position=vec4(p*2.-1.,0.,1.);
})";
        static const char* frag=GCN_GLSL_VERSION R"(
uniform highp sampler2D image0;
uniform int mode;
uniform float gain;
uniform float strength;
in vec2 uv;
out vec4 color;
float kernel(float x){
    x=abs(x);
    if(mode==10){
        float a=3.14159265*x;
        return a<.0001?1.:sin(a)*sin(.5*a)*2./(a*a);
    }
    return x<1.?((1.5*x-2.5)*x)*x+1.:((-.5*x+2.5)*x-4.)*x+2.;
}
void main(){
    vec2 stepUV=1./vec2(textureSize(image0,0));
    if(mode==9||mode==10){
        vec2 p=uv/stepUV-.5,base=floor(p);
        vec3 sum=vec3(0.);float weight=0.;
        for(int j=-1;j<=2;j++)for(int i=-1;i<=2;i++){
            vec2 q=base+vec2(i,j);float w=kernel(p.x-q.x)*kernel(p.y-q.y);
            sum+=texture(image0,(q+.5)*stepUV).rgb*w;weight+=w;
        }
        vec3 baseColor=texture(image0,uv).rgb;
        color=vec4(clamp(mix(baseColor,sum/max(weight,.0001),strength),0.,1.),1.);return;
    }
    vec3 c=texture(image0,uv).rgb;
    vec2 x=vec2(stepUV.x,0.),y=vec2(0.,stepUV.y);
    vec3 l=texture(image0,uv-x).rgb,r=texture(image0,uv+x).rgb;
    vec3 u=texture(image0,uv+y).rgb,d=texture(image0,uv-y).rgb;
    vec3 smoothC=(l+r+u+d)*.25;
    if(mode==13){color=vec4(mix(c,smoothC,.36*strength),1.);return;}
    if(mode==14){
        vec3 lo=min(c,min(min(l,r),min(u,d)));
        vec3 hi=max(c,max(max(l,r),max(u,d)));
        vec3 headroom=max(vec3(0.),min(lo,vec3(1.)-hi));
        vec3 adapt=sqrt(headroom/max(hi,vec3(.001)));
        color=vec4(clamp(c+(c-smoothC)*adapt*strength,0.,1.),1.);return;
    }
    float a=length(l-r),b=length(u-d);
    vec3 edge=mix(.5*(l+r),.5*(u+d),a/max(.001,a+b));
    float amount=mode==1?.25:mode==2?.64:mode==3?.98:mode==4?.32:mode==5?.44:mode==6?.57:mode==7?.83:mode==11?.49:gain;
    if(mode>=4&&mode<=6)smoothC=mix(smoothC,edge,.85-.26*float(mode-4));
    if(mode==7)amount/=1.+length(c-smoothC);
    if(mode==11)c=mix(c,edge,.3*strength*(1.-smoothstep(.02,.35,a+b)));
    color=vec4(c+clamp((c-smoothC)*amount*strength,vec3(-.12),vec3(.12)),1.);
})";
        GLuint pr=glCreateProgram();
        for(int n=0;n<2;n++){
            GLuint shader=glCreateShader(n?GL_FRAGMENT_SHADER:GL_VERTEX_SHADER);
            const char* src=n?(user?user:frag):vertex;
            glShaderSource(shader,1,&src,nullptr);glCompileShader(shader);
            glAttachShader(pr,shader);glDeleteShader(shader);
        }
        glLinkProgram(pr);GLint ok=0;glGetProgramiv(pr,GL_LINK_STATUS,&ok);
        if(!ok){glDeleteProgram(pr);if(!user)failed=true;return false;}
        if(user){
            customProgram=pr;customLevel=glGetUniformLocation(pr,"strength");customGain=glGetUniformLocation(pr,"gain");return true;
        }
        program=pr;glGenVertexArrays(1,&vao);
        level=glGetUniformLocation(pr,"strength");mode=glGetUniformLocation(pr,"mode");gain=glGetUniformLocation(pr,"gain");
        return true;
    }
public:
    bool fallback()const{return triedCustom&&!customProgram;}
    bool draw(GLuint image,int filter,int custom,int x,int y,int w,int h,int intensity=5){
        if(!filter||filter==8||failed||(!program&&!build()))return false;
        if(filter==12&&!triedCustom){
            triedCustom=true;
            std::ifstream input("Shaders/Lossless/custom.glsl",std::ios::binary|std::ios::ate);
            if(!input)input.open("session.glsl",std::ios::binary|std::ios::ate);
            auto length=input.tellg();
            if(length>0&&length<=65536){
                std::string text(size_t(length),0);input.seekg(0);
                if(input.read(text.data(),length)&&text.find(char(0))==std::string::npos)build(text.c_str());
            }
        }
        if(filter==12&&!customProgram)filter=9;
        GLint vp[4],active,sampler,tex,old,arr;
        glGetIntegerv(GL_VIEWPORT,vp);glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        glGetIntegerv(GL_CURRENT_PROGRAM,&old);glGetIntegerv(GL_VERTEX_ARRAY_BINDING,&arr);
        glActiveTexture(GL_TEXTURE0);glGetIntegerv(GL_SAMPLER_BINDING,&sampler);
        glGetIntegerv(GL_TEXTURE_BINDING_2D,&tex);
        GLenum flags[]={GL_BLEND,GL_DEPTH_TEST,GL_STENCIL_TEST,GL_CULL_FACE};
        GLboolean enable[4];
        for(int i=0;i<4;i++){enable[i]=glIsEnabled(flags[i]);glDisable(flags[i]);}
        glBindSampler(0,0);glBindTexture(GL_TEXTURE_2D,image);
        if(filter==12){glUseProgram(customProgram);glUniform1f(customGain,custom*.01f);}
        else{glUseProgram(program);glUniform1i(mode,filter);glUniform1f(gain,custom*.01f);}
        glUniform1f(filter==12?customLevel:level,intensity>=1&&intensity<=9?intensity*.2f:1.f);
        glViewport(x,y,w,h);glBindVertexArray(vao);glDrawArrays(GL_TRIANGLES,0,3);
        glBindVertexArray(arr);glUseProgram(old);glBindTexture(GL_TEXTURE_2D,tex);
        glBindSampler(0,sampler);glActiveTexture(active);glViewport(vp[0],vp[1],vp[2],vp[3]);
        for(int i=0;i<4;i++)if(enable[i])glEnable(flags[i]);
        return true;
    }
};
}
