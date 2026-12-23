# Windows Handover

## Current status in one paragraph

The networking foundation, host-authoritative snapshot simulation, mock game, tests, CLI, and Windows build tooling are implemented and cloud-qualified. The retail game is **not** integrated yet. `MGRROnline.asi` is a safe no-hook scaffold: it loads without touching game memory and does not create online teammates in the game. The remaining work is real-game reverse engineering and physical two-PC qualification. Exact commit, test, run, and artifact identifiers are tracked in [STATUS.md](STATUS.md) and [project-status.json](project-status.json).

## Repository and branches

- Canonical private repository: https://github.com/jkillagen42-cell/MGRR-Online
- Public free CI mirror: https://github.com/jkillagen42-cell/MGRR-Online-CI
- Working branch: `development`
- Main: clean initial baseline
- Public mirror is used because the private repository's GitHub Actions is blocked by a billing/spending-limit message. The public mirror is not the canonical project repository.

## Windows prerequisites

- 64-bit Windows 10/11 with PowerShell 5.1 or later.
- Visual Studio 2022 Build Tools with the C++ x86 toolset, or Visual Studio 2022.
- CMake on PATH.
- Git (only if cloning/updating source).
- A legitimate copy of *Metal Gear Rising: Revengeance* on Steam.
- An existing ASI loader setup if testing in the retail game (for example Ultimate ASI Loader or Rising Mod Manager). The launcher does not install a loader.
- For the eventual real two-PC test, a second Windows PC with the same game build.

## Step 1 — Get the source

```powershell
git clone https://github.com/jkillagen42-cell/MGRR-Online.git
cd MGRR-Online
git switch development
```

If the private clone requires GitHub authentication, use the account's normal GitHub sign-in. The public CI mirror can be downloaded if only inspection is needed:

https://github.com/jkillagen42-cell/MGRR-Online-CI/tree/development

Never commit the retail executable, `.dat` game assets, or your Steam library to the repository.

## Step 2 — Verify the environment

```powershell
.\tools\windows\Test-MGRREnvironment.ps1
```

Optional free-tool installation:

```powershell
.\tools\windows\Install-BuildPrerequisites.ps1
.\tools\windows\Install-BuildPrerequisites.ps1 -Apply
# Add -IncludeVisualStudio if the C++ VCTools workload is missing.
```

## Step 3 — Build

```powershell
.\tools\windows\Build-MGRROnline.ps1
```

Expected outputs under `build\Release\`:

- `mgro_cli.exe`
- `mgro_tests.exe`
- `MGRROnline.asi`

Run the tests manually if desired:

```powershell
ctest --test-dir build -C Release --output-on-failure
```

## Step 4 — Run the launcher

```powershell
.\tools\windows\Start-MGRROnline.ps1 -Mode Menu
```

Or run non-interactively:

```powershell
.\tools\windows\Start-MGRROnline.ps1 -Mode Doctor
.\tools\windows\Start-MGRROnline.ps1 -Mode Sim -Clients 1 -Seconds 30 -Json
.\tools\windows\Start-MGRROnline.ps1 -Mode Host -Port 47777 -Seconds 30
.\tools\windows\Start-MGRROnline.ps1 -Mode Join -HostAddress 192.168.1.20 -Port 47777 -Seconds 10
```

`Host` and `Join` run the mock game over real UDP sockets. They prove that the networking path works; they do **not** prove that the retail game accepts the plugin.

## Step 5 — Discover the game installation safely

```powershell
.\tools\windows\Find-MGRRInstall.ps1
# or with an explicit path:
.\tools\windows\Find-MGRRInstall.ps1 -GamePath 'D:\SteamLibrary\steamapps\common\Metal Gear Rising Revengeance'
```

Record the reported executable path, file/product version, size, and SHA-256. No game offset in this repository is yet qualified against that executable.

## Step 6 — Safe plugin install/remove/rollback

Install (explicit action; backs up any existing `MGRROnline.asi`):

```powershell
.\tools\windows\Install-MGRROnline.ps1 -GamePath 'D:\SteamLibrary\steamapps\common\Metal Gear Rising Revengeance'
```

Remove only `MGRROnline.asi` (backup kept):

```powershell
.\tools\windows\Install-MGRROnline.ps1 -Uninstall
```

Restore the latest backup:

```powershell
.\tools\windows\Install-MGRROnline.ps1 -Rollback
```

Notes:

- The script refuses to change files while the game process is running.
- It modifies only `scripts\MGRROnline.asi` and keeps timestamped backups under `%LOCALAPPDATA%\MGRR-Online\backup`.
- It does not modify the executable, loader, other ASI plugins, or game data.
- The current scaffold is no-hook; installing it will not produce a second player.

## Step 7 — Real UDP/LAN/direct-IP network test

1. Build on both PCs or copy the same `mgro_cli.exe`.
2. On PC A: `mgro_cli.exe host --port 47777 --seconds 30`.
3. On PC B: `mgro_cli.exe join --host <PC-A-IP> --port 47777 --seconds 10`.
4. Confirm the host reports a connected peer, and the join reports `state=connected` with `snapshotTick` advancing.
5. LAN uses the host's local IPv4 address. Internet direct-IP requires a public/reachable address and UDP port forwarding to PC A.
6. UDP hole punching and a relay are not implemented. Symmetric NAT/carrier-grade NAT may still block direct connections.

## Step 8 — First real-game implementation goal

Do not start with combat. Implement and verify these in order:

1. Identify the supported game executable version.
2. Discover the local player object safely.
3. Spawn one remote player entity with a fixed object/model ID.
4. Apply remote position/rotation updates.
5. Keep each client's camera independent.
6. Replicate one idle/move animation state.
7. Test two PCs with the retail game before adding anything else.

Only after this works should you add animation events, enemy targeting, host-authoritative combat, death/respawn, boss phases, and special mechanics.

## Troubleshooting

### Build cannot find compiler or Windows SDK

Open a Visual Studio Developer PowerShell for the same architecture (x86) or run `Start-MGRROnline.ps1 -Mode Menu` after installing the VCTools workload.

### `mgro_cli.exe` not found

Run `.\tools\windows\Build-MGRROnline.ps1`; confirm `build\Release\mgro_cli.exe` exists.

### UDP host/join cannot connect on LAN

- Confirm both PCs are on the same network and use the host's actual local IPv4 address.
- Allow UDP 47777 on the host's Windows Firewall if required.
- Check Windows network profile (Private/Public) and guest Wi-Fi client isolation.

### Internet host/join cannot connect

- Forward the chosen UDP port to the host PC and use the host's public IP.
- Some ISPs use CGNAT; forwarding may not be possible. A relay/VPN is a separate future feature.
- The launcher does not open firewall ports or configure routers.

### Game does not load `MGRROnline.asi`

- Confirm the ASI loader is installed and loaded by checking the loader's own logs.
- Confirm `MGRROnline.asi` is in the loader's `scripts` directory.
- Check `%TEMP%\MGRROnline-asi.log` for the scaffold's load line.
- The scaffold has no hooks; loading it should not change gameplay. If the game crashes, remove `MGRROnline.asi` and report the loader/game version.

### Game crashes with a future adapter

- Restore the previous `.asi` from `%LOCALAPPDATA%\MGRR-Online\backup`.
- Disable one adapter capability at a time.
- Record executable SHA-256, loader, other ASI mods, and crash behavior.
- Do not guess memory offsets; verify them on the exact executable.

## Ledger to fill on Windows

- Supported executable version(s) and hashes:
- Loader and version:
- Other installed ASI mods:
- LAN result:
- Internet direct-IP result:
- First remote-player spawn result:
- Movement/animation result:
- Combat result:
- Boss/special-mechanics result:
- Crash signatures and workarounds:

## Comprehensive continuation prompt for the Windows development agent

```text
Continue MGRR-Online on a physical Windows PC with a legitimate copy of Metal Gear Rising: Revengeance installed.

Repository: https://github.com/jkillagen42-cell/MGRR-Online
Branch: development
Public CI mirror: https://github.com/jkillagen42-cell/MGRR-Online-CI
Read first: README.md, AGENTS.md, STATUS.md, ARCHITECTURE.md, RESEARCH.md, GAME-ENGINE-RESEARCH.md, NETWORK-PROTOCOL.md, ENTITY-REPLICATION.md, COMBAT-SYNCHRONIZATION.md, WINDOWS-QUALIFICATION.md, OUTSTANDING.md, KNOWN-ISSUES.md, project-status.json.

Current truth: the networking foundation, mock simulator, tests, CLI, and safe ASI scaffold are implemented and cloud-qualified. MGRROnline.asi installs no hooks and does not yet create online teammates. The cloud could not test the retail game, loaded plugins, memory offsets, or a second physical PC.

Constraints: zero expenditure; no paid APIs, services, or runners; no game assets or executables committed; no DRM bypass; do not copy unlicensed code from Jacky720/mgrr-multiplayer; preserve Frouk3/mgr-plugin-sdk GPL-3.0 obligations if linking it; do not modify unrelated S.M.U.T.T. repositories; do not merge pull requests; never fabricate test results or claim untested game compatibility.

Environment steps:
1. Verify Visual Studio C++ x86 tools, CMake, Git, and PowerShell.
2. Run tools\windows\Test-MGRREnvironment.ps1.
3. Run tools\windows\Find-MGRRInstall.ps1 with the real game path; record executable version, size, and SHA-256.
4. Run tools\windows\Build-MGRROnline.ps1 and ctest.
5. Run tools\windows\Start-MGRROnline.ps1 -Mode Doctor and confirm the mock simulation completes.
6. Run real UDP loopback/LAN host-join diagnostics with mgro_cli before game integration.

Implementation order:
A. Implement a clean-room Windows game adapter behind independent capability flags. Do not hardcode offsets without verifying them on the recorded executable.
B. Verify local player discovery and identity.
C. Spawn/destroy one remote player entity safely; use deferred destruction and never destroy while game systems still reference it.
D. Replicate remote position/rotation and one animation state.
E. Establish independent local camera and HUD ownership; test HUD flicker.
F. Add input injection for remote commands without controller-index collisions.
G. Add host-authoritative enemy targeting and combat; regression-test simultaneous attacks, block/parry/recoil/dodge/grab, DLC grabs, stealth detection, and recovery items.
H. Add death/respawn and checkpoint recovery.
I. Add boss phases and mission progression.
J. Treat Blade Mode, time dilation, Zandatsu, QTE, scripted finishers, cutscenes, and character abilities as experimental until verified one by one.
K. Keep a no-hook fallback and a per-hook disable path. Never let a real-game adapter failure stop the networking subsystem.
L. Add crash-safe logging/minidump support before enabling risky hooks.

Qualification:
1. Run the full Windows unit/integration suite.
2. Run two physical PCs with the legitimate game over LAN.
3. Repeat with direct internet/port forwarding.
4. Test 100–500 ms latency, intermittent loss, disconnect/reconnect.
5. Record exact results, executable hashes, and failures in STATUS.md, WINDOWS-QUALIFICATION.md, KNOWN-ISSUES.md, OUTSTANDING.md, CHANGELOG.md, and project-status.json.
6. Do not mark M8–M12 complete without a real two-PC test. Do not claim the campaign works until two independent game copies complete the same cooperative mission.
```
