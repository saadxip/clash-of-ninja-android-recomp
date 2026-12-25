#!/bin/bash
set -eu
C=app/src/main/cpp
RT=third_party/gcn-recomp/runtime
mkdir -p build/stage-test
cmake -S "$C" -B build/check-host -G Ninja
cmake --build build/check-host -j2
python3 tests/mods.py build/check-host/mod-test build/check-host/mods
g++ -std=c++20 -O1 -I"$C" -Isrc/mods tests/overlay.cpp build/check-host/libmedia.a build/check-host/mods/libmanager.a -ldl -o build/check-host/overlay
python3 tests/media.py build/check-host/disc-tool --overlay build/check-host/overlay
g++ -std=c++20 -O1 -I"$C" -Isrc/mods tests/audio_session.cpp build/check-host/libmedia.a build/check-host/mods/libmanager.a -ldl -o build/check-host/track
(cd build/check-host && ./track)
g++ -std=c++20 -I"$C" tests/pacing.cpp -o build/pacing
build/pacing
g++ -std=c++20 -I"$RT" tests/speed.cpp -o build/speed
build/speed
g++ -std=c++20 -O1 -Itests/host -I"$C" -I"$RT" -Isrc/mods tests/visuals.cpp "$C/stages.cpp" -o build/stage-test/check
(cd build/stage-test && ./check ../../app/src/main/assets/scenes)
g++ -std=c++20 -O1 -ffunction-sections -fdata-sections -Wl,--gc-sections -I"$RT" tests/sound.cpp -o build/stage-test/sound
build/stage-test/sound
bash tests/materials.sh
bash tests/gles.sh
