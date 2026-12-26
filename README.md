# RySound Universal — v1.3.1 Foundation

This branch is an engineering foundation, not yet a validated universal audio-enhancement release.

## Implemented
- C++17 DSP core with finite-value sanitization, bounded gain, and a soft-knee output ceiling.
- ARM64 and ARMv7 Android NDK builds for the portable DSP core.
- Host boundary tests, shell syntax checks, ZIP structure validation, and SHA-256 artifact generation.
- A legacy Android AudioEffect adapter source with PCM_FLOAT / PCM_16_BIT processing and proprietary gain/limiter parameter commands.
- An AOSP Soong build recipe and an audio_effects.xml registration fragment.

## Runtime status
The root module currently stages the portable DSP core under `/data/adb/rysound/lib`. It does not register the AudioEffect library with a device's audio framework. The legacy adapter is source-only until compiled against the target ROM's platform headers and integrated with that device's effect configuration. Therefore normal playback is not yet modified by the current module ZIP.

The WebUI remains a visual preview; no connected Rust control service or native launcher APK is included. AIDL effect-provider integration remains deliberately deferred to the final engineering stage.

## Verification
```sh
sh native_effect/tests/run_host.sh
sh -n customize.sh
sh -n service.sh
sh -n uninstall.sh
python3 scripts/verify_package.py path/to/module.zip
```

The GitHub Actions NDK job validates the portable core and package structure. It does not compile the platform-only AudioEffect adapter.

## Platform safety
Do not replace a device's `/vendor/etc/audio_effects.xml` with the supplied fragment. Vendor effect configuration and library search paths differ by ROM/device. No vendor/system partition, audio policy, SELinux policy, boot image, or user audio settings are changed by the current module service.

## Remaining release gates
1. Compile the legacy adapter against each target ROM's actual platform headers and validate ABI loading.
2. Integrate registration without overwriting vendor effect configuration.
3. Connect per-profile persistence and a control service.
4. Build the native launcher APK.
5. Replace the preview UI with the final Rust-backed interface/control transport.
6. Run real playback, routing, latency, and stability tests on supported devices.
7. Add AIDL provider support as the final integration stage.
