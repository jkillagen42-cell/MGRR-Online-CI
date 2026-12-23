# Changelog

## Current development

### Added

- CMake build for a C++17 static networking core, diagnostic CLI, tests, and optional Windows ASI scaffold.
- Bounded binary protocol with magic, version, CRC-32, session ID, 16-byte token, and sequence/ack fields.
- Password handshake using HMAC-SHA256 over server/client nonces and session ID.
- Host/client session state machines with hello/challenge/response/welcome/reject/resume, heartbeats, RTT measurement, timeouts, and reconnect grace.
- Reliable data layer with fragmentation, retransmission, 16-bit sequence wrap, 64-bit acknowledgement window, duplicate suppression, bounded in-flight queue, and ordered/unordered channels.
- Snapshot protocol with player, enemy, and mission fields; full and delta encoding; explicit removals; unknown-mask rejection; bounded chunks; 128-snapshot history.
- Client prediction for local movement, reconciliation against authoritative snapshots, and remote snapshot interpolation.
- Mock two-player host-authoritative game: movement, attacks, enemy AI, damage, block, dodge, death/respawn, mission progression, boss phases, and experimental Blade Mode/time scale.
- Deterministic simulator with configurable latency, jitter, loss, duplication, temporary link outage, host/client termination, reconnect, and long-running input wrap.
- Real UDP transport and UDP loopback integration test.
- Windows PowerShell environment check, build, game discovery, safe plugin install/uninstall/rollback, diagnostics, and single launcher.
- Documentation covering research, licenses, architecture, protocol, replication, combat, security, testing, cloud qualification, Windows qualification, handover, known issues, and outstanding work.

### Fixed during bring-up

- Reliable non-final fragments were validated against the whole message length instead of the maximum fragment length.
- Ordered reorder buffer was too small to cover the maximum in-flight reliable window.
- Snapshot prefix parsing read a 10-byte prefix from an 8-byte reader.
- A host-termination test took the host offline before receiving any initial snapshot.
- Added abrupt-client expiry/grace coverage and concurrent-combat assertions.
- Final qualification: 34/34 tests and 264,579 checks passed in Linux release, Linux ASan/UBSan, native Windows, real UDP loopback, CLI smoke, and Windows launcher Doctor.

### Changed

- Main branch is the clean initial repository baseline; development holds the implementation.
- Empty-payload and maximum-size boundary tests cover protocol and snapshot limits.
- Test suite supports compile-time filtering for remote bring-up, while normal CTest runs all tests.

## Initial baseline

- Private canonical repository `MGRR-Online` created.
- MIT license, README, and `.gitignore` added on `main`.
