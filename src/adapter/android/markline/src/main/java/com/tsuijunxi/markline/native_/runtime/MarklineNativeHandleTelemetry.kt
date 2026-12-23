//
//  MarklineNativeHandleTelemetry.kt
//  Markline
//
//  Created by tsuijunxi on 12/12/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

package com.tsuijunxi.markline.native_.runtime

/**
 * Snapshot of one native handle registry's counters.
 * @property live Number of currently registered live handles.
 * @property inserted Cumulative successful handle registrations.
 * @property capacityRejected Registrations rejected by the registry capacity limit.
 * @property removed Cumulative handles explicitly removed.
 * @property invalidRemove Removal attempts for unknown or already removed handles.
 * @property drained Handles removed by registry-wide draining.
 * @property drainCalls Number of registry drain operations.
 */
internal data class MarklineNativeHandleDomainTelemetry(
    val live: Long,
    val inserted: Long,
    val capacityRejected: Long,
    val removed: Long,
    val invalidRemove: Long,
    val drained: Long,
    val drainCalls: Long
)

/**
 * Native registry diagnostics; counts handles rather than bytes.
 * @property schemaVersion Version of this diagnostic record's schema.
 * @property builder Builder handle counters.
 * @property document Document handle counters.
 * @property customGenerator Custom generator handle counters.
 * @property stream Stream handle counters.
 */
internal data class MarklineNativeHandleTelemetry(
    val schemaVersion: Long,
    val builder: MarklineNativeHandleDomainTelemetry,
    val document: MarklineNativeHandleDomainTelemetry,
    val customGenerator: MarklineNativeHandleDomainTelemetry,
    val stream: MarklineNativeHandleDomainTelemetry
)
