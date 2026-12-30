import { NodeContent, UIContext } from '@kit.ArkUI';
//
//  Index.d.ts
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

/** Opaque native object. Never construct or serialize a handle. */
export interface NativeHandle { readonly __marklineHandle?: string; }
export interface SystemFontAsset { family: string; fileName: string; }
export interface FontAsset { family: string; data: Uint8Array; faceIndex?: number; style?: number; }
export interface LayoutInsets { top?: number; left?: number; bottom?: number; right?: number; }
export interface LayoutStyle {
  tableBackgroundColor?: number;
  tableHeaderBackgroundColor?: number;
  tableBorderColor?: number;
  quoteRuleColor?: number;
  quoteForegroundColor?: number;
  codeBackgroundColor?: number;
  linkColor?: number;
  underlineColor?: number;
  strikeThroughColor?: number;
  codeLineNumberColor?: number;
  codePlainColor?: number;
  codeKeywordColor?: number;
  codeStringColor?: number;
  codeCommentColor?: number;
  codeNumberColor?: number;
  codeOperatorColor?: number;
  codeTypeColor?: number;
  codeFunctionColor?: number;
  codePropertyColor?: number;
  codePreprocessorColor?: number;

  tableBorderWidth?: number;
  quoteRuleWidth?: number;
  listLeftPadding?: number;
  underlineWidth?: number;
  underlineBottomPaddingFactor?: number;
  strikeThroughWidth?: number;
  tableCellInsets?: LayoutInsets;
  quoteContentInsets?: LayoutInsets;
  codeContentInsets?: LayoutInsets;

  headingFontScales?: number[];
  headingSpacingBefore?: number; headingSpacingAfter?: number;
  paragraphSpacing?: number; codeFontScale?: number;
  codeLineNumbers?: boolean; codeLanguage?: boolean;
  codeCopyButton?: boolean; codeWrapLines?: boolean;
}
export interface CustomElementRect {x:number;y:number;width:number;height:number;}
export interface CustomElementSize {width:number;height:number;depth:number;}
export interface CustomElementRequest {
  kind:number;structure:number;tag:string;body:string;identifier:string;sourceStart:number;sourceEnd:number;
  displayMath:boolean;attributes:Record<string,string>;
}
export interface CustomElementLayout {
  minWidth:number;maxWidth:number;minHeight:number;maxHeight:number;
  fontFamily:string;fontSize:number;fontStyle:number;rasterScale:number;foreground:number;background:number;canMeasure:number;
}
export interface CustomElementEvent {
  operation:number;request:CustomElementRequest;context:CustomElementLayout;
  measureId:number;measureStatus:number;measureHeight:number;productToken:number;
}
export interface CustomElementResult {
  handled?:number;markdownIdentifier?:string;markdownSource?:string;status?:number;
  presentation?:number;size?:CustomElementSize;markdownRect?:CustomElementRect;accessibilityText?:string;
  productToken?:number;revision?:number;png?:ArrayBuffer;
}
export interface NativeCustomElementDefinition {
  kind:number;structure:number;tag:string;flags:number;
  dispatch:(event:NativeHandle|undefined,view:CustomElementEvent)=>void;
}
export interface CustomElementHost {
  request:CustomElementRequest;rect:CustomElementRect;markdownRect:CustomElementRect;size:CustomElementSize;
  baseline:number;productToken:number;revision:number;blockIdentifier:string;
}
export interface BuildOptions {
  customElements?:NativeCustomElementDefinition[];
  foregroundColor?:number;backgroundColor?:number;rasterScale?:number;
  layoutStyle?: LayoutStyle;
  width: number;
  fontSize?: number;
  lineHeightMultiple?: number;
  fontFamily?: string;
  fontStyle?: number;
  /** Natural=0, left=1, right=2, center=3, justified=4. */
  alignment?: number;
  rightToLeft?: boolean;
  enableMath?: boolean;
}
export interface DocumentSummary {
  text: string;
  contentHeight: number;
  lineCount: number;
  truncated: boolean;
}
export interface ActivationInfo {
  readonly sequence: string; readonly generation: string;
  readonly x: number; readonly y: number;
  readonly target: number; readonly parent: number; readonly kind: number; readonly origin: number;
  readonly sourceStart: number; readonly sourceEnd: number;
  readonly url: string; readonly label: string; readonly taskMark: string;
  readonly path: number[];
}
export interface ActionDecision { status: number; kind: number; shouldExecute: boolean; }
export interface DocumentInfo { width: number; height: number; text: string; }
export interface StreamBuildDecision { kind: number; delayMilliseconds: number; }
export interface ScheduledStreamUpdate { revision: number; finalUpdate: boolean; status: number; document: NativeHandle | null; }
export interface StreamUpdate { revision: number; finalUpdate: boolean; document: NativeHandle; }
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
export interface PlaybackTick { complete: boolean; sourceEnd: number; visibleHeight: number; text?: string; changes?: PlaybackChange[]; }
export interface PlaybackSession { handle: NativeHandle; frame: PlaybackTick; }
export interface PlaybackRegion { block: string; plain: boolean; x: number; y: number; width: number; height: number; }
export interface PlaybackChange { index: number; clips?: Float64Array; chromeClips?: Float64Array; }
export interface ViewBatch extends NativePaintBatch { document: NativeHandle; }
export interface NativePaintFrame {
  playback?: NativeHandle;
  width: number; height: number; density: number;
  originX: number; originY: number; offsetX: number; clipLeft: number; clipTop: number;
  revealing: boolean; clips: Float64Array;
}
export interface NativePaintBatch {
  cache: NativeHandle;
  layers: (NativeHandle | null)[];
  reused: number;
  reusedCommands: number;
  reusedBlocks: Uint8Array;
}
interface NativeApi {
  createRenderSession(): NativeHandle;
  prepareViewBatch(document: NativeHandle, foreground: number, playback: boolean,
    session: NativeHandle, hidden: string[], block: number): Promise<NativeHandle>;
  stagePaint(session: NativeHandle, batch: NativeHandle | null, hold: boolean): boolean;
  projectPaint(session: NativeHandle): ViewBatch;
  commitPaint(session: NativeHandle, batch: NativeHandle): void;
  copyPlaybackFrame(session: NativeHandle): PlaybackFrame;
  playbackChanges(session: NativeHandle, regions: PlaybackRegion[] | null): PlaybackChange[] | undefined;
  preparePaintBatch(document: NativeHandle, foreground: number, playback: boolean,
    previous: NativeHandle | null, hidden: string[], block: number): Promise<NativePaintBatch>;
  prepareNativePaint(document: NativeHandle, block: number, pinned: boolean, foreground: number, layer: number): Promise<NativeHandle>;
  createNativeNode(content: NodeContent, body: boolean): NativeHandle;
  updateNativeNode(node: NativeHandle, paint: NativeHandle | null, frame: NativePaintFrame): void;
  activateReadingNode(document: NativeHandle, identifier: number): NativeHandle | null;
  activate(document: NativeHandle, x: number, y: number, target: number, origin: number): NativeHandle | null;
  activationInfo(event: NativeHandle): ActivationInfo;
  completeActivation(document: NativeHandle, event: NativeHandle, disposition: number): ActionDecision;
  openPlayback(batch: NativeHandle, append: boolean, includeText: boolean, previous: NativeHandle | null,
    fullHeight: number, carryClock: boolean): PlaybackSession;
  drivePlayback(session: NativeHandle, ui: UIContext, notify: (tick?: PlaybackTick, error?: string) => void,
    rate: number, demandBudget: number, offsets: PlaybackViewport[], running: boolean,
    observe: boolean, includeText: boolean, dirty: boolean): void;
  configurePlayback(session: NativeHandle, reset: boolean, refresh: boolean, includeText: boolean): PlaybackTick | undefined;
  stepPlayback(session: NativeHandle, time: number, rate: number, offsets: PlaybackViewport[], includeText: boolean): PlaybackTick | undefined;
  playbackDemand(session: NativeHandle, budget: number, offsets: PlaybackViewport[]): boolean;
  preparePlayback(document: NativeHandle): Promise<void>;
  playbackFrame(document: NativeHandle, progress: number, resumeSource: number, includeText: boolean): PlaybackFrame;
  advancePlayback(document: NativeHandle, progress: number, budget: number, viewports: PlaybackViewport[]): number;
  sourceExtends(document: NativeHandle, previous: NativeHandle): boolean;
  createSystemEngine(fonts: SystemFontAsset[]): Promise<NativeHandle>;
  createEngine(fonts: FontAsset[]): Promise<NativeHandle>;
  build(engine: NativeHandle, source: string, options: BuildOptions): Promise<NativeHandle>;
  createStream(engine: NativeHandle, options: BuildOptions, preparesPlayback?: boolean): Promise<NativeHandle>;
  configureScheduling(stream: NativeHandle, policy: number, intervalMilliseconds: number): void;
  submitInput(stream: NativeHandle, operation: number, source: string): number;
  buildDecision(stream: NativeHandle): StreamBuildDecision;
  setBuildDemand(stream: NativeHandle, needed: boolean): void;
  renderRevision(stream: NativeHandle, revision: number): Promise<ScheduledStreamUpdate>;
  isPublishedRevision(stream: NativeHandle, revision: number): boolean;
  cancelStream(stream: NativeHandle): void;
  update(stream: NativeHandle, operation: number, source: string): Promise<StreamUpdate>;
  updateCustomElements(stream: NativeHandle, definitions: NativeCustomElementDefinition[]): Promise<StreamUpdate>;
  retain(handle: NativeHandle): NativeHandle;
  dispose(handle: NativeHandle): void;
  documentInfo(document: NativeHandle, originalSource: boolean): DocumentInfo;
  blocks(document: NativeHandle): BlockInfo[];
  images(document: NativeHandle): DocumentImage[];
  completeCustomElement(event:NativeHandle,status:number,result?:CustomElementResult):void;
  measureCustomElement(event:NativeHandle,id:number,width:number):void;
  customElementHosts(document:NativeHandle, previous?:NativeHandle, mainHosts?:CustomElementHost[]):CustomElementHost[];
  summarize(document: NativeHandle, lineLimit: number): Promise<DocumentSummary>;
  headings(document: NativeHandle): Promise<DocumentHeading[]>;
  findText(document: NativeHandle, query: string, caseSensitive: boolean, limit: number): Promise<SearchMatch[]>;
  /** Returns whether this publication needs rebuilding, including stale cache generations. */
  publishImageSize(document: NativeHandle, index: number, width: number, height: number): boolean;
  rebuildResources(document: NativeHandle): Promise<NativeHandle>;
  relayout(document: NativeHandle, width: number): Promise<NativeHandle>;
  /** Call after preparePaint(document, -1, ...) to keep first preparation on a worker. */
  accessibility(document: NativeHandle): ReadingNode[];
  paintAccessibility(batch: NativeHandle, previous: ReadingNode[] | null): ReadingNode[];
  hitLink(document: NativeHandle, x: number, y: number): LinkInfo | null;
  select(document: NativeHandle, anchorX: number, anchorY: number, focusX: number, focusY: number, mode: SelectionMode, clamp: boolean): Promise<DocumentSelection>;
}
declare const native: NativeApi;
export default native;
