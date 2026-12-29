import { BuilderNode, FrameNode, NodeContent, UIContext } from '@kit.ArkUI';
import { PathShape, RectShape } from '@ohos.arkui.shape';
import { CustomElementHost, CustomElementView, CustomElementMountInfo, customElementMountInfo,
  canReuseCustomElementHost } from './CustomElement';
import { MarklineCustomElementHost } from './MarklineCustomElementHost';
import { DocumentImage, EventOrigin, ReadingNode } from './Markline';
import { MarklineImage, hasImageReadingLabel } from './MarklineImage';
import { playbackClipPath } from './PlaybackState';

// FrameNode owns the order and position of its children. A builder owns its
// subtree. Remove the root before disposing the builder or business factory.
export interface RenderChild {
  node: FrameNode;
  dispose(): void;
}

export class BuiltChild<T extends Object> implements RenderChild {
  readonly node: FrameNode;
  private readonly builder: BuilderNode<[T]>;
  constructor(ui: UIContext, build: WrappedBuilder<[T]>, input: T) {
    this.builder = new BuilderNode<[T]>(ui);
    try {
      this.builder.build(build, input);
      const root = this.builder.getFrameNode();
      if (root === null) throw new Error('Missing child root');
      this.node = root;
    } catch (error) {
      this.builder.dispose(); throw error as Error;
    }
  }
  update(input: T): void { this.builder.update(input); }
  dispose(): void { this.builder.dispose(); }
}

export class ChildContainer {
  readonly content: NodeContent = new NodeContent();
  private root: FrameNode | null = null;
  private order: RenderChild[] = [];

  reconcile(ui: UIContext, next: RenderChild[]): void {
    if (next.length === this.order.length && next.every((child: RenderChild, i: number): boolean =>
      child === this.order[i])) return;
    if (this.root === null) {
      const root = new FrameNode(ui);
      root.commonAttribute.width('100%').height('100%').hitTestBehavior(HitTestMode.None);
      this.content.addFrameNode(root);
      this.root = root;
    }
    const keep = new Set<RenderChild>(next);
    for (let i = this.order.length - 1; i >= 0; --i) {
      const child = this.order[i];
      if (keep.has(child)) continue;
      this.root.removeChild(child.node);
      this.order.splice(i, 1);
      child.dispose();
    }
    for (let i = 0; i < next.length; ++i) {
      const child = next[i];
      if (this.order[i] === child) continue;
      const from = this.order.indexOf(child, i);
      if (from >= 0) {
        this.root.removeChild(child.node);
        this.order.splice(from, 1);
      }
      if (i === this.order.length) this.root.appendChild(child.node);
      else this.root.insertChildAfter(child.node, i === 0 ? null : next[i - 1].node);
      this.order.splice(i, 0, child);
    }
  }

  clear(): void {
    const root = this.root;
    if (root === null) return;
    this.content.removeFrameNode(root);
    root.clearChildren();
    root.dispose();
    this.root = null;
    const children = this.order;
    this.order = [];
    for (const child of children) child.dispose();
  }
}

export interface ImageEvents {
  source: (image: DocumentImage) => ResourceStr;
  size: (image: DocumentImage, width: number, height: number) => void;
  activate: (x: number, y: number, origin: EventOrigin) => void;
  error: (error: Error) => void;
}

const emptyMask = new Float64Array();
class ImageInput {
  image: DocumentImage;
  events: ImageEvents;
  x: number;
  y: number;
  labelled: boolean;
  clips: Float64Array | null;
  constructor(image: DocumentImage, events: ImageEvents, x: number, y: number, labelled: boolean, clips: Float64Array | null) {
    this.image = image; this.events = events; this.x = x; this.y = y;
    this.labelled = labelled; this.clips = clips;
  }
}

@Builder
function imageChild(input: ImageInput) {
  MarklineImage({ info: input.image, imageSource: input.events.source, onSize: input.events.size,
    onError: input.events.error, semanticsProvidedByParent: input.labelled,
    onActivate: (origin: EventOrigin): void => input.events.activate(
      input.image.frame[0] + input.image.frame[2] / 2, input.image.frame[1] + input.image.frame[3] / 2, origin),
    revealEnabled: input.clips !== null, revealClips: input.clips ?? emptyMask })
    .position({ x: input.image.frame[0] - input.x, y: input.image.frame[1] - input.y })
}

class ElementInput {
  info: CustomElementHost;
  x: number;
  y: number;
  clips: Float64Array | null;
  constructor(info: CustomElementHost, x: number, y: number, clips: Float64Array | null) {
    this.info = info; this.x = x; this.y = y; this.clips = clips;
  }
}

@Builder
function compositeChild(input: ElementInput) {
  MarklineCustomElementHost({ info: input.info, originX: input.x, originY: input.y,
    revealEnabled: input.clips !== null, revealClips: input.clips ?? emptyMask })
}

export interface MaskTarget {
  setMask(clips: Float64Array | null): void;
}

// Hosted views without a Markdown hole (including business images) can be
// adopted directly. Only modify our wrapper, never the provider's FrameNode.
class ProductChild implements RenderChild, MaskTarget {
  readonly node: FrameNode;
  private product: CustomElementView;
  private info: CustomElementHost;
  private mount: CustomElementMountInfo;
  private density: number;
  private mask: Float64Array | null = null;
  private left: number = NaN;
  private top: number = NaN;

  constructor(ui: UIContext, info: CustomElementHost, mount: CustomElementMountInfo) {
    this.info = info; this.mount = mount;
    this.density = ui.vp2px(1);
    this.node = new FrameNode(ui);
    try { this.product = mount.factory(ui, info); }
    catch (error) { this.node.dispose(); throw error as Error; }
    try {
      this.node.commonAttribute.width(info.rect.width).height(info.rect.height).clip(true);
      this.node.appendChild(this.product.node);
    } catch (error) {
      this.product.dispose(); this.node.dispose(); throw error as Error;
    }
  }

  accepts(info: CustomElementHost, mount: CustomElementMountInfo): boolean {
    return this.info.rect.width === info.rect.width && this.info.rect.height === info.rect.height &&
      canReuseCustomElementHost(this.info, info, this.mount, mount);
  }

  place(info: CustomElementHost, mount: CustomElementMountInfo, x: number, y: number): void {
    this.info = info; this.mount = mount;
    const left = info.rect.x - x; const top = info.rect.y - y;
    if (left === this.left && top === this.top) return;
    this.left = left; this.top = top;
    this.node.commonAttribute.position({ x: left, y: top });
    if (this.mask !== null) this.applyMask();
  }

  setMask(clips: Float64Array | null): void {
    if (this.mask === clips) return;
    this.mask = clips;
    this.applyMask();
  }
  private applyMask(): void {
    const r = this.info.rect;
    this.node.commonAttribute.clipShape(this.mask === null ? new RectShape({ width: r.width, height: r.height }) :
      new PathShape({ commands: playbackClipPath(this.mask, r.x, r.y, r.width, r.height, this.density) }))
      .hitTestBehavior(this.mask === null ? HitTestMode.Default : HitTestMode.None)
      .accessibilityLevel(this.mask === null ? 'auto' : 'no-hide-descendants');
  }
  dispose(): void {
    try { this.node.removeChild(this.product.node); }
    finally {
      try { this.product.dispose(); } finally { this.node.dispose(); }
    }
  }
}

class BuiltAttachment<T extends ImageInput | ElementInput> extends BuiltChild<T> implements MaskTarget {
  private input: T;
  constructor(ui: UIContext, builder: WrappedBuilder<[T]>, input: T) {
    super(ui, builder, input);
    this.input = input;
  }
  refresh(input: T): void {
    input.clips = this.input.clips;
    this.input = input;
    this.update(input);
  }
  setMask(clips: Float64Array | null): void {
    if (this.input.clips === clips) return;
    this.input.clips = clips;
    this.update(this.input);
  }
}

export class AttachmentContainer {
  private children: ChildContainer = new ChildContainer();
  get content(): NodeContent { return this.children.content; }
  private products: Map<string, ProductChild> = new Map<string, ProductChild>();
  private composites: Map<string, BuiltAttachment<ElementInput>> = new Map<string, BuiltAttachment<ElementInput>>();
  private images: Map<string, BuiltAttachment<ImageInput>> = new Map<string, BuiltAttachment<ImageInput>>();
  targets: MaskTarget[] = [];

  reconcile(ui: UIContext, elements: CustomElementHost[], images: DocumentImage[], nodes: ReadingNode[],
    events: ImageEvents, x: number = 0, y: number = 0): void {
    if (elements.length === 0 && images.length === 0 && this.targets.length === 0) return;
    const next: RenderChild[] = [];
    const targets: MaskTarget[] = [];
    const created: RenderChild[] = [];
    const products = new Map<string, ProductChild>();
    const composites = new Map<string, BuiltAttachment<ElementInput>>();
    const builtImages = new Map<string, BuiltAttachment<ImageInput>>();
    try {
      for (const item of elements) {
        const id = item.request.identifier;
        if (products.has(id) || composites.has(id)) throw new Error('Duplicate custom element identity');
        if (item.markdownRect.width <= 0 || item.markdownRect.height <= 0) {
          const mount = customElementMountInfo(item.productToken);
          let child = this.products.get(id);
          if (child === undefined || !child.accepts(item, mount)) {
            child = new ProductChild(ui, item, mount);
            created.push(child);
          }
          child.place(item, mount, x, y);
          products.set(id, child); next.push(child); targets.push(child);
        } else {
          const input = new ElementInput(item, x, y, null);
          let composite = this.composites.get(id);
          if (composite === undefined) {
            composite = new BuiltAttachment<ElementInput>(ui, wrapBuilder<[ElementInput]>(compositeChild), input);
            created.push(composite);
          } else composite.refresh(input);
          composites.set(id, composite); next.push(composite); targets.push(composite);
        }
      }
      for (const image of images) {
        const id = image.sourceStart.toString() + ':' + image.url;
        if (builtImages.has(id)) throw new Error('Duplicate image identity');
        const input = new ImageInput(image, events, x, y, hasImageReadingLabel(nodes, image), null);
        let child = this.images.get(id);
        if (child === undefined) {
          child = new BuiltAttachment<ImageInput>(ui, wrapBuilder<[ImageInput]>(imageChild), input);
          created.push(child);
        } else child.refresh(input);
        builtImages.set(id, child); next.push(child); targets.push(child);
      }
    } catch (error) {
      for (const child of created) child.dispose();
      throw error as Error;
    }
    this.children.reconcile(ui, next);
    this.products = products; this.composites = composites; this.images = builtImages;
    this.targets = targets;
  }

  clear(): void {
    this.children.clear();
    this.products.clear(); this.composites.clear(); this.images.clear();
    this.targets = [];
  }
}
