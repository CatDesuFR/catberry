package io.github.catdesufr.catberry.touch

import android.accessibilityservice.AccessibilityService
import android.accessibilityservice.GestureDescription
import android.annotation.SuppressLint
import android.content.Context
import android.content.Intent
import android.graphics.Color
import android.graphics.Path
import android.graphics.PixelFormat
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.provider.Settings
import android.view.Gravity
import android.view.MotionEvent
import android.view.View
import android.view.WindowManager
import android.view.accessibility.AccessibilityEvent
import android.widget.LinearLayout
import android.widget.TextView
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

/**
 * Taps and swipes for ac and mtools: an accessibility service (the only way
 * an app can touch other apps without root) plus floating controls drawn as
 * accessibility overlays (no extra "draw over apps" permission needed).
 * Each app declares its own subclass in its manifest.
 */
open class TouchService : AccessibilityService() {
    companion object {
        private val _current = MutableStateFlow<TouchService?>(null)
        /** The running service: null until the person turns it on in Accessibility settings. */
        val current: StateFlow<TouchService?> = _current

        fun accessibilitySettings() = Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)

        /** App info: where Android 13+ hides "Allow restricted settings" for apps not from a store. */
        fun appInfo(ctx: Context) = Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:${ctx.packageName}"))
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
    }

    private val handler = Handler(Looper.getMainLooper())
    private lateinit var wm: WindowManager
    private var player: Player? = null
    private val _playing = MutableStateFlow(false)
    val playing: StateFlow<Boolean> = _playing
    private var onFinished: (() -> Unit)? = null

    override fun onServiceConnected() {
        wm = getSystemService(WINDOW_SERVICE) as WindowManager
        _current.value = this
    }

    override fun onUnbind(intent: Intent?): Boolean {
        closeAll()
        _current.value = null
        return super.onUnbind(intent)
    }

    override fun onDestroy() {
        closeAll()
        if (_current.value === this) _current.value = null
        super.onDestroy()
    }

    override fun onAccessibilityEvent(event: AccessibilityEvent?) {}
    override fun onInterrupt() {}

    // ------------------------------------------------------------ playing

    /** Plays [steps] [repeat] times (0 = until [stop]); [beforeStep] can hide overlays in the way. */
    fun play(steps: List<Step>, repeat: Int, finished: () -> Unit = {}) {
        stop()
        player = Player(steps, repeat)
        onFinished = finished
        _playing.value = true
        next()
    }

    fun stop() {
        player?.stop()
        player = null
        handler.removeCallbacksAndMessages(null)
        if (_playing.value) {
            _playing.value = false
            onFinished?.invoke()
        }
        onFinished = null
    }

    private fun next() {
        val p = player ?: return
        when (val s = p.next()) {
            null -> stop()
            is Step.Wait -> handler.postDelayed({ if (player === p) next() }, s.ms)
            is Step.Tap -> gesture(Path().apply { moveTo(s.x, s.y) }, s.holdMs) { if (player === p) next() }
            is Step.Swipe -> gesture(Path().apply { moveTo(s.x1, s.y1); lineTo(s.x2, s.y2) }, s.ms) { if (player === p) next() }
        }
    }

    /** One stroke; [then] runs when it's done (or was cut short by a real touch). */
    fun gesture(path: Path, ms: Long, then: () -> Unit) {
        val g = GestureDescription.Builder().addStroke(GestureDescription.StrokeDescription(path, 0, ms.coerceIn(1, 60_000))).build()
        val sent = dispatchGesture(g, object : GestureResultCallback() {
            override fun onCompleted(d: GestureDescription?) { handler.post(then) }
            override fun onCancelled(d: GestureDescription?) { handler.post(then) }
        }, null)
        if (!sent) handler.postDelayed(then, ms)
    }

    // ------------------------------------------------------------ overlays

    private val windows = mutableListOf<View>()

    fun dp(v: Float) = v * resources.displayMetrics.density

    fun params(w: Int, h: Int, x: Int, y: Int, touchable: Boolean = true) = WindowManager.LayoutParams(
        w, h, WindowManager.LayoutParams.TYPE_ACCESSIBILITY_OVERLAY,
        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS or
            (if (touchable) 0 else WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE),
        PixelFormat.TRANSLUCENT,
    ).apply {
        gravity = Gravity.TOP or Gravity.START
        this.x = x
        this.y = y
    }

    fun add(view: View, p: WindowManager.LayoutParams) {
        wm.addView(view, p)
        windows += view
    }

    fun remove(view: View) {
        if (windows.remove(view)) runCatching { wm.removeView(view) }
    }

    fun update(view: View, p: WindowManager.LayoutParams) {
        if (view in windows) runCatching { wm.updateViewLayout(view, p) }
    }

    fun setTouchable(view: View, p: WindowManager.LayoutParams, touchable: Boolean) {
        p.flags = if (touchable) p.flags and WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE.inv()
        else p.flags or WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE
        update(view, p)
    }

    /** Closes every floating control (and stops playing). */
    open fun closeAll() {
        stop()
        windows.toList().forEach { remove(it) }
    }

    fun pill(text: String, onClick: () -> Unit) = TextView(this).apply {
        this.text = text
        setTextColor(Color.WHITE)
        textSize = 16f
        gravity = Gravity.CENTER
        minWidth = dp(44f).toInt()
        setPadding(dp(12f).toInt(), dp(8f).toInt(), dp(12f).toInt(), dp(8f).toInt())
        setOnClickListener { onClick() }
    }

    /**
     * A draggable bar of buttons, top left to start with. Dragging on the
     * bar's gaps moves it; tapping a button presses it.
     */
    @SuppressLint("ClickableViewAccessibility")
    fun bar(vararg buttons: View): Pair<LinearLayout, WindowManager.LayoutParams> {
        val layout = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL
            background = GradientDrawable().apply { cornerRadius = dp(24f); setColor(0xE61E1A2E.toInt()); setStroke(dp(1f).toInt(), 0xFFB98CFF.toInt()) }
            setPadding(dp(6f).toInt(), dp(2f).toInt(), dp(6f).toInt(), dp(2f).toInt())
            buttons.forEach { addView(it) }
        }
        val p = params(WindowManager.LayoutParams.WRAP_CONTENT, WindowManager.LayoutParams.WRAP_CONTENT, dp(16f).toInt(), dp(120f).toInt())
        draggable(layout, p) {}
        buttons.forEach { b -> draggable(b, p) { b.performClick() } }
        add(layout, p)
        return layout to p
    }

    /** Lets [view]'s window be dragged; a touch that doesn't move is [onTap]. */
    @SuppressLint("ClickableViewAccessibility")
    fun draggable(view: View, p: WindowManager.LayoutParams, onMoved: () -> Unit = {}, onTap: () -> Unit) {
        var sx = 0f; var sy = 0f; var px = 0; var py = 0; var moved = false
        val window = generateSequence(view) { it.parent as? View }.last()
        view.setOnTouchListener { _, e ->
            when (e.actionMasked) {
                MotionEvent.ACTION_DOWN -> { sx = e.rawX; sy = e.rawY; px = p.x; py = p.y; moved = false }
                MotionEvent.ACTION_MOVE -> {
                    if (moved || Math.hypot((e.rawX - sx).toDouble(), (e.rawY - sy).toDouble()) > dp(8f)) {
                        moved = true
                        p.x = px + (e.rawX - sx).toInt()
                        p.y = py + (e.rawY - sy).toInt()
                        update(window, p)
                        onMoved()
                    }
                }
                MotionEvent.ACTION_UP -> if (!moved) onTap()
            }
            true
        }
    }

    /** Milliseconds since boot, for timing recorded touches. */
    fun now() = SystemClock.uptimeMillis()
}
