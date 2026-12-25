package dev.ember.port

import android.content.Context
import android.graphics.*
import android.view.*
import android.animation.ValueAnimator
import android.os.SystemClock
import java.nio.ByteBuffer
import java.io.DataInputStream
import kotlin.math.*
import kotlin.random.Random

/** Standalone preview of the same RGB565 sky used by the GX material hook. */
class StageView(ctx:Context,stage:Int,private val options:IntArray):View(ctx){
    private var index=stage
    var onChange:(Int)->Unit={}
    private val p=Paint(Paint.ANTI_ALIAS_FLAG or Paint.FILTER_BITMAP_FLAG)
    private val area=RectF()
    private var camera=.5f
    private var speed=0f
    private var button=0
    private var last=0L
    private var touch=0f
    private val rand=Random(338)
    private val grass=FloatArray(3600){rand.nextFloat()}
    private var sky=load()
    private fun load():Bitmap{
        DataInputStream(context.assets.open("scenes/stage$index.rgb565")).use{
            val w=it.readInt();val h=it.readInt()
            check(w in 512..4096 && h in 256..1440 && w%2==0)
            val data=ByteArray(w*h*2);it.readFully(data)
            return Bitmap.createBitmap(w,h,Bitmap.Config.RGB_565).apply{copyPixelsFromBuffer(ByteBuffer.wrap(data))}
        }
    }
    fun cycle(shift:Int){
        index=(index-1+shift+3)%3+1
        sky=load();camera=.5f;onChange(index);invalidate()
    }
    fun input(packed:Long){
        val down=packed.toInt() and 65535
        val edge=down and button.inv()
        if(edge and 256!=0)cycle(1) else if(edge and 512!=0)cycle(-1)
        button=down
        speed=when{
            down and 1!=0->-1f
            down and 2!=0->1f
            else->(((packed ushr 16) and 255)-128).toFloat()/127
        }
        invalidate()
    }
    override fun onTouchEvent(e:MotionEvent):Boolean{
        if(e.actionMasked==MotionEvent.ACTION_MOVE)camera=(camera+(touch-e.x)/width.coerceAtLeast(1)).coerceIn(0f,1f)
        touch=e.x;invalidate();return true
    }
    override fun onDraw(c:Canvas){
        val w=width.toFloat();val h=height.toFloat()
        if(w<=0||h<=0)return
        val now=SystemClock.uptimeMillis()
        val motion=ValueAnimator.areAnimatorsEnabled()
        val t=if(motion)(now%40000L)/40000f*2f*PI.toFloat() else 0f
        camera=(camera+(now-last).coerceIn(0,60)*speed*.00058f).coerceIn(0f,1f);last=now
        val horizon=h*(if(index==3).625f else .445f)
        val bw=max(w*1.18f,sky.width*h*.78f/sky.height)
        val bh=bw*sky.height/sky.width
        val l=(w-bw)*camera
        area.set(l,horizon-bh,l+bw,horizon)
        p.shader=null;p.color=Color.WHITE
        c.drawBitmap(sky,null,area,p)
        if(index!=3){
            val white=205+12*options[30]
            val front=if(index==1)Color.rgb(white,white,white) else Color.rgb(white*64/100,white*72/100,white*84/100)
            val fog=if(index==1)0xffeff1f0.toInt() else 0xff374a69.toInt()
            p.color=Color.WHITE
            p.shader=LinearGradient(0f,horizon,0f,h,fog,front,Shader.TileMode.CLAMP)
            c.drawRect(0f,horizon,w,h,p);p.shader=null
            val black=12*options[31]
            val edge=Color.argb(209,black,black,black)
            val zero=Color.argb(0,black,black,black)
            p.shader=LinearGradient(0f,horizon,0f,h,zero,edge,Shader.TileMode.CLAMP)
            p.strokeWidth=h*(options[29]+1)*.00089f
            val step=w/(options[28]*2+5)
            val offset=(.5f-camera)*step*2
            for(i in -75..75)c.drawLine(w/2+offset*.08f+step*i*.065f,horizon,w/2+offset+step*i,h,p)
            for(i in 0..10){
                val y=horizon+(h-horizon)*(i/10f).pow(2.5f)
                c.drawLine(0f,y,w,y,p)
            }
            p.shader=null
        }else{
            val light=Color.rgb(113+options[38]*9,123+options[39]*11,59)
            val shade=Color.rgb(67+options[38]*9,83+options[39]*11,38)
            p.shader=LinearGradient(0f,horizon,0f,h,light,shade,Shader.TileMode.CLAMP)
            p.color=Color.WHITE;c.drawRect(0f,horizon,w,h,p);p.shader=null
            for(i in 0 until 350+options[40]*88){
                val z=grass[i*3];val x=grass[i*3+1]*w;val y=horizon+z*(h-horizon)*1.08f
                val a=h*(.003f+.011f*z)*(.55f+grass[i*3+2]*.77f)
                p.color=if(i%3==0)0xff698236.toInt() else if(i%3==1)0xffc8b449.toInt() else 0xffd6c26b.toInt()
                p.strokeWidth=h*(.0012f+.002f*z)
                val lean=.53f+.39f*sin(t*8+x*.018f)
                c.drawLine(x,y,x+a*lean,y-a,p)
                c.drawLine(x,y,x+a*(lean-.65f),y-a*.82f,p)
            }
            p.color=Color.argb(155,255,207+options[37]*12,121);p.strokeWidth=h*(1+options[36])*.0007f
            for(i in 0..5){
                val x=((grass[i]+t*(1+i%3)/(2*PI)).toFloat()%1f)*w*1.25f-w*.24f
                val y=h*(.28f+.053f*i)
                for(k in 0..22){
                    val angle=t*4+k*.14f+i
                    val m=h*.006f*(1+options[35])
                    c.drawLine(x+w*.01f*k,y+m*sin(angle),x+w*.01f*(k+1),y+m*sin(angle+.14f),p)
                }
            }
        }
        p.color=if(index==1)0xdffff1ed.toInt() else 0xde657121.toInt()
        if(index==3)for(i in 0..24){
            val x=((grass[2*i]+t*(1+i%2)/(2*PI)).toFloat()%1f)*w
            val y=((grass[2*i+1]+t/(2*PI)).toFloat()%1f)*h
            c.drawCircle(x,if(index==2)h-y else y,h*(.001f+.0035f*grass[i+60]),p)
        }
        if(isShown() && windowVisibility==VISIBLE && (motion||speed!=0f))postInvalidateDelayed(33)
    }
}
