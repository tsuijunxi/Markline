//
//  SamplePaintDiagnostics.kt
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.diagnostics

import android.view.View
import androidx.annotation.RestrictTo
import com.tsuijunxi.markline.BuildConfig
import com.tsuijunxi.markline.api.MarklineDocument
import java.io.Closeable
import java.lang.ref.WeakReference
import java.util.WeakHashMap

/** Sample diagnostics only. No observer, clock reads or callbacks execute in Release. */
@RestrictTo(RestrictTo.Scope.LIBRARY_GROUP)
object SamplePaintDiagnostics {
    private class Registration(val root: View, val callback: (Boolean, Long) -> Unit, val onInstall: (() -> Unit)?) : Closeable {
        override fun close() { synchronized(observers) { if (observers[root]?.get() === this) observers.remove(root) } }
    }
    // Neither the root nor its callback can be retained by this process-global registry.
    private val observers = WeakHashMap<View, WeakReference<Registration>>()

    fun observe(root: View, onInstall: (() -> Unit)? = null, callback: (Boolean, Long) -> Unit): Closeable {
        if (!BuildConfig.DEBUG) return Closeable { }
        val entry = Registration(root, callback, onInstall)
        synchronized(observers) { observers[root] = WeakReference(entry) }
        return entry
    }

    internal fun paint(root: View?, mainHost: Boolean, action: () -> Boolean): Boolean {
        if (!BuildConfig.DEBUG) return action()
        val observer = synchronized(observers) {
            var current = root
            var found: Registration? = null
            while (current != null && found == null) {
                found = observers[current]?.get()
                current = current.parent as? View
            }
            found
        } ?: return action()
        val start = System.nanoTime()
        try { return action() }
        finally { observer.callback(mainHost, System.nanoTime() - start) }
    }

    internal fun installed(root: View) {
        if (BuildConfig.DEBUG) synchronized(observers) { observers[root]?.get()?.onInstall?.invoke() }
    }

    fun fixedRefillLead(view: com.tsuijunxi.markline.api.MarklinePlaybackView, seconds: Double) {
        if (BuildConfig.DEBUG) view.sampleRefillLeadSeconds = seconds.takeIf { it.isFinite() && it >= 0 }
    }

    // Query existing immutable geometry after the calibration run. No extra parse/build.
    fun visiblePlaybackUnits(document: MarklineDocument): Double {
        if (!BuildConfig.DEBUG) return 0.0
        val total = playbackUnits(document)
        var low = 0.0; var high = total
        repeat(26) {
            val middle = (low + high) * 0.5
            if (document.advancePlaybackProgress(0.0, middle, null) >= total) high = middle else low = middle
        }
        return high
    }

    fun playbackUnits(document: MarklineDocument): Double =
        if (BuildConfig.DEBUG) document.playbackFrame(0.0, includeText = false).total else 0.0
}
