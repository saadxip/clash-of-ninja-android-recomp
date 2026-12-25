#pragma once
#include <android/native_window.h>
#include <cstdint>
#include "patch_manager.h"
// Bits 3–6 hold the filter; 8–15 hold the presentation cap.
inline constexpr int DisableFogFlag=1<<7;
enum StageEvent { FloorSeen, BackgroundSeen, FootShadowRemoved, EventCount };
struct Host {
    ANativeWindow* window;
    bool (*read)(uint64_t,void*,uint32_t);
    uint64_t (*input)(int);
    int g[45];
    int mod,quality;
    bool replacement;
    void (*shown)(uint64_t);
    int (*display)();
    int (*tuning)(); // 0..7 speed, 8 follow pitch, 9..12 strength, 13..24 stage cuts
    void (*shaderFallback)(bool);
    bool (*filter)(uint32_t*,int,int);

    bool (*wind)(uint8_t*);
    uint8_t (*origin)(uint64_t,uint32_t);
    bool (*arena)();
    int (*settings)();
    int scene;
    uint8_t (*identify)(const uint8_t*,uint32_t,uint32_t,uint32_t,uint32_t,uint32_t);
    void (*event)(StageEvent);
    void (*visible)(bool);
    PatchState patches;
    const char *discId;
    const uint8_t *dol;
    const uint8_t *sky;
    uint32_t skyWidth,skyHeight;
};
using Entry = const char* (*)(Host*);
