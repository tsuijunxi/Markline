//
//  attach.settings.gradle.kts
//  Markline
//
//  Created by tsuijunxi on 04/29/2023.
//  Copyright © 2023 tsuijunxi. All rights reserved.
//

val marklineRoot = requireNotNull(buildscript.sourceFile).parentFile

include(":markline")
project(":markline").projectDir = File(marklineRoot, "src/adapter/android/markline")
