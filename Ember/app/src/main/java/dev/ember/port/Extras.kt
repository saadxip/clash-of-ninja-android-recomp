package dev.ember.port

import android.app.Activity
import android.app.AlertDialog
import android.content.Context

const val fogKey="disableFog"
val fogTitle get()=lang("تعطيل الضباب","Disable Fog","霧を無効化")
fun Activity.confirmDisableFog(accept:()->Unit){
    val warning=lang(
        "تؤدي إزالة الضباب إلى إظهار تفاصيل الأجسام البعيدة بوضوح أكبر. قد تتعطل الرسوم في بعض الألعاب التي تعتمد على محاكاة الضباب بدقة.",
        StageCatalog(this).bundle.getJSONObject("graphics").getString("disable_fog_warning"),
        "霧を取り除くと遠くの物体がはっきり見えます。霧の正確な再現が必要なゲームでは、表示に不具合が生じることがあります。")
    AlertDialog.Builder(this).setTitle(fogTitle).setMessage(warning)
        .setNegativeButton(tr("إلغاء"),null)
        .setPositiveButton(tr("تشغيل")){_,_->accept()}.show()
}

fun Context.portNotice():String{
    val source=assets.open("DISCLAIMER.txt").bufferedReader().use{it.readText().trim()}
    val credits=source.substringBefore("\n\n")+"\n\n"
    return lang(
        credits+"إخلاء المسؤولية\nلا أملك اللعبة. هذا بورت غير رسمي من إعداد أحد المعجبين. استخدم نسخة اللعبة الخاصة بك. لا يتضمن التطبيق ألعابًا أو موسيقى.\n\nحقوق النشر\nجميع حقوق الألعاب الأصلية والشخصيات والرسومات والموسيقى والعلامات التجارية تعود إلى أصحابها. المشروع مستقل ولم يعتمدْه أصحاب الحقوق.",
        source,
        credits+"免責事項\nゲームの権利は所有していません。これはファンによる非公式の移植です。ゲームや楽曲は含まれていません。ご自身のディスクをご使用ください。\n\n著作権\n原作ゲーム、キャラクター、画像、楽曲、商標の権利は各権利者に帰属します。権利者とは無関係であり、公認されていません。")
}
