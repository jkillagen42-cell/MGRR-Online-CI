# Entity Replication

## State model

`WorldSnapshot` is fixed-size and bounds-checked:

- Up to 4 players.
- Up to 32 enemies.
- One mission state.
- Tick and server time.

### PlayerState

Replicated fields:

- Player ID and entity ID.
- Character ID.
- Position and velocity (`Vec3`).
- Yaw.
- Health.
- Animation state.
- State flags: alive, attacking, blocking, dodging, Blade Mode, respawning, invulnerable, moving.
- Last processed input sequence.
- Last processed action sequence.
- Respawn timer.

### EnemyState

Replicated fields:

- Entity ID and type ID.
- Target player ID.
- Position, velocity, yaw.
- Health and maximum health.
- AI state.
- Flags: alive, attacking, boss.

### MissionState

Replicated fields:

- Mission ID.
- Checkpoint.
- Objective bit mask.
- Boss phase.
- Active QTE ID (experimental).
- Completed/loading flags.
- Time scale (experimental).

## Delta snapshots

- The host stores the last 128 snapshots.
- Each client acknowledges the latest complete snapshot it applied.
- The host encodes a delta from the client's acknowledged baseline.
- If the baseline is missing, stale, or the client requests a full snapshot, the host sends a full snapshot and continues sending full snapshots until a new acknowledgement arrives.
- The client keeps its own 128-snapshot history so a delayed host acknowledgement does not force repeated full snapshots.
- Deletions are explicit and applied before updates.
- New entities must include the full field mask.
- Unknown field-mask bits and duplicate entity IDs are rejected.

## Chunking

A snapshot larger than 1148 bytes is split into chunks. Each chunk contains:

- Snapshot tick.
- Chunk index and count.
- Total encoded snapshot length.
- Chunk bytes.

The client validates that the chunk count equals the required count for the total length and that every chunk has the exact expected size. Chunks are reassembled in a small bounded set of slots. A complete snapshot is applied only if its tick is newer than the last applied tick.

## Prediction and reconciliation

- Clients predict local movement only.
- Pending movement inputs are stored in a bounded queue.
- On an authoritative snapshot, the local player is reset to the authoritative state and pending inputs newer than the last processed input sequence are replayed.
- Actions are not predicted; they are reliable ordered requests resolved by the host.
- Input sequence numbers are 16-bit and wrap-aware.
- Action sequence numbers are 32-bit.

## Interpolation

- Snapshot history supports rendering at an older tick.
- Remote player and enemy positions, velocities, and yaw are interpolated.
- Yaw uses shortest-angle interpolation.
- Health, animation, flags, and mission state use the newer snapshot's discrete values.
- The default display delay is four simulation ticks behind the latest applied snapshot.
- The local player is replaced by its predicted state in the rendered view.

## Special mechanics status

| Mechanic | Foundation status | Real-game status |
|---|---|---|
| Blade Mode | Experimental mock flag and global 0.25 time scale with a two-second timer. | **Unverified.** Co-op semantics are unknown. |
| Time dilation | Experimental global time-scale field. | **Unverified.** |
| Zandatsu | Not simulated; mock increments no Zandatsu state. | **Unverified.** Upstream reports only P1 can dismember/Zandatsu. |
| Quick-time events | `activeQte` field exists but is not driven by mock logic. | **Unverified.** |
| Scripted finishers | Not implemented. | **Unverified.** |
| Boss phases | Mock boss phases at health thresholds. | **Unverified.** |
| Character-specific abilities | Character ID is replicated; ability logic is not. | **Unverified.** |

These fields are deliberately marked experimental so real-game testing does not mistake the mock semantics for game behavior.
