package io.github.catdesufr.catberry.mtools

import android.annotation.SuppressLint
import android.graphics.Path
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.widget.TextView
import io.github.catdesufr.catberry.touch.Macro
import io.github.catdesufr.catberry.touch.Recorder
import io.github.catdesufr.catberry.touch.Step
import io.github.catdesufr.catberry.touch.TouchService

/** mtools' floating controls: recording a macro, and playing one. */
class MtService : TouchService() {
    /** The ▶/■ bar for [macro]. */
    fun showPlayer(macro: Macro) {
        closeAll()
        lateinit var play: TextView
        play = pill("▶") {
            if (playing.value) stop() else {
                play.text = "■"
                play(macro.steps, macro.repeat) { play.text = "▶" }
            }
        }
        bar(play, pill(macro.name) {}, pill("✕") { closeAll() })
    }

    /**
     * Recording: ● starts it; then every touch on the screen is written down
     * and also passed on to the app below (so it reacts as usual). ■ saves.
     */
    @SuppressLint("ClickableViewAccessibility")
    fun record(saved: (List<Step>) -> Unit) {
        closeAll()
        var recorder: Recorder? = null
        var layer: View? = null

        lateinit var rec: TextView
        lateinit var count: TextView
        lateinit var barView: View
        lateinit var barParams: WindowManager.LayoutParams

        fun finish() {
            layer?.let { remove(it) }
            val steps = recorder?.steps?.toList().orEmpty()
            closeAll()
            if (steps.isNotEmpty()) saved(steps)
        }

        rec = pill("● Rec") {
            if (recorder != null) { finish(); return@pill }
            val r = Recorder()
            recorder = r
            rec.text = "■ Save"
            count.text = "0"
            val v = View(this).apply { setBackgroundColor(0x1AB98CFF) }
            val p = params(WindowManager.LayoutParams.MATCH_PARENT, WindowManager.LayoutParams.MATCH_PARENT, 0, 0)
            var downX = 0f; var downY = 0f; var downAt = 0L
            v.setOnTouchListener { _, e ->
                when (e.actionMasked) {
                    MotionEvent.ACTION_DOWN -> { downX = e.rawX; downY = e.rawY; downAt = now(); r.down(downX, downY, downAt) }
                    MotionEvent.ACTION_UP -> {
                        r.up(e.rawX, e.rawY, now())
                        count.text = r.steps.count { it !is Step.Wait }.toString()
                        // Pass the touch on: the layer steps aside while it's replayed.
                        val last = r.steps.last()
                        val path = Path()
                        val ms = when (last) {
                            is Step.Tap -> { path.moveTo(last.x, last.y); last.holdMs }
                            is Step.Swipe -> { path.moveTo(last.x1, last.y1); path.lineTo(last.x2, last.y2); last.ms }
                            else -> 1L
                        }
                        setTouchable(v, p, false)
                        gesture(path, ms) { if (recorder === r) setTouchable(v, p, true) }
                    }
                }
                true
            }
            add(v, p)
            layer = v

            // The bar goes back on top of the layer.
            remove(barView)
            add(barView, barParams)
        }
        count = pill("") {}
        val (b, bp) = bar(rec, count, pill("✕") { recorder = null; closeAll() })
        barView = b
        barParams = bp
    }
}
