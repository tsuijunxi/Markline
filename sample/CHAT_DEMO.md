# QA 聊天场景

两端首页新增 **Markline QA 聊天**。iOS 使用 UITableView，Android 使用 RecyclerView；都读取 `sample/resource/markline_chat.json`，通过公开 MarklineStream、MarklineEngine、MarklineView 和 MarklinePlaybackView 接口构建、显示回答。

这是本地 QA 模拟器。问题可自行输入，回答轮流使用预设内容；输入不会发给大模型服务。图片使用远程地址，需要网络，其他内容可离线运行。

## 操作

- **发送**：插入一条用户消息和一条回答。输入为空时使用下一个示例问题。
- **连问5轮**：两端都等当前回答展示完成后再发送下一条示例问题，连续运行五轮。
- **停止**：停止继续接收，调用 finish 收拢当前文本，保留已经收到的回答。
- **重试**：保留消息标识，创建新会话并重新生成最后一条回答。
- **重置**：取消全部旧会话，恢复两轮历史记录；旧回调通过请求代次检查后被丢弃。
- **回到底部**：恢复自动跟随。手动上翻后，后续回答继续构建，阅读位置保持在历史消息附近。

两端聊天页使用 `MarklinePlaybackView` 平滑展示回答，行高跟随 `displayHeight` 更新。接收、构建和展示各自推进；同一条回答在行复用后沿用原播放容器和进度，iOS 展示完成后只保留文档；Android 保留当前可见的播放容器，等行被回收后再释放，避免图片在结束时重新加载。底部跟随逐步接近最新位置，上翻阅读历史时停止跟随；滚出视窗的播放暂停，回到该消息后继续。停止操作直接展示已收到的最新内容。

两端使用相同的 50 ms 本地输入节奏。QA 播放速度为 iOS 每秒 100 个单位、Android 每秒 60 个单位；Android 按实际观感调慢，降低单位时间内新文字的显现量。新内容按发布结果送入播放容器，由帧时钟逐步显现；代码与表格沿用引擎的播放规则。列表行高跟随可见高度更新，自动滚动逐步接近底部。Android 列表保持首个可见行的布局锚点，不使用 `stackFromEnd` 将行高增长直接转换为滚动；跟随时钟使用最近一次完成的布局，按实际帧间隔接近底部；存在待布局请求时继续下一帧跟随，避免持续输出期间因等待布局而停住。共享 C++ 展示策略保持一致：正文随当前解析更新，引用标签不再阻塞后续段落。

## 数据与生命周期

每条消息具有稳定标识，持有原文、当前文档、状态和请求代次。构建历史消息走后台队列，流式会话使用自己的后台构建；所有 UI 更新回主线程。

- 已完成行复用时解除旧文档绑定，重新显示时绑定消息模型中的文档。两端尚在展示的回答由消息临时持有播放容器，滚回时重新挂载同一容器，避免从头播放。
- Android 的消息模型拥有发布文档，播放容器通过 retain() 独立持有当前与待播放文档。完成或停止后，可见行沿用原播放容器，回收时释放；被替换和被拒绝的结果均按各自所有权关闭。
- 离开页面时取消会话，Android 同时释放行与模型拥有的文档。后台迟到结果仍会进入代次检查和释放路径。
- 宽度变化会停止当前输入并按新宽度重建历史文档。Android Activity 重建后恢复收到的文本，进行中的回答标记为已停止，可手动重试。
- 图片声明尺寸，原生状态标签使用后台测量/主线程创建的双回调。列表外壳、自动跟随和输入框都属于 sample。

## 建议检查

| 场景 | 操作 | 观察 |
| --- | --- | --- |
| 更新行高 | 连问，等待表格和代码出现 | 回答完整显示，后续消息没有覆盖或留出大块旧高度 |
| 阅读历史 | 生成时上翻，停留在旧消息 | 后续更新不强制回到底部；点击回到底部后恢复跟随 |
| 行回收 | 多问几轮，反复上下滚动 | 内容与消息标识一致，图片、行号和附件重新出现 |
| 横向内容 | 滑动表格和长代码行 | 横向手势不误触列表纵向滚动；行号固定，复制保持逻辑源码 |
| 选择复制 | 选择旧回答，继续生成新回答 | 新回答不反复重绑旧行或清空其选择 |
| 中断与重试 | 连续发送、停止、重试、重置 | 旧结果不覆盖新请求，停止后的文本与普通构建一致 |
| 后台与退出 | 返回、切后台、旋转后回来 | 没有迟到 UI 更新、关闭文档访问或遗留会话 |
| 长会话 | 连续执行多轮 QA 后重置 | 观察内存、原生句柄和后台任务是否回落 |

完成消息的文档目前保留在消息模型中，直到重置或退出。这个 Demo 尚未实现历史文档 LRU 缓存、网络重连、持久化聊天服务或跨文档文本选择。

## 回归入口

- iOS：`MarklineChatDemoXCTest`，包含停止/重试、重置与迟到结果、逐步更新行高、自动连问等待展示和历史阅读位置检查，并保存界面附件。
- Android：`MarklineChatDemoTest`，包含同一发布版本内的逐字播放、滚出屏幕后暂停与恢复、接收完成后的停止、自动连问等待展示，以及停止与普通构建对照、主题切换、重试、快速连发和重置检查。

自动生命周期用例采用文字/代码预设，避免依赖远程图片服务。图片加载器另有集成测试；在聊天页面手动验证加载失败、重试和滚出屏幕后的重新挂载。

## Optional streaming presentation effects

Both effects are off by default and belong to `MarklinePlaybackView`. They do not
append characters to Markdown or change published document geometry. The playback
container may temporarily grow to show a trailing dot on a wrapped line.

The dot means waiting: it appears only after available laid-out content has been
revealed, with no pending publication and no accepted final input. It disappears
as soon as more content becomes playable, while paused, or when final input is
accepted. Text still fading in does not count as buffered content. It is not a
cursor that follows ordinary progressive reveal.

```objc
playback.playbackEnabled = YES;
playback.loadingIndicatorEnabled = YES;
playback.textFadeEnabled = YES;
playback.textFadeDuration = 0.3; // seconds, positive and finite
playback.delegate = self;     // weak, main-thread callbacks
```

Implement `playbackViewDidChangePresentation:` to read `displayHeight`,
`loadingIndicatorVisible`, `playing`, and `fading`, then update the message row
and business-controlled following scroll. `playbackViewDidComplete:` fires once
per accepted final revision, after all staged text and fades finish.

```kotlin
playback.playbackEnabled = true
playback.loadingIndicatorEnabled = true
playback.textFadeEnabled = true
playback.textFadeDuration = 0.3
playback.listener = object : MarklinePlaybackView.Listener {
    override fun onPresentationChanged(view: MarklinePlaybackView) {
        // The message list decides how to resize and whether to follow the tail.
    }
    override fun onPlaybackComplete(view: MarklinePlaybackView) {
        // Update conversation state; release/recycle after this callback returns.
    }
}
```

`isPlaying` describes unrevealed content; `isFading` describes revealed text still
transitioning to full opacity. `isPlaybackComplete` includes both. Newly revealed
clusters overlap in time without resetting older fades. Emoji/ligatures retain
the existing shaping boundaries. Images and independent custom Markdown regions
keep their existing appearance. Code/table glyphs can fade while chrome stays
opaque. `showAll()` cancels fades immediately. Pause, detachment and backgrounding
stop the animation clock; reduced-motion/system-disabled animations show text
immediately. Clear the listener/delegate when a message is recycled.
