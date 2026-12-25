package dev.ember.port

import android.content.SharedPreferences
import android.view.Surface
import java.io.File

object Native {
    init { System.loadLibrary("ember") }
    external fun gpuInfo(type:Int):String
    external fun inspect(fd:Int):String
    external fun verifyMods(fd:Int,id:String,path:String,libraries:String):String
    external fun encodePcm(source:String,dest:String,channels:Int,rate:Int):Boolean
    external fun track(fd:Int,id:String,path:String):String
    external fun run(fd:Int,id:String,path:String,libraries:String,surface:Surface,settings:IntArray,assets:android.content.res.AssetManager,driver:DriverLink?,discovered:Boolean):String
    external fun scene(detail:Int,light:Boolean,hide:Boolean,textures:Boolean)
    external fun frames():Int
    external fun stageStats():IntArray
    external fun tuning(speed:Int,pitch:Boolean,mask:Int,level:Int)
    external fun display(ratio:Int,wide:Boolean,scale:Int,cap:Int,custom:Int,noFog:Boolean)
    external fun guestUs():Long
    external fun driverInit(fd:Int,family:Int):Boolean
    external fun driverApply(buf:java.nio.ByteBuffer,w:Int,h:Int,quality:Int):Boolean
    external fun setPad(player:Int,value:Long)
}
data class Title(val id:String,val name:String,val vol:String,val sha:String="") {
    val region get()=if(id[3]=='E') "USA" else "JPN"
    fun installed(dir:String) = sha.isNotEmpty() && (File(dir,"libgame_$id.so").isFile || File(dir,"libgame_device.so").isFile)
}
val library=listOf(
    Title("GNREDA","Clash of Ninja","01","19251f7f15f8b6f7e0cd1c753409151ec49d9af2"),
    Title("GNUEDA","Clash of Ninja 2","02","2440b77fad91e1892d1769ff8650852244e64415"),
    Title("GNRJDA","Gekitou Ninja Taisen!","01"),
    Title("G3NJDA","Gekitou Ninja Taisen! 3","03","e8e0a27f6a4a075a11ef322cf6a182c0b87c8d51"),
    Title("G4NJDA","Gekitou Ninja Taisen! 4","04","0eb4cc3bd4c7363f8cb7baff79de7a964cbdeadb")
)
val sizes=listOf("تلقائي","1×  ·  640 × 528","1.5×  ·  960 × 792","2×  ·  1280 × 1056",
    "2.5×  ·  1600 × 1320","3×  ·  1920 × 1584","4×  ·  2560 × 2112")
val rates=intArrayOf(0,30,45,65,90,120,60)
val mods=listOf("بدون مود","صباح البلاط الأبيض","البلاط تحت القمر","الرياح الذهبية")
val binary=listOf("إيقاف","تشغيل")
val strength=listOf("Ultra Low","Low","Medium","High","Ultra")
data class Option(val title:String,val values:List<String> = strength,val initial:Int=2)
val options=listOf(
    Option("الدقة الداخلية",sizes,1),
    Option("ملف المعالج",listOf("تلقائي","النظام","Adreno · Turnip","Xclipse · RADV","Mali · آمن"),0),
    Option("وضع التيربو",binary,0),
    Option("مسار الرسم",listOf("OpenGL ES","ANGLE · Vulkan"),0),
    Option("تصفية الخامات",listOf("الأصلية","أقرب نقطة","خطية"),0),
    Option("خرائط التصغير",listOf("تلقائي","إيقاف","أقرب مستوى","خطية"),0),
    Option("حفظ التظليل مؤقتًا",binary,1),
    Option("تجميع التظليل بالخلفية",binary,0),
    Option("المزامنة الرأسية",binary,1),
    Option("إخفاء ظل الأقدام في المود",binary,1),
    Option("السطوع"),Option("التباين"),Option("التشبع"),Option("الأحمر"),Option("الأخضر"),
    Option("الأزرق"),Option("دفء الألوان"),Option("غاما"),Option("تبسيط التدرجات",strength,0),
    Option("تفاصيل المناطق الداكنة"),Option("الإضاءات العالية"),Option("عكس الألوان",binary,0),
    Option("حدة التباين",strength,0),Option("حبيبات الصورة",strength,0),Option("السيبيا",strength,0),
    Option("الحد الأدنى للإضاءة",strength,0),Option("تخفيف البياض",strength,0),
    Option("تطبيق تصحيح اللون",listOf("إيقاف","كل الخامات","خامات المرحلة"),0),
    Option("شبكة البلاط",listOf("2 × 2","4 × 4","6 × 6","8 × 8","10 × 10")),
    Option("سُمك الخطوط"),Option("بياض البلاط",strength,4),Option("سطوع الخطوط",strength,0),
    Option("سطوع النهار"),Option("زرقة السماء"),Option("كثافة النجوم"),
    Option("تموّج الرياح"),Option("عرض مسارات الرياح"),Option("صفرة الرياح"),
    Option("ذهبية العشب"),Option("خضرة العشب"),Option("كثافة العشب"),
    Option("حركة الإضاءة المحيطية",binary,1),Option("شدة التوهج"),Option("تعتيم الحواف"),Option("شفافية الزجاج")
).also { check(it.size==45) }
fun SharedPreferences.setting(i:Int)=getInt(if(i==9)"hideFeet" else "g$i",options[i].initial).coerceIn(options[i].values.indices)
fun SharedPreferences.set(key:String,value:Int) { edit().putInt(key,value).apply() }
fun SharedPreferences.gameSettings(id:String,gpu:String,lib:String):IntArray {
    val g=IntArray(56)
    for(i in options.indices) g[i]=setting(i)
    val detected=gpuFamily(gpu,phoneChip())
    if(g[1]==0||g[1]!=detected)g[1]=detected
    if(setting(1)==1)g[1]=1
    if(g[1]==4){g[3]=0;g[7]=0}
    if(!angleAvailable(lib))g[3]=0
    if(g[2]>0)g[6]=1
    g[45]=activeArena(id)
    for(i in 0..2)g[46+i]=getInt("patch$i",0)
    g[49]=rates[getInt("fps",6).coerceIn(rates.indices)]
    g[50]=quality()
    g[51]=getInt("showFps",0)
    g[52]=getInt("driverMode",0).coerceIn(0,2)
    g[53]=detected
    if(g[50]<0 || (g[52]==2&&(g[1]==1||g[1]!=getInt("driverFamily",-1))))g[52]=0
    g[54]=getInt("stageDetail",0).coerceIn(0,2)
    g[55]=if(getInt("heavy",1)==0)1 else 0
    return g
}

val levels = strength
val shadowModes get()=listOf(lang("أصلية","Original","標準"),lang("مخفّفة","Reduced","軽量"),lang("إيقاف","Off","オフ"))
fun SharedPreferences.quality()=getInt("quality",1).coerceIn(-1,4)
fun SharedPreferences.preset(index:Int){
    require(index in levels.indices)
    edit().apply{
        putInt("preset",index)
        putInt("stageDetail",(2-index).coerceAtLeast(0))
        // Low modes never rewrite global resolution, AA, sampling, shadows or
        // the imported Vulkan filter. Those can change the fighters as well.
        if(index<2)return@apply
        putInt("quality",index)
        putInt("g0",intArrayOf(1,1,2,3,5)[index])
        putInt("g4",intArrayOf(1,0,2,2,2)[index])
        putInt("g5",intArrayOf(1,2,0,3,3)[index])
        putInt("g6",1);putInt("g7",if(index>=3)1 else 0);putInt("g8",1)
        putInt("patch1",intArrayOf(2,1,1,0,0)[index])
        putInt("patch2",intArrayOf(2,2,1,0,0)[index])
    }.apply()
}
fun SharedPreferences.safeDisplay(){
    edit().apply{
        putInt("g0",1);putInt("g1",1);putInt("g2",0);putInt("g3",0)
        putInt("g4",0);putInt("g5",0);putInt("g6",0);putInt("g7",0);putInt("g8",1)
        putInt("g27",0);putInt("quality",-1);putInt("fps",1);putInt("driverMode",0)
        remove("speedLimit");remove("pitch");remove("stageCuts");remove("scaleLevel")
        remove(fogKey);putInt("showFps",1);putInt("ratio",0);putInt("wide",0);putInt("scale",0);putInt("stageDetail",1);putInt("heavy",0);remove("preset")
    }.apply()
}
class FpsCounter(private var mark:Long,private var base:Int=0){
    fun tick(now:Long,frames:Int):Int{
        val elapsed=now-mark
        if(elapsed<=0)return 0
        val result=(((frames-base).coerceAtLeast(0)*1000L+elapsed/2)/elapsed).toInt()
        mark=now;base=frames
        return result
    }
}

fun angleAvailable(dir:String)=File(dir,"libEGL_angle.so").isFile&&File(dir,"libGLESv2_angle.so").isFile
