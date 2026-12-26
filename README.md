# RySound Universal — Rust WebUI preview v1.4.3

RySound is an Android root-manager module with a lightweight Rust HTTP control service and browser-based WebUI.

## Included
- Rust control daemon for ARM64 and ARMv7 Android.
- Loopback-only HTTP listener at `127.0.0.1:8765`, with an eight-client concurrency ceiling.
- WebUI with four profiles, preamp gain, limiter ceiling, service status, and persistent settings.
- Portable DSP core for Android ARM64 and ARMv7, with bounded gain, finite-value sanitization, and a soft-knee limiter.
- Legacy AudioEffect adapter shared libraries linked for ARM64 and ARMv7 against real AOSP headers and included in the preview ZIP.
- Root-manager installer scripts, package validation, and a read-only on-device AudioFlinger/SELinux diagnostic collector.

## On-device AudioFlinger diagnostics

After installing the preview module, run the read-only collector as root:

```sh
su -c sh /data/adb/modules/rysound_universal/tools/collect_audio_device_diagnostics.sh
```

It reports the actual audioserver/daemon SELinux contexts, audio-effects policy entries, adapter library mappings in audioserver, AudioFlinger effect-chain references, and relevant logcat/AVC records. It does not modify audio policy or SELinux. A successful diagnostic run is evidence collection, not proof of playback processing.

## Systemless audio-policy registration

At module installation, `customize.sh` looks for the first available `audio_effects.xml` in ODM, vendor, then system. When Python 3 is present, `scripts/register_audio_effects.py` validates the XML root, schema version and namespace, then adds the RySound library/effect entries while retaining the existing policy tree. It writes only to the matching module overlay path (`system/odm`, `system/vendor`, or `system/system`); the source policy is never edited. The original is copied to `/data/adb/rysound/audio_policy/original_audio_effects.xml` for inspection. Removing the module removes its overlay, exposing the ROM's original file again.

The generator is idempotent and fails closed on malformed XML, unsupported namespaces/schema, duplicate/conflicting names or UUIDs, missing adapter library, or missing required XML sections. If Python 3 is unavailable, registration is skipped and the stock policy remains unchanged. In that case the module is not registered with AudioFlinger. The installer must never claim playback integration based solely on generating the XML overlay.

## Playback integration status

The preview ZIP now contains separately linked ARM64 and ARMv7 legacy AudioEffect adapter libraries and places them in systemless vendor `soundfx` search-path overlays (`vendor/lib64/soundfx` and `vendor/lib/soundfx`). The Rust control daemon and Android audio server are separate processes, so changing the daemon's copy of DSP parameters does **not** change the audio server's copy. The previous file-based bridge was removed because access and SELinux labeling under `/data/misc/audio` cannot be assumed safe or portable.

Therefore, the WebUI currently saves profile settings but does not alter live Android playback. Including and linking the adapter does not register it with AudioFlinger: the target ROM must explicitly load the matching library through its existing audio-effects policy, and its SELinux rules must permit the resulting runtime behavior. The generic module deliberately does not overwrite device audio-effects XML or claim playback activation.

## Open the WebUI

After installing and enabling the module through Magisk, KernelSU, KernelSU-Next, or APatch manager, open:

`http://127.0.0.1:8765`

The service is loopback-only and is not exposed to Wi-Fi/LAN clients. This is a root-manager module ZIP, not a recovery-flash ZIP. It contains no Android APK or native launcher.

## Build the legacy adapter

Place this repository inside an initialized AOSP/ROM source tree matching the target device, source `build/envsetup.sh`, run `lunch`, then execute:

```sh
sh path/to/RySound/native_effect/build_aosp_adapter.sh
```

The build uses `native_effect/Android.mk` and the platform headers from that exact ROM tree. Do not copy the resulting library to vendor partitions or alter the device's active `audio_effects.xml` without validating ABI, schema, library search path, and SELinux policy.

## Tests

```sh
sh native_effect/tests/run_host.sh
python3 native_effect/tests/check_adapter.py
ANDROID_NDK_HOME=/path/to/ndk sh native_effect/tests/compile_aosp_adapter.sh
python3 rust-control/tests/config_validation.py
cargo build --manifest-path rust-control/Cargo.toml --bin rysoundd
python3 scripts/smoke_control.py rust-control/target/debug/rysoundd webroot
sh -n customize.sh
sh -n service.sh
sh -n uninstall.sh
python3 scripts/verify_package.py path/to/module.zip
```

CI builds the portable DSP core and Rust daemons for ARM64 and ARMv7, then validates and packages the root module. Structural adapter checks are not a substitute for a platform compile or device playback test.

## Remaining release gates

1. Validate the NDK-linked adapter against the exact target ROM's platform headers and ABI.
2. Register and attach the effect using that ROM's audio-effects schema, without replacing its existing policy.
3. Validate real playback, routing, latency, stability, and SELinux behavior on the device.
4. Implement AIDL effect-provider support as the final integration phase.


## Runtime compatibility diagnostics

The WebUI reports Android SDK and ABI properties plus the presence of common vendor/ODM/system audio policy files. These are inventory diagnostics only: they do not prove legacy ABI compatibility, effect registration, attachment, or live playback processing. The generic module remains explicitly `not_integrated` until a verified device playback route is implemented. See [legacy integration notes](docs/LEGACY_AUDIOEFFECT_INTEGRATION.md) and the [daemon–DSP IPC/SELinux security design](docs/IPC_SECURITY_DESIGN.md).
