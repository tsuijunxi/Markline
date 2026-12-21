//
//  CHeaderTest.c
//  Markline
//
//  Created on 12/19/2026.
//

#include "markline.h"
#include <assert.h>

int main(void) {
    MarklineOptions options;
    markline_options_init(&options);
    assert(markline_abi_version() == 5);
    assert(options.width == 320 && options.font_size == 16);
    MarklineEngine* engine = NULL;
    assert(markline_engine_create(NULL, 0, &engine) == MARKLINE_INVALID_ARGUMENT);
    assert(engine == NULL);
    markline_engine_release(NULL);
    markline_document_release(NULL);
    markline_stream_release(NULL);
    return 0;
}
