//
//  MarklineRenderCorpusTest.kt
//  Markline
//
//  Created by tsuijunxi on 11/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.app.Activity
import android.app.Application
import android.content.Intent
import android.graphics.Bitmap
import android.graphics.BitmapFactory
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Paint
import android.graphics.Rect
import android.net.Uri
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Log
import android.util.Base64
import android.util.TypedValue
import android.view.View
import android.view.PixelCopy
import android.view.ViewGroup
import android.view.ViewTreeObserver
import android.view.WindowManager
import android.webkit.WebResourceError
import android.webkit.WebResourceRequest
import android.webkit.WebResourceResponse
import android.webkit.WebView
import android.webkit.WebViewClient
import android.widget.FrameLayout
import android.widget.HorizontalScrollView
import android.widget.ImageView
import android.widget.ScrollView
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.api.IImageLoader
import com.tsuijunxi.markline.api.MarklineAccessibilityRole
import com.tsuijunxi.markline.api.MarklineBlockContainerKind
import com.tsuijunxi.markline.api.MarklineDocument
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklineParam
import com.tsuijunxi.markline.api.MarklineView
import org.json.JSONArray
import org.json.JSONObject
import org.json.JSONTokener
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import java.io.ByteArrayInputStream
import java.io.File
import java.io.IOException
import java.net.URLConnection
import java.nio.charset.CodingErrorAction
import java.security.MessageDigest
import java.text.Normalizer
import java.util.concurrent.Callable
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.CountDownLatch
import java.util.concurrent.ExecutionException
import java.util.concurrent.FutureTask
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicReference
import java.util.concurrent.atomic.AtomicBoolean
import kotlin.math.abs
import kotlin.math.roundToInt

/** Test APK assets root must map to scripts/tests/render_corpus, including manifest.json. */
@RunWith(AndroidJUnit4::class)
class MarklineRenderCorpusTest {
    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private val assets get() = instrumentation.context.assets
    private val density get() = instrumentation.targetContext.resources.displayMetrics.density

    @Test fun testStaticCorpusAgainstWebView() {
        check(android.os.Looper.myLooper() != android.os.Looper.getMainLooper())
        val manifestPath = InstrumentationRegistry.getArguments().getString("corpusManifest") ?: "manifest.json"
        val manifest = JSONObject(readUtf8(assetBytes(manifestPath)))
        val cases = manifest.getJSONArray("cases")
        val failures = mutableListOf<String>()
        expect(manifest.getInt("schemaVersion") == 1, "manifest.schemaVersion must be 1", failures)
        expect(manifest.getInt("width") == 360, "manifest.width must be 360", failures)
        expect(manifest.getInt("fontSize") == 16, "manifest.fontSize must be 16", failures)
        expect(cases.length() == 20, "Expected 20 corpus cases, found ${cases.length()}", failures)
        val root = File(requireNotNull(instrumentation.targetContext.getExternalFilesDir(null)), "markline-corpus/static")
        check(root.isDirectory || root.mkdirs()) { "Cannot create $root" }
        val context = instrumentation.targetContext
        MarklineEngine.init(context.applicationContext as Application)
        val activity = instrumentation.startActivitySync(Intent(context, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as Activity
        onMain { activity.window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON) }
        val results = JSONArray()
        val ids = mutableSetOf<String>()
        try {
            for (index in 0 until cases.length()) {
                val fixture = cases.getJSONObject(index)
                val id = fixture.getString("id")
                val safe = id.matches(Regex("[A-Za-z0-9][A-Za-z0-9._-]*")) && id != "." && id != ".."
                val unique = ids.add(id)
                val directory = File(root, if (safe && unique) id else "invalid-case-$index")
                val errors = CopyOnWriteArrayList<String>()
                expect(safe && unique, "Unsafe or duplicate case id: $id", errors)
                val started = SystemClock.elapsedRealtime()
                attempt("case execution", errors) { runStaticCase(activity, fixture, directory, errors) }
                val result = JSONObject().put("id", id).put("elapsedMs", SystemClock.elapsedRealtime() - started).put("errors", JSONArray(errors))
                results.put(result)
                failures.addAll(errors.map { "$id: $it" })
                Log.i(TAG, "$id finished with ${errors.size} errors; artifacts=$directory")
            }
        } finally {
            onMain { activity.finish() }
            File(root, "results.json").writeText(JSONObject().put("schemaVersion", 1).put("cases", results).put("errors", JSONArray(failures)).toString(2), Charsets.UTF_8)
        }
        assertTrue("Static corpus failed; artifacts=$root\n${failures.joinToString("\n")}", failures.isEmpty())
    }

    @Test fun testScrolledViewportCaptureRegression() {
        val context = instrumentation.targetContext
        val activity = instrumentation.startActivitySync(Intent(context, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as Activity
        val directory = File(requireNotNull(context.getExternalFilesDir(null)), "markline-corpus/static-harness")
        check(directory.isDirectory || directory.mkdirs())
        val errors = CopyOnWriteArrayList<String>()
        val captures = JSONArray()
        val deadline = SystemClock.elapsedRealtime() + CASE_TIMEOUT_MS
        var browser: WebView? = null
        try {
            onMain { activity.window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON) }
            val scroll = onMain { ScrollView(activity).apply { setBackgroundColor(Color.WHITE); install(activity, this) } }
            awaitLayout(scroll, deadline)
            val bandHeight = onMain { scroll.height }
            onMain {
                val bands = object : View(activity) {
                    override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
                        // ScrollView supplies UNSPECIFIED height; a plain View otherwise measures to zero.
                        setMeasuredDimension(resolveSize((360f * density).roundToInt(), widthMeasureSpec), 3 * bandHeight)
                    }
                    override fun onDraw(canvas: Canvas) {
                        val paint = Paint()
                        for ((index, color) in listOf(Color.RED, Color.GREEN, Color.BLUE).withIndex()) {
                            paint.color = color
                            canvas.drawRect(0f, (index * bandHeight).toFloat(), width.toFloat(), ((index + 1) * bandHeight).toFloat(), paint)
                        }
                    }
                }
                scroll.addView(bands, ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 3 * bandHeight))
            }
            awaitLayout(scroll, deadline)
            val nativeMaximum = onMain {
                val content = scroll.getChildAt(0)
                check(content.measuredHeight == 3 * bandHeight && content.height == 3 * bandHeight && scroll.height == bandHeight) { "Native color bands did not measure/layout as three viewports: ${viewportState(scroll)}" }
                (content.height - scroll.height).also { check(it == 2 * bandHeight && it > 0) { "Unexpected native regression scroll range: $it" } }
            }
            val nativeCaptures = capturePositions(scroll, directory, "native", deadline, errors) { nativeMaximum }
            captures.put(JSONObject().put("kind", "native").put("expectedContentHeightPx", 3 * bandHeight).put("expectedMaxScrollY", 2 * bandHeight).put("captures", nativeCaptures))
            assertCaptureColors(directory, "native", errors)
            val finished = CountDownLatch(1)
            val web = onMain {
                WebView(activity).apply {
                    browser = this
                    settings.javaScriptEnabled = true
                    settings.useWideViewPort = false
                    settings.blockNetworkLoads = true
                    webViewClient = object : WebViewClient() { override fun onPageFinished(view: WebView, url: String) { finished.countDown() } }
                    install(activity, this)
                    loadDataWithBaseURL("https://capture.invalid/", "<!doctype html><html><head><meta name='viewport' content='width=device-width,initial-scale=1'><style>html,body{margin:0;padding:0}section{height:100vh}</style></head><body><section style='background:#ff0000'></section><section style='background:#00ff00'></section><section style='background:#0000ff'></section></body></html>", "text/html", "UTF-8", null)
                }
            }
            awaitLayout(web, deadline)
            check(finished.await(remaining(deadline, 10_000L), TimeUnit.MILLISECONDS)) { "Regression WebView did not finish" }
            val dimensions = JSONObject(decodeJsString(evaluate(web, "JSON.stringify({height:document.documentElement.scrollHeight,viewport:innerHeight})", deadline)))
            val maximum = ((dimensions.getDouble("height") - dimensions.getDouble("viewport")) * density).roundToInt()
            val webCaptures = capturePositions(web, directory, "web", deadline, errors) { maximum }
            captures.put(JSONObject().put("kind", "web").put("captures", webCaptures))
            assertCaptureColors(directory, "web", errors)
        } finally {
            onMain { browser?.let { (it.parent as? ViewGroup)?.removeView(it); it.destroy() }; activity.finish() }
            File(directory, "results.json").writeText(JSONObject().put("captures", captures).put("errors", JSONArray(errors)).toString(2), Charsets.UTF_8)
        }
        assertTrue("Scrolled viewport regression failed; artifacts=$directory\n${errors.joinToString("\n")}", errors.isEmpty())
    }

    private fun assertCaptureColors(directory: File, prefix: String, errors: MutableList<String>) {
        for ((position, expected) in listOf("top" to Color.RED, "middle" to Color.GREEN, "bottom" to Color.BLUE)) {
            val bitmap = requireNotNull(BitmapFactory.decodeFile(File(directory, "$prefix-$position.png").absolutePath))
            try {
                val actual = bitmap.getPixel(bitmap.width / 2, bitmap.height / 2)
                expect(actual == expected, "$prefix-$position center pixel expected=${Integer.toHexString(expected)} actual=${Integer.toHexString(actual)}", errors)
            } finally { bitmap.recycle() }
        }
    }

    @Test fun testLinkedImageResourceAndHref() {
        val context = instrumentation.targetContext
        MarklineEngine.init(context.applicationContext as Application)
        val activity = instrumentation.startActivitySync(Intent(context, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) as Activity
        val folder = File(requireNotNull(context.getExternalFilesDir(null)), "markline-corpus/static-harness/linked-image")
        check(folder.isDirectory || folder.mkdirs())
        val errors = CopyOnWriteArrayList<String>()
        val output = emptyNative("linked-image").put("sourceSha256", sha256(MarklineCorpusImageProbe.LINKED_SOURCE.toByteArray(Charsets.UTF_8)))
        val previous = requireNotNull(MarklineEngine.getImageLoader())
        val offline = OfflineImages("linked-image.md", errors)
        val deadline = SystemClock.elapsedRealtime() + CASE_TIMEOUT_MS
        var initial: MarklineDocument? = null
        var document: MarklineDocument? = null
        var view: MarklineView? = null
        try {
            onMain { activity.window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON); MarklineEngine.registerImageLoader(offline) }
            attempt("linked image regression", errors) {
                val expected = offline.prepare(MarklineCorpusImageProbe.IMAGE_URL)
                fun build(): MarklineDocument = requireNotNull(MarklineEngine.buildDocument(MarklineParam(MarklineCorpusImageProbe.LINKED_SOURCE, MLSize(360f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))))
                val first = build()
                initial = first
                MarklineCorpusImageProbe.warmup(activity, first, deadline) { offline.prepare(it) }
                val built = build()
                document = built
                first.close()
                val scroll = onMain {
                    view = MarklineView(activity).apply { check(adoptDocument(built.retain())) }
                    ScrollView(activity).apply { setBackgroundColor(Color.WHITE); addView(requireNotNull(view), ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)); install(activity, this) }
                }
                awaitLayout(scroll, deadline)
                awaitFrames(scroll, deadline)
                val resource = MarklineCorpusImageProbe.read(activity, built, requireNotNull(view)).single()
                check(resource.url == MarklineCorpusImageProbe.IMAGE_URL) { "Image resource URL was replaced by its link href: ${resource.url}" }
                waitUntil("Linked fixture was not loaded", deadline) { MarklineCorpusImageProbe.isVisibleLoaded(resource, expected.bitmap) }
                readNative(activity, built, output, errors)
                output.put("linkedImage", MarklineCorpusImageProbe.clickLinkedImage(requireNotNull(view), built, resource, MarklineCorpusImageProbe.LINKED_HREF, expected.bitmap))
                saveViewport(scroll, File(folder, "linked-loaded.png"), errors, deadline)
            }
        } finally {
            onMain { view?.release(); activity.finish(); MarklineEngine.registerImageLoader(previous) }
            document?.close()
            initial?.close()
            output.put("errors", JSONArray(errors))
            File(folder, "native.json").writeText(output.toString(2), Charsets.UTF_8)
        }
        assertTrue("Linked image regression failed; artifacts=$folder\n${errors.joinToString("\n")}", errors.isEmpty())
    }

    private fun runStaticCase(activity: Activity, fixture: JSONObject, directory: File, errors: MutableList<String>) {
        val id = fixture.getString("id")
        val native = emptyNative(id)
        var web = JSONObject().put("id", id).put("sourceSha256", "")
        var document: MarklineDocument? = null
        var nativeView: MarklineView? = null
        var webView: WebView? = null
        val previousLoader = requireNotNull(MarklineEngine.getImageLoader()) { "Sample Application must register its image loader before this test" }
        val offline = OfflineImages(fixture.getString("markdown"), errors)
        val deadline = SystemClock.elapsedRealtime() + CASE_TIMEOUT_MS
        check(directory.isDirectory || directory.mkdirs()) { "Cannot create $directory" }
        try {
            onMain { MarklineEngine.registerImageLoader(offline) }
            val source = attempt("read/hash source", errors) {
                val bytes = assetBytes(fixture.getString("markdown"))
                val sha = sha256(bytes)
                native.put("sourceSha256", sha)
                web.put("sourceSha256", sha)
                expect(bytes.size in 8192..16384, "Source length ${bytes.size} is outside 8-16 KiB", errors)
                expect(sha == fixture.getString("sha256"), "Source SHA-256 expected=${fixture.getString("sha256")} actual=$sha", errors)
                expect(fixture.getString("title").isNotBlank(), "Fixture title is empty", errors)
                fixture.getJSONArray("features")
                fixture.getJSONArray("sentinels")
                readUtf8(bytes)
            }
            if (source != null) {
                document = attempt("background native build", errors) {
                    check(android.os.Looper.myLooper() != android.os.Looper.getMainLooper())
                    requireNotNull(MarklineEngine.buildDocument(MarklineParam(source, MLSize(360f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP)))) { "buildDocument returned null" }
                }
            }
            val initial = document
            if (initial != null && source != null && MarklineCorpusImageProbe.owners(initial).isNotEmpty()) {
                attempt("prepare offline image geometry", errors) {
                    MarklineCorpusImageProbe.warmup(activity, initial, deadline) { offline.prepare(it) }
                    document = requireNotNull(MarklineEngine.buildDocument(MarklineParam(source, MLSize(360f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP))))
                    initial.close()
                }
            }
            val built = document
            if (built != null) {
                attempt("native semantics/geometry", errors) { readNative(activity, built, native, errors) }
                attempt("native mount", errors) {
                    val scroll = onMain {
                        MarklineView(activity).let { view ->
                            nativeView = view
                            view.setPadding(0, 0, 0, 0)
                            view.adoptDocument(built.retain())
                            ScrollView(activity).apply {
                                setBackgroundColor(Color.WHITE)
                                setPadding(0, 0, 0, 0)
                                isFillViewport = false
                                isSmoothScrollingEnabled = false
                                addView(view, ViewGroup.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT))
                                install(activity, this)
                            }
                        }
                    }
                    native.put("viewport", onMain { viewportState(scroll) })
                    awaitLayout(scroll, deadline)
                    native.put("viewport", onMain { viewportState(scroll) })
                    awaitFrames(scroll, deadline)
                    attempt("native mounted hosts", errors) { onMain { validateMounted(requireNotNull(nativeView), built, errors) } }
                    attempt("native displayed fixture images", errors) { validateNativeImages(activity, scroll, requireNotNull(nativeView), built, offline, directory, deadline, errors) }
                    native.put("images", MarklineCorpusImageProbe.export(activity, built, requireNotNull(nativeView)))
                    native.put("imageFixtures", offline.report())
                    native.put("captures", capturePositions(scroll, directory, "native", deadline, errors) {
                        onMain { (scroll.getChildAt(0).height - scroll.height).coerceAtLeast(0) }
                    })
                }
            }
            attempt("WebView reference", errors) {
                val finished = CountDownLatch(1)
                val html = assetPath(fixture.getString("html"))
                val url = "file:///android_asset/$html"
                val browser = onMain {
                    WebView(activity).apply {
                        webView = this
                        setBackgroundColor(Color.WHITE)
                        setPadding(0, 0, 0, 0)
                        settings.javaScriptEnabled = true
                        settings.defaultTextEncodingName = "UTF-8"
                        settings.textZoom = 100
                        settings.useWideViewPort = false
                        settings.loadWithOverviewMode = false
                        settings.allowFileAccess = true
                        settings.blockNetworkLoads = true
                        webViewClient = assetClient(url, finished, errors)
                        install(activity, this)
                        loadUrl(url)
                    }
                }
                awaitLayout(browser, deadline)
                check(finished.await(remaining(deadline, 20_000L), TimeUnit.MILLISECONDS)) { "onPageFinished timed out: $url" }
                val envelope = awaitReference(browser, deadline)
                web = envelope.getJSONObject("value").put("id", id).put("sourceSha256", native.getString("sourceSha256"))
                web.put("page", envelope.getJSONObject("page"))
                web.put("viewport", onMain { viewportState(browser) })
                attempt("WebView geometry/styles", errors) { validateWeb(web, errors) }
                attempt("semantic comparison", errors) { compareSemantics(native, web, fixture, errors) }
                attempt("web displayed fixture images", errors) { validateWebImages(browser, web, offline, directory, deadline, errors) }
                web.put("captures", capturePositions(browser, directory, "web", deadline, errors) {
                    val dimensions = evaluate(browser, "JSON.stringify({height:Math.max(document.documentElement.scrollHeight,document.body.scrollHeight),viewport:window.innerHeight})", deadline)
                    val bounds = JSONObject(decodeJsString(dimensions))
                    ((bounds.getDouble("height") - bounds.getDouble("viewport")).coerceAtLeast(0.0) * density).roundToInt()
                })
            }
        } finally {
            attempt("release views", errors) {
                onMain {
                    nativeView?.release()
                    webView?.let { browser ->
                        browser.stopLoading()
                        (browser.parent as? ViewGroup)?.removeView(browser)
                        browser.destroy()
                    }
                    activity.setContentView(FrameLayout(activity))
                }
            }
            attempt("close native document", errors) { document?.close() }
            onMain { MarklineEngine.registerImageLoader(previousLoader) }
            native.put("errors", JSONArray(errors))
            web.put("errors", JSONArray(errors))
            attempt("write native.json", errors) { File(directory, "native.json").writeText(native.toString(2), Charsets.UTF_8) }
            web.put("errors", JSONArray(errors))
            attempt("write web.json", errors) { File(directory, "web.json").writeText(web.toString(2), Charsets.UTF_8) }
        }
    }

    private fun emptyNative(id: String): JSONObject = JSONObject().put("id", id).put("sourceSha256", "").put("text", "").put("headings", JSONArray()).put("codes", JSONArray()).put("links", JSONArray()).put("tasks", JSONArray()).put("images", JSONArray()).put("height", 0).put("width", 0).put("containers", JSONArray()).put("errors", JSONArray())

    private fun readNative(activity: Activity, document: MarklineDocument, output: JSONObject, errors: MutableList<String>) {
        output.put("text", document.getRawContent().orEmpty()).put("height", document.getHeight()).put("width", document.getWidth())
        expect(document.getWidth() == 360 && document.getHeight() > 0, "Native document dimensions ${document.getWidth()} x ${document.getHeight()}", errors)
        val headings = JSONArray()
        document.getHeadings().forEachIndexed { index, heading ->
            headings.put(JSONObject().put("title", heading.title).put("level", heading.level))
            expect(heading.level in 1..6, "heading[$index] invalid level=${heading.level}", errors)
            rect("heading[$index]", heading.x, heading.y, heading.width, heading.height, errors)
        }
        output.put("headings", headings)
        val codes = JSONArray()
        document.getCodeBlocks().forEach { codes.put(JSONObject().put("language", it.codeLanguage).put("text", it.codeText)) }
        output.put("codes", codes)
        val nodes = document.getAccessibilityNodes()
        val links = JSONArray()
        nodes.filter { it.role == MarklineAccessibilityRole.LINK }.forEach { links.put(JSONObject().put("text", it.label.orEmpty()).put("url", it.url.orEmpty())) }
        output.put("links", links)
        val tasks = JSONArray()
        nodes.filter { it.role == MarklineAccessibilityRole.TASK }.forEach { tasks.put(JSONObject().put("checked", it.checked)) }
        output.put("tasks", tasks)
        output.put("images", MarklineCorpusImageProbe.export(activity, document))
        nodes.forEach { rect("accessibility[${it.nodeId}] ${it.role}", it.x, it.y, it.width, it.height, errors) }
        expect(nodes.isNotEmpty(), "No native accessibility nodes", errors)
        val containers = JSONArray()
        document.getBlockContainers().forEachIndexed { index, container ->
            rect("container[$index]", container.x, container.y, container.viewportWidth, container.viewportHeight, errors)
            expect(container.contentWidth.isFinite() && container.contentHeight.isFinite() && container.offsetX.isFinite() && container.offsetY.isFinite(), "container[$index] nonfinite content geometry", errors)
            expect(container.viewportWidth > 0f && container.viewportHeight > 0f && container.contentWidth >= container.viewportWidth - 1f && container.contentHeight >= 0f, "container[$index] invalid viewport/content extent", errors)
            expect(container.y >= -1f && container.y + container.viewportHeight <= document.getHeight() + 2f, "container[$index] lies outside native document", errors)
            expect(nodes.any { it.blockContainerIdentifier == container.identifier }, "container[$index] has no accessibility descendants", errors)
            containers.put(JSONObject().put("kind", container.kind.name).put("x", finiteJson(container.x)).put("y", finiteJson(container.y)).put("width", finiteJson(container.viewportWidth)).put("height", finiteJson(container.viewportHeight)).put("contentWidth", finiteJson(container.contentWidth)))
        }
        output.put("containers", containers)
    }

    private fun validateMounted(view: MarklineView, document: MarklineDocument, errors: MutableList<String>) {
        expect(view.isAttachedToWindow && view.width > 0 && view.height > 0, "MarklineView is not attached and laid out", errors)
        expect(abs(view.width / density - 360f) <= 1f, "Mounted native width=${view.width / density}", errors)
        val hosts = horizontalHosts(view)
        val containers = document.getBlockContainers()
        expect(hosts.size == containers.size, "Mounted horizontal hosts=${hosts.size}, native containers=${containers.size}", errors)
        containers.zip(hosts).forEachIndexed { index, pair ->
            val (spec, host) = pair
            expect(host.isAttachedToWindow && host.width > 0 && host.height > 0, "host[$index] not mounted", errors)
            val content = host.getChildAt(0)
            expect(content != null, "host[$index] has no content view", errors)
            if (content != null) expect(abs(content.width / density - maxOf(spec.contentWidth, spec.viewportWidth)) <= 2f, "host[$index] mounted content width=${content.width / density}, expected=${spec.contentWidth}", errors)
        }
    }

    private fun horizontalHosts(view: View): List<HorizontalScrollView> {
        if (view is HorizontalScrollView) return listOf(view)
        if (view !is ViewGroup) return emptyList()
        return (0 until view.childCount).flatMap { horizontalHosts(view.getChildAt(it)) }
    }

    private fun validateNativeImages(activity: Activity, scroll: ScrollView, view: MarklineView, document: MarklineDocument, offline: OfflineImages, directory: File, deadline: Long, errors: MutableList<String>) {
        MarklineCorpusImageProbe.read(activity, document, view).forEachIndexed { index, resource ->
            attempt("native image[$index]", errors) {
                val expected = offline.prepare(resource.url)
                val y = MarklineCorpusImageProbe.documentY(resource, view)
                onMain { scroll.scrollTo(0, (y * density).roundToInt().coerceAtLeast(0)) }
                awaitFrames(scroll, deadline)
                waitUntil("native image[$index] fixture drawable not visible", minOf(deadline, SystemClock.elapsedRealtime() + 10_000L)) {
                    MarklineCorpusImageProbe.isVisibleLoaded(resource, expected.bitmap)
                }
                saveViewport(scroll, File(directory, "native-image-$index.png"), errors, deadline)
            }
        }
    }

    private fun validateWebImages(browser: WebView, web: JSONObject, offline: OfflineImages, directory: File, deadline: Long, errors: MutableList<String>) {
        val images = web.getJSONObject("page").getJSONArray("images")
        for (index in 0 until images.length()) {
            attempt("web image[$index]", errors) {
                val image = images.getJSONObject(index)
                val expected = offline.prepare(image.getString("src"))
                expect(image.getInt("naturalWidth") == expected.bitmap.width && image.getInt("naturalHeight") == expected.bitmap.height, "web image[$index] intrinsic dimensions differ from decoded fixture", errors)
                evaluate(browser, "(function(){document.images[$index].scrollIntoView();return true;})()", deadline)
                awaitFrames(browser, deadline)
                val probe = JSONObject(decodeJsString(evaluate(browser, "(function(){var r=document.images[$index].getBoundingClientRect();return JSON.stringify({left:r.left,top:r.top,right:r.right,bottom:r.bottom,viewport:innerHeight});})()", deadline)))
                expect(probe.getDouble("right") > 0 && probe.getDouble("left") < 360 && probe.getDouble("bottom") > 0 && probe.getDouble("top") < probe.getDouble("viewport"), "web image[$index] is outside the visible viewport", errors)
                saveViewport(browser, File(directory, "web-image-$index.png"), errors, deadline)
            }
        }
    }

    private data class FixtureImage(val sourceSha256: String, val bitmap: Bitmap)

    private inner class OfflineImages(private val markdownPath: String, private val errors: MutableList<String>) : IImageLoader, IImageLoader.Cancellable {
        private val decoded = linkedMapOf<String, FixtureImage>()

        fun prepare(url: String): FixtureImage {
            check(android.os.Looper.myLooper() != android.os.Looper.getMainLooper())
            decoded[url]?.let { return it }
            val uri = Uri.parse(url)
            val bytes = when {
                uri.scheme == "data" -> {
                    val comma = url.indexOf(',')
                    require(comma > 0 && url.substring(0, comma).endsWith(";base64")) { "Only base64 raster image data is supported: ${url.take(80)}" }
                    Base64.decode(url.substring(comma + 1), Base64.DEFAULT)
                }
                uri.scheme == "file" && uri.path.orEmpty().startsWith("/android_asset/") -> assetBytes(uri.path.orEmpty().removePrefix("/android_asset/"))
                uri.scheme == null -> {
                    val base = java.net.URI("file:///android_asset/$markdownPath")
                    val resolved = base.resolve(java.net.URI(url)).normalize()
                    require(resolved.path.startsWith("/android_asset/")) { "Image escapes fixture assets: $url" }
                    assetBytes(resolved.path.removePrefix("/android_asset/"))
                }
                else -> throw IOException("No offline fixture mapping for image: ${url.take(200)}")
            }
            val bitmap = requireNotNull(BitmapFactory.decodeByteArray(bytes, 0, bytes.size, BitmapFactory.Options().apply { inScaled = false })) { "Fixture image is not a decodable raster: ${url.take(100)}" }
            check(bitmap.width > 0 && bitmap.height > 0 && hasInk(bitmap)) { "Fixture image is empty or blank: ${url.take(100)}" }
            return FixtureImage(sha256(bytes), bitmap).also { decoded[url] = it }
        }

        override fun load(imageview: ImageView, url: String, callback: IImageLoader.ILoadResult?) {
            check(android.os.Looper.myLooper() == android.os.Looper.getMainLooper())
            val fixture = decoded[url]
            if (fixture == null) {
                errors.add("Offline loader received an unprepared image: ${url.take(200)}")
                callback?.onLoadFailed()
                return
            }
            imageview.setImageBitmap(fixture.bitmap)
            callback?.onLoadSuccess(fixture.bitmap.width, fixture.bitmap.height)
        }

        override fun cancel(imageview: ImageView) { imageview.setImageDrawable(null) }

        fun report(): JSONArray {
            val result = JSONArray()
            decoded.forEach { (url, image) -> result.put(JSONObject().put("url", url).put("sourceSha256", image.sourceSha256).put("width", image.bitmap.width).put("height", image.bitmap.height)) }
            return result
        }
    }

    private fun validateWeb(web: JSONObject, errors: MutableList<String>) {
        val height = web.getDouble("height")
        val width = web.getDouble("width")
        expect(height.isFinite() && height > 0.0 && width.isFinite() && abs(width - 360.0) <= 1.0, "Web document dimensions $width x $height", errors)
        val page = web.getJSONObject("page")
        expect(abs(page.getDouble("fontSize") - 16.0) <= 0.01, "Reference body fontSize=${page.get("fontSize")}", errors)
        expect(abs(page.getDouble("viewportWidth") - 360.0) <= 1.0, "Reference viewportWidth=${page.get("viewportWidth")}", errors)
        for (key in listOf("marginTop", "marginRight", "marginBottom", "marginLeft", "paddingTop", "paddingRight", "paddingBottom", "paddingLeft")) {
            expect(page.getDouble(key) == 0.0, "Reference body $key=${page.get(key)}", errors)
        }
        val blocks = web.getJSONArray("blocks")
        expect(blocks.length() > 0, "Reference has no blocks", errors)
        for (index in 0 until blocks.length()) {
            val block = blocks.getJSONObject(index)
            block.getString("tag")
            block.getString("text")
            val top = block.getDouble("top")
            val bottom = block.getDouble("bottom")
            expect(top.isFinite() && bottom.isFinite() && bottom >= top && top >= -1.0 && bottom <= height + 2.0, "web.blocks[$index] invalid geometry top=$top bottom=$bottom height=$height", errors)
        }
        val images = web.getJSONArray("images")
        for (index in 0 until images.length()) {
            val image = images.getJSONObject(index)
            val imageWidth = image.getDouble("width")
            val imageHeight = image.getDouble("height")
            expect(image.getBoolean("complete") && imageWidth.isFinite() && imageHeight.isFinite() && imageWidth > 0.0 && imageHeight > 0.0, "web.images[$index] incomplete or invalid dimensions: $image", errors)
        }
    }

    private fun compareSemantics(native: JSONObject, web: JSONObject, fixture: JSONObject, errors: MutableList<String>) {
        compareText("text", web.getString("text"), native.getString("text"), errors)
        compareItems("headings", web.getJSONArray("headings"), native.getJSONArray("headings"), listOf("title"), listOf("level"), errors)
        compareItems("codes", web.getJSONArray("codes"), native.getJSONArray("codes"), listOf("text"), listOf("language"), errors)
        compareItems("links", web.getJSONArray("links"), native.getJSONArray("links"), listOf("text"), listOf("url"), errors)
        compareItems("images", web.getJSONArray("images"), native.getJSONArray("images"), listOf("alt"), emptyList(), errors)
        val containers = native.getJSONArray("containers")
        val tables = (0 until containers.length()).count { containers.getJSONObject(it).getString("kind") == MarklineBlockContainerKind.TABLE.name }
        expect(tables == web.getInt("tables"), "Table containers native=$tables web=${web.getInt("tables")}", errors)
        val sentinels = fixture.getJSONArray("sentinels")
        expect(sentinels.length() > 0, "Fixture has no sentinels", errors)
        for (index in 0 until sentinels.length()) {
            val sentinel = normalize(sentinels.getString(index))
            expect(sentinel.isNotEmpty(), "sentinels[$index] is empty", errors)
            expect(normalize(web.getString("text")).contains(sentinel), "web missing sentinel[$index]=${sentinels.getString(index)}", errors)
            expect(normalize(native.getString("text")).contains(sentinel), "native missing sentinel[$index]=${sentinels.getString(index)}", errors)
        }
    }

    private fun compareItems(name: String, expected: JSONArray, actual: JSONArray, textKeys: List<String>, exactKeys: List<String>, errors: MutableList<String>) {
        expect(expected.length() == actual.length(), "$name count expected=${expected.length()} actual=${actual.length()}", errors)
        for (index in 0 until minOf(expected.length(), actual.length())) {
            val left = expected.getJSONObject(index)
            val right = actual.getJSONObject(index)
            for (key in textKeys) compareText("$name[$index].$key", left.getString(key), right.getString(key), errors)
            for (key in exactKeys) expect(Normalizer.normalize(left.get(key).toString(), Normalizer.Form.NFC) == Normalizer.normalize(right.get(key).toString(), Normalizer.Form.NFC), "$name[$index].$key expected=${left.get(key)} actual=${right.get(key)}", errors)
        }
    }

    private fun compareText(name: String, expected: String, actual: String, errors: MutableList<String>) {
        val left = normalize(expected)
        val right = normalize(actual)
        if (left == right) return
        val offset = (0 until minOf(left.length, right.length)).firstOrNull { left[it] != right[it] } ?: minOf(left.length, right.length)
        val start = (offset - 50).coerceAtLeast(0)
        errors.add("$name differs at normalized UTF-16 offset=$offset; lengths expected=${left.length} actual=${right.length}; expected=${left.substring(start, minOf(left.length, offset + 100))}; actual=${right.substring(start, minOf(right.length, offset + 100))}")
    }

    private fun normalize(value: String): String = Normalizer.normalize(value, Normalizer.Form.NFC).filterNot { Character.isWhitespace(it) || Character.isSpaceChar(it) || it == '\u0085' }

    private fun rect(name: String, x: Float, y: Float, width: Float, height: Float, errors: MutableList<String>) {
        expect(x.isFinite() && y.isFinite() && width.isFinite() && height.isFinite() && width >= 0f && height >= 0f, "$name invalid geometry x=$x y=$y width=$width height=$height", errors)
    }

    private fun finiteJson(value: Float): Any = if (value.isFinite()) value else JSONObject.NULL

    private fun install(activity: Activity, view: View) {
        val root = FrameLayout(activity)
        root.setBackgroundColor(Color.WHITE)
        root.setPadding(0, 0, 0, 0)
        root.addView(view, FrameLayout.LayoutParams((360f * density).roundToInt(), (600f * density).roundToInt()))
        activity.setContentView(root)
    }

    private fun awaitLayout(view: View, deadline: Long) {
        val layoutDeadline = minOf(deadline, SystemClock.elapsedRealtime() + 10_000L)
        val laidOut = CountDownLatch(1)
        val listener = ViewTreeObserver.OnGlobalLayoutListener { laidOut.countDown() }
        onMain { view.viewTreeObserver.addOnGlobalLayoutListener(listener); view.requestLayout(); view.invalidate() }
        try {
            check(laidOut.await(remaining(layoutDeadline, 10_000L), TimeUnit.MILLISECONDS)) { "No global layout for viewport: ${onMain { viewportState(view) }}" }
            onMain {
                val parent = view.parent as View
                check(parent.width >= (360f * density).roundToInt() && parent.height >= (600f * density).roundToInt()) { "Activity window cannot fit the 360x600dp viewport: ${viewportState(view)}" }
            }
            var previous: List<Int>? = null
            var stableFrames = 0
            while (SystemClock.elapsedRealtime() < layoutDeadline) {
                awaitFrames(view, layoutDeadline)
                val geometry = onMain {
                    val visible = Rect()
                    if (view.isAttachedToWindow && view.isLaidOut && view.windowVisibility == View.VISIBLE && view.isShown && view.width == (360f * density).roundToInt() && view.height == (600f * density).roundToInt() && view.getGlobalVisibleRect(visible) && visible.width() == view.width && visible.height() == view.height) {
                        val child = if (view is ScrollView && view.childCount > 0) view.getChildAt(0) else null
                        listOf(view.width, view.height, view.measuredWidth, view.measuredHeight, child?.width ?: 0, child?.height ?: 0)
                    } else null
                }
                stableFrames = if (geometry != null && geometry == previous) stableFrames + 1 else 0
                previous = geometry
                // Paint-time child mounts may keep isLayoutRequested true; require actual layout and stable rendered dimensions instead.
                if (stableFrames >= 2) return
            }
            throw IllegalStateException("Viewport geometry did not settle after global layout: ${onMain { viewportState(view) }}")
        } finally { onMain { if (view.viewTreeObserver.isAlive) view.viewTreeObserver.removeOnGlobalLayoutListener(listener) } }
    }

    private fun viewportState(view: View): JSONObject {
        val hierarchy = JSONArray()
        var current: View? = view
        while (current != null) {
            val node = current
            hierarchy.put(JSONObject().put("class", node.javaClass.name).put("width", node.width).put("height", node.height).put("measuredWidth", node.measuredWidth).put("measuredHeight", node.measuredHeight).put("attached", node.isAttachedToWindow).put("laidOut", node.isLaidOut).put("layoutRequested", node.isLayoutRequested).put("shown", node.isShown).put("windowVisibility", node.windowVisibility).put("scrollX", node.scrollX).put("scrollY", node.scrollY))
            current = node.parent as? View
        }
        val visible = Rect()
        val intersectsWindow = view.getGlobalVisibleRect(visible)
        val child = if (view is ScrollView && view.childCount > 0) view.getChildAt(0) else null
        return JSONObject().put("hierarchy", hierarchy).put("density", density).put("logicalWidth", view.width / density).put("logicalHeight", view.height / density).put("expectedLogicalWidth", 360).put("expectedLogicalHeight", 600).put("windowFocus", view.hasWindowFocus()).put("displayState", view.display?.state ?: JSONObject.NULL).put("intersectsWindow", intersectsWindow).put("visibleLeft", visible.left).put("visibleTop", visible.top).put("visibleRight", visible.right).put("visibleBottom", visible.bottom).put("contentHeightPx", child?.height ?: JSONObject.NULL)
    }

    private fun awaitFrames(view: View, deadline: Long) {
        val latch = CountDownLatch(1)
        onMain { view.postOnAnimation { view.postOnAnimation { latch.countDown() } } }
        check(latch.await(remaining(deadline, 5_000L), TimeUnit.MILLISECONDS)) { "Timed out waiting for rendered frames" }
    }

    private fun capturePositions(view: View, directory: File, prefix: String, deadline: Long, errors: MutableList<String>, maxScroll: () -> Int): JSONArray {
        val captures = JSONArray()
        val maximum = maxScroll()
        for ((name, fraction) in listOf("top" to 0.0, "middle" to 0.5, "bottom" to 1.0)) {
            attempt("$prefix-$name screenshot", errors) {
                val requested = (maximum * fraction).roundToInt()
                onMain { view.scrollTo(0, requested) }
                awaitFrames(view, deadline)
                val offset = onMain { view.scrollY }
                expect(abs(offset - requested) <= 2, "$prefix-$name scroll requested=$requested actual=$offset", errors)
                val capture = saveViewport(view, File(directory, "$prefix-$name.png"), errors, deadline)
                captures.put(JSONObject().put("file", "$prefix-$name.png").put("scrollY", offset).put("maxScrollY", maximum).put("width", onMain { view.width }).put("height", onMain { view.height }).put("capture", capture).put("viewport", onMain { viewportState(view) }))
            }
        }
        return captures
    }

    private fun saveViewport(view: View, file: File, errors: MutableList<String>, deadline: Long): JSONObject {
        if (view is WebView && Build.VERSION.SDK_INT >= 23) {
            val rendered = CountDownLatch(1)
            onMain { view.postVisualStateCallback(SystemClock.uptimeMillis(), object : WebView.VisualStateCallback() { override fun onComplete(requestId: Long) { rendered.countDown() } }) }
            check(rendered.await(remaining(deadline, 5_000L), TimeUnit.MILLISECONDS)) { "WebView visual-state callback timed out" }
            awaitFrames(view, deadline)
        }
        val capture = if (Build.VERSION.SDK_INT >= 26) copyWindowViewport(view, deadline) else {
            val bitmap = onMain {
                check(view.isAttachedToWindow && view.width > 0 && view.height > 0)
                Bitmap.createBitmap(view.width, view.height, Bitmap.Config.ARGB_8888).also {
                    val canvas = Canvas(it)
                    canvas.drawColor(Color.WHITE)
                    // Only API 21-25 use direct drawing; View.draw expects the parent's scroll translation.
                    canvas.translate(-view.scrollX.toFloat(), -view.scrollY.toFloat())
                    view.draw(canvas)
                }
            }
            bitmap to JSONObject().put("method", "software-draw").put("api", Build.VERSION.SDK_INT)
        }
        val (bitmap, metadata) = capture
        try {
            file.outputStream().use { check(bitmap.compress(Bitmap.CompressFormat.PNG, 100, it)) { "PNG compression failed" } }
            expect(hasInk(bitmap), "${file.name} screenshot is blank", errors)
        } finally { bitmap.recycle() }
        return metadata
    }

    private fun copyWindowViewport(view: View, deadline: Long): Pair<Bitmap, JSONObject> {
        check(Looper.myLooper() != Looper.getMainLooper())
        val activity = requireNotNull(view.context as? Activity) { "Viewport must use its host Activity context" }
        val scroll = IntArray(2)
        val source = onMain {
            check(view.isAttachedToWindow && view.isShown && view.width > 0 && view.height > 0) { "Viewport is not visible: ${viewportState(view)}" }
            val position = IntArray(2)
            view.getLocationInWindow(position)
            scroll[0] = view.scrollX
            scroll[1] = view.scrollY
            val bounds = Rect(position[0], position[1], position[0] + view.width, position[1] + view.height)
            val decor = activity.window.decorView
            check(Rect(0, 0, decor.width, decor.height).contains(bounds)) { "Viewport $bounds extends beyond window ${decor.width}x${decor.height}: ${viewportState(view)}" }
            bounds
        }
        val bitmap = Bitmap.createBitmap(source.width(), source.height(), Bitmap.Config.ARGB_8888)
        val done = CountDownLatch(1)
        val abandoned = AtomicBoolean(false)
        val recycled = AtomicBoolean(false)
        var status = PixelCopy.ERROR_UNKNOWN
        var submitted = false
        fun recycleOnce() { if (recycled.compareAndSet(false, true)) bitmap.recycle() }
        try {
            onMain {
                PixelCopy.request(activity.window, source, bitmap, { result ->
                    status = result
                    done.countDown()
                    if (abandoned.get()) recycleOnce()
                }, Handler(Looper.getMainLooper()))
                submitted = true
            }
            check(done.await(remaining(deadline, 5_000L), TimeUnit.MILLISECONDS)) { "PixelCopy callback timed out for $source" }
            check(status == PixelCopy.SUCCESS) { "PixelCopy failed status=$status rect=$source viewport=${onMain { viewportState(view) }}" }
            onMain { check(view.scrollX == scroll[0] && view.scrollY == scroll[1] && view.width == source.width() && view.height == source.height()) { "Viewport changed while PixelCopy was in flight: ${viewportState(view)}" } }
            return bitmap to JSONObject().put("method", "window-pixel-copy").put("api", Build.VERSION.SDK_INT).put("pixelCopyStatus", status).put("windowLeft", source.left).put("windowTop", source.top).put("windowRight", source.right).put("windowBottom", source.bottom).put("scrollX", scroll[0]).put("scrollY", scroll[1])
        } catch (error: Exception) {
            // A timed-out copy still owns its destination until its callback arrives.
            abandoned.set(true)
            if (!submitted || done.count == 0L) recycleOnce()
            throw error
        }
    }

    private fun hasInk(bitmap: Bitmap): Boolean {
        val row = IntArray(bitmap.width)
        for (y in 0 until bitmap.height) {
            bitmap.getPixels(row, 0, bitmap.width, 0, y, bitmap.width, 1)
            if (row.any { Color.alpha(it) > 16 && (Color.red(it) < 240 || Color.green(it) < 240 || Color.blue(it) < 240) }) return true
        }
        return false
    }

    private fun assetClient(mainUrl: String, finished: CountDownLatch, errors: MutableList<String>): WebViewClient = object : WebViewClient() {
        override fun onPageFinished(view: WebView, url: String) { if (url == mainUrl) finished.countDown() }
        override fun onReceivedError(view: WebView, request: WebResourceRequest, error: WebResourceError) { errors.add("WebView resource ${request.url}: ${error.errorCode} ${error.description}") }
        @Suppress("DEPRECATION")
        override fun onReceivedError(view: WebView, errorCode: Int, description: String, failingUrl: String) { errors.add("WebView resource $failingUrl: $errorCode $description") }
        override fun shouldInterceptRequest(view: WebView, request: WebResourceRequest): WebResourceResponse? = interceptAsset(request.url, errors)
        @Suppress("DEPRECATION")
        override fun shouldInterceptRequest(view: WebView, url: String): WebResourceResponse? = interceptAsset(Uri.parse(url), errors)
    }

    private fun interceptAsset(uri: Uri, errors: MutableList<String>): WebResourceResponse? {
        if (uri.scheme != "file" || !uri.path.orEmpty().startsWith("/android_asset/")) return null
        val path = uri.path.orEmpty().removePrefix("/android_asset/")
        return try {
            val stream = assets.open(assetPath(path))
            val mime = when (path.substringAfterLast('.', "").toLowerCase(java.util.Locale.ROOT)) {
                "html" -> "text/html"
                "js" -> "application/javascript"
                "css" -> "text/css"
                "json" -> "application/json"
                "svg" -> "image/svg+xml"
                else -> URLConnection.guessContentTypeFromName(path) ?: "application/octet-stream"
            }
            WebResourceResponse(mime, if (mime.startsWith("text/") || mime.contains("javascript") || mime.contains("json") || mime.contains("svg")) "UTF-8" else null, stream)
        } catch (error: IOException) {
            errors.add("Asset request failed $path: ${Log.getStackTraceString(error)}")
            WebResourceResponse("text/plain", "UTF-8", 404, "Missing fixture asset", emptyMap(), ByteArrayInputStream(ByteArray(0)))
        }
    }

    private fun awaitReference(view: WebView, deadline: Long): JSONObject {
        var result: JSONObject? = null
        waitUntil("window.referenceReady/marklineReference timed out", deadline) {
            val envelope = JSONObject(decodeJsString(evaluate(view, REFERENCE_SCRIPT, deadline)))
            check(!envelope.has("error")) { "Reference JavaScript failed: ${envelope.optString("error")}" }
            if (envelope.optBoolean("ready", false)) result = envelope
            result != null
        }
        return requireNotNull(result)
    }

    private fun evaluate(view: WebView, script: String, deadline: Long): String {
        val value = AtomicReference<String>()
        val latch = CountDownLatch(1)
        onMain { view.evaluateJavascript(script) { value.set(it); latch.countDown() } }
        check(latch.await(remaining(deadline, 10_000L), TimeUnit.MILLISECONDS)) { "evaluateJavascript timed out" }
        return requireNotNull(value.get())
    }

    private fun decodeJsString(value: String): String = (JSONTokener(value).nextValue() as? String) ?: throw IllegalStateException("Expected JSON string from JavaScript: ${value.take(300)}")

    private fun waitUntil(message: String, deadline: Long, condition: () -> Boolean) {
        while (SystemClock.elapsedRealtime() < deadline) {
            if (condition()) return
            Thread.sleep(25)
        }
        throw IllegalStateException(message)
    }

    private fun remaining(deadline: Long, limit: Long): Long = (deadline - SystemClock.elapsedRealtime()).coerceIn(1L, limit)

    private fun assetPath(value: String): String {
        require(value.isNotEmpty() && !value.startsWith('/') && !value.contains('\\') && value.split('/').none { it == ".." || it.isEmpty() }) { "Invalid asset path: $value" }
        return value
    }

    private fun assetBytes(path: String): ByteArray = assets.open(assetPath(path)).use { it.readBytes() }

    private fun readUtf8(bytes: ByteArray): String = Charsets.UTF_8.newDecoder().onMalformedInput(CodingErrorAction.REPORT).onUnmappableCharacter(CodingErrorAction.REPORT).decode(java.nio.ByteBuffer.wrap(bytes)).toString()

    private fun sha256(bytes: ByteArray): String = MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it.toInt() and 255) }

    private fun expect(condition: Boolean, message: String, errors: MutableList<String>) { if (!condition) errors.add(message) }

    private fun <T> attempt(stage: String, errors: MutableList<String>, block: () -> T): T? {
        return try { block() } catch (error: Exception) {
            if (error is InterruptedException) { Thread.currentThread().interrupt(); throw error }
            errors.add("$stage: ${Log.getStackTraceString(error)}")
            Log.e(TAG, stage, error)
            null
        }
    }

    private fun <T> onMain(block: () -> T): T {
        val task = FutureTask(Callable<T> { block() })
        instrumentation.runOnMainSync(task)
        return try { task.get() } catch (error: ExecutionException) {
            val cause = requireNotNull(error.cause)
            when (cause) {
                is Error -> throw cause
                is Exception -> throw cause
                else -> throw IllegalStateException(cause)
            }
        }
    }

    companion object {
        private const val TAG = "MarklineRenderCorpus"
        private const val CASE_TIMEOUT_MS = 90_000L
        private val REFERENCE_SCRIPT = """
            (function() {
              try {
                if (window.referenceReady !== true || typeof window.marklineReference !== 'function') return JSON.stringify({ready:false});
                var value = window.marklineReference();
                var style = getComputedStyle(document.body);
                var page = {fontSize:parseFloat(style.fontSize),viewportWidth:window.innerWidth,images:Array.prototype.map.call(document.images,function(img){return {src:img.currentSrc || img.src,naturalWidth:img.naturalWidth,naturalHeight:img.naturalHeight};})};
                ['marginTop','marginRight','marginBottom','marginLeft','paddingTop','paddingRight','paddingBottom','paddingLeft'].forEach(function(key) { page[key] = parseFloat(style[key]); });
                return JSON.stringify({ready:true,value:value,page:page});
              } catch (error) { return JSON.stringify({error:String(error.stack || error)}); }
            })()
        """.trimIndent()
    }
}
