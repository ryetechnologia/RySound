# RySound Universal — v1.3.1 Foundation

This branch is a conservative foundation rebuild. It is not yet a working system-wide audio enhancer.

## Included
- C++17 DSP core and exported C ABI.
- Gain control, finite-value sanitization, and output ceiling.
- ARM64 and ARMv7 Android NDK builds.
- Root module metadata and non-invasive runtime staging.
- Recovery/root-manager installer entrypoints.
- Host DSP tests, shell syntax checks, archive structure validation, and SHA-256 output.

## Important limitation
The service only stages the native library under `/data/adb/rysound/lib`. No Android AudioEffect is registered, no AudioFlinger/HAL hook is installed, and playback is not modified. The WebUI is a static preview, not a connected control surface.

The installer entrypoint uses Magisk's module installer interface. Compatibility with KernelSU/APatch recovery flows still requires separate validation; install only through a root manager that explicitly accepts the package format. This package is a development foundation and should not be treated as a functional audio enhancement release.

## Tests
```sh
sh native_effect/tests/run_host.sh
sh -n customize.sh
sh -n service.sh
sh -n uninstall.sh
python3 scripts/verify_package.py path/to/module.zip
```

## Safety
No vendor/system partitions, audio policy, SELinux policy, boot images, or user audio settings are modified. Uninstall removes only `/data/adb/rysound`.

## Remaining engineering gates
1. Android AudioEffect integration with version-specific interfaces and routing.
2. Real connected control service and profile persistence.
3. Native launcher APK.
4. Rust control backend / WebUI replacement, once the control protocol is stable.
5. Physical-device testing across Android versions and vendor HALs.
6. AIDL integration as the final stage after legacy/HIDL paths and device matrix validation.
