# Markline's public API is consumed by source code and must retain stable names.
-keep class com.tsuijunxi.markline.api.** { *; }
-keep interface com.tsuijunxi.markline.api.** { *; }

# Native code resolves platform bridge and extension methods by their JVM names.
-keep class com.tsuijunxi.markline.native_.** { *; }
-keep interface com.tsuijunxi.markline.native_.** { *; }

# Keep native declarations even when applications enable aggressive shrinking.
-keepclasseswithmembernames,includedescriptorclasses class com.tsuijunxi.markline.** {
    native <methods>;
}
