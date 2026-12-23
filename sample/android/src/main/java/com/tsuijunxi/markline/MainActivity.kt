//
//  MainActivity.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.content.Intent
import android.graphics.Color
import android.os.Bundle
import android.view.Gravity
import android.view.ViewGroup
import android.widget.TextView
import androidx.appcompat.app.AppCompatActivity
import com.tsuijunxi.markline.api.MarklineEngine
import androidx.appcompat.widget.LinearLayoutCompat

class MainActivity : AppCompatActivity() {
    private lateinit var linearLayout: LinearLayoutCompat
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)
        linearLayout = findViewById(R.id.linearLayout)
        MarklineEngine.init(application)
        initPlists()
        addStreamItem()
        linearLayout.addView(TextView(this).apply {
            text = "Markline QA 聊天"; textSize = 14f; setTextColor(sampleTheme().foreground)
            setPadding(20, 20.dp2px(), 20, 20.dp2px())
            setOnClickListener { startActivity(Intent(this@MainActivity, MarklineChatActivity::class.java)) }
        }, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
        addLargeMessageItem()
        if (BuildConfig.DEBUG) linearLayout.addView(TextView(this).apply {
            text = "大消息流式统计"; textSize = 14f; setTextColor(sampleTheme().foreground)
            setPadding(20, 20.dp2px(), 20, 20.dp2px())
            setOnClickListener { startActivity(Intent(this@MainActivity, MarklineLargeMessageProfileActivity::class.java)) }
        }, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
        linearLayout.addView(TextView(this).apply {
            text = "业务组合卡片"; textSize = 14f; setTextColor(sampleTheme().foreground)
            setPadding(20, 20.dp2px(), 20, 20.dp2px())
            setOnClickListener { startActivity(Intent(this@MainActivity, MarklineBusinessCardActivity::class.java)) }
        }, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
    }

    private fun addLargeMessageItem() {
        val view = TextView(this).apply {
            text = "大消息测试"
            textSize = 14f
            setTextColor(sampleTheme().foreground)
            setPadding(20, 20.dp2px(), 20, 20.dp2px())
            setOnClickListener {
                startActivity(Intent(this@MainActivity, MarklineListActivity::class.java).apply {
                    putExtra("PLIST", "plists/markline_production_gallery.plist")
                    putExtra("COMBINE_SAMPLES", true)
                })
            }
        }
        linearLayout.addView(view, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
    }

    private fun addStreamItem() {
        val view = TextView(this)
        view.textSize = 14F
        view.setTextColor(sampleTheme().foreground)
        view.gravity = Gravity.LEFT
        view.setPadding(20, 20.dp2px(), 20, 20.dp2px())
        view.text = "Markline 流式渲染"
        view.setOnClickListener { startActivity(Intent(this, MarklineStreamActivity::class.java)) }
        linearLayout.addView(view, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
    }

    private fun initPlists() {
        listOf("markline_extended_grammar.plist", "markline_production_gallery.plist").forEach(::addItem)
    }

    private fun sampleTitle(name: String): String {
        return when (name) {
            "markline_extended_grammar.plist" -> "Markline 扩展语法"
            "markline_production_gallery.plist" -> "Markline 生产样例集"
            else -> name
        }
    }

    private fun addItem(name: String) {
        val view = TextView(this)
        view.textSize = 14.toFloat()
        view.setTextColor(sampleTheme().foreground)
        view.gravity = Gravity.LEFT
        view.setPadding(20, 20.dp2px(), 20, 20.dp2px())
        view.text = sampleTitle(name)
        view.setOnClickListener {
            val intent = Intent(this, MarklineListActivity::class.java)
            intent.putExtra("PLIST", "plists/${name}")
            startActivity(intent)
        }

        linearLayout.addView(view, ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT)
    }
}
