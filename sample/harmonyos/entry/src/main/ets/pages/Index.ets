import { DemoEntry, loadDemo } from './DemoData';

@Entry
@Component
struct Index {
  @State private entries: DemoEntry[] = [];
  @State private status: string = '正在准备字体与样例';
  private visible: boolean = false;
  aboutToAppear(): void {
    this.visible = true;
    const context = this.getUIContext().getHostContext();
    if (context === undefined) { this.status = '无法读取样例资源'; return; }
    this.getUIContext().getFont().registerFont({ familyName: 'MarklineDemoBody', familySrc: $rawfile('demo/fonts/MarklineDemoBody.ttf') });
    loadDemo((path: string): Promise<Uint8Array> => context.resourceManager.getRawFileContent(path))
      .then((runtime): void => { if (this.visible) { this.entries = runtime.catalog.entries; this.status = ''; } })
      .catch((error: Error): void => { if (this.visible) this.status = error.message; });
  }
  aboutToDisappear(): void { this.visible = false; }
  build() {
    Column() {
      Text('Markline Demo (HarmonyOS)').fontSize(22).fontWeight(FontWeight.Bold).width('100%').padding(20)
      if (this.status.length > 0) { Text(this.status).padding(16) }
      List() {
        ForEach(this.entries, (entry: DemoEntry) => {
          ListItem() {
            Row() {
              Text(entry.title).fontSize(17).layoutWeight(1)
              Text('›').fontSize(24).fontColor('#888888')
            }.padding(20).width('100%')
          }.onClick((): void => {
            this.getUIContext().getRouter().pushUrl({ url: entry.id === 'benchmark' ? 'pages/DemoBenchmark' : 'pages/DemoReader', params: { id: entry.id, title: entry.title } });
          })
        }, (entry: DemoEntry): string => entry.id)
      }.layoutWeight(1).divider({ strokeWidth: 0.5, color: '#dddddd' })
    }.width('100%').height('100%').backgroundColor('#ffffff')
  }
}
