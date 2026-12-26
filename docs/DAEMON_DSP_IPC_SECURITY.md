# Daemon-to-DSP IPC security contract

Status: design and diagnostics only. No IPC transport is enabled by this document.

## Process and trust boundary

- `rysoundd` runs as a root-manager-launched process. Its SELinux domain is not assumed to be the same across Magisk, KernelSU, KernelSU-Next, APatch, ROMs, or Android releases.
- The legacy effect library is loaded into the audio server process. Its `effect_handle_t` is a process-local interface pointer and cannot be dereferenced by the daemon.
- A successful local HTTP request, root UID, or presence of an audio policy XML file is not proof that the daemon can control an effect instance.
- The daemon now reports `getenforce` and its own `id -Z` context as diagnostics. `unknown` is a valid diagnostic result and must not be interpreted as permission.

## Required properties for any future IPC

1. The endpoint must live on the audio-server side or in a platform-owned service that has an explicit route to the target effect instance.
2. The transport must be local-only, versioned, bounded, and message-framed. Reject oversized, truncated, malformed, stale-version, and unknown-command messages.
3. Authenticate both Unix peer credentials and the SELinux peer security context. Root UID alone is insufficient. Reject an unrecognized domain or unexpected process identity.
4. SELinux must remain enforcing. Add only the minimum domain-to-endpoint permissions after observing the actual daemon and server contexts on the target ROM. Never add wildcard `allow` rules, disable enforcement, or write into audio-server-owned directories.
5. The IPC worker must run outside the real-time audio callback. The callback may only read the already-published lock-free DSP snapshot; it must never perform socket, Binder, filesystem, logging, allocation, or blocking operations.
6. A successful write is not an acknowledgement of application. The endpoint must acknowledge the accepted parameter set, and the daemon must read back the active values before reporting `applied=true`.
7. On peer-authentication failure, SELinux denial, endpoint loss, protocol mismatch, or readback mismatch, report disconnected/not-applied and preserve the last known safe DSP state.

## Transport decision

The current generic root module does not have an audio-server-side IPC endpoint. A daemon-only socket would have no legitimate receiver; a socket created by the effect library would still require ROM-specific SELinux `connectto` policy and peer authentication. A shared file or loopback TCP listener is not an acceptable substitute.

Therefore the current implementation intentionally keeps `ControlLinkState::Unavailable`, reports `settings_applied_to_dsp=false`, and stores WebUI settings locally only. Do not implement a permissive socket workaround. The platform-owned Binder/AIDL control service remains the final integration task, as required by the project sequence.

## Verification gates before enabling IPC

- Capture the real daemon and audio-server SELinux contexts on each target build.
- Verify the exact policy rule and prove that unrelated domains cannot connect.
- Test valid and invalid peer credentials, SELinux denials, malformed frames, replayed requests, disconnects, and server restarts.
- Confirm that command handling and DSP readback run outside the audio callback.
- Verify that the DSP snapshot changes only after full validation and that a failed transaction leaves both parameters unchanged.
- Run real playback tests on the exact ROM; host tests and successful compilation do not prove live audio integration.

