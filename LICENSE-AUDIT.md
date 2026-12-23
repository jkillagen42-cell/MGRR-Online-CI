# License Audit

## MGRR-Online original code

- License: MIT (root `LICENSE`).
- Applies to all original source under `include/`, `src/`, `tests/`, `tools/`, and documentation unless otherwise stated.
- No proprietary game assets or executables are committed.
- No upstream source code was copied into this repository.
- No third-party library is vendored or linked by the core except operating-system socket and random APIs.

## Upstream sources

| Project | URL | Observed license | Obligations / restrictions | How MGRR-Online uses it |
|---|---|---|---|---|
| Frouk3/mgr-plugin-sdk | https://github.com/Frouk3/mgr-plugin-sdk | GPL-3.0 | If a distributed plugin links or incorporates SDK code, the combined work must satisfy GPL-3.0: source availability, license notices, no additional restrictions. | Inspected for architecture and API knowledge only. Current core and ASI scaffold do not link SDK code. Future SDK-linked adapter must be GPL-3.0-compatible. |
| `cualquiercosa327/mgr-plugin-sdk` | https://github.com/cualquiercosa327/mgr-plugin-sdk | GPL-3.0 | Same GPL-3.0 obligations if used. | Not used. |
| Jacky720/mgrr-multiplayer | https://github.com/Jacky720/mgrr-multiplayer | No license declared (GitHub API `license: null`) | Default copyright: all rights reserved. Do not copy code, assets, or non-trivial expression without permission. | Inspected only; clean-room concepts and observations recorded in RESEARCH.md. |
| Nexus "MGRR 2 Players Mode" | https://www.nexusmods.com/metalgearrisingrevengeance/mods/797 | Custom Nexus mod permissions | Derivative/fork permission requires asking; asset use restrictions; donation-point restrictions; AI modification/training requires asking; don't redistribute assets without permission. | Not used. No assets copied. |
| MGRR game itself | Commercial game | Proprietary | No game files, executables, data archives, models, audio, or textures committed. | Not redistributed. User must own a legitimate copy. |
| Ultimate ASI Loader | https://github.com/ThirteenAG/Ultimate-ASI-Loader | Not audited | User installs it separately. | Not bundled. Mentioned only as an existing loader option. |
| ENet / GameNetworkingSockets / Asio | Public projects | MIT / BSD-3-Clause / Boost Software License respectively | License differs per project; not bundled. | Evaluated only; not linked. |

## Clean-room statement

MGRR-Online's protocol, session, reliability, snapshot, simulator, tests, CLI, and Windows scaffold were written independently. Public local co-op code was read to understand the game's integration surface, but no source code, offsets, assets, or copied functions from the unlicensed Jacky720 repository are present in MGRR-Online.

## Future adapter guidance

- If the future Windows adapter links Frouk's GPL-3.0 SDK, distribute the adapter and its corresponding source under GPL-3.0 and preserve all notices.
- If the adapter is written without the SDK, it may remain MIT, but any code copied from the unlicensed local mod still requires permission from its author.
- Do not add Nexus assets unless permission allows the intended distribution and any donation-point/AI terms are acceptable.
- Add `THIRD-PARTY-NOTICES.md` entries before shipping any new dependency.
- Keep a per-file copyright header only if a file incorporates third-party code. Current original files rely on root LICENSE.

## Audit confidence

- License of Frouk3/mgr-plugin-sdk: **high** (LICENSE file fetched and SPDX identified as GPL-3.0).
- License of Jacky720/mgrr-multiplayer: **high** that no license is declared in the repository metadata; **medium** whether the author intends a different license outside GitHub.
- Nexus permissions: **high** for the text displayed on the mod page at inspection.
- Absence of copied upstream code in this repository: **high** by authorship; all files were created in this session without copying the inspected source.
