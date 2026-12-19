package io.github.catdesufr.catberry.data

import kotlinx.serialization.Serializable

@Serializable
data class Link(val label: String, val url: String)

/** A profile in creators/creators.json. Only `name` is required. */
@Serializable
data class Creator(
    val name: String,
    val handle: String = "",
    val bio: String = "",
    val avatar: String? = null,
    /** An image or an .mp4 (played muted, looping). */
    val wallpaper: String? = null,
    val song: String? = null,
    val songTitle: String = "",
    val links: List<Link> = emptyList(),
)

fun parseCreators(text: String): Result<List<Creator>> = runCatching { json.decodeFromString<List<Creator>>(text) }
