package io.github.catdesufr.catberry.spotifyao

import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class SoundCloudTest {
    @Test fun links() {
        assertEquals(LinkCheck.Ok("https://soundcloud.com/artist/song"), checkSoundCloudLink("soundcloud.com/artist/song?si=x"))
        assertEquals(LinkCheck.Ok("https://soundcloud.com/a/b"), checkSoundCloudLink("https://m.soundcloud.com/a/b/"))
        assertEquals(LinkCheck.Ok("https://on.soundcloud.com/AbC1"), checkSoundCloudLink("https://on.soundcloud.com/AbC1"))
        assertEquals(LinkCheck.Set("https://soundcloud.com/a/sets/mix"), checkSoundCloudLink("https://soundcloud.com/a/sets/mix?si=2"))
        // Private links: the secret part is kept (SoundCloud needs it to find the song).
        assertEquals(LinkCheck.Ok("https://soundcloud.com/a/b/s-AbC12"), checkSoundCloudLink("https://soundcloud.com/a/b/s-AbC12?si=1"))
        assertEquals(LinkCheck.Set("https://soundcloud.com/a/sets/mix/s-Xy9"), checkSoundCloudLink("soundcloud.com/a/sets/mix/s-Xy9"))
        assertEquals(LinkCheck.NotTrack, checkSoundCloudLink("https://soundcloud.com/a/b/recommended"))
        assertEquals(LinkCheck.NotTrack, checkSoundCloudLink("https://soundcloud.com/a/likes"))
        assertEquals(LinkCheck.NotTrack, checkSoundCloudLink("https://soundcloud.com/discover/x"))
        assertEquals(LinkCheck.Invalid, checkSoundCloudLink("https://youtube.com/watch?v=1"))
        assertEquals(LinkCheck.Invalid, checkSoundCloudLink(""))
    }

    @Test fun sharedText() {
        // What the SoundCloud app shares: a sentence, then the link.
        assertEquals("https://on.soundcloud.com/xYz9", linkInSharedText("Listen to Waiting by Leverfall on #SoundCloud\nhttps://on.soundcloud.com/xYz9"))
        assertNull(linkInSharedText("no link here"))
    }

    @Test fun clientId() {
        assertEquals("abcdefghijABCDEFGHIJ0123456789ab", findClientId("""x={client_id:"abcdefghijABCDEFGHIJ0123456789ab",env:"p"}"""))
        assertEquals("abcdefghijABCDEFGHIJ0123456789ab", findClientId("""?client_id=abcdefghijABCDEFGHIJ0123456789ab&"""))
        assertNull(findClientId("""client_id:"short""""))
        assertEquals(
            listOf("https://a-v2.sndcdn.com/assets/0-a.js", "https://a-v2.sndcdn.com/assets/5-b.js"),
            assetScripts("""<script crossorigin src="https://a-v2.sndcdn.com/assets/0-a.js"></script><script src="https://a-v2.sndcdn.com/assets/5-b.js"></script><script src="https://other/x.js"></script>"""),
        )
    }

    private val track = Json.parseToJsonElement(
        """
        {"title":"Waiting","user":{"username":"leverfall","avatar_url":"https://i1.sndcdn.com/avatars-1-large.jpg"},
         "publisher_metadata":{"artist":"Leverfall"},
         "artwork_url":"https://i1.sndcdn.com/artworks-9-large.jpg",
         "track_authorization":"AUTH",
         "media":{"transcodings":[
           {"url":"https://api-v2.soundcloud.com/media/1/hls-opus","format":{"protocol":"hls","mime_type":"audio/ogg; codecs=\"opus\""}},
           {"url":"https://api-v2.soundcloud.com/media/1/hls-mp3","format":{"protocol":"hls","mime_type":"audio/mpeg"}},
           {"url":"https://api-v2.soundcloud.com/media/1/progressive","format":{"protocol":"progressive","mime_type":"audio/mpeg"}}
         ]}}
        """,
    ) as JsonObject

    @Test fun trackInfo() {
        val t = parseTrack(track)!!
        assertEquals("Waiting", t.title)
        assertEquals("Leverfall", t.artist)
        assertEquals("https://i1.sndcdn.com/artworks-9-t500x500.jpg", t.artwork)
        assertEquals("AUTH", t.authorization)
        // A progressive MP3 first (saved as is).
        assertEquals(Stream("https://api-v2.soundcloud.com/media/1/progressive", StreamKind.Mp3File), t.stream)
    }

    @Test fun hlsOnlyAndNoArtwork() {
        val t = parseTrack(
            Json.parseToJsonElement(
                """{"title":"T","user":{"username":"u","avatar_url":"https://i1.sndcdn.com/avatars-1-large.jpg"},"artwork_url":null,
                "media":{"transcodings":[{"url":"https://h","format":{"protocol":"hls","mime_type":"audio/mpeg"}},
                {"url":"https://o","format":{"protocol":"hls","mime_type":"audio/ogg"}}]}}""",
            ) as JsonObject,
        )!!
        assertEquals("u", t.artist)
        assertEquals("https://i1.sndcdn.com/avatars-1-t500x500.jpg", t.artwork)  // the uploader's picture instead
        assertEquals(Stream("https://h", StreamKind.Mp3Hls), t.stream)
        val noMp3 = parseTrack(Json.parseToJsonElement("""{"title":"T","user":{"username":"u"},"media":{"transcodings":[{"url":"https://o","format":{"protocol":"hls","mime_type":"audio/ogg"}}]}}""") as JsonObject)!!
        assertNull(noMp3.stream)  // Opus only: nothing the phone can turn into MP3
    }

    @Test fun aacOnly() {
        // What most SoundCloud tracks offer now: AAC (converted to MP3 on the phone);
        // "audio/mpegurl" (abr) answers with nothing, so it's never picked.
        val t = parseTrack(
            Json.parseToJsonElement(
                """{"title":"T","user":{"username":"u"},"media":{"transcodings":[
                {"url":"https://abr","format":{"protocol":"hls","mime_type":"audio/mpegurl"}},
                {"url":"https://aac160","format":{"protocol":"hls","mime_type":"audio/mp4; codecs=\"mp4a.40.2\""}}]}}""",
            ) as JsonObject,
        )!!
        assertEquals(Stream("https://aac160", StreamKind.AacHls), t.stream)
    }

    @Test fun officialDownload() {
        // The artist turned on downloads: the file they uploaded is used, not the stream.
        val on = parseTrack(Json.parseToJsonElement("""{"id":123,"title":"T","downloadable":true,"has_downloads_left":true,"user":{"username":"u"},"media":{"transcodings":[]}}""") as JsonObject)!!
        assertEquals(123L, on.id)
        assertTrue(on.officialDownload)
        val used = parseTrack(Json.parseToJsonElement("""{"id":5,"title":"T","downloadable":true,"has_downloads_left":false,"user":{"username":"u"}}""") as JsonObject)!!
        assertTrue(!used.officialDownload)  // download limit reached
        assertTrue(!parseTrack(track)!!.officialDownload)
    }

    @Test fun goPlusPreview() {
        // Go+ songs: SoundCloud only hands out a 30-second preview, not worth saving.
        val t = parseTrack(Json.parseToJsonElement("""{"title":"T","policy":"SNIP","user":{"username":"u"},"media":{"transcodings":[]}}""") as JsonObject)!!
        assertTrue(t.previewOnly)
        assertTrue(!parseTrack(track)!!.previewOnly)
    }

    @Test fun playlistWithInit() {
        val m3u8 = "#EXTM3U\n#EXT-X-MAP:URI=\"https://cf/a/init.mp4\"\n#EXTINF:10,\nhttps://cf/a/data000.m4s\n#EXTINF:10,\ndata001.m4s\n#EXT-X-ENDLIST\n"
        assertEquals(listOf("https://cf/a/init.mp4", "https://cf/a/data000.m4s", "https://cf/a/data001.m4s"), hlsSegments(m3u8, "https://cf/a/playlist.m3u8?x=1"))
    }

    @Test fun playlist() {
        val m3u8 = "#EXTM3U\n#EXT-X-TARGETDURATION:10\n#EXTINF:9.9,\nhttps://cf/seg0.mp3?x=1\n#EXTINF:9.9,\nseg1.mp3\n#EXT-X-ENDLIST\n"
        assertEquals(listOf("https://cf/seg0.mp3?x=1", "https://cf/dir/seg1.mp3"), hlsSegments(m3u8, "https://cf/dir/list.m3u8"))
    }

    @Test fun privateTrack() {
        val t = parseTrack(Json.parseToJsonElement("""{"title":"T","id":5,"secret_token":"s-AbC12","media":{"transcodings":[
            {"url":"https://api-v2.soundcloud.com/media/5/hls","format":{"protocol":"hls","mime_type":"audio/mp4; codecs=\"mp4a.40.2\""}}]}}""") as JsonObject)!!
        assertEquals("s-AbC12", t.secretToken)
    }

    @Test fun encryptedOnly() {
        // Some songs are only handed out encrypted (for SoundCloud's own player): nothing to save, and the app says why.
        val t = parseTrack(Json.parseToJsonElement("""{"title":"T","id":6,"media":{"transcodings":[
            {"url":"u1","format":{"protocol":"ctr-encrypted-hls","mime_type":"audio/mp4; codecs=\"mp4a.40.2\""}},
            {"url":"u2","format":{"protocol":"cbc-encrypted-hls","mime_type":"audio/mpegurl"}}]}}""") as JsonObject)!!
        assertNull(t.stream)
        assertTrue(t.encrypted)
        assertTrue(!parseTrack(track)!!.encrypted)
    }

    @Test fun playlistIds() {
        // A set's first few songs come whole, the rest only as ids.
        val set = Json.parseToJsonElement("""{"kind":"playlist","title":"Mix","tracks":[
            {"id":1,"kind":"track","title":"A"},{"id":2,"kind":"track"},{"id":3}]}""") as JsonObject
        assertEquals(listOf(1L, 2L, 3L), playlistTrackIds(set))
        assertEquals("Mix", playlistTitle(set))
    }

    @Test fun fileNames() {
        assertEquals("Leverfall - Waiting.mp3", songFileName("Leverfall", "Waiting"))
        assertEquals("A_B - C_ D.mp3", songFileName("A/B", "C: D"))
        assertEquals("song.mp3", songFileName("", ""))
    }

    @Test fun id3() {
        val tag = id3Tag("Wait", "Lev", byteArrayOf(1, 2, 3))
        assertArrayEquals("ID3".toByteArray(), tag.copyOfRange(0, 3))
        assertEquals(3, tag[3].toInt())  // ID3v2.3
        // Size: synchsafe, everything after the 10-byte header.
        val size = (tag[6].toInt() shl 21) or (tag[7].toInt() shl 14) or (tag[8].toInt() shl 7) or tag[9].toInt()
        assertEquals(tag.size - 10, size)
        val s = String(tag, Charsets.ISO_8859_1)
        assertTrue(s.contains("TIT2") && s.contains("TPE1") && s.contains("APIC") && s.contains("image/jpeg"))
        // Titles keep any language (UTF-16 text frames).
        assertTrue(String(id3Tag("ねこ", "x", null), Charsets.ISO_8859_1).contains("TIT2"))
        assertTrue(!String(id3Tag("t", "a", null), Charsets.ISO_8859_1).contains("APIC"))
    }
}
