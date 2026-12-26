#!/usr/bin/env python3
"""Static contract checks for the Rust control service and WebUI."""
from pathlib import Path
root = Path(__file__).resolve().parents[2]
source = (root / "rust-control/src/main.rs").read_text()
ui = (root / "webroot/index.html").read_text()
for token in ['"/api/status"', '"/api/settings"', 'playback_hook_active', 'MAX_BODY', 'canonical_root', 'save_config', '127.0.0.1:8765', 'AtomicUsize', 'platform_diagnostics', 'audio_effect_config_files', 'integration_state', 'active_connections.fetch_add', 'active_connections.fetch_sub', 'control_channel', 'settings_applied_to_dsp', 'no_supported_audio_server_control_transport', 'control_link_state']:
    assert token in source, f"missing backend contract: {token}"
for token in ['/api/status', '/api/settings', 'id="profile"', 'id="gain"', 'id="ceiling"', 'setInterval']:
    assert token in ui, f"missing UI contract: {token}"
for token in ['dsp_core_shipped', 'playback_note', 'Apply settings', 'DSP core package', 'Platform compatibility', 'compatStatus', 'NOT INTEGRATED', 'Stored only · DSP disconnected', 'data.applied']:
    assert token in ui, f"missing UI status/control: {token}"
print("Rust control/UI contract checks: PASS")
