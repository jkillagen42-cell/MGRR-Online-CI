# Sources

Research queries were run during this chat session. API timestamps and returned metadata are reported as found.

| Source | URL | Revision/date | License | Findings | Confidence |
|---|---|---|---|---|---|
| Jacky720/mgrr-multiplayer | https://github.com/Jacky720/mgrr-multiplayer | Latest inspected commit `6ecbfc01a43c15f7037f5d3d8298e4e5dcb9c26a`, 2025-11-28; created 2024-10-31 | No license (`license: null`) | Couch co-op ASI plugin; spawns extra player entities and overrides inputs; local only; no network files in tree; open issues show game-integration hazards. | High for public contents; medium for completeness of branch history. |
| Jacky720 README | https://raw.githubusercontent.com/Jacky720/mgrr-multiplayer/main/README.md | Main at inspection | Same repository | States local multiplayer through Frouk's SDK and separate controller inputs; Nexus download; requires patched executable/file limit disabler. | High. |
| Jacky720 issues | https://api.github.com/repos/Jacky720/mgrr-multiplayer/issues | Open and closed issues inspected | Same repository | #3 recovery items, #6 HUD flicker, #8 PvP homing/parry, #9 Zandatsu, #11 simultaneous-attack crash, #15 recoil, #22 boss inputs, #33 DLC grab crash, #34 stealth/backstab, #35 interaction. | High for reports; root causes unverified. |
| Frouk3/mgr-plugin-sdk | https://github.com/Frouk3/mgr-plugin-sdk | 221 commits; last push 2026-11-28; created 2022-12-12 | GPL-3.0 (LICENSE verified) | ASI plugin SDK, event subscriptions, `shared::base` memory helpers, Visual Studio x86 Release setup. | High. |
| mgr-plugin-sdk fork | https://github.com/cualquiercosa327/mgr-plugin-sdk | Created 2024-02-06; 4 forks | GPL-3.0 | Appears to be a GPL-3.0 fork/mirror of the same SDK; no new online findings. | Medium. |
| Nexus Mod 797 | https://www.nexusmods.com/metalgearrisingrevengeance/mods/797 | Version 0.5; updated 2025-09-23; uploaded 2024-10-23 | Custom Nexus permissions | Local two-player mode with Sam, Wolf, Sundowner, Armstrong, etc.; requires File Limit Disabler; not a network mod; fork/derivative and AI permissions need asking. | High. |
| Steam discussion "multiplayer mod" | https://steamcommunity.com/app/235460/discussions/0/630802344280264657/ | Accessed during research | Steam community content | Community interest in multiplayer; no working online implementation shown. | Medium. |
| GameBanana Jetstream Rising | https://gamebanana.com/mods/616514 | Accessed during research | Not audited | Single-player playable-Sam mod; not online multiplayer. | Medium. |
| ModDB MGRR pages | https://www.moddb.com/games/metal-gear-rising-revengeance/mods | Accessed during research | Not audited | Tools/mod packs; no online co-op mod found in indexed results. | Medium. |
| coopanything.app MGRR page | https://coopanything.app/games/metal-gear-rising-revengeance/ | Accessed during research | Not audited | Describes Jacky720 project as local couch co-op. | Medium. |
| GitHub API repository searches | https://api.github.com/search/repositories | Queried during this session | API metadata | "mgrr multiplayer": 1 result; "Metal Gear Rising multiplayer": 1; "mgrr online": 0; "Metal Gear Rising online": 0; "mgr plugin sdk": 4 (includes unrelated projects). | Medium; public indexed repos only. |
| Wandbox | https://wandbox.org | Used during bring-up | Service/tool only | GCC 13.2 remote compile/run used to find and fix initial defects. | High for bring-up evidence; final qualification used GitHub Actions. |
| Ultimate ASI Loader | https://github.com/ThirteenAG/Ultimate-ASI-Loader | Referenced by Jacky README; not audited | Not audited | Listed as a way to load `.asi` plugins; not bundled in this repository. | Low; not independently verified. |

## Source inventory of the local co-op repository

Files observed in the inspected tree:

- `MPPlayer.h`, `spawner.cpp`, `Camera.cpp`, `MGRControls.cpp`, `MGRControls.h`
- `MGRCustomAI.cpp`, `MGRCustomAI.h`, `MGRCustomUI.cpp`, `MGRCustomUI.h`
- `MGRFunctions.h`, `Injection.cpp`, `Injection.h`, `dllmain.cpp`, `dllmain.h`, `gui.cpp`, `gui.h`
- `ModelItems.h`, `ini_parser.hpp`, `IniReader.h`
- `MGR 2 player mod GUI.vcxproj` and related project files
- `GameData_additions/` with `.dat` game assets, `rising_multiplayer/` UI assets, and font PNGs
- `imgui/` vendored ImGui source

These files were inspected only. No upstream source or assets are committed in MGRR-Online.

## Evidence caveats

- Web search and GitHub API searches cannot prove the absence of a private, deleted, Discord-hosted, or unindexed online mod.
- The public local co-op source may have branches, pull requests, or releases not fully inspected.
- No statement in this repository about retail game behavior should be treated as verified unless it says it was tested on Windows with the game.
