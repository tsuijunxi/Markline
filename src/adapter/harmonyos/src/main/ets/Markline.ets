//
//  Markline.ets
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import native, { NativeHandle, FontAsset, BuildOptions, CustomViewDefinition, CustomViewInfo, CustomViewMeasureContext, CustomViewSize, CustomViewMeasure, LayoutStyle, LayoutInsets, ContainerDefinition, ContainerInfo, DocumentInfo, BlockInfo, ReadingNode, DocumentImage, LinkInfo, DocumentHeading, DocumentSummary, ActivationInfo, ActionDecision, TextFragment, SearchMatch, StreamUpdate, PlaybackFrame, PlaybackViewport, DocumentSelection, SelectionPosition } from 'libmarkline.so';

import { MarklineNativePaint } from './NativeDrawing';

export { FontAsset, BuildOptions, CustomViewDefinition, CustomViewInfo, CustomViewMeasureContext, CustomViewSize, CustomViewMeasure, LayoutStyle, LayoutInsets, ContainerDefinition, ContainerInfo, DocumentInfo, BlockInfo, ReadingNode, DocumentImage, LinkInfo, DocumentHeading, DocumentSummary, ActivationInfo, ActionDecision, TextFragment, SearchMatch, PlaybackFrame, PlaybackViewport, DocumentSelection, SelectionPosition };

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

  static async create(fonts: FontAsset[]): Promise<MarklineEngine> {
    return new MarklineEngine(await native.createEngine(fonts));
  }

  async build(source: string, options: BuildOptions): Promise<MarklineDocument> {
    return new MarklineDocument(await native.build(this.requireOpen(), source, options));
  }

  async createStream(options: BuildOptions, policy: MarklineStreamSchedulingPolicy = MarklineStreamSchedulingPolicy.PlaybackBuffered,
    intervalMilliseconds: number = 80): Promise<MarklineStream> {
    const handle = await native.createStream(this.requireOpen(), options);
    return new MarklineStream(handle, policy, intervalMilliseconds);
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
  // Partition immutable overlay metadata once per publication, not per reveal.
  readingNodes: ReadingNode[] = [];
  images: DocumentImage[] = [];
  customViews: CustomViewInfo[] = [];
  info: BlockInfo;
  body: MarklineNativePaint;
  pinned: MarklineNativePaint;
  bodyBackground: MarklineNativePaint | null;
  pinnedBackground: MarklineNativePaint | null;
  constructor(info: BlockInfo, body: MarklineNativePaint, pinned: MarklineNativePaint, bodyBackground: MarklineNativePaint | null, pinnedBackground: MarklineNativePaint | null) {
    this.info = info; this.body = body; this.pinned = pinned;
    this.bodyBackground = bodyBackground; this.pinnedBackground = pinnedBackground;
  }
}

export class MarklinePaintSnapshot {
  mainReadingNodes: ReadingNode[] = [];
  mainImages: DocumentImage[] = [];
  mainCustomViews: CustomViewInfo[] = [];
  width: number;
  height: number;
  main: MarklineNativePaint;
  blocks: MarklineBlockPaint[];
  readingNodes: ReadingNode[];
  images: DocumentImage[];
  containers: ContainerInfo[];
  customViews: CustomViewInfo[];
  readonly source: MarklineDocument;
  readonly playbackPrepared: boolean;
  constructor(info: DocumentInfo, main: MarklineNativePaint, blocks: MarklineBlockPaint[], readingNodes: ReadingNode[], images: DocumentImage[], source: MarklineDocument, playbackPrepared: boolean, containers: ContainerInfo[] = [], customViews: CustomViewInfo[] = []) {
    this.width = info.width; this.height = info.height;
    this.main = main; this.blocks = blocks; this.readingNodes = readingNodes;
    this.containers = containers; this.customViews = customViews;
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
    for (const view of customViews) {
      if (view.block.length === 0) this.mainCustomViews.push(view);
      else byBlock.get(view.block)?.customViews.push(view);
    }
  }
  dispose(): void {
    this.main.dispose();
    for (const block of this.blocks) {
      block.body.dispose(); block.pinned.dispose();
      block.bodyBackground?.dispose(); block.pinnedBackground?.dispose();
    }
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

  containers(): ContainerInfo[] { return native.containers(this.requireOpen()); }

  customViews(): CustomViewInfo[] { return native.customViews(this.requireOpen()); }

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

  // Keep a native reference across all awaited block preparations, including
  // when the caller disposes this wrapper during a stream update.
  async preparePaint(foreground: number = 0xff1f2937, playback: boolean = false): Promise<MarklinePaintSnapshot> {
    const retained = this.retain();
    const handle = retained.requireOpen();
    const owned: MarklineNativePaint[] = [];
    const read = async (block: number, pinned: boolean, layer: number = 0): Promise<MarklineNativePaint> => {
      const paint = await MarklineNativePaint.prepare(handle, block, pinned, foreground, layer);
      owned.push(paint); return paint;
    };
    try {
      if (playback) await native.preparePlayback(handle);
      const info: DocumentInfo = native.documentInfo(handle, false);
      const blocks: BlockInfo[] = native.blocks(handle);
      const main = await read(-1, false);
      const paints: MarklineBlockPaint[] = [];
      for (let i = 0; i < blocks.length; i++) {
        const body = await read(i, false, playback ? 2 : 0);
        const pinned = await read(i, true, playback ? 2 : 0);
        const background = playback ? await read(i, false, 1) : null;
        const pinnedBackground = playback ? await read(i, true, 1) : null;
        paints.push(new MarklineBlockPaint(blocks[i], body, pinned, background, pinnedBackground));
      }
      return new MarklinePaintSnapshot(info, main, paints, native.accessibility(handle), native.images(handle), retained, playback, native.containers(handle), native.customViews(handle));
    } catch (error) {
      for (const paint of owned) paint.dispose();
      retained.dispose(); throw error as Error;
    }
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
  private ingestion: Promise<void> = Promise.resolve();
  private rendering: Promise<void> | null = null;
  private pending: StreamInput | null = null;
  private active: StreamInput | null = null;
  private finishing: boolean = false;
  private barrier: boolean = false;
  private wake: number = -1;
  constructor(handle: NativeHandle, policy: MarklineStreamSchedulingPolicy = MarklineStreamSchedulingPolicy.PlaybackBuffered,
    intervalMilliseconds: number = 80) {
    this.handle = handle; this.schedulingPolicy = policy;
    try { native.configureScheduling(handle, policy, intervalMilliseconds); }
    catch (error) { native.dispose(handle); this.handle = null; throw error as Error; }
  }

  append(chunk: string): Promise<MarklineUpdate> { return this.enqueue(0, chunk); }
  replace(source: string): Promise<MarklineUpdate> { return this.enqueue(1, source); }
  finish(): Promise<MarklineUpdate> { return this.enqueue(2, ''); }

  updateContainers(definitions: ContainerDefinition[]): Promise<MarklineUpdate> {
    const captured: ContainerDefinition[] = definitions.map((value: ContainerDefinition): ContainerDefinition => {
      const insets = value.chromeInsets;
      return { tag: value.tag, key: value.key, region: value.region, markdown: value.markdown,
        chromeInsets: insets ? { top: insets.top, left: insets.left, bottom: insets.bottom, right: insets.right } : undefined };
    });
    return this.enqueue(3, '', captured);
  }

  setBuildDemand(needed: boolean): void {
    if (this.handle === null) throw new Error('MarklineStream is disposed');
    native.setBuildDemand(this.handle, needed); this.clearWake(); this.drain();
  }

  private enqueue(kind: number, source: string, definitions: ContainerDefinition[] = []): Promise<MarklineUpdate> {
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

  private async updateDeclarations(input: StreamInput, definitions: ContainerDefinition[]): Promise<void> {
    this.barrier = true; this.clearWake(); this.pending?.stale(); this.pending = null;
    try {
      await this.rendering;
      if (this.handle === null) { input.stale(); return; }
      const started = Date.now();
      const result: StreamUpdate = await native.updateContainers(this.handle, definitions);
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
