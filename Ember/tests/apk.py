"""Check the signed or unsigned Ember release against the local bundle assets.

Run after assembleRelease. APK signature verification is separate.
"""
import io
import json
import sys
from pathlib import Path
from zipfile import ZipFile

root = Path(__file__).resolve().parents[1]
apk = Path(sys.argv[1]) if len(sys.argv) > 1 else root / "app/build/outputs/apk/release/app-release-unsigned.apk"
assets = root / "app/src/main/assets"
ids = ("GNREDA", "GNUEDA", "GNRJDA", "G3NJDA", "G4NJDA")
files = ("Stage_Day_Grid", "Stage_Night_Grid", "Stage_GC_YellowSky")
stages = ("stage_1_daylight", "stage_2_nightlight", "stage_3_sunset_grass")
with ZipFile(apk) as archive:
    assert archive.testzip() is None
    contents = set(archive.namelist())
    assert len(contents) == len(archive.namelist())
    assert not any(n.lower().endswith((".rvz",".iso",".dol",".fpk",".h4m",".trk",".ogg",".wav")) for n in contents)
    def asset(name):
        data = archive.read("assets/" + name)
        assert (assets / name).read_bytes() == data, name
        return data
    for game in ids:
        assert asset("covers/" + game + ".png").startswith(b"\x89PNG\r\n\x1a\n")
    config = json.loads(asset("gamecube_port_bundle.json"))
    notice = asset("DISCLAIMER.txt").decode("utf-8")
    for expected in ("Ported by SARUTO503", "Repo : Jack Musajo", "Disclaimer", "Copyright", "I don't own the game."):
        assert expected in notice
    assert config["graphics"]["disable_fog"] is False
    assert config["graphics"]["disable_fog_warning"].rstrip(".") == (
        "Makes distant objects more visible by removing fog, thus increasing the overall detail. "
        "Disabling fog will break some games which rely on proper fog emulation")
    assert b"Copyright (c) 2026 Jack Musajo" in asset("NOTICE.txt")
    print("PASS packaged credits, disclaimer, original copyright, Disable Fog default and warning")
    mods = config["mods"]
    assert mods["priority"] == "codex-stage-first" and mods["allow_codex_override_builtins"]
    assert tuple(s["id"] for s in mods["default_stages"] if s["enabled"]) == stages
    audio = mods["stage_audio_overrides"]
    assert audio["fallback_to_cached_trk_on_disable"] and tuple(audio["stages"]) == stages
    assert audio["paths"] == ["Audio/Mods/wind." + ext for ext in ("trk", "ogg", "wav")]
    assert config["hud"]["menu_button"] == "≡" and config["input"]["touch_mode"] == "auto"
    assert config["hud"]["hidden_top_buttons"] == ["60 FPS", "Graphics", "Textures", "Exit"]
    graphics = config["graphics"]
    assert graphics["aspect_ratio_options"] == ["Auto","Force 16:9","Force 4:3","Stretch to Window"]
    assert not graphics["widescreen_hack"] and graphics["aspect_ratio"] == "Auto"
    scaling = graphics["lossless_scaling"]
    assert scaling["active"] == "ls1_balanced"
    assert len({p["id"] for p in scaling["options"]}) == 15
    assert [x["id"] for x in scaling["options"][-2:]]==["bilinear_soft","adaptive_sharpen"]
    assert [scaling[k] for k in ("level_min","level","level_max")]==[1,5,9]
    assert len(set(mods["stage_performance"]["options"]))==12 and mods["stage_performance"]["default_mask"]==0
    assert graphics["speed_limit"]["default_percent"]==100 and graphics["speed_limit"]["unlimited"]==0
    assert b"Speed Limit (0% = Unlimited)" in archive.read("classes.dex")
    assert b"adaptive_sharpen" in archive.read("classes.dex") or b"Adaptive Sharpen" in archive.read("classes.dex")
    assert b"Java_dev_ember_port_Native_tuning" in archive.read("lib/arm64-v8a/libember.so")
    fps = graphics["in_game_fps"]
    assert fps["simulation_tick_hz"] == 60 and fps["respect_display_refresh_cap"]
    assert fps["show_counter_in_menu"] and not fps["show_hud_badge"]
    assert [fps["profiles"][k]["target_fps"] for k in ("default","performance","extreme")] == [60,90,120]
    active = json.loads(archive.read("assets/mods/mod.json"))
    assert active["exclusive"] and not any(m["enabled"] for m in active["mods"])
    assert [m["pak"] for m in active["mods"]] == [f + ".pak" for f in files]
    for slot, name in enumerate(files, start=1):
        data = archive.read("assets/mods/" + name + ".pak")
        assert data == (root / "mods" / (name + ".pak")).read_bytes()
        with ZipFile(io.BytesIO(data)) as pack:
            assert pack.namelist() == ["mod.json"]
            recipe = json.loads(pack.read("mod.json"))
            assert recipe["id"] == name and recipe["stageSlot"] == slot
            assert recipe["music"] == "Wind.trk" and recipe["target"] == "fpack/stg/*.fpk"
            assert recipe["keep_collision"] and recipe["hide_clutter"]
    assert "lib/arm64-v8a/libgame_device.so" in contents
    assert "lib/arm64-v8a/libember.so" in contents
    print(f"PASS {apk.name} ({apk.stat().st_size:,} bytes), 5 covers, 3 stage-only packs, 4 ratios, 15 filters, 3 frame profiles")
