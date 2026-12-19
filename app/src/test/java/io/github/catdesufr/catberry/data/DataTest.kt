package io.github.catdesufr.catberry.data

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

class DataTest {
    private val releasesJson = """
        [
          {"tag_name":"cbmm-v1.1.9","name":"cbmm 1.1.9","published_at":"2026-11-01T00:00:00Z","html_url":"https://x/9",
           "assets":[{"name":"catdesu.cats-mod-menu-android.geode","browser_download_url":"https://x/9.geode"}]},
          {"tag_name":"spotifyao-v1.1.2","name":"spotifyao 1.1.2","published_at":"2026-12-18T00:00:00Z","html_url":"https://x/s","assets":[]},
          {"tag_name":"cbmm-v1.1.11","name":"cbmm 1.1.11","published_at":"2026-10-01T00:00:00Z","html_url":"https://x/11",
           "assets":[{"name":"SHA256SUMS","browser_download_url":"https://x/11.sums"}],"extra":"ignored"}
        ]
    """.trimIndent()

    @Test fun parsesReleasesAndAssets() {
        val r = parseReleases(releasesJson)
        assertEquals(3, r.size)
        assertEquals("https://x/9.geode", r[0].assets["catdesu.cats-mod-menu-android.geode"])
        assertEquals("2026-12-18T00:00:00Z", r[1].publishedAt)
    }

    @Test fun newestIsByVersionNotDate() {
        val r = parseReleases(releasesJson)
        assertEquals("cbmm-v1.1.11", newest(r, "cbmm")?.tag)
        assertEquals("spotifyao-v1.1.2", newest(r, "spotifyao")?.tag)
        assertNull(newest(r, "android"))
    }

    @Test fun comparesVersions() {
        assertTrue(compareVersions("v1.2.0", "1.1.11") > 0)
        assertTrue(compareVersions("1.1.9", "1.1.11") < 0)
        assertEquals(0, compareVersions("v1.1.11", "1.1.11"))
        assertTrue(compareVersions("1.1", "1.1.1") < 0)
    }

    @Test fun parsesSha256Sums() {
        val sums = parseSha256Sums("aa11  catberry-android.apk\nbb22  SHA256SUMS-not\n\n")
        assertEquals("aa11", sums["catberry-android.apk"])
        assertEquals("bb22", sums["SHA256SUMS-not"])
        assertEquals(2, sums.size)
    }

    @Test fun hashesSha256() {
        assertEquals("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", sha256("abc".toByteArray()))
    }

    @Test fun creatorWithOnlyANameGetsDefaults() {
        val c = parseCreators("""[{"name":"CatDesu"}]""").getOrThrow()
        assertEquals("CatDesu", c[0].name)
        assertEquals("", c[0].bio)
        assertNull(c[0].song)
        assertTrue(c[0].links.isEmpty())
    }

    @Test fun badCreatorsJsonFails() {
        assertTrue(parseCreators("{nope").isFailure)
    }

    private fun zip(vararg files: Pair<String, String>): ByteArray {
        val out = ByteArrayOutputStream()
        ZipOutputStream(out).use { z -> files.forEach { (n, c) -> z.putNextEntry(ZipEntry(n)); z.write(c.toByteArray()); z.closeEntry() } }
        return out.toByteArray()
    }

    @Test fun readsGeodeVersion() {
        assertEquals("v1.2.0", geodeVersion(ByteArrayInputStream(zip("mod.json" to """{"id":"x","version":"v1.2.0"}"""))))
        assertNull(geodeVersion(ByteArrayInputStream(zip("other.txt" to "hi"))))
        assertNull(geodeVersion(ByteArrayInputStream("not a zip".toByteArray())))
    }
}
