#!/usr/bin/env python3
#
#  benchmark_textkit.py
#  Markline
#
#  Created by tsuijunxi on 12/08/2026.
#  Copyright © 2026 tsuijunxi. All rights reserved.
#

"""Compare Markline, UITextView (TextKit2), and YYTextView on a booted simulator.

Example (build the Release demo first):
  python3 scripts/benchmark_textkit.py --device <UDID> --app <Release.app> \
      --passive-only --runs 6 --memory-runs 6

The script only drives the real app and reads its JSON; it performs no text
layout or rendering itself. Actual presentation/GPU times remain unmeasured.
"""

import argparse
import json
import math
import statistics
import subprocess
import time
from datetime import datetime
from pathlib import Path


def command(*args):
    return subprocess.check_output(args, text=True, stderr=subprocess.STDOUT).strip()


def distribution(values):
    if not values:
        return {"samples": 0, "meanMs": None, "medianMs": None, "p95Ms": None}
    ordered = sorted(values)
    return {"samples": len(values), "meanMs": statistics.mean(values),
            "medianMs": statistics.median(values),
            "p95Ms": ordered[max(0, math.ceil(len(ordered) * .95) - 1)]}


def validate(report, expected_pairs, passive):
    assert report["schemaVersion"] in (2, 3) and report["complete"]
    conditions = report["conditions"]
    assert conditions["configuration"] == "Release", "Use a Release app"
    assert conditions["drawProbesEnabled"] is not passive
    engines = conditions.get("engines", ["Markline", "UITextView"])
    rounds = report["rounds"]
    assert len(rounds) == expected_pairs * len(engines)
    for index in range(expected_pairs):
        batch = rounds[index * len(engines):(index + 1) * len(engines)]
        assert {row["engine"] for row in batch} == set(engines)
        assert {row["pair"] for row in batch} == {index}
        assert len({row["inputDigest"] for row in batch}) == 1
        assert max(row["height"] for row in batch) - min(row["height"] for row in batch) <= 1, "Layout height mismatch"
        for row in batch:
            assert row["valid"] and row["inputDigest"] == row["renderedTextDigest"]
            assert row["firstScreen"]["actualPresentedMs"] is None
            assert row["firstScreen"]["gpuCompletionMs"] is None
            assert row["fullPreparationMs"] > 0
            if row["engine"] == "YYTextView":
                assert row["laidOutUTF16Units"] == row["inputUTF16UnitsIncludingSeparators"]
            draw = row["visibleDrawing"]
            assert (draw["calls"] > 0) == (draw["cpuWallMs"] is not None)
            if draw["calls"]:
                assert draw["lastEndMs"] >= draw["firstBeginMs"] >= 0
                proxy = row["firstScreen"]["firstRefreshAfterDrawMs"]
                assert proxy is None or proxy >= draw["firstBeginMs"]
    return rounds


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--device", required=True, help="Booted simulator UDID")
    parser.add_argument("--app", type=Path, help="Optional prebuilt Release .app to install")
    parser.add_argument("--bundle", default="com.tsuijunxi.markline.example")
    parser.add_argument("--pairs", type=int, default=12)
    parser.add_argument("--runs", type=int, default=4, help="Independent processes per probe mode")
    parser.add_argument("--repeat-content", action="store_true")
    parser.add_argument("--output", type=Path, default=Path("artifacts/textkit-comparison") / datetime.now().strftime("%Y%m%d-%H%M%S-three-scopes"))
    parser.add_argument("--passive-only", action="store_true", help="Skip optional draw probes")
    parser.add_argument("--memory-runs", type=int, default=0, help="Fresh processes per engine for settled footprint")
    args = parser.parse_args()
    if not 2 <= args.pairs <= 100 or args.runs < 1 or args.memory_runs < 0:
        parser.error("pairs must be2..100 and runs must be >=1")
    args.output.mkdir(parents=True, exist_ok=True)
    if args.app:
        command("xcrun", "simctl", "install", args.device, str(args.app.resolve()))
    collected = []
    digests = {}
    previous_run_id = None
    # Mirror probe/control order across processes. The app cycles all six
    # three-engine permutations; alternate the initial order between processes.
    for run in range(args.runs):
        for passive in ([True] if args.passive_only else ([False, True] if run % 2 == 0 else [True, False])):
            launch = ["xcrun", "simctl", "launch", "--terminate-running-process", args.device, args.bundle,
                      "--markline-text-benchmark", "--benchmark-wait", "--benchmark-pairs", str(args.pairs)]
            if passive:
                launch.append("--benchmark-passive")
            if run % 2:
                launch.append("--benchmark-native-first")
            if args.repeat_content:
                launch.append("--benchmark-repeat-content")
            print(command(*launch), flush=True)
            container = Path(command("xcrun", "simctl", "get_app_container", args.device, args.bundle, "data"))
            source = container / "Documents/text-benchmark.json"
            if source.exists():
                previous_run_id = json.loads(source.read_text()).get("runID")
            # viewDidAppear has registered the notification before timing starts.
            time.sleep(2)
            command("xcrun", "simctl", "notify_post", args.device, "com.markline.start-text-benchmark")
            deadline = time.monotonic() + args.pairs * 6 + 20
            while time.monotonic() < deadline:
                if source.exists():
                    try:
                        report = json.loads(source.read_text())
                    except (json.JSONDecodeError, OSError):
                        time.sleep(.2)
                        continue
                    if report.get("complete") and report.get("runID") != previous_run_id:
                        rows = validate(report, args.pairs, passive)
                        previous_run_id = report["runID"]
                        for row in rows:
                            key = row["pair"]
                            assert digests.setdefault(key, row["inputDigest"]) == row["inputDigest"], "Inputs differ across processes"
                        mode = "passive" if passive else "draw-probes"
                        path = args.output / f"{mode}-{run}.json"
                        path.write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n")
                        collected.append((mode, run, report))
                        print(f"Saved {path}; {len(rows)} valid cases", flush=True)
                        break
                time.sleep(.2)
            else:
                raise RuntimeError("Timed out waiting for a complete benchmark report")
    summary = {"conditions": collected[0][2]["conditions"], "contracts": collected[0][2]["contracts"],
               "actualPresentationMeasured": False, "gpuCompletionMeasured": False, "groups": {}}
    for mode in sorted({m for m, _, _ in collected}):
        for engine in collected[0][2]["conditions"].get("engines", ["Markline", "UITextView"]):
            rows = [row for m, _, report in collected if m == mode for row in report["rounds"]
                    if row["engine"] == engine and not row["warmup"]]
            values = lambda field: [row[field] for row in rows]
            summary["groups"][f"{mode}/{engine}"] = {
                "fullDocumentPreparation": distribution(values("fullPreparationMs")),
                "visibleCPUTextDrawing": distribution([row["visibleDrawing"]["cpuWallMs"] for row in rows
                                                       if row["visibleDrawing"]["settled"] and row["visibleDrawing"]["cpuWallMs"] is not None]),
                "firstScreenRefreshProxy": distribution([row["firstScreen"]["firstRefreshAfterDrawMs"] for row in rows
                                                         if row["firstScreen"]["firstRefreshAfterDrawMs"] is not None]),
                "actualFirstPresentationMs": None, "gpuCompletionMs": None,
                "processPreparationMeansMs": [statistics.mean(row["fullPreparationMs"] for row in report["rounds"]
                                                              if row["engine"] == engine and not row["warmup"])
                                             for m, _, report in collected if m == mode],
                "unavailableDrawingCases": sum(row["visibleDrawing"]["cpuWallMs"] is None for row in rows)}
    summary["memory"] = {}
    engines = collected[0][2]["conditions"].get("engines", ["Markline", "UITextView"])
    for run in range(args.memory_runs):
        # Rotate start order; each case is a fresh process, not a warmed reuse.
        order = engines[run % len(engines):] + engines[:run % len(engines)]
        if run % 2:
            order = list(reversed(order))
        for engine in order:
            launch = ["xcrun", "simctl", "launch", "--terminate-running-process", args.device, args.bundle,
                      "--markline-text-benchmark", "--benchmark-wait", "--benchmark-passive",
                      "--benchmark-memory-engine", engine]
            if args.repeat_content:
                launch.append("--benchmark-repeat-content")
            print(command(*launch), "memory", engine, run, flush=True)
            source = Path(command("xcrun", "simctl", "get_app_container", args.device, args.bundle, "data")) / "Documents/text-benchmark.json"
            old_id = json.loads(source.read_text()).get("runID") if source.exists() else None
            time.sleep(1.5)
            command("xcrun", "simctl", "notify_post", args.device, "com.markline.start-text-benchmark")
            deadline = time.monotonic() + 30
            while time.monotonic() < deadline:
                try:
                    report = json.loads(source.read_text())
                except (ValueError, OSError):
                    time.sleep(.15)
                    continue
                if report.get("complete") and report.get("runID") != old_id:
                    assert report["schemaVersion"] == 3 and report["conditions"]["configuration"] == "Release"
                    assert not report["conditions"]["drawProbesEnabled"]
                    assert len(report["rounds"]) == 1
                    row = report["rounds"][0]
                    assert row["engine"] == engine and row["valid"] and row["memoryWindowAttached"]
                    assert row["inputDigest"] == row["renderedTextDigest"] == digests[0]
                    if engine == "YYTextView":
                        assert row["laidOutUTF16Units"] == row["inputUTF16UnitsIncludingSeparators"]
                    memory = report["memoryComparison"]
                    assert memory["engine"] == engine and memory["viewReleased"]
                    keys = ["baselineBeforeCaseInputs", "afterViewCreationAndFullLayout", "afterTwoSecondsOnscreen", "afterTwoSecondsReleased"]
                    assert all(memory[k]["valid"] for k in keys)
                    (args.output / f"memory-{engine}-{run}.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n")
                    group = summary["memory"].setdefault(engine, {"displayedIncrementMiB": [], "preparedIncrementMiB": [], "releasedIncrementMiB": []})
                    base = memory[keys[0]]["footprint"]
                    for name, key in zip(("preparedIncrementMiB", "displayedIncrementMiB", "releasedIncrementMiB"), keys[1:]):
                        group[name].append((memory[key]["footprint"] - base) / 1048576)
                    print(engine, "displayed increment MiB", group["displayedIncrementMiB"][-1], flush=True)
                    break
                time.sleep(.15)
            else:
                raise RuntimeError("Timed out waiting for memory case")
    for group in summary["memory"].values():
        for name, values in list(group.items()):
            group[name] = {"values": values, "mean": statistics.mean(values), "median": statistics.median(values)}
    summary["notes"] = [
        "Use passive preparation results as the headline; drawing probes can perturb native fragment allocation/layout.",
        "Visible draw callbacks have different boundaries. Do not interpret their ratio as total renderer/GPU speed.",
        "Refresh proxy is not the time this content actually appeared. Never add it to preparation/drawing (overlapping scopes).",
        "First pair excluded per process. Font/OS caches are not reset; reusable text remains in changed-content fixtures.",
        "YYText1.0.7 is a sample-only dependency. YYTextView receives the same ready attributed text as UITextView; its public textLayout getter forces full layout. Its built-in Markdown parser is not enabled.",
        "Memory uses fresh processes before input creation and 2 seconds after normal display/release. It includes input/cache/allocator/view backing; it is not SDK-exclusive heap or peak. All engines are linked in the same app.",
        "YYTextView has no public drawing callback hook; its CPU draw and actual presentation remain unavailable, not zero.",
        "Simulator results do not predict device GPU cost or physical display latency."]
    (args.output / "summary.json").write_text(json.dumps(summary, indent=2, ensure_ascii=False) + "\n")
    for name, group in summary["groups"].items():
        print(name, json.dumps({k: v for k, v in group.items() if k in ("fullDocumentPreparation", "visibleCPUTextDrawing", "firstScreenRefreshProxy")}), flush=True)


if __name__ == "__main__":
    main()
