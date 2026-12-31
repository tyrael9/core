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
The in-process PartyBotEngine workstream is tracked separately from content progression. The Architecture Gate remains OPEN, so combat-feature development is paused while Core/Engine ownership boundaries and lifecycle validation are completed. Current progress is tracked in the [PartyBot Engine roadmap](src/game/PlayerBots/Engine/ROADMAP.md), [architecture contract](src/game/PlayerBots/Engine/ARCHITECTURE.md), and [Core boundary audit](src/game/PlayerBots/Engine/CORE-BOUNDARY-AUDIT.md).

As of 2026-12-31 PT, the active bounded track has shifted from header-only narrowing to source-derived Host-policy ownership (§143), while the full CBA-0 function inventory and Engine-to-Core audit remain open. §142 removes Database/DatabaseEnv.h and <vector> from the Manager header; Trusted [#8420](https://github.com/tyrael9/core/actions/runs/53052501220) passed pure Engine tests, the Core Boundary ratchet and ARM64/Vanilla 5875 production build but skipped the private simulator because fixture-secret preflight was skipped. PR-safe [#8419](https://github.com/tyrael9/core/actions/runs/53052495539) completed public validation, build and the Core-backed simulator. §143 moves duplicate Priest/RangedDamage/Smite-rank-1 candidate eligibility fully into `PriestSmiteDirectDamageAction::IsPossible()`; the owning-Map Host retains live Core and DBC profile validation. Pure tests and the Core Boundary ratchet protect this ownership split; CI pending.

§139 narrows three Manager-internal helpers to private visibility while retaining the public Bot-roster query and existing Session policy/configuration surface. Trusted push [#53033305220](https://github.com/tyrael9/core/actions/runs/53033305220) passed pure Engine tests, the Core Boundary ratchet, report collector, Configure, Linux ARM64 / Vanilla 5875 server/realm build and the Core-backed simulator. The simulator reported `CoreMapLifecycle=1`, `passed=1 exitCode=0`, GDB inferior and wrapper exit 0, aggregate `Runtime PASS`; artifact [#18358976606](https://github.com/tyrael9/core/actions/runs/53033305220/artifacts/18358976606). PR-safe [#53033312237](https://github.com/tyrael9/core/actions/runs/53033312237) passed public tests, the ratchet, report collector, Configure and ARM64/Vanilla 5875 build; the private simulator was skipped by policy. Generic CI Build runs [#53033305245](https://github.com/tyrael9/core/actions/runs/53033305245) and [#53033312159](https://github.com/tyrael9/core/actions/runs/53033312159) were path-filter skipped, not failed.

§140 moves Manager-only lifecycle plumbing to private and simulator-only lifecycle hooks to protected, with named `*ForTest` wrappers. After correcting the stale replacement-Session ratchet anchor for `AddTempBotForTest()`, Trusted [#53035783753](https://github.com/tyrael9/core/actions/runs/53035783753) passed the full ARM64/5875 build and Core-backed simulator; PR-safe [#53035791282](https://github.com/tyrael9/core/actions/runs/53035791282) passed public validation and build, skipping only the private simulator by policy. Generic CI Build runs #8547/#8548 were path-filter skipped, not failed.

§141 removes the concrete `PlayerBotAI.h` dependency from `PlayerBotMgr.h`: Entry construction/destruction and the `PlayerAI*` projection now live in `PlayerBotMgr.cpp`. Trusted #8415 and PR-safe #8416 both passed at their documented scopes; the Trusted simulator reached aggregate Runtime PASS.


§142 localizes `Database/DatabaseEnv.h` and `<vector>` in `PlayerBotMgr.cpp`, removing them from `PlayerBotMgr.h`; the source ratchet protects the implementation-owned include boundary. CI pending.
