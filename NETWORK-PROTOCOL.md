# Network Protocol

## Constants

| Constant | Value | Meaning |
|---|---|---|
| Protocol version | 1 | Reject mismatched handshakes with `VersionMismatch`. |
| Magic | `0x4D47524F` (`MGRO`) | Packet identification. |
| Maximum datagram | 1200 bytes | Keeps UDP packets conservative for internet paths. |
| Packet header | 44 bytes | Fixed header plus CRC-32. |
| Maximum reliable message | 8192 bytes | Split into at most 8 data fragments. |
| Maximum data fragment payload | 1100 bytes | Fits inside one datagram with header and fragment header. |
| Maximum snapshot | 16384 bytes | Snapshot chunking is bounded. |
| Snapshot chunk payload | 1148 bytes | `1200 - 44 header - 8 chunk header`. |
| In-flight reliable fragments | 48 | Bounded retransmission window. |
| Ack window | 64 packets | Latest ack plus 64-bit ack bitfield. |
| Ordered reorder buffer | 256 messages | Prevents silent loss when a gap is retransmitted. |
| Max snapshot history | 128 snapshots | Baseline retention on host and client. |

## Packet header

Little-endian fields:

| Offset | Size | Field |
|---:|---:|---|
| 0 | 4 | Magic `MGRO` |
| 4 | 2 | Protocol version |
| 6 | 1 | Packet type |
| 7 | 1 | Flags (bit 0 = reliable ack fields are valid) |
| 8 | 4 | Session ID |
| 12 | 2 | Reliable fragment sequence (0 when not a Data packet) |
| 14 | 2 | Ack |
| 16 | 8 | Ack bitfield |
| 24 | 16 | Session token |
| 40 | 4 | CRC-32 |

The CRC covers the 40 header bytes before the CRC field plus the payload. The decoder validates magic, length, CRC, and bounds before dispatching.

## Packet types

| Type | Purpose |
|---|---|
| `Hello` | Client nonce and display name. |
| `Challenge` | Server session ID, server nonce, password-required hint, host name. |
| `Response` | Client nonce, HMAC-SHA256 proof, display name. |
| `Welcome` | Assigned player ID, 16-byte session token, max players, resumed flag, host name. |
| `Reject` | Reason code and short text message. |
| `Resume` | Session ID, player ID, token for reconnection. |
| `Ping` / `Pong` | Two-byte nonce heartbeat; host measures RTT. |
| `Ack` | Ack-only packet for reliable data. |
| `Data` | Reliable fragment: message ID, order, total length, index, count, channel, inner type, payload. |
| `Input` | Unreliable movement/held input command. |
| `Snapshot` | Unreliable snapshot chunk: tick, index, count, total length, payload. |
| `SnapshotAck` | Applied snapshot tick and optional full-snapshot request. |
| `Disconnect` | Explicit peer disconnect reason. |

## Handshake

1. Client sends `Hello {clientNonce, name}`.
2. Host validates protocol version, creates or reuses a pending handshake, and sends `Challenge {sessionId, serverChallenge, passwordRequired, hostName}`.
3. Client computes `HMAC-SHA256(password, LE32(sessionId) || LE64(clientNonce) || LE64(serverChallenge))`.
4. Client sends `Response {clientNonce, proof, name}`.
5. Host verifies the proof in constant time, enforces capacity, creates a random 16-byte session token, and sends `Welcome`.
6. Subsequent connected packets must match the session ID and token.

The password itself is never sent. The protocol does not provide encryption or forward secrecy; a token observed on the wire can be replayed by an on-path attacker.

## Reconnection

- Client stores its session ID, player ID, and token.
- After the connection timeout it sends `Resume {sessionId, playerId, token}` periodically.
- The host accepts a valid resume while the peer is active or within the reconnect grace period.
- The host resets the reliable link and sends a new `Welcome` with `resumed = true`.
- The client clears prediction and requests a full snapshot.

## Reliable layer

- Reliable messages are split into fragments of at most 1100 bytes.
- Each fragment consumes a 16-bit reliable sequence.
- Receiver maintains a 512-bit duplicate-suppression window and a 64-packet ack window.
- The sender retransmits unacknowledged fragments every 100 ms.
- Reliable channels:
  - `Ordered`: actions and control messages; completed messages are delivered in order with a bounded reorder buffer.
  - `Unordered`: fragments are reassembled and delivered as soon as complete.
- Queue and in-flight limits prevent unbounded reliable memory use.

## Snapshot encoding

Each snapshot carries:

- Tick and baseline tick.
- Full/delta flag.
- Mission field mask and mission fields.
- Removed player and enemy lists.
- Changed/new player entries with 16-bit field masks.
- Changed/new enemy entries with 16-bit field masks.

A delta snapshot applies removals, then field changes, to the exact baseline tick. Unknown mask bits, duplicate IDs, invalid counts, non-finite floats, and truncated packets are rejected.

## Security limits

- Maximum datagram size is enforced before parsing.
- Maximum reliable message and snapshot sizes are enforced.
- Pending unauthenticated handshakes are capped.
- Snapshot and reliable queues are bounded.
- Malformed fragments and packets are counted and dropped.
- No packet field is used as a raw pointer or offset into remote memory.

## Versioning

Protocol version 1 is the only version. A mismatched `Hello`, `Response`, or `Resume` receives `Reject(VersionMismatch)`. Unknown packet types in a connected session are ignored. Future incompatible wire changes must increment `kProtocolVersion`.
