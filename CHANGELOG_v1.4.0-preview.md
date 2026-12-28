# RySound Universal 1.4.0-preview

- Added Rust HTTP control daemon for Android ARM64 and ARMv7.
- Rebuilt the WebUI as an interactive local control panel with profile selection, gain, limiter, and service/library status.
- Added persistent profile settings and bounded JSON request handling.
- Bound the service to loopback only at 127.0.0.1:8765.
- Added a versioned shared-state parameter record between the Rust service and legacy AudioEffect adapter; the audio callback reads mapped values without file I/O or mutexes.
- Integrated shared-state creation, restorecon attempt, daemon startup, and cleanup into root-module scripts.
- Added CI cross-builds for both Android ABIs and package validation.
- Corrected legacy adapter shared-library naming and disabled-effect bypass behavior.
- Playback remains inactive until the adapter is compiled against the target ROM, shared-file access is verified under SELinux, and device-specific effect registration is completed.
- AIDL remains the final integration stage.
