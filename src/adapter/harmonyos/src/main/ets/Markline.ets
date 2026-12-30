//
//  Markline.ets
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import native, { NativePaintBatch, NativeHandle, FontAsset, SystemFontAsset, LayoutStyle, LayoutInsets, DocumentInfo, BlockInfo, ReadingNode, DocumentImage, LinkInfo, DocumentHeading, DocumentSummary, ActivationInfo, ActionDecision, TextFragment, SearchMatch, StreamUpdate, PlaybackFrame, PlaybackViewport, DocumentSelection, SelectionPosition } from 'libmarkline.so';

import { MarklineNativePaint } from './NativeDrawing';
import { BuildOptions, CustomElementHost, CustomElementRegistration, customElementDefinitions, customElementOptions } from './CustomElement';
export { BuildOptions } from './CustomElement';

export { FontAsset, SystemFontAsset, LayoutStyle, LayoutInsets, DocumentInfo, BlockInfo, ReadingNode, DocumentImage, LinkInfo, DocumentHeading, DocumentSummary, ActivationInfo, ActionDecision, TextFragment, SearchMatch, PlaybackFrame, PlaybackViewport, DocumentSelection, SelectionPosition };

/** Natural follows base direction; justified expansion retains native limitations. */
export enum MarklineAlignment { Natural = 0, Left = 1, Right = 2, Center = 3, Justified = 4 }

export enum ActivationKind { None = 0, Link = 1, Image = 2, Task = 3 }
export enum EventOrigin { Touch = 0, Accessibility = 1, Programmatic = 2 }
export enum EventDisposition { Continue = 0, PreventDefault = 1, Handled = 2 }
export enum ActionStatus { Ready = 0, Prevented = 1, Handled = 2, Unsupported = 3, Stale = 4, Invalid = 5 }

export class MarklineActivation {
  private handle: NativeHandle | null;
  readonly info: ActivationInfo;
  constructor(handle: NativeHandle) {
    this.handle = handle;
    try { this.info = native.activationInfo(handle); }
    catch (error) { native.dispose(handle); this.handle = null; throw error as Error; }
  }
  complete(document: NativeHandle, disposition: EventDisposition): ActionDecision {
    if (this.handle === null) throw new Error('Activation is disposed');
    return native.completeActivation(document, this.handle, disposition);
  }
  dispose(): void { if (this.handle !== null) { native.dispose(this.handle); this.handle = null; } }
}

export enum SelectionMode { Grapheme = 0, Word = 1, All = 2 }

/** Host menu action. Built-in markline. identifiers are reserved. */
export class MarklineSelectionAction {
  readonly identifier: string;
  readonly title: string;
  constructor(identifier: string, title: string) {
    if (identifier.length === 0 || title.length === 0 || identifier.startsWith('markline.')) {
      throw new Error('Selection actions need a title and a nonreserved identifier');
    }
    this.identifier = identifier; this.title = title;
  }
}

export function uniqueSelectionActions(actions: MarklineSelectionAction[]): MarklineSelectionAction[] {
  const identifiers = new Set<string>();
  return actions.filter((action: MarklineSelectionAction): boolean => {
    if (identifiers.has(action.identifier)) return false;
    identifiers.add(action.identifier); return true;
  });
}

export class MarklineEngine {
  private handle: NativeHandle | null;
  private constructor(handle: NativeHandle) { this.handle = handle; }

  static async createSystemEngine(fonts: SystemFontAsset[]): Promise<MarklineEngine> {
    return new MarklineEngine(await native.createSystemEngine(fonts));
  }

  static async create(fonts: FontAsset[]): Promise<MarklineEngine> {
    return new MarklineEngine(await native.createEngine(fonts));
  }

  async build(source: string, options: BuildOptions): Promise<MarklineDocument> {
    return new MarklineDocument(await native.build(this.requireOpen(), source, customElementOptions(options)));
  }

  // Enable only for streams consumed by a player. Buffered scheduling alone
  // does not imply that a view needs a playback index.
  async createStream(options: BuildOptions, policy: MarklineStreamSchedulingPolicy = MarklineStreamSchedulingPolicy.PlaybackBuffered,
    intervalMilliseconds: number = 80, preparesPlayback: boolean = false): Promise<MarklineStream> {
    const handle = await native.createStream(this.requireOpen(), customElementOptions(options), preparesPlayback);
    return new MarklineStream(handle, policy, intervalMilliseconds, preparesPlayback);
  }

  private requireOpen(): NativeHandle {
    if (this.handle === null) throw new Error('MarklineEngine is disposed');
    return this.handle;
  }

  dispose(): void {
    if (this.handle !== null) { native.dispose(this.handle); this.handle = null; }
  }
}

export class MarklineBlockPaint {
  // Each live snapshot owns one reference. Sibling preparations can share the
  // same recording without keeping any of their parent snapshots alive.
  private owners: number = 1;
  // Partition immutable overlay metadata once per publication, not per reveal.
  readingNodes: ReadingNode[] = [];
  images: DocumentImage[] = [];
  customElements: CustomElementHost[] = [];
  info: BlockInfo;
  body: MarklineNativePaint | null;
  pinned: MarklineNativePaint | null;
  bodyBackground: MarklineNativePaint | null;
  pinnedBackground: MarklineNativePaint | null;
  constructor(info: BlockInfo, body: MarklineNativePaint | null, pinned: MarklineNativePaint | null, bodyBackground: MarklineNativePaint | null, pinnedBackground: MarklineNativePaint | null) {
    this.info = info; this.body = body; this.pinned = pinned;
    this.bodyBackground = bodyBackground; this.pinnedBackground = pinnedBackground;
  }
  // Native has already matched all geometry and every recorded layer. Check
  // overlays and the code header here, including the text used by Copy.
  shareIfUnchanged(next: MarklineBlockPaint): boolean {
    const a = this.info;
    const b = next.info;
    if (!this.owners || (this.body === null) !== (next.body === null) ||
        a.id !== b.id || a.language !== b.language || a.code !== b.code ||
        a.showLanguage !== b.showLanguage || a.showCopy !== b.showCopy ||
        this.images.length || next.images.length || this.customElements.length || next.customElements.length ||
        this.readingNodes.length !== next.readingNodes.length) return false;
    for (let i = 0; i < this.readingNodes.length; i++) {
      if (this.readingNodes[i] !== next.readingNodes[i]) return false;
    }
    this.owners++;
    return true;
  }
  dispose(): void {
    if (this.owners === 0 || --this.owners > 0) return;
    this.body?.dispose(); this.pinned?.dispose();
    this.bodyBackground?.dispose(); this.pinnedBackground?.dispose();
  }
}

function adoptBlock(info: BlockInfo, batch: NativePaintBatch, index: number): MarklineBlockPaint {
  const start = 1 + 4 * index;
  return new MarklineBlockPaint(info, MarklineNativePaint.adopt(batch.layers[start]),
    MarklineNativePaint.adopt(batch.layers[start + 1]), MarklineNativePaint.adopt(batch.layers[start + 2]),
    MarklineNativePaint.adopt(batch.layers[start + 3]));
}

function discardBatch(batch: NativePaintBatch): void {
  for (const layer of batch.layers) {
    if (layer !== null) native.dispose(layer);
  }
  native.dispose(batch.cache);
}

export class MarklinePaintSnapshot {
  // Only the currently displayed snapshot is passed to the next preparation.
  cache: NativeHandle | null = null;
  reusedLayers: number = 0;
  reusedCommands: number = 0;
  foreground: number = 0xff1f2937;
  private loading: Set<number> = new Set<number>();
  mainReadingNodes: ReadingNode[] = [];
  mainImages: DocumentImage[] = [];
  mainCustomElements: CustomElementHost[] = [];
  width: number;
  height: number;
  main: MarklineNativePaint;
  blocks: MarklineBlockPaint[];
  // Treat the nodes and their frames as immutable snapshot data.
  readingNodes: ReadingNode[];
  images: DocumentImage[];
  readonly source: MarklineDocument;
  readonly playbackPrepared: boolean;
  constructor(info: DocumentInfo, main: MarklineNativePaint, blocks: MarklineBlockPaint[], readingNodes: ReadingNode[], images: DocumentImage[], source: MarklineDocument, playbackPrepared: boolean, customElements: CustomElementHost[] = []) {
    this.width = info.width; this.height = info.height;
    this.main = main; this.blocks = blocks; this.readingNodes = readingNodes;
    this.images = images; this.source = source; this.playbackPrepared = playbackPrepared;
    const byBlock = new Map<string, MarklineBlockPaint>();
    for (const block of blocks) byBlock.set(block.info.id, block);
    for (const node of readingNodes) {
      if (node.label.length === 0 || node.role === 6 || node.role === 14) continue;
      if (node.block.length === 0) this.mainReadingNodes.push(node);
      else byBlock.get(node.block)?.readingNodes.push(node);
    }
    for (const image of images) {
      if (image.block.length === 0) this.mainImages.push(image);
      else byBlock.get(image.block)?.images.push(image);
    }
    for(const element of customElements) {
      if(element.blockIdentifier.length===0)this.mainCustomElements.push(element);
      else byBlock.get(element.blockIdentifier)?.customElements.push(element);
    }

  }
  // Preserve the measured slot, accessibility, activation and scroll state while
  // its recording is deferred. Never attach a late result to another snapshot.
  async materialize(index: number): Promise<MarklineBlockPaint | null> {
    const block = this.blocks[index];
    if (!block || block.body !== null || this.cache === null || this.loading.has(index)) return null;
    this.loading.add(index);
    try {
      const next = await this.source.prepareBlock(block.info, index, this.foreground, this.playbackPrepared);
      if (this.cache === null) {
        next.dispose();
        return null;
      }
      next.readingNodes = block.readingNodes;
      next.images = block.images;
      next.customElements = block.customElements;
      this.blocks[index] = next;
      block.dispose();
      return next;
    } finally {
      this.loading.delete(index);
    }
  }
  dispose(): void {
    if (this.cache === null) return;
    native.dispose(this.cache); this.cache = null;
    this.main.dispose();
    for (const block of this.blocks) block.dispose();
    this.source.dispose();
  }
}

// Module-internal scheduling metadata; not exported by the package root.
const streamPreparationStarted = new WeakMap<MarklineDocument, number>();
export function streamPreparationSeconds(document: MarklineDocument): number {
  const started = streamPreparationStarted.get(document);
  return started === undefined ? -1 : (Date.now() - started) / 1000;
}

export class MarklineDocument {
  private handle: NativeHandle | null;
  constructor(handle: NativeHandle) { this.handle = handle; }

  get info(): DocumentInfo { return native.documentInfo(this.requireOpen(), false); }
  get source(): string { return native.documentInfo(this.requireOpen(), true).text; }

  /** Prepare the native glyph/row index on a worker before UI frame queries. */
  preparePlayback(): Promise<void> { return native.preparePlayback(this.requireOpen()); }

  /** Positive infinity reveals all; source resume offsets are UTF-8 bytes. */
  playbackFrame(progress: number, resumeSource: number = -1, includeText: boolean = false): PlaybackFrame {
    return native.playbackFrame(this.requireOpen(), progress, resumeSource, includeText);
  }

  /** Budget is rate * elapsedSeconds, independent of display refresh rate. */
  advancePlayback(progress: number, budget: number, viewports: PlaybackViewport[] = []): number {
    return native.advancePlayback(this.requireOpen(), progress, budget, viewports);
  }

  sourceExtends(previous: MarklineDocument): boolean {
    return native.sourceExtends(this.requireOpen(), previous.requireOpen());
  }

  /** Resolves published content geometry on a worker, without shared gesture state. */
  resolveSelection(anchorX: number, anchorY: number, focusX: number, focusY: number,
    mode: SelectionMode = SelectionMode.Word, clamp: boolean = false): Promise<DocumentSelection> {
    return native.select(this.requireOpen(), anchorX, anchorY, focusX, focusY, mode, clamp);
  }

  selectAll(): Promise<DocumentSelection> { return this.resolveSelection(0, 0, 0, 0, SelectionMode.All); }

  // Zero is unlimited; native validates integral, nonnegative line limits.
  summarize(lineLimit: number = 0): Promise<DocumentSummary> { return native.summarize(this.requireOpen(), lineLimit); }

  headings(): Promise<DocumentHeading[]> { return native.headings(this.requireOpen()); }

  findText(query: string, caseSensitive: boolean = true, limit: number = 1000): Promise<SearchMatch[]> {
    return native.findText(this.requireOpen(), query, caseSensitive, limit);
  }

  activationAt(x: number, y: number, origin: EventOrigin = EventOrigin.Touch): MarklineActivation | null {
    const handle = native.activate(this.requireOpen(), x, y, -1, origin);
    return handle === null ? null : new MarklineActivation(handle);
  }
  activationForReadingNode(identifier: number): MarklineActivation | null {
    if (identifier < 0) throw new Error('Reading node identifier must be nonnegative');
    const handle = native.activateReadingNode(this.requireOpen(), identifier);
    return handle === null ? null : new MarklineActivation(handle);
  }
  activationForTarget(target: number, origin: EventOrigin = EventOrigin.Programmatic): MarklineActivation | null {
    if (target < 0) throw new Error('Target must be nonnegative');
    const handle = native.activate(this.requireOpen(), 0, 0, target, origin);
    return handle === null ? null : new MarklineActivation(handle);
  }
  completeActivation(event: MarklineActivation, disposition: EventDisposition = EventDisposition.Continue): ActionDecision {
    return event.complete(this.requireOpen(), disposition);
  }


  customElements():CustomElementHost[] {return native.customElementHosts(this.requireOpen());}

  linkAt(x: number, y: number): LinkInfo | null { return native.hitLink(this.requireOpen(), x, y); }

  retain(): MarklineDocument {
    const retained = new MarklineDocument(native.retain(this.requireOpen()));
    const started = streamPreparationStarted.get(this);
    if (started !== undefined) streamPreparationStarted.set(retained, started);
    return retained;
  }

  publishImageSize(index: number, width: number, height: number): boolean {
    return native.publishImageSize(this.requireOpen(), index, width, height);
  }

  async rebuildResources(): Promise<MarklineDocument> {
    return new MarklineDocument(await native.rebuildResources(this.requireOpen()));
  }

  // Returns a separately owned publication at width 1..32768, retaining captured inputs.
  async relayoutToWidth(width: number): Promise<MarklineDocument> {
    return new MarklineDocument(await native.relayout(this.requireOpen(), width));
  }

  async prepareBlock(info: BlockInfo, index: number, foreground: number, playback: boolean): Promise<MarklineBlockPaint> {
    const batch = await native.preparePaintBatch(this.requireOpen(), foreground, playback, null, [], index);
    try {
      const block = adoptBlock(info, batch, 0);
      native.dispose(batch.cache);
      return block;
    } catch (error) {
      discardBatch(batch);
      throw error as Error;
    }
  }

  async preparePaint(foreground: number = 0xff1f2937, playback: boolean = false,
    previous: MarklinePaintSnapshot | null = null, hidden: string[] = []): Promise<MarklinePaintSnapshot> {
    const retained = this.retain();
    const handle = retained.requireOpen();
    let batch: NativePaintBatch | null = null;
    try {
      const prior = previous?.cache ?? null;
      const priorNodes = prior === null ? null : (previous?.readingNodes ?? null);
      batch = await native.preparePaintBatch(handle, foreground, playback, prior, hidden, -1);
      return MarklineDocument.project(retained, handle, batch, previous, prior, priorNodes, playback, foreground);
    } catch (error) {
      if (batch !== null) discardBatch(batch);
      retained.dispose();
      throw error as Error;
    }
  }

  /** @internal View-owned batches stay opaque until the playback gate opens. */
  prepareViewBatch(session: NativeHandle, playback: boolean, hidden: string[]): Promise<NativeHandle> {
    return native.prepareViewBatch(this.requireOpen(), 0xff1f2937, playback, session, hidden, -1);
  }

  /** @internal The projection borrows the recording through reference-counted handles. */
  static projectView(session: NativeHandle, previous: MarklinePaintSnapshot | null,
    playback: boolean): MarklinePaintSnapshot {
    const batch = native.projectPaint(session);
    const source = new MarklineDocument(batch.document);
    try {
      return MarklineDocument.project(source, batch.document, batch, previous, previous?.cache ?? null,
        previous?.readingNodes ?? null, playback, 0xff1f2937, true);
    } catch (error) {
      discardBatch(batch); source.dispose(); throw error as Error;
    }
  }

  private static project(retained: MarklineDocument, handle: NativeHandle, batch: NativePaintBatch,
    previous: MarklinePaintSnapshot | null, prior: NativeHandle | null, priorNodes: ReadingNode[] | null,
    playback: boolean, foreground: number, viewOnly: boolean = false): MarklinePaintSnapshot {
    const info = native.documentInfo(handle, false);
    const blocks = native.blocks(handle);
    const main = MarklineNativePaint.adopt(batch.layers[0]);
    if (main === null || batch.layers.length !== 1 + 4 * blocks.length) throw new Error('Incomplete native paint batch');
    const paints: MarklineBlockPaint[] = [];
    for (let i = 0; i < blocks.length; i++) paints.push(adoptBlock(blocks[i], batch, i));
    const nodes = native.paintAccessibility(batch.cache, priorNodes);
    const snapshot = new MarklinePaintSnapshot(info, main, paints, nodes, native.images(handle),
      retained, playback, viewOnly && previous !== null && prior !== null && previous.mainCustomElements.length > 0
        ? native.customElementHosts(handle, previous.source.requireOpen(), previous.mainCustomElements)
        : native.customElementHosts(handle));
    snapshot.cache = batch.cache;
    snapshot.reusedLayers = batch.reused;
    snapshot.reusedCommands = batch.reusedCommands;
    snapshot.foreground = foreground;
    // The baseline may have been disposed while the worker was running.
    // Its batch still owns the native layers, but its ArkTS handles are closed.
    if (previous !== null && prior !== null && previous.cache === prior) {
      for (let i = 0; i < batch.reusedBlocks.length; i++) {
        if (!batch.reusedBlocks[i]) continue;
        const block = previous.blocks[i];
        if (block.shareIfUnchanged(paints[i])) {
          paints[i].dispose();
          paints[i] = block;
        }
      }
    }
    return snapshot;
  }

  private requireOpen(): NativeHandle {
    if (this.handle === null) throw new Error('MarklineDocument is disposed');
    return this.handle;
  }

  dispose(): void {
    if (this.handle !== null) { native.dispose(this.handle); this.handle = null; }
  }
}

export enum MarklineStreamSchedulingPolicy { Adaptive = 0, Coalesced = 1, PlaybackBuffered = 2 }
export enum MarklineStreamRenderStatus { Published = 0, Stale = 1, BuildFailed = 2, Closed = 3, InvalidRequest = 4 }

export class MarklineUpdate {
  readonly revision: number;
  readonly finalUpdate: boolean;
  readonly document: MarklineDocument | null;
  readonly status: MarklineStreamRenderStatus;
  constructor(revision: number, finalUpdate: boolean, document: MarklineDocument | null,
    status: MarklineStreamRenderStatus = MarklineStreamRenderStatus.Published) {
    this.revision = revision; this.finalUpdate = finalUpdate; this.document = document; this.status = status;
  }
  get published(): boolean { return this.status === MarklineStreamRenderStatus.Published && this.document !== null; }
}

class StreamInput {
  readonly kind: number;
  revision: number = 0;
  readonly result: Promise<MarklineUpdate>;
  settled: boolean = false;
  private resolve: (value: MarklineUpdate) => void = (_value: MarklineUpdate): void => {};
  private reject: (error: Error) => void = (_error: Error): void => {};
  constructor(kind: number) {
    this.kind = kind;
    this.result = new Promise<MarklineUpdate>((resolve: (value: MarklineUpdate) => void, reject: (error: Error) => void): void => {
      this.resolve = resolve; this.reject = reject;
    });
  }
  complete(value: MarklineUpdate): void { if (!this.settled) { this.settled = true; this.resolve(value); } }
  fail(error: Error): void { if (!this.settled) { this.settled = true; this.reject(error); } }
  stale(): void { this.complete(new MarklineUpdate(this.revision, this.kind === 2, null, MarklineStreamRenderStatus.Stale)); }
}

// Native owns source, revision validity and policy. This host owns ordered input
// and one async layout job; a demand-blocked stream leaves the worker idle.
export class MarklineStream {
  private handle: NativeHandle | null;
  readonly schedulingPolicy: MarklineStreamSchedulingPolicy;
  readonly preparesPlayback: boolean;
  private ingestion: Promise<void> = Promise.resolve();
  private rendering: Promise<void> | null = null;
  private pending: StreamInput | null = null;
  private active: StreamInput | null = null;
  private finishing: boolean = false;
  private barrier: boolean = false;
  private wake: number = -1;
  constructor(handle: NativeHandle, policy: MarklineStreamSchedulingPolicy = MarklineStreamSchedulingPolicy.PlaybackBuffered,
    intervalMilliseconds: number = 80, preparesPlayback: boolean = false) {
    this.handle = handle; this.schedulingPolicy = policy;
    this.preparesPlayback = preparesPlayback;
    try { native.configureScheduling(handle, policy, intervalMilliseconds); }
    catch (error) { native.dispose(handle); this.handle = null; throw error as Error; }
  }

  append(chunk: string): Promise<MarklineUpdate> { return this.enqueue(0, chunk); }
  replace(source: string): Promise<MarklineUpdate> { return this.enqueue(1, source); }
  finish(): Promise<MarklineUpdate> { return this.enqueue(2, ''); }

  updateCustomElements(definitions:CustomElementRegistration[]):Promise<MarklineUpdate> {
    return this.enqueue(3,'',definitions.slice());
  }

  setBuildDemand(needed: boolean): void {
    if (this.handle === null) throw new Error('MarklineStream is disposed');
    native.setBuildDemand(this.handle, needed); this.clearWake(); this.drain();
  }

  private enqueue(kind: number, source: string, definitions: CustomElementRegistration[] = []): Promise<MarklineUpdate> {
    if (this.handle === null || this.finishing) return Promise.reject(new Error('MarklineStream is closed'));
    if (kind === 2) this.finishing = true;
    const input = new StreamInput(kind);
    const accepted = this.ingestion.then(async (): Promise<void> => {
      if (this.handle === null) { input.stale(); return; }
      if (kind === 3) { await this.updateDeclarations(input, definitions); return; }
      input.revision = native.submitInput(this.handle, kind, source);
      this.pending?.stale(); this.pending = input; this.clearWake(); this.drain();
    });
    this.ingestion = accepted.then((): void => {}, (error: Error): void => { if (this.handle === null) input.stale(); else input.fail(error); });
    return input.result;
  }

  private async updateDeclarations(input: StreamInput, definitions: CustomElementRegistration[]): Promise<void> {
    this.barrier = true; this.clearWake(); this.pending?.stale(); this.pending = null;
    try {
      await this.rendering;
      if (this.handle === null) { input.stale(); return; }
      const started = Date.now();
      const result: StreamUpdate = await native.updateCustomElements(this.handle,customElementDefinitions(definitions));
      input.revision = result.revision;
      if (this.handle === null) { native.dispose(result.document); input.stale(); return; }
      const document = new MarklineDocument(result.document);
      streamPreparationStarted.set(document, started);
      input.complete(new MarklineUpdate(result.revision, result.finalUpdate, document));
    } finally { this.barrier = false; this.drain(); }
  }

  private clearWake(): void { if (this.wake >= 0) { clearTimeout(this.wake); this.wake = -1; } }

  private drain(): void {
    if (this.handle === null || this.barrier || this.rendering !== null || this.pending === null) return;
    const input = this.pending;
    try {
      const decision = native.buildDecision(this.handle);
      if (decision.kind === 3) return;
      if (decision.kind === 2) {
        if (this.wake < 0) this.wake = setTimeout((): void => { this.wake = -1; this.drain(); }, decision.delayMilliseconds);
        return;
      }
      this.pending = null;
      if (decision.kind === 0) { input.stale(); return; }
      this.active = input;
      this.rendering = this.render(input);
      this.rendering.then((): void => { this.rendering = null; this.active = null; this.drain(); });
    } catch (error) { this.pending = null; input.fail(error as Error); }
  }

  private async render(input: StreamInput): Promise<void> {
    try {
      if (this.handle === null) { input.stale(); return; }
      const started = Date.now();
      const result = await native.renderRevision(this.handle, input.revision);
      if (this.handle === null || input.settled) {
        if (result.document !== null) native.dispose(result.document);
        input.stale(); return;
      }
      let status = result.status as MarklineStreamRenderStatus;
      if (status === MarklineStreamRenderStatus.Published && !native.isPublishedRevision(this.handle, result.revision)) {
        status = MarklineStreamRenderStatus.Stale;
      }
      const document = status === MarklineStreamRenderStatus.Published && result.document !== null ? new MarklineDocument(result.document) : null;
      if (document !== null) streamPreparationStarted.set(document, started);
      if (document === null && result.document !== null) native.dispose(result.document);
      input.complete(new MarklineUpdate(result.revision, result.finalUpdate, document, status));
    } catch (error) { input.fail(error as Error); }
  }

  cancel(): void { this.dispose(); }
  dispose(): void {
    if (this.handle === null) return;
    const handle = this.handle; this.handle = null; this.finishing = true;
    this.clearWake(); this.pending?.stale(); this.pending = null; this.active?.stale();
    try { native.cancelStream(handle); } finally { native.dispose(handle); }
  }
}
