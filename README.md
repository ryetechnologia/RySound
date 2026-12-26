# RySound Universal — v1.3.0 Foundation

This branch is a clean foundation rebuild for the RySound Android root module.

## Included
- C++17 DSP core with a small exported C ABI.
- Gain control (-24 dB to +12 dB), finite-sample sanitization, and output ceiling.
- Android NDK build script targeting ARM64 and ARMv7.
- Conservative root module metadata and runtime scripts.
- Host-side DSP unit test.
- CI workflow for host tests, both Android ABI builds, ZIP packaging, and SHA-256.

## Critical status
This is **not yet an active system-wide audio enhancement**. The native library is staged under `/data/adb/rysound/lib`; no Android AudioEffect is registered and no AudioFlinger/HAL hook is installed. Playback is not modified by this foundation package.

A real Android audio integration must be implemented and verified against the actual audio-effect interfaces and policy on each supported Android/vendor stack. A generic vendor hook cannot safely be assumed to work across devices.

## Build
Run host tests:
```sh
sh native_effect/tests/run_host.sh
```
Build Android libraries:
```sh
export ANDROID_NDK_HOME=/path/to/android-ndk
sh native_effect/build_android.sh
```

## Safety
The service only stages the shared library. It does not modify vendor/system partitions, audio policy, SELinux policy, or boot images. Uninstall removes only `/data/adb/rysound`.

## Next engineering gates
1. Verify CI host tests and both NDK ABI builds.
2. Implement a real Android AudioEffect integration layer with version-specific interfaces.
3. Validate registration, routing, latency, CPU use, and recovery on physical devices.
4. Build the native app and Rust control UI after the engine control API is stable.
5. Add AIDL support as the final integration stage after legacy/HIDL paths and the device matrix are proven.
