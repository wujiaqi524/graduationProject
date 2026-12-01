#!/usr/bin/env python3
"""WSL helper: exact official Qt base/charts archives into an independent Windows directory.
No system installation, no global proxy changes. Existing verified archives are reused.
"""
import argparse, fcntl, hashlib, json, pathlib, shutil, subprocess
p=argparse.ArgumentParser()
p.add_argument("--base",type=pathlib.Path,default=pathlib.Path("/mnt/d/graduationProject-deps"))
p.add_argument("--proxy",default="socks5h://127.0.0.1:7897")
p.add_argument("--verify-only",action="store_true")
args=p.parse_args()
root=pathlib.Path(__file__).resolve().parents[1]
manifest=json.loads((root/"config/dependencies/windows-qt-6.8.3.json").read_text())
args.base.mkdir(parents=True,exist_ok=True)
cache=args.base/"downloads";cache.mkdir(exist_ok=True)
def verified(path,record,algorithm):
    return path.is_file() and path.stat().st_size==record["bytes"] and hashlib.new(algorithm,path.read_bytes()).hexdigest()==record[algorithm]
def fetch(record,algorithm):
    path=cache/record["file"]
    if not verified(path,record,algorithm):
        if args.verify_only:raise RuntimeError(f"Missing/invalid archive: {path}")
        partial=path.with_suffix(path.suffix+".part")
        subprocess.run(["curl","--proxy",args.proxy,"--fail","--location","--show-error","--connect-timeout","10","--max-time","180","--retry","2","--retry-all-errors","--output",str(partial),record["url"]],check=True)
        if not verified(partial,record,algorithm):raise RuntimeError(f"Integrity mismatch: {partial}")
        partial.replace(path)
    return path
with (args.base/"qt-install.lock").open("w") as lock:
    fcntl.flock(lock,fcntl.LOCK_EX|fcntl.LOCK_NB)
    seven=shutil.which("7z")
    if not args.verify_only and not seven:
        toolroot=pathlib.Path.home()/".local/share/graduationProject/tools"
        archive=fetch(manifest["extractor_package"],"sha512")
        subprocess.run(["dpkg-deb","-x",str(archive),str(toolroot)],check=True)
        seven=str(toolroot/"usr/lib/7zip/7z")
    qt=args.base/"Qt"
    for record in manifest["archives"]:
        archive=fetch(record,"sha256")
        print(archive.name,"SHA-256 OK",flush=True)
        if not args.verify_only:
            qt.mkdir(exist_ok=True)
            subprocess.run([seven,"x","-y","-bso0","-bsp0","-o"+str(qt),str(archive)],check=True)
    required=["lib/cmake/Qt6/Qt6Config.cmake","lib/cmake/Qt6Charts/Qt6ChartsConfig.cmake","bin/qmake.exe","bin/Qt6Charts.dll","plugins/sqldrivers/qsqlite.dll"]
    assert all((qt/rel).is_file() for rel in required),"Qt extraction incomplete"
    print("Qt base/charts/SQLite files verified:",qt)
