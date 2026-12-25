#include "api.h"
#include "device/title.h"
#include <android/asset_manager_jni.h>
#include "disc.h"
#include <android/native_window_jni.h>
#include <atomic>
#include <jni.h>
#include <unistd.h>
#include <dlfcn.h>
#include <memory>
#include <cstring>

#include "filter_cpu.h"
#include "stage_models.h"
bool openSystemFilter();
bool applySystemFilter(uint32_t*,int,int,int);
using namespace ember;
std::string gpu(int);
namespace {
std::atomic<uint64_t> pads[4]{};
std::atomic<int> tuningFlags{100|(5<<9)};
std::atomic<int> frames{},sceneFlags{},displayFlags{60<<8};
std::atomic<uint64_t> guestUs{};
StageModels models;
CurrentStageIndex ordinaryStage;
std::atomic<int> supported{-1};
std::atomic<bool> visible{},shaderFallback{};
std::atomic<int> counts[EventCount]{};
std::atomic<int> filterMode{-1},filterFailure{},inArena{};
thread_local int quality=0;
void systemOrCpu(){
    if(openSystemFilter())filterMode=1;
    else{filterMode=3;filterFailure=1;}
}
thread_local JNIEnv* renderEnv=nullptr;
thread_local jobject driverLink=nullptr;
thread_local jmethodID driverPass=nullptr;
bool importedPixels(uint32_t* pixels,int w,int h){
    if(!driverLink||!driverPass||!renderEnv)return false;
    auto* e=renderEnv;
    auto bytes=e->NewDirectByteBuffer(pixels,static_cast<jlong>(w)*h*4);
    bool ok=bytes&&e->CallBooleanMethod(driverLink,driverPass,bytes,w,h);
    if(e->ExceptionCheck()){e->ExceptionClear();ok=false;}
    if(bytes)e->DeleteLocalRef(bytes);
    if(!ok)driverLink=nullptr;
    return ok;
}
bool filterPixels(uint32_t* pixels,int w,int h){
    if(filterMode==2){
        if(importedPixels(pixels,w,h))return true;
        systemOrCpu();
    }
    if(filterMode==1){
        if(applySystemFilter(pixels,w,h,quality))return true;
        filterMode=3;filterFailure=2;
    }
    return filterMode==3&&detailCpu(pixels,w,h,quality);
}
std::unique_ptr<Disc> active;
Bytes checkedDol,checkedHeader;
std::unique_ptr<VfsHook> mountPoint;
PatchManager manager;
struct StreamBuffer {
    std::mutex mutex;
    Bytes cache;
    L start=0;
    bool read(L pos,void* out,U size) {
        if(cache.empty()||size>cache.size()/2){active->read(pos,out,size);return true;}
        std::lock_guard guard(mutex);
        if(!valid||pos<start||pos-start>cache.size()-size){
            valid=false;
            try { active->read(pos,cache.data(),cache.size()); }
            catch(...){ active->read(pos,out,size);return true; }
            start=pos;valid=true;
        }
        memcpy(out,cache.data()+(pos-start),size);return true;
    }
    bool valid=false;
} stream;
std::string utf(JNIEnv* env,jstring s){
    auto c=env->GetStringUTFChars(s,nullptr);std::string result(c);
    env->ReleaseStringUTFChars(s,c);return result;
}
jstring reply(JNIEnv* env,const std::string& text){return env->NewStringUTF(text.c_str());}
std::string hash(JNIEnv* e,const Bytes& data){
    auto c=e->FindClass("java/security/MessageDigest");
    auto method=e->GetStaticMethodID(c,"getInstance","(Ljava/lang/String;)Ljava/security/MessageDigest;");
    auto md=e->CallStaticObjectMethod(c,method,e->NewStringUTF("SHA-1"));
    auto array=e->NewByteArray(data.size());need(array!=nullptr);
    e->SetByteArrayRegion(array,0,data.size(),(jbyte*)data.data());
    auto digest=(jbyteArray)e->CallObjectMethod(md,e->GetMethodID(c,"digest","([B)[B"),array);
    need(digest!=nullptr);
    B bytes[20]; e->GetByteArrayRegion(digest,0,20,(jbyte*)bytes);
    char result[41];for(int i=0;i<20;i++)snprintf(result+2*i,3,"%02x",bytes[i]);
    return result;
}
bool fetch(uint64_t at,void* data,uint32_t n){
    // Boot uses the exact header and DOL that were checked, even for a live SAF provider.
    if(at<=checkedHeader.size()&&n<=checkedHeader.size()-at){memcpy(data,checkedHeader.data()+at,n);return true;}
    if(at>=active->dol.off&&at-active->dol.off<=checkedDol.size()&&n<=checkedDol.size()-(at-active->dol.off)){
        memcpy(data,checkedDol.data()+(at-active->dol.off),n);return true;
    }
    try{
        bool ok=mountPoint->read(at,data,n,[](L pos,void* out,U count){return stream.read(pos,out,count);});
        inArena=mountPoint->sawStage()?1:0;
        return ok;
    }catch(...){return false;}
}
}
#define JNI(F) extern "C" JNIEXPORT jstring JNICALL Java_dev_ember_port_Native_##F
JNI(gpuInfo)(JNIEnv* e,jobject,jint type){return reply(e,gpu(type));}
JNI(inspect)(JNIEnv* e,jobject,jint fd){
    try{
        Disc d(fd);
        std::string stageList;
        for(auto& file:d.stages){
            if(stageList.size()>1024*1024)throw std::runtime_error("Too many stage files");
            stageList+=file.path+"\n";
        }
        return reply(e,d.id+"|"+(d.rvz()?"RVZ":"ISO")+"|"+std::to_string(d.ending.size)+"|"+hash(e,d.get(d.dol.off,d.dol.size))+"|"+stageList);
    }catch(std::exception& x){return reply(e,std::string("!")+x.what());}
}
extern "C" JNIEXPORT jboolean JNICALL Java_dev_ember_port_Native_encodePcm(JNIEnv* e,jobject,jstring pcm,jstring trk,jint channels,jint rate){
    try{convertPcm(utf(e,pcm).c_str(),utf(e,trk).c_str(),channels,rate);return true;}
    catch(const std::exception&){return false;}
}
JNI(track)(JNIEnv* e,jobject,jint fd,jstring id,jstring path){
    std::string dest=utf(e,path),temp=dest+".part";
    try{
        Disc d(fd);need(d.id==utf(e,id),"Wrong disc");
        convert(d,temp.c_str());
        need(rename(temp.c_str(),dest.c_str())==0,"Saving failed");
        return reply(e,"");
    }catch(std::exception& x){unlink(temp.c_str());return reply(e,x.what());}
}
extern "C" JNIEXPORT void JNICALL Java_dev_ember_port_Native_setPad(JNIEnv*,jobject,jint player,jlong value){
    if(player>=0&&player<4)pads[player].store(value);
}
extern "C" JNIEXPORT jint JNICALL Java_dev_ember_port_Native_frames(JNIEnv*,jobject){return frames.load();}
extern "C" JNIEXPORT void JNICALL Java_dev_ember_port_Native_tuning(JNIEnv*,jobject,jint speed,jboolean pitch,jint mask,jint level){
    if((speed!=0&&(speed<25||speed>200))||level<1||level>9||mask<0||mask>4095)return;
    tuningFlags.store(speed|(pitch?256:0)|(level<<9)|(mask<<13));
}
extern "C" JNIEXPORT void JNICALL Java_dev_ember_port_Native_scene(JNIEnv*,jobject,jint step,jboolean lite,jboolean hide,jboolean textures){
    if(step>=0&&step<=2)sceneFlags.store(step|(lite?4:0)|(hide?8:0)|(textures?0:16));
}
extern "C" JNIEXPORT jintArray JNICALL Java_dev_ember_port_Native_stageStats(JNIEnv* e,jobject){
    jint values[]={supported.load(),inArena.load(),visible.load()?1:0,
        counts[FloorSeen].load(),counts[BackgroundSeen].load(),counts[FootShadowRemoved].load(),filterMode.load(),shaderFallback.load()?1:0};
    auto a=e->NewIntArray(8);
    if(a)e->SetIntArrayRegion(a,0,8,values);
    return a;
}
extern "C" JNIEXPORT jlong JNICALL Java_dev_ember_port_Native_guestUs(JNIEnv*,jobject){return guestUs.load();}
extern "C" JNIEXPORT void JNICALL Java_dev_ember_port_Native_display(JNIEnv*,jobject,jint ratio,jboolean wide,jint scale,jint cap,jint custom,jboolean noFog){
    if(ratio<0||ratio>3||scale<0||scale>14||cap<1||cap>120||custom<0||custom>100)return;
    displayFlags=ratio|(wide?4:0)|(scale<<3)|(noFog?DisableFogFlag:0)|(cap<<8)|(custom<<16);
}
JNI(run)(JNIEnv* e,jobject,jint fd,jstring id,jstring path,jstring libraries,jobject surface,jintArray config,jobject assets,jobject driver,jboolean discovered){
    try{
        active=std::make_unique<Disc>(fd);
        need(active->id==utf(e,id),"Disc changed");
        const auto* profile=profileFor(active->id.c_str());
        need(profile,"No supported disc revision");
        checkedHeader=active->get(0,0x440);
        checkedDol=active->get(active->dol.off,active->dol.size);
        auto fingerprint=hash(e,checkedDol);
        need(fingerprint==profile->sha && be(checkedHeader.data()+0x420)==active->dol.off,"DOL revision mismatch");
        need(be(checkedHeader.data()+0x428)<=be(checkedHeader.data()+0x42c)&&be(checkedHeader.data()+0x42c)<=8388608,"Invalid FST");
        auto name="libgame_"+active->id+".so";
        auto library=dlopen(name.c_str(),RTLD_NOW|RTLD_LOCAL);
        bool local=library!=nullptr;
        if(!local)library=dlopen("libgame_device.so",RTLD_NOW|RTLD_LOCAL);
        need(library,"Missing static recompile");
        auto start=(Entry)dlsym(library,"ember_game");need(start,"Bad module");
        need((local?fingerprint:std::string("device"))==start(nullptr),"DOL revision mismatch");
        need(chdir(utf(e,path).c_str())==0,"Storage unavailable");
        static Host h{};need(e->GetArrayLength(config)==56);
        h.shaderFallback=[](bool failed){shaderFallback.store(failed);};
        h.display=[](){return displayFlags.load();};
        h.shown=[](uint64_t us){guestUs.store(us);frames.fetch_add(1,std::memory_order_relaxed);};
        h.event=[](StageEvent t){counts[t].fetch_add(1,std::memory_order_relaxed);};
        h.visible=[](bool flag){visible=flag;};
        h.identify=[](const B* ram,U size,U addr,U fmt,U w,U height){
            if(mountPoint->sawStage())return models.identify(ram,size,addr,fmt,w,height);
            if(!(tuningFlags.load()>>13))return B(0);
            // 4 is provenance only. It must never select a visual pack or audio.
            const bool match=ordinaryStage.matches([](L off,L count){return active->get(off,count);},
                                                  ram,size,addr,fmt,w,height);
            return B(match?4:0);
        };
        if(driver){
            renderEnv=e;driverLink=driver;
            driverPass=e->GetMethodID(e->GetObjectClass(driver),"filter","(Ljava/nio/ByteBuffer;II)Z");
            need(driverPass,"Driver binding");h.filter=filterPixels;
        }
        int c[56];e->GetIntArrayRegion(config,0,56,c);
        memcpy(h.g,c,sizeof(h.g));need(h.g[0]>=0&&h.g[0]<=6);
        std::string error;
        if(!manager.reload("mods/patches.ini",utf(e,libraries),error))throw std::runtime_error(error);
        h.patches=manager.snapshot();
        h.quality=c[50];need(h.quality>=-1&&h.quality<=4);
        quality=h.quality;
        filterMode=0;
        if(c[52]>0&&quality>=0){
            if(driver)filterMode=2;
            else systemOrCpu();
            h.filter=filterPixels;
        }else h.filter=nullptr;
        if(c[47]==2)h.patches.chr_alpha=0;
        if(c[48]==2)h.patches.stg_alpha=0;
        active->prefetch(h.patches.stream_ahead);
        stream.cache.resize(h.patches.stream_ahead);
        if(discovered){
            try{
                auto candidate=std::make_unique<VfsHook>("mods",active->stages,true);
                if(candidate->overrides())mountPoint=std::move(candidate);
            }catch(const std::exception&){ /* Keep the validated local/default pack. */ }
        }
        if(!mountPoint)mountPoint=std::make_unique<VfsHook>("mods",active->stages);
        h.mod=mountPoint->mod();h.replacement=mountPoint->overrides()!=0;
        supported=mountPoint->overrides()?4:loadStageModels(*active,*mountPoint,models);
        h.wind=[](B* out){return mountPoint->windBlock(out);};
        h.origin=[](L off,U n){
            B kind=mountPoint->origin(off,n);
            if(kind==1)ordinaryStage.observe(active->stages,off,n);
            return kind;
        };
        h.arena=[](){return mountPoint->sawStage();};
        h.tuning=[](){return tuningFlags.load();};
        h.settings=[](){return sceneFlags.load()|((tuningFlags.load()>>13)<<5);};
        h.discId=profile->id;h.dol=checkedDol.data();
        std::unique_ptr<AAsset,decltype(&AAsset_close)> sky(nullptr,AAsset_close);
        if(h.mod){
            auto path="scenes/stage"+std::to_string(h.mod)+".rgb565";
            auto* am=AAssetManager_fromJava(e,assets);
            if(am)sky.reset(AAssetManager_open(am,path.c_str(),AASSET_MODE_BUFFER));
            if(sky){
                auto bytes=AAsset_getLength64(sky.get());
                if(bytes>8){
                    auto p=(const B*)AAsset_getBuffer(sky.get());
                    if(p&&be(p)>0&&be(p+4)>0&&be(p)<=6144&&be(p+4)<=2048&&bytes==8+2*be(p)*be(p+4)){
                        h.sky=p+8;h.skyWidth=be(p);h.skyHeight=be(p+4);
                    }
                }
            }
        }
        h.input=[](int i){return pads[i].load();};h.read=fetch;
        h.window=ANativeWindow_fromSurface(e,surface);need(h.window,"No surface");
        const char* reason=start(&h);
        ANativeWindow_release(h.window);
        return reply(e,reason?reason:"Session ended");
    }catch(std::exception& x){return reply(e,x.what());}
}
// Use the very same parser and plugin loader in the launcher, before a game
// module is available. An import is checked in a separate staging directory.
JNI(verifyMods)(JNIEnv* e,jobject,jint fd,jstring id,jstring path,jstring libraries){
    try{
        auto dir=std::filesystem::path(utf(e,path));
        std::vector<DiscFile> stages;
        if(fd>=0){
            Disc d(fd);need(d.id==utf(e,id),"Disc changed");stages=d.stages;
        }
        PatchManager probe;std::string why;
        if(!probe.reload(dir/"patches.ini",utf(e,libraries),why))throw std::runtime_error(why);
        auto p=probe.snapshot();
        VfsHook mount(dir,stages);
        int roles=0;
        if(fd>=0&&mount.mod()){
            Disc source(fd);StageModels check;
            roles=loadStageModels(source,mount,check);
        }
        auto out=std::to_string(mount.mod())+"|"+std::to_string(stages.size())+"|"+
            std::to_string(mount.overrides())+"|"+std::to_string(p.target_fps)+"|"+
            std::to_string(p.dt_scale)+"|"+std::to_string(int(p.worker_nice>0)+int(p.chr_alpha<1)+
            int(p.stg_alpha<1)+int(p.target_fps>0));
        return reply(e,out+"|"+std::to_string(roles));
    }catch(std::exception& x){return reply(e,std::string("!")+x.what());}
}
