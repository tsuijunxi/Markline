// Explicit device benchmark route; SDK hot paths contain no timing probes.
import { MarklineDocument, MarklineView, SearchMatch } from 'markline';
import { FrameCallback } from '@ohos.arkui.UIContext';
import { loadDemo, DemoRuntime } from './DemoData';
class FollowingFrame extends FrameCallback {
  private done: () => void;
  constructor(done: () => void) { super(); this.done = done; }
  onFrame(_time: number): void { this.done(); }
  onIdle(_remaining: number): void {}
}
@Entry
@ComponentV2
struct PerformanceRunner {
  @Local private status: string = 'LOADING';
  @Local private document: MarklineDocument | null = null;
  private runtime: DemoRuntime | null = null;
  private index: number = 0;
  private iteration: number = 0;
  private visible: boolean = false;
  private timer: number = -1;
  private mountAt: number = 0;
  private buildMs: number = 0;
  private observed: boolean = false;
  aboutToAppear(): void { this.visible = true; this.initialize(); }
  aboutToDisappear(): void { this.visible = false; if (this.timer >= 0) clearTimeout(this.timer); this.document?.dispose(); this.document = null; }
  private async initialize(): Promise<void> {
    try {
      const context = this.getUIContext().getHostContext();
      if (context === undefined) throw new Error('No context');
      this.runtime = await loadDemo((path: string): Promise<Uint8Array> => context.resourceManager.getRawFileContent(path));
      this.next();
    } catch (error) { this.status = 'FAIL ' + (error as Error).message; }
  }
  private next(): void {
    if (!this.visible || this.runtime === null) return;
    this.document?.dispose(); this.document = null;
    if (this.index >= this.runtime.catalog.benchmark.batches.length) { this.status = 'DONE'; console.info('MLPERF {"status":"DONE"}'); return; }
    this.status = 'BASE ' + this.runtime.catalog.benchmark.batches[this.index].id + ' ' + this.iteration;
    this.timer = setTimeout((): void => { this.buildNext(); }, 2000);
  }
  private async buildNext(): Promise<void> {
    if (this.runtime === null || !this.visible) return;
    try {
      const source: string = this.runtime.catalog.benchmark.batches[this.index].paragraphs.join('\n\n');
      const start: number = Date.now();
      const document = await this.runtime.engine.build(source, this.runtime.options(300));
      if (!this.visible) { document.dispose(); return; }
      this.buildMs = Date.now() - start; this.observed = false; this.mountAt = Date.now(); this.document = document;
    } catch (error) { this.status = 'FAIL ' + (error as Error).message; }
  }
  private ready(): void {
    if (this.observed || this.document === null || this.runtime === null || !this.visible) return;
    this.observed = true;
    this.getUIContext().postFrameCallback(new FollowingFrame((): void => {
      if (!this.visible || this.document === null || this.runtime === null) return;
      const batch = this.runtime.catalog.benchmark.batches[this.index];
      console.info('MLPERF ' + JSON.stringify({ id: batch.id, iteration: this.iteration, buildMs: this.buildMs, mountToFollowingFrameMs: Date.now() - this.mountAt, height: this.document.info.height, sourceUTF16: batch.paragraphs.join('\n\n').length }));
      this.status = 'READY ' + batch.id + ' ' + this.iteration;
      this.timer = setTimeout((): void => { if (++this.iteration === 6) { this.iteration = 0; this.index++; } this.next(); }, 3000);
    }));
  }
  build() {
    Column() {
      Text(this.status).fontSize(12).height(28)
      Scroll() { if (this.document !== null) { MarklineView({ document: this.document, onSearchResults: (_matches: SearchMatch[]): void => this.ready(), onError: (error: Error): void => { this.status = 'FAIL ' + error.message; } }) } }
        .width(300).height(500).scrollBar(BarState.Off)
    }.width('100%').height('100%').alignItems(HorizontalAlign.Center).backgroundColor('#ffffff')
  }
}
