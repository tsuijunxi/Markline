#!/usr/bin/env ruby

#
#  benchmark_stream.rb
#  Markline
#
#  Created by tsuijunxi on 11/11/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

require "json"
require "open3"
require "optparse"
require "tmpdir"
require "fileutils"
require "time"

root = File.expand_path("..", __dir__)
options = { derived_data: File.join(Dir.tmpdir, "markline-stream-benchmark"), output: File.join(Dir.tmpdir, "markline-stream-baseline.json") }
OptionParser.new do |parser|
  parser.banner = "Usage: ruby scripts/benchmark_stream.rb [options]"
  parser.on("--destination VALUE", "xcodebuild simulator destination") { |value| options[:destination] = value }
  parser.on("--derived-data PATH", "Reusable build directory") { |value| options[:derived_data] = File.expand_path(value) }
  parser.on("--output PATH", "JSON report and adjacent .log") { |value| options[:output] = File.expand_path(value) }
  parser.on("--skip-build", "Use an existing build-for-testing result") { options[:skip_build] = true }
  parser.on("--pending-tail", "Benchmark repeated changes to an invisible pending image syntax") { options[:playback] = true; options[:pending_tail] = true }
  parser.on("--playback", "Measure 200 real-layout inputs, background build and first playback CPU") { options[:playback] = true }
  parser.on("--stages", "Profile tail, block, finish, block containers and highlighted wrapped-code builds") { options[:stages] = true }
end.parse!

def capture!(*command)
  output, status = Open3.capture2e(*command)
  abort "#{command.join(' ')}\n#{output}" unless status.success?
  output
end

unless options[:destination]
  inventory = JSON.parse(capture!("xcrun", "simctl", "list", "devices", "booted", "-j"))
  device = inventory.fetch("devices").values.flatten.find { |entry| entry["state"] == "Booted" && entry["isAvailable"] != false }
  abort "Boot an iOS simulator or pass --destination." unless device
  options[:destination] = "platform=iOS Simulator,id=#{device.fetch('udid')}"
end

Dir.chdir(root)
FileUtils.mkdir_p(File.dirname(options[:output]))
log_path = options[:output].sub(/\.json\z/, "") + ".log"
environment = { "XCBBUILDSERVICE_PATH" => nil }
File.open(log_path, "w") do |log|
  unless options[:skip_build]
    puts "Building benchmark runner (Debug); log: #{log_path}"
    command = ["xcodebuild", "-workspace", "sample/ios/Markline.xcworkspace", "-scheme", "Markline-Example", "-destination", options[:destination],
      "-derivedDataPath", options[:derived_data], "build-for-testing", "CODE_SIGNING_ALLOWED=NO"]
    abort "Benchmark build failed; see #{log_path}" unless system(environment, *command, out: log, err: log)
  end
  products = File.join(options[:derived_data], "Build", "Products")
  run_file = Dir[File.join(products, "*.xctestrun")].max_by { |path| File.mtime(path) }
  abort "No .xctestrun found; run without --skip-build." unless run_file
  configuration = JSON.parse(capture!("plutil", "-convert", "json", "-o", "-", run_file))
  targets = 0
  rewrite = lambda do |value|
    case value
    when Hash
      value.transform_values! { |child| rewrite.call(child) }
      if value["TestBundlePath"]&.include?("Markline_Tests.xctest")
        value["EnvironmentVariables"] ||= {}
        value["EnvironmentVariables"]["MARKLINE_RUN_BENCHMARKS"] = "1"
        value["EnvironmentVariables"]["MARKLINE_PLAYBACK_PENDING_ONLY"] = options[:pending_tail] ? "1" : "0"
        targets += 1
      end
      value
    when Array then value.map { |child| rewrite.call(child) }
    when String then value.gsub("__TESTROOT__", File.dirname(run_file))
    else value
    end
  end
  rewrite.call(configuration)
  abort "No Markline test target found in #{run_file}" if targets.zero?
  Dir.mktmpdir("markline-benchmark-") do |directory|
    json_path = File.join(directory, "benchmark.json")
    test_path = File.join(directory, "benchmark.xctestrun")
    File.write(json_path, JSON.generate(configuration))
    capture!("plutil", "-convert", "xml1", "-o", test_path, json_path)
    puts options[:playback] ? "Sampling 200 Gallery inputs plus finish; one warmup and four measured rounds" : options[:stages] ? "Sampling five build-stage scenarios, RenderNode reuse off/on, ten warm samples each" : "Sampling five workloads, RenderNode reuse off/on, ten warm samples each"
    method = options[:playback] ? "testPlaybackPreparationCostAndGeometry" : options[:stages] ? "testBuildStageCostsForTailBlockAndFinish" : "testStreamPerformanceBaseline"
    command = ["xcodebuild", "test-without-building", "-xctestrun", test_path, "-destination", options[:destination],
      "-parallel-testing-enabled", "NO", "-only-testing:Markline_Tests/MarklineStreamBenchmarkXCTest/#{method}"]
    abort "Benchmark test failed; see #{log_path}" unless system(environment, *command, out: log, err: log)
  end
end

if options[:playback]
  samples = File.readlines(log_path).map do |line|
    payload = line[/MARKLINE_PLAYBACK_COST (\{.*\})/, 1]
    JSON.parse(payload) if payload
  end.compact
  abort "Expected one warmup plus four measured rounds; see #{log_path}" unless samples.size == 5
  rows = samples.reject { |row| row.fetch("warmup") }
  abort "Geometry changed across rounds" unless samples.map { |row| row.fetch("signature") }.uniq.size == 1
  keys = rows.first.keys.select { |key| key.end_with?("Ms", "MiB") }
  metrics = keys.to_h do |key|
    values = rows.map { |row| row.fetch(key) }.sort
    [key, { median: (values[1] + values[2]) / 2.0, min: values.first, max: values.last }]
  end
  stages = rows.first.fetch("stages", {}).keys.to_h do |key|
    values = rows.map { |row| row.fetch("stages").fetch(key).fetch("cpuMs") }.sort
    [key, { median: (values[1] + values[2]) / 2.0, min: values.first, max: values.last }]
  end
  report = { schema: "markline.playback-preparation.v3", stages: stages, pending_tail: !!options[:pending_tail], configuration: "Debug", destination: options[:destination],
    recorded_at: Time.now.utc.iso8601, scope: "iOS simulator, real system-font layout, 200 gallery inputs plus finish. Thread CPU time; no pacing delay, UI binding or drawing. Separate collectUnits timing is excluded from constructionPlusFirstPlaybackCpuMs. First round warms caches. Memory is sampled before commit while old/new publications coexist; sampled peak, not continuous peak.",
    source_utf16: rows.first.fetch("sourceUTF16"), documents: rows.first.fetch("documents"),
    geometry_signature: rows.first.fetch("signature"), metrics: metrics, samples: samples }
  File.write(options[:output], JSON.pretty_generate(report) + "\n")
  metrics.each { |key, value| puts format("%-40s %9.3f %s (median)", key, value[:median], key.end_with?("MiB") ? "MiB" : "ms") }
  stages.each { |key, value| puts format("stage %-34s %9.3f ms CPU (median)", key, value[:median]) }
  puts "Report: #{options[:output]}"
  exit
end

if options[:stages]
  samples = File.readlines(log_path).map { |line| payload = line[/MARKLINE_BUILD_STAGES (\{.*\})/, 1]; JSON.parse(payload) if payload }.compact
  abort "Expected 100 stage samples, got #{samples.size}; see #{log_path}" unless samples.size == 100
  groups = samples.group_by { |row| [row.fetch("scenario"), row.fetch("reuse")] }
  expected = %w[tail_append block_append finish block_containers wrapped_code].product([false, true])
  abort "Incomplete stage scenarios" unless groups.size == expected.size && expected.all? { |key| groups.key?(key) }
  summary = groups.map do |(scenario, reuse), rows|
    abort "Invalid sample rounds" unless rows.map { |row| row.fetch("round") }.sort == (0...10).to_a
    keys = rows.first.keys.select { |key| key.end_with?("Nanoseconds", "Count") }
    metrics = keys.to_h do |key|
      values = rows.map { |row| row.fetch(key) }
      abort "Invalid stage metric #{key}" unless values.all? { |value| value.is_a?(Integer) && value >= 0 }
      sorted = values.sort
      [key, { p50: sorted.fetch(4), p95: sorted.fetch(9) }]
    end
    { scenario: scenario, render_reuse: reuse, metrics: metrics }
  end
  report = { schema: "markline.build-stages.v2", configuration: "Debug", destination: options[:destination], recorded_at: Time.now.utc.iso8601,
    warmup_samples_per_group: 2, samples_per_group: 10, scope: "Independent seeded sessions; measured update only. Excludes fresh-build correctness comparison and UI painting. Timings are nanoseconds; counts are work units, not bytes.",
    summary: summary, samples: samples }
  File.write(options[:output], JSON.pretty_generate(report) + "\n")
  summary.each do |row|
    metrics = row.fetch(:metrics)
    puts format("%-16s reuse=%-5s project=%7.3f index=%7.3f publish=%7.3f ms (p50)", row[:scenario], row[:render_reuse], metrics.fetch("projectionNanoseconds")[:p50] / 1e6, metrics.fetch("indexNanoseconds")[:p50] / 1e6, metrics.fetch("publicationNanoseconds")[:p50] / 1e6)
  end
  puts "Report: #{options[:output]}"
  exit
end

samples = File.readlines(log_path).map do |line|
  payload = line[/MARKLINE_BENCHMARK (\{.*\})/, 1]
  JSON.parse(payload) if payload
end.compact
abort "Expected 100 samples, got #{samples.size}; see #{log_path}" unless samples.size == 100
groups = samples.group_by { |sample| [sample.fetch("workload"), sample.fetch("render_reuse")] }
expected = %w[long_text frequent_append table attachments paint_only].product([false, true])
abort "Incomplete workload groups" unless groups.size == expected.size && expected.all? { |key| groups.key?(key) }
groups.each_value do |rows|
  abort "Incomplete or duplicated sample indices" unless rows.map { |row| row.fetch("sample") }.sort == (0...10).to_a
  rows.each do |row|
    abort "Invalid timing sample" unless row.all? { |key, value| !key.end_with?("_ms") || (value.is_a?(Numeric) && value.to_f.finite? && value >= 0) }
  end
end
percentile = lambda { |values, fraction| values.sort.fetch([(values.size * fraction).ceil - 1, 0].max) }
summary = groups.map do |(workload, reuse), rows|
  metrics = rows.first.keys.select { |key| key.end_with?("_ms") }.to_h do |key|
    values = rows.map { |row| row.fetch(key) }
    [key, { p50: percentile.call(values, 0.5), p95: percentile.call(values, 0.95) }]
  end
  { workload: workload, render_reuse: reuse, samples: rows.size, metrics: metrics,
    mean_reused_blocks: rows.sum { |row| row.fetch("reused_blocks") }.to_f / rows.size,
    mean_retained_paragraphs: rows.sum { |row| row.fetch("retained_paragraphs") }.to_f / rows.size,
    paragraph_cache_hit_ratio: rows.sum { |row| row.fetch("paragraph_cache_hits") }.to_f / [rows.sum { |row| row.fetch("paragraph_transactions") }, 1].max,
    paragraph_layout_reuse_ratio: rows.sum { |row| row.fetch("paragraph_cache_hits") + row.fetch("retained_paragraphs") }.to_f /
      [rows.sum { |row| row.fetch("paragraph_transactions") + row.fetch("retained_paragraphs") }, 1].max }
end
inventory = JSON.parse(capture!("xcrun", "simctl", "list", "devices", "-j"))
device_id = options[:destination][/id=([^,]+)/, 1]
simulator = inventory.fetch("devices").flat_map { |runtime, devices| devices.map { |device| device.merge("runtime" => runtime) } }.find { |device| device["udid"] == device_id }
report = { schema: "markline.stream-benchmark.v1", recorded_at: Time.now.utc.iso8601, configuration: "Debug", destination: options[:destination], simulator: simulator,
  xcode: capture!("xcodebuild", "-version").strip, host_architecture: capture!("uname", "-m").strip,
  warmup_updates: 2, samples_per_group: 10, percentile_method: "nearest rank",
  comparison: "Only RenderNode reuse is toggled; AST and paragraph-transaction caches remain enabled.",
  scope: "Warm simulator prepare + baseline commit; excludes queue delay, UI mounting and screen painting.", summary: summary, samples: samples }
File.write(options[:output], JSON.pretty_generate(report) + "\n")
puts "workload         reuse   total p50/p95 (ms)   paragraph layout reuse"
summary.each do |row|
  total = row.fetch(:metrics).fetch("total_ms")
  puts format("%-16s %-5s %8.3f / %-8.3f %6.1f%%", row[:workload], row[:render_reuse] ? "on" : "off", total[:p50], total[:p95], row[:paragraph_layout_reuse_ratio] * 100)
end
puts "Report: #{options[:output]}"
