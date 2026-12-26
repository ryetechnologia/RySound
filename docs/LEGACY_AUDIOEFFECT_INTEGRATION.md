# Legacy Android AudioEffect integration

## Current implementation boundary

The repository contains a portable DSP core and an AOSP-header-compiled, NDK-linked legacy AudioEffect adapter for ARM64 and ARMv7. The preview root ZIP includes those adapter shared libraries in systemless vendor `soundfx` search-path overlays, but it does **not** automatically register or activate them on a device and does not claim to process live playback.

The Rust control daemon reports platform diagnostics:
- Android SDK level and product ABI from Android system properties.
- Presence of common audio policy configuration files under vendor, ODM, and system partitions.
- SELinux enforcement mode and the daemon process's own SELinux context, when the platform exposes them.
- An explicit `not_integrated` state while no verified playback route is installed.

Finding an audio policy file is only an inventory signal. It does not prove that the file uses a compatible schema, that the adapter ABI matches the ROM, that the library can be loaded, or that a playback session attaches the effect.

## Legacy adapter build and registration

CI compiles the adapter against current AOSP headers and links ARM64/ARMv7 Android shared libraries with no unresolved symbols. For a production device integration, also build `native_effect/android/legacy_effect.cpp` inside an initialized source tree matching the exact target ROM and Android release, using `native_effect/build_aosp_adapter.sh` after sourcing `build/envsetup.sh` and selecting the target product.

Do not replace an existing `audio_effects.xml`. Review the target ROM's schema, library path, UUID declarations, linker namespace, SELinux policy, and effect attachment mechanism. A configuration fragment is not a drop-in replacement. Never copy a library built against another ROM into a device's vendor partition.

The adapter implements the legacy command-side parameter contract:
- Parameter ID 1: preamp gain in dB, bounded to -24..+12.
- Parameter ID 2: limiter ceiling, bounded to >0.05..1.0.
- `EFFECT_CMD_SET_CONFIG` only accepts configurations whose sample-rate, channel, and format fields are explicitly marked valid. It rejects access modes other than input-read/output-write; output accumulation is not implemented.\n- `EFFECT_CMD_GET_CONFIG` returns the accepted configuration after setup; unsupported or unconfigured requests fail explicitly. A disabled process callback returns `-ENODATA` so the framework can stop scheduling it.\n- `EFFECT_CMD_GET_PARAM` reads the currently applied values. Its request carries `vsize` as the requested output value capacity (4 bytes for the float parameters), while the command payload contains only the header and parameter ID.
- `EFFECT_CMD_SET_PARAM_DEFERRED` stages a value and `EFFECT_CMD_SET_PARAM_COMMIT` applies all staged values in one lock-free 32-bit DSP snapshot. The snapshot quantizes gain to 0.01 dB and limiter ceiling to unsigned Q0.16 so ARMv7 does not need a non-lock-free 64-bit atomic.
- The adapter keeps the stable AudioEffect 3.0 factory contract. If newer platform headers append the optional 3.1 factory slot, it is left null; device-session effect support is not advertised.
- Parameter replies follow the legacy AudioEffect command ABI, including 32-bit value alignment. `SET_PARAM_DEFERRED` emits no reply payload; malformed deferred requests return an error directly. `GET_PARAM` returns its `effect_param_t` response and reports malformed/unsupported requests as command errors rather than an integer `SET_PARAM` reply.

This command API is usable only by a client that already owns a valid AudioEffect handle. It does **not** connect the WebUI daemon to the audio-server effect instance. The adapter still requires a verified control channel from the Rust settings service to the audio-server effect instance. No shared-state file bridge is used: a daemon's process memory is not shared with AudioFlinger, and generic access to audio-server-owned paths cannot be assumed.

## Daemon-to-effect control path decision

### What can be controlled today

The legacy adapter accepts gain/limiter changes through the standard
`EFFECT_CMD_SET_PARAM`, deferred/commit, and GET_PARAM commands. Those commands
are delivered through an `effect_handle_t` held by a framework AudioEffect
client. The handle is a process-local interface; the Rust daemon does not own
that handle and cannot call it across the AudioFlinger process boundary.

### IPC assessment

| Candidate | Decision | Reason |
|---|---|---|
| Shared JSON/state file | Rejected | Separate process memory; file access under audio-server-owned paths is not guaranteed and file polling/I/O must never enter the audio callback. |
| Unix-domain socket | Not enabled | Requires explicit socket ownership, SELinux socket labeling, `connectto`/peer permissions, lifecycle, and authentication. The generic module cannot grant or verify these on arbitrary ROMs. |
| Loopback TCP | Rejected | Audio-server network permissions vary by SELinux policy; a local port is not a supported AudioEffect control API and would expand attack surface. |
| Direct legacy effect command | Supported only for an existing valid effect handle | The framework client must already own the handle. The daemon cannot manufacture or borrow it. |
| Platform Binder/AIDL control service | Required for a supported daemon-to-audio-server bridge | Binder service registration, interface, service context, caller identity, and SELinux policy must be integrated for the exact platform. AIDL remains the final integration task by project plan. |

### Current fail-closed behavior

The Rust daemon exposes `control_channel=unavailable`. POSTing settings still
persists the selected profile, but reports `applied=false`; the WebUI displays
“Stored only · DSP disconnected”. It must not label a setting as applied until
the audio-server side acknowledges the update and a subsequent readback confirms
the active value. The daemon does not create a speculative socket, weaken
SELinux, or write into audio-server-owned directories.

The Rust unit test `control_channel_fails_closed_without_audio_server_transport`
covers the disconnected path. Device-level IPC tests are intentionally gated
until the exact ROM's Binder/AIDL service and SELinux policy exist; pretending
that a host test proves that boundary would be unsafe and misleading.

## Compatibility policy

- Platform property and configuration-file detection is informational, not a capability guarantee.
- A legacy adapter is eligible only after exact-platform compilation and registration validation.
- AIDL effect-provider integration is a separate future route and remains the final integration phase.
- Unsupported or unverified routes must remain visibly inactive in the WebUI.
- Do not edit vendor/system audio policy or SELinux rules automatically from the generic root module.

## Verification gates

1. Compile the adapter against exact target ROM headers.
2. Validate descriptor UUIDs, library loading, policy registration, and attachment.
3. Verify SET/GET/DEFERRED/COMMIT parameter transactions with a real framework AudioEffect client.
4. Establish a supported settings/control path without real-time file I/O or callback locks.
5. Test real playback, routing changes, formats, latency, stability, and SELinux behavior.
6. Implement AIDL provider/control support only after legacy-route work is complete.
