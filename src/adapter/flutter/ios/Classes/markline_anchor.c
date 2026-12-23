//
//  markline_anchor.c
//  Markline
//
//  Created by tsuijunxi on 12/19/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#include <MarklinePortable/markline.h>

/* A C-only linking anchor. No UIKit view or platform channel is involved. */
__attribute__((used, visibility("default")))
uint32_t markline_flutter_abi_version(void) { return markline_abi_version(); }
