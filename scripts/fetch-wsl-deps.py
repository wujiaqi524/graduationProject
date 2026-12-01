#!/usr/bin/env python3
"""Verify/reuse exact official Ubuntu packages; optionally download and extract in a user prefix.
No sudo, no system writes, no shell interpolation, no global proxy changes.
"""
import argparse, fcntl, hashlib, io, json, os, pathlib, subprocess, tarfile
parser = argparse.ArgumentParser()
parser.add_argument("--base", type=pathlib.Path, default=pathlib.Path.home()/".local/share/graduationProject")
parser.add_argument("--proxy", default="socks5h://127.0.0.1:7897")
parser.add_argument("--verify-only", action="store_true")
args = parser.parse_args()
root = pathlib.Path(__file__).resolve().parents[1]
records = json.loads((root/"docs/evidence/dependency-audit.json").read_text(encoding="utf-8"))
args.base.mkdir(parents=True, exist_ok=True)
with (args.base/"dependencies.lock").open("w") as lock:
    fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    cache = args.base/"debs"; prefix = args.base/"sysroot"
    cache.mkdir(exist_ok=True)
    for r in records:
        dest = cache/r["package"]
        def verified(p):
            return p.is_file() and p.stat().st_size == r["bytes"] and hashlib.sha512(p.read_bytes()).hexdigest() == r["sha512"]
        if not verified(dest):
            if args.verify_only: raise RuntimeError(f"Missing or invalid archive: {dest}")
            partial = dest.with_suffix(".deb.part")
            url = r["url"].replace("http://", "https://", 1)
            subprocess.run(["curl", "--proxy", args.proxy, "--fail", "--location", "--show-error", "--connect-timeout", "10", "--max-time", "180", "--retry", "2", "--output", str(partial), url], check=True)
            if not verified(partial): raise RuntimeError(f"SHA-512/size mismatch: {partial}")
            partial.replace(dest)
        # Check actual extracted bytes and symlink targets before deciding whether to re-extract.
        complete = True
        with tarfile.open(fileobj=io.BytesIO(subprocess.check_output(["dpkg-deb", "--fsys-tarfile", str(dest)])), mode="r:") as archive:
            for member in archive:
                path = prefix/member.name
                if member.isfile() and (not path.is_file() or hashlib.sha256(path.read_bytes()).digest() != hashlib.sha256(archive.extractfile(member).read()).digest()): complete = False
                if member.issym() and (not path.is_symlink() or os.readlink(path) != member.linkname): complete = False
        if not complete:
            if args.verify_only: raise RuntimeError(f"Incomplete extraction: {dest.name}")
            subprocess.run(["dpkg-deb", "--extract", str(dest), str(prefix)], check=True)
        print(dest.name, "SHA-512 OK; extracted files OK" if complete else "SHA-512 OK; extraction repaired", flush=True)
print(f"Verified {len(records)} exact packages in {args.base}")
