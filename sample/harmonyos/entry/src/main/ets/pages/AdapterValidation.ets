import { DemoContainerSlot, demoFactory, demoCardElement } from './DemoCustomElements';
//
//  Index.ets
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import { MarklineEngine, MarklineDocument, MarklineStream, MarklineUpdate, MarklineStreamRenderStatus,
  BuildOptions, CustomElementHost, CustomElementRegistration, CustomElementProvider, CustomElementPreparation, CustomElementContext, CustomElementStatus, PreparedCustomElement, DocumentImage, LinkInfo, PlaybackFrame, MarklineView, MarklineSelectionScrollHost, MarklineSelectionAction, MarklineSelectionController, CustomElementSize, CustomElementRequest } from 'markline';
import { SearchNavigationSample } from '../components/SearchNavigation';
import { SAMPLE_SOURCE, BUSINESS_CARD_SOURCE, CUSTOM_VIEW_SOURCE, longSearchSource } from './SampleContent';

function measureBadge(_attributes: Record<string,string>, context: CustomElementContext): CustomElementSize {
  const width: number = context.layout.maxWidth > 0 ? Math.min(100,context.layout.maxWidth) : 100;
  return { width: width, height: context.layout.fontSize + 8, depth: 4 };
}

enum ExampleMode { Whole, Stream, Search, Playback, Summary, Cards, Attachments }

@Entry
@Component
struct AdapterValidation {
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
  private selectionController: MarklineSelectionController = new MarklineSelectionController();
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
    this.selectionController.dispose();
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
    this.selectionController.dispose(); this.selectionController = new MarklineSelectionController();
    this.playbackSession++; this.playbackPaused = false;
    this.playbackFinal = mode !== ExampleMode.Stream; this.follow = true;
    const options: BuildOptions = { width: this.contentWidth, fontFamily: 'Body',
      layoutStyle: { codeLanguage: true, codeCopyButton: true } };
    if (mode === ExampleMode.Cards) options.customElements = [this.cardDefinition()];
    if (mode === ExampleMode.Attachments) options.customElements = [CustomElementRegistration.tag('badge',new CustomElementProvider((request:CustomElementRequest,context:CustomElementContext):CustomElementPreparation=>new CustomElementPreparation(CustomElementStatus.Ready,PreparedCustomElement.hostedView(measureBadge(request.attributes,context),demoFactory((info:CustomElementHost):void=>{this.customViewChrome(info);})))))];
    try {
      if (mode === ExampleMode.Stream) {
        const stream: MarklineStream = await engine.createStream(options);
        if (!this.visible || generation !== this.generation) { stream.dispose(); return; }
        this.stream = stream; this.sent = 0; this.elapsed = 0; this.lastTick = Date.now();
        this.document?.dispose(); this.document = null;
        this.playing = true; this.schedule(generation);
      } else {
        const source: string = mode === ExampleMode.Attachments ? CUSTOM_VIEW_SOURCE : (mode === ExampleMode.Cards ? BUSINESS_CARD_SOURCE : (mode === ExampleMode.Search ? longSearchSource() : SAMPLE_SOURCE));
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
      const pending = stream.append(SAMPLE_SOURCE.substring(this.sent, next));
      pending.then((update: MarklineUpdate): void => this.receiveStreamUpdate(update, generation),
        (error: Error): void => { if (this.visible && generation === this.generation) this.report(error); });
      this.sent = next;
      this.status = `${this.sent}/${SAMPLE_SOURCE.length} source units`;
      if (this.sent === SAMPLE_SOURCE.length) {
        const final: MarklineUpdate = await stream.finish();
        this.receiveStreamUpdate(final, generation);
        if (!this.visible || generation !== this.generation) return;
        if (final.published) { this.playbackFinal = true; this.status = 'Source received'; }
        this.stopStream();
      }
    } catch (error) {
      if (generation === this.generation) { this.stopStream(); this.report(error as Error); }
    } finally {
      if (this.pendingTick === generation) this.pendingTick = -1;
      this.schedule(generation);
    }
  }

  private receiveStreamUpdate(update: MarklineUpdate, generation: number): void {
    const document = update.document;
    if (!this.visible || generation !== this.generation) { document?.dispose(); return; }
    if (document !== null) this.publish(document);
    else if (update.status === MarklineStreamRenderStatus.BuildFailed) this.status = 'Stream build failed';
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

  private cardDefinition(): CustomElementRegistration {
    const opening: string = '<markdown>'; const closing: string = '</markdown>';
    const index: number = BUSINESS_CARD_SOURCE.indexOf(opening);
    const start: number = index + opening.length;
    const end: number = BUSINESS_CARD_SOURCE.indexOf(closing, start);
    if (index < 0 || end < start) throw new Error('Missing business Markdown slot');
    return demoCardElement(BUSINESS_CARD_SOURCE.substring(start,end),{top:140,left:12,bottom:56,right:12},demoFactory((info:CustomElementHost):void=>{this.cardElement(info);}));
  }

  @Builder private cardElement(info:CustomElementHost) {
    Stack({alignContent:Alignment.TopStart}) {
      Stack() {this.cardChrome(info,DemoContainerSlot.Top)}.width(info.rect.width).height(info.markdownRect.y)
      Stack() {this.cardChrome(info,DemoContainerSlot.Bottom)}.width(info.rect.width).height(info.rect.height-info.markdownRect.y-info.markdownRect.height)
        .position({x:0,y:info.markdownRect.y+info.markdownRect.height})
    }.width(info.rect.width).height(info.rect.height)
  }

  @Builder
  private cardChrome(_info: CustomElementHost, slot: DemoContainerSlot) {
    if (slot === DemoContainerSlot.Top) {
      Scroll() {
        Row() {
          ForEach([1, 2, 3], (index: number) => {
            Column() {
              Image($rawfile('markline-image.png')).width(128).height(80).objectFit(ImageFit.Cover)
                .accessibilityText('Gallery photo ' + index)
              Text('Photo ' + index)
            }.padding(8)
          }, (index: number): string => index.toString())
        }
      }.scrollable(ScrollDirection.Horizontal).scrollBar(BarState.Off).width('100%').height('100%')
    } else if (slot === DemoContainerSlot.Bottom) {
      Row({ space: 16 }) {
        Button('Details').onClick((): void => { this.status = 'Card details'; })
        Button('Save').onClick((): void => { this.status = 'Card saved'; })
      }.width('100%').height('100%').justifyContent(FlexAlign.SpaceEvenly)
    }
  }

  @Builder
  private customViewChrome(info: CustomElementHost) {
    Button(info.request.attributes['title'] ?? info.request.tag).fontSize(12).backgroundColor('#ec4899')
      .width('100%').height('100%')
      .onClick((): void => { this.status = 'Custom view: ' + (info.request.attributes['title'] ?? info.request.tag); })
  }

  private async selectAllText(): Promise<void> {
    const controller = this.selectionController;
    const accepted = await controller.selectAllText();
    if (!this.visible || controller !== this.selectionController) return;
    this.status = accepted ? 'Selected: ' + controller.selectedText.split('\n')[0] : 'Selection unavailable';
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
      Row({ space: 8 }) {
        Button('Summary').onClick((): void => { this.show(ExampleMode.Summary); })
        Button('Cards').onClick((): void => { this.show(ExampleMode.Cards); })
        Button('Attachments').onClick((): void => { this.show(ExampleMode.Attachments); })
        Button('Select all').onClick((): void => { this.selectAllText(); })
        Button('Clear').onClick((): void => { this.selectionController.clearSelection(); this.status = 'Selection cleared'; })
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
                selectionController: this.selectionController,
                selectionActions: [new MarklineSelectionAction('review', 'Review')],
                onSelectionAction: (_identifier: string, text: string): void => { this.status = 'Reviewed selection: ' + text.split('\n')[0]; },
                summaryLineLimit: this.mode === ExampleMode.Summary ? 3 : 0,
                playbackEnabled: this.mode === ExampleMode.Stream || this.mode === ExampleMode.Playback,
                playbackPaused: this.playbackPaused, playbackFinal: this.playbackFinal, playbackRate: 60,
                onPlaybackChanged: (frame: PlaybackFrame, height: number): void => this.followPlayback(frame, height),
                onBuildDemandChanged: (needed: boolean): void => { this.stream?.setBuildDemand(needed); },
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
