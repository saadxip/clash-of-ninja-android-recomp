package dev.ember.port

import android.app.Service
import android.content.*
import android.os.*
import java.io.*
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.security.MessageDigest
import java.util.concurrent.*
import java.util.zip.*
import org.json.JSONObject

fun gpuFamily(name:String,chip:String="")=when{
    listOf("unisoc","spreadtrum","sprd").any{chip.contains(it,true)}->1
    name.contains("Adreno",true)->2
    name.contains("Xclipse",true)->3
    name.contains("Mali",true)||name.contains("Immortalis",true)->4
    else->1
}
fun phoneChip()=Build.HARDWARE+" "+Build.BOARD+if(Build.VERSION.SDK_INT>=31)" "+Build.SOC_MANUFACTURER+" "+Build.SOC_MODEL else ""

object DriverFiles {
    private const val max=96*1024*1024
    data class Candidate(val file:File,val digest:String,val family:Int,val label:String)
    fun hash(f:File):String{
        val md=MessageDigest.getInstance("SHA-256")
        f.inputStream().buffered().use{src->
            val buf=ByteArray(32768)
            while(true){val n=src.read(buf);if(n<0)break;md.update(buf,0,n)}
        }
        return md.digest().joinToString(""){"%02x".format(it.toInt() and 255)}
    }
    private fun copy(src:InputStream,dest:File):Long{
        val crc=CRC32()
        dest.outputStream().use{out->
            val buf=ByteArray(32768);var total=0L
            while(true){
                val n=src.read(buf);if(n<0)break
                total+=n;require(total<=max)
                out.write(buf,0,n);crc.update(buf,0,n)
            }
        }
        return crc.value
    }
    // Check the ELF dynamic symbol table without running code from the file.
    private fun validate(f:File){
        require(f.length() in 256L..max.toLong())
        RandomAccessFile(f,"r").use{r->
            val b=r.channel.map(java.nio.channels.FileChannel.MapMode.READ_ONLY,0,f.length()).order(ByteOrder.LITTLE_ENDIAN)
            fun u16(off:Int)=b.getShort(off).toInt() and 65535
            fun off(i:Int)=b.getLong(i).also{require(it in 0..f.length())}.toInt()
            require(b.getInt(0)==0x464c457f&&u16(4)==258&&u16(16)==3&&u16(18)==183&&u16(58)==64)
            val table=off(40);val n=u16(60)
            require(n in 1..4096&&table+64*n<=b.capacity())
            for(i in 0 until n){
                val sh=table+i*64
                if(b.getInt(sh+4)!=11)continue
                val at=off(sh+24);val bytes=off(sh+32);val link=b.getInt(sh+40)
                require(b.getLong(sh+56)==24L&&bytes%24==0&&bytes<=24*300000&&at+bytes<=b.capacity()&&link in 0 until n)
                val str=table+64*link;val base=off(str+24);val length=off(str+32)
                require(b.getInt(str+4)==3&&base+length<=b.capacity())
                val targets=listOf("vkGetInstanceProcAddr","vk_icdGetInstanceProcAddr","HMI").map{(it+"\u0000").toByteArray()}
                for(k in at until at+bytes step 24){
                    if(u16(k+6)==0||b.get(k+4).toInt() ushr 4 !in 1..2)continue
                    val pos=b.getInt(k)
                    if(pos !in 0 until length)continue
                    if(targets.any{key->pos+key.size<=length&&key.indices.all{b[base+pos+it]==key[it]}})return
                }
            }
            error("Vulkan · ARM64 · ELF")
        }
    }
    fun read(src:InputStream,dir:File,detected:Int):Candidate{
        dir.mkdirs()
        val raw=File.createTempFile("in-",".tmp",dir)
        val bin=File.createTempFile("vk-",".tmp",dir)
        try{
            copy(src,raw)
            var label="Vulkan ARM64"
            if(raw.inputStream().use{it.read()}==0x50){
                ZipFile(raw).use{z->
                    require(z.size() in 1..48)
                    val entries=z.entries().asSequence().toList()
                    val names=hashSetOf<String>()
                    for(e in entries)require(e.name.length<=180&&e.name.matches(Regex("[a-zA-Z0-9_./+ -]+"))&&
                        !e.name.startsWith("/")&&".." !in e.name&&names.add(e.name))
                    val desc=entries.filter{it.name.substringAfterLast('/')=="meta.json"}
                    require(desc.size<=1)
                    val meta=desc.firstOrNull()?.let{e->
                        require(e.size in 2L..32768L)
                        val bytes=ByteArray(e.size.toInt())
                        z.getInputStream(e).use{DataInputStream(it).readFully(bytes)}
                        JSONObject(String(bytes,Charsets.UTF_8))
                    }
                    require((meta?.optInt("minApi",0)?:0)<=Build.VERSION.SDK_INT)
                    val fileName=meta?.optString("libraryName").orEmpty()
                    val libs=entries.filter{it.name.endsWith(".so")&&(fileName.isBlank()||it.name==fileName||it.name.substringAfterLast('/')==fileName)}
                    require(libs.size==1)
                    val item=libs.single()
                    require(item.size in 256L..max.toLong())
                    val crc=z.getInputStream(item).use{copy(it,bin)}
                    require(crc==item.crc&&bin.length()==item.size)
                    label=(meta?.optString("name").orEmpty()+" "+item.name.substringAfterLast('/')).trim().filter{it.isLetterOrDigit()||it in " -_+."}.take(84)
                }
            }else check(raw.renameTo(bin))
            validate(bin)
            val family=when{
                listOf("turnip","adreno","freedreno").any{label.contains(it,true)}->2
                label.contains("radv",true)||label.contains("xclipse",true)->3
                label.contains("mali",true)->4
                else->detected
            }
            require(family in 2..4&&detected==family)
            require(bin.setReadOnly())
            return Candidate(bin,hash(bin),family,label)
        }catch(e:Exception){
            bin.delete()
            throw IOException(lang("تعذّر الاستيراد. اختر تعريف Vulkan بنظام ARM64 يطابق المعالج وإصدار أندرويد.","Choose an ARM64 Vulkan driver matching your GPU and Android version.","GPU と Android に対応する ARM64 Vulkan ドライバーを選択してください。"),e)
        }finally{raw.delete()}
    }
}

private const val capacity=4*1024*1024
private const val initDriver=IBinder.FIRST_CALL_TRANSACTION
private const val applyDriver=initDriver+1
// Dedicated isolated UID. Never pass an application path, URI or disc descriptor.
class DriverService:Service(){
    private val endpoint=object:Binder(){
        private var memory:SharedMemory?=null
        private var pixels:ByteBuffer?=null
        @Synchronized override fun onTransact(code:Int,input:Parcel,output:Parcel?,flags:Int):Boolean{
            if(code!=initDriver&&code!=applyDriver)return super.onTransact(code,input,output,flags)
            val ok=runCatching{
                if(code==initDriver){
                    check(memory==null)
                    val shared=input.readTypedObject(SharedMemory.CREATOR)!!
                    check(shared.size==capacity)
                    memory=shared;pixels=shared.mapReadWrite()
                    val family=input.readInt()
                    input.readTypedObject(ParcelFileDescriptor.CREATOR).use{Native.driverInit(it?.fd?:-1,family)}
                }else Native.driverApply(pixels!!,input.readInt(),input.readInt(),input.readInt())
            }.getOrDefault(false)
            output?.writeInt(if(ok)1 else 0)
            return true
        }
    }
    override fun onBind(intent:Intent):IBinder=endpoint
}

class DriverLink(private val ctx:Context,private val tier:Int,private val failed:()->Unit):ServiceConnection {
    private val latch=CountDownLatch(1)
    private val calls=Executors.newSingleThreadExecutor()
    @Volatile private var service:IBinder?=null
    val connected get()=service!=null
    private val memory=SharedMemory.create("Ember RGBA",capacity)
    private val pixels=memory.mapReadWrite()
    private var bound=false
    @Volatile private var active=false
    override fun onServiceConnected(name:ComponentName,binder:IBinder){service=binder;latch.countDown()}
    override fun onServiceDisconnected(name:ComponentName){service=null;latch.countDown()}
    private fun request(code:Int,writer:(Parcel)->Unit):Boolean{
        val future=calls.submit<Boolean>{
            val input=Parcel.obtain();val output=Parcel.obtain()
            try{
                writer(input)
                service?.transact(code,input,output,0)==true&&output.readInt()==1
            }finally{input.recycle();output.recycle()}
        }
        return runCatching{future.get(if(code==initDriver)4000L else 450L,TimeUnit.MILLISECONDS)}.getOrDefault(false)
    }
    fun open(file:File,family:Int):Boolean{
        val intent=Intent(ctx,DriverService::class.java)
        bound=ctx.bindIsolatedService(intent,Context.BIND_AUTO_CREATE,"gpu"+SystemClock.elapsedRealtimeNanos(),ctx.mainExecutor,this)
        if(!bound||!latch.await(3,TimeUnit.SECONDS))return false
        active=request(initDriver){data->
            data.writeTypedObject(memory,0);data.writeInt(family)
            ParcelFileDescriptor.open(file,ParcelFileDescriptor.MODE_READ_ONLY).use{data.writeTypedObject(it,0)}
        }
        return active
    }
    fun filter(buffer:ByteBuffer,w:Int,h:Int):Boolean{
        if(!active||w !in 1..1024||h !in 1..1024||buffer.remaining()!=w*h*4)return false
        pixels.clear();pixels.put(buffer)
        if(!request(applyDriver){it.writeInt(w);it.writeInt(h);it.writeInt(tier)}){
            active=false;failed();return false
        }
        pixels.flip();buffer.rewind();buffer.put(pixels)
        return true
    }
    fun close(){
        active=false
        if(bound)runCatching{ctx.unbindService(this)}
        bound=false;calls.shutdownNow();memory.close()
        // The mapped buffer belongs to the render thread until :play exits.
    }
}
