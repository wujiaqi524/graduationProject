"""Check the shipped executables without developer Qt paths or test probes."""
import json
import os
from pathlib import Path
import queue
import subprocess
import sys
import tempfile
import threading

root = Path(sys.argv[1]).resolve()
windows = os.name == 'nt'
manifest = json.loads((root / 'package-manifest.json').read_text(encoding='utf-8-sig'))
assert manifest['platform'] == ('Windows' if windows else 'Linux')
assert manifest['architecture'] == ('x64' if windows else 'ARM64')
client, server = [root / exe for exe in manifest['executables']]
env = dict(os.environ)
for name in ('QT_PLUGIN_PATH', 'QT_QPA_PLATFORM_PLUGIN_PATH', 'LD_LIBRARY_PATH'):
    env.pop(name, None)
if windows:
    env['PATH'] = str(Path(env.get('SystemRoot', 'C:/Windows')) / 'System32') + ';' + env.get('PATH', '')
    env['QT_QPA_PLATFORM'] = 'windows'
else:
    env['QT_QPA_PLATFORM'] = 'offscreen'
with tempfile.TemporaryDirectory() as work:
    process = subprocess.Popen([server, '--listen', '127.0.0.1:0', '--data-dir', work],
                               cwd=work, env=env, stdout=subprocess.PIPE)
    try:
        lines = queue.Queue()
        threading.Thread(target=lambda: lines.put(process.stdout.readline()), daemon=True).start()
        ready = json.loads(lines.get(timeout=15))
        assert ready['event'] == 'server_ready' and ready['pointer_bits'] == 64
        assert ready['platform_os'] == manifest['platform']
        assert ready['platform_arch'] == ('x86_64' if windows else 'ARM64')
        image = Path(work) / 'connection.png'
        subprocess.run([client, '--endpoint', ready['endpoint'], '--smoke', '--screenshot', image],
                       cwd=work, env=env, check=True, timeout=20)
        assert image.stat().st_size > 5000
    finally:
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=8)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
                raise
print('PACKAGE_SMOKE_PASS', manifest['platform'], manifest['architecture'])
