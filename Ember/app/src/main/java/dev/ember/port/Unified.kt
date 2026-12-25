package dev.ember.port

import android.content.Context
import android.content.SharedPreferences
import android.view.InputDevice
import org.json.JSONObject
import java.io.File
import kotlin.math.roundToInt

enum class AspectRatioMode(val label:String) {
    AUTO("Auto"), FORCE_16_9("Force 16:9"), FORCE_4_3("Force 4:3"), STRETCH_TO_WINDOW("Stretch to Window")
}
enum class TouchOverlayMode(val label:String) { AUTO("Auto"), FORCE_SHOW("Force Show"), FORCE_HIDE("Force Hide") }
enum class LosslessScalingMode(val label: String, val shaderKey: String?) {
    OFF("Off", null),
    LS1_BALANCED("LS1 (Balanced)", "ls1_balanced"),
    LS1_SHARP("LS1 (Sharp)", "ls1_sharp"),
    LS1_EXTREME("LS1 (Extreme)", "ls1_extreme"),
    FSR_QUALITY("FSR (Quality)", "fsr_easu_rcas_q"),
    FSR_BALANCED("FSR (Balanced)", "fsr_easu_rcas_b"),
    FSR_PERFORMANCE("FSR (Performance)", "fsr_easu_rcas_p"),
    NIS_SHARP("NIS (Sharp)", "nis_sharp"),
    INTEGER_SCALING("Integer Scaling", "nearest_integer"),
    BICUBIC("Bicubic", "bicubic"),
    LANCZOS("Lanczos", "lanczos"),
    ANIME4K_LITE("Anime4K-Lite", "anime4k_lite_2d"),
    CUSTOM_SHADER("Custom Shader", "Shaders/Lossless/custom.glsl"),
    BILINEAR_SOFT("Bilinear Soft", "bilinear_soft"),
    ADAPTIVE_SHARP("Adaptive Sharpen", "adaptive_sharpen")
}

enum class FrameBoostProfile(val label:String,val targetFps:Int) {
    DEFAULT("Default",60), PERFORMANCE("Performance",90), EXTREME("Extreme",120)
}
val profiles=FrameBoostProfile.values()
val ratios=AspectRatioMode.values().map{it.label}
val filters=LosslessScalingMode.values().map{it.label}
val touchModes=TouchOverlayMode.values().map{it.label}
val fpsLabels=profiles.map{it.label+"  ·  "+it.targetFps+" FPS"}
val touchLabel get()=lang("أزرار اللمس","Touch Controls","タッチ操作")
val timingNote get()=lang("عند سرعة 100% يبقى توقيت اللعبة الأصلي. 90 و120 للعرض فقط، حتى تردد الشاشة. قد يتكرر الإطار.","100% preserves native timing. 90/120 pace presentation up to the active refresh rate. Frames may repeat.","100% は標準のゲーム速度です。90/120は表示のみで画面の周波数が上限です。同じフレームを再表示する場合があります。")
val filterNote get()=lang("تستخدم ملفات LS1 وFSR وNIS وAnime4K فلاتر محلية تقريبية.","LS1, FSR, NIS and Anime4K profiles use local approximations.","LS1、FSR、NIS、Anime4K は近似フィルターです。")
fun safeCap(target:Int,hz:Float):Int {
    val active=if(hz.isFinite()&&hz>=1f)hz.roundToInt().coerceIn(1,120) else 60
    return minOf(if(target in 1..120)target else active,active)
}
fun speedPercent(deltaUs:Long,elapsedMs:Long):Int? =
    if(deltaUs<0||elapsedMs<=0)null else (deltaUs/(elapsedMs*10.0)).roundToInt()
fun SharedPreferences.touchMode()=getInt("touchMode",if(getInt("touch",1)==1)0 else 2).coerceIn(0,2)
fun externalInput(d:InputDevice?)=d!=null&&!d.isVirtual&&d.isExternal&&
    (d.supportsSource(InputDevice.SOURCE_GAMEPAD)||d.supportsSource(InputDevice.SOURCE_JOYSTICK)||
    (d.supportsSource(InputDevice.SOURCE_KEYBOARD)&&d.keyboardType==InputDevice.KEYBOARD_TYPE_ALPHABETIC))
data class StageMod(val id:String,val name:String,val source:String,val path:String?,val enabled:Boolean=true,
                    val mode:Int=0,val target:String?=null,val pak:File?=null)
private val builtins=listOf(
    StageMod("stage_1_daylight","Stage 1: Daylight Test Arena","builtin-test",null,true,1),
    StageMod("stage_2_nightlight","Stage 2: Nightlight Test Arena","builtin-test",null,true,2),
    StageMod("stage_3_sunset_grass","Stage 3: Sunset Grassland Arena","builtin-test",null,true,3))
data class GameCubeMasterState(
    val showLegacyTopButtons:Boolean=false,val showFpsInMenu:Boolean=true,val showFpsHudBadge:Boolean=false,
    val texturesEnabled:Boolean=true,val disableFog:Boolean=false,val tuning:Tuning=Tuning(),
    val aspectRatio:AspectRatioMode=AspectRatioMode.AUTO,val widescreenHack:Boolean=false,
    val hasGeckoOrArWidescreenPatch:Boolean=false,val losslessScaling:LosslessScalingMode=LosslessScalingMode.LS1_BALANCED,
    val frameBoost:FrameBoostProfile=FrameBoostProfile.DEFAULT,val touchMode:TouchOverlayMode=TouchOverlayMode.AUTO,
    val externalInputConnected:Boolean=false,val stages:List<StageMod> = emptyList()
){
    fun activeAudioTrack(activeStageId:String?,cachedTrkTrack:String)=StageAudioOverride.resolveTrack(
        activeStageId,stages.any{it.enabled&&it.id==activeStageId},cachedTrkTrack)
    fun resolveFrameConfig(displayRefreshHz:Int):ResolvedFrameConfig{
        val cap=safeCap(frameBoost.targetFps,displayRefreshHz.toFloat())
        val mode=when{
            cap<=60 -> "vsync_native"
            losslessScaling!=LosslessScalingMode.OFF -> "paced_present_scaled"
            frameBoost==FrameBoostProfile.EXTREME -> "frame_pace_120_low_latency"
            else -> "frame_pace_90"
        }
        return ResolvedFrameConfig(cap,60,mode,cap<frameBoost.targetFps)
    }
    fun resolveScaling(customShaderExists:Boolean):ResolvedScalingConfig{
        if(losslessScaling==LosslessScalingMode.OFF)return ResolvedScalingConfig(losslessScaling,null,null)
        if(losslessScaling==LosslessScalingMode.CUSTOM_SHADER&&!customShaderExists)
            return ResolvedScalingConfig(LosslessScalingMode.BICUBIC,"bicubic","Custom shader missing; fell back to Bicubic.")
        val warning=if(widescreenHack&&frameBoost!=FrameBoostProfile.DEFAULT)
            "Warning: Widescreen Hack + ${frameBoost.targetFps} FPS may distort UI." else null
        return ResolvedScalingConfig(losslessScaling,losslessScaling.shaderKey,warning)
    }
    val isTouchVisible get()=when(touchMode){
        TouchOverlayMode.AUTO->!externalInputConnected
        TouchOverlayMode.FORCE_HIDE->false
        TouchOverlayMode.FORCE_SHOW->true
    }
    fun mergeStages(codexStages:List<StageMod>):GameCubeUnifiedState{
        val m=linkedMapOf<String,StageMod>()
        for(s in codexStages)if(s.enabled)m.putIfAbsent(s.id,s.copy(source="codex-stage"))
        for(s in stages+builtins)m.putIfAbsent(s.id,s)
        return copy(stages=m.values.toList())
    }
}
val packs=listOf("","Stage_Day_Grid.pak","Stage_Night_Grid.pak","Stage_GC_YellowSky.pak")
class StageCatalog(ctx:Context){
    val bundle=JSONObject(ctx.assets.open("gamecube_port_bundle.json").bufferedReader().use{it.readText()})
    val warning=bundle.getJSONObject("graphics").getString("widescreen_hack_warning")
    private val data=bundle.getJSONObject("mods")
    private val defs=data.getJSONArray("default_stages")
    val defaults=(0..2).map{i->val o=defs.getJSONObject(i)
        StageMod(o.getString("id"),o.getString("name"),"builtin-test",null,true,i+1)}
    fun reference(i:Int)=data.getJSONObject("profiles").getJSONObject(
        listOf("stage1_day_grid","stage2_night_grid","stage3_sunset_grass")[i-1]).getString("card")
    private val roots=listOfNotNull(ctx.getExternalFilesDir(null),ctx.filesDir)
    // IDs are deduplicated at scan time. Resolve slot aliases before falling back.
    fun resolve(entries:List<StageMod>,slot:Int,preferred:String?=null):StageMod{
        val fallback=defaults[slot-1]
        val candidates=entries.filter{it.enabled && it.mode==slot && it.source=="codex-stage"}
        return candidates.firstOrNull{it.id==preferred}
            ?:candidates.firstOrNull{it.id==fallback.id}
            ?:candidates.firstOrNull() ?:fallback
    }
    fun scan(game:String):List<StageMod>{
        require(game.matches(Regex("[A-Z0-9]{3,6}")))
        val found=mutableListOf<StageMod>()
        for(key in listOf("Mods/Stages","Load/Textures/"+game+"/Stages","Load/Textures/GNT/Stages").distinct())for(root in roots){
            val parent=File(root,key)
            if(!parent.isDirectory||parent.canonicalFile!=File(root.canonicalFile,key))continue
            for(dir in parent.listFiles().orEmpty().sortedBy{it.name}.take(512)){
                runCatching{
                    if(!dir.isDirectory||dir.canonicalFile.parentFile!=parent.canonicalFile)return@runCatching
                    val meta=listOf("stage.json","mod.json").map{File(dir,it)}.firstOrNull{it.isFile}
                    val o=if(meta==null)JSONObject() else {
                        require(meta.canonicalFile.parentFile==dir.canonicalFile&&meta.length()<=16384)
                        JSONObject(meta.readText())
                    }
                    val id=o.optString("id",dir.name)
                    require(id.matches(Regex("[a-zA-Z0-9_-]{1,80}")))
                    val scope=o.optString("game_id","GNT")
                    require(scope==game||scope=="GNT")
                    val builtin=defaults.find{it.id==id}
                    val mode=builtin?.mode?:o.optInt("mode",0).takeIf{it in 1..3}?:0
                    val target=o.optString("target").takeIf{it.isNotEmpty()&&it!="fpack/stg/*.fpk"}
                    if(target!=null){
                        require(arenaNumber(target)>=0)
                        val allowed=data.getJSONObject("disc_routes").optJSONArray(game)
                        if(allowed!=null)require((0 until allowed.length()).any{allowed.getString(it)==target})
                    }
                    val pak=if(mode!=0)File(dir,packs[mode]).takeIf{it.isFile&&it.canonicalFile.parentFile==dir.canonicalFile&&it.length() in 22..268435456L} else null
                    found.add(StageMod(id,o.optString("name",builtin?.name?:id).take(90),"codex-stage",dir.path,o.optBoolean("enabled",true),mode,target,pak))
                }
            }
        }
        return GameCubeUnifiedState(stages=defaults).mergeStages(found).stages
    }
}

data class ResolvedFrameConfig(
    val effectiveTargetFps: Int,
    val logicStepHz: Int = 60,
    val pacingMode: String,
    val clampedByDisplay: Boolean
)

data class ResolvedScalingConfig(
    val activeMode: LosslessScalingMode,
    val shaderKey: String?,
    val warning: String?
)

object StageAudioOverride {
    private val testStages = setOf(
        "stage_1_daylight",
        "stage_2_nightlight",
        "stage_3_sunset_grass"
    )

    fun resolveTrack(activeStageId: String?, modEnabled: Boolean, cachedTrkTrack: String): String {
        return if (modEnabled && activeStageId in testStages) "Wind" else cachedTrkTrack
    }
}


typealias GameCubeUnifiedState=GameCubeMasterState
