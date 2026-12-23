//
//  MarklineLargeMessageProfileActivity.kt
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.app.Activity
import android.graphics.Color
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.TypedValue
import android.view.Choreographer
import android.view.Gravity
import android.view.ViewGroup
import android.view.WindowManager
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import com.tsuijunxi.markline.api.*
import com.tsuijunxi.markline.native_.diagnostics.SamplePaintDiagnostics
import org.json.JSONArray
import org.json.JSONObject
import java.io.Closeable
import java.io.File
import java.security.MessageDigest
import kotlin.math.max
import kotlin.math.min
import kotlin.math.roundToInt

/** Real-window sample benchmark; all collection is disabled in Release. */
class MarklineLargeMessageProfileActivity : Activity() {
    private val handler = Handler(Looper.getMainLooper())
    private lateinit var stats: TextView
    private lateinit var scroll: ScrollView
    private var playback: MarklinePlaybackView? = null
    private var stream: MarklineStream? = null
    private var paintRegistration: Closeable? = null
    private var memory: ProcessRssSampler? = null
    private lateinit var source: String
    private lateinit var schedule: LargeMessageInputSchedule
    private var events = JSONArray()
    private var memorySamples = JSONArray()
    private var totals = linkedMapOf<String, Double>()
    private var cursor = 0
    private var token = 0
    private var ordinal = 0
    private var pending = 0
    private var finishSubmitted = false
    private var running = false
    private var startNs = 0L
    private var inputStartNs = 0L
    private var inputBaseUptime = 0L
    private var lastInputNs = 0L
    private var finalCallbackNs = 0L
    private var playbackCompleteNs = 0L
    private var lastPaintNs = 0L
    private var lastSampleNs = 0L
    private var baselineBytes = 0L
    private var settledBytes = 0L
    private var releasedBytes: Long? = null
    private var targetSeconds = 38.0
    private var logicalWidth = 360f
    private var interrupted = false
    private var totalUnits = 0.0
    internal var lastReport: JSONObject? = null
        private set
    internal val isRunning: Boolean get() = running

    private fun now() = SystemClock.elapsedRealtimeNanos()
    private fun millis(ns: Long) = ns / 1e6
    private fun add(key: String, value: Double) { totals[key] = (totals[key] ?: 0.0) + value }
    private fun record(kind: String, revision: Long = 0, fields: JSONObject = JSONObject()) {
        fields.put("kind", kind).put("revision", revision).put("atMs", millis(now() - startNs)); events.put(fields)
    }
    private var calibratedVisibleUnits = 0.0
    private var unitsAtStart = 0.0
    private var waitingSinceNs = 0L
    private val inputTick = Runnable { sendNext() }
    private val frameClock = object : Choreographer.FrameCallback {
        override fun doFrame(frameTimeNanos: Long) {
            if (!running) return
            val current = now()
            val view = playback
            val waiting = view != null && !view.isPlaying && finalCallbackNs == 0L && view.isShown && view.isAttachedToWindow
            if (waiting && waitingSinceNs == 0L) {
                waitingSinceNs = current; add("bufferEmptyEvents", 1.0); record("bufferEmpty")
            } else if (!waiting && waitingSinceNs != 0L) {
                val duration = millis(current - waitingSinceNs)
                add("bufferEmptyMs", duration)
                totals["maxBufferEmptyMs"] = max(totals["maxBufferEmptyMs"] ?: 0.0, duration)
                waitingSinceNs = 0; record("bufferResumed", fields = JSONObject().put("waitMs", duration))
            }
            if (current - lastSampleNs >= 250_000_000L) {
                lastSampleNs = current
                memorySamples.put(JSONObject().put("atMs", millis(current - startNs)).put("bytes", memory?.read()))
                refreshStats()
            }
            if (finalCallbackNs != 0L && pending == 0 && (playbackCompleteNs != 0L || totals["finalFailed"] == 1.0) &&
                current - max(playbackCompleteNs, lastPaintNs) >= 500_000_000L) {
                memory?.stop(); settledBytes = memory?.read() ?: -1
                memory?.peak?.let { if (settledBytes > it.get()) it.set(settledBytes) }
                running = false; saveReport(if (totals["finalFailed"] == 1.0) "failed" else "complete"); refreshStats()
            } else Choreographer.getInstance().postFrameCallback(this)
        }
    }

    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(dp(16), dp(8), dp(16), 0); setBackgroundColor(Color.WHITE) }
        stats = TextView(this).apply { textSize = 11f; setTextColor(Color.BLACK); typeface = android.graphics.Typeface.MONOSPACE }
        root.addView(stats, LinearLayout.LayoutParams(-1, dp(200)))
        setContentView(root)
        if (!BuildConfig.DEBUG) { stats.text = "大消息详细统计仅在 Debug 开启"; return }
        MarklineEngine.init(application)
        source = assets.open("markline_large_message_profile.md").bufferedReader(Charsets.UTF_8).use { it.readText() }
        val controls = LinearLayout(this)
        controls.addView(Button(this).apply { text = "开始 / 重跑"; setOnClickListener { startRun() } })
        controls.addView(Button(this).apply { text = "释放"; setOnClickListener { releaseRun() } })
        root.addView(controls)
        logicalWidth = min(360f, resources.displayMetrics.widthPixels / resources.displayMetrics.density - 32f)
        scroll = ScrollView(this).apply { isFillViewport = false; setBackgroundColor(Color.WHITE) }
        root.addView(scroll, LinearLayout.LayoutParams(dp(logicalWidth.toInt()), dp(400)).apply { gravity = Gravity.CENTER_HORIZONTAL })
        stats.text = "准备就绪：输入约 36 秒，播放目标约 38 秒。\nCPU 绘制与 GPU/实际上屏时间分开；后者不计时。"
    }

    internal fun startRun() {
        if (!BuildConfig.DEBUG || !::source.isInitialized) return
        disposeViews(); handler.removeCallbacksAndMessages(null); memory?.close()
        token++; ordinal++; pending = 0; cursor = 0; finishSubmitted = false
        unitsAtStart = calibratedVisibleUnits
        lastReport = null; releasedBytes = null; interrupted = false; totalUnits = 0.0; waitingSinceNs = 0
        inputStartNs = 0; lastInputNs = 0; finalCallbackNs = 0; playbackCompleteNs = 0; lastPaintNs = 0; lastSampleNs = 0
        events = JSONArray(); memorySamples = JSONArray(); totals = linkedMapOf()
        targetSeconds = intent.getDoubleExtra("playbackSeconds", 38.0).takeIf { it.isFinite() && it > 0 } ?: 38.0
        val inputSeconds = intent.getDoubleExtra("inputSeconds", targetSeconds * 0.95)
        schedule = LargeMessageInputSchedule(source, inputSeconds * 1000)
        memory = ProcessRssSampler(); baselineBytes = memory!!.read(); settledBytes = baselineBytes; check(baselineBytes > 0)
        memory!!.start(baselineBytes)
        startNs = now(); running = true
        val param = MarklineParam("", MLSize(logicalWidth, TypedValue.COMPLEX_UNIT_DIP), MLSize(14f, TypedValue.COMPLEX_UNIT_DIP),
            foregroundColor = Color.BLACK, backgroundColor = Color.WHITE)
        stream = MarklineStream(param)
        record("begin", fields = JSONObject().put("plannedInputSpanMs", schedule.spanMillis).put("intervalMs", schedule.intervalMillis))
        Choreographer.getInstance().postFrameCallback(frameClock)
        handler.post(inputTick); refreshStats()
    }

    private fun sendNext() {
        if (!running || finishSubmitted) return
        if (inputStartNs == 0L) { inputStartNs = now(); inputBaseUptime = SystemClock.uptimeMillis() }
        val currentToken = token
        val callback: (MarklineStreamUpdate) -> Unit = { update ->
            if (token != currentToken || !running) update.document?.close() else consume(update)
        }
        pending++
        if (cursor < schedule.chunks.size) {
            val index = cursor++; val planned = schedule.offsetMillis(index)
            val late = max(0.0, millis(now() - inputStartNs) - planned)
            totals["maxInputLatenessMs"] = max(totals["maxInputLatenessMs"] ?: 0.0, late)
            lastInputNs = now(); add("inputCallbacks", 1.0)
            val revision = stream!!.appendChunk(schedule.chunks[index], callback)
            record("input", revision, JSONObject().put("index", index).put("utf16Units", schedule.chunks[index].length)
                .put("scheduledInputMs", planned).put("latenessMs", late))
            if (cursor == schedule.chunks.size) sendNext()
            else handler.postAtTime(inputTick, inputBaseUptime + schedule.offsetMillis(cursor).toLong())
        } else {
            finishSubmitted = true; add("finishRequests", 1.0)
            val revision = stream!!.finish(callback); record("finish", revision)
        }
    }

    private fun consume(update: MarklineStreamUpdate) {
        pending--; add("updateCallbacks", 1.0)
        val metrics = update.profile?.buildMetrics
        if (metrics != null && metrics.containsKey("sampleBuildCount")) {
            add("buildCount", metrics.getValue("sampleBuildCount").toDouble())
            add("buildMs", metrics.getValue("sampleBuildNanoseconds") / 1e6)
            add("corePublishedCount", metrics.getValue("sampleCorePublishedCount").toDouble())
            for (stage in listOf("Parse", "Layout", "Publish")) {
                val key = stage.toLowerCase(java.util.Locale.ROOT)
                add(key + "Count", metrics.getValue("sample${stage}Count").toDouble())
                add(key + "Ms", metrics.getValue("sample${stage}Nanoseconds") / 1e6)
            }
        }
        record("update", update.revision, JSONObject().put("published", update.published).put("final", update.final))
        if (update.published) {
            val document = requireNotNull(update.document)
            val units = if (update.final) SamplePaintDiagnostics.playbackUnits(document) else 0.0
            val started = now()
            if (playback == null) {
                playback = MarklinePlaybackView(this).apply {
                    playbackEnabled = true; playbackRate = max(1.0, (if (unitsAtStart > 0) unitsAtStart else source.length.toDouble()) / targetSeconds)
                    SamplePaintDiagnostics.fixedRefillLead(this, intent.getDoubleExtra("fixedLeadSeconds", -1.0))
                    val sourceStream = stream
                    buildDemandHandler = { needed ->
                        sourceStream?.setBuildDemand(needed)
                        add(if (needed) "buildDemandOn" else "buildDemandOff", 1.0)
                        record("buildDemand", fields = JSONObject().put("needed", needed))
                    }
                    playbackChangeHandler = { _, height ->
                        layoutParams = layoutParams?.apply { this.height = (height * resources.displayMetrics.density).roundToInt().coerceAtLeast(1) }
                        scroll.post { if (running) scroll.scrollTo(0, max(0, heightPixels() - scroll.height)) }
                    }
                    playbackCompletionHandler = { playbackCompleteNs = now(); record("playbackComplete") }
                }
                scroll.addView(playback, android.widget.FrameLayout.LayoutParams(-1, 1))
                paintRegistration = SamplePaintDiagnostics.observe(requireNotNull(playback), onInstall = { add("installedDocuments", 1.0); record("installed") }) { mainHost, nanos ->
                    if (running) {
                        add("renderCount", 1.0); add("renderMs", nanos / 1e6)
                        add(if (mainHost) "mainPaintCount" else "blockPaintCount", 1.0)
                        lastPaintNs = now(); record("planPaint", fields = JSONObject().put("mainHost", mainHost).put("cpuMs", nanos / 1e6))
                    }
                }
            }
            if (update.final) {
                totalUnits = units
                if (calibratedVisibleUnits <= 0) {
                    val calibrationStart = now()
                    calibratedVisibleUnits = SamplePaintDiagnostics.visiblePlaybackUnits(document)
                    add("calibrationMs", millis(now() - calibrationStart))
                }
                playback!!.playbackRate = max(1.0, (if (unitsAtStart > 0) unitsAtStart else calibratedVisibleUnits) / targetSeconds)
            }
            if (playback!!.applyStreamUpdate(update)) add("adoptedUpdates", 1.0) else document.close()
            add("mountMs", millis(now() - started))
        } else update.document?.close()
        if (update.final) {
            finalCallbackNs = now(); totals["inputMatches"] = if (stream?.content == source) 1.0 else 0.0
            if (!update.published) totals["finalFailed"] = 1.0
        }
    }

    private fun heightPixels() = ((playback?.displayHeight ?: 0f) * resources.displayMetrics.density).roundToInt()
    private fun work(stage: String) = if (totals.containsKey(stage + "Count")) "%.0f 次 / %.2f ms".format(totals[stage + "Count"], totals[stage + "Ms"]) else "未采集"
    private fun refreshStats() {
        if (!BuildConfig.DEBUG || !::schedule.isInitialized) return
        val current = if (!running) settledBytes else memory?.read() ?: baselineBytes
        val peak = memory?.peak?.get() ?: baselineBytes
        stats.text = "${if (running) "运行中" else "已结束"} · chunk $cursor/${schedule.chunks.size}\n" +
            "输入 ${totals["inputCallbacks"] ?: 0.0} · 更新 ${totals["updateCallbacks"] ?: 0.0} · 采纳 ${totals["adoptedUpdates"] ?: 0.0}\n" +
            "解析 ${work("parse")}\n排版 ${work("layout")}\n发布 ${work("publish")}\nCPU 绘制 ${work("render")}\n" +
            "构建（解析+排版+发布等）${work("build")} · 挂载 %.2f ms\n".format(totals["mountMs"] ?: 0.0) +
            "输入完成 ${elapsed(finalCallbackNs)} · 播放完成 ${elapsed(playbackCompleteNs)}\n" +
            "RSS Δ %.2f MiB · 峰值 Δ %.2f MiB\n".format((current - baselineBytes) / 1048576.0, (peak - baselineBytes) / 1048576.0) +
            "释放后 Δ ${releasedBytes?.let { "%.2f MiB".format((it - baselineBytes) / 1048576.0) } ?: "点击释放"} · GPU 未测量"
    }
    private fun elapsed(end: Long) = if (end == 0L) "进行中" else "%.2f s".format(millis(end - inputStartNs) / 1000)

    internal fun captureTimedOutRun(): String {
        saveReport("timed-out")
        return lastReport!!.let {
            JSONObject().put("cursor", cursor).put("pending", pending)
                .put("windowFocus", window.decorView.hasWindowFocus()).put("attached", playback?.isAttachedToWindow)
                .put("playing", playback?.isPlaying).put("playbackComplete", playback?.isPlaybackComplete)
                .put("finalCallbackMs", it.opt("finalCallbackWallMs")).put("playbackMs", it.opt("playbackCompleteWallMs"))
                .put("inputMs", it.opt("actualInputSpanMs")).put("totals", it.getJSONObject("totals")).toString()
        }
    }

    private fun saveReport(status: String) {
        val digest = MessageDigest.getInstance("SHA-256").digest(source.toByteArray(Charsets.UTF_8)).joinToString("") { "%02x".format(it.toInt() and 255) }
        val report = JSONObject().put("schemaVersion", 4).put("status", status).put("platform", "Android").put("runOrdinal", ordinal)
            .put("configuration", "Debug").put("calibratedPlayback", unitsAtStart > 0).put("visiblePlaybackUnits", calibratedVisibleUnits)
            .put("refillPolicy", if (intent.getDoubleExtra("fixedLeadSeconds", -1.0) >= 0) "fixed-lead" else "latency-deadline").put("schedulingPolicy", "PLAYBACK_BUFFERED").put("sourceSHA256", digest).put("utf8Bytes", source.toByteArray(Charsets.UTF_8).size)
            .put("windowFocusAtFinish", window.decorView.hasWindowFocus()).put("hostAttachedAtFinish", playback?.isAttachedToWindow)
            .put("viewportHeight", scroll.height / resources.displayMetrics.density).put("buildWidth", logicalWidth).put("pendingCallbacks", pending).put("inputChunks", schedule.chunks.size).put("inputPacing", "uniform-absolute-deadlines")
            .put("plannedInputSpanMs", schedule.spanMillis).put("intervalMs", schedule.intervalMillis)
            .put("actualInputSpanMs", millis(lastInputNs - inputStartNs)).put("playbackTargetSeconds", targetSeconds).put("playbackTotalUnits", totalUnits)
            .put("finalCallbackWallMs", if (finalCallbackNs != 0L) millis(finalCallbackNs - inputStartNs) else JSONObject.NULL)
            .put("playbackCompleteWallMs", if (playbackCompleteNs != 0L) millis(playbackCompleteNs - inputStartNs) else JSONObject.NULL)
            .put("finalCPUDrawWallMs", if (lastPaintNs != 0L) millis(lastPaintNs - inputStartNs) else JSONObject.NULL)
            .put("actualPresentedMs", JSONObject.NULL).put("gpuCompletionMs", JSONObject.NULL).put("interruptedByBackground", interrupted)
            .put("memoryMetric", "process-rss-/proc/self/statm").put("memoryBaseline", JSONObject().put("bytes", baselineBytes))
            .put("memorySettled", JSONObject().put("bytes", settledBytes)).put("sampledPeakBytes", memory?.peak?.get())
            .put("memoryReleased", releasedBytes?.let { JSONObject().put("bytes", it) } ?: JSONObject.NULL)
            .put("peakSamplingIntervalMs", 10).put("peakSampleReads", memory?.reads?.get()).put("peakSampleFailures", memory?.failures?.get())
            .put("totals", JSONObject(totals as Map<*, *>)).put("events", events).put("memorySamples", memorySamples)
            .put("contracts", "Worker captures count actual parse/layout/publication attempts, including stale work. Build includes these stages and tree/setup work; do not add build to its components. Plan paint is CPU wall time, not GPU completion or actual presentation. RSS includes shared pages and is not iOS phys_footprint or SDK-exclusive memory.")
        lastReport = report
        val folder = File(filesDir, "large-message-stream-profile").apply { mkdirs() }
        File(folder, "run-$ordinal.json").writeText(report.toString(2))
        File(filesDir, "large-message-stream-profile.json").writeText(report.toString(2))
    }

    internal fun releaseRun() {
        if (!BuildConfig.DEBUG || !::schedule.isInitialized) return
        val cancelled = running
        running = false; token++; handler.removeCallbacksAndMessages(null); memory?.stop(); disposeViews()
        val currentToken = token
        handler.postDelayed({
            if (token == currentToken && !isFinishing) {
                releasedBytes = memory?.read(); saveReport(if (cancelled) "cancelled-and-released" else "released"); refreshStats()
            }
        }, 2000)
    }
    private fun disposeViews() {
        Choreographer.getInstance().removeFrameCallback(frameClock)
        stream?.close(); stream = null
        paintRegistration?.close(); paintRegistration = null
        playback?.release(); playback = null
        if (::scroll.isInitialized) scroll.removeAllViews()
    }
    override fun onStop() { if (running) interrupted = true; super.onStop() }
    override fun onDestroy() {
        running = false; token++; handler.removeCallbacksAndMessages(null); disposeViews(); memory?.close(); memory = null
        super.onDestroy()
    }
    private fun dp(value: Int) = (value * resources.displayMetrics.density).roundToInt()
}
