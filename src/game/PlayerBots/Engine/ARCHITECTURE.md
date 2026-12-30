# PartyBotEngine architecture

## 1. Goal and design authority

Build a complete, independent, raid-wide cooperative AI for the deployed Vanilla 1.12.1 (client build 5875) vMaNGOS Core. The tactical domain is the entire Core Group: a five-member party and a 20-/40-player raid use the same model at different roster sizes. Human Players and Bots are participants in one shared model. Each Bot executes locally, but no Bot or subgroup plans independently.

The goal is not to incrementally patch or rename existing class rotations. PartyBotEngine is the sole decision authority for every Bot decision it owns and composes generic, class, role, Group/Raid and encounter strategies into one decision loop.


## 1A. Normative Core boundary — plugin-like Engine, thin adapter

PartyBotEngine is an in-process, plugin-like policy module. “Plugin-like” describes the dependency and responsibility boundary; it does not claim that the current vMaNGOS server provides a dynamically loadable plugin ABI. The Engine consumes value-only observations and issues commands through a narrow Core adapter on the owning Map thread. The Core remains authoritative for game rules and executes those commands with its ordinary Player/Unit/Spell/Movement semantics.

The following are architectural constraints, not optional cleanup preferences:

1. **Policy stays in PartyBotEngine.** Class, role, healing, tanking, DPS, threat, target ownership, Group/Raid assignment, encounter and action-selection decisions belong under `PlayerBots/Engine`. Generic Core classes must not call Engine policy, coordinators, registries, assignment authorities or simulator code.
2. **Core executes ordinary commands.** Bot actions should call existing Core APIs (for example `Player::CastSpell`, `Player::Attack`, `MotionMaster` and item-use APIs) through audited adapters. Core applies its normal validation, cast time, GCD, cooldown, power, Aura, proc, threat, movement and item semantics. A Bot-originated action must not cause a special reordering, deferral or bypass of those semantics.
3. **No Bot-specific branches in generic gameplay paths.** Do not add `m_partyBot*` state, `PartyBotEngine` includes/namespaces, Bot-specific enums, or checks such as “if Engine action” to generic `Spell`, `Unit`, `Player`, `Group`, `Map`, `SpellCaster`, `MotionMaster`, `World` or other shared Core code. Generic Session cleanup must likewise depend on neutral `SessionOwnedAIContext` presence/capabilities, not branch on whether the context identifies itself as a Bot.
4. **Only narrow, domain-neutral Core seams may remain.** Where existing APIs cannot expose a required lifecycle fact, add the smallest reusable observer/command seam. It must be optional, default to no-op, carry generic Core values/identity rather than PartyBot types, and must not make tactical decisions or alter ordinary gameplay behavior. Prefer one documented bridge boundary over scattered hooks. Point movement follows this pattern: Core generates an opaque movement-request identity and reports a value-only `PointMovementFinishedObservation` containing mover GUID, Map ID, instance ID, Map lifetime generation, point ID, natural-completion flag and final distance. The dedicated PartyBotPointMovementObserver (separate from Map lifecycle observation) resolves the mover by GUID on the owning Map thread and revalidates the original Map identity/lifetime; the Host movement bridge alone maps the opaque request identity to Engine ActionId/EncounterId and applies its arrival tolerance; no borrowed `Unit*` crosses the generic observer API. The F39b simulator fixture additionally checks the legacy `MotionMaster::MovementExpired(true)` stack-reset path: the top correlated request is Interrupted, the exact underlying Point generator is reset/re-exposed, and its non-arrival terminal is Failed rather than Reached. This is a runtime contract test only; it does not change generic MotionMaster or PointMovementGenerator behavior. Trusted [#52415276328](https://github.com/tyrael9/core/actions/runs/52415276328) passed the exact F39b pre-expiry identity and reset-terminal assertions (`bIdentityCaptured=1`, `bInterrupted=1`, `aResumed=1`, `aFailedClosed=1`, distance 4.000), full CoreMapLifecycle and aggregate Runtime PASS; artifact [#18099973857](https://github.com/tyrael9/core/actions/runs/52415276328/artifacts/18099973857). F39c separately exercises a real in-world PartyBotAI Player leaving its source Map through Map::Remove(false): OnMapLeave() retires the pending Point Movement request before detached MotionMaster destruction, and a late terminal is ignored. Trusted [#52630957271](https://github.com/tyrael9/core/actions/runs/52630957271) reported mapRemoveDetached=1, pendingCleared=1, lateTerminalIgnored=1, sessionRetired=1, CoreMapLifecycle=1 and aggregate Runtime PASS; PR-safe [#52630965784](https://github.com/tyrael9/core/actions/runs/52630965784) passed public validation/build. This does not claim a finalization callback during MotionMaster destruction or blanket lifecycle closure. F39d separately covers normal Player death: Core's SetDeathState(JUST_DIED) clears the MotionMaster in-world, the active correlated Point generator emits exactly one matching Interrupted terminal through the observer, and PartyBotAI consumes its pending row before Session cleanup. Trusted [#52633701330](https://github.com/tyrael9/core/actions/runs/52633701330) reported deathApplied=1, generatorRetired=1, interruptedTerminal=1, pendingCleared=1, terminalCount=1 and sessionRetired=1, with full Runtime PASS; artifact [#18192708082](https://github.com/tyrael9/core/actions/runs/52633701330/artifacts/18192708082). PR-safe [#52633707833](https://github.com/tyrael9/core/actions/runs/52633707833) passed public validation/build. This accepts the normal death callback sequence only; it is distinct from §91 Map departure and does not make MotionMaster's destructor synthesize a callback. Follow/formation follows the same ownership rule: Engine maps its formation slot to distance/angle scalars, while the host only resolves the live target and invokes ordinary `MotionMaster::MoveFollow`; generic movement generators do not know about Bot slots or layout. Damage observation follows the same rule: generic Core emits a detached `PlayerDamageObservation` carrying damage, health-delta, timestamp, mitigation and Group/Map/Instance provenance; the PartyBot bridge converts it to `ObservedDamageEvent`, and Engine validates/routes it to the exact active encounter shard. The generic callback does not acquire PartyBot coordinators or make encounter decisions. Spell lifecycle observation follows the same rule: generic `Spell::prepare()`/`finish()` publish copied `PlayerSpellPreparingObservation`/`PlayerSpellTerminalObservation` values with opaque Spell runtime identity and actor/target/Map provenance; the optional PartyBotSpellActionObserver validates the live actor's Map lifetime and records/settles Engine action correlation only. Generic Spell contains no Bot types or policy, and the preparing observer does not choose or dispatch a cast.
5. **Observation is value-only.** Copy GUIDs, generations, timestamps and scalar facts on the owning thread. Do not retain Core object pointers or dereference foreign-Map objects across worker threads. Generic movement terminal payloads remain pointer-free, standard-layout, trivially-copyable values; source ratchets forbid Engine policy identifiers from generic movement/observer APIs. Cross-Map Group/Raid authority remains in the Engine's World-thread coordinator.
6. **Test infrastructure is not production gameplay.** Core-backed simulator setup, script swapping, fixture-only spell diagnostics and test database orchestration must live in a dedicated test target/runner, not in the production `mangosd` startup path or generic runtime classes. The `SqlQueryHolder` one-shot initialization-failure seam is guarded by `MANGOS_ENABLE_SQL_QUERY_HOLDER_FAILURE_INJECTION` and is compiled only when the opt-in `BUILD_PARTYBOT_CORE_SIMULATOR` option is enabled; normal production configurations compile no injection API or branch. The §71 fixture passed Trusted [#52393383218](https://github.com/tyrael9/core/actions/runs/52393383218) with the exact query-slot failure, Manager/Session retirement, same-Entry retry and aggregate `Runtime PASS`; PR-safe [#52393391211](https://github.com/tyrael9/core/actions/runs/52393391211) passed public validation/build.
7. **Every Core touchpoint is auditable.** Any retained Core-side change needs an entry in `CORE-BOUNDARY-AUDIT.md` documenting why existing APIs are insufficient, why the seam is generic, its thread/lifetime contract, ordinary-Player behavior, and the tests that protect it.

## 1B. Owner Receipt compiled module

Owner Receipt value policy and registry-backed copying are isolated in `GroupRaidOwnerReceiptEngine.cpp`, with `GroupRaidOwnerReceiptEngine.h` as the Host-visible declaration surface. The module consumes detached PartySnapshot/GroupRaid values and keeps roster, observation and assignment-authority registry headers private to its implementation. Its public functions return copied value rows or detached evidence; no registry handle, authority object or Core gameplay pointer escapes. The module is compiled by both the production `game` target and the standalone pure Engine test runner. This is an internal Engine module boundary, not a new Core plugin ABI and not a change to Map-thread live capture or Core preflight ownership. The extraction is accepted at §70: Trusted [#52389547800](https://github.com/tyrael9/core/actions/runs/52389547800) completed the Core-backed simulator with aggregate `Runtime PASS`, and PR-safe [#52389559815](https://github.com/tyrael9/core/actions/runs/52389559815) passed public validation/build.

Live snapshot capture belongs to the host layer: `PlayerBots/PartySnapshotBuilder.*` in `PartyBotHost` may read Core Player/Map/Group/Spell state only on the owning Map thread and must immediately project it into `PartyBotEngine::PartySnapshot` value fields. The Engine policy directory must not own this Core-reading builder.

Map-update observation now uses the detached `MapUpdateFinishedObservation` value. `Map::Update()` copies only Map ID, instance ID, Map lifetime generation and Player GUIDs when an observer is registered, then synchronously relays that DTO through the lightweight `MapRuntimeObserver` registry. The generic registry translation unit does not include Core `Map.h` or `Player.h`. The dedicated `PartyBotMapSnapshotObserver` forwards the DTO to Host-only `PartyBotMapObservationCapture.*`; on the owning Map thread the Host re-resolves each GUID, validates `IsInWorld` and the exact Map/instance/lifetime identity, then samples local Group/AI/Spell/Aura/Heal facts and produces the existing detached `MapMemberPartitionFrame`. No borrowed `Map&` or `Player*` crosses the generic observer callback, and no Core pointer enters Engine storage or policy. The optional no-subscriber fast path and best-effort exception guard preserve the passive nature of the callback. This replaces the final borrowed Map observer without introducing a superficial `Map const&` read view. Spell action correlations remain separately owned by Host-only `PartyBotSpellActionCorrelationStore.*`; ItemUse correlation remains in `PartyBotItemUseCorrelationStore.*`; Point Movement completion remains in `PartyBotPointMovementObserver.*`, with each adapter re-resolving live actors locally and validating exact Map/instance/lifetime/binding fences.

`GroupRaidObservationStore` is the Engine-owned storage boundary for detached Group roster, Map-member partition and Group/Raid observations. Its facade accepts only copied identities, timestamps and value frames; it does not read Core objects. The World/Map Host retains all live `Group`, `Map`, `Player`, `AI`, `Spell` and `Aura` sampling on the correct owner thread. All production Host and Engine consumers—including the World-frame coordinator, PartySnapshot capture, Owner Receipt preflight, and inline Priest Direct Heal/Smite actions—use the same facade for publication, copied lookup, stale expiry, binding tombstones, Group/Raid reduction inputs and exact Map-lifetime retirement. The compiled `GroupRaidObservationStore.cpp` is the only production TU that includes/calls the concrete observation registries; pure tests may still access them to verify their low-level contracts. Trusted [#52421647099](https://github.com/tyrael9/core/actions/runs/52421647099) passed all 17 steps and full Core-backed simulator (`CoreMapLifecycle=1`, `passed=1 exitCode=0`, GDB inferior/timeout exits 0, aggregate `Runtime PASS`; artifact [#18103503087](https://github.com/tyrael9/core/actions/runs/52421647099/artifacts/18103503087)); PR-safe [#52421653619](https://github.com/tyrael9/core/actions/runs/52421653619) passed public validation/build with private runtime skipped by policy. This accepts storage ownership only and leaves live Core sampling and the borrowed Map callback on the owning Host thread.

The command-only set includes Group resurrection, self-resurrection, idle-selection clearing, hostile-target selection, exact-victim melee stop, selected-target Attack, unattackable-current-victim detach, CancelOwnCast, chase/distancing, point movement and dismount. `MovePointAction` sends a detached `CoreCommandMovePointIdentity` containing Actor/Map identity, Action/Point IDs, encounter scope and scalar geometry; the owning-Map host validates live coordinates with `MaNGOS::IsValidMapCoord`, rechecks the current Coordinator/Action scope, owns the opaque request identity and binding, calls native `MovePointWithObservation`, and fences terminal delivery by Map lifetime and Player binding generation. Simulator fixtures use the same detached MovePoint/StopPoint command values. Trusted #6275 accepted the host-level out-of-bounds rejection and no-side-effect fixture. `DismountForCombatAction` now sends only the selected hostile GUID; the owning-Map host re-resolves it, checks live mount/target/Map/selection/attackability/control/cast state, calls native `Player::Unmount()`, and validates postconditions. Trusted #6277 accepted its real-Core fixture, including resolver-free main/race/taxi contexts. The then-current baseline #6279 revalidated both slices and completed the full Trusted simulator with `CoreMapLifecycle=1`, `passed=1 exitCode=0` and aggregate `Runtime PASS`; PR-safe #6280 passed public validation and skipped private runtime by policy.

The production `PartyBotAI` host and simulator command bridge implement `CoreCommandRuntime`; command Actions use `CoreCommandAction` and narrow detached value contracts instead of passing a complete snapshot/context/coordinator into host callbacks. The legacy `CoreCommandContext` / `GetCoreCommandContext` / `CoreCommandCoordinator` compatibility facade is no longer a live command contract: the exhaustive 144-file PlayerBots scan found no consumer outside obsolete wrapper/base declarations, `DecisionContext` no longer constructs or converts to it, and `PartyCoordinator` is an Engine-owned concrete coordinator rather than a Core-host capability interface. The boundary ratchet rejects reintroducing those consumers. `DecisionContext` stores a `PartyCoordinatorCommandAccess` value, not a `PartyCoordinator&`: production contexts carry only the immutable shard-incarnation/key identity, while the compatibility pointer constructor is isolated to unregistered pure-test fixtures. Reservation, hostile-lease, threat-budget, trace-budget and snapshot-cache mutations resolve through this exact-shard façade; encounter metadata is read from the captured immutable `PartyCoordinatorEncounterView`. The owning-Map Host retains an opaque `PartyCoordinatorLease` strong lifetime pin because the Engine registry stores weak references. Production Host can test, compare, copy and release this lease but cannot dereference or extract its `PartyCoordinator`; concrete fixture access is isolated in the simulator-only `PartyCoordinatorLeaseSimulatorAccess` adapter. No Core object pointer or Resolver crosses the command boundary. Simulator-only test Actions resolve against an explicit Map inside the test host.

For low-coupling operations, `CoreCommandActorIdentity` is a seven-field detached value: actor GUID, snapshot owning Map/Instance, independently observed Bot-member Map/Instance, online and alive. The production and simulator hosts preserve the original two-source consistency fence. `SelectHostileTarget` and `ClearIdleTarget` use it with an expected GUID; ClearIdleTarget now has a dedicated live owning-Map fixture for stale actor, both Map/Instance sources, selection drift, combat/cast veto and no-side-effect checks. `StopFollowing` was migrated in `10ca0d2d` to ActorIdentity plus expected follow-target GUID; F43 Trusted #6363 verifies stale-target rejection, stop success and unrelated PointMovement preservation.

The boundary remains an in-process contract, not a standalone generic plugin ABI. The former `CoreCommandContext const&` signature-count snapshot at `76a11a2f80cd6000396a5945d36b8e880c16bbd3` is superseded: the legacy facade has no live PlayerBots consumers, and the DirectHeal/DirectDamage Start ownership migrations now keep Group/Raid assignment binding, rejection rollback and (for DirectDamage) ThreatBudget/action-scoped reservation ownership in Engine. The owning-Map host retains only final live Core identity/legality checks, ordinary Core cast dispatch and passive Spell correlation. Both threat-estimate paths use detached DTOs; DirectHeal carries actor/recipient/spell identity, snapshot epoch and minimal per-hostile threat facts rather than a complete PartySnapshot.

At source head [`be6902c`](https://github.com/tyrael9/core/commit/be6902c5969de89a97dfa69bbb0ba07790679a64), Group/Raid Spell terminal assignment mutation is also Engine-owned. `PartyBotAI::OnSpellCastFinished` captures a detached `GroupRaidAssignmentTerminalReceipt` only after matching the exact action/target/spell and owner binding; it does not acquire Group/Raid authority or apply assignment events. `PartyBotEngine::NotifyCoreSpellTerminal` validates the receipt and terminal identity, maps Succeeded/Failed/Interrupted (unknown values fail closed as Failed), acquires the exact Group authority and applies the assignment event. The boundary ratchet forbids authority mutation in the Host and positively requires Engine application plus `TestCoreSpellTerminalRoutesGroupRaidAssignmentToEngine`.

Trusted [#50975650842](https://github.com/tyrael9/core/actions/runs/50975650842) passed pure Engine tests, the source ratchet, report collector, Linux ARM64/Vanilla 5875 server+realm build and the Core-backed simulator (`CoreMapLifecycle=1`, `passed=1 exitCode=0`, aggregate Runtime PASS). PR-safe [#50975657813](https://github.com/tyrael9/core/actions/runs/50975657813) passed public validation and ARM64/5875 build; its secret-backed simulator was skipped by policy. These results accept the named source/fixture boundaries, not the remaining dungeon/taxi fallback, replacement-Session reattach, 31-touchpoint inventory or the full combat feature gates. Preserve liveness, both identity sources, stale-GUID, Map/Instance, CC, threat, interruption and cross-Map checks. Feature work remains paused while the Architecture Gate is open.

A required design test is: *Could an unrelated Core subsystem or a different in-process AI consumer use this seam without knowing PartyBot exists?* If not, the seam is too Bot-specific and must be moved behind the adapter or generalized.

World lifecycle follows the same rule: generic World holds only an optional non-owning WorldLifecycleService injected by the server composition root before initialization. It emits generic config-loaded, post-cache data-loaded, World-update and shutdown callbacks without naming any host manager or Bot type. The four callbacks have default no-op implementations, so an in-process consumer may override only the lifecycle boundaries it owns; World still null-checks the optional provider at each dispatch. The Core simulator contract fixture covers a no-op base service and an update-only consumer, while the source ratchet preserves all four null guards. Trusted [#52398780938](https://github.com/tyrael9/core/actions/runs/52398780938) passed the full ARM64/Vanilla 5875 build and Core-backed simulator (`noOpBase=1 partialUpdate=1 diff=37`, `CoreMapLifecycle=1`, aggregate `Runtime PASS`; artifact [#18093528950](https://github.com/tyrael9/core/actions/runs/52398780938/artifacts/18093528950)). The config-loaded callback is a no-argument notification; it never passes World& into host policy. Bot-specific settings are loaded and retained by PlayerBotMgr, not inserted into World's indexed config arrays; World.h contains no Bot-only config identifiers. Master.cpp injects the process-lifetime service, and PlayerBotMgr continues to implement all four callbacks. The callbacks preserve the existing sequence: config load, post-character-cache data load, World-thread update, then shutdown after map workers stop and before KickAll().

Session lifecycle policy follows the same rule: generic WorldSession may hold an optional WorldSessionPolicy pointer, and World injects one process-lifetime provider into every newly admitted session. The provider receives only copied scalar facts (account/player GUID, context presence and offline state). For Who List visibility, the session captures the provider's scalar ShouldIncludeSessionOwnedPlayersInWhoList() result on the World/session thread before dispatching asynchronous query work; the worker receives no policy/Core pointer. The provider must outlive all attached sessions. Bot-specific saving, temporary-account and ChatBot rules stay in `PlayerBotMgr`; generic Session, Character login and Battleground reward code query neutral capabilities only: `CanSavePlayerData()`, keep-alive, socketless-packet eligibility, item-spell client origin, character-load account authorization, Race Change mutability and `CanReceiveBattlegroundReward()`. The character-load exception is exact to registered GUID plus matching session account and an active entry; equality is the default. Battleground reward suppression is isolated to a registered PlayerBotMgr entry with a Session-owned AI context. Generic Player/WorldSession/Battleground interfaces expose no Bot-identity boolean. Forced socket-loss cleanup and Who List filtering use neutral `HasSessionOwnedContext()` presence. The Who List visibility scalar is now Trusted-runtime accepted at [#51471955345](https://github.com/tyrael9/core/actions/runs/51471955345): default-hidden, explicit-enabled and no-provider-hidden all pass; `HandleWhoOpcode()` copies the result into the async task before dispatch, and the worker does not call the policy provider.

The neutral `Unit::IsMovedByPlayer()` session-context classification has real Core-backed behavior evidence: one mover bound via `SetActiveMover` is suppressed with SessionOwned context attached, recognized as ordinary client movement after detach, suppressed after restore and reset cleanly. The same real Player fixture also verifies temporary-control restoration: `SetControlledBy(nullptr)` installs a distinct `PlayerControlledAI` while the Session retains its original AI, and `RemoveTemporaryAI()` restores that exact AI to the Player. Trusted [#51533885620](https://github.com/tyrael9/core/actions/runs/51533885620) reports `clientMoverBound=1 sessionOwnedMovementSuppressed=1 ordinaryClientMovementRecognized=1 sessionOwnedMovementRestored=1 clientMoverReset=1 temporaryAIInstalled=1 sessionOwnedContextRetained=1 temporaryAIReattached=1`, source-ratchet PASS, `CoreMapLifecycle=1`, GDB inferior exit 0, timeout-wrapper exit 0 and aggregate Runtime PASS. This does not close DB-backed login/save/account mismatch, runtime `BeforeAddToMap` order or online re-add across Session ownership.

Until the Core boundary audit is closed, new Healer/Tank/DPS/encounter behavior and new Bot-specific Core hooks are paused. Existing named milestones and their historical test evidence remain recorded, but they do not grandfather deep Core coupling into the target architecture.

Research and API boundaries:
- RESEARCH-CMANGOS.md
- RESEARCH-AZEROTHCORE.md
- VMANGOS-API-AUDIT.md
- ENCOUNTER-ARCHITECTURE.md
- GROUP-RAID-CONTRACT.md
- DECISION-TRACE.md

## Current Group/Raid implementation status (refreshed 2026-12-20 PT; canonical master Phase 7C.1–7C.6)

The product boundary remains one complete Core Group/Raid across all subgroups, with Human Players and Bots in one tactical domain and one global assignment namespace. Maps and subgroups are observation/execution partitions only; they are never independent planners. The earlier Foundation Phases 0–5 remain separate from the canonical Group/Raid subphases.

**7C.1–7C.4 are accepted** at their documented pure-contract, complete-roster, Map-owned observation, Group-wide reducer/consumer and Trusted producer/global arbitration boundaries. Product-scale evidence includes mixed 20/40-member Groups across four Maps.

**7C.5a–7C.5c are accepted** at bounded Trusted Core-runtime scope: addressed owner receipt/preflight, owner lease/membership/binding lifecycle, and real Core Succeeded/Failed/Interrupted action-result correlation. Acceptance remains bounded to their named runtime fixtures.

**7C.6a–7C.6j are accepted** at their documented additive Heal assignment, observation/profile, Group-wide coverage production, owner receipt/preflight, real Core Heal action/terminal and 20/40-member lifecycle boundaries. Additive slots remain per responsibility, not target-exclusive; multiple healers can cover distinct slots for one recipient. This does not close general healer threat/proc safety.

Phase 6 H3/H5 and Phase 7A/7B remain in progress. Unknown Heal effect/proc graphs remain fail-closed, the `m_timer > 0` deferred-cast veto remains, and no healer/Tank/DPS combat role is production-registered. Phase 8 encounter strategy has not started. See ROADMAP.md for current detailed evidence and next gates.

## Tank defensive-action contract

Tank defensive actions share the existing Engine scheduler and CoreAction lifecycle; they do not create a separate combat loop. Snapshot policy nominates a candidate only from complete, same-shard value data. Final execution rechecks mutable health, attacker, equipment, stance, spellbook, Aura, cooldown/GCD and Core castability on the map thread. A self-target defensive Aura may be declared NoThreat only when the exact supported DBC profile proves no hostile ThreatManager effect. Simulator acceptance remains bounded to the assertions it actually measures and never authorizes production registration.

## 2. Runtime authority: no hybrid AI

The runtime exposes two execution-authority modes plus a separate observe-only diagnostics mode.

### Legacy mode

The existing PartyBot implementation runs as it does today. This is retained for explicit rollback and controlled baseline comparison. It is not the target architecture.

### New Engine mode

PartyBotEngine owns all AI policy and action selection for the bot. No legacy class rotation, legacy healer routine, legacy tank/assist decision, legacy CC/dispell policy or legacy target selection may run as a fallback when the new engine has no candidate or cannot execute an action.

If a behavior is not implemented, the new engine may wait, defend through an implemented generic safety action, or report a deliberate no-op. It must not silently delegate to Legacy. This is an intentional development trade-off: incomplete behavior and poor combat performance are acceptable on the test realm; memory corruption, unsafe cross-thread access, unbounded work, server crashes and database/lifecycle corruption are not.

### Observe-only diagnostics

The current Shadow hook is a temporary development instrument. It may remain available to evaluate snapshots and policies without execution, or to compare a proposed decision against a live encounter. It is not a third mixed-execution mode and is not the end-state. Observe-only evaluation must never be mistaken for New Engine execution.

Runtime authority is implemented through `PlayerBot.EngineAuthority`: Legacy (0, default), Shadow (1, read-only Engine evaluation with Legacy execution), and NewEngine (2, exclusive Engine authority). NewEngine returns before Legacy follow/heal/combat/class policy. Unknown values fail safe to Legacy. Missing Engine behavior is a deliberate no-op, never a Legacy fallback.

## 3. Responsibility boundaries

### 3.1 PartyBotAI as the Core lifecycle host

PartyBotAI remains the vMaNGOS integration and lifetime host. It may handle:
- bot creation/removal and owner/group lifecycle;
- owner disconnect grace and reconnect persistence;
- safe map-thread update entry and map/instance transitions;
- initialization and cleanup of Core-owned resources;
- dispatching the current tick to the selected AI runtime.

It must not retain class-specific combat policy in the New Engine path. In particular, New Engine mode must not fall through to UpdateInCombatAI_*, old heal selection, old tank assist/taunt, old CC selection or old class-specific out-of-combat rotations.

The engine's eventual full behavior scope includes combat and non-combat decisions: following/formation, idle, pull/engage, class buffs, food/drink/rest, target selection, healing, threat, crowd control, interrupts, dispels, resurrection, recovery/regroup and encounter responses. Lifecycle mechanics such as preserving a bot across owner disconnect remain host responsibilities; deciding what the bot should do while following, resting or fighting belongs to the engine.

### 3.2 Shared Core primitives are allowed

New Engine may reuse audited vMaNGOS data and execution primitives: Player/Unit/Group/Map access, SpellStore, spell cast APIs, MotionMaster, threat manager, target validation, map relocation and existing low-level packet/core operations.

Reusing a low-level API or a safe utility is not reusing Legacy AI policy. Do not call a legacy method merely because it combines a useful Core operation with an old policy decision; extract or wrap the low-level operation behind an Engine-owned adapter after auditing its side effects.

## 4. Layered architecture

    PartyBotAI lifecycle / map-thread host
                  |
       PartyCoordinatorRegistry
                  |
       Raid-wide GroupCoordinator
          /          |           \
 Full GroupRoster  Encounter     Global assignments /
   + observations  Observation   reservations / leases
          \          |           /
        PartyBotEngine (one per Bot)
                  |
       State + Strategy Composition
                  |
       Cached Values / Trigger Scheduler
                  |
       Trigger Events -> Action Queue
                  |
    Prerequisites / Alternatives / Continuers
                  |
     Possible / Useful / Multipliers / Hard Constraints
                  |
       New vMaNGOS Action Executor
                  |
       Authoritative execution result
                  |
       State/value invalidation + raid-wide trace

There is one tactical coordination domain per complete Core Group/Raid generation. The Group roster includes human Players and Bots across subgroup metadata; each Bot owns its execution queue and map-thread executor, while target ownership, role responsibilities, mechanic assignments and reservations are resolved against the complete roster.

Map/instance-local snapshots or caches may be used to respect Core thread ownership and avoid dereferencing remote Map objects. They are observation/execution partitions only, not independent planners or assignment authorities. A five-member party is simply the five-member case of the same Group model.

## 5. Strategy composition

A bot's active strategy set is composed from independent dimensions rather than selecting one AI implementation by role:

1. State strategies: dead, idle, follow, preparing, resting, pulling, combat, recovery and regroup.
2. Generic strategies: self-preservation, target validity, range, line of sight, resource safety and movement constraints.
3. Class strategies: class spell book, class resources, forms/stances, damage/healing/utility actions and class-specific constraints.
4. Role strategies: tank, healer, ranged DPS, melee DPS and support priorities.
5. Group/Raid strategies: globally shared target/add ownership, threat recovery, healing/CC/interrupt/dispel/resurrection and mechanic assignments, reservations and formation.
6. Encounter strategies: boss/add identity, phases, abilities, debuffs, positioning and encounter-specific vetoes/actions.

Strategies may add, modify or veto candidates. A role is context and policy composition, not a separate executor or a migration boundary. A Priest Healer still has one queue and one final arbitration step for its generic, Priest, healer, party and encounter actions.

## 6. Decision cycle

The target decision loop follows the CMaNGOS Strategy/Trigger/Action/Value/Multiplier model, with vMaNGOS-owned value types and execution adapters.

1. Update context: obtain the complete Group/Raid roster observation, the Bot's local state and the shared EncounterObservation/mechanic state; refresh only invalidated or expired cached values.
2. Select state and strategies: determine the bot's state and active state/class/role/party/encounter strategies.
3. Evaluate triggers: run due triggers according to their check cadence; triggers should consume cached values and remain cheap.
4. Create events and actions: active triggers enqueue named actions with relevance, target and parameters.
5. Expand action nodes: prerequisites, alternatives and continuers express dependencies and fallback behavior explicitly.
6. Check Possible: spell known, target valid, alive/attackable, range, LOS, form/stance, cooldown, GCD, mana/resource, movement and Core restrictions.
7. Check Useful: evaluate whether the action advances the current goal; account for missing health, incoming heals/HoTs, threat risk, CC, interrupt windows, encounter mechanics and resource cost.
8. Apply multipliers and vetoes: adjust relevance for context; hard safety constraints remain explicit eligibility checks, not soft scores.
9. Coordinate and arbitrate against the whole Group/Raid: resolve global assignments and reservations, then select compatible actions across GCD, targeting, movement and utility channels. No per-Bot or per-subgroup tactical decision may bypass the shared context.
10. Revalidate and execute: resolve GUIDs on the current map and revalidate immediately before calling the vMaNGOS executor.
11. Consume result: distinguish accepted, failed, impossible, interrupted, cancelled and skipped results. Invalidate affected cached values and schedule next actions when appropriate.
12. Trace: record why the decision was made and what the Core actually did.

A candidate selection is not an execution. A successful target lookup is not a successful cast. Every action result must have an explicit outcome.

## 7. Action queue and ActionNode semantics

The current candidate vector and one-winner-per-channel arbitration are only the first skeleton. The complete engine should support:
- named actions with parameters and stable identity;
- relevance/priority and deterministic tie breaking;
- per-action Possible and Useful checks;
- prerequisites that must run before the requested action;
- alternatives when the original action cannot run;
- continuers after an action succeeds;
- action result listeners and event/result overrides where needed;
- duplicate/loop suppression and bounded queue processing;
- independent arbitration for GCD, targeting, movement and utility actions.

Do not implement the full CMaNGOS surface mechanically. Add a semantic only when a concrete Vanilla behavior needs it, while preserving the same clear decision lifecycle.

Current implementation slices:
- `ActionQueue` is a per-dispatch, report-index queue. It is bounded to 32 entries, orders by priority with stable FIFO ties and is drained by `ExecuteSelected` with an eight-action ceiling. It does not retain work across updates.
- `PendingActionQueue` is bounded (32 entries), Engine-owned and called from `ExecuteDecisionCycle` under NewEngine authority. It copies value-only candidate/owner data, uses action-specific bounded TTLs and stable FIFO identity, revalidates Possible/Useful/threat/multipliers/channels/context on every dequeue, and is cleared by encounter/party/map/instance/lifecycle reset.
- F30–F38 add immediate-plus-pending dispatch with one shared eight-action ceiling, channel and cumulative threat arbitration, 3-second fairness promotion, bounded Core Spell/ActionResult listeners, typed AND/alternative dependencies, continuation gating, wrap-safe expiry, idempotency tombstones and a separate ready backlog when the pending queue is full. Children always return through ordinary pending dispatch; Core callbacks never execute them directly.
- Typed movement/item terminal sources and production Core action adapters remain open. A queued candidate is never permission to retain or dereference a Core object.


## 8. Values and trigger scheduling

Value is the shared, named interface to decision facts. Values should be typed and cached for a bounded epoch or duration. Values must read from PartySnapshot/coordinator/Core adapters; they must not retain unsafe Core pointers across updates.

Trigger definitions include name, cadence/check interval, active predicate and action/event handlers. Triggers that depend on the same party facts must reuse the same cached value/snapshot rather than rescan the group or hostile set for each bot/trigger. State transitions and explicit invalidation can force refresh before the normal interval.

Implemented cache/scheduler foundation:
- `CachedValue<T>` is a named typed adapter over a per-bot, map-thread-confined `ValueCache`. Cache keys include C++ value type and snapshot epoch; entries expire at a wrap-safe TTL deadline and may be invalidated by name or all at once. Zero/ambiguous TTL metadata bypasses storage. The cache holds at most 128 entries and computes without caching when full rather than evicting live facts.
- `Trigger::GetCheckIntervalMs()` defaults to zero, preserving every-update evaluation. Nonzero intervals are gated by a bounded per-bot `TriggerScheduler`; explicit trigger/all invalidation can force an early poll. If the scheduler table is full, an untracked trigger is evaluated every update rather than starved.
- The Engine attaches its cache to evaluation and execution contexts. Existing Shadow triggers remain every-tick until a concrete strategy opts into a slower cadence. PartyBotAI explicitly invalidates all decision facts and trigger schedules on Core death/resurrection, spell prepare/finish, successful target switches, encounter start/end, owner reconnect/removal and party/map/instance coordinator changes. Coordinator/mode teardown clears the scheduler table; state events force an early next poll. Future state-machine transitions must add their own invalidation calls; the scheduler never guesses that a state change occurred.

## 9. Group/Raid snapshot and global coordinator

### 9.1 Complete Group/Raid observation

Build an immutable, value-only observation for the complete Core Group roster, not a selected five-member party or raid subgroup. It must include, on demand:

- Group ID and membership generation, complete roster count/completeness, snapshot epoch and encounter identity;
- every human/Bot member GUID, subgroup metadata, class, role, level, online/in-world/alive/combat state, health/power, map/instance, position, target/victim, cast and relevant auras/control state;
- current Main Tank plus global Tank/healer/support responsibilities and all target/add/mechanic assignments;
- all current encounter hostiles/adds relevant to Group members, their victims, health, threat references and relevant aura/control state;
- encounter/boss phase, mechanic observations, hazard geometry, GameObject state and active global reservations/leases;
- spell facts required by active actions where audited: known spell, GCD/cooldown, resource, range and LOS.

Subgroup is descriptive metadata only. It may be consulted where the actual Vanilla/Core mechanic is subgroup-limited, but it must never reduce the roster scanned for AI coordination or create an independent tactical context. Human members are observed in the same model as Bots. A member outside the current encounter Map/instance remains in the roster with explicit location/availability facts, but is not treated as an eligible local actor.

Snapshots contain GUIDs, numeric identifiers and scalar/value facts, not live Player/Unit/Spell/Aura pointers. Unknown, stale, inaccessible and incomplete facts remain explicitly unknown; do not guess role, threat, distance, spell state, mechanic phase or actor availability.

### 9.2 Global coordinator ownership

The target architecture has one authoritative coordinator for the complete Core Group identity and membership generation. It owns raid-wide target/add leases, mechanic assignments, healing/CC/interrupt/dispel reservations, role responsibilities, spatial assignments and encounter lifecycle. Conflicts are resolved once across the whole roster, not independently per five-member subset.

The current map/instance-keyed PartyCoordinator shards are an implementation constraint, not the final tactical boundary. They may remain as map-thread-local observation/cache partitions, but they cannot own mutually unaware target/mechanic assignments or reservations. Those decisions must be globally reconciled through the Group/Raid authority. If multiple Maps update in parallel, exchange only immutable GUID/scalar observations and serialize or otherwise safely arbitrate global ownership; never dereference a Core object from another Map thread.

Each action still executes on the actor's owning Map thread. The executor re-resolves actor/target GUIDs and validates current Group membership, Map/instance, life, range, LOS, aura/control, cast/resource state and the exact global assignment generation immediately before side effects. Cross-map transitions invalidate local observations and make affected assignments unavailable until globally reconciled.

The existing audits of Group roster reads, packet processing, Map resolution, attackers and threat APIs remain the source of truth. Extend VMANGOS-API-AUDIT.md for each new adapter before relying on it.

## 10. New vMaNGOS Action Executor

The executor is the only boundary allowed to produce in-game side effects for New Engine decisions. It owns audited adapters for:
- cast spell / item / pet action;
- select target / assist / stop attack;
- attack start / taunt / threat recovery;
- movement / follow / formation / disengage;
- crowd control / interrupt / dispel / heal / resurrection;
- food, drink, rest, buff and non-combat utility.

Each adapter must return a structured result with the Core result code and a stable reason. It re-resolves target GUIDs, validates map/instance, alive/hostile/friendly state, range/LOS, spell state and resource conditions immediately before execution. It must not report success when a cast was only queued or a target was only found.

Executor operations must remain map-thread safe. No synchronous SQL, networking or external inference belongs on the AI update path.

## 11. Full behavior state model

The engine must eventually own behavior across the full bot session, not only combat rotations:
- Idle / follow / formation.
- Party preparation, class buffs and group utility.
- Food, drink, rest and resource recovery.
- Pull/engage, target acquisition and assist policies.
- Generic self-preservation, threat response and movement safety.
- Active combat and role/class actions.
- CC, interrupt, dispel, resurrection and emergency response.
- Combat end, recovery, regroup and wipe handling.
- Death/release/resurrection integration with existing lifecycle facilities.
- Owner disconnect and reconnect are lifecycle-host behavior, not a combat strategy.

The state machine must have explicit transition conditions, timeouts and trace events. Existing lifecycle persistence code remains separately tested; New Engine behavior must not weaken it.

## 12. Encounter strategies

Encounter behavior is a composable strategy layer over the raid-wide context, not hard-coded exceptions inside class rotations and not a separate BossAI. Every mechanic must use the shared observation, assignment, hard-constraint, spatial and world-interaction contracts defined in [ENCOUNTER-ARCHITECTURE.md](ENCOUNTER-ARCHITECTURE.md).

Each supported encounter should declare:
- Vanilla creature/GameObject entries, spell IDs and the exact Core/DBC/script source;
- phase state, activation evidence, timers/windows and transition conditions;
- affected members, actor eligibility, required actor count and globally owned assignments;
- success conditions, deadlines, lease/transfer/failure behavior and cleanup;
- aura/debuff semantics, target eligibility, aura-preservation and dispel/interrupt/CC rules;
- hard action constraints (NoMove/NoAttack/NoCast/NoDispel/NoInteract and target vetoes);
- hazard geometry, spread/stack/kite/facing/anchor/path requirements;
- GameObject/item interaction prerequisites and authoritative completion evidence;
- wipe/recovery conditions and any incomplete/unsupported script behavior.

AzerothCore WotLK, SoD or external guide data is reference material only. Every behavior must be validated against Vanilla 1.12.1 data and the deployed vMaNGOS Core. An incomplete script or unknown Spell/DBC effect must remain explicitly Unknown rather than being silently treated as absent or supported.

## 13. Decision and encounter trace

Post-fight logs are a required development capability. Each encounter gets an ID and ordered event sequence. The trace records party/bot state, trigger evaluation, candidate eligibility and rejection, arbitration, selected action, actual Core execution result, target changes, threat samples, reservations, health/death events and encounter boundaries.

The trace must distinguish proposed, selected, attempted and accepted actions. It must be bounded and rate-limited without silently dropping action results, deaths or encounter-end summaries. Use structured single-line key/value events so the deployment diagnostics collector can produce an attachable post-fight report.

See DECISION-TRACE.md for the implemented encounter event schema and bounded sampling rules. The existing trace is useful for diagnosis but is not lossless: richer AI/boss state, broader arbitration detail, ordinary-member per-hit health deltas, complete cross-map closure and deployment-diagnostics integration remain open.

The trace writer receives a trivially-copyable `DecisionTraceActor` projected by the owning-Map Host; no Core `Player*`, `Unit*` or `SpellEntry*` enters the Engine trace API. The Host also supplies the trace-enabled bit and output sink: production reads the existing setting from `sConfig`, then the Host logger callback writes the completed line through `sLog` using `%s`. `DecisionTrace.cpp` has no Core Config/Log/World dependency, all 23 output callsites preserve their event formats, and `WriteLog` retains `ATTR_PRINTF(2, 3)` compile-time checks. The production and simulator routes are aggregate Trusted-runtime accepted at [#51450286703](https://github.com/tyrael9/core/actions/runs/51450286703): `CoreMapLifecycle=1`, simulator `passed=1 exitCode=0`, GDB/timeout exits 0 and aggregate `Runtime PASS`.

## 14. Threading, lifetime and performance

MapManager schedules instance maps as separate update tasks; Player::Update invokes its AI within map update context. The raid-wide coordinator remains the single assignment authority even when observations and action execution are partitioned by Map/instance. Map-local shards are not independent tactical coordinators.

- Keep shard mutation inside its owning map update context.
- Never retain Core object pointers in snapshots or cross-map state.
- Resolve GUIDs against the current Map just before execution.
- Avoid repeated group/hostile scans inside triggers.
- Keep trigger evaluation O(1) where possible by consuming cached values.
- Bound queues, caches, event buffers and logs.
- No database/network/inference work on map threads.
- Measure update cost on the 1 OCPU / 6 GB ARM64 target before enabling expensive trace levels.

## 15. Compatibility and operational constraints

- Client/data: Vanilla 1.12.1 / build 5875.
- Core base: 0e3ff01e76d4758e8a7c3108b2717cc785ed56fa.
- Language: C++14.
- Target: Linux ARM64, Oracle A1 (1 OCPU / 6 GB).
- No external inference service.
- No database schema changes unless separately justified and approved.
- No production deployment or server-side changes without explicit user approval.

## 16. Acceptance criteria

A New Engine milestone is complete when:
- source and design/testing documents are committed together;
- standalone tests cover positive, negative, stale-data and failure paths;
- the pinned Linux ARM64 / Vanilla 5875 full Core build passes;
- New Engine mode has one decision authority and no legacy policy fallback;
- the executor reports authoritative Core outcomes;
- trace records can reconstruct why an action was chosen and what actually happened;
- whole-Group coordination is tested with human and Bot members across subgroup boundaries at 5, 20 and 40 members; map-thread safety and resource bounds are tested;
- owner reconnect/instance persistence regression remains intact;
- in-game failures are recorded and diagnosed separately from CI.

Experimental combat quality may be poor while features are being built. Runtime safety, thread safety, bounded work and lifecycle/data integrity remain hard requirements. A CI pass is not an in-game test or deployment authorization.

## 17. Current implementation status (refreshed 2026-12-29 PT; see ROADMAP.md for detailed evidence)

The canonical roadmap is ROADMAP.md. The Engine/Core substrate and Group/Raid coordination foundations are implemented and accepted at their documented scopes; this does not mean a complete/playable autonomous combat AI exists. The 2026-12-28 Host-boundary increments are accepted at bounded scope: §65 stores the weak-registry pin as opaque `PartyCoordinatorLease`, and §66 removes the production Host's concrete `PartyCoordinator.h` include in favor of value-only trace limits. §67 moves owner-receipt registry reads out of the Host-visible inline header into compiled Engine functions; Trusted [#52379702628](https://github.com/tyrael9/core/actions/runs/52379702628) reached aggregate Runtime PASS, including the Core-backed simulator, and PR-safe [#52379711279](https://github.com/tyrael9/core/actions/runs/52379711279) passed public ARM64/5875 validation. §68 now separates shared assignment value contracts into `GroupRaidAssignmentTypes.h` so the owner-receipt helper no longer includes the authority implementation header; Trusted [#52381730361](https://github.com/tyrael9/core/actions/runs/52381730361) passed the full Core-backed simulator with aggregate Runtime PASS, and PR-safe [#52381737728](https://github.com/tyrael9/core/actions/runs/52381737728) passed public ARM64/5875 validation. §69 moves seven remaining owner-receipt identity/snapshot-evidence helper implementations out of the inline helper header and into `PartyBotEngine.cpp`; Trusted [#52384795173](https://github.com/tyrael9/core/actions/runs/52384795173) passed the full Core-backed simulator with aggregate Runtime PASS, and PR-safe [#52384805991](https://github.com/tyrael9/core/actions/runs/52384805991) passed public ARM64/5875 validation. §71 adds simulator-only QueryHolder initialization-failure injection and same-Entry retry; §72–73 accept optional WorldLifecycleService callbacks and the stacked Point reset-expiry terminal. §§74–81 route observation storage and callbacks behind explicit Engine/Host ownership and lifecycle observer boundaries. §§82–85 isolate ItemUse, Spell Action, Point Movement and Map Snapshot subscriptions; §86 accepts no-provider SessionOwnedAIContext fallback behavior; §87 accepts live WorldSessionPolicy A→B→A→null replacement at Trusted-runtime and PR-safe-build scope (Trusted [#52568385777](https://github.com/tyrael9/core/actions/runs/52568385777), PR-safe [#52568395089](https://github.com/tyrael9/core/actions/runs/52568395089), `providerSwapMatrix=1`, aggregate Runtime PASS). §88 completes the full eight-capability provider replacement matrix (Trusted [#52604288954](https://github.com/tyrael9/core/actions/runs/52604288954), PR-safe [#52604300376](https://github.com/tyrael9/core/actions/runs/52604300376)) and preserves simulator-provider generic defaults; Trusted reported `providerSwapItemUseRace=1`, `providerSwapSocketlessPackets=1`, `ordinaryClientOrigin=1`, `ordinaryRaceChange=1`, `CoreMapLifecycle=1`, `passed=1 exitCode=0` and aggregate Runtime PASS. These are bounded checks only: the 31 semantic CBA-0 touchpoints, residual Host-policy ownership and broader external TCP/reconnect/crash-recovery lifecycle remain open.

Implemented and supported at bounded evidence levels:
- The C++14 Strategy/Trigger/Action/Value/Multiplier engine, typed per-Bot cache/scheduler, bounded dispatch/continuations and authoritative Core action-result correlation.
- Complete Group/Raid roster publication, Map-owned value observations, Group-wide reduction and one process-wide assignment authority. Mixed 20/40-member Human/Bot Groups across four Maps are part of the product-scale evidence; five-member fixtures remain regression coverage.
- 7C.1–7C.6, including additive Heal slots, Group-wide coverage, owning-Map addressed execution and named real-Core Heal action/terminal/lifecycle paths, are accepted at their documented boundaries.
- Bounded Tank/DPS/Smite/CC, direct-Heal and spell/proc diagnostics have named Trusted/pure acceptance slices, but those policies remain test-only unless explicitly documented as registered.

Still gated:
- Phase 6 H3/H5 healer safety is incomplete. F56ai accepts the nine-rank Holy Light profile audit; F56aj proves all nine ranks fail closed in the instant-only estimator; F56ak proves all nine are rejected by real Core Prepare before authorization, with exact Failed terminals and no side effects. F56al and F56am accept named normal-Player Holy Light impact/threat diagnostics: self-recipient 49 HP with three live references at 4.083 threat each, then a distinct same-Map friendly recipient 47 HP with three recipient references at 3.917 each and no caster-decoy threat. F56an's same-Group/Map/Instance recipient-context gate is aggregate Trusted-accepted in [#5410](https://github.com/tyrael9/core/actions/runs/49509689124). F56ao's real normal-Player Holy Light impact on a live same-Group member, exact three-reference threat parity and caster-decoy isolation are aggregate Trusted-accepted in [#5414](https://github.com/tyrael9/core/actions/runs/49585012718). These are bounded diagnostics only: no positive Bot deferred timed-cast admission, Paladin adapter or healer action is accepted; whole-action effect/proc/threat closure remains open.
- No Priest/Paladin/Shaman/Druid healing action is production-registered. Keep unknown graphs fail-closed and the `m_timer > 0` veto.
- The 31 semantic CBA-0 touchpoints and residual Host-policy/observer review remain OPEN. §67 narrows owner-receipt registry lookups to compiled Engine functions and is Trusted-runtime accepted. §68 separates assignment value contracts from authority implementation and is accepted at the bounded header dependency-inversion scope. §69 moves the remaining receipt identity and snapshot-evidence helper bodies into the compiled Engine translation unit and is Trusted-runtime accepted at the bounded helper implementation scope. §90 replaces the former `OnMapUpdateFinished(Map&)` callback with a detached Map/instance/lifetime + Player-GUID observation; live actor resolution remains local to the owning-Map Host. §71 accepts the simulator-only LoginQueryHolder initialization-failure/same-Entry retry case, and §§86–88 accept the no-provider, live-provider and full eight-capability replacement matrices; authenticated external TCP/client login, arbitrary disconnect/reconnect and crash recovery remain outside the accepted evidence.
- Phase 7A Tank and 7B DPS remain partial/test-only; no combat role strategy is production-registered.
- Phase 8 generic raid-wide encounter strategy and encounter modules have not started.

NewEngine remains an exclusive development authority with no Legacy policy fallback, not a complete/playable combat AI. CI/Trusted simulator evidence is limited to executed paths; in-game quality and deployment remain separate acceptance gates.

## 18. Immediate next implementation sequence (refreshed 2026-12-29 PT)

**The Architecture Gate remains OPEN.** Feature work remains paused; the following are boundary-audit and regression tasks, not authorization to resume healer/combat features.

0. **Finish the residual generic Core inventory:** complete keep/move/remove review of the 31 generic `src/game`/server touchpoints and residual Host-policy ownership. The opaque Host lease (§65) and removal of the concrete Host Coordinator include (§66) are accepted; the 31 semantic touchpoints remain open and must not be marked closed based on file-level or bounded-slice evidence.
1. **Owner-receipt handler/result decoupling — aggregate Trusted-runtime accepted:** commit `05511a9d3a2c3644ddfbcc4b53960fb0c626d850` moves the four Pending/InFlight Heal/AddOwnership handlers to value-only `AddressedOwnerReceiptHandlerResult` returns; only the owning-Map orchestrator aggregates lifecycle counters and simulator diagnostics. Trusted [#51239553352](https://github.com/tyrael9/core/actions/runs/51239553352) and PR-safe [#51239561251](https://github.com/tyrael9/core/actions/runs/51239561251) passed; Trusted reached aggregate Runtime PASS.
2. **World-frame Group/Raid coordinator — aggregate Trusted-runtime accepted:** source candidate `50c7a5e` moves World-thread roster reduction, observation publication, candidate production, single Group-wide arbitration and absent-Group retirement into `Engine/GroupRaidWorldCoordinator.cpp`. Trusted [#51248846059](https://github.com/tyrael9/core/actions/runs/51248846059) and PR-safe [#51248852865](https://github.com/tyrael9/core/actions/runs/51248852865) passed; Trusted reached aggregate Runtime PASS.
3. **Passive damage-observer route — aggregate Trusted-runtime accepted:** `0b174c5` makes the Core callback a detached-value relay and moves malformed-event checks, exact active `(Group, Map, Instance)` shard routing and encounter recording behind `PartyBotEngine::NotifyObservedDamage()`. Trusted [#51254072415](https://github.com/tyrael9/core/actions/runs/51254072415) and PR-safe [#51254082360](https://github.com/tyrael9/core/actions/runs/51254082360) passed; Trusted reached aggregate Runtime PASS. This is one callback path, not blanket observer closure.
4. **Continue the generic observer/passive-callback audit:** damage-event routing, generic Spell prepare/finish observation/correlation, Map-destroy notification and Player-removal lifecycle notification are accepted at their named boundaries. The latter two now use detached `MapDestroyingObservation` / `PlayerRemovingFromMapObservation` values, with Trusted aggregate Runtime PASS at #51504356642. §76 now moves live Map value projection into Host-only `PartyBotMapObservationCapture.*` while preserving the synchronous Map callback and owning-Map reads; this is a Host separation, not a value-only Core view or closure of this audit. §90 replaces the former borrowed `OnMapUpdateFinished(Map&)` callback with a detached `MapUpdateFinishedObservation`; the Host re-resolves GUIDs and reads live Core objects locally on the owning Map thread, with no pointers crossing the generic observer or Engine boundary. Continue the inventory of all other registrations/callbacks; classify each as observation, lifecycle notification or command execution and keep policy/registry access out of generic Core callbacks.
5. **Close the remaining login/session/Map lifecycle evidence:** the named DB-backed LoadFromDB/SaveToDB/account-mismatch, `BeforeAddToMap()` destination binding, invalid saved-taxi fallback, dungeon persistent-state fallback, same-Player Map detach/re-add, temporary-AI restoration, Manager/session retirement, queue-submission rejection and simulator-only LoginQueryHolder initialization-failure/same-Entry retry cases are accepted at their documented scopes (including §38 and §71). The no-provider SessionOwnedAIContext defaults are accepted at §86, and live WorldSessionPolicy A→B→A→null replacement is accepted at §87. Remaining lifecycle work is now narrower: authenticated external TCP/client login, arbitrary disconnect/reconnect and crash recovery, plus untested Session/provider/Map teardown permutations. Preserve neutral World/Session capabilities and never generalize the named fixtures into blanket lifecycle acceptance.
6. **Finish command-contract and Host-policy audit:** the generic `SpellHandler::HandleUseItemOpcode()` packet adapter is now ratchet-protected and aggregate Trusted-runtime accepted at #51517340041: it retains generic item validation and forwards client bag/slot/spell-slot provenance unchanged to ordinary Core ItemUse execution, with no Bot/Engine dependency. Keep it as a protocol boundary; do not move packet schema into Engine. The concrete Host Coordinator include has been removed and accepted in §66. Owner-receipt registry reads are accepted behind compiled Engine functions at §67; assignment value contracts are split from the authority implementation header and accepted at §68. The seven owner-receipt identity/snapshot-evidence helper bodies are compiled in the Engine translation unit and accepted at §69. Continue inspecting remaining Host registry/policy reads, DTO schema coupling and command/result ownership; narrow only a demonstrated residual responsibility. Historical `CoreCommandContext` counts are not a current coupling metric.
7. **Preserve all safety fences:** stale GUID/generation, Group lifetime, Map/Instance, actor/target liveness, owner binding, CC, threat, interruption and cross-Map rejection remain mandatory.
8. **Require aggregate evidence for each source slice:** pure Engine tests, boundary ratchet, ARM64/Vanilla 5875 production build and Trusted Core-backed aggregate Runtime PASS. PR-safe may skip secret-backed runtime by policy; path-skipped generic CI Build is not code validation.

CBA-0 through CBA-2 are not closed until the addressed-assignment Host loop, remaining audit/lifecycle/contract items above have explicit evidence. Only then reconsider Phase 6 H3/H5, Phase 7A/7B and finally Phase 8. No merge, image publication, production deployment or live-realm change is implied.

The exact-victim melee-stop operation is command-only: Engine carries the observed victim GUID and snapshot intent; the owning-Map host validates live attack state and invokes native AttackStop(). The result contract preserves Useless, Impossible, Failed and Success so a stale victim cannot be confused with a completed stop.


## AttackTargetAction command-only boundary

`AttackTargetAction` is a `CoreCommandAction`: Engine policy retains snapshot hostility, crowd-control protection, current hostile lease and selected-target checks, and sends only the target GUID plus the MainTank-assist GUID. Production `PartyBotAI` and `SimulatorCoreAdapter` independently re-resolve the actor and target on their owning Map, validate Bot/snapshot Map and instance identity, exact live selection/target, Group MainTank assist, live CC, GM/evade and `CanAttack`, actor lost-control/unattackable/mounted state, and current victim state. The host alone invokes native `Player::Attack(target, true)` and verifies victim/selection plus unchanged target health/threat. This is an auto-attack request only; subsequent swings and damage/threat remain owned by Core's normal combat update. Trusted [#50975650842](https://github.com/tyrael9/core/actions/runs/50975650842) accepted the current ARM64/Vanilla 5875 build and simulator fixture (`registered=1 selected=1 accepted=1 noImmediateDamageOrThreat=1 staleFriendlyRejected=1 selectionDriftRejected=1`); PR-safe [#50975657813](https://github.com/tyrael9/core/actions/runs/50975657813) passed public validation/build. The Architecture Gate remains open.


9. **Keep the DecisionTrace service boundary ratcheted:** Config sampling and log output now remain Host-owned, the Engine writer accepts only detached values and a callback, and `ATTR_PRINTF(2, 3)` preserves format safety. Do not reintroduce Core Config/Log/World includes into `DecisionTrace.cpp`; continue the remaining CBA-0 observer, session and Map lifecycle inventory.

## 2026-12-24 PT — Population-area AI Map identity regression (aggregate Trusted-runtime accepted)

Source review found that `PopulateAreaBotAI::BeforeAddToMap()` created a destination Map and used it for random walk-position selection, but then changed only `SetLocationMapId()`. Since `MapManager::CreateMap()` does not update the Player's current Map pointer, the later login path's `GetMap()->Add()` could still insert through the source Map. The fixes at `09269fc` and `6bc5731` compute the target continent instance, update it before Map creation, cap walk-position sampling at 64 attempts with instance rollback on failure, relocate, and bind the returned Map through `SetMap(map)`. The Core simulator regression uses a valid Player::Create race-start location and verifies destination Map pointer, MapId, InstanceId and position on the same not-yet-added Player. Trusted [#51558268409](https://github.com/tyrael9/core/actions/runs/51558268409) passed standalone destination binding, and the integrated DB-login callback evidence is recorded in the paragraph below.

The actual `PopulateAreaBotAI::BeforeAddToMap()` callback is now exercised inside the DB-backed `LoadFromDB()` flow at Trusted #51654126758; it changes the source Map and the final Map insertion retains the destination Map/instance/position. This does not cover later dungeon/taxi fallback or online reattach across a replacement Session. Feature work remains paused until the full Architecture Gate closes.

Trusted #51654126758 now accepts the actual PopulationAreaBotAI callback inside disposable-DB LoginQueryHolder/LoadFromDB, including the source-to-destination Map/instance transition and final destination position after Map insertion. The remaining lifecycle gates are later dungeon/taxi fallback ordering, online reattach through a replacement Session, and deliberate QueryHolder failure. Keep combat features paused until these narrower lifecycle edges and the remaining 31-touchpoint/observer audit close.


### ItemUse correlation store — Trusted runtime acceptance

The full Trusted run [#52433143139](https://github.com/tyrael9/core/actions/runs/52433143139) passed pure store tests, the complete Core Boundary ratchet, Configure, Linux ARM64/Vanilla 5875 server+realm production build and Core-backed simulator (CoreMapLifecycle=1, aggregate Runtime PASS). The earlier F62b failure was also resolved in that run; no causal link to the ItemUse extraction is asserted.

### World-thread Group roster capture adapter (§79; Trusted-runtime and PR-safe build accepted)

The Core Group-slot traversal and permanent-Bot provenance lookup have moved to Host-only PartyBotWorldRosterObservationCapture.*. The WorldLifecycleService start callback now delegates through PlayerBotMgr to PartyBotWorldLifecycle.*: that Host module captures the detached DTO frame, publishes it through GroupRaidObservationStore, then expires stale Map partitions using the existing 5000ms bound. The capture header exports value types only; Group/ObjectMgr/PlayerBotMgr dependencies remain in its .cpp. No Group/Player pointers cross the adapter boundary and no worker-thread timing or Engine policy changes. Trusted [#52472460239](https://github.com/tyrael9/core/actions/runs/52472460239) passed the full 17-step ARM64/5875 build and Core-backed simulator (aggregate Runtime PASS; artifact [#18125226357](https://github.com/tyrael9/core/actions/runs/52472460239/artifacts/18125226357)); PR-safe [#52472466383](https://github.com/tyrael9/core/actions/runs/52472466383) passed public validation/build and skipped only private fixture runtime by policy.

### World Map-update phase ownership — WorldLifecycleService (§80; Trusted-runtime and PR-safe build accepted)

The generic pre-fan-out and post-worker World Map-update callbacks no longer travel through MapRuntimeObserver. MapManager::Update() dispatches the callbacks through World, which forwards synchronously to the installed optional WorldLifecycleService on the World thread. PlayerBotMgr delegates to the PartyBot Host module: roster capture/publication and the existing 5000ms Map-partition expiry happen before Map worker fan-out; Group/Raid reduction and arbitration happen after workers join and MapManager completes transfer/unload work. The owning-Map Map-update callback now carries detached MapUpdateFinishedObservation identity/GUID values through MapRuntimeObserver; other Map/actor observations also remain value-only. The source ratchet pins the two original call sites and detached-value route. No callback timing or gameplay policy change is intended. Trusted [#52472460239](https://github.com/tyrael9/core/actions/runs/52472460239) passed the full 17-step ARM64/5875 build and Core-backed simulator (aggregate Runtime PASS; artifact [#18125226357](https://github.com/tyrael9/core/actions/runs/52472460239/artifacts/18125226357)); PR-safe [#52472466383](https://github.com/tyrael9/core/actions/runs/52472466383) passed public validation/build and skipped only private fixture runtime by policy.

### Observer registration and Host helper interface split (§81; Trusted-runtime and PR-safe build accepted)

PartyBotMapObserver.h now contains only registration functions. Engine-facing Spell correlation operations are declared beside the Host-owned value store; the live follow-state snapshot helper is declared by PartyBotFollowMovementCapture.h and implemented in PartyBotMapObservationCapture.cpp. PartyBotAI.cpp and Map capture no longer include the observer header for correlation access; PartySnapshotBuilder.cpp uses the dedicated follow-capture header and the Spell correlation store header. CoreCombatSimulator.cpp also includes the Spell correlation store header directly for its simulator Host Spell lifecycle callbacks, while retaining its separate observer include only where it exercises observer behavior. The helper retains same-Map-thread Player access and outputs only GUID/formation values. No correlation lifecycle, snapshot semantics, callback order or runtime policy changed. Trusted [#52472460239](https://github.com/tyrael9/core/actions/runs/52472460239) passed the full 17-step Linux ARM64 / Vanilla 5875 build and Core-backed simulator (pure Engine tests, Core Boundary ratchet, report collector, Configure, production build, simulator passed=1 exitCode=0 and aggregate Runtime PASS; artifact [#18125226357](https://github.com/tyrael9/core/actions/runs/52472460239/artifacts/18125226357)). PR-safe [#52472466383](https://github.com/tyrael9/core/actions/runs/52472466383) passed public validation and ARM64/5875 build, skipping only private fixture-secret/runtime steps by policy. Generic CI Build was path-filter skipped, not failed.


### ItemUse lifecycle observer isolation (§82; Trusted-runtime and PR-safe build accepted)

The six generic ItemUse lifecycle callbacks are now implemented by a dedicated Host-side PartyBotItemUseObserver, separate from PartyBotMapObserver. The existing RegisterPartyBotMapObserver() public entry point remains stable and registers both subscriptions; if the second registration fails, it removes the first to avoid a partial observer installation. The ItemUse observer continues to resolve the live actor and perform the exact Map, instance, Map-lifetime and Player binding-generation checks before invoking PartyBotAI tracker hooks. The ItemUse correlation store's value-only records and copy/consume lifecycle are unchanged. The Core Boundary ratchet requires the six callback methods, dedicated source/header, rollback behavior and single production CMake registration. Trusted [#52483282008](https://github.com/tyrael9/core/actions/runs/52483282008) passed all 17 steps: pure Engine tests, full Core Boundary ratchet, report collector, Configure, Linux ARM64 / Vanilla 5875 server+realm build, simulator harness/fixture preflight and Core-backed simulator. The simulator reported CoreMapLifecycle=1, F48/F49 real ItemUse validation PASS, GDB inferior and wrapper exit 0, and aggregate Runtime PASS; logs [artifact #18128639120](https://github.com/tyrael9/core/actions/runs/52483282008/artifacts/18128639120). PR-safe [#52483290119](https://github.com/tyrael9/core/actions/runs/52483290119) passed all public validation and ARM64/5875 production-build steps; private fixture/runtime steps were skipped by policy. Generic CI Build was path-filter skipped, not failed.


### Spell Action observer isolation (§83; Trusted-runtime and PR-safe build accepted)

The generic Spell prepare/finish callbacks now live in the dedicated Host-side PartyBotSpellActionObserver, separate from Map lifecycle and partition observation. Prepare still validates the current actor and exact Map/instance/lifetime before recording detached SpellActionCorrelation; finish consumes the value correlation once, validates actor/Spell identity, projects the target miss condition and reports the terminal. Map removal and Map destruction continue to retire Spell correlations on the lifecycle observer. The stable aggregate registration entry point installs Map, ItemUse and Spell observers atomically and unregisters in reverse order.

Trusted [#52485730127](https://github.com/tyrael9/core/actions/runs/52485730127) passed the full Core-backed simulator (`CoreMapLifecycle=1`, simulator `passed=1 exitCode=0`, GDB inferior/wrapper exit 0, aggregate Runtime PASS; artifact [#18129603732](https://github.com/tyrael9/core/actions/runs/52485730127/artifacts/18129603732)). PR-safe [#52485733908](https://github.com/tyrael9/core/actions/runs/52485733908) passed public validation and ARM64/5875 build; private fixture/runtime steps were skipped by policy.

### Point Movement completion observer isolation (§84; Trusted-runtime and PR-safe build accepted)

The generic Point Movement completion callback is hosted by PartyBotPointMovementObserver.*. It retains the live Player re-resolution and exact Map/instance/lifetime checks, and forwards the unchanged opaque request identity, point ID and terminal facts. The aggregate registration owner installs five subscriptions after this step; failed registration rolls back previously installed subscriptions and normal unregister is reverse-order. Trusted [#52490068998](https://github.com/tyrael9/core/actions/runs/52490068998) passed the full ARM64/5875 build and Core-backed simulator (`CoreMapLifecycle=1`, `passed=1 exitCode=0`, aggregate Runtime PASS; artifact [#18131613587](https://github.com/tyrael9/core/actions/runs/52490068998/artifacts/18131613587)). PR-safe [#52490077730](https://github.com/tyrael9/core/actions/runs/52490077730) passed public validation and build; private simulator skipped by policy.

### Owning-Map snapshot observer isolation (§85; Trusted-runtime and PR-safe build accepted)

The borrowed `MapRuntimeObserver::OnMapUpdateFinished(Map&)` callback now lives in PartyBotMapSnapshotObserver.*, separate from Player/Map teardown routing. It still captures live Core values synchronously on the owning Map thread, then publishes only a detached frame via GroupRaidObservationStore; no Map pointer reaches Engine. Trusted [#52562854452](https://github.com/tyrael9/core/actions/runs/52562854452) passed the full Core-backed simulator (`CoreMapLifecycle=1`, `passed=1 exitCode=0`, aggregate Runtime PASS; artifact [#18161024097](https://github.com/tyrael9/core/actions/runs/52562854452/artifacts/18161024097)). PR-safe [#52562862649](https://github.com/tyrael9/core/actions/runs/52562862649) passed public validation/build and skipped private runtime by policy. §90 later replaces the borrowed callback signature with a detached Map-update DTO while preserving this dedicated subscription/registration boundary.

### SessionOwnedAIContext no-provider capability fallback matrix (§86; Trusted-runtime and PR-safe build accepted)

One non-null generic SessionOwnedAIContext with no WorldSessionPolicy provider is covered for save, ItemUse, Race Change, account-match, Battleground reward, keep-alive, Who List and socketless-packet fallback behavior. Trusted [#52565969659](https://github.com/tyrael9/core/actions/runs/52565969659) passed the Core-backed simulator with `noPolicyContextDefaults=1`, `CoreMapLifecycle=1`, simulator `passed=1 exitCode=0` and aggregate Runtime PASS (artifact [#18163637730](https://github.com/tyrael9/core/actions/runs/52565969659/artifacts/18163637730)). PR-safe [#52565980305](https://github.com/tyrael9/core/actions/runs/52565980305) passed public validation/build and skipped private runtime by policy.

### WorldSessionPolicy live-provider replacement matrix (§87; Trusted-runtime and PR-safe build accepted)

One Session retains the same generic SessionOwnedAIContext/AI while its optional non-owning WorldSessionPolicy pointer changes A→B→A→null. The fixture verifies immediate re-evaluation of save, Who List, managed-character account authorization and Battleground reward capabilities, keep-alive behavior, provider lifetime extending beyond the Session, and provider detachment before destruction. No production behavior or interface changes.

Trusted [#52568385777](https://github.com/tyrael9/core/actions/runs/52568385777) passed pure Engine tests, the Core Boundary ratchet, Linux ARM64/Vanilla 5875 build and the full Core-backed simulator (`providerSwapMatrix=1`, `noPolicyContextDefaults=1`, `CoreMapLifecycle=1`, `passed=1 exitCode=0`, aggregate Runtime PASS). PR-safe [#52568395089](https://github.com/tyrael9/core/actions/runs/52568395089) passed public validation/build and skipped only the private simulator by policy. Generic CI Build was path-filter skipped, not failed.

**Current focus (§97):** source-check the first seven generic PlayerAI lifecycle callbacks, now documented in CORE-BOUNDARY-AUDIT.md §3.4A with exact dispatch sites, timing, pointer/value boundary, owner and bounded CI evidence. The next slice is the detached MapRuntimeObserver family (Map lifecycle, Spell prepare/finish, six ItemUse events and PointMovement terminal). The §96 count correction is recorded in the audit and its 42+1 current path inventory is in §3.1B. The Architecture Gate remains OPEN and feature tracks remain paused.

**2026-12-29 Host inventory checkpoint:** the bounded review of all 47 C++ source/header files under `src/game/PlayerBots/` outside `Engine/` found no Host-side direct GroupRoster/MapMemberPartition/GroupRaid registry use. The only `PartyCoordinator&` Host API is the explicitly simulator-only legacy snapshot-builder overload; production uses the immutable Coordinator incarnation ID. See `CORE-BOUNDARY-AUDIT.md` §3.2. This does not close the method-level Host-policy audit.

**Accepted simulator Session lifetime correction (§89):** the DB-backed roster fixture re-queries `World::FindSession()` after its retirement attempt and rebinds any surviving active Session away from the stack-local roster Manager provider. Implementation/ratchet: `1c74feb` / `a6d8d3c`. PR-safe [#52622192749](https://github.com/tyrael9/core/actions/runs/52622192749) passed the public validation/build path; Trusted [#52622183675](https://github.com/tyrael9/core/actions/runs/52622183675) passed the full Core-backed simulator (`CoreMapLifecycle=1`, DB roster and DB-backed Session markers all `1`, aggregate `Runtime PASS`; artifact [#18188941022](https://github.com/tyrael9/core/actions/runs/52622183675/artifacts/18188941022)). The acceptance is bounded to this active-Session-map retirement-failure guard; it does not prove disconnected-session/provider teardown permutations.


### WorldSessionPolicy full capability replacement matrix (§88; Trusted-runtime and PR-safe build accepted)

The §87 fixture is extended to prove same-Session A→B→A→null re-evaluation across every `WorldSessionPolicy` capability: save permission, keep-alive, socketless packet eligibility, ItemUse client-origin attribution, Race Change, managed-character account authorization, Battleground reward eligibility and Who List visibility. The fixture retains the same generic `SessionOwnedAIContext` and AI. A real queued CMSG_BUG sentinel proves dequeue/block behavior; provider A/B intentionally disagree on the relevant decisions. The simulator helper's ItemUse and Race Change defaults remain `!hasSessionOwnedContext`, and keep-alive delegates to `PlayerBotMgr` unless the test explicitly enables an override. No production interface or behavior changed.

Trusted [#52604288954](https://github.com/tyrael9/core/actions/runs/52604288954) passed all pure tests, ratchet, ARM64/5875 server+realm build and full Core-backed simulator (`providerSwapMatrix=1`, `providerSwapItemUseRace=1`, `providerSwapSocketlessPackets=1`, `ordinaryClientOrigin=1`, `ordinaryRaceChange=1`, `CoreMapLifecycle=1`, `passed=1 exitCode=0`, GDB inferior/wrapper exit 0, aggregate Runtime PASS). PR-safe [#52604300376](https://github.com/tyrael9/core/actions/runs/52604300376) passed public validation/build and skipped the private fixture-backed simulator by policy. Generic CI Build was path-filter skipped, not failed. The wider Session lifecycle, 31 semantic CBA-0 touchpoints and Architecture Gate remain open.


### Temporary-control Session-owned observer routing (§93; Trusted-runtime and PR-safe build accepted)

The Host-side `ResolvePartyBotAIForObserver(Player*)` helper centralizes callback ownership when temporary Player control replaces the active `Player::AI()`. It returns the active PartyBotAI only when it remains bound to the Player, otherwise it checks the Session-owned AI and requires that AI's `me` to be the same Player. Point Movement terminals, correlated ItemUse continuation/terminal callbacks and Spell finish correlation use this helper. New ItemUse dispatch starts and Spell prepare callbacks intentionally remain active-AI-only.

Trusted [#52656311822](https://github.com/tyrael9/core/actions/runs/52656311822) and PR-safe [#52656317402](https://github.com/tyrael9/core/actions/runs/52656317402) passed. The Trusted F39e fixture delivered one correlated Interrupted Point Movement terminal while temporary control was active, cleared the exact request, restored the Session AI and retired the Session; the complete simulator reported `CoreMapLifecycle=1`, `passed=1 exitCode=0` and `Runtime PASS`. This accepts the shared owner resolver at the tested Point Movement runtime scope. ItemUse/Spell temporary-control observer notification runtime coverage is a separate §94 item.


### Temporary-control ItemUse and Spell observer notification coverage (§94; Trusted-runtime and PR-safe build accepted)

F39f uses a real in-Map simulator Player and Session-owned PartyBotAI, then switches the active AI through SetControlledBy / UpdateControl / MoveFollow. Pre-control ItemUse dispatch-start and Spell-prepare notifications seed Host-owned correlations. While PlayerControlledAI is active, new ItemUse and Spell starts create no Bot correlation or pending tracker state. The already-correlated ItemUse child preparation, dispatch completion, mutation and child terminal, plus the Spell terminal, reach the retained Session-owned PartyBotAI. The fixture checks exact owner identity, terminal results, correlation/tracker retirement, original AI restoration and Session retirement.

Trusted [#52663942310](https://github.com/tyrael9/core/actions/runs/52663942310) passed the complete Linux ARM64/Vanilla 5875 validation and private Core-backed simulator. F39f reported player=1 bot=1 itemListener=1 spellListener=1 dispatch=1 spellPrepared=1 control=1 newItemRejected=1 newSpellRejected=1 child=1 itemTerminal=1 itemRowsRetired=1 spellTerminal=1 newSpellAbsent=1 resumed=1 retired=1; top-level CoreMapLifecycle=1, passed=1 exitCode=0, aggregate Runtime PASS. PR-safe [#52663947934](https://github.com/tyrael9/core/actions/runs/52663947934) passed public tests, full source ratchet, ARM64/5875 build and harness syntax; private simulator skipped by policy.

This accepts registered Host observer notification/ownership routing with a real in-Map Player/WorldSession. It does not synthesize a real client ItemUse packet or call actual Player::CastItemUseSpell / Spell::prepare gameplay; existing F42 and Spell lifecycle fixtures cover those separate Core paths.
### Temporary-control ItemUse slot-skipped continuation (§95; Trusted-runtime and PR-safe build accepted)

F39f sends NotifyPlayerItemUseSlotSkipped(actorGuid, dispatchId, 1) while temporary control is active and before dispatch close. The successful child terminal remains AllSucceeded and the final ItemUse aggregate reports skippedSlotCount=1. Trusted [#52665670909](https://github.com/tyrael9/core/actions/runs/52665670909) passed the complete Core-backed simulator; the F39f marker fields remained 1, and the aggregate reported CoreMapLifecycle=1, passed=1 exitCode=0 and Runtime PASS. PR-safe [#52665677355](https://github.com/tyrael9/core/actions/runs/52665677355) passed pure tests, full source ratchet, ARM64/5875 build and harness syntax. This accepts the Host observer notification continuation, not real client packet delivery.

# PartyBotEngine architecture

## 1. Goal and design authority

Build a complete, independent, raid-wide cooperative AI for the deployed Vanilla 1.12.1 (client build 5875) vMaNGOS Core. The tactical domain is the entire Core Group: a five-member party and a 20-/40-player raid use the same model at different roster sizes. Human Players and Bots are participants in one shared model. Each Bot executes locally, but no Bot or subgroup plans independently.

The goal is not to incrementally patch or rename existing class rotations. PartyBotEngine is the sole decision authority for every Bot decision it owns and composes generic, class, role, Group/Raid and encounter strategies into one decision loop.


## 1A. Normative Core boundary — plugin-like Engine, thin adapter

PartyBotEngine is an in-process, plugin-like policy module. “Plugin-like” describes the dependency and responsibility boundary; it does not claim that the current vMaNGOS server provides a dynamically loadable plugin ABI. The Engine consumes value-only observations and issues commands through a narrow Core adapter on the owning Map thread. The Core remains authoritative for game rules and executes those commands with its ordinary Player/Unit/Spell/Movement semantics.

The following are architectural constraints, not optional cleanup preferences:

1. **Policy stays in PartyBotEngine.** Class, role, healing, tanking, DPS, threat, target ownership, Group/Raid assignment, encounter and action-selection decisions belong under `PlayerBots/Engine`. Generic Core classes must not call Engine policy, coordinators, registries, assignment authorities or simulator code.
2. **Core executes ordinary commands.** Bot actions should call existing Core APIs (for example `Player::CastSpell`, `Player::Attack`, `MotionMaster` and item-use APIs) through audited adapters. Core applies its normal validation, cast time, GCD, cooldown, power, Aura, proc, threat, movement and item semantics. A Bot-originated action must not cause a special reordering, deferral or bypass of those semantics.
3. **No Bot-specific branches in generic gameplay paths.** Do not add `m_partyBot*` state, `PartyBotEngine` includes/namespaces, Bot-specific enums, or checks such as “if Engine action” to generic `Spell`, `Unit`, `Player`, `Group`, `Map`, `SpellCaster`, `MotionMaster`, `World` or other shared Core code. Generic Session cleanup must likewise depend on neutral `SessionOwnedAIContext` presence/capabilities, not branch on whether the context identifies itself as a Bot.
4. **Only narrow, domain-neutral Core seams may remain.** Where existing APIs cannot expose a required lifecycle fact, add the smallest reusable observer/command seam. It must be optional, default to no-op, carry generic Core values/identity rather than PartyBot types, and must not make tactical decisions or alter ordinary gameplay behavior. Prefer one documented bridge boundary over scattered hooks. Point movement follows this pattern: Core generates an opaque movement-request identity and reports a value-only `PointMovementFinishedObservation` containing mover GUID, Map ID, instance ID, Map lifetime generation, point ID, natural-completion flag and final distance. The dedicated PartyBotPointMovementObserver (separate from Map lifecycle observation) resolves the mover by GUID on the owning Map thread and revalidates the original Map identity/lifetime; the Host movement bridge alone maps the opaque request identity to Engine ActionId/EncounterId and applies its arrival tolerance; no borrowed `Unit*` crosses the generic observer API. The F39b simulator fixture additionally checks the legacy `MotionMaster::MovementExpired(true)` stack-reset path: the top correlated request is Interrupted, the exact underlying Point generator is reset/re-exposed, and its non-arrival terminal is Failed rather than Reached. This is a runtime contract test only; it does not change generic MotionMaster or PointMovementGenerator behavior. Trusted [#52415276328](https://github.com/tyrael9/core/actions/runs/52415276328) passed the exact F39b pre-expiry identity and reset-terminal assertions (`bIdentityCaptured=1`, `bInterrupted=1`, `aResumed=1`, `aFailedClosed=1`, distance 4.000), full CoreMapLifecycle and aggregate Runtime PASS; artifact [#18099973857](https://github.com/tyrael9/core/actions/runs/52415276328/artifacts/18099973857). F39c separately exercises a real in-world PartyBotAI Player leaving its source Map through Map::Remove(false): OnMapLeave() retires the pending Point Movement request before detached MotionMaster destruction, and a late terminal is ignored. Trusted [#52630957271](https://github.com/tyrael9/core/actions/runs/52630957271) reported mapRemoveDetached=1, pendingCleared=1, lateTerminalIgnored=1, sessionRetired=1, CoreMapLifecycle=1 and aggregate Runtime PASS; PR-safe [#52630965784](https://github.com/tyrael9/core/actions/runs/52630965784) passed public validation/build. This does not claim a finalization callback during MotionMaster destruction or blanket lifecycle closure. F39d separately covers normal Player death: Core's SetDeathState(JUST_DIED) clears the MotionMaster in-world, the active correlated Point generator emits exactly one matching Interrupted terminal through the observer, and PartyBotAI consumes its pending row before Session cleanup. Trusted [#52633701330](https://github.com/tyrael9/core/actions/runs/52633701330) reported deathApplied=1, generatorRetired=1, interruptedTerminal=1, pendingCleared=1, terminalCount=1 and sessionRetired=1, with full Runtime PASS; artifact [#18192708082](https://github.com/tyrael9/core/actions/runs/52633701330/artifacts/18192708082). PR-safe [#52633707833](https://github.com/tyrael9/core/actions/runs/52633707833) passed public validation/build. This accepts the normal death callback sequence only; it is distinct from §91 Map departure and does not make MotionMaster's destructor synthesize a callback. Follow/formation follows the same ownership rule: Engine maps its formation slot to distance/angle scalars, while the host only resolves the live target and invokes ordinary `MotionMaster::MoveFollow`; generic movement generators do not know about Bot slots or layout. Damage observation follows the same rule: generic Core emits a detached `PlayerDamageObservation` carrying damage, health-delta, timestamp, mitigation and Group/Map/Instance provenance; the PartyBot bridge converts it to `ObservedDamageEvent`, and Engine validates/routes it to the exact active encounter shard. The generic callback does not acquire PartyBot coordinators or make encounter decisions. Spell lifecycle observation follows the same rule: generic `Spell::prepare()`/`finish()` publish copied `PlayerSpellPreparingObservation`/`PlayerSpellTerminalObservation` values with opaque Spell runtime identity and actor/target/Map provenance; the optional PartyBotSpellActionObserver validates the live actor's Map lifetime and records/settles Engine action correlation only. Generic Spell contains no Bot types or policy, and the preparing observer does not choose or dispatch a cast.
5. **Observation is value-only.** Copy GUIDs, generations, timestamps and scalar facts on the owning thread. Do not retain Core object pointers or dereference foreign-Map objects across worker threads. Generic movement terminal payloads remain pointer-free, standard-layout, trivially-copyable values; source ratchets forbid Engine policy identifiers from generic movement/observer APIs. Cross-Map Group/Raid authority remains in the Engine's World-thread coordinator.
6. **Test infrastructure is not production gameplay.** Core-backed simulator setup, script swapping, fixture-only spell diagnostics and test database orchestration must live in a dedicated test target/runner, not in the production `mangosd` startup path or generic runtime classes. The `SqlQueryHolder` one-shot initialization-failure seam is guarded by `MANGOS_ENABLE_SQL_QUERY_HOLDER_FAILURE_INJECTION` and is compiled only when the opt-in `BUILD_PARTYBOT_CORE_SIMULATOR` option is enabled; normal production configurations compile no injection API or branch. The §71 fixture passed Trusted [#52393383218](https://github.com/tyrael9/core/actions/runs/52393383218) with the exact query-slot failure, Manager/Session retirement, same-Entry retry and aggregate `Runtime PASS`; PR-safe [#52393391211](https://github.com/tyrael9/core/actions/runs/52393391211) passed public validation/build.
7. **Every Core touchpoint is auditable.** Any retained Core-side change needs an entry in `CORE-BOUNDARY-AUDIT.md` documenting why existing APIs are insufficient, why the seam is generic, its thread/lifetime contract, ordinary-Player behavior, and the tests that protect it.

## 1B. Owner Receipt compiled module

Owner Receipt value policy and registry-backed copying are isolated in `GroupRaidOwnerReceiptEngine.cpp`, with `GroupRaidOwnerReceiptEngine.h` as the Host-visible declaration surface. The module consumes detached PartySnapshot/GroupRaid values and keeps roster, observation and assignment-authority registry headers private to its implementation. Its public functions return copied value rows or detached evidence; no registry handle, authority object or Core gameplay pointer escapes. The module is compiled by both the production `game` target and the standalone pure Engine test runner. This is an internal Engine module boundary, not a new Core plugin ABI and not a change to Map-thread live capture or Core preflight ownership. The extraction is accepted at §70: Trusted [#52389547800](https://github.com/tyrael9/core/actions/runs/52389547800) completed the Core-backed simulator with aggregate `Runtime PASS`, and PR-safe [#52389559815](https://github.com/tyrael9/core/actions/runs/52389559815) passed public validation/build.

Live snapshot capture belongs to the host layer: `PlayerBots/PartySnapshotBuilder.*` in `PartyBotHost` may read Core Player/Map/Group/Spell state only on the owning Map thread and must immediately project it into `PartyBotEngine::PartySnapshot` value fields. The Engine policy directory must not own this Core-reading builder.

Map-update observation now uses the detached `MapUpdateFinishedObservation` value. `Map::Update()` copies only Map ID, instance ID, Map lifetime generation and Player GUIDs when an observer is registered, then synchronously relays that DTO through the lightweight `MapRuntimeObserver` registry. The generic registry translation unit does not include Core `Map.h` or `Player.h`. The dedicated `PartyBotMapSnapshotObserver` forwards the DTO to Host-only `PartyBotMapObservationCapture.*`; on the owning Map thread the Host re-resolves each GUID, validates `IsInWorld` and the exact Map/instance/lifetime identity, then samples local Group/AI/Spell/Aura/Heal facts and produces the existing detached `MapMemberPartitionFrame`. No borrowed `Map&` or `Player*` crosses the generic observer callback, and no Core pointer enters Engine storage or policy. The optional no-subscriber fast path and best-effort exception guard preserve the passive nature of the callback. This replaces the final borrowed Map observer without introducing a superficial `Map const&` read view. Spell action correlations remain separately owned by Host-only `PartyBotSpellActionCorrelationStore.*`; ItemUse correlation remains in `PartyBotItemUseCorrelationStore.*`; Point Movement completion remains in `PartyBotPointMovementObserver.*`, with each adapter re-resolving live actors locally and validating exact Map/instance/lifetime/binding fences.

`GroupRaidObservationStore` is the Engine-owned storage boundary for detached Group roster, Map-member partition and Group/Raid observations. Its facade accepts only copied identities, timestamps and value frames; it does not read Core objects. The World/Map Host retains all live `Group`, `Map`, `Player`, `AI`, `Spell` and `Aura` sampling on the correct owner thread. All production Host and Engine consumers—including the World-frame coordinator, PartySnapshot capture, Owner Receipt preflight, and inline Priest Direct Heal/Smite actions—use the same facade for publication, copied lookup, stale expiry, binding tombstones, Group/Raid reduction inputs and exact Map-lifetime retirement. The compiled `GroupRaidObservationStore.cpp` is the only production TU that includes/calls the concrete observation registries; pure tests may still access them to verify their low-level contracts. Trusted [#52421647099](https://github.com/tyrael9/core/actions/runs/52421647099) passed all 17 steps and full Core-backed simulator (`CoreMapLifecycle=1`, `passed=1 exitCode=0`, GDB inferior/timeout exits 0, aggregate `Runtime PASS`; artifact [#18103503087](https://github.com/tyrael9/core/actions/runs/52421647099/artifacts/18103503087)); PR-safe [#52421653619](https://github.com/tyrael9/core/actions/runs/52421653619) passed public validation/build with private runtime skipped by policy. This accepts storage ownership only and leaves live Core sampling and the borrowed Map callback on the owning Host thread.

The command-only set includes Group resurrection, self-resurrection, idle-selection clearing, hostile-target selection, exact-victim melee stop, selected-target Attack, unattackable-current-victim detach, CancelOwnCast, chase/distancing, point movement and dismount. `MovePointAction` sends a detached `CoreCommandMovePointIdentity` containing Actor/Map identity, Action/Point IDs, encounter scope and scalar geometry; the owning-Map host validates live coordinates with `MaNGOS::IsValidMapCoord`, rechecks the current Coordinator/Action scope, owns the opaque request identity and binding, calls native `MovePointWithObservation`, and fences terminal delivery by Map lifetime and Player binding generation. Simulator fixtures use the same detached MovePoint/StopPoint command values. Trusted #6275 accepted the host-level out-of-bounds rejection and no-side-effect fixture. `DismountForCombatAction` now sends only the selected hostile GUID; the owning-Map host re-resolves it, checks live mount/target/Map/selection/attackability/control/cast state, calls native `Player::Unmount()`, and validates postconditions. Trusted #6277 accepted its real-Core fixture, including resolver-free main/race/taxi contexts. The then-current baseline #6279 revalidated both slices and completed the full Trusted simulator with `CoreMapLifecycle=1`, `passed=1 exitCode=0` and aggregate `Runtime PASS`; PR-safe #6280 passed public validation and skipped private runtime by policy.

The production `PartyBotAI` host and simulator command bridge implement `CoreCommandRuntime`; command Actions use `CoreCommandAction` and narrow detached value contracts instead of passing a complete snapshot/context/coordinator into host callbacks. The legacy `CoreCommandContext` / `GetCoreCommandContext` / `CoreCommandCoordinator` compatibility facade is no longer a live command contract: the exhaustive 144-file PlayerBots scan found no consumer outside obsolete wrapper/base declarations, `DecisionContext` no longer constructs or converts to it, and `PartyCoordinator` is an Engine-owned concrete coordinator rather than a Core-host capability interface. The boundary ratchet rejects reintroducing those consumers. `DecisionContext` stores a `PartyCoordinatorCommandAccess` value, not a `PartyCoordinator&`: production contexts carry only the immutable shard-incarnation/key identity, while the compatibility pointer constructor is isolated to unregistered pure-test fixtures. Reservation, hostile-lease, threat-budget, trace-budget and snapshot-cache mutations resolve through this exact-shard façade; encounter metadata is read from the captured immutable `PartyCoordinatorEncounterView`. The owning-Map Host retains an opaque `PartyCoordinatorLease` strong lifetime pin because the Engine registry stores weak references. Production Host can test, compare, copy and release this lease but cannot dereference or extract its `PartyCoordinator`; concrete fixture access is isolated in the simulator-only `PartyCoordinatorLeaseSimulatorAccess` adapter. No Core object pointer or Resolver crosses the command boundary. Simulator-only test Actions resolve against an explicit Map inside the test host.

For low-coupling operations, `CoreCommandActorIdentity` is a seven-field detached value: actor GUID, snapshot owning Map/Instance, independently observed Bot-member Map/Instance, online and alive. The production and simulator hosts preserve the original two-source consistency fence. `SelectHostileTarget` and `ClearIdleTarget` use it with an expected GUID; ClearIdleTarget now has a dedicated live owning-Map fixture for stale actor, both Map/Instance sources, selection drift, combat/cast veto and no-side-effect checks. `StopFollowing` was migrated in `10ca0d2d` to ActorIdentity plus expected follow-target GUID; F43 Trusted #6363 verifies stale-target rejection, stop success and unrelated PointMovement preservation.

The boundary remains an in-process contract, not a standalone generic plugin ABI. The former `CoreCommandContext const&` signature-count snapshot at `76a11a2f80cd6000396a5945d36b8e880c16bbd3` is superseded: the legacy facade has no live PlayerBots consumers, and the DirectHeal/DirectDamage Start ownership migrations now keep Group/Raid assignment binding, rejection rollback and (for DirectDamage) ThreatBudget/action-scoped reservation ownership in Engine. The owning-Map host retains only final live Core identity/legality checks, ordinary Core cast dispatch and passive Spell correlation. Both threat-estimate paths use detached DTOs; DirectHeal carries actor/recipient/spell identity, snapshot epoch and minimal per-hostile threat facts rather than a complete PartySnapshot.

At source head [`be6902c`](https://github.com/tyrael9/core/commit/be6902c5969de89a97dfa69bbb0ba07790679a64), Group/Raid Spell terminal assignment mutation is also Engine-owned. `PartyBotAI::OnSpellCastFinished` captures a detached `GroupRaidAssignmentTerminalReceipt` only after matching the exact action/target/spell and owner binding; it does not acquire Group/Raid authority or apply assignment events. `PartyBotEngine::NotifyCoreSpellTerminal` validates the receipt and terminal identity, maps Succeeded/Failed/Interrupted (unknown values fail closed as Failed), acquires the exact Group authority and applies the assignment event. The boundary ratchet forbids authority mutation in the Host and positively requires Engine application plus `TestCoreSpellTerminalRoutesGroupRaidAssignmentToEngine`.

Trusted [#50975650842](https://github.com/tyrael9/core/actions/runs/50975650842) passed pure Engine tests, the source ratchet, report collector, Linux ARM64/Vanilla 5875 server+realm build and the Core-backed simulator (`CoreMapLifecycle=1`, `passed=1 exitCode=0`, aggregate Runtime PASS). PR-safe [#50975657813](https://github.com/tyrael9/core/actions/runs/50975657813) passed public validation and ARM64/5875 build; its secret-backed simulator was skipped by policy. These results accept the named source/fixture boundaries, not the remaining dungeon/taxi fallback, replacement-Session reattach, 31-touchpoint inventory or the full combat feature gates. Preserve liveness, both identity sources, stale-GUID, Map/Instance, CC, threat, interruption and cross-Map checks. Feature work remains paused while the Architecture Gate is open.

A required design test is: *Could an unrelated Core subsystem or a different in-process AI consumer use this seam without knowing PartyBot exists?* If not, the seam is too Bot-specific and must be moved behind the adapter or generalized.

World lifecycle follows the same rule: generic World holds only an optional non-owning WorldLifecycleService injected by the server composition root before initialization. It emits generic config-loaded, post-cache data-loaded, World-update and shutdown callbacks without naming any host manager or Bot type. The four callbacks have default no-op implementations, so an in-process consumer may override only the lifecycle boundaries it owns; World still null-checks the optional provider at each dispatch. The Core simulator contract fixture covers a no-op base service and an update-only consumer, while the source ratchet preserves all four null guards. Trusted [#52398780938](https://github.com/tyrael9/core/actions/runs/52398780938) passed the full ARM64/Vanilla 5875 build and Core-backed simulator (`noOpBase=1 partialUpdate=1 diff=37`, `CoreMapLifecycle=1`, aggregate `Runtime PASS`; artifact [#18093528950](https://github.com/tyrael9/core/actions/runs/52398780938/artifacts/18093528950)). The config-loaded callback is a no-argument notification; it never passes World& into host policy. Bot-specific settings are loaded and retained by PlayerBotMgr, not inserted into World's indexed config arrays; World.h contains no Bot-only config identifiers. Master.cpp injects the process-lifetime service, and PlayerBotMgr continues to implement all four callbacks. The callbacks preserve the existing sequence: config load, post-character-cache data load, World-thread update, then shutdown after map workers stop and before KickAll().

Session lifecycle policy follows the same rule: generic WorldSession may hold an optional WorldSessionPolicy pointer, and World injects one process-lifetime provider into every newly admitted session. The provider receives only copied scalar facts (account/player GUID, context presence and offline state). For Who List visibility, the session captures the provider's scalar ShouldIncludeSessionOwnedPlayersInWhoList() result on the World/session thread before dispatching asynchronous query work; the worker receives no policy/Core pointer. The provider must outlive all attached sessions. Bot-specific saving, temporary-account and ChatBot rules stay in `PlayerBotMgr`; generic Session, Character login and Battleground reward code query neutral capabilities only: `CanSavePlayerData()`, keep-alive, socketless-packet eligibility, item-spell client origin, character-load account authorization, Race Change mutability and `CanReceiveBattlegroundReward()`. The character-load exception is exact to registered GUID plus matching session account and an active entry; equality is the default. Battleground reward suppression is isolated to a registered PlayerBotMgr entry with a Session-owned AI context. Generic Player/WorldSession/Battleground interfaces expose no Bot-identity boolean. Forced socket-loss cleanup and Who List filtering use neutral `HasSessionOwnedContext()` presence. The Who List visibility scalar is now Trusted-runtime accepted at [#51471955345](https://github.com/tyrael9/core/actions/runs/51471955345): default-hidden, explicit-enabled and no-provider-hidden all pass; `HandleWhoOpcode()` copies the result into the async task before dispatch, and the worker does not call the policy provider.

The neutral `Unit::IsMovedByPlayer()` session-context classification has real Core-backed behavior evidence: one mover bound via `SetActiveMover` is suppressed with SessionOwned context attached, recognized as ordinary client movement after detach, suppressed after restore and reset cleanly. The same real Player fixture also verifies temporary-control restoration: `SetControlledBy(nullptr)` installs a distinct `PlayerControlledAI` while the Session retains its original AI, and `RemoveTemporaryAI()` restores that exact AI to the Player. Trusted [#51533885620](https://github.com/tyrael9/core/actions/runs/51533885620) reports `clientMoverBound=1 sessionOwnedMovementSuppressed=1 ordinaryClientMovementRecognized=1 sessionOwnedMovementRestored=1 clientMoverReset=1 temporaryAIInstalled=1 sessionOwnedContextRetained=1 temporaryAIReattached=1`, source-ratchet PASS, `CoreMapLifecycle=1`, GDB inferior exit 0, timeout-wrapper exit 0 and aggregate Runtime PASS. This does not close DB-backed login/save/account mismatch, runtime `BeforeAddToMap` order or online re-add across Session ownership.

Until the Core boundary audit is closed, new Healer/Tank/DPS/encounter behavior and new Bot-specific Core hooks are paused. Existing named milestones and their historical test evidence remain recorded, but they do not grandfather deep Core coupling into the target architecture.

Research and API boundaries:
- RESEARCH-CMANGOS.md
- RESEARCH-AZEROTHCORE.md
- VMANGOS-API-AUDIT.md
- ENCOUNTER-ARCHITECTURE.md
- GROUP-RAID-CONTRACT.md
- DECISION-TRACE.md

## Current Group/Raid implementation status (refreshed 2026-12-20 PT; canonical master Phase 7C.1–7C.6)

The product boundary remains one complete Core Group/Raid across all subgroups, with Human Players and Bots in one tactical domain and one global assignment namespace. Maps and subgroups are observation/execution partitions only; they are never independent planners. The earlier Foundation Phases 0–5 remain separate from the canonical Group/Raid subphases.

**7C.1–7C.4 are accepted** at their documented pure-contract, complete-roster, Map-owned observation, Group-wide reducer/consumer and Trusted producer/global arbitration boundaries. Product-scale evidence includes mixed 20/40-member Groups across four Maps.

**7C.5a–7C.5c are accepted** at bounded Trusted Core-runtime scope: addressed owner receipt/preflight, owner lease/membership/binding lifecycle, and real Core Succeeded/Failed/Interrupted action-result correlation. Acceptance remains bounded to their named runtime fixtures.

**7C.6a–7C.6j are accepted** at their documented additive Heal assignment, observation/profile, Group-wide coverage production, owner receipt/preflight, real Core Heal action/terminal and 20/40-member lifecycle boundaries. Additive slots remain per responsibility, not target-exclusive; multiple healers can cover distinct slots for one recipient. This does not close general healer threat/proc safety.

Phase 6 H3/H5 and Phase 7A/7B remain in progress. Unknown Heal effect/proc graphs remain fail-closed, the `m_timer > 0` deferred-cast veto remains, and no healer/Tank/DPS combat role is production-registered. Phase 8 encounter strategy has not started. See ROADMAP.md for current detailed evidence and next gates.

## Tank defensive-action contract

Tank defensive actions share the existing Engine scheduler and CoreAction lifecycle; they do not create a separate combat loop. Snapshot policy nominates a candidate only from complete, same-shard value data. Final execution rechecks mutable health, attacker, equipment, stance, spellbook, Aura, cooldown/GCD and Core castability on the map thread. A self-target defensive Aura may be declared NoThreat only when the exact supported DBC profile proves no hostile ThreatManager effect. Simulator acceptance remains bounded to the assertions it actually measures and never authorizes production registration.

## 2. Runtime authority: no hybrid AI

The runtime exposes two execution-authority modes plus a separate observe-only diagnostics mode.

### Legacy mode

The existing PartyBot implementation runs as it does today. This is retained for explicit rollback and controlled baseline comparison. It is not the target architecture.

### New Engine mode

PartyBotEngine owns all AI policy and action selection for the bot. No legacy class rotation, legacy healer routine, legacy tank/assist decision, legacy CC/dispell policy or legacy target selection may run as a fallback when the new engine has no candidate or cannot execute an action.

If a behavior is not implemented, the new engine may wait, defend through an implemented generic safety action, or report a deliberate no-op. It must not silently delegate to Legacy. This is an intentional development trade-off: incomplete behavior and poor combat performance are acceptable on the test realm; memory corruption, unsafe cross-thread access, unbounded work, server crashes and database/lifecycle corruption are not.

### Observe-only diagnostics

The current Shadow hook is a temporary development instrument. It may remain available to evaluate snapshots and policies without execution, or to compare a proposed decision against a live encounter. It is not a third mixed-execution mode and is not the end-state. Observe-only evaluation must never be mistaken for New Engine execution.

Runtime authority is implemented through `PlayerBot.EngineAuthority`: Legacy (0, default), Shadow (1, read-only Engine evaluation with Legacy execution), and NewEngine (2, exclusive Engine authority). NewEngine returns before Legacy follow/heal/combat/class policy. Unknown values fail safe to Legacy. Missing Engine behavior is a deliberate no-op, never a Legacy fallback.

## 3. Responsibility boundaries

### 3.1 PartyBotAI as the Core lifecycle host

PartyBotAI remains the vMaNGOS integration and lifetime host. It may handle:
- bot creation/removal and owner/group lifecycle;
- owner disconnect grace and reconnect persistence;
- safe map-thread update entry and map/instance transitions;
- initialization and cleanup of Core-owned resources;
- dispatching the current tick to the selected AI runtime.

It must not retain class-specific combat policy in the New Engine path. In particular, New Engine mode must not fall through to UpdateInCombatAI_*, old heal selection, old tank assist/taunt, old CC selection or old class-specific out-of-combat rotations.

The engine's eventual full behavior scope includes combat and non-combat decisions: following/formation, idle, pull/engage, class buffs, food/drink/rest, target selection, healing, threat, crowd control, interrupts, dispels, resurrection, recovery/regroup and encounter responses. Lifecycle mechanics such as preserving a bot across owner disconnect remain host responsibilities; deciding what the bot should do while following, resting or fighting belongs to the engine.

### 3.2 Shared Core primitives are allowed

New Engine may reuse audited vMaNGOS data and execution primitives: Player/Unit/Group/Map access, SpellStore, spell cast APIs, MotionMaster, threat manager, target validation, map relocation and existing low-level packet/core operations.

Reusing a low-level API or a safe utility is not reusing Legacy AI policy. Do not call a legacy method merely because it combines a useful Core operation with an old policy decision; extract or wrap the low-level operation behind an Engine-owned adapter after auditing its side effects.

## 4. Layered architecture

    PartyBotAI lifecycle / map-thread host
                  |
       PartyCoordinatorRegistry
                  |
       Raid-wide GroupCoordinator
          /          |           \
 Full GroupRoster  Encounter     Global assignments /
   + observations  Observation   reservations / leases
          \          |           /
        PartyBotEngine (one per Bot)
                  |
       State + Strategy Composition
                  |
       Cached Values / Trigger Scheduler
                  |
       Trigger Events -> Action Queue
                  |
    Prerequisites / Alternatives / Continuers
                  |
     Possible / Useful / Multipliers / Hard Constraints
                  |
       New vMaNGOS Action Executor
                  |
       Authoritative execution result
                  |
       State/value invalidation + raid-wide trace

There is one tactical coordination domain per complete Core Group/Raid generation. The Group roster includes human Players and Bots across subgroup metadata; each Bot owns its execution queue and map-thread executor, while target ownership, role responsibilities, mechanic assignments and reservations are resolved against the complete roster.

Map/instance-local snapshots or caches may be used to respect Core thread ownership and avoid dereferencing remote Map objects. They are observation/execution partitions only, not independent planners or assignment authorities. A five-member party is simply the five-member case of the same Group model.

## 5. Strategy composition

A bot's active strategy set is composed from independent dimensions rather than selecting one AI implementation by role:

1. State strategies: dead, idle, follow, preparing, resting, pulling, combat, recovery and regroup.
2. Generic strategies: self-preservation, target validity, range, line of sight, resource safety and movement constraints.
3. Class strategies: class spell book, class resources, forms/stances, damage/healing/utility actions and class-specific constraints.
4. Role strategies: tank, healer, ranged DPS, melee DPS and support priorities.
5. Group/Raid strategies: globally shared target/add ownership, threat recovery, healing/CC/interrupt/dispel/resurrection and mechanic assignments, reservations and formation.
6. Encounter strategies: boss/add identity, phases, abilities, debuffs, positioning and encounter-specific vetoes/actions.

Strategies may add, modify or veto candidates. A role is context and policy composition, not a separate executor or a migration boundary. A Priest Healer still has one queue and one final arbitration step for its generic, Priest, healer, party and encounter actions.

## 6. Decision cycle

The target decision loop follows the CMaNGOS Strategy/Trigger/Action/Value/Multiplier model, with vMaNGOS-owned value types and execution adapters.

1. Update context: obtain the complete Group/Raid roster observation, the Bot's local state and the shared EncounterObservation/mechanic state; refresh only invalidated or expired cached values.
2. Select state and strategies: determine the bot's state and active state/class/role/party/encounter strategies.
3. Evaluate triggers: run due triggers according to their check cadence; triggers should consume cached values and remain cheap.
4. Create events and actions: active triggers enqueue named actions with relevance, target and parameters.
5. Expand action nodes: prerequisites, alternatives and continuers express dependencies and fallback behavior explicitly.
6. Check Possible: spell known, target valid, alive/attackable, range, LOS, form/stance, cooldown, GCD, mana/resource, movement and Core restrictions.
7. Check Useful: evaluate whether the action advances the current goal; account for missing health, incoming heals/HoTs, threat risk, CC, interrupt windows, encounter mechanics and resource cost.
8. Apply multipliers and vetoes: adjust relevance for context; hard safety constraints remain explicit eligibility checks, not soft scores.
9. Coordinate and arbitrate against the whole Group/Raid: resolve global assignments and reservations, then select compatible actions across GCD, targeting, movement and utility channels. No per-Bot or per-subgroup tactical decision may bypass the shared context.
10. Revalidate and execute: resolve GUIDs on the current map and revalidate immediately before calling the vMaNGOS executor.
11. Consume result: distinguish accepted, failed, impossible, interrupted, cancelled and skipped results. Invalidate affected cached values and schedule next actions when appropriate.
12. Trace: record why the decision was made and what the Core actually did.

A candidate selection is not an execution. A successful target lookup is not a successful cast. Every action result must have an explicit outcome.

## 7. Action queue and ActionNode semantics

The current candidate vector and one-winner-per-channel arbitration are only the first skeleton. The complete engine should support:
- named actions with parameters and stable identity;
- relevance/priority and deterministic tie breaking;
- per-action Possible and Useful checks;
- prerequisites that must run before the requested action;
- alternatives when the original action cannot run;
- continuers after an action succeeds;
- action result listeners and event/result overrides where needed;
- duplicate/loop suppression and bounded queue processing;
- independent arbitration for GCD, targeting, movement and utility actions.

Do not implement the full CMaNGOS surface mechanically. Add a semantic only when a concrete Vanilla behavior needs it, while preserving the same clear decision lifecycle.

Current implementation slices:
- `ActionQueue` is a per-dispatch, report-index queue. It is bounded to 32 entries, orders by priority with stable FIFO ties and is drained by `ExecuteSelected` with an eight-action ceiling. It does not retain work across updates.
- `PendingActionQueue` is bounded (32 entries), Engine-owned and called from `ExecuteDecisionCycle` under NewEngine authority. It copies value-only candidate/owner data, uses action-specific bounded TTLs and stable FIFO identity, revalidates Possible/Useful/threat/multipliers/channels/context on every dequeue, and is cleared by encounter/party/map/instance/lifecycle reset.
- F30–F38 add immediate-plus-pending dispatch with one shared eight-action ceiling, channel and cumulative threat arbitration, 3-second fairness promotion, bounded Core Spell/ActionResult listeners, typed AND/alternative dependencies, continuation gating, wrap-safe expiry, idempotency tombstones and a separate ready backlog when the pending queue is full. Children always return through ordinary pending dispatch; Core callbacks never execute them directly.
- Typed movement/item terminal sources and production Core action adapters remain open. A queued candidate is never permission to retain or dereference a Core object.


## 8. Values and trigger scheduling

Value is the shared, named interface to decision facts. Values should be typed and cached for a bounded epoch or duration. Values must read from PartySnapshot/coordinator/Core adapters; they must not retain unsafe Core pointers across updates.

Trigger definitions include name, cadence/check interval, active predicate and action/event handlers. Triggers that depend on the same party facts must reuse the same cached value/snapshot rather than rescan the group or hostile set for each bot/trigger. State transitions and explicit invalidation can force refresh before the normal interval.

Implemented cache/scheduler foundation:
- `CachedValue<T>` is a named typed adapter over a per-bot, map-thread-confined `ValueCache`. Cache keys include C++ value type and snapshot epoch; entries expire at a wrap-safe TTL deadline and may be invalidated by name or all at once. Zero/ambiguous TTL metadata bypasses storage. The cache holds at most 128 entries and computes without caching when full rather than evicting live facts.
- `Trigger::GetCheckIntervalMs()` defaults to zero, preserving every-update evaluation. Nonzero intervals are gated by a bounded per-bot `TriggerScheduler`; explicit trigger/all invalidation can force an early poll. If the scheduler table is full, an untracked trigger is evaluated every update rather than starved.
- The Engine attaches its cache to evaluation and execution contexts. Existing Shadow triggers remain every-tick until a concrete strategy opts into a slower cadence. PartyBotAI explicitly invalidates all decision facts and trigger schedules on Core death/resurrection, spell prepare/finish, successful target switches, encounter start/end, owner reconnect/removal and party/map/instance coordinator changes. Coordinator/mode teardown clears the scheduler table; state events force an early next poll. Future state-machine transitions must add their own invalidation calls; the scheduler never guesses that a state change occurred.

## 9. Group/Raid snapshot and global coordinator

### 9.1 Complete Group/Raid observation

Build an immutable, value-only observation for the complete Core Group roster, not a selected five-member party or raid subgroup. It must include, on demand:

- Group ID and membership generation, complete roster count/completeness, snapshot epoch and encounter identity;
- every human/Bot member GUID, subgroup metadata, class, role, level, online/in-world/alive/combat state, health/power, map/instance, position, target/victim, cast and relevant auras/control state;
- current Main Tank plus global Tank/healer/support responsibilities and all target/add/mechanic assignments;
- all current encounter hostiles/adds relevant to Group members, their victims, health, threat references and relevant aura/control state;
- encounter/boss phase, mechanic observations, hazard geometry, GameObject state and active global reservations/leases;
- spell facts required by active actions where audited: known spell, GCD/cooldown, resource, range and LOS.

Subgroup is descriptive metadata only. It may be consulted where the actual Vanilla/Core mechanic is subgroup-limited, but it must never reduce the roster scanned for AI coordination or create an independent tactical context. Human members are observed in the same model as Bots. A member outside the current encounter Map/instance remains in the roster with explicit location/availability facts, but is not treated as an eligible local actor.

Snapshots contain GUIDs, numeric identifiers and scalar/value facts, not live Player/Unit/Spell/Aura pointers. Unknown, stale, inaccessible and incomplete facts remain explicitly unknown; do not guess role, threat, distance, spell state, mechanic phase or actor availability.

### 9.2 Global coordinator ownership

The target architecture has one authoritative coordinator for the complete Core Group identity and membership generation. It owns raid-wide target/add leases, mechanic assignments, healing/CC/interrupt/dispel reservations, role responsibilities, spatial assignments and encounter lifecycle. Conflicts are resolved once across the whole roster, not independently per five-member subset.

The current map/instance-keyed PartyCoordinator shards are an implementation constraint, not the final tactical boundary. They may remain as map-thread-local observation/cache partitions, but they cannot own mutually unaware target/mechanic assignments or reservations. Those decisions must be globally reconciled through the Group/Raid authority. If multiple Maps update in parallel, exchange only immutable GUID/scalar observations and serialize or otherwise safely arbitrate global ownership; never dereference a Core object from another Map thread.

Each action still executes on the actor's owning Map thread. The executor re-resolves actor/target GUIDs and validates current Group membership, Map/instance, life, range, LOS, aura/control, cast/resource state and the exact global assignment generation immediately before side effects. Cross-map transitions invalidate local observations and make affected assignments unavailable until globally reconciled.

The existing audits of Group roster reads, packet processing, Map resolution, attackers and threat APIs remain the source of truth. Extend VMANGOS-API-AUDIT.md for each new adapter before relying on it.

## 10. New vMaNGOS Action Executor

The executor is the only boundary allowed to produce in-game side effects for New Engine decisions. It owns audited adapters for:
- cast spell / item / pet action;
- select target / assist / stop attack;
- attack start / taunt / threat recovery;
- movement / follow / formation / disengage;
- crowd control / interrupt / dispel / heal / resurrection;
- food, drink, rest, buff and non-combat utility.

Each adapter must return a structured result with the Core result code and a stable reason. It re-resolves target GUIDs, validates map/instance, alive/hostile/friendly state, range/LOS, spell state and resource conditions immediately before execution. It must not report success when a cast was only queued or a target was only found.

Executor operations must remain map-thread safe. No synchronous SQL, networking or external inference belongs on the AI update path.

## 11. Full behavior state model

The engine must eventually own behavior across the full bot session, not only combat rotations:
- Idle / follow / formation.
- Party preparation, class buffs and group utility.
- Food, drink, rest and resource recovery.
- Pull/engage, target acquisition and assist policies.
- Generic self-preservation, threat response and movement safety.
- Active combat and role/class actions.
- CC, interrupt, dispel, resurrection and emergency response.
- Combat end, recovery, regroup and wipe handling.
- Death/release/resurrection integration with existing lifecycle facilities.
- Owner disconnect and reconnect are lifecycle-host behavior, not a combat strategy.

The state machine must have explicit transition conditions, timeouts and trace events. Existing lifecycle persistence code remains separately tested; New Engine behavior must not weaken it.

## 12. Encounter strategies

Encounter behavior is a composable strategy layer over the raid-wide context, not hard-coded exceptions inside class rotations and not a separate BossAI. Every mechanic must use the shared observation, assignment, hard-constraint, spatial and world-interaction contracts defined in [ENCOUNTER-ARCHITECTURE.md](ENCOUNTER-ARCHITECTURE.md).

Each supported encounter should declare:
- Vanilla creature/GameObject entries, spell IDs and the exact Core/DBC/script source;
- phase state, activation evidence, timers/windows and transition conditions;
- affected members, actor eligibility, required actor count and globally owned assignments;
- success conditions, deadlines, lease/transfer/failure behavior and cleanup;
- aura/debuff semantics, target eligibility, aura-preservation and dispel/interrupt/CC rules;
- hard action constraints (NoMove/NoAttack/NoCast/NoDispel/NoInteract and target vetoes);
- hazard geometry, spread/stack/kite/facing/anchor/path requirements;
- GameObject/item interaction prerequisites and authoritative completion evidence;
- wipe/recovery conditions and any incomplete/unsupported script behavior.

AzerothCore WotLK, SoD or external guide data is reference material only. Every behavior must be validated against Vanilla 1.12.1 data and the deployed vMaNGOS Core. An incomplete script or unknown Spell/DBC effect must remain explicitly Unknown rather than being silently treated as absent or supported.

## 13. Decision and encounter trace

Post-fight logs are a required development capability. Each encounter gets an ID and ordered event sequence. The trace records party/bot state, trigger evaluation, candidate eligibility and rejection, arbitration, selected action, actual Core execution result, target changes, threat samples, reservations, health/death events and encounter boundaries.

The trace must distinguish proposed, selected, attempted and accepted actions. It must be bounded and rate-limited without silently dropping action results, deaths or encounter-end summaries. Use structured single-line key/value events so the deployment diagnostics collector can produce an attachable post-fight report.

See DECISION-TRACE.md for the implemented encounter event schema and bounded sampling rules. The existing trace is useful for diagnosis but is not lossless: richer AI/boss state, broader arbitration detail, ordinary-member per-hit health deltas, complete cross-map closure and deployment-diagnostics integration remain open.

The trace writer receives a trivially-copyable `DecisionTraceActor` projected by the owning-Map Host; no Core `Player*`, `Unit*` or `SpellEntry*` enters the Engine trace API. The Host also supplies the trace-enabled bit and output sink: production reads the existing setting from `sConfig`, then the Host logger callback writes the completed line through `sLog` using `%s`. `DecisionTrace.cpp` has no Core Config/Log/World dependency, all 23 output callsites preserve their event formats, and `WriteLog` retains `ATTR_PRINTF(2, 3)` compile-time checks. The production and simulator routes are aggregate Trusted-runtime accepted at [#51450286703](https://github.com/tyrael9/core/actions/runs/51450286703): `CoreMapLifecycle=1`, simulator `passed=1 exitCode=0`, GDB/timeout exits 0 and aggregate `Runtime PASS`.

## 14. Threading, lifetime and performance

MapManager schedules instance maps as separate update tasks; Player::Update invokes its AI within map update context. The raid-wide coordinator remains the single assignment authority even when observations and action execution are partitioned by Map/instance. Map-local shards are not independent tactical coordinators.

- Keep shard mutation inside its owning map update context.
- Never retain Core object pointers in snapshots or cross-map state.
- Resolve GUIDs against the current Map just before execution.
- Avoid repeated group/hostile scans inside triggers.
- Keep trigger evaluation O(1) where possible by consuming cached values.
- Bound queues, caches, event buffers and logs.
- No database/network/inference work on map threads.
- Measure update cost on the 1 OCPU / 6 GB ARM64 target before enabling expensive trace levels.

## 15. Compatibility and operational constraints

- Client/data: Vanilla 1.12.1 / build 5875.
- Core base: 0e3ff01e76d4758e8a7c3108b2717cc785ed56fa.
- Language: C++14.
- Target: Linux ARM64, Oracle A1 (1 OCPU / 6 GB).
- No external inference service.
- No database schema changes unless separately justified and approved.
- No production deployment or server-side changes without explicit user approval.

## 16. Acceptance criteria

A New Engine milestone is complete when:
- source and design/testing documents are committed together;
- standalone tests cover positive, negative, stale-data and failure paths;
- the pinned Linux ARM64 / Vanilla 5875 full Core build passes;
- New Engine mode has one decision authority and no legacy policy fallback;
- the executor reports authoritative Core outcomes;
- trace records can reconstruct why an action was chosen and what actually happened;
- whole-Group coordination is tested with human and Bot members across subgroup boundaries at 5, 20 and 40 members; map-thread safety and resource bounds are tested;
- owner reconnect/instance persistence regression remains intact;
- in-game failures are recorded and diagnosed separately from CI.

Experimental combat quality may be poor while features are being built. Runtime safety, thread safety, bounded work and lifecycle/data integrity remain hard requirements. A CI pass is not an in-game test or deployment authorization.

## 17. Current implementation status (refreshed 2026-12-29 PT; see ROADMAP.md for detailed evidence)

The canonical roadmap is ROADMAP.md. The Engine/Core substrate and Group/Raid coordination foundations are implemented and accepted at their documented scopes; this does not mean a complete/playable autonomous combat AI exists. The 2026-12-28 Host-boundary increments are accepted at bounded scope: §65 stores the weak-registry pin as opaque `PartyCoordinatorLease`, and §66 removes the production Host's concrete `PartyCoordinator.h` include in favor of value-only trace limits. §67 moves owner-receipt registry reads out of the Host-visible inline header into compiled Engine functions; Trusted [#52379702628](https://github.com/tyrael9/core/actions/runs/52379702628) reached aggregate Runtime PASS, including the Core-backed simulator, and PR-safe [#52379711279](https://github.com/tyrael9/core/actions/runs/52379711279) passed public ARM64/5875 validation. §68 now separates shared assignment value contracts into `GroupRaidAssignmentTypes.h` so the owner-receipt helper no longer includes the authority implementation header; Trusted [#52381730361](https://github.com/tyrael9/core/actions/runs/52381730361) passed the full Core-backed simulator with aggregate Runtime PASS, and PR-safe [#52381737728](https://github.com/tyrael9/core/actions/runs/52381737728) passed public ARM64/5875 validation. §69 moves seven remaining owner-receipt identity/snapshot-evidence helper implementations out of the inline helper header and into `PartyBotEngine.cpp`; Trusted [#52384795173](https://github.com/tyrael9/core/actions/runs/52384795173) passed the full Core-backed simulator with aggregate Runtime PASS, and PR-safe [#52384805991](https://github.com/tyrael9/core/actions/runs/52384805991) passed public ARM64/5875 validation. §71 adds simulator-only QueryHolder initialization-failure injection and same-Entry retry; §72–73 accept optional WorldLifecycleService callbacks and the stacked Point reset-expiry terminal. §§74–81 route observation storage and callbacks behind explicit Engine/Host ownership and lifecycle observer boundaries. §§82–85 isolate ItemUse, Spell Action, Point Movement and Map Snapshot subscriptions; §86 accepts no-provider SessionOwnedAIContext fallback behavior; §87 accepts live WorldSessionPolicy A→B→A→null replacement at Trusted-runtime and PR-safe-build scope (Trusted [#52568385777](https://github.com/tyrael9/core/actions/runs/52568385777), PR-safe [#52568395089](https://github.com/tyrael9/core/actions/runs/52568395089), `providerSwapMatrix=1`, aggregate Runtime PASS). §88 completes the full eight-capability provider replacement matrix (Trusted [#52604288954](https://github.com/tyrael9/core/actions/runs/52604288954), PR-safe [#52604300376](https://github.com/tyrael9/core/actions/runs/52604300376)) and preserves simulator-provider generic defaults; Trusted reported `providerSwapItemUseRace=1`, `providerSwapSocketlessPackets=1`, `ordinaryClientOrigin=1`, `ordinaryRaceChange=1`, `CoreMapLifecycle=1`, `passed=1 exitCode=0` and aggregate Runtime PASS. These are bounded checks only: the 31 semantic CBA-0 touchpoints, residual Host-policy ownership and broader external TCP/reconnect/crash-recovery lifecycle remain open.

Implemented and supported at bounded evidence levels:
- The C++14 Strategy/Trigger/Action/Value/Multiplier engine, typed per-Bot cache/scheduler, bounded dispatch/continuations and authoritative Core action-result correlation.
- Complete Group/Raid roster publication, Map-owned value observations, Group-wide reduction and one process-wide assignment authority. Mixed 20/40-member Human/Bot Groups across four Maps are part of the product-scale evidence; five-member fixtures remain regression coverage.
- 7C.1–7C.6, including additive Heal slots, Group-wide coverage, owning-Map addressed execution and named real-Core Heal action/terminal/lifecycle paths, are accepted at their documented boundaries.
- Bounded Tank/DPS/Smite/CC, direct-Heal and spell/proc diagnostics have named Trusted/pure acceptance slices, but those policies remain test-only unless explicitly documented as registered.

Still gated:
- Phase 6 H3/H5 healer safety is incomplete. F56ai accepts the nine-rank Holy Light profile audit; F56aj proves all nine ranks fail closed in the instant-only estimator; F56ak proves all nine are rejected by real Core Prepare before authorization, with exact Failed terminals and no side effects. F56al and F56am accept named normal-Player Holy Light impact/threat diagnostics: self-recipient 49 HP with three live references at 4.083 threat each, then a distinct same-Map friendly recipient 47 HP with three recipient references at 3.917 each and no caster-decoy threat. F56an's same-Group/Map/Instance recipient-context gate is aggregate Trusted-accepted in [#5410](https://github.com/tyrael9/core/actions/runs/49509689124). F56ao's real normal-Player Holy Light impact on a live same-Group member, exact three-reference threat parity and caster-decoy isolation are aggregate Trusted-accepted in [#5414](https://github.com/tyrael9/core/actions/runs/49585012718). These are bounded diagnostics only: no positive Bot deferred timed-cast admission, Paladin adapter or healer action is accepted; whole-action effect/proc/threat closure remains open.
- No Priest/Paladin/Shaman/Druid healing action is production-registered. Keep unknown graphs fail-closed and the `m_timer > 0` veto.
- The 31 semantic CBA-0 touchpoints and residual Host-policy/observer review remain OPEN. §67 narrows owner-receipt registry lookups to compiled Engine functions and is Trusted-runtime accepted. §68 separates assignment value contracts from authority implementation and is accepted at the bounded header dependency-inversion scope. §69 moves the remaining receipt identity and snapshot-evidence helper bodies into the compiled Engine translation unit and is Trusted-runtime accepted at the bounded helper implementation scope. §90 replaces the former `OnMapUpdateFinished(Map&)` callback with a detached Map/instance/lifetime + Player-GUID observation; live actor resolution remains local to the owning-Map Host. §71 accepts the simulator-only LoginQueryHolder initialization-failure/same-Entry retry case, and §§86–88 accept the no-provider, live-provider and full eight-capability replacement matrices; authenticated external TCP/client login, arbitrary disconnect/reconnect and crash recovery remain outside the accepted evidence.
- Phase 7A Tank and 7B DPS remain partial/test-only; no combat role strategy is production-registered.
- Phase 8 generic raid-wide encounter strategy and encounter modules have not started.

NewEngine remains an exclusive development authority with no Legacy policy fallback, not a complete/playable combat AI. CI/Trusted simulator evidence is limited to executed paths; in-game quality and deployment remain separate acceptance gates.

## 18. Immediate next implementation sequence (refreshed 2026-12-29 PT)

**The Architecture Gate remains OPEN.** Feature work remains paused; the following are boundary-audit and regression tasks, not authorization to resume healer/combat features.

0. **Finish the residual generic Core inventory:** complete keep/move/remove review of the 31 generic `src/game`/server touchpoints and residual Host-policy ownership. The opaque Host lease (§65) and removal of the concrete Host Coordinator include (§66) are accepted; the 31 semantic touchpoints remain open and must not be marked closed based on file-level or bounded-slice evidence.
1. **Owner-receipt handler/result decoupling — aggregate Trusted-runtime accepted:** commit `05511a9d3a2c3644ddfbcc4b53960fb0c626d850` moves the four Pending/InFlight Heal/AddOwnership handlers to value-only `AddressedOwnerReceiptHandlerResult` returns; only the owning-Map orchestrator aggregates lifecycle counters and simulator diagnostics. Trusted [#51239553352](https://github.com/tyrael9/core/actions/runs/51239553352) and PR-safe [#51239561251](https://github.com/tyrael9/core/actions/runs/51239561251) passed; Trusted reached aggregate Runtime PASS.
2. **World-frame Group/Raid coordinator — aggregate Trusted-runtime accepted:** source candidate `50c7a5e` moves World-thread roster reduction, observation publication, candidate production, single Group-wide arbitration and absent-Group retirement into `Engine/GroupRaidWorldCoordinator.cpp`. Trusted [#51248846059](https://github.com/tyrael9/core/actions/runs/51248846059) and PR-safe [#51248852865](https://github.com/tyrael9/core/actions/runs/51248852865) passed; Trusted reached aggregate Runtime PASS.
3. **Passive damage-observer route — aggregate Trusted-runtime accepted:** `0b174c5` makes the Core callback a detached-value relay and moves malformed-event checks, exact active `(Group, Map, Instance)` shard routing and encounter recording behind `PartyBotEngine::NotifyObservedDamage()`. Trusted [#51254072415](https://github.com/tyrael9/core/actions/runs/51254072415) and PR-safe [#51254082360](https://github.com/tyrael9/core/actions/runs/51254082360) passed; Trusted reached aggregate Runtime PASS. This is one callback path, not blanket observer closure.
4. **Continue the generic observer/passive-callback audit:** damage-event routing, generic Spell prepare/finish observation/correlation, Map-destroy notification and Player-removal lifecycle notification are accepted at their named boundaries. The latter two now use detached `MapDestroyingObservation` / `PlayerRemovingFromMapObservation` values, with Trusted aggregate Runtime PASS at #51504356642. §76 now moves live Map value projection into Host-only `PartyBotMapObservationCapture.*` while preserving the synchronous Map callback and owning-Map reads; this is a Host separation, not a value-only Core view or closure of this audit. §90 replaces the former borrowed `OnMapUpdateFinished(Map&)` callback with a detached `MapUpdateFinishedObservation`; the Host re-resolves GUIDs and reads live Core objects locally on the owning Map thread, with no pointers crossing the generic observer or Engine boundary. Continue the inventory of all other registrations/callbacks; classify each as observation, lifecycle notification or command execution and keep policy/registry access out of generic Core callbacks.
5. **Close the remaining login/session/Map lifecycle evidence:** the named DB-backed LoadFromDB/SaveToDB/account-mismatch, `BeforeAddToMap()` destination binding, invalid saved-taxi fallback, dungeon persistent-state fallback, same-Player Map detach/re-add, temporary-AI restoration, Manager/session retirement, queue-submission rejection and simulator-only LoginQueryHolder initialization-failure/same-Entry retry cases are accepted at their documented scopes (including §38 and §71). The no-provider SessionOwnedAIContext defaults are accepted at §86, and live WorldSessionPolicy A→B→A→null replacement is accepted at §87. Remaining lifecycle work is now narrower: authenticated external TCP/client login, arbitrary disconnect/reconnect and crash recovery, plus untested Session/provider/Map teardown permutations. Preserve neutral World/Session capabilities and never generalize the named fixtures into blanket lifecycle acceptance.
6. **Finish command-contract and Host-policy audit:** the generic `SpellHandler::HandleUseItemOpcode()` packet adapter is now ratchet-protected and aggregate Trusted-runtime accepted at #51517340041: it retains generic item validation and forwards client bag/slot/spell-slot provenance unchanged to ordinary Core ItemUse execution, with no Bot/Engine dependency. Keep it as a protocol boundary; do not move packet schema into Engine. The concrete Host Coordinator include has been removed and accepted in §66. Owner-receipt registry reads are accepted behind compiled Engine functions at §67; assignment value contracts are split from the authority implementation header and accepted at §68. The seven owner-receipt identity/snapshot-evidence helper bodies are compiled in the Engine translation unit and accepted at §69. Continue inspecting remaining Host registry/policy reads, DTO schema coupling and command/result ownership; narrow only a demonstrated residual responsibility. Historical `CoreCommandContext` counts are not a current coupling metric.
7. **Preserve all safety fences:** stale GUID/generation, Group lifetime, Map/Instance, actor/target liveness, owner binding, CC, threat, interruption and cross-Map rejection remain mandatory.
8. **Require aggregate evidence for each source slice:** pure Engine tests, boundary ratchet, ARM64/Vanilla 5875 production build and Trusted Core-backed aggregate Runtime PASS. PR-safe may skip secret-backed runtime by policy; path-skipped generic CI Build is not code validation.

CBA-0 through CBA-2 are not closed until the addressed-assignment Host loop, remaining audit/lifecycle/contract items above have explicit evidence. Only then reconsider Phase 6 H3/H5, Phase 7A/7B and finally Phase 8. No merge, image publication, production deployment or live-realm change is implied.

The exact-victim melee-stop operation is command-only: Engine carries the observed victim GUID and snapshot intent; the owning-Map host validates live attack state and invokes native AttackStop(). The result contract preserves Useless, Impossible, Failed and Success so a stale victim cannot be confused with a completed stop.


## AttackTargetAction command-only boundary

`AttackTargetAction` is a `CoreCommandAction`: Engine policy retains snapshot hostility, crowd-control protection, current hostile lease and selected-target checks, and sends only the target GUID plus the MainTank-assist GUID. Production `PartyBotAI` and `SimulatorCoreAdapter` independently re-resolve the actor and target on their owning Map, validate Bot/snapshot Map and instance identity, exact live selection/target, Group MainTank assist, live CC, GM/evade and `CanAttack`, actor lost-control/unattackable/mounted state, and current victim state. The host alone invokes native `Player::Attack(target, true)` and verifies victim/selection plus unchanged target health/threat. This is an auto-attack request only; subsequent swings and damage/threat remain owned by Core's normal combat update. Trusted [#50975650842](https://github.com/tyrael9/core/actions/runs/50975650842) accepted the current ARM64/Vanilla 5875 build and simulator fixture (`registered=1 selected=1 accepted=1 noImmediateDamageOrThreat=1 staleFriendlyRejected=1 selectionDriftRejected=1`); PR-safe [#50975657813](https://github.com/tyrael9/core/actions/runs/50975657813) passed public validation/build. The Architecture Gate remains open.


9. **Keep the DecisionTrace service boundary ratcheted:** Config sampling and log output now remain Host-owned, the Engine writer accepts only detached values and a callback, and `ATTR_PRINTF(2, 3)` preserves format safety. Do not reintroduce Core Config/Log/World includes into `DecisionTrace.cpp`; continue the remaining CBA-0 observer, session and Map lifecycle inventory.

## 2026-12-24 PT — Population-area AI Map identity regression (aggregate Trusted-runtime accepted)

Source review found that `PopulateAreaBotAI::BeforeAddToMap()` created a destination Map and used it for random walk-position selection, but then changed only `SetLocationMapId()`. Since `MapManager::CreateMap()` does not update the Player's current Map pointer, the later login path's `GetMap()->Add()` could still insert through the source Map. The fixes at `09269fc` and `6bc5731` compute the target continent instance, update it before Map creation, cap walk-position sampling at 64 attempts with instance rollback on failure, relocate, and bind the returned Map through `SetMap(map)`. The Core simulator regression uses a valid Player::Create race-start location and verifies destination Map pointer, MapId, InstanceId and position on the same not-yet-added Player. Trusted [#51558268409](https://github.com/tyrael9/core/actions/runs/51558268409) passed standalone destination binding, and the integrated DB-login callback evidence is recorded in the paragraph below.

The actual `PopulateAreaBotAI::BeforeAddToMap()` callback is now exercised inside the DB-backed `LoadFromDB()` flow at Trusted #51654126758; it changes the source Map and the final Map insertion retains the destination Map/instance/position. This does not cover later dungeon/taxi fallback or online reattach across a replacement Session. Feature work remains paused until the full Architecture Gate closes.

Trusted #51654126758 now accepts the actual PopulationAreaBotAI callback inside disposable-DB LoginQueryHolder/LoadFromDB, including the source-to-destination Map/instance transition and final destination position after Map insertion. The remaining lifecycle gates are later dungeon/taxi fallback ordering, online reattach through a replacement Session, and deliberate QueryHolder failure. Keep combat features paused until these narrower lifecycle edges and the remaining 31-touchpoint/observer audit close.


### ItemUse correlation store — Trusted runtime acceptance

The full Trusted run [#52433143139](https://github.com/tyrael9/core/actions/runs/52433143139) passed pure store tests, the complete Core Boundary ratchet, Configure, Linux ARM64/Vanilla 5875 server+realm production build and Core-backed simulator (CoreMapLifecycle=1, aggregate Runtime PASS). The earlier F62b failure was also resolved in that run; no causal link to the ItemUse extraction is asserted.

### World-thread Group roster capture adapter (§79; Trusted-runtime and PR-safe build accepted)

The Core Group-slot traversal and permanent-Bot provenance lookup have moved to Host-only PartyBotWorldRosterObservationCapture.*. The WorldLifecycleService start callback now delegates through PlayerBotMgr to PartyBotWorldLifecycle.*: that Host module captures the detached DTO frame, publishes it through GroupRaidObservationStore, then expires stale Map partitions using the existing 5000ms bound. The capture header exports value types only; Group/ObjectMgr/PlayerBotMgr dependencies remain in its .cpp. No Group/Player pointers cross the adapter boundary and no worker-thread timing or Engine policy changes. Trusted [#52472460239](https://github.com/tyrael9/core/actions/runs/52472460239) passed the full 17-step ARM64/5875 build and Core-backed simulator (aggregate Runtime PASS; artifact [#18125226357](https://github.com/tyrael9/core/actions/runs/52472460239/artifacts/18125226357)); PR-safe [#52472466383](https://github.com/tyrael9/core/actions/runs/52472466383) passed public validation/build and skipped only private fixture runtime by policy.

### World Map-update phase ownership — WorldLifecycleService (§80; Trusted-runtime and PR-safe build accepted)

The generic pre-fan-out and post-worker World Map-update callbacks no longer travel through MapRuntimeObserver. MapManager::Update() dispatches the callbacks through World, which forwards synchronously to the installed optional WorldLifecycleService on the World thread. PlayerBotMgr delegates to the PartyBot Host module: roster capture/publication and the existing 5000ms Map-partition expiry happen before Map worker fan-out; Group/Raid reduction and arbitration happen after workers join and MapManager completes transfer/unload work. The owning-Map Map-update callback now carries detached MapUpdateFinishedObservation identity/GUID values through MapRuntimeObserver; other Map/actor observations also remain value-only. The source ratchet pins the two original call sites and detached-value route. No callback timing or gameplay policy change is intended. Trusted [#52472460239](https://github.com/tyrael9/core/actions/runs/52472460239) passed the full 17-step ARM64/5875 build and Core-backed simulator (aggregate Runtime PASS; artifact [#18125226357](https://github.com/tyrael9/core/actions/runs/52472460239/artifacts/18125226357)); PR-safe [#52472466383](https://github.com/tyrael9/core/actions/runs/52472466383) passed public validation/build and skipped only private fixture runtime by policy.

### Observer registration and Host helper interface split (§81; Trusted-runtime and PR-safe build accepted)

PartyBotMapObserver.h now contains only registration functions. Engine-facing Spell correlation operations are declared beside the Host-owned value store; the live follow-state snapshot helper is declared by PartyBotFollowMovementCapture.h and implemented in PartyBotMapObservationCapture.cpp. PartyBotAI.cpp and Map capture no longer include the observer header for correlation access; PartySnapshotBuilder.cpp uses the dedicated follow-capture header and the Spell correlation store header. CoreCombatSimulator.cpp also includes the Spell correlation store header directly for its simulator Host Spell lifecycle callbacks, while retaining its separate observer include only where it exercises observer behavior. The helper retains same-Map-thread Player access and outputs only GUID/formation values. No correlation lifecycle, snapshot semantics, callback order or runtime policy changed. Trusted [#52472460239](https://github.com/tyrael9/core/actions/runs/52472460239) passed the full 17-step Linux ARM64 / Vanilla 5875 build and Core-backed simulator (pure Engine tests, Core Boundary ratchet, report collector, Configure, production build, simulator passed=1 exitCode=0 and aggregate Runtime PASS; artifact [#18125226357](https://github.com/tyrael9/core/actions/runs/52472460239/artifacts/18125226357)). PR-safe [#52472466383](https://github.com/tyrael9/core/actions/runs/52472466383) passed public validation and ARM64/5875 build, skipping only private fixture-secret/runtime steps by policy. Generic CI Build was path-filter skipped, not failed.


### ItemUse lifecycle observer isolation (§82; Trusted-runtime and PR-safe build accepted)

The six generic ItemUse lifecycle callbacks are now implemented by a dedicated Host-side PartyBotItemUseObserver, separate from PartyBotMapObserver. The existing RegisterPartyBotMapObserver() public entry point remains stable and registers both subscriptions; if the second registration fails, it removes the first to avoid a partial observer installation. The ItemUse observer continues to resolve the live actor and perform the exact Map, instance, Map-lifetime and Player binding-generation checks before invoking PartyBotAI tracker hooks. The ItemUse correlation store's value-only records and copy/consume lifecycle are unchanged. The Core Boundary ratchet requires the six callback methods, dedicated source/header, rollback behavior and single production CMake registration. Trusted [#52483282008](https://github.com/tyrael9/core/actions/runs/52483282008) passed all 17 steps: pure Engine tests, full Core Boundary ratchet, report collector, Configure, Linux ARM64 / Vanilla 5875 server+realm build, simulator harness/fixture preflight and Core-backed simulator. The simulator reported CoreMapLifecycle=1, F48/F49 real ItemUse validation PASS, GDB inferior and wrapper exit 0, and aggregate Runtime PASS; logs [artifact #18128639120](https://github.com/tyrael9/core/actions/runs/52483282008/artifacts/18128639120). PR-safe [#52483290119](https://github.com/tyrael9/core/actions/runs/52483290119) passed all public validation and ARM64/5875 production-build steps; private fixture/runtime steps were skipped by policy. Generic CI Build was path-filter skipped, not failed.


### Spell Action observer isolation (§83; Trusted-runtime and PR-safe build accepted)

The generic Spell prepare/finish callbacks now live in the dedicated Host-side PartyBotSpellActionObserver, separate from Map lifecycle and partition observation. Prepare still validates the current actor and exact Map/instance/lifetime before recording detached SpellActionCorrelation; finish consumes the value correlation once, validates actor/Spell identity, projects the target miss condition and reports the terminal. Map removal and Map destruction continue to retire Spell correlations on the lifecycle observer. The stable aggregate registration entry point installs Map, ItemUse and Spell observers atomically and unregisters in reverse order.

Trusted [#52485730127](https://github.com/tyrael9/core/actions/runs/52485730127) passed the full Core-backed simulator (`CoreMapLifecycle=1`, simulator `passed=1 exitCode=0`, GDB inferior/wrapper exit 0, aggregate Runtime PASS; artifact [#18129603732](https://github.com/tyrael9/core/actions/runs/52485730127/artifacts/18129603732)). PR-safe [#52485733908](https://github.com/tyrael9/core/actions/runs/52485733908) passed public validation and ARM64/5875 build; private fixture/runtime steps were skipped by policy.

### Point Movement completion observer isolation (§84; Trusted-runtime and PR-safe build accepted)

The generic Point Movement completion callback is hosted by PartyBotPointMovementObserver.*. It retains the live Player re-resolution and exact Map/instance/lifetime checks, and forwards the unchanged opaque request identity, point ID and terminal facts. The aggregate registration owner installs five subscriptions after this step; failed registration rolls back previously installed subscriptions and normal unregister is reverse-order. Trusted [#52490068998](https://github.com/tyrael9/core/actions/runs/52490068998) passed the full ARM64/5875 build and Core-backed simulator (`CoreMapLifecycle=1`, `passed=1 exitCode=0`, aggregate Runtime PASS; artifact [#18131613587](https://github.com/tyrael9/core/actions/runs/52490068998/artifacts/18131613587)). PR-safe [#52490077730](https://github.com/tyrael9/core/actions/runs/52490077730) passed public validation and build; private simulator skipped by policy.

### Owning-Map snapshot observer isolation (§85; Trusted-runtime and PR-safe build accepted)

The borrowed `MapRuntimeObserver::OnMapUpdateFinished(Map&)` callback now lives in PartyBotMapSnapshotObserver.*, separate from Player/Map teardown routing. It still captures live Core values synchronously on the owning Map thread, then publishes only a detached frame via GroupRaidObservationStore; no Map pointer reaches Engine. Trusted [#52562854452](https://github.com/tyrael9/core/actions/runs/52562854452) passed the full Core-backed simulator (`CoreMapLifecycle=1`, `passed=1 exitCode=0`, aggregate Runtime PASS; artifact [#18161024097](https://github.com/tyrael9/core/actions/runs/52562854452/artifacts/18161024097)). PR-safe [#52562862649](https://github.com/tyrael9/core/actions/runs/52562862649) passed public validation/build and skipped private runtime by policy. §90 later replaces the borrowed callback signature with a detached Map-update DTO while preserving this dedicated subscription/registration boundary.

### SessionOwnedAIContext no-provider capability fallback matrix (§86; Trusted-runtime and PR-safe build accepted)

One non-null generic SessionOwnedAIContext with no WorldSessionPolicy provider is covered for save, ItemUse, Race Change, account-match, Battleground reward, keep-alive, Who List and socketless-packet fallback behavior. Trusted [#52565969659](https://github.com/tyrael9/core/actions/runs/52565969659) passed the Core-backed simulator with `noPolicyContextDefaults=1`, `CoreMapLifecycle=1`, simulator `passed=1 exitCode=0` and aggregate Runtime PASS (artifact [#18163637730](https://github.com/tyrael9/core/actions/runs/52565969659/artifacts/18163637730)). PR-safe [#52565980305](https://github.com/tyrael9/core/actions/runs/52565980305) passed public validation/build and skipped private runtime by policy.

### WorldSessionPolicy live-provider replacement matrix (§87; Trusted-runtime and PR-safe build accepted)

One Session retains the same generic SessionOwnedAIContext/AI while its optional non-owning WorldSessionPolicy pointer changes A→B→A→null. The fixture verifies immediate re-evaluation of save, Who List, managed-character account authorization and Battleground reward capabilities, keep-alive behavior, provider lifetime extending beyond the Session, and provider detachment before destruction. No production behavior or interface changes.

Trusted [#52568385777](https://github.com/tyrael9/core/actions/runs/52568385777) passed pure Engine tests, the Core Boundary ratchet, Linux ARM64/Vanilla 5875 build and the full Core-backed simulator (`providerSwapMatrix=1`, `noPolicyContextDefaults=1`, `CoreMapLifecycle=1`, `passed=1 exitCode=0`, aggregate Runtime PASS). PR-safe [#52568395089](https://github.com/tyrael9/core/actions/runs/52568395089) passed public validation/build and skipped only the private simulator by policy. Generic CI Build was path-filter skipped, not failed.

**Current focus (§97):** source-check the first seven generic PlayerAI lifecycle callbacks, now documented in CORE-BOUNDARY-AUDIT.md §3.4A with exact dispatch sites, timing, pointer/value boundary, owner and bounded CI evidence. The next slice is the detached MapRuntimeObserver family (Map lifecycle, Spell prepare/finish, six ItemUse events and PointMovement terminal). The §96 count correction is recorded in the audit and its 42+1 current path inventory is in §3.1B. The Architecture Gate remains OPEN and feature tracks remain paused.

**2026-12-29 Host inventory checkpoint:** the bounded review of all 47 C++ source/header files under `src/game/PlayerBots/` outside `Engine/` found no Host-side direct GroupRoster/MapMemberPartition/GroupRaid registry use. The only `PartyCoordinator&` Host API is the explicitly simulator-only legacy snapshot-builder overload; production uses the immutable Coordinator incarnation ID. See `CORE-BOUNDARY-AUDIT.md` §3.2. This does not close the method-level Host-policy audit.

**Accepted simulator Session lifetime correction (§89):** the DB-backed roster fixture re-queries `World::FindSession()` after its retirement attempt and rebinds any surviving active Session away from the stack-local roster Manager provider. Implementation/ratchet: `1c74feb` / `a6d8d3c`. PR-safe [#52622192749](https://github.com/tyrael9/core/actions/runs/52622192749) passed the public validation/build path; Trusted [#52622183675](https://github.com/tyrael9/core/actions/runs/52622183675) passed the full Core-backed simulator (`CoreMapLifecycle=1`, DB roster and DB-backed Session markers all `1`, aggregate `Runtime PASS`; artifact [#18188941022](https://github.com/tyrael9/core/actions/runs/52622183675/artifacts/18188941022)). The acceptance is bounded to this active-Session-map retirement-failure guard; it does not prove disconnected-session/provider teardown permutations.


### WorldSessionPolicy full capability replacement matrix (§88; Trusted-runtime and PR-safe build accepted)

The §87 fixture is extended to prove same-Session A→B→A→null re-evaluation across every `WorldSessionPolicy` capability: save permission, keep-alive, socketless packet eligibility, ItemUse client-origin attribution, Race Change, managed-character account authorization, Battleground reward eligibility and Who List visibility. The fixture retains the same generic `SessionOwnedAIContext` and AI. A real queued CMSG_BUG sentinel proves dequeue/block behavior; provider A/B intentionally disagree on the relevant decisions. The simulator helper's ItemUse and Race Change defaults remain `!hasSessionOwnedContext`, and keep-alive delegates to `PlayerBotMgr` unless the test explicitly enables an override. No production interface or behavior changed.

Trusted [#52604288954](https://github.com/tyrael9/core/actions/runs/52604288954) passed all pure tests, ratchet, ARM64/5875 server+realm build and full Core-backed simulator (`providerSwapMatrix=1`, `providerSwapItemUseRace=1`, `providerSwapSocketlessPackets=1`, `ordinaryClientOrigin=1`, `ordinaryRaceChange=1`, `CoreMapLifecycle=1`, `passed=1 exitCode=0`, GDB inferior/wrapper exit 0, aggregate Runtime PASS). PR-safe [#52604300376](https://github.com/tyrael9/core/actions/runs/52604300376) passed public validation/build and skipped the private fixture-backed simulator by policy. Generic CI Build was path-filter skipped, not failed. The wider Session lifecycle, 31 semantic CBA-0 touchpoints and Architecture Gate remain open.


### Temporary-control Session-owned observer routing (§93; Trusted-runtime and PR-safe build accepted)

The Host-side `ResolvePartyBotAIForObserver(Player*)` helper centralizes callback ownership when temporary Player control replaces the active `Player::AI()`. It returns the active PartyBotAI only when it remains bound to the Player, otherwise it checks the Session-owned AI and requires that AI's `me` to be the same Player. Point Movement terminals, correlated ItemUse continuation/terminal callbacks and Spell finish correlation use this helper. New ItemUse dispatch starts and Spell prepare callbacks intentionally remain active-AI-only.

Trusted [#52656311822](https://github.com/tyrael9/core/actions/runs/52656311822) and PR-safe [#52656317402](https://github.com/tyrael9/core/actions/runs/52656317402) passed. The Trusted F39e fixture delivered one correlated Interrupted Point Movement terminal while temporary control was active, cleared the exact request, restored the Session AI and retired the Session; the complete simulator reported `CoreMapLifecycle=1`, `passed=1 exitCode=0` and `Runtime PASS`. This accepts the shared owner resolver at the tested Point Movement runtime scope. ItemUse/Spell temporary-control observer notification runtime coverage is a separate §94 item.


### Temporary-control ItemUse and Spell observer notification coverage (§94; Trusted-runtime and PR-safe build accepted)

F39f uses a real in-Map simulator Player and Session-owned PartyBotAI, then switches the active AI through SetControlledBy / UpdateControl / MoveFollow. Pre-control ItemUse dispatch-start and Spell-prepare notifications seed Host-owned correlations. While PlayerControlledAI is active, new ItemUse and Spell starts create no Bot correlation or pending tracker state. The already-correlated ItemUse child preparation, dispatch completion, mutation and child terminal, plus the Spell terminal, reach the retained Session-owned PartyBotAI. The fixture checks exact owner identity, terminal results, correlation/tracker retirement, original AI restoration and Session retirement.

Trusted [#52663942310](https://github.com/tyrael9/core/actions/runs/52663942310) passed the complete Linux ARM64/Vanilla 5875 validation and private Core-backed simulator. F39f reported player=1 bot=1 itemListener=1 spellListener=1 dispatch=1 spellPrepared=1 control=1 newItemRejected=1 newSpellRejected=1 child=1 itemTerminal=1 itemRowsRetired=1 spellTerminal=1 newSpellAbsent=1 resumed=1 retired=1; top-level CoreMapLifecycle=1, passed=1 exitCode=0, aggregate Runtime PASS. PR-safe [#52663947934](https://github.com/tyrael9/core/actions/runs/52663947934) passed public tests, full source ratchet, ARM64/5875 build and harness syntax; private simulator skipped by policy.

This accepts registered Host observer notification/ownership routing with a real in-Map Player/WorldSession. It does not synthesize a real client ItemUse packet or call actual Player::CastItemUseSpell / Spell::prepare gameplay; existing F42 and Spell lifecycle fixtures cover those separate Core paths.
### Temporary-control ItemUse slot-skipped continuation (§95; Trusted-runtime and PR-safe build accepted)

F39f sends NotifyPlayerItemUseSlotSkipped(actorGuid, dispatchId, 1) while temporary control is active and before dispatch close. The successful child terminal remains AllSucceeded and the final ItemUse aggregate reports skippedSlotCount=1. Trusted [#52665670909](https://github.com/tyrael9/core/actions/runs/52665670909) passed the complete Core-backed simulator; the F39f marker fields remained 1, and the aggregate reported CoreMapLifecycle=1, passed=1 exitCode=0 and Runtime PASS. PR-safe [#52665677355](https://github.com/tyrael9/core/actions/runs/52665677355) passed pure tests, full source ratchet, ARM64/5875 build and harness syntax. This accepts the Host observer notification continuation, not real client packet delivery.

### Source-checked PlayerAI lifecycle hook slice (§97)

The first seven callback rows are recorded in CORE-BOUNDARY-AUDIT.md §3.4A: exact source dispatch sites and timing for `BeforeAddToMap`, `OnPlayerLogin`, `OnPacketReceived`, `OnAliveStateChanged`, `OnDamageTaken`, `OnMapLeave` and host-dispatched `OnServerShutdown`. The audit explicitly distinguishes per-actor `OnDamageTaken` from Group-wide `PlayerDamageObserver`, and marks `OnServerShutdown` as PlayerBotMgr-dispatched rather than a direct Core callback.

The next source-level inventory slice covers detached MapRuntimeObserver and WorldLifecycleService callback families. This is incremental hook-level evidence only; CBA-0 and the Architecture Gate remain open.
### Historic CBA-0 count reconciliation (§96; audit correction)

The 2026-12-20 checklist's “31” is worded as 30 `src/game` paths plus `Master.cpp`, not 31 semantic hooks. The exact historical tree comparison yields 39 changed `src/game` paths outside PlayerBots plus Master; current source head `80aa12b` yields 42 plus Master. See CORE-BOUNDARY-AUDIT.md §96 and §3.1B for the verified evidence. Do not create a fabricated 31-row hook ledger. Derive function/callback rows from direct source inspection; count and disposition those rows only after the dispatch site, owner, timing and evidence are explicit.
