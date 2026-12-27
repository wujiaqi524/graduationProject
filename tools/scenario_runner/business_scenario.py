#!/usr/bin/env python3
"""Run the complete no-GUI business scenario and print its report.

The scenario uses the same production RPC probe as the integration test.  It
creates its own temporary database and credentials, so a demo run never
modifies the developer's runtime database.
"""
import argparse
import json
import pathlib
import subprocess
import sys
import tempfile


def main() -> int:
    parser = argparse.ArgumentParser(description="Run the palletizing business closed-loop scenario")
    parser.add_argument("--server", required=True, help="palletizing_server executable")
    parser.add_argument("--probe", required=True, help="production_rpc_probe executable")
    parser.add_argument("--evidence", help="directory for the JSON report")
    args = parser.parse_args()
    evidence = pathlib.Path(args.evidence) if args.evidence else pathlib.Path.cwd() / "evidence"
    evidence.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="graduation-business-scenario-") as work:
        # Reuse the independently checked integration flow. Its temporary
        # database, key, credentials, and server process are all isolated.
        result = subprocess.run(
            [sys.executable, "tests/integration/production_process.py", args.server, args.probe, str(evidence)],
            cwd=pathlib.Path(__file__).resolve().parents[2],
            text=True,
            capture_output=True,
            timeout=180,
        )
        if result.returncode != 0:
            if result.stdout:
                print(result.stdout, end="")
            if result.stderr:
                print(result.stderr, file=sys.stderr, end="")
            return result.returncode
    report_path = evidence / "production-rpc.json"
    if not report_path.is_file():
        print("scenario completed without a report", file=sys.stderr)
        return 2
    report = json.loads(report_path.read_text(encoding="utf-8"))
    print(json.dumps({
        "scenario": "business_closed_loop",
        "passed": True,
        "production_rows": report.get("production_rows"),
        "summary_rows": report.get("summary_rows"),
        "completed_pallets": report.get("a_completed_pallets"),
        "restart_recovery": report.get("c_producer_boot_count") == 2,
        "evidence": str(report_path),
    }, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
