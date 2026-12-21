#!/usr/bin/env ruby
# Small presentation-clock contract test; no native UI or document build required.
require 'tmpdir'
require 'open3'
root = File.expand_path('..', __dir__)
include_dirs = Dir.glob(File.join(root, 'src/base/**/*.h')).map { |path| File.dirname(path) }.uniq.sort
Dir.mktmpdir('markline-text-fade-') do |directory|
  executable = File.join(directory, 'playback-text-fade')
  command = [ENV.fetch('CXX', 'c++'), '-std=c++14', '-O2', '-UNDEBUG', '-DDEBUG=0']
  command.concat(include_dirs.map { |path| "-I#{path}" })
  command.concat([File.join(root, 'scripts/tests/playback_text_fade_test.cpp'), '-o', executable])
  output, status = Open3.capture2e(*command)
  abort(output) unless status.success?
  abort('Playback text fade contract failed') unless system(executable)
  puts 'Playback text fade clock: overlap, completion, stable-cluster and disabled-state checks passed'
end
