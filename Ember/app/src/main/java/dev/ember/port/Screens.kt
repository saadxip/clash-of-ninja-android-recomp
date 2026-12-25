package dev.ember.port

import android.app.*
import android.content.*
import android.graphics.*
import android.graphics.drawable.*
import android.os.*
import android.view.*
import android.widget.*
import android.net.Uri
import java.io.File
import java.util.concurrent.Executors

const val MATCH=-1
const val WRAP=-2
fun Context.text(s:String,sp:Int=15,color:Int=pearl,bold:Boolean=false)=TextView(this).apply{
    text=s;textSize=sp.toFloat();setTextColor(color)
    if(bold)typeface=Typeface.create("sans-serif-medium",Typeface.BOLD)
    gravity=Gravity.CENTER_VERTICAL or (if(Language.current==0)Gravity.RIGHT else Gravity.LEFT)
    includeFontPadding=true
}
fun Context.box(horizontal:Boolean=false)=LinearLayout(this).apply{
    orientation=if(horizontal)LinearLayout.HORIZONTAL else LinearLayout.VERTICAL
    gravity=Gravity.CENTER_VERTICAL
}
fun Context.glass(radius:Int=20,fill:Int=col("99262025"),rim:Int=col("38FFFFFF"))=GradientDrawable(
    GradientDrawable.Orientation.TL_BR,intArrayOf(fill,Color.argb((Color.alpha(fill)+28).coerceAtMost(250),19,17,23))
).apply{cornerRadius=dp(radius).toFloat();setStroke(dp(1),rim)}
fun View.pad(h:Int,v:Int){setPadding(context.dp(h),context.dp(v),context.dp(h),context.dp(v))}
fun LinearLayout.put(view:View,h:Int=WRAP,top:Int=0,w:Int=MATCH,weight:Float=0f){
    addView(view,LinearLayout.LayoutParams(if(w>0)context.dp(w) else w,if(h>0)context.dp(h) else h,weight).apply {topMargin=context.dp(top)})
}
fun LinearLayout.gap(n:Int){put(Space(context),1,w=n)}
fun Context.action(label:String,primary:Boolean=false,fn:()->Unit)=text(label,14,if(primary)ink else pearl,true).apply{
    pad(10,9);gravity=Gravity.CENTER;minHeight=dp(46)
    background=if(primary)GradientDrawable(GradientDrawable.Orientation.LEFT_RIGHT,intArrayOf(col("FFA35B"),col("FF713B"))).apply{cornerRadius=dp(18).toFloat()} else glass(18)
    setOnClickListener{fn()}
}
fun Activity.safeInsets(v:View){
    if(Build.VERSION.SDK_INT>=30)window.setDecorFitsSystemWindows(false)
    v.setOnApplyWindowInsetsListener{_,ins->
        if(Build.VERSION.SDK_INT>=30){
            val pad=ins.getInsets(WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout())
            v.setPadding(pad.left,pad.top,pad.right,pad.bottom)
        }
        ins
    }
}
fun Context.notifyText(s:String)=Toast.makeText(this,s,Toast.LENGTH_LONG).show()
fun Activity.choices(name:String,items:List<String>,index:Int,choose:(Int)->Unit){
    AlertDialog.Builder(this).setTitle(name).setSingleChoiceItems(items.toTypedArray(),index){d,i->d.dismiss();choose(i)}.show()
}
class MainActivity:Activity(){
    private val pref by lazy {getSharedPreferences("ember",MODE_PRIVATE)}
    private val worker=Executors.newSingleThreadExecutor()
    private lateinit var page:LinearLayout
    private lateinit var host:LinearLayout
    private lateinit var ambient:Ambient
    private lateinit var scroll:ScrollView
    private var tab=0
    private var current=0
    private var requested=-1
    private val catalog by lazy {StageCatalog(this)}
    private var gpu="Vulkan"
    private val title get()=library[current]
    private val libraryDir get()=applicationInfo.nativeLibraryDir ?: "/dev/null"
    private val gameDir get()=File(filesDir,title.id).apply{mkdirs()}
    private fun linked(t:Title)=pref.getString("uri-"+t.id,null)
    private fun ready(t:Title)=t.installed(libraryDir)&&linked(t)!=null&&pref.getString("sha-"+t.id,null)==t.sha
    private val music=Music()
    private var busy=false
    private val tabs get()=listOf(tr("المكتبة"),tr("الإضافات"),tr("التحكم"),tr("الرسوم"))
    private fun panel(radius:Int=22)=glass(radius,Color.argb(120+pref.setting(44)*22,51,39,42))
    override fun onCreate(state:Bundle?){
        super.onCreate(state)
        Language.use(this,pref.getInt("uiLanguage",0))
        val root=FrameLayout(this)
        root.layoutDirection=View.LAYOUT_DIRECTION_LTR
        ambient=Ambient(this);root.addView(ambient,MATCH,MATCH)
        host=box();root.addView(host,MATCH,MATCH)
        safeInsets(host);setContentView(root)
        current=pref.getInt("title",0).coerceIn(library.indices)
        requested=state?.getInt("requested",-1)?:-1

        tab=state?.getInt("tab")?:0
        if(pref.contains("uiLanguage"))drawPage() else welcome()
        probe()
    }
    private fun welcome(){
        host.removeAllViews()
        val root=box().apply{gravity=Gravity.CENTER;pad(23,22)}
        val panel=box().apply{background=panel(30);pad(16,18)}
        val top=box(true).apply{gravity=Gravity.CENTER}
        top.put(Glyph(this,4,orange),33,w=33);top.gap(10)
        top.put(text("EMBER",19,pearl,true).apply{letterSpacing=.16f},w=WRAP)
        panel.put(top,43)
        val covers=box(true).apply{gravity=Gravity.CENTER}
        for(t in library) covers.put(cover(t).apply{pad(2,0)},MATCH,w=0,weight=1f)
        panel.put(covers,105,14)
        panel.put(text("اختر اللغة",24,pearl,true).apply{gravity=Gravity.CENTER},top=15)
        panel.put(text("Choose language   /   言語を選択",14,muted).apply{gravity=Gravity.CENTER},top=2)
        for(i in Language.names.indices){
            panel.put(action(Language.names[i],i==0){selectLanguage(i)},55,12)
        }
        panel.put(text(portNotice().substringBefore("\n\n"),12,muted).apply{
            gravity=Gravity.CENTER;textDirection=View.TEXT_DIRECTION_LTR
        },top=13)
        root.put(panel)
        host.put(ScrollView(this).apply{isFillViewport=true;addView(root,MATCH,WRAP)},0,weight=1f)
    }
    private fun selectLanguage(i:Int){
        pref.set("uiLanguage",i)
        Language.use(this,i)
        drawPage()
    }
    private fun probe(){
        val requestedGpu=pref.setting(1)
        worker.submit{
            val text=runCatching {Native.gpuInfo(requestedGpu)}.getOrDefault("GLES")
            runOnUiThread{if(!isDestroyed){gpu=text;if(tab==3&&pref.contains("uiLanguage"))drawPage(true)}}
        }
    }
    override fun onSaveInstanceState(out:Bundle){
        out.putInt("requested",requested);out.putInt("tab",tab);super.onSaveInstanceState(out)
    }
    override fun onPause(){music.stop();super.onPause()}
    override fun onDestroy(){worker.shutdown();super.onDestroy()}
    @Deprecated("Android activity")
    override fun onBackPressed(){if(tab!=0){tab=0;drawPage()}else super.onBackPressed()}
    private fun drawPage(keep:Boolean=false){
        val y=if(keep)scroll.scrollY else 0
        ambient.apply{glow=pref.setting(42);edges=pref.setting(43);drift=pref.setting(41)>0;invalidate()}
        val side=maxOf(14,(resources.configuration.screenWidthDp-680)/2)
        host.removeAllViews()
        val area=box()
        area.setPadding(dp(side),dp(8),dp(side),dp(9))
        host.put(area,0,weight=1f)
        val head=box(true).apply {background=panel(32);pad(15,6)}
        head.put(Glyph(this,4,orange),30,w=30);head.gap(9)
        head.put(text("EMBER",17,pearl,true).apply{letterSpacing=.14f;gravity=Gravity.CENTER_VERTICAL},w=0,weight=1f)
        head.put(text(Language.codes[Language.current]+"  ▾",13,orange,true).apply{
            gravity=Gravity.CENTER;contentDescription=lang("لغة التطبيق","App language","表示言語")
            setOnClickListener{choices("اللغة  ·  Language  ·  言語",Language.names,Language.current){selectLanguage(it)}}
        },40,w=56)
        head.gap(10)
        head.put(text("i",16,orange,true).apply {
            gravity=Gravity.CENTER;background=glass(24,col("65323738"))
            contentDescription=tr("معلومات المشروع")
            setOnClickListener{info()}
        },34,w=34)
        area.put(head,54)
        page=box()
        scroll=ScrollView(this).apply {isVerticalScrollBarEnabled=false;addView(page,MATCH,WRAP)}
        area.put(scroll,0,4,weight=1f)
        val nav=box(true).apply{background=panel(32);pad(6,5)}
        for(i in (if(Language.current==0)3 downTo 0 else 0..3)){
            val selected=i==tab
            val item=box().apply{
                gravity=Gravity.CENTER
                if(selected)background=glass(27,col("99A3441C"),col("70FF8B43"))
                setOnClickListener{music.stop();tab=i;drawPage()}
            }
            item.put(Glyph(this,i,if(selected)orange else muted),20,w=20)
            item.put(text(tabs[i],12,if(selected)pearl else muted,true).apply{gravity=Gravity.CENTER},22,1)
            nav.put(item,MATCH,w=0,weight=1f)
        }
        area.put(nav,66,6)
        val label=when(tab){0->tr("مكتبة الألعاب");1->tr("المودات والباتشات");2->tr("أدوات التحكم");else->tr("إعدادات الرسوم")}
        val line=box(true)
        val badge=text(when(tab){0->"05   /   GCN";1->"03   /   MODS";2->"USB   +   BT";else->"0.7   /   GX"},11,orange,true).apply{letterSpacing=.13f}
        if(Language.current==0)line.put(badge,w=WRAP)
        line.put(text(label,24,pearl,true),w=0,weight=1f)
        if(Language.current!=0)line.put(badge,w=WRAP)
        page.put(line,54,5)
        when(tab){0->libraryPage();1->extras();2->controls();else->graphics()}
        page.put(Space(this),18)
        scroll.post{scroll.scrollTo(0,y)}
    }
    private fun info(){
        AlertDialog.Builder(this).setTitle("Ember  ·  0.7.0").setMessage(
            portNotice()+"\n\n"+
            lang("أندرويد 64 بت · تشغيل تجريبي من قرصك المحلي. يترجم المحرك الكود إلى ARM64 قبل بدء الجلسة. لا توجد ألعاب أو موسيقى مدمجة.","Experimental ARM64 runtime. Code is translated locally before each session. No game or music included.","ARM64 実験版。起動時に端末上で変換します。ゲームと楽曲は含まれません。")+"\n\n"+gpu+tr("\n\ngcn-recomp  ·  Zstandard\nتراخيص المصادر مرفقة بالمشروع.")
        ).setPositiveButton(tr("حسنًا"),null).setNeutralButton(tr("التراخيص")){_,_->
            val body=assets.open("NOTICE.txt").bufferedReader().use{it.readText()}
            AlertDialog.Builder(this).setTitle("Licenses").setMessage(body).setPositiveButton(tr("إغلاق"),null).show()
        }.show()
    }
    private fun libraryPage(){
        val now=title
        val play=box(true).apply{background=glass(19);pad(10,7)}
        val meta=box().apply{setOnClickListener{details()}}
        meta.put(text(now.name,14,pearl,true).apply{maxLines=1;ellipsize=android.text.TextUtils.TruncateAt.END})
        meta.put(text(now.id+"   ·   "+if(ready(now))lang("جاهز","Ready","準備完了") else if(now.sha.isEmpty())lang("قراءة فقط","Read only","読み取り専用") else "ISO / RVZ",11,muted))
        play.put(meta,w=0,weight=1f);play.gap(9)
        play.put(action(tr("ابدأ اللعب"),true){startSelected()},48,w=121)
        page.put(play,64,3)
        page.put(card(0),164,9)
        for(i in listOf(1,3)){
            val row=box(true)
            row.put(card(i),MATCH,w=0,weight=1f);row.gap(11);row.put(card(i+1),MATCH,w=0,weight=1f)
            page.put(row,222,9)
        }
        note(lang("اختر لعبة من بطاقتها. يحتاج التشغيل التجريبي إلى قرص مطابق. جرّب المراحل دون قرص من الإضافات.","Select a card, then Play with a matching disc. Stage previews work without a disc under Add-ons.","カードを選び、対応するディスクでプレイ。追加機能からディスクなしでステージを確認できます。"))
    }
    // Small, unmodified box scans. Use the full region-specific disc ID.
    private val boxArt=mutableMapOf<String,Bitmap>()
    private fun cover(t:Title)=ImageView(this).apply{
        val bitmap=boxArt.getOrPut(t.id){
            assets.open("covers/"+t.id+".png").use{checkNotNull(BitmapFactory.decodeStream(it))}
        }
        setImageBitmap(bitmap)
        scaleType=ImageView.ScaleType.FIT_CENTER
        contentDescription=t.name+" · "+t.id
        tag="cover-"+t.id
    }
    private fun card(i:Int):View{
        val t=library[i]
        val hero=i==0
        val root=box(hero).apply{
            background=if(i==current)glass(22,col("A7442421"),orange) else panel()
            pad(if(hero)16 else 9,10)
            setOnClickListener{current=i;pref.set("title",i);drawPage(true);details()}
        }
        val info=box().apply{gravity=if(hero)Gravity.CENTER_VERTICAL else Gravity.CENTER}
        val align=if(hero)Gravity.LEFT or Gravity.CENTER_VERTICAL else Gravity.CENTER
        if(!hero)root.put(cover(t),130)
        info.put(text(t.region+"   /   "+t.vol+"     ·     "+t.id,10,orange,true).apply{
            gravity=align
            maxLines=1
            setAutoSizeTextTypeUniformWithConfiguration(8,11,1,android.util.TypedValue.COMPLEX_UNIT_SP)
        },19)
        if(hero)info.put(text("N A R U T O",11,muted,true).apply{gravity=align},20,12)
        info.put(text(t.name,if(hero)24 else 14,pearl,true).apply{
            gravity=align
            maxLines=2
            setAutoSizeTextTypeUniformWithConfiguration(10,if(hero)24 else 15,1,android.util.TypedValue.COMPLEX_UNIT_SP)
        },if(hero)42 else 34)
        val status=when{
            ready(t)->lang("جاهز","Ready","準備完了")
            linked(t)!=null->tr("قرص مرتبط")
            else->tr("ربط القرص")
        }
        info.put(text((if(linked(t)!=null)"✓  " else "＋  ")+status,12,if(ready(t))col("9FF4BE") else pearl,true).apply{
            gravity=Gravity.CENTER
            background=glass(14)
            maxLines=1
            setAutoSizeTextTypeUniformWithConfiguration(9,13,1,android.util.TypedValue.COMPLEX_UNIT_SP)
        },if(hero)33 else 27,if(hero)6 else 0,w=if(hero)113 else MATCH)
        if(hero){
            root.put(info,MATCH,w=0,weight=1f)
            root.gap(9)
            root.put(cover(t),MATCH,w=103)
        }else root.put(info,0,top=2,weight=1f)
        return root
    }
    private fun note(s:String){page.put(text(s,13,muted).apply{pad(4,4);setLineSpacing(1.5f,1.08f)},top=7)}
    private fun section(s:String){page.put(text(s,17,orange,true),top=16)}
    private fun row(a:String,b:String,fn:()->Unit){
        val v=box(true).apply{background=panel(16);pad(13,9);minimumHeight=dp(51);setOnClickListener{fn()}}
        val value=text(b,13,orange,true).apply {
            gravity=Gravity.CENTER_VERTICAL or (if(Language.current==0)Gravity.LEFT else Gravity.RIGHT)
        }
        if(Language.current==0)v.put(value,w=0,weight=1f)
        val title=text(a,14,pearl,true)
        if(a==fogTitle&&Language.current!=1){
            val names=box()
            names.put(title);names.put(text("Disable Fog",12,muted))
            v.put(names,w=0,weight=1.22f)
        }else v.put(title,w=0,weight=1.22f)
        if(Language.current!=0)v.put(value,w=0,weight=1f)
        page.put(v,top=6)
    }
    private fun toggle(key:String,a:String,default:Int=0){
        val value=pref.getInt(key,default)
        row(a,if(value==1)tr("●   مفعّل") else tr("○   متوقف")){pref.set(key,1-value);drawPage(true)}
    }
    private fun startSelected(){
        if(busy)return notifyText(tr("انتظر انتهاء المعالجة"))
        if(ready(title)){launch(false);return}
        if(linked(title)==null&&title.sha.isNotEmpty()){pick(true);return}
        details()
    }
    private fun details(){
        val t=title
        val state=when{
            t.sha.isEmpty()->lang("يمكن قراءة ملفات هذه النسخة. جداول التشغيل اليابانية للجزء الأول غير متوفرة.","Disc browsing only. No launch profile for the first Japanese release.","日本版の第1作はディスクの読み取りのみに対応しています。")
            linked(t)==null->tr("اختر قرصًا محليًا بصيغة ISO أو RVZ.")
            pref.getString("sha-"+t.id,"")!=t.sha->tr("إصدار main.dol لا يطابق المراجعة المدعومة.")
            !t.installed(libraryDir)->lang("تعذّر العثور على محرّك ARM64.","ARM64 runtime unavailable.","ARM64 ランタイムがありません。")
            else->lang("القرص مطابق. سيجهّز المحرك كود ARM64 محليًا. التشغيل تجريبي.","Disc matched. Local ARM64 compilation is experimental.","ディスクを確認しました。端末上での ARM64 変換は実験的です。")
        }
        val status=pref.getString("format-"+t.id,"")
        val b=AlertDialog.Builder(this).setTitle("Naruto · "+t.name)
            .setMessage(t.id+"   "+status+"\n\n"+state)
            .setNegativeButton(if(linked(t)==null)tr("ربط القرص") else tr("تغيير القرص")){_,_->pick()}
            .setNeutralButton(tr("الإضافات")){_,_->tab=1;drawPage()}
        b.setPositiveButton(tr("ابدأ اللعب")){_,_->if(ready(t))launch(false) else pick(true)}
        b.show().getButton(AlertDialog.BUTTON_POSITIVE).isEnabled=t.sha.isNotEmpty()
    }
    private fun unlink(t:Title){
        val old=linked(t)
        pref.edit().remove("uri-"+t.id).remove("format-"+t.id).remove("sha-"+t.id).remove("stages-"+t.id).remove("stage-"+t.id).apply{for(i in 1..3)remove("route-${t.id}-$i");if(old!=null)remove("arena04-"+t.id)}.apply()
        if(old!=null)runCatching{contentResolver.releasePersistableUriPermission(Uri.parse(old),Intent.FLAG_GRANT_READ_URI_PERMISSION)}
    }
    private fun pick(playAfter:Boolean=false){
        if(busy)return notifyText(tr("انتظر انتهاء المعالجة"))
        requested=current
        startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply{
            type="*/*";addCategory(Intent.CATEGORY_OPENABLE)
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION)
        },if(playAfter)73 else 71)
    }
    override fun onActivityResult(code:Int,result:Int,data:Intent?){
        super.onActivityResult(code,result,data)
        if(code==74&&result==RESULT_OK){data?.data?.let{importGpu(it)};return}
        if(code==75&&result==RESULT_OK){
            val reason=data?.getStringExtra("error")?:return
            val msg=when(reason){
                "FLASH"->lang("توقّف العرض بسبب تكرار الوميض. لا تواصل اللعب إذا عاد الوميض.","Playback stopped after repeated flashes. Stop playing if they recur.","連続した点滅を検出して停止しました。再発時は使用を中止してください。")
                "DISPLAY"->lang("تعذّر عرض صورة مستقرة على هذا الجهاز.","No stable display surface was available.","安定した表示ができません。")
                "NO_FRAMES"->lang("لم تصل صورة مكتملة من المحرك خلال 45 ثانية.","No complete frame arrived within 45 seconds.","45 秒間フレームを受信できませんでした。")
                else->reason
            }
            AlertDialog.Builder(this).setTitle(tr("فشل التشغيل")).setMessage(msg)
                .setPositiveButton(tr("إغلاق"),null).setNeutralButton(safeName()){_,_->safeMode()}.show()
            return
        }
        if(code==72&&result==RESULT_OK&&requested in library.indices){
            current=requested
            data?.data?.let{inspectMods(it)}
            return
        }
        if((code!=71&&code!=73)||result!=RESULT_OK||requested !in library.indices)return
        val uri=data?.data?:return
        val i=requested;val t=library[i]
        background(tr("جارٍ فحص القرص…"),{
            val s=contentResolver.openFileDescriptor(uri,"r")!!.use{Native.inspect(it.fd)}
            check(!s.startsWith("!")){s.drop(1)}
            val parts=s.split('|');check(parts[0]==t.id){tr("قرص ")+parts[0]+tr(" لا يطابق ")+t.id}
            contentResolver.takePersistableUriPermission(uri,Intent.FLAG_GRANT_READ_URI_PERMISSION)
            if(linked(t)!=uri.toString())unlink(t)
            val paths=parts.getOrElse(4){""}.lineSequence().filter{it.isNotEmpty()}.toSet()
            pref.edit().putStringSet("stages-"+t.id,paths).putString("uri-"+t.id,uri.toString()).putString("sha-"+t.id,parts[3])
                .putString("format-"+t.id,parts[1]+if(parts[2]=="0")"   ·   —" else "   ·   ending.h4m").apply()
        }){current=i;pref.set("title",i);drawPage();if(code==73&&ready(t))launch(false)else details()}
    }
    private fun background(msg:String,work:()->Unit,done:()->Unit){
        if(busy)return notifyText(tr("عملية أخرى قيد التنفيذ"))
        busy=true;notifyText(msg)
        worker.submit{
            val error=runCatching{work()}.exceptionOrNull()
            runOnUiThread{busy=false;if(!isDestroyed){
                if(error!=null)notifyText(error.message?:tr("تعذّرت قراءة الملف"))else done()
            }}
        }
    }
    private fun discover(id:String):List<StageMod>{
        val entries=catalog.scan(id)
        val edit=pref.edit()
        for(i in 1..3){
            val selected=pref.getString("customStage-$id-$i",null)
            val e=catalog.resolve(entries,i,selected)
            edit.putString("resolved-$id-$i",e.id)
            edit.putString("discovered-$id-$i",e.target)
        }
        edit.apply()
        return entries
    }
    private fun launch(editor:Boolean,testing:Boolean=false,preview:Int=0){
        val t=title
        discover(t.id)
        val g=pref.gameSettings(t.id,gpu,libraryDir)
        if(!editor&&!testing&&preview==0&&pref.requestedArena(t.id)!=0&&g[45]==0)
            notifyText(lang("ملف الحلبة غير محدد. ستبقى الساحات الأصلية.","No stage file matched. Original arenas retained.","対象のファイルがないため元のステージを使用します。"))
        syncMods()
        if(!editor&&!testing&&preview==0&&pref.getInt("driverMode",0)==2&&g[52]!=2)
            notifyText(lang("التعريف المستورد غير متوافق أو الشادر مغلق. سيُستخدم النظام.","Driver not compatible or effects off. Using system graphics.","互換性がないか効果がオフのため標準描画を使用します。"))
        startActivityForResult(Intent(this,PlayActivity::class.java).apply{
            putExtra("wanted",pref.requestedArena(t.id))
            putExtra("chosenStage",pref.getString("resolved-"+t.id+"-"+g[45],null))
            val tune=pref.tuning()
            putExtra("speedLimit",tune.speed);putExtra("pitch",tune.pitch)
            putExtra("stageCuts",tune.mask);putExtra("scaleLevel",tune.level)
            putExtra(fogKey,pref.getInt(fogKey,0)==1)
            putExtra("ratio",pref.getInt("ratio",0));putExtra("wide",pref.getInt("wide",0))
            putExtra("scale",pref.getInt("scale",1));putExtra("custom",pref.getInt("custom",50))
            putExtra("touchMode",pref.touchMode())
            putExtra("driverSha",pref.getString("driverSha",null))
            putExtra("uiLanguage",Language.current);putExtra("edit",editor);putExtra("test",testing);putExtra("id",t.id)
            putExtra("preview",preview);putExtra("uri",linked(t));putExtra("config",g);putExtra("controls",pref.controls())
        },75)
    }
    private fun syncMods(){
        val dir=File(gameDir,"mods").apply{mkdirs()}
        val g=pref.gameSettings(title.id,gpu,libraryDir)
        val doc=org.json.JSONObject(assets.open("mods/mod.json").bufferedReader().use {it.readText()})
        doc.put("stage",pref.arenaPath(title.id,g[45]).orEmpty())
        if(g[45]!=0){
            doc.put("stageSlot",g[45])
            doc.put("discSlot",arenaNumber(doc.getString("stage")))
        }
        val list=doc.getJSONArray("mods")
        for(i in 0..2){
            val m=list.getJSONObject(i)
            m.put("enabled",g[45]==i+1)
            val filename=m.getString("pak")
            val pak=File(dir,filename)
            if(!pak.exists())assets.open("mods/"+filename).use{stream->pak.outputStream().use{stream.copyTo(it)}}
        }
        fun write(name:String,data:String){
            val f=File(dir,"$name.part");f.writeText(data);check(f.renameTo(File(dir,name)))
        }
        write("mod.json",doc.toString(2))
        val names=listOf("Phone_Speed_Boost","Reduce_Chr_Shadows","Reduce_Stg_Shadows","Locked_FPS_Unlocker")
        val fps=pref.getInt("fps",6)
        val ini=buildString{
            for(i in names.indices){
                appendLine("["+names[i]+"]")
                appendLine("enabled="+(if(i<3)g[46+i]!=0 else fps!=0))
                if(i==3)appendLine("target_fps="+if(fps==0)30 else g[49])
                appendLine()
            }
        }
        write("patches.ini",ini)
    }
    private fun inspectMods(candidate:Uri?=null){
        val t=title
        val source=linked(t)
        if(busy)return notifyText(tr("انتظر اكتمال العملية"))
        syncMods()
        val dir=File(gameDir,"mods")
        val selection=pref.activeArena(t.id)
        val files=listOf("","Stage_Day_Grid.pak","Stage_Night_Grid.pak","Stage_GC_YellowSky.pak")
        var values=listOf<String>()
        background(tr("جارٍ فحص الحزم والباتشات…"),{
            val input=if(candidate==null)dir else java.nio.file.Files.createTempDirectory(cacheDir.toPath(),"pack").toFile()
            try{
                if(candidate!=null){
                    check(selection in 1..3&&source!=null){tr("اختر مودًا واربط القرص أولًا")}
                    for(f in listOf("mod.json","patches.ini"))File(dir,f).copyTo(File(input,f))
                    val tmp=File(input,files[selection])
                    contentResolver.openInputStream(candidate)!!.use{stream->
                        tmp.outputStream().use{out->
                            val buf=ByteArray(65536);var count=0L
                            while(true){
                                val n=stream.read(buf);if(n<0)break
                                count+=n;check(count<=2147483648L){tr("تجاوز حجم الحزمة 2 GiB")}
                                out.write(buf,0,n)
                            }
                        }
                    }
                }
                fun verify(fd:Int)=Native.verifyMods(fd,t.id,input.path,libraryDir)
                val report=if(source==null)verify(-1) else contentResolver.openFileDescriptor(Uri.parse(source),"r")!!.use{verify(it.fd)}
                check(!report.startsWith('!')){report.drop(1)}
                values=report.split('|')
                if(candidate!=null){
                    check(values[0].toInt()==selection&&values[2].toInt()>0){tr("لم تتضمن الحزمة بدائل مرحلة مطابقة")}
                    check(File(input,files[selection]).renameTo(File(dir,files[selection]))){tr("تعذّر حفظ الحزمة")}
                }
            }finally{if(candidate!=null)input.deleteRecursively()}
        }){
            val result=listOf(
                tr(mods[values[0].toInt()]),
                if(source==null)tr("لا يوجد قرص مرتبط") else tr("ملفات مراحل FPK على القرص  •  ")+values[1],
                tr("البدائل المطابقة  •  ")+values[2],
                if(values[2]!="0")"FPK  ✓" else "Floor "+(if(values[6].toInt() and 1!=0)"✓" else "—")+"    Sky "+(if(values[6].toInt() and 2!=0)"✓" else "—"),
                tr("الباتشات المحمّلة للفحص  •  ")+values[5],
                "FPS  "+values[3]+"    /    Δt  "+values[4],
                if(File(dir,"Wind.trk").isFile)"Wind.trk  ✓" else tr("الصوت غير مستخرج")
            )
            AlertDialog.Builder(this).setTitle(tr("نتيجة الفحص  ·  ")+t.id).setMessage(result.joinToString("\n")).setPositiveButton(tr("تم"),null).show()
        }
    }
    private fun extras(){
        val t=title;val dir=gameDir;val track=File(dir,"mods/Wind.trk")
        row(t.name,t.id+"  ▾"){
            choices(tr("اللعبة"),library.map{it.name+" · "+it.region},current){
                current=it;pref.set("title",it);music.stop();drawPage()
            }
        }
        val found=discover(t.id)
        section(lang("المودات  /  الحلبات","Mods  /  Stages","MOD  /  ステージ"))
        stageModRow()
        val key="arena04-"+t.id
        val selected=pref.requestedArena(t.id)
        val active=pref.activeArena(t.id)
        note(lang("اختر مودًا واحدًا لحلبته فقط. اضغط عليه مجددًا لاستعادة الأصل.","Each mod changes its own arena only. Tap the selected mod to disable it.","選んだステージだけ変更します。再度タップすると解除されます。"))
        for(i in 1..3){
            val on=active==i
            val chosen=selected==i
            val r=box(true).apply{
                pad(9,9);background=if(chosen)glass(21,col("B06C331E"),orange)else panel()
                setOnClickListener{if(!busy){pref.edit().remove("customStage-"+t.id+"-"+i).putInt(key,if(chosen)0 else i).apply();discover(t.id);syncMods();drawPage(true)}}
            }
            val image=Scene(this,i).apply{background=glass(14);clipToOutline=true}
            r.put(image,76,w=100);r.gap(8)
            val caption=box()
            val header=box(true)
            header.put(text("Stage $i",12,orange,true),w=WRAP);header.gap(5)
            val entry=catalog.resolve(found,i,pref.getString("customStage-"+t.id+"-"+i,null))
            val titleText=if(entry.path!=null||Language.current==1)entry.name.substringAfter(": ") else tr(mods[i])
            header.put(text(titleText,14,pearl,true),w=0,weight=1f)
            caption.put(header)
            caption.put(text(arenaDescription(i),12,muted),top=3)
            caption.put(text(catalog.reference(i),11,muted),top=2)
            if(entry.path!=null)caption.put(text("Codex  ·  "+entry.id,11,orange))
            val state=when{
                on->lang("● مفعّل","● Enabled","● 有効")
                chosen&&linked(t)==null->lang("اربط القرص","Link disc","ディスクを選択")
                chosen->lang("عيّن ملف الحلبة","Map arena file","ステージを指定")
                else->lang("○ متوقف","○ Off","○ オフ")
            }
            caption.put(text(state+"   ·   Wind",12,if(chosen)orange else muted,true),top=3)
            r.put(caption,w=0,weight=1f);page.put(r,top=8)
        }
        for(entry in found.filter{e->e.source=="codex-stage" &&
                (e.mode==0 || e.id!=pref.getString("resolved-"+t.id+"-"+e.mode,null))}){
            row(entry.name,"Codex  ·  "+entry.id){
                if(entry.mode==0){notifyText(lang("حدّد mode من 1 إلى 3 في stage.json","Set mode 1–3 in stage.json","stage.json の mode は 1–3 です"));return@row}
                pref.edit().putString("customStage-"+t.id+"-"+entry.mode,entry.id).putInt(key,entry.mode).apply()
                discover(t.id);syncMods();drawPage(true)
            }
        }
        row(lang("استعادة الحلبات الأصلية","Disable all stage mods","すべて無効"),if(selected==0)"✓" else "○"){
            pref.set("stageCuts",0);pref.set(key,0);syncMods();drawPage(true)
        }
        if(selected!=0){
            val path=pref.arenaPath(t.id,selected)
            val choices=pref.arenaFiles(t.id,selected)
            row(lang("ملف الحلبة","Arena file","ステージファイル")+"  ·  $selected",
                path?.substringAfterLast('/')?:if(linked(t)==null)tr("ربط القرص") else lang("تعيين","Assign","選択")){
                when{
                    linked(t)==null->pick()
                    choices.isEmpty()->AlertDialog.Builder(this).setMessage(lang("لا يوجد ملف مطابق. لن تتغير أي حلبة.","No matching file. No arena will change.","一致するファイルがないため変更しません。")).setPositiveButton(tr("تغيير القرص")){_,_->pick()}.setNegativeButton(tr("إلغاء"),null).show()
                    else->choices(lang("ملف الحلبة","Arena file","ステージファイル")+" $selected",
                        listOf(tr("تلقائي"))+choices.map{it.substringAfterLast('/')},choices.indexOf(pref.getString("route-${t.id}-$selected",null))+1){
                            pref.edit().putString("route-${t.id}-$selected",choices.getOrNull(it-1)).apply()
                            syncMods();drawPage(true)
                        }
                }
            }
        }
        toggle("hideFeet",tr("إخفاء ظل الأقدام في المود"),1)
        page.put(action(lang("معاينة المراحل بدون قرص","Preview stages offline","ステージをプレビュー"),true){launch(false,preview=selected.coerceIn(1,3))},top=10)
        page.put(action(tr("فحص الحزم والباتشات على الجهاز")){inspectMods()},top=12)
        if(active!=0&&linked(t)!=null){
            row(tr("استيراد حزمة المود"),"PAK"){
                requested=current
                startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply{type="*/*";addCategory(Intent.CATEGORY_OPENABLE)},72)
            }
            row(tr("حزمة المود الحالية"),tr("استعادة الافتراضي")){
                if(!busy)AlertDialog.Builder(this).setMessage(tr("استبدال الحزمة المخصصة بحزمة البداية؟"))
                    .setNegativeButton(tr("إلغاء"),null).setPositiveButton(tr("استعادة")){_,_->
                        val f=listOf("","Stage_Day_Grid.pak","Stage_Night_Grid.pak","Stage_GC_YellowSky.pak")[selected]
                        File(dir,"mods/"+f).delete();syncMods();notifyText(tr("تمت الاستعادة"))
                    }.show()
            }
        }
        if(linked(t)!=null)row(tr("فك الربط"),t.id){
            AlertDialog.Builder(this).setMessage(tr("فك الربط")+" · "+t.name+"؟").setPositiveButton(tr("فك الربط")){_,_->music.stop();unlink(t);drawPage()}.setNegativeButton(tr("إلغاء"),null).show()
        }
        section(tr("الموسيقى  ·  Wind.trk"))
        note(lang("تُسمع Wind وحدها أثناء الحلبة المعدّلة. تُستخرج من movie/ending.h4m على قرصك عند أول تشغيل. إذا تعذّر الاستخراج تبقى الحلبة صامتة.","Only Wind plays in the modified arena. On first use the app extracts movie/ending.h4m from your disc. Missing audio leaves the arena silent.","対象ステージではディスク内の movie/ending.h4m から抽出する Wind のみ再生します。失敗時は無音になります。"))
        page.put(action(if(linked(t)==null)tr("ربط قرص اللعبة") else tr("استخراج الصوت من القرص"),true){
            val path=linked(t)
            if(path==null)pick() else {
                music.stop();syncMods()
                background(tr("جارٍ تحويل الصوت إلى TRK…"),{
                    val message=contentResolver.openFileDescriptor(Uri.parse(path),"r")!!.use{Native.track(it.fd,t.id,track.path)}
                    check(message.isEmpty()){message}
                }){notifyText(tr("حُفظ المسار الصوتي"));drawPage(true)}
            }
        },top=6)
        if(track.exists()){
            row(tr("معاينة الصوت"),tr("تشغيل / إيقاف")){music.toggle(track)}
            row(tr("حذف المسار المستخرج"),tr("حذف")){music.stop();track.delete();drawPage(true)}
        }
        section(tr("باتشات التشغيل"))
        row(tr("تسريع الهاتف"),if(pref.getInt("patch0",0)>0)tr("●  مفعّل") else tr("○  متوقف")){
            pref.set("patch0",1-pref.getInt("patch0",0));syncMods();drawPage(true)
        }
        shadowSettings()
        val caps=rates.map{if(it==0)tr("إيقاف") else "$it FPS"}
        val cap=pref.getInt("fps",6)
        row(tr("سقف الإطارات"),caps[cap]){choices(tr("سقف العرض"),caps,cap){pref.set("fps",it);syncMods();drawPage(true)}}
        note(tr("السقف لا يضمن بلوغ المعدل. يعتمد العرض على الهاتف واللعبة. تظل ساعة اللعبة الأصلية مستقلة عن معدل الشاشة."))
    }
    private fun controls(){
        row(touchLabel,touchModes[pref.touchMode()]){
            choices(touchLabel,touchModes,pref.touchMode()){pref.set("touchMode",it);drawPage(true)}
        }
        note("USB  ·  ↑ ↓ ← →    Z X A S    Q W C    Enter")
        page.put(action(tr("تعديل مواضع الأزرار وأحجامها"),true){launch(true)},top=9)
        page.put(action(tr("تجربة اللمس والكونترولر")){launch(false,true)},top=8)
        section(tr("تعيين الأزرار"))
        note(tr("وصّل يد USB أو Bluetooth. اختر إجراء ثم اضغط زرًا في يد التحكم. تُوزّع أربع أيادٍ حسب ترتيب الاستخدام."))
        labels.take(12).forEachIndexed{i,s->
            val key="key$i";val old=pref.getInt(key,defaultKeys[i])
            val button=KeyEvent.keyCodeToString(old).removePrefix("KEYCODE_").removePrefix("BUTTON_")
            val friendly=if(button.toIntOrNull()!=null)mapOf(96 to "A",97 to "B",99 to "X",100 to "Y",102 to "L1",103 to "R1",109 to "SELECT",108 to "START",21 to "D-PAD LEFT",22 to "D-PAD RIGHT",20 to "D-PAD DOWN",19 to "D-PAD UP")[old]?:button else button
            row(s,friendly){
                val dlg=AlertDialog.Builder(this).setTitle(tr("تعيين ")+s).setMessage(tr("اضغط زرًا على يد التحكم")).setNegativeButton(tr("إلغاء"),null).create()
                dlg.setOnKeyListener{_,code,e->
                    if(code==KeyEvent.KEYCODE_BACK||e.action!=KeyEvent.ACTION_DOWN||(!e.isFromSource(InputDevice.SOURCE_GAMEPAD)&&!e.isFromSource(InputDevice.SOURCE_JOYSTICK)))false
                    else{
                        val other=defaultKeys.indices.firstOrNull{pref.getInt("key$it",defaultKeys[it])==code}
                        if(other!=null)pref.set("key$other",old)
                        pref.set(key,code);dlg.dismiss();drawPage(true);true
                    }
                };dlg.show()
            }
        }
        section(tr("العصي والزنادات"))
        listOf(tr("أفقي يسار"),tr("رأسي يسار"),tr("أفقي يمين"),tr("رأسي يمين"),tr("زناد يسار"),tr("زناد يمين")).forEachIndexed{i,s->
            val k="axis$i";val old=pref.getInt(k,axisDefaults[i])
            row(s,analogNames[old]){choices(s,analogNames,old){pref.set(k,it);drawPage(true)}}
        }
        val values=(0..6).map{(it*5).toString()+"%"}
        val index=pref.getInt("dead",15)/5
        row(tr("المنطقة الميتة"),values[index]){choices(tr("المنطقة الميتة"),values,index){pref.set("dead",it*5);drawPage(true)}}
        page.put(action(tr("استعادة تعيينات اليد")){pref.edit().apply{
            for(i in 0..11)remove("key$i");for(i in 0..5)remove("axis$i");remove("dead")
        }.apply();drawPage(true)},top=10)
    }
    private fun shadowSettings(){
        for(i in 1..2){
            val name=if(i==1)lang("ظلال الشخصيات","Character shadows","キャラクターの影") else lang("ظلال المرحلة","Stage shadows","ステージの影")
            val v=pref.getInt("patch$i",0).coerceIn(0,2)
            row(name,if(pref.getInt("heavy",1)==0)tr("إيقاف")+" · "+heavyLabel() else shadowModes[v]){
                choices(name,shadowModes,v){pref.edit().putInt("patch$i",it).remove("preset").apply();syncMods();drawPage(true)}
            }
        }
        note(lang("يُخفى ظل الأقدام عند التعرّف عليه في الحلبة المعدلة. قد تبقى الظلال المدمجة في الخامة.","Foot shadows are hidden on recognized mod floors. Baked shadows can remain.","追加機能で割り当てた影に適用します。焼き込みの影は残ります。"))
    }
    private fun safeName()=lang("وضع العرض الآمن","Safe display","安定表示")
    private fun safeMode(){
        pref.safeDisplay();syncMods();probe();drawPage(true)
        notifyText(lang("تعريف النظام · دقة أصلية · 30 FPS · بدون مؤثرات إضافية","System graphics · 1× · 30 FPS · No extra effects","標準描画 · 1× · 30 FPS · 追加効果なし"))
    }
    private val driverTarget get()=File(filesDir,"gpu/selected.so")
    private fun importGpu(uri:Uri){
        val family=gpuFamily(gpu,phoneChip())
        var pending:DriverFiles.Candidate?=null
        background(lang("فحص حزمة التعريف…","Checking driver package…","ドライバーを確認中…"),{
            pending=contentResolver.openInputStream(uri)!!.use{DriverFiles.read(it,File(cacheDir,"driver"),family)}
        }){
            val candidate=pending!!
            val dlg=AlertDialog.Builder(this).setTitle(candidate.label)
                .setMessage(lang("استورد من مصدر تثق به فقط. ستُختبر المكتبة في عملية معزولة عند اللعب، لمعالجة الخامات فقط. لا يتغيّر تعريف الهاتف.","Use trusted sources only. A separate isolated process tests the library on launch for texture filtering only. No system driver is replaced.","信頼できる提供元のみ使用してください。起動時に分離プロセスでテクスチャ用の動作確認を行います。端末のドライバーは変更しません。")+"\n\nSHA-256\n"+candidate.digest)
                .setNegativeButton(tr("إلغاء"),null)
                .setPositiveButton(lang("استيراد وتفعيل","Import and enable","読み込んで有効化")){_,_->
                    driverTarget.parentFile?.mkdirs()
                    if(candidate.file.renameTo(driverTarget)){
                        pref.edit().putString("driverSha",candidate.digest).putString("driverLabel",candidate.label)
                            .putInt("driverFamily",candidate.family).putInt("driverMode",2).putInt("g1",0)
                            .putInt("quality",maxOf(0,pref.quality())).apply()
                        drawPage(true)
                    }else notifyText(tr("تعذّرت قراءة الملف"))
                }.create()
            dlg.setOnDismissListener{candidate.file.delete()};dlg.show()
        }
    }
    private fun stageModRow(){
        val tune=pref.tuning()
        row(cutsTitle,tune.summary){chooseCuts(tune.mask){pref.set("stageCuts",it);drawPage(true)}}
    }
    private fun graphics(){
        val family=gpuFamily(gpu,phoneChip())
        val chip=listOf("","System","Adreno · Turnip","Xclipse · RADV","Mali · System")[family]
        note("$gpu   ·   $chip")
        val fps=rates[pref.getInt("fps",6).coerceIn(rates.indices)]
        val at=profiles.indexOfFirst{it.targetFps==fps}
        row("Frame Boost",fpsLabels.getOrNull(at)?:if(fps>0)"$fps FPS" else "Auto"){
            choices("Frame Boost",fpsLabels,at){pref.set("fps",rates.indexOf(profiles[it].targetFps));syncMods();drawPage(true)}
        }
        note(timingNote)
        fun select(label:String,key:String,items:List<String>){
            val idx=pref.getInt(key,if(key=="scale")1 else 0).coerceIn(items.indices)
            row(label,items[idx]){choices(label,items,idx){pref.set(key,it);drawPage(true)}}
        }
        select("Aspect Ratio","ratio",ratios)
        row("Widescreen Hack",tr(binary[pref.getInt("wide",0)])){
            if(pref.getInt("wide",0)==1){pref.set("wide",0);drawPage(true)}
            else AlertDialog.Builder(this).setTitle("Widescreen Hack").setMessage(catalog.warning)
                .setNegativeButton(tr("إلغاء"),null).setPositiveButton(tr("تشغيل")){_,_->pref.set("wide",1);drawPage(true)}.show()
        }
        val noFog=pref.getInt(fogKey,0)==1
        row(fogTitle,tr(binary[if(noFog)1 else 0])){
            if(noFog){pref.set(fogKey,0);drawPage(true)}
            else confirmDisableFog{pref.set(fogKey,1);drawPage(true)}
        }
        val tuning=pref.tuning()
        row(speedTitle,speedText(tuning.speed)){chooseSpeed(tuning.speed){pref.set("speedLimit",it);drawPage(true)}}
        toggle("pitch",pitchTitle)
        stageModRow()
        select("Lossless Scaling","scale",filters)
        row(levelTitle,"${tuning.level} / 9"){chooseLevel(tuning.level){pref.set("scaleLevel",it);drawPage(true)}}
        if(pref.getInt("scale",1)==12){
            val value=pref.getInt("custom",50)
            row("Custom Shader","$value%"){choices("Sharpness",(0..10).map{"${it*10}%"},value/10){pref.set("custom",10*it);drawPage(true)}}
        }
        note(filterNote)
        if(pref.getInt("wide",0)!=0&&fps>60)note("Warning: Widescreen Hack + $fps FPS may distort UI.")
        val presetName=lang("جودة الرسوم","Graphics preset","画質プリセット")
        val current=pref.getInt("preset",-1)
        row(presetName,levels.getOrNull(current)?:lang("مخصّص","Custom","カスタム")){
            choices(presetName,levels,current){pref.preset(it);syncMods();drawPage(true)}
        }
        val title=lang("جودة الشادر","Shader quality","シェーダー品質")
        val effects=listOf(tr("إيقاف"))+levels
        row(title,effects[pref.quality()+1]){
            choices(title,effects,pref.quality()+1){pref.edit().putInt("quality",it-1).remove("preset").apply();drawPage(true)}
        }
        val detail=pref.getInt("stageDetail",0).coerceIn(0,2)
        row(stageLabel(),detailLabels[detail]){
            choices(stageLabel(),detailLabels,detail){v->
                pref.edit().putInt("stageDetail",v).remove("preset").apply();drawPage(true)
            }
        }
        toggle("heavy",heavyLabel(),1)
        note(lang("Low وUltra Low يخفّضان تفاصيل الساحة فقط. أوقف المؤثرات لإخفاء الظلال المربوطة. يمكنك التعديل أثناء اللعب.","Low and Ultra Low reduce stage detail only. Turn effects off to hide mapped shadows. Adjust during play too.","Low と Ultra Low はステージだけを軽量化します。高負荷エフェクトをオフにすると指定済みの影を非表示にします。プレイ中も変更できます。"))
        toggle("showFps",lang("إظهار FPS","Show FPS","FPS を表示"),0)
        page.put(action(safeName()){safeMode()},top=8)
        note(lang("يعيد العرض الآمن الدقة الأصلية وتعريف النظام ويحد العرض عند 30 FPS.","Safe display restores 1× and the system driver with a 30 FPS cap.","安定表示は標準ドライバー、1×、30 FPS を設定します。"))
        section(lang("تعريف الرسومات","GPU driver","GPU ドライバー"))
        note(lang("عرض اللعبة عبر OpenGL ES. فلتر Vulkan اختياري ومدمج مع النظام عند دعمه. لا يلزم تنزيل تطبيق. يمكن استخدام مودات الخامات مع أي اختيار.",
        "OpenGL ES draws the game. Vulkan filtering is optional and uses phone support. No app to install. Stage mods work with any selection.",
        "描画は OpenGL ES です。Vulkan は端末対応時の任意フィルターです。別アプリは不要で、どの選択でも素材を変更できます。"))
        val driver=lang("تعريف الخامات","Texture driver","テクスチャ処理")
        val modes=listOf("System · GLES","System · Vulkan")+if(driverTarget.isFile)listOf(lang("مستورد · Vulkan","Imported · Vulkan","外部 · Vulkan"))else emptyList()
        val mode=pref.getInt("driverMode",0).takeIf{it in modes.indices}?:0
        row(driver,modes[mode]){
            choices(driver,modes,mode){
                pref.edit().putInt("driverMode",it).apply{if(it>0&&pref.quality()<0){putInt("quality",1);remove("preset")}}.apply()
                drawPage(true)
            }
        }
        page.put(action(lang("استيراد تعريف GPU","Import GPU driver","GPU ドライバーを読み込む"),true){
            if(!busy)startActivityForResult(Intent(Intent.ACTION_OPEN_DOCUMENT).apply{type="*/*";addCategory(Intent.CATEGORY_OPENABLE)},74)
        },top=8)
        note(lang("ZIP أو SO لمعالج ARM64. ‏Turnip لأدرينو وRADV لـ Xclipse عند التوافق. نوصي بتعريف النظام لـ Mali وUnisoc. يعالج Vulkan الخامات، ويعرض OpenGL ES المشهد.","ARM64 ZIP or SO. Use compatible Turnip on Adreno or RADV on Xclipse. System recommended on Mali and Unisoc. Vulkan filters textures. OpenGL ES draws the scene.","ARM64 の ZIP または SO。Adreno は Turnip、Xclipse は RADV に対応する場合があります。Mali と Unisoc は標準推奨。Vulkan はテクスチャ用、描画は OpenGL ES です。"))
        if(driverTarget.isFile){
            note(pref.getString("driverLabel","Vulkan").orEmpty()+" · "+pref.getString("driverSha","").orEmpty().take(12))
            row(lang("التعريف المستورد","Imported driver","外部ドライバー"),tr("حذف")){
                if(driverTarget.delete()){
                    pref.edit().remove("driverSha").remove("driverLabel").remove("driverFamily").remove("driverMode").apply();drawPage(true)
                }
            }
        }
        section(lang("الظلال","Shadows","影"))
        shadowSettings()
        for(i in options.indices){
            when(i){
                0->section(tr("المحرّك والمعالج"))
                10->{section(tr("معالجة ألوان الخامات"));note(tr("فعّل تطبيق تصحيح اللون في الخيار 28. يُطبّق التصحيح عند تحميل الخامات."))}
                28->section(tr("مؤثرات المراحل"))
                41->section(tr("خلفية التطبيق"))
            }
            val op=options[i]
            val available=if(i==3&&(!angleAvailable(libraryDir)||family==4))op.values.take(1) else op.values
            val value=pref.setting(i).coerceIn(available.indices)
            row(tr(op.title)+"  ·  "+(i+1),tr(op.values[value])){
                choices(tr(op.title),available.map{tr(it)},value){chosen->
                    if(i==1&&chosen>1&&chosen!=family)notifyText(lang("الاختيار لا يطابق المعالج.","GPU profile mismatch.","GPU が一致しません。"))
                    else {
                        pref.edit().putInt(if(i==9)"hideFeet" else "g$i",chosen).apply{if(i<=8)remove("preset")}.apply()
                        if(i==1)probe()
                        drawPage(true)
                    }
                }
            }
        }
        page.put(action(tr("استعادة إعدادات الرسوم")){pref.edit().apply{options.indices.forEach{remove("g$it")};listOf("speedLimit","pitch","stageCuts","scaleLevel",fogKey,"ratio","wide","scale","custom","fps","hideFeet","preset","quality","patch1","patch2","driverMode","showFps","stageDetail","heavy").forEach{remove(it)}}.apply();probe();drawPage(true)},top=10)
    }
}
