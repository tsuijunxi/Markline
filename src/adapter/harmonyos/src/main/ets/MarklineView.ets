//
//  MarklineView.ets
//  Markline
//
//  Created on 12/19/2026.
//

import { pasteboard } from '@kit.BasicServicesKit';
import { window } from '@kit.ArkUI';
import accessibility from '@ohos.accessibility';
import { PlaybackState } from './PlaybackState';
import { DisplayFrameCallback } from './DisplayFrameCallback';
import { MarklineSelectionScrollHost, SelectionEdgeScroll } from './SelectionEdgeScroll';
import { MarklineDocument, MarklinePaintSnapshot, MarklineBlockPaint, PaintData, ReadingNode, DocumentImage, LinkInfo, SearchMatch, TextFragment, PlaybackFrame, PlaybackViewport, DocumentSelection, SelectionPosition, SelectionMode } from './Markline';
import { MarklineCanvas } from './MarklineCanvas';
import { MarklineImage, hasImageReadingLabel } from './MarklineImage';
import { MarklineSearchHighlights, hasSearchHighlights } from './MarklineSearchHighlights';
import { searchRevealOffset, searchVisibleFrame } from './SearchViewport';
import { SelectionState, selectionContentPoint, selectionCaretFrame } from './SelectionState';
import { MarklineSelectionOverlay } from './MarklineSelectionOverlay';

// The host supplies a document laid out at the view's available vp width.
// ArkTS/HAR builds are verified; ArkUI runtime tests remain a separate gate.
@Component
export struct MarklineView {
  @Prop @Watch('prepare') document: MarklineDocument | null = null;
  @State private snapshot: MarklinePaintSnapshot | null = null;
  onError: (error: Error) => void = (error: Error): void => { throw error; };
  onLink: (info: LinkInfo) => void = (_info: LinkInfo): void => {};
  @Prop @Watch('search') searchQuery: string = '';
  @Prop @Watch('search') searchCaseSensitive: boolean = true;
  @Prop activeSearchMatch: number = -1;
  @Prop revealActiveSearchMatch: boolean = false;
  onRevealSearchMatch: (frame: Float64Array) => void = (_frame: Float64Array): void => {};
  @Prop searchHighlight: number = 0x66ffd54f;
  @Prop activeSearchHighlight: number = 0x99ff9800;
  onSearchResults: (matches: SearchMatch[]) => void = (_matches: SearchMatch[]): void => {};
  @State private searchMatches: SearchMatch[] = [];
  @Prop @Watch('prepare') playbackEnabled: boolean = false;
  @Prop @Watch('syncPlayback') playbackPaused: boolean = false;
  @Prop @Watch('syncPlayback') playbackRate: number = 60;
  @Prop @Watch('playbackCompletionChanged') playbackFinal: boolean = true;
  onPlaybackChanged: (frame: PlaybackFrame, height: number) => void = (_frame: PlaybackFrame, _height: number): void => {};
  onPlaybackComplete: () => void = (): void => {};
  @State private playbackFrame: PlaybackFrame | null = null;
  @State private displayHeight: number = 0;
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
  @State private blockOffsets: Map<string, number> = new Map<string, number>();
  private frameCallback: DisplayFrameCallback = new DisplayFrameCallback((time: number): void => this.advanceFrame(time));
  private accessibilityChanged: (enabled: boolean) => void = (enabled: boolean): void => {
    this.accessibilityEnabled = enabled; this.syncPlayback();
  };
  private windowChanged: (event: window.WindowEventType) => void = (event: window.WindowEventType): void => {
    if (event === window.WindowEventType.WINDOW_ACTIVE || event === window.WindowEventType.WINDOW_SHOWN) this.windowActive = true;
    if (event === window.WindowEventType.WINDOW_INACTIVE || event === window.WindowEventType.WINDOW_HIDDEN || event === window.WindowEventType.WINDOW_DESTROYED) this.windowActive = false;
    if (!this.windowActive) this.clearSelection();
    this.syncPlayback();
  };
  @Prop @Watch('selectionSettingChanged') selectionEnabled: boolean = true;
  @Prop selectionColor: number = 0x663399ff;
  onSelectionChanged: (selection: DocumentSelection | null) => void = (_selection: DocumentSelection | null): void => {};
  @State private selectionValue: DocumentSelection | null = null;
  @State private selectionMenuVisible: boolean = false;
  @State private selectionMenuX: number = 0;
  @State private selectionMenuY: number = 0;
  selectionScrollHost: MarklineSelectionScrollHost | null = null;
  private selectionEdge: SelectionEdgeScroll = new SelectionEdgeScroll();
  private selectionAnchor: Float64Array | null = null;
  private selectionMoveOrigin: Float64Array | null = null;
  private selectionMoveViewport: Float64Array | null = null;
  private selectionDragging: boolean = false;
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
  imageSource: (info: DocumentImage) => ResourceStr = (info: DocumentImage): ResourceStr => info.url;

  aboutToAppear(): void { this.visible = true; this.prepare(); }
  aboutToDisappear(): void {
    this.visible = false; this.generation++; this.searchGeneration++;
    this.clearSelection(); this.selection.bind(null);
    this.stopEnvironment(); this.playback.clear(); this.playbackFrame = null;
    this.pendingSnapshot?.dispose(); this.pendingSnapshot = null; this.pendingDocument = null;
    this.snapshot?.dispose(); this.snapshot = null; this.snapshotDocument = null;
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
  private visibleHeight(): number { return this.playbackEnabled ? this.displayHeight : (this.snapshot?.height ?? 0); }

  private syncPlayback(): void {
    if (!this.visible) return;
    const changed: boolean = this.playback.configure(this.playbackEnabled && this.windowActive && this.inViewport,
      this.playbackPaused, this.playbackRate, this.accessibilityEnabled);
    if (changed) this.publishPlayback();
    this.requestFrame();
  }

  private playbackCompletionChanged(): void {
    if (!this.playbackFinal) this.completionNotified = false;
    this.frameDirty = true; this.requestFrame();
  }

  private publishPlayback(): void {
    this.playbackFrame = this.playbackEnabled ? this.playback.frame : null;
    this.displayHeight = this.playbackEnabled ? this.playback.height : (this.snapshot?.height ?? 0);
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
    const viewports: PlaybackViewport[] = [];
    const blocks: MarklineBlockPaint[] = this.snapshot?.blocks ?? [];
    for (let i = 0; i < blocks.length; i++) {
      const offset: number | undefined = this.blockOffsets.get(blocks[i].info.id);
      if (offset !== undefined) viewports.push({ blockIndex: i, offsetX: offset });
    }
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
    this.requestFrame();
  }

  private replaceSnapshot(snapshot: MarklinePaintSnapshot, input: MarklineDocument | null, immediate: boolean = false): void {
    const previous = this.snapshot;
    const append: boolean = previous !== null && snapshot.source.sourceExtends(previous.source);
    if (this.playbackEnabled && append && !immediate && this.playbackFrame !== null && !this.playbackFrame.complete) {
      this.pendingSnapshot?.dispose(); this.pendingSnapshot = snapshot; this.pendingDocument = input; return;
    }
    if (!append) { this.completionNotified = false; this.blockOffsets.clear(); }
    this.clearSelection(); this.selection.bind(snapshot.source);
    if (this.playbackEnabled) this.playback.bind(snapshot.source, snapshot.height); else this.playback.clear();
    this.snapshot = snapshot; this.snapshotDocument = input; this.publishPlayback(); previous?.dispose();
    this.searchMatches = []; this.search(); this.syncPlayback();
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
      const next = await rebuilt.preparePaint(0xff1f2937, this.playbackEnabled);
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
    this.searchMatches = [];
    if (!this.visible || snapshot === null || this.snapshotDocument !== this.document) return;
    try {
      const matches = this.searchQuery.length === 0 ? await Promise.resolve<SearchMatch[]>([]) :
        await snapshot.source.findText(this.searchQuery, this.searchCaseSensitive);
      if (!this.visible || generation !== this.searchGeneration || snapshot !== this.snapshot ||
          this.snapshotDocument !== this.document) return;
      this.searchMatches = matches; this.onSearchResults(matches);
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
      this.playback.clear(); this.playbackFrame = null; this.snapshot?.dispose(); this.snapshot = null; this.snapshotDocument = null; return;
    }
    this.preparing++;
    try {
      const snapshot = await document.preparePaint(0xff1f2937, this.playbackEnabled);
      if (this.visible && generation === this.generation) {
        this.replaceSnapshot(snapshot, document);
      } else { snapshot.dispose(); }
    } catch (error) {
      if (this.visible && generation === this.generation) this.onError(error as Error);
    } finally {
      this.preparing--; if (this.resourcesDirty) this.rebuildResources();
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
    if (!this.selectionEnabled || this.revealing() || this.snapshot === null || event.fingerList.length === 0) return;
    const finger: FingerInfo = event.fingerList[0];
    const point = selectionContentPoint(finger.localX, finger.localY, this.snapshot.blocks, this.blockOffsets);
    if (point === null) return;
    this.clearSelection(); this.selectionDragging = true; this.selectionAnchor = point;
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
    this.selectionDragging = true; this.selectionHandle = start ? 1 : 2; this.selectionMenuVisible = false;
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

  private async copySelection(): Promise<void> {
    const text: string | undefined = this.selectionValue?.text;
    if (text === undefined) return;
    this.clearSelection();
    try { await pasteboard.getSystemPasteboard().setData(pasteboard.createData(pasteboard.MIMETYPE_TEXT_PLAIN, text)); }
    catch (error) { if (this.visible) this.onError(error as Error); }
  }

  private selectAll(): void {
    this.selectionMenuVisible = false; this.selection.resolve(0, 0, 0, 0, SelectionMode.All);
  }

  private activateLink(link: LinkInfo): void {
    if (this.selectionValue !== null) this.clearSelection(); else this.onLink(link);
  }

  build() {
    if (this.snapshot !== null && (!this.playbackEnabled || this.snapshot.playbackPrepared)) {
      Stack({ alignContent: Alignment.TopStart }) {
      Stack({ alignContent: Alignment.TopStart }) {
        MarklineLayer({ data: this.snapshot.main, layerWidth: this.snapshot.width,
          layerHeight: this.snapshot.height, revealEnabled: this.revealing(), revealClips: this.playbackFrame?.clips ?? new Float64Array(), onError: this.onError })
        ForEach(this.snapshot!.readingNodes.filter((node: ReadingNode) => node.label.length > 0 && node.block.length === 0 && node.role !== 6), (node: ReadingNode) => {
          MarklineReadingNode({ node: node, hidden: this.revealing() })
        }, (node: ReadingNode) => node.id.toString())
        ForEach(this.snapshot!.images.filter((info: DocumentImage) => info.block.length === 0), (info: DocumentImage) => {
          MarklineImage({ info: info, imageSource: this.imageSource, onError: this.onError,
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
          MarklineHostedBlock({ block: block, playbackFrame: this.playbackFrame, selection: this.selectionValue, selectionColor: this.selectionColor,
            onOffset: (id: string, offset: number): void => { this.blockOffsets.set(id, Math.max(0, offset)); }, source: this.snapshot!.source, onLink: (link: LinkInfo): void => this.activateLink(link),
            searchMatches: this.searchMatches, activeSearchMatch: this.activeSearchMatch,
            revealActiveSearchMatch: this.revealActiveSearchMatch, onRevealSearchMatch: this.onRevealSearchMatch,
            searchHighlight: this.searchHighlight, activeSearchHighlight: this.activeSearchHighlight,
            images: this.snapshot!.images.filter((info: DocumentImage) => info.block === block.info.id),
            imageSource: this.imageSource,
            onImageSize: (info: DocumentImage, width: number, height: number): void => this.imageSize(info, width, height),
            readingNodes: this.snapshot!.readingNodes.filter((node: ReadingNode) => node.label.length > 0 && node.block === block.info.id && node.role !== 6),
            onError: this.onError })
            .position({ x: block.info.frame[0], y: block.info.frame[1] })
        }, (block: MarklineBlockPaint) => block.info.id)
      }.width(this.snapshot.width).height(this.visibleHeight()).clip(true)
      if (this.selectionValue !== null) {
        MarklineSelectionOverlay({ startFrame: this.handleFrame(true), endFrame: this.handleFrame(false),
          layerWidth: this.snapshot.width, layerHeight: this.visibleHeight(), color: this.selectionColor | 0xff000000,
          anchorX: this.selectionMenuX, anchorY: this.selectionMenuY, menuVisible: this.selectionMenuVisible,
          onMenuDismiss: (): void => { this.selectionMenuVisible = false; },
          onCopy: (): void => { this.copySelection(); }, onSelectAll: (): void => this.selectAll(),
          onHandleStart: (start: boolean): void => this.beginHandleDrag(start),
          onHandleMove: (x: number, y: number): void => this.moveHandle(x, y), onHandleEnd: (): void => this.endSelectionDrag() })
      }
      }.width(this.snapshot.width).height(this.visibleHeight()).clip(false)
        .gesture(GestureGroup(GestureMode.Sequence,
          LongPressGesture({ duration: 500 }).tag('markline-selection').onAction((event: GestureEvent): void => this.beginSelection(event)),
          PanGesture().tag('markline-selection').onActionUpdate((event: GestureEvent): void => this.moveSelection(event))
            .onActionEnd((): void => this.endSelectionDrag()).onActionCancel((): void => this.endSelectionDrag()))
          .onCancel((): void => this.endSelectionDrag()))
        .onGestureJudgeBegin((info: GestureInfo, _event: BaseGestureEvent): GestureJudgeResult => {
          if (info.tag === 'markline-selection' && (!this.selectionEnabled || this.revealing())) return GestureJudgeResult.REJECT;
          return GestureJudgeResult.CONTINUE;
        })
        .onTouch((event: TouchEvent): void => {
          if (event.type === TouchType.Up || event.type === TouchType.Cancel) this.endSelectionDrag();
        })
        .accessibilityGroup(this.revealing())
        .accessibilityText(this.revealing() ? (this.playbackFrame?.text ?? '') : '')
        .hitTestBehavior(this.revealing() ? HitTestMode.None : HitTestMode.Default)
        .onVisibleAreaChange([0, 1], (visible: boolean, _ratio: number): void => {
          this.inViewport = visible || (this.playbackEnabled && this.visibleHeight() === 0);
          if (!visible) this.selectionMenuVisible = false;
          this.syncPlayback();
        })
        .onClick((event: ClickEvent): void => {
          if (this.revealing()) return;
          if (this.selectionValue !== null) { this.clearSelection(); return; }
          const source = this.snapshot?.source;
          if (source === undefined) return;
          const link: LinkInfo | null = source.linkAt(event.x, event.y);
          if (link !== null && link !== undefined) this.onLink(link);
        })
    }
  }
}

@Component
struct MarklineHostedBlock {
  @Prop block: MarklineBlockPaint;
  @Prop playbackFrame: PlaybackFrame | null = null;
  @Prop selection: DocumentSelection | null = null;
  @Prop selectionColor: number = 0x663399ff;
  onOffset: (id: string, offset: number) => void = (_id: string, _offset: number): void => {};
  @Prop searchMatches: SearchMatch[] = [];
  @Prop activeSearchMatch: number = -1;
  @Prop revealActiveSearchMatch: boolean = false;
  onRevealSearchMatch: (frame: Float64Array) => void = (_frame: Float64Array): void => {};
  @Prop searchHighlight: number = 0x66ffd54f;
  @Prop activeSearchHighlight: number = 0x99ff9800;
  source: MarklineDocument | null = null;
  onLink: (info: LinkInfo) => void = (): void => {};
  @Prop readingNodes: ReadingNode[] = [];
  @Prop images: DocumentImage[] = [];
  imageSource: (info: DocumentImage) => ResourceStr = (info: DocumentImage): ResourceStr => info.url;
  onImageSize: (info: DocumentImage, width: number, height: number) => void = (): void => {};
  @State private offsetX: number = 0;
  private scroller: Scroller = new Scroller();
  onError: (error: Error) => void = (error: Error): void => { throw error; };

  private revealing(): boolean { return this.playbackFrame !== null && !this.playbackFrame.complete; }
  private chromeClips(): Float64Array {
    const frame = this.playbackFrame;
    return frame !== null && frame.activeBlock === this.block.info.id && frame.chromeClips.length > 0 ? frame.chromeClips : (frame?.clips ?? new Float64Array());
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
      MarklineLayer({ data: this.block.body, layerWidth: this.block.info.frame[2],
        layerHeight: this.block.info.frame[3], offsetX: this.offsetX,
        clipLeft: this.block.info.pinnedWidth, clipTop: this.block.info.headerHeight,
        revealEnabled: this.revealing(), revealClips: this.playbackFrame?.clips ?? new Float64Array(),
        originX: this.block.info.frame[0], originY: this.block.info.frame[1], onError: this.onError }).hitTestBehavior(HitTestMode.None)
      Scroll(this.scroller) {
        Stack({ alignContent: Alignment.TopStart }) {
          ForEach(this.images, (info: DocumentImage) => {
            MarklineImage({ info: info, imageSource: this.imageSource, onSize: this.onImageSize, onError: this.onError,
              revealEnabled: this.revealing(), revealClips: this.playbackFrame?.clips ?? new Float64Array(),
              semanticsProvidedByParent: hasImageReadingLabel(this.readingNodes, info) })
              .position({ x: info.frame[0] - this.block.info.frame[0], y: info.frame[1] - this.block.info.frame[1] })
          }, (info: DocumentImage) => info.sourceStart.toString() + ':' + info.url)
          ForEach(this.readingNodes, (node: ReadingNode) => {
            MarklineReadingNode({ node: node, hidden: this.revealing(),
              originX: this.block.info.frame[0], originY: this.block.info.frame[1] })
          }, (node: ReadingNode) => node.id.toString())
        }.width(Math.max(this.block.info.contentWidth, this.block.info.frame[2]))
          .height(this.block.info.frame[3])
          .onClick((event: ClickEvent): void => {
            const link: LinkInfo | null | undefined = this.source?.linkAt(event.x + this.block.info.frame[0], event.y + this.block.info.frame[1]);
            if (link !== null && link !== undefined) this.onLink(link);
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
      if (this.block.info.pinnedWidth > 0) {
        if (this.block.pinnedBackground !== null) {
          MarklineLayer({ data: this.block.pinnedBackground!, layerWidth: this.block.info.pinnedWidth,
            layerHeight: this.block.info.frame[3], clipTop: this.block.info.headerHeight,
            revealEnabled: this.revealing(), revealClips: this.chromeClips(),
            originX: this.block.info.frame[0], originY: this.block.info.frame[1], onError: this.onError }).hitTestBehavior(HitTestMode.None)
        }
        MarklineLayer({ data: this.block.pinned, layerWidth: this.block.info.pinnedWidth,
          layerHeight: this.block.info.frame[3], clipTop: this.block.info.headerHeight,
          revealEnabled: this.revealing(), revealClips: this.playbackFrame?.clips ?? new Float64Array(),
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
      .accessibilityLevel(this.revealing() ? 'no-hide-descendants' : 'auto')
  }
}

// Transparent semantic bounds share the published Canvas geometry. They live
// inside the same horizontal scroll content, so assistive focus follows it.
@Component
struct MarklineReadingNode {
  @Prop node: ReadingNode;
  @Prop hidden: boolean = false;
  @Prop originX: number = 0;
  @Prop originY: number = 0;

  build() {
    Blank().width(Math.max(0, this.node.frame[2])).height(Math.max(0, this.node.frame[3]))
      .position({ x: this.node.frame[0] - this.originX, y: this.node.frame[1] - this.originY })
      .accessibilityLevel(this.hidden ? 'no-hide-descendants' : 'yes').accessibilityText(this.node.label)
      .hitTestBehavior(HitTestMode.None)
  }
}

@Component
struct MarklineLayer {
  @Prop @Watch('prepare') data: PaintData;
  @Prop layerWidth: number;
  @Prop layerHeight: number;
  @Prop @Watch('draw') offsetX: number = 0;
  @Prop clipLeft: number = 0;
  @Prop clipTop: number = 0;
  @Prop @Watch('draw') revealEnabled: boolean = false;
  @Prop @Watch('draw') revealClips: Float64Array = new Float64Array();
  @Prop originX: number = 0;
  @Prop originY: number = 0;
  onError: (error: Error) => void = (error: Error): void => { throw error; };
  private context: CanvasRenderingContext2D = new CanvasRenderingContext2D(new RenderingContextSettings(true));
  private painter: MarklineCanvas | null = null;
  private generation: number = 0;
  private ready: boolean = false;

  aboutToDisappear(): void {
    this.ready = false; this.generation++;
    this.painter?.dispose(); this.painter = null;
  }

  private async prepare(): Promise<void> {
    if (!this.ready) return;
    const generation = ++this.generation;
    try {
      const next = await MarklineCanvas.create(this.data);
      if (!this.ready || generation !== this.generation) { await next.dispose(); return; }
      const previous = this.painter; this.painter = next;
      this.draw(); await previous?.dispose();
    } catch (error) {
      if (this.ready && generation === this.generation) this.onError(error as Error);
    }
  }

  private draw(): void {
    if (!this.ready || this.painter === null) return;
    this.context.clearRect(0, 0, this.layerWidth, this.layerHeight);
    this.context.save(); this.context.beginPath();
    this.context.rect(this.clipLeft, this.clipTop,
      Math.max(0, this.layerWidth - this.clipLeft), Math.max(0, this.layerHeight - this.clipTop));
    this.context.clip();
    if (this.revealEnabled) {
      this.context.beginPath();
      for (let i = 0; i < this.revealClips.length; i += 4) {
        this.context.rect(this.revealClips[i] - this.originX - this.offsetX,
          this.revealClips[i + 1] - this.originY, this.revealClips[i + 2], this.revealClips[i + 3]);
      }
      this.context.clip();
    }
    this.painter.paint(this.context, this.offsetX); this.context.restore();
  }

  build() {
    Canvas(this.context).width(this.layerWidth).height(this.layerHeight)
      .onReady((): void => { this.ready = true; this.prepare(); })
  }
}
