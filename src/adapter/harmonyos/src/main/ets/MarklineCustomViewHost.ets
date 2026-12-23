//
//  MarklineCustomViewHost.ets
//  Markline
//
//  Created by tsuijunxi on 12/22/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import { PathShape, RectShape } from '@ohos.arkui.shape';
import { CustomViewInfo } from './Markline';
import { playbackClipPath } from './PlaybackState';

// Actual business UI remains owned by ArkUI; native layout supplies all geometry.
@ComponentV2
export struct MarklineCustomViewHost {
  @Require @Param info: CustomViewInfo;
  @BuilderParam content?: (view: CustomViewInfo) => void;
  @Param originX: number = 0;
  @Param originY: number = 0;
  @Param revealEnabled: boolean = false;
  @Param revealClips: Float64Array = new Float64Array();

  private playbackShape(): PathShape | RectShape {
    return this.revealEnabled ? new PathShape({ commands: playbackClipPath(this.revealClips,
      this.info.frame[0],this.info.frame[1],this.info.frame[2],this.info.frame[3],this.getUIContext().vp2px(1)) }) :
      new RectShape({ width:this.info.frame[2],height:this.info.frame[3] });
  }

  build() {
    Stack({ alignContent: Alignment.TopStart }) {
      if (this.content !== undefined) this.content(this.info)
    }.width(this.info.frame[2]).height(this.info.frame[3]).clip(true).clipShape(this.playbackShape())
      .position({ x:this.info.frame[0]-this.originX,y:this.info.frame[1]-this.originY })
      .hitTestBehavior(this.revealEnabled ? HitTestMode.None : HitTestMode.Default)
      .accessibilityLevel(this.revealEnabled ? 'no-hide-descendants' : 'auto')
  }
}
