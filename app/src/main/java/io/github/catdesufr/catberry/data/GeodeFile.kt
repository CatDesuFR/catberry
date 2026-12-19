package io.github.catdesufr.catberry.data

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.jsonPrimitive
import java.io.InputStream
import java.util.zip.ZipInputStream

/** The `version` in the mod.json inside a .geode file, or null if it isn't one. */
fun geodeVersion(zip: InputStream): String? = runCatching {
    ZipInputStream(zip).use { z ->
        generateSequence { z.nextEntry }.firstOrNull { it.name == "mod.json" } ?: return null
        val obj = json.parseToJsonElement(z.readBytes().decodeToString()) as JsonObject
        obj["version"]?.jsonPrimitive?.content
    }
}.getOrNull()
