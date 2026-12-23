# Testing

## Test harness

`tests/test_main.cpp` runs registered `TEST_CASE` functions, counts checks, reports failures with file and line, and exits non-zero on any failure. It supports a compile-time filter for remote bring-up but normal builds run every test.

## Test suites

| File | Coverage |
|---|---|
| `test_protocol.cpp` | Packet round-trip, CRC tamper, header bounds, fragment metadata and bounds, input/action/ack serialization, 16-bit sequence wrap helpers. |
| `test_crypto.cpp` | SHA-256 known vectors, incremental SHA-256, HMAC-SHA256 RFC 4231 vector, CRC-32 known vector, constant-time compare, secure random smoke test. |
| `test_reliability.cpp` | Ordered delivery under loss/duplication/jitter/reordering, fragmentation, duplicate fragment suppression, malformed fragments, queue backpressure, sequence wrap after 65,536+ fragments. |
| `test_session.cpp` | Password handshake, wrong password, version mismatch, session full, unauthorized packets, reconnect/resume, real UDP loopback handshake and fragmented reliable transfer. |
| `test_game_state.cpp` | Full/delta snapshot round-trip, removals, new entities, field changes, maximum entity counts, chunk-scale snapshots, malformed snapshots, interpolation, movement bounds. |
| `test_simulation.cpp` | Two-player movement and prediction, automatic mission completion, death/respawn, disconnect/resume, lossy 100–500 ms network, host termination detection, abrupt client expiry, long-running input-sequence wrap. |
| `test_security.cpp` | 5,000 random datagrams, 20,000 random snapshot decodes, 2,000 mutated valid snapshots, 5,000 random snapshot chunks, 40-endpoint handshake flood. |

## Standard commands

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DMGRR_BUILD_TESTS=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Sanitizers on Linux:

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

MinGW cross-build on Linux:

```bash
cmake -S . -B build-mingw -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=cmake/toolchain-mingw32.cmake \
  -DCMAKE_BUILD_TYPE=Release \
  -DMGRR_BUILD_TESTS=ON -DMGRR_BUILD_ASI_PLUGIN=ON
cmake --build build-mingw --parallel
file build-mingw/mgro_cli.exe build-mingw/mgro_tests.exe build-mingw/MGRROnline.asi
```

## What the tests prove

- The wire format, authentication handshake, reliability, fragmentation, duplicate suppression, and sequence-wrap arithmetic behave as designed.
- The host-authoritative mock simulation can connect two independent instances, replicate movement, resolve combat, synchronize enemies, progress the mission, transition boss phases, recover sessions, and survive host/client termination.
- Real OS UDP loopback handshakes and transfers reliable fragmented data in both directions.
- Malformed and mutated inputs stay bounded under sanitizers.
- Windows MSVC builds the core, CLI, tests, and ASI scaffold; MinGW cross-builds 32-bit PE32 console executables and a PE32 DLL renamed `.asi`.
- Native Windows tests, CLI simulation smoke, and the launcher Doctor run in CI.

## What the tests do not prove

- That the retail game loads or tolerates the ASI scaffold.
- That any game memory address or hook is correct.
- That two real game instances can see each other's characters.
- That boss, Blade Mode, Zandatsu, QTE, cutscene, and campaign logic synchronize in the retail game.
- That NAT traversal works on arbitrary consumer routers.

## Long-session note

The long-running simulation executes more than 66,000 input steps after mission completion, exercising the 16-bit input sequence wrap in the live session and prediction paths. This is simulated time, not an 18-minute real-time soak test of the retail game.

## Exact final evidence

Final qualification at code commit `54096a495e5ad91b9b721911789fa6d2093613c6` (run https://github.com/jkillagen42-cell/MGRR-Online-CI/actions/runs/51253044352):

- Registered/selected/passed: 34/34/34; failed: 0.
- Checks: 264,579; check failures: 0.
- Linux release: 0.11 s CTest time, 107 ms program elapsed.
- Linux ASan/UBSan: 3.14 s CTest time, 3,054 ms program elapsed.
- Native Windows job: passed the same suite, including the real UDP loopback test.
- Windows CLI sim smoke and launcher Doctor: passed.

Full identifiers and artifacts are in [STATUS.md](STATUS.md) and [project-status.json](project-status.json).
