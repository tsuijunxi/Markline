#!/usr/bin/env ruby
#
#  test_diagnostics.rb
#  Markline
#
#  Created by tsuijunxi on 11/25/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

require "tmpdir"
require "open3"
require "shellwords"

Dir.chdir(File.expand_path("..", __dir__))
manifest = File.readlines("config/markline_production_files.txt", chomp: true).reject(&:empty?)
flags = (["src/base", "src/base/core", "src/adapter/android/markline/src/main/cpp/jni", "src/adapter/ios/native/diagnostics"] + manifest.map { |path| File.dirname(path) }.uniq).flat_map { |path| ["-I", path] }
cxx = Shellwords.split(ENV.fetch("CXX", "c++"))

def run!(*command)
  output, status = Open3.capture2e(*command)
  abort "#{command.shelljoin}\n#{output}" unless status.success?
  output
end

Dir.mktmpdir("markline-diagnostics-") do |directory|
  # Only the platform log API is stubbed; production Debug guards and trace implementations are compiled.
  File.write(File.join(directory, "jni.h"), "#pragma once\nusing jlong = long long;\n")
  Dir.mkdir(File.join(directory, "android"))
  File.write(File.join(directory, "android/log.h"), <<~HEADER)
    #pragma once
    #define ANDROID_LOG_DEBUG 3
    #define ANDROID_LOG_INFO 4
    #define ANDROID_LOG_ERROR 6
    int __android_log_print(int, const char*, const char*, ...);
  HEADER
  variants = {
    "debug" => [["-DDEBUG=1"], []],
    "debug-logs" => [["-DDEBUG=1"], ["--logs"]],
    "release" => [[], []],
    "release-logs-requested" => [["-DDEBUG=0"], ["--logs"]]
  }
  variants.each do |name, (defines, arguments)|
    binary = File.join(directory, name)
    run!(*cxx, "-std=c++14", "-O2", "-UNDEBUG", "-I", directory, *flags, *defines,
         "scripts/tests/diagnostics_build_test.cpp", "src/base/core/diagnostics/DiagnosticTrace.cpp",
         "src/base/core/diagnostics/RenderBuildMetrics.cpp", "src/adapter/ios/native/diagnostics/FontCacheDiagnostics.cpp",
         "src/base/core/text/PlatformFontBridge.cpp", "src/base/core/text/HarfBuzzFont.cpp", "src/base/core/text/HarfBuzzShapingRequest.cpp",
         "src/adapter/android/markline/src/main/cpp/jni/AndroidOpaqueHandleRegistry.cpp", "-o", binary)
    output = run!(binary, *arguments)
    abort "#{name}: disabled logs unexpectedly emitted" if output.include?("disabled-by-default") || output.include?("disabled-before-enable") || output.include?("disabled-after-toggle")
    logs = name == "debug-logs"
    abort "#{name}: incorrect trace output" unless output.include?("[MarklineCode]") == logs && output.include?("[MarklineStream]") == logs
    abort "#{name}: error log unexpectedly removed" unless output.include?("jni-error-")
    unless name.start_with?("debug")
      bytes = File.binread(binary)
      diagnostic_strings = ["[MarklineCode]", "[MarklineParse]", "jni-debug-", "font coverage provider unavailable",
                            "font misses codepoint", "font covers codepoint", "missing text, font family, or font blob", "shaping request ready"]
      abort "#{name}: diagnostic strings remain in binary" if diagnostic_strings.any? { |value| bytes.include?(value) }
    end
    puts "#{name}: trace isolation, metrics, font counters, JNI argument evaluation and binary strings OK"
  end
end
