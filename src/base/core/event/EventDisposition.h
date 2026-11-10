//
//  EventDisposition.h
//  Markline
//
//  Created by tsuijunxi on 11/11/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

namespace md {

enum class EventDisposition {
    Continue = 0,
    PreventDefault = 1,
    Handled = 2
};

} // namespace md
