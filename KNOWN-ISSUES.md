# Known Issues and Limitations

## Unresolved failing tests

None in the cloud-qualified foundation suite after the final workflow run. Exact final counts are in [project-status.json](project-status.json). Earlier bring-up failures were fixed:

- Reliable multi-fragment length validation.
- Ordered reorder-buffer capacity.
- Snapshot prefix parsing.
- Host-termination test ordering.

## Critical open issues

1. **Real game integration is not implemented.** `MGRROnline.asi` is a safe scaffold with no game-memory hooks. Installing it alone does not produce online play in the retail game.
2. **Physical two-PC game qualification has not happened.** All multiplayer evidence is from the deterministic mock simulation, native tests, and real UDP loopback, not two retail game copies.
3. **No verified game executable version.** Discovery reports executable path/version/hash, but no memory offset or hook is qualified against a specific executable.
4. **No remote player spawn/destroy in the real game.** Entity lifecycle, model loading, animation, and safe destruction remain Windows work.
5. **No retail combat/mission/boss sync.** Mock synchronization is not proof of game synchronization.

## Design and protocol limitations

- **No encryption.** Traffic is not confidential; a session token is a bearer credential visible on the wire.
- **No MAC on connected packets.** CRC-32 detects corruption, not tampering. An on-path attacker with the token can inject valid-looking state.
- **No host migration.** Host loss ends the session; clients can only reconnect to the same host.
- **No relay/TURN.** Direct UDP, LAN, and manual port forwarding only. Symmetric NAT and carrier-grade NAT can block connections.
- **No UDP hole punching.** Not implemented.
- **No transport-level PMTU discovery.** Packet size is fixed conservatively at 1200 bytes.
- **No voice/chat channel.** Not requested and not implemented.
- **No server browser or session discovery.** Host/join uses a direct address and port. The original prompt mentioned session discovery where practical; it is not implemented.
- **No password rate limiting on authenticated retries.** Wrong-password rejections are immediate; handshake pending entries are bounded, but there is no per-IP exponential backoff.
- **No host migration or dedicated server.** Only listen-server host-authoritative play.
- **Actions during a timeout may be lost.** Reliable endpoint state is reset on reconnect; movement prediction is reset and snapshotted again. Action resend queue across reconnects is not implemented.
- **Snapshot interpolation assumption.** Snapshots use service ticks, not a synchronized wall clock. Presentation runs a fixed delay behind the latest applied snapshot.
- **Tick wrap.** 16-bit input sequence wrap and 16-bit reliable sequence wrap are tested. Snapshot tick wrap at 2^32 is not practically tested.
- **No formal fuzzing harness.** Randomized mutation and stress loops run under ASan/UBSan, but libFuzzer/AFL with continuous corpora is not set up.

## Experimental mechanics

- Blade Mode/time scale is a mock experiment only and is not verified against the game.
- Zandatsu, QTE, scripted finishers, character-specific abilities, cutscenes, and full campaign progression are not synchronized in the mock/real sense.
- PvP is not implemented; the target is cooperative play.

## Windows and operations

- The public CI mirror `MGRR-Online-CI` is used because the private repository's GitHub Actions is blocked by a billing/spending-limit message. Keep the private repository canonical; do not assume private Actions will run without fixing billing.
- GitHub Actions emits Node.js 20 deprecation warnings for the current official action versions on the runner. They do not fail the build.
- The Windows launcher scripts pass PowerShell parser checks, and the launcher Doctor runs on CI without a game installed. They have not been exercised against a real game installation in this cloud session.
- Safe install/uninstall/rollback scripts only manage `MGRROnline.asi` and timestamped backups. They do not modify the game executable, loader, or other mods.
- The ASI scaffold writes only a load line to `%TEMP%\MGRROnline-asi.log`. It has no minidump or unhandled-exception logger.
- No crash logging/minidump tool is implemented for real game hooks. A crash logger should be added before enabling risky hooks.

## Licensing

- `Jacky720/mgrr-multiplayer` has no declared license. Do not copy code or assets from it without permission.
- `Frouk3/mgr-plugin-sdk` is GPL-3.0. A distribution that links SDK code must satisfy GPL-3.0.
- Nexus mod permissions restrict derivative/fork and asset use; permission may be required.
- No game assets are committed.

## False-confidence warnings

- A passing mock simulation does **not** mean the retail game works online.
- A successful Windows compile and native test run does **not** mean `MGRROnline.asi` is loaded by the game.
- A successful UDP loopback test does **not** mean internet NAT traversal works.
- The ASI scaffold being loaded by a game process has not been tested at all.
