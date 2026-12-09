# PartyBotEngine architecture

## 1. Goal and design authority

Build a complete, independent, raid-wide cooperative AI for the deployed Vanilla 1.12.1 (client build 5875) vMaNGOS Core. The tactical domain is the entire Core Group: a five-member party and a 20-/40-player raid use the same model at different roster sizes. Human Players and Bots are participants in one shared model. Each Bot executes locally, but no Bot or subgroup plans independently.

The goal is not to incrementally patch or rename existing class rotations. PartyBotEngine is the sole decision authority for every Bot decision it owns and composes generic, class, role, Group/Raid and encounter strategies into one decision loop.

Research and API boundaries:
- RESEARCH-CMANGOS.md
- RESEARCH-AZEROTHCORE.md
- VMANGOS-API-AUDIT.md
- ENCOUNTER-ARCHITECTURE.md
- GROUP-RAID-CONTRACT.md
- DECISION-TRACE.md

## Current Group/Raid implementation status (2026-12-09 PT; five-member accepted baseline b9c5b994; scale revalidation HEAD f144d041)

The product boundary is one complete Core Group/Raid across all subgroups, not a set of independently coordinated parties. Phase 1 identity/state-machine, Phase 2a complete-roster modeling and Phase 2b World-thread static roster publication are accepted at their documented scopes. Phase 2c Map-owned collection/partition storage is now Trusted-runtime accepted at five-member same-/cross-Map scope: F55q verifies the real owning-Map collector and detach/rebind fencing; F67a verifies two independent Map partitions, transfer, stale expiry to Unknown, fresh epoch recovery and exact Map retirement/recreation; F54u verifies cross-Map deferred-Spell rejection, no side effects, terminal closure and exact source position/Group/Instance restoration. Trusted [#48400527121](https://github.com/tyrael9/core/actions/runs/48400527121) on [b9c5b994](https://github.com/tyrael9/core/commit/b9c5b9948ff6469831d7ed83b15b03ea79b2c91c) completed all simulator stages with CoreMapLifecycle=1 and aggregate Runtime PASS. This evidence does not establish 20/40-member product scope. The first four-dungeon-Map scale attempt [#48407240438](https://github.com/tyrael9/core/actions/runs/48407240438) failed because ten-player-cap destinations rejected the post-transfer eleventh member (`DungeonMap::CanEnter()`), so transfer/recovery/cleanup assertions did not pass. [dd1d7143](https://github.com/tyrael9/core/commit/dd1d7143317e21c6c457622fe51109ddc704ebe4) changes the fixture to four distinct Vanilla Raid Maps with verified `maxPlayers >= 11`, adds per-transfer diagnostics and detached-player cleanup recovery; [fe1b8f5e](https://github.com/tyrael9/core/commit/fe1b8f5e59ce77abbe7ca9d10475b8def23e5651) fixes a C++ cleanup-variable declaration-order error caught by the first rebuild. Trusted [#48411626726](https://github.com/tyrael9/core/actions/runs/48411626726) passed ARM64 compilation but failed before reaching the scale summary: F62b accepted the Engine Taunt cast without observing the target/Aura change, then the scale fixture crashed because `Map::Add()` invoked `PlayerBotMgr::OnPlayerInWorld()` on an observation-only Bot session marker with null AI. [f144d041](https://github.com/tyrael9/core/commit/f144d0417a75fb7a33d9441d81601443ad00bb2e) now suspends/restores only those null-AI fixture markers around Map::Add and advances the F62b isolated Map using normal Map ticks. Revalidation Trusted [#48428086661](https://github.com/tyrael9/core/actions/runs/48428086661) / PR [#48428099943](https://github.com/tyrael9/core/actions/runs/48428099943) is running; corrected simulator evidence is pending. Scale remains unaccepted until exact assertions, cleanup and aggregate Runtime PASS succeed. There is still no Group-wide reducer: Phase 3, global Assignment authority Phase 4 and addressed Bot execution Phase 5 remain unstarted. See the normative GROUP-RAID-CONTRACT.md for acceptance scope.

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

## 17. Current implementation status (2026-12-08)

Implemented and supported by pure tests and/or fixture-backed Core runtime, as stated in ROADMAP.md:

- C++14 Strategy/Trigger/Action/Value/Multiplier engine, typed per-bot ValueCache and TriggerScheduler, deterministic evaluation/arbitration, bounded immediate/pending dispatch, explicit continuations/dependencies and authoritative Core action results.
- `PartySnapshot` now combines a copied complete static Group roster cursor (GUID/name/subgroup/assistant, Group lifetime identity and MembershipGeneration) with same-map five-Player live actor/hostile/threat observations; `GroupRosterRegistry` publishes World-thread MemberSlot values before parallel Map fan-out. Map/instance `PartyCoordinator` shards, reservations, stable formation slots and lifecycle events remain local. This is not yet complete cross-Map live-state observation, one global assignment authority or 20/40-member runtime acceptance. The normative next implementation boundary is GROUP-RAID-CONTRACT.md.
- Exclusive NewEngine authority with no Legacy policy fallback. `RegisterInitialNewEngineStrategies` registers four narrow foundation actions: `FollowPartyMemberAction`, `StopFollowingAction`, `AutoResurrectSelfAction` and `ResurrectGroupMemberAction`. They cover movement/resurrection-recovery lifecycle, not Tank/DPS/Healer combat policy; Legacy remains the default runtime mode.
- Core-backed simulator coverage for follow/formation, leader handoff, five-Player regression, wipe/death/resurrection, generic action preflight, movement/item-use lifecycle, trace budgets, Priest direct-heal forecast/source audits, F61 multi-add retarget/stale-dispatch safety, F62a Core Taunt lifecycle, bounded F62b Warrior Taunt, F63a Last Stand and later Tank/DPS diagnostic slices. F66j/k have their named Trusted Core-runtime acceptance; F66l is accepted at pure/CI reservation-contract scope. F66m's Core Polymorph scenario marker passed every field in Trusted [#48201919261](https://github.com/tyrael9/core/actions/runs/48201919261), but that aggregate run failed F42's positive item-use fixture. F66m was subsequently accepted at its bounded simulator scope by aggregate Trusted [#48218655598](https://github.com/tyrael9/core/actions/runs/48218655598); it remains test-only and is not production-registered.
- Priest Phase 6 remains a test-only vertical slice: target/rank selection, cross-Bot Heal reservations, direct-heal/HoT/absorb snapshots, bounded timeline, ordered damage/heal cases, named proc/target-trigger paths, bounded nested child chains and per-hostile direct-heal threat measurement. F55a–F55f close only their named impact/threat gates. F56a/F56b cover typed fail-closed effect risk and shared Core AuraProc result/charge semantics. F56c's synthetic Core AuraScript dispatch/DealHeal/child-heal fixture passed its named trusted scope; F56d's Lesser Heal SpellScript lifecycle/veto passed trusted runtime; F56e's Flash of Light 19750→19993 ScriptEffect child-heal/threat fixture passed trusted runtime with `17.500/17.500` healer threat and unchanged recipient entries. Natural Player proc generation remains unproven. See ROADMAP.md and HEALER-ARCHITECTURE.md for exact boundaries.

F62c adds read-only Shadow observability for Warrior Taunt: a candidate-only diagnostic reuses PartyBotAI's live preflight reason codes and up to five party threat rows are retained in each hostile heartbeat. The action never calls StartWarriorTaunt and is not added to NewEngine production registration. Core fixture [d697dd9](https://github.com/tyrael9/core/commit/d697dd983107c08eaa4947cd10dc330c37268153) verifies selected/Skipped/no-side-effect behavior and stale-snapshot live-range rejection on a real Core Creature. Trusted [#47573866398](https://github.com/tyrael9/core/actions/runs/47573866398) and PR-safe [#47573871436](https://github.com/tyrael9/core/actions/runs/47573871436) passed at their respective scopes.

Still gated:

- `PriestDirectHealAction` and the Priest Healing Strategy are not registered in production.
- Tank/DPS/Healer combat policies remain unregistered. The bounded Warrior Taunt and Last Stand actions, Shield Block/Shield Wall slices, Tank/DPS ownership and Smite/CC actions are test-only and accepted only at their named evidence levels. F63a's Last Stand threat-preservation fixture passed Trusted [#47595840835](https://github.com/tyrael9/core/actions/runs/47595840835); it remains unregistered. F66m's own scenario marker passed in #48201919261 but is pending aggregate Trusted acceptance after the F42 test-timing correction in 2148abf. Broader defensive-action scenarios and global Group/Raid assignment remain required before production integration. Last Stand's own threat estimate is explicit NoThreat; unrelated whole-action threat estimates remain fail-closed/Unknown.
- F56c is trusted-runtime validated only for synthetic Core proc dispatch/DealHeal/triggered-child behavior; natural Player proc generation remains open.
- F56d is trusted-runtime validated for the actual Lesser Heal SpellScript factory/init/success callback and OnCheckCast veto path; it does not generalize to other scripts.
- F56e closes only the hard-coded Flash of Light rank-1 ScriptEffect-to-19993 path. Trusted #2484 measured `healGain=70`, both healer threat deltas `17.500`, unchanged recipient threat entries and all callback/ScriptMgr restoration assertions passing. Other ScriptEffect paths, Holy Light, DB script dispatch and arbitrary child graphs remain fail-closed.
- Core cast-time acceptance/rejection and complete HealReservation, mana, GCD and cooldown behavior across Succeeded/Failed/Interrupted terminals remain unproven.
- Druid, Shaman, Paladin, Warrior, Mage, Warlock, Hunter and Rogue class/role strategies are not implemented as production policies.
- Group-wide reduction of the accepted Map-owned live member-state partitions, one cross-subgroup Assignment authority, assignment-bound Bot execution, Raid-wide target/threat/CC/interrupt/dispel/mechanic coordination and Vanilla dungeon/raid encounter strategies remain future work. Static full-roster MemberSlot publication is implemented at Phase 2b scope; per-Map live partitions are accepted at five-member Core-runtime scope, while 20/40-member mixed Group/Raid scale validation is still required. The next contract gate is Phase 2c scale, followed by Phase 3 in GROUP-RAID-CONTRACT.md; ENCOUNTER-ARCHITECTURE.md defines downstream mechanic architecture.
- The trace/reporting pipeline is bounded and useful; richer AI/boss state, broader arbitration detail, ordinary-member per-hit health deltas, cross-map closure and deployment-diagnostics integration remain explicit gaps.

NewEngine is an exclusive development mode, not a complete/playable combat AI. Missing behavior is a deliberate no-op, never Legacy fallback. CI and trusted simulator fixtures validate only the paths they execute; in-game quality and deployment remain separate gates.

## 18. Immediate next implementation sequence

1. **Finish Phase 2c scale — Map-owned observation partitions:** Trusted-validate the corrected four-Raid-Map fixture (each Map capacity at least 11), including marker-safe Map::Add and F62b Map-tick effect observation, with mixed human/Bot 20- and 40-member Groups. Require complete roster closure, exactly-once GUID ownership, all field-family completeness, 5-member subgroup layout, MembershipGeneration advancement on roster growth, fresh MemberBindingGeneration on transfer, unchanged membership identity on transfer, explicit Unknown on expiry, monotonic epoch recovery, cleanup and bounded runtime/partition rows; preserve F55q/F67a/F54u as regression.
2. **Phase 3 — one Group-wide reducer:** combine the authoritative static roster and all current Map-local partitions into one immutable Group/Raid observation, rejecting stale Group/membership/binding generations and marking absent/delayed partitions incomplete.
3. **Phase 4 — one global Assignment authority:** move target/add and responsibility ownership behind one Group-wide namespace with deterministic arbitration, idempotent renewal and generation-safe owner transfer/terminal cleanup. Human Main Tank and observed human contributions participate in the same global context without treating them as Bot commands.
4. **Phase 5 — addressed Bot execution:** each Bot executes only assignments addressed to it and revalidates exact binding/assignment/encounter generations on its owning Map thread before side effects. Validate mixed human/Bot rosters at 5, 20 and 40 members; five-member fixtures remain regression.
5. Only after the global contract passes, migrate HealReservation and CC/Interrupt/Dispel ownership/execution to the shared authority, add generic mechanic constraints/spatial/GameObject execution, and implement encounter-specific strategies. Do not prioritize more five-player action slices ahead of the global context and assignment contract.

No merge, image publication, production deployment or live-realm change is implied by these milestones.