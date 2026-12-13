//
//  MarklineDocumentAdapter.kt
//  Markline
//
//  Created by tsuijunxi on 2026/04/06.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline

import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.Toast
import androidx.recyclerview.widget.RecyclerView
import com.tsuijunxi.markline.api.MarklineDocument
import com.tsuijunxi.markline.api.MarklineView

class MarklineDocumentAdapter(private val documentList: MutableList<MarklineDocument>) : RecyclerView.Adapter<MarklineDocumentAdapter.ViewHolder>() {

    open class ViewHolder(var fruitView: View) : RecyclerView.ViewHolder(fruitView) {
        var view: MarklineView = fruitView.findViewById(R.id.markline_view)
    }

    override fun getItemCount(): Int {
        return this.documentList.size
    }

    fun addData(documentList: List<MarklineDocument>) {
        this.documentList.clear()
        this.documentList.addAll(documentList)

        notifyDataSetChanged()
    }

    override fun onBindViewHolder(holder: ViewHolder, position: Int) {
        val document = documentList[position]
        holder.view.adoptDocument(document.retain())
    }

    override fun onViewRecycled(holder: ViewHolder) {
        holder.view.release()
        super.onViewRecycled(holder)
    }

    override fun onDetachedFromRecyclerView(recyclerView: RecyclerView) {
        for (index in 0 until recyclerView.childCount) {
            recyclerView.getChildAt(index).findViewById<MarklineView>(R.id.markline_view)?.release()
        }
        super.onDetachedFromRecyclerView(recyclerView)
    }

    override fun onCreateViewHolder(parent: ViewGroup, viewType: Int): ViewHolder {
        val view: View = LayoutInflater.from(parent.context).inflate(R.layout.markline_item, parent, false)
        val holder = ViewHolder(view)
        holder.view.setOnClickListener { clickedView ->
            Toast.makeText(clickedView.context, "你点击了View", Toast.LENGTH_SHORT).show()
        }
        return holder
    }
}
