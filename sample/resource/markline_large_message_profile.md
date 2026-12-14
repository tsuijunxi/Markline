# Markline Production Gallery

This long document mixes paragraphs, headings, links, inline code, CJK text, emoji, and enough content to exercise wrapping, source ranges, selection, and scrolling.

Markline keeps parsing, layout, hit testing, selection, accessibility, and rendering observable across iOS and Android. The sample should feel closer to a real article than a tiny syntax fixture.

## Architecture Notes

- Parser: `md4c` callbacks produce semantic nodes.
- Text: `utf8proc`, `libunibreak`, FriBidi, and HarfBuzz feed the paragraph transaction.
- Layout: SpecNodes build the nested RenderNode tree; paragraphs publish stable line geometry.
- Renderer: RenderDocument atomically owns the RenderTree and the C++ RenderPlan consumed by both platforms.

Visit [Markline docs](https://example.com/markline/docs) for a stable link payload.

## Theme And Dynamic Type Stress

Regular text should remain readable when host apps change font scale, foreground/background colors, or dark mode tokens.

> Blockquote with **bold emphasis**, _italic emphasis_, `inline code`, and a [theme link](https://example.com/theme).

Large dynamic type should keep line boxes stable and avoid clipping descenders: g j p q y, 中文标点，and emoji 😀 🚀.

## Selection And Caret Fixture

Select across this paragraph from plain text into [an inline link](https://example.com/selection), then continue over `inline code` and CJK text：选择范围应该保持 source range 与 visual rect 可解释。

The goal is not full editing yet; the sample exists so selection handles, accessibility actions, and copied ranges can be inspected manually.

## Image And Resource Fixture

Below is a small Markdown icon with alt text and a working HTTPS image URL. It exercises placeholder sizing and asynchronous image loading.

Markdown icon

The renderer should preserve surrounding text layout before and after the image resolves.

## Table Fixture

| Feature | Engine Layer | Sample Expectation |
| --- | --- | --- |
| Links | Hit testing | payload keeps source range |
| Images | Resource scheduler | placeholder and retry policy |
| Tables | Layout | columns stay measurable |
| Code | Code block UX | gutter and copy affordance |
| Bidi | Text engine | visual order remains stable |

## Code Block Fixture

```cpp
#include <string>

int main() {
    std::string engine = "Markline";
    return engine.empty() ? 1 : 0;
}
```

The sample should exercise fenced code parsing, monospace style, line height, horizontal overflow, selection, and copy range behavior.

## Bidi And Complex Text Fixture

English before العربية داخل السطر then English after.

Hebrew עברית with [mixed direction link](https://example.com/bidi) and neutral punctuation: ( [ ] { } / ? ! ).

Emoji cluster fixture: family 👨‍👩‍👧‍👦, flags 🇨🇳 🇺🇸, skin tone 👍🏽, and CJK mixed punctuation 「Markline」。

## Inline Text And Table Fixture

Inline text, emphasis, and tables use Markdown syntax:

HTML span text with custom sup view and a normal paragraph after it.

| Name | Status |
| --- | --- |
| Markline | Beta hardening |

# Long Article Fixture

Markline should handle long documents as a stream of stable layout decisions, not as a single fragile screen. This article repeats realistic structures: headings, paragraphs, quotes, lists, links, code spans, and mixed inline emphasis.

## Section A

A production article usually mixes short paragraphs with long explanatory text. The layout engine should keep source ranges stable, line boxes predictable, and hit testing independent from the visual scroll position.

- First item with a [link](https://example.com/article/a).
- Second item with `inline code`, **strong text**, and 中文内容。
- Third item that wraps across multiple lines so selection rectangles can be inspected.

> A quote should preserve indentation, text color, source range, and accessibility grouping while still participating in normal vertical flow.

## Section B

The same document should remain readable after width changes, font scale changes, and theme changes. Rebuilding the document is acceptable; stale async resources must not mutate the new generation.

## Dynamic Type And Theme Matrix

Small text: abcdefghijklmnopqrstuvwxyz 0123456789.

Regular text: Markline uses host fonts and semantic colors where possible.

Large text expectation: ascenders and descenders should not clip: b d f h k l, g j p q y.

Dark mode expectation: foreground and background contrast should be high enough, links should remain distinguishable, and inline code should not look disabled.

CJK punctuation stress: 「中文排版」需要观察标点、换行、行高、选择范围和左右边界。

## Complex Script Gallery

Arabic with Latin: Start العربية بين الكلمات end.

Hebrew with neutral punctuation: עברית (link: https://example.com/rtl) around brackets [demo] and punctuation ? ! .

Indic shaping placeholder: हिन्दी मराठी বাংলা தமிழ் తెలుగు should remain measurable even before full HarfBuzz shaping is enabled.

Thai line break fixture: ภาษาไทยภาษาไทยภาษาไทย should rely on Unicode boundary policy and future ICU provider checks.

Emoji and variation selectors: text ❤️ emoji, keycap 1️⃣, family 👨‍👩‍👧‍👦, flags 🇨🇳 🇺🇸, skin tone 👍🏽.

## Resource Failure And Retry Fixture

This small Tux image should load successfully. Host apps can still simulate timeout, retry, cancellation, and fallback by replacing the sample image loader.

Tux image

Expected behavior:

- The placeholder keeps its aspect ratio before the image resolves.
- A stale generation must not repaint over a newer document.
- Diagnostics should report redacted URL metadata rather than the raw request.
- Partial rendering should keep the rest of the document visible.

## Release Gate Fixture

This sample mirrors the release checks used by the repository:

| Gate | Expected Signal |
| --- | --- |
| Sensitive scan | no private URL, token, local path, or personal content |
| Dependency budget | optional shaping libraries stay split from default packages |
| Diagnostics privacy | source text and resource URLs are redacted in public artifacts |
| Renderer parity | iOS and Android snapshots stay explainable |
| Accessibility | interactive nodes expose labels, roles, rects, and source ranges |

Use this case after touching packaging, diagnostics, event payloads, resource loading, or public docs.

## Performance: Size Ladder

This case is intentionally repetitive. It approximates a small article, a medium article, and a long article in one scrollable sample so shaping, paragraph publication, scrolling, and cache reuse can be compared by position.

### Small section

Markline lays out a short paragraph with ordinary Latin text, 中文内容, punctuation, and a [stable link](https://example.com/performance/small). The second pass should reuse the same font and shaping state.

### Medium section

The medium section repeats realistic prose across several paragraphs. A document renderer should keep line boxes stable while the viewport changes width, the user scrolls, and the same paragraph is measured again. This sentence adds inline code `layoutWidth`, **strong emphasis**, _soft emphasis_, and another mixed run 中文 English العربية हिन्दी.

### Long section

Long documents are where allocation and cache policy become visible. The text contains enough repeated words to exercise glyph-run reuse, but each paragraph keeps a distinct source range. Markline should publish one coherent generation and avoid reshaping during paint. Repeat this paragraph when comparing cold start with warm cache behavior.

## Performance: Shaping And Fallback Matrix

Latin English with ligatures: office efficient affine official.

CJK and punctuation: 中文排版需要观察「引号」、，。！？以及中英文之间的间距。

Arabic mixed with Latin: قبل النص العربية داخل السطر وبعده English and numbers 12345.

Hebrew mixed with neutral characters: עברית (link: https://example.com/rtl) [demo] {value} / ? !.

Indic scripts: हिन्दी मराठी বাংলা தமிழ் తెలుగు മലയാളം.

Thai without spaces: ภาษาไทยภาษาไทยภาษาไทยภาษาไทยภาษาไทย should remain breakable.

Emoji clusters: 👨‍👩‍👧‍👦 👍🏽 ❤️ 1️⃣ 🇨🇳 🇺🇸 text presentation and variation selectors should stay in the correct font run.

Observe glyph count, line breaks, fallback switches, cluster selection, caret affinity, and whether a second visit is faster than the first.

## Performance: Narrow Width And Long Tokens

This paragraph is meant to be viewed at a very narrow width. It mixes short words, long words, CJK text, punctuation, and an intentionally long token: https://example.com/markline/very/long/path/with/many/segments/that/should/not/cause/unbounded/layout/work.

中文中文中文中文中文中文中文中文中文中文中文中文中文中文中文中文中文中文。

The renderer should make a bounded decision for an unbreakable token, preserve surrounding text, avoid horizontal geometry corruption, and keep hit testing meaningful after repeated width changes.

## Performance: Structure And Inline Span Flood

# Nested structure

- Level one item with **bold**, _italic_, `code`, and [link](https://example.com/list/1).
  - Level two item with 中文 and العربية.
    - Level three item with emoji 👩🏽‍💻 and a long wrapping sentence for selection.
- Another item after nested content.

> A quote before a table should retain indentation and source ranges.

| Name | Direction | State |
| --- | --- | --- |
| Latin | LTR | ready |
| العربية | RTL | fallback |
| 中文 | LTR | shaped |

This paragraph intentionally alternates `code`, **strong**, _emphasis_, [links](https://example.com/span/a), 中文, العربية, and emoji 😀 many times so run splitting and merging are visible in profiling.

## Interaction: Resize And Generation Race

Start at the default width, scroll halfway, then change width and font scale repeatedly. Select from plain text into [a link](https://example.com/interaction/link), across `inline code`, CJK, and an RTL fragment العربية.

While the page is rebuilding, trigger the image resource below several times. A newer document generation must win; stale layout, selection, accessibility, and resource callbacks must not repaint the old frame.

Markdown Guide preview

Check hit testing, caret rectangles, selection rectangles, event delivery count, accessibility order, and scroll position after each resize.

## Interaction: Resource And Recovery Soak

This page combines two working image resources. To inspect failure and recovery, simulate an error in the host image loader, then retry the same image.

Markdown Guide preview

Tux retry image

The surrounding paragraphs must remain visible while resources load, fail, retry, cancel, and resolve out of order. Repeat navigation into this page and back to exercise lifecycle release, cache invalidation, and renderer fallback without leaked handles or duplicate events.

## Code Block Corpus

# Markline code block corpus

## Fenced JavaScript

```js
const greeting = "hello";
function add(a, b) {
  return a + b;
}
```

## Fenced TypeScript with Unicode

```typescript
type User = { name: string; score: number };
const 用户: User = { name: "tsuijunxi", score: 42 };
console.log(用户.name);
```

## Tilde Python

~~~python
def greet(name: str) -> str:
    message = f"hello, {name}"
    return message
~~~

## Fenced JSON

```json
{
  "name": "Markline",
  "features": ["parse", "layout", "events"],
  "enabled": true
}
```

## Fenced C preprocessor and pointers

```c
#include <stdio.h>
#define MARKLINE_ENABLED 1

static int add(int left, int right) {
    // Keep indentation and comments visible.
    return left + right;
}

int main(void) {
    const char* label = "Markline";
    printf("%s: %d\n", label, add(20, 22));
    return 0;
}
```

## Fenced C++ raw string

```cpp
#include <string>
const char* value = R"(literal
line two)";
```

## Indented code

    line one
    line two
    preserve    spacing

## Long line and empty line

```text

This line is intentionally long enough to exercise horizontal overflow and soft-wrap mapping: 0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ
```


## 图片嵌套：正文与引用

同一张 Markdown Guide 预览图分别放在正文、一级引用和二级引用中，使用 Markdown 图片语法；观察引用缩进后，图片右边缘是否超过正文边界。

### 文档正文

正文预览图

### 一级引用

> 引用中的大图：
>
> 一级引用预览图

### 二级引用

> > 再增加一层缩进：
> >
> > 二级引用预览图

## 图片嵌套：表格图片

表格中的图片使用 Markdown 图片语法，不指定宽高。观察图片加载后的单元格尺寸和行高。

| 图片 | 说明 |
| --- | --- |
| 表格预览缩略图 | 预览缩略图 |
| 普通文字 | 对照行高和单元格边界 |

## 图片嵌套：表格大图

同一张图使用 Markdown 图片语法，不指定宽高。观察图片参与列宽计算后的表格宽度；如果表格超过视窗，左右滑动，检查图片是否与单元格一起移动。

| 图片 | 说明 |
| --- | --- |
| 表格大图 | 观察图片列的布局 |
| 普通文字 | 表格内容宽度可以超过视窗 |

**123*456***789