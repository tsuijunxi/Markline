//
//  MarklineCorpusImageProbe.kt
//  Markline
//
//  Created by tsuijunxi on 11/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.app.Activity
import android.graphics.Bitmap
import android.graphics.Rect
import android.graphics.drawable.BitmapDrawable
import android.os.Looper
import android.os.SystemClock
import android.view.InputDevice
import android.view.MotionEvent
import android.view.View
import android.view.ViewGroup
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.MarklineActivateEvent
import com.tsuijunxi.markline.api.MarklineDefaultActionKind
import com.tsuijunxi.markline.api.MarklineDocument
import com.tsuijunxi.markline.api.MarklineEvent
import com.tsuijunxi.markline.api.MarklineEventDisposition
import com.tsuijunxi.markline.api.MarklineEventTargetRole
import com.tsuijunxi.markline.api.MarklineView
import com.tsuijunxi.markline.api.MarklineViewListener
import com.tsuijunxi.markline.native_.plugin.CustomImageView
import com.tsuijunxi.markline.native_.utils.RetryImageLayout
import org.json.JSONArray
import org.json.JSONObject
import java.util.concurrent.Callable
import java.util.concurrent.CountDownLatch
import java.util.concurrent.ExecutionException
import java.util.concurrent.FutureTask
import java.util.concurrent.TimeUnit
import kotlin.math.ceil

/** Image resources are independent of activation roles: a linked image remains a LINK in a11y. */
internal object MarklineCorpusImageProbe {
    const val IMAGE_URL = "images/fixture.png"
    const val LINKED_HREF = "https://example.org/exhibition/record"
    const val LINKED_SOURCE = "START_LINKED_IMAGE\n\n[![Fixture image](images/fixture.png)](https://example.org/exhibition/record)\n\nEND_LINKED_IMAGE\n"

    data class Resource(val host: RetryImageLayout, val url: String, val alt: String, val width: Float, val height: Float)

    // QA-only inspection; production callers do not receive attachment wrappers.
    @Suppress("UNCHECKED_CAST")
    fun attachments(document: MarklineDocument): List<com.tsuijunxi.markline.native_.utils.IView> =
        MarklineDocument::class.java.getDeclaredField("customViewList").let { field ->
            field.isAccessible = true
            field.get(document) as List<com.tsuijunxi.markline.native_.utils.IView>
        }

    fun owners(document: MarklineDocument): List<CustomImageView> = attachments(document).filterIsInstance<CustomImageView>()

    fun warmup(activity: Activity, document: MarklineDocument, deadline: Long, prepare: (String) -> Unit) {
        // Decode before getAndroidView starts the real loader; no a11y role determines which resources exist.
        owners(document).forEach { prepare(field(it, "src")) }
        val resources = read(activity, document)
        val expires = minOf(deadline, SystemClock.elapsedRealtime() + 10_000L)
        while (SystemClock.elapsedRealtime() < expires) {
            if (main { resources.all { it.host.imageView.drawable != null } }) return
            Thread.sleep(15)
        }
        throw IllegalStateException("Image resource warmup did not install every fixture drawable")
    }

    fun read(activity: Activity, document: MarklineDocument, mountedRoot: MarklineView? = null): List<Resource> = main {
        val density = activity.resources.displayMetrics.density
        val mounted = if (mountedRoot == null) emptyList() else hosts(mountedRoot)
        val used = mutableSetOf<RetryImageLayout>()
        owners(document).map { owner ->
            check(owner.getViewWidth().isFinite() && owner.getViewWidth() > 0.0 && owner.getViewHeight().isFinite() && owner.getViewDepth().isFinite() && owner.getViewHeight() + owner.getViewDepth() > 0.0) { "Invalid image publication dimensions" }
            val ownHost = owner.getAndroidView(activity) as RetryImageLayout
            val url = field(ownHost, "sourceUrl")
            val alt = field(ownHost, "altText")
            val host = mounted.firstOrNull { it === ownHost && it !in used } ?: mounted.firstOrNull { it !in used && field(it, "sourceUrl") == url && field(it, "altText") == alt } ?: ownHost
            used.add(host)
            if (host.parent == null) {
                // Export a measured real host even before mounting; attached hosts keep their actual layout.
                val width = ceil(owner.getViewWidth() * density).toInt().coerceAtLeast(1)
                val height = ceil((maxOf(0.0, owner.getViewHeight()) + maxOf(0.0, owner.getViewDepth())) * density).toInt().coerceAtLeast(1)
                host.measure(View.MeasureSpec.makeMeasureSpec(width, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(height, View.MeasureSpec.EXACTLY))
                host.layout(0, 0, width, height)
            }
            check(url.isNotEmpty() && host.width > 0 && host.height > 0) { "Invalid native image resource host" }
            Resource(host, url, alt, host.width / density, host.height / density)
        }
    }

    fun export(activity: Activity, document: MarklineDocument, mountedRoot: MarklineView? = null): JSONArray = JSONArray().also { output -> read(activity, document, mountedRoot).forEach { image -> output.put(JSONObject().put("alt", image.alt).put("url", image.url).put("width", image.width).put("height", image.height)) } }

    fun documentY(resource: Resource, root: MarklineView): Float = main {
        if (!resource.host.isAttachedToWindow) return@main resource.host.translationY / root.resources.displayMetrics.density
        val imagePosition = IntArray(2)
        val rootPosition = IntArray(2)
        resource.host.getLocationInWindow(imagePosition)
        root.getLocationInWindow(rootPosition)
        (imagePosition[1] - rootPosition[1]) / root.resources.displayMetrics.density
    }

    fun isVisibleLoaded(resource: Resource, expected: Bitmap): Boolean = main {
        val visible = Rect()
        val drawable = resource.host.imageView.drawable as? BitmapDrawable
        resource.host.imageView.isShown && resource.host.imageView.getGlobalVisibleRect(visible) && !visible.isEmpty && drawable != null && drawable.bitmap.sameAs(expected)
    }

    fun clickLinkedImage(root: MarklineView, document: MarklineDocument, resource: Resource, expectedHref: String, expectedBitmap: Bitmap): JSONObject {
        check(Looper.myLooper() != Looper.getMainLooper())
        check(isVisibleLoaded(resource, expectedBitmap)) { "Linked image fixture is not actually visible/loaded" }
        val ready = CountDownLatch(1)
        var activation: MarklineActivateEvent? = null
        val point = main {
            root.setListener(object : MarklineViewListener {
                override fun onEvent(view: MarklineView, event: MarklineEvent): MarklineEventDisposition {
                    if (event is MarklineActivateEvent) { activation = event; ready.countDown(); return MarklineEventDisposition.PREVENT_DEFAULT }
                    return MarklineEventDisposition.CONTINUE
                }
            })
            val visible = Rect()
            check(resource.host.imageView.getLocalVisibleRect(visible) && !visible.isEmpty)
            val position = IntArray(2)
            resource.host.imageView.getLocationOnScreen(position)
            floatArrayOf(position[0] + visible.exactCenterX(), position[1] + visible.exactCenterY())
        }
        try {
            val downTime = SystemClock.uptimeMillis()
            for (action in listOf(MotionEvent.ACTION_DOWN, MotionEvent.ACTION_UP)) {
                val event = MotionEvent.obtain(downTime, SystemClock.uptimeMillis(), action, point[0], point[1], 0)
                event.source = InputDevice.SOURCE_TOUCHSCREEN
                try { InstrumentationRegistry.getInstrumentation().sendPointerSync(event) } finally { event.recycle() }
                if (action == MotionEvent.ACTION_DOWN) Thread.sleep(30)
            }
            check(ready.await(3, TimeUnit.SECONDS)) { "Linked image tap did not dispatch activation" }
            val event = requireNotNull(activation)
            check(event.target.role == MarklineEventTargetRole.LINK && event.target.url == expectedHref) { "Linked image activation role=${event.target.role} url=${event.target.url}, expected href=$expectedHref" }
            val decision = main {
                val probe = requireNotNull(document.createActivateEvent(event.documentPoint.x, event.documentPoint.y))
                requireNotNull(document.completeActivateEvent(probe, MarklineEventDisposition.CONTINUE))
            }
            check(decision.kind == MarklineDefaultActionKind.NAVIGATE_LINK && decision.shouldExecute && decision.target.url == expectedHref) { "Linked image did not resolve NAVIGATE_LINK for the expected href" }
            check(isVisibleLoaded(resource, expectedBitmap)) { "Link activation replaced or unloaded the image asset" }
            return JSONObject().put("resourceUrl", resource.url).put("alt", resource.alt).put("activationRole", event.target.role.name).put("activationUrl", event.target.url).put("defaultAction", decision.kind.name).put("assetLoadedAfterClick", true)
        } finally { main { root.setListener(null) } }
    }

    private fun hosts(view: View): List<RetryImageLayout> = if (view is RetryImageLayout) listOf(view) else if (view is ViewGroup) (0 until view.childCount).flatMap { hosts(view.getChildAt(it)) } else emptyList()

    private fun field(owner: Any, name: String): String = owner.javaClass.getDeclaredField(name).let { field -> field.isAccessible = true; field.get(owner) as String }

    private fun <T> main(block: () -> T): T {
        if (Looper.myLooper() == Looper.getMainLooper()) return block()
        val task = FutureTask(Callable<T> { block() })
        InstrumentationRegistry.getInstrumentation().runOnMainSync(task)
        return try { task.get() } catch (error: ExecutionException) {
            when (val cause = requireNotNull(error.cause)) { is Error -> throw cause; is Exception -> throw cause; else -> throw IllegalStateException(cause) }
        }
    }
}
