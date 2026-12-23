# Agent Instructions

## Mission

MGRR-Online is an independent, open-source, host-authoritative networking foundation for genuine online cooperative play in *Metal Gear Rising: Revengeance* (PC). The final target is two legitimate game copies on separate computers completing a cooperative campaign.

## Non-negotiable constraints

- Zero financial expenditure. No paid APIs, subscriptions, runners, cloud services, or inference providers.
- No proprietary game assets or executables committed to GitHub.
- No DRM bypass and no distribution of copyrighted game files.
- Respect upstream licenses. `Jacky720/mgrr-multiplayer` has no declared license; do not copy its code or assets without permission.
- Frouk3/mgr-plugin-sdk is GPL-3.0; preserve GPL obligations if linking it.
- Do not modify unrelated S.M.U.T.T. repositories.
- No credentials, tokens, or personal information in the repository.
- Never fabricate test results or claim untested functionality works.
- Do not merge pull requests unless the user asks.
- Do not claim physical-game milestones complete without real-game testing.

## Current project state

- Canonical repository: `jkillagen42-cell/MGRR-Online` (private).
- Public qualification mirror: `jkillagen42-cell/MGRR-Online-CI` (public, because private Actions is blocked by account billing).
- Development branch: `development`.
- Main branch: clean initial baseline.
- Core and mock simulator are cloud-qualified; real-game integration is unverified.
- `MGRROnline.asi` is a safe no-hook scaffold.

Read [STATUS.md](STATUS.md), [KNOWN-ISSUES.md](KNOWN-ISSUES.md), and [project-status.json](project-status.json) before changing code.

## Build and test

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
.\tools\windows\Build-MGRROnline.ps1
.\tools\windows\Test-MGRREnvironment.ps1
```

CI: `.github/workflows/ci.yml` runs Linux release tests, ASan/UBSan, MinGW i686 cross-build, Windows native MSVC tests, PowerShell parser checks, CLI smoke, and launcher Doctor.

## Engineering rules

- C++17, standard library, no unnecessary dependencies.
- Keep networking independent from game memory offsets and the mock game.
- No hardcoded game addresses or undocumented signatures in the core.
- Every network input must be length-checked and bounds-checked.
- No raw pointer or offset from a remote packet may address game memory.
- Preserve constant-time comparison for proofs and tokens.
- Keep reliable/snapshot queues bounded.
- Reliable messages use explicit sequence numbers and duplicate handling.
- Actions are reliable; held input is unreliable and sequence-checked.
- Game adapter capabilities must fail independently and leave networking running.
- Update all callers and tests when changing a signature, path, or protocol constant.
- Update protocol documentation when changing wire format or limits.
- Do not reformat unrelated code.

## Testing rules

- Add a regression test for every fixed defect.
- Test malformed, truncated, oversized, duplicate, out-of-order, and unauthorized inputs where relevant.
- Run release tests, native Windows tests where available, and sanitizer tests before claiming qualification.
- Distinguish mock verification, compile verification, and real-game verification.
- Record exact test counts only from actual output.
- Add a physical-game qualification test only when it can be run on Windows with the game; otherwise document the blocker.

## Git and documentation

- Work on `development`; keep `main` clean.
- Do not commit game files, proprietary assets, binaries, or local logs.
- Update every relevant document when behavior changes:
  `STATUS.md`, `ROADMAP.md`, `CHANGELOG.md`, `HANDOVER.md`, `KNOWN-ISSUES.md`, `OUTSTANDING.md`, `NETWORK-PROTOCOL.md`, `ENTITY-REPLICATION.md`, `COMBAT-SYNCHRONIZATION.md`, `SECURITY.md`, `TESTING.md`, `CLOUD-QUALIFICATION.md`, `WINDOWS-QUALIFICATION.md`, `project-status.json`.
- Record build/test evidence with commit SHA and run URL when available.
- The public CI mirror is a qualification source, not a reason to move the canonical repository.

## Windows agent priorities

1. Verify the game executable version and hash.
2. Implement safe local-player discovery.
3. Spawn/destroy one remote player entity safely.
4. Replicate position/rotation and a single animation state.
5. Establish independent local cameras and HUD.
6. Add host-authoritative enemy targeting and combat.
7. Add death/respawn and checkpoint recovery.
8. Add boss phases and special mechanics one at a time.
9. Run two physical PCs with the legitimate game.
10. Do not enable risky hooks by default; keep a disable path.

## What not to do

- Do not claim the online retail game works because the mock simulator passes.
- Do not invent offsets or copy unlicensed upstream code.
- Do not modify the user's game installation automatically.
- Do not require a paid relay to claim basic direct-IP support works.
- Do not merge pull requests or authorize paid GitHub Actions usage.
