// One isolated process per driver session. The render process never maps the
// driver. Only RGBA texels cross the IPC boundary, without paths or disc access.
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>
#include <cstdint>
#include <cstring>
#include <string>
#include <dlfcn.h>
#include <algorithm>
#ifdef __ANDROID__
#include <jni.h>
#include <android/dlext.h>
#endif
namespace {
constexpr uint32_t detail[]={
#include "detail.inc"
};
constexpr unsigned limit=1024*1024*4;
struct Filter {
    VkInstance inst{};
    VkDevice dev{};
    VkQueue queue{};
    VkCommandBuffer commands{};
    VkPipeline pipeline{};
    VkPipelineLayout layout{};
    VkDescriptorSet set{};
    void *mapped=nullptr;
#define FN(n) PFN_vk##n n=nullptr
    FN(ResetCommandBuffer); FN(BeginCommandBuffer); FN(CmdBindPipeline); FN(CmdBindDescriptorSets);
    FN(CmdPipelineBarrier); FN(CmdPushConstants); FN(CmdDispatch); FN(EndCommandBuffer); FN(QueueSubmit); FN(QueueWaitIdle);
#undef FN
    bool open(PFN_vkGetInstanceProcAddr get,int family){
        if(!get)return false;
#define GET(n) auto n=(PFN_vk##n)get(inst,"vk" #n);if(!n)return false
#define CHECK(x) if((x)!=VK_SUCCESS)return false
        GET(CreateInstance);
        VkInstanceCreateInfo ci{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
        VkApplicationInfo ai{VK_STRUCTURE_TYPE_APPLICATION_INFO};ai.apiVersion=VK_API_VERSION_1_0;
        ai.pApplicationName="Ember texture pass";ci.pApplicationInfo=&ai;
        CHECK(CreateInstance(&ci,nullptr,&inst));
        GET(EnumeratePhysicalDevices);GET(GetPhysicalDeviceProperties);
        GET(GetPhysicalDeviceQueueFamilyProperties);GET(GetPhysicalDeviceMemoryProperties);GET(CreateDevice);
        uint32_t count=0;CHECK(EnumeratePhysicalDevices(inst,&count,nullptr));
        if(!count||count>16)return false;
        VkPhysicalDevice devices[16];CHECK(EnumeratePhysicalDevices(inst,&count,devices));
        VkPhysicalDevice gpu=devices[0];
        VkPhysicalDeviceProperties p{};GetPhysicalDeviceProperties(gpu,&p);
        p.deviceName[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE-1]=0;
        std::string name=p.deviceName;
        if(family==2&&p.vendorID!=0x5143&&name.find("Adreno")==std::string::npos&&name.find("Turnip")==std::string::npos)return false;
        if(family==3&&p.vendorID!=0x1002&&name.find("Xclipse")==std::string::npos&&name.find("RADV")==std::string::npos)return false;
        if(family==4&&p.vendorID!=0x13b5&&name.find("Mali")==std::string::npos)return false;
        if(p.limits.maxStorageBufferRange<2*limit)return false;
        uint32_t n=0;GetPhysicalDeviceQueueFamilyProperties(gpu,&n,nullptr);
        if(!n||n>64)return false;
        VkQueueFamilyProperties queues[64];GetPhysicalDeviceQueueFamilyProperties(gpu,&n,queues);
        uint32_t q=0;while(q<n&&(!(queues[q].queueFlags&VK_QUEUE_COMPUTE_BIT)||!queues[q].queueCount))++q;
        if(q==n)return false;
        float priority=0.5f;
        VkDeviceQueueCreateInfo queueInfo{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
        queueInfo.queueFamilyIndex=q;queueInfo.queueCount=1;queueInfo.pQueuePriorities=&priority;
        VkDeviceCreateInfo dc{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO};dc.queueCreateInfoCount=1;dc.pQueueCreateInfos=&queueInfo;
        CHECK(CreateDevice(gpu,&dc,nullptr,&dev));
        GET(GetDeviceProcAddr);
#define D(n) auto n=(PFN_vk##n)GetDeviceProcAddr(dev,"vk" #n);if(!n)return false
#define SAVE(n) n=(PFN_vk##n)GetDeviceProcAddr(dev,"vk" #n);if(!n)return false
        D(GetDeviceQueue); D(CreateBuffer);D(GetBufferMemoryRequirements);D(AllocateMemory);D(BindBufferMemory);
        D(MapMemory);D(CreateDescriptorSetLayout);D(CreatePipelineLayout);D(CreateShaderModule);D(CreateComputePipelines);
        D(CreateDescriptorPool);D(AllocateDescriptorSets);D(UpdateDescriptorSets);D(CreateCommandPool);D(AllocateCommandBuffers);
        SAVE(ResetCommandBuffer);SAVE(BeginCommandBuffer);SAVE(CmdBindPipeline);SAVE(CmdBindDescriptorSets);
        SAVE(CmdPipelineBarrier);SAVE(CmdPushConstants);SAVE(CmdDispatch);SAVE(EndCommandBuffer);SAVE(QueueSubmit);SAVE(QueueWaitIdle);
        GetDeviceQueue(dev,q,0,&queue);
        VkBuffer buffer{};
        VkBufferCreateInfo bc{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bc.size=limit*2;bc.usage=VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        CHECK(CreateBuffer(dev,&bc,nullptr,&buffer));
        VkMemoryRequirements req{};GetBufferMemoryRequirements(dev,buffer,&req);
        VkPhysicalDeviceMemoryProperties mem{};GetPhysicalDeviceMemoryProperties(gpu,&mem);
        const unsigned flags=VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        uint32_t m=0;for(;m<mem.memoryTypeCount;m++)if((req.memoryTypeBits&(1u<<m))&&(mem.memoryTypes[m].propertyFlags&flags)==flags)break;
        if(m==mem.memoryTypeCount)return false;
        VkDeviceMemory memory{};
        VkMemoryAllocateInfo a{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};a.allocationSize=req.size;a.memoryTypeIndex=m;
        CHECK(AllocateMemory(dev,&a,nullptr,&memory));
        CHECK(BindBufferMemory(dev,buffer,memory,0));
        CHECK(MapMemory(dev,memory,0,limit*2,0,&mapped));
        VkDescriptorSetLayoutBinding slot{0,VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1,VK_SHADER_STAGE_COMPUTE_BIT,nullptr};
        VkDescriptorSetLayoutCreateInfo sl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};sl.bindingCount=1;sl.pBindings=&slot;
        VkDescriptorSetLayout desc{};
        CHECK(CreateDescriptorSetLayout(dev,&sl,nullptr,&desc));
        VkPushConstantRange push{VK_SHADER_STAGE_COMPUTE_BIT,0,12};
        VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
        pl.setLayoutCount=1;pl.pSetLayouts=&desc;pl.pushConstantRangeCount=1;pl.pPushConstantRanges=&push;
        CHECK(CreatePipelineLayout(dev,&pl,nullptr,&layout));
        VkShaderModuleCreateInfo sm{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};sm.pCode=detail;sm.codeSize=sizeof(detail);
        VkShaderModule shader{};CHECK(CreateShaderModule(dev,&sm,nullptr,&shader));
        VkComputePipelineCreateInfo pc{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
        pc.layout=layout;pc.stage.sType=VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        pc.stage.stage=VK_SHADER_STAGE_COMPUTE_BIT;pc.stage.module=shader;pc.stage.pName="main";
        CHECK(CreateComputePipelines(dev,VK_NULL_HANDLE,1,&pc,nullptr,&pipeline));
        VkDescriptorPoolSize poolSize{VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,1};
        VkDescriptorPoolCreateInfo poolInfo{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
        poolInfo.maxSets=1;poolInfo.poolSizeCount=1;poolInfo.pPoolSizes=&poolSize;
        VkDescriptorPool pool{};CHECK(CreateDescriptorPool(dev,&poolInfo,nullptr,&pool));
        VkDescriptorSetAllocateInfo ds{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        ds.descriptorPool=pool;ds.descriptorSetCount=1;ds.pSetLayouts=&desc;
        CHECK(AllocateDescriptorSets(dev,&ds,&set));
        VkDescriptorBufferInfo range{buffer,0,limit*2};
        VkWriteDescriptorSet wr{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        wr.dstSet=set;wr.descriptorCount=1;wr.descriptorType=VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;wr.pBufferInfo=&range;
        UpdateDescriptorSets(dev,1,&wr,0,nullptr);
        VkCommandPoolCreateInfo cp{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};cp.queueFamilyIndex=q;cp.flags=VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        VkCommandPool commandPool{};CHECK(CreateCommandPool(dev,&cp,nullptr,&commandPool));
        VkCommandBufferAllocateInfo ca{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};ca.commandPool=commandPool;ca.commandBufferCount=1;
        CHECK(AllocateCommandBuffers(dev,&ca,&commands));
        return true;
    }
    bool run(void* data,int w,int h,int quality){
        if(!data||!mapped||!commands||w<1||h<1||w>1024||h>1024||quality<0||quality>4)return false;
        size_t size=w*h*4;
        memcpy(mapped,data,size);
        CHECK(ResetCommandBuffer(commands,0));
        VkCommandBufferBeginInfo b{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};b.flags=VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        CHECK(BeginCommandBuffer(commands,&b));
        CmdBindPipeline(commands,VK_PIPELINE_BIND_POINT_COMPUTE,pipeline);
        CmdBindDescriptorSets(commands,VK_PIPELINE_BIND_POINT_COMPUTE,layout,0,1,&set,0,nullptr);
        int params[]={w,h,quality};CmdPushConstants(commands,layout,VK_SHADER_STAGE_COMPUTE_BIT,0,sizeof(params),params);
        CmdDispatch(commands,(w+7)/8,(h+7)/8,1);
        VkMemoryBarrier visible{VK_STRUCTURE_TYPE_MEMORY_BARRIER};visible.srcAccessMask=VK_ACCESS_SHADER_WRITE_BIT;visible.dstAccessMask=VK_ACCESS_HOST_READ_BIT;
        CmdPipelineBarrier(commands,VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,VK_PIPELINE_STAGE_HOST_BIT,0,1,&visible,0,nullptr,0,nullptr);
        CHECK(EndCommandBuffer(commands));
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};submit.commandBufferCount=1;submit.pCommandBuffers=&commands;
        CHECK(QueueSubmit(queue,1,&submit,VK_NULL_HANDLE));CHECK(QueueWaitIdle(queue));
        memcpy(data,(uint8_t*)mapped+size,size);
        return true;
    }
};
#undef D
#undef SAVE
#undef GET
#undef CHECK
Filter filter;
PFN_vkGetInstanceProcAddr entry(void* handle){
    if(!handle)return nullptr;
    auto get=(PFN_vkGetInstanceProcAddr)dlsym(handle,"vkGetInstanceProcAddr");
    if(!get)get=(PFN_vkGetInstanceProcAddr)dlsym(handle,"vk_icdGetInstanceProcAddr");
#ifdef __ANDROID__
    // Android Vulkan HAL v0.1, arm64 layout from hardware/{hardware,vulkan}.h.
    struct Device{
        uint32_t tag,ver;void* module;uint64_t reserved[12];int (*close)(Device*);
        PFN_vkEnumerateInstanceExtensionProperties enumerate;PFN_vkCreateInstance create;
        PFN_vkGetInstanceProcAddr query;
    };
    struct Module;
    struct Methods{int (*open)(const Module*,const char*,Device**);};
    struct Module{uint32_t tag;uint16_t api,hal;const char* id;const char* name;const char* author;Methods* methods;};
    if(!get){
        auto mod=(Module*)dlsym(handle,"HMI");Device* device=nullptr;
        if(mod&&mod->id&&!strcmp(mod->id,"vulkan")&&mod->methods&&mod->methods->open&&
             mod->methods->open(mod,"vk0",&device)==0&&device)get=device->query;
    }
#endif
    return get;
}
}
// The system library is trusted and runs on the render thread. Only user
// libraries use an isolated UID. There is one Vulkan instance per process.
static bool selfCheck(void* h,int family){
    if(!filter.open(entry(h),family))return false;
    uint32_t fixture[64]{};fixture[27]=0x7f808080;
    return filter.run(fixture,8,8,4)&&fixture[27]==0x7fa0a0a0;
}
bool openSystemFilter(){
    static bool ready=selfCheck(dlopen("libvulkan.so",RTLD_NOW|RTLD_LOCAL),0);
    return ready;
}
bool applySystemFilter(uint32_t* data,int w,int h,int quality){
    return filter.run(data,w,h,quality);
}
#ifdef __ANDROID__
extern "C" JNIEXPORT jboolean JNICALL Java_dev_ember_port_Native_driverInit(JNIEnv*,jobject,jint fd,jint family){
    android_dlextinfo info{};info.flags=ANDROID_DLEXT_USE_LIBRARY_FD;info.library_fd=fd;
    if(fd<0||family<2||family>4)return false;
    return selfCheck(android_dlopen_ext("libember_user_gpu.so",RTLD_NOW|RTLD_LOCAL,&info),family);
}
extern "C" JNIEXPORT jboolean JNICALL Java_dev_ember_port_Native_driverApply(JNIEnv* e,jobject,jobject buf,jint w,jint h,jint q){
    return e->GetDirectBufferCapacity(buf)>=limit&&filter.run(e->GetDirectBufferAddress(buf),w,h,q);
}
#endif
