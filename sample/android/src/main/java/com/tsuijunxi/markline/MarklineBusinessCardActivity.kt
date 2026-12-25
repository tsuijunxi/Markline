//
//  MarklineBusinessCardActivity.kt
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.content.Context
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.os.Bundle
import android.util.TypedValue
import android.view.Gravity
import android.view.ViewGroup
import android.widget.*
import androidx.appcompat.app.AppCompatActivity
import com.tsuijunxi.markline.api.*
import com.tsuijunxi.markline.native_.utils.screenDensity
import java.lang.ref.WeakReference
import java.util.concurrent.Executors
import kotlin.math.ceil
import kotlin.math.roundToInt

/** One document owns all Markdown; business supplies only the gallery and buttons. */
class MarklineBusinessCardActivity : AppCompatActivity() {
    private val worker = Executors.newSingleThreadExecutor()
    private lateinit var content: LinearLayout
    private var generation = 0
    private var expanded = false
    private var favorite = false
    private var parentView: MarklineView? = null

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        title = "业务组合卡片"
        expanded = savedInstanceState?.getBoolean("expanded") ?: false
        favorite = savedInstanceState?.getBoolean("favorite") ?: false
        MarklineEngine.init(application)
        content = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(px(16.0), px(16.0), px(16.0), px(24.0))
        }
        setContentView(ScrollView(this).apply {
            setBackgroundColor(Color.rgb(245, 247, 250)); addView(content)
        })
        content.requestFocus()
        content.post { rebuild() }
    }

    private fun rebuild() {
        val width = (content.width - content.paddingLeft - content.paddingRight) / screenDensity.toDouble()
        if (width <= 32.0) return
        val revision = ++generation
        val isExpanded = expanded
        val owner = WeakReference(this)
        worker.execute {
            try {
                val provider = CustomElementProvider(declaration = { request ->
                    val body = request.body
                    val opening = "<markdown id=\"description\">"
                    val start = body.indexOf(opening)
                    val source = if (start < 0) "" else {
                        val first = start + opening.length
                        val end = body.indexOf("</markdown>", first).let { if (it < 0) body.length else it }
                        body.substring(first, end)
                    }
                    CustomElementDeclaration(markdownIdentifier = "description", markdownSource = source)
                }) { _, layout ->
                    val body = layout.measureMarkdown(layout.maximumWidth - 32.0)
                    PreparedCustomElement.hosted(CustomElementSize(layout.maximumWidth, 156.0 + body.height + 76.0), CustomElementRect(16.0, 156.0, body.width, body.height)) { context, _, _ ->
                    BusinessCardView(context, isExpanded, owner.get()?.favorite ?: false, { selected -> owner.get()?.favorite = selected }) {
                        owner.get()?.let { activity -> activity.expanded = !activity.expanded; activity.rebuild() }
                    }
                }
                }
                val binding = CustomElementRegistration(CustomElementKey.tag("business-card"), provider, CustomElementStructure.MarkdownContainer)
                val parent = requireNotNull(MarklineEngine.buildDocument(MarklineParam(
                    businessCardSource(isExpanded),
                    MLSize(width.toFloat(), TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP),
                    foregroundColor = Color.rgb(31, 41, 55), backgroundColor = Color.WHITE, customElements = listOf(binding)
                )))
                runOnUiThread {
                    if (isDestroyed || revision != generation) { parent.close(); return@runOnUiThread }
                    releaseCurrent()
                    val view = MarklineView(this).apply {
                        contentDescription = "外层 Markdown 与自定义业务卡片"
                        check(adoptDocument(parent))
                    }
                    parentView = view
                    content.removeAllViews()
                    content.addView(view, LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT,
                        ceil(parent.getHeight() * screenDensity).toInt()))
                }
            } catch (error: Exception) {
                runOnUiThread {
                    if (!isDestroyed && revision == generation) Toast.makeText(this, "卡片准备失败：${error.message}", Toast.LENGTH_LONG).show()
                }
            }
        }
    }

    private fun releaseCurrent() {
        parentView?.release(); parentView = null
    }

    override fun onSaveInstanceState(outState: Bundle) { outState.putBoolean("expanded", expanded); outState.putBoolean("favorite", favorite); super.onSaveInstanceState(outState) }
    override fun onDestroy() { ++generation; worker.shutdownNow(); releaseCurrent(); super.onDestroy() }
}

private fun businessCardSource(expanded: Boolean): String {
    val extra = if (expanded) "\n\n### 出发前的准备\n\n1. 带上饮用水、雨衣和充电宝。\n2. 林间小路注意防滑，与同伴保持联系。\n3. 日落前返回集合点，带走沿途产生的垃圾。" else ""
    return "# 业务组合卡片\n\n这段文字属于同一份 Markdown，可以从这里连续选择到卡片正文。\n\n<business-card id=\"trip\">\n<image-gallery />\n<markdown id=\"description\">\n\n## 周末山野计划\n\n**集合时间：** 周六 08:30，*轻装出发*。\n\n- 顶部图片可以左右滑动。\n- 中间正文支持 **粗体**、*斜体*、列表和 `行内代码`。\n- 底部两个按钮完全由业务处理。\n\n> 山野有约，一起走进自然。" + extra + "\n\n</markdown>\n<action-buttons />\n</business-card>\n\n卡片后的正文也属于同一文档，选区和复制顺序保持连续。"
}

/** Native chrome only: the middle slot is reserved for the document's real block nodes. */
private class BusinessCardView(context: Context, expanded: Boolean, favorite: Boolean, onFavorite: (Boolean) -> Unit, onExpand: () -> Unit) : FrameLayout(context) {
    init {
        background = GradientDrawable().apply { setColor(Color.WHITE); cornerRadius = px(14.0).toFloat(); setStroke(px(1.0), Color.rgb(224, 229, 235)) }
        val images = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL }
        val gallery = HorizontalScrollView(context).apply {
            isHorizontalScrollBarEnabled = false
            contentDescription = "旅行图片列表，可以左右滑动"
            addView(images)
        }
        listOf(R.drawable.card_forest to "森林", R.drawable.card_river to "溪流", R.drawable.card_mountain to "山野").forEach { (image, name) ->
            images.addView(ImageView(context).apply {
                setImageResource(image); scaleType = ImageView.ScaleType.CENTER_CROP; contentDescription = name
            }, LinearLayout.LayoutParams(px(208.0), px(128.0)).apply { rightMargin = px(10.0) })
        }
        addView(gallery, LayoutParams(LayoutParams.MATCH_PARENT, px(128.0)).apply {
            leftMargin = px(16.0); rightMargin = px(16.0); topMargin = px(16.0)
        })
        val buttons = LinearLayout(context).apply { orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL }
        buttons.addView(Button(context).apply {
            isSelected = favorite; text = if (favorite) "已收藏" else "收藏"; textSize = 14f
            setOnClickListener { isSelected = !isSelected; text = if (isSelected) "已收藏" else "收藏"; onFavorite(isSelected) }
        }, LinearLayout.LayoutParams(0, px(44.0), 1f).apply { rightMargin = px(8.0) })
        buttons.addView(Button(context).apply {
            text = if (expanded) "收起正文" else "展开正文"; textSize = 14f
            setOnClickListener { onExpand() }
        }, LinearLayout.LayoutParams(0, px(44.0), 1f))
        addView(buttons, LayoutParams(LayoutParams.MATCH_PARENT, px(44.0), Gravity.BOTTOM).apply {
            leftMargin = px(16.0); rightMargin = px(16.0); bottomMargin = px(16.0)
        })
    }
}

private fun px(value: Double) = (value * screenDensity).roundToInt()
