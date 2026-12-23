# Windows Qualification

## What has been completed in the cloud

Final native Windows evidence at code commit `54096a495e5ad91b9b721911789fa6d2093613c6` (run https://github.com/jkillagen42-cell/MGRR-Online-CI/actions/runs/51253044352/job/158316799739):

- Native Windows MSVC Win32 Release build of the core, CLI, tests, and ASI scaffold: passed (46 s).
- Native Windows `ctest` execution, including the real UDP loopback test: passed (34-test suite).
- PowerShell parser check of every `tools/windows/*.ps1`: passed.
- CLI version/simulation smoke: passed; the mock mission completed at 4,450 ms simulated (267 ticks), boss phase 4, 3 enemies spawned/destroyed, 15 damage events, 3 boss-phase transitions, 89 snapshots (1 full, 88 delta), client applied 89 snapshots, 494 network packets delivered, 0 dropped.
- Windows launcher Doctor: exit 0; no game was installed on the runner, so game discovery reported not found (expected).
- MinGW-w64 i686 cross-build of `mgro_cli.exe`, `mgro_tests.exe`, and `MGRROnline.asi`: passed in the Linux job.
- Windows CI artifact `mgrr-online-windows-x86` uploaded: `mgro_cli.exe` (184,320 bytes), `mgro_tests.exe` (352,256 bytes), `MGRROnline.asi` (9,728 bytes).
  https://github.com/jkillagen42-cell/MGRR-Online-CI/actions/runs/51253044352/artifacts/17628274356

Exact run, commit, test count, and artifact links are in [project-status.json](project-status.json).

## What has not been completed

- No test with the retail `METAL GEAR RISING REVENGEANCE.exe`.
- No test that the game loads `MGRROnline.asi`.
- No verified memory addresses, function offsets, entity hooks, or input overrides.
- No physical two-PC game session.
- No retail campaign, boss, Blade Mode, Zandatsu, or QTE test.

The current `MGRROnline.asi` is a deliberately safe scaffold: it logs that it loaded and installs no game hooks.

## Artifacts

From the Windows CI job, download `mgrr-online-windows-x86`:

- `mgro_cli.exe` — diagnostic CLI with simulation and direct UDP host/join modes.
- `mgro_tests.exe` — native Windows test suite.
- `MGRROnline.asi` — safe no-hook plugin scaffold.

The MinGW cross-build produces the same three 32-bit PE32 targets under `build-mingw/`; they are not uploaded by default.

## Environment verification

Run:

```powershell
.\tools\windows\Test-MGRREnvironment.ps1
```

It checks CMake, Visual Studio C++ tools, built CLI, discovered game executable, existing `.asi` files, and local IPv4 addresses. A missing game is a warning, not a blocking failure.

To install free prerequisites, inspect first:

```powershell
.\tools\windows\Install-BuildPrerequisites.ps1
.\tools\windows\Install-BuildPrerequisites.ps1 -Apply
```

Add `-IncludeVisualStudio` if the VS Build Tools C++ workload is missing.

## Build

```powershell
.\tools\windows\Build-MGRROnline.ps1
```

The script builds `Release|Win32`, runs the native test suite, and reports where the three artifacts were written.

## Safe game discovery

```powershell
.\tools\windows\Find-MGRRInstall.ps1
```

The script checks an explicit `-GamePath`, Steam registry entries, Steam library folders, and known common directories. It reports:

- executable path and product/file version;
- size, timestamp, and SHA-256;
- whether `scripts` and `MGRROnline.asi` exist;
- other `.asi` files in `scripts`;
- possible loader/companion DLLs in the game directory.

It does not launch the game and does not alter the installation.

## Safe plugin install/remove/rollback

Explicit install, with automatic backup of an existing `MGRROnline.asi`:

```powershell
.\tools\windows\Install-MGRROnline.ps1 -GamePath 'D:\SteamLibrary\steamapps\common\Metal Gear Rising Revengeance'
```

Remove only `MGRROnline.asi`, keeping a timestamped backup:

```powershell
.\tools\windows\Install-MGRROnline.ps1 -Uninstall
```

Restore the newest `MGRROnline.asi` backup:

```powershell
.\tools\windows\Install-MGRROnline.ps1 -Rollback
```

The installer refuses to modify files while the game process is running. It does not edit the executable or other mods. The current scaffold does not implement real game co-op; installing it alone will not show a remote player in the retail game.

## Single launcher

```powershell
.\tools\windows\Start-MGRROnline.ps1 -Mode Menu
```

Modes:

- `Doctor` — environment, game discovery, UDP/network hints, and a 30-second simulated mission.
- `Sim` — deterministic multi-instance simulation with optional latency, jitter, loss, duplication, and outage.
- `Host` — mock UDP host on the chosen port.
- `Join` — mock UDP client to a host address and port.

The host/join modes validate real UDP connectivity, not retail-game co-op.

## LAN qualification

On one Windows PC or two PCs on the same LAN:

1. Build and run `mgro_cli.exe version`.
2. On PC A: `mgro_cli.exe host --port 47777 --seconds 30`.
3. On PC B: `mgro_cli.exe join --host <PC-A-LAN-IP> --port 47777 --seconds 10`.
4. Confirm the host reports a connected peer and the join reports `state=connected` and `snapshotTick` advancing.
5. Allow UDP 47777 through Windows Firewall only if you choose to.

This validates the real socket path. It does not prove the game executable accepts the plugin.

## Internet qualification

1. Give PC A a reachable public address.
2. Forward the chosen UDP port to PC A's LAN address on the router.
3. Have PC B join PC A's public address and port.
4. Confirm the same connected/snapshot evidence.

Direct UDP is the only implemented transport. There is no relay. Symmetric NAT or carrier-grade NAT may require port forwarding, a VPN, or future relay support.

## Physical two-PC retail-game qualification procedure

Only attempt this after a real game adapter with verified hooks exists:

1. Record both game executable versions, sizes, and SHA-256 values.
2. Confirm both machines use identical game builds and mod loader setup.
3. Back up `MGRROnline.asi` and the `scripts` directory.
4. Install the verified adapter build, not just the no-hook scaffold.
5. Start the same mission on both PCs.
6. Verify local player identity, remote player spawn, movement, animation, attack, enemy targeting, damage, camera, and HUD.
7. Test death/respawn and checkpoint recovery.
8. Test boss phases and mission completion.
9. Test Blade Mode, Zandatsu, QTE, and scripted finishers one at a time.
10. Repeat with 100–500 ms simulated latency, packet loss, disconnect, and reconnect.
11. Record every result. Do not claim the campaign works until two independent copies complete the same mission together.

## Critical warning

The Windows handoff must not treat the mock simulation or the no-hook ASI scaffold as proof of retail-game compatibility. The key remaining risk is game-specific reverse engineering and memory safety.
