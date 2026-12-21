//
//  Index.d.ts
//  Markline
//
//  Created on 12/19/2026.
//

/** Opaque native object. Never construct or serialize a handle. */
export interface NativeHandle { readonly __marklineHandle?: string; }
export interface FontAsset { family: string; data: Uint8Array; faceIndex?: number; style?: number; }
export interface BuildOptions {
  width: number;
  fontSize?: number;
  lineHeightMultiple?: number;
  fontFamily?: string;
  fontStyle?: number;
  rightToLeft?: boolean;
  enableMath?: boolean;
}
export interface DocumentInfo { width: number; height: number; text: string; }
export interface StreamUpdate { revision: number; finalUpdate: boolean; document: NativeHandle; }
export interface PaintResource { points: Float64Array; verbs: Uint32Array; png: Uint8Array; }
export interface PaintData { geometry: Float64Array; tags: Uint32Array; resources: PaintResource[]; }
export interface BlockInfo {
  id: string;
  frame: Float64Array;
  contentWidth: number;
  contentHeight: number;
  pinnedWidth: number;
  headerHeight: number;
  language: string;
  code: string;
  showLanguage: boolean;
  showCopy: boolean;
}
export interface LinkInfo { url: string; label: string; }
export interface ReadingNode {
  id: number;
  role: number;
  headingLevel: number;
  url: string;
  checked: boolean;
  label: string;
  block: string;
  frame: Float64Array;
}
export interface DocumentImage {
  index: number;
  url: string;
  label: string;
  block: string;
  sourceStart: number;
  sourceEnd: number;
  frame: Float64Array;
}
export interface DocumentHeading {
  identifier: string; title: string; level: number;
  sourceStart: number; sourceEnd: number; frame: Float64Array;
}
export interface TextFragment {
  frame: Float64Array; block: string; sourceStart: number; sourceEnd: number;
}
export enum SelectionMode { Grapheme = 0, Word = 1, All = 2 }
export interface SelectionPosition {
  frame: Float64Array; block: string; sourceRegion: string;
  sourceOffset: number; regionOffset: number; affinity: number; rightToLeft: boolean;
}
export interface DocumentSelection {
  valid: boolean; backward: boolean; text: string;
  sourceStart: number; sourceEnd: number; fragments: TextFragment[];
  start: SelectionPosition; end: SelectionPosition;
}
export interface SearchMatch {
  text: string; sourceStart: number; sourceEnd: number; fragments: TextFragment[];
}
export interface PlaybackViewport { blockIndex: number; offsetX: number; }
/** Detached geometry; clips use unscrolled document coordinates, sourceEnd uses UTF-8 bytes. */
export interface PlaybackFrame {
  progress: number; total: number; nextProgress: number; contentHeight: number; rowTop: number;
  sourceEnd: number; complete: boolean; activeBlock: string; text: string;
  clips: Float64Array; chromeClips: Float64Array;
}
interface NativeApi {
  preparePlayback(document: NativeHandle): Promise<void>;
  playbackFrame(document: NativeHandle, progress: number, resumeSource: number, includeText: boolean): PlaybackFrame;
  advancePlayback(document: NativeHandle, progress: number, budget: number, viewports: PlaybackViewport[]): number;
  sourceExtends(document: NativeHandle, previous: NativeHandle): boolean;
  createEngine(fonts: FontAsset[]): Promise<NativeHandle>;
  build(engine: NativeHandle, source: string, options: BuildOptions): Promise<NativeHandle>;
  createStream(engine: NativeHandle, options: BuildOptions): Promise<NativeHandle>;
  update(stream: NativeHandle, operation: number, source: string): Promise<StreamUpdate>;
  retain(handle: NativeHandle): NativeHandle;
  dispose(handle: NativeHandle): void;
  documentInfo(document: NativeHandle, originalSource: boolean): DocumentInfo;
  blocks(document: NativeHandle): BlockInfo[];
  images(document: NativeHandle): DocumentImage[];
  headings(document: NativeHandle): Promise<DocumentHeading[]>;
  findText(document: NativeHandle, query: string, caseSensitive: boolean, limit: number): Promise<SearchMatch[]>;
  /** Returns whether this publication needs rebuilding, including stale cache generations. */
  publishImageSize(document: NativeHandle, index: number, width: number, height: number): boolean;
  rebuildResources(document: NativeHandle): Promise<NativeHandle>;
  /** Call after preparePaint(document, -1, ...) to keep first preparation on a worker. */
  accessibility(document: NativeHandle): ReadingNode[];
  hitLink(document: NativeHandle, x: number, y: number): LinkInfo | null;
  select(document: NativeHandle, anchorX: number, anchorY: number, focusX: number, focusY: number, mode: SelectionMode, clamp: boolean): Promise<DocumentSelection>;
  preparePaint(document: NativeHandle, blockIndex: number, pinned: boolean, foreground: number, layer: number): Promise<NativeHandle>;
  paintData(paintList: NativeHandle): PaintData;
}
declare const native: NativeApi;
export default native;
