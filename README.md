# RySound Universal — Rust WebUI preview v1.4.1

RySound is an Android root module with a lightweight Rust HTTP control service and a browser-based WebUI. It does not include an Android application, APK, or launcher.

## Included
- Rust control daemon for ARM64 and ARMv7 Android.
- Loopback-only HTTP listener at `127.0.0.1:8765`, with an eight-client concurrency ceiling.
- WebUI with profile selection, preamp gain, limiter ceiling, status display, and persistent settings.
- Portable DSP core with bounded gain, finite-value sanitization, and a soft-knee output ceiling.
- A 20-byte versioned shared-state record written by Rust and mapped read-only by the legacy AudioEffect adapter; the real-time callback reads it without file I/O or mutexes.
- Early boot creation and labeling of the shared-state inode via lightweight `post-fs-data.sh`.
- Root-manager module installer scripts and package validation.
- CI builds for Rust daemon and DSP library for both supported ABIs.

## Open the WebUI
After enabling the module and allowing its service to start, open this address in a browser on the Android device:

`http://127.0.0.1:8765`

Install through the Magisk, KernelSU, or APatch manager. The package is a root-manager module ZIP, not a recovery-flash ZIP. The control endpoint is bound to loopback only and is not exposed to Wi-Fi/LAN clients.

## Runtime truth
The Rust service persists profile settings and writes the shared parameter record at `/data/misc/audio/rysound_state.bin`. The adapter maps this record read-only and checks its sequence counter during processing; it performs no file I/O or locking in the audio callback.

This is a **bridge implementation, not proof of active playback processing**. The adapter has not yet been compiled against a target ROM's exact platform headers, loaded by its audio effects factory, or tested for SELinux access to the shared record. The device's active audio-effects configuration must also register and attach the effect. The UI therefore reports `playback_hook_active=false` until those device-specific gates are verified.

The v1.4.1 preview also bounds concurrent local HTTP clients to eight, preventing unbounded request-thread growth. AIDL remains the final integration phase after legacy effect validation.

## Tests
```sh
sh native_effect/tests/run_host.sh
python3 native_effect/tests/check_adapter.py
python3 rust-control/tests/config_validation.py
sh -n customize.sh
sh -n post-fs-data.sh
sh -n service.sh
sh -n uninstall.sh
python3 scripts/verify_package.py path/to/module.zip
```

CI cross-builds Android ARM64 and ARMv7 Rust daemons and portable DSP libraries. The platform-only AudioEffect adapter is still source-level validated, not platform-compiled. A successful build is not a substitute for installation, browser, playback, routing, latency, or stability tests on physical devices.

## Safety and compatibility
- No vendor/system partition, boot image, audio policy, or SELinux policy is modified.
- The service attempts to label the shared-state file using the device's existing `restorecon` policy; it does not add SELinux rules.
- Do not replace a device's vendor audio-effects XML with the repository fragment.
- Disable or uninstall the module from the root manager if its service misbehaves.

## Remaining release gates
1. Compile the legacy AudioEffect adapter against target Android ROM headers.
2. Verify that the target audio server can read/map `/data/misc/audio/rysound_state.bin` under its existing SELinux policy.
3. Integrate effect registration using the target ROM's existing configuration without overwriting vendor files.
4. Verify audible playback, routing, latency, and stability on supported devices.
5. Implement AIDL provider support as the final integration stage.
