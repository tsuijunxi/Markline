//
//  MarklineImage.ets
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import { PathShape, RectShape } from '@ohos.arkui.shape';
import { playbackClipPath } from './PlaybackState';
import { DocumentImage, ReadingNode, EventOrigin } from './Markline';

export function hasImageReadingLabel(nodes: ReadingNode[], info: DocumentImage): boolean {
  const x: number = info.frame[0] + info.frame[2] / 2;
  const y: number = info.frame[1] + info.frame[3] / 2;
  return nodes.some((node: ReadingNode) => node.role === 5 && node.block === info.block &&
    x >= node.frame[0] && x <= node.frame[0] + node.frame[2] &&
    y >= node.frame[1] && y <= node.frame[1] + node.frame[3]);
}

// ArkUI loads/caches images; the shared C++ publication owns all geometry.
@ComponentV2
export struct MarklineImage {
  @Require @Param info: DocumentImage;
  @Param imageSource: (info: DocumentImage) => ResourceStr = (info: DocumentImage): ResourceStr => info.url;
  @Event onSize: (info: DocumentImage, width: number, height: number) => void = (): void => {};
  @Event onError: (error: Error) => void = (error: Error): void => { throw error; };
  @Event onActivate: (origin: EventOrigin) => void = (): void => {};
  @Param semanticsProvidedByParent: boolean = false;
  @Param revealEnabled: boolean = false;
  @Param revealClips: Float64Array = new Float64Array();
  @Local private failed: boolean = false;
  private decodedWidth: number = 0;
  private decodedHeight: number = 0;

  private notifySize(): void {
    if (this.decodedWidth > 0 && this.decodedHeight > 0) {
      this.onSize(this.info, this.decodedWidth, this.decodedHeight);
    }
  }

  private playbackShape(): PathShape | RectShape {
    return this.revealEnabled ? new PathShape({ commands: playbackClipPath(this.revealClips,
      this.info.frame[0], this.info.frame[1], this.info.frame[2], this.info.frame[3], this.getUIContext().vp2px(1)) }) :
      new RectShape({ width: this.info.frame[2], height: this.info.frame[3] });
  }

  @Monitor('info')
  private notifySizeInputsChanged(): void { this.notifySize(); }

  build() {
    Stack() {
      if (this.failed) {
        Button('Retry image').onClick((): void => { this.failed = false; })
          .accessibilityText('Retry image: ' + this.info.label)
      } else {
        Image(this.imageSource(this.info)).width('100%').height('100%')
          .objectFit(ImageFit.Contain).accessibilityText(this.info.label)
          .onComplete((event) => {
            if (event && event.width > 0 && event.height > 0) {
              this.decodedWidth = event.width; this.decodedHeight = event.height;
              this.notifySize();
            }
          })
          .onError((): void => {
            this.failed = true; this.onError(new Error('Image load failed'));
          })
      }
    }.width(this.info.frame[2]).height(this.info.frame[3])
      .backgroundColor('#f3f4f6').clipShape(this.playbackShape())
      .onClick((event: ClickEvent): void => {
        if (!this.failed && !this.revealEnabled) this.onActivate(EventOrigin.Touch);
      })
      .onAccessibilityActionIntercept((action: AccessibilityAction): AccessibilityActionInterceptResult => {
        if (!this.failed && !this.revealEnabled && !this.semanticsProvidedByParent && action === AccessibilityAction.ACCESSIBILITY_CLICK) {
          this.onActivate(EventOrigin.Accessibility); return AccessibilityActionInterceptResult.ACTION_INTERCEPT;
        }
        return AccessibilityActionInterceptResult.ACTION_CONTINUE;
      })
      .accessibilityLevel(this.revealEnabled || (this.semanticsProvidedByParent && !this.failed) ? 'no-hide-descendants' : 'auto')
  }
}
