#!/usr/bin/env python3
"""Check source for common architecture-sensitive C++ constructs."""
import json
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parents[1]
files = [*root.glob("src/**/*.cpp"), *root.glob("src/**/*.h")]
rules = {
    "bare_long": re.compile(r"(?<![A-Za-z_])(unsigned\s+)?long(?![A-Za-z_])"),
    "pointer_to_integer": re.compile(r"reinterpret_cast\s*<\s*(?:unsigned|signed)?\s*(?:long|int)"),
}
violations = []
for path in files:
    text = path.read_text(encoding="utf-8")
    for name, pattern in rules.items():
        for line_no, line in enumerate(text.splitlines(), 1):
            if pattern.search(line):
                violations.append({"rule": name, "file": str(path.relative_to(root)), "line": line_no, "text": line.strip()})
result = {"ok": not violations, "files_scanned": len(files), "violations": violations, "allowlisted_platform_branches": ["Q_OS_WIN in auth_crypto.cpp and runtime_config.cpp"]}
print(json.dumps(result, ensure_ascii=False))
sys.exit(1 if violations else 0)
