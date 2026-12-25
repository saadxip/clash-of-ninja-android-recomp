package dev.ember.port

import android.content.Context
import org.json.JSONObject

// Each Android process receives its own UI language. Never change the filesystem
// encoding or the emulator-independent recompiler's number parsing locale.
object Language {
    val names=listOf("العربية","English","日本語")
    val codes=listOf("AR","EN","JA")
    var current=0
        private set
    private var catalog:JSONObject?=null
    fun use(ctx:Context,index:Int){
        if(catalog==null)catalog=JSONObject(ctx.assets.open("languages.json").bufferedReader().use{it.readText()})
        current=index.coerceIn(0,2)
    }
    fun translate(s:String):String{
        if(current==0)return s
        return catalog?.optJSONArray(s)?.optString(current-1,s)?:s
    }
}
fun tr(s:String)=Language.translate(s)
fun lang(ar:String,en:String,ja:String)=when(Language.current){1->en;2->ja;else->ar}
