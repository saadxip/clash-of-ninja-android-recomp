package dev.ember.port

import android.app.Activity
import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.view.*
import android.widget.TextView
import java.io.File
import org.junit.Assert.*
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.*
import org.robolectric.annotation.*
import android.os.Looper

@RunWith(RobolectricTestRunner::class)
@Config(sdk=[34], qualifiers="en-rUS-w412dp-h915dp-xxhdpi")
@GraphicsMode(GraphicsMode.Mode.NATIVE)
class UiTest {
    @Test fun libraryTabsAndExclusion() {
        val controller=Robolectric.buildActivity(MainActivity::class.java).setup()
        val a=controller.get()
        val root=a.window.decorView
        fun render(name:String){
            Shadows.shadowOf(Looper.getMainLooper()).idle()
            val w=1236;val h=2745
            root.measure(View.MeasureSpec.makeMeasureSpec(w,View.MeasureSpec.EXACTLY),View.MeasureSpec.makeMeasureSpec(h,View.MeasureSpec.EXACTLY))
            root.layout(0,0,w,h)
            val bm=Bitmap.createBitmap(w,h,Bitmap.Config.ARGB_8888)
            root.draw(Canvas(bm))
            File("build/screens").mkdirs()
            File("build/screens/"+name+".png").outputStream().use{bm.compress(Bitmap.CompressFormat.PNG,100,it)}
            bm.recycle()
        }
        fun find(v:View,label:String):View?{
            if(v is TextView&&v.text.toString()==label)return v
            if(v is ViewGroup)for(i in 0 until v.childCount)find(v.getChildAt(i),label)?.let{return it}
            return null
        }
        fun tap(s:String){
            var view=checkNotNull(find(root,s)){s}
            while(!view.isClickable)view=view.parent as View
            assertTrue(view.performClick())
        }
        assertEquals(45,options.size)
        fun assertCovers(){
            for(t in library){
                val cover=checkNotNull(root.findViewWithTag<android.widget.ImageView>("cover-"+t.id))
                assertEquals(android.widget.ImageView.ScaleType.FIT_CENTER,cover.scaleType)
                assertTrue(cover.width>0 && cover.height>0)
                val scan=(cover.drawable as android.graphics.drawable.BitmapDrawable).bitmap
                val input=a.assets.open("covers/"+t.id+".png").use{android.graphics.BitmapFactory.decodeStream(it)}
                assertTrue(checkNotNull(input).sameAs(scan))
            }
        }
        render("welcome")
        assertCovers()
        tap("English")
        render("english")
        tap("i")
        val about=org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog()
        val aboutText=checkNotNull(about.findViewById<TextView>(android.R.id.message)).text.toString()
        for(s in listOf("Ported by SARUTO503","Repo : Jack Musajo","Disclaimer","Copyright","I don't own the game.")){
            assertTrue(aboutText.contains(s))
        }
        about.dismiss()
        tap("Play")
        assertEquals(android.content.Intent.ACTION_OPEN_DOCUMENT,Shadows.shadowOf(a).nextStartedActivity.action)
        assertNotNull(find(root,"Game library"))
        val prefs=a.getSharedPreferences("ember",Context.MODE_PRIVATE)
        assertEquals(1,prefs.getInt("uiLanguage",-1))
        // The same UI preference must survive switching among every title.
        for(t in library){
            tap(t.name)
            val dialog=org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog()
            assertEquals("Add-ons",dialog.getButton(android.app.AlertDialog.BUTTON_NEUTRAL).text.toString())
            dialog.getButton(android.app.AlertDialog.BUTTON_NEUTRAL).performClick()
            Shadows.shadowOf(Looper.getMainLooper()).idle()
            assertNotNull(find(root,"Mods & patches"))
            assertNotNull(find(root,t.name))
            assertNull(find(root,"Game language"))
            tap("Library")
        }
        tap(library.first().name)
        org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog().dismiss()
        tap("EN  ▾")
        org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog().listView.performItemClick(null,2,2)
        assertNotNull(find(root,"ゲーム一覧"))
        tap("JA  ▾")
        org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog().listView.performItemClick(null,0,0)
        render("library")
        assertCovers()
        for(t in library)assertNotNull(find(root,t.name))
        tap("الإضافات")
        assertNull(find(root,"لغة اللعبة"))
        val stages=(1..4).map{"fpack/stg/stg0$it.fpk"}
        prefs.edit().putStringSet("stages-GNREDA",stages.toSet()).putString("uri-GNREDA","content://fixture")
            .putString("stage-GNREDA",stages[3]).putInt("mod-GNREDA",2).apply()
        tap("المكتبة");tap("الإضافات")
        val modsDir=File(a.filesDir,"GNREDA/mods")
        assertEquals(0,prefs.activeArena("GNREDA"))
        assertNull(find(root,"جميع المراحل"))
        for(n in listOf(1,2,3,2)){
            assertNotNull(find(root,"Stage $n"))
            tap(mods[n])
            val info=org.json.JSONObject(File(modsDir,"mod.json").readText())
            val data=info.getJSONArray("mods")
            for(i in 1..3)assertEquals(i==n,data.getJSONObject(i-1).getBoolean("enabled"))
            assertEquals(n,info.getInt("stageSlot"))
            assertEquals(stages[n-1],info.getString("stage"))
            assertEquals(listOf(stages[n-1]),prefs.arenaFiles("GNREDA",n))
            assertEquals(n,prefs.gameSettings("GNREDA","Adreno",a.filesDir.path)[45])
            assertEquals(0,prefs.activeArena("G3NJDA"))
        }
        prefs.edit().remove("uri-GNREDA").remove("stage-GNREDA").remove("stages-GNREDA").apply()
        assertEquals(0,prefs.activeArena("GNREDA"))
        tap("المكتبة");tap("الإضافات")
        render("mods")
        tap("معاينة المراحل بدون قرص")
        assertEquals(2,Shadows.shadowOf(a).nextStartedActivity.getIntExtra("preview",0))
        val views=StageView(a,1,prefs.gameSettings("GNREDA","",a.filesDir.path))
        assertFalse(File(modsDir,"mod.json").readText().contains("\"enabled\": true"))
        views.layout(0,0,1420,660)
        val bmp=Bitmap.createBitmap(1420,660,Bitmap.Config.ARGB_8888)
        val skies=mutableSetOf<Int>()
        for(i in 1..3){
            views.draw(Canvas(bmp))
            skies.add(bmp.getPixel(710,100))
            File("build/screens/stage$i.png").outputStream().use{bmp.compress(Bitmap.CompressFormat.PNG,100,it)}
            views.cycle(1)
        }
        assertEquals(3,skies.size)
        bmp.recycle()
        tap(mods[2])
        assertFalse(File(modsDir,"mod.json").readText().contains("\"enabled\": true"))
        tap("تسريع الهاتف")
        assertTrue(File(modsDir,"patches.ini").readText().contains("[Phone_Speed_Boost]\nenabled=true"))
        tap("التحكم");render("controls")
        tap("الرسوم");render("graphics")
        fun choose(name:String,i:Int){
            tap(name)
            org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog().listView.performItemClick(null,i,i.toLong())
        }
        assertEquals(60,prefs.gameSettings("GNREDA","Adreno",a.filesDir.path)[49])
        for(i in 0..2){
            choose("Frame Boost",i)
            assertEquals(profiles[i].targetFps,prefs.gameSettings("GNREDA","Adreno",a.filesDir.path)[49])
            assertTrue(File(modsDir,"patches.ini").readText().contains("target_fps="+profiles[i].targetFps))
        }
        choose("Aspect Ratio",1);assertEquals(1,prefs.getInt("ratio",0))
        assertEquals(Tuning(),prefs.tuning())
        fun dialog()=org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog()
        fun commit(button:Int=android.app.AlertDialog.BUTTON_POSITIVE){
            dialog().getButton(button).performClick()
            Shadows.shadowOf(Looper.getMainLooper()).idle()
        }
        fun wheel():android.widget.NumberPicker=dialog().window!!.decorView.findViewWithTag("tuning-wheel")
        tap(speedTitle)
        assertEquals(speedValues.indexOf(100),wheel().value)
        wheel().value=0;commit();assertEquals(0,prefs.tuning().speed)
        tap(speedTitle);wheel().value=speedValues.indexOf(150);commit()
        tap(pitchTitle);assertEquals(Tuning(150,true),prefs.tuning())
        tap(speedTitle);commit(android.app.AlertDialog.BUTTON_NEUTRAL);assertEquals(100,prefs.tuning().speed)
        assertEquals(12,cutLabels.size)
        tap(cutsTitle)
        for(i in 0..11)dialog().window!!.decorView.findViewWithTag<android.widget.CheckBox>("stage-cut-$i").performClick()
        commit();assertEquals(4095,prefs.tuning().mask)
        tap(cutsTitle);dialog().window!!.decorView.findViewWithTag<android.widget.CheckBox>("stage-cut-0").performClick()
        commit(android.app.AlertDialog.BUTTON_NEGATIVE);assertEquals(4095,prefs.tuning().mask)
        tap(cutsTitle);commit(android.app.AlertDialog.BUTTON_NEUTRAL);assertEquals(0,prefs.tuning().mask)
        tap(levelTitle)
        assertTrue(wheel().wrapSelectorWheel);assertEquals(8,wheel().maxValue)
        wheel().value=8;commit();assertEquals(9,prefs.tuning().level)
        for(n in 13..14){choose("Lossless Scaling",n);assertEquals(n,prefs.getInt("scale",0))}
        choose("Lossless Scaling",9);assertEquals(9,prefs.getInt("scale",0))
        tap("Widescreen Hack")
        val warning=org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog()
        assertNotNull(find(warning.window!!.decorView,StageCatalog(a).warning))
        warning.getButton(android.app.AlertDialog.BUTTON_POSITIVE).performClick()
        Shadows.shadowOf(Looper.getMainLooper()).idle()
        assertEquals(1,prefs.getInt("wide",0))
        tap("Widescreen Hack");assertEquals(0,prefs.getInt("wide",0))
        assertEquals(0,prefs.getInt(fogKey,0))
        tap("تعطيل الضباب")
        val cancelFog=org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog()
        cancelFog.getButton(android.app.AlertDialog.BUTTON_NEGATIVE).performClick()
        Shadows.shadowOf(Looper.getMainLooper()).idle()
        assertEquals(0,prefs.getInt(fogKey,0))
        tap("تعطيل الضباب")
        org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog().getButton(android.app.AlertDialog.BUTTON_POSITIVE).performClick()
        Shadows.shadowOf(Looper.getMainLooper()).idle()
        assertEquals(1,prefs.getInt(fogKey,0))
        tap("تعطيل الضباب")
        assertEquals(0,prefs.getInt(fogKey,0))
        tap("مسار الرسم  ·  4")
        val renderer=org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog()
        assertEquals(1,renderer.listView.adapter.count)
        renderer.dismiss()
        choose("جودة الرسوم",4)
        for(i in 0..4){
            choose("جودة الرسوم",i)
            assertEquals(if(i<2)4 else i,prefs.quality())
            assertEquals(listOf(5,5,2,3,5)[i],prefs.setting(0))
            assertEquals((2-i).coerceAtLeast(0),prefs.gameSettings("GNREDA","Adreno",a.filesDir.path)[54])
        }
        tap("المؤثرات الثقيلة")
        assertEquals(1,prefs.gameSettings("GNREDA","Adreno",a.filesDir.path)[55])
        tap("المؤثرات الثقيلة")
        choose("تفاصيل الساحة",1)
        assertEquals(1,prefs.gameSettings("GNREDA","Adreno",a.filesDir.path)[54])
        assertEquals(5,prefs.setting(0))
        choose("جودة الشادر",0)
        assertEquals(-1,prefs.gameSettings("GNREDA","Adreno",a.filesDir.path)[50])
        choose("ظلال الشخصيات",2);choose("ظلال المرحلة",2)
        val config=prefs.gameSettings("GNREDA","Adreno",a.filesDir.path)
        assertEquals(2,config[47]);assertEquals(2,config[48])
        tap("إظهار FPS")
        assertEquals(1,prefs.gameSettings("GNREDA","Adreno",a.filesDir.path)[51])
        tap("استيراد تعريف GPU")
        assertEquals(android.content.Intent.ACTION_OPEN_DOCUMENT,Shadows.shadowOf(a).nextStartedActivity.action)
        prefs.set("fps",5)
        prefs.set(fogKey,1)
        tap("وضع العرض الآمن")
        assertEquals(0,prefs.getInt(fogKey,0))
        val safe=prefs.gameSettings("GNREDA","Adreno",a.filesDir.path)
        assertEquals(1,safe[51]);assertEquals(30,safe[49]);assertEquals(1,safe[0]);assertEquals(0,safe[52])
        assertEquals(Tuning(),prefs.tuning())
        assertEquals(0,safe[7]);assertEquals(-1,safe[50]);assertEquals(1,safe[8])
        assertTrue(File(modsDir,"patches.ini").readText().contains("target_fps=30"))
        
        tap("AR  ▾")
        org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog().listView.performItemClick(null,1,1)
        assertNotNull(find(root,"Internal resolution  ·  1"))
        tap("Disable Fog")
        val confirmFog=org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog()
        assertNotNull(find(confirmFog.window!!.decorView,StageCatalog(a).bundle.getJSONObject("graphics").getString("disable_fog_warning")))
        confirmFog.getButton(android.app.AlertDialog.BUTTON_POSITIVE).performClick()
        Shadows.shadowOf(Looper.getMainLooper()).idle()
        controller.pause().stop().destroy()
        val restart=Robolectric.buildActivity(MainActivity::class.java).setup()
        assertNotNull(find(restart.get().window.decorView,"Game library"))
        assertNull(find(restart.get().window.decorView,"اختر اللغة"))
        assertEquals(1,restart.get().getSharedPreferences("ember",Context.MODE_PRIVATE).getInt("uiLanguage",-1))
        assertEquals(1,restart.get().getSharedPreferences("ember",Context.MODE_PRIVATE).getInt(fogKey,0))
        restart.pause().stop().destroy()
    }
    @Test fun pad(){
        val a=Robolectric.buildActivity(Activity::class.java).setup().get()
        val prefs=a.getSharedPreferences("pad",Context.MODE_PRIVATE)
        var packed=0L
        val r=Router(prefs.controls()){_,v->packed=v}
        val key=KeyEvent(0,1,KeyEvent.ACTION_DOWN,KeyEvent.KEYCODE_BUTTON_A,0,0,1,0,0,InputDevice.SOURCE_GAMEPAD)
        assertTrue(r.key(key))
        assertEquals(256,(packed and 0xffff).toInt())
        val pad=PadView(a,r,false,prefs);pad.layout(0,0,1000,500)
        pad.onTouchEvent(MotionEvent.obtain(0L,0L,MotionEvent.ACTION_DOWN,822f,403f,0))
        assertEquals(768,(packed and 0xffff).toInt())
        pad.onTouchEvent(MotionEvent.obtain(0L,1L,MotionEvent.ACTION_UP,822f,403f,0))
        assertEquals(256,(packed and 0xffff).toInt())
        r.clear(1);assertEquals(0,(packed and 0xffff).toInt())
    }

    @Test fun frameTimingAndGpu(){
        assertEquals(1,arenaNumber("fpack/stg/STG_001.fpk"))
        assertEquals(2,arenaNumber("fpack/stg/stage-2.fpk"))
        assertEquals(3,arenaNumber("fpack/stg/03.fpk"))
        for(name in listOf("stg04","stg00","stg21","9","stage2a","stg001_more"))assertEquals(-1,arenaNumber("fpack/stg/$name.fpk"))
        assertEquals(-1,arenaNumber("fpack/chr/stage1.fpk"))
        val counter=FpsCounter(50L)
        assertEquals(60,counter.tick(1250L,72))
        assertEquals(0,counter.tick(2250L,72))
        assertEquals(90,counter.tick(3250L,162))
        assertEquals(120,counter.tick(4250L,282))
        assertEquals(1,gpuFamily("Mali G57","UNISOC T820"))
        assertEquals(2,gpuFamily("Adreno (TM) 750","Qualcomm"))
        assertEquals(3,gpuFamily("Samsung Xclipse 940","Exynos"))
        assertEquals(4,gpuFamily("Mali G78","Exynos"))
        assertEquals(4,gpuFamily("Immortalis-G925","MediaTek Dimensity"))
        assertEquals(1,gpuFamily("unknown"))
    }
    @Test fun driverFiles(){
        // Non-executable header fixtures. Tests import handling only.
        fun fake(arch:Int):ByteArray{
            val b=java.nio.ByteBuffer.allocate(512).order(java.nio.ByteOrder.LITTLE_ENDIAN)
            b.putInt(0,0x464c457f);b.putShort(4,258);b.putShort(16,3);b.putShort(18,arch.toShort())
            b.putLong(40,64);b.putShort(58,64);b.putShort(60,3)
            b.putInt(132,11);b.putLong(152,256);b.putLong(160,48);b.putInt(168,2);b.putLong(184,24)
            b.putInt(196,3);b.putLong(216,320);b.putLong(224,100)
            b.putInt(280,1);b.put(284,0x12);b.putShort(286,1)
            b.position(321);b.put("vkGetInstanceProcAddr".toByteArray())
            return b.array()
        }
        fun pack(name:String):ByteArray{
            val bytes=java.io.ByteArrayOutputStream()
            java.util.zip.ZipOutputStream(bytes).use{z->
                z.putNextEntry(java.util.zip.ZipEntry(name));z.write(fake(183));z.closeEntry()
                z.putNextEntry(java.util.zip.ZipEntry("meta.json"))
                z.write("""{"name":"Turnip","libraryName":"driver.so","minApi":29}""".toByteArray())
                z.closeEntry()
            }
            return bytes.toByteArray()
        }
        val dir=File(RuntimeEnvironment.getApplication().cacheDir,"driver-test")
        val raw=DriverFiles.read(fake(183).inputStream(),dir,3)
        val zip=DriverFiles.read(pack("driver.so").inputStream(),dir,2)
        assertEquals(3,raw.family);assertEquals(2,zip.family)
        assertEquals(raw.digest,zip.digest)
        for(data in listOf(byteArrayOf(1,2,3),fake(62),pack("../driver.so"),pack("driver.so"))){
            assertTrue(runCatching{DriverFiles.read(data.inputStream(),dir,3)}.isFailure)
        }
        assertEquals(2,dir.listFiles()!!.size)
    }
    @Test fun catalogAndPacing(){
        val a=Robolectric.buildActivity(Activity::class.java).setup().get()
        val catalog=StageCatalog(a)
        val names=catalog.defaults.map{it.id}
        assertEquals(3,names.size)
        val base=File(a.filesDir,"Mods/Stages/"+names[0]).apply{mkdirs()}
        File(base,"stage.json").writeText("""{"name":"Priority","target":"fpack/stg/0070000.fpk"}""")
        val two=File(a.filesDir,"Load/Textures/GNREDA/Stages").apply{mkdirs()}
        File(two,names[0]).mkdirs()
        File(two,"custom").mkdirs()
        File(two,"custom/stage.json").writeText("""{"mode":3,"name":"US custom"}""")
        File(two,"bad").mkdirs()
        File(two,"bad/stage.json").writeText("""{"mode":3,"target":"fpack/chr/stg03.fpk"}""")
        val found=catalog.scan("GNREDA")
        assertEquals(4,found.size)
        assertEquals("Priority",catalog.resolve(found,1).name)
        assertEquals("builtin-test",catalog.resolve(found,2).source)
        assertEquals("custom",catalog.resolve(found,3).id)
        assertEquals("custom",catalog.resolve(found,3,"no-longer-installed").id)
        assertEquals("builtin-test",catalog.resolve(catalog.scan("G4NJDA"),3).source)
        assertEquals("Priority",found.first().name)
        assertEquals("codex-stage",found.first().source)
        assertEquals(7,arenaNumber(found.first().target!!))
        assertEquals(3,catalog.scan("G4NJDA").size)
        val data=catalog.bundle.getJSONObject("graphics")
        val choices=data.getJSONObject("lossless_scaling").getJSONArray("options")
        assertEquals(filters,(0 until choices.length()).map{choices.getJSONObject(it).getString("label")})
        assertEquals(15,filters.size)
        assertEquals(1,GameCubeMasterState().losslessScaling.ordinal)
        val state=GameCubeMasterState(losslessScaling=LosslessScalingMode.CUSTOM_SHADER,frameBoost=FrameBoostProfile.EXTREME).mergeStages(emptyList())
        assertTrue(state.showFpsInMenu && !state.showFpsHudBadge && !state.showLegacyTopButtons)
        assertEquals(60,state.resolveFrameConfig(60).effectiveTargetFps)
        assertEquals("paced_present_scaled",state.resolveFrameConfig(120).pacingMode)
        assertEquals("frame_pace_120_low_latency",state.copy(losslessScaling=LosslessScalingMode.OFF).resolveFrameConfig(120).pacingMode)
        assertEquals(48,state.resolveFrameConfig(48).effectiveTargetFps)
        assertEquals(LosslessScalingMode.BICUBIC,state.resolveScaling(false).activeMode)
        assertEquals("Wind",state.activeAudioTrack(names.first(),"base"))
        assertEquals("base",state.activeAudioTrack(null,"base"))
        assertEquals(4,ratios.size)
        for(touch in TouchOverlayMode.values())for(external in listOf(true,false)){
            val state=GameCubeUnifiedState(touchMode=touch,externalInputConnected=external)
            assertEquals(touch==TouchOverlayMode.FORCE_SHOW||touch==TouchOverlayMode.AUTO&&!external,state.isTouchVisible)
        }
        for(profile in profiles)for(hz in listOf(48,60,72,90,120,144)){
            assertEquals(minOf(hz,profile.targetFps),safeCap(profile.targetFps,hz.toFloat()))
        }
        assertEquals(60,safeCap(120,59.94f))
        assertEquals(60,safeCap(120,Float.NaN))
        assertEquals(100,speedPercent(1000000L,1000L))
        assertEquals(75,speedPercent(750000L,1000L))
        base.deleteRecursively();two.deleteRecursively()
    }
}
