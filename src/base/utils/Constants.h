//
//  Constants.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

namespace md {

enum class Align : int {
    Natural = 0,
    Left = 1,
    Right = 2,
    Center = 3,
    Justified = 4
};

enum class IssueSeverity {
    Info,
    Warning,
    Blocking
};

}
