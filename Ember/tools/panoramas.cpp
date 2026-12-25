// Offline vector art generator. On Linux, from the project root:
// c++ -O2 -std=c++17 tools/panoramas.cpp -l:libcairo.so.2 -o build/panoramas
// build/panoramas app/src/main/assets/scenes
// Cairo 1.x C ABI. This tool is not linked into Android.
#include <cmath>
#include <cstdio>
#include <algorithm>
#include <string>
#include <random>
#include <cstdint>
#include <vector>
#include <utility>
using namespace std;
extern "C" {
using V = void*;
V cairo_image_surface_create(int,int,int);
V cairo_create(V);
void cairo_destroy(V);
void cairo_surface_destroy(V);
void cairo_surface_flush(V);
unsigned char* cairo_image_surface_get_data(V);
int cairo_image_surface_get_stride(V);
void cairo_move_to(V,double,double);
void cairo_line_to(V,double,double);
void cairo_close_path(V);
void cairo_scale(V,double,double);
void cairo_set_source_rgba(V,double,double,double,double);
void cairo_set_line_width(V,double);
void cairo_fill(V);
void cairo_stroke(V);
void cairo_arc(V,double,double,double,double,double);
void cairo_rectangle(V,double,double,double,double);
V cairo_pattern_create_linear(double,double,double,double);
V cairo_pattern_create_radial(double,double,double,double,double,double);
void cairo_pattern_add_color_stop_rgba(V,double,double,double,double,double);
void cairo_pattern_destroy(V);
void cairo_set_source(V,V);
}
constexpr int W=2572,H=720;
constexpr double tau=6.283185307;
V ctx;
int id;
bool night,gold;
mt19937 randomBits;
double randf(double a=0,double b=1){return a+(b-a)*(randomBits()/4294967296.);}
int mix(int a,int b,double f){
    int c=0;f=clamp(f,0.,1.);
    for(int i:{0,8,16})c|=int(((a>>i)&255)*(1-f)+((b>>i)&255)*f+.5)<<i;
    return c;
}
int tone(int d,int n,int g){return night?n:gold?g:d;}
double rgb(int c,int s){return ((c>>s)&255)/255.;}
void color(int c,double alpha=1){cairo_set_source_rgba(ctx,rgb(c,16),rgb(c,8),rgb(c,0),alpha);}
void stop(V p,double pos,int c,double a=1){cairo_pattern_add_color_stop_rgba(p,pos,rgb(c,16),rgb(c,8),rgb(c,0),a);}
void gradient(double y,double h,int top,int bottom,double a=1,double b=1){
    V p=cairo_pattern_create_linear(0,y,0,y+h);
    stop(p,0,top,a);stop(p,1,bottom,b);
    cairo_set_source(ctx,p);cairo_rectangle(ctx,0,y,W,h);cairo_fill(ctx);cairo_pattern_destroy(p);
}
void glow(double x,double y,double r,int c,double a){
    V p=cairo_pattern_create_radial(x,y,0,x,y,r);
    stop(p,0,c,a);stop(p,.45,c,a*.31);stop(p,1,c,0);
    cairo_set_source(ctx,p);cairo_rectangle(ctx,x-r,y-r,r*2,r*2);cairo_fill(ctx);cairo_pattern_destroy(p);
}
void dot(double x,double y,double r,int c,double a=1){
    color(c,a);cairo_arc(ctx,x,y,r,0,tau);cairo_fill(ctx);
}
void box(double x,double y,double w,double h,int c,double a=1){
    color(c,a);cairo_rectangle(ctx,x,y,w,h);cairo_fill(ctx);
}
void line(double x,double y,double u,double v,double w,int c,double a=1){
    color(c,a);cairo_set_line_width(ctx,w);cairo_move_to(ctx,x,y);cairo_line_to(ctx,u,v);cairo_stroke(ctx);
}
using P=pair<double,double>;
void shape(initializer_list<P> pts,int c,double a=1){
    color(c,a);for(auto [x,y]:pts)cairo_line_to(ctx,x,y);cairo_close_path(ctx);cairo_fill(ctx);
}
void cloud(double x,double y,double w,int c,int shade){
    for(int i=0;i<44;i++){
        double u=randf(-.5,.5),s=w*(.085-.15*abs(u))*randf(.35,1.3);
        double px=x+w*u,py=y-s*.45;
        dot(px,py,s,c,.56);dot(px+s*.22,py+s*.18,.86*s,shade,.72);
    }
    for(int i=0;i<18;i++){
        double b=randf(-3,8);
        line(x+w*randf(-.64,-.14),y+b,x+w*randf(.18,.55),y+b,randf(.4,3),c,.35);
    }
}
// Sky and far horizon only. Near ground belongs to the floor material.
void paint(){
    if(!gold){
        gradient(0,H,night?0x03091d:0x78bae8,night?0x2b385b:0xf4f7fa);
        glow(W*.55,H,900,night?0x617ea8:0xffffff,.35);
        if(night)for(int n=0;n<175;n++)dot(randf(0,W),randf(0,500),randf(.3,1.15),0xc8deff,randf(.23,.68));
        return;
    }
    gradient(0,H,0xd78049,0xffef9f);
    for(int i=0;i<19;i++){
        double x=randf(0,W),y=randf(100,448);
        cloud(x,y,randf(90,380),0xffdb8f,0xf1ab64);
    }
    gradient(170,410,0xffd06e,0xffe79b,0,.67);
    double a=1580,b=478;
    glow(a,b,536,0xfff39f,.98);glow(a,b,208,0xfffdc0,1);
    dot(a,b,35,0xffffda);
    for(int i=0;i<5;i++){
        auto y=[&](double x){
            return 561+i*36+sin(x*.0052+i*3)*22+sin(.014*x+i)*8+cos(.022*x+i*4)*4;
        };
        int t[]={0xb39355,0xaaa553,0x899539,0x7f8d37,0x7f973b};
        int c=t[i];
        for(int x=0;x<W;x+=10){
            double h=y(x);
            shape({{double(x),h},{x+10.,y(x+10)},{x+10.,720},{double(x),720}},c);
            if(i>0&&i<4&&cos(.052*x+i*3)>.27){
                for(int j=0;j<3;j++){
                    double r=randf(1.3,2.6)*(i+1);
                    dot(x+j*4,h+1,r,mix(c,0x2f4f1e,randf(.35,.56)));
                }
            }
        }
        gradient(523+i*36,200,0xffdc77,c,.08,.16);
    }
    glow(a,b,386,0xffe79b,.72);
    gradient(665,55,0x83913b,0x83913b,0,1);
}
int main(int argc,char** argv){
    if(argc!=2&&argc!=4)return 1;
    int width=argc==4?atoi(argv[2]):2980,height=argc==4?atoi(argv[3]):840;
    if(width<256||width>4096||width%2||height<128||height>1440)return 2;
    for(id=1;id<=3;id++){
        night=id==2;gold=id==3;randomBits.seed(31357*id);
        V image=cairo_image_surface_create(0,width,height);
        ctx=cairo_create(image);cairo_scale(ctx,double(width)/W,double(height)/H);paint();cairo_surface_flush(image);
        auto data=cairo_image_surface_get_data(image);
        string name=string(argv[1])+"/stage"+to_string(id)+".rgb565";
        FILE *file=fopen(name.c_str(),"wb");if(!file||!data)return 2;
        for(int v:{width,height})for(int n:{24,16,8,0})fputc((v>>n)&255,file);
        for(int y=0;y<height;y++){
            auto row=(uint32_t*)(data+y*cairo_image_surface_get_stride(image));
            for(int x=0;x<width;x++){
                int c=row[x];
                // Dither to reduce sky banding on RGB565 targets.
                double d=randf(-.48,.48);
                auto pack=[&](int s,int m){return clamp(int(rgb(c,s)*m+.5+d),0,m);};
                int p=(pack(16,31)<<11)|(pack(8,63)<<5)|pack(0,31);
                fputc(p&255,file);fputc(p>>8,file);
            }
        }
        if(fclose(file))return 3;
        cairo_destroy(ctx);cairo_surface_destroy(image);
    }
}
