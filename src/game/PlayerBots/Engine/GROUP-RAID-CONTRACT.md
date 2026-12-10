# Group/Raid Observation and Assignment Contract

Status: normative implementation contract, refreshed 2026-12-10 PT. One complete Core Group/Raid is the only tactical domain; Maps and subgroups never create independent planners or assignment namespaces.

**Current acceptance state — refreshed 2026-12-10 PT.**

- **Phases 1, 2a and 2b:** accepted at their documented pure-contract, complete-roster and World-thread publication scopes.
- **Phase 2c:** Map-owned collection and partition lifecycle accepted at five-member same-/cross-Map runtime and mixed 20/40-member four-Map Trusted scale-fixture scope. Trusted [#48428086661](https://github.com/tyrael9/core/actions/runs/48428086661) passed the ARM64 / Vanilla 5875 build, simulator gates and aggregate Runtime PASS; artifact [#16346152374](https://github.com/tyrael9/core/actions/runs/48428086661/artifacts/16346152374).
- **Phase 3 — accepted at tested Trusted runtime scope:** [#48442867758](https://github.com/tyrael9/core/actions/runs/48442867758) on [7038e1cc](https://github.com/tyrael9/core/commit/7038e1cc7befac0894c11c9029b800a6179fff49) passed ARM64 / Vanilla 5875 build, pure tests and Core-backed simulator. Four Map-local PartySnapshot/DecisionContext consumers verified the same Group-wide epoch chain 1→2→3→4→5, with 20/40-member coverage, transfer/rebind, Partial/Unknown expiry and recovery. All five consumer gates and aggregate Runtime PASS were required.
- **Phase 4 — producer and global authority accepted at the tested Trusted runtime boundary:** Trusted [#48464390376](https://github.com/tyrael9/core/actions/runs/48464390376) passed ARM64 / Vanilla 5875 build, pure tests, report collector and the Core-backed 20/40-member four-Map simulator. The required marker verified 8 Bot candidates/2 winners at 20 members and 20 Bot candidates/2 winners at 40 members, all four Map partitions contributing, one shared authority, transfer/rebind fencing, Partial fail-closed cancellation, Complete recovery and Group teardown retirement. Final simulator `passed=1 exitCode=0`, GDB/wrapper exit 0 and aggregate Runtime PASS were required; artifact [#16364130411](https://github.com/tyrael9/core/actions/runs/48464390376/artifacts/16364130411). Matching PR-safe [#48464397150](https://github.com/tyrael9/core/actions/runs/48464397150) passed public build validation; the secret-backed runtime was skipped by policy. This accepts the narrow `AddOwnership` producer and authority lifecycle only, not combat strategy registration.
- **Phase 5a — addressed Bot receipt/preflight accepted at bounded Trusted-runtime scope:** Trusted [#48473308672](https://github.com/tyrael9/core/actions/runs/48473308672) passed the full Linux ARM64 / Vanilla 5875 build and Core-backed simulator. Its mandatory 40-member/four-Map real-Bot `PartyBotAI` marker verified exact-owner delivery, wrong-owner rejection, owning-Map InFlight acknowledgement, transfer-induced cancellation, stale-binding rejection and cleanup (all fields 1). Phase 4's 20/40-member producer/arbitration marker also remained all 1; simulator ended `passed=1 exitCode=0`, GDB/wrapper exit 0 and aggregate Runtime PASS. Artifact [#16367636953](https://github.com/tyrael9/core/actions/runs/48473308672/artifacts/16367636953). Matching PR-safe [#48473315758](https://github.com/tyrael9/core/actions/runs/48473315758) passed public validation; private runtime was skipped by policy. This accepts receipt/preflight/InFlight only, not sustained execution or target selection.
- **Phase 5b — owner lifecycle is partially implemented; bounded slices are validated, but the phase is not accepted.** Trusted [#48496188350](https://github.com/tyrael9/core/actions/runs/48496188350) passed owning-Map lease renewal, Core target-death `Succeeded`, victim-drift `Interrupted` and exact terminal replay. Trusted [#48497993902](https://github.com/tyrael9/core/actions/runs/48497993902) plus PR-safe [#48498002083](https://github.com/tyrael9/core/actions/runs/48498002083) passed stale old-binding terminal rejection after same-GUID cross-Map rebind. Targeted expiry/replay rejection/reacquisition passed aggregate Trusted Runtime [#48506432984](https://github.com/tyrael9/core/actions/runs/48506432984): Phase 4 `transferRebind=1`, Phase 5a markers all 1, Phase 5b renewal/expiry/late-terminal rejection/reacquisition/Core terminals all 1, top-level simulator `passed=1 exitCode=0`, GDB and wrapper exit 0. The source now also handles pre-Start owner rejection when complete Group/Raid and owning-Map evidence positively contradicts the addressed AddOwnership proposal; incomplete evidence remains fail-closed. Trusted validation for [2fcfa4e](https://github.com/tyrael9/core/commit/2fcfa4eb1c9e3153ffb8832e52bde22e24cac9a2) and [d4e1bf8](https://github.com/tyrael9/core/commit/d4e1bf85492e187f3b4b126435a95d637c25c290), [615f46f](https://github.com/tyrael9/core/commit/615f46fb1a9f2338a8f02f968d87eccd74824f23) is pending. `Failed` is deferred until a Core combat action is dispatched under the assignment and its real action result can be correlated; do not synthesize failure for acknowledgement-only AddOwnership. Remaining: InFlight Group/membership retirement and owner-side 5/20/40 lifecycle scale. No Phase 5 acceptance or production combat registration is claimed.

Phase 4 is accepted at the tested producer/arbitration boundary, not as an autonomous combat system. The World-thread continues to submit exactly one complete candidate batch per Group observation epoch to the process-wide authority. Partial/Unknown observations close the decision gate. Phase 5 must preserve owning-Map execution and revalidate the exact Group, membership, owner binding, assignment ID/generation and source observation before any future side effect. Do not widen PartyCoordinatorRegistry or introduce per-Map/per-subgroup arbitration.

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
**Current Phase 4/5 implementation boundary (Phase 4 and 5a accepted at narrow scopes; Phase 5b targeted expiry accepted, owner pre-Start Rejected runtime pending):** `GroupRaidAssignmentAuthorityRegistry::Instance()` is the process-wide acquisition point. It keys the authority by Core Group ID and Group-lifetime generation, returns the same shared authority to concurrent callers, rejects stale generations, and retires/fences previous or absent Group lifetimes. After Map fan-out joins, `MapManager` reads the published Group/Raid observation and calls `BuildGroupRaidCandidateBatch` once for the whole Group; the narrow producer turns complete Bot in-combat victim observations into `AddOwnership` proposals. The complete batch is submitted once to the authority for deterministic cross-subgroup/Map slot arbitration. Trusted [#48464390376](https://github.com/tyrael9/core/actions/runs/48464390376) accepted the 20/40-member four-Map producer, shared authority, deterministic contention, Bot rebind fencing, Partial cancellation, recovery and Group teardown retirement gates with aggregate Runtime PASS; PR-safe [#48464397150](https://github.com/tyrael9/core/actions/runs/48464397150) passed public validation. **Phase 5a — addressed Bot receipt/preflight is accepted at its bounded Trusted-runtime scope:** Trusted [#48473308672](https://github.com/tyrael9/core/actions/runs/48473308672) exercised the real-Bot 40-member/four-Map fixture with exact-owner delivery, wrong-owner rejection, owning-Map InFlight acknowledgement, transfer cancellation, stale-binding queue rejection and cleanup. Phase 5 adds bounded exact-owner assignment retrieval and a NewEngine owning-Map host preflight: current Group identity/membership, fresh shared observation epoch, owner binding, assignment identity and same-Map live victim/hostile must still agree before the authority accepts Start and marks the assignment InFlight. It does not retarget or perform a new Core combat side effect. **Phase 5b Trusted slices:** [#48496188350](https://github.com/tyrael9/core/actions/runs/48496188350) verifies renewal/Core terminals/duplicate replay; [#48497993902](https://github.com/tyrael9/core/actions/runs/48497993902) verifies stale old-binding terminal rejection after same-GUID cross-Map rebind; [#48506432984](https://github.com/tyrael9/core/actions/runs/48506432984) verifies target-only expiry, late-terminal rejection, same-work reacquisition, Phase 4 transfer cancellation, and aggregate simulator PASS. A real owning-Map pre-Start Reject path has now been added for complete-evidence contradictions; Trusted retest is pending [2fcfa4e](https://github.com/tyrael9/core/commit/2fcfa4eb1c9e3153ffb8832e52bde22e24cac9a2), [d4e1bf8](https://github.com/tyrael9/core/commit/d4e1bf85492e187f3b4b126435a95d637c25c290), [615f46f](https://github.com/tyrael9/core/commit/615f46fb1a9f2338a8f02f968d87eccd74824f23). Incomplete evidence stays fail-closed. `Failed` awaits actual Core action/result correlation. Remaining: InFlight Group/membership retirement and owner-side 5/20/40 coverage.

**Phase 5b — partially implemented; bounded owner lifecycle slices have Trusted evidence, but the phase is not accepted.** Exact-owner InFlight polling, bounded `RenewLease`, Core target-death `Succeeded`, victim-drift `Interrupted`, duplicate replay and stale old-binding terminal rejection after rebind have passed bounded Trusted runs. Target-only expiry, late `Succeeded` rejection, shared-slot release, same-work reacquisition and preservation of the Phase 4 transfer/rebind regression passed aggregate Trusted Runtime [#48506432984](https://github.com/tyrael9/core/actions/runs/48506432984). A real owning-Map pre-Start `Rejected` path now declines work only when complete Group/Raid plus owner-Map evidence positively contradicts the proposal; incomplete evidence remains fail-closed. Trusted validation is pending [2fcfa4e](https://github.com/tyrael9/core/commit/2fcfa4eb1c9e3153ffb8832e52bde22e24cac9a2), [d4e1bf8](https://github.com/tyrael9/core/commit/d4e1bf85492e187f3b4b126435a95d637c25c290), [615f46f](https://github.com/tyrael9/core/commit/615f46fb1a9f2338a8f02f968d87eccd74824f23). `Failed` is deferred until Core combat action/result correlation exists. Still open: InFlight Group/membership retirement and owner-side 5/20/40 scale. Phase 5b and Phase 5 remain unaccepted.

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

Phases 1, 2a and 2b are accepted at their documented pure/CI and World-thread publication scopes. Phase 2c collection/partition lifecycle is accepted at the five-member and 20/40-member four-Map fixture boundaries. Phase 3 Group/Raid-wide reduction and Map-local PartySnapshot/DecisionContext consumption is accepted at the tested Trusted runtime boundary by [#48442867758](https://github.com/tyrael9/core/actions/runs/48442867758).

Implementation and acceptance sequence:
1. **Phase 4 — accepted:** preserve the Trusted producer/arbitration contract established by [#48464390376](https://github.com/tyrael9/core/actions/runs/48464390376): one shared Group-lifetime authority, one complete candidate batch per Group epoch, mixed 20/40-member four-Map sourcing, deterministic global slot winners, binding fencing, Partial/Unknown fail-closed behavior, recovery and Group teardown retirement. Synthetic victim GUIDs remain limited to copied observation values in the contention fixture; no foreign-Map Core pointer is resolved.
2. **Phase 5a — addressed assignment receipt/preflight (accepted at its bounded Trusted-runtime scope):** each Bot reads only bounded assignments addressed to its exact GUID and MemberBindingGeneration. On its owning Map thread it revalidates GroupIdentity, MembershipGeneration, the current shared observation epoch, assignment ID/generation, owner binding, local victim/subject identity and target availability before reporting Start to the authority. Trusted [#48473308672](https://github.com/tyrael9/core/actions/runs/48473308672) accepted the real-Bot 40-member/four-Map receipt, wrong-owner rejection, InFlight acknowledgement, transfer cancellation, stale-binding rejection and cleanup; this still does not choose a target or issue a new combat action.
3. **Phase 5b — owner lifecycle (bounded Trusted-runtime evidence, phase still open):** renewal/Core terminals/duplicate replay, stale old-binding fencing and target-only expiry/replay rejection/reacquisition have Trusted evidence; expiry/reacquisition plus Phase 4 transfer regression passed aggregate [#48506432984](https://github.com/tyrael9/core/actions/runs/48506432984). The new real owning-Map pre-Start `Rejected` path is implemented and awaits Trusted runtime [2fcfa4e](https://github.com/tyrael9/core/commit/2fcfa4eb1c9e3153ffb8832e52bde22e24cac9a2), [d4e1bf8](https://github.com/tyrael9/core/commit/d4e1bf85492e187f3b4b126435a95d637c25c290), [615f46f](https://github.com/tyrael9/core/commit/615f46fb1a9f2338a8f02f968d87eccd74824f23). Remaining: InFlight Group/membership retirement and owner-side 5/20/40 lifecycle. `Failed` remains deferred until real Core action/result correlation. Phase 5 is not accepted.
4. **Downstream:** only after the Group-wide assignment/execution contract is accepted should HealReservation, CC/Interrupt/Dispel execution and encounter mechanics migrate behind the shared authority.

HealReservation, CC, Interrupt, Dispel and encounter mechanics remain downstream of the Group-wide authority. Do not create separate local planners or move encounter-specific mechanics ahead of this contract.

## 11. Explicit non-goals for the contract milestone

- No new production combat strategy or class rotation.
- No production registration of F66m's test-only Polymorph action.
- No Interrupt/Dispel execution or expansion of spell-effect admission scope.
- No HealReservation policy rewrite or weakened healer safety.
- No boss-specific Zul'Gurub implementation.
- No independent subgroup planners or map-local assignment authorities.
- No manual test-realm dependency, merge, image publication or deployment authorization.

The contract milestone is accepted only when its pure, Core-backed and scale-specific assertions all pass at their stated evidence levels. A five-member runtime pass alone cannot establish Group/Raid-wide support.

## 12. Current source gap map (refreshed 2026-12-10 PT; Phase 4/5a accepted; targeted expiry Trusted-accepted; owner pre-Start Rejected retest pending)

The current implementation has crossed the observation/reduction/global-authority foundation, but the full assignment/execution contract remains deliberately incomplete:

- **Roster identity/publication — implemented:** Core `Group::MemberSlot` supplies the offline-preserving Group roster. `MapManager::Update()` copies scalar/string values on the World thread into `GroupRosterRegistry`, keyed by Group ID plus object-lifetime generation. Participant kind/provenance is authoritatively classified through `PlayerBotMgr`; no foreign-Map Player pointer is dereferenced.
- **Map-owned live observations — Trusted-runtime accepted at the documented scale boundary:** each Map publishes only the live member values it owns. The mixed 20/40-member four-Raid-Map fixture [#48428086661](https://github.com/tyrael9/core/actions/runs/48428086661) validates exactly-once roster ownership, Map transfer/rebind, Unknown expiry, fresh-epoch recovery and cleanup. Five-member scenarios remain regression fixtures, not the product-scale boundary.
- **Group/Raid reduction and local consumption — Trusted-runtime accepted at tested scope:** [#48442867758](https://github.com/tyrael9/core/actions/runs/48442867758) verifies one reduced Group observation and a common epoch chain consumed by all four Map-local PartySnapshot/DecisionContext paths, including 20/40 members, transfer/rebind, Partial/Unknown expiry and recovery.
- **Global assignment authority — Trusted-runtime accepted for the initial narrow producer:** [#48464390376](https://github.com/tyrael9/core/actions/runs/48464390376) verifies one process-wide Group-lifetime authority, one complete candidate batch per epoch, mixed 20/40-member candidates sourced from four Maps, deterministic exclusive `AddOwnership` winners, Bot binding fencing, Partial cancellation, Complete recovery and Group teardown retirement; matching PR-safe public validation is [#48464397150](https://github.com/tyrael9/core/actions/runs/48464397150). This first producer only proposes observed-Bot-victim `AddOwnership`; it neither selects a new target nor executes an action.
- **Addressed Bot receipt/preflight — Phase 5a Trusted-runtime accepted:** `CopyPendingAssignmentsForOwner` returns bounded value rows only for the exact owner GUID and MemberBindingGeneration. The NewEngine host in `PartyBotAI` rechecks Group lifetime, membership, current shared observation, owner binding, assignment identity and a live same-Map victim/subject before reporting Start/InFlight. Trusted [#48473308672](https://github.com/tyrael9/core/actions/runs/48473308672) passed the real-Bot 40-member/four-Map fixture (exact owner, wrong owner, InFlight, transfer cancellation, stale binding and cleanup), plus aggregate Runtime PASS. This proves receipt/preflight, not sustained action execution.
- **Phase 5b implemented/validated boundary and remaining gaps:** PartyBotAI polls exact-owner InFlight AddOwnership work, renews a bounded lease, translates Core target death/victim drift into typed terminals, fences stale old bindings, and the simulator now validates target-only expiry, late terminal rejection and same-work reacquisition with aggregate Trusted PASS [#48506432984](https://github.com/tyrael9/core/actions/runs/48506432984). The new owning-Map pre-Start Reject path uses complete Group/Raid and local Bot evidence to release an addressed row when live victim/hostile eligibility contradicts it; Trusted runtime pending [2fcfa4e](https://github.com/tyrael9/core/commit/2fcfa4eb1c9e3153ffb8832e52bde22e24cac9a2), [d4e1bf8](https://github.com/tyrael9/core/commit/d4e1bf85492e187f3b4b126435a95d637c25c290), [615f46f](https://github.com/tyrael9/core/commit/615f46fb1a9f2338a8f02f968d87eccd74824f23). Missing/incomplete evidence makes no terminal claim. `Failed` awaits real Core action/result correlation. Remaining: InFlight Group/membership retirement and owner-side 5/20/40 coverage. No autonomous combat claim.
- **Downstream migration gaps:** `PartyCoordinatorRegistry` remains keyed by `(groupId,mapId,instanceId)` and its snapshots/reservations/encounter data are local observation/execution partitions. HealReservation and CC/Interrupt/Dispel reservations/actions have not been migrated to the process-wide authority. Raid-wide mechanic ownership, spatial/GameObject assignments and encounter-specific strategies remain future work. Do not reinterpret these local caches as independent tactical authorities.

The architecture invariant remains unchanged: one complete Group/Raid owns one tactical domain and one assignment namespace; Maps and subgroups are only data/ownership partitions. Preserve owning-Map execution and value-only cross-Map exchange. Phase 5a receipt/preflight is accepted at its bounded Trusted-runtime boundary. Phase 5b renewal/Core terminals, stale old-binding fencing and target-only expiry/replay rejection/reacquisition passed bounded Trusted checks; the expiry/Phase 4 transfer combined regression passed [#48506432984](https://github.com/tyrael9/core/actions/runs/48506432984). The new pre-Start owner Reject path is implemented but awaits Trusted runtime [2fcfa4e](https://github.com/tyrael9/core/commit/2fcfa4eb1c9e3153ffb8832e52bde22e24cac9a2), [d4e1bf8](https://github.com/tyrael9/core/commit/d4e1bf85492e187f3b4b126435a95d637c25c290), [615f46f](https://github.com/tyrael9/core/commit/615f46fb1a9f2338a8f02f968d87eccd74824f23). Incomplete evidence remains fail-closed. `Failed` is deferred until Core action/result correlation exists. Phase 5b and Phase 5 remain unaccepted until applicable owner lifecycle, InFlight retirement and 5/20/40 scenarios pass aggregate Trusted Runtime.
