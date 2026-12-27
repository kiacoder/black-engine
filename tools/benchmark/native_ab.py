#!/usr/bin/env python3
"""Run an identical-workload native Renderer::Render baseline/candidate A/B.

The two executables must be built from the same benchmark harness.  This script
only orchestrates and checks them; it does not substitute a mock RHI or a
CPU-only timing for native GPU timestamps. A process that explicitly reports
an incomplete timestamp sample is retried in a fresh process; other failures
are fatal and all attempts are retained in the logs.
"""

from __future__ import annotations

import argparse
import json
import math
import os
from pathlib import Path
import statistics
import subprocess
import sys
from typing import Any


PERCENTILES = ("p50", "p95", "p99")


def require(condition: bool, message: str) -> None:
    if not condition:
        raise RuntimeError(message)


def median(values: list[float]) -> float:
    require(bool(values), "cannot aggregate an empty sample set")
    return float(statistics.median(values))


def aggregate(records: list[dict[str, Any]], group: str) -> dict[str, float]:
    return {
        percentile: median([float(record[group][percentile]) for record in records])
        for percentile in PERCENTILES
    }


def speedup_percent(baseline: float, candidate: float) -> float:
    require(baseline > 0.0, "baseline timing must be positive")
    return (baseline - candidate) * 100.0 / baseline


def paired_effects(records: dict[str, list[dict[str, Any]]], threshold: float) -> dict[str, Any]:
    """Practical repeatability criterion, not a statistical significance test."""
    pairs = len(records["baseline"])
    require(pairs == len(records["candidate"]) and pairs > 0, "incomplete A/B pairing")
    required = math.ceil(0.8 * pairs)
    result = {}
    for group in ("cpuRenderMs", "gpuFrameMs"):
        result[group] = {}
        for percentile in PERCENTILES:
            deltas = []
            for before, after in zip(records["baseline"], records["candidate"]):
                require(before["ab"]["pair"] == after["ab"]["pair"], "A/B pair order mismatch")
                deltas.append(-speedup_percent(float(before[group][percentile]), float(after[group][percentile])))
            slower = sum(delta >= threshold for delta in deltas)
            faster = sum(delta <= -threshold for delta in deltas)
            status = "insufficient-pairs" if pairs < 5 else (
                "repeated-regression" if slower >= required else
                "repeated-improvement" if faster >= required else "mixed-or-within-threshold")
            result[group][percentile] = {"pairDeltasPercent": deltas, "medianPercent": median(deltas),
                "slowerPairs": slower, "fasterPairs": faster, "requiredPairs": required, "status": status}
    return result


def run_environment(args: argparse.Namespace) -> dict[str, str]:
    env = os.environ.copy()
    # Do not inherit test-only failure injection or an upload-mode selection.
    for key in list(env):
        if key.startswith("BLACK_ENGINE_TEST_") or key.startswith("BLACK_ENGINE_INJECT_"):
            del env[key]
    env.update(
        {
            "BLACK_ENGINE_BACKEND": args.backend,
            "BLACK_ENGINE_GPU": args.gpu,
            "BLACK_ENGINE_BENCH_MODE": "render",
            "BLACK_ENGINE_BENCH_WORKLOAD": args.workload,
            "BLACK_ENGINE_BENCH_WARMUP": str(args.warmup),
            "BLACK_ENGINE_BENCH_FRAMES": str(args.frames),
            "BLACK_ENGINE_BENCH_MESH_RESOLUTION": str(args.resolution),
            "BLACK_ENGINE_BENCH_MESH_CAMERA": "far",
            "BLACK_ENGINE_BENCH_INSTANCES": str(args.instances),
            "BLACK_ENGINE_BENCH_LABEL": "native-ab-" + args.workload,
            "BLACK_ENGINE_BENCH_VERBOSE": "0",
            "BLACK_ENGINE_FRAME_GRAPH": "0",
            "BLACK_ENGINE_HDR_SCENE": "0",
            "BLACK_ENGINE_BLACK_HORIZON": "0",
            "BLACK_ENGINE_CPU_PROFILE": "0",
            "BLACK_ENGINE_GPU_CULLING": "1",
            "BLACK_ENGINE_INCREMENTAL_GEOMETRY_REFIT": "1",
            "BLACK_ENGINE_SPARSE_GEOMETRY_REFIT": "1",
            "BLACK_ENGINE_SHARED_INSTANCE_GEOMETRY": "0",
            "BLACK_ENGINE_ADAPTIVE_GEOMETRY_SUBMISSION": "0",
            "BLACK_ENGINE_FAST_GEOMETRY_BUILD": "1",
            "BLACK_ENGINE_VALIDATE_GPU_LOD": "0",
            "BLACK_ENGINE_DISABLE_GPU_TIMESTAMPS": "0",
            "BLACK_ENGINE_SUPPRESS_ERROR_DIALOGS": "1",
        }
    )
    return env


def validate_record(record: dict[str, Any], args: argparse.Namespace, side: str) -> None:
    where = f"{side} {args.workload}"
    require(record.get("type") == "bench", f"{where}: missing bench record")
    require(record.get("backend") == args.backend, f"{where}: backend mismatch")
    require(record.get("gpuHint") == args.gpu, f"{where}: GPU hint mismatch")
    require(record.get("workload") == args.workload, f"{where}: workload mismatch")
    require(record.get("warmupFrames") == args.warmup, f"{where}: warmup count mismatch")
    require(record.get("measuredFrames") == args.frames, f"{where}: measured count mismatch")
    require(record.get("meshResolution") == args.resolution, f"{where}: mesh resolution mismatch")
    require(record.get("instances") == args.instances, f"{where}: instance count mismatch")
    require(record.get("vsync") is False, f"{where}: vsync must be disabled")
    require(record.get("blackMeshCamera") == "far", f"{where}: far camera workload was not selected")
    require(record.get("blackMesh") is True, f"{where}: grid workload was not selected")
    require(record.get("frameGraphEnabled") is False, f"{where}: frame graph must be off")
    require(record.get("gpuTimestampScope") == "Frame", f"{where}: timestamps are not frame-scoped")
    require(record.get("gpuTimestampAvailable") is True, f"{where}: native GPU timestamps unavailable")
    require(record.get("gpuTimestampSamples") == args.frames, f"{where}: incomplete GPU timestamp samples")
    for group in ("cpuRenderMs", "gpuFrameMs"):
        values = record[group]
        require(isinstance(values, dict), f"{where}: missing {group} percentiles")
        numeric = {percentile: float(values[percentile]) for percentile in PERCENTILES}
        for percentile, value in numeric.items():
            require(math.isfinite(value) and value > 0.0,
                    f"{where}: invalid {group} {percentile} timing")
        require(numeric["p50"] <= numeric["p95"] <= numeric["p99"],
                f"{where}: {group} percentiles are not ordered")
    adapter = str(record.get("adapter", "")).strip()
    require(bool(adapter), f"{where}: adapter identity is empty")
    adapter_lower = adapter.lower()
    software_adapter = any(token in adapter_lower for token in (
        "warp", "basic render", "software", "llvmpipe", "lavapipe", "swiftshader", "softpipe"))
    if args.backend == "d3d12" and args.gpu.lower() == "warp":
        require(software_adapter,
                f"{where}: WARP request did not identify a software adapter: {adapter}")
    else:
        require(not software_adapter,
                f"{where}: adapter fallback to software was not an explicit WARP request: {adapter}")
    hint = args.gpu.lower()
    if hint in ("intel", "igpu"):
        require("intel" in adapter_lower or "integrated" in adapter_lower,
                f"{where}: requested Intel adapter mismatch: {adapter}")
    elif hint == "nvidia":
        require("nvidia" in adapter_lower or "geforce" in adapter_lower,
                f"{where}: requested NVIDIA adapter mismatch: {adapter}")
    elif hint == "amd":
        require("amd" in adapter_lower or "radeon" in adapter_lower,
                f"{where}: requested AMD adapter mismatch: {adapter}")
    elif hint and not (args.backend == "d3d12" and hint == "warp"):
        raise RuntimeError(f"{where}: unsupported GPU hint {args.gpu!r}; refusing an unverified adapter")
    path = record.get("path")
    require(isinstance(path, dict), f"{where}: missing path evidence")
    require(path.get("gpuCullingEnabled") is True, f"{where}: GPU world-mesh path inactive")
    require(path.get("adaptiveDirect") is False, f"{where}: adaptive direct path was selected")
    require(path.get("sharedInstances") is False, f"{where}: shared-instance path was selected")
    require(path.get("atlasBuilds") == 0, f"{where}: atlas path was selected")
    require(int(path.get("gpuCullingClusters", 0)) > 0, f"{where}: no GPU clusters were submitted")
    refits = int(path.get("refitCountMeasured", -1))
    rebuilds = int(path.get("rebuildCountMeasured", -1))
    if args.workload == "world-mesh-moving":
        require(path.get("transformUpdatesMeasured") == args.instances * args.frames,
                f"{where}: not all independently moving objects updated each measured frame")
        require(refits == args.frames,
                f"{where}: measured incremental refit path was not exercised ({refits}/{args.frames})")
        require(rebuilds == 0, f"{where}: moving workload unexpectedly rebuilt the GPU scene {rebuilds} times")
    elif args.workload == "world-mesh-rebuild":
        require(refits == 0, f"{where}: rebuild workload unexpectedly used incremental refit")
        require(rebuilds == args.frames,
                f"{where}: measured GPU scene rebuild path was not exercised ({rebuilds}/{args.frames})")
    else:
        raise RuntimeError(f"unsupported A/B workload: {args.workload}")


def run_one(
    args: argparse.Namespace,
    side: str,
    executable: Path,
    pair: int,
    output_dir: Path,
) -> dict[str, Any]:
    require(executable.is_file(), f"{side}: executable not found: {executable}")
    # A WARP timestamp can occasionally be retired one drain later. Retry only
    # that explicit harness exit; renderer errors and validation failures stay
    # fatal and are never hidden by a successful-looking timing sample.
    for attempt in range(1, 4):
        run_dir = output_dir / "runs" / f"pair-{pair:02d}-{side}-attempt-{attempt}"
        run_dir.mkdir(parents=True, exist_ok=True)
        env = run_environment(args)
        env["BLACK_ENGINE_BENCH_LABEL"] = f"native-ab-{args.workload}-pair-{pair}"
        try:
            completed = subprocess.run(
                [str(executable.resolve())],
                cwd=run_dir,
                env=env,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                text=True,
                encoding="utf-8",
                errors="replace",
                timeout=args.timeout,
                check=False,
            )
        except subprocess.TimeoutExpired as error:
            raise RuntimeError(f"{side} pair {pair}: benchmark timed out") from error
        log = (
            f"exit={completed.returncode}\n"
            f"command={executable.resolve()}\n"
            f"cwd={run_dir}\n"
            "--- stdout ---\n" + completed.stdout + "\n--- stderr ---\n" + completed.stderr
        )
        suffix = "" if attempt == 1 else f"-attempt-{attempt}"
        (output_dir / "logs" / f"pair-{pair:02d}-{side}{suffix}.log").write_text(log, encoding="utf-8")
        incomplete_timestamps = completed.returncode == 3 and "GPU timestamp sample mismatch" in completed.stderr
        if incomplete_timestamps and attempt < 3:
            print(f"  {side} pair {pair}: retrying incomplete GPU timestamps (attempt {attempt + 1})", flush=True)
            continue
        require(completed.returncode == 0, f"{side} pair {pair}: benchmark exited {completed.returncode}\n{log}")
        records = []
        for line in completed.stdout.splitlines():
            stripped = line.strip()
            if not stripped.startswith("{"):
                continue
            try:
                records.append(json.loads(stripped))
            except json.JSONDecodeError as error:
                raise RuntimeError(f"{side} pair {pair}: invalid JSON output: {stripped}") from error
        bench_records = [record for record in records if record.get("type") == "bench"]
        require(len(bench_records) == 1, f"{side} pair {pair}: expected one bench JSON record")
        record = bench_records[0]
        validate_record(record, args, f"{side} pair {pair}")
        record["ab"] = {
            "side": side,
            "pair": pair,
            "sha": args.baseline_sha if side == "baseline" else args.candidate_sha,
            "attempt": attempt,
        }
        return record
    raise RuntimeError(f"{side} pair {pair}: timestamp retry loop ended unexpectedly")


def per_run_range(summary: dict[str, Any], side: str, group: str, key: str) -> str:
    """Format the min-max of one percentile across that side's runs."""
    values = [float(record[group][key]) for record in summary["runs"][side]]
    require(bool(values), f"{side}: no runs to summarize")
    return f"{min(values):.3f} – {max(values):.3f}"


def write_markdown(summary: dict[str, Any], path: Path) -> None:
    baseline = summary["baseline"]
    candidate = summary["candidate"]
    changes = summary["candidateVsBaseline"]
    lines = [
        "# Native renderer A/B",
        "",
        f"Backend: `{summary['backend']}`; GPU hint: `{summary['gpuHint']}`; workload: `{summary['workload']}`.",
        f"Adapter: `{summary['adapter']}`.",
        f"Baseline: `{summary['baselineSha']}`; candidate: `{summary['candidateSha']}`.",
        f"Pairs: {summary['pairs']}; warmup frames: {summary['warmup']}; measured frames per run: {summary['frames']}; mesh resolution per object: {summary['resolution']}; objects: {summary['instances']}.",
        f"Incomplete-timestamp retries: {summary['timestampRetries']}; only exit 3 with an explicit sample mismatch was retried.",
        "",
        "CPU values are wall time around `Renderer::Render`; GPU values are Frame-scope native device timestamp frame times. They are reported separately.",
        "",
        "| Side | CPU p50 ms | CPU p95 ms | GPU p50 ms | GPU p95 ms |",
        "|---|---:|---:|---:|---:|",
    ]
    for name, values in (("Baseline", baseline), ("Candidate", candidate)):
        lines.append(
            f"| {name} | {values['cpuRenderMs']['p50']:.3f} | {values['cpuRenderMs']['p95']:.3f} "
            f"| {values['gpuFrameMs']['p50']:.3f} | {values['gpuFrameMs']['p95']:.3f} |"
        )
    lines.extend(
        [
            "",
            "Positive speedup means the candidate is faster. Each value is the median of the per-run percentiles.",
            "",
            "| Metric | Baseline ms | Candidate ms | Candidate change % | Speedup % |",
            "|---|---:|---:|---:|---:|",
        ]
    )
    for label, group, key in (
        ("CPU Render p50", "cpuRenderMs", "p50"),
        ("CPU Render p95", "cpuRenderMs", "p95"),
        ("GPU Frame p50", "gpuFrameMs", "p50"),
        ("GPU Frame p95", "gpuFrameMs", "p95"),
    ):
        before = baseline[group][key]
        after = candidate[group][key]
        lines.append(
            f"| {label} | {before:.3f} | {after:.3f} | {changes[group][key]:.2f} | {changes['speedupPercent'][group][key]:.2f} |"
        )
    lines.extend(
        [
            "",
            "Per-run spread across the measured runs (a separate process each):",
            "",
            "| Metric | Baseline per-run range ms | Candidate per-run range ms |",
            "|---|---:|---:|",
        ]
    )
    for label, group, key in (
        ("CPU Render p50", "cpuRenderMs", "p50"),
        ("CPU Render p95", "cpuRenderMs", "p95"),
        ("GPU Frame p50", "gpuFrameMs", "p50"),
        ("GPU Frame p95", "gpuFrameMs", "p95"),
    ):
        lines.append(
            f"| {label} | {per_run_range(summary, 'baseline', group, key)} "
            f"| {per_run_range(summary, 'candidate', group, key)} |"
        )
    lines.extend(
        [
            "",
            "Overlapping per-run spreads can indicate noise, but cannot establish the cause. Use the paired evidence below; software-adapter timings are not hardware-GPU proof.",
            "",
            "Path validation: **PASS** — identical workload, explicit adapter selection, native GPU timestamps, GPU world-mesh submission, and measured-window refit/rebuild deltas were verified for every run.",
            "",
        ]
    )
    lines.extend([
        "Paired effects use candidate minus baseline percentages within each alternating-order pair.",
        f"Practical repeatability threshold: {summary['effectThresholdPercent']}%; at least five pairs and 80% agreement. This is not statistical significance.",
        "", "| Metric | Paired median change % | Slower/faster pairs | Assessment |", "|---|---:|---:|---|",
    ])
    for group, label in (("cpuRenderMs", "CPU"), ("gpuFrameMs", "GPU")):
        for percentile in PERCENTILES:
            evidence = summary["pairedEffects"][group][percentile]
            lines.append(f"| {label} {percentile} | {evidence['medianPercent']:+.2f} | {evidence['slowerPairs']}/{evidence['fasterPairs']} of {summary['pairs']} | {evidence['status']} |")
    lines.extend(["", f"Performance gate: **{summary['performanceGate']}**.", f"Repeated tail regression: **{summary['tailRegression']}**.", ""])
    path.write_text("\n".join(lines), encoding="utf-8")


def describe_percentiles(
    record: dict[str, Any], group: str, label: str, optional: bool = False
) -> str:
    """Render one timing group's percentiles for the CI log line."""
    values = record.get(group)
    if not isinstance(values, dict):
        return f"{label} p50/p95/p99=n/a" if optional else f"{label} p50=n/a"
    return " ".join(
        f"{label} {percentile}={float(values[percentile]):.3f} ms"
        for percentile in ("p50", "p95", "p99")
    )


def describe_scalar(
    record: dict[str, Any], key: str, nested_key: str | None, unit: str
) -> str:
    """Render one optional scalar, so an absent diagnostic never breaks a run."""
    holder = record.get(key)
    if nested_key is not None:
        holder = holder.get(nested_key) if isinstance(holder, dict) else None
    if isinstance(holder, bool) or not isinstance(holder, (int, float)):
        return "n/a"
    return f"{holder:.3f} {unit}" if unit == "ms" else f"{holder} {unit}"


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--baseline-exe", type=Path, required=True)
    parser.add_argument("--candidate-exe", type=Path, required=True)
    parser.add_argument("--output-dir", type=Path, default=Path("native-ab"))
    parser.add_argument("--backend", choices=("d3d12", "vulkan"), default="d3d12")
    parser.add_argument("--gpu", default="warp")
    parser.add_argument("--workload", choices=("world-mesh-moving", "world-mesh-rebuild"), default="world-mesh-moving")
    parser.add_argument("--pairs", type=int, default=5)
    parser.add_argument("--instances", type=int, default=1)
    parser.add_argument("--effect-threshold-percent", type=float, default=10.0)
    parser.add_argument("--fail-tail-regression", action="store_true")
    parser.add_argument("--warmup", type=int, default=30)
    parser.add_argument("--frames", type=int, default=120)
    parser.add_argument("--resolution", type=int, default=256)
    parser.add_argument("--timeout", type=int, default=600)
    parser.add_argument("--baseline-sha", default="unknown")
    parser.add_argument("--candidate-sha", default="unknown")
    parser.add_argument("--require-improvement", action="store_true")
    args = parser.parse_args(argv)
    require(args.pairs >= 1, "pairs must be at least 1")
    require(args.warmup >= 1 and args.frames >= 1, "warmup and frames must be positive")
    require(8 <= args.resolution <= 2300, "resolution must be in [8, 2300]")
    require(args.timeout >= 1, "timeout must be positive")
    require(1 <= args.instances <= 64 and args.instances * args.resolution ** 2 <= 2300 ** 2, "invalid world-mesh instance/vertex count")
    require(args.workload == "world-mesh-moving" or args.instances == 1, "only moving supports multiple instances")
    require(math.isfinite(args.effect_threshold_percent) and 1 <= args.effect_threshold_percent < 100, "effect threshold must be finite and in [1, 100)")
    if args.fail_tail_regression or args.require_improvement:
        require(args.pairs >= 5, "performance gates require at least five A/B pairs")
    output_dir = args.output_dir.resolve()
    (output_dir / "logs").mkdir(parents=True, exist_ok=True)
    jsonl_path = output_dir / "native-ab.jsonl"
    executables = {"baseline": args.baseline_exe, "candidate": args.candidate_exe}
    records: dict[str, list[dict[str, Any]]] = {"baseline": [], "candidate": []}
    try:
        with jsonl_path.open("w", encoding="utf-8") as jsonl:
            for pair in range(1, args.pairs + 1):
                order = ("baseline", "candidate") if pair % 2 else ("candidate", "baseline")
                pair_records: dict[str, dict[str, Any]] = {}
                for side in order:
                    print(f"[{args.backend}/{args.gpu}] pair {pair}/{args.pairs}: {side}", flush=True)
                    record = run_one(args, side, executables[side], pair, output_dir)
                    pair_records[side] = record
                    records[side].append(record)
                    jsonl.write(json.dumps(record, sort_keys=True) + "\n")
                    jsonl.flush()
                    # The tail percentiles are logged per run so a single noisy
                    # run can be told apart from a systematic tail change; the
                    # summary uses per-run medians, which hides that.
                    print(
                        f"  {side} (run {len(records[side])}/{args.pairs}): "
                        + describe_percentiles(record, "cpuRenderMs", "CPU")
                        + "; "
                        + describe_percentiles(record, "cpuTotalMs", "CPU total", optional=True)
                        + "; "
                        + describe_percentiles(record, "gpuFrameMs", "GPU")
                        + f"; scene build={describe_scalar(record, 'path', 'cpuGpuSceneBuildMs', 'ms')}"
                        + f"; buffer updates={describe_scalar(record, 'lastFrameBufferUpdateBytes', None, 'B')}"
                        + f"; measured refits={record['path']['refitCountMeasured']}, "
                        f"rebuilds={record['path']['rebuildCountMeasured']}",
                        flush=True,
                    )
                require(
                    pair_records["baseline"]["adapter"] == pair_records["candidate"]["adapter"],
                    f"pair {pair}: baseline and candidate used different adapters",
                )
        adapters = {
            record["adapter"]
            for side_records in records.values()
            for record in side_records
        }
        require(len(adapters) == 1, f"adapter changed across pairs: {sorted(adapters)}")
        baseline = {group: aggregate(records["baseline"], group) for group in ("cpuRenderMs", "gpuFrameMs")}
        candidate = {group: aggregate(records["candidate"], group) for group in ("cpuRenderMs", "gpuFrameMs")}
        changes: dict[str, Any] = {}
        for group in ("cpuRenderMs", "gpuFrameMs"):
            changes[group] = {
                percentile: (candidate[group][percentile] - baseline[group][percentile])
                * 100.0
                / baseline[group][percentile]
                for percentile in PERCENTILES
            }
        changes["speedupPercent"] = {
            group: {
                percentile: speedup_percent(baseline[group][percentile], candidate[group][percentile])
                for percentile in PERCENTILES
            }
            for group in ("cpuRenderMs", "gpuFrameMs")
        }
        timestamp_retries = sum(
            int(record["ab"].get("attempt", 1)) - 1
            for side_records in records.values()
            for record in side_records
        )
        effects = paired_effects(records, args.effect_threshold_percent)
        tail_regression = any(effects[group][metric]["status"] == "repeated-regression" for group in effects for metric in ("p95", "p99"))
        improvement = all(effects[group]["p50"]["status"] == "repeated-improvement" for group in effects)
        gate_failed = ((args.fail_tail_regression and tail_regression) or (args.require_improvement and not improvement))
        performance_gate = ("fail" if gate_failed else "pass") if (args.fail_tail_regression or args.require_improvement) else "report-only"
        summary = {
            "schema": "black-engine-native-ab-v1",
            "status": "fail" if gate_failed else "pass",
            "backend": args.backend,
            "gpuHint": args.gpu,
            "gpuTimestampScope": "Frame",
            "adapter": records["baseline"][0]["adapter"],
            "workload": args.workload,
            "baselineSha": args.baseline_sha,
            "candidateSha": args.candidate_sha,
            "pairs": args.pairs,
            "warmup": args.warmup,
            "frames": args.frames,
            "resolution": args.resolution,
            "instances": args.instances,
            "effectThresholdPercent": args.effect_threshold_percent,
            "pairedEffects": effects,
            "tailRegression": tail_regression,
            "performanceGate": performance_gate,
            "baseline": baseline,
            "candidate": candidate,
            "candidateVsBaseline": changes,
            "pathValidation": "pass",
            "timestampRetries": timestamp_retries,
            "runs": records,
        }
        (output_dir / "native-ab-summary.json").write_text(
            json.dumps(summary, indent=2, sort_keys=True) + "\n", encoding="utf-8"
        )
        write_markdown(summary, output_dir / "native-ab-summary.md")
        print((output_dir / "native-ab-summary.md").read_text(encoding="utf-8"), flush=True)
        if tail_regression:
            print("WARNING: repeated paired tail regression; investigate before attributing to host noise.", file=sys.stderr, flush=True)
        require(not gate_failed, "paired performance gate failed; see retained evidence")
        return 0
    except (RuntimeError, KeyError, TypeError, ValueError) as error:
        print(f"native A/B FAILED: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
