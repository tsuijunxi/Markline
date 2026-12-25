//
//  CHeaderTest.c
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include "markline.h"
#include <assert.h>

int main(void) {
    MarklineOptions options;
    markline_options_init(&options);
    assert(markline_abi_version() == 9);
    assert(options.width == 320 && options.font_size == 16);
    assert(options.alignment == MARKLINE_ALIGN_NATURAL);
    assert(options.custom_elements == NULL && options.custom_element_count == 0);
    MarklineEngine* engine = NULL;
    assert(markline_engine_create(NULL, 0, &engine) == MARKLINE_INVALID_ARGUMENT);
    assert(engine == NULL);
    markline_engine_release(NULL);
    markline_document_release(NULL);
    markline_stream_release(NULL);
    return 0;
}
