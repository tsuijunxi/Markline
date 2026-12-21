//
//  DisplayFrameCallback.ets
//  Markline
//
//  Created on 12/20/2026.
//

import { FrameCallback } from '@ohos.arkui.UIContext';

// One SDK frame request at a time. The component owns scheduling/lifetime.
export class DisplayFrameCallback extends FrameCallback {
  private advance: (timestamp: number) => void;
  constructor(advance: (timestamp: number) => void) { super(); this.advance = advance; }
  onFrame(timestamp: number): void { this.advance(timestamp); }
  onIdle(_remaining: number): void {}
}
