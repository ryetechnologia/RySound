# RySound Universal — Rust WebUI preview

RySound is a root module with a lightweight Rust HTTP control service and a browser-based WebUI. It does not include an Android application, APK, or launcher.

## Included in this preview
- Rust control daemon for ARM64 and ARMv7 Android.
- Loopback-only HTTP listener at 127.0.0.1:8765.
- WebUI with profile selection, preamp gain, limiter ceiling, status display, and settings persistence.
- DSP core shared library with bounded gain, finite-value sanitization, and soft-knee output ceiling.
- Root-module installer scripts and package validation.
- CI builds for the Rust daemon and portable DSP library for both supported ABIs.

## Open the WebUI
After enabling the module and allowing its service to start, open this address in a browser on the Android device:

http://127.0.0.1:8765

The control endpoint is bound to loopback only. It is not exposed to Wi-Fi/LAN clients.

## Honest runtime status
The Rust service can load the portable DSP library, validate and persist profile settings, and pass gain/limiter values to the DSP core. This does **not** mean Android playback is already routed through the DSP. The legacy AudioEffect adapter remains source-only until it is compiled against the exact target ROM platform headers and safely registered with that device's active audio-effect configuration. The service reports playback_hook_active=false rather than claiming audible processing.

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
- The WebUI is local-only and requires the Rust service to be running.
- Disable or uninstall the module from the root manager if its service misbehaves.

## Remaining release gates
1. Compile and validate the legacy AudioEffect adapter against target Android ROM headers.
2. Integrate effect registration using the target ROM's existing configuration without overwriting vendor files.
3. Verify audible playback, routing, latency, and stability on supported devices.
4. Implement AIDL provider support as the final integration stage.
