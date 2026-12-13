//
//  MarklineSearchActivity.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.text.Editable
import android.text.TextWatcher
import android.util.TypedValue
import android.view.Gravity
import android.view.ViewGroup
import android.view.inputmethod.EditorInfo
import android.widget.CheckBox
import android.widget.EditText
import android.widget.ImageButton
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import androidx.activity.ComponentActivity
import androidx.appcompat.content.res.AppCompatResources
import com.dd.plist.NSArray
import com.dd.plist.PropertyListParser
import com.tsuijunxi.markline.api.MLSize
import com.tsuijunxi.markline.api.MarklineDocument
import com.tsuijunxi.markline.api.MarklineEngine
import com.tsuijunxi.markline.api.MarklineParam
import com.tsuijunxi.markline.api.MarklineView
import com.tsuijunxi.markline.api.TexAlignment
import java.util.concurrent.Executors
import java.util.concurrent.Future

class MarklineSearchActivity : ComponentActivity() {
    private val handler = Handler(Looper.getMainLooper())
    private val worker = Executors.newSingleThreadExecutor()
    private lateinit var queryField: EditText
    private lateinit var caseSensitive: CheckBox
    private lateinit var status: TextView
    private lateinit var marklineView: MarklineView
    private var document: MarklineDocument? = null
    private var searchRevision = 0L
    private var queryTask: Future<*>? = null
    private var destroyed = false
    private val search = Runnable { searchDocument() }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val root = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(16), dp(8), dp(16), dp(16))
        }
        val heading = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
        heading.addView(ImageButton(this).apply {
            contentDescription = "返回"
            setImageDrawable(AppCompatResources.getDrawable(context, androidx.appcompat.R.drawable.abc_ic_ab_back_material))
            setBackgroundColor(android.graphics.Color.TRANSPARENT)
            setOnClickListener { finish() }
        }, LinearLayout.LayoutParams(dp(48), dp(48)))
        heading.addView(TextView(this).apply { text = "正文搜索"; textSize = 18f })
        root.addView(heading)

        val input = LinearLayout(this).apply { gravity = Gravity.CENTER_VERTICAL }
        queryField = EditText(this).apply {
            tag = "search-query"
            hint = "搜索正文"
            isSingleLine = true
            imeOptions = EditorInfo.IME_ACTION_SEARCH
            setOnEditorActionListener { _, action, _ ->
                if (action != EditorInfo.IME_ACTION_SEARCH) false else {
                    handler.removeCallbacks(search)
                    searchDocument()
                    true
                }
            }
        }
        input.addView(queryField, LinearLayout.LayoutParams(0, dp(48), 1f))
        input.addView(ImageButton(this).apply {
            tag = "search-clear"
            contentDescription = "清除搜索"
            setImageResource(android.R.drawable.ic_menu_close_clear_cancel)
            setBackgroundColor(android.graphics.Color.TRANSPARENT)
            setOnClickListener { queryField.setText("") }
        }, LinearLayout.LayoutParams(dp(48), dp(48)))
        root.addView(input)
        caseSensitive = CheckBox(this).apply {
            text = "区分大小写"
            setOnCheckedChangeListener { _, _ -> scheduleSearch() }
        }
        root.addView(caseSensitive)
        status = TextView(this).apply {
            tag = "search-status"
            text = "构建中"
            setPadding(0, dp(8), 0, dp(8))
        }
        root.addView(status)
        marklineView = MarklineView(this)
        val scroll = ScrollView(this).apply {
            addView(marklineView, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
        }
        root.addView(scroll, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f))
        setContentView(root)
        queryField.addTextChangedListener(object : TextWatcher {
            override fun beforeTextChanged(s: CharSequence?, start: Int, count: Int, after: Int) = Unit
            override fun onTextChanged(s: CharSequence?, start: Int, before: Int, count: Int) = scheduleSearch()
            override fun afterTextChanged(s: Editable?) = Unit
        })
        marklineView.post {
            if (destroyed) return@post
            val width = marklineView.width / resources.displayMetrics.density
            val theme = sampleTheme()
            worker.execute {
                // Read the current page's source on the worker, avoiding a large Intent payload.
                val built = runCatching {
                    val param = MarklineParam(source(), MLSize(width, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_SP),
                        fontName = "sans", foregroundColor = theme.foreground, backgroundColor = theme.surface,
                        layoutStyle = theme.style(), alignment = TexAlignment.NATURAL,
                        enableSemanticContentRightToLeft = false,
                        customViews = mapOf("markline-input" to inputCustomView()))
                    MarklineEngine.buildDocument(param)
                }.getOrNull()
                handler.post {
                    if (destroyed) {
                        built?.close()
                    } else if (built == null) {
                        status.text = "构建失败"
                    } else {
                        document = built
                        check(marklineView.adoptDocument(built))
                        scheduleSearch()
                    }
                }
            }
        }
    }

    private fun scheduleSearch() {
        ++searchRevision
        handler.removeCallbacks(search)
        queryTask?.cancel(false)
        marklineView.clearSearchHighlights()
        status.text = when {
            document == null -> "构建中"
            queryField.text.isEmpty() -> "0 处匹配"
            else -> "搜索中"
        }
        if (document != null && queryField.text.isNotEmpty()) handler.postDelayed(search, 200)
    }

    private fun searchDocument() {
        val source = document ?: return
        val query = queryField.text.toString()
        if (query.isEmpty() || destroyed) return
        val ticket = ++searchRevision
        val sensitive = caseSensitive.isChecked
        queryTask?.cancel(false)
        queryTask = worker.submit {
            val matches = source.findText(query, caseSensitive = sensitive)
            handler.post {
                // The ticket tracks query order; the view also checks the source document.
                if (!destroyed && ticket == searchRevision && marklineView.applySearchResults(source, matches)) {
                    marklineView.activeSearchResultIndex = if (matches.isEmpty()) -1 else 0
                    status.text = "${matches.size} 处匹配"
                }
            }
        }
    }

    override fun onDestroy() {
        destroyed = true
        ++searchRevision
        handler.removeCallbacks(search)
        queryTask?.cancel(false)
        marklineView.release()
        val source = document
        document = null
        // Finish any in-flight query before closing its document, without blocking the UI.
        worker.execute { source?.close() }
        worker.shutdown()
        super.onDestroy()
    }

    private fun dp(value: Int): Int = (value * resources.displayMetrics.density).toInt()

    private fun source(): String = intent.getStringExtra(EXTRA_CONTENT)
        ?: assets.open(requireNotNull(intent.getStringExtra(EXTRA_PLIST))).use { stream ->
            val samples = PropertyListParser.parse(stream) as NSArray
            samples.array.joinToString("\n\n") { it.toJavaObject(String::class.java) }
        }

    companion object {
        const val EXTRA_CONTENT = "search_content"
        const val EXTRA_PLIST = "search_plist"
    }
}
