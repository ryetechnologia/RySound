# RySound Universal v1.4.2-preview

- Removed the unsafe, nonfunctional cross-process shared-state file bridge from the runtime.
- Removed automatic writes and permission changes under /data/misc/audio.
- Clarified that the portable DSP core being packaged does not mean Android playback processing is active.
- Kept the legacy AudioEffect adapter as an AOSP/ROM-tree build target; it is not falsely represented as a prebuilt module library.
- Preserved the root-manager ZIP installation model and Rust WebUI; no APK or recovery installer.

- Reworked paired DSP parameters into one lock-free 32-bit snapshot so deferred gain/limiter COMMIT is published coherently on ARM64 and ARMv7.
- Added AOSP-header compilation for both Android ABIs and a host harness for descriptor flags, command framing, parameter readback, proprietary validation, and callback behavior.
- Matched the effect handle pointer ABI and conditionally exposes the Android 3.1 factory entry point; device-session creation is rejected explicitly.
- Added SELinux mode and daemon-context diagnostics plus a fail-closed IPC security contract; no permissive policy or speculative socket is installed.

## Verification boundary

CI can validate host DSP behavior, Rust daemon behavior, Android NDK core builds, shell/package integrity, and adapter source structure. A real legacy AudioEffect shared library still requires compilation against the exact Android ROM platform headers and policy schema. Device playback and SELinux access require on-device validation. AIDL remains the final integration phase.
