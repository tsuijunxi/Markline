package com.tsuijunxi.markline

import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.content.Context
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.TypedValue
import android.view.ViewGroup
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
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
import com.tsuijunxi.markline.native_.plugin.CustomBaseView
import com.tsuijunxi.markline.native_.plugin.ICustomViewGenerator
import com.tsuijunxi.markline.native_.utils.IView
import java.text.BreakIterator
import java.util.Locale

class MarklineStreamActivity : ComponentActivity() {
    private val handler = Handler(Looper.getMainLooper())
    private lateinit var profileView: TextView
    private lateinit var reuseSwitch: Switch
    private lateinit var marklineView: MarklinePlaybackView
    private lateinit var playbackSwitch: Switch
    private lateinit var playbackStatus: TextView
    private lateinit var playbackPauseButton: Button
    private lateinit var scrollView: ScrollView
    private var playbackRate = 60.0
    private var receivedFinal = false
    private var destroyed = false
    private lateinit var stream: MarklineStream
    private var currentDocument: MarklineDocument? = null
    private var chunks = emptyList<String>()
    private var nextChunkIndex = 0
    private var running = false
    private var awaitingUpdate = false
    private var profileSampleCount = 0
    private var accumulatedBuildMillis = 0.0
    private val comparisonSummaries = mutableMapOf<Boolean, String>()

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
        profileView = TextView(this).apply {
            setTextColor(Color.DKGRAY)
            textSize = 12F
            setPadding(0, 8.dp2px(), 0, 8.dp2px())
        }
        val content = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        content.addView(profileView, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
        scrollView = ScrollView(this)
        scrollView.addView(content, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
        root.addView(scrollView, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f))
        setContentView(root)
        resetStreaming(content)
    }

    private fun resetStreaming(parent: LinearLayout? = marklineView.parent as? LinearLayout) {
        pauseStreaming()
        if (::stream.isInitialized) stream.close()
        nextChunkIndex = 0
        awaitingUpdate = false
        receivedFinal = false
        profileSampleCount = 0
        accumulatedBuildMillis = 0.0
        comparisonSummaries.remove(reuseSwitch.isChecked)
        chunks = chunksForSource(streamingSource(), 240)
        val widthDp = resources.displayMetrics.widthPixels / resources.displayMetrics.density - 32F
        val param = MarklineParam(content = "流式输出准备中…", maxWidth = MLSize(widthDp, TypedValue.COMPLEX_UNIT_DIP), fontSize = MLSize(16F, TypedValue.COMPLEX_UNIT_SP), alignment = TexAlignment.NATURAL, enableSemanticContentRightToLeft = true)
        stream = MarklineStream(param, renderObjectReuseEnabled = reuseSwitch.isChecked)
        stream.registerViewGenerator("stream-badge", StreamBadgeGenerator())
        val document = MarklineEngine.buildDocument(param) ?: return
        if (::marklineView.isInitialized) {
            parent?.removeView(marklineView)
            marklineView.release()
            currentDocument?.close()
        }
        currentDocument = document
        marklineView = MarklinePlaybackView(this).apply {
            bindDocument(document)
            playbackEnabled = playbackSwitch.isChecked
            showAll()
            playbackRate = this@MarklineStreamActivity.playbackRate
            playbackChangeHandler = { _, _ ->
                updatePlaybackStatus()
                scrollView.post { if (!destroyed) scrollView.fullScroll(View.FOCUS_DOWN) }
            }
            playbackCompletionHandler = { updatePlaybackStatus() }
        }
        parent?.addView(marklineView, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
        profileView.text = "等待开始"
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
        if (!marklineView.applyStreamUpdate(update)) {
            nextDocument?.close()
            return
        }
        currentDocument?.close()
        currentDocument = null
        receivedFinal = update.final
        updatePlaybackStatus()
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

    private fun streamingSource(): String = """
        # Markline 流式渲染

        稳定段落会复用 **Block AST**、RenderNode 和段落排版事务。

        ## 图片与原生组件

        山景照片通过图片加载器异步加载，声明尺寸让加载前后的占位保持一致。

        <img src="https://www.markdownguide.org/assets/images/san-juan-mountains.jpg" alt="圣胡安山脉" width="240" height="128" />

        当前状态：<stream-badge>原生状态标签</stream-badge>，这个标签由 TextView 展示，与前后文字一起参与排版和播放。

        > العربية تختبر اتجاه النص من اليمين إلى اليسار。

        - 事件和选择仍绑定当前 publication
        - 旧 revision 不会覆盖新内容
        - 😀 emoji 与系统回退字体继续走同一排版链路

        | 阶段 | 策略 |
        | --- | --- |
        | Parse | mutable tail |
        | Layout | stable block reuse |
        | Publish | atomic snapshot |

        ```cpp
        auto document = engine.buildDocument(param);
        stream.appendChunk(chunk);
        playback.applyStreamUpdate(update);
        ```

        大批内容到达后，正文逐步出现；代码按行、表格按整行展示。暂停播放不会暂停接收和构建，显示全部则直接展示最新结果。

        这里继续加入一段较长的正文，用来观察接收完成后仍在播放的情形。输入分批到达，但播放进度不必跟随每一批输入立即跳到末尾。多份已经构建的结果只保留当前展示与最新待展示版本，而不是积压每一份中间结果。

        最后一段会随着 chunk 持续增长，用来验证不完整 Markdown 与最终收口。
    """.trimIndent()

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
        if (::marklineView.isInitialized) marklineView.playbackPaused = true
        updatePlaybackStatus()
        super.onStop()
    }
}

private class StreamBadgeGenerator : ICustomViewGenerator {
    override fun layoutView(name: String, attribute: Map<String, String>): FloatArray = floatArrayOf(104F, 24F, 0F)

    override fun createView(name: String, attribute: Map<String, String>): IView = object : CustomBaseView(
        MLSize(104F, TypedValue.COMPLEX_UNIT_DIP), MLSize(24F, TypedValue.COMPLEX_UNIT_DIP), MLSize(0F, TypedValue.COMPLEX_UNIT_DIP)
    ) {
        override fun createAndroidView(context: Context): View = TextView(context).apply {
            text = attribute["content"] ?: "原生状态标签"
            tag = "stream-demo-badge"
            textSize = 13F
            gravity = Gravity.CENTER
            includeFontPadding = false
            setTextColor(Color.rgb(20, 102, 79))
            background = GradientDrawable().apply {
                setColor(Color.rgb(222, 245, 235))
                cornerRadius = 4F * resources.displayMetrics.density
            }
        }
    }
}
