package io.github.catdesufr.catberry.spotifyao

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayOutputStream
import kotlin.math.PI
import kotlin.math.sin

class Mp3EncoderTest {
    /** Counts MPEG audio frames by walking frame headers from the start. */
    private fun frames(mp3: ByteArray): Int {
        val rates = intArrayOf(0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320)
        val srs = intArrayOf(44100, 48000, 32000)
        var i = 0
        var n = 0
        while (i + 4 <= mp3.size) {
            val b1 = mp3[i + 1].toInt() and 0xFF
            val b2 = mp3[i + 2].toInt() and 0xFF
            if ((mp3[i].toInt() and 0xFF) != 0xFF || (b1 and 0xE0) != 0xE0) return -1
            val len = 144000 * rates[b2 shr 4] / srs[(b2 shr 2) and 3] + ((b2 shr 1) and 1)
            i += len
            n++
        }
        return n
    }

    @Test fun encodesStereoPcm() {
        val rate = 44100
        val pcm = ShortArray(rate * 2 * 2)  // 2 s, stereo, interleaved
        for (s in 0 until rate * 2) {
            val v = (sin(2 * PI * 440 * s / rate) * 12000).toInt().toShort()
            pcm[s * 2] = v
            pcm[s * 2 + 1] = v
        }
        val out = ByteArrayOutputStream()
        val enc = Mp3Encoder(rate, channels = 2, out)
        enc.write(pcm, 0, 5000)  // odd-sized pieces, as the decoder hands them over
        enc.write(pcm, 5000, pcm.size - 5000)
        enc.finish()
        val mp3 = out.toByteArray()
        val n = frames(mp3)
        // 2 s at 1152 samples a frame: ~77 frames (+ encoder delay/padding).
        assertTrue("frames: $n", n in 76..82)
    }

    @Test fun mono() {
        val out = ByteArrayOutputStream()
        val enc = Mp3Encoder(48000, channels = 1, out)
        enc.write(ShortArray(48000), 0, 48000)
        enc.finish()
        assertEquals(0xFF, out.toByteArray()[0].toInt() and 0xFF)
    }
}
