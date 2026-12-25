#
#  MarklinePortable.podspec
#  Markline
#
#  Created by tsuijunxi on 12/19/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

# Shared C++/C ABI target for Flutter and other direct engine consumers.
# It deliberately excludes the UIKit adapter and its native view factories.
read_manifest = lambda do |name|
  File.readlines(File.join(__dir__, 'config', name)).map(&:strip).reject(&:empty?)
end
production = read_manifest.call('markline_production_files.txt')
fribidi = read_manifest.call('markline_fribidi_files.txt')
portable = Dir.glob(File.join(__dir__, 'src/adapter/common/*.{h,cpp}')).map do |path|
  path.delete_prefix("#{__dir__}/")
end
portable << 'src/adapter/common/apple/PortableSystemFonts_Apple.cpp'
syntax_sources = ['src/adapter/common/vendor/TreeSitter_runtime_lib.c']
syntax_headers = ['src/base/thirdparty/treesitter/runtime/include', 'src/base/thirdparty/treesitter/runtime/src']
%w[json javascript typescript python c cpp].each do |language|
  directory = "src/base/thirdparty/treesitter/#{language}"
  syntax_sources << "src/adapter/common/vendor/TreeSitter_#{language}_parser.c"
  scanner = "#{directory}/src/scanner.c"
  syntax_sources << "src/adapter/common/vendor/TreeSitter_#{language}_scanner.c" if File.exist?(File.join(__dir__, scanner))
  syntax_headers.concat(["#{directory}/src", "#{directory}/include", "#{directory}/include/tree-sitter"])
end
sources = production + fribidi + portable + syntax_sources + ['src/base/thirdparty/harfbuzz/src/harfbuzz.cc']
include_dirs = sources.map { |path| File.dirname(path) }.uniq + syntax_headers + [
  'src/base/thirdparty/harfbuzz/src', 'src/base/thirdparty/fribidi/lib'
]

Pod::Spec.new do |s|
  s.name = 'MarklinePortable'
  s.version = File.read(File.join(__dir__, 'VERSION')).strip
  s.summary = 'The shared Markline C++ engine and owned C ABI, without platform views.'
  s.homepage = 'https://github.com/tsuijunxi/Markline'
  s.author = 'tsuijunxi'
  s.license = { :type => 'MIT', :file => 'LICENSE' }
  s.source = { :git => 'https://github.com/tsuijunxi/Markline.git', :tag => "v#{s.version}" }
  s.ios.deployment_target = '12.0'
  s.osx.deployment_target = '10.15'
  s.source_files = sources
  public_headers = ['src/adapter/common/markline.h', 'src/adapter/common/markline_custom_element.h']
  s.public_header_files = public_headers
  s.private_header_files = sources.select { |path| %w[.h .hh .hpp].include?(File.extname(path)) } - public_headers
  s.libraries = 'c++'
  s.frameworks = 'CoreText', 'CoreFoundation', 'CoreGraphics', 'ImageIO'
  s.preserve_paths = ['NOTICE', 'config/*.txt', 'src/base/thirdparty/**/*']
  # Match the CMake library's C-only export surface, generated from its header.
  s.script_phase = {
    :name => 'Generate Markline C ABI exports',
    :execution_position => :before_compile,
    :input_files => ['${PODS_TARGET_SRCROOT}/src/adapter/common/markline.h', '${PODS_TARGET_SRCROOT}/src/adapter/common/markline_custom_element.h'],
    :output_files => ['${DERIVED_FILE_DIR}/MarklinePortable.exports'],
    :script => <<-'SH'
set -eu
/usr/bin/ruby -e 'puts ARGV.map { |path| File.read(path) }.join("\n").scan(/^MARKLINE_API.*?\b(markline_[a-z_]+)\(/).flatten.map { |name| "_#{name}" }' "$SCRIPT_INPUT_FILE_0" "$SCRIPT_INPUT_FILE_1" > "$SCRIPT_OUTPUT_FILE_0"
SH
  }
  s.pod_target_xcconfig = {
    'CLANG_CXX_LANGUAGE_STANDARD' => 'c++14',
    'GCC_PREPROCESSOR_DEFINITIONS' => '$(inherited) MARKLINE_HAS_TREE_SITTER=1',
    'GCC_SYMBOLS_PRIVATE_EXTERN' => 'YES',
    'GCC_INLINES_ARE_PRIVATE_EXTERN' => 'YES',
    'EXPORTED_SYMBOLS_FILE' => '$(DERIVED_FILE_DIR)/MarklinePortable.exports',
    'HEADER_SEARCH_PATHS' => (['$(inherited)'] + include_dirs.map { |path| "\"${PODS_TARGET_SRCROOT}/#{path}\"" }).join(' ')
  }
end
