package dev.ember.port

import android.content.Context
import android.media.AudioFormat
import android.media.MediaCodec
import android.media.MediaExtractor
import android.media.MediaFormat
import java.io.File
import java.nio.ByteBuffer

// All paths are relative to app storage. A file never replaces the original cache.
class SessionFiles(private val ctx:Context, private val game:File) {
    private val roots=listOfNotNull(game,ctx.getExternalFilesDir(null),ctx.filesDir)
    private fun candidates(path:String,max:Long)=roots.map{File(it,path)}.filter{
        it.isFile&&it.length() in 1..max&&it.canonicalFile==File(it.absolutePath)
    }.distinct()
    fun shader(){
        val key="Shaders/Lossless/custom.glsl"
        val dest=File(game,key)
        if(dest.isFile)return
        // Private copy is used by the GL thread only for this launch.
        val tmp=File(game,"session.glsl")
        if(tmp.exists())tmp.delete()
        val src=candidates(key,65536).firstOrNull()?:return
        val bytes=ByteArray(src.length().toInt().coerceIn(0,65536));java.io.DataInputStream(src.inputStream()).use{it.readFully(bytes)}
        if(bytes.size in 1..65536)tmp.writeBytes(bytes)
    }
    fun prepareWind(on:Boolean):Boolean {
        val dest=File(game,"mods/session.trk")
        if(dest.exists())check(dest.delete())
        if(!on)return false
        val scratch=File(game,"mods/session.part")
        for(ext in listOf("trk","ogg","wav"))for(f in candidates("Audio/Mods/wind."+ext,256L*1024*1024)){
            try{
                if(ext=="trk"){
                    require(f.length()<=72L*1024*1024)
                    f.inputStream().buffered().use{src->scratch.outputStream().buffered().use{out->
                        var n=0
                        val buf=ByteArray(32)
                        while(true){
                            val k=src.read(buf,0,32)
                            if(k<0)break
                            require(k==32&&buf[0]==buf[2]&&buf[1]==buf[3]&&
                                buf[0].toInt() in 0..63&&buf[1].toInt() in 0..63)
                            require(++n<=2359296);out.write(buf)
                        }
                        require(n>0)
                    }}
                }else decodeWind(f,scratch)
                check(scratch.renameTo(dest));return true
            }catch(_:Exception){scratch.delete()}
        }
        return false
    }
    // Decode with the Android platform and reuse the game's stereo DTK encoder.
    // This work happens before boot, never in a real-time audio callback.
    private fun decodeWind(file:File,dest:File){
        val pcm=File(game,"mods/session.pcm")
        val extractor=MediaExtractor()
        var codec:MediaCodec?=null
        var channels=0;var rate=0
        fun format(f:MediaFormat){
            channels=f.getInteger(MediaFormat.KEY_CHANNEL_COUNT)
            rate=f.getInteger(MediaFormat.KEY_SAMPLE_RATE)
            require(channels in 1..2&&rate in 8000..96000)
            require(!f.containsKey(MediaFormat.KEY_PCM_ENCODING)||f.getInteger(MediaFormat.KEY_PCM_ENCODING)==AudioFormat.ENCODING_PCM_16BIT)
        }
        try{
            extractor.setDataSource(file.path)
            val track=(0 until extractor.trackCount).first{
                extractor.getTrackFormat(it).getString(MediaFormat.KEY_MIME) in listOf("audio/raw","audio/vorbis","audio/opus")
            }
            extractor.selectTrack(track)
            val meta=extractor.getTrackFormat(track)
            val mime=meta.getString(MediaFormat.KEY_MIME)!!
            format(meta)
            pcm.outputStream().channel.use{out->
                fun write(b:ByteBuffer){
                    require(out.position()+b.remaining()<=256L*1024*1024)
                    while(b.hasRemaining())check(out.write(b)>0)
                }
                if(mime=="audio/raw"){
                    val b=ByteBuffer.allocateDirect(1024*1024)
                    while(true){
                        b.clear();val n=extractor.readSampleData(b,0);if(n<0)break
                        b.position(0);b.limit(n);write(b)
                        if(!extractor.advance())break
                    }
                }else{
                    val decoder=MediaCodec.createDecoderByType(mime)
                    codec=decoder;decoder.configure(meta,null,null,0);decoder.start()
                    val info=MediaCodec.BufferInfo()
                    var draining=false;var idle=0
                    while(idle++<500){
                        val input=if(draining)-1 else decoder.dequeueInputBuffer(5000)
                        if(input>=0){
                            val buf=decoder.getInputBuffer(input)!!
                            val n=extractor.readSampleData(buf,0)
                            draining=n<0
                            decoder.queueInputBuffer(input,0,n.coerceAtLeast(0),extractor.sampleTime.coerceAtLeast(0L),
                                if(draining)MediaCodec.BUFFER_FLAG_END_OF_STREAM else 0)
                            if(!draining)extractor.advance()
                        }
                        val output=decoder.dequeueOutputBuffer(info,5000)
                        if(output==MediaCodec.INFO_OUTPUT_FORMAT_CHANGED)format(decoder.outputFormat)
                        if(output<0)continue
                        idle=0
                        if(info.size>0&&info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG==0){
                            val buf=decoder.getOutputBuffer(output)!!
                            buf.position(info.offset);buf.limit(info.offset+info.size)
                            write(buf)
                        }
                        decoder.releaseOutputBuffer(output,false)
                        if(info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM!=0)break
                    }
                    check(idle<500)
                }
            }
            check(Native.encodePcm(pcm.path,dest.path,channels,rate))
        }finally{
            runCatching{codec?.release()};extractor.release();pcm.delete()
        }
    }
}
