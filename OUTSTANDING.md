# Outstanding Work

Everything here requires either a physical Windows machine with the legitimate game, a second computer for the real target, or an owner decision. The cloud foundation is intentionally complete for what can be done without those.

## P0 — First real-game integration

- [ ] Identify and record the supported `METAL GEAR RISING REVENGEANCE.exe` version(s): product version, file size, SHA-256.
- [ ] Implement safe local player discovery behind a capability flag.
- [ ] Implement remote player spawn using verified game entity APIs only.
- [ ] Implement safe remote player destroy with deferred destruction.
- [ ] Replicate remote position, rotation, and yaw.
- [ ] Verify independent cameras and local HUD; suppress vanilla cross-player HUD aggregation if needed.
- [ ] Keep the no-hook scaffold fallback and per-hook disable switches.

## P1 — Movement and animation

- [ ] Map local input to a game input command without controller-index collisions.
- [ ] Synchronize idle/move/attack/dodge/block animation state and key animation events.
- [ ] Test interpolation, prediction reconciliation, and reconnect recovery in the real game.
- [ ] Verify remote player collision/proximity behavior.

## P1 — Combat and enemies

- [ ] Reassign enemy targeting for multiple players, including stealth detection.
- [ ] Test simultaneous attacks (upstream issue #11) on both PCs.
- [ ] Test player damage, block, parry, recoil, dodge, and grab behavior.
- [ ] Test DLC-character grab crash (issue #33).
- [ ] Replicate enemy creation/destruction, health, AI state, and damage events.
- [ ] Ensure clients do not run conflicting enemy AI.

## P2 — Mission and bosses

- [ ] Synchronize mission ID, objectives, checkpoint, loading, cutscene, and scene transition.
- [ ] Test boss phases, ownership, and finishers.
- [ ] Test checkpoint reload/restart with two players.
- [ ] Test mission completion and progression consistency.
- [ ] Test disconnect/resume during a mission and checkpoint transition.

## P2 — Special mechanics

- [ ] Verify cooperative Blade Mode semantics.
- [ ] Verify Zandatsu dismemberment and healing for non-host players (upstream issue #9).
- [ ] Verify QTE and scripted finisher synchronization.
- [ ] Verify character-specific abilities for all supported characters.
- [ ] Decide and document whether time dilation is global, per-player, or unsupported.

## P2 — Distribution and connectivity

- [ ] Add a Windows launcher/package layout that installs the verified adapter and docs together.
- [ ] Validate safe install/remove/rollback against a real game directory.
- [ ] Add UDP hole punching evaluation if it can be done without a paid relay.
- [ ] Decide whether to support a user-hosted relay; no paid service is bundled.
- [ ] Add session discovery/browser only if a free, deployable approach is chosen.
- [ ] Add real-game crash-dump logging with a disable switch.
- [ ] Complete two-PC LAN and internet qualification.
- [ ] Complete a full cooperative campaign test.
- [ ] Prepare a stable release and Windows handoff package.

## Cloud blockers (not code defects)

- No local shell in the FreeMilk chat; CI mirror is used.
- Private repository GitHub Actions is blocked by account billing/spending-limit message.
- CI on the public mirror is free; it cannot execute the retail game.
- No retail game executable or GPU game process in the cloud runner.
- No second physical PC.
- No real internet/NAT path with two retail game instances.

## Next recommended action

Implement one verified real-game hook only: local player discovery. Then add remote player spawn and position replication. Do not start with combat or mission hooks.
