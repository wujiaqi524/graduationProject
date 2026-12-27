#!/usr/bin/env python3
"""Validate the cross-platform build matrix without requiring a toolchain."""
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[1]
required = ["CMakeLists.txt", "CMakePresets.json", "packaging/package.sh", "packaging/package.ps1", "scripts/dev.ps1", "cmake/platform_config.h.in", "cmake/toolchains/linux-x86_64-cross.cmake", "scripts/check-windows-release-script.py", "scripts/check-portability-source.py"]
missing = [path for path in required if not (ROOT / path).is_file()]
presets = json.loads((ROOT / "CMakePresets.json").read_text(encoding="utf-8")) if not missing else {}
names = {item["name"] for item in presets.get("configurePresets", [])}
expected = {"linux-arm64", "linux-x86_64", "linux-x86_64-cross", "windows-msvc-x64", "windows-msvc-arm64"}
missing_presets = sorted(expected - names)
if missing or missing_presets:
    print(json.dumps({"ok": False, "missing": missing, "missing_presets": missing_presets}, ensure_ascii=False))
    sys.exit(1)
print(json.dumps({"ok": True, "platforms": sorted(expected), "required_files": len(required)}, ensure_ascii=False))
