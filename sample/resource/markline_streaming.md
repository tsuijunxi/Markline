# Markline 流式渲染演示

这是一份用于验证流式 Markdown 的长文档。数据按较大的 chunk 分批送入解析器，构建完成后由播放容器逐步展示。暂停播放时数据仍然可以继续接收；接收结束后，尚未展示的正文会继续播放。稳定段落会复用 **Block AST**、RenderNode 和段落排版事务，只有仍在增长的尾部需要重新解析与布局。

## 图片与原生组件

山景照片通过图片加载器异步加载，声明尺寸让加载前后的占位保持一致。

<img src="https://www.markdownguide.org/assets/images/san-juan-mountains.jpg" alt="圣胡安山脉" width="240" height="160" />

当前状态：<stream-badge>原生状态标签</stream-badge>，这个标签由 原生标签组件 展示，与前后文字一起参与排版和播放。

## 一、行内语法

普通文本可以和 **粗体**、*斜体*、***粗斜体***、~~删除线~~、<u>下划线</u> 以及 `inlineCode()` 混合出现。访问 [Markline 项目主页](https://example.com/markline) 可以验证链接样式和点击事件；转义字符如 \*星号\*、\[方括号\] 和竖线 \| 应当按普通字符展示。

同一个段落继续加入中文、English words、数字 1234567890 和 emoji 😀🎉✅。这些内容会经过字体回退、分词、换行和字形排版，但最终仍应共享同一条跨平台渲染链路。第一行末尾使用两个空格形成硬换行。  
下一行应当从新的视觉行开始。

## 二、引用与列表

> 流式渲染不等于每次都重建整篇文档。
> 稳定前缀可以复用，变化尾部重新计算，最终通过一次原子 publication 对外可见。

### 无序列表

- 解析阶段识别稳定块和可变尾部
- 布局阶段复用已经完成的 RenderNode
  - 嵌套项目继续保留正确缩进
  - 长文本换行后应与首行正文对齐
- 发布阶段拒绝过期 revision 覆盖新内容

### 有序列表

1. 接收新的文本 chunk
2. 更新累计文档并解析变化范围
3. 执行排版并生成 RenderPlan
4. 在主线程提交最新快照

### 任务列表

- [x] 保留全量解析入口
- [x] 支持稳定 Block AST 复用
- [x] 支持 RenderNode 复用
- [ ] 继续记录真实性能数据

## 三、阶段数据表

| 阶段 | 输入 | 主要工作 | 预期结果 |
| :--- | :--- | :--- | ---: |
| Parse | 累计 Markdown | 解析可变尾部 | AST 快照 |
| Build | SpecNode 树 | 创建或复用节点 | RenderNode 树 |
| Layout | 字体与宽度约束 | 分词、整形、换行 | RenderPlan |
| Publish | 最新 revision | 原子替换旧快照 | 可交互界面 |
| Event | 点击与选择 | 命中测试和事件分发 | 用户反馈 |

表格在窄屏上可以横向滚动。流式数据尚未形成完整表格时，解析和构建过程也不能因为缺少表体或单元格而中断。

## 四、代码块

下面的 C++ 示例包含行号、关键字高亮、缩进和较长代码行，可用于观察代码块的横向滚动与增量更新。

```cpp
StreamRenderResult StreamSession::append(const std::string& chunk) {
    document_.append(chunk);
    const Revision revision = revisions_.next();
    ParsedDocument parsed = parser_.parseIncrementally(document_, revision);
    std::unique_ptr<RenderNode> root = builder_.build(parsed);
    RenderPlan plan = layout_.perform(std::move(root), constraints_);
    return publisher_.commitIfCurrent(revision, std::move(plan));
}
```

代码围栏在最后三个反引号到达前属于不完整语法；这段时间内应用仍然必须可以响应滚动和点击，已经发布的 revision 也不能被半成品覆盖。

---

## 五、持续增长的正文

流式输出最常见的形态是一段逐字增长的普通正文。为了观察换行是否稳定，这里加入一段足够长的描述：当新字符到达时，只有当前块可能改变高度，前面的标题、列表、表格和代码块都应该保持原来的几何位置。用户正在阅读或选择前文时，后台产生的新 revision 不应让内容突然回到顶部，也不应清空已有的选择状态。

第二个长段落用于验证连续发布。解析耗时、布局耗时、复用块数量和输入字节数会显示在页面顶部。随着文档增长，累计字节数持续增加，但增量解析的字节数应主要由可变尾部决定；当语法边界发生变化时，系统可以安全回退到全量解析，完成后再继续增量复用。

最后一段专门用于最终收口：所有 chunk 到达以后，流式构建结果应当与一次性全量构建得到相同的文本、尺寸、绘制命令和交互区域。暂停、继续、重置和完成操作都不应该产生崩溃、重复回调或旧内容覆盖新内容的问题。
