//
//  MarklineListActivity.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.os.Bundle
import android.content.Intent
import android.view.View
import androidx.activity.ComponentActivity
import androidx.lifecycle.ViewModelProvider
import androidx.recyclerview.widget.LinearLayoutManager
import androidx.recyclerview.widget.RecyclerView

class MarklineListActivity : ComponentActivity() {
    private val viewModel by lazy {
        ViewModelProvider(this)[MarklineListViewModel::class.java]
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.list_activity)
        val arguments = intent.extras?.getString("PLIST") ?: ""
        findViewById<View>(R.id.open_search).setOnClickListener {
            if (arguments.isNotEmpty()) {
                startActivity(Intent(this, MarklineSearchActivity::class.java)
                    .putExtra(MarklineSearchActivity.EXTRA_PLIST, arguments))
            }
        }

        val combinesSamples = intent.getBooleanExtra("COMBINE_SAMPLES", false)
        if (combinesSamples) title = "大消息测试"
        viewModel.loadDocuments(arguments, assets, combinesSamples, sampleTheme().dark)

        val recyclerView: RecyclerView = findViewById(R.id.recycler_view)
        val layoutManager = LinearLayoutManager(this)
        recyclerView.layoutManager = layoutManager
        val adapter =  MarklineDocumentAdapter(mutableListOf())
        recyclerView.adapter = adapter

        viewModel.documentListLiveData.observe(this) {
            (adapter as? MarklineDocumentAdapter)?.addData(it)
        }
    }
    override fun onDestroy() {
        findViewById<RecyclerView>(R.id.recycler_view).adapter = null
        super.onDestroy()
    }

}
