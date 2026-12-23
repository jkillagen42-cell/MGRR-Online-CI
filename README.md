# MGRR-Online

**S.M.U.T.T. — Strategic Matrix for Universally Theoretical Technologies**

MGRR-Online is an independent, open-source research and development project toward genuine networked cooperative multiplayer for *Metal Gear Rising: Revengeance* (PC).

The target is real internet co-op: two players on separate computers, each running a legitimate copy of the game, connected directly to one another rather than through Parsec, Steam Remote Play, screen sharing, or controller forwarding.

## Current state

Cloud-qualified and working in the mock/simulation environment:

- Host-authoritative listen-server architecture.
- Bounded, versioned UDP wire protocol with CRC-32, session tokens, HMAC-SHA256 password proof, heartbeats, timeouts, reconnect/resume, reliable ordered/unordered channels, fragmentation, sequence wrap, duplicate suppression, and snapshot deltas.
- Player movement prediction, reconciliation, and remote snapshot interpolation.
- Deterministic multi-instance mock game covering movement, attacks, enemy AI, damage, block, dodge, death/respawn, mission progression, boss phases, and experimental Blade Mode/time scale.
- Real UDP loopback test, native Windows MSVC build/tests, Linux GCC build/tests, ASan/UBSan tests, and MinGW i686 cross-build.
- Diagnostic CLI and Windows PowerShell launcher, environment check, discovery, and safe plugin install/remove/rollback scripts.

Not yet done:

- No verified real-game memory hooks.
- `MGRROnline.asi` is a safe no-hook scaffold and does not create online teammates yet.
- No physical two-PC retail-game test.
- No verified retail combat, boss, campaign, Blade Mode, Zandatsu, or QTE synchronization.
- No relay/TURN; direct UDP/LAN/port-forwarding only.

Read [STATUS.md](STATUS.md) and [project-status.json](project-status.json) for exact verified evidence and the latest commit/run/artifact identifiers.

## Repository layout

- `include/mgrr/online/` — public C++17 interfaces and state types.
- `src/` — protocol, transport, reliability, session, snapshot, mock game, simulation, CLI.
- `src/windows/asi_entry.cpp` — safe no-hook ASI scaffold.
- `tests/` — 30+ registered test cases over protocol, crypto, reliability, sessions, snapshots, simulation, security, and real UDP loopback.
- `tools/windows/` — environment, build, discovery, install/remove/rollback, and single launcher scripts.
- `.github/workflows/ci.yml` — Linux, sanitizer, MinGW cross-build, and Windows MSVC runs.
- `cmake/toolchain-mingw32.cmake` — i686 MinGW cross-compilation toolchain.

## Quick start on Windows

```powershell
.\tools\windows\Test-MGRREnvironment.ps1
.\tools\windows\Build-MGRROnline.ps1
.\tools\windows\Start-MGRROnline.ps1 -Mode Menu
```

Direct CLI examples:

```powershell
.\build\Release\mgro_cli.exe version
.\build\Release\mgro_cli.exe sim --clients 1 --seconds 30 --json
.\build\Release\mgro_cli.exe host --port 47777 --seconds 30
.\build\Release\mgro_cli.exe join --host 127.0.0.1 --port 47777 --seconds 10
```

The `host` and `join` commands validate real UDP connectivity with a mock session. They are not the retail game.

## Build manually

Linux:

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMGRR_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Sanitizers:

```bash
cmake -S . -B build-asan -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DMGRR_SANITIZE=ON -DMGRR_BUILD_TESTS=ON
cmake --build build-asan --parallel
ASAN_OPTIONS=detect_leaks=1:halt_on_error=1 \
UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
ctest --test-dir build-asan --output-on-failure
```

Windows:

```powershell
cmake -S . -B build -A Win32 -DMGRR_BUILD_TESTS=ON -DMGRR_BUILD_ASI_PLUGIN=ON
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

## GitHub Actions note

The canonical private repository `jkillagen42-cell/MGRR-Online` has GitHub Actions blocked by an account billing/spending-limit message before jobs start. The same workflow runs successfully on the free public read-only mirror [MGRR-Online-CI](https://github.com/jkillagen42-cell/MGRR-Online-CI). The public mirror is a qualification source; the private repository remains canonical.

## Documentation

- [STATUS.md](STATUS.md) — verified functionality, evidence, and next actions.
- [HANDOVER.md](HANDOVER.md) — Windows handoff and continuation prompt.
- [ARCHITECTURE.md](ARCHITECTURE.md) — design decisions and rejected alternatives.
- [NETWORK-PROTOCOL.md](NETWORK-PROTOCOL.md) — wire format and limits.
- [ENTITY-REPLICATION.md](ENTITY-REPLICATION.md) — snapshots, prediction, interpolation.
- [COMBAT-SYNCHRONIZATION.md](COMBAT-SYNCHRONIZATION.md) — combat policy and game hazards.
- [RESEARCH.md](RESEARCH.md) and [SOURCES.md](SOURCES.md) — existing-technology investigation.
- [GAME-ENGINE-RESEARCH.md](GAME-ENGINE-RESEARCH.md) — game integration surfaces.
- [LICENSE-AUDIT.md](LICENSE-AUDIT.md) and [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) — licensing.
- [SECURITY.md](SECURITY.md), [TESTING.md](TESTING.md), [CLOUD-QUALIFICATION.md](CLOUD-QUALIFICATION.md), [WINDOWS-QUALIFICATION.md](WINDOWS-QUALIFICATION.md).
- [ROADMAP.md](ROADMAP.md), [CHANGELOG.md](CHANGELOG.md), [KNOWN-ISSUES.md](KNOWN-ISSUES.md), [OUTSTANDING.md](OUTSTANDING.md), [AGENTS.md](AGENTS.md).

## License

Original MGRR-Online code is MIT-licensed. See [LICENSE](LICENSE) and [LICENSE-AUDIT.md](LICENSE-AUDIT.md). No proprietary game assets or executables are committed.
