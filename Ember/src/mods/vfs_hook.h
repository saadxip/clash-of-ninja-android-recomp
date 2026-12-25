#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <memory>
namespace ember {
struct DiscFile {std::string path;uint64_t offset,size;};
class VfsHook {
    struct Extent {uint64_t begin,end,source;};
    std::filesystem::path pack;
    std::vector<Extent> replacements;
    std::vector<DiscFile> stages;
    std::vector<uint8_t> music;
    std::atomic<bool> stageSeen{false};
    std::atomic<bool> restart{true};
    uint64_t targetBase=0,targetSize=0;
    size_t cursor=0;
    int selected=0;
    std::string target;
public:
    using Reader=std::function<bool(uint64_t,void*,uint32_t)>;
    static bool allowed(const std::string&);
    // Build a new immutable mount for each game session. Reject conflicting flags.
    VfsHook(const std::filesystem::path& mods,const std::vector<DiscFile>& files,bool discovered=false);
    const std::string& stagePath()const{return target;}
    int mod()const{return selected;}
    // 0 = outside a stage, 1 = ordinary stage, 2 = selected arena, 3 = partial overlap.
    uint8_t origin(uint64_t off,uint32_t n)const;
    bool covers(uint64_t off,uint32_t n)const;
    bool sawStage()const{return stageSeen.load();}
    size_t overrides()const{return replacements.size();}
    bool read(uint64_t offset,void* dst,uint32_t count,const Reader& original);
    bool windBlock(uint8_t* dest); // single audio callback, 32 bytes per block
};
}
