#!/bin/bash
set -eu
out=build/gles
mkdir -p "$out"
rt=third_party/gcn-recomp/runtime
inc="$ANDROID_HOME/ndk/27.2.12479018/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include"
ln -sfn "$inc/EGL" "$out/EGL"
ln -sfn "$inc/KHR" "$out/KHR"
gcc -I"$rt/gx/glad_es/include" -c "$rt/gx/glad_es/src/gles2.c" -o "$out/glad.o"
g++ -DWL_EGL_PLATFORM -DGCN_GL_ES -DGCN_GL_ES30 -std=c++20 -O1 -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$rt" -I"$rt/gx/glad_es/include" -I"$out" -Iapp/src/main/cpp tests/gles.cpp "$rt/gx/gl_load.cpp" "$rt/gx/shadergen.cpp" "$out/glad.o" -l:libEGL.so.1 -o "$out/check"
EGL_PLATFORM=surfaceless LIBGL_ALWAYS_SOFTWARE=1 MESA_SHADER_CACHE_DISABLE=true "$out/check"
