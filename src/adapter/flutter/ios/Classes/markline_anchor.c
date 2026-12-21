//
//  markline_anchor.c
//  Markline
//
//  Created on 12/19/2026.
//

#include <MarklinePortable/markline.h>

/* A C-only linking anchor. No UIKit view or platform channel is involved. */
__attribute__((used, visibility("default")))
uint32_t markline_flutter_abi_version(void) { return markline_abi_version(); }
