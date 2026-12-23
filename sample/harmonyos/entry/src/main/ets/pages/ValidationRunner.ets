// Device-only validation host. Normal Demo routes do not enter this page.
import { MarklineDocument, MarklineStream, MarklineStreamSchedulingPolicy, MarklineView, SearchMatch, DocumentImage, CustomViewInfo } from 'markline';
import { loadDemo, DemoRuntime, StabilityCase } from './DemoData';

interface ValidationCase { id: string; markdown: string; }

@Entry
@ComponentV2
struct ValidationRunner {
  @Local private status: string = 'LOADING';
  @Local private document: MarklineDocument | null = null;
  @Local private busy: boolean = true;
  @Local private index: number = 0;
  private runtime: DemoRuntime | null = null;
  private cases: ValidationCase[] = [];
  private whole: MarklineDocument | null = null;
  private current: MarklineDocument | null = null;
  private stream: MarklineStream | null = null;
  private phase: string = 'whole';
  private visible: boolean = false;
  private resolvePaint: (() => void) | null = null;
  private rejectPaint: ((error: Error) => void) | null = null;
  private paintTimer: number = -1;
  private scroller: Scroller = new Scroller();
  private image: (info: DocumentImage) => ResourceStr = (_info: DocumentImage): ResourceStr => $rawfile('demo/card_forest.jpg');

  aboutToAppear(): void { this.visible = true; this.initialize(); }
  aboutToDisappear(): void {
    this.visible = false;
    this.rejectPaint?.(new Error('Validation page closed'));
    this.releaseCase();
  }
  private releaseCase(): void {
    if (this.paintTimer >= 0) { clearTimeout(this.paintTimer); this.paintTimer = -1; }
    this.document = null; this.current?.dispose(); this.current = null;
    this.whole?.dispose(); this.whole = null; this.stream?.dispose(); this.stream = null;
  }
  private async initialize(): Promise<void> {
    try {
      const context = this.getUIContext().getHostContext();
      if (context === undefined) throw new Error('Missing validation context');
      this.runtime = await loadDemo((path: string): Promise<Uint8Array> => context.resourceManager.getRawFileContent(path));
      if (!this.visible) return;
      this.cases = this.runtime.catalog.stability.map((entry: StabilityCase): ValidationCase => ({ id: entry.id, markdown: entry.markdown }));
      for (const batch of this.runtime.catalog.benchmark.batches) this.cases.push({ id: batch.id, markdown: batch.paragraphs.join('\n\n') });
      this.cases.push({ id: 'large', markdown: this.runtime.catalog.large });
      this.cases.push({ id: 'profile', markdown: this.runtime.catalog.profile });
      await this.wholeCase();
    } catch (error) { this.fail(error as Error); }
  }
  private fail(error: Error): void {
    this.busy = false; this.status = 'FAIL ' + error.message;
    console.error('MLVALID ' + JSON.stringify({ status: 'FAIL', index: this.index, error: error.message }));
    this.rejectPaint?.(error);
  }
  private show(document: MarklineDocument): Promise<void> {
    return new Promise<void>((resolve, reject): void => {
      this.resolvePaint = resolve; this.rejectPaint = reject;
      this.paintTimer = setTimeout((): void => { this.resolvePaint = null; this.rejectPaint = null; reject(new Error('Paint preparation timeout')); }, 15000);
      this.document = document;
    });
  }
  private painted(): void {
    if (this.resolvePaint === null) return;
    const resolve = this.resolvePaint; this.resolvePaint = null; this.rejectPaint = null;
    if (this.paintTimer >= 0) { clearTimeout(this.paintTimer); this.paintTimer = -1; }
    resolve();
  }
  private async wholeCase(): Promise<void> {
    if (this.runtime === null) return;
    this.releaseCase(); this.busy = true; this.phase = 'whole';
    const entry = this.cases[this.index]; this.status = 'BUILD ' + entry.id;
    const started: number = Date.now();
    const document = await this.runtime.engine.build(entry.markdown, this.runtime.options(300));
    if (!this.visible) { document.dispose(); return; }
    const buildMs: number = Date.now() - started;
    this.whole = document; await this.show(document);
    this.status = 'READY ' + entry.id + ' whole'; this.busy = false;
    console.info('MLVALID ' + JSON.stringify({ id: entry.id, phase: 'whole', buildMs: buildMs, width: document.info.width, height: document.info.height, textLength: document.info.text.length, buildAndMountMs: Date.now() - started }));
  }
  private scalarEnd(source: string, begin: number, count: number): number {
    let end: number = begin;
    for (let i = 0; i < count && end < source.length; i++) {
      const value: number = source.charCodeAt(end++);
      if (value >= 0xd800 && value <= 0xdbff && end < source.length) end++;
    }
    return end;
  }
  private async streamCase(): Promise<void> {
    if (this.runtime === null || this.whole === null) return;
    this.busy = true; this.phase = 'stream';
    const entry = this.cases[this.index]; this.status = 'STREAM ' + entry.id;
    this.stream = await this.runtime.engine.createStream(this.runtime.options(300), MarklineStreamSchedulingPolicy.Adaptive);
    const sizes: number[] = [1, 2, 5, 11, 97, 257, 1024, 4096];
    let offset: number = 0; let step: number = 0; let publications: number = 0;
    while (offset < entry.markdown.length && this.visible) {
      const end: number = this.scalarEnd(entry.markdown, offset, sizes[step++ % sizes.length]);
      this.stream.setBuildDemand(true);
      const update = await this.stream.append(entry.markdown.substring(offset, end)); offset = end;
      if (update.document !== null) {
        const old = this.current; this.current = update.document; publications++;
        if (step % 4 === 0) await this.show(this.current);
        old?.dispose();
      }
    }
    if (!this.visible) return;
    const final = await this.stream.finish();
    if (final.document === null) throw new Error(entry.id + ' missing final publication');
    const old = this.current; this.current = final.document;
    const whole = this.whole.info; const streamed = this.current.info;
    if (this.current.source !== entry.markdown || streamed.text !== whole.text || Math.abs(streamed.height - whole.height) > 0.001) throw new Error(entry.id + ' whole/stream document mismatch');
    await this.show(this.current); old?.dispose();
    this.status = 'READY ' + entry.id + ' stream'; this.busy = false;
    console.info('MLVALID ' + JSON.stringify({ id: entry.id, phase: 'stream', chunks: step, publications: publications, width: streamed.width, height: streamed.height, textLength: streamed.text.length, sourceMatches: true, textMatches: true, heightMatches: true }));
  }
  private async next(): Promise<void> {
    if (this.busy) return;
    try {
      if (this.phase === 'whole') await this.streamCase();
      else if (++this.index < this.cases.length) await this.wholeCase();
      else { this.releaseCase(); this.status = 'DONE'; console.info('MLVALID ' + JSON.stringify({ status: 'DONE', cases: this.cases.length })); }
    } catch (error) { this.fail(error as Error); }
  }
  build() {
    Column({ space: 4 }) {
      Text(this.status).fontSize(12).height(28).id('validation-status')
      Row({ space: 8 }) {
        Button('Next').enabled(!this.busy).onClick((): void => { this.next(); })
        Button('Skip').enabled(!this.busy).onClick((): void => { if (++this.index < this.cases.length) this.wholeCase().catch((error: Error): void => this.fail(error)); else this.status = 'DONE'; })
        Button('Top').onClick((): void => { this.scroller.scrollTo({ xOffset: 0, yOffset: 0, animation: false }); })
        Button('Middle').onClick((): void => { this.scroller.scrollTo({ xOffset: 0, yOffset: Math.max(0, (this.document?.info.height ?? 0) / 2 - 250), animation: false }); })
        Button('Bottom').onClick((): void => { this.scroller.scrollEdge(Edge.Bottom); })
      }.height(44)
      Scroll(this.scroller) {
        if (this.document !== null && this.runtime !== null) {
          MarklineView({ document: this.document, imageSource: this.image,
            customViewBuilder: (info: CustomViewInfo) => { Text(info.attributes['content'] ?? 'Badge').fontSize(13).backgroundColor('#d9f3e8').width('100%').height('100%'); },
            onSearchResults: (_matches: SearchMatch[]): void => this.painted(),
            onError: (error: Error): void => this.fail(error) })
        }
      }.width(300).height(500).scrollBar(BarState.Off).id('validation-viewport').clip(true)
    }.width('100%').height('100%').alignItems(HorizontalAlign.Center).backgroundColor('#ffffff')
  }
}
