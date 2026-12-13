//
//  MarklineListViewModel.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.content.res.AssetManager
import android.graphics.Color
import android.util.TypedValue
import androidx.lifecycle.MutableLiveData
import androidx.lifecycle.ViewModel
import androidx.lifecycle.viewModelScope
import com.dd.plist.NSArray
import com.dd.plist.PropertyListParser
import com.tsuijunxi.markline.api.*
import com.tsuijunxi.markline.native_.utils.screenDensity
import com.tsuijunxi.markline.native_.utils.screenWidth
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ensureActive
import kotlinx.coroutines.launch

class MarklineListViewModel : ViewModel() {
    private val ownedDocuments = mutableListOf<MarklineDocument>()
    private var cleared = false
    @Volatile private var loadGeneration = 0
    private var loadJob: kotlinx.coroutines.Job? = null
    private val plistMap = mutableMapOf<String, List<MarklineModel>>()
    val documentListLiveData = MutableLiveData<List<MarklineDocument>>()

    fun loadDocuments(name: String, assets: AssetManager, combinesSamples: Boolean = false, darkMode: Boolean = false) {
        loadJob?.cancel()
        val generation = ++loadGeneration
        val theme = SampleTheme(darkMode)
        documentListLiveData.value = emptyList()
        synchronized(ownedDocuments) { ownedDocuments.forEach { it.close() }; ownedDocuments.clear() }
        loadJob = viewModelScope.launch(Dispatchers.Default) {
            val samples = plistMap[name] ?: readModels(name, assets).also {
                plistMap[name] = it
            }
            val models = if (combinesSamples && samples.isNotEmpty()) {
                listOf(MarklineModel(samples.joinToString("\n\n") { it.text }))
            } else samples
            val documents = mutableListOf<MarklineDocument>()
            models.forEach { model ->
                ensureActive()
                buildDocument(model, theme)?.let {
                    synchronized(ownedDocuments) {
                        if (cleared || generation != loadGeneration) it.close() else {
                            ownedDocuments.add(it)
                            documents.add(it)
                            documentListLiveData.postValue(documents.toList())
                        }
                    }
                }
            }
        }
    }

    override fun onCleared() {
        synchronized(ownedDocuments) {
            cleared = true
            ownedDocuments.forEach { it.close() }
            ownedDocuments.clear()
        }
        super.onCleared()
    }

    private fun readModels(name: String, assets: AssetManager): List<MarklineModel> {
        return assets.open(name).use { stream ->
            val array = PropertyListParser.parse(stream) as NSArray
            array.array.map { item ->
                MarklineModel(item.toJavaObject(String::class.java))
            }
        }
    }

    private fun buildDocument(model: MarklineModel, theme: SampleTheme): MarklineDocument? {
        val param = MarklineParam(
            content = model.text,
            maxWidth = MLSize((screenWidth / screenDensity) - 20, TypedValue.COMPLEX_UNIT_DIP),
            fontName = "sans",
            fontSize = MLSize(16F, TypedValue.COMPLEX_UNIT_SP),
            foregroundColor = theme.foreground,
            backgroundColor = theme.surface,
            layoutStyle = theme.style(),
            alignment = TexAlignment.NATURAL,
            enableSemanticContentRightToLeft = false,
            customViews = mapOf("markline-input" to inputCustomView()),
        )
        return MarklineEngine.buildDocument(param)
    }
}
