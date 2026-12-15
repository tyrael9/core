# Core Boundary Audit and Decoupling Plan

**Status:** Architecture Gate active; first-pass inventory complete; source migration in progress; scoped boundary guard added; full ARM64/Trusted acceptance remains blocked.  
**Date:** 2026-12-15 PT  
**Repository / branch:** `tyrael9/core` / `work/partybot-engine-foundation`  
**Pinned vMaNGOS baseline:** `0e3ff01e76d4758e8a7c3108b2717cc785ed56fa`  
**Audited code head for this checkpoint:** `428a2b11e56df22c6d45d15d5c021fd6987dd28d`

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
| `src/game/AI/PlayerAI.h` | Adds a large Bot/Engine-oriented callback surface, including `PlayerSpellCastAdmissionPolicy`, deferred-impact authorization and item-use callbacks. | Critical | Replace with a small generic, passive lifecycle-observer seam where truly needed; move all permission and policy decisions into Engine. |
| `src/game/Group/Group.cpp`, `Group.h` | Adds a generic Group object-lifetime generation (`GetLifetimeGeneration`); no PartyBot naming remains. | Medium | Retain provisionally as a domain-neutral stale-identity fence; verify wrap/exhaustion and lifecycle tests. |
| `src/game/Handlers/SpellHandler.cpp` | Forwards bag/slot/spell-slot metadata into item-use execution for correlation. | Medium | Keep request metadata capture in the bridge; generic packet handler must not know Bot aggregate semantics. |
| `src/game/Maps/Map.cpp`, `Map.h` | Map now emits generic runtime observer callbacks and owns a generic Map lifetime token; the snapshot collector and reservation/partition policy were moved to `PartyBotMapObserver`. | Critical → implementation moved | Keep only the generic lifecycle/frame notifications. Await ARM64 build and Trusted runtime before marking the touchpoint accepted. |
| `src/game/Maps/MapManager.cpp` | World update now brackets generic observer callbacks; roster publication, stale partition expiry, Group/Raid reduction, candidate production and global arbitration moved to `PartyBotMapObserver`. | Critical → implementation moved | Keep only generic before/after frame notifications. Await ARM64 build and Trusted runtime; preserve World-thread authority. |
| `src/game/Movement/MotionMaster.cpp`, `MotionMaster.h` | Adds `MovePointForEngine`, a Bot-action-specific movement API in a generic movement class. | High | Prefer ordinary `MovePoint` plus a generic optional movement-result observer/correlation token. |
| `src/game/Movement/PointMovementGenerator.cpp`, `PointMovementGenerator.h` | Generic movement generator stores Engine action/encounter IDs and emits Engine-specific typed results. | High | Move correlation/result ownership to a generic movement observer or bridge; no Engine fields in the generic generator. |
| `src/game/Movement/TargetedMovementGenerator.h` | Adds read-only Follow distance/angle accessors. | Low | Retain only if useful as a generic Core API; otherwise move the read into an adapter using existing public facts. |
| `src/game/Objects/Player.cpp`, `Player.h` | Adds AI death callbacks, item-use aggregate callbacks, and a now-generic Map binding generation. Item-use aggregation is still tied directly to `PlayerAI`. | High | Keep lifecycle identity generic; move item-use aggregate callbacks to a passive value observer and keep child/action correlation in the Bot bridge. |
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
4. **The generic AI interface still knows Bot concepts.** `PlayerAI.h` defines policy-returning cast-admission/pre-impact callbacks and item-use aggregation callbacks. These remain Critical/High coupling targets.
5. **Test fixtures enter production startup.** `Master::Run()` contains simulator-only server startup behavior, and ScriptMgr exposes fixture script replacement. These must be isolated from production daemon code.

## 4.1 Spell and PlayerAI lifecycle redesign (mandatory before feature work resumes)

The current `Spell` implementation is not merely an extra safety check. It creates a Bot-specific alternate cast transaction inside the authoritative Core path:

- `Spell::prepare()` asks the Bot AI for an admission policy and captures Engine action/encounter/target identity.
- `Spell` stores Bot-specific deferred Heal, direct-damage and Crowd-Control context, including Group/Map identity and hostile Threat snapshots.
- The deferred path changes Core ordering: Aura interrupt removal, `OnSpellLaunch()`, GCD, power, reagents and ammunition can be postponed until a Bot authorization callback at impact.
- `Spell::cast()` re-enters Bot policy after target resolution and before effects, then commits or suppresses the Core effects.
- `SpellCaster` and `Spell::cancel()` also inspect Bot action fields for diagnostics/correlation.

This is a second gameplay transaction and must be removed, not generalized or moved wholesale into another Core class.

**Target replacement:**

1. Engine action adapters perform their complete Possible/Useful checks and resolve GUIDs on the owning Map thread immediately before calling ordinary `Player::CastSpell` / item / attack / movement APIs.
2. Core applies the same prepare, launch, GCD/cooldown, power/reagent/ammo, Aura interruption, target resolution, proc, threat and impact sequence to Bot-originated commands as to ordinary Player commands.
3. If a long-running Bot cast becomes tactically stale (membership/Map/assignment/target/encounter changes), the Bot policy observes the changed value state and may cancel its own cast through the ordinary Core `InterruptSpell` API. Mana/cooldown/cast-start behavior remains ordinary Core behavior; no rollback or deferred commit is introduced.
4. If asynchronous action-result correlation is required, add a generic, passive Spell lifecycle observer and a generic Core cast-instance identity. An observer may report prepare/start/finish/interruption facts, but must never authorize, deny, defer or reorder gameplay. Keep the Engine action-to-cast mapping in the Bot bridge, scoped to the owning Map thread; do not put ActionId, EncounterId, Bot target snapshots or Engine pointers in `Spell`.
5. Replace the current F53/F54/H3/H5/F66m deferred-admission tests with ordinary-Core parity tests and passive observer correlation tests. Do not simply delete their coverage: prove prepare failure, successful instant/cast-time casts, delayed impact, interruption, target loss, Group/Map transfer, effects, power/reagents/ammo, GCD/cooldown, Aura/proc/threat and terminal cleanup under the standard Core path.
6. `PlayerAI` must not expose policy-returning spell admission, pre-impact authorization or Engine-specific action callbacks to generic `Spell`, `Player`, or movement classes. Bot-specific correlation/policy belongs in `PlayerBots`; passive observations use generic observer values.

**Non-negotiable parity assertion:** for an identical spell, caster state, target and server state, a Bot-issued ordinary Core cast must enter the same Core code path and have the same gameplay side effects and ordering as an ordinary Player cast. Tests may compare the two paths; they may not make Core behavior conditional on Bot origin.

## 5. Refactoring sequence

### CBA-0 — inventory and architecture gate (in progress)

- [x] Pin the baseline and record the changed Core/server touchpoints.
- [x] Add the normative plugin-like / thin-bridge boundary to architecture and design docs.
- [ ] Review all 24 Core/server paths and record exact keep/move/remove decisions. (The first-pass inventory is complete; Map/MapManager, Unit and identity changes now have explicit provisional dispositions; remaining high-risk paths are Spell/PlayerAI, Player/ItemUse, Movement, ScriptMgr, Master and CMake.)
- [ ] Complete the Engine-to-Core dependency audit, including host/bridge ownership.

### CBA-1 — remove deep gameplay coupling (in progress)

Recommended order:

1. `Spell.cpp/.h` and `PlayerAI.h`: remove the Bot-specific deferred spell transaction and replace only the necessary result telemetry with a generic passive lifecycle seam. Bot casts must use ordinary Core semantics.
2. **Verify the source-migrated observation seams:** `Unit.cpp` now publishes generic value-only damage observations; `Map.cpp` / `MapManager.cpp` now expose generic lifecycle/frame notifications, while `PartyBotMapObserver` owns Map capture and World-thread Group/Raid coordination. Preserve exact event timing, data parity, owner-thread guarantees and no-observer behavior; do not mark these slices accepted until Trusted runtime passes.
3. `Player.cpp/.h` and `PlayerAI.h`: remove Bot-specific item-use aggregation and policy-returning callbacks from the generic AI interface. Keep identity and lifecycle notifications only as generic passive seams; move item-use child/action aggregation into the PlayerBots adapter.
4. Movement files: replace `MovePointForEngine`, Engine action/encounter fields in `PointMovementGenerator`, and the `PlayerAI::OnPointMovementResult` channel with a generic request token/result observer. Keep ActionId/EncounterId correlation entirely in the Bot bridge; preserve legacy MovementInform semantics.
5. `SpellCaster.cpp/.h`, `Group.cpp/.h`, `World.cpp`: remove Bot-specific logging and remaining Bot ownership from shared Core code; keep only proven generic lifetime/clock primitives and lifecycle handoffs.
6. `ScriptMgr`, `Master.cpp`, `CMakeLists.txt`: isolate simulator-only script replacement, startup and fixture sources into a dedicated non-production target/runner.

### Current source and CI checkpoint — 2026-12-15 12:24 PT

- The current code head audited here is [428a2b1](https://github.com/tyrael9/core/commit/428a2b11e56df22c6d45d15d5c021fd6987dd28d). It replaces the remaining Map::GetPartyBotPartitionGeneration() use in the simulator with generic Map::GetLifetimeGeneration(). [c22ff86](https://github.com/tyrael9/core/commit/c22ff86082d8ee751397ce8dd7d02406e621443d) similarly updates simulator lifecycle accessors to generic Map/Player/Group identity APIs.
- Spell lifecycle notification routing has been moved in source: [609a47e](https://github.com/tyrael9/core/commit/609a47efdf4f1faa82a2243ce949fd15ca4861b4) calls the PartyBot host from PartyBotMapObserver via MapRuntimeObserver; [71355d5](https://github.com/tyrael9/core/commit/71355d5130341993f6919ad4d65fe8cc24d9d155) moves simulator probes to its observer adapter. This is not completion of the Spell decoupling. Spell.h/.cpp still contain Bot trace/item-use/deferred-effect fields, Engine-specific impact-context data and the Heal/DPS/CC alternate transaction; Spell::prepare()/cast() still call policy-returning PlayerAI admission/pre-impact hooks. These remain Critical and CBA-1.1 is **not complete**.
- A scoped source guard was added at `tools/partybot-core-boundary/check-source.sh` in [dd7c3e4](https://github.com/tyrael9/core/commit/dd7c3e454ba9fa481fa5356e2c31bc79a3a7c537), with CI wiring in [419ac27](https://github.com/tyrael9/core/commit/419ac277556b1244d9a6e3bc265035fc3a95039d). It checks only already-migrated generic Map/MapManager, MapRuntimeObserver, Unit/PlayerDamageObserver and SpellCaster files. It deliberately excludes Spell, Player/PlayerAI, Movement, Group, World, ScriptMgr and Master; this is a ratchet for clean seams, not a full Core boundary pass. The new boundary-check step was exercised and passed in PR-safe run [#49645129106](https://github.com/tyrael9/core/actions/runs/49645129106) at [419ac27](https://github.com/tyrael9/core/commit/419ac277556b1244d9a6e3bc265035fc3a95039d). The subsequent doc-only CI runs [#49645281562](https://github.com/tyrael9/core/actions/runs/49645281562) / [#49645289509](https://github.com/tyrael9/core/actions/runs/49645289509) failed before compilation because `git diff --check` caught trailing whitespace in the newly written Roadmap opening line; that whitespace is removed in the current revision.
- Trusted push CI [#49639074525](https://github.com/tyrael9/core/actions/runs/49639074525) on [428a2b1](https://github.com/tyrael9/core/commit/428a2b11e56df22c6d45d15d5c021fd6987dd28d): pure Engine tests, report collector, Configure and Linux ARM64/Vanilla 5875 server+realm build all passed; the Core-backed simulator failed at CoreMapLifecycle with combat=0 and the stage matrix reporting playerHealLos=0. Later simulator stages were skipped, aggregate Runtime did not pass, and this head is **not Trusted-runtime accepted**. The failing assertion's underlying cause is not yet established; do not treat this as a known consequence of the observer refactor.
- Matching PR-safe CI [#49639089765](https://github.com/tyrael9/core/actions/runs/49639089765) passed the public ARM64 build and pure validation, but its private-fixture secret check and Core-backed simulator were skipped by policy. It is useful public validation, not a replacement for the failed Trusted run. The post-guard PR run [#49645129106](https://github.com/tyrael9/core/actions/runs/49645129106) also passed the public ARM64 job, including the new scoped boundary check.
- The generic Map/World and Unit damage observer source migrations remain **source-migrated / runtime-pending**, not accepted. The next critical code change remains removal of the Spell/PlayerAI alternate cast transaction, with ordinary-Core parity and passive lifecycle tests replacing—not deleting—the existing safety coverage. Keep H3/H5, Tank, DPS, CC registration and Phase 8 feature work paused.

### CBA-2 — acceptance and regression (not started)

- [ ] Build the normal server and the separate simulator/test target.
- [ ] Prove ordinary Player casts preserve vanilla prepare/launch/GCD/power/reagent/ammo/Aura/proc/impact ordering.
- [ ] Prove Bot-issued ordinary `CastSpell` requests use that same Core path, with no special deferred branch.
- [ ] Prove movement and item-use adapters observe authoritative Core results without changing ordinary behavior.
- [ ] Prove Group/Raid observations remain value-only, World-thread published, Map-thread collected, and Group/Raid-wide (not per-subgroup planners).
- [ ] Prove all optional bridge hooks are inert when no observer is attached and invoke only on their documented owner thread.
- [x] Add a scoped source-level ratchet for already-migrated generic Map/Unit/SpellCaster observer seams (`tools/partybot-core-boundary/check-source.sh`). This does not include the still-coupled Spell/Player/PlayerAI/Movement paths.
- [ ] Extend the source-level boundary check to all remaining generic Core gameplay paths as each migration is completed; final acceptance still requires no Engine includes/namespaces or `m_partyBot*` members there.
- [ ] Run pure Engine tests, full ARM64/Vanilla 5875 build, Trusted Core-backed simulator and aggregate Runtime PASS.

### CBA-3 — resume feature tracks (blocked)

H3/H5 Healer, Phase 7A Tank, Phase 7B DPS and Phase 8 encounter feature work remain paused until CBA-0 through CBA-2 are closed and this document records the passing evidence. Existing regression and CI runs may continue only to prevent regressions during decoupling. Do not weaken the current fail-closed spell admission tests merely to make a refactor pass; replace them with ordinary-Core-semantics and lifecycle-observation tests that prove the new boundary.

## 6. Change log

- **2026-12-15 — scoped Core-boundary ratchet:** added `tools/partybot-core-boundary/check-source.sh` and wired it into `PartyBot Core build`. The check protects only already-migrated generic Map/Unit/observer/SpellCaster seams; it intentionally does not claim the outstanding Spell/Player/Movement coupling is clean. Current Trusted run [#49639074525](https://github.com/tyrael9/core/actions/runs/49639074525) passed build/pure checks but failed CoreMapLifecycle (`playerHealLos=0`); matching PR run [#49639089765](https://github.com/tyrael9/core/actions/runs/49639089765) skipped the private simulator.

- **2026-12-15 — first dependency-direction slice:** moved the pure Aura proc-result contract from `PlayerBots/Engine` to the generic `Spells` layer. `Unit.cpp` no longer includes an Engine header for Core proc semantics; the same contract regression now includes the generic Core header.

- **2026-12-15 — generic Core identity slice:** removed PartyBot naming from `Group`, `Map` and `Player` lifetime/binding identity fields. The Core now exposes generic `Group::GetLifetimeGeneration()`, `Map::GetLifetimeGeneration()` and `Player::GetMapBindingGeneration()`; Engine and bridge consumers were updated. The underlying values remain opaque lifetime/binding fences, not policy.
- **2026-12-15 — Map/World observation bridge slice:** moved Map-local value collection and World-thread Group/Raid roster publication, reduction, candidate production, arbitration and lifecycle invalidation behind the generic `MapRuntimeObserver` interface. Core `Map` / `MapManager` no longer include Engine headers or execute Engine registries/coordinators. The PartyBot bridge preserves Map-owned reads and World-thread global assignment authority. The standalone observer suite now covers no-subscriber behavior, duplicate registration after slot reuse and observer detach. Trusted Core-runtime acceptance remains pending.
- **2026-12-15 — damage observer bridge slice:** `Unit::DealDamage()` emits generic value-only `PlayerDamageObservation` through the optional Core observer hub. The PartyBot bridge copies scalar facts into `PartyCoordinator` on the same Map thread. `Unit.cpp` no longer imports `PartyCoordinator`; its per-actor `PlayerAI::OnDamageTaken` remains a generic callback. Registration is tied to Bot-manager load and is removed after Map workers stop. A standalone no-subscriber/multi-subscriber/value-preservation regression is included. This slice remains provisional pending Trusted runtime.

- **2026-12-15:** Architecture Gate accepted. Initial inventory found 23 changed `src/game` paths outside `PlayerBots/` plus `src/mangosd/Master.cpp`; the high-risk areas are Spell, PlayerAI, item-use callbacks, movement and simulator startup. Map/World and Unit observer migrations are present in source but still await Trusted runtime acceptance. No gameplay track is resumed by this document update.
