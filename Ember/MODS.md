# Ember 0.7.0 | Stage loader and display controls

## Stage selection

The default catalog is in `app/src/main/assets/gamecube_port_bundle.json`. Its enabled entries are available choices. Each title has a separate runtime `mods/mod.json` with zero or one enabled pack. Tapping the active card a second time or using Disable all stage mods restores normal routing on the next launch. File access is read-only. Only an exact selected file under `fpack/stg/` can be replaced. Characters, UI assets, logos and ending movies are outside the overlay. The optional audio extractor reads the ending movie separately.

The uploaded StageFPK profile names, visual parameters, Japanese whitelist and grid shader informed this integration. The runtime uses the existing Ember VFS and GLES backend. No prebuilt AAR, disc archive or copyrighted song is copied from another game. The eight paths in the uploaded metadata are candidates. Enabling a card never patches all eight at once. Profile entries for G2NJDA do not add an executable translation profile.

| ID | Mode | Archive |
| --- | --- | --- |
| stage_1_daylight | 1 | Stage_Day_Grid.pak |
| stage_2_nightlight | 2 | Stage_Night_Grid.pak |
| stage_3_sunset_grass | 3 | Stage_GC_YellowSky.pak |

On each visit to Add-ons and on launch the scanner checks these subdirectories in order, first in app-specific external storage, then in internal files. The usual external base is `Android/data/dev.ember.port/files/`. Access through USB depends on Android storage restrictions.

1. `Mods/Stages/`
2. `Load/Textures/<GAME_ID>/Stages/`
3. `Load/Textures/GNT/Stages/`

Each child folder is one candidate. The folder name supplies its ID unless overridden by a small UTF-8 `stage.json` or `mod.json`. Folder names are sorted for deterministic deduplication. The first eligible ID wins, followed by any missing built-ins. For a given slot, the chosen external entry wins, then an external entry matching the default ID, then the first discovered alias for that slot. A built-in is used only if none of those entries exists. A custom ID needs mode 1, 2, or 3 to choose a renderer. An existing built-in ID retains its own mode. Use a real disc ID to isolate a global candidate to one title. Explicit manual assignments take precedence over metadata. Example for a user who has verified the relevant file on their disc, saved in `Load/Textures/G4NJDA/Stages/stage_1_daylight/stage.json`:

```json
{
  "id": "stage_1_daylight",
  "game_id": "G4NJDA",
  "name": "Daylight test",
  "mode": 1,
  "enabled": true,
  "target": "fpack/stg/0070000.fpk"
}
```

Numbered files such as stg01.fpk, stage-2.fpk and 0030000.fpk resolve without picking a directory index. The short 1–3 form is restricted to its corresponding mode. Only explicit assignments allow an alternate NNN0000 slot in 001–008. A missing or ambiguous automatic match leaves the mod inactive. The uploaded names for the bridge, rooftop and gate describe visual references. Check the stage ID before binding another slot. For GNT4 the modding documentation lists 007, 002 and 004 respectively. This order is not assumed for other games.

## Optional complete replacements

A discovered folder may contain the exact pack filename in the table. It is snapshotted to private storage on launch, limited to 256 MiB. An invalid discovered archive falls back to the locally installed pack. A manually imported pack must pass the read-only disc check before installation. The preflight button checks the local pack, while the discovered copy is mounted at session start. No replacement is required for the procedural presets.

Create private packs with `python3 tools/packs.py private-source private-output`. Use a tree such as `private-source/Stage_Day_Grid/fpack/stg/0010000.fpk`. The script writes ZIP_STORED archives with a root mod.json. The VFS checks names, paths, metadata, offsets, sizes and CRC. Do not include ROMs, drivers, music, PNGs or character files. Each replacement must match the original file length. CRCs only check integrity. Use trusted replacements, since the runtime cannot prove that arbitrary replacement contents preserve collision.

For built-ins the primary route is a bounded FPK/PRS reader. It recognizes 16- or 32-byte filenames, then looks for HSD image descriptors referenced by the relocation table in 0100.dat and 0000.dat. It verifies texels and descriptor location in guest RAM, including relocated pointers. Collision in 0200.dat is outside the preset. There is no per-title guarantee that every background or floor uses this layout. Unrecognized materials retain their original appearance. The counter in Quick Graphics counts matching draw commands. A match in preflight alone does not establish that the game actually drew the material.

All three stock recipes suppress isolated upright facade draws when the batch contains an independently verified ground plane and a distinct background. Only perspective meshes using exclusively identified stage geometry textures are considered. The classifier uses transformed triangle normals and the stage matrix. Mixed floor/wall meshes, orthographic UI, EFB copies and unknown geometry are preserved. It does not remove arbitrary scenery baked into the source floor or sky, and complete user replacements bypass this classifier.

The emitted GX fragment shader adapts the derivative grid from the supplied StageFPK shader. Reduced detail can use the texture-based grid. Stage 3 uses short grass and moving streaks on recognized sky materials. The preview shares the RGB565 panoramas with the runtime. Preview geometry differs from the disc geometry.

Local audio priority is Audio/Mods/wind.trk, Audio/Mods/wind.ogg and Audio/Mods/wind.wav in that order. Place files under the app-specific root. Android MediaExtractor and MediaCodec decode supported audio to temporary PCM16, then the native encoder resamples to 48 kHz stereo and generates session.trk. Mono and stereo inputs from 8 to 96 kHz are accepted. The temporary PCM ceiling is 256 MiB. A standard TRK is capped at 72 MiB. Only supply audio that you want to use as Wind. When no local input works, the disc-specific Wind.trk cache is used or prepared from movie/ending.h4m. The runtime only selects the temporary file during an enabled arena. It never overwrites the cache. The host renders only this track at 48 kHz while the modified arena is identified and restores the original sound outside it. A missing track yields silence during replacement. A different ending on a regional disc produces different music. The app does not recognize a song by its sound.

## Stage performance

The 12 entries in mods.stage_performance.options also define the bit order in the settings word. All start off. The 3 exclusive arena packs are independent. Settings persist in the launcher and apply to the current session only when set inside the game. No disc or character archive is edited.

| Bit | Effect on identified stage content |
| --- | --- |
| 0 | Downsample an eligible texture by one level |
| 1 | Downsample once more for a source dimension of 256 or larger |
| 2 | Retain only the new base mip level |
| 3 | Skip the optional texture enhancement pass |
| 4 | Skip the static color grade |
| 5 | Skip additive draws |
| 6 | Skip alpha-blended layers with over six indices and depth writes off |
| 7 | Skip small alpha-blended triangle draws with depth writes off |
| 8 | Skip point and line draws |
| 9 | Skip upright panels when a distinct ground plane is present |
| 10 | Skip stage passes sampling an embedded framebuffer copy |
| 11 | Skip tagged scenery shadows and small translucent dark shadow planes |

DMA origin covers ordinary stage data. With a cut enabled, a lazy index can also match relocated DAT images in the last numbered stage archive up to 32 MiB. This path verifies the descriptor and image bytes, never activates Wind and never selects another arena. Unsupported compression, ambiguous geometry and baked effects may limit the result. Raster filters skip orthographic HUD and mixed fighter/stage samplers. The draw categories are heuristic. An effect can share a pass with other scenery. The first five switches invalidate stage uploads on change. Disable all to restore normal rendering.

## Timing and patches

The host loads the four packaged modules when initializing a game. Only bundled modules can be linked through the patch manager. An invalid reload leaves the previous snapshot intact. Android libraries use a lib prefix.

| INI section | Function |
| --- | --- |
| Phone_Speed_Boost | Background thread priority and 256 KiB read-ahead |
| Reduce_Chr_Shadows | Multipliers for tagged character shadows |
| Reduce_Stg_Shadows | Multipliers for tagged scene shadows |
| Locked_FPS_Unlocker | Selected presentation cap of 30, 45, 60, 65, 90 or 120 |

The independent foot-shadow switch looks for a planar, translucent black draw beside a recognized mod floor. It skips HUD, opaque, stage-bound and EFB draws. The two general multipliers still require host shadow tags. The disc reader itself identifies only floor and background materials, so baked or untagged shadows can remain.

The API v1 adapter retains 30 Hz units for reporting through `dt_scale = 30 / target_fps`. The guest uses its native VI at the default 100% speed. Android disables catch-up jumps. Presentation changes from the quick menu go straight to the display clock. The output guard checks completed images for repeated brightness reversals before submission. The high-refresh path can present an accepted image more than once, with a 40 ms cutoff if new frames stop. Each successful swap counts once. The speed meter compares elapsed VI microseconds to actual time. Display refresh changes are detected through DisplayManager.

The timing reference is re-anchored on every speed transition. A fixed rate uses elapsed virtual time divided by the limit relative to 100%. Zero skips the guest sleep. The timer never rewrites prior guest ticks or VI event timestamps. Frame Boost independently schedules presentation. The audio toggle multiplies existing DMA, DTK and stage PCM cursor rates by the fixed ratio. Zero and the default 100% leave pitch unchanged. This is coupled rate and pitch control, without time stretching.

## Format references

- [FPK structures and names in GNTool](https://github.com/NicholasMoser/GNTool)
- [GNT4 stage model and collision notes](https://github.com/NicholasMoser/Naruto-GNT-Modding/tree/main/gnt4)
- User-supplied StageFPK-JPN-Android.zip, manifest.json and shaders/stage.frag

## Verification and standalone plugins

```sh
cmake -S app/src/main/cpp -B build/host -G Ninja
cmake --build build/host
python3 tests/media.py build/host/disc-tool
python3 tests/mods.py build/host/mod-test build/host/mods
```

Use Linux with a C++20 compiler, Python 3 and libzstd.so.1 for the synthetic fixtures.

## Disable Fog

The persistent graphics setting and session override start off. After confirmation, bit 7 of the atomic presentation settings word reaches the GX render thread on the next new batch. Each program caches the override independently, so changing it refreshes the fog uniform even if all five BP fog registers match. The effective shader mode is zero while disabled. Restoring the option uses the current guest mode, including changes made during the override. This leaves the BP registers, depth buffer, projection, postprocessing mode and display cap intact. The option cannot remove fog baked into textures or change view distance.

## Scaling and shader interface

The JSON retains all 13 original indices, adds Bilinear Soft and Adaptive Sharpen, and defaults to LS1 (Balanced). The LS1, FSR, NIS and Anime4K labels select lightweight local ES approximations. They do not ship vendor algorithms, a frame generator or the Lossless Scaling application. The final viewport is resolved before the filter draws. Integer mode uses nearest sampling. Presets with integer sizing can letterbox. The scanout guard remains active regardless of scaling mode.

For Custom Shader, place one trusted, complete GLSL ES 3.0 fragment source of at most 64 KiB at `Shaders/Lossless/custom.glsl` relative to app-specific storage. The private copy is refreshed at session launch. The port binds the input image on texture unit 0 and exposes optional gain in the range 0–1. The optional float uniform strength is the selected level divided by 5, from 0.2 through 1.8. Off and Integer Scaling bypass the fragment filter. Invalid or missing source falls back to Bicubic. Resource cost and shader compatibility depend on the GPU. An example with the required interface follows.

```glsl
#version 300 es
precision highp float;
uniform sampler2D image0;
uniform float gain;
in vec2 uv;
out vec4 color;
void main() {
    vec2 stepUV=1.0/vec2(textureSize(image0,0));
    vec3 center=texture(image0,uv).rgb;
    vec3 mean=0.5*(texture(image0,uv+stepUV).rgb+texture(image0,uv-stepUV).rgb);
    color=vec4(clamp(center+gain*(center-mean),0.,1.),1.);
}
```
