//
//  MarklineSelectionController.ets
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

// Binding helpers are internal to the module, not exported by the package root.
export interface SelectionControllerBinding {
  selectedText: () => string;
  selectAllText: () => Promise<boolean>;
  clearSelection: () => void;
}
const bindings = new WeakMap<MarklineSelectionController, SelectionControllerBinding>();
const closed = new WeakSet<MarklineSelectionController>();
function checkOpen(controller: MarklineSelectionController): void {
  if (closed.has(controller)) throw new Error('MarklineSelectionController is disposed');
}

/** Keep one controller for one MarklineView lifecycle. Owns no native document. */
export class MarklineSelectionController {
  /** Attachment does not imply that document preparation has finished. */
  get isAttached(): boolean { return !closed.has(this) && bindings.has(this); }

  /** Current native selected text, or empty when unbound/cleared. */
  get selectedText(): string {
    checkOpen(this);
    return bindings.get(this)?.selectedText() ?? '';
  }

  /** False for unbound/unprepared/disabled/revealing, superseded or cancelled work. */
  selectAllText(): Promise<boolean> {
    checkOpen(this);
    return bindings.get(this)?.selectAllText() ?? Promise.resolve(false);
  }

  /** Clears highlights, handles, menu and pending programmatic commands. */
  clearSelection(): void {
    checkOpen(this);
    bindings.get(this)?.clearSelection();
  }

  /** Clears/detaches selection; never disposes the view or native document. */
  dispose(): void {
    if (closed.has(this)) return;
    const binding = bindings.get(this); bindings.delete(this);
    try { binding?.clearSelection(); } finally { closed.add(this); }
  }
}

export function attachSelectionController(controller: MarklineSelectionController, binding: SelectionControllerBinding): void {
  checkOpen(controller);
  const current = bindings.get(controller);
  if (current !== undefined && current !== binding) throw new Error('A selection controller can attach to only one view');
  bindings.set(controller, binding);
}
export function detachSelectionController(controller: MarklineSelectionController, binding: SelectionControllerBinding): void {
  if (bindings.get(controller) !== binding) return;
  bindings.delete(controller); binding.clearSelection();
}
