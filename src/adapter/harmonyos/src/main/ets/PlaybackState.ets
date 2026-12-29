//
//  PlaybackState.ets
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import { UIContext } from '@kit.ArkUI';
import native, { NativeHandle, PlaybackTick, PlaybackRegion, PlaybackChange } from 'libmarkline.so';
import { MarklineDocument, MarklinePaintSnapshot, PlaybackFrame, PlaybackViewport } from './Markline';

// One session per accepted main paint. Only its native cursor advances on
// display ticks. Detached frames are for callbacks, attachments and semantics.
export class PlaybackState {
  private document: MarklineDocument | null = null;
  private session: NativeHandle | null = null;
  get handle(): NativeHandle | undefined { return this.session ?? undefined; }
  tick: PlaybackTick | null = null;
  private detached: PlaybackFrame | null = null;

  // The UI consumes a scalar tick and sparse mask changes. Only an explicit
  // observer needs a full, mutable copy of the current native frame.
  get frame(): PlaybackFrame | null {
    if (this.session === null) return null;
    if (this.detached === null) this.detached = native.copyPlaybackFrame(this.session);
    return this.detached;
  }

  changes(regions: PlaybackRegion[] | null): PlaybackChange[] | undefined {
    return this.session === null ? undefined : native.playbackChanges(this.session, regions);
  }
  private active: boolean = false;
  private paused: boolean = false;
  private rate: number = 60;
  private includeText: boolean = false;

  get running(): boolean { return this.active && !this.paused && this.tick !== null && !this.tick.complete; }
  get height(): number {
    return this.tick?.visibleHeight ?? 0;
  }

  bind(snapshot: MarklinePaintSnapshot): void {
    if (snapshot.cache === null) throw new Error('Playback snapshot is disposed');
    const append = this.document !== null && this.session !== null && snapshot.source.sourceExtends(this.document);
    const old = this.session;
    const next = native.openPlayback(snapshot.cache, append, this.includeText, old,
      snapshot.height, this.active && !this.paused);
    this.document = snapshot.source;
    this.session = next.handle;
    this.tick = next.frame; this.detached = null;
    if (old !== null) native.dispose(old);
  }

  configure(active: boolean, paused: boolean, rate: number, includeText: boolean): boolean {
    if (!Number.isFinite(rate) || rate <= 0 || rate > 10000) throw new Error('Invalid playback rate');
    const reset = !active || paused || !this.active || this.paused || this.rate !== rate;
    const refresh = this.includeText !== includeText;
    this.active = active; this.paused = paused; this.rate = rate; this.includeText = includeText;
    if (this.session === null || (!reset && !refresh)) return false;
    const frame = native.configurePlayback(this.session, reset, refresh, includeText);
    if (frame === undefined) return false;
    this.tick = frame; this.detached = null;
    return true;
  }

  // Called on input, viewport or scheduling changes. The UI thread's native
  // frame callback owns subsequent requests, including frames with no changes.
  drive(ui: UIContext, notify: (tick?: PlaybackTick, error?: string) => void,
    viewports: PlaybackViewport[], observe: boolean, lead: number, dirty: boolean): void {
    if (this.session === null) return;
    native.drivePlayback(this.session, ui, notify, this.rate, lead < 0 ? -1 : this.rate * lead,
      viewports, this.running, observe, this.includeText, this.active && dirty);
  }

  receive(tick: PlaybackTick): void {
    this.tick = tick;
    this.detached = null;
  }

  // Manual clock for deterministic host tests. MarklineView only uses drive().
  step(timeInNano: number, viewports: PlaybackViewport[] = []): boolean {
    if (!this.running || this.session === null || !Number.isFinite(timeInNano)) return false;
    const frame = native.stepPlayback(this.session, timeInNano, this.rate, viewports, this.includeText);
    if (frame === undefined) return false;
    this.tick = frame; this.detached = null;
    return true;
  }

  needsBuild(leadSeconds: number, viewports: PlaybackViewport[] = []): boolean {
    if (!this.active || this.paused) return false;
    return this.session === null || native.playbackDemand(this.session, this.rate * leadSeconds, viewports);
  }

  clear(): void {
    if (this.session !== null) native.dispose(this.session);
    this.session = null; this.document = null; this.tick = null; this.detached = null;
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

// null = fully visible, empty = hidden. Completed attachments stay unclipped
// across packet boundaries. Main attachments never consume block chrome.
export function attachmentClips(frame: PlaybackFrame | null, x: number, y: number, width: number,
  height: number, previous: Float64Array | null): Float64Array | null {
  if (frame === null || frame.complete) return null;
  const rects = frame.clips;
  const right = x + width;
  const bottom = y + height;
  for (let i = 0; i < rects.length; i += 4) {
    if (rects[i] <= x && rects[i + 1] <= y &&
        rects[i] + rects[i + 2] >= right && rects[i + 1] + rects[i + 3] >= bottom) return null;
  }
  const local = hostedClips(rects, new Float64Array([x, y, width, height]));
  return previous !== null && sameHostedClips(local, previous) ? previous : local;
}
