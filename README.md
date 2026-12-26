# RySound Universal — Rust WebUI preview

RySound is an Android root module with a lightweight Rust HTTP control service and a browser-based WebUI. It does not include an Android application, APK, or launcher.

## Included
- Rust control daemon for ARM64 and ARMv7 Android.
- Loopback-only HTTP listener at `127.0.0.1:8765`.
- WebUI with profile selection, preamp gain, limiter ceiling, status display, and persistent settings.
- Portable DSP core with bounded gain, finite-value sanitization, and a soft-knee output ceiling.
- Root-module installer scripts and package validation.
- CI builds for Rust daemon and DSP library for both supported ABIs.

## Open the WebUI
After enabling the module and allowing its service to start, open this address in a browser on the Android device:

`http://127.0.0.1:8765`

The control endpoint is bound to loopback only and is not exposed to Wi-Fi/LAN clients.

## Runtime truth
The Rust service can load the portable DSP library, validate and persist profile settings, and pass values to its own loaded DSP instance. This is **not yet an active Android playback effect**. AudioFlinger/vendor playback runs in a separate process, and no cross-process parameter bridge or device-specific effect registration has been validated. The UI therefore reports `playback_hook_active=false` and does not claim audible processing.

The legacy AudioEffect adapter is source-only until it is compiled against the exact target ROM platform headers and safely registered with that device's active audio-effect configuration. AIDL remains the final integration phase.

## Tests
```sh
sh native_effect/tests/run_host.sh
python3 native_effect/tests/check_adapter.py
python3 rust-control/tests/config_validation.py
sh -n customize.sh
sh -n service.sh
sh -n uninstall.sh
python3 scripts/verify_package.py path/to/module.zip
```

CI cross-builds Android ARM64 and ARMv7 outputs. A successful build is not a substitute for installation, browser, playback, routing, latency, or stability tests on physical devices.

## Safety and compatibility
- No vendor/system partition, boot image, audio policy, or SELinux policy is modified.
- Do not replace a device's vendor audio-effects XML with the repository fragment.
- Disable or uninstall the module from the root manager if its service misbehaves.

## Remaining release gates
1. Compile and validate the legacy AudioEffect adapter against target Android ROM headers.
2. Implement a safe parameter bridge between the Rust control service and the audio-effect process.
3. Integrate effect registration using the target ROM's existing configuration without overwriting vendor files.
4. Verify audible playback, routing, latency, and stability on supported devices.
5. Implement AIDL provider support as the final integration stage.
