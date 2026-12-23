# Third-Party Notices

## MGRR-Online original code

MGRR-Online original source is licensed under the MIT License. See `LICENSE`.

No third-party source code, assets, fonts, game data, or binaries are bundled in this repository at the current stage.

## Inspected projects (not bundled)

- **MGRR 2 Players Mode** (Nexus Mods 797) and **Jacky720/mgrr-multiplayer**: inspected for research. The repository declares no license. No code or assets were copied. If future code or assets are reused, permission and attribution must be obtained.
- **Frouk3/mgr-plugin-sdk**: GPL-3.0. Inspected; not linked by the current build. If a future Windows adapter links the SDK, the combined distribution must comply with GPL-3.0 and source-availability obligations.
- **Ultimate ASI Loader**: not bundled. If the user installs it separately, its own license applies.
- **ImGui**: vendored in the inspected local co-op repository, not in MGRR-Online.

## Evaluated networking libraries (not bundled or linked)

- **ENet** — MIT License.
- **GameNetworkingSockets** — BSD-3-Clause License (and its own dependencies).
- **Asio** — Boost Software License 1.0.

No library code is currently linked by `mgrro_core`.

## Development and qualification tools

These tools were used to develop and qualify the project but are not redistributed or linked as part of the runtime:

- CMake.
- GCC and libstdc++.
- MinGW-w64.
- Microsoft Visual Studio / MSVC.
- GitHub Actions on the public read-only mirror.
- Wandbox (GCC 13.2) during bring-up.
- FreeMilk iOS app as the development environment.
- PowerShell and Windows launcher scripts.

## Operating-system APIs

The implementation uses standard operating-system socket and random APIs:

- Windows: Winsock2 (`ws2_32`) and `BCryptGenRandom` (`bcrypt`).
- POSIX: BSD sockets and `/dev/urandom` with a `std::random_device` fallback.

No system library code is vendored.

## Game assets and trademarks

Metal Gear Rising: Revengeance and its characters/assets belong to their respective rights holders. MGRR-Online is an independent fan-made technical project. It does not redistribute game files, models, audio, textures, executables, or DRM components.
