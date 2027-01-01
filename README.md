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

The runtime has moved to an Engine-only decision path: `PartyBotAI::UpdateAI()` delegates to `PartyBotEngine` and does not fall through to Legacy policy. The old per-class/role strategy bodies and Legacy/Shadow authority switch have been removed. `PartyBotAI` remains the Core Host adapter; low-level setup/spell utilities and `PlayerBotMgr` command-control hooks remain intentionally available.

`PlayerBot.EngineEnabled` defaults to `0`; there is no Legacy fallback when Engine is disabled or lacks an action. The registered set now includes Follow, Stop Following, Self Resurrection, Group Resurrection, bounded two-stage DPS assist and bounded Tank-role off-tank target acquisition. Both combat policies use select-then-act only after a fresh snapshot confirms the selection; neither is a complete class rotation. Spell priorities, chase/positioning, sustained Tank behavior, full Healer behavior and encounter tactics remain incomplete. Do not enable normal gameplay. Core-backed simulator fixtures explicitly opt in so strategy development can continue without a Legacy runtime path. The remaining Architecture Gate concerns residual Engine/Core Host boundaries, observer and Session/Map lifecycle; Legacy strategy refactoring is out of scope.

§§144–146 are validated by Trusted [#53070069652](https://github.com/tyrael9/core/actions/runs/53070069652) and PR-safe [#53070074692](https://github.com/tyrael9/core/actions/runs/53070074692). §§147–148 are now also Trusted-runtime and PR-safe accepted at HEAD `008f401a`: Trusted [#8467](https://github.com/tyrael9/core/actions/runs/53075817447) passed pure tests, Core Boundary, Configure, full Linux ARM64/Vanilla 5875 build and the Core-backed simulator (`CoreMapLifecycle=1`, `passed=1 exitCode=0`, aggregate `Runtime PASS`); PR-safe [#8468](https://github.com/tyrael9/core/actions/runs/53075822915) passed public validation/build and skipped the private simulator by policy. Their policy-specific combat fixtures are five-Player scenarios, not ZG 20-player raid acceptance. The Engine remains disabled by default and is not yet playable. P8.0a/b plus P8.0c.1–c.7 are source-integrated; c.1–c.7 have passed their documented Trusted/PR-safe acceptance, including c.6 Group-frame transport and c.7 positive same-Map GUID bindings. The owning-Map capture combines Group combat-reference subjects with lifecycle-tracked Creature/GameObject identities re-resolved on the same Map by a dedicated lifecycle observer. The Engine stores only detached values under exact Map lifetime and GUID; capture is bounded and deterministic, with no repeated Map-wide scan. Subject census remains Partial because of grid streaming, pre-registration objects, registry/output caps and missing source-defined Boss/Add/phase completeness semantics. P8.0c.3 captures raw GameObject type/state/LootState/flags/dynamic flags/spawned values without inferring interaction availability. Zul'Gurub alone opts in to authoritative instance lifecycle end evidence; this remains separate from subject completeness. P8.0b Trusted [#8573](https://github.com/tyrael9/core/actions/runs/53081928252) and PR-safe [#8574](https://github.com/tyrael9/core/actions/runs/53081932974) passed. P8.0c.1 Trusted [#8575](https://github.com/tyrael9/core/actions/runs/53088928337) passed tests/build but its independent F62b simulator probe failed; PR-safe [#8576](https://github.com/tyrael9/core/actions/runs/53088933276) passed public validation/build. P8.0c.2's dedicated-observer follow-up passed the Core Boundary ratchet, and its qualified Host sampler fix passed Trusted [#8581](https://github.com/tyrael9/core/actions/runs/53093586551) plus PR-safe [#8582](https://github.com/tyrael9/core/actions/runs/53093590319), including Linux ARM64/Vanilla 5875 builds. P8.0c.3 raw GameObject state capture is accepted by Trusted #8583 (including aggregate Core-backed simulator Runtime PASS) and PR-safe #8584. P8.0c.4's detached Instance encounter-source contract and eight-Boss ZG roster passed Trusted/PR-safe validation. P8.0c.5 owning-Map transport passed Trusted/PR-safe validation, with Trusted aggregate simulator `Runtime PASS`. P8.0c.6 carries per-Map source rosters into the Group frame and redacts inconsistent provider schemas to Unknown. P8.0c.7 adds audited Boss Creature-entry mappings and exact same-Map positive GUID bindings (Unique/Ambiguous/Unknown). Both slices passed Trusted [#53112724408](https://github.com/tyrael9/core/actions/runs/53112724408), including Core-backed simulator aggregate `Runtime PASS`, and PR-safe [#53112729212](https://github.com/tyrael9/core/actions/runs/53112729212), which skipped the private simulator by policy. P8.0c.8 adds positive-only phase evidence for Arlokk/Venoxis/Mar'li from audited transformation Auras; only a Unique same-Map subject with a complete Aura list containing the marker can expose Phase 2. Aura absence or Unknown Aura completeness remains phase Unknown and no action authority is implied; c.8 CI is pending. Script-roster completeness remains independent from the Partial Creature/GameObject census; full Boss strategy is not claimed. Boss/Add phase sources, GameObject interaction state, complete-census semantics, P8.1 hard constraints, mechanic assignments, spatial tactics and Boss strategies remain future work. See the [PartyBot Engine roadmap](src/game/PlayerBots/Engine/ROADMAP.md), [architecture contract](src/game/PlayerBots/Engine/ARCHITECTURE.md), and [Core boundary audit](src/game/PlayerBots/Engine/CORE-BOUNDARY-AUDIT.md).

§139 narrows three Manager-internal helpers to private visibility while retaining the public Bot-roster query and existing Session policy/configuration surface. Trusted push [#53033305220](https://github.com/tyrael9/core/actions/runs/53033305220) passed pure Engine tests, the Core Boundary ratchet, report collector, Configure, Linux ARM64 / Vanilla 5875 server/realm build and the Core-backed simulator. The simulator reported `CoreMapLifecycle=1`, `passed=1 exitCode=0`, GDB inferior and wrapper exit 0, aggregate `Runtime PASS`; artifact [#18358976606](https://github.com/tyrael9/core/actions/runs/53033305220/artifacts/18358976606). PR-safe [#53033312237](https://github.com/tyrael9/core/actions/runs/53033312237) passed public tests, the ratchet, report collector, Configure and ARM64/Vanilla 5875 build; the private simulator was skipped by policy. Generic CI Build runs [#53033305245](https://github.com/tyrael9/core/actions/runs/53033305245) and [#53033312159](https://github.com/tyrael9/core/actions/runs/53033312159) were path-filter skipped, not failed.

§140 moves Manager-only lifecycle plumbing to private and simulator-only lifecycle hooks to protected, with named `*ForTest` wrappers. After correcting the stale replacement-Session ratchet anchor for `AddTempBotForTest()`, Trusted [#53035783753](https://github.com/tyrael9/core/actions/runs/53035783753) passed the full ARM64/5875 build and Core-backed simulator; PR-safe [#53035791282](https://github.com/tyrael9/core/actions/runs/53035791282) passed public validation and build, skipping only the private simulator by policy. Generic CI Build runs #8547/#8548 were path-filter skipped, not failed.

§141 removes the concrete `PlayerBotAI.h` dependency from `PlayerBotMgr.h`: Entry construction/destruction and the `PlayerAI*` projection now live in `PlayerBotMgr.cpp`. Trusted #8415 and PR-safe #8416 both passed at their documented scopes; the Trusted simulator reached aggregate Runtime PASS.


§142 localizes `Database/DatabaseEnv.h` and `<vector>` in `PlayerBotMgr.cpp`, removing them from `PlayerBotMgr.h`; the source ratchet protects the implementation-owned include boundary. Trusted #53070069652 and PR-safe #53070074692 passed the public build/ratchet scope.
