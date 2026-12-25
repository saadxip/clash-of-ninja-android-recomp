#include "patch_api.h"
#if defined(_WIN32) && defined(__clang__)
extern "C" { int _fltused=0; }
#endif
PATCH_API int apply_patch_v1(PatchState* p){
    if(!p||p->version!=1)return 0;
#if PATCH_KIND==1
    // Leave the foreground CPU runner alone. Background jobs yield to it.
    p->worker_nice=7;p->stream_ahead=256*1024;
#elif PATCH_KIND==2
    p->chr_alpha=.35f;p->chr_resolution=.5f;
#elif PATCH_KIND==3
    p->stg_alpha=.25f;p->stg_resolution=.5f;
#elif PATCH_KIND==4
    switch(p->target_fps){
        case 30:case 45:case 60:case 65:case 90:case 120:break;
        default:return 0;
    }
    p->dt_scale=30.0f/p->target_fps;
#else
#error "Patch kind required"
#endif
    return 1;
}
