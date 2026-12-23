//
//  md4c_strikethrough_test.c
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

// GFM strikethrough must work next to words, including CJK, without eating spaces.
#include "md4c.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

typedef struct { char text[1024]; size_t size; int deletions; } Result;
static int block(MD_BLOCKTYPE type, void* detail, void* data) { (void)type; (void)detail; (void)data; return 0; }
static int enter(MD_SPANTYPE type, void* detail, void* data) { (void)detail; if(type == MD_SPAN_DEL) ((Result*)data)->deletions++; return 0; }
static int leave(MD_SPANTYPE type, void* detail, void* data) { (void)type; (void)detail; (void)data; return 0; }
static int text(MD_TEXTTYPE type, const MD_CHAR* bytes, MD_SIZE size, void* data) {
    Result* result = data; (void)type;
    assert(result->size + size < sizeof(result->text));
    memcpy(result->text + result->size, bytes, size); result->size += size;
    result->text[result->size] = 0; return 0;
}
static void check(const char* source, const char* expected, int deletions) {
    Result result = {{0}, 0, 0};
    MD_PARSER parser = {0};
    parser.flags = MD_FLAG_STRIKETHROUGH;
    parser.enter_block = block; parser.leave_block = block;
    parser.enter_span = enter; parser.leave_span = leave; parser.text = text;
    assert(md_parse(source, (MD_SIZE)strlen(source), &parser, &result) == 0);
    if(strcmp(result.text, expected) != 0 || result.deletions != deletions) {
        fprintf(stderr, "strikethrough regression: %s => %s (%d spans), expected %s (%d spans)\n", source, result.text, result.deletions, expected, deletions);
        assert(0);
    }
}
int main(void) {
    check("before~~deleted~~after", "beforedeletedafter", 1);
    check("原记录~~已经稳定~~继续复核", "原记录已经稳定继续复核", 1);
    check("~~删除线~~保留措辞", "删除线保留措辞", 1);
    check("~~Hi~~ Hello, ~there~ world!", "Hi Hello, there world!", 2);
    check("before ~~two words~~ after", "before two words after", 1);
    check("~~ text~~", "~~ text~~", 0);
    check("~~text ~~", "~~text ~~", 0);
    check("This ~~~not~~~ strike.", "This ~~~not~~~ strike.", 0);
    check("\\~\\~literal\\~\\~", "~~literal~~", 0);
    check("`~~literal~~`", "~~literal~~", 0);
    check("```\n~~literal~~\n```", "~~literal~~\n", 0);
    check("~~first\n\nsecond~~", "~~firstsecond~~", 0);
    check("(~~deleted~~)", "(deleted)", 1);
    puts("md4c strikethrough: word/CJK adjacency, whitespace, escapes and code boundaries OK");
    return 0;
}
