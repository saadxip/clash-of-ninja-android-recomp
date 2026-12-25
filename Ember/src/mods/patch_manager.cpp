#include "patch_manager.h"
#include <fstream>
#include <set>
#include <algorithm>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
namespace ember {
namespace {
using Handles=std::array<void*,4>;
void release(Handles& list){
    for(auto& h:list)if(h){
#ifdef _WIN32
        FreeLibrary((HMODULE)h);
#else
        dlclose(h);
#endif
        h=nullptr;
    }
}
std::string clean(const std::string& value){
    auto begin=value.find_first_not_of(" \t\r");
    if(begin==std::string::npos)return {};
    return value.substr(begin,value.find_last_not_of(" \t\r")-begin+1);
}
const std::array<std::string,4> names={"Phone_Speed_Boost","Reduce_Chr_Shadows","Reduce_Stg_Shadows","Locked_FPS_Unlocker"};
}
bool PatchManager::reload(const std::filesystem::path& ini,const std::filesystem::path& dir,std::string& error){
    Handles next{};
    PatchState state{1,0,0,0,1,1,1,1,1};
    try {
        std::ifstream in(ini);
        if(!in||!dir.is_absolute())throw std::runtime_error("Invalid patch location");
        int index=-1,target=30;bool flags[4]{};
        std::set<std::string> seen;
        for(std::string line;std::getline(in,line);){
            line=clean(line.substr(0,line.find_first_of(";#")));
            if(line.empty())continue;
            if(line.front()=='[' && line.back()==']'){
                auto n=clean(line.substr(1,line.size()-2));
                auto it=std::find(names.begin(),names.end(),n);
                if(it==names.end()||!seen.insert(n).second)throw std::runtime_error("Unknown or duplicate section");
                index=int(it-names.begin());continue;
            }
            auto eq=line.find('=');
            if(index<0||eq==std::string::npos)throw std::runtime_error("Malformed INI");
            auto key=clean(line.substr(0,eq)),v=clean(line.substr(eq+1));
            if(!seen.insert(names[index]+"."+key).second)throw std::runtime_error("Duplicate option");
            if(key=="enabled"&&(v=="true"||v=="false"))flags[index]=v=="true";
            else if(index==3&&key=="target_fps"&&(v=="30"||v=="45"||v=="60"||v=="65"||v=="90"||v=="120"))target=std::stoi(v);
            else throw std::runtime_error("Invalid patch setting");
        }
        if(!in.eof()||seen.size()!=9)throw std::runtime_error("Incomplete patches.ini");
        if(flags[3])state.target_fps=target;
        for(int i=0;i<4;i++)if(flags[i]){
#ifdef _WIN32
            next[i]=LoadLibraryExW((dir/(names[i]+".dll")).c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
            auto fn=next[i]?(PatchApply)GetProcAddress((HMODULE)next[i],"apply_patch_v1"):nullptr;
#else
            next[i]=dlopen((dir/(names[i]+".so")).c_str(),RTLD_NOW|RTLD_LOCAL);
#ifdef __ANDROID__
            if(!next[i])next[i]=dlopen((dir/("lib"+names[i]+".so")).c_str(),RTLD_NOW|RTLD_LOCAL);
#endif
            auto fn=next[i]?(PatchApply)dlsym(next[i],"apply_patch_v1"):nullptr;
#endif
            if(!fn||!fn(&state))throw std::runtime_error("Cannot activate "+names[i]);
        }
        {std::lock_guard guard(lock);handles.swap(next);active=state;}
        release(next);error.clear();return true;
    }catch(const std::exception& e){release(next);error=e.what();return false;}
}
void PatchManager::unload(){
    Handles old{};
    {std::lock_guard guard(lock);handles.swap(old);active={1,0,0,0,1,1,1,1,1};}
    release(old);
}
PatchManager::~PatchManager(){unload();}
PatchState PatchManager::snapshot()const{std::lock_guard guard(lock);return active;}
}
