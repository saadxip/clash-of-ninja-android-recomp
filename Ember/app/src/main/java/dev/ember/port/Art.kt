package dev.ember.port

import android.content.Context
import android.graphics.*
import android.view.View
import android.os.SystemClock
import android.animation.ValueAnimator
import kotlin.math.*
import kotlin.random.Random

fun col(s:String)=Color.parseColor("#$s")
val orange=col("FF874C")
val pearl=col("FFF6F1")
val muted=col("D2BDC0")
val ink=col("0A0A0C")
fun Context.dp(n:Int)=(resources.displayMetrics.density*n).roundToInt()
class Ambient(ctx:Context):View(ctx){
    private val paint=Paint(Paint.DITHER_FLAG)
    private val transform=Matrix()
    private fun spot(inner:String,outer:String)=RadialGradient(0f,0f,1f,
        intArrayOf(col(inner),col(outer),col(outer) and 0xffffff),floatArrayOf(0f,.4f,1f),Shader.TileMode.CLAMP)
    private val embers=arrayOf(spot("CC4A00","8A2C00"),spot("7A0C12","4D0509"),spot("8A2C00","4D0509"))
    private val shade=RadialGradient(0f,0f,1f,intArrayOf(0,0,col("B50A0A0C")),floatArrayOf(0f,.46f,1f),Shader.TileMode.CLAMP)
    var glow=2;var edges=2;var drift=true
    override fun onDraw(canvas:Canvas){
        val motion=drift&&ValueAnimator.areAnimatorsEnabled()
        val time=if(motion)SystemClock.uptimeMillis()%64000/64000f*6.283185f else 0f
        val w=width.toFloat();val h=height.toFloat()
        canvas.drawColor(ink)
        fun light(s:Shader,x:Float,y:Float,sx:Float,sy:Float,a:Int){
            transform.setScale(sx*w,sy*h);transform.postTranslate(w*x,h*y)
            s.setLocalMatrix(transform);paint.shader=s;paint.alpha=a.coerceIn(0,255)
            canvas.drawRect(0f,0f,w,h,paint)
        }
        val power=67+glow*17+(10*sin(time*3)).toInt()
        light(embers[0],.82f+sin(time)*.23f,.14f+cos(time)*.14f,.93f,.51f,power)
        light(embers[1],.08f+cos(time)*.22f,.63f+sin(time)*.18f,.92f,.58f,power+35)
        light(embers[2],.90f+cos(time)*.15f,.92f,.68f,.38f,power-18)
        light(shade,.5f,.5f,.79f,.71f,107+35*edges)
        if(motion&&isShown()&&windowVisibility==VISIBLE)postInvalidateDelayed(48)
    }
    override fun onWindowVisibilityChanged(v:Int){super.onWindowVisibilityChanged(v);if(v==VISIBLE)invalidate()}
}

// Stage previews only. The game library uses local box scans.
class Scene(ctx:Context,private val idx:Int):View(ctx){
    private val p=Paint(Paint.ANTI_ALIAS_FLAG)
    private fun Canvas.fill(t:Int,b:Int){
        p.shader=LinearGradient(0f,0f,0f,180f,t,b,Shader.TileMode.CLAMP)
        p.alpha=255;drawRect(0f,0f,320f,180f,p);p.shader=null
    }
    private fun Canvas.stroke(x:Float,y:Float,a:Float,b:Float,w:Float,c:Int){
        p.strokeWidth=w;p.color=c;drawLine(x,y,a,b,p)
    }
    override fun onDraw(c:Canvas)=with(c){
        save()
        val rw=this@Scene.width.toFloat()
        val rh=this@Scene.height.toFloat()
        if(clipToOutline){
            val radius=context.dp(14).toFloat()
            clipPath(Path().apply{addRoundRect(0f,0f,rw,rh,radius,radius,Path.Direction.CW)})
        }
        scale(rw/320f,rh/180f)
        val rand=Random(40+idx)
        val top=listOf("344155","7AB9ED","050E2A","EBA24C")[idx]
        val bottom=listOf("8391B9","FFFFFF","435A80","FFF0A3")[idx]
        fill(col(top),col(bottom))
        if(idx==3){
            p.color=col("FFDE94")
            drawCircle(95f,61f,19f,p)
            repeat(22){
                val cx=rand.nextFloat()*355f-24;val y=rand.nextFloat()*78+3
                stroke(cx,y,cx+rand.nextFloat()*51,y,rand.nextFloat()*2.2f,col("35FFF1C9"))
            }
            for(layer in 0..3){
                val path=Path();path.moveTo(0f,180f)
                for(i in 0..40){
                    val y=70f+layer*21+sin(i*.3f+idx*2+layer*4)*18+rand.nextFloat()*7
                    path.lineTo(i*8f,y)
                }
                path.lineTo(320f,180f);path.close()
                p.color=col("46305557")
                drawPath(path,p)
            }
        }
        val grass=idx==3
        p.color=col(if(grass)"889943" else if(idx==0)"425675" else if(idx==2)"A8B7CC" else "FAFAF6")
        drawRect(0f,102f,320f,180f,p)
        if(grass){
            repeat(185){
                val px=rand.nextFloat()*320;val py=105+rand.nextFloat()*80
                stroke(px,py,px+rand.nextFloat()*3,py-rand.nextFloat()*4,1.3f,if(it%3==0)col("E1D778") else col("637831"))
            }
            for(i in 0..4){
                for(j in 0..30){
                    val px=j*9f+i*17f-28;val y=27+i*10+sin(px/39f+i)*5
                    stroke(px,y,px+10,27+i*10+sin((px+10)/39+i)*5,1.2f,col("FDE086"))
                }
            }
        }else{
            for(i in -11..11)stroke(160f+i*19,102f,160f+i*73,180f,1.4f,ink)
            for(y in listOf(102f,108f,117f,130f,149f,178f))stroke(0f,y,320f,y,1.5f,ink)
        }
        restore()
    }
}

class Glyph(ctx:Context,val which:Int,val tint:Int):View(ctx){
    override fun onDraw(c:Canvas){
        val p=Paint(Paint.ANTI_ALIAS_FLAG).apply { color=tint;style=Paint.Style.STROKE;strokeWidth=1.9f;strokeCap=Paint.Cap.ROUND;strokeJoin=Paint.Join.ROUND }
        c.scale(width/24f,height/24f)
        when(which){
            0->for(i in 0..3){val x=3f+(i%2)*10;val y=3f+(i/2)*10;c.drawRoundRect(x,y,x+7,y+7,1.7f,1.7f,p)}
            1->{val path=Path();path.moveTo(2f,8f);path.lineTo(12f,3f);path.lineTo(22f,8f);path.lineTo(12f,13f);path.close()
                for(y in listOf(12f,16f)){path.moveTo(2f,y);path.lineTo(12f,y+5);path.lineTo(22f,y)};c.drawPath(path,p)}
            2->{c.drawRoundRect(1.5f,5f,22.5f,19f,6f,6f,p);c.drawLine(5f,12f,10f,12f,p);c.drawLine(7.5f,9.5f,7.5f,14.5f,p);c.drawPoint(16f,13f,p);c.drawPoint(19f,10f,p)}
            3->for(i in 0..2){val y=5f+i*7;val x=if(i==1)16f else 8f;c.drawLine(3f,y,x-3,y,p);c.drawLine(x+3,y,21f,y,p);c.drawCircle(x,y,2.7f,p)}
            else->{p.style=Paint.Style.FILL;repeat(4){val path=Path();path.moveTo(12f,0f);path.lineTo(18f,10f);path.lineTo(12f,12f);path.lineTo(8f,10f);path.close();c.drawPath(path,p);c.rotate(90f,12f,12f)};p.color=ink;c.drawCircle(12f,12f,3f,p)}
        }
    }
}
