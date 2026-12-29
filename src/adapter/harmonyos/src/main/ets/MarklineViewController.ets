import { MarklineDocument } from './Markline';

// Private to the adapter. An exact callback match prevents a late detach from
// disconnecting a controller that has since been mounted in a different view.
const listeners = new WeakMap<MarklineViewController, () => void>();

/**
 * UI-thread input for a single MarklineView. A publication before mounting
 * (or while detached) replaces the pending input. Documents are borrowed:
 * keep the latest one open until replacement or clear(), including on remount.
 */
export class MarklineViewController {
  private current: MarklineDocument | null = null;
  private finalInput: boolean = true;

  get document(): MarklineDocument | null { return this.current; }
  get playbackFinal(): boolean { return this.finalInput; }
  get isAttached(): boolean { return listeners.has(this); }

  updateDocument(document: MarklineDocument | null, finalInput: boolean = true): void {
    if (document === null) finalInput = true;
    if (document === this.current && finalInput === this.finalInput) return;
    this.current = document;
    this.finalInput = finalInput;
    listeners.get(this)?.();
  }

  clear(): void { this.updateDocument(null); }
}

export function attachViewController(controller: MarklineViewController, listener: () => void): void {
  const previous = listeners.get(controller);
  if (previous !== undefined && previous !== listener) throw new Error('MarklineViewController already attached');
  listeners.set(controller, listener);
}

export function detachViewController(controller: MarklineViewController, listener: () => void): void {
  if (listeners.get(controller) === listener) listeners.delete(controller);
}
