#!/usr/bin/env ruby

#
#  check_dependencies.rb
#  Markline
#
#  Created by tsuijunxi on 11/11/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

require "pathname"

class DependencyCheck
  SOURCE = /\.(?:h|hh|hpp|c|cc|cpp|m|mm)\z/
  PLATFORM_BRIDGE = /\A(?:CoreText|AndroidTypeface).*Bridge\.(?:h|hh|hpp|cpp)\z/
  SDK = %r{\A(?:UIKit/|AppKit/|Foundation/|CoreFoundation/|CoreText/|CoreGraphics/|QuartzCore/|Metal/|TargetConditionals\.h\z|Availability\.h\z|jni\.h\z|android/|sys/system_properties\.h\z|windows\.h\z|winrt/|mach/|objc/|dispatch/)}i

  def initialize(root)
    @root = Pathname.new(root).expand_path
    @files = Dir[@root.join("src/{base,adapter}/**/*").to_s].select do |path|
      File.file?(path) && SOURCE.match?(path) && !path.include?("/thirdparty/")
    end.map { |path| Pathname.new(path) }
    manifests = Dir[@root.join("config/*files.txt").to_s].sort
    @include_dirs = manifests.flat_map do |manifest|
      File.readlines(manifest, chomp: true).reject(&:empty?).map { |entry| @root.join(entry).dirname }
    end.uniq
    @by_name = @files.group_by { |path| path.basename.to_s }
  end

  def resolve(source, name)
    candidates = [source.dirname.join(name), @root.join(name), @root.join("src/base", name),
                  @root.join("src/base/core", name)]
    candidates.concat(@include_dirs.map { |dir| dir.join(name) })
    found = candidates.find(&:file?)
    return [found.cleanpath] if found
    # Bare adapter headers must still be caught even without a platform build's include paths.
    @by_name.fetch(name, [])
  end

  def violations
    errors = []
    @files.select { |path| path.to_s.start_with?(@root.join("src/base/").to_s) }.sort.each do |source|
      relative = source.relative_path_from(@root).to_s
      if PLATFORM_BRIDGE.match?(source.basename.to_s)
        errors << "#{relative}:1: platform-specific bridge belongs in adapter"
      end
      # Preserve quoted strings and line numbers while removing comments.
      code = source.read.gsub(%r{"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|/\*.*?\*/|//[^\n]*}m) do |token|
        token.start_with?("/*", "//") ? token.gsub(/[^\n]/, " ") : token
      end
      code.each_line.with_index(1) do |line, number|
        match = line.match(/^\s*#\s*(?:include|import)\s*[<"]([^>"]+)[>"]/)
        next unless match
        name = match[1]
        reasons = []
        reasons << "portable source includes platform SDK" if SDK.match?(name)
        resolve(source, name).each do |target|
          target = target.relative_path_from(@root).to_s
          reasons << "base depends on adapter" if target.start_with?("src/adapter/")
          if relative.start_with?("src/base/nodes/") && relative.end_with?(".h") &&
              ["src/base/core/layout/InlineItem.h", "src/base/specs/InlineContent.h"].include?(target)
            reasons << "syntax headers depend on inline layout input"
          end
          if relative.start_with?("src/base/core/layout/", "src/base/core/text/") && target.start_with?("src/base/core/parser/")
            reasons << "layout/text depends on parser"
          end
          if relative.start_with?("src/base/platform/") && target.start_with?("src/base/core/")
            reasons << "platform interfaces depend on core"
          end
        end
        reasons.uniq.each { |reason| errors << "#{relative}:#{number}: #{reason}: #{name}" }
      end
    end
    errors
  end
end

if $PROGRAM_NAME == __FILE__
  errors = DependencyCheck.new(File.expand_path("..", __dir__)).violations
  abort errors.join("\n") unless errors.empty?
  puts "Markline dependency boundaries OK"
end
