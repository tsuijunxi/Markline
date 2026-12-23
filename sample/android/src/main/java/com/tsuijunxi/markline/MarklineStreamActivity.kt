//
//  MarklineStreamActivity.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.graphics.Color
import android.graphics.Paint
import android.graphics.drawable.GradientDrawable
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.TypedValue
import android.view.ViewGroup
import android.widget.Button
import android.widget.LinearLayout
import android.widget.Switch
import android.widget.TextView
import android.widget.Spinner
import android.widget.ArrayAdapter
import android.widget.AdapterView
import android.view.View
import android.view.Gravity
import androidx.activity.ComponentActivity
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklineDocument
import com.tsuijunxi.markline.api.MarklineParam
import com.tsuijunxi.markline.api.MarklineStream
import com.tsuijunxi.markline.api.MarklineStreamUpdate
import com.tsuijunxi.markline.api.MarklinePlaybackView
import com.tsuijunxi.markline.api.TexAlignment
import com.tsuijunxi.markline.api.CustomViewParam
import com.tsuijunxi.markline.api.CustomViewSize
import com.tsuijunxi.markline.native_.utils.screenDensity
import java.text.BreakIterator
import java.util.Locale
import kotlin.math.roundToInt

class MarklineStreamActivity : ComponentActivity() {
    private val handler = Handler(Looper.getMainLooper())
    private var profileView: TextView? = null
    private lateinit var reuseSwitch: Switch
    private lateinit var marklineView: MarklinePlaybackView
    private lateinit var playbackSwitch: Switch
    private lateinit var playbackStatus: TextView
    private lateinit var playbackPauseButton: Button
    private lateinit var scrollView: StreamDemoScrollView
    private var playbackRate = 60.0
    private var receivedFinal = false
    private var buildError: String? = null
    private var destroyed = false
    private lateinit var stream: MarklineStream
    private var currentDocument: MarklineDocument? = null
    private var chunks = emptyList<String>()
    private var nextChunkIndex = 0
    private var running = false
    private var awaitingUpdate = false
    private var profileSampleCount = 0
    private var accumulatedBuildMillis = 0.0
    private val comparisonSummaries = if (BuildConfig.DEBUG) mutableMapOf<Boolean, String>() else null

    private val appendNext = object : Runnable {
        override fun run() {
            if (!running) return
            if (awaitingUpdate) {
                handler.postDelayed(this, 800L)
                return
            }
            awaitingUpdate = true
            val source = stream
            if (nextChunkIndex >= chunks.size) {
                running = false
                source.finish { consumeUpdate(it, source) }
                return
            }
            source.appendChunk(chunks[nextChunkIndex++]) { consumeUpdate(it, source) }
            updatePlaybackStatus()
            handler.postDelayed(this, 800L)
        }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        title = "流式渲染"
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(16.dp2px(), 12.dp2px(), 16.dp2px(), 24.dp2px())
        }
        val controls = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        controls.addView(Button(this).apply { text = "开始"; setOnClickListener { startStreaming() } })
        controls.addView(Button(this).apply { text = "暂停"; setOnClickListener { pauseStreaming() } })
        controls.addView(Button(this).apply { text = "重置"; setOnClickListener { resetStreaming() } })
        root.addView(controls, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
        reuseSwitch = Switch(this).apply {
            text = "RenderNode 复用"
            isChecked = true
            setOnCheckedChangeListener { _, _ ->
                if (::stream.isInitialized) {
                    val resume = running
                    resetStreaming()
                    if (resume) startStreaming()
                }
            }
        }
        root.addView(reuseSwitch, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
        playbackSwitch = Switch(this).apply {
            text = "平滑播放"
            isChecked = true
            setOnCheckedChangeListener { _, checked ->
                if (::marklineView.isInitialized) marklineView.playbackEnabled = checked
                updatePlaybackStatus()
            }
        }
        root.addView(playbackSwitch)
        root.addView(Spinner(this).apply {
            contentDescription = "播放速度"
            adapter = ArrayAdapter(this@MarklineStreamActivity, android.R.layout.simple_spinner_dropdown_item, listOf("慢速", "正常", "快速"))
            setSelection(1)
            onItemSelectedListener = object : AdapterView.OnItemSelectedListener {
                override fun onItemSelected(parent: AdapterView<*>?, view: View?, position: Int, id: Long) {
                    playbackRate = listOf(30.0, 60.0, 180.0)[position]
                    if (::marklineView.isInitialized) marklineView.playbackRate = playbackRate
                }
                override fun onNothingSelected(parent: AdapterView<*>?) = Unit
            }
        })
        val playbackControls = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL }
        playbackPauseButton = Button(this).apply {
            text = "暂停播放"
            setOnClickListener {
                marklineView.playbackPaused = !marklineView.playbackPaused
                updatePlaybackStatus()
            }
        }
        playbackControls.addView(playbackPauseButton, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        playbackControls.addView(Button(this).apply {
            text = "显示全部"
            setOnClickListener { marklineView.showAll(); updatePlaybackStatus() }
        }, LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f))
        root.addView(playbackControls)
        playbackStatus = TextView(this).apply { textSize = 12f }
        root.addView(playbackStatus)
        val content = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        if (BuildConfig.DEBUG) {
            profileView = TextView(this).apply {
                setTextColor(Color.DKGRAY)
                textSize = 12F
                setPadding(0, 8.dp2px(), 0, 8.dp2px())
                content.addView(this, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
            }
        }
        scrollView = StreamDemoScrollView(this)
        scrollView.addView(content, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
        root.addView(scrollView, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f))
        setContentView(root)
        resetStreaming(content)
    }

    private fun resetStreaming(parent: LinearLayout? = marklineView.parent as? LinearLayout) {
        pauseStreaming()
        scrollView.resetFollowing()
        if (::stream.isInitialized) stream.close()
        nextChunkIndex = 0
        awaitingUpdate = false
        receivedFinal = false
        buildError = null
        if (BuildConfig.DEBUG) {
            profileSampleCount = 0
            accumulatedBuildMillis = 0.0
            comparisonSummaries?.remove(reuseSwitch.isChecked)
        }
        chunks = chunksForSource(streamingSource(), 240)
        val widthDp = resources.displayMetrics.widthPixels / resources.displayMetrics.density - 32F
        val theme = sampleTheme()
        val param = MarklineParam(content = "流式输出准备中…", maxWidth = MLSize(widthDp, TypedValue.COMPLEX_UNIT_DIP), fontSize = MLSize(16F, TypedValue.COMPLEX_UNIT_SP), alignment = TexAlignment.NATURAL,
            foregroundColor = theme.foreground, backgroundColor = theme.surface, layoutStyle = theme.style(),
            customViews = mapOf("stream-badge" to streamBadge(theme)))
        stream = MarklineStream(param, renderObjectReuseEnabled = reuseSwitch.isChecked, preparesPlayback = true)
        val document = MarklineEngine.buildDocument(param) ?: return
        if (::marklineView.isInitialized) {
            parent?.removeView(marklineView)
            marklineView.release()
            currentDocument?.close()
        }
        currentDocument = document
        val sourceStream = stream
        marklineView = MarklinePlaybackView(this).apply {
            buildDemandHandler = { sourceStream.setBuildDemand(it) }
            adoptDocument(document.retain())
            playbackEnabled = playbackSwitch.isChecked
            showAll()
            playbackRate = this@MarklineStreamActivity.playbackRate
            playbackChangeHandler = { _, _ ->
                updatePlaybackStatus()
            }
            playbackCompletionHandler = { updatePlaybackStatus() }
        }
        parent?.addView(marklineView, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
        scrollView.body = marklineView
        profileView?.text = "等待开始"
        updatePlaybackStatus()
    }

    private fun startStreaming() {
        if (running || stream.isClosed) return
        running = true
        handler.post(appendNext)
        updatePlaybackStatus()
    }

    private fun pauseStreaming() {
        running = false
        handler.removeCallbacks(appendNext)
        updatePlaybackStatus()
    }

    private fun updatePlaybackStatus() {
        if (!::playbackStatus.isInitialized || !::marklineView.isInitialized) return
        buildError?.let {
            playbackStatus.text = it
            return
        }
        val receiving = if (receivedFinal) "接收完成" else if (running) "接收中" else "接收暂停"
        val playing = when {
            !playbackSwitch.isChecked -> "即时显示"
            marklineView.isPlaying -> if (marklineView.playbackPaused) "播放暂停" else "播放中"
            receivedFinal -> "播放完成"
            else -> "等待数据"
        }
        playbackStatus.text = "$receiving $nextChunkIndex/${chunks.size} · $playing"
        playbackPauseButton.text = if (marklineView.playbackPaused) "继续播放" else "暂停播放"
        playbackPauseButton.isEnabled = playbackSwitch.isChecked
    }

    private fun consumeUpdate(update: MarklineStreamUpdate, source: MarklineStream) {
        if (destroyed || source !== stream) {
            update.document?.close()
            return
        }
        awaitingUpdate = false
        val nextDocument = update.document
        if (!update.published) {
            nextDocument?.close()
            buildError = "第 $nextChunkIndex 批构建失败：${update.status}，保留上次内容，请重置后重试"
            pauseStreaming()
            return
        }
        if (!marklineView.applyStreamUpdate(update)) {
            nextDocument?.close()
            return
        }
        currentDocument?.close()
        currentDocument = null
        receivedFinal = update.final
        updatePlaybackStatus()
        if (BuildConfig.DEBUG) updateProfile(update)
    }

    // Collecting/comparing/formatting timings is sample diagnostics, not playback.
    private fun updateProfile(update: MarklineStreamUpdate) {
        if (!BuildConfig.DEBUG) return
        val profileView = profileView ?: return
        val comparisonSummaries = comparisonSummaries ?: return
        val profile = update.profile ?: return
        if (!update.final) {
            ++profileSampleCount
            accumulatedBuildMillis += profile.totalDurationMillis
        }
        if (profileSampleCount > 0) {
            comparisonSummaries[profile.renderObjectReuseEnabled] = "%d samples · mean %.2f ms · sum %.1f ms%s".format(profileSampleCount, accumulatedBuildMillis / profileSampleCount, accumulatedBuildMillis, if (update.final) " · done" else "")
        }
        val fallback = if (profile.fallbackReason.isEmpty()) "" else " · ${profile.fallbackReason}"
        profileView.text = "rev ${update.revision} · ${profile.parseMode} · RO ${if (profile.renderObjectReuseEnabled) "ON" else "OFF"}$fallback\n" +
            "${profile.parsedBytes} / ${profile.inputBytes} bytes · blocks ${profile.blockCount} · AST ${profile.reusedAstBlockCount} · RO ${profile.reusedRenderObjectBlockCount}\n" +
            "check %.3f · clone %.3f ms\n".format(profile.reuseCheckDurationMillis, profile.cloneDurationMillis) +
            "build %.2f · layout %.2f · publish %.2f ms\n".format(profile.renderObjectBuildDurationMillis, profile.measureLayoutDurationMillis, profile.publicationDurationMillis) +
            "env %.3f · measure %.3f · place %.3f ms\n".format(profile.layoutSetupDurationMillis, profile.measureDurationMillis, profile.placementDurationMillis) +
            "id %.3f · project %.3f · index %.3f ms\n".format(profile.nodeIdentityDurationMillis, profile.fragmentProjectionDurationMillis, profile.interactionIndexDurationMillis) +
            "parse %.2f · total %.2f ms\n".format(profile.parseDurationMillis, profile.totalDurationMillis) +
            "ON: ${comparisonSummaries[true] ?: "--"}\nOFF: ${comparisonSummaries[false] ?: "--"}"
        val metrics = profile.buildMetrics
        profileView.append("\nparagraph %.2f · commands %.2f · split %.2f ms\nparagraphs new %d / reused %d\nglyphs new %d / reused %d · fragments %d".format(
            (metrics["paragraphProjectionNanoseconds"] ?: 0L) / 1e6, (metrics["commandBuildNanoseconds"] ?: 0L) / 1e6,
            (metrics["blockContainerSplitNanoseconds"] ?: 0L) / 1e6, metrics["paragraphCount"] ?: 0L, metrics["reusedParagraphCount"] ?: 0L,
            metrics["glyphCount"] ?: 0L, metrics["reusedGlyphCount"] ?: 0L, metrics["fragmentCount"] ?: 0L))
    }

    private fun chunksForSource(source: String, targetLength: Int): List<String> {
        val iterator = BreakIterator.getCharacterInstance(Locale.ROOT)
        iterator.setText(source)
        val result = mutableListOf<String>()
        val chunk = StringBuilder()
        var start = iterator.first()
        var end = iterator.next()
        while (end != BreakIterator.DONE) {
            chunk.append(source.substring(start, end))
            if (chunk.length >= targetLength) {
                result.add(chunk.toString())
                chunk.setLength(0)
            }
            start = end
            end = iterator.next()
        }
        if (chunk.isNotEmpty()) result.add(chunk.toString())
        return result
    }

    private fun streamingSource(): String = assets.open("markline_streaming.md").bufferedReader(Charsets.UTF_8).use { it.readText() }

    override fun onDestroy() {
        destroyed = true
        pauseStreaming()
        if (::stream.isInitialized) stream.close()
        if (::marklineView.isInitialized) marklineView.release()
        currentDocument?.close()
        currentDocument = null
        super.onDestroy()
    }

    override fun onStop() {
        pauseStreaming()
        scrollView.stopFollowingClock()
        if (::marklineView.isInitialized) marklineView.playbackPaused = true
        updatePlaybackStatus()
        super.onStop()
    }
}

private fun streamBadge(theme: SampleTheme) = CustomViewParam(
    layoutFunc = {
        val metrics = Paint().apply {
            textSize = MarklineParam.getSize(MLSize(13F, TypedValue.COMPLEX_UNIT_SP)) * screenDensity
        }.fontMetricsInt
        val height = (24F * screenDensity).roundToInt()
        val baseline = ((height - (metrics.descent - metrics.ascent)) / 2 - metrics.ascent) / screenDensity
        CustomViewSize(104.0, baseline.toDouble(), (24F - baseline).toDouble())
    },
    renderFunc = { context, attribute, _, _, _ ->
        TextView(context).apply {
            text = attribute["content"] ?: "原生状态标签"
            tag = "stream-demo-badge"
            textSize = 13F
            gravity = Gravity.CENTER
            includeFontPadding = false
            setPadding(0, 0, 0, 0)
            setTextColor(theme.badgeText)
            background = GradientDrawable().apply {
                setColor(theme.badgeBackground)
                cornerRadius = 4F * resources.displayMetrics.density
            }
        }
    }
)
