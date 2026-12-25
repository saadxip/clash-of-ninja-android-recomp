package dev.ember.port

import android.app.Activity
import android.app.AlertDialog
import android.content.SharedPreferences
import android.view.Gravity
import android.view.ViewGroup
import android.widget.NumberPicker
import android.widget.ScrollView
import android.widget.CheckBox

const val speedTitle="Speed Limit (0% = Unlimited)"
val speedValues=listOf(0)+(25..200 step 5)
fun validSpeed(percent:Int)=if(percent in speedValues)percent else 100
fun speedText(v:Int)=if(v==0)lang("بلا حد","Unlimited","無制限")+"  ·  0%" else "$v%"
val pitchTitle get()=lang("تغيير طبقة الصوت مع السرعة","Change Audio Pitch with Speed","速度に合わせて音程を変更")
val limitNote get()=lang(
    "100% للسرعة الأصلية. اسحب لأعلى أو لأسفل لتغيير الحد. عند 0% تعمل اللعبة بأقصى سرعة متاحة وتبقى طبقة الصوت الأصلية.",
    "100% targets normal speed. Scroll to adjust. At 0% the game runs as fast as the device allows and pitch stays at its original setting.",
    "100% は通常速度です。上下にスクロールして調整します。0% は無制限で、音程は元のままです。")
val levelTitle get()=lang("مستوى الفلتر","Scaling Level","フィルター強度")
val cutsTitle get()=lang("تخفيف المراحل","Stage Performance Mod","ステージの軽量化")
val cutLabels get()=listOf(
    lang("خفض دقة الخامات للنصف","Half-size textures","テクスチャ解像度を半減"),
    lang("خفض إضافي للخامات الكبيرة","Further reduce large textures","大きなテクスチャをさらに縮小"),
    lang("حذف مستويات الخامات البعيدة","Remove mipmap levels","ミップマップを省略"),
    lang("إيقاف تحسين خامات الحلبة","Skip texture enhancement","テクスチャ補正を省略"),
    lang("إيقاف تصحيح ألوان المرحلة","Skip stage color grading","ステージの色調補正を省略"),
    lang("إخفاء التوهج الإضافي","Hide additive glow","加算発光を非表示"),
    lang("إخفاء الطبقات الشفافة الكبيرة","Hide layered transparency","半透明レイヤーを非表示"),
    lang("إخفاء الجزيئات الشفافة الصغيرة","Hide small translucent sprites","小さな半透明エフェクトを非表示"),
    lang("إخفاء مؤثرات الخطوط والنقاط","Hide line and point effects","線・点の効果を非表示"),
    lang("إخفاء الواجهات العمودية المنفصلة","Hide separate upright panels","独立した垂直パネルを非表示"),
    lang("إخفاء مؤثرات الانعكاس","Hide stage framebuffer effects","ステージの画面反射を非表示"),
    lang("إخفاء ظلال عناصر المرحلة","Hide scenery shadows","背景の影を非表示")
)

data class Tuning(val speed:Int=100,val pitch:Boolean=false,val mask:Int=0,val level:Int=5){
    val summary get()="${Integer.bitCount(mask)} / 12"
    fun send(){Native.tuning(speed,pitch,mask,level)}
}
fun SharedPreferences.tuning()=Tuning(validSpeed(getInt("speedLimit",100)),getInt("pitch",0)==1,
    getInt("stageCuts",0) and 4095,getInt("scaleLevel",5).coerceIn(1,9))

fun Activity.pickWheel(title:String,options:List<String>,initial:Int,reset:Int,wrap:Boolean,done:(Int)->Unit){
    val wheel=NumberPicker(this).apply{
        tag="tuning-wheel"
        minValue=0;maxValue=options.lastIndex
        displayedValues=options.toTypedArray()
        value=initial
        wrapSelectorWheel=wrap
        descendantFocusability=ViewGroup.FOCUS_BLOCK_DESCENDANTS
        contentDescription=title
    }
    val panel=box().apply{
        gravity=Gravity.CENTER
        put(wheel,144,w=WRAP)
        put(text(if(wrap)lang("اسحب لأعلى أو لأسفل · ٥ هو المستوى الأساسي","Scroll up or down · 5 is neutral","上下にスクロール · 標準は 5") else limitNote,13,muted).apply{pad(20,6)})
    }
    AlertDialog.Builder(this).setTitle(title).setView(ScrollView(this).apply{addView(panel)})
        .setPositiveButton(tr("حفظ")){_,_->done(wheel.value)}
        .setNeutralButton(options[reset]){_,_->done(reset)}
        .setNegativeButton(tr("إلغاء"),null).show()
}
fun Activity.chooseSpeed(current:Int,apply:(Int)->Unit){
    pickWheel(speedTitle,speedValues.map(::speedText),speedValues.indexOf(validSpeed(current)),speedValues.indexOf(100),false){apply(speedValues[it])}
}
fun Activity.chooseLevel(current:Int,apply:(Int)->Unit){
    pickWheel(levelTitle,(1..9).map{"$it / 9"},current.coerceIn(1,9)-1,4,true){apply(it+1)}
}
fun Activity.chooseCuts(current:Int,apply:(Int)->Unit){
    val content=box().apply{pad(16,4)}
    content.put(text(lang(
        "تسري على كل المراحل التي يتعرّف عليها المحرّك. جرّب خيارًا واحدًا كل مرة. إذا اختفى جزء من الحلبة، ألغِ الخيار.",
        "Applies to recognized stage data across arenas. Try one change at a time. Undo it if scenery disappears unexpectedly.",
        "識別できる全ステージが対象です。ひとつずつ試し、表示が崩れたら設定を戻してください。"),13,muted).apply{pad(4,8)})
    var pending=current
    cutLabels.forEachIndexed{i,label->
        val bit=1 shl i
        content.put(CheckBox(this).apply{
            text=label;tag="stage-cut-$i";minHeight=dp(48);isChecked=current and bit!=0
            setOnCheckedChangeListener{_,on->pending=if(on)pending or bit else pending and bit.inv()}
        })
    }
    AlertDialog.Builder(this).setTitle(cutsTitle+"   ·   12").setView(ScrollView(this).apply{addView(content)})
        .setPositiveButton(tr("حفظ")){_,_->apply(pending)}
        .setNeutralButton(lang("إيقاف الكل","All off","すべてオフ")){_,_->apply(0)}
        .setNegativeButton(tr("إلغاء"),null).show()
}
