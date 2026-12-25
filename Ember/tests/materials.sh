#!/bin/bash
set -eu
mkdir -p build/stage-test
C=app/src/main/cpp
rt=third_party/gcn-recomp/runtime
g++ -std=c++20 -O1 -Itests/host -I"$C" -I"$rt" -Isrc/mods tests/materials.cpp "$C/stages.cpp" -o build/stage-test/materials
tmp="$(mktemp -d build/stage-test/materials-XXXXXXXX)"
(cd "$tmp" && ../materials)
g++ -std=c++20 -O1 -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$rt" tests/origin.cpp "$rt/gx/texture.cpp" -o build/stage-test/origin
build/stage-test/origin
