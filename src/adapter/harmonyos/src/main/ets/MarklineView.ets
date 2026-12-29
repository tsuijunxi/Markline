//
//  MarklineView.ets
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import { pasteboard } from '@kit.BasicServicesKit';
import { window } from '@kit.ArkUI';
import { KeyCode } from '@ohos.multimodalInput.keyCode';
import accessibility from '@ohos.accessibility';
import { PlaybackState, PlaybackBuildBudget, HostedPlaybackFrame, hostedPlaybackFrame } from './PlaybackState';
import { DisplayFrameCallback } from './DisplayFrameCallback';
import { MarklineSelectionScrollHost, SelectionEdgeScroll } from './SelectionEdgeScroll';
import { MarklineDocument, MarklinePaintSnapshot, MarklineBlockPaint, ReadingNode, DocumentImage, LinkInfo, SearchMatch, TextFragment, PlaybackFrame, PlaybackViewport, DocumentSelection, DocumentSummary, MarklineActivation, ActivationInfo, ActionDecision, ActivationKind, EventOrigin, EventDisposition, SelectionPosition, SelectionMode, MarklineSelectionAction, streamPreparationSeconds } from './Markline';
import { NodeContent } from '@kit.ArkUI';
import { MarklineNativePaint, MarklineNativeSurface, NativePaintFrame } from './NativeDrawing';
import { MarklineImage, hasImageReadingLabel } from './MarklineImage';
import { MarklineSearchHighlights, hasSearchHighlights } from './MarklineSearchHighlights';
import { searchRevealOffset, searchVisibleFrame } from './SearchViewport';
import { SelectionState, selectionContentPoint, selectionCaretFrame } from './SelectionState';
import { MarklineSelectionOverlay } from './MarklineSelectionOverlay';

import { MarklineSelectionController, SelectionControllerBinding, attachSelectionController, detachSelectionController } from './MarklineSelectionController';

import { MarklineCustomElementHost } from './MarklineCustomElementHost';
import { CustomElementHost } from './CustomElement';
import { ReadingGroup, ReadingTree } from './ReadingTree';

// ForEach keeps the old child for an unchanged key. A streamed node can
// change label, role or bounds without changing its activation identifier.
// Only a node shared by consecutive paint snapshots keeps its view identity.
const readingKeys = new WeakMap<ReadingNode, string>();
let nextReadingKey: number = 0;
function readingKey(node: ReadingNode): string {
  let key = readingKeys.get(node);
  if (key === undefined) {
    key = (++nextReadingKey).toString();
    readingKeys.set(node, key);
  }
  return key;
}

// A hosted block observes only its own clip state, never the global cursor.
@ObservedV2
class HostedPlaybackState {
  @Trace block: MarklineBlockPaint;
  readonly reading: ReadingTree = new ReadingTree();
  constructor(block: MarklineBlockPaint) {
    this.block = block;
    this.reading.update(block.readingNodes);
  }
  publish(block: MarklineBlockPaint): void {
    if (this.block === block) return;
    // Materializing a deferred paint keeps its semantic array.
    if (this.block.readingNodes !== block.readingNodes) this.reading.update(block.readingNodes);
    this.block = block;
  }
  @Trace frame: HostedPlaybackFrame | null = null;
}

// The host supplies a document laid out at the view's available vp width.
// Reference inputs preserve native resource identity and TypedArray buffers.
@ComponentV2
export struct MarklineView {
  // Native-owned resources must retain identity across publications.
  @Param document: MarklineDocument | null = null;
  @Local private snapshot: MarklinePaintSnapshot | null = null;
  private readonly mainReading: ReadingTree = new ReadingTree();
  @Param summaryLineLimit: number = 0;
  @Param summaryExpanded: boolean = false;
  @Local private expandedSummary: boolean = false;
  @Param summaryExpandLabel: string = 'Show more';
  @Param summaryCollapseLabel: string = 'Show less';
  @Event onSummaryExpandedChanged: (expanded: boolean) => void = (_expanded: boolean): void => {};
  @Local private summary: DocumentSummary | null = null;
  private summaryGeneration: number = 0;
  @Event onError: (error: Error) => void = (error: Error): void => { throw error; };
  @Event onLink: (info: LinkInfo) => void = (_info: LinkInfo): void => {};
  @Event onActivate: (info: ActivationInfo) => EventDisposition = (_info: ActivationInfo): EventDisposition => EventDisposition.Continue;
  @Event onDefaultAction: ((info: ActivationInfo, decision: ActionDecision) => void) | undefined = undefined;
  @Param searchQuery: string = '';
  @Param searchCaseSensitive: boolean = true;
  @Param activeSearchMatch: number = -1;
  @Param revealActiveSearchMatch: boolean = false;
  @Event onRevealSearchMatch: (frame: Float64Array) => void = (_frame: Float64Array): void => {};
  @Param searchHighlight: number = 0x66ffd54f;
  @Param activeSearchHighlight: number = 0x99ff9800;
  @Event onSearchResults: (matches: SearchMatch[]) => void = (_matches: SearchMatch[]): void => {};
  @Local private searchMatches: SearchMatch[] = [];
  @Param playbackEnabled: boolean = false;
  @Param playbackPaused: boolean = false;
  @Param playbackRate: number = 60;
  @Param playbackFinal: boolean = true;
  @Event onPlaybackChanged: (frame: PlaybackFrame, height: number) => void = (_frame: PlaybackFrame, _height: number): void => {};
  @Event onPlaybackComplete: () => void = (): void => {};
  @Local private playbackFrame: PlaybackFrame | null = null;
  @Local private displayHeight: number = 0;
  // Connect this callback to stream.setBuildDemand; only changed values dispatch.
  @Event onBuildDemandChanged: ((needed: boolean) => void) | undefined = undefined;
  private lastBuildDemand: boolean | undefined = undefined;
  private buildBudget: PlaybackBuildBudget = new PlaybackBuildBudget();
  private playback: PlaybackState = new PlaybackState();
  private pendingSnapshot: MarklinePaintSnapshot | null = null;
  private pendingDocument: MarklineDocument | null = null;
  private postedFrame: boolean = false;
  private frameDirty: boolean = false;
  private completionNotified: boolean = false;
  private inViewport: boolean = true;
  private windowActive: boolean = true;
  private hostWindow: window.Window | null = null;
  private environmentListening: boolean = false;
  private environmentGeneration: number = 0;
  private accessibilityListening: boolean = false;
  private accessibilityEnabled: boolean = false;
  @Local private blockOffsets: Map<string, number> = new Map<string, number>();
  private frameCallback: DisplayFrameCallback = new DisplayFrameCallback((time: number): void => this.advanceFrame(time));
  private accessibilityChanged: (enabled: boolean) => void = (enabled: boolean): void => {
    this.accessibilityEnabled = enabled; this.syncPlayback();
  };
  private windowChanged: (event: window.WindowEventType) => void = (event: window.WindowEventType): void => {
    if (event === window.WindowEventType.WINDOW_ACTIVE || event === window.WindowEventType.WINDOW_SHOWN) this.windowActive = true;
    if (event === window.WindowEventType.WINDOW_INACTIVE || event === window.WindowEventType.WINDOW_HIDDEN || event === window.WindowEventType.WINDOW_DESTROYED) this.windowActive = false;
    // The selection menu owns a popup window and temporarily deactivates its
    // parent. Backgrounding/teardown must still clear the selection.
    if (event === window.WindowEventType.WINDOW_HIDDEN || event === window.WindowEventType.WINDOW_DESTROYED ||
        (!this.windowActive && !this.selectionMenuVisible)) this.clearSelection();
    this.syncPlayback();
  };
  @Param selectionEnabled: boolean = true;
  @Param selectionColor: number = 0x663399ff;
  @Param selectionActions: MarklineSelectionAction[] = [];
  @Event onSelectionAction: (identifier: string, selectedText: string) => void = (_identifier: string, _text: string): void => {};
  @Event onSelectionChanged: (selection: DocumentSelection | null) => void = (_selection: DocumentSelection | null): void => {};
  @Local private selectionValue: DocumentSelection | null = null;
  @Local private selectionMenuVisible: boolean = false;
  @Local private selectionMenuX: number = 0;
  @Local private selectionMenuY: number = 0;
  // A stable host controller for this component lifecycle; no @Param copying.
  @Param selectionController: MarklineSelectionController | null = null;
  private selectionBinding: SelectionControllerBinding = {
    selectedText: (): string => this.selectionValue?.text ?? '',
    selectAllText: (): Promise<boolean> => this.selectAllText(),
    clearSelection: (): void => this.clearSelection()
  };
  @Param selectionScrollHost: MarklineSelectionScrollHost | null = null;
  private selectionEdge: SelectionEdgeScroll = new SelectionEdgeScroll();
  private selectionAnchor: Float64Array | null = null;
  private selectionMoveOrigin: Float64Array | null = null;
  private selectionMoveViewport: Float64Array | null = null;
  private selectionDragging: boolean = false;
  private selectionPressRecognized: boolean = false;
  private selectionHandle: number = 0;
  private selection: SelectionState = new SelectionState((value: DocumentSelection | null): void => {
    if (!this.visible) return;
    this.selectionValue = value; this.selectionMenuVisible = value !== null && !this.selectionDragging;
    this.onSelectionChanged(value);
  }, (error: Error): void => { if (this.visible) this.onError(error); });
  private searchGeneration: number = 0;
  private generation: number = 0;
  private visible: boolean = false;
  private preparing: number = 0;
  private resourceRebuilding: boolean = false;
  private resourcesDirty: boolean = false;
  private snapshotDocument: MarklineDocument | null = null;
  @Param imageSource: (info: DocumentImage) => ResourceStr = (info: DocumentImage): ResourceStr => info.url;

  aboutToAppear(): void {
    if (this.selectionController !== null) attachSelectionController(this.selectionController, this.selectionBinding);
    this.expandedSummary = this.summaryExpanded;
    this.visible = true; this.prepare();
  }
  aboutToDisappear(): void {
    this.visible = false;
    if (this.selectionController !== null) detachSelectionController(this.selectionController, this.selectionBinding);
    this.updateBuildDemand(); this.generation++; this.searchGeneration++;
    this.clearSelection(); this.selection.bind(null);
    this.stopEnvironment(); this.playback.clear(); this.playbackFrame = null;
    this.pendingSnapshot?.dispose(); this.pendingSnapshot = null; this.pendingDocument = null;
    this.visibleBlocks.clear(); this.hiddenBlocks.clear();
    this.hostedFrames.clear(); this.mainReading.update([]); this.snapshot?.dispose(); this.snapshot = null; this.snapshotDocument = null;
  }

  private startEnvironment(): void {
    if (!this.visible || this.environmentListening) return;
    this.environmentListening = true;
    const generation: number = ++this.environmentGeneration;
    try {
      this.accessibilityEnabled = accessibility.isOpenAccessibilitySync();
      accessibility.on('accessibilityStateChange', this.accessibilityChanged); this.accessibilityListening = true;
      const context = this.getUIContext().getHostContext();
      if (context === undefined) throw new Error('Playback host context unavailable');
      window.getLastWindow(context).then((host: window.Window): void => {
        if (!this.visible || !this.environmentListening || generation !== this.environmentGeneration) return;
        this.hostWindow = host; this.windowActive = host.isWindowShowing();
        host.on('windowEvent', this.windowChanged); this.syncPlayback();
      }).catch((error: Error): void => {
        if (this.visible && generation === this.environmentGeneration) this.onError(error);
      });
    } catch (error) { if (this.visible) this.onError(error as Error); }
  }

  private stopEnvironment(): void {
    this.environmentListening = false; this.environmentGeneration++;
    if (this.accessibilityListening) {
      this.accessibilityListening = false;
      try { accessibility.off('accessibilityStateChange', this.accessibilityChanged); } catch (_) { /* Ability teardown may already remove the subscription. */ }
    }
    const host = this.hostWindow; this.hostWindow = null;
    if (host !== null) {
      try { host.off('windowEvent', this.windowChanged); } catch (_) { /* The host window may already be destroyed. */ }
    }
    this.windowActive = true;
  }

  private revealing(): boolean { return this.playbackEnabled && this.playbackFrame !== null && !this.playbackFrame.complete; }
  private summaryCollapsed(): boolean {
    return !this.playbackEnabled && this.summaryLineLimit > 0 && !this.expandedSummary && this.summary?.truncated === true;
  }
  private summaryPresentationChanged(): void { this.expandedSummary = this.summaryExpanded; this.clearSelection(); }
  private async refreshSummary(): Promise<void> {
    const generation: number = ++this.summaryGeneration;
    const snapshot = this.snapshot;
    this.summary = null; this.clearSelection();
    if (snapshot === null || this.summaryLineLimit <= 0 || this.playbackEnabled) return;
    try {
      const summary: DocumentSummary = await snapshot.source.summarize(this.summaryLineLimit);
      if (this.visible && generation === this.summaryGeneration && snapshot === this.snapshot && this.snapshotDocument === this.document)
        this.summary = summary;
    } catch (error) { if (this.visible && generation === this.summaryGeneration) this.onError(error as Error); }
  }
  private visibleHeight(): number {
    if (this.summaryCollapsed()) return this.summary?.contentHeight ?? 0;
    return this.playbackEnabled ? this.displayHeight : (this.snapshot?.height ?? 0);
  }

  private syncPlayback(): void {
    if (!this.visible) return;
    const changed: boolean = this.playback.configure(this.playbackEnabled && this.windowActive && this.inViewport,
      this.playbackPaused, this.playbackRate, this.accessibilityEnabled);
    if (changed) this.publishPlayback();
    this.updateBuildDemand();
    this.requestFrame();
  }

  private playbackViewports(): PlaybackViewport[] {
    const result: PlaybackViewport[] = [];
    const blocks: MarklineBlockPaint[] = this.snapshot?.blocks ?? [];
    for (let i = 0; i < blocks.length; i++) {
      const offset = this.blockOffsets.get(blocks[i].info.id);
      if (offset !== undefined) result.push({ blockIndex: i, offsetX: offset });
    }
    return result;
  }

  private updateBuildDemand(): void {
    const handler = this.onBuildDemandChanged;
    if (handler === undefined) return;
    const needed = !this.playbackEnabled || (this.visible && this.windowActive && this.inViewport &&
      this.pendingSnapshot === null && this.preparing === 0 && this.playback.needsBuild(this.buildBudget.leadSeconds, this.playbackViewports()));
    if (needed === this.lastBuildDemand) return;
    this.lastBuildDemand = needed;
    try { handler(needed); } catch (error) { this.onError(error as Error); }
  }

  private playbackCompletionChanged(): void {
    if (!this.playbackFinal) this.completionNotified = false;
    this.frameDirty = true; this.requestFrame();
  }

  private hostedOffsetChanged: (id: string, offset: number) => void = (id: string, offset: number): void => { this.blockOffsets.set(id, Math.max(0, offset)); };
  private hostedReadingActivated: (identifier: number) => void = (identifier: number): void => this.activatePoint(0, 0, EventOrigin.Accessibility, identifier);
  private hostedActivated: (x: number, y: number, origin: EventOrigin) => void = (x: number, y: number, origin: EventOrigin): void => this.activatePoint(x, y, origin);
  private hostedImageSized: (info: DocumentImage, width: number, height: number) => void = (info: DocumentImage, width: number, height: number): void => this.imageSize(info, width, height);
  @Local private hostedGeneration: number = 0;
  private hostedFrames: Map<string, HostedPlaybackState> = new Map<string, HostedPlaybackState>();
  // Track the actual ArkUI slots, not an assumed screen height. Keep a neighbour
  // on each side of visible blocks ready for scrolling. Unknown slots start eager.
  private visibleBlocks: Set<string> = new Set<string>();
  private hiddenBlocks: Set<string> = new Set<string>();
  private deferredBlocks(): string[] {
    const blocks = this.snapshot?.blocks;
    if (blocks === undefined || blocks.length < 3) return [];
    const deferred: string[] = [];
    for (let i = 0; i < blocks.length; i++) {
      const id = blocks[i].info.id;
      if (this.visibleBlocks.has(id) ||
          (i > 0 && this.visibleBlocks.has(blocks[i - 1].info.id)) ||
          (i + 1 < blocks.length && this.visibleBlocks.has(blocks[i + 1].info.id))) continue;
      if (this.hiddenBlocks.has(id) || this.visibleBlocks.size > 0) deferred.push(id);
    }
    return deferred;
  }

  private blockVisibility: (state: HostedPlaybackState, visible: boolean) => void =
    (state: HostedPlaybackState, visible: boolean): void => {
      const id = state.block.info.id;
      if (!this.visible || this.hostedFrames.get(id) !== state) return;
      if (visible) {
        this.hiddenBlocks.delete(id); this.visibleBlocks.add(id);
        this.restoreVisibleBlocks();
      } else {
        this.visibleBlocks.delete(id); this.hiddenBlocks.add(id);
      }
    };

  private restoreVisibleBlocks(): void {
    const snapshot = this.snapshot;
    if (!this.visible || snapshot === null) return;
    const deferred = new Set<string>(this.deferredBlocks());
    for (let i = 0; i < snapshot.blocks.length; i++) {
      const block = snapshot.blocks[i];
      if (block.body === null && !deferred.has(block.info.id)) this.restoreBlock(snapshot, i);
    }
  }

  private async restoreBlock(snapshot: MarklinePaintSnapshot, index: number): Promise<void> {
    try {
      const next = await snapshot.materialize(index);
      if (next !== null && this.visible && this.snapshot === snapshot) this.hostedState(next).publish(next);
    } catch (error) {
      if (this.visible && this.snapshot === snapshot) this.onError(error as Error);
    }
  }

  private hostedState(block: MarklineBlockPaint): HostedPlaybackState {
    let state = this.hostedFrames.get(block.info.id);
    if (state === undefined) { state = new HostedPlaybackState(block); this.hostedFrames.set(block.info.id, state); }

    return state;
  }

  private publishPlayback(): void {
    this.playbackFrame = this.playbackEnabled ? this.playback.frame : null;
    this.displayHeight = this.playbackEnabled ? this.playback.height : (this.snapshot?.height ?? 0);
    // This runs in the frame callback, outside child parameter evaluation. Reading
    // the global frame here must not subscribe every hosted component to it.
    for (const block of this.snapshot?.blocks ?? []) {
      const info = block.info; const state = this.hostedState(block);
      state.publish(block);
      const bounds = new Float64Array([info.frame[0], info.frame[1], Math.max(info.frame[2], info.contentWidth), info.frame[3]]);
      // Images and custom views also use reveal state for interaction.
      state.frame = hostedPlaybackFrame(this.playbackFrame, info.id, bounds, state.frame,
        block.images.length === 0 && block.customElements.length === 0);
    }

    this.frameDirty = true;
  }

  private requestFrame(): void {
    if (!this.visible || !this.windowActive || !this.inViewport || this.postedFrame ||
        (!this.selectionEdge.running && (!this.playbackEnabled || (!this.playback.running && !this.frameDirty)))) return;
    this.postedFrame = true;
    try { this.getUIContext().postFrameCallback(this.frameCallback); }
    catch (error) { this.postedFrame = false; this.onError(error as Error); }
  }

  private advanceFrame(time: number): void {
    this.postedFrame = false;
    if (!this.visible || !this.windowActive || !this.inViewport) { this.selectionEdge.stop(); return; }
    if (this.selectionDragging && this.selectionEdge.running) {
      try {
        const point = this.selectionEdge.step(time);
        if (point !== null) this.resolveSelectionPoint(point[0], point[1], this.selectionHandle === 0 ? SelectionMode.Word : SelectionMode.Grapheme);
      } catch (error) { this.selectionEdge.stop(); this.onError(error as Error); }
    }
    if (!this.playbackEnabled) { this.requestFrame(); return; }
    const viewports = this.playbackViewports();
    if (this.playback.step(time, viewports)) this.publishPlayback();
    if (this.playbackFrame?.complete && this.pendingSnapshot !== null) {
      const next = this.pendingSnapshot; const input = this.pendingDocument;
      this.pendingSnapshot = null; this.pendingDocument = null;
      this.replaceSnapshot(next, input, true);
    }
    if (this.frameDirty && this.playbackFrame !== null) {
      this.frameDirty = false;
      this.onPlaybackChanged(this.playbackFrame, this.displayHeight);
      if (!this.completionNotified && this.playbackFinal && this.playbackFrame.complete &&
          this.pendingSnapshot === null && this.preparing === 0 && this.snapshotDocument === this.document) {
        this.completionNotified = true; this.onPlaybackComplete();
      }
    }
    this.updateBuildDemand(); this.requestFrame();
  }

  private replaceSnapshot(snapshot: MarklinePaintSnapshot, input: MarklineDocument | null, immediate: boolean = false): void {

    const previous = this.snapshot;
    const append: boolean = previous !== null && snapshot.source.sourceExtends(previous.source);
    if (!append) this.buildBudget = new PlaybackBuildBudget();
    // Pending-playback wait and resource relayout are not stream preparation.
    if (!immediate) this.buildBudget.observePreparation(streamPreparationSeconds(snapshot.source));
    if (this.playbackEnabled && append && !immediate && this.playbackFrame !== null && !this.playbackFrame.complete) {
      this.pendingSnapshot?.dispose(); this.pendingSnapshot = snapshot; this.pendingDocument = input; return;
    }
    if (!append) { this.visibleBlocks.clear(); this.hiddenBlocks.clear(); this.completionNotified = false; this.blockOffsets.clear(); this.hostedFrames.clear(); this.hostedGeneration++; }
    this.clearSelection(); this.selection.bind(snapshot.source);
    if (this.playbackEnabled) this.playback.bind(snapshot.source, snapshot.height); else this.playback.clear();
    const blockIds = new Set<string>(snapshot.blocks.map((block: MarklineBlockPaint): string => block.info.id));
    this.hostedFrames.forEach((_state: HostedPlaybackState, id: string): void => {
      if (!blockIds.has(id)) {
        this.hostedFrames.delete(id); this.visibleBlocks.delete(id); this.hiddenBlocks.delete(id);
      }
    });
    // Mutate only after the pending-playback gate has accepted this snapshot.
    this.mainReading.update(snapshot.mainReadingNodes);
    this.snapshot = snapshot; this.snapshotDocument = input; this.publishPlayback(); previous?.dispose();
    this.restoreVisibleBlocks();
    this.refreshSummary(); this.search(); this.syncPlayback();
    if (this.resourcesDirty) this.rebuildResources();
  }

  private imageSize(info: DocumentImage, width: number, height: number): void {
    const snapshot = this.snapshot;
    if (!this.visible || snapshot === null) return;
    const index = snapshot.images.findIndex((current: DocumentImage) =>
      current.url === info.url && current.sourceStart === info.sourceStart);
    if (index >= 0 && snapshot.source.publishImageSize(index, width, height)) {
      this.resourcesDirty = true; this.rebuildResources();
    }
  }

  private async rebuildResources(): Promise<void> {
    const current = this.snapshot;
    if (!this.visible || current === null || this.preparing > 0 || this.resourceRebuilding ||
      !this.resourcesDirty || this.snapshotDocument !== this.document) return;
    this.resourcesDirty = false; this.resourceRebuilding = true;
    const generation = this.generation;
    let rebuilt: MarklineDocument | null = null;
    try {
      rebuilt = await current.source.rebuildResources();
      if (!this.visible || generation !== this.generation || current !== this.snapshot) return;
      const next = await rebuilt.preparePaint(0xff1f2937, this.playbackEnabled, current, this.deferredBlocks());
      if (!this.visible || generation !== this.generation || current !== this.snapshot) { next.dispose(); return; }
      this.replaceSnapshot(next, this.snapshotDocument, true);
    } catch (error) {
      if (this.visible && generation === this.generation) this.onError(error as Error);
    } finally {
      rebuilt?.dispose(); this.resourceRebuilding = false;
      if (this.resourcesDirty) this.rebuildResources();
    }
  }

  private async search(): Promise<void> {
    const generation = ++this.searchGeneration;
    const snapshot = this.snapshot;
    // Keep the empty input stable across stream publications.
    if (this.searchMatches.length > 0) this.searchMatches = [];
    if (!this.visible || snapshot === null || this.snapshotDocument !== this.document) return;
    try {
      const matches = this.searchQuery.length === 0 ? await Promise.resolve<SearchMatch[]>([]) :
        await snapshot.source.findText(this.searchQuery, this.searchCaseSensitive);
      if (!this.visible || generation !== this.searchGeneration || snapshot !== this.snapshot ||
          this.snapshotDocument !== this.document) return;
      if (matches.length > 0) this.searchMatches = matches;
      this.onSearchResults(matches);
    } catch (error) {
      if (this.visible && generation === this.searchGeneration) this.onError(error as Error);
    }
  }

  private async prepare(): Promise<void> {
    if (!this.visible) return;
    if (this.playbackEnabled || this.selectionEnabled) this.startEnvironment(); else this.stopEnvironment();
    if (!this.playbackEnabled) { this.playback.clear(); this.playbackFrame = null; }
    this.clearSelection(); this.selection.bind(null);
    if (!this.playbackFinal || !this.playbackEnabled) this.completionNotified = false;
    this.pendingSnapshot?.dispose(); this.pendingSnapshot = null; this.pendingDocument = null;
    this.searchGeneration++;
    const generation = ++this.generation;
    const document = this.document;
    if (document === null) {
      this.visibleBlocks.clear(); this.hiddenBlocks.clear();
      this.playback.clear(); this.playbackFrame = null; this.hostedFrames.clear(); this.mainReading.update([]); this.snapshot?.dispose(); this.snapshot = null; this.snapshotDocument = null; return;
    }
    this.preparing++; this.updateBuildDemand();
    const mountStarted = Date.now();
    try {
      const snapshot = await document.preparePaint(0xff1f2937, this.playbackEnabled, this.snapshot, this.deferredBlocks());
      if (this.visible && generation === this.generation) {
        this.replaceSnapshot(snapshot, document);
        this.buildBudget.observeMount((Date.now() - mountStarted) / 1000);
      } else { snapshot.dispose(); }
    } catch (error) {
      if (this.visible && generation === this.generation) this.onError(error as Error);
    } finally {
      this.preparing--; this.updateBuildDemand(); if (this.resourcesDirty) this.rebuildResources();
      this.frameDirty = true; this.requestFrame();
    }
  }

  private clearSelection(): void {
    this.selectionEdge.stop();
    this.selection.clear(); this.selectionMenuVisible = false; this.selectionValue = null;
    this.selectionAnchor = null; this.selectionMoveOrigin = null; this.selectionMoveViewport = null; this.selectionDragging = false; this.selectionHandle = 0;
  }

  private selectionSettingChanged(): void {
    if (!this.selectionEnabled) this.clearSelection();
    if (this.visible && (this.selectionEnabled || this.playbackEnabled)) this.startEnvironment();
    else this.stopEnvironment();
  }

  private beginSelection(event: GestureEvent): void {
    if (!this.selectionEnabled || this.revealing() || this.summaryCollapsed() || this.snapshot === null || event.fingerList.length === 0) return;
    const finger: FingerInfo = event.fingerList[0];
    const point = selectionContentPoint(finger.localX, finger.localY, this.snapshot.blocks, this.blockOffsets);
    if (point === null) return;
    this.clearSelection(); this.selectionPressRecognized = true; this.selectionDragging = true; this.selectionAnchor = point;
    this.selectionMenuX = finger.localX; this.selectionMenuY = finger.localY;
    this.selection.resolve(point[0], point[1], point[0], point[1]);
  }

  private moveSelection(event: GestureEvent): void {
    if (!this.selectionDragging || this.selectionAnchor === null || this.snapshot === null || event.fingerList.length === 0) return;
    const finger: FingerInfo = event.fingerList[0];
    this.resolveSelectionPoint(finger.localX, finger.localY, SelectionMode.Word);
    this.selectionEdge.update(this.selectionScrollHost, finger.localX, finger.localY, this.snapshot.height); this.requestFrame();
  }

  private resolveSelectionPoint(x: number, y: number, mode: SelectionMode): void {
    if (this.selectionAnchor === null || this.snapshot === null) return;
    const point = selectionContentPoint(x, y, this.snapshot.blocks, this.blockOffsets, true);
    if (point === null) return;
    this.selectionMenuX = x; this.selectionMenuY = y;
    this.selection.resolve(this.selectionAnchor[0], this.selectionAnchor[1], point[0], point[1], mode, true);
  }

  private endSelectionDrag(): void {
    this.selectionEdge.stop();
    this.selectionDragging = false; this.selectionHandle = 0; this.selectionMoveOrigin = null; this.selectionMoveViewport = null;
    this.selectionMenuVisible = this.selectionValue !== null;
  }

  private beginHandleDrag(start: boolean): void {
    const value = this.selectionValue;
    if (value === null || this.snapshot === null) return;
    const moving = selectionCaretFrame(start ? value.start : value.end, this.snapshot.blocks, this.blockOffsets);
    if (moving === null) return;
    const fixed: SelectionPosition = start ? value.end : value.start;
    this.selectionAnchor = new Float64Array([fixed.frame[0] + fixed.frame[2] / 2, fixed.frame[1] + fixed.frame[3] / 2]);
    this.selectionMoveOrigin = new Float64Array([moving[0] + moving[2] / 2, moving[1] + moving[3] / 2]);
    const viewport = this.selectionScrollHost?.viewport();
    this.selectionMoveViewport = viewport !== undefined && viewport.length === 4 ? viewport.slice() : null;
    this.selectionPressRecognized = true; this.selectionDragging = true; this.selectionHandle = start ? 1 : 2; this.selectionMenuVisible = false;
  }

  private moveHandle(x: number, y: number): void {
    if (this.selectionMoveOrigin === null || this.snapshot === null) return;
    const currentViewport = this.selectionScrollHost?.viewport();
    const shifted: boolean = currentViewport !== undefined && currentViewport.length === 4 && this.selectionMoveViewport !== null && this.selectionMoveViewport.length === 4;
    const pointX: number = this.selectionMoveOrigin[0] + x + (shifted ? currentViewport![0] - this.selectionMoveViewport![0] : 0);
    const pointY: number = this.selectionMoveOrigin[1] + y + (shifted ? currentViewport![1] - this.selectionMoveViewport![1] : 0);
    this.resolveSelectionPoint(pointX, pointY, SelectionMode.Grapheme);
    this.selectionEdge.update(this.selectionScrollHost, pointX, pointY, this.snapshot.height); this.requestFrame();
  }

  private handleFrame(start: boolean): Float64Array | null {
    const value = this.selectionValue;
    if (value === null || this.snapshot === null) return null;
    const swapped: boolean = this.selectionHandle === 1 ? !value.backward : this.selectionHandle === 2 && value.backward;
    return selectionCaretFrame(start !== swapped ? value.start : value.end, this.snapshot.blocks, this.blockOffsets);
  }

  private selectionActionCallback(): (identifier: string) => void {
    const revision = this.selection.actionRevision;
    return (identifier: string): void => {
      if (!this.visible || !this.selectionEnabled || this.selectionDragging || this.revealing() || this.summaryCollapsed()) return;
      try {
        this.selection.invokeAction(identifier, this.selectionActions, revision, (id: string, text: string): void => {
          this.clearSelection(); this.onSelectionAction(id, text);
        });
      } catch (error) { this.onError(error as Error); }
    };
  }

  private async copySelection(): Promise<void> {
    const text: string | undefined = this.selectionValue?.text;
    if (text === undefined) return;
    this.clearSelection();
    try { await pasteboard.getSystemPasteboard().setData(pasteboard.createData(pasteboard.MIMETYPE_TEXT_PLAIN, text)); }
    catch (error) { if (this.visible) this.onError(error as Error); }
  }

  private selectionKey(event: KeyEvent): void {
    if (!this.selectionEnabled || this.revealing() || this.summaryCollapsed() || this.snapshot === null || event.type !== KeyType.Down) return;
    if (event.keyCode === KeyCode.KEYCODE_ESCAPE && this.selectionValue !== null) {
      this.clearSelection(); event.stopPropagation(); return;
    }
    try {
      if (event.getModifierKeyState === undefined || !event.getModifierKeyState(['ctrl']) ||
        event.getModifierKeyState(['alt']) || event.getModifierKeyState(['shift'])) return;
    } catch (error) { this.onError(error as Error); return; }
    if (event.keyCode === KeyCode.KEYCODE_A) {
      this.selectAll(); event.stopPropagation();
    } else if (event.keyCode === KeyCode.KEYCODE_C && this.selectionValue !== null) {
      this.copySelection(); event.stopPropagation();
    }
  }

  private selectAllText(): Promise<boolean> {
    if (!this.visible || !this.selectionEnabled || this.revealing() || this.summaryCollapsed() ||
      this.snapshot === null || this.preparing !== 0 || this.pendingSnapshot !== null ||
      this.snapshotDocument !== this.document) return Promise.resolve(false);
    this.clearSelection(); this.selectionMenuVisible = false;
    return this.selection.selectAllText();
  }

  private selectAll(): void {
    this.selectionMenuVisible = false; this.selection.resolve(0, 0, 0, 0, SelectionMode.All);
  }

  private activatePoint(x: number, y: number, origin: EventOrigin, readingNode: number = -1): void {
    if (this.revealing() || this.summaryCollapsed()) return;
    if (this.selectionValue !== null) { this.clearSelection(); return; }
    const snapshot = this.snapshot;
    if (snapshot === null || this.snapshotDocument !== this.document) return;
    let event: MarklineActivation | null = null;
    try {
      event = readingNode >= 0 ? snapshot.source.activationForReadingNode(readingNode) : snapshot.source.activationAt(x, y, origin);
      if (event === null) return;
      const disposition: EventDisposition = this.onActivate(event.info);
      if (!this.visible || this.snapshot !== snapshot || this.snapshotDocument !== this.document) return;
      const decision: ActionDecision = snapshot.source.completeActivation(event, disposition);
      if (decision.shouldExecute) {
        if (this.onDefaultAction !== undefined) this.onDefaultAction(event.info, decision);
        else if (event.info.kind === ActivationKind.Link) this.onLink({url: event.info.url, label: event.info.label});
      }
    } catch (error) { if (this.visible) this.onError(error as Error); }
    finally { event?.dispose(); }
  }

  @Monitor('document', 'playbackEnabled')
  private prepareInputsChanged(): void { this.prepare(); }

  @Monitor('summaryLineLimit')
  private refreshSummaryInputsChanged(): void { this.refreshSummary(); }

  @Monitor('summaryExpanded')
  private summaryPresentationChangedInputsChanged(): void { this.summaryPresentationChanged(); }

  @Monitor('searchQuery', 'searchCaseSensitive')
  private searchInputsChanged(): void { this.search(); }

  @Monitor('playbackPaused', 'playbackRate')
  private syncPlaybackInputsChanged(): void { this.syncPlayback(); }

  @Monitor('playbackFinal')
  private playbackCompletionChangedInputsChanged(): void { this.playbackCompletionChanged(); }

  @Monitor('selectionEnabled')
  private selectionSettingChangedInputsChanged(): void { this.selectionSettingChanged(); }

  build() {
    if (this.snapshot !== null && (!this.playbackEnabled || this.snapshot.playbackPrepared) &&
      (this.playbackEnabled || this.summaryLineLimit <= 0 || this.summary !== null)) {
      Column() {
      Stack({ alignContent: Alignment.TopStart }) {
      Stack({ alignContent: Alignment.TopStart }) {
        MarklineLayer({ data: this.snapshot.main, layerWidth: this.snapshot.width,
          layerHeight: this.snapshot.height, revealEnabled: this.revealing(), revealClips: this.playbackFrame?.clips ?? new Float64Array(), onError: this.onError })
        MarklineReadingOverlay({ groups: this.mainReading.groups, hidden: this.revealing(),
          onActivate: this.hostedReadingActivated })
        ForEach(this.snapshot!.mainCustomElements,(info:CustomElementHost)=> {
          MarklineCustomElementHost({info:info,revealEnabled:this.revealing(),revealClips:this.playbackFrame?.clips??new Float64Array()})
        },(info:CustomElementHost):string=>info.request.identifier)
        ForEach(this.snapshot!.mainImages, (info: DocumentImage) => {
          MarklineImage({ info: info, imageSource: this.imageSource, onError: this.onError,
            onActivate: (origin: EventOrigin): void => this.activatePoint(info.frame[0] + info.frame[2] / 2, info.frame[1] + info.frame[3] / 2, origin),
            semanticsProvidedByParent: hasImageReadingLabel(this.snapshot!.readingNodes, info),
            revealEnabled: this.revealing(), revealClips: this.playbackFrame?.clips ?? new Float64Array(),
            onSize: (image: DocumentImage, width: number, height: number): void => this.imageSize(image, width, height) })
            .position({ x: info.frame[0], y: info.frame[1] })
        }, (info: DocumentImage) => info.sourceStart.toString() + ':' + info.url)
        if (hasSearchHighlights(this.searchMatches, '')) {
          MarklineSearchHighlights({ matches: this.searchMatches,
            layerWidth: this.snapshot.width, layerHeight: this.snapshot.height,
            activeMatch: this.activeSearchMatch, color: this.searchHighlight, activeColor: this.activeSearchHighlight,
            revealActiveMatch: this.revealActiveSearchMatch,
            onReveal: (fragment: TextFragment): void => this.onRevealSearchMatch(new Float64Array(fragment.frame)) })
            .hitTestBehavior(HitTestMode.None)
        }
        if (this.selectionValue !== null) {
          MarklineSearchHighlights({ matches: [this.selectionValue!], color: this.selectionColor,
            layerWidth: this.snapshot.width, layerHeight: this.snapshot.height }).hitTestBehavior(HitTestMode.None)
        }
        ForEach(this.snapshot.blocks, (block: MarklineBlockPaint) => {
          MarklineHostedBlock({ playbackState: this.hostedState(block), selection: this.selectionValue, selectionColor: this.selectionColor,
            onOffset: this.hostedOffsetChanged, onVisibility: this.blockVisibility,
            onActivateReadingNode: this.hostedReadingActivated, onActivate: this.hostedActivated,
            searchMatches: this.searchMatches, activeSearchMatch: this.activeSearchMatch,
            revealActiveSearchMatch: this.revealActiveSearchMatch, onRevealSearchMatch: this.onRevealSearchMatch,
            searchHighlight: this.searchHighlight, activeSearchHighlight: this.activeSearchHighlight,
            imageSource: this.imageSource,
            onImageSize: this.hostedImageSized,
            onError: this.onError })
        }, (block: MarklineBlockPaint): string => this.hostedGeneration.toString() + ':' + block.info.id)
      }.width(this.snapshot.width).height(this.visibleHeight()).clip(true)
        // The outer group reads the revealed text. Keep all descendants
        // hidden even when an earlier block no longer needs a drawing clip.
        .accessibilityLevel(this.revealing() || this.summaryCollapsed() ? 'no-hide-descendants' : 'auto')
      if (this.selectionValue !== null) {
        MarklineSelectionOverlay({ startFrame: this.handleFrame(true), endFrame: this.handleFrame(false),
          layerWidth: this.snapshot.width, layerHeight: this.visibleHeight(), color: this.selectionColor | 0xff000000,
          anchorX: this.selectionMenuX, anchorY: this.selectionMenuY, menuVisible: this.selectionMenuVisible,
          onMenuDismiss: (): void => { this.selectionMenuVisible = false; },
          onCopy: (): void => { this.copySelection(); }, onSelectAll: (): void => this.selectAll(),
          onCancel: (): void => this.clearSelection(), actions: this.selectionActions, onAction: this.selectionActionCallback(),
          onHandleStart: (start: boolean): void => this.beginHandleDrag(start),
          onHandleMove: (x: number, y: number): void => this.moveHandle(x, y), onHandleEnd: (): void => this.endSelectionDrag() })
      }
      }.width(this.snapshot.width).height(this.visibleHeight()).clip(false)
        .focusable(this.selectionEnabled && !this.revealing() && !this.summaryCollapsed())
        .focusOnTouch(true)
        .onKeyEvent((event: KeyEvent): void => this.selectionKey(event))
        .gesture(GestureGroup(GestureMode.Sequence,
          LongPressGesture({ duration: 500 }).tag('markline-selection').onAction((event: GestureEvent): void => this.beginSelection(event)),
          PanGesture().tag('markline-selection').onActionUpdate((event: GestureEvent): void => this.moveSelection(event))
            .onActionEnd((): void => this.endSelectionDrag()).onActionCancel((): void => this.endSelectionDrag()))
          .onCancel((): void => this.endSelectionDrag()))
        .onGestureJudgeBegin((info: GestureInfo, _event: BaseGestureEvent): GestureJudgeResult => {
          if (info.tag === 'markline-selection' && (!this.selectionEnabled || this.revealing() || this.summaryCollapsed())) return GestureJudgeResult.REJECT;
          return GestureJudgeResult.CONTINUE;
        })
        .onTouch((event: TouchEvent): void => {
          if (event.type === TouchType.Down) this.selectionPressRecognized = false;
          if (event.type === TouchType.Up || event.type === TouchType.Cancel) this.endSelectionDrag();
        })
        .accessibilityGroup(this.revealing() || this.summaryCollapsed())
        .accessibilityText(this.summaryCollapsed() ? (this.summary?.text ?? '') : (this.revealing() ? (this.playbackFrame?.text ?? '') : ''))
        .hitTestBehavior(this.revealing() || this.summaryCollapsed() ? HitTestMode.None : HitTestMode.Default)
        // Crossing below 100% can report false even while the tail is visible.
        .onVisibleAreaChange([0, 1], (_increasing: boolean, ratio: number): void => {
          this.inViewport = ratio > 0 || (this.playbackEnabled && this.visibleHeight() === 0);
          if (!this.inViewport) this.selectionMenuVisible = false;
          this.syncPlayback();
        })
        .onClick((event: ClickEvent): void => {
          // ArkUI also emits click after a recognized long press. Consume only
          // that pointer sequence; a fresh touch still dismisses the selection.
          if (this.selectionPressRecognized) { this.selectionPressRecognized = false; return; }
          if (this.revealing() || this.summaryCollapsed()) return;
          if (this.selectionValue !== null) { this.clearSelection(); return; }
          this.activatePoint(event.x, event.y, EventOrigin.Touch);
        })
      if (!this.playbackEnabled && this.summaryLineLimit > 0 && this.summary?.truncated === true) {
        Button(this.summaryCollapsed() ? this.summaryExpandLabel : this.summaryCollapseLabel)
          .width(this.snapshot.width).height(44)
          .onClick((): void => {
            this.expandedSummary = !this.expandedSummary;
            this.clearSelection(); this.onSummaryExpandedChanged(this.expandedSummary);
          })
      }
      }.alignItems(HorizontalAlign.Start)
    }
  }
}

@ComponentV2
struct MarklineHostedBlock {
  @Require @Param playbackState: HostedPlaybackState;
  @Event onVisibility: (state: HostedPlaybackState, visible: boolean) => void =
    (_state: HostedPlaybackState, _visible: boolean): void => {};
  @Param selection: DocumentSelection | null = null;
  @Param selectionColor: number = 0x663399ff;
  @Event onOffset: (id: string, offset: number) => void = (_id: string, _offset: number): void => {};
  @Param searchMatches: SearchMatch[] = [];
  @Param activeSearchMatch: number = -1;
  @Param revealActiveSearchMatch: boolean = false;
  @Event onRevealSearchMatch: (frame: Float64Array) => void = (_frame: Float64Array): void => {};
  @Param searchHighlight: number = 0x66ffd54f;
  @Param activeSearchHighlight: number = 0x99ff9800;
  @Event onActivate: (x: number, y: number, origin: EventOrigin) => void = (): void => {};
  @Event onActivateReadingNode: (identifier: number) => void = (): void => {};
  @Param imageSource: (info: DocumentImage) => ResourceStr = (info: DocumentImage): ResourceStr => info.url;
  @Event onImageSize: (info: DocumentImage, width: number, height: number) => void = (): void => {};
  @Local private offsetX: number = 0;
  private scroller: Scroller = new Scroller();
  @Event onError: (error: Error) => void = (error: Error): void => { throw error; };

  // ForEach retains keyed children: read every new publication through the
  // stable observed holder rather than the builder's first captured block.
  private get block(): MarklineBlockPaint { return this.playbackState.block; }
  private get readingNodes(): ReadingNode[] { return this.block.readingNodes; }
  private get images(): DocumentImage[] { return this.block.images; }

  private revealing(): boolean { return this.playbackState.frame !== null; }
  private chromeClips(): Float64Array {
    const frame = this.playbackState.frame;
    return frame?.chromeClips ?? new Float64Array();
  }

  private reveal(fragment: TextFragment): void {
    const info = this.block.info;
    const next = searchRevealOffset(info.frame, fragment.frame, info.contentWidth, this.scroller.currentOffset().xOffset, info.pinnedWidth);
    this.scroller.scrollTo({ xOffset: next, yOffset: 0, animation: false });
    const visible = searchVisibleFrame(info.frame, fragment.frame, next, info.pinnedWidth, info.headerHeight);
    if (visible[2] > 0 && visible[3] > 0) this.onRevealSearchMatch(visible);
  }

  build() {
    Stack({ alignContent: Alignment.TopStart }) {
      // A fixed Canvas consumes scroll offsets, so clipping/gutters remain in
      // viewport coordinates instead of moving with the scrollable content.
      if (this.block.bodyBackground !== null) {
        MarklineLayer({ data: this.block.bodyBackground!, layerWidth: this.block.info.frame[2],
          layerHeight: this.block.info.frame[3], offsetX: this.offsetX,
          clipLeft: this.block.info.pinnedWidth, clipTop: this.block.info.headerHeight,
          revealEnabled: this.revealing(), revealClips: this.chromeClips(),
          originX: this.block.info.frame[0], originY: this.block.info.frame[1], onError: this.onError }).hitTestBehavior(HitTestMode.None)
      }
      if (this.block.body !== null) {
        MarklineLayer({ data: this.block.body!, layerWidth: this.block.info.frame[2],
          layerHeight: this.block.info.frame[3], offsetX: this.offsetX,
          clipLeft: this.block.info.pinnedWidth, clipTop: this.block.info.headerHeight,
          revealEnabled: this.revealing(), revealClips: this.playbackState.frame?.clips ?? new Float64Array(),
          originX: this.block.info.frame[0], originY: this.block.info.frame[1], onError: this.onError }).hitTestBehavior(HitTestMode.None)
      }
      Scroll(this.scroller) {
        Stack({ alignContent: Alignment.TopStart }) {
          ForEach(this.block.customElements,(info:CustomElementHost)=> {
            MarklineCustomElementHost({info:info,originX:this.block.info.frame[0],originY:this.block.info.frame[1],revealEnabled:this.revealing(),revealClips:this.playbackState.frame?.clips??new Float64Array()})
          },(info:CustomElementHost):string=>info.request.identifier)
          ForEach(this.images, (info: DocumentImage) => {
            MarklineImage({ info: info, imageSource: this.imageSource, onSize: this.onImageSize, onError: this.onError,
              onActivate: (origin: EventOrigin): void => this.onActivate(info.frame[0] + info.frame[2] / 2, info.frame[1] + info.frame[3] / 2, origin),
              revealEnabled: this.revealing(), revealClips: this.playbackState.frame?.clips ?? new Float64Array(),
              semanticsProvidedByParent: hasImageReadingLabel(this.readingNodes, info) })
              .position({ x: info.frame[0] - this.block.info.frame[0], y: info.frame[1] - this.block.info.frame[1] })
          }, (info: DocumentImage) => info.sourceStart.toString() + ':' + info.url)
          MarklineReadingOverlay({ groups: this.playbackState.reading.groups, hidden: this.revealing(),
            originX: this.block.info.frame[0], originY: this.block.info.frame[1],
            onActivate: this.onActivateReadingNode })
        }.width(Math.max(this.block.info.contentWidth, this.block.info.frame[2]))
          .height(this.block.info.frame[3])
          .onClick((event: ClickEvent): void => {
            this.onActivate(event.x + this.block.info.frame[0], event.y + this.block.info.frame[1], EventOrigin.Touch);
          })
      }.scrollable(ScrollDirection.Horizontal).scrollBar(BarState.Off)
        .width(this.block.info.frame[2]).height(this.block.info.frame[3])
        .onDidScroll((): void => { this.offsetX = this.scroller.currentOffset().xOffset; this.onOffset(this.block.info.id, this.offsetX); })
      if (hasSearchHighlights(this.searchMatches, this.block.info.id)) {
        MarklineSearchHighlights({ matches: this.searchMatches, block: this.block.info.id,
          layerWidth: this.block.info.frame[2], layerHeight: this.block.info.frame[3],
          originX: this.block.info.frame[0], originY: this.block.info.frame[1], offsetX: this.offsetX,
          clipLeft: this.block.info.pinnedWidth, clipTop: this.block.info.headerHeight,
          activeMatch: this.activeSearchMatch, color: this.searchHighlight, activeColor: this.activeSearchHighlight,
          revealActiveMatch: this.revealActiveSearchMatch,
          onReveal: (fragment: TextFragment): void => this.reveal(fragment) })
          .hitTestBehavior(HitTestMode.None)
      }
      if (this.selection !== null) {
        MarklineSearchHighlights({ matches: [this.selection!], block: this.block.info.id, color: this.selectionColor,
          layerWidth: this.block.info.frame[2], layerHeight: this.block.info.frame[3],
          originX: this.block.info.frame[0], originY: this.block.info.frame[1], offsetX: this.offsetX,
          clipLeft: this.block.info.pinnedWidth, clipTop: this.block.info.headerHeight }).hitTestBehavior(HitTestMode.None)
      }
      if (this.block.info.pinnedWidth > 0 && this.block.pinned !== null) {
        if (this.block.pinnedBackground !== null) {
          MarklineLayer({ data: this.block.pinnedBackground!, layerWidth: this.block.info.pinnedWidth,
            layerHeight: this.block.info.frame[3], clipTop: this.block.info.headerHeight,
            revealEnabled: this.revealing(), revealClips: this.chromeClips(),
            originX: this.block.info.frame[0], originY: this.block.info.frame[1], onError: this.onError }).hitTestBehavior(HitTestMode.None)
        }
        MarklineLayer({ data: this.block.pinned!, layerWidth: this.block.info.pinnedWidth,
          layerHeight: this.block.info.frame[3], clipTop: this.block.info.headerHeight,
          revealEnabled: this.revealing(), revealClips: this.playbackState.frame?.clips ?? new Float64Array(),
          originX: this.block.info.frame[0], originY: this.block.info.frame[1], onError: this.onError }).hitTestBehavior(HitTestMode.None)
      }
      if (this.block.info.headerHeight > 0) {
        Row() {
          if (this.block.info.showLanguage) { Text(this.block.info.language).fontSize(12) }
          Blank()
          if (this.block.info.showCopy) {
            Button('Copy').fontSize(12).onClick(async (): Promise<void> => {
              try {
                await pasteboard.getSystemPasteboard().setData(
                  pasteboard.createData(pasteboard.MIMETYPE_TEXT_PLAIN, this.block.info.code));
              } catch (error) { this.onError(error as Error); }
            })
          }
        }.padding({ left: 8, right: 8 }).width(this.block.info.frame[2])
          .height(this.block.info.headerHeight).backgroundColor('#f3f4f6')
      }
    }.width(this.block.info.frame[2]).height(this.block.info.frame[3]).clip(true)
      .position({ x: this.block.info.frame[0], y: this.block.info.frame[1] })
      .onVisibleAreaChange([0, 1], (_increasing: boolean, ratio: number): void => {
        this.onVisibility(this.playbackState, ratio > 0);
      })
      .accessibilityLevel(this.revealing() ? 'no-hide-descendants' : 'auto')
  }
}

// Hide the whole subtree during reveal. A cursor tick must not invalidate the
// props of every reading node. The containing Stack has explicit dimensions.
@ComponentV2
struct MarklineReadingOverlay {
  @Require @Param groups: ReadingGroup[];
  @Param hidden: boolean = false;
  @Param originX: number = 0;
  @Param originY: number = 0;
  @Event onActivate: (identifier: number) => void = (): void => {};
  private activate: (identifier: number) => void = (identifier: number): void => {
    if (!this.hidden) this.onActivate(identifier);
  };

  build() {
    if (this.groups.length > 0) {
      Stack({ alignContent: Alignment.TopStart }) {
        ForEach(this.groups, (group: ReadingGroup) => {
          MarklineReadingGroup({ group: group, originX: this.originX, originY: this.originY, onActivate: this.activate })
        }, (group: ReadingGroup): string => group.key)
      }.width('100%').height('100%').hitTestBehavior(HitTestMode.None)
        .accessibilityLevel(this.hidden ? 'no-hide-descendants' : 'no')
    }
  }
}

@ComponentV2
struct MarklineReadingGroup {
  @Require @Param group: ReadingGroup;
  @Param originX: number = 0;
  @Param originY: number = 0;
  @Event onActivate: (identifier: number) => void = (): void => {};

  build() {
    ForEach(this.group.nodes, (node: ReadingNode) => {
      MarklineReadingNode({ node: node, originX: this.originX, originY: this.originY, onActivate: this.onActivate })
    }, (node: ReadingNode): string => readingKey(node))
  }
}

// Transparent semantic bounds share the published Canvas geometry. They live
// inside the same horizontal scroll content, so assistive focus follows it.
@ComponentV2
struct MarklineReadingNode {
  @Event onActivate: (identifier: number) => void = (): void => {};
  private actionable(): boolean { return this.node.role === 5 || this.node.role === 6 || this.node.role === 7; }
  private activate(): void {
    if (this.actionable()) this.onActivate(this.node.id);
  }
  private readingRole(): AccessibilityRoleType {
    if (this.node.role === 5) return AccessibilityRoleType.HYPERLINK;
    if (this.node.role === 6) return AccessibilityRoleType.IMAGE;
    return AccessibilityRoleType.TEXT;
  }
  @Require @Param node: ReadingNode;
  @Param originX: number = 0;
  @Param originY: number = 0;

  @Styles
  private readingBounds() {
    .width(Math.max(0, this.node.frame[2])).height(Math.max(0, this.node.frame[3]))
      .position({ x: this.node.frame[0] - this.originX, y: this.node.frame[1] - this.originY })
      .accessibilityLevel('yes').accessibilityText(this.node.label)
      .hitTestBehavior(HitTestMode.None)
      .onClick((): void => this.activate())
      .onAccessibilityActionIntercept((action: AccessibilityAction): AccessibilityActionInterceptResult => {
        if (action === AccessibilityAction.ACCESSIBILITY_CLICK && this.actionable()) {
          this.activate(); return AccessibilityActionInterceptResult.ACTION_INTERCEPT;
        }
        return AccessibilityActionInterceptResult.ACTION_CONTINUE;
      })
  }
  build() {
    if (this.node.role === 7) {
      Blank().readingBounds().accessibilityRole(AccessibilityRoleType.CHECKBOX).accessibilityChecked(this.node.checked)
    } else {
      Blank().readingBounds().accessibilityRole(this.readingRole())
    }
  }
}

@ComponentV2
struct MarklineLayer {
  @Require @Param data: MarklineNativePaint;
  @Require @Param layerWidth: number;
  @Require @Param layerHeight: number;
  @Param offsetX: number = 0;
  @Param clipLeft: number = 0;
  @Param clipTop: number = 0;
  @Param revealEnabled: boolean = false;
  @Param revealClips: Float64Array = new Float64Array();
  @Param originX: number = 0;
  @Param originY: number = 0;
  @Event onError: (error: Error) => void = (error: Error): void => { throw error; };
  private content: NodeContent = new NodeContent();
  private surface: MarklineNativeSurface | null = null;

  aboutToAppear(): void {
    try { this.surface = new MarklineNativeSurface(this.content); this.paintChanged(); }
    catch (error) { this.surface?.dispose(); this.surface = null; this.onError(error as Error); }
  }
  aboutToDisappear(): void { this.surface?.dispose(); this.surface = null; }
  private frame(): NativePaintFrame {
    return { width: this.layerWidth, height: this.layerHeight, density: this.getUIContext().vp2px(1),
      originX: this.originX, originY: this.originY, offsetX: this.offsetX,
      clipLeft: this.clipLeft, clipTop: this.clipTop, revealing: this.revealEnabled, clips: this.revealClips };
  }
  @Monitor('data')
  private paintChanged(): void {
    try { this.surface?.setPaint(this.data, this.frame()); }
    catch (error) { this.onError(error as Error); }
  }
  @Monitor('offsetX', 'revealEnabled', 'revealClips', 'layerWidth', 'layerHeight', 'originX', 'originY', 'clipLeft', 'clipTop')
  private frameChanged(): void {
    try { this.surface?.update(this.frame()); }
    catch (error) { this.onError(error as Error); }
  }
  build() {
    Stack() { ContentSlot(this.content) }.width(this.layerWidth).height(this.layerHeight)
      .hitTestBehavior(HitTestMode.None)
  }
}
