package io.github.catdesufr.catberry.install

import io.github.catdesufr.catberry.data.Release
import io.github.catdesufr.catberry.data.sha256
import kotlinx.coroutines.test.runTest
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.ByteArrayOutputStream
import java.util.zip.ZipEntry
import java.util.zip.ZipOutputStream

class MemoryModsDir(var present: Boolean = true) : ModsDir {
    val files = mutableMapOf<String, ByteArray>()
    override fun exists() = present
    override fun read(name: String) = files[name]
    override fun write(name: String, bytes: ByteArray) { files[name] = bytes }
    override fun delete(name: String) = files.remove(name) != null
}

class ModInstallerTest {
    private val geode: ByteArray = ByteArrayOutputStream().also { out ->
        ZipOutputStream(out).use { z -> z.putNextEntry(ZipEntry("mod.json")); z.write("""{"version":"v1.1.12"}""".toByteArray()); z.closeEntry() }
    }.toByteArray()
    private val release = Release("cbmm-v1.1.12", "cbmm 1.1.12", "", "", mapOf(ModInstaller.ASSET to "https://x/mod.geode"))
    private val goodSums = mapOf(ModInstaller.ASSET to sha256(geode))

    @Test fun installsUnderTheModsName() = runTest {
        val dir = MemoryModsDir()
        val result = ModInstaller(dir) { geode }.install(release, goodSums)
        assertEquals(InstallResult.Ok, result)
        assertTrue(dir.files.containsKey(ModInstaller.INSTALLED_NAME))
        assertEquals("v1.1.12", ModInstaller(dir) { geode }.installedVersion())
    }

    @Test fun checksumMismatchWritesNothing() = runTest {
        val dir = MemoryModsDir()
        val result = ModInstaller(dir) { geode }.install(release, mapOf(ModInstaller.ASSET to "00"))
        assertEquals(InstallResult.ChecksumMismatch, result)
        assertTrue(dir.files.isEmpty())
    }

    @Test fun missingChecksumWritesNothing() = runTest {
        val dir = MemoryModsDir()
        assertEquals(InstallResult.ChecksumMismatch, ModInstaller(dir) { geode }.install(release, emptyMap()))
        assertTrue(dir.files.isEmpty())
    }

    @Test fun noFolder() = runTest {
        val dir = MemoryModsDir(present = false)
        assertEquals(InstallResult.NoFolder, ModInstaller(dir) { geode }.install(release, goodSums))
    }

    @Test fun downloadErrorIsReported() = runTest {
        val dir = MemoryModsDir()
        val result = ModInstaller(dir) { throw java.io.IOException("offline") }.install(release, goodSums)
        assertTrue(result is InstallResult.Failed)
        assertTrue(dir.files.isEmpty())
    }

    @Test fun releaseWithoutTheAndroidModFails() = runTest {
        val dir = MemoryModsDir()
        val bare = release.copy(assets = emptyMap())
        assertTrue(ModInstaller(dir) { geode }.install(bare, goodSums) is InstallResult.Failed)
    }

    @Test fun removeDeletesIt() = runTest {
        val dir = MemoryModsDir()
        ModInstaller(dir) { geode }.install(release, goodSums)
        assertTrue(ModInstaller(dir) { geode }.remove())
        assertNull(ModInstaller(dir) { geode }.installedVersion())
        assertFalse(ModInstaller(dir) { geode }.remove())
    }
}
