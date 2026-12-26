# RySound Universal v1.4.2-preview

- Removed the unsafe, nonfunctional cross-process shared-state file bridge from the runtime.
- Removed automatic writes and permission changes under /data/misc/audio.
- Clarified that the portable DSP core being packaged does not mean Android playback processing is active.
- Kept the legacy AudioEffect adapter as an AOSP/ROM-tree build target; it is not falsely represented as a prebuilt module library.
- Preserved the root-manager ZIP installation model and Rust WebUI; no APK or recovery installer.

## Verification boundary

CI can validate host DSP behavior, Rust daemon behavior, Android NDK core builds, shell/package integrity, and adapter source structure. A real legacy AudioEffect shared library still requires compilation against the exact Android ROM platform headers and policy schema. Device playback and SELinux access require on-device validation. AIDL remains the final integration phase.
