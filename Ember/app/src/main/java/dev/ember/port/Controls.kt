package dev.ember.port

import android.content.Context
import android.content.SharedPreferences
import android.graphics.*
import android.os.Bundle
import android.view.*
import kotlin.math.*

val labels=listOf("A","B","X","Y","L","R","Z","START","◀","▶","▼","▲","L•","C")
val bits=intArrayOf(256,512,1024,2048,64,32,16,4096,1,2,4,8)
val defaultKeys=intArrayOf(96,97,99,100,102,103,109,108,21,22,20,19)
val analogNames=listOf("X","Y","Z","RZ","RX","RY","LT","RT","BRAKE","GAS")
val axes=intArrayOf(0,1,11,14,12,13,17,18,23,22)
val axisDefaults=intArrayOf(0,1,2,3,6,7)
fun SharedPreferences.controls():Bundle=Bundle().apply {
    putIntArray("map",IntArray(12){this@controls.getInt("key$it",defaultKeys[it])})
    putIntArray("axes",IntArray(6){this@controls.getInt("axis$it",axisDefaults[it])})
    putFloat("dead",this@controls.getInt("dead",15)*.01f)
    putInt("enabled",this@controls.getInt("touch",1))
}
private fun pack(bits:Int,axes:FloatArray):Long {
    var state=bits.toLong()
    for(i in 0..5){
        val value=if(i<4)128+127*axes[i]*(if(i%2==1)-1 else 1) else 255*axes[i]
        state=state or (value.roundToInt().coerceIn(0,255).toLong() shl (16+i*8))
    }
    return state
}
class Router(bundle:Bundle,val send:(Int,Long)->Unit){
    private val map=bundle.getIntArray("map")!!
    private val which=bundle.getIntArray("axes")!!
    private val dead=bundle.getFloat("dead")
    private val devices=mutableMapOf<Int,Int>()
    private val button=IntArray(4)
    private val hat=IntArray(4)
    private val sticks=Array(4){FloatArray(6)}
    private var touchBits=0
    private var touchAxes=FloatArray(6)
    fun slot(id:Int)=devices[id]?:((0..3).firstOrNull{it !in devices.values}?.also { devices[id]=it }?:-1)
    fun clear(id:Int){devices.remove(id)?.let { p->button[p]=0;hat[p]=0;sticks[p].fill(0f);if(p==0)flush(p) else send(p,0L) }}
    fun release(){
        devices.keys.toList().forEach{clear(it)}
        touch(0,FloatArray(6))
    }
    fun touch(b:Int,a:FloatArray){touchBits=b;touchAxes=a;flush(0)}
    private fun flush(p:Int){
        val a=sticks[p].copyOf()
        if(p==0)for(i in a.indices)if(abs(touchAxes[i])>abs(a[i]))a[i]=touchAxes[i]
        var b=button[p] or hat[p] or (if(p==0)touchBits else 0)
        for(i in 4..5){if(a[i]>.72)b=b or bits[i];if(b and bits[i]!=0)a[i]=1f}
        send(p,pack(b,a))
    }
    fun key(e:KeyEvent):Boolean{
        val keyboard=e.isFromSource(InputDevice.SOURCE_KEYBOARD)&&externalInput(e.device)
        if(e.keyCode==KeyEvent.KEYCODE_BACK||!keyboard&&(!e.isFromSource(InputDevice.SOURCE_GAMEPAD)&&!e.isFromSource(InputDevice.SOURCE_JOYSTICK)&&!e.isFromSource(InputDevice.SOURCE_DPAD)))return false
        val i=if(keyboard&& !e.isFromSource(InputDevice.SOURCE_GAMEPAD))
            intArrayOf(54,52,29,47,45,51,31,66,21,22,20,19).indexOf(e.keyCode)
            else map.indexOf(e.keyCode);if(i<0)return false
        val p=slot(e.deviceId);if(p<0)return false
        button[p]=if(e.action==KeyEvent.ACTION_DOWN)button[p] or bits[i] else button[p] and bits[i].inv()
        flush(p);return true
    }
    fun move(e:MotionEvent):Boolean{
        if(!e.isFromSource(InputDevice.SOURCE_JOYSTICK))return false
        val p=slot(e.deviceId);if(p<0)return false
        for(i in 0..5){
            val a=axes[which[i]]
            val flat=max(dead,e.device?.getMotionRange(a,e.source)?.flat?:0f).coerceAtMost(.85f)
            val v=e.getAxisValue(a)
            sticks[p][i]=sign(v)*((abs(v)-flat)/(1-flat)).coerceIn(0f,1f)
        }
        val x=e.getAxisValue(MotionEvent.AXIS_HAT_X);val y=e.getAxisValue(MotionEvent.AXIS_HAT_Y)
        hat[p]=(if(x<-.5)1 else if(x>.5)2 else 0) or (if(y<-.5)8 else if(y>.5)4 else 0)
        flush(p);return true
    }
}
class PadView(ctx:Context,val router:Router,val editing:Boolean,private val prefs:SharedPreferences):View(ctx){
    private val p=Paint(Paint.ANTI_ALIAS_FLAG)
    private val x=floatArrayOf(.909f,.822f,.937f,.835f,.09f,.92f,.805f,.5f,.275f,.39f,.333f,.333f,.134f,.696f)
    private val y=floatArrayOf(.70f,.807f,.465f,.54f,.236f,.236f,.236f,.86f,.687f,.687f,.815f,.56f,.66f,.757f)
    private val owners=mutableMapOf<Int,Int>()
    private val axis=FloatArray(6)
    var selected=0
    var onSelect:(Int)->Unit={}
    var pressed=0
    private fun radius(i:Int)=min(height*.068f,context.dp(31).toFloat())*(when(i){12,13->1.72f;0->1.2f;7->1.10f;else->1f})*prefs.getInt("size$i",100)/100f
    private fun hidden(i:Int)=prefs.getInt("hide$i",0)>0
    private fun cx(i:Int)=prefs.getFloat("x$i",x[i])*width
    private fun cy(i:Int)=prefs.getFloat("y$i",y[i])*height
    override fun onDraw(c:Canvas){
        for(i in labels.indices){
            if(hidden(i)&&!editing)continue
            val centerX=cx(i);val centerY=cy(i);val r=radius(i)
            val active=(editing&&selected==i)||i in owners.values||(i<bits.size&&pressed and bits[i]!=0)
            val alpha=if(hidden(i))48 else prefs.getInt("opacity$i",78)*255/100
            p.style=Paint.Style.FILL;p.color=if(active)orange else ink;p.alpha=(alpha*.78f).toInt()
            c.drawCircle(centerX,centerY,r,p)
            p.style=Paint.Style.STROKE;p.strokeWidth=context.dp(2).toFloat();p.color=if(active)orange else pearl;p.alpha=alpha
            c.drawCircle(centerX,centerY,r,p)
            p.style=Paint.Style.FILL
            if(i>=12){
                val a=(i-12)*2;p.alpha=alpha/2
                c.drawCircle(centerX+axis[a]*r*.58f,centerY+axis[a+1]*r*.58f,r*.41f,p)
            }
            p.textSize=r*(if(i==7).43f else if(i>=12).38f else .72f);p.textAlign=Paint.Align.CENTER
            p.typeface=Typeface.DEFAULT_BOLD;p.alpha=alpha
            c.drawText(labels[i],centerX,centerY-(p.ascent()+p.descent())/2,p)
        }
    }
    override fun onTouchEvent(e:MotionEvent):Boolean{
        val a=e.actionMasked;val k=e.actionIndex;val pointer=e.getPointerId(k)
        if(a==MotionEvent.ACTION_DOWN||a==MotionEvent.ACTION_POINTER_DOWN){
            val hit=labels.indices.filter{editing||!hidden(it)}.minByOrNull{hypot(cx(it)-e.getX(k),cy(it)-e.getY(k))/radius(it)}?:return true
            if(hypot(cx(hit)-e.getX(k),cy(hit)-e.getY(k))<radius(hit)*1.18f){
                owners[pointer]=hit
                if(editing){selected=hit;onSelect(hit)}
            }
        }
        if(a==MotionEvent.ACTION_CANCEL||a==MotionEvent.ACTION_UP)owners.clear()
        if(a==MotionEvent.ACTION_POINTER_UP)owners.remove(pointer)
        var b=0;axis.fill(0f)
        for((pid,i) in owners){
            val index=e.findPointerIndex(pid);if(index<0)continue
            val px=e.getX(index);val py=e.getY(index)
            val r=radius(i)
            if(editing){
                if(a==MotionEvent.ACTION_MOVE){
                    val dx=min(.42f,r/width);val dy=min(.4f,r/height)
                    prefs.edit().putFloat("x$i",(px/width).coerceIn(dx,1-dx)).putFloat("y$i",(py/height).coerceIn(dy,1-dy)).apply()
                }
            }else if(i>=12){
                val d=max(r*.68f,hypot(px-cx(i),py-cy(i)))
                axis[2*(i-12)]=(px-cx(i))/d;axis[2*(i-12)+1]=(py-cy(i))/d
            }else b=b or bits[i]
        }
        if(!editing)router.touch(b,axis)
        invalidate();return true
    }
}
