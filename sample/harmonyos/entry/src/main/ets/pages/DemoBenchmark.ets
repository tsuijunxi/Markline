import { MarklineDocument, MarklineView, SearchMatch } from 'markline';
import { FrameCallback } from '@ohos.arkui.UIContext';
import { demoRuntime, DemoRuntime, BenchmarkBatch } from './DemoData';

class BenchmarkFrame extends FrameCallback {
  private ready: () => void;
  constructor(ready: () => void) { super(); this.ready = ready; }
  onFrame(_time: number): void { this.ready(); }
  onIdle(_remaining: number): void {}
}
@Entry
@Component
struct DemoBenchmark {
  @State private selected: number = 0;
  @State private source: string = '';
  @State private document: MarklineDocument | null = null;
  @State private native: boolean = true;
  @State private running: boolean = false;
  @State private status: string = '选择文本后点击开始';
  @State private results: string[] = [];
  @State private session: number = 0;
  @State private contentWidth: number = 320;
  private runtime: DemoRuntime = demoRuntime();
  private visible: boolean = false;
  private generation: number = 0;
  private mountedAt: number = 0;
  private preparedMs: number = 0;
  private observed: boolean = false;
  private order: boolean[] = [];
  private turn: number = 0;
  private frame: BenchmarkFrame | null = null;
  aboutToAppear(): void { this.visible = true; }
  aboutToDisappear(): void { this.visible = false; this.generation++; this.document?.dispose(); this.document = null; }
  private async run(): Promise<void> {
    if (this.running) return;
    this.running = true; this.results = []; this.status = '正在测量'; this.turn = 0;
    this.order = this.native ? [false, true] : [true, false];
    this.source = this.runtime.catalog.benchmark.batches[this.selected].paragraphs.join('\n\n');
    await this.next();
  }
  private async next(): Promise<void> {
    const token: number = ++this.generation;
    try {
      const native: boolean = this.order[this.turn];
      const start: number = Date.now();
      let document: MarklineDocument | null = null;
      if (native) document = await this.runtime.engine.build(this.source, this.runtime.options(this.contentWidth));
      if (!this.visible || token !== this.generation) { document?.dispose(); return; }
      this.preparedMs = Date.now() - start;
      const old = this.document; this.document = document; old?.dispose();
      this.native = native; this.observed = false; this.mountedAt = Date.now(); this.session++;
      // ArkUI Text's layout is asynchronous; onAreaChange observes completion.
      // Markline's exported build duration excludes host snapshot preparation.
    } catch (error) { if (this.visible) { this.status = (error as Error).message; this.running = false; } }
  }
  private ready(): void {
    if (!this.running || this.observed || !this.visible) return;
    this.observed = true;
    const token: number = this.generation;
    const preparation: string = this.native ? `C++ 全文排版 ${this.preparedMs} ms` : `ArkUI 布局观察 ${Date.now() - this.mountedAt} ms`;
    this.frame = new BenchmarkFrame((): void => {
      if (!this.visible || token !== this.generation) return;
      this.results = this.results.concat([`${this.native ? 'Markline' : 'ArkUI Text'}：${preparation}\n挂载→后续帧回调代理 ${Date.now() - this.mountedAt} ms\n可见 CPU 绘制：当前 ArkUI 绑定未提供独立探针`]);
      this.turn++;
      if (this.turn < this.order.length) this.next(); else { this.running = false; this.status = '已完成（单次观察，不作为统计结论）'; }
    });
    this.getUIContext().postFrameCallback(this.frame);
  }
  build() {
    Column({ space: 8 }) {
      Row({ space: 12 }) {
        Button('返回').onClick((): void => { this.getUIContext().getRouter().back(); })
        Text('文字性能对比（三个口径）').fontSize(18).layoutWeight(1)
      }
      Select(this.runtime.catalog.benchmark.batches.map((batch: BenchmarkBatch): SelectOption => { return { value: batch.title }; }))
        .selected(this.selected).value(this.runtime.catalog.benchmark.batches[this.selected].title).enabled(!this.running)
        .onSelect((index: number): void => { this.selected = index; })
      Button('开始对比').enabled(!this.running).onClick((): void => { this.run(); })
      Text(this.status).fontSize(12)
      Text('字体已在首页载入；C++ build 与 ArkUI 布局观察不是相同层级。帧回调仅为代理，不等于 GPU 完成或实际显示。UITextView / YYText 不适用于本平台。CPU 绘制指标暂缺，不填零。').fontSize(11)
      ForEach(this.results, (result: string) => { Text(result).fontSize(12).width('100%') })
      Scroll() {
        Column() {
        ForEach([this.session], (_session: number) => {
          if (this.native) {
            MarklineView({ document: this.document,
              onSearchResults: (_matches: SearchMatch[]): void => this.ready(),
              onError: (error: Error): void => { this.status = error.message; this.running = false; } })
          } else {
            Text(this.source).fontFamily('MarklineDemoBody').fontSize(16).width('100%').onAreaChange((): void => this.ready())
          }
        }, (session: number): string => session.toString())
        }
      }.layoutWeight(1).width('100%')
    }.width('100%').height('100%').padding(16).backgroundColor('#ffffff')
      .onAreaChange((_old: Area, area: Area): void => { this.contentWidth = Math.max(1, Number(area.width) - 32); })
  }
}
