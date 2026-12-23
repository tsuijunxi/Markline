//
//  SearchViewport.ets
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

// Pure geometry used by hosted search reveal. Coordinates stay in logical vp.
export function searchRevealOffset(frame: Float64Array, target: Float64Array,
  contentWidth: number, offset: number, pinnedWidth: number): number {
  const left = target[0] - frame[0];
  const right = left + target[2];
  let next = offset;
  if (target[2] > frame[2] - pinnedWidth || left - offset < pinnedWidth) next = left - pinnedWidth;
  else if (right - offset > frame[2]) next = right - frame[2];
  return Math.max(0, Math.min(next, Math.max(0, contentWidth - frame[2])));
}

// Returns the visible document-local target after horizontal scrolling, leaving
// the original native match untouched. The business host owns vertical scrolling.
export function searchVisibleFrame(frame: Float64Array, target: Float64Array,
  offset: number, pinnedWidth: number, headerHeight: number): Float64Array {
  const left = Math.max(frame[0] + pinnedWidth, target[0] - offset);
  const right = Math.min(frame[0] + frame[2], target[0] + target[2] - offset);
  const top = Math.max(frame[1] + headerHeight, target[1]);
  const bottom = Math.min(frame[1] + frame[3], target[1] + target[3]);
  return new Float64Array([left, top, Math.max(0, right - left), Math.max(0, bottom - top)]);
}
