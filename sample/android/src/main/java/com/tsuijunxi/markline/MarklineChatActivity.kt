//
//  MarklineChatActivity.kt
//  Markline
//
//  Created by tsuijunxi on 11/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.graphics.Color
import android.graphics.Paint
import android.graphics.drawable.GradientDrawable
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.util.TypedValue
import android.view.Choreographer
import android.view.Gravity
import android.view.Menu
import android.view.MenuItem
import android.view.View
import android.view.ViewGroup
import android.view.inputmethod.EditorInfo
import android.widget.Button
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import androidx.recyclerview.widget.LinearLayoutManager
import androidx.recyclerview.widget.RecyclerView
import com.tsuijunxi.markline.api.*
import org.json.JSONArray
import org.json.JSONObject
import java.util.concurrent.Executors
import kotlin.math.abs
import kotlin.math.ceil
import kotlin.math.max
import kotlin.math.exp
import kotlin.math.roundToInt

/** Local-only QA host: messages retain documents and in-progress playback across row recycling. */
class MarklineChatActivity : AppCompatActivity() {
    private class Message(val id: Long, val assistant: Boolean, var source: String, val fixture: Int) {
        var status = "已完成"
        var document: MarklineDocument? = null
        var stream: MarklineStream? = null
        var generation = 0
        var chunks = emptyList<String>()
        var nextChunk = 0
        var awaiting = false
        var finishing = false
        var inputFinished = false
        var stopRequested = false
        var playback: MarklinePlaybackView? = null
    }
    private val main = Handler(Looper.getMainLooper())
    private val worker = Executors.newSingleThreadExecutor()
    private val messages = mutableListOf<Message>()
    private val holders = mutableSetOf<ChatHolder>()
    private var theme = SampleTheme(false)
    private lateinit var root: LinearLayout
    private lateinit var composer: LinearLayout
    private lateinit var list: RecyclerView
    private lateinit var manager: LinearLayoutManager
    private lateinit var chatAdapter: ChatAdapter
    private lateinit var input: EditText
    private lateinit var stop: Button
    private lateinit var retry: Button
    private lateinit var latest: Button
    private lateinit var hint: TextView
    private lateinit var fixture: JSONObject
    private lateinit var turns: JSONArray
    private var active: Message? = null
    private var epoch = 0
    private var nextId = 1L
    private var sampleIndex = 2
    private var autoRemaining = 0
    private var documentWidth = 0f
    private var following = true
    private var destroyed = false
    private var restored: String? = null
    private var followPosted = false
    private var refreshPosted = false
    private val frameClock = Choreographer.getInstance()
    private var followClockPosted = false
    private var lastFollowFrame = 0L
    private val followTick = object : Choreographer.FrameCallback {
        override fun doFrame(frameTimeNanos: Long) {
            followClockPosted = false
            if (destroyed || !following || !list.isAttachedToWindow || list.scrollState != RecyclerView.SCROLL_STATE_IDLE) {
                stopFollowingClock(); return
            }
            // Use the last completed layout even when playback has requested another.
            // Waiting for a frame with no pending layout can starve continuous playback.
            val waitingForLayout = list.isLayoutRequested
            val last = manager.findViewByPosition(messages.lastIndex) ?: run { stopFollowingClock(); return }
            val distance = manager.getDecoratedBottom(last) - (list.height - list.paddingBottom)
            if (abs(distance) <= 1) {
                if (distance != 0) list.scrollBy(0, distance)
                if (waitingForLayout) startFollowingClock() else stopFollowingClock()
                return
            }
            val elapsed = if (lastFollowFrame > 0) (frameTimeNanos - lastFollowFrame) / 1e9 else 1.0 / (list.display?.refreshRate?.takeIf { it > 0f } ?: 60f)
            lastFollowFrame = frameTimeNanos
            val step = (distance * (1.0 - exp(-elapsed.coerceAtMost(0.05) * 16.0))).roundToInt()
                .let { if (it == 0) distance.compareTo(0) else it }
            list.scrollBy(0, step)
            if (waitingForLayout || list.canScrollVertically(distance.compareTo(0))) startFollowingClock() else stopFollowingClock()
        }
    }
    private val tick = object : Runnable {
        override fun run() {
            if (destroyed || active == null || active?.finishing == true) return
            pump()
            if (active?.finishing == false) main.postDelayed(this, fixture.optLong("intervalMillis", 50L))
        }
    }
    private fun dp(value: Int) = (value * resources.displayMetrics.density + 0.5f).toInt()
    private fun background(color: Int) = GradientDrawable().apply { setColor(color); cornerRadius = dp(14).toFloat() }
    private fun button(title: String, action: () -> Unit) = Button(this).apply {
        text = title; textSize = 13f; isAllCaps = false; minWidth = 0; minimumWidth = 0
        setPadding(dp(8), 0, dp(8), 0); contentDescription = "chat-$title"; tag = "chat-$title"
        setOnClickListener { action() }
    }
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        MarklineEngine.init(application)
        theme = sampleTheme()
        title = "QA 聊天"; supportActionBar?.setDisplayHomeAsUpEnabled(true)
        fixture = JSONObject(assets.open("markline_chat.json").bufferedReader().use { it.readText() })
        turns = fixture.getJSONArray("turns"); restored = savedInstanceState?.getString("messages")
        root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setBackgroundColor(theme.background) }
        // Preserve the leading visible anchor when a streaming row grows.
        // Only the follow clock moves the viewport toward the new bottom.
        manager = LinearLayoutManager(this)
        chatAdapter = ChatAdapter()
        list = RecyclerView(this).apply {
            layoutManager = manager; adapter = chatAdapter; itemAnimator = null
            setPadding(dp(16), dp(8), dp(16), dp(8)); clipToPadding = false
            contentDescription = "chat-list"; tag = "chat-list"
            addOnScrollListener(object : RecyclerView.OnScrollListener() {
                override fun onScrollStateChanged(view: RecyclerView, state: Int) {
                    if (state == RecyclerView.SCROLL_STATE_DRAGGING) { following = false; stopFollowingClock(); updateControls() }
                    else if (state == RecyclerView.SCROLL_STATE_IDLE && following) followToBottom()
                }
                override fun onScrolled(view: RecyclerView, dx: Int, dy: Int) {
                    if (view.scrollState != RecyclerView.SCROLL_STATE_IDLE) {
                        following = manager.findViewByPosition(messages.lastIndex)?.let {
                            manager.getDecoratedBottom(it) - (list.height - list.paddingBottom) < dp(48)
                        } ?: !view.canScrollVertically(1)
                        updateControls()
                    }
                }
            })
        }
        root.addView(list, LinearLayout.LayoutParams(-1, 0, 1f))
        composer = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; setPadding(dp(10), dp(8), dp(10), dp(6)); setBackgroundColor(theme.surface)
        }
        val entry = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
        input = EditText(this).apply {
            hint = "输入问题，或直接发送示例问题"; textSize = 15f; maxLines = 3
            imeOptions = EditorInfo.IME_ACTION_SEND; contentDescription = "chat-input"; tag = "chat-input"
            setOnEditorActionListener { _, action, _ ->
                if (action == EditorInfo.IME_ACTION_SEND) { autoRemaining = 0; sendQuestion(); true } else false
            }
        }
        entry.addView(input, LinearLayout.LayoutParams(0, -2, 1f))
        entry.addView(button("发送") { autoRemaining = 0; sendQuestion() }, LinearLayout.LayoutParams(dp(64), dp(48)))
        composer.addView(entry)
        val commands = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
        stop = button("停止") { stopAnswer() }
        retry = button("重试") { retryAnswer() }
        latest = button("回到底部") { following = true; followToBottom(); updateControls() }
        hint = TextView(this).apply { textSize = 11f; setTextColor(Color.GRAY) }
        commands.addView(stop, LinearLayout.LayoutParams(dp(56), dp(40)))
        commands.addView(retry, LinearLayout.LayoutParams(dp(56), dp(40)))
        commands.addView(hint, LinearLayout.LayoutParams(0, -2, 1f))
        commands.addView(latest, LinearLayout.LayoutParams(dp(92), dp(40)))
        composer.addView(commands); root.addView(composer)
        setContentView(root)
        applyThemeToChrome()
        list.addOnLayoutChangeListener { _, left, _, right, _, _, _, _, _ ->
            val width = max(80f, (right-left).toFloat()/resources.displayMetrics.density - 56f)
            if (documentWidth == 0f) {
                documentWidth = width
                val state = restored; restored = null
                if (state != null) restoreMessages(state) else resetChat()
            } else if (abs(width-documentWidth) > 1f) {
                cancelStreams(); documentWidth = width
                messages.filter { it.assistant }.forEach { rebuild(it) }
            }
        }
    }
    private fun applyThemeToChrome() {
        root.setBackgroundColor(theme.background)
        composer.setBackgroundColor(theme.surface)
        input.setTextColor(theme.foreground); input.setHintTextColor(theme.muted)
        hint.setTextColor(theme.muted)
        fun update(view: View) {
            if (view is Button) {
                view.setTextColor(android.content.res.ColorStateList(
                    arrayOf(intArrayOf(-android.R.attr.state_enabled), intArrayOf()), intArrayOf(theme.muted, theme.foreground)))
                view.backgroundTintList = android.content.res.ColorStateList.valueOf(theme.surface)
            }
            if (view is ViewGroup) for (i in 0 until view.childCount) update(view.getChildAt(i))
        }
        update(composer)
    }

    override fun onConfigurationChanged(configuration: android.content.res.Configuration) {
        super.onConfigurationChanged(configuration)
        val next = sampleTheme()
        if (next == theme) return
        theme = next
        applyThemeToChrome()
        main.removeCallbacks(tick)
        val receiving = active
        messages.filter { it.assistant && it !== receiving }.forEach { releasePlayback(it); rebuild(it) }
        if (receiving != null) {
            val completing = receiving.finishing
            receiving.stream?.close()
            val generation = ++receiving.generation
            val requestEpoch = epoch
            releasePlayback(receiving)
            createPlayback(receiving)
            val source = MarklineStream(param(""), preparesPlayback = true)
            receiving.stream = source; receiving.awaiting = true; receiving.finishing = false
            source.replaceContent(receiving.source) { update ->
                if (!destroyed && receiving.stream === source && receiving.generation == generation) {
                    update.document?.takeIf { update.published }?.let { document ->
                        receiving.playback?.let { playback ->
                            val retained = document.retain()
                            if (!playback.adoptDocument(retained)) retained.close()
                            playback.showAll()
                        }
                    }
                }
                accept(receiving, source, generation, requestEpoch, update)
                if (!destroyed && receiving.stream === source && active === receiving) {
                    if (completing) finishActive(receiving.status) else main.post(tick)
                }
            }
        }
        refreshRows()
    }

    override fun onCreateOptionsMenu(menu: Menu): Boolean {
        menu.add(0, 1, 0, "连问5轮").setShowAsAction(MenuItem.SHOW_AS_ACTION_IF_ROOM)
        menu.add(0, 2, 1, "重置").setShowAsAction(MenuItem.SHOW_AS_ACTION_IF_ROOM)
        return true
    }
    override fun onOptionsItemSelected(item: MenuItem): Boolean = when (item.itemId) {
        android.R.id.home -> { finish(); true }
        1 -> { autoRemaining = 5; sendQuestion(); true }
        2 -> { resetChat(); true }
        else -> super.onOptionsItemSelected(item)
    }
    private fun param(content: String) = MarklineParam(
        content, MLSize(documentWidth, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_SP),
        foregroundColor = theme.foreground, backgroundColor = theme.surface,
        layoutStyle = theme.style().copy(showsCodeBlockLanguage = true, showsCodeBlockCopyButton = true,
            codeContentInsets = MarklineInsets(8.0, 8.0, 8.0, 8.0)),
        customElements = listOf(CustomElementRegistration(CustomElementKey.tag("chat-status"), CustomElementProvider { request, _ ->
            val paint = Paint().apply { textSize = 13f }
            val metrics = paint.fontMetrics
            val height = (24.0-ceil((metrics.descent-metrics.ascent).toDouble()))*0.5 - metrics.ascent
            PreparedCustomElement.hosted(CustomElementSize(90.0, height, 24.0-height), accessibilityText = request.body) { context, _, _ ->
                TextView(context).apply {
                    setTextSize(TypedValue.COMPLEX_UNIT_DIP, 13f); includeFontPadding = false
                    gravity = Gravity.CENTER; text = request.body.ifEmpty { "等待确认" }
                    setTextColor(theme.badgeText)
                    background = GradientDrawable().apply { setColor(theme.badgeBackground); cornerRadius = 5*resources.displayMetrics.density }
                }
            }
        }))
    )
    private fun message(assistant: Boolean, source: String, fixture: Int): Message =
        Message(nextId++, assistant, source, fixture).also { messages.add(it) }
    private fun resetChat() {
        ++epoch; cancelStreams()
        holders.toList().forEach { it.unbind() }
        messages.forEach { it.document?.close() }; messages.clear()
        sampleIndex = 2; following = true
        for (i in 0 until minOf(2, turns.length())) {
            val turn = turns.getJSONObject(i)
            message(false, turn.getString("question"), i)
            rebuild(message(true, turn.getString("answer"), i))
        }
        chatAdapter.notifyDataSetChanged(); updateControls()
    }
    private fun rebuild(message: Message) {
        val generation = ++message.generation; val requestEpoch = epoch; val parameters = param(message.source)
        worker.execute {
            val document = try { MarklineEngine.buildDocument(parameters) } catch (_: Exception) { null }
            main.post {
                if (destroyed || epoch != requestEpoch || message.generation != generation || message !in messages) document?.close()
                else {
                    val previous = message.document; message.document = document
                    if (document == null) message.status = "构建失败，可重试"
                    refreshRows(); previous?.close()
                }
            }
        }
    }
    private fun chunks(source: String): List<String> {
        val sizes = fixture.getJSONArray("chunkSizes")
        val result = mutableListOf<String>(); var offset = 0; var index = 0
        while (offset < source.length) {
            var end = minOf(source.length, offset+max(1, sizes.getInt(index++ % sizes.length())))
            if (end < source.length && Character.isHighSurrogate(source[end-1])) ++end
            result.add(source.substring(offset, end)); offset = end
        }
        return result
    }
    private fun sendQuestion() {
        finishActive("已停止"); following = true
        val index = sampleIndex++ % turns.length(); val turn = turns.getJSONObject(index)
        val question = input.text.toString().trim().ifEmpty { turn.getString("question") }
        val insertionStart = messages.size
        message(false, question, index); val answer = message(true, "", index)
        input.setText(""); chatAdapter.notifyItemRangeInserted(insertionStart, 2)
        start(answer); followToBottom()
    }
    private fun start(message: Message) {
        message.stream?.close(); ++message.generation
        releasePlayback(message)
        message.inputFinished = false; message.stopRequested = false
        val previous = message.document; message.document = null
        message.source = ""; message.status = "正在回答"; message.nextChunk = 0; message.awaiting = false; message.finishing = false
        message.chunks = chunks(turns.getJSONObject(message.fixture).getString("answer"))
        message.stream = MarklineStream(param(""), preparesPlayback = true); active = message
        createPlayback(message)
        main.removeCallbacks(tick); main.post(tick); refreshRows(); previous?.close(); updateControls()
    }
    private fun createPlayback(message: Message) {
        val generation = message.generation
        val requestEpoch = epoch
        val playback = MarklinePlaybackView(this).apply { playbackEnabled = true; playbackRate = 60.0; loadingIndicatorEnabled = true; textFadeEnabled = true }
        val sourceStream = message.stream
        playback.buildDemandHandler = { sourceStream?.setBuildDemand(it) }
        message.playback = playback
        playback.setOnTouchListener { _, event ->
            if (event.actionMasked == android.view.MotionEvent.ACTION_DOWN) { following = false; stopFollowingClock(); updateControls() }
            false
        }
        playback.listener = object : MarklinePlaybackView.Listener {
            override fun onPresentationChanged(view: MarklinePlaybackView) {
                if (!destroyed && requestEpoch == epoch && message.generation == generation) scheduleRefresh()
            }
            override fun onPlaybackComplete(view: MarklinePlaybackView) {
                if (message.inputFinished) main.post {
                    if (!destroyed && requestEpoch == epoch && message.generation == generation && message.playback === view && message in messages) {
                        // Preserve the visible native host and its loaded images.
                        view.listener = null
                        if (!view.isAttachedToWindow) releasePlayback(message)
                        if (!message.stopRequested) message.status = "已完成"
                        scheduleRefresh(); continueConversationAfter(message)
                    }
                }
            }
        }
    }

    private fun releasePlayback(message: Message) {
        val playback = message.playback ?: return
        message.playback = null
        if (message.status == "展示中") message.status = if (message.stopRequested) "已停止" else "已完成"
        playback.listener = null
        playback.playbackChangeHandler = null; playback.playbackCompletionHandler = null
        (playback.parent as? ViewGroup)?.removeView(playback)
        playback.release()
    }
    private fun continueConversationAfter(message: Message) {
        if (autoRemaining <= 0 || active != null || messages.lastOrNull() !== message) return
        --autoRemaining
        val requestEpoch = epoch; val generation = message.generation
        main.postDelayed({
            if (!destroyed && requestEpoch == epoch && message.generation == generation && autoRemaining > 0 && active == null && messages.lastOrNull() === message)
                sendQuestion()
        }, 800)
    }
    private fun scheduleRefresh() {
        if (refreshPosted || destroyed) return
        refreshPosted = true
        list.postOnAnimation {
            refreshPosted = false
            if (!destroyed) { refreshRows(); updateControls() }
        }
    }
    private fun pump() {
        val message = active ?: return
        if (message.awaiting || message.finishing) return
        if (message.nextChunk == message.chunks.size) { finishActive("已完成"); return }
        message.awaiting = true
        val source = message.stream ?: return
        val chunk = message.chunks[message.nextChunk++]; message.source += chunk
        val generation = message.generation; val requestEpoch = epoch
        source.appendChunk(chunk) { accept(message, source, generation, requestEpoch, it) }
    }
    private fun accept(message: Message, source: MarklineStream, generation: Int, requestEpoch: Int, update: MarklineStreamUpdate) {
        if (destroyed || requestEpoch != epoch || message !in messages || message.generation != generation || message.stream !== source) {
            update.document?.close(); return
        }
        message.awaiting = false
        val previous = message.document
        if (update.final) message.inputFinished = true
        if (update.published) {
            message.document = update.document
            message.playback?.let { playback ->
                val retained = update.document!!.retain()
                if (!playback.applyStreamUpdate(update.copy(document = retained))) retained.close()
                if (message.stopRequested) playback.showAll()
            }
        } else update.document?.close()
        if (update.status == MarklineStreamRenderStatus.BUILD_FAILED) {
            message.status = "构建失败，可重试"; source.close(); message.stream = null
            releasePlayback(message)
            if (active === message) { active = null; main.removeCallbacks(tick); autoRemaining = 0 }
        }
        if (update.final) {
            source.close(); message.stream = null
            if (active === message) {
                active = null
                if (!message.stopRequested && message.playback?.isPlaybackComplete == false) message.status = "展示中"
                if (message.playback == null) continueConversationAfter(message)
            }
        }
        refreshRows()
        if (previous !== message.document) previous?.close()
        updateControls()
    }
    private fun finishActive(status: String) {
        main.removeCallbacks(tick)
        val message = active ?: return
        if (message.finishing) return
        message.finishing = true; message.status = status
        message.stopRequested = status != "已完成"
        if (message.stopRequested) message.playback?.showAll()
        val source = message.stream ?: return
        val generation = message.generation; val requestEpoch = epoch
        source.finish { accept(message, source, generation, requestEpoch, it) }; updateControls()
    }
    private fun stopAnswer() {
        autoRemaining = 0; finishActive("已停止")
        messages.forEach { message -> message.playback?.takeUnless { it.isPlaybackComplete }?.let {
            message.stopRequested = true
            if (message.inputFinished) message.status = "已停止"
            it.showAll()
        } }
        updateControls()
    }
    private fun retryAnswer() {
        autoRemaining = 0; finishActive("已停止")
        messages.lastOrNull { it.assistant }?.let { start(it) }
    }
    private fun cancelStreams() {
        main.removeCallbacks(tick); active = null; autoRemaining = 0
        messages.forEach { message ->
            message.stream?.close(); message.stream = null
            if (message.status == "正在回答") message.status = "已停止"
            ++message.generation
            releasePlayback(message)
        }
        stopFollowingClock()
    }
    private fun refreshRows() {
        val position = manager.findFirstVisibleItemPosition()
        val anchor = manager.findViewByPosition(position)
        val top = anchor?.let { manager.getDecoratedTop(it)-list.paddingTop }
        holders.toList().forEach { holder -> holder.message?.let { holder.bind(it) } }
        list.requestLayout()
        if (following) followToBottom()
        else if (top != null && list.scrollState == RecyclerView.SCROLL_STATE_IDLE) {
            val requestEpoch = epoch
            list.post {
                if (!destroyed && requestEpoch == epoch && !following && list.scrollState == RecyclerView.SCROLL_STATE_IDLE)
                    manager.scrollToPositionWithOffset(position, top)
            }
        }
    }
    private fun followToBottom() {
        if (followPosted) return
        followPosted = true
        list.post {
            followPosted = false
            if (destroyed || !following || list.scrollState != RecyclerView.SCROLL_STATE_IDLE || messages.isEmpty()) return@post
            val last = messages.lastIndex
            if (manager.findViewByPosition(last) == null) manager.scrollToPosition(last)
            list.post {
                if (!destroyed && following && list.scrollState == RecyclerView.SCROLL_STATE_IDLE) {
                    startFollowingClock()
                }
            }
        }
    }
    private fun startFollowingClock() {
        if (followClockPosted || destroyed || !following || !list.isAttachedToWindow) return
        followClockPosted = true
        frameClock.postFrameCallback(followTick)
    }
    private fun stopFollowingClock() {
        frameClock.removeFrameCallback(followTick); followClockPosted = false; lastFollowFrame = 0L
    }
    private fun updateControls() {
        val presenting = messages.any { it.playback?.isPlaying == true }
        stop.isEnabled = (active != null && active?.finishing == false) || presenting; retry.isEnabled = messages.isNotEmpty()
        latest.visibility = if (following) View.INVISIBLE else View.VISIBLE
        hint.text = if (active != null) "本地模拟 · 接收中" else if (presenting) "本地模拟 · 展示中" else "本地模拟 · 就绪"
    }
    private inner class ChatHolder(val row: LinearLayout) : RecyclerView.ViewHolder(row) {
        val bubble = LinearLayout(this@MarklineChatActivity).apply {
            orientation = LinearLayout.VERTICAL; setPadding(dp(12), dp(8), dp(12), dp(12))
        }
        private val header = LinearLayout(this@MarklineChatActivity).apply { gravity = Gravity.CENTER_VERTICAL }
        private val status = TextView(this@MarklineChatActivity).apply { textSize = 12f; setTextColor(Color.GRAY) }
        private val copy = button("复制") {
            val content = message?.document?.getRawContent() ?: message?.source ?: ""
            (getSystemService(Context.CLIPBOARD_SERVICE) as ClipboardManager).setPrimaryClip(ClipData.newPlainText("回答", content))
        }
        private val question = TextView(this@MarklineChatActivity).apply { textSize = 16f }
        private val placeholder = TextView(this@MarklineChatActivity).apply { text = "正在准备回答…"; textSize = 16f; setTextColor(Color.GRAY) }
        private val markdown = MarklineView(this@MarklineChatActivity).apply {
            setOnTouchListener { _, event ->
                if (event.actionMasked == android.view.MotionEvent.ACTION_DOWN) { following = false; updateControls() }
                false
            }
        }
        private var boundDocument: MarklineDocument? = null
        private var mountedPlayback: MarklinePlaybackView? = null
        var message: Message? = null
        init {
            header.addView(status, LinearLayout.LayoutParams(0, dp(24), 1f))
            header.addView(copy, LinearLayout.LayoutParams(dp(48), dp(32)))
            bubble.addView(header); bubble.addView(question); bubble.addView(placeholder); bubble.addView(markdown)
            row.addView(bubble)
        }
        fun bind(next: Message) {
            if (next !in messages) { unbind(); message = null; return }
            if (message !== next) unbind()
            message = next; holders.add(this)
            row.gravity = if (next.assistant) Gravity.START else Gravity.END
            bubble.layoutParams = LinearLayout.LayoutParams(if (next.assistant) -1 else -2, -2)
            bubble.background = background(if (next.assistant) theme.surface else 0xff2e64d4.toInt())
            question.maxWidth = (list.width*0.78f).toInt(); question.setTextColor(Color.WHITE)
            question.text = next.source; question.visibility = if (next.assistant) View.GONE else View.VISIBLE
            header.visibility = if (next.assistant) View.VISIBLE else View.GONE
            status.setTextColor(theme.muted); placeholder.setTextColor(theme.muted)
            copy.setTextColor(theme.foreground)
            copy.backgroundTintList = android.content.res.ColorStateList.valueOf(theme.surface)
            status.text = "Markline · ${next.status}"
            val playback = if (next.assistant) next.playback else null
            if (mountedPlayback !== playback) {
                mountedPlayback?.let { if (it.parent === bubble) bubble.removeView(it) }
                mountedPlayback = playback
            }
            if (playback != null && playback.parent !== bubble) {
                (playback.parent as? ViewGroup)?.removeView(playback)
                bubble.addView(playback, LinearLayout.LayoutParams(-1, -2))
            }
            val document = if (next.assistant && playback == null) next.document else null
            val displayHeight = playback?.displayHeight?.toDouble() ?: document?.getHeight()?.toDouble() ?: 0.0
            placeholder.visibility = if (next.assistant && displayHeight <= 0) View.VISIBLE else View.GONE
            copy.isEnabled = next.assistant && !next.document?.getRawContent().isNullOrEmpty()
            markdown.visibility = if (document == null || document.getHeight() == 0) View.GONE else View.VISIBLE
            if (boundDocument !== document) {
                if (document == null) markdown.release() else markdown.adoptDocument(document.retain())
                boundDocument = document
            }
        }
        fun unbind() {
            mountedPlayback?.let { if (it.parent === bubble) bubble.removeView(it) }
            // Completed containers live only while visible; history uses the static document.
            message?.let { current ->
                if (current.inputFinished && current.playback?.let { it.isPlaybackComplete && it.playbackCompletionHandler == null } == true) releasePlayback(current)
            }
            mountedPlayback = null
            markdown.release(); boundDocument = null; holders.remove(this)
        }
    }
    private inner class ChatAdapter : RecyclerView.Adapter<ChatHolder>() {
        init { setHasStableIds(true) }
        override fun getItemId(position: Int) = messages[position].id
        override fun getItemCount() = messages.size
        override fun onCreateViewHolder(parent: ViewGroup, type: Int) = ChatHolder(LinearLayout(this@MarklineChatActivity).apply {
            orientation = LinearLayout.HORIZONTAL; setPadding(0, dp(6), 0, dp(10))
            layoutParams = RecyclerView.LayoutParams(-1, -2)
        })
        override fun onBindViewHolder(holder: ChatHolder, position: Int) = holder.bind(messages[position])
        override fun onViewAttachedToWindow(holder: ChatHolder) { holder.message?.let { holder.bind(it) } }
        override fun onViewDetachedFromWindow(holder: ChatHolder) = holder.unbind()
        override fun onViewRecycled(holder: ChatHolder) { holder.unbind(); holder.message = null }
    }
    override fun onSaveInstanceState(outState: Bundle) {
        val state = JSONArray()
        messages.forEach { state.put(JSONObject().put("assistant", it.assistant).put("source", it.source).put("fixture", it.fixture).put("status", if (it.stream != null) "已停止" else it.status)) }
        outState.putString("messages", state.toString()); super.onSaveInstanceState(outState)
    }
    private fun restoreMessages(source: String) {
        val state = JSONArray(source)
        for (i in 0 until state.length()) {
            val item = state.getJSONObject(i)
            val message = message(item.getBoolean("assistant"), item.getString("source"), item.getInt("fixture"))
            message.status = item.getString("status"); if (message.assistant) rebuild(message)
        }
        sampleIndex = messages.count { it.assistant }; chatAdapter.notifyDataSetChanged(); updateControls()
    }
    override fun onStart() {
        super.onStart()
        messages.forEach { it.playback?.playbackPaused = false }
        if (active != null && active?.finishing == false) main.post(tick)
        if (following) followToBottom()
    }
    override fun onStop() {
        main.removeCallbacks(tick); stopFollowingClock()
        messages.forEach { it.playback?.playbackPaused = true }
        super.onStop()
    }
    override fun onDestroy() {
        destroyed = true; ++epoch; cancelStreams()
        holders.toList().forEach { it.unbind() }; messages.forEach { it.document?.close() }
        worker.shutdownNow()
        super.onDestroy()
    }
}
