//
//  AndroidTextRenderTransactionBackend.kt
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.graphic

import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Matrix
import androidx.annotation.Keep

@Keep
interface AndroidTextRenderTransactionBackend {
    fun acquire(pool: AndroidTextRenderBitmapPool, width: Int, height: Int): AndroidTextRenderBitmapPool.AcquireResult
    fun commit(host: Canvas, bitmap: Bitmap, originX: Int = 0, originY: Int = 0)
}

internal object AndroidDefaultTextRenderTransactionBackend : AndroidTextRenderTransactionBackend {
    override fun acquire(pool: AndroidTextRenderBitmapPool, width: Int, height: Int): AndroidTextRenderBitmapPool.AcquireResult = pool.acquire(width, height)

    override fun commit(host: Canvas, bitmap: Bitmap, originX: Int, originY: Int) {
        val checkpoint = host.save()
        try {
            host.setMatrix(Matrix())
            host.drawBitmap(bitmap, originX.toFloat(), originY.toFloat(), null)
        } finally {
            host.restoreToCount(checkpoint)
        }
    }
}
