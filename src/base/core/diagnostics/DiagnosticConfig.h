//
//  DiagnosticConfig.h
//  Markline
//
//  Created by tsuijunxi on 11/25/2026.
//  Copyright © 2026 tsuijunxi. All rights reserved.
//

#pragma once

#if (defined(DEBUG) && DEBUG) || defined(_DEBUG)
#define MARKLINE_DEBUG_DIAGNOSTICS 1
#define MARKLINE_DIAGNOSTIC(...) do { __VA_ARGS__; } while (false)
#else
#define MARKLINE_DEBUG_DIAGNOSTICS 0
#define MARKLINE_DIAGNOSTIC(...) do {} while (false)
#endif

#if MARKLINE_DEBUG_DIAGNOSTICS && defined(MARKLINE_ENABLE_DIAGNOSTIC_LOGS) && MARKLINE_ENABLE_DIAGNOSTIC_LOGS
#define MARKLINE_DIAGNOSTIC_LOGS 1
#else
#define MARKLINE_DIAGNOSTIC_LOGS 0
#endif
