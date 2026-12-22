package io.github.catdesufr.catberry.spotifyao

import de.sciss.jump3r.mp3.BRHist
import de.sciss.jump3r.mp3.BitStream
import de.sciss.jump3r.mp3.GainAnalysis
import de.sciss.jump3r.mp3.GetAudio
import de.sciss.jump3r.mp3.ID3Tag
import de.sciss.jump3r.mp3.Lame
import de.sciss.jump3r.mp3.LameGlobalFlags
import de.sciss.jump3r.mp3.Parse
import de.sciss.jump3r.mp3.Presets
import de.sciss.jump3r.mp3.Quantize
import de.sciss.jump3r.mp3.QuantizePVT
import de.sciss.jump3r.mp3.Reservoir
import de.sciss.jump3r.mp3.Takehiro
import de.sciss.jump3r.mp3.VBRTag
import de.sciss.jump3r.mp3.Version
import de.sciss.jump3r.mpg.Common
import de.sciss.jump3r.mpg.Interface
import de.sciss.jump3r.mpg.MPGLib
import java.io.IOException
import java.io.OutputStream

/**
 * 16-bit PCM in, MP3 (192 kbps CBR) out: LAME, in pure Java (jump3r), wired
 * the way jump3r's own LameEncoder does it (that class needs javax.sound,
 * which Android lacks).
 */
class Mp3Encoder(sampleRate: Int, private val channels: Int, private val out: OutputStream) {
    private val lame = Lame()
    private val gfp: LameGlobalFlags
    private val buf = ByteArray(Lame.LAME_MAXMP3BUFFER)

    init {
        require(channels == 1 || channels == 2) { "1 or 2 channels" }
        val gaud = GetAudio()
        val ga = GainAnalysis()
        val bs = BitStream()
        val p = Presets()
        val qupvt = QuantizePVT()
        val qu = Quantize()
        val vbr = VBRTag()
        val ver = Version()
        val id3 = ID3Tag()
        val rv = Reservoir()
        val tak = Takehiro()
        val parse = Parse()
        BRHist()
        val mpg = MPGLib()
        val intf = Interface()
        val common = Common()
        lame.setModules(ga, bs, p, qupvt, qu, vbr, ver, id3, mpg)
        bs.setModules(ga, mpg, ver, vbr)
        id3.setModules(bs, ver)
        p.setModules(lame)
        qu.setModules(bs, rv, qupvt, tak)
        qupvt.setModules(tak, rv, lame.enc.psy)
        rv.setModules(bs)
        tak.setModules(qupvt)
        vbr.setModules(lame, bs, ver)
        gaud.setModules(parse, mpg)
        parse.setModules(ver, id3, p)
        mpg.setModules(intf, common)
        intf.setModules(vbr, common)
        gfp = lame.lame_init()
        gfp.num_channels = channels
        gfp.in_samplerate = sampleRate
        gfp.brate = 192
        gfp.quality = 5  // LAME's default speed/quality balance
        id3.id3tag_init(gfp)
        gfp.write_id3tag_automatic = false  // the tag is written separately (id3Tag)
        gfp.bWriteVbrTag = false
        val rc = lame.lame_init_params(gfp)
        if (rc < 0) throw IOException("MP3 encoder setup failed ($rc)")
    }

    /** Interleaved 16-bit samples: [count] values from [offset] (a multiple of the channel count). */
    fun write(pcm: ShortArray, offset: Int, count: Int) {
        val frames = count / channels
        var done = 0
        val chunk = 4096
        while (done < frames) {
            val n = minOf(chunk, frames - done)
            val left = IntArray(n)
            val right = IntArray(n)
            for (i in 0 until n) {
                val base = offset + (done + i) * channels
                left[i] = pcm[base].toInt() shl 16
                right[i] = if (channels == 2) pcm[base + 1].toInt() shl 16 else left[i]
            }
            val m = lame.lame_encode_buffer_int(gfp, left, right, n, buf, 0, buf.size)
            if (m < 0) throw IOException("MP3 encoding failed ($m)")
            out.write(buf, 0, m)
            done += n
        }
    }

    fun finish() {
        val m = lame.lame_encode_flush(gfp, buf, 0, buf.size)
        if (m > 0) out.write(buf, 0, m)
        lame.lame_close(gfp)
    }
}
