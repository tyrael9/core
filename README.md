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

As of 2026-12-31 PT, the active bounded track is the Group/Raid source-contract split (§§127–140); §127–130 remain Trusted-runtime and PR-safe accepted at their named scopes. §131 moved Group identity and assignment lifecycle values out of the full roster/Map contract. §132 separated authoritative roster/Map source DTOs and corrected the F66c simulator diagnostic lifetime, but its Trusted [#52993387678](https://github.com/tyrael9/core/actions/runs/52993387678) and PR-safe [#52993394431](https://github.com/tyrael9/core/actions/runs/52993394431) checks both found a missing direct ApplyObservation dependency in the reducer's compile-only stage. §133 puts cursor algorithms in their own focused header, keeps GroupRaidContract.h as a compatibility aggregate, and makes the reducer import the algorithm header directly. Its first Trusted/PR-safe run exposed an unqualified PartyBotEngine::Guid test alias; the next ratchet run also required the compatibility aggregate to retain its direct GroupRaidIdentityTypes.h include. Both fixes are now validated: Trusted [#53012715258](https://github.com/tyrael9/core/actions/runs/53012715258) passed all steps including Core-backed simulator Runtime PASS, and PR-safe [#53012722243](https://github.com/tyrael9/core/actions/runs/53012722243) passed public validation and ARM64/5875 build (private simulator skipped by policy). §§134–136 add the source-checked PlayerAI callback/ownership ledger and ratchets. Trusted [#53014338770](https://github.com/tyrael9/core/actions/runs/53014338770) passed the full public validation/build plus Core-backed simulator aggregate Runtime PASS (artifact [#18349184501](https://github.com/tyrael9/core/actions/runs/53014338770/artifacts/18349184501)); PR-safe [#53014345836](https://github.com/tyrael9/core/actions/runs/53014345836) passed its public validation/build and skipped only the private simulator by policy. The simulator is not a dedicated callback-dispatch fixture; §§134–136 are accepted at source/ratchet/build scope only. §137 narrows GroupRosterRegistry to the focused Group/Raid source-observation algorithm include and adds a standalone compile-only facade test. The first CI attempt caught a missing closing quote in the include, fixed in [#269cab1](https://github.com/tyrael9/core/commit/269cab188d1ef6f328d7f694abbd4897fc05cc6c). PR-safe [#53024156698](https://github.com/tyrael9/core/actions/runs/53024156698) passed the full public test/ratchet/build path; Trusted [#53024144946](https://github.com/tyrael9/core/actions/runs/53024144946) passed the full Core-backed simulator (CoreMapLifecycle=1, passed=1 exitCode=0, GDB inferior/wrapper exit 0, Runtime PASS; artifact [#18354237892](https://github.com/tyrael9/core/actions/runs/53024144946/artifacts/18354237892)). §138 pins Character Enum's account-addressed AsyncPQuery handoff and exact missing-Session early-return branch. Trusted [#53026948068](https://github.com/tyrael9/core/actions/runs/53026948068) passed the Core-backed simulator (CoreMapLifecycle=1, passed=1 exitCode=0, clean GDB/wrapper exits, Runtime PASS); PR-safe [#53026955753](https://github.com/tyrael9/core/actions/runs/53026955753) passed public validation and ARM64/5875 build, skipping only the private simulator by policy.

§139 narrows three Manager-internal helpers to private visibility while retaining the public Bot-roster query and existing Session policy/configuration surface. Trusted push [#53033305220](https://github.com/tyrael9/core/actions/runs/53033305220) passed pure Engine tests, the Core Boundary ratchet, report collector, Configure, Linux ARM64 / Vanilla 5875 server/realm build and the Core-backed simulator. The simulator reported `CoreMapLifecycle=1`, `passed=1 exitCode=0`, GDB inferior and wrapper exit 0, aggregate `Runtime PASS`; artifact [#18358976606](https://github.com/tyrael9/core/actions/runs/53033305220/artifacts/18358976606). PR-safe [#53033312237](https://github.com/tyrael9/core/actions/runs/53033312237) passed public tests, the ratchet, report collector, Configure and ARM64/Vanilla 5875 build; the private simulator was skipped by policy. Generic CI Build runs [#53033305245](https://github.com/tyrael9/core/actions/runs/53033305245) and [#53033312159](https://github.com/tyrael9/core/actions/runs/53033312159) were path-filter skipped, not failed.

§140 moves Manager-only lifecycle plumbing to private and simulator-only lifecycle hooks to protected, with named `*ForTest` wrappers. The first CI run found a stale replacement-Session ratchet anchor for the renamed `AddTempBotForTest()` call; the exact anchor has been corrected, pending rerun.

The generic CI Build workflow was path-filter skipped on the latest preceding source head, not failed. CBA-0 retains the verified 42+1 path baseline; the historical “31” is not a semantic target count. Keep the Architecture Gate OPEN and combat-feature work paused until the remaining function/callback inventory, residual Host-policy ownership review and Engine-to-Core dependency audit are complete.
