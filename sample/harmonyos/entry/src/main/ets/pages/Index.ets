//
//  Index.ets
//  Markline
//
//  Created on 12/20/2026.
//

import { MarklineEngine, MarklineDocument, MarklineStream, MarklineUpdate,
  BuildOptions, DocumentImage, LinkInfo, PlaybackFrame, MarklineView, MarklineSelectionScrollHost } from 'markline';
import { SearchNavigationSample } from '../components/SearchNavigation';
import { SAMPLE_SOURCE, longSearchSource } from './SampleContent';

enum ExampleMode { Whole, Stream, Search, Playback }

@Entry
@Component
struct Index {
  @State private document: MarklineDocument | null = null;
  @State private ready: boolean = false;
  @State private mode: ExampleMode = ExampleMode.Whole;
  @State private playing: boolean = false;
  @State private playbackPaused: boolean = false;
  @State private playbackFinal: boolean = true;
  @State private playbackSession: number = 0;
  private follow: boolean = true;
  private followTimer: number = -1;
  @State private status: string = 'Loading font';
  @State private contentWidth: number = 0;
  private engine: MarklineEngine | null = null;
  private stream: MarklineStream | null = null;
  private generation: number = 0;
  private visible: boolean = false;
  private timer: number = -1;
  private pendingTick: number = -1;
  private sent: number = 0;
  private elapsed: number = 0;
  private lastTick: number = 0;
  private scroller: Scroller = new Scroller();
  private viewportHeight: number = 0;
  private selectionScroll: MarklineSelectionScrollHost = {
    viewport: (): Float64Array => new Float64Array([0, this.scroller.currentOffset().yOffset, this.contentWidth, this.viewportHeight]),
    scrollBy: (deltaY: number): boolean => {
      if (!this.visible || (deltaY < 0 && this.scroller.currentOffset().yOffset <= 0) || (deltaY > 0 && this.scroller.isAtEnd())) return false;
      this.follow = false; this.scroller.scrollBy(0, deltaY); return true;
    }
  };

  aboutToAppear(): void { this.visible = true; this.initialize(); }

  aboutToDisappear(): void {
    this.visible = false; this.generation++; this.stopStream();
    this.document?.dispose(); this.document = null;
    this.engine?.dispose(); this.engine = null; this.ready = false;
  }

  private async initialize(): Promise<void> {
    const generation = this.generation;
    try {
      const context = this.getUIContext().getHostContext();
      if (context === undefined) throw new Error('Host context unavailable');
      const data: Uint8Array = await context.resourceManager.getRawFileContent('fonts/Roboto-Regular.ttf');
      const engine: MarklineEngine = await MarklineEngine.create([{ family: 'Body', data: data }]);
      if (!this.visible || generation !== this.generation) { engine.dispose(); return; }
      this.engine = engine; this.ready = true;
      if (this.contentWidth > 0) this.show(ExampleMode.Whole);
    } catch (error) { if (generation === this.generation) this.report(error as Error); }
  }

  private report(error: Error): void { if (this.visible) this.status = error.message; }

  private publish(document: MarklineDocument): void {
    const previous = this.document; this.document = document; previous?.dispose();
  }

  private stopStream(): void {
    if (this.timer >= 0) { clearTimeout(this.timer); this.timer = -1; }
    if (this.followTimer >= 0) { clearTimeout(this.followTimer); this.followTimer = -1; }
    this.playing = false; this.stream?.dispose(); this.stream = null;
  }

  private async show(mode: ExampleMode): Promise<void> {
    const engine = this.engine;
    if (!this.visible || engine === null || this.contentWidth <= 0) return;
    const generation = ++this.generation;
    this.stopStream(); this.mode = mode; this.status = 'Preparing';
    this.playbackSession++; this.playbackPaused = false;
    this.playbackFinal = mode !== ExampleMode.Stream; this.follow = true;
    const options: BuildOptions = { width: this.contentWidth, fontFamily: 'Body' };
    try {
      if (mode === ExampleMode.Stream) {
        const stream: MarklineStream = await engine.createStream(options);
        if (!this.visible || generation !== this.generation) { stream.dispose(); return; }
        this.stream = stream; this.sent = 0; this.elapsed = 0; this.lastTick = Date.now();
        this.document?.dispose(); this.document = null;
        this.playing = true; this.schedule(generation);
      } else {
        const source: string = mode === ExampleMode.Search ? longSearchSource() : SAMPLE_SOURCE;
        const document: MarklineDocument = await engine.build(source, options);
        if (!this.visible || generation !== this.generation) { document.dispose(); return; }
        this.publish(document); this.status = 'Ready';
        this.scroller.scrollTo({ xOffset: 0, yOffset: 0, animation: false });
      }
    } catch (error) { if (generation === this.generation) this.report(error as Error); }
  }

  // Source arrival is separate from display-paced glyph playback.
  // Auto-follow remains a sample concern, outside the SDK.
  private schedule(generation: number): void {
    if (!this.playing || generation !== this.generation || this.pendingTick === generation) return;
    this.timer = setTimeout((): void => { this.timer = -1; this.tick(generation); }, 16);
  }

  private async tick(generation: number): Promise<void> {
    const stream = this.stream;
    if (!this.visible || !this.playing || generation !== this.generation || stream === null) return;
    const now: number = Date.now();
    this.elapsed += Math.max(0, Math.min(250, now - this.lastTick)); this.lastTick = now;
    const next: number = Math.min(SAMPLE_SOURCE.length, this.sent + 16, Math.floor(this.elapsed * 0.06));
    if (next <= this.sent) { this.schedule(generation); return; }
    this.pendingTick = generation;
    try {
      const update: MarklineUpdate = await stream.append(SAMPLE_SOURCE.substring(this.sent, next));
      if (!this.visible || generation !== this.generation) { update.document.dispose(); return; }
      this.sent = next; this.publish(update.document);
      this.status = `${this.sent}/${SAMPLE_SOURCE.length} source units`;
      if (this.sent === SAMPLE_SOURCE.length) {
        const final: MarklineUpdate = await stream.finish();
        if (!this.visible || generation !== this.generation) { final.document.dispose(); return; }
        this.publish(final.document); this.playbackFinal = true; this.status = 'Source received'; this.stopStream();
      }
    } catch (error) {
      if (generation === this.generation) { this.stopStream(); this.report(error as Error); }
    } finally {
      if (this.pendingTick === generation) this.pendingTick = -1;
      this.schedule(generation);
    }
  }

  private followPlayback(_frame: PlaybackFrame, _height: number): void {
    if (!this.follow || this.followTimer >= 0) return;
    const generation: number = this.generation;
    // Wait for the view height update before scrolling its parent.
    this.followTimer = setTimeout((): void => {
      this.followTimer = -1;
      if (this.visible && this.follow && generation === this.generation) this.scroller.scrollEdge(Edge.Bottom);
    }, 16);
  }

  private imageSource(info: DocumentImage): ResourceStr {
    if (info.url === 'https://example.test/markline-inline.png' ||
        info.url === 'https://example.test/markline-table.png') return $rawfile('markline-image.png');
    return info.url;
  }

  build() {
    Column({ space: 8 }) {
      Row({ space: 8 }) {
        Button('Whole').onClick((): void => { this.show(ExampleMode.Whole); })
        Button('Play').onClick((): void => { this.show(ExampleMode.Playback); })
        Button('Stream').onClick((): void => { this.show(ExampleMode.Stream); })
        Button('Search').onClick((): void => { this.show(ExampleMode.Search); })
      }.enabled(this.ready && this.contentWidth > 0)
      if (this.mode === ExampleMode.Stream || this.mode === ExampleMode.Playback) {
        Button(this.playbackPaused ? 'Resume' : 'Pause')
          .onClick((): void => { this.playbackPaused = !this.playbackPaused; })
      }
      Text(this.status).fontSize(12)
      if (this.mode === ExampleMode.Search) {
        SearchNavigationSample({ document: this.document,
          imageSource: (info: DocumentImage): ResourceStr => this.imageSource(info),
          onLink: (info: LinkInfo): void => { this.status = 'Opened ' + info.url; },
          onError: (error: Error): void => this.report(error) }).layoutWeight(1)
      } else {
        Scroll(this.scroller) {
          Column() {
            ForEach([this.playbackSession], (_session: number) => {
              MarklineView({ document: this.document, selectionScrollHost: this.selectionScroll,
                playbackEnabled: this.mode === ExampleMode.Stream || this.mode === ExampleMode.Playback,
                playbackPaused: this.playbackPaused, playbackFinal: this.playbackFinal, playbackRate: 60,
                onPlaybackChanged: (frame: PlaybackFrame, height: number): void => this.followPlayback(frame, height),
                onPlaybackComplete: (): void => { this.status = 'Finished'; },
                imageSource: (info: DocumentImage): ResourceStr => this.imageSource(info),
                onLink: (info: LinkInfo): void => { this.status = 'Opened ' + info.url; },
                onError: (error: Error): void => this.report(error) })
            }, (session: number): string => session.toString())
          }
        }.onTouch((event: TouchEvent): void => { if (event.type === TouchType.Down) this.follow = false; })
          .layoutWeight(1).scrollable(ScrollDirection.Vertical)
          .onAreaChange((_old: Area, area: Area): void => { this.viewportHeight = Number(area.height); })
      }
    }.width('100%').height('100%').padding(16)
      .onAreaChange((_old: Area, area: Area): void => {
        const width: number = Math.max(0, Number(area.width) - 32);
        if (width > 0 && Math.abs(width - this.contentWidth) > 0.5) {
          this.contentWidth = width;
          if (this.ready) this.show(this.mode);
        }
      })
  }
}
