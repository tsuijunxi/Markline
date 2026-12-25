import { DemoContainerSlot, demoFactory } from './DemoCustomElements';
import { FrameCallback } from '@ohos.arkui.UIContext';
import { pasteboard } from '@kit.BasicServicesKit';
import { MarklineDocument, MarklineStream, MarklineUpdate, MarklineStreamRenderStatus, MarklineView,
  CustomElementHost, PlaybackFrame, DocumentImage, LinkInfo, MarklineSelectionController, MarklineSelectionScrollHost } from 'markline';
import { DemoRuntime, demoRuntime, ChatTurn } from './DemoData';
import { SearchNavigationSample } from '../components/SearchNavigation';

interface Route { id: string; title: string; }
@ObservedV2
class DemoMessage {
  readonly id: number;
  readonly question: string;
  readonly answer: string;
  @Trace document: MarklineDocument | null = null;
  stream: MarklineStream | null = null;
  finishing: Promise<void> | null = null;
  readonly selection: MarklineSelectionController = new MarklineSelectionController();
  @Trace source: string = '';
  contentTop: number = 0;
  parentTop: number = 0;
  scrollHost: MarklineSelectionScrollHost | null = null;
  @Trace final: boolean = true;
  @Trace status: string = '';
  disposed: boolean = false;
  stopRequested: boolean = false;
  autoQueued: boolean = false;
  constructor(id: number, question: string, answer: string) { this.id = id; this.question = question; this.answer = answer; }
  dispose(): void {
    if (this.disposed) return;
    this.disposed = true;
    const stream = this.stream; this.stream = null;
    const document = this.document; this.document = null;
    stream?.dispose(); document?.dispose(); this.selection.dispose();
  }
}

// Demo-only follow scheduling; the SDK owns no chat scrolling policy.
class FollowFrameCallback extends FrameCallback {
  private advance: (time: number) => void;
  constructor(advance: (time: number) => void) { super(); this.advance = advance; }
  onFrame(time: number): void { this.advance(time); }
  onIdle(_time: number): void {}
}

@Entry
@ComponentV2
struct DemoReader {
  @Local private resizing: boolean = false;
  @Local private title: string = '';
  @Local private entryId: string = '';
  @Local private messages: DemoMessage[] = [];
  @Local private status: string = '';
  @Local private contentWidth: number = 0;
  @Local private paused: boolean = false;
  @Local private smooth: boolean = true;
  @Local private expanded: boolean = false;
  @Local private favorite: boolean = false;
  @Local private searching: boolean = false;
  @Local private searchDocument: MarklineDocument | null = null;
  @Local private input: string = '';
  @Local private automatic: boolean = false;
  @Local private following: boolean = true;
  private runtime: DemoRuntime = demoRuntime();
  // Stable callbacks keep diagnostic counter refreshes out of SDK view inputs.
  private imageResolver: (info: DocumentImage) => ResourceStr = (info: DocumentImage): ResourceStr => this.runtime.image(info);

  private visible: boolean = false;
  private generation: number = 0;
  private nextId: number = 0;
  private turn: number = 0;
  private sent: number = 0;
  @Local private chunks: number = 0;
  @Local private published: number = 0;
  @Local private waitMs: number = 0;
  @Local private frames: number = 0;
  private timer: number = -1;
  private followPosted: boolean = false;
  private followTime: number = -1;
  private scrollContentHeight: number = 0;
  private followFrame: FollowFrameCallback = new FollowFrameCallback((time: number): void => this.advanceFollow(time));
  private autoTimer: number = -1;
  private sending: boolean = false;
  private scroller: Scroller = new Scroller();
  private viewportHeight: number = 0;
  private active: DemoMessage | null = null;
  private isStream(): boolean { return this.entryId === 'stream' || this.entryId === 'profile'; }
  aboutToAppear(): void {
    this.visible = true;
    const route: Route = this.getUIContext().getRouter().getParams() as Route;
    this.entryId = route.id; this.title = route.title;
  }
  aboutToDisappear(): void {
    this.visible = false; this.generation++; this.stopTimer();
    this.followTime = -1;
    if (this.autoTimer >= 0) clearTimeout(this.autoTimer);
    for (const message of this.messages) message.dispose();
    this.messages = []; this.searchDocument?.dispose(); this.searchDocument = null;
  }
  private stopTimer(): void { if (this.timer >= 0) { clearTimeout(this.timer); this.timer = -1; } }
  private refresh(): void { this.messages = this.messages.slice(); }
  private async load(): Promise<void> {
    const token: number = ++this.generation;
    this.stopTimer(); this.resizing = false;
    if (this.autoTimer >= 0) { clearTimeout(this.autoTimer); this.autoTimer = -1; }
    for (const message of this.messages) message.dispose();
    this.messages = []; this.active = null; this.paused = false;
    if (this.isStream()) { this.status = '点击开始播放'; return; }
    if (this.entryId === 'chat') { this.status = '本地 QA 样例 · 留空发送使用预设问题'; return; }
    this.status = '正在准备';
    const sources: string[] = this.entryId === 'card' ? [this.runtime.cardSource(this.expanded)] : this.runtime.sources(this.entryId);
    const built: DemoMessage[] = [];
    try {
      for (const source of sources) {
        const document: MarklineDocument = await this.runtime.engine.build(source, this.runtime.options(this.contentWidth, this.entryId === 'card', this.expanded,demoFactory((info:CustomElementHost):void=>{this.cardElement(info);})));
        if (!this.visible || token !== this.generation) { document.dispose(); for (const message of built) message.dispose(); return; }
        const message: DemoMessage = new DemoMessage(++this.nextId, '', source); message.document = document; this.bindScroll(message); built.push(message);
      }
      this.messages = built; this.status = '就绪';
    } catch (error) { for (const message of built) message.dispose(); if (this.visible && token === this.generation) this.status = (error as Error).message; }
  }
  private async reflow(): Promise<void> {
    const token: number = ++this.generation;
    this.stopTimer(); this.resizing = true;
    try {
      for (const message of this.messages.slice()) {
        if (!this.visible || token !== this.generation || message.disposed) return;
        message.stream?.dispose(); message.stream = null; message.finishing = null;
        if (message === this.active && !message.final) {
          const stream: MarklineStream = await this.runtime.engine.createStream(this.runtime.options(this.contentWidth));
          if (!this.visible || token !== this.generation || message.disposed) { stream.dispose(); return; }
          message.stream = stream; stream.setBuildDemand(true);
          if (message.source.length > 0) {
            const update: MarklineUpdate = await stream.append(message.source);
            this.receive(message, update, token);
          }
          if (!this.visible || token !== this.generation || message.disposed) return;
          if (message.stopRequested || this.sent >= message.answer.length) this.finish(message, token); else this.schedule(message, token);
        } else {
          const source: string = (this.entryId === 'chat' || this.isStream()) ? message.source : message.answer;
          const document: MarklineDocument = await this.runtime.engine.build(source, this.runtime.options(this.contentWidth, this.entryId === 'card', this.expanded,demoFactory((info:CustomElementHost):void=>{this.cardElement(info);})));
          if (!this.visible || token !== this.generation || message.disposed) { document.dispose(); return; }
          const old = message.document; message.document = document; old?.dispose(); this.refresh();
        }
      }
      if (this.searchDocument !== null) {
        const previous: MarklineDocument = this.searchDocument;
        const document: MarklineDocument = await previous.relayoutToWidth(this.contentWidth);
        if (!this.visible || token !== this.generation) { document.dispose(); return; }
        this.searchDocument = document; previous.dispose();
      }
    } catch (error) { if (this.visible && token === this.generation) this.status = (error as Error).message; }
    finally { if (this.visible && token === this.generation) this.resizing = false; }
  }
  private async search(): Promise<void> {
    const token: number = this.generation;
    try {
      const document: MarklineDocument = await this.runtime.engine.build(this.runtime.sources(this.entryId).join('\n\n'), this.runtime.options(this.contentWidth));
      if (!this.visible || token !== this.generation) { document.dispose(); return; }
      this.searchDocument?.dispose(); this.searchDocument = document; this.searching = true;
    } catch (error) { this.status = (error as Error).message; }
  }
  private receive(message: DemoMessage, update: MarklineUpdate, token: number): void {
    const document = update.document;
    if (!this.visible || token !== this.generation || message.disposed) { document?.dispose(); return; }
    if (document === null) { if (update.status === MarklineStreamRenderStatus.BuildFailed) this.status = '当前修订构建失败'; return; }
    const old = message.document; message.document = document; old?.dispose(); this.published++; this.refresh();
    if (!this.smooth) this.followLatest();
  }
  private async begin(message: DemoMessage): Promise<void> {
    const token: number = this.generation;
    const stream: MarklineStream = await this.runtime.engine.createStream(this.runtime.options(this.contentWidth));
    if (!this.visible || token !== this.generation || message.disposed) { stream.dispose(); return; }
    message.stream = stream; message.finishing = null; message.final = false; message.status = '正在接收'; this.status = '正在接收'; this.active = message;
    this.sent = 0; this.chunks = 0; this.published = 0; this.waitMs = 0; this.frames = 0; this.following = true;
    this.refresh();
    if (message.stopRequested) await this.finish(message, token); else this.schedule(message, token);
  }
  private schedule(message: DemoMessage, token: number): void {
    this.timer = setTimeout((): void => {
      this.timer = -1;
      if (!this.visible || token !== this.generation || message.disposed || message.stream === null) return;
      if (!this.paused) {
        const sizes: number[] = this.runtime.catalog.chat.chunkSizes;
        const count: number = this.entryId === 'chat' ? sizes[this.chunks % sizes.length] : 12;
        let end: number = Math.min(message.answer.length, this.sent + count);
        // Do not split a UTF-16 surrogate pair at the source-input boundary.
        if (end < message.answer.length && end > 0 && message.answer.charCodeAt(end - 1) >= 0xd800 && message.answer.charCodeAt(end - 1) <= 0xdbff) end++;
        const chunk: string = message.answer.substring(this.sent, end); this.sent = end; message.source += chunk; this.chunks++;
        const started: number = Date.now();
        message.stream.append(chunk).then((update: MarklineUpdate): void => { this.waitMs += Date.now() - started; this.receive(message, update, token); })
          .catch((error: Error): void => { if (this.visible && token === this.generation) this.status = error.message; });
        if (end >= message.answer.length) { this.finish(message, token); return; }
      }
      this.schedule(message, token);
    }, this.entryId === 'chat' ? this.runtime.catalog.chat.intervalMillis : 50);
  }
  private finish(message: DemoMessage, token: number): Promise<void> {
    this.stopTimer();
    if (message.stream === null) return Promise.resolve();
    if (message.finishing !== null) return message.finishing;
    message.finishing = this.finishOnce(message, token);
    return message.finishing;
  }
  private async finishOnce(message: DemoMessage, token: number): Promise<void> {
    try {
      const stream = message.stream; if (stream === null) return;
      if (message.source.length === 0) {
        stream.dispose(); message.stream = null;
        if (this.visible && token === this.generation && !message.disposed) {
          message.final = true; message.status = '已停止接收'; this.status = '已停止接收'; this.refresh();
        }
        return;
      }
      const update: MarklineUpdate = await stream.finish();
      if (this.visible && token === this.generation && !message.disposed) {
        message.final = true; message.status = message.stopRequested ? '已停止接收' : '接收完成'; this.status = message.status;
      }
      this.receive(message, update, token);
    } catch (error) { if (this.visible && token === this.generation) this.status = (error as Error).message; }
  }
  private async start(): Promise<void> {
    await this.load(); if (!this.visible) return;
    const message: DemoMessage = new DemoMessage(++this.nextId, '', this.runtime.sources(this.entryId)[0]);
    this.bindScroll(message); this.messages = [message];
    try { await this.begin(message); } catch (error) { this.status = (error as Error).message; }
  }
  private async send(): Promise<void> {
    if (this.sending || this.resizing) return;
    const token: number = this.generation; this.sending = true;
    try {
      if (this.active !== null && !this.active.final) { this.active.stopRequested = true; await this.finish(this.active, this.generation); }
      if (!this.visible || token !== this.generation) return;
      const turns: ChatTurn[] = this.runtime.catalog.chat.turns;
      const turn: ChatTurn = turns[this.turn++ % turns.length];
      const message: DemoMessage = new DemoMessage(++this.nextId, this.input.trim().length > 0 ? this.input : turn.question, turn.answer);
      this.bindScroll(message); this.input = ''; this.messages = this.messages.concat([message]); await this.begin(message);
    } catch (error) { if (this.visible) this.status = (error as Error).message; }
    finally { this.sending = false; }
  }
  private complete(message: DemoMessage): void {
    if (!this.visible || message.disposed || !message.final || (message.status === '已完成' || message.status === '已停止接收')) return;
    message.status = message.stopRequested ? '已停止接收' : '已完成';
    if (this.isStream() && message === this.active) this.status = '播放完成';
    this.refresh();
    if (this.automatic && message === this.active && !message.autoQueued) {
      message.autoQueued = true; this.queueAutomatic(message);
    }
  }
  private queueAutomatic(message: DemoMessage): void {
    if (this.autoTimer >= 0) clearTimeout(this.autoTimer);
    this.autoTimer = setTimeout((): void => {
      this.autoTimer = -1;
      if (!this.visible || !this.automatic || message.disposed || message !== this.active) return;
      if (this.sending || this.resizing) this.queueAutomatic(message);
      else if (this.turn < this.runtime.catalog.chat.turns.length) this.send();
      else this.automatic = false;
    }, 100);
  }
  private bindScroll(message: DemoMessage): void {
    message.scrollHost = {
      viewport: (): Float64Array => new Float64Array([0, this.scroller.currentOffset().yOffset - message.parentTop - message.contentTop, this.contentWidth, this.viewportHeight]),
      scrollBy: (delta: number): boolean => {
        if (!this.visible || (delta < 0 && this.scroller.currentOffset().yOffset <= 0) || (delta > 0 && this.scroller.isAtEnd())) return false;
        this.following = false; this.scroller.scrollBy(0, delta); return true;
      }
    };
  }
  private async copy(message: DemoMessage): Promise<void> {
    try {
      await pasteboard.getSystemPasteboard().setData(pasteboard.createData(pasteboard.MIMETYPE_TEXT_PLAIN, message.source));
      if (this.visible) this.status = '已复制回答';
    } catch (error) { if (this.visible) this.status = (error as Error).message; }
  }
  private followLatest(): void {
    if ((!this.isStream() && this.entryId !== 'chat') || !this.visible || !this.following || this.searching || this.followPosted) return;
    this.followPosted = true;
    this.getUIContext().postFrameCallback(this.followFrame);
  }
  private advanceFollow(time: number): void {
    this.followPosted = false;
    if ((!this.isStream() && this.entryId !== 'chat') || !this.visible || !this.following || this.searching || this.messages.length === 0) { this.followTime = -1; return; }
    const target: number = Math.max(0, this.scrollContentHeight - this.viewportHeight);
    const current: number = this.scroller.currentOffset().yOffset;
    const distance: number = target - current;
    if (Math.abs(distance) < 0.25) {
      if (Math.abs(distance) > 0.01) this.scroller.scrollTo({ xOffset: 0, yOffset: target, animation: false });
      this.followTime = -1; return;
    }
    // Layout grows a row at a time. Ease the measured bottom continuously rather
    // than snapping to it or restarting a platform animation on every character.
    const seconds: number = this.followTime < 0 ? 1 / 60 : Math.max(0, Math.min(0.05, (time - this.followTime) / 1000000000));
    this.followTime = time;
    const next: number = current + distance * (1 - Math.exp(-seconds / 0.07));
    this.scroller.scrollTo({ xOffset: 0, yOffset: next, animation: false });
    this.followLatest();
  }
  @Builder private badge(info: CustomElementHost) {
    Text(info.request.attributes['content'] ?? '原生状态标签').fontSize(13).fontColor('#14634d').backgroundColor('#d9f3e8').borderRadius(4).width('100%').height('100%').textAlign(TextAlign.Center)
  }
  @Builder private cardElement(info:CustomElementHost) {
    Stack({alignContent:Alignment.TopStart}) {
      Stack() {this.cardChrome(info,DemoContainerSlot.Top)}.width(info.rect.width).height(info.markdownRect.y)
      Stack() {this.cardChrome(info,DemoContainerSlot.Bottom)}.width(info.rect.width).height(info.rect.height-info.markdownRect.y-info.markdownRect.height)
        .position({x:0,y:info.markdownRect.y+info.markdownRect.height})
    }.width(info.rect.width).height(info.rect.height)
  }
  @Builder private cardChrome(_info: CustomElementHost, slot: DemoContainerSlot) {
    if (slot === DemoContainerSlot.Top) {
      Scroll() {
        Row({ space: 10 }) {
          Image($rawfile('demo/card_forest.jpg')).width(208).height(128).objectFit(ImageFit.Cover).borderRadius(8)
          Image($rawfile('demo/card_river.jpg')).width(208).height(128).objectFit(ImageFit.Cover).borderRadius(8)
          Image($rawfile('demo/card_mountain.jpg')).width(208).height(128).objectFit(ImageFit.Cover).borderRadius(8)
        }.padding({ left: 16, right: 16 })
      }.scrollable(ScrollDirection.Horizontal).scrollBar(BarState.Off).width('100%').height(156).padding({ top: 16, bottom: 12 })
    } else if (slot === DemoContainerSlot.Bottom) {
      Row({ space: 8 }) {
        Button(this.favorite ? '已收藏' : '收藏').layoutWeight(1).onClick((): void => { this.favorite = !this.favorite; })
        Button(this.expanded ? '收起正文' : '展开正文').layoutWeight(1).onClick((): void => { this.expanded = !this.expanded; this.load(); })
      }.padding(16).width('100%').height('100%')
    }
  }

  build() {
    Column({ space: 8 }) {
      Row({ space: 12 }) {
        Button('返回').onClick((): void => {
          if (this.searching) this.searching = false; else this.getUIContext().getRouter().back();
        })
        Text(this.searching ? '正文搜索' : this.title).fontSize(18).layoutWeight(1)
        if (this.entryId === 'extended' || this.entryId === 'production' || this.entryId === 'large') { Button('搜索').onClick((): void => { this.search(); }) }
      }.width('100%')
      if (this.searching) {
        SearchNavigationSample({ document: this.searchDocument,
          imageSource: this.imageResolver,
          onError: (error: Error): void => { this.status = error.message; } }).layoutWeight(1)
      } else {
        if (this.isStream()) {
          Row({ space: 8 }) {
            Button(this.entryId === 'profile' ? '开始/重跑' : '播放').onClick((): void => { this.start(); })
            Button(this.paused ? '继续' : '暂停').onClick((): void => { this.paused = !this.paused; })
            Button(this.entryId === 'profile' ? '释放' : '重置').onClick((): void => { this.load(); })
            Toggle({ type: ToggleType.Switch, isOn: this.smooth }).onChange((value: boolean): void => { this.smooth = value; })
          }
          Text('平滑播放 · RenderNode 复用开启').fontSize(12)
          if (this.entryId === 'profile') {
            Text(`输入批次 ${this.chunks} · 发布 ${this.published} · 播放回调 ${this.frames}\n更新等待累计（含排队）${this.waitMs} ms\n解析/排版/发布/CPU 绘制分项探针：当前绑定未暴露`).fontSize(11)
          }
        }
        Text(this.status).fontSize(12)
        Scroll(this.scroller) {
          Column() {
            ForEach(this.messages, (message: DemoMessage) => {
              Column({ space: 8 }) {
                if (message.question.length > 0) { Text(message.question).fontColor('#ffffff').backgroundColor('#2e64d4').padding(12).borderRadius(10).align(Alignment.End) }
                if (this.entryId === 'chat') {
                  Row() {
                    Text(message.status).fontSize(12).layoutWeight(1)
                    Button('复制回答').enabled(message.source.length > 0).onClick((): void => { this.copy(message); })
                  }
                }
                MarklineView({ document: message.document,
                  selectionController: message.selection, selectionScrollHost: message.scrollHost,
                  onSelectionChanged: (): void => { this.following = false; },
                  imageSource: this.imageResolver,
                  playbackEnabled: (this.isStream() || this.entryId === 'chat') && this.smooth,
                  playbackPaused: this.paused, playbackFinal: message.final, playbackRate: 100,
                  onBuildDemandChanged: (needed: boolean): void => { if (!message.disposed) message.stream?.setBuildDemand(needed); },
                  onPlaybackChanged: (_frame: PlaybackFrame, _height: number): void => { this.frames++; this.followLatest(); },
                  onPlaybackComplete: (): void => this.complete(message),
                  onLink: (link: LinkInfo): void => { this.getUIContext().showAlertDialog({ title: '链接', message: link.url, confirm: { value: '关闭', action: (): void => {} } }); },
                  onError: (error: Error): void => { if (this.visible) this.status = error.message; } })
                  .onAreaChange((_old: Area, area: Area): void => { message.contentTop = Number(area.position.y); })
              }.width('100%').padding({ top: 12, bottom: 12 })
                .onAreaChange((_old: Area, area: Area): void => { message.parentTop = Number(area.position.y); })
            }, (message: DemoMessage): string => message.id.toString())
          }
          .onAreaChange((_old: Area, area: Area): void => {
            this.scrollContentHeight = Number(area.height); this.followLatest();
          })
        }.layoutWeight(1).scrollable(ScrollDirection.Vertical)
          .onAreaChange((_old: Area, area: Area): void => { this.viewportHeight = Number(area.height); this.followLatest(); })
          .onWillScroll((_x: number, _y: number, _state: ScrollState, source: ScrollSource): void => {
            if (source !== ScrollSource.SCROLLER && source !== ScrollSource.SCROLLER_ANIMATION) this.following = false;
          })
        if (!this.following && (this.isStream() || this.entryId === 'chat')) { Button('回到底部').onClick((): void => { this.following = true; this.followLatest(); }) }
        if (this.entryId === 'chat') {
          Row({ space: 8 }) {
            Button(this.automatic ? '停止自动' : '自动测试').onClick((): void => { this.automatic = !this.automatic; if (this.automatic) this.send(); })
            Button('停止').enabled(!this.resizing).onClick((): void => { this.automatic = false; if (this.active !== null && !this.active.final) { this.active.stopRequested = true; this.finish(this.active, this.generation); } })
            Button('清空').onClick((): void => { this.automatic = false; this.turn = 0; this.load(); })
          }
          Row({ space: 8 }) {
            TextInput({ text: this.input, placeholder: '输入问题，留空使用示例问题' }).layoutWeight(1).onChange((value: string): void => { this.input = value; })
            Button('发送').enabled(!this.resizing).onClick((): void => { this.send(); })
          }
        }
      }
    }.width('100%').height('100%').padding(16).backgroundColor('#ffffff')
      .onAreaChange((_old: Area, area: Area): void => {
        const width: number = Math.max(1, Number(area.width) - 32);
        if (Math.abs(width - this.contentWidth) > 0.5) {
          this.contentWidth = width;
          if (this.messages.length > 0) this.reflow(); else this.load();
        }
      })
  }
}
