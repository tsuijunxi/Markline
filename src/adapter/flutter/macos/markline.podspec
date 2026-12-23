#
#  markline.podspec
#  Markline
#
#  Created by tsuijunxi on 12/19/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

repo_root = File.expand_path('../../../..', File.realpath(__dir__))
Pod::Spec.new do |s|
  s.name = 'markline'
  s.version = File.read(File.join(repo_root, 'VERSION')).strip
  s.summary = 'Direct Flutter FFI access to the shared Markline C++ engine.'
  s.homepage = 'https://github.com/tsuijunxi/Markline'
  s.author = 'tsuijunxi'
  s.license = { :type => 'MIT', :text => File.read(File.join(repo_root, 'LICENSE')) }
  s.source = { :path => '.' }
  s.source_files = 'Classes/*.c'
  s.osx.deployment_target = '10.15'
  s.dependency 'FlutterMacOS'
  s.dependency 'MarklinePortable', s.version.to_s
  # Retain the C ABI even when all references originate in Dart FFI.
  s.user_target_xcconfig = { 'OTHER_LDFLAGS' => '$(inherited) -Wl,-u,_markline_abi_version' }
end
