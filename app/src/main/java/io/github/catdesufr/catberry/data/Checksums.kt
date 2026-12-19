package io.github.catdesufr.catberry.data

import java.security.MessageDigest

/** Lines of `sha256sum` output -> file name to lowercase hex hash. */
fun parseSha256Sums(text: String): Map<String, String> =
    text.lineSequence().map { it.trim() }.filter { it.isNotEmpty() }.mapNotNull { line ->
        val hash = line.substringBefore(' ')
        val name = line.substringAfter(' ').trim().removePrefix("*")
        if (hash.isEmpty() || name.isEmpty()) null else name to hash.lowercase()
    }.toMap()

fun sha256(bytes: ByteArray): String =
    MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }
