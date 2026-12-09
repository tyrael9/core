# Group/Raid Observation and Assignment Contract

Status: normative implementation contract, refreshed 2026-12-09 PT. One complete Core Group/Raid is the tactical domain; this contract defines the staged path from full roster capture to one global Assignment authority.

**F42/F66m predecessor gate accepted:** Trusted [#48218655598](https://github.com/tyrael9/core/actions/runs/48218655598) on [d7fc17a](https://github.com/tyrael9/core/commit/d7fc17aae68d176d07fd9aae6d26960e20af9199) passed the exact Minor Healing Potion Spell 439 child/mutation aggregate, zero-charge rejection, multi-slot use and delayed pre-/post-mutation cancellation; F66m Polymorph action/late-denial/cleanup acceptance; outer CoreMapLifecycle, simulator/GDB/wrapper exits and final Runtime PASS.

**Group/Raid Contract Phases 1, 2a and 2b:** Phase 1 identity/state machine and Phase 2a 5/20/40 full-roster value model are accepted at their documented pure/CI scope. Phase 2b is accepted at its Core/Trusted scope: Group lifetime generations and World-thread copied MemberSlot publication into `GroupRosterRegistry` before Map fan-out. Trusted [#48243435261](https://github.com/tyrael9/core/actions/runs/48243435261) passed the full ARM64 build and Core-backed runtime; artifact [#16254764275](https://github.com/tyrael9/core/actions/runs/48243435261/artifacts/16254764275) contains the Group lifetime smoke marker, CoreMapLifecycle=1, simulator/GDB/wrapper exits and aggregate Runtime PASS. PR-safe [#48243444711](https://github.com/tyrael9/core/actions/runs/48243444711) passed public tests/build/harness. Participant-kind provenance remains Unknown until an authoritative classifier is integrated.

**Phase 2c — Map-owned local observations (five-member/two-Map runtime accepted; mixed 20/40-member scale fixture implemented, Trusted revalidation pending).** The pure contract defines `MapPartitionIdentity`, `MapMemberObservation`, `MapMemberPartitionObservation`, `MapMemberPartitionCursor` and `ApplyMapMemberPartitionObservation()`. The Core collector in `Map::PublishPartyBotMemberPartitionFrame()`, called from owning `Map::Update()`, scans only that Map's attached Players and copies scalar values; no Player/Unit/Spell pointer is stored or sent to another Map. It uses the current complete World-published Group roster to verify each member and carries global MembershipGeneration into each local partition. Field families remain independently optional through `validFields`. `MapMemberPartitionRegistry` fences Map lifetime and Player binding generations, atomically replaces frames, preserves Partial/Unknown, invalidates departing bindings on `Map::Remove()` and retires exact Map lifetimes. `MapManager::Update()` runs stale sweep after the previous Map workers join and before next fan-out.

`MapMemberPartitionRegistry` is a value-only cross-Map store keyed by `(mapId, instanceId)`, with the concrete Map `lifetimeGeneration` fencing object reuse. Each Map atomically replaces its complete local frame; an empty frame means that this Map currently contributes no Group rows and does not mean the Group/Raid is empty. The registry validates Group/partition/membership identity, assigns monotonic per-partition epochs, checks wrap-safe sample time, rejects stale actor binding generations, and exposes copied partitions to a future Group-wide reducer. Partial/Unknown frames advance freshness but are never exposed as current-complete data. Malformed frames are validated before replacement, so they cannot evict an existing valid lifetime.

On `Map::Remove(Player*)`, the exact old binding is invalidated before detach/AI leave processing: the shard becomes Partial immediately and the detached binding is retained as a tombstone so a delayed writer carrying the same token is rejected. `Map::Add(Player*)` issues a strictly newer process binding token. `Map::~Map()` retires only its exact `MapPartitionIdentity`; an old destructor cannot retire a newer Map reusing the same map/instance IDs.

Pure regressions cover malformed replacement atomicity, stale sample/binding rejection, exact detach tombstones, fresh rebind, stale Map-lifetime rejection, exact retirement, newer Map lifetime reuse, empty local frame replacement, concurrent Map writers, uint32 clock-wrap expiry and independent per-Group cursor freshness. All four MapMemberPartitionRegistry tests are registered in PartyBotEngineTests. F55q adds live same-Map Core verification: the complete Group roster is published, real Map::Update() captures all five local Player value rows, Map::Remove() yields Partial/tombstone, Map::Add() issues a fresh binding/epoch and complete republish, and a delayed old-binding writer is rejected. F67a adds live cross-Map coverage on the same complete Group: independent source/destination partitions, exact member ownership after transfer, expiry of both cursors to Unknown, real Map-tick recovery with increasing epochs, destination Map destruction, same-map-ID/new-instance/new-lifetime recreation, fresh capture and full cleanup. The runner requires the dedicated F55q and F67a fields and exact PASS markers.

Trusted [#48400527121](https://github.com/tyrael9/core/actions/runs/48400527121) on [b9c5b994](https://github.com/tyrael9/core/commit/b9c5b9948ff6469831d7ed83b15b03ea79b2c91c) passed the complete Core-backed simulator. F55q reported all same-Map collector, five-member parity, detach Partial/tombstone, fresh binding and stale-writer assertions; F67a reported two live Map partitions, member transfer, five-second stale expiry to Unknown, fresh epochs, exact destination retirement/recreation and cleanup; F54u reported `locationRestored=1`, `groupRestored=1`, `instanceValidRestored=1`, `noEffects=1`, and exactly-once failed terminal. The run completed all Test-map stages, `CoreMapLifecycle=1`, `passed=1 exitCode=0`, normal GDB/wrapper exit and aggregate `Runtime PASS`; artifact [#16332024802](https://github.com/tyrael9/core/actions/runs/48400527121/artifacts/16332024802). Matching PR-safe [#48400547227](https://github.com/tyrael9/core/actions/runs/48400547227) passed the public build/tests/harness. **Accepted scope currently remains five-member same-/cross-Map runtime only.** The first 20/40 scale attempt used four ordinary dungeon Maps and failed Trusted [#48407240438](https://github.com/tyrael9/core/actions/runs/48407240438): the 20/40 roster, partition, exactly-once GUID, subgroup, mixed participant and MembershipGeneration checks passed, but moving a member into a full ten-player destination was rejected by the real `DungeonMap::CanEnter()` cap (`transferRebind=0`, no rows after transfer, later expiry/recovery/cleanup consequently failed). Fix [dd1d7143](https://github.com/tyrael9/core/commit/dd1d7143317e21c6c457622fe51109ddc704ebe4) now selects four distinct Vanilla Raid Maps and requires each DBC `maxPlayers >= 11`, hard-gates capacity and logs each remove/detach/add plus teardown restoration; [fe1b8f5e](https://github.com/tyrael9/core/commit/fe1b8f5e59ce77abbe7ca9d10475b8def23e5651) fixes the initial compile-time declaration-order error. Trusted [#48411626726](https://github.com/tyrael9/core/actions/runs/48411626726) passed ARM64 build/harness/preflight but failed in Core runtime before scale assertions: F62b's Taunt effect was not observed, then transfer hit the null-AI test marker in `PlayerBotMgr::OnPlayerInWorld()` / `Map::Add()`. [f144d041](https://github.com/tyrael9/core/commit/f144d0417a75fb7a33d9441d81601443ad00bb2e) fixes marker-safe fixture Add and drives F62b through normal Map ticks. Trusted [#48428086661](https://github.com/tyrael9/core/actions/runs/48428086661) / PR [#48428099943](https://github.com/tyrael9/core/actions/runs/48428099943) is revalidating the change. **Do not claim 20/40 product acceptance until the corrected fixture's marker, every assertion, cleanup, all simulator stages and aggregate Runtime PASS succeed.**

**Phase 2c boundary:** Map-local collection and storage are now accepted at the tested five-member Core-runtime scope. This still does not create the Group-wide reducer, Group/Raid-wide decision state, role/mechanic assignment or execution authority. Map shards remain data-capture/execution boundaries only. Five-member tests are regression fixtures, not the product boundary. The corrected mixed 20/40-member, four-Raid-Map fixture is undergoing revalidation in Trusted [#48411626726](https://github.com/tyrael9/core/actions/runs/48411626726) / PR [#48411644570](https://github.com/tyrael9/core/actions/runs/48411644570); product acceptance remains pending its complete assertion set and aggregate Runtime PASS. Phase 3 remains one Group-wide reducer, Phase 4 one global Assignment authority, and Phase 5 addressed local Bot execution.
## 1. Non-negotiable model

One complete Core Group is one tactical domain, whether its current roster is a five-player party, a 20-player raid or a 40-player raid.

- One Group/Raid observation context describes every member, including human Players and Bots in every subgroup.
- One Group/Raid assignment authority arbitrates shared targets, responsibilities, reservations and mechanic work.
- Each Bot has its own local executor and action lifecycle, but cannot independently choose a competing tactical plan, owner, target or responsibility outside the assignments it receives.
- Subgroup IDs are descriptive game metadata. They may be inputs to a verified Vanilla rule (for example, a party-limited spell), but never create a separate planner, coordinator or ownership namespace.
- Map/instance partitions may collect observations and execute Core actions on their owning map thread. They are data/ownership boundaries, not tactical boundaries.
- Five-member tests remain fast regression fixtures. Product-scope contract acceptance includes mixed human/Bot rosters at 20 and 40 members.

The first Group/Raid contract milestone is foundational infrastructure, not a new boss action. Do not expand Interrupt/Dispel execution, HealReservation integration or encounter-specific mechanics ahead of this contract.

## 2. Identity and generations
## 2. Identity and generations

The global context must distinguish the lifetime of a Group from the lifetime of its membership and encounter:

- GroupIdentity: Core Group ID plus a generation that changes when the Group is recreated or its identity is otherwise invalidated.
- MembershipGeneration: monotonically advances when the authoritative roster GUID set changes (join, leave, removal, disband/recreate). Subgroup movement/reordering is metadata-only and does not change membership identity. A snapshot or assignment from an older membership generation cannot silently apply to a newer roster.
- MemberBindingGeneration: a per-member generation that advances when the live Player/Bot actor binding is replaced (disconnect/reconnect, session/AI rebind or Map transfer where the executing actor instance changes). A GUID can remain the same while its actor binding changes; old map observations and late action terminals must not be accepted as current merely because the GUID matches.
- EncounterIdentity: Group identity plus encounter ID/generation and the active instance/map topology relevant to that encounter.
- ObservationEpoch: monotonically advances for accepted observation publications. It is not a substitute for MembershipGeneration or EncounterIdentity.
- AssignmentId and AssignmentGeneration: stable identity for a responsibility and a generation that changes on ownership transfer or materially changed assignment.

All IDs crossing map threads are scalar/value identities (GUIDs, IDs, enums, timestamps, bounded arrays). No Core object pointer, iterator, reference or map-owned container may cross a map-thread boundary.

A GUID alone is not sufficient authority. Every assignment is scoped to the Group generation and MembershipGeneration; executable owner work also carries the owner's MemberBindingGeneration. Encounter-specific work includes EncounterIdentity. Map/instance identity is additionally checked by the executing adapter.

## 3. Group roster observation

The roster is the authoritative membership view, separate from the subset currently eligible to act in an encounter. Each member record must represent, with explicit known/unknown values where applicable:

- GUID and participant kind (human Player, Bot or explicitly Unknown) with provenance;
- MemberBindingGeneration, separate from MembershipGeneration;
- subgroup metadata, class, level and role with provenance/known state;
- online, in-world, alive, connected and combat state;
- current map/instance, position, movement and whether the member is currently in the encounter shard;
- health and power values with timestamps/freshness;
- current target/victim, cast/channel and interruption state when observable;
- relevant auras, control states, threat relationships and observed mechanic contributions;
- actor capabilities and restrictions needed to determine whether an assignment is executable;
- per-field validity, source, sample time and observation completeness.

Offline, dead, disconnected, crowd-controlled, out-of-instance or otherwise unavailable members remain in the global roster. They are not eligible actors merely because their GUID remains in the Group. Availability is a derived, time-bounded assessment.

Human and Bot members use the same observation schema. The engine never issues a Core action on behalf of a human. It observes human target, cast, aura, position, threat and mechanic behavior so global assignments do not duplicate work already visibly being performed.

## 4. Encounter and world observation

The encounter observation is a value-only projection associated with the Group context. At minimum it must support:

- encounter/instance identity, active state, phase and authoritative phase-transition evidence;
- boss/add identity, entry, life/health, victim and target-switch facts;
- hostile-to-member and member-to-hostile relationships, including sufficient threat provenance to reject ambiguous ownership;
- relevant casts, channels, spell IDs, start/finish/cancel state and freshness;
- relevant auras/debuffs/control effects with caster, target, apply/remove/expiry evidence;
- spawn, summon, death, despawn and replacement identity;
- GameObject identity, kind, state, location and interaction availability;
- spatial hazard/region observations with geometry, source, time window and confidence;
- encounter counters or instance-script state that affect phase or mechanic eligibility.

Every collection has an explicit completeness state. Unknown, unavailable, stale and not-observed are distinct from false or absent. Incomplete observation must not release a live assignment, declare a mechanic complete, infer that a hostile is safe, or authorize an action whose preconditions depend on missing data.

An encounter participant set is a derived view over the complete Group roster. It does not replace the roster and must be recomputed as members move, die, disconnect or change instance.

## 5. Observation publication and map partitions

Map-local collectors publish immutable value snapshots with:
- GroupIdentity and MembershipGeneration;
- map/instance partition identity;
- ObservationEpoch and sample time;
- explicit coverage/completeness for each field family;
- member/hostile/object records and source provenance.

The global observation reducer accepts only data matching the current Group generation. It must reject older generations, stale samples and duplicate/out-of-order publications deterministically. A missing map partition is represented as incomplete; it is never silently treated as an empty partition.

No map thread synchronously inspects objects owned by another Map. Cross-map data is transferred as bounded value messages. The global reducer may combine those messages into one tactical context without granting a collector authority to assign work.

A Group membership change invalidates all affected membership-derived views and triggers reconciliation. Map transfer invalidates old map-local observations and causes a new partition publication; it does not create a new tactical Group or an independent planner.

### Core 5875 ownership and roster-source audit

The pinned Core already exposes an authoritative, offline-preserving roster surface: `Group::GetMemberSlots()` returns every `MemberSlot`, whose value fields are GUID, name, subgroup and assistant. A missing Player object does not remove that slot. Subgroup changes are handled by `Group::ChangeMembersGroup`, including offline members; they update the slot's subgroup metadata without changing the roster GUID set.

The threading contract is explicit in [PacketProcessing.h](https://github.com/tyrael9/core/blob/work/partybot-engine-foundation/src/game/PacketProcessing.h): `PACKET_PROCESS_GROUP` aliases `PACKET_PROCESS_WORLD`, and the Group packet handlers run in the world-session processing stage. [World::Update](https://github.com/tyrael9/core/blob/work/partybot-engine-foundation/src/game/World.cpp) processes sessions before calling `MapManager::Update`; the MapManager then dispatches Map updates to its worker pools. Core documents Group reads as safe on a Map thread but Group writes as World-thread-only. Therefore roster metadata is stable/read-only during the parallel Map-update pass.

The current [PartySnapshotBuilder](https://github.com/tyrael9/core/blob/work/partybot-engine-foundation/src/game/PlayerBots/Engine/PartySnapshotBuilder.cpp) iterates the Group member slots but resolves each GUID via the current `map->GetUnit` and filters to the current map/instance. It is intentionally a shard-local observation, not a complete roster. A Map collector must not compensate by calling [ObjectAccessor::FindPlayer](https://github.com/tyrael9/core/blob/work/partybot-engine-foundation/src/game/ObjectAccessor.h) to dereference another Map's Player: Map-owned live state must be read on its owning Map thread and copied to values.

Implementation consequence:
- capture/copy the full Group member-slot metadata at the World→Map update boundary, preserving offline and out-of-shard members;
- classify human/Bot only from an authoritative source with provenance; use Unknown rather than guessing when participant kind is unavailable;
- each Map publishes live status only for Players it owns, as bounded value records keyed by GroupIdentity, MembershipGeneration, MemberBindingGeneration and partition identity;
- reduce those publications into one Group context; an absent or delayed partition is Unknown/incomplete, never proof that a member or object disappeared;
- keep subgroup in the member metadata for verified Vanilla rules, but never use it as a planner, coordinator or assignment namespace.


## 6. Global assignment authority

Only the Group/Raid assignment authority may create, renew, replace, transfer or release a shared assignment. Its namespace is the complete Group generation, not (Group, subgroup), (Bot, map) or a local PartyCoordinator instance.

An assignment record must carry at least:

- GroupIdentity, MembershipGeneration and optional EncounterIdentity;
- AssignmentId and AssignmentGeneration;
- typed responsibility (initial categories include primary target, add ownership/peel, DPS assist target, healer responsibility, CC, interrupt, dispel and encounter mechanic);
- owner GUID and owner kind (human-observed contribution or Bot execution assignment);
- owner MemberBindingGeneration for Bot execution, so a terminal from a previous actor/session binding cannot complete successor work;
- subject/target GUIDs and any anchor/reference GUIDs;
- required capability/role constraints and action-family constraints;
- source ObservationEpoch and the exact preconditions used for assignment;
- state, priority, exclusivity/capacity and deterministic tie-break data;
- creation/renewal/expiry times and transfer/release reason.

A human-observed contribution is not a Bot assignment and is not an instruction accepted by a human. It is evidence that an objective is in progress or satisfied. The authority can use it to avoid assigning duplicate work to a Bot, but only authoritative observation can advance that contribution's state.

For exclusive work, at most one live owner exists for a given assignment key across all subgroups. Multi-actor responsibilities must declare capacity and distinct slots explicitly; they must not emulate exclusivity with several local leases.

Ownership transfer is atomic at the assignment authority. The new AssignmentGeneration supersedes the prior generation. A delayed terminal, renewal or release from the old generation cannot clear or mutate the new owner's row. Renewals are idempotent for the same owner and generation. Competing claims are resolved deterministically against one current Group observation and one revision, not independently on each Bot tick.

Assignments expire or are released only on authoritative evidence: completion, owner unavailability, target/object disappearance, encounter/Group generation change, changed preconditions, explicit transfer or bounded timeout. Incomplete observation alone is not proof that the target or assignment disappeared.

## 7. Bot execution contract

Each Bot executes only assignments addressed to it. Local code may choose the safe mechanical details of carrying out an assignment (for example, movement path or a supported cast adapter) but may not independently choose a different tactical target, claim shared ownership, or create a conflicting role/mechanic responsibility.

Before any side effect, the actor's owning map thread must re-resolve GUIDs and revalidate:

1. GroupIdentity and current MembershipGeneration;
2. assignment ID/generation, owner GUID and current live state;
3. EncounterIdentity and relevant map/instance identity;
4. source observation freshness and the assignment's required completeness;
5. target/subject existence, life, map, range, LOS and current game-state preconditions;
6. spell/item/action capability, cooldown/resource and action-specific safety constraints.

The adapter returns a typed result correlated to the exact AssignmentId/Generation: accepted/started, succeeded, failed, interrupted, cancelled, stale/rejected or unknown. A terminal from a predecessor generation must not release a successor assignment. Side effects are executed only on the owning Map thread.

When the current observation is incomplete, stale or contradictory, the Bot does not invent a replacement plan. It waits, completes only safe local recovery behavior already allowed by policy, or reports a typed rejection/unknown result to the global authority.

## 8. Assignment lifecycle and reconciliation

The minimum lifecycle is:

Unassigned → Proposed → Assigned → InFlight → Satisfied

with explicit alternatives Rejected, Failed, Interrupted, Expired, Cancelled and Transferred. Human-observed contribution uses a separate observation-backed state and never shares Bot acceptance semantics.

Reconciliation runs against one current Group observation and one membership generation. It must handle:
- member join/leave/removal, disconnect/reconnect and Bot teardown;
- member death/resurrection and control/CC changes;
- member map/instance departure or arrival;
- target/add/object death, despawn, replacement and target-switch changes;
- role/capability changes, encounter phase transitions and precondition drift;
- assignment timeout, action terminal and stale predecessor events.

Reconciliation must be idempotent. Repeating the same observation cannot create a new assignment generation or duplicate ownership. A changed owner/precondition must advance generation. Assignment cleanup is exact by Group generation, assignment ID/generation, owner and subject.

## 9. Required invariants

The implementation and tests must enforce:

1. One Group identity maps to one tactical context regardless of subgroup count or roster size.
2. MembershipGeneration changes only for roster identity changes; subgroup movement does not split or recreate membership.
3. A same-GUID actor rebind advances MemberBindingGeneration; prior-binding observations and terminals cannot apply to the new binding.
4. No subgroup, Bot or map-local collector can independently grant shared assignment ownership.
5. Every human and Bot member is represented in the complete roster, including unavailable members with explicit state.
6. Subgroup reordering does not change global assignment results unless a verified game rule makes subgroup relevant.
7. An observed human Main Tank or mechanic contribution prevents duplicate Bot assignment when the evidence is complete and fresh.
8. An exclusive target/mechanic responsibility has at most one live owner across all subgroups.
9. Assignment transfer is generation-safe; delayed predecessor events cannot release successor work.
10. Incomplete/stale data is Unknown, not absence or permission.
11. Each Bot's Core action executes on its owning map thread and revalidates the global assignment immediately before side effects.
12. No Core pointers cross map threads; queues, caches, messages, reservations and traces are bounded.
13. Replaying the same observation and event sequence is deterministic and idempotent.
14. The same semantics hold for 5-, 20- and 40-member Groups.

## 10. Implementation and acceptance sequence

The Phase 1 pure identity/state-machine contract and Phase 2a pure complete-roster value model are accepted. Phase 2b now connects static Core Group metadata to the Engine through a World-thread, immutable value publication. Dynamic Player state remains Map-owned; the registry and snapshot contain no Group/Player pointers.

Next implementation sequence:
1. **Phase 2b — complete at source/CI/Trusted-smoke scope:** every Core `Group` receives a nonzero lifetime generation; the World thread copies the complete `MemberSlot` value roster into `GroupRosterRegistry` after delayed teleports and before parallel Map fan-out. The registry publishes immutable values, fences reused Group IDs with the object-lifetime token, rejects invalid/duplicate rows and prunes absent Groups. `PartySnapshot` copies the current complete roster cursor. The Trusted runtime smoke verifies distinct nonzero lifetime tokens for real Core `Group` objects; pure registry tests verify replacement and expiry. There is not yet a full live ObjectMgr→registry capture fixture. Preserve MembershipGeneration on metadata-only edits; change it only when the sorted GUID identity set changes. Participant kind remains Unknown until authoritative provenance is available.
2. **Phase 2c scale — Map-owned member observations:** Trusted-validate the corrected fixture across four real Core Raid Maps, each with `maxPlayers >= 11`, at 20 and 40 Group members. Require every Group slot exactly once in its owning partition, per-field completeness, complete 5-member subgroup layout, mixed Human/Bot provenance, MembershipGeneration advancement on 20→40 roster growth, fresh MemberBindingGeneration on Map transfer, unchanged membership on transfer, explicit Unknown on expiry, fresh monotonic epochs, no foreign-Map pointers, cleanup and bounded runtime/partition rows. Do not infer empty from an absent partition.
3. **Phase 3 — Group-wide observation reducer:** aggregate the authoritative roster and all map-local value partitions into one Group/Raid view. Reject stale generations and out-of-order samples; missing partitions remain incomplete.
4. **Phase 4 — one global Assignment authority:** move target/add and responsibility ownership behind one Group-wide authority. Test cross-subgroup competition, human Main Tank evidence, human-observed work, atomic owner transfer, stale terminal, reconnect/death/despawn cleanup.
5. **Phase 5 — Bot execution adapter and scale:** local executors consume addressed assignments only and revalidate binding/assignment/encounter identity on their owning Map thread. Keep five-member fixtures as regressions; add 20-/40-member mixed human/Bot acceptance and bounded CPU/memory/update/trace measurements.

HealReservation, CC, Interrupt, Dispel and encounter mechanics remain downstream of the Group-wide authority.

Only after these contracts pass should follow-on slices integrate HealReservation with the global authority, add Interrupt/Dispel/CC mechanic execution beyond the bounded F66m proof, implement hard mechanic constraints/spatial tactics/GameObject interaction, and then add encounter-specific strategies such as Zul'Gurub. Do not turn the 5-member fixture into an intermediate product architecture or implement encounter mechanics ahead of global observation and assignment semantics.

## 11. Explicit non-goals for the contract milestone

- No new production combat strategy or class rotation.
- No production registration of F66m's test-only Polymorph action.
- No Interrupt/Dispel execution or expansion of spell-effect admission scope.
- No HealReservation policy rewrite or weakened healer safety.
- No boss-specific Zul'Gurub implementation.
- No independent subgroup planners or map-local assignment authorities.
- No manual test-realm dependency, merge, image publication or deployment authorization.

The contract milestone is accepted only when its pure, Core-backed and scale-specific assertions all pass at their stated evidence levels. A five-member runtime pass alone cannot establish Group/Raid-wide support.

## 12. Current source gap map (audited 2026-12-08; Phase 2b World→Map publication rechecked against 45a0441)

The existing implementation is useful input to the migration, but it does not yet satisfy this contract:

- `PartySnapshot` carries map/instance and local actor/hostile observations plus `GroupIdentity`, a copied `GroupRosterCursor` and `hasCompleteGroupRoster`. The copied roster contains Group lifetime identity, MembershipGeneration, Group type and static GUID/name/subgroup/assistant/participant-provenance values. It is not a cross-Map dynamic-state snapshot, and it does not yet carry a reduced set of per-member live-state field-family completeness across all Maps.
- Core `Group::MemberSlot` exposes value metadata for every roster slot: GUID, name, subgroup index (`group`) and assistant flag. Phase 2b now copies these fields in `MapManager::Update()` on the World thread, after delayed teleports and before parallel Map updates, and publishes them through `GroupRosterRegistry`. No foreign-map Player object is dereferenced or copied.
- `PartySnapshotBuilder.cpp` continues to resolve live member Units only through the owning `Map::GetUnit(guid)`. Its `members` vector is still a same-map dynamic actor/encounter partition. The new static full roster is copied separately from `GroupRosterRegistry`; the builder must not be widened by dereferencing foreign-map Player pointers from another Map thread.
- The map-local member vector carries dynamic values only for members resolvable on the builder's Map, and derives `isPlayerBot` from local CombatBot AI. Unavailable/out-of-shard members remain in the separate static roster and are represented by Map-owned partitions; those partitions are not yet reduced into a single cross-Map tactical observation. The accepted five-member F55q/F67a/F54u fixtures do not establish 20/40-member scale.
- `PartyCoordinatorRegistry` is explicitly keyed by `(groupId,mapId,instanceId)`. Its coordinator owns local snapshots, reservations, encounter IDs and hostile leases. Its encounter identity currently records Group ID plus one map/instance, and reconciliation rejects snapshots from another shard. This is valid map-thread ownership for local collection/execution, but it is not the required global assignment authority.
- Existing hostile lease IDs and action IDs already provide useful stale-terminal protection within their bounded scopes. They are not substitutes for Group generation, membership generation, a global assignment namespace or cross-shard atomic ownership transfer.
- Existing F64 target/add leases, F66l action-scoped control reservations and Phase 6 HealReservation primitives should be treated as migration inputs. Do not duplicate their policy or introduce parallel ledgers; reconcile them behind one Group-wide authority after the observation and assignment contract has landed.

Phases 1 and 2a are accepted at pure/CI scope; Phase 2b is implemented and Trusted-validated at source/CI/Group-lifetime-smoke scope. Phase 2c Map-owned publication, partition fencing, detach invalidation, stale expiry, live cross-Map transfer and exact Map lifecycle are Trusted-runtime accepted at five-member scope by [#48400527121](https://github.com/tyrael9/core/actions/runs/48400527121) on [b9c5b994](https://github.com/tyrael9/core/commit/b9c5b9948ff6469831d7ed83b15b03ea79b2c91c). The remaining Phase 2c product gate is Trusted aggregate acceptance of the corrected mixed human/Bot 20/40-member, four-Raid-Map fixture [#48428086661](https://github.com/tyrael9/core/actions/runs/48428086661). The initial run [#48407240438](https://github.com/tyrael9/core/actions/runs/48407240438) exposed the ten-player `DungeonMap::CanEnter()` capacity rejection; commits [dd1d7143](https://github.com/tyrael9/core/commit/dd1d7143317e21c6c457622fe51109ddc704ebe4) and [fe1b8f5e](https://github.com/tyrael9/core/commit/fe1b8f5e59ce77abbe7ca9d10475b8def23e5651) correct the fixture and its teardown/compile issues. Only after successful corrected runtime should the Group-wide reducer be implemented; only after complete observation is accepted should shared ownership move behind one global Group authority. Preserve the local Map-thread executor boundary throughout.
