package com.tsuijunxi.markline

import android.app.Activity
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.util.Log
import android.util.TypedValue
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import com.tsuijunxi.markline.api.*
import org.json.JSONObject
import java.util.concurrent.Executors
import kotlin.math.ceil

/** Opt-in benchmark APK only. Timings never claim GPU completion. */
class MarklineDeviceBenchmarkActivity : Activity() {
    private val ui = Handler(Looper.getMainLooper())
    private val worker = Executors.newSingleThreadExecutor()
    private lateinit var status: TextView
    private lateinit var scroll: ScrollView
    private var view: MarklineView? = null
    private var index = 0
    private var iteration = 0
    private lateinit var batches: org.json.JSONArray
    private var closed = false
    override fun onCreate(saved: Bundle?) {
        super.onCreate(saved)
        MarklineEngine.init(application)
        batches = JSONObject(assets.open("markline_text_benchmark_fixtures.json").bufferedReader().use { it.readText() }).getJSONArray("batches")
        val root = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setBackgroundColor(-1) }
        status = TextView(this); root.addView(status)
        scroll = ScrollView(this); root.addView(scroll, LinearLayout.LayoutParams((300 * resources.displayMetrics.density).toInt(), (500 * resources.displayMetrics.density).toInt()))
        setContentView(root)
        next()
    }
    private fun next() {
        if (closed) return
        view?.release(); view = null; scroll.removeAllViews()
        if (index >= batches.length()) { status.text = "DONE"; Log.i("MLPERF", "{\"status\":\"DONE\"}"); return }
        val batch = batches.getJSONObject(index); val id = batch.getString("id")
        val paragraphs = batch.getJSONArray("paragraphs")
        val source = (0 until paragraphs.length()).joinToString("\n\n") { paragraphs.getString(it) }
        status.text = "BASE $id $iteration"
        ui.postDelayed({
            if (closed) return@postDelayed
            worker.execute {
                val begin = SystemClock.elapsedRealtimeNanos()
                val document = MarklineEngine.buildDocument(MarklineParam(source, MLSize(300f, TypedValue.COMPLEX_UNIT_DIP), MLSize(16f, TypedValue.COMPLEX_UNIT_DIP), foregroundColor = 0xff1f2937.toInt(), backgroundColor = -1))
                val buildMs = (SystemClock.elapsedRealtimeNanos() - begin) / 1e6
                runOnUiThread {
                    if (document == null) { status.text = "FAIL $id"; return@runOnUiThread }
                    if (closed) { document.close(); return@runOnUiThread }
                    val mount = SystemClock.elapsedRealtimeNanos()
                    val content = MarklineView(this)
                    content.adoptDocument(document); view = content
                    val height = document.getHeight()
                    scroll.addView(content, android.view.ViewGroup.LayoutParams(-1, ceil(height * resources.displayMetrics.density).toInt()))
                    var recorded = false
                    content.viewTreeObserver.addOnDrawListener {
                        if (!recorded) {
                            recorded = true
                            content.postOnAnimation {
                                val row = JSONObject().put("id", id).put("iteration", iteration).put("buildMs", buildMs).put("mountToFollowingFrameMs", (SystemClock.elapsedRealtimeNanos()-mount)/1e6).put("height", height).put("sourceUTF16", source.length)
                                Log.i("MLPERF", row.toString()); status.text = "READY $id $iteration"
                                ui.postDelayed({ iteration++; if (iteration == 6) { iteration = 0; index++ }; next() }, 3000)
                            }
                        }
                    }
                }
            }
        }, 2000)
    }
    override fun onDestroy() { closed = true; ui.removeCallbacksAndMessages(null); view?.release(); worker.shutdown(); super.onDestroy() }
}
