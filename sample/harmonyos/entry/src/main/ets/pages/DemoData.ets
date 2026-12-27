import { demoCardElement, demoBadgeElement } from './DemoCustomElements';
import { util } from '@kit.ArkTS';
import { MarklineEngine, BuildOptions, FontAsset, DocumentImage, CustomElementRegistration, CustomElementViewFactory } from 'markline';

export interface DemoEntry { id: string; title: string; }
export interface ChatTurn { question: string; answer: string; }
export interface ChatData { turns: ChatTurn[]; chunkSizes: number[]; intervalMillis: number; }
export interface BenchmarkBatch { id: string; title: string; paragraphs: string[]; }
export interface BenchmarkData { batches: BenchmarkBatch[]; }
export interface CardData { template: string; extra: string; }
export interface CardImage { name: string; source: string; provider: string; }
export interface StabilityCase { id: string; markdown: string; }
export interface DemoCatalog {
  stability: StabilityCase[];
  schemaVersion: number;
  entries: DemoEntry[];
  extended: string[];
  production: string[];
  large: string;
  stream: string;
  chat: ChatData;
  benchmark: BenchmarkData;
  card: CardData;
  profile: string;
  cardImages: CardImage[];
}
interface FontRecord { family: string; file: string; faceIndex: number; style: number; }

function decode(data: Uint8Array): string {
  // TextDecoder is provided by the same platform utility as the old sample.
  return new util.TextDecoder('utf-8', { ignoreBOM: true }).decodeToString(data);
}

export class DemoRuntime {
  readonly catalog: DemoCatalog;
  readonly engine: MarklineEngine;
  readonly fontFamily: string;
  constructor(catalog: DemoCatalog, engine: MarklineEngine, fontFamily: string) {
    this.catalog = catalog; this.engine = engine; this.fontFamily = fontFamily;
  }
  sources(id: string): string[] {
    if (id === 'extended') return this.catalog.extended;
    if (id === 'production') return this.catalog.production;
    if (id === 'large') return [this.catalog.large];
    if (id === 'stream') return [this.catalog.stream];
    // The interactive stream exercises real image nodes; profile is a text-only benchmark fixture.
    if (id === 'profile') return [this.catalog.large];
    return [];
  }
  cardSource(expanded: boolean): string { return this.catalog.card.template.replace('{{extra}}', expanded ? this.catalog.card.extra : ''); }
  card(expanded: boolean,factory:CustomElementViewFactory): CustomElementRegistration {
    const source: string = this.cardSource(expanded);
    const opening: string = '<markdown id="description">';
    const start: number = source.indexOf(opening) + opening.length;
    return demoCardElement(source.substring(start,source.indexOf('</markdown>',start)),{top:156,left:16,bottom:76,right:16},factory);
  }

  options(width: number, card: boolean = false, expanded: boolean = false,cardFactory?:CustomElementViewFactory): BuildOptions {
    return { width: width, fontFamily: this.fontFamily, fontSize: 16, lineHeightMultiple: 0.35,
      customElements:[demoBadgeElement('stream-badge',{width:104,height:18,depth:6}),demoBadgeElement('chat-status',{width:90,height:18,depth:6}),
        ...(card&&cardFactory!==undefined?[this.card(expanded,cardFactory)]:[])],
      layoutStyle: { codeFontScale: 0.9, codeLanguage: true, codeCopyButton: true } };
  }
  image(info: DocumentImage): ResourceStr {
    if (info.url === this.catalog.cardImages[0].source) return $rawfile('demo/card_forest.jpg');
    if (info.url === this.catalog.cardImages[1].source) return $rawfile('demo/card_river.jpg');
    if (info.url === this.catalog.cardImages[2].source) return $rawfile('demo/card_mountain.jpg');
    return info.url;
  }
}
let runtime: DemoRuntime | null = null;
let loading: Promise<DemoRuntime> | null = null;
export function demoRuntime(): DemoRuntime {
  if (runtime === null) throw new Error('Demo resources are not ready');
  return runtime;
}
export function loadDemo(read: (path: string) => Promise<Uint8Array>): Promise<DemoRuntime> {
  if (loading !== null) return loading;
  loading = createDemo(read).catch((error: Error): DemoRuntime => { loading = null; throw error; });
  return loading;
}
async function createDemo(read: (path: string) => Promise<Uint8Array>): Promise<DemoRuntime> {
  const catalog: DemoCatalog = JSON.parse(decode(await read('demo/catalog.json'))) as DemoCatalog;
  const manifest: FontRecord[] = JSON.parse(decode(await read('demo/fonts/fonts.json'))) as FontRecord[];
  const fonts: FontAsset[] = [];
  for (const record of manifest) {
    fonts.push({ family: record.family, data: await read('demo/fonts/' + record.file), faceIndex: record.faceIndex, style: record.style });
  }
  const engine: MarklineEngine = await MarklineEngine.create(fonts);
  runtime = new DemoRuntime(catalog, engine, fonts[0].family);
  return runtime;
}
