# RySound Universal v1.4.1-preview

## Changes
- Remove the recovery-only installer wrapper; the package targets root-manager installation through the supported module installer flow.
- Automatically retry the WebUI connection every five seconds while the service is offline.
- Bound the Rust loopback HTTP service to a maximum of eight concurrent client handlers.
- Return HTTP 503 when the local service is at its connection limit.
- Keep the listener bound to 127.0.0.1; no LAN listener or external network dependency is introduced.
- Create the shared-state file early in `post-fs-data.sh` so the audio effect can map an existing inode when the platform loads it; the script only creates/labels the dedicated RySound file.
- Clarify the WebUI label that the loaded DSP library belongs to the control service and does not prove active playback processing.
- Bump module metadata and package validation to versionCode 1401.

## Validation boundary
This preview does not complete legacy AudioEffect platform compilation, device effect registration, SELinux shared-state access verification, physical playback testing, or AIDL integration. It must not be represented as a final audible-enhancement release.
