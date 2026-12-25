# Ember 0.7.0 verification

## Reproduce the checks

Run from the project directory on Linux with JDK 17, Android SDK 35, NDK 27.2.12479018, CMake, Ninja, GCC, Python 3, Zstandard, EGL and Mesa software rendering. The Android tests use Robolectric API 34. Set ANDROID_HOME to the SDK.

```sh
./gradlew :app:testDebugUnitTest :app:assembleRelease
python3 tests/apk.py
bash tests/check.sh
bash tests/compute.sh /path/to/libvk_swiftshader.so
```

The fixtures use synthetic data. They do not require a retail game or a GPU driver import from the user.

| Scope | What the check covers |
| --- | --- |
| Android | Five correctly mapped full covers, language persistence, three exclusive selections, disabling, user settings, gamepad state, master config, auto discovery and fallback priority |
| Fog and attribution | Disclaimer and credits in About, confirm and cancel, reset in safe display, persisted choice, pixel checks across five GX curves with both projection modes |
| Speed limit | Virtual clock changes after one simulated hour, unlimited mode, return to 100%, clock stall recovery and audio consumption ratios |
| Tuning | Speed and intensity pickers, 12 switches, all-off and cancellation, safe reset, stage-only cuts and compressed ordinary stage lookup |
| Level wheel | Nine different measured pixel values per filter on Balanced, Bilinear Soft and Adaptive Sharpen |
| Frame controls | All three profiles, 48/60/72/90/120/144 Hz panel inputs, invalid sensor input and speed calculations |
| VFS | Selected path only, no character writes, same-slot session pack precedence, reversion, corrupt packs and transactional plugin reload |
| Disc and sound | ISO and compressed/uncompressed RVZ, H4M audio without video, session TRK priority, returning to original audio, mono and stereo PCM conversion |
| Stage data | Raw and PRS model fixtures, both FPK filename lengths, relocation-aware matching, disabled state, isolated upright facades across all three slots, mixed meshes and unrelated materials |
| Rendering | Three GX stage presets, two low-detail modes, shadow draw filtering, all four viewports with 15 postprocessing choices and fallback for invalid or missing GLSL |
| Display guard | Split frames, complete scanout, brightness pulse fixtures and interleaved quality changes |
| Packaging | Release signatures and Android ARM64 ELF exports, 16 KiB alignment, packaged JSON equality, archive integrity and exclusion of game media |

The deterministic scheduler test feeds 600 guest ticks over ten simulated seconds. At 60, 90 and 120 Hz it allows 600, 900 and 1200 presentation slots respectively. This measures scheduling with a synthetic time source. It does not measure a phone's rendering throughput. The real counter increments only after successful EGL swaps. A repeated frame counts as a presentation.

## Hardware validation still required

- No Android handset or retail game disc was available. No in-game photo or device benchmark is claimed. Synthetic fixtures cannot establish compatibility with every revision, including the first Japanese title which is read-only in this build.
- Check a real match on each supported disc with the stage preset off, enabled, then off again. Confirm the mapped arena, HUD, collision, shadow behavior and music. The optional foot-shadow filter may miss baked shadows or remove similar effects.
- Try a Snapdragon/Adreno phone with system graphics first, then a trusted compatible Turnip build for optional texture filtering. Test controller hotplug, display refresh changes and actual audio timing. Do not continue playing if flashing occurs.
- Android OGG/WAV extraction depends on the installed decoders. Native conversion tests start at PCM. The five-tier Vulkan comparison uses software rendering.

## Check on-device lowering from a Linux development machine

```sh
mkdir -p build
python3 tests/opcodes.py
g++ -std=c++20 -O1 -ffunction-sections -fdata-sections -Wl,--gc-sections -Ithird_party/gcn-recomp/runtime tests/translate.cpp -o build/translate
build/translate build/test.a64
python3 -m pip install unicorn==2.1.4
python3 tests/a64.py build/test.a64
```

The helper comparisons use synthetic inputs and stubs for external device services. They test the generated instruction semantics and do not validate a complete game.

## Repeat the synthetic PPC step on a disposable checkout

```sh
cmake -G Ninja -S app/src/main/cpp -B build/host
cmake --build build/host
g++ -std=c++20 -Iapp/src/main/cpp -Isrc/mods tests/overlay.cpp build/host/libmedia.a build/host/mods/libmanager.a -ldl -o build/host/overlay
python3 tests/media.py build/host/disc-tool --module --overlay build/host/overlay
cc -Iprivate/TEST00 -Ithird_party/gcn-recomp/runtime private/TEST00/recomp_000.c tests/ppc.c -lm -o build/test-ppc
build/test-ppc
cmake -G Ninja -S app/src/main/cpp -B build/arm \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_HOME/ndk/27.2.12479018/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DCMAKE_BUILD_TYPE=Release \
  -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON
cmake --build build/arm --target game_TEST00
```

