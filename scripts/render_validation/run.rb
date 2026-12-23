#!/usr/bin/env ruby
#
#  run.rb
#  Markline
#
#  Created by tsuijunxi on 11/12/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

require 'fileutils'
require 'json'
require 'open3'
require 'optparse'
require 'time'
require 'timeout'

root = File.expand_path('../..', __dir__)
options = { phase: 'static', serial: ENV.fetch('ANDROID_SERIAL', 'emulator-5554'), rounds: 2,
            output: File.join(root, 'artifacts/render-corpus', Time.now.utc.strftime('%Y%m%dT%H%M%SZ')) }
OptionParser.new do |p|
  p.on('--phase PHASE', %w[static stream all]) { |v| options[:phase] = v }
  p.on('--ios-device UDID') { |v| options[:device] = v }
  p.on('--android-serial SERIAL') { |v| options[:serial] = v }
  p.on('--output PATH') { |v| options[:output] = File.expand_path(v) }
  p.on('--rounds COUNT', Integer) { |v| options[:rounds] = v }
end.parse!
abort '--rounds must be between 1 and 20' unless (1..20).cover?(options[:rounds])
output = options[:output]
FileUtils.mkdir_p(output)
sdk = ENV.fetch('ANDROID_SDK_ROOT', ENV.fetch('ANDROID_HOME', File.expand_path('~/Library/Android/sdk')))
adb = File.join(sdk, 'platform-tools/adb')
java = ENV['JAVA_HOME']
unless java
  value, state = Open3.capture2('/usr/libexec/java_home', '-v', '11')
  abort 'Install JDK 11 and set JAVA_HOME before validation' unless state.success?
  java = value.strip
end
env = { 'JAVA_HOME' => java, 'ANDROID_HOME' => sdk, 'ANDROID_SDK_ROOT' => sdk, 'ANDROID_SERIAL' => options[:serial] }
steps = []
run = lambda do |name, command, cwd = root, variables = {}|
  logfile = File.join(output, "#{name}.log")
  puts "#{Time.now.iso8601} #{name}: started (#{logfile})"
  status = nil
  started = Process.clock_gettime(Process::CLOCK_MONOTONIC)
  File.open(logfile, 'w') do |log|
    pid = Process.spawn(env.merge(variables), *command, chdir: cwd, out: log, err: log, pgroup: true)
    begin
      Timeout.timeout(1800) { _, status = Process.wait2(pid) }
    rescue Timeout::Error
      Process.kill('TERM', -pid) rescue Errno::ESRCH
      sleep 2
      Process.kill('KILL', -pid) rescue Errno::ESRCH
      Process.wait(pid) rescue Errno::ECHILD
      log.puts 'Validation exceeded the 30-minute stage deadline.'
    end
  end
  ok = status&.success? || false
  if name.include?('android-test')
    text = File.read(logfile)
    ok &&= text.match?(/OK \(\d+ tests?\)/) && !text.match?(/FAILURES!!!|INSTRUMENTATION_FAILED|Process crashed/)
  end
  steps << { name: name, passed: ok, seconds: Process.clock_gettime(Process::CLOCK_MONOTONIC) - started, log: logfile }
  File.write(File.join(output, 'run.json'), JSON.pretty_generate({ options: options, steps: steps }) + "\n")
  puts "#{name}: #{ok ? 'passed' : 'FAILED'}"
  ok
end

devices, status = Open3.capture2('xcrun', 'simctl', 'list', 'devices', 'booted', '-j')
abort 'Cannot read iOS simulators' unless status.success?
options[:device] ||= JSON.parse(devices).fetch('devices').values.flatten.find { |d| d['isAvailable'] && d['name'].include?('iPhone') }&.fetch('udid')
abort 'Boot an iPhone simulator or pass --ios-device UDID' unless options[:device]
derived = File.join(output, 'DerivedData')
ios = ['xcodebuild', '-workspace', 'sample/ios/Markline.xcworkspace', '-scheme', 'Markline-Example',
       '-destination', "platform=iOS Simulator,id=#{options[:device]}", '-derivedDataPath', derived, '-parallel-testing-enabled', 'NO']
abort 'iOS test build failed' unless run.call('ios-build', ios + ['build-for-testing', 'CODE_SIGNING_ALLOWED=NO'])
android_root = File.join(root, 'sample/android')
abort 'Android test build failed' unless run.call('android-build', ['./gradlew', '--no-daemon', ':app:assembleDebug', ':app:assembleDebugAndroidTest'], android_root)
%w[debug/app-debug.apk androidTest/debug/app-debug-androidTest.apk].each_with_index do |apk, index|
  abort 'APK install failed' unless run.call("android-install-#{index}", [adb, '-s', options[:serial], 'install', '-r', '-t', File.join(android_root, 'app/build/outputs/apk', apk)])
end
collect = lambda do |phase|
  container, state = Open3.capture2('xcrun', 'simctl', 'get_app_container', options[:device], 'com.tsuijunxi.markline.example', 'data')
  if state.success?
    source = File.join(container.strip, 'tmp/markline-corpus', phase)
    destination = File.join(output, 'ios', phase)
    FileUtils.mkdir_p(destination)
    FileUtils.cp_r(Dir.glob(File.join(source, '*')), destination) if File.directory?(source)
  end
  FileUtils.mkdir_p(File.join(output, 'android'))
  run.call("android-pull-#{phase}", [adb, '-s', options[:serial], 'pull', "/sdcard/Android/data/com.tsuijunxi.markline/files/markline-corpus/#{phase}", File.join(output, 'android')])
end

unless options[:phase] == 'stream'
  a = run.call('ios-static', ios + ['-resultBundlePath', File.join(output, 'static.xcresult'), '-only-testing:Markline_Tests/MarklineRenderCorpusXCTest', '-only-testing:Markline_Tests/MarklineLinkedImageAccessibilityXCTest', 'test-without-building', 'CODE_SIGNING_ALLOWED=NO'])
  b = run.call('android-test-static', [adb, '-s', options[:serial], 'shell', 'am', 'instrument', '-w', '-r', '-e', 'class', 'com.tsuijunxi.markline.MarklineDefaultEmojiRegressionTest,com.tsuijunxi.markline.MarklineDefaultFontFamilyRegressionTest,com.tsuijunxi.markline.MarklineCjkBoldRegressionTest,com.tsuijunxi.markline.MarklineRenderCorpusTest', 'com.tsuijunxi.markline.sample.test/androidx.test.runner.AndroidJUnitRunner'])
  collect.call('static')
  pixels = run.call('pixels', ['xcrun', 'swift', '-module-cache-path', File.join(output, 'swift-cache'), File.join(__dir__, 'check_pixels.swift'), output])
  c = run.call('comparison', ['node', File.join(__dir__, 'compare_results.cjs'), File.join(root, 'scripts/tests/render_corpus'), output])
  abort "Static comparison failed; review #{File.join(output, 'comparison.html')}" unless a && b && c && pixels
end
unless options[:phase] == 'static'
  a = run.call('ios-stream', ios + ['-resultBundlePath', File.join(output, 'stream.xcresult'), '-only-testing:Markline_Tests/MarklineLongStreamLoopXCTest', 'test-without-building', 'CODE_SIGNING_ALLOWED=NO'], root, { 'SIMCTL_CHILD_MARKLINE_CORPUS_ROUNDS' => options[:rounds].to_s })
  b = run.call('android-test-stream', [adb, '-s', options[:serial], 'shell', 'am', 'instrument', '-w', '-r', '-e', 'class', 'com.tsuijunxi.markline.MarklineLongStreamLoopTest', '-e', 'rounds', options[:rounds].to_s, 'com.tsuijunxi.markline.sample.test/androidx.test.runner.AndroidJUnitRunner'])
  collect.call('stream')
  abort "Streaming validation failed; review #{output}" unless a && b
end
puts "Validation completed: #{output}"
