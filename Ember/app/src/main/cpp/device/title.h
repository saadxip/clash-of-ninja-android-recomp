#pragma once
#include <cstdint>
#include <cstring>
struct DeviceTitle {
    const char *id,*sha;
    uint32_t save,idle,panic;
};
inline const DeviceTitle* profileFor(const char *id){
    static constexpr DeviceTitle titles[]={
#include "titles.inc"
    };
    for(const auto& t:titles)if(!std::strcmp(id,t.id))return &t;
    return nullptr;
}
extern const char* ember_disc_id;
void compileDisc(const uint8_t*,const DeviceTitle*,uint32_t);
