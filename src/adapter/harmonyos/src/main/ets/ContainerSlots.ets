//
//  ContainerSlots.ets
//  Markline
//
//  Created by tsuijunxi on 12/21/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import { ContainerInfo } from './Markline';
export enum ContainerSlot { Top = 0, Bottom = 1, Left = 2, Right = 3 }
// Card-local rectangles exclude the engine-owned Markdown body.
export function containerSlotFrame(info: ContainerInfo, slot: ContainerSlot): Float64Array {
  const r: Float64Array = info.frame; const b: Float64Array = info.bodyFrame;
  switch (slot) {
    case ContainerSlot.Top: return new Float64Array([0, 0, r[2], b[1]]);
    case ContainerSlot.Bottom: return new Float64Array([0, b[1]+b[3], r[2], Math.max(0,r[3]-b[1]-b[3])]);
    case ContainerSlot.Left: return new Float64Array([0,b[1],b[0],b[3]]);
    case ContainerSlot.Right: return new Float64Array([b[0]+b[2],b[1],Math.max(0,r[2]-b[0]-b[2]),b[3]]);
  }
}
