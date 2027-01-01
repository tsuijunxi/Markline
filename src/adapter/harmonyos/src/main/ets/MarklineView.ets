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
import { PlaybackState, PlaybackBuildBudget, HostedPlaybackFrame } from './PlaybackState';
import { DisplayFrameCallback } from './DisplayFrameCallback';
import { MarklineSelectionScrollHost, SelectionEdgeScroll } from './SelectionEdgeScroll';
import { MarklineDocument, MarklinePaintSnapshot, MarklineBlockPaint, ReadingNode, DocumentImage, LinkInfo, SearchMatch, TextFragment, PlaybackFrame, PlaybackViewport, DocumentSelection, DocumentSummary, MarklineActivation, ActivationInfo, ActionDecision, ActivationKind, EventOrigin, EventDisposition, SelectionPosition, SelectionMode, MarklineSelectionAction, streamPreparationSeconds } from './Markline';
import { AttributeUpdater, NodeContent } from '@kit.ArkUI';
import { MarklineNativePaint, MarklineNativeSurface, NativePaintFrame } from './NativeDrawing';
import native, { NativeHandle, PlaybackRegion, PlaybackTick, PlaybackChange } from 'libmarkline.so';
import { AttachmentContainer, BuiltChild, ChildContainer, ImageEvents } from './RenderChildren';
import { CustomElementHost, isViewportFormula } from './CustomElement';
import { MarklineSearchHighlights, hasSearchHighlights } from './MarklineSearchHighlights';
import { searchRevealOffset, searchVisibleFrame } from './SearchViewport';
import { SelectionState, selectionContentPoint, selectionCaretFrame } from './SelectionState';
import { MarklineSelectionOverlay } from './MarklineSelectionOverlay';

import { MarklineViewController, attachViewController, detachViewController } from './MarklineViewController';
import { MarklineSelectionController, SelectionControllerBinding, attachSelectionController, detachSelectionController } from './MarklineSelectionController';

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
  readonly attachments: AttachmentContainer = new AttachmentContainer();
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

// Publish paint to one stable slot, independently of ArkUI layout. The slot
// may mount after the first publication or remount when summary mode changes.
@ObservedV2
class BodyPresentation {
  @Trace ready: boolean = false;
  @Trace prepared: boolean = false;
  @Trace width: number = 0;
  @Trace height: number = 0;
  private paint: MarklineNativePaint | null = null;
  private surface: MarklineNativeSurface | null = null;
  private density: number = 1;
  private empty: Float64Array = new Float64Array();
  private playback: PlaybackState;
  constructor(playback: PlaybackState) { this.playback = playback; }

  attach(surface: MarklineNativeSurface, density: number): void {
    this.surface = surface; this.density = density;
    this.present();
  }
  detach(surface: MarklineNativeSurface): void {
    if (this.surface === surface) this.surface = null;
  }
  private present(): void {
    if (this.paint === null || this.surface === null) return;
    this.surface.setPaint(this.paint, { width: this.width, height: this.height, density: this.density,
      originX: 0, originY: 0, offsetX: 0, clipLeft: 0, clipTop: 0,
      playback: this.playback.handle, revealing: false, clips: this.empty });
  }
  publish(snapshot: MarklinePaintSnapshot): void {
    this.paint = snapshot.main;
    if (this.width !== snapshot.width) this.width = snapshot.width;
    if (this.height !== snapshot.height) this.height = snapshot.height;
    if (this.prepared !== snapshot.playbackPrepared) this.prepared = snapshot.playbackPrepared;
    this.ready = true;
    this.present();
  }
  clear(): void {
    this.paint = null; this.ready = false; this.prepared = false;
  }
}

@ComponentV2
struct MarklineBody {
  @Require @Param body: BodyPresentation;
  @Event onError: (error: Error) => void = (error: Error): void => { throw error; };
  private content: NodeContent = new NodeContent();
  private surface: MarklineNativeSurface | null = null;
  aboutToAppear(): void {
    try {
      this.surface = new MarklineNativeSurface(this.content, true);
      this.body.attach(this.surface, this.getUIContext().vp2px(1));
    } catch (error) { this.release(); this.onError(error as Error); }
  }
  private release(): void {
    if (this.surface === null) return;
    this.body.detach(this.surface);
    this.surface.dispose(); this.surface = null;
  }
  aboutToDisappear(): void { this.release(); }
  build() {
    Stack({ alignContent: Alignment.TopStart }) { ContentSlot(this.content) }.width(this.body.width)
      .hitTestBehavior(HitTestMode.None)
  }
}

// Playback changes interaction gates imperatively. Geometry comes from
// the native body root, except for an explicitly collapsed summary.
enum StackRole { Host, Content, Attachments }

class PlaybackStack extends AttributeUpdater<StackAttribute> {
  private role: StackRole;
  private revealing: boolean = false;
  private collapsed: boolean = false;
  private selectable: boolean = true;
  constructor(role: StackRole) { super(); this.role = role; }

  private gate(node: StackAttribute): void {
    const blocked = this.revealing || this.collapsed;
    if (this.role === StackRole.Host) {
      node.focusable(this.selectable && !blocked).accessibilityGroup(blocked)
        .hitTestBehavior(blocked ? HitTestMode.None : HitTestMode.Default);
    } else if (this.role === StackRole.Content) {
      node.accessibilityLevel(blocked ? 'no-hide-descendants' : 'auto');
    } else {
      node.hitTestBehavior(this.revealing ? HitTestMode.BLOCK_DESCENDANTS : HitTestMode.None);
    }
  }
  initializeModifier(node: StackAttribute): void {
    this.gate(node);
  }
  applyNormalAttribute(node: StackAttribute): void { this.initializeModifier(node); }
  publish(revealing: boolean, collapsed: boolean, selectable: boolean): void {
    if (this.revealing === revealing && this.collapsed === collapsed && this.selectable === selectable) return;
    this.revealing = revealing; this.collapsed = collapsed; this.selectable = selectable;
    const node = this.attribute;
    if (node !== undefined && node !== null) this.gate(node);
  }
}

// The host supplies a document laid out at the view's available vp width.
// Reference inputs preserve native resource identity and TypedArray buffers.
@ComponentV2
export struct MarklineView {
  // Native-owned resources must retain identity across publications.
  @Param document: MarklineDocument | null = null;
  // When a controller is supplied, it is the sole source of document and
  // finality. Both entry points use the same non-observed mount transaction.
  @Param controller: MarklineViewController | null = null;
  private boundController: MarklineViewController | null = null;
  private inputDocument: MarklineDocument | null = null;
  private inputFinal: boolean = true;
  private readonly receiveInput: () => void = (): void => this.mountInput(false);
  private snapshot: MarklinePaintSnapshot | null = null;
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
  @Event onPlaybackChanged: ((frame: PlaybackFrame, height: number) => void) | undefined = undefined;
  @Event onPlaybackComplete: () => void = (): void => {};

  private revealActive: boolean = false;
  private readonly hostStack: PlaybackStack = new PlaybackStack(StackRole.Host);
  private readonly contentStack: PlaybackStack = new PlaybackStack(StackRole.Content);
  private readonly attachmentStack: PlaybackStack = new PlaybackStack(StackRole.Attachments);
  @Local private revealText: string = '';
  private readonly attachments: AttachmentContainer = new AttachmentContainer();
  private mountedElements: CustomElementHost[] = [];
  private hasViewportFormulas: boolean = false;
  private formulaAreaKnown: boolean = false;
  private readonly formulaWindowChanged = (): void => this.refreshFormulaWindow();
  private formulaTop: number = -Infinity;
  private formulaBottom: number = Infinity;
  private formulaY: number = NaN;
  private readonly blockContainer: ChildContainer = new ChildContainer();
  private blockNodes: Map<string, BuiltChild<BlockInput>> = new Map<string, BuiltChild<BlockInput>>();
  private regionCount: number = 0;
  private blockTargets: HostedPlaybackState[] = [];
  private displayHeight: number = 0;
  // Connect this callback to stream.setBuildDemand; only changed values dispatch.
  @Event onBuildDemandChanged: ((needed: boolean) => void) | undefined = undefined;
  private lastBuildDemand: boolean | undefined = undefined;
  private buildBudget: PlaybackBuildBudget = new PlaybackBuildBudget();
  private playback: PlaybackState = new PlaybackState();
  private readonly body: BodyPresentation = new BodyPresentation(this.playback);
  private renderSession: NativeHandle | null = null;
  private pendingDocument: MarklineDocument | null = null;
  private preparationSeconds: number = -1;
  private selectionFramePosted: boolean = false;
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
  private selectionFrame: DisplayFrameCallback = new DisplayFrameCallback((time: number): void => this.advanceSelection(time));
  private accessibilityChanged: (enabled: boolean) => void = (enabled: boolean): void => {
    if (!this.visible || !this.accessibilityListening) return;
    this.accessibilityEnabled = enabled;
    if (enabled) this.syncReading();
    this.refreshFormulaWindow();
    this.syncPlayback();
    this.syncRevealText();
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
    this.visible = true; this.bindInput();
  }

  private bindInput(): void {
    if (!this.visible) return;
    if (this.boundController !== this.controller) {
      if (this.controller !== null) attachViewController(this.controller, this.receiveInput);
      if (this.boundController !== null) detachViewController(this.boundController, this.receiveInput);
      this.boundController = this.controller;
    }
    this.mountInput(true);
  }

  private mountInput(force: boolean): void {
    if (!this.visible) return;
    const controller = this.boundController;
    const next = controller === null ? this.document : controller.document;
    const last = controller === null ? this.playbackFinal : controller.playbackFinal;
    const changed = this.inputDocument !== next;
    const finalChanged = this.inputFinal !== last;
    this.inputDocument = next;
    this.inputFinal = last;
    if (changed || force) this.prepare();
    else if (finalChanged) {
      this.playbackCompletionChanged();
      if (last && this.snapshotDocument === next) this.syncReading();
    }
  }
  aboutToDisappear(): void {
    this.visible = false;
    this.formulaAreaKnown = false; this.formulaY = NaN;
    if (this.boundController !== null) detachViewController(this.boundController, this.receiveInput);
    this.boundController = null;
    this.inputDocument = null;
    if (this.selectionController !== null) detachSelectionController(this.selectionController, this.selectionBinding);
    this.updateBuildDemand(); this.generation++; this.searchGeneration++;
    this.clearSelection(); this.selection.bind(null);
    this.stopEnvironment(); this.clearPlayback();
    this.cancelPending();
    this.visibleBlocks.clear(); this.hiddenBlocks.clear();
    this.clearPresentation();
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
        host.on('windowEvent', this.windowChanged);
        host.on('windowSizeChange', this.formulaWindowChanged);
        this.refreshFormulaWindow(); this.syncPlayback();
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
      try { host.off('windowSizeChange', this.formulaWindowChanged); } catch (_) { /* Window destroyed. */ }
      try { host.off('windowEvent', this.windowChanged); } catch (_) { /* The host window may already be destroyed. */ }
    }
    this.windowActive = true;
  }

  // Keep one outstanding idle timer per stream. If playback stalls or is
  // cancelled without a final packet, expose the last accepted tree as well.
  private readingTimer: number = -1;
  private readingDeadline: number = 0;
  private cancelReading(): void {
    if (this.readingTimer !== -1) clearTimeout(this.readingTimer);
    this.readingTimer = -1;
  }
  private syncReading(): void {
    this.cancelReading();
    if (this.snapshot !== null) this.mainReading.update(this.snapshot.mainReadingNodes);
  }
  private flushReadingWhenIdle(): void {
    const remaining = this.readingDeadline - Date.now();
    if (remaining > 0) {
      this.readingTimer = setTimeout((): void => this.flushReadingWhenIdle(), Math.min(remaining, 350));
      return;
    }
    this.readingTimer = -1;
    this.syncReading();
  }
  private publishReading(append: boolean): void {
    if (!this.playbackEnabled || this.inputFinal || !this.accessibilityListening || this.accessibilityEnabled) {
      this.syncReading();
      return;
    }
    // The outer container suppresses descendants while revealing. Discard
    // old identities even when a replacement and append land in one frame.
    if (!append || this.mainReading.groups.length > 0) this.mainReading.update([]);
    this.readingDeadline = Date.now() + 350;
    if (this.readingTimer === -1) this.flushReadingWhenIdle();
  }
  private syncRevealText(): void {
    const text = this.revealActive && (this.accessibilityEnabled || !this.accessibilityListening) ?
      (this.playback.tick?.text ?? '') : '';
    if (this.revealText !== text) this.revealText = text;
  }
  private revealing(): boolean { return this.revealActive; }
  private clearPresentation(): void {
    this.cancelReading();
    this.clearBlocks();
    this.mainReading.update([]); this.attachments.clear();
    this.mountedElements = []; this.hasViewportFormulas = false;
    this.formulaTop = -Infinity; this.formulaBottom = Infinity;
    if (this.renderSession !== null) native.dispose(this.renderSession);
    this.renderSession = null; this.regionCount = 0;
    this.body.clear(); this.snapshot?.dispose(); this.snapshot = null; this.snapshotDocument = null;
  }
  private clearPlayback(): void {
    this.playback.clear();
    this.revealActive = false; this.revealText = ''; this.publishStacks();
    this.resetMasks();
  }
  private resetMasks(): void {
    for (const target of this.attachments.targets) target.setMask(null);
    for (const state of this.blockTargets) {
      state.frame = null;
      for (const target of state.attachments.targets) target.setMask(null);
    }
  }
  private cancelPending(): void {
    if (this.renderSession !== null) native.stagePaint(this.renderSession, null, false);
    this.pendingDocument = null;
  }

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
      if (this.visible && generation === this.summaryGeneration && snapshot === this.snapshot && this.snapshotDocument === this.inputDocument)
        this.summary = summary;
    } catch (error) { if (this.visible && generation === this.summaryGeneration) this.onError(error as Error); }
  }
  @Monitor('summary', 'summaryLineLimit', 'expandedSummary', 'selectionEnabled')
  private publishStacks(): void {
    if (!this.visible) return;
    const collapsed = this.summaryCollapsed();
    this.hostStack.publish(this.revealActive, collapsed, this.selectionEnabled);
    this.contentStack.publish(this.revealActive, collapsed, this.selectionEnabled);
    this.attachmentStack.publish(this.revealActive, collapsed, this.selectionEnabled);
  }

  private visibleHeight(): number {
    if (this.summaryCollapsed()) return this.summary?.contentHeight ?? 0;
    return this.playbackEnabled ? this.displayHeight : this.body.height;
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
      this.pendingDocument === null && this.preparing === 0 && this.playback.needsBuild(this.buildBudget.leadSeconds, this.playbackViewports()));
    if (needed === this.lastBuildDemand) return;
    this.lastBuildDemand = needed;
    try { handler(needed); } catch (error) { this.onError(error as Error); }
  }

  private playbackCompletionChanged(): void {
    if (!this.inputFinal) this.completionNotified = false;
    this.frameDirty = true; this.requestFrame();
  }

  private hostedOffsetChanged: (id: string, offset: number) => void = (id: string, offset: number): void => {
    this.blockOffsets.set(id, Math.max(0, offset));
    this.updateBuildDemand(); this.requestFrame();
  };
  private hostedReadingActivated: (identifier: number) => void = (identifier: number): void => this.activatePoint(0, 0, EventOrigin.Accessibility, identifier);
  private hostedActivated: (x: number, y: number, origin: EventOrigin) => void = (x: number, y: number, origin: EventOrigin): void => this.activatePoint(x, y, origin);
  private hostedImageSized: (info: DocumentImage, width: number, height: number) => void = (info: DocumentImage, width: number, height: number): void => this.imageSize(info, width, height);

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

  private clearBlocks(): void {
    this.blockContainer.clear();
    this.blockNodes.clear();
    this.hostedFrames.forEach((state: HostedPlaybackState): void => state.attachments.clear());
    this.hostedFrames.clear();
    this.blockTargets = [];
  }

  private blockInput(state: HostedPlaybackState): BlockInput {
    return new BlockInput(state, this.selectionValue, this.selectionColor, this.hostedOffsetChanged,
      this.blockVisibility, this.hostedReadingActivated, this.hostedActivated, this.searchMatches,
      this.activeSearchMatch, this.revealActiveSearchMatch, this.onRevealSearchMatch,
      this.searchHighlight, this.activeSearchHighlight, this.onError);
  }

  @Monitor('selectionValue', 'selectionColor', 'searchMatches', 'activeSearchMatch',
    'revealActiveSearchMatch', 'searchHighlight', 'activeSearchHighlight')
  private refreshBlockInputs(): void {
    this.blockNodes.forEach((child: BuiltChild<BlockInput>, id: string): void => {
      const state = this.hostedFrames.get(id);
      if (state !== undefined) child.update(this.blockInput(state));
    });
  }

  @Monitor('imageSource')
  private refreshImageSource(): void {
    if (this.snapshot !== null && this.visible) {
      this.syncChildren(this.snapshot);
      this.registerRegions(this.snapshot);
    }
  }

  // Keep the document and reading tree complete. Only the main attachment
  // list is windowed; hosted blocks use independent coordinate systems.
  private visibleElements(snapshot: MarklinePaintSnapshot): CustomElementHost[] {
    if (!this.hasViewportFormulas || this.accessibilityEnabled || this.formulaBottom === Infinity) {
      return snapshot.mainCustomElements;
    }
    return snapshot.mainCustomElements.filter((element: CustomElementHost): boolean => {
      const r = element.rect;
      return (r.y < this.formulaBottom && r.y + r.height > this.formulaTop) || !isViewportFormula(element);
    });
  }

  private measureFormulaWindow(): void {
    this.formulaTop = -Infinity; this.formulaBottom = Infinity;
    // A full document can arrive before the first area callback. Its height
    // comes from the document, so defer only the leaf views until layout.
    if (!this.formulaAreaKnown) {
      this.formulaTop = Infinity; this.formulaBottom = -Infinity;
      return;
    }
    if (this.hostWindow === null || !Number.isFinite(this.formulaY)) return;
    const ui = this.getUIContext();
    let top = 0;
    let bottom: number;
    try {
      bottom = ui.px2vp(this.hostWindow.getWindowProperties().windowRect.height);
    } catch (_) { return; } // Window teardown: keep the eager fallback.
    if (bottom <= 0) return;
    let ancestor = ui.getFrameNodeByUniqueId(this.getUniqueId())?.getParent();
    while (ancestor) {
      if (ancestor.isClipToFrame()) {
        const y = ancestor.getPositionToWindowWithTransform().y as number;
        const height = ui.px2vp(ancestor.getMeasuredSize().height);
        if (height > 0 && Number.isFinite(y)) {
          top = Math.max(top, y);
          bottom = Math.min(bottom, y + height);
        }
      }
      ancestor = ancestor.getParent();
    }
    // Document coordinates are vp. Overscan an extra line on either side.
    this.formulaTop = top - this.formulaY - 64;
    this.formulaBottom = bottom - this.formulaY + 64;
  }

  private refreshFormulaWindow(): void {
    const snapshot = this.snapshot;
    if (!this.visible || !this.hasViewportFormulas || snapshot === null) return;
    try {
      this.measureFormulaWindow();
      const elements = this.visibleElements(snapshot);
      if (elements.length === this.mountedElements.length &&
          elements.every((item: CustomElementHost, i: number): boolean => item === this.mountedElements[i])) return;
      this.reconcileMain(snapshot, elements);
      this.registerRegions(snapshot);
    } catch (error) { this.onError(error as Error); }
  }

  private reconcileMain(snapshot: MarklinePaintSnapshot, elements: CustomElementHost[]): void {
    const events: ImageEvents = { source: this.imageSource, error: this.onError, size: this.hostedImageSized,
      activate: this.hostedActivated };
    this.attachments.reconcile(this.getUIContext(), elements, snapshot.mainImages, snapshot.readingNodes, events);
    this.mountedElements = elements;
  }

  private syncChildren(snapshot: MarklinePaintSnapshot): void {
    const ui = this.getUIContext();
    const events: ImageEvents = { source: this.imageSource, error: this.onError, size: this.hostedImageSized,
      activate: this.hostedActivated };
    const windowed = snapshot.mainCustomElements.some(isViewportFormula);
    if (windowed !== this.hasViewportFormulas) {
      this.hasViewportFormulas = windowed;
      if (windowed) {
        this.startEnvironment();
        this.measureFormulaWindow();
      } else if (!this.playbackEnabled && !this.selectionEnabled) this.stopEnvironment();
    }
    this.reconcileMain(snapshot, this.visibleElements(snapshot));
    const ordered: BuiltChild<BlockInput>[] = [];
    this.blockTargets = [];
    const active = new Set<string>();
    for (const block of snapshot.blocks) {
      const state = this.hostedState(block);
      state.publish(block);
      const rect = block.info.frame;
      state.attachments.reconcile(ui, block.customElements, block.images, block.readingNodes, events, rect[0], rect[1]);
      let child = this.blockNodes.get(block.info.id);
      if (child === undefined) {
        child = new BuiltChild<BlockInput>(ui, wrapBuilder<[BlockInput]>(hostedChild), this.blockInput(state));
        this.blockNodes.set(block.info.id, child);
      }
      ordered.push(child);
      this.blockTargets.push(state); active.add(block.info.id);
    }
    this.blockContainer.reconcile(ui, ordered);
    this.hostedFrames.forEach((state: HostedPlaybackState, id: string): void => {
      if (active.has(id)) return;
      state.attachments.clear();
      this.blockNodes.delete(id); this.hostedFrames.delete(id);
      this.visibleBlocks.delete(id); this.hiddenBlocks.delete(id); this.blockOffsets.delete(id);
    });
  }

  private registerRegions(snapshot: MarklinePaintSnapshot): void {
    const regions: PlaybackRegion[] = [];
    // Region indices must match the mounted targets, including following images and blocks.
    for (const element of this.mountedElements) {
      const r = element.rect;
      regions.push({ block: '', plain: false, x: r.x, y: r.y, width: r.width, height: r.height });
    }
    for (const image of snapshot.mainImages) {
      const r = image.frame;
      regions.push({ block: '', plain: false, x: r[0], y: r[1], width: r[2], height: r[3] });
    }
    for (const block of snapshot.blocks) {
      const r = block.info.frame;
      regions.push({ block: block.info.id, plain: block.images.length === 0 && block.customElements.length === 0,
        x: r[0], y: r[1], width: Math.max(r[2], block.info.contentWidth), height: r[3] });
    }
    // Scrolling can unmount the last target without replacing the cursor.
    // Clear its old indices before the next playback tick.
    if (regions.length === 0 && this.regionCount > 0 && this.playbackEnabled) this.playback.changes(regions);
    this.regionCount = regions.length;
    if (!this.playbackEnabled) this.resetMasks();
    else this.publishMasks(regions);
  }

  private publishMasks(regions: PlaybackRegion[] | null): void {
    if (this.regionCount === 0) return;
    this.applyMasks(this.playback.changes(regions));
  }

  private applyMasks(changes: PlaybackChange[] | undefined): void {
    if (changes === undefined) return;
    const targets = this.attachments.targets;
    for (const change of changes) {
      const mask = change.clips ?? null;
      if (change.index < targets.length) {
        targets[change.index].setMask(mask);
      } else {
        const state = this.blockTargets[change.index - targets.length];
        state.frame = mask === null ? null : { clips: mask, chromeClips: change.chromeClips ?? mask };
        for (const target of state.attachments.targets) target.setMask(mask);
      }
    }
  }

  private publishPlayback(initial: boolean = false): void {
    const tick = this.playback.tick;
    const revealing = tick !== null && !tick.complete;
    if (this.revealActive !== revealing) this.revealActive = revealing;
    this.syncRevealText();
    if (!initial) this.publishMasks(null);
    const height = this.playbackEnabled ? this.playback.height : (this.snapshot?.height ?? 0);
    this.displayHeight = height;
    this.publishStacks();
    this.frameDirty = true;
  }

  private requestSelectionFrame(): void {
    if (!this.visible || !this.windowActive || !this.inViewport ||
      this.selectionFramePosted || !this.selectionEdge.running) return;
    this.selectionFramePosted = true;
    try { this.getUIContext().postFrameCallback(this.selectionFrame); }
    catch (error) { this.selectionFramePosted = false; this.onError(error as Error); }
  }

  private advanceSelection(time: number): void {
    this.selectionFramePosted = false;
    if (!this.visible || !this.windowActive || !this.inViewport) { this.selectionEdge.stop(); return; }
    if (this.selectionDragging && this.selectionEdge.running) {
      try {
        const point = this.selectionEdge.step(time);
        if (point !== null) this.resolveSelectionPoint(point[0], point[1], this.selectionHandle === 0 ? SelectionMode.Word : SelectionMode.Grapheme);
      } catch (error) { this.selectionEdge.stop(); this.onError(error as Error); }
    }
    this.requestSelectionFrame();
  }

  private requestFrame(): void {
    this.requestSelectionFrame();
    if (!this.playbackEnabled || this.playback.handle === undefined) return;
    const lead = this.onBuildDemandChanged !== undefined && this.lastBuildDemand === false &&
      this.pendingDocument === null && this.preparing === 0 ? this.buildBudget.leadSeconds : -1;
    const observe = this.onPlaybackChanged !== undefined;
    const dirty = this.frameDirty && (observe || this.playback.tick?.complete === true);
    try {
      this.playback.drive(this.getUIContext(), this.playbackEvent, this.playbackViewports(), observe, lead, dirty);
    } catch (error) { this.onError(error as Error); }
  }

  private readonly playbackEvent = (tick?: PlaybackTick, error?: string): void => {
    if (!this.visible || !this.playbackEnabled) return;
    if (tick === undefined) { this.onError(new Error(error ?? 'Native playback failed')); return; }
    try {
      this.playback.receive(tick);
      this.applyMasks(tick.changes);
      this.publishPlayback(true);
      this.dispatchPlayback();
    } catch (failure) { this.onError(failure as Error); }
  };

  private dispatchPlayback(): void {
    if (this.playback.tick?.complete && this.pendingDocument !== null) {
      try { this.commitPending(this.pendingDocument); }
      catch (error) { this.cancelPending(); this.onError(error as Error); }
    }
    if (this.frameDirty && this.playback.tick !== null) {
      this.frameDirty = false;
      if (this.onPlaybackChanged !== undefined) {
        const frame = this.playback.frame;
        if (frame !== null) this.onPlaybackChanged(frame, this.displayHeight);
      }
      if (!this.completionNotified && this.inputFinal && this.playback.tick?.complete &&
          this.pendingDocument === null && this.preparing === 0 && this.snapshotDocument === this.inputDocument) {
        this.completionNotified = true; this.onPlaybackComplete();
      }
    }
    this.updateBuildDemand();
  }

  private session(): NativeHandle {
    if (this.renderSession === null) this.renderSession = native.createRenderSession();
    return this.renderSession;
  }

  private acceptsPreparation(generation: number, expected: MarklinePaintSnapshot | null = null): boolean {
    return this.visible && generation === this.generation && (expected === null || expected === this.snapshot);
  }

  // The batch is either transferred to stageBatch or disposed here, exactly once.
  private acceptBatch(batch: NativeHandle, input: MarklineDocument, generation: number,
    immediate: boolean, expected: MarklinePaintSnapshot | null = null): boolean {
    if (!this.acceptsPreparation(generation, expected)) { native.dispose(batch); return false; }
    this.stageBatch(batch, input, immediate);
    return true;
  }

  private stageBatch(batch: NativeHandle, input: MarklineDocument, immediate: boolean): void {
    let hold: boolean;
    try {
      hold = native.stagePaint(this.session(), batch, !immediate && this.playback.tick?.complete === false);
    } finally { native.dispose(batch); }
    // Measure when the worker finishes. Time spent waiting for the previous
    // playback cursor must not inflate the stream preparation budget.
    this.preparationSeconds = immediate ? -1 : streamPreparationSeconds(input);
    if (hold) { this.pendingDocument = input; return; }
    this.commitPending(input);
  }

  private commitPending(input: MarklineDocument): void {
    const previous = this.snapshot;
    const session = this.session();
    this.pendingDocument = null;
    let snapshot: MarklinePaintSnapshot;
    try { snapshot = MarklineDocument.projectView(session, previous, this.playbackEnabled); }
    catch (error) { this.cancelPending(); throw error as Error; }
    const append = previous !== null && snapshot.source.sourceExtends(previous.source);
    try {
      if (this.playbackEnabled) this.playback.bind(snapshot); else this.playback.clear();
      native.commitPaint(session, snapshot.cache!);
    } catch (error) {
      snapshot.dispose(); this.cancelPending(); throw error as Error;
    }
    if (!append) {
      this.visibleBlocks.clear(); this.hiddenBlocks.clear(); this.completionNotified = false;
      this.blockOffsets.clear(); this.clearBlocks();
      this.buildBudget = new PlaybackBuildBudget();
    }
    this.buildBudget.observePreparation(this.preparationSeconds);
    this.clearSelection(); this.selection.bind(snapshot.source);
    // Mutate only after the pending-playback gate has accepted this snapshot.
    this.snapshot = snapshot; this.snapshotDocument = input;
    this.publishReading(append);
    try {
      this.syncChildren(snapshot);
      this.registerRegions(snapshot);
      this.body.publish(snapshot);
      this.publishPlayback(true);
    }
    finally { previous?.dispose(); }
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
      !this.resourcesDirty || this.snapshotDocument !== this.inputDocument) return;
    this.resourcesDirty = false; this.resourceRebuilding = true;
    const generation = this.generation;
    let rebuilt: MarklineDocument | null = null;
    try {
      rebuilt = await current.source.rebuildResources();
      if (!this.acceptsPreparation(generation, current)) return;
      const next = await rebuilt.prepareViewBatch(this.session(), this.playbackEnabled, this.deferredBlocks());
      const input = this.snapshotDocument;
      if (input === null) { native.dispose(next); return; }
      this.acceptBatch(next, input, generation, true, current);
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
    if (!this.visible || snapshot === null || this.snapshotDocument !== this.inputDocument) return;
    try {
      const matches = this.searchQuery.length === 0 ? await Promise.resolve<SearchMatch[]>([]) :
        await snapshot.source.findText(this.searchQuery, this.searchCaseSensitive);
      if (!this.visible || generation !== this.searchGeneration || snapshot !== this.snapshot ||
          this.snapshotDocument !== this.inputDocument) return;
      if (matches.length > 0) this.searchMatches = matches;
      this.onSearchResults(matches);
    } catch (error) {
      if (this.visible && generation === this.searchGeneration) this.onError(error as Error);
    }
  }

  private async prepare(): Promise<void> {
    if (!this.visible) return;
    if (this.playbackEnabled || this.selectionEnabled || this.hasViewportFormulas) this.startEnvironment(); else this.stopEnvironment();
    if (!this.playbackEnabled) { this.clearPlayback(); }
    this.clearSelection(); this.selection.bind(null);
    if (!this.inputFinal || !this.playbackEnabled) this.completionNotified = false;
    this.cancelPending();
    this.searchGeneration++;
    const generation = ++this.generation;
    const document = this.inputDocument;
    if (document === null) {
      this.visibleBlocks.clear(); this.hiddenBlocks.clear();
      this.clearPlayback(); this.clearPresentation(); return;
    }
    this.preparing++; this.updateBuildDemand();
    const mountStarted = Date.now();
    try {
      const batch = await document.prepareViewBatch(this.session(), this.playbackEnabled, this.deferredBlocks());
      if (this.acceptBatch(batch, document, generation, false)) {
        this.buildBudget.observeMount((Date.now() - mountStarted) / 1000);
      }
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
    if (this.visible && (this.selectionEnabled || this.playbackEnabled || this.hasViewportFormulas)) this.startEnvironment();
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
      this.snapshot === null || this.preparing !== 0 || this.pendingDocument !== null ||
      this.snapshotDocument !== this.inputDocument) return Promise.resolve(false);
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
    if (snapshot === null || this.snapshotDocument !== this.inputDocument) return;
    let event: MarklineActivation | null = null;
    try {
      event = readingNode >= 0 ? snapshot.source.activationForReadingNode(readingNode) : snapshot.source.activationAt(x, y, origin);
      if (event === null) return;
      const disposition: EventDisposition = this.onActivate(event.info);
      if (!this.visible || this.snapshot !== snapshot || this.snapshotDocument !== this.inputDocument) return;
      const decision: ActionDecision = snapshot.source.completeActivation(event, disposition);
      if (decision.shouldExecute) {
        if (this.onDefaultAction !== undefined) this.onDefaultAction(event.info, decision);
        else if (event.info.kind === ActivationKind.Link) this.onLink({url: event.info.url, label: event.info.label});
      }
    } catch (error) { if (this.visible) this.onError(error as Error); }
    finally { event?.dispose(); }
  }

  @Monitor('controller', 'playbackEnabled')
  private prepareInputsChanged(): void { this.bindInput(); }

  @Monitor('document', 'playbackFinal')
  private legacyInputsChanged(): void {
    if (this.controller === null && this.boundController === null) this.mountInput(false);
  }

  @Monitor('summaryLineLimit')
  private refreshSummaryInputsChanged(): void { this.refreshSummary(); }

  @Monitor('summaryExpanded')
  private summaryPresentationChangedInputsChanged(): void { this.summaryPresentationChanged(); }

  @Monitor('searchQuery', 'searchCaseSensitive')
  private searchInputsChanged(): void { this.search(); }

  @Monitor('playbackPaused', 'playbackRate')
  private syncPlaybackInputsChanged(): void { this.syncPlayback(); }

  @Monitor('selectionEnabled')
  private selectionSettingChangedInputsChanged(): void { this.selectionSettingChanged(); }

  build() {
    if (this.body.ready && (!this.playbackEnabled || this.body.prepared) &&
      (this.playbackEnabled || this.summaryLineLimit <= 0 || this.summary !== null)) {
      Column() {
      Stack({ alignContent: Alignment.TopStart }) {
      Stack({ alignContent: Alignment.TopStart }) {
        MarklineBody({ body: this.body, onError: this.onError })
        // Keep percentage-sized overlay nodes out of intrinsic measurement.
        // Otherwise even an empty cursor can reserve the entire viewport.
        Stack({ alignContent: Alignment.TopStart }) {
          MarklineReadingOverlay({ groups: this.mainReading.groups,
            onActivate: this.hostedReadingActivated })
          // Gate input once for the entire attachment layer. The outer stack
          // already hides all semantic descendants during reveal. Keep scrolling
          // code/table blocks outside this gate so viewport pacing still works.
          Stack({ alignContent: Alignment.TopStart }) {
            ContentSlot(this.attachments.content)
          }.width('100%').height('100%')
            .attributeModifier(this.attachmentStack)
          if (hasSearchHighlights(this.searchMatches, '')) {
            MarklineSearchHighlights({ matches: this.searchMatches,
              layerWidth: this.body.width, layerHeight: this.body.height,
              activeMatch: this.activeSearchMatch, color: this.searchHighlight, activeColor: this.activeSearchHighlight,
              revealActiveMatch: this.revealActiveSearchMatch,
              onReveal: (fragment: TextFragment): void => this.onRevealSearchMatch(new Float64Array(fragment.frame)) })
              .hitTestBehavior(HitTestMode.None)
          }
          if (this.selectionValue !== null) {
            MarklineSearchHighlights({ matches: [this.selectionValue!], color: this.selectionColor,
              layerWidth: this.body.width, layerHeight: this.body.height }).hitTestBehavior(HitTestMode.None)
          }
          ContentSlot(this.blockContainer.content)
        }.width('100%').height(LayoutPolicy.matchParent)
      }.width(this.body.width).clip(true)
        .height(this.summaryCollapsed() ? this.summary?.contentHeight : undefined)
        // The outer group reads the revealed text. Keep all descendants
        // hidden even when an earlier block no longer needs a drawing clip.
        .attributeModifier(this.contentStack)
      if (this.selectionValue !== null) {
        MarklineSelectionOverlay({ startFrame: this.handleFrame(true), endFrame: this.handleFrame(false),
          layerWidth: this.body.width, layerHeight: this.visibleHeight(), color: this.selectionColor | 0xff000000,
          anchorX: this.selectionMenuX, anchorY: this.selectionMenuY, menuVisible: this.selectionMenuVisible,
          onMenuDismiss: (): void => { this.selectionMenuVisible = false; },
          onCopy: (): void => { this.copySelection(); }, onSelectAll: (): void => this.selectAll(),
          onCancel: (): void => this.clearSelection(), actions: this.selectionActions, onAction: this.selectionActionCallback(),
          onHandleStart: (start: boolean): void => this.beginHandleDrag(start),
          onHandleMove: (x: number, y: number): void => this.moveHandle(x, y), onHandleEnd: (): void => this.endSelectionDrag() })
      }
      }.width(this.body.width).clip(false)
        .attributeModifier(this.hostStack)
        .onAreaChange((_old: Area, area: Area): void => {
          this.formulaAreaKnown = true;
          this.formulaY = Number(area.globalPosition.y);
          this.refreshFormulaWindow();
        })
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
        .accessibilityText(this.summaryCollapsed() ? (this.summary?.text ?? '') : this.revealText)
        // Crossing below 100% can report false even while the tail is visible.
        .onVisibleAreaChange([0, 1], (_increasing: boolean, ratio: number): void => {
          this.inViewport = ratio > 0 || (this.playbackEnabled && this.visibleHeight() === 0);
          if (!this.inViewport) this.selectionMenuVisible = false;
          this.refreshFormulaWindow();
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
          .width(this.body.width).height(44)
          .onClick((): void => {
            this.expandedSummary = !this.expandedSummary;
            this.clearSelection(); this.onSummaryExpandedChanged(this.expandedSummary);
          })
      }
      }.alignItems(HorizontalAlign.Start)
    }
  }
}

class BlockInput {
  state: HostedPlaybackState;
  selection: DocumentSelection | null;
  color: number;
  offset: (id: string, offset: number) => void;
  visibility: (state: HostedPlaybackState, visible: boolean) => void;
  reading: (identifier: number) => void;
  activate: (x: number, y: number, origin: EventOrigin) => void;
  matches: SearchMatch[];
  active: number;
  reveal: boolean;
  onReveal: (frame: Float64Array) => void;
  highlight: number;
  activeHighlight: number;
  error: (error: Error) => void;

  constructor(state: HostedPlaybackState, selection: DocumentSelection | null, color: number,
    offset: (id: string, offset: number) => void,
    visibility: (state: HostedPlaybackState, visible: boolean) => void,
    reading: (identifier: number) => void, activate: (x: number, y: number, origin: EventOrigin) => void,
    matches: SearchMatch[], active: number, reveal: boolean,
    onReveal: (frame: Float64Array) => void, highlight: number,
    activeHighlight: number, error: (error: Error) => void) {
    this.state = state;
    this.selection = selection;
    this.color = color;
    this.offset = offset;
    this.visibility = visibility;
    this.reading = reading;
    this.activate = activate;
    this.matches = matches;
    this.active = active;
    this.reveal = reveal;
    this.onReveal = onReveal;
    this.highlight = highlight;
    this.activeHighlight = activeHighlight;
    this.error = error;
  }
}

@Builder
function hostedChild(input: BlockInput) {
  MarklineHostedBlock({ playbackState: input.state, selection: input.selection, selectionColor: input.color,
    onOffset: input.offset, onVisibility: input.visibility, onActivateReadingNode: input.reading, onActivate: input.activate,
    searchMatches: input.matches, activeSearchMatch: input.active, revealActiveSearchMatch: input.reveal,
    onRevealSearchMatch: input.onReveal, searchHighlight: input.highlight, activeSearchHighlight: input.activeHighlight,
    onError: input.error })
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
  @Local private offsetX: number = 0;
  private scroller: Scroller = new Scroller();
  @Event onError: (error: Error) => void = (error: Error): void => { throw error; };

  private get block(): MarklineBlockPaint { return this.playbackState.block; }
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
          ContentSlot(this.playbackState.attachments.content)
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
      Stack() {
        VirtualReadingTree({ groups: this.groups, originX: this.originX, originY: this.originY, onActivate: this.activate })
      }.width('100%').height('100%').hitTestBehavior(HitTestMode.None)
        .accessibilityLevel(this.hidden ? 'no-hide-descendants' : 'no')
    }
  }
}

// Do not rebuild the virtual subtree when playback only changes its visibility.
@ComponentV2
struct VirtualReadingTree {
  @Require @Param groups: ReadingGroup[];
  @Param originX: number = 0;
  @Param originY: number = 0;
  @Event onActivate: (identifier: number) => void = (): void => {};
  @Builder
  private virtualTree() {
    Stack({ alignContent: Alignment.TopStart }) {
      ForEach(this.groups, (group: ReadingGroup) => {
        MarklineReadingGroup({ group: group, originX: this.originX, originY: this.originY, onActivate: this.onActivate })
      }, (group: ReadingGroup): string => group.key)
    }.width('100%').height('100%').accessibilityLevel('no')
  }

  build() {
    Stack() {}
      .width('100%').height('100%').hitTestBehavior(HitTestMode.None)
      .accessibilityVirtualNode(this.virtualTree())
      .accessibilityLevel('no')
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
