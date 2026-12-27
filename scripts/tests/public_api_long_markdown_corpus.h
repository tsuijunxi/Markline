//
//  public_api_long_markdown_corpus.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#include <string>
#include <vector>

namespace public_api_long_corpus {

struct Profile {
    const char* name;
    const char* prefix;
    std::vector<std::string> sections;
    const char* suffix;
};

inline const std::vector<Profile>& profiles() {
    static const std::vector<Profile> values = {
        {"LatinParagraph", "", {
            "A rendering engine must retain the relationship between displayed text and source bytes as lines wrap. ",
            "Different documents may share immutable font data, but their layout and publication state remain independent. ",
            "Punctuation (including parentheses), numbers 12345, and exceptionallylongidentifiers exercise emergency wrapping. "
        }, "\n"},
        {"CjkParagraph", "", {
            "中文长段落需要同时处理标点避头尾、英文单词边界以及不同字体的基线。",
            "「引用内容」与《文档标题》连续出现时，换行后不能丢失字符，也不能改变源码映射。",
            "混排 English words、版本号 2.4.1 和数字 123456，观察窄列中的断行与整形结果。"
        }, "\n"},
        {"BidiParagraph", "", {
            "العربية مرحبا بالعالم مع English words والأرقام 12345. ",
            "שלום עולם עם **טקסט מודגש** וקישור [guide](https://example.com/rtl). ",
            "中文与 العربية、עברית 混合，括号 (abc 42) 和标点仍需保持正确阅读顺序。 "
        }, "\n"},
        {"WideTable", "| Stage | Input | Output | Status | Notes |\n| :--- | :--- | ---: | :---: | :--- |\n", {
            "| Parse | Markdown &amp; entities | 128 | ready | Source ranges stay local to the document |\n",
            "| Layout | 中文 **正文** and English | 256 | done | [Details](https://example.com/layout) |\n",
            "| Publish | שלום العربية 123 | 512 | stable | Independent immutable snapshots |\n"
        }, "\n"},
        {"CppCodeBlock", "```cpp\n#include <string>\n#include <vector>\nvoid buildDocuments() {\n", {
            "    const std::string source = \"Markdown **text** with UTF-8 中文\";\n",
            "    for (const auto& item : items) { if (item.ready()) results.push_back(item.build()); }\n",
            "    // Retain the snapshot while consumers inspect glyph positions and source ranges.\n",
            "    auto snapshot = document.presentationSnapshot(); /* independent document state */\n"
        }, "}\n```\n"},
        {"JsonCodeBlock", "```json\n[\n", {
            "  {\"stage\": \"parse\", \"enabled\": true, \"count\": 128, \"labels\": [\"中文\", \"English\"]},\n",
            "  {\"stage\": \"layout\", \"ready\": false, \"width\": 320.5, \"options\": {\"rtl\": true}},\n",
            "  {\"stage\": \"publish\", \"error\": null, \"message\": \"line\\nbreak and unicode 中文\"},\n"
        }, "  {}\n]\n```\n"},
        {"NestedLists", "# Delivery checklist\n\n", {
            "- [x] Parse the document\n  - Preserve **source ranges**\n  - Decode &amp; without losing ownership\n",
            "- [ ] Lay out mixed content\n  1. Shape 中文 and العربية\n  2. Retain `glyph runs`\n     - Keep nested markers aligned\n",
            "- [x] Publish a snapshot\n  - [Guide](https://example.com/publish)\n  - Validate immutable state\n"
        }, "\nA final paragraph outside the list.\n"},
        {"NestedQuotes", "# Review notes\n\n", {
            "> ## A quoted section\n> Text with **emphasis** and [a link](https://example.com/quote).\n>\n",
            "> > Nested quote: 中文、עברית and numbers 123.\n> > A second line retains its container.\n>\n",
            "> - A quoted list item\n> - Another item with `inline code`\n>\n"
        }, "\nOutside the quotation.\n"},
        {"InlineStyles", "# Inline formatting\n\n", {
            "A **strong phrase**, *emphasis*, ***both styles*** and ~~removed text~~ share a line.\n\n",
            "Use `std::shared_ptr<Document>` next to [**styled links**](https://example.com/api), H<sub>2</sub>O and x<sup>2</sup>.\n\n",
            "<u>Underlined content</u>, escaped \\*stars\\*, &quot;entities&quot; and &#x1F680; remain selectable.\n\n"
        }, ""},
        {"GraphemeParagraph", "", {
            "Emoji 👩‍💻 👨‍👩‍👧‍👦 🇨🇳 👍🏽 and combining e\xcc\x81 / a\xcc\x88 retain complete clusters. ",
            "देवनागरी हिन्दी और বাংলা লেখা meet Latin office affinity and ligature candidates. ",
            "中文标点、العربية مرحبا、עברית שלום and 👩🏽‍🚀 continue across narrow lines. "
        }, "\n"},
        {"MixedChapters", "# Rendering handbook\n\n", {
            "## Parsing\n\nDecode &amp; and preserve [links](https://example.com/parser). 中文正文与 **bold text** wrap together.\n\n",
            "## Layout\n\n> Keep logical order separate from visual order.\n> עברית العربية 123\n\n- [x] Shape\n- [ ] Publish\n\n",
            "## Data\n\n| Input | Result |\n| --- | ---: |\n| 中文 | 128 |\n| `glyph` | 256 |\n\n",
            "## Example\n\n```javascript\nconst result = { ready: true, text: '中文' };\nconsole.log(result);\n```\n\n"
        }, "## Conclusion\n\nThe final section must survive the entire build.\n"},
        {"ManyBlocks", "# Block boundaries\n\n", {
            "A short paragraph ends here.\n\n---\n\n",
            "### A local heading\n\nAnother paragraph with *emphasis* and `code`.\n\n",
            "> A short quotation.\n\n1. First item\n2. Second item\n\n",
            "```python\nanswer = 42\nprint(answer)\n```\n\n"
        }, "End of the document.\n"}
    };
    return values;
}

inline std::string document(size_t profile, size_t minimumBytes) {
    const auto& value = profiles().at(profile);
    std::string source = value.prefix;
    size_t section = 0;
    // Append complete sections so UTF-8, table rows and code delimiters stay intact.
    while (source.size() < minimumBytes) source += value.sections[section++ % value.sections.size()];
    source += value.suffix;
    return source;
}

} // namespace public_api_long_corpus
