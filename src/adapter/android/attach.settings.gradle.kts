//
//  attach.settings.gradle.kts
//  Markline
//
//  Created by tsuijunxi on 04/29/2023.
//  Copyright © 2023 tsuijunxi. All rights reserved.
//

val androidRoot = requireNotNull(buildscript.sourceFile).parentFile

include(":markline")
project(":markline").projectDir = File(androidRoot, "markline")
