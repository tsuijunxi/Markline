val marklineRoot = requireNotNull(buildscript.sourceFile).parentFile

include(":markline")
project(":markline").projectDir = File(marklineRoot, "src/adapter/android/markline")
