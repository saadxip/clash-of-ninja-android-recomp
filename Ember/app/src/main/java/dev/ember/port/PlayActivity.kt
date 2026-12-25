package dev.ember.port

import android.app.*
import android.graphics.Color
import android.hardware.input.InputManager
import android.media.*
import android.net.Uri
import android.os.*
import android.view.*
import android.widget.*
import java.io.*
import kotlin.concurrent.thread

class Music {
    @Volatile private var player:Thread?=null
    fun stop(){val old=player;player=null;old?.interrupt()}
    fun toggle(file:File){
        if(player!=null){stop();return}
        val task=thread(start=false,name="DTK preview"){
            val me=Thread.currentThread()
            var track:AudioTrack?=null
            try{
                val buffer=AudioTrack.getMinBufferSize(48000,AudioFormat.CHANNEL_OUT_STEREO,AudioFormat.ENCODING_PCM_16BIT)
                val audio=AudioTrack.Builder().setAudioAttributes(AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_MEDIA).build())
                    .setAudioFormat(AudioFormat.Builder().setSampleRate(48000).setChannelMask(AudioFormat.CHANNEL_OUT_STEREO)
                        .setEncoding(AudioFormat.ENCODING_PCM_16BIT).build()).setBufferSizeInBytes(maxOf(16384,buffer)).build()
                track=audio;audio.play()
                val data=ByteArray(32);val output=ShortArray(56*64)
                val x=IntArray(2);val y=IntArray(2)
                var filled=0
                DataInputStream(file.inputStream().buffered()).use{input->
                    repeat((file.length()/32).toInt()){
                        if(player!==me)return@thread
                        input.readFully(data)
                        for(i in 0..27)for(ch in 0..1){
                            val q=data[ch].toInt() and 255
                            val pred=when(q shr 4){
                                1->60*x[ch];2->115*x[ch]-52*y[ch];3->98*x[ch]-55*y[ch];else->0
                            }
                            val bits=(data[4+i].toInt() shr (ch*4)) and 15
                            val value=(((bits shl 12).toShort().toInt() shr (q and 15)) shl 6)+((pred+32) shr 6).coerceIn(-2097152,2097151)
                            y[ch]=x[ch];x[ch]=value
                            output[filled++]=(value shr 6).coerceIn(-32768,32767).toShort()
                        }
                        if(filled==output.size){if(audio.write(output,0,filled)<0)return@thread;filled=0}
                    }
                    if(filled>0)audio.write(output,0,filled)
                }
                audio.stop()
            }catch(_:Exception){}finally{track?.release();if(player===me)player=null}
        }
        player=task;task.start()
    }
}

class PlayActivity:Activity(),InputManager.InputDeviceListener {
    private lateinit var router:Router
    private lateinit var padLayer:PadView
    private val manager by lazy {getSystemService(InputManager::class.java)}
    private val preview by lazy {intent.getIntExtra("preview",0).coerceIn(0,3)}
    private var panorama:StageView?=null
    private val editing by lazy {intent.getBooleanExtra("edit",false)}
    private val testing by lazy {intent.getBooleanExtra("test",false)}
    private val prefs by lazy {getSharedPreferences("layout",MODE_PRIVATE)}
    private val config by lazy {intent.getIntArrayExtra("config")!!}
    private var started=false
    private var link:DriverLink?=null
    private val fpsLabel by lazy {text("— FPS",14,pearl,true).apply{
        gravity=Gravity.CENTER;background=glass(15,col("D51B1720"));pad(12,6)
        contentDescription=lang("عدد الإطارات المعروضة","Presented frames per second","表示フレーム数")
    }}
    private var menuMeter:TextView?=null
    private var capLabel:TextView?=null
    private var displaySurface:Surface?=null
    private var panelHz=60f
    private var ratio=0
    private var wide=false
    private var tune=Tuning()
    private var noFog=false
    private var scaling=0
    private var custom=50
    private var touchMode=0
    private var stageTextures=true
    private var menuFps=true
    private var activeDevice=-1
    private var customWarning=false
    private fun confirmExit(){
        AlertDialog.Builder(this).setTitle(lang("الخروج من اللعبة؟","Exit Game?","ゲームを終了しますか？"))
            .setMessage(lang("ستفقد التقدم غير المحفوظ.","Unsaved progress will be lost.","保存されていない進行状況は失われます。"))
            .setNegativeButton(tr("إلغاء"),null).setPositiveButton(tr("خروج")){_,_->finish()}.show()
    }
    private fun activityInput(device:InputDevice?){
        if(device!=null&&device.id!=activeDevice&&externalInput(device)){
            activeDevice=device.id;applyTouch()
        }
    }
    private fun exitOrFinish(){
        if(started)confirmExit() else finish()
    }
    override fun onBackPressed()=exitOrFinish()
    private val dm by lazy {getSystemService(android.hardware.display.DisplayManager::class.java)}
    private val displayListener=object:android.hardware.display.DisplayManager.DisplayListener{
        override fun onDisplayChanged(id:Int){if(started)sendDisplay()}
        override fun onDisplayAdded(id:Int){}
        override fun onDisplayRemoved(id:Int){}
    }
    private fun sendDisplay(request:Boolean=false){
        val target=config[49]
        if(request&&Build.VERSION.SDK_INT>=30)runCatching {
            displaySurface?.setFrameRate(target.toFloat(),Surface.FRAME_RATE_COMPATIBILITY_DEFAULT)
        }
        panelHz=window.decorView.display?.refreshRate?:60f
        val cap=safeCap(target,panelHz)
        tune.send()
        Native.display(ratio,wide,scaling,cap,custom,noFog)
        capLabel?.text=lang("الشاشة","Panel","画面")+"  "+kotlin.math.round(panelHz).toInt()+" Hz    ·    "+lang("السقف","Cap","上限")+"  "+cap+" FPS"
    }
    private fun applyTouch(){
        if(!::padLayer.isInitialized||editing||testing||preview!=0)return
        val external=activeDevice>=0||manager.inputDeviceIds.any{externalInput(manager.getInputDevice(it))}
        val visible=GameCubeUnifiedState(touchMode=TouchOverlayMode.values()[touchMode],externalInputConnected=external).isTouchVisible
        if(!visible)router.touch(0,FloatArray(6))
        padLayer.visibility=if(visible)View.VISIBLE else View.GONE
    }
    private fun startMeter(){
        var mark=SystemClock.elapsedRealtime()
        var guest=Native.guestUs()
        val counter=FpsCounter(mark)
        val main=Handler(Looper.getMainLooper())
        main.postDelayed(object:Runnable{
            override fun run(){
                if(!started||isFinishing||isDestroyed)return
                val now=SystemClock.elapsedRealtime()
                val us=Native.guestUs()
                val fps=counter.tick(now,Native.frames())
                val speed=if(guest==0L)null else speedPercent(us-guest,now-mark)
                guest=us;mark=now
                val line="$fps FPS   ·   Speed "+(speed?.toString()?:"—")+"%"
                fpsLabel.text=line
                menuMeter?.text=line
                if(scaling==12&&!customWarning&&Native.stageStats()[7]==1){
                    customWarning=true
                    notifyText(lang("الشادر المخصص مفقود أو غير صالح. تم اختيار Bicubic.","Custom shader unavailable. Using Bicubic.","シェーダーが無効なため Bicubic を使用します。"))
                }
                if(panelHz!=(window.decorView.display?.refreshRate?:60f))sendDisplay()
                main.postDelayed(this,1000)
            }
        },1000)
    }
    @Volatile private var importIssue=""
    private fun connectDriver():DriverLink?{
        if(config[52]!=2)return null
        val fallback={
            importIssue=lang("توقّف فلتر التعريف المستورد.","Imported filter stopped responding.","外部フィルターが停止しました。")
        }
        return runCatching{
            val f=File(filesDir,"gpu/selected.so")
            importIssue=lang("تعذّر التحقق من ملف التعريف المستورد.","Imported driver file not verified.","外部ファイルを確認できません。")
            check(f.isFile&&DriverFiles.hash(f)==intent.getStringExtra("driverSha"))
            importIssue=lang("تعذّر بدء خدمة التعريف المعزولة.","Could not start the isolated driver service.","分離サービスを起動できません。")
            val service=DriverLink(this,config[50],fallback);link=service
            if(!service.open(f,config[53])){
                if(service.connected)importIssue=lang("لم يجتز التعريف المستورد اختبار Vulkan.","Imported driver failed the Vulkan check.","外部ドライバーは Vulkan の確認に失敗しました。")
                error("GPU")
            }
            importIssue="";service
        }.getOrElse{link?.close();link=null;null}
    }
    // Snapshot the chosen pack privately on the renderer thread. Native code
    // still checks the manifest, CRC, disc extent and exact selected path.
    private fun snapshot(dir:File,id:String):Boolean{
        val slot=config[45]
        val dest=File(dir,"mods/session.pak")
        dest.delete()
        if(slot !in 1..3)return false
        return runCatching{
            val catalog=StageCatalog(this)
            val entry=intent.getStringExtra("chosenStage")?:catalog.defaults[slot-1].id
            val pack=catalog.scan(id).firstOrNull{it.id==entry&&it.mode==slot}?.pak?:return false
            val length=pack.length()
            check(length in 22..268435456L)
            pack.inputStream().use{source->dest.outputStream().use{out->
                val b=ByteArray(65536)
                var left=length
                while(left>0){
                    val n=source.read(b,0,minOf(left,b.size.toLong()).toInt())
                    check(n>0);out.write(b,0,n);left-=n
                }
                check(source.read()==-1)
            }}
            true
        }.getOrElse{dest.delete();false}
    }
    private fun quickMenu(){
        val panel=box().apply{pad(16,12)}
        val dialog=AlertDialog.Builder(this).setView(ScrollView(this).apply{addView(panel)}).create()
        val meter=text(fpsLabel.text.toString(),17,orange,true).apply{gravity=Gravity.CENTER}
        menuMeter=meter
        meter.visibility=if(menuFps)View.VISIBLE else View.GONE
        panel.put(meter,32)
        panel.put(CheckBox(this).apply{
            text=lang("عدّاد FPS والسرعة","Live FPS counter","FPS カウンター")
            isChecked=menuFps
            setOnCheckedChangeListener{_,v->menuFps=v;meter.visibility=if(v)View.VISIBLE else View.GONE}
        },40)
        capLabel=text("",13,muted).also{it.gravity=Gravity.CENTER;panel.put(it,26)}
        sendDisplay()
        val line=box(true)
        val profileButtons=mutableListOf<TextView>()
        fun paint(){profileButtons.forEachIndexed{i,v->
            val active=config[49]==profiles[i].targetFps
            v.setTextColor(if(active)orange else pearl)
            v.background=glass(14,ink,if(active)orange else muted)
        }}
        profiles.forEachIndexed{i,v->
            if(i>0)line.gap(5)
            val button=action(v.label+"\n"+v.targetFps+" FPS"){config[49]=v.targetFps;sendDisplay(true);paint()}
            button.textSize=12f;button.pad(2,3)
            profileButtons.add(button);line.put(button,54,w=0,weight=1f)
        }
        panel.put(line,top=6);paint()
        panel.put(text(timingNote,12,muted),top=7)
        panel.put(action(lang("إعدادات الرسوم السريعة","Quick Graphics Settings","グラフィック設定")){dialog.dismiss();liveGraphics()},top=9)
        panel.put(action(touchLabel+"   ·   "+touchModes[touchMode]){
            dialog.dismiss();choices(touchLabel,touchModes,touchMode){touchMode=it;applyTouch()}
        },top=6)
        panel.put(action(lang("الخروج من اللعبة","Exit Game","ゲーム終了")){dialog.dismiss();confirmExit()},top=6)
        dialog.setOnDismissListener{menuMeter=null;capLabel=null}
        dialog.show()
    }
    private fun scene(){Native.scene(config[54],config[55]!=0,config[9]!=0,stageTextures)}
    private val readout by lazy {text("",13,pearl,true).apply{gravity=Gravity.CENTER;background=glass(16);pad(10,6)}}
    override fun onCreate(saved:Bundle?){
        super.onCreate(saved)
        Language.use(this,intent.getIntExtra("uiLanguage",0))
        val root=FrameLayout(this).apply{setBackgroundColor(ink);layoutDirection=View.LAYOUT_DIRECTION_LTR}
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        setContentView(root);safeInsets(root)
        val controls=intent.getBundleExtra("controls")!!
        router=Router(controls){p,state->
            if(preview!=0){if(p==0)panorama?.input(state)}
            else if(!editing&&!testing)Native.setPad(p,state)
            if(testing){
                val pressed=bits.indices.filter{state.toInt() and bits[it]!=0}.joinToString(" "){labels[it]}
                val analog=(0..5).joinToString(" "){((state ushr (16+8*it)) and 255).toString()}
                readout.text="P"+(p+1)+"   "+pressed+"   ·   "+analog
                padLayer.pressed=state.toInt();padLayer.invalidate()
            }
        }
        touchMode=intent.getIntExtra("touchMode",0).coerceIn(0,2)
        ratio=intent.getIntExtra("ratio",0).coerceIn(0,3)
        wide=intent.getIntExtra("wide",0)==1
        noFog=intent.getBooleanExtra(fogKey,false)
        tune=Tuning(validSpeed(intent.getIntExtra("speedLimit",100)),intent.getBooleanExtra("pitch",false),
            intent.getIntExtra("stageCuts",0) and 4095,intent.getIntExtra("scaleLevel",5).coerceIn(1,9))
        scaling=intent.getIntExtra("scale",1).coerceIn(filters.indices)
        custom=intent.getIntExtra("custom",50).coerceIn(0,100)
        manager.registerInputDeviceListener(this,null)
        padLayer=PadView(this,router,editing,prefs)
        if(preview!=0){
            val stage=StageView(this,preview,config)
            panorama=stage;root.addView(stage,MATCH,MATCH)
            val bar=box(true).apply{pad(10,6)}
            bar.put(action("◀"){stage.cycle(-1)},44,w=48);bar.gap(7)
            val name=text("Stage $preview   ·   "+tr(mods[preview]),15,pearl,true).apply{gravity=Gravity.CENTER;background=glass(22,col("C01F1721"))}
            stage.onChange={name.text="Stage $it   ·   "+tr(mods[it])}
            bar.put(name,44,w=0,weight=1f);bar.gap(7)
            bar.put(action("▶"){stage.cycle(1)},44,w=48);bar.gap(10)
            bar.put(action(tr("خروج")){finish()},44,w=76)
            root.addView(bar,FrameLayout.LayoutParams(MATCH,WRAP,Gravity.TOP))
            val hint=text(lang("معاينة  ·  اسحب أو حرّك العصا","Preview  ·  Drag or use the stick","プレビュー  ·  スワイプまたはスティック"),12).apply{
                pad(18,7);gravity=Gravity.CENTER;background=glass(18,col("D01C1219"))
            }
            root.addView(hint,FrameLayout.LayoutParams(WRAP,WRAP,Gravity.BOTTOM or Gravity.CENTER_HORIZONTAL).apply{bottomMargin=dp(12)})
            return
        }
        if(editing||testing){
            root.addView(Scene(this,config[45]),MATCH,MATCH)
            root.addView(View(this).apply{setBackgroundColor(col("60050008"))},MATCH,MATCH)
        }else{
            val sv=SurfaceView(this);root.addView(sv,MATCH,MATCH)
            sv.holder.addCallback(object:SurfaceHolder.Callback{
                override fun surfaceCreated(holder:SurfaceHolder){
                    if(started)return
                    started=true
                    displaySurface=holder.surface
                    dm.registerDisplayListener(displayListener,null)
                    scene();sendDisplay(true);startMeter()
                    val id=intent.getStringExtra("id")!!
                    val dir=File(filesDir,id)
                    notifyText(lang("جارٍ تجهيز اللعبة على الهاتف…","Preparing the game on this device…","端末上でゲームを準備中…"))
                    thread(name="Ember renderer"){
                        val message=runCatching{
                            val sessionFiles=SessionFiles(this@PlayActivity,dir)
                            runCatching{sessionFiles.shader()}
                            val hasLocalWind=sessionFiles.prepareWind(config[45]!=0)
                            val driver=connectDriver()
                            contentResolver.openFileDescriptor(Uri.parse(intent.getStringExtra("uri")),"r")!!.use{
                                if(config[45]!=0){
                                    val wind=File(dir,"mods/Wind.trk")
                                    if(!hasLocalWind&&!wind.isFile){
                                        val reason=runCatching{Native.track(it.fd,id,wind.path)}.getOrDefault("Wind")
                                        if(reason.isNotEmpty())runOnUiThread{notifyText(lang("تعذّر استخراج Wind. الحلبة المعدّلة صامتة.","Wind could not be extracted. Modified arena muted.","Wind の抽出に失敗。変更ステージは無音です。"))}
                                    }
                                }
                                Native.run(it.fd,id,dir.path,applicationInfo.nativeLibraryDir,holder.surface,config,assets,driver,snapshot(dir,id))
                            }
                        }.getOrElse{it.message?:tr("فشل التشغيل")}
                        runOnUiThread{if(!isFinishing){
                            setResult(RESULT_OK,android.content.Intent().putExtra("error",message.take(320)))
                            finish()
                        }}
                    }
                }
                override fun surfaceChanged(h:SurfaceHolder,f:Int,w:Int,v:Int){}
                override fun surfaceDestroyed(h:SurfaceHolder){if(started)finish()}
            })
        }
        root.addView(padLayer,MATCH,MATCH);applyTouch()
        val bar=box(true).apply{pad(6,3)}
        root.addView(bar,FrameLayout.LayoutParams(MATCH,WRAP,Gravity.TOP))
        if(editing){
            val edit=action("A"){customize(padLayer.selected)}
            padLayer.onSelect={edit.text=labels[it]+tr("  •  تعديل")}
            bar.put(edit,w=105);bar.gap(5)
            bar.put(action(tr("كل الأزرار")){
                choices(tr("اختر الزر"),labels,padLayer.selected){padLayer.selected=it;padLayer.onSelect(it);padLayer.invalidate();customize(it)}
            },w=0,weight=1f)
            bar.gap(5);bar.put(action(tr("إعادة ضبط")){prefs.edit().clear().apply();padLayer.invalidate()},w=0,weight=1f)
            bar.gap(5)
        }else if(testing){
            readout.text=tr("حرّك العصا أو اضغط زرًا في يد التحكم")
            bar.put(readout,w=0,weight=1f);bar.gap(7)
        }else{
            val menu=action("≡"){quickMenu()}.apply{
                textSize=25f;pad(0,0);contentDescription=lang("القائمة السريعة","Quick menu","クイックメニュー")
            }
            bar.put(menu,48,w=48);bar.gap(6)
            fpsLabel.visibility=if(config[51]!=0)View.VISIBLE else View.GONE
            fpsLabel.textDirection=View.TEXT_DIRECTION_LTR
            bar.put(fpsLabel,36,w=WRAP)
            return
        }
        bar.put(action(if(editing)tr("حفظ") else tr("خروج"),editing){finish()},w=76)
    }
    private var settingsDialog:AlertDialog?=null
    private fun liveGraphics(){
        val panel=box().apply{pad(18,12)}
        fun setting(label:String,items:List<String>,current:Int,change:(Int)->Unit){
            panel.put(action(label+"  ·  "+items[current]){
                choices(label,items,current){change(it);sendDisplay();settingsDialog?.dismiss();liveGraphics()}
            },top=7)
        }
        panel.put(CheckBox(this).apply{
            text=lang("إظهار FPS والسرعة","Pin FPS and Speed","FPS・速度表示");isChecked=config[51]!=0
            setOnCheckedChangeListener{_,v->config[51]=if(v)1 else 0;fpsLabel.visibility=if(v)View.VISIBLE else View.GONE}
        })
        panel.put(CheckBox(this).apply{
            text=lang("خامات الحلبة","Textures","ステージテクスチャ")
            isChecked=stageTextures
            setOnCheckedChangeListener{_,v->stageTextures=v;scene()}
        })
        val profile=profiles.indexOfFirst{it.targetFps==config[49]}
        panel.put(action("Frame Boost  ·  "+(fpsLabels.getOrNull(profile)?:config[49].toString()+" FPS")){
            choices("Frame Boost",fpsLabels,profile){config[49]=profiles[it].targetFps;sendDisplay(true)
                settingsDialog?.dismiss();liveGraphics()}
        },top=7)
        val speedAction=action(speedTitle+"  ·  "+speedText(tune.speed)){}
        speedAction.setOnClickListener{
            chooseSpeed(tune.speed){value->
                tune=tune.copy(speed=value);tune.send()
                speedAction.text=speedTitle+"  ·  "+speedText(value)
            }
        }
        panel.put(speedAction,top=7)
        panel.put(CheckBox(this).apply{
            text=pitchTitle;isChecked=tune.pitch
            setOnCheckedChangeListener{_,on->tune=tune.copy(pitch=on);tune.send()}
        })
        val cutAction=action(cutsTitle+"  ·  "+tune.summary){}
        cutAction.setOnClickListener{
            chooseCuts(tune.mask){
                tune=tune.copy(mask=it);tune.send()
                cutAction.text=cutsTitle+"  ·  "+tune.summary
            }
        }
        panel.put(cutAction,top=7)
        setting("Aspect Ratio",ratios,ratio){ratio=it}
        panel.put(CheckBox(this).apply{
            text="Widescreen Hack";isChecked=wide
            setOnClickListener{
                if(!isChecked){wide=false;sendDisplay()}
                else{
                    isChecked=false
                    AlertDialog.Builder(this@PlayActivity).setMessage(StageCatalog(this@PlayActivity).warning)
                        .setPositiveButton(tr("تشغيل")){_,_->wide=true;isChecked=true;sendDisplay();if(config[49]>60)notifyText("Warning: Widescreen Hack + "+config[49]+" FPS may distort UI.")}.setNegativeButton(tr("إلغاء"),null).show()
                }
            }
        })
        panel.put(CheckBox(this).apply{
            text=if(Language.current==1)fogTitle else "$fogTitle · Disable Fog";isChecked=noFog
            setOnClickListener{
                if(!isChecked){noFog=false;sendDisplay()}
                else{
                    isChecked=false
                    this@PlayActivity.confirmDisableFog{noFog=true;isChecked=true;sendDisplay()}
                }
            }
        })
        setting("Lossless Scaling",filters,scaling){scaling=it}
        val strengthAction=action(levelTitle+"  ·  "+tune.level+" / 9"){}
        strengthAction.setOnClickListener{
            chooseLevel(tune.level){
                tune=tune.copy(level=it);tune.send()
                strengthAction.text=levelTitle+"  ·  "+it+" / 9"
            }
        }
        panel.put(strengthAction,top=7)
        if(scaling==12)setting("Sharpness",(0..10).map{(it*10).toString()+"%"},custom/10){custom=it*10}
        if(wide&&config[49]>60)panel.put(text("Warning: Widescreen Hack + "+config[49]+" FPS may distort UI.",12,orange))
        panel.put(text(filterNote,12,muted),top=6)
        panel.put(CheckBox(this).apply{
            text=tr("إخفاء ظل الأقدام في المود");isChecked=config[9]!=0
            setOnCheckedChangeListener{_,v->config[9]=if(v)1 else 0;scene()}
        })
        panel.put(text(stageLabel(),15,pearl,true),top=8)
        val strip=box(true)
        val btn=mutableListOf<TextView>()
        fun refresh(){btn.forEachIndexed{i,v->
            v.setTextColor(if(i==config[54])orange else pearl)
            v.background=glass(16,ink,if(i==config[54])orange else muted)
        }}
        detailLabels.forEachIndexed{i,s->
            if(i!=0)strip.gap(6)
            val v=action(s){
                config[54]=i;scene();refresh()
            }
            btn.add(v);strip.put(v,w=0,weight=1f)
        }
        refresh();panel.put(strip,top=8)
        panel.put(CheckBox(this).apply{
            text=heavyLabel();isChecked=config[55]==0
            setOnCheckedChangeListener{_,value->
                config[55]=if(value)0 else 1
                scene()
            }
        },top=9)
        panel.put(text(lang("التعديلات هنا للجلسة الحالية.","Changes here apply to this session.","現在のセッションのみ。"),13,muted))
        val stats=Native.stageStats()
        if(config[45]!=0)panel.put(text("Stage "+config[45]+"   ·   "+(if(stats[2]==1)"LIVE" else "—")+
            "   ·   Floor "+stats[3]+"   ·   Sky "+stats[4]+"   ·   Shadows hidden "+stats[5],12,muted),top=8)
        if(importIssue.isNotBlank())panel.put(text(importIssue,12,muted),top=6)
        settingsDialog=AlertDialog.Builder(this).setTitle(tr("إعدادات الرسوم")).setView(ScrollView(this).apply{addView(panel)}).setPositiveButton(tr("تم"),null).show()
    }
    private fun customize(i:Int){
        val panel=box();panel.pad(18,14)
        fun slider(label:String,key:String,start:Int,end:Int,default:Int){
            val old=prefs.getInt(key+i,default)
            val caption=text("$label  $old%")
            panel.put(caption)
            panel.put(SeekBar(this).apply{
                max=end-start;progress=old-start
                setOnSeekBarChangeListener(object:SeekBar.OnSeekBarChangeListener{
                    override fun onProgressChanged(s:SeekBar,v:Int,from:Boolean){prefs.set(key+i,start+v);caption.text=label+"  "+(start+v)+"%";padLayer.invalidate()}
                    override fun onStartTrackingTouch(s:SeekBar){}
                    override fun onStopTrackingTouch(s:SeekBar){}
                })
            },36)
        }
        slider(tr("الحجم"),"size",55,175,100);slider(tr("الشفافية المرئية"),"opacity",10,100,78)
        panel.put(CheckBox(this).apply{text=tr("إخفاء الزر");isChecked=prefs.getInt("hide$i",0)!=0
            setOnCheckedChangeListener{_,v->prefs.set("hide$i",if(v)1 else 0);padLayer.invalidate()}})
        AlertDialog.Builder(this).setTitle(labels[i]).setView(ScrollView(this).apply{addView(panel)}).setPositiveButton(tr("تم"),null).show()
    }
    override fun dispatchKeyEvent(e:KeyEvent):Boolean{
        activityInput(e.device)
        return if(::router.isInitialized&&router.key(e))true else super.dispatchKeyEvent(e)
    }
    override fun dispatchGenericMotionEvent(e:MotionEvent):Boolean{
        activityInput(e.device)
        return if(::router.isInitialized&&router.move(e))true else super.dispatchGenericMotionEvent(e)
    }
    override fun onInputDeviceAdded(id:Int){applyTouch()}
    override fun onInputDeviceChanged(id:Int){if(activeDevice==id)activeDevice=-1;router.clear(id);applyTouch()}
    override fun onInputDeviceRemoved(id:Int){if(activeDevice==id)activeDevice=-1;router.clear(id);applyTouch()}
    override fun onPause(){if(::router.isInitialized)router.release();super.onPause();if(started)finish()}
    override fun onDestroy(){
        manager.unregisterInputDeviceListener(this)
        if(started)dm.unregisterDisplayListener(displayListener)
        link?.close()
        super.onDestroy()
        // The reference runtime owns process-global guest threads. Exit only :play.
        if(started)android.os.Process.killProcess(android.os.Process.myPid())
    }
}
