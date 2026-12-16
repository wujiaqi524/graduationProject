from contextlib import closing
import concurrent.futures, json, os, pathlib, queue, signal, sqlite3, subprocess, sys, tempfile, threading
server_bin, probe, client, evidence = sys.argv[1:5]
contract_probe = sys.argv[5] if len(sys.argv) > 5 else None
evidence = pathlib.Path(evidence); evidence.mkdir(parents=True, exist_ok=True)
report = {"checks": []}
with tempfile.TemporaryDirectory(prefix="毕业设计 RPC ") as temp:
    temp = pathlib.Path(temp)
    server = subprocess.Popen([server_bin, "--listen", "127.0.0.1:0", "--database", str(temp/"服务端.db")], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, encoding="utf-8", errors="replace")
    try:
        lines = queue.Queue()
        threading.Thread(target=lambda: lines.put(server.stdout.readline()), daemon=True).start()
        first_line = lines.get(timeout=8)
        assert first_line.strip(), ("Server failed before readiness", server.poll(), server.stderr.read() if server.poll() is not None else "No readiness output")
        ready = json.loads(first_line); endpoint = ready["endpoint"]
        report["server"] = ready
        def call(*args, code=0):
            try:
                p = subprocess.run([probe, "--endpoint", endpoint, *args], capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=5)
            except subprocess.TimeoutExpired as error:
                raise AssertionError(("Probe exceeded 5s process limit; captured response and stderr", error.stdout, error.stderr)) from error
            r = json.loads(p.stdout)
            assert r["grpc_code"] == code, r
            assert p.returncode == (0 if code == 0 else 1), (p.returncode, p.stderr)
            return r
        result = call()
        assert result["server_version"] == "0.1.0" and result["protocol_major"] == 1
        assert [r["robot_id"] for r in result["robots"]] == ["robot-001", "robot-002"]
        assert all(r["simulated"] and r["axis_count"] == 6 and "仿真" in r["name"] for r in result["robots"])
        report["capabilities"] = result
        if contract_probe:
            contract = subprocess.run([contract_probe,endpoint],capture_output=True,text=True,encoding="utf-8",timeout=5)
            assert contract.returncode == 0, (contract.stdout,contract.stderr)
            report["checks"].append("protected contract RPCs reject anonymous calls before unimplemented business handlers")
        assert len(call("--robot-id", "robot-002")["robots"]) == 1
        call("--robot-id", "missing", code=5)
        call("--robot-id", "x"*129, code=3)
        call("--protocol", "2", code=9)
        report["checks"].append("two identities, filtered identity, NOT_FOUND, INVALID_ARGUMENT, protocol mismatch")
        with concurrent.futures.ThreadPoolExecutor(max_workers=4) as pool:
            concurrent_results = list(pool.map(lambda _: call(), range(12)))
        assert all(r == result for r in concurrent_results)
        report["checks"].append("12 concurrent independent probe processes return consistent metadata")
        screenshot = evidence/"client-smoke.png"
        p = subprocess.run([client, "--endpoint", endpoint, "--database", str(temp/"客户端.db"), "--smoke", "--screenshot", str(screenshot)], capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=12)
        assert p.returncode == 0 and "CLIENT_SMOKE_PASS" in p.stdout, (p.returncode, p.stdout, p.stderr)
        assert screenshot.stat().st_size > 5000
        with closing(sqlite3.connect(temp/"客户端.db")) as db:
            assert db.execute("select value from bootstrap_settings where key='last_endpoint'").fetchone()[0] == endpoint
        report["client_stdout"] = p.stdout.strip()
        report["checks"].append("GUI queries actual server, displays metadata, renders screenshot, persists endpoint")
    finally:
        server.terminate()
        try: server.wait(timeout=5)
        except subprocess.TimeoutExpired: server.kill(); server.wait(); raise
        report["server_exit"] = server.returncode
        report["server_stderr"] = server.stderr.read()
    if os.name != "nt": assert server.returncode == 0, report
    # No server remains at this endpoint; a new client must fail, without a false online state.
    p = subprocess.run([client, "--endpoint", endpoint, "--database", str(temp/"客户端.db"), "--smoke"], capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=12)
    assert p.returncode == 1 and "CLIENT_SMOKE_FAIL" in p.stdout, (p.returncode, p.stdout, p.stderr)
    report["checks"].append("offline endpoint causes explicit client failure; bounded exit")
    # Restart server against its existing DB and verify stable robot identities.
    server = subprocess.Popen([server_bin,"--listen","127.0.0.1:0","--database",str(temp/"服务端.db")],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True, encoding="utf-8", errors="replace")
    try:
        ready2 = json.loads(server.stdout.readline()); endpoint = ready2["endpoint"]
        assert call()["robots"] == result["robots"]
    finally:
        if server.poll() is None: server.terminate(); server.wait(timeout=5)
    timed = subprocess.run([server_bin,"--listen","127.0.0.1:0","--database",str(temp/"服务端.db"),"--run-for-ms","250"],capture_output=True,text=True,encoding="utf-8",timeout=8)
    assert timed.returncode == 0 and json.loads(timed.stdout)["event"] == "server_ready", (timed.returncode,timed.stdout,timed.stderr)
    report["checks"].append("separate auto shutdown and restart checks; stable identities without cold-start timer race")
(evidence/"rpc-smoke.json").write_text(json.dumps(report, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
print(json.dumps(report, ensure_ascii=False, indent=2))
