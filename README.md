[![CI Build](https://github.com/vmangos/core/actions/workflows/ci-build.yaml/badge.svg)](https://github.com/vmangos/core/actions/workflows/ci-build.yaml)


# Progressive Vanilla
This project is an independent continuation of the Elysium / LightsHope codebases, focused on delivering the most complete and accurate content progression system possible, including support for the patch appropriate game clients.

### Currently supported builds
- 1.12.1.5875+
- 1.11.2.5464
- 1.10.2.5302
- 1.9.4.5086
- 1.8.4.4878
- 1.7.1.4695
- 1.6.1.4544
- 1.5.1.4449
<!--- 1.4.2.4375
- 1.3.1.4297
- 1.2.4.4222-->

### Project guidelines
- Accuracy: The point of an emulator is to recreate the functionality of that which it is emulating as closely as possible. Therefore any custom behaviour should be behind a config option and off by default.
- DB Scripting: Content should be separate from the core itself, so hardcoding scripts should be avoided where possible. When database scripting functionality is insufficient, we simply expand it.
- Full progression: The ultimate goal of this project is to have complete progression starting from patch 1.2 through 1.12. This means every piece of data must be marked with the patch in which it was added or changed to it's current state.
- Tools are great: Content creation should not require programming knowledge. We hope to eventually provide tools that allow for user-friendly editing of database scripts and content, with all data presented in human-readable form.

### Downloads
- [![Development Release](https://github.com/vmangos/core/actions/workflows/development-release.yaml/badge.svg)](https://github.com/vmangos/core/releases/tag/latest) Latest development build (Linux, macOS, and Windows)
- [![Development Database Dump](https://github.com/vmangos/core/actions/workflows/development-db-dump.yaml/badge.svg)](https://github.com/vmangos/core/releases/tag/db_latest) Latest MySQL 5.6 development database snapshot; no updates required

### Useful Links
- [Wiki](https://github.com/vmangos/wiki)
- [Discord](https://discord.gg/x9a2jt7)
- [Script Editor](https://github.com/brotalnia/scripteditor)
- [Script Converter](https://github.com/vmangos/ScriptConverter)

### PartyBot Engine development
The in-process PartyBotEngine workstream is tracked separately from content progression. The Architecture Gate remains open, so combat feature work is paused while Core/Engine ownership boundaries and lifecycle validation are completed. Current progress is tracked in the [PartyBot Engine roadmap](src/game/PlayerBots/Engine/ROADMAP.md), [architecture contract](src/game/PlayerBots/Engine/ARCHITECTURE.md), and [Core boundary audit](src/game/PlayerBots/Engine/CORE-BOUNDARY-AUDIT.md). Current bounded focus: project-wide §110 adds a source-derived CBA-0 ledger slice for CharacterHandler's account-addressed async login handoff, LoginPlayer queue acceptance, neutral Session save policy and Player::LoadFromDB account authorization; the final source ratchet is integrated and CI is pending. §109 moved the implementation-only AI/PlayerAI.h dependency out of PartyBotAI.h; Trusted #52796648072 and PR-safe #52796657449 passed. §108 localized the complete Group.h dependency (Trusted #52788603474 / PR-safe #52788614658), and §107 localized ObjectAccessor.h (Trusted #52784487192 / PR-safe #52784497843). Continue the remaining current-tree function/callback inventory, residual Host-policy ownership review and Engine-to-Core dependency audit. CBA-0 uses the verified 42+1 path baseline; the historical “31” is not a semantic target count. The Architecture Gate remains OPEN and combat feature tracks stay paused.
