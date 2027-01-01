#
#  Markline.podspec
#  Markline
#
#  Created by tsuijunxi on 09/27/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

manifest = lambda do |name|
  File.readlines(File.join(__dir__, "config", name)).map(&:strip).reject(&:empty?)
end

production_files = manifest.call("markline_production_files.txt")
ios_core_files = manifest.call("markline_ios_core_files.txt")
ios_extension_files = manifest.call("markline_ios_extension_files.txt")
fribidi_files = manifest.call("markline_fribidi_files.txt")
markline_version = File.read(File.join(__dir__, "VERSION")).strip
header_file = lambda do |path|
  [".h", ".hh", ".hpp"].include?(File.extname(path))
end
ios_production_files = production_files
ios_header_dirs = (ios_production_files + ios_core_files + ios_extension_files)
  .map { |path| File.dirname(path) }
  .uniq
public_ios_header_names = %w[
  ImageDownloaderDelegate.h
  Markline.h
  MarklineConfig.h
  MarklineEngine.h
  MarklineEvent.h
  MarklineTypes.h
  MarklineCustomElement.h
  MarklineParam.h
  MarklineDocument.h
  MarklineStream.h
  MarklineView.h
  MarklinePlaybackView.h
]
public_ios_headers = public_ios_header_names.map do |name|
  "src/adapter/ios/api/#{name}"
end
private_core_headers = (ios_production_files + ios_core_files)
  .select { |path| header_file.call(path) } - public_ios_headers

Pod::Spec.new do |s|
  s.name             = 'Markline'
  s.version          = markline_version
  s.summary          = 'The iOS adapter for the Markline cross-platform Markdown rendering engine.'

  s.description      = <<-DESC
Markline parses Markdown and embedded HTML into a reusable layout model, then
renders it through platform adapters. This CocoaPod provides the iOS adapter;
Flutter and HarmonyOS have separate source integrations.
                       DESC

  s.license          = { :type => 'MIT', :file => 'LICENSE' }
  s.author           = 'tsuijunxi'
  s.homepage         = 'https://github.com/tsuijunxi/Markline'
  s.source           = { :git => 'https://github.com/tsuijunxi/Markline.git', :tag => "v#{s.version}" }
  s.preserve_paths = [
    "NOTICE",
    "src/base/thirdparty/VERSIONS.md",
    "src/base/thirdparty/**/VERSION.txt",
    "src/base/thirdparty/**/README_MARKLINE_VENDOR.md",
    "src/base/thirdparty/mdc4/markline.patch",
    "src/base/thirdparty/mdc4/LICENSE",
    "src/base/thirdparty/libunibreak/LICENCE",
    "src/base/thirdparty/utf8proc/LICENSE.md",
    "src/base/thirdparty/harfbuzz/COPYING",
    "src/base/thirdparty/fribidi/COPYING",
    "src/base/thirdparty/treesitter/runtime/LICENSE",
    "src/base/thirdparty/treesitter/runtime/src/unicode/LICENSE",
    "src/base/thirdparty/treesitter/json/LICENSE",
    "src/base/thirdparty/treesitter/javascript/LICENSE",
    "src/base/thirdparty/treesitter/typescript/LICENSE",
    "src/base/thirdparty/treesitter/python/LICENSE",
    "src/base/thirdparty/treesitter/c/LICENSE",
    "src/base/thirdparty/treesitter/cpp/LICENSE"
  ]

  s.requires_arc = true
  s.ios.deployment_target = '12.0'
  s.default_subspecs = "Core", "Extension", "TextEngine"
  s.pod_target_xcconfig = {
    "HEADER_SEARCH_PATHS" => (["$(inherited)"] + ios_header_dirs.map { |dir| "${PODS_TARGET_SRCROOT}/#{dir}" }).join(" ")
  }
  s.xcconfig = {
     "CLANG_CXX_LANGUAGE_STANDARD" => "c++14",
  }
  
  s.subspec "Core" do |ss|
    ss.frameworks = "ImageIO"
    ss.dependency "Markline/TextEngine"
    ss.source_files = ios_production_files + ios_core_files + [
      "src/base/thirdparty/treesitter/runtime/src/lib.c",
      "src/base/thirdparty/treesitter/json/src/parser.c",
      "src/base/thirdparty/treesitter/javascript/src/parser.c",
      "src/base/thirdparty/treesitter/javascript/src/scanner.c",
      "src/base/thirdparty/treesitter/typescript/src/parser.c",
      "src/base/thirdparty/treesitter/typescript/src/scanner.c",
      "src/base/thirdparty/treesitter/python/src/parser.c",
      "src/base/thirdparty/treesitter/python/src/scanner.c",
      "src/base/thirdparty/treesitter/c/src/parser.c",
      "src/base/thirdparty/treesitter/cpp/src/parser.c",
      "src/base/thirdparty/treesitter/cpp/src/scanner.c"
    ]
    ss.public_header_files = public_ios_headers
    ss.private_header_files = private_core_headers
    ss.preserve_paths = [
      "src/base/thirdparty/treesitter/runtime/**/*",
      "src/base/thirdparty/treesitter/common/**/*",
      "src/base/thirdparty/treesitter/json/**/*",
      "src/base/thirdparty/treesitter/javascript/**/*",
      "src/base/thirdparty/treesitter/typescript/**/*",
      "src/base/thirdparty/treesitter/python/**/*",
      "src/base/thirdparty/treesitter/c/**/*",
      "src/base/thirdparty/treesitter/cpp/**/*"
    ]
    ss.pod_target_xcconfig = {
      "GCC_PREPROCESSOR_DEFINITIONS" => "$(inherited) MARKLINE_HAS_TREE_SITTER=1",
      "HEADER_SEARCH_PATHS" => "$(inherited) ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/runtime/src ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/runtime/include ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/json/include ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/json/src ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/javascript/include/tree-sitter ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/typescript/include/tree-sitter ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/javascript/src ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/typescript/src ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/python/include/tree-sitter ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/python/src ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/c/include/tree-sitter ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/c/src ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/cpp/include/tree-sitter ${PODS_TARGET_SRCROOT}/src/base/thirdparty/treesitter/cpp/src"
    }
    ss.resource_bundles = {
      'markline_privacy' => ['src/adapter/ios/PrivacyInfo.xcprivacy']
    }
  end

  s.subspec "TextEngine" do |ss|
    ss.source_files = [
      "src/base/thirdparty/harfbuzz/src/harfbuzz.cc",
    ] + fribidi_files
    ss.private_header_files = fribidi_files.select { |path| header_file.call(path) }
    ss.preserve_paths = [
      "src/base/thirdparty/harfbuzz/src/**/*",
      "src/base/thirdparty/fribidi/lib/**/*",
      "src/base/thirdparty/harfbuzz/COPYING",
      "src/base/thirdparty/fribidi/COPYING",
    ]
    ss.pod_target_xcconfig = {
      "HEADER_SEARCH_PATHS" => "$(inherited) ${PODS_TARGET_SRCROOT}/src/base/thirdparty/harfbuzz/src ${PODS_TARGET_SRCROOT}/src/base/thirdparty/fribidi/lib",
    }
  end

  s.subspec "Extension" do |ss|
    ss.source_files = ios_extension_files
    ss.private_header_files = ios_extension_files.select { |path| header_file.call(path) }
    ss.dependency "Markline/Core"
    ss.dependency "SDWebImage"
  end

  s.subspec "Full" do |ss|
    ss.dependency "Markline/Core"
    ss.dependency "Markline/Extension"
    ss.dependency "Markline/TextEngine"
  end
end
