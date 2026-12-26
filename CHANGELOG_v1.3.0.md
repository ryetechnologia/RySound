# RySound 1.3.0 Foundation — Work log

- Added portable C++17 DSP core and exported C ABI.
- Added input bounds checks and non-finite sample sanitization.
- Added gain and output ceiling controls.
- Added Android NDK build script for ARM64 and ARMv7.
- Added conservative root module scripts; no vendor/system/audio-policy/SELinux changes.
- Added host unit test and repaired CI stages for build and packaging.
- Audio hook, native app, Rust WebUI backend, and AIDL remain unimplemented or unverified.
