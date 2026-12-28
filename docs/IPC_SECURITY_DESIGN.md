# RySound daemon–DSP IPC security design

## Scope and current state

The ARM64 and ARMv7 legacy AudioEffect adapter libraries are now built and packaged. This does not mean AudioFlinger has loaded them, that an effect instance exists, or that the Rust daemon can control that instance.

The current implementation intentionally remains fail-closed:
- `control_channel=unavailable`
- settings may be persisted, but `applied=false`
- no playback callback performs IPC, file I/O, socket I/O, or waits on a daemon
- no permissive SELinux mode, broad allow rule, or speculative shared-file bridge is introduced
- AIDL/Binder provider work remains the final integration task, as requested

## Proposed legacy IPC transport (design only; not enabled)

A narrowly scoped local Unix-domain `SOCK_SEQPACKET` channel is the candidate for the pre-AIDL legacy adapter phase. The audio-server-side adapter is the client; the Rust control daemon is the server. A local socket is not automatically permitted by root privileges: SELinux still mediates the connection.

Prefer an abstract-namespace endpoint only if the target kernel and SELinux policy demonstrably support the required peer labeling and connection checks. Otherwise use a filesystem socket only after its directory, socket inode label, ownership, and cleanup behavior are validated on that ROM. Do not assume `/dev/socket`, `/data/misc/audio`, or any vendor path is universally writable or correctly labeled.

### Process and trust boundaries

1. The daemon records its actual runtime SELinux context using `id -Z`; the adapter obtains the daemon peer context with `SO_PEERSEC`.
2. The adapter-side process context is read from `/proc/self/attr/current`; the daemon obtains the connecting peer context with `SO_PEERSEC` and peer credentials with `SO_PEERCRED`.
3. The server accepts only an exact, platform-validated audio-server context and expected UID/GID policy. Unknown, truncated, unavailable, or unexpected contexts are rejected.
4. The client accepts only a daemon UID/context pair explicitly validated for the installed root manager and device. A generic `uid=0` check alone is insufficient.
5. Both sides verify protocol version, effect implementation UUID, ABI/feature compatibility, bounded packet length, monotonic sequence number, and a per-connection random challenge before accepting control messages.
6. The daemon may only publish bounded DSP parameters for a registered effect instance. It must not expose arbitrary commands, file paths, shell execution, or generic RPC.

### Message protocol

Use packet-preserving `SOCK_SEQPACKET`, not a byte stream with ambiguous framing. The fixed header should contain:
- magic `RYS1`
- protocol major/minor
- message type
- exact payload length (hard maximum 256 bytes)
- connection nonce
- monotonically increasing sequence number
- effect implementation UUID

Initial message types:
- `HELLO`: adapter version, ABI, effect UUID, and challenge response
- `SET_PARAMS`: gain and limiter as one validated pair
- `GET_STATE`: request active values and connection state
- `ACK`: request ID, status, and applied-value snapshot
- `CLOSE`: orderly instance teardown

Reject unknown message types, trailing bytes, duplicate/replayed sequence numbers, out-of-range/non-finite values, UUID mismatch, version mismatch, and partial parameter updates. A `SET_PARAMS` acknowledgement is sent only after the adapter atomically publishes the pair to that effect instance and a readback matches.

### Real-time audio-thread isolation

The socket is serviced only by a dedicated non-real-time control worker associated with the effect instance. The AudioEffect `process()` callback must never:
- connect, send, receive, poll, or close a socket
- wait for a mutex, condition variable, or daemon response
- allocate memory or parse JSON
- read or write files

The worker validates a complete `SET_PARAMS` packet, then publishes the gain/limiter pair through the existing lock-free 32-bit DSP snapshot. The audio callback performs only its existing atomic snapshot read and DSP processing. If the worker disconnects, the last known safe DSP settings remain active and status becomes disconnected; no callback stalls.

Instance teardown must signal worker shutdown, close the descriptor, join the worker outside the audio callback, and only then release the instance memory. Reconnect uses bounded backoff and never spawns unbounded workers.

## SELinux authorization gate

No SELinux rule is to be written until the target device supplies all of the following evidence:
- `getenforce` result (must remain enforcing for acceptance)
- exact daemon context from `id -Z` and `/proc/<daemon-pid>/attr/current`
- exact AudioFlinger process context from `/proc/<audioserver-pid>/attr/current`
- peer context observed on both ends with `SO_PEERSEC`
- AVC denial records for a controlled connection attempt, if any
- socket type/label and owner/group/mode, for filesystem sockets
- confirmation that the candidate policy permissions are limited to the two exact domains and the single socket endpoint

A permitted connection requires the minimum applicable Unix-socket permissions for the exact platform domains (including `connectto`, and `sock_file` access only for a filesystem socket). Never add wildcard domain rules, `allow *`, broad `untrusted_app` permissions, or set SELinux permissive. If the root manager's daemon domain cannot be granted a narrow, maintainable permission on a ROM, the transport is unsupported on that ROM and must remain unavailable.

## Required validation sequence

1. Inventory the actual device's Android release, ABI, root manager, audio-server PID/context, daemon PID/context, policy file locations, and SELinux mode.
2. Confirm the adapter's ELF architecture, exported `AELI` factory, dependency table, and 16 KB load alignment where required.
3. Confirm the ROM's existing audio-effects configuration schema, library namespace/path, UUID, and policy attachment point. Merge only into a tested copy; never replace the full device file with the fragment.
4. Confirm AudioFlinger successfully loads the exact library and enumerates the effect descriptor. Library presence alone is not proof.
5. Confirm an effect instance is actually attached to an active playback chain/session.
6. Attempt the local IPC handshake under enforcing SELinux. Record both peer contexts and any AVC denials. Reject unknown contexts.
7. Send one bounded settings update, verify ACK and GET_STATE readback, and confirm the effect instance reports the exact active values.
8. Play a known test signal and compare captured output with the effect disabled/enabled. Verify expected gain/limiter behavior, no clipping regression, no underruns, and no callback stalls.
9. Repeat across output routes, sample formats, sample rates, reboot, daemon restart, effect recreation, and at least one Qualcomm and one MediaTek platform before claiming broad compatibility.

## AudioFlinger load and playback evidence

For a device test, collect:
- `dumpsys media.audio_flinger` before and during playback, with the target effect/session visible
- `logcat -b all` filtered for AudioFlinger, AudioPolicyManager, and linker errors
- `readelf -d` and `readelf --dyn-syms` output for the installed adapter
- the exact loaded library path and effect UUID
- SELinux context/AVC evidence
- before/after test-signal capture and measured output

A successful `dlopen`, factory symbol lookup, or XML parse is only one gate. It does not prove the effect is attached to a live playback thread.

## AIDL remains last

Do not start AIDL provider implementation during this phase. First close the legacy adapter build, policy registration, IPC security, and real-playback gates. AIDL remains the final integration task and must use the platform's real effect-provider contract and service-manager/SELinux integration rather than a guessed interface.
