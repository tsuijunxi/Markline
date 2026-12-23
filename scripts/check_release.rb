#!/usr/bin/env ruby

#
#  check_release.rb
#  Markline
#
#  Created by tsuijunxi on 11/11/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

require "pathname"
require "digest"

ROOT = Pathname.new(__dir__).parent
VERSION_PATTERN = /\A\d+\.\d+\.\d+(?:[-+][0-9A-Za-z.-]+)?\z/

def fail_check(message)
  warn "release check failed: #{message}"
  exit 1
end

version = ROOT.join("VERSION").read.strip
fail_check("VERSION is not semantic: #{version.inspect}") unless VERSION_PATTERN.match?(version)

changelog = ROOT.join("CHANGELOG.md").read
fail_check("CHANGELOG.md has no #{version} section") unless changelog.include?("## #{version} -")
flutter_pubspec = ROOT.join("src/adapter/flutter/pubspec.yaml").read
flutter_version = flutter_pubspec[/^version:\s*(\S+)\s*$/, 1]
fail_check("Flutter package version must match VERSION") unless flutter_version == version
portable_podspec = ROOT.join("MarklinePortable.podspec").read
fail_check("portable podspec must read VERSION") unless portable_podspec.include?("File.join(__dir__, 'VERSION')")


podspec = ROOT.join("Markline.podspec").read
fail_check("podspec must read VERSION") unless podspec.include?('File.join(__dir__, "VERSION")')

android_root_build = ROOT.join("sample/android/build.gradle").read
fail_check("Android build must read VERSION") unless android_root_build.include?("../../VERSION")
fail_check("Android versionCode must be derived from VERSION") unless android_root_build.include?("ext.marklineVersionCode")

{
  "app" => "sample/android/app/build.gradle",
  "markline" => "src/adapter/android/markline/build.gradle"
}.each do |module_name, build_file|
  module_build = ROOT.join(build_file).read
  version_owner = module_name == "app" ? "rootProject.ext." : ""
  fail_check("Android #{module_name} versionName must use the shared version") unless module_build.include?("versionName #{version_owner}marklineVersion")
  fail_check("Android #{module_name} versionCode must use the shared version") unless module_build.include?("versionCode #{version_owner}marklineVersionCode")
end

required_release_files = %w[
  CONTRIBUTING.md
  LICENSE
  NOTICE
  README.md
  RELEASING.md
  SECURITY.md
  .github/PULL_REQUEST_TEMPLATE.md
  .github/ISSUE_TEMPLATE/config.yml
  .github/workflows/ci.yml
  .github/workflows/release-candidate.yml
  scripts/ci_ios.sh
  scripts/ci_android.sh
  scripts/ci_android_instrumentation.sh
  scripts/ci_portable.sh
  sample/android/settings.gradle
  sample/android/app/build.gradle
  sample/android/gradlew
  sample/android/gradlew.bat
  sample/android/gradle.properties
  sample/android/gradle/wrapper/gradle-wrapper.jar
  sample/android/gradle/wrapper/gradle-wrapper.properties
]
required_release_files.each do |path|
  fail_check("missing release file #{path}") unless ROOT.join(path).file?
end

%w[
  scripts/ci_ios.sh
  scripts/ci_android.sh
  scripts/ci_android_instrumentation.sh
  gradlew
  sample/android/gradlew
].each do |path|
  fail_check("script is not executable: #{path}") unless ROOT.join(path).executable?
end

ios_project = ROOT.join("sample/ios/Markline.xcodeproj/project.pbxproj").read
%w[DEVELOPMENT_TEAM CODE_SIGN_IDENTITY PROVISIONING_PROFILE_SPECIFIER].each do |setting|
  fail_check("iOS example hard-codes #{setting}") if ios_project.include?(setting)
end

personal_state = Dir[
  ROOT.join("**/xcuserdata").to_s,
  ROOT.join("**/*.xcuserstate").to_s,
  ROOT.join("**/.idea").to_s
]
fail_check("personal IDE state is present: #{personal_state.first}") unless personal_state.empty?

manifest_names = %w[
  markline_production_files.txt
  markline_ios_core_files.txt
  markline_ios_extension_files.txt
  markline_android_native_files.txt
  markline_fribidi_files.txt
]

manifest_names.each do |name|
  entries = ROOT.join("config", name).readlines(chomp: true).map(&:strip).reject(&:empty?)
  duplicate = entries.group_by(&:itself).find { |_, values| values.length > 1 }
  fail_check("#{name} repeats #{duplicate.first}") if duplicate
  entries.each do |entry|
    path = ROOT.join(entry)
    fail_check("#{name} references missing file #{entry}") unless path.file?
  end
end

required_licenses = %w[
  LICENSE
  src/base/thirdparty/mdc4/LICENSE
  src/base/thirdparty/fribidi/COPYING
  src/base/thirdparty/harfbuzz/COPYING
  src/base/thirdparty/libunibreak/LICENCE
  src/base/thirdparty/treesitter/runtime/LICENSE
  src/base/thirdparty/treesitter/runtime/src/unicode/LICENSE
  src/base/thirdparty/treesitter/json/LICENSE
  src/base/thirdparty/treesitter/javascript/LICENSE
  src/base/thirdparty/treesitter/typescript/LICENSE
  src/base/thirdparty/treesitter/python/LICENSE
  src/base/thirdparty/treesitter/c/LICENSE
  src/base/thirdparty/treesitter/cpp/LICENSE
  src/base/thirdparty/utf8proc/LICENSE.md
  sample/android/src/main/assets/fonts/LICENSE
]
required_licenses.each do |path|
  fail_check("missing license #{path}") unless ROOT.join(path).file?
end

expected_font_sha256 = "79b7c6c55061f23e264446ae99697a9fc7140b30b2307efc29a16c0957772423"
%w[
  src/base/thirdparty/harfbuzz/src/wasm/sample/c/test.ttf
  sample/android/src/main/assets/fonts/Roboto-Regular.ttf
].each do |path|
  actual_sha256 = Digest::SHA256.file(ROOT.join(path)).hexdigest
  fail_check("font fixture #{path} changed; review its license and update NOTICE") unless actual_sha256 == expected_font_sha256
end

Dir[ROOT.join("*.md")].each do |document|
  File.read(document).scan(/\[[^\]]+\]\(([^)]+)\)/).flatten.each do |target|
    next if target.start_with?("http://", "https://", "#")
    path = target.split("#", 2).first
    fail_check("#{File.basename(document)} links to missing #{target}") unless ROOT.join(path).exist?
  end
end

generated_paths = %w[
  sample/ios/Pods
  src/adapter/android/.gradle
  sample/android/.gradle
  sample/android/build
  sample/android/app/build
  src/adapter/android/markline/.cxx
  src/adapter/android/markline/build
]
present_generated_paths = generated_paths.select { |path| ROOT.join(path).exist? }
unless present_generated_paths.empty?
  warn "release check warning: generated paths are present: #{present_generated_paths.join(', ')}"
end

puts "Markline release metadata OK for #{version}"
