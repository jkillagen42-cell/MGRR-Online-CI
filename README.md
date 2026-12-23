# MGRR-Online

**S.M.U.T.T. — Strategic Matrix for Universally Theoretical Technologies**

MGRR-Online is an independent, open-source research and development project aimed at genuine networked cooperative multiplayer for *Metal Gear Rising: Revengeance* (PC).

The target is real internet multiplayer: two players on separate computers, each running a legitimate copy of the game, connected to one another rather than through screen sharing, Parsec, Steam Remote Play, or controller forwarding.

## Scope

This repository contains the technology that can be developed and qualified without the game executable:

- A transport-agnostic, host-authoritative networking foundation.
- A bounded, versioned wire protocol with reliability, ordering, fragmentation, authentication, and diagnostics.
- A headless mock game and deterministic multi-instance simulator.
- Automated protocol, fault, security, and simulation tests.
- Windows build and handoff tooling.
- Clearly marked game-integration interfaces and unverified hooks.

Nothing in this repository ships proprietary game code or assets. Game-specific integration remains experimental until verified on a Windows machine with the retail game installed.

## Documentation

Start with [STATUS.md](STATUS.md) and [HANDOVER.md](HANDOVER.md). Research and source provenance are recorded in [RESEARCH.md](RESEARCH.md) and [SOURCES.md](SOURCES.md).

## License

Original MGRR-Online code is licensed under the MIT License. See [LICENSE](LICENSE) and [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
