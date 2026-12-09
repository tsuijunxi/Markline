#
#  check_dependencies_test.rb
#  Markline
#
#  Created by tsuijunxi on 11/11/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

require "minitest/autorun"
require "tmpdir"
require "fileutils"
require_relative "../check_dependencies"

class DependencyCheckTest < Minitest::Test
  def scan(source, contents, extra = {})
    Dir.mktmpdir do |root|
      extra.merge(source => contents).each do |path, text|
        path = File.join(root, path)
        FileUtils.mkdir_p(File.dirname(path))
        File.write(path, text)
      end
      DependencyCheck.new(root).violations
    end
  end

  def test_relative_and_bare_adapter_includes
    ["../../adapter/ios/Native.h", "Native.h"].each do |header|
      errors = scan("src/base/utils/Bad.h", "#include \"#{header}\"\n", "src/adapter/ios/Native.h" => "")
      assert_equal 1, errors.size
      assert_match "base depends on adapter", errors.first
    end
  end

  def test_manifest_resolves_bare_parser_header
    %w[text layout].each do |directory|
      errors = scan("src/base/core/#{directory}/Bad.h", "#include \"Parser.h\"\n",
                    "src/base/core/parser/Parser.h" => "",
                    "config/markline_production_files.txt" => "src/base/core/parser/Parser.h\n")
      assert_match "layout/text depends on parser", errors.fetch(0)
    end
  end

  def test_platform_interface_cannot_include_core
    errors = scan("src/base/platform/Bad.h", "#include \"../core/text/Shaper.h\"\n",
                  "src/base/core/text/Shaper.h" => "")
    assert_match "platform interfaces depend on core", errors.fetch(0)
  end

  def test_syntax_headers_cannot_depend_on_inline_layout_input
    %w[src/base/core/layout/InlineItem.h src/base/specs/InlineContent.h].each do |target|
      header = File.basename(target)
      extra = { target => "", "config/markline_production_files.txt" => "#{target}\n" }
      errors = scan("src/base/nodes/SyntaxNode.h", "#include \"#{header}\"\n", extra)
      assert_match "syntax headers depend on inline layout input", errors.fetch(0)
      assert_empty scan("src/base/nodes/ParagraphSyntaxNode.cpp", "#include \"#{header}\"\n", extra)
    end
  end

  def test_sdk_includes_are_checked_even_in_conditional_code
    ["CoreText/CoreText.h", "jni.h", "android/log.h", "windows.h"].each do |header|
      errors = scan("src/base/core/text/Bad.h", "#if PLATFORM\n#include <#{header}>\n#endif\n")
      assert_match "platform SDK", errors.fetch(0)
    end
  end

  def test_platform_bridges_belong_in_adapters_even_without_sdk_includes
    %w[CoreTextFontBlobBridge AndroidTypefaceBlobBridge].each do |name|
      errors = scan("src/base/core/text/#{name}.h", "#pragma once\n")
      assert_match "platform-specific bridge belongs in adapter", errors.fetch(0)
      assert_empty scan("src/adapter/runtime/#{name}.h", "#pragma once\n")
    end
  end

  def test_comments_vendor_sources_and_generic_bridge_are_allowed
    code = "/* #include <jni.h> */\n// #include <UIKit/UIKit.h>\n#include \"PlatformFontBridge.h\"\n"
    assert_empty scan("src/base/core/text/Good.h", code,
                      "src/base/core/text/PlatformFontBridge.h" => "",
                      "src/base/thirdparty/vendor/Native.h" => "#include <windows.h>\n")
    errors = scan("src/base/utils/adapters/Native.h", "#include <jni.h>\n")
    assert_match "platform SDK", errors.fetch(0)
  end
end
