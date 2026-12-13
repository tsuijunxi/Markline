#!/usr/bin/env ruby

#
#  test_core_boundaries.rb
#  Markline
#
#  Created by tsuijunxi on 11/11/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

require "tmpdir"
require "open3"
require "shellwords"

root = File.expand_path("..", __dir__)
Dir.chdir(root)
manifest = File.readlines("config/markline_production_files.txt", chomp: true).reject(&:empty?)
abort "production manifest contains duplicates" unless manifest.uniq == manifest
manifest.each { |path| abort "missing production file: #{path}" unless File.file?(path) }
includes = ["src/base", "src/base/core"] + manifest.map { |path| File.dirname(path) }.uniq
flags = includes.flat_map { |path| ["-I", path] }
flags += ["-Isrc/base/thirdparty/harfbuzz/src"]
cc = Shellwords.split(ENV.fetch("CC", "cc"))
cxx = Shellwords.split(ENV.fetch("CXX", "c++"))

def run!(*command)
  output, status = Open3.capture2e(*command)
  abort "#{command.shelljoin}\n#{output}" unless status.success?
end

Dir.mktmpdir("markline-core-boundaries-") do |directory|
  hash_binary = File.join(directory, "string-hash-test")
  puts "Compiling standalone StringHash header/hash tests"
  run!(*cxx, "-std=c++14", "-O0", "-UNDEBUG", "-Isrc/base/utils", "scripts/tests/string_hash_test.cpp", "-o", hash_binary)
  run!(hash_binary)

  c_sources = manifest.select { |path| path.end_with?(".c") && path.match?(%r{/(libunibreak|utf8proc)/}) }
  objects = c_sources.each_with_index.map do |source, index|
    object = File.join(directory, "vendor-#{index}.o")
    run!(*cc, "-std=c99", "-O0", *flags, "-c", source, "-o", object)
    object
  end
  sources = %w[
    scripts/tests/core_boundaries_test.cpp
    src/base/core/layout/BlockViewport.cpp
    src/base/core/layout/ResourceSizing.cpp
    src/base/core/layout/ResourceSizeRegistry.cpp
    src/base/core/layout/InlineItem.cpp
    src/base/core/render/GlyphRunPaint.cpp
    src/base/core/text/TextShaper.cpp
    src/base/core/text/UnicodePositionMap.cpp
    src/base/core/text/UnicodeTextPreparation.cpp
    src/base/core/text/ScriptLanguageResolver.cpp
    src/base/core/text/HarfBuzzGlyphRunProduction.cpp
    src/base/core/text/HarfBuzzShaperAdapter.cpp
    src/base/core/text/HarfBuzzTextShaper.cpp
    src/base/core/text/HarfBuzzFont.cpp
    src/base/core/text/HarfBuzzShapingRequest.cpp
    src/base/core/text/HarfBuzzVendor.cpp
    src/base/utils/TextBoundary.cpp
    src/base/utils/UnicodeUtil.cpp
    src/base/utils/adapters/Unicode.cpp
    src/base/utils/adapters/LineBreak.cpp
    src/base/utils/adapters/HarfBuzz.cpp
    src/base/thirdparty/harfbuzz/src/harfbuzz.cc
  ]
  { "debug" => ["-DDEBUG=1"], "release" => ["-DDEBUG=0"] }.each do |variant, defines|
    binary = File.join(directory, "core-boundaries-#{variant}")
    puts "Compiling standalone C++14 boundary/cache/shaping tests (#{variant})"
    run!(*cxx, "-std=c++14", "-O0", "-UNDEBUG", *defines, "-pthread", *flags, *sources, *objects, "-o", binary)
    run!(binary, "src/base/thirdparty/harfbuzz/src/wasm/sample/c/test.ttf")
    puts "#{variant}: boundary/cache/shaping tests OK"
  end
end
puts "Markline core boundary/cache/shaping tests OK (real HarfBuzz)"
