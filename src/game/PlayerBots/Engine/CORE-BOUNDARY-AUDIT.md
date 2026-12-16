# Core Boundary Audit and Decoupling Plan

**Status:** Architecture Gate active. Map/World, Unit damage, item-use and generic point-movement observer migrations passed their measured Trusted runtime boundaries in #5545. Strong Core/Engine runtime identity types are implemented. Spell terminal reporting is source-integrated as a value-only event, and the simulator now consumes the same value contract; the PR ARM64 build passed on code checkpoint `7b5bc80`. The prepare callback still borrows `Player&` / `Spell&` for the legacy deferred transaction; Core Bot trace/deferred fields and PlayerAI policy hooks remain Critical. The corresponding Trusted push runtime is still pending.
**Date:** 2026-12-15 PT  
**Repository / branch:** `tyrael9/core` / `work/partybot-engine-foundation`  
**Pinned vMaNGOS baseline:** `0e3ff01e76d4758e8a7c3108b2717cc785ed56fa`  
**Current code checkpoint:** `7b5bc80a40a1f7c5a42ad0fc71121901d515f3e1`
**Value-only terminal source commit:** `679433f55799fe5c4bd3a0d5f69fc5f674c5ccf7`
**Latest successful full PR build:** [#49730281440](https://github.com/tyrael9/core/actions/runs/49730281440) on code checkpoint `7b5bc80`
**Latest accepted Trusted runtime baseline:** `3aae5bbcd24f886869872cde8ad15782e26acc46` (run #5545); current push Trusted run [#49730275327](https://github.com/tyrael9/core/actions/runs/49730275327) is still in progress.

## 1. Decision

PartyBotEngine is to behave like an in-process, plugin-like policy module: read snapshots, decide, send ordinary Core commands, and consume execution results. It is not to implement a parallel version of the vMaNGOS spell, threat, movement, item or world-update pipelines.

The target boundary is:

- **Engine:** all tactical policy, strategy composition, Group/Raid-wide authority, action selection, reservations and Bot-specific diagnostics.
- **Thin Core bridge:** lifecycle entry points, value copying on the correct thread, GUID resolution, invocation of existing Core APIs, and passive result observation.
- **vMaNGOS Core:** authoritative and unchanged gameplay semantics for validation, cast start/finish, cast time, GCD, cooldown, power/reagents/ammo, Aura interruption, effects, proc, threat, movement and item behavior.

“Plugin-like” is a module-boundary requirement, not a claim that the current server has a dynamic plugin ABI. A small Core integration surface may remain where the current APIs do not expose an essential lifecycle event; that surface must be generic, optional, non-policy, and independently useful to another consumer.

## 2. Binding constraints

The normative rules are in `ARCHITECTURE.md §1A`. The practical review checklist is:

- No `PlayerBots/Engine` include, namespace, registry, policy or simulator dependency in generic Core gameplay files.
- No `m_partyBot*` fields or `PlayerSpellCastAdmissionPolicy` in generic `Spell`, `Player`, `Group`, `Map`, `Unit`, `SpellCaster` or movement classes.
- No Core gameplay branch that changes the ordering or meaning of normal game behavior based on Bot/Engine origin.
- No Bot-specific pre-impact transaction that defers or suppresses the ordinary Core cast lifecycle. Bot casts use the ordinary Core spell path; any necessary safety check belongs in Engine preflight before invoking it.
- Generic Core observers may report values/results, but may not decide whether a Bot action is permitted.
- Group/Raid producer, reducer and arbitration policy remains in the Engine. Core world/map hooks may only hand off immutable values at documented update boundaries.
- Simulator fixtures, script swapping and test-only server-start orchestration must be separated from production `mangosd`.
- No feature track resumes until all Critical/High items are either removed or explicitly replaced by approved generic seams, with full build and Trusted runtime evidence.

## 3. Initial scope inventory

The PR's changed-file inventory contains 23 paths under `src/game` outside `src/game/PlayerBots/`, plus `src/mangosd/Master.cpp`. There are also eight modified PartyBot host files under `src/game/PlayerBots/`, the Engine module and its tests, and CI/tooling files. This is an inventory of touchpoints, not a claim that every item has already been fully reviewed or refactored.

### 3.1 Generic Core / server touchpoints

| Path | Preliminary finding | Priority | Required disposition |
|---|---|---:|---|
| `src/game/AI/PlayerAI.h` | Adds a Bot/Engine-oriented cast-admission/pre-impact callback surface through `PlayerSpellCastAdmissionPolicy`; item-use aggregate callbacks have since been removed into passive Map observers. | Critical | Remove policy-returning admission/pre-impact callbacks from generic AI; keep required cast results as passive generic lifecycle values. |
| `src/game/Group/Group.cpp`, `Group.h` | Adds a generic Group object-lifetime generation (`GetLifetimeGeneration`); no PartyBot naming remains. | Medium | Retain provisionally as a domain-neutral stale-identity fence; verify wrap/exhaustion and lifecycle tests. |
| `src/game/Handlers/SpellHandler.cpp` | Forwards bag/slot/spell-slot metadata into item-use execution for correlation. | Medium | Keep request metadata capture in the bridge; generic packet handler must not know Bot aggregate semantics. |
| `src/game/Maps/Map.cpp`, `Map.h` | Map now emits generic runtime observer callbacks and owns a generic Map lifetime token; the snapshot collector and reservation/partition policy were moved to `PartyBotMapObserver`. | Critical → implementation moved | Keep only the generic lifecycle/frame notifications. Await ARM64 build and Trusted runtime before marking the touchpoint accepted. |
| `src/game/Maps/MapManager.cpp` | World update now brackets generic observer callbacks; roster publication, stale partition expiry, Group/Raid reduction, candidate production and global arbitration moved to `PartyBotMapObserver`. | Critical → implementation moved | Keep only generic before/after frame notifications. Await ARM64 build and Trusted runtime; preserve World-thread authority. |
| `src/game/Movement/MotionMaster.cpp`, `MotionMaster.h` | Source-migrated from `MovePointForEngine` to `MovePointWithObservation` with an independently generated opaque Core request identity. | High → source migrated | Keep point movement semantics identical to `MovePoint`; only the generic request identity and passive terminal notification may cross the Core boundary. Trusted build/runtime acceptance is pending. |
| `src/game/Movement/PointMovementGenerator.cpp`, `PointMovementGenerator.h` | Stores only the opaque Core request identity and reports natural completion/interruption plus final distance through `MapRuntimeObserver`; no Engine fields or PlayerAI-specific result callback remain. | High → source migrated | Keep ActionId/EncounterId, arrival tolerance and assignment interpretation in the PartyBot bridge. Preserve legacy MovementInform behavior; Trusted acceptance is pending. |
| `src/game/Movement/TargetedMovementGenerator.h` | Adds read-only Follow distance/angle accessors. | Low | Retain only if useful as a generic Core API; otherwise move the read into an adapter using existing public facts. |
| `src/game/Objects/Player.cpp`, `Player.h` | Adds AI death callbacks and a now-generic Map binding generation; item-use aggregation has been moved to passive `MapRuntimeObserver` events. | High | Keep lifecycle identity generic and verify the passive item-use observer path under Trusted Core runtime. |
| `src/game/Objects/SpellCaster.cpp`, `SpellCaster.h` | Adds a generic maximum dice-endpoint calculation and changes GCD time anchoring to the owning Map clock. Bot-specific interrupt logging was removed in [06135bc](https://github.com/tyrael9/core/commit/06135bc5a6dd54c5e9b177a04aecfc7b040f818b). | High → partial removal | Retain the upper-bound helper only if it is documented/tested as a generally useful Core calculation. Independently regression-test the Map-clock GCD correction. |
| `src/game/Objects/Unit.cpp` | Damage telemetry now publishes generic `PlayerDamageObservation`; Aura proc result contract was moved to the generic `Spells` layer. No direct Engine/PartyCoordinator dependency remains. | Critical → implementation moved | Verify exact event timing/data parity and optional-observer no-op behavior in Trusted Core runtime; retain Core-owned damage/proc semantics. |
| `src/game/ScriptMgr.cpp`, `ScriptMgr.h` | Adds public script-slot exchange used to replace scripts in isolated simulator fixtures. | High | Keep script substitution in test-only infrastructure; do not expose fixture mutation as production ScriptMgr API. |
| `src/game/Spells/Spell.cpp`, `Spell.h` | Adds extensive Bot action fields, Engine headers/contracts, admission callbacks and deferred effect transaction that changes the ordering of spell launch, GCD, interrupt Aura removal, power/reagents/ammo and impact. | Critical | Remove Bot-specific state and deferred transaction from generic Spell. Use ordinary Core casts and passive lifecycle observation; safety policy stays in Engine preflight. |
| `src/game/World.cpp` | World shutdown still calls PartyBot manager trace flush/delete and detaches optional observers after Map updates stop. | Medium | Consolidate Bot-specific trace flush and observer teardown under a `PlayerBotMgr` shutdown entry point; keep World limited to host lifecycle orchestration. |
| `src/mangosd/Master.cpp` | Adds simulator database validation and a large simulator-only startup/run/shutdown path to the production daemon. | Critical | Move this to a dedicated simulator executable/runner and keep production daemon startup unchanged. |
| `src/game/CMakeLists.txt` | Links Engine and simulator implementation files into the game/server target. | High | Separate production Engine/bridge sources from simulator-only fixtures and runner; ensure fixture code is absent from the production server target. |

### 3.2 PartyBot host files (inside the allowed subsystem, still audited)

The PR also modifies `CombatBotBaseAI.cpp/.h`, `PartyBotAI.cpp/.h`, `PlayerBotAI.cpp/.h` and `PlayerBotMgr.cpp/.h`. These are the existing Bot host/integration layer, not generic Core classes. They remain in scope to ensure that the Engine does not leak policy back into Legacy helpers and that Core bridge responsibilities are narrow. The final architecture should concentrate integration under a dedicated bridge/host API rather than scattering Engine includes across unrelated Core files.

### 3.3 Engine module

The Engine implementation and tests live under `src/game/PlayerBots/Engine/`. Their policy ownership is directionally correct, but the complete module still needs a dependency audit: Engine code should consume value snapshots and audited Core adapters, not bypass the bridge to call unrelated Core internals or make cross-Map pointer assumptions. This audit does not invalidate previously accepted pure or Trusted test evidence; it changes the architecture gate for resuming feature work.

## 4. First-pass findings

The following are already confirmed by the branch diff:

1. **Spell lifecycle remains deeply coupled.** `Spell::prepare()` asks `PlayerAI` for Bot admission policy; `Spell` stores Engine identifiers and target/threat snapshots; Core delays GCD, Aura interruption and resource consumption until a Bot-specific authorization point. This is not passive observation and is outside the target boundary; a migration design is recorded in §4.1.
2. **World/Map update coupling has been moved behind a bridge in source.** `Map` and `MapManager` now expose generic update/lifecycle notifications; `PartyBotMapObserver` performs Map-local snapshot collection and World-thread Group/Raid roster/reducer/producer/arbitration. This preserves the full Group/Raid tactical domain, with Maps remaining observation/execution partitions only. Build and Trusted runtime evidence are still required.
3. **Damage handling no longer knows the Engine in source.** `Unit::DealDamage()` constructs a generic value-only `PlayerDamageObservation` and calls an optional observer; the PartyBot bridge maps it to the Group coordinator. `PlayerAI::OnDamageTaken` remains a separate per-actor callback. Verify damage/mitigation facts and no-observer behavior under Trusted runtime.
4. **The generic AI interface still knows Bot concepts.** `PlayerAI.h` retains policy-returning cast-admission/pre-impact callbacks (Critical). Item-use aggregation callbacks have been removed from generic `PlayerAI` and `Spell`; the passive observer migration is awaiting Trusted production-path acceptance.
5. **Movement correlation is now bridge-owned in source.** Core generates an opaque runtime request identity and emits a generic terminal observation; `PartyBotMapObserver` dispatches the value to `PartyBotAI`, which binds it to ActionId/EncounterId, map lifetime/binding generation and arrival tolerance. The ordinary `MovementInform` path is unchanged; Trusted build/runtime acceptance is pending.
6. **Test fixtures enter production startup.** `Master::Run()` contains simulator-only server startup behavior, and ScriptMgr exposes fixture script replacement. These must be isolated from production daemon code.

## 4.1 Spell and PlayerAI lifecycle redesign (mandatory before feature work resumes)

The current `Spell` implementation is not merely an extra safety check. It creates a Bot-specific alternate cast transaction inside the authoritative Core path:

- `Spell::prepare()` asks the Bot AI for an admission policy and captures Engine action/encounter/target identity.
- `Spell` stores Bot-specific deferred Heal, direct-damage and Crowd-Control context, including Group/Map identity and hostile Threat snapshots.
- The deferred path changes Core ordering: Aura interrupt removal, `OnSpellLaunch()`, GCD, power, reagents and ammunition can be postponed until a Bot authorization callback at impact.
- `Spell::cast()` re-enters Bot policy after target resolution and before effects, then commits or suppresses the Core effects.
- `SpellCaster` and `Spell::cancel()` also inspect Bot action fields for diagnostics/correlation.

This is a second gameplay transaction and must be removed, not generalized or moved wholesale into another Core class.

**The existing Spell observer is now a partially migrated seam, not the final passive boundary:**

- `MapRuntimeObserver::OnPlayerSpellPreparing(Player&, Spell&)` remains a synchronous borrowed-reference callback on the caster's owning Map thread. It is not a cross-thread pointer escape, but it is not a value-only observer contract and remains a required migration.
- `PartyBotMapObserver` still calls `PartyBotAI::OnSpellCastPreparing` and writes ActionId, EncounterId, target GUID and the Engine-action bit into temporary `Spell::m_partyBotTrace*` fields to support the existing deferred-cast transaction. Snapshot consumers use the bridge-owned correlation registry instead of reading those fields.
- `Spell::finish()` now publishes `PlayerSpellTerminalObservation` as value data and is not gated by a Bot trace field. The bridge resolves the `SpellRuntimeId` correlation and then finds the current actor by GUID; no Player/Spell reference crosses this terminal observer seam.

The replacement must reuse the already-existing typed `CoreRuntime::SpellRuntimeId`, publish only immutable scalar/value observations, and keep the Core-Spell-to-Engine-Action association in the PartyBot bridge on the owning Map thread. Core must not store ActionId/EncounterId/Engine target metadata and must not gate a generic finish notification on Bot state.

**Bridge progress — 2026-12-15 PT:**

- `PartyBotMapObserver` owns the scalar `SpellRuntimeId` correlation registry. Snapshot construction reads it instead of `Spell` Bot trace getters; the simulator lifecycle probe also registers/retires correlations through the same registry. Correlation entries contain GUIDs, scalar action metadata and origin Map identity only; the registry does not retain a `Player*` or `Spell*`.
- The 7C.6j regression exposed an important lifecycle edge: `Map::Remove(false)` can detach/re-add a Player while its Core Root SpellEvent remains live. Commit [360880c](https://github.com/tyrael9/core/commit/360880cc5b9fb107971934e69679461ca533572f) now preserves only the exact correlation whose `SpellRuntimeId` remains in a current-spell slot, marks it detached across source-Map retirement, and forwards the eventual terminal after rebind. The existing PartyBotAI/Group authority predecessor-binding fence remains responsible for rejecting it.
- Commit [679433f](https://github.com/tyrael9/core/commit/679433f55799fe5c4bd3a0d5f69fc5f674c5ccf7) replaces the Spell terminal callback with `PlayerSpellTerminalObservation`: Core publishes the typed `SpellRuntimeId`, actor GUID, spell ID, success/interruption and copied target/miss values. It reports non-item Player spell terminals without checking Bot trace state; the bridge looks up its own correlation and resolves the actor from the GUID. A no-subscriber/value-preservation observer regression and a source-level ratchet were added.
- Commit [7b5bc80](https://github.com/tyrael9/core/commit/7b5bc80a40a1f7c5a42ad0fc71121901d515f3e1) extends this generic event with cast timing and target outcome facts (processed/deleted/miss/reflect/critical). `CoreCombatSimulator` now consumes the value event and its own test-scoped `SpellRuntimeId` correlation, rather than borrowing the terminal `Spell` or reading Bot trace/deferred-context fields. The PR ARM64 build passed; its Push Trusted run remains in progress.
- The first Trusted attempt [#49729406256](https://github.com/tyrael9/core/actions/runs/49729406256) failed at compile because `CoreCombatSimulator.cpp` still implemented the old borrowed-reference terminal override. Commit [7b5bc80](https://github.com/tyrael9/core/commit/7b5bc80a40a1f7c5a42ad0fc71121901d515f3e1) migrated that observer and its probes to value observations. The subsequent PR run [#49730281440](https://github.com/tyrael9/core/actions/runs/49730281440) passed pure tests, boundary check, report collector, CMake configure, Linux ARM64/Vanilla 5875 server build and simulator harness syntax. Trusted push [#49730275327](https://github.com/tyrael9/core/actions/runs/49730275327) is still in progress; simulator/runtime acceptance remains pending.
- This remains an intermediate migration: `MapRuntimeObserver::OnPlayerSpellPreparing(Player&, Spell&)` is still borrowed; `PartyBotMapObserver` still writes temporary `Spell::SetPartyBotTraceCorrelation` state for the deferred transaction; Core `Spell` still retains Bot trace/deferred-impact fields; and `Spell::prepare()/cast()` still invoke PlayerAI admission/pre-impact policy. These remain Critical.

**Target replacement:**

1. Engine action adapters perform their complete Possible/Useful checks and resolve GUIDs on the owning Map thread immediately before calling ordinary `Player::CastSpell` / item / attack / movement APIs.
2. Core applies the same prepare, launch, GCD/cooldown, power/reagent/ammo, Aura interruption, target resolution, proc, threat and impact sequence to Bot-originated commands as to ordinary Player commands.
3. If a long-running Bot cast becomes tactically stale (membership/Map/assignment/target/encounter changes), the Bot policy observes the changed value state and may cancel its own cast through the ordinary Core `InterruptSpell` API. Mana/cooldown/cast-start behavior remains ordinary Core behavior; no rollback or deferred commit is introduced.
4. Replace the current borrowed-reference Spell callbacks with a generic, passive, value-only lifecycle observer keyed by the existing typed `CoreRuntime::SpellRuntimeId`; do not create a second parallel cast identity. It may report prepare/start/finish/interruption facts, but must never authorize, deny, defer or reorder gameplay. Keep the Core-Spell-to-Engine-Action mapping in a bridge-owned registry scoped to the owning Map thread; do not put ActionId, EncounterId, Bot target snapshots or Engine pointers in `Spell`.
5. Replace the current F53/F54/H3/H5/F66m deferred-admission tests with ordinary-Core parity tests and passive observer correlation tests. Do not simply delete their coverage: prove prepare failure, successful instant/cast-time casts, delayed impact, interruption, target loss, Group/Map transfer, effects, power/reagents/ammo, GCD/cooldown, Aura/proc/threat and terminal cleanup under the standard Core path.
6. `PlayerAI` must not expose policy-returning spell admission, pre-impact authorization or Engine-specific action callbacks to generic `Spell`, `Player`, or movement classes. Bot-specific correlation/policy belongs in `PlayerBots`; passive observations use generic observer values.

**Non-negotiable parity assertion:** for an identical spell, caster state, target and server state, a Bot-issued ordinary Core cast must enter the same Core code path and have the same gameplay side effects and ordering as an ordinary Player cast. Tests may compare the two paths; they may not make Core behavior conditional on Bot origin.

## 5. Refactoring sequence

### CBA-0 — inventory and architecture gate (in progress)

- [x] Pin the baseline and record the changed Core/server touchpoints.
- [x] Add the normative plugin-like / thin-bridge boundary to architecture and design docs.
- [ ] Review all 24 Core/server paths and record exact keep/move/remove decisions. (The first-pass inventory is complete; Map/MapManager, Unit, identity, item-use and point-movement changes have explicit provisional source dispositions. Remaining high-risk paths include Spell/PlayerAI deferred policy, borrowed-reference Spell lifecycle callbacks and Bot trace fields stored on Spell, ScriptMgr, Master and CMake.)
- [ ] Complete the Engine-to-Core dependency audit, including host/bridge ownership.

### CBA-1 — remove deep gameplay coupling (in progress)

Recommended order:

1. **Terminal half source-integrated:** [679433f](https://github.com/tyrael9/core/commit/679433f55799fe5c4bd3a0d5f69fc5f674c5ccf7) moves finish reporting to value-only `SpellRuntimeId` observations and removes Bot-trace gating; ARM64/Trusted validation is pending. **Remaining:** replace the borrowed `OnPlayerSpellPreparing(Player&, Spell&)` callback, remove Bot trace/deferred fields from `Spell`, and remove `PlayerAI` admission/pre-impact policy as one coherent migration to ordinary Core cast semantics.
2. **Map/World and damage observation migration — accepted at the measured Trusted scope:** `Unit.cpp` publishes generic value-only damage observations; `Map.cpp` / `MapManager.cpp` expose generic lifecycle/frame notifications, while `PartyBotMapObserver` owns Map capture and World-thread Group/Raid coordination. Trusted #5545 reported CoreMapLifecycle=1, live grouped human damage capture and the complete aggregate Runtime PASS. This accepts the tested observer and lifecycle seams only; the whole Core audit remains open.
3. **Item-use observer migration — accepted at the measured Trusted scope:** Bot-specific item-use correlation lives in the PartyBot bridge; generic `MapRuntimeObserver` publishes scalar dispatch/child/mutation facts. Trusted #5545 passed single-/multi-slot aggregation, child correlation, charge mutations, stack-count consumable and item-as-reagent mutation paths. The remaining Core Spell / PlayerAI admission transaction is a separate Critical issue, not part of this acceptance.
4. **Movement observer migration — accepted at the measured Trusted scope:** `MovePointWithObservation` uses a Core-generated opaque request identity; the generic generator publishes terminal facts; the Bot bridge owns ActionId/EncounterId, map/binding fences and arrival tolerance. Trusted #5545 passed the Group snapshot ownership/legacy/idle/restoration checks, stacked movement stop/restart ordering, movement-driven cast interruption and cleanup. Ordinary `MovePoint` / `MovementInform` semantics remain unchanged.
5. `SpellCaster.cpp/.h`, `Group.cpp/.h`, `World.cpp`: remove Bot-specific logging and remaining Bot ownership from shared Core code; keep only proven generic lifetime/clock primitives and lifecycle handoffs.
6. `ScriptMgr`, `Master.cpp`, `CMakeLists.txt`: isolate simulator-only script replacement, startup and fixture sources into a dedicated non-production target/runner.

# Current source and CI checkpoint — 2026-12-15 PT (implementation HEAD 360880c; Trusted fix validation pending)

- The previously accepted Trusted baseline [#5545](https://github.com/tyrael9/core/actions/runs/49708427162) on [3aae5bb](https://github.com/tyrael9/core/commit/3aae5bbcd24f886869872cde8ad15782e26acc46) passed the full Linux ARM64 / Vanilla 5875 build, Core-backed simulator, GDB/timeout cleanup, Test-map matrix, CoreMapLifecycle=1 and aggregate Runtime PASS for the measured Map/World, damage observation, item-use and generic point-movement migrations. It does not accept later Spell lifecycle changes or close the Core audit.
- On [875cdb4](https://github.com/tyrael9/core/commit/875cdb4a05bb5b22fbb66649724c2098520d9b66), Trusted push [#49718784509](https://github.com/tyrael9/core/actions/runs/49718784509) passed pure Engine tests, boundary check, Configure, Linux ARM64 / Vanilla 5875 server+realm build, simulator harness syntax and fixture-secret preflight, but Core-backed simulator failed only the Group/Raid 7C.6j live-Spell-after-rebind assertion (`lateFailedTerminal=0`, `pendingCleared=0`). The other reported Group/Raid fields passed; CoreMapLifecycle=0 caused downstream simulator stages to be skipped.
- [360880c](https://github.com/tyrael9/core/commit/360880cc5b9fb107971934e69679461ca533572f) corrects bridge correlation lifecycle by preserving only still-live spell identities through non-destructive Player detach/rebind and delivering their scalar terminal to the same actor, where old OwnerBindingGeneration is still rejected. PR validation [#49724763289](https://github.com/tyrael9/core/actions/runs/49724763289) passed its Linux ARM64 / Vanilla 5875 build, pure tests and boundary check. Trusted push [#49724755946](https://github.com/tyrael9/core/actions/runs/49724755946) is running; the fix is not Trusted-runtime accepted until 7C.6j, CoreMapLifecycle and aggregate Runtime pass.
- Generic CI Build is skipped by the branch path filter; it is not evidence of a successful build. The dedicated PartyBot Core workflow is authoritative.
- The Spell boundary is still Critical: Core retains Bot trace/deferred state and `Spell::prepare()/cast()` still call PlayerAI admission/pre-impact policy. `MapRuntimeObserver` callbacks still borrow Player/Spell references. Do not resume H3/H5, Tank, DPS, CC registration or Phase 8 feature work.


### CBA-2 — acceptance and regression (partially implemented; runtime acceptance pending)

- [ ] Build the normal server and the separate simulator/test target.
- [ ] Prove ordinary Player casts preserve vanilla prepare/launch/GCD/power/reagent/ammo/Aura/proc/impact ordering.
- [ ] Prove Bot-issued ordinary `CastSpell` requests use that same Core path, with no special deferred branch.
- [ ] Prove movement and item-use adapters observe authoritative Core results without changing ordinary behavior. Movement's generic observer contract has a pure no-subscriber/payload regression; owning-Map movement completion, interruption, transfer and teardown remain Trusted-runtime acceptance items.
- [ ] Prove Group/Raid observations remain value-only, World-thread published, Map-thread collected, and Group/Raid-wide (not per-subgroup planners).
- [ ] Prove all optional bridge hooks are inert when no observer is attached and invoke only on their documented owner thread.
- [x] Add a scoped source-level ratchet for migrated generic Map/Unit/SpellCaster seams and the item-use-specific symbol subset in Spell/PlayerAI (`tools/partybot-core-boundary/check-source.sh`). The broader Spell deferred-cast, PlayerAI admission, Player and Movement paths remain gated.
- [x] Add a source-level ratchet and Core observer regression for the value-only Spell terminal event; keep the preparing callback and deferred transaction explicitly outside the accepted scope.
- [ ] Extend the source-level boundary check to all remaining generic Core gameplay paths as each migration is completed; final acceptance still requires no Engine includes/namespaces or `m_partyBot*` members there.
- [ ] Run pure Engine tests, full ARM64/Vanilla 5875 build, Trusted Core-backed simulator and aggregate Runtime PASS.

### CBA-3 — resume feature tracks (blocked)

H3/H5 Healer, Phase 7A Tank, Phase 7B DPS and Phase 8 encounter feature work remain paused until CBA-0 through CBA-2 are closed and this document records the passing evidence. Existing regression and CI runs may continue only to prevent regressions during decoupling. Do not weaken the current fail-closed spell admission tests merely to make a refactor pass; replace them with ordinary-Core-semantics and lifecycle-observation tests that prove the new boundary.

## 6. Change log

- **2026-12-15 — item-use observer ratchet and simulator compatibility:** the Core-only observer suite now verifies item-use notifications preserve dispatch/child identities and mutation facts, and that notifications are no-op without subscribers. The scoped source guard rejects Bot-specific item-use correlation symbols in generic Spell/PlayerAI APIs. The simulator lifecycle probe uses the generic `Spell::IsCastByItem()` predicate after [69c6d31](https://github.com/tyrael9/core/commit/69c6d31be5d775690de7c2e9f23a7016aecf55e1) removed the old helper; [97d5890](https://github.com/tyrael9/core/commit/97d58901e7d7bb92bf044611d9aa1791e93125a7) fixes the stale call. Full ARM64/Trusted acceptance for this migration is still pending.

- **2026-12-15 — scoped Core-boundary ratchet:** added `tools/partybot-core-boundary/check-source.sh` and wired it into `PartyBot Core build`. The check protects only already-migrated generic Map/Unit/observer/SpellCaster seams; it intentionally does not claim the outstanding Spell/Player/Movement coupling is clean. Current Trusted run [#49639074525](https://github.com/tyrael9/core/actions/runs/49639074525) passed build/pure checks but failed CoreMapLifecycle (`playerHealLos=0`); matching PR run [#49639089765](https://github.com/tyrael9/core/actions/runs/49639089765) skipped the private simulator.

- **2026-12-15 — first dependency-direction slice:** moved the pure Aura proc-result contract from `PlayerBots/Engine` to the generic `Spells` layer. `Unit.cpp` no longer includes an Engine header for Core proc semantics; the same contract regression now includes the generic Core header.

- **2026-12-15 — generic Core identity slice:** removed PartyBot naming from `Group`, `Map` and `Player` lifetime/binding identity fields. The Core now exposes generic `Group::GetLifetimeGeneration()`, `Map::GetLifetimeGeneration()` and `Player::GetMapBindingGeneration()`; Engine and bridge consumers were updated. The underlying values remain opaque lifetime/binding fences, not policy.
- **2026-12-15 — Map/World observation bridge slice:** moved Map-local value collection and World-thread Group/Raid roster publication, reduction, candidate production, arbitration and lifecycle invalidation behind the generic `MapRuntimeObserver` interface. Core `Map` / `MapManager` no longer include Engine headers or execute Engine registries/coordinators. The PartyBot bridge preserves Map-owned reads and World-thread global assignment authority. The standalone observer suite now covers no-subscriber behavior, duplicate registration after slot reuse and observer detach. Trusted Core-runtime acceptance remains pending.
- **2026-12-15 — damage observer bridge slice:** `Unit::DealDamage()` emits generic value-only `PlayerDamageObservation` through the optional Core observer hub. The PartyBot bridge copies scalar facts into `PartyCoordinator` on the same Map thread. `Unit.cpp` no longer imports `PartyCoordinator`; its per-actor `PlayerAI::OnDamageTaken` remains a generic callback. Registration is tied to Bot-manager load and is removed after Map workers stop. A standalone no-subscriber/multi-subscriber/value-preservation regression is included. This slice remains provisional pending Trusted runtime.

- **2026-12-15:** Architecture Gate accepted. Initial inventory found 23 changed `src/game` paths outside `PlayerBots/` plus `src/mangosd/Master.cpp`; the high-risk areas are Spell, PlayerAI, item-use callbacks, movement and simulator startup. Map/World and Unit observer migrations are present in source but still await Trusted runtime acceptance. No gameplay track is resumed by this document update.

- **2026-12-15 — generic movement runner and checkpoint sync:** updated the simulator wrapper to assert the generic Core request-token marker plus the Group snapshot ownership/restoration fields. The previous Trusted push reached simulator `passed=1` and clean GDB/timeout exits but failed only because the wrapper expected the removed Engine-specific marker; new Trusted aggregate evidence is still required.

- **2026-12-15 — strongly typed item-use identity domains:** Core dispatch ID, Core Spell runtime ID, Engine item-use root ID and Engine child ID now use distinct StrongIdentity<Tag> types. The passive bridge is the sole mapping point. Compile-time type-trait assertions reject implicit conversions between numeric and cross-domain identities; new ARM64/Trusted validation is pending.
- **2026-12-15 — strong-identity build follow-up and checkpoint sync:** the first full-build attempt on [ac704414](https://github.com/tyrael9/core/commit/ac70441477dcf9f2f0166c1ce842c45fa8659e9a) exposed a missed explicit Core Spell identity conversion in the GameObject caster constructor. [3c723f0](https://github.com/tyrael9/core/commit/3c723f04bcf596f772c7fa198dcd3c0d96d56af2) fixes that compile error; post-fix Trusted push [#49714663780](https://github.com/tyrael9/core/actions/runs/49714663780) and PR [#49714675507](https://github.com/tyrael9/core/actions/runs/49714675507) remain pending. The roadmap and audit now distinguish the latest implementation head from the last Trusted-accepted head.
- **2026-12-15 — Spell lifecycle seam audit refinement:** confirmed that the existing MapRuntimeObserver Spell callbacks are synchronous but borrow Player/Spell references, while PartyBotMapObserver writes Engine ActionId/EncounterId/target fields back into Spell and PartySnapshotBuilder reads them there. The current finish path is also gated by a Bot trace field. The target is now explicit: reuse CoreRuntime::SpellRuntimeId, publish immutable value observations, and keep identity correlation solely in the owning-Map PartyBot bridge; no second cast identity and no Bot state in Core Spell.

- **2026-12-15 — value-only Spell terminal observation (source-integrated, validation pending):** [679433f](https://github.com/tyrael9/core/commit/679433f55799fe5c4bd3a0d5f69fc5f674c5ccf7) replaces the borrowed `Player&` / `Spell const&` finish callback with `PlayerSpellTerminalObservation` keyed by Core `SpellRuntimeId`; Core emits it for non-item Player spells without Bot-trace gating, and the PartyBot bridge performs its own GUID lookup/correlation. Added no-subscriber and copied-value regression coverage plus a terminal-boundary source ratchet. Follow-up [4bb3df2](https://github.com/tyrael9/core/commit/4bb3df227987704c8dd4363bc9bb1039993a63d9) corrects the ratchet's ERE escaping. Full ARM64/Vanilla 5875 and Trusted Core-backed acceptance remain pending. The preparing callback and deferred cast policy remain Critical.

- **2026-12-15 — simulator terminal migration:** The first Trusted run exposed the remaining `SimulatorSpellLifecycleObserver::OnPlayerSpellFinished(Player&, Spell const&, ...)` override and direct terminal reads from `Spell`. Commit [7b5bc80](https://github.com/tyrael9/core/commit/7b5bc80a40a1f7c5a42ad0fc71121901d515f3e1) migrated the simulator probe contract to `PlayerSpellTerminalObservation` + bridge correlation and copied generic target/timing facts. PR run [#49730281440](https://github.com/tyrael9/core/actions/runs/49730281440) passed the full public ARM64/Vanilla 5875 build and harness syntax. Push Trusted run [#49730275327](https://github.com/tyrael9/core/actions/runs/49730275327) was still running at this documentation checkpoint; do not mark runtime acceptance.
