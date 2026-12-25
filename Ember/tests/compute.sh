#!/bin/bash
set -eu
inc="$ANDROID_HOME/ndk/27.2.12479018/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include"
mkdir -p build/vk
ln -sfn "$inc/vulkan" build/vk/vulkan
ln -sfn "$inc/vk_video" build/vk/vk_video
g++ -std=c++20 -Ibuild/vk -Iapp/src/main/cpp tests/compute.cpp -ldl -o build/vk/test
build/vk/test "${1:-/usr/lib/chromium/libvk_swiftshader.so}"
