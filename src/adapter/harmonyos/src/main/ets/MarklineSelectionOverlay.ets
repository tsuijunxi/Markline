//
//  MarklineSelectionOverlay.ets
//  Markline
//
//  Created on 12/21/2026.
//

// Only view chrome lives here. ArkUI owns gesture recognition and menu-window
// placement; the native snapshot owns all text, source and caret geometry.
@Component
export struct MarklineSelectionOverlay {
  @Prop startFrame: Float64Array | null = null;
  @Prop endFrame: Float64Array | null = null;
  @Prop layerWidth: number = 0;
  @Prop layerHeight: number = 0;
  @Prop color: number = 0xff3399ff;
  @Prop anchorX: number = 0;
  @Prop anchorY: number = 0;
  @Prop menuVisible: boolean = false;
  onMenuDismiss: () => void = (): void => {};
  onCopy: () => void = (): void => {};
  onSelectAll: () => void = (): void => {};
  onHandleStart: (start: boolean) => void = (_start: boolean): void => {};
  onHandleMove: (x: number, y: number) => void = (_x: number, _y: number): void => {};
  onHandleEnd: () => void = (): void => {};

  @Builder
  private menu() {
    Menu() {
      MenuItem({ content: 'Copy' }).onClick((): void => this.onCopy())
      MenuItem({ content: 'Select all' }).onClick((): void => this.onSelectAll())
    }
  }

  @Builder
  private handle(start: boolean, rect: Float64Array) {
    Column({ space: 0 }) {
      if (start) { Circle().width(12).height(12).fill(this.color) }
      Rect().width(2).height(rect[3]).fill(this.color)
      if (!start) { Circle().width(12).height(12).fill(this.color) }
    }.width(24).height(rect[3] + 12)
      .position({ x: rect[0] - 11, y: rect[1] - (start ? 12 : 0) })
      .responseRegion({ x: -12, y: -8, width: 48, height: rect[3] + 28 })
      .accessibilityText(start ? 'Selection start' : 'Selection end')
      .onTouch((event: TouchEvent): void => event.stopPropagation())
      .gesture(PanGesture({ distance: 1 })
        .onActionStart((): void => { this.menuVisible = false; this.onHandleStart(start); })
        .onActionUpdate((event: GestureEvent): void => this.onHandleMove(event.offsetX, event.offsetY))
        .onActionEnd((): void => this.onHandleEnd())
        .onActionCancel((): void => this.onHandleEnd()))
  }

  build() {
    Stack({ alignContent: Alignment.TopStart }) {
      if (this.startFrame !== null) { this.handle(true, this.startFrame!) }
      if (this.endFrame !== null) { this.handle(false, this.endFrame!) }
      Column() {}.width(1).height(1).accessibilityLevel('no-hide-descendants').position({ x: this.anchorX, y: this.anchorY })
        .bindContextMenu(this.menuVisible, this.menu, { placement: Placement.Top,
          onDisappear: (): void => { this.menuVisible = false; this.onMenuDismiss(); } })
    }.width(this.layerWidth).height(this.layerHeight).clip(false)
      .hitTestBehavior(HitTestMode.Transparent)
  }
}
