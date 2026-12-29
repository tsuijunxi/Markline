#!/usr/bin/env ruby
#
#  test_android_missing_glyph.rb
#  Markline
#
#  Created by tsuijunxi on 11/12/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

require 'tmpdir'
require 'open3'

root = File.expand_path('..', __dir__)
runtime = 'src/adapter/android/markline/src/main/cpp/runtime'
sources = %w[
  src/base/core/layout/InlineItem.cpp
  src/base/core/text/TextShaper.cpp
  src/base/core/text/UnicodePositionMap.cpp
  src/base/core/text/UnicodeTextPreparation.cpp
  src/base/core/text/ScriptLanguageResolver.cpp
  src/base/core/text/HarfBuzzTextShaper.cpp
  src/base/core/text/HarfBuzzFont.cpp
  src/base/core/text/HarfBuzzVendor.cpp
  src/base/core/text/PlatformFontBridge.cpp
  src/base/core/text/FriBidiVendor.cpp
  src/base/core/text/FriBidiResolver.cpp
  src/base/core/layout/BidiResolver.cpp
  src/base/utils/adapters/Bidi.cpp
  src/base/core/render/GlyphRunPaint.cpp
  src/base/utils/TextBoundary.cpp
  src/base/utils/UnicodeUtil.cpp
  src/base/utils/adapters/Unicode.cpp
  src/base/utils/adapters/LineBreak.cpp
  src/base/utils/adapters/HarfBuzz.cpp
  src/base/thirdparty/harfbuzz/src/harfbuzz.cc
]
sources += %w[AndroidTypefaceBlobBridge.cpp AndroidAssetFontProviderRuntime.cpp AndroidFontCatalogRegistry.cpp AndroidFontFamilyCatalog.cpp
              AndroidFontFallbackResolver.cpp AndroidFontRunProvider.cpp AndroidParagraphTextRuntimeAdapter.cpp AndroidOwnedFontShaper.cpp
              AndroidRetainedGlyphBackend.cpp AndroidGlyphOutlinePathBackend.cpp AndroidHarfBuzzGlyphOutlineExtractor.cpp].map { |name| "#{runtime}/#{name}" }
includes = Dir.glob(File.join(root, 'src/base/**/*.h')).map { |file| File.dirname(file) }.uniq.sort
# Resolve our LineBreak.h/Unicode.h wrappers before vendor headers on case-insensitive filesystems.
flags = ['-I', File.join(root, 'src/base/utils/adapters')] +
        (includes + [File.join(root, runtime)]).flat_map { |dir| ['-I', dir] }
run = lambda do |*command|
  out, status = Open3.capture2e(*command, chdir: root)
  puts out unless out.empty?
  abort "Command failed: #{command.first} (#{status.exitstatus})" unless status.success?
end
Dir.mktmpdir('markline-missing-glyph-') do |build|
  puts 'Compiling Android font candidate cache regression'
  catalog_binary = File.join(build, 'font-catalog-cache')
  run.call(ENV.fetch('CXX', 'c++'), '-std=c++14', '-O0', '-UNDEBUG', '-pthread', *flags,
           File.join(root, 'scripts/tests/android_font_catalog_cache_test.cpp'),
           File.join(root, runtime, 'AndroidFontFamilyCatalog.cpp'), '-o', catalog_binary)
  run.call(catalog_binary)

  vendor = File.readlines(File.join(root, 'config/markline_production_files.txt'), chomp: true).select do |file|
    file.end_with?('.c') && (file.include?('/libunibreak/') || file.include?('/utf8proc/'))
  end
  vendor += File.readlines(File.join(root, 'config/markline_fribidi_files.txt'), chomp: true).select { |file| file.end_with?('.c') }
  objects = vendor.each_with_index.map do |file, index|
    object = File.join(build, "vendor-#{index}.o")
    run.call(ENV.fetch('CC', 'cc'), '-std=c99', '-O0', *flags, '-c', File.join(root, file), '-o', object)
    object
  end
  puts 'Compiling real HarfBuzz missing-character regression'
  binary = File.join(build, 'missing-glyph')
  run.call(ENV.fetch('CXX', 'c++'), '-std=c++14', '-O0', '-UNDEBUG', '-pthread', *flags,
           File.join(root, 'scripts/tests/android_missing_glyph_test.cpp'), File.join(root, 'scripts/tests/android_bold_synthesis_test.cpp'), File.join(root, 'scripts/tests/android_retained_font_test.cpp'), File.join(root, 'scripts/tests/unicode_position_lookup_test.cpp'), *sources.map { |file| File.join(root, file) }, *objects, '-o', binary)
  run.call(binary, File.join(root, 'src/base/thirdparty/harfbuzz/src/wasm/sample/c/test.ttf'))
  %W[#{runtime}/AndroidParagraphTextRuntimeAdapter.cpp src/base/core/layout/ParagraphFragmentBuilder.cpp].each do |file|
    run.call(ENV.fetch('CXX', 'c++'), '-std=c++14', '-fsyntax-only', *flags, File.join(root, file))
  end
end
puts 'Android missing-character regression passed'
