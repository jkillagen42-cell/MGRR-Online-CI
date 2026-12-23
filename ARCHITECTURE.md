# Architecture

## Decision

MGRR-Online uses a **host-authoritative listen-server** architecture with client-side local movement prediction and snapshot interpolation.

The host is a real player and the authority for enemies, bosses, mission state, health, damage, and respawns. Clients own their input, predict only their own movement, and render remote entities from authoritative snapshots.

## Why this architecture

| Option | Decision | Reason |
|---|---|---|
| Host-authoritative listen server | **Selected** | One authority resolves conflicting combat, enemy AI, and boss phases; no paid server process is required; host can still play. |
| Dedicated authoritative server | Deferred | Best long-term separation, but requires a host without a local player and more reverse engineering. |
| Peer-to-peer with distributed authority | Rejected for M1/M2 | Conflicting damage and enemy ownership in a closed-source action game create hard consistency and trust problems. |
| Deterministic lockstep | Rejected | The retail game is closed source, has complex physics/animation, and is not built for deterministic replay across machines. |
| Input synchronization only | Rejected as the primary model | Would require the client's game simulation to be identical and synchronized without a reliable state authority. |
| Snapshot interpolation | **Selected for remote entities** | Robust under loss and jitter; uses bounded state snapshots rather than fragile exact simulation. |

## Layering

1. **Transport layer** — UDP sockets plus a deterministic in-memory virtual network.
2. **Wire protocol** — bounded binary packets, CRC-32, protocol version, session ID, and 16-byte session token.
3. **Session layer** — handshake, HMAC-SHA256 password proof, heartbeats, timeouts, reconnect/resume, reliable and unreliable messages, snapshot and input dispatch.
4. **Reliability layer** — fragmenting reliable messages, sequence numbers, acknowledgements, duplicate suppression, ordered delivery, retransmission, and bounded queues.
5. **Replication layer** — player/enemy/mission snapshots, field-level deltas, snapshot chunking, acknowledgement baselines, interpolation, and local prediction.
6. **Mock game layer** — deterministic world used for cloud qualification without the game executable.
7. **Game adapter layer** — a small `IGameAdapter` interface plus a safe `NullGameAdapter`; real-game hooks remain unverified.

Networking code does not depend on the mock game or on any game memory offsets. The mock game implements the same replication interfaces as a future real-game adapter.

## Data flow

### Client input

- Movement axes and held buttons are sent every simulation tick as an **unreliable** input command.
- Edge actions (attack, heavy attack, dodge, Blade Mode toggle, interact, respawn request) are sent as **reliable ordered** messages with an action sequence number.
- The host deduplicates input sequence numbers and action sequence numbers.
- The host processes movement from the latest held input; missing unreliable input packets do not stop the character because the host keeps the last accepted held input.

### Host snapshots

- The host simulates at 60 Hz.
- Snapshots are produced at 20 Hz.
- Snapshots are delta-encoded against the last snapshot tick acknowledged by each client.
- Snapshots are split into bounded chunks and sent unreliably.
- The client acknowledges only complete snapshots it has successfully applied.
- If a client has no baseline, requests a full snapshot, or falls outside the 128-snapshot history, the host sends a full snapshot.
- The client retains up to 128 applied snapshots so a lagging host acknowledgement can still reference a valid baseline.

### Client rendering

- Remote players and enemies are interpolated between snapshots.
- The local player is replaced by the locally predicted state.
- Prediction starts from the latest authoritative snapshot and replays unacknowledged movement inputs.
- On reconnection the client resets prediction and requests a full snapshot.

## Failure behavior

- Malformed or unauthenticated packets are dropped before game logic.
- A disconnected client enters `Reconnecting` and attempts a token-authenticated `Resume`.
- The host preserves the player's session for a configurable grace period.
- After grace expires, the host removes the player and notifies the game layer.
- The host is not migrated; clients report `HostLost` if the host does not return.
- Each hook or adapter capability is optional; networking remains functional when the real-game adapter is disabled.
- The Windows ASI scaffold performs no game memory access and installs no hooks.

## NAT and connectivity

Direct UDP and LAN are implemented. Direct internet play requires a reachable host address and UDP port forwarding. UDP hole punching is not implemented. No relay infrastructure is bundled or paid for. Symmetric NAT and carrier-grade NAT can prevent a direct connection without a relay.

## Explicit non-goals in the current foundation

- No proprietary game assets, executables, or memory offsets are committed.
- No DRM bypass or distribution of game files.
- No guarantee that a particular MGR executable version matches unverified hooks.
- No claim that the mock simulation proves compatibility with the retail game.
