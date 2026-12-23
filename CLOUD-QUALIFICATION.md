# Cloud Qualification

## Execution environment discovered

- Client: FreeMilk on iPhone/iPad.
- No local shell is available in this chat.
- Project files live in the FreeMilk project scratchpad.
- The canonical repository `jkillagen42-cell/MGRR-Online` is private.
- GitHub Actions on the private repository did not start: GitHub reported that recent account payments had failed or the spending limit needed increasing.
- To stay at zero cost, qualification runs on the free public read-only CI mirror `jkillagen42-cell/MGRR-Online-CI`.
- Wandbox (GCC 13.2) was used during bring-up to compile and execute the suite before the public mirror workflow was available. It found and helped fix three defects: reliable fragmentation length validation, ordered reorder-buffer capacity, and snapshot-prefix parsing. The repeatable qualification path is GitHub Actions on the public mirror.

No paid API, paid runner, subscription, or proprietary build service was used.

## Qualification workflow

The workflow `.github/workflows/ci.yml` defines two jobs:

### Linux job

1. Ubuntu runner with GCC.
2. Release build with CMake + Ninja.
3. `ctest` execution.
4. Separate Debug build with AddressSanitizer and UndefinedBehaviorSanitizer.
5. Sanitized `ctest` execution with leak detection enabled.
6. MinGW-w64 i686 cross-build of the CLI, tests, and ASI scaffold.
7. `file` inspection of the PE32 executables and DLL.
8. Test-log artifact upload.

### Windows job

1. Windows runner with Visual Studio MSVC.
2. Win32 (`-A Win32`) CMake configure.
3. Release build of core, tests, CLI, and ASI scaffold.
4. Native Windows `ctest` with the real UDP loopback test.
5. PowerShell parser check of every Windows launcher script.
6. CLI version check and deterministic simulation smoke check.
7. Windows launcher Doctor execution.
8. Windows artifact upload containing `mgro_cli.exe`, `mgro_tests.exe`, and `MGRROnline.asi`.

## Verified results

An earlier complete run on commit `5e20d8b` passed both jobs:

- Linux job: passed (38 seconds). Release tests passed, ASan/UBSan tests passed in 2.44 seconds, and the MinGW i686 cross-build produced PE32 console executables and a PE32 DLL named `MGRROnline.asi`.
- Windows job: passed (52 seconds). Native MSVC build and native tests passed; artifacts were uploaded.

The final run after documentation, launcher scripts, CLI version output, and the real UDP loopback test is recorded in [project-status.json](project-status.json) with the run URL, commit SHA, exact test count, and artifact identifiers.

## What cloud qualification demonstrates

- C++17 source compiles with GCC 15.x, MSVC, and MinGW-w64 i686.
- The networking foundation, authentication, reliability, fragmentation, snapshot deltas, interpolation, and mock session logic pass unit and integration tests.
- AddressSanitizer and UndefinedBehaviorSanitizer find no defects in the exercised test suite.
- The mock multi-instance simulation connects two independent instances and completes the scripted mission under latency, jitter, loss, duplication, disconnect/resume, and host/client termination.
- The CLI builds and runs on native Windows.
- The ASI scaffold builds as a 32-bit Windows DLL and loads without touching game memory (loading in the retail game itself remains untested).
- Windows PowerShell launcher scripts parse successfully.

## What cloud qualification does not demonstrate

- Compatibility with any specific `METAL GEAR RISING REVENGEANCE.exe` version.
- Correct game hooks, entity spawning, camera ownership, combat, mission, or boss synchronization in the retail game.
- Loading of `MGRROnline.asi` inside the actual game process.
- NAT traversal on real routers or internet paths beyond UDP loopback.
- Two physical PCs running the game.

## Exact blockers to physical qualification

The cloud environment has no Windows desktop, no retail game executable, no GPU/game process, and no second PC. Those tasks are handed to the Windows agent in [WINDOWS-QUALIFICATION.md](WINDOWS-QUALIFICATION.md) and [HANDOVER.md](HANDOVER.md).
