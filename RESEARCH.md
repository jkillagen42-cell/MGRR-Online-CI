# Research Findings

## Executive conclusion

The only substantial public implementation found is **local/couch co-op**, not networked multiplayer:

- `Jacky720/mgrr-multiplayer` — a couch co-op ASI plugin that spawns extra player entities and overrides inputs.
- `Ru4slan / Frouk / GamingWithPortals` — the Nexus "MGRR 2 Players Mode" mod that publishes the local co-op implementation.
- `Frouk3/mgr-plugin-sdk` — the GPL-3.0 ASI plugin SDK used by that local mod.

No public repository, Nexus mod, Steam discussion link, ModDB entry, or indexed page found in this investigation demonstrated two retail game copies connected over a network. This does not prove none exists privately, on Discord, or in an archived/unindexed place. It does mean there is no verified public online implementation to build on.

## Source verification

### `Jacky720/mgrr-multiplayer`

- URL: https://github.com/Jacky720/mgrr-multiplayer
- Created: 2024-10-31.
- Latest commit inspected: `6ecbfc01a43c15f7037f5d3d8298e4e5dcb9c26a` (2025-11-28), "Fix Raiden damage in DLC".
- Observed repository size: about 18 MB; 8 stars; 0 forks; 12 open issues at query time.
- License: none declared (`license: null` in the GitHub API). Default copyright applies.
- Description: "A couch co-op plugin for Metal Gear Rising: Revengeance".
- README: spawns additional player entities through Frouk's plugin SDK and overrides their inputs for separate controllers. Requires a patched MGR executable/file-limit disabler and the local mod package.
- Source inventory includes `MPPlayer.h`, `spawner.cpp`, `Camera.cpp`, `MGRControls.cpp`, `MGRCustomAI.cpp`, `MGRCustomUI.cpp`, `MGRFunctions.h`, `Injection.cpp`, `dllmain.cpp`, `gui.cpp`, and UI/GameData assets. The file tree contains no network/socket layer.
- Confidence: **high** for public content and local-only scope; **medium** that the repository has no network experiment on another branch; **low** for any private/unindexed modification.

### `Frouk3/mgr-plugin-sdk`

- URL: https://github.com/Frouk3/mgr-plugin-sdk
- License: GPL-3.0 (`LICENSE` verified).
- Created: 2022-12-12; 221 commits observed; last push 2026-11-28.
- Template repository for ASI plugins; exposes events such as `OnTickEvent`, `OnGameStartupEvent`, `OnUpdateEvent`, `OnDeviceReset`, `OnEndScene`, `OnPresent`; provides `shared::base` and memory helpers.
- The README requires running `install.bat`, Visual Studio, and a Release x86 build.
- Confidence: **high** for license, API surface, and installation requirements.

### Nexus Mod 797 — "MGRR 2 Players Mode"

- URL: https://www.nexusmods.com/metalgearrisingrevengeance/mods/797
- Author credits: Ru4slan, Frouk, Space Core, GamingWithPortals.
- Version: 0.5; last updated 23 September 2025; original upload 23 October 2024.
- Requirements: Metal Gear Rising File Limit Disabler.
- Description: two-player local play as Sam, Wolf, Armstrong, boss Sam, and other characters using keyboard or gamepad.
- Permissions: derivative/fork permission requires asking; asset use and donation-point restrictions apply; AI modification/training permission requires asking; fork/parallel versions permission requires asking.
- Confidence: **high** that this is a local co-op mod; **high** for its permissions.

### Other sources

- GitHub repository searches found one MGRR multiplayer repository, one "Metal Gear Rising" multiplayer repository, zero "mgrr online" repositories, and zero "Metal Gear Rising" online repositories at query time.
- Steam discussion "multiplayer mod" (app 235460) discussed desire for multiplayer; it did not provide a working online implementation.
- GameBanana "Jetstream: Rising" is a single-player playable-Sam mod, not a network mod.
- ModDB MGRR downloads/mods searches found tools and single-player mod packs, not an online co-op mod.
- `coopanything.app` describes the same Jacky720 project as local couch co-op.
- Confidence: **medium** for completeness because Discord, private repositories, deleted posts, and unindexed videos were not exhaustively searchable.

## Technical findings from the local co-op source

These are observations from the public source, not code copied into MGRR-Online and not verified against the retail executable by this project.

### Entity and player management

- The game exposes a player class `Pl0000`, a broader `Behavior`/`BehaviorEmBase` hierarchy, an `Entity`/`EntitySystem`, and `PlayerManagerImplement`.
- The local mod stores up to five `MPPlayer` slots and creates player entities through `EntitySystem::createEntity` and `cObjReadManager` load/request/end functions.
- Character spawning depends on object IDs (`eObjID`) for models and submodels, plus a spawn queue and child-object readiness checks.
- Destroying a player is noted in the source as risky. The mod contains comments about a destruction queue and crashes when destroying an unarmed player.
- Confidence: **high** for observed code behavior; **medium** for completeness of entity lifecycle understanding.

### Input and camera

- Input is handled by overriding per-controller control flags and calling player/boss/DG-specific control handlers.
- Camera handling computes a midpoint and maximum distance between local players, then modifies camera position/FOV through game camera functions.
- A camera hook branches between two game function addresses and can be overridden by the mod.
- This local-camera sharing is useful evidence that camera control can be intercepted, but it is not the desired online camera model. Online clients should own their own camera and HUD.
- Confidence: **high** for observed implementation; **low** for direct applicability to a separate-process online client.

### Combat, boss, and special mechanics

The open issue tracker provides direct evidence of game-specific integration hazards:

- Issue #11: simultaneous attacks can crash the game.
- Issue #9: only player 1 could dismember enemies in Blade Mode, preventing Zandatsu healing for other players.
- Issue #15: recoil from parried attacks applied only to player 1.
- Issue #8: PvP homing attacks did not treat players as valid targets; player attacks were not properly blockable.
- Issue #3: recovery items affected all players but healed only Raiden.
- Issue #6: the HUD read all player states and flickered.
- Issue #33: enemy grabs on DLC characters could crash.
- Issue #34: only player 1 was detectable by stealth; Wolf's backstab crashed in Raiden's campaign.
- Issue #35: entity interaction depended on multiple players being in range.
- Issue #22: playable Sundowner still responded to some inputs after AI was disabled.
- Confidence: **high** for the reports; the precise root causes and fixes are **unverified**.

### HUD and UI

- The local mod includes custom UI assets and an ImGui overlay. HUD/player-data handling is a known problem (#6).
- Online clients must not let vanilla HUD code aggregate all player entities. Real-game integration needs a HUD policy and likely per-client suppression/overrides.
- Confidence: **medium**; needs retail-game testing.

### Mission, checkpoints, and cutscenes

- The local mod's update path checks a scenario manager pointer and a customize-menu phase before running co-op logic, showing that scenario/phase state is relevant to safe hook execution.
- The inspected source did not contain a complete camera/mission/cutscene synchronization system; that is expected for local co-op.
- Online mission synchronization, checkpoint restart, scene changes, QTE, and boss finishers remain high-risk, unverified work.
- Confidence: **medium**.

### Memory offsets and version sensitivity

- The local mod uses many hardcoded `shared::base + 0x...` offsets and direct function calls.
- Those offsets belong to the mod's target executable and are not copied into MGRR-Online.
- The repository's README requires a patched executable or file-limit disabler. This confirms version/build sensitivity is real.
- Confidence: **high**.

## Architecture comparison summary

| Architecture | Fit for a closed-source action game | Main tradeoff |
|---|---|---|
| Host-authoritative listen server | Best practical fit | Host must stay online; clients need prediction for responsiveness. |
| Dedicated server | Possible later | Requires separating player/host logic from a running game client. |
| Peer-to-peer distributed authority | Poor fit for combat | Conflicting damage and enemy ownership are hard to resolve safely. |
| Deterministic lockstep | Poor fit | Closed-source physics/animation determinism is not available. |
| Input-only sync | Insufficient | Requires identical deterministic simulation and does not resolve authority. |
| Snapshot interpolation | Chosen for remote entities | Slight remote presentation delay; robust under loss/jitter. |

## Networking library comparison

| Library | License | Strengths | Costs/limitations | Decision |
|---|---|---|---|---|
| ENet | MIT | Mature reliable UDP, small, game-oriented. | Still needs protocol, auth, snapshots, NAT design; external dependency and build integration. | Strong alternative for the Windows adapter; not used in the core. |
| GameNetworkingSockets | BSD-3-Clause | Valve-grade reliability, encryption, P2P/Steam relay options. | Large dependency/build; Steam relay requires Steam integration; more complexity than the cloud foundation needs. | Recommended for a later production transport if Steam networking is acceptable. |
| Asio | Boost Software License | Excellent async socket abstraction. | No reliability, snapshots, auth, or NAT traversal; dependency and async runtime design. | Transport option, not a complete solution. |
| Custom bounded UDP protocol | MIT (this project) | Zero heavy dependencies; deterministic in-memory testing; full control of bounds and failure behavior. | Must validate reliability, security, and interoperability itself; no encryption or TURN. | Selected for M1/M2. |

## NAT and free connectivity verdict

- LAN and direct-IP UDP are implemented and testable without paid services.
- Internet direct-IP works only if the host's UDP port is reachable.
- NAT hole punching can help with cone NAT but is not implemented and cannot guarantee symmetric NAT or carrier-grade NAT.
- A relay is needed for universal connectivity. No free relay is assumed or bundled. A user-hosted relay or a free-tier VM could be added later, but that is a separate deployment dependency, not part of this cloud foundation.

## Evidence-based feasibility verdict

| Statement | Verdict |
|---|---|
| A genuine networked co-op mod for the retail game is theoretically possible. | **Yes.** Public evidence shows extra player entities, input overrides, camera interception, and boss/character control can be injected. |
| The architecture and protocol can be implemented without the game executable. | **Yes, demonstrated.** This repository builds and passes its mock/network qualification. |
| Two independent mock instances can connect, replicate movement/combat, sync enemies, and complete a mission. | **Yes, demonstrated in simulation.** |
| Two independent copies of the retail game have connected and completed a cooperative mission. | **Not demonstrated.** |
| The retail game will spawn remote players and synchronize all combat/boss mechanics correctly. | **Uncertain.** Requires Windows reverse engineering and physical two-PC testing. |
| The current ASI scaffold is ready to provide real-game multiplayer. | **No.** It is a safe no-hook scaffold. |

## Remaining technical uncertainty

Highest-risk areas, in order:

1. Identifying the exact supported game executable(s) and safely identifying the local player and entities.
2. Spawning, placing, animating, and destroying remote player entities without crashes.
3. Resolving input ownership and preventing local input from affecting the wrong character.
4. Enemy AI targeting multiple players, especially stealth and grabs.
5. Damage, block, parry, recoil, dodge, and simultaneous-attack ordering.
6. Camera ownership and HUD separation.
7. Blade Mode, Zandatsu, QTE, scripted finishers, and boss-specific mechanics.
8. Mission/checkpoint/cutscene progression and disconnect recovery.
9. Internet NAT traversal without a paid relay.
10. Memory-safety under real hook conditions.

## Recommended next steps

1. Complete a clean-room Windows game adapter with a supported-version manifest.
2. Verify local player discovery and remote player spawning first, with only movement.
3. Add animation and camera ownership next.
4. Add combat strictly through host-authoritative events.
5. Add mission/boss synchronization after basic two-PC movement is stable.
6. Only then test Blade Mode, Zandatsu, QTE, and full campaign compatibility.

Do not mistake this research for proof that the retail game already works online. It is not.
