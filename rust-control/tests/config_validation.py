#!/usr/bin/env python3
"""Static contract checks for the Rust control service and WebUI."""
from pathlib import Path
root = Path(__file__).resolve().parents[2]
source = (root / "rust-control/src/main.rs").read_text()
ui = (root / "webroot/index.html").read_text()
for token in ['"/api/status"', '"/api/settings"', 'playback_hook_active', 'MAX_BODY', 'canonical_root', 'save_config', '127.0.0.1:8765', 'write_shared_state', 'shared_state_ready', '--state', 'AtomicUsize', 'active_connections.fetch_add', 'active_connections.fetch_sub']:
    assert token in source, f"missing backend contract: {token}"
for token in ['/api/status', '/api/settings', 'id="profile"', 'id="gain"', 'id="ceiling"', 'setInterval']:
    assert token in ui, f"missing UI contract: {token}"
for token in ['engine_library_loaded', 'playback_note', 'Apply settings', 'DSP core · control service']:
    assert token in ui, f"missing UI status/control: {token}"
print("Rust control/UI contract checks: PASS")
