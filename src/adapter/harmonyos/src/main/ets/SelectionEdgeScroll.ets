//
//  SelectionEdgeScroll.ets
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

/** Optional access to the existing vertical scroll host. No controller is replaced. */
export interface MarklineSelectionScrollHost {
  /** Visible viewport [x,y,width,height] in MarklineView logical coordinates. */
  viewport: () => Float64Array;
  /** Request a vertical vp delta; return false when bounds/physics reject it. */
  scrollBy: (deltaY: number) => boolean;
}

function validViewport(rect: Float64Array): boolean {
  return rect.length === 4 && Number.isFinite(rect[0]) && Number.isFinite(rect[1]) &&
    Number.isFinite(rect[2]) && Number.isFinite(rect[3]) && rect[2] > 0 && rect[3] > 0;
}

// Pure timing/coordinate logic. The existing display callback drives it only
// during an edge drag; the platform host remains authoritative about scrolling.
export class SelectionEdgeScroll {
  private host: MarklineSelectionScrollHost | null = null;
  private pointerX: number = 0;
  private pointerY: number = 0;
  private documentHeight: number = 0;
  private lastTime: number = -1;
  private lastX: number = 0;
  private lastY: number = 0;
  running: boolean = false;

  update(host: MarklineSelectionScrollHost | null, x: number, y: number, documentHeight: number): void {
    if (host === null || !Number.isFinite(x) || !Number.isFinite(y) || !Number.isFinite(documentHeight) || documentHeight <= 0) {
      this.stop(); return;
    }
    const rect = host.viewport();
    if (!validViewport(rect)) { this.stop(); return; }
    const wasRunning: boolean = this.running && this.host === host;
    this.host = host; this.pointerX = x - rect[0]; this.pointerY = y - rect[1];
    this.documentHeight = documentHeight; this.lastX = x; this.lastY = y;
    this.running = this.velocity(rect) !== 0;
    if (!wasRunning || !this.running) this.lastTime = -1;
  }

  private velocity(rect: Float64Array): number {
    const band: number = Math.min(24, rect[3] / 4);
    if (this.pointerY < band && rect[1] > 0) return -360 * Math.min(1, (band - this.pointerY) / band);
    if (this.pointerY > rect[3] - band && rect[1] + rect[3] < this.documentHeight) {
      return 360 * Math.min(1, (this.pointerY - rect[3] + band) / band);
    }
    return 0;
  }

  step(timeInNano: number): Float64Array | null {
    const host = this.host;
    if (!this.running || host === null || !Number.isFinite(timeInNano) || timeInNano < 0) return null;
    let rect = host.viewport();
    if (!validViewport(rect)) { this.stop(); return null; }
    const velocity: number = this.velocity(rect);
    if (velocity === 0) this.running = false;
    const previous: number = this.lastTime;
    if (previous < 0 || timeInNano > previous) this.lastTime = timeInNano;
    const seconds: number = previous < 0 ? 0 : Math.max(0, Math.min(0.05, (timeInNano - previous) / 1000000000));
    if (velocity !== 0 && seconds > 0) {
      if (!host.scrollBy(velocity * seconds)) this.running = false;
      // Use actual committed geometry, never predicted scroll distance. A host
      // which commits next frame will be observed on that next frame instead.
      rect = host.viewport();
      if (!validViewport(rect)) { this.stop(); return null; }
    }
    const x: number = rect[0] + this.pointerX;
    const y: number = rect[1] + this.pointerY;
    if (x === this.lastX && y === this.lastY) return null;
    this.lastX = x; this.lastY = y;
    return new Float64Array([x, y]);
  }

  stop(): void { this.running = false; this.host = null; this.lastTime = -1; }
}
