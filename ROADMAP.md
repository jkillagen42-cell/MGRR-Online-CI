# Roadmap

Status reflects the current cloud-qualified repository, not the ultimate retail-game goal. Physical milestones remain open until tested with two real copies of the game.

| Milestone | Status | Notes |
|---|---|---|
| M0 — Research, source audit and licensing | **Done (cloud)** | Public local co-op, SDK and Nexus sources verified; clean-room licensing audit completed. No verified public online implementation found. |
| M1 — Standalone networking foundation | **Done (cloud)** | Bounded wire protocol, HMAC password handshake, session tokens, reliable ordered/unordered channels, fragmentation, acknowledgements, UDP and virtual transports, CLI. |
| M2 — Two-instance cloud multiplayer simulation | **Done (mock)** | Host and client instances connect, replicate movement/combat, synchronize enemies, complete a mock mission through boss phases, recover sessions, and survive loss/jitter/termination tests. |
| M3 — Player movement and animation replication | **In progress** | Mock movement, input sequence handling, prediction, reconciliation, interpolation, and animation-state fields are implemented and tested. Retail-game adapter is not implemented. |
| M4 — Combat and enemy replication | **In progress** | Mock host-authoritative combat, enemy lifecycle/AI, damage, death/respawn, and boss phase transitions pass. Real-game combat hooks are unverified. |
| M5 — Mission and checkpoint replication | **In progress** | Mock mission ID, checkpoint, objectives, boss phases, loading/completion flags, and completion are replicated. Cutscene/QTE and retail checkpoint/campaign behavior are unverified. |
| M6 — Game integration adapter | **In progress** | `IGameAdapter`, `NullGameAdapter`, and a safe no-hook ASI scaffold exist. Real memory hooks, local player discovery, remote spawn, camera/UI ownership, and game callbacks are not implemented. |
| M7 — Windows build and diagnostic qualification | **In progress** | Native Windows MSVC build/tests, MinGW i686 cross-build, artifacts, CLI, PowerShell launcher, discovery and safe install/remove/rollback scripts exist. Retail-game compatibility is not yet qualified. |
| M8 — Physical two-PC multiplayer proof of concept | **Pending** | Requires a physical Windows PC with the legitimate retail game and, for the real target, a second PC. Current ASI scaffold installs no hooks. |
| M9 — Cooperative mission completion | **Pending** | Only demonstrated in the mock simulator. Requires M6/M8. |
| M10 — Boss encounters and special mechanics | **Pending** | Mock boss phases exist; real boss, Blade Mode, Zandatsu, QTE, finishers, and character abilities are unverified. |
| M11 — Full campaign compatibility | **Pending** | Depends on M8–M10 and real checkpoint/cutscene/campaign testing. |
| M12 — Stable multiplayer distribution | **Pending** | Depends on physical qualification, packaging, install/rollback validation, and user documentation. |

## Next milestone

**M3/M6:** implement and verify the first clean-room real-game adapter hook: discover the local player and spawn one remote player entity with position/rotation replication only. Do not add combat or mission hooks until that is stable on two retail copies.
