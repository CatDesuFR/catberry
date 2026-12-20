package io.github.catdesufr.catberry.touch

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class MacroTest {
    private val m = Macro(
        "Farm", listOf(Step.Tap(100f, 200f), Step.Wait(500), Step.Swipe(10f, 20f, 300f, 400f, 250)), repeat = 3,
    )

    @Test fun savedAndLoaded() {
        val text = encodeMacros(listOf(m))
        assertEquals(listOf(m), decodeMacros(text))
        assertEquals(emptyList<Macro>(), decodeMacros("not json"))  // a broken file: start empty
    }

    @Test fun labels() {
        assertEquals("Tap 100, 200", Step.Tap(100f, 200f).label())
        assertEquals("Swipe 10, 20 → 300, 400 (250 ms)", Step.Swipe(10f, 20f, 300f, 400f, 250).label())
        assertEquals("Wait 0.5 s", Step.Wait(500).label())
        assertEquals("Wait 2 s", Step.Wait(2000).label())
    }

    @Test fun playsInOrderAndRepeats() {
        val p = Player(m.steps, repeat = 2)
        val got = generateSequence { p.next() }.toList()
        assertEquals(m.steps + m.steps, got)
        assertNull(p.next())
        assertEquals(2, p.round)
    }

    @Test fun foreverUntilStopped() {
        val p = Player(listOf(Step.Tap(1f, 1f)), repeat = 0)
        repeat(1000) { assertTrue(p.next() != null) }
        p.stop()
        assertNull(p.next())
    }

    @Test fun emptyMacroPlaysNothing() {
        assertNull(Player(emptyList(), repeat = 0).next())  // never spins forever
    }

    @Test fun recordsTapsSwipesAndPauses() {
        val r = Recorder(slopPx = 24f)
        r.down(100f, 100f, 0); r.up(102f, 101f, 60)        // a tap
        r.down(500f, 500f, 1060); r.up(500f, 900f, 1360)   // a swipe, 1 s later
        r.down(50f, 50f, 1380); r.up(50f, 50f, 1420)       // a tap right after: no tiny wait
        assertEquals(
            listOf(
                Step.Tap(100f, 100f, 60), Step.Wait(1000),
                Step.Swipe(500f, 500f, 500f, 900f, 300), Step.Tap(50f, 50f, 40),
            ),
            r.steps,
        )
    }

    @Test fun clickerPlan() {
        // ac: a tap every 1/rate s; the hold is part of the interval.
        assertEquals(listOf(Step.Tap(5f, 6f, 20), Step.Wait(80)), clicker(5f, 6f, perSecond = 10f))
        // Faster than the phone can tap: clamped to 25 taps a second.
        assertEquals(listOf(Step.Tap(5f, 6f, 20), Step.Wait(20)), clicker(5f, 6f, perSecond = 1000f))
        assertEquals(listOf(Step.Tap(5f, 6f, 20), Step.Wait(1980)), clicker(5f, 6f, perSecond = 0.5f))
    }
}
