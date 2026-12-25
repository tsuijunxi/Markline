#!/usr/bin/env ruby

#
#  test_entity_source_mapping.rb
#  Markline
#
#  Created by tsuijunxi on 11/11/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

# Headless parser/AST regressions, independent of the XCTest target.
require "tmpdir"
require "open3"
require "shellwords"

root = File.expand_path("..", __dir__)
Dir.chdir(root)
manifest = File.readlines("config/markline_production_files.txt", chomp: true).reject(&:empty?)
abort "production manifest contains duplicates" unless manifest.uniq == manifest
manifest.each { |path| abort "missing production file: #{path}" unless File.file?(path) }
includes = ["src/base", "src/base/core"] + manifest.map { |path| File.dirname(path) }.uniq
flags = (includes + ["src/base/thirdparty/harfbuzz/src", "src/base/thirdparty/fribidi/lib"]).flat_map { |path| ["-I", path] }
flags += ["-fsanitize=thread", "-g"] if ENV["MARKLINE_THREAD_SANITIZER"] == "1"
cc = Shellwords.split(ENV.fetch("CC", "cc"))
cxx = Shellwords.split(ENV.fetch("CXX", "c++"))
# Run the same parser regressions with Release diagnostics disabled when requested.
debug_define = ENV["MARKLINE_TEST_BUILD"] == "release" ? "-DDEBUG=0" : "-DDEBUG=1"

def run!(*command)
  output, status = Open3.capture2e(*command)
  abort "#{command.shelljoin}\n#{output}\n#{status}" unless status.success?
  output
end

# SyntaxNode virtual projection methods also reference semantic/RenderNode
# implementations. Include streaming publication for source-range regressions,
# but exclude platform painting, which these tests never call.
sources = manifest.select do |path|
  path.end_with?(".cpp", ".c") &&
    path.match?(%r{src/base/(nodes/|specs/|config/|utils/|platform/|core/(CustomElement[^/]*\.cpp|RenderDocumentBuilder\.cpp|diagnostics/|parser/|text/|layout/|render/|event/|stream/)|thirdparty/(mdc4/|libunibreak/|utf8proc/))}) &&
    File.basename(path) != "RenderPlanPainter.cpp"
end

sources += File.readlines("config/markline_fribidi_files.txt", chomp: true).select { |path| path.end_with?(".c") }
sources << "src/base/thirdparty/harfbuzz/src/harfbuzz.cc"

Dir.mktmpdir("markline-entity-mapping-") do |directory|
  scheduler_test = File.join(directory, "stream-build-scheduler")
  run!(*cxx, "-std=c++14", "-O2", "-UNDEBUG", "-I", "src/base/core/stream", "scripts/tests/stream_build_scheduler_test.cpp", "-o", scheduler_test)
  puts run!(scheduler_test)
  line_state_test = File.join(directory, "md4c-line-state")
  run!(*cc, "-std=c99", "-O0", "-UNDEBUG", *flags, "scripts/tests/md4c_line_state_test.c", "-o", line_state_test)
  puts run!(line_state_test)
  strike_test = File.join(directory, "md4c-strikethrough")
  run!(*cc, "-std=c99", "-O0", "-UNDEBUG", *flags, "scripts/tests/md4c_strikethrough_test.c", "src/base/thirdparty/mdc4/md4c.c", "-o", strike_test)
  puts run!(strike_test)
  objects = sources.select { |path| path.end_with?(".c") }.each_with_index.map do |source, index|
    object = File.join(directory, "vendor-#{index}.o")
    run!(*cc, "-std=c99", "-O0", *flags, "-c", source, "-o", object)
    object
  end
  binary = File.join(directory, "entity-source-mapping")
  puts "Compiling standalone C++14 parser/entity source mapping tests"
  run!(*cxx, "-std=c++14", "-O0", "-UNDEBUG", debug_define, "-pthread", *flags,
    "scripts/tests/entity_source_mapping.cpp", "scripts/tests/headless_factory_provider.cpp",
    "scripts/tests/parser_concurrency_test.cpp",
    "scripts/tests/entity_selection_test.cpp",
    "scripts/tests/copy_path_ownership_test.cpp",
    "scripts/tests/inline_frame_geometry_test.cpp",
    "scripts/tests/custom_content_measure_test.cpp",
    "scripts/tests/linked_image_test.cpp",
    "scripts/tests/stream_task_source_mapping_test.cpp",
    *sources.select { |path| path.end_with?(".cpp", ".cc") }, *objects, "-o", binary)
  puts run!(binary)
end
puts "Markline parser/entity source mapping tests OK"
