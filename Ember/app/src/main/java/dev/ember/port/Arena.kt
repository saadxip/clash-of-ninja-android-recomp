package dev.ember.port

import android.content.SharedPreferences

// Match explicit names only. A sorted directory is not a stage index.
private val numbered=Regex("(?:(?:stage|stg|st|s|arena)[_-]?)?0*([123])",RegexOption.IGNORE_CASE)
private val safeName=Regex("fpack/stg/[a-zA-Z0-9_-]+\\.fpk")
fun arenaNumber(path:String):Int{
    if(!safeName.matches(path)||path.length>240)return -1
    val stem=path.substringAfterLast('/').removeSuffix(".fpk")
    if(stem.matches(Regex("00[1-8]0000")))return stem[2]-'0'
    val n=numbered.matchEntire(stem)?.groupValues?.get(1)?.toInt()
    return n?:if(stem.any{it.isDigit()})-1 else 0
}
fun SharedPreferences.requestedArena(id:String)=getInt("arena04-$id",0).takeIf{it in 1..3}?:0
fun SharedPreferences.arenaFiles(id:String,n:Int):List<String>{
    if(n !in 1..3||getString("uri-$id",null)==null)return emptyList()
    val others=(1..3).filter{it!=n}.mapNotNull{getString("route-$id-$it",null)}
    return getStringSet("stages-$id",emptySet()).orEmpty().filter{
        arenaNumber(it)==n||it.matches(Regex("fpack/stg/00[1-8]0000[.]fpk"))||(arenaNumber(it)==0&&it !in others)
    }.sorted()
}
fun SharedPreferences.arenaPath(id:String,n:Int):String?{
    val files=arenaFiles(id,n)
    val saved=getString("route-$id-$n",null)?:getString("discovered-$id-$n",null)
    return if(saved!=null)saved.takeIf{it in files} else files.singleOrNull{arenaNumber(it)==n}
}
fun SharedPreferences.activeArena(id:String):Int{
    val n=requestedArena(id)
    return if(n!=0&&arenaPath(id,n)!=null)n else 0
}
val detailLabels get()=listOf(lang("الأصلية","Original","標準"),"Low","Ultra Low")
fun heavyLabel()=lang("المؤثرات الثقيلة","Heavy effects","高負荷エフェクト")
fun stageLabel()=lang("تفاصيل الساحة","Stage detail","ステージの精細度")
fun arenaDescription(i:Int)=when(i){
    1->lang("صباح أزرق · بلاط أبيض بخطوط سوداء","Blue morning · White tiles, black grid","青い朝空・白いタイルと黒い格子")
    2->lang("ليل · بلاط أبيض بخطوط سوداء","Night · White tiles, black grid","夜空・白いタイルと黒い格子")
    else->lang("سماء صفراء · رياح وعشب قصير","Yellow sky · Wind and short grass","黄色い空・風と短い草")
}
