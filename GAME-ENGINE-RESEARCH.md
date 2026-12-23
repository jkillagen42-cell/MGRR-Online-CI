# Game Engine Research

## Purpose

This document records what can be learned about the retail game's integration surfaces from public local co-op work, without copying code or accepting unverified offsets as facts. No game address from this research is used by the MGRR-Online networking code.

## Observed public integration surfaces

| Surface | Public evidence | Implication for online co-op | Confidence |
|---|---|---|---|
| Player object | `Pl0000` class, `Behavior`/`BehaviorEmBase` hierarchy, `Pl0000::place`, `m_vecTransPos`, `m_vecRotation`, `m_pEntity`. | A remote player must be represented by a real game player/entity; transforms and animation cannot be sent as a raw memory write. | High that these symbols exist in the mod source; game behavior unverified here. |
| Entity system | `Entity`, `EntitySystem::ms_Instance`, `EntitySystem::ObjectInfo`, `EntitySystem::EntityInfo`, `createEntity`, `getEntityInstance`. | Remote spawning/destruction needs lifecycle and deferred-destruction rules. | High for observed API use. |
| Player manager | `PlayerManagerImplement::ms_Instance`, custom weapons, player state. | Local player identity and character selection are game-managed; a network adapter needs a stable local-player discovery method. | Medium. |
| Object loading | `cObjReadManager` load/request/end calls and model/submodel IDs. | Spawning can block or crash if model data is not ready; async readiness must be observed. | High. |
| Input | Per-controller input flags, input unit helpers, `MGRControls.cpp`, `FullHandleAIPlayer`/`FullHandleAIBoss`/`FullHandleDGPlayer`. | Online must separate local input from remote entity control and avoid input affecting the wrong character. | High for local mod; online input injection needs testing. |
| Camera | `cCameraGame::Instance`, camera function address hooks, midpoint/distance camera code. | Online clients should own independent cameras rather than averaging player positions. | High that camera can be intercepted; online policy unverified. |
| Animation | `requestAnimationByMap`, `isAnimationFinished`, `Se_PlayEvent`, behavior helpers. | Animation/event replication needs explicit state/event policy; raw combat animation hooks may lag or desync. | Medium. |
| Combat/damage | `Pl0000`, `Behavior`, custom AI handlers, damage multiplier workaround for DLC characters. | Host-authoritative damage events are safer than independent damage simulation. | Medium; seen in local mod, not verified online. |
| Enemy AI | `BehaviorEmBase`, enemy target selection, boss/custom AI. | Vanilla AI targeting appears single-player-centric; multi-player targeting must be tested and possibly overridden. | Medium-high from issue reports. |
| Boss encounters | Object IDs for boss Sam/Sundowner/Armstrong, boss AI controls, phase-switch hooks. | Boss state and phases must be host-owned; client presentation must not run conflicting AI. | Medium. |
| Scenario/mission | Scenario manager pointer and phase checks in mod update; cutscene/loading/customize phases mentioned. | Mission/checkpoint/cutscene transitions are high-risk and need explicit barriers or host-only progression. | Medium. |
| UI/HUD | Custom ImGui overlay and HUD assets; issue #6 HUD data flicker. | HUD must be per-client or vanilla HUD must be suppressed/overridden. | Medium-high. |
| Save/progression | Not substantially evidenced in inspected source. | Campaign/progression consistency remains unverified. | Low. |

## Player and entity findings

The local co-op mod creates additional player objects rather than merely drawing a second character. It depends on:

- object/model IDs and child part readiness;
- entity queue completion;
- behavior initialization after `place`;
- avoiding destruction of an entity while game systems still reference it.

The source comments note that destruction can crash, especially for unarmed characters, and that a deferred destruction queue was still a TODO. Therefore an online adapter should:

1. Spawn remote players only after the game is in a valid phase.
2. Keep a stable local-authority entity ID separate from game object IDs.
3. Destroy remote players only on the game's update thread and after ownership is released.
4. Treat failure to spawn as a recoverable adapter error, not a network disconnect.

## Input ownership findings

The local mod overrides inputs per controller and calls character-specific control handlers. In an online game:

- The local client owns its own input.
- A client should not simulate another client's input.
- The host applies remote input to authoritative player entities.
- Attacks are edge events and must not be lost; movement is held state and can be superseded.

The existing input path likely needs a clean split between "read local device" and "apply command to a player". Blindly overriding a controller index is insufficient because a remote process does not share the host's controller devices.

## Camera findings

The local co-op camera follows the midpoint between players, which is appropriate for couch co-op but not for two independent screens. For online:

- Each client owns its own camera.
- A client's camera should follow its local player.
- The host camera follows the host player.
- Remote players must not force camera merging.
- Cutscene/QTE cameras are game-owned; the camera adapter needs a clear ownership state.

## Combat findings

The local mod's issue list shows that combat assumptions are deeply tied to single-player player 1:

- Zandatsu dismemberment only worked for player 1.
- Recoil only applied to player 1.
- PvP homing/parry flags were missing.
- Recovery items healed only Raiden.
- Simultaneous attacks could crash the game.
- Enemy grabs on DLC characters could crash.

For networking, the safe design is host-authoritative combat:

- Clients request attack/dodge/block actions.
- The host applies damage and enemy state changes.
- Clients receive resulting state and present it.
- Experimental mechanics must not be enabled by default until verified.

## Enemy and boss behavior

The local co-op code has separate handlers for player characters, bosses, and Dwarf Gekko. Boss characters were made playable through AI overrides, phase switches, and object-ID changes. This proves that boss entities can be driven by an outside controller, but it also shows the depth of game-specific handling required.

For online qualification, enemy AI should run only on the host. A client should not run a second independent enemy AI that fights the same enemies. The client should receive enemy state and events and render them.

Open issue #11 (simultaneous attacks) and #33 (grab crashes) should be treated as mandatory regression cases on physical hardware.

## Special mechanics

The current networking foundation models only an experimental Blade Mode flag and global time scale. The real game likely has per-player, per-camera, and engine-level time semantics involving:

- Player Blade Mode activation.
- Time dilation and engine timestep.
- Zandatsu dismemberment and healing.
- QTE and scripted finishers.
- Boss-specific phase or cinematic state.

No safe online semantics can be claimed until these are tested in two retail instances. The mock semantics are intentionally labeled experimental.

## Offsets and version sensitivity

The public local mod uses hardcoded `shared::base + offset` calls. This is evidence that:

- game function addresses are version-specific;
- an executable patch or file-limit disabler is required in the local setup;
- any production adapter needs a supported-executable manifest and clear failure messages when the version differs.

MGRR-Online does not copy any of those offsets. The `NullGameAdapter` and ASI scaffold are version-independent and touch no game memory.

## Recommended Windows investigation order

1. Identify the exact executable version(s) to support.
2. Discover and validate the local player object safely.
3. Spawn one remote dummy player with a stable visual model.
4. Replicate position/rotation and a single idle/move animation.
5. Test independent cameras on two PCs.
6. Add animation event replication.
7. Add host-authoritative enemy state.
8. Add player attack/damage events and verify simultaneous attacks.
9. Add death/respawn and checkpoint behavior.
10. Add boss phases.
11. Add Blade Mode, Zandatsu, QTE, and scripted finishers.
12. Only then test a full campaign.

Each step should have a feature flag and a crash-safe disable path.
