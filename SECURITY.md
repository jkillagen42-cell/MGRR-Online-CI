# Security and Stability Audit

## Scope

This audit covers the MGRR-Online networking protocol, session state, transport code, mock game, and the Windows ASI scaffold. It does not claim to audit the retail game executable.

## Threat model

Protected assets:

- The game process must never be writable by a remote peer.
- Session control must not be hijackable by an unauthenticated trivial packet.
- Invalid network data must not cause out-of-bounds reads, infinite loops, or unbounded memory growth.
- The host must remain responsive under malformed packets and handshake floods.

Assumptions:

- Direct internet UDP is not encrypted or authenticated by a network-layer protocol such as DTLS.
- The session token is a bearer credential.
- A powerful on-path attacker who observes the token can inject or replay traffic during the session.
- Physical access and a compromised game executable are outside scope.

## Implemented controls

- Bounded packet and message sizes.
- CRC-32 before dispatch.
- Magic and protocol-version checks.
- Session ID and 16-byte token validation on connected packets.
- Password proof uses HMAC-SHA256 with a server nonce, client nonce, and session ID; the password is not sent.
- Constant-time proof and token comparison.
- 128-bit tokens from `BCryptGenRandom` on Windows, `/dev/urandom` on POSIX, with `std::random_device` fallback.
- Bounded handshake pending table (16 endpoints).
- Bounded reliable in-flight fragments (48), reassembly slots, ordered reorder buffer (256), and snapshot history (128).
- Duplicate suppression for reliable packets and snapshot chunks.
- Snapshot fields reject unknown field bits, duplicate IDs, invalid counts, and non-finite floats; positions/velocities are clamped.
- No network field is used as a pointer or offset into game memory.
- Malformed packets and failed sends are counted for diagnostics.
- Each real-game adapter capability can fail independently without stopping the session.

## Memory-safety review

- Serialization uses explicit little-endian reads/writes on `uint8_t` buffers.
- Floats use `memcpy`, not type-punning.
- All array indexing is preceded by count and range checks.
- Snapshot and reliable payloads are bounded before allocation.
- Strings are length-prefixed and length-limited.
- UDP receive uses a 65,535-byte buffer; packets longer than 1200 bytes are rejected.
- The ASI scaffold touches no game memory and installs no hooks.

## Known security limitations

- **No encryption.** Session tokens, state, and chat-like names are visible on the wire.
- **Bearer token replay.** An attacker who captures a token can impersonate from another endpoint while the peer is active; the protocol accepts a valid token for resume.
- **Source-address checks.** Connected packets are matched by endpoint and token. NAT rebinding is handled on `Resume`, not by accepting arbitrary endpoint changes for normal packets.
- **UDP source spoofing.** An attacker who knows the token/session and can spoof the endpoint can inject state. CRC is not a MAC.
- **DoS.** Invalid packets can consume host CPU. Pending handshakes are capped, but there is no per-IP token bucket or global packet-rate limiter.
- **No relay/TURN.** Direct UDP only; NAT behavior is an availability limitation, not a memory-safety issue.
- **No crash dump handler in the ASI scaffold yet.** The scaffold writes a load line to `%TEMP%\MGRROnline-asi.log`; it does not collect minidumps.
- **Password handling.** The CLI accepts a password argument; it can appear in the local process list. Do not reuse a sensitive password.

## Test evidence

The test suite includes:

- Random packet parser stress.
- Random snapshot decoder mutation.
- Random snapshot chunk mutation.
- Handshake flood with 40 endpoints and a 16-entry pending cap.
- Wrong-password and protocol-version rejection.
- Wrong session ID and zero-token packet injection.
- Reliable delivery under loss, duplication, jitter, reordering, and fragmentation.
- 65,536+ fragment sequence wrap.
- Long multi-instance session over 66,000 inputs.
- Linux AddressSanitizer and UndefinedBehaviorSanitizer run.
- Native Windows MSVC tests and real UDP loopback test.

Exact final counts and commit identifiers are in [STATUS.md](STATUS.md) and [project-status.json](project-status.json).

## Guarantees and non-guarantees

Guaranteed by construction:

- The network layer does not perform arbitrary remote memory writes or remote code execution.
- Malformed packets are bounded and rejected.
- Reliable messages are reassembled with bounded memory.

Not guaranteed yet:

- Safe integration with arbitrary game versions or hooks.
- Authentication against an on-path attacker.
- Immunity to traffic flooding.
- Correct behavior of unverified game-specific memory offsets.

## Recommendations for the Windows agent

1. Do not add game hooks without a verified executable version and tested addresses.
2. Keep every hook behind an independent enable flag and a crash-safe fallback.
3. Never let replicated entity IDs or indices address game memory without range checks.
4. Add a crash logger/minidump hook only after validating coexistence with the game's own handlers.
5. Run simultaneous attack, grab, Zandatsu, and boss tests on two physical PCs before calling combat compatible.
