# Combat Synchronization

## Current model

Combat is host-authoritative:

- Clients send edge actions over the reliable ordered channel.
- The host validates sequence numbers and cooldowns, applies damage to enemies and players, and resolves simultaneous or conflicting events in one deterministic order.
- Enemy AI and boss phase changes run only on the host.
- Health, enemy existence, target, animation, and mission state are replicated in snapshots.
- A client never directly writes an enemy's health or an enemy's existence.
- Player death and respawn are host decisions; the client predicts movement only.

## Implemented mock behavior

- Attack and heavy attack apply damage to the nearest enemy in range, subject to cooldowns.
- Damage clamps at zero by destroying the enemy at or below zero health.
- Blocking reduces incoming damage to 20%, with a minimum of 1.
- Dodge grants a short invulnerability window.
- Enemies select the nearest alive player, chase, attack, and retarget after death or disconnect.
- Player death starts a respawn timer; respawn returns the player to its spawn point.
- Initial wave destruction spawns a boss.
- Boss phase changes occur at 66% and 33% health thresholds.
- Boss destruction marks the mission complete.
- Simultaneous attacks from both players are serialized by the host. Concurrent actions from multiple clients are covered by the multi-instance simulation.
- Input held states are unreliable; attack, dodge, Blade Mode, interact, and respawn requests are reliable.

## Why action messages are reliable

An attack is an edge event. Losing the packet must not silently lose damage. Movement is a held state and can tolerate unreliable delivery because the next input supersedes it. Actions carry a monotonic sequence number so reconnection or duplication cannot replay damage twice.

## Observed upstream integration hazards

The local co-op mod's issue tracker documents real-game hazards that a networked adapter must address:

- Simultaneous attacks could crash the game (issue #11).
- Only player 1 could dismember enemies in Blade Mode, making Zandatsu healing impossible for others (issue #9).
- Recoil applied only to player 1 (issue #15).
- PvP homing attacks did not consider players valid targets and player attacks were not properly blockable (issue #8).
- Recovery items affected all players but healed only Raiden (issue #3).
- The HUD read data from all player entities and flickered (issue #6).
- Enemy grabs on DLC characters could crash (issue #33).
- Stealth detected only player 1; Wolf's backstab crashed in Raiden's campaign (issue #34).
- Interaction with doors/enemies depended on more than one player being in range (issue #35).
- Playable boss characters still reacted to some inputs when their AI was disabled (issue #22).

These are evidence about the game and local mod, not verified behavior of this networking layer. The real adapter must test each one on the retail executable.

## Experimental mechanics

Blade Mode currently toggles a replicated per-player flag and applies a global host time scale of 0.25 for two seconds. This is a mock experiment, not a claim about how cooperative Blade Mode should work in the real game. Zandatsu, QTE synchronization, scripted finishers, and character-specific combat logic remain unverified.

## Required real-game verification

1. Confirm local player identity and entity ownership.
2. Confirm remote player spawn/destroy behavior with legitimate game entities.
3. Confirm melee hit detection and damage authority on the host.
4. Confirm enemy targeting across two independently running games.
5. Confirm block, parry, dodge, recoil, and grab behavior for non-host players.
6. Confirm Blade Mode ownership and time dilation policy.
7. Confirm Zandatsu and healing ownership.
8. Confirm QTE/cutscene synchronization and failure recovery.
9. Confirm boss phase and finisher transitions.
10. Confirm HUD, camera, and audio behavior for both clients.
