# Status

## Repository and qualification identifiers

- Canonical repository: https://github.com/jkillagen42-cell/MGRR-Online (private)
- Development branch: `development`
- Main branch: clean initial baseline (`5ebd27c`)
- Pull request: https://github.com/jkillagen42-cell/MGRR-Online/pull/1 (`development` → `main`, open, not merged)
- Code and qualification commit tested: `54096a495e5ad91b9b721911789fa6d2093613c6`
- This STATUS.md and project-status.json are brought up to date on top of that tested code commit in the same PR. The final chat answer gives the latest documentation commit.
- Free public qualification mirror: https://github.com/jkillagen42-cell/MGRR-Online-CI
- Final qualification run: https://github.com/jkillagen42-cell/MGRR-Online-CI/actions/runs/51253044352
- Linux job: https://github.com/jkillagen42-cell/MGRR-Online-CI/actions/runs/51253044352/job/158316799974 — **passed**
- Windows job: https://github.com/jkillagen42-cell/MGRR-Online-CI/actions/runs/51253044352/job/158316799739 — **passed**

## Test results

| Measure | Result |
|---|---|
| Registered tests | 34 |
| Selected tests | 34 |
| Passed | 34 |
| Failed | 0 |
| Checks executed | 264,579 |
| Check failures | 0 |
| Linux release run | Passed, 0.11 s test time; program elapsed 107 ms |
| Linux ASan/UBSan run | Passed, 3.14 s CTest time; program elapsed 3054 ms with leak detection and halt-on-error |
| Native Windows run | Passed (same 34-test suite, including real UDP loopback) |
| macOS | Not run |

No test result is inferred from a different platform. Native Windows test count is the same suite; the exact Linux summary line is:

`Summary: tests=34 selected=34 passed=34 failed=0 checks=264579 check_failures=0 elapsed_ms=107`

`Summary: tests=34 selected=34 passed=34 failed=0 checks=264579 check_failures=0 elapsed_ms=3054`

## Build results

| Target | Compiler/toolchain | Result |
|---|---|---|
| Linux core, CLI, tests | GCC 15.2.0, CMake + Ninja, Release | Passed |
| Linux sanitizer build | GCC 15.2.0, Debug, ASan + UBSan + leak detection | Passed |
| MinGW i686 cross-build | MinGW-w64 GCC 13.0.0 | Passed; produced PE32 console `mgro_cli.exe` and `mgro_tests.exe` and PE32 DLL `MGRROnline.asi` |
| Windows native x86 build | MSVC via GitHub Windows runner, Win32 Release | Passed |
| Windows ASI scaffold | MSVC and MinGW i686 | Passed; 9,728-byte MSVC `MGRROnline.asi` |

## Native Windows smoke results

- `mgro_cli.exe version`: `MGRR-Online 0.1.0 protocol=1 max_datagram=1200`.
- `mgro_cli.exe sim --clients 1 --seconds 30 --seed 1 --json`: exit 0; mission completed at 4,450 ms simulated (267 ticks); 3 enemies spawned/destroyed, 15 damage events, 3 boss-phase transitions, boss phase 4, 89 snapshots (1 full, 88 delta), client applied 89 snapshots, 494 network packets delivered, 0 dropped, 0 queue overflow.
- Windows launcher Doctor: exit 0; game was not installed on the runner (expected); CLI and mock simulation passed; it reported the runner's LAN addresses and did not modify any game.
- PowerShell parser check: all `tools/windows/*.ps1` parsed without errors.
- Native Windows tests include the real UDP loopback handshake and fragmented reliable transfer test.

## Downloadable/transferable artifacts

- Windows x86 artifact `mgrr-online-windows-x86` (14-day retention):
  https://github.com/jkillagen42-cell/MGRR-Online-CI/actions/runs/51253044352/artifacts/17628274356
  - `mgro_cli.exe` — 184,320 bytes
  - `mgro_tests.exe` — 352,256 bytes
  - `MGRROnline.asi` — 9,728 bytes (safe no-hook scaffold)
- Linux/ASan test logs artifact `linux-logs`:
  https://github.com/jkillagen42-cell/MGRR-Online-CI/actions/runs/51253044352/artifacts/17628423733
- Windows test log artifact:
  https://github.com/jkillagen42-cell/MGRR-Online-CI/actions/runs/51253044352/artifacts/17629625903
- MinGW i686 binaries were built and inspected in the Linux job but are not uploaded as a separate artifact; they can be rebuilt with `cmake/toolchain-mingw32.cmake`.

## Milestone status

| Milestone | Status |
|---|---|
| M0 Research/source audit/licensing | Done in cloud |
| M1 Standalone networking foundation | Done in cloud |
| M2 Two-instance cloud multiplayer simulation | Done in mock |
| M3 Player movement/animation replication | In progress — mock qualified; real game unverified |
| M4 Combat/enemy replication | In progress — mock qualified; real game unverified |
| M5 Mission/checkpoint replication | In progress — mock mission/boss qualified; cutscene/QTE/retail unverified |
| M6 Game integration adapter | In progress — interface/null adapter/ASI scaffold only; real hooks absent |
| M7 Windows build/diagnostic qualification | In progress — native build/tests/CLI/launcher qualified; retail game compatibility unverified |
| M8 Physical two-PC proof of concept | Pending — requires hardware and game |
| M9 Cooperative mission completion | Pending — mock only |
| M10 Boss encounters and special mechanics | Pending — mock boss only; special mechanics experimental |
| M11 Full campaign compatibility | Pending |
| M12 Stable distribution | Pending |

## Verified functionality

- Bounded protocol encode/decode, CRC tamper detection, fragment validation, packet/field limits.
- SHA-256/HMAC-SHA256/CRC32 known vectors and secure random smoke test.
- Reliable ordered delivery under loss, duplication, jitter, and reordering.
- Reliable fragmentation and reassembly.
- Duplicate fragment suppression and malformed fragment rejection.
- Reliable queue backpressure and 16-bit sequence wrap after 65,536+ fragments.
- Handshake success, wrong-password rejection, version mismatch, full-session rejection, unauthorized packets, reconnect/resume.
- Real UDP loopback handshake and fragmented reliable transfer in both directions.
- Snapshot full/delta round-trip, removals, new entities, field changes, maximum entity counts, malformed snapshots, interpolation, movement bounds.
- Multi-instance simulation with two independent players:
  - movement and local prediction/reconciliation;
  - attacks and enemy damage;
  - enemy synchronization, death/respawn;
  - mission progression, boss phase transitions, mission completion;
  - client disconnect/resume and session recovery;
  - lossy 100–500 ms latency path with jitter, loss, and duplication;
  - host termination detection;
  - abrupt client expiry after reconnect grace;
  - more than 66,000 input steps exercising 16-bit input wrap.
- Random packet/snapshot/chunk stress and handshake flood rate limiting.
- Linux release, Linux ASan/UBSan, MinGW i686 cross-build, native Windows MSVC build/tests, CLI smoke, launcher Doctor, PowerShell script parsing.

## Experimental functionality

- Mock Blade Mode flag + global time scale.
- Mock boss phases.
- Mock blocking/dodge/invulnerability.
- Snapshot local prediction (mock physics only).

## Unverified assumptions and functionality

- That any retail executable version matches the intended hooks.
- That `MGRROnline.asi` loads inside the retail game (it is only compile-verified and verified as a standalone safe DLL).
- Local player discovery in the retail game.
- Remote player spawning/destruction and animation in the retail game.
- Independent camera and HUD ownership.
- Enemy AI targeting multiple players.
- Combat, block/parry/recoil/grab, DLC grabs, stealth, recovery items.
- Mission/checkpoint/cutscene synchronization.
- Blade Mode, time dilation, Zandatsu, QTE, scripted finishers, character-specific abilities.
- Internet NAT traversal on real routers and two physical PCs.

## Known defects

No unresolved defect is known in the cloud-qualified foundation suite. Unverified real-game integration is tracked separately in KNOWN-ISSUES.md and OUTSTANDING.md. The private repository's GitHub Actions billing block is a known operational blocker; the public mirror exists for that reason.

## Physical hardware requirements still outstanding

- Windows PC with legitimate Metal Gear Rising: Revengeance installed.
- Compatible ASI loader setup on that PC.
- A second Windows PC with the same game build for the real target.
- LAN and direct-IP internet path for physical qualification.
- Optional gamepad/keyboard input test for each player.

## Next recommended actions

1. Implement and verify local-player discovery in a clean-room Windows adapter.
2. Spawn and destroy one remote player entity safely.
3. Replicate position/rotation and one animation state on two retail copies.
4. Establish independent camera/HUD.
5. Add host-authoritative enemy targeting and combat.
6. Add death/respawn, boss, mission, and special mechanics one at a time.
7. Record physical evidence and only then mark M8–M12 complete.

## Feasibility verdict

- **Theoretically possible:** yes; public local co-op demonstrates injectable player entities, input overrides, camera interception, and character control.
- **Demonstrated through simulation:** yes; 34/34 tests pass with two mock instances completing the cooperative mission.
- **Compiled successfully:** yes; GCC 15.2, ASan/UBSan, MSVC Win32, MinGW i686 PE32.
- **Verified against the actual game:** no.
- **Ultimate success condition (two separate copies of the retail game completing a cooperative campaign):** not yet achieved.
