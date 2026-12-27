package com.tsuijunxi.markline.native_.graphic

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Test
import java.util.concurrent.atomic.AtomicInteger

class AndroidRetainedGlyphFontRegistryTest {
    @Test
    fun resolvesOnceOnlyInThePublishedGeneration() {
        val registry = AndroidRetainedGlyphFontRegistry()
        val calls = AtomicInteger()
        val font = Any()
        val pending = AndroidRetainedGlyphFontRegistry.PendingFont {
            calls.incrementAndGet()
            font
        }
        assertTrue(registry.publish(1, mapOf("system" to pending)))
        assertNull(registry.resolve("system", 2))
        assertNull(registry.resolve("absent", 1))
        assertEquals(0, calls.get())

        val results = arrayOfNulls<Any>(8)
        val threads = results.indices.map { i ->
            Thread { results[i] = registry.resolve("system", 1) }
        }
        threads.forEach { it.start() }
        threads.forEach { it.join() }
        results.forEach { assertSame(font, it) }
        assertEquals(1, calls.get())

        val next = Any()
        assertTrue(registry.publish(2, mapOf("system" to next)))
        assertNull(registry.resolve("system", 1))
        assertSame(next, registry.resolve("system", 2))
    }

    @Test
    fun unavailableFaceDoesNotRetryOnEveryDraw() {
        val registry = AndroidRetainedGlyphFontRegistry()
        var calls = 0
        val missing = AndroidRetainedGlyphFontRegistry.PendingFont {
            calls++
            null
        }
        assertTrue(registry.publish(1, mapOf("missing" to missing)))
        repeat(3) { assertNull(registry.resolve("missing", 1)) }
        assertEquals(1, calls)
    }
}
