#!/usr/bin/env python3
"""End-to-end smoke test for the Rust local control daemon."""
import json
import socket
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request
from pathlib import Path

if len(sys.argv) != 3:
    raise SystemExit("usage: smoke_control.py DAEMON WEBROOT")

daemon = str(Path(sys.argv[1]).resolve())
webroot = str(Path(sys.argv[2]).resolve())

with tempfile.TemporaryDirectory(prefix="rysound-smoke-") as tmp:
    config = str(Path(tmp) / "config.json")
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    base = f"http://127.0.0.1:{port}"
    proc = subprocess.Popen(
        [daemon, "--root", webroot, "--config", config, "--bind", f"127.0.0.1:{port}"],
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
        text=True,
    )
    try:
        for _ in range(100):
            if proc.poll() is not None:
                raise SystemExit(f"daemon exited early: {proc.stderr.read()}")
            try:
                with urllib.request.urlopen(base + "/api/status", timeout=1) as response:
                    status = json.loads(response.read())
                break
            except (urllib.error.URLError, TimeoutError):
                time.sleep(0.05)
        else:
            raise SystemExit("daemon did not become ready")

        assert status["service"] == "running"
        assert status["playback_hook_active"] is False
        assert status["dsp_core_shipped"] is True

        with urllib.request.urlopen(base + "/", timeout=2) as response:
            html = response.read().decode()
        assert "RySound" in html and "/api/settings" in html

        payload = json.dumps({
            "profile": "punch",
            "gain_db": 2.5,
            "limiter_ceiling": 0.91,
        }).encode()
        request = urllib.request.Request(
            base + "/api/settings",
            data=payload,
            headers={"Content-Type": "application/json"},
            method="POST",
        )
        with urllib.request.urlopen(request, timeout=2) as response:
            saved = json.loads(response.read())
        assert saved["ok"] is True and saved["saved"] is True
        assert saved["playback_hook_active"] is False
        stored = json.loads(Path(config).read_text())
        assert stored["active_profile"] == "punch"
        assert stored["profiles"]["punch"]["gain_db"] == 2.5

        bad = urllib.request.Request(
            base + "/api/settings",
            data=b'{"profile":"punch","gain_db":99,"limiter_ceiling":0.9}',
            headers={"Content-Type": "application/json"},
            method="POST",
        )
        try:
            urllib.request.urlopen(bad, timeout=2)
        except urllib.error.HTTPError as exc:
            assert exc.code == 422
        else:
            raise AssertionError("out-of-range DSP settings were accepted")

        print("Rust daemon HTTP/WebUI/config smoke test: PASS")
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait(timeout=3)
