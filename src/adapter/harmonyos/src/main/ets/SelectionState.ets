//
//  SelectionState.ets
//  Markline
//
//  Created on 12/21/2026.
//

import { MarklineDocument, MarklineBlockPaint, DocumentSelection, SelectionPosition, SelectionMode } from './Markline';

class SelectionRequest {
  anchorX: number; anchorY: number; focusX: number; focusY: number;
  mode: SelectionMode; clamp: boolean;
  constructor(ax: number, ay: number, fx: number, fy: number, mode: SelectionMode, clamp: boolean) {
    this.anchorX = ax; this.anchorY = ay; this.focusX = fx; this.focusY = fy; this.mode = mode; this.clamp = clamp;
  }
}

// Borrow the view snapshot. Native API work retains its own reference. A drag
// has one query in flight plus only its newest pending point; stale results
// never repaint a replacement publication or a cleared selection.
export class SelectionState {
  private document: MarklineDocument | null = null;
  private pending: SelectionRequest | null = null;
  private busy: boolean = false;
  private generation: number = 0;
  value: DocumentSelection | null = null;
  private changed: (selection: DocumentSelection | null) => void;
  private failed: (error: Error) => void;
  constructor(changed: (selection: DocumentSelection | null) => void, failed: (error: Error) => void) {
    this.changed = changed; this.failed = failed;
  }

  bind(document: MarklineDocument | null): void {
    if (this.document === document) return;
    this.clear(); this.document = document;
  }

  clear(): void {
    this.generation++; this.pending = null;
    const changed: boolean = this.value !== null; this.value = null;
    if (changed) this.changed(null);
  }

  resolve(ax: number, ay: number, fx: number, fy: number, mode: SelectionMode = SelectionMode.Word, clamp: boolean = false): void {
    if (this.document === null) return;
    this.pending = new SelectionRequest(ax, ay, fx, fy, mode, clamp);
    if (!this.busy) this.drain();
  }

  private async drain(): Promise<void> {
    if (this.busy) return;
    this.busy = true;
    try {
      while (this.pending !== null && this.document !== null) {
        const request: SelectionRequest = this.pending; this.pending = null;
        const generation: number = this.generation;
        const document: MarklineDocument = this.document;
        try {
          const result: DocumentSelection = await document.resolveSelection(request.anchorX, request.anchorY,
            request.focusX, request.focusY, request.mode, request.clamp);
          if (generation !== this.generation || document !== this.document || this.pending !== null) continue;
          this.value = result.valid ? result : null; this.changed(this.value);
        } catch (error) { if (generation === this.generation) this.failed(error as Error); }
      }
    } finally { this.busy = false; }
  }
}

export function selectionContentPoint(x: number, y: number, blocks: MarklineBlockPaint[], offsets: Map<string, number>, clampHostedBody: boolean = false): Float64Array | null {
  if (!Number.isFinite(x) || !Number.isFinite(y)) return null;
  for (let i = 0; i < blocks.length; i++) {
    const b = blocks[i].info; const r: Float64Array = b.frame;
    if (y < r[1] || y >= r[1] + r[3]) continue;
    if (!clampHostedBody && (x < r[0] || x > r[0] + r[2])) continue;
    const left: number = r[0] + b.pinnedWidth;
    const right: number = r[0] + r[2];
    if (y < r[1] + b.headerHeight || left >= right || (!clampHostedBody && x < left)) return null;
    const bodyX: number = clampHostedBody ? Math.max(left, Math.min(right, x)) : x;
    return new Float64Array([bodyX + (offsets.get(b.id) ?? 0), y]);
  }
  return new Float64Array([x, y]);
}

export function selectionCaretFrame(position: SelectionPosition, blocks: MarklineBlockPaint[], offsets: Map<string, number>): Float64Array | null {
  const r: Float64Array = position.frame;
  const x: number = r[0] - (offsets.get(position.block) ?? 0);
  for (let i = 0; i < blocks.length; i++) {
    const b = blocks[i].info;
    if (b.id !== position.block) continue;
    if (x + r[2] / 2 < b.frame[0] + b.pinnedWidth || x + r[2] / 2 > b.frame[0] + b.frame[2] ||
      r[1] + r[3] <= b.frame[1] + b.headerHeight || r[1] >= b.frame[1] + b.frame[3]) return null;
  }
  return new Float64Array([x, r[1], r[2], r[3]]);
}
