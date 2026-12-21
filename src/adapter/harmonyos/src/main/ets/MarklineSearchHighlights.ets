//
//  MarklineSearchHighlights.ets
//  Markline
//
//  Created on 12/20/2026.
//

import { SearchMatch, TextFragment } from './Markline';

export function hasSearchHighlights(matches: SearchMatch[], block: string): boolean {
  return matches.some((match: SearchMatch): boolean => match.fragments.some((fragment: TextFragment): boolean => fragment.block === block));
}

// Paint-only overlay; all ranges/rectangles originate in the shared engine.
@Component
export struct MarklineSearchHighlights {
  @Prop @Watch('changed') matches: SearchMatch[] = [];
  @Prop @Watch('draw') block: string = '';
  @Prop @Watch('draw') layerWidth: number = 0;
  @Prop @Watch('draw') layerHeight: number = 0;
  @Prop @Watch('draw') originX: number = 0;
  @Prop @Watch('draw') originY: number = 0;
  @Prop @Watch('draw') offsetX: number = 0;
  @Prop @Watch('draw') clipLeft: number = 0;
  @Prop @Watch('draw') clipTop: number = 0;
  @Prop @Watch('changed') activeMatch: number = -1;
  @Prop @Watch('draw') color: number = 0x66ffd54f;
  @Prop @Watch('draw') activeColor: number = 0x99ff9800;
  @Prop @Watch('reveal') revealActiveMatch: boolean = false;
  onReveal: (fragment: TextFragment) => void = (_fragment: TextFragment): void => {};
  private context: CanvasRenderingContext2D = new CanvasRenderingContext2D(new RenderingContextSettings(true));
  private ready: boolean = false;

  aboutToDisappear(): void { this.ready = false; }

  private changed(): void { this.draw(); this.reveal(); }

  private reveal(): void {
    if (!this.ready || !this.revealActiveMatch || !Number.isInteger(this.activeMatch) || this.activeMatch < 0 || this.activeMatch >= this.matches.length) return;
    const fragments: TextFragment[] = this.matches[this.activeMatch].fragments;
    if (fragments.length > 0 && fragments[0].block === this.block) this.onReveal(fragments[0]);
  }

  private draw(): void {
    if (!this.ready) return;
    const context = this.context;
    context.clearRect(0, 0, this.layerWidth, this.layerHeight);
    context.save(); context.beginPath();
    context.rect(this.clipLeft, this.clipTop, Math.max(0, this.layerWidth-this.clipLeft), Math.max(0, this.layerHeight-this.clipTop));
    context.clip();
    for (let i = 0; i < this.matches.length; i++) {
      const color = i === this.activeMatch ? this.activeColor : this.color;
      context.fillStyle = `rgba(${(color >>> 16) & 255},${(color >>> 8) & 255},${color & 255},${(color >>> 24) / 255})`;
      for (let j = 0; j < this.matches[i].fragments.length; j++) {
        const fragment: TextFragment = this.matches[i].fragments[j];
        if (fragment.block !== this.block) continue;
        const x = fragment.frame[0] - this.originX - this.offsetX;
        const y = fragment.frame[1] - this.originY;
        if (x + fragment.frame[2] <= this.clipLeft || x >= this.layerWidth ||
            y + fragment.frame[3] <= this.clipTop || y >= this.layerHeight) continue;
        context.fillRect(x, y, fragment.frame[2], fragment.frame[3]);
      }
    }
    context.restore();
  }

  build() {
    Canvas(this.context).width(this.layerWidth).height(this.layerHeight)
      .accessibilityLevel('no-hide-descendants')
      .onReady((): void => { this.ready = true; this.changed(); })
  }
}
