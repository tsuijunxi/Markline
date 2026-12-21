//
//  Markline.ets
//  Markline
//
//  Created on 12/19/2026.
//

import native, { NativeHandle, FontAsset, BuildOptions, DocumentInfo, PaintData, BlockInfo, ReadingNode, DocumentImage, LinkInfo, DocumentHeading, TextFragment, SearchMatch, StreamUpdate, PlaybackFrame, PlaybackViewport, DocumentSelection, SelectionPosition } from 'libmarkline.so';

export { FontAsset, BuildOptions, DocumentInfo, PaintData, BlockInfo, ReadingNode, DocumentImage, LinkInfo, DocumentHeading, TextFragment, SearchMatch, PlaybackFrame, PlaybackViewport, DocumentSelection, SelectionPosition };

export enum SelectionMode { Grapheme = 0, Word = 1, All = 2 }

export class MarklineEngine {
  private handle: NativeHandle | null;
  private constructor(handle: NativeHandle) { this.handle = handle; }

  static async create(fonts: FontAsset[]): Promise<MarklineEngine> {
    return new MarklineEngine(await native.createEngine(fonts));
  }

  async build(source: string, options: BuildOptions): Promise<MarklineDocument> {
    return new MarklineDocument(await native.build(this.requireOpen(), source, options));
  }

  async createStream(options: BuildOptions): Promise<MarklineStream> {
    return new MarklineStream(await native.createStream(this.requireOpen(), options));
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
  info: BlockInfo;
  body: PaintData;
  pinned: PaintData;
  bodyBackground: PaintData | null;
  pinnedBackground: PaintData | null;
  constructor(info: BlockInfo, body: PaintData, pinned: PaintData, bodyBackground: PaintData | null, pinnedBackground: PaintData | null) {
    this.info = info; this.body = body; this.pinned = pinned;
    this.bodyBackground = bodyBackground; this.pinnedBackground = pinnedBackground;
  }
}

export class MarklinePaintSnapshot {
  width: number;
  height: number;
  main: PaintData;
  blocks: MarklineBlockPaint[];
  readingNodes: ReadingNode[];
  images: DocumentImage[];
  readonly source: MarklineDocument;
  readonly playbackPrepared: boolean;
  constructor(info: DocumentInfo, main: PaintData, blocks: MarklineBlockPaint[], readingNodes: ReadingNode[], images: DocumentImage[], source: MarklineDocument, playbackPrepared: boolean) {
    this.width = info.width; this.height = info.height;
    this.main = main; this.blocks = blocks; this.readingNodes = readingNodes;
    this.images = images; this.source = source; this.playbackPrepared = playbackPrepared;
  }
  dispose(): void { this.source.dispose(); }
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

  headings(): Promise<DocumentHeading[]> { return native.headings(this.requireOpen()); }

  findText(query: string, caseSensitive: boolean = true, limit: number = 1000): Promise<SearchMatch[]> {
    return native.findText(this.requireOpen(), query, caseSensitive, limit);
  }

  linkAt(x: number, y: number): LinkInfo | null { return native.hitLink(this.requireOpen(), x, y); }

  retain(): MarklineDocument { return new MarklineDocument(native.retain(this.requireOpen())); }

  publishImageSize(index: number, width: number, height: number): boolean {
    return native.publishImageSize(this.requireOpen(), index, width, height);
  }

  async rebuildResources(): Promise<MarklineDocument> {
    return new MarklineDocument(await native.rebuildResources(this.requireOpen()));
  }

  // Keep a native reference across all awaited block preparations, including
  // when the caller disposes this wrapper during a stream update.
  async preparePaint(foreground: number = 0xff1f2937, playback: boolean = false): Promise<MarklinePaintSnapshot> {
    const retained = this.retain();
    const handle = retained.requireOpen();
    try {
      if (playback) await native.preparePlayback(handle);
      const info: DocumentInfo = native.documentInfo(handle, false);
      const blocks: BlockInfo[] = native.blocks(handle);
      const main = await this.readPaint(handle, -1, false, foreground);
      const paints: MarklineBlockPaint[] = [];
      for (let i = 0; i < blocks.length; i++) {
        const body = await this.readPaint(handle, i, false, foreground, playback ? 2 : 0);
        const pinned = await this.readPaint(handle, i, true, foreground, playback ? 2 : 0);
        const background: PaintData | null = playback ? await this.readPaint(handle, i, false, foreground, 1) : null;
        const pinnedBackground: PaintData | null = playback ? await this.readPaint(handle, i, true, foreground, 1) : null;
        paints.push(new MarklineBlockPaint(blocks[i], body, pinned, background, pinnedBackground));
      }
      return new MarklinePaintSnapshot(info, main, paints, native.accessibility(handle), native.images(handle), retained, playback);
    } catch (error) { retained.dispose(); throw error as Error; }
  }

  private async readPaint(document: NativeHandle, block: number,
    pinned: boolean, foreground: number, layer: number = 0): Promise<PaintData> {
    const list: NativeHandle = await native.preparePaint(document, block, pinned, foreground, layer);
    try { return native.paintData(list); }
    finally { native.dispose(list); }
  }

  private requireOpen(): NativeHandle {
    if (this.handle === null) throw new Error('MarklineDocument is disposed');
    return this.handle;
  }

  dispose(): void {
    if (this.handle !== null) { native.dispose(this.handle); this.handle = null; }
  }
}

export class MarklineUpdate {
  revision: number;
  finalUpdate: boolean;
  document: MarklineDocument;
  constructor(revision: number, finalUpdate: boolean, document: MarklineDocument) {
    this.revision = revision; this.finalUpdate = finalUpdate; this.document = document;
  }
}

export class MarklineStream {
  private handle: NativeHandle | null;
  private tail: Promise<void> = Promise.resolve();
  private finishing: boolean = false;
  constructor(handle: NativeHandle) { this.handle = handle; }

  append(chunk: string): Promise<MarklineUpdate> { return this.enqueue(0, chunk); }
  replace(source: string): Promise<MarklineUpdate> { return this.enqueue(1, source); }
  finish(): Promise<MarklineUpdate> { return this.enqueue(2, ''); }

  private enqueue(operation: number, source: string): Promise<MarklineUpdate> {
    if (this.handle === null || this.finishing) return Promise.reject(new Error('MarklineStream is closed'));
    if (operation === 2) this.finishing = true;
    const result = this.tail.then(async (): Promise<MarklineUpdate> => {
      if (this.handle === null) throw new Error('MarklineStream is disposed');
      const update: StreamUpdate = await native.update(this.handle, operation, source);
      if (this.handle === null) {
        native.dispose(update.document);
        throw new Error('MarklineStream is disposed');
      }
      return new MarklineUpdate(update.revision, update.finalUpdate,
        new MarklineDocument(update.document));
    });
    this.tail = result.then((): void => {}, (): void => {});
    return result;
  }

  dispose(): void {
    if (this.handle !== null) { native.dispose(this.handle); this.handle = null; }
  }
}
