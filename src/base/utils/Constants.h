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
