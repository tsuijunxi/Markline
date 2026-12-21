//
//  PlaybackState.ets
//  Markline
//
//  Created on 12/20/2026.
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
    this.document = document; this.fullHeight = fullHeight;
    this.minimumHeight = resume >= 0 ? Math.min(oldHeight, fullHeight) : 0;
    this.frame = document.playbackFrame(0, resume, this.includeText);
    this.cursor = this.frame.progress; this.lastTime = -1;
  }

  configure(active: boolean, paused: boolean, rate: number, includeText: boolean): boolean {
    if (!Number.isFinite(rate) || rate <= 0 || rate > 10000) throw new Error('Invalid playback rate');
    const wasRunning: boolean = this.running;
    this.active = active; this.paused = paused; this.rate = rate;
    if (!this.running || !wasRunning) this.lastTime = -1;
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
    const seconds: number = Math.max(0, Math.min(0.15, (timeInNano - previous) / 1000000000));
    if (seconds === 0) return false;
    this.cursor = this.document.advancePlayback(this.cursor, seconds * this.rate, viewports);
    if (this.cursor < this.frame.nextProgress && this.cursor < this.frame.total) return false;
    this.frame = this.document.playbackFrame(this.cursor, -1, this.includeText);
    return true;
  }

  clear(): void {
    this.document = null; this.frame = null; this.cursor = 0;
    this.fullHeight = 0; this.minimumHeight = 0; this.lastTime = -1;
  }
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
