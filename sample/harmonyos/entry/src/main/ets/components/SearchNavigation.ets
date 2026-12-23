//
//  SearchNavigation.ets
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import { MarklineDocument, DocumentImage, LinkInfo, SearchMatch } from 'markline';
import { MarklineView, MarklineSelectionScrollHost } from 'markline';

// Source-integration example. The parent builds/owns the document at the actual
// available width and supplies navigation. The parent supplies image loading and does not expose signing state.
@ComponentV2
export struct SearchNavigationSample {
  @Param document: MarklineDocument | null = null;
  @Local private query: string = 'needle';
  @Local private active: number = 0;
  @Local private count: number = 0;
  @Event onLink: (info: LinkInfo) => void = (_info: LinkInfo): void => {};
  @Event onError: (error: Error) => void = (error: Error): void => { throw error; };
  @Param imageSource: (info: DocumentImage) => ResourceStr = (info: DocumentImage): ResourceStr => info.url;
  private scroller: Scroller = new Scroller();
  private viewportHeight: number = 0;
  private viewportWidth: number = 0;
  private selectionScroll: MarklineSelectionScrollHost = {
    viewport: (): Float64Array => new Float64Array([0, this.scroller.currentOffset().yOffset, this.viewportWidth, this.viewportHeight]),
    scrollBy: (deltaY: number): boolean => {
      if ((deltaY < 0 && this.scroller.currentOffset().yOffset <= 0) || (deltaY > 0 && this.scroller.isAtEnd())) return false;
      this.scroller.scrollBy(0, deltaY); return true;
    }
  };
  private pendingReveal: Float64Array | null = null;

  @Monitor('document')
  private resetNavigation(): void {
    this.pendingReveal = null; this.count = 0; this.active = 0;
  }

  private reveal(frame: Float64Array): void {
    if (!Number.isFinite(this.viewportHeight) || this.viewportHeight <= 0) { this.pendingReveal = frame; return; }
    this.pendingReveal = null;
    const current = this.scroller.currentOffset().yOffset;
    let next = current;
    if (frame[3] > this.viewportHeight || frame[1] < current) next = frame[1];
    else if (frame[1] + frame[3] > current + this.viewportHeight) next = frame[1] + frame[3] - this.viewportHeight;
    this.scroller.scrollTo({ xOffset: 0, yOffset: Math.max(0, next), animation: false });
  }

  private move(direction: number): void {
    if (this.count > 0) this.active = (this.active + direction + this.count) % this.count;
  }

  build() {
    Column() {
      Row() {
        TextInput({ text: this.query }).layoutWeight(1)
          .onChange((value: string): void => { this.query = value; this.active = 0; this.pendingReveal = null; })
        Button('Previous').enabled(this.count > 0).onClick((): void => this.move(-1))
        Button('Next').enabled(this.count > 0).onClick((): void => this.move(1))
      }
      Scroll(this.scroller) {
        MarklineView({ document: this.document, selectionScrollHost: this.selectionScroll, searchQuery: this.query,
          activeSearchMatch: this.active, revealActiveSearchMatch: true,
          onSearchResults: (matches: SearchMatch[]): void => {
            this.count = matches.length;
            if (this.active >= this.count) this.active = 0;
            if (this.count === 0) this.pendingReveal = null;
          },
          onRevealSearchMatch: (frame: Float64Array): void => this.reveal(frame),
          onLink: this.onLink, onError: this.onError, imageSource: this.imageSource })
      }.layoutWeight(1).scrollable(ScrollDirection.Vertical)
        .onAreaChange((_old: Area, area: Area): void => {
          this.viewportHeight = Number(area.height); this.viewportWidth = Number(area.width);
          if (this.pendingReveal !== null) this.reveal(this.pendingReveal);
        })
      Text(`${this.count} matches; current ${this.count === 0 ? 0 : this.active + 1}`)
    }.width('100%').height('100%')
  }
}
