//
//  EntryAbility.ets
//  Markline
//
//  Created on 12/20/2026.
//

import { UIAbility } from '@kit.AbilityKit';
import { window } from '@kit.ArkUI';

export default class EntryAbility extends UIAbility {
  onWindowStageCreate(stage: window.WindowStage): void {
    stage.loadContent('pages/Index').catch((error: Error): void => {
      console.error('Markline example page failed: ' + error.message);
    });
  }
}
