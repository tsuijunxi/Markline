//
//  md4c_line_state_test.c
//  Markline
//
//  Created by tsuijunxi on 12/13/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

// A reused line must distinguish ordinary HTML from a registered business block.
// Include the parser implementation to make the previously uninitialized state
// deterministic instead of relying on whichever bytes happen to be on the stack.
#include "../../src/base/thirdparty/mdc4/md4c.c"

#include <assert.h>
#include <stdio.h>

static MD_OFFSET widget_end(MD_OFFSET beg, void* userdata) {
    (void)beg;
    return *(const MD_SIZE*)userdata;
}

int main(void) {
    const MD_CHAR raw_html[] = "<div>\nraw\n</div>";
    const MD_CHAR widget[] = "<widget>owned</widget>";
    MD_SIZE widget_size = sizeof(widget) - 1;
    MD_CTX context = {0};
    MD_LINE_ANALYSIS line = {0};
    OFF end = 0;
    context.text = widget;
    context.size = widget_size;
    context.code_indent_offset = 4;
    context.parser.custom_block = widget_end;
    context.userdata = &widget_size;
    assert(md_analyze_line(&context, 0, &end, &md_dummy_blank_line, &line) == 0);
    assert(line.type == MD_LINE_HTML && line.data == 8);

    context.text = raw_html;
    context.size = sizeof(raw_html) - 1;
    context.parser.custom_block = NULL;
    assert(md_analyze_line(&context, 0, &end, &md_dummy_blank_line, &line) == 0);
    assert(line.type == MD_LINE_HTML && line.data == 0);
    puts("md4c line state: ordinary HTML does not inherit a custom block marker");
    return 0;
}
