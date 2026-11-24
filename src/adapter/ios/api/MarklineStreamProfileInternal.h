//
//  MarklineStreamProfileInternal.h
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once
#import "MarklineStream.h"
namespace md { struct StreamBuildProfile; }
// Private adapter conversion. Public profile shape is identical in Debug and Release.
FOUNDATION_EXPORT MarklineStreamProfile * _Nonnull MLMakeStreamProfile(const md::StreamBuildProfile& value);
