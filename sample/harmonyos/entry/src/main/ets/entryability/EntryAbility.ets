//
//  EntryAbility.ets
//  Markline
//
//  Created by tsuijunxi on 12/20/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

import { UIAbility, Want } from '@kit.AbilityKit';
import { window } from '@kit.ArkUI';

export default class EntryAbility extends UIAbility {
  private route: string = 'pages/Index';
  private stage: window.WindowStage | null = null;
  onCreate(want: Want): void { this.route = this.routeFor(want); }
  onNewWant(want: Want): void {
    const mode = want.parameters?.['marklineValidation'];
    if (mode !== 'corpus' && mode !== 'performance' && mode !== 'home') return;
    this.route = this.routeFor(want);
    if (this.stage !== null) this.stage.loadContent(this.route).catch((error: Error): void => console.error(error.message));
  }
  private routeFor(want: Want): string {
    const mode = want.parameters?.['marklineValidation'];
    return mode === 'corpus' ? 'pages/ValidationRunner' : mode === 'performance' ? 'pages/PerformanceRunner' : 'pages/Index';
  }
  onWindowStageDestroy(): void { this.stage = null; }
  onWindowStageCreate(stage: window.WindowStage): void {
    this.stage = stage;
    stage.loadContent(this.route).catch((error: Error): void => {
      console.error('Markline example page failed: ' + error.message);
    });
  }
}
