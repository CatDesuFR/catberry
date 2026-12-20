package io.github.catdesufr.catberry.touch

import kotlinx.serialization.SerialName
import kotlinx.serialization.Serializable
import kotlinx.serialization.json.Json
import kotlin.math.hypot
import kotlin.math.roundToLong

/** One thing a macro does. Coordinates are screen pixels. */
@Serializable
sealed interface Step {
    @Serializable @SerialName("tap")
    data class Tap(val x: Float, val y: Float, val holdMs: Long = 40) : Step

    @Serializable @SerialName("swipe")
    data class Swipe(val x1: Float, val y1: Float, val x2: Float, val y2: Float, val ms: Long = 300) : Step

    @Serializable @SerialName("wait")
    data class Wait(val ms: Long) : Step
}

/** A saved macro; [repeat] 0 = until stopped. */
@Serializable
data class Macro(val name: String, val steps: List<Step>, val repeat: Int = 1)

private val json = Json { ignoreUnknownKeys = true; encodeDefaults = true }

fun encodeMacros(list: List<Macro>): String = json.encodeToString(kotlinx.serialization.builtins.ListSerializer(Macro.serializer()), list)

/** The saved macros; a broken file gives none (rather than crashing the app). */
fun decodeMacros(text: String): List<Macro> = runCatching { json.decodeFromString<List<Macro>>(text) }.getOrDefault(emptyList())

private fun Float.px() = Math.round(this).toString()

private fun seconds(ms: Long): String {
    val s = ms / 1000.0
    return if (s == Math.floor(s)) "${s.toLong()} s" else "${"%.2f".format(java.util.Locale.ROOT, s).trimEnd('0')} s"
}

fun Step.label(): String = when (this) {
    is Step.Tap -> "Tap ${x.px()}, ${y.px()}"
    is Step.Swipe -> "Swipe ${x1.px()}, ${y1.px()} → ${x2.px()}, ${y2.px()} ($ms ms)"
    is Step.Wait -> "Wait ${seconds(ms)}"
}

/** Hands out a macro's steps in order, [repeat] times (0 = until [stop]). */
class Player(private val steps: List<Step>, private val repeat: Int) {
    private var index = 0
    private var stopped = false

    /** Rounds finished so far. */
    var round = 0
        private set

    fun next(): Step? {
        if (stopped || steps.isEmpty()) return null
        if (index == steps.size) {
            round++
            index = 0
            if (repeat in 1..round) {
                stopped = true
                return null
            }
        }
        return steps[index++]
    }

    fun stop() { stopped = true }
}

/**
 * Builds steps from touches on the recording overlay: a touch that stays put
 * is a tap, one that moves is a swipe, and the time between touches becomes a
 * wait (gaps under [minWaitMs] are left out).
 */
class Recorder(private val slopPx: Float = 24f, private val minWaitMs: Long = 50) {
    val steps = mutableListOf<Step>()
    private var downX = 0f
    private var downY = 0f
    private var downAt = 0L
    private var lastUp: Long? = null

    fun down(x: Float, y: Float, timeMs: Long) {
        downX = x
        downY = y
        downAt = timeMs
        lastUp?.let { gap -> if (timeMs - gap >= minWaitMs) steps += Step.Wait(timeMs - gap) }
    }

    fun up(x: Float, y: Float, timeMs: Long) {
        val held = (timeMs - downAt).coerceAtLeast(1)
        steps += if (hypot(x - downX, y - downY) < slopPx) Step.Tap(downX, downY, held)
        else Step.Swipe(downX, downY, x, y, held)
        lastUp = timeMs
    }
}

/** Taps can't come faster than this (each one is a gesture Android has to finish). */
const val MAX_TAPS_PER_SECOND = 25f
private const val CLICK_HOLD_MS = 20L

/** ac's macro: one tap at (x, y) every 1/perSecond seconds. */
fun clicker(x: Float, y: Float, perSecond: Float): List<Step> {
    val interval = (1000.0 / perSecond.coerceIn(0.01f, MAX_TAPS_PER_SECOND)).roundToLong()
    return listOf(Step.Tap(x, y, CLICK_HOLD_MS), Step.Wait((interval - CLICK_HOLD_MS).coerceAtLeast(0)))
}
