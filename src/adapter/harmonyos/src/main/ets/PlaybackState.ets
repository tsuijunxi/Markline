//
//  PlaybackState.ets
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import { MarklineDocument, PlaybackFrame, PlaybackViewport } from './Markline';

// Borrow the document from the view's owned snapshot. No clock, renderer or
// source text is duplicated here; all reveal geometry comes from PlaybackPlan.
export class PlaybackState {
  private document: MarklineDocument | null = null;
  frame: PlaybackFrame | null = null;
  private cursor: number = 0;
  private fullHeight: number = 0;
  private minimumHeight: number = 0;
  private lastTime: number = -1;
  // Learn the display cadence only while actually advancing, never from packet gaps.
  private frameInterval: number = 0;
  private continuing: boolean = false;

  private resetClock(): void {
    this.lastTime = -1;
    this.frameInterval = 0;
    this.continuing = false;
  }
  private active: boolean = false;
  private paused: boolean = false;
  private rate: number = 60;
  private includeText: boolean = false;

  get running(): boolean { return this.active && !this.paused && this.frame !== null && !this.frame.complete; }
  get height(): number {
    return this.frame === null || this.frame.complete ? this.fullHeight : Math.max(this.frame.contentHeight, this.minimumHeight);
  }

  bind(document: MarklineDocument, fullHeight: number): void {
    const resume: number = this.document !== null && this.frame !== null && document.sourceExtends(this.document)
      ? this.frame.sourceEnd : -1;
    const oldHeight: number = this.height;
    const canContinue = resume >= 0 && this.frame?.complete === true && this.active &&
      !this.paused && this.lastTime >= 0 && this.frameInterval > 0;
    this.document = document; this.fullHeight = fullHeight;
    this.minimumHeight = resume >= 0 ? Math.min(oldHeight, fullHeight) : 0;
    this.frame = document.playbackFrame(0, resume, this.includeText);
    this.cursor = this.frame.progress;
    if (canContinue) this.continuing = true;
    else this.resetClock();
  }

  configure(active: boolean, paused: boolean, rate: number, includeText: boolean): boolean {
    if (!Number.isFinite(rate) || rate <= 0 || rate > 10000) throw new Error('Invalid playback rate');
    if (!active || paused || !this.active || this.paused || this.rate !== rate) this.resetClock();
    this.active = active; this.paused = paused; this.rate = rate;
    if (this.includeText === includeText) return false;
    this.includeText = includeText;
    if (this.document !== null) this.frame = this.document.playbackFrame(this.cursor, -1, includeText);
    return this.frame !== null;
  }

  // SDK FrameCallback timestamps are nanoseconds. Clamp stalls like the native
  // adapters; pausing/resetting never accumulates hidden/background time.
  step(timeInNano: number, viewports: PlaybackViewport[] = []): boolean {
    if (!this.running || this.document === null || this.frame === null || !Number.isFinite(timeInNano) || timeInNano < 0) return false;
    const previous: number = this.lastTime; this.lastTime = timeInNano;
    if (previous < 0) return false;
    let elapsed = timeInNano - previous;
    if (this.continuing) {
      this.continuing = false;
      // Do not replay time spent waiting for input. After a stall start with a fresh anchor.
      if (elapsed > 100000000 || elapsed <= 0) return false;
      elapsed = Math.min(elapsed, this.frameInterval);
    } else if (elapsed >= 1000000000 / 250 && elapsed <= 1000000000 / 25) {
      this.frameInterval = elapsed;
    }
    const seconds: number = Math.max(0, Math.min(0.15, elapsed / 1000000000));
    if (seconds === 0) return false;
    this.cursor = this.document.advancePlayback(this.cursor, seconds * this.rate, viewports);
    if (this.cursor < this.frame.nextProgress && this.cursor < this.frame.total) return false;
    this.frame = this.document.playbackFrame(this.cursor, -1, this.includeText);
    return true;
  }

  needsBuild(leadSeconds: number, viewports: PlaybackViewport[] = []): boolean {
    if (!this.active || this.paused) return false;
    return this.document === null || this.frame === null ||
      this.document.advancePlayback(this.cursor, this.rate * leadSeconds, viewports) >= this.frame.total;
  }

  clear(): void {
    this.document = null; this.frame = null; this.cursor = 0;
    this.fullHeight = 0; this.minimumHeight = 0; this.resetClock();
  }
}

// Same refill estimate as the native PlaybackBuildBudget; not a benchmark.
export class PlaybackBuildBudget {
  private preparation: number = -1;
  private mount: number = -1;
  private observe(peak: number, seconds: number): number {
    return Number.isFinite(seconds) && seconds >= 0 ? Math.max(seconds, Math.max(0, peak) * 0.9) : peak;
  }
  observePreparation(seconds: number): void { this.preparation = this.observe(this.preparation, seconds); }
  observeMount(seconds: number): void { this.mount = this.observe(this.mount, seconds); }
  get leadSeconds(): number { return this.preparation < 0 ? 0.5 : 0.05 + 1.5 * (this.preparation + Math.max(0, this.mount)); }
}

// PathShape commands use physical pixels; Canvas clips stay in logical vp.
// Clip to the target box first, keeping native image/path coordinates bounded.
export function playbackClipPath(rects: Float64Array, originX: number, originY: number,
  width: number, height: number, pixelsPerVp: number): string {
  if (!Number.isFinite(pixelsPerVp) || pixelsPerVp <= 0 || rects.length % 4 !== 0) throw new Error('Invalid playback clip geometry');
  let commands: string = '';
  for (let i = 0; i < rects.length; i += 4) {
    const left: number = Math.max(0, rects[i] - originX);
    const top: number = Math.max(0, rects[i + 1] - originY);
    const right: number = Math.min(width, rects[i] + rects[i + 2] - originX);
    const bottom: number = Math.min(height, rects[i + 1] + rects[i + 3] - originY);
    if (right <= left || bottom <= top) continue;
    const part: string = `M${left * pixelsPerVp} ${top * pixelsPerVp}H${right * pixelsPerVp}V${bottom * pixelsPerVp}H${left * pixelsPerVp}Z`;
    if (left === 0 && top === 0 && right === width && bottom === height) return part;
    commands += part;
  }
  return commands.length > 0 ? commands : 'M0 0L0 0Z';
}

// Hosted code/table views consume only their own reveal geometry. Preserve the
// object identity when the global cursor advances outside this block.
export interface HostedPlaybackFrame {
  clips: Float64Array;
  chromeClips: Float64Array;
}

function hostedClips(rects: Float64Array, bounds: Float64Array): Float64Array {
  const result: number[] = [];
  const left: number = bounds[0]; const top: number = bounds[1];
  const right: number = left + bounds[2]; const bottom: number = top + bounds[3];
  for (let i = 0; i < rects.length; i += 4) {
    const x: number = Math.max(left, rects[i]); const y: number = Math.max(top, rects[i + 1]);
    const r: number = Math.min(right, rects[i] + rects[i + 2]);
    const b: number = Math.min(bottom, rects[i + 1] + rects[i + 3]);
    if (r <= x || b <= y) continue;
    if (x === left && y === top && r === right && b === bottom) return new Float64Array(bounds);
    result.push(x, y, r - x, b - y);
  }
  return new Float64Array(result);
}
function sameHostedClips(a: Float64Array, b: Float64Array): boolean {
  if (a.length !== b.length) return false;
  for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return false;
  return true;
}
export function hostedPlaybackFrame(frame: PlaybackFrame | null, block: string,
  bounds: Float64Array, previous: HostedPlaybackFrame | null, allowUnclipped: boolean = false): HostedPlaybackFrame | null {
  if (frame === null || frame.complete) return null;
  // Completed rows form a single leading rectangle. For a plain block wholly
  // inside it, the regular viewport clip is sufficient, even across packet gaps.
  // Include horizontally scrollable content and never bypass separate chrome.
  const rects = frame.clips;
  if (allowUnclipped && frame.activeBlock !== block && rects.length >= 4 &&
      rects[0] <= bounds[0] && rects[1] <= bounds[1] &&
      rects[0] + rects[2] >= bounds[0] + bounds[2] &&
      rects[1] + rects[3] >= bounds[1] + bounds[3]) return null;
  const clips: Float64Array = hostedClips(frame.clips, bounds);
  const chromeClips: Float64Array = frame.activeBlock === block && frame.chromeClips.length > 0
    ? hostedClips(frame.chromeClips, bounds) : clips;
  if (previous !== null && sameHostedClips(previous.clips, clips) && sameHostedClips(previous.chromeClips, chromeClips)) return previous;
  return { clips: clips, chromeClips: chromeClips };
}
