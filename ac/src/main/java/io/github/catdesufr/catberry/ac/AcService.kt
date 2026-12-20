package io.github.catdesufr.catberry.ac

import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.view.View
import io.github.catdesufr.catberry.touch.TouchService
import io.github.catdesufr.catberry.touch.clicker

/** ac's floating controls: a target to drag where the taps go, and a ▶/■ bar. */
class AcService : TouchService() {
    private var target: View? = null
    private var bar: View? = null

    /** Shows (or replaces) the target and bar: [perSecond] taps a second, [count] taps (0 = until stopped). */
    fun showClicker(perSecond: Float, count: Int) {
        closeAll()
        val size = dp(64f).toInt()
        val metrics = resources.displayMetrics
        val t = TargetView(this)
        val tp = params(size, size, metrics.widthPixels / 2 - size / 2, metrics.heightPixels / 2 - size / 2)
        draggable(t, tp) {}
        add(t, tp)
        target = t

        lateinit var play: android.widget.TextView
        val rate = if (perSecond >= 1f) "${"%.0f".format(perSecond)}/s" else "${"%.1f".format(perSecond)}/s"
        val label = pill(if (count > 0) "$rate · $count" else rate) {}
        play = pill("▶") {
            if (playing.value) stop() else {
                // The tap goes to the target's middle; the target lets it through while playing.
                val at = IntArray(2).also { t.getLocationOnScreen(it) }
                val x = at[0] + t.width / 2f
                val y = at[1] + t.height / 2f
                setTouchable(t, tp, false)
                t.alpha = 0.45f
                play.text = "■"
                play(clicker(x, y, perSecond), count) {
                    setTouchable(t, tp, true)
                    t.alpha = 1f
                    play.text = "▶"
                }
            }
        }
        val close = pill("✕") { closeAll() }
        bar = bar(play, label, close).first
    }

    override fun closeAll() {
        super.closeAll()
        target = null
        bar = null
    }

    private class TargetView(ctx: Context) : View(ctx) {
        private val ring = Paint(Paint.ANTI_ALIAS_FLAG).apply { style = Paint.Style.STROKE; color = 0xFFB98CFF.toInt() }
        private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0x55B98CFF }
        private val dot = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = 0xFFFFFFFF.toInt() }

        override fun onDraw(c: Canvas) {
            val r = width / 2f
            ring.strokeWidth = r * 0.1f
            c.drawCircle(r, r, r * 0.9f, fill)
            c.drawCircle(r, r, r * 0.9f, ring)
            c.drawLine(r, r * 0.35f, r, r * 1.65f, ring)
            c.drawLine(r * 0.35f, r, r * 1.65f, r, ring)
            c.drawCircle(r, r, r * 0.12f, dot)
        }
    }
}

