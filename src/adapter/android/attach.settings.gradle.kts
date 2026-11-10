val androidRoot = requireNotNull(buildscript.sourceFile).parentFile

include(":markline")
project(":markline").projectDir = File(androidRoot, "markline")
