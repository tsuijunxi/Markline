//
//  MarklineCanvas.ets
//  Markline
//
//  Created on 12/19/2026.
//

import { image } from '@kit.ImageKit';
import { PaintData } from './Markline';
import { PaintResource } from 'libmarkline.so';

// Canvas owns decoded images; native font objects never cross into ArkUI.
export class MarklineCanvas {
  private data: PaintData;
  private paths: Path2D[] = [];
  private images: (image.PixelMap | null)[] = [];

  private constructor(data: PaintData) { this.data = data; }

  static async create(data: PaintData): Promise<MarklineCanvas> {
    const result = new MarklineCanvas(data);
    try {
      for (let i = 0; i < data.resources.length; i++) {
        const resource: PaintResource = data.resources[i];
        const path = new Path2D();
        let bitmap: image.PixelMap | null = null;
        if (resource.png.length > 0) {
          const bytes = new ArrayBuffer(resource.png.length);
          new Uint8Array(bytes).set(resource.png);
          const source = image.createImageSource(bytes);
          try { bitmap = await source.createPixelMap(); }
          finally { await source.release(); }
        } else {
          const p: Float64Array = resource.points;
          for (let j = 0; j < resource.verbs.length; j++) {
            const n = j * 6;
            switch (resource.verbs[j]) {
              case 0: path.moveTo(p[n], p[n + 1]); break;
              case 1: path.lineTo(p[n], p[n + 1]); break;
              case 2: path.quadraticCurveTo(p[n], p[n + 1], p[n + 2], p[n + 3]); break;
              case 3: path.bezierCurveTo(p[n], p[n + 1], p[n + 2], p[n + 3], p[n + 4], p[n + 5]); break;
              case 4: path.closePath(); break;
              default: throw new Error('Unknown native path command');
            }
          }
        }
        result.paths.push(path); result.images.push(bitmap);
      }
      return result;
    } catch (error) { await result.dispose(); throw error as Error; }
  }

  paint(context: CanvasRenderingContext2D, offsetX: number = 0): void {
    const g: Float64Array = this.data.geometry;
    const tags: Uint32Array = this.data.tags;
    context.save(); context.translate(-offsetX, 0);
    for (let i = 0; i < tags.length / 3; i++) {
      const n = i * 12; const t = i * 3;
      if (g[n] + g[n + 2] < offsetX || g[n] > offsetX + context.width) continue;
      const argb: number = tags[t + 1];
      const color = `rgba(${(argb >>> 16) & 255},${(argb >>> 8) & 255},${argb & 255},${(argb >>> 24) / 255})`;
      context.fillStyle = color; context.strokeStyle = color;
      if (tags[t] === 0) {
        const x: number = g[n]; const y: number = g[n + 1]; const w: number = g[n + 2]; const h: number = g[n + 3];
        const rx = Math.min(g[n + 9], w / 2); const ry = Math.min(g[n + 10], h / 2);
        context.beginPath(); context.moveTo(x + rx, y); context.lineTo(x + w - rx, y);
        context.quadraticCurveTo(x + w, y, x + w, y + ry); context.lineTo(x + w, y + h - ry);
        context.quadraticCurveTo(x + w, y + h, x + w - rx, y + h); context.lineTo(x + rx, y + h);
        context.quadraticCurveTo(x, y + h, x, y + h - ry); context.lineTo(x, y + ry);
        context.quadraticCurveTo(x, y, x + rx, y); context.closePath(); context.fill();
      } else if (tags[t] === 1) {
        const path = this.paths[tags[t + 2]];
        context.save(); context.transform(g[n + 6], 0, g[n + 8], g[n + 7], g[n + 4], g[n + 5]);
        context.fill(path);
        if (g[n + 11] > 0) { context.lineWidth = g[n + 11] / Math.abs(g[n + 6]); context.stroke(path); }
        context.restore();
      } else if (tags[t] === 2) {
        const bitmap = this.images[tags[t + 2]];
        if (bitmap !== null) context.drawImage(bitmap, g[n], g[n + 1], g[n + 2], g[n + 3]);
      } else { throw new Error('Unknown native paint kind'); }
    }
    context.restore();
  }

  async dispose(): Promise<void> {
    const images = this.images; this.images = []; this.paths = [];
    for (let i = 0; i < images.length; i++) {
      const bitmap = images[i]; if (bitmap !== null) await bitmap.release();
    }
  }
}
