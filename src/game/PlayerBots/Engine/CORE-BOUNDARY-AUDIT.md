# Core Boundary Audit and Decoupling Plan

**Status:** Architecture Gate active; first-pass inventory complete, source-by-source disposition and refactoring in progress.  
**Date:** 2026-12-15 PT  
**Repository / branch:** `tyrael9/core` / `work/partybot-engine-foundation`  
**Pinned vMaNGOS baseline:** `0e3ff01e76d4758e8a7c3108b2717cc785ed56fa`  
**Audited branch head for this inventory:** `4cd833bb4ff5196d1173ec4989dc02c4b2e9f1b9`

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
| `src/game/Group/Group.cpp`, `Group.h` | Adds a PartyBot-named Group object-lifetime generation. | Medium | Remove Bot naming; prove whether a generic Core object-lifetime token is necessary or keep identity generation in the bridge. |
| `src/game/Handlers/SpellHandler.cpp` | Forwards bag/slot/spell-slot metadata into item-use execution for correlation. | Medium | Keep request metadata capture in the bridge; generic packet handler must not know Bot aggregate semantics. |
| `src/game/Maps/Map.cpp`, `Map.h` | Map directly publishes Engine roster/Heal observations, calls Engine snapshot helpers, retires Engine partitions and releases reservations; owns Bot-named Map/Player generations. | Critical | Reduce to narrow Map lifecycle/frame notifications; move observation collection and all registry/coordinator work into the bridge/Engine. |
| `src/game/Maps/MapManager.cpp` | Core World update directly publishes Group roster, expires Engine partitions, reduces Group observations, builds candidates, arbitrates assignments and retires authorities. | Critical | Move the complete workflow to an Engine-owned World-thread bridge. Core retains only bounded before/after update handoff points. |
| `src/game/Movement/MotionMaster.cpp`, `MotionMaster.h` | Adds `MovePointForEngine`, a Bot-action-specific movement API in a generic movement class. | High | Prefer ordinary `MovePoint` plus a generic optional movement-result observer/correlation token. |
| `src/game/Movement/PointMovementGenerator.cpp`, `PointMovementGenerator.h` | Generic movement generator stores Engine action/encounter IDs and emits Engine-specific typed results. | High | Move correlation/result ownership to a generic movement observer or bridge; no Engine fields in the generic generator. |
| `src/game/Movement/TargetedMovementGenerator.h` | Adds read-only Follow distance/angle accessors. | Low | Retain only if useful as a generic Core API; otherwise move the read into an adapter using existing public facts. |
| `src/game/Objects/Player.cpp`, `Player.h` | Adds AI death callbacks, item-use aggregate callbacks and a PartyBot-named Map binding generation. | High | Make event notification generic and passive; move item-use aggregation and binding identity into the bridge. |
| `src/game/Objects/SpellCaster.cpp`, `SpellCaster.h` | Adds an Engine-facing spell-effect upper-bound helper, Engine-specific interrupt logging, and changes GCD time anchoring to the owning Map clock. | High | Move estimator helper/logging out of generic Core; separately validate and retain the Map-clock correction only as a general Core correctness fix. |
| `src/game/Objects/Unit.cpp` | Core damage path directly records PartyCoordinator events; it also imports an Engine proc-result contract into generic Aura proc handling. | Critical | Move observations to Map/bridge event collection; remove Engine dependency from the Core proc algorithm while preserving exact vanilla charge/trigger semantics. |
| `src/game/ScriptMgr.cpp`, `ScriptMgr.h` | Adds public script-slot exchange used to replace scripts in isolated simulator fixtures. | High | Keep script substitution in test-only infrastructure; do not expose fixture mutation as production ScriptMgr API. |
| `src/game/Spells/Spell.cpp`, `Spell.h` | Adds extensive Bot action fields, Engine headers/contracts, admission callbacks and deferred effect transaction that changes the ordering of spell launch, GCD, interrupt Aura removal, power/reagents/ammo and impact. | Critical | Remove Bot-specific state and deferred transaction from generic Spell. Use ordinary Core casts and passive lifecycle observation; safety policy stays in Engine preflight. |
| `src/game/World.cpp` | World shutdown directly flushes PartyBot encounter traces. | Medium | Route shutdown through the Bot host/lifecycle bridge or a generic shutdown observer, not a Core dependency on trace policy. |
| `src/mangosd/Master.cpp` | Adds simulator database validation and a large simulator-only startup/run/shutdown path to the production daemon. | Critical | Move this to a dedicated simulator executable/runner and keep production daemon startup unchanged. |
| `src/game/CMakeLists.txt` | Links Engine and simulator implementation files into the game/server target. | High | Separate production Engine/bridge sources from simulator-only fixtures and runner; ensure fixture code is absent from the production server target. |

### 3.2 PartyBot host files (inside the allowed subsystem, still audited)

The PR also modifies `CombatBotBaseAI.cpp/.h`, `PartyBotAI.cpp/.h`, `PlayerBotAI.cpp/.h` and `PlayerBotMgr.cpp/.h`. These are the existing Bot host/integration layer, not generic Core classes. They remain in scope to ensure that the Engine does not leak policy back into Legacy helpers and that Core bridge responsibilities are narrow. The final architecture should concentrate integration under a dedicated bridge/host API rather than scattering Engine includes across unrelated Core files.

### 3.3 Engine module

The Engine implementation and tests live under `src/game/PlayerBots/Engine/`. Their policy ownership is directionally correct, but the complete module still needs a dependency audit: Engine code should consume value snapshots and audited Core adapters, not bypass the bridge to call unrelated Core internals or make cross-Map pointer assumptions. This audit does not invalidate previously accepted pure or Trusted test evidence; it changes the architecture gate for resuming feature work.

## 4. First-pass findings

The following are already confirmed by the branch diff:

1. **Spell lifecycle is deeply coupled.** `Spell::prepare()` asks `PlayerAI` for Bot admission policy; `Spell` stores Engine identifiers and target/threat snapshots; Core delays GCD, Aura interruption and resource consumption until a Bot-specific authorization point. This is not passive observation and is outside the target boundary.
2. **World/Map update contains policy orchestration.** `MapManager::Update()` directly executes Group/Raid reducer/producer/arbitration steps, while `Map::Update()` calls Engine snapshot and reservation systems. These workflows belong behind the bridge.
3. **Damage handling knows the Engine.** `Unit::DealDamage()` calls PartyCoordinator, constructs Engine damage events and invokes PlayerAI callbacks. Generic damage application must not own encounter observation policy.
4. **The generic AI interface knows Bot concepts.** `PlayerAI.h` defines Bot-specific cast-admission policy and item-use lifecycle callbacks.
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
- [ ] Review all 24 Core/server paths and record exact keep/move/remove decisions. (The first-pass inventory is complete; detailed disposition remains open.)
- [ ] Complete the Engine-to-Core dependency audit, including host/bridge ownership.

### CBA-1 — remove deep gameplay coupling (in progress)

Recommended order:

1. `Spell.cpp/.h` and `PlayerAI.h`: remove the Bot-specific deferred spell transaction and replace only the necessary result telemetry with a generic passive lifecycle seam. Bot casts must use ordinary Core semantics.
2. `Unit.cpp`: remove direct PartyCoordinator/Engine observation calls and restore Core-owned proc accounting without Engine dependencies.
3. `Map.cpp` / `MapManager.cpp`: move frame capture, Group/Raid reducer/producer/arbitration and partition retirement behind a dedicated bridge; Core keeps only generic, value-only hooks.
4. `Player.cpp/.h`, `Group.cpp/.h`, `World.cpp`: move Bot-specific generations and callbacks into the bridge or make any retained lifetime/event API fully generic.
5. Movement files and `SpellCaster.cpp/.h`: remove Engine-specific commands, state and logging from generic classes; keep only reusable primitives after review.
6. `ScriptMgr`, `Master.cpp`, `CMakeLists.txt`: isolate all simulator-only facilities into a dedicated non-production target/runner.

### CBA-2 — acceptance and regression (not started)

- [ ] Build the normal server and the separate simulator/test target.
- [ ] Prove ordinary Player casts preserve vanilla prepare/launch/GCD/power/reagent/ammo/Aura/proc/impact ordering.
- [ ] Prove Bot-issued ordinary `CastSpell` requests use that same Core path, with no special deferred branch.
- [ ] Prove movement and item-use adapters observe authoritative Core results without changing ordinary behavior.
- [ ] Prove Group/Raid observations remain value-only, World-thread published, Map-thread collected, and Group/Raid-wide (not per-subgroup planners).
- [ ] Prove all optional bridge hooks are inert when no observer is attached and invoke only on their documented owner thread.
- [ ] Add a source-level boundary check: no Engine includes/namespaces or `m_partyBot*` members in generic Core gameplay paths.
- [ ] Run pure Engine tests, full ARM64/Vanilla 5875 build, Trusted Core-backed simulator and aggregate Runtime PASS.

### CBA-3 — resume feature tracks (blocked)

H3/H5 Healer, Phase 7A Tank, Phase 7B DPS and Phase 8 encounter feature work remain paused until CBA-0 through CBA-2 are closed and this document records the passing evidence. Existing regression and CI runs may continue only to prevent regressions during decoupling. Do not weaken the current fail-closed spell admission tests merely to make a refactor pass; replace them with ordinary-Core-semantics and lifecycle-observation tests that prove the new boundary.

## 6. Change log

- **2026-12-15 — first dependency-direction slice:** moved the pure Aura proc-result contract from `PlayerBots/Engine` to the generic `Spells` layer. `Unit.cpp` no longer includes an Engine header for Core proc semantics; the same contract regression now includes the generic Core header. The direct PartyCoordinator damage observation in `Unit.cpp` remains a Critical open item, so this file is not considered cleared.

- **2026-12-15 — generic Core identity slice:** removed PartyBot naming from `Group`, `Map` and `Player` lifetime/binding identity fields. The Core now exposes generic `Group::GetLifetimeGeneration()`, `Map::GetLifetimeGeneration()` and `Player::GetMapBindingGeneration()`; Engine and bridge consumers were updated. The underlying values remain opaque lifetime/binding fences, not policy.
- **2026-12-15 — Map/World observation bridge slice:** moved Map-local value collection and World-thread Group/Raid roster publication, reduction, candidate production, arbitration and lifecycle invalidation behind the generic `MapRuntimeObserver` interface. Core `Map` / `MapManager` no longer include Engine headers or execute Engine registries/coordinators. The PartyBot bridge preserves Map-owned reads and World-thread global assignment authority. The standalone observer suite now covers no-subscriber behavior, duplicate registration after slot reuse and observer detach. Trusted Core-runtime acceptance remains pending.
- **2026-12-15 — damage observer bridge slice:** `Unit::DealDamage()` emits generic value-only `PlayerDamageObservation` through the optional Core observer hub. The PartyBot bridge copies scalar facts into `PartyCoordinator` on the same Map thread. `Unit.cpp` no longer imports `PartyCoordinator`; its per-actor `PlayerAI::OnDamageTaken` remains a generic callback. Registration is tied to Bot-manager load and is removed after Map workers stop. A standalone no-subscriber/multi-subscriber/value-preservation regression is included. This slice remains provisional pending Trusted runtime.

- **2026-12-15:** Architecture Gate accepted. Initial inventory found 23 changed `src/game` paths outside `PlayerBots/` plus `src/mangosd/Master.cpp`; the high-risk areas are Spell, Unit, Map/MapManager, PlayerAI, and simulator startup. No gameplay track is resumed by this document update.
