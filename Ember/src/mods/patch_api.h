#pragma once
// Plain C ABI, same layouts on Android arm64, Windows x64 and Linux x64.
struct PatchState {
    int version, target_fps, worker_nice, stream_ahead;
    float dt_scale, chr_alpha, chr_resolution, stg_alpha, stg_resolution;
};
using PatchApply = int(*)(PatchState*);
#ifdef _WIN32
#define PATCH_API extern "C" __declspec(dllexport)
#else
#define PATCH_API extern "C" __attribute__((visibility("default")))
#endif
