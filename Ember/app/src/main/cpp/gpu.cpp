#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <dlfcn.h>
#include <string>
#include <vector>
namespace {
std::string identify(const char* name){
    void* lib=dlopen(name,RTLD_NOW|RTLD_LOCAL);
    if(!lib)return {};
    auto query=(PFN_vkGetInstanceProcAddr)dlsym(lib,"vkGetInstanceProcAddr");
    std::string result;
    if(query){
        auto create=(PFN_vkCreateInstance)query(nullptr,"vkCreateInstance");
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        VkInstance instance{};
        if(create&&create(&ci,nullptr,&instance)==VK_SUCCESS){
            auto enumerate=(PFN_vkEnumeratePhysicalDevices)query(instance,"vkEnumeratePhysicalDevices");
            auto properties=(PFN_vkGetPhysicalDeviceProperties)query(instance,"vkGetPhysicalDeviceProperties");
            auto destroy=(PFN_vkDestroyInstance)query(instance,"vkDestroyInstance");
            uint32_t n=0;
            if(enumerate&&properties&&enumerate(instance,&n,nullptr)==VK_SUCCESS&&n>0&&n<128){
                std::vector<VkPhysicalDevice> devices(n);
                if(enumerate(instance,&n,devices.data())==VK_SUCCESS&&n){
                    VkPhysicalDeviceProperties p{};properties(devices[0],&p);
                    result=p.deviceName;
                    result+=" · Vulkan "+std::to_string(VK_VERSION_MAJOR(p.apiVersion))+"."+std::to_string(VK_VERSION_MINOR(p.apiVersion));
                }
            }
            if(destroy)destroy(instance,nullptr);
        }
    }
    dlclose(lib);return result;
}
}
std::string gpu(int choice){
    std::string system=identify("libvulkan.so");
    if(system.empty())return "Vulkan unavailable · GLES";
    return system;
}
