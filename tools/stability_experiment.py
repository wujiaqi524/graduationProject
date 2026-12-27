#!/usr/bin/env python3
"""Run isolated business scenarios for a bounded stability measurement.

Each iteration uses a fresh temporary database and credentials. The report is
designed for a short smoke run or a later eight-hour invocation. It records
scenario latency, successful production rows, errors, child CPU time and peak
resident memory. A per-iteration database size is intentionally reported as
unavailable because the business scenario removes its isolated temporary
directory after the process exits.
"""
import argparse
import json
import pathlib
import resource
import subprocess
import sys
import tempfile
import time


def main() -> int:
    parser = argparse.ArgumentParser(description="Run bounded palletizing stability scenarios")
    parser.add_argument("--server", required=True)
    parser.add_argument("--probe", required=True)
    parser.add_argument("--duration-seconds", type=float, default=8 * 60 * 60)
    parser.add_argument("--sample-interval-seconds", type=float, default=1.0)
    parser.add_argument("--evidence", required=True)
    args = parser.parse_args()
    if args.duration_seconds <= 0 or args.sample_interval_seconds <= 0:
        parser.error("duration and sample interval must be positive")

    evidence = pathlib.Path(args.evidence)
    evidence.mkdir(parents=True, exist_ok=True)
    started = time.monotonic()
    deadline = started + args.duration_seconds
    samples = []
    errors = []
    iteration = 0
    previous_user = resource.getrusage(resource.RUSAGE_CHILDREN).ru_utime
    previous_system = resource.getrusage(resource.RUSAGE_CHILDREN).ru_stime
    while time.monotonic() < deadline or iteration == 0:
        iteration += 1
        run_started = time.monotonic()
        with tempfile.TemporaryDirectory(prefix="graduation-stability-") as work:
            report_dir = pathlib.Path(work) / "evidence"
            command = [
                sys.executable,
                "tools/scenario_runner/business_scenario.py",
                "--server",
                args.server,
                "--probe",
                args.probe,
                "--evidence",
                str(report_dir),
            ]
            result = subprocess.run(
                command,
                cwd=pathlib.Path(__file__).resolve().parents[1],
                text=True,
                capture_output=True,
                timeout=max(180, args.duration_seconds + 30),
            )
            report_path = report_dir / "production-rpc.json"
            report = json.loads(report_path.read_text(encoding="utf-8")) if report_path.is_file() else {}
        elapsed = time.monotonic() - run_started
        usage = resource.getrusage(resource.RUSAGE_CHILDREN)
        sample = {
            "iteration": iteration,
            "elapsed_seconds": round(elapsed, 3),
            "return_code": result.returncode,
            "production_rows": report.get("production_rows"),
            "restart_recovery": report.get("c_producer_boot_count") == 2,
            "database_bytes": None,
            "cpu_user_seconds": round(usage.ru_utime - previous_user, 3),
            "cpu_system_seconds": round(usage.ru_stime - previous_system, 3),
            "max_rss_kib": usage.ru_maxrss,
        }
        previous_user, previous_system = usage.ru_utime, usage.ru_stime
        samples.append(sample)
        if result.returncode != 0:
            errors.append({"iteration": iteration, "stderr": result.stderr[-2000:]})
            break
        remaining = deadline - time.monotonic()
        if remaining > 0:
            time.sleep(min(args.sample_interval_seconds, remaining))

    report = {
        "experiment": "isolated_business_stability",
        "duration_requested_seconds": args.duration_seconds,
        "duration_observed_seconds": round(time.monotonic() - started, 3),
        "sample_interval_seconds": args.sample_interval_seconds,
        "iterations": len(samples),
        "errors": len(errors),
        "samples": samples,
        "error_details": errors,
        "database_bytes_note": "unavailable because each isolated temporary database is removed after its iteration",
        "ready_for_eight_hour_run": len(errors) == 0,
    }
    output = evidence / "stability-experiment.json"
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({k: report[k] for k in ("iterations", "errors", "duration_observed_seconds", "ready_for_eight_hour_run")}, ensure_ascii=False))
    return 0 if not errors else 1


if __name__ == "__main__":
    raise SystemExit(main())
