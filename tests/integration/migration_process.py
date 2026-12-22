from contextlib import closing
import concurrent.futures, pathlib, sqlite3, subprocess, sys, tempfile
probe = sys.argv[1]
with tempfile.TemporaryDirectory(prefix="迁移 concurrent ") as folder:
    path = str(pathlib.Path(folder)/"server.db")
    def run(_):
        p = subprocess.run([probe,"server",path],capture_output=True,text=True,encoding="utf-8",timeout=10)
        assert p.returncode == 0, (p.stdout,p.stderr)
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
        list(pool.map(run,range(4)))
    with closing(sqlite3.connect(path)) as db:
        assert db.execute("PRAGMA user_version").fetchone()[0] == 4
        assert db.execute("SELECT count(*) FROM schema_migrations").fetchone()[0] == 4
        assert db.execute("PRAGMA integrity_check").fetchone()[0] == "ok"
        assert not db.execute("PRAGMA foreign_key_check").fetchall()
    p = subprocess.run([probe,"client",path],capture_output=True,text=True,encoding="utf-8",timeout=5)
    assert p.returncode == 1 and "mismatch" in p.stderr
print("PASS: 4 concurrent migration processes, reopen ledger/integrity, client/server kind isolation")
