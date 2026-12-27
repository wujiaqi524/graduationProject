#!/usr/bin/env python3
"""Static checks for the Windows release script when PowerShell is unavailable."""
import json
import pathlib
import sys

path = pathlib.Path(__file__).resolve().parents[1] / "packaging" / "package.ps1"
text = path.read_text(encoding="utf-8")
checks = {
    "architecture_x64": "'x64'" in text,
    "architecture_arm64": "'ARM64'" in text,
    "qt_deployment": "windeployqt.exe" in text,
    "client_artifact": "palletizing_client.exe" in text,
    "server_artifact": "palletizing_server.exe" in text,
    "manifest": "package-manifest.json" in text,
    "runtime_boundary": "runtime databases, keys, logs and tokens" in text.lower(),
}
failed = [name for name, passed in checks.items() if not passed]
result = {"ok": not failed, "script": str(path), "checks": checks, "failed": failed, "native_execution": False}
print(json.dumps(result, ensure_ascii=False))
sys.exit(1 if failed else 0)
