import { NodeContent } from '@kit.ArkUI';
import native, { NativeHandle, NativePaintFrame } from 'libmarkline.so';
export { NativePaintFrame };

// Internal immutable native command resource; never copied into ArkTS arrays.
export class MarklineNativePaint {
  private handle: NativeHandle | null;
  private constructor(handle: NativeHandle) { this.handle = handle; }
  static adopt(handle: NativeHandle | null): MarklineNativePaint | null {
    return handle === null ? null : new MarklineNativePaint(handle);
  }
  static async prepare(document: NativeHandle, block: number, pinned: boolean,
    foreground: number, layer: number): Promise<MarklineNativePaint> {
    return new MarklineNativePaint(await native.prepareNativePaint(document, block, pinned, foreground, layer));
  }
  apply(node: NativeHandle, frame: NativePaintFrame): void {
    if (this.handle === null) throw new Error('Native paint is disposed');
    native.updateNativeNode(node, this.handle, frame);
  }
  dispose(): void {
    if (this.handle !== null) { native.dispose(this.handle); this.handle = null; }
  }
}

// The native node retains its current paint publication across parent disposal.
export class MarklineNativeSurface {
  private handle: NativeHandle | null;
  constructor(content: NodeContent, body: boolean = false) {
    this.handle = native.createNativeNode(content, body);
  }
  setPaint(paint: MarklineNativePaint, frame: NativePaintFrame): void {
    if (this.handle === null) throw new Error('Native surface is disposed');
    paint.apply(this.handle, frame);
  }
  update(frame: NativePaintFrame): void {
    if (this.handle === null) return;
    native.updateNativeNode(this.handle, null, frame);
  }
  dispose(): void {
    if (this.handle !== null) { native.dispose(this.handle); this.handle = null; }
  }
}
