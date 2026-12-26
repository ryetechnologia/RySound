# RySound Universal 1.4.0-preview

- Added Rust HTTP control daemon for Android ARM64 and ARMv7.
- Rebuilt the WebUI as an interactive local control panel with profile selection, gain, limiter, and service/library status.
- Added persistent profile settings and bounded JSON request handling.
- Bound the service to loopback only at 127.0.0.1:8765.
- Integrated daemon startup and cleanup into root-module scripts.
- Added CI cross-builds for both Android ABIs and package validation.
- Corrected legacy adapter shared-library naming and disabled-effect bypass behavior.
- Playback remains inactive until the cross-process parameter bridge and device-specific AudioEffect registration are implemented and validated.
- AIDL remains the final integration stage.
